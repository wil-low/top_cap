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

| Matchup | Result |
|---------|--------|
| L1 vs random (`Human` slot = `aiRandom`) | ~81–83% (both sides) |
| L1 vs L1 | ~54/46 |
| L2 vs L1 | ~78% |
| L3 vs L1 | ~97% |
| L4 vs L1 | ~100% |
| L3 vs L2 | ~77% |
| L4 vs L2 | ~92% |
| L4 vs L3 | ~77–81% (L4 as P1 and as P0) |
| L3 mirror | ~50/50 |
| L4 mirror | ~53/47 (varies — L4 has noise/blunder) |

## Note: old L3 results were buggy

Earlier matrix lines (L3 ~100% vs L1/L2, and **L3 beating L4**) were
artifacts of an `aiMinimax1` bug: `applyMove` overwrites the global
`validMoves`/`validMoveCount` mid-loop, so L3 sometimes selected — and the
harness applied — moves of the *opponent's* pieces. The move list is now
snapshotted before simulation, and `ai_legal.cpp` verifies that every
selected move is legal; L4 wins 100% against L3 on both sides.