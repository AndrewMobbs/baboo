"""Level-building kit for Baboo's ASCII maps (game/levels/*.txt).

A level is built in code from a few primitives (ground, steps, rivers, props,
markers), then checked against the game's movement rules before it is written:

    m = Map(160, title="First fruit")
    m.put(4, 'P'); m.put(20, 'Y'); m.river(40, 43)
    m.write("game/levels/level1.txt")

The checks mirror the C++ (keep them in step if the game's tuning changes):
- the start stands on solid ground with room above it;
- every marker sits where the game expects it (cats on ground, crocodiles over
  water, leopards and pythons near a climbable tree);
- a crocodile's river is wide enough for it;
- each gap is classed by what crosses it: a trotting jump, a galloping jump,
  or neither (boughs, swimming or a puzzle);
- each big cat's home range is worked out as BigCat::set_home does, so you can
  see which trees, pits and cliffs a player can use to escape it.
"""

import math
import os
import sys

TILE = 64
GROUND = '#g'  # solid: soil, granite
G = 29  # default ground row: rows G.. are solid, things stand on row G-1

# --- the baboon's reach (src/baboon.h) ---
GRAVITY = 2300.0
FALL_MULT = 1.35
TROT, GALLOP = 320.0, 600.0
TROT_JUMP_H, GALLOP_JUMP_H = 225.0, 200.0
GALLOP_AIR_MULT = 0.92
LEDGE_REACH = 100.0  # a ledge this far above the feet at the top of a jump can be grabbed


def jump_length(speed, h, air_mult=1.0):
    """Horizontal distance of a full jump from flat ground to flat ground."""
    v0 = math.sqrt(2 * GRAVITY * h)
    g_up = GRAVITY * air_mult
    t_up = v0 / g_up
    peak = v0 * v0 / (2 * g_up)
    t_down = math.sqrt(2 * peak / (GRAVITY * FALL_MULT * air_mult))
    return speed * (t_up + t_down)


TROT_JUMP = jump_length(TROT, TROT_JUMP_H)                         # ~263 px
GALLOP_JUMP = jump_length(GALLOP, GALLOP_JUMP_H, GALLOP_AIR_MULT)  # ~506 px
# The paws reach past the body centre (fore paw +40, hind -32), so a gap a
# little wider than the flight still clears.
PAW_SLACK = 50.0
MAX_TROT_GAP = int((TROT_JUMP + PAW_SLACK) // TILE)      # tiles
MAX_GALLOP_GAP = int((GALLOP_JUMP + PAW_SLACK) // TILE)  # tiles
MIN_CROC_RIVER = 6  # tiles: the head alone is 3 long, and looks crammed into less

LEGEND = """; legend: # ground  g granite (kopje rock)  = one-way platform  P player start  L lion (hunts its stretch of ground)  C cheetah  E leopard (lies up in the nearest tree)  ~ water (river in a pit)  N crocodile (in the river below)  R rock python (lies up on the nearest bough, draped off its end nearer the marker)
;   T acacia  O baobab  K kopje  M termite mound  b bush  r rock
;   F forest tree  f fern  d forest bush  v hanging vine (from cell top)
;   fruit trees (climbable): Y sycamore fig  J jackalberry  S Ficus sur  A tamarind
; forest <column>: first forest tile column"""

FRUIT_TREES = {'Y': 'sycamore fig', 'J': 'jackalberry', 'S': 'Ficus sur', 'A': 'tamarind'}
ENEMIES = {'L': 'lion', 'C': 'cheetah', 'E': 'leopard', 'N': 'crocodile', 'R': 'rock python'}
PROPS = set('TOKMbrFfdv')


class Map:
    def __init__(self, width, height=32, title="", comment="", forest=None):
        self.w, self.h = width, height
        self.title, self.comment, self.forest = title, comment, forest
        self.g = [['.'] * width for _ in range(height)]
        self.notes = []  # (column, text): design notes printed with the check
        for y in range(21, height):  # end walls
            self.g[y][0] = '#'
            self.g[y][width - 1] = '#'
        self.ground(1, width - 2)

    # --- building ---
    def ground(self, c0, c1, top=G):
        """Solid ground from row `top` down, columns c0..c1 (replaces what was there)."""
        for c in range(c0, c1 + 1):
            for y in range(self.h):
                if self.g[y][c] in '#g~':
                    self.g[y][c] = '.'
            for y in range(top, self.h):
                self.g[y][c] = '#'

    def kopje(self, c0, c1, top):
        """A granite outcrop, columns c0..c1, rising from the ground to row
        `top`: drawn as rounded boulders, solid like soil (its rows above the
        ground line are 'g'; the soil goes on underneath)."""
        self.ground(c0, c1)
        for c in range(c0, c1 + 1):
            for y in range(top, G):
                self.g[y][c] = 'g'

    def river(self, c0, c1, croc=None):
        """An open pit, three rows deep, with water in its bottom two rows (and a
        crocodile in it at column `croc`)."""
        for c in range(c0, c1 + 1):
            for y in range(G - 2, self.h):
                self.g[y][c] = '.'
            self.g[self.h - 2][c] = '~'
            self.g[self.h - 1][c] = '~'
        if croc is not None:
            self.g[G][croc] = 'N'

    def put(self, c, ch, top=None):
        """Stand something on the ground at column c (on its surface row if `top` is None)."""
        if top is None:
            top = self.surface(c)
        self.g[top - 1][c] = ch

    def plat(self, c0, c1, row):
        for c in range(c0, c1 + 1):
            self.g[row][c] = '='

    def vines(self, cols, row=16):
        for c in cols:
            self.g[row][c] = 'v'

    def note(self, c, text):
        self.notes.append((c, text))

    # --- queries ---
    def solid(self, c, r):
        if c < 0 or c >= self.w:
            return r >= 0
        if r >= self.h:
            return self.g[self.h - 1][c] in GROUND
        return r >= 0 and self.g[r][c] in GROUND

    def surface(self, c):
        """Row of the topmost solid cell in column c (self.h if none: a pit)."""
        for r in range(self.h):
            if self.g[r][c] in GROUND:
                return r
        return self.h

    def water(self, c):
        return self.g[self.h - 1][c] == '~'

    def find(self, chars):
        return [(c, r, self.g[r][c]) for r in range(self.h) for c in range(self.w) if self.g[r][c] in chars]

    # --- checks ---
    def gaps(self):
        """Pits: runs of columns with no ground at the level's floor."""
        out, c = [], 1
        while c < self.w - 1:
            if self.surface(c) >= self.h - 2 or self.water(c):
                a = c
                while c < self.w - 1 and (self.surface(c) >= self.h - 2 or self.water(c)):
                    c += 1
                out.append((a, c - 1))
            else:
                c += 1
        return out

    def cat_range(self, c0):
        """BigCat::set_home: level ground either way, up to a drop of more than
        one tile or a rise of more than two, at most 48 tiles."""
        lo = hi = c0
        for d in (-1, 1):
            prev, c = self.surface(c0), c0
            for _ in range(48):
                gr = self.surface(c + d)
                if gr > prev + 1 or gr < prev - 2 or c + d < 0:
                    break
                prev, c = gr, c + d
            if d < 0:
                lo = c
            else:
                hi = c
        return lo, hi

    def check(self):
        errs, info = [], []
        starts = self.find('P')
        if len(starts) != 1:
            errs.append("need exactly one P (found %d)" % len(starts))
        for c, r, _ in starts:
            if not self.solid(c, r + 1):
                errs.append("start col %d row %d is not on solid ground" % (c, r))
            if self.solid(c, r) or self.solid(c, r - 1):
                errs.append("start col %d has no room above it" % c)
        trees = self.find(''.join(FRUIT_TREES))
        if not trees:
            errs.append("no fruit trees: the level can't end")
        for c, r, ch in trees + self.find('LCTOKMbrFfd'):
            if not self.solid(c, r + 1):
                errs.append("%s at col %d row %d is not on solid ground" % (ch, c, r))
        for c, r, ch in self.find('N'):
            if not any(self.water(x) for x in range(c - 1, c + 2)):
                errs.append("crocodile at col %d is not over a river" % c)
        for c, r, ch in self.find('ER'):
            near = [t for t in trees if abs(t[0] - c) <= 8]
            if not near:
                errs.append("%s at col %d has no fruit tree within 8 columns" % (ENEMIES[ch], c))

        sx = starts[0][0] if starts else 0
        for a, b in self.gaps():
            n = b - a + 1
            wet = any(self.water(x) for x in range(a, b + 1))
            crocs = [c for c, _, _ in self.find('N') if a <= c <= b]
            if crocs and n < MIN_CROC_RIVER:
                errs.append("croc river cols %d..%d is only %d wide (at least %d)" % (a, b, n, MIN_CROC_RIVER))
            logs = [r for r in range(self.h) if all(self.g[r][x] == '=' for x in range(a + 1, b))]
            how = ("a log across it (row %d)" % logs[0] if logs and n > MAX_GALLOP_GAP else "trotting jump" if n <= MAX_TROT_GAP else "galloping jump" if n <= MAX_GALLOP_GAP
                   else "too wide to jump: boughs, swim or a puzzle")
            info.append("  gap cols %3d..%3d  %2d wide  %s%s  -> %s" % (
                a, b, n, "river" if wet else "dry pit", " + croc" if crocs else "", how))
        for c, r, ch in sorted(self.find('LCE'), key=lambda t: t[0]):
            if ch == 'E':
                info.append("  leopard   col %3d  (%d cols from the start)" % (c, c - sx))
                continue
            lo, hi = self.cat_range(c)
            refuges = sorted(t[0] for t in trees if lo <= t[0] <= hi)
            info.append("  %-8s  col %3d  range %3d..%3d  trees in range %s%s" % (
                ENEMIES[ch], c, lo, hi, refuges or "none",
                "  ** START INSIDE **" if lo <= sx <= hi else ""))
            if lo <= sx <= hi:
                errs.append("the start (col %d) is inside the %s's range" % (sx, ENEMIES[ch]))
        for c, r, ch in sorted(self.find('NR'), key=lambda t: t[0]):
            info.append("  %-8s  col %3d  (%d cols from the start)" % (ENEMIES[ch], c, c - sx))
        for c, r, ch in sorted(trees, key=lambda t: t[0]):
            info.append("  tree      col %3d  %s" % (c, FRUIT_TREES[ch]))
        for c, t in sorted(self.notes):
            info.append("  note      col %3d  %s" % (c, t))
        return errs, info

    # --- output ---
    def text(self, name):
        head = ["; Baboo - %s: %s" % (name, self.comment or self.title), "; title " + self.title, LEGEND]
        if self.forest is not None:
            head.append("; forest %d" % self.forest)
        return "\n".join(head) + "\n" + "\n".join("".join(r) for r in self.g) + "\n"

    def write(self, path, name, show=True):
        errs, info = self.check()
        print("== %s  %s  (%d cols)" % (name, self.title, self.w))
        for line in info:
            print(line)
        if show:
            for y in range(18, self.h):
                print("%2d" % y, "".join(self.g[y]))
        for e in errs:
            print("  ERROR:", e)
        if errs:
            sys.exit("%s: %d error(s), not written" % (path, len(errs)))
        with open(path, "w", encoding="utf-8", newline="\n") as f:
            f.write(self.text(name))
