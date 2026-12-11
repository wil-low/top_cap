// Regression: the incremental root search (aiSearchBegin/aiSearchStep) must
// return exactly the move the one-shot aiSearch picks — the sketch drives
// the stepper during Phase::AiTurn so a deep (or unpruned debut) search
// doesn't freeze the UI, and any divergence would silently change play.
//
// Both paths must consume rand() in the same order, so the check re-seeds
// identically before each run. Covered: every level (minimax L2–L4 and the
// rollout engine L1), debuts on both sides (unpruned root + top-pick) and
// midgame positions. Also checks the step count stays within the legal move
// count and every intermediate step leaves the search resumable.
//
// Build & run:
//   g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
//       -o ai_step ai_step.cpp ../src/gamebuino/top_cap/core.cpp
//   ./ai_step

#include "core.h"
#include <stdio.h>
#include <stdlib.h>

static int failures;

static void fail(const char *what, int level, const char *where) {
    printf("FAIL: %s (L%d, %s)\n", what, level, where);
    ++failures;
}

// Run the incremental search on `gs` (must be a state whose validMoves are
// current); returns the chosen move, or a zeroed move with *bad set on a
// protocol violation.
static Move steppedMove(int level, const GameState &gs, bool *bad) {
    *bad = false;
    const AIConfig cfg = aiConfigAt(level - 1);
    // capture before the search: applyMove simulations inside the steps
    // overwrite the validMoves global
    const uint8_t count = validMoveCount;
    srand(7777 + level * 31);
    Move m;
    if (!aiSearchBegin(gs, cfg, &m)) {
        uint8_t steps = 0;
        while (!aiSearchStep(gs, &m)) {
            // one root subtree scored per step; the legal move count bounds
            // the number of steps
            if (++steps > count) {
                fail("step count exceeds legal move count", level, "stepped");
                *bad = true;
                return Move{0, 0, 0, 0};
            }
        }
    }
    return m;
}

static void checkSame(int level, const GameState &gs, const char *where) {
    if (validMoveCount == 0)
        return; // defeated position, no search
    bool bad;
    Move a = steppedMove(level, gs, &bad);
    if (bad)
        return;
    // The simulated search left the validMoves global pointing at some
    // inner position (applyMove overwrites it) — refresh it for `gs`
    // before the one-shot run.
    updateValidMoves(const_cast<GameState &>(gs));
    // same seed, same state: aiSearch must consume rand() identically
    const AIConfig cfg = aiConfigAt(level - 1);
    srand(7777 + level * 31);
    Move b = aiSearch(gs, cfg);
    if (a.srcX != b.srcX || a.srcY != b.srcY || a.dstX != b.dstX ||
        a.dstY != b.dstY) {
        printf(
            "FAIL: stepped move (%d,%d)->(%d,%d) != aiSearch (%d,%d)->(%d,%d)"
            " (L%d, %s)\n",
            a.srcX, a.srcY, a.dstX, a.dstY, b.srcX, b.srcY, b.dstX, b.dstY,
            level, where);
        ++failures;
    }
}

// A legal midgame position after `plies` random moves (uniform over the
// current player's moves, both sides), or a null-winner state if the game
// ended earlier.
static GameState midgame(uint8_t pos, int plies, unsigned seed) {
    srand(seed);
    GameState gs;
    gs = GameState{};
    initBoard(gs, pos);
    updateValidMoves(gs);
    for (int i = 0; i < plies; ++i) {
        const Move m = aiRandom(gs);
        GameState next;
        applyMove(gs, m, next);
        if (next.winner != Piece::None)
            break;
        gs = next;
    }
    return gs;
}

int main() {
    for (int level = 1; level <= 4; ++level) {
        for (uint8_t pos = 0; pos < startPosCount; ++pos) {
            // debut: fresh boards, P0 and (after one move) P1 to move
            GameState gs;
            gs = GameState{};
            initBoard(gs, pos);
            updateValidMoves(gs);
            checkSame(level, gs, "debut P0");
            {
                // checkSame's simulated search clobbered the validMoves
                // global — refresh it before picking the random move
                updateValidMoves(gs);
                const Move m = aiRandom(gs);
                GameState next;
                applyMove(gs, m, next);
                if (next.winner == Piece::None)
                    checkSame(level, next, "debut P1");
            }
            // midgame: several random plies in, both seats reached
            for (int plies = 1; plies <= 6; plies += 5) {
                // midgame() ends with applyMove, whose validMoves match gs
                const GameState mid = midgame(pos, plies, pos * 977 + plies);
                if (mid.winner == Piece::None)
                    checkSame(level, mid, "midgame");
            }
        }
    }
    if (failures == 0)
        printf("ai_step: OK\n");
    else
        printf("ai_step: %d failure(s)\n", failures);
    return failures != 0;
}