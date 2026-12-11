// probe.c: answers the hardware spikes of docs/spikes.md on a Pebble Time 2.
//
// On launch (after a 3 s pause so `pebble logs` can attach): S8 (persist),
// S3 sizes, health accessibility, S4 (minute-history cost, lag and reach), S5
// (HR samples per night), S6 (the newest 45 minutes of steps/VMC). Results
// show on screen and in the app log.
// v3: prints the time range each history call actually returned.
//   Select:       S3 throughput (needs the phone connected; JS counts too)
//   Hold Select:  S7, schedule a wakeup in 2 minutes and exit
//   Hold Down:    S8b, persist read/write time with 1,610 values stored
// Throwaway code: not part of the app.
#include <pebble.h>

#define TEXT_MAX 7000
#define S3_PER_SIZE (64 * 1024)

static Window *s_win;
static ScrollLayer *s_scroll;
static TextLayer *s_tl;
static char s_text[TEXT_MAX];
static int s_len;
static bool s_follow = true;  // scroll to the newest line while probes run
static time_t s_launch_t;
static uint16_t s_launch_ms;

static void out_line(const char *line) {
  APP_LOG(APP_LOG_LEVEL_INFO, "%s", line);
  int n = (int)strlen(line);
  if (s_len + n + 2 >= TEXT_MAX) return;
  memcpy(s_text + s_len, line, (size_t)n);
  s_len += n;
  s_text[s_len++] = '\n';
  s_text[s_len] = '\0';
  if (s_tl) {
    // The buffer pointer never changes, so the TextLayer keeps its cached
    // layout: measure the text ourselves and resize the layer.
    text_layer_set_text(s_tl, s_text);
    GSize sz = graphics_text_layout_get_content_size(
        s_text, fonts_get_system_font(FONT_KEY_GOTHIC_14), GRect(0, 0, 196, 30000),
        GTextOverflowModeWordWrap, GTextAlignmentLeft);
    text_layer_set_size(s_tl, GSize(196, sz.h + 10));
    layer_mark_dirty(text_layer_get_layer(s_tl));
    scroll_layer_set_content_size(s_scroll, GSize(200, sz.h + 20));
    if (s_follow && sz.h + 20 > 228) {  // show the newest line while running
      scroll_layer_set_content_offset(s_scroll, GPoint(0, 228 - (sz.h + 20)), false);
    }
  }
}

#define OUT(...)                                    \
  do {                                              \
    char _l[160];                                   \
    snprintf(_l, sizeof(_l), __VA_ARGS__);          \
    out_line(_l);                                   \
  } while (0)

static int ms_since(time_t t0, uint16_t m0) {
  time_t t;
  uint16_t m;
  time_ms(&t, &m);
  return (int)((t - t0) * 1000 + m - m0);
}

static void hhmm(char *buf, size_t n, time_t t) {
  struct tm *lt = localtime(&t);
  strftime(buf, n, "%H:%M", lt);
}

static void dhm(char *buf, size_t n, time_t t) {  // "07 Dec 12:00"
  struct tm *lt = localtime(&t);
  strftime(buf, n, "%d %b %H:%M", lt);
}

// ------------------------------------------------------------ S8

static void probe_persist(void) {
  OUT("S8 persist_get_max_size: %d B", (int)persist_get_max_size());
  static uint8_t buf[256], rd[256];
  for (int i = 0; i < 256; i++) buf[i] = (uint8_t)i;
  time_t t0;
  uint16_t m0;
  time_ms(&t0, &m0);
  int ok = 0;
  for (int i = 0; i < 35; i++) {
    buf[0] = (uint8_t)i;
    if (persist_write_data(0x7F000000 + i, buf, 256) == 256) ok++;
  }
  int w = ms_since(t0, m0);
  time_ms(&t0, &m0);
  int good = 0;
  for (int i = 0; i < 35; i++) {
    if (persist_read_data(0x7F000000 + i, rd, 256) == 256 && rd[0] == i && rd[255] == 255) good++;
  }
  int r = ms_since(t0, m0);
  for (int i = 0; i < 35; i++) persist_delete(0x7F000000 + i);
  OUT("S8 35x256 B: write %d ms (%d ok), read %d ms (%d ok)", w, ok, r, good);
}

// ------------------------------------------------------------ S8b (Down)
//
// Persist cost with a store the size of the app's (45 days x 35 minute
// values): fills it, times reads and writes at that size, then deletes
// everything again. Works in slices of 7 values with pauses, so Bluetooth
// and the screen keep running (v3 wrote 35 at once and the log dropped).

#define S8B_DAYS 46
#define S8B_SLICE 7
#define S8B_KEY(d, b) (0x01000000u | ((uint32_t)(d) << 8) | (uint32_t)(b))
enum { S8B_IDLE, S8B_FILL, S8B_DELETE };
static int s_8b_phase = S8B_IDLE;
static int s_8b_day, s_8b_block, s_8b_day_ms, s_8b_total_ms;

static int s8b_time_reads(int day, int count, bool *ok) {
  static uint8_t rd[256];
  time_t t0; uint16_t m0;
  time_ms(&t0, &m0);
  int good = 0;
  for (int b = 0; b < count; b++) if (persist_read_data(S8B_KEY(day, b), rd, 252) == 252) good++;
  if (ok) *ok = good == count;
  return ms_since(t0, m0);
}

static void s8b_step(void *ctx);

static void s8b_measure_full(void) {
  static uint8_t buf[252];
  bool ok1, ok2;
  int r_new = s8b_time_reads(S8B_DAYS - 1, 35, &ok1);
  int r_old = s8b_time_reads(0, 35, &ok2);
  int r_none = s8b_time_reads(S8B_DAYS + 5, 35, NULL);
  OUT("S8b full (%d values): 35 reads newest %d ms, oldest %d ms, absent %d ms%s",
      S8B_DAYS * 35, r_new, r_old, r_none, ok1 && ok2 ? "" : " (READ ERRORS)");
  time_t t0; uint16_t m0;
  time_ms(&t0, &m0);
  for (int b = 0; b < S8B_SLICE; b++) {
    buf[0] = 0; buf[1] = (uint8_t)b;
    persist_write_data(S8B_KEY(0, b), buf, sizeof(buf));
  }
  OUT("S8b full: rewrite %d values %d ms; filling took %d ms in all", S8B_SLICE, ms_since(t0, m0),
      s_8b_total_ms);
}

static void s8b_step(void *ctx) {
  static uint8_t buf[252];
  time_t t0; uint16_t m0;
  time_ms(&t0, &m0);
  for (int i = 0; i < S8B_SLICE && s_8b_block < 35; i++, s_8b_block++) {
    if (s_8b_phase == S8B_FILL) {
      buf[0] = (uint8_t)s_8b_day; buf[1] = (uint8_t)s_8b_block;
      if (persist_write_data(S8B_KEY(s_8b_day, s_8b_block), buf, sizeof(buf)) != (int)sizeof(buf)) {
        OUT("S8b write failed at day %d block %d", s_8b_day, s_8b_block);
      }
    } else {
      persist_delete(S8B_KEY(s_8b_day, s_8b_block));
    }
  }
  s_8b_day_ms += ms_since(t0, m0);
  if (s_8b_block >= 35) {  // a day done
    bool fill = s_8b_phase == S8B_FILL;
    if (s_8b_day == 0 || s_8b_day == 22 || s_8b_day == S8B_DAYS - 1) {
      OUT("S8b %s day %d: 35 values %d ms (%d stored)", fill ? "write" : "delete", s_8b_day,
          s_8b_day_ms, fill ? (s_8b_day + 1) * 35 : (S8B_DAYS - s_8b_day - 1) * 35);
    }
    s_8b_total_ms += s_8b_day_ms;
    s_8b_day_ms = 0;
    s_8b_block = 0;
    if (++s_8b_day >= S8B_DAYS) {
      if (fill) {
        s8b_measure_full();
        s_8b_phase = S8B_DELETE;
        s_8b_day = 0;
        s_8b_total_ms = 0;
      } else {
        OUT("S8b deleting took %d ms in all. Done.", s_8b_total_ms);
        s_8b_phase = S8B_IDLE;
        return;
      }
    }
  }
  app_timer_register(40, s8b_step, NULL);
}

static void down_click(ClickRecognizerRef r, void *ctx) {
  if (s_8b_phase != S8B_IDLE) return;
  OUT("S8b filling %d values (%d KB), %d at a time...", S8B_DAYS * 35, S8B_DAYS * 35 * 252 / 1024,
      S8B_SLICE);
  s_8b_phase = S8B_FILL;
  s_8b_day = s_8b_block = s_8b_day_ms = s_8b_total_ms = 0;
  s8b_step(NULL);
}

// ------------------------------------------------------------ S4–S6 steps
//
// Each step does a bounded slice of work and returns; the runner yields to
// the event loop between slices so results appear one by one and the app
// stays responsive while the OS reads a large health history.

static HealthMinuteData *s_buf;  // 1440 records
static int s_k;                  // progress inside a chunked step

static int count_valid(uint32_t n, int *steps) {
  int valid = 0;
  for (uint32_t i = 0; i < n; i++) {
    if (!s_buf[i].is_invalid) { valid++; if (steps) *steps += s_buf[i].steps; }
  }
  return valid;
}

#define AV(m) ((int)(m))  // raw mask: 1 available, 2 no permission, 4 not supported, 8 no samples

static bool step_access(void) {
  time_t now = time(NULL), today = time_start_of_today();
  OUT("Access masks (1 ok, 2 no perm, 4 unsupported, 8 no samples):");
  OUT("  steps sum today %d, sleep sum since yesterday %d",
      AV(health_service_metric_accessible(HealthMetricStepCount, today, now)),
      AV(health_service_metric_accessible(HealthMetricSleepSeconds, today - 86400, now)));
  OUT("  HR sum today %d (v2 check)",
      AV(health_service_metric_accessible(HealthMetricHeartRateBPM, today, now)));
  OUT("  HR avg today %d, avg last night %d, avg now %d",
      AV(health_service_metric_aggregate_averaged_accessible(HealthMetricHeartRateBPM, today, now,
                                                             HealthAggregationAvg, HealthServiceTimeScopeOnce)),
      AV(health_service_metric_aggregate_averaged_accessible(HealthMetricHeartRateBPM, today - 6 * 3600,
                                                             today + 8 * 3600, HealthAggregationAvg,
                                                             HealthServiceTimeScopeOnce)),
      AV(health_service_metric_aggregate_averaged_accessible(HealthMetricHeartRateBPM, now, now,
                                                             HealthAggregationAvg, HealthServiceTimeScopeOnce)));
  OUT("  HR peek now: %d bpm", (int)health_service_peek_current_value(HealthMetricHeartRateBPM));
  return true;
}

// S4 lag: ask for today up to now; the returned end is the newest minute the OS has.
static time_t s_newest;

static bool step_today(void) {
  time_t now = time(NULL), today = time_start_of_today();
  time_t a = today, b = now;
  uint32_t n = health_service_get_minute_history(s_buf, 1440, &a, &b);
  char s1[8], s2[8], s3[8];
  hhmm(s1, sizeof(s1), a);
  hhmm(s2, sizeof(s2), b);
  hhmm(s3, sizeof(s3), now);
  if (!n) {
    OUT("S4 today: 0 records (now %s)", s3);
    s_newest = 0;
    return true;
  }
  s_newest = b;
  OUT("S4 today: %lu rec, returned %s-%s, now %s: lag %d min", (unsigned long)n, s1, s2, s3,
      (int)((now - b) / 60));
  return true;
}

static bool step_one_call(void) {
  time_t today = time_start_of_today();
  time_t a = today - 86400, b = today;
  time_t t0; uint16_t m0;
  time_ms(&t0, &m0);
  uint32_t n = health_service_get_minute_history(s_buf, 1440, &a, &b);
  int ms = ms_since(t0, m0);
  char s1[16], s2[16];
  dhm(s1, sizeof(s1), a);
  dhm(s2, sizeof(s2), b);
  OUT("S4 one call for yesterday: %lu rec in %d ms", (unsigned long)n, ms);
  if (n) OUT("  got %s - %s", s1, s2);
  return true;
}

static bool step_full_day(void) {  // how long a whole day takes, call by call
  time_t today = time_start_of_today();
  time_t t = today - 86400, end = today;
  int calls = 0, recs = 0;
  time_t t0; uint16_t m0;
  time_ms(&t0, &m0);
  while (t < end && calls < 1440) {
    time_t a = t, b = end;
    uint32_t n = health_service_get_minute_history(s_buf, 1440, &a, &b);
    calls++;
    if (!n) { t += 3600; continue; }
    recs += (int)n;
    t = b > t ? b : t + 60;
  }
  OUT("S4 all of yesterday: %d records in %d calls, %d ms", recs, calls, ms_since(t0, m0));
  return true;
}

static bool step_back(void) {  // one probe per call
  static const int BACK[] = { 1, 2, 3, 7, 10, 14, 21, 30, 45, 60, 90 };
  time_t today = time_start_of_today();
  time_t a = today - BACK[s_k] * 86400 + 12 * 3600, b = a + 3600;
  time_t ra = a;
  uint32_t n = health_service_get_minute_history(s_buf, 60, &a, &b);
  int steps = 0, valid = count_valid(n, &steps);
  if (!n) {
    OUT("S4 %2d d ago 12-13h: 0 rec", BACK[s_k]);
  } else {
    char s1[16], s2[8];
    dhm(s1, sizeof(s1), a);
    hhmm(s2, sizeof(s2), b);
    OUT("S4 %2d d ago 12-13h: %lu rec, %d valid, %d steps, got %s-%s%s", BACK[s_k],
        (unsigned long)n, valid, steps, s1, s2, (a >= ra && a < ra + 3600) ? "" : " OUTSIDE");
  }
  if (++s_k < (int)ARRAY_LENGTH(BACK)) return false;
  s_k = 0;
  return true;
}

static int s_oldest, s_moved;

static bool step_oldest(void) {  // 10 days per call, 120 days back
  time_t today = time_start_of_today();
  for (int i = 0; i < 10; i++) {
    int k = ++s_k;
    time_t ra = today - k * 86400 + 12 * 3600, a = ra, b = ra + 3600;
    uint32_t n = health_service_get_minute_history(s_buf, 60, &a, &b);
    if (n && a >= ra && a < ra + 3600 && count_valid(n, NULL)) s_oldest = k;
    else if (n && (a < ra || a >= ra + 3600)) s_moved++;
  }
  if (s_k < 120) return false;
  OUT("S4 oldest day with data (of 120): %d d ago", s_oldest);
  OUT("S4 days that returned other times: %d", s_moved);
  s_k = 0;
  return true;
}

typedef struct { time_t s, e; } Span;
static Span s_sl[32];
static int s_nsl;
static time_t s_oldest_sleep;

static bool sleep_cb(HealthActivity act, time_t s, time_t e, void *ctx) {
  if (s_nsl < 32) s_sl[s_nsl++] = (Span){ s, e };
  return true;
}

static bool oldest_cb(HealthActivity act, time_t s, time_t e, void *ctx) {
  s_oldest_sleep = s;
  return false;  // iterating forward: the first one is the oldest
}

static bool step_oldest_sleep(void) {
  time_t now = time(NULL), today = time_start_of_today();
  s_oldest_sleep = 0;
  health_service_activities_iterate(HealthActivitySleep, today - 120 * 86400, now,
                                    HealthIterationDirectionFuture, oldest_cb, NULL);
  OUT("S4 oldest sleep session: %d days ago",
      s_oldest_sleep ? (int)((today - s_oldest_sleep) / 86400) + 1 : -1);
  return true;
}

static bool step_night(void) {  // S5: one night per call, 6 nights ago .. last night
  time_t today = time_start_of_today();
  time_t day = today - (6 - s_k) * 86400;
  char date[16];
  strftime(date, sizeof(date), "%a %d", localtime(&day));
  s_nsl = 0;
  health_service_activities_iterate(HealthActivitySleep, day - 14 * 3600, day + 14 * 3600,
                                    HealthIterationDirectionFuture, sleep_cb, NULL);
  // Merge sessions across gaps <= 60 min; main = longest period ending this date.
  time_t best_s = 0, best_e = 0, ps = 0, pe = 0;
  for (int i = 0; i <= s_nsl; i++) {
    if (i < s_nsl && pe && s_sl[i].s <= pe + 3600) {
      if (s_sl[i].e > pe) pe = s_sl[i].e;
      continue;
    }
    if (pe > day && pe <= day + 86400 && pe - ps > best_e - best_s) { best_s = ps; best_e = pe; }
    if (i < s_nsl) { ps = s_sl[i].s; pe = s_sl[i].e; }
  }
  if (!best_e) {
    OUT("S5 %s: no main sleep (%d sessions)", date, s_nsl);
  } else {
    int samples = 0, valid = 0, calls = 0;
    uint16_t hist[256];
    memset(hist, 0, sizeof(hist));
    time_t t = best_s;
    while (t < best_e && calls < 1440) {
      time_t a = t, b = best_e;
      uint32_t n = health_service_get_minute_history(s_buf, 1440, &a, &b);
      calls++;
      if (!n) break;
      for (uint32_t i = 0; i < n; i++) {
        if (s_buf[i].is_invalid) continue;
        valid++;
        if (s_buf[i].heart_rate_bpm) { samples++; hist[s_buf[i].heart_rate_bpm]++; }
      }
      if (b <= t) break;
      t = b;
    }
    int p10 = 0, rank = (samples + 9) / 10, seen = 0;
    for (int v = 0; v < 256 && samples; v++) { seen += hist[v]; if (seen >= rank) { p10 = v; break; } }
    char s1[8], s2[8];
    hhmm(s1, sizeof(s1), best_s);
    hhmm(s2, sizeof(s2), best_e);
    OUT("S5 %s %s-%s %d min: %d HR samples, %d valid min, P10 %d", date, s1, s2,
        (int)((best_e - best_s) / 60), samples, valid, p10);
  }
  if (++s_k < 7) return false;
  s_k = 0;
  return true;
}

static bool step_recent(void) {  // S6: the newest 45 minutes the OS has
  if (!s_newest) { OUT("S6 skipped: no minutes today yet"); return true; }
  time_t a = s_newest - 45 * 60, b = s_newest;
  uint32_t n = health_service_get_minute_history(s_buf, 45, &a, &b);
  OUT("S6 newest %lu minutes (time steps vmc hr):", (unsigned long)n);
  for (uint32_t i = 0; i < n; i++) {
    char t[8];
    hhmm(t, sizeof(t), a + (time_t)i * 60);
    OUT("%s %3d %5d %3d%s", t, s_buf[i].steps, s_buf[i].vmc, s_buf[i].heart_rate_bpm,
        s_buf[i].is_invalid ? " inv" : "");
  }
  return true;
}

// ------------------------------------------------------------ S3

static const uint16_t SIZES[] = { 256, 512, 1024, 0 };  // 0 = outbox maximum
static uint8_t *s_payload;
static int s_size_i = -1, s_sent, s_seq, s_fail, s_data_len;
static bool s_done_pending;
static time_t s_t0;
static uint16_t s_m0;

static void send_next(void *ctx);

static void start_size(void) {
  if (s_size_i >= (int)ARRAY_LENGTH(SIZES)) {
    OUT("S3 done");
    s_size_i = -1;
    return;
  }
  uint32_t max = app_message_outbox_size_maximum();
  uint32_t msg = SIZES[s_size_i] ? SIZES[s_size_i] : max;
  if (msg > max) msg = max;
  s_data_len = (int)msg - (int)dict_calc_buffer_size(3, sizeof(int32_t), sizeof(int32_t), 0);
  s_sent = 0;
  s_fail = 0;
  time_ms(&s_t0, &s_m0);
  send_next(NULL);
}

static void send_next(void *ctx) {
  DictionaryIterator *it;
  if (app_message_outbox_begin(&it) != APP_MSG_OK) { app_timer_register(100, send_next, NULL); return; }
  if (s_sent >= S3_PER_SIZE) {
    dict_write_int32(it, MESSAGE_KEY_Cmd, 15);
    dict_write_int32(it, MESSAGE_KEY_Seq, s_data_len);
    s_done_pending = true;
  } else {
    dict_write_int32(it, MESSAGE_KEY_Cmd, 14);
    dict_write_int32(it, MESSAGE_KEY_Seq, s_seq++);
    dict_write_data(it, MESSAGE_KEY_Data, s_payload, (size_t)s_data_len);
  }
  app_message_outbox_send();
}

static void outbox_sent(DictionaryIterator *it, void *ctx) {
  if (s_size_i < 0) return;
  if (s_done_pending) {
    s_done_pending = false;
    s_size_i++;
    start_size();
    return;
  }
  s_sent += s_data_len;
  if (s_sent >= S3_PER_SIZE) {
    int ms = ms_since(s_t0, s_m0);
    OUT("S3 %d B data/msg: %d B in %d ms = %d B/s, %d retries", s_data_len, s_sent, ms,
        ms > 0 ? (int)((int64_t)s_sent * 1000 / ms) : 0, s_fail);
  }
  send_next(NULL);
}

static void outbox_failed(DictionaryIterator *it, AppMessageResult reason, void *ctx) {
  s_fail++;
  if (s_fail > 50) { OUT("S3 stopped: too many failures (last %d)", (int)reason); s_size_i = -1; return; }
  app_timer_register(200, send_next, NULL);  // resend the same message
}

static void inbox(DictionaryIterator *it, void *ctx) {
  Tuple *cmd = dict_find(it, MESSAGE_KEY_Cmd);
  if (cmd && cmd->value->int32 == 1) {
    OUT("S7 JS ready %d ms after launch", ms_since(s_launch_t, s_launch_ms));
  }
}

static void select_click(ClickRecognizerRef r, void *ctx) {
  if (s_size_i >= 0) return;
  OUT("S3 sending %d KB per message size...", S3_PER_SIZE / 1024);
  s_size_i = 0;
  start_size();
}

// ------------------------------------------------------------ S7

static void exit_app(void *ctx) { window_stack_pop_all(false); }

static void select_long(ClickRecognizerRef r, void *ctx) {
  time_t at = time(NULL) + 120;
  WakeupId id = wakeup_schedule(at, 7, false);
  char t[8];
  hhmm(t, sizeof(t), at);
  OUT("S7 wakeup at %s: id %ld (negative = error). Exiting.", t, (long)id);
  if (id >= 0) app_timer_register(1500, exit_app, NULL);
}

// ------------------------------------------------------------ app

static bool step_persist(void) { probe_persist(); return true; }

static bool step_sizes(void) {
  OUT("S3 inbox max %lu B, outbox max %lu B", (unsigned long)app_message_inbox_size_maximum(),
      (unsigned long)app_message_outbox_size_maximum());
  return true;
}

static bool step_end(void) {
  OUT("Done. Select: S3 throughput. Hold Select: S7 wakeup. Hold Down: S8b persist at full size.");
  s_follow = false;
  scroll_layer_set_content_offset(s_scroll, GPoint(0, 0), false);
  return true;
}

typedef bool (*Step)(void);
static const struct { Step fn; const char *name; } STEPS[] = {
  { step_persist, "S8 persist" },
  { step_sizes, "S3 sizes" },
  { step_access, "access" },
  { step_today, "S4 today/lag" },
  { step_one_call, "S4 one call" },
  { step_full_day, "S4 full day" },
  { step_back, "S4 days back" },
  { step_oldest, "S4 oldest" },
  { step_oldest_sleep, "S4 oldest sleep" },
  { step_night, "S5 nights" },
  { step_recent, "S6 recent" },
  { step_end, "end" },
};
static int s_step;
static int s_step_ms;  // time spent in the current step, over its slices

static void run_next(void *ctx) {
  if (s_step >= (int)ARRAY_LENGTH(STEPS)) return;
  time_t t0;
  uint16_t m0;
  time_ms(&t0, &m0);
  bool done = STEPS[s_step].fn();
  s_step_ms += ms_since(t0, m0);
  if (done) {
    if (s_step_ms >= 100) OUT("  (%s took %d ms)", STEPS[s_step].name, s_step_ms);
    else APP_LOG(APP_LOG_LEVEL_INFO, "%s took %d ms", STEPS[s_step].name, s_step_ms);
    s_step++;
    s_step_ms = 0;
  }
  // Give the screen and Bluetooth a moment between slices.
  app_timer_register(30, run_next, NULL);
}

static void start_probes(void *ctx) {
  s_buf = malloc(sizeof(HealthMinuteData) * 1440);
  if (!s_buf) { OUT("no memory for the minute buffer"); return; }
  OUT("Running; results appear step by step.");
  run_next(NULL);
}

static void click_config(void *ctx) {
  window_single_click_subscribe(BUTTON_ID_SELECT, select_click);
  window_long_click_subscribe(BUTTON_ID_SELECT, 700, select_long, NULL);
  window_long_click_subscribe(BUTTON_ID_DOWN, 700, down_click, NULL);
}

static void load(Window *w) {
  Layer *root = window_get_root_layer(w);
  s_scroll = scroll_layer_create(layer_get_bounds(root));
  scroll_layer_set_callbacks(s_scroll, (ScrollLayerCallbacks){ .click_config_provider = click_config });
  scroll_layer_set_click_config_onto_window(s_scroll, w);
  s_tl = text_layer_create(GRect(2, 0, 196, 2000));
  text_layer_set_font(s_tl, fonts_get_system_font(FONT_KEY_GOTHIC_14));
  text_layer_set_text(s_tl, s_text);
  scroll_layer_add_child(s_scroll, text_layer_get_layer(s_tl));
  layer_add_child(root, scroll_layer_get_layer(s_scroll));
}

static void unload(Window *w) {
  text_layer_destroy(s_tl);
  s_tl = NULL;
  scroll_layer_destroy(s_scroll);
}

int main(void) {
  time_ms(&s_launch_t, &s_launch_ms);
  app_message_register_inbox_received(inbox);
  app_message_register_outbox_sent(outbox_sent);
  app_message_register_outbox_failed(outbox_failed);
  app_message_open(256, app_message_outbox_size_maximum());
  s_payload = calloc(1, app_message_outbox_size_maximum());

  s_win = window_create();
  window_set_window_handlers(s_win, (WindowHandlers){ .load = load, .unload = unload });
  window_stack_push(s_win, false);

  if (launch_reason() == APP_LAUNCH_WAKEUP) {
    WakeupId id = 0;
    int32_t cookie = 0;
    wakeup_get_launch_event(&id, &cookie);
    char t[8];
    hhmm(t, sizeof(t), time(NULL));
    OUT("S7 launched by wakeup %ld (cookie %ld) at %s", (long)id, (long)cookie, t);
  } else {
    OUT("JdV probe v3.1, launch reason %d", (int)launch_reason());
  }
  OUT("Starting in 3 s (attach the log now).");
  app_timer_register(3000, start_probes, NULL);

  app_event_loop();
  free(s_buf);
  free(s_payload);
  window_destroy(s_win);
}
