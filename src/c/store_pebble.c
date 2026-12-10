// store_pebble.c: the store's persist port on the watch (store.h).
//
// The only file that calls persist_* for the store, so store.c stays pure C and
// the host tests can swap in a fake. Each call is also timed for prof.
// In a launch (§3): wherever the store is used (steps 1–3).
// Spec: §5; D-61, D-100 (what lookups cost).
// Owns: nothing.
#include <pebble.h>

#include "prof.h"
#include "store.h"

int jdv_persist_read(uint32_t key, void *buf, int size) {
  uint32_t t0 = prof_ms();
  int n = persist_read_data(key, buf, (size_t)size);
  prof_read(key, t0, n >= 0);
  return n;
}

int jdv_persist_write(uint32_t key, const void *buf, int size) {
  uint32_t t0 = prof_ms();
  int n = persist_write_data(key, buf, (size_t)size);
  prof_add(PROF_WRITE, t0, 1);
  return n;
}

void jdv_persist_delete(uint32_t key) {
  uint32_t t0 = prof_ms();
  persist_delete(key);
  prof_add(PROF_DELETE, t0, 1);
}
