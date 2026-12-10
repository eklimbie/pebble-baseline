// store_pebble.c: the store's persist port on the watch (store.h).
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
