// saving.c: the daily wakeup's screen (mockup 5, "Saving today's data…").
#include "ui.h"

#include "../sync.h"

static Window *s_win;
static Layer *s_layer;
static bool s_finishing;

static const char TITLE[] = "Saving today’s data…";
static const char BODY[] = "Back to your watch face in a moment.";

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
  ui_rect(ctx, layer_get_bounds(layer), JDV_C_BG);
  const int w = 200 - 24, gap = 8;
  GSize tb = graphics_text_layout_get_content_size(TITLE, ui_font(F24B), GRect(0, 0, w, 228),
                                                   GTextOverflowModeWordWrap, GTextAlignmentCenter);
  const int bw = 150;  // breaks after "face", not before "moment"
  GSize bb = graphics_text_layout_get_content_size(BODY, ui_font(F18), GRect(0, 0, bw, 228),
                                                   GTextOverflowModeWordWrap, GTextAlignmentCenter);
  int total = 32 + gap + tb.h + gap + 5 + gap + bb.h;
  int y = (228 - total) / 2;
  draw_icon(ctx, 84, y);
  y += 32 + gap;
  graphics_context_set_text_color(ctx, JDV_C_TEXT);
  graphics_draw_text(ctx, TITLE, ui_font(F24B), GRect(12, y - 4, w, tb.h + 4),
                     GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
  y += tb.h + gap;
  ui_outline(ctx, GRect(40, y, 120, 5), 1, JDV_C_TEXT);
  int fill = 118 * percent() / 100;
  if (fill > 0) ui_rect(ctx, GRect(41, y + 1, fill, 3), JDV_C_ACCENT);
  y += 5 + gap;
  graphics_context_set_text_color(ctx, JDV_C_SECONDARY);
  graphics_draw_text(ctx, BODY, ui_font(F18), GRect((200 - bw) / 2, y - 3, bw, bb.h + 4),
                     GTextOverflowModeWordWrap, GTextAlignmentCenter, NULL);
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
