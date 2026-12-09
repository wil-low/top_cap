# Top Cap

> *As freezing winter winds blow outside, you relax in a cozy chair at your favorite local pub along with your friends. There is nothing to do besides enjoy each other's company and come up with games using whatever can be found nearby. One friend found some empty bottles, caps, and an old game board in a corner. Before you both know it, a game idea has come to you where the goal is simple: the player who moves their cap into their opponent's bottle will win. However, getting there can be tricky because each cap affects how the other caps move. The path to victory is an elusive puzzle — can you out-wit your opponent and become the **Top Cap**?*

---

## Components

- **1 Board** — 6×6 grid, with opposite corner "bottle" spaces in cream and blue (`c` and `b` on the diagrams)
- **8 Bottle Caps** — 4 Cream (`C`) and 4 Blue (`B`)

## Setup

1. Place the board between the players so that a bottle in a corner points towards each player.
2. Place the 8 Bottle Caps onto the locations shown below, so that the caps sit closest to the corner bottle of the matching color.

```
--B--b
---B--
C---B-
-C---B
--C---
c--C--
```

3. Each player controls the Bottle Caps of the color that is **closest to them** at the start of the game.

## Gameplay

Players alternate turns, and on each turn a player must **move one of their Bottle Caps**.

### Player Turn

During each turn, a player must move one of their Bottle Caps by following these steps:

1. **Select** one Bottle Cap of the player's color.
2. **Count** the number of Bottle Caps on all orthogonally and diagonally adjacent spaces around the selected cap. Caps of *both* colors count towards this total.
3. **Move** the selected cap orthogonally or diagonally, in a straight line, a number of spaces that *exactly* matches the count from Step 2.

This movement must stay within the grid, and cannot land on or pass over either:

- any other Bottle Cap of either color, **or**
- the corner bottle space that matches that player's own color.

4. Once a Bottle Cap has been moved, the other player takes their turn.

### Victory & Defeat

- 🏆 **Win** — A player wins *immediately* if they move a Bottle Cap onto the corner bottle space that matches their **opponent's** color.
- 💥 **Defeat** — A player loses *immediately* if they have no legal movement options for any of their Bottle Caps when it is their turn.

---

## Setup Variants

The game offers 16 starting layouts (numbers `00`–`15` on the setup screen).
After your first game, try some of them! The three classic variants are
diagrammed below (layout `#00`–`#02`); see
[start_positions.md](start_positions.md) for how the full set was designed.

**Variant 1**

```
-----b
--BBBB
------
------
CCCC--
c-----
```

**Variant 2**

```
-----b
----BB
BB----
----CC
CC----
c-----
```

**Variant 3**

```
---B-b
---B--
----BB
CC----
--C---
c-C---
```
