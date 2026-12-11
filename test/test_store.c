// Host unit tests for store.c (DESIGN.md §5, M1) over an in-memory persist.
// Run: make -C test
#include <stdio.h>
#include <stdlib.h>
#include <stddef.h>
#include <string.h>

#include "store.h"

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

#define DAY_S 86400u     // the tests' days are 24 h unless they say otherwise
#define BLOCKS_24H 35    // store_min_blocks(JDV_MIN_PER_DAY)

// The day that holds the newest minute ingested, for 24-hour days from
// today's start t0 (model.c asks tz.c).
static uint16_t cursor_day(const JdvStoreState *st, uint16_t today, uint32_t t0) {
  if (st->min_end == 0) return today;
  int64_t back = (int64_t)st->min_end - 1 - (int64_t)t0;
  int64_t days = back >= 0 ? back / 86400 : -((-back + 86399) / 86400);
  return (uint16_t)(today + days);
}

// ------------------------------------------------------------ fake persist

#define FAKE_MAX 8192

static struct { uint32_t key; int size; uint8_t data[256]; bool used; } s_kv[FAKE_MAX];
static int s_writes, s_deletes, s_absent, s_reads;
static int s_fail_after = -1;  // writes the fake still takes before every write fails; -1 = never

static int find(uint32_t key) {
  for (int i = 0; i < FAKE_MAX; i++) if (s_kv[i].used && s_kv[i].key == key) return i;
  return -1;
}

int jdv_persist_read(uint32_t key, void *buf, int size) {
  s_reads++;
  int i = find(key);
  if (i < 0) { s_absent++; return -1; }
  int n = s_kv[i].size < size ? s_kv[i].size : size;
  memcpy(buf, s_kv[i].data, (size_t)n);
  return n;
}

int jdv_persist_write(uint32_t key, const void *buf, int size) {
  if (size > 256) return -1;
  if (s_fail_after == 0) return -6;  // E_OUT_OF_STORAGE (pebble.h:3324)
  if (s_fail_after > 0) s_fail_after--;
  int i = find(key);
  if (i < 0) for (i = 0; i < FAKE_MAX && s_kv[i].used; i++) {}
  if (i >= FAKE_MAX) return -1;
  s_kv[i].used = true;
  s_kv[i].key = key;
  s_kv[i].size = size;
  memcpy(s_kv[i].data, buf, (size_t)size);
  s_writes++;
  return size;
}

void jdv_persist_delete(uint32_t key) {
  int i = find(key);
  if (i >= 0) { s_kv[i].used = false; s_deletes++; }
}

static int count_kind(uint8_t kind) {
  int n = 0;
  for (int i = 0; i < FAKE_MAX; i++) if (s_kv[i].used && (s_kv[i].key >> 24) == kind) n++;
  return n;
}

static void wipe(void) {
  memset(s_kv, 0, sizeof(s_kv));
  s_writes = s_deletes = s_absent = 0;
  s_fail_after = -1;
}

// ------------------------------------------------------------ tests

static JdvMinute mins[JDV_MAX_DAY_MIN], back[JDV_MAX_DAY_MIN];

static void test_keys(void) {
  CHECK_EQ(jdv_key(JDV_KIND_MIN, 2533, 34), 0x0109E522);
  CHECK_EQ(jdv_key(JDV_KIND_STATE, 0, 0), 0x11000000);
  CHECK_EQ(sizeof(JdvMinute) * JDV_MIN_PER_BLOCK, 252);
  CHECK_EQ(store_min_blocks(JDV_MIN_PER_DAY), BLOCKS_24H);
  CHECK_EQ(store_min_blocks(1380), 33);
  CHECK_EQ(store_min_blocks(1500), 36);
  CHECK_EQ(store_min_blocks(JDV_MAX_DAY_MIN), JDV_MAX_MIN_BLOCKS);
  CHECK(JDV_MAX_MIN_BLOCKS <= 64);  // the present mask is a u64
  CHECK_EQ(store_min_blocks(0), 0);
  CHECK_EQ(store_block_len(34, JDV_MIN_PER_DAY), 12);
  CHECK_EQ(store_block_len(35, 1500), 30);
  CHECK_EQ(store_block_len(32, 1380), 36);
  CHECK_EQ(store_block_len(33, 1380), 0);
  CHECK_EQ(sizeof(JdvSession) * JDV_SES_PER_BLOCK, 250);
  CHECK_EQ(sizeof(JdvDay) * JDV_DAYS_PER_BLOCK, 256);
  CHECK_EQ(sizeof(JdvStoreState), 46);
  CHECK_EQ(offsetof(JdvStoreState, last_sync), JDV_STORE_STATE_V1_SIZE);
  CHECK_EQ(offsetof(JdvStoreState, hash_day), 32);
}

#define D100 1000000000u  // day 100's local midnight in these tests

static void test_minutes(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  CHECK_EQ(store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back), 0);
  CHECK(back[0].flags & JDV_MF_MISSING);
  CHECK(back[1439].flags & JDV_MF_MISSING);

  // Data from 08:00 to 20:00 only, minute 600 invalid.
  for (int i = 0; i < JDV_MIN_PER_DAY; i++) {
    mins[i] = (i >= 480 && i < 1200)
                  ? (JdvMinute){ .steps = (uint8_t)(i % 200), .vmc = (uint16_t)i, .hr_bpm = 60,
                                 .orientation = 7, .flags = 0 }
                  : (JdvMinute){ .flags = JDV_MF_MISSING };
  }
  mins[600].flags = JDV_MF_INVALID;
  int w = store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, 0, 0);
  // Blocks 11 (462–503) to 28 (1176–1217) hold data: 18 values.
  CHECK_EQ(w, 18);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 18);
  CHECK_EQ(st.oldest[JDV_KIND_MIN], 100);
  CHECK_EQ(st.newest[JDV_KIND_MIN], 100);
  CHECK_EQ(store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back), 0);  // min_end 0: nothing ingested yet
  st.min_end = D100 + DAY_S;
  uint64_t mask = store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back);
  CHECK_EQ(mask, ((1ull << 29) - 1) & ~((1ull << 11) - 1));
  CHECK(memcmp(mins, back, sizeof(mins)) == 0);

  // Same content: nothing rewritten.
  s_writes = 0;
  CHECK_EQ(store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, mask, 0), 0);
  CHECK_EQ(s_writes, 0);

  // One minute changes: one block rewritten. The last block (12 minutes) too.
  mins[700].steps = 99;
  mins[1435] = (JdvMinute){ .steps = 3 };
  CHECK_EQ(store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, mask, 0), 2);
  mask = store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back);
  CHECK_EQ(back[700].steps, 99);
  CHECK_EQ(back[1435].steps, 3);
  CHECK(back[1434].flags & JDV_MF_MISSING);
  CHECK(mask >> 34 & 1);

  // A block that becomes all missing is deleted.
  mins[1435] = (JdvMinute){ .flags = JDV_MF_MISSING };
  s_deletes = 0;
  CHECK_EQ(store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, mask, 0), 1);
  CHECK_EQ(s_deletes, 1);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 18);

  // Skipped blocks are neither compared nor written (an incremental read
  // only changed the later ones).
  mask = store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back);
  mins[500].steps = 1;   // block 11: left alone
  mins[1100].steps = 2;  // block 26: written
  s_writes = 0;
  CHECK_EQ(store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, mask, (1ull << 20) - 1), 1);
  CHECK_EQ(s_writes, 1);
  store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back);
  CHECK(back[500].steps != 1);
  CHECK_EQ(back[1100].steps, 2);
  mins[500].steps = (uint8_t)(500 % 200);

  // A stored block the caller knows changed (left out of present) is written
  // without reading it back.
  mask = store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back);
  mins[1101].steps = 7;  // block 26
  s_writes = s_reads = 0;
  CHECK_EQ(store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, mask & ~(1ull << 26), mask & ~(1ull << 26)), 1);
  CHECK_EQ(s_writes, 1);
  CHECK_EQ(s_reads, 0);
  store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back);
  CHECK_EQ(back[1101].steps, 7);

  // Blocks after the ingest cursor and days before the oldest are not looked up.
  st.min_end = D100 + 600 * 60;  // 10:00: blocks 0..14 (block 14 starts 09:48)
  mask = store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back);
  CHECK_EQ(mask, ((1ull << 15) - 1) & ~((1ull << 11) - 1));
  CHECK(back[700].flags & JDV_MF_MISSING);
  CHECK_EQ(back[620].vmc, 620);
  st.min_end = D100 + 2 * DAY_S;
  CHECK_EQ(store_get_minutes(&st, 99, D100 - 86400, JDV_MIN_PER_DAY, back), 0);   // before the oldest
  CHECK_EQ(store_get_minutes(&st, 101, D100 + 86400, JDV_MIN_PER_DAY, back), 0);  // after the newest

  // An older day moves "oldest" back; a newer one does not.
  store_put_minutes(&st, 98, JDV_MIN_PER_DAY, mins, 0, 0);
  store_put_minutes(&st, 101, JDV_MIN_PER_DAY, mins, 0, 0);
  CHECK_EQ(st.oldest[JDV_KIND_MIN], 98);
  CHECK_EQ(st.newest[JDV_KIND_MIN], 101);
}

static void test_sessions(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  JdvSession s[60], out[60];
  for (int i = 0; i < 60; i++) s[i] = (JdvSession){ .type = (uint8_t)(1 << (i % 5)), .start = 1000u + i, .end = 2000u + i };
  CHECK_EQ(store_put_sessions(&st, 50, s, 3), 3);
  CHECK_EQ(store_get_sessions(&st, 50, out, 60), 3);
  CHECK_EQ(out[2].start, 1002);
  CHECK_EQ(out[2].type, 4);
  CHECK_EQ(store_put_sessions(&st, 50, s, 60), 50);  // capped at 2 blocks
  CHECK_EQ(store_get_sessions(&st, 50, out, 60), 50);
  CHECK_EQ(out[49].end, 2049);
  CHECK_EQ(store_get_sessions(&st, 50, out, 10), 10);      // respects max
  CHECK_EQ(store_put_sessions(&st, 50, s, 2), 2);     // shrinking deletes block 1
  CHECK_EQ(count_kind(JDV_KIND_SES), 1);
  CHECK_EQ(store_get_sessions(&st, 50, out, 60), 2);
  s_writes = 0;
  CHECK_EQ(store_put_sessions(&st, 50, s, 2), 2);     // unchanged: no write
  CHECK_EQ(s_writes, 0);
  CHECK_EQ(store_put_sessions(&st, 50, s, 25), 25);   // exactly one full block
  CHECK_EQ(count_kind(JDV_KIND_SES), 1);
  CHECK_EQ(store_get_sessions(&st, 50, out, 60), 25);
  CHECK_EQ(store_put_sessions(&st, 50, s, 0), 0);     // none: block 0 goes too
  CHECK_EQ(count_kind(JDV_KIND_SES), 0);
  CHECK_EQ(store_get_sessions(&st, 51, out, 60), 0);
  CHECK_EQ(st.oldest[JDV_KIND_SES], 50);
}

static JdvDay mkday(uint16_t di, uint32_t steps) {
  return (JdvDay){ .day_index = di, .algo_version = JDV_ALGO_VERSION, .steps = steps };
}

static void test_days(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  JdvDay d[20], out[40], one;
  for (int i = 0; i < 20; i++) d[i] = mkday((uint16_t)(2530 + i), 1000u * (uint32_t)i);
  store_put_days(&st, d, 20, NULL);  // 2530..2549 spans groups 2528, 2536, 2544
  CHECK_EQ(count_kind(JDV_KIND_DAY), 3);
  CHECK_EQ(st.oldest[JDV_KIND_DAY], 2530);
  CHECK(store_get_day(&st, 2535, &one));
  CHECK_EQ(one.steps, 5000);
  CHECK(!store_get_day(&st, 2529, &one));  // same group, empty slot
  CHECK(!store_get_day(&st, 2550, &one));
  int n = store_get_days(&st, 2520, 2560, out, 40, NULL);
  CHECK_EQ(n, 20);
  CHECK_EQ(out[0].day_index, 2530);
  CHECK_EQ(out[19].day_index, 2549);
  n = store_get_days(&st, 2533, 2540, out, 40, NULL);
  CHECK_EQ(n, 8);
  CHECK_EQ(out[0].day_index, 2533);
  CHECK_EQ(store_get_days(&st, 2520, 2560, out, 5, NULL), 5);

  // Updating one day keeps its group neighbours.
  JdvDay u = mkday(2537, 77);
  s_writes = 0;
  store_put_days(&st, &u, 1, NULL);
  CHECK_EQ(s_writes, 1);
  CHECK(store_get_day(&st, 2537, &one));
  CHECK_EQ(one.steps, 77);
  CHECK(store_get_day(&st, 2538, &one));
  CHECK_EQ(one.steps, 8000);
  s_writes = 0;
  store_put_days(&st, &u, 1, NULL);
  CHECK_EQ(s_writes, 0);

  // A group the caller read is compared in memory, not read again.
  JdvDayGroup g;
  CHECK_EQ(store_get_days(&st, 2536, 2540, out, 40, &g), 5);
  CHECK_EQ(g.group, 2536);
  CHECK(g.found);
  CHECK_EQ(g.days[1].steps, 77);
  s_writes = s_reads = 0;
  store_put_days(&st, &u, 1, &g);  // unchanged
  CHECK_EQ(s_writes, 0);
  CHECK_EQ(s_reads, 0);
  u.steps = 78;
  store_put_days(&st, &u, 1, &g);
  CHECK_EQ(s_writes, 1);
  CHECK_EQ(s_reads, 0);
  CHECK(store_get_day(&st, 2538, &one));  // its neighbours kept
  CHECK_EQ(one.steps, 8000);
  CHECK(store_get_day(&st, 2537, &one));
  CHECK_EQ(one.steps, 78);
  // Another group is read as before; an unstored group is written whole.
  JdvDay far = mkday(2560, 5);
  CHECK_EQ(store_get_days(&st, 2552, 2559, out, 40, &g), 0);
  CHECK_EQ(g.group, 2552);
  CHECK(!g.found);
  s_writes = s_reads = 0;
  store_put_days(&st, &far, 1, &g);
  CHECK_EQ(s_writes, 1);
  CHECK(store_get_day(&st, 2560, &far));
  CHECK_EQ(far.steps, 5);
  // Stopped by max before the last group: none.
  CHECK_EQ(store_get_days(&st, 2520, 2560, out, 5, &g), 5);
  CHECK_EQ(g.group, JDV_NO_DAY);
}

static void test_bitmaps_state(void) {
  wipe();
  JdvStoreState st, st2;
  store_state_init(&st, 2);
  JdvDayBitmaps b, r;
  for (int i = 0; i < JDV_BMP_BYTES; i++) { b.sleep[i] = (uint8_t)i; b.worn[i] = (uint8_t)(255 - i); }
  CHECK(!store_get_bitmaps(&st, 10, &r));
  store_put_bitmaps(&st, 10, &b);
  CHECK(store_get_bitmaps(&st, 10, &r));
  CHECK(memcmp(&b, &r, sizeof(b)) == 0);
  CHECK_EQ(st.oldest[JDV_KIND_BMP], 10);

  CHECK(!store_get_state(&st2, 1));
  CHECK_EQ(st2.source, 1);
  CHECK_EQ(st2.oldest[JDV_KIND_MIN], JDV_NO_DAY);
  st.min_end = 123456;
  store_put_state(&st);
  CHECK(store_get_state(&st2, 1));
  CHECK_EQ(st2.min_end, 123456);
  CHECK_EQ(st2.source, 2);

  // A 28-byte state from before sync still reads (last_sync = 0).
  st.synced_day = 77;
  st.last_sync = 0xAABBCCDD;
  jdv_persist_write(jdv_key(JDV_KIND_STATE, 0, 0), &st, JDV_STORE_STATE_V1_SIZE);
  memset(&st2, 0xEE, sizeof(st2));
  CHECK(store_get_state(&st2, 1));
  CHECK_EQ(st2.synced_day, 77);
  CHECK_EQ(st2.min_end, 123456);
  CHECK_EQ(st2.last_sync, 0);
  CHECK_EQ(st2.hash_day, JDV_NO_DAY);  // older states have no hashes
  CHECK_EQ(st2.hash_ses, 0);
  st.hash_day = 300;
  st.hash_worn = 0x01020304;
  jdv_persist_write(jdv_key(JDV_KIND_STATE, 0, 0), &st, 32);
  CHECK(store_get_state(&st2, 1));
  CHECK_EQ(st2.last_sync, 0xAABBCCDD);
  CHECK_EQ(st2.hash_day, JDV_NO_DAY);
  store_put_state(&st);
  CHECK(store_get_state(&st2, 1));
  CHECK_EQ(st2.hash_day, 300);
  CHECK_EQ(st2.hash_worn, 0x01020304);
  store_state_init(&st2, 1);
  CHECK_EQ(st2.hash_day, JDV_NO_DAY);
  CHECK(store_hash("ab", 2) != store_hash("ba", 2));
  CHECK(store_hash("a", 1) != store_hash("a\0", 2));
  // Shorter or another version: start again.
  jdv_persist_write(jdv_key(JDV_KIND_STATE, 0, 0), &st, 20);
  CHECK(!store_get_state(&st2, 1));
  CHECK_EQ(st2.source, 1);
  // Only the halves the caller says changed, without reading back.
  {
    JdvDayBitmaps a, stored;
    memset(&a, 0, sizeof(a));
    a.sleep[0] = 1;
    a.worn[0] = 2;
    store_write_bitmaps(&st, 300, &a, JDV_BMP_SLEEP | JDV_BMP_WORN);
    CHECK(store_get_bitmaps(&st, 300, &stored));
    CHECK(memcmp(&stored, &a, sizeof(a)) == 0);
    a.worn[1] = 9;
    s_writes = s_reads = 0;
    store_write_bitmaps(&st, 300, &a, JDV_BMP_WORN);
    CHECK_EQ(s_writes, 1);
    CHECK_EQ(s_reads, 0);
    store_write_bitmaps(&st, 300, &a, 0);
    CHECK_EQ(s_writes, 1);
    JdvDayBitmaps back;
    CHECK(store_get_bitmaps(&st, 300, &back));
    CHECK(memcmp(&back, &a, sizeof(a)) == 0);
    CHECK_EQ(st.newest[JDV_KIND_BMP], 300);
  }
}

static void test_prune_clear(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  for (int i = 0; i < JDV_MIN_PER_DAY; i++) mins[i] = (JdvMinute){ .steps = 1 };
  JdvDayBitmaps b;
  memset(&b, 0x55, sizeof(b));
  JdvSession s = { .type = 1, .start = 1, .end = 2 };
  uint16_t today = 1000;
  for (int d = 900; d <= today; d++) {
    if (d > today - 50) store_put_minutes(&st, (uint16_t)d, JDV_MIN_PER_DAY, mins, 0, 0);
    store_put_bitmaps(&st, (uint16_t)d, &b);
    store_put_sessions(&st, (uint16_t)d, &s, 1);
    JdvDay day = mkday((uint16_t)d, 1);
    store_put_days(&st, &day, 1, NULL);
  }
  CHECK_EQ(count_kind(JDV_KIND_MIN), 50 * BLOCKS_24H);
  CHECK_EQ(count_kind(JDV_KIND_BMP), 101 * 2);

  // Bounded: 5 days per kind per call.
  store_prune(&st, today, 5, NULL);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 45 * BLOCKS_24H);
  CHECK_EQ(st.oldest[JDV_KIND_MIN], today - 44);
  CHECK_EQ(count_kind(JDV_KIND_BMP), 96 * 2);
  store_prune(&st, today, 1000, NULL);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 45 * BLOCKS_24H);
  CHECK_EQ(count_kind(JDV_KIND_BMP), 30 * 2);
  CHECK_EQ(st.oldest[JDV_KIND_BMP], today - 29);
  CHECK_EQ(count_kind(JDV_KIND_SES), 90);
  CHECK_EQ(st.oldest[JDV_KIND_SES], today - 89);
  // DAY keeps 400 days: nothing to prune yet; whole groups only.
  int groups = count_kind(JDV_KIND_DAY);
  store_prune(&st, (uint16_t)(900 + 400), 1000, NULL);  // limit = 901: group 896..903 still holds 901
  CHECK_EQ(count_kind(JDV_KIND_DAY), groups);
  store_prune(&st, (uint16_t)(904 + 399), 1000, NULL);  // limit = 904: group 896 goes
  CHECK_EQ(count_kind(JDV_KIND_DAY), groups - 1);
  JdvDay one;
  CHECK(!store_get_day(&st, 903, &one));
  CHECK(store_get_day(&st, 904, &one));

  store_put_state(&st);
  // The prunes "at day 1300" removed every MIN, SES and BMP day up to 1000;
  // DAY records 904..1000 are left, two groups (16 days) per call.
  CHECK_EQ(store_clear_days(&st), today - 904 + 1);
  int steps = 0;
  while (!store_clear_step(&st, 3, 10, NULL)) steps++;
  CHECK_EQ(steps, 6);
  CHECK_EQ(count_kind(JDV_KIND_MIN) + count_kind(JDV_KIND_BMP) + count_kind(JDV_KIND_SES) +
               count_kind(JDV_KIND_DAY) + count_kind(JDV_KIND_STATE), 0);
  CHECK_EQ(st.source, 3);
  CHECK_EQ(st.oldest[JDV_KIND_DAY], JDV_NO_DAY);
}

// Minutes the phone has (days before synced_day) go after 14 days, the
// rest after 45.
static void test_prune_synced(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  for (int i = 0; i < JDV_MIN_PER_DAY; i++) mins[i] = (JdvMinute){ .steps = 1 };
  const uint16_t today = 1000;
  for (int d = today - 44; d <= today; d++) store_put_minutes(&st, (uint16_t)d, JDV_MIN_PER_DAY, mins, 0, 0);
  st.synced_day = today - 30;  // the phone has days up to today - 31
  store_prune(&st, today, 1000, NULL);
  CHECK_EQ(st.oldest[JDV_KIND_MIN], today - 30);
  st.synced_day = today - 1;   // the phone has everything before yesterday
  store_prune(&st, today, 1000, NULL);
  CHECK_EQ(st.oldest[JDV_KIND_MIN], today - 13);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 14 * BLOCKS_24H);
  st.synced_day = 0;           // never synced: 45 days (nothing more to prune)
  store_prune(&st, today, 1000, NULL);
  CHECK_EQ(st.oldest[JDV_KIND_MIN], today - 13);
}

static void test_minute_block(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  JdvMinute out[JDV_MIN_PER_BLOCK];
  for (int i = 0; i < JDV_MIN_PER_DAY; i++)
    mins[i] = i < 100 ? (JdvMinute){ .steps = (uint8_t)i } : (JdvMinute){ .flags = JDV_MF_MISSING };
  mins[1439] = (JdvMinute){ .steps = 9 };
  store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, 0, 0);
  st.min_end = D100 + DAY_S;
  s_absent = 0;
  CHECK_EQ(store_get_minute_block(&st, 100, D100, JDV_MIN_PER_DAY, 0, out), 42);
  CHECK_EQ(out[41].steps, 41);
  CHECK_EQ(store_get_minute_block(&st, 100, D100, JDV_MIN_PER_DAY, 2, out), 42);
  CHECK_EQ(out[15].steps, 99);
  CHECK(out[16].flags & JDV_MF_MISSING);
  CHECK_EQ(store_get_minute_block(&st, 100, D100, JDV_MIN_PER_DAY, 34, out), 12);
  CHECK_EQ(out[11].steps, 9);
  CHECK_EQ(s_absent, 0);
  CHECK_EQ(store_get_minute_block(&st, 100, D100, JDV_MIN_PER_DAY, 3, out), 0);   // all missing: not stored
  CHECK_EQ(s_absent, 1);
  CHECK_EQ(store_get_minute_block(&st, 101, D100 + DAY_S, JDV_MIN_PER_DAY, 0, out), 0);  // after newest
  CHECK_EQ(store_get_minute_block(&st, 100, D100, JDV_MIN_PER_DAY, 35, out), 0);
  st.min_end = D100 + 60 * 60;  // ingested up to 01:00: block 2 starts at 01:24
  CHECK_EQ(store_get_minute_block(&st, 100, D100, JDV_MIN_PER_DAY, 2, out), 0);
  CHECK_EQ(s_absent, 1);
}

static void test_clear(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  for (int i = 0; i < JDV_MIN_PER_DAY; i++) mins[i] = (JdvMinute){ .steps = 1 };
  JdvDayBitmaps b;
  memset(&b, 1, sizeof(b));
  JdvSession s = { .type = 1, .start = 1, .end = 2 };
  for (int d = 970; d < 1000; d++) {
    store_put_minutes(&st, (uint16_t)d, JDV_MIN_PER_DAY, mins, 0, 0);
    store_put_bitmaps(&st, (uint16_t)d, &b);
    store_put_sessions(&st, (uint16_t)d, &s, 1);
    JdvDay day = mkday((uint16_t)d, 1);
    store_put_days(&st, &day, 1, NULL);
  }
  store_put_state(&st);
  CHECK_EQ(store_clear_days(&st), 30);
  int calls = 1;
  while (!store_clear_step(&st, 2, 7, NULL)) calls++;
  CHECK_EQ(calls, 5);  // 30 days of MIN, SES and BMP, 7 per call
  CHECK_EQ(count_kind(JDV_KIND_MIN) + count_kind(JDV_KIND_BMP) + count_kind(JDV_KIND_SES) +
               count_kind(JDV_KIND_DAY) + count_kind(JDV_KIND_STATE), 0);
  CHECK_EQ(st.source, 2);
  CHECK_EQ(st.oldest[JDV_KIND_MIN], JDV_NO_DAY);
  CHECK_EQ(store_clear_days(&st), 0);
}

// Lookups of absent keys are slow on the watch (S8b): a first
// backfill and a re-read of known days must not do any.
static void test_no_absent_lookups(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  JdvSession s = { .type = 1, .start = 1, .end = 2 };
  JdvDayBitmaps b;
  memset(&b, 3, sizeof(b));
  for (int round = 0; round < 2; round++) {
    s_absent = 0;
    for (int d = 200; d < 210; d++) {
      uint32_t t0 = D100 + (uint32_t)(d - 100) * DAY_S;
      uint64_t present = store_get_minutes(&st, (uint16_t)d, t0, JDV_MIN_PER_DAY, mins);
      for (int i = 0; i < JDV_MIN_PER_DAY; i++) mins[i] = (JdvMinute){ .steps = (uint8_t)d };
      store_put_minutes(&st, (uint16_t)d, JDV_MIN_PER_DAY, mins, present, 0);
      store_put_sessions(&st, (uint16_t)d, &s, 1);
      store_put_bitmaps(&st, (uint16_t)d, &b);
      JdvDay day = mkday((uint16_t)d, 5);
      store_put_days(&st, &day, 1, NULL);
    }
    CHECK_EQ(s_absent, 0);
    st.min_end = D100 + 110u * DAY_S;  // what the build saves at the end
  }
}

// Fixture 11 (F-01): the store fails after N writes. Each failed write is
// counted with its result and not counted as written. The build then moves
// the ingest cursor back to that day's start (model.c, finish()); from there
// the next plan reads the day from the source again and writes every block.
static void test_failed_writes(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  for (int i = 0; i < JDV_MIN_PER_DAY; i++) mins[i] = (JdvMinute){ .steps = 1 };
  int failed = store_failed_writes();
  s_fail_after = 10;  // blocks 0-9 are stored, 10-34 fail
  CHECK_EQ(store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, 0, 0), 10);
  CHECK_EQ(store_failed_writes() - failed, 25);
  CHECK_EQ(store_last_error(), -6);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 10);

  // Changed blocks: the stored ones keep their old minutes.
  uint64_t present = ((uint64_t)1 << 10) - 1;
  for (int i = 0; i < JDV_MIN_PER_DAY; i++) mins[i].steps = 2;
  failed = store_failed_writes();
  CHECK_EQ(store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, present, 0), 0);  // s_fail_after is 0 now
  CHECK_EQ(store_failed_writes() - failed, 35);
  st.min_end = D100 + DAY_S;
  CHECK_EQ(store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back), present);
  CHECK_EQ(back[0].steps, 1);

  // Every other kind counts its failures too.
  failed = store_failed_writes();
  JdvSession s = { .type = 1, .start = 1, .end = 2 };
  store_put_sessions(&st, 100, &s, 1);  // 1 write
  JdvDayBitmaps b;
  memset(&b, 1, sizeof(b));
  store_put_bitmaps(&st, 100, &b);  // 2
  store_write_bitmaps(&st, 100, &b, JDV_BMP_SLEEP | JDV_BMP_WORN);  // 2
  JdvDay day = mkday(100, 1);
  store_put_days(&st, &day, 1, NULL);  // 1
  store_put_state(&st);                // 1
  CHECK_EQ(store_failed_writes() - failed, 7);
  CHECK_EQ(count_kind(JDV_KIND_SES) + count_kind(JDV_KIND_BMP) + count_kind(JDV_KIND_DAY) +
               count_kind(JDV_KIND_STATE), 0);

  // The next build, two days later. finish() moved the cursor back to day
  // 100's start: the plan reads day 100 again (and the hour before it), and
  // no stored block of day 100 is looked up, so all of them are written.
  s_fail_after = -1;
  st.min_end = D100;
  JdvBuildPlan p;
  jdv_build_plan(&st, 102, cursor_day(&st, 102, D100 + 2 * DAY_S), 100, 100, &p);
  CHECK_EQ(p.src_from, 99);
  s_reads = 0;
  CHECK_EQ(store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back), 0);
  CHECK_EQ(s_reads, 0);
  failed = store_failed_writes();
  CHECK_EQ(store_put_minutes(&st, 100, JDV_MIN_PER_DAY, mins, 0, 0), 35);
  CHECK_EQ(store_failed_writes(), failed);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 35);
}

static void test_plan(void) {
  JdvStoreState st;
  store_state_init(&st, 0);
  JdvBuildPlan p;
  const uint16_t today = 2533;
  const uint32_t t0 = 1797292800u;  // today's local midnight

  // Empty store: backfill.
  jdv_build_plan(&st, today, cursor_day(&st, today, t0), 100, 100, &p);
  CHECK_EQ(p.first_day, today - 99);
  CHECK_EQ(p.src_from, today - 99);
  CHECK_EQ(p.derive_from, today - 99);
  CHECK_EQ(p.keep_min_from, today - 44);
  CHECK_EQ(p.keep_bmp_from, today - 29);
  jdv_build_plan(&st, today, cursor_day(&st, today, t0), 100, 4, &p);
  CHECK_EQ(p.src_from, today - 3);
  CHECK_EQ(p.derive_from, today - 7);

  // Ingested up to 10:00 today: re-read today and yesterday, re-derive 8 days.
  st.min_end = t0 + 600 * 60;
  jdv_build_plan(&st, today, cursor_day(&st, today, t0), 100, 100, &p);
  CHECK_EQ(p.src_from, today - 1);
  CHECK_EQ(p.derive_from, today - 7);
  // Newest minute 23:59 two days ago (its end is midnight): that day again.
  st.min_end = t0 - DAY_S;
  jdv_build_plan(&st, today, cursor_day(&st, today, t0), 100, 100, &p);
  CHECK_EQ(p.src_from, today - 2);
  st.min_end = t0 - DAY_S + 60;  // 00:00 yesterday
  jdv_build_plan(&st, today, cursor_day(&st, today, t0), 100, 100, &p);
  CHECK_EQ(p.src_from, today - 1);
  // Not opened for 12 days.
  st.min_end = t0 - 12 * DAY_S + 3600;
  jdv_build_plan(&st, today, cursor_day(&st, today, t0), 100, 100, &p);
  CHECK_EQ(p.src_from, today - 12);
  CHECK_EQ(p.derive_from, today - 12);
  // Not opened for a year: clamp to the model's window.
  st.min_end = t0 - 365 * DAY_S;
  jdv_build_plan(&st, today, cursor_day(&st, today, t0), 100, 100, &p);
  CHECK_EQ(p.src_from, today - 99);

  // F-09: the cursor in the future (the clock went back). Up to a minute
  // ahead is normal (the end of the minute in progress) and stays.
  const uint32_t now = t0 + 600 * 60;
  st.min_end = now + 60;
  CHECK(!jdv_check_cursor(&st, now, t0 - DAY_S));
  CHECK_EQ(st.min_end, now + 60);
  st.min_end = now + 61;
  CHECK(jdv_check_cursor(&st, now, t0 - DAY_S));
  CHECK_EQ(st.min_end, t0 - DAY_S);
  jdv_build_plan(&st, today, cursor_day(&st, today, t0), 100, 100, &p);
  CHECK_EQ(p.src_from, today - 2);  // from the day that holds the cursor's last minute
  st.min_end = t0 + 3 * DAY_S;  // days ahead
  CHECK(jdv_check_cursor(&st, now, t0 - DAY_S));
  CHECK_EQ(st.min_end, t0 - DAY_S);
  st.min_end = 0;  // nothing ingested: nothing to check
  CHECK(!jdv_check_cursor(&st, now, t0 - DAY_S));
  CHECK_EQ(st.min_end, 0);
}

// Days of other lengths (D-111, D-113): a 25-hour day has 36 blocks, the
// last of 30 minutes; deleting it looks up those 36.
static int long_day_min(uint16_t day) { return day == 100 ? 1500 : JDV_MIN_PER_DAY; }

static void test_long_days(void) {
  wipe();
  JdvStoreState st;
  store_state_init(&st, 0);
  for (int i = 0; i < JDV_MAX_DAY_MIN; i++) mins[i] = (JdvMinute){ .steps = (uint8_t)(i % 200 + 1) };
  CHECK_EQ(store_put_minutes(&st, 100, 1500, mins, 0, 0), 36);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 36);
  st.min_end = D100 + 1500 * 60;
  memset(back, 0, sizeof(back));
  CHECK_EQ(store_get_minutes(&st, 100, D100, 1500, back), (1ull << 36) - 1);
  CHECK(memcmp(back, mins, 1500 * sizeof(JdvMinute)) == 0);
  JdvMinute out[JDV_MIN_PER_BLOCK];
  CHECK_EQ(store_get_minute_block(&st, 100, D100, 1500, 35, out), 30);
  CHECK_EQ(out[29].steps, 1499 % 200 + 1);
  CHECK_EQ(store_get_minute_block(&st, 100, D100, 1500, 36, out), 0);
  // Read as 24 hours, it would lose the last hour: the length comes from the log.
  CHECK_EQ(store_get_minutes(&st, 100, D100, JDV_MIN_PER_DAY, back), (1ull << 35) - 1);

  // The longest day the store keeps.
  CHECK_EQ(store_put_minutes(&st, 101, JDV_MAX_DAY_MIN, mins, 0, 0), JDV_MAX_MIN_BLOCKS);
  st.min_end = D100 + 86400 * 3;
  CHECK_EQ(store_get_minutes(&st, 101, D100 + 1500 * 60, JDV_MAX_DAY_MIN, back),
           (1ull << JDV_MAX_MIN_BLOCKS) - 1);
  CHECK(memcmp(back, mins, JDV_MAX_DAY_MIN * sizeof(JdvMinute)) == 0);

  // Pruned: every block of both goes.
  store_prune(&st, 100 + 60, 1000, long_day_min);
  CHECK_EQ(count_kind(JDV_KIND_MIN), JDV_MAX_MIN_BLOCKS - BLOCKS_24H);  // day 101 was read as 24 h
  wipe();
  store_state_init(&st, 0);
  store_put_minutes(&st, 100, 1500, mins, 0, 0);
  store_prune(&st, 100 + 60, 1000, long_day_min);
  CHECK_EQ(count_kind(JDV_KIND_MIN), 0);
}

// The offset log is one persist value; a length that does not fit is not read.
static void test_tz_log(void) {
  wipe();
  JdvTzLog z = { .seen_at = 1234567, .n = 3 };
  z.e[0] = (JdvTzEntry){ .at = 0, .off_q = 4, .flags = JDV_TZF_EXACT };
  z.e[1] = (JdvTzEntry){ .at = 1800000000u, .off_q = 8, .flags = JDV_TZF_EXACT };
  z.e[2] = (JdvTzEntry){ .at = 1800500000u, .off_q = -16, .flags = 0 };
  store_put_tz(&z);
  CHECK_EQ(count_kind(JDV_KIND_TZ), 1);
  JdvTzLog r;
  memset(&r, 0xAA, sizeof(r));
  CHECK(store_get_tz(&r));
  CHECK_EQ(r.seen_at, 1234567);
  CHECK_EQ(r.n, 3);
  CHECK(memcmp(r.e, z.e, 3 * sizeof(JdvTzEntry)) == 0);
  CHECK_EQ(s_kv[0].size, JDV_TZ_HEADER + 3 * 6);
  s_kv[0].size -= 1;
  memset(&r, 0xAA, sizeof(r));
  CHECK(!store_get_tz(&r));
  CHECK_EQ(r.n, 0);
  CHECK_EQ(r.seen_at, 0);
  wipe();
  CHECK(!store_get_tz(&r));
  CHECK_EQ(r.n, 0);
}

int main(void) {
  test_keys();
  test_minutes();
  test_sessions();
  test_days();
  test_bitmaps_state();
  test_prune_clear();
  test_prune_synced();
  test_minute_block();
  test_clear();
  test_no_absent_lookups();
  test_failed_writes();
  test_plan();
  test_long_days();
  test_tz_log();
  printf("store: %d checks, %d failures\n", checks, failures);
  return failures ? 1 : 0;
}
