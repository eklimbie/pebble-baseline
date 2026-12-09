// sync.c: the watch side of sync (DESIGN.md §6): AppMessage, acks, retries.
#include "sync.h"

#include "model.h"
#include "store.h"
#include "sync_pack.h"

#define INBOX_SIZE 128        // HELLO and ACK only
#define DICT_OVERHEAD 48      // dictionary header and the Cmd, Seq, Data, Cursor tuples
#define ACK_TIMEOUT_MS 10000
#define MAX_RETRIES 3         // after 0.5, 1 and 2 s
#define PERSIST_MAX (1024 * 1024)  // §2
#define APP_VERSION 0x0001    // 0.1 (major << 8 | minor)

static struct {
  SyncPhase phase;
  bool js_ready, built;
  void (*changed)(void);
  uint32_t outbox;         // opened outbox size
  uint32_t last_sync;      // from the store state, for the menu
  // While sending:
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

static void end(SyncPhase phase) {
  stop_timer();
  free(s.buf);
  s.buf = NULL;
  s.phase = phase;
  notify();
}

static int32_t tuple_int(const Tuple *t, int32_t fallback) {
  if (!t) return fallback;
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
    end(SYNC_FAILED);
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
  dict_write_uint8(it, MESSAGE_KEY_Cmd, s.cmd);
  dict_write_uint16(it, MESSAGE_KEY_Seq, s.seq);
  dict_write_data(it, MESSAGE_KEY_Data, s.buf, (size_t)s.len);
  if (s.cmd == JDV_CMD_DONE) dict_write_uint16(it, MESSAGE_KEY_Cursor, jdv_sync_cursor(&s.it));
  dict_write_end(it);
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

static void start(void) {
  if (s.phase != SYNC_IDLE || !s.js_ready || !s.built) return;
  if (g_settings.source != JDV_SRC_WATCH) {
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: demo data is not sent");
    s.phase = SYNC_DEMO;
    notify();
    return;
  }
  if (!store_get_state(&s.st, JDV_SRC_WATCH) || s.st.source != JDV_SRC_WATCH) {
    APP_LOG(APP_LOG_LEVEL_INFO, "sync: nothing stored yet");
    s.phase = SYNC_DONE;
    notify();
    return;
  }
  s.cap = (int)s.outbox - DICT_OVERHEAD;
  s.buf = malloc((size_t)s.cap);
  if (!s.buf) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "sync: out of memory (%d B)", s.cap);
    s.phase = SYNC_FAILED;
    notify();
    return;
  }
  time_t now = time(NULL);
  struct tm *lt = localtime(&now);
  int16_t off_min = (int16_t)(lt->tm_gmtoff / 60);
  uint16_t today = jdv_day_index(lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday);
  jdv_sync_begin(&s.it, 0, today, (uint32_t)time_start_of_today());
  s.cmd = JDV_CMD_META;
  s.len = jdv_sync_meta(s.buf, &s.st, today, off_min, PERSIST_MAX, APP_VERSION);
  s.seq++;
  s.retries = 0;
  s.msgs = 1;
  s.bytes = (uint32_t)s.len;
  time_ms(&s.t0, &s.ms0);
  s.phase = SYNC_SENDING;
  APP_LOG(APP_LOG_LEVEL_INFO, "sync: start; outbox %lu B, heap free %u", (unsigned long)s.outbox,
          (unsigned)heap_bytes_free());
  send_current();
  notify();
}

static void on_ack(int seq, int status, int cursor) {
  if (s.phase != SYNC_SENDING || seq != s.seq) return;  // late or for an aborted sync
  stop_timer();
  if (s.cmd == JDV_CMD_META) {
    if (status != JDV_ACK_OK) {
      APP_LOG(APP_LOG_LEVEL_WARNING, "sync: the phone refused (status %d)", status);
      end(SYNC_FAILED);
      return;
    }
    if (cursor < 0) cursor = 0;
    // A new phone, or one that lost its data, keeps the minutes longer (§5).
    if (cursor < s.st.synced_day) s.st.synced_day = (uint16_t)cursor;
    jdv_sync_begin(&s.it, (uint16_t)cursor, s.it.today, s.it.today_start);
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
      s.phase = SYNC_IDLE;
    }
    if (s.phase == SYNC_FAILED) s.phase = SYNC_IDLE;
    start();
    notify();
  } else if (cmd == JDV_CMD_ACK) {
    on_ack((int)tuple_int(dict_find(it, MESSAGE_KEY_Seq), -1),
           (int)tuple_int(dict_find(it, MESSAGE_KEY_Status), JDV_ACK_OK),
           (int)tuple_int(dict_find(it, MESSAGE_KEY_Cursor), 0));
  }
}

static void inbox_dropped(AppMessageResult reason, void *ctx) {
  APP_LOG(APP_LOG_LEVEL_WARNING, "sync: inbox dropped (%d)", reason);
}

static void outbox_failed(DictionaryIterator *it, AppMessageResult reason, void *ctx) {
  if (s.phase == SYNC_SENDING) retry("not delivered", reason);
}

void sync_init(void (*changed)(void)) {
  s.changed = changed;
  JdvStoreState st;
  if (store_get_state(&st, JDV_SRC_WATCH) && st.source == JDV_SRC_WATCH) s.last_sync = st.last_sync;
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
    s.phase = SYNC_IDLE;
  }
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
  switch (s.it.cmd) {
    case JDV_CMD_DAY: return 2;
    case JDV_CMD_BMP: return 5;
    case JDV_CMD_SES: return 15;
    case JDV_CMD_MIN: {
      int lo = s.it.from, hi = s.it.today;
      if (s.st.oldest[JDV_KIND_MIN] != JDV_NO_DAY && s.st.oldest[JDV_KIND_MIN] > lo) lo = s.st.oldest[JDV_KIND_MIN];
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
  } else if (s.phase == SYNC_SENDING) {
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
