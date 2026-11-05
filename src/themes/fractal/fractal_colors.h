#pragma once

#include <stdint.h>

// Colours for the Fractal faces and palette (the background's own are baked into
// assets/fractal_bg.c by tools/gen_fractal_bg.py).
#define FRACTAL_BG 0x1a0d05
#define FRACTAL_HI_TOP 0xffba3c    // bright facet, top to bottom
#define FRACTAL_HI_BOT 0xff780a
#define FRACTAL_LO_TOP 0xe27c18    // darker amber facet
#define FRACTAL_LO_BOT 0xaa4e0a
#define FRACTAL_BACK_TOP 0x5c2408  // a triangle's underside, seen mid-flip
#define FRACTAL_BACK_BOT 0x421905
#define FRACTAL_SHADOW 0x1e0c04    // what a triangle darkens towards as it turns edge-on
#define FRACTAL_SEAM 0x3c1806      // the gaps between facets
#define FRACTAL_GLOW 0xff6e0a
#define FRACTAL_ORANGE 0xe8590c
