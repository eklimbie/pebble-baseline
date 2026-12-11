// model.h: settings, the day records the UI reads, and building them from
// the store (§5) and a data source (demo or this watch's HealthService).
//
// In a launch (§3): main.c's init loads the settings and starts model_build,
// which runs steps 1 and 2 (ingest, derive) a few days per timer tick. When it
// has finished, sync may start (step 3) and the screens show g_model (step 4).
// Spec: §3 steps 1–2, §4 through derive.c, §5 through store.c, the settings
// of §8; D-10, D-27, D-58, D-62, D-63, D-66, D-70, D-100, D-106, D-107.
// Owns: g_model (model_init … model_deinit) and, while a build runs, the
// Builder with its minute buffers (model_build … free_builder, model.c).
#pragma once

#include <pebble.h>

#include "derive.h"
#include "text.h"

#define JDV_HISTORY_DAYS 100  // 90 nights for the RHR chart, 12 ISO weeks
#define JDV_TIMELINE_DAYS 8   // today-7 .. today

// Debug only (F-02). 1: after each build, the app log gets the last 8 days'
// health values, a wear check per day and the week's summary (model_log).
// Those lines reach a phone whenever a log connection is open, so any build
// that leaves your hands keeps 0. Set it to 1 in your own build for spike S5
// and the wear check (DESIGN.md §12, §13.1 step 1).
#ifndef JDV_LOG_HEALTH
#define JDV_LOG_HEALTH 0
#endif

typedef enum {
  JDV_SRC_DEMO = 0,       // 100 days of generated data
  JDV_SRC_DEMO_LEARNING,  // 3 days of generated data (learning state)
  JDV_SRC_WATCH,          // this watch's HealthService
  JDV_SRC_COUNT,
} JdvSource;

typedef struct {
  uint8_t version;
  bool trends_only;  // D-26
  bool paused;       // D-27
  bool age60;
  bool hide_nights;  // D-28
  bool rhr_note;     // D-19
  bool zone_fixed;
  uint16_t zone_low, zone_high;
  uint8_t source;    // JdvSource (prototype only)
  uint8_t reserved;  // the settings were 14 bytes up to here (still read)
  bool wake_on;      // daily wakeup (D-36)
  uint16_t wake_min; // its local time, minutes after midnight
} JdvSettings;

typedef struct {
  JdvDay days[JDV_HISTORY_DAYS];
  int n_days;
  uint16_t today;
  int16_t now_min;
  // Per-minute JdvTimelineState for today-7 .. today (index 7 = today).
  uint8_t timeline[JDV_TIMELINE_DAYS][JDV_MIN_PER_DAY];
  bool timeline_ok[JDV_TIMELINE_DAYS];
#if JDV_LOG_HEALTH
  // Wear check for the log (prototype): per timeline day, minutes with an HR
  // sample, minutes with VMC 0 and 0 steps, and the longest run of those.
  uint16_t dbg_hr[JDV_TIMELINE_DAYS], dbg_zero[JDV_TIMELINE_DAYS], dbg_zero_run[JDV_TIMELINE_DAYS];
#endif
  JdvSummary sum;
  JdvToday today_still;
  bool health_ok;  // false: Pebble Health is off (§7.9)
  bool ready;      // build finished
  int progress;    // days derived so far, while !ready
  int total;       // days to derive in this build
  // The first day this build could not store all of (a persist write
  // failed), JDV_NO_DAY = none. The next build reads it again from the
  // source, and sync keeps the phone's cursor there (F-01).
  uint16_t redo_day;
} JdvModel;

extern JdvSettings g_settings;
extern JdvModel *g_model;

void settings_load(void);
void settings_save(void);
JdvConfig settings_config(void);

// Builds g_model in the background (a few days per timer tick) and calls
// done() when finished. progress() is called after each step, and once more
// after done() when the last timelines (which wait for the data to be on
// screen) are there.
void model_build(void (*progress)(void), void (*done)(void));
void model_resummarize(void);  // after a settings change
void model_log(int elapsed_ms);  // summary to the app log (health values only with JDV_LOG_HEALTH)
bool model_init(void);  // false: out of memory (g_model is NULL)
void model_deinit(void);

// A source reads one local day (DESIGN.md §3 "ingest"). It overlays the
// records it has onto mins (1440, minute 0 = local midnight, already holding
// what the store has; minutes without a record are left untouched), placing
// each record by the time the source reports for it (D-58). Minutes before
// `from` are already stored: the source need not read them again. It fills
// ses with the sessions of every type overlapping the previous and this day,
// sets *newest to the end of the newest minute it placed (0 = none), and
// returns the day's step total, or -1 to sum the minutes.
typedef struct {
  void (*begin)(uint16_t first_day, uint16_t today, time_t today_start);
  int32_t (*day)(uint16_t day_index, time_t day_start, time_t from, int16_t now_min,
                 JdvMinute *mins, JdvSession *ses, int *n_ses, int max_ses, time_t *newest);
  void (*end)(void);
  int days_per_tick;
} JdvSourceImpl;

extern const JdvSourceImpl jdv_source_demo;
extern const JdvSourceImpl jdv_source_watch;
