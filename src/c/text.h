// text.h: display wording and number formatting (DESIGN.md §4.7, §7). Pure.
//
// In a launch (§3): steps 4 and 5. The screens and the glance turn the summary
// into words and rounded numbers here.
// Spec: §4.7 (trend words), §7 (each screen's text); D-14, D-25, D-26, D-30,
// D-33, D-34, D-89, D-99, D-101, D-115. Exports stay exact (D-46): rounding is for
// display only. Every word and when it shows, for users: docs/user/METRICS.md
// (change it with this file).
// Owns: nothing; callers pass the buffers.
#pragma once

#include "derive.h"

typedef enum {
  JDV_METRIC_STEPS = 0,
  JDV_METRIC_SLEEP,
  JDV_METRIC_RHR,
  JDV_METRIC_STILL,
  JDV_METRIC_COUNT,
} JdvMetric;

// Rounded display values (D-25). Buffers of 16 bytes are enough.
void jdv_fmt_k(char *buf, size_t n, uint32_t steps);        // 7412 -> "7.4k", 850 -> "800"
void jdv_fmt_hm(char *buf, size_t n, int minutes, int step); // 435,15 -> "7 h 15 m"
void jdv_fmt_half_h(char *buf, size_t n, int minutes);       // 444 -> "7.5 h", 420 -> "7 h"
void jdv_fmt_zone(char *buf, size_t n, int lo, int hi);      // "7.0–8.0k"
void jdv_fmt_spells(char *buf, size_t n, int x10);           // 14 -> "1.4"
void jdv_fmt_date_range(char *buf, size_t n, uint16_t first, uint16_t last); // "1–7 Dec"
void jdv_fmt_count(char *buf, size_t n, int count, const char *one, const char *many);
void jdv_fmt_ago(char *buf, size_t n, int32_t seconds);     // 7200 -> "2 h ago", 30 -> "just now"

// How a wakeup run ended (§7.11, D-89): wake.c keeps the last one for the menu.
typedef enum {
  JDV_WAKE_NONE = 0,
  JDV_WAKE_SYNCED,       // the sync finished: the phone has the data
  JDV_WAKE_NO_PHONE,     // the phone's JS did not say HELLO within 15 s
  JDV_WAKE_SYNC_FAILED,  // the phone stopped answering during the sync
  JDV_WAKE_DEMO,         // demo data: nothing to send
  JDV_WAKE_TIME_LIMIT,   // 60 s passed before the sync finished
  JDV_WAKE_CLOSED,       // closed with Back before the end
} JdvWakeOutcome;

const char *jdv_wake_text(int outcome);  // JDV_WAKE_SYNCED -> "sent to phone"
// The menu's Last wakeup line. days: 0 today, 1 yesterday, else the date (mon 1-12).
// "Today 23:55 · sent to phone", "Yesterday 23:55 · phone not reached", "8 Dec 23:55 · out of time"
void jdv_fmt_last_wake(char *buf, size_t n, int days, int mday, int mon, int hour, int min, int outcome);

// One home row (§7.2). value_words: the value is words (Gothic 18 bold), not a
// number (Gothic 24 bold).
typedef struct {
  const char *label;
  char qualifier[32];
  char value[32];
  bool value_words;
} JdvHomeRow;

void jdv_home_header(const JdvSummary *s, char *right, size_t n);
void jdv_home_row(const JdvSummary *s, JdvMetric m, bool trends_only, JdvHomeRow *out);

// Detail page 1 texts (§7.3–§7.6).
typedef struct {
  const char *title;
  const char *header_right;
  char headline[32];
  const char *headline_suffix;  // smaller text after the headline (" a night")
  bool headline_words;          // words (Gothic 24 bold), not a number (28 bold)
  char sub[40];
  char footer[40];
} JdvDetailText;

typedef struct {
  int today_spells;
  int today_longest;
} JdvToday;

void jdv_detail_text(const JdvSummary *s, const JdvToday *today, JdvMetric m, bool trends_only,
                     JdvDetailText *out);

// Trend words (§4.7).
const char *jdv_word_sri(JdvSriBand b);           // "fairly consistent"
const char *jdv_word_spread(int spread_min);      // "somewhat"
const char *jdv_word_steps_trend(JdvTrend t);     // "around your baseline"

// App Glance subtitle (§7.10, D-34). Returns NULL for "no second line". compact: the
// ExtraLarge form, sleep in half hours, so the launcher does not cut it (D-99).
const char *jdv_glance_text(const JdvSummary *s, bool trends_only, bool paused, bool compact,
                            char *buf, size_t n);

// The RHR screen's elevation note (§4.5, D-19, D-115). 128 bytes are enough.
void jdv_fmt_rhr_note(char *buf, size_t n);

// "How accurate is this?" and other text pages.
const char *jdv_accuracy_text(JdvMetric m);
const char *jdv_about_text(void);
