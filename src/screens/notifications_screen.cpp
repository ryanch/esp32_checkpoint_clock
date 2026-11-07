#include "notifications_screen.h"

#include <string.h>
#include "assets/fonts.h"
#include "core/app_state.h"
#include "core/notifications.h"
#include "screens/notification_detail_screen.h"
#include "screens/notify_ui.h"
#include "screens/ui_style.h"
#include "themes/theme.h"

// Layout for a 480x320 display: four rows on the left, page arrows in a column on the right.
#define ROW_X 14
#define ROW_Y 64
#define ROW_W 392
#define ROW_H 58
#define ROW_GAP 4
#define ICON_SIZE 38   // circle behind the 24 px icon
#define ICON_X 14
#define TEXT_X 62      // category and message, from the row's left
#define CATEGORY_Y 4
#define MESSAGE_Y 24
#define AGE_W 48       // right-aligned age column
#define AGE_MARGIN 12
#define UNREAD_DOT 6
#define UNREAD_X 4
#define NAV_X 414
#define NAV_W 52
#define ARROW_H 110

struct row {
  lv_obj_t *btn;
  lv_obj_t *unread;
  lv_obj_t *icon;
  lv_obj_t *category;
  lv_obj_t *message;
  lv_obj_t *age;
};

static row rows[NOTIFY_PER_PAGE];
static uint32_t row_ids[NOTIFY_PER_PAGE];  // shown in each row; 0 = empty row
static lv_obj_t *up_btn, *down_btn, *page_label, *empty_label;
static notify_header header;
static int page;
static bool from_timers;  // opened from Timer Selection: Back returns there, not the clock
static uint32_t drawn_revision;
static bool drawn;

// Notifications shown during this visit; Back marks them read. Ones that arrived but
// were never on screen (e.g. on page 1 while page 2 was open) stay unread.
static uint32_t seen[2 * NOTIFY_MAX];
static int seen_count;

static void note_seen(uint32_t id) {
  for (int i = 0; i < seen_count; i++) {
    if (seen[i] == id) return;
  }
  if (seen_count < (int)(sizeof seen / sizeof seen[0])) seen[seen_count++] = id;
}

static void show(lv_obj_t *obj, bool visible) {
  if (visible) lv_obj_clear_flag(obj, LV_OBJ_FLAG_HIDDEN);
  else lv_obj_add_flag(obj, LV_OBJ_FLAG_HIDDEN);
}

// Greys out an arrow with nowhere to go and makes it ignore taps.
static void set_arrow_enabled(lv_obj_t *btn, bool enabled) {
  if (enabled) {
    lv_obj_remove_local_style_prop(btn, LV_STYLE_TEXT_COLOR, 0);
    lv_obj_add_flag(btn, LV_OBJ_FLAG_CLICKABLE);
  } else {
    lv_obj_set_style_text_color(btn, lv_color_hex(theme_palette_active().dim), 0);
    lv_obj_clear_flag(btn, LV_OBJ_FLAG_CLICKABLE);
  }
}

static int page_count(void) {
  const int n = notifications_count();
  return n == 0 ? 1 : (n + NOTIFY_PER_PAGE - 1) / NOTIFY_PER_PAGE;
}

// Updates just the age labels (they change every minute without the list changing).
static void update_ages(void) {
  char buf[8];
  const int64_t now = time_source_uptime_ms();
  for (int i = 0; i < NOTIFY_PER_PAGE; i++) {
    const notification *n = row_ids[i] ? notifications_find(row_ids[i]) : NULL;
    if (!n) continue;
    format_age(now - n->received_ms, false, buf, sizeof buf);
    notify_set_text(rows[i].age, buf);
  }
}

// Redraws the rows, page indicator and arrows from the store.
static void render(void) {
  const int pages = page_count();
  if (page >= pages) page = pages - 1;  // the last page emptied (delete, or eviction)
  const int total = notifications_count();
  const lv_color_t secondary = notify_secondary_color();
  const lv_color_t highlight = ui_highlight_color();

  for (int i = 0; i < NOTIFY_PER_PAGE; i++) {
    const notification *n = notifications_at(page * NOTIFY_PER_PAGE + i);
    row &r = rows[i];
    row_ids[i] = n ? n->id : 0;
    show(r.btn, n != NULL);
    if (!n) continue;
    note_seen(n->id);
    lv_img_set_src(r.icon, notify_icon(n->icon, false));
    lv_obj_set_style_img_recolor(r.icon, notify_icon_color(n->color, highlight), 0);
    lv_label_set_text(r.category, notify_category(n->icon));
    lv_obj_set_style_text_color(r.category, n->unread ? highlight : secondary, 0);
    lv_label_set_text(r.message, n->text);
    show(r.unread, n->unread);
  }
  update_ages();

  show(empty_label, total == 0);
  show(page_label, total > 0);
  show(up_btn, total > 0);
  show(down_btn, total > 0);
  lv_label_set_text_fmt(page_label, "%d/%d", page + 1, pages);
  set_arrow_enabled(up_btn, page > 0);
  set_arrow_enabled(down_btn, page < pages - 1);
  drawn_revision = notifications_revision();
  drawn = true;
}

static void on_row(lv_event_t *e) {
  const int i = (int)(intptr_t)lv_event_get_user_data(e);
  if (row_ids[i]) notification_detail_open(row_ids[i]);
}

static void on_page(lv_event_t *e) {
  const int dir = lv_event_get_user_data(e) ? 1 : -1;
  const int next = page + dir;
  if (next < 0 || next >= page_count()) return;
  page = next;
  render();
}

static void on_back(lv_event_t *) {
  if (!app_state_post(from_timers ? EV_CLOSE_TO_TIMERS : EV_EXIT)) return;
  // Corner statuses stay on the clock face until opened or deleted, not just seen here.
  for (int i = 0; i < seen_count; i++) {
    const notification *n = notifications_find(seen[i]);
    if (n && n->corner < 0) notifications_mark_read(seen[i]);
  }
  seen_count = 0;
}

static void make_row(lv_obj_t *scr, int i) {
  row &r = rows[i];
  r.btn = ui_plain_button(scr, ROW_W, ROW_H, on_row, (void *)(intptr_t)i);
  lv_obj_set_pos(r.btn, ROW_X, ROW_Y + i * (ROW_H + ROW_GAP));

  r.unread = lv_obj_create(r.btn);
  lv_obj_remove_style_all(r.unread);
  lv_obj_set_size(r.unread, UNREAD_DOT, UNREAD_DOT);
  lv_obj_set_pos(r.unread, UNREAD_X, (ROW_H - UNREAD_DOT) / 2);
  lv_obj_set_style_radius(r.unread, LV_RADIUS_CIRCLE, 0);
  lv_obj_set_style_bg_color(r.unread, ui_highlight_color(), 0);
  lv_obj_set_style_bg_opa(r.unread, LV_OPA_COVER, 0);
  lv_obj_clear_flag(r.unread, LV_OBJ_FLAG_CLICKABLE);

  r.icon = notify_icon_circle(r.btn, ICON_X, (ROW_H - ICON_SIZE) / 2, ICON_SIZE);

  r.category = lv_label_create(r.btn);
  lv_obj_set_style_text_font(r.category, &font_oswald_15, 0);
  lv_obj_set_pos(r.category, TEXT_X, CATEGORY_Y);

  r.message = lv_label_create(r.btn);
  lv_obj_set_style_text_font(r.message, &font_oswald_20, 0);
  lv_label_set_long_mode(r.message, LV_LABEL_LONG_DOT);
  // One line high, so long text ends in "..." instead of wrapping out of the row.
  lv_obj_set_size(r.message, ROW_W - TEXT_X - AGE_W - AGE_MARGIN, lv_font_get_line_height(&font_oswald_20));
  lv_obj_set_pos(r.message, TEXT_X, MESSAGE_Y);

  r.age = lv_label_create(r.btn);
  lv_obj_set_style_text_font(r.age, &font_oswald_20, 0);
  lv_obj_set_style_text_align(r.age, LV_TEXT_ALIGN_RIGHT, 0);
  lv_obj_set_style_text_color(r.age, notify_secondary_color(), 0);
  lv_obj_set_width(r.age, AGE_W);
  lv_label_set_text(r.age, "");
  lv_obj_align(r.age, LV_ALIGN_RIGHT_MID, -AGE_MARGIN, 0);
}

static lv_obj_t *create(void) {
  lv_obj_t *scr = ui_screen_create(NULL);
  notify_header_create(scr, "Notifications", on_back, &header);
  for (int i = 0; i < NOTIFY_PER_PAGE; i++) make_row(scr, i);

  const lv_coord_t rows_h = NOTIFY_PER_PAGE * ROW_H + (NOTIFY_PER_PAGE - 1) * ROW_GAP;
  up_btn = ui_plain_arrow_button(scr, NAV_W, ARROW_H, true, on_page, NULL);
  lv_obj_set_pos(up_btn, NAV_X, ROW_Y);
  down_btn = ui_plain_arrow_button(scr, NAV_W, ARROW_H, false, on_page, (void *)1);
  lv_obj_set_pos(down_btn, NAV_X, ROW_Y + rows_h - ARROW_H);

  page_label = lv_label_create(scr);
  lv_obj_set_style_text_font(page_label, &font_oswald_20, 0);
  lv_obj_set_style_text_color(page_label, lv_color_hex(theme_palette_active().dim), 0);
  lv_obj_set_style_text_align(page_label, LV_TEXT_ALIGN_CENTER, 0);
  lv_obj_set_width(page_label, NAV_W);
  lv_label_set_text(page_label, "");
  lv_obj_set_pos(page_label, NAV_X, ROW_Y + rows_h / 2 - lv_font_get_line_height(&font_oswald_20) / 2);

  empty_label = lv_label_create(scr);
  lv_obj_set_style_text_font(empty_label, &font_oswald_30, 0);
  lv_obj_set_style_text_color(empty_label, lv_color_hex(theme_palette_active().dim), 0);
  lv_label_set_text(empty_label, "No notifications");
  lv_obj_align(empty_label, LV_ALIGN_TOP_MID, 0, ROW_Y + rows_h / 2 - lv_font_get_line_height(&font_oswald_30) / 2);
  return scr;
}

void notifications_screen_open(void) {
  const app_state from = app_state_current();
  if (from != STATE_TIME_DISPLAY && from != STATE_TIMER_SELECTION) return;
  const int prev_page = page;
  const bool prev_from_timers = from_timers;
  page = 0;  // read by enter(), which app_state_post() calls
  from_timers = from == STATE_TIMER_SELECTION;
  seen_count = 0;
  if (app_state_post(EV_OPEN_NOTIFICATIONS)) return;
  page = prev_page;
  from_timers = prev_from_timers;
}

static void enter(const clock_time_t *now) {
  // Coming back from the detail view keeps the page; the clock face opens on page 1.
  notify_header_update(&header, now, true);
  render();
}

static void leave(void) {}

// Once a second: redraws when notifications came, went or were read, else just the ages.
static void on_time(const clock_time_t *now) {
  notify_header_update(&header, now, false);
  if (!drawn || notifications_revision() != drawn_revision) render();
  else update_ages();
}

const screen_ops notifications_screen = {
  "NOTIFICATIONS",
  create,
  enter,
  leave,
  on_time,
};
