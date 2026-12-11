// tz.h: time zones (DESIGN.md §4, §5): the watch's UTC offset as it was
// over time (the offset log), and the local days that follow from it.
//
// The watch knows one time zone, the current one: localtime() reads every
// time, past ones too, in it. So the app records the offset as it goes, and
// every day's start and length come from that record, never from the zone
// the watch has now (D-111). A DST change is found to the second from the
// current zone's rules; a trip is noticed only when the app runs again.
//
// Pure C like derive.c: the watch's clock comes in as a function (JdvOffsetFn),
// so test/test_tz.c can play any time zone and any trip.
//
// In a launch (§3): before step 1. model_build calls tz_update, then every
// day of the build, the sync and the wakeup take their start and length from
// here.
// Spec: §4 (local days), §5 (the log's layout); D-111, D-113.
// Owns: no memory; the log is the caller's (model.c's g_tz).
#pragma once

#include "derive.h"

#define JDV_TZ_MAX 41   // entries: the log is one persist value (6 + 41 × 6 = 252 B)
#define JDV_TZF_EXACT 0x01  // the moment comes from the time zone's rules (DST); else a
                           // trip, counted from when the app first saw it (D-111)

typedef struct __attribute__((packed)) {
  uint32_t at;    // UTC: the offset applies from this second on (a whole minute)
  int8_t off_q;   // the UTC offset in quarter-hours, east positive, DST included
  uint8_t flags;  // JDV_ZF_*
} JdvTzEntry;

// The first entry also covers every time before it.
typedef struct __attribute__((packed)) {
  uint32_t seen_at;  // UTC of the last tz_update, 0 = never
  uint8_t n;         // entries, in time order
  uint8_t reserved;
  JdvTzEntry e[JDV_TZ_MAX];
} JdvTzLog;

#define JDV_TZ_HEADER 6  // bytes before the entries

// The watch's UTC offset in seconds at UTC time t, in the time zone it has
// now (on the watch: localtime()'s tm_gmtoff).
typedef int32_t (*JdvOffsetFn)(uint32_t t);

// What tz_update found (bits).
enum { JDV_TZ_SEEDED = 1, JDV_TZ_DST = 2, JDV_TZ_TRIP = 4 };

// Brings the log up to now; call it once per launch, before any day is read.
//  - An empty log is seeded from the current zone for the last 101 days (the
//    days the model holds), with the DST changes its rules give. Its first
//    entry is at the start of those days.
//  - If the current zone gives the offset the log has at the last update,
//    the zone is the same: the DST changes since then are added, each at
//    the second it happened.
//  - Otherwise the zone changed (a trip) at an unknown moment since the last
//    update. It counts from now, or from the old zone's midnight if that
//    midnight would put the app's date after the watch's (a trip west).
//    Days already started keep their start: entries are only added after
//    the last update.
// Returns JDV_ZONE_* bits.
int tz_update(JdvTzLog *z, uint32_t now, JdvOffsetFn f);

// The offset in effect at UTC time t, quarter-hours (0 for an empty log).
int tz_off_q(const JdvTzLog *z, uint32_t t);

// When local day `day` starts (UTC): the first moment whose local date, in
// the offset of that moment, is `day` or later. Dates never go back: after a
// trip west the day goes on until the new zone's midnight.
uint32_t tz_day_start(const JdvTzLog *z, uint16_t day);

// The local day that holds UTC time t.
uint16_t tz_day_of(const JdvTzLog *z, uint32_t t);

// Minutes in the day, at most JDV_MAX_DAY_MIN.
int tz_day_min(const JdvTzLog *z, uint16_t day);

// The day's start, length and clock minutes (derive.h).
void tz_day_clock(const JdvTzLog *z, uint16_t day, JdvDayClock *c);

// UTC time of a local time in the watch's current zone, given as seconds
// since 1970 on the clock (jdv_local_midnight(day) + seconds). In the hour
// DST skips, the time after the change; in the hour it repeats, the second.
uint32_t tz_local_to_utc(uint32_t local, JdvOffsetFn f);
