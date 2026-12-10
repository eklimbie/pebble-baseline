// detail.c: one metric's pages (§7.1): week → longer trend → accuracy.
//
// The pages are stacked in a ScrollLayer with paging (D-94): Up/Down move one whole
// screen with the system's motion, held buttons repeat, and touch works when the user
// has it on. Nothing happens past the first or last page; Back returns home. The
// ScrollLayer's ContentIndicator shows the arrow while there is a page below.
//
// In a launch (§3): step 4, from a home row; pages.c lays out and draws the pages.
// Spec: §7.1; D-94, D-96.
// Owns: its window, the ScrollLayer, the arrow's layer and one layer per page,
// while it is open (detail_push … unload).
#include "ui.h"

static Window *s_win;
static ScrollLayer *s_scroll;
static Layer *s_ind;  // where the ContentIndicator draws its arrow
static Layer *s_pages[JDV_MAX_PAGES];
static int s_n;
static JdvMetric s_metric;
static int s_logged_page = -1;

static GSize screen(void) { return layer_get_bounds(window_get_root_layer(s_win)).size; }

static void page_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  ui_rect(ctx, b, JDV_C_BG);
  pages_draw(ctx, *(int *)layer_get_data(layer), b.size);
}

static int current_page(void) {
  int h = screen().h, y = -scroll_layer_get_content_offset(s_scroll).y;
  return (y + h / 2) / h;
}

static void offset_changed(ScrollLayer *scroll, void *ctx) {
  int h = screen().h, y = -scroll_layer_get_content_offset(s_scroll).y;
  content_indicator_set_content_available(scroll_layer_get_content_indicator(s_scroll),
                                          ContentIndicatorDirectionDown, y + h < s_n * h);
  if (y % h == 0 && y / h != s_logged_page) {  // settled on a page
    s_logged_page = y / h;
    APP_LOG(APP_LOG_LEVEL_DEBUG, "detail: page %d of %d", s_logged_page + 1, s_n);
  }
}

// (Re)builds the pages for the current data, settings and Text Size; keeps the page shown.
static void build(void) {
  int keep = s_n ? current_page() : 0;
  for (int i = 0; i < s_n; i++) layer_destroy(s_pages[i]);
  GSize sc = screen();
  s_n = pages_layout(s_metric, sc);
  for (int i = 0; i < s_n; i++) {
    s_pages[i] = layer_create_with_data(GRect(0, i * sc.h, sc.w, sc.h), sizeof(int));
    *(int *)layer_get_data(s_pages[i]) = i;
    layer_set_update_proc(s_pages[i], page_update);
    scroll_layer_add_child(s_scroll, s_pages[i]);
  }
  scroll_layer_set_content_size(s_scroll, GSize(sc.w, s_n * sc.h));
  if (keep >= s_n) keep = s_n - 1;
  scroll_layer_set_content_offset(s_scroll, GPoint(0, -keep * sc.h), false);
  offset_changed(s_scroll, NULL);
}

static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  GRect b = layer_get_bounds(root);
  s_scroll = scroll_layer_create(b);
  scroll_layer_set_shadow_hidden(s_scroll, true);  // paging and the shadow do not mix
  scroll_layer_set_paging(s_scroll, true);
  scroll_layer_set_callbacks(s_scroll, (ScrollLayerCallbacks){
    .content_offset_changed_handler = offset_changed,
  });
  scroll_layer_set_click_config_onto_window(s_scroll, w);
  layer_add_child(root, scroll_layer_get_layer(s_scroll));

  // The arrow sits at the footer's right, in the room the footers leave (JDV_IND_W).
  s_ind = layer_create(GRect(b.size.w - JDV_MARGIN - 14, b.size.h - 14, 14, 10));
  layer_add_child(root, s_ind);
  content_indicator_configure_direction(
      scroll_layer_get_content_indicator(s_scroll), ContentIndicatorDirectionDown,
      &(ContentIndicatorConfig){
        .layer = s_ind,
        .times_out = false,
        .alignment = GAlignCenter,
        .colors = { .foreground = JDV_C_TEXT, .background = JDV_C_BG },
      });
  s_n = 0;
  s_logged_page = -1;
  build();
}

static void unload(Window *w) {
  for (int i = 0; i < s_n; i++) layer_destroy(s_pages[i]);
  s_n = 0;
  scroll_layer_destroy(s_scroll);
  layer_destroy(s_ind);
  s_scroll = NULL;
  window_destroy(w);
  s_win = NULL;
}

void detail_refresh(void) {
  if (s_win && s_scroll && g_model->ready) build();
}

void detail_push(JdvMetric m) {
  s_metric = m;
  s_win = window_create();
  window_set_background_color(s_win, JDV_C_BG);
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .unload = unload });
  window_stack_push(s_win, true);
}
