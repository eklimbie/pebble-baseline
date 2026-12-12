# Reading the code

This guide follows one launch of Baseline from start to finish. It names each file and function in the order they run. Open the files beside it: every name here can be found with your editor's search.

DESIGN.md §3 gives the run sequence that every launch follows:

1. **Ingest**: read new minutes and sessions from HealthService into the watch's store.
2. **Derive**: compute the day records and the week's summary from the store.
3. **Sync**: send everything the phone does not have yet.
4. **UI**: show the screens. A wakeup run shows the "Saving" screen instead.
5. **Glance and wakeup**: update the launcher's line and schedule the next daily wakeup.

Two things help along the way:

- **The header at the top of every file.** It says what the file does, where it runs in the sequence above ("In a launch"), which DESIGN sections and decisions it implements ("Spec"), and which memory it allocates and frees ("Owns").
- **Notes on C, Pebble and JavaScript.** Where a C idea or a Pebble convention first appears, a comment starting with `C:`, `Pebble:` or `JS:` explains it. To list them all, run `grep -rn '// C:\|// Pebble:\|// JS:' src`. They cover:
  - structs and fixed-width integers: [derive.h](../src/c/derive.h)
  - `static`: [store.c](../src/c/store.c)
  - pointers and who frees memory: [model.c](../src/c/model.c)
  - little-endian bytes: [sync_pack.c](../src/c/sync_pack.c)
  - callbacks and the event loop: [main.c](../src/c/main.c), [sync.c](../src/c/sync.c)
  - creating and destroying windows and layers: [ui/home.c](../src/c/ui/home.c)
  - why a wakeup run exits: [main.c](../src/c/main.c)
  - `setItem()` and base64 on the phone: [index.js](../src/pkjs/index.js)

## 1. Before `main`: what gets installed

- [package.json](../package.json) describes the app to the Pebble tools:
  - the name, the target (`emery`, the Time 2), and that it is an app, not a watch face;
  - the capabilities `health` (HealthService) and `configurable` (a settings page);
  - the message keys `Cmd`, `Seq`, `Data`, `Cursor` and `Status`, which the watch and the phone use to label the parts of a message;
  - the phone plugin's script.
- [wscript](../wscript) is the build script that `pebble build` runs:
  - It compiles every `src/c/**/*.c` file into the watch app.
  - It reads the app's version from `package.json` and passes it to the C code as `JDV_VERSION_MAJOR`, `_MINOR` and `_PATCH`, which `META` reports to the phone.
  - It bundles `src/pkjs/*.js` into the phone script, with [index.js](../src/pkjs/index.js) as its entry point.
  - It first joins [export.js](../src/pkjs/export.js) and [src/plugin/main.js](../src/plugin/main.js) into `src/plugin/plugin.js`, using [tools/make_plugin.py](../tools/make_plugin.py).
- The result is `build/pebble-baseline.pbw` (named after the project folder), one file holding all three: the watch app, the phone script and the plugin. The Pebble app on the phone installs the watch part and keeps the scripts.

## 2. The start: `main()` → `init()` ([main.c](../src/c/main.c))

`main()` calls `init()`, then `app_event_loop()`, then `deinit()`. Everything between start and exit happens in callbacks that the event loop calls: timers, buttons, messages.

`init()` runs in this order:

1. `launch_reason()`: was the app opened by the user, or by the daily wakeup?
2. `ui_init()` ([ui/draw.c](../src/c/ui/draw.c)): reads the watch's Text Size once and picks the fonts (D-91).
3. `settings_load()` ([model.c](../src/c/model.c)): reads the settings from persist. A missing or damaged value falls back to the defaults.
4. `model_init()`: allocates `g_model`, which holds the day records and the summary every screen reads.
5. `sync_init()` ([sync.c](../src/c/sync.c)): registers the AppMessage callbacks and opens the message buffers.
6. `home_push()` ([ui/home.c](../src/c/ui/home.c)) for a user launch, or `saving_push()` ([ui/saving.c](../src/c/ui/saving.c)) for a wakeup run, with its 15 s and 60 s timers (section 7).
7. `wake_init()` and `wake_schedule()` ([wake.c](../src/c/wake.c)): cancel this app's wakeups and schedule the next daily one, at 23:55. This happens before the build, so even a run that is cut short leaves one (D-118).
8. `model_build(on_progress, on_built)`: starts steps 1 and 2 and returns at once. The build then runs in small steps on a timer, so the screen stays responsive.

## 3. Ingest and derive: the build ([model.c](../src/c/model.c))

The build keeps its working state in a `Builder`, which is freed when the build ends. `g_model` keeps the results.

### Starting: `model_build()`

1. It finds today's day index (days since 2020-01-01) and the minute of the day.
2. It picks the source: [source_watch.c](../src/c/source_watch.c) (HealthService) or [source_demo.c](../src/c/source_demo.c) (generated data, for the emulator).
3. For the watch, it checks that Pebble Health is on. If it is off, home says "Turn on Pebble Health in the Pebble app to use Baseline." and nothing more happens.
4. It allocates the `Builder` and two days of minute buffers.
5. `store_get_state()` ([store.c](../src/c/store.c)) reads the store's state. The state holds the ingest cursor (the end of the newest minute stored) and the oldest and newest day of each kind of record.
6. If the data source changed, the store is cleared a few days per tick (`store_clear_step`) before anything else.
7. `start_derive()` makes the plan:
   - `jdv_check_cursor()` resets a cursor that lies in the future, for example after the clock went back.
   - `jdv_build_plan()` ([store.c](../src/c/store.c)) decides three days: the first day the screens need (`first_day`), the first day to read from the source (`src_from`), and the first day to derive again (`derive_from`).
   - `store_get_days()` loads the stored records of the older days as they are.
   - `src->begin()` prepares the source.

### Each tick: `build_tick()` → `build_day()`

`build_tick()` builds a few days, then waits for the next timer tick. For each day, `build_day()` does this:

1. **A stored day with a current record** is kept as it is. Its still-time timeline is made later, once the data is on screen.
2. **Otherwise it gathers the day's minutes:**
   - `ring_fill()` reads the bitmaps of the 7 days before it, which the sleep regularity index (SRI) needs.
   - `load_prev()` reads the previous day's minutes, for a night that started before midnight.
   - `store_get_minutes()` reads this day's stored minutes.
3. **For a source day, the source reads new data** with `src->day()`. On the watch that is `watch_day()` in [source_watch.c](../src/c/source_watch.c):
   - `health_service_get_minute_history()` reads the minutes from an hour before the cursor on (D-100).
   - `health_service_activities_iterate()` reads the sleep and activity sessions. PebbleOS keeps only last night's and today's (S18 in [spikes.md](spikes.md)).
   - `health_service_sum()` reads the day's step total.

   It lays the new records over the stored minutes (D-58, D-62).

   For a source day before today (yesterday, mostly), the source no longer returns every session: PebbleOS deleted yesterday's walks and the night before at midnight. So `build_day()` also reads the stored sessions of that day and the day before, and `jdv_add_pruned()` ([derive.c](../src/c/derive.c)) adds the ones the OS has deleted to what the source returned (D-106). Without that, each launch would derive yesterday without its night.
4. **`jdv_derive_day()`** ([derive.c](../src/c/derive.c)) computes the day's record from the minutes and sessions: steps, worn time, the sleep period, the night's resting HR and the still spells. It also fills the sleep and worn bitmaps and the timeline. It is pure C: no Pebble calls, so the host tests run it.
5. **Writes**, in the order the next build will read them:
   - `store_put_minutes()` writes the minute blocks that changed.
   - `store_put_sessions()` writes the day's sessions.
   - `store_write_bitmaps()` or `store_put_bitmaps()` writes the bitmaps.

   The store compares with what it holds and writes only what changed: on the watch, persist access is the slow part (D-61, D-100).
6. **`jdv_sri()`** computes the sleep regularity index over this day and the 7 before it.

### The end: `finish()`

1. `model_resummarize()`:
   - `jdv_apply_zone()` sets each day's step zone (§4.1).
   - `jdv_summarize()` makes the week's summary that the screens show: steps, sleep, resting HR, still time, and their trends.
2. `store_put_days()` writes the day records, 8 to a persist value.
3. The ingest cursor moves to the newest minute read. If a write failed, it moves back to the start of that day, so the next launch reads the day again.
4. `store_prune()` deletes what is past its retention (§5). `store_put_state()` saves the state.
5. `g_model->ready` becomes true, and the screens show the data.
6. Then the timelines:
   - In a user launch, `timelines_tick()` → `timeline_day()` derives the last days' still-time timelines, one per tick.
   - Then `free_builder()` frees the `Builder`, `model_log()` writes one line to the app log, and `sync_build_finished()` lets the sync start.
   - A wakeup run skips the timelines, because nothing shows them.

## 4. Sync ([sync.c](../src/c/sync.c), [sync_pack.c](../src/c/sync_pack.c) ⇄ [index.js](../src/pkjs/index.js))

Sync waits for two things: the build has finished (`sync_build_finished()`), and the phone's script has said `HELLO`. The phone says `HELLO` when it starts (`inbox_received()` sets `js_ready`). Then `start()` runs:

1. **META.** `send_meta()` packs META with `jdv_sync_meta()`: protocol, today, the time zone, the app version and the settings. `send_current()` sends it.
2. **The phone's cursor.** The phone's `onMessage()` stores the watch's settings and answers `ACK` with its cursor: the first day it does not have yet. For demo data the phone stores only the settings, and the sync ends there.
3. **The records.** `on_ack()` reads the cursor and starts the iterator (`jdv_sync_begin`). After that, each `ACK` leads to `pack_next()` → `jdv_sync_next()`, which packs the next message: DAY records, then BMP (bitmaps), then SES (sessions), then MIN (minute blocks), from the cursor's day on.
   - One message is in flight at a time.
   - A message does at most 50 store lookups (D-68). When the budget runs out, the next tick packs again.
   - A message with no `ACK` after 10 s goes again after 0.5, 1 and 2 s. After the third retry, the sync stops.
4. **The phone stores each message** (`storeDays`, `storeBitmaps`, `storeSessions`, `storeMinutes`) and acknowledges it only after `localStorage.setItem()` has worked. When storage is full, it answers `FULL` for minutes and `ERROR` for the rest.
5. **DONE.** The last message carries the new cursor (`Cursor`). The phone saves it as `meta.sync_day`. The watch, on the `ACK` of DONE, saves `synced_day` and the time of the sync in its state (`store_put_state`).

Each message's byte layout is in DESIGN §6. [test/test_sync.c](../test/test_sync.c) and [test/test_pkjs.js](../test/test_pkjs.js) check that the watch and the phone agree on it.

## 5. The screens ([src/c/ui/](../src/c/ui))

- **Home** ([home.c](../src/c/ui/home.c)):
  - `load()` creates a MenuLayer (the rows), a header layer and a layer for the other states (loading, paused, Health off).
  - `apply_mode()` shows the layers for the current state (`current_mode()`).
  - Each row is drawn by `draw_row()` → `row_put()`. Its words come from `jdv_home_row()` in [text.c](../src/c/text.c), which turns the summary into rounded values and trend words (§4.7, D-25).
- **A metric's detail** ([detail.c](../src/c/ui/detail.c), [pages.c](../src/c/ui/pages.c)):
  - Select on a row calls `detail_push()`.
  - `pages_layout()` reads what the charts need from `g_model` once (`fill()`), then splits the metric into pages that each fit on one screen.
  - Each page layer's draw callback calls `pages_draw()`.
  - The texts come from `jdv_detail_text()` and `jdv_accuracy_text()` ([text.c](../src/c/text.c)).
- **The menu** ([menu.c](../src/c/ui/menu.c)):
  - The Options row calls `menu_push()`.
  - `select()` changes a setting, saves it (`settings_save`) and tells sync (`sync_settings_changed`), so the phone's page shows it. If the build has finished, it also makes the summary again (`model_resummarize`).
  - Changing the data source starts a new build.
- **About** ([about.c](../src/c/ui/about.c)): a scrolling page with `jdv_about_text()`.

The colours are in [theme.h](../src/c/theme.h). The type scale and the shared drawing helpers are in [draw.c](../src/c/ui/draw.c).

## 6. The exit: `deinit()` ([main.c](../src/c/main.c))

When the last window closes, `app_event_loop()` returns and `deinit()` runs:

1. `app_glance_reload(glance_reload, …)` sets the launcher's line under the app's name. `glance_reload()` gets the text from `jdv_glance_text()` ([text.c](../src/c/text.c)): steps and sleep, "Insights paused", "Learning your baseline", or nothing in Trends only (D-34).
2. `sync_deinit()`, `home_destroy()` and `model_deinit()` free what `init()` allocated.

## 7. A wakeup launch

Every day at 23:55 (before PebbleOS deletes the day's sessions at midnight; not a setting, D-118), PebbleOS starts the app with `launch_reason()` = `APP_LAUNCH_WAKEUP`. The run is the same as above with three differences:

1. **The screen.** `saving_push()` shows "Saving today's data…" with a progress bar instead of home ([saving.c](../src/c/ui/saving.c)).
2. **The time limits.** `init()` starts two timers: `hello_wait_over()` after 15 s, and `time_limit()` after 60 s.
3. **The early exit.** `wake_check_exit()` runs after each sync step. It ends the run when one of these happens:
   - the sync is done;
   - the sync failed;
   - the data is demo data;
   - 15 s passed without a `HELLO`;
   - 60 s passed (the `time_limit()` timer).

   `exit_soon()` then does three things:
   - `wake_record()` ([wake.c](../src/c/wake.c)) keeps how the run ended, for the menu's "Last wakeup" row (D-89);
   - `saving_finish()` fills the bar;
   - after 0.6 s, `do_exit()` closes every window (`window_stack_pop_all`), and the app ends.

The run is short because it opens over the watch face unasked (D-37).

## 8. The phone ([src/pkjs/](../src/pkjs), [src/plugin/](../src/plugin))

The Pebble app starts [index.js](../src/pkjs/index.js) when the watch app opens. It runs while the watch app is open:

- **`'ready'`** notes the watch's model and firmware for the archive (`watchInfo`), sends settings still waiting from the page (`sendSettings`), then says `HELLO` (`hello`).
- **`'appmessage'`** → `onMessage()` checks each message's shape (`wellFormed`), stores it and acknowledges it (section 4). The keys it writes are listed in DESIGN §9.1.
- **`'showConfiguration'`** opens the settings page when you open the app's settings in the Pebble app:
  - `pageUrl()` builds one self-contained page with [settings_page.js](../src/pkjs/settings_page.js).
  - It carries the export files that [export.js](../src/pkjs/export.js) builds: the summary CSV and the archive JSON (§9.3).
- **`'webviewclosed'`** gets the page's answer (`parseResponse`), saves the settings and sends them to the watch (`applySettings` → `sendSettings`). It also notes which export parts were saved (`noteSaved`).
- **The plugin** ([src/plugin/main.js](../src/plugin/main.js)) runs when the page saves to a folder. It shares the phone script's storage, builds the same files with export.js and writes them to the folder you picked (D-86).

## Tests

`make -C test` compiles the pure C files on your computer and checks them against fixed example data:

- [derive.c](../src/c/derive.c) and [text.c](../src/c/text.c): [test_derive.c](../test/test_derive.c)
- [store.c](../src/c/store.c), against a fake persist: [test_store.c](../test/test_store.c)
- [sync_pack.c](../src/c/sync_pack.c): [test_sync.c](../test/test_sync.c)

The same command runs two more checks:

- [test_pkjs.js](../test/test_pkjs.js) runs the phone script on the messages test_sync.c packs.
- [test_decode.py](../test/test_decode.py) runs the export decoder ([tools/decode_export.py](../tools/decode_export.py)) on the archive that test writes.

`make -C test ubsan` runs the C tests again with the undefined-behaviour checker. "Undefined behaviour" is a C mistake, such as an integer overflow, that the compiler does not report but that can give wrong results.

On the emulator:

1. `pebble build` and `pebble install --emulator emery` install the app.
2. `pebble logs --emulator emery` shows the app log.
3. Before the "built N days" line, the log shows how long each part of the build took ("prof" lines, from [prof.c](../src/c/prof.c)).
4. Set `JDV_LOG_HEALTH` to 1 in [model.h](../src/c/model.h), in your own build only, to also see each day's values.
