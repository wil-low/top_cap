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
./ai_capture
./ai_legal
./ai_params
./ai_anim
./ai_matrix 1 1 200   # L1 vs L1 (baseline)
./ai_matrix 2 1 200   # L2 vs L1
./ai_matrix 3 1 200   # L3 vs L1
./ai_matrix 4 1 200   # L4 vs L1
./ai_matrix 3 2 200   # L3 vs L2
./ai_matrix 4 2 200   # L4 vs L2
./ai_matrix 4 3 100   # L4 vs L3 (L4 second)
./ai_matrix 4 3 100 3000 1  # L4 vs L3 (L4 first)
./ai_matrix 3 3 100   # L3 mirror (expect ~50/50)
./ai_matrix 4 4 100   # L4 mirror (expect ~50/50)