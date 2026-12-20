# Top Cap Architecture

Gamebuino (Arduino/ATmega328) implementation of Top Cap — see
[rules.md](rules.md) for the game and [strategy.md](strategy.md) for the AI
design.

## Repository Layout

```
doc/                    project documentation
src/gamebuino/
  top_cap/top_cap.ino   Gamebuino UI: phase state machine, input, rendering
  top_cap/core.h/.cpp   pure game logic: rules, move engine, AI
  Makefile              build with arduino-cli (avr:uno)
  build/                build artifacts
  bin/TOP_CAP.HEX       flashable firmware
```

The pure game logic lives in `core.h`/`core.cpp` (no Arduino dependencies)
and is compiled as-is into the sketch and the host-side tests; `top_cap.ino`
holds only the Gamebuino UI layer, structured top-down: `setup`/`loop` →
phase state machine → input handlers → rendering helpers.

## Entry Points

- `setup()` — `gb.begin()`, loads the saved settings from EEPROM, seeds
  `rand()` with `gb.frameCount`, shows the title screen and the start menu
  (Play / Statistics / Help); Play opens the setup screen, whose BTN_A
  starts a new game.
- `loop()` — on each `gb.update()` tick, dispatches to the handler for the
  current `Phase`, then draws the setup screen or the board. BTN_C on the
  board opens the pause menu (Resume / Statistics / Help / Exit).

## Data Model

All state is plain-POD structs, so state snapshots are simple assignments
(`newState = gs`) — this is what makes the AI's clone-and-simulate levels
(`strategy.md` L3/L4) cheap.

| Type | Purpose |
|------|---------|
| `Piece` | `None`, `P0`, `P1`, `Bottle0`, `Bottle1` — board cell occupancy |
| `Direction` | 8 compass directions; bit index *k* = `(1 << k)` bitmask |
| `AI_Level` | `Human`, `L1`, `L2`, `L3`, `L4` |
| `Phase` | `Setup`, `HumanTurn`, `AiTurn`, `GameOver`, `Help`, `Statistics` — state machine states |
| `Cell` | `player` + per-piece move data: `distance` (exact step count = adjacent cap count) and `dir` (bitmask of directions this piece can legally move). `player` and `distance` pack 4 bits each; `Cell` is 2 bytes. |
| `Move` | `{srcX, srcY, dstX, dstY}` — the atomic action the engine and AI exchange. Coordinates pack 4 bits each; `Move` is 2 bytes. |
| `Player` | `id`, `level`, win/loss counters |
| `GameState` | `board[6][6]` (72 B) plus one packed byte: `curIsP1` (1-bit turn flag, accessed via `curPlayer()`/`setCurPlayer()`), `winner` (3 bits, keeps `Piece` values so captures stay distinguishable from stalemate wins), `p0Moved`/`p1Moved` (debut detection) — 73 bytes, kept lean so AI search clones stay cheap |

`players[2]`, `validMoves[4*8]` / `validMoveCount` (for `curPlayer`) and the
L4 search's per-level move-list snapshots (`aiMoveLists`) are globals in
`core.cpp`, outside `GameState`.

Board coordinates are `(x, y)` with the board drawn at `BOARD_X, BOARD_Y`
with `CELL_SIZE`-px cells. Fixed corners: `Bottle0` at `(0, BOARD_SIZE-1)`,
`Bottle1` at `(BOARD_SIZE-1, 0)`.

Sixteen start layouts (`startPos[]` in `core.cpp`, one unified PROGMEM area,
read through `getStartPositionByte`, indexed by `startPosition`); the first
implement the setup variants from rules.md, the rest are alternates. Each
layout is 4 bytes: P0's pieces only (one byte per piece, packing the
(x, y) coordinate into nibbles, `x << 4 | y`); P1's pieces are the 180-degree
rotation, derived by the accessor.

## State Machine

`loop()` switches on the global `phase`:

```
  startup menu / pause-menu Exit
            │
            ▼
        Setup ◄── choose P0/P1 levels, layout + speed
            │ PRESS A → save EEPROM, start menu
            │   └─ Play → initGame()
            ▼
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
```

- `advanceTurn()` is the single transition function: `winner` set →
  `GameOver`; otherwise next `curPlayer` is an AI (`isAi()`) → `AiTurn`
  (arming `aiDelay = aiDelayFor(curPlayer)` — the moving level's
  `AI_DELAY_FRAMES` entry scaled by SPEED, so the position is visible; else `HumanTurn`.
- `initGame()` computes the starting phase from the levels picked on the
  setup screen; the pause menu's Exit runs `enterSetup()` (cancels any
  running move animations) and shows the start menu. The pause menu remembers
  the game phase it was opened from (`boardPhase`); Resume restores it, so a
  Help/Statistics visit from the pause menu cannot leave the game stuck on
  the help or statistics screen; BTN_A/BTN_C on a help or statistics screen
  opened from the pause menu resume the game directly, and the same buttons
  re-display the start menu when the screen was opened from there. A running
  slide animation is frozen while the help/statistics screens are shown
  and only committed when the game phase is active again. The setup selections
  are saved to EEPROM (one byte per row, addresses 0–3) when the game
  starts from the setup screen and loaded at boot. The statistics screen shows the
  finished-game count per player pair (rows = P1's level 1–4, columns = P0's
  choice H/1–4); each cell holds 4 bytes from EEPROM address 4 on — games
  played + games won, 2 bytes each (little-endian), saturating at 65535.
  `countStatsGame(p0Won)` in `advanceTurn()` bumps the pair's RAM counters
  and rewrites that cell's 4 bytes at the end of each game. The screen has
  two pages — ALL GAMES and WON BY P0 (the first player's wins) —
  flipped with LEFT/RIGHT like the help pages; BTN_A/BTN_C leave as on the
  help screens.
- At game over, the winner's P0/P1 text blinks on a 1 s cadence (baseline;
  the cadence is scaled by the SPEED setup row); BTN_A
  starts a new game with the current setup. In AI-vs-AI games
  (`players[0]` is not Human), the game also restarts automatically with the
  same setup after the winner text has blinked 3 times (~6 s); BTN_C still
  interrupts with the pause menu.

## Move Engine

- `updateValidMoves(gs)` — recomputes everything from the board: for each
  piece, counts adjacent caps of both colors (`distance`), builds the
  `dir` bitmask of geometrically legal directions, prunes directions blocked
  along the path at the exact distance, then appends `Move`s of `curPlayer`
  pieces to the globals `validMoves` / `validMoveCount`. Called after every
  move and at setup; a `validMoveCount == 0` for `curPlayer` means defeat.
- `canMoveTo()` — a destination is passable if empty or the *opponent's*
  bottle (landing there wins; one's own bottle is a wall).
- `relPos()` — destination cell for a direction + distance, with bounds
  check.
- `applyMove(gs, move, newState)` — the only mutator: copies `gs`, applies
  the move, sets `winner` on bottle capture or (if no legal moves remain)
  defeat, flips `curPlayer`, and runs `updateValidMoves`.
- `movePiece()` — human-facing wrapper: validates the selected piece and
  direction, then delegates to `applyMove`. Optional `outMove` returns the
  applied `Move` for the UI.

A confirmed move is shown as a slide animation (0.5 s at baseline speed,
ease-in/out; duration scaled by the SPEED setup row) before
it is committed: `gameState` stays untouched while the piece slides, the
post-move state is held aside and committed (with `advanceTurn()`) when the
slide ends; input is ignored during the slide.

## AI

`aiSelectMove(const GameState &gs)` dispatches on the AI player's level
through the `aiConfigs` table; see [strategy.md](strategy.md) for the
parameters and algorithms:

- The root search is incremental: `aiSearchBegin`/`aiSearchStep` score one
  root subtree per call so the UI keeps drawing and polling input during a
  deep search (`aiSearch` is the one-shot wrapper; see
  [strategy.md](strategy.md)). Each root move is scored by the level's
  engine — minimax with alpha-beta pruning and move sorting (L2–L4) or a
  greedy race rollout (L1). A level's `AIConfig` sets depth, beam width,
  leaf-eval noise and blunder chance (L1: full-game rollouts, sloppy …
  L4: depth 4, occasional slips).
- Because `applyMove` overwrites the global `validMoves`, each search level
  keeps its own sorted snapshot in `aiMoveLists[4]` (level 0 is the root;
  deeper minimax levels use levels 1..3).

RAM budget: globals use ~1.3 KB of the ATmega328's 2 KB, leaving ~730 B for
the stack. Read-only tables (start layouts `startPos`,
`EVAL_VALUE`, `LEVEL_BADGE`) live in flash via PROGMEM; the debut root-score
buffer `aiRootScores` is a static global for the same reason — no stack
pressure. The worst-case L4 stack chain (`main` → `aiSearch` → 3×
`aiMinimax` → `aiLeafScore` + `rand`) uses ~460 B: `aiMinimax` scores
children at depth 1 directly via `aiLeafScore` instead of recursing into
depth 0, which keeps one ~108 B search frame (each frame carries a 73-byte
`GameState` clone) off the deepest point of the recursion. A depth-4 search
that overflows the stack corrupts game state and freezes the AI turn (this
was observed as L4-vs-L4 stack corruption before the flash tables and the
leaf-scoring change freed the headroom) — keep new read-only tables in
PROGMEM and UI strings in `F(...)`.

`handleAiTurn()` waits out `aiDelay`, then drives the incremental root
search (`aiSearchBegin`/`aiSearchStep`, one root subtree per frame, tracked
by the `aiThinking` flag) instead of the one-shot `aiSelectMove`, so the
board keeps redrawing and buttons keep polling while a deep — or unpruned
debut — search runs; when the search completes it animates the move as
human input: a script of button presses (cursor walk
to the piece, `B` to pick the direction, `A` to confirm) is replayed every
`aiKeyInterval` frames through `pressButton()`, the same handler the human
input uses. All four timing knobs — AI pause, key interval, slide duration
and the game-over blink cadence — scale with the SPEED setup row (1 =
slowest, 4 = fastest) via `applySpeed()`; the baseline constants
(`AI_DELAY_FRAMES` — a per-level table, so strong levels pause less than
weak ones, `AI_KEY_INTERVAL_FRAMES`, `SLIDE_FRAMES`,
`OVERLAY_PERIOD_FRAMES`) apply at SPEED 3.
The `A` press applies the move and transitions via `advanceTurn()`.

## Rendering

Pure immediate-mode drawing each frame; no caching.

- `drawBoard()` — grid lines, pieces (P0 hollow, P1 filled), bottle bitmaps
  (`spr_bottle0/1` in PROGMEM), then calls `drawPieceSelection()`. At game
  over, the deciding pieces blink in sync with the winner's P0/P1 text:
  the last-moved piece after a bottle capture, or all of the rival's pieces
  after a stalemate win.
- `drawPieceSelection()` — whose-turn marker (blinking the winner's P0/P1
  text at game over), corner marks on the cursor cell, valid-move dots for
  the selected piece, and a direction highlight (`dirSel`).

## Input (human turn)

Arrows move the cursor (`adjustDirSel()` keeps `dirSel` on a legal
direction), **B** cycles direction, **A** confirms the move. In `GameOver`,
**A** starts a new game with the current setup and **C** returns to Setup.

## Build & Run

`make all` in `src/gamebuino/` compiles with `arduino-cli --fqbn
arduino:avr:uno` into `build/` and copies `bin/TOP_CAP.HEX` into the
Simbuino4Web simulator directory — it builds only and does not launch the
emulator. `make sim` builds and then launches the simulator; `make clean`
removes artifacts.
