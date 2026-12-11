# Future Optimizations

Ideas considered but **not implemented** — there is room for both code and
stack on the Uno, so these are notes for later, not to-dos.

## Cell::distance / Cell::dir need not live on every cell

`Cell` is 2 bytes (`player : 4`, `distance : 4`, `dir`), so `GameState` is
73 B and every `aiMinimax` frame clones ~75 B on the stack.

`distance` (adjacent-cap count) and `dir` (legality bitmask) are **pure
derived cache**:

- **Written only by `updateValidMoves()`** (core.cpp), which rescans all 36
  cells after every move for *both* players' pieces. The data is stale the
  instant the board changes.
- **Read only for the current player's pieces**: `movePiece()` validation,
  UI selection/direction-cycling/arrow rendering. The opponent's copy is
  never used.

Keeping them buys O(1) move validation in the input handler and AI root
instead of an 8-direction scan + path check at those few call sites.
Dropping them would make `Cell` 1 B → `GameState` 37 B, roughly halving the
per-node clone cost in the search — the only genuinely hot path.

Options if it ever matters (e.g. deeper search on slower hardware):

1. **Middle ground:** keep the fields but fill them only for
   `curPlayer`'s pieces in `updateValidMoves()` — halves the scan work
   without changing the layout.
2. **Full removal:** drop `distance`/`dir` from `Cell` and add a helper
   computing dir + distance on the stack for a queried cell. The board scan
   in `updateValidMoves()` must stay (it builds `validMoves`), so only
   `movePiece`/UI pay a small recompute.

Decision for now: keep as-is — 73 B of state and the stack headroom are fine
on the Uno, and the cache keeps the UI layer simple.

## L4 search profile — the search is small, the animation is the suspect

Measured with `tests/ai_prof.cpp` (AI_PROF counters in core.cpp), L4 mirror
games on the host (x86, -O2; ~3 games, 75 moves):

- **~147 minimax nodes per move on average** (min 0 = blunder path, max
  ~640), 49% of moves under 100 nodes, ~98% under 500. Beam 6 + depth 4
  with alpha-beta keeps the tree tiny; the 5% blunder rate shows up as the
  0-node bucket.
- **~0.3 ms average per `aiSelectMove`** on the host (max ~1.6 ms), ~2 µs
  per node. Root move counts average ~10 (max 22).
- Extrapolating to the ATmega328 (~100–200x slower, byte-wise ops):
  tens of milliseconds to ~0.1–0.3 s worst case per move — the search is
  **not** plausibly the reason L4 feels slow.

Implication: if L4 still feels slow on-device, look at the move replay
instead of the search — `handleAiTurn()`'s `aiDelay` (already reduced per
level) plus the button-press walk at `AI_KEY_INTERVAL_FRAMES` (6 frames
per key × walk length + B presses + 10-frame slide) dominates a sub-second
search. Candidates: larger `AI_KEY_INTERVAL_FRAMES` steps (skip the walk
animation for AI moves?), or a shorter/faster replay for strong levels.

For deeper searches later, re-run `./ai_prof` to watch the node-count
histogram — it is the one number that scales with AVR wall time.

## Player Elo rating — investigated, marginal value

Idea: human rating updated after each game, L1–L4 with predefined Elo values
estimated from AI-vs-AI matrices (`tests/ai_matrix.cpp`).

Already in place: per-pair win/loss persistence + paged stats UI (one more
EEPROM cell and a display line would suffice), and the side-swapping matrix
test as a calibration harness. Outcomes are well-defined, including draws
(endless shuffle — layout 0 mirror never ends), which need an explicit no-move
policy.

Against:

- With only 4 fixed opponents, human Elo carries little more information than
  the existing per-pair stats matrix, which already shows *where* the player
  wins and loses.
- Calibration drift: the AI levels are stochastic and tunable (`aiConfigs`
  noise/blunder/debut knobs); hardcoded L1–L4 Elos go stale whenever the AI
  changes and recalibration must join the AI-tuning routine.
- Adjacent-level Elo gaps are small and noisy (L4 mirror is ~53/47 over 100
  games), so stable values need thousands of games per pair × layout × side.
- AVR has no FPU: the update math must be integer/fixed-point.

Cheaper alternatives with similar gamification: per-level grade/promotion
ladder over the existing stats ("beat Lx N times → grade up"), or displaying
a static strength rating per level computed once from `ai_matrix`.

Verdict (agreed): skip live Elo for now; revisit only if a promotion ladder
proves too flat.

## Promotion ladder — grades and/or gated levels over the stats

Companion idea to Elo (skip that for now): give the human player visible
progression using the per-pair stats that already exist. Two flavors:

**A) Grades without gating** — nothing gets locked; a grade is derived from
the persisted counters (human-as-P0 wins vs Lx live in `statsGames[Lx-1][0]`)
and shown on the stats screen ("vs L1: 12W/3L — grade C"). Nearly free:
no new storage, no setup changes.

**B) Gated ladder** — only L1 open at first; beat it N times to unlock L2,
and so on. Stronger progression, but real friction:

- Veterans lose the ability to jump straight to L4 (an "unlock all" escape
  hatch would be needed).
- `countStatsGame()` indexes `row = players[1].level - 1`, so games where
  the **AI is P0 and the human is P1 are not recorded** (row wraps to 255 →
  out-of-range EEPROM write, ignored). Gating would need its own
  first-player-agnostic counters (e.g. 4 × 2 bytes "wins vs Lx" in EEPROM)
  rather than reusing the stats matrix.
- The existing stats reset would re-lock everything — arguably a feature
  (fresh run), but decide consciously.
- Threshold tuning: 10 wins is arbitrary; ~3–5 with a visible progress bar
  ("7/10") probably reads better on the small screen.

Suggested order if picked up: A first (grades everywhere), add B's unlocks
on the same counters only if A feels too flat.

## Beyond minimax — strategy alternatives that fit the AVR budget

All four levels currently share the minimax engine (`aiSearch`/`aiMinimax`).
Other fundamentally different strategies were surveyed against the Uno's
budget (measured with `-fstack-usage`, avr-gcc 7.3, -Os):

| Function | Stack frame |
|---|---|
| `aiSearch` | 105 B |
| `aiMinimax` | 105 B (16 register pushes + ~73 B `cloned` GameState) |
| `applyMove` / `updateValidMoves` | 14 B / 32 B |

Depth-4 minimax peaks at ~420 B of stack (root + 3 nested frames) plus
interrupts and the `handleAiTurn` context — this is the real ceiling, and
the reason the codebase already keeps snapshots in the `aiMoveLists`
globals instead of the stack.

### Rollout search (best candidate)

Play each root move out to a game end (random or greedy rollout) and pick
by outcome — no evaluation function, unbounded "depth" for free. A rollout
is an **iterative** loop over `applyMove` reusing the `validMoves` /
`aiMoveLists` globals: one 73-byte clone, stack ≈ current `aiSearch` plus
~100 B — *less* than the depth-3 minimax path. Inverts minimax's cost
model: stack per ply becomes zero per ply. A hybrid (minimax depth 2,
rollout the leaves) is nearly as cheap.

### Repetition detection (cheapest real win)

The documented L4-vs-L4 mirror stalemates (>100 000 moves) mean the search
cannot tell a draw from a loss. Keep a `static uint8_t gameHashes[48]` of
position checksums seen this game (updated once per ply, ~50 B RAM), score
a repeat as a draw — or as a loss for the side that benefits from the
shuffle, turning endless shuffles into wins or honest draws.

### Opening book in flash

~12 KB of flash is free (62% used). ~800–1000 entries × ~12 B (position
checksum + `Move`) fit easily; lookup copies one move onto the stack, so
zero stack cost. Also an escape hatch for L3/L4's repetitive openers.

### Host-trained eval weights

Same eval shape, coefficients (distance weight, adjacency bonus, extra
features like mobility/escape squares) tuned offline on the PC with a
hill-climber over the host test rig, baked into flash as fixed-point
constants. Zero runtime cost.

### MCTS — does not fit

UCT needs visit/win counters per node; even a root-only flat table
(32 moves × 3 × int16 ≈ 192 B of globals) eats into the ~664 B SRAM
headroom, and full-node stats are hopeless. Rollouts already deliver most
of MCTS's strength without the bookkeeping.

Suggested order if picked up: repetition detection first (cheap, fixes a
real defect), then a rollout-based deep level behind the `aiConfigs` table
(check against `tests/ai_matrix.cpp` mirror draws), host-trained weights as
free strength. If rollouts replace deep minimax entirely,
`aiMoveLists[AI_MAX_DEPTH]` (256 B) shrinks or disappears.