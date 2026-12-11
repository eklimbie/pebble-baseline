// sync.c: the watch side of sync (DESIGN.md §6): AppMessage, acks, retries.
// Overview, place in a launch and spec: sync.h.
#include "sync.h"

#include "model.h"
#include "prof.h"
#include "store.h"
#include "sync_pack.h"

#define INBOX_SIZE 128        // HELLO, ACK and SETTINGS
#define DICT_OVERHEAD 48      // dictionary header and the Cmd, Seq, Data, Cursor tuples
#define ACK_TIMEOUT_MS 10000
#define MAX_RETRIES 3         // after 0.5, 1 and 2 s

// C: the wscript passes the version from package.json as -D flags, as if
// these were #defined here (F-23). #error stops a build without them.
#if !defined(JDV_VERSION_MAJOR) || !defined(JDV_VERSION_MINOR) || !defined(JDV_VERSION_PATCH)
#error "JDV_VERSION_MAJOR, _MINOR and _PATCH come from the wscript"
#endif

static struct {
  SyncPhase phase;
  bool js_ready, built;
  void (*changed)(void);
  void (*settings_changed)(const JdvSettings *old);
  uint32_t outbox;         // opened outbox size
  bool settings_dirty;     // the watch's settings changed while sending
  uint32_t last_sync;      // from the store state, for the menu
  // While sending:
  bool meta_only;          // META alone (the settings): demo data, nothing stored, or a settings change
  SyncPhase after;         // the phase a META-only exchange ends in
  JdvStoreState st;
  JdvSyncIter it;
  uint8_t *buf;
  int cap, len;
  uint8_t cmd;             // command of the message in flight
  uint16_t seq;            // never reset: a late ack of an aborted sync does not match
  int retries;
  AppTimer *timer;         // ack timeout, retry or "pack again"
  int msgs;
  uint32_t bytes;
  time_t t0;
  uint16_t ms0;
} s;

static void notify(void) {
  if (s.changed) s.changed();
}

static void stop_timer(void) {
  if (s.timer) app_timer_cancel(s.timer);
  s.timer = NULL;
}

static void send_meta(bool only, SyncPhase after);

static void end(SyncPhase phase) {
  stop_timer();
  free(s.buf);
  s.buf = NULL;
  s.meta_only = false;
  s.phase = phase;
  if (s.settings_dirty && phase != SYNC_FAILED) {  // changed in the menu meanwhile
    s.settings_dirty = false;
    send_meta(true, phase);
    return;
  }
  notify();
}

// ------------------------------------------------------------ settings (§8)

static JdvWireSettings wire_settings(void) {
  const JdvSettings *g = &g_settings;
  return (JdvWireSettings){
    .flags = (uint8_t)((g->trends_only ? JDV_SET_TRENDS_ONLY : 0) | (g->paused ? JDV_SET_PAUSED : 0) |
                       (g->zone_fixed ? JDV_SET_ZONE_FIXED : 0) | (g->age60 ? JDV_SET_AGE60 : 0) |
                       (g->hide_nights ? JDV_SET_HIDE_NIGHTS : 0) | (g->rhr_note ? JDV_SET_RHR_NOTE : 0) |
                       (g->wake_on ? JDV_SET_WAKE_ON : 0)),
    .zone_low = g->zone_low,
    .zone_high = g->zone_high,
    .wake_min = g->wake_min,
  };
}

static void apply_settings(const Tuple *data) {
  JdvWireSettings w;
  if (!data || data->type != TUPLE_BYTE_ARRAY || !jdv_settings_unpack(data->value->data, data->length, &w)) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "settings: the phone sent invalid settings");
    return;
  }
  JdvSettings old = g_settings;
  g_settings.trends_only = (w.flags & JDV_SET_TRENDS_ONLY) != 0;
  g_settings.paused = (w.flags & JDV_SET_PAUSED) != 0;
  g_settings.zone_fixed = (w.flags & JDV_SET_ZONE_FIXED) != 0;
  g_settings.age60 = (w.flags & JDV_SET_AGE60) != 0;
  g_settings.hide_nights = (w.flags & JDV_SET_HIDE_NIGHTS) != 0;
  g_settings.rhr_note = (w.flags & JDV_SET_RHR_NOTE) != 0;
  g_settings.wake_on = (w.flags & JDV_SET_WAKE_ON) != 0;
  g_settings.zone_low = w.zone_low;
  g_settings.zone_high = w.zone_high;
  g_settings.wake_min = w.wake_min;
  settings_save();
  APP_LOG(APP_LOG_LEVEL_INFO, "settings: from the phone: flags %02x, zone %u-%u, wake %02d:%02d",
          w.flags, w.zone_low, w.zone_high, w.wake_min / 60, w.wake_min % 60);
  if (s.settings_changed) s.settings_changed(&old);
}

// The integer in a tuple; fallback if it is missing or not an integer (F-22).
static int32_t tuple_int(const Tuple *t, int32_t fallback) {
  if (!t || (t->type != TUPLE_INT && t->type != TUPLE_UINT)) return fallback;
  bool sig = t->type == TUPLE_INT;
  switch (t->length) {
    case 1: return sig ? t->value->int8 : t->value->uint8;
    case 2: return sig ? t->value->int16 : t->value->uint16;
    case 4: return t->value->int32;
    default: return fallback;
  }
}

static void send_current(void);

static void resend(void *ctx) {
  s.timer = NULL;
  send_current();
}

static void retry(const char *why, int code) {
  stop_timer();
  if (++s.retries > MAX_RETRIES) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "sync: %s (%d); giving up after message %d", why, code, s.msgs);
    end(s.meta_only ? s.after : SYNC_FAILED);
    return;
  }
  APP_LOG(APP_LOG_LEVEL_INFO, "sync: %s (%d); retry %d", why, code, s.retries);
  s.timer = app_timer_register(500u << (s.retries - 1), resend, NULL);
}

static void ack_timeout(void *ctx) {
  s.timer = NULL;
  retry("no ack", s.seq);
}

static void send_current(void) {
  DictionaryIterator *it;
  AppMessageResult r = app_message_outbox_begin(&it);
  if (r != APP_MSG_OK) { retry("outbox busy", r); return; }
  // These fail only if the outbox is too small for them (DICT_OVERHEAD).
  // Then nothing is sent: the phone must never ack a message without its
  // data (F-18).
  DictionaryResult d = dict_write_uint8(it, MESSAGE_KEY_Cmd, s.cmd);
  if (d == DICT_OK) d = dict_write_uint16(it, MESSAGE_KEY_Seq, s.seq);
  if (d == DICT_OK) d = dict_write_data(it, MESSAGE_KEY_Data, s.buf, (size_t)s.len);
  if (d == DICT_OK && s.cmd == JDV_CMD_DONE) {
    d = dict_write_uint16(it, MESSAGE_KEY_Cursor, jdv_sync_cursor(&s.it));
  }
  if (d != DICT_OK || dict_write_end(it) == 0) { retry("message not written", d); return; }
  r = app_message_outbox_send();
  if (r != APP_MSG_OK) { retry("send failed", r); return; }
  s.timer = app_timer_register(ACK_TIMEOUT_MS, ack_timeout, NULL);
}

static void next(void *ctx);

static void pack_next(void) {
  int len = 0;
  int cmd = jdv_sync_next(&s.it, &s.st, s.buf, s.cap, &len);
  if (cmd == JDV_SYNC_AGAIN) {  // the lookup budget ran out: let the UI breathe
    s.timer = app_timer_register(1, next, NULL);
    return;
  }
  if (cmd == 0) { end(SYNC_DONE); return; }  // DONE was acked already (not reached)
  s.cmd = (uint8_t)cmd;
  s.len = len;
  s.seq++;
  s.retries = 0;
  s.msgs++;
  s.bytes += (uint32_t)len;
  send_current();
  notify();
}

static void next(void *ctx) {
  s.timer = NULL;
  pack_next();
}

// The state of the shown source's store; false (and an empty state) if none.
static bool load_state(void) {
  if (store_get_state(&s.st, g_settings.source) && s.st.source == g_settings.source) return true;
  memset(&s.st, 0, sizeof(s.st));
  s.st.source = g_settings.source;
  return false;
}

// Sends META. only: META alone, which carries the settings, and then the
// phase becomes after; otherwise the records follow it.
static void send_meta(bool only, SyncPhase after) {
  s.meta_only = only;
  s.after = after;
  s.cap = only ? JDV_META_MAX : (int)s.outbox - DICT_OVERHEAD;
  s.buf = malloc((size_t)s.cap);
  if (!s.buf) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "sync: out of memory (%d B)", s.cap);
    s.meta_only = false;
    s.phase = only ? after : SYNC_FAILED;
    notify();
    return;
  }
  time_t now = time(NULL);
  struct tm *lt = localtime(&now);
  int16_t off_min = (int16_t)(lt->tm_gmtoff / 60);
  uint16_t today = tz_day_of(&g_tz, (uint32_t)now);  // the app's day, as the build's (D-111)
  jdv_sync_begin(&s.it, 0, today, &g_tz);
  JdvWireSettings set = wire_settings();
  s.cmd = JDV_CMD_META;
  // The app's storage limit on this firmware (§2; 1 MiB on the Time 2, S8).
  uint32_t persist_max = (uint32_t)persist_get_max_size();
  s.len = jdv_sync_meta(s.buf, &s.st, today, off_min, persist_max,
                        (uint16_t)(JDV_VERSION_MAJOR << 8 | JDV_VERSION_MINOR), JDV_VERSION_PATCH, &set,
                        &g_tz);
  s.seq++;
  s.retries = 0;
  s.msgs = 1;
  s.bytes = (uint32_t)s.len;
  time_ms(&s.t0, &s.ms0);
  s.phase = SYNC_SENDING;
  if (!only) {
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: start; outbox %lu B, heap free %u", (unsigned long)s.outbox,
            (unsigned)heap_bytes_free());
  }
  send_current();
  notify();
}

static void start(void) {
  if (s.phase != SYNC_IDLE || !s.js_ready || !s.built) return;
  s.settings_dirty = false;  // META carries the current settings
  bool have = load_state();
  if (g_settings.source != JDV_SRC_WATCH) {
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: demo data is not sent (settings only)");
    send_meta(true, SYNC_DEMO);
  } else if (!have) {
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: nothing stored yet (settings only)");
    send_meta(true, SYNC_DONE);
  } else {
    send_meta(false, SYNC_DONE);
  }
}

static void on_ack(int seq, int status, int cursor) {
  if (s.phase != SYNC_SENDING || seq != s.seq) return;  // late or for an aborted sync
  stop_timer();
  if (s.cmd == JDV_CMD_META && s.meta_only) {
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: settings sent (status %d)", status);
    end(s.after);
    return;
  }
  if (s.cmd == JDV_CMD_META) {
    if (status != JDV_ACK_OK) {
      APP_LOG(APP_LOG_LEVEL_WARNING, "sync: the phone refused (status %d)", status);
      end(SYNC_FAILED);
      return;
    }
    if (cursor < 0) cursor = 0;
    // A cursor after today is not believed (a phone bug, or data from another
    // watch): everything is sent, and the minutes are kept 45 days (F-15).
    if (cursor > s.it.today) {
      APP_LOG(APP_LOG_LEVEL_WARNING, "sync: the phone's cursor %d is after today; sending everything",
              cursor);
      cursor = 0;
    }
    // A new phone, or one that lost its data, keeps the minutes longer (§5).
    if (cursor < s.st.synced_day) s.st.synced_day = (uint16_t)cursor;
    jdv_sync_begin(&s.it, (uint16_t)cursor, s.it.today, &g_tz);
    s.it.hold = g_model->redo_day;  // F-01
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: the phone has days before %d", cursor);
    pack_next();
    return;
  }
  if (s.cmd == JDV_CMD_DONE) {
    s.st.synced_day = jdv_sync_cursor(&s.it);
    s.st.last_sync = (uint32_t)time(NULL);
    s.last_sync = s.st.last_sync;
    store_put_state(&s.st);
    time_t t1;
    uint16_t ms1;
    time_ms(&t1, &ms1);
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: done; %d messages, %lu B in %d ms: %u days, %u bitmaps, "
            "%u session days, %u minute blocks%s",
            s.msgs, (unsigned long)s.bytes, (int)((t1 - s.t0) * 1000 + ms1 - s.ms0), s.it.sent[0],
            s.it.sent[1], s.it.sent[2], s.it.sent[3],
            s.it.minutes_skipped ? " (phone full: minutes skipped)" : "");
    prof_log(PROF_S_OTHER, "sync");  // and anything else outside the build since launch
    end(SYNC_DONE);
    return;
  }
  if (status == JDV_ACK_FULL && s.cmd == JDV_CMD_MIN) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "sync: the phone's storage is full; no more minutes");
    jdv_sync_skip_minutes(&s.it);
  } else if (status != JDV_ACK_OK) {
    retry("phone error", status);
    return;
  }
  pack_next();
}

static void inbox_received(DictionaryIterator *it, void *ctx) {
  int cmd = (int)tuple_int(dict_find(it, MESSAGE_KEY_Cmd), -1);
  if (cmd == JDV_CMD_HELLO) {
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: phone ready (protocol %d)",
            (int)tuple_int(dict_find(it, MESSAGE_KEY_Seq), 0));
    s.js_ready = true;
    if (s.phase == SYNC_SENDING) {  // the phone's JS restarted: begin again
      stop_timer();
      free(s.buf);
      s.buf = NULL;
      s.meta_only = false;
      s.phase = SYNC_IDLE;
    }
    if (s.phase == SYNC_FAILED) s.phase = SYNC_IDLE;
    start();
    notify();
  } else if (cmd == JDV_CMD_SETTINGS) {
    apply_settings(dict_find(it, MESSAGE_KEY_Data));
  } else if (cmd == JDV_CMD_ACK) {
    on_ack((int)tuple_int(dict_find(it, MESSAGE_KEY_Seq), -1),
           (int)tuple_int(dict_find(it, MESSAGE_KEY_Status), -1),  // none: an error (F-22)
           (int)tuple_int(dict_find(it, MESSAGE_KEY_Cursor), 0));
  }
}

static void inbox_dropped(AppMessageResult reason, void *ctx) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "sync: inbox dropped (%d)", reason);
}

static void outbox_failed(DictionaryIterator *it, AppMessageResult reason, void *ctx) {
  if (s.phase == SYNC_SENDING) retry("not delivered", reason);
}

void sync_init(void (*changed)(void), void (*settings_changed)(const JdvSettings *old)) {
  s.changed = changed;
  s.settings_changed = settings_changed;
  JdvStoreState st;
  if (store_get_state(&st, JDV_SRC_WATCH) && st.source == JDV_SRC_WATCH) s.last_sync = st.last_sync;
  // Pebble: AppMessage calls these callbacks (main.c explains them) when a
  // message from the phone arrives, when one is lost for want of room, and
  // when one of ours fails. Registered before app_message_open(), as the SDK
  // recommends, so the first message is not refused unseen.
  app_message_register_inbox_received(inbox_received);
  app_message_register_inbox_dropped(inbox_dropped);
  app_message_register_outbox_failed(outbox_failed);
  s.outbox = app_message_outbox_size_maximum();
  AppMessageResult r = app_message_open(INBOX_SIZE, s.outbox);
  if (r != APP_MSG_OK) {
    s.outbox = 2048;
    r = app_message_open(INBOX_SIZE, s.outbox);
  }
  if (r != APP_MSG_OK) APP_LOG(APP_LOG_LEVEL_ERROR, "sync: app_message_open %d", r);
}

void sync_deinit(void) {
  stop_timer();
  free(s.buf);
  s.buf = NULL;
  app_message_deregister_callbacks();
}

void sync_build_started(void) {
  s.built = false;
  if (s.phase == SYNC_SENDING) APP_LOG(APP_LOG_LEVEL_INFO, "sync: stopped for a new build");
  if (s.phase != SYNC_DONE) {
    stop_timer();
    free(s.buf);
    s.buf = NULL;
    s.meta_only = false;
    s.phase = SYNC_IDLE;
  }
}

void sync_settings_changed(void) {
  if (s.phase == SYNC_SENDING) {
    s.settings_dirty = true;  // sent when this exchange ends
    return;
  }
  if (!s.js_ready || !s.built || s.phase == SYNC_IDLE) return;  // META goes with the next sync
  if (s.phase == SYNC_FAILED) {  // try the whole sync again
    s.phase = SYNC_IDLE;
    start();
    return;
  }
  load_state();
  send_meta(true, s.phase);
}

void sync_build_finished(void) {
  s.built = true;
  start();
}

SyncPhase sync_phase(void) { return s.phase; }

bool sync_phone_ready(void) { return s.js_ready; }

int sync_percent(void) {
  if (s.phase == SYNC_DONE) return 100;
  if (s.phase != SYNC_SENDING) return 0;
  if (s.meta_only) return 99;
  switch (s.it.cmd) {
    case JDV_CMD_DAY: return 2;
    case JDV_CMD_BMP: return 5;
    case JDV_CMD_SES: return 15;
    case JDV_CMD_MIN: {
      int lo = s.it.from, hi = s.it.today;
      if (s.st.oldest[JDV_KIND_MIN] != JDV_NO_DAY && s.st.oldest[JDV_KIND_MIN] > lo) lo = s.st.oldest[JDV_KIND_MIN];
      if (hi < lo) return 20;  // no minute day up to today (the date moved back, F-14)
      int d = s.it.day < lo ? lo : s.it.day;
      return 20 + 78 * (d - lo) / (hi - lo + 1);
    }
    default: return 99;
  }
}

void sync_status_text(char *buf, size_t n) {
  char ago[20];
  if (g_settings.source != JDV_SRC_WATCH) {
    snprintf(buf, n, "Demo data is not sent");
  } else if (s.phase == SYNC_SENDING && !s.meta_only) {
    snprintf(buf, n, "Sending to phone… %d%%", sync_percent());
  } else if (s.phase == SYNC_FAILED) {
    snprintf(buf, n, "Phone did not answer");
  } else if (s.last_sync) {
    jdv_fmt_ago(ago, sizeof(ago), (int32_t)(time(NULL) - (time_t)s.last_sync));
    snprintf(buf, n, "Last synced %s", ago);
  } else if (!s.js_ready) {
    snprintf(buf, n, "Not synced yet");
  } else {
    snprintf(buf, n, "Waiting for the data…");
  }
}
