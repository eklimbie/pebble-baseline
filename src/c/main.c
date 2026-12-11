// main.c: launch handling (DESIGN.md §3).
//
// A user launch shows home; a wakeup launch (D-36, D-37) shows the saving
// screen, builds (which copies the day's minutes into the store), syncs if
// the phone's JS says HELLO within 15 s, and exits within 60 s. Both build,
// sync in the background once built, and schedule the next daily wakeup.
//
// In a launch (§3): the start and the end. init() sets everything up and starts
// the build (steps 1–2); sync (3) and the screens (4) then run from callbacks;
// deinit() sets the App Glance (5) as the app closes. The next wakeup (5) is
// scheduled at the start, so a run cut short still leaves one (D-70).
// Spec: §3, §7.10 (glance), §7.11 (wakeup); D-34, D-36, D-37, D-70, D-89, D-91,
// D-98.
// Owns: the wakeup run's two timers. The other modules free their own memory
// in the *_deinit and *_destroy calls deinit() makes.
#include <pebble.h>

#include "model.h"
#include "prof.h"
#include "sync.h"
#include "text.h"
#include "ui/ui.h"
#include "wake.h"

#define HELLO_WAIT_MS 15000
#define WAKE_EXIT_MS 60000

static bool s_wakeup;            // launched by the daily wakeup
static bool s_hello_wait_over;   // 15 s passed without HELLO
static bool s_exiting;
static time_t s_started;         // when the wakeup run started
static int32_t s_cookie;         // the wakeup's cookie (daily or test)
static AppTimer *s_hello_timer, *s_limit_timer;

// App Glance (§7.10, D-34): set from C because appGlanceReload() from JS is
// not supported in the mobile app. jdv_glance_text decides, in D-34's order:
// Pause, then Trends only, then the numbers once learning is done. With
// Pebble Health off the summary is empty, so that is "Learning your
// baseline", after Pause and Trends only like every other state (F-07).
static void glance_reload(AppGlanceReloadSession *session, size_t limit, void *context) {
  if (limit < 1 || !g_model) return;
  static char buf[48];
  const char *text = jdv_glance_text(&g_model->sum, g_settings.trends_only, g_settings.paused,
                                     ui_size() == 2, buf, sizeof(buf));
  AppGlanceSlice slice = {
    .layout = { .icon = APP_GLANCE_SLICE_DEFAULT_ICON, .subtitle_template_string = text },
    .expiration_time = APP_GLANCE_SLICE_NO_EXPIRATION,
  };
  AppGlanceResult r = app_glance_add_slice(session, slice);
  if (r != APP_GLANCE_RESULT_SUCCESS) APP_LOG(APP_LOG_LEVEL_WARNING, "glance: %d", (int)r);
}

// ------------------------------------------------------------ wakeup launch

// Pebble: a wakeup launch opens the app over the watch face (at 23:55 by
// default), unasked. So it saves, syncs and leaves (D-37: keep the
// interruption short).
// Closing every window ends app_event_loop(), and with it the app.
static void do_exit(void *ctx) { window_stack_pop_all(false); }

// Ends the wakeup run and keeps how it ended, for the menu's Last wakeup row (D-89).
static void exit_soon(JdvWakeOutcome outcome) {
  if (s_exiting) return;
  s_exiting = true;
  wake_record(outcome, s_started, s_cookie);
  saving_finish();
  app_timer_register(600, do_exit, NULL);
}

static void wake_check_exit(void) {
  if (!s_wakeup || !g_model->ready) return;
  SyncPhase p = sync_phase();
  if (p == SYNC_DONE) exit_soon(JDV_WAKE_SYNCED);
  else if (p == SYNC_FAILED) exit_soon(JDV_WAKE_SYNC_FAILED);
  else if (p == SYNC_DEMO) exit_soon(JDV_WAKE_DEMO);
  else if (p == SYNC_IDLE && !sync_phone_ready() && s_hello_wait_over) exit_soon(JDV_WAKE_NO_PHONE);
}

static void hello_wait_over(void *ctx) {
  s_hello_timer = NULL;
  s_hello_wait_over = true;
  wake_check_exit();
}

static void time_limit(void *ctx) {
  s_limit_timer = NULL;
  exit_soon(JDV_WAKE_TIME_LIMIT);
}

// ------------------------------------------------------------ events
//
// C: these are callbacks. A function's name without () is a value (a
// function pointer) that other code can keep and call later:
// model_build(on_progress, on_built) calls on_progress after each step and
// on_built at the end. Pebble: apart from init() and deinit(), everything in
// the app runs in such callbacks, which app_event_loop() calls as events come
// in (timers, buttons, messages).

static void on_sync_changed(void) {
  saving_redraw();
  menu_redraw();
  wake_check_exit();
}

// The phone's settings page sent new settings (already saved).
static void on_phone_settings(const JdvSettings *old) {
  if (old->wake_on != g_settings.wake_on || old->wake_min != g_settings.wake_min) wake_schedule();
  if (g_model->ready) model_resummarize();  // otherwise the build's end does it
  home_redraw();
  detail_refresh();
  menu_redraw();
}

// During the build, and once more when the timelines are derived after it.
static void on_progress(void) {
  if (s_wakeup) {
    saving_redraw();
    return;
  }
  home_redraw();
  detail_refresh();  // once the data is ready
}

static void on_built(void) {
  on_progress();
  wake_check_exit();
}

static void init(void) {
  prof_start();
  s_wakeup = launch_reason() == APP_LAUNCH_WAKEUP;
  uint32_t t_ui = prof_ms();
  ui_init();  // the Text Size, read once (D-91)
  app_touch_navigation_enable(true);  // taps and swipes on menus and pages (D-98)
  uint32_t t_set = prof_ms();
  settings_load();
  if (!model_init()) {
    // Cannot happen today (≈ 57 KB are free here), but if it does: keep the
    // daily wakeup and push no window, so the app exits at once (F-13).
    APP_LOG(APP_LOG_LEVEL_ERROR, "out of memory for the model");
    wake_schedule();
    return;
  }
  uint32_t t_sync = prof_ms();
  sync_init(on_sync_changed, on_phone_settings);
  uint32_t t_win = prof_ms();
  if (s_wakeup) {
    WakeupId id = 0;
    s_started = time(NULL);
    wakeup_get_launch_event(&id, &s_cookie);
    APP_LOG(APP_LOG_LEVEL_INFO, "wakeup run: cookie %d", (int)s_cookie);
    saving_push();
    s_hello_timer = app_timer_register(HELLO_WAIT_MS, hello_wait_over, NULL);
    s_limit_timer = app_timer_register(WAKE_EXIT_MS, time_limit, NULL);
  } else {
    home_push();
  }
  uint32_t t_wake = prof_ms();
  wake_init();
  wake_schedule();  // always exactly one: the next daily wakeup (D-37)
  uint32_t t_build = prof_ms();
  model_build(on_progress, on_built);
  APP_LOG(APP_LOG_LEVEL_INFO, "prof init: %lu ms: ui %lu set %lu sync %lu win %lu wake %lu build %lu",
          (unsigned long)prof_ms(), (unsigned long)(t_set - t_ui), (unsigned long)(t_sync - t_set),
          (unsigned long)(t_win - t_sync), (unsigned long)(t_wake - t_win),
          (unsigned long)(t_build - t_wake), (unsigned long)(prof_ms() - t_build));
  prof_log(PROF_S_INIT, "init");
  prof_section(PROF_S_OTHER);  // sync and the UI; the build sets its own
}

static void deinit(void) {
  if (!g_model) return;  // init stopped early (F-13): nothing else was set up
  if (s_wakeup && !s_exiting) wake_record(JDV_WAKE_CLOSED, s_started, s_cookie);  // Back
  if (s_hello_timer) app_timer_cancel(s_hello_timer);
  if (s_limit_timer) app_timer_cancel(s_limit_timer);
  // app_glance_reload() clears the launcher's line before it adds one (pebble.h).
  // Before the build has finished there is nothing better to say, so the
  // last line stays (F-07).
  if (g_model->ready) app_glance_reload(glance_reload, NULL);
  sync_deinit();
  home_destroy();
  model_deinit();
}

// Pebble: init() sets up and returns; app_event_loop() then waits for events
// and calls their callbacks until the last window closes; deinit() frees what
// init() set up.
int main(void) {
  init();
  app_event_loop();
  deinit();
}
