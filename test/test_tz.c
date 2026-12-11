// Host unit tests for tz.c: the offset log and the local days it gives
// (DESIGN.md §4, §5; D-111). The watch's clock is played by offset functions
// with real DST rules (Amsterdam, New York); a trip is a switch of function.
// Run: make -C test
#include <stdio.h>
#include <string.h>

#include "tz.h"

static int failures, checks;

#define CHECK(cond)                                                       \
  do {                                                                    \
    checks++;                                                             \
    if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)
#define CHECK_EQ(a, b)                                                    \
  do {                                                                    \
    long long _a = (long long)(a), _b = (long long)(b);                   \
    checks++;                                                             \
    if (_a != _b) { failures++; printf("FAIL %s:%d: %s == %lld, expected %lld\n", __FILE__, __LINE__, #a, _a, _b); } \
  } while (0)

// ------------------------------------------------------------ clocks

// UTC seconds of a date and time (or the local seconds of a clock time).
static uint32_t at(int y, int mo, int d, int h, int mi) {
  return jdv_local_midnight(jdv_day_index(y, mo, d)) + (uint32_t)(h * 3600 + mi * 60);
}
static uint16_t day(int y, int mo, int d) { return jdv_day_index(y, mo, d); }

// Amsterdam: CET +1, CEST +2 from the last Sunday of March to the last of
// October, both at 01:00 UTC.
static int32_t ams(uint32_t t) {
  bool dst = (t >= at(2026, 3, 29, 1, 0) && t < at(2026, 10, 25, 1, 0)) ||
             (t >= at(2027, 3, 28, 1, 0) && t < at(2027, 10, 31, 1, 0));
  return dst ? 7200 : 3600;
}

// New York: EST -5, EDT -4 from the second Sunday of March 02:00 local to the
// first Sunday of November 02:00 local.
static int32_t nyc(uint32_t t) {
  bool dst = (t >= at(2026, 3, 8, 7, 0) && t < at(2026, 11, 1, 6, 0)) ||
             (t >= at(2027, 3, 14, 7, 0) && t < at(2027, 11, 7, 6, 0));
  return dst ? -4 * 3600 : -5 * 3600;
}

static int32_t tokyo(uint32_t t) { (void)t; return 9 * 3600; }
static int32_t honolulu(uint32_t t) { (void)t; return -10 * 3600; }
static int32_t baker(uint32_t t) { (void)t; return -12 * 3600; }   // UTC-12
static int32_t kiritimati(uint32_t t) { (void)t; return 14 * 3600; }  // UTC+14

static int s_calls;
static int32_t ams_counted(uint32_t t) { s_calls++; return ams(t); }

// ------------------------------------------------------------ tests

// A log seeded in December: the autumn change of 2026 is in it, to the second.
static void test_seed(void) {
  JdvTzLog z = { 0 };
  uint32_t now = at(2026, 12, 11, 12, 0);
  CHECK_EQ(tz_update(&z, now, ams), JDV_TZ_SEEDED);
  CHECK_EQ(z.seen_at, now);
  CHECK_EQ(z.n, 2);
  CHECK_EQ(z.e[0].at, at(2026, 9, 1, 12, 0));  // 101 days back: where the seed starts
  CHECK_EQ(z.e[0].off_q, 8);  // CEST
  CHECK_EQ(z.e[1].at, at(2026, 10, 25, 1, 0));
  CHECK_EQ(z.e[1].off_q, 4);
  CHECK_EQ(z.e[1].flags, JDV_TZF_EXACT);

  // Ordinary days start at local midnight and last 24 h.
  uint16_t d = day(2026, 12, 11);
  CHECK_EQ(tz_day_start(&z, d), at(2026, 12, 10, 23, 0));
  CHECK_EQ(tz_day_min(&z, d), 1440);
  CHECK_EQ(tz_day_of(&z, now), d);
  CHECK_EQ(tz_day_of(&z, at(2026, 12, 10, 23, 0)), d);
  CHECK_EQ(tz_day_of(&z, at(2026, 12, 10, 22, 59)), d - 1);
  CHECK_EQ(tz_off_q(&z, now), 4);
  CHECK_EQ(tz_off_q(&z, 5), 8);  // the first entry covers all earlier time
  CHECK_EQ(tz_day_start(&z, day(2026, 6, 1)), at(2026, 5, 31, 22, 0));

  // 25 October 2026: 25 hours, 02:00–03:00 twice.
  d = day(2026, 10, 25);
  CHECK_EQ(tz_day_start(&z, d), at(2026, 10, 24, 22, 0));
  CHECK_EQ(tz_day_min(&z, d), 1500);
  CHECK(!jdv_travel_day(tz_day_min(&z, d)));
  JdvDayClock c;
  tz_day_clock(&z, d, &c);
  CHECK_EQ(c.start, at(2026, 10, 24, 22, 0));
  CHECK_EQ(c.n_min, 1500);
  CHECK_EQ(c.off_q, 8);
  CHECK_EQ(c.n_seg, 2);
  CHECK_EQ(c.before, 0);
  CHECK_EQ(jdv_clock_min(&c, 0), 0);
  CHECK_EQ(jdv_clock_min(&c, 179), 179);  // 02:59 CEST
  CHECK_EQ(jdv_clock_min(&c, 180), 120);  // 02:00 CET
  CHECK_EQ(jdv_clock_min(&c, 1499), 1439);
  CHECK_EQ(jdv_clock_min_at(&c, at(2026, 10, 24, 21, 59)), -1);  // 23:59 the evening before
  CHECK_EQ(jdv_clock_min_at(&c, at(2026, 10, 25, 1, 0)), 120);
  // The day after starts at its midnight, in the new offset.
  tz_day_clock(&z, (uint16_t)(d + 1), &c);
  CHECK_EQ(c.start, at(2026, 10, 25, 23, 0));
  CHECK_EQ(c.n_seg, 1);
  CHECK_EQ(c.before, 0);
  CHECK_EQ(jdv_clock_min_at(&c, at(2026, 10, 25, 22, 0)), -60);

  // Seeded in summer: one entry, no change.
  JdvTzLog s = { 0 };
  CHECK_EQ(tz_update(&s, at(2026, 8, 1, 12, 0), ams), JDV_TZ_SEEDED);
  CHECK_EQ(s.n, 1);  // 101 days back is 22 April, after the spring change
  CHECK_EQ(s.e[0].off_q, 8);
}

// The same zone after a DST change the app slept through: found to the second.
static void test_dst(void) {
  JdvTzLog z = { 0 };
  tz_update(&z, at(2026, 12, 11, 12, 0), ams);
  CHECK_EQ(tz_update(&z, at(2027, 1, 5, 9, 0), ams), 0);  // nothing changed
  CHECK_EQ(z.n, 2);
  s_calls = 0;
  CHECK_EQ(tz_update(&z, at(2027, 3, 29, 12, 0), ams_counted), JDV_TZ_DST);
  CHECK(s_calls < 400);  // every 6 h over 83 days, then halving
  CHECK_EQ(z.n, 3);
  CHECK_EQ(z.e[2].at, at(2027, 3, 28, 1, 0));
  CHECK_EQ(z.e[2].off_q, 8);
  CHECK_EQ(z.e[2].flags, JDV_TZF_EXACT);

  // 28 March 2027: 23 hours, no 02:00–03:00.
  uint16_t d = day(2027, 3, 28);
  CHECK_EQ(tz_day_start(&z, d), at(2027, 3, 27, 23, 0));
  CHECK_EQ(tz_day_min(&z, d), 1380);
  CHECK(!jdv_travel_day(1380));
  CHECK_EQ(tz_day_start(&z, (uint16_t)(d + 1)), at(2027, 3, 28, 22, 0));
  CHECK_EQ(tz_day_of(&z, at(2027, 3, 28, 21, 59)), d);
  CHECK_EQ(tz_day_of(&z, at(2027, 3, 28, 22, 0)), d + 1);
  JdvDayClock c;
  tz_day_clock(&z, d, &c);
  CHECK_EQ(c.n_seg, 2);
  CHECK_EQ(c.seg[1].from, 120);
  CHECK_EQ(jdv_clock_min(&c, 119), 119);  // 01:59 CET
  CHECK_EQ(jdv_clock_min(&c, 120), 180);  // 03:00 CEST
  CHECK_EQ(jdv_clock_min(&c, 1379), 1439);
  CHECK_EQ(jdv_clock_min(&c, 1380), 1440);  // the end: the next midnight

  // The days before keep their start: entries come only after seen_at.
  CHECK_EQ(tz_day_start(&z, day(2027, 3, 27)), at(2027, 3, 26, 23, 0));
  CHECK_EQ(tz_day_min(&z, day(2027, 3, 27)), 1440);

  // The autumn change of 2027, one update later.
  CHECK_EQ(tz_update(&z, at(2027, 11, 2, 8, 0), ams), JDV_TZ_DST);
  CHECK_EQ(z.n, 4);
  CHECK_EQ(z.e[3].at, at(2027, 10, 31, 1, 0));
  CHECK_EQ(tz_day_min(&z, day(2027, 10, 31)), 1500);
}

// East: the day of the trip is short. The app's date is the watch's.
static void test_trip_east(void) {
  JdvTzLog z = { 0 };
  tz_update(&z, at(2027, 4, 1, 12, 0), ams);
  tz_update(&z, at(2027, 4, 10, 6, 0), ams);  // 08:00 in Amsterdam, 10 April
  int n0 = z.n;
  uint32_t now = at(2027, 4, 11, 3, 0) + 17;  // 12:00 in Tokyo, 11 April
  CHECK_EQ(tz_update(&z, now, tokyo), JDV_TZ_TRIP);
  CHECK_EQ(z.n, n0 + 1);
  CHECK_EQ(z.e[n0].at, at(2027, 4, 11, 3, 0));  // from when it was seen, to the minute
  CHECK_EQ(z.e[n0].off_q, 36);
  CHECK_EQ(z.e[n0].flags, 0);
  uint16_t d = day(2027, 4, 11);
  CHECK_EQ(tz_day_of(&z, now), d);
  CHECK_EQ(tz_day_start(&z, d), at(2027, 4, 10, 22, 0));  // unchanged
  CHECK_EQ(tz_day_start(&z, (uint16_t)(d + 1)), at(2027, 4, 11, 15, 0));  // Tokyo's midnight
  CHECK_EQ(tz_day_min(&z, d), 17 * 60);
  CHECK(jdv_travel_day(17 * 60));
  CHECK_EQ(tz_day_min(&z, (uint16_t)(d + 1)), 1440);
  JdvDayClock c;
  tz_day_clock(&z, d, &c);
  CHECK_EQ(c.n_seg, 2);
  CHECK_EQ(c.seg[1].from, 5 * 60);  // 03:00 UTC is 5 h after 22:00
  CHECK_EQ(jdv_clock_min(&c, 5 * 60 - 1), 4 * 60 + 59);  // 04:59 in Amsterdam
  CHECK_EQ(jdv_clock_min(&c, 5 * 60), 12 * 60);           // 12:00 in Tokyo
  CHECK_EQ(jdv_clock_min(&c, 17 * 60), 1440);

  // Seen only after Tokyo's midnight: today starts when the trip was seen.
  JdvTzLog y = { 0 };
  tz_update(&y, at(2027, 4, 1, 12, 0), ams);
  tz_update(&y, at(2027, 4, 10, 6, 0), ams);
  now = at(2027, 4, 11, 16, 0);  // 18:00 in Amsterdam, 01:00 on the 12th in Tokyo
  CHECK_EQ(tz_update(&y, now, tokyo), JDV_TZ_TRIP);
  CHECK_EQ(tz_day_of(&y, now), d + 1);
  CHECK_EQ(tz_day_start(&y, (uint16_t)(d + 1)), now);
  CHECK_EQ(tz_day_min(&y, d), 18 * 60);

  // Across the date line, a date can be skipped: 0 minutes.
  JdvTzLog w = { 0 };
  tz_update(&w, at(2027, 4, 1, 12, 0), baker);
  now = at(2027, 4, 11, 11, 0);  // 23:00 on the 10th at -12; 01:00 on the 12th at +14
  CHECK_EQ(tz_update(&w, now, kiritimati), JDV_TZ_TRIP);
  CHECK_EQ(tz_day_min(&w, day(2027, 4, 11)), 0);
  CHECK_EQ(tz_day_start(&w, day(2027, 4, 11)), now);
  CHECK_EQ(tz_day_of(&w, now), day(2027, 4, 12));
  CHECK_EQ(tz_day_min(&w, day(2027, 4, 10)), 1440 - 60);
}

// West: the day of the trip is long. If the old zone has passed midnight but
// the watch has not, the trip counts from that midnight, so the app's date
// stays the watch's.
static void test_trip_west(void) {
  JdvTzLog z = { 0 };
  tz_update(&z, at(2027, 4, 1, 12, 0), ams);
  tz_update(&z, at(2027, 4, 10, 20, 0), ams);  // 22:00 in Amsterdam
  int n0 = z.n;
  uint32_t now = at(2027, 4, 11, 2, 0);  // 04:00 on the 11th in Amsterdam, 22:00 on the 10th in New York
  CHECK_EQ(tz_update(&z, now, nyc), JDV_TZ_TRIP);
  CHECK_EQ(z.e[n0].at, at(2027, 4, 10, 22, 0));  // Amsterdam's midnight
  CHECK_EQ(z.e[n0].off_q, -16);
  uint16_t d = day(2027, 4, 10);
  CHECK_EQ(tz_day_of(&z, now), d);
  CHECK_EQ(tz_day_start(&z, d), at(2027, 4, 9, 22, 0));
  CHECK_EQ(tz_day_start(&z, (uint16_t)(d + 1)), at(2027, 4, 11, 4, 0));  // New York's midnight
  CHECK_EQ(tz_day_min(&z, d), 30 * 60);
  CHECK(jdv_travel_day(30 * 60));
  JdvDayClock c;
  tz_day_clock(&z, d, &c);
  CHECK_EQ(c.n_seg, 2);
  CHECK_EQ(c.seg[1].from, 1440);
  CHECK_EQ(jdv_clock_min(&c, 1439), 1439);
  CHECK_EQ(jdv_clock_min(&c, 1440), 18 * 60);  // 18:00 in New York
  CHECK_EQ(jdv_clock_min(&c, 1800), 1440);
  // The next day is New York's, and its evening before is in New York time.
  tz_day_clock(&z, (uint16_t)(d + 1), &c);
  CHECK_EQ(c.n_min, 1440);
  CHECK_EQ(c.before, 0);
  CHECK_EQ(c.off_q, -16);

  // The app ran after Amsterdam's midnight: that day has started and keeps
  // its date, a day ahead of the watch until New York's midnight.
  JdvTzLog y = { 0 };
  tz_update(&y, at(2027, 4, 1, 12, 0), ams);
  tz_update(&y, at(2027, 4, 11, 0, 30), ams);  // 02:30 on the 11th in Amsterdam
  CHECK_EQ(tz_update(&y, now, nyc), JDV_TZ_TRIP);
  CHECK_EQ(y.e[y.n - 1].at, now);
  CHECK_EQ(tz_day_of(&y, now), d + 1);
  CHECK_EQ(tz_day_min(&y, (uint16_t)(d + 1)), 30 * 60);
  CHECK_EQ(tz_day_min(&y, d), 1440);

  // Further west: past JDV_MAX_DAY_MIN the day is cut.
  JdvTzLog h = { 0 };
  tz_update(&h, at(2027, 4, 1, 12, 0), ams);
  tz_update(&h, at(2027, 4, 10, 20, 0), ams);
  CHECK_EQ(tz_update(&h, now, honolulu), JDV_TZ_TRIP);
  CHECK_EQ(tz_day_min(&h, d), JDV_MAX_DAY_MIN);  // 36 h
  tz_day_clock(&h, d, &c);
  CHECK_EQ(c.n_min, JDV_MAX_DAY_MIN);
  // Back home: the change counts from when it was seen.
  CHECK_EQ(tz_update(&h, at(2027, 4, 20, 9, 0) + 30, ams), JDV_TZ_TRIP);
  CHECK_EQ(h.e[h.n - 1].at, at(2027, 4, 20, 9, 0));  // the minute it was seen in
  CHECK_EQ(h.e[h.n - 1].off_q, 8);
}

// A clock set back, a log that fills up, and a log that does not make sense.
static void test_edges(void) {
  JdvTzLog z = { 0 };
  tz_update(&z, at(2027, 4, 10, 12, 0), ams);
  int n0 = z.n;
  CHECK_EQ(tz_update(&z, at(2027, 4, 9, 12, 0), tokyo), 0);  // earlier than seen: nothing
  CHECK_EQ(z.n, n0);
  CHECK_EQ(z.seen_at, at(2027, 4, 9, 12, 0));

  // Trips every day: the oldest entries go.
  JdvTzLog f = { 0 };
  tz_update(&f, at(2027, 4, 1, 12, 0), ams);
  for (int i = 0; i < 60; i++) {
    tz_update(&f, at(2027, 4, 2, 12, 0) + (uint32_t)i * 86400u, i % 2 ? ams : tokyo);
  }
  CHECK_EQ(f.n, JDV_TZ_MAX);
  for (int i = 1; i < f.n; i++) CHECK(f.e[i].at > f.e[i - 1].at);
  CHECK_EQ(f.e[f.n - 1].off_q, 8);

  // A count past the maximum: seeded again.
  JdvTzLog b = { 0 };
  b.n = JDV_TZ_MAX + 1;
  b.seen_at = 5;
  CHECK_EQ(tz_update(&b, at(2027, 4, 10, 12, 0), ams), JDV_TZ_SEEDED);
  CHECK(b.n >= 1 && b.n <= JDV_TZ_MAX);

  // An empty log reads as UTC.
  JdvTzLog e = { 0 };
  CHECK_EQ(tz_day_start(&e, day(2027, 4, 10)), at(2027, 4, 10, 0, 0));
  CHECK_EQ(tz_off_q(&e, 12345), 0);
  CHECK_EQ(sizeof(JdvTzLog), JDV_TZ_HEADER + JDV_TZ_MAX * 6);
}

// The wakeup's clock time, in the zone the watch has now.
static void test_local_to_utc(void) {
  CHECK_EQ(tz_local_to_utc(at(2027, 3, 27, 23, 55), ams), at(2027, 3, 27, 22, 55));
  CHECK_EQ(tz_local_to_utc(at(2027, 3, 28, 23, 55), ams), at(2027, 3, 28, 21, 55));
  CHECK_EQ(tz_local_to_utc(at(2027, 3, 28, 1, 59), ams), at(2027, 3, 28, 0, 59));
  CHECK_EQ(tz_local_to_utc(at(2027, 3, 28, 2, 30), ams), at(2027, 3, 28, 1, 30));  // skipped: 03:30
  CHECK_EQ(tz_local_to_utc(at(2027, 3, 28, 3, 0), ams), at(2027, 3, 28, 1, 0));
  CHECK_EQ(tz_local_to_utc(at(2027, 10, 31, 2, 30), ams), at(2027, 10, 31, 1, 30));  // twice: the second
  CHECK_EQ(tz_local_to_utc(at(2027, 10, 31, 1, 30), ams), at(2027, 10, 30, 23, 30));
  CHECK_EQ(tz_local_to_utc(at(2027, 10, 31, 23, 55), ams), at(2027, 10, 31, 22, 55));
  CHECK_EQ(tz_local_to_utc(at(2027, 11, 7, 23, 55), nyc), at(2027, 11, 8, 4, 55));
  CHECK_EQ(tz_local_to_utc(at(2027, 3, 14, 23, 55), nyc), at(2027, 3, 15, 3, 55));
  CHECK_EQ(tz_local_to_utc(at(2027, 4, 10, 23, 55), tokyo), at(2027, 4, 10, 14, 55));
}

int main(void) {
  test_seed();
  test_dst();
  test_trip_east();
  test_trip_west();
  test_edges();
  test_local_to_utc();
  printf("test_tz: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
