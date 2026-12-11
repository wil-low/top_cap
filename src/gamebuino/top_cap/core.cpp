#include "core.h"
#include <stdlib.h>

#if defined(__AVR__)
#include <avr/pgmspace.h>
#define DATA_PROGMEM PROGMEM
#else
#define DATA_PROGMEM
#endif

Player players[2];
Move validMoves[4 * 8];
uint8_t validMoveCount;

#ifdef AI_PROF
// Optional profiling counters, compiled in only by tests/ai_prof.cpp
// (-DAI_PROF); the sketch build never sees them. Reset by the harness
// around each aiSelectMove call.
uint64_t aiNodeCount;  // aiMinimax nodes expanded (incl. depth-1 leaves)
uint64_t aiEvalCount;  // aiEvaluate calls (leaf scores)
uint64_t aiApplyCount; // applyMove simulations inside the search
#endif

Move aiMoveLists[AI_MAX_DEPTH][4 * 8];

// Root move scores for aiSearch's debut top-pick selection.
static int16_t aiRootScores[4 * 8];

// Chebyshev distances of a node's moves to its target bottle, used to sort
// aiMoveLists[slot] without recomputing distances during insertion sort.
static uint8_t aiMoveDists[4 * 8];

// Start-layout piece tables live in flash on AVR (PROGMEM): RAM freed for
// the AI search stack. One unified area, 4 bytes per layout — P0's pieces
// only, since P1's are the 180-degree rotation and are derived on read;
// read only via getStartPositionByte(). Each byte packs one piece
// coordinate: high nibble x, low nibble y (BOARD_SIZE is 6, so 4 bits per
// coordinate fit).

// clang-format off

static const uint8_t startPos[] DATA_PROGMEM = {
    /* #00: */ 0x02, 0x13, 0x24, 0x35,
    /* #01: */ 0x04, 0x14, 0x24, 0x34,
    /* #02: */ 0x04, 0x14, 0x43, 0x53,
    /* #03: */ 0x03, 0x13, 0x24, 0x25,
    /* #04: */ 0x15, 0x22, 0x53, 0x54,
    /* #05: */ 0x01, 0x02, 0x03, 0x14,
    /* #06: */ 0x13, 0x24, 0x35, 0x43,
    /* #07: */ 0x00, 0x01, 0x25, 0x34,
    /* #08: */ 0x11, 0x12, 0x15, 0x25,
    /* #09: */ 0x01, 0x24, 0x34, 0x53,
    /* #10: */ 0x13, 0x24, 0x44, 0x55,
    /* #11: */ 0x02, 0x24, 0x25, 0x43,
    /* #12: */ 0x14, 0x23, 0x44, 0x45,
    /* #13: */ 0x14, 0x15, 0x43, 0x54,
    /* #14: */ 0x14, 0x22, 0x25, 0x35,
    /* #15: */ 0x01, 0x04, 0x10, 0x23,
    /* #16: */ 0x12, 0x14, 0x24, 0x44,
    /* #17: */ 0x01, 0x11, 0x13, 0x24,
    /* #18: */ 0x01, 0x11, 0x13, 0x14,
    /* #19: */ 0x10, 0x13, 0x14, 0x21,
    /* #20: */ 0x02, 0x14, 0x23, 0x44,
    /* #21: */ 0x04, 0x11, 0x13, 0x35,
    /* #22: */ 0x14, 0x24, 0x45, 0x54,
    /* #23: */ 0x03, 0x11, 0x14, 0x55,
    /* #24: */ 0x13, 0x20, 0x23, 0x25,
    /* #25: */ 0x01, 0x20, 0x24, 0x53,
    /* #26: */ 0x03, 0x04, 0x21, 0x23,
    /* #27: */ 0x03, 0x04, 0x11, 0x54,
    /* #28: */ 0x01, 0x13, 0x24, 0x53,
    /* #29: */ 0x01, 0x24, 0x35, 0x45,
    /* #30: */ 0x04, 0x11, 0x22, 0x24,
    /* #31: */ 0x04, 0x13, 0x21, 0x23};

// Number of start layouts in the table above (the setup UI cycles these).
const uint8_t startPosCount = sizeof(startPos) / 4;

// clang-format on

// Byte i of the packed piece coordinates of a start layout: high nibble x,
// low nibble y. Only P0's four pieces are stored (indices 0..3); P1's
// pieces (indices 4..7) are the 180-degree rotation, derived here. pgm_read
// on AVR, plain access on the host.
uint8_t getStartPositionByte(uint8_t posIndex, uint8_t index) {
    const uint8_t *p = startPos + 4 * posIndex + (index & 3);
#if defined(__AVR__)
    uint8_t b = pgm_read_byte(p);
#else
    uint8_t b = *p;
#endif
    if (index < 4)
        return b;
    // 180-degree rotation: (x, y) -> (BOARD_SIZE-1-x, BOARD_SIZE-1-y)
    return ((BOARD_SIZE - 1 - (b >> 4)) << 4) | (BOARD_SIZE - 1 - (b & 0x0F));
}

// Reset the board and place bottles + pieces for the given start layout.
// Leaves curPlayer/winner untouched; clears the p0Moved/p1Moved flags.
// Callers clear curPlayer/winner and then run updateValidMoves.
void initBoard(GameState &gs, uint8_t posIndex) {
    gs.p0Moved = 0;
    gs.p1Moved = 0;
    for (uint8_t i = 0; i < BOARD_SIZE; ++i)
        for (uint8_t j = 0; j < BOARD_SIZE; ++j)
            gs.board[i][j].player = Piece::None;

    gs.board[0][BOARD_SIZE - 1].player = Piece::Bottle0;
    gs.board[BOARD_SIZE - 1][0].player = Piece::Bottle1;

    uint8_t b, x, y;
    for (uint8_t i = 0; i < 4; ++i) {
        b = getStartPositionByte(posIndex, i);
        x = b >> 4;
        y = b & 0x0F;
        gs.board[x][y].player = Piece::P0;
    }
    for (uint8_t i = 0; i < 4; ++i) {
        b = getStartPositionByte(posIndex, 4 + i);
        x = b >> 4;
        y = b & 0x0F;
        gs.board[x][y].player = Piece::P1;
    }
}

bool isAi(Piece player) {
    return players[player == Piece::P0 ? 0 : 1].level != AI_Level::Human;
}

// Per-level tuning (see doc/strategy.md): depth = plies searched, beam =
// candidates per minimizing node (0 = all), noise = leaf-eval jitter
// amplitude in 1/16-point units, blunderPct = percent chance of a uniformly
// random legal move, debutPick = best-scoring moves to choose a player's
// first move from (1 = always the best). Lives in flash on AVR (PROGMEM),
// read only via aiConfigAt().
const AIConfig aiConfigs[4] DATA_PROGMEM = {
    {2, 0, 20, 50, 1}, // L1: 2-ply lookahead, big noise, frequent blunders
    {2, 0, 10, 25, 4}, // L2: sees the opponent's best reply, occasional blunder
    {3, 6, 4, 10, 4},  // L3: 3-ply search, narrow beam, rare blunder
    {4, 6, 4, 5, 4},   // L4: full strength, occasional slips
};

// Read one aiConfigs entry (flash on AVR, plain RAM on the host).
AIConfig aiConfigAt(uint8_t index) {
    const AIConfig *p = &aiConfigs[index];
    AIConfig cfg;
#if defined(__AVR__)
    cfg.depth = pgm_read_byte(&p->depth);
    cfg.beam = pgm_read_byte(&p->beam);
    cfg.noise = (int16_t)pgm_read_word(&p->noise);
    cfg.blunderPct = pgm_read_byte(&p->blunderPct);
    cfg.debutPick = pgm_read_byte(&p->debutPick);
#else
    cfg = *p;
#endif
    return cfg;
}

Move aiSelectMove(const GameState &gs) {
    const AI_Level level = players[curPlayer(gs) == Piece::P0 ? 0 : 1].level;
    if (level == AI_Level::Human)
        return validMoves[0];
    return aiSearch(gs, aiConfigAt(static_cast<int>(level) - 1));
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

// Uniform random selection among all valid moves. Used by the tests to play
// for the human side; no AI level uses it anymore (L1 is minimax-based).
Move aiRandom(const GameState &gs) {
    (void)gs;
    return validMoves[rand() % validMoveCount];
}

// Root search for one AI turn. With blunderPct probability, play a uniformly
// random legal move; otherwise score every legal move (immediate wins get a
// winScore) and keep the best. Noise is applied inside aiMinimax at the
// leaves, not to win scores.
// On a player's first move of the game (debut), cfg.debutPick best-scoring
// moves are tied for the choice and one is picked uniformly at random, so
// strong levels don't open every game the same way; root alpha-beta
// pruning is skipped there because all scores must be exact.
Move aiSearch(const GameState &gs, const AIConfig &cfg) {
    if (cfg.blunderPct && (uint8_t)(rand() % 100) < cfg.blunderPct)
        return validMoves[rand() % validMoveCount];
    const Piece rootColor = curPlayer(gs);
    Move *moves = aiMoveLists[0];
    const uint8_t count = validMoveCount;
    for (uint8_t i = 0; i < count; ++i)
        moves[i] = validMoves[i];
    // debut = the side to move's first move of the game, at the natural
    // point of strict alternation: P0's first move (neither side has
    // moved yet) or P1's first move (exactly P0 has moved). Equivalent
    // to the old moveCount == 0/1 check, including artificial states.
    const bool debut = cfg.debutPick > 1 &&
                       (rootColor == Piece::P0 ? !(gs.p0Moved || gs.p1Moved)
                                               : (gs.p0Moved && !gs.p1Moved));
    if (count == 0)
        // defensive: no legal moves to search; callers must not reach here
        return Move{0, 0, 0, 0};
    int16_t *scores = aiRootScores;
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
            score =
                aiMinimax(cloned, cfg.depth - 1, false, debut ? -AI_INF : alpha,
                          beta, rootColor, cfg.depth, cfg);
        if (debut)
            scores[i] = score;
        if (score > bestScore) {
            bestScore = score;
            bestMove = moves[i];
            if (!debut && bestScore > alpha)
                alpha = bestScore;
        }
    }
    if (debut) {
        // partial sort: the cfg.debutPick highest scores first (ties in
        // arbitrary order), then pick one uniformly at random
        uint8_t pick = cfg.debutPick;
        if (pick > count)
            pick = count;
        for (uint8_t a = 0; a < pick; ++a)
            for (uint8_t b = a + 1; b < count; ++b)
                if (scores[b] > scores[a]) {
                    int16_t ts = scores[a];
                    scores[a] = scores[b];
                    scores[b] = ts;
                    Move tm = moves[a];
                    moves[a] = moves[b];
                    moves[b] = tm;
                }
        return moves[rand() % pick];
    }
    return bestMove;
}

// Per-piece evaluation value in 1/16-point units, indexed by the Chebyshev
// distance d to the target bottle (d <= BOARD_SIZE - 1 = 5): round(10/(d+1))
// plus the 50-point (800/16) adjacency bonus when d == 1. Lives in flash on
// AVR; read through EVAL_VALUE_AT below.
static const int16_t EVAL_VALUE[BOARD_SIZE] DATA_PROGMEM = {160, 880, 53,
                                                            40,  32,  27};

static int16_t evalValueAt(uint8_t d) {
#if defined(__AVR__)
    return (int16_t)pgm_read_word(&EVAL_VALUE[d]);
#else
    return EVAL_VALUE[d];
#endif
}

// AI Level 4 evaluation: caps close to the opponent's bottle are worth more;
// adjacency to the target bottle is a large bonus. Sign follows rootColor.
int16_t aiEvaluate(const GameState &gs, Piece rootColor) {
#ifdef AI_PROF
    ++aiEvalCount;
#endif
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
            int16_t value = evalValueAt(d);
            score += (p == rootColor) ? value : -value;
        }
    }
    return score;
}

// Leaf evaluation with the configured random jitter (1/16-point units).
static int16_t aiLeafScore(const GameState &gs, Piece rootColor,
                           const AIConfig &cfg) {
    int16_t score = aiEvaluate(gs, rootColor);
    if (cfg.noise > 0)
        score += (int16_t)(rand() % (2 * (int)cfg.noise + 1)) - cfg.noise;
    return score;
}

// Minimax node with alpha-beta pruning. `rootDepth` is the total plies
// searched for this turn (ply numbering and move-list slots are relative to
// it); called with depth rootDepth-1 after the root move has been applied.
// At depth 1 the children are scored with aiLeafScore directly instead of
// recursing into depth 0: each aiMinimax frame carries a 73-byte GameState
// clone (~108 B of stack), and an L4 search must not spend one more frame
// at the deepest point of the recursion.
int16_t aiMinimax(const GameState &board, uint8_t depth, bool maximizing,
                  int16_t alpha, int16_t beta, Piece rootColor,
                  uint8_t rootDepth, const AIConfig &cfg) {
#ifdef AI_PROF
    ++aiNodeCount;
#endif
    if (depth == 0)
        return aiLeafScore(board, rootColor, cfg);
    // ply number of the moves made at this node (the root move was ply 1)
    const uint8_t ply = rootDepth - depth + 1;
    if (validMoveCount == 0) {
        // current player has no legal moves: already defeated
        return winScore(false, ply, !maximizing);
    }

    // Snapshot this node's move list (the globals hold the child lists after
    // applyMove) and sort by distance to the current player's target bottle
    // so alpha-beta prunes early; the minimizing player only tries the top
    // `beam` of them. Distances are computed once into aiMoveDists and
    // carried along by the sort; everything happens in the global buffers,
    // not on the stack.
    const uint8_t slot = rootDepth - depth;
    Move *moves = aiMoveLists[slot];
    uint8_t count = validMoveCount;
    uint8_t tx, ty;
    targetBottle(curPlayer(board), tx, ty);
    for (uint8_t i = 0; i < count; ++i) {
        moves[i] = validMoves[i];
        aiMoveDists[i] = chebyshevDist(moves[i].dstX, moves[i].dstY, tx, ty);
    }
    for (uint8_t i = 1; i < count; ++i) {
        Move m = moves[i];
        uint8_t d = aiMoveDists[i];
        uint8_t j = i;
        while (j > 0 && aiMoveDists[j - 1] > d) {
            moves[j] = moves[j - 1];
            aiMoveDists[j] = aiMoveDists[j - 1];
            --j;
        }
        moves[j] = m;
        aiMoveDists[j] = d;
    }
    if (!maximizing && cfg.beam && count > cfg.beam)
        count = cfg.beam;

    int16_t best = maximizing ? -AI_INF : AI_INF;
    for (uint8_t i = 0; i < count; ++i) {
        GameState cloned;
        applyMove(board, moves[i], cloned);
        if (cloned.winner != Piece::None) {
            // the mover ended the game: capture or stalemate win
            bool capture = (cloned.winner == Piece::Bottle0 ||
                            cloned.winner == Piece::Bottle1);
            return winScore(capture, ply, curPlayer(board) == rootColor);
        }
        int16_t score;
        if (depth == 1)
            // leaf: score the position directly, no extra search frame
            score = aiLeafScore(cloned, rootColor, cfg);
        else
            score = aiMinimax(cloned, depth - 1, !maximizing, alpha, beta,
                              rootColor, rootDepth, cfg);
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

bool movePiece(const GameState &gs, uint8_t srcX, uint8_t srcY,
               uint8_t direction, GameState &newState, Move *outMove) {
    const Cell &piece = gs.board[srcX][srcY];
    if (piece.player == curPlayer(gs)) {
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
#ifdef AI_PROF
    ++aiApplyCount;
#endif
    newState = gs;
    // the mover has now made its first move (debut detection for the AI)
    if (gs.curIsP1)
        newState.p1Moved = 1;
    else
        newState.p0Moved = 1;
    const Cell &piece = newState.board[m.srcX][m.srcY];
    auto dstPlayer = newState.board[m.dstX][m.dstY].player;
    if (dstPlayer == Piece::Bottle0 || dstPlayer == Piece::Bottle1) {
        // landed on opponent bottle
        newState.winner = (curPlayer(newState) == Piece::P0) ? Piece::Bottle0
                                                             : Piece::Bottle1;
    } else {
        setCurPlayer(newState,
                     curPlayer(newState) == Piece::P0 ? Piece::P1 : Piece::P0);
    }
    newState.board[m.dstX][m.dstY].player = piece.player;
    newState.board[m.srcX][m.srcY].player = Piece::None;
    updateValidMoves(newState);
    if (newState.winner == Piece::None && validMoveCount == 0) {
        // no valid moves for current player
        newState.winner =
            (curPlayer(newState) == Piece::P0) ? Piece::P1 : Piece::P0;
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

bool canMoveTo(const GameState &gs, uint8_t x, uint8_t y, Piece player) {
    auto p = gs.board[x][y].player;
    return p == Piece::None || (player == Piece::P0 && p == Piece::Bottle1) ||
           (player == Piece::P1 && p == Piece::Bottle0);
}

void updateValidMoves(GameState &gs) {
    uint8_t dstX, dstY;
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
                if (piece.player == curPlayer(gs)) {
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