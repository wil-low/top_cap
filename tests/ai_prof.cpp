// AI search profiler (diagnostic tool, not a regression test): plays
// mirror games at one AI level on the host and reports, per aiSelectMove
// call, wall-clock time plus the AI_PROF counters from core.cpp (minimax
// nodes, leaf evaluations, applyMove simulations). Host timings are only
// an algorithmic indicator — the AVR is roughly 100-200x slower, but the
// node counts and the time-per-node ratio carry over.
//
// Build manually:
//   g++ -O2 -g -std=gnu++11 -w -DAI_PROF -I ../src/gamebuino/top_cap \
//       -o ai_prof ai_prof.cpp ../src/gamebuino/top_cap/core.cpp
//
// For a call-graph breakdown of the same code, build with -pg and run
// gprof (play enough games for samples to accumulate), or build with -g
// and use `perf record ./ai_prof ...`.
//
// Usage: ./ai_prof [level=4] [games=1] [turnLimit=200] [layout=auto]
// Both sides play the level (mirror), so every turn is profiled; layouts
// rotate through the table unless one is given.
#include "core.h"
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>

#ifdef AI_PROF
extern uint64_t aiNodeCount;
extern uint64_t aiEvalCount;
extern uint64_t aiApplyCount;
#endif

struct MoveStat {
    double ms;      // wall time of aiSelectMove
    uint64_t nodes; // minimax nodes expanded
    uint64_t evals; // leaf evaluations
    uint64_t applies;
    uint8_t rootMoves; // legal moves at the root
};

int main(int argc, char **argv) {
    AI_Level level =
        argc > 1 ? static_cast<AI_Level>(atoi(argv[1])) : AI_Level::L4;
    if (level == AI_Level::Human) {
        fprintf(stderr, "level must be L1..L4\n");
        return 2;
    }
    int games = argc > 2 ? atoi(argv[2]) : 1;
    int turnLimit = argc > 3 ? atoi(argv[3]) : 200;
    int fixedLayout = argc > 4 ? atoi(argv[4]) : -1;

    std::vector<MoveStat> stats;
    GameState gs;
    for (int g = 0; g < games; ++g) {
        gs = GameState{};
        setCurPlayer(gs, Piece::P0);
        gs.winner = Piece::None;
        validMoveCount = 0;
        players[0].id = Piece::P0;
        players[0].level = level;
        players[1].id = Piece::P1;
        players[1].level = level;
        initBoard(gs, fixedLayout >= 0 ? fixedLayout : g % 4);
        updateValidMoves(gs);
        int mv = 0;
        while (gs.winner == Piece::None && mv++ < turnLimit) {
            MoveStat st;
            st.rootMoves = validMoveCount;
#ifdef AI_PROF
            aiNodeCount = aiEvalCount = aiApplyCount = 0;
#endif
            auto t0 = std::chrono::steady_clock::now();
            Move m = aiSelectMove(gs);
            auto t1 = std::chrono::steady_clock::now();
            st.ms = std::chrono::duration<double, std::milli>(t1 - t0)
                        .count();
#ifdef AI_PROF
            st.nodes = aiNodeCount;
            st.evals = aiEvalCount;
            st.applies = aiApplyCount;
#endif
            stats.push_back(st);
            GameState next;
            applyMove(gs, m, next);
            gs = next;
        }
    }

    if (stats.empty()) {
        printf("no moves played\n");
        return 1;
    }
    std::sort(stats.begin(), stats.end(),
              [](const MoveStat &a, const MoveStat &b) { return a.ms < b.ms; });

    double totalMs = 0, totalNodes = 0, totalEvals = 0, totalApplies = 0;
    uint64_t blunders = 0;
    size_t maxNodesIdx = 0;
    for (size_t i = 0; i < stats.size(); ++i) {
        totalMs += stats[i].ms;
        totalNodes += stats[i].nodes;
        totalEvals += stats[i].evals;
        totalApplies += stats[i].applies;
        if (stats[i].nodes == 0)
            ++blunders;
        if (stats[i].nodes > stats[maxNodesIdx].nodes)
            maxNodesIdx = i;
    }
    const size_t n = stats.size();
    printf("level=%d games=%d moves=%zu (turnLimit %d)\n", (int)level, games,
           n, turnLimit);
    printf(
        "time    : total %.1f ms | avg %.2f ms | p50 %.2f ms | p90 %.2f ms "
        "| max %.2f ms\n",
        totalMs, totalMs / n, stats[n / 2].ms, stats[(n * 9) / 10].ms,
        stats[n - 1].ms);
#ifdef AI_PROF
    printf("nodes   : avg %.0f | min %llu | max %llu (move #%zu) | "
           "blunders %zu (0 nodes)\n",
           totalNodes / n, (unsigned long long)stats[0].nodes,
           (unsigned long long)stats[maxNodesIdx].nodes, maxNodesIdx,
           blunders);
    printf("work    : evals/move %.0f | applyMove/move %.0f | "
           "ns/node %.0f\n",
           totalEvals / n, totalApplies / n,
           totalMs > 0 ? totalMs * 1e6 / totalNodes : 0.0);
    // histogram of node counts
    const uint64_t edges[] = {0, 1, 100, 500, 1000, 5000, 10000,
                              ~0ULL}; // ~0 = catch-all last bucket
    static const char *labels[] = {"0",     "1-99",   "100-499",
                                   "500-999", "1k-5k",   "5k-10k",
                                   ">=10k"};
    printf("nodes histogram:\n");
    for (size_t b = 0; b < 7; ++b) {
        size_t c = 0;
        for (size_t i = 0; i < n; ++i)
            if (stats[i].nodes >= edges[b] && stats[i].nodes < edges[b + 1])
                ++c;
        if (c)
            printf("  %-8s %4zu (%.0f%%)\n", labels[b], c,
                   100.0 * c / n);
    }
#else
    printf("(build without -DAI_PROF: no node counters)\n");
#endif
    printf("root moves: min %u | avg %.1f | max %u\n", stats[0].rootMoves,
           [&] {
               double s = 0;
               for (const auto &st : stats)
                   s += st.rootMoves;
               return s / n;
           }(),
           [&] {
               uint8_t m = 0;
               for (const auto &st : stats)
                   if (st.rootMoves > m)
                       m = st.rootMoves;
               return m;
           }());
    return 0;
}