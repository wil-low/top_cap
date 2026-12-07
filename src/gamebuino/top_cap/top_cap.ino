#include <Gamebuino.h>

const uint8_t BOARD_SIZE = 6;
const uint8_t BOARD_X = 18;
const uint8_t BOARD_Y = 0;
const uint8_t CELL_SIZE = 8;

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

enum class Phase : uint8_t {
    HumanTurn,
    AiTurn,
    GameOver
};

const uint8_t AI_DELAY_FRAMES = 30;

const float AI_INF = 1e9f;
// Depth 4 (1 root move + 3 in minimax). Fits in 2 KB SRAM only because
// GameState is a lean 110-byte clone (players/validMoves live outside it)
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

// 'bottle0', 8x8px
const byte spr_bottle0[] PROGMEM = {8,    8,    0x42, 0xbd, 0x42,
                                    0x42, 0x42, 0x42, 0xbd, 0x42};
// 'bottle1', 8x8px
const byte spr_bottle1[] PROGMEM = {8,    8,    0x7e, 0xbd, 0xc3,
                                    0xc3, 0xc3, 0xc3, 0xbd, 0x7e};

const uint8_t pos0[] PROGMEM = {/* P0: */ 0, 2, 1, 3, 2, 4, 3, 5,
                                /* P1: */ 2, 0, 3, 1, 4, 2, 5, 3};
const uint8_t pos1[] PROGMEM = {/* P0: */ 0, 4, 1, 4, 2, 4, 3, 4,
                                /* P1: */ 2, 1, 3, 1, 4, 1, 5, 1};
const uint8_t pos2[] PROGMEM = {/* P0: */ 0, 4, 1, 4, 4, 3, 5, 3,
                                /* P1: */ 0, 2, 1, 2, 4, 1, 5, 1};
const uint8_t pos3[] PROGMEM = {/* P0: */ 0, 3, 1, 3, 2, 4, 2, 5,
                                /* P1: */ 3, 0, 3, 1, 4, 2, 5, 2};
const uint8_t *startPos[] = {pos0, pos1, pos2, pos3};

struct GameState {
    Cell board[BOARD_SIZE][BOARD_SIZE];
    Piece curPlayer;
    Piece winner;
};

// Player slots and the precomputed move list for curPlayer live outside
// GameState so AI search clones stay small (POD, 110 bytes).
struct Player players[2];
Move validMoves[4 * 8];
uint8_t validMoveCount;

// Per-search-level move-list snapshots for the L4 search: level 0 is the
// root, minimax depths 3/2/1 use levels 1/2/3 (a node's list would otherwise
// be clobbered by applyMove on its children).
Move aiMoveLists[AI_MAX_DEPTH][4 * 8];

Gamebuino gb;
GameState gameState;

uint8_t pSelX = 0;
uint8_t pSelY = 0;
uint8_t dirSel = 0;

uint8_t startPosition = 1;
Phase phase = Phase::HumanTurn;
uint8_t aiDelay = 0;

void setup() {
    gb.begin();
    srand(gb.frameCount);
    initGame(startPosition);
}

void loop() {
    // Main loop.
    if (gb.update()) {
        switch (phase) {
        case Phase::HumanTurn:
            handleHumanTurn();
            break;
        case Phase::AiTurn:
            handleAiTurn();
            break;
        case Phase::GameOver:
            handleGameOver();
            break;
        }
        drawBoard();
    }
}

void initGame(uint8_t posIndex) {
    pSelX = 0;
    pSelY = 0;
    dirSel = 0;
    gameState.curPlayer = Piece::P0;
    gameState.winner = Piece::None;
    validMoveCount = 0;

    players[0].id = Piece::P0;
    players[0].level = AI_Level::Human;
    players[1].id = Piece::P1;
    players[1].level = AI_Level::L1; // hardcoded for P1
    aiDelay = 0;
    phase = isAi(gameState.curPlayer) ? Phase::AiTurn : Phase::HumanTurn;
    if (phase == Phase::AiTurn)
        aiDelay = AI_DELAY_FRAMES;

    for (uint8_t i = 0; i < BOARD_SIZE; ++i)
        for (uint8_t j = 0; j < BOARD_SIZE; ++j)
            gameState.board[i][j].player = Piece::None;

    gameState.board[0][BOARD_SIZE - 1].player = Piece::Bottle0;
    gameState.board[BOARD_SIZE - 1][0].player = Piece::Bottle1;

    auto p = startPos[posIndex];
    uint8_t x, y;
    for (uint8_t i = 0; i < 4; ++i) {
        x = pgm_read_byte(p++);
        y = pgm_read_byte(p++);
        gameState.board[x][y].player = Piece::P0;
    }
    for (uint8_t i = 0; i < 4; ++i) {
        x = pgm_read_byte(p++);
        y = pgm_read_byte(p++);
        gameState.board[x][y].player = Piece::P1;
    }
    updateValidMoves(gameState);
}

bool isAi(Piece player) {
    return players[player == Piece::P0 ? 0 : 1].level != AI_Level::Human;
}

// Move to the next phase based on the current game state.
void advanceTurn() {
    if (gameState.winner != Piece::None) {
        phase = Phase::GameOver;
    } else if (isAi(gameState.curPlayer)) {
        phase = Phase::AiTurn;
        aiDelay = AI_DELAY_FRAMES;
    } else {
        phase = Phase::HumanTurn;
    }
}

void drawBoard() {
    gb.display.setColor(BLACK);

    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        gb.display.drawFastVLine(BOARD_X - 2, BOARD_Y + 1 + i * CELL_SIZE,
                                 CELL_SIZE - 2);
        gb.display.drawFastVLine(BOARD_X + BOARD_SIZE * CELL_SIZE + 1,
                                 BOARD_Y + 1 + i * CELL_SIZE, CELL_SIZE - 2);
    }

    // pieces
    gb.display.setColor(BLACK);

    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        for (uint8_t j = 0; j < BOARD_SIZE; ++j) {
            const Cell &piece = gameState.board[i][j];
            uint8_t x = BOARD_X + i * CELL_SIZE;
            uint8_t y = BOARD_Y + j * CELL_SIZE;
            switch (piece.player) {
            case Piece::P0:
            case Piece::P1:
                gb.display.drawFastHLine(x + 2, y + 1, 4);
                gb.display.drawFastHLine(x + 2, y + 6, 4);
                gb.display.drawFastVLine(x + 1, y + 2, 4);
                gb.display.drawFastVLine(x + 6, y + 2, 4);
                if (piece.player == Piece::P1)
                    gb.display.fillRect(x + 2, y + 2, 4, 4);
                break;
            case Piece::Bottle0:
                gb.display.drawBitmap(x, y, spr_bottle0);
                break;
            case Piece::Bottle1:
                gb.display.drawBitmap(x, y, spr_bottle1);
                break;
            }
        }
    }
    drawPieceSelection(gameState.curPlayer);
}

void drawPieceSelection(Piece player) {
    // whose turn is
    gb.display.setColor(BLACK);
    if (player == Piece::P0) {
        gb.display.cursorX = 3;
        gb.display.cursorY = 41;
        gb.display.print("P0");
    } else {
        gb.display.cursorX = 71;
        gb.display.cursorY = 1;
        gb.display.print("P1");
    }
    if (gameState.winner != Piece::None) {
        gb.display.cursorX = 71;
        gb.display.cursorY = 41;
        gb.display.print("W:");
        gb.display.print(static_cast<uint8_t>(gameState.winner));
    } else {
        const Cell &piece = gameState.board[pSelX][pSelY];
        bool canSelect = (piece.player == player) && piece.dir;

        gb.display.setColor(canSelect ? GRAY : BLACK);
        uint8_t x = BOARD_X + pSelX * CELL_SIZE;
        uint8_t y = BOARD_Y + pSelY * CELL_SIZE;
        gb.display.drawPixel(x, y);
        gb.display.drawPixel(x + CELL_SIZE - 1, y);
        gb.display.drawPixel(x + CELL_SIZE - 1, y + CELL_SIZE - 1);
        gb.display.drawPixel(x, y + CELL_SIZE - 1);
        gb.display.setColor(BLACK);

        if (canSelect) {
            // draw valid moves
            uint8_t dstX, dstY;
            for (uint8_t k = 0; k < 8; ++k) {
                if ((piece.dir & (1 << k)) &&
                    relPos(pSelX, pSelY, static_cast<Direction>(k),
                           piece.distance, dstX, dstY)) {
                    x = BOARD_X + dstX * CELL_SIZE;
                    y = BOARD_Y + dstY * CELL_SIZE;
                    gb.display.fillRect(x + 3, y + 3, 2, 2);
                    if (dirSel == k) {
                        gb.display.drawPixel(x + 2, y + 2);
                        gb.display.drawPixel(x + CELL_SIZE - 3, y + 2);
                        gb.display.drawPixel(x + CELL_SIZE - 3,
                                             y + CELL_SIZE - 3);
                        gb.display.drawPixel(x + 2, y + CELL_SIZE - 3);
                    }
                }
            }
        }
        gb.display.cursorX = 3;
        gb.display.cursorY = 0;
        gb.display.print(validMoveCount);
    }
}

void handleHumanTurn() {
    // Handle buttons when user is using the arrow cursor to navigate.
    if (gb.buttons.pressed(BTN_RIGHT)) {
        if (pSelX < BOARD_SIZE - 1) {
            ++pSelX;
            adjustDirSel();
        }
    } else if (gb.buttons.pressed(BTN_LEFT)) {
        if (pSelX > 0) {
            --pSelX;
            adjustDirSel();
        }
    } else if (gb.buttons.pressed(BTN_DOWN)) {
        if (pSelY < BOARD_SIZE - 1) {
            ++pSelY;
            adjustDirSel();
        }
    } else if (gb.buttons.pressed(BTN_UP)) {
        if (pSelY > 0) {
            --pSelY;
            adjustDirSel();
        }
    } else if (gb.buttons.pressed(BTN_B)) {
        // select direction
        dirSel = (dirSel + 1) % 8;
        adjustDirSel();
    } else if (gb.buttons.pressed(BTN_A)) {
        GameState newState;
        if (movePiece(gameState, pSelX, pSelY, dirSel, newState)) {
            gameState = newState;
            advanceTurn();
        }
    }
}

void handleAiTurn() {
    if (aiDelay > 0) {
        --aiDelay;
        return;
    }
    if (validMoveCount == 0) {
        // Should not happen: defeat is detected when entering this phase.
        advanceTurn();
        return;
    }
    Move m = aiSelectMove(gameState);
    GameState newState;
    applyMove(gameState, m, newState);
    gameState = newState;
    advanceTurn();
}

void handleGameOver() {
    if (gb.buttons.pressed(BTN_C)) {
        // start new game
        initGame(startPosition);
    }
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

// Straight-line (Euclidean) distance between two cells.
float straightLen(uint8_t x0, uint8_t y0, uint8_t x1, uint8_t y1) {
    int dx = (int)x0 - (int)x1;
    int dy = (int)y0 - (int)y1;
    return sqrt((float)(dx * dx + dy * dy));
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
    Move bestMove = validMoves[0];
    float bestScore = -AI_INF;
    for (uint8_t i = 0; i < validMoveCount; ++i) {
        const Move &m = validMoves[i];
        GameState boardCopy;
        applyMove(gs, m, boardCopy);
        if (boardCopy.winner != Piece::None) {
            // we landed on the opponent's bottle: game over, we won
            return m;
        }
        // opponent's best greedy reply: minimal distance to their own bottle
        float worst = 0.0f;
        if (validMoveCount > 0) {
            uint8_t tx, ty;
            targetBottle(boardCopy.curPlayer, tx, ty);
            worst = AI_INF;
            for (uint8_t j = 0; j < validMoveCount; ++j) {
                float d = (float)chebyshevDist(validMoves[j].dstX,
                                               validMoves[j].dstY, tx, ty);
                if (d < worst)
                    worst = d;
            }
        }
        float ourReach = straightLen(m.dstX, m.dstY, oppX, oppY);
        float score = -ourReach - worst * 0.5f;
        if (score > bestScore) {
            bestScore = score;
            bestMove = m;
        }
    }
    return bestMove;
}

// AI Level 4 evaluation: caps close to the opponent's bottle are worth more;
// adjacency to the target bottle is a large bonus. Sign follows rootColor.
float aiEvaluate(const GameState &gs, Piece rootColor) {
    float score = 0.0f;
    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        for (uint8_t j = 0; j < BOARD_SIZE; ++j) {
            Piece p = static_cast<Piece>(gs.board[i][j].player);
            if (p != Piece::P0 && p != Piece::P1)
                continue;
            // P0 approaches Bottle1, P1 approaches Bottle0
            uint8_t d = (p == Piece::P0)
                            ? chebyshevDist(i, j, BOARD_SIZE - 1, 0)
                            : chebyshevDist(i, j, 0, BOARD_SIZE - 1);
            float value = 10.0f / (float)(d + 1);
            if (d == 1)
                value += 50.0f; // adjacent to the target bottle
            score += (p == rootColor) ? value : -value;
        }
    }
    return score;
}

// AI Level 4: minimax with alpha-beta pruning; called with depth
// AI_MAX_DEPTH-1 after the root move has been applied.
float aiMinimax(const GameState &board, uint8_t depth, bool maximizing,
                float alpha, float beta, Piece rootColor) {
    if (depth == 0)
        return aiEvaluate(board, rootColor);
    if (validMoveCount == 0) {
        // current player has no legal moves: already defeated
        return maximizing ? -AI_INF : AI_INF;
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

    float best = maximizing ? -AI_INF : AI_INF;
    for (uint8_t i = 0; i < count; ++i) {
        GameState cloned;
        applyMove(board, moves[i], cloned);
        if (cloned.winner != Piece::None) {
            // the mover captured the target bottle
            return board.curPlayer == rootColor ? AI_INF : -AI_INF;
        }
        float score =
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
    float bestScore = -AI_INF;
    float alpha = -AI_INF;
    const float beta = AI_INF;
    for (uint8_t i = 0; i < count; ++i) {
        GameState cloned;
        applyMove(gs, moves[i], cloned);
        float score;
        if (cloned.winner != Piece::None)
            score = AI_INF; // immediate win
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
               uint8_t direction, GameState &newState) {
    const Cell &piece = gs.board[srcX][srcY];
    if (piece.player == gs.curPlayer) {
        uint8_t dstX, dstY;
        if ((piece.dir & (1 << direction)) &&
            relPos(srcX, srcY, static_cast<Direction>(direction),
                   piece.distance, dstX, dstY)) {
            Move m = {srcX, srcY, dstX, dstY};
            applyMove(gs, m, newState);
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

void adjustDirSel() {
    const Cell &piece = gameState.board[pSelX][pSelY];
    if (piece.dir) {
        uint8_t d = dirSel;
        while (true) {
            if (piece.dir & (1 << d)) {
                dirSel = d;
                break;
            }
            d = (d + 1) % 8;
        }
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
