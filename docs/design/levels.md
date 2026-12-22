# Levels: design choices

The game is six levels long. Each level teaches one new thing, and earlier
lessons come back in later levels. The demo level (`levels/demo.txt`, loaded
with `--level=demo`) is a development level, not part of the game: it shows
every feature in one map, and the showcase and scripted-demo arguments use it.

## Principles

- **One new threat per level.** A new predator appears on its own, on ground
  that shows how to deal with it. After that it can come back with others.
- **Start easy, end hard.** Within a level, the new or toughest threat is
  toward the far end. The start is always a safe warm-up: no predator's range
  includes the start, and the level checker enforces this.
- **Every predator has an answer in the landscape.**
  - Lions: a tree to climb, a river (cats don't swim), or a cliff more than
    two tiles high (too steep for a cat).
  - Cheetahs: none. That's the point: stand and display.
  - Crocodiles: jump cleanly, and don't stand at the edge.
  - Pythons: watch for the tell.
  - Leopards: gallop away, or go out on a bough too thin for them.
- **Trees come in one species at a time.**

  | Species | Introduced | Climb |
  | --- | --- | --- |
  | Sycamore fig | level 1 | low fork, broad boughs |
  | Tamarind | level 1 | one low bough, then the trunk |
  | Jackalberry | level 2 | tall, with high boughs: the lion escape |
  | Ficus sur | level 5 | forest giant, the python's perch |

- **Gaps grow with the player's skill.**
  - Up to 4 tiles: a trotting jump.
  - 5–8 tiles: a galloping jump.
  - Wider: a crossing that needs something else, such as boughs or a log.

  The checker classes each gap by these limits. The limits come from the
  baboon's tuning in `src/baboon.h`.
- **Fruit grows steadily.** Every fruit must be gathered to finish a level,
  so the counts climb with the level: 31, 52, 60, 67, 83, 78. Level 6 has
  fewer trees but harder ground.

## Kopjes (granite)

A kopje is a granite outcrop: a mass of bedrock split along its joints, whose
blocks have weathered round, with plants in the cracks. It isn't a block of
earth, and it isn't a heap of separate round stones either.
- In a map, a kopje's cells are `g`: solid like `#` soil. In a level recipe,
  use `m.kopje(c0, c1, top)`.
- They're drawn, not tiled (`src/rock_art.*`), to hide the grid:
  - The rock is made the way photographs of kopjes in the Serengeti and
    Matobo show it. The mass is split along near-level beds and steep cross
    joints, the blocks' corners are rounded (broadly at the crown, less at the
    foot), and one smooth warp bends the whole outcrop. So neighbours fit, and
    every boulder rests on the ones below. Overlapping whole ellipses never
    look supported, however they're shaded.
  - Boulders are few and big, and many run the full height. Many blocks of
    one size, or beds that line up, look like a dry-stone wall.
  - Shade follows contact: only crowns open to the sky are lit, and a boulder
    shadows the top of the one it rests on. Rain streaks run down the faces.
  - The solid cells are the front rock. Its crowns sit on the surfaces you
    can stand on, so where you can stand still reads.
  - Behind it is a darker mound, domed over the outcrop. It falls away no
    steeper than ~56° from every surface you can stand on, so the corners of
    steps fill and the sides become sloping flanks. A flank stops at a river
    bank.
  - A `K` on granite is a tor: a stack of two or three storeys behind the mound.
  - Plants grow where they do on real kopjes: grass around the foot, a
    thicket and sometimes a candelabra euphorbia at each end, a bush or aloe
    in each step's corner, and tufts and aloes in the cracks.
- The collision is still the cells. A flank is scenery the baboon walks in
  front of; the climbable face is at the edge of the top.

## The six levels

| # | Title | New | Also | Fruit trees |
| --- | --- | --- | --- | --- |
| 1 | First fruit | walking, jumping, climbing, galloping | – | Y Y A |
| 2 | Across the streams | rivers (2, 3, 4 then 6 tiles); the lion | – | Y A J Y Y |
| 3 | The long grass | the cheetah (fierce display) | lion, rivers | Y A J Y A Y |
| 4 | Crocodile river | crocodiles; the island; the log | 2 lions | Y A Y J A Y J |
| 5 | The forest edge | the forest; Ficus sur; the rock python (2) | lion, crocs | Y A J Y S S S |
| 6 | Kopjes and rivers | the leopard; the great river | lion, cheetah, crocs, python | A J Y Y A S J |

1. **First fruit** (150 columns). Open savannah with no predators and no
   water. A fig by the start, then:
   - a one-tile rise to hop up;
   - a two-tile step, where you jump and grab the edge, with a second fig on top;
   - a long open run to try the gallop;
   - a shallow dip;
   - a tamarind to finish.
2. **Across the streams** (186). The rivers widen: 2, 3, then 4 tiles.
   Swimming is the fallback for a missed jump. Next comes the first
   predator: a lion on a meadow between the 4-tile river and a kopje.
   - Its range is the meadow, so the start is far out of it.
   - The jackalberry in the meadow is a tree to wait it out in.
   - The kopje is three tiles high, too steep for the lion, and has a fig on top.
   - The last fruit is over a 6-tile river: a galloping jump, or a short,
     costly swim.
3. **The long grass** (234). A lion first, on ground bounded by two rivers,
   with a jackalberry in its range. Then a low kopje and a tamarind, the last
   fruit before the plain. The plain is 80 tiles of grass with nothing to
   climb and no pit. Its cheetah lies near the far end, between you and the
   last fig. You can't outrun it, so walk at it and display.
4. **Crocodile river** (180). A croc-free river first, as a reminder. The
   first crocodile is in a 6-tile river, a gallop you already know: the lesson
   is not to stand at the edge. Every croc river is at least 6 tiles wide:
   the head is 3 tiles long, and looks crammed into anything less.
   - A lion's meadow ends at another, a gallop with the lion behind you.
   - **The island:** a tamarind on an 8-tile island between two 6-tile croc
     channels. Gather its fruit, then take a run-up and gallop off.
   - **The log:** a fallen log lies across a 10-tile croc river, too wide to
     jump. The crocodile gets under anyone who dawdles on it and bursts up
     (a new crocodile behaviour), so cross it briskly.
   - A second lion has the far bank, with a jackalberry to escape into.
5. **The forest edge** (252, forest from column 126). In the savannah half:
   - a lion, with a jackalberry in its range;
   - a three-tile kopje that ends its range, with a croc river below the far side.

   The first Ficus sur in the forest has no python, so you can learn the
   tall climb safely. The second has a rock python on a long bough, half
   way up. A third, deeper in, has another. Between them:
   - a raised bank with a ledge;
   - a 6-tile croc river (gallop);
   - one-way platforms.
6. **Kopjes and rivers** (300, forest from column 207). This was level 2,
   with one change: the leopard on the kopje at the start is gone. The
   kopje is now a quiet climb to open the level. The rest follows:
   - a lion between two rivers;
   - **the great river:** 11 tiles with a crocodile, crossed on the boughs
     of the fig and tamarind leaning over it;
   - the cheetah plain;
   - the forest, with a python in its first Ficus sur;
   - a croc river;
   - and, near the end, **the leopard**, lying up in a jackalberry.

Level 6 introduces the leopard and is the hardest level, as the main
predator should be. If later levels are added, they can bring more leopards
and mixed packs.

## Puzzles

Puzzles that work with today's mechanics:

| Puzzle | Built from | Where |
| --- | --- | --- |
| The great river | boughs of two trees leaning over a too-wide river | 6 |
| The island | a fruit tree between two croc channels; jump in, gather, jump out | 4 |
| The log | a too-wide croc river with a log across it; don't dawdle | 4 |
| The kopje refuge | a cliff over two tiles ends a cat's range; climb it | 2, 5 |
| The plain | no refuge at all: display | 3, 6 |
| The python's tree | the fruit is on the python's tree; bait the strike, then go up | 5, 6 |

New mechanics to consider. None of these are built yet. Each is grounded in
baboon life and would make a new kind of puzzle:

- **Drifting logs.** A log floats along a river, a moving platform. It's a
  timed crossing, and the croc might follow it.
- **Hanging vines (lianas).** The forest's vines are scenery now. Swinging
  on them would cross a forest river: grab, swing, and release at the top of
  the arc. This one would suit level 5 or a later forest level.
- **Bending boughs.** A thin bough dips under the baboon's weight. It lowers
  you to fruit, or across a gap, then springs back. Leopards are too heavy
  for it, which matches the "out of reach on a thin bough" escape.
- **Alarm calls from other animals.** Vervets or impala call when a predator
  is near, hinting at a hidden leopard or python before you see it. Baboons
  really do listen to vervet alarm calls.
- **A rising river.** A flash flood after rain: the river widens and
  deepens over the level, closing crossings behind you.
- **The troop.** A baby baboon rides on your back, and a hit makes you
  drop it. Or troop members follow you and bark when they spot predators.
  This is a big feature.
- **Kopje caves and overhangs.** Low ceilings a cat can't follow you
  under. This one is cheap: it's just terrain plus the cats' ranges.
- **Thorny acacias.** Climbable but costly: they cost health or energy.
  A risky shortcut.
- **Dusk.** A darker level where leopards hunt beyond their trees.

The best next pick is probably vines or bending boughs. Each opens a whole
family of crossings, and both fit the forest levels where puzzles are thin.

## Tools

- `tools/levels/build_levels.py [n ...]` builds `game/levels/level<n>.txt`
  from a recipe for each level. Edit the recipe, not the map.
  - It checks each level before writing it. The start must be on solid
    ground, outside every cat's range, and each marker must be where the game
    expects it.
  - It prints each gap and how it's crossed, the big cats' ranges and the
    trees in them, and the predators in order of distance from the start.
- `tools/levels/levelkit.py` holds the building primitives and the checks.
  The jump limits and the cat-range rule mirror the C++. Keep them in step
  if the tuning changes.
- `tools/levels/preview.py OUT_DIR [n ...]` draws a schematic of each whole
  level: terrain, water, logs, the real boughs from the game's
  `--dump-trees`, the predators, and the cats' ranges.
- In-game:
  - `--dump-trees` lists the boughs.
  - `--level=<n>` with `--start=<column>` puts you anywhere.
  - `--demo=cross --hold=<s> --jump-at=<s>,<s>..` with `--player-log`
    scripts a crossing to test it. For example, `--level=4 --start=98
    --no-lions --demo=cross --gallop --jump-at=1.0,2.35 --hold=3.4` crosses the island.

Tree shapes are seeded by their map cell. Moving a fruit tree changes its
boughs, so re-check any crossing or python perch that depends on them.
