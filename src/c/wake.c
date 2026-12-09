// wake.c: the daily wakeup (D-36, D-37).
#include "wake.h"

#include "model.h"

#define COOKIE_DAILY 1
#define COOKIE_TEST 2

static WakeupId s_id = -1;

// The OS refuses a wakeup within a minute of another app's (E_RANGE): try
// the following minutes.
static WakeupId schedule(time_t t, int32_t cookie) {
  WakeupId id = E_RANGE;
  for (int i = 0; i <= 10 && id == E_RANGE; i++) id = wakeup_schedule(t + i * 60, cookie, false);
  return id;
}

void wake_schedule(void) {
  wakeup_cancel_all();
  s_id = -1;
  if (!g_settings.wake_on) {
    APP_LOG(APP_LOG_LEVEL_INFO, "wake: off");
    return;
  }
  // Prototype: assumes 24-hour days (an hour off on the night of a DST change).
  time_t now = time(NULL);
  time_t t = time_start_of_today() + g_settings.wake_min * 60;
  if (t < now + 60) t += 24 * 60 * 60;
  s_id = schedule(t, COOKIE_DAILY);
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
  s_id = schedule(time(NULL) + 90, COOKIE_TEST);
  time_t at = 0;
  if (s_id >= 0) wakeup_query(s_id, &at);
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
