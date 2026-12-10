// Start-layout evaluator (host-side tool, not a regression test).
//
// Reads candidate layouts from stdin, one per line: the four P0 piece
// cells as "x0 y0 x1 y1 x2 y2 x3 y3" (P1 is the 180-degree rotation).
// For each layout it
//   * verifies the pos_gen quality criteria (more than MIN_MOVES opening
//     moves per side, no piece within MIN_DIST Chebyshev of the rival
//     bottle, no 1-move capture) and skips failing ones ("SKIP"),
//   * plays N mirror games with the given AI level and reports the result
//     line: opening moves per side, min bottle distance, P0/P1 wins and
//     move-limit games ("draw": games never draw, they end by capture or by
//     the side left without a legal move).
//
// Runs are deterministic and the AI noise stream continues from game to
// game within one process, so a layout's measured share wanders by about
// ±3 % between runs. For final pick decisions use 512 games per level at
// L4 and L2 (short samples mislead badly).
//
// See doc/start_positions.md for the position-picking workflow.
//
// Build & run (from tests/):
//   g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
//       -o pos_eval pos_eval.cpp ../src/gamebuino/top_cap/core.cpp
//   ./pos_eval [level=4] [games=8] [turnLimit=200] < cells.txt
#include "core.h"
#include <cstdio>
#include <cstdlib>

const int MIN_MOVES = 12; // same thresholds as pos_gen.cpp
const int MIN_DIST = 3;

static uint8_t cellsOf[4][2];

static void placeBoard(GameState &gs, const uint8_t cells[4][2],
                       AI_Level p0Level, AI_Level p1Level) {
    gs = GameState{};
    setCurPlayer(gs, Piece::P0);
    gs.winner = Piece::None;
    validMoveCount = 0;
    players[0].id = Piece::P0;
    players[0].level = p0Level;
    players[1].id = Piece::P1;
    players[1].level = p1Level;
    for (uint8_t x = 0; x < BOARD_SIZE; ++x)
        for (uint8_t y = 0; y < BOARD_SIZE; ++y)
            gs.board[x][y].player = Piece::None;
    gs.board[0][BOARD_SIZE - 1].player = Piece::Bottle0;
    gs.board[BOARD_SIZE - 1][0].player = Piece::Bottle1;
    for (int i = 0; i < 4; ++i)
        gs.board[cells[i][0]][cells[i][1]].player = Piece::P0;
    for (int i = 0; i < 4; ++i)
        gs.board[BOARD_SIZE - 1 - cells[i][0]][BOARD_SIZE - 1 - cells[i][1]]
            .player = Piece::P1;
    updateValidMoves(gs);
}

// Smallest Chebyshev distance from any of the player's pieces to the
// opponent's target bottle.
static uint8_t minDist(GameState &gs, Piece player) {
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
static bool instantCapture(GameState &gs) {
    uint8_t bx, by;
    targetBottle(curPlayer(gs), bx, by);
    for (uint8_t i = 0; i < validMoveCount; ++i)
        if (validMoves[i].dstX == bx && validMoves[i].dstY == by)
            return true;
    return false;
}

// Plays one mirror game; returns 1 = P0 win, 0 = P1 win, -1 = move-limit
// draw (stalemate shuffle or too long).
static int playMirror(GameState &gs, int maxMoves) {
    int mv = 0;
    while (gs.winner == Piece::None && mv++ < maxMoves) {
        Move m = aiSelectMove(gs);
        GameState next;
        applyMove(gs, m, next);
        gs = next;
    }
    if (gs.winner == Piece::None)
        return -1;
    return gs.winner == Piece::Bottle0 || gs.winner == Piece::P0 ? 1 : 0;
}

int main(int argc, char **argv) {
    AI_Level level =
        argc > 1 ? static_cast<AI_Level>(atoi(argv[1])) : AI_Level::L4;
    int games = argc > 2 ? atoi(argv[2]) : 8;
    int limit = argc > 3 ? atoi(argv[3]) : 200;

    int8_t xs[4], ys[4];
    while (scanf("%d %d %d %d %d %d %d %d", &xs[0], &ys[0], &xs[1], &ys[1],
                 &xs[2], &ys[2], &xs[3], &ys[3]) == 8) {
        for (int i = 0; i < 4; ++i) {
            cellsOf[i][0] = (uint8_t)xs[i];
            cellsOf[i][1] = (uint8_t)ys[i];
        }
        // Quality criteria (same as pos_gen).
        GameState gs;
        placeBoard(gs, cellsOf, AI_Level::L1, AI_Level::L1);
        int moves = validMoveCount;
        bool cap = instantCapture(gs);
        uint8_t d0 = minDist(gs, Piece::P0), d1 = minDist(gs, Piece::P1);
        setCurPlayer(gs, Piece::P1);
        updateValidMoves(gs);
        int moves1 = validMoveCount;
        bool cap1 = instantCapture(gs);
        if (moves <= MIN_MOVES || moves1 <= MIN_MOVES || cap || cap1 ||
            d0 < MIN_DIST || d1 < MIN_DIST) {
            printf("SKIP\n");
            continue;
        }
        int p0w = 0, p1w = 0, draw = 0;
        for (int g = 0; g < games; ++g) {
            placeBoard(gs, cellsOf, level, level);
            int r = playMirror(gs, limit);
            if (r == 1)
                ++p0w;
            else if (r == 0)
                ++p1w;
            else
                ++draw;
        }
        printf("RES moves=%d/%d dist=%u/%u P0=%d P1=%d draw=%d\n", moves,
               moves1, d0, d1, p0w, p1w, draw);
    }
    return 0;
}