#!/usr/bin/env python3
"""Generate the terrain tile atlas: game/assets/tiles/terrain.png

Atlas: 6 x 7 cells of 96x96. Each cell holds a 64x64 tile at (16, 32) with
overhang room above (grass) and to the sides (organic edges).

Rows (biome b: 0 savannah, 1 forest):
  3b+0  top:    TL, T0, T1, T2, TR, T-single
  3b+1  middle: L,  F0, F1, F2, R,  LR-single
  3b+2  bottom: BL, B0, B1, B2, BR, B-single
  6     one-way platforms: savannah rock L,M,R | forest log L,M,R

Drawn at 4x and downsampled for smooth antialiased edges.
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFilter
from scipy import ndimage

SS = 4
CELL = 96
T = 64
OX, OY = 16, 32  # tile origin inside cell
C = CELL * SS

OUT = os.path.join(os.path.dirname(__file__), "..", "game", "assets", "tiles", "terrain.png")


def hexc(h, a=255):
    h = h.lstrip("#")
    return (int(h[0:2], 16), int(h[2:4], 16), int(h[4:6], 16), a)


PAL = {
    0: dict(  # savannah: Tanzanian red earth, golden grass
        soil=hexc("b8662f"), soil_dark=hexc("944b22"), soil_light=hexc("cf8146"),
        strata=hexc("a3552a"), pebble=hexc("dca476"), pebble_dark=hexc("7a3d1c"),
        rim=hexc("4a2412"), shadow=hexc("7e3e1d"),
        grass=[hexc("a8822e"), hexc("c79b3a"), hexc("dcb44c"), hexc("efd27a")],
        grass_base=hexc("b48c34"),
    ),
    1: dict(  # forest: dark loam, moss and leaf litter
        soil=hexc("5d3c25"), soil_dark=hexc("452b19"), soil_light=hexc("74503a"),
        strata=hexc("503320"), pebble=hexc("8a6a52"), pebble_dark=hexc("2e1c10"),
        rim=hexc("1e120a"), shadow=hexc("3c2616"),
        grass=[hexc("2f5a1c"), hexc("437a28"), hexc("5f9a35"), hexc("8cc052")],
        grass_base=hexc("3f6e24"),
    ),
}


def periodic_noise(shape, seed, octaves=((4, 1.0), (8, 0.5), (16, 0.25))):
    """Noise periodic over the 64px tile (in supersampled pixels) in both axes."""
    rng = np.random.default_rng(seed)
    h, w = shape
    yy, xx = np.mgrid[0:h, 0:w].astype(np.float32)
    out = np.zeros(shape, np.float32)
    P = T * SS
    for freq, amp in octaves:
        for _ in range(6):
            fx = rng.integers(-freq, freq + 1)
            fy = rng.integers(-freq, freq + 1)
            ph = rng.uniform(0, 2 * math.pi)
            out += amp * np.sin(2 * math.pi * (fx * xx + fy * yy) / P + ph)
    out /= np.abs(out).max() + 1e-6
    return out


def smooth_1d(n, seed, amp, period=None, freq=3):
    rng = np.random.default_rng(seed)
    x = np.arange(n, dtype=np.float32)
    out = np.zeros(n, np.float32)
    L = period or n
    for k in range(1, freq + 1):
        out += rng.uniform(-1, 1) / k * np.sin(2 * math.pi * k * x / L + rng.uniform(0, 6.28))
    out /= np.abs(out).max() + 1e-6
    return out * amp


def lerp_col(a, b, t):
    return tuple(int(a[i] + (b[i] - a[i]) * t) for i in range(4))


def soil_texture(b, seed):
    """RGBA soil texture covering the full cell, periodic in tile coordinates."""
    p = PAL[b]
    H = W = C
    # tile-periodic coordinates: shift so the tile origin is at 0
    yy, xx = np.mgrid[0:H, 0:W].astype(np.float32)
    n = periodic_noise((H, W), 100 + b)  # same for every tile -> seamless
    n = np.roll(n, (OY * SS, OX * SS), axis=(0, 1))
    ty = ((yy - OY * SS) % (T * SS)) / (T * SS)
    base = np.array(p["soil"][:3], np.float32)
    dark = np.array(p["soil_dark"][:3], np.float32)
    light = np.array(p["soil_light"][:3], np.float32)
    strata = np.array(p["strata"][:3], np.float32)
    img = np.zeros((H, W, 3), np.float32) + base
    t = np.clip(n * 0.5 + 0.5, 0, 1)[..., None]
    img = img * (1 - t * 0.35) + dark * (t * 0.35)
    img = img * (1 - (1 - t) * 0.25) + light * ((1 - t) * 0.25)
    # wavy horizontal strata
    band = np.sin(2 * math.pi * (ty * 2 + n * 0.08)) > 0.82
    img[band] = img[band] * 0.4 + strata * 0.6
    rgba = np.concatenate([img, np.full((H, W, 1), 255, np.float32)], axis=2)
    return Image.fromarray(rgba.clip(0, 255).astype(np.uint8), "RGBA")


def draw_pebbles(d, b, seed, region):
    p = PAL[b]
    rng = np.random.default_rng(seed)
    x0, y0, x1, y1 = region
    for _ in range(rng.integers(2, 5)):
        cx = rng.uniform(x0 + 8, x1 - 8) * SS
        cy = rng.uniform(y0 + 8, y1 - 8) * SS
        rx = rng.uniform(2, 4.5) * SS
        ry = rx * rng.uniform(0.55, 0.8)
        d.ellipse([cx - rx, cy - ry + SS, cx + rx, cy + ry + SS], fill=p["pebble_dark"])
        d.ellipse([cx - rx, cy - ry, cx + rx, cy + ry], fill=p["pebble"])
    if b == 1:  # roots
        for _ in range(rng.integers(0, 2)):
            x = rng.uniform(x0 + 10, x1 - 10) * SS
            y = rng.uniform(y0 + 10, y1 - 10) * SS
            pts = [(x, y)]
            for k in range(5):
                x += rng.uniform(4, 8) * SS
                y += rng.uniform(-3, 3) * SS
                pts.append((x, y))
            d.line(pts, fill=hexc("2e1c10"), width=3 * SS, joint="curve")
            d.line(pts, fill=hexc("7b5a3e"), width=int(1.5 * SS), joint="curve")


def grass_blades(d, b, seed, x_from, x_to, base_y, edge_l, edge_r, density=1.0):
    p = PAL[b]
    rng = np.random.default_rng(seed)
    cols = p["grass"]
    n = int((x_to - x_from) * 0.9 * density)
    blades = []
    for _ in range(n):
        x = rng.uniform(x_from, x_to)
        if b == 0:
            h = rng.uniform(5, 19)
            lean = rng.uniform(-6, 6)
            w = rng.uniform(1.6, 3.0)
        else:
            h = rng.uniform(3, 10)
            lean = rng.uniform(-4, 4)
            w = rng.uniform(2.0, 3.5)
        # droop over exposed sides
        if edge_l and x < OX + 6:
            lean -= 6
            h *= 0.8
        if edge_r and x > OX + T - 6:
            lean += 6
            h *= 0.8
        blades.append((x, h, lean, w, rng.integers(0, len(cols))))
    blades.sort(key=lambda bl: bl[4])  # darker first
    for x, h, lean, w, ci in blades:
        by = base_y(x) + 2
        tip = (x + lean, by - h)
        mid = (x + lean * 0.35 - w * 0.2, by - h * 0.5)
        poly = [(x - w, by), (mid[0] - w * 0.4, mid[1]), tip, (mid[0] + w * 0.4, mid[1]), (x + w, by)]
        d.polygon([(px * SS, py * SS) for px, py in poly], fill=cols[ci])


def make_tile(b, top, left, right, bottom, variant):
    p = PAL[b]
    seed = 1000 * b + 100 * variant + 8 * top + 4 * left + 2 * right + bottom
    # ---- soil mask ----
    yy, xx = np.mgrid[0:C, 0:C].astype(np.float32) / SS
    mask = (xx >= OX) & (xx < OX + T) & (yy >= OY) & (yy < OY + T)
    ys = np.arange(C) / SS
    xs = np.arange(C) / SS
    if left:
        edge = OX + 3 + smooth_1d(C, seed + 1, 2.0, freq=3)
        mask &= xx >= edge[(yy * SS).astype(int).clip(0, C - 1)]
    if right:
        edge = OX + T - 3 + smooth_1d(C, seed + 2, 2.0, freq=3)
        mask &= xx <= edge[(yy * SS).astype(int).clip(0, C - 1)]
    if top:
        # soil starts a little below the tile top (grass sits over it)
        edge = OY + 4 + smooth_1d(C, seed + 3, 1.0, period=T * SS, freq=2)
        mask &= yy >= edge[(xx * SS).astype(int).clip(0, C - 1)]
    if bottom:
        edge = OY + T - 4 + smooth_1d(C, seed + 4, 2.5, freq=4)
        mask &= yy <= edge[(xx * SS).astype(int).clip(0, C - 1)]
    # rounded corners where two exposed sides meet
    R = 10.0
    for ex, ey, cx, cy in ((left, top, OX + R, OY + R), (right, top, OX + T - R, OY + R),
                           (left, bottom, OX + R, OY + T - R), (right, bottom, OX + T - R, OY + T - R)):
        if ex and ey:
            sx = -1 if cx < OX + T / 2 else 1
            sy = -1 if cy < OY + T / 2 else 1
            corner = ((xx - cx) * sx > 0) & ((yy - cy) * sy > 0)
            mask &= ~(corner & (((xx - cx) ** 2 + (yy - cy) ** 2) > R * R))

    soil = soil_texture(b, seed)
    sd = ImageDraw.Draw(soil)
    draw_pebbles(sd, b, seed, (OX, OY + (14 if top else 0), OX + T, OY + T))

    arr = np.array(soil).astype(np.float32)
    # cel shadow under the grass line and along exposed sides
    shadow = np.array(p["shadow"][:3], np.float32)
    dist_in = ndimage.distance_transform_edt(mask) / SS
    if top:
        k = ((yy - OY) < 18) & ((yy - OY) > 4)
        f = np.clip(1 - (yy - OY - 4) / 14, 0, 1) * 0.55
        arr[..., :3] = np.where(k[..., None], arr[..., :3] * (1 - f[..., None]) + shadow * f[..., None], arr[..., :3])
    # rim: dark outline on exposed edges only
    exposed = np.zeros_like(mask)
    if left: exposed |= xx < OX + 8
    if right: exposed |= xx > OX + T - 8
    if bottom: exposed |= yy > OY + T - 10
    if top: exposed |= yy < OY + 10
    rim = mask & (dist_in < 2.2) & exposed
    arr[rim] = np.array(p["rim"], np.float32)
    inner = mask & (dist_in >= 2.2) & (dist_in < 6) & exposed & ~((yy < OY + 10) & bool(top))
    arr[inner, :3] = arr[inner, :3] * 0.78
    arr[..., 3] = np.where(mask, 255, 0)
    img = Image.fromarray(arr.clip(0, 255).astype(np.uint8), "RGBA")

    d = ImageDraw.Draw(img)
    if top:
        # grass/moss band
        gseed = seed + 7
        wav = smooth_1d(C, gseed, 1.2, period=T * SS, freq=2)

        def base_y(x):
            i = int(min(max(x * SS, 0), C - 1))
            return OY + 2 + wav[i]

        x0 = OX - (6 if not left else -2)
        x1 = OX + T + (6 if not right else -2)
        band = []
        for x in np.linspace(x0, x1, 40):
            band.append((x * SS, (base_y(x) - 1) * SS))
        for x in np.linspace(x1, x0, 40):
            band.append((x * SS, (base_y(x) + (9 if b == 0 else 11) + 2 * math.sin(x * 0.7)) * SS))
        d.polygon(band, fill=p["grass_base"])
        if left:
            d.ellipse([(OX - 1) * SS, (OY) * SS, (OX + 9) * SS, (OY + 13) * SS], fill=p["grass_base"])
        if right:
            d.ellipse([(OX + T - 9) * SS, (OY) * SS, (OX + T + 1) * SS, (OY + 13) * SS], fill=p["grass_base"])
        # dark rim under the grass band edge (cartoon line)
        under = [(x * SS, (base_y(x) + (9 if b == 0 else 11) + 2 * math.sin(x * 0.7)) * SS) for x in np.linspace(x0 + 3, x1 - 3, 40)]
        d.line(under, fill=lerp_col(p["rim"], p["grass_base"], 0.35), width=int(1.6 * SS))
        if b == 1:
            # leaf litter
            rng = np.random.default_rng(seed + 11)
            for _ in range(5):
                cx, cy = rng.uniform(x0 + 4, x1 - 4), base_y(0) + rng.uniform(2, 8)
                col = [hexc("8a5a2a"), hexc("a8722e"), hexc("6e4420")][rng.integers(0, 3)]
                r = rng.uniform(1.8, 3.2)
                d.ellipse([(cx - r * 1.6) * SS, (cy - r) * SS, (cx + r * 1.6) * SS, (cy + r) * SS], fill=col)
        grass_blades(d, b, gseed, x0 + 1, x1 - 1, base_y, left, right, density=1.2 if b == 0 else 0.9)
        # top outline along the blades' base on exposed tops (subtle)
    if bottom and b == 1:
        rng = np.random.default_rng(seed + 21)
        for _ in range(rng.integers(1, 3)):
            x = rng.uniform(OX + 10, OX + T - 10)
            y = OY + T - 6
            pts = [(x * SS, y * SS)]
            for k in range(4):
                x += rng.uniform(-3, 3)
                y += rng.uniform(3, 6)
                pts.append((x * SS, min(y, CELL - 2) * SS))
            d.line(pts, fill=hexc("2a1a0e"), width=int(2.4 * SS), joint="curve")

    return img.resize((CELL, CELL), Image.LANCZOS)


def make_platform(b, part):
    """One-way platform piece. part: 0 left, 1 middle, 2 right."""
    img = Image.new("RGBA", (C, C), (0, 0, 0, 0))
    d = ImageDraw.Draw(img)
    rng = np.random.default_rng(500 + b * 10 + part)
    x0 = OX + (6 if part == 0 else -2)
    x1 = OX + T - (6 if part == 2 else -2)
    top = OY + 1
    if b == 0:
        # flat sandstone/granite slab
        rim, body, hi, dark = hexc("3e2a1c"), hexc("a08668"), hexc("c8b08e"), hexc("7a644c")
        bot = OY + 22
        pts = [(x0, top + 3)]
        for x in np.linspace(x0, x1, 10):
            pts.append((x, top + rng.uniform(-0.5, 1)))
        pts.append((x1, top + 3))
        for x in np.linspace(x1, x0, 10):
            pts.append((x, bot + rng.uniform(-4, 3) - (8 if (part == 0 and x < x0 + 8) or (part == 2 and x > x1 - 8) else 0)))
        P = [(x * SS, y * SS) for x, y in pts]
        d.polygon(P, fill=body)
        # under-shade
        d.polygon([(x * SS, (y + 0) * SS) for x, y in pts[len(pts) // 2:]] + [(x1 * SS, (top + 12) * SS), (x0 * SS, (top + 12) * SS)], fill=dark)
        d.line([(x * SS, (top + 3) * SS) for x in np.linspace(x0 + 3, x1 - 3, 8)], fill=hi, width=2 * SS)
        for _ in range(2):
            cx = rng.uniform(x0 + 8, x1 - 8)
            d.line([(cx * SS, (top + 8) * SS), ((cx + rng.uniform(-4, 4)) * SS, (top + 16) * SS)], fill=dark, width=int(1.5 * SS))
        d.line(P + [P[0]], fill=rim, width=int(2.2 * SS), joint="curve")
        # a few grass blades
        grass_blades(d, 0, 600 + part, x0 + 4, x1 - 4, lambda x: top + 1, False, False, density=0.25)
    else:
        # mossy log
        rim, bark, bark_d, bark_l = hexc("1e120a"), hexc("6b4a30"), hexc("4a321f"), hexc("8a6644")
        r = 13
        cy = OY + r + 1
        xa = x0 + (r if part == 0 else 0)
        xb = x1 - (r if part == 2 else 0)
        d.rectangle([xa * SS, (cy - r) * SS, xb * SS, (cy + r) * SS], fill=bark)
        d.rectangle([xa * SS, (cy + 3) * SS, xb * SS, (cy + r) * SS], fill=bark_d)
        for _ in range(4):
            yy = cy + rng.uniform(-9, 9)
            xs = rng.uniform(xa, xb - 12)
            d.line([(xs * SS, yy * SS), ((xs + rng.uniform(8, 20)) * SS, (yy + rng.uniform(-1, 1)) * SS)], fill=bark_d if yy < cy else rim, width=int(1.4 * SS))
        d.line([(xa * SS, (cy - r) * SS), (xb * SS, (cy - r) * SS)], fill=rim, width=int(2.2 * SS))
        d.line([(xa * SS, (cy + r) * SS), (xb * SS, (cy + r) * SS)], fill=rim, width=int(2.2 * SS))
        if part in (0, 2):
            ex = x0 + r if part == 0 else x1 - r
            d.ellipse([(ex - r * 0.6) * SS, (cy - r) * SS, (ex + r * 0.6) * SS, (cy + r) * SS], fill=hexc("b48a5c"), outline=rim, width=int(2.2 * SS))
            for k in (0.45, 0.2):
                d.ellipse([(ex - r * 0.6 * k * 2) * SS, (cy - r * k * 2) * SS, (ex + r * 0.6 * k * 2) * SS, (cy + r * k * 2) * SS], outline=hexc("8a6238"), width=int(1.2 * SS))
        # moss on top
        moss = [(x * SS, (cy - r - 1 + math.sin(x * 0.5) * 0.8) * SS) for x in np.linspace(xa + 1, xb - 1, 20)]
        moss += [(x * SS, (cy - r + 4 + math.sin(x * 0.9) * 1.5) * SS) for x in np.linspace(xb - 1, xa + 1, 20)]
        d.polygon(moss, fill=hexc("4f8a2e"))
        grass_blades(d, 1, 700 + part, xa + 2, xb - 2, lambda x: cy - r, False, False, density=0.4)
    return img.resize((CELL, CELL), Image.LANCZOS)


def main():
    atlas = Image.new("RGBA", (CELL * 6, CELL * 7), (0, 0, 0, 0))
    for b in (0, 1):
        for row, (top, bottom) in enumerate(((True, False), (False, False), (False, True))):
            for col in range(6):
                left = col in (0, 5)
                right = col in (4, 5)
                variant = col - 1 if 1 <= col <= 3 else 0
                tile = make_tile(b, top, left, right, bottom, variant)
                atlas.alpha_composite(tile, (col * CELL, (b * 3 + row) * CELL))
        for part in range(3):
            atlas.alpha_composite(make_platform(b, part), ((b * 3 + part) * CELL, 6 * CELL))
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    atlas.save(OUT, optimize=True)
    print("wrote", os.path.normpath(OUT))


if __name__ == "__main__":
    main()
