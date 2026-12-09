// sync_pack.h: the sync messages' contents (DESIGN.md §6), protocol 1.
//
// Pure C like store.c: packs records from the store into message payloads, so
// the byte layout is tested on the host (test/test_sync.c) and against the
// phone's decoder (test/test_pkjs.js).
#pragma once

#include "store.h"

#define JDV_SYNC_PROTOCOL 1

enum {
  JDV_CMD_HELLO = 1,   // phone → watch: JS is ready (Seq = protocol)
  JDV_CMD_ACK = 2,     // phone → watch: Seq, Status; the META ack carries Cursor
  JDV_CMD_META = 10,   // watch → phone
  JDV_CMD_DAY = 11,
  JDV_CMD_BMP = 12,
  JDV_CMD_SES = 13,
  JDV_CMD_MIN = 14,
  JDV_CMD_DONE = 15,   // Cursor = the phone's next cursor
};

enum { JDV_ACK_OK = 0, JDV_ACK_FULL = 1, JDV_ACK_ERROR = 2 };

#define JDV_SYNC_AGAIN (-1)  // jdv_sync_next: nothing packed yet, call again
#define JDV_META_SIZE 18
#define JDV_BMP_REC (2 + 2 * JDV_BMP_BYTES)

// META payload (little-endian): u8 protocol, u8 algo version, u8 store schema,
// u8 source, u16 today, i16 UTC offset (minutes), u32 min_end, u32 persist
// max size, u16 app version.
int jdv_sync_meta(uint8_t *buf, const JdvStoreState *st, uint16_t today, int16_t utc_offset_min,
                  uint32_t persist_max, uint16_t app_version);

typedef struct {
  uint8_t cmd;          // next command to pack (DAY .. DONE), 0 = finished
  uint16_t from, today;
  uint32_t today_start;
  int day, block;       // position inside the current command
  bool minutes_skipped; // the phone's storage is full
  uint16_t sent[4];     // day records, bitmaps, session days, minute blocks
} JdvSyncIter;

// Starts after the phone's cursor: every day >= from (from = 0: everything).
void jdv_sync_begin(JdvSyncIter *it, uint16_t from, uint16_t today, uint32_t today_start);

// Packs the next message into buf (at most cap bytes, cap >= 512) and returns
// its command, 0 when finished, or JDV_SYNC_AGAIN when the lookup budget ran
// out before anything was packed. Each call does at most ~50 store lookups.
//   DAY:  n × 32-B day records
//   BMP:  n × (u16 day, 180-B sleep bitmap, 180-B worn bitmap); days without wear are left out
//   SES:  n × (u16 day, u8 count, count × 10-B sessions)
//   MIN:  n × (u16 day, u8 block, u8 minutes, minutes × 6 B)
//   DONE: u16 × 4 counts as in sent[]; send it with jdv_sync_cursor() as Cursor
int jdv_sync_next(JdvSyncIter *it, const JdvStoreState *st, uint8_t *buf, int cap, int *len);

// The phone's storage is full: send no more minute blocks.
void jdv_sync_skip_minutes(JdvSyncIter *it);

// The cursor the phone stores when DONE arrives: days before it never change
// again (yesterday and today are always sent again, D-10). Unchanged when
// minutes were skipped.
uint16_t jdv_sync_cursor(const JdvSyncIter *it);
