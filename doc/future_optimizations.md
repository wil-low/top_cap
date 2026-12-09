# Future Optimizations

Ideas considered but **not implemented** — there is room for both code and
stack on the Uno, so these are notes for later, not to-dos.

## Cell::distance / Cell::dir need not live on every cell

`Cell` is 2 bytes (`player : 4`, `distance : 4`, `dir`), so `GameState` is
73 B and every `aiMinimax` frame clones ~75 B on the stack.

`distance` (adjacent-cap count) and `dir` (legality bitmask) are **pure
derived cache**:

- **Written only by `updateValidMoves()`** (core.cpp), which rescans all 36
  cells after every move for *both* players' pieces. The data is stale the
  instant the board changes.
- **Read only for the current player's pieces**: `movePiece()` validation,
  UI selection/direction-cycling/arrow rendering. The opponent's copy is
  never used.

Keeping them buys O(1) move validation in the input handler and AI root
instead of an 8-direction scan + path check at those few call sites.
Dropping them would make `Cell` 1 B → `GameState` 37 B, roughly halving the
per-node clone cost in the search — the only genuinely hot path.

Options if it ever matters (e.g. deeper search on slower hardware):

1. **Middle ground:** keep the fields but fill them only for
   `curPlayer`'s pieces in `updateValidMoves()` — halves the scan work
   without changing the layout.
2. **Full removal:** drop `distance`/`dir` from `Cell` and add a helper
   computing dir + distance on the stack for a queried cell. The board scan
   in `updateValidMoves()` must stay (it builds `validMoves`), so only
   `movePiece`/UI pay a small recompute.

Decision for now: keep as-is — 73 B of state and the stack headroom are fine
on the Uno, and the cache keeps the UI layer simple.