# Start Positions

How the start layouts in `startPos[]` (`src/gamebuino/top_cap/core.cpp`)
are chosen, and how to add new ones.

The setup screen shows the layout number (two digits, `00`–`31`) with an
8×8 preview; the number is the index into `startPos[]`, and
`startPosCount` (= `sizeof(startPos) / 4`) bounds the selector. Each entry
is 4 bytes: P0's pieces only (one byte per piece, packing the (x, y)
coordinate into nibbles, `x << 4 | y`); P1's pieces are the 180-degree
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

## Measured balance

Balance is measured by mirror games at two levels (512 games L4 + 512 L2,
200-move limit) and reported as the share of games won by the first mover
(P0); a game that reaches the move limit is counted separately as
`move-limit`.

Two measurement caveats worth knowing:

- `pos_eval` is deterministic, and the AI noise stream simply continues from
  game to game **within one process** — so a layout is sampled from a
  different window of the stream in a multi-layout run than in a
  single-layout run. A measured share therefore wanders by about ±3 %
  between runs: differences below that are not resolvable, so do not chase a
  number closer to 50 % than that (the set currently spans 46–56 %).
- Short samples are misleading: `#06`–`#09` looked 12/20-skewed over 32
  games and sit at 50–53 % over 1024, and a layout measured 64/64 over 128
  games turned out at 42 % over 1024.

## Picking interesting positions

Enumeration alone yields thousands of qualifying layouts (5050 at the time
of writing); most of them play alike. The workflow that produced
`#10`–`#31` (and the `#06`–`#09` replacements):

1. **Enumerate**: build `tests/pos_gen.cpp` and pipe its output to a file
   (see the file header for the build line).
2. **Sample the open end**: sort candidates by opening-move count and take
   a spread (e.g. every ~40th of the 120 most open) — openness is cheap to
   compute and correlates with play variety.
3. **Evaluate with mirror games**: build `tests/pos_eval.cpp`, feed it the
   sampled layouts as `x0 y0 x1 y1 x2 y2 x3 y3` lines, and play N mirror
   games per layout (e.g. `./pos_eval 4 16 200`), at two levels (L4 and
   L2) so one tactical sample balances the other's tactical swings. Use
   **512 games per level** for the final decision — short samples are
   misleading (see the caveats above), and shares inside ±3 % of 50 % are
   not resolvable at any practical sample size.
   Convert pos_gen output to cell lines with a small script, e.g.:

   ```sh
   python3 - <<'EOF'
   import re
   for line in open('layouts.txt'):
       if '/* #NN: */' not in line:
           continue
       cells = [int(x, 16) for x in re.findall(r'0x[0-9A-Fa-f]+', line)]
       print(' '.join(f'{(b >> 4) & 15} {b & 15}' for b in cells))
   EOF
   ```

   (adjust the regexes if the pos_gen output format changes).
4. **Keep the interesting ones**. A layout is interesting when:
   - the mirror games are **balanced**: first-mover share within 50 ± 4 %
     over 1024 games (the games never end in a draw — the side left without
     a legal move loses — so pos_eval's `draw=` counts games that hit the
     move limit, i.e. repeating-move shuffles; keep at most 1–2 per 1024);
   - the **structure is distinct** from the existing set. Canonicalise the
     full 8-piece pattern under the 8 symmetries of the board (rotations
     and reflections) and require at least 4 differing cells against every
     kept layout — a coarse feature signature scores mirror images as
     identical and misses near-duplicates;
   - the set as a whole spans a **range of pace**: most-open (20+ moves),
     mid, and one slow positional layout (e.g. `#15`, min bottle distance
     5, the slowest burn).

   The first mover has a structural tempo edge, so 50 % is the target; the
   set is not tuned below the ±3 % measurement noise.

## The current set

`#00`–`#02` implement the setup variants from `doc/rules.md`; `#03`–`#09`
are alternates. `#10`–`#31` were added through the workflow above, and
`#04`, `#06`–`#09`, `#11`, `#12`, `#15`, `#21`, `#26`, `#30` were re-picked
with it: the measured share of every re-picked layout now sits within
46–53 % over 1024 games (the old ones spread 45–55 %).

Measured balance of the current table (512 L4 + 512 L2 mirror games):

| # | opening moves | P0 share | move-limit games |
|---|---------------|----------|------------------|
| `00` | 14 | 54 % | 0 |
| `01` | 15 | 48 % | 0 |
| `02` | 20 | 51 % | 0 |
| `03` | 14 | 56 % | 1 |
| `04` | 15 | 52 % | 0 |
| `05` | 15 | 49 % | 0 |
| `06` | 16 | 50 % | 0 |
| `07` | 17 | 51 % | 1 |
| `08` | 21 | 52 % | 0 |
| `09` | 22 | 53 % | 0 |
| `10` | 23 | 48 % | 0 |
| `11` | 22 | 46 % | 0 |
| `12` | 22 | 48 % | 1 |
| `13` | 20 | 49 % | 0 |
| `14` | 19 | 48 % | 0 |
| `15` | 15 | 52 % | 0 |
| `16` | 27 | 48 % | 1 |
| `17` | 25 | 53 % | 0 |
| `18` | 24 | 51 % | 0 |
| `19` | 24 | 55 % | 0 |
| `20` | 23 | 55 % | 1 |
| `21` | 21 | 51 % | 0 |
| `22` | 21 | 50 % | 1 |
| `23` | 19 | 55 % | 0 |
| `24` | 19 | 52 % | 0 |
| `25` | 19 | 53 % | 0 |
| `26` | 17 | 51 % | 0 |
| `27` | 18 | 53 % | 0 |
| `28` | 17 | 54 % | 0 |
| `29` | 16 | 54 % | 0 |
| `30` | 15 | 46 % | 0 |
| `31` | 15 | 46 % | 0 |

The `#03`–`#09` alternates (`#00`–`#02` are diagrammed in `doc/rules.md`):

| # | Character | Opening moves |
|---|-----------|---------------|
| 03 | Wall pair + forward pair | 14 |
| 04 | Wall pair + advanced pair, wide open middle | 15 |
| 05 | Home file of three + escort | 15 |
| 06 | Bent diagonal — the classic diagonal with the tail kinked inward | 16 |
| 07 | Home pair + centre pair | 17 |
| 08 | Left-file pair + top pair (corner cluster) | 21 |
| 09 | Centre pair + opposite corners | 22 |

The `#10`–`#31` characters:

| # | Character | Opening moves |
|---|-----------|---------------|
| 10 | Diagonal sweep — pieces along the bottom diagonal, long-ranged maneuvering | 23 |
| 11 | Off-centre cluster + advanced pair — open maneuvering | 22 |
| 12 | Paired flanks + centre outpost — symmetric pressure | 22 |
| 13 | Corner pairs — mirror-image corner pairs, race development | 20 |
| 14 | Center cluster + corner — dense tactical fight mid-board | 19 |
| 15 | Corner cluster + forward spear — slowest pace | 15 |
| 16 | Open kite — central pair plus home-wall pair, widest tactics | 27 |
| 17 | Home-wall column + wedge — the three home pieces interlock | 25 |
| 18 | Home-wall ramp — stacked wall pieces, front and rear reserves | 24 |
| 19 | Left-wall clump + outposts — wall fight with far flanks | 24 |
| 20 | Long diagonal march — staggered ladder toward the rival bottle | 23 |
| 21 | Home-corner anchor + loose diagonal ladder | 21 |
| 22 | Right-rail chain — pieces on the right wall, column play | 21 |
| 23 | Far-corner dashes — advanced corner piece, open middle | 19 |
| 24 | Home column screen — wall of three shielding a deep flank piece | 19 |
| 25 | Split pawns — two pairs on opposite walls, wide maneuvering | 19 |
| 26 | Top pair + twin pawns in the left channel | 17 |
| 27 | Top pair + bottom pair — separated pairs, slow burn | 18 |
| 28 | Long-range ladder — loose chain crossing the board | 17 |
| 29 | Rear guard + double advance — deep defender, two advanced pawns | 16 |
| 30 | Staircase column — slow and positional | 15 |
| 31 | Zigzag screen — stepped pieces blocking the diagonal, slow game | 15 |

## Adding a new position

1. Follow the workflow above and pick the layout.
2. Pack the entry: `/* #NN: */` followed by P0's four piece bytes
   (`x << 4 | y`), and append it to `startPos[]` in
   `core.cpp` (the table is inside `// clang-format off` / `on`).
   `startPosCount` updates automatically.
3. Bump `KNOWN_LAYOUTS` in `tests/pos_gen.cpp` so the generator keeps
   de-duplicating against the new entry.
4. Verify: build the sketch, run `tests/run.sh`, and place the new layout
   through `initBoard` to confirm the cells and opening-move count.
5. Measure balance with 512 L4 + 512 L2 mirror games; keep the layout when
   the first-mover share is within 50 ± 4 % and at most 1–2 games per 1024
   hit the move limit. Replacing an existing entry keeps
   `KNOWN_LAYOUTS` unchanged (the pool count only swaps).