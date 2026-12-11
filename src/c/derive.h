// derive.h: pure metric derivation, algorithm version 2 (DESIGN.md §4, §5).
//
// No Pebble API calls in derive.c: it compiles under host gcc for the unit
// tests in test/. Everything here works on plain arrays of records.
//
// In a launch (§3): step 2, derive. model.c calls jdv_derive_day for each day
// it builds, then jdv_apply_zone and jdv_summarize; the screens read the
// results from g_model, never from here.
// Spec: §4 (every metric), §4.7 (thresholds), §5 (record layouts); D-09, D-11,
// D-12, D-13, D-15, D-17, D-18, D-19, D-20, D-49, D-51, D-106.
// Owns: no heap memory. Callers pass every array in; jdv_derive_day keeps the
// night's HR samples in one static buffer.
#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

// Stored in every day record (D-11). 2: still time and the valid day leave
// out whole sleep periods (F-05); 1: sleep sessions only.
#define JDV_ALGO_VERSION 2
#define JDV_MIN_PER_DAY 1440
#define JDV_BMP_BYTES 180
#define JDV_DAY_SECONDS 86400

// ---------------------------------------------------------------- records (§5)

// C: a struct groups named fields into one value. uint8_t, uint16_t and
// uint32_t (and the signed int8_t, int16_t) are integers of exactly 8, 16 and
// 32 bits; a plain int's size depends on the machine, and a stored record's
// must not. The compiler may put unused padding bytes between fields so that
// each starts where the CPU reads it fastest; __attribute__((packed)) forbids
// that, so these structs' bytes are exactly §5's records and go to persist
// as they are (derive.c's _Static_asserts check the sizes). The watch's CPU
// keeps the low byte of a number first (little-endian), as §5 specifies.

// Minute record, 6 bytes little-endian.
typedef struct __attribute__((packed)) {
  uint8_t steps;
  uint16_t vmc;
  uint8_t hr_bpm;       // 0 = no sample
  uint8_t orientation;  // raw
  uint8_t flags;        // JDV_MF_*
} JdvMinute;

#define JDV_MF_INVALID 0x01
#define JDV_MF_LIGHT_MASK 0x0E
#define JDV_MF_LIGHT_SHIFT 1
#define JDV_MF_MISSING 0x10  // the OS returned no record for this minute

// Activity session, 10 bytes. type = HealthActivity bit value.
typedef struct __attribute__((packed)) {
  uint8_t type;
  uint8_t reserved;
  uint32_t start;  // UTC epoch
  uint32_t end;
} JdvSession;

#define JDV_ACT_SLEEP 0x01
#define JDV_ACT_RESTFUL 0x02
#define JDV_ACT_WALK 0x04
#define JDV_ACT_RUN 0x08
#define JDV_ACT_WORKOUT 0x10

// Daily summary, 32 bytes.
typedef struct __attribute__((packed)) {
  uint16_t day_index;  // days since 2020-01-01 (local)
  uint8_t algo_version;
  uint8_t flags;       // JDV_DF_*
  uint32_t steps;
  uint16_t worn_minutes;
  uint16_t zone_low;   // 0 = none
  uint16_t zone_high;
  uint16_t still_minutes;
  uint8_t long_still_spells;
  int8_t utc_offset_q;  // quarter-hours
  uint16_t longest_spell_min;
  int16_t sleep_start;  // min relative to local midnight of the wake date
  int16_t sleep_end;
  uint16_t time_in_bed_min;
  uint16_t est_sleep_min;
  uint8_t rhr_bpm;      // 0 = none
  uint8_t rhr_samples;
  int8_t sri_7d;        // JDV_SRI_NONE = n/a
  uint8_t nap_min;      // capped at 255
} JdvDay;

#define JDV_DF_VALID 0x01
#define JDV_DF_MAIN_SLEEP 0x02
#define JDV_DF_RHR_VALID 0x04
#define JDV_DF_SRI_VALID 0x08
#define JDV_DF_PAUSED 0x10
#define JDV_DF_PARTIAL 0x20
#define JDV_DF_ZONE_OVERRIDE 0x40

#define JDV_SRI_NONE 127

// Sleep and worn bitmaps of one local day: bit i = minute i (§4.2, §4.4).
typedef struct {
  uint8_t sleep[JDV_BMP_BYTES];
  uint8_t worn[JDV_BMP_BYTES];
} JdvDayBitmaps;

// Per-minute state for the still-time timelines (§7.6).
typedef enum {
  JDV_TL_NONE = 0,  // no data / not worn
  JDV_TL_MOVING,
  JDV_TL_STILL,
  JDV_TL_LONG,      // inside a long still spell
  JDV_TL_SLEEP,
  JDV_TL_FUTURE,    // later today
} JdvTimelineState;

// ------------------------------------------------------------ configuration

#define JDV_VMC_UNCALIBRATED 0xFFFF  // S6 pending: still = steps == 0 alone

typedef struct {
  bool age60;          // 60+ age group: cap 8,000, band 6–8k
  bool zone_fixed;     // user override (§8)
  uint16_t fixed_low;
  uint16_t fixed_high;
  uint16_t vmc_still;  // JDV_VMC_UNCALIBRATED until S6
  bool rhr_note;       // elevation note opt-in (D-19)
} JdvConfig;

// Provisional thresholds in one place (§4.7, D-17, D-49).
typedef struct {
  int valid_worn_min;     // 600: valid day = ≥ 10 h worn outside sleep
  int sleep_merge_gap_s;  // 3600: merge sleep sessions across gaps ≤ 60 min
  int week_min_days;      // 4: weekly steps / still / sleep
  int rhr_min_nights;     // 3
  int rhr_min_samples;    // 12 (S5)
  int rhr_pct;            // 10: nightly RHR = P10 of the night's HR samples (§4.5)
  int range_lo_pct;       // 10: usual range = P10..P90 of the baseline nights (§4.5)
  int range_hi_pct;       // 90
  int usual_min_days;     // 14 of the 28 days before the last 7
  int zone_min_days;      // 3
  int zone_days;          // 10
  int zone_pct;           // 60
  int zone_half_width;    // 500
  int zone_step;          // 100: zone bounds are rounded to it; the lowest is one step
  int zone_cap;           // 10000
  int zone_cap_60;        // 8000
  int long_spell_min;     // 60
  int spell_break_steps;  // 10
  int sri_min_pairs;      // 7200
  int sri_fairly_x10;     // 716
  int sri_very_x10;       // 832
  int steps_trend_pct;    // 10
  int sleep_trend_min;    // 20
  int still_trend_pct;    // 20
  int still_trend_x10;    // 3 (0.3 spells/day)
  int spread_step_min;    // 5: wake-time spread is rounded to it (§4.4)
  int spread_little_min;  // 30
  int spread_lot_min;     // 60
  int rhr_elev_bpm;       // 5
  int rhr_elev_nights;    // 3
} JdvThresholds;

extern const JdvThresholds jdv_t;

// ------------------------------------------------------------ day derivation

typedef struct {
  uint16_t day_index;
  uint32_t day_start;           // UTC epoch of local midnight
  int8_t utc_offset_q;
  const JdvMinute *mins;        // 1440 records, minute 0 = local midnight
  const JdvMinute *prev_mins;   // previous day's 1440 records, or NULL
  const JdvSession *sessions;   // sessions overlapping the previous and this day
  int n_sessions;
  int32_t steps_total;          // < 0: sum the minute steps
  int16_t now_min;              // minute of "now" for today; 1440 for complete days
  uint16_t vmc_still;
} JdvDayInput;

// Derives one day's summary (zone and SRI are filled by jdv_apply_zone and
// jdv_sri, which need neighbouring days). bmp and timeline may be NULL;
// timeline holds 1440 JdvTimelineState bytes. Returns how many sleep sessions
// or periods were left out because more than 24 sessions or 16 periods came
// in (0 with real data; F-26).
int jdv_derive_day(const JdvDayInput *in, JdvDay *out, JdvDayBitmaps *bmp,
                   uint8_t *timeline);

// Adaptive zone for days[idx] from the valid days before it (§4.1). days is
// sorted by day_index. Writes zone_low/zone_high (0 = none).
void jdv_apply_zone(JdvDay *days, int n, int idx, const JdvConfig *cfg);

// SRI over 8 consecutive days (oldest first; NULL = no data). Returns true and
// writes the rounded SRI when valid_pairs ≥ 7,200 (§4.4).
bool jdv_sri(const JdvDayBitmaps *const win[8], int *sri, int32_t *valid_pairs);

// ------------------------------------------------------------ weekly summary

typedef enum {
  JDV_TREND_LEARNING = 0,
  JDV_TREND_USUAL,
  JDV_TREND_LESS,   // less / shorter / lower / fewer
  JDV_TREND_MORE,   // more / longer / higher / more
} JdvTrend;

typedef enum {
  JDV_BAND_NONE = 0,
  JDV_BAND_VARIABLE,
  JDV_BAND_FAIRLY,
  JDV_BAND_VERY,
} JdvSriBand;

typedef struct {
  uint16_t today;
  int days_so_far;  // complete days with any data (§7.8 header)

  // Steps (§4.1): the 7 complete days today-7 .. today-1.
  bool steps_ok;
  int steps_need;
  uint32_t steps_mean;
  bool zone_ok;  // today's zone
  uint16_t zone_low, zone_high;
  int in_zone, in_zone_of;
  JdvTrend steps_trend;

  // Sleep (§4.3, §4.4): nights waking on today-6 .. today.
  bool sleep_ok;
  int sleep_need;
  int sleep_mean_min;
  int bed_mean_min;
  JdvSriBand sri_band;
  int sri;
  bool spread_ok;
  int wake_spread_min;
  JdvTrend sleep_trend;

  // Resting HR (§4.5): nights waking on today-6 .. today.
  bool rhr_ok;
  int rhr_need;
  int rhr_bpm;
  bool range_ok;
  int range_need;
  int range_lo, range_hi;
  JdvTrend rhr_trend;
  bool rhr_elevated;

  // Still time (§4.6): the 7 complete days.
  bool still_ok;
  int still_need;
  int spells_x10;
  JdvTrend still_trend;
} JdvSummary;

void jdv_summarize(const JdvDay *days, int n, uint16_t today, const JdvConfig *cfg,
                   JdvSummary *out);

// 12 ISO-week values ending with the current week (out[11]); -1 = no data.
// Steps: mean over valid complete days. Sleep: mean estimated main sleep.
void jdv_weekly_steps(const JdvDay *days, int n, uint16_t today, int32_t out[12]);
void jdv_weekly_sleep(const JdvDay *days, int n, uint16_t today, int32_t out[12]);

// ------------------------------------------------------------ helpers

const JdvDay *jdv_find_day(const JdvDay *days, int n, uint16_t day_index);
int jdv_weekday(uint16_t day_index);  // 0 = Monday
void jdv_civil(uint16_t day_index, int *year, int *month, int *mday);
uint16_t jdv_day_index(int year, int month, int mday);
int jdv_percentile_u8(const uint8_t *vals, int n, int pct);  // nearest-rank
bool jdv_bit(const uint8_t *bmp, int i);

// Local days in UTC seconds (F-30). Prototype: every day is 24 hours, so
// these are an hour off across a DST change; DST support (§13.1 step 5,
// F-08) changes only these two.
uint32_t jdv_day_start(uint32_t start, int days);  // the day `days` after the one at start (< 0: before)
int jdv_days_back(uint32_t today_start, uint32_t t);  // 0: t is today or later, 1: yesterday, ...

// Whether s overlaps the day before the one at day_start, or that day: the
// sessions JdvDayInput.sessions takes (F-31).
bool jdv_session_for_day(const JdvSession *s, uint32_t day_start);

// PebbleOS keeps only today's activity sessions (§10.1 S18, D-106). At local
// midnight it deletes the sleep sessions that ended before 21:00 the evening
// before, and the other sessions that ended before midnight; HealthService
// never returns them again. True if s is one it has deleted by now, a time
// in the day that starts at today_start.
bool jdv_session_pruned(const JdvSession *s, uint32_t today_start);

// A source day before today (D-106): the source no longer returns every
// session of it, and the store still has them. Adds to the n sessions in ses
// (room for max) each stored session that PebbleOS has deleted, unless a
// session of the same type in ses overlaps it (the OS's later version of it,
// such as a walk the last build saw while it was still going on), then sorts
// ses by start. A stored session the OS still keeps is not added: the
// source's copy is the current one, and one the source no longer returns
// was dropped by the OS. Returns the new count; stored sessions past max are
// left out.
int jdv_add_pruned(JdvSession *ses, int n, int max, const JdvSession *stored, int n_stored,
                   uint32_t today_start);
