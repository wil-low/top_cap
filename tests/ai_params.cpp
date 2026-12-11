// Parameter tests: every AIConfig knob (engine, depth, beam, noise,
// blunderPct, rolloutPly) must demonstrably change AI play, and
// aiSelectMove must dispatch through the aiConfigs table. All comparisons
// use fixed srand seeds, so the tests are deterministic.
#include "core.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;

#define CHECK(cond, msg)                                                       \
    do {                                                                       \
        if (!(cond)) {                                                         \
            printf("FAIL: %s\n", msg);                                         \
            ++failures;                                                        \
        }                                                                      \
    } while (0)

static bool sameMove(const Move &a, const Move &b) {
    return a.srcX == b.srcX && a.srcY == b.srcY && a.dstX == b.dstX &&
           a.dstY == b.dstY;
}

// Count distinct moves returned by aiSearch over `trials` seeded runs from
// the same position. Returns the number of distinct (src,dst) pairs seen.
// aiSearch consumes the validMoves globals, which applyMove clobbers, so
// refresh them before every call.
static uint8_t distinctMoves(GameState &gs, const AIConfig &cfg, int trials) {
    Move seen[32];
    uint8_t n = 0;
    for (int t = 0; t < trials; ++t) {
        srand(t);
        updateValidMoves(gs);
        Move m = aiSearch(gs, cfg);
        bool found = false;
        for (uint8_t i = 0; i < n; ++i)
            if (sameMove(seen[i], m))
                found = true;
        if (!found && n < 32)
            seen[n++] = m;
    }
    return n;
}

// Play `plies` seeded random legal moves from the board position (used to
// reach varied mid-game positions for the depth/beam scans).
static void playRandom(const GameState &src, GameState &dst, int plies) {
    dst = src;
    for (int i = 0; i < plies; ++i) {
        updateValidMoves(dst);
        if (validMoveCount == 0 || dst.winner != Piece::None)
            return;
        Move m = validMoves[rand() % validMoveCount];
        applyMove(dst, m, dst);
    }
}

int main() {
    // --- 1. the config table itself -------------------------------------
    const AIConfig expected[4] = {
        {AIStrategy::Rollout, 0, 0, 10, 25, 1, 64}, // L1
        {AIStrategy::Minimax, 2, 0, 10, 25, 4, 0},  // L2
        {AIStrategy::Minimax, 3, 6, 4, 10, 4, 0},   // L3
        {AIStrategy::Minimax, 4, 6, 4, 5, 4, 0},    // L4
    };
    for (int lv = 0; lv < 4; ++lv) {
        CHECK(aiConfigs[lv].engine == expected[lv].engine, "engine mismatch");
        CHECK(aiConfigs[lv].depth == expected[lv].depth, "depth mismatch");
        CHECK(aiConfigs[lv].beam == expected[lv].beam, "beam mismatch");
        CHECK(aiConfigs[lv].noise == expected[lv].noise, "noise mismatch");
        CHECK(aiConfigs[lv].blunderPct == expected[lv].blunderPct,
              "blunderPct mismatch");
        CHECK(aiConfigs[lv].rolloutPly == expected[lv].rolloutPly,
              "rolloutPly mismatch");
    }

    GameState gs = GameState{};
    initBoard(gs, 1);
    setCurPlayer(gs, Piece::P0); // initBoard leaves curPlayer/winner untouched
    gs.winner = Piece::None;
    updateValidMoves(gs);
    CHECK(validMoveCount >= 4, "test position needs several legal moves");

    // --- 2. blunderPct ---------------------------------------------------
    const AIConfig noBlunder = {AIStrategy::Minimax, 1, 0, 0, 0, 1, 0};
    const AIConfig alwaysBlunder = {AIStrategy::Minimax, 1, 0, 0, 100, 1, 0};
    // blunder 0: fully deterministic, same move for every seed
    {
        updateValidMoves(gs);
        srand(1);
        Move base = aiSearch(gs, noBlunder);
        bool stable = true;
        for (int t = 2; t < 20; ++t) {
            srand(t);
            updateValidMoves(gs);
            if (!sameMove(aiSearch(gs, noBlunder), base))
                stable = false;
        }
        CHECK(stable, "blunderPct=0 must be deterministic");
    }
    // blunder 100: uniformly random — many distinct moves
    CHECK(distinctMoves(gs, alwaysBlunder, 300) >= 3,
          "blunderPct=100 must vary the move");

    // --- 3. noise ---------------------------------------------------------
    // noise 0: deterministic; big noise: leaf-eval jitter flips choices
    const AIConfig noNoise = {AIStrategy::Minimax, 1, 0, 0, 0, 1, 0};
    const AIConfig noisy = {AIStrategy::Minimax, 1, 0, 2000, 0, 1, 0};
    CHECK(distinctMoves(gs, noNoise, 50) == 1, "noise=0 must be deterministic");
    CHECK(distinctMoves(gs, noisy, 100) >= 2, "noise must vary the move");

    // --- 3b. rollout knobs -------------------------------------------------
    // The rollout policy tie-breaks with rand(), so even noise=0/blunder=0
    // is not deterministic there; instead check the knobs change the chosen
    // move somewhere across seeded mid-game positions: rolloutPly (cap
    // height changes which rollouts are decided) and noise (jitter on the
    // capped-rollout eval).
    {
        bool plyDiffers = false, noiseDiffers = false;
        for (int pos = 0; pos < 4 && !(plyDiffers && noiseDiffers); ++pos) {
            GameState base = GameState{};
            initBoard(base, (uint8_t)pos);
            setCurPlayer(base, Piece::P0);
            base.winner = Piece::None;
            for (int plies = 0; plies < 8 && !(plyDiffers && noiseDiffers);
                 ++plies) {
                GameState mid = base;
                playRandom(mid, mid, plies);
                if (mid.winner != Piece::None)
                    continue;
                updateValidMoves(mid);
                if (validMoveCount < 2)
                    continue;
                srand(plies * 17 + pos);
                updateValidMoves(mid);
                Move a = aiSearch(
                    mid, (AIConfig){AIStrategy::Rollout, 0, 0, 10, 0, 1, 2});
                srand(plies * 17 + pos);
                updateValidMoves(mid);
                Move b = aiSearch(
                    mid, (AIConfig){AIStrategy::Rollout, 0, 0, 10, 0, 1, 64});
                if (!sameMove(a, b))
                    plyDiffers = true;
                srand(plies * 19 + pos);
                updateValidMoves(mid);
                Move c = aiSearch(
                    mid, (AIConfig){AIStrategy::Rollout, 0, 0, 0, 0, 1, 64});
                srand(plies * 19 + pos);
                updateValidMoves(mid);
                Move d = aiSearch(
                    mid, (AIConfig){AIStrategy::Rollout, 0, 0, 2000, 0, 1, 64});
                if (!sameMove(c, d))
                    noiseDiffers = true;
            }
        }
        CHECK(plyDiffers,
              "rolloutPly knob must change the chosen move somewhere");
        CHECK(noiseDiffers,
              "rollout noise must change the chosen move somewhere");
    }

    // --- 4. depth (scan for a position where 1- and 2-ply search differ) --
    {
        bool depthDiffers = false;
        for (int pos = 0; pos < 4 && !depthDiffers; ++pos) {
            GameState base = GameState{};
            initBoard(base, (uint8_t)pos);
            setCurPlayer(base, Piece::P0);
            base.winner = Piece::None;
            for (int plies = 0; plies < 8 && !depthDiffers; ++plies) {
                GameState mid = base;
                playRandom(mid, mid, plies);
                if (mid.winner != Piece::None)
                    continue;
                updateValidMoves(mid);
                if (validMoveCount < 2)
                    continue;
                srand(plies * 7 + pos);
                updateValidMoves(mid);
                Move m1 = aiSearch(
                    mid, (AIConfig){AIStrategy::Minimax, 1, 0, 0, 0, 1, 0});
                srand(plies * 7 + pos);
                updateValidMoves(mid);
                Move m2 = aiSearch(
                    mid, (AIConfig){AIStrategy::Minimax, 2, 0, 0, 0, 1, 0});
                if (!sameMove(m1, m2))
                    depthDiffers = true;
            }
        }
        CHECK(depthDiffers, "depth knob must change the chosen move somewhere");
    }

    // --- 5. beam (beam 1 = greedy minimizer; compare with full width) -----
    {
        bool beamDiffers = false;
        for (int pos = 0; pos < 4 && !beamDiffers; ++pos) {
            GameState base = GameState{};
            initBoard(base, (uint8_t)pos);
            setCurPlayer(base, Piece::P0);
            base.winner = Piece::None;
            for (int plies = 0; plies < 8 && !beamDiffers; ++plies) {
                GameState mid = base;
                playRandom(mid, mid, plies);
                if (mid.winner != Piece::None)
                    continue;
                updateValidMoves(mid);
                if (validMoveCount < 2)
                    continue;
                srand(plies * 13 + pos);
                updateValidMoves(mid);
                Move mB = aiSearch(
                    mid, (AIConfig){AIStrategy::Minimax, 3, 1, 0, 0, 1, 0});
                srand(plies * 13 + pos);
                updateValidMoves(mid);
                Move mF = aiSearch(
                    mid, (AIConfig){AIStrategy::Minimax, 3, 0, 0, 0, 1, 0});
                if (!sameMove(mB, mF))
                    beamDiffers = true;
            }
        }
        CHECK(beamDiffers, "beam knob must change the chosen move somewhere");
    }

    // --- 6. aiSelectMove dispatches through the table ---------------------
    {
        setCurPlayer(gs, Piece::P1);
        updateValidMoves(gs);
        for (int lv = 0; lv < 4; ++lv) {
            players[1].level = (AI_Level)(lv + 1);
            srand(42);
            updateValidMoves(gs);
            Move viaSelect = aiSelectMove(gs);
            srand(42);
            updateValidMoves(gs);
            Move viaSearch = aiSearch(gs, aiConfigs[lv]);
            CHECK(sameMove(viaSelect, viaSearch),
                  "aiSelectMove must match aiSearch(level's config)");
        }
    }

    if (failures == 0)
        printf("ai_params: ok — all AIConfig knobs verified\n");
    return failures != 0;
}