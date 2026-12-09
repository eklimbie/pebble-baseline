// model.c: settings persistence and the incremental build of day records
// from the store (§5) and a data source.
#include "model.h"
#include "store.h"
#include "sync.h"

#include <stddef.h>

#define SETTINGS_KEY 0x10000000u  // kind 0x10 << 24 (§5)
#define SETTINGS_VERSION 1
#define SETTINGS_V1_SIZE 14  // before the wakeup fields: a shorter value still reads
_Static_assert(offsetof(JdvSettings, wake_on) >= SETTINGS_V1_SIZE, "settings layout");
#define MAX_DAY_SESSIONS 64  // all types, previous and this day

JdvSettings g_settings;
JdvModel *g_model;

// ------------------------------------------------------------ settings

static void settings_defaults(void) {
  g_settings = (JdvSettings){
    .version = SETTINGS_VERSION,
    .zone_low = 7000,
    .zone_high = 8000,
    .source = JDV_SRC_DEMO,
    .wake_on = true,
    .wake_min = 4 * 60,  // 04:00 (D-36)
  };
}

void settings_load(void) {
  settings_defaults();
  JdvSettings s = g_settings;  // fields a shorter stored value lacks keep their defaults
  if (persist_exists(SETTINGS_KEY) &&
      persist_read_data(SETTINGS_KEY, &s, sizeof(s)) >= SETTINGS_V1_SIZE &&
      s.version == SETTINGS_VERSION && s.source < JDV_SRC_COUNT && s.wake_min < 24 * 60) {
    g_settings = s;
  }
}

void settings_save(void) {
  persist_write_data(SETTINGS_KEY, &g_settings, sizeof(g_settings));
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
// src_from to today are read from the source and merged into the store;
// derive_from..today are re-derived (the timelines need the last 8 days'
// minutes); older days load from their stored DAY records.

typedef struct {
  const JdvSourceImpl *src;
  JdvStoreState st;
  JdvBuildPlan plan;
  time_t today_start;
  uint16_t day;          // next day to derive
  int first_derived;     // index in g_model->days of the first derived day
  int8_t utc_offset_q;
  JdvMinute *prev, *cur;
  bool have_prev;
  JdvDayBitmaps *ring;   // 8 days, index day_index % 8
  uint16_t ring_day[8];  // which day each ring slot holds (JDV_NO_DAY = none)
  JdvSession ses[MAX_DAY_SESSIONS];
  JdvSession day_ses[JDV_SES_PER_BLOCK * JDV_SES_BLOCKS];
  time_t newest;
  int src_days, min_writes;
  int backfill;   // days an empty store reads from the source
  bool clearing;  // deleting another source's data first
  void (*progress)(void);
  void (*done)(void);
  AppTimer *timer;
  time_t t0;
  uint16_t ms0;
} Builder;

static Builder *s_b;

static void finish(void);

// Sessions for a day derived from the store: those starting on the previous
// day or this day that overlap the two (a session cannot span 24 h).
static int stored_sessions(Builder *b, uint16_t di, time_t day_start) {
  int n = 0;
  for (int k = 1; k >= 0; k--) n += store_get_sessions(&b->st, (uint16_t)(di - k), b->ses + n, MAX_DAY_SESSIONS - n);
  int kept = 0;
  for (int i = 0; i < n; i++) {
    if (b->ses[i].end > (uint32_t)(day_start - JDV_DAY_SECONDS) &&
        b->ses[i].start < (uint32_t)(day_start + JDV_DAY_SECONDS)) {
      b->ses[kept++] = b->ses[i];
    }
  }
  return kept;
}

static void build_day(Builder *b) {
  JdvModel *m = g_model;
  uint16_t di = b->day;
  int back = m->today - di;
  // Prototype: assumes 24-hour days (off by an hour across a DST change).
  time_t day_start = b->today_start - (time_t)back * JDV_DAY_SECONDS;
  int16_t now_min = back == 0 ? m->now_min : JDV_MIN_PER_DAY;
  bool from_src = di >= b->plan.src_from;

  JdvDay old;
  bool have_old = !from_src && store_get_day(&b->st, di, &old);  // source days need no old record
  uint64_t present = store_get_minutes(&b->st, di, (uint32_t)day_start, b->cur);

  int n_ses = 0;
  int32_t total;
  if (from_src) {
    time_t newest = 0;
    total = b->src->day(di, day_start, now_min, b->cur, b->ses, &n_ses, MAX_DAY_SESSIONS, &newest);
    if (newest > b->newest) b->newest = newest;
    b->src_days++;
    if (di >= b->plan.keep_min_from) b->min_writes += store_put_minutes(&b->st, di, b->cur, present);
    int k = 0;
    for (int i = 0; i < n_ses && k < (int)ARRAY_LENGTH(b->day_ses); i++) {
      if (b->ses[i].start >= (uint32_t)day_start &&
          b->ses[i].start < (uint32_t)(day_start + JDV_DAY_SECONDS)) {
        b->day_ses[k++] = b->ses[i];
      }
    }
    store_put_sessions(&b->st, di, b->day_ses, k);
  } else {
    n_ses = stored_sessions(b, di, day_start);
    total = have_old ? (int32_t)old.steps : -1;  // keep the OS's day total (§4.1)
  }

  JdvDayInput in = {
    .day_index = di,
    .day_start = (uint32_t)day_start,
    .utc_offset_q = b->utc_offset_q,
    .mins = b->cur,
    .prev_mins = b->have_prev ? b->prev : NULL,
    .sessions = b->ses,
    .n_sessions = n_ses,
    .steps_total = total,
    .now_min = now_min,
    .vmc_still = JDV_VMC_UNCALIBRATED,
  };
  int slot = back < JDV_TIMELINE_DAYS ? JDV_TIMELINE_DAYS - 1 - back : -1;
  JdvDay *d = &m->days[m->n_days];
  JdvDayBitmaps *bmp = &b->ring[di % 8];
  jdv_derive_day(&in, d, bmp, slot >= 0 ? m->timeline[slot] : NULL);
  if (slot >= 0) {
    m->timeline_ok[slot] = true;
    int hr = 0, zero = 0, run = 0, best = 0;
    for (int i = 0; i < JDV_MIN_PER_DAY; i++) {
      const JdvMinute *mm = &b->cur[i];
      bool rec = !(mm->flags & (JDV_MF_INVALID | JDV_MF_MISSING));
      if (rec && mm->hr_bpm) hr++;
      if (rec && mm->vmc == 0 && mm->steps == 0) {
        zero++;
        if (++run > best) best = run;
      } else {
        run = 0;
      }
    }
    m->dbg_hr[slot] = (uint16_t)hr;
    m->dbg_zero[slot] = (uint16_t)zero;
    m->dbg_zero_run[slot] = (uint16_t)best;
  }
  b->ring_day[di % 8] = di;
  if (di >= b->plan.keep_bmp_from) store_put_bitmaps(&b->st, di, bmp);

  // SRI over this day and the 7 before it.
  const JdvDayBitmaps *win[8];
  for (int k = 0; k < 8; k++) {
    int dd = di - 7 + k;
    win[k] = b->ring_day[dd % 8] == dd ? &b->ring[dd % 8] : NULL;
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

  JdvMinute *t = b->prev;
  b->prev = b->cur;
  b->cur = t;
  b->have_prev = true;
  b->day++;
}

static void start_derive(Builder *b) {
  JdvModel *m = g_model;
  jdv_build_plan(&b->st, m->today, (uint32_t)b->today_start, JDV_HISTORY_DAYS, b->backfill, &b->plan);
  const JdvBuildPlan *p = &b->plan;

  // Older days: their stored summaries.
  m->n_days = 0;
  if (p->derive_from > p->first_day) {
    m->n_days = store_get_days(&b->st, p->first_day, (uint16_t)(p->derive_from - 1), m->days, JDV_HISTORY_DAYS);
  }
  b->first_derived = m->n_days;
  // The SRI window and the previous day's minutes for the first derived day.
  for (int k = 0; k < 8; k++) b->ring_day[k] = JDV_NO_DAY;
  for (int dd = p->derive_from - 7; dd < p->derive_from; dd++) {
    if (dd >= 0 && store_get_bitmaps(&b->st, (uint16_t)dd, &b->ring[dd % 8])) b->ring_day[dd % 8] = (uint16_t)dd;
  }
  int back = m->today - (p->derive_from - 1);
  b->have_prev = p->derive_from > 0 &&
                 store_get_minutes(&b->st, (uint16_t)(p->derive_from - 1),
                                   (uint32_t)(b->today_start - (time_t)back * JDV_DAY_SECONDS), b->prev) != 0;
  b->day = p->derive_from;
  m->total = m->today - p->derive_from + 1;
  m->progress = 0;
  b->src->begin(p->src_from, m->today, b->today_start);
}

static void tick(void *ctx) {
  Builder *b = s_b;
  b->timer = NULL;
  if (b->clearing) {
    if (store_clear_step(&b->st, g_settings.source, 1)) {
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
  // an unfinished clear continues.
  if (s_b->st.version == JDV_STORE_VERSION) store_put_state(&s_b->st);
  s_b->src->end();  // idempotent; also when a build is cancelled midway
  free(s_b->prev);
  free(s_b->cur);
  free(s_b->ring);
  free(s_b);
  s_b = NULL;
}

static void finish(void) {
  Builder *b = s_b;
  JdvModel *m = g_model;
  JdvConfig cfg = settings_config();
  for (int i = 0; i < m->n_days; i++) jdv_apply_zone(m->days, m->n_days, i, &cfg);
  store_put_days(&b->st, &m->days[b->first_derived], m->n_days - b->first_derived);
  if ((uint32_t)b->newest > b->st.min_end) b->st.min_end = (uint32_t)b->newest;
  int pruned = store_prune(&b->st, m->today, 30);  // free_builder() saves the state

  void (*done)(void) = b->done;
  time_t t1;
  uint16_t ms1;
  time_ms(&t1, &ms1);
  // The emulator's sub-second clock is not monotonic: trust this on hardware only.
  int elapsed = (int)((t1 - b->t0) * 1000 + ms1 - b->ms0);
  APP_LOG(APP_LOG_LEVEL_INFO, "plan: first %u, source from %u, derive from %u; %d source days, "
          "%d minute values written, %d days pruned",
          b->plan.first_day, b->plan.src_from, b->plan.derive_from, b->src_days, b->min_writes, pruned);
  free_builder();
  model_resummarize();
  m->ready = true;
  model_log(elapsed);
  if (done) done();
}

void model_log(int elapsed_ms) {
  const JdvSummary *s = &g_model->sum;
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
  APP_LOG(APP_LOG_LEVEL_INFO, "built %d days (source %d) in %d ms; heap free %u",
          g_model->n_days, g_settings.source, elapsed_ms, (unsigned)heap_bytes_free());
  APP_LOG(APP_LOG_LEVEL_INFO, "steps %lu ok %d, %d/%d in zone %u-%u, trend %d",
          (unsigned long)s->steps_mean, s->steps_ok, s->in_zone, s->in_zone_of, s->zone_low,
          s->zone_high, s->steps_trend);
  APP_LOG(APP_LOG_LEVEL_INFO, "sleep %d min (bed %d) ok %d, sri %d band %d, spread %d, trend %d",
          s->sleep_mean_min, s->bed_mean_min, s->sleep_ok, s->sri, s->sri_band,
          s->wake_spread_min, s->sleep_trend);
  APP_LOG(APP_LOG_LEVEL_INFO, "rhr %d ok %d, range %d-%d ok %d, trend %d; still x10 %d ok %d trend %d",
          s->rhr_bpm, s->rhr_ok, s->range_lo, s->range_hi, s->range_ok, s->rhr_trend,
          s->spells_x10, s->still_ok, s->still_trend);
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

static void (*s_done)(void);

// Every way a build ends comes here: the store is ready to sync.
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

  time_t now = time(NULL);
  struct tm *lt = localtime(&now);
  m->today = jdv_day_index(lt->tm_year + 1900, lt->tm_mon + 1, lt->tm_mday);
  int8_t off_q = (int8_t)(lt->tm_gmtoff / 900);
  time_t today_start = time_start_of_today();
  m->now_min = (int16_t)((now - today_start) / 60);

  const JdvSourceImpl *src = &jdv_source_demo;
  int backfill = JDV_HISTORY_DAYS;
  if (g_settings.source == JDV_SRC_DEMO_LEARNING) backfill = 4;
  if (g_settings.source == JDV_SRC_WATCH) {
    src = &jdv_source_watch;
    HealthServiceAccessibilityMask mask = health_service_metric_accessible(
        HealthMetricStepCount, today_start - JDV_DAY_SECONDS, now);
    if (!(mask & HealthServiceAccessibilityMaskAvailable)) {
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
  b->src = src;
  b->today_start = today_start;
  b->utc_offset_q = off_q;
  b->prev = malloc(sizeof(JdvMinute) * JDV_MIN_PER_DAY);
  b->cur = malloc(sizeof(JdvMinute) * JDV_MIN_PER_DAY);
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

void model_init(void) {
  g_model = calloc(1, sizeof(JdvModel));
}

void model_deinit(void) {
  free_builder();
  free(g_model);
  g_model = NULL;
}
