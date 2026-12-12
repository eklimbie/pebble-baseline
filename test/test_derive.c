// Host unit tests for derive.c and text.c (DESIGN.md §4, §4.7, M1).
// Run: make -C test
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "derive.h"
#include "text.h"

static int failures, checks;

#define CHECK(cond)                                                       \
  do {                                                                    \
    checks++;                                                             \
    if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)
#define CHECK_EQ(a, b)                                                    \
  do {                                                                    \
    long _a = (long)(a), _b = (long)(b);                                  \
    checks++;                                                             \
    if (_a != _b) { failures++; printf("FAIL %s:%d: %s == %ld, expected %ld\n", __FILE__, __LINE__, #a, _a, _b); } \
  } while (0)
#define CHECK_STR(a, b)                                                   \
  do {                                                                    \
    checks++;                                                             \
    if (strcmp((a), (b)) != 0) { failures++; printf("FAIL %s:%d: %s == \"%s\", expected \"%s\"\n", __FILE__, __LINE__, #a, (a), (b)); } \
  } while (0)

// ------------------------------------------------------------ fixtures

#define DAY0 1000000000u  // arbitrary local midnight (UTC epoch); offset 0

static JdvMinute prev[JDV_MAX_DAY_MIN], cur[JDV_MAX_DAY_MIN];
static JdvSession ses[32];
static int nses;
static int left_out;  // what the last jdv_derive_day() returned (F-26)
static JdvDayClock clk;  // the day derived: 24 h from DAY0 unless a test changes it (D-111)

// All minutes worn and moving a little (steps 1, so never "still").
static void reset_day(void) {
  for (int i = 0; i < JDV_MAX_DAY_MIN; i++) {
    prev[i] = (JdvMinute){ .steps = 1, .vmc = 300 };
    cur[i] = (JdvMinute){ .steps = 1, .vmc = 300 };
  }
  nses = 0;
  jdv_clock_plain(&clk, DAY0, 0);
}

// A day with one clock change at minute `from` (+60: DST starts, -60: it ends).
static void clock_change(int n_min, int from, int shift) {
  jdv_clock_plain(&clk, DAY0, 4);
  clk.n_min = (uint16_t)n_min;
  clk.n_seg = 2;
  clk.seg[1].from = (uint16_t)from;
  clk.seg[1].shift = (int16_t)shift;
}

// Minutes relative to cur's midnight (negative = previous day).
static void add_sleep(int from_min, int to_min) {
  ses[nses++] = (JdvSession){ .type = JDV_ACT_SLEEP,
                              .start = (uint32_t)((int)DAY0 + from_min * 60),
                              .end = (uint32_t)((int)DAY0 + to_min * 60) };
}

static JdvMinute *minute_at(int rel) { return rel < 0 ? &prev[rel + JDV_MIN_PER_DAY] : &cur[rel]; }

static void set_range(int from_min, int to_min, JdvMinute m) {
  for (int i = from_min; i < to_min; i++) *minute_at(i) = m;
}

static JdvDayInput input(int now_min) {
  return (JdvDayInput){
    .day_index = 100, .clock = &clk, .mins = cur, .prev_mins = prev, .prev_n_min = JDV_MIN_PER_DAY,
    .sessions = ses, .n_sessions = nses, .steps_total = -1,
    .now_min = (int16_t)now_min, .vmc_still = JDV_VMC_UNCALIBRATED,
  };
}

// Derives cur as a day that is still going on at now_min (minutes from the
// start; clk.n_min = a complete day).
static void derive_at(JdvDay *out, uint8_t *timeline, int now_min) {
  JdvDayInput in = input(now_min);
  left_out = jdv_derive_day(&in, out, NULL, timeline);
}

static void derive(JdvDay *out, uint8_t *timeline) { derive_at(out, timeline, clk.n_min); }

// ------------------------------------------------------------ tests

static void test_helpers(void) {
  uint8_t v[10] = { 10, 9, 8, 7, 6, 5, 4, 3, 2, 1 };
  CHECK_EQ(jdv_percentile_u8(v, 10, 10), 1);
  CHECK_EQ(jdv_percentile_u8(v, 10, 60), 6);
  CHECK_EQ(jdv_percentile_u8(v, 10, 90), 9);
  CHECK_EQ(jdv_percentile_u8(v, 1, 10), 10);

  CHECK_EQ(jdv_day_index(2020, 1, 1), 0);
  uint16_t d = jdv_day_index(2026, 12, 8);
  int y, m, md;
  jdv_civil(d, &y, &m, &md);
  CHECK_EQ(y, 2026); CHECK_EQ(m, 12); CHECK_EQ(md, 8);
  CHECK_EQ(jdv_weekday(d), 1);  // Tuesday
  CHECK_EQ(jdv_weekday(0), 2);  // 2020-01-01 was a Wednesday

  CHECK_EQ(jdv_local_midnight(0), 1577836800u);  // 2020-01-01 00:00 on the clock
  CHECK_EQ(jdv_local_midnight(d) - jdv_local_midnight((uint16_t)(d - 1)), 86400);

  // Clock minutes of a day (D-111): a plain day, and one where DST starts at 02:00.
  JdvDayClock c;
  jdv_clock_plain(&c, DAY0, 4);
  CHECK_EQ(c.n_min, 1440);
  CHECK_EQ(jdv_clock_min(&c, 0), 0);
  CHECK_EQ(jdv_clock_min(&c, 1439), 1439);
  CHECK_EQ(jdv_clock_min_at(&c, DAY0 - 1), -1);
  CHECK_EQ(jdv_clock_min_at(&c, DAY0 - 60), -1);
  CHECK_EQ(jdv_clock_min_at(&c, DAY0 - 61), -2);
  CHECK_EQ(jdv_clock_min_at(&c, DAY0 + 90 * 60 + 59), 90);
  c.n_min = 1380;
  c.n_seg = 2;
  c.seg[1].from = 120;
  c.seg[1].shift = 60;
  CHECK_EQ(jdv_clock_min(&c, 119), 119);
  CHECK_EQ(jdv_clock_min(&c, 120), 180);
  CHECK_EQ(jdv_clock_min_at(&c, DAY0 + 1380 * 60), 1440);
  CHECK(!jdv_travel_day(1380));
  CHECK(!jdv_travel_day(1500));
  CHECK(jdv_travel_day(1379));
  CHECK(jdv_travel_day(1501));

  // Sessions a day takes: those overlapping the day before or the day (F-31).
  const uint32_t prev_start = DAY0 - 86400, next_start = DAY0 + 86400;
  JdvSession a = { .type = JDV_ACT_SLEEP, .start = DAY0 - 86400 - 600, .end = DAY0 - 86400 };
  CHECK(!jdv_session_for_day(&a, prev_start, next_start));  // ends as the day before starts
  a.end += 60;
  CHECK(jdv_session_for_day(&a, prev_start, next_start));
  a = (JdvSession){ .type = JDV_ACT_WALK, .start = DAY0 + 86400, .end = DAY0 + 86400 + 600 };
  CHECK(!jdv_session_for_day(&a, prev_start, next_start));  // starts as the next day starts
  a.start -= 60;
  CHECK(jdv_session_for_day(&a, prev_start, next_start));
}

static void test_sleep_periods(void) {
  JdvDay day;
  // Two sessions 30 min apart merge into one period (D-15).
  reset_day();
  add_sleep(-60, 120);   // 23:00–02:00
  add_sleep(150, 420);   // 02:30–07:00
  derive(&day, NULL);
  CHECK(day.flags & JDV_DF_MAIN_SLEEP);
  CHECK_EQ(day.sleep_start, -60);
  CHECK_EQ(day.sleep_end, 420);
  CHECK_EQ(day.time_in_bed_min, 480);
  CHECK_EQ(day.est_sleep_min, 450);
  CHECK_EQ(day.nap_min, 0);

  // A 90-minute gap splits them; the longer one is the main sleep, the other a nap.
  reset_day();
  add_sleep(-60, 60);    // 23:00–01:00 (2 h)
  add_sleep(150, 420);   // 02:30–07:00 (4.5 h)
  add_sleep(840, 870);   // 14:00–14:30 nap
  derive(&day, NULL);
  CHECK_EQ(day.sleep_start, 150);
  CHECK_EQ(day.est_sleep_min, 270);
  CHECK_EQ(day.nap_min, 150);

  // A period ending tomorrow does not belong to today.
  reset_day();
  add_sleep(1380, 1500);
  derive(&day, NULL);
  CHECK(!(day.flags & JDV_DF_MAIN_SLEEP));
}

static void test_rhr(void) {
  JdvDay day;
  reset_day();
  add_sleep(-60, 420);
  // 20 samples, 50..69 bpm, half of them the evening before.
  for (int i = 0; i < 20; i++) minute_at(-50 + i * 20)->hr_bpm = (uint8_t)(69 - i);
  // An unworn minute with a low HR must be ignored.
  minute_at(100)->hr_bpm = 30;
  minute_at(100)->flags = JDV_MF_INVALID;
  derive(&day, NULL);
  CHECK(day.flags & JDV_DF_RHR_VALID);
  CHECK_EQ(day.rhr_samples, 20);
  CHECK_EQ(day.rhr_bpm, 51);  // nearest-rank P10 of 20 values = 2nd lowest

  // Fewer than 12 samples: no value (D-18).
  reset_day();
  add_sleep(-60, 420);
  for (int i = 0; i < 11; i++) minute_at(i * 20)->hr_bpm = 55;
  derive(&day, NULL);
  CHECK(!(day.flags & JDV_DF_RHR_VALID));
  CHECK_EQ(day.rhr_bpm, 0);
}

// A session from from_min to to_min, relative to cur's midnight (DAY0).
static JdvSession at(uint8_t type, int from_min, int to_min) {
  return (JdvSession){ .type = type, .start = (uint32_t)((int)DAY0 + from_min * 60),
                       .end = (uint32_t)((int)DAY0 + to_min * 60) };
}

// PebbleOS keeps only today's sessions; a build the day after merges in the
// stored ones it has deleted (D-106). cur is yesterday; today starts at T.
static void test_pruned_sessions(void) {
  const uint32_t T = DAY0 + 86400;
  // The OS's cutoffs: sleep (and restful sleep) that ended before 21:00
  // yesterday, the other types before midnight.
  JdvSession s = at(JDV_ACT_SLEEP, 0, 21 * 60);
  CHECK(!jdv_session_pruned(&s, T));  // ends at 21:00: kept
  s.end -= 60;
  CHECK(jdv_session_pruned(&s, T));
  s.type = JDV_ACT_RESTFUL;
  CHECK(jdv_session_pruned(&s, T));
  s = at(JDV_ACT_WALK, 23 * 60, 24 * 60);
  CHECK(!jdv_session_pruned(&s, T));  // ends at midnight: kept
  s.end -= 60;
  CHECK(jdv_session_pruned(&s, T));
  s.type = JDV_ACT_RUN;
  CHECK(jdv_session_pruned(&s, T));

  // The night before yesterday ended yesterday at 07:00, in two sessions: one
  // stored under the day before (it began at 23:00), one under yesterday.
  // Yesterday also had a walk and a restful spell; the day before, a walk.
  // The 23:55 run stored last night's sleep and a late walk while they were
  // still going on; the OS now has them as they ended.
  JdvSession stored_prev[] = { at(JDV_ACT_WALK, -14 * 60, -13 * 60), at(JDV_ACT_SLEEP, -60, 120) };
  JdvSession stored_day[] = {
    at(JDV_ACT_SLEEP, 150, 420), at(JDV_ACT_RESTFUL, 180, 240), at(JDV_ACT_WALK, 720, 750),
    at(JDV_ACT_SLEEP, 1390, 1435), at(JDV_ACT_WALK, 1430, 1435),
  };
  JdvSession os[] = { at(JDV_ACT_SLEEP, 1390, 1830), at(JDV_ACT_WALK, 1430, 1450) };

  // Before D-106: what the OS still returns for yesterday has no night that
  // ends on it, so neither sleep nor resting HR.
  JdvDay day;
  reset_day();
  for (int i = 0; i < 20; i++) minute_at(-50 + i * 20)->hr_bpm = (uint8_t)(50 + i);
  memcpy(ses, os, sizeof(os));
  nses = 2;
  derive(&day, NULL);
  CHECK(!(day.flags & JDV_DF_MAIN_SLEEP));
  CHECK(!(day.flags & JDV_DF_RHR_VALID));

  // With the stored sessions merged in: this day's, then the day before's.
  nses = jdv_add_pruned(ses, nses, 32, stored_day, 5, T);
  nses = jdv_add_pruned(ses, nses, 32, stored_prev, 2, T);
  // Added: the night's two sessions, the restful spell and both walks. Not:
  // last night's sleep as stored (the OS still keeps it: its copy counts) and
  // the late walk as stored (the OS's walk overlaps it).
  CHECK_EQ(nses, 7);
  const JdvSession want[] = {
    at(JDV_ACT_WALK, -14 * 60, -13 * 60), at(JDV_ACT_SLEEP, -60, 120), at(JDV_ACT_SLEEP, 150, 420),
    at(JDV_ACT_RESTFUL, 180, 240), at(JDV_ACT_WALK, 720, 750), at(JDV_ACT_SLEEP, 1390, 1830),
    at(JDV_ACT_WALK, 1430, 1450),
  };
  CHECK(memcmp(ses, want, sizeof(want)) == 0);  // sorted by start
  derive(&day, NULL);
  CHECK(day.flags & JDV_DF_MAIN_SLEEP);
  CHECK_EQ(day.sleep_start, -60);
  CHECK_EQ(day.sleep_end, 420);
  CHECK_EQ(day.est_sleep_min, 450);
  CHECK(day.flags & JDV_DF_RHR_VALID);
  CHECK_EQ(day.rhr_samples, 20);

  // The next build of the same day finds what this one stored (the sessions
  // starting on it) and comes to the same list, in the same order: nothing
  // to write.
  JdvSession again[32];
  memcpy(again, os, sizeof(os));
  int n = jdv_add_pruned(again, 2, 32, want + 2, 5, T);
  n = jdv_add_pruned(again, n, 32, stored_prev, 2, T);
  CHECK_EQ(n, 7);
  CHECK(memcmp(again, want, sizeof(want)) == 0);

  // Equal starts sort by end, then type (overlaps of other types stay); max
  // caps what is added.
  JdvSession tie[4] = { at(JDV_ACT_RESTFUL, 60, 120) };
  JdvSession more[] = { at(JDV_ACT_SLEEP, 60, 120), at(JDV_ACT_WALK, 60, 90), at(JDV_ACT_RUN, 0, 30) };
  CHECK_EQ(jdv_add_pruned(tie, 1, 4, more, 3, T), 4);
  CHECK_EQ(tie[0].type, JDV_ACT_RUN);
  CHECK_EQ(tie[1].type, JDV_ACT_WALK);
  CHECK_EQ(tie[2].type, JDV_ACT_SLEEP);
  CHECK_EQ(tie[3].type, JDV_ACT_RESTFUL);
  JdvSession small[2] = { at(JDV_ACT_WALK, 0, 30) };
  CHECK_EQ(jdv_add_pruned(small, 1, 2, stored_day, 5, T), 2);
}

static void test_still_spells(void) {
  JdvDay day;
  static uint8_t tl[JDV_MIN_PER_DAY];
  const JdvMinute still = { .steps = 0, .vmc = 10 };

  // 90 still minutes with one fidget minute (5 steps): one spell of 90 (D-20).
  reset_day();
  set_range(600, 690, still);
  cur[640] = (JdvMinute){ .steps = 5, .vmc = 400 };
  derive(&day, tl);
  CHECK_EQ(day.long_still_spells, 1);
  CHECK_EQ(day.longest_spell_min, 90);
  CHECK_EQ(day.still_minutes, 89);
  CHECK_EQ(tl[640], JDV_TL_LONG);
  CHECK_EQ(tl[599], JDV_TL_MOVING);

  // Two consecutive moving minutes end a spell: 50 + 48, no long spell.
  reset_day();
  set_range(600, 700, still);
  cur[650] = cur[651] = (JdvMinute){ .steps = 2, .vmc = 300 };
  derive(&day, NULL);
  CHECK_EQ(day.long_still_spells, 0);
  CHECK_EQ(day.longest_spell_min, 0);

  // One minute with ≥ 10 steps ends it too.
  reset_day();
  set_range(600, 700, still);
  cur[650] = (JdvMinute){ .steps = 12, .vmc = 900 };
  derive(&day, NULL);
  CHECK_EQ(day.long_still_spells, 0);

  // Sleep and unworn minutes end spells and are not still.
  reset_day();
  set_range(600, 700, still);
  cur[650].flags = JDV_MF_INVALID;
  set_range(800, 900, still);
  add_sleep(850, 900);
  derive(&day, tl);
  CHECK_EQ(day.long_still_spells, 0);
  CHECK_EQ(tl[650], JDV_TL_NONE);
  CHECK_EQ(tl[860], JDV_TL_SLEEP);

  // Two long spells, longest 100.
  reset_day();
  set_range(500, 570, still);
  set_range(700, 800, still);
  derive(&day, NULL);
  CHECK_EQ(day.long_still_spells, 2);
  CHECK_EQ(day.longest_spell_min, 100);
}

static void test_valid_day(void) {
  JdvDay day;
  reset_day();
  set_range(0, 841, (JdvMinute){ .flags = JDV_MF_INVALID });  // 599 worn minutes left
  derive(&day, NULL);
  CHECK_EQ(day.worn_minutes, 599);
  CHECK(!(day.flags & JDV_DF_VALID));
  cur[0].flags = 0;
  derive(&day, NULL);
  CHECK(day.flags & JDV_DF_VALID);
  CHECK_EQ(day.steps, 599);  // minute 0 was reset to 0 steps

  // Sleep minutes do not count towards the 10 h.
  reset_day();
  set_range(0, 841, (JdvMinute){ .flags = JDV_MF_INVALID });
  cur[0].flags = 0;
  add_sleep(1430, 1440);
  derive(&day, NULL);
  CHECK(!(day.flags & JDV_DF_VALID));
}

static JdvDay days[200];

static void make_days(int n, uint32_t steps) {
  memset(days, 0, sizeof(days));
  for (int i = 0; i < n; i++) {
    days[i].day_index = (uint16_t)(1000 + i);
    days[i].flags = JDV_DF_VALID | JDV_DF_MAIN_SLEEP | JDV_DF_RHR_VALID;
    days[i].steps = steps;
    days[i].worn_minutes = 900;
    days[i].est_sleep_min = 435;
    days[i].time_in_bed_min = 450;
    days[i].sleep_end = 420;
    days[i].rhr_bpm = 54;
    days[i].long_still_spells = 1;
    days[i].sri_7d = JDV_SRI_NONE;
  }
}

static void test_zone(void) {
  JdvConfig cfg = { 0 };
  make_days(11, 0);
  for (int i = 0; i < 10; i++) days[i].steps = (uint32_t)(5000 + 500 * i);
  jdv_apply_zone(days, 11, 10, &cfg);
  CHECK_EQ(days[10].zone_low, 7000);  // P60 of 5000..9500 = 7500
  CHECK_EQ(days[10].zone_high, 8000);

  for (int i = 0; i < 10; i++) days[i].steps = 12000;
  jdv_apply_zone(days, 11, 10, &cfg);
  CHECK_EQ(days[10].zone_low, 9500);  // capped at 10,000
  CHECK_EQ(days[10].zone_high, 10500);
  cfg.age60 = true;
  jdv_apply_zone(days, 11, 10, &cfg);
  CHECK_EQ(days[10].zone_low, 7500);  // capped at 8,000
  cfg.age60 = false;

  // Invalid days are skipped; fewer than 3 valid days: no zone.
  for (int i = 0; i < 10; i++) days[i].flags = 0;
  days[9].flags = days[8].flags = JDV_DF_VALID;
  jdv_apply_zone(days, 11, 10, &cfg);
  CHECK_EQ(days[10].zone_low, 0);

  cfg.zone_fixed = true;
  cfg.fixed_low = 6000;
  cfg.fixed_high = 7000;
  jdv_apply_zone(days, 11, 10, &cfg);
  CHECK_EQ(days[10].zone_low, 6000);
  CHECK(days[10].flags & JDV_DF_ZONE_OVERRIDE);
}

static void test_sri(void) {
  static JdvDayBitmaps bm[8];
  const JdvDayBitmaps *win[8];
  int sri = 0;
  int32_t pairs = 0;
  memset(bm, 0, sizeof(bm));
  for (int d = 0; d < 8; d++) {
    memset(bm[d].worn, 0xFF, JDV_BMP_BYTES);
    for (int i = 0; i < 420; i++) bm[d].sleep[i >> 3] |= (uint8_t)(1 << (i & 7));
    win[d] = &bm[d];
  }
  CHECK(jdv_sri(win, &sri, &pairs));
  CHECK_EQ(pairs, 7 * 1440);
  CHECK_EQ(sri, 100);

  // Alternate between sleeping 0–8 h and 8–16 h: agree only 16–24 h → -33.
  for (int d = 0; d < 8; d++) {
    memset(bm[d].sleep, 0, JDV_BMP_BYTES);
    int from = (d & 1) ? 480 : 0;
    for (int i = from; i < from + 480; i++) bm[d].sleep[i >> 3] |= (uint8_t)(1 << (i & 7));
  }
  CHECK(jdv_sri(win, &sri, &pairs));
  CHECK_EQ(sri, -33);

  // Missing days drop below 7,200 valid pairs.
  win[3] = NULL;
  win[5] = NULL;
  CHECK(!jdv_sri(win, &sri, &pairs));
  CHECK_EQ(pairs, 3 * 1440);
}

static void test_summary(void) {
  JdvConfig cfg = { 0 };
  JdvSummary s;
  const uint16_t today = 1000 + 40;

  // 40 complete days at 7,400 plus today: everything usual.
  make_days(41, 7400);
  days[40].flags |= JDV_DF_PARTIAL;
  for (int i = 0; i < 41; i++) jdv_apply_zone(days, 41, i, &cfg);
  days[40].sri_7d = 80;
  days[40].flags |= JDV_DF_SRI_VALID;
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK(s.steps_ok);
  CHECK_EQ(s.steps_mean, 7400);
  CHECK(s.zone_ok);
  CHECK_EQ(s.zone_low, 6900);
  CHECK_EQ(s.in_zone, 7);
  CHECK_EQ(s.in_zone_of, 7);
  CHECK_EQ(s.steps_trend, JDV_TREND_USUAL);
  CHECK_EQ(s.sleep_mean_min, 435);
  CHECK_EQ(s.sleep_trend, JDV_TREND_USUAL);
  CHECK_EQ(s.sri_band, JDV_BAND_FAIRLY);
  CHECK_EQ(s.wake_spread_min, 0);
  CHECK_EQ(s.rhr_bpm, 54);
  CHECK(s.range_ok);
  CHECK_EQ(s.rhr_trend, JDV_TREND_USUAL);
  CHECK_EQ(s.spells_x10, 10);
  CHECK_EQ(s.still_trend, JDV_TREND_USUAL);
  CHECK_EQ(s.days_so_far, 40);

  // Last 7 days 15% more steps, 30 min shorter sleep, 3 bpm higher, 2 spells/day.
  for (int k = 1; k <= 7; k++) {
    days[40 - k].steps = 8510;
    days[40 - k].long_still_spells = 2;
  }
  for (int k = 0; k <= 6; k++) {
    days[40 - k].est_sleep_min = 405;
    days[40 - k].rhr_bpm = 57;
    days[40 - k].sleep_end = k & 1 ? 390 : 450;  // ±30 min
  }
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK_EQ(s.steps_trend, JDV_TREND_MORE);
  CHECK_EQ(s.sleep_trend, JDV_TREND_LESS);
  CHECK_EQ(s.rhr_trend, JDV_TREND_MORE);
  CHECK_EQ(s.still_trend, JDV_TREND_MORE);
  CHECK_EQ(s.wake_spread_min, 30);
  CHECK(!s.rhr_elevated);  // opt-in only
  cfg.rhr_note = true;
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK(!s.rhr_elevated);  // +3 bpm is under +5
  for (int k = 0; k < 3; k++) days[40 - k].rhr_bpm = 60;
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK(s.rhr_elevated);

  // Learning: 3 complete days plus today (§7.8, mockup "Learning").
  make_days(4, 7400);
  for (int i = 0; i < 4; i++) days[i].day_index = (uint16_t)(today - 3 + i);
  days[3].flags |= JDV_DF_PARTIAL;
  jdv_summarize(days, 4, today, &cfg, &s);
  CHECK(!s.steps_ok);
  CHECK_EQ(s.steps_need, 1);
  CHECK_EQ(s.sleep_need, 0);  // 4 nights incl. last night
  CHECK(s.rhr_ok);
  CHECK(!s.range_ok);
  CHECK_EQ(s.range_need, 17);
  CHECK_EQ(s.days_so_far, 3);
  CHECK_EQ(s.in_zone_of, 3);
}

static void test_weekly(void) {
  int32_t w[12];
  // today = Wednesday; this week has Mon and Tue complete.
  uint16_t today = jdv_day_index(2026, 12, 9);
  make_days(100, 7000);
  for (int i = 0; i < 100; i++) days[i].day_index = (uint16_t)(today - 99 + i);
  days[98].steps = 9000;  // Tuesday
  jdv_weekly_steps(days, 100, today, w);
  CHECK_EQ(w[11], 8000);
  CHECK_EQ(w[10], 7000);
  jdv_weekly_sleep(days, 100, today, w);
  CHECK_EQ(w[11], 435);
}

// DST days (D-111, D-113): 23 and 25 hours, every minute counted, bitmaps and
// the timeline by clock minute; a clock minute the day lacks or has twice is
// left out of the bitmaps, so SRI skips it (§4.4).
static void test_dst_days(void) {
  JdvDay day;
  JdvDayBitmaps bm;
  static uint8_t tl[JDV_MIN_PER_DAY];

  // DST starts: 02:00 is 03:00, 1,380 minutes.
  reset_day();
  clock_change(1380, 120, 60);
  add_sleep(-60, 360);  // 23:00 to 07:00 on the clock: 7 hours
  JdvDayInput in = input(1380);
  jdv_derive_day(&in, &day, &bm, tl);
  CHECK(!(day.flags & JDV_DF_PARTIAL));
  CHECK(!(day.flags & JDV_DF_TRAVEL));
  CHECK_EQ(day.utc_offset_q, 4);
  CHECK_EQ(day.steps, 1380);  // the minutes' sum (1 step each)
  CHECK_EQ(day.worn_minutes, 1380);
  CHECK_EQ(day.sleep_start, -60);
  CHECK_EQ(day.sleep_end, 420);
  CHECK_EQ(day.time_in_bed_min, 420);
  CHECK(jdv_bit(bm.sleep, 100));
  CHECK(!jdv_bit(bm.worn, 150));   // 02:30 did not happen
  CHECK(!jdv_bit(bm.sleep, 150));
  CHECK(jdv_bit(bm.sleep, 200));   // minute 140
  CHECK(jdv_bit(bm.sleep, 419));
  CHECK(!jdv_bit(bm.sleep, 420));
  CHECK(jdv_bit(bm.worn, 1439));
  CHECK_EQ(tl[150], JDV_TL_NONE);
  CHECK_EQ(tl[200], JDV_TL_SLEEP);
  CHECK_EQ(tl[1439], JDV_TL_MOVING);
  // Today at 03:30 on the clock: minute 150 of the day.
  derive_at(&day, tl, 150);
  CHECK(day.flags & JDV_DF_PARTIAL);
  CHECK_EQ(tl[209], JDV_TL_SLEEP);
  CHECK_EQ(tl[210], JDV_TL_FUTURE);

  // DST ends: 03:00 is 02:00 again, 1,500 minutes.
  reset_day();
  clock_change(1500, 180, -60);
  const JdvMinute off = { .flags = JDV_MF_INVALID };
  set_range(120, 180, off);  // 02:00–03:00 the first time: not worn
  in = input(1500);
  jdv_derive_day(&in, &day, &bm, tl);
  CHECK(!(day.flags & JDV_DF_TRAVEL));
  CHECK_EQ(day.worn_minutes, 1440);
  CHECK_EQ(day.steps, 1440);
  CHECK(!jdv_bit(bm.worn, 150));  // twice on the clock: left out
  CHECK(jdv_bit(bm.worn, 119));
  CHECK(jdv_bit(bm.worn, 180));
  CHECK_EQ(tl[150], JDV_TL_MOVING);  // the later of the two
  CHECK_EQ(tl[1439], JDV_TL_MOVING);
  // A night that ends in the repeated hour, the second time.
  add_sleep(-60, 200);  // until minute 200: 02:20 on the clock
  in = input(1500);
  jdv_derive_day(&in, &day, &bm, NULL);
  CHECK_EQ(day.sleep_end, 140);
  CHECK_EQ(day.time_in_bed_min, 260);
}

// A travel day (more than an hour off 24 h, D-112): flagged, its minutes all
// kept, and left out of the steps and still-time averages, the zone's
// history, the weekly steps and the wake-time spread. Sleep and RHR keep it.
static void test_travel(void) {
  JdvDay day;
  static uint8_t tl[JDV_MIN_PER_DAY];
  reset_day();
  clock_change(1800, 1440, -360);  // 30 hours: 6 hours west at midnight
  add_sleep(1700, 1800);
  derive(&day, tl);
  CHECK(day.flags & JDV_DF_TRAVEL);
  CHECK(day.flags & JDV_DF_VALID);
  CHECK_EQ(day.steps, 1800);
  CHECK_EQ(day.worn_minutes, 1800);
  CHECK_EQ(day.sleep_start, 1700 - 360);
  CHECK_EQ(tl[1350], JDV_TL_SLEEP);  // minute 1710, the later 22:30

  JdvConfig cfg = { 0 };
  JdvSummary s;
  const uint16_t today = 1000 + 40;
  make_days(41, 7400);
  days[40].flags |= JDV_DF_PARTIAL;
  days[37].flags |= JDV_DF_TRAVEL;
  days[37].steps = 30000;
  days[37].long_still_spells = 9;
  days[37].sleep_end = 900;
  days[37].est_sleep_min = 300;
  for (int i = 0; i < 41; i++) jdv_apply_zone(days, 41, i, &cfg);
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK(s.steps_ok);
  CHECK_EQ(s.steps_mean, 7400);
  CHECK_EQ(s.in_zone_of, 6);
  CHECK_EQ(s.in_zone, 6);
  CHECK_EQ(s.steps_trend, JDV_TREND_USUAL);
  CHECK_EQ(s.spells_x10, 10);
  CHECK_EQ(s.still_trend, JDV_TREND_USUAL);
  CHECK_EQ(s.wake_spread_min, 0);
  CHECK(s.sleep_mean_min < 435);  // the night counts for sleep
  // The zone's history leaves it out.
  make_days(11, 7000);
  for (int i = 6; i < 10; i++) {
    days[i].flags |= JDV_DF_TRAVEL;
    days[i].steps = 30000;
  }
  jdv_apply_zone(days, 11, 10, &cfg);
  CHECK_EQ(days[10].zone_low, 6500);
  CHECK_EQ(days[10].zone_high, 7500);
  // So do the weekly steps.
  int32_t w[12];
  uint16_t wed = jdv_day_index(2026, 12, 9);
  make_days(100, 7000);
  for (int i = 0; i < 100; i++) days[i].day_index = (uint16_t)(wed - 99 + i);
  days[98].steps = 30000;
  days[98].flags |= JDV_DF_TRAVEL;
  jdv_weekly_steps(days, 100, wed, w);
  CHECK_EQ(w[11], 7000);
}

// ------------------------------------------------------------ edge fixtures (docs/CODE-REVIEW.md §11)
//
// These pin what the code does at the edges of each rule. Where an approved
// fix changes a result, the expected value changes in the same commit, with
// the finding's number beside it.

static void test_edges_day(void) {
  JdvDay day;
  static uint8_t tl[JDV_MIN_PER_DAY];
  const JdvMinute still = { .steps = 0, .vmc = 10 };

  // Fixture 3: a night from 22:30 to 06:30 with HR samples on both dates.
  reset_day();
  add_sleep(-90, 390);
  const uint8_t evening[3] = { 48, 49, 50 };
  for (int i = 0; i < 3; i++) minute_at(-85 + 30 * i)->hr_bpm = evening[i];
  for (int i = 0; i < 13; i++) minute_at(30 * i)->hr_bpm = (uint8_t)(52 + i);
  derive(&day, NULL);
  CHECK_EQ(day.sleep_start, -90);
  CHECK_EQ(day.sleep_end, 390);
  CHECK_EQ(day.time_in_bed_min, 480);
  CHECK_EQ(day.rhr_samples, 16);
  CHECK_EQ(day.rhr_bpm, 49);  // P10 of 16 = the 2nd lowest, from the evening before
  // A session that starts 30 s after a whole minute is in that minute
  // (F-25: rounded down; it was rounded toward zero, to -89).
  ses[0].start += 30;
  derive(&day, NULL);
  CHECK_EQ(day.sleep_start, -90);
  CHECK_EQ(day.time_in_bed_min, 479);  // unchanged: 479.5 min, rounded down as before

  // Fixture 4: awake gaps inside a sleep period are asleep for still time,
  // the valid day and the timeline (F-05, algorithm version 2; version 1
  // counted the 40-minute gap as still time and the 60-minute one as a spell).
  reset_day();
  add_sleep(-60, 120);
  add_sleep(160, 420);  // a 40-minute gap, merged into one period
  set_range(120, 160, still);
  derive(&day, tl);
  CHECK_EQ(day.algo_version, 2);
  CHECK_EQ(day.time_in_bed_min, 480);
  CHECK_EQ(day.est_sleep_min, 440);
  CHECK_EQ(day.still_minutes, 0);
  CHECK_EQ(day.long_still_spells, 0);
  CHECK_EQ(tl[130], JDV_TL_SLEEP);
  // The stored sleep bitmap stays session by session (SRI, §4.4).
  JdvDayBitmaps bm;
  JdvDayInput in = input(JDV_MIN_PER_DAY);
  jdv_derive_day(&in, &day, &bm, NULL);
  CHECK(jdv_bit(bm.sleep, 100));
  CHECK(!jdv_bit(bm.sleep, 130));
  reset_day();
  add_sleep(-60, 120);
  add_sleep(180, 420);  // a 60-minute gap: still merged (≤ 60 min)
  set_range(120, 180, still);
  derive(&day, tl);
  CHECK_EQ(day.time_in_bed_min, 480);
  CHECK_EQ(day.still_minutes, 0);
  CHECK_EQ(day.long_still_spells, 0);
  CHECK_EQ(day.longest_spell_min, 0);
  CHECK_EQ(tl[150], JDV_TL_SLEEP);
  reset_day();
  add_sleep(-60, 120);
  add_sleep(181, 420);  // a 61-minute gap: two periods, so the gap is awake
  set_range(120, 181, still);
  derive(&day, tl);
  CHECK_EQ(day.still_minutes, 61);
  CHECK_EQ(day.long_still_spells, 1);
  CHECK_EQ(day.longest_spell_min, 61);
  CHECK_EQ(tl[150], JDV_TL_LONG);
  // The gap's worn minutes do not count toward the 10 h of a valid day.
  reset_day();
  set_range(0, JDV_MIN_PER_DAY, (JdvMinute){ .flags = JDV_MF_INVALID });
  add_sleep(-60, 120);
  add_sleep(160, 420);
  set_range(120, 160, still);                              // 40 worn minutes in the gap
  set_range(600, 1160, (JdvMinute){ .steps = 1, .vmc = 300 });  // 560 worn awake minutes
  derive(&day, NULL);
  CHECK_EQ(day.worn_minutes, 600);
  CHECK(!(day.flags & JDV_DF_VALID));
  set_range(1160, 1200, (JdvMinute){ .steps = 1, .vmc = 300 });  // 600 worn awake minutes
  derive(&day, NULL);
  CHECK(day.flags & JDV_DF_VALID);

  // Fixture 5: today at 10:00.
  reset_day();
  derive_at(&day, tl, 600);
  CHECK(day.flags & JDV_DF_PARTIAL);
  CHECK_EQ(tl[599], JDV_TL_MOVING);
  CHECK_EQ(tl[600], JDV_TL_FUTURE);
  derive(&day, NULL);
  CHECK(!(day.flags & JDV_DF_PARTIAL));

  // Fixture 9: a day the watch was not worn.
  reset_day();
  set_range(0, JDV_MIN_PER_DAY, (JdvMinute){ .flags = JDV_MF_INVALID });
  derive(&day, NULL);
  CHECK_EQ(day.worn_minutes, 0);
  CHECK(!(day.flags & JDV_DF_VALID));

  // Fixture 10: 25 sleep sessions, 30 min apart: only the first 24 are used (F-26).
  reset_day();
  for (int k = 0; k < 25; k++) add_sleep(-600 + 35 * k, -600 + 35 * k + 5);
  derive(&day, NULL);
  CHECK_EQ(day.sleep_start, -600);
  CHECK_EQ(day.sleep_end, 210);  // the 24th session's end; the 25th ends at 245
  CHECK_EQ(day.est_sleep_min, 120);
  CHECK_EQ(left_out, 1);  // and the build is told, to log it
  // 17 sleep periods of 5 min, 80 min apart: the 17th is left out and counted.
  reset_day();
  for (int k = 0; k < 17; k++) add_sleep(80 * k, 80 * k + 5);
  derive(&day, NULL);
  CHECK_EQ(left_out, 1);
  CHECK_EQ(day.sleep_end, 5);   // the first is the main sleep (none is longer)
  CHECK_EQ(day.nap_min, 75);    // 15 naps; the 17th period's 5 min are not in it
  // Real nights leave nothing out.
  reset_day();
  add_sleep(-60, 420);
  derive(&day, NULL);
  CHECK_EQ(left_out, 0);
}

static void test_edges_summary(void) {
  JdvConfig cfg = { 0 };
  JdvSummary s;
  const uint16_t today = 1000 + 40;

  // Fixture 1: SRI bands from the stored, rounded value (F-03, option B).
  const struct { int8_t sri; JdvSriBand band; } bands[] = {
    { 71, JDV_BAND_VARIABLE }, { 72, JDV_BAND_FAIRLY }, { 83, JDV_BAND_FAIRLY }, { 84, JDV_BAND_VERY },
  };
  make_days(41, 7400);
  days[40].flags |= JDV_DF_SRI_VALID;
  for (unsigned i = 0; i < sizeof(bands) / sizeof(bands[0]); i++) {
    days[40].sri_7d = bands[i].sri;
    jdv_summarize(days, 41, today, &cfg, &s);
    CHECK_EQ(s.sri_band, bands[i].band);
  }

  // Fixture 2: wake-time spread, rounded to 5 min from the exact SD (F-04;
  // it was floored first: 27.6 gave 25 and 32.6 gave 30, "a little").
  const struct { int16_t ends[7]; int spread; const char *word; } spreads[] = {
    { { 386, 391, 402, 405, 433, 443, 466 }, 30, "a little" },  // SD 27.60
    { { 362, 383, 388, 390, 403, 426, 451 }, 25, "a little" },  // SD 27.42
    { { 368, 375, 402, 405, 408, 426, 465 }, 30, "a little" },  // SD 30.00
    { { 347, 367, 376, 383, 394, 405, 457 }, 30, "a little" },  // SD 32.41
    { { 347, 365, 379, 396, 418, 436, 437 }, 35, "somewhat" },  // SD 32.54
    { { 376, 384, 395, 406, 418, 457, 467 }, 35, "somewhat" },  // SD 32.60
    { { 342, 351, 396, 461, 469, 469, 508 }, 60, "somewhat" },  // SD 60.00
    { { 400, 400, 403, 404, 404, 405, 407 }, 0, "a little" },   // SD 2.37
  };
  for (unsigned i = 0; i < sizeof(spreads) / sizeof(spreads[0]); i++) {
    make_days(41, 7400);
    for (int k = 0; k < 7; k++) days[34 + k].sleep_end = spreads[i].ends[k];
    jdv_summarize(days, 41, today, &cfg, &s);
    CHECK(s.spread_ok);
    CHECK_EQ(s.wake_spread_min, spreads[i].spread);
    CHECK_STR(jdv_word_spread(s.wake_spread_min), spreads[i].word);
  }
  // Exactly half a step rounds up: 4 nights at 400, 400, 405, 405 have SD 2.5.
  make_days(41, 7400);
  const int16_t half[7] = { 400, 0, 400, 0, 405, 0, 405 };
  for (int k = 0; k < 7; k++) {
    if (half[k]) days[34 + k].sleep_end = half[k];
    else days[34 + k].flags &= (uint8_t)~JDV_DF_MAIN_SLEEP;
  }
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK(s.spread_ok);
  CHECK_EQ(s.wake_spread_min, 5);

  // Fixture 6: the zone from exactly 3 valid, complete days; a partial day is left out.
  make_days(5, 7000);
  days[3].flags |= JDV_DF_PARTIAL;
  days[3].steps = 20000;
  jdv_apply_zone(days, 5, 4, &cfg);
  CHECK_EQ(days[4].zone_low, 6500);
  CHECK_EQ(days[4].zone_high, 7500);
  days[2].flags = 0;
  jdv_apply_zone(days, 5, 4, &cfg);
  CHECK_EQ(days[4].zone_low, 0);

  // Fixture 7: trend edges (§4.7). The baseline is 7,400 steps, 435 min of sleep, 1 spell a day.
  const struct { uint32_t steps; JdvTrend trend; } st[] = {
    { 8140, JDV_TREND_USUAL }, { 8141, JDV_TREND_MORE }, { 6660, JDV_TREND_USUAL }, { 6659, JDV_TREND_LESS },
  };
  for (unsigned i = 0; i < sizeof(st) / sizeof(st[0]); i++) {
    make_days(41, 7400);
    for (int k = 1; k <= 7; k++) days[40 - k].steps = st[i].steps;
    jdv_summarize(days, 41, today, &cfg, &s);
    CHECK_EQ(s.steps_trend, st[i].trend);
  }
  const struct { uint16_t sleep; JdvTrend trend; } sl[] = {
    { 455, JDV_TREND_USUAL }, { 456, JDV_TREND_MORE }, { 415, JDV_TREND_USUAL }, { 414, JDV_TREND_LESS },
  };
  for (unsigned i = 0; i < sizeof(sl) / sizeof(sl[0]); i++) {
    make_days(41, 7400);
    for (int k = 0; k <= 6; k++) days[40 - k].est_sleep_min = sl[i].sleep;
    jdv_summarize(days, 41, today, &cfg, &s);
    CHECK_EQ(s.sleep_trend, sl[i].trend);
  }
  // Still time: 9 spells in 7 days (1.29 → 1.3) is usual, 10 (1.43 → 1.4) is more.
  make_days(41, 7400);
  for (int k = 1; k <= 7; k++) days[40 - k].long_still_spells = k <= 2 ? 2 : 1;
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK_EQ(s.spells_x10, 13);
  CHECK_EQ(s.still_trend, JDV_TREND_USUAL);
  days[37].long_still_spells = 2;
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK_EQ(s.spells_x10, 14);
  CHECK_EQ(s.still_trend, JDV_TREND_MORE);
  // 8 spells in 6 valid days is 1.33, shown as 1.3: usual, as shown (F-03, option B).
  make_days(41, 7400);
  for (int k = 1; k <= 7; k++) days[40 - k].long_still_spells = k <= 3 ? 2 : 1;
  days[39].flags &= (uint8_t)~JDV_DF_VALID;  // yesterday (k = 1) does not count
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK_EQ(s.spells_x10, 13);
  CHECK_EQ(s.still_trend, JDV_TREND_USUAL);

  // Fixture 8: the elevation note at exactly baseline + 5, and with one night missing.
  cfg.rhr_note = true;
  make_days(41, 7400);
  for (int k = 0; k < 3; k++) days[40 - k].rhr_bpm = 59;
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK(s.rhr_elevated);
  days[39].flags &= (uint8_t)~JDV_DF_RHR_VALID;
  jdv_summarize(days, 41, today, &cfg, &s);
  CHECK(!s.rhr_elevated);
}

static void test_text(void) {
  char b[48];
  jdv_fmt_k(b, sizeof(b), 7412); CHECK_STR(b, "7.4k");
  jdv_fmt_k(b, sizeof(b), 12360); CHECK_STR(b, "12.4k");
  jdv_fmt_k(b, sizeof(b), 840); CHECK_STR(b, "800");
  jdv_fmt_hm(b, sizeof(b), 437, 15); CHECK_STR(b, "7 h 15 m");
  jdv_fmt_hm(b, sizeof(b), 478, 15); CHECK_STR(b, "8 h");
  jdv_fmt_hm(b, sizeof(b), 100, 5); CHECK_STR(b, "1 h 40 m");
  jdv_fmt_hm(b, sizeof(b), 40, 15); CHECK_STR(b, "45 m");
  jdv_fmt_half_h(b, sizeof(b), 444); CHECK_STR(b, "7.5 h");
  jdv_fmt_half_h(b, sizeof(b), 435); CHECK_STR(b, "7.5 h");
  jdv_fmt_half_h(b, sizeof(b), 434); CHECK_STR(b, "7 h");
  jdv_fmt_half_h(b, sizeof(b), 404); CHECK_STR(b, "6.5 h");
  jdv_fmt_zone(b, sizeof(b), 7000, 8000); CHECK_STR(b, "7.0–8.0k");
  jdv_fmt_ago(b, sizeof(b), 30); CHECK_STR(b, "just now");
  jdv_fmt_ago(b, sizeof(b), 5 * 60 + 10); CHECK_STR(b, "5 min ago");
  jdv_fmt_ago(b, sizeof(b), 2 * 3600 + 59 * 60); CHECK_STR(b, "2 h ago");
  jdv_fmt_ago(b, sizeof(b), 47 * 3600); CHECK_STR(b, "47 h ago");
  jdv_fmt_ago(b, sizeof(b), 3 * 86400); CHECK_STR(b, "3 days ago");
  jdv_fmt_last_wake(b, sizeof(b), 0, 10, 12, 4, 0, JDV_WAKE_SYNCED); CHECK_STR(b, "Today 04:00 · sent to phone");
  jdv_fmt_last_wake(b, sizeof(b), 1, 9, 12, 7, 7, JDV_WAKE_NO_PHONE);
  CHECK_STR(b, "Yesterday 07:07 · phone not reached");
  jdv_fmt_last_wake(b, sizeof(b), 3, 7, 12, 4, 1, JDV_WAKE_TIME_LIMIT); CHECK_STR(b, "7 Dec 04:01 · out of time");
  jdv_fmt_last_wake(b, sizeof(b), 40, 31, 1, 23, 59, JDV_WAKE_SYNC_FAILED);
  CHECK_STR(b, "31 Jan 23:59 · sync interrupted");
  CHECK_STR(jdv_wake_text(JDV_WAKE_DEMO), "demo, not sent");
  CHECK_STR(jdv_wake_text(JDV_WAKE_CLOSED), "closed early");
  CHECK_STR(jdv_wake_text(99), "unknown");
  jdv_fmt_spells(b, sizeof(b), 14); CHECK_STR(b, "1.4");
  jdv_fmt_date_range(b, sizeof(b), jdv_day_index(2026, 12, 1), jdv_day_index(2026, 12, 7));
  CHECK_STR(b, "1–7 Dec");
  jdv_fmt_date_range(b, sizeof(b), jdv_day_index(2026, 11, 28), jdv_day_index(2026, 12, 4));
  CHECK_STR(b, "28 Nov–4 Dec");
  CHECK_STR(jdv_word_spread(25), "a little");
  CHECK_STR(jdv_word_spread(40), "somewhat");
  CHECK_STR(jdv_word_spread(65), "a lot");

  // The mockup's example home (§7.2).
  JdvSummary s = { 0 };
  s.today = jdv_day_index(2026, 12, 8);
  s.days_so_far = 90;
  s.steps_ok = s.zone_ok = true;
  s.steps_mean = 7412; s.in_zone = 5; s.in_zone_of = 7; s.steps_trend = JDV_TREND_USUAL;
  s.sleep_ok = true; s.sleep_mean_min = 437; s.sri_band = JDV_BAND_FAIRLY; s.sleep_trend = JDV_TREND_USUAL;
  s.spread_ok = true; s.wake_spread_min = 40;
  s.rhr_ok = s.range_ok = true; s.rhr_bpm = 54; s.range_lo = 51; s.range_hi = 57; s.rhr_trend = JDV_TREND_USUAL;
  s.still_ok = true; s.spells_x10 = 14; s.still_trend = JDV_TREND_LESS;

  jdv_home_header(&s, b, sizeof(b)); CHECK_STR(b, "1–7 Dec");
  JdvHomeRow r;
  jdv_home_row(&s, JDV_METRIC_STEPS, false, &r);
  CHECK_STR(r.qualifier, "5 of 7 in zone"); CHECK_STR(r.value, "≈7.4k a day");
  jdv_home_row(&s, JDV_METRIC_SLEEP, false, &r);
  CHECK_STR(r.qualifier, "fairly consistent"); CHECK_STR(r.value, "≈7 h 15 m");
  jdv_home_row(&s, JDV_METRIC_RHR, false, &r);
  CHECK_STR(r.qualifier, "usual"); CHECK_STR(r.value, "54 bpm");
  jdv_home_row(&s, JDV_METRIC_STILL, false, &r);
  CHECK_STR(r.qualifier, "fewer than usual"); CHECK_STR(r.value, "1.4 spells a day");

  // Trends only (§4.7 table).
  jdv_home_row(&s, JDV_METRIC_STEPS, true, &r);
  CHECK_STR(r.qualifier, ""); CHECK_STR(r.value, "5 of 7 days in zone");
  jdv_home_row(&s, JDV_METRIC_SLEEP, true, &r); CHECK_STR(r.value, "Usual · consistent");
  jdv_home_row(&s, JDV_METRIC_RHR, true, &r); CHECK_STR(r.value, "Usual range");
  jdv_home_row(&s, JDV_METRIC_STILL, true, &r); CHECK_STR(r.value, "Fewer than usual");

  JdvDetailText t;
  JdvToday td = { .today_spells = 2, .today_longest = 100 };
  jdv_detail_text(&s, &td, JDV_METRIC_STEPS, false, &t);
  CHECK_STR(t.headline, "≈7.4k a day"); CHECK_STR(t.sub, "5 of 7 days in your zone");
  jdv_detail_text(&s, &td, JDV_METRIC_STEPS, true, &t);
  CHECK_STR(t.headline, "5 of 7 days"); CHECK_STR(t.sub, "in zone · around your baseline");
  jdv_detail_text(&s, &td, JDV_METRIC_SLEEP, false, &t);
  CHECK_STR(t.headline, "≈7 h 15 m"); CHECK_STR(t.sub, "Fairly consistent timing");
  CHECK_STR(t.footer, "Wake time varied ±40 min");
  jdv_detail_text(&s, &td, JDV_METRIC_SLEEP, true, &t);
  CHECK_STR(t.headline, "Usual duration"); CHECK_STR(t.footer, "Wake time varied somewhat");
  jdv_detail_text(&s, &td, JDV_METRIC_RHR, false, &t);
  CHECK_STR(t.sub, "In your usual range · 51–57");
  jdv_detail_text(&s, &td, JDV_METRIC_STILL, false, &t);
  CHECK_STR(t.headline, "2 long spells"); CHECK_STR(t.sub, "60+ min · longest 1 h 40 m");
  CHECK_STR(t.footer, "This week: 1.4 spells a day");

  CHECK_STR(jdv_glance_text(&s, false, false, false, b, sizeof(b)), "≈7.4k steps · ≈7 h 15 m");
  CHECK_STR(jdv_glance_text(&s, false, false, true, b, sizeof(b)), "≈7.4k steps · ≈7.5 h");
  CHECK(jdv_glance_text(&s, true, false, false, b, sizeof(b)) == NULL);
  CHECK_STR(jdv_glance_text(&s, false, true, false, b, sizeof(b)), "Insights paused");

  // Learning (mockup "Learning (first days)").
  JdvSummary l = { 0 };
  l.today = s.today;
  l.days_so_far = 3;
  l.steps_need = 1; l.sleep_need = 1; l.still_need = 1;
  l.rhr_ok = true; l.rhr_bpm = 57; l.range_need = 18;
  jdv_home_header(&l, b, sizeof(b)); CHECK_STR(b, "3 days so far");
  jdv_home_row(&l, JDV_METRIC_STEPS, false, &r);
  CHECK_STR(r.qualifier, "learning your baseline"); CHECK_STR(r.value, "1 more day"); CHECK(r.value_words);
  jdv_home_row(&l, JDV_METRIC_SLEEP, false, &r); CHECK_STR(r.value, "1 more night");
  jdv_home_row(&l, JDV_METRIC_RHR, false, &r);
  CHECK_STR(r.qualifier, "range in 18 nights"); CHECK_STR(r.value, "57 bpm"); CHECK(!r.value_words);
  jdv_home_row(&l, JDV_METRIC_RHR, true, &r); CHECK_STR(r.value, "Range in 18 nights");
  l.range_need = 1;
  jdv_home_row(&l, JDV_METRIC_RHR, true, &r); CHECK_STR(r.value, "Range in 1 night");
  l.range_need = 18;
  CHECK_STR(jdv_glance_text(&l, false, false, true, b, sizeof(b)), "Learning your baseline");
  // Pebble Health off: the model's summary is empty. Pause and Trends only
  // still come first (D-34, F-07).
  JdvSummary off = { 0 };
  CHECK_STR(jdv_glance_text(&off, false, false, false, b, sizeof(b)), "Learning your baseline");
  CHECK_STR(jdv_glance_text(&off, false, true, false, b, sizeof(b)), "Insights paused");
  CHECK(jdv_glance_text(&off, true, false, false, b, sizeof(b)) == NULL);

  // Texts built from the thresholds come out as before (F-29).
  jdv_detail_text(&l, &td, JDV_METRIC_STEPS, false, &t);
  CHECK_STR(t.footer, "Your zone: after 3 full days");
  char note[128];
  jdv_fmt_rhr_note(note, sizeof(note));
  CHECK_STR(note, "Higher than your baseline for 3 nights. This often happens with illness, alcohol, "
                  "short sleep, stress or altitude.");
}

int main(void) {
  test_helpers();
  test_sleep_periods();
  test_rhr();
  test_pruned_sessions();
  test_still_spells();
  test_valid_day();
  test_zone();
  test_sri();
  test_summary();
  test_weekly();
  test_dst_days();
  test_travel();
  test_edges_day();
  test_edges_summary();
  test_text();
  printf("%d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
