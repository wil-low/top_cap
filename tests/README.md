# Top-Cap AI Tests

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
- `ai_params.cpp` — verifies every `aiConfig` knob (depth, beam, noise,
  blunderPct) changes AI play, that the zero-noise/zero-blunder configs are
  deterministic, and that `aiSelectMove` dispatches through `aiConfigs`.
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

## Known results (200 games per line unless noted)

All four levels share one minimax engine, tuned by `aiConfig` (see
`doc/strategy.md`); the ladder below is the resulting strength ramp.
Rows read "A vs B" with A as P0 (first player) — `run.sh` plays every
pairing in both seats; the result column is the first player's win rate.

| Match (P0 first) | P0 wins | Captures / stuck endings |
|------------------|---------|--------------------------|
| L1 vs random | 94% | 66/34 |
| random vs L1 | 9.5% | 62/38 |
| L1 vs L1 (mirror) | 56.5% | 65/35 |
| L1 vs L2 | 23.5% | 72/28 |
| L2 vs L1 | 73.5% | 69/31 |
| L1 vs L3 | 11% | 85/15 |
| L3 vs L1 | 86.5% | 82/18 |
| L1 vs L4 | 3% | 86/14 |
| L4 vs L1 | 97% | 81/19 |
| L2 vs L3 | 23.5% | 84/16 |
| L3 vs L2 | 79% | 84/16 |
| L2 vs L4 | 7.5% | 79/21 |
| L4 vs L2 | 89% | 73/27 |
| L3 vs L4 | 23% | 83/17 |
| L4 vs L3 | 81% | 91/9 |
| L3 vs L3 (mirror) | 54% (P0) | 86/14 |
| L4 vs L4 (mirror) | 47% (P0) | 67/33 |

Bottle capture is the dominant ending everywhere (~62–91% of finished
games); stalemate wins cluster at the sloppy levels (L1-involved and
L4-mirror lines). The seats matter little: swapping sides moves win rates
by a few points at most (e.g. L2 beats L1 73.5% first / 76.5% second).

## Note: old L3 results were buggy

Earlier matrix lines (L3 ~100% vs L1/L2, and **L3 beating L4**) were
artifacts of an `aiMinimax1` bug: `applyMove` overwrites the global
`validMoves`/`validMoveCount` mid-loop, so L3 sometimes selected — and the
harness applied — moves of the *opponent's* pieces. The move list is now
snapshotted before simulation, and `ai_legal.cpp` verifies that every
selected move is legal; L4 wins 100% against L3 on both sides.