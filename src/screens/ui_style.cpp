#include "ui_style.h"

#include <stdlib.h>
#include "assets/fonts.h"
#include "themes/theme.h"

// Colours come from the active theme's palette; the hinge lines only appear in the
// flip style.
#define TEXT_COLOR (theme_palette_active().text)
#define BUTTON_COLOR (theme_palette_active().button)
#define BUTTON_PRESSED_COLOR (theme_palette_active().button_pressed)
#define PANEL_COLOR (theme_palette_active().panel)
#define DIM_COLOR (theme_palette_active().dim)
#define FLIP_STYLE (theme_palette_active().flip_style)
#define HINGE_THICKNESS 3
#define BUTTON_RADIUS 6
#define X_SIZE 56
#define X_MARGIN 12
#define PANEL_RADIUS 10
#define COLON_DOT 6
#define ARROW_W 30
#define ARROW_H 16
#define ACCENT_PRESSED_LIGHTEN LV_OPA_30
#define ACCENT_DARK_TEXT 0x101010
#define ACCENT_LIGHT_LUMA 160  // 0-255; brighter accents get dark text

static lv_style_t btn_style, btn_pressed_style;
static bool styles_ready;

static void init_styles(void) {
  if (styles_ready) return;
  styles_ready = true;
  lv_style_init(&btn_style);
  lv_style_set_bg_color(&btn_style, lv_color_hex(BUTTON_COLOR));
  lv_style_set_bg_opa(&btn_style, LV_OPA_COVER);
  lv_style_set_radius(&btn_style, BUTTON_RADIUS);
  lv_style_set_text_color(&btn_style, lv_color_hex(TEXT_COLOR));
  lv_style_init(&btn_pressed_style);
  lv_style_set_bg_color(&btn_pressed_style, lv_color_hex(BUTTON_PRESSED_COLOR));
}

lv_obj_t *ui_screen_create(lv_event_cb_t on_click) {
  lv_obj_t *scr = lv_obj_create(NULL);
  lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);
  lv_obj_set_style_bg_color(scr, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(scr, LV_OPA_COVER, 0);
  if (on_click) lv_obj_add_event_cb(scr, on_click, LV_EVENT_CLICKED, NULL);
  return scr;
}

lv_coord_t ui_digit_center_shift(const lv_font_t *font) {
  // Digits sit above the line box's centre; measure the real '0' glyph and shift the label
  // so its visual centre lands on the hinge.
  lv_font_glyph_dsc_t g;
  if (!lv_font_get_glyph_dsc(font, &g, '0', 0)) return 0;
  const int baseline_y = font->line_height - font->base_line;   // from label top
  const int glyph_center_y = baseline_y - (g.ofs_y + g.box_h / 2);
  return font->line_height / 2 - glyph_center_y;
}

lv_obj_t *ui_button(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, const lv_font_t *font,
                    const char *text, lv_event_cb_t on_click, void *user_data) {
  init_styles();
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_remove_style_all(btn);
  lv_obj_add_style(btn, &btn_style, 0);
  lv_obj_add_style(btn, &btn_pressed_style, LV_STATE_PRESSED);
  lv_obj_set_size(btn, w, h);
  lv_obj_add_event_cb(btn, on_click, LV_EVENT_CLICKED, user_data);

  lv_obj_t *label = lv_label_create(btn);
  lv_obj_set_style_text_font(label, font, 0);
  lv_label_set_text(label, text);
  lv_obj_align(label, LV_ALIGN_CENTER, 0, ui_digit_center_shift(font));
  if (!FLIP_STYLE) return btn;

  // Hinge: a black line across the middle, over the glyph, like the clock's flip cards.
  lv_obj_t *hinge = lv_obj_create(btn);
  lv_obj_remove_style_all(hinge);
  lv_obj_set_size(hinge, w, HINGE_THICKNESS);
  lv_obj_set_pos(hinge, 0, h / 2 - 1);
  lv_obj_set_style_bg_color(hinge, lv_color_black(), 0);
  lv_obj_set_style_bg_opa(hinge, LV_OPA_COVER, 0);
  lv_obj_clear_flag(hinge, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  return btn;
}

void ui_button_set_text(lv_obj_t *btn, const char *text) {
  lv_label_set_text(lv_obj_get_child(btn, 0), text);
}

lv_obj_t *ui_panel(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
  lv_obj_t *panel = lv_obj_create(parent);
  lv_obj_remove_style_all(panel);
  lv_obj_set_size(panel, w, h);
  lv_obj_set_pos(panel, x, y);
  lv_obj_set_style_radius(panel, PANEL_RADIUS, 0);
  lv_obj_set_style_bg_color(panel, lv_color_hex(PANEL_COLOR), 0);
  lv_obj_set_style_bg_opa(panel, LV_OPA_COVER, 0);
  lv_obj_clear_flag(panel, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  return panel;
}

// Places an edge button on its backing panel, X_MARGIN from the screen edges it touches.
static void place_corner(lv_obj_t *parent, lv_obj_t *btn, lv_align_t align, int sx, int sy) {
  const lv_coord_t pad = X_MARGIN - 4;  // panel sits 4px from the screen corner
  lv_obj_t *panel = ui_panel(parent, 0, 0, X_SIZE + 2 * pad, X_SIZE + 2 * pad);
  lv_obj_align(panel, align, sx * (X_MARGIN - pad), sy * (X_MARGIN - pad));
  lv_obj_move_background(panel);
  lv_obj_align(btn, align, sx * X_MARGIN, sy * X_MARGIN);
}

static lv_obj_t *icon_button(lv_obj_t *parent, const lv_img_dsc_t *icon, lv_event_cb_t on_click,
                             lv_align_t align, int sx) {
  lv_obj_t *btn = ui_button(parent, X_SIZE, X_SIZE, &font_oswald_30, "", on_click, NULL);
  lv_obj_t *img = lv_img_create(btn);
  lv_img_set_src(img, icon);
  lv_obj_set_style_img_recolor(img, lv_color_hex(TEXT_COLOR), 0);
  lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
  lv_obj_center(img);
  lv_obj_move_to_index(img, 1);  // under the hinge, if any (label 0, img 1, hinge 2)
  place_corner(parent, btn, align, sx, -1);
  return btn;
}

lv_obj_t *ui_icon_button(lv_obj_t *parent, const lv_img_dsc_t *icon, lv_event_cb_t on_click, bool right) {
  return icon_button(parent, icon, on_click, right ? LV_ALIGN_BOTTOM_RIGHT : LV_ALIGN_BOTTOM_LEFT,
                     right ? -1 : 1);
}

lv_obj_t *ui_bottom_icon_button(lv_obj_t *parent, const lv_img_dsc_t *icon, lv_event_cb_t on_click) {
  return icon_button(parent, icon, on_click, LV_ALIGN_BOTTOM_MID, 0);
}

// Draws the button's triangle; user data is non-NULL for an up arrow.
static void arrow_draw_cb(lv_event_t *e) {
  lv_obj_t *btn = lv_event_get_target(e);
  const bool up = lv_event_get_user_data(e) != NULL;
  const lv_coord_t cx = (btn->coords.x1 + btn->coords.x2) / 2;
  const lv_coord_t cy = (btn->coords.y1 + btn->coords.y2) / 2;
  const lv_coord_t tip = up ? cy - ARROW_H / 2 : cy + ARROW_H / 2;
  const lv_coord_t base = up ? cy + ARROW_H / 2 : cy - ARROW_H / 2;
  lv_point_t pts[3] = {{cx, tip}, {(lv_coord_t)(cx - ARROW_W / 2), base}, {(lv_coord_t)(cx + ARROW_W / 2), base}};
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = lv_obj_get_style_text_color(btn, LV_PART_MAIN);  // follows ui_set_accent
  dsc.bg_opa = LV_OPA_COVER;
  lv_draw_triangle(lv_event_get_draw_ctx(e), &dsc, pts);
}

lv_obj_t *ui_arrow_button(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, bool up,
                          lv_event_cb_t on_click, void *user_data) {
  lv_obj_t *btn = ui_button(parent, w, h, &font_oswald_30, "", on_click, user_data);
  lv_obj_add_event_cb(btn, arrow_draw_cb, LV_EVENT_DRAW_MAIN, up ? (void *)1 : NULL);
  return btn;
}

// Draws the card's hinge after its children, so it crosses any text like on the clock.
static void card_hinge_cb(lv_event_t *e) {
  lv_obj_t *card = lv_event_get_target(e);
  lv_area_t a = card->coords;
  a.y1 += lv_obj_get_height(card) / 2 - 1;
  a.y2 = a.y1 + HINGE_THICKNESS - 1;
  lv_draw_rect_dsc_t dsc;
  lv_draw_rect_dsc_init(&dsc);
  dsc.bg_color = lv_color_black();
  dsc.bg_opa = LV_OPA_COVER;
  lv_draw_rect(lv_event_get_draw_ctx(e), &dsc, &a);
}

lv_obj_t *ui_card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h) {
  init_styles();
  lv_obj_t *card = lv_obj_create(parent);
  lv_obj_remove_style_all(card);
  lv_obj_add_style(card, &btn_style, 0);
  lv_obj_set_size(card, w, h);
  lv_obj_set_pos(card, x, y);
  lv_obj_clear_flag(card, (lv_obj_flag_t)(LV_OBJ_FLAG_CLICKABLE | LV_OBJ_FLAG_SCROLLABLE));
  if (FLIP_STYLE) lv_obj_add_event_cb(card, card_hinge_cb, LV_EVENT_DRAW_POST, NULL);
  return card;
}

lv_obj_t *ui_x_button(lv_obj_t *parent, lv_event_cb_t on_click) {
  const lv_coord_t pad = X_MARGIN - 4;  // panel sits 4px from the screen corner
  lv_obj_t *panel = ui_panel(parent, 0, 0, X_SIZE + 2 * pad, X_SIZE + 2 * pad);
  lv_obj_align(panel, LV_ALIGN_TOP_RIGHT, -(X_MARGIN - pad), X_MARGIN - pad);
  lv_obj_t *btn = ui_button(parent, X_SIZE, X_SIZE, &font_oswald_30, "X", on_click, NULL);
  lv_obj_align(btn, LV_ALIGN_TOP_RIGHT, -X_MARGIN, X_MARGIN);
  return btn;
}

static void colon_dot(lv_obj_t *parent, lv_coord_t x, lv_coord_t y) {  // x, y: dot centre
  lv_obj_t *dot = lv_obj_create(parent);
  lv_obj_remove_style_all(dot);
  lv_obj_set_size(dot, COLON_DOT, COLON_DOT);
  lv_obj_set_pos(dot, x - COLON_DOT / 2, y - COLON_DOT / 2);
  lv_obj_set_style_radius(dot, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(dot, lv_color_hex(DIM_COLOR), 0);
  lv_obj_set_style_bg_opa(dot, LV_OPA_COVER, 0);
  lv_obj_clear_flag(dot, LV_OBJ_FLAG_CLICKABLE);
}

void ui_button_set_dim(lv_obj_t *btn, bool dim) {
  lv_obj_t *label = lv_obj_get_child(btn, 0);
  // Undimmed, the label inherits the button's text colour (which an accent may change).
  if (dim) lv_obj_set_style_text_color(label, lv_color_hex(DIM_COLOR), 0);
  else lv_obj_remove_local_style_prop(label, LV_STYLE_TEXT_COLOR, 0);
}

void ui_set_accent(lv_obj_t *obj, int i) {
  const theme_palette &p = theme_palette_active();
  if (!p.accent_count) return;
  const uint32_t hex = p.accents[i % p.accent_count];
  const lv_color_t c = lv_color_hex(hex);
  lv_obj_set_style_bg_color(obj, c, 0);
  lv_obj_set_style_bg_color(obj, lv_color_mix(lv_color_white(), c, ACCENT_PRESSED_LIGHTEN), LV_STATE_PRESSED);
  const uint32_t luma = (((hex >> 16) & 0xff) * 299 + ((hex >> 8) & 0xff) * 587 + (hex & 0xff) * 114) / 1000;
  lv_obj_set_style_text_color(obj, lv_color_hex(luma > ACCENT_LIGHT_LUMA ? ACCENT_DARK_TEXT : TEXT_COLOR), 0);
}

int ui_random_accent(int avoid) {
  const int n = theme_palette_active().accent_count;
  if (n < 2) return 0;
  if (avoid < 0 || avoid >= n) return rand() % n;
  const int i = rand() % (n - 1);  // skip over `avoid`
  return i >= avoid ? i + 1 : i;
}

lv_color_t ui_control_color(void) {
  return lv_color_hex(theme_palette_active().control);
}

lv_obj_t *ui_colon(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t spacing) {
  lv_obj_t *box = lv_obj_create(parent);
  lv_obj_remove_style_all(box);
  lv_obj_set_size(box, COLON_DOT, spacing + COLON_DOT);
  lv_obj_set_pos(box, x - COLON_DOT / 2, y - spacing / 2 - COLON_DOT / 2);
  lv_obj_clear_flag(box, LV_OBJ_FLAG_CLICKABLE);
  colon_dot(box, COLON_DOT / 2, COLON_DOT / 2);
  colon_dot(box, COLON_DOT / 2, COLON_DOT / 2 + spacing);
  return box;
}

lv_obj_t *ui_plain_button(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, lv_event_cb_t on_click,
                          void *user_data) {
  init_styles();
  lv_obj_t *btn = lv_btn_create(parent);
  lv_obj_remove_style_all(btn);
  lv_obj_add_style(btn, &btn_style, 0);
  lv_obj_add_style(btn, &btn_pressed_style, LV_STATE_PRESSED);
  lv_obj_set_style_radius(btn, PANEL_RADIUS, 0);
  lv_obj_set_size(btn, w, h);
  lv_obj_clear_flag(btn, LV_OBJ_FLAG_SCROLLABLE);
  if (on_click) lv_obj_add_event_cb(btn, on_click, LV_EVENT_CLICKED, user_data);
  else lv_obj_clear_flag(btn, LV_OBJ_FLAG_CLICKABLE);
  return btn;
}

lv_obj_t *ui_plain_arrow_button(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, bool up,
                                lv_event_cb_t on_click, void *user_data) {
  lv_obj_t *btn = ui_plain_button(parent, w, h, on_click, user_data);
  lv_obj_add_event_cb(btn, arrow_draw_cb, LV_EVENT_DRAW_MAIN, up ? (void *)1 : NULL);
  return btn;
}

#define BACK_W 100
#define BACK_H 44
#define BACK_MARGIN 12
#define CHEVRON_X 20  // chevron tip, from the button's left edge
#define CHEVRON_H 14
#define CHEVRON_W 7
#define CHEVRON_LINE 3

// Draws the Back button's "<" chevron in the label colour.
static void chevron_draw_cb(lv_event_t *e) {
  lv_obj_t *btn = lv_event_get_target(e);
  const lv_coord_t x = btn->coords.x1 + CHEVRON_X;
  const lv_coord_t cy = (btn->coords.y1 + btn->coords.y2) / 2;
  lv_draw_line_dsc_t dsc;
  lv_draw_line_dsc_init(&dsc);
  dsc.color = lv_obj_get_style_text_color(btn, LV_PART_MAIN);
  dsc.width = CHEVRON_LINE;
  dsc.round_start = dsc.round_end = 1;
  const lv_point_t tip = {x, cy};
  const lv_point_t top = {(lv_coord_t)(x + CHEVRON_W), (lv_coord_t)(cy - CHEVRON_H / 2)};
  const lv_point_t bottom = {(lv_coord_t)(x + CHEVRON_W), (lv_coord_t)(cy + CHEVRON_H / 2)};
  lv_draw_line(lv_event_get_draw_ctx(e), &dsc, &top, &tip);
  lv_draw_line(lv_event_get_draw_ctx(e), &dsc, &tip, &bottom);
}

// No hinge: across a word it would read as a strikethrough.
lv_obj_t *ui_back_button(lv_obj_t *parent, lv_event_cb_t on_click) {
  lv_obj_t *btn = ui_plain_button(parent, BACK_W, BACK_H, on_click, NULL);
  lv_obj_set_pos(btn, BACK_MARGIN, BACK_MARGIN - 2);
  lv_obj_t *label = lv_label_create(btn);
  lv_obj_set_style_text_font(label, &font_oswald_20, 0);
  lv_label_set_text(label, "Back");
  lv_obj_align(label, LV_ALIGN_CENTER, CHEVRON_W + 2, 0);
  lv_obj_add_event_cb(btn, chevron_draw_cb, LV_EVENT_DRAW_MAIN, NULL);
  return btn;
}

#define HIGHLIGHT_DEFAULT 0x2dd4bf  // teal
#define HIGHLIGHT_MIN_CONTRAST 60   // luma difference from the card face, 0-255

static uint32_t luma(uint32_t hex) {
  return (((hex >> 16) & 0xff) * 299 + ((hex >> 8) & 0xff) * 587 + (hex & 0xff) * 114) / 1000;
}

lv_color_t ui_highlight_color(void) {
  const theme_palette &p = theme_palette_active();
  const uint32_t h = p.accent_count ? p.accents[0] : HIGHLIGHT_DEFAULT;
  // Too close to the card face to read (e.g. teal on the blocks theme's steel blue): use the text colour.
  const int diff = (int)luma(h) - (int)luma(p.button);
  return lv_color_hex(diff >= HIGHLIGHT_MIN_CONTRAST || diff <= -HIGHLIGHT_MIN_CONTRAST ? h : p.text);
}
