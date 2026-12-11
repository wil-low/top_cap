#!/bin/sh
# Build the AI strength matrix against the sketch's core logic and run it.
set -e
cd "$(dirname "$0")"
g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
    -o ai_matrix ai_matrix.cpp ../src/gamebuino/top_cap/core.cpp
g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
    -o ai_anim ai_anim.cpp ../src/gamebuino/top_cap/core.cpp
g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
    -o ai_capture ai_capture.cpp ../src/gamebuino/top_cap/core.cpp
g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
    -o ai_legal ai_legal.cpp ../src/gamebuino/top_cap/core.cpp
g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
    -o ai_params ai_params.cpp ../src/gamebuino/top_cap/core.cpp
g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
    -o ai_step ai_step.cpp ../src/gamebuino/top_cap/core.cpp
g++ -O2 -std=gnu++11 -w -I ../src/gamebuino/top_cap \
    -o ai_step_freeze ai_step_freeze.cpp ../src/gamebuino/top_cap/core.cpp
./ai_step
./ai_step_freeze 20 1
./ai_capture
./ai_legal
./ai_params
./ai_anim
# Matrix: every pairing in both seats (first-listed level plays P0 via
# swap=1). Row comments read "P0 vs P1".
./ai_matrix 1 0 500             # L1 (P0) vs random
./ai_matrix 0 1 500             # random (P0) vs L1
./ai_matrix 1 1 500             # L1 mirror
./ai_matrix 2 1 500             # L1 (P0) vs L2
./ai_matrix 2 1 500 300 1       # L2 (P0) vs L1
./ai_matrix 3 1 500             # L1 (P0) vs L3
./ai_matrix 3 1 500 300 1       # L3 (P0) vs L1
./ai_matrix 4 1 500             # L1 (P0) vs L4
./ai_matrix 4 1 500 300 1       # L4 (P0) vs L1
./ai_matrix 3 2 500             # L2 (P0) vs L3
./ai_matrix 3 2 500 300 1       # L3 (P0) vs L2
./ai_matrix 4 2 500             # L2 (P0) vs L4
./ai_matrix 4 2 500 300 1       # L4 (P0) vs L2
./ai_matrix 4 3 100             # L3 (P0) vs L4
./ai_matrix 4 3 100 3000 1      # L4 (P0) vs L3
./ai_matrix 3 3 100             # L3 mirror
./ai_matrix 4 4 100             # L4 mirror