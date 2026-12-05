#include <Gamebuino.h>

const uint8_t BOARD_SIZE = 6;
const uint8_t BOARD_X = 18;
const uint8_t BOARD_Y = 0;
const uint8_t CELL_SIZE = 8;

enum class Player : uint8_t {
    None = 0,
    P0 = 1,
    P1 = 2
};

enum class Direction : uint8_t {
    North = 1 << 0,
    NorthEast = 1 << 1,
    East = 1 << 2,
    SouthEast = 1 << 3,
    South = 1 << 4,
    SouthWest = 1 << 5,
    West = 1 << 6,
    NorthWest = 1 << 7
};

struct Cell {
    Player player;
    uint8_t distance; // exact move distance
    uint8_t dir;      // direction bitmask, distance-aware
    Cell() : player(Player::None), distance(0), dir(0) {};
};

Gamebuino gb;

Cell board[BOARD_SIZE][BOARD_SIZE];

uint8_t pSelX = 0;
uint8_t pSelY = 0;
uint8_t dirSel = 0;

void setup() {
    gb.begin();
    board[0][4].player = board[1][4].player = board[2][4].player =
        board[3][4].player = Player::P0;
    board[2][0].player = board[3][0].player = board[5][1].player =
        board[4][4].player = Player::P1;
    updateValidMoves();
}

void loop() {
    // Main loop.
    if (gb.update()) {
        handlePieceSelection();
        drawBoard();
    }
}

void drawBoard() {
    gb.display.setColor(BLACK);

    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        gb.display.drawFastVLine(BOARD_X - 1, BOARD_Y + 1 + i * CELL_SIZE,
                                 CELL_SIZE - 2);
        gb.display.drawFastVLine(BOARD_X + BOARD_SIZE * CELL_SIZE + 1,
                                 BOARD_Y + 1 + i * CELL_SIZE, CELL_SIZE - 2);
    }

    drawBottle(Player::P0);
    drawBottle(Player::P1);

    // pieces
    gb.display.setColor(BLACK);

    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        for (uint8_t j = 0; j < BOARD_SIZE; ++j) {
            const Cell &piece = board[i][j];
            uint8_t x = BOARD_X + 1 + i * 8;
            uint8_t y = BOARD_Y + 1 + j * 8;
            if (piece.player != Player::None) {
                gb.display.drawFastHLine(x + 1, y, 4);
                gb.display.drawFastHLine(x + 1, y + 5, 4);
                gb.display.drawFastVLine(x, y + 1, 4);
                gb.display.drawFastVLine(x + 5, y + 1, 4);
            }
            if (piece.player == Player::P1) {
                gb.display.fillRect(x + 1, y + 1, 4, 4);
            }
        }
    }
    drawPieceSelection(Player::P0);
}

void drawBottle(Player player) {
    uint8_t color = BLACK;
    uint8_t x = BOARD_X;
    uint8_t y = BOARD_Y + CELL_SIZE * (BOARD_SIZE - 1);
    if (player == Player::P1) {
        color = WHITE;
        x = BOARD_X + CELL_SIZE * (BOARD_SIZE - 1);
        y = BOARD_Y;
    }
    gb.display.setColor(color);
    gb.display.fillRect(x, y, CELL_SIZE, CELL_SIZE);
    gb.display.setColor(BLACK - color);
    gb.display.fillRect(x + 3, y + 1, 2, CELL_SIZE - 2);
    gb.display.fillRect(x + 1, y + 3, CELL_SIZE - 2, 2);
}

void drawPieceSelection(Player player) {
    const Cell &piece = board[pSelX][pSelY];
    bool ownPiece = piece.player == player;

    gb.display.setColor(ownPiece ? GRAY : BLACK);
    uint8_t x = BOARD_X + pSelX * CELL_SIZE;
    uint8_t y = BOARD_Y + pSelY * CELL_SIZE;
    gb.display.drawPixel(x, y);
    gb.display.drawPixel(x + CELL_SIZE - 1, y);
    gb.display.drawPixel(x + CELL_SIZE - 1, y + CELL_SIZE - 1);
    gb.display.drawPixel(x, y + CELL_SIZE - 1);
    gb.display.setColor(BLACK);

    if (ownPiece) {
        // draw valid moves
        uint8_t dstX, dstY;
        for (uint8_t k = 0; k < 8; ++k) {
            uint8_t dir = 1 << k;
            if ((piece.dir & dir) &&
                relPos(pSelX, pSelY, static_cast<Direction>(dir),
                       piece.distance, dstX, dstY)) {
                x = BOARD_X + dstX * CELL_SIZE;
                y = BOARD_Y + dstY * CELL_SIZE;
                gb.display.fillRect(x + 3, y + 3, 2, 2);
                if (dirSel == k) {
                    gb.display.drawPixel(x + 2, y + 2);
                    gb.display.drawPixel(x + CELL_SIZE - 3, y + 2);
                    gb.display.drawPixel(x + CELL_SIZE - 3, y + CELL_SIZE - 3);
                    gb.display.drawPixel(x + 2, y + CELL_SIZE - 3);
                }
            }
        }
    }
}

void handlePieceSelection() {
    // Handle buttons when user is using the arrow cursor to navigate.
    if (gb.buttons.pressed(BTN_RIGHT)) {
        if (pSelX < BOARD_SIZE - 1)
            ++pSelX;
    } else if (gb.buttons.pressed(BTN_LEFT)) {
        if (pSelX > 0)
            --pSelX;
    } else if (gb.buttons.pressed(BTN_DOWN)) {
        if (pSelY < BOARD_SIZE - 1)
            ++pSelY;
    } else if (gb.buttons.pressed(BTN_UP)) {
        if (pSelY > 0)
            --pSelY;
    } else if (gb.buttons.pressed(BTN_A)) {
    } else if (gb.buttons.pressed(BTN_B)) {
    }
}

bool relPos(uint8_t srcX, uint8_t srcY, Direction dir, uint8_t distance,
            uint8_t &dstX, uint8_t &dstY) {
    dstX = srcX;
    dstY = srcY;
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
    return dstX >= 0 && dstX < BOARD_SIZE && dstY >= 0 && dstY < BOARD_SIZE;
}

void updateValidMoves() {
    uint8_t dstX, dstY;
    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        for (uint8_t j = 0; j < BOARD_SIZE; ++j) {
            Cell &piece = board[i][j];
            piece.distance = 0;
            if (piece.player == Player::None) {
                piece.dir = 0;
            } else {
                // check neighbours
                for (uint8_t k = 0; k < 8; ++k) {
                    uint8_t dir = 1 << k;
                    if (relPos(i, j, static_cast<Direction>(dir), 1, dstX,
                               dstY)) {
                        if (board[dstX][dstY].player == Player::None)
                            piece.dir |= dir;
                        else
                            ++piece.distance;
                    }
                }
                // check valid directions after distance is known
                for (uint8_t k = 0; k < 8; ++k) {
                    uint8_t dir = 1 << k;
                    if (piece.dir & dir) {
                        for (uint8_t n = 2; n <= piece.distance; ++n) {
                            if (relPos(i, j, static_cast<Direction>(dir), n,
                                       dstX, dstY)) {
                                if (board[dstX][dstY].player != Player::None) {
                                    piece.dir &= ~dir; // invalid direction
                                    break;
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}
