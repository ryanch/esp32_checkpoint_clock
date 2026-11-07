#include "notify_badge.h"

#include "core/app_state.h"
#include "core/notifications.h"
#include "screens/notifications_screen.h"

#define HIT_W 120  // invisible touch target, from the top edge
#define HIT_H 64
#define DOT_SIZE 14
#define DOT_Y 10
#define DOT_RING 2  // dark ring so the dot stands out on light clock faces
#define DOT_COLOR 0xe5484d

static lv_obj_t *badge;
static uint32_t shown_revision;
static bool has_shown;

static void on_clicked(lv_event_t *) {
  notifications_screen_open();
}

void notify_badge_attach(lv_obj_t *screen) {
  badge = lv_obj_create(screen);
  lv_obj_remove_style_all(badge);
  lv_obj_set_size(badge, HIT_W, HIT_H);
  lv_obj_align(badge, LV_ALIGN_TOP_MID, 0, 0);
  lv_obj_clear_flag(badge, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_add_flag(badge, LV_OBJ_FLAG_CLICKABLE);
  lv_obj_add_event_cb(badge, on_clicked, LV_EVENT_CLICKED, NULL);

  lv_obj_t *dot = lv_obj_create(badge);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, DOT_SIZE + 2 * DOT_RING, DOT_SIZE + 2 * DOT_RING);
  lv_obj_align(dot, LV_ALIGN_TOP_MID, 0, DOT_Y - DOT_RING);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(DOT_COLOR), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_set_style_border_color(dot, lv_color_black(), 0);
  lv_obj_set_style_border_width(dot, DOT_RING, 0);
  lv_obj_clear_flag(dot, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));

  has_shown = false;
  notify_badge_refresh();
}

void notify_badge_refresh(void) {
  if (!badge) return;
  const uint32_t rev = notifications_revision();
  if (has_shown && rev == shown_revision) return;
  has_shown = true;
  shown_revision = rev;
  if (notifications_unread_count() > 0) {
    lv_obj_clear_flag(badge, LV_OBJ_FLAG_HIDDEN);
    lv_obj_move_foreground(badge);  // above anything the clock face added since
  } else {
    lv_obj_add_flag(badge, LV_OBJ_FLAG_HIDDEN);
  }
}
