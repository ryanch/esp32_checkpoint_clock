#pragma once

#include "lvgl.h"

// Shared look for all screens: black background, card buttons in the active theme's
// palette (hinged like flip cards in the flip style), Oswald text.

// A black, non-scrolling screen. `on_click` (optional) receives LV_EVENT_CLICKED on
// the screen background.
lv_obj_t *ui_screen_create(lv_event_cb_t on_click);

// A flip-card-style button (card face, black hinge line) with a centred label (the label is the button's child 0).
lv_obj_t *ui_button(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, const lv_font_t *font,
                    const char *text, lv_event_cb_t on_click, void *user_data);

// Vertical offset for a LV_ALIGN_CENTER label in `font` so its digits are visually
// centred (on a card's hinge).
lv_coord_t ui_digit_center_shift(const lv_font_t *font);

// Sets the text of a button made with ui_button().
void ui_button_set_text(lv_obj_t *btn, const char *text);

// Dims (or restores) a button's label to the colon-dot grey.
void ui_button_set_dim(lv_obj_t *btn, bool dim);

// A subtle rounded backing rectangle (halfway between the black background and the card face).
lv_obj_t *ui_panel(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h);

// The "X" close button in the top-right corner, on a ui_panel.
lv_obj_t *ui_x_button(lv_obj_t *parent, lv_event_cb_t on_click);

// An X-sized button in the bottom-left (or, with `right`, bottom-right) corner, on a
// ui_panel, showing an A8 `icon` recoloured to the text colour.
lv_obj_t *ui_icon_button(lv_obj_t *parent, const lv_img_dsc_t *icon, lv_event_cb_t on_click,
                         bool right = false);

// The same button centred along the bottom edge.
lv_obj_t *ui_bottom_icon_button(lv_obj_t *parent, const lv_img_dsc_t *icon, lv_event_cb_t on_click);

// A flip-card button showing an up or down triangle.
lv_obj_t *ui_arrow_button(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, bool up,
                          lv_event_cb_t on_click, void *user_data);

// A plain (non-clickable) flip-card face for laying out other widgets on. Its hinge
// line is drawn over the children.
lv_obj_t *ui_card(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h);

// Colour of buttons inset into a card face.
lv_color_t ui_control_color(void);

// Colours a button or card with the active palette's accent `i` (wrapping), with a
// lighter pressed state and dark text on light colours. Does nothing in a palette without
// accents.
void ui_set_accent(lv_obj_t *obj, int i);

// A random accent index other than `avoid` (pass -1 for any). 0 without accents.
int ui_random_accent(int avoid);

// Two grey colon dots centred on (x, y), `spacing` apart vertically.
lv_obj_t *ui_colon(lv_obj_t *parent, lv_coord_t x, lv_coord_t y, lv_coord_t spacing);

// A plain button with the card-face look but no hinge line and no label, for rows and
// cards that hold several lines of text (a hinge would cut through them).
lv_obj_t *ui_plain_button(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, lv_event_cb_t on_click,
                          void *user_data);

// ui_arrow_button without the hinge line, matching ui_plain_button.
lv_obj_t *ui_plain_arrow_button(lv_obj_t *parent, lv_coord_t w, lv_coord_t h, bool up,
                                lv_event_cb_t on_click, void *user_data);

// A "< Back" button in the top-left corner.
lv_obj_t *ui_back_button(lv_obj_t *parent, lv_event_cb_t on_click);

// Highlight colour for icons and labels: the palette's first accent, or teal for themes
// without accents.
lv_color_t ui_highlight_color(void);
