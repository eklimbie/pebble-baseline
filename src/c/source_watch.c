// source_watch.c: one local day from this watch's HealthService (§3 ingest).
//
// Every record is placed by the time_start the call returns, never by the
// requested start: for a range without data the call can return records from
// another time (S4, D-58). Records outside the day are dropped; the day
// that holds them reads them itself.
//
// Sessions: PebbleOS keeps only today's (S18). At local midnight it
// deletes the sleep sessions that ended before 21:00 the evening before and
// the other sessions that ended before midnight, so for yesterday this
// returns last night's sleep at most. model.c merges in what the store kept
// (D-106).
//
// A day runs from its start to the next day's start (tz.h): 23 or 25 hours
// on a DST day, other lengths on a trip. The OS's day total is used only when
// the OS's day is the same day (D-114).
//
// In a launch (§3): step 1, ingest: model.c calls watch_day for each day from
// the plan's src_from to today.
// Spec: §3 step 1; S4 (what a read costs), S18 (which sessions the OS
// keeps); D-06, D-58, D-62, D-100, D-106, D-111, D-114.
// Owns: one chunk of minute records (s_buf, watch_begin … watch_end).
#include "model.h"
#include "prof.h"

#define CHUNK 240  // HealthMinuteData records per call (12 B each)

static HealthMinuteData *s_buf;
static JdvSession *s_ses;
static int s_n, s_max;
static bool s_warned;

static void watch_begin(uint16_t first_day, uint16_t today, const JdvTzLog *tz) {
  (void)first_day; (void)today; (void)tz;
  s_warned = false;
  s_buf = malloc(sizeof(HealthMinuteData) * CHUNK);
  // Safe without it (no minutes read, so the cursor stays, D-58), but say so (F-38).
  if (!s_buf) APP_LOG(APP_LOG_LEVEL_WARNING, "minute history: out of memory, no minutes read");
}

static void watch_end(void) {
  free(s_buf);
  s_buf = NULL;
}

static bool activity_cb(HealthActivity activity, time_t start, time_t end, void *ctx) {
  (void)ctx;
  if (s_n >= s_max) return false;
  s_ses[s_n++] = (JdvSession){ .type = (uint8_t)activity, .start = (uint32_t)start,
                               .end = (uint32_t)end };
  return true;
}

static int32_t watch_day(uint16_t di, const JdvDayClock *clock, time_t from, int16_t now_idx,
                         bool os_total, JdvMinute *mins, JdvSession *ses, int *n_ses, int max_ses,
                         time_t *newest) {
  const int n_min = clock->n_min;
  time_t day_start = (time_t)clock->start;
  time_t day_end = day_start + n_min * 60;  // the minutes kept (JDV_MAX_DAY_MIN at most)
  time_t stop = now_idx < n_min ? day_start + (now_idx + 1) * 60 : day_end;
  // A whole day costs ≈ 280 ms (S4): read only what the store lacks.
  time_t t = from > day_start ? from : day_start;
  int last = -1;  // newest minute placed
  // A call may return fewer records than asked: loop until the day is covered.
  int calls = 0;
  while (t < stop && s_buf && calls < JDV_MAX_DAY_MIN) {
    time_t a = t, b = stop;
    calls++;
    uint32_t t0 = prof_ms();
    uint32_t n = health_service_get_minute_history(s_buf, CHUNK, &a, &b);
    prof_add(PROF_HS_MIN, t0, (int)n);
    static int s_logged;  // the first few calls of a launch
    if (s_logged < 4) {
      s_logged++;
      struct tm *lt = localtime(&a);
      APP_LOG(APP_LOG_LEVEL_INFO, "prof minute history: %lu rec from %02d:%02d in %lu ms @%lu",
              (unsigned long)n, lt->tm_hour, lt->tm_min, (unsigned long)(prof_ms() - t0),
              (unsigned long)t0);
    }
    // Empty ranges usually return records from later on (or from another
    // day, dropped below); 0 records: look again two hours later.
    if (n == 0) { t += 2 * 3600; continue; }
    // Placement assumes one record per minute from a; say so if not.
    if ((uint32_t)((b - a) / 60) != n && !s_warned) {
      s_warned = true;
      APP_LOG(APP_LOG_LEVEL_WARNING, "minute history: %lu records for %ld minutes",
              (unsigned long)n, (long)((b - a) / 60));
    }
    for (uint32_t k = 0; k < n; k++) {
      int idx = (int)((a - day_start) / 60) + (int)k;
      if (idx < 0 || idx >= n_min) continue;
      const HealthMinuteData *h = &s_buf[k];
      mins[idx] = (JdvMinute){
        .steps = h->steps,
        .vmc = h->vmc,
        .hr_bpm = h->heart_rate_bpm,
        .orientation = h->orientation,
        .flags = (uint8_t)((h->is_invalid ? JDV_MF_INVALID : 0) |
                           (((uint8_t)h->light & 0x7) << JDV_MF_LIGHT_SHIFT)),
      };
      if (idx > last) last = idx;
    }
    if (b <= t) break;  // no progress (or records from before t)
    t = b;
  }
  *newest = last >= 0 ? day_start + (last + 1) * 60 : 0;

  s_ses = ses;
  s_n = 0;
  s_max = max_ses;
  // Every type (D-06): the store keeps walks and runs; derive uses sleep only.
  time_t prev_start = (time_t)tz_day_start(&g_tz, (uint16_t)(di - 1));
  time_t next_start = (time_t)tz_day_start(&g_tz, (uint16_t)(di + 1));
  uint32_t t0 = prof_ms();
  health_service_activities_iterate(HealthActivityMaskAll, prev_start, next_start,
                                    HealthIterationDirectionFuture, activity_cb, NULL);
  prof_add(PROF_HS_SES, t0, s_n);
  *n_ses = s_n;

  if (!os_total) return -1;  // the OS's days are not this one: derive sums the minutes
  t0 = prof_ms();
  int32_t total = (int32_t)health_service_sum(HealthMetricStepCount, day_start, stop < day_end ? stop : day_end);
  prof_add(PROF_HS_SUM, t0, 1);
  return total;
}

const JdvSourceImpl jdv_source_watch = {
  .begin = watch_begin,
  .day = watch_day,
  .end = watch_end,
  .days_per_tick = 1,
};
