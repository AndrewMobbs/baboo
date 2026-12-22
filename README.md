# Baboo

A 2D platformer starring an olive baboon in Tanzania. Godot 4.7 + C++ (GDExtension via godot-cpp).

## Setup

```sh
git submodule update --init
nix develop          # or: nix-shell (both use the nixpkgs pinned in flake.lock)
tools/run.sh         # build the extension and play
tools/run.sh --editor
```

Controls: ←/→ or A/D trot · double-tap and hold a direction to gallop · Space/W/↑ jump (hold for higher) · jump into a ledge to grab it and pull up · jump into a tall wall (or walk into it and press ↑) to climb: ↑/↓ or W/S climb, Space leaps off, pushing away lets go · fruit trees: press ↑ beside the trunk (or leap at it) to climb, climb to the top to pull up into the fork, push away from the trunk to step out onto a bough, ↓ on a bough beside the trunk to climb back down, ↓ further out to drop through the bough · fruit adds to your count and refills the energy bar (galloping drains it; resting refills it slowly) · deep water: swim with ←/→ (slow, and it drains the energy bar; run out and you drown, which restarts the level), no jumping out: swim into the side to climb out (a high bank is climbed like a wall) · Shift fierce display (canine yawn, eyebrow flash, ground slap: a quarter of the energy bar, then a short cool-off) · R respawn. Gamepad (Xbox layout): left stick / D-pad to move (up/down to climb, down on a bough to drop), hold RB to gallop (double-tap works too), Y (or A) jump, X fierce display, Back respawn (back to the last ground, with full energy).

## Layout

| Path | What |
| --- | --- |
| `src/` | C++ game code: `baboon` (physics/input), `baboon_rig` (procedural animation + drawing), `big_cat` / `cat_rig` (shared big-cat body and procedural drawing), `spotted_cat_rig` (head, neck and legs of the cats without a mane), `lion` / `lion_rig`, `cheetah` / `cheetah_rig`, `leopard` / `leopard_rig`, `crocodile` / `croc_rig`, `rock_python` / `python_rig` (enemies), `rig_util` (shared rig maths and drawing), `pose_table` (movements described as a table: which part moves how far in which state, in time with the stride; the cats' is in `cat_rig.cpp`), `canvas_mesh` (static art baked into one mesh, one draw call), `python_bot` / `cheetah_bot` / `croc_bot` (play the python puzzle, the cheetah and falling in with a crocodile, to tune them), `level` (map loader, terrain, parallax), `rock_art` (kopjes: jointed granite boulders), `water` (river drawing: surface, ripples, splashes), `follow_camera`, `game` (root) |
| `game/` | Godot project. `levels/*.txt` are ASCII maps (legend at the top of each file) |
| `tools/gen_tiles.py` | Generates the terrain atlas `game/assets/tiles/terrain.png` |
| `tools/gen_svg.py` | Generates all scenery/prop SVGs in `game/assets/{props,bg}` |
| `tools/capture.sh` | Records frames offscreen (`tools/capture.sh capture/x 300 --demo --closeup`) |
| `tools/levels/` | Level builder and checker (`build_levels.py`, `levelkit.py`) and whole-level schematics (`preview.py`) |

The baboon has no sprite sheets: it is drawn and animated procedurally every frame (distance-driven gait that blends a diagonal-pair trot into a bounding gallop, IK limbs, spring-simulated tail/head, squash & stretch, idle sitting, blinking).

## Levels

A level ends when all its fruit is gathered: a banner says so, and Space moves on to the next level (`levels/level<n>.txt`), or back to level 1 after the last. The game has six levels. Each brings in one new predator or kind of ground, and the toughest threat in a level is toward its far end:

1. *First fruit*: savannah, no predators, no water.
2. *Across the streams*: rivers, and a lion.
3. *The long grass*: the cheetah plain.
4. *Crocodile river*: crocodiles, an island and a log crossing.
5. *The forest edge*: the forest and rock pythons.
6. *Kopjes and rivers*: the great river crossed on boughs, and the leopard.

See [docs/design/levels.md](docs/design/levels.md) for the design and for puzzle ideas.

The **demo level** (`levels/demo.txt`, *Savannah into forest*) is for development: it shows every feature in one map. Load it with `--level=demo`. The showcase and scripted-demo arguments below start on it by default, and the columns and positions they mention are its own. Finishing it leads into level 1.

A level can have any number of each predator, each hunting its own stretch of ground. The levels are built by `tools/levels/build_levels.py` from a recipe for each level. Edit the recipe, then rerun it; it checks each level before writing it. `tools/levels/preview.py` draws a whole-level schematic. Tree shapes are seeded by map cell, so moving a fruit tree changes its boughs: use `--dump-trees` to see where they reach.

The design aids in this section are only for testing, not for play. Arguments for level design and testing:
- `--level=<n>`: start on level n; `--level=demo` for the demo level.
- `--fruit-test[=<n>]`: take all but the n fruit nearest the start (default 1; 0 ends the level at once).
- `--dump-trees`: print each climbable tree's boughs.
- `--at=<x>,<y>`: start the baboon at a pixel position.
- `--player-log`: print the baboon's position and state.
- `--demo=bough --jump-at=<s>`: trot right and jump at that time. For example, `--level=6 --at=8080,1420 --demo=bough --jump-at=0.9` crosses the great river.
- `--demo=cross --hold=<s> --jump-at=<s>,<s>..`: trot right (gallop with `--gallop`) for that long, jumping at each time, to test a crossing. For example, `--level=4 --start=98 --no-lions --demo=cross --gallop --jump-at=1.0,2.35 --hold=3.4` crosses the island.

Game args after `--`: `--demo` (scripted input: trot, gallop, jumps), `--demo=climb` (use with `--start=294`: climb the end wall), `--demo=ledge` (use with `--start=38` for a step, `--start=86` for a one-way platform), `--demo=edge` (use with `--start=53`: stop overhanging a drop), `--demo=swim` (use with `--start=53`: trot into the river, swim across and climb out), `--demo=swim-sink` (use with `--start=53`: tread water until the energy runs out and drown, which restarts the level), `--demo=tree` (use with `--start=20`: climb a sycamore fig), `--demo=tall` (use with `--start=209`: climb a tall Ficus sur and hop up its crown), `--demo=leap` (use with `--start=17`), `--closeup` (zoomed camera), `--zoom=<z>` (e.g. 0.5 to see whole trees), `--start=<column>`, `--demo=display` (fierce displays until the energy runs out), `--demo=lion` (use with `--start=62`: walk into the lion's range and get caught), `--demo=lion-tree` (use with `--start=62`: climb the jackalberry and wait the lion out), `--lion[=<column>]` (a lion looping through every gait and pose, instead of the level's hunting lions), `--lion-pace[=<column>]` (a lion pacing back and forth, ignoring the baboon), `--lion-turn[=<column>]` (a lion turning round over and over, on the spot and then walking; also `--cheetah-turn`, `--leopard-turn`; add `--time-scale 0.2` before the `--` for slow motion), `--no-lions`, `--lion-log` (print the hunting lions' state changes), `--watch=lion` (camera on the lion), `--demo=cheetah-scare` / `cheetah-early` / `cheetah-late` / `cheetah-run` / `cheetah-return` / `cheetah-respawn` (use with `--start=140`: walk onto the plain, keep walking at the cheetah and display when it rears up / display while it's still stalking / once it's sprinting, or try to outrun it; or scare it off, then trot on for `--hold` seconds and wait for it to come back / respawn and find it back), `--demo=cheetah-bot` (use with `--level=3 --start=130 --no-lions`: a bot with human reactions meets the cheetah over and over and reports how often it scares it off unhurt; `--bot-style=bold|charge|judge|wary|stand|early|stalked`, `--bot-react=<seconds>`, `--bot-trials=<n>`; run it with `--headless --fixed-fps 60`), `--cheetah-tune=<name>:<value>,..` (try other cheetah tuning values), `--cheetah[=<column>]` (a cheetah looping through every gait and pose, instead of the level's hunting cheetah), `--no-cheetahs`, `--cheetah-log` (print the cheetah's state changes), `--watch=cheetah` (camera on the cheetah), `--demo=leopard` / `leopard-display` / `leopard-bough` (use with `--start=262`: walk up to the leopard's tree and get caught / display as it charges and gallop off / start out on a bough of its tree beyond its reach), `--leopard[=<column>]` (a leopard looping through its gaits and poses, instead of the level's leopard), `--no-leopards`, `--leopard-log` (print the leopard's state changes), `--watch=leopard` (camera on the leopard), `--demo=croc-bank` / `croc-swim` / `croc-escape` (use with `--start=190`: stand at the river's edge and get lunged at / jump into the river and dawdle (death roll) / jump in short and swim hard for the far bank), `--demo=croc-bot` (use with `--level=4 --no-lions`: a bot with human reactions falls into a crocodile's river over and over and reports how often it gets out; `--bot-croc=<n>`, `--bot-style=on|near|away|dodge|dither|paddle|cross`, `--bot-react=<seconds>`, `--bot-trials=<n>`; run it with `--headless --fixed-fps 60`), `--croc-tune=<name>:<value>,..` (try other crocodile tuning values), `--croc[=<column>]` (a crocodile looping through its behaviours, in the river at that column; default the forest river), `--croc-roll` (a crocodile held up out of the water, rolling slowly), `--no-crocs`, `--croc-log` (print the crocodiles' state changes), `--watch=croc` (camera on the crocodile), `--demo=python` / `python-bait` (use with `--at=13640,1500`: from the fork under the level 1 python, leap up onto its bough and get bitten / edge in, skip back at its tell so the strike falls short, then go up while it gathers itself), `--demo=python-bot` (a bot with human reactions baits a python over and over and reports how often it gets the fruit unhurt; run it with `--headless --fixed-fps 60`), `--python[=<column>]` (a rock python on the bough nearest that column, looping through its behaviours), `--no-pythons`, `--python-log` (print the pythons' state changes), `--watch=python` (camera on the python), `--hurt-test` (a hit every 2 s, to check the health bar; the fifth restarts the level).

## Builds

```sh
scons                                                     # Linux debug
scons platform=windows use_mingw=yes use_llvm=yes         # Windows debug (LLVM-MinGW, no extra DLLs)
scons target=template_release [platform=windows ...]      # release libs
cd game && godot --headless --export-release Linux ../build/linux/baboo.x86_64
cd game && godot --headless --export-release Windows ../build/windows/baboo.exe
```

Known: Linux release libs are built against Nix's glibc (currently needs glibc ≥ 2.43); for distribution they'll need building against an older glibc.

## Fruit trees

Climbable trees are generated procedurally from a seed per map cell (`Y` sycamore fig *Ficus sycomorus*, `J` jackalberry *Diospyros mespiliformis*, `S` Cape fig *Ficus sur*, `A` tamarind *Tamarindus indica*): trunk, fork, low boughs, a ladder of crown tiers, foliage and oversized fruit all vary per tree. The species are among the commonest fruit in olive baboon diets in the field data of Kunz (2009, Comoé NP) and other West/East African studies. Boughs are one-way platforms; the trunk isn't solid, so walking past a tree passes it.
