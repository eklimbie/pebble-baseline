// text.c: display wording and number formatting (DESIGN.md §4.7, §7). Pure.
// Overview, place in a launch and spec: text.h.
#include "text.h"

#include <stdio.h>
#include <string.h>

#define COPY(dst, src) snprintf((dst), sizeof(dst), "%s", (src))

static const char *const MONTHS[] = { "Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                      "Jul", "Aug", "Sep", "Oct", "Nov", "Dec" };

// ------------------------------------------------------------ numbers

void jdv_fmt_k(char *buf, size_t n, uint32_t steps) {
  unsigned r = (unsigned)((steps + 50) / 100);  // hundreds
  if (r >= 10) snprintf(buf, n, "%u.%uk", r / 10, r % 10);
  else snprintf(buf, n, "%u", r * 100);
}

void jdv_fmt_hm(char *buf, size_t n, int minutes, int step) {
  if (step < 1) step = 1;
  int r = ((minutes + step / 2) / step) * step;
  int h = r / 60, m = r % 60;
  if (h && m) snprintf(buf, n, "%d h %d m", h, m);
  else if (h) snprintf(buf, n, "%d h", h);
  else snprintf(buf, n, "%d m", m);
}

void jdv_fmt_half_h(char *buf, size_t n, int minutes) {
  int halves = (minutes + 15) / 30;
  if (halves % 2) snprintf(buf, n, "%d.5 h", halves / 2);
  else snprintf(buf, n, "%d h", halves / 2);
}

void jdv_fmt_zone(char *buf, size_t n, int lo, int hi) {
  lo = (lo + 50) / 100;
  hi = (hi + 50) / 100;
  snprintf(buf, n, "%d.%d–%d.%dk", lo / 10, lo % 10, hi / 10, hi % 10);
}

void jdv_fmt_spells(char *buf, size_t n, int x10) {
  snprintf(buf, n, "%d.%d", x10 / 10, x10 % 10);
}

void jdv_fmt_date_range(char *buf, size_t n, uint16_t first, uint16_t last) {
  int y1, m1, d1, y2, m2, d2;
  jdv_civil(first, &y1, &m1, &d1);
  jdv_civil(last, &y2, &m2, &d2);
  if (m1 == m2) snprintf(buf, n, "%d–%d %s", d1, d2, MONTHS[m2 - 1]);
  else snprintf(buf, n, "%d %s–%d %s", d1, MONTHS[m1 - 1], d2, MONTHS[m2 - 1]);
}

void jdv_fmt_count(char *buf, size_t n, int count, const char *one, const char *many) {
  snprintf(buf, n, "%d %s", count, count == 1 ? one : many);
}

void jdv_fmt_ago(char *buf, size_t n, int32_t seconds) {
  int32_t m = seconds / 60;
  if (m < 2) snprintf(buf, n, "just now");
  else if (m < 60) snprintf(buf, n, "%d min ago", (int)m);
  else if (m < 48 * 60) snprintf(buf, n, "%d h ago", (int)(m / 60));
  else snprintf(buf, n, "%d days ago", (int)(m / 1440));
}

const char *jdv_wake_text(int outcome) {
  switch (outcome) {
    case JDV_WAKE_SYNCED: return "sent to phone";
    case JDV_WAKE_NO_PHONE: return "phone not reached";
    case JDV_WAKE_SYNC_FAILED: return "sync interrupted";
    case JDV_WAKE_DEMO: return "demo, not sent";
    case JDV_WAKE_TIME_LIMIT: return "out of time";
    case JDV_WAKE_CLOSED: return "closed early";
    default: return "unknown";
  }
}

void jdv_fmt_last_wake(char *buf, size_t n, int days, int mday, int mon, int hour, int min, int outcome) {
  char when[20];
  if (days <= 0) snprintf(when, sizeof(when), "Today %02d:%02d", hour, min);
  else if (days == 1) snprintf(when, sizeof(when), "Yesterday %02d:%02d", hour, min);
  else snprintf(when, sizeof(when), "%d %s %02d:%02d", mday, MONTHS[(mon + 11) % 12], hour, min);
  snprintf(buf, n, "%s · %s", when, jdv_wake_text(outcome));
}

// ------------------------------------------------------------ trend words (§4.7)

static const char LEARNING[] = "learning your baseline";
static const char LEARNING_CAP[] = "Learning your baseline";

const char *jdv_word_sri(JdvSriBand b) {
  switch (b) {
    case JDV_BAND_VARIABLE: return "variable";
    case JDV_BAND_FAIRLY: return "fairly consistent";
    case JDV_BAND_VERY: return "very consistent";
    default: return LEARNING;
  }
}

const char *jdv_word_spread(int spread_min) {
  if (spread_min <= jdv_t.spread_little_min) return "a little";
  if (spread_min <= jdv_t.spread_lot_min) return "somewhat";
  return "a lot";
}

const char *jdv_word_steps_trend(JdvTrend t) {
  switch (t) {
    case JDV_TREND_USUAL: return "around your baseline";
    case JDV_TREND_LESS: return "less than usual";
    case JDV_TREND_MORE: return "more than usual";
    default: return LEARNING;
  }
}

static const char *rhr_word(JdvTrend t, bool cap) {
  switch (t) {
    case JDV_TREND_USUAL: return cap ? "Usual range" : "usual";
    case JDV_TREND_LESS: return cap ? "Lower than usual" : "lower than usual";
    case JDV_TREND_MORE: return cap ? "Higher than usual" : "higher than usual";
    default: return cap ? LEARNING_CAP : LEARNING;
  }
}

static const char *still_word(JdvTrend t, bool cap) {
  switch (t) {
    case JDV_TREND_USUAL: return cap ? "Usual" : "usual";
    case JDV_TREND_LESS: return cap ? "Fewer than usual" : "fewer than usual";
    case JDV_TREND_MORE: return cap ? "More than usual" : "more than usual";
    default: return cap ? LEARNING_CAP : LEARNING;
  }
}

static const char *sleep_length_word(JdvTrend t) {  // home, Trends only
  switch (t) {
    case JDV_TREND_USUAL: return "Usual";
    case JDV_TREND_LESS: return "Shorter";
    case JDV_TREND_MORE: return "Longer";
    default: return NULL;
  }
}

static const char *sleep_duration_headline(JdvTrend t) {  // detail, Trends only
  switch (t) {
    case JDV_TREND_USUAL: return "Usual duration";
    case JDV_TREND_LESS: return "Shorter than usual";
    case JDV_TREND_MORE: return "Longer than usual";
    default: return LEARNING_CAP;
  }
}

static void timing_sentence(char *buf, size_t n, JdvSriBand b) {
  switch (b) {
    case JDV_BAND_VARIABLE: snprintf(buf, n, "Variable timing"); break;
    case JDV_BAND_FAIRLY: snprintf(buf, n, "Fairly consistent timing"); break;
    case JDV_BAND_VERY: snprintf(buf, n, "Very consistent timing"); break;
    default: snprintf(buf, n, "Timing: %s", LEARNING); break;
  }
}

// ------------------------------------------------------------ home (§7.2, §7.8)

void jdv_home_header(const JdvSummary *s, char *right, size_t n) {
  if (s->days_so_far == 0) snprintf(right, n, "First day");
  else if (s->days_so_far < 7) jdv_fmt_count(right, n, s->days_so_far, "day so far", "days so far");
  else jdv_fmt_date_range(right, n, (uint16_t)(s->today - 7), (uint16_t)(s->today - 1));
}

static void more_days(char *buf, size_t n, int need) {
  jdv_fmt_count(buf, n, need, "more day", "more days");
}

static void more_nights(char *buf, size_t n, int need) {
  jdv_fmt_count(buf, n, need, "more night", "more nights");
}

void jdv_home_row(const JdvSummary *s, JdvMetric m, bool trends_only, JdvHomeRow *o) {
  memset(o, 0, sizeof(*o));
  char num[16];
  switch (m) {
    case JDV_METRIC_STEPS:
      o->label = "Steps";
      if (!s->steps_ok) {
        COPY(o->qualifier, LEARNING);
        more_days(o->value, sizeof(o->value), s->steps_need);
        o->value_words = true;
      } else if (trends_only) {
        if (s->zone_ok) snprintf(o->value, sizeof(o->value), "%d of %d days in zone", s->in_zone, s->in_zone_of);
        else COPY(o->value, LEARNING_CAP);
        o->value_words = true;
      } else {
        if (s->zone_ok) snprintf(o->qualifier, sizeof(o->qualifier), "%d of %d in zone", s->in_zone, s->in_zone_of);
        else COPY(o->qualifier, LEARNING);
        jdv_fmt_k(num, sizeof(num), s->steps_mean);
        snprintf(o->value, sizeof(o->value), "≈%s a day", num);
      }
      break;

    case JDV_METRIC_SLEEP:
      o->label = "Sleep";
      if (!s->sleep_ok) {
        COPY(o->qualifier, LEARNING);
        more_nights(o->value, sizeof(o->value), s->sleep_need);
        o->value_words = true;
      } else if (trends_only) {
        const char *len = sleep_length_word(s->sleep_trend);
        if (!len) COPY(o->value, LEARNING_CAP);
        else if (s->sri_band == JDV_BAND_NONE) COPY(o->value, len);
        else snprintf(o->value, sizeof(o->value), "%s · %s", len,
                      s->sri_band == JDV_BAND_VARIABLE ? "variable" : "consistent");
        o->value_words = true;
      } else {
        COPY(o->qualifier, jdv_word_sri(s->sri_band));
        jdv_fmt_hm(num, sizeof(num), s->sleep_mean_min, 15);
        snprintf(o->value, sizeof(o->value), "≈%s", num);
      }
      break;

    case JDV_METRIC_RHR:
      o->label = "Resting HR";
      if (!s->rhr_ok) {
        COPY(o->qualifier, LEARNING);
        more_nights(o->value, sizeof(o->value), s->rhr_need);
        o->value_words = true;
      } else if (trends_only) {
        if (s->range_ok) COPY(o->value, rhr_word(s->rhr_trend, true));
        else snprintf(o->value, sizeof(o->value), "Range in %d %s", s->range_need,
                      s->range_need == 1 ? "night" : "nights");
        o->value_words = true;
      } else {
        if (s->range_ok) COPY(o->qualifier, rhr_word(s->rhr_trend, false));
        else snprintf(o->qualifier, sizeof(o->qualifier), "range in %d %s", s->range_need,
                      s->range_need == 1 ? "night" : "nights");
        snprintf(o->value, sizeof(o->value), "%d bpm", s->rhr_bpm);
      }
      break;

    default:
      o->label = "Still time";
      if (!s->still_ok) {
        COPY(o->qualifier, LEARNING);
        more_days(o->value, sizeof(o->value), s->still_need);
        o->value_words = true;
      } else if (trends_only) {
        COPY(o->value, still_word(s->still_trend, true));
        o->value_words = true;
      } else {
        COPY(o->qualifier, still_word(s->still_trend, false));
        jdv_fmt_spells(num, sizeof(num), s->spells_x10);
        snprintf(o->value, sizeof(o->value), "%s spells a day", num);
      }
      break;
  }
  if (trends_only) o->qualifier[0] = '\0';
}

// ------------------------------------------------------------ details (§7.3–§7.6)

void jdv_detail_text(const JdvSummary *s, const JdvToday *today, JdvMetric m, bool trends_only,
                     JdvDetailText *o) {
  memset(o, 0, sizeof(*o));
  char num[16], num2[16];
  bool ok = m == JDV_METRIC_STEPS ? s->steps_ok
          : m == JDV_METRIC_SLEEP ? s->sleep_ok
          : m == JDV_METRIC_RHR ? s->rhr_ok
          : (trends_only ? s->still_ok : true);
  o->headline_words = trends_only || !ok;
  switch (m) {
    case JDV_METRIC_STEPS:
      o->title = "Steps";
      o->header_right = "Last 7 days";
      if (!s->steps_ok) {
        more_days(o->headline, sizeof(o->headline), s->steps_need);
        COPY(o->sub, "until your weekly average");
      } else if (trends_only) {
        if (s->zone_ok) {
          snprintf(o->headline, sizeof(o->headline), "%d of %d days", s->in_zone, s->in_zone_of);
          snprintf(o->sub, sizeof(o->sub), "in zone · %s", jdv_word_steps_trend(s->steps_trend));
        } else {
          COPY(o->headline, LEARNING_CAP);
        }
      } else {
        jdv_fmt_k(num, sizeof(num), s->steps_mean);
        snprintf(o->headline, sizeof(o->headline), "≈%s a day", num);
        if (s->zone_ok) snprintf(o->sub, sizeof(o->sub), "%d of %d days in your zone", s->in_zone, s->in_zone_of);
      }
      if (trends_only) {
        COPY(o->footer, "Grey band: your zone");
      } else if (s->zone_ok) {
        jdv_fmt_zone(num, sizeof(num), s->zone_low, s->zone_high);
        snprintf(o->footer, sizeof(o->footer), "Your zone: %s", num);
      } else {
        snprintf(o->footer, sizeof(o->footer), "Your zone: after %d full days", jdv_t.zone_min_days);
      }
      break;

    case JDV_METRIC_SLEEP:
      o->title = "Sleep";
      o->header_right = "Last 7 nights";
      if (!s->sleep_ok) {
        more_nights(o->headline, sizeof(o->headline), s->sleep_need);
        COPY(o->sub, "until your weekly average");
        break;
      }
      if (trends_only) {
        COPY(o->headline, sleep_duration_headline(s->sleep_trend));
      } else {
        jdv_fmt_hm(num, sizeof(num), s->sleep_mean_min, 15);
        snprintf(o->headline, sizeof(o->headline), "≈%s", num);
        o->headline_suffix = " a night";
      }
      timing_sentence(o->sub, sizeof(o->sub), s->sri_band);
      if (s->spread_ok) {
        if (trends_only) snprintf(o->footer, sizeof(o->footer), "Wake time varied %s", jdv_word_spread(s->wake_spread_min));
        else snprintf(o->footer, sizeof(o->footer), "Wake time varied ±%d min", s->wake_spread_min);
      }
      break;

    case JDV_METRIC_RHR:
      o->title = "Resting HR";
      o->header_right = "Last 7 nights";
      COPY(o->footer, "Grey band: your usual range");
      if (!s->rhr_ok) {
        more_nights(o->headline, sizeof(o->headline), s->rhr_need);
        COPY(o->sub, "until your first value");
        COPY(o->footer, "One dot per night");
        break;
      }
      if (!s->range_ok) {
        if (trends_only) {
          snprintf(o->headline, sizeof(o->headline), "Range in %d %s", s->range_need, s->range_need == 1 ? "night" : "nights");
          COPY(o->sub, "vs the 4 weeks before");
        } else {
          snprintf(o->headline, sizeof(o->headline), "%d bpm", s->rhr_bpm);
          snprintf(o->sub, sizeof(o->sub), "Usual range in %d %s", s->range_need, s->range_need == 1 ? "night" : "nights");
        }
        COPY(o->footer, "One dot per night");
        break;
      }
      if (trends_only) {
        COPY(o->headline, rhr_word(s->rhr_trend, true));
        COPY(o->sub, "vs the 4 weeks before");
      } else {
        snprintf(o->headline, sizeof(o->headline), "%d bpm", s->rhr_bpm);
        const char *where = s->rhr_trend == JDV_TREND_LESS ? "Below your usual range"
                          : s->rhr_trend == JDV_TREND_MORE ? "Above your usual range"
                          : "In your usual range";
        snprintf(o->sub, sizeof(o->sub), "%s · %d–%d", where, s->range_lo, s->range_hi);
      }
      break;

    default:
      o->title = "Still time";
      if (trends_only) {
        o->header_right = "Last 7 days";
        if (!s->still_ok) more_days(o->headline, sizeof(o->headline), s->still_need);
        else COPY(o->headline, still_word(s->still_trend, true));
        COPY(o->sub, "long still spells (60+ min)");
        COPY(o->footer, "Black line: now");
        break;
      }
      o->header_right = "Today";
      if (today->today_spells == 0) COPY(o->headline, "No long spells");
      else jdv_fmt_count(o->headline, sizeof(o->headline), today->today_spells, "long spell", "long spells");
      if (today->today_spells == 0) {
        COPY(o->sub, "60+ min · none so far today");
      } else {
        jdv_fmt_hm(num2, sizeof(num2), today->today_longest, 5);
        snprintf(o->sub, sizeof(o->sub), "60+ min · longest %s", num2);
      }
      if (s->still_ok) {
        jdv_fmt_spells(num, sizeof(num), s->spells_x10);
        snprintf(o->footer, sizeof(o->footer), "This week: %s spells a day", num);
      } else {
        snprintf(o->footer, sizeof(o->footer), "This week: in %d more %s", s->still_need,
                 s->still_need == 1 ? "day" : "days");
      }
      break;
  }
}

// ------------------------------------------------------------ glance (§7.10)

const char *jdv_glance_text(const JdvSummary *s, bool trends_only, bool paused, bool compact,
                            char *buf, size_t n) {
  if (paused) return "Insights paused";
  if (trends_only) return NULL;
  if (!s->steps_ok || !s->sleep_ok) return LEARNING_CAP;
  char k[16], hm[16];
  jdv_fmt_k(k, sizeof(k), s->steps_mean);
  if (compact) jdv_fmt_half_h(hm, sizeof(hm), s->sleep_mean_min);
  else jdv_fmt_hm(hm, sizeof(hm), s->sleep_mean_min, 15);
  snprintf(buf, n, "≈%s steps · ≈%s", k, hm);
  return buf;
}

// The elevation note (§4.5, D-19, D-115), with the number of nights its rule uses.
void jdv_fmt_rhr_note(char *buf, size_t n) {
  snprintf(buf, n, "Higher than your baseline for %d nights. This often happens with illness, "
           "alcohol, short sleep, stress or altitude.", jdv_t.rhr_elev_nights);
}

// ------------------------------------------------------------ text pages (D-30)

const char *jdv_accuracy_text(JdvMetric m) {
  switch (m) {
    case JDV_METRIC_STEPS:
      return "Wrist step counts can be about 10% off, more when you push a pram or carry bags.\n"
             "Most of the benefit comes from moving out of the very low range, not from "
             "chasing 12k or more.";
    case JDV_METRIC_SLEEP:
      return "Wrist trackers overestimate sleep and miss time awake, especially on restless nights.\n"
             "This shows timing and trends, not sleep quality.\n"
             "Deep sleep isn’t shown: the wrist can’t measure it reliably.";
    case JDV_METRIC_RHR:
      return "Measured from your lowest heart rates during sleep, so it is lower than a "
             "resting heart rate taken at a clinic.\n"
             "Compare it with your own trend, not with charts online.";
    default:
      return "Estimated from wrist movement.\n"
             "Typing can look active, and pushing a trolley can look still.\n"
             "A long still spell is context, not a goal.";
  }
}

const char *jdv_about_text(void) {
  return "Four things that matter for your health over the years, each compared with your "
         "personal baseline.\n"
         "Steps: a weekly average and a zone that adapts to you.\n"
         "Sleep: how long, and how regular.\n"
         "Resting heart rate: from your lowest heart rates at night.\n"
         "Still time: long spells of sitting still, as context.\n"
         "No scores, no streaks, no alerts. Values are rounded because wrist sensors only "
         "give estimates. Each metric ends with a page on how accurate it is.";
}
