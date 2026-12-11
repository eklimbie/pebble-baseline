# Host unit tests for the pure watch code (M1, docs/STATUS.md) and the phone side, and a check
# that every D-, S-, F- and § number the code and the docs cite exists.
# Usage: make -C test
CC ?= cc
CFLAGS = -std=c11 -Wall -Wextra -Werror -O1 -g -I../src/c
# make SAN=1 adds ASan/UBSan (needs libasan and libubsan installed); make ubsan needs neither
ifdef SAN
CFLAGS += -fsanitize=address,undefined
endif
DERIVE_SRC = ../src/c/derive.c ../src/c/text.c test_derive.c
STORE_SRC = ../src/c/store.c ../src/c/derive.c test_store.c
SYNC_SRC = ../src/c/sync_pack.c ../src/c/store.c ../src/c/tz.c ../src/c/derive.c test_sync.c
TZ_SRC = ../src/c/tz.c ../src/c/derive.c test_tz.c

all: run

build/test_derive: $(DERIVE_SRC) ../src/c/derive.h ../src/c/text.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(DERIVE_SRC) -o $@

build/test_store: $(STORE_SRC) ../src/c/store.h ../src/c/tz.h ../src/c/derive.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(STORE_SRC) -o $@

build/test_sync: $(SYNC_SRC) ../src/c/sync_pack.h ../src/c/store.h ../src/c/tz.h ../src/c/derive.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(SYNC_SRC) -o $@

build/test_tz: $(TZ_SRC) ../src/c/tz.h ../src/c/derive.h
	@mkdir -p build
	$(CC) $(CFLAGS) $(TZ_SRC) -o $@

run: build/test_derive build/test_store build/test_sync build/test_tz
	./build/test_derive
	./build/test_store
	./build/test_tz
	./build/test_sync build/sync_dump.json
	python3 ../tools/make_plugin.py
	node test_pkjs.js build/sync_dump.json
	python3 test_decode.py
	python3 ../tools/check_doc_refs.py

# Only the check of the IDs the code and the docs cite
docs:
	python3 ../tools/check_doc_refs.py

# The C tests with UBSan in trap mode: no runtime library needed; undefined behaviour stops
# the test at once (SIGILL) instead of printing a report.
UBSAN = -fsanitize=undefined -fsanitize-trap=all
ubsan: $(DERIVE_SRC) $(STORE_SRC) $(SYNC_SRC) $(TZ_SRC)
	@mkdir -p build/ubsan
	$(CC) $(CFLAGS) $(UBSAN) $(DERIVE_SRC) -o build/ubsan/test_derive
	$(CC) $(CFLAGS) $(UBSAN) $(STORE_SRC) -o build/ubsan/test_store
	$(CC) $(CFLAGS) $(UBSAN) $(SYNC_SRC) -o build/ubsan/test_sync
	$(CC) $(CFLAGS) $(UBSAN) $(TZ_SRC) -o build/ubsan/test_tz
	./build/ubsan/test_derive
	./build/ubsan/test_store
	./build/ubsan/test_tz
	./build/ubsan/test_sync build/ubsan/sync_dump.json

# The settings page in headless Chrome (needs google-chrome); screenshots in build/page-*.png
page:
	@mkdir -p build
	node test_page.js

clean:
	rm -rf build

.PHONY: all run docs ubsan page clean
