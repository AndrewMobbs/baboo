"""Draws a schematic of whole levels, a design aid (needs Pillow):

    python tools/levels/preview.py OUT_DIR [level ...]     # e.g. 1 2 demo; default 1..6

For each level, OUT_DIR/level<n>.png shows the ground, water, one-way
platforms, the fruit trees' real boughs (from the game's --dump-trees, if
Godot is found: set GODOT or install it where tools/run.sh expects), the
predators with each big cat's home range as a bar under the map, and column
numbers every 10 tiles.
"""

import os
import re
import subprocess
import sys

from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from levelkit import FRUIT_TREES, Map  # noqa: E402

ROOT = os.path.normpath(os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", ".."))
PX = 8          # pixels per tile
TOP_ROW = 8     # rows above this are sky and left out
TILE = 64

COL = {
    'sky': (214, 228, 238), 'forest': (196, 214, 196), 'ground': (150, 118, 80), 'grass': (120, 150, 70),
    'water': (70, 120, 190), 'plat': (110, 80, 50), 'trunk': (90, 64, 40), 'bough': (60, 120, 40),
    'L': (200, 140, 30), 'C': (220, 180, 40), 'E': (230, 110, 20), 'N': (40, 100, 50), 'R': (120, 90, 50),
    'P': (230, 40, 160), 'text': (30, 30, 30), 'prop': (170, 160, 140),
}
NAMES = {'L': 'lion', 'C': 'cheetah', 'E': 'leopard', 'N': 'croc', 'R': 'python', 'P': 'start'}


def godot():
    exe = os.environ.get("GODOT")
    if exe and os.path.exists(exe):
        return exe
    local = os.environ.get("LOCALAPPDATA", "")
    cand = os.path.join(local, "Programs", "godot", "Godot_v4.7.2-stable_win64_console.exe")
    return cand if os.path.exists(cand) else None


def boughs(level):
    exe = godot()
    if not exe:
        return []
    out = subprocess.run([exe, "--headless", "--path", os.path.join(ROOT, "game"), "--fixed-fps", "30",
                          "--quit-after", "3", "--", "--level=%s" % level, "--dump-trees"],
                         capture_output=True, text=True).stdout
    pat = re.compile(r"tree (\d+) bough side (-?\d+) x ([\d.]+)\.\.([\d.]+) .* top y ([\d.]+)")
    return [(float(a), float(b), float(y)) for _, _, a, b, y in pat.findall(out)]


def load(path):
    rows, forest = [], None
    for line in open(path, encoding="utf-8"):
        line = line.rstrip("\n")
        if line.startswith(";"):
            m = re.match(r";\s*forest\s+(\d+)", line)
            if m:
                forest = int(m.group(1))
            continue
        rows.append(line)
    w = max(len(r) for r in rows)
    m = Map(w, len(rows))
    m.g = [list(r.ljust(w, '.')) for r in rows]
    m.forest = forest
    return m


def render(level, out):
    path = os.path.join(ROOT, "game", "levels", "demo.txt" if level == "demo" else "level%s.txt" % level)
    m = load(path)
    rows = m.h - TOP_ROW
    bars = 4 * 10
    img = Image.new("RGB", (m.w * PX, rows * PX + 24 + bars), (255, 255, 255))
    d = ImageDraw.Draw(img)
    Y = lambda r: (r - TOP_ROW) * PX  # noqa: E731
    for c in range(m.w):
        sky = COL['forest'] if m.forest is not None and c >= m.forest else COL['sky']
        d.rectangle([c * PX, 0, c * PX + PX - 1, rows * PX - 1], fill=sky)
        for r in range(TOP_ROW, m.h):
            ch = m.g[r][c]
            box = [c * PX, Y(r), c * PX + PX - 1, Y(r) + PX - 1]
            if ch == 'g':
                d.rectangle(box, fill=(168, 154, 136), outline=(110, 98, 86))
            elif ch == '#':
                d.rectangle(box, fill=COL['grass'] if r == m.surface(c) else COL['ground'])
            elif ch == '~':
                d.rectangle(box, fill=COL['water'])
            elif ch == '=':
                d.rectangle([box[0], box[1], box[2], box[1] + 2], fill=COL['plat'])
            elif ch in 'TOKMbrFfd':
                d.rectangle([box[0] + 2, box[1] + 3, box[2] - 2, box[3]], fill=COL['prop'])
    # trees: trunks from the map, boughs from the game
    for c, r, ch in m.find(''.join(FRUIT_TREES)):
        x = c * PX + PX // 2
        d.line([x, Y(r + 1), x, Y(r + 1) - 3 * PX], fill=COL['trunk'], width=3)
        d.text((x - 3, Y(r + 1) + 2), ch, fill=(255, 255, 255))
    for x0, x1, y in boughs(level):
        yy = (y / TILE - TOP_ROW) * PX
        d.line([x0 / TILE * PX, yy, x1 / TILE * PX, yy], fill=COL['bough'], width=2)
    # predators and the start
    for c, r, ch in m.find('PLCENR'):
        x, y = c * PX + PX // 2, Y(r) + PX // 2
        d.ellipse([x - 5, y - 5, x + 5, y + 5], fill=COL[ch], outline=(0, 0, 0))
        d.text((x - 10, y - 18), NAMES[ch], fill=COL['text'])
    # big cats' ranges
    base = rows * PX + 24
    for i, (c, r, ch) in enumerate(sorted(m.find('LC'), key=lambda t: t[0])):
        lo, hi = m.cat_range(c)
        y = base + (i % 4) * 10
        d.rectangle([lo * PX, y, (hi + 1) * PX - 1, y + 6], fill=COL[ch])
        d.text(((hi + 1) * PX + 4, y - 4), "%s range" % NAMES[ch], fill=COL['text'])
    for c in range(0, m.w, 10):
        d.line([c * PX, rows * PX, c * PX, rows * PX + 6], fill=COL['text'])
        d.text((c * PX + 2, rows * PX + 6), str(c), fill=COL['text'])
    img.save(out)
    return out


def main():
    if len(sys.argv) < 2:
        sys.exit(__doc__)
    out_dir = sys.argv[1]
    os.makedirs(out_dir, exist_ok=True)
    for lv in sys.argv[2:] or [str(n) for n in range(1, 7)]:
        print(render(lv, os.path.join(out_dir, "level%s.png" % lv)))


if __name__ == "__main__":
    main()
