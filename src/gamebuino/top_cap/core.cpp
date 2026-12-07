#include "core.h"
#include <stdlib.h>

Player players[2];
Move validMoves[4 * 8];
uint8_t validMoveCount;

Move aiMoveLists[AI_MAX_DEPTH][4 * 8];

const uint8_t pos0[] = {/* P0: */ 0, 2, 1, 3, 2, 4, 3, 5,
                        /* P1: */ 2, 0, 3, 1, 4, 2, 5, 3};
const uint8_t pos1[] = {/* P0: */ 0, 4, 1, 4, 2, 4, 3, 4,
                        /* P1: */ 2, 1, 3, 1, 4, 1, 5, 1};
const uint8_t pos2[] = {/* P0: */ 0, 4, 1, 4, 4, 3, 5, 3,
                        /* P1: */ 0, 2, 1, 2, 4, 1, 5, 1};
const uint8_t pos3[] = {/* P0: */ 0, 3, 1, 3, 2, 4, 2, 5,
                        /* P1: */ 3, 0, 3, 1, 4, 2, 5, 2};
const uint8_t *startPos[] = {pos0, pos1, pos2, pos3};

// Reset the board and place bottles + pieces for the given start layout.
// Leaves curPlayer/winner untouched; callers clear them and then run
// updateValidMoves.
void initBoard(GameState &gs, uint8_t posIndex) {
    for (uint8_t i = 0; i < BOARD_SIZE; ++i)
        for (uint8_t j = 0; j < BOARD_SIZE; ++j)
            gs.board[i][j].player = Piece::None;

    gs.board[0][BOARD_SIZE - 1].player = Piece::Bottle0;
    gs.board[BOARD_SIZE - 1][0].player = Piece::Bottle1;

    const uint8_t *p = startPos[posIndex];
    uint8_t x, y;
    for (uint8_t i = 0; i < 4; ++i) {
        x = *p++;
        y = *p++;
        gs.board[x][y].player = Piece::P0;
    }
    for (uint8_t i = 0; i < 4; ++i) {
        x = *p++;
        y = *p++;
        gs.board[x][y].player = Piece::P1;
    }
}

bool isAi(Piece player) {
    return players[player == Piece::P0 ? 0 : 1].level != AI_Level::Human;
}

Move aiSelectMove(const GameState &gs) {
    const AI_Level level = players[gs.curPlayer == Piece::P0 ? 0 : 1].level;
    switch (level) {
    case AI_Level::L1:
        return aiRandom(gs);
    case AI_Level::L2:
        return aiGreedy(gs);
    case AI_Level::L3:
        return aiMinimax1(gs);
    case AI_Level::L4:
        return aiMinimax4(gs);
    default:
        return validMoves[0];
    }
}

// Target bottle of the given player: P0 heads for Bottle1 (top-right),
// P1 heads for Bottle0 (bottom-left).
void targetBottle(Piece player, uint8_t &bx, uint8_t &by) {
    if (player == Piece::P0) {
        bx = BOARD_SIZE - 1;
        by = 0;
    } else {
        bx = 0;
        by = BOARD_SIZE - 1;
    }
}

// Chebyshev (max-axis) distance between two cells.
uint8_t chebyshevDist(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1) {
    int dx = (int)x0 - (int)x1;
    int dy = (int)y0 - (int)y1;
    if (dx < 0)
        dx = -dx;
    if (dy < 0)
        dy = -dy;
    return dx > dy ? dx : dy;
}

// Straight-line (Euclidean) distance between two cells in 1/16-cell units
// (integer sqrt). Coordinates fit the board, so dx*dx + dy*dy <= 50 and
// the result <= 113.
int16_t straightLen16(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1) {
    int dx = (int)x0 - (int)x1;
    int dy = (int)y0 - (int)y1;
    int s = (dx * dx + dy * dy) << 8; // sqrt scaled by 16 (16^2 = 256)
    int r = 0;
    while ((r + 1) * (r + 1) <= s)
        ++r;
    return (int16_t)r;
}

// AI Level 1: uniform random selection among all valid moves.
Move aiRandom(const GameState &gs) {
    (void)gs;
    return validMoves[rand() % validMoveCount];
}

// AI Level 2: greedy — minimize Chebyshev distance to the opponent's bottle.
Move aiGreedy(const GameState &gs) {
    uint8_t bx, by;
    targetBottle(gs.curPlayer, bx, by);
    uint8_t bestIdx = 0;
    uint8_t bestDist =
        chebyshevDist(validMoves[0].dstX, validMoves[0].dstY, bx, by);
    for (uint8_t i = 1; i < validMoveCount; ++i) {
        uint8_t d =
            chebyshevDist(validMoves[i].dstX, validMoves[i].dstY, bx, by);
        if (d < bestDist) {
            bestDist = d;
            bestIdx = i;
        }
    }
    return validMoves[bestIdx];
}

// AI Level 3: one-ply lookahead — simulate the opponent's greedy reply and
// take the move with the best worst-case score.
Move aiMinimax1(const GameState &gs) {
    uint8_t oppX, oppY;
    targetBottle(gs.curPlayer, oppX, oppY);
    // Snapshot our move list: applyMove below overwrites the globals with
    // the opponent's list, which would otherwise leak into this loop.
    const uint8_t count = validMoveCount;
    Move moves[4 * 8];
    for (uint8_t i = 0; i < count; ++i)
        moves[i] = validMoves[i];
    Move bestMove = moves[0];
    int16_t bestScore = -AI_INF;
    for (uint8_t i = 0; i < count; ++i) {
        const Move &m = moves[i];
        GameState boardCopy;
        applyMove(gs, m, boardCopy);
        if (boardCopy.winner != Piece::None) {
            // we landed on the opponent's bottle: game over, we won
            return m;
        }
        // opponent's best greedy reply: minimal distance to their own bottle
        int16_t worst = 0;
        if (validMoveCount > 0) {
            uint8_t tx, ty;
            targetBottle(boardCopy.curPlayer, tx, ty);
            worst = AI_INF;
            for (uint8_t j = 0; j < validMoveCount; ++j) {
                int16_t d = (int16_t)chebyshevDist(validMoves[j].dstX,
                                                   validMoves[j].dstY, tx, ty);
                if (d < worst)
                    worst = d;
            }
        }
        int16_t ourReach = straightLen16(m.dstX, m.dstY, oppX, oppY);
        // score = -ourReach - worst * 0.5, in 1/16 units (worst * 8)
        int16_t score = (int16_t)(-ourReach - worst * 8);
        if (score > bestScore) {
            bestScore = score;
            bestMove = m;
        }
    }
    return bestMove;
}

// Per-piece evaluation value in 1/16-point units, indexed by the Chebyshev
// distance d to the target bottle (d <= BOARD_SIZE - 1 = 5): round(10/(d+1))
// plus the 50-point (800/16) adjacency bonus when d == 1.
static const int16_t EVAL_VALUE[BOARD_SIZE] = {160, 880, 53, 40, 32, 27};

// AI Level 4 evaluation: caps close to the opponent's bottle are worth more;
// adjacency to the target bottle is a large bonus. Sign follows rootColor.
int16_t aiEvaluate(const GameState &gs, Piece rootColor) {
    int16_t score = 0;
    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        for (uint8_t j = 0; j < BOARD_SIZE; ++j) {
            Piece p = static_cast<Piece>(gs.board[i][j].player);
            if (p != Piece::P0 && p != Piece::P1)
                continue;
            // P0 approaches Bottle1, P1 approaches Bottle0
            uint8_t d = (p == Piece::P0)
                            ? chebyshevDist(i, j, BOARD_SIZE - 1, 0)
                            : chebyshevDist(i, j, 0, BOARD_SIZE - 1);
            int16_t value = EVAL_VALUE[d];
            score += (p == rootColor) ? value : -value;
        }
    }
    return score;
}

// AI Level 4: minimax with alpha-beta pruning; called with depth
// AI_MAX_DEPTH-1 after the root move has been applied.
int16_t aiMinimax(const GameState &board, uint8_t depth, bool maximizing,
                  int16_t alpha, int16_t beta, Piece rootColor) {
    if (depth == 0)
        return aiEvaluate(board, rootColor);
    // ply number of the moves made at this node (the root move was ply 1)
    const uint8_t ply = AI_MAX_DEPTH - depth + 1;
    if (validMoveCount == 0) {
        // current player has no legal moves: already defeated
        return winScore(false, ply, !maximizing);
    }

    // Snapshot this node's move list (the globals hold the child lists after
    // applyMove) and sort by distance to the current player's target bottle
    // so alpha-beta prunes early; the minimizing player only tries the top
    // few. Sorting happens in the global buffer, not on the stack.
    const uint8_t slot = AI_MAX_DEPTH - depth;
    Move *moves = aiMoveLists[slot];
    uint8_t count = validMoveCount;
    for (uint8_t i = 0; i < count; ++i)
        moves[i] = validMoves[i];
    uint8_t tx, ty;
    targetBottle(board.curPlayer, tx, ty);
    for (uint8_t i = 1; i < count; ++i) {
        Move m = moves[i];
        uint8_t d = chebyshevDist(m.dstX, m.dstY, tx, ty);
        uint8_t j = i;
        while (j > 0 && chebyshevDist(moves[j - 1].dstX, moves[j - 1].dstY, tx,
                                      ty) > d) {
            moves[j] = moves[j - 1];
            --j;
        }
        moves[j] = m;
    }
    if (!maximizing && count > AI_MIN_BRANCHING)
        count = AI_MIN_BRANCHING;

    int16_t best = maximizing ? -AI_INF : AI_INF;
    for (uint8_t i = 0; i < count; ++i) {
        GameState cloned;
        applyMove(board, moves[i], cloned);
        if (cloned.winner != Piece::None) {
            // the mover ended the game: capture or stalemate win
            bool capture = (cloned.winner == Piece::Bottle0 ||
                            cloned.winner == Piece::Bottle1);
            return winScore(capture, ply, board.curPlayer == rootColor);
        }
        int16_t score =
            aiMinimax(cloned, depth - 1, !maximizing, alpha, beta, rootColor);
        if (maximizing) {
            if (score > best)
                best = score;
            if (best > alpha)
                alpha = best;
        } else {
            if (score < best)
                best = score;
            if (best < beta)
                beta = best;
        }
        if (beta <= alpha)
            break; // alpha-beta prune
    }
    return best;
}

// AI Level 4: root search — apply each move, then minimax with alpha-beta.
Move aiMinimax4(const GameState &gs) {
    const Piece rootColor = gs.curPlayer;
    Move *moves = aiMoveLists[0];
    uint8_t count = validMoveCount;
    for (uint8_t i = 0; i < count; ++i)
        moves[i] = validMoves[i];
    Move bestMove = moves[0];
    int16_t bestScore = -AI_INF;
    int16_t alpha = -AI_INF;
    const int16_t beta = AI_INF;
    for (uint8_t i = 0; i < count; ++i) {
        GameState cloned;
        applyMove(gs, moves[i], cloned);
        int16_t score;
        if (cloned.winner != Piece::None)
            // immediate win: capture beats stalemate, both beat later wins
            score = winScore(cloned.winner == Piece::Bottle0 ||
                                 cloned.winner == Piece::Bottle1,
                             1, true);
        else
            score = aiMinimax(cloned, AI_MAX_DEPTH - 1, false, alpha, beta,
                              rootColor);
        if (score > bestScore) {
            bestScore = score;
            bestMove = moves[i];
            if (bestScore > alpha)
                alpha = bestScore;
        }
    }
    return bestMove;
}

bool movePiece(const GameState &gs, uint8_t srcX, uint8_t srcY,
               uint8_t direction, GameState &newState, Move *outMove) {
    const Cell &piece = gs.board[srcX][srcY];
    if (piece.player == gs.curPlayer) {
        uint8_t dstX, dstY;
        if ((piece.dir & (1 << direction)) &&
            relPos(srcX, srcY, static_cast<Direction>(direction),
                   piece.distance, dstX, dstY)) {
            Move m = {srcX, srcY, dstX, dstY};
            applyMove(gs, m, newState);
            if (outMove)
                *outMove = m;
            return true;
        }
    }
    return false;
}

void applyMove(const GameState &gs, const Move &m, GameState &newState) {
    newState = gs;
    const Cell &piece = newState.board[m.srcX][m.srcY];
    auto dstPlayer = newState.board[m.dstX][m.dstY].player;
    if (dstPlayer == Piece::Bottle0 || dstPlayer == Piece::Bottle1) {
        // landed on opponent bottle
        newState.winner =
            (newState.curPlayer == Piece::P0) ? Piece::Bottle0 : Piece::Bottle1;
    } else {
        newState.curPlayer =
            (newState.curPlayer == Piece::P0) ? Piece::P1 : Piece::P0;
    }
    newState.board[m.dstX][m.dstY].player = piece.player;
    newState.board[m.srcX][m.srcY].player = Piece::None;
    updateValidMoves(newState);
    if (newState.winner == Piece::None && validMoveCount == 0) {
        // no valid moves for current player
        newState.winner =
            (newState.curPlayer == Piece::P0) ? Piece::P1 : Piece::P0;
    }
}

bool relPos(uint8_t srcX, uint8_t srcY, Direction dir, uint8_t distance,
            uint8_t &outX, uint8_t &outY) {
    int8_t dstX = srcX;
    int8_t dstY = srcY;
    switch (dir) {
    case Direction::North:
        dstY -= distance;
        break;
    case Direction::NorthEast:
        dstX += distance;
        dstY -= distance;
        break;
    case Direction::East:
        dstX += distance;
        break;
    case Direction::SouthEast:
        dstX += distance;
        dstY += distance;
        break;
    case Direction::South:
        dstY += distance;
        break;
    case Direction::SouthWest:
        dstX -= distance;
        dstY += distance;
        break;
    case Direction::West:
        dstX -= distance;
        break;
    case Direction::NorthWest:
        dstX -= distance;
        dstY -= distance;
        break;
    }
    bool isValid =
        dstX >= 0 && dstX < BOARD_SIZE && dstY >= 0 && dstY < BOARD_SIZE;
    if (isValid) {
        outX = dstX;
        outY = dstY;
    }
    return isValid;
}

bool canMoveTo(GameState &gs, uint8_t x, uint8_t y, Piece player) {
    auto p = gs.board[x][y].player;
    return p == Piece::None || (player == Piece::P0 && p == Piece::Bottle1) ||
           (player == Piece::P1 && p == Piece::Bottle0);
}

void updateValidMoves(GameState &gs) {
    uint8_t dstX, dstY, dir;
    validMoveCount = 0;
    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        for (uint8_t j = 0; j < BOARD_SIZE; ++j) {
            Cell &piece = gs.board[i][j];
            piece.distance = 0;
            piece.dir = 0;
            if (piece.player != Piece::None) {
                // check neighbours
                for (uint8_t k = 0; k < 8; ++k) {
                    if (relPos(i, j, static_cast<Direction>(k), 1, dstX,
                               dstY)) {
                        if (canMoveTo(gs, dstX, dstY,
                                      static_cast<Piece>(piece.player)))
                            piece.dir |= (1 << k);
                        auto p = gs.board[dstX][dstY].player;
                        if (p == Piece::P0 || p == Piece::P1)
                            ++piece.distance;
                    }
                }
                if (piece.distance > 1) {
                    // check valid directions after distance is known
                    for (uint8_t k = 0; k < 8; ++k) {
                        if (piece.dir & (1 << k)) {
                            for (uint8_t n = 2; n <= piece.distance; ++n) {
                                if (!relPos(i, j, static_cast<Direction>(k), n,
                                            dstX, dstY) ||
                                    !canMoveTo(
                                        gs, dstX, dstY,
                                        static_cast<Piece>(piece.player))) {
                                    piece.dir &= ~(1 << k); // invalid direction
                                    break;
                                }
                            }
                        }
                    }
                } else if (piece.distance == 0)
                    piece.dir = 0;

                // add to valid moves
                if (piece.player == gs.curPlayer) {
                    for (uint8_t k = 0; k < 8; ++k) {
                        if (piece.dir & (1 << k)) {
                            Move &m = validMoves[validMoveCount++];
                            m.srcX = i;
                            m.srcY = j;
                            relPos(i, j, static_cast<Direction>(k),
                                   piece.distance, dstX, dstY);
                            m.dstX = dstX;
                            m.dstY = dstY;
                        }
                    }
                }
            }
        }
    }
}