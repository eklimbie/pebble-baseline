// ui.h: windows and shared drawing helpers (DESIGN.md §7).
//
// Each window file has a *_push that creates its window, with load and unload
// handlers that create and destroy its layers (home.c explains the pattern).
// In a launch (§3): step 4, the screens (saving.c in a wakeup run).
// Spec: §7; D-90 and D-91 (type scale, Text Size), D-92 to D-98 (layout,
// motion, touch).
// Owns: draw.c's fonts are system fonts: nothing to free.
#pragma once

#include <pebble.h>

#include "../model.h"
#include "../theme.h"

// Text roles (§7.13, D-90). Each role has a Gothic font per Text Size; layouts are
// built from these fonts' measured text, never from fixed positions (D-91).
typedef enum {
  TX_TITLE,       // screen title: "Last 7 days", detail titles, menu header
  TX_META,        // header right: date range, "Last 7 nights", "3 days so far"
  TX_LABEL,       // home row label and qualifier
  TX_VALUE,       // home row value, numbers
  TX_WORDS,       // home row value in words (Trends only, learning)
  TX_HEADLINE,    // detail headline, numbers
  TX_HEADLINE_W,  // detail headline in words; centred titles (Saving, Paused)
  TX_SUB,         // the line under a headline, its suffix ("a night"), small labels
  TX_FOOTER,      // page footers
  TX_CHART,       // axis ticks, day letters, legends
  TX_CHART_B,     // today's day letter
  TX_BODY,        // accuracy pages, About
  TX_MENU_T,      // menu row title, home "Options"
  TX_MENU_S,      // menu row subtitle
  TX_HINT,        // "Select: options"
  TX_COUNT
} JdvTextRole;

// Reads the Text Size once (it does not change while the app runs) and picks the fonts.
void ui_init(void);
int ui_size(void);  // 0 Medium (also Small), 1 Large, 2 ExtraLarge
GFont ui_font(JdvTextRole r);
int ui_line_h(JdvTextRole r);                          // one line (the font's size)
int ui_desc(JdvTextRole r);  // how far descenders draw below the line (2-4 px)
int ui_caps_mid(JdvTextRole r);  // the middle of the capitals, from the top of the line
int ui_width(const char *s, JdvTextRole r);            // on one line
int ui_height(const char *s, JdvTextRole r, int w);    // word-wrapped to w
int ui_height_max(const char *s, JdvTextRole r, int w, int lines);  // at most `lines`
int ui_balanced_w(const char *s, JdvTextRole r, int w);  // even lines when it wraps
// One line with an ellipsis if too long; returns the line's height.
int ui_text(GContext *ctx, const char *s, JdvTextRole r, int x, int y, int w, GTextAlignment a,
            GColor c);
// Wrapped text; returns its height. ui_para_max stops at `lines` with an ellipsis.
int ui_para(GContext *ctx, const char *s, JdvTextRole r, int x, int y, int w, GTextAlignment a,
            GColor c);
int ui_para_max(GContext *ctx, const char *s, JdvTextRole r, int x, int y, int w, int lines,
                GTextAlignment a, GColor c);
// Title with the meta on its right when both fit on one line, else on a line below.
// w is the text width (the layer's width less the margins). ctx NULL only measures.
int ui_header(GContext *ctx, int y, int w, const char *title, const char *meta);
void ui_hatch(GContext *ctx, GRect r);
void ui_rect(GContext *ctx, GRect r, GColor c);
void ui_outline(GContext *ctx, GRect r, int width, GColor c);
char ui_day_letter(uint16_t day_index);

// Windows.
void home_push(void);
void home_redraw(void);
void home_destroy(void);
void detail_push(JdvMetric m);
void detail_refresh(void);  // the data or settings changed while a detail is open
void menu_push(void);
void menu_redraw(void);
void about_push(void);
void saving_push(void);    // the wakeup's screen
void saving_redraw(void);
void saving_finish(void);  // bar full, just before the app exits

// Detail pages (pages.c): every page is one screen (D-94, D-95).
#define JDV_MAX_PAGES 12
int pages_layout(JdvMetric m, GSize screen);  // builds the pages; returns their count
void pages_draw(GContext *ctx, int page, GSize screen);
