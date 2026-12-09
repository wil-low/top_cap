# AGENTS.md

Top Cap on Gamebuino: an Arduino/C++ sketch implementing the bottle-cap board
game. This file routes agents to the right documentation.

## Routing

| Topic | Read |
|-------|------|
| Game rules, board setup, win/loss conditions | `doc/rules.md` |
| AI difficulty levels and their algorithms | `doc/strategy.md` |
| Start-layout selection and adding new positions | `doc/start_positions.md` |
| Code structure, state machine, move engine | `doc/architecture.md` |
| Deferred optimization ideas (not to-dos) | `doc/future_optimizations.md` |
| Build, run, simulate | `doc/architecture.md` § Build & Run |

## Repository Map

```
doc/                          documentation (read the table above)
tests/                        host-side logic/AI tests (see tests/README.md)
src/gamebuino/
  top_cap/top_cap.ino         Gamebuino UI: phase state machine, input,
                              rendering
  top_cap/core.h, core.cpp    pure game logic: rules, move engine, AI
  top_cap/progmem.h           PROGMEM constants: sprites, menus, help pages
  Makefile                    arduino-cli build (fqbn arduino:avr:uno)
  build/, bin/                generated artifacts, do not edit
.vscode/                      editor config (see Formatting below)
.clang-format                 formatter configuration (not run automatically)
```

The pure game logic lives in `core.h`/`core.cpp` (no Arduino dependencies),
compiled into both the sketch and the host-side tests; `top_cap.ino` holds
only the Gamebuino UI layer.

## Formatting

Do **not** run `clang-format` — match the existing style by hand (LLVM-based,
4-space indent, 80-column limit; `.clang-format` is kept for editor
on-save only).

## Build & Verify

Compile after any source change; the sketch must build clean.

```sh
cd src/gamebuino && make all      # compile only → bin/TOP_CAP.HEX (no emulator)
make sim                          # build + launch Simbuino4Web simulator
```

## Git

Never use `git add -A` — stage only the specific files you changed.

## Notes

- Game state is POD-only by design so AI search levels can snapshot with a
  plain struct assignment; keep new state POD-friendly.
- The app starts on the title screen with the start menu (Play / Settings /
  Statistics / Help): Play begins a new game with the settings loaded from
  EEPROM. Settings opens the setup screen (`Phase::Setup`) to pick P0/P1
  levels, the start layout and the speed; PRESS A there saves the settings
  and returns to the start menu. BTN_C on the board opens the pause menu
  (Resume / Statistics / Help / Exit); Exit leaves the game and shows the
  start menu.
