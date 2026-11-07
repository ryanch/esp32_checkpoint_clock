#include "notify_ui.h"

#include <string.h>
#include "assets/fonts.h"
#include "core/time_format.h"
#include "screens/ui_style.h"
#include "themes/theme.h"

#define HEADER_CY 32  // vertical centre of the header row (the Back button's centre)
#define TITLE_X 126
#define CLOCK_MARGIN 14
#define SECONDARY_MIX LV_OPA_60  // text colour blended this far towards the card face
#define CIRCLE_MIX LV_OPA_10     // circle: the card face, this much towards the text colour

static lv_color_t text_color(void) {
  return lv_color_hex(theme_palette_active().text);
}

static lv_color_t button_color(void) {
  return lv_color_hex(theme_palette_active().button);
}

lv_color_t notify_secondary_color(void) {
  return lv_color_mix(text_color(), button_color(), SECONDARY_MIX);
}

void notify_header_create(lv_obj_t *scr, const char *title, lv_event_cb_t on_back, notify_header *h) {
  ui_back_button(scr, on_back);
  const lv_coord_t line = lv_font_get_line_height(&font_oswald_20);
  if (title) {
    lv_obj_t *t = lv_label_create(scr);
    lv_obj_set_style_text_font(t, &font_oswald_20, 0);
    lv_obj_set_style_text_color(t, text_color(), 0);
    lv_label_set_text(t, title);
    lv_obj_set_pos(t, TITLE_X, HEADER_CY - line / 2);
  }
  h->clock = lv_label_create(scr);
  lv_obj_set_style_text_font(h->clock, &font_oswald_20, 0);
  lv_obj_set_style_text_color(h->clock, lv_color_hex(theme_palette_active().dim), 0);
  lv_label_set_text(h->clock, "");
  lv_obj_align(h->clock, LV_ALIGN_TOP_RIGHT, -CLOCK_MARGIN, HEADER_CY - line / 2);
  h->shown_min = -1;
}

void notify_header_update(notify_header *h, const clock_time_t *now, bool force) {
  const int m = now->hour * 60 + now->min;
  if (!force && m == h->shown_min) return;
  h->shown_min = m;
  char buf[16];
  format_clock(now->hour, now->min, buf, sizeof buf);
  notify_set_text(h->clock, buf);
}

lv_obj_t *notify_icon_circle(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t size) {
  lv_obj_t *c = lv_obj_create(parent);
  lv_obj_remove_style_all(c);
  lv_obj_set_size(c, size, size);
  lv_obj_set_pos(c, x, y);
  lv_obj_set_style_radius(c, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(c, lv_color_mix(text_color(), button_color(), CIRCLE_MIX), 0);
  lv_obj_set_style_bg_opa(c, LV_OPA_COVER, 0);
  lv_obj_clear_flag(c, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  lv_obj_t *img = lv_img_create(c);
  lv_obj_set_style_img_recolor(img, ui_highlight_color(), 0);
  lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
  lv_obj_center(img);
  return img;
}

void notify_set_text(lv_obj_t *label, const char *text) {
  if (strcmp(lv_label_get_text(label), text) != 0) lv_label_set_text(label, text);
}
