// AI strength matrix: play AI_Level (as P1) against AI_Level (as P0) for N
// games over the four start layouts and report win/loss/unfinished, plus
// how the finished games ended (bottle capture vs. rival left stuck).
//
// Win attribution follows applyMove(), which implements both win
// conditions:
//   - bottle capture: winner = the mover's own bottle
//       Bottle0 => P0 won,  Bottle1 => P1 won
//   - stalemate (opponent left without legal moves):
//       winner = the surviving player (P0 or P1)
// Games that exceed the turn limit count as stalemate draws. The limit is
// test-only; the game itself has no turn limit.
#include "core.h"
#include <cstdio>
#include <cstdlib>

static void setupGame(GameState &gs, AI_Level p0Level, AI_Level p1Level,
                      int posIndex) {
    gs = GameState{};
    setCurPlayer(gs, Piece::P0);
    gs.winner = Piece::None;
    validMoveCount = 0;
    players[0].id = Piece::P0;
    players[0].level = p0Level;
    players[1].id = Piece::P1;
    players[1].level = p1Level;
    initBoard(gs, posIndex % 4);
    updateValidMoves(gs);
}

// Returns: 1 = ai side won, 0 = opponent won, -1 = stalemate draw
// (turn limit reached).
// If swap, the ai side plays P0 (first player).
static int playGame(GameState &gs, AI_Level aiLevel, AI_Level oppLevel,
                    int posIndex, int maxMoves, bool swap) {
    if (swap)
        setupGame(gs, aiLevel, oppLevel, posIndex);
    else
        setupGame(gs, oppLevel, aiLevel, posIndex);
    int mv = 0;
    while (gs.winner == Piece::None && mv++ < maxMoves) {
        AI_Level lv = players[curPlayer(gs) == Piece::P0 ? 0 : 1].level;
        Move m = (lv == AI_Level::Human) ? aiRandom(gs) : aiSelectMove(gs);
        GameState next;
        applyMove(gs, m, next);
        gs = next;
    }
    if (gs.winner == Piece::None)
        return -1;
    if (swap) {
        // ai is P0: wins by capturing Bottle1 (winner=Bottle0) or P1 stalemate
        if (gs.winner == Piece::Bottle0 || gs.winner == Piece::P0)
            return 1;
        return 0;
    }
    // ai is P1: wins by capturing Bottle0 (winner=Bottle1) or P0 stalemate
    if (gs.winner == Piece::Bottle1 || gs.winner == Piece::P1)
        return 1;
    return 0;
}

int main(int argc, char **argv) {
    if (argc < 4) {
        fprintf(stderr,
                "usage: %s <aiLevel> <oppLevel> <games> "
                "[turnLimit] [swap: ai plays P0]\n",
                argv[0]);
        return 2;
    }
    AI_Level ai = static_cast<AI_Level>(atoi(argv[1]));
    AI_Level opp = static_cast<AI_Level>(atoi(argv[2]));
    int n = atoi(argv[3]);
    // Test-only safety net: games longer than this count as stalemate
    // draws. The game itself has no turn limit.
    int turnLimit = argc > 4 ? atoi(argv[4]) : 300;
    bool swap = argc > 5 && atoi(argv[5]) == 1; // ai side plays first (P0)

    GameState gs;
    int aiWins = 0, oppWins = 0, draws = 0, captures = 0, stuck = 0;
    for (int g = 0; g < n; ++g) {
        int r = playGame(gs, ai, opp, g, turnLimit, swap);
        if (r == -1) {
            ++draws;
            continue;
        }
        // playGame leaves the final state in gs: classify the win type
        // from its winner (playGame's attribution already used it).
        if (gs.winner == Piece::Bottle0 || gs.winner == Piece::Bottle1)
            ++captures;
        else
            ++stuck;
        if (r == 1)
            ++aiWins;
        else
            ++oppWins;
    }
    printf("ai=%d opp=%d games=%d%s (limit %d): aiWins=%d oppWins=%d "
           "captures=%d stuck=%d stalemates=%d\n",
           (int)ai, (int)opp, n, swap ? " (ai as P0)" : "", turnLimit, aiWins,
           oppWins, captures, stuck, draws);
    return 0;
}
