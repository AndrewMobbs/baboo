#!/usr/bin/env bash
# Record frames of the game offscreen (Xvfb) for visual inspection.
#   tools/capture.sh <out_dir> <frames> [game args...]   e.g. tools/capture.sh capture/demo 540 --demo --closeup
set -euo pipefail
out=${1:?out dir}; frames=${2:?frames}; shift 2
root=$(cd "$(dirname "$0")/.." && pwd)
mkdir -p "$out"; out=$(cd "$out" && pwd); rm -f "$out"/*.png "$out"/*.wav
cd "$root/game"
timeout 600 xvfb-run -a -s "-screen 0 1920x1080x24" godot --rendering-driver opengl3 \
  --write-movie "$out/f.png" --fixed-fps 30 --quit-after "$frames" -- "$@" 2>&1 \
  | grep -E "ERROR|SCRIPT|at:" | sort | uniq -c | head -20 || true
rm -f "$out"/*.wav
ls "$out" | wc -l
