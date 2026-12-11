// pages.c: the detail pages (§7.3–§7.6).
//
// Every page is one screen (D-94). A page is placed from measured text: header,
// headline block, then the chart in the room left above the axis and footer. When
// that room is below the chart's minimum, the page splits into a text page and a
// chart page; accuracy text splits at paragraphs (D-95). The data the charts need is
// read once per layout into s_c, so drawing a page (every frame of a page change)
// only draws (D-96). Horizontal chart positions are the mockup's (they do not depend
// on the text size); vertical ones follow the room each page has.
//
// In a launch (§3): step 4: detail.c asks it to lay out and draw a metric's pages.
// Spec: §7.3–§7.6; D-28, D-30, D-52, D-55, D-94, D-95, D-96.
// Owns: no heap memory: the page list and the chart data (s_c) are static.
#include "ui.h"

#define M JDV_MARGIN
#define LEFT GTextAlignmentLeft
#define RIGHT GTextAlignmentRight
#define CENTER GTextAlignmentCenter

typedef enum {
  K_STEPS_WEEK, K_STEPS_WEEKS, K_SLEEP_WEEK, K_SLEEP_WEEKS, K_RHR, K_STILL_TODAY, K_STILL_WEEK,
  K_ACCURACY,
} Kind;
typedef enum { P_ALL, P_TEXT, P_CHART } Part;
typedef struct {
  uint8_t kind, part;
  uint16_t from, to;  // accuracy pages: their range of the text
} Page;

static Page s_pages[JDV_MAX_PAGES];
static int s_n;

#define TL_TODAY_W 182  // timeline pixels inside the border (184 - 2)
#define TL_WEEK_W 166   // (168 - 2)
#define PARA_GAP 6
static const char ACC_TITLE[] = "How accurate is this?";

// Everything the pages draw, read from the model once per layout.
static struct {
  JdvDetailText t;
  bool trends_only, hide_nights, note, age60;
  uint16_t today;
  // Steps: today-7 .. today.
  uint32_t steps[8], vmax;
  uint16_t zlo[8], zhi[8];
  bool worn[8];
  bool travel[8];  // JDV_DF_TRAVEL: drawn grey
  int32_t weeks[12];  // weekly steps or sleep
  // Sleep: nights waking today-6 .. today.
  bool has[7];
  int16_t ss[7], se[7];
  int avg_n, avg_s, avg_e, spread;
  bool sleep_ok;
  int sleep_need, bed_mean, sleep_mean;
  // Resting HR: 90 nights.
  uint8_t rhr[90];
  int rmin, rmax;
  bool range_ok;
  int range_lo, range_hi;
  char rhr_note[112];  // the elevation note, when note is set
  // Still time: the dominant state under each pixel.
  uint8_t tl_today[TL_TODAY_W];
  int now_min;
  bool no_data;
  uint8_t tl_week[7][TL_WEEK_W];
  bool week_ok[7];
  bool still_ok;
  int still_need, spells_x10;
  char acc[400];
  int16_t acc_title_w;      // balanced width of the accuracy title
  const char *fw_s[4];      // footers measured in this layout, and their balanced widths
  int16_t fw[4];
  uint8_t n_fw;
} s_c;

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

static const JdvDay *day_at(int di) {
  if (di < 0) return NULL;
  return jdv_find_day(g_model->days, g_model->n_days, (uint16_t)di);
}

// Each pixel covers ~6 minutes: it shows its dominant state, so single fidget minutes do
// not turn the bar into noise. Ties go to the later state in this order: none, moving,
// still, long, sleep, future.
static void timeline_px(const uint8_t *tl, int w, uint8_t *out) {
  const int from = 360, to = 1440;
  for (int px = 0; px < w; px++) {
    uint8_t cnt[JDV_TL_FUTURE + 1] = { 0 };
    int m0 = from + px * (to - from) / w, m1 = from + (px + 1) * (to - from) / w;
    for (int k = m0; k < m1 && k < JDV_MIN_PER_DAY; k++) {
      if (tl[k] <= JDV_TL_FUTURE) cnt[tl[k]]++;
    }
    uint8_t st = JDV_TL_NONE;
    for (uint8_t k = 1; k <= JDV_TL_FUTURE; k++) if (cnt[k] >= cnt[st]) st = k;
    out[px] = st;
  }
}

static void fill(JdvMetric m) {
  const JdvSummary *s = &g_model->sum;
  s_c.trends_only = g_settings.trends_only;
  s_c.hide_nights = g_settings.hide_nights;
  s_c.age60 = g_settings.age60;
  s_c.note = s->rhr_elevated;
  if (s_c.note) jdv_fmt_rhr_note(s_c.rhr_note, sizeof(s_c.rhr_note));
  s_c.today = g_model->today;
  s_c.n_fw = 0;
  jdv_detail_text(s, &g_model->today_still, m, s_c.trends_only, &s_c.t);
  snprintf(s_c.acc, sizeof(s_c.acc), "%s", jdv_accuracy_text(m));
  const int today = g_model->today;
  switch (m) {
    case JDV_METRIC_STEPS:
      s_c.vmax = 1000;
      for (int i = 0; i < 8; i++) {
        const JdvDay *d = day_at(today - 7 + i);
        s_c.steps[i] = d ? d->steps : 0;
        s_c.zlo[i] = d ? d->zone_low : 0;
        s_c.zhi[i] = d ? d->zone_high : 0;
        s_c.worn[i] = d && d->worn_minutes;
        s_c.travel[i] = d && (d->flags & JDV_DF_TRAVEL);
        if (s_c.steps[i] > s_c.vmax) s_c.vmax = s_c.steps[i];
        if (s_c.zhi[i] > s_c.vmax) s_c.vmax = s_c.zhi[i];
      }
      s_c.vmax = s_c.vmax * 106 / 100;
      jdv_weekly_steps(g_model->days, g_model->n_days, g_model->today, s_c.weeks);
      break;
    case JDV_METRIC_SLEEP: {
      int32_t ss = 0, se = 0;
      s_c.avg_n = 0;
      for (int r = 0; r < 7; r++) {
        const JdvDay *d = day_at(today - 6 + r);
        s_c.has[r] = d && (d->flags & JDV_DF_MAIN_SLEEP);
        s_c.ss[r] = s_c.has[r] ? d->sleep_start : 0;
        s_c.se[r] = s_c.has[r] ? d->sleep_end : 0;
        if (s_c.has[r]) { ss += d->sleep_start; se += d->sleep_end; s_c.avg_n++; }
      }
      s_c.avg_s = s_c.avg_n ? ss / s_c.avg_n : 0;
      s_c.avg_e = s_c.avg_n ? se / s_c.avg_n : 0;
      s_c.spread = s->wake_spread_min;
      s_c.sleep_ok = s->sleep_ok;
      s_c.sleep_need = s->sleep_need;
      s_c.bed_mean = s->bed_mean_min;
      s_c.sleep_mean = s->sleep_mean_min;
      jdv_weekly_sleep(g_model->days, g_model->n_days, g_model->today, s_c.weeks);
      break;
    }
    case JDV_METRIC_RHR:
      s_c.rmin = 255;
      s_c.rmax = 0;
      for (int i = 0; i < 90; i++) {
        const JdvDay *d = day_at(today - 89 + i);
        s_c.rhr[i] = d && (d->flags & JDV_DF_RHR_VALID) ? d->rhr_bpm : 0;
        if (!s_c.rhr[i]) continue;
        if (s_c.rhr[i] < s_c.rmin) s_c.rmin = s_c.rhr[i];
        if (s_c.rhr[i] > s_c.rmax) s_c.rmax = s_c.rhr[i];
      }
      s_c.range_ok = s->range_ok;
      s_c.range_lo = s->range_lo;
      s_c.range_hi = s->range_hi;
      if (s_c.range_ok) {
        if (s_c.range_lo < s_c.rmin) s_c.rmin = s_c.range_lo;
        if (s_c.range_hi > s_c.rmax) s_c.rmax = s_c.range_hi;
      }
      break;
    default: {
      const uint8_t *tl = g_model->timeline[JDV_TIMELINE_DAYS - 1];
      timeline_px(tl, TL_TODAY_W, s_c.tl_today);
      s_c.now_min = g_model->now_min;
      s_c.no_data = false;
      for (int i = 360; i < (s_c.now_min < 1440 ? s_c.now_min : 1440); i++) {
        if (tl[i] == JDV_TL_NONE) { s_c.no_data = true; break; }
      }
      for (int r = 0; r < 7; r++) {
        s_c.week_ok[r] = g_model->timeline_ok[r];
        if (s_c.week_ok[r]) timeline_px(g_model->timeline[r], TL_WEEK_W, s_c.tl_week[r]);
      }
      s_c.still_ok = s->still_ok;
      s_c.still_need = s->still_need;
      s_c.spells_x10 = s->spells_x10;
      break;
    }
  }
}

// ------------------------------------------------------------ shared parts

static void titles(Kind k, const char **title, const char **meta) {
  switch (k) {
    case K_STEPS_WEEKS: *title = "Steps"; *meta = "12 weeks"; break;
    case K_SLEEP_WEEKS: *title = "Sleep"; *meta = "Last 7 nights"; break;
    case K_STILL_WEEK: *title = "Still time"; *meta = "Last 7 days"; break;
    case K_ACCURACY: *title = ACC_TITLE; *meta = NULL; break;
    default: *title = s_c.t.title; *meta = s_c.t.header_right; break;
  }
}

static int header(GContext *ctx, Kind k, int w) {
  const char *t, *m;
  titles(k, &t, &m);
  return ui_header(ctx, 0, w, t, m);
}

// A day letter centred at cx, its glyphs centred on cy.
static void letter(GContext *ctx, uint16_t di, int cx, int cy, bool bold) {
  char s[2] = { ui_day_letter(di), 0 };
  JdvTextRole r = bold ? TX_CHART_B : TX_CHART;
  ui_text(ctx, s, r, cx - 10, cy - ui_caps_mid(r), 20, CENTER, JDV_C_TEXT);
}

// Labels centred at the given x positions.
static int ticks(GContext *ctx, int y, const char *const *labels, const int *xs, int n) {
  for (int k = 0; k < n; k++) {
    ui_text(ctx, labels[k], TX_CHART, xs[k] - 12, y, 24, CENTER, JDV_C_TEXT);
  }
  return ui_line_h(TX_CHART);
}

static int ends(GContext *ctx, int y, int w, const char *left, const char *right) {
  ui_text(ctx, left, TX_CHART, M, y, w, LEFT, JDV_C_TEXT);
  ui_text(ctx, right, TX_CHART, M, y, w, RIGHT, JDV_C_TEXT);
  return ui_line_h(TX_CHART);
}

// The footer leaves room at its right for the "more below" arrow.
// A footer keeps clear of the arrow at its right (JDV_IND_W); if it wraps, its lines are
// balanced. Widths are measured once per layout (D-96), not on every frame of a page change.
static int footer(GContext *ctx, int y, int w, const char *s) {
  int bw = -1;
  for (int i = 0; i < s_c.n_fw && bw < 0; i++) {
    if (s_c.fw_s[i] == s) bw = s_c.fw[i];
  }
  if (bw < 0) {
    bw = ui_balanced_w(s, TX_FOOTER, w - JDV_IND_W);
    if (s_c.n_fw < 4) {
      s_c.fw_s[s_c.n_fw] = s;
      s_c.fw[s_c.n_fw++] = bw;
    }
  }
  return ui_para(ctx, s, TX_FOOTER, M, y, bw, LEFT, JDV_C_TEXT);
}

// ------------------------------------------------------------ text blocks (ctx NULL: measure)

// Room between text and the chart under it: the last line's descenders, then INK_GAP.
#define INK_GAP 3
static int gap_below(JdvTextRole last) { return ui_desc(last) + INK_GAP; }

static int page1_text(GContext *ctx, int y, int w) {
  const JdvDetailText *t = &s_c.t;
  JdvTextRole hr = t->headline_words ? TX_HEADLINE_W : TX_HEADLINE;
  int h = ui_para(ctx, t->headline, hr, M, y, w, LEFT, JDV_C_TEXT);
  if (t->headline_suffix) {
    int hw = ui_width(t->headline, hr), sh = ui_line_h(TX_SUB);
    if (h == ui_line_h(hr) && hw + ui_width(t->headline_suffix, TX_SUB) <= w) {
      ui_text(ctx, t->headline_suffix, TX_SUB, M + hw, y + h - sh - 1, w - hw, LEFT, JDV_C_TEXT);
    } else {
      const char *s = t->headline_suffix;
      while (*s == ' ') s++;
      h += ui_para(ctx, s, TX_SUB, M, y + h, w, LEFT, JDV_C_TEXT);
    }
  }
  h += ui_para(ctx, t->sub, TX_SUB, M, y + h, w, LEFT, JDV_C_TEXT);
  return h + gap_below(TX_SUB);
}

static int sleep_weeks_text(GContext *ctx, int y, int w) {
  int y0 = y;
  if (!s_c.sleep_ok) {
    char b[32];
    jdv_fmt_count(b, sizeof(b), s_c.sleep_need, "more night", "more nights");
    y += ui_para(ctx, b, TX_HEADLINE_W, M, y, w, LEFT, JDV_C_TEXT);
    y += ui_para(ctx, "until your weekly average", TX_SUB, M, y, w, LEFT, JDV_C_TEXT);
    return y - y0 + gap_below(TX_SUB);
  } else if (s_c.trends_only) {
    y += ui_para(ctx, "Time in bed is longer than estimated sleep, as is usual for wrist trackers.",
                 TX_SUB, M, y, w, LEFT, JDV_C_TEXT);
    return y - y0 + gap_below(TX_SUB);
  } else {
    char hm[16], b[24];
    y += ui_text(ctx, "Time in bed", TX_SUB, M, y, w, LEFT, JDV_C_TEXT);
    jdv_fmt_hm(hm, sizeof(hm), s_c.bed_mean, 15);
    snprintf(b, sizeof(b), "≈%s", hm);
    y += ui_text(ctx, b, TX_VALUE, M, y, w, LEFT, JDV_C_TEXT);
    y += ui_text(ctx, "Estimated sleep", TX_SUB, M, y, w, LEFT, JDV_C_TEXT);
    jdv_fmt_hm(hm, sizeof(hm), s_c.sleep_mean, 15);
    snprintf(b, sizeof(b), "≈%s", hm);
    y += ui_text(ctx, b, TX_VALUE, M, y, w, LEFT, JDV_C_TEXT);
  }
  return y - y0 + 4;  // "≈7 h 30 m" has no descenders
}

static int still_week_text(GContext *ctx, int y, int w) {
  char b[32];
  if (!s_c.still_ok) {
    jdv_fmt_count(b, sizeof(b), s_c.still_need, "more day", "more days");
  } else if (s_c.trends_only) {
    snprintf(b, sizeof(b), "%s", s_c.t.headline);
  } else {
    char n[8];
    jdv_fmt_spells(n, sizeof(n), s_c.spells_x10);
    snprintf(b, sizeof(b), "%s spells a day", n);
  }
  return ui_para(ctx, b, TX_HEADLINE_W, M, y, w, LEFT, JDV_C_TEXT) + gap_below(TX_HEADLINE_W);
}

static int text_block(GContext *ctx, Kind k, int y, int w) {
  switch (k) {
    case K_STEPS_WEEKS:
      return ui_para(ctx, "Weekly average", TX_SUB, M, y, w, LEFT, JDV_C_TEXT) + gap_below(TX_SUB);
    case K_SLEEP_WEEKS: return sleep_weeks_text(ctx, y, w);
    case K_STILL_WEEK: return still_week_text(ctx, y, w);
    default: return page1_text(ctx, y, w);
  }
}

// ------------------------------------------------------------ bottom blocks: axis and footer

static const char *const SLEEP_AX[] = { "22", "2", "6", "10" };
static const int SLEEP_AXX[] = { 24, 80, 136, 190 };
static const char *const DAY_AX[] = { "6", "12", "18", "24" };
static const int TODAY_AXX[] = { 10, 69, 130, 189 };
static const int WEEK_AXX[] = { 26, 80, 136, 189 };

static int bottom_block(GContext *ctx, Kind k, int y, int w) {
  int y0 = y;
  switch (k) {
    case K_STEPS_WEEK:
      for (int i = 0; i < 8; i++) {
        letter(ctx, (uint16_t)(s_c.today - 7 + i), 23 + 22 * i, y + ui_caps_mid(TX_CHART),
               i == 7);
      }
      y += ui_line_h(TX_CHART) + 2;
      y += footer(ctx, y, w, s_c.t.footer);
      break;
    case K_SLEEP_WEEK:
      y += ticks(ctx, y, SLEEP_AX, SLEEP_AXX, 4) + 2;
      y += footer(ctx, y, w, s_c.t.footer);
      break;
    case K_RHR:
      if (s_c.note) {
        y += footer(ctx, y, w, s_c.rhr_note);
      } else {
        y += ends(ctx, y, w, "90 nights ago", "now") + 2;
        y += footer(ctx, y, w, s_c.t.footer);
      }
      break;
    case K_STILL_TODAY:
      y += footer(ctx, y, w, s_c.t.footer);
      break;
    case K_STEPS_WEEKS:
      y += ends(ctx, y, w, "12 weeks ago", "this week") + 2;
      y += footer(ctx, y, w,
                  s_c.trends_only ? "Grey band: reference range"
                  : s_c.age60     ? "Band: 6–8k reference"
                                  : "Band: 7–10k reference");
      break;
    case K_SLEEP_WEEKS:
      y += ends(ctx, y, w, "12 weeks ago", "this week") + 2;
      y += footer(ctx, y, w, s_c.trends_only ? "Grey band: guideline range" : "Grey band: 7–9 h");
      break;
    case K_STILL_WEEK:
      y += ticks(ctx, y, DAY_AX, WEEK_AXX, 4) + 2;
      y += footer(ctx, y, w, "Green: long spells (60+ min)");
      break;
    default:
      break;
  }
  return y - y0;
}

// ------------------------------------------------------------ charts

static void steps_week_chart(GContext *ctx, GRect r) {
  const int base = r.origin.y + r.size.h - 1, H = r.size.h - 4;
  const uint32_t vmax = s_c.vmax;
#define SY(v) (base - (int)((uint32_t)(v) * H / vmax))
  // Zone band: each day's own zone, so the band and "N of 7" always agree.
  for (int i = 0; i < 8; i++) {
    if (!s_c.zlo[i]) continue;
    int x0 = i ? 12 + 22 * i : M;
    int x1 = i == 7 ? 192 : 12 + 22 * (i + 1);
    int y0 = SY(s_c.zhi[i]), y1 = SY(s_c.zlo[i]);
    ui_rect(ctx, GRect(x0, y0, x1 - x0, y1 - y0 < 2 ? 2 : y1 - y0), JDV_C_BAND);
  }
  for (int i = 0; i < 8; i++) {
    if (!s_c.worn[i]) continue;
    int x = 16 + 22 * i, y = SY(s_c.steps[i]), h = base - y;
    // A travel day (not 24 h ± 1) is grey: it counts in no average (D-112).
    GColor c = s_c.travel[i] ? JDV_C_MUTED : JDV_C_ACCENT;
    if (i == 7 && h >= 5) {  // today: outlined partial bar
      ui_rect(ctx, GRect(x, y, 15, h), JDV_C_BG);
      ui_outline(ctx, GRect(x, y, 15, h + 1), 2, c);
    } else {
      ui_rect(ctx, GRect(x, y, 15, h < 1 ? 1 : h), c);
    }
  }
#undef SY
  ui_rect(ctx, GRect(M, base, 184, 1), JDV_C_TEXT);
}

static void steps_weeks_chart(GContext *ctx, GRect r) {
  const int lh = ui_line_h(TX_CHART);
  const int blo = s_c.age60 ? 6000 : 7000, bhi = s_c.age60 ? 8000 : 10000;
  int vlo = blo, vhi = bhi;
  for (int i = 0; i < 12; i++) {
    if (s_c.weeks[i] < 0) continue;
    if (s_c.weeks[i] < vlo) vlo = s_c.weeks[i];
    if (s_c.weeks[i] > vhi) vhi = s_c.weeks[i];
  }
  vlo -= 600;
  vhi += 300;
  const int axis = r.origin.y + r.size.h - 1;
  const int top = r.origin.y + lh + 2, bot = axis - lh - 4;
#define WY(v) (bot - (int)(((int32_t)(v) - vlo) * (bot - top) / (vhi - vlo)))
  int yb0 = WY(bhi), yb1 = WY(blo);
  ui_rect(ctx, GRect(M, yb0, 184, yb1 - yb0), JDV_C_BAND);
  if (!s_c.trends_only) {
    char s[8];
    snprintf(s, sizeof(s), "%dk", bhi / 1000);
    ui_text(ctx, s, TX_CHART, M, yb0 - lh - 1, 184, RIGHT, JDV_C_TEXT);
    snprintf(s, sizeof(s), "%dk", blo / 1000);
    ui_text(ctx, s, TX_CHART, M, yb1 + 1, 184, RIGHT, JDV_C_TEXT);
  }
  graphics_context_set_stroke_color(ctx, JDV_C_ACCENT);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_context_set_fill_color(ctx, JDV_C_ACCENT);
  GPoint prev = GPoint(-1, -1);
  for (int i = 0; i < 12; i++) {
    if (s_c.weeks[i] < 0) { prev = GPoint(-1, -1); continue; }
    GPoint p = GPoint(15 + i * 155 / 10, WY(s_c.weeks[i]));
    if (prev.x >= 0) graphics_draw_line(ctx, prev, p);
    prev = p;
  }
  for (int i = 0; i < 12; i++) {
    if (s_c.weeks[i] < 0) continue;
    graphics_fill_circle(ctx, GPoint(15 + i * 155 / 10, WY(s_c.weeks[i])), i == 11 ? 3 : 2);
  }
#undef WY
  graphics_context_set_stroke_width(ctx, 1);
  ui_rect(ctx, GRect(M, axis, 184, 1), JDV_C_TEXT);
}

static int sleep_x(int min) {  // minutes from midnight of the wake date; axis 22:00–10:00
  return clampi(24 + (min + 120) * 14 / 60, 24, 192);
}

static void sleep_grid(GContext *ctx, GRect r) {
  for (int k = 0; k < 4; k++) ui_rect(ctx, GRect(24 + 56 * k, r.origin.y, 1, r.size.h), JDV_C_BAND);
}

static void sleep_week_chart(GContext *ctx, GRect r) {
  const int y0 = r.origin.y, h = r.size.h;
  if (s_c.hide_nights) {
    // "Morning lock" (D-28): only the average window and the spread.
    sleep_grid(ctx, r);
    if (s_c.avg_n) {
      int ms = s_c.avg_s, me = s_c.avg_e, sp = s_c.spread;
      ui_rect(ctx, GRect(sleep_x(me - sp), y0 + 3, sleep_x(me + sp) - sleep_x(me - sp), h - 6),
              JDV_C_BAND);
      int bh = h * 30 / 106;
      ui_rect(ctx, GRect(sleep_x(ms), y0 + (h - bh) / 2, sleep_x(me) - sleep_x(ms), bh), JDV_C_ACCENT);
      const char *lbl = "Average of 7 nights";
      ui_rect(ctx, GRect(26, y0 + 4, ui_width(lbl, TX_CHART) + 4, ui_line_h(TX_CHART) + 1), JDV_C_BG);
      ui_text(ctx, lbl, TX_CHART, 28, y0 + 4, 160, LEFT, JDV_C_TEXT);
    }
    return;
  }
  for (int row = 0; row < 7; row++) {
    int top = y0 + h * row / 7, pitch = y0 + h * (row + 1) / 7 - top;
    int bh = pitch * 2 / 3 < 4 ? 4 : pitch * 2 / 3;
    int by = top + (pitch - bh) / 2;
    letter(ctx, (uint16_t)(s_c.today - 6 + row), 15, by + bh / 2, row == 6);
    if (!s_c.has[row]) continue;
    int xs = sleep_x(s_c.ss[row]), xe = sleep_x(s_c.se[row]);
    ui_rect(ctx, GRect(xs, by, xe - xs, bh), JDV_C_ACCENT);
  }
  sleep_grid(ctx, r);  // over the bars, as in the mockup
}

static void sleep_weeks_chart(GContext *ctx, GRect r) {
  const int base = r.origin.y + r.size.h - 1, span = r.size.h - 2;  // 5 h at base, 10 h at top
#define HY(min) (base - ((min) - 300) * span / 300)
  ui_rect(ctx, GRect(M, HY(540), 184, HY(420) - HY(540)), JDV_C_BAND);
  for (int i = 0; i < 12; i++) {
    if (s_c.weeks[i] < 0) continue;
    int y = clampi(HY((int)s_c.weeks[i]), r.origin.y, base - 1);
    ui_rect(ctx, GRect(15 + i * 29 / 2, y, 10, base - y), JDV_C_ACCENT);
  }
#undef HY
  ui_rect(ctx, GRect(M, base, 184, 1), JDV_C_TEXT);
}

static void rhr_chart(GContext *ctx, GRect r) {
  if (s_c.rmax == 0) return;
  const int top = r.origin.y + 4, bot = r.origin.y + r.size.h - 4;
  int span = s_c.rmax - s_c.rmin + 2;
  int ppb10 = (bot - top) * 10 / span;  // tenths of a pixel per bpm
  if (ppb10 > 60) ppb10 = 60;
  int vmid10 = (s_c.rmin + s_c.rmax) * 5, ymid = (top + bot) / 2;
#define RY(v) (ymid + ((vmid10 - (v) * 10) * ppb10) / 100)
  if (s_c.range_ok) {
    int y0 = RY(s_c.range_hi) - ppb10 / 20, y1 = RY(s_c.range_lo) + ppb10 / 20;
    ui_rect(ctx, GRect(M, y0, 184, y1 - y0 + 1), JDV_C_BAND);
  }
  for (int pass = 0; pass < 2; pass++) {
    graphics_context_set_fill_color(ctx, pass ? JDV_C_ACCENT : JDV_C_TEXT);
    for (int i = pass ? 83 : 0; i < (pass ? 90 : 83); i++) {
      if (!s_c.rhr[i]) continue;
      graphics_fill_circle(ctx, GPoint(11 + 2 * i, RY(s_c.rhr[i])), pass ? 3 : 1);
    }
  }
#undef RY
}

static GColor state_color(uint8_t st) {
  switch (st) {
    case JDV_TL_LONG: return JDV_C_ACCENT;
    case JDV_TL_STILL: return JDV_C_BAND;
    case JDV_TL_SLEEP: return JDV_C_MUTED;
    default: return JDV_C_BG;
  }
}

// One day's timeline (06:00–24:00) from its pixel states, inside r with a 1 px border.
static void timeline(GContext *ctx, GRect r, const uint8_t *px, int now_min) {
  ui_outline(ctx, r, 1, JDV_C_TEXT);
  int x0 = r.origin.x + 1, y0 = r.origin.y + 1, w = r.size.w - 2, h = r.size.h - 2;
  int run_start = 0, future_x = -1;
  for (int i = 1; i <= w; i++) {
    if (i < w && px[i] == px[run_start]) continue;
    uint8_t st = px[run_start];
    if (st == JDV_TL_FUTURE) {
      if (future_x < 0) future_x = run_start;
    } else {
      ui_rect(ctx, GRect(x0 + run_start, y0, i - run_start, h), state_color(st));
      if (st == JDV_TL_NONE) {  // no data: a dotted mid line
        graphics_context_set_stroke_color(ctx, JDV_C_BAND);
        for (int x = run_start; x < i; x += 2) graphics_draw_pixel(ctx, GPoint(x0 + x, y0 + h / 2));
      }
    }
    run_start = i;
  }
  if (future_x >= 0) ui_hatch(ctx, GRect(x0 + future_x, y0, w - future_x, h));
  if (now_min >= 360 && now_min <= 1440) {
    int x = x0 + (now_min - 360) * w / 1080;
    ui_rect(ctx, GRect(x - 1, r.origin.y - 5, 2, r.size.h + 10), JDV_C_TEXT);
  }
}

static int legend_item(GContext *ctx, int x, int y, const char *label, uint8_t st) {
  const int lh = ui_line_h(TX_CHART);
  GRect sq = GRect(x, y + (lh - 11) / 2 + 2, 11, 11);
  if (ctx) {
    if (st == JDV_TL_MOVING) ui_outline(ctx, sq, 1, JDV_C_TEXT);
    else if (st == JDV_TL_NONE) {
      ui_outline(ctx, sq, 1, JDV_C_BAND);
      graphics_context_set_stroke_color(ctx, JDV_C_BAND);
      for (int k = 1; k < 11; k += 2) graphics_draw_pixel(ctx, GPoint(x + k, sq.origin.y + 5));
    } else ui_rect(ctx, sq, state_color(st));
  }
  ui_text(ctx, label, TX_CHART, x + 15, y, 80, LEFT, JDV_C_TEXT);
  return lh + 3;
}

// Today's timeline, its axis and legend: a block of fixed height at the top of r
// (ctx NULL: measures it).
static int still_today_block(GContext *ctx, GRect r) {
  int y = r.origin.y;
  if (s_c.trends_only) {
    y += ui_text(ctx, "Today so far", TX_CHART, M, y, 184, LEFT, JDV_C_TEXT) + 2;
  }
  y += 5;  // the now line reaches 5 px above the bar
  if (ctx) timeline(ctx, GRect(M, y, 184, 28), s_c.tl_today, s_c.now_min);
  y += 28 + 3;
  y += ticks(ctx, y, DAY_AX, TODAY_AXX, 4) + 6;
  int row = legend_item(ctx, M, y, "long spell", JDV_TL_LONG);
  legend_item(ctx, 100, y, "still", JDV_TL_STILL);
  y += row;
  legend_item(ctx, M, y, "moving", JDV_TL_MOVING);
  legend_item(ctx, 100, y, "asleep", JDV_TL_SLEEP);
  y += row;
  if (s_c.no_data) y += legend_item(ctx, M, y, "no data", JDV_TL_NONE);
  return y - r.origin.y;
}

static void still_week_chart(GContext *ctx, GRect r) {
  for (int row = 0; row < 7; row++) {
    int top = r.origin.y + r.size.h * row / 7;
    int pitch = r.origin.y + r.size.h * (row + 1) / 7 - top;
    int th = pitch - 6 < 6 ? 6 : pitch - 6;
    letter(ctx, (uint16_t)(s_c.today - 7 + row), 15, top + th / 2, false);
    if (s_c.week_ok[row]) timeline(ctx, GRect(24, top, 168, th), s_c.tl_week[row], -1);
  }
}

static int chart_min(Kind k) {
  switch (k) {
    case K_STEPS_WEEK: return 70;  // the 1,000-step zone band stays about 6 px tall
    case K_SLEEP_WEEK: return s_c.hide_nights ? 60 : 84;  // 7 bars of 10 px and gaps
    case K_RHR: return 60;  // about 4 px per bpm
    case K_STILL_TODAY: return still_today_block(NULL, GRect(0, 0, 0, 0));
    case K_STILL_WEEK: return 98;  // 7 rows of 14 px
    default: return 60;  // the 12-week charts
  }
}

static void chart(GContext *ctx, Kind k, GRect r) {
  switch (k) {
    case K_STEPS_WEEK: steps_week_chart(ctx, r); break;
    case K_STEPS_WEEKS: steps_weeks_chart(ctx, r); break;
    case K_SLEEP_WEEK: sleep_week_chart(ctx, r); break;
    case K_SLEEP_WEEKS: sleep_weeks_chart(ctx, r); break;
    case K_RHR: rhr_chart(ctx, r); break;
    case K_STILL_TODAY: still_today_block(ctx, r); break;
    case K_STILL_WEEK: still_week_chart(ctx, r); break;
    default: break;
  }
}

// ------------------------------------------------------------ accuracy pages (D-30)

// Copies text[from, to) into buf (NUL-terminated).
static const char *piece(char *buf, size_t n, int from, int to) {
  int len = to - from < (int)n - 1 ? to - from : (int)n - 1;
  memcpy(buf, s_c.acc + from, len);
  buf[len] = '\0';
  return buf;
}

static int accuracy_top(int w) { return ui_height(ACC_TITLE, TX_TITLE, w) + 6; }

static void add_page(Kind k, Part part, int from, int to) {
  if (s_n >= JDV_MAX_PAGES) return;
  s_pages[s_n++] = (Page){ .kind = k, .part = part, .from = from, .to = to };
}

// Packs the paragraphs (separated by '\n') into pages. Only the first page has the title
// and starts under it (first_top); the others use the whole height (D-95). A paragraph
// taller than a whole page is cut at a space, leaving at least two lines for the next.
static void paginate_accuracy(int first_top, int bottom, int w) {
  char buf[sizeof(s_c.acc)];
  const char *t = s_c.acc;
  const int len = strlen(t), two_lines = 2 * ui_line_h(TX_BODY);
  int start = 0, i = 0, top = first_top, y = top;
  while (i < len) {
    int e = i;
    while (e < len && t[e] != '\n') e++;
    int h = ui_height(piece(buf, sizeof(buf), i, e), TX_BODY, w);
    if (y + h <= bottom) {
      y += h + PARA_GAP;
      i = e + 1;
      continue;
    }
    if (y > top) {  // next page, and try again
      add_page(K_ACCURACY, P_ALL, start, i);
      start = i;
      y = top = 0;
      continue;
    }
    int cut = -1, longest = -1;
    for (int sp = e - 1; sp > i && cut < 0; sp--) {
      if (t[sp] != ' ' || ui_height(piece(buf, sizeof(buf), i, sp), TX_BODY, w) > bottom - top) {
        continue;
      }
      if (longest < 0) longest = sp;
      if (ui_height(piece(buf, sizeof(buf), sp + 1, e), TX_BODY, w) >= two_lines) cut = sp;
    }
    if (cut < 0) cut = longest >= 0 ? longest : e;
    add_page(K_ACCURACY, P_ALL, start, cut);
    start = i = cut + 1;
    y = top = 0;
  }
  if (start < len) add_page(K_ACCURACY, P_ALL, start, len);
}

static void accuracy_draw(GContext *ctx, const Page *p, int w) {
  char buf[sizeof(s_c.acc)];
  int y = p->from == 0 ? ui_para(ctx, ACC_TITLE, TX_TITLE, M, 0, s_c.acc_title_w, LEFT, JDV_C_TEXT) + 6
                      : 0;
  for (int a = p->from; a < p->to;) {
    int e = a;
    while (e < p->to && s_c.acc[e] != '\n') e++;
    if (e > a) {
      y += ui_para(ctx, piece(buf, sizeof(buf), a, e), TX_BODY, M, y, w, LEFT, JDV_C_TEXT) + PARA_GAP;
    }
    a = e + 1;
  }
}

// ------------------------------------------------------------ layout and drawing

static const char *const KIND_NAMES[] = { "steps week", "steps 12 weeks", "sleep week",
                                          "sleep 12 weeks", "resting HR", "still today",
                                          "still week", "accuracy" };

// One page if the chart keeps its minimum height, else a text page and a chart page.
static void add_chart_page(Kind k, GSize sc) {
  const int w = sc.w - 2 * M;
  int top = header(NULL, k, w), text = text_block(NULL, k, top, w);
  int bottom = bottom_block(NULL, k, 0, w);
  int room = sc.h - 4 - bottom - 2 - top - text, min = chart_min(k);
  const bool split = room < min;
  if (!split) {
    add_page(k, P_ALL, 0, 0);
  } else {
    add_page(k, P_TEXT, 0, 0);
    add_page(k, P_CHART, 0, 0);
    room = sc.h - 4 - bottom - 2 - top - INK_GAP;
  }
  APP_LOG(APP_LOG_LEVEL_DEBUG, "page %s: header %d, text %d, chart %d (min %d)%s", KIND_NAMES[k],
          top, text, room, min, !split ? "" : room >= min ? ", split" : ", split, TOO SMALL");
}

int pages_layout(JdvMetric m, GSize sc) {
  fill(m);
  s_n = 0;
  switch (m) {
    case JDV_METRIC_STEPS: add_chart_page(K_STEPS_WEEK, sc); add_chart_page(K_STEPS_WEEKS, sc); break;
    case JDV_METRIC_SLEEP: add_chart_page(K_SLEEP_WEEK, sc); add_chart_page(K_SLEEP_WEEKS, sc); break;
    case JDV_METRIC_RHR: add_chart_page(K_RHR, sc); break;
    default: add_chart_page(K_STILL_TODAY, sc); add_chart_page(K_STILL_WEEK, sc); break;
  }
  const int w = sc.w - 2 * M;
  s_c.acc_title_w = ui_balanced_w(ACC_TITLE, TX_TITLE, w);
  paginate_accuracy(accuracy_top(w), sc.h - 16, w);  // above the arrow at the bottom
  APP_LOG(APP_LOG_LEVEL_INFO, "detail %d: %d pages", (int)m, s_n);
  return s_n;
}

void pages_draw(GContext *ctx, int i, GSize sc) {
  if (i < 0 || i >= s_n) return;
  const Page *p = &s_pages[i];
  const int w = sc.w - 2 * M;
  if (p->kind == K_ACCURACY) {
    accuracy_draw(ctx, p, w);
    return;
  }
  int y = header(ctx, p->kind, w);
  y += p->part == P_CHART ? INK_GAP : text_block(ctx, p->kind, y, w);
  if (p->part == P_TEXT) return;
  int by = sc.h - 4 - bottom_block(NULL, p->kind, 0, w);
  chart(ctx, p->kind, GRect(M, y, w, by - 2 - y));
  bottom_block(ctx, p->kind, by, w);
}
