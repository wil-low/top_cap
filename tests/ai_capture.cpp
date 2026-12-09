// Regression: L4 must prefer capturing the base over an equally fast
// forced win. Position observed in a game: after P0 plays (3,4)->(5,2),
// P1 can take Bottle0 at (0,5) from (2,3), but (2,3)->(4,3) also wins
// (P0 left nearly immobile). Both score as wins; the base capture must
// win the tie.
#include "core.h"
#include <cstdio>
#include <cstdlib>

int main() {
    players[0].id = Piece::P0;
    players[0].level = AI_Level::Human;
    players[1].id = Piece::P1;
    players[1].level = AI_Level::L4;

    GameState gs = GameState{};
    gs.winner = Piece::None;
    gs.board[0][BOARD_SIZE - 1].player = Piece::Bottle0; // (0,5)
    gs.board[BOARD_SIZE - 1][0].player = Piece::Bottle1; // (5,0)
    gs.board[0][1].player = Piece::P0;
    gs.board[3][2].player = Piece::P0;
    gs.board[2][4].player = Piece::P0;
    gs.board[5][2].player = Piece::P0;
    gs.board[2][1].player = Piece::P1;
    gs.board[4][1].player = Piece::P1;
    gs.board[4][2].player = Piece::P1;
    gs.board[2][3].player = Piece::P1;

    setCurPlayer(gs, Piece::P1);
    updateValidMoves(gs);

    bool hasCapture = false;
    for (uint8_t i = 0; i < validMoveCount; ++i)
        if (validMoves[i].srcX == 2 && validMoves[i].srcY == 3 &&
            validMoves[i].dstX == 0 && validMoves[i].dstY == 5)
            hasCapture = true;
    if (!hasCapture) {
        printf("FAIL: base capture (2,3)->(0,5) is not a valid move\n");
        return 1;
    }

    // L4 has a 5% blunder chance; seed so the blunder check passes (the
    // capture is an immediate root win, so noise cannot override it).
    srand(0);
    Move m = aiSelectMove(gs);
    if (!(m.srcX == 2 && m.srcY == 3 && m.dstX == 0 && m.dstY == 5)) {
        printf("FAIL: L4 picks (%d,%d)->(%d,%d), expected the base "
               "capture (2,3)->(0,5)\n",
               m.srcX, m.srcY, m.dstX, m.dstY);
        return 1;
    }
    printf("ai_capture: ok — base capture (2,3)->(0,5) preferred\n");
    return 0;
}