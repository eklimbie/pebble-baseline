// sync.h: sending the store to the phone (DESIGN.md §6), protocol 1.
//
// The phone's JS says HELLO when it is ready; once the build has finished
// (heavy persist writes and Bluetooth do not mix well) the watch sends META,
// the phone answers with its cursor, and the watch streams day records,
// bitmaps, sessions and minute blocks, one message in flight, each
// acknowledged after the phone has stored it. Only this watch's own data is
// sent (not demo data).
#pragma once

#include <pebble.h>

typedef enum {
  SYNC_IDLE,     // waiting for the build and the phone's HELLO
  SYNC_SENDING,  // META sent, records streaming
  SYNC_DONE,     // finished in this launch
  SYNC_FAILED,   // the phone stopped answering
  SYNC_DEMO,     // the app shows demo data: nothing is sent
} SyncPhase;

// Opens AppMessage. changed() is called on every phase change and message.
void sync_init(void (*changed)(void));
void sync_deinit(void);

// From the model: a build starts (a running sync stops: the store is about
// to change) or has finished (a sync starts if the phone is ready).
void sync_build_started(void);
void sync_build_finished(void);

SyncPhase sync_phase(void);
bool sync_phone_ready(void);  // the phone's JS said HELLO in this launch
int sync_percent(void);       // rough progress while SYNC_SENDING
void sync_status_text(char *buf, size_t n);  // the menu's Sync line
