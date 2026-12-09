// main.c: launch handling (DESIGN.md §3).
//
// A user launch shows home; a wakeup launch (D-36, D-37) shows the saving
// screen, builds (which copies the day's minutes into the store), syncs if
// the phone's JS says HELLO within 15 s, and exits within 60 s. Both build,
// sync in the background once built, and schedule the next daily wakeup.
#include <pebble.h>

#include "model.h"
#include "sync.h"
#include "text.h"
#include "ui/ui.h"
#include "wake.h"

#define HELLO_WAIT_MS 15000
#define WAKE_EXIT_MS 60000

static bool s_wakeup;            // launched by the daily wakeup
static bool s_hello_wait_over;   // 15 s passed without HELLO
static bool s_exiting;
static AppTimer *s_hello_timer, *s_limit_timer;

// App Glance (§7.10, D-34): set from C because appGlanceReload() from JS is
// not supported in the mobile app.
static void glance_reload(AppGlanceReloadSession *session, size_t limit, void *context) {
  if (limit < 1 || !g_model || !g_model->ready) return;
  static char buf[48];
  bool learning = !g_model->health_ok;
  const char *text = learning ? "Learning your usual"
                              : jdv_glance_text(&g_model->sum, g_settings.trends_only,
                                                g_settings.paused, buf, sizeof(buf));
  AppGlanceSlice slice = {
    .layout = { .icon = APP_GLANCE_SLICE_DEFAULT_ICON, .subtitle_template_string = text },
    .expiration_time = APP_GLANCE_SLICE_NO_EXPIRATION,
  };
  AppGlanceResult r = app_glance_add_slice(session, slice);
  if (r != APP_GLANCE_RESULT_SUCCESS) APP_LOG(APP_LOG_LEVEL_WARNING, "glance: %d", (int)r);
}

// ------------------------------------------------------------ wakeup launch

static void do_exit(void *ctx) { window_stack_pop_all(false); }

static void exit_soon(const char *why) {
  if (s_exiting) return;
  s_exiting = true;
  APP_LOG(APP_LOG_LEVEL_INFO, "wakeup run: exit (%s)", why);
  saving_finish();
  app_timer_register(600, do_exit, NULL);
}

static void wake_check_exit(void) {
  if (!s_wakeup || !g_model->ready) return;
  SyncPhase p = sync_phase();
  if (p == SYNC_DONE) exit_soon("synced");
  else if (p == SYNC_FAILED) exit_soon("sync failed");
  else if (p == SYNC_DEMO) exit_soon("demo data");
  else if (p == SYNC_IDLE && !sync_phone_ready() && s_hello_wait_over) exit_soon("no phone");
}

static void hello_wait_over(void *ctx) {
  s_hello_timer = NULL;
  s_hello_wait_over = true;
  wake_check_exit();
}

static void time_limit(void *ctx) {
  s_limit_timer = NULL;
  exit_soon("60 s");
}

// ------------------------------------------------------------ events

static void on_sync_changed(void) {
  saving_redraw();
  menu_redraw();
  wake_check_exit();
}

static void on_progress(void) {
  if (s_wakeup) saving_redraw();
  else home_redraw();
}

static void on_built(void) {
  on_progress();
  wake_check_exit();
}

static void init(void) {
  s_wakeup = launch_reason() == APP_LAUNCH_WAKEUP;
  settings_load();
  model_init();
  sync_init(on_sync_changed);
  if (s_wakeup) {
    WakeupId id = 0;
    int32_t cookie = 0;
    wakeup_get_launch_event(&id, &cookie);
    APP_LOG(APP_LOG_LEVEL_INFO, "wakeup run: cookie %d", (int)cookie);
    saving_push();
    s_hello_timer = app_timer_register(HELLO_WAIT_MS, hello_wait_over, NULL);
    s_limit_timer = app_timer_register(WAKE_EXIT_MS, time_limit, NULL);
  } else {
    home_push();
  }
  wake_init();
  wake_schedule();  // always exactly one: the next daily wakeup (D-37)
  model_build(on_progress, on_built);
}

static void deinit(void) {
  if (s_hello_timer) app_timer_cancel(s_hello_timer);
  if (s_limit_timer) app_timer_cancel(s_limit_timer);
  app_glance_reload(glance_reload, NULL);
  sync_deinit();
  home_destroy();
  model_deinit();
}

int main(void) {
  init();
  app_event_loop();
  deinit();
}
