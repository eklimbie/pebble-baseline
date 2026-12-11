// tz.c: the offset log and the local days that follow from it (DESIGN.md
// §4, §5). Pure. Overview, place in a launch and spec: tz.h.
#include "tz.h"

#include <string.h>

#define SCAN_S (6 * 3600)       // DST changes are months apart: look every 6 hours
#define SEED_S (101u * 86400u)  // the days the model holds (JDV_HISTORY_DAYS) and one more

// a / b rounded down, also below zero (b > 0). 32-bit: a 64-bit division
// would pull 750 B of libgcc into the app.
static int32_t floor_div(int32_t a, int32_t b) { return a >= 0 ? a / b : -((-a + b - 1) / b); }

// The local date (day index, unclamped) of UTC time t in an offset of off seconds.
static int32_t local_day(uint32_t t, int32_t off) {
  int64_t local = (int64_t)t + off;
  if (local < 0) return -JDV_EPOCH_DAYS_1970 - 1;
  if (local > (int64_t)UINT32_MAX) local = UINT32_MAX;
  return (int32_t)((uint32_t)local / 86400u) - JDV_EPOCH_DAYS_1970;
}

// Seconds to quarter-hours, rounded (every time zone is a whole number of them).
static int q_of(int32_t off) { return off >= 0 ? (off + 450) / 900 : -((-off + 450) / 900); }

int tz_off_q(const JdvTzLog *z, uint32_t t) {
  if (z->n == 0) return 0;
  int k = 0;
  while (k + 1 < z->n && z->e[k + 1].at <= t) k++;
  return z->e[k].off_q;
}

// Segment i of the log runs from its entry to the next (the first from the
// beginning of time, the last on): inside it the local date only goes up,
// so the first moment of date `day` or later in it is the local midnight,
// or the segment's start when that midnight was before it (a jump east over
// midnight). The earliest such moment over all segments is the day's start,
// and the segments are in time order: the first one that has it wins.
uint32_t tz_day_start(const JdvTzLog *z, uint16_t day) {
  int64_t midnight = jdv_local_midnight(day);
  for (int i = 0; i < z->n; i++) {
    int64_t c = midnight - (int64_t)z->e[i].off_q * 900;
    if (i > 0 && c < (int64_t)z->e[i].at) c = z->e[i].at;
    if (i + 1 == z->n || c < (int64_t)z->e[i + 1].at) return c < 0 ? 0 : (uint32_t)c;
  }
  return (uint32_t)midnight;  // an empty log: UTC
}

uint16_t tz_day_of(const JdvTzLog *z, uint32_t t) {
  int32_t d = local_day(t, tz_off_q(z, t) * 900);
  if (d < 0) d = 0;
  if (d > 65533) d = 65533;
  // After a trip west the local date is behind the day, which goes on.
  while (d < 65533 && tz_day_start(z, (uint16_t)(d + 1)) <= t) d++;
  return (uint16_t)d;
}

int tz_day_min(const JdvTzLog *z, uint16_t day) {
  uint32_t a = tz_day_start(z, day), b = tz_day_start(z, (uint16_t)(day + 1));
  int n = b > a ? (int)((b - a) / 60) : 0;
  return n > JDV_MAX_DAY_MIN ? JDV_MAX_DAY_MIN : n;
}

// Clock minute - minute from the start, in offset off_q (within a few days of midnight).
static int16_t shift_of(uint32_t start, int off_q, int64_t midnight) {
  return (int16_t)floor_div((int32_t)((int64_t)start + (int64_t)off_q * 900 - midnight), 60);
}

void tz_day_clock(const JdvTzLog *z, uint16_t day, JdvDayClock *c) {
  int64_t midnight = jdv_local_midnight(day);
  uint32_t s = tz_day_start(z, day);
  memset(c, 0, sizeof(*c));
  c->start = s;
  c->n_min = (uint16_t)tz_day_min(z, day);
  c->off_q = (int8_t)tz_off_q(z, s);
  c->before = shift_of(s, tz_off_q(z, s > 0 ? s - 1 : 0), midnight);
  c->n_seg = 1;
  c->seg[0].shift = shift_of(s, c->off_q, midnight);
  uint32_t end = s + (uint32_t)c->n_min * 60;
  for (int i = 1; i < z->n && c->n_seg < JDV_CLOCK_SEGS; i++) {
    uint32_t at = z->e[i].at;
    if (at <= s || at >= end) continue;
    c->seg[c->n_seg].from = (uint16_t)((at - s + 59) / 60);
    c->seg[c->n_seg].shift = shift_of(s, z->e[i].off_q, midnight);
    c->n_seg++;
  }
}

// Appends an offset from `at` on (rounded up to a whole minute), unless it
// is the one in effect. A full log drops its oldest entry: its days are long
// gone from the store (JDV_TZ_MAX changes take years).
static bool push(JdvTzLog *z, uint32_t at, int q, uint8_t flags) {
  if (z->n > 0 && z->e[z->n - 1].off_q == q) return false;
  if (at % 60) at += 60 - at % 60;
  if (z->n > 0 && at <= z->e[z->n - 1].at) at = z->e[z->n - 1].at + 60;
  if (z->n == JDV_TZ_MAX) {
    memmove(&z->e[0], &z->e[1], sizeof(JdvTzEntry) * (JDV_TZ_MAX - 1));
    z->n--;
  }
  z->e[z->n++] = (JdvTzEntry){ .at = at, .off_q = (int8_t)q, .flags = flags };
  return true;
}

// Adds the changes of the current zone's offset in (a, b], each found to the
// second by halving the interval in which it happened.
static int scan(JdvTzLog *z, uint32_t a, uint32_t b, JdvOffsetFn f) {
  int found = 0;
  int32_t fa = f(a);
  while (a < b) {
    uint32_t c = b - a > SCAN_S ? a + SCAN_S : b;
    int32_t fc = f(c);
    if (fc == fa) {
      a = c;
      continue;
    }
    uint32_t lo = a, hi = c;  // f(lo) == fa, f(hi) != fa
    while (hi - lo > 1) {
      uint32_t m = lo + (hi - lo) / 2;
      if (f(m) == fa) lo = m;
      else hi = m;
    }
    fa = f(hi);
    if (push(z, hi, q_of(fa), JDV_TZF_EXACT)) found++;
    a = hi;
  }
  return found;
}

int tz_update(JdvTzLog *z, uint32_t now, JdvOffsetFn f) {
  int what = 0;
  if (z->n == 0 || z->n > JDV_TZ_MAX || z->seen_at == 0) {
    uint32_t from = now > SEED_S ? now - SEED_S : 0;
    z->n = 0;
    // From where the seed knows the offset: the phone keeps its own older
    // entries (a reinstalled app), and the first entry covers the time before.
    push(z, from, q_of(f(from)), JDV_TZF_EXACT);
    scan(z, from, now, f);
    what = JDV_TZ_SEEDED;
  } else if (now > z->seen_at) {
    uint32_t seen = z->seen_at;
    if (q_of(f(seen)) == tz_off_q(z, seen)) {
      if (scan(z, seen, now, f)) what = JDV_TZ_DST;  // the same zone: its rules hold since
    } else {
      // A trip: the zone changed since the last update, when is unknown.
      // From now on, unless the old zone has passed midnight into a date
      // the watch has not reached: then from that midnight, so the app's
      // date stays the watch's (a trip west).
      uint32_t x = now - now % 60;
      int32_t watch = local_day(now, f(now));
      if (watch >= 0 && watch < 65533 && tz_day_of(z, now) > watch) {
        uint32_t m = tz_day_start(z, (uint16_t)(watch + 1));
        if (m > seen && m < x) x = m;
      }
      if (x < seen) x = seen;
      push(z, x, q_of(f(x)), 0);
      scan(z, x, now, f);
      what = JDV_TZ_TRIP;
    }
  }
  // now <= seen_at: the clock went back. Nothing is added (store.h,
  // jdv_check_cursor, takes care of the ingest cursor).
  z->seen_at = now;
  return what;
}

uint32_t tz_local_to_utc(uint32_t local, JdvOffsetFn f) {
  int64_t l = local;
  int32_t o = f((uint32_t)(l - f(local)));  // the offset near the result
  int64_t t = l - o;
  int32_t o2 = f((uint32_t)t);
  if (o2 != o && f((uint32_t)(l - o2)) == o2) t = l - o2;  // near a change: the other one fits
  return t < 0 ? 0 : (uint32_t)t;
}
