// prof.h: where a launch spends its time, for the app log (prototype).
//
// Counts and times every store persist access (store_pebble.c) and every
// HealthService call (source_watch.c, model.c), per section of the launch.
// time_ms() is trustworthy on the watch only: on the emulator use the counts.
//
// In a launch (§3): all of it. init() starts the clock and each part logs its
// share when it ends (prof_log). It measures and changes nothing.
// Spec: §10.1 (the spikes' measurements behind D-100).
// Owns: a few counters per section (static, no heap).
#pragma once

#include <pebble.h>

typedef enum {
  PROF_READ,    // persist read of a key that exists
  PROF_ABSENT,  // persist read of a key that does not exist (slow, §10.1 S8b)
  PROF_WRITE,
  PROF_DELETE,
  PROF_HS_MIN,  // health_service_get_minute_history (items = records returned)
  PROF_HS_SES,  // health_service_activities_iterate
  PROF_HS_SUM,  // health_service_sum, health_service_metric_accessible
  PROF_COUNT,
} ProfKind;

// Calls count toward the current section; the build and the timelines set
// theirs while they run, so sync's reads in between count as OTHER.
typedef enum { PROF_S_INIT, PROF_S_BUILD, PROF_S_TIMELINES, PROF_S_OTHER, PROF_S_COUNT } ProfSection;

void prof_start(void);                       // at launch: the INIT section
uint32_t prof_ms(void);                      // ms since prof_start()
ProfSection prof_section(ProfSection s);     // returns the previous section
void prof_add(ProfKind k, uint32_t t0, int items);  // one call that began at prof_ms() t0
void prof_read(uint32_t key, uint32_t t0, bool found);  // a persist read (spread, slowest)
void prof_log(ProfSection s, const char *what);  // the section's totals, then resets them
