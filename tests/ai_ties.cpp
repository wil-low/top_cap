// Evaluation-tie measurement (diagnostic tool, not a regression test):
// plays deterministic mirror L4 games (noise 0, blunder 0 — the config that
// produced the stalemate shuffles) and, at every turn, computes the exact
// score of every root move (aiMinimax with an open window, no pruning, no
// noise). Reports how coarse the eval is: how many distinct scores there
// are among the legal moves and how many moves tie at the best score — the
// tie set the engine picks from when it "shuffles".
//
// The game is driven by the exact root scores (first best-scoring move,
// matching aiSearch's deterministic tie-breaking), so the measurements
// describe what the L4 engine actually sees.
//
// Build manually:
//   g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
//       -o ai_ties ai_ties.cpp ../src/gamebuino/top_cap/core.cpp
//
// Usage: ./ai_ties [turnLimit=400]
#include "core.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>

// L4 search with the randomness knobs zeroed: deterministic, and the
// underlying tie structure is what we measure (±4 noise is too small to
// overturn systematic margins — see doc/strategy.md).
static const AIConfig CFG = {AIStrategy::Minimax, 4, 6, 0, 0, 4, 0};

struct TurnStat {
    uint8_t rootMoves;
    uint8_t distinctScores;
    uint8_t bestTie; // moves sharing the best score
};

// Score every legal root move into scores[], snapshotting the move list
// first (applyMove clobbers the validMoves global). Returns the move count.
static uint8_t scoreRoots(const GameState &gs, Move *moves, int16_t *scores) {
    const uint8_t count = validMoveCount;
    const Piece rootColor = curPlayer(gs);
    for (uint8_t i = 0; i < count; ++i)
        moves[i] = validMoves[i];
    for (uint8_t i = 0; i < count; ++i) {
        GameState cloned;
        applyMove(gs, moves[i], cloned);
        if (cloned.winner != Piece::None)
            scores[i] = winScore(cloned.winner == Piece::Bottle0 ||
                                     cloned.winner == Piece::Bottle1,
                                 1, true);
        else
            scores[i] = aiMinimax(cloned, CFG.depth - 1, false, -AI_INF, AI_INF,
                                  rootColor, CFG.depth, CFG);
    }
    return count;
}

static TurnStat measureTurn(const GameState &gs) {
    Move moves[4 * 8];
    int16_t scores[4 * 8];
    const uint8_t count = scoreRoots(gs, moves, scores);
    TurnStat st = {count, 1, 1};
    if (count == 0)
        return st;
    // distinct score count
    uint8_t distinct = 0;
    for (uint8_t i = 0; i < count; ++i) {
        bool seen = false;
        for (uint8_t j = 0; j < i; ++j)
            if (scores[j] == scores[i]) {
                seen = true;
                break;
            }
        if (!seen)
            ++distinct;
    }
    st.distinctScores = distinct;
    // best tie set
    int16_t best = scores[0];
    for (uint8_t i = 1; i < count; ++i)
        if (scores[i] > best)
            best = scores[i];
    uint8_t tie = 0;
    for (uint8_t i = 0; i < count; ++i)
        if (scores[i] == best)
            ++tie;
    st.bestTie = tie;
    return st;
}

int main(int argc, char **argv) {
    int turnLimit = argc > 1 ? atoi(argv[1]) : 400;
    for (int layout = 0; layout < 4; ++layout) {
        GameState gs = GameState{};
        setCurPlayer(gs, Piece::P0);
        gs.winner = Piece::None;
        validMoveCount = 0;
        players[0].level = AI_Level::L4;
        players[1].level = AI_Level::L4;
        initBoard(gs, (uint8_t)layout);
        updateValidMoves(gs);

        int turns = 0;
        double sumMoves = 0, sumDistinct = 0, sumTie = 0;
        uint8_t maxTie = 0;
        size_t tieGt1 = 0, tieHist[6] = {0}; // index min(bestTie, 5)
        TurnStat last;
        // cycle detection: exact board states seen so far (73 B each — the
        // whole game fits easily on the host)
        std::vector<GameState> seen;
        int firstRepeat = -1, cycleLen = 0;
        while (gs.winner == Piece::None && turns < turnLimit) {
            // has this exact position been seen before?
            {
                bool found = false;
                for (size_t s = 0; s < seen.size(); ++s)
                    if (seen[s].curIsP1 == gs.curIsP1 &&
                        memcmp(seen[s].board, gs.board,
                               sizeof(seen[s].board)) == 0) {
                        found = true;
                        if (firstRepeat < 0) {
                            firstRepeat = (int)s;
                            cycleLen = turns - (int)s;
                        }
                        break;
                    }
                if (!found)
                    seen.push_back(gs);
            }
            TurnStat st = measureTurn(gs);
            if (st.rootMoves == 0)
                break;
            ++turns;
            sumMoves += st.rootMoves;
            sumDistinct += st.distinctScores;
            sumTie += st.bestTie;
            if (st.bestTie > maxTie)
                maxTie = st.bestTie;
            if (st.bestTie >= 2)
                ++tieGt1;
            ++tieHist[st.bestTie < 5 ? st.bestTie : 5];
            last = st;

            // play the first best-scoring move (aiSearch's tie-breaking)
            Move moves[4 * 8];
            int16_t scores[4 * 8];
            const uint8_t count = scoreRoots(gs, moves, scores);
            uint8_t best = 0;
            for (uint8_t i = 1; i < count; ++i)
                if (scores[i] > scores[best])
                    best = i;
            GameState next;
            applyMove(gs, moves[best], next);
            gs = next;
        }
        const char *outcome = gs.winner == Piece::None
                                  ? "stalemate draw (turn limit)"
                                  : "finished";
        printf("layout %d: %d turns, %s\n", layout, turns, outcome);
        if (firstRepeat >= 0)
            printf("  position cycle: first repeat at turn %d, cycle length "
                   "%d\n",
                   firstRepeat + 1, cycleLen);
        if (turns) {
            printf("  root moves avg %.1f | distinct scores avg %.1f | "
                   "best-tie avg %.2f (max %u)\n",
                   sumMoves / turns, sumDistinct / turns, sumTie / turns,
                   maxTie);
            printf("  turns with tied best (>=2): %zu/%d (%.0f%%)\n", tieGt1,
                   turns, 100.0 * tieGt1 / turns);
            printf("  best-tie histogram: 1:%.0f%% 2:%.0f%% 3:%.0f%% "
                   "4:%.0f%% >=5:%.0f%%\n",
                   100.0 * tieHist[1] / turns, 100.0 * tieHist[2] / turns,
                   100.0 * tieHist[3] / turns, 100.0 * tieHist[4] / turns,
                   100.0 * tieHist[5] / turns);
            printf("  last turn: %u moves, %u distinct, tie %u\n",
                   last.rootMoves, last.distinctScores, last.bestTie);
        }
    }
    return 0;
}