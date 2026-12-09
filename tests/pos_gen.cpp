// Start-layout generator (host-side tool, not a regression test).
//
// Enumerates every 180-degree rotationally symmetric start layout — P1's
// pieces are the 180-degree rotation of P0's, like pos0..pos9 — and keeps
// the ones where:
//   * each side has more than MIN_MOVES opening moves,
//   * no piece is within MIN_DIST (Chebyshev) of the opponent's target
//     bottle (no "quick win" starts),
//   * no single move captures the opponent's bottle.
//
// Prints one block per qualifying layout: the ready-to-paste posN[] table
// plus an ASCII diagram. Diagram marks: 'W' P0 piece, 'B' P1 piece,
// 'b' Bottle1 (5,0), 'c' Bottle0 (0,5), '.' empty. Bottles are fixed, so
// they are omitted from the posN[] tables.
//
// Build & run:
//   g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
//       -o pos_gen pos_gen.cpp ../src/gamebuino/top_cap/core.cpp
//   ./pos_gen

#include "core.h"
#include <stdio.h>

const int MIN_MOVES = 12; // require > this many opening moves per side
const int MIN_DIST = 3;   // min Chebyshev distance piece -> rival bottle

struct Cand {
    uint8_t cells[4][2]; // P0 pieces as (x, y)
};

// Collect the P0 piece cells of an existing start layout, for de-dup.
static void existingCells(uint8_t posIndex, uint8_t out[4][2]) {
    GameState gs;
    setCurPlayer(gs, Piece::P0);
    gs.winner = Piece::None;
    initBoard(gs, posIndex);
    int n = 0;
    for (uint8_t x = 0; x < BOARD_SIZE && n < 4; ++x)
        for (uint8_t y = 0; y < BOARD_SIZE && n < 4; ++y)
            if (gs.board[x][y].player == Piece::P0) {
                out[n][0] = x;
                out[n][1] = y;
                ++n;
            }
}

// Smallest Chebyshev distance from any of the player's pieces to the
// opponent's target bottle.
static uint8_t minDistToBottle(const GameState &gs, Piece player) {
    uint8_t bx, by;
    targetBottle(player, bx, by);
    uint8_t best = BOARD_SIZE;
    for (uint8_t x = 0; x < BOARD_SIZE; ++x)
        for (uint8_t y = 0; y < BOARD_SIZE; ++y)
            if (gs.board[x][y].player == player) {
                uint8_t d = chebyshevDist(x, y, bx, by);
                if (d < best)
                    best = d;
            }
    return best;
}

// True when some valid move lands on the opponent's bottle (1-move win).
static bool hasInstantCapture(const GameState &gs) {
    uint8_t bx, by;
    targetBottle(curPlayer(gs), bx, by);
    for (uint8_t i = 0; i < validMoveCount; ++i)
        if (validMoves[i].dstX == bx && validMoves[i].dstY == by)
            return true;
    return false;
}

static void printDiagram(const GameState &gs) {
    for (uint8_t y = 0; y < BOARD_SIZE; ++y) {
        for (uint8_t x = 0; x < BOARD_SIZE; ++x) {
            char c;
            switch (gs.board[x][y].player) {
            case Piece::P0:
                c = 'W';
                break;
            case Piece::P1:
                c = 'B';
                break;
            case Piece::Bottle0:
                c = 'c';
                break;
            case Piece::Bottle1:
                c = 'b';
                break;
            default:
                c = '.';
                break;
            }
            putchar(c);
        }
        putchar('\n');
    }
}

int main() {
    // De-dup set: the start layouts already in core.cpp.
    const int KNOWN_LAYOUTS = 10;
    uint8_t known[KNOWN_LAYOUTS][4][2];
    for (int i = 0; i < KNOWN_LAYOUTS; ++i)
        existingCells(i, known[i]);

    // All non-bottle cells, ordered; pick 4-element combinations.
    uint8_t cellCount = 0;
    uint8_t cells[36][2];
    for (uint8_t x = 0; x < BOARD_SIZE; ++x)
        for (uint8_t y = 0; y < BOARD_SIZE; ++y)
            if (!(x == 0 && y == BOARD_SIZE - 1) &&
                !(x == BOARD_SIZE - 1 && y == 0)) {
                cells[cellCount][0] = x;
                cells[cellCount][1] = y;
                ++cellCount;
            }

    int found = 0;
    for (uint8_t a = 0; a + 3 < cellCount; ++a)
        for (uint8_t b = a + 1; b + 2 < cellCount; ++b)
            for (uint8_t c = b + 1; c + 1 < cellCount; ++c)
                for (uint8_t d = c + 1; d < cellCount; ++d) {
                    Cand cand = {{{cells[a][0], cells[a][1]},
                                  {cells[b][0], cells[b][1]},
                                  {cells[c][0], cells[c][1]},
                                  {cells[d][0], cells[d][1]}}};

                    // P1 = 180-degree rotation of P0; the rotated set must
                    // be disjoint from P0's (else two pieces share a cell).
                    uint8_t rot[4][2];
                    bool clash = false;
                    for (int i = 0; i < 4; ++i) {
                        rot[i][0] = BOARD_SIZE - 1 - cand.cells[i][0];
                        rot[i][1] = BOARD_SIZE - 1 - cand.cells[i][1];
                        for (int j = 0; j < 4 && !clash; ++j)
                            if (rot[i][0] == cand.cells[j][0] &&
                                rot[i][1] == cand.cells[j][1])
                                clash = true;
                    }
                    if (clash)
                        continue;

                    GameState gs;
                    setCurPlayer(gs, Piece::P0);
                    gs.winner = Piece::None;
                    for (uint8_t i = 0; i < BOARD_SIZE; ++i)
                        for (uint8_t j = 0; j < BOARD_SIZE; ++j)
                            gs.board[i][j].player = Piece::None;
                    gs.board[0][BOARD_SIZE - 1].player = Piece::Bottle0;
                    gs.board[BOARD_SIZE - 1][0].player = Piece::Bottle1;
                    for (int i = 0; i < 4; ++i)
                        gs.board[cand.cells[i][0]][cand.cells[i][1]].player =
                            Piece::P0;
                    for (int i = 0; i < 4; ++i)
                        gs.board[rot[i][0]][rot[i][1]].player = Piece::P1;

                    updateValidMoves(gs);
                    int movesP0 = validMoveCount;
                    bool capP0 = hasInstantCapture(gs);
                    if (movesP0 <= MIN_MOVES || capP0 ||
                        minDistToBottle(gs, Piece::P0) < MIN_DIST)
                        continue;

                    setCurPlayer(gs, Piece::P1);
                    updateValidMoves(gs);
                    int movesP1 = validMoveCount;
                    if (movesP1 <= MIN_MOVES || hasInstantCapture(gs) ||
                        minDistToBottle(gs, Piece::P1) < MIN_DIST)
                        continue;

                    // skip layouts already in core.cpp (same 4-cell set)
                    bool dup = false;
                    for (int k = 0; k < KNOWN_LAYOUTS && !dup; ++k) {
                        int n = 0;
                        for (int i = 0; i < 4; ++i)
                            for (int j = 0; j < 4; ++j)
                                if (known[k][i][0] == cand.cells[j][0] &&
                                    known[k][i][1] == cand.cells[j][1])
                                    ++n;
                        dup = (n == 4);
                    }
                    if (dup)
                        continue;

                    ++found;
                    printf("layout %d: %d opening moves per side, "
                           "min bottle distance P0=%u P1=%u\n",
                           found, movesP0, minDistToBottle(gs, Piece::P0),
                           minDistToBottle(gs, Piece::P1));
                    printDiagram(gs);
                    printf("    static const uint8_t posN[] POS_PROGMEM = "
                           "{/* P0: */");
                    for (int i = 0; i < 4; ++i)
                        printf(" 0x%02X,", (cand.cells[i][0] << 4) |
                                               cand.cells[i][1]);
                    printf("\n");
                    printf("                        /* P1: */");
                    for (int i = 0; i < 4; ++i)
                        printf(" 0x%02X,",
                               (rot[i][0] << 4) | rot[i][1]);
                    printf("};\n\n");
                }

    printf("%d qualifying layouts\n", found);
    return 0;
}