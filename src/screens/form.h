#pragma once

#include <stdint.h>
#include "lvgl.h"

// Pieces of the text-entry screens (WiFi and MQTT config): labelled one-line fields
// above an on-screen keyboard, a show/hide toggle for passwords, and plain buttons.

// A label at (x, y) with a one-line text area to its right; together they span `w`.
// `on_focused` gets LV_EVENT_FOCUSED. Returns the text area.
lv_obj_t *form_field(lv_obj_t *scr, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                     const char *label, lv_coord_t label_w, uint32_t max_len, lv_event_cb_t on_focused);

// A square button showing an eye that toggles password masking on `pass_ta`.
lv_obj_t *form_eye_button(lv_obj_t *scr, lv_coord_t x, lv_coord_t y, lv_coord_t size, lv_obj_t *pass_ta);

// Masks (or shows) the password of an eye button's field and updates its icon.
void form_set_password_visible(lv_obj_t *eye_btn, bool visible);

lv_obj_t *form_button(lv_obj_t *scr, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                      const char *text, lv_event_cb_t cb);

// Makes `ta` the only focused field among `fields` and points the keyboard at it.
void form_focus(lv_obj_t *const *fields, int count, lv_obj_t *ta, lv_obj_t *kb);
