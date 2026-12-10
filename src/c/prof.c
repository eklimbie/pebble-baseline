// prof.c: launch cost counters for the app log (prof.h).
// Overview: prof.h.
#include "prof.h"

#define SLOWEST 3

static time_t s_t0;
static uint16_t s_ms0;
static ProfSection s_cur;
typedef struct {
  struct {
    uint16_t calls;
    uint16_t items;
    uint32_t ms;
  } k[PROF_COUNT];
  uint16_t spread[6];  // reads of existing keys by ms: 0, 1, 2-3, 4-7, 8-31, 32+
  struct {
    uint32_t key, at;
    uint16_t ms;
  } slow[SLOWEST];  // the slowest reads of existing keys, slowest first
} Section;
static Section s_s[PROF_S_COUNT];

void prof_start(void) {
  time_ms(&s_t0, &s_ms0);
  s_cur = PROF_S_INIT;
}

uint32_t prof_ms(void) {
  time_t t;
  uint16_t ms;
  time_ms(&t, &ms);
  return (uint32_t)((t - s_t0) * 1000 + ms - s_ms0);
}

ProfSection prof_section(ProfSection s) {
  ProfSection was = s_cur;
  s_cur = s;
  return was;
}

static uint32_t since(uint32_t t0) {
  uint32_t ms = prof_ms() - t0;
  return ms > 60000 ? 0 : ms;  // the emulator's clock can step back
}

static void add(ProfKind k, uint32_t ms, int items) {
  s_s[s_cur].k[k].calls++;
  s_s[s_cur].k[k].items += (uint16_t)items;
  s_s[s_cur].k[k].ms += ms;
}

void prof_add(ProfKind k, uint32_t t0, int items) { add(k, since(t0), items); }

void prof_read(uint32_t key, uint32_t t0, bool found) {
  uint32_t ms = since(t0);
  add(found ? PROF_READ : PROF_ABSENT, ms, 1);
  if (!found) return;
  int b = ms == 0 ? 0 : ms == 1 ? 1 : ms < 4 ? 2 : ms < 8 ? 3 : ms < 32 ? 4 : 5;
  s_s[s_cur].spread[b]++;
  for (int i = 0; i < SLOWEST; i++) {
    if (ms <= s_s[s_cur].slow[i].ms) continue;
    for (int j = SLOWEST - 1; j > i; j--) s_s[s_cur].slow[j] = s_s[s_cur].slow[j - 1];
    s_s[s_cur].slow[i].key = key;
    s_s[s_cur].slow[i].at = t0;
    s_s[s_cur].slow[i].ms = (uint16_t)ms;
    break;
  }
}

void prof_log(ProfSection sec, const char *what) {
  const Section *s = &s_s[sec];
  APP_LOG(APP_LOG_LEVEL_INFO, "prof %s: persist %u rd %lu ms, %u absent %lu ms, %u wr %lu ms, %u del %lu ms",
          what, s->k[PROF_READ].calls, (unsigned long)s->k[PROF_READ].ms, s->k[PROF_ABSENT].calls,
          (unsigned long)s->k[PROF_ABSENT].ms, s->k[PROF_WRITE].calls, (unsigned long)s->k[PROF_WRITE].ms,
          s->k[PROF_DELETE].calls, (unsigned long)s->k[PROF_DELETE].ms);
  APP_LOG(APP_LOG_LEVEL_INFO, "prof %s: health min %u calls %u rec %lu ms, ses %u %lu ms, sum %u %lu ms",
          what, s->k[PROF_HS_MIN].calls, s->k[PROF_HS_MIN].items, (unsigned long)s->k[PROF_HS_MIN].ms,
          s->k[PROF_HS_SES].calls, (unsigned long)s->k[PROF_HS_SES].ms, s->k[PROF_HS_SUM].calls,
          (unsigned long)s->k[PROF_HS_SUM].ms);
  if (s->k[PROF_READ].calls) {
    APP_LOG(APP_LOG_LEVEL_INFO, "prof %s: rd by ms 0:%u 1:%u 2-3:%u 4-7:%u 8-31:%u 32+:%u", what,
            s->spread[0], s->spread[1], s->spread[2], s->spread[3], s->spread[4], s->spread[5]);
    // key ms@start: key = kind << 24 | day << 8 | block (store.h), start in ms since launch.
    APP_LOG(APP_LOG_LEVEL_INFO, "prof %s: slow rd %08lx %u@%lu %08lx %u@%lu %08lx %u@%lu", what,
            (unsigned long)s->slow[0].key, s->slow[0].ms, (unsigned long)s->slow[0].at,
            (unsigned long)s->slow[1].key, s->slow[1].ms, (unsigned long)s->slow[1].at,
            (unsigned long)s->slow[2].key, s->slow[2].ms, (unsigned long)s->slow[2].at);
  }
  memset(&s_s[sec], 0, sizeof(s_s[sec]));
}
