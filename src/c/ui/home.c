// home.c: "Last 7 days" (§7.2) and the states of §7.8–§7.9.
//
// The rows are a MenuLayer under a fixed header layer (D-92): the system moves the
// selection, repeats held buttons, scrolls when the rows do not fit (ExtraLarge) and
// takes touch. Row heights come from the measured text (D-91). The last row opens
// the menu (D-93); a long press on Select is a shortcut to it.
//
// In a launch (§3): step 4 of a user launch: pushed by init, it shows "Loading"
// until the build has finished, then the rows.
// Spec: §7.2, §7.8, §7.9; D-26, D-27, D-91, D-92, D-93, D-98.
// Owns: its window for the whole run (home_push … home_destroy) and, while the
// window is loaded, the MenuLayer, the header and state layers and the tap
// recognizer.
#include "ui.h"
#include "../prof.h"

#define M JDV_MARGIN

// Medium, Large, ExtraLarge. A row's last line keeps its descenders (ui_desc) above the
// cell's edge, which clips them; PAD_B is the room below that.
static const int PAD_T[3] = { 3, 0, 1 }, PAD_B[3] = { 1, 0, 0 };

enum { ROW_OPTIONS = JDV_METRIC_COUNT, ROW_COUNT };
typedef enum { MODE_NONE, MODE_LOADING, MODE_MESSAGE, MODE_ROWS } Mode;

static Window *s_win;
static Layer *s_header, *s_state;
static MenuLayer *s_menu;
static Mode s_mode;
static int16_t s_row_h[ROW_COUNT];
static Recognizer *s_tap;  // a tap on the paused and health-off screens

static Mode current_mode(void) {
  if (!g_model->ready) return MODE_LOADING;
  if (!g_model->health_ok || g_settings.paused) return MODE_MESSAGE;
  return MODE_ROWS;
}

// ------------------------------------------------------------ the rows

typedef struct {
  JdvHomeRow r;
  JdvTextRole value_role;
  bool qual_below;  // the qualifier does not fit beside the label: a line under the value
} Row;

static void row_get(int i, int w, Row *g) {
  jdv_home_row(&g_model->sum, (JdvMetric)i, g_settings.trends_only, &g->r);
  g->value_role = g->r.value_words ? TX_WORDS : TX_VALUE;
  g->qual_below = g->r.qualifier[0] &&
                  ui_width(g->r.label, TX_LABEL) + 8 + ui_width(g->r.qualifier, TX_LABEL) > w;
}

// Draws one row's text (ctx NULL: measures); returns the row's height.
static int row_put(GContext *ctx, int i, int w, bool sel) {
  const int s = ui_size();
  int y = PAD_T[s];
  if (i == ROW_OPTIONS) {
    y += ui_text(ctx, "Options", TX_MENU_T, M, y, w, GTextAlignmentLeft,
                 sel ? JDV_C_ON_ACCENT : JDV_C_TEXT);
    return y + ui_desc(TX_MENU_T) + PAD_B[s] + 2;
  }
  Row g;
  row_get(i, w, &g);
  const GColor fg = sel ? JDV_C_ON_ACCENT : JDV_C_TEXT;
  ui_text(ctx, g.r.label, TX_LABEL, M, y, w, GTextAlignmentLeft, fg);
  if (g.r.qualifier[0] && !g.qual_below) {
    ui_text(ctx, g.r.qualifier, TX_LABEL, M, y, w, GTextAlignmentRight, fg);
  }
  y += ui_line_h(TX_LABEL);
  y += ui_para(ctx, g.r.value, g.value_role, M, y, w, GTextAlignmentLeft, fg);
  JdvTextRole last = g.value_role;
  if (g.qual_below) {
    y += ui_para(ctx, g.r.qualifier, TX_LABEL, M, y, w, GTextAlignmentLeft, fg);
    last = TX_LABEL;
  }
  return y + ui_desc(last) + PAD_B[s];
}

static uint16_t num_rows(MenuLayer *m, uint16_t section, void *ctx) {
  return s_mode == MODE_ROWS ? ROW_COUNT : 0;
}

static int16_t cell_h(MenuLayer *m, MenuIndex *idx, void *ctx) { return s_row_h[idx->row]; }
static int16_t sep_h(MenuLayer *m, MenuIndex *idx, void *ctx) { return 0; }

static void draw_row(GContext *ctx, const Layer *cell, MenuIndex *idx, void *data) {
  GRect b = layer_get_bounds(cell);
  bool sel = menu_cell_layer_is_highlighted(cell);
  MenuIndex cur = menu_layer_get_selected_index(s_menu);
  ui_rect(ctx, b, sel ? JDV_C_ACCENT : JDV_C_BG);
  // Separator above, unless this row or the one above is selected.
  if (idx->row > 0 && !sel && cur.row + 1 != idx->row) {
    ui_rect(ctx, GRect(0, 0, b.size.w, 1), JDV_C_BAND);
  }
  row_put(ctx, idx->row, b.size.w - 2 * M, sel);
}

static void select_click(MenuLayer *m, MenuIndex *idx, void *ctx) {
  if (idx->row == ROW_OPTIONS) menu_push();
  else detail_push((JdvMetric)idx->row);
}

static void select_long(MenuLayer *m, MenuIndex *idx, void *ctx) { menu_push(); }

static void selection_changed(MenuLayer *m, MenuIndex new_idx, MenuIndex old_idx, void *ctx) {
  layer_mark_dirty(s_header);  // its rule
}

// ------------------------------------------------------------ header and states

static const char *header_meta(char *buf, size_t n) {
  jdv_home_header(&g_model->sum, buf, n);
  return buf;
}

// The header layer reaches one row over the list: a rule there separates it from rows that
// scroll under it, like the rule between rows, and is left out above a selected first row.
static void header_update(Layer *layer, GContext *ctx) {
  GRect b = layer_get_bounds(layer);
  const int h = b.size.h - 1;
  ui_rect(ctx, GRect(0, 0, b.size.w, h), JDV_C_BG);
  char meta[24];
  ui_header(ctx, 0, b.size.w - 2 * M, "Last 7 days", header_meta(meta, sizeof(meta)));
  if (menu_layer_get_selected_index(s_menu).row != 0) {
    ui_rect(ctx, GRect(0, h, b.size.w, 1), JDV_C_BAND);
  }
}

// The shown message's measurements, kept until another one shows (F-32):
// ui_balanced_w wraps the text many times over (a binary search). Each title
// comes with its own body and hint, and the text size is fixed for the run.
static struct { const char *title; int w, th, bh, hh, tw, bw; } s_msg;

static void draw_centered_message(GContext *ctx, GRect b, const char *title, const char *body,
                                  const char *hint, bool pause_icon) {
  // Measure, then centre the column vertically (mockup "Insights paused").
  const int w = b.size.w - 32, x = 16;
  const int icon_h = pause_icon ? 28 + 8 : 0;
  if (s_msg.title != title || s_msg.w != w) {
    s_msg.title = title;
    s_msg.w = w;
    s_msg.th = ui_height(title, TX_HEADLINE_W, w);
    s_msg.bh = ui_height(body, TX_SUB, w);
    s_msg.hh = hint ? 10 + ui_height(hint, TX_HINT, w) : 0;
    // Wrapped lines balanced, each box kept centred.
    s_msg.tw = ui_balanced_w(title, TX_HEADLINE_W, w);
    s_msg.bw = ui_balanced_w(body, TX_SUB, w);
  }
  const int th = s_msg.th, bh = s_msg.bh, hh = s_msg.hh, tw = s_msg.tw, bw = s_msg.bw;
  int y = (b.size.h - (icon_h + th + 6 + bh + hh)) / 2;
  if (pause_icon) {
    ui_rect(ctx, GRect(b.size.w / 2 - 8, y + 4, 5, 20), JDV_C_MUTED);
    ui_rect(ctx, GRect(b.size.w / 2 + 3, y + 4, 5, 20), JDV_C_MUTED);
    y += icon_h;
  }
  y += ui_para(ctx, title, TX_HEADLINE_W, x + (w - tw) / 2, y, tw, GTextAlignmentCenter,
               JDV_C_TEXT) + 6;
  y += ui_para(ctx, body, TX_SUB, x + (w - bw) / 2, y, bw, GTextAlignmentCenter, JDV_C_TEXT) + 10;
  if (hint) ui_para(ctx, hint, TX_HINT, x, y, w, GTextAlignmentCenter, JDV_C_TEXT);
}

static void draw_loading(GContext *ctx, GRect b) {
  const char *t = "Reading your data…";
  int th = ui_height(t, TX_TITLE, b.size.w - 2 * M);
  int y = (b.size.h - (th + 10 + 6)) / 2;
  y += ui_para(ctx, t, TX_TITLE, M, y, b.size.w - 2 * M, GTextAlignmentCenter, JDV_C_TEXT) + 10;
  int total = g_model->total > 0 ? g_model->total : 1;
  int w = 118 * g_model->progress / total;
  ui_outline(ctx, GRect(b.size.w / 2 - 60, y, 120, 6), 1, JDV_C_TEXT);
  ui_rect(ctx, GRect(b.size.w / 2 - 59, y + 1, w > 118 ? 118 : w, 4), JDV_C_ACCENT);
}

static void state_update(Layer *layer, GContext *ctx) {
  static bool s_drawn;
  if (!s_drawn) {
    s_drawn = true;
    APP_LOG(APP_LOG_LEVEL_INFO, "prof first frame: %lu ms (%s)", (unsigned long)prof_ms(),
            s_mode == MODE_LOADING ? "loading" : "data");
  }
  GRect b = layer_get_bounds(layer);
  ui_rect(ctx, b, JDV_C_BG);
  if (s_mode == MODE_LOADING) {
    draw_loading(ctx, b);
  } else if (!g_model->health_ok) {
    draw_centered_message(ctx, b, "Pebble Health is off",
                          "Turn on Pebble Health in the Pebble app to use Joie de vivre.",
                          "Select: options", false);
  } else {
    draw_centered_message(ctx, b, "Insights paused", "Your data is still being saved.",
                          "Select: options", true);
  }
}

// The paused and health-off screens: Select (or a hold, or a tap) opens the menu.
static void state_select(ClickRecognizerRef r, void *ctx) {
  if (s_mode == MODE_MESSAGE) menu_push();
}

static void state_click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_SELECT, state_select);
  window_long_click_subscribe(BUTTON_ID_SELECT, 0, state_select, NULL);
}

static void on_tap(const Recognizer *recognizer, RecognizerEvent event) {
  if (event == RecognizerEvent_Completed && s_mode == MODE_MESSAGE) menu_push();
}

// ------------------------------------------------------------ layout

// Shows the layers of the current state, and gives the window the matching buttons and
// touch handling: the MenuLayer's own, or ours (the system's touch bridge would turn a
// tap into nothing on a plain layer, so it is off there; D-98).
static void apply_mode(void) {
  Mode m = current_mode();
  bool rows = m == MODE_ROWS;
  bool changed = m != s_mode;
  s_mode = m;
  GRect b = layer_get_bounds(window_get_root_layer(s_win));
  if (rows) {
    char meta[24];
    int hh = ui_header(NULL, 0, b.size.w - 2 * M, "Last 7 days", header_meta(meta, sizeof(meta)));
    layer_set_frame(s_header, GRect(0, 0, b.size.w, hh + 1));  // + the rule
    layer_set_frame(menu_layer_get_layer(s_menu), GRect(0, hh, b.size.w, b.size.h - hh));
    for (int i = 0; i < ROW_COUNT; i++) s_row_h[i] = row_put(NULL, i, b.size.w - 2 * M, false);
  }
  layer_set_hidden(s_state, rows);
  layer_set_hidden(s_header, !rows);
  layer_set_hidden(menu_layer_get_layer(s_menu), !rows);
  menu_layer_reload_data(s_menu);
  if (changed) {
    if (rows) {
      // Rows that come back (after loading, a pause or Health turned on) start at the top:
      // the old selection may lie below the screen while the list is back at the top.
      menu_layer_set_selected_index(s_menu, (MenuIndex){ 0, 0 }, MenuRowAlignTop, false);
      menu_layer_set_click_config_onto_window(s_menu, s_win);
    } else {
      window_set_click_config_provider(s_win, state_click_config);
    }
    window_set_touch_bridge_disabled(s_win, !rows);
  }
}

// Pebble: every *_create (window, layer, MenuLayer, recognizer) takes memory
// that stays until the matching *_destroy. A window's load handler runs when
// the window is pushed and creates its layers; unload runs when it is popped
// (at the latest when the app exits) and destroys them, in reverse order, and
// sets the pointers to NULL so nothing draws with a destroyed layer. appear
// runs each time the window comes on screen, also when a window above it
// closes. Home's window itself lives the whole run: home_push creates it,
// home_destroy (from deinit) frees it.
static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  GRect b = layer_get_bounds(root);
  s_menu = menu_layer_create(b);
  menu_layer_set_callbacks(s_menu, NULL, (MenuLayerCallbacks){
    .get_num_rows = num_rows,
    .get_cell_height = cell_h,
    .get_separator_height = sep_h,
    .draw_row = draw_row,
    .select_click = select_click,
    .select_long_click = select_long,
    .selection_changed = selection_changed,
  });
  menu_layer_set_normal_colors(s_menu, JDV_C_BG, JDV_C_TEXT);
  menu_layer_set_highlight_colors(s_menu, JDV_C_ACCENT, JDV_C_ON_ACCENT);
  menu_layer_pad_bottom_enable(s_menu, false);  // the Options row ends the list
  layer_add_child(root, menu_layer_get_layer(s_menu));

  s_header = layer_create(GRect(0, 0, b.size.w, 0));
  layer_set_update_proc(s_header, header_update);
  layer_add_child(root, s_header);

  s_state = layer_create(b);
  layer_set_update_proc(s_state, state_update);
  layer_add_child(root, s_state);

  // The window owns it while attached, but does not free it (F-19: 88 B were
  // still allocated at every exit): unload() detaches and destroys it.
  s_tap = tap_recognizer_create(on_tap, NULL);
  window_attach_recognizer(w, s_tap);
  s_mode = MODE_NONE;
  apply_mode();
}

static void appear(Window *w) { home_redraw(); }

static void unload(Window *w) {
  window_detach_recognizer(w, s_tap);
  recognizer_destroy(s_tap);  // does nothing while a window owns it, hence detached first
  s_tap = NULL;
  layer_destroy(s_state);
  layer_destroy(s_header);
  menu_layer_destroy(s_menu);
  s_state = s_header = NULL;
  s_menu = NULL;
}

void home_redraw(void) {
  if (!s_menu) return;
  apply_mode();
  layer_mark_dirty(s_header);
  layer_mark_dirty(s_state);
}

void home_push(void) {
  s_win = window_create();
  window_set_background_color(s_win, JDV_C_BG);
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .appear = appear,
                                                      .unload = unload });
  window_stack_push(s_win, true);
}

void home_destroy(void) {
  if (s_win) window_destroy(s_win);
  s_win = NULL;
}
