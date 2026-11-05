#!/usr/bin/env python3
"""Generate the Fractal theme's background tile: src/assets/fractal_bg.{c,h}.

The pattern (after the theme's reference art) sits on a triangle lattice of 20 px sides and
17 px rows, the same one the clock's characters use (see tri_clock.h): orange band lines
every 8 rows, flat-topped hexagons (side 4 triangles, round left/right corners) with an
orange dot in the middle, and a fixed set of teal lattice edges inside each hexagon.
Hexagons repeat every 160 px across (3 to the screen), and every second band is shifted half
a hexagon, so one 160 x 272 px tile repeats over the whole screen. Its (0, 0) is a hexagon
centre.

Drawn 4x supersampled and box-filtered down, so the 1 px lines are antialiased.

Usage: python3 tools/gen_fractal_bg.py [--preview out.png]
"""
import argparse
import math
import os

from PIL import Image, ImageDraw

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "src", "assets")

S = 20.0          # lattice side
FH = 17.0         # lattice row height
TILE_W, TILE_H = 160, 272
SS = 4            # supersampling

BG = (26, 13, 5)
TEAL = (30, 76, 83)        # rgba(34, 128, 146, 0.55) over BG
ORANGE = (232, 89, 12)
DOT = (255, 90, 16)
ORANGE_W = 5      # orange line width at 4x: 1.25 px
DOT_R = 2.4
CORNER_R = 1.7 * S         # rounding of the hexagons' left and right corners

# Teal edges inside one hexagon, read off the reference art: (k1, j1, k2, j2) joins fine
# vertices V(k, j) = (cx + (j + k/2) * S, cy + k * FH).
HEX_EDGES = [
    (-4, 1, -3, 0), (-4, 1, -3, 1), (-4, 2, -3, 1), (-4, 2, -3, 2), (-4, 3, -3, 2), (-4, 3, -3, 3),
    (-3, -1, -3, 0), (-3, -1, -2, -1), (-3, 0, -3, 1), (-3, 0, -2, -1), (-3, 1, -2, 0), (-3, 2, -3, 3),
    (-3, 2, -2, 2), (-3, 3, -3, 4), (-3, 3, -2, 3), (-3, 4, -2, 3), (-2, -2, -2, -1), (-2, -2, -1, -2),
    (-2, -1, -2, 0), (-2, 0, -2, 1), (-2, 0, -1, -1), (-2, 1, -2, 2), (-2, 1, -1, 0), (-2, 1, -1, 1),
    (-2, 2, -2, 3), (-2, 2, -1, 2), (-2, 3, -2, 4), (-2, 4, -1, 3), (-1, -3, -1, -2), (-1, -3, 0, -3),
    (-1, -2, 0, -3), (-1, -2, 0, -2), (-1, -1, -1, 0), (-1, -1, 0, -2), (-1, -1, 0, -1), (-1, 0, -1, 1),
    (-1, 0, 0, -1), (-1, 1, -1, 2), (-1, 1, 0, 1), (-1, 2, 0, 1), (-1, 2, 0, 2), (-1, 3, -1, 4),
    (-1, 3, 0, 2), (-1, 3, 0, 3), (-1, 4, 0, 3), (0, -3, 1, -4), (0, -3, 1, -3), (0, -2, 1, -3),
    (0, -2, 1, -2), (0, -1, 1, -2), (0, -1, 1, -1), (0, 1, 1, 0), (0, 1, 1, 1), (0, 2, 1, 1),
    (0, 2, 1, 2), (0, 3, 1, 2), (0, 3, 1, 3), (1, -4, 1, -3), (1, -3, 2, -4), (1, -2, 1, -1),
    (1, -2, 2, -2), (1, -1, 1, 0), (1, -1, 2, -1), (1, 0, 1, 1), (1, 0, 2, -1), (1, 1, 2, 0),
    (1, 2, 1, 3), (1, 2, 2, 2), (2, -4, 2, -3), (2, -3, 2, -2), (2, -3, 3, -4), (2, -3, 3, -3),
    (2, -2, 2, -1), (2, -2, 3, -2), (2, -1, 2, 0), (2, 0, 2, 1), (2, 0, 3, -1), (2, 1, 2, 2),
    (2, 1, 3, 0), (2, 1, 3, 1), (3, -4, 3, -3), (3, -3, 3, -2), (3, -3, 4, -3), (3, -2, 4, -3),
    (3, -2, 4, -2), (3, -1, 3, 0), (3, -1, 4, -2), (3, -1, 4, -1), (3, 0, 3, 1), (3, 0, 4, -1),
]


def hex_side(cx, cy, side):
    """One slanted side of a hexagon (side -1 left, 1 right) as a polyline, its corner rounded."""
    top = (cx + side * 2 * S, cy - 4 * FH)
    corner = (cx + side * 4 * S, cy)
    bottom = (cx + side * 2 * S, cy + 4 * FH)
    # Tangent circle in the corner (what canvas arcTo draws).
    u1 = (top[0] - corner[0], top[1] - corner[1])
    u2 = (bottom[0] - corner[0], bottom[1] - corner[1])
    l1, l2 = math.hypot(*u1), math.hypot(*u2)
    u1, u2 = (u1[0] / l1, u1[1] / l1), (u2[0] / l2, u2[1] / l2)
    half = math.acos(u1[0] * u2[0] + u1[1] * u2[1]) / 2
    t = CORNER_R / math.tan(half)
    p1 = (corner[0] + u1[0] * t, corner[1] + u1[1] * t)
    p2 = (corner[0] + u2[0] * t, corner[1] + u2[1] * t)
    bis = (u1[0] + u2[0], u1[1] + u2[1])
    bl = math.hypot(*bis)
    d = CORNER_R / math.sin(half)
    centre = (corner[0] + bis[0] / bl * d, corner[1] + bis[1] / bl * d)
    a1 = math.atan2(p1[1] - centre[1], p1[0] - centre[0])
    a2 = math.atan2(p2[1] - centre[1], p2[0] - centre[0])
    if side > 0:  # sweep the short way round, through the corner
        while a2 < a1:
            a2 += 2 * math.pi
    else:
        while a2 > a1:
            a2 -= 2 * math.pi
    arc = [(centre[0] + CORNER_R * math.cos(a1 + (a2 - a1) * i / 16),
            centre[1] + CORNER_R * math.sin(a1 + (a2 - a1) * i / 16)) for i in range(17)]
    return [top] + arc + [bottom]


def draw_pattern(w, h, ox, oy):
    """The pattern on a w x h image, with a hexagon centre at (ox, oy)."""
    img = Image.new("RGB", (w * SS, h * SS), BG)
    d = ImageDraw.Draw(img)
    sc = lambda p: (p[0] * SS, p[1] * SS)
    centres = []
    for n in range(-2, int(h / TILE_H) + 3):
        for m in range(-2, int(w / TILE_W) + 3):
            centres.append((ox + m * TILE_W, oy + n * TILE_H))
            centres.append((ox + m * TILE_W + TILE_W / 2, oy + n * TILE_H + TILE_H / 2))
    for cx, cy in centres:
        for k1, j1, k2, j2 in HEX_EDGES:
            a = (cx + (j1 + k1 / 2) * S, cy + k1 * FH)
            b = (cx + (j2 + k2 / 2) * S, cy + k2 * FH)
            d.line([sc(a), sc(b)], fill=TEAL, width=SS)
    for n in range(-4, int(h / (TILE_H / 2)) + 4):  # band lines: the hexagons' tops and bottoms
        y = oy + 4 * FH + n * TILE_H / 2
        d.line([(0, y * SS), (w * SS, y * SS)], fill=ORANGE, width=ORANGE_W)
    for cx, cy in centres:
        for side in (-1, 1):
            d.line([sc(p) for p in hex_side(cx, cy, side)], fill=ORANGE, width=ORANGE_W, joint="curve")
    for cx, cy in centres:
        d.ellipse([(cx - DOT_R) * SS, (cy - DOT_R) * SS, (cx + DOT_R) * SS, (cy + DOT_R) * SS], fill=DOT)
    return img.resize((w, h), Image.BOX)


def rgb565(p):
    return ((p[0] >> 3) << 11) | ((p[1] >> 2) << 5) | (p[2] >> 3)


def write_c(tile):
    px = tile.load()
    h = [
        "// GENERATED by tools/gen_fractal_bg.py -- do not edit.",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "#ifdef __cplusplus",
        'extern "C" {',
        "#endif",
        "",
        f"#define FRACTAL_BG_W {TILE_W}",
        f"#define FRACTAL_BG_H {TILE_H}",
        "",
        "// One repeat of the Fractal background, RGB565, a hexagon centre at (0, 0).",
        "extern const uint16_t fractal_bg[FRACTAL_BG_H][FRACTAL_BG_W];",
        "",
        "#ifdef __cplusplus",
        "}",
        "#endif",
    ]
    c = ["// GENERATED by tools/gen_fractal_bg.py -- do not edit.", '#include "fractal_bg.h"', "",
         "const uint16_t fractal_bg[FRACTAL_BG_H][FRACTAL_BG_W] = {"]
    for y in range(TILE_H):
        row = [f"0x{rgb565(px[x, y]):04x}" for x in range(TILE_W)]
        c.append("  {" + ", ".join(row) + "},")
    c.append("};")
    with open(os.path.join(OUT_DIR, "fractal_bg.h"), "w") as f:
        f.write("\n".join(h) + "\n")
    with open(os.path.join(OUT_DIR, "fractal_bg.c"), "w") as f:
        f.write("\n".join(c) + "\n")


def main():
    ap = argparse.ArgumentParser(description=__doc__.split("\n")[0])
    ap.add_argument("--preview", help="also save the tile repeated over a 480x320 screen to this PNG")
    args = ap.parse_args()
    # Draw a 3x3 block and keep the middle, so lines that cross the tile's edges wrap cleanly.
    big = draw_pattern(3 * TILE_W, 3 * TILE_H, TILE_W, TILE_H)
    tile = big.crop((TILE_W, TILE_H, 2 * TILE_W, 2 * TILE_H))
    write_c(tile)
    if args.preview:
        screen = Image.new("RGB", (480, 320))
        ox, oy = 240, 100  # where the clock face centres a hexagon
        for y in range(320):
            for x in range(480):
                screen.putpixel((x, y), tile.getpixel(((x - ox) % TILE_W, (y - oy) % TILE_H)))
        screen.save(args.preview)
    print(f"wrote {TILE_W}x{TILE_H} tile to src/assets/fractal_bg.c")


if __name__ == "__main__":
    main()
