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

## Sparse piece array — store 10 pieces instead of 36 cells

Candidate for a future **depth-5 search**: replace `Cell
board[BOARD_SIZE][BOARD_SIZE]` (72 B) with an array of the pieces actually
on the board. Only 8 caps move, but the 2 bottles must stay stored too —
`applyMove` overwrites the bottle cell with the capturing cap, so the bottle
piece's identity is part of the state.

- Layout: 10 pieces × 3 B (`x:4|y:4`, `player:4|distance:4`, `dir:8`) =
  30 B → `GameState` ≈ **31 B** vs. 73 B today (>2x shrink). This subsumes
  the `Cell::distance`/`dir` removal above — the caches live on pieces
  naturally.
- Capture: the cap entry moves onto the bottle coordinates and the bottle
  entry is dropped (or set `None`), leaving 9 live pieces. Happens once, at
  game end (`winner != None`), so nothing has to cope with mid-game bottle
  loss; `winScore(capture, …)` already reads `winner`, not the board.
- Payoff: `aiMinimax` frame ~105 B → ~60 B (the ~73 B clone dominates);
  peak search stack ~420 B → ~280 B (`-fstack-usage` numbers, see below).
  `aiEvaluate`/`updateValidMoves` iterate 8 pieces instead of 36 cells.
  Coordinate→piece lookup is a trivial ≤10-entry linear scan (no 256 B
  index table). `Move` stays coordinate-based, so `aiMoveLists`, rollout
  and the rest of the AI plumbing are untouched.
- Cost: every `board[x][y]` site changes (~14 in core.cpp, ~6 in
  top_cap.ino, plus tests); `initBoard`/start-layout tables get rewritten;
  UI rendering becomes "background, then loop pieces". Loses the readable
  `gs.board[x][y].player` idiom in rules code.

Decision for now: parked — the profile below shows the search is not the
bottleneck (the animation replay is) and stack headroom is fine, so the
payoff only materializes if depth-5 search is ever wanted. `tests/ai_matrix.cpp`
gives decent regression coverage when it is picked up.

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

## Host-side tooling for correctness & optimization

`core.cpp` is host-compilable (tests/), so most of the game logic and AI can
be analyzed off-device. Ideas not implemented yet, roughly ordered by
value-per-effort:

1. **Stricter compiler warnings.** The sketch builds without `-Wall -Wextra`.
   Arduino accepts extra flags via
   `--build-property "compiler.cpp.extra_flags=-Wall -Wextra ..."`. A trial
   run with `-Wall -Wextra -Wconversion -Wshadow` on the host compiler found
   a handful of `-Wconversion` sites (mostly benign int→int8/uint8
   promotions in `chebyshevDist`, `getStartPositionByte`, eval scoring) —
   the class of bug that bites on AVR where `int` is 16-bit. Wire the flags
   into the Makefile and fix what surfaces.
2. **Sanitizers on host builds of the core.** `-fsanitize=address,undefined`
   on the tests (verified to build) catches out-of-bounds board writes,
   shift/overflow UB in the AI, etc. — runtime issues cppcheck cannot see.
3. **Fuzzing the move engine.** A small libFuzzer harness
   (`clang++ -fsanitize=fuzzer`) feeding random bytes into
   `placeBoard`/`applyMove`/`updateValidMoves`/`aiSelectMove` would validate
   the invariants (no illegal moves, always terminates, no crash). The
   strongest correctness tool for this codebase.
4. **valgrind / coverage on host tests.** `valgrind ./ai_matrix` for invalid
   reads (low value — core is POD/static); `gcov`/`lcov` to see which AI
   branches the test matrix actually exercises.
5. **clang-tidy / `clang --analyze`** on `core.cpp` via a
   `compile_commands.json`. The `.ino` needs minimal `Gamebuino.h`/
   `EEPROM.h` stubs to be covered; without them only the core is analyzed,
   which is most of the logic anyway.

Already done (2026-06): cppcheck over sketch + tests — sketch clean (only
Arduino-macro config noise), and its findings in tests/ were fixed
(`pos_eval.cpp` scanf into `int8_t`, `ai_prof.cpp` uninitialized `MoveStat`
and `%zu` format).

Size & memory checks ("optimized" side) that are cheap to keep in mind:

- `arduino-cli compile` reports RAM/flash usage — watch free SRAM (2 KB
  budget) after every change.
- `avr-nm --size-sort` / `objdump` on the ELF to find bloated functions.
- Runtime: Gamebuino's `getFreeRam`, plus the `aiMinFreeStack` stack-headroom
  probe in `core.cpp` — the real overflow alarm on-device.
- `make sim` + scripted play for behavioral regression of UI phases.

## Beyond minimax — strategy alternatives that fit the AVR budget

L2–L4 share the minimax engine (`aiSearch`/`aiMinimax`); L1 was switched to
the rollout engine (implemented — see doc/strategy.md). The other
fundamentally different strategies below were surveyed against the Uno's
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

### Repetition detection — decided against

The documented L4-vs-L4 mirror stalemates (>100 000 moves) mean the search
cannot tell a draw from a loss. Keep a `static uint8_t gameHashes[48]` of
position checksums seen this game (updated once per ply, ~50 B RAM), score
a repeat as a draw — or as a loss for the side that benefits from the
shuffle, turning endless shuffles into wins or honest draws.

**Update: urgency dropped — will not implement.** Measured with
`tests/ai_ties.cpp` (deterministic mirror L4, noise/blunder zeroed): the
shuffle is a 2-position cycle under near-unique best moves (first repeat at
turn 9, cycle length 2), not large best-move tie sets — the eval is coarse
(~5 distinct scores among ~10 legal moves) but ties at the best score are
rare (unique ~51%, 2-way ~49%, never ≥3). And the live L4 knobs already
break the cycles: with ±4 noise + 5% blunder, `tests/ai_matrix.cpp` reports
0 stalemates in 100 mirror games (both seats, 3000-move limit). Termination
no longer depends on a mechanism we lack; revisit only if a deterministic
(noise-free) config is ever introduced.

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

Status: repetition detection was measured and decided against (above);
rollout search is implemented as L1 (doc/strategy.md). Remaining candidates
if picked up: host-trained eval weights as free strength, opening book only
if openers become a concern. L2–L4 still need `aiMoveLists[AI_MAX_DEPTH]`
for minimax, so that 256 B stays allocated.