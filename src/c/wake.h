// wake.h: the daily wakeup (D-36, D-37).
//
// Every launch cancels this app's wakeups and schedules the next one at the
// set time (default 23:55), so there is always exactly one. A wakeup launch
// saves the day's minutes and sessions, syncs if the phone answers, and
// exits. 23:55 because PebbleOS drops the day's walks and the night before's
// sleep sessions at midnight (D-107).
//
// In a launch (§3): step 5, at the start of every launch (init), and at the end
// of a wakeup run (wake_record).
// Spec: §5 (the last-run value, kind 0x12), §7.11; D-36, D-37, D-70, D-89, D-107, D-111.
// Owns: nothing.
#pragma once

#include <pebble.h>

#include "text.h"

// Schedules the next daily wakeup (or none when it is off). Call on every launch.
void wake_schedule(void);
// Prototype: a wakeup in about 90 s instead of the daily one (close the app to see it).
time_t wake_schedule_test(void);
// The time of the scheduled wakeup, 0 = none.
time_t wake_next(void);
// A wakeup while the app is open: no wakeup screen; the next one is scheduled.
void wake_init(void);

// Keeps how this wakeup run ended (D-89): when it started (started), the outcome, how
// long it ran, and whether it was the test wakeup (from its cookie). One persist write.
void wake_record(JdvWakeOutcome outcome, time_t started, int32_t cookie);
// The last run kept: true with its start and outcome, false when there is none yet.
bool wake_last(time_t *at, uint8_t *outcome);
