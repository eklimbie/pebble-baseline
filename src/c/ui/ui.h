// ui.h: windows and shared drawing helpers (DESIGN.md §7).
#pragma once

#include <pebble.h>

#include "../model.h"
#include "../theme.h"

typedef enum { F14 = 0, F14B, F18, F18B, F24B, F28B, F_COUNT } JdvFont;

GFont ui_font(JdvFont f);
// Draws text whose line box starts at y, as positioned in the mockup HTML.
void ui_text(GContext *ctx, const char *s, JdvFont f, int x, int y, int w, GTextAlignment a,
             GColor c);
// Wrapped paragraph; returns its height.
int ui_para(GContext *ctx, const char *s, JdvFont f, int x, int y, int w, GColor c);
int ui_text_width(const char *s, JdvFont f);
void ui_header(GContext *ctx, const char *title, const char *right);
void ui_footer(GContext *ctx, const char *text, bool black, bool more);
void ui_hatch(GContext *ctx, GRect r);
void ui_rect(GContext *ctx, GRect r, GColor c);
void ui_outline(GContext *ctx, GRect r, int width, GColor c);
char ui_day_letter(uint16_t day_index);

// Windows.
void home_push(void);
void home_redraw(void);
void home_destroy(void);
void detail_push(JdvMetric m);
void menu_push(void);
void menu_redraw(void);
void about_push(void);
void saving_push(void);    // the wakeup's screen
void saving_redraw(void);
void saving_finish(void);  // bar full, just before the app exits

// Detail pages (pages.c).
int pages_count(JdvMetric m);
void pages_draw(GContext *ctx, JdvMetric m, int page);
