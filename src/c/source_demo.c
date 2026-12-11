// source_demo.c: generated minute records and sleep sessions for the emulator
// and for reviewing the UI (prototype only). Deterministic per day index, so
// every launch shows the same history.
//
// The day's plan is by clock minute: on a 23- or 25-hour day (tz.h) a clock
// minute the day has twice gets the same activity both times.
//
// In a launch (§3): step 1, ingest, when the menu's data source is a demo:
// model.c calls demo_begin, demo_day for each day it reads, and demo_end.
// Spec: D-56 (the prototype section); JdvSourceImpl in model.h is the contract.
// Owns: the sessions of every generated night (s_all, demo_begin … demo_end).
#include "model.h"

enum { M_LIGHT = 0, M_SLEEP, M_GAP, M_DESK, M_WALK, M_SHORT, M_OFF };

static JdvSession *s_all;
static int s_n_all;
static uint16_t s_today;
static const JdvTzLog *s_tz;
static uint8_t s_mode[JDV_MIN_PER_DAY];  // by clock minute
static uint32_t s_rng;

static uint32_t rnd(void) {
  uint32_t x = s_rng;
  x ^= x << 13;
  x ^= x >> 17;
  x ^= x << 5;
  return s_rng = x;
}

static int rnd_range(int lo, int hi) { return lo + (int)(rnd() % (uint32_t)(hi - lo + 1)); }

static void seed(uint16_t day, uint32_t salt) {
  s_rng = (day + 1u) * 2654435761u ^ (salt * 40503u + 0x9E3779B9u);
  if (!s_rng) s_rng = 1;
  for (int i = 0; i < 4; i++) rnd();
}

static time_t start_of(uint16_t day) { return (time_t)tz_day_start(s_tz, day); }

static bool weekend(uint16_t day) { return jdv_weekday(day) >= 5; }

static void add(uint8_t type, time_t a, time_t b) {
  if (!s_all) return;  // out of memory: no sessions (F-13)
  time_t now = time(NULL);
  if (a >= now) return;
  if (b > now) b = now;
  s_all[s_n_all++] = (JdvSession){ .type = type, .start = (uint32_t)a, .end = (uint32_t)b };
}

// Sleep sessions for the night waking on day w (and an occasional nap).
static void make_night(uint16_t w) {
  seed(w, 1);
  bool wk = weekend(w);
  int bed = -45 + rnd_range(-45, 45) + (wk ? 55 : 0) + ((w % 11 == 0) ? 80 : 0);
  int wake = 400 + rnd_range(-35, 35) + (wk ? 70 : 0);
  time_t t0 = start_of(w);
  if (rnd() % 2) {
    int split = rnd_range(bed + 90, wake - 120);
    int gap = rnd_range(8, 35);
    add(JDV_ACT_SLEEP, t0 + bed * 60, t0 + split * 60);
    add(JDV_ACT_SLEEP, t0 + (split + gap) * 60, t0 + wake * 60);
  } else {
    add(JDV_ACT_SLEEP, t0 + bed * 60, t0 + wake * 60);
  }
  if (rnd() % 100 < (wk ? 20 : 5)) {
    int nap = rnd_range(13 * 60 + 30, 15 * 60);
    add(JDV_ACT_SLEEP, t0 + nap * 60, t0 + (nap + rnd_range(20, 45)) * 60);
  }
}

static void demo_begin(uint16_t first_day, uint16_t today, const JdvTzLog *tz) {
  s_today = today;
  s_tz = tz;
  int nights = today - first_day + 2;
  s_all = malloc(sizeof(JdvSession) * (size_t)nights * 3);
  if (!s_all) APP_LOG(APP_LOG_LEVEL_WARNING, "demo: out of memory, no sessions");
  s_n_all = 0;
  for (int i = 0; i < nights; i++) make_night((uint16_t)(first_day + i));
}

static void demo_end(void) {
  free(s_all);
  s_all = NULL;
}

static void fill(int from, int to, uint8_t mode) {
  if (from < 0) from = 0;
  if (to > JDV_MIN_PER_DAY) to = JDV_MIN_PER_DAY;
  for (int i = from; i < to; i++) {
    if (s_mode[i] != M_SLEEP && s_mode[i] != M_GAP) s_mode[i] = mode;
  }
}

// A sitting block with short walks (break spells) and fidgets (do not).
static void sitting(int from, int to, int brk_lo, int brk_hi) {
  fill(from, to, M_DESK);
  int t = from + rnd_range(brk_lo / 2, brk_hi);
  while (t < to - 5) {
    fill(t, t + rnd_range(2, 4), M_SHORT);
    t += rnd_range(brk_lo, brk_hi);
  }
}

// Generates the whole day whatever `from` is: the same minutes as last time.
static int32_t demo_day(uint16_t di, const JdvDayClock *clock, time_t from, int16_t now_idx,
                        bool os_total, JdvMinute *mins, JdvSession *ses, int *n_ses, int max_ses,
                        time_t *newest) {
  (void)from; (void)os_total;
  time_t day_start = (time_t)clock->start;
  const int n = clock->n_min;
  // Sessions overlapping the previous and this day.
  *n_ses = 0;
  uint32_t prev_start = (uint32_t)start_of((uint16_t)(di - 1)), next_start = (uint32_t)start_of((uint16_t)(di + 1));
  for (int i = 0; i < s_n_all && *n_ses < max_ses; i++) {
    if (jdv_session_for_day(&s_all[i], prev_start, next_start)) ses[(*n_ses)++] = s_all[i];
  }

  // Modes: sleep from the sessions, awake gaps inside merged nights.
  memset(s_mode, M_LIGHT, sizeof(s_mode));
  int first_sleep = -1, last_sleep = -1;
  for (int i = 0; i < *n_ses; i++) {
    int a = (int)jdv_clock_min_at(clock, ses[i].start);
    int b = (int)jdv_clock_min_at(clock, ses[i].end);
    if (b <= 0 || a >= JDV_MIN_PER_DAY) continue;
    if (a < 0) a = 0;
    if (b > JDV_MIN_PER_DAY) b = JDV_MIN_PER_DAY;
    for (int k = a; k < b; k++) s_mode[k] = M_SLEEP;
    if (a < 600 && (first_sleep < 0 || a < first_sleep)) first_sleep = a;
    if (b < 720 && b > last_sleep) last_sleep = b;
  }
  for (int k = first_sleep; k >= 0 && k < last_sleep; k++) {
    if (s_mode[k] == M_LIGHT) s_mode[k] = M_GAP;
  }

  int back = s_today - di;
  seed(di, 2);
  bool wk = weekend(di);
  int target = 7400 - back * 14 + (jdv_weekday(di) == 5 ? 1600 : 0) +
               (jdv_weekday(di) == 6 ? -900 : 0) + rnd_range(-2000, 2000);
  if (target < 2500) target = 2500;
  int walk = (target - 1500) / 110;
  if (walk < 4) walk = 4;

  // Days that end up being worn less than 10 h now and then.
  bool short_wear = (di % 23 == 5);
  // Desk breaks: a long spell needs a gap of 63+ min. Slightly more breaks in
  // the last 7 days, so still time reads "fewer than usual" as in the mockup.
  int brk_lo = back <= 7 ? 18 : 22, brk_hi = back <= 7 ? 62 : 74;

  if (wk) {
    fill(10 * 60 + 30, 10 * 60 + 30 + walk * 45 / 100, M_WALK);
    fill(15 * 60 + 30, 15 * 60 + 30 + walk * 30 / 100, M_WALK);
    fill(17 * 60 + 40, 17 * 60 + 40 + walk * 25 / 100, M_WALK);
    sitting(13 * 60, 15 * 60, brk_lo, brk_hi);
    sitting(20 * 60 + 30, 22 * 60 + 20, brk_lo, brk_hi + 20);
  } else {
    fill(8 * 60 + 10, 8 * 60 + 10 + walk * 35 / 100, M_WALK);
    sitting(9 * 60, 12 * 60 + 30, brk_lo, brk_hi);
    fill(12 * 60 + 35, 12 * 60 + 35 + walk * 30 / 100, M_WALK);
    sitting(13 * 60 + 15, 17 * 60 + 15, brk_lo, brk_hi);
    fill(17 * 60 + 25, 17 * 60 + 25 + walk * 35 / 100, M_WALK);
    sitting(20 * 60, 22 * 60 + 20, brk_lo, brk_hi + 20);
  }
  fill(7 * 60 + 15, 7 * 60 + 27, M_OFF);              // shower
  if (di % 9 == 3) fill(18 * 60 + 40, 20 * 60, M_OFF); // charging
  if (short_wear) fill(11 * 60, 19 * 60, M_OFF);

  // Minute records.
  seed(di, 3);
  int rhr = 53 + rnd_range(-3, 3) + ((back >= 40 && back < 46) ? 4 : 0);
  int upto = now_idx < n ? now_idx : n;
  *newest = upto > 0 ? day_start + upto * 60 : 0;
  for (int i = 0; i < n; i++) {
    uint8_t orientation = (uint8_t)rnd_range(0, 255);
    if (i >= upto) continue;  // no record yet: leave the stored minute alone
    int c = jdv_clock_min(clock, i);  // the plan's minute
    if (c < 0) c = 0;
    if (c >= JDV_MIN_PER_DAY) c = JDV_MIN_PER_DAY - 1;
    JdvMinute *m = &mins[i];
    *m = (JdvMinute){ .orientation = orientation };
    bool hr10 = (i % 10) == 0;
    int light = (c >= 8 * 60 && c < 18 * 60) ? 3 : 1;
    switch (s_mode[c]) {
      case M_SLEEP:
        m->vmc = (uint16_t)rnd_range(0, 25);
        if (rnd() % 3 == 0) m->hr_bpm = (uint8_t)(rhr + rnd_range(0, 12));
        light = 0;
        break;
      case M_GAP:
        m->vmc = (uint16_t)rnd_range(80, 220);
        if (hr10) m->hr_bpm = (uint8_t)rnd_range(rhr + 8, rhr + 16);
        light = 0;
        break;
      case M_DESK:
        if (rnd() % 30 == 0) { m->steps = (uint8_t)rnd_range(1, 6); m->vmc = (uint16_t)rnd_range(200, 500); }
        else m->vmc = (uint16_t)rnd_range(0, 35);
        if (hr10) m->hr_bpm = (uint8_t)rnd_range(62, 76);
        break;
      case M_WALK:
        m->steps = (uint8_t)rnd_range(98, 124);
        m->vmc = (uint16_t)rnd_range(2500, 4200);
        if (hr10) m->hr_bpm = (uint8_t)rnd_range(92, 115);
        light = 4;
        break;
      case M_SHORT:
        m->steps = (uint8_t)rnd_range(15, 40);
        m->vmc = (uint16_t)rnd_range(900, 1600);
        if (hr10) m->hr_bpm = (uint8_t)rnd_range(78, 92);
        break;
      case M_OFF:
        m->flags = JDV_MF_INVALID;
        break;
      default:  // light activity around the house
        if (rnd() % 100 < 70) m->steps = (uint8_t)(rnd() % 10 == 0 ? rnd_range(10, 30) : rnd_range(1, 8));
        m->vmc = (uint16_t)rnd_range(150, 700);
        if (hr10) m->hr_bpm = (uint8_t)rnd_range(68, 90);
        break;
    }
    if (!(m->flags & JDV_MF_INVALID)) m->flags |= (uint8_t)(light << JDV_MF_LIGHT_SHIFT);
  }
  return -1;
}

const JdvSourceImpl jdv_source_demo = {
  .begin = demo_begin,
  .day = demo_day,
  .end = demo_end,
  .days_per_tick = 4,
};
