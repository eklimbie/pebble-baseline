// home.c: "Last 7 days" (§7.2) and the states of §7.8–§7.9.
#include "ui.h"

static Window *s_win;
static Layer *s_layer;
static int s_sel;

static void draw_centered_message(GContext *ctx, const char *title, const char *body,
                                  const char *hint, bool pause_icon) {
  // Measure, then centre the column vertically (mockup "Insights paused").
  const int w = 200 - 32;
  GSize tb = graphics_text_layout_get_content_size(title, ui_font(F24B), GRect(0, 0, w, 228),
                                                   GTextOverflowModeWordWrap, GTextAlignmentCenter);
  GSize bb = graphics_text_layout_get_content_size(body, ui_font(F18), GRect(0, 0, w, 228),
                                                   GTextOverflowModeWordWrap, GTextAlignmentCenter);
  int icon_h = pause_icon ? 28 + 6 : 0;
  int hint_h = hint ? 12 + 15 : 0;
  int total = icon_h + tb.h + 4 + bb.h + hint_h;
  int y = (228 - total) / 2;
  if (pause_icon) {
    ui_rect(ctx, GRect(100 - 8, y + 4, 5, 20), JDV_C_SECONDARY);
    ui_rect(ctx, GRect(100 + 3, y + 4, 5, 20), JDV_C_SECONDARY);
    y += icon_h;
  }
  graphics_context_set_text_color(ctx, JDV_C_TEXT);
  graphics_draw_text(ctx, title, ui_font(F24B), GRect(16, y - 4, w, tb.h + 4),
                     GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  y += tb.h + 4;
  graphics_draw_text(ctx, body, ui_font(F18), GRect(16, y - 3, w, bb.h + 4),
                     GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  y += bb.h + 12;
  if (hint) {
    graphics_context_set_text_color(ctx, JDV_C_SECONDARY);
    graphics_draw_text(ctx, hint, ui_font(F14), GRect(16, y, w, 20),
                       GTextOverflowModeTrailingEllipsis, GTextAlignmentCenter, NULL);
  }
}

static void draw_loading(GContext *ctx) {
  ui_text(ctx, "Reading your data…", F18B, 0, 92, 200, GTextAlignmentCenter, JDV_C_TEXT);
  int total = g_model->total > 0 ? g_model->total : 1;
  int w = 120 * g_model->progress / total;
  ui_outline(ctx, GRect(40, 120, 120, 6), 1, JDV_C_TEXT);
  ui_rect(ctx, GRect(41, 121, w > 118 ? 118 : w, 4), JDV_C_ACCENT);
}

static void draw_rows(GContext *ctx) {
  const JdvSummary *s = &g_model->sum;
  char right[24];
  jdv_home_header(s, right, sizeof(right));
  ui_header(ctx, "Last 7 days", right);

  for (int i = 0; i < JDV_METRIC_COUNT; i++) {
    int top = JDV_HEADER_H + i * JDV_ROW_H;
    bool sel = i == s_sel;
    if (sel) ui_rect(ctx, GRect(0, top, 200, JDV_ROW_H), JDV_C_ACCENT);
    else if (i > 0 && i - 1 != s_sel) ui_rect(ctx, GRect(0, top, 200, 1), JDV_C_BAND);

    JdvHomeRow r;
    jdv_home_row(s, (JdvMetric)i, g_settings.trends_only, &r);
    GColor line1 = sel ? JDV_C_ON_ACCENT : JDV_C_SECONDARY;
    ui_text(ctx, r.label, F14, JDV_MARGIN, top + 4, 90, GTextAlignmentLeft, line1);
    if (r.qualifier[0]) {
      ui_text(ctx, r.qualifier, F14, 60, top + 4, 200 - 60 - JDV_MARGIN, GTextAlignmentRight, line1);
    }
    GColor value = sel ? JDV_C_ON_ACCENT : JDV_C_TEXT;
    ui_text(ctx, r.value, r.value_words ? F18B : F24B, JDV_MARGIN, top + (r.value_words ? 21 : 19),
            200 - 2 * JDV_MARGIN, GTextAlignmentLeft, value);
  }
}

static void update(Layer *layer, GContext *ctx) {
  ui_rect(ctx, layer_get_bounds(layer), JDV_C_BG);
  if (!g_model->ready) {
    draw_loading(ctx);
  } else if (!g_model->health_ok) {
    draw_centered_message(ctx, "Pebble Health is off",
                          "Turn on Pebble Health in the Pebble app to use Joie de vivre.",
                          "Hold Select for the menu", false);
  } else if (g_settings.paused) {
    draw_centered_message(ctx, "Insights paused", "Your data is still being saved.",
                          "Hold Select for the menu", true);
  } else {
    draw_rows(ctx);
  }
}

static bool rows_active(void) {
  return g_model->ready && g_model->health_ok && !g_settings.paused;
}

static void up_click(ClickRecognizerRef r, void *ctx) {
  if (rows_active() && s_sel > 0) { s_sel--; layer_mark_dirty(s_layer); }
}

static void down_click(ClickRecognizerRef r, void *ctx) {
  if (rows_active() && s_sel < JDV_METRIC_COUNT - 1) { s_sel++; layer_mark_dirty(s_layer); }
}

static void select_click(ClickRecognizerRef r, void *ctx) {
  if (rows_active()) detail_push((JdvMetric)s_sel);
}

static void select_long(ClickRecognizerRef r, void *ctx) {
  if (g_model->ready) menu_push();
}

static void click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, up_click);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click);
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, 0, select_long, NULL);
}

static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, update);
  layer_add_child(root, s_layer);
}

static void appear(Window *w) { layer_mark_dirty(s_layer); }

static void unload(Window *w) {
  layer_destroy(s_layer);
  s_layer = NULL;
}

void home_redraw(void) {
  if (s_layer) layer_mark_dirty(s_layer);
}

void home_push(void) {
  s_win = window_create();
  window_set_background_color(s_win, JDV_C_BG);
  window_set_click_config_provider(s_win, click_config);
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .appear = appear,
                                                      .unload = unload });
  window_stack_push(s_win, true);
}

void home_destroy(void) {
  if (s_win) window_destroy(s_win);
  s_win = NULL;
}
