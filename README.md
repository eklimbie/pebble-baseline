# Joie de vivre

A Pebble Time 2 (`emery`) watchapp that shows weekly trends for four core health
metrics (steps, sleep, resting heart rate and still time) against your personal
baseline. The design and every decision behind it are in [DESIGN.md](DESIGN.md);
the mockups are in [design/mockups/](design/mockups/).

## Status: prototype (M1 to M6 on the emulator; M3, M4 and M5 also on the watch with the iPhone)

| Part | State |
| --- | --- |
| `derive.c`: day derivation, adaptive zone, sleep periods, SRI, RHR, still spells, weekly summary and trends (§4) | done, host-tested |
| `text.c`: all display wording and rounding (§4.7, §7) | done, host-tested |
| Watch UI: home in every state, 4 details with all pages, menu, About, Trends only, paused, learning, first-run message (§7); follows the Text Size with a type scale per size and layouts from measured text (§7.13); home is a list with an Options row; detail pages move one screen at a time (§7.1, §7.12) | done, checked on the emulator at Medium, Large and ExtraLarge (UI review: `design/UI-REVIEW.md`); touch is on but the emulator cannot test it (S10) |
| App Glance (§7.10): at ExtraLarge sleep in half hours so the line fits | done |
| `store.c`: minute, session, day and bitmap records in persist; state, pruning, build plan (§5) | done, host-tested |
| Ingest (§3): reads from the stored cursor (always today and yesterday), merges into the store, re-derives the last 8 days; first launch backfills up to 100 days | done; runs on the Time 2 with real data (first read ≈ 5 s, normal launch ≈ 1.1 s) |
| Data | **this watch's** HealthService (default) or the **demo** generator; switching clears the store |
| Sync (§6): `sync_pack.c` packs the store into messages, `sync.c` sends them one at a time with acks and retries, `src/pkjs/index.js` stores them in `localStorage` (§9.1) | done; packer and phone script host-tested together; runs on the emulator and with the iPhone |
| Daily wakeup (§7.11): saving screen, build, sync if the phone answers, exit; the menu's Last wakeup row shows how the last run ended | done; tested on the emulator (with and without the phone); on the Time 2 a test wakeup ran with the Pebble app closed and the iPhone locked, without backlight or vibration, and a sync still reached the phone |
| Phone settings page (§8, §9.2): `src/pkjs/settings_page.js`, opened from the gear in the Pebble app; settings go both ways in sync protocol 2 | done; works on the Time 2 with the iPhone (both directions) |
| Export (§9.3): `src/pkjs/export.js` builds the summary CSV and the full archive JSON; a phone plugin (`src/plugin/`) saves both in a folder you pick on the settings page (needs Pebble app 2.0 and the Write files permission); without it the page copies them (the archive in parts); `tools/decode_export.py` reads the archive | done; works on the iPhone (both files saved in a picked folder; Copy pastes); plugin and page also tested on the computer with fakes of the Pebble app's APIs |
| S1 and S2 (DESIGN.md §10.1): what the settings page can save, and the phone's storage | run on the iPhone (none of the page's own ways of saving a file works; pages up to 10 MB open; no storage limit up to 50 M characters); the test section is removed, and the phone deletes its saved results once |
| Health permission and app icon (§2, D-73, D-77): `usesPermissions: ["Health"]`, a 25×25 launcher icon, store icons in `design/icons/` | done; the iPhone lists the permission; the watch launcher shows the icon. The phone app needs the icon at a public URL (`images.list`, DESIGN.md D-79) |

The menu (the Options row at the bottom of home, or hold Select) has a **Prototype** section that stands in
for the phone settings page: data source (demo 100 days, demo first days, this
watch), age group, fixed zone, hide nights, resting-HR note, **Daily save**
(the 23:55 wakeup on or off), **Test wakeup** (a wakeup in 90 s: close the
app and wait for the saving screen) and **Last wakeup** (when the last wakeup
ran and whether it reached the phone, e.g. "Today 23:55 · sent to phone").
Switching the data source clears the store and reads the new source from
scratch (on the emulator about 8 s for the 100-day demo; a normal launch takes about 0.15 s). Only "This watch" data is synced;
the Sync row in the menu shows its status. The settings themselves also live on
the phone's settings page; a change on either side reaches the other.

## Building and running

```sh
pebble build
pebble install --emulator emery       # or --phone <ip>
make -C test                          # host tests: derive.c, text.c, store.c, sync_pack.c, the phone script and plugin (needs node), decode_export.py
make -C test page                     # the settings page in headless Chrome (needs google-chrome); screenshots in test/build/
pebble emu-app-config --emulator emery   # the settings page from the emulator's phone, in your browser
python3 tools/make_icons.py           # redraws the icons
python3 tools/decode_export.py joie-de-vivre-export-*.json --minutes minutes.csv --daily daily.csv
```

`pebble screenshot` applies display colour correction by default, so the
accent looks muted; add `--no-correction` to compare with the mockups.
The app reads the Text Size when it starts: to check another size, run
`pebble emu-set-content-size --emulator emery medium` (or `large`, `x-large`)
and launch the app again. The build passes `--no-warn-rwx-segments` to the
linker (in `wscript`) because SDK 4.44 links every app into one RWX segment.

## Layout

```text
src/c/derive.{c,h}     pure metric derivation (no Pebble API; compiled by test/)
src/c/text.{c,h}       pure wording and number formatting
src/c/store.{c,h}      persist layout (§5): records, state, pruning, build plan (pure)
src/c/store_pebble.c   the store's persist port on the watch
src/c/sync_pack.{c,h}  sync message contents (§6): META, the settings bytes, the record iterator (pure)
src/c/sync.{c,h}       AppMessage: HELLO, acks, retries, status for the menu
src/c/wake.{c,h}       the daily wakeup (§7.11)
src/c/model.{c,h}      settings; the build: ingest from a source, store, derive, summary
src/c/source_demo.c    generated minute records and sleep sessions
src/c/source_watch.c   HealthService minute history and sleep sessions
src/c/theme.h          colour tokens and the margin
src/c/ui/              home (list), detail (pager) and pages (layout, charts), menu, About, saving screen; draw.c has the type scale (§7.13)
src/c/main.c           launch (user or wakeup), App Glance
src/pkjs/index.js      phone side of sync: decodes messages into localStorage (§9.1); settings (§8)
src/pkjs/settings_page.js  the settings page: one HTML page opened as a data: URL (§9.2)
src/pkjs/export.js     the export files: summary CSV, archive JSON and its parts (§9.3)
src/plugin/main.js     the phone plugin: saves the export files in a folder (§9.3, D-86)
src/plugin/plugin.js   generated from export.js and main.js by tools/make_plugin.py (run by the build)
resources/images/      the 25×25 launcher icon
design/icons/          store icons (80, 144) and the icon as SVG
tools/make_icons.py    draws the icons
tools/decode_export.py reference decoder for the archive: per-minute and daily CSV
tools/make_plugin.py   joins export.js and the plugin into the plugin's one script
test/                  host unit tests (make -C test; SAN=1 for sanitizers)
spikes/probe/          throwaway app for the hardware spikes S3–S8
```
