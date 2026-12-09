#include "core.h"
#include <EEPROM.h>
#include <Gamebuino.h>

const uint8_t BOARD_X = 18;
const uint8_t BOARD_Y = 0;
const uint8_t CELL_SIZE = 8;

enum class Phase : uint8_t {
    Setup, // pre-game: choose levels and start layout
    HumanTurn,
    AiTurn,
    GameOver,
    Help // help pages; BTN_A returns to the start or pause menu
};

// Which menu BTN_A on the help screen returns to.
enum class HelpSource : uint8_t {
    StartMenu,
    PauseMenu
};

const uint8_t AI_DELAY_FRAMES = 20;

// The game runs at 20 FPS (50 ms per frame); the winner's P0/P1 text blinks
// on a 1 s cadence at game over (baseline; scaled by the SPEED setup row).
const uint16_t OVERLAY_PERIOD_FRAMES = 20; // 20 frames on + 20 frames off

// AI-vs-AI games restart automatically after the winner text has blinked this
// many times (one blink = 1 s shown + 1 s hidden), keeping the setup.
const uint8_t AI_RESTART_BLINKS = 3;

// AI moves are animated by replaying the equivalent button presses, one
// every AI_KEY_INTERVAL_FRAMES frames: the cursor walks to the piece, B
// cycles the direction, A confirms.
const uint8_t AI_KEY_INTERVAL_FRAMES = 6;

// Piece slide animation: a confirmed move slides src→dst before it is
// committed (0.5 s at 20 FPS).
const uint8_t SLIDE_FRAMES = 10;

// 'bottle0', 8x8px
const byte spr_bottle0[] PROGMEM = {8,    8,    0x40, 0xa0, 0x40,
                                    0x40, 0x40, 0x42, 0xbd, 0x42};
// 'bottle1', 8x8px
const byte spr_bottle1[] PROGMEM = {8,    8,    0x7e, 0xbd, 0x43,
                                    0x03, 0x03, 0x03, 0x05, 0x02};

const byte title[] PROGMEM = {
    64,   36,   0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x0f, 0xe0, 0x00,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x1f, 0xf0, 0x00, 0x00, 0x00, 0x00, 0xff,
    0xf0, 0x3f, 0xf8, 0x1f, 0xf0, 0x00, 0x01, 0xff, 0xf8, 0x3c, 0x7c, 0x1f,
    0xfc, 0x00, 0x01, 0xff, 0xf8, 0x70, 0x1c, 0x1f, 0xfe, 0x00, 0x01, 0x8f,
    0x18, 0xf0, 0x1e, 0x1f, 0xff, 0x00, 0x00, 0x0f, 0x00, 0xe0, 0x0e, 0x1e,
    0x0f, 0x80, 0x00, 0x0f, 0x00, 0xe0, 0x0e, 0x1e, 0x07, 0x80, 0x00, 0x0f,
    0x00, 0xe0, 0x0e, 0x1e, 0x03, 0xc0, 0x00, 0x0f, 0x00, 0x70, 0x1c, 0x1e,
    0x03, 0xc0, 0x00, 0x0f, 0x00, 0x78, 0x3c, 0x1e, 0x03, 0xc0, 0x00, 0x0f,
    0x00, 0x3c, 0x78, 0x1e, 0x03, 0xc0, 0x00, 0x0f, 0x00, 0x3f, 0xf8, 0x1e,
    0x03, 0xc0, 0x00, 0x0f, 0x00, 0x1f, 0xf0, 0x1e, 0x07, 0x80, 0x00, 0x0f,
    0x00, 0x07, 0xc0, 0x1e, 0x0f, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x1f,
    0xff, 0x00, 0x00, 0x00, 0x00, 0x07, 0xc0, 0x1f, 0xfe, 0x00, 0x00, 0x3f,
    0xc0, 0x3f, 0xf0, 0x1f, 0xfc, 0x00, 0x00, 0x7f, 0xe0, 0x7f, 0xf8, 0x1f,
    0xf0, 0x00, 0x00, 0xff, 0xf0, 0xfc, 0x7c, 0x1e, 0x00, 0x00, 0x01, 0xe0,
    0x78, 0xe0, 0x1c, 0x1e, 0x00, 0x00, 0x01, 0xc0, 0x38, 0x00, 0x1e, 0x1e,
    0x00, 0x00, 0x01, 0xc0, 0x00, 0x00, 0x0e, 0x1e, 0x00, 0x00, 0x01, 0xc0,
    0x00, 0x03, 0xfe, 0x1e, 0x00, 0x00, 0x01, 0xc0, 0x00, 0x1f, 0xfe, 0x1e,
    0x00, 0x00, 0x01, 0xc0, 0x00, 0x3f, 0xfe, 0x1e, 0x00, 0x00, 0x01, 0xc0,
    0x38, 0x7c, 0x0e, 0x1e, 0x00, 0x00, 0x01, 0xe0, 0x78, 0xf0, 0x0e, 0x1e,
    0x00, 0x00, 0x00, 0xff, 0xf0, 0xe0, 0x1e, 0x1e, 0x00, 0x00, 0x00, 0x7f,
    0xe0, 0xe0, 0x3f, 0x1e, 0x00, 0x00, 0x00, 0x3f, 0xc0, 0xff, 0xff, 0x9e,
    0x00, 0x00, 0x00, 0x00, 0x00, 0x7f, 0xf7, 0x80, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x1f, 0xc3, 0x80, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00,
    0x00, 0x00};

const char optPlay[] PROGMEM = "Play";
const char optSettings[] PROGMEM = "Settings";
const char optStats[] PROGMEM = "Statistics";
const char optHelp[] PROGMEM = "Help";
const char optResume[] PROGMEM = "Resume";
const char optExit[] PROGMEM = "Exit";

const char *const startMenu[] PROGMEM = {optPlay, optSettings, optStats,
                                         optHelp};
const char *const pauseMenu[] PROGMEM = {optResume, optStats, optHelp, optExit};

// Help page: a title (< 12 chars) and text (< 80 chars, \n = newline).
// The texts live in PROGMEM (a 2-D array whose row addresses are
// compile-time constants, usable in the initializer table; PSTR/F are not).
struct HelpPage {
    const char *title; // PROGMEM string
    const char *text;  // PROGMEM string
};

const char helpTitles[][12] PROGMEM = {"TOP CAP", "GOAL",    "MOVES",
                                       "BLOCKS",  "STUCK",   "CONTROLS",
                                       "AI BOTS", "LAYOUTS", "SPEED"};

// clang-format off

// formatting is intentional, don't change
const char helpText0[] PROGMEM =
    /*********||*********/
    "  Board game for 2\n"
    "   players, 15 min\n\n"
    " By Enrico Gandolfo,\n"
    "        2024";

const char helpText1[] PROGMEM =
    /*********||*********/
    "   Move one of your\n"
    " caps to the rival's"
    "    bottle corner\n"
    "       to win.";
    
const char helpText2[] PROGMEM =
    /*********||*********/
    "  Move one of your\n"
    " caps. The distance"
    "    equals the caps\n"
    "      around it,\n"
    "     both colors.";

const char helpText3[] PROGMEM =
    /*********||*********/
    "  You can't land on\n"
    "  or pass over any\n"
    "  cap, nor your own\n"
    "    bottle corner.";

const char helpText4[] PROGMEM =
    /*********||*********/
    " If none of your caps"
    "   can move on your\n"
    "    turn, you lose.";

const char helpText5[] PROGMEM =
    /*********||*********/
    " Arrows: move cursor\n"
    " B: change direction\n"
    " A: confirm move\n"
    " C: pause menu";

const char helpText6[] PROGMEM =
    /*********||*********/
    "  AI opponent levels\n"
    "        L1-L4.\n"
    "    Higher levels\n"
    "    search deeper\n"
    "   and play better.";

const char helpText7[] PROGMEM =
    /*********||*********/
    "   Choose a start\n"
    "   layout (00-15).\n"
    "    They are all\n"
    "    balanced and\n"
    "  mirror-symmetric.";

const char helpText8[] PROGMEM =
    /*********||*********/
    "   Game speed 1-4:\n"
    "    slower at 1,\n"
    "    faster at 4.\n"
    " AIs play faster too.";

// clang-format on

const HelpPage helpPages[] = {
    {helpTitles[0], helpText0}, {helpTitles[1], helpText1},
    {helpTitles[2], helpText2}, {helpTitles[3], helpText3},
    {helpTitles[4], helpText4}, {helpTitles[5], helpText5},
    {helpTitles[6], helpText6}, {helpTitles[7], helpText7},
    {helpTitles[8], helpText8}};
#define NUM_HELP_PAGES (sizeof(helpPages) / sizeof(helpPages[0]))

Gamebuino gb;
GameState gameState;

uint8_t pSelX = 0;
uint8_t pSelY = 0;
uint8_t dirSel = 0;

uint8_t startPosition = 0;
Phase phase = Phase::Setup;

// Help screen state: current page and the menu BTN_A returns to.
uint8_t helpPage = 0;
HelpSource helpSource = HelpSource::StartMenu;
uint8_t aiDelay = 0;
uint16_t gameOverFrames = 0; // frames since game over (winner-text blink)

// Setup screen: row cursor (0 = P0, 1 = P1, 2 = POSITION, 3 = SPEED) and
// the selected choice per row. Defaults: P0 human, P1 L4, layout 0,
// speed 3 (baseline timings). P1 can only be an AI level; P0 may be
// Human. All choices are 1-char, packed in a string (no per-choice
// pointer).
#define NUM_CHOICES(a) (sizeof(a) - 1)
const char p0Choices[] PROGMEM = "H1234";
const char p1Choices[] PROGMEM = "1234";
const char speedChoices[] PROGMEM = "1234";
uint8_t setupRow = 0;
uint8_t p0Sel = 0;
uint8_t p1Sel = 3;
uint8_t posSel = 0;
uint8_t speedSel = 0;

// Animation delays, scaled by the SPEED setup row (1 = slowest, 4 =
// fastest): SPEED_MULT entries are the delay multiplier x4, so 8 = 2x,
// 6 = 1.5x, 4 = baseline (the AI_*_FRAMES / SLIDE_FRAMES /
// OVERLAY_PERIOD_FRAMES constants), 2 = half. applySpeed() refreshes the
// frame counts below.
const uint8_t SPEED_MULT[4] = {8, 6, 4, 2};
uint8_t aiDelayMax;          // pause before the AI starts a turn
uint8_t aiKeyInterval;       // frames between AI animation key presses
uint8_t slideFrames;         // frames of the piece slide animation
uint8_t overlayPeriodFrames; // game-over winner-text blink half-period

// Settings persisted in EEPROM: one byte per setup row, written when
// leaving the settings screen (handleSetup, BTN_A) and read at boot.
// The Gamebuino library does not use EEPROM, so the whole space is free.
#define EEPROM_ADDR_P0SEL 0
#define EEPROM_ADDR_P1SEL 1
#define EEPROM_ADDR_POSSEL 2
#define EEPROM_ADDR_SPEEDSEL 3

// Read the setup selections from EEPROM, falling back to the defaults
// (and clamping to valid ranges) for unwritten or out-of-range bytes.
void loadSettings() {
    uint8_t v;
    v = EEPROM.read(EEPROM_ADDR_P0SEL);
    p0Sel = (v < NUM_CHOICES(p0Choices)) ? v : 0;
    v = EEPROM.read(EEPROM_ADDR_P1SEL);
    p1Sel = (v < NUM_CHOICES(p1Choices)) ? v : 3;
    v = EEPROM.read(EEPROM_ADDR_POSSEL);
    posSel = (v < startPosCount) ? v : 0;
    v = EEPROM.read(EEPROM_ADDR_SPEEDSEL);
    speedSel = (v < NUM_CHOICES(speedChoices)) ? v : 0;
}

// Persist the setup selections; update() writes only on change, sparing
// the EEPROM from needless cycles.
void saveSettings() {
    EEPROM.update(EEPROM_ADDR_P0SEL, p0Sel);
    EEPROM.update(EEPROM_ADDR_P1SEL, p1Sel);
    EEPROM.update(EEPROM_ADDR_POSSEL, posSel);
    EEPROM.update(EEPROM_ADDR_SPEEDSEL, speedSel);
}

void applySpeed() {
    const uint8_t m = SPEED_MULT[speedSel];
    aiDelayMax = (uint8_t)((AI_DELAY_FRAMES * m) / 8);
    aiKeyInterval = (uint8_t)((AI_KEY_INTERVAL_FRAMES * m) / 8);
    slideFrames = (uint8_t)((SLIDE_FRAMES * m) / 8);
    overlayPeriodFrames = (uint8_t)((OVERLAY_PERIOD_FRAMES * m) / 8);
}

// AI move animation: walk the cursor to the piece, then press B until the
// direction is selected, then confirm with A.
bool aiAnimActive = false;
uint8_t aiAnimKeys[2 * (BOARD_SIZE - 1)]; // cursor walk: right/left + down/up
uint8_t aiAnimCount = 0;
uint8_t aiAnimIdx = 0;
uint8_t aiAnimDir = 0; // direction index to select with B
uint8_t aiAnimBPresses = 0;
uint8_t aiAnimTimer = 0;

// Slide state: gameState stays untouched while the piece slides; slideState
// (the state after the move) is committed when the animation ends.
bool slideActive = false;
Move slideMove;
GameState slideState;
uint8_t slideFrame = 0;

void setup() {
    gb.begin();
    loadSettings();
    applySpeed();
    showTitle();
    srand(gb.frameCount);
}

void loop() {
    // Main loop.
    if (gb.update()) {
        // BTN_C on the board opens the pause menu
        if (gb.buttons.pressed(BTN_C) && phase != Phase::Setup &&
            phase != Phase::Help) {
            handlePause();
        }
        if (slideActive) {
            // a confirmed move slides into place before it is committed
            if (++slideFrame >= slideFrames) {
                slideActive = false;
                gameState = slideState;
                // the cursor lands on the moved piece's destination cell
                pSelX = slideMove.dstX;
                pSelY = slideMove.dstY;
                adjustDirSel();
                advanceTurn();
            }
        } else {
            switch (phase) {
            case Phase::Setup:
                handleSetup();
                break;
            case Phase::HumanTurn:
                handleHumanTurn();
                break;
            case Phase::AiTurn:
                handleAiTurn();
                break;
            case Phase::GameOver:
                handleGameOver();
                break;
            case Phase::Help:
                handleHelp();
                break;
            }
        }
        if (phase == Phase::Setup)
            drawSetup();
        else if (phase == Phase::Help)
            drawHelp();
        else
            drawBoard();
    }
}

void initGame(uint8_t posIndex) {
    pSelX = 0;
    pSelY = 0;
    dirSel = 0;
    setCurPlayer(gameState, Piece::P0);
    gameState.winner = Piece::None;
    validMoveCount = 0;
    gameOverFrames = 0;
    slideActive = false;

    // levels come from the setup screen (handleSetup)
    players[0].id = Piece::P0;
    players[1].id = Piece::P1;
    aiDelay = 0;
    phase = isAi(curPlayer(gameState)) ? Phase::AiTurn : Phase::HumanTurn;
    if (phase == Phase::AiTurn)
        aiDelay = aiDelayMax;

    initBoard(gameState, posIndex);
    updateValidMoves(gameState);
}

// Move to the next phase based on the current game state.
void advanceTurn() {
    if (gameState.winner != Piece::None) {
        // count the win for the winner: Bottle0/Bottle1 mean the mover
        // (still curPlayer here) captured the base
        bool p1Won =
            gameState.winner == Piece::P1 || gameState.winner == Piece::Bottle1;
        players[p1Won ? 1 : 0].games_won++;
        players[0].games_total++;
        players[1].games_total++;
        phase = Phase::GameOver;
    } else if (isAi(curPlayer(gameState))) {
        phase = Phase::AiTurn;
        aiDelay = aiDelayMax;
    } else {
        phase = Phase::HumanTurn;
    }
}

// Draw a single piece at pixel position (x, y).
void drawPiece(Piece player, uint8_t x, uint8_t y) {
    switch (player) {
    case Piece::P0:
    case Piece::P1:
        gb.display.drawFastHLine(x + 2, y + 1, 4);
        gb.display.drawFastHLine(x + 2, y + 6, 4);
        gb.display.drawFastVLine(x + 1, y + 2, 4);
        gb.display.drawFastVLine(x + 6, y + 2, 4);
        if (player == Piece::P1)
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

void drawBoard() {
    gb.display.setColor(BLACK);

    gb.display.cursorX = 4;
    gb.display.cursorY = 2;
    drawPositionNumber();

    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        gb.display.drawFastVLine(BOARD_X - 2, BOARD_Y + 1 + i * CELL_SIZE,
                                 CELL_SIZE - 2);
        gb.display.drawFastVLine(BOARD_X + BOARD_SIZE * CELL_SIZE + 1,
                                 BOARD_Y + 1 + i * CELL_SIZE, CELL_SIZE - 2);
    }

    // pieces
    // At game over, tint pieces grey: the last-moved piece after a bottle
    // capture, or the stuck rival after a win by stalemate.
    bool grayLastMove = gameState.winner == Piece::Bottle0 ||
                        gameState.winner == Piece::Bottle1;
    uint8_t grayPlayer = Piece::None;
    if (grayLastMove) {
        grayPlayer = gameState.board[slideMove.dstX][slideMove.dstY].player;
    } else if (gameState.winner == Piece::P0 || gameState.winner == Piece::P1) {
        grayPlayer = (gameState.winner == Piece::P0) ? Piece::P1 : Piece::P0;
    }
    gb.display.setColor(BLACK);

    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        for (uint8_t j = 0; j < BOARD_SIZE; ++j) {
            if (slideActive && i == slideMove.srcX && j == slideMove.srcY)
                continue; // the sliding piece is drawn at its position
            Piece player = gameState.board[i][j].player;
            bool grey =
                player != Piece::None &&
                (grayLastMove ? (i == slideMove.dstX && j == slideMove.dstY)
                              : (player == grayPlayer));
            gb.display.setColor(grey ? GRAY : BLACK);
            drawPiece(player, BOARD_X + i * CELL_SIZE, BOARD_Y + j * CELL_SIZE);
        }
    }

    if (slideActive) {
        // slide src→dst with ease-in/out, fixed-point (Q8): smoothstep
        // t²(3−2t); intermediates stay within 16 bits since t < 256
        uint16_t t = (uint16_t)(slideFrame + 1) * 256 / slideFrames;
        if (t > 255)
            t = 255;
        uint16_t e = (uint16_t)(((t * t) >> 8) * (768 - 2 * t) >> 8);
        int dx = (int)slideMove.dstX - (int)slideMove.srcX;
        int dy = (int)slideMove.dstY - (int)slideMove.srcY;
        int xoff = (dx * CELL_SIZE * (int)e + 128) >> 8;
        int yoff = (dy * CELL_SIZE * (int)e + 128) >> 8;
        uint8_t x = (uint8_t)(BOARD_X + slideMove.srcX * CELL_SIZE + xoff);
        uint8_t y = (uint8_t)(BOARD_Y + slideMove.srcY * CELL_SIZE + yoff);
        gb.display.setColor(BLACK); // the piece loop may have left GRAY set
        drawPiece(gameState.board[slideMove.srcX][slideMove.srcY].player, x, y);
    }
    drawPieceSelection(curPlayer(gameState));
}

// 3x2 level badge rows (bit 0..2 = left..right pixel), indexed [row][level]
// with level 0 = Human (X.X over both rows). AI badges have a black pixel
// count equal to the level number (L1 = 1 pixel ... L4 = 4 pixels).
static const uint8_t LEVEL_BADGE[2][5] PROGMEM = {{5, 0, 0, 2, 2},
                                                  {5, 2, 5, 5, 7}};

// Draw a 3x2 level badge at (x, y).
void drawLevelBadge(uint8_t x, uint8_t y, AI_Level level) {
    const uint8_t col = static_cast<uint8_t>(level);
    for (uint8_t row = 0; row < 2; ++row)
        for (uint8_t bit = 0; bit < 3; ++bit)
            if (pgm_read_byte(&LEVEL_BADGE[row][col]) & (1 << bit))
                gb.display.drawPixel(x + bit, y + row);
}

void drawGamesWon(uint8_t x, uint16_t value) {
    if (value > 999)
        value = 999; // 3 digits max
    if (value < 10)
        x += 4;
    else if (value < 100)
        x += 2;
    gb.display.cursorX = x;
    gb.display.cursorY = (LCDHEIGHT - 5) / 2;
    gb.display.print(value);
}

void drawPieceSelection(Piece player) {
    // whose turn is; at game over, blink the winner's text on a 1 s cadence
    bool blinkWinnerOff = gameState.winner != Piece::None &&
                          ((gameOverFrames - 1) / overlayPeriodFrames) % 2 != 0;
    uint8_t winner =
        (gameState.winner == Piece::Bottle1 || gameState.winner == Piece::P1)
            ? 1
            : 0;

    gb.display.setColor(BLACK);
    if (!blinkWinnerOff || winner != 0) {
        gb.display.cursorX = 4;
        gb.display.cursorY = 38;
        gb.display.print(F("P0"));
    }
    if (!blinkWinnerOff || winner != 1) {
        gb.display.cursorX = 73;
        gb.display.cursorY = 5;
        gb.display.print(F("P1"));
    }
    // win counts, vertically centered and aligned with the P0/P1 texts
    drawGamesWon(2, players[0].games_won);
    drawGamesWon(71, players[1].games_won);

    if (player == Piece::P0)
        gb.display.drawFastHLine(4, 45, 7);
    else
        gb.display.drawFastHLine(73, 12, 7);

    // level badges in the screen corners: P0's above the bottom-left text,
    // P1's below the top-right text
    drawLevelBadge(6, 34, players[0].level);
    drawLevelBadge(75, 1, players[1].level);
    if (gameState.winner != Piece::None)
        return;

    // no selection markers while the piece is moving
    if (slideActive)
        return;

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
                relPos(pSelX, pSelY, static_cast<Direction>(k), piece.distance,
                       dstX, dstY)) {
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
    // gb.display.cursorX = 3;
    // gb.display.cursorY = 0;
    // gb.display.print(validMoveCount);
}

// Start the slide animation for a confirmed move; slideState is committed
// when the animation ends.
void startSlide(const Move &m, const GameState &newState) {
    slideMove = m;
    slideState = newState;
    slideFrame = 0;
    slideActive = true;
}

// Handle one button press, shared by human input and the AI move animation.
void pressButton(uint8_t btn) {
    switch (btn) {
    case BTN_RIGHT:
        if (pSelX < BOARD_SIZE - 1) {
            ++pSelX;
            adjustDirSel();
        }
        break;
    case BTN_LEFT:
        if (pSelX > 0) {
            --pSelX;
            adjustDirSel();
        }
        break;
    case BTN_DOWN:
        if (pSelY < BOARD_SIZE - 1) {
            ++pSelY;
            adjustDirSel();
        }
        break;
    case BTN_UP:
        if (pSelY > 0) {
            --pSelY;
            adjustDirSel();
        }
        break;
    case BTN_B:
        // select direction
        dirSel = (dirSel + 1) % 8;
        adjustDirSel();
        break;
    case BTN_A: {
        GameState newState;
        Move m;
        if (movePiece(gameState, pSelX, pSelY, dirSel, newState, &m))
            startSlide(m, newState);
        break;
    }
    }
}

void handleHumanTurn() {
    // Handle buttons when user is using the arrow cursor to navigate.
    if (gb.buttons.pressed(BTN_RIGHT)) {
        pressButton(BTN_RIGHT);
    } else if (gb.buttons.pressed(BTN_LEFT)) {
        pressButton(BTN_LEFT);
    } else if (gb.buttons.pressed(BTN_DOWN)) {
        pressButton(BTN_DOWN);
    } else if (gb.buttons.pressed(BTN_UP)) {
        pressButton(BTN_UP);
    } else if (gb.buttons.pressed(BTN_B)) {
        pressButton(BTN_B);
    } else if (gb.buttons.pressed(BTN_A)) {
        pressButton(BTN_A);
    }
}

// Direction index of the move: the one whose destination is the move's
// destination cell.
uint8_t moveDir(const GameState &gs, const Move &m) {
    const Cell &piece = gs.board[m.srcX][m.srcY];
    for (uint8_t k = 0; k < 8; ++k) {
        uint8_t x, y;
        if ((piece.dir & (1 << k)) &&
            relPos(m.srcX, m.srcY, static_cast<Direction>(k), piece.distance, x,
                   y) &&
            x == m.dstX && y == m.dstY)
            return k;
    }
    return 0;
}

// Prepare the AI move animation: the cursor-walk keys to the source piece
// and the direction index to select with B.
void startAiMoveAnim(const Move &m) {
    aiAnimCount = 0;
    uint8_t steps = m.srcX > pSelX ? m.srcX - pSelX : pSelX - m.srcX;
    for (uint8_t i = 0; i < steps; ++i)
        aiAnimKeys[aiAnimCount++] = (m.srcX > pSelX) ? BTN_RIGHT : BTN_LEFT;
    steps = m.srcY > pSelY ? m.srcY - pSelY : pSelY - m.srcY;
    for (uint8_t i = 0; i < steps; ++i)
        aiAnimKeys[aiAnimCount++] = (m.srcY > pSelY) ? BTN_DOWN : BTN_UP;
    aiAnimDir = moveDir(gameState, m);
    aiAnimIdx = 0;
    aiAnimBPresses = 0;
    aiAnimTimer = aiKeyInterval;
    aiAnimActive = true;
}

void handleAiTurn() {
    // Replay the move as human input, one button press every
    // AI_KEY_INTERVAL_FRAMES: walk the cursor, cycle the direction with B,
    // confirm with A.
    if (aiAnimActive) {
        if (--aiAnimTimer > 0)
            return;
        aiAnimTimer = aiKeyInterval;
        if (aiAnimIdx < aiAnimCount) {
            pressButton(aiAnimKeys[aiAnimIdx++]); // cursor walk
            return;
        }
        if (dirSel != aiAnimDir) {
            // keep cycling until the move's direction is selected; at most
            // 8 presses cycle through all legal directions
            pressButton(BTN_B);
            if (++aiAnimBPresses > 8)
                aiAnimActive = false; // safety: should not happen
            return;
        }
        pressButton(BTN_A);
        aiAnimActive = false;
        return;
    }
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
    startAiMoveAnim(m);
}

void handleGameOver() {
    // A restarts a new game with the current setup
    if (gb.buttons.pressed(BTN_A)) {
        initGame(startPosition);
        return;
    }
    ++gameOverFrames;
    // when P0 is an AI, restart with the same setup after the blinks
    if (players[0].level != AI_Level::Human &&
        gameOverFrames >= AI_RESTART_BLINKS * 2 * overlayPeriodFrames) {
        initGame(startPosition);
    }
}

// Leave the board and return to the setup screen, cancelling any running
// move animations.
void enterSetup() {
    phase = Phase::Setup;
    slideActive = false;
    aiAnimActive = false;
}

// Start a new game with the current setup selections (settings screen
// BTN_A, or the title menu's Play).
void startGame() {
    players[0].level =
        p0Sel == 0 ? AI_Level::Human : static_cast<AI_Level>(p0Sel);
    players[1].level = static_cast<AI_Level>(p1Sel + 1);
    startPosition = posSel;
    saveSettings();
    applySpeed();
    // a new match resets the win counts
    players[0].games_won = 0;
    players[1].games_won = 0;
    players[0].games_total = 0;
    players[1].games_total = 0;
    initGame(startPosition);
}

void handleSetup() {
    if (gb.buttons.pressed(BTN_UP)) {
        setupRow = (setupRow + 3) % 4;
    } else if (gb.buttons.pressed(BTN_DOWN)) {
        setupRow = (setupRow + 1) % 4;
    } else if (gb.buttons.pressed(BTN_LEFT)) {
        adjustSetupSel(-1);
    } else if (gb.buttons.pressed(BTN_RIGHT)) {
        adjustSetupSel(1);
    } else if (gb.buttons.pressed(BTN_A)) {
        // leave the settings screen: save and return to the start menu
        saveSettings();
        runStartMenu();
    }
}

// Change the selection of the current setup row, wrapping around.
void adjustSetupSel(int delta) {
    uint8_t *sel;
    uint8_t maxSel;
    switch (setupRow) {
    case 0:
        sel = &p0Sel;
        maxSel = NUM_CHOICES(p0Choices) - 1;
        break;
    case 1:
        sel = &p1Sel;
        maxSel = NUM_CHOICES(p1Choices) - 1;
        break;
    case 2:
        sel = &posSel;
        maxSel = startPosCount - 1;
        break;
    default:
        sel = &speedSel;
        maxSel = NUM_CHOICES(speedChoices) - 1;
        break;
    }
    int v = *sel + delta;
    if (v < 0)
        v = maxSel;
    else if (v > (int)maxSel)
        v = 0;
    *sel = (uint8_t)v;
}

// Draw one setup row at y: a ">" cursor when active, and the choice list
// with the current choice inverted.
void drawSetupRow(uint8_t y, bool active, const __FlashStringHelper *label,
                  const char *choices, uint8_t count, uint8_t sel,
                  uint8_t valueOffsetX) {
    // single-glyph cursor (\20) at x = 2; valueOffsetX shifts the choice
    // list right by that many pixels
    gb.display.cursorX = 2;
    gb.display.cursorY = y;
    gb.display.print(active ? '\20' : ' ');
    gb.display.print(label);
    gb.display.print(F(": "));
    gb.display.cursorX += valueOffsetX;
    for (uint8_t i = 0; i < count; ++i) {
        if (i == sel) {
            gb.display.fillRect(gb.display.cursorX - 1, y - 1,
                                gb.display.fontWidth + 1,
                                gb.display.fontHeight + 1);
            gb.display.setColor(WHITE);
            gb.display.print((char)pgm_read_byte(&choices[i]));
            gb.display.setColor(BLACK);
        } else {
            gb.display.print((char)pgm_read_byte(&choices[i]));
        }
        if (i + 1 < count)
            gb.display.print(' ');
    }
}

void drawPositionNumber() {
    // Two-digit number (00..09) so the layout count can grow past 9.
    gb.display.print((char)('0' + posSel / 10));
    gb.display.print((char)('0' + posSel % 10));
}

// Draw the start-layout preview at (x, y): the 6x6 board with a 1 px
// border (8x8 total), pieces as single black pixels, no bottles.
void drawPositionPreview(uint8_t x, uint8_t y, uint8_t posIndex) {
    gb.display.setColor(BLACK);
    gb.display.drawRect(x, y, BOARD_SIZE + 2, BOARD_SIZE + 2);
    for (uint8_t i = 0; i < 8; ++i) {
        uint8_t b = getStartPositionByte(posIndex, i);
        gb.display.drawPixel(x + 1 + (b >> 4), y + 1 + (b & 0x0F));
    }
}

void drawSetup() {
    gb.display.setColor(BLACK);
    gb.display.cursorX = (LCDWIDTH - 8 * gb.display.fontWidth) / 2;
    gb.display.cursorY = 1;
    gb.display.print(F("SETTINGS"));
    drawSetupRow(9, setupRow == 0, F("PLAYER 0"), p0Choices,
                 NUM_CHOICES(p0Choices), p0Sel, 0);
    drawSetupRow(17, setupRow == 1, F("PLAYER 1"), p1Choices,
                 NUM_CHOICES(p1Choices), p1Sel, 8);
    // POSITION row: only the current layout — its number and preview
    gb.display.cursorX = 2;
    gb.display.cursorY = 25;
    gb.display.print(setupRow == 2 ? '\20' : ' ');
    gb.display.print(F("POSITION: "));
    gb.display.cursorX += 8;
    drawPositionNumber();
    drawPositionPreview(gb.display.cursorX + 2, 24, posSel);
    drawSetupRow(33, setupRow == 3, F("SPEED   "), speedChoices,
                 NUM_CHOICES(speedChoices), speedSel, 8);
    gb.display.cursorX = (LCDWIDTH - 6 * gb.display.fontWidth) / 2;
    gb.display.cursorY = 41;
    gb.display.print(F("\25 BACK"));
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

// Pause menu on the board (BTN_C): Resume continues the game, Help opens
// the help pages, Exit leaves the game and shows the start menu.
void handlePause() {
    char opt = showPauseMenu();
    switch (opt) {
    case 2:
        openHelp(HelpSource::PauseMenu);
        break;
    case 3:
        enterSetup();
        runStartMenu();
        break;
    }
}

// Run the start menu until the player picks an option: Play starts the
// game, Settings goes to the setup screen, Help opens the help pages;
// Statistics is not implemented yet and re-displays the menu. Selecting
// Help or returning from the help screen leaves this function via the
// corresponding phase.
void runStartMenu() {
    while (true) {
        char opt = showStartMenu();
        switch (opt) {
        case 0:
            startGame();
            return;
        case 1:
            phase = Phase::Setup;
            return;
        case 2:
            break; // Statistics: re-display the menu
        case 3:
            openHelp(HelpSource::StartMenu);
            return;
        }
    }
}

// Show the help pages, remembering which menu BTN_A returns to.
void openHelp(HelpSource source) {
    helpSource = source;
    helpPage = 0;
    phase = Phase::Help;
}

// Navigate the help pages: LEFT/RIGHT flip pages, BTN_A returns to the
// menu the help was opened from.
void handleHelp() {
    if (gb.buttons.pressed(BTN_LEFT)) {
        if (helpPage > 0)
            --helpPage;
    } else if (gb.buttons.pressed(BTN_RIGHT)) {
        if (helpPage + 1 < NUM_HELP_PAGES)
            ++helpPage;
    } else if (gb.buttons.pressed(BTN_A) || gb.buttons.pressed(BTN_C)) {
        if (helpSource == HelpSource::StartMenu)
            runStartMenu();
        else
            handlePause(); // re-display the pause menu
    }
}

// Draw one help page: a centered title, the body text (wrapped), and
// left/right arrows on pages that have a neighbor.
void drawHelp() {
    const HelpPage &page = helpPages[helpPage];
    gb.display.clear();

    const uint8_t titleLen = strlen_P(page.title);
    gb.display.cursorX = (LCDWIDTH - (titleLen - 1) * gb.display.fontWidth) / 2;
    gb.display.cursorY = 1;
    gb.display.print((const __FlashStringHelper *)page.title);

    gb.display.textWrap = true;
    gb.display.cursorX = 0;
    gb.display.cursorY = 12;
    gb.display.print((const __FlashStringHelper *)page.text);
    gb.display.textWrap = false; // keep other screens unwrapped

    if (helpPage > 0)
        gb.display.drawChar(2, 1, '\x11', 1); // left arrow
    if (helpPage + 1 < NUM_HELP_PAGES)
        gb.display.drawChar(LCDWIDTH - 6, 1, '\x10', 1); // right arrow
}

// Run the start menu; a cancel (B/C, -1) re-displays the menu until an
// option is chosen.
char showStartMenu() {
    char opt;
    do {
        opt = gb.menu(startMenu, sizeof(startMenu) / sizeof(startMenu[0]));
    } while (opt == -1);
    return opt;
}

// Run the pause menu; returns the chosen option (or -1 when cancelled).
char showPauseMenu() {
    return gb.menu(pauseMenu, sizeof(pauseMenu) / sizeof(pauseMenu[0]));
}

void showTitle() {
    gb.display.persistence = true;
    gb.titleScreen(F(""), title);
    gb.battery.show = false;
    runStartMenu();
}
