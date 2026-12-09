// Regression: every move selected by aiSelectMove must be a legal move of
// the current player. Catches the aiMinimax1 bug where applyMove clobbered
// the global validMoves mid-loop and opponent moves leaked into the search.
#include "core.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;

// Returns 1 = ai side won, 0 = opponent won, -1 = turn limit (stalemate).
static int playGame(GameState &gs, AI_Level p0Level, AI_Level p1Level,
                    int posIndex, int maxMoves, bool check) {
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
    int mv = 0;
    while (gs.winner == Piece::None && mv++ < maxMoves) {
        AI_Level lv = players[curPlayer(gs) == Piece::P0 ? 0 : 1].level;
        // snapshot the legal move list before the search clobbers it
        Move snapshot[4 * 8];
        uint8_t snapCount = validMoveCount;
        for (uint8_t i = 0; i < snapCount; ++i)
            snapshot[i] = validMoves[i];
        Move m = (lv == AI_Level::Human) ? aiRandom(gs) : aiSelectMove(gs);
        if (check) {
            Piece srcPlayer =
                static_cast<Piece>(gs.board[m.srcX][m.srcY].player);
            bool found = false;
            for (uint8_t i = 0; i < snapCount; ++i)
                if (snapshot[i].srcX == m.srcX && snapshot[i].srcY == m.srcY &&
                    snapshot[i].dstX == m.dstX && snapshot[i].dstY == m.dstY)
                    found = true;
            if (!found || srcPlayer != curPlayer(gs)) {
                printf("FAIL: level %d selected an illegal move (%d,%d)->"
                       "(%d,%d), src player %d, curPlayer %d\n",
                       (int)lv, m.srcX, m.srcY, m.dstX, m.dstY, (int)srcPlayer,
                       (int)curPlayer(gs));
                ++failures;
                return -2;
            }
        }
        GameState next;
        applyMove(gs, m, next);
        gs = next;
    }
    if (gs.winner == Piece::None)
        return -1;
    bool aiIsP1 = p1Level != AI_Level::Human;
    bool aiWon = aiIsP1 ? (gs.winner == Piece::Bottle1 || gs.winner == Piece::P1)
                        : (gs.winner == Piece::Bottle0 || gs.winner == Piece::P0);
    return aiWon ? 1 : 0;
}

int main(int argc, char **argv) {
    int games = argc > 1 ? atoi(argv[1]) : 50;
    GameState gs;
    for (int g = 0; g < games; ++g) {
        playGame(gs, AI_Level::L1, AI_Level::L3, g, 300, true);
        playGame(gs, AI_Level::L3, AI_Level::L1, g, 300, true);
        playGame(gs, AI_Level::L3, AI_Level::L3, g, 300, true);
        playGame(gs, AI_Level::L3, AI_Level::L4, g, 300, true);
        if (failures)
            return 1;
    }
    printf("ai_legal: ok — %d game sets, all moves legal\n", games);
    return 0;
}