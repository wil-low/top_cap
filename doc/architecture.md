# Top-Cap Architecture

Gamebuino (Arduino/ATmega328) implementation of Top-Cap — see
[rules.md](rules.md) for the game and [strategy.md](strategy.md) for the AI
design.

## Repository Layout

```
doc/                    project documentation
src/gamebuino/
  top_cap/top_cap.ino   entire game: logic, AI, rendering
  Makefile              build with arduino-cli (avr:uno)
  build/                build artifacts
  bin/TOP_CAP.HEX       flashable firmware
```

Everything lives in a single translation unit (`top_cap.ino`), structured in
layers top-down: `setup`/`loop` → phase state machine → input handlers and
AI → move engine → rendering helpers.

## Entry Points

- `setup()` — `gb.begin()`, seeds `rand()` with `gb.frameCount`, starts a
  game via `initGame(startPosition)`.
- `loop()` — on each `gb.update()` tick, dispatches to the handler for the
  current `Phase`, then redraws the board.

## Data Model

All state is plain-POD structs, so state snapshots are simple assignments
(`newState = gs`) — this is what makes the AI's clone-and-simulate levels
(`strategy.md` L3/L4) cheap.

| Type | Purpose |
|------|---------|
| `Piece` | `None`, `P0`, `P1`, `Bottle0`, `Bottle1` — board cell occupancy |
| `Direction` | 8 compass directions; bit index *k* = `(1 << k)` bitmask |
| `AI_Level` | `Human`, `L1`, `L2`, `L3` |
| `Phase` | `HumanTurn`, `AiTurn`, `GameOver` — state machine states |
| `Cell` | `player` + per-piece move data: `distance` (exact step count = adjacent cap count) and `dir` (bitmask of directions this piece can legally move) |
| `Move` | `{srcX, srcY, dstX, dstY}` — the atomic action the engine and AI exchange |
| `Player` | `id`, `level`, win/loss counters |
| `GameState` | `board[6][6]`, `curPlayer`, `players[2]`, `winner`, and the precomputed `validMoves[4*8]` / `validMoveCount` for `curPlayer` |

Board coordinates are `(x, y)` with the board drawn at `BOARD_X, BOARD_Y`
with `CELL_SIZE`-px cells. Fixed corners: `Bottle0` at `(0, BOARD_SIZE-1)`,
`Bottle1` at `(BOARD_SIZE-1, 0)`.

Four start layouts (`pos0`–`pos3` in PROGMEM, indexed by `startPosition`)
implement the setup variant from rules.md plus one alternate.

## State Machine

`loop()` switches on the global `phase`:

```
            initGame / advanceTurn
  ┌──────────► HumanTurn ──BTN_A+valid──► advanceTurn()
  │                │                        │
  │                │ (no winner)   ┌────────┴────────┐
  │                └───────────────► AiTurn ◄── curPlayer is AI
  │                                   │  (waits aiDelay frames)
  │            advanceTurn()          ▼
  │   ┌───────────────────────── applyMove → advanceTurn()
  │   │                              │
  ▼   ▼                              │
 GameOver ◄──── winner != None ──────┘
   │
   └── BTN_C → initGame()
```

- `advanceTurn()` is the single transition function: `winner` set →
  `GameOver`; otherwise next `curPlayer` is an AI (`isAi()`) → `AiTurn`
  (arming `aiDelay = AI_DELAY_FRAMES` so the position is visible); else
  `HumanTurn`.
- `initGame()` computes the starting phase the same way (P0 human, P1 AI).

## Move Engine

- `updateValidMoves(gs)` — recomputes everything from the board: for each
  piece, counts adjacent caps of both colors (`distance`), builds the
  `dir` bitmask of geometrically legal directions, prunes directions blocked
  along the path at the exact distance, then appends `Move`s of `curPlayer`
  pieces to `gs.validMoves`. Called after every move and at setup; a
  `validMoveCount == 0` for `curPlayer` means defeat.
- `canMoveTo()` — a destination is passable if empty or the *opponent's*
  bottle (landing there wins; one's own bottle is a wall).
- `relPos()` — destination cell for a direction + distance, with bounds
  check.
- `applyMove(gs, move, newState)` — the only mutator: copies `gs`, applies
  the move, sets `winner` on bottle capture or (if no legal moves remain)
  defeat, flips `curPlayer`, and runs `updateValidMoves`.
- `movePiece()` — human-facing wrapper: validates the selected piece and
  direction, then delegates to `applyMove`.

## AI

`aiSelectMove(const GameState &gs)` dispatches on the AI player's level
(patterned on braverats' `ai_move()`):

- **L1 (implemented):** uniform random choice from `gs.validMoves`
  (`rand() % validMoveCount`).
- L2–L4: planned — see strategy.md.

`handleAiTurn()` waits out `aiDelay`, selects via `aiSelectMove`, applies
via `applyMove`, then transitions with `advanceTurn()`.

## Rendering

Pure immediate-mode drawing each frame; no caching.

- `drawBoard()` — grid lines, pieces (P0 hollow, P1 filled), bottle bitmaps
  (`spr_bottle0/1` in PROGMEM), then calls `drawPieceSelection()`.
- `drawPieceSelection()` — whose-turn marker, winner display, corner marks
  on the cursor cell, valid-move dots for the selected piece, and a
  direction highlight (`dirSel`).

## Input (human turn)

Arrows move the cursor (`adjustDirSel()` keeps `dirSel` on a legal
direction), **B** cycles direction, **A** confirms the move. In `GameOver`,
**C** restarts.

## Build & Run

`make all` in `src/gamebuino/` compiles with `arduino-cli --fqbn
arduino:avr:uno` into `build/` and copies `bin/TOP_CAP.HEX` into the
Simbuino4Web simulator directory — it builds only and does not launch the
emulator. `make sim` builds and then launches the simulator; `make clean`
removes artifacts.
