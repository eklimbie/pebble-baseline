// sync_pack.h: the sync messages' contents (DESIGN.md §6), protocol 3.
//
// Pure C like store.c: packs records from the store into message payloads, so
// the byte layout is tested on the host (test/test_sync.c) and against the
// phone's decoder (test/test_pkjs.js).
//
// In a launch (§3): step 3. sync.c calls jdv_sync_meta, then jdv_sync_next for
// each message after it.
// Spec: §6 (message layouts), §8 (settings bytes); D-60, D-65, D-68, D-72, D-74,
// D-111, D-113.
// Owns: no heap memory; packing sessions uses one static array of 50.
#pragma once

#include "store.h"

#define JDV_SYNC_PROTOCOL 3  // 2: META carries the settings; SETTINGS. 3: and the offset log

enum {
  JDV_CMD_HELLO = 1,   // phone → watch: JS is ready (Seq = protocol)
  JDV_CMD_ACK = 2,     // phone → watch: Seq, Status; the META ack carries Cursor
  JDV_CMD_SETTINGS = 3,  // phone → watch: Data = the settings (JdvWireSettings)
  JDV_CMD_META = 10,   // watch → phone
  JDV_CMD_DAY = 11,
  JDV_CMD_BMP = 12,
  JDV_CMD_SES = 13,
  JDV_CMD_MIN = 14,
  JDV_CMD_DONE = 15,   // Cursor = the phone's next cursor
};

enum { JDV_ACK_OK = 0, JDV_ACK_FULL = 1, JDV_ACK_ERROR = 2 };

#define JDV_SYNC_AGAIN (-1)  // jdv_sync_next: nothing packed yet, call again
#define JDV_SYNC_MIN_CAP 512  // smallest buffer that holds any record (a bitmap record is 362 B)
#define JDV_SETTINGS_SIZE 7
#define JDV_META_SIZE (18 + JDV_SETTINGS_SIZE + 2)  // 27 B before the log; 25 before the app's patch number (F-23)
#define JDV_META_MAX (JDV_META_SIZE + 1 + JDV_TZ_MAX * (int)sizeof(JdvTzEntry))  // with a full log: 274 B
#define JDV_BMP_REC (2 + 2 * JDV_BMP_BYTES)

// The settings of §8 as both sides send them (little-endian): u8 flags, u16
// fixed zone low, u16 fixed zone high, u16 daily wakeup time (minutes after
// local midnight).
enum {
  JDV_SET_TRENDS_ONLY = 1 << 0,
  JDV_SET_PAUSED = 1 << 1,
  JDV_SET_ZONE_FIXED = 1 << 2,
  JDV_SET_AGE60 = 1 << 3,
  JDV_SET_HIDE_NIGHTS = 1 << 4,
  JDV_SET_RHR_NOTE = 1 << 5,
  JDV_SET_WAKE_ON = 1 << 6,
};
#define JDV_ZONE_MIN 1000   // fixed zone limits the watch accepts
#define JDV_ZONE_MAX 30000

typedef struct {
  uint8_t flags;  // JDV_SET_*
  uint16_t zone_low, zone_high, wake_min;
} JdvWireSettings;

void jdv_settings_pack(uint8_t *buf, const JdvWireSettings *set);
// False (and *set unchanged) when len is short or a value is out of range.
bool jdv_settings_unpack(const uint8_t *buf, int len, JdvWireSettings *set);

// META payload (little-endian): u8 protocol, u8 algo version, u8 store schema,
// u8 source, u16 today, i16 UTC offset (minutes), u32 min_end, u32 persist
// max size, u16 app version (major << 8 | minor), the settings
// (JDV_SETTINGS_SIZE bytes), u16 app patch, then the offset log (D-111): u8
// count, count × (u32 at, i8 offset in quarter-hours, u8 flags). Returns the
// length, at most JDV_META_MAX.
int jdv_sync_meta(uint8_t *buf, const JdvStoreState *st, uint16_t today, int16_t utc_offset_min,
                  uint32_t persist_max, uint16_t app_version, uint16_t app_patch,
                  const JdvWireSettings *set, const JdvTzLog *tz);

typedef struct {
  uint8_t cmd;          // next command to pack (DAY .. DONE), 0 = finished
  uint16_t from, today;
  const JdvTzLog *tz;  // the days' starts and lengths (minute blocks)
  int day, block;       // position inside the current command
  bool minutes_skipped; // the phone's storage is full
  uint16_t sent[4];     // day records, bitmaps, session days, minute blocks
  // The cursor stays at or before this day (JDV_NO_DAY = no limit): the
  // first day the build could not store all of. Its minutes and the later
  // ones are not sent until the next build has stored them (F-01).
  uint16_t hold;
} JdvSyncIter;

// Starts after the phone's cursor: every day >= from (from = 0: everything).
// A cursor after today is not believed: from = 0 (F-15). Sets hold to
// JDV_NO_DAY. tz must stay valid while the iterator is used.
void jdv_sync_begin(JdvSyncIter *it, uint16_t from, uint16_t today, const JdvTzLog *tz);

// Packs the next message into buf (at most cap bytes) and returns its
// command, 0 when finished, or JDV_SYNC_AGAIN when the lookup budget ran out
// before anything was packed. Each call does at most 50 store lookups (D-68).
// A buffer under JDV_SYNC_MIN_CAP packs nothing: 0 (F-21).
//   DAY:  n × 32-B day records
//   BMP:  n × (u16 day, 180-B sleep bitmap, 180-B worn bitmap); days without wear are left out
//   SES:  n × (u16 day, u8 count, count × 10-B sessions)
//   MIN:  n × (u16 day, u8 block, u8 minutes, minutes × 6 B); a day has
//         store_min_blocks(its minutes) blocks, the last one shorter
//   DONE: u16 × 4 counts as in sent[]; send it with jdv_sync_cursor() as Cursor
int jdv_sync_next(JdvSyncIter *it, const JdvStoreState *st, uint8_t *buf, int cap, int *len);

// The phone's storage is full: send no more minute blocks.
void jdv_sync_skip_minutes(JdvSyncIter *it);

// The cursor the phone stores when DONE arrives: days before it never change
// again (yesterday and today are always sent again, D-10). Unchanged when
// minutes were skipped; never after hold.
uint16_t jdv_sync_cursor(const JdvSyncIter *it);
