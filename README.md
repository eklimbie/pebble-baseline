# Joie de vivre

A Pebble Time 2 (`emery`) watchapp that shows four core health metrics (steps,
sleep, resting heart rate, still time) as weekly trends compared with your own
usual. The design and every decision behind it are in [DESIGN.md](DESIGN.md);
the mockups are in [design/mockups/](design/mockups/).

## Status: prototype (M1, M2, M3 and M6 on the emulator)

| Part | State |
| --- | --- |
| `derive.c`: day derivation, adaptive zone, sleep periods, SRI, RHR, still spells, weekly summary and trends (§4) | done, host-tested |
| `text.c`: all display wording and rounding (§4.7, §7) | done, host-tested |
| Watch UI: home in every state, 4 details with all pages, menu, About, Trends only, paused, learning, first-run message (§7) | done, checked against the mockups on the emulator |
| App Glance (§7.10) | done |
| `store.c`: minute, session, day and bitmap records in persist; state, pruning, build plan (§5) | done, host-tested |
| Ingest (§3): reads from the stored cursor (always today and yesterday), merges into the store, re-derives the last 8 days; first launch backfills up to 100 days | done; runs on the Time 2 with real data (first read ≈ 5 s, normal launch ≈ 1.1 s) |
| Data | **demo** generator (default) or **this watch's** HealthService; switching clears the store |
| Sync (§6): `sync_pack.c` packs the store into messages, `sync.c` sends them one at a time with acks and retries, `src/pkjs/index.js` stores them in `localStorage` (§9.1) | done; packer and phone script host-tested together; runs on the emulator; not yet tried with the iPhone |
| Daily wakeup (§7.11): saving screen, build, sync if the phone answers, exit | done; tested on the emulator (with and without the phone) |
| Phone settings page and export (§8, §9.2, §9.3) | not started |

The menu (hold Select on home) has a **Prototype** section that stands in
for the phone settings page: data source (demo 100 days, demo first days, this
watch), age group, fixed zone, hide nights, resting-HR note, **Daily save**
(the 04:00 wakeup on or off) and **Test wakeup** (a wakeup in 90 s: close the
app and wait for the saving screen). Switching the data source clears the store
and reads the new source from scratch (on the emulator about 8 s for the 100-day
demo; a normal launch takes about 0.15 s). Only "This watch" data is synced;
the Sync row in the menu shows its status.

## Building and running

```sh
pebble build
pebble install --emulator emery       # or --phone <ip>
make -C test                          # host tests: derive.c, text.c, store.c, sync_pack.c and the phone script (needs node)
```

`pebble screenshot` applies display colour correction by default, so the
accent looks muted; add `--no-correction` to compare with the mockups.

## Layout

```text
src/c/derive.{c,h}     pure metric derivation (no Pebble API; compiled by test/)
src/c/text.{c,h}       pure wording and number formatting
src/c/store.{c,h}      persist layout (§5): records, state, pruning, build plan (pure)
src/c/store_pebble.c   the store's persist port on the watch
src/c/sync_pack.{c,h}  sync message contents (§6): META and the record iterator (pure)
src/c/sync.{c,h}       AppMessage: HELLO, acks, retries, status for the menu
src/c/wake.{c,h}       the daily wakeup (§7.11)
src/c/model.{c,h}      settings; the build: ingest from a source, store, derive, summary
src/c/source_demo.c    generated minute records and sleep sessions
src/c/source_watch.c   HealthService minute history and sleep sessions
src/c/theme.h          colour tokens and layout constants
src/c/ui/              home, detail pages, menu, About, saving screen, drawing helpers
src/c/main.c           launch (user or wakeup), App Glance
src/pkjs/index.js      phone side of sync: decodes messages into localStorage (§9.1)
test/                  host unit tests (make -C test; SAN=1 for sanitizers)
spikes/probe/          throwaway app for the hardware spikes S3–S8
```
