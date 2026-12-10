// wake.h: the daily wakeup (D-36, D-37).
//
// Every launch cancels this app's wakeups and schedules the next one at the
// set time (default 04:00), so there is always exactly one. A wakeup launch
// saves the day's minutes, syncs if the phone answers, and exits.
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
