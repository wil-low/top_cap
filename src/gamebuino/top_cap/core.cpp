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
// Debug probe (disabled after the stack fix was verified on-device):
// records the minimum stack headroom — free bytes between static data and
// the stack pointer, same technique as Gamebuino::getFreeRam — into
// aiMinFreeStack at the deepest points of the AI search. Uncomment the
// definition here, the extern in core.h, the aiProbeStack() calls below
// and the corner print in top_cap.ino to re-enable.
// uint16_t aiMinFreeStack = 0xFFFF;
//
// #if defined(__AVR__)
// extern int __heap_start;
// extern int *__brkval;
// static inline void aiProbeStack() {
//     int v;
//     int base = (__brkval != 0) ? (int)__brkval : (int)&__heap_start;
//     uint16_t freeBytes = (uint16_t)((int)&v - base);
//     if (freeBytes < aiMinFreeStack)
//         aiMinFreeStack = freeBytes;
// }
// #else
// static inline void aiProbeStack() {}
// #endif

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

// Rollout engine (L1): defined below aiLeafScore, dispatched per root move
// by aiRootMoveScore in the incremental root search. noinline keeps the
// rollout's 73-byte clones out of the caller's frame — GCC otherwise
// inlines them into the shared root function and inflates the minimax
// path's stack by ~73 bytes (stack-budget regression).
static int16_t aiRollout(GameState &board, Piece rootColor,
                         const AIConfig &cfg);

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

// Per-level tuning (see doc/strategy.md): engine = search strategy, depth =
// plies searched, beam = candidates per minimizing node (0 = all), noise =
// leaf-eval jitter amplitude in 1/16-point units, blunderPct = percent
// chance of a uniformly random legal move, debutPick = best-scoring moves to
// choose a player's first move from (1 = always the best), rolloutPly = per-
// rollout ply cap. Lives in flash on AVR (PROGMEM), read only via
// aiConfigAt().
const AIConfig aiConfigs[4] DATA_PROGMEM = {
    // L1: rollout search — plays each root move out to a win/stalemate (or
    // the ply cap); noise/blunder knobs match L2's for a fair comparison
    {AIStrategy::Rollout, 0, 0, 10, 25, 4, 64},
    {AIStrategy::Minimax, 2, 0, 10, 25, 4, 0}, // L2: opponent's best reply
    {AIStrategy::Minimax, 3, 6, 4, 10, 4, 0},  // L3: 3-ply search, beam 6
    {AIStrategy::Minimax, 4, 6, 4, 5, 4, 0},   // L4: full strength
};

// Read one aiConfigs entry (flash on AVR, plain RAM on the host).
AIConfig aiConfigAt(uint8_t index) {
    const AIConfig *p = &aiConfigs[index];
    AIConfig cfg;
#if defined(__AVR__)
    cfg.engine = static_cast<AIStrategy>(pgm_read_byte(&p->engine));
    cfg.depth = pgm_read_byte(&p->depth);
    cfg.beam = pgm_read_byte(&p->beam);
    cfg.noise = (int16_t)pgm_read_word(&p->noise);
    cfg.blunderPct = pgm_read_byte(&p->blunderPct);
    cfg.debutPick = pgm_read_byte(&p->debutPick);
    cfg.rolloutPly = pgm_read_byte(&p->rolloutPly);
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
// for the human side; no AI level uses it (blunders draw from validMoves
// directly).
Move aiRandom(const GameState &gs) {
    (void)gs;
    return validMoves[rand() % validMoveCount];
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

// Rollout: play both sides out from `board` (already past the root move) to
// a win or the cfg.rolloutPly ply cap. Policy: each side greedily plays the
// move that minimizes the distance of its destination to its own target
// bottle, ties broken uniformly at random. Iterative, so the "depth" costs
// no stack — one 73-byte clone per ply. Scoring: a win ranks with winScore
// (capture beats stalemate, sooner beats later — never jittered); a rollout
// still undecided at the cap is scored by the leaf evaluation, so cfg.noise
// blurs exactly the outcomes the policy could not decide.
static __attribute__((noinline)) int16_t aiRollout(GameState &board,
                                                   Piece rootColor,
                                                   const AIConfig &cfg) {
    // aiProbeStack(); // debug: see aiMinFreeStack note at the top
    uint8_t ply = 2; // the root move was ply 1
    while (ply <= cfg.rolloutPly) {
        const Piece mover = curPlayer(board);
        // applyMove keeps the validMoves global current for curPlayer and
        // sets winner on capture or stalemate, so no extra move generation.
        uint8_t tx, ty;
        targetBottle(mover, tx, ty);
        // closest move to the mover's target bottle, random tie-break
        // (reservoir sampling over equal distances)
        uint8_t pick = 0, bestD = 0xFF, ties = 0;
        for (uint8_t i = 0; i < validMoveCount; ++i) {
            uint8_t d =
                chebyshevDist(validMoves[i].dstX, validMoves[i].dstY, tx, ty);
            if (d < bestD) {
                bestD = d;
                ties = 1;
                pick = i;
            } else if (d == bestD) {
                ++ties;
                if ((uint8_t)(rand() % ties) == 0)
                    pick = i;
            }
        }
        GameState next;
        applyMove(board, validMoves[pick], next);
        board = next;
        if (board.winner != Piece::None)
            return winScore(board.winner == Piece::Bottle0 ||
                                board.winner == Piece::Bottle1,
                            ply, mover == rootColor);
        ++ply;
    }
    // ply cap reached: undecided — score the final position like a leaf
    return aiLeafScore(board, rootColor, cfg);
}

// ---- Incremental root search ---------------------------------------------
// The root loop scores one root move at a time; aiSearchBegin/aiSearchStep
// expose that loop to the UI so the board can keep drawing and input can be
// polled between root moves instead of freezing for the whole turn (an L4
// debut — the unpruned root — takes seconds on the ATmega). One step = one
// root subtree (a full minimax subtree or a full rollout): the natural yield
// point, since subdividing inside aiMinimax would need an explicit-stack
// rewrite. All search state is scalar — the root move snapshot lives in
// aiMoveLists[0], the debut scores in aiRootScores — and there is only ever
// one AI turn in flight, so nothing but the fields below persists between
// steps. `gs` stays unchanged across the whole search and is passed to each
// step; it may be any reference to the same board.
static struct {
    bool active;
    bool rollout; // true: Rollout engine (aiRollout), false: minimax
    AIConfig cfg;
    Piece rootColor;
    bool debut;    // debutPick > 1 and this is the side to move's first move
    uint8_t index; // root moves scored so far
    uint8_t count; // total root moves
    Move bestMove;
    int16_t bestScore;
    int16_t alpha; // root alpha (only meaningful when !debut)
} aiRoot;

// Score one root move: apply it, then evaluate the resulting position.
// An immediate win ranks with winScore (capture beats stalemate, both beat
// any later win); Rollout levels play the position out with aiRollout,
// Minimax levels search it with alpha-beta. On a debut every root score
// must be exact, so the root is searched without pruning there.
// noinline keeps its 73-byte clone out of aiSearchStep's frame.
static __attribute__((noinline)) int16_t aiRootMoveScore(const GameState &gs,
                                                         const Move &m) {
    // aiProbeStack(); // debug: see aiMinFreeStack note at the top
    GameState cloned;
    applyMove(gs, m, cloned);
    if (cloned.winner != Piece::None)
        // immediate win: capture beats stalemate, both beat later wins
        return winScore(cloned.winner == Piece::Bottle0 ||
                            cloned.winner == Piece::Bottle1,
                        1, true);
    if (aiRoot.rollout)
        return aiRollout(cloned, aiRoot.rootColor, aiRoot.cfg);
    return aiMinimax(cloned, aiRoot.cfg.depth - 1, false,
                     aiRoot.debut ? -AI_INF : aiRoot.alpha, AI_INF,
                     aiRoot.rootColor, aiRoot.cfg.depth, aiRoot.cfg);
}

// Finish the search: on a debut tie the cfg.debutPick best scores and pick
// one uniformly at random (partial sort, ties in arbitrary order), else
// take the best-scoring root move. Clears the search state.
static bool aiRootFinish(Move *outMove) {
    Move best = aiRoot.bestMove;
    if (aiRoot.debut) {
        Move *moves = aiMoveLists[0];
        int16_t *scores = aiRootScores;
        uint8_t pick = aiRoot.cfg.debutPick;
        if (pick > aiRoot.count)
            pick = aiRoot.count;
        for (uint8_t a = 0; a < pick; ++a)
            for (uint8_t b = a + 1; b < aiRoot.count; ++b)
                if (scores[b] > scores[a]) {
                    int16_t ts = scores[a];
                    scores[a] = scores[b];
                    scores[b] = ts;
                    Move tm = moves[a];
                    moves[a] = moves[b];
                    moves[b] = tm;
                }
        best = moves[rand() % pick];
    }
    aiRoot.active = false;
    *outMove = best;
    return true;
}

// Start a root search for `gs` with `cfg` (blunder check first). Returns
// true when the search is already complete — blunder, or no legal moves —
// with the chosen move in *outMove; otherwise the search state is set up
// and the caller must call aiSearchStep() with the same `gs` until it
// returns true.
bool aiSearchBegin(const GameState &gs, const AIConfig &cfg, Move *outMove) {
    // aiProbeStack(); // debug: see aiMinFreeStack note at the top
    if (cfg.blunderPct && (uint8_t)(rand() % 100) < cfg.blunderPct) {
        // blunder: a uniformly random legal move, search skipped
        *outMove = validMoves[rand() % validMoveCount];
        return true;
    }
    const uint8_t count = validMoveCount;
    if (count == 0)
        // defensive: no legal moves to search; callers must not reach here
        *outMove = Move{0, 0, 0, 0};
    else {
        aiRoot.rollout = cfg.engine == AIStrategy::Rollout;
        aiRoot.cfg = cfg;
        aiRoot.rootColor = curPlayer(gs);
        // debut = the side to move's first move of the game, at the natural
        // point of strict alternation: P0's first move (neither side has
        // moved yet) or P1's first move (exactly P0 has moved). Equivalent
        // to the old moveCount == 0/1 check, including artificial states.
        aiRoot.debut = cfg.debutPick > 1 && (aiRoot.rootColor == Piece::P0
                                                 ? !(gs.p0Moved || gs.p1Moved)
                                                 : (gs.p0Moved && !gs.p1Moved));
        // Snapshot the root moves: applyMove (below, in the steps) clobbers
        // the validMoves global.
        Move *moves = aiMoveLists[0];
        for (uint8_t i = 0; i < count; ++i)
            moves[i] = validMoves[i];
        aiRoot.index = 0;
        aiRoot.count = count;
        aiRoot.bestMove = moves[0];
        aiRoot.bestScore = -AI_INF;
        aiRoot.alpha = -AI_INF;
        aiRoot.active = true;
    }
    return count == 0;
}

// Score the next root move; returns true when the search is complete with
// the chosen move in *outMove. Call only after aiSearchBegin() returned
// false, and not again after this returned true.
bool aiSearchStep(const GameState &gs, Move *outMove) {
    const uint8_t i = aiRoot.index++;
    const int16_t score = aiRootMoveScore(gs, aiMoveLists[0][i]);
    if (aiRoot.debut)
        aiRootScores[i] = score;
    if (score > aiRoot.bestScore) {
        aiRoot.bestScore = score;
        aiRoot.bestMove = aiMoveLists[0][i];
        if (!aiRoot.debut && score > aiRoot.alpha)
            aiRoot.alpha = score;
    }
    if (aiRoot.index < aiRoot.count)
        return false;
    return aiRootFinish(outMove);
}

// Root search for one AI turn in one shot: blunder check, then every root
// move scored (rollout or alpha-beta minimax — see aiRootMoveScore), then
// the debut top-pick. The incremental aiSearchBegin/aiSearchStep drive the
// same loop for the UI; this wrapper runs it to completion.
Move aiSearch(const GameState &gs, const AIConfig &cfg) {
    Move m;
    if (!aiSearchBegin(gs, cfg, &m)) {
        while (!aiSearchStep(gs, &m)) {
        }
    }
    return m;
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
    // aiProbeStack(); // debug: see aiMinFreeStack note at the top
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