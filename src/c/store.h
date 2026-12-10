// store.h: the watch store in persist (DESIGN.md §5), schema version 1.
//
// Pure C like derive.c: every persist access goes through the jdv_persist_*
// port below, which store_pebble.c maps to persist_* on the watch and the
// host tests map to an in-memory fake.
#pragma once

#include "derive.h"

// ------------------------------------------------------------ persist port

int jdv_persist_read(uint32_t key, void *buf, int size);         // bytes read, < 0 if absent
int jdv_persist_write(uint32_t key, const void *buf, int size);  // bytes written, < 0 on error
void jdv_persist_delete(uint32_t key);

// ------------------------------------------------------------ keys (§5)

#define JDV_KIND_MIN 0x01
#define JDV_KIND_SES 0x02
#define JDV_KIND_DAY 0x03
#define JDV_KIND_BMP 0x04
#define JDV_KIND_SETTINGS 0x10
#define JDV_KIND_STATE 0x11
#define JDV_KIND_WAKE 0x12  // the last wakeup run (wake.c, D-89)

#define JDV_MIN_PER_BLOCK 42   // 42 × 6 B = 252 B per value
#define JDV_MIN_BLOCKS 35      // 34 full blocks + 12 minutes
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
// range, because lookups of absent keys are slow (§10.1, S8b).

// Minutes of one local day. Blocks where every minute is missing are not
// stored, so absent = missing.
//
// Persist lookups of absent keys and writes get slower as the store grows
// (§10.1, S8b), so the minute functions avoid lookups they can answer from
// the state: store_get_minutes does not look for days before the oldest
// stored day, after the newest, or blocks after the ingest cursor (min_end;
// 0 = nothing stored), and returns a mask
// of the blocks it found (bit b = block b). store_put_minutes takes that mask:
// blocks known to be absent are written without a compare read, and
// all-missing blocks are deleted only if present. Returns the number of
// values written or deleted (unchanged blocks are left alone).
uint64_t store_get_minutes(const JdvStoreState *st, uint16_t day, uint32_t day_start,
                           JdvMinute *mins);
int store_put_minutes(JdvStoreState *st, uint16_t day, const JdvMinute *mins, uint64_t present);

// Sessions that start on this local day (all activity types, D-06).
// Replaces what was stored for the day. Returns the number stored (max 50).
int store_put_sessions(JdvStoreState *st, uint16_t day, const JdvSession *ses, int n);
int store_get_sessions(const JdvStoreState *st, uint16_t day, JdvSession *out, int max);

// Daily summaries, 8 per value (the key's day = first day of the group).
void store_put_days(JdvStoreState *st, const JdvDay *days, int n);  // read-modify-write per group
bool store_get_day(const JdvStoreState *st, uint16_t day, JdvDay *out);
// Appends the stored days in [from, to] to out in day order; returns the count.
int store_get_days(const JdvStoreState *st, uint16_t from, uint16_t to, JdvDay *out, int max);

// Sleep and worn bitmaps: block 0 = sleep, block 1 = worn (D-59).
void store_put_bitmaps(JdvStoreState *st, uint16_t day, const JdvDayBitmaps *b);
bool store_get_bitmaps(const JdvStoreState *st, uint16_t day, JdvDayBitmaps *b);

// One stored minute block for sync: copies it to out (up to 42 minutes) and
// returns its number of minutes, 0 if it is not stored (no lookup when the
// state rules it out).
int store_get_minute_block(const JdvStoreState *st, uint16_t day, uint32_t day_start, int block,
                           JdvMinute *out);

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
};

// The state grew from 28 to 32 bytes (last_sync); a 28-byte state still reads.
#define JDV_STORE_STATE_V1_SIZE 28

void store_state_init(JdvStoreState *st, uint8_t source);
// False (and *st initialised) if there is no state or it has another version.
bool store_get_state(JdvStoreState *st, uint8_t source);
void store_put_state(const JdvStoreState *st);

// Deletes values past retention, oldest first, at most max_days days per kind;
// minutes the phone already has (days before synced_day) go after 14 days.
// Returns the number of days pruned.
int store_prune(JdvStoreState *st, uint16_t today, int max_days);
// Deletes every record (not the settings), oldest first, at most max_days
// days per kind per call. Returns true once nothing is left; st is then
// reset for source and the stored state deleted.
bool store_clear_step(JdvStoreState *st, uint8_t source, int max_days);
// Days store_clear_step still has to go through (for a progress bar).
int store_clear_days(const JdvStoreState *st);

// ------------------------------------------------------------ build plan

typedef struct {
  uint16_t first_day;    // oldest day the model holds
  uint16_t src_from;     // read days src_from..today from the source (HealthService)
  uint16_t derive_from;  // re-derive days derive_from..today; older ones load from DAY
  uint16_t keep_min_from;  // store minutes for days >= this
  uint16_t keep_bmp_from;  // store bitmaps for days >= this
} JdvBuildPlan;

// history_days: days the model holds; backfill_days: how far back an empty
// store reads from the source. Days before src_from are already ingested;
// today and yesterday are always re-read (late records and sessions, D-10).
void jdv_build_plan(const JdvStoreState *st, uint16_t today, uint32_t today_start,
                    int history_days, int backfill_days, JdvBuildPlan *p);
