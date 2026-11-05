// Fractal face, stepped on a 40 ms timer and rendered in software straight into LVGL's draw
// buffer (like rock_clock.cpp): the background tile is copied in, then every lit triangle
// gets a soft glow and a gradient fill, inset a little on a dark underlay so the facets show.
//
// A character change is planned once, as a list of timed moves of single pieces (a whole
// triangle or one half): breadth-first from the pieces that stay lit, the pieces to go fold
// onto their parent farthest-first, then the new ones unfold from theirs nearest-first. A
// group with nothing staying lit next to it starts from a piece near its middle, which pops
// in (or out) by turning on the spot.
//
// Moving pieces mark 40 px tiles dirty each tick; the tiles are invalidated as merged runs.
#include "tri_clock.h"

#include <math.h>
#include <string.h>
#include "assets/fractal_bg.h"
#include "themes/fractal/fractal_colors.h"
#include "themes/fractal/tri_font.h"

#if LV_COLOR_DEPTH != 16 || LV_COLOR_16_SWAP
#error "tri_clock copies RGB565 straight in: LV_COLOR_DEPTH must be 16, unswapped"
#endif

#define SCREEN_W 480
#define SCREEN_H 320
#define TICK_MS 40
#define PI_F 3.14159265f

#define HALF_W 10  // px: half a triangle's side
#define ROW_H 17   // px: a triangle's height

// Timing.
#define FLIP_MS 500     // one fold or flip
#define RIPPLE_MS 100   // between one step of the ripple and the next
#define SPIN_MS 420     // the colon's turn

// Look.
#define INSET 0.7f      // px each facet is pulled in, leaving a dark seam
#define GLOW_LEVEL 3    // 0 off, 1 subtle, 2 medium, 3 strong
#define GLOW_MARGIN 9   // px the glow reaches past a triangle, rounded up

// The cells characters can use: rows 0..GRID_R-1, columns GRID_C0.. (layouts stay inside).
#define GRID_R 16
#define GRID_C0 -4
#define GRID_C 52
#define MAX_PIECES (TRI_MAX_SLOTS * TRI_GLYPH_W * TRI_GLYPH_H)
#define MAX_ANIMS MAX_PIECES  // at most one move per cell

// Dirty tiles.
#define TILE 40
#define TILE_COLS (SCREEN_W / TILE)
#define TILE_ROWS (SCREEN_H / TILE)
#define MAX_AREAS 24

// A whole cell (mask 3) or one half of it (1 = left, 2 = right).
struct piece {
  int8_t r, c;
  uint8_t mask;
};

enum anim_kind : uint8_t {
  FOLD_OUT,   // folds over edge e onto a neighbour, then is gone
  FOLD_IN,    // unfolds over edge e from a neighbour
  FLIP_OVER,  // a half flips across the middle of its cell and becomes the other half
  POP_OUT,    // turns edge-on where it is
  POP_IN,     // turns face-on where it is
};

struct anim {
  piece p;
  anim_kind kind;
  int8_t e0, e1;  // the hinge: two of p's corners
  uint8_t to;     // FLIP_OVER: the half it becomes
  bool started;
  uint32_t start;
  int16_t x1, y1, x2, y2;  // everything it covers on the way, glow included
};

struct tri_clock {
  const tri_layout *layout;
  lv_obj_t *obj;
  lv_timer_t *timer;
  uint32_t now;  // tick time, so drawing and invalidation agree

  char text[TRI_MAX_SLOTS];  // shown, or on its way
  uint8_t shown[GRID_R][GRID_C];  // pieces drawn still

  anim anims[MAX_ANIMS];
  int nanims;

  bool spinning;
  uint32_t spin_start;

  uint16_t dirty[TILE_ROWS];
};

// ---- Small helpers ----

static inline bool due(uint32_t now, uint32_t t) {
  return (int32_t)(now - t) >= 0;
}

static float ease(float t) {
  t = LV_CLAMP(0.0f, t, 1.0f);
  return 0.5f - 0.5f * cosf(PI_F * t);
}

static inline uint8_t &cell(tri_clock *tc, int r, int c) {
  return tc->shown[r][c - GRID_C0];
}

static inline bool in_grid(int r, int c) {
  return r >= 0 && r < GRID_R && c >= GRID_C0 && c < GRID_C0 + GRID_C;
}

// A piece's corners in lattice units (x in half sides, y in rows): exact, for adjacency.
static void lat_pts(const piece &p, int out[3][2]) {
  const bool up = ((p.r + p.c) & 1) == 0;
  const int ay = up ? p.r : p.r + 1, by = up ? p.r + 1 : p.r;
  out[0][0] = p.c, out[0][1] = ay;
  if (p.mask == 3) {
    out[1][0] = p.c - 1, out[1][1] = by;
    out[2][0] = p.c + 1, out[2][1] = by;
  } else if (p.mask == 1) {
    out[1][0] = p.c - 1, out[1][1] = by;
    out[2][0] = p.c, out[2][1] = by;
  } else {
    out[1][0] = p.c, out[1][1] = by;
    out[2][0] = p.c + 1, out[2][1] = by;
  }
}

// The same in object pixels.
static void px_pts(const tri_clock *tc, const piece &p, float xs[3], float ys[3]) {
  int l[3][2];
  lat_pts(p, l);
  for (int i = 0; i < 3; i++) {
    xs[i] = (float)(tc->layout->ox + HALF_W * l[i][0]);
    ys[i] = (float)(tc->layout->oy + ROW_H * l[i][1]);
  }
}

static inline int cross(const int o[2], const int a[2], const int b[2]) {
  return (a[0] - o[0]) * (b[1] - o[1]) - (a[1] - o[1]) * (b[0] - o[0]);
}

// If one of p's edges lies along one of q's with some overlap, puts its corners in *i, *j.
static bool shared_edge(const piece &p, const piece &q, int8_t *i, int8_t *j) {
  int a[3][2], b[3][2];
  lat_pts(p, a);
  lat_pts(q, b);
  for (int m = 0; m < 3; m++) {
    const int *e0 = a[m], *e1 = a[(m + 1) % 3];
    const int dx = e1[0] - e0[0], dy = e1[1] - e0[1], dd = dx * dx + dy * dy;
    for (int k = 0; k < 3; k++) {
      const int *f0 = b[k], *f1 = b[(k + 1) % 3];
      if (cross(e0, e1, f0) || cross(e0, e1, f1)) continue;
      const int t0 = (f0[0] - e0[0]) * dx + (f0[1] - e0[1]) * dy;  // along the edge, in units of 1/dd
      const int t1 = (f1[0] - e0[0]) * dx + (f1[1] - e0[1]) * dy;
      if (LV_MIN(dd, LV_MAX(t0, t1)) - LV_MAX(0, LV_MIN(t0, t1)) <= 0) continue;
      if (i) *i = (int8_t)m, *j = (int8_t)((m + 1) % 3);
      return true;
    }
  }
  return false;
}

static inline bool touches(const piece &p, const piece &q) {
  return shared_edge(p, q, NULL, NULL);
}

// ---- Invalidation ----

// Marks object-relative pixels dirty; flushed at the end of the tick.
static void mark(tri_clock *tc, int x1, int y1, int x2, int y2) {
  if (x2 < 0 || y2 < 0 || x1 >= SCREEN_W || y1 >= SCREEN_H) return;
  const int c1 = LV_MAX(x1, 0) / TILE, c2 = LV_MIN(x2, SCREEN_W - 1) / TILE;
  const int r1 = LV_MAX(y1, 0) / TILE, r2 = LV_MIN(y2, SCREEN_H - 1) / TILE;
  const uint16_t bits = (uint16_t)(((1u << (c2 + 1)) - 1) & ~((1u << c1) - 1));
  for (int r = r1; r <= r2; r++) tc->dirty[r] |= bits;
}

// Invalidates the dirty tiles as runs, merging a run with the same one in the row above.
static void flush(tri_clock *tc) {
  lv_area_t areas[MAX_AREAS];
  int n = 0;
  bool overflow = false;
  for (int r = 0; r < TILE_ROWS; r++) {
    const uint16_t bits = tc->dirty[r];
    tc->dirty[r] = 0;
    for (int c = 0; c < TILE_COLS;) {
      if (!(bits & (1 << c))) {
        c++;
        continue;
      }
      const int start = c;
      while (c < TILE_COLS && (bits & (1 << c))) c++;
      const lv_coord_t x1 = (lv_coord_t)(start * TILE), x2 = (lv_coord_t)(c * TILE - 1);
      const lv_coord_t y1 = (lv_coord_t)(r * TILE), y2 = (lv_coord_t)((r + 1) * TILE - 1);
      int k = 0;
      while (k < n && !(areas[k].x1 == x1 && areas[k].x2 == x2 && areas[k].y2 == y1 - 1)) k++;
      if (k < n) {
        areas[k].y2 = y2;
      } else if (n < MAX_AREAS) {
        areas[n].x1 = x1;
        areas[n].y1 = y1;
        areas[n].x2 = x2;
        areas[n].y2 = y2;
        n++;
      } else {
        overflow = true;
      }
    }
  }
  if (overflow) {
    lv_obj_invalidate(tc->obj);
    return;
  }
  const lv_area_t &o = tc->obj->coords;
  for (int k = 0; k < n; k++) {
    lv_area_t a = {(lv_coord_t)(o.x1 + areas[k].x1), (lv_coord_t)(o.y1 + areas[k].y1),
                   (lv_coord_t)(o.x1 + areas[k].x2), (lv_coord_t)(o.y1 + areas[k].y2)};
    lv_obj_invalidate_area(tc->obj, &a);
  }
}

// The colon's two triangles: the down one, then the up one below it.
static piece colon_piece(const tri_layout *l, int k) {
  return piece{(int8_t)(l->colon_r + k), l->colon_c, 3};
}

static void mark_colon(tri_clock *tc) {
  for (int k = 0; k < 2; k++) {
    float xs[3], ys[3];
    px_pts(tc, colon_piece(tc->layout, k), xs, ys);
    mark(tc, (int)xs[1] - GLOW_MARGIN, (int)LV_MIN(ys[0], ys[1]) - GLOW_MARGIN, (int)xs[2] + GLOW_MARGIN,
         (int)LV_MAX(ys[0], ys[1]) + GLOW_MARGIN);
  }
}

// ---- Planning a change ----

// Scratch for planning (one face plans at a time).
static piece s_anchors[MAX_PIECES], s_rems[MAX_PIECES], s_adds[MAX_PIECES];
static int16_t s_depth[MAX_PIECES], s_parent[MAX_PIECES], s_queue[MAX_PIECES];
static bool s_seeded[MAX_PIECES], s_group[MAX_PIECES];

// Breadth-first depth of `nodes` from `src` (depth 1 = touches a source). s_parent holds a
// node index, -2 - i for source i, or -1 for none. Groups that touch no source grow from a
// seed near their middle: depth 0, no parent, and their pieces marked s_seeded.
static void bfs(const piece *nodes, int n, const piece *src, int ns) {
  int head = 0, tail = 0;
  for (int i = 0; i < n; i++) {
    s_depth[i] = -1;
    s_seeded[i] = false;
    for (int s = 0; s < ns; s++) {
      if (!touches(nodes[i], src[s])) continue;
      s_depth[i] = 1;
      s_parent[i] = (int16_t)(-2 - s);
      s_queue[tail++] = (int16_t)i;
      break;
    }
  }
  for (;;) {
    while (head < tail) {
      const int p = s_queue[head++];
      for (int q = 0; q < n; q++) {
        if (s_depth[q] >= 0 || !touches(nodes[q], nodes[p])) continue;
        s_depth[q] = (int16_t)(s_depth[p] + 1);
        s_parent[q] = (int16_t)p;
        s_seeded[q] = s_seeded[p];
        s_queue[tail++] = (int16_t)q;
      }
    }
    int first = 0;
    while (first < n && s_depth[first] >= 0) first++;
    if (first == n) return;
    // The group `first` belongs to (marked in s_group), and the piece nearest its middle.
    memset(s_group, 0, sizeof(s_group[0]) * n);
    s_group[first] = true;
    int16_t members[MAX_PIECES];
    int nm = 0;
    members[nm++] = (int16_t)first;
    for (int k = 0; k < nm; k++) {
      for (int q = 0; q < n; q++) {
        if (s_group[q] || s_depth[q] >= 0 || !touches(nodes[q], nodes[members[k]])) continue;
        s_group[q] = true;
        members[nm++] = (int16_t)q;
      }
    }
    float mr = 0, mc = 0;
    for (int k = 0; k < nm; k++) mr += nodes[members[k]].r, mc += nodes[members[k]].c;
    mr /= nm;
    mc /= nm;
    int best = members[0];
    float best_d = 1e9f;
    for (int k = 0; k < nm; k++) {
      const piece &p = nodes[members[k]];
      const float d = (p.c - mc) * (p.c - mc) + 4 * (p.r - mr) * (p.r - mr);
      if (d < best_d) best_d = d, best = members[k];
    }
    s_depth[best] = 0;
    s_parent[best] = -1;
    s_seeded[best] = true;
    s_queue[tail++] = (int16_t)best;
  }
}

static const piece &parent_of(int i, const piece *nodes) {
  return s_parent[i] >= 0 ? nodes[s_parent[i]] : s_anchors[-2 - s_parent[i]];
}

// The glyph masks of `text` in the current layout, into `goal`.
static void goal_for(const tri_clock *tc, const char *text, uint8_t goal[GRID_R][GRID_C]) {
  memset(goal, 0, sizeof(uint8_t) * GRID_R * GRID_C);
  for (int i = 0; i < tc->layout->count; i++) {
    const char *const *g = tri_glyph(text[i]);
    if (!g) continue;
    const tri_slot &s = tc->layout->slots[i];
    for (int r = 0; r < TRI_GLYPH_H; r++) {
      for (int c = 0; c < TRI_GLYPH_W; c++) {
        const char ch = g[r][c];
        const uint8_t m = ch == '#' ? 3 : ch == '<' ? 1 : ch == '>' ? 2 : 0;
        if (m && in_grid(s.r + r, s.c + c)) goal[s.r + r][s.c + c - GRID_C0] = m;
      }
    }
  }
}

// The box an animation covers, start to finish.
static void anim_bounds(const tri_clock *tc, anim &a) {
  float xs[4], ys[4];
  px_pts(tc, a.p, xs, ys);
  int n = 3;
  if (a.kind == FOLD_OUT || a.kind == FOLD_IN || a.kind == FLIP_OVER) {
    // where the free corner ends up: mirrored across the hinge
    const int k = 3 - a.e0 - a.e1;
    const float dx = xs[a.e1] - xs[a.e0], dy = ys[a.e1] - ys[a.e0];
    const float u = ((xs[k] - xs[a.e0]) * dx + (ys[k] - ys[a.e0]) * dy) / (dx * dx + dy * dy);
    const float mx = xs[a.e0] + dx * u, my = ys[a.e0] + dy * u;
    xs[3] = 2 * mx - xs[k];
    ys[3] = 2 * my - ys[k];
    n = 4;
  }
  float x1 = xs[0], y1 = ys[0], x2 = xs[0], y2 = ys[0];
  for (int i = 1; i < n; i++) {
    x1 = LV_MIN(x1, xs[i]);
    y1 = LV_MIN(y1, ys[i]);
    x2 = LV_MAX(x2, xs[i]);
    y2 = LV_MAX(y2, ys[i]);
  }
  a.x1 = (int16_t)(x1 - GLOW_MARGIN);
  a.y1 = (int16_t)(y1 - GLOW_MARGIN);
  a.x2 = (int16_t)(x2 + GLOW_MARGIN + 1);
  a.y2 = (int16_t)(y2 + GLOW_MARGIN + 1);
}

static void add_anim(tri_clock *tc, const piece &p, anim_kind kind, uint32_t start, int8_t e0, int8_t e1,
                     uint8_t to) {
  if (tc->nanims == MAX_ANIMS) return;
  anim &a = tc->anims[tc->nanims++];
  a.p = p;
  a.kind = kind;
  a.e0 = e0;
  a.e1 = e1;
  a.to = to;
  a.started = false;
  a.start = start;
  anim_bounds(tc, a);
}

// Works out the change from what is shown to `goal`; with `apply`, schedules it from `now`.
// Returns how long it takes, in ms.
static uint32_t plan(tri_clock *tc, uint8_t goal[GRID_R][GRID_C], bool apply, uint32_t now) {
  int na = 0, nr = 0, nd = 0;
  uint32_t end = 0;
  for (int r = 0; r < GRID_R; r++) {
    for (int ci = 0; ci < GRID_C; ci++) {
      const uint8_t o = tc->shown[r][ci], n = goal[r][ci];
      if (!o && !n) continue;
      const int8_t c = (int8_t)(ci + GRID_C0);
      if ((o == 1 && n == 2) || (o == 2 && n == 1)) {  // flips across the middle of its cell
        const piece p = {(int8_t)r, c, o};
        if (apply) add_anim(tc, p, FLIP_OVER, now, 0, o == 1 ? 2 : 1, n);
        end = LV_MAX(end, (uint32_t)FLIP_MS);
        continue;
      }
      if (o & n) s_anchors[na++] = piece{(int8_t)r, c, (uint8_t)(o & n)};
      if (o & ~n) s_rems[nr++] = piece{(int8_t)r, c, (uint8_t)(o & ~n)};
      if (n & ~o) s_adds[nd++] = piece{(int8_t)r, c, (uint8_t)(n & ~o)};
    }
  }

  // Pieces to go: farthest from what stays first, each folding onto its parent.
  uint32_t base = 0;
  if (nr) {
    bfs(s_rems, nr, s_anchors, na);
    int max_d = 0;
    for (int i = 0; i < nr; i++) max_d = LV_MAX(max_d, (int)s_depth[i]);
    for (int i = 0; apply && i < nr; i++) {
      const uint32_t t = now + (uint32_t)(max_d - s_depth[i]) * RIPPLE_MS;
      int8_t e0 = 0, e1 = 0;
      if (s_parent[i] == -1) add_anim(tc, s_rems[i], POP_OUT, t, 0, 0, 0);
      else if (shared_edge(s_rems[i], parent_of(i, s_rems), &e0, &e1)) add_anim(tc, s_rems[i], FOLD_OUT, t, e0, e1, 0);
    }
    end = LV_MAX(end, (uint32_t)(max_d * RIPPLE_MS + FLIP_MS));
    base = (uint32_t)(max_d * RIPPLE_MS + FLIP_MS * 6 / 10);
  }

  // New pieces: rippling out from what stays, each unfolding from its parent.
  if (nd) {
    bfs(s_adds, nd, s_anchors, na);
    for (int i = 0; i < nd; i++) {
      const int step = s_seeded[i] ? s_depth[i] : s_depth[i] - 1;
      const uint32_t t = base + (uint32_t)step * RIPPLE_MS;
      end = LV_MAX(end, t + FLIP_MS);
      if (!apply) continue;
      int8_t e0 = 0, e1 = 0;
      if (s_parent[i] == -1) add_anim(tc, s_adds[i], POP_IN, now + t, 0, 0, 0);
      else if (shared_edge(s_adds[i], parent_of(i, s_adds), &e0, &e1)) add_anim(tc, s_adds[i], FOLD_IN, now + t, e0, e1, 0);
    }
  }
  return end;
}

// ---- Stepping ----

static void anim_begin(tri_clock *tc, anim &a) {
  a.started = true;
  if (a.kind == FOLD_OUT || a.kind == POP_OUT || a.kind == FLIP_OVER) cell(tc, a.p.r, a.p.c) &= (uint8_t)~a.p.mask;
}

static void anim_end(tri_clock *tc, const anim &a) {
  if (a.kind == FOLD_IN || a.kind == POP_IN) cell(tc, a.p.r, a.p.c) |= a.p.mask;
  else if (a.kind == FLIP_OVER) cell(tc, a.p.r, a.p.c) |= a.to;
}

// Snaps every running or waiting move to its end.
static void finish_all(tri_clock *tc) {
  for (int i = 0; i < tc->nanims; i++) {
    anim &a = tc->anims[i];
    if (!a.started) anim_begin(tc, a);
    anim_end(tc, a);
  }
  if (tc->nanims) lv_obj_invalidate(tc->obj);
  tc->nanims = 0;
}

static void tick(lv_timer_t *t) {
  tri_clock *tc = (tri_clock *)t->user_data;
  const uint32_t now = lv_tick_get();
  tc->now = now;
  int keep = 0;
  for (int i = 0; i < tc->nanims; i++) {
    anim &a = tc->anims[i];
    if (!due(now, a.start)) {
      tc->anims[keep++] = a;
      continue;
    }
    mark(tc, a.x1, a.y1, a.x2, a.y2);
    if (!a.started) anim_begin(tc, a);
    if (due(now, a.start + FLIP_MS)) {
      anim_end(tc, a);
      continue;
    }
    tc->anims[keep++] = a;
  }
  tc->nanims = keep;
  if (tc->spinning) {
    mark_colon(tc);
    if (due(now, tc->spin_start + SPIN_MS)) tc->spinning = false;
  }
  flush(tc);
}

// ---- Drawing ----

struct target {
  lv_color_t *buf;
  int stride;
  int ox, oy;          // buffer origin, in object pixel coordinates
  int x0, y0, x1, y1;  // clip rectangle, in object pixel coordinates, inclusive
};

static inline int wrap(int v, int n) {
  v %= n;
  return v < 0 ? v + n : v;
}

// The background tile, repeated from the layout's hexagon centre.
static void draw_background(const tri_clock *tc, const target &t) {
  const tri_layout *l = tc->layout;
  const int bx = l->ox + HALF_W * l->bg_c, by = l->oy + ROW_H * l->bg_r;
  const int w = t.x1 - t.x0 + 1;
  for (int y = t.y0; y <= t.y1; y++) {
    const uint16_t *src = fractal_bg[wrap(y - by, FRACTAL_BG_H)];
    lv_color_t *dst = t.buf + (y - t.oy) * t.stride + (t.x0 - t.ox);
    int tx = wrap(t.x0 - bx, FRACTAL_BG_W);
    for (int done = 0; done < w;) {
      const int n = LV_MIN(FRACTAL_BG_W - tx, w - done);
      memcpy(dst + done, src + tx, (size_t)n * sizeof(lv_color_t));
      done += n;
      tx = 0;
    }
  }
}

// Fills a triangle (sampled at pixel centres). With `opa` < 255 it is blended over what's
// there in `top`; otherwise it shades from `top` at its highest point to `bot` at its lowest.
static void fill_tri(const target &t, const float xs[3], const float ys[3], lv_color_t top, lv_color_t bot,
                     lv_opa_t opa) {
  const float miny = LV_MIN(ys[0], LV_MIN(ys[1], ys[2])), maxy = LV_MAX(ys[0], LV_MAX(ys[1], ys[2]));
  const int ya = LV_MAX((int)floorf(miny), t.y0), yb = LV_MIN((int)ceilf(maxy), t.y1);
  const float span = maxy - miny > 0.01f ? maxy - miny : 0.01f;
  for (int y = ya; y <= yb; y++) {
    const float fy = y + 0.5f;
    float cx[3];
    int m = 0;
    for (int i = 0, j = 2; i < 3; j = i++) {
      if ((ys[i] <= fy) == (ys[j] <= fy)) continue;
      cx[m++] = xs[i] + (fy - ys[i]) * (xs[j] - xs[i]) / (ys[j] - ys[i]);
    }
    if (m < 2) continue;
    const float l = LV_MIN(cx[0], cx[1]), r = LV_MAX(cx[0], cx[1]);
    const int xa = LV_MAX((int)ceilf(l - 0.5f), t.x0), xb = LV_MIN((int)floorf(r - 0.5f), t.x1);
    if (xa > xb) continue;
    lv_color_t *row = t.buf + (y - t.oy) * t.stride - t.ox;
    if (opa < LV_OPA_MAX) {
      for (int x = xa; x <= xb; x++) row[x] = lv_color_mix(top, row[x], opa);
    } else {
      const lv_color_t c = lv_color_mix(bot, top, (lv_opa_t)(255 * (fy - miny) / span));
      for (int x = xa; x <= xb; x++) row[x] = c;
    }
  }
}

// Moves the corners `d` px away from the centre (negative: towards it).
static void grow(const float xs[3], const float ys[3], float d, float ox[3], float oy[3]) {
  const float cx = (xs[0] + xs[1] + xs[2]) / 3, cy = (ys[0] + ys[1] + ys[2]) / 3;
  for (int i = 0; i < 3; i++) {
    const float dx = xs[i] - cx, dy = ys[i] - cy, l = sqrtf(dx * dx + dy * dy);
    ox[i] = xs[i] + (l > 0.01f ? dx / l * d : 0);
    oy[i] = ys[i] + (l > 0.01f ? dy / l * d : 0);
  }
}

static bool visible(const target &t, const float xs[3], const float ys[3], int m) {
  const float x1 = LV_MIN(xs[0], LV_MIN(xs[1], xs[2])) - m, x2 = LV_MAX(xs[0], LV_MAX(xs[1], xs[2])) + m;
  const float y1 = LV_MIN(ys[0], LV_MIN(ys[1], ys[2])) - m, y2 = LV_MAX(ys[0], LV_MAX(ys[1], ys[2])) + m;
  return x2 >= t.x0 && x1 <= t.x1 && y2 >= t.y0 && y1 <= t.y1;
}

// Roughly three in ten facets are a darker amber; fixed per cell.
static bool dark_facet(int r, int c) {
  const uint32_t h = ((uint32_t)(r + 101) * 73856093u) ^ ((uint32_t)(c + 307) * 19349663u);
  return h % 100 < 30;
}

// One triangle, `k` how face-on it is (1 front, 0 edge-on, -1 its underside). Glow pass or fill pass.
static void draw_tri(const target &t, const float xs[3], const float ys[3], float k, int r, int c, bool glow) {
  if (glow) {
    if (!GLOW_LEVEL || !visible(t, xs, ys, GLOW_MARGIN)) return;
    static const float rings[3][2] = {{5, 0.06f}, {3, 0.10f}, {1.5f, 0.16f}};
    for (const auto &ring : rings) {
      float gx[3], gy[3];
      grow(xs, ys, ring[0] * GLOW_LEVEL / 2, gx, gy);
      const lv_opa_t opa = (lv_opa_t)(255 * ring[1] * fabsf(k));
      if (opa) fill_tri(t, gx, gy, lv_color_hex(FRACTAL_GLOW), lv_color_hex(FRACTAL_GLOW), opa);
    }
    return;
  }
  if (!visible(t, xs, ys, 1)) return;
  const bool dark = dark_facet(r, c);
  lv_color_t top = lv_color_hex(k < 0 ? FRACTAL_BACK_TOP : dark ? FRACTAL_LO_TOP : FRACTAL_HI_TOP);
  lv_color_t bot = lv_color_hex(k < 0 ? FRACTAL_BACK_BOT : dark ? FRACTAL_LO_BOT : FRACTAL_HI_BOT);
  const lv_opa_t lit = (lv_opa_t)(255 * (0.35f + 0.65f * fabsf(k)));
  top = lv_color_mix(top, lv_color_hex(FRACTAL_SHADOW), lit);
  bot = lv_color_mix(bot, lv_color_hex(FRACTAL_SHADOW), lit);
  float ix[3], iy[3];
  grow(xs, ys, -INSET, ix, iy);
  fill_tri(t, xs, ys, lv_color_hex(FRACTAL_SEAM), lv_color_hex(FRACTAL_SEAM), LV_OPA_COVER);  // no background in the seams
  fill_tri(t, ix, iy, top, bot, LV_OPA_COVER);
}

// Where a moving piece is at tc->now; false if there's nothing to draw.
static bool anim_pose(const tri_clock *tc, const anim &a, float xs[3], float ys[3], float *k) {
  px_pts(tc, a.p, xs, ys);
  const float f = (float)(int32_t)(tc->now - a.start) / FLIP_MS;
  const float e = ease(f);
  if (a.kind == POP_IN || a.kind == POP_OUT) {
    *k = cosf((a.kind == POP_IN ? 1 - e : e) * PI_F / 2);
    if (*k < 0.02f) return false;
    const float cx = (xs[0] + xs[1] + xs[2]) / 3;
    for (int i = 0; i < 3; i++) xs[i] = cx + (xs[i] - cx) * *k;
    return true;
  }
  if (a.kind == FOLD_OUT && f >= 1) return false;  // landed on its parent
  *k = cosf((a.kind == FOLD_IN ? 1 - e : e) * PI_F);
  // The free corner swings across the hinge: towards the foot of its perpendicular and past it.
  const int q = 3 - a.e0 - a.e1;
  const float dx = xs[a.e1] - xs[a.e0], dy = ys[a.e1] - ys[a.e0];
  const float u = ((xs[q] - xs[a.e0]) * dx + (ys[q] - ys[a.e0]) * dy) / (dx * dx + dy * dy);
  const float mx = xs[a.e0] + dx * u, my = ys[a.e0] + dy * u;
  xs[q] = mx + (xs[q] - mx) * *k;
  ys[q] = my + (ys[q] - my) * *k;
  return true;
}

static void draw_pass(const tri_clock *tc, const target &t, bool glow) {
  float xs[3], ys[3];
  for (int r = 0; r < GRID_R; r++) {
    for (int ci = 0; ci < GRID_C; ci++) {
      const uint8_t m = tc->shown[r][ci];
      if (!m) continue;
      const piece p = {(int8_t)r, (int8_t)(ci + GRID_C0), m};
      px_pts(tc, p, xs, ys);
      draw_tri(t, xs, ys, 1, p.r, p.c, glow);
    }
  }
  for (int i = 0; i < tc->nanims; i++) {
    const anim &a = tc->anims[i];
    float k;
    if (a.started && anim_pose(tc, a, xs, ys, &k)) draw_tri(t, xs, ys, k, a.p.r, a.p.c, glow);
  }
  if (tc->layout->colon) {
    const float k = tc->spinning ? cosf(ease((float)(int32_t)(tc->now - tc->spin_start) / SPIN_MS) * 2 * PI_F) : 1;
    for (int n = 0; n < 2; n++) {
      const piece p = colon_piece(tc->layout, n);
      px_pts(tc, p, xs, ys);
      const float cx = (xs[0] + xs[1] + xs[2]) / 3;
      for (int i = 0; i < 3; i++) xs[i] = cx + (xs[i] - cx) * k;
      if (fabsf(k) >= 0.02f) draw_tri(t, xs, ys, k, p.r, p.c, glow);
    }
  }
}

static void draw_cb(lv_event_t *e) {
  tri_clock *tc = (tri_clock *)lv_event_get_user_data(e);
  lv_obj_t *obj = tc->obj;
  lv_draw_ctx_t *ctx = lv_event_get_draw_ctx(e);
  lv_area_t clip;
  if (!_lv_area_intersect(&clip, ctx->clip_area, &obj->coords)) return;
  target t;
  t.buf = (lv_color_t *)ctx->buf;
  t.stride = lv_area_get_width(ctx->buf_area);
  t.ox = ctx->buf_area->x1 - obj->coords.x1;
  t.oy = ctx->buf_area->y1 - obj->coords.y1;
  t.x0 = clip.x1 - obj->coords.x1;
  t.x1 = clip.x2 - obj->coords.x1;
  t.y0 = clip.y1 - obj->coords.y1;
  t.y1 = clip.y2 - obj->coords.y1;

  draw_background(tc, t);
  draw_pass(tc, t, true);   // every glow first, so none lies over a facet
  draw_pass(tc, t, false);
}

// ---- API ----

tri_clock *tri_clock_create(lv_obj_t *parent, const tri_layout *layout) {
  tri_clock *tc = new tri_clock();
  tc->layout = layout;
  memset(tc->text, ' ', sizeof(tc->text));
  tc->now = lv_tick_get();

  lv_obj_t *obj = lv_obj_create(parent);
  tc->obj = obj;
  lv_obj_remove_style_all(obj);
  lv_obj_set_size(obj, SCREEN_W, SCREEN_H);
  lv_obj_set_pos(obj, 0, 0);
  lv_obj_clear_flag(obj, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, tc);

  tc->timer = lv_timer_create(tick, TICK_MS, tc);
  lv_timer_pause(tc->timer);
  return tc;
}

void tri_clock_set_layout(tri_clock *tc, const tri_layout *layout) {
  tc->nanims = 0;
  tc->spinning = false;
  tc->layout = layout;
  memset(tc->shown, 0, sizeof(tc->shown));
  memset(tc->text, ' ', sizeof(tc->text));
  lv_obj_invalidate(tc->obj);
}

void tri_clock_set_text(tri_clock *tc, const char *text, bool animate) {
  const int n = tc->layout->count;
  if (animate && memcmp(tc->text, text, (size_t)n) == 0) return;  // already showing or on its way
  memcpy(tc->text, text, (size_t)n);
  finish_all(tc);
  static uint8_t goal[GRID_R][GRID_C];
  goal_for(tc, text, goal);
  if (!animate) {
    memcpy(tc->shown, goal, sizeof(tc->shown));
    lv_obj_invalidate(tc->obj);
    return;
  }
  tc->now = lv_tick_get();
  plan(tc, goal, true, tc->now);
}

uint32_t tri_clock_change_ms(tri_clock *tc, const char *text) {
  static uint8_t goal[GRID_R][GRID_C];
  goal_for(tc, text, goal);
  return plan(tc, goal, false, 0);
}

void tri_clock_spin_colon(tri_clock *tc) {
  if (!tc->layout->colon) return;
  tc->spinning = true;
  tc->spin_start = lv_tick_get();
}

void tri_clock_run(tri_clock *tc, bool running) {
  if (running) lv_timer_resume(tc->timer);
  else lv_timer_pause(tc->timer);
}

bool tri_clock_busy(const tri_clock *tc) {
  return tc->nanims > 0;
}
