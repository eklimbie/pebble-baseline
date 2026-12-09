// pages.c: the detail pages (§7.3–§7.6). Coordinates are the mockup HTML's
// 2× positions halved (design/mockups/html/2-details.html and friends).
#include "ui.h"

#define LEFT GTextAlignmentLeft
#define RIGHT GTextAlignmentRight
#define CENTER GTextAlignmentCenter

static const JdvDay *day_at(int di) {
  if (di < 0) return NULL;
  return jdv_find_day(g_model->days, g_model->n_days, (uint16_t)di);
}

static int clampi(int v, int lo, int hi) { return v < lo ? lo : v > hi ? hi : v; }

int pages_count(JdvMetric m) { return m == JDV_METRIC_RHR ? 2 : 3; }

static void letter(GContext *ctx, uint16_t di, int cx, int y, bool bold) {
  char s[2] = { ui_day_letter(di), 0 };
  ui_text(ctx, s, bold ? F14B : F14, cx - 10, y, 20, CENTER, bold ? JDV_C_TEXT : JDV_C_SECONDARY);
}

// Page 1 header, headline, sub and footer.
static void page1_text(GContext *ctx, const JdvDetailText *t, bool footer) {
  ui_header(ctx, t->title, t->header_right);
  JdvFont hf = t->headline_words ? F24B : F28B;
  int hy = t->headline_words ? 24 : 23;
  ui_text(ctx, t->headline, hf, JDV_MARGIN, hy, 184, LEFT, JDV_C_TEXT);
  if (t->headline_suffix) {
    int w = ui_text_width(t->headline, hf);
    ui_text(ctx, t->headline_suffix, F18, JDV_MARGIN + w, hy + 9, 184 - w, LEFT, JDV_C_TEXT);
  }
  if (t->sub[0]) ui_text(ctx, t->sub, F14, JDV_MARGIN, 52, 184, LEFT, JDV_C_TEXT);
  if (footer) ui_footer(ctx, t->footer, t->footer_black, true);
}

static void detail_text(JdvMetric m, JdvDetailText *t) {
  jdv_detail_text(&g_model->sum, &g_model->today_still, m, g_settings.trends_only, t);
}

// ------------------------------------------------------------ accuracy (D-30)

static void accuracy(GContext *ctx, JdvMetric m) {
  ui_text(ctx, "How accurate is this?", F18B, JDV_MARGIN, 3, 184, LEFT, JDV_C_TEXT);
  char buf[320];
  snprintf(buf, sizeof(buf), "%s", jdv_accuracy_text(m));
  int y = 30;
  char *p = buf;
  while (p && *p) {
    char *nl = strchr(p, '\n');
    if (nl) *nl = '\0';
    y += ui_para(ctx, p, F18, JDV_MARGIN, y, 184, JDV_C_TEXT) + 6;
    p = nl ? nl + 1 : NULL;
  }
  ui_footer(ctx, "Back: home", false, false);
}

// ------------------------------------------------------------ steps (§7.3)

static void steps_week(GContext *ctx) {
  JdvDetailText t;
  detail_text(JDV_METRIC_STEPS, &t);
  page1_text(ctx, &t, true);

  const int today = g_model->today;
  const int base = 175, H = 84;
  uint32_t vmax = 1000;
  for (int i = 0; i < 8; i++) {
    const JdvDay *d = day_at(today - 7 + i);
    if (!d) continue;
    if (d->steps > vmax) vmax = d->steps;
    if (d->zone_high > vmax) vmax = d->zone_high;
  }
  vmax = vmax * 106 / 100;
#define SY(v) (base - (int)((uint32_t)(v) * H / vmax))

  // Zone band: each day's own zone, so the band and "N of 7" always agree.
  for (int i = 0; i < 8; i++) {
    const JdvDay *d = day_at(today - 7 + i);
    if (!d || !d->zone_low) continue;
    int x0 = i ? 12 + 22 * i : JDV_MARGIN;
    int x1 = i == 7 ? 192 : 12 + 22 * (i + 1);
    int y0 = SY(d->zone_high), y1 = SY(d->zone_low);
    ui_rect(ctx, GRect(x0, y0, x1 - x0, y1 - y0 < 2 ? 2 : y1 - y0), JDV_C_BAND);
  }
  for (int i = 0; i < 8; i++) {
    const JdvDay *d = day_at(today - 7 + i);
    if (!d || !d->worn_minutes) continue;
    int x = 16 + 22 * i, y = SY(d->steps), h = base - y;
    if (i == 7 && h >= 5) {  // today: outlined partial bar
      ui_rect(ctx, GRect(x, y, 15, h), JDV_C_BG);
      ui_outline(ctx, GRect(x, y, 15, h + 1), 2, JDV_C_ACCENT);
    } else {
      ui_rect(ctx, GRect(x, y, 15, h < 1 ? 1 : h), JDV_C_ACCENT);
    }
  }
#undef SY
  ui_rect(ctx, GRect(JDV_MARGIN, base, 184, 1), JDV_C_TEXT);
  for (int i = 0; i < 8; i++) letter(ctx, (uint16_t)(today - 7 + i), 23 + 22 * i, 178, i == 7);
}

static void steps_weeks(GContext *ctx) {
  const bool to = g_settings.trends_only;
  ui_header(ctx, "Steps", "12 weeks");
  ui_text(ctx, "Weekly average", F14, JDV_MARGIN, 26, 184, LEFT, JDV_C_TEXT);

  int32_t w[12];
  jdv_weekly_steps(g_model->days, g_model->n_days, g_model->today, w);
  const int blo = g_settings.age60 ? 6000 : 7000, bhi = g_settings.age60 ? 8000 : 10000;
  int vlo = blo, vhi = bhi;
  for (int i = 0; i < 12; i++) {
    if (w[i] < 0) continue;
    if (w[i] < vlo) vlo = w[i];
    if (w[i] > vhi) vhi = w[i];
  }
  vlo -= 600;
  vhi += 300;
  const int top = 78, bot = 152;
#define WY(v) (bot - (int)(((int32_t)(v) - vlo) * (bot - top) / (vhi - vlo)))
  int yb0 = WY(bhi), yb1 = WY(blo);
  ui_rect(ctx, GRect(JDV_MARGIN, yb0, 184, yb1 - yb0), JDV_C_BAND);
  if (!to) {
    char s[8];
    snprintf(s, sizeof(s), "%dk", bhi / 1000);
    ui_text(ctx, s, F14, JDV_MARGIN, yb0 - 15, 184, RIGHT, JDV_C_SECONDARY);
    snprintf(s, sizeof(s), "%dk", blo / 1000);
    ui_text(ctx, s, F14, JDV_MARGIN, yb1 + 1, 184, RIGHT, JDV_C_SECONDARY);
  }
  graphics_context_set_stroke_color(ctx, JDV_C_ACCENT);
  graphics_context_set_stroke_width(ctx, 2);
  graphics_context_set_fill_color(ctx, JDV_C_ACCENT);
  GPoint prev = GPoint(-1, -1);
  for (int i = 0; i < 12; i++) {
    if (w[i] < 0) { prev = GPoint(-1, -1); continue; }
    GPoint p = GPoint(15 + i * 155 / 10, WY(w[i]));
    if (prev.x >= 0) graphics_draw_line(ctx, prev, p);
    prev = p;
  }
  for (int i = 0; i < 12; i++) {
    if (w[i] < 0) continue;
    graphics_fill_circle(ctx, GPoint(15 + i * 155 / 10, WY(w[i])), i == 11 ? 3 : 2);
  }
#undef WY
  graphics_context_set_stroke_width(ctx, 1);
  ui_rect(ctx, GRect(JDV_MARGIN, 160, 184, 1), JDV_C_TEXT);
  ui_text(ctx, "12 weeks ago", F14, JDV_MARGIN, 163, 184, LEFT, JDV_C_SECONDARY);
  ui_text(ctx, "this week", F14, JDV_MARGIN, 163, 184, RIGHT, JDV_C_SECONDARY);
  ui_footer(ctx, to ? "Grey band: reference range"
                    : g_settings.age60 ? "Band: 6–8k reference" : "Band: 7–10k reference",
            false, true);
}

// ------------------------------------------------------------ sleep (§7.4)

static int sleep_x(int min) {  // minutes from midnight of the wake date; axis 22:00–10:00
  return clampi(24 + (min + 120) * 14 / 60, 24, 192);
}

static void sleep_week(GContext *ctx) {
  JdvDetailText t;
  detail_text(JDV_METRIC_SLEEP, &t);
  page1_text(ctx, &t, true);
  const int today = g_model->today;

  if (g_settings.hide_nights) {
    // "Morning lock" (D-28): only the average window and the spread.
    int32_t ss = 0, se = 0;
    int n = 0;
    for (int k = 0; k < 7; k++) {
      const JdvDay *d = day_at(today - k);
      if (d && (d->flags & JDV_DF_MAIN_SLEEP)) { ss += d->sleep_start; se += d->sleep_end; n++; }
    }
    for (int k = 0; k < 4; k++) ui_rect(ctx, GRect(24 + 56 * k, 73, 1, 106), JDV_C_BAND);
    if (n) {
      int ms = ss / n, me = se / n, sp = g_model->sum.wake_spread_min;
      ui_rect(ctx, GRect(sleep_x(me - sp), 76, sleep_x(me + sp) - sleep_x(me - sp), 100),
              JDV_C_BAND);
      ui_rect(ctx, GRect(sleep_x(ms), 111, sleep_x(me) - sleep_x(ms), 30), JDV_C_ACCENT);
      ui_rect(ctx, GRect(26, 92, ui_text_width("Average of 7 nights", F14) + 4, 15), JDV_C_BG);
      ui_text(ctx, "Average of 7 nights", F14, 28, 92, 150, LEFT, JDV_C_SECONDARY);
    }
  } else {
    for (int r = 0; r < 7; r++) {
      int di = today - 6 + r;
      letter(ctx, (uint16_t)di, 15, 74 + 15 * r, r == 6);
      const JdvDay *d = day_at(di);
      if (!d || !(d->flags & JDV_DF_MAIN_SLEEP)) continue;
      int xs = sleep_x(d->sleep_start), xe = sleep_x(d->sleep_end);
      ui_rect(ctx, GRect(xs, 76 + 15 * r, xe - xs, 10), JDV_C_ACCENT);
    }
  }
  if (!g_settings.hide_nights) {  // grid over the bars, as in the mockup
    for (int k = 0; k < 4; k++) ui_rect(ctx, GRect(24 + 56 * k, 73, 1, 106), JDV_C_BAND);
  }
  static const char *const AX[] = { "22", "2", "6", "10" };
  static const int AXX[] = { 24, 80, 136, 190 };
  for (int k = 0; k < 4; k++) ui_text(ctx, AX[k], F14, AXX[k] - 10, 181, 20, CENTER, JDV_C_SECONDARY);
}

static void sleep_weeks(GContext *ctx) {
  const bool to = g_settings.trends_only;
  const JdvSummary *s = &g_model->sum;
  ui_header(ctx, "Sleep", "Last 7 nights");
  if (!s->sleep_ok) {
    char b[32];
    jdv_fmt_count(b, sizeof(b), s->sleep_need, "more night", "more nights");
    ui_text(ctx, b, F24B, JDV_MARGIN, 24, 184, LEFT, JDV_C_TEXT);
    ui_text(ctx, "until your weekly average", F14, JDV_MARGIN, 52, 184, LEFT, JDV_C_TEXT);
  } else if (to) {
    ui_para(ctx, "Time in bed is longer than estimated sleep, as usual for wrist trackers.", F18,
            JDV_MARGIN, 28, 184, JDV_C_TEXT);
  } else {
    char hm[16], b[24];
    ui_text(ctx, "Time in bed", F14, JDV_MARGIN, 25, 184, LEFT, JDV_C_SECONDARY);
    jdv_fmt_hm(hm, sizeof(hm), s->bed_mean_min, 15);
    snprintf(b, sizeof(b), "≈%s", hm);
    ui_text(ctx, b, F24B, JDV_MARGIN, 39, 184, LEFT, JDV_C_TEXT);
    ui_text(ctx, "Estimated sleep", F14, JDV_MARGIN, 67, 184, LEFT, JDV_C_SECONDARY);
    jdv_fmt_hm(hm, sizeof(hm), s->sleep_mean_min, 15);
    snprintf(b, sizeof(b), "≈%s", hm);
    ui_text(ctx, b, F24B, JDV_MARGIN, 81, 184, LEFT, JDV_C_TEXT);
  }

  // Weekly average sleep, axis from 5 h, 12 px per hour; band 7–9 h.
  int32_t w[12];
  jdv_weekly_sleep(g_model->days, g_model->n_days, g_model->today, w);
  ui_rect(ctx, GRect(JDV_MARGIN, 130, 184, 24), JDV_C_BAND);
  for (int i = 0; i < 12; i++) {
    if (w[i] < 0) continue;
    int y = clampi(178 - (int)(w[i] - 300) * 12 / 60, 118, 177);
    ui_rect(ctx, GRect(15 + i * 29 / 2, y, 10, 178 - y), JDV_C_ACCENT);
  }
  ui_rect(ctx, GRect(JDV_MARGIN, 178, 184, 1), JDV_C_TEXT);
  ui_text(ctx, "12 weeks ago", F14, JDV_MARGIN, 181, 184, LEFT, JDV_C_SECONDARY);
  ui_text(ctx, "this week", F14, JDV_MARGIN, 181, 184, RIGHT, JDV_C_SECONDARY);
  ui_footer(ctx, to ? "Grey band: guideline range" : "Grey band: 7–9 h", false, true);
}

// ------------------------------------------------------------ resting HR (§7.5)

static const char RHR_NOTE[] =
    "Higher than your usual for 3 nights. This often happens with illness, alcohol, "
    "short sleep or stress.";

static void rhr_week(GContext *ctx) {
  JdvDetailText t;
  detail_text(JDV_METRIC_RHR, &t);
  const JdvSummary *s = &g_model->sum;
  const bool note = s->rhr_elevated;
  page1_text(ctx, &t, false);

  const int today = g_model->today;
  int vmin = 255, vmax = 0;
  for (int i = 0; i < 90; i++) {
    const JdvDay *d = day_at(today - 89 + i);
    if (!d || !(d->flags & JDV_DF_RHR_VALID)) continue;
    if (d->rhr_bpm < vmin) vmin = d->rhr_bpm;
    if (d->rhr_bpm > vmax) vmax = d->rhr_bpm;
  }
  if (s->range_ok) {
    if (s->range_lo < vmin) vmin = s->range_lo;
    if (s->range_hi > vmax) vmax = s->range_hi;
  }
  if (vmax > 0) {
    const int top = 80, bot = note ? 146 : 176;
    int span = vmax - vmin + 2;
    int ppb10 = (bot - top) * 10 / span;  // tenths of a pixel per bpm
    if (ppb10 > 60) ppb10 = 60;
    int vmid10 = (vmin + vmax) * 5, ymid = (top + bot) / 2;
#define RY(v) (ymid + ((vmid10 - (v) * 10) * ppb10) / 100)
    if (s->range_ok) {
      int y0 = RY(s->range_hi) - ppb10 / 20, y1 = RY(s->range_lo) + ppb10 / 20;
      ui_rect(ctx, GRect(JDV_MARGIN, y0, 184, y1 - y0 + 1), JDV_C_BAND);
    }
    for (int pass = 0; pass < 2; pass++) {
      graphics_context_set_fill_color(ctx, pass ? JDV_C_ACCENT : JDV_C_TEXT);
      for (int i = pass ? 83 : 0; i < (pass ? 90 : 83); i++) {
        const JdvDay *d = day_at(today - 89 + i);
        if (!d || !(d->flags & JDV_DF_RHR_VALID)) continue;
        graphics_fill_circle(ctx, GPoint(11 + 2 * i, RY(d->rhr_bpm)), pass ? 3 : 1);
      }
    }
#undef RY
  }
  if (note) {
    ui_para(ctx, RHR_NOTE, F14, JDV_MARGIN, 152, 170, JDV_C_TEXT);
    ui_footer(ctx, NULL, false, true);
  } else {
    ui_text(ctx, "90 nights ago", F14, JDV_MARGIN, 184, 184, LEFT, JDV_C_SECONDARY);
    ui_text(ctx, "now", F14, JDV_MARGIN, 184, 184, RIGHT, JDV_C_SECONDARY);
    ui_footer(ctx, t.footer, t.footer_black, true);
  }
}

// ------------------------------------------------------------ still time (§7.6)

static GColor state_color(uint8_t st) {
  switch (st) {
    case JDV_TL_LONG: return JDV_C_ACCENT;
    case JDV_TL_STILL: return JDV_C_BAND;
    case JDV_TL_SLEEP: return JDV_C_SECONDARY;
    default: return JDV_C_BG;
  }
}

// Timeline of one day from 06:00 to 24:00 inside r (with a 1 px border).
static void timeline(GContext *ctx, GRect r, const uint8_t *tl, int now_min) {
  const int from = 360, to = 1440;
  ui_outline(ctx, r, 1, JDV_C_TEXT);
  int x0 = r.origin.x + 1, y0 = r.origin.y + 1, w = r.size.w - 2, h = r.size.h - 2;
  int run_start = 0;
  uint8_t run_state = 255;
  int future_x = -1;
  for (int px = 0; px <= w; px++) {
    uint8_t st = 255;
    if (px < w) {
      // Each pixel covers ~6 minutes: draw its dominant state, so single
      // fidget minutes do not turn the bar into noise. Ties go to the
      // later state in this order: none, moving, still, long, sleep, future.
      uint8_t cnt[JDV_TL_FUTURE + 1] = { 0 };
      int m0 = from + px * (to - from) / w, m1 = from + (px + 1) * (to - from) / w;
      for (int k = m0; k < m1 && k < JDV_MIN_PER_DAY; k++) {
        if (tl[k] <= JDV_TL_FUTURE) cnt[tl[k]]++;
      }
      st = JDV_TL_NONE;
      for (uint8_t k = 1; k <= JDV_TL_FUTURE; k++) if (cnt[k] >= cnt[st]) st = k;
      if (st == JDV_TL_FUTURE && future_x < 0) future_x = px;
    }
    if (st != run_state) {
      if (run_state != 255 && run_state != JDV_TL_FUTURE) {
        ui_rect(ctx, GRect(x0 + run_start, y0, px - run_start, h), state_color(run_state));
        if (run_state == JDV_TL_NONE) {  // no data: a dotted mid line
          graphics_context_set_stroke_color(ctx, JDV_C_BAND);
          for (int x = run_start; x < px; x += 2) graphics_draw_pixel(ctx, GPoint(x0 + x, y0 + h / 2));
        }
      }
      run_start = px;
      run_state = st;
    }
  }
  if (future_x >= 0) ui_hatch(ctx, GRect(x0 + future_x, y0, w - future_x, h));
  if (now_min >= from && now_min <= to) {
    int x = x0 + (now_min - from) * w / (to - from);
    ui_rect(ctx, GRect(x - 1, r.origin.y - 5, 2, r.size.h + 10), JDV_C_TEXT);
  }
}

static void legend_item(GContext *ctx, int x, int y, const char *label, uint8_t st) {
  GRect sq = GRect(x, y + 2, 11, 11);
  if (st == JDV_TL_MOVING) ui_outline(ctx, sq, 1, JDV_C_TEXT);
  else if (st == JDV_TL_NONE) {
    ui_outline(ctx, sq, 1, JDV_C_BAND);
    graphics_context_set_stroke_color(ctx, JDV_C_BAND);
    for (int k = 1; k < 11; k += 2) graphics_draw_pixel(ctx, GPoint(x + k, y + 7));
  } else ui_rect(ctx, sq, state_color(st));
  ui_text(ctx, label, F14, x + 15, y, 80, LEFT, JDV_C_TEXT);
}

static bool has_state(const uint8_t *tl, uint8_t st, int from, int to) {
  for (int i = from; i < to; i++) if (tl[i] == st) return true;
  return false;
}

static void still_today(GContext *ctx) {
  JdvDetailText t;
  detail_text(JDV_METRIC_STILL, &t);
  page1_text(ctx, &t, true);
  const bool to = g_settings.trends_only;
  int y = 80;
  if (to) {
    ui_text(ctx, "Today so far", F14, JDV_MARGIN, 73, 184, LEFT, JDV_C_SECONDARY);
    y = 90;
  }
  const uint8_t *tl = g_model->timeline[JDV_TIMELINE_DAYS - 1];
  timeline(ctx, GRect(JDV_MARGIN, y, 184, 28), tl, g_model->now_min);
  static const char *const AX[] = { "6", "12", "18", "24" };
  static const int AXX[] = { 10, 69, 130, 189 };
  for (int k = 0; k < 4; k++) ui_text(ctx, AX[k], F14, AXX[k] - 10, y + 31, 20, CENTER, JDV_C_SECONDARY);

  int ly = y + 55;
  legend_item(ctx, JDV_MARGIN, ly, "long spell", JDV_TL_LONG);
  legend_item(ctx, 100, ly, "still", JDV_TL_STILL);
  legend_item(ctx, JDV_MARGIN, ly + 19, "moving", JDV_TL_MOVING);
  legend_item(ctx, 100, ly + 19, "asleep", JDV_TL_SLEEP);
  if (has_state(tl, JDV_TL_NONE, 360, g_model->now_min < 1440 ? g_model->now_min : 1440)) {
    legend_item(ctx, JDV_MARGIN, ly + 38, "no data", JDV_TL_NONE);
  }
}

static void still_week(GContext *ctx) {
  const JdvSummary *s = &g_model->sum;
  const bool to = g_settings.trends_only;
  ui_header(ctx, "Still time", "Last 7 days");
  char b[32];
  if (!s->still_ok) {
    jdv_fmt_count(b, sizeof(b), s->still_need, "more day", "more days");
  } else if (to) {
    JdvDetailText t;
    detail_text(JDV_METRIC_STILL, &t);
    snprintf(b, sizeof(b), "%s", t.headline);
  } else {
    char n[8];
    jdv_fmt_spells(n, sizeof(n), s->spells_x10);
    snprintf(b, sizeof(b), "%s spells a day", n);
  }
  ui_text(ctx, b, F24B, JDV_MARGIN, 24, 184, LEFT, JDV_C_TEXT);
  for (int r = 0; r < 7; r++) {
    int y = 56 + 18 * r;
    uint16_t di = (uint16_t)(g_model->today - 7 + r);
    letter(ctx, di, 15, y - 2, false);
    if (g_model->timeline_ok[r]) timeline(ctx, GRect(24, y, 168, 12), g_model->timeline[r], -1);
  }
  static const char *const AX[] = { "6", "12", "18", "24" };
  static const int AXX[] = { 26, 80, 136, 189 };
  for (int k = 0; k < 4; k++) ui_text(ctx, AX[k], F14, AXX[k] - 10, 180, 20, CENTER, JDV_C_SECONDARY);
  ui_footer(ctx, "Green: long spells (60+ min)", false, true);
}

// ------------------------------------------------------------ dispatch

void pages_draw(GContext *ctx, JdvMetric m, int page) {
  if (page == pages_count(m) - 1) { accuracy(ctx, m); return; }
  switch (m) {
    case JDV_METRIC_STEPS: page ? steps_weeks(ctx) : steps_week(ctx); break;
    case JDV_METRIC_SLEEP: page ? sleep_weeks(ctx) : sleep_week(ctx); break;
    case JDV_METRIC_RHR: rhr_week(ctx); break;
    default: page ? still_week(ctx) : still_today(ctx); break;
  }
}
