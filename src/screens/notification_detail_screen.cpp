#include "notification_detail_screen.h"

#include <ctype.h>
#include <stdio.h>
#include "assets/fonts.h"
#include "core/app_state.h"
#include "core/notifications.h"
#include "screens/notify_ui.h"
#include "screens/ui_style.h"

// Layout for a 480x320 display: header, the message card, the Delete button.
#define CARD_X 14
#define CARD_Y 62
#define CARD_W 452
#define CARD_H 184
#define CARD_PAD 16
#define ICON_SIZE 64     // circle behind the 48 px icon
#define TEXT_X (CARD_PAD + ICON_SIZE + 18)
#define TEXT_W (CARD_W - TEXT_X - CARD_PAD)
#define CATEGORY_Y 12
#define BODY_Y 34
#define BODY_LINE_SPACE (-6)  // Oswald's line height is generous
#define FOOTER_GAP 6          // between the footer and the card's bottom edge
#define DELETE_Y 254
#define DELETE_H 54
#define DELETE_BORDER 2
#define DELETE_FILL 0x2a1215
#define DELETE_PRESSED 0x4a1a1e
#define DELETE_RED 0xe5534b
#define DELETE_TEXT 0xf2777a
#define DELETE_ICON_GAP 10

static uint32_t selected;  // id of the notification shown
static bool from_clock;    // opened from a corner icon: closing goes back to the clock
static lv_obj_t *icon, *category, *body, *footer;
static notify_header header;
static int footer_min = -1;  // age in minutes the footer shows

bool notification_detail_open(uint32_t id) {
  const uint32_t prev = selected;
  const bool prev_from_clock = from_clock;
  selected = id;  // read by enter(), which app_state_post() calls
  from_clock = app_state_current() == STATE_TIME_DISPLAY;
  if (app_state_post(EV_OPEN_NOTIFICATION)) return true;
  selected = prev;
  from_clock = prev_from_clock;
  return false;
}

// Back to wherever this was opened from: the list, or the clock face.
static void close_screen(void) {
  app_state_post(from_clock ? EV_CLOSE_TO_CLOCK : EV_EXIT);
}

static void on_back(lv_event_t *) {
  close_screen();
}

static void on_delete(lv_event_t *) {
  notifications_remove(selected);
  close_screen();  // if refused (mid-transition), on_time() leaves once it's gone
}

// The footer: "Received 9:39 PM - 2 min ago". Only redrawn when the age changes.
static void update_footer(const notification *n, bool force) {
  const int64_t age = time_source_uptime_ms() - n->received_ms;
  const int min = (int)(age / 60000);
  if (!force && min == footer_min) return;
  footer_min = min;
  char when[16], ago[24];
  notification_received_clock(n, when, sizeof when);
  format_age(age, true, ago, sizeof ago);
  lv_label_set_text_fmt(footer, "Received %s - %s", when, ago);
}

// Body text in the big font if it fits above the footer, else the smaller one.
static void set_body(const char *text) {
  const lv_coord_t max_h = CARD_H - FOOTER_GAP - lv_font_get_line_height(&font_oswald_15) - BODY_Y - 4;
  lv_obj_set_style_text_font(body, &font_oswald_26, 0);
  lv_label_set_text(body, text);
  lv_obj_update_layout(body);
  if (lv_obj_get_height(body) > max_h) lv_obj_set_style_text_font(body, &font_oswald_20, 0);
}

static void show(const notification *n) {
  lv_img_set_src(icon, notify_icon(n->icon, true));
  lv_obj_set_style_img_recolor(icon, notify_icon_color(n->color, ui_highlight_color()), 0);
  char cat[16];
  snprintf(cat, sizeof cat, "%s", notify_category(n->icon));
  for (char *c = cat; *c; c++) *c = (char)toupper((unsigned char)*c);
  lv_label_set_text(category, cat);
  set_body(n->text);
  update_footer(n, true);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(NULL);
  notify_header_create(scr, NULL, on_back, &header);

  lv_obj_t *card = ui_plain_button(scr, CARD_W, CARD_H, NULL, NULL);
  lv_obj_set_pos(card, CARD_X, CARD_Y);
  icon = notify_icon_circle(card, CARD_PAD, CARD_PAD, ICON_SIZE);

  category = lv_label_create(card);
  lv_obj_set_style_text_font(category, &font_oswald_15, 0);
  lv_obj_set_style_text_color(category, ui_highlight_color(), 0);
  lv_obj_set_style_text_letter_space(category, 1, 0);
  lv_obj_set_pos(category, TEXT_X, CATEGORY_Y);

  body = lv_label_create(card);
  lv_label_set_long_mode(body, LV_LABEL_LONG_WRAP);
  lv_obj_set_width(body, TEXT_W);
  lv_obj_set_style_text_line_space(body, BODY_LINE_SPACE, 0);
  lv_obj_set_pos(body, TEXT_X, BODY_Y);

  footer = lv_label_create(card);
  lv_obj_set_style_text_font(footer, &font_oswald_15, 0);
  lv_obj_set_style_text_color(footer, notify_secondary_color(), 0);
  lv_obj_set_pos(footer, TEXT_X, CARD_H - FOOTER_GAP - lv_font_get_line_height(&font_oswald_15));

  lv_obj_t *del = ui_plain_button(scr, CARD_W, DELETE_H, on_delete, NULL);
  lv_obj_set_pos(del, CARD_X, DELETE_Y);
  lv_obj_set_style_bg_color(del, lv_color_hex(DELETE_FILL), 0);
  lv_obj_set_style_bg_color(del, lv_color_hex(DELETE_PRESSED), LV_STATE_PRESSED);
  lv_obj_set_style_border_color(del, lv_color_hex(DELETE_RED), 0);
  lv_obj_set_style_border_width(del, DELETE_BORDER, 0);
  lv_obj_set_style_text_color(del, lv_color_hex(DELETE_TEXT), 0);
  lv_obj_set_flex_flow(del, LV_FLEX_FLOW_ROW);
  lv_obj_set_flex_align(del, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER, LV_FLEX_ALIGN_CENTER);
  lv_obj_set_style_pad_column(del, DELETE_ICON_GAP, 0);
  lv_obj_t *trash = lv_label_create(del);
  lv_obj_set_style_text_font(trash, &lv_font_montserrat_14, 0);
  lv_label_set_text(trash, LV_SYMBOL_TRASH);
  lv_obj_t *label = lv_label_create(del);
  lv_obj_set_style_text_font(label, &font_oswald_20, 0);
  lv_label_set_text(label, "Delete");
  return scr;
}

static void enter(const clock_time_t *now) {
  notify_header_update(&header, now, true);
  const notification *n = notifications_find(selected);
  if (!n) {  // gone already; on_time() goes back to the list
    lv_img_set_src(icon, notify_icon(0, true));
    lv_obj_set_style_img_recolor(icon, ui_highlight_color(), 0);
    lv_label_set_text(category, "");
    set_body("This notification was removed.");
    lv_label_set_text(footer, "");
    return;
  }
  notifications_mark_read(selected);
  show(n);
}

static void leave(void) {}

static void on_time(const clock_time_t *now) {
  notify_header_update(&header, now, false);
  const notification *n = notifications_find(selected);
  if (!n) {  // deleted, or pushed out by newer notifications while open
    close_screen();
    return;
  }
  update_footer(n, false);
}

const screen_ops notification_detail_screen = {
  "NOTIFICATION_DETAIL",
  create,
  enter,
  leave,
  on_time,
};
