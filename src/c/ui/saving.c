// saving.c: the daily wakeup's screen (mockup 5, "Saving today's data…").
//
// In a launch (§3): step 4 of a wakeup run, instead of home. Its bar shows the
// build (to 60 %), then the sync.
// Spec: §7.8 (Saving), §7.11; D-37, D-70.
// Owns: its window and layer (saving_push … unload).
#include "ui.h"

#include "../sync.h"

static Window *s_win;
static Layer *s_layer;
static bool s_finishing;
static int s_tw, s_bw;  // balanced widths of the title and the body (measured at load)

static const char TITLE[] = "Saving today’s data…";
static const char BODY[] = "Back to your watch face in a moment.";
static const char BODY_LINE1[] = "Back to your watch face";  // mockup 5: "watch face" stays together

// Build first (to 60%), then the sync.
static int percent(void) {
  if (s_finishing) return 100;
  if (!g_model->ready) {
    int total = g_model->total > 0 ? g_model->total : 1;
    return 60 * g_model->progress / total;
  }
  return sync_phase() == SYNC_SENDING ? 60 + 40 * sync_percent() / 100 : 60;
}

static void draw_icon(GContext *ctx, int x, int y) {  // download: arrow into a tray, 32×32
  graphics_context_set_stroke_color(ctx, JDV_C_TEXT);
  graphics_context_set_stroke_width(ctx, 3);
  graphics_draw_line(ctx, GPoint(x + 16, y + 4), GPoint(x + 16, y + 20));
  graphics_draw_line(ctx, GPoint(x + 9, y + 14), GPoint(x + 16, y + 21));
  graphics_draw_line(ctx, GPoint(x + 16, y + 21), GPoint(x + 23, y + 14));
  graphics_draw_line(ctx, GPoint(x + 5, y + 22), GPoint(x + 5, y + 27));
  graphics_draw_line(ctx, GPoint(x + 5, y + 27), GPoint(x + 27, y + 27));
  graphics_draw_line(ctx, GPoint(x + 27, y + 27), GPoint(x + 27, y + 22));
  graphics_context_set_stroke_width(ctx, 1);
}

static void update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  ui_rect(ctx, b, JDV_C_BG);
  const int gap = 8, cx = b.size.w / 2;
  int th = ui_height(TITLE, TX_HEADLINE_W, s_tw), bh = ui_height(BODY, TX_SUB, s_bw);
  int y = (b.size.h - (32 + gap + th + gap + 5 + gap + bh)) / 2;
  draw_icon(ctx, cx - 16, y);
  y += 32 + gap;
  y += ui_para(ctx, TITLE, TX_HEADLINE_W, cx - s_tw / 2, y, s_tw, GTextAlignmentCenter, JDV_C_TEXT) +
       gap;
  ui_outline(ctx, GRect(cx - 60, y, 120, 5), 1, JDV_C_TEXT);
  int fill = 118 * percent() / 100;
  if (fill > 0) ui_rect(ctx, GRect(cx - 59, y + 1, fill, 3), JDV_C_ACCENT);
  y += 5 + gap;
  ui_para(ctx, BODY, TX_SUB, cx - s_bw / 2, y, s_bw, GTextAlignmentCenter, JDV_C_TEXT);
}

static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  const int cw = layer_get_bounds(root).size.w - 24;
  s_tw = ui_balanced_w(TITLE, TX_HEADLINE_W, cw);  // wrapped lines come out even
  s_bw = ui_balanced_w(BODY, TX_SUB, cw);
  const int line1 = ui_width(BODY_LINE1, TX_SUB);
  if (s_bw < line1 && line1 <= cw) s_bw = line1;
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

void saving_push(void) {
  s_win = window_create();
  window_set_background_color(s_win, JDV_C_BG);
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .unload = unload });
  window_stack_push(s_win, false);
}

void saving_redraw(void) {
  if (s_layer) layer_mark_dirty(s_layer);
}

void saving_finish(void) {
  s_finishing = true;
  saving_redraw();
}
