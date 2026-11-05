#pragma once

#include <stdint.h>
#include "lvgl.h"

// A set of same-sized A8 glyph bitmaps (see assets/digit_glyphs.h, assets/month_glyphs.h).
struct flip_glyphs {
  const uint8_t *data;  // consecutive w*h alpha bitmaps, glyph index 0 first
  int w;
  int h;
};

struct flip_card;

// Creates a w x h flip-clock card showing glyph `index` at (x, y) in `parent`.
// Cards that never animate (`can_flip` false) skip the side margin the flap needs.
// Cards hold no pixel buffer; they render on demand when LVGL redraws them.
// With `glyphs` NULL the card is an image card, driven by flip_card_flip_images().
flip_card *flip_card_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                            const flip_glyphs *glyphs, int index, bool can_flip);

// Shows glyph `index`. With `animate`, a change performs the flip animation, starting
// after `delay_ms`; an unchanged index does nothing.
void flip_card_set(flip_card *card, int index, bool animate, uint32_t delay_ms = 0);

// Shows or hides the black hinge line across the middle of the card (shown by default).
void flip_card_set_hinge(flip_card *card, bool hinge);

// The card's LVGL object (e.g. to hide an image card while it isn't flipping).
lv_obj_t *flip_card_obj(flip_card *card);

// Image card: flips from face `from` to face `to`, each a w x h RGB565 buffer (e.g. an
// lv_snapshot of the card's content) that must stay valid until the next flip. With
// `reverse` the bottom half folds up first instead of the top half folding down.
// `done(user)` is called when the flip finishes (not if another flip interrupts it).
void flip_card_flip_images(flip_card *card, const lv_color_t *from, const lv_color_t *to, bool reverse,
                           void (*done)(void *), void *user);
