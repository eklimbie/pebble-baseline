// about.c: "These metrics and their limits" (§7.7), a scrolling text page (not
// paged: nothing else uses Up/Down here).
//
// In a launch (§3): step 4, from the menu's About row.
// Spec: §7.7.
// Owns: its window and layers while it is open (about_push … unload).
#include "ui.h"

static Window *s_win;
static ScrollLayer *s_scroll;
static TextLayer *s_title, *s_body;

static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  GRect b = layer_get_bounds(root);
  s_scroll = scroll_layer_create(b);
  scroll_layer_set_click_config_onto_window(s_scroll, w);
  scroll_layer_set_shadow_hidden(s_scroll, true);

  const int cw = b.size.w - 2 * JDV_MARGIN, th = ui_height("About", TX_TITLE, cw) + 4;
  s_title = text_layer_create(GRect(JDV_MARGIN, 0, cw, th + 4));
  text_layer_set_text(s_title, "About");
  text_layer_set_font(s_title, ui_font(TX_TITLE));
  scroll_layer_add_child(s_scroll, text_layer_get_layer(s_title));

  s_body = text_layer_create(GRect(JDV_MARGIN, th, cw, 4000));
  text_layer_set_text(s_body, jdv_about_text());
  text_layer_set_font(s_body, ui_font(TX_BODY));
  GSize sz = text_layer_get_content_size(s_body);
  text_layer_set_size(s_body, GSize(cw, sz.h + 8));
  scroll_layer_add_child(s_scroll, text_layer_get_layer(s_body));
  scroll_layer_set_content_size(s_scroll, GSize(b.size.w, th + sz.h + 16));
  layer_add_child(root, scroll_layer_get_layer(s_scroll));
}

static void unload(Window *w) {
  text_layer_destroy(s_body);
  text_layer_destroy(s_title);
  scroll_layer_destroy(s_scroll);
  window_destroy(w);
  s_win = NULL;
}

void about_push(void) {
  s_win = window_create();
  window_set_background_color(s_win, JDV_C_BG);
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .unload = unload });
  window_stack_push(s_win, true);
}
