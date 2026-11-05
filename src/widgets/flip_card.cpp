// Flip-clock card, rendered in software straight into LVGL's draw buffer.
//
// LVGL 8 has no 3D transforms, so the flip is rasterized by hand: the folding half
// ("flap") is a plane rotating about the horizontal hinge at the card's centre,
// projected with perspective (rows nearer the viewer get wider). Each destination
// row is inverse-mapped to a source row of the flat card face.
//
// Cards keep no pixel buffer: the object's DRAW_MAIN handler computes each pixel of
// the area LVGL is currently redrawing. The object is wider than the card by `pad` on
// each side so the widened flap can overlap its neighbours; pixels outside the card
// are simply not written, leaving whatever is underneath.
#include "flip_card.h"

#include <math.h>
#include <stdlib.h>

#if LV_COLOR_DEPTH != 16
#error "flip_card renders RGB565: LV_COLOR_DEPTH must be 16"
#endif

#define FLIP_TIME_MS 600
#define FLIP_FALL_PART 0.85f   // fraction of the time spent falling; the rest is the settle bounce
#define FLIP_BOUNCE_DEG 8.0f
#define CORNER_RADIUS 6
#define HINGE_THICKNESS 3      // black line through the middle of the card
#define PERSPECTIVE_DIST 3.0f  // viewer distance, in card heights (smaller = stronger 3D)
#define CARD_GREY 0x18         // multiple of 8 so it stays neutral grey in RGB565

static const uint8_t TEXT_R = 0xe8, TEXT_G = 0xe8, TEXT_B = 0xe0;

struct flip_card {
  lv_obj_t *obj;
  int pad;       // margin left and right of the card for the widened flap
  int w, h;      // card size
  const flip_glyphs *glyphs;  // NULL for an image card
  const lv_color_t *imgs[2];  // image card faces (w x h RGB565), indexed like glyphs
  int digit;     // glyph shown when idle (the target glyph while flipping)
  int from;      // glyph being flipped away from
  float angle;   // 0 = `from` flat, 180 = `digit` flat
  bool hinge;    // draw the black line across the middle
  bool reverse;  // flip upwards: the bottom half folds up first
  void (*done)(void *);
  void *done_user;
};

struct rgb {
  uint8_t r, g, b;
};

// The part of LVGL's draw buffer being rendered, in card coordinates.
struct target {
  lv_color_t *buf;
  int stride;
  int ox, oy;          // absolute position of card pixel (0, 0) minus the buffer origin
  int x0, x1, y0, y1;  // clip rectangle in card coordinates, inclusive (x may extend into pad)
};

static inline void put_px(const target &t, int x, int y, rgb px, float shade) {
  // Green is truncated to 5 bits like red/blue so shaded greys don't turn green in RGB565.
  t.buf[(y + t.oy) * t.stride + x + t.ox] =
      lv_color_make((uint8_t)(px.r * shade), (uint8_t)(px.g * shade) & 0xF8, (uint8_t)(px.b * shade));
}

static bool inside_rounded_rect(const flip_card *c, int x, int y) {
  int dx = x < CORNER_RADIUS ? CORNER_RADIUS - x : (x >= c->w - CORNER_RADIUS ? x - (c->w - CORNER_RADIUS - 1) : 0);
  int dy = y < CORNER_RADIUS ? CORNER_RADIUS - y : (y >= c->h - CORNER_RADIUS ? y - (c->h - CORNER_RADIUS - 1) : 0);
  return dx * dx + dy * dy <= CORNER_RADIUS * CORNER_RADIUS;
}

// Colour of the flat (unrotated) card face showing `digit` at card pixel (x, y).
// Returns false for pixels outside the card (rounded corners).
static bool face_px(const flip_card *c, int digit, int x, int y, rgb *out) {
  if (!inside_rounded_rect(c, x, y)) return false;

  int hinge_top = c->h / 2 - HINGE_THICKNESS / 2;
  if (c->hinge && y >= hinge_top && y < hinge_top + HINGE_THICKNESS) {
    *out = {0, 0, 0};
    return true;
  }

  if (!c->glyphs) {
    const lv_color_t *img = c->imgs[digit];
    if (!img) return false;
    const lv_color_t p = img[y * c->w + x];
    *out = {(uint8_t)(LV_COLOR_GET_R(p) << 3), (uint8_t)(LV_COLOR_GET_G(p) << 2),
            (uint8_t)(LV_COLOR_GET_B(p) << 3)};
    return true;
  }

  const uint8_t bg = CARD_GREY;
  rgb px = {bg, bg, bg};

  const flip_glyphs *g = c->glyphs;
  int gx = x - (c->w - g->w) / 2;
  int gy = y - (c->h - g->h) / 2;
  if (gx >= 0 && gx < g->w && gy >= 0 && gy < g->h) {
    uint32_t a = g->data[(size_t)digit * g->w * g->h + gy * g->w + gx];
    if (a) {
      px.r = (uint8_t)((TEXT_R * a + bg * (255 - a)) / 255);
      px.g = (uint8_t)((TEXT_G * a + bg * (255 - a)) / 255);
      px.b = (uint8_t)((TEXT_B * a + bg * (255 - a)) / 255);
    }
  }
  *out = px;
  return true;
}

static void draw_static_rows(const flip_card *c, const target &t, int glyph, int y0, int y1, float shade) {
  if (y0 < t.y0) y0 = t.y0;
  if (y1 > t.y1 + 1) y1 = t.y1 + 1;
  int x0 = t.x0 < 0 ? 0 : t.x0;
  int x1 = t.x1 >= c->w ? c->w - 1 : t.x1;
  for (int y = y0; y < y1; y++) {
    for (int x = x0; x <= x1; x++) {
      rgb px;
      if (face_px(c, glyph, x, y, &px)) put_px(t, x, y, px, shade);
    }
  }
}

// Draws the flap: one half of `glyph`'s face rotated `phi_deg` degrees away from flat
// about the hinge (towards the viewer). `upper` selects the top half (above the hinge)
// or the bottom half.
static void draw_flap(const flip_card *c, const target &t, int glyph, bool upper, float phi_deg) {
  const float phi = phi_deg * (float)M_PI / 180.0f;
  const float sin_p = sinf(phi), cos_p = cosf(phi);
  const float hinge = c->h / 2.0f;
  const float half = hinge;          // flap length
  const float dist = PERSPECTIVE_DIST * c->h;
  const float cx = c->w / 2.0f;
  const float shade = 1.0f - 0.55f * sin_p;

  for (int y = t.y0; y <= t.y1; y++) {
    float dy = upper ? hinge - (y + 0.5f) : (y + 0.5f) - hinge;
    if (dy <= 0) continue;
    // Distance along the flap that projects onto this row.
    float r = dy * dist / (dist * cos_p + dy * sin_p);
    if (r > half) continue;
    int sy = (int)(upper ? hinge - r : hinge + r);
    if (sy < 0 || sy >= c->h) continue;
    // Points closer to the viewer are magnified horizontally.
    float inv_s = (dist - r * sin_p) / dist;

    for (int x = t.x0; x <= t.x1; x++) {
      int sx = (int)floorf(cx + (x + 0.5f - cx) * inv_s);
      if (sx < 0 || sx >= c->w) continue;
      rgb px;
      if (face_px(c, glyph, sx, sy, &px)) put_px(t, x, y, px, shade);
    }
  }
}

// Draws the card at its current flip angle into the draw buffer.
static void draw_cb(lv_event_t *e) {
  const flip_card *c = (const flip_card *)lv_event_get_user_data(e);
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  lv_area_t clip;
  if (!_lv_area_intersect(&clip, ctx->clip_area, &c->obj->coords)) return;

  const int card_x = c->obj->coords.x1 + c->pad;  // absolute position of the card
  const int card_y = c->obj->coords.y1;
  target t;
  t.buf = (lv_color_t *)ctx->buf;
  t.stride = lv_area_get_width(ctx->buf_area);
  t.ox = card_x - ctx->buf_area->x1;
  t.oy = card_y - ctx->buf_area->y1;
  t.x0 = clip.x1 - card_x;
  t.x1 = clip.x2 - card_x;
  t.y0 = clip.y1 - card_y;
  t.y1 = clip.y2 - card_y;

  const float deg = c->angle;
  const int mid = c->h / 2;
  // The "lead" half folds over first: the top half normally, the bottom half in reverse.
  const bool rev = c->reverse;
  const int lead0 = rev ? mid : 0, lead1 = rev ? c->h : mid;
  const int trail0 = rev ? 0 : mid, trail1 = rev ? mid : c->h;
  if (deg <= 0.0f) {
    draw_static_rows(c, t, c->from, 0, c->h, 1.0f);
  } else if (deg < 90.0f) {
    // Phase 1: old lead half folds towards the viewer, revealing the new lead half.
    draw_static_rows(c, t, c->digit, lead0, lead1, 0.5f + 0.5f * deg / 90.0f);
    draw_static_rows(c, t, c->from, trail0, trail1, 1.0f);
    draw_flap(c, t, c->from, !rev, deg);
  } else {
    // Phase 2: new trailing half falls onto the old one, casting a shadow on it.
    float phi = 180.0f - deg;  // may go negative during the settle bounce
    draw_static_rows(c, t, c->digit, lead0, lead1, 1.0f);
    if (phi > 0.0f) {
      draw_static_rows(c, t, c->from, trail0, trail1, 1.0f - 0.45f * (1.0f - phi / 90.0f));
      draw_flap(c, t, c->digit, rev, phi);
    } else {
      draw_static_rows(c, t, c->digit, trail0, trail1, 1.0f);
    }
  }
}

static void set_angle(flip_card *c, float deg) {
  c->angle = deg;
  lv_obj_invalidate(c->obj);
}

// Falls with gravity (ease-in) to 180 deg, then a small settle bounce.
// Value is in tenths of a degree (0..1800).
static int32_t flip_path(const lv_anim_t *a) {
  float t = (float)a->act_time / (float)a->time;
  if (t > 1.0f) t = 1.0f;
  float deg;
  if (t < FLIP_FALL_PART) {
    float u = t / FLIP_FALL_PART;
    deg = 180.0f * u * u;
  } else {
    float u = (t - FLIP_FALL_PART) / (1.0f - FLIP_FALL_PART);
    deg = 180.0f - FLIP_BOUNCE_DEG * sinf(u * (float)M_PI);
  }
  return (int32_t)(deg * 10.0f);
}

static void flip_exec(void *var, int32_t v) {
  set_angle((flip_card *)var, v / 10.0f);
}

static void flip_ready(lv_anim_t *a) {
  flip_card *c = (flip_card *)a->var;
  c->from = c->digit;
  set_angle(c, 0.0f);
  if (c->done) c->done(c->done_user);
}

flip_card *flip_card_create(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                            const flip_glyphs *glyphs, int index, bool can_flip) {
  flip_card *c = (flip_card *)calloc(1, sizeof(flip_card));
  LV_ASSERT_MALLOC(c);
  c->w = w;
  c->h = h;
  c->glyphs = glyphs;
  c->digit = c->from = index;
  c->hinge = true;
  // The flap's near edge is magnified by at most dist / (dist - h/2).
  c->pad = can_flip ? (int)ceilf(w / 2.0f * (0.5f / (PERSPECTIVE_DIST - 0.5f))) + 1 : 0;

  c->obj = lv_obj_create(parent);
  lv_obj_remove_style_all(c->obj);
  lv_obj_set_size(c->obj, w + 2 * c->pad, h);
  lv_obj_set_pos(c->obj, x - c->pad, y);
  lv_obj_clear_flag(c->obj, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_add_event_cb(c->obj, draw_cb, LV_EVENT_DRAW_MAIN, c);
  return c;
}

static void start_flip(flip_card *c, uint32_t delay_ms) {
  // Draw above the neighbouring cards, since the flap can overlap them. Reordering
  // invalidates the whole parent (the full screen), so suppress that and invalidate just
  // this card: any overlap with a neighbour lies inside the card's own (padded) area.
  lv_disp_t *disp = lv_obj_get_disp(c->obj);
  lv_disp_enable_invalidation(disp, false);
  lv_obj_move_foreground(c->obj);
  lv_disp_enable_invalidation(disp, true);
  lv_obj_invalidate(c->obj);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, c);
  lv_anim_set_exec_cb(&a, flip_exec);
  lv_anim_set_values(&a, 0, 1800);
  lv_anim_set_time(&a, FLIP_TIME_MS);
  lv_anim_set_delay(&a, delay_ms);
  lv_anim_set_path_cb(&a, flip_path);
  lv_anim_set_ready_cb(&a, flip_ready);
  lv_anim_start(&a);
}

void flip_card_set(flip_card *c, int index, bool animate, uint32_t delay_ms) {
  if (index == c->digit) return;

  // A flip still in progress is cut short: start the new flip from its target.
  lv_anim_del(c, flip_exec);
  c->from = c->digit;
  c->digit = index;
  c->reverse = false;
  c->done = NULL;

  if (!animate) {
    c->from = index;
    set_angle(c, 0.0f);
    return;
  }
  start_flip(c, delay_ms);
}

void flip_card_set_hinge(flip_card *c, bool hinge) {
  c->hinge = hinge;
  lv_obj_invalidate(c->obj);
}

lv_obj_t *flip_card_obj(flip_card *c) {
  return c->obj;
}

void flip_card_flip_images(flip_card *c, const lv_color_t *from, const lv_color_t *to, bool reverse,
                           void (*done)(void *), void *user) {
  lv_anim_del(c, flip_exec);  // an interrupted flip's `done` is not called
  c->imgs[0] = from;
  c->imgs[1] = to;
  c->from = 0;
  c->digit = 1;
  c->reverse = reverse;
  c->done = done;
  c->done_user = user;
  set_angle(c, 0.0f);
  start_flip(c, 0);
}
