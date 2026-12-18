#!/usr/bin/env bash
# Build the GDExtension (debug) and launch the game. Pass --editor to open the Godot editor instead.
set -euo pipefail
cd "$(dirname "$0")/.."
scons -j"$(nproc)"
if [ ! -d game/.godot/imported ]; then (cd game && godot --headless --import >/dev/null 2>&1 || true); fi
if [ "${1:-}" = "--editor" ]; then shift; exec godot -e --path game "$@"; fi
exec godot --path game "$@"
