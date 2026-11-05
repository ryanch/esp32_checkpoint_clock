// Cube-rotation screen transition, rendered in software.
//
// Both screens are snapshotted to RGB565 buffers (allocated on first use and reused
// for every later transition). A cube of width W (one screen per
// face) rotates about its vertical axis; each frame we compute, for every screen
// column, which face is visible there, the source column, its perspective scale and
// its shading. The draw handler then writes pixels straight into LVGL's draw buffer.
#include "cube_transition.h"

#ifdef ARDUINO
#pragma GCC optimize("O3")
#define FAST_CODE IRAM_ATTR
#else
#define FAST_CODE
#endif

#include <math.h>
#include <stdlib.h>

#include "core/mem.h"

#if LV_COLOR_DEPTH != 16
#error "cube_transition renders RGB565: LV_COLOR_DEPTH must be 16"
#endif

#define VIEW_DIST 2.2f   // viewer distance, in screen widths (smaller = stronger 3D)
#define PUSH_BACK 0.45f  // how far the cube recedes mid-turn, in half-widths
#define MAX_W 800

struct column {
  int8_t face;    // 0 = from, 1 = to, -1 = background
  int16_t src_x;
  int32_t inv_k;  // 1 / vertical perspective scale, 16.16 fixed point
  uint8_t shade;  // 0..32 (32 = unshaded)
};

static struct {
  lv_obj_t *scr;        // transition screen
  lv_obj_t *to;
  lv_color_t *snap[2];  // from, to; allocated once and kept
  uint32_t snap_size;
  int w, h;
  cube_dir dir;
  void (*done)(void);
  column cols[MAX_W];
} T;

// Builds the per-column table for rotation progress t (0..1).
static void build_columns(float t) {
  const float eased = t < 0.5f ? 2 * t * t : 1 - 2 * (1 - t) * (1 - t);
  const float alpha = eased * (float)M_PI / 2;
  const float half = T.w / 2.0f;
  const float dist = VIEW_DIST * T.w;
  const float push = PUSH_BACK * half * sinf((float)M_PI * t);
  const float sign = T.dir == CUBE_LEFT ? 1.0f : -1.0f;
  // Face angles: the from-face turns by alpha, the to-face sits 90 degrees behind it.
  const float beta[2] = {sign * alpha, sign * (alpha - (float)M_PI / 2)};

  float cs[2], sn[2];
  for (int f = 0; f < 2; f++) {
    cs[f] = cosf(beta[f]);
    sn[f] = sinf(beta[f]);
  }

  for (int x = 0; x < T.w; x++) {
    column &col = T.cols[x];
    col.face = -1;
    const float X = x + 0.5f - half;
    for (int f = 0; f < 2; f++) {
      const float c = cs[f], s = sn[f];
      if (c <= 0.001f) continue;  // face is edge-on or facing away
      const float denom = dist * c + X * s;
      if (denom <= 0.0f) continue;
      // Point u along the face (-half..half) that projects onto this column.
      const float u = (X * (dist + half - half * c + push) + dist * half * s) / denom;
      if (u < -half || u >= half) continue;
      const float z = half - half * c - u * s + push;  // depth behind the screen plane
      col.face = (int8_t)f;
      col.src_x = (int16_t)(u + half);
      col.inv_k = (int32_t)(65536.0f * (dist + z) / dist);
      col.shade = (uint8_t)(32 * (0.35f + 0.65f * c));
      break;
    }
  }
}

// Scales an RGB565 pixel by s/32 (s = 0..32): spreads the channels apart so all three
// are scaled with a single multiply.
static inline uint16_t FAST_CODE shade565(uint16_t p, uint32_t s) {
  uint32_t v = (p | ((uint32_t)p << 16)) & 0x07E0F81Fu;
  v = ((v * s) >> 5) & 0x07E0F81Fu;
  return (uint16_t)(v | (v >> 16));
}

static void FAST_CODE draw_cb(lv_event_t *e) {
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  lv_color_t *buf = (lv_color_t *)ctx->buf;
  const lv_area_t *ba = ctx->buf_area;
  const lv_area_t *clip = ctx->clip_area;
  const int stride = lv_area_get_width(ba);
  const int32_t cy_fp = (int32_t)T.h << 15;  // (h / 2) in 16.16

  for (int y = clip->y1; y <= clip->y2; y++) {
    lv_color_t *row = buf + (y - ba->y1) * stride - ba->x1;
    const int32_t dy2 = 2 * y + 1 - T.h;  // 2 * (y + 0.5 - h / 2)
    for (int x = clip->x1; x <= clip->x2; x++) {
      const column &col = T.cols[x];
      uint16_t px = 0;
      if (col.face >= 0) {
        const int sy = (cy_fp + ((dy2 * col.inv_k) >> 1)) >> 16;
        if (sy >= 0 && sy < T.h) px = shade565(T.snap[col.face][sy * T.w + col.src_x].full, col.shade);
      }
      row[x].full = px;
    }
  }
}

static void anim_exec(void *, int32_t v) {
  build_columns(v / 1000.0f);
  lv_obj_invalidate(T.scr);
}

static void anim_ready(lv_anim_t *) {
  lv_disp_load_scr(T.to);
  lv_obj_del_async(T.scr);
  T.scr = NULL;
  if (T.done) T.done();
}

// Allocates the two full-screen snapshot buffers the first time they're needed.
static bool ensure_buffers(lv_obj_t *screen) {
  if (T.snap[0] && T.snap[1]) return true;
  T.snap_size = lv_snapshot_buf_size_needed(screen, LV_IMG_CF_TRUE_COLOR);
  for (int i = 0; i < 2; i++) {
    if (!T.snap[i]) T.snap[i] = (lv_color_t *)alloc_large(T.snap_size);
  }
  return T.snap[0] && T.snap[1];
}

static bool take_snapshot(lv_obj_t *obj, lv_color_t *buf) {
  lv_img_dsc_t dsc;
  return lv_snapshot_take_to_buf(obj, LV_IMG_CF_TRUE_COLOR, &dsc, buf, T.snap_size) == LV_RES_OK;
}

void cube_transition_start(lv_obj_t *from, lv_obj_t *to, cube_dir dir, void (*done)(void)) {
  T.w = lv_disp_get_hor_res(NULL);
  T.h = lv_disp_get_ver_res(NULL);
  T.to = to;
  T.dir = dir;
  T.done = done;

  lv_obj_update_layout(to);
  if (T.w > MAX_W || !ensure_buffers(from) || !take_snapshot(from, T.snap[0]) ||
      !take_snapshot(to, T.snap[1])) {
    // Not enough memory (or display too wide): switch without the effect.
    lv_disp_load_scr(to);
    if (done) done();
    return;
  }

  T.scr = lv_obj_create(NULL);
  lv_obj_clear_flag(T.scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(T.scr, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(T.scr, LV_OPA_COVER, 0);
  lv_obj_add_event_cb(T.scr, draw_cb, LV_EVENT_DRAW_MAIN, NULL);
  build_columns(0.0f);
  lv_disp_load_scr(T.scr);

  lv_anim_t a;
  lv_anim_init(&a);
  lv_anim_set_var(&a, &T);
  lv_anim_set_exec_cb(&a, anim_exec);
  lv_anim_set_values(&a, 0, 1000);
  lv_anim_set_time(&a, CUBE_TIME_MS);
  lv_anim_set_ready_cb(&a, anim_ready);
  lv_anim_start(&a);
}
