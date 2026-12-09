// store_pebble.c: the store's persist port on the watch (store.h).
#include <pebble.h>

#include "store.h"

int jdv_persist_read(uint32_t key, void *buf, int size) {
  return persist_read_data(key, buf, (size_t)size);
}

int jdv_persist_write(uint32_t key, const void *buf, int size) {
  return persist_write_data(key, buf, (size_t)size);
}

void jdv_persist_delete(uint32_t key) { persist_delete(key); }
