# Top Cap for Gamebuino Classic

A Gamebuino Classic (Arduino/ATmega328) port of **Top Cap**, the 2-player
puzzle game by Enrico Gandolfo (Thunder Gryph Games, 2024).

Move your bottle caps across the 6×6 board and land one on your opponent's
corner bottle to win. Each cap moves in a straight line (orthogonal or
diagonal) a number of spaces equal to the caps adjacent to it — counting
*both* colors. Moves can't land on or jump over other caps, and if you have
no legal move on your turn, you lose. A light game with real puzzle depth.

|  |  |  |
|-|-|-|
| ![screenshot](screenshots/TOP_CAP.2026-12-20-20-49-48.png) | ![screenshot](screenshots/TOP_CAP.2026-12-20-20-49-57.png) | ![screenshot](screenshots/TOP_CAP.2026-12-20-20-50-02.png) |
| ![screenshot](screenshots/TOP_CAP.2026-12-20-20-50-16.png) | ![screenshot](screenshots/TOP_CAP.2026-12-20-20-50-26.png) | ![screenshot](screenshots/TOP_CAP.2026-12-20-20-50-41.png) |

- Original game: <https://boardgamegeek.com/boardgame/381021/top-cap>
- Rules, board setup and win/loss conditions: [doc/rules.md](doc/rules.md)

## Features

- A human plays as P0 against an AI opponent (levels L1–L4) on one
  Gamebuino Classic; L1 runs a rollout engine and L2–L4 a minimax
  engine, each tuned by depth, beam width, evaluation noise and blunder
  rate ([doc/strategy.md](doc/strategy.md)). P0 can be set to an AI
  level too, so AI-vs-AI games work
- 32 start layouts selectable in-game
- Adjustable speed, persistent settings (EEPROM), win statistics
- Animated AI moves (replayed as button presses) and piece slides
- In-game help pages covering the rules

## Build & Run

Requires [arduino-cli](https://arduino-cli.dev) with the `arduino:avr`
platform and the Gamebuino library.

```sh
cd src/gamebuino
make all      # compile → bin/TOP_CAP.HEX
make sim      # build + launch the Simbuino4Web simulator (not included)
```

Copy `bin/TOP_CAP.HEX` to Gamebuino Classic SD card.

## Tests

Host-side tests compile the same `core.cpp` the sketch uses and exercise the
rules and all AI levels; see [tests/README.md](tests/README.md).

```sh
cd tests && ./run.sh
```

## Documentation

| Topic | File |
|-------|------|
| Game rules, board setup, win/loss conditions | [doc/rules.md](doc/rules.md) |
| Code structure, state machine, move engine | [doc/architecture.md](doc/architecture.md) |
| AI difficulty levels and their algorithms | [doc/strategy.md](doc/strategy.md) |
| Start layout design | [doc/start_positions.md](doc/start_positions.md) |
| Deferred optimization ideas | [doc/future_optimizations.md](doc/future_optimizations.md) |

## Credits

- Original game design: Enrico Gandolfo
- Gamebuino port, AI and implementation: see the git history