#!/usr/bin/env python3
"""Generate the Cheese Chase sprites (src/assets/cheese_sprites.{c,h}).

The sprites are original pixel art, drawn below as 12 x 12 grids of characters:
'.' transparent, 'a' / 'b' / 'c' palette colours 1-3, picked when drawing. Each sprite
is stored as one uint32_t per row, 2 bits per pixel, pixel 0 in the low bits. The engine
draws them at 2x, centred on the actor.

Usage: python3 tools/gen_cheese_sprites.py [--preview OUT.png]   (--preview needs Pillow)
"""
import argparse
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT_DIR = os.path.join(ROOT, "src", "assets")
SIZE = 12

# ---- The mouse: a 1 grey, b 2 pink (ears, nose, feet, tail), c 3 eye ----

# Side view, facing right; two strides.
MOUSE_RIGHT = [
    [
        "............",
        "........bb..",
        ".......baab.",
        ".......baab.",
        "....aaaaaa..",
        "..aaaaaaacaa",
        ".aaaaaaaaaab",
        ".aaaaaaaaaa.",
        "b.aaaaaaaa..",
        "b..b.b..b.b.",
        ".b..........",
        "............",
    ],
    [
        "............",
        "........bb..",
        ".......baab.",
        ".......baab.",
        "....aaaaaa..",
        "..aaaaaaacaa",
        ".aaaaaaaaaab",
        ".aaaaaaaaaa.",
        ".baaaaaaaa..",
        "b..bb...bb..",
        "b...........",
        "............",
    ],
]

# Seen from above, facing up; feet and tail swap sides between strides.
MOUSE_UP = [
    [
        ".....bb.....",
        ".....aa.....",
        "....aaaa....",
        "...caaaac...",
        ".bbbaaaabbb.",
        ".bbbaaaabbb.",
        "..baaaaaab..",
        "...aaaaaa...",
        ".baaaaaaaa..",
        "..aaaaaaaa..",
        "...aaaaaab..",
        ".....b......",
    ],
    [
        ".....bb.....",
        ".....aa.....",
        "....aaaa....",
        "...caaaac...",
        ".bbbaaaabbb.",
        ".bbbaaaabbb.",
        "..baaaaaab..",
        "...aaaaaa...",
        "..aaaaaaaab.",
        "..aaaaaaaa..",
        "..baaaaaa...",
        "......b.....",
    ],
]

# ---- A cat: a 1 fur, b 2 eyes, c 3 markings (stripes, nose, pupils) ----

CAT_RIGHT = [
    [
        "............",
        ".a......a..a",
        "a.......aaaa",
        "a.......aaba",
        "a.......aaac",
        ".aaaaaaaaaa.",
        ".acaacaacaa.",
        ".aaaaaaaaa..",
        ".aaaaaaaaa..",
        ".a.a....a.a.",
        ".a.a....a.a.",
        "............",
    ],
    [
        "............",
        "a.......a..a",
        "a.......aaaa",
        "a.......aaba",
        ".a......aaac",
        ".aaaaaaaaaa.",
        ".acaacaacaa.",
        ".aaaaaaaaa..",
        ".aaaaaaaaa..",
        "..aa....aa..",
        "..a.a..a.a..",
        "............",
    ],
]

# Front view (walking down) and back view (walking up).
CAT_DOWN = [
    [
        "..a......a..",
        "..aa....aa..",
        "..aaaaaaaa..",
        "..abcaacba..",
        "..aaaccaaa..",
        "...aaaaaa...",
        "..aaaaaaaa.a",
        "..acaaaaca.a",
        "..aaaaaaaaa.",
        "..aaaaaaaa..",
        "..aa....aa..",
        "............",
    ],
    [
        "..a......a..",
        "..aa....aa..",
        "..aaaaaaaa..",
        "..abcaacba..",
        "..aaaccaaa..",
        "...aaaaaa...",
        "a.aaaaaaaa..",
        "a.acaaaaca..",
        ".aaaaaaaaa..",
        "..aaaaaaaa..",
        "...aa..aa...",
        "............",
    ],
]

CAT_UP = [
    [
        "..a......a..",
        "..aa....aa..",
        "..aaaaaaaa..",
        "..aacaacaa..",
        "..aaaaaaaa..",
        "...aaaaaa...",
        "..aaaaaaaa..",
        "..acaccaca..",
        "..aaaaaaaa..",
        "..aaaaaaaa..",
        "..a..a...a..",
        ".....a......",
    ],
    [
        "..a......a..",
        "..aa....aa..",
        "..aaaaaaaa..",
        "..aacaacaa..",
        "..aaaaaaaa..",
        "...aaaaaa...",
        "..aaaaaaaa..",
        "..acaccaca..",
        "..aaaaaaaa..",
        "..aaaaaaaa..",
        "..a...a..a..",
        "......a.....",
    ],
]

# A cat the mouse soaked and then tagged, dazed, on its way back to its basket: X eyes,
# stars going round. a 1 fur, b 2 stars, c 3 eyes and nose.
DAZED = [
    [
        ".b........b.",
        "bbb......bbb",
        ".b...b....b.",
        "..a.....a...",
        ".aa.....aa..",
        ".aaaaaaaaaa.",
        ".acacaacaca.",
        ".aacaaaacaa.",
        ".acacaacaca.",
        ".aaaaccaaaa.",
        "..aaaaaaaa..",
        "............",
    ],
    [
        ".....b......",
        "....bbb.....",
        ".b...b....b.",
        "..a.....a...",
        ".aa.....aa..",
        ".aaaaaaaaaa.",
        ".acacaacaca.",
        ".aacaaaacaa.",
        ".acacaacaca.",
        ".aaaaccaaaa.",
        "..aaaaaaaa..",
        "............",
    ],
]


def grid(rows):
    assert len(rows) == SIZE and all(len(r) == SIZE for r in rows), rows
    return [[".abc".index(ch) for ch in r] for r in rows]


def mirror(px):
    return [list(reversed(r)) for r in px]


def flip(px):
    return [list(r) for r in reversed(px)]


def puff(spread, size, hollow):
    """A dust cloud: six round puffs `spread` px out from the centre, `size` px across,
    with the middle cleared out to `hollow` px as it breaks up."""
    import math

    px = [[0] * SIZE for _ in range(SIZE)]
    centres = [(spread * math.cos(math.radians(a)), spread * math.sin(math.radians(a))) for a in range(30, 390, 60)]
    for r in range(SIZE):
        for c in range(SIZE):
            x, y = c + 0.5 - 6, r + 0.5 - 6
            if (x * x + y * y) ** 0.5 < hollow:
                continue
            if any((x - cx) ** 2 + (y - cy) ** 2 <= size * size for cx, cy in centres):
                px[r][c] = 1
    return px


def sprites():
    right = [grid(g) for g in MOUSE_RIGHT]
    up = [grid(g) for g in MOUSE_UP]
    mouse_dirs = [right, [mirror(p) for p in right], up, [flip(p) for p in up]]  # right, left, up, down
    mouse = [p for d in mouse_dirs for p in d]

    cat_right = [grid(g) for g in CAT_RIGHT]
    cat_dirs = [cat_right, [mirror(p) for p in cat_right], [grid(g) for g in CAT_UP], [grid(g) for g in CAT_DOWN]]
    cat = [p for d in cat_dirs for p in d]

    # Caught: the mouse spins round, then vanishes in a puff of dust.
    spin = [mouse_dirs[d][0] for d in (0, 3, 1, 2, 0, 3)]
    dust = [puff(1.5, 1.6, 0), puff(2.5, 2.0, 0), puff(3.5, 1.8, 2), puff(4.3, 1.2, 3.5), puff(5.0, 0.7, 4.5)]
    return {
        "mouse": mouse,
        "caught": spin + dust,
        "cat": cat,
        "dazed": [grid(g) for g in DAZED],
    }


NOTES = {
    "mouse": "two strides per direction",
    "caught": "the mouse spins, then a puff of dust",
    "cat": "two strides per direction",
    "dazed": "two frames, any direction",
}


def pack(px):
    out = []
    for line in px:
        v = 0
        for c, p in enumerate(line):
            v |= p << (2 * c)
        out.append(v)
    return out


def write_c(sp):
    h = [
        "// GENERATED by tools/gen_cheese_sprites.py -- do not edit.",
        "#pragma once",
        "#include <stdint.h>",
        "",
        "#ifdef __cplusplus",
        'extern "C" {',
        "#endif",
        "",
        f"#define CHEESE_SPRITE_SIZE {SIZE}",
        "",
        "// One row per uint32_t, 2 bits per pixel, pixel 0 in the low bits: 0 = transparent,",
        "// 1-3 = colours picked when drawing. Mouse, caught: 1 fur, 2 pink, 3 eye. Cats: 1 fur,",
        "// 2 eyes, 3 markings. Dazed: 1 fur, 2 stars, 3 eyes.",
        "typedef uint32_t cheese_sprite[CHEESE_SPRITE_SIZE];",
        "",
        "// Directions are ordered right, left, up, down; two frames each.",
    ]
    c = [
        "// GENERATED by tools/gen_cheese_sprites.py -- do not edit.",
        '#include "cheese_sprites.h"',
        "",
    ]
    for name, frames in sp.items():
        sym, count = f"cheese_{name}_sprites", f"CHEESE_{name.upper()}_COUNT"
        h.append(f"#define {count} {len(frames)}  // {NOTES[name]}")
        h.append(f"extern const cheese_sprite {sym}[{count}];")
        c.append(f"const cheese_sprite {sym}[{count}] = {{")
        for px in frames:
            c.append("  {" + ", ".join(f"0x{v:06x}" for v in pack(px)) + "},")
        c.append("};")
        c.append("")
    h += ["", "#ifdef __cplusplus", "}", "#endif"]
    with open(os.path.join(OUT_DIR, "cheese_sprites.h"), "w") as f:
        f.write("\n".join(h) + "\n")
    with open(os.path.join(OUT_DIR, "cheese_sprites.c"), "w") as f:
        f.write("\n".join(c))


def write_preview(sp, path):
    from PIL import Image

    cols = {
        "mouse": [(0, 0, 0), (180, 180, 188), (240, 160, 176), (16, 16, 16)],
        "caught": [(0, 0, 0), (180, 180, 188), (240, 160, 176), (16, 16, 16)],
        "cat": [(0, 0, 0), (224, 138, 58), (142, 224, 90), (138, 74, 26)],
        "dazed": [(0, 0, 0), (112, 69, 35), (255, 224, 96), (16, 16, 16)],
    }
    s = 6
    width = max(len(v) for v in sp.values())
    img = Image.new("RGB", (width * 14 * s, len(sp) * 14 * s), (0, 0, 0))
    for y, (name, frames) in enumerate(sp.items()):
        for x, px in enumerate(frames):
            for r in range(SIZE):
                for c in range(SIZE):
                    if px[r][c]:
                        x0, y0 = (x * 14 + 1 + c) * s, (y * 14 + 1 + r) * s
                        for dy in range(s):
                            for dx in range(s):
                                img.putpixel((x0 + dx, y0 + dy), cols[name][px[r][c]])
    img.save(path)


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--preview", help="also write an enlarged preview PNG here")
    args = ap.parse_args()
    sp = sprites()
    if args.preview:
        write_preview(sp, args.preview)
    write_c(sp)


if __name__ == "__main__":
    main()
