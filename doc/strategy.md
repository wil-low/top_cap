# Top Cap AI Strategies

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

The AI dispatcher is `aiSelectMove(const GameState &gs)`: it looks up the
mover's level in the `aiConfigs` table and runs the level's engine via
`aiSearch`, which scores the root moves one at a time through the
incremental `aiSearchBegin`/`aiSearchStep` pair (see
[Incremental root search](#incremental-root-search)); each root move is
scored by the level's engine — `aiRootMoveScore` dispatches on
`AIConfig.engine` to either the minimax engine (`aiMinimax`) or the rollout
engine (`aiRollout`). The levels differ in their
`AIConfig` parameters and engine (see [Two engines, four
configs](#two-engines-four-configs)).
It is invoked from `handleAiTurn()` once the `Phase::AiTurn` state machine
waits out `aiDelay` frames, and the chosen move is applied via
`applyMove(gs, move, newState)`.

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
- **Noise** is added in the same 1/16-point units (a `rand()`-driven jitter
of up to ±`noise` per leaf evaluation); win scores are never jittered.
- **Win scores**: `AI_INF = 20000`; `winScore(capture, ply, rootWins)` ranks
  a base capture (`AI_INF`) above a stalemate win (`AI_WIN_STUCK =
  AI_INF - 4000`), and each ply of delay costs `AI_WIN_PLY_PENALTY = 100`.
  The smallest win score (15700) still dominates any evaluation.

## Two engines, four configs

L2–L4 run the minimax engine (`aiRootMoveScore` → `aiMinimax` with
alpha-beta pruning, move sorting and `winScore` ranking); L1 runs the
rollout engine (`aiRootMoveScore` → `aiRollout`, see [Engine: rollout
(L1)](#engine-rollout-l1)). A level is just one entry of the `aiConfigs`
table (`core.h`/`core.cpp`):

| Level | depth | beam | noise (±1/16 pt) | blunder ε | debut picks | character |
|-------|-------|------|------------------|-----------|-------------|-----------|
| L1 | rollout ≤ 64 plies | — | ±10 | 25% | 4 | plays each move out to a win/stalemate, L2-style knobs |
| L2 | 2 | all | ±10 | 25% | 4 | sees the opponent's best reply |
| L3 | 3 | 6 | ±4 | 10% | 4 | 3-ply tactician, rare blunders |
| L4 | 4 | 6 | ±4 | 5% | 4 | full strength, occasional slips |

- **depth** — plies searched (the root move counts as one). Odd depths end
  the search with the opponent to move, so the static eval is optimistic
  about the AI's own position: shallow levels grab pieces greedily and miss
  recaptures — a plausible beginner style. Even depths (L2, L4) keep
  eval-parity.
- **beam** — candidate moves considered at minimizing nodes (sorted by
  distance to the mover's target bottle; 0 = all). Mostly a speed knob for
  the deep levels.
- **noise** — random jitter (`rand()`-driven) added to every leaf
  evaluation, amplitude in the same 1/16-point units as the eval table (for
  rollouts: to the score of ply-capped, undecided rollouts).
  Blurs material/positional judgment. Win scores are never jittered, so
  forced wins stay sharp at every level.
- **blunderPct** — percent chance to play a uniformly random legal move
  instead of the searched choice (root only).
- **debutPick** — on a player's first move of the game (`GameState.moveCount`
  is 0 for P0's debut, 1 for P1's), the `debutPick` best-scoring root moves
  are tied for the choice and one is picked uniformly at random instead of
  the single best; `1` = always the best. Strong levels (L3/L4) open
  repetitively otherwise — their best-scoring openers differ by small
  systematic margins the leaf noise rarely overturns. Root alpha-beta
  pruning is skipped on debuts so every score is exact.

`rand()` is seeded with `gb.frameCount` in `setup()`. `tests/ai_params.cpp`
verifies that every knob changes play and that `aiSelectMove` dispatches
through the table.

## Engine: minimax with alpha-beta

**Strategy:** depth-`cfg.depth` minimax with alpha-beta pruning and move
sorting.

Note: `players`, `validMoves`/`validMoveCount` and the per-level move-list
snapshots live outside `GameState` (see `doc/architecture.md`), and `Move`
packs to 2 bytes, so the 73-byte state clones fit in the AVR's 2 KB SRAM at
depth 4. The current player is read from `board.curPlayer` (no heuristic).

### Algorithm

```
aiSearch(gs, cfg):                     // one-shot wrapper
    if aiSearchBegin(gs, cfg, &move): return move  // blunder / no moves
    while not aiSearchStep(gs, &move): {}  // one root move scored per step
    return move

aiSearchBegin(gs, cfg):
    if rand()%100 < cfg.blunderPct:
        return a uniformly random valid move   // blunder, done immediately
    snapshot validMoves into aiMoveLists[0]
    debut = cfg.debutPick > 1 and it is the side to move's first move
    reset root state (index, bestMove, bestScore, alpha)

aiSearchStep(gs):                      // scores ONE root subtree per call
    move = aiMoveLists[0][index++]
    score = rootMoveScore(gs, move)    // see below
    if debut: scores[index-1] = score  // exact scores, no pruning
    track bestMove/bestScore/alpha as in a plain root loop
    if more root moves remain: return "incomplete"
    if debut:
        partial-sort moves by scores descending
        return one of the top cfg.debutPick moves, uniformly at random
    return bestMove

rootMoveScore(gs, move):               // one root move, both engines
    applyMove(gs, move, cloned)
    if cloned.winner: return winScore(...)     // immediate win
    if engine == Rollout: return rollout(cloned)
    return minimax(cloned, depth=cfg.depth-1, isMax=False,
                   debut ? -INF : alpha, INF, rootColor, cfg)

minimax(board, depth, isMaximizing, alpha, beta, rootColor, cfg):
    if depth <= 0:
        return evaluate(board, rootColor) + rand_jitter(cfg.noise)

    current = board.curPlayer              // set by applyMove
    valid = current player's moves in the validMoves global
    if valid is empty:
        return winScore(capture=false, ply, !isMaximizing)  // defeated

    sort valid by score descending          // alpha-beta optimization

    best = (isMaximizing ? -INF : INF)
    for move in (valid if maximizing else top-cfg.beam-candidates):
        cloned = board
        applyMove(board, move, cloned)
        if cloned.winner != Piece::None:
            return winScore(capture, ply, rootWins)  // forced win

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
| **Depth** | `cfg.depth` plies (L4: 4 = 1 root + 3) |
| **Pruning** | Alpha-beta, sorts moves by score first |
| **Branching limit** | Minimizing player: top `cfg.beam` candidates (L3/L4: 6) |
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

With the original noise-free config, L4 was fully deterministic (fixed move
ordering, no randomness) and each start layout played out identically every
run (measured at a 100 000-move cap):

| Layout | Outcome | Moves |
|--------|---------|-------|
| 0 | **stalemate** — endless shuffle, no winner | > 100 000 |
| 1 | **P0 wins** (first player) — P1 left stuck | 17 |
| 2 | **stalemate** — endless shuffle, no winner | > 100 000 |
| 3 | **P1 wins** (second player) — base capture | 20 |

The current L4 config (±4 noise, 5% blunder) makes mirror games vary:
`tests/ai_matrix.cpp` reports ~53/47 over 100 games with no systematic
first-player advantage. The setup screen defaults to layout 0.

## Engine: rollout (L1)

L1 does not search a tree — it **plays every root move out** and keeps the
best outcome. The root loop is the shared incremental one (see the
algorithm above): `rootMoveScore` routes each root move to `rollout`, the
debut top-pick and best-move selection are identical to the minimax path:

```
rollout(board, rootColor, cfg):        // iterative — costs no stack per ply
    while ply <= cfg.rolloutPly:       // 64 for L1
        mover = curPlayer(board)       // applyMove keeps validMoves current
        pick the move minimizing distance of its destination to the
        mover's target bottle; ties broken uniformly at random
        applyMove(board, pick, next); board = next
        if board.winner: return winScore(capture, ply, mover == rootColor)
        ++ply
    return aiLeafScore(board) + noise  // ply cap: undecided
```

Key properties:

- **Greedy race policy** — each side minimizes the Chebyshev distance to its
  own target bottle, ties random. Rollouts therefore see forced captures and
  stalemate wins that the old 2-ply minimax missed.
- **Iterative, not recursive** — one 73-byte clone per ply, reusing the
  `validMoves`/`aiMoveLists` globals: stack cost is *below* the depth-3
  minimax path, and the effective "depth" (64 plies) is free.
- **Noise semantics** — wins rank with `winScore` (never jittered); only
  ply-capped, undecided rollouts get the jittered leaf evaluation, so
  `cfg.noise` blurs exactly what the policy could not decide.
- **Shared knobs** — `blunderPct` runs in `aiSearchBegin` before the root
  loop, and the debut top-pick works exactly like on the minimax path (the
  rollout scores are already computed per root move, so the partial sort is
  free), so L1 keeps the same root-level variety machinery as the minimax
  levels (L1 currently borrows L2's noise/blunder values for a fair engine
  comparison).

## Incremental root search

The root loop scores one root move at a time, and that loop is exposed to
the UI as `aiSearchBegin(gs, cfg, &move)` / `aiSearchStep(gs, &move)`;
`aiSearch` is the one-shot wrapper that drives it to completion. `begin`
prepares the search (blunder check, root snapshot in `aiMoveLists[0]`,
debut flag) and returns true only when the choice is already known
(blunder or no legal moves); each `step` scores one more root subtree and
returns true with the final move. All state between steps is scalar — the
root snapshot lives in `aiMoveLists[0]`, the debut scores in
`aiRootScores`, the rest in a small `aiRoot` struct — and `gs` must not
change across the search, so the sketch drives one `step` per frame from
`handleAiTurn()`: the board keeps drawing and buttons keep polling while a
deep search runs. One step is one root subtree (a whole minimax subtree or
a whole rollout) — the natural yield point; subdividing inside
`aiMinimax` would need an explicit-stack rewrite. An L4 debut (the
unpruned root) took 2–3 s as a single blocking call on the AVR; with
stepping, input and rendering stay responsive between subtrees.
`tests/ai_step.cpp` verifies the stepped search picks exactly what
`aiSearch` picks.

## Comparison Table

| Level | depth | beam | noise | blunder ε | Lookahead | Speed |
|-------|-------|------|-------|-----------|-----------|-------|
| L1 | rollout ≤ 64 | — | ±10 | 25% | full-game rollouts | Fast |
| L2 | 2 | all | ±10 | 25% | opponent reply | Instant |
| L3 | 3 | 6 | ±4 | 10% | 2-move combos | Fast |
| L4 | 4 | 6 | ±4 | 5% | full turn-pairs | Slow |

## Status & Usage

All four levels dispatch through `aiSearch` and are tuned by the `aiConfigs`
table — L2–L4 share the minimax engine (`aiMinimax`), L1 the rollout engine
(`aiRollout`). The setup screen
(`Phase::Setup`) picks the levels and layout — defaults `players[0]` Human,
`players[1]` = `AI_Level::L4`, layout 0 — and persists them in EEPROM; the
start menu's Play begins the game, and BTN_C on the board opens the pause
menu whose Exit returns to the start menu. The AI is driven by the
`Phase` state machine:
after each move `advanceTurn()` enters `Phase::AiTurn`, and `handleAiTurn()`
waits the moving level's `AI_DELAY_FRAMES` pause (strong levels pause less),
then replays the chosen move as button presses
(see `doc/architecture.md`).

Host-side regression tests live in `tests/` (see `tests/README.md`). Note:
older matrix results showing L3 beating L4 were an artifact of an
`aiMinimax1` bug — `applyMove` overwrites the global move list mid-loop, so
L3 sometimes played the *opponent's* pieces; the move list is now
snapshotted before simulation (`ai_legal.cpp` checks every move). L4 wins
100% against L3 on both sides since the fix.
