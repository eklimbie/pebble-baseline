// sync.h: sending the store to the phone (DESIGN.md §6), protocol 2.
//
// The phone's JS says HELLO when it is ready; once the build has finished
// (heavy persist writes and Bluetooth do not mix well) the watch sends META,
// the phone answers with its cursor, and the watch streams day records,
// bitmaps, sessions and minute blocks, one message in flight, each
// acknowledged after the phone has stored it. Only this watch's own data is
// sent (not demo data). META also carries the settings (§8), so it goes out
// for demo data too; the phone's settings page sends SETTINGS back.
//
// In a launch (§3): step 3. sync_init (from init) opens AppMessage; sending
// starts once the build has finished (sync_build_finished) and the phone has
// said HELLO, and goes on from AppMessage and timer callbacks.
// Spec: §6 (protocol), §8 (settings on the wire); D-35, D-38, D-64, D-65, D-66,
// D-67, D-74, D-75.
// Owns: the message buffer while sending (send_meta … the end of the sync, a
// new build, or sync_deinit).
#pragma once

#include <pebble.h>

#include "model.h"

typedef enum {
  SYNC_IDLE,     // waiting for the build and the phone's HELLO
  SYNC_SENDING,  // META sent, records streaming
  SYNC_DONE,     // finished in this launch
  SYNC_FAILED,   // the phone stopped answering
  SYNC_DEMO,     // the app shows demo data: only META (the settings) was sent
} SyncPhase;

// Opens AppMessage. changed() is called on every phase change and message;
// settings_changed() after the phone's settings were applied and saved (old =
// the values before).
void sync_init(void (*changed)(void), void (*settings_changed)(const JdvSettings *old));
void sync_deinit(void);

// From the model: a build starts (a running sync stops: the store is about
// to change) or has finished (a sync starts if the phone is ready).
void sync_build_started(void);
void sync_build_finished(void);

// The settings changed on the watch (menu): META goes to the phone now if it
// is connected and idle, after the running exchange, or with the next sync.
void sync_settings_changed(void);

SyncPhase sync_phase(void);
bool sync_phone_ready(void);  // the phone's JS said HELLO in this launch
int sync_percent(void);       // rough progress while SYNC_SENDING
void sync_status_text(char *buf, size_t n);  // the menu's Sync line
