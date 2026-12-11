# DESIGN.md — Joie de vivre (Pebble health app, v1)

| | |
|---|---|
| **Status** | Design v1.18: prototype with the watch UI (M2), store and ingest (M1), sync to the phone (M3), the phone settings page (M4), the export (M5) and the daily wakeup (M6) running on the emulator; store, ingest, sync, the settings page, the Health permission, the export (through a phone plugin, D-86) and a test wakeup also on the Time 2 with the iPhone (§10.1). Next steps: §13.1 |
| **Date** | 11 December 2026 |
| **Evidence base** | `pebble-health-evidence-brief.md` v1.1 (Pebble project). Section references like "brief §3.10" point there |
| **SDK checked** | Pebble SDK 4.44 docs (HealthService, Preferences, PebbleKit JS, Storage, Wakeup, Background Worker, AppMessage), 8 December 2026 |
| **Working name** | "Joie de vivre" (D-04). Code identifiers: project `joie-de-vivre`, prefix `jdv` |
| **Mockup** | Canvas (private, claude.ai): https://claude.ai/artifact/VrZ7o2tojYXpWVbnEynYdZ. **Exports for this repo: `design/mockups/`** (one PNG per screen, whole boards, static HTML; index and scale notes in `design/mockups/README.md`). §7 is the spec; the mockups illustrate it |

This document is the design brief for a Claude Code build session. Every design choice is logged in §11 with an ID (D-xx), who made it, why, and when to revisit it. Spikes that must run before building are in §10.

### Revisions

| Version | Date | Change |
|---|---|---|
| 1.0 | 2026-12-08 | First design and mockup |
| 1.1 | 2026-12-08 | Feedback round 1: name "Joie de vivre"; green accent; "Words only" became "Trends only" with a trend vocabulary (§4.7) applied to home, details and glance; still-time home row shows a trend; "Pause" became "Pause insights"; glance rules; plain-language step-zone explanation; no dark mode until PebbleOS supports it (D-04, D-13, D-26, D-27, D-31, D-34, D-48 to D-50) |
| 1.2 | 2026-12-08 | Trends only sleep detail headline reads "Usual duration" (home row keeps "Usual · consistent", which is all that fits); mockup exports added in `design/mockups/` (D-49) |
| 1.3 | 2026-12-08 | First probe run on the Time 2 (§10.1) and the facts it established (§2); first-run check uses steps and sleep only (§7.9); decisions made while building the prototype logged as D-51 to D-64; probe v3 results (§10.1); store layout as built (§5); milestone status (§13) |
| 1.4 | 2026-12-08 | Sync protocol 1 as built (§6): the watch starts after its build, the phone keeps one day cursor, record layouts; phone keys as built (§9.1); state 32 bytes with the sync cursor (§5); daily wakeup and its screen (§7.11); decisions D-65 to D-72 |
| 1.5 | 2026-12-09 | Health permission and the settings gear declared (§2); app icon; sync protocol 2: `META` carries the settings and `SETTINGS` brings the page's back (§6, §8); settings page as built (§9.2); decisions D-73 to D-78 |
| 1.6 | 2026-12-09 | iPhone results: the Health permission is listed, the settings page round-trips both ways (§10.1, M4 done); where the phone app's icon comes from (§2, D-79); open items regrouped and a plan for the next steps (§12, §13.1) |
| 1.7 | 2026-12-09 | Plan steps 2 and 3 built: the S1 and S2 tests as a temporary section of the settings page (§10); the export as built, with summary CSV, archive parts, export cursor, `tools/decode_export.py` and "About these metrics" (§9.1 to §9.3, M5); decisions D-80 to D-85; the growth of the summaries in every part (§12) |
| 1.8 | 2026-12-10 | S1 and S2 on the iPhone (§10.1): the page is not a secure context, so no Web Share and no async clipboard; a download shows the file with no way to save it; the old copy command reports success; pages up to 10 MB open; no storage limit up to 50 M characters. The Pebble app's page API and phone plugins (§2): the export saves both files in a folder through a plugin (D-86), copy is the fallback, download is gone (§9.3); the storage warning has no capacity to work from (D-87) |
| 1.9 | 2026-12-10 | The export on the iPhone: the plugin saves both files in a picked folder; Copy pastes (§10.1, M5 done) |
| 1.10 | 2026-12-10 | The page and the export start at the first day with data, not at the empty days the first launch read back (D-88); on the watch, a test wakeup ran and the Sync row updates (§10.1, §13.1) |
| 1.11 | 2026-12-10 | The Tests section is gone from the settings page (D-80): the page limit is 9.5 MB (D-81), and the phone deletes the `tests` key and any S2 keys once (§9.1). S7 on the iPhone: the test wakeup ran with the Pebble app closed and the phone locked, with no backlight and no vibration (§10.1, D-36) |
| 1.12 | 2026-12-10 | The wakeup run keeps how it ended, and the prototype menu shows it as "Last wakeup" (§5, §7.11, D-89): the Sync row cannot tell, because opening the app syncs too. S7: with the Pebble app closed, a sync still reached the phone (§10.1) |
| 1.13 | 2026-12-10 | UI review (`design/UI-REVIEW.md`): a type scale that follows the Text Size, every layout from measured text (§7.13, D-90, D-91); home is a list with an "Options" row that opens the menu (§7.1, §7.2, D-92, D-93); detail pages move one screen at a time with an arrow while a page follows, and split when a chart or a paragraph does not fit (§7.1, D-94, D-95); motion is the system's only (§7.12, D-96); no action button (D-97); touch on (D-98); the glance at ExtraLarge (§7.10, D-99); dark mode follows the system once the SDK has it (D-48); spikes S10–S12 (§10). The build has no warnings: `wscript` silences the SDK's RWX-segment linker warning |
| 1.14 | 2026-12-10 | Wording review (D-101): "baseline" replaces "usual" as a noun ("learning your baseline", "around your baseline", "compared with your personal baseline", "Higher than your baseline for 3 nights"); comparisons such as "fewer than usual", "usual range" and the one-word trend "usual" stay. Trends only home shows "Range in N nights" for resting HR, as its detail does (§7.8); the Last wakeup outcome "sync broke off" is now "sync interrupted" (§7.11); smaller grammar fixes in the accuracy and About texts and on the settings page |
| 1.15 | 2026-12-10 | All watch text is black: labels, qualifiers, periods, menu subtitles, chart axes, day letters, footers and hints were dark grey, which reads light on the Time 2 in small regular type. Dark grey stays for the "asleep" marks and the pause icon (§7, D-102) |
| 1.16 | 2026-12-10 | Code review (`docs/CODE-REVIEW.md`, F-numbers): algorithm version 2, in which still time, the valid day and the still-time timeline leave out whole sleep periods (§4, §4.6, F-05), and each exported day carries its own `algo_version` (§9.3, D-104); bands and trend words apply to the values as stored and shown (§4.4, §4.7, D-17, D-49, F-03); the first-run check tests steps only (§7.9, D-57, F-06); the glance keeps its last line when the app closes before its build has finished (§7.10, F-07); `META` has 27 bytes, with the app's version from `package.json` and the storage limit from `persist_get_max_size()` (§6, D-105, F-23); a day whose store writes failed is read again and holds the sync cursor (§5, §6, F-01); what the phone answers `ERROR` to, and the checks of its stored keys (§6, §9.1); health values in the app log only in a build with `JDV_LOG_HEALTH` (§12, D-103, F-02); the project layout, the store state and the status lines as built (§3, §5, §9.1, §12, §13, F-37); spikes S13–S17 (§10) |
| 1.17 | 2026-12-11 | Sleep and resting HR kept only the newest night: PebbleOS keeps only today's activity sessions, and each launch re-derived yesterday from what HealthService still returned (S18). A source day before today now merges in the stored sessions the OS has deleted (§3, §4.2, §5, D-106). The daily wakeup moves to 23:55 and retries earlier minutes, so it runs before the OS drops the day's sessions at midnight (§7.11, §8, D-107). The 8 Dec probe's nights without sleep sessions were the OS's deletions (§10.1) |
| 1.18 | 2026-12-11 | The settings page has Restore defaults: it sets every setting on the page to its default, and Save settings sends them (§8, §9.2, D-108) |

---

## 1. Goal and scope

Build a Pebble Time 2 watch app that shows **only the four core metrics** from the evidence brief, in a way that does not undermine mental health:

1. **Daily steps** with an adaptive personal target zone (brief §3.1, §6.1)
2. **Sleep duration** and **sleep regularity** (brief §3.9, §3.10)
3. **Resting heart rate** as a personal trend (brief §3.5)
4. **Sedentary time**: long uninterrupted still spells (brief §3.4)

The watch captures atomic data (per-minute records and activity sessions) and derived data (daily summaries, sleep/wake bitmaps), and syncs both to the phone. In v1 the phone side only **hosts settings** and **exports all data to a file**. It shows no charts.

**Out of scope for v1:** calories, sleep stages / "restful sleep" display, readiness scores, HR zones, cadence and MVPA views, light exposure, HRV, notifications and vibrations (including sedentary nudges), dark mode, any network access, phone-side charts or computation. See D-21, D-22, D-29, D-48.

## 2. Platform constraints (verified against SDK 4.44 docs, 8 Dec 2026)

| Constraint | Consequence for the design |
|---|---|
| Target is `emery` (Pebble Time 2): 200×228 px, 64 colours, HR sensor | One layout. The SDK docs name only the Time 2 as having an HR monitor |
| HealthService metrics: steps, active seconds, distance, sleep, restful sleep, resting/active kcal, HR (filtered and raw). Activities: sleep, restful sleep, walk, run, open workout | Enough for all four core metrics |
| `health_service_get_minute_history()` returns per-minute `steps`, `orientation`, `vmc`, `is_invalid`, `light`, `heart_rate_bpm`. Max records per call is not fixed; it may return fewer than requested | Ingest in a loop until caught up |
| OS retention of minute history is **not documented** | The app copies minute data into its own storage (D-07) and wakes daily (D-36) |
| Measured on the Time 2 (§10.1): one `health_service_get_minute_history()` call returns a whole day (1,440 records) in ≈ 280 ms; a call for a range without data ≈ 7 ms | Re-reading history on every launch costs ≈ 0.3 s per day (100 days ≈ 30 s), so the store (D-07) is required. The first-run backfill runs in the background with a progress screen |
| Measured on the Time 2 (probe v3): for a range without data the call returns the next stored records after the requested start, up to `max_records`, even past the requested end (asked for 1 Dec 12:00–13:00, got 3 Dec 12:23–13:23, the watch's oldest data). A call for today returned records up to the current minute (no lag; probe v2's empty last 45 minutes did not recur) | Ingest places every record by the `time_start` the call returns, drops records outside the day, and advances its cursor to the returned `time_end`, never to "now" (D-58) |
| Measured on the Time 2: AppMessage inbox and outbox maximum are 8,200 B; watch → phone throughput 6 KB/s with 226-B messages, 13 KB/s with 482 B, 21 KB/s with 994 B, 52 KB/s with 8,170 B, no retries | Sync fills each message up to the outbox maximum (D-64): 45 days of minutes (≈ 400 KB) in ≈ 8 s |
| Measured on the Time 2 and the emulator: for HR, `health_service_metric_accessible()` returns "not supported" (it checks whether a metric can be summed; HR is an instantaneous value); the averaged check (`HealthAggregationAvg`) returns "not supported" over today or last night and "available" only for "now"; `health_service_peek_current_value()` gives the current HR | The first-run check leaves HR out (it tests steps only); HR presence is read from the minute records (§7.9, D-57) |
| New in the API: `health_service_peek_hrv_ppi_ms()`, `health_service_set_hrv_sample_period()` | Out of scope for v1 (D-22). The evidence brief §0.1 says HRV is unavailable and needs an update |
| Persistent storage on Pebble 2 Duo / Time 2 / Round 2: 1 MB per app, 256 bytes per value. Call `persist_get_max_size()` at runtime | Room for ~45 days of minute data plus long derived history (§5) |
| Preferences API offers `preferred_result_display_duration()`, `preferred_content_size()` and `quiet_time_is_active()`; there is **no app-facing dark mode or theme setting**: SDK 4.44 has no `dark_mode_service` (a system dark mode is only a PebbleOS pull request) | No dark mode in v1 (D-48). Colours are theme tokens so it can be added later |
| `preferred_content_size()` returns the user's Text Size; emery offers Medium, Large (the default) and ExtraLarge. Apps cannot read the system's own font scale, and the largest app font is Gothic 28 (no 36) | A type scale per size, read once at launch; every layout from measured text (§7.13, D-90, D-91) |
| Measured on the emulator (v1.13): a Gothic line is as tall as the font size; capitals start 5, 7, 10 and 10 px below the top of the line at 14, 18, 24 and 28, and descenders reach 2, 3, 4 and 4 px below it | Text that ends at a clipping edge (a list cell, a layer) keeps room for its descenders (§7.13) |
| SDK 4.44 (app API 5.110) has touch: `app_touch_navigation_enable()`, and tap and swipe recognizers attached to a window. MenuLayer and ScrollLayer take touch through the system's touch bridge; a window's own recognizers get touches only with `window_set_touch_bridge_disabled(window, true)`. The emulator has no touch input (`emu-tap` is the accelerometer) | Touch on, with a tap recognizer on the paused and health-off screens (D-98); checked on the watch (S10) |
| SDK 4.44 has ScrollLayer paging (`scroll_layer_set_paging`) with a ContentIndicator, and system motion for window push and pop and for MenuLayer. It has no custom interpolation (`animation_set_custom_interpolation`) and no action-bar orientation API (`action_bar_layer_set_follows_orientation`) | Motion is the system's only (§7.12, D-94, D-96); no action bar, so Left-Handed Mode does not apply (D-97) |
| Datalogging cannot be received by PebbleKit JS | Sync uses AppMessage (D-35) |
| PebbleKit JS runs only while the watch app runs, one app at a time; a fresh context on each launch | Sync only happens while the app is open (user or wakeup launch) |
| On iOS, PebbleKit JS runs in JavaScriptCore: `XMLHttpRequest`, `localStorage`, `atob`/`btoa`, timers; no `fetch`, `Blob` or DOM. On Android it runs in a hidden WebView | Phone code must stick to that subset (D-42) |
| `localStorage` size limit is not documented | Storage warning needs a measured capacity (S2, D-41) |
| `Pebble.openURL()` is honoured only in response to `showConfiguration`, within 10 s. The page opens in a WebView inside the Pebble app; `data:` URLs are accepted. It returns data via `pebblejs://close#…` | Settings page is a generated `data:` URL; the export payload must be embedded in it (D-43, D-45) |
| `Pebble.appGlanceReload()` (JS) is not supported in the mobile app | App Glance is set from C (D-34) |
| Wakeups: max 8 per app; not within 30 s of now; not within 1 min of another app's wakeup. Launch detected via `launch_reason() == APP_LAUNCH_WAKEUP` | One daily wakeup, rescheduled each run (D-37) |
| Health data is only available while Pebble Health is enabled in the mobile app | First-run check and message (§7.9) |
| SDK 4.44 builds `manifestVersion` 2. The Pebble app gives a version-2 app only what `usesPermissions` declares and lists it before install ("uses no permissions" when empty). The health guide asks for the `health` capability; newer SDKs (that stamp SDK 5.113) refuse to build a health app without `Health` in `usesPermissions`, and the watch can then refuse health data to an app the user has not allowed | `package.json` declares `capabilities: ["health", "configurable"]` and `usesPermissions: ["Health"]` (D-73) |
| The Pebble app (2.0; 1.16–1.18 as a preview) gives settings pages a `Pebble` object: `sendMessage('pkjs' or 'plugin', …)` answered by the phone script's `configmessage` event or the plugin's `registerConfigHandler`; `showDirectoryPicker` / `showOpenFilePicker` for the app's **plugin**; `openUrl` for a link in the browser, after asking. A plugin is a second phone script in the pbw (`pebble.plugin.script`); it shares `localStorage` with the phone script (same uuid), runs while the settings page is open (config requests time out after 5 min), and can write files in a folder the user picked, with the `WriteFiles` permission (checked in the app's source, coredevices/mobileapp, and developer.repebble.com/guides/plugins/preview, 10 Dec 2026). SDK 4.44 bundles the script into the pbw as it is | The export saves through a plugin (D-86); the page falls back to copying where there is none |
| The launcher icon is a PNG resource of at most 25×25 with `menuIcon: true`; the App Glance uses it. The Pebble phone app does not show it: for a store app it shows the listing's icon (80×80 and 144×144 uploaded with the submission); for a sideloaded pbw it shows the image at the http(s) URL in appinfo `images.list` (`images.listTintable` for a single-colour image), which the SDK copies from `package.json` (checked in a build); without one, a placeholder. Source: `coredevices/mobileapp`, `libpebble3/.../appinfo/Images.kt` | One drawing at both sizes (D-77); the phone icon needs a public URL or a store listing (D-79) |

## 3. Architecture

```
┌──────────────────────────── Watch (C, emery) ────────────────────────────┐
│ HealthService ──► ingest ──► store (persist, 1 MB) ──► derive ──► UI     │
│                     ▲             │                      │      Glance  │
│        launch / wakeup            └──── sync (AppMessage) ◄┘              │
└───────────────────────────────────────┬──────────────────────────────────┘
                                        │ atomic + derived records, settings
┌──────────────────── Phone (PebbleKit JS in Pebble app) ──────────────────┐
│ index.js: sync receiver ──► localStorage (forever)                       │
│ showConfiguration ──► settings_page.js builds data: URL page             │
│                         (settings + storage status + export payload)     │
└──────────────────────────────────────────────────────────────────────────┘
```

**Run sequence on every launch** (user launch or wakeup):

0. Schedule the next daily wakeup, before anything else, so a run cut short still leaves one (D-70).
1. `ingest`: read minute history and activity sessions since the stored cursor; append to the watch store. HealthService has only today's sessions (§10.1 S18): for a day before today, the stored sessions the OS has deleted are kept and merged with what it still returns (D-106).
2. `derive`: recompute the derived records for every day touched by new data, plus always the last 2 days (late sleep sessions, partial today) (D-10).
3. `sync`: once the build has finished and the phone's JS has sent `HELLO`, stream everything from the phone's cursor on (§6, D-66).
4. User launch: show UI. Wakeup launch: show the "Saving data" screen, exit when done or after 60 s (D-37).
5. As the app closes: update the App Glance, once the build has finished; before that the last line stays (§7.10).

### Project layout (as built)

```
joie-de-vivre/
  package.json            # targetPlatforms ["emery"], capabilities ["health", "configurable"], usesPermissions ["Health"]; version → META (§6)
  wscript                 # builds the watch app and the plugin script; passes the version to the C build
  resources/images/menu_icon.png  # 25×25 launcher icon (D-77)
  src/c/
    main.c                # launch handling, run sequence, App Glance (§7.10)
    model.{c,h}           # settings (§8) and the build: ingest → store → derive, the summary the UI reads
    source_watch.c        # ingest: one local day from HealthService
    source_demo.c         # ingest: generated demo days (prototype, D-56)
    store.{c,h}           # persist key layout, records, pruning, the build plan (§5); pure, host-tested
    store_pebble.c        # the store's persist calls on the watch
    derive.{c,h}          # pure functions: steps, target zone, sleep periods, SRI, RHR, still spells, trends (§4.7)
    text.{c,h}            # display wording and number formatting (§4.7, §7); pure
    sync.{c,h}            # AppMessage, acks, retries (§6)
    sync_pack.{c,h}       # the sync messages' contents (§6); pure, host-tested
    wake.{c,h}            # wakeup scheduling and the last run (§7.11)
    prof.{c,h}            # launch timing for the app log (prototype)
    theme.h               # colour tokens (D-31, D-48)
    ui/ home.c, detail.c (pager), pages.c (page layout, charts), menu.c, about.c, saving.c, draw.c (type scale, §7.13)
  src/pkjs/
    index.js              # ready/appmessage/showConfiguration/webviewclosed; sync receiver and localStorage (§6, §9.1)
    settings_page.js      # builds the data: URL HTML (settings + export)
    export.js             # CSV + JSON builders, part splitting
  src/plugin/             # the phone plugin that saves the export in a folder (D-86): main.js, joined with export.js into plugin.js
  test/                   # host tests: derive and text, store, sync packer, phone script, decoder, settings page
  tools/decode_export.py  # reference decoder for the export file
  tools/make_icons.py     # draws the icons (D-77)
  tools/make_plugin.py    # joins export.js and the plugin into src/plugin/plugin.js
```

`derive.c` must be **pure** (no Pebble API calls) so it compiles and runs under host `gcc` with fixtures.

## 4. Metric definitions (watch-side, algorithm version 2)

Version 2 (v1.16, F-05): still time, the valid day and the still-time timeline leave out every minute of a sleep period (§4.2). Version 1 left out sleep-session minutes only, so an awake gap of up to 60 minutes inside a period counted as still time and toward the valid day. Every DAY record keeps the version it was derived with (D-11): a launch re-derives the last 8 days, so older records stay version 1, on the watch and on the phone.

General rules:
- **Local day** = local midnight to midnight. Day index = days since 2020-01-01 (local). The UTC offset is stored per day (D-09).
- **Worn minute** = record present, `is_invalid == false`.
- **Valid day** (for step averages, the target zone and still time) = ≥ 600 worn minutes outside sleep periods (§4.2) (≥ 10 h), the usual accelerometry wear rule.
- **Last 7 days** = the 7 most recent complete local days (today excluded). Today appears only as a partial value inside detail screens (D-12).
- **Your baseline** (for trends, §4.7) = the 28 days before the last 7 days. Needs ≥ 14 valid days (or nights) in that window, else the trend shows "learning your baseline".
- **12-week trends** use ISO weeks (Mon–Sun).

### 4.1 Steps
- Daily total = `health_service_sum(HealthMetricStepCount, day_start, day_end)`. Store the exact value; round only for display.
- **Weekly value** = mean steps over valid days in the last 7 days. Needs ≥ 4 valid days, else "learning your baseline".
- **Adaptive target zone** (D-13), recomputed daily:
  - `goal = P60(steps of the last 10 valid days)` (nearest-rank). Adams et al. 2017 used the 60th percentile of the previous ~9–10 days.
  - Cap: `goal = min(goal, band_top)` where `band_top = 10,000` (or 8,000 if age group "60+" is set).
  - `zone = [goal − 500, goal + 500]`, rounded to 100.
  - Fewer than 3 valid days → no zone; show "learning your baseline".
  - User override in settings: fixed zone (low, high).
  - **In plain words** (used on the phone settings page): the zone sits just above a typical day from your last 10 days, so it stays within reach and rises as you move more; it never goes above 10,000. Someone whose days hover around 5,600 steps gets a zone of about 5,500–6,500, not 10,000. If nothing changes, the goal is met on about 4 of 10 days.
- **Consistency** = number of the last 7 days with `steps ≥ zone.low` → "5 of 7 days in your zone" (D-14). No streaks.

### 4.2 Sleep periods
- Source: `HealthActivitySleep` sessions from `health_service_activities_iterate()`, which returns only the sessions PebbleOS still keeps: last night's and today's (§10.1 S18). A night is read on the day it ends and kept in the store; deriving that day again later takes it from there (D-106).
- **Merge** sessions whose gap is ≤ 60 min into one sleep period (D-15).
- A period belongs to the **local date on which it ends** (wake date).
- **Main sleep** for a date = the longest period ending on that date. Other periods are **naps**.
- `time_in_bed` = main period end − start. `estimated_sleep` = sum of sleep-session minutes inside it.
- **Sleep/wake bitmap** per local day: 1440 bits (180 bytes); bit *i* = minute *i* lies inside any sleep session (main or nap). Sessions, not periods: SRI (§4.4) uses this bitmap, so it did not change with algorithm version 2.

### 4.3 Sleep duration
- **Weekly value** = mean `estimated_sleep` of main sleep over the last 7 nights that have one. Needs ≥ 4 nights.
- Displayed rounded to 15 min ("≈7 h 15 m"), with `time_in_bed` beside it so the overestimation bias is visible (brief §3.9). Reference band 7–9 h.

### 4.4 Sleep regularity (SRI)
- Window = last 8 local days → 7 day-pairs. For each minute *i* and pair (*d*, *d+1*), the pair is valid if both minutes are worn and neither falls in a DST-skipped or duplicated hour.
- `SRI = −100 + 200 × agreements / valid_pairs`.
- Valid only if `valid_pairs ≥ 7,200` (120 h, the Windred et al. 2024 minimum).
- **Bands** (D-17, provisional), from the Windred 2024 UK Biobank quintiles (Q1 < 71.6; Q2 71.6–78.6; Q3 78.6–83.2; Q4 83.2–87.3; Q5 ≥ 87.3; median 81.0):
  - `SRI < 71.6` → "variable"
  - `71.6 ≤ SRI < 83.2` → "fairly consistent"
  - `SRI ≥ 83.2` → "very consistent"
  - The bands apply to the SRI as stored, rounded to a whole number (D-17, F-03): `< 72` variable, `72–83` fairly consistent, `≥ 84` very consistent.
- Pebble's sleep detection is not GGIR (the method Windred used), so absolute SRI values are not directly comparable. The bands are a starting point to recalibrate after S9.
- The SRI number is **not shown on the watch**; it is stored and exported.
- **Wake-time spread** = standard deviation of main-sleep end times over the last 7 nights, rounded to 5 min from the exact value (halves up, F-04) → "Wake time varied ±40 min". Trends only, on the rounded value: ≤ 30 min "a little", 35–60 min "somewhat", > 60 min "a lot" (§4.7).

### 4.5 Resting heart rate
- **Nightly RHR** = 10th percentile (nearest-rank) of `heart_rate_bpm > 0` samples from worn minutes inside the main sleep period. Needs ≥ 12 samples, else no value for that night (D-18).
- **Displayed value** = median of the valid nightly values among the last 7 nights, rounded to 1 bpm. Needs ≥ 3 valid nights; before that, "learning your baseline".
- **Usual range** = P10–P90 of the 28 valid nights before the last 7. Needs ≥ 14 such nights, else "range in N nights".
- Trend word: "usual" if the displayed value is inside the usual range; otherwise "lower than usual" or "higher than usual" (§4.7).
- **Elevation note** (opt-in, off by default, D-19): if each of the last 3 consecutive nights is ≥ baseline median + 5 bpm, the RHR screen shows: "Higher than your baseline for 3 nights. This often happens with illness, alcohol, short sleep or stress." Text only: no vibration, no colour change. In Trends only the wording is the same (it contains no measurement).
- Wearable nightly RHR is lower than clinic RHR, so no population thresholds are shown (brief §3.5).

### 4.6 Still time (sedentary)
- **Still minute** = awake (outside all sleep periods), worn, `steps == 0` and `vmc ≤ VMC_STILL`. `VMC_STILL` comes from calibration (S6). Until it is calibrated, use `steps == 0` alone.
- **Long still spell** = ≥ 60 consecutive still minutes. A single non-still minute with < 10 steps does not end a spell; two consecutive non-still minutes, any minute with ≥ 10 steps, sleep, or a non-worn minute does (D-20).
- Daily values: `still_minutes`, `long_still_spells`, `longest_spell_min`.
- **Weekly value** = mean long spells per day over the last 7 days with ≥ 10 h worn. Needs ≥ 4 such days. Shown as "1.4 spells a day" (D-50).
- No goal and no judgement: it is shown as context.

### 4.7 Trends and their wording (D-49)

Every metric has a **trend** that compares the last 7 days with your baseline (§4 general rules). The standard home shows it as the qualifier beside the label; **Trends only** (D-26) shows it instead of the measurement, on home, detail screens and the glance.

| Metric | Rule | Standard home qualifier | Trends only: home value | Trends only: detail headline / sub |
|---|---|---|---|---|
| Steps | Days in zone (D-14); weekly mean vs baseline: within ±10% → "around your baseline", else "more than usual" / "less than usual" | "5 of 7 in zone" | "5 of 7 days in zone" | "5 of 7 days" / "in zone · around your baseline" |
| Sleep | Length: 7-night mean vs baseline, within ±20 min → usual, else shorter / longer. Timing: SRI band (§4.4); "consistent" = fairly or very consistent | Timing band: "fairly consistent" | "Usual · consistent" (e.g. "Shorter · variable", "Longer · consistent") | "Usual duration" (or "Shorter than usual", "Longer than usual") / "Fairly consistent timing" |
| Resting HR | 7-night median vs usual range (§4.5) | "usual" / "lower than usual" / "higher than usual" | "Usual range" / "Lower than usual" / "Higher than usual" | same as home value / "vs the 4 weeks before" |
| Still time | Weekly mean spells/day vs baseline: within ±20% or ±0.3 spells/day (whichever is larger) → usual, else fewer / more | "usual" / "fewer than usual" / "more than usual" | "Usual" / "Fewer than usual" / "More than usual" | same as home value / "long still spells (60+ min)" |

Thresholds are provisional (Claude) and live in one table in `derive.c` (`jdv_t`) so they can be tuned. Before the baseline exists, every trend shows "learning your baseline".

Words are decided on the values as stored and shown, so a word never contradicts the number beside it (D-49, F-03): the SRI band on the whole-number SRI (§4.4), the wake-time words on the spread rounded to 5 min, and still time on the weekly mean and the baseline mean, each rounded to 0.1 spells a day. The still-time tolerance is 20 % of the rounded baseline, rounded down to 0.1, or 0.3, whichever is larger; a difference equal to the tolerance is "usual".

## 5. Watch storage layout (persist, algorithm v2, store schema v1)

Key = `uint32 (kind << 24) | (day_index << 8) | block`, where `day_index` is days since 2020-01-01.

| Kind | Content | Record | Per 256-B value | Retention on watch |
|---|---|---|---|---|
| `0x01` MIN | Minute records | 6 B | 42 minutes (252 B) → 35 values/day; a block whose minutes are all missing is not stored | Unsynced: up to 45 days. Synced (days before `synced_day`): 14 days (D-69) |
| `0x02` SES | Activity sessions (all types), keyed by the local day they start on (D-60) | 10 B | 25 sessions; block 1 only while block 0 is full | Synced and > 90 days: pruned |
| `0x03` DAY | Daily summary | 32 B | 8 days; the key's day is the group's first day (day_index rounded down to a multiple of 8) | 400 days |
| `0x04` BMP | Sleep bitmap (block 0) and worn bitmap (block 1) (D-59) | 180 B | 1 bitmap | 30 days |
| `0x10` | Settings (§8) | 18 B | 1 value | — |
| `0x11` | State: ingest cursor (`min_end`, D-58), oldest and newest stored day per kind, sync cursor and last sync, hashes of the newest source day (D-100); later the gap log | 46 B | 1 value | — |
| `0x12` | The last wakeup run (D-89): start time (u32), seconds it ran (u16), outcome (u8), test or daily (u8) | 8 B | 1 value | Replaced by the next run; kept when the data source changes |

Worst case ≈ 45 × 8.6 KB + 18 KB + 13 KB + 10.8 KB ≈ 435 KB, below the 1 MB limit. Confirm the limit with `persist_get_max_size()` (S8).

**Persist cost grows with the store** (§10.1 S8b): on the watch a write takes ≈ 1 ms in an empty store and ≈ 8 ms with 805 values stored (the emulator is ≈ 4× faster); a lookup of a key that does not exist is slow; reads of existing keys stay fast. So the store never looks up a key it can rule out (D-61): the state records the oldest and newest stored day per kind and the ingest cursor; minute blocks after the cursor are not looked up; a write first compares with the stored value only when that value can exist, and skips the write if nothing changed. Ingest merges: a minute the source did not return keeps its stored record (D-62), and so does a session the OS has deleted (D-106).

**Failed writes** (F-01): every store write is checked. If a write of a day's minutes, sessions or bitmaps fails, the ingest cursor moves back to that day's start (for a failed DAY group, to the first re-derived day's start) and the state's hashes are dropped, so the next launch reads from there again and writes it all; sync holds the phone's cursor at that day (§6). An ingest cursor more than a minute in the future (the clock was ahead and has been corrected) moves back to yesterday's start (F-09).

**Build on launch** (`store.c`, `model.c`): days before the cursor's day are already ingested; the cursor's day, yesterday and today are read again from HealthService and merged into the store. Sessions of a day before today merge too (D-106): HealthService no longer returns the ones PebbleOS deleted at midnight (§10.1 S18), so the stored sessions of that day and the day before that the OS has deleted are added to what it returns, unless a returned session of the same type overlaps them, and the day is derived and stored from that list; for the sessions the OS still keeps, its copy replaces the stored one. The last 8 days are re-derived (the still-time timelines need their minutes) and older days load from their DAY records. An empty store reads up to 100 days back: DAY records for all of them, minutes for the last 45 (D-63).

**Minute record (6 bytes, little-endian):**

| Byte | Field |
|---|---|
| 0 | `steps` (u8) |
| 1–2 | `vmc` (u16) |
| 3 | `heart_rate_bpm` (u8, 0 = no sample) |
| 4 | `orientation` (u8, raw) |
| 5 | flags: bit0 `is_invalid`, bits1–3 `light` (AmbientLightLevel), bit4 `missing` (the OS returned no record for this minute), bits5–7 reserved |

**Session record (10 bytes):** u8 `type` (HealthActivity), u8 reserved, u32 `start` (UTC epoch), u32 `end`.

**State (46 bytes, schema version 1):** u8 version, u8 source (prototype: demo or watch data), u16 `synced_day` (the phone has every day before it; 0 = never synced), u32 `min_end` (UTC end of the newest minute ingested; 0 = none), u16 oldest[5] and u16 newest[5] (stored days per kind, index = kind; 0xFFFF = none), u32 `last_sync` (UTC; 0 = never), then u16 `hash_day` and u32 hashes of that day's stored sessions, sleep bitmap and worn bitmap (D-100; 0xFFFF = none). The first 28 bytes are the layout before sync and the first 32 the layout before the hashes; a shorter state still reads, with the new fields 0 and no hashes.

**Daily summary (32 bytes):**

| Offset | Type | Field |
|---|---|---|
| 0 | u16 | day_index |
| 2 | u8 | algo_version (= 2; 1 for days derived before v1.16, §4) |
| 3 | u8 | flags: bit0 valid_day, bit1 has_main_sleep, bit2 rhr_valid, bit3 sri_valid, bit4 insights_paused, bit5 partial (today), bit6 zone_overridden |
| 4 | u32 | steps |
| 8 | u16 | worn_minutes |
| 10 | u16 | zone_low (0 = none) |
| 12 | u16 | zone_high |
| 14 | u16 | still_minutes |
| 16 | u8 | long_still_spells |
| 17 | i8 | utc_offset (quarter-hours) |
| 18 | u16 | longest_spell_min |
| 20 | i16 | sleep_start (min relative to local midnight of the wake date; negative = previous evening) |
| 22 | i16 | sleep_end |
| 24 | u16 | time_in_bed_min |
| 26 | u16 | est_sleep_min |
| 28 | u8 | rhr_bpm (0 = none) |
| 29 | u8 | rhr_samples |
| 30 | i8 | sri_7d (rounded, 127 = n/a) |
| 31 | u8 | nap_min (capped at 255) |

Trends (§4.7) are computed when displayed, from these records; they are not stored.

## 6. Sync protocol (watch ⇄ PebbleKit JS)

Protocol 2, as built (`sync.c`, `sync_pack.c`, `src/pkjs/index.js`). Protocol 1 had an 18-byte `META` and no settings. Before app 0.2.0 `META` had 25 bytes, without the app's patch number; the phone still accepts that (F-23).

- Transport: AppMessage. Message keys: `Cmd`, `Seq`, `Data` (byte array), `Cursor`, `Status`. All integers in `Data` are little-endian.
- **Start:** on `ready`, JS sends `HELLO` (retried every second, 5 times). The watch starts once it has `HELLO` **and** its build has finished (D-66): it sends `META`; the phone's `ACK` carries its `Cursor`, the day index from which it wants everything again (0 = everything). A build that starts during a sync stops it (D-66).
- **Settings (D-74 to D-76):** `META` ends with the watch's settings (the 7 bytes of §8), so the settings page shows what the watch uses. With demo data or an empty store the watch sends `META` alone: the phone stores the settings and acknowledges without a cursor, and nothing else follows (D-67, D-75). A setting changed in the watch menu sends `META` alone right away when the phone is connected and no sync is running (after the running one otherwise). The page's settings go to the watch as `SETTINGS`; the watch applies and saves them, reschedules the wakeup if its time changed, and redraws. If the watch cannot be reached (3 tries), the phone keeps them as pending and sends them before `HELLO` on the next start; while they are pending, `META` does not replace them on the phone, and they are sent again after its ack.
- **One message in flight:** the watch packs the next message only after the phone has acknowledged the previous one. The phone replies `ACK` with `Seq` and `Status` only after `localStorage.setItem()` has succeeded. All phone writes are upserts keyed by date (and block), so resends are harmless.
- **Order:** `META` → `DAY` → `BMP` → `SES` → `MIN` → `DONE`, each over the days from the cursor to today that the store holds. `DONE` carries the new cursor: yesterday (D-65), so yesterday and today are always sent again (D-10); unchanged if the phone ran out of space. If a store write failed (§5, F-01), the cursor is held at the first day with a failed write, and no minute block from that day on is sent until a later build has written it.
- **Watch cursor:** on the `DONE` ack the watch saves `synced_day` = that cursor and `last_sync` (§5); minutes before `synced_day` are pruned after 14 days instead of 45 (D-69). A phone whose cursor is lower than `synced_day` (a new phone, or cleared storage) lowers it. A phone cursor after today (a clock fixed by more than a day, or damaged phone storage) is treated as 0: everything is sent again (F-15).
- **Message size:** filled up to `app_message_outbox_size_maximum()` minus 48 B for the dictionary (8,200 B on the Time 2; S3: 52 KB/s, against 21 KB/s with 1-KB messages) (D-64). Packing a message does at most 50 store lookups (D-68); if they run out before anything is packed, the watch yields to the UI and continues.
- **Failure:** a message not delivered, not acknowledged within 10 s, or acknowledged with `ERROR` is resent after 0.5, 1 and 2 s; then the session stops and the menu says "Phone did not answer". The next launch starts again from the phone's cursor. A `HELLO` during a session (the phone's JS restarted) starts a new session. The phone answers `ERROR`, and stores nothing of the message, when its records do not fit its length (a minute block must hold exactly its minutes, a session record at most 50 sessions, F-11), when records come without a session, for a `DONE` without a valid cursor, and for an unknown command (F-34).
- **Phone storage full:** a failed `setItem` sets `storage_full` on the phone; minute blocks are then answered `FULL` (summaries still `ERROR` if they fail). On `FULL` the watch sends no more `MIN` in this session and the cursor does not advance, so minutes stay on the watch for up to 45 days. Dropping older ones into a gap log (D-39) is not built yet.

| Cmd | Direction | Payload |
|---|---|---|
| 1 `HELLO` | phone → watch | `Seq` = protocol version (2) |
| 2 `ACK` | phone → watch | `Seq` of the message, `Status` (0 ok, 1 full, 2 error); the `META` ack also carries `Cursor` when records follow |
| 3 `SETTINGS` | phone → watch | `Data` = the 7 settings bytes (§8); delivery is confirmed by AppMessage itself, no `ACK` |
| 10 `META` | watch → phone | 27 B: u8 protocol, u8 algo version, u8 store schema, u8 source, u16 today, i16 UTC offset (minutes), u32 `min_end`, u32 persist max size (`persist_get_max_size()`), u16 app version (major × 256 + minor), the 7 settings bytes, then u16 app patch. The version comes from `package.json` (the wscript passes it to the build) |
| 11 `DAY` | watch → phone | n × 32-B daily summaries (§5) |
| 12 `BMP` | watch → phone | n × (u16 day, 180-B sleep bitmap, 180-B worn bitmap); days without any worn minute are not sent (D-72) |
| 13 `SES` | watch → phone | n × (u16 day, u8 count, count × 10-B sessions starting on that day) |
| 14 `MIN` | watch → phone | n × (u16 day, u8 block, u8 minutes, minutes × 6 B); 42 minutes per block, 12 in block 34 |
| 15 `DONE` | watch → phone | 4 × u16: day records, bitmaps, session days and minute blocks sent; `Cursor` = the phone's new cursor |

## 7. Watch UI

Display 200×228, light theme only (D-48), system Gothic fonts in a type scale that follows the Text Size (§7.13). Colour tokens (D-31, D-102): background white, all text black (size and weight carry the hierarchy), `GColorDarkGray` only for marks that are not text (the "asleep" stretches of the still-time timeline, the pause icon), bands and separators `GColorLightGray`, accent **`GColorJaegerGreen` (#00AA55)** for data marks and the selected row, with **black text on the accent**. The accent is used the same way for every value; no colour signals good or bad. The design principles behind every screen: weekly first, daily on request; no scores; rounded values with "≈"; neutral words (brief §6).

### 7.1 Navigation
- **Home**: Up/Down move the selection through the four metric rows and "Options" below them (the list scrolls when the rows do not fit); Select opens a metric's detail, or the menu from Options; a long press on Select opens the menu from any row (D-93); Back exits. On the paused and health-off screens, Select, a long press or a tap opens the menu ("Select: options").
- **Detail**: the pages (week → longer trend → "How accurate is this?") are one screen each. Up/Down move one page with the system's motion, and a held button repeats (D-94). Nothing happens past the first or the last page. While a page follows, an arrow shows at the bottom right. Back returns home.
- **Menu and About**: Up/Down move or scroll; Back returns. With touch on, lists and pages also follow swipes and taps (D-98, S10).

**Detail page layout** (D-95): every page is one screen. A page has the header (the metric, and the period on its right or on a line below), the text (headline and sub), the chart, and at the bottom the chart's axis and the footer. The pages in §7.3 to §7.6 are numbered as designed. When a chart would be lower than its minimum (steps 70 px, sleep 84 or 60 with Hide nights, resting HR 60, today's still time its whole block, the still-time week 98, the 12-week charts 60), its page becomes a text page and a chart page under the same header. "How accurate is this?" is laid out by paragraph: the title is on its first page only, and a paragraph longer than a page breaks at a space with at least two lines carried over. Footers stay clear of the arrow and wrap into even lines. Screens per detail at Medium / Large / ExtraLarge with the demo data: steps 3 / 4 / 4, sleep 3 / 4 / 6, resting HR 2 / 2 / 4, still time 3 / 3 / 6.

### 7.2 Home ("Last 7 days")
Header: "Last 7 days" and the date range ("1–7 Dec"), in both modes; the range takes a line of its own when the two do not fit on one. Below it a list (D-92): the four metric rows, then "Options" (D-93). Each row is as tall as its text (§7.13): at Medium and Large the header and the four metric rows fill the screen and Options is one press below; at ExtraLarge the list scrolls. A light-grey rule separates the rows, and the header from the list, except next to the selected row. The selected row is the accent colour with black text, as in Pebble menus. When the rows return after loading, a pause or Pebble Health being off, the first row is selected.

- **Standard**: line 1 = label (left) and the trend qualifier (right; under the value when the two do not fit side by side); line 2 = the rounded weekly value in bold.
- **Trends only** (D-26): line 1 = label only, no qualifier; line 2 = the trend in bold, wrapping when long.

| Row | Standard: qualifier / value | Trends only: value |
|---|---|---|
| Steps | 5 of 7 in zone / ≈7.4k a day | 5 of 7 days in zone |
| Sleep | fairly consistent / ≈7 h 15 m | Usual · consistent |
| Resting HR | usual / 54 bpm | Usual range |
| Still time | fewer than usual / 1.4 spells a day | Fewer than usual |

### 7.3 Steps detail
- Page 1: 7 vertical bars (last 7 days, single-letter day labels) with the target zone as a grey band; today shown as an outlined partial bar. Header "≈7.4k a day", sub "5 of 7 days in your zone", footer "Your zone: 7.0–8.0k".
- Page 2: 12-week line of weekly averages with the 7–10k reference band (6–8k with age group 60+).
- Page 3: "How accurate is this?": wrist step counts can be about 10% off; most benefit comes from moving out of the very low range, not from chasing 12k+.
- Trends only: headline "5 of 7 days", sub "in zone · around your baseline", footer "Grey band: your zone"; page 2 keeps the line and band without number labels.

### 7.4 Sleep detail
- Page 1: sleep timing chart: 7 horizontal bars (main sleep per night, labelled by wake day) on a 22:00–10:00 axis, so consistent timing looks aligned. Nights that fall outside the axis are clipped at its edges. Header "≈7 h 15 m a night", sub "Fairly consistent timing", footer "Wake time varied ±40 min". With "Hide individual nights" on (D-28), only the weekly average window and the spread are drawn.
- Page 2: "Time in bed ≈7 h 30 m · estimated sleep ≈7 h 15 m" and a 12-week trend of weekly average sleep with the 7–9 h band.
- Page 3: accuracy: wrist trackers overestimate sleep and miss time awake; this shows timing and trends, not sleep quality; deep sleep is not shown because the wrist cannot measure it reliably.
- Trends only: headline "Usual duration", sub "Fairly consistent timing", footer "Wake time varied somewhat". Clock times stay on the axis (they place the nights; they are not measurements). Page 2 shows "Time in bed is longer than estimated sleep, as is usual for wrist trackers" and the trend bars without hour labels.

### 7.5 Resting HR detail
- Page 1: header "54 bpm", sub "In your usual range · 51–57"; 90 nightly dots with the usual range as a grey band; the last 7 nights drawn larger in the accent colour. The opt-in elevation note appears here as text.
- Page 2: accuracy: measured from the lowest heart rates during sleep, so it is lower than a clinic resting HR; compare with your own trend, not with charts online.
- Trends only: headline "Usual range", sub "vs the 4 weeks before", footer "Grey band: your usual range"; no bpm values.

### 7.6 Still time detail
- Page 1: today's timeline (06:00–24:00): moving, still, long spells (accent), sleep and no-data segments; black line = now. Header "2 long spells", sub "60+ min · longest 1 h 40 m", footer "This week: 1.4 spells a day".
- Page 2: the last 7 days as small timelines, with the average spells per day.
- Page 3: accuracy: estimated from wrist movement; typing can look active and pushing a trolley can look still.
- Trends only: header right "Last 7 days", headline "Fewer than usual", sub "long still spells (60+ min)"; today's timeline stays as a picture labelled "Today so far", without counts or durations.

### 7.7 Menu (Options, or long-press Select)
"Trends only" (sub "Show trends, hide numbers"), "Pause insights" (sub "Data is still saved"), "Sync" (status only: "Last synced 2 h ago", "Sending to phone… 40%", "Phone did not answer", "Not synced yet", or "Demo data is not sent" in the prototype; syncing happens automatically), "About" (these metrics and their limits). Each row is as tall as its title and subtitle (at most two lines, §7.13); a toggle's checkbox is centred on the title's capitals.

### 7.8 States
- **Learning** (D-33): the qualifier says "learning your baseline" and the value line says "N more days" / "N more nights". Resting HR shows its value after 3 valid nights, with the qualifier "range in N nights" until the usual range exists (Trends only: the value "Range in N nights", as on its detail screen). The header's right side says "N days so far".
- **Insights paused** (D-27): home shows "Insights paused. Your data is still being saved." and the hint "Select: options" (D-93). No reminder to resume.
- **Not synced for > 14 days**: a single quiet line in the menu ("Last synced 16 days ago"). No home-screen warning.
- **Saving (wakeup launch)**: "Saving today's data…", then exit.

### 7.9 First run
Check `health_service_metric_accessible()` for steps only (D-57). Not sleep: on a new watch sleep may not be available before the first night (S17). Not HR: the accessibility calls do not report HR history as available even when minute records carry HR samples. If health is unavailable: "Turn on Pebble Health in the Pebble app to use Joie de vivre.", with the hint "Select: options" (D-93). Then show the Learning state.

### 7.10 App Glance (D-34)
- **Steps and sleep are shown only when** learning is done, Trends only is off and insights are not paused: "≈7.4k steps · ≈7 h 15 m" (last 7 days; "sleep" is dropped so the line fits the 200 px launcher row).
- Learning: "Learning your baseline".
- Insights paused: "Insights paused".
- Trends only: no second line (app name only).
- These hold in this order, also with Pebble Health off, which reads as "Learning your baseline" (F-07). The glance is set as the app closes, once its build has finished; an app closed earlier (a long first read, a wakeup run that ran out of time) leaves the last line as it was.
- **At ExtraLarge** (D-99) the launcher's larger font cut the line to "≈7.4k steps · ≈7 h …"; there sleep is rounded to half hours, "≈7.4k steps · ≈7.5 h", which fits (checked in the emulator's launcher, selected and not). The app reads the Text Size when it starts, so after a size change the glance follows at the next launch.

### 7.11 Daily wakeup (D-36, D-37, D-70, D-107)
Every launch cancels the app's wakeups and schedules the next one at the set time (default 23:55; retried a minute earlier up to 10 times if another app's wakeup is within a minute, never less than a minute from now). 23:55 because PebbleOS deletes the day's walks and the night before's sleep sessions at midnight (§10.1 S18): the run saves them on days the app was not opened after waking, so the day keeps its night (D-107). A wakeup launch shows "Saving today's data…" with a progress bar (build to 60 %, then the sync) and "Back to your watch face in a moment." (mockup 5), builds (which copies the day's minutes and sessions into the store), syncs if the phone's JS said `HELLO` within 15 s, and exits as soon as the sync is done or failed, without a phone after 15 s, or after 60 s. A wakeup while the app is open only schedules the next one. Each run keeps how it ended (D-89): sent to phone (the sync finished), phone not reached (no `HELLO` in 15 s), sync interrupted (the phone stopped answering), out of time (60 s), demo, not sent, or closed early (Back); the log says the same with the seconds it ran. The prototype menu has "Daily save" (on/off), "Test wakeup" (in 90 s) and "Last wakeup" ("Today 23:55 · sent to phone", "Yesterday 23:55 · phone not reached", or "8 Dec 23:55 · …"; "None yet"). A watch keeps the time it has saved: one set up before v1.17 stays at 04:00 until the time is changed on the settings page.

### 7.12 Motion and transitions (D-96)
The app sets no durations or curves: every motion is a system component's. Nothing moves on data, and nothing animates while idle. There is no slow-motion debug flag, because there is no app animation to slow.

| Interaction | Mechanism | Motion | A press during the motion |
|---|---|---|---|
| Home: Up/Down | MenuLayer | the system's: the highlight moves, the list scrolls when needed; a held button repeats | redirects it; presses do not queue (checked with presses 50 ms apart) |
| Home → detail, Options → menu, menu → About | `window_stack_push(w, true)` | the system's slide | — |
| Back | the system's pop | the system's slide | — |
| Detail: Up/Down | ScrollLayer with paging; one 228-px layer per page | one page per press | redirects it: 8 Downs 50 ms apart went from page 1 to page 6 of 6 without stopping between, 3 Ups back to page 3; every settled screen is a whole page |
| Detail: Up on the first page, Down on the last | the ScrollLayer stops | none | — |
| "More below" arrow | the ScrollLayer's ContentIndicator, no time-out | shows and hides with the page | — |
| About: Up/Down | ScrollLayer without paging | the system's scroll | — |
| Menu toggle | the checkbox redraws | none | — |
| Values and charts | drawn from data computed once when the detail opens (or the data or settings change) | none | — |
| Loading and saving | the progress bar redraws on progress | none | — |
| Wakeup launch | the Saving window is pushed without animation | none | — |

### 7.13 Type scale and Text Size (D-90, D-91)
The app reads `preferred_content_size()` once when it starts (the setting does not change while an app runs); Small, which emery does not offer, counts as Medium. Each text role has a Gothic font per size (B = bold):

| Role | Where | Medium | Large | ExtraLarge |
|---|---|---|---|---|
| Title | "Last 7 days", detail titles, menu headers, "How accurate is this?", About | 18B | 24B | 28B |
| Meta | the period beside a title | 18 | 18 | 24 |
| Label | home row label and qualifier | 18 | 18 | 24 |
| Value | home row value, numbers | 24B | 28B | 28B |
| Words | home row value in words (Trends only, learning) | 24B | 24B | 28B |
| Headline | detail headline, numbers | 28B | 28B | 28B |
| Headline, words | detail headline in words; Saving, Paused and health-off titles | 24B | 28B | 28B |
| Sub | under the headline, its suffix ("a night"); Saving and Paused body | 18 | 18 | 24 |
| Footer | page footers | 18 | 18 | 24 |
| Chart | axis ticks, day letters (today's bold), legends | 14 | 18 | 18 |
| Body | accuracy pages, About | 18 | 24 | 28 |
| Menu title | menu rows, "Options" | 24B | 24B | 28B |
| Menu subtitle | menu rows, at most two lines | 18 | 24 | 28 |
| Hint | "Select: options" | 18 | 18 | 24 |

Labels at Large stay at 18 so home fits at the default size; chart labels at ExtraLarge stay at 18 for chart room; body text at Medium is 18 so every accuracy page fits one screen.

Layout rules:
- Positions come from the window's bounds and measured text (`graphics_text_layout_get_content_size`), never from fixed rows. A line is as tall as its font size.
- Text that ends at a clipping edge keeps room for its descenders (2–4 px, §2): the home and menu rows put their bottom padding below the descenders, and the home header layer includes them. A text block above a chart ends with its descenders plus 3 px (4 px under the sleep values, which have none). Chart-only pages leave 3 px under the header.
- Where two pieces share a line (title and period, label and qualifier, headline and suffix), the second moves to its own line when they do not fit.
- Wrapped footers, the accuracy title and centred messages take the narrowest width that keeps their number of lines, so the lines come out even ("Wake time / varied ±35 min"); widths are measured once per layout. On the Saving screen "watch face" stays on the first line.
- Day letters and checkboxes are centred on the capitals, not on the line box.

Measured with the demo data (the `text size` and `page` lines of the app log):

| | Medium | Large | ExtraLarge |
|---|---|---|---|
| Home: header + four metric rows | 21 + 4 × 50 = 221 px: fits, Options below | 28 + 4 × 50 = 228: fits exactly | 32 + 4 × 57 = 260: scrolls |
| Steps page 1 chart (min 70) | 115 | 104 | 87 |
| Sleep page 1 chart (min 84) | 115 | 104 | split |
| Resting HR page 1 chart (min 60) | 115 | 104 | split (title and period on two lines) |
| Still time today (min: its block) | 131 (107) | 124 (123) | split |
| Sleep 12 weeks (min 60) | 79 | 60 | split |
| "How accurate is this?", sleep | 1 screen | 2 | 2 |

## 8. Settings (phone page ⇄ watch)

| Setting | Default | In the settings bytes | Notes |
|---|---|---|---|
| Trends only | Off | flag bit 0 | Trends instead of measurements on every watch screen and the glance; exports unaffected |
| Pause insights | Off | flag bit 1 | Hides metrics and the glance line; capture and sync continue |
| Steps target | Adaptive | flag bit 2 (fixed) | Adaptive or fixed. Help text explains adaptive with the 5,600-step example (§4.1); its cap follows the age group |
| Fixed zone low/high | 7,000 / 8,000 | u16, u16 | Only when fixed; 1,000 ≤ low < high ≤ 30,000 (page and watch both check) |
| Age group | Under 60 | flag bit 3 (60+) | Sets the reference band and the target cap |
| Hide individual nights | Off | flag bit 4 | Sleep "morning lock" |
| Resting HR note | Off | flag bit 5 | Elevation note opt-in |
| Daily save & sync | On, 23:55 (D-107) | flag bit 6, u16 | Minutes after midnight |

The 7 bytes are: u8 flags, u16 zone low, u16 zone high, u16 wakeup minute (D-74). Trends only and Pause insights can also be toggled in the watch menu (and, in the prototype, the other settings too); the watch sends the change to the phone right away when it is connected, otherwise with the next sync (§6).

**Restore defaults** (phone page only, D-108): sets every setting above to its default on the page; Save settings sends them, like any other change.

Phone-only items: storage status, last sync, last export, export buttons, "About these metrics".

**Phone page colours:** iOS-style grouped list; accent dark green `#0A7A3E` for buttons and switches (white text on it passes 4.5:1, which the watch's `#00AA55` would not).

## 9. Phone side (PebbleKit JS)

### 9.1 Storage (D-41, D-42)
As built (protocol 2); dates are the watch's local dates (day index 0 = 2020-01-01). When the phone script starts it checks every key it reads: a value of the wrong shape takes its default, with a log line, and a damaged `idx` also sets the cursor to 0, so the next sync brings back every day the watch still has (F-10).
- `meta`: JSON: `schema`, `sync_day` (the cursor, §6), `last_sync` (ms), `chars_stored`, `storage_full`, `watch` (the last `META`: protocol, algo, schema, source, today, UTC offset, persist max, app version, app patch; the patch is `null` from a 25-byte `META`). Later: the gap log.
- `settings`: JSON `{ values, pending }`: the settings the page shows (from the last `META`, or as saved on the page) and whether the page's are still to be delivered (§6).
- `d:YYYY-MM-DD`: daily summary as JSON (decoded fields; `utc_offset_min` in minutes, `sri_7d` null when n/a).
- `b:YYYY-MM-DD`: base64 of 360 bytes: sleep bitmap, then worn bitmap.
- `s:YYYY-MM-DD`: JSON array of `[type, start, end]` (UTC seconds) for the sessions starting that day (D-71).
- `m:YYYY-MM-DD:BB`: base64 of a minute block (BB = 00–34; 252 bytes, 72 in block 34).
- `idx`: sorted list of dates that have a daily summary.
- `midx`: sorted list of dates that have minute blocks (the archive's parts are planned from it). Storage from before `midx` existed gets it once, by looking for the blocks of every date in `idx`.
- `export`: JSON `{ next, done, last_full, last_csv, months }`: the export cursor (the first day of minutes of the next part, null for a new archive), the parts of the archive in progress already saved, when the last complete archive and the last summary were saved, and per month (`YYYY-MM`) when its minutes were last saved in an archive part (for "Clear minute data for months already saved", D-41).
- `export_folder` (written by the plugin, D-86): JSON `{ id, name }` of the folder the user picked; the id is the Pebble app's grant for it.
- `meta.watch_info`: the watch's platform, model and firmware as the phone script last saw them, for the plugin's archive header.
- Gone since v1.11: `tests` (the S1 and S2 results, D-80), the S2 test keys `s2:N` and `meta.capacity_chars`. The phone script deletes them once, on its first start without the tests, and lowers `chars_stored` by the size of `tests`.
- Base64 is encoded in the script (`btoa` is not available in every JS runtime of the Pebble app).
- Always write with `setItem()` (Android persists property assignments only when JS stops).
- **Retention: forever** (user decision). `chars_stored` is tracked on every write. S2 found no limit up to 50 M characters on the iPhone, so there is no capacity for the 80 % warning (D-87); the page shows the space used. On a `setItem` exception: set `storage_full`, reply `ACK FULL` to minute blocks, show a banner. The only deletion is a manual "Clear minute data for months already exported", behind a confirmation.
- Estimated growth: ≈ 12 K characters per day of minute data plus ~0.6 K of derived data, so ≈ 4.6 M characters per year. S2 found no limit up to 50 M characters on the iPhone: 10 years or more.

### 9.2 Settings page (D-43, D-78)
As built (`src/pkjs/settings_page.js`). On `showConfiguration`, `index.js` builds a self-contained HTML page (inline CSS and script, system font, no network) with the current settings and the phone's data status, and calls `Pebble.openURL('data:text/html;charset=utf-8,' + encodeURIComponent(html))` (as Clay does; no base64 needed for UTF-8 text). Every button that closes the page goes to `pebblejs://close#<URI-encoded JSON>`, or to the `return_to` address the emulator passes in the query string. The answer is `{ "v": 2, "settings": {…} }` plus `saved` when something was exported on the page (the summary, the archive part, or `full` for a complete archive saved in a folder, §9.3). `webviewclosed` checks the settings (anything missing or out of range keeps its old value), stores them and sends `SETTINGS` (§6) only when they changed or are still pending; the flat answer of the first page (the settings alone) is still read. Closing the page without a button changes nothing, except a save in a folder: the page reports that to the phone script at once with `Pebble.sendMessage('pkjs', { type: 'saved', … })` where the app offers it.

The page follows the mockup: Display, Steps target (with the fixed zone's two fields and a message when they are invalid), Sleep, Resting heart rate, Daily save and sync, Restore defaults (sets the controls to the defaults of §8; Save settings sends them, D-108), Data on this phone, Export (§9.3), "About these metrics" (a closed `<details>` with the watch's About texts), and Save settings (the Tests section of v1.7 to v1.10 is gone, D-80). Data on this phone shows the days stored and their dates (from the first day with data, D-88), the space used in characters (no percentage or warning: D-87), the last sync, and the last full archive ("Not yet", its date, or "1 of 3 parts saved"). Notes appear when the page's settings are still pending, when the watch shows demo data, when the watch has never connected, and when the phone's storage is full. Tested in headless Chrome (`make -C test page`) and through `pebble emu-app-config`.

### 9.3 Export (D-44, D-45, D-46, D-81 to D-86)
As built (`src/pkjs/export.js`, pure; the plugin writes the files into a folder, and `index.js` also puts them into the page for the fallback).
- **Summary CSV** (`joie-de-vivre-summary-YYYYMMDD.csv`): one row per day with a summary, from the first day with data (D-88); CRLF line breaks; empty cells for values that do not apply. Columns: `date, steps, worn_hours, zone_low, zone_high, in_zone, long_still_spells, longest_still_min, still_min, sleep_start, sleep_end, time_in_bed_min, estimated_sleep_min, nap_min, resting_hr_bpm, rhr_samples, sri_7d, utc_offset_min, flags, algo_version`. `algo_version` is the algorithm version the day was derived with (D-11): when the algorithm changes, older days keep their own, so one file can hold days of both versions. `sleep_start`/`sleep_end` are local times (`2026-12-07T22:41`) and only filled with a main sleep; `resting_hr_bpm` only when valid; `flags` are the day flags of §5 (1 valid, 2 main sleep, 4 RHR valid, 8 SRI valid, 16 paused, 32 partial, 64 zone override).
- **Full archive JSON** (`joie-de-vivre-export-YYYYMMDD[-partN].json`):

```json
{
  "format": "joie-de-vivre-export", "schema_version": 1,
  "exported_at": "2026-12-09T06:49:21+01:00",
  "app_version": "0.2.0", "algo_version": 2,
  "watch": { "platform": "emery", "model": "…", "firmware": "4.9.0" },
  "settings": { "trends_only": false, "…": "…" },
  "part": { "index": 1, "count": 3, "from": "2026-09-01", "to": "2026-10-31" },
  "gaps": [],
  "daily": [ { "date": "2026-11-30", "steps": 7412, "…": "the summary CSV's columns" } ],
  "sessions": [ { "type": "sleep", "start": "2026-11-29T21:41:00Z", "end": "2026-11-30T05:12:00Z" } ],
  "sleep_bitmaps": { "2026-11-30": "<base64, 180 bytes>" },
  "worn_bitmaps": { "2026-11-30": "<base64, 180 bytes>" },
  "bitmap_encoding": "bit i = minute i after local midnight, least significant bit first",
  "minutes": {
    "encoding": "jdv-minute-v1", "record_bytes": 6,
    "layout": ["steps:u8", "vmc:u16le", "hr_bpm:u8", "orientation:u8", "flags:u8"],
    "flags": { "invalid": 1, "light_mask": 14, "missing": 16 },
    "days": { "2026-11-30": "<base64, 8640 bytes, minute 0 = local midnight>" }
  }
}
```

  The header's `app_version` (`major.minor.patch`; `major.minor` from a watch before 0.2.0) and `algo_version` are the watch's when it last connected; each day in `daily` has its own `algo_version`. Session types: `sleep`, `restful_sleep`, `walk`, `run`, `workout`; times in UTC. A day of minutes has all 1,440 records; minutes the phone never received carry only the `missing` flag. `gaps` stays empty until the gap log exists (D-39).
- **Parts (D-83):** the summary CSV, `daily`, `sessions` and the bitmaps are in every part (small); minute days are split over parts, whole months while they fit, a month that alone is too big by days. The page's `data:` URL may be at most 9,500,000 characters (D-81); `index.js` builds the page, measures its real length and replans with the measured size of a day (at most 4 times). In the page, a day of summaries (daily row, CSV row, bitmaps, ≈ 4 sessions) takes ≈ 1,640 characters, ≈ 0.6 M a year, and a day of minutes ≈ 11,550. If the summaries alone no longer fit, the page leaves the archive out and says so, and if even the summary CSV does not fit, that too: the settings page itself must always open (D-85). If building the files fails, the page opens without them and says "The export could not be prepared. Your data is still on this phone." (F-12).
- **Cursor (D-82):** the page offers one part at a time ("Save full archive (JSON) · part 1 of 3", with "tap the settings gear again for part 2"). When the page closes with a button and reports the part saved, the phone moves `export.next` to the first day of the next part; after the last part it notes `last_full` and the next archive starts again at part 1, with all data. `months` records when each month's minutes were saved.
- **Saving in a folder (D-86)**, where the Pebble app has the page API and the plugin is running (the page waits for its `ready`): the Export section shows the folder and **Save summary and archive**. The first save asks for a folder (`Pebble.showDirectoryPicker({ mode: 'readwrite' })`); the page hands the grant's id to the plugin, which keeps it in `export_folder`. On Save the plugin (`src/plugin/main.js`, joined with `export.js` into `src/plugin/plugin.js` by `tools/make_plugin.py`) reads the phone's keys itself and writes `joie-de-vivre-summary-YYYYMMDD.csv` and `joie-de-vivre-export-YYYYMMDD.json` (the **complete** archive, one part, every day of minutes) into the folder, replacing files of the same name, in writes of 1 M characters. The page shows the names and sizes, notes the archive as complete (`saved.full`, at once through the phone script's `configmessage`), and "Last full archive" becomes today. A refused or cancelled pick, a missing `WriteFiles` grant and a withdrawn folder each get their own message. No server is involved (user decision).
- **Without the plugin** (an older Pebble app, or the emulator): `navigator.share({ files })` where the web view can share files, else the clipboard (`navigator.clipboard.writeText`, else `execCommand('copy')`); when the web view cannot share files the buttons read "Copy summary (CSV)" and "Copy full archive (JSON)" and a line says so. "Show summary as text" puts the CSV in a text box. No download: in the Pebble app on the iPhone it shows the file in the page with no way to save it (S1). The parts, the cursor and the size limit above apply to this way only.
- The CSV is embedded in the page as a JSON string and the archive as JSON (`<` escaped as `\u003c`), in `<script>` elements that the page reads; raw text would lose the CSV's CRLF line breaks to HTML parsing.
- Exports contain **exact values** regardless of Trends only; rounding and trend wording are display-only.
- **`tools/decode_export.py`** is the format reference: `python3 tools/decode_export.py EXPORT.json [PART2.json …] --minutes minutes.csv --daily daily.csv` checks the format, prints what the file holds, merges the parts of one archive, and writes one row per minute (`date, minute, time, steps, vmc, hr_bpm, orientation, invalid, light, missing, asleep, worn`) and the daily rows. Its `--daily` output equals the summary CSV byte for byte (tested in `test/test_decode.py` and on an archive saved from the emulator's page).

## 10. Spikes (run before building)

| ID | Question | Method | Blocks |
|---|---|---|---|
| **S1** | Can the settings page in the Core Pebble app save a file? On iPhone and Android: max `data:` URL size for `openURL`; `navigator.share({files})`; `<a download>` + Blob; `navigator.share({text})`; clipboard | The settings page's Tests section (D-80, v1.7 to v1.10): each method with a file of 0.1/1/2/5 MB; test pages of 1/2/5/10 MB; the web view's features, and from v1.8 the Pebble app's page API and whether the plugin answered | Export (D-44, D-45, D-86) |
| **S2** | `localStorage` capacity in PebbleKit JS (iOS JavaScriptCore, Android WebView) | From the Tests section: the phone script wrote 100,000-character test keys (then 10,000 and 1,000) until a write failed or was silently dropped, at most 50 M characters or 90 s, then deleted them | Storage warning (D-41) |
| **S3** | AppMessage max sizes and throughput on emery with the Core app | Log `app_message_*_size_maximum()`; time 200 KB of `MIN` blocks | Chunk size, wakeup time budget |
| **S4** | How far back does `health_service_get_minute_history()` return data on Time 2? | Request 30 days ago, 14, 7 … | Buffer sizes (D-07) |
| **S5** | HR samples per night on Time 2 (default sampling) | Count `heart_rate_bpm > 0` minutes in main sleep over 5 nights | RHR minimum-sample rule (D-18) |
| **S6** | `VMC_STILL` threshold | Log VMC while sitting, typing, standing, walking for 10 min each | Still minute definition (D-20) |
| **S7** | Wakeup launch behaviour: screen, backlight, vibration? Does JS start when the iOS app is backgrounded? Time to `ready` | Wakeup at night with logging | Default wakeup time (D-36) |
| **S8** | Persist limit and write speed on emery | `persist_get_max_size()`; time 35 × 256-B writes | Storage plan (§5) |
| **S9** | SRI band calibration | After ≥ 4 weeks of data, compare Pebble SRI with the expected population spread | SRI bands (D-17) |
| **S10** | Touch on the Time 2: swipes on home, the pages and the menu; a tap on rows; is any gesture Back; accidental input | Use each screen for a day with touch on | Touch (D-98) |
| **S11** | Text Size on the Time 2: readability at Medium, Large and ExtraLarge; the ExtraLarge glance in the real launcher | Each size for a day; photos of the screens | Type scale (D-90, D-91, D-99) |
| **S12** | Paging on the Time 2: smoothness with the charts, and presses during a page change | Flip through every detail quickly with the app log | Paging (D-94, D-96) |
| **S13** | Do `APP_LOG` lines leave the watch without a developer connection (PebbleOS logs, a support bundle sent from the phone app)? | Log a marker line with the developer connection off, then look for it in what the phone app can send | Whether health values may be logged outside a developer build (D-103) |
| **S14** | Does the paused screen's tap recognizer still free its memory on the watch (heap "Still allocated" 0 B at exit), and do taps still work on the paused and health-off screens? | Open and close the paused screen with the log connected; tap it | Touch on the message screens (D-98, F-19) |
| **S15** | What does `persist_write_data` return when the app's storage is full? (`persist_get_max_size()` is 1 MiB on the Time 2, S8) | A probe that fills its own storage | The test of failed store writes (§5, F-01) |
| **S16** | What exception (name, code) does `localStorage.setItem` throw on the iPhone when it fails? | Hard to provoke: S2 found no limit up to 50 M characters | Whether only a failed `setItem` should set `storage_full` (§9.1, F-10) |
| **S17** | On a freshly reset watch, is sleep "available" to `health_service_metric_accessible` before the first night? | Launch the app on a reset watch before its first night | Whether the first-run check may test sleep too (§7.9, D-57) |
| **S18** | Which activity sessions does `health_service_activities_iterate()` return, and for how long? | The PebbleOS source (`coredevices/PebbleOS`: `services/activity/activity_sessions.c`, `activity.c`, `applib/health_service.c`), 11 Dec 2026; then 7 nights on the watch | Deriving past days from HealthService's sessions (D-10, D-60, D-106); the wakeup time (D-107) |

S3–S8 run from one throwaway watchapp, `spikes/probe/` (see its README). S1 and S2 ran from a **Tests (prototype)** section at the bottom of the settings page (D-80), removed in v1.11 once both had run on the iPhone:
- *Saving a file:* a size, then Share as file, Download, Share as text and Copy in turn; each result was listed on the page and went to the phone with the next button that closed the page, with what the web view supports.
- *Page size:* "Open 2 MB" closed the page, and the next tap on the gear opened a test page padded to 2 MB; Save settings on it recorded the size as working, and a page that did not answer recorded it as failed.
- *Phone storage:* Measure closed the page and started S2 in the phone script (with the watch app open: PebbleKit JS runs only while it is); the next page showed the result.

### 10.1 Results

Pebble Time 2, 8 Dec 2026: probe v2, then probe v3 (which prints the time range each call returned). This watch is new: its health data starts on 3 Dec 12:23, with a gap from early 5 Dec, when the watch crashed and stayed off, to 6 Dec 22:01 (the data recorded before the crash was still there afterwards); sleep sessions exist only for the night of 7–8 Dec, because PebbleOS keeps only last night's (S18); how far back minutes go is still open. Test phone: iPhone (matters for S1, S2 and S7).

| ID | Result | Consequence | Still to do |
|---|---|---|---|
| S3 | Inbox and outbox maximum 8,200 B. Watch → phone, 64 KB per size: 226 B/message 6 KB/s, 482 B 13 KB/s, 994 B 21 KB/s, 8,170 B 52 KB/s (phone side 55 KB/s), no retries | Per-message overhead dominates (≈ 37 ms a message): sync uses the largest message (D-64) | Phone → watch direction is small (settings), no need to test |
| S4 | One call returns a whole day, 1,440 records, in ≈ 280 ms; today up to now (1,238 records) in ≈ 310 ms; a call for a range without data ≈ 7 ms | The store is required (§2, D-07); a normal launch re-reads 2 days ≈ 0.6 s | — |
| S4 | For a range without data the call returns the next stored records after the asked start, up to the asked count, past the asked end: 2 and 3 days ago (6 and 5 Dec 12:00) both returned 6 Dec 22:01–22:16 (15 records, stopping early); 7 to 90 days ago all returned 3 Dec 12:23–13:23, the oldest data | Explains v2's identical "60 records, 470 steps": records must be placed by the returned times (D-58) | — |
| S4 | Today's call returned records up to the current minute (v2's empty last 45 minutes did not recur) | No lag to design for; the cursor rule (D-58) stays, it costs nothing | — |
| S4 | Retention: data from 3 Dec (5 days back) is still returned | Retention ≥ 5 days | Rerun after mid-January 2027 |
| S5 | One night (7–8 Dec, 22:41–06:05, 444 min): 40 HR samples, all minutes valid, P10 = 60 bpm. Awake at rest (19:53–20:37) HR also came every 11 minutes | Default sampling ≈ 1 per 11 min, so a 5-h night gives ≈ 27 samples, above the 12-sample minimum (D-18) | 4 more nights |
| S5 | HR accessibility (raw masks): sum check 4 (not supported); averaged check over today 4, over last night 4, "now" 1 (available); peek 69 bpm | The first-run check leaves HR out (§7.9, D-57) | — |
| S6 | Not run as a protocol. A 45-minute sample (19:53–20:37, activity not recorded; probably at the computer running the probe): steps 0 in 44 minutes; VMC median 610, quartiles 308–1,308, 0 in 4 minutes, max 2,716 (4,559 in the one minute with 13 steps) | A VMC threshold low enough to call this "still" must sit above ≈ 1,300–2,700; until S6, still = 0 steps (D-20) | Run the protocol |
| S7 | Wakeup scheduled (id 1262304005). JS `ready` arrived 61 and 138 ms after launch (iPhone, app state unknown). Emulator, the app's own wakeup (§7.11): launch, build, `HELLO`, sync of 2 days and exit within ≈ 1 s; with the phone simulator paused it exits after 15 s. Time 2, 10 Dec: "Test wakeup" ran the saving run successfully (user). Again with the Pebble app closed (swiped away in the iOS app switcher) and the iPhone locked, started from the watch: the run completed, **no backlight, no vibration** (user: as wanted at night). A further test run at 07:07, again with the Pebble app closed: afterwards the menu's Sync row said "Last synced just now" (within 2 minutes) | The wakeup does not disturb at night: 04:00 stays the default (D-36; 23:55 from v1.17, D-107). A closed Pebble app still answers the watch: a sync reached the phone, for the wakeup run or for the launch that read the row (opening the app syncs too, so the row cannot tell which). The menu's Last wakeup row now tells (D-89); on the emulator it read "sent to phone", and "phone not reached" with the phone simulator paused | The Last wakeup row after a night with the Pebble app closed; 7 nights (M6) |
| S8 | Watch: `persist_get_max_size()` 1 MiB; 35 × 256-B writes 37 ms (≈ 1 ms each), reads 2 ms | §5 plan fits | — |
| S8b | Watch: probe v3 measured 35 writes in 36 ms with 35 values stored and 274 ms with 805 (≈ 8 ms per write); probe v3.1 deleted all 1,610 values in 21.0 s (≈ 13 ms each). The CloudPebble log connection dropped during S8b both times (cause unknown). Emulator: 35 writes 7 ms with 35 values, 70 ms with 805, 137 ms with 1,610; 35 reads of existing keys ≤ 5 ms; 35 reads of absent keys 136 ms (≈ 4 ms each, as slow as a write; avoiding them made a normal launch 8× faster, 1.3 s → 0.16 s); deleting 1,610 values 5.9–10.9 s | The watch is ≈ 2–4× slower than the emulator; with ≈ 13 ms per write in a full store, a normal launch (≤ 40 writes) spends ≤ 0.5 s writing and a 45-day backfill ≈ 20 s. Acceptable with the progress screen: no packing for now. Persist work stays bounded (§5, D-61). If heavy writes disturb Bluetooth, sync must not run while the store is being written (the run sequence already orders ingest → derive → sync, §3) | — |
| App | Time 2, "This watch": a normal launch (2 days re-read, 8 re-derived) 1.1 s; the first read from an empty store (100 days, 6 with data, 132 minute values) ≈ 5 s; clearing a store with 72 days of demo data 4 s; switching sources during a build stops it cleanly. Last night matches S5 (22:41–06:05, 408 min estimated sleep, RHR 60 from 40 samples) | Launch times acceptable | — |
| App | Time 2 with the iPhone, 9 Dec: the Pebble app lists the Health permission (D-73). Settings page: Pause insights switched on the page reached the watch; a change in the watch menu showed on the page. The phone app shows a placeholder icon (D-79) | M4 done | — |
| S1, S2 | Emulator only (tools check; its browser is not the Pebble app's web view): headless Chrome has no Web Share, so the chain downloads; the CSV, the archive and a 0.1 MB test file arrived, and the phone noted them. The emulator's PebbleKit JS storage took 50 M characters without a limit ("stopped", < 1 s), and all test keys were deleted | Tools work | — |
| S1 | iPhone, 10 Dec: the web view reports share no, share files no, download yes, clipboard no, **secure context no** (a `data:` page is not one, and Web Share and the async clipboard need one). Share as file and Share as text: "not available" at every size. Copy: "copied (older method)" at 0.1, 1, 2 and 5 MB (`execCommand('copy')` returned true; a paste into Notes showed the text arrives). Download: the web view shows the file (the CSV as a table, text as text) with no way to save it, and the page is gone. Page size: 1, 2, 5 and **10 MB** opened | No way of the page's own saves a file; the export goes through a plugin (D-86); copy stays as the fallback; download is dropped; parts may be up to 9.5 MB (D-81) | — |
| App | Time 2 with the iPhone, 10 Dec, the plugin export (D-86): the Pebble app asked for Write files at install; the page reported "page API yes, plugin yes"; Save summary and archive asked for a folder once and saved both files there, visible in Files | M5 done | — |
| S2 | iPhone, 10 Dec: **no limit found** up to 50,101,418 characters (2 s); the test keys were deleted | ≈ 4.6 M characters a year fit for 10 years or more; the 80 % warning has no capacity to work from (D-87) | — |
| App | 4 and 7 Dec have 1,440 and 1,434 valid minutes but no sleep session for the nights before them. Either the watch was worn and Pebble did not detect sleep, or it lay off the wrist and Pebble still marks those minutes valid. In the second case worn time, valid days and still spells are overstated. 11 Dec: the missing sessions are explained by S18 (by 8 Dec the OS had deleted them), so they tell nothing about wear either way; whether off-wrist minutes count as valid is still open | If off-wrist minutes count as valid, define "worn" with HR samples nearby (the Time 2 samples HR every ≈ 11 min when worn) | The app log prints per day: minutes with HR, minutes without movement, longest run (in a build with `JDV_LOG_HEALTH` set to 1, D-103) |
| S18 | PebbleOS source, 11 Dec: `health_service_activities_iterate()` copies the OS's in-memory session list (`activity_get_sessions`); there is no session history behind it. At each local midnight `activity_sessions_prv_remove_out_of_range_activity_sessions()` deletes the sleep sessions (sleep, nap, restful sleep and restful nap) that ended before 21:00 the evening before and the other sessions that ended before midnight; at boot it does the same and also deletes the ones still going on. During a day the call therefore returns last night's sleep and today's sessions, and a session still going on with its length so far. On the Time 2, 11 Dec, Pebble Health showed four nights (Tue–Fri) and the app only Friday's; the day before, only Thursday's. Each launch derived yesterday again (D-10) from what the call returned and overwrote its DAY record (no main sleep, so no resting HR either), its sleep bitmap and its stored sessions: the walks of yesterday and a night's sessions that began after midnight were deleted from the store and, through sync, from the phone. Pebble Health keeps its own daily totals, so it still shows them | A day before today merges the stored sessions the OS has deleted (D-106); the daily wakeup runs at 23:55, before the midnight deletion (D-107). A night is kept if the app runs between waking and midnight on the day it ends: the 23:55 wakeup makes sure it does. What was lost before v1.17 stays lost: the DAY records of days before yesterday are not derived again, and the deleted sessions are gone (yesterday's night may come back in part, from the sessions that began before midnight) | 7 nights on the watch: each day keeps its night and resting HR, and the Sleep and Resting HR rows stop counting down |

## 11. Decision log

"User" = decided by Ewout in the design conversations (8 Dec 2026). "Claude" = proposed in this design; change freely. "Provisional" = decided, but expected to change after the named spike.

| ID | Decision | By | Rationale | Revisit when |
|---|---|---|---|---|
| D-01 | v1 shows only the four core metrics: steps, sleep duration + regularity, resting HR, still time | User (scope) / Claude (list from brief §2) | The brief's Core tier: strong outcome evidence and acceptable wrist measurement | Brief tier changes |
| D-02 | Target Pebble Time 2 (`emery`) only | User | Only documented model with an HR sensor; one layout | Round 2 gains HR or user wants round support |
| D-03 | Native C app, not Alloy | Claude | Full HealthService incl. minute history, Wakeup, App Glance and persist APIs in C; matches the user's existing C projects and the agent skill. Alloy now has a Health API (SDK 4.33+), but C gives tighter memory control for minute-data processing | Alloy gains wakeups/glances and memory headroom |
| D-04 | Working name "Joie de vivre"; identifiers `joie-de-vivre` / `jdv` | User (name, v1.1) / Claude (identifiers) | Replaces the placeholder "Baseline" | Final naming |
| D-05 | Watchapp with App Glance, not a watchface | Claude | Detail views need buttons; a glance gives a passive summary without a face | — |
| D-06 | Capture every minute-record field and every activity session, although only core metrics are displayed | Claude | Minute data not captured is lost once the OS discards it; light, orientation and walk/run sessions cost ~2 bytes/min and keep future metrics (light, cadence) possible | Storage pressure (S2, S8) |
| D-07 | The watch copies minute data into its own persist storage (up to 45 days unsynced; synced data kept 14 days) | Claude | OS retention is undocumented; protects completeness when the phone is away | S4, S8 |
| D-08 | Derived metrics are computed on the watch and synced with the atomic data; the phone computes nothing | User (sync both, phone settings+export only) | — | v2 phone views |
| D-09 | Days are local midnight to midnight; sleep belongs to the wake date; UTC offset stored per day | Claude | Matches how people think about "last night"; makes exports unambiguous across travel and DST | — |
| D-10 | Each run recomputes derived data for touched days plus the last 2 days | Claude | Sleep sessions arrive late; today is partial | 11 Dec: by the day after, the OS has deleted yesterday's night (S18): yesterday merges the stored sessions (D-106) |
| D-11 | Derived records carry `algo_version` | Claude | Allows recomputation and honest exports when algorithms change | — |
| D-12 | "Last 7 days" = 7 complete days; today only as a partial value in details; valid day = ≥ 10 h worn | Claude | Weekly framing first (brief §6.2); the 10 h wear rule is standard in accelerometry | — |
| D-13 | Adaptive step zone: P60 of last 10 valid days, ±500, capped at 10k (8k for 60+); none before 3 valid days; fixed override. The settings page explains it in plain words with a worked example (5,600-step days → zone ≈ 5,500–6,500) | Claude (rule) / User (clearer explanation, v1.1) | Adams et al. 2017 RCT (brief §6.1); cap at the plateau of the dose-response (brief §3.1); autonomy via override; the zone nudges gently above your own typical day rather than towards 10k | Field experience |
| D-14 | Consistency shown as "X of 7 days in your zone"; no streaks | Claude | Broken streaks reduce engagement (Silverman & Barasch 2023; brief §6.3) | — |
| D-15 | Sleep sessions merged across gaps ≤ 60 min; main sleep = longest period ending that date; naps excluded from duration but included in SRI | Claude | Pebble splits nights into sessions; SRI is defined over all sleep | S9 |
| D-16 | Sleep duration as 7-night mean, rounded to 15 min, with time in bed beside it; band 7–9 h | Claude | AASM/SRS guideline; wrist overestimates sleep (brief §3.9) | — |
| D-17 | Regularity as SRI over 8 days (≥ 120 h valid pairs), shown as three bands from Windred 2024 quintiles (< 71.6 / 71.6–83.2 / ≥ 83.2) plus wake-time spread; SRI number not shown on watch. The bands apply to the stored whole-number SRI: < 72 / 72–83 / ≥ 84 (v1.16, F-03) | Claude (provisional) | Brief §3.10 recommends regularity as the main sleep-quality signal, in plain bands; Windred's thresholds come from a different sleep-detection method | S9 |
| D-18 | Nightly RHR = P10 of in-sleep HR samples (≥ 12); display = median of last 7 nights (≥ 3 valid); usual range = P10–P90 of previous 28 valid nights (≥ 14) | Claude (provisional) | Brief §3.5: a robust low percentile, not the single minimum; self-referenced range instead of population norms | S5 |
| D-19 | RHR elevation note opt-in, off by default: ≥ +5 bpm for 3 consecutive nights, neutral text only | Claude | Brief §3.5 (opt-in, neutral language); avoids health anxiety (brief §5.5) | — |
| D-20 | Still minute = awake, worn, 0 steps, VMC ≤ threshold; long spell ≥ 60 min with single-minute tolerance; shown as context, no goal | Claude (provisional) | Brief §3.4; tolerance avoids fidgeting breaking spells | S6 |
| D-21 | No calories, sleep stages, restful sleep, readiness, HR zones, cadence, MVPA or light views | Claude | Brief Low-value/Context tiers; v1 is core-only | v2 |
| D-22 | HRV (new in the API) not used in v1 | Claude | Not a core metric; evidence brief §0.1 needs an update first | Brief v1.2 |
| D-23 | Home shows last-7-days summaries; daily values only inside details | Claude | Brief §6.2, design rule 2 | — |
| D-24 | No scores, no pass/fail; no colour encodes good or bad (the single accent is used for every value alike; no red) | Claude | Brief §6 rules 3 and 7; nocebo evidence (Gavriloff 2018) | — |
| D-25 | Display rounding: steps to 100 ("≈7.4k"), sleep to 15 min, RHR to 1 bpm; "≈" on estimates | Claude | Brief §6.6 honest precision | — |
| D-26 | "Trends only" mode (replaces "Words only"): every watch screen shows trends instead of measurements. Home keeps the same header, drops the qualifier and shows the trend as the value; detail headlines become trend phrases; charts keep shapes and bands but lose number labels (clock times stay); the glance has no second line. Exports unaffected | User (name, home layout, sleep showing length + timing, trends on details, v1.1) / Claude (detail and chart rules) | Brief §6.7 qualitative mode; a trend is more useful than words describing a hidden number | — |
| D-27 | "Pause insights" (renamed from "Pause"): hides metrics and the glance line; capture and sync continue; no reminders to resume | User (name, v1.1) / Claude (behaviour) | Brief §6.7; the name says only the display changes | — |
| D-28 | "Hide individual nights" option for sleep, off by default | Claude | Brief §6.7 morning-lock idea; default off because the weekly chart is already the primary view | — |
| D-29 | No notifications or vibrations in v1 (sedentary nudges deferred) | Claude | Brief §6.5: notifications off by default; keeps v1 to metrics. The app also never vibrates during Quiet Time if nudges are added later | v2 |
| D-30 | Each detail ends with a "How accurate is this?" page | Claude | Brief §6.6 | — |
| D-31 | Light theme; system Gothic fonts; fresh green accent `GColorJaegerGreen` #00AA55 for data marks and the selected row, with black text on it (≈ 6.9:1; white would be ≈ 3:1); greys for bands; phone page uses darker #0A7A3E | User (green, v1.1) / Claude (shade, text colour) | Calm and legible on the MIP display; the mockup's Tweaks offer #55AA00 and #00AA00 as alternatives | Visual review on the device |
| D-32 | Up/Down/Select navigation; long-press Select for the menu; detail pages scroll | Claude | Standard Pebble interaction | Superseded in v1.13 by D-93 (the menu) and D-94 (paging) |
| D-33 | Explicit learning states with "N more days" | Claude | Honest about thresholds (D-13, D-17, D-18) instead of showing unstable numbers | — |
| D-34 | App Glance shows steps and sleep only when learning is done, Trends only is off and insights are not paused; otherwise "Learning your baseline", "Insights paused", or nothing (Trends only). Set from C | User (rule, v1.1) / Claude (fallback texts) | Keeps numbers out of the launcher when the user chose not to see them; `appGlanceReload` from JS is unsupported | — |
| D-35 | Sync over AppMessage to PebbleKit JS | Claude | Datalogging cannot reach PebbleKit JS | — |
| D-36 | Sync on every app open plus one daily wakeup at a user-set time; default 04:00 | User (daily wakeup at a set time) / Claude (default time) | 04:00: phone usually nearby, watch not in use. Move to daytime if S7 shows the wakeup lights the screen or vibrates | S7 on the iPhone, 10 Dec: neither, so 04:00 stays. 11 Dec: 23:55 (D-107) |
| D-37 | Wakeup run: save, sync if the phone's JS says `HELLO` within 15 s, exit within 60 s, reschedule the next wakeup | Claude | Keeps the interruption short | S3, S7 |
| D-38 | Phone-driven cursors (now one day cursor, D-65), one message in flight, ACK after `setItem`, idempotent upserts, recent derived days always resent | Claude | Simple and loss-free given JS only runs while the app is open | S3 |
| D-39 | Unsynced minute data is kept up to 45 days on the watch; older is dropped and logged as a gap (synced and exported) | Claude | Bounded watch storage; gaps are recorded, not hidden | S8 |
| D-40 | Phone side = settings + export only; no charts or computation | User | — | v2 |
| D-41 | Phone keeps all data forever; warns at 80% of measured capacity; on quota errors stops minute sync and shows a banner; only manual clearing of already-exported months | User (forever + warn) / Claude (mechanics) | — | S2 |
| D-42 | `localStorage` layout with per-block minute keys, a date index and `setItem()` only | Claude | Idempotent upserts; works on iOS JavaScriptCore (no Blob/DOM) | S2 |
| D-43 | Settings page = generated self-contained HTML opened as a `data:` URL, not Clay | Claude | Works offline with no hosting; Clay cannot do export | S1 |
| D-44 | Export only from the settings page, no server upload; save via share(files) → download → copy, chosen by S1 | User (settings page only) / Claude (method chain) | — | S1 found none that saves a file on the iPhone: D-86 |
| D-45 | Two export formats: summary CSV (all days) and full archive JSON (schema v1, base64 binary minute data), split into monthly parts above the embed limit | Claude | CSV for spreadsheets, JSON for complete analysis; base64 binary keeps minute data ~4× smaller than CSV | S1 |
| D-46 | Exports contain exact values; rounding and trend wording are display-only | Claude | Exports are for analysis; honest precision applies to what the user sees daily | — |
| D-47 | No network access anywhere in v1 | Claude | Data stays on watch and phone until the user exports | — |
| D-48 | No dark mode in v1; add it once PebbleOS exposes a system dark mode to apps. Colours go through theme tokens (`theme.c`) so a dark theme is a token swap | User (v1.1) / Claude (tokens) | SDK 4.44's Preferences API has no theme or dark-mode query; a system dark mode exists only as a PebbleOS pull request | An installed SDK has `dark_mode_service`: then follow the system's setting (user, v1.13) |
| D-49 | Trend vocabulary and thresholds (§4.7): baseline = the 28 days before the last 7; steps ±10%, sleep length ±20 min, still time ±20% or ±0.3 spells/day; sleep trend combines length and timing ("Usual · consistent"); wake spread a little / somewhat / a lot at 30 and 60 min. Words are decided on the values as stored and shown (v1.16, F-03) | User (sleep shows both, v1.1; "Usual duration" on the detail screen, v1.2) / Claude (provisional thresholds) | One shared vocabulary for the standard qualifiers, Trends only and the glance | After 4 weeks of real data |
| D-50 | Still-time home row: qualifier is the trend ("usual" / "fewer than usual" / "more than usual"), and the unit moves into the value ("1.4 spells a day") | User (trend qualifier, v1.1) / Claude (value wording) | All four qualifiers now describe the trend, not the metric; the value must then carry its own unit | — |
| D-51 | Window per metric: steps and still time use the 7 complete days before today; sleep and resting HR use the 7 nights that ended on today's date (last night included); "usual" is the 28 days or nights before those | Claude (prototype) | Last night's sleep is complete in the morning; today's steps are not | Device review |
| D-52 | The steps detail chart draws each day's own zone band behind its bar, so a zone that changed during the week shows where it changed | Claude (prototype) | The adaptive zone moves daily; one band for the week would misplace days | Device review |
| D-53 | Watch-menu toggles (Trends only, Pause insights) show a checkbox; the row text stays fixed | Claude (prototype) | The mockup did not specify the control; a checkbox reads at a glance | Device review |
| D-54 | Text-heavy pages (accuracy, About) use Gothic 18; data screens keep the mockup sizes | Claude (prototype) | Gothic 14 paragraphs were hard to read on the emulator at 1× | Superseded in v1.13 by D-90 |
| D-55 | Still-time timeline draws the dominant state of the minutes under each pixel; the one tolerated fidget minute counts toward the spell's length; spells split at local midnight | Claude (prototype) | 1,080 minutes on ~180 px: drawing every minute made the bar noisy; splitting at midnight keeps each spell in one day record | S6 |
| D-56 | The watch menu has a temporary "Prototype" section (data source, age group, fixed zone, hide nights, resting-HR note) standing in for the phone settings page; a fresh install starts on "This watch", and the demos are picked there | Claude (prototype) | Lets every state be checked before M4 | Removed at M4 |
| D-57 | First-run check tests steps accessibility only (sleep too until v1.16, F-06); HR presence is read from the minute records | Claude | The HR accessibility calls do not report HR history as available (§2, §10.1); the minute records are the ground truth. Sleep may not be available on a new watch before its first night, which would wrongly say "Turn on Pebble Health" | S17 |
| D-58 | Ingest places every minute record by the `time_start` the API returns (never by the requested start) and advances its cursor to the returned `time_end`; a range that returns no records leaves the cursor in place until a later range has data | Claude | Newest minutes lag, and ranges without data appear to return records from another time (§10.1) | Probe v3 |
| D-59 | BMP stores the worn bitmap next to the sleep bitmap (two 180-B values per day) | Claude | SRI needs both for the 7 days before the first re-derived day; reading them back from minute blocks would cost 35 lookups a day | — |
| D-60 | Sessions are stored per local day they start on (not in a sequence of chunks); the sync cursor for sessions becomes a day | Claude | The OS revises recent sessions; per-day values can be replaced as a whole when the last 2 days are re-read (D-10) | M3. 11 Dec: replaced only by what the OS still keeps; the sessions it deleted stay (D-106) |
| D-61 | The store never looks up a key it can rule out (oldest/newest day per kind, ingest cursor) and skips writes of unchanged values; clearing runs in the background | Claude | On the emulator, absent-key lookups, writes and deletes get slow as the store fills (§10.1 S8b) | S8b on the watch |
| D-62 | Ingest merges into the stored minutes: a minute the source did not return keeps its stored record | Claude | A short read (lag, an OS hiccup) must never erase minutes already saved | — |
| D-63 | An empty store reads up to 100 days back from HealthService: DAY records for all of them, minute records only for the last 45 | Claude | The charts need 90 nights and 12 weeks; the minute store's limit stays 45 days | S4 retention |
| D-64 | Sync messages use the outbox maximum (8,200 B on the Time 2) instead of 1 KB | Claude | S3: 52 KB/s against 21 KB/s; per-message overhead ≈ 37 ms; the 8-KB buffer fits the heap (≈ 78 KB free after a build) | iOS/Android differences |
| D-65 | The phone keeps one cursor, a day: it has every day before it. The watch sends everything from that day on and moves it to yesterday on `DONE` (replaces the per-kind cursors of D-38) | Claude | Every record kind is keyed by day; one cursor is simple to keep consistent, and yesterday and today must be resent anyway (D-10) | — |
| D-66 | Sync starts only after the build has finished; a new build (for example a source change) stops it | Claude | Heavy persist writes and Bluetooth may not mix (S8b), and the sync must not read a store that is being changed | — |
| D-67 | Demo data is never sent to the phone | Claude | The phone's history must only hold real data | Removed with the prototype data sources |
| D-68 | Packing one sync message does at most 50 store lookups | Claude | A lookup of an absent key costs ≈ 13 ms on the watch (S8b): the UI stays responsive while syncing in the background | S8b |
| D-69 | Minutes the phone has are pruned on the watch after 14 days; `synced_day` follows the phone's cursor and drops when a phone has less | Claude | Frees most of the store once synced; a new phone still gets 14 days of minutes | — |
| D-70 | Wakeup run as built: exit when the sync is done or failed, after 15 s without `HELLO`, or after 60 s; the next daily wakeup is scheduled on every launch; settings gain `wake_on` and `wake_min` after the 14 bytes of settings version 1, which still read | Claude | D-37; keeps the user's settings across this update | S7 |
| D-71 | Phone sessions are stored per start day (`s:YYYY-MM-DD`) instead of per month | Claude | Matches the watch's keys (D-60), so a resent day replaces its sessions without reading a month | — |
| D-72 | Days without any worn minute send no bitmaps | Claude | Saves phone storage for days the watch was off | — |
| D-73 | Declare `usesPermissions: ["Health"]` as well as the `health` and `configurable` capabilities | User (ask for health permission) / Claude (both fields) | The Pebble app lists `usesPermissions` for version-2 apps (it showed none); the capability is what SDK 4.44's docs ask for; `configurable` shows the settings gear | When the SDK is updated |
| D-74 | Settings travel as 7 bytes in `Data` (u8 flags, three u16), the same layout in `META` and `SETTINGS`, instead of one message key each | Claude | One packer and checker in pure C (host-tested) and one in the phone script, tested against each other; fits the 128-B inbox | — |
| D-75 | `META` always goes out: alone for demo data or an empty store (acknowledged OK, no cursor) and right away after a change in the watch menu | Claude | The page must show the watch's settings in every state; replaces the demo `ERROR` reply of protocol 1 | — |
| D-76 | Settings saved on the page win: they stay pending on the phone until delivered, go before `HELLO` on the next start, and are not replaced by `META` meanwhile | Claude | The user's last explicit choice on the phone must reach the watch even when the watch app was closed. A change in the watch menu made while page settings are pending is overwritten | If that conflict shows up in use |
| D-77 | App icon: the pulse line of the launcher mockup, black on transparent; at 25×25 it is drawn on whole pixels (2-px line, flat parts on pixel rows); the store icons put it on the accent. Generated by `tools/make_icons.py` | Claude (from the mockup) | The scaled path blurred over three rows at 25 px; black reads on the launcher's white and highlighted rows | — |
| D-78 | The first settings page has no export section (M5) and shows the space used in characters | Claude | Export and the capacity both wait for S1 and S2; no controls that do nothing | Export added in v1.7 (§9.3); S2 found no capacity to show (D-87) |
| D-79 | The phone app's icon: for sideloading, `images.list` in `package.json` pointing to `icon-144.png` at a public https URL; for a store release, the listing icons | Open (user: where to host, or wait for the store) | The pbw's own icon only reaches the watch (§2) | Release (§13.1) |
| D-80 | S1 and S2 run from a temporary "Tests (prototype)" section of the real settings page, not from a throwaway app | User (plan step 2) / Claude (where) | The same web view, `data:` URL and phone script as the export, so the results apply directly; nothing extra to install | Removed in v1.11 with the `tests` key (the phone deletes it once) |
| D-81 | The page's `data:` URL is kept under 9,500,000 characters: 95 % of the largest test page that opened on the iPhone (10 MB, S1). Before S1 it was 1,000,000, then 95 % of the largest that opened, or half the smallest that did not | Claude | A data URL too large to open would lose the settings page too; with the plugin (D-86) the page's export is only the fallback | Android (not tested) |
| D-82 | The export cursor moves only when the page closes with a button and reports the part as saved, and only for the next part in order; a page closed by swiping offers the same part again | Claude | The page can tell the phone script nothing else; a part offered twice costs a tap, a part skipped loses data from the archive | — |
| D-83 | Archive parts: the summaries, sessions and bitmaps in every part; minute days split by whole months while they fit, a month too big for one part by days; planned from the page's real length | Claude | Each part can be read on its own; months are the unit of "Clear minute data for months already saved" (D-41) | S1 |
| D-84 | The archive adds `worn_bitmaps`, minute flag names and session type names to the v1 sketch; the CSV and the archive's `daily` share one row function | Claude | Worn time can be recomputed when the wear definition changes (§12); the files describe themselves; `decode_export.py --daily` reproduces the summary CSV exactly | — |
| D-85 | A page that would exceed the limit leaves out the archive, then the summary CSV, and says so; it never goes over the limit | Claude | The export rides in the settings page: a page too big to open would also lose the settings | §12 (summaries in every part) |
| D-86 | The export saves through a phone plugin in the pbw: the page asks once for a folder (`WriteFiles`), the plugin reads the phone's keys and writes the summary CSV and the complete archive there; the page's own copy is the fallback; download is dropped | Claude (from S1) / User (no server, from the settings page: kept) | S1: the page is not a secure context, so it cannot share or download a file on the iPhone; a plugin can write files and shares `localStorage`, so the archive needs no parts and no page-size limit. Adds a permission the user approves at install | Android (not tested; no Android phone) |
| D-87 | No storage percentage or 80 % warning: S2 found no limit up to 50 M characters. The banner when a write fails stays (D-41) | Claude (from S2) | There is no capacity to take a percentage of; 50 M characters is 10+ years of data | A write that fails, or Android |
| D-88 | The page, the summary CSV and the archive's `daily` start at the first day with any data (steps, worn minutes, sleep, RHR samples, a nap, bitmaps or minutes); days without data after it stay. The empty days before it stay stored, unseen | User ("start with the first day of data") / Claude (the rule, phone side) | The first launch reads back 100 days, and on a new watch most are empty (1 Sep – 2 Dec on the user's); a later day without data is a real gap. Nothing is deleted (retention forever); the watch is unchanged | — |
| D-89 | The wakeup run keeps how it ended (one 8-byte persist value, kind `0x12`), and the prototype menu shows it as "Last wakeup" | User (asked for it) / Claude (outcomes, where) | Every app open syncs, so the Sync row read in the morning shows the morning's own sync, not the night's; the saving screen looks the same with or without the phone. Needed to confirm 7 nights (M6) and whether a closed Pebble app syncs a wakeup (S7) | Before a release: keep it, as a line on the phone page or in the menu's main section, or drop it with the Prototype section |
| D-90 | Type scale: each text role has a Gothic font per Text Size (§7.13); replaces D-54 | Claude | Modelled on the system's scale, which apps cannot read; labels at Large stay at 18 so home fits at the default size; chart labels at ExtraLarge stay at 18 for chart room | S11 |
| D-91 | Follow the Text Size: read once at launch, Small as Medium; every layout from the bounds and measured text, with room for descenders at clipping edges. At ExtraLarge home scrolls, and a period, qualifier or suffix takes its own line when it does not fit | Claude | The Time 2 offers the setting system-wide; fixed pixel rows could not hold ExtraLarge text | S11 |
| D-92 | Home is a MenuLayer with custom-drawn rows under a fixed header layer; the selected row is the accent with black text (D-31) | Claude | The system moves the selection, repeats held buttons, scrolls when the rows do not fit and takes touch | — |
| D-93 | An "Options" row under the metrics opens the menu; the long press stays as a shortcut; on the paused and health-off screens Select (or a long press, or a tap) opens the menu, with the hint "Select: options" | User (v1.13) / Claude (wording) | A long press cannot be seen; a row makes the menu findable | S10, device review |
| D-94 | Detail pages: one ScrollLayer with paging, every page one screen; nothing happens past either end; the ScrollLayer's ContentIndicator shows an arrow while a page follows; no "Back: home" line | Claude | The system's paging gives the motion, held-button repeat and touch; the arrow says there is more without a page counter | S12 |
| D-95 | Overflow: a page 1 whose chart would fall below its minimum splits into a text page and a chart page; "How accurate is this?" breaks between paragraphs, has its title on its first page only, and breaks a paragraph taller than a page at a space, carrying at least two lines over; page counts are measured when a detail opens | Claude | Charts stay readable at every size; without the repeated title, ExtraLarge paragraphs fit whole and no page holds one word | S11 |
| D-96 | Motion is the system's only (window push and pop, MenuLayer, ScrollLayer); none on data; nothing animates while idle; chart data is computed once per page layout, not per frame | User (no motion on data, v1.13) / Claude | Calm; values should not perform; a page change redraws pages for several frames | S12 |
| D-97 | No action button, ActionMenu or action bar; Left-Handed Mode does not apply | Claude | Every screen has one obvious action on Select; SDK 4.44 has no action-bar orientation API | — |
| D-98 | Touch navigation on (`app_touch_navigation_enable`); the paused and health-off screens have a tap recognizer, with the touch bridge off on those screens only | Claude | MenuLayer and ScrollLayer take touch themselves; a plain layer needs its own recognizer, which only gets touches with the bridge off | S10 |
| D-99 | App Glance at ExtraLarge: sleep in half hours, "≈7.4k steps · ≈7.5 h"; it fits the launcher, so steps only (the approved fallback) is not needed | User (fallback) / Claude (wording) | The launcher's larger font cut "≈7 h 15 m" | S11 |
| D-100 | A launch reads minutes from HealthService only from an hour before the ingest cursor (sessions and step totals of today and yesterday as before, D-10). Days before the source days load from their stored DAY record when it has the current algorithm version; the Still-time week timelines of those days are derived from the store after the data is on screen, and not in a wakeup run; sync starts once they are there. The build reads the store in write order: each kind in one pass in day order, a day's minutes before its sessions and bitmaps; a source day's stored sessions, bitmaps and the minute blocks the source can change are read once, before that day's writes, and compared in memory. For the newest source day, the state keeps hashes of its stored sessions and bitmaps instead; the DAY group read at the start is compared in memory when it is written back, and the store state is written without reading it back. The app log breaks each launch down (`prof` lines) | Claude | Launches took a couple of seconds on the Time 2: each read 2 whole days from HealthService (≈ 0.6 s, S4) and re-derived 6 more days from about 250 stored values before showing anything. With that changed, data showed 578–738 ms after the start; the rest was persist reads. PebbleOS keeps an app's persist values in one append-only file and finds a key by scanning on from the record it found last, wrapping to the start of the file at the end (`subsys/settings`); opening that file at a launch's first persist call scans it twice (≈ 97 ms on the watch). So reading a value written before the value read last costs ≈ 30–45 ms on the watch, reading on in write order ≈ 0, and a write, which first looks up the old copy, can cost as much. An absent key costs a whole pass (≈ 30 ms) after a key that was found, and ≈ 0 right after another absent one. With reads in write order, data showed 334–337 ms after the start (490 ms on the first launch after an install, when HealthService took 172 ms). 4 such jumps were left: the DAY records after the state, the SRI bitmaps after today's DAY group (rewritten every launch), today's sessions, and the DAY group read again to write it back. Sync's reads, interleaved with the timelines, caused 3 more. With the last two of the four and sync's gone, data shows 271–272 ms after the start on the watch and the week timelines are done at ≈ 425 ms (was ≈ 662). Of the 271 ms, opening the persist file takes 97, the two jumps left 65 and HealthService 25. Those two stay: the state is always the last value written, and the window days' records share today's DAY group. On its own, sync jumps back 4 times (≈ 130 ms in the background), because it sends each kind for all its days in turn, DAY records first. On the emulator the day records and summary come out identical | A build that reads today's DAY group last (window days after the source days) would save the SRI bitmaps' jump (≈ 35 ms). Every record in the file counts toward the open and each jump, dead ones too, until PebbleOS compacts the file |
| D-101 | Wording: "baseline" is the noun for the 28 days or nights before the last 7 (§4, §4.7); "than usual", "usual range" and the one-word trend "usual" stay. Trends only home shows "Range in N nights" for resting HR, as its detail does | User (v1.14) | "Your usual" as a noun is not natural English; the comparisons and "usual range" are, and they keep the trend words short | — |
| D-102 | All watch text is black; hierarchy comes from size and weight (bold values, regular labels). `GColorDarkGray` only for marks that are not text ("asleep" in the still-time timeline, the pause icon); light grey for bands and separators. Replaces the secondary text colour of D-31 | User (v1.15) | Dark grey (#555555, the only grey between light grey and black in the 64-colour palette) read as light grey on the watch, and it carried the trend qualifiers, the app's main message | Device review |
| D-103 | Health values (per-day lines, the wear check, the summary) go to the app log only in a build with `JDV_LOG_HEALTH` set to 1 in `model.h`; off by default | User (default off, F-02) | The secure and private choice is the default, which limits the harm of a mistake; S5 and the wear check need it on in the user's own build | S13 |
| D-104 | Algorithm version 2: still time and the valid day leave out whole sleep periods (§4, §4.6); older records keep version 1, and every exported day carries its own `algo_version` (§9.3) | User (F-05 option A; the export column) | §4.6 always said sleep periods; the code used sessions. Exports can then hold both versions, so each day says which | S6 |
| D-105 | `META` carries the app version from `package.json` (major, minor and a u16 patch at the end; 11.19.6 must work) and `persist_get_max_size()`; protocol stays 2 | User (F-23) | It said 0.1 and a fixed 1 MB. The SDK keeps only major and minor in the app, so the wscript passes all three; appending the patch keeps a 25-byte reader working | — |
| D-106 | A source day before today merges sessions: the stored sessions of that day and the day before that PebbleOS has deleted (sleep that ended before 21:00 the evening before today, the other types before midnight) are added to what HealthService returns, unless a returned session of the same type overlaps them; the list is sorted by start, then end, then type. Derive and the day's stored sessions use that list. For sessions the OS still keeps, its copy replaces the stored one | User (fix the one-night history) / Claude (the rule) | HealthService returns only today's sessions (S18), so deriving yesterday from it alone left every day but today without its night and resting HR, and deleted yesterday's walks and after-midnight sleep from the store. The OS's own cutoffs say which stored sessions it can no longer return; the overlap check drops a session the last build stored while it was still going on, once the OS has its final version. The fixed sort order means a build that changed nothing writes nothing. Cost: the day before's stored sessions are read for yesterday on every launch, and yesterday's own on the first launch of a day (its hash no longer saves that read) | PebbleOS keeps sessions longer, or the SDK gains a session history |
| D-107 | The daily wakeup defaults to 23:55 (was 04:00, D-36); when another app's wakeup is within a minute, it tries up to 10 minutes earlier, never less than a minute from now (the test wakeup still tries later minutes) | User (23:55) / Claude (earlier retries) | PebbleOS deletes the day's walks and the night before's sleep sessions at midnight (S18). At 04:00 the night was not over, and by the next 04:00 it was gone: a day on which the app was not opened after waking lost its night. 23:55 saves the whole day; earlier retries keep it before midnight. A watch keeps its saved time: one set up earlier stays at 04:00 until it is changed on the settings page | The run at 23:55 disturbs (S7 found no backlight or vibration) |
| D-108 | Restore defaults on the settings page sets the page's controls to the defaults of §8 and says so; nothing is stored or sent until Save settings, like any other change. No confirmation: closing the page without a button undoes it. The defaults are kept once, in `settings_page.js`, for the page and for `index.js` | User (Restore defaults) / Claude (how it applies) | One way to apply settings for the whole page; the user sees the values before they reach the watch | — |

## 12. Open items (not blocking)

Decisions for the user:
- Final app name (working name "Joie de vivre", D-04) and licence (AGPL-3.0 was considered for Grosso Modo).
- The phone app's icon (D-79): host `design/icons/icon-144.png` at a public https URL (for example in a public repository), or wait for an app store listing.
- Whether and when to publish in the app store.

Needs data from the watch:
- Recalibrate SRI bands (S9), `VMC_STILL` (S6), the RHR sample minimum (S5) and the trend thresholds (D-49) from real data.
- Worn minutes: Pebble may count minutes off the wrist as valid (§10.1, 4 and 7 Dec); if so, use HR samples to decide wear. The app log prints the per-day numbers to decide this, in a build with `JDV_LOG_HEALTH` set to 1 (D-103).
- Without the plugin, the summaries in every archive part grow by ≈ 0.6 M characters a year (§9.3); at the measured 9.5 MB that leaves room for minutes for ≈ 15 years (D-85 keeps the page openable beyond that).

Known limits of the prototype:
- PebbleOS deletes sessions at midnight (S18): a session that ends after the day's last run and before midnight is never read (with the 23:55 wakeup, at most its last five minutes' worth), and on a day with no run at all (the wakeup off or missed, the watch off) the day's walks and the night that ended that morning are lost.
- Day boundaries assume 24-hour days (`today_start − n × 86,400`), so days before a DST change are off by an hour; the wakeup time is computed the same way and fires an hour off on the night of the change. Next change: 28 March 2027 (Europe).
- Gap log (D-39): when the phone is full and unsynced minutes reach 45 days, they are pruned without a record of the gap.
- Page settings that are pending overwrite a change made in the watch menu meanwhile (D-76).
- The menu's Prototype section duplicates the phone page's settings and offers the demo data sources; it goes before a release.
- The archive's `gaps` list stays empty until the gap log (D-39).
- A schema change of the store state must migrate or clear the old keys; a state that cannot be read leaves them orphaned.
- If launches or the first backfill feel slow on the watch, pack minute blocks tighter (fewer values per day); S8b puts a write in a full store at ≈ 13 ms.

Elsewhere:
- Dark mode: follow the system once an installed SDK has `dark_mode_service` (D-48).
- Update the evidence brief to v1.2 for the new HRV API (brief §0.2 trigger).
- The host tests run with UBSan in trap mode (`make -C test ubsan`), which needs no runtime library; ASan and UBSan's reports (`make SAN=1`) need libasan and libubsan, which are not installed on this computer.

## 13. Milestones

| # | Deliverable | Done when | Status (9 Dec 2026) |
|---|---|---|---|
| M0 | Spikes S1–S8 | Results recorded in this file; provisional decisions updated | Partly (§10.1): S1, S2, S3, S7, S8, S8b done (S7 on 10 Dec: a closed Pebble app still syncs); S4 and S5 waiting for more history; S6 open |
| M1 | `ingest`, `store`, `derive` (incl. trends) + host unit tests | Fixture days produce the expected daily summaries, SRI, RHR and trend words | Done: `derive`, wording and `store` host-tested; ingest runs on the watch with real data (§10.1). Open: the wear definition (§12) |
| M2 | Watch UI (home, four details, menu, states, Trends only) | Matches the mockup on the emery emulator | Done on the emulator, reworked after the UI review (v1.13) and checked at Medium, Large and ExtraLarge; device review pending (S10–S12) |
| M3 | Sync + phone storage | 30 days of data sync loss-free; restart mid-sync resumes | Built: protocol host-tested (watch packer and phone script together); runs on the emulator and with the iPhone (the Sync row updates, the export holds the watch's days). Not yet checked: a restart mid-sync on the iPhone |
| M4 | Settings page | Settings round-trip to the watch, including toggles changed in the watch menu | Done: on the Time 2 with the iPhone (§10.1) |
| M5 | Export | Both formats open in a spreadsheet / decode with `decode_export.py` | Done (§9.3): on the iPhone the plugin saves the summary CSV and the complete archive in a picked folder (D-86), and the page's copy fallback pastes (§10.1); `decode_export.py`; "About these metrics" |
| M6 | Wakeup + App Glance | Nightly save/sync runs for 7 nights without user action; glance follows D-34 in every state | App Glance done; wakeup built and tested on the emulator; 7 nights on the watch pending |

### 13.1 Plan (9 December 2026)

In order. Steps 1 and 2 can run side by side: step 1 needs only the watch and a few minutes a day.

1. **Confirm on the watch (no new code).** (a) Sync: the menu's Sync row says "Last synced …" (*done 10 Dec*); send the app log of one launch (sync, wear and wake lines; the wear lines need `JDV_LOG_HEALTH` set to 1, D-103). (b) S7: "Test wakeup", close the app (*done 10 Dec*: it ran with the Pebble app closed and the iPhone locked, no backlight, no vibration, and a sync reached the phone). (c) Leave the daily wakeup on for 7 nights to complete M6: each morning, the menu's "Last wakeup" row (D-89) says whether the 23:55 run reached the phone (a watch set up before v1.17 keeps 04:00 until the time is changed on the settings page, D-107) (opening the app does not change it; only the next wakeup does). (d) S5: the log of 4 more nights (with `JDV_LOG_HEALTH` set to 1). (e) M2: a review of every screen on the watch against the mockups, at each Text Size and with touch (S10–S12). (f) S18: for 7 days, each day keeps its night and resting HR (the home's Sleep and Resting HR rows stop counting down, and the Sleep detail's nights match Pebble Health's).
2. **S1 and S2 from the settings page** (small; unblocks steps 3 and 4). *Done 10 Dec (§10.1); the section removed in v1.11.* A temporary "Tests" section on the page: S1 tries a file of 0.1, 1, 2 and 5 MB with share(files), download and clipboard and shows what worked; S2 asks the phone script to fill `localStorage` with test keys until it fails, record the capacity in `meta.capacity_chars`, and delete the test keys. One run on the iPhone, results into §10.1.
3. **M5 export.** *Done 10 Dec: through a plugin (D-86), on the iPhone.* Summary CSV first, then the full archive JSON with monthly parts, by the method S1 found; "Last full archive" and the export cursor; `tools/decode_export.py`; "About these metrics" on the page.
4. **Storage (D-41, D-87).** S2 found no limit, so no percentage or warning; what is left is "Clear minute data for months already saved" behind a confirmation, which can wait until it is wanted.
5. **Before the DST change (28 March 2027) and before months of data pile up.** Local midnights from `mktime` instead of 86,400-second days, for the store, the build and the wakeup; the gap log (D-39); a test for each.
6. **With 2–4 weeks of real data (from about early January).** The wear definition from the per-day log lines; S6 (10 minutes each of sitting, typing, standing and walking, with a logging helper); S4 retention again after mid-January; S9 and the trend thresholds after 4 weeks.
7. **Release.** The user decides name, licence and whether to publish; then the phone icon (D-79), the Prototype menu section removed (demo data kept only for screenshots), store screenshots from the emulator, the listing text, and `pebble publish`.
