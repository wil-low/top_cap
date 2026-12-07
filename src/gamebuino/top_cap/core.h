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

const float AI_INF = 1e9f;
// Depth 4 (1 root move + 3 in minimax). Fits in 2 KB SRAM only because
// GameState is a lean 74-byte clone (players/validMoves live outside it)
// and Move packs to 2 bytes.
const uint8_t AI_MAX_DEPTH = 4;     // L4: 1 root move + 3 in minimax
const uint8_t AI_MIN_BRANCHING = 6; // L4: minimizing player tries top 6 moves

// player and distance pack 4 bits each (Piece <= 4, adjacent-cap count
// <= 8); dir needs the full byte. Cell is 2 bytes, so GameState is 74 B.
struct Cell {
    uint8_t player : 4;
    uint8_t distance : 4;
    uint8_t dir; // direction bitmask, distance-aware
    Cell() : player(Piece::None), distance(0), dir(0) {};
};

struct Player {
    Piece id;
    AI_Level level;
    uint16_t games_won;
    uint16_t games_total;
    Player()
        : id(Piece::P0), level(AI_Level::L1), games_won(0), games_total(0) {};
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

struct GameState {
    Cell board[BOARD_SIZE][BOARD_SIZE];
    Piece curPlayer;
    Piece winner;
};

// Player slots and the precomputed move list for curPlayer live outside
// GameState so AI search clones stay small (POD, 74 bytes).
extern Player players[2];
extern Move validMoves[4 * 8];
extern uint8_t validMoveCount;

// Per-search-level move-list snapshots for the L4 search: level 0 is the
// root, minimax depths 3/2/1 use levels 1/2/3 (a node's list would otherwise
// be clobbered by applyMove on its children).
extern Move aiMoveLists[AI_MAX_DEPTH][4 * 8];

// Board setup and move engine.
void initBoard(GameState &gs, uint8_t posIndex);
bool relPos(uint8_t srcX, uint8_t srcY, Direction dir, uint8_t distance,
            uint8_t &outX, uint8_t &outY);
bool canMoveTo(GameState &gs, uint8_t x, uint8_t y, Piece player);
void updateValidMoves(GameState &gs);
void applyMove(const GameState &gs, const Move &m, GameState &newState);
// outMove (optional): the move that was applied, for UI animation.
bool movePiece(const GameState &gs, uint8_t srcX, uint8_t srcY,
               uint8_t direction, GameState &newState,
               Move *outMove = 0);

// AI.
bool isAi(Piece player);
Move aiSelectMove(const GameState &gs);
void targetBottle(Piece player, uint8_t &bx, uint8_t &by);
uint8_t chebyshevDist(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);
float straightLen(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1);
Move aiRandom(const GameState &gs);
Move aiGreedy(const GameState &gs);
Move aiMinimax1(const GameState &gs);
float aiEvaluate(const GameState &gs, Piece rootColor);
float aiMinimax(const GameState &board, uint8_t depth, bool maximizing,
                float alpha, float beta, Piece rootColor);
Move aiMinimax4(const GameState &gs);

#endif // TOP_CAP_CORE_H