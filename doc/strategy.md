# Top-Cap AI Strategies

## Overview

Four AI difficulty levels, each progressively smarter. All operate on the
`GameState` struct in `src/gamebuino/top_cap/core.h`/`core.cpp` and return
`Move` objects (`{srcX, srcY, dstX, dstY}`).

Valid moves are not queried on demand: `updateValidMoves(gameState)` fills
the globals `validMoves` / `validMoveCount` for `gameState.curPlayer` after
every move (including at setup in `initGame`). They live outside `GameState`
so AI search clones stay small. AI levels therefore read the precomputed
move list rather than calling a getter. Because `applyMove` overwrites the
globals, the L4 search keeps per-level snapshots in `aiMoveLists`.

The AI dispatcher is `aiSelectMove(const GameState &gs)`, patterned on
braverats' `ai_move()`: a `switch` on `players[idx].level`
(`AI_Level::Human`, `L1`, `L2`, `L3`, `L4`). It is invoked from
`handleAiTurn()` once the `Phase::AiTurn` state machine waits out `aiDelay`
frames, and the chosen move is applied via `applyMove(gs, move, newState)`.

Bottle corners are fixed positions: `Piece::Bottle0` at `(0, BOARD_SIZE - 1)`
and `Piece::Bottle1` at `(BOARD_SIZE - 1, 0)`. P0 controls the caps nearest
`Bottle0` and targets `Bottle1`; P1 vice versa. Landing on the opponent's
bottle sets `gameState.winner` and ends the game.

## Fixed-point scores

All AI scores are `int16_t` — the ATmega328 has no FPU and software float
math (including `sqrt`) is slow. The pseudocode below is written with
floats for clarity; the implementation scales by 16:

- **L4 evaluation** works in 1/16-point units via a lookup table
  (`EVAL_VALUE` in `core.cpp`): `round(10/(d+1)) * 16`, plus an 800-unit
  (50-point) adjacency bonus when `d == 1`. `|eval| <= 8 * 880 = 7040`.
- **L3 scores** use 1/16-cell units: `straightLen16` computes the Euclidean
distance with an integer square root, and `worst * 0.5` becomes `worst * 8`.
- **Win scores**: `AI_INF = 20000`; `winScore(capture, ply, rootWins)` ranks
  a base capture (`AI_INF`) above a stalemate win (`AI_WIN_STUCK =
  AI_INF - 4000`), and each ply of delay costs `AI_WIN_PLY_PENALTY = 100`.
  The smallest win score (15700) still dominates any evaluation.

## Level 1 — Random *(implemented)*

**Strategy:** Uniform random selection.

1. Read `gs.validMoves` (populated by `updateValidMoves` for `gs.curPlayer`)
2. Pick one uniformly at random

```cpp
Move aiSelectMove(const GameState &gs) {
    return gs.validMoves[rand() % gs.validMoveCount];
}
```

`rand()` is seeded with `gb.frameCount` in `setup()`, as in braverats.

**Use case:** Tutorial, casual play. No strategic behavior.

## Level 2 — Greedy *(implemented)*

**Strategy:** Minimize Chebyshev distance to the opponent's bottle.

1. Read all valid moves from `gs.validMoves`
2. For each move, compute Chebyshev distance from `(dstX, dstY)` to the
   opponent's bottle corner
3. Pick the move with the smallest distance

```cpp
// opponent bottle: Bottle1 for P0, Bottle0 for P1
uint8_t bx = (gs.curPlayer == Piece::P0) ? BOARD_SIZE - 1 : 0;
uint8_t by = (gs.curPlayer == Piece::P0) ? 0 : BOARD_SIZE - 1;
uint8_t bestIdx = 0;
uint8_t bestDist = UINT8_MAX;
for (uint8_t i = 0; i < gs.validMoveCount; ++i) {
    const Move &m = gs.validMoves[i];
    uint8_t d = max(abs(m.dstX - bx), abs(m.dstY - by));
    if (d < bestDist) {
        bestDist = d;
        bestIdx = i;
    }
}
return gs.validMoves[bestIdx];
```

**Evaluation:** Chebyshev distance (`max(dx, dy)`) — since pieces move in 8
directions, a diagonal step covers both axes, so the larger delta is the true
cost.

**Strengths:** Always heads toward the goal.

**Weaknesses:** No lookahead — doesn't consider the opponent's response. May
walk into traps.

## Level 3 — Minimax-1 *(implemented)*

**Strategy:** One-ply lookahead with opponent simulation.

`GameState` is a plain struct of POD members, so cloning is a simple copy:
`GameState boardCopy = gs; boardCopy.make_move(...)` becomes
`GameState boardCopy = gs; applyMove(gs, m, boardCopy);`.

For each of our moves:

1. **Clone** the state: `GameState boardCopy = gs;` (the `board`,
   `players`, `validMoves` members all copy by value)
2. **Apply** the move on the clone: `applyMove(gs, m, boardCopy)` — note this
   also runs `updateValidMoves` on the clone, populating the *opponent's*
   replies
3. **Simulate** the opponent's greedy reply (minimizes distance to *their*
   bottle, as in Level 2)
4. Compute worst-case score:
   `score = -ourReach - opponentReach * 0.5`, where reach is straight-line
   (Euclidean) distance from the destination to the opponent's bottle:
   `sqrt(dx*dx + dy*dy)` as a `float`
5. Pick the move with the best worst-case score

```cpp
for (uint8_t i = 0; i < gs.validMoveCount; ++i) {
    const Move &m = gs.validMoves[i];
    GameState boardCopy;
    applyMove(gs, m, boardCopy);
    // opponent's best reply distance (Chebyshev, greedy)
    float worst = INF;
    for (uint8_t j = 0; j < boardCopy.validMoveCount; ++j) { ... }
    // our reach to opponent's bottle, Euclidean
    float ourReach = _straight_len(m.dstX, m.dstY, oppBottleX, oppBottleY);
    float score = -ourReach - worst * 0.5f;
    ...
}
```

**Evaluation:** Euclidean (straight-line) distance via `sqrt(dx² + dy²)`.

**Strengths:** Considers the opponent's best reply. Avoids moves that let the
opponent win (`applyMove` already sets `winner` when a bottle is captured).

**Weaknesses:** Only 1-ply lookahead. No board control assessment. No threat
detection.

## Level 4 — Minimax-4 with Alpha-Beta *(implemented)*

**Strategy:** Depth-4 minimax with alpha-beta pruning and move sorting.

Note: `players`, `validMoves`/`validMoveCount` and the per-level move-list
snapshots live outside `GameState` (see `doc/architecture.md`), and `Move`
packs to 2 bytes, so the 110-byte state clones fit in the AVR's 2 KB SRAM at
depth 4. The current player is read from `board.curPlayer` (no heuristic).

### Algorithm

```
aiSelectMove(gs):
    validMoves = gs.validMoves
    bestMove = validMoves[0]
    bestScore = -INF
    alpha = -INF, beta = INF

    for move in validMoves:
        cloned = gs
        applyMove(gs, move, cloned)
        score = minimax(cloned, depth=3, isMax=False, alpha, beta, rootColor)
        if score > bestScore:
            bestScore = score
            bestMove = move
            alpha = max(alpha, score)
    return bestMove

minimax(board, depth, isMaximizing, alpha, beta, rootColor):
    if depth <= 0:
        return evaluate(board, rootColor)

    current = board.curPlayer              // set by applyMove
    valid = current player's moves in the validMoves global
    if valid is empty:
        return (isMaximizing ? -INF : INF)  // current player defeated

    sort valid by score descending          // alpha-beta optimization

    best = (isMaximizing ? -INF : INF)
    for move in (valid if maximizing else top-6-candidates):
        cloned = board
        applyMove(board, move, cloned)
        if cloned.winner != Piece::None:
            return INF                      // immediate win

        score = minimax(cloned, depth-1, not isMaximizing,
                        alpha, beta, rootColor)

        if isMaximizing:
            best = max(best, score); alpha = max(alpha, best)
        else:
            best = min(best, score); beta = min(beta, best)

        if beta <= alpha:
            break                           // alpha-beta prune

    return best
```

### Evaluation Function

```
evaluate(board, rootColor):
    score = 0.0

    # Board control: caps closer to the opponent's bottle are better
    for each P0 cap:
        score += 10.0 / (chebyshevDist(cap, bottle1Pos) + 1.0)
    for each P1 cap:
        score -= 10.0 / (chebyshevDist(cap, bottle0Pos) + 1.0)

    # Adjacency-to-bottle bonus
    for each P0 cap adjacent to Bottle1:  score += 50.0
    for each P1 cap adjacent to Bottle0:  score -= 50.0

    return score
```

### Key Details

| Aspect | Detail |
|--------|--------|
| **Depth** | 4 (3 after the initial move) |
| **Pruning** | Alpha-beta, sorts moves by score first |
| **Branching limit** | Minimizing player: top 6 candidates only |
| **Reachability** | Chebyshev distance (max of dx, dy) |
| **Clone** | `GameState` is POD-only; copy by assignment is a full clone |
| **Current player** | `board.curPlayer`, set by `applyMove` |
| **Win detection** | `cloned.winner != Piece::None` returns `INF` immediately |

**Strengths:** Deep lookahead, pruned search, considers board control and
threat proximity.

**Weaknesses:** Heuristic current-player detection. Shallow evaluation (no
multi-step threat analysis). Full-struct copies per node limit practical
depth.

### Mirror Matches (L4 vs L4)

L4 is fully deterministic (fixed move ordering, no randomness), so each
start layout plays out identically every run. Measured with
`tests/ai_matrix.cpp`-style replays at a 100 000-move cap:

| Layout | Outcome | Moves |
|--------|---------|-------|
| `pos0` | **stalemate** — endless shuffle, no winner | > 100 000 |
| `pos1` | **P0 wins** (first player) — P1 left stuck | 17 |
| `pos2` | **stalemate** — endless shuffle, no winner | > 100 000 |
| `pos3` | **P1 wins** (second player) — base capture | 20 |

No first-player advantage overall (the strength matrix reports 50/50 across
layouts); `pos0` and `pos2` are the "can't make progress" tendency against
an identical opponent. Note that the setup screen defaults to layout 1, so
the default game starts on the layout where an L4 mirror ends in a quick
stalemate win for the first player.

## Comparison Table

| Level | Depth | Lookahead | Board Control | Threat Detection | Speed |
|-------|-------|-----------|---------------|------------------|-------|
| L1 | 0 | None | No | No | Instant |
| L2 | 0 | None | No | No | Instant |
| L3 | 1 | Opponent reply | No | No | Fast |
| L4 | 4 | Full tree | Yes | Proximity-based | Slow |

## Status & Usage

All four levels are implemented (`aiRandom`, `aiGreedy`, `aiMinimax1`,
`aiMinimax4`, dispatched by `aiSelectMove`). The setup screen
(`Phase::Setup`) picks the levels and layout — defaults `players[0]` Human,
`players[1]` = `AI_Level::L4`, layout 1; PRESS A starts the game and BTN_C
returns to the screen from any point on the board. The AI is driven by the
`Phase` state machine:
after each move `advanceTurn()` enters `Phase::AiTurn`, and `handleAiTurn()`
waits `AI_DELAY_FRAMES`, then replays the chosen move as button presses
(see `doc/architecture.md`).

Host-side regression tests live in `tests/` (see `tests/README.md`). Note:
older matrix results showing L3 beating L4 were an artifact of an
`aiMinimax1` bug — `applyMove` overwrites the global move list mid-loop, so
L3 sometimes played the *opponent's* pieces; the move list is now
snapshotted before simulation (`ai_legal.cpp` checks every move). L4 wins
100% against L3 on both sides since the fix.
