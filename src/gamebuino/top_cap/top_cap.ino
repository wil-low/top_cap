#include "core.h"
#include <Gamebuino.h>

const uint8_t BOARD_X = 18;
const uint8_t BOARD_Y = 0;
const uint8_t CELL_SIZE = 8;

enum class Phase : uint8_t {
    HumanTurn,
    AiTurn,
    GameOver
};

const uint8_t AI_DELAY_FRAMES = 30;

// The game runs at 20 FPS (50 ms per frame); the game-over overlay blinks
// on a 1 s cadence so the final board position stays visible too.
const uint16_t OVERLAY_PERIOD_FRAMES = 20; // 20 frames on + 20 frames off

// 'bottle0', 8x8px
const byte spr_bottle0[] PROGMEM = {8,    8,    0x42, 0xbd, 0x42,
                                    0x42, 0x42, 0x42, 0xbd, 0x42};
// 'bottle1', 8x8px
const byte spr_bottle1[] PROGMEM = {8,    8,    0x7e, 0xbd, 0xc3,
                                    0xc3, 0xc3, 0xc3, 0xbd, 0x7e};

Gamebuino gb;
GameState gameState;

uint8_t pSelX = 0;
uint8_t pSelY = 0;
uint8_t dirSel = 0;

uint8_t startPosition = 1;
Phase phase = Phase::HumanTurn;
uint8_t aiDelay = 0;
uint16_t gameOverFrames = 0; // frames since game over (overlay blink)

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
    gameOverFrames = 0;

    players[0].id = Piece::P0;
    players[0].level = AI_Level::Human;
    players[1].id = Piece::P1;
    players[1].level = AI_Level::L1; // hardcoded for P1
    aiDelay = 0;
    phase = isAi(gameState.curPlayer) ? Phase::AiTurn : Phase::HumanTurn;
    if (phase == Phase::AiTurn)
        aiDelay = AI_DELAY_FRAMES;

    initBoard(gameState, posIndex);
    updateValidMoves(gameState);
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
        // blink the overlay: 1 s shown, 1 s hidden, revealing the board
        if (((gameOverFrames - 1) / OVERLAY_PERIOD_FRAMES) % 2 != 0)
            return;
        // blank the text rows and report who won and why
        uint8_t ty = (LCDHEIGHT - 2 * gb.display.fontHeight) / 2 - 1;
        gb.display.setColor(WHITE);
        gb.display.fillRect(BOARD_X, ty, BOARD_SIZE * CELL_SIZE,
                            2 * gb.display.fontHeight + 2);
        gb.display.setColor(BLACK);
        uint8_t num = (gameState.winner == Piece::Bottle0 ||
                       gameState.winner == Piece::P0)
                          ? 0
                          : 1;
        const char *reason = (gameState.winner == Piece::Bottle0 ||
                              gameState.winner == Piece::Bottle1)
                                 ? "BASE TAKEN"
                                 : "RIVAL STUCK";
        uint8_t cx = BOARD_X + BOARD_SIZE * CELL_SIZE / 2;
        gb.display.cursorY = ty;
        gb.display.cursorX = cx - 3 * gb.display.fontWidth; // "P<n> WIN:"
        gb.display.print("P");
        gb.display.print(static_cast<uint8_t>(num));
        gb.display.print(" WIN:");
        gb.display.cursorY += gb.display.fontHeight;
        gb.display.cursorX = cx - (strlen(reason) * gb.display.fontWidth) / 2;
        gb.display.print(reason);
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
    ++gameOverFrames;
    if (gb.buttons.pressed(BTN_C)) {
        // start new game
        initGame(startPosition);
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