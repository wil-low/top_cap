// Set to 1 to print the minimum stack headroom seen during AI searches
// (aiMinFreeStack, probed in core.cpp) in the bottom-right corner of the
// board. The probe itself is always compiled in — the cost is a few
// instructions per search entry — so this only toggles the print.
#define AI_STACK_PROBE 0

#include "core.h"
#include "progmem.h"
#include <EEPROM.h>
#include <Gamebuino.h>

const uint8_t BOARD_X = 18;
const uint8_t BOARD_Y = 0;
const uint8_t CELL_SIZE = 8;

enum class Phase : uint8_t {
    Title, // title screen
    Setup, // pre-game: choose levels and start layout
    HumanTurn,
    AiTurn,
    GameOver,
    Help,      // help pages; BTN_A/BTN_C return to game or start menu
    Statistics // win matrix; BTN_A/BTN_C return like on the help screens
};

// Where a full-screen page (help/statistics) was opened from: BTN_A/BTN_C
// return to the game when opened from the pause menu, or re-display the
// start menu.
enum class ScreenSource : uint8_t {
    StartMenu,
    PauseMenu
};

// "Thinking" pause per AI level before its turn (frames, indexed by
// AI_Level - 1 = L1..L4): weak levels hesitate, strong levels answer fast
// so they feel like they think quickly. Baseline values; scaled by the
// SPEED setup row like the other animation constants.
const uint8_t AI_DELAY_FRAMES[4] = {20, 14, 8, 4};

// The game runs at 20 FPS (50 ms per frame); the winner's P0/P1 text blinks
// on a 1 s cadence at game over (baseline; scaled by the SPEED setup row).
const uint16_t OVERLAY_PERIOD_FRAMES = 20; // 20 frames on + 20 frames off

// Fixed blink half-period (frames, not scaled by SPEED) of the active-player
// underline while P0 is a Human.
const uint8_t HUMAN_MARKER_BLINK_FRAMES = 16; // 16 frames on + 16 frames off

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

Gamebuino gb;
GameState gameState;

uint8_t pSelX = 0;
uint8_t pSelY = 0;
uint8_t dirSel = 0;

uint8_t startPosition = 0;
Phase phase = Phase::Setup;
// The game phase to resume when leaving the pause menu; saved when the
// menu is opened from the board, kept across a Help visit (where phase
// is Help) so Resume returns to the game instead of the help screen.
Phase boardPhase = Phase::HumanTurn;

// Help screen state: current page and the menu BTN_A returns to.
uint8_t helpPage = 0;
ScreenSource helpSource = ScreenSource::StartMenu;
// Statistics screen: current page (0 = games played, 1 = games won) and
// the menu BTN_A returns to.
uint8_t statsPage = 0;
ScreenSource statsSource = ScreenSource::StartMenu;
uint8_t aiDelay = 0;
uint8_t gameOverFrames = 0; // frames since game over (winner-text blink);

// Setup screen: row cursor (0 = P0, 1 = P1, 2 = POSITION, 3 = SPEED) and
// the selected choice per row. Defaults: P0 human, P1 L4, layout 0,
// speed 3 (baseline timings). P1 can only be an AI level; P0 may be
// Human.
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
uint8_t aiKeyInterval;       // frames between AI animation key presses
uint8_t slideFrames;         // frames of the piece slide animation
uint8_t overlayPeriodFrames; // game-over winner-text blink half-period

// Settings persisted in EEPROM: one byte per setup row, written when
// the game starts from the setup screen (startGame) and read at boot.
// The Gamebuino library does not use EEPROM, so the whole space is free.
#define EEPROM_ADDR_P0SEL 0
#define EEPROM_ADDR_P1SEL 1
#define EEPROM_ADDR_POSSEL 2
#define EEPROM_ADDR_SPEEDSEL 3
// Statistics cells: 4 bytes per cell starting here.
#define EEPROM_ADDR_STATS 4

// Finished-game statistics per player pair, persisted in EEPROM starting
// at EEPROM_ADDR_STATS (4 bytes per cell: games played + games won, 2
// bytes each, little-endian). Index [p1Level - 1][p0Col]: rows = the
// second player's level (1..4), columns = the first player's choice
// (0 = H, 1..4 = L1..L4). games_won counts the first player's (P0's)
// wins in that pair. Counters saturate at 65535.
//
// RAM keeps only half the data: statsGames[4][5] holds the single
// counter currently displayed (games played on page 0, games won on
// page 1); flipping pages reloads it from EEPROM via loadStatsPage().
// countStatsGame() updates EEPROM directly, so the page cache may be
// stale after a finished game until the next (re)load.
uint16_t statsGames[4][5];

// Clear every statistics counter: zeroes all 4 bytes of each EEPROM cell
// (total AND won) plus the RAM page currently displayed.
void resetStats() {
    for (uint8_t row = 0; row < 4; ++row)
        for (uint8_t col = 0; col < 5; ++col) {
            statsGames[row][col] = 0;
            const uint8_t base = EEPROM_ADDR_STATS + (row * 5 + col) * 4;
            EEPROM.update(base, 0);
            EEPROM.update(base + 1, 0);
            EEPROM.update(base + 2, 0);
            EEPROM.update(base + 3, 0);
        }
}

// Read the counter currently displayed on the stats page (statsPage 0:
// games played, 1: games won) into statsGames; unwritten (erased, 0xFFFF)
// counters count as 0. Called at boot and whenever the page flips.
void loadStatsPage() {
    const uint8_t offset = (statsPage == 0) ? 0 : 2;
    for (uint8_t row = 0; row < 4; ++row)
        for (uint8_t col = 0; col < 5; ++col) {
            const uint8_t base =
                EEPROM_ADDR_STATS + (row * 5 + col) * 4 + offset;
            uint16_t games =
                EEPROM.read(base) | ((uint16_t)EEPROM.read(base + 1) << 8);
            if (games == 0xFFFF)
                games = 0;
            statsGames[row][col] = games;
        }
}

// Count one finished game for the current pair of levels (`p0Won`: the
// first player won); rewrites both of that cell's EEPROM counters
// directly (the RAM page may be stale until the next loadStatsPage).
void countStatsGame(bool p0Won) {
    uint8_t col = (uint8_t)players[0].level; // Human = 0, L1..L4 = 1..4
    uint8_t row = (uint8_t)players[1].level - 1;
    const uint8_t base = EEPROM_ADDR_STATS + (row * 5 + col) * 4;
    uint16_t played =
        EEPROM.read(base) | ((uint16_t)EEPROM.read(base + 1) << 8);
    uint16_t won =
        EEPROM.read(base + 2) | ((uint16_t)EEPROM.read(base + 3) << 8);
    if (played == 0xFFFF)
        played = 0;
    if (won == 0xFFFF)
        won = 0;
    if (played < 0xFFFF)
        ++played;
    if (p0Won && won < 0xFFFF)
        ++won;
    EEPROM.update(base, (uint8_t)played);
    EEPROM.update(base + 1, (uint8_t)(played >> 8));
    EEPROM.update(base + 2, (uint8_t)won);
    EEPROM.update(base + 3, (uint8_t)(won >> 8));
}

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
    aiKeyInterval = (uint8_t)((AI_KEY_INTERVAL_FRAMES * m) / 8);
    slideFrames = (uint8_t)((SLIDE_FRAMES * m) / 8);
    overlayPeriodFrames = (uint8_t)((OVERLAY_PERIOD_FRAMES * m) / 8);
}

// Pause (frames) before the AI at `player`'s turn starts: the level's
// baseline AI_DELAY_FRAMES entry scaled by the SPEED setup row.
uint8_t aiDelayFor(Piece player) {
    const uint8_t lvl = (uint8_t)players[player == Piece::P0 ? 0 : 1].level - 1;
    const uint8_t m = SPEED_MULT[speedSel];
    return (uint8_t)((AI_DELAY_FRAMES[lvl] * m) / 8);
}

// Tuning config of the AI level that owns `player`'s slot (the caller has
// checked isAi(player); the table lives in flash on AVR).
AIConfig aiConfigFor(Piece player) {
    const AI_Level level = players[player == Piece::P0 ? 0 : 1].level;
    return aiConfigAt(static_cast<int>(level) - 1);
}

// AI move animation: walk the cursor to the piece, then press B until the
// direction is selected, then confirm with A.
bool aiAnimActive = false;
// An L4 root search is spread over frames (aiSearchBegin/aiSearchStep) so
// the board keeps drawing and input keeps polling between root moves.
bool aiThinking = false;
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
    loadStatsPage();
    applySpeed();
    showTitle();
    srand(gb.frameCount);
}

void loop() {
    // Main loop.
    if (gb.update()) {
        // BTN_C on the board opens the pause menu
        if (gb.buttons.pressed(BTN_C) && phase != Phase::Setup &&
            phase != Phase::Help && phase != Phase::Statistics) {
            handlePause();
        }
        if (slideActive && phase != Phase::Help && phase != Phase::Statistics &&
            phase != Phase::Setup) {
            // a confirmed move slides into place before it is committed;
            // the slide is frozen while the help/setup/statistics screens
            // are shown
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
            case Phase::Statistics:
                handleStatistics();
                break;
            case Phase::Title:
                showTitle();
                break;
            }
        }
        if (phase == Phase::Setup)
            drawSetup();
        else if (phase == Phase::Help)
            drawHelp();
        else if (phase == Phase::Statistics)
            drawStatistics();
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
    aiDelay = 0;
    aiThinking = false;
    phase = isAi(curPlayer(gameState)) ? Phase::AiTurn : Phase::HumanTurn;
    if (phase == Phase::AiTurn)
        aiDelay = aiDelayFor(curPlayer(gameState));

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
        countStatsGame(!p1Won); // persist this pair's finished-game stats
        phase = Phase::GameOver;
        // Bottle0/Bottle1 = base captured -> fanfare; P0/P1 = rival stuck
        // -> sad-trombone jingle
        if (gameState.winner == Piece::Bottle0 ||
            gameState.winner == Piece::Bottle1)
            playSoundVictory();
        else
            playSoundStuck();
    } else if (isAi(curPlayer(gameState))) {
        phase = Phase::AiTurn;
        aiDelay = aiDelayFor(curPlayer(gameState));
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
    // At game over, blink the deciding pieces in sync with the winner's
    // P0/P1 text: the last-moved piece after a bottle capture, or the stuck
    // rival after a win by stalemate.
    bool blinkLastMove = gameState.winner == Piece::Bottle0 ||
                         gameState.winner == Piece::Bottle1;
    uint8_t blinkPlayer = Piece::None;
    if (blinkLastMove) {
        blinkPlayer = gameState.board[slideMove.dstX][slideMove.dstY].player;
    } else if (gameState.winner == Piece::P0 || gameState.winner == Piece::P1) {
        blinkPlayer = (gameState.winner == Piece::P0) ? Piece::P1 : Piece::P0;
    }
    bool blinkOff = gameState.winner != Piece::None &&
                    ((gameOverFrames - 1) / overlayPeriodFrames) % 2 != 0;

    for (uint8_t i = 0; i < BOARD_SIZE; ++i) {
        for (uint8_t j = 0; j < BOARD_SIZE; ++j) {
            if (slideActive && i == slideMove.srcX && j == slideMove.srcY)
                continue; // the sliding piece is drawn at its position
            Piece player = gameState.board[i][j].player;
            bool blink =
                player != Piece::None &&
                (blinkLastMove ? (i == slideMove.dstX && j == slideMove.dstY)
                               : (player == blinkPlayer));
            if (blink && blinkOff)
                continue;
            gb.display.setColor(BLACK);
            drawPiece(player, BOARD_X + i * CELL_SIZE, BOARD_Y + j * CELL_SIZE);
        }
    }

    if (slideActive) {
        // slide src→dst with ease-in/out, fixed-point (Q8): smoothstep
        // t²(3−2t). The intermediate product ((t*t)>>8)*(768−2*t) is
        // unsigned 16-bit and peaks at exactly 65532 for t=255 — it must
        // not overflow, so keep the constants as they are.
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
        gb.display.setColor(BLACK);
        drawPiece(gameState.board[slideMove.srcX][slideMove.srcY].player, x, y);
    }
    drawPieceSelection(curPlayer(gameState));

#if AI_STACK_PROBE
    // Debug: minimum stack headroom seen during AI searches — see the
    // AI_STACK_PROBE define at the top of this file.
    gb.display.setColor(BLACK);
    gb.display.cursorX = LCDWIDTH - 4 * gb.display.fontWidth;
    gb.display.cursorY = LCDHEIGHT - gb.display.fontHeight - 1;
    gb.display.print(aiMinFreeStack);
#endif
}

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

    // active-player marker: for a human P0, the underline blinks on a fixed
    // HUMAN_MARKER_BLINK_FRAMES cadence (not scaled by SPEED); otherwise it's
    // a line that grows 1→7 px (full width) and restarts, one stage per
    // drawn frame, held at full width once the AI's move is chosen — through
    // the key-replay animation and the slide (the search/selection is done).
    // At game over it is not drawn at all: the winner's blinking P0/P1 text
    // marks the result instead.
    // "Human P0" is the human's turn; an AI P0 (AI vs AI) must animate like
    // any other AI player, so the level is part of the test.
    bool humanP0 = player == Piece::P0 && players[0].level == AI_Level::Human;
    bool gameWon = gameState.winner != Piece::None;
    uint8_t markerWidth = 0;
    bool markerVisible = !gameWon;
    if (markerVisible && humanP0)
        markerVisible = (gb.frameCount / HUMAN_MARKER_BLINK_FRAMES) % 2 == 0;
    if (markerVisible)
        markerWidth = (slideActive || aiAnimActive || humanP0)
                          ? 7
                          : (uint8_t)(gb.frameCount % 7) + 1;
    if (player == Piece::P0) {
        if (markerVisible)
            gb.display.drawFastHLine(4, 45, markerWidth);
    } else {
        gb.display.drawFastHLine(73, 12, markerWidth);
    }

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
}

// Start the slide animation for a confirmed move; slideState is committed
// when the animation ends.
void startSlide(const Move &m, const GameState &newState) {
    slideMove = m;
    slideState = newState;
    slideFrame = 0;
    slideActive = true;
    playSoundA();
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
    // The incremental search keeps clobbering the validMoves global (every
    // applyMove inside a simulated root subtree re-runs updateValidMoves),
    // so validMoveCount is meaningless mid-search: a 0 left there by the
    // last scored step must not reach advanceTurn(), which would just
    // re-enter Phase::AiTurn and freeze the step loop forever.
    if (!aiThinking && validMoveCount == 0) {
        // Should not happen: defeat is detected when entering this phase.
        advanceTurn();
        return;
    }
    // Score the root moves incrementally: one root subtree per frame, so
    // the board redraws and buttons stay polled while a deep (or unpruned
    // debut) search runs instead of freezing for the whole turn.
    Move m;
    if (!aiThinking) {
        if (aiSearchBegin(gameState, aiConfigFor(curPlayer(gameState)), &m)) {
            startAiMoveAnim(m);
            return;
        }
        aiThinking = true;
    }
    if (aiSearchStep(gameState, &m)) {
        aiThinking = false;
        // The search's simulations clobbered the move-list global: refresh
        // it for the real board so nothing downstream (a re-run of the
        // search after a failed animation replay, say) snapshots stale
        // moves.
        updateValidMoves(gameState);
        startAiMoveAnim(m);
    }
}

void handleGameOver() {
    // A restarts a new game with the current setup
    if (gb.buttons.pressed(BTN_A)) {
        initGame(startPosition);
        return;
    }
    ++gameOverFrames;
    if (gameOverFrames == 255)
        --gameOverFrames; // saturate; the blink cadence stays stable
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
    aiThinking = false;
}

// Start a new game with the current setup selections (setup screen
// BTN_A).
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
        // start the game with the current selections
        startGame();
    } else if (gb.buttons.pressed(BTN_C)) {
        // back to the start menu; keep the current selections in RAM
        // (saveSettings is skipped, EEPROM keeps the last saved values)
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
    gb.display.cursorX = (LCDWIDTH - 10 * gb.display.fontWidth) / 2;
    gb.display.cursorY = 1;
    gb.display.print(F("GAME SETUP"));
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
    // footer: BTN_A starts the game
    const uint8_t footerLen = strlen_P(setupFooter);
    gb.display.cursorX = LCDWIDTH - footerLen * gb.display.fontWidth;
    gb.display.cursorY = 42;
    gb.display.print((const __FlashStringHelper *)setupFooter);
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
    // Remember the game phase so Resume returns to the game even after
    // visiting Help/Statistics (where phase is not the game phase and must
    // not be saved over).
    if (phase != Phase::Help && phase != Phase::Statistics)
        boardPhase = phase;
    char opt = showPauseMenu();
    switch (opt) {
    case 1:
        openStats(ScreenSource::PauseMenu);
        break;
    case 2:
        openHelp(ScreenSource::PauseMenu);
        break;
    case 3:
        enterSetup();
        runStartMenu();
        break;
    default:
        // Resume / cancel: return to the game
        phase = boardPhase;
        break;
    }
}

// Run the start menu until the player picks an option: Play opens the
// setup screen (BTN_A there starts the game), Statistics opens the
// statistics screen, Help opens the help pages. Selecting Help/Statistics
// or returning from those screens leaves this function via the
// corresponding phase.
static void runStartMenu() {
    int8_t opt = gb.menu(startMenu, sizeof(startMenu) / sizeof(startMenu[0]));
    switch (opt) {
    case 0:
        phase = Phase::Setup;
        return;
    case 1:
        openStats(ScreenSource::StartMenu);
        return;
    case 2:
        openHelp(ScreenSource::StartMenu);
        return;
    }
    phase = Phase::Title; // B/C cancel: back to the title screen
}

// Show the statistics screen, remembering which menu BTN_A returns to;
// reloads the total page from EEPROM (countStatsGame bypasses the RAM
// cache when a game finishes mid-session).
void openStats(ScreenSource source) {
    statsSource = source;
    statsPage = 0;
    loadStatsPage();
    phase = Phase::Statistics;
}

// Show the help pages, remembering which menu BTN_A returns to.
void openHelp(ScreenSource source) {
    helpSource = source;
    helpPage = 0;
    phase = Phase::Help;
}

// Navigate the help pages: LEFT/RIGHT flip pages. BTN_A and BTN_C return
// to the game when the help was opened from the pause menu (resume
// directly, no pause menu in between), or re-display the start menu when
// it was opened from there.
void handleHelp() {
    if (gb.buttons.pressed(BTN_LEFT)) {
        if (helpPage > 0)
            --helpPage;
    } else if (gb.buttons.pressed(BTN_RIGHT)) {
        if (helpPage + 1 < NUM_HELP_PAGES)
            ++helpPage;
    } else if (gb.buttons.pressed(BTN_A) || gb.buttons.pressed(BTN_C)) {
        if (helpSource == ScreenSource::StartMenu)
            runStartMenu();
        else
            phase = boardPhase; // resume the game directly
    }
}

// Navigate the statistics pages like the help pages: LEFT/RIGHT flip
// between games played and games won. BTN_B asks for confirmation
// (resetStatsMenu) before resetting all counters; BTN_A/BTN_C return to
// the game when the screen was opened from the pause menu, or re-display
// the start menu.
void handleStatistics() {
    if (gb.buttons.pressed(BTN_LEFT)) {
        if (statsPage > 0) {
            --statsPage;
            loadStatsPage(); // the new page's counter lives in EEPROM
        }
    } else if (gb.buttons.pressed(BTN_RIGHT)) {
        if (statsPage + 1 < NUM_STATS_PAGES) {
            ++statsPage;
            loadStatsPage(); // the new page's counter lives in EEPROM
        }
    } else if (gb.buttons.pressed(BTN_B)) {
        confirmStatsReset();
    } else if (gb.buttons.pressed(BTN_A) || gb.buttons.pressed(BTN_C)) {
        if (statsSource == ScreenSource::StartMenu)
            runStartMenu();
        else
            phase = boardPhase; // resume the game directly
    }
}

// Draw one statistics page: a centered title (ALL GAMES / WON BY P0)
// over the finished-game count per player pair — the header row labels the
// first player's choices (H, 1-4), the row labels the second player's
// (1-4), each cell shows the pair's count right-aligned in a 3-glyph
// column, no leading zeros, blank when 0. statsGames holds the current
// page's counter, reloaded from EEPROM on every page flip.
void drawStatistics() {
    gb.display.setColor(BLACK);
    // table geometry: three glyph columns per cell plus a 1 px gap; the
    // single-char header labels are centered over their 3-glyph cell
    const uint8_t pitch = 3 * gb.display.fontWidth + 3;
    const uint8_t labelX = 2;
    const uint8_t rowPitch = gb.display.fontHeight;
    // centered page title above the column header
    const uint8_t titleY = 1;
    const uint8_t titleLen = strlen_P(statsTitles[statsPage]);
    gb.display.cursorX = (LCDWIDTH - titleLen * gb.display.fontWidth) / 2;
    gb.display.cursorY = titleY;
    gb.display.print((const __FlashStringHelper *)statsTitles[statsPage]);
    const uint8_t headerY = titleY + rowPitch;
    gb.display.cursorY = headerY + 2;
    for (uint8_t i = 0; i < 5; ++i) {
        gb.display.cursorX = (i + 1) * pitch + gb.display.fontWidth - 4;
        gb.display.print((char)pgm_read_byte(&statsHeader[i]));
    }
    for (uint8_t row = 0; row < 4; ++row) {
        gb.display.cursorX = labelX;
        gb.display.cursorY = headerY + (row + 1) * rowPitch + 2;
        gb.display.print((char)('1' + row));
        for (uint8_t i = 0; i < 5; ++i) {
            uint16_t games = statsGames[row][i];
            if (games == 0)
                continue; // empty cells stay blank
            if (games > 999)
                games = 999; // 3 digits max
            // right-aligned within the 3-glyph cell, no leading zeros
            uint8_t digits = (games > 99) ? 3 : (games > 9) ? 2 : 1;
            gb.display.cursorX =
                (i + 1) * pitch + (3 - digits) * gb.display.fontWidth - 4;
            gb.display.print(games);
        }
    }
    if (statsPage > 0)
        gb.display.drawChar(2, titleY, '\x11', 1); // left arrow
    if (statsPage + 1 < NUM_STATS_PAGES)
        gb.display.drawChar(LCDWIDTH - 6, titleY, '\x10', 1); // right arrow
    // footer on both pages
    const uint8_t footerLen = strlen_P(statsFooter);
    gb.display.cursorX = LCDWIDTH - footerLen * gb.display.fontWidth;
    gb.display.cursorY = 42;
    gb.display.print((const __FlashStringHelper *)statsFooter);
}

// Print a PROGMEM string one '\n'-delimited line at a time, centering
// each line horizontally. The display's automatic wrapping must be off.
static void printCenteredLines(const char *text) {
    const char *line = text;
    gb.display.textWrap = false;
    while (true) {
        uint8_t len = 0;
        uint8_t c;
        while ((c = pgm_read_byte(line + len)) != '\0' && c != '\n')
            ++len;
        gb.display.cursorX = (LCDWIDTH - len * gb.display.fontWidth) / 2;
        for (uint8_t i = 0; i < len; ++i)
            gb.display.write(pgm_read_byte(line + i));
        if (c == '\0')
            break;
        gb.display.write('\n');
        line += len + 1;
    }
}

// Draw one help page: a centered title, centered body lines, and left/right
// arrows on pages that have a neighbor.
void drawHelp() {
    // the page table lives in flash, so fetch the string pointers with
    // pgm_read_word before using them
    const char *title = (const char *)pgm_read_word(&helpPages[helpPage].title);
    const char *text = (const char *)pgm_read_word(&helpPages[helpPage].text);
    gb.display.clear();

    const uint8_t titleLen = strlen_P(title);
    gb.display.cursorX = (LCDWIDTH - (titleLen - 1) * gb.display.fontWidth) / 2;
    gb.display.cursorY = 1;
    gb.display.print((const __FlashStringHelper *)title);

    gb.display.cursorY = 12;
    printCenteredLines(text);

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

// BTN_B on the statistics screen: offer "Reset statistics" / "Cancel";
// only a confirmed choice wipes every counter.
void confirmStatsReset() {
    char opt = gb.menu(statsResetMenu,
                       sizeof(statsResetMenu) / sizeof(statsResetMenu[0]));
    if (opt == 0)
        resetStats();
}

void showTitle() {
    gb.display.persistence = true;
    gb.titleScreen(F(""), title);
    gb.battery.show = false;
    runStartMenu();
}

void playSoundA() {
    gb.sound.playPattern(patternA, 0);
}

void playSoundVictory() {
    gb.sound.playPattern(patternVictory, 0);
}

// Sad-trombone jingle for a win by stalemate (rival has no move left).
void playSoundStuck() {
    gb.sound.playPattern(patternStuck, 0);
}
