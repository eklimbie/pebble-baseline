// detail.c: one metric's pages (§7.1): week → longer trend → accuracy.
#include "ui.h"

static Window *s_win;
static Layer *s_layer;
static JdvMetric s_metric;
static int s_page;

static void update(Layer *layer, GContext *ctx) {
  ui_rect(ctx, layer_get_bounds(layer), JDV_C_BG);
  pages_draw(ctx, s_metric, s_page);
}

static void up_click(ClickRecognizerRef r, void *ctx) {
  if (s_page > 0) { s_page--; layer_mark_dirty(s_layer); }
}

static void down_click(ClickRecognizerRef r, void *ctx) {
  if (s_page < pages_count(s_metric) - 1) { s_page++; layer_mark_dirty(s_layer); }
}

static void click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_UP, up_click);
  window_single_click_subscribe(BUTTON_ID_DOWN, down_click);
}

static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_layer = layer_create(layer_get_bounds(root));
  layer_set_update_proc(s_layer, update);
  layer_add_child(root, s_layer);
}

static void unload(Window *w) {
  layer_destroy(s_layer);
  s_layer = NULL;
  window_destroy(w);
  s_win = NULL;
}

void detail_push(JdvMetric m) {
  s_metric = m;
  s_page = 0;
  s_win = window_create();
  window_set_background_color(s_win, JDV_C_BG);
  window_set_click_config_provider(s_win, click_config);
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .unload = unload });
  window_stack_push(s_win, true);
}
