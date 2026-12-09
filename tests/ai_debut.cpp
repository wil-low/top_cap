// Debut probe (diagnostic tool, not a regression test): measures how often
// a level's first move of the game repeats itself, per start layout.
//
// For each AI level (1..4) and each start layout, plays N games with a
// different rand() seed per game and counts the distinct first moves
// aiSelectMove() picks, reporting the share of the most frequent one.
// High shares mean repetitive openers — the reason the debutPick knob
// exists in the aiConfigs table (see doc/strategy.md). Run before/after
// changing aiSearch/debutPick to check variety and re-run ai_matrix to
// confirm strength is unaffected.
//
// Build & run:
//   g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
//       -o ai_debut ai_debut.cpp ../src/gamebuino/top_cap/core.cpp
//   ./ai_debut [gamesPerPosition=300]

#include "core.h"
#include <stdio.h>
#include <stdlib.h>

static int count[6][6][6][6]; // first move keyed by (srcX, srcY, dstX, dstY)

int main(int argc, char **argv) {
    const int games = argc > 1 ? atoi(argv[1]) : 300;
    for (int level = 1; level <= 4; ++level) {
        printf("L%d:\n", level);
        for (int pos = 0; pos < 10; ++pos) {
            for (int a = 0; a < 6; ++a)
                for (int b = 0; b < 6; ++b)
                    for (int c = 0; c < 6; ++c)
                        for (int d = 0; d < 6; ++d)
                            count[a][b][c][d] = 0;
            for (int g = 0; g < games; ++g) {
                srand(pos * 100000 + g * 7 + level);
                GameState gs;
                gs = GameState{};
                setCurPlayer(gs, Piece::P0);
                gs.winner = Piece::None;
                players[0].id = Piece::P0;
                players[0].level = static_cast<AI_Level>(level);
                players[1].id = Piece::P1;
                players[1].level = static_cast<AI_Level>(level);
                initBoard(gs, pos);
                updateValidMoves(gs);
                Move m = aiSelectMove(gs);
                ++count[m.srcX][m.srcY][m.dstX][m.dstY];
            }
            int best = 0, bx = 0, by = 0, bdx = 0, bdy = 0, distinct = 0;
            for (int a = 0; a < 6; ++a)
                for (int b = 0; b < 6; ++b)
                    for (int c = 0; c < 6; ++c)
                        for (int d = 0; d < 6; ++d)
                            if (count[a][b][c][d]) {
                                ++distinct;
                                if (count[a][b][c][d] > best) {
                                    best = count[a][b][c][d];
                                    bx = a;
                                    by = b;
                                    bdx = c;
                                    bdy = d;
                                }
                            }
            printf("  pos%d: %2d distinct, top (%d,%d)->(%d,%d) = %4.1f%%\n",
                   pos, distinct, bx, by, bdx, bdy, 100.0 * best / games);
        }
    }
    return 0;
}