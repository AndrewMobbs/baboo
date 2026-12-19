# Baboo

A 2D platformer starring an olive baboon in Tanzania. Godot 4.7 + C++ (GDExtension via godot-cpp).

## Setup

```sh
git submodule update --init
nix develop          # or: nix-shell (both use the nixpkgs pinned in flake.lock)
tools/run.sh         # build the extension and play
tools/run.sh --editor
```

Controls: ←/→ or A/D trot · double-tap and hold a direction to gallop · Space/W/↑ jump (hold for higher) · jump into a ledge to grab it and pull up · jump into a tall wall (or walk into it and press ↑) to climb: ↑/↓ or W/S climb, Space leaps off, pushing away lets go · R respawn. Gamepad: left stick / D-pad (double-tap to gallop, up/down to climb), A jump.

## Layout

| Path | What |
| --- | --- |
| `src/` | C++ game code: `baboon` (physics/input), `baboon_rig` (procedural animation + drawing), `level` (map loader, terrain, parallax), `follow_camera`, `game` (root) |
| `game/` | Godot project. `levels/*.txt` are ASCII maps (legend at the top of each file) |
| `tools/gen_tiles.py` | Generates the terrain atlas `game/assets/tiles/terrain.png` |
| `tools/gen_svg.py` | Generates all scenery/prop SVGs in `game/assets/{props,bg}` |
| `tools/capture.sh` | Records frames offscreen (`tools/capture.sh capture/x 300 --demo --closeup`) |

The baboon has no sprite sheets: it is drawn and animated procedurally every frame (distance-driven gait that blends a diagonal-pair trot into a bounding gallop, IK limbs, spring-simulated tail/head, squash & stretch, idle sitting, blinking).

Game args after `--`: `--demo` (scripted input: trot, gallop, jumps), `--demo=climb` (use with `--start=222`: climb the end wall), `--demo=ledge` (use with `--start=38` for a step, `--start=86` for a one-way platform), `--demo=edge` (use with `--start=53`: stop overhanging a drop), `--closeup` (zoomed camera), `--start=<column>`.

## Builds

```sh
scons                                                     # Linux debug
scons platform=windows use_mingw=yes use_llvm=yes         # Windows debug (LLVM-MinGW, no extra DLLs)
scons target=template_release [platform=windows ...]      # release libs
cd game && godot --headless --export-release Linux ../build/linux/baboo.x86_64
cd game && godot --headless --export-release Windows ../build/windows/baboo.exe
```

Known: Linux release libs are built against Nix's glibc (currently needs glibc ≥ 2.43); for distribution they'll need building against an older glibc.
