// menu.c: the menu (§7.7), opened from home's Options row (D-93). Section 1 is the
// design's menu; section 2 is prototype-only: settings that will live on the phone
// page (§8) and the data source, so every state can be reviewed on the watch. Row
// heights come from the measured text (D-91); subtitles wrap to two lines at most.
//
// In a launch (§3): step 4, from home's Options row.
// Spec: §7.7, §8; D-53, D-56, D-89, D-91, D-93.
// Owns: its window and MenuLayer while it is open (menu_push … unload).
#include "ui.h"

#include "../sync.h"
#include "../wake.h"

static Window *s_win;
static MenuLayer *s_menu;

enum { R_TRENDS, R_PAUSE, R_SYNC, R_ABOUT, R_MAIN_COUNT };
enum { P_SOURCE, P_AGE, P_ZONE, P_NIGHTS, P_RHR, P_WAKE, P_TEST, P_LAST, P_COUNT };

static time_t s_test_at;  // the test wakeup, 0 = none
static time_t s_last_at;  // the last wakeup run (D-89), 0 = none
static uint8_t s_last_outcome;

static uint16_t num_sections(MenuLayer *m, void *ctx) { return 2; }

static uint16_t num_rows(MenuLayer *m, uint16_t section, void *ctx) {
  return section == 0 ? R_MAIN_COUNT : P_COUNT;
}

// Medium, Large, ExtraLarge. PAD_B is the room below the subtitle's descenders (ui_desc),
// which the cell's edge would clip.
static const int PAD_T[3] = { 3, 1, 1 }, PAD_B[3] = { 3, 0, 1 };
#define TOGGLE_W 22  // the checkbox and its gap

static void row_text(MenuIndex *idx, const char **title, const char **sub, int *toggle);

static int16_t header_h(MenuLayer *m, uint16_t section, void *ctx) {
  return ui_line_h(TX_TITLE) + 4;
}

static int16_t cell_h(MenuLayer *m, MenuIndex *idx, void *ctx) {
  const char *title, *sub;
  int toggle;
  row_text(idx, &title, &sub, &toggle);
  int w = layer_get_bounds(menu_layer_get_layer(m)).size.w - 2 * JDV_MARGIN;
  return PAD_T[ui_size()] + ui_line_h(TX_MENU_T) + ui_height_max(sub, TX_MENU_S, w, 2) +
         ui_desc(TX_MENU_S) + PAD_B[ui_size()];
}

static int16_t sep_h(MenuLayer *m, MenuIndex *idx, void *ctx) { return 0; }

static void draw_header(GContext *ctx, const Layer *cell, uint16_t section, void *data) {
  GRect b = layer_get_bounds(cell);
  ui_rect(ctx, b, JDV_C_BG);
  ui_text(ctx, section == 0 ? "Baseline" : "Prototype", TX_TITLE, JDV_MARGIN, 0,
          b.size.w - 2 * JDV_MARGIN, GTextAlignmentLeft, JDV_C_TEXT);
}

static void row_text(MenuIndex *idx, const char **title, const char **sub, int *toggle) {
  static char buf[48];
  *toggle = -1;
  if (idx->section == 0) {
    switch (idx->row) {
      case R_TRENDS:
        *title = "Trends only"; *sub = "Show trends, hide numbers";
        *toggle = g_settings.trends_only; break;
      case R_PAUSE:
        *title = "Pause insights"; *sub = "Data is still saved";
        *toggle = g_settings.paused; break;
      case R_SYNC:
        *title = "Sync";
        sync_status_text(buf, sizeof(buf));
        *sub = buf;
        break;
      default:
        *title = "About"; *sub = "These metrics and their limits"; break;
    }
    return;
  }
  switch (idx->row) {
    case P_SOURCE:
      *title = "Data";
      *sub = g_settings.source == JDV_SRC_DEMO ? "Demo: 100 days"
           : g_settings.source == JDV_SRC_DEMO_LEARNING ? "Demo: first days" : "This watch";
      break;
    case P_AGE:
      *title = "Age group"; *sub = g_settings.age60 ? "60+" : "Under 60"; break;
    case P_ZONE:
      *title = "Steps target";
      if (g_settings.zone_fixed) {
        char z[16];
        jdv_fmt_zone(z, sizeof(z), g_settings.zone_low, g_settings.zone_high);
        snprintf(buf, sizeof(buf), "Fixed: %s", z);
        *sub = buf;
      } else {
        *sub = "Adaptive";
      }
      break;
    case P_NIGHTS:
      *title = "Hide nights"; *sub = "Weekly averages only";
      *toggle = g_settings.hide_nights; break;
    case P_WAKE:
      *title = "Daily save";
      if (g_settings.wake_on) {
        snprintf(buf, sizeof(buf), "Every day at %02d:%02d", g_settings.wake_min / 60,
                 g_settings.wake_min % 60);
        *sub = buf;
      } else {
        *sub = "Off";
      }
      *toggle = g_settings.wake_on; break;
    case P_TEST:
      *title = "Test wakeup";
      if (s_test_at) {
        struct tm *t = localtime(&s_test_at);
        snprintf(buf, sizeof(buf), "At %02d:%02d:%02d: close the app", t->tm_hour, t->tm_min, t->tm_sec);
        *sub = buf;
      } else {
        *sub = "In 90 s, then close the app";
      }
      break;
    case P_LAST:
      *title = "Last wakeup";
      if (s_last_at) {
        time_t now = time(NULL);
        struct tm *t = localtime(&now);
        int today = jdv_day_index(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
        t = localtime(&s_last_at);
        int days = today - jdv_day_index(t->tm_year + 1900, t->tm_mon + 1, t->tm_mday);
        jdv_fmt_last_wake(buf, sizeof(buf), days, t->tm_mday, t->tm_mon + 1, t->tm_hour, t->tm_min,
                          s_last_outcome);
        *sub = buf;
      } else {
        *sub = "None yet";
      }
      break;
    default:
      *title = "HR note"; *sub = "Note when higher than usual";
      *toggle = g_settings.rhr_note; break;
  }
}

static void draw_row(GContext *ctx, const Layer *cell, MenuIndex *idx, void *data) {
  GRect b = layer_get_bounds(cell);
  bool sel = menu_cell_layer_is_highlighted(cell);
  MenuIndex cur = menu_layer_get_selected_index(s_menu);
  ui_rect(ctx, b, sel ? JDV_C_ACCENT : JDV_C_BG);
  // Separator above unless this row or the one above is selected.
  bool above_sel = cur.section == idx->section && cur.row + 1 == idx->row;
  if (idx->row > 0 && !sel && !above_sel) ui_rect(ctx, GRect(0, 0, b.size.w, 1), JDV_C_BAND);

  const char *title, *sub;
  int toggle;
  row_text(idx, &title, &sub, &toggle);
  const int w = b.size.w - 2 * JDV_MARGIN, y = PAD_T[ui_size()], th = ui_line_h(TX_MENU_T);
  ui_text(ctx, title, TX_MENU_T, JDV_MARGIN, y, toggle >= 0 ? w - TOGGLE_W : w,
          GTextAlignmentLeft, JDV_C_TEXT);
  ui_para_max(ctx, sub, TX_MENU_S, JDV_MARGIN, y + th, w, 2, GTextAlignmentLeft,
              sel ? JDV_C_ON_ACCENT : JDV_C_TEXT);
  if (toggle >= 0) {  // checkbox, centred on the title's capitals
    const int x = b.size.w - JDV_MARGIN - 16, by = y + ui_caps_mid(TX_MENU_T) - 8;
    GRect box = GRect(x, by, 16, 16);
    ui_rect(ctx, box, JDV_C_BG);
    ui_outline(ctx, box, 2, JDV_C_TEXT);
    if (toggle) {
      graphics_context_set_stroke_color(ctx, JDV_C_TEXT);
      graphics_context_set_stroke_width(ctx, 3);
      graphics_draw_line(ctx, GPoint(x + 4, by + 8), GPoint(x + 7, by + 12));
      graphics_draw_line(ctx, GPoint(x + 7, by + 12), GPoint(x + 13, by + 3));
      graphics_context_set_stroke_width(ctx, 1);
    }
  }
}

static void rebuild_done(void) { home_redraw(); }

// During the build, and once more when the timelines are derived after it.
static void rebuild_progress(void) {
  home_redraw();
  detail_refresh();  // once the data is ready
}

static void select(MenuLayer *m, MenuIndex *idx, void *ctx) {
  bool rebuild = false;
  if (idx->section == 0) {
    switch (idx->row) {
      case R_TRENDS: g_settings.trends_only = !g_settings.trends_only; break;
      case R_PAUSE: g_settings.paused = !g_settings.paused; break;
      case R_ABOUT: about_push(); return;
      default: return;
    }
  } else {
    switch (idx->row) {
      case P_SOURCE:
        g_settings.source = (uint8_t)((g_settings.source + 1) % JDV_SRC_COUNT);
        rebuild = true;
        break;
      case P_AGE: g_settings.age60 = !g_settings.age60; break;
      case P_ZONE: g_settings.zone_fixed = !g_settings.zone_fixed; break;
      case P_NIGHTS: g_settings.hide_nights = !g_settings.hide_nights; break;
      case P_WAKE:
        g_settings.wake_on = !g_settings.wake_on;
        settings_save();
        sync_settings_changed();
        wake_schedule();
        s_test_at = 0;
        menu_layer_reload_data(s_menu);
        return;
      case P_TEST:
        s_test_at = wake_schedule_test();
        menu_layer_reload_data(s_menu);
        return;
      case P_LAST: return;
      default: g_settings.rhr_note = !g_settings.rhr_note; break;
    }
  }
  settings_save();
  if (rebuild) {
    model_build(rebuild_progress, rebuild_done);  // its sync sends META with the settings
  } else {
    sync_settings_changed();  // the phone's settings page shows them (§8)
    if (g_model->ready) model_resummarize();  // otherwise the build's end does it (F-28)
  }
  menu_layer_reload_data(s_menu);
}

static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  if (!wake_last(&s_last_at, &s_last_outcome)) s_last_at = 0;
  s_menu = menu_layer_create(layer_get_bounds(root));
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks){
    .get_num_sections = num_sections,
    .get_num_rows = num_rows,
    .get_header_height = header_h,
    .get_cell_height = cell_h,
    .get_separator_height = sep_h,
    .draw_header = draw_header,
    .draw_row = draw_row,
    .select_click = select,
  });
  menu_layer_set_normal_colors(s_menu, JDV_C_BG, JDV_C_TEXT);
  menu_layer_set_highlight_colors(s_menu, JDV_C_ACCENT, JDV_C_ON_ACCENT);
  menu_layer_set_click_config_onto_window(s_menu, w);
  layer_add_child(root, menu_layer_get_layer(s_menu));
}

static void unload(Window *w) {
  menu_layer_destroy(s_menu);
  s_menu = NULL;
  window_destroy(w);
  s_win = NULL;
}

void menu_redraw(void) {
  if (s_menu) menu_layer_reload_data(s_menu);
}

void menu_push(void) {
  s_win = window_create();
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .unload = unload });
  window_stack_push(s_win, true);
}
