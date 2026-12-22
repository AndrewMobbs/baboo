#!/usr/bin/env python3
"""Generate all vector scenery/prop art (SVG) for Baboo.

Style: flat cartoon cels with a single hard-edged shade tone and a dark
outline on gameplay-layer props (backgrounds get no outline; depth haze is
applied in-engine by a shader). Every asset is anchored bottom-centre.

Outputs into game/assets/{props,bg}/.
"""
import math
import os
import random

ROOT = os.path.join(os.path.dirname(__file__), "..", "game", "assets")
OUTLINE = "#2b2216"


# ------------------------------------------------------------------ helpers

def smooth_path(pts, closed=True):
    """Catmull-Rom through pts -> cubic Bezier SVG path."""
    n = len(pts)
    if n < 3:
        return ""
    d = f"M{pts[0][0]:.1f},{pts[0][1]:.1f}"
    rng = range(n) if closed else range(n - 1)
    for i in rng:
        p0 = pts[(i - 1) % n] if closed or i > 0 else pts[i]
        p1 = pts[i]
        p2 = pts[(i + 1) % n]
        p3 = pts[(i + 2) % n] if closed or i + 2 < n else pts[(i + 1) % n]
        c1 = (p1[0] + (p2[0] - p0[0]) / 6, p1[1] + (p2[1] - p0[1]) / 6)
        c2 = (p2[0] - (p3[0] - p1[0]) / 6, p2[1] - (p3[1] - p1[1]) / 6)
        d += f" C{c1[0]:.1f},{c1[1]:.1f} {c2[0]:.1f},{c2[1]:.1f} {p2[0]:.1f},{p2[1]:.1f}"
    if closed:
        d += " Z"
    return d


def poly_path(pts):
    return "M" + " L".join(f"{x:.1f},{y:.1f}" for x, y in pts) + " Z"


def blob(cx, cy, rx, ry, rnd, n=10, jitter=0.18, flat_bottom=0.0):
    pts = []
    off = rnd.uniform(0, math.tau)
    for i in range(n):
        a = off + math.tau * i / n
        r = 1 + rnd.uniform(-jitter, jitter)
        x = cx + math.cos(a) * rx * r
        y = cy + math.sin(a) * ry * r
        if flat_bottom and math.sin(a) > 0:
            y = cy + math.sin(a) * ry * r * (1 - flat_bottom)
        pts.append((x, y))
    return smooth_path(pts)


def scallop_blob(cx, cy, rx, ry, rnd, bumps=9, depth=0.12, flat_bottom=0.5):
    """Leafy cloud shape: bumpy top, flatter underside."""
    pts = []
    n = bumps * 4
    for i in range(n):
        a = math.tau * i / n - math.pi
        bump = 1 + depth * (math.cos(i * math.tau / 4) * 0.5 + 0.5) + rnd.uniform(-0.03, 0.03)
        x = cx + math.cos(a) * rx * bump
        y = cy + math.sin(a) * ry * bump
        if math.sin(a) > 0:
            y = cy + math.sin(a) * ry * (1 - flat_bottom)
        pts.append((x, y))
    return smooth_path(pts)


def taper_branch(pts, w0, w1):
    """Polygon around a polyline with width tapering w0 -> w1 (smooth sides)."""
    left, right = [], []
    n = len(pts)
    for i, (x, y) in enumerate(pts):
        if i < n - 1:
            dx, dy = pts[i + 1][0] - x, pts[i + 1][1] - y
        else:
            dx, dy = x - pts[i - 1][0], y - pts[i - 1][1]
        L = math.hypot(dx, dy) or 1
        nx, ny = -dy / L, dx / L
        w = (w0 + (w1 - w0) * i / (n - 1)) / 2
        left.append((x + nx * w, y + ny * w))
        right.append((x - nx * w, y - ny * w))
    return smooth_path(left + right[::-1])


def wander(x, y, angle, length, steps, rnd, curl=0.25):
    pts = [(x, y)]
    seg = length / steps
    for _ in range(steps):
        angle += rnd.uniform(-curl, curl)
        x += math.cos(angle) * seg
        y += math.sin(angle) * seg
        pts.append((x, y))
    return pts, angle


class SVG:
    def __init__(self, w, h, pad_top=0, pad_side=0):
        # pad_top / pad_side: extra room above y=0 and either side of 0..w for shapes that
        # reach past the nominal frame. Assets are anchored bottom-centre, so neither moves anything.
        self.w, self.h, self.pad_top, self.pad_side = w, h, pad_top, pad_side
        self.defs = []
        self.body = []

    def path(self, d, fill, stroke=None, sw=0, opacity=None, extra=""):
        s = f'<path d="{d}" fill="{fill}"'
        if stroke:
            s += f' stroke="{stroke}" stroke-width="{sw}" stroke-linejoin="round" stroke-linecap="round"'
        if opacity is not None:
            s += f' opacity="{opacity}"'
        self.body.append(s + extra + "/>")

    def line(self, pts, stroke, sw, opacity=None):
        d = "M" + " L".join(f"{x:.1f},{y:.1f}" for x, y in pts)
        o = f' opacity="{opacity}"' if opacity is not None else ""
        self.body.append(f'<path d="{d}" fill="none" stroke="{stroke}" stroke-width="{sw}" stroke-linecap="round" stroke-linejoin="round"{o}/>')

    def raw(self, s):
        self.body.append(s)

    def save(self, rel):
        path = os.path.join(ROOT, rel)
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "w") as f:
            p, q = self.pad_top, self.pad_side
            w, h = self.w + 2 * q, self.h + p
            f.write(f'<svg xmlns="http://www.w3.org/2000/svg" width="{w}" height="{h}" viewBox="{-q} {-p} {w} {h}">\n')
            if self.defs:
                f.write("<defs>" + "".join(self.defs) + "</defs>\n")
            f.write("\n".join(self.body))
            f.write("\n</svg>\n")


# ------------------------------------------------------------------ savannah props

def acacia(name, seed, w=560, h=470):
    rnd = random.Random(seed)
    s = SVG(w, h)
    cx = w / 2
    canopy_y = rnd.uniform(130, 165)
    span = rnd.uniform(0.70, 0.84) * w / 2
    trunk_col, trunk_shade = "#4f3d2d", "#36291e"
    # branches: trunk splits into forks reaching under the canopy
    base_x = cx + rnd.uniform(-20, 20)
    trunk, ang = wander(base_x, h - 2, -math.pi / 2 + rnd.uniform(-0.15, 0.15), h - canopy_y - 120, 5, rnd, 0.08)
    fork = trunk[-1]
    shapes = [taper_branch(trunk, 26, 17)]
    targets = []
    k = rnd.randint(3, 4)
    for i in range(k):
        tx = cx + (i / (k - 1) - 0.5) * span * 1.5 + rnd.uniform(-20, 20)
        targets.append(tx)
        pts = [fork]
        steps = 4
        for j in range(1, steps + 1):
            t = j / steps
            x = fork[0] + (tx - fork[0]) * (t ** 0.8) + rnd.uniform(-6, 6)
            y = fork[1] + (canopy_y + 25 - fork[1]) * (t ** 1.1)
            pts.append((x, y))
        shapes.append(taper_branch(pts, 14, 5))
        # small twigs
        mid = pts[2]
        tw, _ = wander(mid[0], mid[1], -math.pi / 2 + (0.6 if tx > cx else -0.6), 50, 3, rnd, 0.2)
        shapes.append(taper_branch(tw, 5, 2))
    for d in shapes:
        s.path(d, trunk_col, OUTLINE, 3)
    for d in shapes[:1]:
        s.path(d, trunk_col)
    # trunk shade
    s.path(taper_branch([(p[0] + 5, p[1]) for p in trunk], 10, 6), trunk_shade, opacity=0.9)
    # canopy layers: dark flat underside, then lighter clumps on top
    s.path(scallop_blob(cx, canopy_y + 8, span * 1.03, 38, rnd, bumps=11, flat_bottom=0.75), "#3d5526", OUTLINE, 3)
    for i in range(6):
        bx = cx + rnd.uniform(-span * 0.8, span * 0.8)
        s.path(scallop_blob(bx, canopy_y - 4 + rnd.uniform(-6, 6), rnd.uniform(70, 120), rnd.uniform(24, 34), rnd, bumps=6, flat_bottom=0.6), "#5f7d34")
    for i in range(5):
        bx = cx + rnd.uniform(-span * 0.7, span * 0.7)
        s.path(scallop_blob(bx, canopy_y - 16 + rnd.uniform(-5, 5), rnd.uniform(40, 80), rnd.uniform(14, 20), rnd, bumps=5, flat_bottom=0.6), "#86a046")
    # underside shadow strip
    s.path(scallop_blob(cx, canopy_y + 26, span * 0.95, 12, rnd, bumps=14, depth=0.25, flat_bottom=0.0), "#2e421d", opacity=0.9)
    s.save(f"props/{name}.svg")


def baobab():
    rnd = random.Random(7)
    w, h = 540, 620
    s = SVG(w, h)
    cx = w / 2
    bark, shade, light = "#9b8a7b", "#786759", "#b6a696"
    top_y = 210
    # stubby crown branches
    for i in range(7):
        a = -math.pi / 2 + (i / 6 - 0.5) * 2.4 + rnd.uniform(-0.1, 0.1)
        pts, _ = wander(cx + (i / 6 - 0.5) * 80, top_y + 20, a, rnd.uniform(110, 170), 4, rnd, 0.3)
        s.path(taper_branch(pts, 26, 7), bark, OUTLINE, 3)
        tip = pts[-1]
        for j in range(2):
            tw, _ = wander(tip[0], tip[1], a + rnd.uniform(-0.8, 0.8), 45, 3, rnd, 0.3)
            s.path(taper_branch(tw, 7, 2), bark, OUTLINE, 2)
        # sparse leaf clumps
        s.path(blob(tip[0], tip[1] - 6, rnd.uniform(26, 40), rnd.uniform(14, 20), rnd), "#6c8a3a", OUTLINE, 2.5)
    # massive bottle trunk
    pts = [(cx - 95, h), (cx - 110, h - 120), (cx - 96, h - 260), (cx - 70, top_y + 40), (cx - 50, top_y),
           (cx + 50, top_y), (cx + 72, top_y + 40), (cx + 98, h - 260), (cx + 112, h - 120), (cx + 96, h)]
    s.path(smooth_path(pts, closed=False) + " Z", bark, OUTLINE, 3.5)
    s.path(smooth_path([(cx + 30, top_y + 10), (cx + 70, top_y + 50), (cx + 96, h - 260), (cx + 110, h - 120), (cx + 96, h - 1), (cx + 50, h - 1), (cx + 60, h - 200)], closed=True), shade)
    for i in range(6):
        x = cx + rnd.uniform(-70, 60)
        y0 = rnd.uniform(top_y + 40, h - 200)
        s.line([(x, y0), (x + rnd.uniform(-8, 8), y0 + rnd.uniform(60, 140))], shade, 3, 0.8)
    s.line([(cx - 60, top_y + 60), (cx - 78, h - 200)], light, 5, 0.7)
    s.save("props/baobab.svg")


def boulder_shape(cx, cy, rx, ry, rnd):
    return blob(cx, cy, rx, ry, rnd, n=9, jitter=0.1, flat_bottom=0.35)


def kopje(name, seed, w, h, boulders):
    rnd = random.Random(seed)
    s = SVG(w, h)
    rock, shade, light = "#a89a88", "#7d7064", "#cbbfac"
    for (bx, by, rx, ry) in boulders:
        s.path(boulder_shape(bx, by, rx, ry, rnd), rock, OUTLINE, 3)
        # cel shade on the lower right
        s.path(blob(bx + rx * 0.25, by + ry * 0.3, rx * 0.75, ry * 0.6, rnd, n=8, jitter=0.1), shade, opacity=0.85)
        s.path(blob(bx - rx * 0.3, by - ry * 0.45, rx * 0.35, ry * 0.18, rnd, n=7, jitter=0.15), light, opacity=0.9)
        for _ in range(rnd.randint(1, 3)):
            lx, ly = bx + rnd.uniform(-rx * 0.6, rx * 0.6), by + rnd.uniform(-ry * 0.5, ry * 0.3)
            s.path(blob(lx, ly, rnd.uniform(4, 9), rnd.uniform(3, 6), rnd), "#c98c3a", opacity=0.75)
        s.line([(bx - rx * 0.2, by - ry * 0.1), (bx + rx * 0.1, by + ry * 0.3)], shade, 2.5)
    # grass at the base
    for i in range(16):
        x = rnd.uniform(10, w - 10)
        hh = rnd.uniform(14, 34)
        s.path(poly_path([(x - 3, h), (x + rnd.uniform(-6, 6), h - hh), (x + 3, h)]), rnd.choice(["#c79b3a", "#dcb44c", "#a8822e"]))
    s.save(f"props/{name}.svg")


def aloe(name, seed, w=130, h=170, spike=True):
    """Aloe secundiflora, as on Serengeti kopjes: a rosette of fleshy, grey-green,
    pale-spotted leaves curling out from rock clefts, red-tipped, and a branched
    spike of coral-red flowers."""
    rnd = random.Random(seed)
    s = SVG(w, h, pad_side=10)
    cx, base = w / 2, h
    if spike:
        stem = [(cx + 2, base - 30), (cx + 6, base - 90), (cx + 4, base - 120)]
        s.line(stem, "#5d5a32", 4)
        for bx, by, k in ((cx + 4, base - 122, 1.0), (cx + 22, base - 104, 0.8), (cx - 14, base - 100, 0.75)):
            if (bx, by) != (cx + 4, base - 122):
                s.line([(cx + 6, base - 86), (bx, by + 10), (bx, by)], "#5d5a32", 3)
            for i in range(9):
                fy = by - i * 4.2 * k
                fx = bx + rnd.uniform(-1.5, 1.5)
                col = "#c8452a" if i > 2 else "#e07a3a"
                s.path(blob(fx, fy, 5.5 * k * (1 - i * 0.05), 3.2 * k, rnd, n=6, jitter=0.1), col, OUTLINE, 1.2)
    leaves = []
    for i in range(11):
        a = -math.pi / 2 + rnd.uniform(-1.35, 1.35)
        ln = rnd.uniform(38, 62) * (1.0 - 0.25 * abs(math.sin(a + math.pi / 2)) ** 3)
        leaves.append((abs(a + math.pi / 2), a, ln))
    leaves.sort(reverse=True)  # the outer, low leaves first
    for _, a, ln in leaves:
        pts, _ = wander(cx, base - 4, a, ln, 5, rnd, curl=0.0)
        # leaves arch outward and the tips droop
        sgn = 1 if math.cos(a) > 0 else -1
        pts = [(x + sgn * (i / 5) ** 2 * ln * 0.25, y + (i / 5) ** 2.5 * ln * 0.22) for i, (x, y) in enumerate(pts)]
        col = rnd.choice(["#7d9466", "#6f8a5a", "#88a070"])
        s.path(taper_branch(pts, 13, 1.5), col, OUTLINE, 1.8)
        tx, ty = pts[-1]
        s.line([pts[-2], (tx, ty)], "#a34a2a", 2.2, 0.8)
        for k in range(2, 4):
            px, py = pts[k]
            s.path(blob(px, py, 1.6, 1.0, rnd, n=5), "#d8e0c0", opacity=0.8)
    s.save(f"props/{name}.svg")


def euphorbia(name, seed, w=230, h=320):
    """Candelabra tree (Euphorbia candelabrum), a kopje landmark: a short grey
    trunk, then a bowl of thick, jointed, dark green arms curving up."""
    rnd = random.Random(seed)
    s = SVG(w, h, pad_top=10, pad_side=20)
    cx, base = w / 2, h
    top = base - h * 0.32
    s.path(taper_branch([(cx, base), (cx + 2, base - h * 0.16), (cx, top)], 26, 18), "#8a8270", OUTLINE, 2.5)
    arms = []
    n = 9
    for i in range(n):
        u = (i + 0.5) / n * 2 - 1  # -1 .. 1 across the crown
        x0 = cx + u * 10
        spread = u * w * 0.38 * rnd.uniform(0.8, 1.05)
        hh = (h - (base - top)) * (1 - 0.32 * u * u) * rnd.uniform(0.85, 1.0)
        pts = []
        for k in range(8):
            t_ = k / 7
            # out sideways first, then straight up: the candelabra
            x = x0 + spread * math.sin(min(1, t_ * 1.8) * math.pi / 2)
            y = top - hh * (t_ ** 1.25)
            pts.append((x, y))
        arms.append((abs(u), pts))
    arms.sort(reverse=True)  # outer arms behind
    for _, pts in arms:
        s.path(taper_branch(pts, 17, 13), "#3f6232", OUTLINE, 2.2)
        s.line([(x - 2.5, y) for x, y in pts[2:]], "#5d8a45", 2.5, 0.8)  # the lit rib
        for k in range(2, 8, 2):  # constrictions between segments
            x, y = pts[k]
            s.line([(x - 7, y), (x + 7, y)], "#2a4422", 1.6, 0.9)
        x, y = pts[-1]
        s.path(blob(x, y - 2, 6, 4, rnd, n=6), "#3f6232", OUTLINE, 1.6)
    s.save(f"props/{name}.svg")


def termite_mound():
    rnd = random.Random(11)
    w, h = 170, 250
    s = SVG(w, h)
    pts = [(10, h), (30, h - 60), (42, h - 140), (58, h - 200), (76, h - 244), (92, h - 236), (98, h - 190),
           (112, h - 150), (124, h - 160), (134, h - 120), (140, h - 60), (160, h)]
    s.path(smooth_path(pts, closed=False) + " Z", "#b5622d", OUTLINE, 3)
    s.path(smooth_path([(85, h - 230), (98, h - 190), (112, h - 150), (124, h - 158), (134, h - 118), (140, h - 60), (158, h - 1), (100, h - 1), (95, h - 120)], closed=True), "#8f4a22")
    for i in range(8):
        y = rnd.uniform(h - 200, h - 20)
        x = rnd.uniform(40, 120)
        s.line([(x, y), (x + rnd.uniform(-4, 4), y + rnd.uniform(12, 30))], "#7a3d1c", 2.5, 0.8)
    s.line([(48, h - 150), (36, h - 40)], "#d0844a", 4, 0.8)
    s.save("props/termite_mound.svg")


def sav_bush(name, seed, w=220, h=120):
    rnd = random.Random(seed)
    s = SVG(w, h)
    for i in range(5):
        x = rnd.uniform(40, w - 40)
        s.line([(x, h), (x + rnd.uniform(-20, 20), h - rnd.uniform(40, 70))], "#4a3826", 4)
    s.path(scallop_blob(w / 2, h - 50, w * 0.45, 42, rnd, bumps=8, flat_bottom=0.3), "#5f6a30", OUTLINE, 3)
    for i in range(4):
        s.path(scallop_blob(rnd.uniform(60, w - 60), h - 66 + rnd.uniform(-8, 8), rnd.uniform(30, 50), rnd.uniform(14, 22), rnd, bumps=5), "#7e8a40")
    s.path(scallop_blob(w / 2, h - 24, w * 0.4, 10, rnd, bumps=10, depth=0.2, flat_bottom=0), "#465024", opacity=0.9)
    s.save(f"props/{name}.svg")


def rock(name, seed, w=80, h=46):
    rnd = random.Random(seed)
    s = SVG(w, h)
    s.path(blob(w / 2, h - 18, w * 0.42, 18, rnd, n=8, jitter=0.12, flat_bottom=0.6), "#a3978a", OUTLINE, 2.5)
    s.path(blob(w / 2 + 8, h - 12, w * 0.28, 9, rnd, n=7, jitter=0.1), "#7f7469", opacity=0.9)
    s.path(blob(w / 2 - 8, h - 26, 10, 4, rnd, n=6), "#c8bdb0", opacity=0.9)
    s.save(f"props/{name}.svg")


def grass_tuft(name, seed, w, h, cols, n=18, outline=True):
    rnd = random.Random(seed)
    s = SVG(w, h)
    blades = []
    for i in range(n):
        x = w / 2 + rnd.gauss(0, w * 0.18)
        hh = rnd.uniform(0.45, 1.0) * (h - 4)
        lean = rnd.uniform(-0.45, 0.45) * hh * (1 if x > w / 2 else -1) * 0.8
        wd = rnd.uniform(2.5, 4.5)
        blades.append((hh, x, lean, wd))
    blades.sort(reverse=True)
    for hh, x, lean, wd in blades:
        tip = (x + lean, h - hh)
        mid = (x + lean * 0.3, h - hh * 0.55)
        d = smooth_path([(x - wd, h), (mid[0] - wd * 0.6, mid[1]), tip, (mid[0] + wd * 0.6, mid[1]), (x + wd, h)], closed=False) + " Z"
        if outline:
            s.path(d, rnd.choice(cols), OUTLINE, 1.5)
        else:
            s.path(d, rnd.choice(cols))
    s.save(f"props/{name}.svg")


# ------------------------------------------------------------------ forest props

def forest_tree(name, seed, w, h, trunk_w, bark, dark, light):
    rnd = random.Random(seed)
    s = SVG(w, h, pad_top=170, pad_side=70)
    cx = w / 2
    # buttress roots
    for side in (-1, 1):
        for k in range(2):
            rx = cx + side * (trunk_w * 0.35 + k * 14)
            pts = [(rx, h - 160 - k * 30), (rx + side * (30 + k * 25), h - 60), (rx + side * (70 + k * 40), h)]
            s.path(smooth_path([(cx + side * trunk_w * 0.2, h - 220)] + pts + [(cx, h)], closed=True), dark if k else bark, OUTLINE, 3)
    # trunk (slightly sinuous, ends inside the crown)
    spine, _ = wander(cx, h, -math.pi / 2, h - 30, 10, rnd, 0.04)
    s.path(taper_branch(spine, trunk_w * 1.1, trunk_w * 0.75), bark, OUTLINE, 3.5)
    # shade side + bark lines
    s.path(taper_branch([(x + trunk_w * 0.25, y) for x, y in spine], trunk_w * 0.45, trunk_w * 0.3), dark, opacity=0.9)
    for i in range(14):
        y0 = rnd.uniform(40, h - 120)
        x = cx + rnd.uniform(-trunk_w * 0.35, trunk_w * 0.25)
        s.line([(x, y0), (x + rnd.uniform(-4, 4), y0 + rnd.uniform(40, 110))], dark, rnd.uniform(2, 4), 0.85)
    s.line([(cx - trunk_w * 0.32, 30), (cx - trunk_w * 0.36, h - 200)], light, 5, 0.6)
    # moss patches
    for i in range(5):
        y = rnd.uniform(h * 0.35, h - 120)
        s.path(blob(cx + rnd.uniform(-trunk_w * 0.4, 0), y, rnd.uniform(10, 18), rnd.uniform(16, 30), rnd), "#5d8a37", opacity=0.9)
    # a side branch with leaves
    side = rnd.choice((-1, 1))
    by = rnd.uniform(h * 0.15, h * 0.3)
    br, _ = wander(cx, by, -math.pi / 2 + side * 1.1, w * 0.45, 4, rnd, 0.15)
    s.path(taper_branch(br, 18, 6), bark, OUTLINE, 3)
    tip = br[-1]
    for i in range(3):
        s.path(scallop_blob(tip[0] + rnd.uniform(-30, 30), tip[1] + rnd.uniform(-20, 10), rnd.uniform(40, 70), rnd.uniform(20, 30), rnd, bumps=6, flat_bottom=0.08),
               rnd.choice(["#3f7a34", "#4f8a3a", "#2f5a2a"]), OUTLINE, 2.5)
    # leafy crown hiding the top of the trunk: a broad base, the original clumps, then a rounded top
    crown = ["#2f5a2a", "#3f7a34", "#356a2f"]
    s.path(scallop_blob(cx, 70, w * 0.42, 60, rnd, bumps=9, flat_bottom=0.15), crown[0], OUTLINE, 2.5)
    for i in range(5):
        s.path(scallop_blob(cx + rnd.uniform(-w * 0.35, w * 0.35), rnd.uniform(30, 110), rnd.uniform(70, 110), rnd.uniform(36, 50), rnd, bumps=7, flat_bottom=0.05),
               rnd.choice(crown), OUTLINE, 2.5)
    for i in range(3):
        s.path(scallop_blob(cx + rnd.uniform(-w * 0.2, w * 0.2), rnd.uniform(-60, -10), rnd.uniform(60, 95), rnd.uniform(34, 46), rnd, bumps=7, flat_bottom=0.05),
               rnd.choice(crown), OUTLINE, 2.5)
    # liana wrapping the trunk
    pts = []
    for i in range(16):
        y = h - 40 - i * (h - 80) / 15
        pts.append((cx + math.sin(i * 1.1) * trunk_w * 0.5, y))
    s.line(pts, "#2e4a1e", 5)
    s.line(pts, "#4c7a2e", 2.5)
    s.save(f"props/{name}.svg")


def canopy(name, seed, w=660, h=380):
    rnd = random.Random(seed)
    s = SVG(w, h)
    cols = ["#2a4f27", "#356a2f", "#46833a", "#5e9c45"]
    for layer, col in enumerate(cols):
        for i in range(7 - layer):
            cx = rnd.uniform(80, w - 80)
            cy = rnd.uniform(80, h - 90) - layer * 18
            s.path(scallop_blob(cx, cy, rnd.uniform(80, 150) - layer * 12, rnd.uniform(45, 70) - layer * 6, rnd, bumps=7, depth=0.16, flat_bottom=0.35), col)
    # hanging bits
    for i in range(6):
        x = rnd.uniform(60, w - 60)
        y = rnd.uniform(h - 120, h - 80)
        s.line([(x, y), (x + rnd.uniform(-5, 5), y + rnd.uniform(40, 80))], "#2a4f27", 4)
    s.save(f"props/{name}.svg")


def fern(name, seed, w=170, h=120, cols=("#3f7a34", "#5e9c45", "#2f5a2a"), outline=True, leaflet=7):
    rnd = random.Random(seed)
    s = SVG(w, h)
    for i in range(7):
        a = -math.pi / 2 + (i / 6 - 0.5) * 2.4 + rnd.uniform(-0.1, 0.1)
        L = rnd.uniform(0.6, 1.0) * h * 0.95
        pts = []
        x, y = w / 2, h
        ang = a
        for j in range(8):
            ang += 0.09 * (1 if a > -math.pi / 2 else -1)
            x += math.cos(ang) * L / 8
            y += math.sin(ang) * L / 8
            pts.append((x, y))
        col = rnd.choice(cols)
        # leaflets
        for j, (px, py) in enumerate(pts[1:], 1):
            sz = leaflet * (1 - j / 9)
            for sgn in (-1, 1):
                la = ang + sgn * 1.2
                tip = (px + math.cos(la) * sz * 1.4, py + math.sin(la) * sz * 1.4)
                d = smooth_path([(px, py), ((px + tip[0]) / 2 + math.cos(la + 1.57) * sz * 0.3, (py + tip[1]) / 2 + math.sin(la + 1.57) * sz * 0.3), tip,
                                 ((px + tip[0]) / 2 - math.cos(la + 1.57) * sz * 0.3, (py + tip[1]) / 2 - math.sin(la + 1.57) * sz * 0.3)])
                if outline:
                    s.path(d, col, OUTLINE, 1.2)
                else:
                    s.path(d, col)
        s.line([(w / 2, h)] + pts, "#2a4a1e", 2)
    s.save(f"props/{name}.svg")


def forest_bush():
    rnd = random.Random(31)
    w, h = 230, 150
    s = SVG(w, h)
    for i in range(14):
        a = -math.pi / 2 + rnd.uniform(-1.2, 1.2)
        L = rnd.uniform(60, 120)
        x0, y0 = w / 2 + rnd.uniform(-20, 20), h
        tip = (x0 + math.cos(a) * L, y0 + math.sin(a) * L)
        nx, ny = -math.sin(a), math.cos(a)
        wd = rnd.uniform(14, 22)
        mid = ((x0 + tip[0]) / 2, (y0 + tip[1]) / 2)
        d = smooth_path([(x0, y0), (mid[0] + nx * wd, mid[1] + ny * wd), tip, (mid[0] - nx * wd, mid[1] - ny * wd)])
        s.path(d, rnd.choice(["#2f5a2a", "#3f7a34", "#4f8a3a"]), OUTLINE, 2)
        s.line([(x0, y0), tip], "#2a4a1e", 1.5)
    s.save("props/bush_for_1.svg")


def vine(name, seed, h=320):
    rnd = random.Random(seed)
    w = 90
    s = SVG(w, h)
    pts = []
    for i in range(14):
        y = h - i * h / 13
        pts.append((w / 2 + math.sin(i * 0.8 + seed) * 10, y))
    s.line(pts, "#2a3e1a", 6)
    s.line(pts, "#4c6e2c", 3)
    for i, (x, y) in enumerate(pts[1:-1]):
        sgn = 1 if i % 2 else -1
        tip = (x + sgn * rnd.uniform(14, 24), y + rnd.uniform(-10, 6))
        d = smooth_path([(x, y), ((x + tip[0]) / 2, y - 6), tip, ((x + tip[0]) / 2, y + 5)])
        s.path(d, rnd.choice(["#3f7a34", "#5e9c45"]), OUTLINE, 1.2)
    s.save(f"props/{name}.svg")


def light_ray():
    w, h = 340, 1000
    s = SVG(w, h)
    s.defs.append('<linearGradient id="g" x1="0" y1="0" x2="0" y2="1">'
                  '<stop offset="0" stop-color="#ffffff" stop-opacity="0"/>'
                  '<stop offset="0.18" stop-color="#ffffff" stop-opacity="0.9"/>'
                  '<stop offset="0.7" stop-color="#ffffff" stop-opacity="0.25"/>'
                  '<stop offset="1" stop-color="#ffffff" stop-opacity="0"/></linearGradient>')
    s.path(poly_path([(120, 0), (190, 0), (w - 10, h), (10 + 60, h)]), "url(#g)")
    s.path(poly_path([(140, 0), (165, 0), (230, h), (150, h)]), "url(#g)", opacity=0.6)
    s.save("props/light_ray.svg")


# ------------------------------------------------------------------ foreground

def fg_grass(name, seed):
    grass_tuft(name, seed, 520, 320, ["#6b4e22", "#7d5c28", "#5a401c", "#8a6a30"], n=60, outline=False)


def fg_leaves():
    rnd = random.Random(55)
    w, h = 620, 280
    s = SVG(w, h)
    for i in range(30):
        x0 = rnd.uniform(40, w - 40)
        y0 = h
        a = -math.pi / 2 + rnd.uniform(-0.9, 0.9)
        L = rnd.uniform(90, 240)
        tip = (x0 + math.cos(a) * L, y0 + math.sin(a) * L)
        nx, ny = -math.sin(a), math.cos(a)
        wd = rnd.uniform(18, 34)
        mid = ((x0 + tip[0]) / 2, (y0 + tip[1]) / 2)
        s.path(smooth_path([(x0, y0), (mid[0] + nx * wd, mid[1] + ny * wd), tip, (mid[0] - nx * wd, mid[1] - ny * wd)]), rnd.choice(["#1f3a1c", "#2a4f27", "#244422"]))
    s.save("props/leaves_fg.svg")


# ------------------------------------------------------------------ backgrounds

def sun():
    s = SVG(500, 500)
    s.defs.append('<radialGradient id="g"><stop offset="0" stop-color="#fffbe8" stop-opacity="1"/>'
                  '<stop offset="0.16" stop-color="#fff4d0" stop-opacity="1"/>'
                  '<stop offset="0.2" stop-color="#ffe7a8" stop-opacity="0.55"/>'
                  '<stop offset="1" stop-color="#ffd98a" stop-opacity="0"/></radialGradient>')
    s.raw('<circle cx="250" cy="250" r="250" fill="url(#g)"/>')
    s.save("bg/sun.svg")


def kilimanjaro():
    rnd = random.Random(3)
    w, h = 2300, 560
    s = SVG(w, h)
    base = h
    # far left ridge
    s.path(smooth_path([(0, base), (0, 420), (300, 380), (600, 400), (800, 360), (1000, base)], closed=False) + " Z", "#9a9cc0")
    # Kibo: broad, flat-topped
    kibo = [(250, base), (560, 360), (820, 210), (960, 128), (1020, 112), (1240, 106), (1330, 118), (1440, 170),
            (1600, 270), (1800, 380), (2050, 460), (2300, 500), (2300, base)]
    s.path(smooth_path(kibo, closed=False) + " Z", "#8a8db2")
    # shade side
    s.path(smooth_path([(1240, 108), (1330, 118), (1440, 170), (1600, 270), (1800, 380), (2050, 460), (2300, 500), (2300, base), (1500, base), (1400, 300)], closed=False) + " Z", "#777aa1")
    # Mawenzi (jagged secondary peak)
    maw = [(1650, base), (1780, 330), (1830, 290), (1860, 250), (1880, 270), (1900, 238), (1930, 280), (1990, 330), (2150, base)]
    s.path(poly_path(maw), "#7f82a8")
    # snowcap with drips
    snow = [(905, 160), (960, 130), (1020, 114), (1240, 108), (1330, 120), (1400, 150), (1430, 172)]
    drips = []
    for x in range(1430, 890, -30):
        t = (x - 900) / 540
        y_top = 150 if x > 1350 else 125
        drips.append((x, y_top + 20 + rnd.uniform(0, 45) * math.sin(t * math.pi)))
    s.path(smooth_path(snow + drips), "#f3f1ee")
    s.path(smooth_path([(1240, 110), (1330, 121), (1400, 151), (1428, 174), (1390, 196), (1330, 176), (1290, 190), (1260, 150)]), "#c9cbe0")
    s.path(smooth_path([(1880, 272), (1900, 240), (1922, 270), (1905, 285)]), "#e8e6ec")
    # wisp of cloud on the flank
    s.path(blob(700, 330, 180, 20, rnd, n=10, jitter=0.1), "#f6ead6", opacity=0.75)
    s.path(blob(1600, 300, 140, 16, rnd, n=10, jitter=0.1), "#f6ead6", opacity=0.6)
    s.save("bg/kilimanjaro.svg")


def hills(name, seed, w, h, top_lo, top_hi, cols, trees=None):
    rnd = random.Random(seed)
    s = SVG(w, h)
    for layer, col in enumerate(cols):
        pts = [(-20, h)]
        n = 12
        for i in range(n + 1):
            x = -20 + (w + 40) * i / n
            y = rnd.uniform(top_lo, top_hi) + layer * 40
            pts.append((x, taper_ends(x, y, w, h)))
        pts.append((w + 20, h))
        s.path(smooth_path(pts, closed=False) + " Z", col)
        if trees and layer == len(cols) - 1:
            for i in range(trees):
                x = rnd.uniform(20, w - 20)
                # find hill height near x
                y = top_hi + layer * 40 + rnd.uniform(10, 60)
                s.path(scallop_blob(x, y - 8, rnd.uniform(14, 26), 6, rnd, bumps=4), cols[0])
                s.line([(x, y), (x, y - 6)], cols[0], 2)
    s.save(f"bg/{name}.svg")


def taper_ends(x, y, w, h, run=350):
    """Pull a silhouette point down to the bottom edge near either end of the image."""
    e = min(x, w - x)
    if e >= run:
        return y
    t = (1 - max(e, 0) / run) ** 2
    return y + (h + 10 - y) * t


def forest_hills(name, seed, w=1500, h=780):
    rnd = random.Random(seed)
    s = SVG(w, h)
    for layer, col in enumerate(["#4f7466", "#45695a"]):
        # treetop silhouette: many bumps along a rolling line
        pts = [(-20, h)]
        x = -20
        while x < w + 20:
            base = 160 + layer * 70 + 50 * math.sin(x / 260 + seed + layer)
            pts.append((x, taper_ends(x, base + rnd.uniform(-8, 8), w, h)))
            pts.append((x + 18, taper_ends(x + 18, base - rnd.uniform(12, 30), w, h)))
            x += rnd.uniform(36, 60)
        pts.append((w + 20, h))
        s.path(smooth_path(pts, closed=False) + " Z", col)
    s.save(f"bg/{name}.svg")


def forest_wall(name, seed, w=1100, h=1080):
    rnd = random.Random(seed)
    s = SVG(w, h, pad_top=90, pad_side=90)
    s.path(smooth_path([(90, h), (60, 600), (110, 380), (260, 300), (w / 2, 280), (w - 260, 300), (w - 110, 380), (w - 60, 600), (w - 90, h)], closed=False) + " Z", "#2c4a35")
    for i in range(9):
        x = rnd.uniform(150, w - 150)
        tw = rnd.uniform(22, 50)
        s.path(poly_path([(x - tw / 2, h), (x - tw * 0.4, 120), (x + tw * 0.4, 120), (x + tw / 2, h)]), "#35523e")
    for layer, col in enumerate(["#2f513a", "#3b6246", "#4a7352"]):
        for i in range(10 - layer * 2):
            s.path(scallop_blob(rnd.uniform(120, w - 120), rnd.uniform(60, 300) + layer * 30, rnd.uniform(90, 170), rnd.uniform(60, 100), rnd, bumps=7, flat_bottom=0.2), col)
    for i in range(14):
        s.path(scallop_blob(rnd.uniform(120, w - 120), rnd.uniform(560, 720), rnd.uniform(60, 120), rnd.uniform(30, 50), rnd, bumps=6, flat_bottom=0.1), rnd.choice(["#355a3e", "#3e6647"]))
    s.save(f"bg/{name}.svg")


def plain(name, seed, w=1000, h=600):
    rnd = random.Random(seed)
    s = SVG(w, h)
    pts = [(-10, h)]
    for i in range(9):
        pts.append((-10 + (w + 20) * i / 8, rnd.uniform(30, 60)))
    pts.append((w + 10, h))
    s.path(smooth_path(pts, closed=False) + " Z", "#c9a65a")
    pts2 = [(-10, h)]
    for i in range(9):
        pts2.append((-10 + (w + 20) * i / 8, rnd.uniform(110, 150)))
    pts2.append((w + 10, h))
    s.path(smooth_path(pts2, closed=False) + " Z", "#b8944a")
    for i in range(30):
        x = rnd.uniform(0, w)
        y = rnd.uniform(70, 160)
        s.path(scallop_blob(x, y, rnd.uniform(8, 18), rnd.uniform(4, 6), rnd, bumps=4), "#8f8a44", opacity=0.8)
    s.save(f"bg/{name}.svg")


def main():
    # savannah
    acacia("acacia_1", 1)
    acacia("acacia_2", 2, w=620, h=440)
    acacia("acacia_3", 3, w=480, h=500)
    baobab()
    kopje("kopje_1", 21, 460, 300, [(150, 220, 120, 80), (320, 230, 110, 70), (230, 120, 90, 60), (330, 140, 50, 35)])
    kopje("kopje_2", 22, 320, 220, [(110, 160, 90, 60), (220, 170, 80, 50), (170, 90, 60, 42)])
    termite_mound()
    aloe("aloe_1", 31)
    aloe("aloe_2", 32, w=110, h=80, spike=False)
    euphorbia("euphorbia_1", 33)
    sav_bush("bush_sav_1", 41)
    sav_bush("bush_sav_2", 42, w=280, h=140)
    rock("rock_1", 51)
    rock("rock_2", 52, w=60, h=38)
    gold = ["#c79b3a", "#dcb44c", "#a8822e", "#efd27a"]
    grass_tuft("grass_1", 61, 80, 62, gold)
    grass_tuft("grass_2", 62, 100, 80, gold, n=24)
    grass_tuft("grass_3", 63, 60, 46, gold, n=12)
    grass_tuft("grass_forest", 64, 60, 36, ["#3f7a34", "#5e9c45", "#2f5a2a"], n=12)
    # forest
    forest_tree("tree_1", 71, 460, 1120, 110, "#5a4634", "#3d2f22", "#7a634c")
    forest_tree("tree_2", 72, 360, 1120, 64, "#837359", "#5e513e", "#a2927a")
    canopy("canopy_1", 81)
    canopy("canopy_2", 82, w=560, h=340)
    fern("fern_1", 91)
    fern("fern_2", 92, w=140, h=100)
    forest_bush()
    vine("vine_1", 1)
    vine("vine_2", 2, h=240)
    light_ray()
    # foreground
    fg_grass("grass_fg_1", 101)
    fg_grass("grass_fg_2", 102)
    fern("fern_fg_1", 111, w=560, h=360, cols=("#1d3a1e", "#264a26", "#183018"), outline=False, leaflet=22)
    fg_leaves()
    # backgrounds
    sun()
    kilimanjaro()
    hills("hills_sav_1", 201, 1500, 800, 40, 140, ["#a99a66", "#9c8c58"], trees=10)
    hills("hills_sav_2", 202, 1500, 800, 60, 160, ["#a39563", "#988853"], trees=8)
    plain("plain_sav_1", 301)
    plain("plain_sav_2", 302)
    forest_hills("hills_for_1", 401)
    forest_hills("hills_for_2", 402)
    forest_wall("forest_wall_1", 501)
    forest_wall("forest_wall_2", 502)
    print("svg assets written to", os.path.normpath(ROOT))


if __name__ == "__main__":
    main()
