// sync_pack.c: packs sync message payloads from the store (DESIGN.md §6).
// Overview, place in a launch and spec: sync_pack.h.
#include "sync_pack.h"

#include <string.h>

#define BUDGET 50  // store lookups per call (D-68): absent keys cost ~13 ms on the watch (S8b)

// Numbers go out little-endian, the low byte first (§6): 0x1234 is sent as
// 0x34, 0x12, and index.js's u16() puts them back together the same way.
// Writing byte by byte (v >> 8 shifts the high byte down) keeps the layout
// the same whatever the CPU and whatever padding a struct would have.
static void put16(uint8_t *p, uint16_t v) { p[0] = (uint8_t)v; p[1] = (uint8_t)(v >> 8); }

static void put32(uint8_t *p, uint32_t v) {
  for (int i = 0; i < 4; i++) p[i] = (uint8_t)(v >> (8 * i));
}

void jdv_settings_pack(uint8_t *buf, const JdvWireSettings *set) {
  buf[0] = set->flags;
  put16(buf + 1, set->zone_low);
  put16(buf + 3, set->zone_high);
  put16(buf + 5, set->wake_min);
}

bool jdv_settings_unpack(const uint8_t *buf, int len, JdvWireSettings *set) {
  if (len < JDV_SETTINGS_SIZE) return false;
  JdvWireSettings v = {
    .flags = (uint8_t)(buf[0] & 0x7f),
    .zone_low = (uint16_t)(buf[1] | buf[2] << 8),
    .zone_high = (uint16_t)(buf[3] | buf[4] << 8),
    .wake_min = (uint16_t)(buf[5] | buf[6] << 8),
  };
  if (v.zone_low < JDV_ZONE_MIN || v.zone_high > JDV_ZONE_MAX || v.zone_low >= v.zone_high ||
      v.wake_min >= 24 * 60) {
    return false;
  }
  *set = v;
  return true;
}

int jdv_sync_meta(uint8_t *buf, const JdvStoreState *st, uint16_t today, int16_t utc_offset_min,
                  uint32_t persist_max, uint16_t app_version, uint16_t app_patch,
                  const JdvWireSettings *set, const JdvTzLog *tz) {
  buf[0] = JDV_SYNC_PROTOCOL;
  buf[1] = JDV_ALGO_VERSION;
  buf[2] = JDV_STORE_VERSION;
  buf[3] = st->source;
  put16(buf + 4, today);
  put16(buf + 6, (uint16_t)utc_offset_min);
  put32(buf + 8, st->min_end);
  put32(buf + 12, persist_max);
  put16(buf + 16, app_version);
  jdv_settings_pack(buf + 18, set);
  put16(buf + 18 + JDV_SETTINGS_SIZE, app_patch);
  int len = JDV_META_SIZE;
  int n = tz->n <= JDV_TZ_MAX ? tz->n : 0;
  buf[len++] = (uint8_t)n;
  for (int i = 0; i < n; i++) {
    put32(buf + len, tz->e[i].at);
    buf[len + 4] = (uint8_t)tz->e[i].off_q;
    buf[len + 5] = tz->e[i].flags;
    len += 6;
  }
  return len;
}

void jdv_sync_begin(JdvSyncIter *it, uint16_t from, uint16_t today, const JdvTzLog *tz) {
  memset(it, 0, sizeof(*it));
  it->cmd = JDV_CMD_DAY;
  it->from = from > today ? 0 : from;
  it->today = today;
  it->tz = tz;
  it->day = -1;
  it->hold = JDV_NO_DAY;
}

// First and last day of a kind to send; false if there is none.
static bool range(const JdvSyncIter *it, const JdvStoreState *st, uint8_t kind, int *a, int *b) {
  if (st->oldest[kind] == JDV_NO_DAY) return false;
  *a = st->oldest[kind] > it->from ? st->oldest[kind] : it->from;
  *b = st->newest[kind] < it->today ? st->newest[kind] : it->today;
  return *a <= *b;
}

// Moves to the next command; returns false when everything is packed.
static void next_cmd(JdvSyncIter *it) {
  it->cmd = it->cmd == JDV_CMD_MIN ? JDV_CMD_DONE : (uint8_t)(it->cmd + 1);
  if (it->cmd == JDV_CMD_MIN && it->minutes_skipped) it->cmd = JDV_CMD_DONE;
  it->day = -1;
  it->block = 0;
}

// Each DAY group read is one lookup, so it reads no more groups than the
// budget has left (F-20). cap >= JDV_SYNC_MIN_CAP, so max >= 16 (F-21).
static int pack_days(JdvSyncIter *it, const JdvStoreState *st, uint8_t *buf, int cap,
                     int *budget) {
  int a, b;
  if (!range(it, st, JDV_KIND_DAY, &a, &b)) return 0;
  if (it->day < 0) it->day = a;
  int max = cap / (int)sizeof(JdvDay);
  if (it->day > b || *budget <= 0) return 0;
  int group = it->day - it->day % JDV_DAYS_PER_BLOCK;
  int to = group + *budget * JDV_DAYS_PER_BLOCK - 1;  // the last day of the last group it may read
  if (to > b) to = b;
  *budget -= (to - group) / JDV_DAYS_PER_BLOCK + 1;
  int n = store_get_days(st, (uint16_t)it->day, (uint16_t)to, (JdvDay *)buf, max, NULL);
  it->day = n == max ? ((JdvDay *)buf)[n - 1].day_index + 1 : to + 1;
  it->sent[0] = (uint16_t)(it->sent[0] + n);
  return n * (int)sizeof(JdvDay);
}

static int pack_bitmaps(JdvSyncIter *it, const JdvStoreState *st, uint8_t *buf, int cap,
                        int *budget) {
  int a, b, len = 0;
  if (!range(it, st, JDV_KIND_BMP, &a, &b)) return 0;
  if (it->day < 0) it->day = a;
  static JdvDayBitmaps bm;
  // Two lookups a day: the sleep bitmap, then the worn one (F-20).
  while (it->day <= b && len + JDV_BMP_REC <= cap && *budget >= 2) {
    *budget -= 2;
    int d = it->day++;
    if (!store_get_bitmaps(st, (uint16_t)d, &bm)) continue;
    bool worn = false;
    for (int i = 0; i < JDV_BMP_BYTES && !worn; i++) worn = bm.worn[i] != 0;
    if (!worn) continue;
    put16(buf + len, (uint16_t)d);
    memcpy(buf + len + 2, bm.sleep, JDV_BMP_BYTES);
    memcpy(buf + len + 2 + JDV_BMP_BYTES, bm.worn, JDV_BMP_BYTES);
    len += JDV_BMP_REC;
    it->sent[1]++;
  }
  return len;
}

static int pack_sessions(JdvSyncIter *it, const JdvStoreState *st, uint8_t *buf, int cap,
                         int *budget) {
  int a, b, len = 0;
  if (!range(it, st, JDV_KIND_SES, &a, &b)) return 0;
  if (it->day < 0) it->day = a;
  static JdvSession ses[JDV_SES_PER_BLOCK * JDV_SES_BLOCKS];
  // One lookup a day, two when block 0 is full (block 1 is then looked up too, F-20).
  while (it->day <= b && *budget >= 2) {
    int n = store_get_sessions(st, (uint16_t)it->day, ses, (int)(sizeof(ses) / sizeof(ses[0])));
    *budget -= n >= JDV_SES_PER_BLOCK ? 2 : 1;
    int need = 3 + n * (int)sizeof(JdvSession);
    if (n > 0 && len + need > cap) break;  // this day goes in the next message
    if (n > 0) {
      put16(buf + len, (uint16_t)it->day);
      buf[len + 2] = (uint8_t)n;
      memcpy(buf + len + 3, ses, (size_t)n * sizeof(JdvSession));
      len += need;
      it->sent[2]++;
    }
    it->day++;
  }
  return len;
}

static int pack_minutes(JdvSyncIter *it, const JdvStoreState *st, uint8_t *buf, int cap,
                        int *budget) {
  int a, b, len = 0;
  if (!range(it, st, JDV_KIND_MIN, &a, &b)) return 0;
  if (it->day < 0) { it->day = a; it->block = 0; }
  const int rec_max = 4 + JDV_MIN_PER_BLOCK * (int)sizeof(JdvMinute);
  while (it->day <= b && len + rec_max <= cap && *budget > 0) {
    uint32_t day_start = tz_day_start(it->tz, (uint16_t)it->day);
    int n_min = tz_day_min(it->tz, (uint16_t)it->day);
    (*budget)--;
    int n = store_get_minute_block(st, (uint16_t)it->day, day_start, n_min, it->block,
                                   (JdvMinute *)(buf + len + 4));
    if (n > 0) {
      put16(buf + len, (uint16_t)it->day);
      buf[len + 2] = (uint8_t)it->block;
      buf[len + 3] = (uint8_t)n;
      len += 4 + n * (int)sizeof(JdvMinute);
      it->sent[3]++;
    }
    if (++it->block >= store_min_blocks(n_min)) { it->block = 0; it->day++; }
  }
  return len;
}

int jdv_sync_next(JdvSyncIter *it, const JdvStoreState *st, uint8_t *buf, int cap, int *len) {
  int budget = BUDGET;
  *len = 0;
  if (cap < JDV_SYNC_MIN_CAP) return 0;  // could not hold a bitmap record (F-21)
  while (it->cmd != 0) {
    int cmd = it->cmd;
    int n = 0;
    bool more = true;  // does this command have anything left?
    int a, b;
    switch (cmd) {
      case JDV_CMD_DAY:
        n = pack_days(it, st, buf, cap, &budget);
        more = range(it, st, JDV_KIND_DAY, &a, &b) && it->day <= b;
        break;
      case JDV_CMD_BMP:
        n = pack_bitmaps(it, st, buf, cap, &budget);
        more = range(it, st, JDV_KIND_BMP, &a, &b) && it->day <= b;
        break;
      case JDV_CMD_SES:
        n = pack_sessions(it, st, buf, cap, &budget);
        more = range(it, st, JDV_KIND_SES, &a, &b) && it->day <= b;
        break;
      case JDV_CMD_MIN:
        n = pack_minutes(it, st, buf, cap, &budget);
        more = range(it, st, JDV_KIND_MIN, &a, &b) && it->day <= b;
        break;
      default:  // DONE
        for (int i = 0; i < 4; i++) put16(buf + 2 * i, it->sent[i]);
        *len = 8;
        it->cmd = 0;
        return JDV_CMD_DONE;
    }
    if (!more) next_cmd(it);
    if (n > 0) {
      *len = n;
      return cmd;
    }
    // Nothing packed, and the command has more: its next step needs more
    // lookups than the budget has left. (Checking budget <= 0 would spin
    // when 1 is left and a bitmap day needs 2.)
    if (more) return JDV_SYNC_AGAIN;
  }
  return 0;
}

void jdv_sync_skip_minutes(JdvSyncIter *it) {
  it->minutes_skipped = true;
  if (it->cmd == JDV_CMD_MIN) next_cmd(it);
}

uint16_t jdv_sync_cursor(const JdvSyncIter *it) {
  uint16_t c = it->today > 0 ? (uint16_t)(it->today - 1) : 0;
  if (it->minutes_skipped) c = it->from;
  if (it->hold < c) c = it->hold;
  return c;
}
