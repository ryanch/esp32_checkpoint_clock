#include "notify_badge.h"

#include <string.h>
#include "assets/fonts.h"
#include "core/app_state.h"
#include "core/notifications.h"
#include "screens/notification_detail_screen.h"
#include "screens/notifications_screen.h"

#define HIT_W 120  // invisible touch target, from the top edge
#define HIT_H 64
#define DOT_SIZE 14
#define DOT_Y 10
#define DOT_RING 2  // dark ring so the dot stands out on light clock faces
#define DOT_COLOR 0xe5484d

// Corner icons: a black box around the 48 px icon, inset from the screen corner. The
// (invisible) touch target reaches from the screen corner to CORNER_HIT on each side, and
// the label chip sits at its inner corner, overhanging the box a little.
#define CORNER_COUNT 4
#define CORNER_BOX 64
#define CORNER_INSET 6
#define CORNER_HIT (CORNER_BOX + 2 * CORNER_INSET)
#define CORNER_RADIUS 12
#define CHIP_RADIUS 4
#define CHIP_PAD_X 5
#define CHIP_MIN_W 20

struct corner_ui {
  lv_obj_t *hit;
  lv_obj_t *icon;
  lv_obj_t *chip;
  uint32_t id;  // notification shown; 0 = none
};

static lv_obj_t *badge;
static corner_ui corners[CORNER_COUNT];
static uint32_t shown_revision;
static bool has_shown;

// Screen corner for 0 TL, 1 TR, 2 BR, 3 BL, and the opposite (inner) one for the chip.
static const lv_align_t corner_align[CORNER_COUNT] = {
  LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT, LV_ALIGN_BOTTOM_RIGHT, LV_ALIGN_BOTTOM_LEFT,
};
static const lv_align_t chip_align[CORNER_COUNT] = {
  LV_ALIGN_BOTTOM_RIGHT, LV_ALIGN_BOTTOM_LEFT, LV_ALIGN_TOP_LEFT, LV_ALIGN_TOP_RIGHT,
};

static void on_clicked(lv_event_t *) {
  notifications_screen_open();
}

static void on_corner(lv_event_t *e) {
  const corner_ui &c = corners[(int)(intptr_t)lv_event_get_user_data(e)];
  if (c.id) notification_detail_open(c.id);
}

static void show(lv_obj_t *obj, bool visible) {
  if (visible) lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

static lv_obj_t *plain_obj(lv_obj_t *parent) {
  lv_obj_t *o = lv_obj_create(parent);
  lv_obj_remove_style_all(o);
  lv_obj_clear_flag(o, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  return o;
}

static void make_corner(lv_obj_t *screen, int i) {
  corner_ui &c = corners[i];
  c.hit = plain_obj(screen);
  lv_obj_set_size(c.hit, CORNER_HIT, CORNER_HIT);
  lv_obj_align(c.hit, corner_align[i], 0, 0);
  lv_obj_add_flag(c.hit, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(c.hit, on_corner, LV_EVENT_CLICKED, (void *)(intptr_t)i);

  lv_obj_t *box = plain_obj(c.hit);
  lv_obj_set_size(box, CORNER_BOX, CORNER_BOX);
  // Inset from the screen edges, i.e. shifted towards the screen's middle.
  const bool left = i == 0 || i == 3, top = i < 2;
  lv_obj_align(box, corner_align[i], left ? CORNER_INSET : -CORNER_INSET, top ? CORNER_INSET : -CORNER_INSET);
  lv_obj_set_style_radius(box, CORNER_RADIUS, 0);
  lv_obj_set_style_bg_color(box, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(box, LV_OPA_COVER, 0);

  c.icon = lv_img_create(box);
  lv_obj_set_style_img_recolor(c.icon, lv_color_white(), 0);
  lv_obj_set_style_img_recolor_opa(c.icon, LV_OPA_COVER, 0);
  lv_obj_center(c.icon);

  c.chip = lv_label_create(c.hit);
  lv_obj_set_style_text_font(c.chip, &font_oswald_15, 0);
  lv_obj_set_style_text_color(c.chip, lv_color_black(), 0);
  lv_obj_set_style_text_align(c.chip, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_style_bg_color(c.chip, lv_color_white(), 0);
  lv_obj_set_style_bg_opa(c.chip, LV_OPA_COVER, 0);
  lv_obj_set_style_radius(c.chip, CHIP_RADIUS, 0);
  lv_obj_set_style_pad_hor(c.chip, CHIP_PAD_X, 0);
  lv_obj_set_style_min_width(c.chip, CHIP_MIN_W, 0);
  lv_label_set_text(c.chip, "");
  lv_obj_align(c.chip, chip_align[i], 0, 0);

  c.id = 0;
  show(c.hit, false);
}

void notify_badge_attach(lv_obj_t *screen) {
  badge = lv_obj_create(screen);
  lv_obj_remove_style_all(badge);
  lv_obj_set_size(badge, HIT_W, HIT_H);
  lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 0);
  lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(badge, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(badge, on_clicked, LV_EVENT_CLICKED, NULL);

  lv_obj_t *dot = plain_obj(badge);
  lv_obj_set_size(dot, DOT_SIZE + 2 * DOT_RING, DOT_SIZE + 2 * DOT_RING);
  lv_obj_align(dot, LV_ALIGN_TOP_MID, 0, DOT_Y - DOT_RING);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(DOT_COLOR), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(dot, lv_color_black(), 0);
  lv_obj_set_style_border_width(dot, DOT_RING, 0);

  for (int i = 0; i < CORNER_COUNT; i++) make_corner(screen, i);

  has_shown = false;
  notify_badge_refresh();
}

static void refresh_corner(int i) {
  corner_ui &c = corners[i];
  const notification *n = notifications_corner(i);
  c.id = n ? n->id : 0;
  show(c.hit, n != NULL);
  if (!n) return;
  lv_img_set_src(c.icon, notify_icon(n->icon, true));
  lv_obj_set_style_img_recolor(c.icon, notify_icon_color(n->color, lv_color_white()), 0);
  if (strcmp(lv_label_get_text(c.chip), n->label) != 0) lv_label_set_text(c.chip, n->label);
  show(c.chip, n->label[0] != 0);
}

// The dot and corners must stay the screen's topmost children, but clock faces reorder
// theirs (a flip card moves to the front while it flips). Restacks only when something
// got above them, and like flip_card suppresses the full-screen invalidation that
// reordering causes, redrawing just the overlay instead.
static void keep_on_top(void) {
  lv_obj_t *overlay[1 + CORNER_COUNT] = {badge};
  for (int i = 0; i < CORNER_COUNT; i++) overlay[1 + i] = corners[i].hit;
  const int n = 1 + CORNER_COUNT;
  lv_obj_t *parent = lv_obj_get_parent(badge);
  const int first = (int)lv_obj_get_child_cnt(parent) - n;
  bool stacked = first >= 0;
  for (int i = 0; stacked && i < n; i++) stacked = lv_obj_get_index(overlay[i]) >= first;
  if (stacked) return;
  lv_disp_t *disp = lv_obj_get_disp(badge);
  lv_disp_enable_invalidation(disp, false);
  for (int i = 0; i < n; i++) lv_obj_move_foreground(overlay[i]);
  lv_disp_enable_invalidation(disp, true);
  for (int i = 0; i < n; i++) {
    if (!lv_obj_has_flag(overlay[i], LV_OBJ_FLAG_HIDDEN)) lv_obj_invalidate(overlay[i]);
  }
}

void notify_badge_refresh(void) {
  if (!badge) return;
  const uint32_t rev = notifications_revision();
  if (!has_shown || rev != shown_revision) {
    has_shown = true;
    shown_revision = rev;
    show(badge, notifications_unread_plain_count() > 0);
    for (int i = 0; i < CORNER_COUNT; i++) refresh_corner(i);
  }
  keep_on_top();
}
