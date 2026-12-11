// derive.c: pure metric derivation, algorithm version 2 (DESIGN.md §4).
// Overview, place in a launch and spec: derive.h.
#include "derive.h"

#include <string.h>

_Static_assert(sizeof(JdvMinute) == 6, "minute record is 6 bytes");
_Static_assert(sizeof(JdvSession) == 10, "session record is 10 bytes");
_Static_assert(sizeof(JdvDay) == 32, "daily summary is 32 bytes");

const JdvThresholds jdv_t = {
  .valid_worn_min = 600,
  .sleep_merge_gap_s = 3600,
  .week_min_days = 4,
  .rhr_min_nights = 3,
  .rhr_min_samples = 12,
  .rhr_pct = 10,
  .range_lo_pct = 10,
  .range_hi_pct = 90,
  .usual_min_days = 14,
  .zone_min_days = 3,
  .zone_days = 10,
  .zone_pct = 60,
  .zone_half_width = 500,
  .zone_step = 100,
  .zone_cap = 10000,
  .zone_cap_60 = 8000,
  .long_spell_min = 60,
  .spell_break_steps = 10,
  .sri_min_pairs = 7200,
  .sri_fairly_x10 = 716,
  .sri_very_x10 = 832,
  .steps_trend_pct = 10,
  .sleep_trend_min = 20,
  .still_trend_pct = 20,
  .still_trend_x10 = 3,
  .spread_step_min = 5,
  .spread_little_min = 30,
  .spread_lot_min = 60,
  .rhr_elev_bpm = 5,
  .rhr_elev_nights = 3,
};

// ------------------------------------------------------------ small helpers

bool jdv_bit(const uint8_t *bmp, int i) { return (bmp[i >> 3] >> (i & 7)) & 1; }
static void set_bit(uint8_t *bmp, int i) { bmp[i >> 3] |= (uint8_t)(1 << (i & 7)); }

static bool is_worn(const JdvMinute *m) {
  return !(m->flags & (JDV_MF_INVALID | JDV_MF_MISSING));
}

static int div_round(int32_t a, int32_t b) {  // b > 0
  return (int)(a >= 0 ? (a + b / 2) / b : -((-a + b / 2) / b));
}

// a / b rounded down, also below zero, where C's / rounds toward zero:
// -89.5 minutes is in minute -90, not -89 (F-25). b > 0.
static int32_t floor_div(int32_t a, int32_t b) {
  return a >= 0 ? a / b : -((-a + b - 1) / b);
}

// Nearest-rank percentile of n values counted in hist (value -> count).
static int percentile_hist(const uint16_t *hist, int n, int pct) {
  if (n <= 0) return 0;
  int rank = (pct * n + 99) / 100;
  if (rank < 1) rank = 1;
  int seen = 0;
  for (int v = 0; v < 256; v++) {
    seen += hist[v];
    if (seen >= rank) return v;
  }
  return 255;
}

int jdv_percentile_u8(const uint8_t *vals, int n, int pct) {
  uint16_t hist[256];
  memset(hist, 0, sizeof(hist));
  for (int i = 0; i < n; i++) hist[vals[i]]++;
  return percentile_hist(hist, n, pct);
}

static void sort_i32(int32_t *a, int n) {
  for (int i = 1; i < n; i++) {
    int32_t v = a[i];
    int j = i - 1;
    while (j >= 0 && a[j] > v) { a[j + 1] = a[j]; j--; }
    a[j + 1] = v;
  }
}

static int32_t percentile_i32(int32_t *a, int n, int pct) {  // sorts a
  sort_i32(a, n);
  int rank = (pct * n + 99) / 100;
  if (rank < 1) rank = 1;
  return a[rank - 1];
}

static int median_i32(int32_t *a, int n) {  // sorts a; rounds half up
  sort_i32(a, n);
  if (n & 1) return (int)a[n / 2];
  return div_round(a[n / 2 - 1] + a[n / 2], 2);
}

// ------------------------------------------------------------ calendar

static int32_t days_from_civil(int y, int m, int d) {
  y -= m <= 2;
  const int32_t era = (y >= 0 ? y : y - 399) / 400;
  const int32_t yoe = y - era * 400;
  const int32_t doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  const int32_t doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  return era * 146097 + doe - 719468;
}

uint16_t jdv_day_index(int year, int month, int mday) {
  return (uint16_t)(days_from_civil(year, month, mday) - JDV_EPOCH_DAYS_1970);
}

void jdv_civil(uint16_t day_index, int *year, int *month, int *mday) {
  int32_t z = (int32_t)day_index + JDV_EPOCH_DAYS_1970 + 719468;
  const int32_t era = (z >= 0 ? z : z - 146096) / 146097;
  const int32_t doe = z - era * 146097;
  const int32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  const int32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
  const int32_t mp = (5 * doy + 2) / 153;
  const int d = (int)(doy - (153 * mp + 2) / 5 + 1);
  const int m = (int)(mp < 10 ? mp + 3 : mp - 9);
  *year = (int)(yoe + era * 400) + (m <= 2);
  *month = m;
  *mday = d;
}

int jdv_weekday(uint16_t day_index) { return (day_index + 2) % 7; }  // 2020-01-01 = Wed

// ------------------------------------------------------------ local days (D-111)

void jdv_clock_plain(JdvDayClock *c, uint32_t start, int8_t off_q) {
  memset(c, 0, sizeof(*c));
  c->start = start;
  c->n_min = JDV_MIN_PER_DAY;
  c->off_q = off_q;
  c->n_seg = 1;
}

int jdv_clock_min(const JdvDayClock *c, int i) {
  int k = 0;
  while (k + 1 < c->n_seg && c->seg[k + 1].from <= i) k++;
  return i + c->seg[k].shift;
}

int32_t jdv_clock_min_at(const JdvDayClock *c, uint32_t t) {
  if (t < c->start) return floor_div((int32_t)(t - c->start), 60) + c->before;
  return jdv_clock_min(c, (int)((t - c->start) / 60));
}

bool jdv_session_for_day(const JdvSession *s, uint32_t prev_start, uint32_t day_end) {
  return s->end > prev_start && s->start < day_end;
}

// PebbleOS (services/activity/activity_sessions.c,
// prv_get_earliest_end_times_utc): sleep sessions are kept while they end at
// or after 21:00 the evening before (midnight − 3 h), the others while they
// end at or after midnight. Naps and restful sleep count as sleep.
#define OS_SLEEP_KEPT_BEFORE_MIDNIGHT_S (3 * 3600)

bool jdv_session_pruned(const JdvSession *s, uint32_t today_start) {
  bool sleep = (s->type & (JDV_ACT_SLEEP | JDV_ACT_RESTFUL)) != 0;
  uint32_t kept_from = sleep ? today_start - OS_SLEEP_KEPT_BEFORE_MIDNIGHT_S : today_start;
  return s->end < kept_from;
}

int jdv_add_pruned(JdvSession *ses, int n, int max, const JdvSession *stored, int n_stored,
                   uint32_t today_start) {
  for (int i = 0; i < n_stored && n < max; i++) {
    const JdvSession *s = &stored[i];
    if (!jdv_session_pruned(s, today_start)) continue;
    bool overlapped = false;
    for (int j = 0; j < n && !overlapped; j++) {
      overlapped = ses[j].type == s->type && ses[j].start < s->end && s->start < ses[j].end;
    }
    if (!overlapped) ses[n++] = *s;
  }
  // Insertion sort by start, then end, then type: the same sessions always
  // come out in the same order, so a build that changed nothing writes nothing.
  for (int i = 1; i < n; i++) {
    JdvSession v = ses[i];
    int j = i - 1;
    while (j >= 0 && (ses[j].start > v.start ||
                      (ses[j].start == v.start && (ses[j].end > v.end ||
                                                   (ses[j].end == v.end && ses[j].type > v.type))))) {
      ses[j + 1] = ses[j];
      j--;
    }
    ses[j + 1] = v;
  }
  return n;
}

const JdvDay *jdv_find_day(const JdvDay *days, int n, uint16_t day_index) {
  int lo = 0, hi = n - 1;
  while (lo <= hi) {
    int mid = (lo + hi) / 2;
    if (days[mid].day_index == day_index) return &days[mid];
    if (days[mid].day_index < day_index) lo = mid + 1; else hi = mid - 1;
  }
  return NULL;
}

// ------------------------------------------------------------ sleep periods (§4.2)

#define MAX_SLEEP 24
#define MAX_PERIODS 16

typedef struct {
  uint32_t start, end, sleep_s;
} Period;

// Sessions and periods past the caps are left out and counted in *left_out
// (F-26), so the build can log that it happened.
static int sleep_periods(const JdvSession *ses, int n, Period *out, int *left_out) {
  uint32_t st[MAX_SLEEP], en[MAX_SLEEP];
  int k = 0;
  for (int i = 0; i < n; i++) {
    if (!(ses[i].type & JDV_ACT_SLEEP) || ses[i].end <= ses[i].start) continue;
    if (k == MAX_SLEEP) { (*left_out)++; continue; }
    // insertion sort by start
    int j = k - 1;
    while (j >= 0 && st[j] > ses[i].start) { st[j + 1] = st[j]; en[j + 1] = en[j]; j--; }
    st[j + 1] = ses[i].start;
    en[j + 1] = ses[i].end;
    k++;
  }
  int np = 0;
  for (int i = 0; i < k; i++) {
    if (np > 0 && st[i] <= out[np - 1].end + (uint32_t)jdv_t.sleep_merge_gap_s) {
      Period *p = &out[np - 1];
      if (en[i] > p->end) {
        p->sleep_s += en[i] - (st[i] > p->end ? st[i] : p->end);
        p->end = en[i];
      }
    } else if (np < MAX_PERIODS) {
      out[np++] = (Period){ st[i], en[i], en[i] - st[i] };
    } else {
      (*left_out)++;
    }
  }
  return np;
}

// ------------------------------------------------------------ day derivation

// Per-minute working state of the day being derived, one bit per minute from
// its start (static: too big for the watch's stack; store.c explains static).
#define DAY_BYTES (JDV_MAX_DAY_MIN / 8)
static uint8_t s_sleep[DAY_BYTES];   // inside a sleep session
static uint8_t s_asleep[DAY_BYTES];  // inside a sleep period
static uint8_t s_worn[DAY_BYTES];
static uint8_t s_long[DAY_BYTES];    // inside a long still spell

// The timeline state of minute i of the day, before long spells (§4.6).
static int state_of(const JdvDayInput *in, int i) {
  const JdvMinute *m = &in->mins[i];
  if (i >= in->now_min) return JDV_TL_FUTURE;
  if (jdv_bit(s_asleep, i)) return JDV_TL_SLEEP;
  if (!is_worn(m)) return JDV_TL_NONE;
  if (m->steps == 0 && m->vmc <= in->vmc_still) return JDV_TL_STILL;
  return JDV_TL_MOVING;
}

// Minutes [a, b) of the day (UTC, clipped to it) into bits.
static void mark(uint8_t *bits, uint32_t start, int n, uint32_t a, uint32_t b) {
  uint32_t end = start + (uint32_t)n * 60;
  if (a < start) a = start;
  if (b > end) b = end;
  for (uint32_t t = a; t < b; t += 60) set_bit(bits, (int)((t - start) / 60));
}

// The day's minutes laid out by the clock (D-113): bitmaps and timeline get
// clock minute 0 .. 1439. A clock minute the day has twice (DST ends, a trip
// west) or not at all (DST starts, a trip east) is neither worn nor asleep, so
// SRI skips it (§4.4); the timeline shows the later of two minutes, and no
// data where there is none.
static void by_clock(const JdvDayInput *in, JdvDayBitmaps *bmp, uint8_t *timeline) {
  const JdvDayClock *c = in->clock;
  static uint8_t once[JDV_BMP_BYTES], twice[JDV_BMP_BYTES];
  memset(once, 0, sizeof(once));
  memset(twice, 0, sizeof(twice));
  for (int i = 0; i < c->n_min; i++) {
    int w = jdv_clock_min(c, i);
    if (w < 0 || w >= JDV_MIN_PER_DAY) continue;
    if (jdv_bit(once, w)) set_bit(twice, w);
    else set_bit(once, w);
  }
  if (timeline) memset(timeline, JDV_TL_NONE, JDV_MIN_PER_DAY);
  for (int i = 0; i < c->n_min; i++) {
    int w = jdv_clock_min(c, i);
    if (w < 0 || w >= JDV_MIN_PER_DAY) continue;
    if (timeline) timeline[w] = (uint8_t)(jdv_bit(s_long, i) ? JDV_TL_LONG : state_of(in, i));
    if (jdv_bit(twice, w)) continue;
    if (jdv_bit(s_worn, i)) set_bit(bmp->worn, w);
    if (jdv_bit(s_sleep, i)) set_bit(bmp->sleep, w);
  }
}

int jdv_derive_day(const JdvDayInput *in, JdvDay *out, JdvDayBitmaps *bmp_out,
                   uint8_t *timeline) {
  const JdvDayClock *c = in->clock;
  const int n = c->n_min;
  memset(out, 0, sizeof(*out));
  out->day_index = in->day_index;
  out->algo_version = JDV_ALGO_VERSION;
  out->utc_offset_q = c->off_q;
  out->sri_7d = JDV_SRI_NONE;
  if (in->now_min < n) out->flags |= JDV_DF_PARTIAL;
  if (jdv_travel_day(n)) out->flags |= JDV_DF_TRAVEL;

  const uint32_t day_start = c->start;
  const uint32_t day_end = day_start + (uint32_t)n * 60;
  const uint32_t prev_start = day_start - (uint32_t)in->prev_n_min * 60;

  JdvDayBitmaps local_bmp;
  JdvDayBitmaps *bmp = bmp_out ? bmp_out : &local_bmp;
  memset(bmp, 0, sizeof(*bmp));
  memset(s_sleep, 0, sizeof(s_sleep));
  memset(s_worn, 0, sizeof(s_worn));
  memset(s_long, 0, sizeof(s_long));

  // Sleep bitmap: any sleep session (main or nap). Stored as it is, for SRI
  // (§4.4), which compares minutes session by session.
  for (int i = 0; i < in->n_sessions; i++) {
    const JdvSession *s = &in->sessions[i];
    if (!(s->type & JDV_ACT_SLEEP)) continue;
    mark(s_sleep, day_start, n, s->start, s->end);
  }

  // Sleep periods ending on this date.
  Period per[MAX_PERIODS];
  int left_out = 0;
  int np = sleep_periods(in->sessions, in->n_sessions, per, &left_out);
  int main_i = -1;
  uint32_t nap_s = 0;
  for (int i = 0; i < np; i++) {
    if (per[i].end <= day_start || per[i].end > day_end) continue;
    if (main_i < 0 || per[i].end - per[i].start > per[main_i].end - per[main_i].start) {
      if (main_i >= 0) nap_s += per[main_i].sleep_s;
      main_i = i;
    } else {
      nap_s += per[i].sleep_s;
    }
  }
  if (main_i >= 0) {
    const Period *p = &per[main_i];
    out->flags |= JDV_DF_MAIN_SLEEP;
    // Clock times, so a DST night wakes at the same time as the night before (§4.4).
    out->sleep_start = (int16_t)jdv_clock_min_at(c, p->start);
    out->sleep_end = (int16_t)jdv_clock_min_at(c, p->end);
    out->time_in_bed_min = (uint16_t)((p->end - p->start) / 60);
    out->est_sleep_min = (uint16_t)(p->sleep_s / 60);

    // Nightly RHR: P10 of HR samples from worn minutes inside the period
    // (§4.5), counted by value (512 B on the stack, whatever the night's length).
    uint16_t hr[256];
    memset(hr, 0, sizeof(hr));
    int nhr = 0;
    for (uint32_t t = p->start - p->start % 60; t < p->end; t += 60) {
      const JdvMinute *m = NULL;
      if (t >= day_start && t < day_end) {
        m = &in->mins[(t - day_start) / 60];
      } else if (t < day_start && t >= prev_start && in->prev_mins) {
        m = &in->prev_mins[(t - prev_start) / 60];
      }
      if (m && is_worn(m) && m->hr_bpm > 0) {
        hr[m->hr_bpm]++;
        nhr++;
      }
    }
    out->rhr_samples = (uint8_t)(nhr > 255 ? 255 : nhr);
    if (nhr >= jdv_t.rhr_min_samples) {
      out->rhr_bpm = (uint8_t)percentile_hist(hr, nhr, jdv_t.rhr_pct);
      out->flags |= JDV_DF_RHR_VALID;
    }
  }
  uint32_t nap_min = nap_s / 60;
  out->nap_min = (uint8_t)(nap_min > 255 ? 255 : nap_min);

  // Asleep: every minute of a sleep period (§4.2: sessions merged across gaps
  // of up to 60 min), so a short awake gap in the night is not still time and
  // does not count toward a valid day (§4.6, F-05). The session bitmap is
  // added for sessions past the period cap.
  memcpy(s_asleep, s_sleep, sizeof(s_asleep));
  for (int i = 0; i < np; i++) mark(s_asleep, day_start, n, per[i].start, per[i].end);

  // Minutes: steps, wear, still spells (§4.6), by minute from the day's start.
  uint32_t steps = 0;
  int worn = 0, worn_awake = 0, still = 0, spells = 0, longest = 0;
  int run_start = -1, last_still = -1;
  bool tolerated = false;

  for (int i = 0; i <= n; i++) {
    int state;
    uint8_t st = 0;
    if (i == n) {
      state = JDV_TL_NONE;  // sentinel: close the last run
    } else {
      const JdvMinute *m = &in->mins[i];
      st = m->steps;
      steps += m->steps;
      bool w = is_worn(m);
      if (w) { worn++; set_bit(s_worn, i); }
      state = state_of(in, i);
      if (w && state != JDV_TL_SLEEP) worn_awake++;
      if (state == JDV_TL_STILL) still++;
    }

    if (state == JDV_TL_STILL) {
      if (run_start < 0) run_start = i;
      last_still = i;
      tolerated = false;
    } else if (state == JDV_TL_MOVING && run_start >= 0 && !tolerated &&
               st < jdv_t.spell_break_steps) {
      tolerated = true;  // one fidget minute does not end a spell
    } else if (run_start >= 0) {
      int len = last_still - run_start + 1;
      if (len >= jdv_t.long_spell_min) {
        spells++;
        if (len > longest) longest = len;
        for (int k = run_start; k <= last_still; k++) set_bit(s_long, k);
      }
      run_start = -1;
      tolerated = false;
    }
  }
  by_clock(in, bmp, timeline);

  out->steps = in->steps_total >= 0 ? (uint32_t)in->steps_total : steps;
  out->worn_minutes = (uint16_t)worn;
  out->still_minutes = (uint16_t)still;
  out->long_still_spells = (uint8_t)(spells > 255 ? 255 : spells);
  out->longest_spell_min = (uint16_t)longest;
  if (worn_awake >= jdv_t.valid_worn_min) out->flags |= JDV_DF_VALID;
  return left_out;
}

// ------------------------------------------------------------ adaptive zone (§4.1)

static int round_to(int v, int step) { return ((v + step / 2) / step) * step; }

void jdv_apply_zone(JdvDay *days, int n, int idx, const JdvConfig *cfg) {
  if (idx < 0 || idx >= n) return;
  JdvDay *d = &days[idx];
  d->zone_low = d->zone_high = 0;
  d->flags &= (uint8_t)~JDV_DF_ZONE_OVERRIDE;
  if (cfg->zone_fixed) {
    d->zone_low = cfg->fixed_low;
    d->zone_high = cfg->fixed_high;
    d->flags |= JDV_DF_ZONE_OVERRIDE;
    return;
  }
  int32_t s[16];
  const int room = (int)(sizeof(s) / sizeof(s[0]));  // whatever zone_days is set to (F-26)
  int k = 0;
  for (int i = idx - 1; i >= 0 && k < jdv_t.zone_days && k < room; i--) {
    if ((days[i].flags & (JDV_DF_VALID | JDV_DF_PARTIAL | JDV_DF_TRAVEL)) == JDV_DF_VALID) {
      s[k++] = (int32_t)days[i].steps;
    }
  }
  if (k < jdv_t.zone_min_days) return;
  int goal = (int)percentile_i32(s, k, jdv_t.zone_pct);
  int cap = cfg->age60 ? jdv_t.zone_cap_60 : jdv_t.zone_cap;
  if (goal > cap) goal = cap;
  int lo = round_to(goal - jdv_t.zone_half_width, jdv_t.zone_step);
  int hi = round_to(goal + jdv_t.zone_half_width, jdv_t.zone_step);
  if (lo < jdv_t.zone_step) lo = jdv_t.zone_step;  // 0 would mean "no zone"
  d->zone_low = (uint16_t)lo;
  d->zone_high = (uint16_t)hi;
}

// ------------------------------------------------------------ SRI (§4.4)

bool jdv_sri(const JdvDayBitmaps *const win[8], int *sri, int32_t *valid_pairs) {
  int32_t pairs = 0, agree = 0;
  for (int d = 0; d < 7; d++) {
    const JdvDayBitmaps *a = win[d], *b = win[d + 1];
    if (!a || !b) continue;
    for (int i = 0; i < JDV_MIN_PER_DAY; i++) {
      if (!jdv_bit(a->worn, i) || !jdv_bit(b->worn, i)) continue;
      pairs++;
      if (jdv_bit(a->sleep, i) == jdv_bit(b->sleep, i)) agree++;
    }
  }
  if (valid_pairs) *valid_pairs = pairs;
  if (pairs < jdv_t.sri_min_pairs) return false;
  *sri = -100 + div_round(200 * agree, pairs);
  return true;
}

// ------------------------------------------------------------ weekly summary

static JdvTrend compare(int32_t value, int32_t usual, int32_t tolerance) {
  if (value < usual - tolerance) return JDV_TREND_LESS;
  if (value > usual + tolerance) return JDV_TREND_MORE;
  return JDV_TREND_USUAL;
}

static int max_i(int a, int b) { return a > b ? a : b; }

// A day that counts for the metrics a trip distorts (steps, still time, wake
// times, D-112): there, valid and not a travel day.
static bool counts(const JdvDay *d) {
  return d && (d->flags & (JDV_DF_VALID | JDV_DF_TRAVEL)) == JDV_DF_VALID;
}

void jdv_summarize(const JdvDay *days, int n, uint16_t today, const JdvConfig *cfg,
                   JdvSummary *o) {
  memset(o, 0, sizeof(*o));
  o->today = today;

  // Days with data so far (complete days only).
  for (int i = 0; i < n; i++) {
    if (days[i].day_index < today && days[i].worn_minutes > 0) o->days_so_far++;
  }
  uint16_t first_data = today;
  for (int i = 0; i < n; i++) {
    if (days[i].worn_minutes > 0) { first_data = days[i].day_index; break; }
  }

  // ---- Steps: last 7 complete days, travel days left out (D-112).
  int32_t sum = 0;
  int valid = 0;
  for (int k = 7; k >= 1; k--) {
    uint16_t di = (uint16_t)(today - k);
    const JdvDay *d = jdv_find_day(days, n, di);
    if (d && (d->flags & JDV_DF_TRAVEL)) continue;
    if (di >= first_data) o->in_zone_of++;
    if (!d) continue;
    if (d->flags & JDV_DF_VALID) { sum += (int32_t)d->steps; valid++; }
    if (d->zone_low > 0 && d->steps >= d->zone_low) o->in_zone++;
  }
  o->steps_ok = valid >= jdv_t.week_min_days;
  o->steps_need = max_i(0, jdv_t.week_min_days - valid);
  if (o->steps_ok) o->steps_mean = (uint32_t)div_round(sum, valid);

  const JdvDay *td = jdv_find_day(days, n, today);
  if (td && td->zone_low > 0) {
    o->zone_ok = true;
    o->zone_low = td->zone_low;
    o->zone_high = td->zone_high;
  }

  // Usual = the 28 days before the last 7.
  int32_t usum = 0;
  int uval = 0;
  for (int k = 35; k >= 8; k--) {
    const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
    if (counts(d)) { usum += (int32_t)d->steps; uval++; }
  }
  if (o->steps_ok && uval >= jdv_t.usual_min_days) {
    int32_t usual = div_round(usum, uval);
    o->steps_trend = compare((int32_t)o->steps_mean, usual, usual * jdv_t.steps_trend_pct / 100);
  }

  // ---- Sleep: nights waking today-6 .. today. Duration counts every night;
  // the wake-time spread leaves out nights that wake on a travel day (D-112).
  int32_t ends[7];
  int nights = 0, n_ends = 0;
  int32_t ssum = 0, bsum = 0;
  for (int k = 6; k >= 0; k--) {
    const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
    if (!d || !(d->flags & JDV_DF_MAIN_SLEEP)) continue;
    ssum += d->est_sleep_min;
    bsum += d->time_in_bed_min;
    nights++;
    if (!(d->flags & JDV_DF_TRAVEL)) ends[n_ends++] = d->sleep_end;
  }
  o->sleep_ok = nights >= jdv_t.week_min_days;
  o->sleep_need = max_i(0, jdv_t.week_min_days - nights);
  if (o->sleep_ok) {
    o->sleep_mean_min = div_round(ssum, nights);
    o->bed_mean_min = div_round(bsum, nights);
  }
  if (o->sleep_ok && n_ends >= jdv_t.week_min_days) {
    // Population SD of wake times: sqrt(Σ(n·x − Σx)² / n³), all integer.
    // |x − mean| ≤ 1440, so each square is ≤ (7·1440)² and the sum fits 32 bits.
    int32_t esum = 0;
    for (int i = 0; i < n_ends; i++) esum += ends[i];
    uint32_t ss = 0;
    for (int i = 0; i < n_ends; i++) {
      int32_t dv = ends[i] * n_ends - esum;
      ss += (uint32_t)(dv * dv);
    }
    // Rounded to the step from the exact SD (F-04): one more step while
    // SD >= (k + 1/2) steps, compared squared in whole numbers:
    // 4·ss >= ((2k + 1)·step)²·n³. Halves round up, as round_to does.
    const int step = jdv_t.spread_step_min;
    const uint64_t lhs = 4 * (uint64_t)ss, n3 = (uint64_t)(n_ends * n_ends * n_ends);
    int k = 0;
    for (;;) {
      uint64_t edge = (uint64_t)((2 * k + 1) * step);
      if (lhs < edge * edge * n3) break;
      k++;
    }
    o->spread_ok = true;
    o->wake_spread_min = k * step;
  }

  // SRI: today's 8-day window if valid, else yesterday's.
  for (int k = 0; k <= 1; k++) {
    const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
    if (d && (d->flags & JDV_DF_SRI_VALID)) {
      o->sri = d->sri_7d;
      int x10 = d->sri_7d * 10;
      o->sri_band = x10 >= jdv_t.sri_very_x10 ? JDV_BAND_VERY
                  : x10 >= jdv_t.sri_fairly_x10 ? JDV_BAND_FAIRLY : JDV_BAND_VARIABLE;
      break;
    }
  }

  int32_t usleep = 0;
  int unights = 0;
  for (int k = 34; k >= 7; k--) {
    const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
    if (d && (d->flags & JDV_DF_MAIN_SLEEP)) { usleep += d->est_sleep_min; unights++; }
  }
  if (o->sleep_ok && unights >= jdv_t.usual_min_days) {
    o->sleep_trend = compare(o->sleep_mean_min, div_round(usleep, unights), jdv_t.sleep_trend_min);
  }

  // ---- Resting HR: nights waking today-6 .. today.
  int32_t rv[28];
  int nr = 0;
  for (int k = 6; k >= 0; k--) {
    const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
    if (d && (d->flags & JDV_DF_RHR_VALID)) rv[nr++] = d->rhr_bpm;
  }
  o->rhr_ok = nr >= jdv_t.rhr_min_nights;
  o->rhr_need = max_i(0, jdv_t.rhr_min_nights - nr);
  if (o->rhr_ok) o->rhr_bpm = median_i32(rv, nr);

  int total_rhr = 0;
  for (int i = 0; i < n; i++) {
    if (days[i].day_index <= today && (days[i].flags & JDV_DF_RHR_VALID)) total_rhr++;
  }
  int32_t uv[28];
  int nu = 0;
  for (int k = 34; k >= 7; k--) {
    const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
    if (d && (d->flags & JDV_DF_RHR_VALID)) uv[nu++] = d->rhr_bpm;
  }
  if (nu >= jdv_t.usual_min_days) {
    int32_t tmp[28];
    memcpy(tmp, uv, sizeof(int32_t) * (size_t)nu);
    o->range_ok = true;
    o->range_lo = (int)percentile_i32(tmp, nu, jdv_t.range_lo_pct);
    o->range_hi = (int)percentile_i32(tmp, nu, jdv_t.range_hi_pct);
    if (o->rhr_ok) {
      o->rhr_trend = o->rhr_bpm < o->range_lo ? JDV_TREND_LESS
                   : o->rhr_bpm > o->range_hi ? JDV_TREND_MORE : JDV_TREND_USUAL;
    }
    if (cfg && cfg->rhr_note) {
      int base = median_i32(uv, nu);
      bool elevated = true;
      for (int k = 0; k < jdv_t.rhr_elev_nights; k++) {
        const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
        if (!d || !(d->flags & JDV_DF_RHR_VALID) || d->rhr_bpm < base + jdv_t.rhr_elev_bpm) {
          elevated = false;
          break;
        }
      }
      o->rhr_elevated = elevated;
    }
  } else {
    o->range_need = max_i(1, max_i(jdv_t.usual_min_days - nu,
                                   jdv_t.usual_min_days + 7 - total_rhr));
  }

  // ---- Still time: last 7 complete valid days, travel days left out (D-112).
  int32_t spells = 0;
  int sdays = 0;
  for (int k = 7; k >= 1; k--) {
    const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
    if (counts(d)) { spells += d->long_still_spells; sdays++; }
  }
  o->still_ok = sdays >= jdv_t.week_min_days;
  o->still_need = max_i(0, jdv_t.week_min_days - sdays);
  if (o->still_ok) o->spells_x10 = div_round(spells * 10, sdays);

  int32_t uspells = 0;
  int udays = 0;
  for (int k = 35; k >= 8; k--) {
    const JdvDay *d = jdv_find_day(days, n, (uint16_t)(today - k));
    if (counts(d)) { uspells += d->long_still_spells; udays++; }
  }
  if (o->still_ok && udays >= jdv_t.usual_min_days) {
    int32_t usual_x10 = div_round(uspells * 10, udays);
    int32_t tol = max_i((int)(usual_x10 * jdv_t.still_trend_pct / 100), jdv_t.still_trend_x10);
    o->still_trend = compare(o->spells_x10, usual_x10, tol);
  }
}

// ------------------------------------------------------------ 12-week series

static uint16_t week_monday(uint16_t day) { return (uint16_t)(day - jdv_weekday(day)); }

void jdv_weekly_steps(const JdvDay *days, int n, uint16_t today, int32_t out[12]) {
  uint16_t mon = week_monday(today);
  for (int w = 0; w < 12; w++) {
    uint16_t start = (uint16_t)(mon - 7 * (11 - w));
    int32_t sum = 0;
    int cnt = 0;
    for (int k = 0; k < 7; k++) {
      uint16_t di = (uint16_t)(start + k);
      if (di >= today) break;
      const JdvDay *d = jdv_find_day(days, n, di);
      if (counts(d)) { sum += (int32_t)d->steps; cnt++; }
    }
    out[w] = cnt ? div_round(sum, cnt) : -1;
  }
}

void jdv_weekly_sleep(const JdvDay *days, int n, uint16_t today, int32_t out[12]) {
  uint16_t mon = week_monday(today);
  for (int w = 0; w < 12; w++) {
    uint16_t start = (uint16_t)(mon - 7 * (11 - w));
    int32_t sum = 0;
    int cnt = 0;
    for (int k = 0; k < 7; k++) {
      uint16_t di = (uint16_t)(start + k);
      if (di > today) break;
      const JdvDay *d = jdv_find_day(days, n, di);
      if (d && (d->flags & JDV_DF_MAIN_SLEEP)) { sum += d->est_sleep_min; cnt++; }
    }
    out[w] = cnt ? div_round(sum, cnt) : -1;
  }
}
