// store.c: the watch store in persist (DESIGN.md §5). Pure: persist access
// goes through the jdv_persist_* port (store_pebble.c, or the test fake).
// Overview, place in a launch and spec: store.h.
#include "store.h"

#include <stddef.h>
#include <string.h>

#define STATE_KEY 0x11000000u  // kind 0x11 << 24
#define TZ_KEY 0x13000000u   // kind 0x13 << 24

// C: static before a name outside any function makes it private to this
// file: no other file can call note_day() or touch s_tmp, so everything that
// reads persist is here. A static variable also lasts for the whole run,
// where a function's own variables end when it returns: s_tmp is one scratch
// value for every call, not 256 bytes on the watch's small stack each time.
static uint8_t s_tmp[256];

static void note_day(JdvStoreState *st, uint8_t kind, uint16_t day) {
  if (st->oldest[kind] == JDV_NO_DAY || day < st->oldest[kind]) st->oldest[kind] = day;
  if (st->newest[kind] == JDV_NO_DAY || day > st->newest[kind]) st->newest[kind] = day;
}

// Whether a value of this kind can exist for day (lookups outside are skipped).
static bool may_have(const JdvStoreState *st, uint8_t kind, int day) {
  return st->oldest[kind] != JDV_NO_DAY && day >= st->oldest[kind] && day <= st->newest[kind];
}

static int s_failed, s_last_error;  // see store_failed_writes()

int store_failed_writes(void) { return s_failed; }
int store_last_error(void) { return s_last_error; }

// Every write goes through here. True if persist took all the bytes; else
// the failure is counted, so the build can tell (F-01).
static bool write_value(uint32_t key, const void *buf, int size) {
  int n = jdv_persist_write(key, buf, size);
  if (n == size) return true;
  s_failed++;
  s_last_error = n;
  return false;
}

// Writes buf unless the stored value already holds exactly these bytes.
// Returns 1 if it wrote the value, 0 if it was unchanged or the write failed.
static int put_if_changed(uint32_t key, const void *buf, int size) {
  if (jdv_persist_read(key, s_tmp, (int)sizeof(s_tmp)) == size && memcmp(s_tmp, buf, (size_t)size) == 0) {
    return 0;
  }
  return write_value(key, buf, size) ? 1 : 0;
}

// ------------------------------------------------------------ minutes

int store_min_blocks(int n_min) {
  if (n_min > JDV_MAX_DAY_MIN) n_min = JDV_MAX_DAY_MIN;
  return n_min > 0 ? (n_min + JDV_MIN_PER_BLOCK - 1) / JDV_MIN_PER_BLOCK : 0;
}

int store_block_len(int b, int n_min) {
  int n = n_min - b * JDV_MIN_PER_BLOCK;
  return n < 0 ? 0 : n < JDV_MIN_PER_BLOCK ? n : JDV_MIN_PER_BLOCK;
}

int store_put_minutes(JdvStoreState *st, uint16_t day, int n_min, const JdvMinute *mins,
                      uint64_t present, uint64_t skip) {
  int changes = 0;
  bool any = false;
  for (int b = 0; b < store_min_blocks(n_min); b++) {
    if ((skip >> b) & 1) continue;
    const JdvMinute *m = mins + b * JDV_MIN_PER_BLOCK;
    int n = store_block_len(b, n_min);
    bool all_missing = true;
    for (int i = 0; i < n && all_missing; i++) all_missing = (m[i].flags & JDV_MF_MISSING) != 0;
    uint32_t key = jdv_key(JDV_KIND_MIN, day, (uint8_t)b);
    bool was = (present >> b) & 1;
    if (all_missing) {
      if (was) { jdv_persist_delete(key); changes++; }
      continue;
    }
    any = true;
    int bytes = n * (int)sizeof(JdvMinute);
    if (was) {
      changes += put_if_changed(key, m, bytes);
    } else if (write_value(key, m, bytes)) {
      changes++;
    }
  }
  if (any) note_day(st, JDV_KIND_MIN, day);
  return changes;
}

uint64_t store_get_minutes(const JdvStoreState *st, uint16_t day, uint32_t day_start, int n_min,
                           JdvMinute *mins) {
  uint64_t found = 0;
  bool none = !may_have(st, JDV_KIND_MIN, day) || st->min_end == 0;
  for (int b = 0; b < store_min_blocks(n_min); b++) {
    JdvMinute *m = mins + b * JDV_MIN_PER_BLOCK;
    int n = store_block_len(b, n_min);
    int bytes = n * (int)sizeof(JdvMinute);
    uint32_t block_start = day_start + (uint32_t)(b * JDV_MIN_PER_BLOCK * 60);
    bool look = !none && block_start < st->min_end;
    if (look && jdv_persist_read(jdv_key(JDV_KIND_MIN, day, (uint8_t)b), m, bytes) == bytes) {
      found |= (uint64_t)1 << b;
    } else {
      for (int i = 0; i < n; i++) m[i] = (JdvMinute){ .flags = JDV_MF_MISSING };
    }
  }
  return found;
}

// ------------------------------------------------------------ sessions

// Block 1 exists only while block 0 is full, so neither function looks for
// it otherwise (absent lookups are slow, see store_get_minutes).
int store_put_sessions(JdvStoreState *st, uint16_t day, const JdvSession *ses, int n) {
  int cap = JDV_SES_PER_BLOCK * JDV_SES_BLOCKS;
  if (n > cap) n = cap;
  const int full = JDV_SES_PER_BLOCK * (int)sizeof(JdvSession);
  uint32_t k0 = jdv_key(JDV_KIND_SES, day, 0), k1 = jdv_key(JDV_KIND_SES, day, 1);
  int old0 = may_have(st, JDV_KIND_SES, day) ? jdv_persist_read(k0, s_tmp, (int)sizeof(s_tmp)) : -1;
  int n0 = n < JDV_SES_PER_BLOCK ? n : JDV_SES_PER_BLOCK;
  if (n0 == 0) {
    if (old0 >= 0) jdv_persist_delete(k0);
  } else if (old0 != n0 * (int)sizeof(JdvSession) || memcmp(s_tmp, ses, (size_t)old0) != 0) {
    write_value(k0, ses, n0 * (int)sizeof(JdvSession));
  }
  if (n > JDV_SES_PER_BLOCK) {
    if (old0 == full) put_if_changed(k1, ses + JDV_SES_PER_BLOCK, (n - JDV_SES_PER_BLOCK) * (int)sizeof(JdvSession));
    else write_value(k1, ses + JDV_SES_PER_BLOCK, (n - JDV_SES_PER_BLOCK) * (int)sizeof(JdvSession));
  } else if (old0 == full) {
    jdv_persist_delete(k1);
  }
  if (n > 0) note_day(st, JDV_KIND_SES, day);
  return n;
}

int store_get_sessions(const JdvStoreState *st, uint16_t day, JdvSession *out, int max) {
  int got = 0;
  if (!may_have(st, JDV_KIND_SES, day)) return 0;
  for (int b = 0; b < JDV_SES_BLOCKS; b++) {
    int size = jdv_persist_read(jdv_key(JDV_KIND_SES, day, (uint8_t)b), s_tmp, (int)sizeof(s_tmp));
    int count = size > 0 ? size / (int)sizeof(JdvSession) : 0;
    for (int i = 0; i < count && got < max; i++) {
      memcpy(&out[got++], s_tmp + (size_t)i * sizeof(JdvSession), sizeof(JdvSession));
    }
    if (count < JDV_SES_PER_BLOCK) break;
  }
  return got;
}

// ------------------------------------------------------------ days

static JdvDay s_grp[JDV_DAYS_PER_BLOCK];

static uint16_t group_of(uint16_t day) { return (uint16_t)(day & ~(JDV_DAYS_PER_BLOCK - 1)); }

static bool group_may_exist(const JdvStoreState *st, uint16_t g) {
  return st->oldest[JDV_KIND_DAY] != JDV_NO_DAY && g + JDV_DAYS_PER_BLOCK - 1 >= st->oldest[JDV_KIND_DAY] &&
         g <= st->newest[JDV_KIND_DAY];
}

static bool read_group(const JdvStoreState *st, uint16_t g) {
  if (group_may_exist(st, g) && jdv_persist_read(jdv_key(JDV_KIND_DAY, g, 0), s_grp, (int)sizeof(s_grp)) == (int)sizeof(s_grp)) {
    return true;
  }
  memset(s_grp, 0, sizeof(s_grp));
  return false;
}

static bool slot_ok(uint16_t day) {
  const JdvDay *d = &s_grp[day % JDV_DAYS_PER_BLOCK];
  return d->algo_version != 0 && d->day_index == day;
}

void store_put_days(JdvStoreState *st, const JdvDay *days, int n, const JdvDayGroup *known) {
  int i = 0;
  while (i < n) {
    uint16_t g = group_of(days[i].day_index);
    bool mine = known && known->group == g;
    bool existed;
    if (mine) {
      existed = known->found;
      memcpy(s_grp, known->days, sizeof(s_grp));
    } else {
      existed = read_group(st, g);
    }
    for (; i < n && group_of(days[i].day_index) == g; i++) {
      s_grp[days[i].day_index % JDV_DAYS_PER_BLOCK] = days[i];
      note_day(st, JDV_KIND_DAY, days[i].day_index);
    }
    uint32_t key = jdv_key(JDV_KIND_DAY, g, 0);
    if (mine && existed) {
      if (memcmp(s_grp, known->days, sizeof(s_grp)) != 0) write_value(key, s_grp, (int)sizeof(s_grp));
    } else if (existed) {
      put_if_changed(key, s_grp, (int)sizeof(s_grp));
    } else {
      write_value(key, s_grp, (int)sizeof(s_grp));
    }
  }
}

bool store_get_day(const JdvStoreState *st, uint16_t day, JdvDay *out) {
  if (!read_group(st, group_of(day)) || !slot_ok(day)) return false;
  *out = s_grp[day % JDV_DAYS_PER_BLOCK];
  return true;
}

int store_get_days(const JdvStoreState *st, uint16_t from, uint16_t to, JdvDay *out, int max,
                   JdvDayGroup *last) {
  int n = 0;
  if (last) last->group = JDV_NO_DAY;
  for (int g = group_of(from); g <= (int)to && n < max; g += JDV_DAYS_PER_BLOCK) {
    bool found = read_group(st, (uint16_t)g);
    if (last && g == group_of(to)) {
      last->group = (uint16_t)g;
      last->found = found;
      memcpy(last->days, s_grp, sizeof(s_grp));
    }
    if (!found) continue;
    for (int k = 0; k < JDV_DAYS_PER_BLOCK && n < max; k++) {
      int day = g + k;
      if (day < from || day > to || !slot_ok((uint16_t)day)) continue;
      out[n++] = s_grp[k];
    }
  }
  return n;
}

// ------------------------------------------------------------ bitmaps

void store_put_bitmaps(JdvStoreState *st, uint16_t day, const JdvDayBitmaps *b) {
  if (may_have(st, JDV_KIND_BMP, day)) {
    put_if_changed(jdv_key(JDV_KIND_BMP, day, 0), b->sleep, JDV_BMP_BYTES);
    put_if_changed(jdv_key(JDV_KIND_BMP, day, 1), b->worn, JDV_BMP_BYTES);
  } else {
    write_value(jdv_key(JDV_KIND_BMP, day, 0), b->sleep, JDV_BMP_BYTES);
    write_value(jdv_key(JDV_KIND_BMP, day, 1), b->worn, JDV_BMP_BYTES);
  }
  note_day(st, JDV_KIND_BMP, day);
}

void store_write_bitmaps(JdvStoreState *st, uint16_t day, const JdvDayBitmaps *b, unsigned halves) {
  if (halves & JDV_BMP_SLEEP) write_value(jdv_key(JDV_KIND_BMP, day, 0), b->sleep, JDV_BMP_BYTES);
  if (halves & JDV_BMP_WORN) write_value(jdv_key(JDV_KIND_BMP, day, 1), b->worn, JDV_BMP_BYTES);
  note_day(st, JDV_KIND_BMP, day);
}

uint32_t store_hash(const void *p, int n) {
  const uint8_t *b = p;
  uint32_t h = 2166136261u;
  for (int i = 0; i < n; i++) h = (h ^ b[i]) * 16777619u;
  return h;
}

int store_get_minute_block(const JdvStoreState *st, uint16_t day, uint32_t day_start, int n_min,
                           int block, JdvMinute *out) {
  if (block < 0 || block >= store_min_blocks(n_min) || !may_have(st, JDV_KIND_MIN, day)) return 0;
  if (day_start + (uint32_t)(block * JDV_MIN_PER_BLOCK * 60) >= st->min_end) return 0;
  int n = store_block_len(block, n_min);
  int bytes = n * (int)sizeof(JdvMinute);
  return jdv_persist_read(jdv_key(JDV_KIND_MIN, day, (uint8_t)block), out, bytes) == bytes ? n : 0;
}

bool store_get_bitmaps(const JdvStoreState *st, uint16_t day, JdvDayBitmaps *b) {
  return may_have(st, JDV_KIND_BMP, day) &&
         jdv_persist_read(jdv_key(JDV_KIND_BMP, day, 0), b->sleep, JDV_BMP_BYTES) == JDV_BMP_BYTES &&
         jdv_persist_read(jdv_key(JDV_KIND_BMP, day, 1), b->worn, JDV_BMP_BYTES) == JDV_BMP_BYTES;
}

// ------------------------------------------------------------ state

void store_state_init(JdvStoreState *st, uint8_t source) {
  memset(st, 0, sizeof(*st));
  st->version = JDV_STORE_VERSION;
  st->source = source;
  for (int k = 0; k < 5; k++) st->oldest[k] = st->newest[k] = JDV_NO_DAY;
  st->hash_day = JDV_NO_DAY;
}

bool store_get_state(JdvStoreState *st, uint8_t source) {
  memset(st, 0, sizeof(*st));
  int n = jdv_persist_read(STATE_KEY, st, (int)sizeof(*st));
  if (n >= JDV_STORE_STATE_V1_SIZE && st->version == JDV_STORE_VERSION) {
    if (n < (int)sizeof(*st)) memset((uint8_t *)st + n, 0, sizeof(*st) - (size_t)n);
    if (n < (int)(offsetof(JdvStoreState, hash_day) + sizeof(st->hash_day))) st->hash_day = JDV_NO_DAY;
    return true;
  }
  store_state_init(st, source);
  return false;
}

// It changes with every build, and reading it back first is slow: the watch
// reads a value written before the one read last in ≈ 30 ms (D-100).
void store_put_state(const JdvStoreState *st) { write_value(STATE_KEY, st, (int)sizeof(*st)); }

// ------------------------------------------------------------ offset log

bool store_get_tz(JdvTzLog *z) {
  memset(z, 0, sizeof(*z));
  int n = jdv_persist_read(TZ_KEY, z, (int)sizeof(*z));
  if (n >= JDV_TZ_HEADER && z->n <= JDV_TZ_MAX &&
      n == JDV_TZ_HEADER + z->n * (int)sizeof(JdvTzEntry)) {
    return true;
  }
  memset(z, 0, sizeof(*z));
  return false;
}

// Written by every build (seen_at changes), without a compare (D-100).
void store_put_tz(const JdvTzLog *z) {
  write_value(TZ_KEY, z, JDV_TZ_HEADER + z->n * (int)sizeof(JdvTzEntry));
}

// ------------------------------------------------------------ pruning

static void delete_day(uint8_t kind, uint16_t day, JdvDayMinFn day_min) {
  int blocks = kind == JDV_KIND_MIN ? store_min_blocks(day_min ? day_min(day) : JDV_MIN_PER_DAY)
             : kind == JDV_KIND_SES ? JDV_SES_BLOCKS : 2;
  for (int b = 0; b < blocks; b++) jdv_persist_delete(jdv_key(kind, day, (uint8_t)b));
}

static const struct { uint8_t kind; int keep; } KEEP[] = {
  { JDV_KIND_MIN, JDV_KEEP_MIN },
  { JDV_KIND_SES, JDV_KEEP_SES },
  { JDV_KIND_BMP, JDV_KEEP_BMP },
  { JDV_KIND_DAY, JDV_KEEP_DAY },
};

int store_prune(JdvStoreState *st, uint16_t today, int max_days, JdvDayMinFn day_min) {
  int pruned = 0;
  for (unsigned i = 0; i < sizeof(KEEP) / sizeof(KEEP[0]); i++) {
    uint8_t kind = KEEP[i].kind;
    int limit = (int)today - KEEP[i].keep + 1;  // days < limit go
    if (kind == JDV_KIND_MIN && st->synced_day) {
      int synced = (int)today - JDV_KEEP_MIN_SYNCED + 1;
      if (synced > st->synced_day) synced = st->synced_day;
      if (synced > limit) limit = synced;
    }
    int d = st->oldest[kind];
    if (d == JDV_NO_DAY || d >= limit) continue;
    int done = 0;
    if (kind == JDV_KIND_DAY) {
      // Whole groups only: a group goes once its last day is past retention.
      d = group_of((uint16_t)d);
      while (d + JDV_DAYS_PER_BLOCK - 1 < limit && d <= st->newest[kind] && done < max_days) {
        jdv_persist_delete(jdv_key(JDV_KIND_DAY, (uint16_t)d, 0));
        d += JDV_DAYS_PER_BLOCK;
        done += JDV_DAYS_PER_BLOCK;
      }
    } else {
      while (d < limit && d <= st->newest[kind] && done < max_days) {
        delete_day(kind, (uint16_t)d, day_min);
        d++;
        done++;
      }
    }
    if (d > st->newest[kind]) st->oldest[kind] = st->newest[kind] = JDV_NO_DAY;
    else st->oldest[kind] = (uint16_t)d;
    pruned += done;
  }
  return pruned;
}

bool store_clear_step(JdvStoreState *st, uint8_t source, int max_days, JdvDayMinFn day_min) {
  bool left = false;
  for (unsigned i = 0; i < sizeof(KEEP) / sizeof(KEEP[0]); i++) {
    uint8_t kind = KEEP[i].kind;
    int d = st->oldest[kind], last = st->newest[kind];
    if (d == JDV_NO_DAY) continue;
    if (kind == JDV_KIND_DAY) {
      d = group_of((uint16_t)d);
      for (int k = 0; k < max_days && d <= last; k += JDV_DAYS_PER_BLOCK) {
        jdv_persist_delete(jdv_key(JDV_KIND_DAY, (uint16_t)d, 0));
        d += JDV_DAYS_PER_BLOCK;
      }
    } else {
      for (int k = 0; k < max_days && d <= last; k++) delete_day(kind, (uint16_t)d++, day_min);
    }
    if (d > last) {
      st->oldest[kind] = st->newest[kind] = JDV_NO_DAY;
    } else {
      st->oldest[kind] = (uint16_t)d;
      left = true;
    }
  }
  if (left) return false;
  jdv_persist_delete(STATE_KEY);
  store_state_init(st, source);
  return true;
}

int store_clear_days(const JdvStoreState *st) {
  int most = 0;
  for (unsigned i = 0; i < sizeof(KEEP) / sizeof(KEEP[0]); i++) {
    int d = st->oldest[KEEP[i].kind], last = st->newest[KEEP[i].kind];
    if (d != JDV_NO_DAY && last - d + 1 > most) most = last - d + 1;
  }
  return most;
}

// ------------------------------------------------------------ plan

bool jdv_check_cursor(JdvStoreState *st, uint32_t now, uint32_t yesterday_start) {
  if (st->min_end <= now + 60) return false;
  st->min_end = yesterday_start;
  return true;
}

void jdv_build_plan(const JdvStoreState *st, uint16_t today, uint16_t cursor_day,
                    int history_days, int backfill_days, JdvBuildPlan *p) {
  int t = today;
  int first = t - (history_days - 1);
  int src;
  if (st->min_end == 0) {
    src = t - (backfill_days - 1);
  } else {
    src = cursor_day < t ? cursor_day : t;  // re-read the whole day that holds the newest minute
  }
  if (src > t - 1) src = t - 1;  // always today and yesterday (D-10)
  if (src < first) src = first;
  int der = src < t - 7 ? src : t - 7;  // the timelines need the last 8 days' minutes
  if (der < first) der = first;
  if (first < 0) first = 0;
  if (src < 0) src = 0;
  if (der < 0) der = 0;
  int kmin = t - (JDV_KEEP_MIN - 1), kbmp = t - (JDV_KEEP_BMP - 1);
  p->first_day = (uint16_t)first;
  p->src_from = (uint16_t)src;
  p->derive_from = (uint16_t)der;
  p->keep_min_from = (uint16_t)(kmin < 0 ? 0 : kmin);
  p->keep_bmp_from = (uint16_t)(kbmp < 0 ? 0 : kbmp);
}
