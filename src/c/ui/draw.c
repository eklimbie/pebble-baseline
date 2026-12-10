// draw.c: the type scale (D-90, §7.13) and shared drawing helpers.
//
// In a launch (§3): every screen (step 4). ui_init reads the Text Size once (D-91).
// Owns: nothing to free (system fonts).
#include "ui.h"

typedef enum { G14, G14B, G18, G18B, G24, G24B, G28, G28B, G_COUNT } Gothic;
static const char *const KEYS[G_COUNT] = {
  FONT_KEY_GOTHIC_14, FONT_KEY_GOTHIC_14_BOLD, FONT_KEY_GOTHIC_18, FONT_KEY_GOTHIC_18_BOLD, FONT_KEY_GOTHIC_24,
  FONT_KEY_GOTHIC_24_BOLD, FONT_KEY_GOTHIC_28, FONT_KEY_GOTHIC_28_BOLD,
};
// A line is as tall as the font's size (measured with graphics_text_layout_get_content_size).
static const uint8_t LINE_H[G_COUNT] = { 14, 14, 18, 18, 24, 24, 28, 28 };
// Descenders (g, j, p, q, y) draw this far below the measured line, and each line has
// empty room above its capitals: 5, 7, 10 and 10 px at 14, 18, 24 and 28 (measured on
// the emulator, §7.13). Text that ends at a layer's or cell's edge needs DESC below it.
static const uint8_t DESC[G_COUNT] = { 2, 2, 3, 3, 4, 4, 4, 4 };
static const uint8_t CAP_TOP[G_COUNT] = { 5, 5, 7, 7, 10, 10, 10, 10 };  // capitals and digits

// Font per role at Medium, Large and ExtraLarge. Modelled on the system's scale, which
// apps cannot read; apps have no Gothic 36, so 28 is the largest (§7.13).
static const uint8_t SCALE[TX_COUNT][3] = {
  [TX_TITLE] = { G18B, G24B, G28B },
  [TX_META] = { G18, G18, G24 },
  [TX_LABEL] = { G18, G18, G24 },
  [TX_VALUE] = { G24B, G28B, G28B },
  [TX_WORDS] = { G24B, G24B, G28B },
  [TX_HEADLINE] = { G28B, G28B, G28B },
  [TX_HEADLINE_W] = { G24B, G28B, G28B },
  [TX_SUB] = { G18, G18, G24 },
  [TX_FOOTER] = { G18, G18, G24 },
  [TX_CHART] = { G14, G18, G18 },
  [TX_CHART_B] = { G14B, G18B, G18B },
  [TX_BODY] = { G18, G24, G28 },
  [TX_MENU_T] = { G24B, G24B, G28B },
  [TX_MENU_S] = { G18, G24, G28 },
  [TX_HINT] = { G18, G18, G24 },
};

static int s_size = 1;
static GFont s_fonts[TX_COUNT];

void ui_init(void) {
  PreferredContentSize p = preferred_content_size();
  s_size = p <= PreferredContentSizeMedium ? 0 : p == PreferredContentSizeLarge ? 1 : 2;
  for (int r = 0; r < TX_COUNT; r++) s_fonts[r] = fonts_get_system_font(KEYS[SCALE[r][s_size]]);
  APP_LOG(APP_LOG_LEVEL_INFO, "text size %d: %s", (int)p,
          s_size == 0 ? "Medium" : s_size == 1 ? "Large" : "ExtraLarge");
}

int ui_size(void) { return s_size; }
GFont ui_font(JdvTextRole r) { return s_fonts[r]; }
int ui_line_h(JdvTextRole r) { return LINE_H[SCALE[r][s_size]]; }
int ui_desc(JdvTextRole r) { return DESC[SCALE[r][s_size]]; }
int ui_caps_mid(JdvTextRole r) {
  Gothic g = SCALE[r][s_size];
  return (CAP_TOP[g] + LINE_H[g]) / 2;  // the baseline is the line's last row
}

int ui_width(const char *s, JdvTextRole r) {
  return graphics_text_layout_get_content_size(s, s_fonts[r], GRect(0, 0, 1000, 100),
                                               GTextOverflowModeTrailingEllipsis,
                                               GTextAlignmentLeft).w;
}

int ui_height(const char *s, JdvTextRole r, int w) {
  if (!s || !s[0]) return 0;
  return graphics_text_layout_get_content_size(s, s_fonts[r], GRect(0, 0, w, 2000),
                                               GTextOverflowModeWordWrap, GTextAlignmentLeft).h;
}

// The narrowest width that keeps the text's number of lines, so wrapped lines come out
// about even ("Wake time varied / ±35 min", not "Wake time varied ±35 / min").
int ui_balanced_w(const char *s, JdvTextRole r, int w) {
  const int h = ui_height(s, r, w);
  if (h <= ui_line_h(r)) return w;
  int lo = w / 2, hi = w;
  while (lo < hi) {
    int mid = (lo + hi) / 2;
    if (ui_height(s, r, mid) <= h) hi = mid;
    else lo = mid + 1;
  }
  return hi;
}

// The box of `lines` lines: Pebble lays out only the lines that fit in it.
static int lines_box(JdvTextRole r, int lines) { return lines * ui_line_h(r) + ui_line_h(r) / 2; }

int ui_height_max(const char *s, JdvTextRole r, int w, int lines) {
  if (!s || !s[0]) return 0;
  return graphics_text_layout_get_content_size(s, s_fonts[r], GRect(0, 0, w, lines_box(r, lines)),
                                               GTextOverflowModeTrailingEllipsis,
                                               GTextAlignmentLeft).h;
}

// Boxes get room below the measured height for descenders.
int ui_text(GContext *ctx, const char *s, JdvTextRole r, int x, int y, int w, GTextAlignment a,
            GColor c) {
  int h = ui_line_h(r);
  if (ctx && s && s[0]) {
    graphics_context_set_text_color(ctx, c);
    graphics_draw_text(ctx, s, s_fonts[r], GRect(x, y, w, h + h / 2),
                       GTextOverflowModeTrailingEllipsis, a, NULL);
  }
  return h;
}

int ui_para(GContext *ctx, const char *s, JdvTextRole r, int x, int y, int w, GTextAlignment a,
            GColor c) {
  int h = ui_height(s, r, w);
  if (ctx && h > 0) {
    graphics_context_set_text_color(ctx, c);
    graphics_draw_text(ctx, s, s_fonts[r], GRect(x, y, w, h + ui_line_h(r) / 2),
                       GTextOverflowModeWordWrap, a, NULL);
  }
  return h;
}

int ui_para_max(GContext *ctx, const char *s, JdvTextRole r, int x, int y, int w, int lines,
                GTextAlignment a, GColor c) {
  int h = ui_height_max(s, r, w, lines);
  if (ctx && h > 0) {
    graphics_context_set_text_color(ctx, c);
    graphics_draw_text(ctx, s, s_fonts[r], GRect(x, y, w, lines_box(r, lines)),
                       GTextOverflowModeTrailingEllipsis, a, NULL);
  }
  return h;
}

int ui_header(GContext *ctx, int y, int w, const char *title, const char *meta) {
  const int x = JDV_MARGIN;
  int h = ui_para(ctx, title, TX_TITLE, x, y, w, GTextAlignmentLeft, JDV_C_TEXT);
  JdvTextRole last = TX_TITLE;
  if (meta && meta[0]) {
    int mh = ui_line_h(TX_META);
    if (h == ui_line_h(TX_TITLE) && ui_width(title, TX_TITLE) + 6 + ui_width(meta, TX_META) <= w) {
      // Beside the title, bottoms aligned so the baselines roughly meet.
      ui_text(ctx, meta, TX_META, x, y + h - mh, w, GTextAlignmentRight, JDV_C_TEXT);
    } else {
      h += ui_para(ctx, meta, TX_META, x, y + h, w, GTextAlignmentLeft, JDV_C_TEXT);
      last = TX_META;
    }
  }
  return h + ui_desc(last);  // the home header is its own layer: keep the descenders
}

void ui_rect(GContext *ctx, GRect r, GColor c) {
  if (r.size.w <= 0 || r.size.h <= 0) return;
  graphics_context_set_fill_color(ctx, c);
  graphics_fill_rect(ctx, r, 0, GCornerNone);
}

void ui_outline(GContext *ctx, GRect r, int width, GColor c) {
  ui_rect(ctx, GRect(r.origin.x, r.origin.y, r.size.w, width), c);
  ui_rect(ctx, GRect(r.origin.x, r.origin.y + r.size.h - width, r.size.w, width), c);
  ui_rect(ctx, GRect(r.origin.x, r.origin.y, width, r.size.h), c);
  ui_rect(ctx, GRect(r.origin.x + r.size.w - width, r.origin.y, width, r.size.h), c);
}

// Diagonal light-grey hatching (45°, 4 px period), clipped to r.
void ui_hatch(GContext *ctx, GRect r) {
  graphics_context_set_stroke_color(ctx, JDV_C_BAND);
  int x0 = r.origin.x, y0 = r.origin.y, w = r.size.w, h = r.size.h;
  for (int k = -h; k < w; k += 4) {
    // line from (k, h) to (k + h, 0) in local coordinates, clipped
    for (int j = 0; j < h; j++) {
      int x = k + j;
      if (x >= 0 && x < w) graphics_draw_pixel(ctx, GPoint(x0 + x, y0 + h - 1 - j));
    }
  }
}

char ui_day_letter(uint16_t day_index) { return "MTWTFSS"[jdv_weekday(day_index)]; }
