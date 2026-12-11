# Top Cap AI Tests

Host-side tests for the game logic and AI levels. The pure game logic lives
in `src/gamebuino/top_cap/core.h`/`core.cpp` (no Arduino dependencies) and
is compiled directly by these tests — the same code the sketch runs.

## Files

- `ai_matrix.cpp` — plays `AI_Level` (ai side) vs `AI_Level` (opponent) for
  N games across the four start layouts; reports wins/losses/stalemates plus
  how the finished games ended (`captures` = bottle capture, `stuck` = rival
  left without legal moves).
- `ai_anim.cpp` — regression test for the sketch's move animations: mirrors
  the input handling, button-press animation and piece slide state machine
  from `top_cap.ino` against `core.cpp` and plays full games with bot moves
  replayed; fails on stalls. Keep the mirrored code in sync with the sketch.
- `ai_capture.cpp` — regression: L4 must prefer capturing the base over an
  equally fast forced win (position observed in a real game).
- `ai_legal.cpp` — regression: every `aiSelectMove` result must be a legal
  move of the current player (catches the `aiMinimax1` global-list bug).
- `ai_step.cpp` — regression: the incremental root search
  (`aiSearchBegin`/`aiSearchStep`, driven by the sketch during
  `Phase::AiTurn`) must pick exactly the move the one-shot `aiSearch`
  picks — every level, debuts on both sides and midgame positions, with
  `rand()` re-seeded identically for both runs (also bounds the step count
  by the legal move count).
- `ai_step_freeze.cpp` — regression: the incremental search clobbers the
  `validMoves` global, so a step boundary can leave `validMoveCount == 0`
  (a simulated line ending with the rival stuck); the sketch's
  `handleAiTurn` guard must not act on it mid-search (the old frame order
  froze there forever — the "thinking forever" hang). Steps real L4-vs-L4
  turns one subtree per frame and fails if the fixed logic ever stalls;
  reports how many turns would have frozen under the old guard. Included
  in `run.sh`.
- `ai_sim.cpp` — diagnostic tool (not a regression test): plays full games
  from a chosen start layout, driving the AI exactly like the sketch's
  incremental search (aiSearchBegin once per turn, aiSearchStep once per
  "frame") and printing each move; checks step counts against the legal
  move bound and move legality. Usage: `./ai_sim [layout=0] [games=8]
  [turnLimit=300] [seed=12345]`.
- `ai_params.cpp` — verifies every `AIConfig` knob (engine, depth, beam,
  noise, blunderPct, rolloutPly) changes AI play, that the zero-noise/
  zero-blunder minimax configs are deterministic, and that `aiSelectMove`
  dispatches through `aiConfigs`.
- `ai_debut.cpp` — diagnostic tool (not a regression test): per start
  layout, measures how repetitive each AI level's first move of the game
  is (distinct openers, share of the top one). Used to validate the
  `debutPick` knob; build manually (see the file header).
- `ai_ties.cpp` — diagnostic tool (not a regression test): plays deterministic
  mirror L4 games (noise/blunder zeroed) and, at every turn, scores all root
  moves exactly; reports how coarse the eval is (distinct scores among legal
  moves), the best-move tie sets, and exact position cycles. Used to verify
  the stalemate-shuffle mechanism (result: coarse eval, but the shuffle is a
  2-position cycle under near-unique best moves, not big tie sets). Build
  manually: `g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap -o ai_ties
  ai_ties.cpp ../src/gamebuino/top_cap/core.cpp`.
- `ai_prof.cpp` — diagnostic tool (not a regression test): plays mirror
  games at one AI level and profiles `aiSelectMove` — wall time per move
  plus minimax node/eval/applyMove counts via the `AI_PROF` counters in
  `core.cpp` (compiled in only with `-DAI_PROF`; the sketch never sees
  them). Host timing is an algorithmic indicator, not device time (the
  AVR is ~100–200x slower); node counts and ns/node carry over. Build
  manually (see the file header): `./ai_prof [level=4] [games=1]
  [turnLimit=200] [layout=auto]`.
- `pos_gen.cpp` — tool (not a regression test): enumerates 180°-symmetric
  start layouts with more than 12 opening moves per side and no piece close
  to the opponent's bottle (no quick wins); prints ready-to-paste `startPos[]`
  entries plus ASCII diagrams. Build manually (see the file header) and pipe
  the output to a file — thousands of layouts qualify.
- `pos_eval.cpp` — tool (not a regression test): evaluates candidate start
  layouts read from stdin (one per line: `x0 y0 x1 y1 x2 y2 x3 y3`, P0 cells;
  P1 is the 180° rotation). Re-checks the pos_gen quality criteria, then
  plays N mirror games with one AI level and reports opening-move counts,
  bottle distances and P0/P1/draw results (`draw` = games hitting the move
  limit; games never draw otherwise). Runs are deterministic and the AI
  noise stream continues across games *within one process*, so a layout's
  measured share wanders ~±3 % between runs — use 512 games per level at L4
  and L2 for final decisions and don't chase differences below that.
  Used to pick balanced, interesting layouts — see `doc/start_positions.md`. Build
  manually (see the file header): `./pos_eval [level=4] [games=8]
  [turnLimit=200] < cells.txt`.
- `run.sh` — build `ai_matrix`/`ai_anim`/`ai_capture`/`ai_legal`/`ai_params`
  against the sketch's `core.cpp`, run the three regression tests plus
  `ai_params`, then the matrix.

## Usage

```sh
./run.sh                                  # full matrix
./ai_matrix 4 3 100 300 1                   # L4 (as P0) vs L3, 100 games, 300-move limit
```

`ai_matrix` arguments: `<aiLevel> <oppLevel> <games> [turnLimit=300]
[swap=0]`. `swap=1` makes the ai side play P0 (first player).

The turn limit is test-only: games exceeding it count as stalemate draws.
The game itself has no turn limit.

## Win attribution

`applyMove` implements both win conditions:

- bottle capture: `winner` = the mover's own bottle (`Bottle0` => P0 won,
  `Bottle1` => P1 won)
- opponent left without legal moves: `winner` = the surviving player

## Known results (500 games per line unless noted)

L2–L4 share one minimax engine and L1 plays the rollout engine (all tuned
by `AIConfig`, see `doc/strategy.md`); the ladder below is the resulting
strength ramp (L1 rows include its rollout search and debut variety).
Rows read "A vs B" with A as P0 (first player) — `run.sh` plays every
pairing in both seats; the result column is the first player's win rate.

| Match (P0 first) | P0 wins | Captures / stuck endings |
|------------------|---------|--------------------------|
| L1 vs random | 92% | 86/14 |
| random vs L1 | 6% | 89/11 |
| L1 vs L1 (mirror) | 52% | 77/23 |
| L1 vs L2 | 42% | 67/33 |
| L2 vs L1 | 55% | 69/31 |
| L1 vs L3 | 21% | 78/22 |
| L3 vs L1 | 80% | 76/24 |
| L1 vs L4 | 6% | 67/33 |
| L4 vs L1 | 94% | 69/31 |
| L2 vs L3 | 21% | 81/19 |
| L3 vs L2 | 80% | 82/18 |
| L2 vs L4 | 6% | 80/20 |
| L4 vs L2 | 94% | 76/24 |
| L3 vs L4 | 23% | 83/17 |
| L4 vs L3 | 81% | 91/9 |
| L3 vs L3 (mirror) | 54% | 86/14 |
| L4 vs L4 (mirror) | 47% | 67/33 |

Bottle capture is the dominant ending everywhere (~67–91% of finished
games); stalemate wins cluster at the close lines (L1 vs L2/L4 ~31–33%,
L4 mirror 33%). The seats matter little: swapping sides moves win rates by
a few points (e.g. L3 beats L1 80% first / 79% second).

## Note: old L3 results were buggy

Earlier matrix lines (L3 ~100% vs L1/L2, and **L3 beating L4**) were
artifacts of an `aiMinimax1` bug: `applyMove` overwrites the global
`validMoves`/`validMoveCount` mid-loop, so L3 sometimes selected — and the
harness applied — moves of the *opponent's* pieces. The move list is now
snapshotted before simulation, and `ai_legal.cpp` verifies that every
selected move is legal; L4 wins 100% against L3 on both sides.