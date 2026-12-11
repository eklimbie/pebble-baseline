// wake.c: the daily wakeup (D-36, D-37).
// Overview, place in a launch and spec: wake.h.
#include "wake.h"

#include "model.h"
#include "store.h"

#include <stddef.h>

#define COOKIE_DAILY 1
#define COOKIE_TEST 2
#define LAST_KEY ((uint32_t)JDV_KIND_WAKE << 24)  // §5

typedef struct {
  uint32_t at;      // when the run started (UTC seconds)
  uint16_t secs;    // how long it ran
  uint8_t outcome;  // JdvWakeOutcome
  uint8_t test;     // 1: the test wakeup
} LastRun;
// Stored as the struct's bytes (§5): these pin the layout (F-24).
_Static_assert(offsetof(LastRun, secs) == 4 && offsetof(LastRun, outcome) == 6 &&
               offsetof(LastRun, test) == 7 && sizeof(LastRun) == 8, "last run: 8 bytes as in §5");

static WakeupId s_id = -1;

// The OS refuses a wakeup within a minute of another app's (E_RANGE): try up
// to 10 minutes before t (step -60; the daily run must stay before midnight,
// when PebbleOS drops the day's sessions, D-107) or after it (step 60), but
// none less than a minute from now.
static WakeupId schedule(time_t t, int step, int32_t cookie) {
  WakeupId id = E_RANGE;
  time_t earliest = time(NULL) + 60;
  for (int i = 0; i <= 10 && id == E_RANGE && t + i * step >= earliest; i++) {
    id = wakeup_schedule(t + i * step, cookie, false);
  }
  return id;
}

void wake_schedule(void) {
  wakeup_cancel_all();
  s_id = -1;
  if (!g_settings.wake_on) {
    APP_LOG(APP_LOG_LEVEL_INFO, "wake: off");
    return;
  }
  time_t now = time(NULL);
  // The wakeup time on the watch's clock today, else tomorrow: in the time
  // zone the watch has now, whatever the day's length (D-111).
  struct tm *lt = localtime(&now);
  uint16_t day = jdv_day_index(lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday);
  uint32_t wall = (uint32_t)g_settings.wake_min * 60;
  time_t t = (time_t)tz_local_to_utc(jdv_local_midnight(day) + wall, jdv_os_offset);
  if (t < now + 60) t = (time_t)tz_local_to_utc(jdv_local_midnight((uint16_t)(day + 1)) + wall, jdv_os_offset);
  s_id = schedule(t, -60, COOKIE_DAILY);
  if (s_id < 0) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "wake: could not schedule (%d)", (int)s_id);
    return;
  }
  time_t at = 0;
  wakeup_query(s_id, &at);
  APP_LOG(APP_LOG_LEVEL_INFO, "wake: next at %02d:%02d, in %d min", g_settings.wake_min / 60,
          g_settings.wake_min % 60, (int)((at - now) / 60));
}

time_t wake_schedule_test(void) {
  wakeup_cancel_all();
  s_id = schedule(time(NULL) + 90, 60, COOKIE_TEST);
  if (s_id < 0) {
    // Nothing is scheduled now: put the daily wakeup back (F-16).
    APP_LOG(APP_LOG_LEVEL_WARNING, "wake: test wakeup not scheduled (%d)", (int)s_id);
    wake_schedule();
    return 0;
  }
  time_t at = 0;
  wakeup_query(s_id, &at);
  APP_LOG(APP_LOG_LEVEL_INFO, "wake: test wakeup in %d s (id %d)", (int)(at - time(NULL)), (int)s_id);
  return at;
}

time_t wake_next(void) {
  time_t at = 0;
  if (s_id >= 0 && !wakeup_query(s_id, &at)) at = 0;
  return at;
}

static void on_wakeup(WakeupId id, int32_t cookie) {
  APP_LOG(APP_LOG_LEVEL_INFO, "wake: wakeup %d while open", (int)cookie);
  wake_schedule();
}

void wake_init(void) { wakeup_service_subscribe(on_wakeup); }

void wake_record(JdvWakeOutcome outcome, time_t started, int32_t cookie) {
  time_t now = time(NULL);
  LastRun r = { .at = (uint32_t)started, .secs = (uint16_t)(now > started ? now - started : 0),
                .outcome = (uint8_t)outcome, .test = cookie == COOKIE_TEST };
  int w = persist_write_data(LAST_KEY, &r, sizeof(r));
  APP_LOG(APP_LOG_LEVEL_INFO, "wakeup run: %s after %d s%s%s", jdv_wake_text(outcome), (int)r.secs,
          r.test ? " (test)" : "", w == (int)sizeof(r) ? "" : "; not kept");
}

bool wake_last(time_t *at, uint8_t *outcome) {
  LastRun r;
  if (persist_read_data(LAST_KEY, &r, sizeof(r)) != (int)sizeof(r)) return false;
  *at = (time_t)r.at;
  *outcome = r.outcome;
  return true;
}
