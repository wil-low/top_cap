#ifndef TOP_CAP_CORE_H
#define TOP_CAP_CORE_H

#include <stdint.h>

// Pure game logic: rules, move engine and AI. No Gamebuino/Arduino
// dependencies — compiled as-is into the sketch (top_cap.ino) and into the
// host-side tests (tests/ai_matrix.cpp).

const uint8_t BOARD_SIZE = 6;

// Unscoped so Piece values assign to the 4-bit Cell::player bitfield.
enum Piece : uint8_t {
    None = 0,
    P0 = 1,
    P1 = 2,
    Bottle0 = 3,
    Bottle1 = 4,
};

enum class Direction : uint8_t {
    North = 0,
    NorthEast,
    East,
    SouthEast,
    South,
    SouthWest,
    West,
    NorthWest
};

enum class AI_Level : uint8_t {
    Human = 0,
    L1,
    L2,
    L3,
    L4
};

// AI search strategy. Minimax: alpha-beta over cfg.depth plies with a
// static leaf evaluation. Rollout: each root move is played out with a
// greedy race policy until a side wins or cfg.rolloutPly plies have passed
// (L1 only for now — see aiRollout in core.cpp).
enum class AIStrategy : uint8_t {
    Minimax,
    Rollout
};

// All AI scores are int16_t — no floats anywhere (the ATmega328 has no FPU
// and software float math is slow). Evaluation is in 1/16-point units
// (|eval| <= 8 * 880 = 7040); win scores stay far above that.
const int16_t AI_INF = 20000;
// Win scores: capturing the base ranks above a win by leaving the opponent
// without moves (AI_WIN_STUCK), and winning sooner ranks above winning
// later (AI_WIN_PLY_PENALTY per ply, ply <= AI_MAX_DEPTH). Smallest win
// score is AI_INF - 4000 - 300 = 15700, still above any evaluation.
const int16_t AI_WIN_STUCK = AI_INF - 4000;
const int16_t AI_WIN_PLY_PENALTY = 100;

// Win score for the root player: `capture` selects base capture vs. stalemate
// win, `ply` is the move number that achieves it (1 = immediate), and
// `rootWins` flips the sign when the root player loses.
inline int16_t winScore(bool capture, uint8_t ply, bool rootWins) {
    int16_t score = (capture ? AI_INF : AI_WIN_STUCK) -
                    (int16_t)((ply - 1) * AI_WIN_PLY_PENALTY);
    return rootWins ? score : (int16_t)-score;
}
// Maximum search depth across all levels (L4 searches 4 plies). aiMoveLists
// is sized for this. Fits in 2 KB SRAM only because GameState is a lean
// 73-byte clone (players/validMoves live outside it), Move packs to 2 bytes
// and the start-layout tables live in flash (PROGMEM).
const uint8_t AI_MAX_DEPTH = 4;

// Per-level AI tuning (see doc/strategy.md). `engine` selects the search
// strategy; `depth` is the number of plies searched (the root move counts
// as one, Minimax only); `beam` is the number of candidate moves considered
// at minimizing nodes (0 = all); `noise` is the amplitude of random jitter
// added to leaf evaluations in 1/16-point units (0 = none) — for rollouts
// it jitters the score of ply-capped (undecided) rollouts; `blunderPct` is
// the percent chance of playing a uniformly random legal move instead of
// the searched choice; `debutPick` is the number of best-scoring moves a
// player's first move is chosen from (1 = always the best), used to keep
// strong-level openers varied; `rolloutPly` is the per-rollout ply cap
// (Rollout only): a rollout still undecided at the cap is scored by the
// leaf evaluation instead of a win.
struct AIConfig {
    AIStrategy engine;
    uint8_t depth;
    uint8_t beam;
    int16_t noise;
    uint8_t blunderPct;
    uint8_t debutPick;
    uint8_t rolloutPly;
};
extern const AIConfig aiConfigs[4]; // indexed by AI_Level - 1 (L1..L4)
// Read one aiConfigs entry; the table lives in flash (PROGMEM) on AVR, so
// sketch code must not index it directly.
AIConfig aiConfigAt(uint8_t index);

// player and distance pack 4 bits each (Piece <= 4, adjacent-cap count
// <= 8); dir needs the full byte. Cell is 2 bytes, so GameState is 73 B.
struct Cell {
    uint8_t player : 4;
    uint8_t distance : 4;
    uint8_t dir; // direction bitmask, distance-aware
    Cell() : player(Piece::None), distance(0), dir(0) {};
};

struct Player {
    AI_Level level;
    uint16_t games_won;
    Player() : level(AI_Level::L1), games_won(0) {};
};

// Board coordinates fit in 4 bits (BOARD_SIZE <= 16), so Move packs to 2
// bytes instead of 4 — matters for the AI's move lists and search buffers.
struct Move {
    uint8_t srcX : 4;
    uint8_t srcY : 4;
    uint8_t dstX : 4;
    uint8_t dstY : 4;
};
static_assert(BOARD_SIZE <= 16, "Move packs 4 bits per coordinate");

// The board is 72 bytes; the turn/win/debut bookkeeping packs into one more
// (73 B total) so AI search clones stay cheap. curPlayer is a 1-bit flag
// (0 = P0, 1 = P1 — read/write it via curPlayer()/setCurPlayer()); winner
// keeps its Piece values in 3 bits (None/P0/P1/Bottle0/Bottle1 — captures
// must stay distinguishable from stalemate wins); p0Moved/p1Moved replace
// the old moveCount, which only ever fed the AI's debut detection.
struct GameState {
    Cell board[BOARD_SIZE][BOARD_SIZE];
    uint8_t curIsP1 : 1; // whose turn it is (1 = P1)
    uint8_t winner : 3;  // Piece: None/P0/P1/Bottle0/Bottle1
    uint8_t p0Moved : 1; // P0 has made its first move
    uint8_t p1Moved : 1; // P1 has made its first move
    GameState() : curIsP1(0), winner(Piece::None), p0Moved(0), p1Moved(0) {
    }
};

// Piece-based accessors for the 1-bit curIsP1 flag.
inline Piece curPlayer(const GameState &gs) {
    return gs.curIsP1 ? Piece::P1 : Piece::P0;
}
inline void setCurPlayer(GameState &gs, Piece p) {
    gs.curIsP1 = (p == Piece::P1) ? 1 : 0;
}

// Player slots and the precomputed move list for curPlayer live outside
// GameState so AI search clones stay small (POD, 74 bytes).
extern Player players[2];
extern Move validMoves[4 * 8];
extern uint8_t validMoveCount;

// Debug metric (AVR only): the minimum stack headroom — free bytes between
// static data and the stack pointer — observed at the deepest points of an
// AI search. The probe in core.cpp is always compiled in; the corner print
// in top_cap.ino is toggled by its AI_STACK_PROBE define.
extern uint16_t aiMinFreeStack;

// Per-search-level move-list snapshots for the L4 search: level 0 is the
// root, minimax depths 3/2/1 use levels 1/2/3 (a node's list would otherwise
// be clobbered by applyMove on its children).
extern Move aiMoveLists[AI_MAX_DEPTH][4 * 8];

// Board setup and move engine.
// Number of start layouts in core.cpp's startPos[] table.
extern const uint8_t startPosCount;
void initBoard(GameState &gs, uint8_t posIndex);
// Byte i of the packed piece coordinates of a start layout: high nibble x,
// low nibble y. Only P0's pieces are stored (i 0..3); P1's (i 4..7) are the
// 180-degree rotation, derived by the accessor. The tables live in flash on
// AVR, so they are read through this accessor (which also works unchanged
// on the host).
uint8_t getStartPositionByte(uint8_t posIndex, uint8_t index);
bool relPos(uint8_t srcX, uint8_t srcY, Direction dir, uint8_t distance,
            uint8_t &outX, uint8_t &outY);
bool canMoveTo(const GameState &gs, uint8_t x, uint8_t y, Piece player);
void updateValidMoves(GameState &gs);
void applyMove(const GameState &gs, const Move &m, GameState &newState);
// outMove (optional): the move that was applied, for UI animation.
bool movePiece(const GameState &gs, uint8_t srcX, uint8_t srcY,
               uint8_t direction, GameState &newState, Move *outMove = 0);

// AI.
bool isAi(Piece player);
Move aiSelectMove(const GameState &gs);
void targetBottle(Piece player, uint8_t &bx, uint8_t &by);
uint8_t chebyshevDist(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);
Move aiRandom(const GameState &gs);
// Evaluation in 1/16-point units (see EVAL_VALUE in core.cpp).
int16_t aiEvaluate(const GameState &gs, Piece rootColor);
// Root search for one AI turn: blunder check, then minimax over the legal
// moves. Returns the chosen move without applying it.
Move aiSearch(const GameState &gs, const AIConfig &cfg);
// The same root search split across calls so the UI can draw and poll input
// between root moves (an unpruned L4 debut takes seconds on the AVR).
// aiSearchBegin prepares the search and returns true when it is already
// complete (blunder or no legal moves) with the chosen move in *outMove;
// otherwise the caller must call aiSearchStep() with the same unchanged `gs`
// (one root subtree scored per step) until it returns true with the chosen
// move in *outMove.
bool aiSearchBegin(const GameState &gs, const AIConfig &cfg, Move *outMove);
bool aiSearchStep(const GameState &gs, Move *outMove);
// Minimax node: `rootDepth` is the total plies searched (for ply numbering
// and move-list slots); `cfg` carries the beam width and leaf noise. At
// depth 1 the children are scored directly (aiLeafScore) instead of
// recursing into depth 0, which keeps one full 73-byte-clone search frame
// off the stack at the deepest point of an L4 search.
int16_t aiMinimax(const GameState &board, uint8_t depth, bool maximizing,
                  int16_t alpha, int16_t beta, Piece rootColor,
                  uint8_t rootDepth, const AIConfig &cfg);

#endif // TOP_CAP_CORE_H