// draw.c: shared drawing helpers.
#include "ui.h"

// Pebble draws a font's glyphs lower in its box than CSS does; dy moves the
// box up so glyphs land where the mockup's line boxes put them.
static const struct {
  const char *key;
  int8_t dy;
} FONTS[F_COUNT] = {
  [F14] = { FONT_KEY_GOTHIC_14, -1 },
  [F14B] = { FONT_KEY_GOTHIC_14_BOLD, -1 },
  [F18] = { FONT_KEY_GOTHIC_18, -3 },
  [F18B] = { FONT_KEY_GOTHIC_18_BOLD, -3 },
  [F24B] = { FONT_KEY_GOTHIC_24_BOLD, -4 },
  [F28B] = { FONT_KEY_GOTHIC_28_BOLD, -5 },
};

GFont ui_font(JdvFont f) { return fonts_get_system_font(FONTS[f].key); }

void ui_text(GContext *ctx, const char *s, JdvFont f, int x, int y, int w, GTextAlignment a,
             GColor c) {
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, s, ui_font(f), GRect(x, y + FONTS[f].dy, w, 40),
                     GTextOverflowModeTrailingEllipsis, a, NULL);
}

int ui_para(GContext *ctx, const char *s, JdvFont f, int x, int y, int w, GColor c) {
  GRect r = GRect(x, y + FONTS[f].dy, w, 228);
  GSize sz = graphics_text_layout_get_content_size(s, ui_font(f), r, GTextOverflowModeWordWrap,
                                                   GTextAlignmentLeft);
  graphics_context_set_text_color(ctx, c);
  graphics_draw_text(ctx, s, ui_font(f), r, GTextOverflowModeWordWrap, GTextAlignmentLeft, NULL);
  return sz.h;
}

int ui_text_width(const char *s, JdvFont f) {
  GSize sz = graphics_text_layout_get_content_size(s, ui_font(f), GRect(0, 0, 400, 40),
                                                   GTextOverflowModeTrailingEllipsis,
                                                   GTextAlignmentLeft);
  return sz.w;
}

void ui_header(GContext *ctx, const char *title, const char *right) {
  ui_text(ctx, title, F18B, JDV_MARGIN, 3, 200 - 2 * JDV_MARGIN, GTextAlignmentLeft, JDV_C_TEXT);
  if (right) {
    ui_text(ctx, right, F14, JDV_MARGIN, 6, 200 - 2 * JDV_MARGIN, GTextAlignmentRight,
            JDV_C_SECONDARY);
  }
}

void ui_footer(GContext *ctx, const char *text, bool black, bool more) {
  if (text && text[0]) {
    ui_text(ctx, text, F14, JDV_MARGIN, JDV_FOOTER_Y, 200 - 2 * JDV_MARGIN - (more ? 14 : 0),
            GTextAlignmentLeft, black ? JDV_C_TEXT : JDV_C_SECONDARY);
  }
  if (more) {  // "more pages" arrow (▾ is not in the system fonts)
    GPoint pts[3] = { { 182, 205 }, { 192, 205 }, { 187, 211 } };
    GPathInfo info = { .num_points = 3, .points = pts };
    GPath *p = gpath_create(&info);
    graphics_context_set_fill_color(ctx, JDV_C_TEXT);
    gpath_draw_filled(ctx, p);
    gpath_destroy(p);
  }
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
