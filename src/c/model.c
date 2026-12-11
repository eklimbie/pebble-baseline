// model.c: settings persistence and the incremental build of day records
// from the store (§5) and a data source.
// Overview, place in a launch and spec: model.h.
#include "model.h"
#include "prof.h"
#include "store.h"
#include "sync.h"
#include "sync_pack.h"

#include <stddef.h>

#define SETTINGS_KEY 0x10000000u  // kind 0x10 << 24 (§5)
#define SETTINGS_VERSION 1
#define SETTINGS_V1_SIZE 14  // before the wakeup fields: a shorter value still reads
_Static_assert(offsetof(JdvSettings, wake_on) >= SETTINGS_V1_SIZE, "settings layout");
// The settings are stored as the struct's bytes, padding and all: these pin
// where each field sits, so an edit that would move a stored byte does not
// build (F-24).
#define SETTINGS_AT(field, offset) \
  _Static_assert(offsetof(JdvSettings, field) == (offset), "settings: " #field " moved")
SETTINGS_AT(version, 0);
SETTINGS_AT(trends_only, 1);
SETTINGS_AT(paused, 2);
SETTINGS_AT(age60, 3);
SETTINGS_AT(hide_nights, 4);
SETTINGS_AT(rhr_note, 5);
SETTINGS_AT(zone_fixed, 6);
SETTINGS_AT(zone_low, 8);
SETTINGS_AT(zone_high, 10);
SETTINGS_AT(source, 12);
SETTINGS_AT(reserved, 13);
SETTINGS_AT(wake_on, 14);
SETTINGS_AT(wake_min, 16);
_Static_assert(sizeof(JdvSettings) == 18, "settings: 18 bytes");
#define MAX_DAY_SESSIONS 64  // all types, previous and this day

JdvSettings g_settings;
JdvModel *g_model;
JdvTzLog g_tz;
static bool s_tz_loaded;

int32_t jdv_os_offset(uint32_t t) {
  time_t tt = (time_t)t;
  struct tm *lt = localtime(&tt);
  return lt ? lt->tm_gmtoff : 0;
}

// Minutes in a stored day, for deleting its minute blocks (store.h).
static int day_min(uint16_t day) { return tz_day_min(&g_tz, day); }

// ------------------------------------------------------------ settings

static void settings_defaults(void) {
  g_settings = (JdvSettings){
    .version = SETTINGS_VERSION,
    .zone_low = 7000,
    .zone_high = 8000,
    .source = JDV_SRC_WATCH,  // a fresh install reads this watch; the demos are in the menu
    .wake_on = true,
    .wake_min = 23 * 60 + 55,  // 23:55, before the OS drops the day's sessions (D-107)
  };
}

// A stored bool is one byte that may hold any value (a C bool must be 0 or
// 1): read it as a byte (F-17).
static bool stored_flag(const bool *b) { return *(const uint8_t *)b != 0; }

void settings_load(void) {
  settings_defaults();
  JdvSettings s = g_settings;  // fields a shorter stored value lacks keep their defaults
  if (persist_exists(SETTINGS_KEY) &&
      persist_read_data(SETTINGS_KEY, &s, sizeof(s)) >= SETTINGS_V1_SIZE &&
      s.version == SETTINGS_VERSION && s.source < JDV_SRC_COUNT && s.wake_min < 24 * 60) {
    s.trends_only = stored_flag(&s.trends_only);
    s.paused = stored_flag(&s.paused);
    s.age60 = stored_flag(&s.age60);
    s.hide_nights = stored_flag(&s.hide_nights);
    s.rhr_note = stored_flag(&s.rhr_note);
    s.zone_fixed = stored_flag(&s.zone_fixed);
    s.wake_on = stored_flag(&s.wake_on);
    // The zone the phone's settings must pass too (jdv_settings_unpack).
    if (s.zone_low < JDV_ZONE_MIN || s.zone_high > JDV_ZONE_MAX || s.zone_low >= s.zone_high) {
      APP_LOG(APP_LOG_LEVEL_WARNING, "settings: stored zone %u-%u is not valid; the default kept",
              s.zone_low, s.zone_high);
      s.zone_low = g_settings.zone_low;
      s.zone_high = g_settings.zone_high;
    }
    g_settings = s;
  }
}

void settings_save(void) {
  int w = persist_write_data(SETTINGS_KEY, &g_settings, sizeof(g_settings));
  if (w != (int)sizeof(g_settings)) APP_LOG(APP_LOG_LEVEL_WARNING, "settings: not saved (%d)", w);
}

JdvConfig settings_config(void) {
  return (JdvConfig){
    .age60 = g_settings.age60,
    .zone_fixed = g_settings.zone_fixed,
    .fixed_low = g_settings.zone_low,
    .fixed_high = g_settings.zone_high,
    .vmc_still = JDV_VMC_UNCALIBRATED,
    .rhr_note = g_settings.rhr_note,
  };
}

// ------------------------------------------------------------ build
//
// The run sequence's ingest and derive steps (§3): days from the plan's
// src_from to today are read from the source, merged into the store and
// derived again. A source day before today also keeps the stored sessions
// that PebbleOS has deleted since (yesterday's night and walks, D-106): the
// source alone would leave that day without them. Older days load from their
// stored DAY records: with nothing new for them, deriving them again gives
// the same record (D-10). Of those, the last 8 days (derive_from..src_from-1)
// also have a timeline, which needs their minutes: it is derived once the
// data is on screen, never in a wakeup run (nothing shows it). A day without
// a current record is derived in the build.

#define REREAD_S (60 * 60)  // the source reads again the hour before the ingest cursor
#define SNAP_BLOCKS 3       // stored blocks that hour can touch (42 minutes each)

// PebbleOS finds a persist key by scanning its file on from the record found
// last, wrapping to the start: on the watch, reading (or overwriting) a value
// written before the one read last costs ≈ 30–45 ms; reading on in write
// order costs next to nothing (D-100). So the build reads each kind in one
// pass, in day order, and does not read back what it holds or what the
// state's hashes describe.

typedef struct {
  const JdvSourceImpl *src;
  JdvStoreState st;
  JdvBuildPlan plan;
  time_t today_start;
  time_t reread_from;    // the source reads minutes from here on (0: whole days)
  uint16_t day;          // next day to build
  int first_derived;     // index in g_model->days of derive_from
  JdvMinute *prev, *cur; // the longest day's minutes each (model_build)
  uint16_t prev_day;     // the day prev holds (JDV_NO_DAY = none)
  int prev_n;            // its minutes
  bool have_prev;        // prev holds that day's minutes
  JdvDayBitmaps *ring;   // 8 days, index day_index % 8
  uint16_t ring_day[8];  // which day each ring slot is for (JDV_NO_DAY = none)
  uint8_t ring_ok;       // ring slots that hold their day's bitmaps (bit = slot)
  JdvDay win[JDV_TIMELINE_DAYS];  // stored records of derive_from..src_from-1, by timeline slot
  uint8_t win_ok;        // timeline slots with a record in win
  JdvDayGroup grp;       // the last group start_derive() read, as stored, for finish()
  JdvMinute snap[SNAP_BLOCKS][JDV_MIN_PER_BLOCK];  // stored blocks the source may change
  JdvDayBitmaps bmp_old;  // a source day's stored bitmaps and sessions
  JdvSession ses_old[JDV_SES_PER_BLOCK * JDV_SES_BLOCKS];
  JdvSession ses_prev[JDV_SES_PER_BLOCK * JDV_SES_BLOCKS];  // the day before's, stored (D-106)
  uint16_t ses_old_day;  // timelines: the day whose stored sessions ses_old holds
  int n_ses_old;
  JdvSession ses[MAX_DAY_SESSIONS];
  JdvSession day_ses[JDV_SES_PER_BLOCK * JDV_SES_BLOCKS];
  time_t newest;
  int src_days, min_writes;
  int failed0;          // store_failed_writes() when the build started
  int backfill;         // days an empty store reads from the source
  bool clearing;        // deleting another source's data first
  bool finished;        // built and the state saved: only timelines are left
  uint8_t tl_pending;   // timeline slots still to derive (bit = slot)
  int elapsed;          // ms from the start to the data on screen
  void (*progress)(void);
  void (*done)(void);
  AppTimer *timer;
  time_t t0;
  uint16_t ms0;
} Builder;

// C: s_b is a pointer: it holds the address of a Builder, not a Builder, and
// s_b->day reads the field day of the Builder it points to. model_build gets
// that memory from the heap with calloc (which zeroes it) and the minute
// buffers with malloc. Heap memory stays until free() gives it back, so one
// place must free it, exactly once: free_builder(), which every way a build
// ends goes through. It sets s_b back to NULL ("no build"), so calling it
// again does nothing.
static Builder *s_b;
static void (*s_done)(void);

static void finish(void);

static time_t day_start_of(uint16_t di) { return (time_t)tz_day_start(&g_tz, di); }

// Whether PebbleOS's own day is this day, so that its day total is the
// day's steps (§4.1). The OS keeps totals per local day, and maps a time
// range onto them in the time zone it has now: after a trip, the days before
// it and the day of it do not match, and their steps are the minutes' sum
// (D-114). A DST day matches.
static bool os_day(const JdvDayClock *c) {
  uint32_t end = c->start + (uint32_t)c->n_min * 60;
  // Local seconds (unsigned: a 64-bit modulo would pull in libgcc's division).
  uint32_t a = c->start + (uint32_t)jdv_os_offset(c->start);
  uint32_t b = end + (uint32_t)jdv_os_offset(end);
  return c->n_min > 0 && a % 86400u == 0 && b - a == 86400u;
}

// The previous and this day's span, for the sessions a day takes (F-31).
static bool session_for_day(const JdvSession *s, uint16_t di) {
  return jdv_session_for_day(s, tz_day_start(&g_tz, (uint16_t)(di - 1)),
                             tz_day_start(&g_tz, (uint16_t)(di + 1)));
}

// A write of day di's data failed (F-01). finish() moves the ingest cursor
// back to the start of the first such day, so the next build reads it from
// the source again; and the state's hashes (today's) no longer describe
// what is stored, so the next build compares with the store instead.
static void write_failed(Builder *b, uint16_t di) {
  if (g_model->redo_day == JDV_NO_DAY || di < g_model->redo_day) g_model->redo_day = di;
  if (b->st.hash_day == di) b->st.hash_day = JDV_NO_DAY;
}

static int slot_of(uint16_t di) {
  int back = g_model->today - di;
  return back < JDV_TIMELINE_DAYS ? JDV_TIMELINE_DAYS - 1 - back : -1;
}

// The stored minutes of the day before di into prev, unless it holds them.
static void load_prev(Builder *b, uint16_t di) {
  if (b->prev_day == (uint16_t)(di - 1)) return;
  b->prev_n = day_min((uint16_t)(di - 1));
  b->have_prev = di > 0 && store_get_minutes(&b->st, (uint16_t)(di - 1),
                                             (uint32_t)day_start_of((uint16_t)(di - 1)), b->prev_n,
                                             b->prev) != 0;
  b->prev_day = (uint16_t)(di - 1);
}

// The bitmaps of days from..to that the ring lacks, oldest first (for SRI).
static void ring_fill(Builder *b, int from, int to) {
  for (int dd = from; dd <= to; dd++) {
    if (dd < 0 || b->ring_day[dd % 8] == dd) continue;
    uint8_t bit = (uint8_t)(1u << (dd % 8));
    b->ring_day[dd % 8] = (uint16_t)dd;
    if (store_get_bitmaps(&b->st, (uint16_t)dd, &b->ring[dd % 8])) b->ring_ok |= bit;
    else b->ring_ok &= (uint8_t)~bit;
  }
}

// Day di (n minutes) is derived: its minutes are the next day's previous ones.
static void advance(Builder *b, uint16_t di, int n) {
  JdvMinute *t = b->prev;
  b->prev = b->cur;
  b->cur = t;
  b->prev_day = di;
  b->prev_n = n;
  b->have_prev = true;
}

// Sessions for a day derived from the store: those starting on the previous
// day or this day that overlap the two (a session cannot span 24 h).
static int stored_sessions(Builder *b, uint16_t di) {
  int n = 0;
  for (int k = 1; k >= 0; k--) n += store_get_sessions(&b->st, (uint16_t)(di - k), b->ses + n, MAX_DAY_SESSIONS - n);
  int kept = 0;
  for (int i = 0; i < n; i++) {
    if (session_for_day(&b->ses[i], di)) b->ses[kept++] = b->ses[i];
  }
  return kept;
}

static JdvDayInput day_input(const Builder *b, uint16_t di, const JdvDayClock *clk, int n_ses,
                             int32_t total) {
  return (JdvDayInput){
    .day_index = di,
    .clock = clk,
    .mins = b->cur,
    .prev_mins = b->have_prev ? b->prev : NULL,
    .prev_n_min = b->prev_n,
    .sessions = b->ses,
    .n_sessions = n_ses,
    .steps_total = total,
    .now_min = di == g_model->today ? g_model->now_idx : (int16_t)clk->n_min,
    .vmc_still = JDV_VMC_UNCALIBRATED,
  };
}

// Wear check for the log (prototype): per timeline day, minutes with an HR
// sample, minutes with VMC 0 and 0 steps, and the longest run of those.
#if JDV_LOG_HEALTH
static void wear_check(const JdvMinute *mins, int n, int slot) {
  int hr = 0, zero = 0, run = 0, best = 0;
  for (int i = 0; i < n; i++) {
    const JdvMinute *mm = &mins[i];
    bool rec = !(mm->flags & (JDV_MF_INVALID | JDV_MF_MISSING));
    if (rec && mm->hr_bpm) hr++;
    if (rec && mm->vmc == 0 && mm->steps == 0) {
      zero++;
      if (++run > best) best = run;
    } else {
      run = 0;
    }
  }
  g_model->dbg_hr[slot] = (uint16_t)hr;
  g_model->dbg_zero[slot] = (uint16_t)zero;
  g_model->dbg_zero_run[slot] = (uint16_t)best;
}
#else
static void wear_check(const JdvMinute *mins, int n, int slot) { (void)mins; (void)n; (void)slot; }  // F-02: off
#endif

static void build_day(Builder *b) {
  JdvModel *m = g_model;
  uint16_t di = b->day++;
  JdvDayClock clk;
  tz_day_clock(&g_tz, di, &clk);
  time_t day_start = clk.start;
  const int n_min = clk.n_min, blocks = store_min_blocks(n_min);
  bool from_src = di >= b->plan.src_from;
  int slot = slot_of(di);

  // Source days need no old record; the others' come from start_derive().
  bool have_old = !from_src && slot >= 0 && ((b->win_ok >> slot) & 1);
  const JdvDay old = have_old ? b->win[slot] : (JdvDay){ 0 };
  if (have_old && old.algo_version == JDV_ALGO_VERSION) {
    // Its record as stored; its timeline waits until the data is on screen.
    m->days[m->n_days++] = old;
    b->tl_pending |= (uint8_t)(1u << slot);
    return;
  }

  // A source day before today: PebbleOS has deleted some of its sessions
  // (sleep that ended before 21:00 the evening before today, the others
  // before midnight), so the stored ones of this day and the day before are
  // read and merged with the source's (D-106).
  bool merge = from_src && di < m->today;
  // The 7 days before for SRI, and the previous day's minutes, in the order
  // they were written: a day's minutes before its sessions and bitmaps.
  ring_fill(b, di - 7, di - 2);
  load_prev(b, di);
  int n_prev_ses = merge && di > 0 ? store_get_sessions(&b->st, (uint16_t)(di - 1), b->ses_prev,
                                                        (int)ARRAY_LENGTH(b->ses_prev))
                                   : 0;
  ring_fill(b, di - 1, di - 1);
  uint64_t present = store_get_minutes(&b->st, di, (uint32_t)day_start, n_min, b->cur);
  // A source day's stored sessions and bitmaps, to write only what changed:
  // the state has their hashes for the newest source day (today, mostly),
  // which are not where the last build left off (D-100); the other source
  // days' are read now, in the order the last build wrote them (minutes,
  // sessions, bitmaps), and compared in memory. A merge needs the stored
  // sessions themselves, so it reads them even when hashed.
  bool keep_bmp = di >= b->plan.keep_bmp_from;
  bool hashed = from_src && keep_bmp && b->st.hash_day == di;
  bool ses_hashed = hashed && !merge;
  int n_old_ses = 0;
  bool have_old_bmp = false;
  if (from_src && !ses_hashed) {
    n_old_ses = store_get_sessions(&b->st, di, b->ses_old, (int)ARRAY_LENGTH(b->ses_old));
  }
  if (from_src && !hashed) have_old_bmp = keep_bmp && store_get_bitmaps(&b->st, di, &b->bmp_old);
  uint64_t min_skip = ~(uint64_t)0;  // minute blocks to leave alone (all, unless a source day)
  int n_day_ses = -1;                // sessions to store (source days)
  int n_ses = 0;
  int32_t total;
  if (from_src) {
    time_t from = b->reread_from > day_start ? b->reread_from : day_start;
    int first_block = (int)((from - day_start) / (60 * JDV_MIN_PER_BLOCK));
    // The stored blocks the source may change, to tell afterwards which did
    // without reading them back.
    int n_snap = 0;
    int8_t snap_block[SNAP_BLOCKS];
    for (int k = first_block; k < blocks && n_snap < SNAP_BLOCKS; k++) {
      if (!((present >> k) & 1)) continue;
      size_t bytes = (size_t)store_block_len(k, n_min) * sizeof(JdvMinute);
      memcpy(b->snap[n_snap], b->cur + k * JDV_MIN_PER_BLOCK, bytes);
      snap_block[n_snap++] = (int8_t)k;
    }
    time_t newest = 0;
    total = b->src->day(di, &clk, from, di == m->today ? m->now_idx : (int16_t)n_min, os_day(&clk),
                        b->cur, b->ses, &n_ses, MAX_DAY_SESSIONS, &newest);
    if (newest > b->newest) b->newest = newest;
    b->src_days++;
    if (merge) {
      // This day's stored sessions first: any left out past the cap would be
      // deleted from the store below; the day before's only feed derive.
      uint32_t ts = (uint32_t)b->today_start;
      n_ses = jdv_add_pruned(b->ses, n_ses, MAX_DAY_SESSIONS, b->ses_old, n_old_ses, ts);
      n_ses = jdv_add_pruned(b->ses, n_ses, MAX_DAY_SESSIONS, b->ses_prev, n_prev_ses, ts);
    }
    if (di >= b->plan.keep_min_from) {
      min_skip = first_block >= blocks ? ~(uint64_t)0 : ((uint64_t)1 << first_block) - 1;
      for (int i = 0; i < n_snap; i++) {
        int k = snap_block[i];
        uint64_t bit = (uint64_t)1 << k;
        size_t bytes = (size_t)store_block_len(k, n_min) * sizeof(JdvMinute);
        if (memcmp(b->snap[i], b->cur + k * JDV_MIN_PER_BLOCK, bytes) == 0) min_skip |= bit;
        else present &= ~bit;  // changed: written without reading it back
      }
    }
    // The sessions that start on this day (until the next day starts: also
    // past JDV_MAX_DAY_MIN on a very long day).
    uint32_t next_start = tz_day_start(&g_tz, (uint16_t)(di + 1));
    int k = 0;
    for (int i = 0; i < n_ses && k < (int)ARRAY_LENGTH(b->day_ses); i++) {
      if (b->ses[i].start >= (uint32_t)day_start && b->ses[i].start < next_start) {
        b->day_ses[k++] = b->ses[i];
      }
    }
    n_day_ses = k;
  } else {
    n_ses = stored_sessions(b, di);
    total = have_old ? (int32_t)old.steps : -1;  // keep the day total it has (§4.1)
  }

  JdvDayInput in = day_input(b, di, &clk, n_ses, total);
  JdvDay *d = &m->days[m->n_days];
  JdvDayBitmaps *bmp = &b->ring[di % 8];
  int left_out = jdv_derive_day(&in, d, bmp, slot >= 0 ? m->timeline[slot] : NULL);
  if (left_out) APP_LOG(APP_LOG_LEVEL_WARNING, "derive: %d sleep sessions over the cap left out", left_out);
  if (slot >= 0) {
    m->timeline_ok[slot] = true;
    wear_check(b->cur, n_min, slot);
  }
  b->ring_day[di % 8] = di;
  b->ring_ok |= (uint8_t)(1u << (di % 8));

  // This day's writes, in the order the next build reads them.
  int failed = store_failed_writes();
  if (min_skip != ~(uint64_t)0) b->min_writes += store_put_minutes(&b->st, di, n_min, b->cur, present, min_skip);
  if (from_src) {
    int ses_bytes = n_day_ses * (int)sizeof(JdvSession);
    uint32_t h_ses = store_hash(b->day_ses, ses_bytes);
    bool ses_changed = ses_hashed ? h_ses != b->st.hash_ses
                                  : n_day_ses != n_old_ses ||
                                        memcmp(b->day_ses, b->ses_old, (size_t)ses_bytes) != 0;
    if (ses_changed) store_put_sessions(&b->st, di, b->day_ses, n_day_ses);  // reads back: only when they changed
    if (keep_bmp) {
      uint32_t h_sleep = store_hash(bmp->sleep, JDV_BMP_BYTES), h_worn = store_hash(bmp->worn, JDV_BMP_BYTES);
      unsigned halves = 0;
      if (hashed ? h_sleep != b->st.hash_sleep
                 : !have_old_bmp || memcmp(b->bmp_old.sleep, bmp->sleep, JDV_BMP_BYTES) != 0) {
        halves |= JDV_BMP_SLEEP;
      }
      if (hashed ? h_worn != b->st.hash_worn
                 : !have_old_bmp || memcmp(b->bmp_old.worn, bmp->worn, JDV_BMP_BYTES) != 0) {
        halves |= JDV_BMP_WORN;
      }
      store_write_bitmaps(&b->st, di, bmp, halves);
      if (di == m->today) {
        b->st.hash_day = di;
        b->st.hash_ses = h_ses;
        b->st.hash_sleep = h_sleep;
        b->st.hash_worn = h_worn;
      }
    }
  } else if (keep_bmp) {
    store_put_bitmaps(&b->st, di, bmp);
  }
  if (store_failed_writes() != failed) write_failed(b, di);

  // SRI over this day and the 7 before it; a travel day pairs with neither
  // neighbour (D-112).
  const JdvDayBitmaps *win[8];
  for (int k = 0; k < 8; k++) {
    int dd = di - 7 + k;
    bool ok = dd >= 0 && b->ring_day[dd % 8] == dd && ((b->ring_ok >> (dd % 8)) & 1);
    win[k] = ok && !jdv_travel_day(day_min((uint16_t)dd)) ? &b->ring[dd % 8] : NULL;
  }
  int sri;
  if (jdv_sri(win, &sri, NULL)) {
    d->sri_7d = (int8_t)sri;
    d->flags |= JDV_DF_SRI_VALID;
  }
  // Insights paused (D-27) marks the days read while paused.
  bool paused = from_src ? g_settings.paused : (have_old && (old.flags & JDV_DF_PAUSED));
  if (paused) d->flags |= JDV_DF_PAUSED;
  m->n_days++;
  advance(b, di, n_min);
}

// The timeline of a day loaded from its record, from its stored minutes and
// sessions; the record stays as it is.
static void timeline_day(Builder *b, int slot) {
  JdvModel *m = g_model;
  uint16_t di = (uint16_t)(m->today - (JDV_TIMELINE_DAYS - 1 - slot));
  JdvDayClock clk;
  tz_day_clock(&g_tz, di, &clk);
  time_t day_start = clk.start;
  // Read in write order: the previous day's minutes and sessions (unless the
  // day before handed them on), then this day's.
  if (b->prev_day != (uint16_t)(di - 1) || b->ses_old_day != (uint16_t)(di - 1)) {
    load_prev(b, di);
    b->n_ses_old = store_get_sessions(&b->st, (uint16_t)(di - 1), b->ses_old, (int)ARRAY_LENGTH(b->ses_old));
  }
  store_get_minutes(&b->st, di, (uint32_t)day_start, clk.n_min, b->cur);
  int n_day = store_get_sessions(&b->st, di, b->day_ses, (int)ARRAY_LENGTH(b->day_ses));
  int n_ses = 0;
  for (int k = 0; k < 2; k++) {  // as stored_sessions()
    const JdvSession *src = k == 0 ? b->ses_old : b->day_ses;
    int n = k == 0 ? b->n_ses_old : n_day;
    for (int i = 0; i < n && n_ses < MAX_DAY_SESSIONS; i++) {
      if (session_for_day(&src[i], di)) b->ses[n_ses++] = src[i];
    }
  }
  memcpy(b->ses_old, b->day_ses, (size_t)n_day * sizeof(JdvSession));
  b->n_ses_old = n_day;
  b->ses_old_day = di;
  JdvDayInput in = day_input(b, di, &clk, n_ses, -1);
  JdvDay scratch;
  jdv_derive_day(&in, &scratch, &b->ring[di % 8], m->timeline[slot]);  // the SRI ring is done with
  b->ring_day[di % 8] = JDV_NO_DAY;
  m->timeline_ok[slot] = true;
  wear_check(b->cur, clk.n_min, slot);
  advance(b, di, clk.n_min);
}

static void start_derive(Builder *b) {
  JdvModel *m = g_model;
  if (jdv_check_cursor(&b->st, (uint32_t)time(NULL), tz_day_start(&g_tz, (uint16_t)(m->today - 1)))) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "ingest cursor was in the future (clock went back): "
            "reading from yesterday again");
  }
  uint16_t cursor_day = b->st.min_end ? tz_day_of(&g_tz, b->st.min_end - 1) : m->today;
  jdv_build_plan(&b->st, m->today, cursor_day, JDV_HISTORY_DAYS, b->backfill, &b->plan);
  const JdvBuildPlan *p = &b->plan;
  // Minutes before this are stored; the hour before the cursor is read
  // again in case records arrive late.
  b->reread_from = b->st.min_end ? (time_t)b->st.min_end - REREAD_S : 0;

  // The stored summaries of the days before the source days, in one pass:
  // the older ones as they are, the last ones (derive_from..src_from-1) set
  // aside for build_day().
  m->n_days = 0;
  b->win_ok = 0;
  b->grp.group = JDV_NO_DAY;
  if (p->src_from > p->first_day) {
    m->n_days = store_get_days(&b->st, p->first_day, (uint16_t)(p->src_from - 1), m->days, JDV_HISTORY_DAYS,
                               &b->grp);
  }
  while (m->n_days > 0 && m->days[m->n_days - 1].day_index >= p->derive_from) {
    const JdvDay *d = &m->days[--m->n_days];
    int slot = slot_of(d->day_index);
    if (slot < 0) continue;  // cannot happen: derive_from >= today - 7
    b->win[slot] = *d;
    b->win_ok |= (uint8_t)(1u << slot);
  }
  b->first_derived = m->n_days;
  for (int k = 0; k < 8; k++) b->ring_day[k] = JDV_NO_DAY;  // ring_fill() reads what SRI needs
  b->ring_ok = 0;
  b->prev_day = JDV_NO_DAY;  // load_prev() reads it when a day needs it
  b->have_prev = false;
  b->day = p->derive_from;
  m->total = m->today - p->derive_from + 1;
  m->progress = 0;
  b->src->begin(p->src_from, m->today, &g_tz);
}

static void build_tick(void);

static void tick(void *ctx) {
  ProfSection was = prof_section(PROF_S_BUILD);
  build_tick();
  prof_section(was);
}

static void build_tick(void) {
  Builder *b = s_b;
  b->timer = NULL;
  if (b->clearing) {
    if (store_clear_step(&b->st, g_settings.source, 1, day_min)) {
      APP_LOG(APP_LOG_LEVEL_INFO, "store cleared");
      b->clearing = false;
      start_derive(b);
    } else {
      g_model->progress = g_model->total - store_clear_days(&b->st);
    }
    if (b->progress) b->progress();
    b->timer = app_timer_register(5, tick, NULL);
    return;
  }
  // Source days cost a HealthService read; stored days only persist reads.
  int n = b->day >= b->plan.src_from ? b->src->days_per_tick : 4;
  for (int i = 0; i < n && b->day <= g_model->today; i++) build_day(b);
  g_model->progress = b->day - b->plan.derive_from;
  if (b->day > g_model->today) {
    finish();
    return;
  }
  if (b->progress) b->progress();
  b->timer = app_timer_register(5, tick, NULL);
}

static void free_builder(void) {
  if (!s_b) return;
  if (s_b->timer) app_timer_cancel(s_b->timer);
  // Always save the state, also when a build stops midway (the app exits):
  // its day ranges then cover every key written so far. The cursor only
  // advances in finish(), so an unfinished backfill runs again next time and
  // an unfinished clear continues. A finished build saved it already, and
  // sync may have changed it since.
  if (!s_b->finished && s_b->st.version == JDV_STORE_VERSION) {
    store_put_tz(&g_tz);  // the days written so far follow it
    store_put_state(&s_b->st);
  }
  s_b->src->end();  // idempotent; also when a build is cancelled midway
  free(s_b->prev);
  free(s_b->cur);
  free(s_b->ring);
  free(s_b);
  s_b = NULL;
}

static void timelines_tick(void);

// One pending timeline per tick, while the data is on screen and sync runs.
static void tick_timelines(void *ctx) {
  ProfSection was = prof_section(PROF_S_TIMELINES);
  timelines_tick();
  prof_section(was);
}

static void timelines_tick(void) {
  Builder *b = s_b;
  b->timer = NULL;
  for (int slot = 0; slot < JDV_TIMELINE_DAYS; slot++) {
    if (b->tl_pending & (1u << slot)) {
      b->tl_pending &= (uint8_t)~(1u << slot);
      timeline_day(b, slot);
      break;
    }
  }
  if (b->tl_pending) {
    b->timer = app_timer_register(5, tick_timelines, NULL);
    return;
  }
  APP_LOG(APP_LOG_LEVEL_INFO, "prof timelines: done at %lu ms", (unsigned long)prof_ms());
  prof_log(PROF_S_TIMELINES, "timelines");
  int elapsed = b->elapsed;
  void (*progress)(void) = b->progress;
  free_builder();
  model_log(elapsed);
  sync_build_finished();     // only now: its reads would break the timelines' order
  if (progress) progress();  // an open Still time detail shows the week
}

static void finish(void) {
  Builder *b = s_b;
  JdvModel *m = g_model;
  uint32_t f0 = prof_ms();
  model_resummarize();  // the zones, which the stored records hold, and the summary (F-27)
  // The group start_derive() read (today's, mostly) is compared in memory:
  // read again here, it would be out of write order (D-100).
  int failed = store_failed_writes();
  store_put_days(&b->st, &m->days[b->first_derived], m->n_days - b->first_derived, &b->grp);
  if (store_failed_writes() != failed) write_failed(b, b->plan.derive_from);
  if ((uint32_t)b->newest > b->st.min_end) b->st.min_end = (uint32_t)b->newest;
  // Back to the first day not fully stored: the next build re-reads it.
  if (m->redo_day != JDV_NO_DAY && (uint32_t)day_start_of(m->redo_day) < b->st.min_end) {
    b->st.min_end = (uint32_t)day_start_of(m->redo_day);
  }
  uint32_t f1 = prof_ms();
  int pruned = store_prune(&b->st, m->today, 30, day_min);
  uint32_t f2 = prof_ms();
  store_put_tz(&g_tz);
  store_put_state(&b->st);  // sync reads it from here on
  b->finished = true;
  uint32_t f3 = prof_ms();
  b->src->end();
  if (store_failed_writes() != b->failed0) {
    // Day -1: only the state failed; the next build starts from the old one.
    APP_LOG(APP_LOG_LEVEL_ERROR, "store: %d writes failed (last %d); next build reads from day %d",
            store_failed_writes() - b->failed0, store_last_error(),
            m->redo_day == JDV_NO_DAY ? -1 : (int)m->redo_day);
  }

  time_t t1;
  uint16_t ms1;
  time_ms(&t1, &ms1);
  // The emulator's sub-second clock is not monotonic: trust this on hardware only.
  b->elapsed = (int)((t1 - b->t0) * 1000 + ms1 - b->ms0);
  APP_LOG(APP_LOG_LEVEL_INFO, "plan: first %u, source from %u, derive from %u; %d source days, "
          "%d minute values written, %d days pruned",
          b->plan.first_day, b->plan.src_from, b->plan.derive_from, b->src_days, b->min_writes, pruned);
  m->ready = true;
  APP_LOG(APP_LOG_LEVEL_INFO, "prof ready: at %lu ms; zones+days %lu ms, prune %lu ms, state %lu ms",
          (unsigned long)prof_ms(), (unsigned long)(f1 - f0), (unsigned long)(f2 - f1),
          (unsigned long)(f3 - f2));
  prof_log(PROF_S_BUILD, "build");

  void (*done)(void) = b->done;
  b->ses_old_day = JDV_NO_DAY;
  if (b->tl_pending && launch_reason() != APP_LAUNCH_WAKEUP) {
    // Sync waits for the timelines: interleaved, each one's reads send the
    // other's out of write order (≈ 30 ms each, D-100).
    b->timer = app_timer_register(5, tick_timelines, NULL);
    done = s_done;
  } else {
    int elapsed = b->elapsed;
    free_builder();
    model_log(elapsed);
  }
  if (done) done();
}

void model_log(int elapsed_ms) {
#if JDV_LOG_HEALTH
  // The last 8 days, one line each (log lines are cut at about 100 characters).
  for (int i = g_model->n_days - 8; i < g_model->n_days; i++) {
    if (i < 0) continue;
    const JdvDay *d = &g_model->days[i];
    int y, mo, da;
    jdv_civil(d->day_index, &y, &mo, &da);
    APP_LOG(APP_LOG_LEVEL_INFO, "%02d-%02d fl %02x steps %lu worn %u | sleep %d..%d %u min | rhr %u/%u | still %u",
            mo, da, d->flags, (unsigned long)d->steps, d->worn_minutes, d->sleep_start, d->sleep_end,
            d->est_sleep_min, d->rhr_bpm, d->rhr_samples, d->long_still_spells);
    int slot = JDV_TIMELINE_DAYS - 1 - (g_model->today - d->day_index);
    if (slot >= 0 && slot < JDV_TIMELINE_DAYS && g_model->timeline_ok[slot]) {
      APP_LOG(APP_LOG_LEVEL_INFO, "%02d-%02d wear: %u min with HR, %u min no movement, longest %u min",
              mo, da, g_model->dbg_hr[slot], g_model->dbg_zero[slot], g_model->dbg_zero_run[slot]);
    }
  }
#endif
  APP_LOG(APP_LOG_LEVEL_INFO, "built %d days (source %d) in %d ms; heap free %u",
          g_model->n_days, g_settings.source, elapsed_ms, (unsigned)heap_bytes_free());
#if JDV_LOG_HEALTH
  const JdvSummary *s = &g_model->sum;
  APP_LOG(APP_LOG_LEVEL_INFO, "steps %lu ok %d, %d/%d in zone %u-%u, trend %d",
          (unsigned long)s->steps_mean, s->steps_ok, s->in_zone, s->in_zone_of, s->zone_low,
          s->zone_high, s->steps_trend);
  APP_LOG(APP_LOG_LEVEL_INFO, "sleep %d min (bed %d) ok %d, sri %d band %d, spread %d, trend %d",
          s->sleep_mean_min, s->bed_mean_min, s->sleep_ok, s->sri, s->sri_band,
          s->wake_spread_min, s->sleep_trend);
  APP_LOG(APP_LOG_LEVEL_INFO, "rhr %d ok %d, range %d-%d ok %d, trend %d; still x10 %d ok %d trend %d",
          s->rhr_bpm, s->rhr_ok, s->range_lo, s->range_hi, s->range_ok, s->rhr_trend,
          s->spells_x10, s->still_ok, s->still_trend);
#endif
}

void model_resummarize(void) {
  JdvModel *m = g_model;
  JdvConfig cfg = settings_config();
  // Zones depend on settings (age group, fixed zone).
  for (int i = 0; i < m->n_days; i++) jdv_apply_zone(m->days, m->n_days, i, &cfg);
  jdv_summarize(m->days, m->n_days, m->today, &cfg, &m->sum);
  const JdvDay *t = jdv_find_day(m->days, m->n_days, m->today);
  m->today_still.today_spells = t ? t->long_still_spells : 0;
  m->today_still.today_longest = t ? t->longest_spell_min : 0;
}

// Every way a build ends comes here (or, with timelines still to derive, to
// s_done and, once they are there, sync_build_finished): the store is ready
// to sync.
static void built(void) {
  sync_build_finished();
  if (s_done) s_done();
}

void model_build(void (*progress)(void), void (*done)(void)) {
  sync_build_started();
  free_builder();
  s_done = done;
  done = built;
  JdvModel *m = g_model;
  memset(m, 0, sizeof(*m));
  m->redo_day = JDV_NO_DAY;

  time_t now = time(NULL);
  // The offset log first: every day's start and length come from it (D-111).
  if (!s_tz_loaded) {
    store_get_tz(&g_tz);
    s_tz_loaded = true;
  }
  int found = tz_update(&g_tz, (uint32_t)now, jdv_os_offset);
  if (found) {
    APP_LOG(APP_LOG_LEVEL_INFO, "time zone: %s; UTC offset %d min, %d log entries",
            found & JDV_TZ_TRIP ? "changed" : found & JDV_TZ_SEEDED ? "log started" : "DST change",
            tz_off_q(&g_tz, (uint32_t)now) * 15, g_tz.n);
  }
  m->today = tz_day_of(&g_tz, (uint32_t)now);
  JdvDayClock clk;
  tz_day_clock(&g_tz, m->today, &clk);
  time_t today_start = clk.start;
  m->now_idx = (int16_t)((now - today_start) / 60);
  int cm = jdv_clock_min(&clk, m->now_idx);
  m->now_min = (int16_t)(cm < 0 ? 0 : cm > JDV_MIN_PER_DAY ? JDV_MIN_PER_DAY : cm);

  const JdvSourceImpl *src = &jdv_source_demo;
  int backfill = JDV_HISTORY_DAYS;
  if (g_settings.source == JDV_SRC_DEMO_LEARNING) backfill = 4;
  if (g_settings.source == JDV_SRC_WATCH) {
    src = &jdv_source_watch;
    uint32_t t0 = prof_ms();
    HealthServiceAccessibilityMask mask = health_service_metric_accessible(
        HealthMetricStepCount, (time_t)day_start_of((uint16_t)(m->today - 1)), now);
    prof_add(PROF_HS_SUM, t0, 1);
    if (!(mask & HealthServiceAccessibilityMaskAvailable)) {
      store_put_tz(&g_tz);
      m->health_ok = false;
      m->ready = true;
      jdv_summarize(m->days, 0, m->today, NULL, &m->sum);
      if (done) done();
      return;
    }
  }
  m->health_ok = true;

  Builder *b = calloc(1, sizeof(Builder));
  if (!b) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "out of memory for the builder");
    m->ready = true;
    if (done) done();
    return;
  }
  time_ms(&b->t0, &b->ms0);
  b->failed0 = store_failed_writes();
  b->src = src;
  b->today_start = today_start;
  // The minute buffers hold the longest day a build reads (the model's days
  // and the one before them): 1,440 or 1,500 minutes, more only after a trip
  // west (D-113).
  int longest = JDV_MIN_PER_DAY;
  for (int d = (int)m->today - JDV_HISTORY_DAYS; d <= (int)m->today; d++) {
    int n = d >= 0 ? day_min((uint16_t)d) : 0;
    if (n > longest) longest = n;
  }
  b->prev = malloc(sizeof(JdvMinute) * (size_t)longest);
  b->cur = malloc(sizeof(JdvMinute) * (size_t)longest);
  b->ring = calloc(8, sizeof(JdvDayBitmaps));
  b->progress = progress;
  b->done = done;
  s_b = b;
  if (!b->prev || !b->cur || !b->ring) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "out of memory for the builder");
    free_builder();
    m->ready = true;
    if (done) done();
    return;
  }

  // The store holds one source's data (prototype: switching sources clears
  // it, a few days per tick: deleting is slow in a full store).
  b->backfill = backfill;
  if (store_get_state(&b->st, g_settings.source) && b->st.source != g_settings.source) {
    APP_LOG(APP_LOG_LEVEL_INFO, "data source changed: clearing the store (%d days left)",
            store_clear_days(&b->st));
    b->clearing = true;
    m->total = store_clear_days(&b->st);
  } else {
    start_derive(b);
  }
  b->timer = app_timer_register(1, tick, NULL);
}

bool model_init(void) {
  g_model = calloc(1, sizeof(JdvModel));
  return g_model != NULL;
}

void model_deinit(void) {
  free_builder();
  free(g_model);
  g_model = NULL;
}
