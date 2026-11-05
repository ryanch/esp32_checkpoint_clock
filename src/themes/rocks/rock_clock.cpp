// Rock-field face, simulated on a 40 ms timer and rendered in software straight into
// LVGL's draw buffer (like block_clock.cpp).
//
// Each character segment is a capsule (centreline plus half thickness) cut into two or
// three convex shards, filled in sandstone. Rocks are jagged polygons that drift,
// wrap around the screen and bounce off lit segments. The ship never wraps or enters a
// character's box; it has two jobs: shooting the segments a character must lose (busy),
// and otherwise hunting rocks (idle): it picks the one it can get a shot at soonest,
// flies after it, then turns on it and fires, and it takes a shot at any rock that
// lines up with its nose on the way. It turns and banks smoothly rather than snapping.
// While busy it is shielded so the clock stays on time; idle, a rock can destroy it.
//
// Moving things mark 40 px tiles dirty before and after each tick; the tiles are
// invalidated as merged runs, which keeps LVGL's invalidation list short.
//
// Inspired by TechTalkies' Retro-Game-Clock.
#include "rock_clock.h"

#include <math.h>
#include <stdlib.h>
#include <string.h>
#include "core/clock_time.h"
#include "core/log.h"
#include "themes/rocks/rocks_colors.h"
#include "themes/rocks/seg_font.h"

#if LV_COLOR_DEPTH != 16
#error "rock_clock renders RGB565: LV_COLOR_DEPTH must be 16"
#endif

// Diagnostics for hunting hangs on the device: a heartbeat line each second (ship, slots,
// object counts, slowest tick/draw), event lines (shots, hits, explosions, pop-ins), stuck
// detection, and checks for NaN/runaway values. Set to 0 to silence.
// Switched off after the split_rock memory-corruption fix (rocks with garbage positions
// were showing up as "INSANE rock" / "bad point" lines). Set back to 1 to chase any future
// hang or glitch; pair it with the loop-task watchdog in main.cpp to get a backtrace.
#define ROCK_DEBUG 0
#if ROCK_DEBUG
#define RLOG(fmt, ...) APP_LOG("[rock %lu] " fmt, (unsigned long)lv_tick_get(), ##__VA_ARGS__)
#else
#define RLOG(...) ((void)0)
#endif
#define HEARTBEAT_TICKS 25     // one second
#define SLOW_TICK_MS 30        // log any tick or draw slower than this
#define STUCK_LOG_TICKS 100    // while a character is being worked on, dump state this often

#define SCREEN_W 480
#define SCREEN_H 320
#define TICK_MS 40
#define PI_F 3.14159265f

// Characters.
#define HT_DIGIT 0.09f    // half thickness of a 7-segment bar, as a fraction of slot width
#define HT_LETTER 0.07f   // and of a 14-segment bar
#define SHARD_GAP 1.0f    // px each side of a cut between shards
#define SHARD_PTS 8
#define POP_TICKS 8       // a new character grows in this long
#define POP_WAIT 8        // ticks between a character shattering and its replacement popping in
#define COLON_R 6

// Drifting rocks.
#define MAX_ROCKS 16
#define ROCK_PTS 10
#define ROCK_WEIGHT 12       // large = 4, medium = 2, small = 1: spawn while below this
#define ROCK_SPAWN_GAP 50    // ticks between spawns
#define ROCK_MIN_SPEED 0.4f  // px per tick
#define ROCK_BOUNCE 0.7f     // share of the speed into a character that comes back out
static const float rock_radius[3] = {22, 13, 7};
static const int rock_weight[3] = {4, 2, 1};
static const int rock_points[3] = {10, 9, 7};

// Ship.
#define SHIP_R 9
#define SHIP_TURN 0.2f        // top turn rate, rad per tick
#define SHIP_TURN_BUSY 0.32f
#define SHIP_TURN_ACC 0.05f   // rad per tick^2: turns ease in and out instead of snapping
#define SHIP_TURN_ACC_BUSY 0.08f
#define SHIP_TURN_DEAD 0.03f  // heading error it lets be, so it doesn't hunt about its heading
#define SHIP_THRUST 0.3f      // px per tick^2
#define SHIP_DRAG 0.96f
#define SHIP_MAX_SPEED 3.5f   // px per tick
#define SHIP_MAX_SPEED_BUSY 6.0f
#define SHIP_ARRIVE 14        // px from its goal that counts as there
#define STANDOFF 100          // px it keeps from the rock it hunts
#define FIRE_RANGE 190        // px from a segment it shoots from
#define FIRE_COOLDOWN 6       // ticks
#define IDLE_BULLETS 6        // at most this many shots at rocks in flight
#define AIM_TOLERANCE 0.08f   // rad, for a shot at a segment
#define AIM_SLOP 0.12f        // rad beyond a rock's own size it still takes a pot shot
#define AIM_SPRAY 0.22f       // rad it sprays within at the rock it's attacking
#define SHOT_REACH 380        // px: farthest rock it shoots at
#define THREAT_TICKS 75       // how far ahead it predicts rocks reaching a character
#define ATTACK_ENTER 210      // px to its target's aim point where it turns to shoot...
#define ATTACK_EXIT 280       // ...and where it gives up and flies after it again
#define ATTACK_MAX_TICKS 60   // attacking one rock this long without a kill: try another
#define MODE_MIN_TICKS 10     // at least this long flying or attacking before switching
#define RETARGET_TICKS 10     // how often it looks for a better rock
#define STUCK_TICKS 25        // flying this long without getting 8 px closer counts as stuck
#define NO_FIRE_TICKS 75      // this long without a shot at rocks: try another one
#define DEAD_TICKS 30         // pieces fly apart this long...
#define REFORM_TICKS 20       // ...then come back together over this long
#define SAFE_TICKS 40         // invulnerable (blinking) after reforming
#define SHIELD_TICKS 8        // shield ring shows this long after a bump
#define SHIELD_IDLE_TICKS 1500       // average gap between show-off shield flashes (~1 min)
#define SHIELD_FLASH_TICKS 16        // how long a show-off flash lasts
#define SHIELD_NEAR_MARGIN 14        // flash when a rock is this close to hitting
#define SHIELD_NEAR_COOLDOWN 200     // minimum gap between near-rock flashes

// Bullets and debris.
#define MAX_BULLETS 8
#define BULLET_SPEED 10.0f
#define BULLET_LIFE 45
#define MAX_SHARDS 48
#define SHARD_LIFE 28
#define MAX_SPARKS 48
#define SPARK_LIFE 14
#define STAR_COUNT 28

// Dirty tiles.
#define TILE 40
#define TILE_COLS (SCREEN_W / TILE)
#define TILE_ROWS (SCREEN_H / TILE)
#define MAX_AREAS 24

// Ship navigation grid.
#define NAV_CELL 8
#define NAV_W (SCREEN_W / NAV_CELL)
#define NAV_H (SCREEN_H / NAV_CELL)
#define NAV_MAX_WP 24
#define NAV_MARGIN 2          // px of clearance kept beyond the ship's radius
#define NAV_REPLAN_TICKS 15
#define NAV_REPLAN_MOVE 32    // px the goal moves before the route is replanned
#define NAV_ESC_MAX 48        // longest way out of a squeeze
#define NAV_ISLAND_MIN 40     // free cells fewer than this cut off from the rest are blocked

struct seg_geom {
  float ax, ay, bx, by, ht;  // capsule
  int8_t shards;
  int8_t n[3];
  int16_t pts[3][SHARD_PTS][2];
  int16_t x1, y1, x2, y2;  // bounding box
};

struct slot_state {
  uint16_t lit, goal;  // segments drawn now / wanted
  uint8_t pop;         // ticks left of the pop-in
  uint8_t wait;        // ticks before an emptied slot's replacement pops in
  uint8_t nseg;
  seg_geom seg[SEG_MAX];
};

struct rock {
  bool alive;
  uint16_t id;  // new for every rock, as split pieces reuse slots
  uint8_t size, n;
  float x, y, vx, vy, ang, spin, r;
  float rad[ROCK_PTS];
};

struct bullet {
  bool alive;
  int8_t slot, seg;  // the segment it was fired at; slot -1 for a shot at a rock
  int16_t life;
  float x, y, vx, vy;
};

struct shard {
  bool alive;
  uint8_t n;
  int16_t life;
  float x, y, vx, vy, ang, spin, r;
  float px[SHARD_PTS], py[SHARD_PTS];  // relative to x, y
};

struct spark {
  int16_t life;
  uint32_t color;
  float x, y, vx, vy;
};

enum ship_state { SHIP_ALIVE, SHIP_DEAD, SHIP_REFORM };
enum ship_mode { MODE_CRUISE, MODE_ATTACK };  // flying after a rock / turned on it, shooting

struct ship_t {
  ship_state state;
  float x, y, vx, vy, ang;
  float angv;      // turn rate, rad per tick
  float avx, avy;  // smoothed push away from nearby rocks
  bool thrust;
  int timer, cooldown, shield, safe;
  int shield_next, shield_cd;  // ticks to the next show-off flash / near-rock flash cooldown
  float sx, sy, sang;  // where it reforms
  int8_t tslot, tseg;  // segment it is working on
  int target_rock;  // rock it is hunting (-1 = none)
  uint16_t target_id;
  float appr;       // bearing from the target it comes at it from
  uint8_t mode;     // ship_mode
  bool stuck;       // made no headway: attack from where it is, or pick a new wander point
  int mode_ticks, retarget, no_fire;  // ticks in this mode / since looking for a better target / since a shot
  float prog_best;  // least distance still to go since it last made headway...
  int prog_ticks;   // ...and how long ago that was
  float wx, wy;  // wander point while there's nothing to shoot
};

struct rock_clock {
  const rock_layout *layout;
  lv_obj_t *obj;
  lv_timer_t *timer;
  uint32_t ticks;

  slot_state slots[ROCK_MAX_SLOTS];
  bool colon_on;
  bool spawn_eights;
  float colon_x[2], colon_y[2];
  float colon_px[2][6], colon_py[2][6];

  rock rocks[MAX_ROCKS];
  int spawn_wait;
  uint16_t next_rock_id;
  bullet bullets[MAX_BULLETS];
  shard shards[MAX_SHARDS];
  spark sparks[MAX_SPARKS];
  ship_t ship;
  int16_t stars[STAR_COUNT][2];

  uint16_t dirty[TILE_ROWS];

  // Ship navigation: which cells of the screen the characters block, and the route being flown.
  uint8_t nav_block[NAV_W * NAV_H];
  uint8_t nav_tight[NAV_W * NAV_H];  // 1 = on a segment, 2 = open to the outside, 0 = enclosed
  int nav_trapped;                   // ticks the ship has been shut inside a character
  uint16_t nav_lit[ROCK_MAX_SLOTS];  // the lit segments the grid was built for
  bool nav_built;
  float nav_wp[NAV_MAX_WP][2];
  int nav_n, nav_i, nav_age;
  float nav_gx, nav_gy;  // the goal the route was planned for
  bool nav_noroute;      // no way to get any closer to the goal this tick

  // Diagnostics.
  uint32_t busy_ticks;                 // consecutive ticks with a character to work on
  uint32_t max_tick_ms, max_draw_ms;   // slowest since the last heartbeat
  uint32_t draw_count;
  const char *phase;                   // what the tick is doing (for the heartbeat)
};

// The ship: a mining drill, a blocky body with a pointed drill bit along +x.
#define SHIP_NOSE 12
#define SHIP_PTS 7
static const float ship_pts[SHIP_PTS][2] = {
  {SHIP_NOSE, 0}, {3, -4}, {3, -6}, {-9, -6}, {-9, 6}, {3, 6}, {3, 4},
};
#define WARP_R 28.0f  // px: the warp-in ring starts this wide and shrinks onto the ship
static bool statics_ready;

// ---- Diagnostics ----

static bool bad(float v) {
  return !(fabsf(v) < 4000.0f);  // NaN, infinity or far off screen
}

static int count_rocks(const rock_clock *rc) {
  int n = 0;
  for (int i = 0; i < MAX_ROCKS; i++) n += rc->rocks[i].alive;
  return n;
}

static int count_bullets(const rock_clock *rc, bool at_slots) {
  int n = 0;
  for (int i = 0; i < MAX_BULLETS; i++) n += rc->bullets[i].alive && (rc->bullets[i].slot >= 0) == at_slots;
  return n;
}

static uint16_t slot_need(const slot_state &s, bool *whole);

#if ROCK_DEBUG
static void dump_state(const rock_clock *rc, const char *why) {
  const ship_t &s = rc->ship;
  int shards = 0, sparks = 0;
  for (int i = 0; i < MAX_SHARDS; i++) shards += rc->shards[i].alive;
  for (int i = 0; i < MAX_SPARKS; i++) sparks += rc->sparks[i].life > 0;
  RLOG("%s ticks=%lu phase=%s busy_ticks=%lu ship{st=%d x=%.1f y=%.1f vx=%.2f vy=%.2f ang=%.2f angv=%.3f thrust=%d cd=%d safe=%d "
       "shield=%d tslot=%d tseg=%d trock=%d mode=%d mt=%d nofire=%d noroute=%d} rocks=%d bullets(seg)=%d bullets(rock)=%d shards=%d sparks=%d",
       why, (unsigned long)rc->ticks, rc->phase ? rc->phase : "-", (unsigned long)rc->busy_ticks, (int)s.state,
       s.x, s.y, s.vx, s.vy, s.ang, s.angv, s.thrust, s.cooldown, s.safe, s.shield, s.tslot, s.tseg, s.target_rock,
       s.mode, s.mode_ticks, s.no_fire, rc->nav_noroute, count_rocks(rc), count_bullets(rc, true), count_bullets(rc, false), shards, sparks);
  for (int i = 0; i < rc->layout->count; i++) {
    const slot_state &st = rc->slots[i];
    bool whole;
    const uint16_t need = slot_need(st, &whole);
    RLOG("  slot%d lit=%04x goal=%04x need=%04x whole=%d pop=%d wait=%d", i, st.lit, st.goal, need, whole, st.pop,
         st.wait);
  }
  for (int i = 0; i < MAX_BULLETS; i++) {
    const bullet &b = rc->bullets[i];
    if (b.alive)
      RLOG("  bullet%d slot=%d seg=%d life=%d x=%.1f y=%.1f vx=%.1f vy=%.1f", i, b.slot, b.seg, b.life, b.x, b.y,
           b.vx, b.vy);
  }
}
#else
#define dump_state(rc, why) ((void)0)
#endif

// ---- Small helpers ----

static float frand(void) {
  return (float)(rand() & 0x7fff) / 32768.0f;
}

static float frange(float a, float b) {
  return a + (b - a) * frand();
}

// Repeatable random numbers, so a character's shards keep their shape.
static float lcg(uint32_t &s) {
  s = s * 1664525u + 1013904223u;
  return (float)((s >> 8) & 0xffff) / 65536.0f;
}

static float wrap_angle(float a) {
  while (a > PI_F) a -= 2 * PI_F;
  while (a < -PI_F) a += 2 * PI_F;
  return a;
}

// Squared distance from (px, py) to the segment a-b; the closest point goes in (cx, cy).
static float seg_dist2(float px, float py, float ax, float ay, float bx, float by, float *cx,
                       float *cy) {
  const float dx = bx - ax, dy = by - ay, l2 = dx * dx + dy * dy;
  float t = l2 > 0 ? ((px - ax) * dx + (py - ay) * dy) / l2 : 0;
  t = LV_CLAMP(0.0f, t, 1.0f);
  *cx = ax + dx * t;
  *cy = ay + dy * t;
  return (px - *cx) * (px - *cx) + (py - *cy) * (py - *cy);
}

static inline const rock_slot &slot_rect(const rock_clock *rc, int i) {
  return rc->layout->slots[i];
}

static inline bool occupied(const rock_clock *rc, int i) {
  return rc->slots[i].lit || rc->slots[i].goal;
}

static bool in_rect(float x, float y, const rock_slot &s, float m) {
  return x > s.x - m && x < s.x + s.w + m && y > s.y - m && y < s.y + s.h + m;
}

// Segments still to shoot off a slot. *whole: the character can't become its goal by
// losing segments, so one hit shatters all of it (and the goal then pops in).
static uint16_t slot_need(const slot_state &s, bool *whole) {
  *whole = s.lit && (s.goal == 0 || (s.goal & ~s.lit));
  return *whole ? s.lit : (uint16_t)(s.lit & ~s.goal);
}

static bool has_work(const rock_clock *rc) {
  for (int i = 0; i < rc->layout->count; i++) {
    bool whole;
    if (slot_need(rc->slots[i], &whole)) return true;
  }
  return false;
}

// ---- Invalidation ----

// Marks object-relative pixels dirty; flushed at the end of the tick.
static void mark(rock_clock *rc, float x1, float y1, float x2, float y2) {
  if (x2 < 0 || y2 < 0 || x1 >= SCREEN_W || y1 >= SCREEN_H) return;
  const int c1 = LV_MAX((int)x1, 0) / TILE, c2 = LV_MIN((int)x2, SCREEN_W - 1) / TILE;
  const int r1 = LV_MAX((int)y1, 0) / TILE, r2 = LV_MIN((int)y2, SCREEN_H - 1) / TILE;
  const uint16_t bits = (uint16_t)(((1u << (c2 + 1)) - 1) & ~((1u << c1) - 1));
  for (int r = r1; r <= r2; r++) rc->dirty[r] |= bits;
}

// Invalidates the dirty tiles as runs, merging a run with the same one in the row above.
static void flush(rock_clock *rc) {
  lv_area_t areas[MAX_AREAS];
  int n = 0;
  bool overflow = false;
  for (int r = 0; r < TILE_ROWS; r++) {
    const uint16_t bits = rc->dirty[r];
    rc->dirty[r] = 0;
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
    lv_obj_invalidate(rc->obj);
    return;
  }
  const lv_area_t &o = rc->obj->coords;
  for (int k = 0; k < n; k++) {
    lv_area_t a = {(lv_coord_t)(o.x1 + areas[k].x1), (lv_coord_t)(o.y1 + areas[k].y1),
                   (lv_coord_t)(o.x1 + areas[k].x2), (lv_coord_t)(o.y1 + areas[k].y2)};
    lv_obj_invalidate_area(rc->obj, &a);
  }
}

// Invalidates object-relative pixels right away (for changes made outside a tick).
static void inval_now(rock_clock *rc, int x1, int y1, int x2, int y2) {
  const lv_area_t &o = rc->obj->coords;
  lv_area_t a = {(lv_coord_t)(o.x1 + x1), (lv_coord_t)(o.y1 + y1), (lv_coord_t)(o.x1 + x2),
                 (lv_coord_t)(o.y1 + y2)};
  lv_obj_invalidate_area(rc->obj, &a);
}

// A slot's box, grown by the pop-in overshoot.
static void slot_bounds(const rock_clock *rc, int i, int *x1, int *y1, int *x2, int *y2) {
  const rock_slot &s = slot_rect(rc, i);
  const int mx = s.w / 6 + 4, my = s.h / 6 + 4;
  *x1 = s.x - mx;
  *y1 = s.y - my;
  *x2 = s.x + s.w + mx;
  *y2 = s.y + s.h + my;
}

static void mark_slot(rock_clock *rc, int i) {
  int x1, y1, x2, y2;
  slot_bounds(rc, i, &x1, &y1, &x2, &y2);
  mark(rc, (float)x1, (float)y1, (float)x2, (float)y2);
}

static void inval_slot_now(rock_clock *rc, int i) {
  int x1, y1, x2, y2;
  slot_bounds(rc, i, &x1, &y1, &x2, &y2);
  inval_now(rc, x1, y1, x2, y2);
}

// Everything that moves, at its current place.
static void mark_moving(rock_clock *rc) {
  for (int i = 0; i < MAX_ROCKS; i++) {
    const rock &r = rc->rocks[i];
    if (r.alive) mark(rc, r.x - r.r * 1.15f - 2, r.y - r.r * 1.15f - 2, r.x + r.r * 1.15f + 2, r.y + r.r * 1.15f + 2);
  }
  for (int i = 0; i < MAX_BULLETS; i++) {
    const bullet &b = rc->bullets[i];
    if (b.alive) mark(rc, b.x - 2, b.y - 2, b.x + 3, b.y + 3);
  }
  for (int i = 0; i < MAX_SHARDS; i++) {
    const shard &s = rc->shards[i];
    if (s.alive) mark(rc, s.x - s.r - 2, s.y - s.r - 2, s.x + s.r + 2, s.y + s.r + 2);
  }
  for (int i = 0; i < MAX_SPARKS; i++) {
    const spark &s = rc->sparks[i];
    if (s.life > 0) mark(rc, s.x - 1, s.y - 1, s.x + 2, s.y + 2);
  }
  const ship_t &s = rc->ship;
  if (s.state == SHIP_ALIVE) mark(rc, s.x - 18, s.y - 18, s.x + 18, s.y + 18);
  else if (s.state == SHIP_REFORM) mark(rc, s.sx - WARP_R - 4, s.sy - WARP_R - 4, s.sx + WARP_R + 4, s.sy + WARP_R + 4);
}

// ---- Character geometry ----

// Builds a segment along (x0, y0)-(x1, y1), pulled back `pad` px at each end, cut into
// shards with jittered, angled cuts. Each shard is convex apart from a slight outward
// bump on its long edges, with pointed tips at the segment's ends.
static void build_segment(seg_geom &g, float x0, float y0, float x1, float y1, float ht, float pad,
                          uint32_t seed) {
  float dx = x1 - x0, dy = y1 - y0, len = sqrtf(dx * dx + dy * dy);
  const float ux = dx / len, uy = dy / len, nx = -uy, ny = ux;
  x0 += ux * pad;
  y0 += uy * pad;
  len -= 2 * pad;
  if (len < 6) len = 6;
  if (ht > len / 2 - 1) ht = len / 2 - 1;
  g.ax = x0;
  g.ay = y0;
  g.bx = x0 + ux * len;
  g.by = y0 + uy * len;
  g.ht = ht;

  const int k = len > 6 * ht ? 3 : len > 3 * ht ? 2 : 1;
  float cut_t[3], cut_b[3];  // cut i (1..k-1) on the +ht and -ht edges
  for (int i = 1; i < k; i++) {
    const float s = len * i / k + (lcg(seed) - 0.5f) * len * 0.12f;
    const float a = (lcg(seed) - 0.5f) * ht * 1.4f;
    cut_t[i] = LV_CLAMP(ht + 1, s + a, len - ht - 1);
    cut_b[i] = LV_CLAMP(ht + 1, s - a, len - ht - 1);
  }
  g.shards = (int8_t)k;
  for (int j = 0; j < k; j++) {
    float ls[SHARD_PTS], lv[SHARD_PTS];
    int n = 0;
    const float lt = j == 0 ? ht : cut_t[j] + SHARD_GAP, lb = j == 0 ? ht : cut_b[j] + SHARD_GAP;
    const float rt = j == k - 1 ? len - ht : cut_t[j + 1] - SHARD_GAP;
    const float rb = j == k - 1 ? len - ht : cut_b[j + 1] - SHARD_GAP;
    if (j == 0) {
      ls[n] = ht, lv[n++] = -ht;
      ls[n] = 0, lv[n++] = (lcg(seed) - 0.5f) * ht * 0.5f;
      ls[n] = ht, lv[n++] = ht;
    } else {
      ls[n] = lb, lv[n++] = -ht;
      ls[n] = lt, lv[n++] = ht;
    }
    ls[n] = (lt + rt) / 2 + (lcg(seed) - 0.5f) * (rt - lt) * 0.4f, lv[n++] = ht + lcg(seed) * 1.5f;
    if (j == k - 1) {
      ls[n] = len - ht, lv[n++] = ht;
      ls[n] = len, lv[n++] = (lcg(seed) - 0.5f) * ht * 0.5f;
      ls[n] = len - ht, lv[n++] = -ht;
    } else {
      ls[n] = rt, lv[n++] = ht;
      ls[n] = rb, lv[n++] = -ht;
    }
    ls[n] = (lb + rb) / 2 + (lcg(seed) - 0.5f) * (rb - lb) * 0.4f, lv[n++] = -ht - lcg(seed) * 1.5f;
    g.n[j] = (int8_t)n;
    for (int i = 0; i < n; i++) {
      g.pts[j][i][0] = (int16_t)lroundf(x0 + ux * ls[i] + nx * lv[i]);
      g.pts[j][i][1] = (int16_t)lroundf(y0 + uy * ls[i] + ny * lv[i]);
    }
  }
  int bx1 = 9999, by1 = 9999, bx2 = -9999, by2 = -9999;
  for (int j = 0; j < k; j++) {
    for (int i = 0; i < g.n[j]; i++) {
      bx1 = LV_MIN(bx1, g.pts[j][i][0]);
      by1 = LV_MIN(by1, g.pts[j][i][1]);
      bx2 = LV_MAX(bx2, g.pts[j][i][0]);
      by2 = LV_MAX(by2, g.pts[j][i][1]);
    }
  }
  g.x1 = (int16_t)(bx1 - 1);
  g.y1 = (int16_t)(by1 - 1);
  g.x2 = (int16_t)(bx2 + 1);
  g.y2 = (int16_t)(by2 + 1);
}

static void build_slot(rock_clock *rc, int i) {
  const rock_slot &s = slot_rect(rc, i);
  slot_state &st = rc->slots[i];
  const seg_bar *bars = s.letters ? seg14_bars : seg7_bars;
  st.nseg = s.letters ? SEG14_COUNT : SEG7_COUNT;
  const float ht = s.w * (s.letters ? HT_LETTER : HT_DIGIT);
  const float bw = s.w - 2 * ht, bh = s.h - 2 * ht;
  for (int k = 0; k < st.nseg; k++) {
    const seg_bar &b = bars[k];
    build_segment(st.seg[k], s.x + ht + b.x0 * bw, s.y + ht + b.y0 * bh, s.x + ht + b.x1 * bw,
                  s.y + ht + b.y1 * bh, b.diag ? ht * 0.85f : ht, ht * b.pad,
                  0x9e3779b9u * (uint32_t)(i * 16 + k + 1));
  }
}

// The colon: two small rocks between slots 1 and 2, at a third and two thirds down.
static void build_colon(rock_clock *rc) {
  if (!rc->layout->colon) return;
  const rock_slot &a = slot_rect(rc, 1), &b = slot_rect(rc, 2);
  uint32_t seed = 0x5bd1e995u;
  for (int k = 0; k < 2; k++) {
    rc->colon_x[k] = (a.x + a.w + b.x) / 2.0f;
    rc->colon_y[k] = a.y + a.h * (k ? 0.68f : 0.32f);
    for (int i = 0; i < 6; i++) {
      const float ang = i * PI_F / 3 + (lcg(seed) - 0.5f) * 0.5f;
      const float r = COLON_R * (0.8f + lcg(seed) * 0.35f);
      rc->colon_px[k][i] = rc->colon_x[k] + cosf(ang) * r;
      rc->colon_py[k][i] = rc->colon_y[k] + sinf(ang) * r;
    }
  }
}

// ---- Debris ----

static void add_sparks(rock_clock *rc, float x, float y, int count, float speed, uint32_t color = ROCKS_SPARK) {
  for (int i = 0; i < MAX_SPARKS && count > 0; i++) {
    spark &s = rc->sparks[i];
    if (s.life > 0) continue;
    const float a = frange(0, 2 * PI_F), v = frange(0.3f, 1.0f) * speed;
    s.x = x;
    s.y = y;
    s.vx = cosf(a) * v;
    s.vy = sinf(a) * v;
    s.life = (int16_t)(SPARK_LIFE - rand() % 5);
    s.color = color;
    count--;
  }
}

// Breaks lit segments `mask` of slot `pos` into flying shards, pushed away from (ix, iy).
static void shatter(rock_clock *rc, int pos, uint16_t mask, float ix, float iy) {
  slot_state &st = rc->slots[pos];
  mask &= st.lit;
  for (int k = 0; k < st.nseg; k++) {
    if (!(mask & (1 << k))) continue;
    const seg_geom &g = st.seg[k];
    mark(rc, g.x1, g.y1, g.x2, g.y2);
    for (int j = 0; j < g.shards; j++) {
      int slot = 0;
      while (slot < MAX_SHARDS && rc->shards[slot].alive) slot++;
      if (slot == MAX_SHARDS) break;
      shard &s = rc->shards[slot];
      float cx = 0, cy = 0;
      for (int i = 0; i < g.n[j]; i++) {
        cx += g.pts[j][i][0];
        cy += g.pts[j][i][1];
      }
      cx /= g.n[j];
      cy /= g.n[j];
      s.alive = true;
      s.n = (uint8_t)g.n[j];
      s.x = cx;
      s.y = cy;
      s.r = 0;
      for (int i = 0; i < s.n; i++) {
        s.px[i] = g.pts[j][i][0] - cx;
        s.py[i] = g.pts[j][i][1] - cy;
        s.r = LV_MAX(s.r, sqrtf(s.px[i] * s.px[i] + s.py[i] * s.py[i]));
      }
      float dx = cx - ix, dy = cy - iy, d = sqrtf(dx * dx + dy * dy);
      if (d < 0.01f) {
        const float a = frange(0, 2 * PI_F);
        dx = cosf(a);
        dy = sinf(a);
        d = 1;
      }
      const float v = frange(1.2f, 2.8f);
      s.vx = dx / d * v + frange(-0.5f, 0.5f);
      s.vy = dy / d * v + frange(-0.5f, 0.5f);
      s.ang = 0;
      s.spin = frange(-0.25f, 0.25f);
      s.life = SHARD_LIFE;
    }
  }
  st.lit &= (uint16_t)~mask;
  add_sparks(rc, ix, iy, 6, 2.5f);
  RLOG("shatter slot%d mask=%04x lit now=%04x goal=%04x", pos, mask, st.lit, st.goal);
}

// ---- Rocks ----

static int make_rock(rock_clock *rc, int size, float x, float y, float vx, float vy) {
  if (size < 0 || size > 2) return -1;
  int i = 0;
  while (i < MAX_ROCKS && rc->rocks[i].alive) i++;
  if (i == MAX_ROCKS) return -1;
  rock &r = rc->rocks[i];
  r.alive = true;
  r.id = ++rc->next_rock_id;
  r.size = (uint8_t)size;
  r.n = (uint8_t)rock_points[size];
  r.r = rock_radius[size];
  r.x = x;
  r.y = y;
  r.vx = vx;
  r.vy = vy;
  r.ang = frange(0, 2 * PI_F);
  r.spin = frange(-0.04f, 0.04f);
  for (int k = 0; k < r.n; k++) r.rad[k] = r.r * frange(0.72f, 1.12f);
  return i;
}

// A large rock drifting in from just off a random edge, towards the middle.
static void spawn_edge_rock(rock_clock *rc) {
  const float r = rock_radius[0] * 1.2f;
  float x, y;
  switch (rand() % 4) {
    case 0: x = -r, y = frange(0, SCREEN_H); break;
    case 1: x = SCREEN_W + r, y = frange(0, SCREEN_H); break;
    case 2: x = frange(0, SCREEN_W), y = -r; break;
    default: x = frange(0, SCREEN_W), y = SCREEN_H + r; break;
  }
  const float tx = frange(SCREEN_W * 0.2f, SCREEN_W * 0.8f), ty = frange(SCREEN_H * 0.2f, SCREEN_H * 0.8f);
  const float dx = tx - x, dy = ty - y, d = sqrtf(dx * dx + dy * dy), v = frange(0.5f, 1.1f);
  make_rock(rc, 0, x, y, dx / d * v, dy / d * v);
}

// Shot: large and medium rocks split in two, small ones are gone.
static void split_rock(rock_clock *rc, int i) {
  // A copy: make_rock reuses this slot for the first piece, which would overwrite it.
  const rock r = rc->rocks[i];
  rc->rocks[i].alive = false;
  add_sparks(rc, r.x, r.y, 4 + 2 * (2 - r.size), 2.0f);
  if (r.size >= 2) return;
  const float speed = LV_MAX(sqrtf(r.vx * r.vx + r.vy * r.vy), 0.6f);
  const float base = atan2f(r.vy, r.vx);
  for (int k = 0; k < 2; k++) {
    const float a = base + (k ? 1 : -1) * frange(0.4f, 0.9f), v = speed * frange(1.1f, 1.5f);
    const float ox = -sinf(base) * r.r * 0.3f * (k ? 1 : -1), oy = cosf(base) * r.r * 0.3f * (k ? 1 : -1);
    make_rock(rc, r.size + 1, r.x + ox, r.y + oy, cosf(a) * v, sinf(a) * v);
  }
}

// Pushes a circle out of the capsule a-b (half thickness ht), reflecting the velocity
// into it with `bounce` of its speed. True if they touched.
static bool bounce_off(float &x, float &y, float &vx, float &vy, float r, float ax, float ay, float bx,
                       float by, float ht, float bounce) {
  float cx, cy;
  const float lim = r + ht, d2 = seg_dist2(x, y, ax, ay, bx, by, &cx, &cy);
  if (d2 >= lim * lim) return false;
  const float d = sqrtf(d2);
  float nx = 0, ny = -1;
  if (d > 0.01f) {
    nx = (x - cx) / d;
    ny = (y - cy) / d;
  }
  x = cx + nx * lim;
  y = cy + ny * lim;
  const float vn = vx * nx + vy * ny;
  if (vn < 0) {
    vx -= (1 + bounce) * vn * nx;
    vy -= (1 + bounce) * vn * ny;
  }
  return true;
}

static void bounce_rock(rock_clock *rc, rock &r) {
  const float rr = r.r * 0.9f;
  for (int i = 0; i < rc->layout->count; i++) {
    const slot_state &st = rc->slots[i];
    if (!st.lit || !in_rect(r.x, r.y, slot_rect(rc, i), rr + 2)) continue;
    for (int k = 0; k < st.nseg; k++) {
      if (!(st.lit & (1 << k))) continue;
      const seg_geom &g = st.seg[k];
      bounce_off(r.x, r.y, r.vx, r.vy, rr, g.ax, g.ay, g.bx, g.by, g.ht, ROCK_BOUNCE);
    }
  }
  if (rc->layout->colon && rc->colon_on) {
    for (int k = 0; k < 2; k++)
      bounce_off(r.x, r.y, r.vx, r.vy, rr, rc->colon_x[k], rc->colon_y[k], rc->colon_x[k], rc->colon_y[k],
                 COLON_R, ROCK_BOUNCE);
  }
}

static void update_rocks(rock_clock *rc) {
  int weight = 0;
  for (int i = 0; i < MAX_ROCKS; i++) {
    rock &r = rc->rocks[i];
    if (!r.alive) continue;
    r.x += r.vx;
    r.y += r.vy;
    r.ang += r.spin;
    const float m = r.r * 1.2f + 2;
    if (r.x < -m) r.x = SCREEN_W + m;
    else if (r.x > SCREEN_W + m) r.x = -m;
    if (r.y < -m) r.y = SCREEN_H + m;
    else if (r.y > SCREEN_H + m) r.y = -m;
    bounce_rock(rc, r);
    const float v = sqrtf(r.vx * r.vx + r.vy * r.vy);
    if (v < ROCK_MIN_SPEED) {
      if (v < 0.01f) {
        const float a = frange(0, 2 * PI_F);
        r.vx = cosf(a) * ROCK_MIN_SPEED;
        r.vy = sinf(a) * ROCK_MIN_SPEED;
      } else {
        r.vx *= ROCK_MIN_SPEED / v;
        r.vy *= ROCK_MIN_SPEED / v;
      }
    }
    weight += rock_weight[r.size];
  }
  if (weight < ROCK_WEIGHT && --rc->spawn_wait <= 0) {
    spawn_edge_rock(rc);
    rc->spawn_wait = ROCK_SPAWN_GAP;
  }
}

// ---- Ship ----

// Pushes (x, y) out of every lit segment (grown by `m`). True if it moved.
static bool push_from_lit(const rock_clock *rc, float &x, float &y, float m) {
  bool moved = false;
  for (int i = 0; i < rc->layout->count; i++) {
    const slot_state &st = rc->slots[i];
    if (!st.lit || !in_rect(x, y, slot_rect(rc, i), m + 20)) continue;
    for (int k = 0; k < st.nseg; k++) {
      if (!(st.lit & (1 << k))) continue;
      const seg_geom &g = st.seg[k];
      float cx, cy;
      const float lim = m + g.ht, d2 = seg_dist2(x, y, g.ax, g.ay, g.bx, g.by, &cx, &cy);
      if (d2 >= lim * lim) continue;
      const float d = sqrtf(d2);
      const float nx = d > 0.01f ? (x - cx) / d : 0, ny = d > 0.01f ? (y - cy) / d : -1;
      x = cx + nx * lim;
      y = cy + ny * lim;
      moved = true;
    }
  }
  return moved;
}

static void nav_snap(const rock_clock *rc, float &x, float &y);

// Moves (x, y) out of the lit segments (grown by `m`) and onto a cell the ship can plan a
// route to; the empty parts of a character stay open where they are wide enough.
static void goal_clear(const rock_clock *rc, float &x, float &y, float m) {
  x = LV_CLAMP(20.0f, x, SCREEN_W - 20.0f);
  y = LV_CLAMP(20.0f, y, SCREEN_H - 20.0f);
  for (int pass = 0; pass < 4 && push_from_lit(rc, x, y, m); pass++) {
    x = LV_CLAMP(20.0f, x, SCREEN_W - 20.0f);
    y = LV_CLAMP(20.0f, y, SCREEN_H - 20.0f);
  }
  nav_snap(rc, x, y);
}

// ---- Ship navigation ----
// The characters are rasterised into a coarse grid, grown so that a ship at the centre of a
// free cell clears every lit segment. The ship flies straight when it can see its goal and
// otherwise follows a breadth-first route through the free cells.

static void nav_mark(uint8_t *grid, float ax, float ay, float bx, float by, float lim) {
  const int cx0 = LV_MAX(0, (int)((LV_MIN(ax, bx) - lim) / NAV_CELL));
  const int cx1 = LV_MIN(NAV_W - 1, (int)((LV_MAX(ax, bx) + lim) / NAV_CELL));
  const int cy0 = LV_MAX(0, (int)((LV_MIN(ay, by) - lim) / NAV_CELL));
  const int cy1 = LV_MIN(NAV_H - 1, (int)((LV_MAX(ay, by) + lim) / NAV_CELL));
  for (int cy = cy0; cy <= cy1; cy++) {
    for (int cx = cx0; cx <= cx1; cx++) {
      float qx, qy;
      if (seg_dist2((cx + 0.5f) * NAV_CELL, (cy + 0.5f) * NAV_CELL, ax, ay, bx, by, &qx, &qy) < lim * lim)
        grid[cy * NAV_W + cx] = 1;
    }
  }
}

// Rebuilds the grid if any character changed since it was last built.
static void nav_sync(rock_clock *rc) {
  bool same = rc->nav_built;
  for (int i = 0; i < rc->layout->count; i++) same = same && rc->nav_lit[i] == rc->slots[i].lit;
  if (same) return;
  memset(rc->nav_block, 0, sizeof(rc->nav_block));
  memset(rc->nav_tight, 0, sizeof(rc->nav_tight));
  for (int i = 0; i < rc->layout->count; i++) {
    const slot_state &st = rc->slots[i];
    rc->nav_lit[i] = st.lit;
    for (int k = 0; k < st.nseg; k++) {
      if (!(st.lit & (1 << k))) continue;
      const seg_geom &g = st.seg[k];
      // A cell is blocked if any part of it could be closer than the ship's radius.
      nav_mark(rc->nav_block, g.ax, g.ay, g.bx, g.by, SHIP_R + NAV_MARGIN + g.ht + NAV_CELL * 0.71f);
      nav_mark(rc->nav_tight, g.ax, g.ay, g.bx, g.by, g.ht + 2 + NAV_CELL * 0.5f);
    }
  }
  if (rc->layout->colon) {
    for (int k = 0; k < 2; k++) {
      const float x = rc->colon_x[k], y = rc->colon_y[k];
      nav_mark(rc->nav_block, x, y, x, y, SHIP_R + NAV_MARGIN + COLON_R + NAV_CELL * 0.71f);
      nav_mark(rc->nav_tight, x, y, x, y, COLON_R + 2 + NAV_CELL * 0.5f);
    }
  }
  // Space the characters enclose (the inside of a 0) can't be reached from outside: flood the
  // screen from its edge and block whatever is left, so the ship never flies into it.
  static int16_t queue[NAV_W * NAV_H];
  int head = 0, tail = 0;
  for (int i = 0; i < NAV_W * NAV_H; i++) {
    const int x = i % NAV_W, y = i / NAV_W;
    if (!rc->nav_tight[i] && (x == 0 || y == 0 || x == NAV_W - 1 || y == NAV_H - 1)) {
      rc->nav_tight[i] = 2;
      queue[tail++] = (int16_t)i;
    }
  }
  while (head < tail) {
    const int c = queue[head++], cx = c % NAV_W, cy = c / NAV_W;
    const int nb[4] = {cx > 0 ? c - 1 : -1, cx < NAV_W - 1 ? c + 1 : -1, cy > 0 ? c - NAV_W : -1,
                       cy < NAV_H - 1 ? c + NAV_W : -1};
    for (int n : nb) {
      if (n < 0 || rc->nav_tight[n]) continue;
      rc->nav_tight[n] = 2;
      queue[tail++] = (int16_t)n;
    }
  }
  // Now 2 = outside, 0 = enclosed.
  for (int i = 0; i < NAV_W * NAV_H; i++) {
    if (rc->nav_tight[i] == 0) rc->nav_block[i] = 1;
  }
  // A few free cells in the open part of a character (under the middle bar of a 5) can be cut
  // off from the rest; a route that ends up there goes nowhere, so block them too and let the
  // ship squeeze out instead. Cells being visited are marked 2.
  for (int i = 0; i < NAV_W * NAV_H; i++) {
    if (rc->nav_block[i]) continue;
    head = tail = 0;
    rc->nav_block[i] = 2;
    queue[tail++] = (int16_t)i;
    while (head < tail) {
      const int c = queue[head++], cx = c % NAV_W, cy = c / NAV_W;
      const int nb[4] = {cx > 0 ? c - 1 : -1, cx < NAV_W - 1 ? c + 1 : -1, cy > 0 ? c - NAV_W : -1,
                         cy < NAV_H - 1 ? c + NAV_W : -1};
      for (int n : nb) {
        if (n < 0 || rc->nav_block[n]) continue;
        rc->nav_block[n] = 2;
        queue[tail++] = (int16_t)n;
      }
    }
    if (tail < NAV_ISLAND_MIN)
      for (int k = 0; k < tail; k++) rc->nav_block[queue[k]] = 1;
  }
  for (int i = 0; i < NAV_W * NAV_H; i++) {
    if (rc->nav_block[i] == 2) rc->nav_block[i] = 0;
  }
  rc->nav_built = true;
  rc->nav_n = 0;  // routes through the old shapes are void
}

// True if the ship is shut inside the closed part of a character (a segment sealed it in).
static bool nav_enclosed(const rock_clock *rc, float x, float y) {
  const int cx = LV_CLAMP(0, (int)(x / NAV_CELL), NAV_W - 1), cy = LV_CLAMP(0, (int)(y / NAV_CELL), NAV_H - 1);
  return rc->nav_tight[cy * NAV_W + cx] == 0;
}

// With `squeeze`, cells that only just clear the segments (but aren't shut in) count as free too.
static bool nav_free(const rock_clock *rc, float x, float y, bool squeeze = false) {
  const int cx = (int)(x / NAV_CELL), cy = (int)(y / NAV_CELL);
  if (x < 0 || y < 0 || cx >= NAV_W || cy >= NAV_H) return false;
  const int c = cy * NAV_W + cx;
  return !rc->nav_block[c] || (squeeze && rc->nav_tight[c] == 2);
}

// True if the straight line between the two points stays in free cells.
static bool nav_los(const rock_clock *rc, float x0, float y0, float x1, float y1, bool squeeze = false) {
  const float dx = x1 - x0, dy = y1 - y0, d = sqrtf(dx * dx + dy * dy);
  const int n = (int)(d / (NAV_CELL * 0.5f)) + 1;
  for (int i = 1; i <= n; i++) {
    const float t = (float)i / n;
    if (!nav_free(rc, x0 + dx * t, y0 + dy * t, squeeze)) return false;
  }
  return true;
}

// Moves (x, y) to the centre of the nearest free cell, if it isn't in one already.
static void nav_snap(const rock_clock *rc, float &x, float &y) {
  if (!rc->nav_built || nav_free(rc, x, y)) return;
  const int gcx = LV_CLAMP(0, (int)(x / NAV_CELL), NAV_W - 1), gcy = LV_CLAMP(0, (int)(y / NAV_CELL), NAV_H - 1);
  for (int r = 1; r <= 12; r++) {
    int best = -1;
    float best_d = 1e9f;
    for (int cy = LV_MAX(0, gcy - r); cy <= LV_MIN(NAV_H - 1, gcy + r); cy++) {
      for (int cx = LV_MAX(0, gcx - r); cx <= LV_MIN(NAV_W - 1, gcx + r); cx++) {
        if (rc->nav_block[cy * NAV_W + cx]) continue;
        const float qx = (cx + 0.5f) * NAV_CELL - x, qy = (cy + 0.5f) * NAV_CELL - y, d = qx * qx + qy * qy;
        if (d < best_d) best_d = d, best = cy * NAV_W + cx;
      }
    }
    if (best >= 0) {
      x = (best % NAV_W + 0.5f) * NAV_CELL;
      y = (best / NAV_W + 0.5f) * NAV_CELL;
      return;
    }
  }
}

// Plans a route from the ship to (gx, gy) into rc->nav_wp. If the goal can't be reached it
// heads for the reachable cell nearest to it. A ship squeezed into a gap too narrow for the
// grid (under the middle bar of a 5, say) first finds its way out along cells that only just
// clear the segments.
static void nav_plan(rock_clock *rc, float gx, float gy) {
  static int16_t parent[NAV_W * NAV_H];
  static int16_t queue[NAV_W * NAV_H];
  const ship_t &s = rc->ship;
  rc->nav_n = 0;
  rc->nav_i = 0;
  rc->nav_age = 0;
  rc->nav_gx = gx;
  rc->nav_gy = gy;

  // Start from the ship's cell. If that's blocked, the way out is a search through the open
  // cells (the ship may be touching a segment, so its neighbours seed it too) to the nearest
  // free one, which can't cut through a segment the way picking the nearest free cell can.
  const int scx = LV_CLAMP(0, (int)(s.x / NAV_CELL), NAV_W - 1), scy = LV_CLAMP(0, (int)(s.y / NAV_CELL), NAV_H - 1);
  int start = scy * NAV_W + scx;
  int16_t esc[NAV_ESC_MAX];  // the way out, from the free cell back to the ship
  int ne = 0;
  if (rc->nav_block[start]) {
    int head = 0, tail = 0;
    memset(parent, -1, sizeof(parent));
    for (int dy = -1; dy <= 1; dy++) {
      for (int dx = -1; dx <= 1; dx++) {
        const int nx = scx + dx, ny = scy + dy, n = ny * NAV_W + nx;
        if (nx < 0 || ny < 0 || nx >= NAV_W || ny >= NAV_H || rc->nav_tight[n] != 2 || parent[n] >= 0) continue;
        parent[n] = (int16_t)n;
        queue[tail++] = (int16_t)n;
      }
    }
    start = -1;
    while (head < tail && start < 0) {
      const int c = queue[head++], cx = c % NAV_W, cy = c / NAV_W;
      if (!rc->nav_block[c]) {
        start = c;
        break;
      }
      for (int dy = -1; dy <= 1; dy++) {
        for (int dx = -1; dx <= 1; dx++) {
          const int nx = cx + dx, ny = cy + dy;
          if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= NAV_W || ny >= NAV_H) continue;
          const int n = ny * NAV_W + nx;
          if (parent[n] >= 0 || rc->nav_tight[n] != 2) continue;
          if (dx && dy && (rc->nav_tight[cy * NAV_W + nx] != 2 || rc->nav_tight[ny * NAV_W + cx] != 2)) continue;
          parent[n] = (int16_t)c;
          queue[tail++] = (int16_t)n;
        }
      }
    }
    if (start < 0) return;
    for (int c = start;; c = parent[c]) {
      if (ne == NAV_ESC_MAX) return;  // too far out to bother; it will be blown out of there
      esc[ne++] = (int16_t)c;
      if (parent[c] == c) break;
    }
  }

  const int gcx = LV_CLAMP(0, (int)(gx / NAV_CELL), NAV_W - 1), gcy = LV_CLAMP(0, (int)(gy / NAV_CELL), NAV_H - 1);
  memset(parent, -1, sizeof(parent));
  int head = 0, tail = 0, best = start;
  float best_d = 1e9f;
  queue[tail++] = (int16_t)start;
  parent[start] = (int16_t)start;
  while (head < tail) {
    const int c = queue[head++], cx = c % NAV_W, cy = c / NAV_W;
    const float d = (float)((cx - gcx) * (cx - gcx) + (cy - gcy) * (cy - gcy));
    if (d < best_d) best_d = d, best = c;
    if (d == 0) break;
    for (int dy = -1; dy <= 1; dy++) {
      for (int dx = -1; dx <= 1; dx++) {
        const int nx = cx + dx, ny = cy + dy;
        if ((!dx && !dy) || nx < 0 || ny < 0 || nx >= NAV_W || ny >= NAV_H) continue;
        const int n = ny * NAV_W + nx;
        if (parent[n] >= 0 || rc->nav_block[n]) continue;
        // No cutting corners past a blocked cell.
        if (dx && dy && (rc->nav_block[cy * NAV_W + nx] || rc->nav_block[ny * NAV_W + cx])) continue;
        parent[n] = (int16_t)c;
        queue[tail++] = (int16_t)n;
      }
    }
  }

  // Walk back from the best cell, then thin the route to the corners that matter.
  static int16_t cells[NAV_W * NAV_H];
  int nc = 0;
  for (int c = best;; c = parent[c]) {
    cells[nc++] = (int16_t)c;
    if (c == start) break;
  }
  for (int k = 1; k < ne; k++) cells[nc++] = esc[k];  // then on back through the way out
  const bool squeeze = ne > 0;
  float px = s.x, py = s.y;
  int i = nc - 1;  // cells[] runs goal to start
  while (i > 0 && rc->nav_n < NAV_MAX_WP) {
    // Farthest cell along the route that is still in sight.
    int j = i - 1;
    for (int k = 0; k < i; k++) {
      const float qx = (cells[k] % NAV_W + 0.5f) * NAV_CELL, qy = (cells[k] / NAV_W + 0.5f) * NAV_CELL;
      if (nav_los(rc, px, py, qx, qy, squeeze)) {
        j = k;
        break;
      }
    }
    px = (cells[j] % NAV_W + 0.5f) * NAV_CELL;
    py = (cells[j] / NAV_W + 0.5f) * NAV_CELL;
    rc->nav_wp[rc->nav_n][0] = px;
    rc->nav_wp[rc->nav_n][1] = py;
    rc->nav_n++;
    i = j;
  }
  // Finish on the real goal when its own cell was reached.
  if (best == gcy * NAV_W + gcx && rc->nav_n > 0 && nav_free(rc, gx, gy)) {
    rc->nav_wp[rc->nav_n - 1][0] = gx;
    rc->nav_wp[rc->nav_n - 1][1] = gy;
  }
}

// Where the ship should head right now to get to (gx, gy); `left` gets the distance still to go.
static void nav_target(rock_clock *rc, float gx, float gy, float *tx, float *ty, float *left) {
  const ship_t &s = rc->ship;
  *tx = gx;
  *ty = gy;
  *left = sqrtf((gx - s.x) * (gx - s.x) + (gy - s.y) * (gy - s.y));
  if (nav_los(rc, s.x, s.y, gx, gy)) {
    rc->nav_n = 0;
    return;
  }
  const float gd = (gx - rc->nav_gx) * (gx - rc->nav_gx) + (gy - rc->nav_gy) * (gy - rc->nav_gy);
  if (rc->nav_n == 0 || gd > NAV_REPLAN_MOVE * NAV_REPLAN_MOVE || ++rc->nav_age >= NAV_REPLAN_TICKS)
    nav_plan(rc, gx, gy);
  if (rc->nav_n == 0) {
    rc->nav_noroute = true;  // can't get any closer than it is
    return;
  }
  // Move on to the next point once this one is reached, or the one after it is in sight.
  while (rc->nav_i < rc->nav_n - 1) {
    const float dx = rc->nav_wp[rc->nav_i][0] - s.x, dy = rc->nav_wp[rc->nav_i][1] - s.y;
    if (dx * dx + dy * dy > 144 && !nav_los(rc, s.x, s.y, rc->nav_wp[rc->nav_i + 1][0], rc->nav_wp[rc->nav_i + 1][1]))
      break;
    rc->nav_i++;
  }
  *tx = rc->nav_wp[rc->nav_i][0];
  *ty = rc->nav_wp[rc->nav_i][1];
  float l = 0, px = s.x, py = s.y;
  for (int i = rc->nav_i; i < rc->nav_n; i++) {
    l += sqrtf((rc->nav_wp[i][0] - px) * (rc->nav_wp[i][0] - px) + (rc->nav_wp[i][1] - py) * (rc->nav_wp[i][1] - py));
    px = rc->nav_wp[i][0];
    py = rc->nav_wp[i][1];
  }
  *left = l;
}

// A spot away from the characters and as far from the rocks as can be found.
static void pick_spawn(rock_clock *rc, float *x, float *y) {
  float best = -1;
  *x = SCREEN_W / 2.0f;
  *y = SCREEN_H - 24.0f;
  for (int k = 0; k < 16; k++) {
    const float px = frange(30, SCREEN_W - 30), py = frange(30, SCREEN_H - 30);
    float qx = px, qy = py;
    if (push_from_lit(rc, qx, qy, 20)) continue;
    float score = 1e9f;
    for (int i = 0; i < MAX_ROCKS; i++) {
      const rock &r = rc->rocks[i];
      if (!r.alive) continue;
      const float d = sqrtf((r.x - px) * (r.x - px) + (r.y - py) * (r.y - py)) - r.r;
      score = LV_MIN(score, d);
    }
    if (score > best) {
      best = score;
      *x = px;
      *y = py;
    }
  }
}

// The ship bursts into sparks in its own colours.
static void explode_ship(rock_clock *rc) {
  ship_t &s = rc->ship;
  add_sparks(rc, s.x, s.y, 14, 3.5f, ROCKS_SHIP_EDGE);
  add_sparks(rc, s.x, s.y, 10, 2.5f, ROCKS_FLAME);
  RLOG("ship exploded at %.0f,%.0f", s.x, s.y);
  s.state = SHIP_DEAD;
  s.timer = DEAD_TICKS;
  s.thrust = false;
  s.shield = 0;
}

// Dead for a while, then warps in somewhere safe: a ring shrinks onto the spot while
// the ship fades in (drawn by draw_ship).
static void update_dead_ship(rock_clock *rc) {
  ship_t &s = rc->ship;
  if (s.state == SHIP_DEAD) {
    if (has_work(rc) && s.timer > 6) s.timer = 6;  // a character is waiting: hurry back
    if (--s.timer > 0) return;
    pick_spawn(rc, &s.sx, &s.sy);
    s.sang = frange(-PI_F, PI_F);
    s.state = SHIP_REFORM;
    s.timer = REFORM_TICKS;
    return;
  }
  s.timer--;
  if (s.timer > 0) return;
  s.state = SHIP_ALIVE;
  s.x = s.sx;
  s.y = s.sy;
  s.vx = s.vy = 0;
  s.ang = s.sang;
  s.angv = s.avx = s.avy = 0;
  s.safe = SAFE_TICKS;
  s.target_rock = -1;
  s.tslot = -1;
  s.mode = MODE_CRUISE;
  s.no_fire = 0;
  RLOG("ship reformed at %.0f,%.0f", s.x, s.y);
  add_sparks(rc, s.x, s.y, 6, 1.5f);
}

static bool blast_in_flight(const rock_clock *rc) {
  for (int i = 0; i < MAX_BULLETS; i++)
    if (rc->bullets[i].alive && rc->bullets[i].slot >= 0) return true;
  return false;
}

static int idle_bullets(const rock_clock *rc) {
  int n = 0;
  for (int i = 0; i < MAX_BULLETS; i++) n += rc->bullets[i].alive && rc->bullets[i].slot < 0;
  return n;
}

static void fire(rock_clock *rc, int slot, int seg) {
  int i = 0;
  while (i < MAX_BULLETS && rc->bullets[i].alive) i++;
  if (i == MAX_BULLETS) return;
  ship_t &s = rc->ship;
  bullet &b = rc->bullets[i];
  const float c = cosf(s.ang), sn = sinf(s.ang);
  b.alive = true;
  b.slot = (int8_t)slot;
  b.seg = (int8_t)seg;
  b.life = BULLET_LIFE;
  b.x = s.x + c * SHIP_NOSE;
  b.y = s.y + sn * SHIP_NOSE;
  b.vx = c * BULLET_SPEED;
  b.vy = sn * BULLET_SPEED;
  s.cooldown = FIRE_COOLDOWN;
  if (slot < 0) s.no_fire = 0;
  if (slot >= 0) RLOG("fire at slot%d seg%d from %.0f,%.0f ang=%.2f", slot, seg, s.x, s.y, s.ang);
}

static bool on_screen(float x, float y) {
  return x > 0 && x < SCREEN_W && y > 0 && y < SCREEN_H;
}

// Where to aim to hit rock `r`: where it will be when a bullet gets there, kept on screen
// (bullets stop at the edge) so it still shoots at one sliding off the side.
static void lead_point(const ship_t &s, const rock &r, float *ax, float *ay) {
  *ax = r.x;
  *ay = r.y;
  for (int k = 0; k < 2; k++) {
    const float t = sqrtf((*ax - s.x) * (*ax - s.x) + (*ay - s.y) * (*ay - s.y)) / BULLET_SPEED;
    *ax = LV_CLAMP(4.0f, r.x + r.vx * t, SCREEN_W - 4.0f);
    *ay = LV_CLAMP(4.0f, r.y + r.vy * t, SCREEN_H - 4.0f);
  }
}

// Roughly how many ticks until the ship could be shooting at rock i: turning to face it
// plus flying into range. One about to reach a character gets a head start. Shots at
// rocks fly over the characters, so being behind one costs nothing.
static float rock_score(const rock_clock *rc, int i) {
  const ship_t &s = rc->ship;
  const rock &r = rc->rocks[i];
  const float dx = r.x - s.x, dy = r.y - s.y, d = sqrtf(dx * dx + dy * dy);
  float score = 40 + fabsf(wrap_angle(atan2f(dy, dx) - s.ang)) / SHIP_TURN +
                LV_MAX(0.0f, d - ATTACK_ENTER) / SHIP_MAX_SPEED;
  for (int t = 0; t <= THREAT_TICKS; t += 5) {
    const float px = r.x + r.vx * t, py = r.y + r.vy * t;
    bool hit = false;
    for (int k = 0; k < rc->layout->count && !hit; k++)
      hit = rc->slots[k].lit && in_rect(px, py, slot_rect(rc, k), r.r + 4);
    if (hit) {
      score -= (THREAT_TICKS - t) * 0.4f;
      break;
    }
  }
  if (!on_screen(r.x, r.y)) score += 500;  // not in reach yet
  return score;
}

// The rock to hunt (-1 = none), passing over the one with id `skip` unless it's the only one.
static int pick_rock(const rock_clock *rc, uint16_t skip, float *score) {
  int best = -1;
  float best_score = 1e9f;
  for (int i = 0; i < MAX_ROCKS; i++) {
    if (!rc->rocks[i].alive) continue;
    const float sc = rock_score(rc, i) + (skip && rc->rocks[i].id == skip ? 300 : 0);
    if (sc < best_score) {
      best_score = sc;
      best = i;
    }
  }
  if (score) *score = best_score;
  return best;
}

static void set_target(rock_clock *rc, int i) {
  ship_t &s = rc->ship;
  s.target_rock = i;
  s.retarget = 0;
  s.prog_best = 1e9f;
  s.prog_ticks = 0;
  if (i < 0) return;
  const rock &r = rc->rocks[i];
  s.target_id = r.id;
  s.appr = atan2f(s.y - r.y, s.x - r.x);  // come at it from the side the ship is on
}

// The nearest segment still to shoot off the character it's working on, or once that's
// done, the nearest in any character.
static bool pick_segment(rock_clock *rc) {
  ship_t &s = rc->ship;
  float best = 1e9f;
  bool whole;
  const int keep = s.tslot >= 0 && slot_need(rc->slots[s.tslot], &whole) ? s.tslot : -1;
  s.tslot = -1;
  for (int i = 0; i < rc->layout->count; i++) {
    if (keep >= 0 && i != keep) continue;
    const uint16_t need = slot_need(rc->slots[i], &whole);
    for (int k = 0; k < rc->slots[i].nseg; k++) {
      if (!(need & (1 << k))) continue;
      const seg_geom &g = rc->slots[i].seg[k];
      const float cx = (g.ax + g.bx) / 2, cy = (g.ay + g.by) / 2;
      const float d = (cx - s.x) * (cx - s.x) + (cy - s.y) * (cy - s.y);
      if (d < best) {
        best = d;
        s.tslot = (int8_t)i;
        s.tseg = (int8_t)k;
      }
    }
  }
  return s.tslot >= 0;
}

// Somewhere to cruise to while there's nothing to shoot: ahead, give or take, so it flies
// long loops rather than zig-zagging.
static void pick_wander(rock_clock *rc) {
  ship_t &s = rc->ship;
  const float a = s.ang + frange(-1.2f, 1.2f), d = frange(150, 250);
  s.wx = s.x + cosf(a) * d;
  s.wy = s.y + sinf(a) * d;
  goal_clear(rc, s.wx, s.wy, SHIP_R + 8);
  if ((s.wx - s.x) * (s.wx - s.x) + (s.wy - s.y) * (s.wy - s.y) < 80 * 80) {  // ran into an edge
    s.wx = frange(30, SCREEN_W - 30);
    s.wy = frange(30, SCREEN_H - 30);
    goal_clear(rc, s.wx, s.wy, SHIP_R + 8);
  }
}

// Turns towards heading `face`, the turn rate building up and easing off rather than snapping.
static void turn_to(ship_t &s, float face, bool busy) {
  const float acc = busy ? SHIP_TURN_ACC_BUSY : SHIP_TURN_ACC;
  const float err = wrap_angle(face - s.ang), mag = fabsf(err);
  // The rate that would just stop on the heading, gentler still close to it.
  float want = mag < SHIP_TURN_DEAD ? 0 : LV_MIN(LV_MIN(sqrtf(2 * acc * mag), mag * 0.5f), busy ? SHIP_TURN_BUSY : SHIP_TURN);
  if (err < 0) want = -want;
  s.angv += LV_CLAMP(-acc, want - s.angv, acc);
  s.ang = wrap_angle(s.ang + s.angv);
}

// Flies towards (gx, gy) along the route, facing the way it's going and easing off for the
// end. With `hold` it faces (ax, ay) and mostly drifts, nudging towards (gx, gy) when that's
// the way it's facing. Returns the distance still to go, or -1 when holding or when there's
// no way to get closer (it then faces (ax, ay) too).
static float steer(rock_clock *rc, float gx, float gy, float ax, float ay, bool hold, bool busy) {
  ship_t &s = rc->ship;
  const float maxv = busy ? SHIP_MAX_SPEED_BUSY : SHIP_MAX_SPEED;
  // Keep clear of rocks on the way, smoothed so one passing by bends the course instead of jolting it.
  float pvx = 0, pvy = 0;
  if (!busy) {
    for (int i = 0; i < MAX_ROCKS; i++) {
      const rock &r = rc->rocks[i];
      if (!r.alive) continue;
      const float rx = s.x - r.x, ry = s.y - r.y, rd = sqrtf(rx * rx + ry * ry), lim = r.r + 40;
      if (rd < lim && rd > 0.01f) {
        const float push = (lim - rd) / lim * 2.5f;
        pvx += rx / rd * push;
        pvy += ry / rd * push;
      }
    }
  }
  s.avx += (pvx - s.avx) * 0.2f;
  s.avy += (pvy - s.avy) * 0.2f;

  float face = atan2f(ay - s.y, ax - s.x), thrust = 0, left = -1;
  rc->nav_noroute = false;
  if (!hold) {
    float tx, ty;
    nav_target(rc, gx, gy, &tx, &ty, &left);
    const float dx = tx - s.x, dy = ty - s.y, d = sqrtf(dx * dx + dy * dy);
    if (rc->nav_noroute) {
      left = -1;
    } else if (left > SHIP_ARRIVE && d > 0.01f) {
      // Slow down for the end of the route, not for each corner on the way.
      const float want = LV_MIN(maxv, left * 0.05f);
      const float dvx = dx / d * want + s.avx, dvy = dy / d * want + s.avy;
      // Point a little against any sideways drift, so it carves into a turn instead of orbiting.
      face = atan2f(dvy + (dvy - s.vy) * 0.5f, dvx + (dvx - s.vx) * 0.5f);
      if (s.vx * cosf(s.ang) + s.vy * sinf(s.ang) < want)
        thrust = SHIP_THRUST * LV_CLAMP(0.0f, (0.9f - fabsf(wrap_angle(face - s.ang))) / 0.6f, 1.0f);
    }
  } else {
    const float dx = gx - s.x, dy = gy - s.y;
    if (dx * dx + dy * dy > 30 * 30 && fabsf(wrap_angle(atan2f(dy, dx) - s.ang)) < 0.5f &&
        s.vx * s.vx + s.vy * s.vy < maxv * maxv * 0.25f)
      thrust = SHIP_THRUST * 0.4f;
  }
  turn_to(s, face, busy);
  s.thrust = thrust > 0;
  if (s.thrust) {
    s.vx += cosf(s.ang) * thrust;
    s.vy += sinf(s.ang) * thrust;
  }
  s.vx *= SHIP_DRAG;
  s.vy *= SHIP_DRAG;
  const float v = sqrtf(s.vx * s.vx + s.vy * s.vy);
  if (v > maxv) {
    s.vx *= maxv / v;
    s.vy *= maxv / v;
  }
  s.x += s.vx;
  s.y += s.vy;
  if (s.x < SHIP_R) s.x = SHIP_R, s.vx = LV_MAX(s.vx, 0.0f);
  if (s.x > SCREEN_W - SHIP_R) s.x = SCREEN_W - SHIP_R, s.vx = LV_MIN(s.vx, 0.0f);
  if (s.y < SHIP_R) s.y = SHIP_R, s.vy = LV_MAX(s.vy, 0.0f);
  if (s.y > SCREEN_H - SHIP_R) s.y = SCREEN_H - SHIP_R, s.vy = LV_MIN(s.vy, 0.0f);
  // Slide along the lit segments instead of flying into them.
  for (int i = 0; i < rc->layout->count; i++) {
    const slot_state &st = rc->slots[i];
    if (!st.lit || !in_rect(s.x, s.y, slot_rect(rc, i), SHIP_R + 20)) continue;
    for (int k = 0; k < st.nseg; k++) {
      if (!(st.lit & (1 << k))) continue;
      const seg_geom &g = st.seg[k];
      bounce_off(s.x, s.y, s.vx, s.vy, SHIP_R, g.ax, g.ay, g.bx, g.by, g.ht, 0.0f);
    }
  }
  return left;
}

// Shoots at any rock the nose is lined up on, like a player leaning on the fire button.
// The one it's attacking gets a looser aim: a near miss is still worth a shot. Busy, it
// keeps a bullet back for the segments.
static void spray_fire(rock_clock *rc, bool busy, bool attacking) {
  ship_t &s = rc->ship;
  if (s.cooldown || idle_bullets(rc) >= IDLE_BULLETS) return;
  int spare = 0;
  for (int i = 0; i < MAX_BULLETS; i++) spare += !rc->bullets[i].alive;
  if (spare < (busy ? 2 : 1)) return;
  for (int i = 0; i < MAX_ROCKS; i++) {
    const rock &r = rc->rocks[i];
    if (!r.alive || !on_screen(r.x, r.y)) continue;
    float ax, ay;
    lead_point(s, r, &ax, &ay);
    const float dx = ax - s.x, dy = ay - s.y, d = sqrtf(dx * dx + dy * dy);
    if (d > SHOT_REACH) continue;
    float tol = atanf(r.r / LV_MAX(d, 1.0f)) + AIM_SLOP;
    if (attacking && i == s.target_rock) tol = LV_MAX(tol, AIM_SPRAY);
    if (fabsf(wrap_angle(atan2f(dy, dx) - s.ang)) < tol) {
      fire(rc, -1, 0);
      return;
    }
  }
}

// Watches for flying without getting any closer (pinned against a character, say), given the
// distance still to go from steer(); sets `stuck` once it has gone on too long.
static void watch_progress(rock_clock *rc, float left) {
  ship_t &s = rc->ship;
  if (left < 0 || left < s.prog_best - 8) {
    s.prog_best = left < 0 ? 1e9f : left;
    s.prog_ticks = 0;
  } else if (++s.prog_ticks > STUCK_TICKS) {
    s.stuck = true;
    s.prog_best = 1e9f;
    s.prog_ticks = 0;
    rc->nav_n = 0;
  }
}

// Hunting rocks: fly after the target (cruise), then once in range turn on it and shoot,
// carried along by the approach (attack). Each mode lasts a little while before it can switch,
// so it doesn't flip between the two.
static void hunt(rock_clock *rc) {
  ship_t &s = rc->ship;
  s.tslot = -1;
  if (s.no_fire < 10000) s.no_fire++;
  // Stay on one rock, but look around now and then for a much better one.
  const rock *t = s.target_rock >= 0 ? &rc->rocks[s.target_rock] : NULL;
  if (!t || !t->alive || t->id != s.target_id) {
    set_target(rc, pick_rock(rc, 0, NULL));
  } else if (++s.retarget >= RETARGET_TICKS) {
    float best;
    const int b = pick_rock(rc, 0, &best);
    if (b != s.target_rock && best < rock_score(rc, s.target_rock) * 0.7f) set_target(rc, b);
    else s.retarget = 0;
  }
  // Too long without a shot with a rock in view: go for another, from where it is.
  if (s.no_fire > NO_FIRE_TICKS && s.target_rock >= 0 &&
      on_screen(rc->rocks[s.target_rock].x, rc->rocks[s.target_rock].y)) {
    set_target(rc, pick_rock(rc, s.target_id, NULL));
    s.no_fire = NO_FIRE_TICKS / 2;
    s.stuck = true;
  }

  float gx, gy, ax, ay;
  bool hold = false;
  if (s.target_rock >= 0) {
    const rock &r = rc->rocks[s.target_rock];
    lead_point(s, r, &ax, &ay);
    const float da = sqrtf((ax - s.x) * (ax - s.x) + (ay - s.y) * (ay - s.y));
    // Come at it from one side and keep to it, so the goal doesn't slide around with the
    // ship; once the rock has gone past, come at it from where the ship is now.
    if ((s.x - r.x) * cosf(s.appr) + (s.y - r.y) * sinf(s.appr) < 0) s.appr = atan2f(s.y - r.y, s.x - r.x);
    gx = r.x + cosf(s.appr) * STANDOFF;
    gy = r.y + sinf(s.appr) * STANDOFF;
    goal_clear(rc, gx, gy, SHIP_R + 8);
    s.mode_ticks++;
    // Squeezed in among a character's segments it flies out first, shooting on the way, rather
    // than settling down to attack from in there.
    const bool squeezed = !nav_free(rc, s.x, s.y);
    if (s.mode == MODE_CRUISE) {
      if (s.mode_ticks >= MODE_MIN_TICKS && ((da < ATTACK_ENTER && !squeezed) || s.stuck || rc->nav_noroute)) {
        s.mode = MODE_ATTACK;
        s.mode_ticks = 0;
      }
    } else if (s.mode_ticks >= MODE_MIN_TICKS && (da > ATTACK_EXIT || s.mode_ticks > ATTACK_MAX_TICKS)) {
      // Out of range, or it keeps missing this one: back to flying, after another if it was missing.
      if (s.mode_ticks > ATTACK_MAX_TICKS) set_target(rc, pick_rock(rc, s.target_id, NULL));
      s.mode = MODE_CRUISE;
      s.mode_ticks = 0;
    }
    hold = s.mode == MODE_ATTACK;
  } else {
    s.mode = MODE_CRUISE;
    if ((s.wx - s.x) * (s.wx - s.x) + (s.wy - s.y) * (s.wy - s.y) < 40 * 40 || s.stuck) pick_wander(rc);
    gx = ax = s.wx;
    gy = ay = s.wy;
  }
  s.stuck = false;
  // Stuck: next tick it attacks from where it is, coming at the target from a new side, or
  // picks somewhere else to cruise to.
  watch_progress(rc, steer(rc, gx, gy, ax, ay, hold, false));
  if (s.stuck && s.target_rock >= 0)
    s.appr = atan2f(s.y - rc->rocks[s.target_rock].y, s.x - rc->rocks[s.target_rock].x);
  spray_fire(rc, false, hold);
}

static void update_ship(rock_clock *rc) {
  ship_t &s = rc->ship;
  if (s.state != SHIP_ALIVE) {
    update_dead_ship(rc);
    return;
  }
  if (s.cooldown) s.cooldown--;
  if (s.shield) s.shield--;
  if (s.safe) s.safe--;
  if (s.shield_cd) s.shield_cd--;
  if (--s.shield_next <= 0) {
    s.shield = LV_MAX(s.shield, SHIELD_FLASH_TICKS);
    s.shield_next = SHIELD_IDLE_TICKS / 2 + rand() % SHIELD_IDLE_TICKS;
  }
  const bool busy = has_work(rc);
  nav_sync(rc);
  // Shut in by a character that filled in around it: nothing to do but blow up and reform outside.
  rc->nav_trapped = nav_enclosed(rc, s.x, s.y) ? rc->nav_trapped + 1 : 0;
  if (rc->nav_trapped > 30) {
    rc->nav_trapped = 0;
    explode_ship(rc);
    return;
  }

  if (busy) {
    if (s.mode != MODE_CRUISE || s.tslot < 0) s.stuck = false;  // left over from hunting
    s.mode = MODE_CRUISE;
    s.mode_ticks = 0;
    s.no_fire = 0;
    // Work on the nearest segment to shoot off; keep at it while it's still needed. If it
    // can't get into range it shoots from where it is: the shot flies over the other segments.
    float gx = s.x, gy = s.y, ax = s.x + cosf(s.ang) * 50, ay = s.y + sinf(s.ang) * 50;
    bool hold = false, can_fire = false;
    bool whole;
    if (s.tslot < 0 || !(slot_need(rc->slots[s.tslot], &whole) & (1 << s.tseg))) {
      pick_segment(rc);
      s.stuck = false;
    }
    if (s.tslot >= 0) {
      const seg_geom &g = rc->slots[s.tslot].seg[s.tseg];
      ax = (g.ax + g.bx) / 2;
      ay = (g.ay + g.by) / 2;
      const float dx = s.x - ax, dy = s.y - ay, d = LV_MAX(sqrtf(dx * dx + dy * dy), 0.01f);
      hold = d <= FIRE_RANGE || s.stuck;
      if (!hold) {
        gx = ax + dx / d * FIRE_RANGE * 0.6f;
        gy = ay + dy / d * FIRE_RANGE * 0.6f;
        goal_clear(rc, gx, gy, SHIP_R + 8);
      }
      can_fire = !blast_in_flight(rc) && hold;
    }
    watch_progress(rc, steer(rc, gx, gy, ax, ay, hold, true));
    if (rc->nav_noroute) s.stuck = true;
    if (can_fire && !s.cooldown && fabsf(wrap_angle(atan2f(ay - s.y, ax - s.x) - s.ang)) < AIM_TOLERANCE)
      fire(rc, s.tslot, s.tseg);
    spray_fire(rc, true, false);
  } else {
    hunt(rc);
  }

  // Rock strikes: shrugged off while shielded, fatal otherwise.
  for (int i = 0; i < MAX_ROCKS; i++) {
    rock &r = rc->rocks[i];
    if (!r.alive) continue;
    const float lim = r.r * 0.85f + SHIP_R * 0.8f;
    const float d2 = (r.x - s.x) * (r.x - s.x) + (r.y - s.y) * (r.y - s.y);
    if (d2 >= lim * lim) {
      const float near = lim + SHIELD_NEAR_MARGIN;
      if (d2 < near * near && !s.shield && !s.shield_cd) {
        s.shield = SHIELD_FLASH_TICKS;
        s.shield_cd = SHIELD_NEAR_COOLDOWN;
      }
      continue;
    }
    if (busy || s.safe) {
      bounce_off(r.x, r.y, r.vx, r.vy, r.r * 0.85f, s.x, s.y, s.x, s.y, SHIP_R * 0.8f + 4, ROCK_BOUNCE);
      s.shield = LV_MAX(s.shield, SHIELD_TICKS);
    } else {
      explode_ship(rc);
      split_rock(rc, i);
      return;
    }
  }
}

// ---- Bullets, debris, characters ----

// True if (x, y) is within `m` of lit segment k of slot `pos`.
static bool hits_segment(const rock_clock *rc, int pos, int k, float x, float y, float m) {
  const seg_geom &g = rc->slots[pos].seg[k];
  float cx, cy;
  const float lim = g.ht + m;
  return seg_dist2(x, y, g.ax, g.ay, g.bx, g.by, &cx, &cy) < lim * lim;
}

// Moves a bullet one half-step and resolves what it hits. False once it's spent.
static bool bullet_step(rock_clock *rc, bullet &b) {
  b.x += b.vx / 2;
  b.y += b.vy / 2;
  if (b.x < 0 || b.x >= SCREEN_W || b.y < 0 || b.y >= SCREEN_H) return false;
  for (int i = 0; i < MAX_ROCKS; i++) {
    const rock &r = rc->rocks[i];
    if (!r.alive || (r.x - b.x) * (r.x - b.x) + (r.y - b.y) * (r.y - b.y) >= r.r * r.r * 0.81f) continue;
    split_rock(rc, i);
    return false;
  }
  if (b.slot >= 0) {
    // Aimed at a segment: passes over the others, and over its own character unless
    // the whole character is to go.
    slot_state &st = rc->slots[b.slot];
    bool whole;
    const uint16_t need = slot_need(st, &whole);
    for (int k = 0; k < st.nseg; k++) {
      if (!(st.lit & (1 << k)) || (!whole && k != b.seg) || !hits_segment(rc, b.slot, k, b.x, b.y, 2))
        continue;
      if (whole) {
        shatter(rc, b.slot, st.lit, b.x, b.y);
        st.wait = POP_WAIT;
      } else if (need & (1 << k)) {
        shatter(rc, b.slot, (uint16_t)(1 << k), b.x, b.y);
      } else {
        add_sparks(rc, b.x, b.y, 2, 1.5f);
      }
      return false;
    }
    return true;
  }
  // A shot at a rock flies over the characters.
  return true;
}

static void update_bullets(rock_clock *rc) {
  for (int i = 0; i < MAX_BULLETS; i++) {
    bullet &b = rc->bullets[i];
    if (!b.alive) continue;
    b.alive = --b.life > 0 && bullet_step(rc, b) && bullet_step(rc, b);
  }
}

static void update_debris(rock_clock *rc) {
  for (int i = 0; i < MAX_SHARDS; i++) {
    shard &s = rc->shards[i];
    if (!s.alive) continue;
    s.x += s.vx;
    s.y += s.vy;
    s.vx *= 0.98f;
    s.vy *= 0.98f;
    s.ang += s.spin;
    s.alive = --s.life > 0;
  }
  for (int i = 0; i < MAX_SPARKS; i++) {
    spark &s = rc->sparks[i];
    if (s.life <= 0) continue;
    s.x += s.vx;
    s.y += s.vy;
    s.vx *= 0.92f;
    s.vy *= 0.92f;
    s.life--;
  }
}

// The new character appears, smashing any rock caught inside it.
static void pop_in(rock_clock *rc, int pos) {
  slot_state &st = rc->slots[pos];
  // Spawn as an 8 (a superset of every digit) so the ship has to shoot it down to the goal.
  st.lit = rc->spawn_eights && st.goal && !slot_rect(rc, pos).letters ? seg_mask('8', false) : st.goal;
  st.pop = POP_TICKS;
  RLOG("pop_in slot%d lit=%04x goal=%04x", pos, st.lit, st.goal);
  for (int i = 0; i < MAX_ROCKS; i++) {
    rock &r = rc->rocks[i];
    if (!r.alive || !in_rect(r.x, r.y, slot_rect(rc, pos), r.r * 0.5f)) continue;
    r.alive = false;
    add_sparks(rc, r.x, r.y, 6, 2.0f);
  }
  mark_slot(rc, pos);
}

static void update_slots(rock_clock *rc) {
  for (int i = 0; i < rc->layout->count; i++) {
    slot_state &st = rc->slots[i];
    if (st.pop) {
      mark_slot(rc, i);
      st.pop--;
    }
    if (!st.lit && st.goal) {
      if (st.wait) st.wait--;
      else pop_in(rc, i);
    }
  }
}

// Catches NaN / runaway values before they reach the drawing code, and resets them.
static void check_sane(rock_clock *rc) {
  ship_t &s = rc->ship;
  if (s.state == SHIP_ALIVE && (bad(s.x) || bad(s.y) || bad(s.vx) || bad(s.vy) || bad(s.ang) || bad(s.angv))) {
    dump_state(rc, "INSANE ship, resetting");
    s.x = SCREEN_W / 2.0f;
    s.y = SCREEN_H - 24.0f;
    s.vx = s.vy = 0;
    s.ang = -PI_F / 2;
    s.angv = s.avx = s.avy = 0;
    s.tslot = -1;
    s.target_rock = -1;
  }
  for (int i = 0; i < MAX_ROCKS; i++) {
    rock &r = rc->rocks[i];
    if (r.alive && (bad(r.x) || bad(r.y) || bad(r.vx) || bad(r.vy) || bad(r.ang))) {
      RLOG("INSANE rock %d x=%.1f y=%.1f vx=%.2f vy=%.2f, removing", i, r.x, r.y, r.vx, r.vy);
      r.alive = false;
    }
  }
  for (int i = 0; i < MAX_BULLETS; i++) {
    bullet &b = rc->bullets[i];
    if (b.alive && (bad(b.x) || bad(b.y))) {
      RLOG("INSANE bullet %d, removing", i);
      b.alive = false;
    }
  }
}

static void tick(lv_timer_t *t) {
  rock_clock *rc = (rock_clock *)t->user_data;
  const uint32_t start = lv_tick_get();
  rc->ticks++;
  rc->phase = "mark";
  mark_moving(rc);
  rc->phase = "slots";
  update_slots(rc);
  rc->phase = "rocks";
  update_rocks(rc);
  rc->phase = "ship";
  update_ship(rc);
  rc->phase = "bullets";
  update_bullets(rc);
  rc->phase = "debris";
  update_debris(rc);
  rc->phase = "sane";
  check_sane(rc);
  rc->phase = "flush";
  mark_moving(rc);
  flush(rc);
  rc->phase = "idle";

  const uint32_t ms = lv_tick_elaps(start);
  if (ms > rc->max_tick_ms) rc->max_tick_ms = ms;
  if (ms > SLOW_TICK_MS) RLOG("slow tick %lu ms", (unsigned long)ms);
  rc->busy_ticks = has_work(rc) ? rc->busy_ticks + 1 : 0;
  if (rc->busy_ticks && rc->busy_ticks % STUCK_LOG_TICKS == 0) dump_state(rc, "STILL BUSY");
#if ROCK_DEBUG
  if (rc->ticks % HEARTBEAT_TICKS == 0) {
    dump_state(rc, "hb");
#ifdef ARDUINO
    RLOG("  heap free=%u min=%u maxblock=%u max_tick=%lums max_draw=%lums draws=%lu", (unsigned)ESP.getFreeHeap(),
         (unsigned)ESP.getMinFreeHeap(), (unsigned)ESP.getMaxAllocHeap(), (unsigned long)rc->max_tick_ms,
         (unsigned long)rc->max_draw_ms, (unsigned long)rc->draw_count);
#else
    RLOG("  max_tick=%lums max_draw=%lums draws=%lu", (unsigned long)rc->max_tick_ms,
         (unsigned long)rc->max_draw_ms, (unsigned long)rc->draw_count);
#endif
    rc->max_tick_ms = rc->max_draw_ms = 0;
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

static inline bool visible(const target &t, float x1, float y1, float x2, float y2) {
  return x2 >= t.x0 && x1 <= t.x1 && y2 >= t.y0 && y1 <= t.y1;
}

static void draw_line(const target &t, float fx0, float fy0, float fx1, float fy1, lv_color_t c) {
  // A NaN or runaway endpoint would walk billions of pixels and hang the device.
  if (bad(fx0) || bad(fy0) || bad(fx1) || bad(fy1)) {
    RLOG("draw_line: bad endpoints %.1f,%.1f -> %.1f,%.1f", fx0, fy0, fx1, fy1);
    return;
  }
  int x0 = (int)lroundf(fx0), y0 = (int)lroundf(fy0), x1 = (int)lroundf(fx1), y1 = (int)lroundf(fy1);
  if (!visible(t, (float)LV_MIN(x0, x1), (float)LV_MIN(y0, y1), (float)LV_MAX(x0, x1), (float)LV_MAX(y0, y1)))
    return;
  const int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1;
  int err = dx + dy;
  for (;;) {
    plot(t, x0, y0, c);
    if (x0 == x1 && y0 == y1) break;
    const int e2 = 2 * err;
    if (e2 >= dy) err += dy, x0 += sx;
    if (e2 <= dx) err += dx, y0 += sy;
  }
}

// Fills a simple polygon (even-odd, sampled at pixel centres).
static void fill_poly(const target &t, const float *xs, const float *ys, int n, lv_color_t c) {
  float miny = ys[0], maxy = ys[0];
  for (int i = 1; i < n; i++) {
    miny = LV_MIN(miny, ys[i]);
    maxy = LV_MAX(maxy, ys[i]);
  }
  const int ya = LV_MAX((int)floorf(miny), t.y0), yb = LV_MIN((int)ceilf(maxy), t.y1);
  for (int y = ya; y <= yb; y++) {
    const float fy = y + 0.5f;
    float cross[ROCK_PTS + 2];
    int m = 0;
    for (int i = 0, j = n - 1; i < n; j = i++) {
      if ((ys[i] <= fy) == (ys[j] <= fy)) continue;
      cross[m++] = xs[i] + (fy - ys[i]) * (xs[j] - xs[i]) / (ys[j] - ys[i]);
    }
    for (int i = 1; i < m; i++) {
      const float v = cross[i];
      int k = i;
      for (; k > 0 && cross[k - 1] > v; k--) cross[k] = cross[k - 1];
      cross[k] = v;
    }
    lv_color_t *row = t.buf + (y - t.oy) * t.stride - t.ox;
    for (int i = 0; i + 1 < m; i += 2) {
      const int xa = LV_MAX((int)ceilf(cross[i] - 0.5f), t.x0), xb = LV_MIN((int)floorf(cross[i + 1] - 0.5f), t.x1);
      for (int x = xa; x <= xb; x++) row[x] = c;
    }
  }
}

static void draw_poly(const target &t, const float *xs, const float *ys, int n, lv_color_t fill, lv_color_t edge) {
  for (int i = 0; i < n; i++) {
    if (bad(xs[i]) || bad(ys[i])) {
      RLOG("draw_poly: bad point %d of %d: %.1f,%.1f", i, n, xs[i], ys[i]);
      return;
    }
  }
  float x1 = xs[0], y1 = ys[0], x2 = xs[0], y2 = ys[0];
  for (int i = 1; i < n; i++) {
    x1 = LV_MIN(x1, xs[i]);
    y1 = LV_MIN(y1, ys[i]);
    x2 = LV_MAX(x2, xs[i]);
    y2 = LV_MAX(y2, ys[i]);
  }
  if (!visible(t, x1 - 1, y1 - 1, x2 + 1, y2 + 1)) return;
  fill_poly(t, xs, ys, n, fill);
  for (int i = 0, j = n - 1; i < n; j = i++) draw_line(t, xs[j], ys[j], xs[i], ys[i], edge);
}

static void draw_slot(const rock_clock *rc, const target &t, int pos) {
  const slot_state &st = rc->slots[pos];
  if (!st.lit) return;
  const rock_slot &r = slot_rect(rc, pos);
  float scale = 1;
  lv_color_t fill = lv_color_hex(ROCKS_STONE), edge = lv_color_hex(ROCKS_STONE_EDGE);
  if (st.pop) {
    // Grows from nothing past full size and settles, flashing white.
    const float p = 1.0f - (float)st.pop / POP_TICKS;
    scale = p < 0.75f ? 1.12f * p / 0.75f : 1.12f - 0.12f * (p - 0.75f) / 0.25f;
    const lv_opa_t white = (lv_opa_t)(255 * st.pop / POP_TICKS);
    fill = lv_color_mix(lv_color_white(), fill, white);
    edge = lv_color_mix(lv_color_white(), edge, white);
  }
  const float cx = r.x + r.w / 2.0f, cy = r.y + r.h / 2.0f;
  for (int k = 0; k < st.nseg; k++) {
    if (!(st.lit & (1 << k))) continue;
    const seg_geom &g = st.seg[k];
    if (scale == 1 && !visible(t, g.x1, g.y1, g.x2, g.y2)) continue;
    for (int j = 0; j < g.shards; j++) {
      float xs[SHARD_PTS], ys[SHARD_PTS];
      for (int i = 0; i < g.n[j]; i++) {
        xs[i] = cx + (g.pts[j][i][0] - cx) * scale;
        ys[i] = cy + (g.pts[j][i][1] - cy) * scale;
      }
      draw_poly(t, xs, ys, g.n[j], fill, edge);
    }
  }
}

// A ring of radius r round (x, y), in 12 strokes.
static void draw_ring(const target &t, float x, float y, float r, lv_color_t c) {
  for (int i = 0; i < 12; i++) {
    const float a0 = i * PI_F / 6, a1 = (i + 1) * PI_F / 6;
    draw_line(t, x + cosf(a0) * r, y + sinf(a0) * r, x + cosf(a1) * r, y + sinf(a1) * r, c);
  }
}

// The drill ship at (x, y) facing `ang`, its colours mixed towards black by `fade` (255 = full).
static void draw_drill(const rock_clock *rc, const target &t, float x, float y, float ang, bool thrust,
                        lv_opa_t fade) {
  const float c = cosf(ang), sn = sinf(ang);
  auto shade = [fade](uint32_t hex) { return lv_color_mix(lv_color_hex(hex), lv_color_black(), fade); };
  if (thrust) {
    // A short exhaust off the back that flickers in length.
    const float len = 12 + (float)(rc->ticks * 7 % 3);
    const float fl[3][2] = {{-9, -3}, {-len, 0}, {-9, 3}};
    float fx[3], fy[3];
    for (int i = 0; i < 3; i++) {
      fx[i] = x + fl[i][0] * c - fl[i][1] * sn;
      fy[i] = y + fl[i][0] * sn + fl[i][1] * c;
    }
    draw_poly(t, fx, fy, 3, shade(ROCKS_FLAME), shade(ROCKS_FLAME_TIP));
  }
  float px[SHIP_PTS], py[SHIP_PTS];
  for (int i = 0; i < SHIP_PTS; i++) {
    px[i] = x + ship_pts[i][0] * c - ship_pts[i][1] * sn;
    py[i] = y + ship_pts[i][0] * sn + ship_pts[i][1] * c;
  }
  draw_poly(t, px, py, SHIP_PTS, shade(ROCKS_SHIP), shade(ROCKS_SHIP_EDGE));
}

static void draw_ship(const rock_clock *rc, const target &t) {
  const ship_t &s = rc->ship;
  if (s.state == SHIP_DEAD) return;  // only its sparks are left
  if (s.state == SHIP_REFORM) {
    // Warping in: a ring shrinks onto the spot while the ship fades in.
    const float done = 1.0f - (float)s.timer / REFORM_TICKS;
    if (!visible(t, s.sx - WARP_R - 2, s.sy - WARP_R - 2, s.sx + WARP_R + 2, s.sy + WARP_R + 2)) return;
    draw_ring(t, s.sx, s.sy, LV_MAX(WARP_R * (1.0f - done), 1.0f), lv_color_hex(ROCKS_SHIELD));
    draw_drill(rc, t, s.sx, s.sy, s.sang, false, (lv_opa_t)(255 * done));
    return;
  }
  if (!visible(t, s.x - 18, s.y - 18, s.x + 18, s.y + 18)) return;
  if (s.safe && (s.safe / 3) % 2) return;  // blinking while invulnerable
  draw_drill(rc, t, s.x, s.y, s.ang, s.thrust, LV_OPA_COVER);
  if (s.shield && (s.shield >= 6 || s.shield % 2)) draw_ring(t, s.x, s.y, 15, lv_color_hex(ROCKS_SHIELD));  // flickers out
}

static void draw_cb_inner(lv_event_t *e);

static void draw_cb(lv_event_t *e) {
  rock_clock *rc = (rock_clock *)lv_event_get_user_data(e);
  const uint32_t start = lv_tick_get();
  rc->phase = "draw";
  draw_cb_inner(e);
  rc->phase = "idle";
  const uint32_t ms = lv_tick_elaps(start);
  rc->draw_count++;
  if (ms > rc->max_draw_ms) rc->max_draw_ms = ms;
  if (ms > SLOW_TICK_MS) {
    const lv_area_t *c = lv_event_get_draw_ctx(e)->clip_area;
    RLOG("slow draw %lu ms clip=(%d,%d)-(%d,%d)", (unsigned long)ms, c->x1, c->y1, c->x2, c->y2);
  }
}

static void draw_cb_inner(lv_event_t *e) {
  rock_clock *rc = (rock_clock *)lv_event_get_user_data(e);
  lv_obj_t *obj = rc->obj;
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
  const lv_color_t star = lv_color_hex(ROCKS_STAR), star_dim = lv_color_hex(ROCKS_STAR_DIM);
  for (int i = 0; i < STAR_COUNT; i++) plot(t, rc->stars[i][0], rc->stars[i][1], i % 3 ? star_dim : star);

  for (int pos = 0; pos < rc->layout->count; pos++) draw_slot(rc, t, pos);
  if (rc->layout->colon && rc->colon_on) {
    const lv_color_t fill = lv_color_hex(ROCKS_STONE), edge = lv_color_hex(ROCKS_STONE_EDGE);
    for (int k = 0; k < 2; k++) draw_poly(t, rc->colon_px[k], rc->colon_py[k], 6, fill, edge);
  }

  const lv_color_t rock_fill = lv_color_hex(ROCKS_ROCK), rock_edge = lv_color_hex(ROCKS_ROCK_EDGE);
  for (int i = 0; i < MAX_ROCKS; i++) {
    const rock &r = rc->rocks[i];
    if (!r.alive || !visible(t, r.x - r.r * 1.15f, r.y - r.r * 1.15f, r.x + r.r * 1.15f, r.y + r.r * 1.15f))
      continue;
    float xs[ROCK_PTS], ys[ROCK_PTS];
    for (int k = 0; k < r.n; k++) {
      const float a = r.ang + k * 2 * PI_F / r.n;
      xs[k] = r.x + cosf(a) * r.rad[k];
      ys[k] = r.y + sinf(a) * r.rad[k];
    }
    draw_poly(t, xs, ys, r.n, rock_fill, rock_edge);
  }

  for (int i = 0; i < MAX_SHARDS; i++) {
    const shard &s = rc->shards[i];
    if (!s.alive || !visible(t, s.x - s.r, s.y - s.r, s.x + s.r, s.y + s.r)) continue;
    const lv_opa_t keep = (lv_opa_t)(255 * s.life / SHARD_LIFE);
    const lv_color_t fill = lv_color_mix(lv_color_hex(ROCKS_STONE), lv_color_black(), keep);
    const lv_color_t edge = lv_color_mix(lv_color_hex(ROCKS_STONE_EDGE), lv_color_black(), keep);
    const float c = cosf(s.ang), sn = sinf(s.ang);
    float xs[SHARD_PTS], ys[SHARD_PTS];
    for (int k = 0; k < s.n; k++) {
      xs[k] = s.x + s.px[k] * c - s.py[k] * sn;
      ys[k] = s.y + s.px[k] * sn + s.py[k] * c;
    }
    draw_poly(t, xs, ys, s.n, fill, edge);
  }

  for (int i = 0; i < MAX_SPARKS; i++) {
    const spark &s = rc->sparks[i];
    if (s.life <= 0) continue;
    const lv_opa_t keep = (lv_opa_t)(255 * s.life / SPARK_LIFE);
    plot(t, (int)s.x, (int)s.y, lv_color_mix(lv_color_hex(s.color), lv_color_black(), keep));
  }

  const lv_color_t bullet_col = lv_color_hex(ROCKS_BULLET);
  for (int i = 0; i < MAX_BULLETS; i++) {
    const bullet &b = rc->bullets[i];
    if (!b.alive) continue;
    const int x = (int)b.x, y = (int)b.y;
    plot(t, x, y, bullet_col);
    plot(t, x + 1, y, bullet_col);
    plot(t, x, y + 1, bullet_col);
    plot(t, x + 1, y + 1, bullet_col);
  }

  draw_ship(rc, t);
}

// ---- API ----

static void reset_slots(rock_clock *rc) {
  for (int i = 0; i < ROCK_MAX_SLOTS; i++) {
    slot_state &st = rc->slots[i];
    st.lit = st.goal = 0;
    st.pop = st.wait = 0;
    if (i < rc->layout->count) build_slot(rc, i);
  }
  build_colon(rc);
  for (int i = 0; i < MAX_BULLETS; i++) rc->bullets[i].slot = -1;  // their targets are gone
  rc->ship.tslot = -1;
  rc->ship.target_rock = -1;
}

rock_clock *rock_clock_create(lv_obj_t *parent, const rock_layout *layout) {
  if (!statics_ready) {
    statics_ready = true;
    srand((unsigned)time_source_now_ms());
  }
  rock_clock *rc = new rock_clock();
  rc->layout = layout;
  rc->colon_on = true;
  reset_slots(rc);

  for (int i = 0; i < STAR_COUNT; i++) {
    rc->stars[i][0] = (int16_t)(rand() % SCREEN_W);
    rc->stars[i][1] = (int16_t)(rand() % SCREEN_H);
  }
  // A few rocks to start with, clear of the characters.
  for (int n = 0, tries = 0; n < 3 && tries < 50; tries++) {
    const float x = frange(30, SCREEN_W - 30), y = frange(30, SCREEN_H - 30);
    bool clear = true;
    for (int i = 0; i < layout->count && clear; i++) clear = !in_rect(x, y, layout->slots[i], rock_radius[0] + 4);
    if (!clear) continue;
    const float a = frange(0, 2 * PI_F), v = frange(0.5f, 1.0f);
    make_rock(rc, 0, x, y, cosf(a) * v, sinf(a) * v);
    n++;
  }
  rc->spawn_wait = ROCK_SPAWN_GAP;

  ship_t &s = rc->ship;
  s.state = SHIP_ALIVE;
  s.x = SCREEN_W / 2.0f;
  s.y = SCREEN_H - 24.0f;
  s.ang = -PI_F / 2;
  s.tslot = -1;
  s.target_rock = -1;
  s.wx = s.x;
  s.wy = s.y;

  lv_obj_t *obj = lv_obj_create(parent);
  rc->obj = obj;
  lv_obj_remove_style_all(obj);
  lv_obj_set_size(obj, SCREEN_W, SCREEN_H);
  lv_obj_set_pos(obj, 0, 0);
  lv_obj_clear_flag(obj, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, rc);

  rc->timer = lv_timer_create(tick, TICK_MS, rc);
  lv_timer_pause(rc->timer);
  return rc;
}

void rock_clock_set_layout(rock_clock *rc, const rock_layout *layout) {
  rc->layout = layout;
  reset_slots(rc);
  lv_obj_invalidate(rc->obj);
}

void rock_clock_set_text(rock_clock *rc, const char *text, bool animate) {
  RLOG("set_text \"%.*s\" animate=%d", rc->layout->count, text, animate);
  for (int i = 0; i < rc->layout->count; i++) {
    slot_state &st = rc->slots[i];
    st.goal = seg_mask(text[i], slot_rect(rc, i).letters);
    if (animate) continue;  // the ship works out the rest from lit and goal
    st.lit = st.goal;
    st.pop = st.wait = 0;
    inval_slot_now(rc, i);
  }
}

void rock_clock_set_spawn_eights(rock_clock *rc, bool on) {
  rc->spawn_eights = on;
}

void rock_clock_set_colon(rock_clock *rc, bool on) {
  if (on == rc->colon_on) return;
  rc->colon_on = on;
  if (!rc->layout->colon) return;
  for (int k = 0; k < 2; k++)
    inval_now(rc, (int)rc->colon_x[k] - COLON_R - 3, (int)rc->colon_y[k] - COLON_R - 3,
              (int)rc->colon_x[k] + COLON_R + 3, (int)rc->colon_y[k] + COLON_R + 3);
}

void rock_clock_run(rock_clock *rc, bool running) {
  RLOG("run %d", running);
  if (running) dump_state(rc, "run");
  if (running) lv_timer_resume(rc->timer);
  else lv_timer_pause(rc->timer);
}

bool rock_clock_busy(const rock_clock *rc) {
  for (int i = 0; i < rc->layout->count; i++) {
    const slot_state &st = rc->slots[i];
    bool whole;
    if (slot_need(st, &whole) || (!st.lit && st.goal) || st.pop) return true;
  }
  return blast_in_flight(rc);
}
