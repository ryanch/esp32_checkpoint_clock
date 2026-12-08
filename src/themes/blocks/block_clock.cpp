// Falling-block face, simulated on a 40 ms timer and rendered in software straight into
// LVGL's draw buffer (like widgets/flip_card.cpp).
//
// The screen is one grid of CELL-pixel cells. The characters (and colon) sit on it
// where the layout puts them; the well (stack of landed pieces) is the bottom WELL_ROWS
// rows. Falling pieces, rain blocks and knock-out fragments move in pixels and are drawn
// in front. Each face keeps its own state, so several screens can have one.
//
// Piece placement is derived from SmallOLED-PCMonitor by Keralots, via TechTalkies'
// Retro-Game-Clock: for a random piece every rotation and column is scored on the
// resulting stack and the best wins.
// https://github.com/Keralots/SmallOLED-PCMonitor
// https://github.com/TechTalkies/Retro-Game-Clock
#include "block_clock.h"

#include <stdlib.h>
#include <string.h>
#include "core/clock_time.h"
#include "themes/blocks/block_font.h"
#include "themes/blocks/blocks_colors.h"

#if LV_COLOR_DEPTH != 16
#error "block_clock renders RGB565: LV_COLOR_DEPTH must be 16"
#endif

// Layout for a 480x320 display.
#define CELL 16
#define BLOCK 15  // drawn size of a block inside its cell
#define BEVEL 2
#define DOT 3     // highlight dot in the middle of a block
#define COLS 30
#define ROWS 20
#define WELL_ROWS 6
#define WELL_TOP (ROWS - WELL_ROWS)

// Timing, in ticks.
#define TICK_MS 40
#define FALL_SPEED 8         // px per tick for an idle piece
#define HURRY_SPEED 24       // px per tick for an idle piece while a slot waits to change
#define HURRY_SLIDE 2        // columns per tick it slides while hurrying
#define HITTER_SPEED 16      // px per tick for the piece that knocks out a character
#define RAIN_SPEED 16        // px per tick for rain blocks
#define ROTATE_EVERY 3       // ticks between tumble steps
#define SPAWN_WAIT 6         // ticks between idle pieces
#define FLASH_TICKS 8        // full rows flash this long before clearing
#define FRAG_GRAVITY 1.2f    // px per tick^2
#define HITTER_REACH 8       // columns the hitter may move after knocking out a character

// Placement AI score weights (see score_drop).
#define W_LINES 1000  // per cleared row
#define W_DEPTH 24    // per row deeper the piece lands
#define W_HOLES 60    // per empty cell under a filled one
#define W_BUMPS 4     // per row of height difference between neighbouring columns
#define W_MAX_H 6     // per row of the tallest column

#define SETTLED_COLOR 0xc8d0dc
#define COLON_COLOR 0xffffff
#define FLASH_COLOR 0xffffff

#define BLANK ' '

// Pieces of three or five cells, each fitting in a 3 x 3 box.
enum { P_P, P_U, P_BAR, P_V, P_X, PIECE_TYPES };
#define MAX_CELLS 5

static const uint32_t piece_colors[PIECE_TYPES] = {
  BLOCKS_CORAL,   // P
  BLOCKS_VIOLET,  // U
  BLOCKS_TEAL,    // BAR
  BLOCKS_GOLD,    // V
  BLOCKS_LIME,    // X
};

// Colours the characters are drawn in.
static const uint32_t slot_colors[] = {
  BLOCKS_TEAL, BLOCKS_GOLD, BLOCKS_VIOLET, BLOCKS_LIME, BLOCKS_CRIMSON, BLOCKS_STEEL, BLOCKS_CORAL,
};
#define SLOT_COLOR_COUNT ((int)(sizeof slot_colors / sizeof slot_colors[0]))

struct base_shape {
  int8_t n;
  int8_t cell[MAX_CELLS][2];
};

// Spawn orientation of each piece (x, y cells); the other rotations are derived.
static const base_shape base_shapes[PIECE_TYPES] = {
  {5, {{0, 0}, {1, 0}, {0, 1}, {1, 1}, {0, 2}}},  // P: MM / MM / M
  {5, {{0, 0}, {1, 0}, {0, 1}, {0, 2}, {1, 2}}},  // U: MM / M / MM
  {3, {{0, 0}, {1, 0}, {2, 0}}},                  // BAR: MMM
  {3, {{0, 0}, {1, 0}, {0, 1}}},                  // V: MM / M
  {5, {{1, 0}, {0, 1}, {1, 1}, {2, 1}, {1, 2}}},  // X: plus
};

struct shape {
  int8_t n;
  int8_t cell[MAX_CELLS][2];  // normalised so the minimum x and y are 0
  int8_t w, h;
};

static shape shapes[PIECE_TYPES][4];
static bool shapes_ready;

struct piece {
  bool active;
  bool hitter;  // knocks out the character being rebuilt
  bool hit;     // the hitter has reached the character
  int type, rot, target_rot;
  int col, target_col;
  int y;         // px, top of the piece's 4x4 box
  int land_row;  // grid row of the piece's top when it locks (ROWS: falls off the bottom)
  int hit_y;     // px the hitter's bottom must reach to knock the character out
};

struct rain_block {
  int8_t col, row;  // target cell within the character
  int16_t y;        // px, top
  bool falling, locked;
};

struct fragment {
  float x, y, vx, vy;
  uint32_t color;
};

enum phase { PHASE_IDLE, PHASE_HITTER, PHASE_RAIN };

#define MAX_RAIN (BLOCK_FONT_W * BLOCK_FONT_H)
#define MAX_FRAGMENTS (BLOCK_FONT_W * BLOCK_FONT_H)

struct block_clock {
  const block_layout *layout;
  lv_obj_t *obj;
  lv_timer_t *timer;
  uint32_t ticks;

  bool well[WELL_ROWS][COLS];
  uint8_t flash_rows;  // bit per well row
  int flash_left;
  int spawn_wait;

  char shown[BLOCK_MAX_SLOTS];                    // character each slot shows (or is being built into)
  char goal[BLOCK_MAX_SLOTS];                     // character each slot should end up showing
  uint8_t lit[BLOCK_MAX_SLOTS][BLOCK_FONT_H];     // cells currently drawn per slot
  uint8_t pending;                                 // slots waiting to be rebuilt
  uint32_t color[BLOCK_MAX_SLOTS];                // colour each slot is drawn in; 0 until picked
  bool colon_on;

  piece cur;
  phase ph;
  int rebuild_pos;
  char rebuild_target;

  rain_block rain[MAX_RAIN];
  int rain_count, rain_released, rain_next_tick;

  fragment frags[MAX_FRAGMENTS];
  int frag_count;
};

static void init_shapes(void) {
  for (int t = 0; t < PIECE_TYPES; t++) {
    const int n = base_shapes[t].n;
    int8_t c[MAX_CELLS][2];
    memcpy(c, base_shapes[t].cell, sizeof c);
    for (int r = 0; r < 4; r++) {
      int minx = 99, miny = 99, maxx = -99, maxy = -99;
      for (int i = 0; i < n; i++) {
        if (c[i][0] < minx) minx = c[i][0];
        if (c[i][1] < miny) miny = c[i][1];
        if (c[i][0] > maxx) maxx = c[i][0];
        if (c[i][1] > maxy) maxy = c[i][1];
      }
      shape &s = shapes[t][r];
      s.n = (int8_t)n;
      for (int i = 0; i < n; i++) {
        s.cell[i][0] = (int8_t)(c[i][0] - minx);
        s.cell[i][1] = (int8_t)(c[i][1] - miny);
      }
      s.w = (int8_t)(maxx - minx + 1);
      s.h = (int8_t)(maxy - miny + 1);
      // Rotate 90 degrees clockwise: (x, y) -> (-y, x).
      for (int i = 0; i < n; i++) {
        int8_t x = c[i][0];
        c[i][0] = (int8_t)-c[i][1];
        c[i][1] = x;
      }
    }
  }
}

static void glyph_rows(char ch, uint8_t rows[BLOCK_FONT_H]) {
  const uint8_t *g = block_glyph(ch);
  if (g) memcpy(rows, g, BLOCK_FONT_H);
  else memset(rows, 0, BLOCK_FONT_H);
}

static inline bool glyph_bit(uint8_t row, int col) {
  return row & (1 << (BLOCK_FONT_W - 1 - col));
}

static inline const block_slot &slot(const block_clock *tc, int pos) {
  return tc->layout->slots[pos];
}

// ---- Invalidation (pixel coordinates relative to the object) ----

static void inval_px(block_clock *tc, int x1, int y1, int x2, int y2) {
  if (x2 < x1 || y2 < y1) return;
  lv_obj_t *obj = tc->obj;
  lv_area_t a = {(lv_coord_t)(obj->coords.x1 + x1), (lv_coord_t)(obj->coords.y1 + y1),
                 (lv_coord_t)(obj->coords.x1 + x2), (lv_coord_t)(obj->coords.y1 + y2)};
  lv_obj_invalidate_area(obj, &a);
}

static void inval_cells(block_clock *tc, int col, int row, int w, int h) {
  inval_px(tc, col * CELL, row * CELL, (col + w) * CELL - 1, (row + h) * CELL - 1);
}

static void inval_piece(block_clock *tc) {
  const piece &p = tc->cur;
  if (p.active) inval_px(tc, p.col * CELL, p.y, (p.col + 4) * CELL - 1, p.y + 4 * CELL - 1);
}

static void inval_rain(block_clock *tc) {
  int y1 = ROWS * CELL, y2 = -1, c1 = COLS, c2 = -1;
  for (int i = 0; i < tc->rain_released; i++) {
    const rain_block &b = tc->rain[i];
    if (!b.falling) continue;
    int col = slot(tc, tc->rebuild_pos).col + b.col;
    if (b.y < y1) y1 = b.y;
    if (b.y + CELL > y2) y2 = b.y + CELL;
    if (col < c1) c1 = col;
    if (col > c2) c2 = col;
  }
  inval_px(tc, c1 * CELL, y1, (c2 + 1) * CELL - 1, y2);
}

static void inval_frags(block_clock *tc) {
  float x1 = 1e9f, y1 = 1e9f, x2 = -1e9f, y2 = -1e9f;
  for (int i = 0; i < tc->frag_count; i++) {
    const fragment &f = tc->frags[i];
    if (f.x < x1) x1 = f.x;
    if (f.y < y1) y1 = f.y;
    if (f.x > x2) x2 = f.x;
    if (f.y > y2) y2 = f.y;
  }
  if (tc->frag_count) inval_px(tc, (int)x1 - 1, (int)y1 - 1, (int)x2 + CELL + 1, (int)y2 + CELL + 1);
}

static void inval_slot(block_clock *tc, int pos) {
  inval_cells(tc, slot(tc, pos).col, slot(tc, pos).top, BLOCK_FONT_W, BLOCK_FONT_H);
}

// ---- Well and placement ----

// True if the piece fits with its top-left at (col, row). Rows above the well are free.
static bool fits(const bool w[WELL_ROWS][COLS], const shape &s, int col, int row) {
  for (int i = 0; i < s.n; i++) {
    int x = col + s.cell[i][0], y = row + s.cell[i][1];
    if (x < 0 || x >= COLS || y >= ROWS) return false;
    if (y >= WELL_TOP && w[y - WELL_TOP][x]) return false;
  }
  return true;
}

// Grid row the piece comes to rest at when dropped in `col`, or -1 if it would stick
// out above the well.
static int drop_row(const bool w[WELL_ROWS][COLS], const shape &s, int col) {
  int row = WELL_TOP - s.h;
  if (!fits(w, s, col, row)) return -1;
  while (fits(w, s, col, row + 1)) row++;
  return row >= WELL_TOP ? row : -1;
}

static void place(bool w[WELL_ROWS][COLS], const shape &s, int col, int row) {
  for (int i = 0; i < s.n; i++) w[row + s.cell[i][1] - WELL_TOP][col + s.cell[i][0]] = true;
}

static bool row_full(const bool r[COLS]) {
  for (int x = 0; x < COLS; x++)
    if (!r[x]) return false;
  return true;
}

// Removes full rows, shifting the rows above down. Returns how many were removed.
static int remove_full_rows(bool w[WELL_ROWS][COLS]) {
  int removed = 0;
  for (int y = WELL_ROWS - 1; y >= 0; y--) {
    if (!row_full(w[y])) continue;
    memmove(&w[1][0], &w[0][0], (size_t)y * COLS * sizeof(bool));
    memset(w[0], 0, sizeof w[0]);
    removed++;
    y++;  // re-check the row that moved down into y
  }
  return removed;
}

// Index of the topmost filled row in column x (WELL_ROWS if empty).
static int column_top(const bool w[WELL_ROWS][COLS], int x) {
  int top = 0;
  while (top < WELL_ROWS && !w[top][x]) top++;
  return top;
}

static int score_drop(const bool well[WELL_ROWS][COLS], const shape &s, int col, int row) {
  bool w[WELL_ROWS][COLS];
  memcpy(w, well, sizeof w);
  place(w, s, col, row);
  int lines = remove_full_rows(w);
  int holes = 0, max_h = 0, bumps = 0, prev_h = 0;
  for (int x = 0; x < COLS; x++) {
    int top = column_top(w, x);
    int h = WELL_ROWS - top;
    if (h > max_h) max_h = h;
    if (x > 0) bumps += abs(h - prev_h);
    prev_h = h;
    for (int y = top + 1; y < WELL_ROWS; y++)
      if (!w[y][x]) holes++;
  }
  // Rewards landing low (filling the bottom rows towards a clear); penalises holes,
  // a ragged surface and height.
  const int depth = row + s.h - WELL_TOP;
  return lines * W_LINES + depth * W_DEPTH - holes * W_HOLES - bumps * W_BUMPS - max_h * W_MAX_H;
}

// Picks the best column (and rotation, unless `fixed_rot` >= 0) for `type`, limited to
// columns col_min..col_max. Returns false if nothing fits.
static bool choose_drop(const block_clock *tc, int type, int fixed_rot, int col_min, int col_max,
                        int *rot, int *col, int *row) {
  int best = -1000000, ties = 0;
  if (col_min < 0) col_min = 0;
  for (int r = 0; r < 4; r++) {
    if (fixed_rot >= 0 && r != fixed_rot) continue;
    const shape &s = shapes[type][r];
    for (int c = col_min; c <= col_max && c + s.w <= COLS; c++) {
      int land = drop_row(tc->well, s, c);
      if (land < 0) continue;
      int score = score_drop(tc->well, s, c, land);
      // Random tie-break: the n-th equal candidate replaces the pick with chance 1/n.
      if (score > best) {
        best = score;
        ties = 1;
      } else if (score < best || rand() % ++ties != 0) {
        continue;
      }
      *rot = r;
      *col = c;
      *row = land;
    }
  }
  return ties > 0;
}

static void start_flash(block_clock *tc, uint8_t rows) {
  tc->flash_rows = rows;
  tc->flash_left = FLASH_TICKS;
  inval_cells(tc, 0, WELL_TOP, COLS, WELL_ROWS);
}

static void clear_well(block_clock *tc) {
  memset(tc->well, 0, sizeof tc->well);
  inval_cells(tc, 0, WELL_TOP, COLS, WELL_ROWS);
}

// ---- Pieces ----

static void spawn(block_clock *tc, int type, int rot, int col, int row) {
  piece &p = tc->cur;
  p = {};
  p.active = true;
  p.type = type;
  p.target_rot = rot;
  p.target_col = col;
  p.land_row = row;
  // Start a few tumble steps away from the final orientation, near the target column.
  p.rot = (rot + 4 - rand() % 4) % 4;
  int from = COLS / 2 - 2;
  p.col = col + LV_CLAMP(-6, from - col, 6);
  p.y = -4 * CELL;
}

static void spawn_idle(block_clock *tc) {
  int type = rand() % PIECE_TYPES, rot, col, row;
  if (!choose_drop(tc, type, -1, 0, COLS - 1, &rot, &col, &row)) {
    // Stack has topped out: flash the whole well and start over.
    start_flash(tc, (1 << WELL_ROWS) - 1);
    return;
  }
  spawn(tc, type, rot, col, row);
}

// Starts raining the new character into slot `pos`: bottom row first, shuffled within
// each row.
// A random piece colour that no other slot is using.
static uint32_t pick_color(const block_clock *tc, int pos) {
  uint32_t free_colors[SLOT_COLOR_COUNT];
  int n = 0;
  for (int i = 0; i < SLOT_COLOR_COUNT; i++) {
    bool used = false;
    for (int j = 0; j < tc->layout->count; j++) used |= j != pos && tc->color[j] == slot_colors[i];
    if (!used) free_colors[n++] = slot_colors[i];
  }
  return n ? free_colors[rand() % n] : slot_colors[rand() % SLOT_COLOR_COUNT];
}

static void start_rain(block_clock *tc, int pos, char target) {
  tc->color[pos] = pick_color(tc, pos);
  tc->rebuild_pos = pos;
  tc->rebuild_target = target;
  tc->shown[pos] = target;
  uint8_t rows[BLOCK_FONT_H];
  glyph_rows(target, rows);
  tc->rain_count = tc->rain_released = 0;
  for (int r = BLOCK_FONT_H - 1; r >= 0; r--) {
    int first = tc->rain_count;
    for (int c = 0; c < BLOCK_FONT_W; c++) {
      if (!glyph_bit(rows[r], c)) continue;
      tc->rain[tc->rain_count++] = {(int8_t)c, (int8_t)r, (int16_t)-CELL, false, false};
    }
    for (int i = tc->rain_count - 1; i > first; i--) {
      int j = first + rand() % (i - first + 1);
      rain_block t = tc->rain[i];
      tc->rain[i] = tc->rain[j];
      tc->rain[j] = t;
    }
  }
  tc->rain_next_tick = tc->ticks;
  tc->ph = PHASE_RAIN;
}

// Takes the leftmost pending slot. A blank one rains straight in; otherwise a vertical
// bar piece is sent down through it to knock the old character out.
static void start_rebuild(block_clock *tc) {
  int pos = 0;
  while (!(tc->pending & (1 << pos))) pos++;
  tc->pending &= (uint8_t) ~(1 << pos);

  bool empty = true;
  for (int r = 0; r < BLOCK_FONT_H; r++) empty &= tc->lit[pos][r] == 0;
  if (empty) {
    start_rain(tc, pos, tc->goal[pos]);
    return;
  }

  tc->rebuild_pos = pos;
  tc->rebuild_target = tc->goal[pos];
  tc->ph = PHASE_HITTER;

  const int scol = slot(tc, pos).col;
  const bool has_well = tc->layout->well;
  int vrot = 0;
  while (shapes[P_BAR][vrot].w != 1) vrot++;
  // Aim at a random column of the character that has a lit cell (and room to land).
  int cols[BLOCK_FONT_W], n = 0;
  for (int c = 0; c < BLOCK_FONT_W; c++) {
    for (int r = 0; r < BLOCK_FONT_H; r++) {
      if (!glyph_bit(tc->lit[pos][r], c)) continue;
      int rot, col, row;
      int gc = scol + c;
      if (!has_well || choose_drop(tc, P_BAR, vrot, gc, gc, &rot, &col, &row)) cols[n++] = c;
      break;
    }
  }
  int c = n ? cols[rand() % n] : BLOCK_FONT_W / 2;
  int gc = scol + c, rot, col, row = ROWS;  // without a well it falls off the bottom
  if (has_well && !choose_drop(tc, P_BAR, vrot, gc, gc, &rot, &col, &row)) {
    clear_well(tc);
    choose_drop(tc, P_BAR, vrot, gc, gc, &rot, &col, &row);
  }
  spawn(tc, P_BAR, vrot, gc, row);
  tc->cur.hitter = true;
  int top = 0;
  while (top < BLOCK_FONT_H && !glyph_bit(tc->lit[pos][top], c)) top++;
  if (top == BLOCK_FONT_H) top = 0;
  tc->cur.hit_y = (slot(tc, pos).top + top) * CELL;
}

// The hitter reached the character: break it into fragments and start raining the new one.
static void knock_out(block_clock *tc) {
  const int pos = tc->rebuild_pos;
  const block_slot &s = slot(tc, pos);
  for (int r = 0; r < BLOCK_FONT_H; r++) {
    for (int c = 0; c < BLOCK_FONT_W; c++) {
      if (!glyph_bit(tc->lit[pos][r], c) || tc->frag_count >= MAX_FRAGMENTS) continue;
      fragment &f = tc->frags[tc->frag_count++];
      f.x = (float)((s.col + c) * CELL);
      f.y = (float)((s.top + r) * CELL);
      f.vx = (float)(rand() % 13 - 6) * 0.5f;
      f.vy = -(float)(rand() % 6) - 1.0f;
      f.color = tc->color[pos];
    }
  }
  memset(tc->lit[pos], 0, BLOCK_FONT_H);
  inval_slot(tc, pos);
  start_rain(tc, pos, tc->rebuild_target);

  piece &p = tc->cur;
  p.hit = true;
  p.hitter = false;
  if (!tc->layout->well) return;  // keeps falling off the bottom
  // Its job done, the hitter becomes an ordinary piece: steer it to a good spot nearby
  // instead of dropping a tall column straight down.
  int rot, col, row;
  if (choose_drop(tc, p.type, -1, p.col - HITTER_REACH, p.col + HITTER_REACH, &rot, &col, &row)) {
    p.target_rot = rot;
    p.target_col = col;
    p.land_row = row;
  }
}

static void lock_piece(block_clock *tc) {
  piece &p = tc->cur;
  inval_piece(tc);
  p.active = false;
  tc->spawn_wait = SPAWN_WAIT;
  if (p.land_row >= ROWS) return;  // fell off the bottom
  place(tc->well, shapes[p.type][p.rot], p.col, p.land_row);
  uint8_t full = 0;
  for (int y = 0; y < WELL_ROWS; y++)
    if (row_full(tc->well[y])) full |= (uint8_t)(1 << y);
  if (full) start_flash(tc, full);
}

static void update_piece(block_clock *tc) {
  piece &p = tc->cur;
  inval_piece(tc);
  // Hurry an ordinary piece out of the way when a character is waiting to change.
  const bool hurry = !p.hitter && tc->pending;
  const int speed = p.hitter ? HITTER_SPEED : hurry ? HURRY_SPEED : FALL_SPEED;
  for (int i = 0; i < (hurry ? HURRY_SLIDE : 1) && p.col != p.target_col; i++)
    p.col += p.col < p.target_col ? 1 : -1;
  if (p.rot != p.target_rot && (hurry || tc->ticks % ROTATE_EVERY == 0)) p.rot = (p.rot + 1) % 4;
  p.y += speed;

  if (p.hitter && !p.hit && p.y + shapes[p.type][p.rot].h * CELL >= p.hit_y) knock_out(tc);

  if (p.y >= p.land_row * CELL) {
    p.y = p.land_row * CELL;
    p.col = p.target_col;
    p.rot = p.target_rot;
    lock_piece(tc);
    return;
  }
  inval_piece(tc);
}

// ---- Rain and fragments ----

static void update_rain(block_clock *tc) {
  if (tc->ph != PHASE_RAIN) return;
  const int pos = tc->rebuild_pos;
  const block_slot &s = slot(tc, pos);
  inval_rain(tc);
  if (tc->rain_released < tc->rain_count && (int32_t)(tc->ticks - tc->rain_next_tick) >= 0) {
    tc->rain[tc->rain_released++].falling = true;
    tc->rain_next_tick = tc->ticks + tc->layout->rain_gap;
  }
  int locked = 0;
  for (int i = 0; i < tc->rain_released; i++) {
    rain_block &b = tc->rain[i];
    if (b.falling) {
      int target = (s.top + b.row) * CELL;
      b.y = (int16_t)(b.y + RAIN_SPEED);
      if (b.y >= target) {
        b.falling = false;
        b.locked = true;
        tc->lit[pos][b.row] |= (uint8_t)(1 << (BLOCK_FONT_W - 1 - b.col));
        inval_cells(tc, s.col + b.col, s.top + b.row, 1, 1);
      }
    }
    if (b.locked) locked++;
  }
  inval_rain(tc);
  if (locked == tc->rain_count) {
    tc->ph = PHASE_IDLE;
    if (tc->goal[pos] != tc->shown[pos]) tc->pending |= (uint8_t)(1 << pos);
  }
}

static void update_frags(block_clock *tc) {
  if (!tc->frag_count) return;
  inval_frags(tc);
  int n = 0;
  for (int i = 0; i < tc->frag_count; i++) {
    fragment f = tc->frags[i];
    f.vy += FRAG_GRAVITY;
    f.x += f.vx;
    f.y += f.vy;
    if (f.y < ROWS * CELL && f.x > -CELL && f.x < COLS * CELL) tc->frags[n++] = f;
  }
  tc->frag_count = n;
  inval_frags(tc);
}

static void update_flash(block_clock *tc) {
  inval_cells(tc, 0, WELL_TOP, COLS, WELL_ROWS);
  if (--tc->flash_left > 0) return;
  if (tc->flash_rows == (1 << WELL_ROWS) - 1) clear_well(tc);
  else remove_full_rows(tc->well);
  tc->flash_rows = 0;
}

static void tick(lv_timer_t *t) {
  block_clock *tc = (block_clock *)t->user_data;
  tc->ticks++;
  update_frags(tc);
  update_rain(tc);
  if (tc->flash_left) {
    update_flash(tc);
    return;
  }
  if (tc->cur.active) {
    update_piece(tc);
    return;
  }
  if (tc->ph == PHASE_RAIN) return;  // one falling thing at a time: wait for the character
  if (tc->pending) {
    start_rebuild(tc);
  } else if (!tc->layout->well) {
    // Nothing to do until a character changes.
  } else if (tc->spawn_wait > 0) {
    tc->spawn_wait--;
  } else {
    spawn_idle(tc);
  }
}

// ---- Drawing ----

struct target {
  lv_color_t *buf;
  int stride;
  int ox, oy;          // buffer origin, in object pixel coordinates
  int x0, y0, x1, y1;  // clip rectangle, in object pixel coordinates, inclusive
};

// Draws a bevelled block with a highlight dot in the middle, its top-left at object
// pixel (x, y).
static void draw_block(const target &t, int x, int y, uint32_t hex) {
  const int bx0 = LV_MAX(x, t.x0), bx1 = LV_MIN(x + BLOCK - 1, t.x1);
  const int by0 = LV_MAX(y, t.y0), by1 = LV_MIN(y + BLOCK - 1, t.y1);
  if (bx0 > bx1 || by0 > by1) return;
  const lv_color_t base = lv_color_hex(hex);
  const lv_color_t light = lv_color_mix(lv_color_white(), base, LV_OPA_40);
  const lv_color_t dark = lv_color_mix(lv_color_black(), base, LV_OPA_40);
  const lv_color_t dot = lv_color_mix(lv_color_white(), base, LV_OPA_60);
  const int dot0 = (BLOCK - DOT) / 2, dot1 = dot0 + DOT - 1;
  for (int py = by0; py <= by1; py++) {
    lv_color_t *row = t.buf + (py - t.oy) * t.stride - t.ox;
    const int dy = py - y;
    for (int px = bx0; px <= bx1; px++) {
      const int dx = px - x;
      if (dx < BEVEL || dy < BEVEL) row[px] = light;
      else if (dx >= BLOCK - BEVEL || dy >= BLOCK - BEVEL) row[px] = dark;
      else if (dx >= dot0 && dx <= dot1 && dy >= dot0 && dy <= dot1) row[px] = dot;
      else row[px] = base;
    }
  }
}

// Colour of the static (character, colon, well) cell at (col, row), 0 if empty.
static uint32_t static_cell(const block_clock *tc, int col, int row) {
  const block_layout &l = *tc->layout;
  if (l.well && row >= WELL_TOP) {
    const int wy = row - WELL_TOP;
    if (!tc->well[wy][col]) return 0;
    if ((tc->flash_rows & (1 << wy)) && (tc->flash_left / 2) % 2) return FLASH_COLOR;
    return SETTLED_COLOR;
  }
  if (col == l.colon_col) {
    const int top = l.slots[0].top;
    return tc->colon_on && (row == top + 2 || row == top + 4) ? COLON_COLOR : 0;
  }
  for (int pos = 0; pos < l.count; pos++) {
    const block_slot &s = l.slots[pos];
    const int c = col - s.col, r = row - s.top;
    if (c >= 0 && c < BLOCK_FONT_W && r >= 0 && r < BLOCK_FONT_H)
      return glyph_bit(tc->lit[pos][r], c) ? tc->color[pos] : 0;
  }
  return 0;
}

static void draw_cb(lv_event_t *e) {
  block_clock *tc = (block_clock *)lv_event_get_user_data(e);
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

  // The screen's black background is already drawn underneath; only blocks are written.
  for (int row = t.y0 / CELL; row <= t.y1 / CELL && row < ROWS; row++) {
    for (int col = t.x0 / CELL; col <= t.x1 / CELL && col < COLS; col++) {
      uint32_t c = static_cell(tc, col, row);
      if (c) draw_block(t, col * CELL, row * CELL, c);
    }
  }

  if (tc->ph == PHASE_RAIN) {
    const block_slot &s = slot(tc, tc->rebuild_pos);
    for (int i = 0; i < tc->rain_released; i++) {
      if (tc->rain[i].falling) draw_block(t, (s.col + tc->rain[i].col) * CELL, tc->rain[i].y, tc->color[tc->rebuild_pos]);
    }
  }
  const piece &p = tc->cur;
  if (p.active) {
    const shape &s = shapes[p.type][p.rot];
    for (int i = 0; i < s.n; i++)
      draw_block(t, (p.col + s.cell[i][0]) * CELL, p.y + s.cell[i][1] * CELL, piece_colors[p.type]);
  }
  for (int i = 0; i < tc->frag_count; i++)
    draw_block(t, (int)tc->frags[i].x, (int)tc->frags[i].y, tc->frags[i].color);
}

// ---- API ----

block_clock *block_clock_create(lv_obj_t *parent, const block_layout *layout) {
  if (!shapes_ready) {
    shapes_ready = true;
    init_shapes();
    srand((unsigned)time_source_now_ms());
  }
  block_clock *tc = new block_clock();
  tc->layout = layout;
  tc->colon_on = true;
  memset(tc->shown, BLANK, sizeof tc->shown);
  memset(tc->goal, BLANK, sizeof tc->goal);

  lv_obj_t *obj = lv_obj_create(parent);
  tc->obj = obj;
  lv_obj_remove_style_all(obj);
  lv_obj_set_size(obj, COLS * CELL, ROWS * CELL);
  lv_obj_set_pos(obj, 0, 0);
  lv_obj_clear_flag(obj, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_add_event_cb(obj, draw_cb, LV_EVENT_DRAW_MAIN, tc);

  tc->timer = lv_timer_create(tick, TICK_MS, tc);
  lv_timer_pause(tc->timer);
  return tc;
}

void block_clock_set_layout(block_clock *tc, const block_layout *layout) {
  tc->layout = layout;
  tc->ph = PHASE_IDLE;
  tc->pending = 0;
  tc->cur.hitter = false;
  memset(tc->shown, BLANK, sizeof tc->shown);
  memset(tc->goal, BLANK, sizeof tc->goal);
  memset(tc->lit, 0, sizeof tc->lit);
  memset(tc->color, 0, sizeof tc->color);
  lv_obj_invalidate(tc->obj);
}

void block_clock_set_text(block_clock *tc, const char *text, bool animate) {
  const int count = tc->layout->count;
  if (!animate) {
    // Drop any rebuild in progress and show the characters as they are.
    if (tc->ph == PHASE_RAIN) inval_rain(tc);
    tc->ph = PHASE_IDLE;
    tc->pending = 0;
    tc->cur.hitter = false;
    for (int i = 0; i < count; i++) {
      if (text[i] != tc->shown[i]) tc->color[i] = pick_color(tc, i);
      tc->shown[i] = tc->goal[i] = text[i];
      glyph_rows(text[i], tc->lit[i]);
      inval_slot(tc, i);
    }
    return;
  }
  for (int i = 0; i < count; i++) {
    tc->goal[i] = text[i];
    // A slot mid-rebuild is re-queued when its rain finishes, if still needed.
    if (tc->ph != PHASE_IDLE && tc->rebuild_pos == i) continue;
    if (tc->goal[i] != tc->shown[i]) tc->pending |= (uint8_t)(1 << i);
    else tc->pending &= (uint8_t) ~(1 << i);
  }
}

void block_clock_set_colon(block_clock *tc, bool on) {
  if (on == tc->colon_on) return;
  tc->colon_on = on;
  if (tc->layout->colon_col >= 0)
    inval_cells(tc, tc->layout->colon_col, tc->layout->slots[0].top, 1, BLOCK_FONT_H);
}

void block_clock_run(block_clock *tc, bool running) {
  if (running) lv_timer_resume(tc->timer);
  else lv_timer_pause(tc->timer);
}

bool block_clock_busy(const block_clock *tc) {
  return tc->ph != PHASE_IDLE || tc->pending || (tc->cur.active && tc->cur.hitter);
}
