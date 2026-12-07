#!/usr/bin/env python3
"""Extract the pure game logic from src/gamebuino/top_cap/top_cap.ino into
tests/logic.h so it can be compiled and tested on the host.

Strips the Gamebuino UI (drawing, input, setup/loop) and adds the forward
declarations that the Arduino toolchain normally generates via its ctags pass.
"""
import re
import sys
from pathlib import Path

REPO = Path(__file__).resolve().parent.parent
SRC = REPO / "src/gamebuino/top_cap/top_cap.ino"
OUT = Path(__file__).resolve().parent / "logic.h"

# Functions that touch the hardware/UI and must not be compiled on the host.
UI_FUNCTIONS = [
    "setup",
    "loop",
    "drawBoard",
    "drawPieceSelection",
    "handleHumanTurn",
    "handleAiTurn",
    "handleGameOver",
    "adjustDirSel",
    "movePiece",
]

# Forward declarations ( Arduino generates these automatically for .ino files).
PROTOTYPES = """
void initGame(uint8_t posIndex);
bool isAi(Piece player);
void advanceTurn();
void applyMove(const GameState &gs, const Move &m, GameState &newState);
bool relPos(uint8_t srcX, uint8_t srcY, Direction dir, uint8_t distance, uint8_t &outX, uint8_t &outY);
bool canMoveTo(GameState &gs, uint8_t x, uint8_t y, Piece player);
void updateValidMoves(GameState &gs);
Move aiSelectMove(const GameState &gs);
void targetBottle(Piece player, uint8_t &bx, uint8_t &by);
uint8_t chebyshevDist(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);
float straightLen(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);
Move aiRandom(const GameState &gs);
Move aiGreedy(const GameState &gs);
Move aiMinimax1(const GameState &gs);
float aiEvaluate(const GameState &gs, Piece rootColor);
float aiMinimax(const GameState &board, uint8_t depth, bool maximizing, float alpha, float beta, Piece rootColor);
Move aiMinimax4(const GameState &gs);
"""


def cut_function(src: str, name: str) -> str:
    """Remove the top-level function definition `name` from src."""
    m = re.search(r"^[A-Za-z_][\w :&*<>,]*\b" + name + r"\([^;]*?\) \{", src, re.M)
    if not m:
        print(f"WARNING: function {name!r} not found", file=sys.stderr)
        return src
    depth = 0
    k = src.index("{", m.end() - 1)
    while True:
        if src[k] == "{":
            depth += 1
        elif src[k] == "}":
            depth -= 1
        if depth == 0:
            break
        k += 1
    return src[: m.start()] + src[k + 1 :]


def main() -> None:
    src = SRC.read_text()
    for fn in UI_FUNCTIONS:
        src = cut_function(src, fn)

    src = src.replace(
        "#include <Gamebuino.h>",
        "#include <cstdint>\n#include <cstdlib>\n#include <cmath>\n"
        "typedef uint8_t byte;\n"
        "#define PROGMEM\n"
        "#define pgm_read_byte(p) (*(const uint8_t*)(p))\n",
        1,
    )
    src = src.replace("Gamebuino gb;\n", "")
    src = src.replace("srand(gb.frameCount);\n", "")
    anchor = "uint8_t aiDelay = 0;"
    assert anchor in src, "anchor not found; generator needs updating"
    src = src.replace(anchor, anchor + "\n" + PROTOTYPES, 1)

    OUT.write_text(src)
    print(f"wrote {OUT}")


if __name__ == "__main__":
    main()