// Cheese Chase face, simulated on a 40 ms timer and rendered in software straight into
// LVGL's draw buffer (like rock_clock.cpp).
//
// Everything lives on the tile grid: walls, cheese and the paths the characters take.
// The mouse and the cats move from tile centre to tile centre and only turn at a centre,
// so they can't cut through a wall. The mouse is driven by a breadth-first search from
// its tile each time it reaches a centre: to the nearest wedge a character must lose,
// else a soaked cat, a water drop when a cat is close, or the nearest crumb, steering
// clear of cats and of wedges the characters still need while there's another way. A
// cat that catches the mouse sends it off in a puff of dust, except while it's
// reshaping a character, so the time stays right. Each cat hunts its own way (one
// straight at the mouse, one cutting it off ahead, one flanking, one keeping its
// distance), heads for its corner while scattering and never turns back, but now and
// then picks a random turn. Dazed cats find their way back to the basket along a
// distance field built when a face starts.
//
// Moving things mark 40 px tiles dirty before and after each tick; the tiles are
// invalidated as merged runs, which keeps LVGL's invalidation list short.
#include "cheese_clock.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "assets/cheese_sprites.h"
#include "core/clock_time.h"
#include "core/log.h"
#include "core/mem.h"
#include "themes/blocks/block_font.h"
#include "themes/cheese/cheese_colors.h"
#include "themes/rocks/seg_font.h"

#if LV_COLOR_DEPTH != 16
#error "cheese_clock renders RGB565: LV_COLOR_DEPTH must be 16"
#endif

// Diagnostics: a heartbeat line each second (the mouse, slots, slowest tick/draw, heap).
#ifndef CHEESE_DEBUG
#define CHEESE_DEBUG 0
#endif
#if CHEESE_DEBUG
#define PLOG(fmt, ...) APP_LOG("[cheese %lu] " fmt, (unsigned long)lv_tick_get(), ##__VA_ARGS__)
#else
#define PLOG(...) ((void)0)
#endif
#define HEARTBEAT_TICKS 25

#define SCREEN_W 480
#define SCREEN_H 320
#define TICK_MS 40

// ---- Maze ----
#define TILE 12
#define MAZE_Y 4  // the maze's top edge on the screen (it is 312 px tall)
#define MAZE_W (CHEESE_COLS * TILE)
#define MAZE_H (CHEESE_ROWS * TILE)
#define CELLS (CHEESE_COLS * CHEESE_ROWS)
#define DIGIT_W 10
#define DIGIT_H 9

#define C_WALL 0x01
#define C_FLAP 0x02
#define C_BASKET 0x04
#define C_FILLER 0x08  // a small dot lives here
#define C_DROP 0x10
#define C_CHAR 0x20    // a dot of a character slot
#define C_SCAFFOLD 0x40  // a wall inside a digit slot

// A tile's dot: its brightness (0 = gone, FADE = fully there) and whether it's fading
// in or out.
#define FADE 8
#define D_LEVEL 0x0f
#define D_GROW 0x10
#define D_SHRINK 0x20

// Walls: brickwork set this far (px) back from a wall tile's open sides, with round
// outside corners and a lit edge this wide; the bricks are laid in staggered courses.
#define WALL_IN 4.0f
#define WALL_EDGE 1.5f
#define WALL_CORNER 9.0f
#define BRICK_W 8  // px per brick, mortar included
#define BRICK_H 4

// ---- Timing (ticks) ----
#define FILLER_REGROW_GAP 4     // ticks between attempts to regrow one small dot
#define CHAR_REGROW_TICKS 25    // a still-needed character dot eaten by accident comes back after this
#define CHAR_FILL_PER_TICK 2    // character dots started fading in per tick
#define DEADLINE_TICKS 200      // a character not done this long after it changed swaps by itself
#define DROP_MIN_TICKS 3000     // 2 min: an eaten water drop comes back after 2-5 minutes
#define DROP_MAX_TICKS 7500
#define DROP_GLINT 8
#define SOAKED_TICKS 160        // cats stay soaked this long...
#define SOAKED_FLASH 50         // ...flashing as they dry off for the last stretch
#define SCATTER_TICKS 175       // cats head for their corners for 7 s...
#define CHASE_TICKS 500         // ...then chase for 20 s
#define CAUGHT_FRAME_TICKS 3
#define GONE_TICKS 25           // gone this long after the puff of dust
#define SAFE_TICKS 60           // blinking, untouchable, after coming back
#define REGEN_TICKS 20          // a dazed cat waits in the basket this long before coming out again
#define BANNER_BLINK 12

// ---- Movement: sub-pixel steps per tick (16 per px; 192 from one tile centre to the next) ----
#define SUB 16
#define STEP (TILE * SUB)
#define MOUSE_SPEED 38
#define MOUSE_SPEED_BUSY 54
#define CAT_SOAKED_SPEED 20
#define CAT_BASKET_SPEED 24
#define CAT_DAZED_SPEED 64
static const int cat_speed[4] = {36, 34, 35, 33};  // a little slower than the mouse, and not in lockstep
static const int cat_release[4] = {0, 25, 110, 200};  // ticks in the basket at the start
static const int8_t scatter_corner[4][2] = {{CHEESE_COLS - 3, -2}, {2, -2}, {CHEESE_COLS - 1, CHEESE_ROWS + 1}, {0, CHEESE_ROWS + 1}};
#define CAT_RANDOM_PCT 12  // chance of a random turn at a junction
#define HIT_PX 10            // centres this close (each axis) touch

// ---- Rendering ----
#define DIRTY_TILE 40
#define DIRTY_COLS (SCREEN_W / DIRTY_TILE)
#define DIRTY_ROWS (SCREEN_H / DIRTY_TILE)
#define MAX_AREAS 24
#define SPRITE_HALF 12  // sprites are drawn at 2x: 24 px, centred on the actor
#define BANNER_PX 4     // block size of the banner letters
#define BANNER_GAP 8    // px between its lines
#define BANNER_MARGIN 6

enum { RIGHT, LEFT, UP, DOWN };
static const int8_t DX[4] = {1, -1, 0, 0};
static const int8_t DY[4] = {0, 0, -1, 1};

struct actor {
  int8_t c, r;  // the tile it's on, or leaving
  uint8_t dir;
  int16_t p;    // sub-pixel steps from (c, r)'s centre towards `dir`, 0..STEP-1
  bool stopped;
};

enum mouse_state { MOUSE_ALIVE, MOUSE_CAUGHT, MOUSE_GONE };
struct mouse_t {
  actor a;
  uint8_t state;
  int16_t timer;
  int16_t safe;
  uint16_t anim;
  int16_t wander;  // tile it roams to when there's nothing to eat; -1 = pick one
};

enum cat_state { G_BASKET, G_LEAVING, G_ACTIVE, G_SOAKED, G_DAZED };
struct cat_t {
  actor a;
  uint8_t state;
  int16_t timer;
};

struct slot_state {
  char goal;
  uint16_t work;     // ticks since it last matched its goal
  uint8_t regrow;    // ticks until accidentally eaten dots grow back
};

struct cheese_clock {
  const cheese_layout *layout;
  lv_obj_t *obj;
  lv_timer_t *timer;
  uint32_t ticks;

  uint8_t cell[CELLS];
  uint8_t dot[CELLS];
  int8_t slot_of[CELLS];
  slot_state slots[CHEESE_MAX_SLOTS];
  bool busy;

  int16_t mouse_start, home;  // the mouse's start tile; a tile inside the basket
  int16_t basket_spot[4];
  int ndrops;
  int16_t drops[4];
  uint16_t drop_wait[4];

  mouse_t mouse;
  cat_t cats[4];
  int ngh = 4;  // cats in play: the first ngh
  uint16_t soaked;   // ticks of soaking left
  uint16_t mode_ticks;
  bool chase;

  const char *banner[2];
  bool banner_on;

  uint16_t dirty[DIRTY_ROWS];

  uint32_t max_tick_ms, max_draw_ms;
};

#define W_EDGE 1
#define W_BODY 2

// Each cat's fur, eyes and markings.
static lv_color_t cat_pal[4][3];
static bool statics_ready;

// Tables and search scratch, shared by every face (only one runs at a time).
struct shared {
  uint32_t wall_pat[256][TILE];  // wall pixels (2 bits each: W_EDGE, W_BODY) for each set of open neighbours
  uint16_t bfs_dist[CELLS];
  uint8_t bfs_first[CELLS];
  uint16_t bfs_queue[CELLS];
  uint8_t avoid[CELLS];
  uint8_t field_home[CELLS];  // steps into the basket, for dazed cats going home
  uint8_t field_exit[CELLS];  // steps out of it, for cats leaving
};
static shared *sh;  // allocated once, in PSRAM on the ESP32 (~20 KB)
static const cheese_clock *field_owner;
#define FAR 0xffff
#define AV_CAT 1
#define AV_KEEP 2

// ---- Helpers ----

static inline int wrap_c(int c) {
  return (c + CHEESE_COLS) % CHEESE_COLS;
}
static inline int wrap_r(int r) {
  return (r + CHEESE_ROWS) % CHEESE_ROWS;
}
static inline int at(int c, int r) {
  return wrap_r(r) * CHEESE_COLS + wrap_c(c);
}
static inline int next_cell(int i, int dir) {
  return at(i % CHEESE_COLS + DX[dir], i / CHEESE_COLS + DY[dir]);
}

static bool mouse_can(const cheese_clock *pc, int i) {
  return !(pc->cell[i] & (C_WALL | C_FLAP | C_BASKET));
}

static bool cat_can(const cheese_clock *pc, int i, bool basket) {
  return !(pc->cell[i] & C_WALL) && (basket || !(pc->cell[i] & (C_FLAP | C_BASKET)));
}

static int rand_range(int lo, int hi) {
  return lo + rand() % (hi - lo + 1);
}

// The actor's centre in object pixels (may lie off the maze while it's in a tunnel).
static void actor_px(const actor &a, int *x, int *y) {
  *x = a.c * TILE + TILE / 2 + DX[a.dir] * a.p / SUB;
  *y = MAZE_Y + a.r * TILE + TILE / 2 + DY[a.dir] * a.p / SUB;
}

static inline int actor_cell(const actor &a) {
  return at(a.c, a.r);
}

// The tile it's closer to.
static int actor_near_cell(const actor &a) {
  return a.p < STEP / 2 ? actor_cell(a) : next_cell(actor_cell(a), a.dir);
}

static void place(actor &a, int i, int dir) {
  a.c = (int8_t)(i % CHEESE_COLS);
  a.r = (int8_t)(i / CHEESE_COLS);
  a.dir = (uint8_t)dir;
  a.p = 0;
  a.stopped = false;
}

// Turns round on the spot, mid-tile or not.
static void reverse(actor &a) {
  if (a.p) {
    const int n = next_cell(actor_cell(a), a.dir);
    a.c = (int8_t)(n % CHEESE_COLS);
    a.r = (int8_t)(n / CHEESE_COLS);
    a.p = (int16_t)(STEP - a.p);
  }
  a.dir ^= 1;
}

// ---- Characters ----

static const cheese_slot &slot_rect(const cheese_clock *pc, int k) {
  return pc->layout->slots[k];
}

// Whether tile (lc, lr) of slot `s` belongs to character `ch`.
static bool char_has(const cheese_slot &s, char ch, int lc, int lr) {
  if (s.letter) {
    const uint8_t *g = block_glyph(ch);
    return g && ((g[lr] >> (BLOCK_FONT_W - 1 - lc)) & 1);
  }
  // Digit segments a-g are bits 0-6: a top row, b/c right column, d bottom row,
  // e/f left column, g middle row; the halves of a column share the middle tile.
  uint16_t segs = 0;
  if (lr == 0) segs |= 1 << 0;
  if (lr == DIGIT_H / 2) segs |= 1 << 6;
  if (lr == DIGIT_H - 1) segs |= 1 << 3;
  if (lc == DIGIT_W - 1) segs |= (lr <= DIGIT_H / 2 ? 1 << 1 : 0) | (lr >= DIGIT_H / 2 ? 1 << 2 : 0);
  if (lc == 0) segs |= (lr <= DIGIT_H / 2 ? 1 << 5 : 0) | (lr >= DIGIT_H / 2 ? 1 << 4 : 0);
  return (seg_mask(ch, false) & segs) != 0;
}

// Whether the character tile `i` should have its dot.
static bool wanted(const cheese_clock *pc, int i) {
  const int k = pc->slot_of[i];
  if (k < 0) return false;
  const cheese_slot &s = slot_rect(pc, k);
  return char_has(s, pc->slots[k].goal, i % CHEESE_COLS - s.col, i / CHEESE_COLS - s.row);
}

static inline int level(const cheese_clock *pc, int i) {
  return pc->dot[i] & D_LEVEL;
}

// A dot the mouse can eat: there, and not on its way out.
static inline bool edible(const cheese_clock *pc, int i) {
  return level(pc, i) >= FADE / 2 && !(pc->dot[i] & D_SHRINK);
}

// A character dot the character no longer has.
static inline bool must_eat(const cheese_clock *pc, int i) {
  return (pc->cell[i] & C_CHAR) && edible(pc, i) && !wanted(pc, i);
}

// ---- Invalidation ----

// Marks object-relative pixels dirty; flushed at the end of the tick.
static void mark(cheese_clock *pc, int x1, int y1, int x2, int y2) {
  if (x2 < 0 || y2 < 0 || x1 >= SCREEN_W || y1 >= SCREEN_H) return;
  const int c1 = LV_MAX(x1, 0) / DIRTY_TILE, c2 = LV_MIN(x2, SCREEN_W - 1) / DIRTY_TILE;
  const int r1 = LV_MAX(y1, 0) / DIRTY_TILE, r2 = LV_MIN(y2, SCREEN_H - 1) / DIRTY_TILE;
  const uint16_t bits = (uint16_t)(((1u << (c2 + 1)) - 1) & ~((1u << c1) - 1));
  for (int r = r1; r <= r2; r++) pc->dirty[r] |= bits;
}

static void mark_cell(cheese_clock *pc, int i) {
  const int x = (i % CHEESE_COLS) * TILE, y = MAZE_Y + (i / CHEESE_COLS) * TILE;
  mark(pc, x, y, x + TILE - 1, y + TILE - 1);
}

// Marks a sprite's box, and its copy on the far side while it's in a tunnel.
static void mark_sprite(cheese_clock *pc, int x, int y) {
  for (int ox = -MAZE_W; ox <= MAZE_W; ox += MAZE_W)
    for (int oy = -MAZE_H; oy <= MAZE_H; oy += MAZE_H)
      mark(pc, x + ox - SPRITE_HALF - 1, y + oy - SPRITE_HALF - 1, x + ox + SPRITE_HALF, y + oy + SPRITE_HALF);
}

// Invalidates the dirty tiles as runs, merging a run with the same one in the row above.
static void flush(cheese_clock *pc) {
  lv_area_t areas[MAX_AREAS];
  int n = 0;
  bool overflow = false;
  for (int r = 0; r < DIRTY_ROWS; r++) {
    const uint16_t bits = pc->dirty[r];
    pc->dirty[r] = 0;
    for (int c = 0; c < DIRTY_COLS;) {
      if (!(bits & (1 << c))) {
        c++;
        continue;
      }
      const int start = c;
      while (c < DIRTY_COLS && (bits & (1 << c))) c++;
      const lv_coord_t x1 = (lv_coord_t)(start * DIRTY_TILE), x2 = (lv_coord_t)(c * DIRTY_TILE - 1);
      const lv_coord_t y1 = (lv_coord_t)(r * DIRTY_TILE), y2 = (lv_coord_t)((r + 1) * DIRTY_TILE - 1);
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
    lv_obj_invalidate(pc->obj);
    return;
  }
  const lv_area_t &o = pc->obj->coords;
  for (int k = 0; k < n; k++) {
    lv_area_t a = {(lv_coord_t)(o.x1 + areas[k].x1), (lv_coord_t)(o.y1 + areas[k].y1),
                   (lv_coord_t)(o.x1 + areas[k].x2), (lv_coord_t)(o.y1 + areas[k].y2)};
    lv_obj_invalidate_area(pc->obj, &a);
  }
}

// The banner's box (object pixels); false when there's no banner.
static bool banner_box(const cheese_clock *pc, int *x1, int *y1, int *x2, int *y2) {
  if (!pc->banner[0]) return false;
  const int lines = pc->banner[1] ? 2 : 1;
  int len = (int)strlen(pc->banner[0]);
  if (lines == 2) len = LV_MAX(len, (int)strlen(pc->banner[1]));
  const int w = (len * (BLOCK_FONT_W + 1) - 1) * BANNER_PX;
  const int h = lines * BLOCK_FONT_H * BANNER_PX + (lines - 1) * BANNER_GAP;
  *x1 = (SCREEN_W - w) / 2 - BANNER_MARGIN;
  *y1 = MAZE_Y + (MAZE_H - h) / 2 - BANNER_MARGIN;
  *x2 = *x1 + w + 2 * BANNER_MARGIN - 1;
  *y2 = *y1 + h + 2 * BANNER_MARGIN - 1;
  return true;
}

static void mark_moving(cheese_clock *pc) {
  int x, y;
  actor_px(pc->mouse.a, &x, &y);
  mark_sprite(pc, x, y);
  for (int g = 0; g < pc->ngh; g++) {
    actor_px(pc->cats[g].a, &x, &y);
    mark_sprite(pc, x, y);
  }
}

// ---- Maze setup ----

static void init_statics(void) {
  // Wall pixels for each combination of open neighbours (bits: N S W E NW NE SW SE).
  for (int m = 0; m < 256; m++) {
    const bool n = m & 1, s = m & 2, w = m & 4, e = m & 8;
    for (int y = 0; y < TILE; y++) {
      uint32_t row = 0;
      for (int x = 0; x < TILE; x++) {
        const float px = x + 0.5f, py = y + 0.5f, T = TILE, R = WALL_CORNER;
        const float dn = py, ds = T - py, dw = px, de = T - px;
        bool skip_n = false, skip_s = false, skip_w = false, skip_e = false;
        float d = 1e9f;
        // Outside corners: round, replacing both sides near the corner.
        const struct { bool on; float a, b; bool *s1, *s2; } outer[4] = {
          {n && w, dw, dn, &skip_n, &skip_w}, {n && e, de, dn, &skip_n, &skip_e},
          {s && w, dw, ds, &skip_s, &skip_w}, {s && e, de, ds, &skip_s, &skip_e},
        };
        for (const auto &o : outer) {
          if (!o.on || o.a >= R || o.b >= R) continue;
          *o.s1 = *o.s2 = true;
          d = LV_MIN(d, R - sqrtf((R - o.a) * (R - o.a) + (R - o.b) * (R - o.b)));
        }
        if (n && !skip_n) d = LV_MIN(d, dn);
        if (s && !skip_s) d = LV_MIN(d, ds);
        if (w && !skip_w) d = LV_MIN(d, dw);
        if (e && !skip_e) d = LV_MIN(d, de);
        // Inside corners: an open diagonal with walls on both sides of it.
        if (!n && !w && (m & 16)) d = LV_MIN(d, sqrtf(dw * dw + dn * dn));
        if (!n && !e && (m & 32)) d = LV_MIN(d, sqrtf(de * de + dn * dn));
        if (!s && !w && (m & 64)) d = LV_MIN(d, sqrtf(dw * dw + ds * ds));
        if (!s && !e && (m & 128)) d = LV_MIN(d, sqrtf(de * de + ds * ds));
        if (d >= WALL_IN) row |= (uint32_t)(d < WALL_IN + WALL_EDGE ? W_EDGE : W_BODY) << (2 * x);
      }
      sh->wall_pat[m][y] = row;
    }
  }
  const uint32_t pal[4][3] = {
    {CHEESE_TABBY, CHEESE_TABBY_EYE, CHEESE_TABBY_MARK},
    {CHEESE_GINGER, CHEESE_GINGER_EYE, CHEESE_GINGER_MARK},
    {CHEESE_BLACK, CHEESE_BLACK_EYE, CHEESE_BLACK_MARK},
    {CHEESE_CREAM, CHEESE_CREAM_EYE, CHEESE_CREAM_MARK},
  };
  for (int g = 0; g < 4; g++)
    for (int k = 0; k < 3; k++) cat_pal[g][k] = lv_color_hex(pal[g][k]);
}

// Builds the tiles from the layout's maze and slots.
static void build_maze(cheese_clock *pc) {
  const cheese_layout *l = pc->layout;
  int flap = -1;
  pc->mouse_start = -1;
  pc->ndrops = 0;
  for (int r = 0; r < CHEESE_ROWS; r++) {
    for (int c = 0; c < CHEESE_COLS; c++) {
      const int i = r * CHEESE_COLS + c;
      uint8_t f = 0;
      switch (l->maze[r][c]) {
        case '#': f = C_WALL; break;
        case '.': f = C_FILLER; break;
        case 'o': f = C_DROP; break;
        case 'H': f = C_BASKET; break;
        case '=':
          f = C_FLAP;
          if (flap < 0) flap = i;
          break;
        case 'P': pc->mouse_start = (int16_t)i; break;
        default: break;
      }
      if ((f & C_DROP) && pc->ndrops < 4) pc->drops[pc->ndrops++] = (int16_t)i;
      pc->cell[i] = f;
      pc->dot[i] = (f & (C_FILLER | C_DROP)) ? FADE : 0;
      pc->slot_of[i] = -1;
    }
  }
  for (int k = 0; k < l->count; k++) {
    const cheese_slot &s = l->slots[k];
    const int w = s.letter ? BLOCK_FONT_W : DIGIT_W, h = s.letter ? BLOCK_FONT_H : DIGIT_H;
    for (int lr = 0; lr < h; lr++) {
      for (int lc = 0; lc < w; lc++) {
        const int i = at(s.col + lc, s.row + lr);
        const bool edge = s.letter || lr % (DIGIT_H / 2) == 0 || lc == 0 || lc == DIGIT_W - 1;
        pc->cell[i] = edge ? C_CHAR : C_WALL | C_SCAFFOLD;
        pc->dot[i] = 0;
        pc->slot_of[i] = edge ? (int8_t)k : (int8_t)-1;
      }
    }
    pc->slots[k].goal = ' ';
    pc->slots[k].work = 0;
    pc->slots[k].regrow = 0;
  }
  for (int i = 0; i < 4; i++) pc->drop_wait[i] = 0;
  if (pc->mouse_start < 0) pc->mouse_start = (int16_t)at(CHEESE_COLS / 2, CHEESE_ROWS / 2);

  // The basket: a tile below the flap, and spots for the cats along that row.
  pc->home = flap >= 0 ? (int16_t)next_cell(flap, DOWN) : pc->mouse_start;
  int first = pc->home, last = pc->home;
  while ((pc->cell[next_cell(first, LEFT)] & C_BASKET)) first = next_cell(first, LEFT);
  while ((pc->cell[next_cell(last, RIGHT)] & C_BASKET)) last = next_cell(last, RIGHT);
  pc->basket_spot[0] = flap >= 0 ? (int16_t)next_cell(flap, UP) : pc->mouse_start;  // the first cat starts outside
  pc->basket_spot[1] = (int16_t)((first + last) / 2);
  pc->basket_spot[2] = (int16_t)first;
  pc->basket_spot[3] = (int16_t)last;
}

// Fills `field` with the steps from every tile to the nearest tile `goal` accepts,
// through the basket and its flap.
template <typename Goal>
static void build_field(const cheese_clock *pc, uint8_t *field, Goal goal) {
  memset(field, 0xff, CELLS);
  int head = 0, tail = 0;
  for (int i = 0; i < CELLS; i++) {
    if (!cat_can(pc, i, true) || !goal(i)) continue;
    field[i] = 0;
    sh->bfs_queue[tail++] = (uint16_t)i;
  }
  while (head < tail) {
    const int i = sh->bfs_queue[head++];
    for (int d = 0; d < 4; d++) {
      const int n = next_cell(i, d);
      if (field[n] != 0xff || !cat_can(pc, n, true)) continue;
      field[n] = (uint8_t)LV_MIN(field[i] + 1, 0xfe);
      sh->bfs_queue[tail++] = (uint16_t)n;
    }
  }
}

// The ways into and out of the basket, built when a face starts; the walls never
// change while it runs.
static void build_fields(const cheese_clock *pc) {
  build_field(pc, sh->field_home, [&](int i) { return i == pc->home; });
  build_field(pc, sh->field_exit, [&](int i) { return !(pc->cell[i] & (C_BASKET | C_FLAP)); });
  field_owner = pc;
}

static void reset_actors(cheese_clock *pc) {
  mouse_t &p = pc->mouse;
  place(p.a, pc->mouse_start, LEFT);
  p.state = MOUSE_ALIVE;
  p.timer = 0;
  p.safe = 0;
  p.anim = 0;
  p.wander = -1;
  for (int g = 0; g < pc->ngh; g++) {
    cat_t &gh = pc->cats[g];
    place(gh.a, pc->basket_spot[g], g == 0 ? LEFT : UP);
    gh.state = g == 0 ? G_ACTIVE : G_BASKET;
    gh.timer = (int16_t)cat_release[g];
  }
  pc->soaked = 0;
  pc->mode_ticks = 0;
  pc->chase = false;
}

// ---- Search ----

// Breadth-first search for the mouse from tile `start`, around tiles flagged in `avoid`
// with any of `mask`. Fills bfs_dist and bfs_first (the first step towards each tile).
static void bfs(const cheese_clock *pc, int start, uint8_t mask) {
  for (int i = 0; i < CELLS; i++) sh->bfs_dist[i] = FAR;
  int head = 0, tail = 0;
  sh->bfs_dist[start] = 0;
  sh->bfs_first[start] = pc->mouse.a.dir;
  sh->bfs_queue[tail++] = (uint16_t)start;
  while (head < tail) {
    const int i = sh->bfs_queue[head++];
    for (int d = 0; d < 4; d++) {
      const int n = next_cell(i, d);
      if (sh->bfs_dist[n] != FAR || !mouse_can(pc, n) || (sh->avoid[n] & mask)) continue;
      sh->bfs_dist[n] = (uint16_t)(sh->bfs_dist[i] + 1);
      sh->bfs_first[n] = i == start ? (uint8_t)d : sh->bfs_first[i];
      sh->bfs_queue[tail++] = (uint16_t)n;
    }
  }
}

static bool dangerous(const cat_t &g) {
  return g.state == G_ACTIVE || g.state == G_LEAVING;
}

// Flags the tiles round each dangerous cat, and the character dots to keep.
static void build_avoid(cheese_clock *pc) {
  for (int i = 0; i < CELLS; i++) sh->avoid[i] = (pc->cell[i] & C_CHAR) && edible(pc, i) && wanted(pc, i) ? AV_KEEP : 0;
  for (int g = 0; g < pc->ngh; g++) {
    const cat_t &gh = pc->cats[g];
    if (!dangerous(gh)) continue;
    const int here = actor_cell(gh.a), ahead = next_cell(here, gh.a.dir);
    const int spots[2] = {here, ahead};
    for (int s = 0; s < 2; s++) {
      sh->avoid[spots[s]] |= AV_CAT;
      for (int d = 0; d < 4; d++) sh->avoid[next_cell(spots[s], d)] |= AV_CAT;
    }
  }
}

static int manhattan(int a, int b) {
  int dc = abs(a % CHEESE_COLS - b % CHEESE_COLS), dr = abs(a / CHEESE_COLS - b / CHEESE_COLS);
  dc = LV_MIN(dc, CHEESE_COLS - dc);  // round through the tunnels
  dr = LV_MIN(dr, CHEESE_ROWS - dr);
  return dc + dr;
}

// The nearest reached tile that `pred` accepts within `limit` steps; -1 if none.
template <typename F>
static int nearest(int limit, F pred) {
  int best = -1, best_d = limit + 1;
  for (int i = 0; i < CELLS; i++) {
    if (sh->bfs_dist[i] < best_d && sh->bfs_dist[i] > 0 && sh->bfs_dist[i] != FAR && pred(i)) {
      best = i;
      best_d = sh->bfs_dist[i];
    }
  }
  return best;
}

// Where the mouse wants to go next, from a tile centre.
static int mouse_decide(cheese_clock *pc) {
  const int here = actor_cell(pc->mouse.a);
  bool any_must = false;
  for (int i = 0; i < CELLS && !any_must; i++) any_must = must_eat(pc, i);
  int threat = 99;
  for (int g = 0; g < pc->ngh; g++)
    if (dangerous(pc->cats[g])) threat = LV_MIN(threat, manhattan(here, actor_cell(pc->cats[g].a)));

  build_avoid(pc);
  // Cats can't catch it while it has wedges to clear, so it goes straight for them then.
  const uint8_t cats = any_must ? 0 : AV_CAT;
  const uint8_t passes[3] = {(uint8_t)(cats | AV_KEEP), cats, 0};
  for (int pass = 0; pass < 3; pass++) {
    bfs(pc, here, passes[pass]);
    int goal = -1;
    if (any_must) goal = nearest(FAR, [&](int i) { return must_eat(pc, i); });
    if (goal < 0 && (!any_must || pass == 2)) {
      if (pc->soaked > SOAKED_FLASH) {
        goal = nearest(16, [&](int i) {
          for (int g = 0; g < pc->ngh; g++)
            if (pc->cats[g].state == G_SOAKED && actor_near_cell(pc->cats[g].a) == i) return true;
          return false;
        });
      }
      if (goal < 0 && threat <= 6)
        goal = nearest(20, [&](int i) { return (pc->cell[i] & C_DROP) && edible(pc, i); });
      if (goal < 0) goal = nearest(FAR, [&](int i) { return (pc->cell[i] & C_FILLER) && edible(pc, i); });
    }
    if (goal >= 0) return sh->bfs_first[goal];
  }

  // Nothing to eat: roam to a random spot (the last search had nothing to sh->avoid).
  mouse_t &p = pc->mouse;
  if (p.wander < 0 || p.wander == here || sh->bfs_dist[p.wander] == FAR) {
    p.wander = -1;
    for (int tries = 0; tries < 50 && p.wander < 0; tries++) {
      const int i = rand() % CELLS;
      if (sh->bfs_dist[i] != FAR && sh->bfs_dist[i] > 6) p.wander = (int16_t)i;
    }
    if (p.wander < 0) return p.a.dir;
  }
  return sh->bfs_first[p.wander];
}

// The cat's target tile while it hunts (may lie off the maze).
static void cat_target(const cheese_clock *pc, int g, int *tc, int *tr) {
  const actor &pa = pc->mouse.a;
  const int pc_ = pa.c, pr = pa.r;
  if (!pc->chase || pc->mouse.state != MOUSE_ALIVE) {
    *tc = scatter_corner[g][0];
    *tr = scatter_corner[g][1];
    return;
  }
  switch (g) {
    case 0:  // straight at the mouse
      *tc = pc_;
      *tr = pr;
      break;
    case 1:  // four tiles ahead of it
      *tc = pc_ + 4 * DX[pa.dir];
      *tr = pr + 4 * DY[pa.dir];
      break;
    case 2: {  // two ahead of it, doubled away from the first cat
      const actor &b = pc->cats[0].a;
      *tc = 2 * (pc_ + 2 * DX[pa.dir]) - b.c;
      *tr = 2 * (pr + 2 * DY[pa.dir]) - b.r;
      break;
    }
    default: {  // chases from afar, backs off up close
      const int dc = pc_ - pc->cats[3].a.c, dr = pr - pc->cats[3].a.r;
      if (dc * dc + dr * dr > 64) {
        *tc = pc_;
        *tr = pr;
      } else {
        *tc = scatter_corner[g][0];
        *tr = scatter_corner[g][1];
      }
    }
  }
}

// The way a cat goes from a tile centre.
static int cat_decide(cheese_clock *pc, int g) {
  cat_t &gh = pc->cats[g];
  const int here = actor_cell(gh.a);
  if (gh.state == G_LEAVING || gh.state == G_DAZED) {
    // Downhill on a distance field: into the basket for a dazed cat, out of it for a cat leaving.
    const uint8_t *field = gh.state == G_DAZED ? sh->field_home : sh->field_exit;
    int best = -1, best_v = 0;
    for (int d = 0; d < 4; d++) {
      const int n = next_cell(here, d);
      if (!cat_can(pc, n, true)) continue;
      const int v = field[n];
      if (best < 0 || v < best_v) {
        best = d;
        best_v = v;
      }
    }
    return best < 0 ? gh.a.dir : best;
  }

  int options[4], n = 0;
  for (int d = 0; d < 4; d++)
    if (d != (gh.a.dir ^ 1) && cat_can(pc, next_cell(here, d), false)) options[n++] = d;
  if (!n) return gh.a.dir ^ 1;  // dead end: the only way is back
  if (n == 1) return options[0];
  if (gh.state == G_SOAKED || rand() % 100 < CAT_RANDOM_PCT) return options[rand() % n];

  int tc, tr;
  cat_target(pc, g, &tc, &tr);
  int best = options[0], best_d = 0x7fffffff;
  for (int k = 0; k < n; k++) {
    const int dc = gh.a.c + DX[options[k]] - tc, dr = gh.a.r + DY[options[k]] - tr;
    const int dist = dc * dc + dr * dr;
    if (dist < best_d) {
      best_d = dist;
      best = options[k];
    }
  }
  return best;
}

// ---- Simulation ----

static void start_soak(cheese_clock *pc) {
  pc->soaked = SOAKED_TICKS;
  for (int g = 0; g < pc->ngh; g++) {
    cat_t &gh = pc->cats[g];
    if (gh.state == G_ACTIVE) {
      gh.state = G_SOAKED;
      reverse(gh.a);
    }
  }
}

// The mouse reached the centre of tile `i`: eats what's there.
static void mouse_eat(cheese_clock *pc, int i) {
  if (!edible(pc, i)) return;
  const uint8_t f = pc->cell[i];
  if (f & C_DROP) {
    for (int k = 0; k < pc->ndrops; k++)
      if (pc->drops[k] == i) pc->drop_wait[k] = (uint16_t)rand_range(DROP_MIN_TICKS, DROP_MAX_TICKS);
    start_soak(pc);
  }
  if ((f & C_CHAR) && wanted(pc, i)) pc->slots[pc->slot_of[i]].regrow = CHAR_REGROW_TICKS;
  pc->dot[i] = 0;
  mark_cell(pc, i);
}

// Moves an actor `speed` sub-pixel steps along the grid: `decide` picks the way at each
// tile centre, `can` says whether a tile can be entered, and `arrive` is told each centre
// reached (returning true stops the move there). Against a wall it stops.
template <typename Decide, typename Arrive, typename Can>
static void advance(actor &a, int speed, Decide decide, Arrive arrive, Can can) {
  int left = speed;
  while (left > 0) {
    if (a.p == 0) {
      const int d = decide();
      const int i = actor_cell(a);
      if (!can(next_cell(i, d))) {
        a.stopped = true;
        return;
      }
      a.dir = (uint8_t)d;
      a.stopped = false;
    }
    const int step = LV_MIN(left, STEP - a.p);
    a.p = (int16_t)(a.p + step);
    left -= step;
    if (a.p == STEP) {
      const int n = next_cell(actor_cell(a), a.dir);
      a.c = (int8_t)(n % CHEESE_COLS);
      a.r = (int8_t)(n / CHEESE_COLS);
      a.p = 0;
      if (arrive(n)) return;
    }
  }
}

static void update_mouse(cheese_clock *pc) {
  mouse_t &p = pc->mouse;
  if (p.state == MOUSE_CAUGHT) {
    if (++p.timer >= CHEESE_CAUGHT_COUNT * CAUGHT_FRAME_TICKS) {
      p.state = MOUSE_GONE;
      p.timer = 0;
    }
    return;
  }
  if (p.state == MOUSE_GONE) {
    if (++p.timer >= GONE_TICKS) {
      place(p.a, pc->mouse_start, LEFT);
      p.state = MOUSE_ALIVE;
      p.safe = SAFE_TICKS;
      p.wander = -1;
    }
    return;
  }
  if (p.safe) p.safe--;
  advance(
      p.a, pc->busy ? MOUSE_SPEED_BUSY : MOUSE_SPEED, [&] { return mouse_decide(pc); },
      [&](int i) {
        mouse_eat(pc, i);
        return false;
      },
      [&](int i) { return mouse_can(pc, i); });
  if (!p.a.stopped) p.anim++;
}

static void update_cat(cheese_clock *pc, int g) {
  cat_t &gh = pc->cats[g];
  if (gh.state == G_BASKET) {
    if (gh.timer > 0) gh.timer--;
    else gh.state = G_LEAVING;
    return;
  }
  int speed = cat_speed[g];
  if (gh.state == G_SOAKED) speed = CAT_SOAKED_SPEED;
  else if (gh.state == G_DAZED) speed = CAT_DAZED_SPEED;
  else if (gh.state == G_LEAVING) speed = CAT_BASKET_SPEED;
  const bool basket = gh.state == G_LEAVING || gh.state == G_DAZED;
  advance(
      gh.a, speed, [&] { return cat_decide(pc, g); },
      [&](int i) {
        if (gh.state == G_LEAVING && !(pc->cell[i] & (C_BASKET | C_FLAP))) {
          gh.state = pc->soaked ? G_SOAKED : G_ACTIVE;
        } else if (gh.state == G_DAZED && (pc->cell[i] & C_BASKET)) {
          gh.state = G_BASKET;
          gh.timer = REGEN_TICKS;
          return true;
        }
        return false;
      },
      [&](int i) { return cat_can(pc, i, basket); });
}

// Pixel distance between two centres, the short way round the tunnels.
static bool touching(const actor &a, const actor &b) {
  int ax, ay, bx, by;
  actor_px(a, &ax, &ay);
  actor_px(b, &bx, &by);
  int dx = abs(ax - bx) % MAZE_W, dy = abs(ay - by) % MAZE_H;
  dx = LV_MIN(dx, MAZE_W - dx);
  dy = LV_MIN(dy, MAZE_H - dy);
  return dx < HIT_PX && dy < HIT_PX;
}

static void check_collisions(cheese_clock *pc) {
  mouse_t &p = pc->mouse;
  if (p.state != MOUSE_ALIVE) return;
  for (int g = 0; g < pc->ngh; g++) {
    cat_t &gh = pc->cats[g];
    if ((gh.state != G_ACTIVE && gh.state != G_SOAKED) || !touching(p.a, gh.a)) continue;
    if (gh.state == G_SOAKED) {
      gh.state = G_DAZED;
      PLOG("tagged cat %d", g);
    } else if (!p.safe && !pc->busy) {  // while it's reshaping the time, cats pass over it
      p.state = MOUSE_CAUGHT;
      p.timer = 0;
      p.a.p = 0;  // the puff of dust plays on a tile centre
      if (actor_near_cell(p.a) != actor_cell(p.a)) place(p.a, actor_near_cell(p.a), p.a.dir);
      PLOG("caught by cat %d", g);
      return;
    }
  }
}

static void update_modes(cheese_clock *pc) {
  if (pc->soaked && !--pc->soaked) {
    for (int g = 0; g < pc->ngh; g++)
      if (pc->cats[g].state == G_SOAKED) pc->cats[g].state = G_ACTIVE;
  }
  if (pc->soaked) return;  // the scatter/chase clock stops while they're soaked
  if (++pc->mode_ticks >= (pc->chase ? CHASE_TICKS : SCATTER_TICKS)) {
    pc->mode_ticks = 0;
    pc->chase = !pc->chase;
    for (int g = 0; g < pc->ngh; g++)
      if (pc->cats[g].state == G_ACTIVE) reverse(pc->cats[g].a);
  }
}

// Fades dots in and out, regrows crumbs and water drops.
static void update_dots(cheese_clock *pc) {
  for (int i = 0; i < CELLS; i++) {
    uint8_t &d = pc->dot[i];
    if (d & D_GROW) {
      if ((d & D_LEVEL) < FADE) d++;
      if ((d & D_LEVEL) >= FADE) d = FADE;
      mark_cell(pc, i);
    } else if (d & D_SHRINK) {
      if (d & D_LEVEL) d--;
      if (!(d & D_LEVEL)) d = 0;
      mark_cell(pc, i);
    }
  }
  if (pc->ticks % FILLER_REGROW_GAP == 0) {
    const int i = rand() % CELLS;
    if ((pc->cell[i] & C_FILLER) && !pc->dot[i] && manhattan(i, actor_cell(pc->mouse.a)) > 4) pc->dot[i] = D_GROW;
  }
  for (int k = 0; k < pc->ndrops; k++) {
    if (pc->drop_wait[k] && !--pc->drop_wait[k]) pc->dot[pc->drops[k]] = D_GROW;
  }
  if (pc->ticks % DROP_GLINT == 0)
    for (int k = 0; k < pc->ndrops; k++) mark_cell(pc, pc->drops[k]);
}

// Works each character towards its goal: once the dots it no longer has are gone, the
// missing ones fade in. Past the deadline the leftovers fade out by themselves.
static void update_slots(cheese_clock *pc) {
  pc->busy = false;
  for (int k = 0; k < pc->layout->count; k++) {
    slot_state &st = pc->slots[k];
    const cheese_slot &s = slot_rect(pc, k);
    const int w = s.letter ? BLOCK_FONT_W : DIGIT_W, h = s.letter ? BLOCK_FONT_H : DIGIT_H;
    int must = 0, missing = 0, fading = 0;
    for (int lr = 0; lr < h; lr++) {
      for (int lc = 0; lc < w; lc++) {
        const int i = at(s.col + lc, s.row + lr);
        if (pc->slot_of[i] != k) continue;
        const uint8_t d = pc->dot[i];
        if (d & (D_GROW | D_SHRINK)) fading++;
        if (char_has(s, st.goal, lc, lr)) {
          if (!(d & D_GROW) && ((d & D_SHRINK) || (d & D_LEVEL) < FADE)) missing++;
        } else if ((d & D_LEVEL) && !(d & D_SHRINK)) {
          must++;
        }
      }
    }
    if (st.regrow) st.regrow--;
    const bool work = must || (missing && !st.regrow) || fading;
    if (!work && !missing) {
      st.work = 0;
      continue;
    }
    if (must || missing > 0) {
      if (st.work < 0xffff) st.work++;
      if (must) pc->busy = true;
    }
    if (must && st.work > DEADLINE_TICKS) {
      // Out of time: the leftovers fade away.
      PLOG("slot %d deadline: %d dots fade", k, must);
      for (int lr = 0; lr < h; lr++)
        for (int lc = 0; lc < w; lc++) {
          const int i = at(s.col + lc, s.row + lr);
          if (pc->slot_of[i] == k && !char_has(s, st.goal, lc, lr) && (pc->dot[i] & D_LEVEL))
            pc->dot[i] = (uint8_t)((pc->dot[i] & D_LEVEL) | D_SHRINK);
        }
      must = 0;
    }
    if (must || st.regrow || !missing) continue;
    // Clear: the new dots fade in a couple at a time, in reading order.
    pc->busy = true;
    int started = 0;
    for (int lr = 0; lr < h && started < CHAR_FILL_PER_TICK; lr++)
      for (int lc = 0; lc < w && started < CHAR_FILL_PER_TICK; lc++) {
        const int i = at(s.col + lc, s.row + lr);
        const uint8_t d = pc->dot[i];
        if (pc->slot_of[i] != k || !char_has(s, st.goal, lc, lr) || (d & D_GROW)) continue;
        if (!(d & D_SHRINK) && (d & D_LEVEL) >= FADE) continue;
        pc->dot[i] = (uint8_t)((d & D_LEVEL) | D_GROW);
        started++;
      }
  }
}

static void tick(lv_timer_t *t) {
  cheese_clock *pc = (cheese_clock *)t->user_data;
  const uint32_t start = lv_tick_get();
  if (field_owner != pc) build_fields(pc);
  pc->ticks++;
  mark_moving(pc);
  update_slots(pc);
  update_dots(pc);
  update_modes(pc);
  update_mouse(pc);
  for (int g = 0; g < pc->ngh; g++) update_cat(pc, g);
  check_collisions(pc);
  if (pc->banner[0] && pc->ticks % BANNER_BLINK == 0) {
    pc->banner_on = !pc->banner_on;
    int x1, y1, x2, y2;
    banner_box(pc, &x1, &y1, &x2, &y2);
    mark(pc, x1, y1, x2, y2);
  }
  mark_moving(pc);
  flush(pc);

  const uint32_t ms = lv_tick_elaps(start);
  if (ms > pc->max_tick_ms) pc->max_tick_ms = ms;
#if CHEESE_DEBUG
  if (pc->ticks % HEARTBEAT_TICKS == 0) {
    char goals[CHEESE_MAX_SLOTS + 1] = {0};
    for (int k = 0; k < pc->layout->count; k++) goals[k] = pc->slots[k].goal;
    PLOG("hb mouse=(%d,%d) st=%d busy=%d goals=\"%s\" work0=%u max_tick=%lums max_draw=%lums", pc->mouse.a.c,
         pc->mouse.a.r, pc->mouse.state, pc->busy, goals, pc->slots[0].work, (unsigned long)pc->max_tick_ms,
         (unsigned long)pc->max_draw_ms);
#ifdef ARDUINO
    PLOG("  heap free=%u min=%u maxblock=%u", (unsigned)ESP.getFreeHeap(), (unsigned)ESP.getMinFreeHeap(),
         (unsigned)ESP.getMaxAllocHeap());
#endif
    pc->max_tick_ms = pc->max_draw_ms = 0;
  }
#endif
}

// ---- Drawing ----

struct target {
  lv_color_t *buf;
  int stride;
  int ox, oy;          // buffer origin, in object pixel coordinates
  int x0, y0, x1, y1;  // clip rectangle, in object pixel coordinates, inclusive
};

static inline void plot(const target &t, int x, int y, lv_color_t c) {
  if (x < t.x0 || x > t.x1 || y < t.y0 || y > t.y1) return;
  t.buf[(y - t.oy) * t.stride + (x - t.ox)] = c;
}

static void fill(const target &t, int x1, int y1, int x2, int y2, lv_color_t c) {
  x1 = LV_MAX(x1, t.x0);
  y1 = LV_MAX(y1, t.y0);
  x2 = LV_MIN(x2, t.x1);
  y2 = LV_MIN(y2, t.y1);
  for (int y = y1; y <= y2; y++) {
    lv_color_t *row = t.buf + (y - t.oy) * t.stride - t.ox;
    for (int x = x1; x <= x2; x++) row[x] = c;
  }
}

static inline bool visible(const target &t, int x1, int y1, int x2, int y2) {
  return x2 >= t.x0 && x1 <= t.x1 && y2 >= t.y0 && y1 <= t.y1;
}

static bool is_wall(const cheese_clock *pc, int c, int r) {
  if (c < 0 || r < 0 || c >= CHEESE_COLS || r >= CHEESE_ROWS) return true;
  return pc->cell[r * CHEESE_COLS + c] & C_WALL;
}

static void draw_tile(const cheese_clock *pc, const target &t, int c, int r) {
  const int i = r * CHEESE_COLS + c;
  const int x = c * TILE, y = MAZE_Y + r * TILE;
  const uint8_t f = pc->cell[i];
  if (f & C_WALL) {
    const int m = !is_wall(pc, c, r - 1) | !is_wall(pc, c, r + 1) << 1 | !is_wall(pc, c - 1, r) << 2 |
                  !is_wall(pc, c + 1, r) << 3 | !is_wall(pc, c - 1, r - 1) << 4 | !is_wall(pc, c + 1, r - 1) << 5 |
                  !is_wall(pc, c - 1, r + 1) << 6 | !is_wall(pc, c + 1, r + 1) << 7;
    const bool scaffold = f & C_SCAFFOLD;
    const lv_color_t edge = lv_color_hex(scaffold ? CHEESE_SCAFFOLD_EDGE : CHEESE_BRICK_EDGE);
    const lv_color_t brick[2] = {lv_color_hex(scaffold ? CHEESE_SCAFFOLD : CHEESE_BRICK),
                                 lv_color_hex(scaffold ? CHEESE_SCAFFOLD_ALT : CHEESE_BRICK_ALT)};
    const lv_color_t mortar = lv_color_hex(scaffold ? CHEESE_SCAFFOLD_MORTAR : CHEESE_MORTAR);
    for (int py = 0; py < TILE; py++) {
      const uint32_t bits = sh->wall_pat[m][py];
      if (!bits) continue;
      for (int px = 0; px < TILE; px++) {
        const int k = (bits >> (2 * px)) & 3;
        if (!k) continue;
        if (k == W_EDGE) {
          plot(t, x + px, y + py, edge);
          continue;
        }
        // Bricks on the screen's own grid, so they run on from tile to tile: every other
        // course shifted half a brick, and the shade picked per brick so it isn't a checkerboard.
        const int gx = x + px, gy = y + py, course = gy / BRICK_H;
        const int bx = gx + (course & 1) * (BRICK_W / 2);
        if (gy % BRICK_H == 0 || bx % BRICK_W == 0) {
          plot(t, gx, gy, mortar);
        } else {
          const unsigned n = (unsigned)(bx / BRICK_W) * 7u + (unsigned)course * 13u;
          plot(t, gx, gy, brick[(n ^ (n >> 3)) & 1]);
        }
      }
    }
    return;
  }
  if (f & C_FLAP) {
    fill(t, x, y + TILE / 2 - 1, x + TILE - 1, y + TILE / 2, lv_color_hex(CHEESE_FLAP));
    return;
  }
  const int lvl = pc->dot[i] & D_LEVEL;
  if (!lvl) return;
  const int cx = x + TILE / 2, cy = y + TILE / 2;
  const lv_opa_t opa = (lv_opa_t)(255 * lvl / FADE);
  if (f & C_DROP) {
    // A water drop, its highlight glinting on and off.
    static const uint8_t rows[9] = {0x10, 0x10, 0x38, 0x38, 0x7c, 0x7c, 0x7c, 0x7c, 0x38};
    const lv_color_t col = lv_color_mix(lv_color_hex(CHEESE_DROP), lv_color_black(), opa);
    for (int py = 0; py < 9; py++)
      for (int px = 0; px < 8; px++)
        if (rows[py] & (0x80 >> px)) plot(t, cx - 4 + px, cy - 5 + py, col);
    if ((pc->ticks / DROP_GLINT) % 2) {
      const lv_color_t shine = lv_color_mix(lv_color_hex(CHEESE_DROP_SHINE), lv_color_black(), opa);
      plot(t, cx - 2, cy - 1, shine);
      plot(t, cx - 2, cy, shine);
    }
  } else if (f & C_CHAR) {
    // A wedge of cheese with a couple of holes, big enough that a character's wedges read
    // as strokes.
    static const uint8_t rows[6] = {0x06, 0x1e, 0x7e, 0xfe, 0xee, 0xbe};
    static const uint8_t holes[6] = {0x00, 0x00, 0x00, 0x00, 0x10, 0x40};
    const lv_color_t col = lv_color_mix(lv_color_hex(CHEESE_WEDGE), lv_color_black(), opa);
    const lv_color_t hole = lv_color_mix(lv_color_hex(CHEESE_WEDGE_HOLE), lv_color_black(), opa);
    for (int py = 0; py < 6; py++)
      for (int px = 0; px < 8; px++) {
        const uint8_t b = 0x80 >> px;
        if (rows[py] & b) plot(t, cx - 4 + px, cy - 3 + py, col);
        else if (holes[py] & b) plot(t, cx - 4 + px, cy - 3 + py, hole);
      }
  } else {
    fill(t, cx - 1, cy - 1, cx, cy, lv_color_mix(lv_color_hex(CHEESE_CRUMB), lv_color_black(), opa));
  }
}

// Draws a 12 x 12 sprite at 2x centred on (cx, cy), with its copy across a tunnel.
static void draw_sprite(const target &t, const cheese_sprite &s, int cx, int cy, const lv_color_t pal[4]) {
  for (int ox = -MAZE_W; ox <= MAZE_W; ox += MAZE_W) {
    for (int oy = -MAZE_H; oy <= MAZE_H; oy += MAZE_H) {
      const int x0 = cx + ox - SPRITE_HALF, y0 = cy + oy - SPRITE_HALF;
      if (!visible(t, x0, y0, x0 + 2 * CHEESE_SPRITE_SIZE - 1, y0 + 2 * CHEESE_SPRITE_SIZE - 1)) continue;
      for (int r = 0; r < CHEESE_SPRITE_SIZE; r++) {
        const uint32_t row = s[r];
        if (!row) continue;
        for (int c = 0; c < CHEESE_SPRITE_SIZE; c++) {
          const int k = (row >> (2 * c)) & 3;
          if (k) fill(t, x0 + 2 * c, y0 + 2 * r, x0 + 2 * c + 1, y0 + 2 * r + 1, pal[k]);
        }
      }
    }
  }
}

static void draw_mouse(const cheese_clock *pc, const target &t) {
  const mouse_t &p = pc->mouse;
  if (p.state == MOUSE_GONE) return;
  if (p.safe && (p.safe / 4) % 2) return;  // blinking after coming back
  int x, y;
  actor_px(p.a, &x, &y);
  const lv_color_t pal[4] = {lv_color_black(), lv_color_hex(CHEESE_MOUSE), lv_color_hex(CHEESE_MOUSE_PINK),
                             lv_color_hex(CHEESE_MOUSE_EYE)};
  if (p.state == MOUSE_CAUGHT) {
    draw_sprite(t, cheese_caught_sprites[LV_MIN(p.timer / CAUGHT_FRAME_TICKS, CHEESE_CAUGHT_COUNT - 1)], x, y, pal);
    return;
  }
  const int stride = p.a.stopped ? 0 : (p.anim / 3) % 2;
  draw_sprite(t, cheese_mouse_sprites[p.a.dir * 2 + stride], x, y, pal);
}

static void draw_cat(const cheese_clock *pc, const target &t, int g) {
  const cat_t &gh = pc->cats[g];
  int x, y;
  actor_px(gh.a, &x, &y);
  const int frame = (pc->ticks / 4) % 2;
  if (gh.state == G_DAZED) {
    // Fur dimmed, stars going round, on the way back to the basket.
    const lv_color_t pal[4] = {lv_color_black(), lv_color_mix(cat_pal[g][0], lv_color_black(), 140),
                               lv_color_hex(CHEESE_STARS), lv_color_black()};
    draw_sprite(t, cheese_dazed_sprites[frame], x, y, pal);
    return;
  }
  lv_color_t pal[4] = {lv_color_black(), cat_pal[g][0], cat_pal[g][1], cat_pal[g][2]};
  if (gh.state == G_SOAKED) {
    const bool drying = pc->soaked < SOAKED_FLASH && (pc->soaked / 5) % 2;
    pal[1] = lv_color_hex(drying ? CHEESE_DRYING : CHEESE_SOAKED);
    pal[2] = lv_color_hex(CHEESE_SOAKED_EYE);
    pal[3] = lv_color_hex(CHEESE_SOAKED_MARK);
  }
  const int dir = gh.state == G_BASKET ? DOWN : gh.a.dir;  // waiting in the basket, it looks out
  draw_sprite(t, cheese_cat_sprites[dir * 2 + frame], x, y, pal);
}

static void draw_banner(const cheese_clock *pc, const target &t) {
  int x1, y1, x2, y2;
  if (!pc->banner_on || !banner_box(pc, &x1, &y1, &x2, &y2) || !visible(t, x1, y1, x2, y2)) return;
  fill(t, x1, y1, x2, y2, lv_color_black());
  const lv_color_t col = lv_color_hex(CHEESE_BANNER);
  const int box_w = x2 - x1 + 1 - 2 * BANNER_MARGIN;
  for (int line = 0; line < 2 && pc->banner[line]; line++) {
    const char *s = pc->banner[line];
    const int len = (int)strlen(s);
    const int w = (len * (BLOCK_FONT_W + 1) - 1) * BANNER_PX;
    const int lx = x1 + BANNER_MARGIN + (box_w - w) / 2;
    const int ly = y1 + BANNER_MARGIN + line * (BLOCK_FONT_H * BANNER_PX + BANNER_GAP);
    for (int k = 0; k < len; k++) {
      const uint8_t *g = block_glyph(s[k]);
      if (!g) continue;
      for (int r = 0; r < BLOCK_FONT_H; r++)
        for (int c = 0; c < BLOCK_FONT_W; c++) {
          if (!((g[r] >> (BLOCK_FONT_W - 1 - c)) & 1)) continue;
          const int bx = lx + (k * (BLOCK_FONT_W + 1) + c) * BANNER_PX, by = ly + r * BANNER_PX;
          fill(t, bx, by, bx + BANNER_PX - 1, by + BANNER_PX - 1, col);
        }
    }
  }
}

static void draw_cb(lv_event_t *e) {
  cheese_clock *pc = (cheese_clock *)lv_event_get_user_data(e);
  const uint32_t start = lv_tick_get();
  lv_obj_t *obj = pc->obj;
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

  // The screen's black background is already drawn underneath.
  const int c0 = LV_MAX(t.x0 / TILE, 0), c1 = LV_MIN(t.x1 / TILE, CHEESE_COLS - 1);
  const int r0 = LV_MAX((t.y0 - MAZE_Y) / TILE, 0), r1 = LV_MIN((t.y1 - MAZE_Y) / TILE, CHEESE_ROWS - 1);
  for (int r = r0; r <= r1; r++)
    for (int c = c0; c <= c1; c++) draw_tile(pc, t, c, r);

  // Cats pass over the mouse, except while it is caught.
  const bool caught = pc->mouse.state == MOUSE_CAUGHT;
  if (!caught) draw_mouse(pc, t);
  for (int g = pc->ngh - 1; g >= 0; g--) draw_cat(pc, t, g);
  if (caught) draw_mouse(pc, t);
  draw_banner(pc, t);

  const uint32_t ms = lv_tick_elaps(start);
  if (ms > pc->max_draw_ms) pc->max_draw_ms = ms;
}

// ---- API ----

cheese_clock *cheese_clock_create(lv_obj_t *parent, const cheese_layout *layout) {
  if (!statics_ready) {
    statics_ready = true;
    sh = (shared *)alloc_large(sizeof(shared));
    init_statics();
    srand((unsigned)time_source_now_ms());
  }
  cheese_clock *pc = new cheese_clock();
  pc->layout = layout;
  build_maze(pc);
  reset_actors(pc);

  lv_obj_t *obj = lv_obj_create(parent);
  pc->obj = obj;
  lv_obj_remove_style_all(obj);
  lv_obj_set_size(obj, SCREEN_W, SCREEN_H);
  lv_obj_set_pos(obj, 0, 0);
  lv_obj_clear_flag(obj, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, pc);

  pc->timer = lv_timer_create(tick, TICK_MS, pc);
  lv_timer_pause(pc->timer);
  return pc;
}

void cheese_clock_set_text(cheese_clock *pc, const char *text, bool animate) {
  for (int k = 0; k < pc->layout->count; k++) pc->slots[k].goal = text[k];
  if (animate) return;  // update_slots works out the rest
  for (int i = 0; i < CELLS; i++) {
    if (!(pc->cell[i] & C_CHAR)) continue;
    pc->dot[i] = wanted(pc, i) ? FADE : 0;
  }
  for (int k = 0; k < pc->layout->count; k++) {
    pc->slots[k].work = 0;
    pc->slots[k].regrow = 0;
  }
  pc->busy = false;
  lv_obj_invalidate(pc->obj);
}

void cheese_clock_set_banner(cheese_clock *pc, const char *line1, const char *line2) {
  int x1, y1, x2, y2;
  if (banner_box(pc, &x1, &y1, &x2, &y2)) mark(pc, x1, y1, x2, y2);
  pc->banner[0] = line1;
  pc->banner[1] = line1 ? line2 : NULL;
  pc->banner_on = line1 != NULL;
  if (banner_box(pc, &x1, &y1, &x2, &y2)) mark(pc, x1, y1, x2, y2);
  flush(pc);
  // Everyone out of the basket: the banner covers it.
  if (line1)
    for (int g = 0; g < pc->ngh; g++)
      if (pc->cats[g].state == G_BASKET) pc->cats[g].timer = 0;
}

void cheese_clock_set_cats(cheese_clock *pc, int count) {
  pc->ngh = LV_CLAMP(1, count, 4);
  mark(pc, 0, 0, SCREEN_W - 1, SCREEN_H - 1);
}

void cheese_clock_spawn_on_drop(cheese_clock *pc, int col, int row) {
  const int i = at(col, row);
  reset_actors(pc);
  if (!(pc->cell[i] & C_DROP)) return;
  place(pc->mouse.a, i, LEFT);
  pc->dot[i] = FADE;  // the drop is there to be taken, even if it hasn't grown back
  mouse_eat(pc, i);
  mark(pc, 0, 0, SCREEN_W - 1, SCREEN_H - 1);
}

void cheese_clock_run(cheese_clock *pc, bool running) {
  if (running) {
    build_fields(pc);
    lv_timer_resume(pc->timer);
  } else {
    lv_timer_pause(pc->timer);
  }
}

bool cheese_clock_busy(const cheese_clock *pc) {
  for (int i = 0; i < CELLS; i++) {
    if (!(pc->cell[i] & C_CHAR)) continue;
    const uint8_t d = pc->dot[i];
    if (d & (D_GROW | D_SHRINK)) return true;
    if (wanted(pc, i) != ((d & D_LEVEL) == FADE)) return true;
  }
  return false;
}
