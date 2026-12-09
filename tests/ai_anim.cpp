// AI move animation regression test: mirrors the sketch's input handling
// (pressButton/adjustDirSel/handleAiTurn, the button-press animation and the
// piece slide state machine from top_cap.ino) against core.cpp, then plays
// full games with the bot's moves replayed through the animations. Fails if
// an animation stalls or a game does not finish.
//
// Build/run via run.sh, or:
//   g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
//       -o ai_anim ai_anim.cpp ../src/gamebuino/top_cap/core.cpp
#include "core.h"
#include <cstdio>
#include <cstdlib>

// Button codes from Gamebuino's settings.c (game keeps them at runtime).
#define BTN_UP 0
#define BTN_RIGHT 1
#define BTN_DOWN 2
#define BTN_LEFT 3
#define BTN_A 4
#define BTN_B 5
#define BTN_C 6

enum class Phase : uint8_t {
    HumanTurn,
    AiTurn,
    GameOver
};
const uint8_t AI_DELAY_FRAMES = 30;
const uint8_t AI_KEY_INTERVAL_FRAMES = 6;
const uint8_t SLIDE_FRAMES = 10;

// --- sketch state (mirrors top_cap.ino) ---
GameState gameState;
uint8_t pSelX = 0, pSelY = 0, dirSel = 0;
Phase phase = Phase::HumanTurn;
uint8_t aiDelay = 0;

bool aiAnimActive = false;
uint8_t aiAnimKeys[2 * (BOARD_SIZE - 1)];
uint8_t aiAnimCount = 0;
uint8_t aiAnimIdx = 0;
uint8_t aiAnimDir = 0;
uint8_t aiAnimBPresses = 0;
uint8_t aiAnimTimer = 0;

bool slideActive = false;
Move slideMove;
GameState slideState;
uint8_t slideFrame = 0;

// --- logic mirrored from top_cap.ino; keep in sync ---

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

void advanceTurn() {
    if (gameState.winner != Piece::None) {
        phase = Phase::GameOver;
    } else if (isAi(curPlayer(gameState))) {
        phase = Phase::AiTurn;
        aiDelay = AI_DELAY_FRAMES;
    } else {
        phase = Phase::HumanTurn;
    }
}

void startSlide(const Move &m, const GameState &newState);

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

void startSlide(const Move &m, const GameState &newState) {
    slideMove = m;
    slideState = newState;
    slideFrame = 0;
    slideActive = true;
}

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
    aiAnimTimer = AI_KEY_INTERVAL_FRAMES;
    aiAnimActive = true;
}

void handleAiTurn() {
    if (aiAnimActive) {
        if (--aiAnimTimer > 0)
            return;
        aiAnimTimer = AI_KEY_INTERVAL_FRAMES;
        if (aiAnimIdx < aiAnimCount) {
            pressButton(aiAnimKeys[aiAnimIdx++]);
            return;
        }
        if (dirSel != aiAnimDir) {
            pressButton(BTN_B);
            if (++aiAnimBPresses > 8)
                aiAnimActive = false;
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
        advanceTurn();
        return;
    }
    Move m = aiSelectMove(gameState);
    startAiMoveAnim(m);
}

// --- test driver ---

// Plays one full game: Human players apply random valid moves directly,
// AI players go through the animated input path (the same mirrored code
// the sketch uses). AI-vs-AI games are supported — the two bots share the
// cursor and dirSel exactly like on the device. Returns 1 on success,
// 0 on stall/timeout.
static int playGame(int posIndex, AI_Level p0Level, AI_Level p1Level) {
    players[0].id = Piece::P0;
    players[0].level = p0Level;
    players[1].id = Piece::P1;
    players[1].level = p1Level;
    gameState = GameState{};
    setCurPlayer(gameState, Piece::P0);
    gameState.winner = Piece::None;
    validMoveCount = 0;
    pSelX = pSelY = dirSel = 0;
    aiDelay = 0;
    aiAnimActive = false;
    initBoard(gameState, posIndex);
    updateValidMoves(gameState);
    advanceTurn();

    long frames = 0;
    long aiFrames = 0;
    while (gameState.winner == Piece::None) {
        if (++frames > 500000) {
            printf("FAIL: game %d did not finish in 500000 frames\n", posIndex);
            return 0;
        }
        if (slideActive) {
            if (++slideFrame >= SLIDE_FRAMES) {
                slideActive = false;
                gameState = slideState;
                advanceTurn();
            }
            continue;
        }
        if (phase == Phase::HumanTurn) {
            aiFrames = 0;
            Move m = validMoves[rand() % validMoveCount];
            GameState next;
            applyMove(gameState, m, next);
            gameState = next;
            advanceTurn();
        } else {
            if (++aiFrames > 20000) {
                printf("FAIL: game %d stalled in AiTurn (animActive=%d, "
                       "walk=%d/%d dirSel=%d want=%d)\n",
                       posIndex, (int)aiAnimActive, aiAnimIdx, aiAnimCount,
                       dirSel, aiAnimDir);
                return 0;
            }
            handleAiTurn();
        }
    }
    return 1;
}

int main(int argc, char **argv) {
    int games = 40;
    if (argc > 1)
        games = atoi(argv[1]);
    // custom mode: ./ai_anim <games> <pos> <p0Level> <p1Level> [seed]
    if (argc > 4) {
        int pos = atoi(argv[2]);
        AI_Level p0 = static_cast<AI_Level>(atoi(argv[3]));
        AI_Level p1 = static_cast<AI_Level>(atoi(argv[4]));
        if (argc > 5)
            srand((unsigned)atoi(argv[5]));
        for (int i = 0; i < games; ++i)
            if (!playGame(pos, p0, p1))
                return 1;
        printf("ai_anim: %d custom games (pos=%d P0=%d P1=%d) completed\n",
               games, pos, (int)p0, (int)p1);
        return 0;
    }
    int ok = 0;
    for (int i = 0; i < games; ++i) {
        if (!playGame(i % 4, AI_Level::Human, AI_Level::L1))
            return 1;
        ++ok;
    }
    printf("ai_anim: %d/%d games completed with animated bot moves\n", ok,
           games);
    // AI-vs-AI animated games: both bots replay their moves through the
    // shared cursor/dirSel state machine, like on the device.
    int aiGames = games / 2;
    for (int i = 0; i < aiGames; ++i) {
        if (!playGame(i % 4, AI_Level::L3, AI_Level::L4))
            return 1;
        if (!playGame(i % 4, AI_Level::L4, AI_Level::L3))
            return 1;
    }
    printf("ai_anim: %d AI-vs-AI animated games completed (L3vL4, L4vL3)\n",
           2 * aiGames);
    return 0;
}