# AGENTS.md

Top-Cap on Gamebuino: an Arduino/C++ sketch implementing the bottle-cap board
game. This file routes agents to the right documentation.

## Routing

| Topic | Read |
|-------|------|
| Game rules, board setup, win/loss conditions | `doc/rules.md` |
| AI difficulty levels and their algorithms | `doc/strategy.md` |
| Code structure, state machine, move engine | `doc/architecture.md` |
| Build, run, simulate | `doc/architecture.md` § Build & Run |

## Repository Map

```
doc/                          documentation (read the table above)
src/gamebuino/
  top_cap/top_cap.ino         the entire game — all logic, AI, rendering
  Makefile                    arduino-cli build (fqbn arduino:avr:uno)
  build/, bin/                generated artifacts, do not edit
.vscode/                      editor config (see Formatting below)
.clang-format                 formatter configuration
```

The project is a single translation unit: there are no headers or separate
modules. Look for whole-game concerns in `top_cap.ino` before assuming a
file exists elsewhere.

## Formatting — required

**Run `clang-format` on every edited source file before finishing.** Config
is `.clang-format` (LLVM-based, 4-space indent, 80-column limit); VS Code
applies it on save via `.vscode/settings.json`.

```sh
clang-format -i src/gamebuino/top_cap/top_cap.ino
```

## Build & Verify

Compile after any source change; the sketch must build clean.

```sh
cd src/gamebuino && make all      # compile only → bin/TOP_CAP.HEX (no emulator)
make sim                          # build + launch Simbuino4Web simulator
```

## Notes

- Game state is POD-only by design so AI search levels can snapshot with a
  plain struct assignment; keep new state POD-friendly.
- AI levels are selected in `initGame` (P1 is currently hardcoded to `L1`).
