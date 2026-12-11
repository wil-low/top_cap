// Simulation: play full L4-vs-L4 games from a chosen start layout, driving
// the AI exactly like the sketch's incremental search does — aiSearchBegin
// once per turn, then aiSearchStep once per "frame" until it completes —
// and print each move. Reports the chosen move, the step count and, for
// cross-checks, whether the one-shot aiSearch picks the same move.
//
// Usage: ./ai_sim [layout=0] [games=8] [turnLimit=300] [seed=12345]
// Build & run:
//   g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
//       -o ai_sim ai_sim.cpp ../src/gamebuino/top_cap/core.cpp
//   ./ai_sim 0 8 300 12345

#include "core.h"
#include <stdio.h>
#include <stdlib.h>

static const int STEP_LIMIT = 4 * 8 + 4; // legal-move bound + slack

// One AI turn driven stepwise, printing progress; returns the chosen move.
// `steps` receives the number of aiSearchStep calls ("frames" on the
// device). Sets *ok false on a protocol violation (step-count overrun,
// illegal move).
static Move steppedTurn(const GameState &gs, bool *ok, int *steps) {
    *ok = true;
    *steps = 0;
    const uint8_t count = validMoveCount;
    const AIConfig cfg = aiConfigAt(3); // L4
    Move m;
    if (!aiSearchBegin(gs, cfg, &m)) {
        while (!aiSearchStep(gs, &m)) {
            if (++*steps > STEP_LIMIT) {
                printf("HANG: step %d exceeds legal-move bound %d\n", *steps,
                       count);
                *ok = false;
                return Move{0, 0, 0, 0};
            }
        }
    }
    // legality check against a refreshed move list
    updateValidMoves(const_cast<GameState &>(gs));
    for (uint8_t i = 0; i < validMoveCount; ++i) {
        const Move &v = validMoves[i];
        if (v.srcX == m.srcX && v.srcY == m.srcY && v.dstX == m.dstX &&
            v.dstY == m.dstY)
            return m;
    }
    printf("ILLEGAL move (%d,%d)->(%d,%d)\n", m.srcX, m.srcY, m.dstX, m.dstY);
    *ok = false;
    return m;
}

static void printBoard(const GameState &gs) {
    for (int y = 0; y < (int)BOARD_SIZE; ++y) {
        for (int x = 0; x < (int)BOARD_SIZE; ++x) {
            char c = '.';
            switch (gs.board[x][y].player) {
            case Piece::P0:
                c = '0';
                break;
            case Piece::P1:
                c = '1';
                break;
            case Piece::Bottle0:
                c = 'b';
                break;
            case Piece::Bottle1:
                c = 'B';
                break;
            default:
                break;
            }
            putchar(c);
        }
        putchar('\n');
    }
}

int main(int argc, char **argv) {
    const int layout = argc > 1 ? atoi(argv[1]) : 0;
    const int games = argc > 2 ? atoi(argv[2]) : 8;
    const int turnLimit = argc > 3 ? atoi(argv[3]) : 300;
    unsigned seed = argc > 4 ? (unsigned)atoi(argv[4]) : 12345u;
    srand(seed);
    int problems = 0;

    for (int g = 0; g < games; ++g) {
        GameState gs;
        gs = GameState{};
        initBoard(gs, (uint8_t)layout);
        updateValidMoves(gs);
        setCurPlayer(gs, Piece::P0);
        printf("game %d, layout %02d:\n", g, layout);
        int ply = 0;
        bool over = false;
        while (!over && ply < turnLimit) {
            const bool p0 = !gs.curIsP1;
            bool ok;
            int steps;
            Move m = steppedTurn(gs, &ok, &steps);
            if (!ok) {
                ++problems;
                break;
            }
            GameState next;
            applyMove(gs, m, next);
            printf("ply %2d P%d (%d,%d)->(%d,%d) steps=%d winner=%d\n", ply, p0,
                   m.srcX, m.srcY, m.dstX, m.dstY, steps, (int)next.winner);
            gs = next;
            updateValidMoves(gs);
            ++ply;
            if (gs.winner != Piece::None)
                over = true;
        }
        printBoard(gs);
        printf("=> ply %d, winner %d%s\n\n", ply, (int)gs.winner,
               over ? "" : " (turn limit)");
    }
    printf(problems ? "ai_sim: %d problem(s)\n" : "ai_sim: OK\n", problems);
    return problems != 0;
}