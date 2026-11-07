#include "form.h"

#include "assets/icons.h"

lv_obj_t *form_field(lv_obj_t *scr, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                     const char *label, lv_coord_t label_w, uint32_t max_len, lv_event_cb_t on_focused) {
  lv_obj_t *l = lv_label_create(scr);
  lv_label_set_text(l, label);
  lv_obj_set_pos(l, x, y + (h - lv_font_get_line_height(LV_FONT_DEFAULT)) / 2);

  lv_obj_t *ta = lv_textarea_create(scr);
  lv_textarea_set_one_line(ta, true);
  lv_textarea_set_max_length(ta, max_len);
  lv_obj_set_size(ta, w - label_w, h);
  lv_obj_set_pos(ta, x + label_w, y);
  lv_obj_add_event_cb(ta, on_focused, LV_EVENT_FOCUSED, NULL);
  return ta;
}

static lv_obj_t *eye_field(lv_obj_t *eye_btn) {
  return (lv_obj_t *)lv_obj_get_user_data(eye_btn);
}

void form_set_password_visible(lv_obj_t *eye_btn, bool visible) {
  lv_textarea_set_password_mode(eye_field(eye_btn), !visible);
  lv_img_set_src(lv_obj_get_child(eye_btn, 0), visible ? &icon_eye_off : &icon_eye);
}

static void on_toggle(lv_event_t *e) {
  lv_obj_t *btn = lv_event_get_current_target(e);
  form_set_password_visible(btn, lv_textarea_get_password_mode(eye_field(btn)));
}

lv_obj_t *form_eye_button(lv_obj_t *scr, lv_coord_t x, lv_coord_t y, lv_coord_t size, lv_obj_t *pass_ta) {
  lv_obj_t *btn = lv_btn_create(scr);
  lv_obj_set_size(btn, size, size);
  lv_obj_set_pos(btn, x, y);
  lv_obj_set_style_pad_all(btn, 0, 0);
  lv_obj_set_user_data(btn, pass_ta);
  lv_obj_add_event_cb(btn, on_toggle, LV_EVENT_CLICKED, NULL);
  lv_obj_t *img = lv_img_create(btn);
  lv_obj_set_style_img_recolor(img, lv_color_white(), 0);
  lv_obj_set_style_img_recolor_opa(img, LV_OPA_COVER, 0);
  lv_obj_center(img);
  form_set_password_visible(btn, false);
  return btn;
}

lv_obj_t *form_button(lv_obj_t *scr, lv_coord_t x, lv_coord_t y, lv_coord_t w, lv_coord_t h,
                      const char *text, lv_event_cb_t cb) {
  lv_obj_t *btn = lv_btn_create(scr);
  lv_obj_set_size(btn, w, h);
  lv_obj_set_pos(btn, x, y);
  lv_obj_add_event_cb(btn, cb, LV_EVENT_CLICKED, NULL);
  lv_obj_t *l = lv_label_create(btn);
  lv_label_set_text(l, text);
  lv_obj_center(l);
  return btn;
}

void form_focus(lv_obj_t *const *fields, int count, lv_obj_t *ta, lv_obj_t *kb) {
  for (int i = 0; i < count; i++) {
    if (fields[i] != ta) lv_obj_clear_state(fields[i], LV_STATE_FOCUSED);
  }
  lv_obj_add_state(ta, LV_STATE_FOCUSED);
  lv_keyboard_set_textarea(kb, ta);
}
