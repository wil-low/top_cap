# Start Positions

How the start layouts in `startPos[]` (`src/gamebuino/top_cap/core.cpp`)
are chosen, and how to add new ones.

The setup screen shows the layout number (two digits, `00`–`15`) with an
8×8 preview; the number is the index into `startPos[]`, and
`startPosCount` (= `sizeof(startPos) / 8`) bounds the selector. Each entry
is 8 bytes: one per piece, P0's four first, each packing the (x, y)
coordinate into nibbles (`x << 4 | y`); P1's pieces are the 180-degree
rotation of P0's.

## Quality criteria

`tests/pos_gen.cpp` enumerates every 180°-symmetric layout and keeps only
those where:

- each side has **more than 12 opening moves** — cramped layouts turn into
  shuffle draws (e.g. `#00` and `#02` never end in an L4 mirror);
- **no piece is within Chebyshev distance 3** of the opponent's target
  bottle — no "quick win" starts;
- **no single move captures** the opponent's bottle.

Symmetry is a given: P1 is always the rotation of P0, so the position is
structurally fair and the only asymmetry is who moves first.

## Picking interesting positions

Enumeration alone yields thousands of qualifying layouts (5072 at the time
of writing); most of them play alike. The workflow that produced `#10`–`#15`:

1. **Enumerate**: build `tests/pos_gen.cpp` and pipe its output to a file
   (see the file header for the build line).
2. **Sample the open end**: sort candidates by opening-move count and take
   a spread (e.g. every ~40th of the 120 most open) — openness is cheap to
   compute and correlates with play variety.
3. **Evaluate with mirror games**: build `tests/pos_eval.cpp`, feed it the
   sampled layouts as `x0 y0 x1 y1 x2 y2 x3 y3` lines, and play N mirror
   games per layout (e.g. `./pos_eval 4 8 200`). Convert pos_gen output to
   cell lines with a small script, e.g.:

   ```sh
   python3 - <<'EOF'
   import re
   for line in open('layouts.txt'):
       if '/* #NN = P0: */' not in line:
           continue
       p0 = line.split('/* P1: */')[0]
       cells = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', p0)]
       print(' '.join(f'{(b >> 4) & 15} {b & 15}' for b in cells))
   EOF
   ```

   (adjust the regexes if the pos_gen output format changes).
4. **Keep the interesting ones**. A layout is interesting when:
   - the mirror games are **balanced** (roughly 4–4 over 8 games; avoid
     7–1 sweeps and move-limit draws),
   - the **structure is distinct** from the existing set — diagonal sweeps,
     wall pairs, corner pairs, center clusters, deep-corner marches all
     play differently,
   - the set as a whole spans a **range of pace**: most-open (20+ moves),
     mid, and one slow positional layout (e.g. `#15`, min bottle distance
     5, the slowest burn).

## The current set

`#00`–`#02` implement the setup variants from `doc/rules.md`; `#03`–`#09`
are alternates. `#10`–`#15` were added through the workflow above:

| # | Character | Opening moves |
|---|-----------|---------------|
| 10 | Diagonal sweep — pieces along the bottom diagonal, long-ranged maneuvering | 23 |
| 11 | Scattered asymmetry — one piece on the home wall, the rest spread out | 22 |
| 12 | Wall pair + straggler — tight pair on the home wall, one advanced piece | 21 |
| 13 | Corner pairs — mirror-image corner pairs, race development | 20 |
| 14 | Center cluster + corner — dense tactical fight mid-board | 19 |
| 15 | Deep-corner march — every piece far from its target, slowest pace | 15 |

## Adding a new position

1. Follow the workflow above and pick the layout.
2. Pack the entry: `/* #NN = P0: */ x0y0, x1y1, x2y2, x3y3 as (x << 4 | y)
   bytes, /* P1: */ the rotated bytes`, and append it to `startPos[]` in
   `core.cpp` (the table is inside `// clang-format off` / `on`).
   `startPosCount` updates automatically.
3. Bump `KNOWN_LAYOUTS` in `tests/pos_gen.cpp` so the generator keeps
   de-duplicating against the new entry.
4. Verify: build the sketch, run `tests/run.sh`, and place the new layout
   through `initBoard` to confirm the cells and opening-move count.