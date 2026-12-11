// store.h: the watch store in persist (DESIGN.md §5), schema version 1.
//
// Pure C like derive.c: every persist access goes through the jdv_persist_*
// port below, which store_pebble.c maps to persist_* on the watch and the
// host tests map to an in-memory fake.
//
// In a launch (§3): under steps 1–3. The build reads and writes days here, sync
// reads what it sends, and the build's finish() prunes and saves the state.
// Spec: §5 (keys, records, retention); D-07, D-10, D-58, D-59, D-60, D-61, D-62,
// D-69, D-100, D-111, D-113.
// Owns: no heap memory; store.c keeps a 256-byte scratch value and one group
// of 8 day records (static), for compares and partial updates.
#pragma once

#include "derive.h"
#include "tz.h"

// ------------------------------------------------------------ persist port

int jdv_persist_read(uint32_t key, void *buf, int size);         // bytes read, < 0 if absent
int jdv_persist_write(uint32_t key, const void *buf, int size);  // bytes written, < 0 on error
void jdv_persist_delete(uint32_t key);

// Writes that failed (the store is full, a flash error), counted since the
// app started, and the last one's result (a negative StatusCode on the
// watch; 0 = none). A build compares the count before and after a day's
// writes and, when it went up, reads that day again next time (model.c).
int store_failed_writes(void);
int store_last_error(void);

// ------------------------------------------------------------ keys (§5)

#define JDV_KIND_MIN 0x01
#define JDV_KIND_SES 0x02
#define JDV_KIND_DAY 0x03
#define JDV_KIND_BMP 0x04
#define JDV_KIND_SETTINGS 0x10
#define JDV_KIND_STATE 0x11
#define JDV_KIND_WAKE 0x12  // the last wakeup run (wake.c, D-89)
#define JDV_KIND_TZ 0x13  // the offset log (tz.h, D-111)

#define JDV_MIN_PER_BLOCK 42   // 42 × 6 B = 252 B per value
// A day of n minutes has ceil(n / 42) blocks: 35 for 24 hours (34 full and one
// of 12), 33 and 36 on the days DST starts and ends, at most 49 (D-113).
#define JDV_MAX_MIN_BLOCKS ((JDV_MAX_DAY_MIN + JDV_MIN_PER_BLOCK - 1) / JDV_MIN_PER_BLOCK)
#define JDV_SES_PER_BLOCK 25   // 25 × 10 B = 250 B per value
#define JDV_SES_BLOCKS 2       // up to 50 sessions starting on one day
#define JDV_DAYS_PER_BLOCK 8   // 8 × 32 B = 256 B per value

// Retention on the watch, in days including today (§5, D-07).
#define JDV_KEEP_MIN 45
#define JDV_KEEP_MIN_SYNCED 14  // minutes the phone has are kept only this long
#define JDV_KEEP_BMP 30
#define JDV_KEEP_SES 90
#define JDV_KEEP_DAY 400

static inline uint32_t jdv_key(uint8_t kind, uint16_t day, uint8_t block) {
  return ((uint32_t)kind << 24) | ((uint32_t)day << 8) | block;
}

// ------------------------------------------------------------ records

typedef struct JdvStoreState JdvStoreState;

// Every function takes the state: the put functions record the day in it
// (oldest and newest per kind) and no function looks up a key outside that
// range, because lookups of absent keys are slow (S8b).

// Minutes of one local day of n_min minutes from day_start (tz.h).
// Blocks where every minute is missing are not stored, so absent = missing.
//
// Persist lookups of absent keys and writes get slower as the store grows
// (S8b), so the minute functions avoid lookups they can answer from
// the state: store_get_minutes does not look for days before the oldest
// stored day, after the newest, or blocks after the ingest cursor (min_end;
// 0 = nothing stored), and returns a mask
// of the blocks it found (bit b = block b). store_put_minutes takes that mask:
// blocks not in it are written without a compare read (a caller that knows
// a stored block changed leaves it out), and all-missing blocks are deleted
// only if present. Blocks in skip are left alone (the caller knows they did
// not change). Returns the number of values written or deleted (unchanged
// blocks are left alone; a failed write is not counted).
uint64_t store_get_minutes(const JdvStoreState *st, uint16_t day, uint32_t day_start, int n_min,
                           JdvMinute *mins);
int store_put_minutes(JdvStoreState *st, uint16_t day, int n_min, const JdvMinute *mins,
                      uint64_t present, uint64_t skip);
int store_min_blocks(int n_min);           // blocks of a day of n_min minutes
int store_block_len(int block, int n_min);  // minutes in that block: 42, the last one the rest

// Sessions that start on this local day (all activity types, D-06).
// Replaces what was stored for the day. Returns the number stored (max 50).
int store_put_sessions(JdvStoreState *st, uint16_t day, const JdvSession *ses, int n);
int store_get_sessions(const JdvStoreState *st, uint16_t day, JdvSession *out, int max);

// Daily summaries, 8 per value (the key's day = first day of the group).
// A group as stored, kept by a caller so that writing it back needs no
// second read (a read out of write order costs ≈ 30 ms, D-100).
typedef struct {
  uint16_t group;  // its first day, JDV_NO_DAY = none
  bool found;      // stored (else days is all zero)
  JdvDay days[JDV_DAYS_PER_BLOCK];
} JdvDayGroup;
// Read-modify-write per group; a group that known holds is not read again.
void store_put_days(JdvStoreState *st, const JdvDay *days, int n, const JdvDayGroup *known);
bool store_get_day(const JdvStoreState *st, uint16_t day, JdvDay *out);
// Appends the stored days in [from, to] to out in day order; returns the
// count. last (may be NULL) receives the group holding `to` as stored, or
// none if max stopped the read before it.
int store_get_days(const JdvStoreState *st, uint16_t from, uint16_t to, JdvDay *out, int max,
                   JdvDayGroup *last);

// Sleep and worn bitmaps: block 0 = sleep, block 1 = worn (D-59).
void store_put_bitmaps(JdvStoreState *st, uint16_t day, const JdvDayBitmaps *b);
bool store_get_bitmaps(const JdvStoreState *st, uint16_t day, JdvDayBitmaps *b);
// Like store_put_bitmaps, without reading the stored bitmaps back: writes
// the halves the caller knows changed (bit 0 = sleep, bit 1 = worn).
#define JDV_BMP_SLEEP 1u
#define JDV_BMP_WORN 2u
void store_write_bitmaps(JdvStoreState *st, uint16_t day, const JdvDayBitmaps *b, unsigned halves);

// FNV-1a over n bytes: what the state records of stored values (hash_*).
uint32_t store_hash(const void *p, int n);

// One stored minute block for sync: copies it to out (up to 42 minutes) and
// returns its number of minutes, 0 if it is not stored (no lookup when the
// state rules it out).
int store_get_minute_block(const JdvStoreState *st, uint16_t day, uint32_t day_start, int n_min,
                           int block, JdvMinute *out);

// The offset log (D-111): one value of its own, kept when the store is
// cleared (it describes the clock, not the data). False (and *z empty) if
// there is none.
bool store_get_tz(JdvTzLog *z);
void store_put_tz(const JdvTzLog *z);

// ------------------------------------------------------------ state

#define JDV_STORE_VERSION 1
#define JDV_NO_DAY 0xFFFF

struct __attribute__((packed)) JdvStoreState {
  uint8_t version;      // JDV_STORE_VERSION
  uint8_t source;       // which data source the store holds (prototype: demo/watch)
  uint16_t synced_day;  // the phone has every day before this one, 0 = nothing (§6)
  uint32_t min_end;     // UTC end of the newest minute ingested, 0 = none (D-58)
  uint16_t oldest[5];   // oldest stored day per kind (index = JDV_KIND_*), JDV_NO_DAY = none
  uint16_t newest[5];   // newest stored day per kind
  uint32_t last_sync;   // UTC time of the last completed sync, 0 = never
  // What the last build stored for its newest source day (store_hash of the
  // sessions and of each bitmap), so the next build tells what changed
  // without reading them back (D-100). Only builds change those values.
  uint16_t hash_day;    // that day, JDV_NO_DAY = none
  uint32_t hash_ses, hash_sleep, hash_worn;
};

// The state grew from 28 to 32 bytes (last_sync), then to 46 (hash_*); a
// shorter state still reads, without hashes.
#define JDV_STORE_STATE_V1_SIZE 28

void store_state_init(JdvStoreState *st, uint8_t source);
// False (and *st initialised) if there is no state or it has another version.
bool store_get_state(JdvStoreState *st, uint8_t source);
void store_put_state(const JdvStoreState *st);

// How many minutes a stored day has (tz_day_min), so that deleting it
// looks up only the minute blocks it can have (absent keys are slow, S8b).
// NULL: 1,440.
typedef int (*JdvDayMinFn)(uint16_t day);

// Deletes values past retention, oldest first, at most max_days days per kind;
// minutes the phone already has (days before synced_day) go after 14 days.
// Returns the number of days pruned.
int store_prune(JdvStoreState *st, uint16_t today, int max_days, JdvDayMinFn day_min);
// Deletes every record (not the settings or the offset log), oldest first,
// at most max_days days per kind per call. Returns true once nothing is
// left; st is then reset for source and the stored state deleted.
bool store_clear_step(JdvStoreState *st, uint8_t source, int max_days, JdvDayMinFn day_min);
// Days store_clear_step still has to go through (for a progress bar).
int store_clear_days(const JdvStoreState *st);

// ------------------------------------------------------------ build plan

typedef struct {
  uint16_t first_day;    // oldest day the model holds
  uint16_t src_from;     // read days src_from..today from the source (HealthService)
  uint16_t derive_from;  // days derive_from..today have a timeline (and are derived if
                         // from the source or without a stored DAY); older ones load from DAY
  uint16_t keep_min_from;  // store minutes for days >= this
  uint16_t keep_bmp_from;  // store bitmaps for days >= this
} JdvBuildPlan;

// history_days: days the model holds; backfill_days: how far back an empty
// store reads from the source; cursor_day: the local day that holds the
// newest minute ingested (st->min_end - 1), unused while min_end is 0. Days
// before src_from are already ingested; today and yesterday are always
// source days (late records and sessions, D-10), though the source re-reads
// only minutes from near the cursor (D-100).
void jdv_build_plan(const JdvStoreState *st, uint16_t today, uint16_t cursor_day,
                    int history_days, int backfill_days, JdvBuildPlan *p);

// An ingest cursor in the future means the clock went back (F-09): the
// source would read nothing until real time passed it. A cursor more than a
// minute after now (the newest minute's end can be up to a minute ahead) is
// moved back to yesterday's start, so yesterday and today are read again.
// Returns true if it moved. Call it before jdv_build_plan.
bool jdv_check_cursor(JdvStoreState *st, uint32_t now, uint32_t yesterday_start);
