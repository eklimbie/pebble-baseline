// Host unit tests for sync_pack.c (DESIGN.md §6) over an in-memory persist.
// Run: make -C test
// ./build/test_sync dump.json also writes the messages of one full sync for
// test_pkjs.js, which feeds them to the phone side.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "sync_pack.h"

static int failures, checks;

#define CHECK(cond)                                                       \
  do {                                                                    \
    checks++;                                                             \
    if (!(cond)) { failures++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); } \
  } while (0)
#define CHECK_EQ(a, b)                                                    \
  do {                                                                    \
    long _a = (long)(a), _b = (long)(b);                                  \
    checks++;                                                             \
    if (_a != _b) { failures++; printf("FAIL %s:%d: %s == %ld, expected %ld\n", __FILE__, __LINE__, #a, _a, _b); } \
  } while (0)

// ------------------------------------------------------------ fake persist

#define FAKE_MAX 4096

static struct { uint32_t key; int size; uint8_t data[256]; bool used; } s_kv[FAKE_MAX];
static int s_reads;

static int find(uint32_t key) {
  for (int i = 0; i < FAKE_MAX; i++) if (s_kv[i].used && s_kv[i].key == key) return i;
  return -1;
}

int jdv_persist_read(uint32_t key, void *buf, int size) {
  s_reads++;
  int i = find(key);
  if (i < 0) return -1;
  int n = s_kv[i].size < size ? s_kv[i].size : size;
  memcpy(buf, s_kv[i].data, (size_t)n);
  return n;
}

int jdv_persist_write(uint32_t key, const void *buf, int size) {
  if (size > 256) return -1;
  int i = find(key);
  if (i < 0) for (i = 0; i < FAKE_MAX && s_kv[i].used; i++) {}
  if (i >= FAKE_MAX) return -1;
  s_kv[i].used = true;
  s_kv[i].key = key;
  s_kv[i].size = size;
  memcpy(s_kv[i].data, buf, (size_t)size);
  return size;
}

void jdv_persist_delete(uint32_t key) {
  int i = find(key);
  if (i >= 0) s_kv[i].used = false;
}

// ------------------------------------------------------------ a store to sync

#define TODAY 2533      // 8 December 2026
#define T0 1796684400u  // today's start: local midnight at UTC+1
#define FIRST (TODAY - 99)
#define SPRING (TODAY - 30)  // a 23-hour day (DST starts at 01:00 UTC)
#define AUTUMN (TODAY - 10)  // a 25-hour day (DST ends at 01:00 UTC)

static JdvStoreState st;
static JdvTzLog s_tz;  // UTC+1, +2 from SPRING to AUTUMN (the dump sends it to test_pkjs.js)

static void make_log(void) {
  memset(&s_tz, 0, sizeof(s_tz));
  s_tz.seen_at = T0 + 600 * 60;
  s_tz.n = 3;
  s_tz.e[0] = (JdvTzEntry){ .at = 0, .off_q = 4, .flags = JDV_TZF_EXACT };
  s_tz.e[1] = (JdvTzEntry){ .at = jdv_local_midnight(SPRING) + 3600, .off_q = 8, .flags = JDV_TZF_EXACT };
  s_tz.e[2] = (JdvTzEntry){ .at = jdv_local_midnight(AUTUMN) + 3600, .off_q = 4, .flags = JDV_TZF_EXACT };
}

static int day_min(int d) { return tz_day_min(&s_tz, (uint16_t)d); }

static int ses_count(int d) { return d % 7 == 0 ? 0 : d % 7 == 1 ? 30 : d % 3; }
static bool has_bmp(int d) { return d > TODAY - 30 && d % 5 != 0; }  // stored, worn
static bool bmp_unworn(int d) { return d > TODAY - 30 && d % 5 == 0; }  // stored, no wear
static bool s_gap;  // the watch was off for 10 days (no minutes, as after the crash)
static bool has_min(int d) { return d > TODAY - 45 && !(s_gap && d >= TODAY - 20 && d <= TODAY - 11); }
static bool block_empty(int d, int b) { return b < 8 || (d + b) % 11 == 0; }

static void fill_store(void) {
  memset(s_kv, 0, sizeof(s_kv));
  make_log();
  store_state_init(&st, 2);
  static JdvMinute mins[JDV_MAX_DAY_MIN];
  for (int d = FIRST; d <= TODAY; d++) {
    JdvDay day = { .day_index = (uint16_t)d, .algo_version = 1, .flags = 1, .steps = (uint32_t)d * 3,
                   .utc_offset_q = 4, .sleep_start = -90, .sri_7d = JDV_SRI_NONE };
    store_put_days(&st, &day, 1, NULL);
    JdvSession ses[30];
    for (int i = 0; i < ses_count(d); i++)
      ses[i] = (JdvSession){ .type = 4, .start = (uint32_t)d * 100 + (uint32_t)i, .end = (uint32_t)d };
    if (d > TODAY - 90) store_put_sessions(&st, (uint16_t)d, ses, ses_count(d));
    if (has_bmp(d) || bmp_unworn(d)) {
      JdvDayBitmaps b;
      memset(b.sleep, d & 0xFF, sizeof(b.sleep));
      memset(b.worn, has_bmp(d) ? 0x0F : 0, sizeof(b.worn));
      store_put_bitmaps(&st, (uint16_t)d, &b);
    }
    if (has_min(d)) {
      for (int i = 0; i < day_min(d); i++) {
        int b = i / JDV_MIN_PER_BLOCK;
        mins[i] = block_empty(d, b) ? (JdvMinute){ .flags = JDV_MF_MISSING }
                                    : (JdvMinute){ .steps = (uint8_t)d, .vmc = (uint16_t)i };
      }
      store_put_minutes(&st, (uint16_t)d, day_min(d), mins, 0, 0);
    }
  }
  st.min_end = T0 + 600 * 60;  // ingested up to 10:00 today
  store_put_state(&st);
}

// ------------------------------------------------------------ decoding

static int u16(const uint8_t *p) { return p[0] | p[1] << 8; }

typedef struct {
  int days[TODAY + 1], bmps[TODAY + 1], ses[TODAY + 1], blocks[TODAY + 1][JDV_MAX_MIN_BLOCKS];
  int msgs[16], done_counts[4], again, max_reads, max_len, n_msgs;
  bool done, order_ok;
} Seen;

static uint8_t s_buf[8200];
static FILE *s_dump;

static void dump(int cmd, const uint8_t *buf, int len) {
  if (!s_dump) return;
  fprintf(s_dump, "%s\n  {\"cmd\": %d, \"data\": [", ftell(s_dump) > 2 ? "," : "", cmd);
  for (int i = 0; i < len; i++) fprintf(s_dump, "%s%d", i ? "," : "", buf[i]);
  fprintf(s_dump, "]}");
}

// Runs a sync from `from`; skip_after: skip minutes after this many MIN messages (-1 = never).
static void run(Seen *s, uint16_t from, int cap, int skip_after, JdvSyncIter *it) {
  memset(s, 0, sizeof(*s));
  s->order_ok = true;
  jdv_sync_begin(it, from, TODAY, &s_tz);
  int last_cmd = 0, mins_msgs = 0;
  for (int guard = 0; guard < 100000; guard++) {
    int len = -1;
    s_reads = 0;
    int cmd = jdv_sync_next(it, &st, s_buf, cap, &len);
    if (s_reads > s->max_reads) s->max_reads = s_reads;
    if (cmd == JDV_SYNC_AGAIN) { s->again++; continue; }
    if (cmd == 0) break;
    if (cmd < last_cmd) s->order_ok = false;
    last_cmd = cmd;
    s->msgs[cmd]++;
    s->n_msgs++;
    if (len > s->max_len) s->max_len = len;
    dump(cmd, s_buf, len);
    int i = 0;
    switch (cmd) {
      case JDV_CMD_DAY:
        CHECK_EQ(len % 32, 0);
        for (; i < len; i += 32) {
          int d = u16(s_buf + i);
          s->days[d]++;
          CHECK_EQ(s_buf[i + 4] | s_buf[i + 5] << 8 | s_buf[i + 6] << 16, d * 3);
        }
        break;
      case JDV_CMD_BMP:
        CHECK_EQ(len % JDV_BMP_REC, 0);
        for (; i < len; i += JDV_BMP_REC) {
          int d = u16(s_buf + i);
          s->bmps[d]++;
          CHECK_EQ(s_buf[i + 2], d & 0xFF);
          CHECK_EQ(s_buf[i + 2 + JDV_BMP_BYTES], 0x0F);
        }
        break;
      case JDV_CMD_SES:
        while (i < len) {
          int d = u16(s_buf + i), n = s_buf[i + 2];
          s->ses[d]++;
          CHECK_EQ(n, ses_count(d));
          CHECK_EQ(u16(s_buf + i + 3 + (n - 1) * 10 + 2), (d * 100 + n - 1) & 0xFFFF);
          i += 3 + n * 10;
        }
        CHECK_EQ(i, len);
        break;
      case JDV_CMD_MIN:
        while (i < len) {
          int d = u16(s_buf + i), b = s_buf[i + 2], n = s_buf[i + 3];
          s->blocks[d][b]++;
          CHECK_EQ(n, store_block_len(b, day_min(d)));  // 12 in the last block of 24 h
          CHECK_EQ(s_buf[i + 4], d & 0xFF);
          CHECK_EQ(u16(s_buf + i + 5), b * JDV_MIN_PER_BLOCK);
          i += 4 + n * 6;
        }
        CHECK_EQ(i, len);
        if (++mins_msgs == skip_after) jdv_sync_skip_minutes(it);
        break;
      case JDV_CMD_DONE:
        CHECK_EQ(len, 8);
        for (int k = 0; k < 4; k++) s->done_counts[k] = u16(s_buf + 2 * k);
        s->done = true;
        break;
      default:
        CHECK(false);
    }
  }
}

// Every record from `from` on arrives exactly once; nothing before it.
static void check_complete(const Seen *s, int from, bool minutes) {
  int days = 0, bmps = 0, ses = 0, blocks = 0;
  bool once = true, none_before = true;
  for (int d = FIRST; d <= TODAY; d++) {
    bool want = d >= from;
    if (s->days[d] != (want ? 1 : 0)) (want ? (once = false) : (none_before = false));
    days += s->days[d];
    int wb = want && has_bmp(d);
    if (s->bmps[d] != wb) once = false;
    bmps += s->bmps[d];
    int ws = want && d > TODAY - 90 && ses_count(d) > 0;
    if (s->ses[d] != ws) once = false;
    ses += s->ses[d];
    for (int b = 0; b < JDV_MAX_MIN_BLOCKS; b++) {
      // Ingested up to 10:00 today: blocks from 09:48 (14) on are not read today.
      int wm = minutes && want && has_min(d) && b < store_min_blocks(day_min(d)) &&
               !block_empty(d, b) && (d < TODAY || b <= 14);
      if (s->blocks[d][b] != wm) once = false;
      blocks += s->blocks[d][b];
    }
  }
  CHECK(once);
  CHECK(none_before);
  CHECK(s->done);
  CHECK(s->order_ok);
  CHECK_EQ(s->done_counts[0], days);
  CHECK_EQ(s->done_counts[1], bmps);
  CHECK_EQ(s->done_counts[2], ses);
  CHECK_EQ(s->done_counts[3], blocks);
  CHECK_EQ(s->msgs[JDV_CMD_DONE], 1);
}

static Seen seen;

// The settings the dump sends (test_pkjs.js checks them).
static const JdvWireSettings SET = {
  .flags = JDV_SET_TRENDS_ONLY | JDV_SET_AGE60 | JDV_SET_WAKE_ON, .zone_low = 6500,
  .zone_high = 7500, .wake_min = 4 * 60 + 30,
};

static void test_settings(void) {
  uint8_t b[JDV_SETTINGS_SIZE];
  jdv_settings_pack(b, &SET);
  CHECK_EQ(b[0], 0x49);
  CHECK_EQ(u16(b + 1), 6500);
  CHECK_EQ(u16(b + 3), 7500);
  CHECK_EQ(u16(b + 5), 270);
  JdvWireSettings v = { 0 };
  CHECK(jdv_settings_unpack(b, JDV_SETTINGS_SIZE, &v));
  CHECK_EQ(v.flags, SET.flags);
  CHECK_EQ(v.zone_low, SET.zone_low);
  CHECK_EQ(v.zone_high, SET.zone_high);
  CHECK_EQ(v.wake_min, SET.wake_min);
  CHECK(!jdv_settings_unpack(b, JDV_SETTINGS_SIZE - 1, &v));  // short
  // Out of range: nothing changes.
  static const JdvWireSettings bad[] = {
    { 0, 900, 8000, 240 },     // zone below the minimum
    { 0, 7000, 30100, 240 },   // above the maximum
    { 0, 8000, 8000, 240 },    // empty zone
    { 0, 7000, 8000, 1440 },   // no such minute
  };
  for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {
    JdvWireSettings w = SET;
    jdv_settings_pack(b, &bad[i]);
    CHECK(!jdv_settings_unpack(b, JDV_SETTINGS_SIZE, &w));
    CHECK_EQ(w.zone_low, SET.zone_low);
  }
  jdv_settings_pack(b, &SET);
  b[0] |= 0x80;  // the unused top bit is dropped
  CHECK(jdv_settings_unpack(b, JDV_SETTINGS_SIZE, &v));
  CHECK_EQ(v.flags, SET.flags);
}

static void test_meta(void) {
  uint8_t m[JDV_META_MAX];
  CHECK_EQ(jdv_sync_meta(m, &st, TODAY, -300, 1048576, 0x0102, 3, &SET, &s_tz), JDV_META_SIZE + 1 + 3 * 6);
  CHECK_EQ(JDV_META_SIZE, 27);
  CHECK_EQ(JDV_META_MAX, 274);
  // The offset log after the settings (D-111): count, then (u32 at, i8 offset, u8 flags).
  CHECK_EQ(m[27], 3);
  CHECK_EQ(u16(m + 28) | (u16(m + 30) << 16), 0);
  CHECK_EQ(m[32], 4);
  CHECK_EQ(m[33], JDV_TZF_EXACT);
  CHECK_EQ((uint32_t)(u16(m + 40) | (u16(m + 42) << 16)), jdv_local_midnight(AUTUMN) + 3600);
  CHECK_EQ(m[44], 4);
  JdvTzLog west = s_tz;
  west.e[2].off_q = -20;  // a trip west: negative offsets
  west.e[2].flags = 0;
  jdv_sync_meta(m, &st, TODAY, -300, 1048576, 0x0102, 3, &SET, &west);
  CHECK_EQ((int8_t)m[44], -20);
  CHECK_EQ(m[45], 0);
  JdvTzLog full = s_tz;
  full.n = JDV_TZ_MAX;
  CHECK_EQ(jdv_sync_meta(m, &st, TODAY, -300, 1048576, 0x0102, 3, &SET, &full), JDV_META_MAX);
  full.n = JDV_TZ_MAX + 1;  // not a log: sent as none
  CHECK_EQ(jdv_sync_meta(m, &st, TODAY, -300, 1048576, 0x0102, 3, &SET, &full), JDV_META_SIZE + 1);
  CHECK_EQ(m[27], 0);
  jdv_sync_meta(m, &st, TODAY, -300, 1048576, 0x0102, 3, &SET, &s_tz);
  CHECK_EQ(m[0], JDV_SYNC_PROTOCOL);
  CHECK_EQ(m[3], 2);
  CHECK_EQ(u16(m + 4), TODAY);
  CHECK_EQ((int16_t)u16(m + 6), -300);
  CHECK_EQ(u16(m + 8) | (u16(m + 10) << 16), T0 + 600 * 60);
  CHECK_EQ(u16(m + 14), 16);
  CHECK_EQ(u16(m + 16), 0x0102);
  CHECK_EQ(m[18], SET.flags);
  CHECK_EQ(u16(m + 19), 6500);
  CHECK_EQ(u16(m + 21), 7500);
  CHECK_EQ(u16(m + 23), 270);
  CHECK_EQ(u16(m + 25), 3);  // the app's patch, after the settings (F-23)
  // 11.19.6 must work (F-23): major and minor share one u16.
  jdv_sync_meta(m, &st, TODAY, -300, 1048576, 11 << 8 | 19, 6, &SET, &s_tz);
  CHECK_EQ(m[16], 19);
  CHECK_EQ(m[17], 11);
  CHECK_EQ(u16(m + 25), 6);
}

static void test_full(int cap) {
  JdvSyncIter it;
  run(&seen, 0, cap, -1, &it);
  check_complete(&seen, FIRST, true);
  CHECK(seen.max_len <= cap);
  CHECK(seen.max_reads <= 50);  // D-68
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 1);
  printf("  cap %4d: %3d messages (%d DAY, %d BMP, %d SES, %d MIN), %d AGAIN, max %d reads, max %d B\n",
         cap, seen.n_msgs, seen.msgs[JDV_CMD_DAY], seen.msgs[JDV_CMD_BMP], seen.msgs[JDV_CMD_SES],
         seen.msgs[JDV_CMD_MIN], seen.again, seen.max_reads, seen.max_len);
}

// The phone has everything before yesterday: yesterday and today again.
static void test_incremental(void) {
  JdvSyncIter it;
  run(&seen, TODAY - 1, 8170, -1, &it);
  check_complete(&seen, TODAY - 1, true);
  CHECK_EQ(seen.done_counts[0], 2);
  CHECK_EQ(seen.again, 0);
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 1);
}

// The phone is full: no more minute blocks and the cursor stays.
static void test_skip_minutes(void) {
  JdvSyncIter it;
  run(&seen, TODAY - 20, 8170, 1, &it);
  CHECK_EQ(seen.msgs[JDV_CMD_MIN], 1);
  CHECK(seen.done);
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 20);
  // Skipped before any minutes: none at all.
  jdv_sync_begin(&it, 0, TODAY, &s_tz);
  jdv_sync_skip_minutes(&it);
  int len, cmd, mins = 0;
  while ((cmd = jdv_sync_next(&it, &st, s_buf, 8170, &len)) != 0) mins += cmd == JDV_CMD_MIN;
  CHECK_EQ(mins, 0);
}

// Fixture 12 (F-15, F-21). A cursor after today is not believed (a phone
// bug, or data from another watch): everything is sent again, and the
// cursor afterwards is yesterday. A buffer too small for a bitmap record
// packs nothing and reads nothing.
static void test_bad_input(void) {
  JdvSyncIter it;
  jdv_sync_begin(&it, TODAY + 5, TODAY, &s_tz);
  CHECK_EQ(it.from, 0);
  run(&seen, TODAY + 5, 8170, -1, &it);
  check_complete(&seen, FIRST, true);
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 1);

  jdv_sync_begin(&it, 0, TODAY, &s_tz);
  int len = -1;
  s_reads = 0;
  CHECK_EQ(jdv_sync_next(&it, &st, s_buf, 16, &len), 0);
  CHECK_EQ(len, 0);
  CHECK_EQ(s_reads, 0);
  CHECK_EQ(jdv_sync_next(&it, &st, s_buf, JDV_SYNC_MIN_CAP - 1, &len), 0);
  CHECK_EQ(jdv_sync_next(&it, &st, s_buf, JDV_SYNC_MIN_CAP, &len), JDV_CMD_DAY);
  CHECK_EQ(len, 16 * 32);
}

// A day the build could not store (F-01): the cursor stays at or before it,
// so the next sync sends it and every day after it.
static void test_hold(void) {
  JdvSyncIter it;
  jdv_sync_begin(&it, TODAY - 1, TODAY, &s_tz);
  CHECK_EQ(it.hold, JDV_NO_DAY);
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 1);
  it.hold = TODAY - 5;  // before the phone's cursor too
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 5);
  it.hold = TODAY;      // today is sent again anyway
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 1);
  jdv_sync_skip_minutes(&it);
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 1);
  it.hold = TODAY - 3;
  CHECK_EQ(jdv_sync_cursor(&it), TODAY - 3);
}

// Ten days without minutes inside the stored range: the lookup budget runs
// out and the caller is asked to call again; nothing is lost.
static void test_gap(void) {
  s_gap = true;
  fill_store();
  JdvSyncIter it;
  run(&seen, 0, 8170, -1, &it);
  check_complete(&seen, FIRST, true);
  CHECK(seen.again > 0);
  CHECK(seen.max_reads <= 50);  // D-68
  CHECK_EQ(seen.blocks[TODAY - 15][20], 0);
  printf("  gap: %d messages, %d AGAIN, max %d reads\n", seen.n_msgs, seen.again, seen.max_reads);
  s_gap = false;
  fill_store();
}

// The 23- and 25-hour days (D-111, D-113): 33 and 36 minute blocks, every
// one sent, the last of each shorter.
static void test_dst_days(void) {
  CHECK_EQ(day_min(SPRING), 1380);
  CHECK_EQ(day_min(AUTUMN), 1500);
  CHECK_EQ(tz_day_start(&s_tz, TODAY), T0);
  JdvSyncIter it;
  run(&seen, 0, 8170, -1, &it);
  check_complete(&seen, FIRST, true);
  CHECK_EQ(seen.blocks[AUTUMN][35], !block_empty(AUTUMN, 35));
  CHECK_EQ(seen.blocks[SPRING][33], 0);
  int n = 0;
  for (int b = 0; b < JDV_MAX_MIN_BLOCKS; b++) n += seen.blocks[AUTUMN][b];
  int want = 0;
  for (int b = 0; b < 36; b++) want += !block_empty(AUTUMN, b);
  CHECK_EQ(n, want);
}

// An empty store: DONE straight away.
static void test_empty(void) {
  memset(s_kv, 0, sizeof(s_kv));
  JdvStoreState empty;
  store_state_init(&empty, 2);
  JdvSyncIter it;
  jdv_sync_begin(&it, 0, TODAY, &s_tz);
  int len;
  CHECK_EQ(jdv_sync_next(&it, &empty, s_buf, 8170, &len), JDV_CMD_DONE);
  CHECK_EQ(jdv_sync_next(&it, &empty, s_buf, 8170, &len), 0);
}

int main(int argc, char **argv) {
  fill_store();
  test_settings();
  test_meta();
  test_full(8170);
  test_full(600);
  test_full(JDV_SYNC_MIN_CAP);
  test_incremental();
  test_skip_minutes();
  test_hold();
  test_bad_input();
  test_gap();
  test_dst_days();
  if (argc > 1) {
    s_dump = fopen(argv[1], "w");
    if (s_dump) {
      uint8_t m[JDV_META_MAX];
      int n = jdv_sync_meta(m, &st, TODAY, 60, 1048576, 11 << 8 | 19, 6, &SET, &s_tz);  // app 11.19.6
      fprintf(s_dump, "[");
      dump(JDV_CMD_META, m, n);
      JdvSyncIter it;
      run(&seen, 0, 2000, -1, &it);
      fprintf(s_dump, "\n]\n");
      fclose(s_dump);
      s_dump = NULL;
    }
  }
  test_empty();
  printf("sync: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
