#include <Gamebuino.h>

const uint8_t BOARD_SIZE = 6;
const uint8_t BOARD_X = 18;
const uint8_t BOARD_Y = 0;
const uint8_t CELL_SIZE = 8;

enum class Piece : uint8_t {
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
    L3
};

enum class Phase : uint8_t {
    HumanTurn,
    AiTurn,
    GameOver
};

const uint8_t AI_DELAY_FRAMES = 30;

struct Cell {
    Piece player;
    uint8_t distance; // exact move distance
    uint8_t dir;      // direction bitmask, distance-aware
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

struct Move {
    uint8_t srcX;
    uint8_t srcY;
    uint8_t dstX;
    uint8_t dstY;
};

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
    Player players[2];
    Piece winner;
    uint8_t validMoveCount;
    Move validMoves[4 * 8];
};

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
    gameState.validMoveCount = 0;

    gameState.players[0].id = Piece::P0;
    gameState.players[0].level = AI_Level::Human;
    gameState.players[1].id = Piece::P1;
    gameState.players[1].level = AI_Level::L1; // hardcoded for P1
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
    return gameState.players[player == Piece::P0 ? 0 : 1].level !=
           AI_Level::Human;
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
        gb.display.print(gameState.validMoveCount);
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
    if (gameState.validMoveCount == 0) {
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

// AI Level 1: uniform random selection among all valid moves.
Move aiSelectMove(const GameState &gs) {
    return gs.validMoves[rand() % gs.validMoveCount];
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
    if (newState.winner == Piece::None && newState.validMoveCount == 0) {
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
    gs.validMoveCount = 0;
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
                        if (canMoveTo(gs, dstX, dstY, piece.player))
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
                                    !canMoveTo(gs, dstX, dstY, piece.player)) {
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
                            Move &m = gs.validMoves[gs.validMoveCount++];
                            m.srcX = i;
                            m.srcY = j;
                            relPos(i, j, static_cast<Direction>(k),
                                   piece.distance, m.dstX, m.dstY);
                        }
                    }
                }
            }
        }
    }
}
