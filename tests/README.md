# Top-Cap AI Tests

Host-side tests for the game logic and AI levels. The pure game logic lives
in `src/gamebuino/top_cap/core.h`/`core.cpp` (no Arduino dependencies) and
is compiled directly by these tests — the same code the sketch runs.

## Files

- `ai_matrix.cpp` — plays `AI_Level` (ai side) vs `AI_Level` (opponent) for
  N games across the four start layouts; reports wins/losses/stalemates.
- `ai_anim.cpp` — regression test for the sketch's move animations: mirrors
  the input handling, button-press animation and piece slide state machine
  from `top_cap.ino` against `core.cpp` and plays full games with bot moves
  replayed; fails on stalls. Keep the mirrored code in sync with the sketch.
- `ai_capture.cpp` — regression: L4 must prefer capturing the base over an
  equally fast forced win (position observed in a real game).
- `run.sh` — build `ai_matrix`/`ai_anim`/`ai_capture` against the sketch's
  `core.cpp`, run `ai_capture`, `ai_anim`, then the matrix.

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

## Known results (200 games per line unless noted)

| Matchup | Result |
|---------|--------|
| L1 vs L1 | ~50/50 |
| L2 vs L1 | ~97% |
| L3 vs L1 | 100% |
| L4 vs L1 | 100% |
| L3 vs L2 | ~50/50 |
| L4 vs L2 | 100% |
| L4 vs L3 | **L3 wins** (known limitation, see below) |

## Known limitation

L4's evaluation function (distance-to-bottle + adjacency bonus, per
`doc/strategy.md`) can fall into shuffle loops against L3's greedy style:
it repeatedly prefers a neutral shuffle move over advancing, and has never
beaten L3 in testing on either side. The evaluation was kept as designed for
now; improving it (e.g. weighting own progress, tempo, or stalemate threats)
is future work.