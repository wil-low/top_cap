// Regression: the incremental root search must not be starved by the
// handleAiTurn `validMoveCount == 0` guard. The search itself clobbers the
// validMoves global (every applyMove inside a simulated root subtree re-runs
// updateValidMoves), so a step boundary can leave validMoveCount == 0 (a
// simulated line ending with the rival stuck). The OLD frame order (guard
// ahead of the search section, no aiThinking guard) then calls advanceTurn()
// mid-search, which re-enters Phase::AiTurn and never lets aiSearchStep run
// again — an endless "thinking" hang. The NEW frame order (guard skipped
// while aiThinking, move lists refreshed after completion) must always
// finish.
//
// For every AI turn of bot-vs-bot L4 games the test steps the search one
// root subtree per frame (exactly like the sketch) and watches validMoveCount
// at each boundary. A boundary leaving 0 is the poison: the old frame order
// freezes there (deterministically), the new one must complete the turn.
// The test fails if the new logic ever stalls, and reports how many poisoned
// turns were found (at least one over enough games — the device hang needs
// such a position to come up, typically a few moves in, never on a debut).
//
// Build & run:
//   g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
//       -o ai_step_freeze ai_step_freeze.cpp ../src/gamebuino/top_cap/core.cpp
//   ./ai_step_freeze [games=20] [seed=1]

#include "core.h"
#include <stdio.h>
#include <stdlib.h>

static const int FRAME_BUDGET = 4000; // frames a turn may take before "frozen"

// Mirror of the sketch's handleAiTurn search section, `fixed` selecting the
// guard behaviour (false = old, true = new). Returns true when the turn
// completed; a boundary leaving validMoveCount == 0 is the poison: the old
// frame order's guard sees it on the next frame, calls advanceTurn() (which
// re-enters Phase::AiTurn) and never lets aiSearchStep run again. Since the
// search consumes rand() identically up to that boundary, detecting the
// poison in this run proves the old order would freeze there.
static bool runTurn(const GameState &gs, bool fixed, bool *poisoned) {
    *poisoned = false;
    bool aiThinking = false;
    for (int frame = 0; frame < FRAME_BUDGET; ++frame) {
        // OLD: guard runs every frame. NEW: guard skipped while searching.
        if (validMoveCount == 0 && !(fixed && aiThinking)) {
            *poisoned = true;
            if (fixed)
                continue; // guard skipped anyway? no — see below
            return false; // old order: advanceTurn() re-enters AiTurn, frozen
        }
        Move m;
        if (!aiThinking) {
            if (aiSearchBegin(gs, aiConfigAt(3), &m))
                return true; // blunder / no-move path completes at once
            aiThinking = true;
        }
        if (aiSearchStep(gs, &m)) {
            if (fixed)
                updateValidMoves(const_cast<GameState &>(gs));
            return true;
        }
        // mid-search boundary: the step's simulations clobbered the global;
        // a 0 here is the poison that freezes the old frame order
        if (validMoveCount == 0)
            *poisoned = true;
        // NEW order refreshes the move lists after completion; the poison
        // check above must not fire on the boundary *before* the first step
        // of a turn either — there validMoveCount is the real one (>0).
    }
    return false;
}

int main(int argc, char **argv) {
    const int games = argc > 1 ? atoi(argv[1]) : 20;
    srand(argc > 2 ? (unsigned)atoi(argv[2]) : 1u);

    int poisonedTurns = 0, stalls = 0;
    for (int g = 0; g < games; ++g) {
        GameState gs;
        gs = GameState{};
        initBoard(gs, 0); // layout 00
        updateValidMoves(gs);
        setCurPlayer(gs, Piece::P0);
        for (int ply = 0; ply < 300 && gs.winner == Piece::None; ++ply) {
            bool poisoned;
            bool ok = runTurn(gs, true, &poisoned);
            if (!ok) {
                printf("FAIL: fixed logic stalled (layout 00, ply %d)\n", ply);
                ++stalls;
                break;
            }
            if (poisoned)
                // the old frame order would have frozen on this turn (its
                // guard sees the 0 on the next frame; the search ran
                // identically up to here)
                ++poisonedTurns;
            // apply the searched move (re-run: the rand stream advanced, the
            // replayed choice may differ — fine for coverage)
            // the search replay clobbered the move-list global: refresh it
            // for the real board before the next search (Begin's blunder
            // path indexes validMoves by validMoveCount) and before
            // checking legality
            updateValidMoves(const_cast<GameState &>(gs));
            Move m;
            bool done = aiSearchBegin(gs, aiConfigAt(3), &m);
            while (!done)
                done = aiSearchStep(gs, &m);
            // the replay clobbered the move-list global again: refresh for
            // the real board before the legality check and fallback
            updateValidMoves(const_cast<GameState &>(gs));
            bool legal = false;
            for (uint8_t i = 0; i < validMoveCount; ++i)
                if (validMoves[i].srcX == m.srcX &&
                    validMoves[i].srcY == m.srcY &&
                    validMoves[i].dstX == m.dstX &&
                    validMoves[i].dstY == m.dstY)
                    legal = true;
            if (!legal)
                m = validMoves[rand() % validMoveCount];
            GameState next;
            applyMove(gs, m, next);
            gs = next;
            updateValidMoves(gs);
        }
    }
    printf("ai_step_freeze: %d turn(s) would have frozen under the old "
           "guard over %d game(s), %d stall(s) with the fixed logic\n",
           poisonedTurns, games, stalls);
    if (poisonedTurns == 0)
        printf("NOTE: no poison encountered — raise games/seed to reproduce"
               " the device hang\n");
    return stalls != 0;
}