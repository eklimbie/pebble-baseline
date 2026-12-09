// about.c: "These metrics and their limits" (§7.7), a scrolling text page.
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

  s_title = text_layer_create(GRect(JDV_MARGIN, 0, b.size.w - 2 * JDV_MARGIN, 24));
  text_layer_set_text(s_title, "About");
  text_layer_set_font(s_title, ui_font(F18B));
  scroll_layer_add_child(s_scroll, text_layer_get_layer(s_title));

  s_body = text_layer_create(GRect(JDV_MARGIN, 24, b.size.w - 2 * JDV_MARGIN, 2000));
  text_layer_set_text(s_body, jdv_about_text());
  text_layer_set_font(s_body, ui_font(F18));
  GSize sz = text_layer_get_content_size(s_body);
  text_layer_set_size(s_body, GSize(b.size.w - 2 * JDV_MARGIN, sz.h + 8));
  scroll_layer_add_child(s_scroll, text_layer_get_layer(s_body));
  scroll_layer_set_content_size(s_scroll, GSize(b.size.w, 24 + sz.h + 16));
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
