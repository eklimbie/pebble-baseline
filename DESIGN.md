# DESIGN.md — Joie de vivre (Pebble health app, v1)

| | |
|---|---|
| **Status** | Design v1.2, ready for spikes (§10) and then implementation |
| **Date** | 8 December 2026 |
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
| New in the API: `health_service_peek_hrv_ppi_ms()`, `health_service_set_hrv_sample_period()` | Out of scope for v1 (D-22). The evidence brief §0.1 says HRV is unavailable and needs an update |
| Persistent storage on Pebble 2 Duo / Time 2 / Round 2: 1 MB per app, 256 bytes per value. Call `persist_get_max_size()` at runtime | Room for ~45 days of minute data plus long derived history (§5) |
| Preferences API offers `preferred_result_display_duration()`, `preferred_content_size()` and `quiet_time_is_active()`; there is **no app-facing dark mode or theme setting** (a system dark mode is only a PebbleOS pull request) | No dark mode in v1 (D-48). Colours are theme tokens so it can be added later |
| Datalogging cannot be received by PebbleKit JS | Sync uses AppMessage (D-35) |
| PebbleKit JS runs only while the watch app runs, one app at a time; a fresh context on each launch | Sync only happens while the app is open (user or wakeup launch) |
| On iOS, PebbleKit JS runs in JavaScriptCore: `XMLHttpRequest`, `localStorage`, `atob`/`btoa`, timers; no `fetch`, `Blob` or DOM. On Android it runs in a hidden WebView | Phone code must stick to that subset (D-42) |
| `localStorage` size limit is not documented | Storage warning needs a measured capacity (S2, D-41) |
| `Pebble.openURL()` is honoured only in response to `showConfiguration`, within 10 s. The page opens in a WebView inside the Pebble app; `data:` URLs are accepted. It returns data via `pebblejs://close#…` | Settings page is a generated `data:` URL; the export payload must be embedded in it (D-43, D-45) |
| `Pebble.appGlanceReload()` (JS) is not supported in the mobile app | App Glance is set from C (D-34) |
| Wakeups: max 8 per app; not within 30 s of now; not within 1 min of another app's wakeup. Launch detected via `launch_reason() == APP_LAUNCH_WAKEUP` | One daily wakeup, rescheduled each run (D-37) |
| Health data is only available while Pebble Health is enabled in the mobile app | First-run check and message (§7.9) |

## 3. Architecture

```
┌──────────────────────────── Watch (C, emery) ────────────────────────────┐
│ HealthService ──► ingest ──► store (persist, 1 MB) ──► derive ──► UI     │
│                     ▲             │                      │      Glance  │
│        launch / wakeup            └──── sync (AppMessage) ◄┘              │
└───────────────────────────────────────┬──────────────────────────────────┘
                                        │ atomic + derived records, settings
┌──────────────────── Phone (PebbleKit JS in Pebble app) ──────────────────┐
│ index.js: sync receiver ──► storage.js (localStorage, forever)           │
│ showConfiguration ──► settings_page.js builds data: URL page             │
│                         (settings + storage status + export payload)     │
└──────────────────────────────────────────────────────────────────────────┘
```

**Run sequence on every launch** (user launch or wakeup):

1. `ingest`: read minute history and activity sessions since the stored cursor; append to the watch store.
2. `derive`: recompute the derived records for every day touched by new data, plus always the last 2 days (late sleep sessions, partial today) (D-10).
3. `sync`: if the phone's JS sends `HELLO`, stream everything after the phone's cursors (§6).
4. User launch: show UI. Wakeup launch: show the "Saving data" screen, exit when done or after 60 s (D-37).
5. Update the App Glance and reschedule the next wakeup.

### Suggested project layout

```
joie-de-vivre/
  package.json            # targetPlatforms ["emery"], capabilities ["configurable"]
  wscript
  src/c/
    main.c                # launch handling, run sequence
    ingest.{c,h}          # HealthService reads, cursors
    store.{c,h}           # persist key layout, ring buffers, pruning
    derive.{c,h}          # pure functions: steps, target zone, sleep periods, SRI, RHR, still spells, trends (§4.7)
    sync.{c,h}            # AppMessage protocol
    wake.{c,h}            # wakeup scheduling
    glance.{c,h}          # App Glance
    settings.{c,h}
    theme.{c,h}           # colour tokens (D-31, D-48)
    ui/ home.c, steps.c, sleep.c, rhr.c, still.c, menu.c, saving.c, draw.c, text.c
  src/pkjs/
    index.js              # ready/appmessage/showConfiguration/webviewclosed
    protocol.js           # message decode/encode
    storage.js            # localStorage layout, capacity tracking
    settings_page.js      # builds the data: URL HTML (settings + export)
    export.js             # CSV + JSON builders, part splitting
  test/                   # host-compiled unit tests for derive.c with fixture days
  tools/decode_export.py  # reference decoder for the export file
```

`derive.c` must be **pure** (no Pebble API calls) so it compiles and runs under host `gcc` with fixtures.

## 4. Metric definitions (watch-side, algorithm version 1)

General rules:
- **Local day** = local midnight to midnight. Day index = days since 2020-01-01 (local). The UTC offset is stored per day (D-09).
- **Worn minute** = record present, `is_invalid == false`.
- **Valid day** (for step averages and the target zone) = ≥ 600 worn minutes outside sleep (≥ 10 h), the usual accelerometry wear rule.
- **Last 7 days** = the 7 most recent complete local days (today excluded). Today appears only as a partial value inside detail screens (D-12).
- **Your usual** (for trends, §4.7) = the 28 days before the last 7 days. Needs ≥ 14 valid days (or nights) in that window, else the trend shows "learning your usual".
- **12-week trends** use ISO weeks (Mon–Sun).

### 4.1 Steps
- Daily total = `health_service_sum(HealthMetricStepCount, day_start, day_end)`. Store the exact value; round only for display.
- **Weekly value** = mean steps over valid days in the last 7 days. Needs ≥ 4 valid days, else "learning your usual".
- **Adaptive target zone** (D-13), recomputed daily:
  - `goal = P60(steps of the last 10 valid days)` (nearest-rank). Adams et al. 2017 used the 60th percentile of the previous ~9–10 days.
  - Cap: `goal = min(goal, band_top)` where `band_top = 10,000` (or 8,000 if age group "60+" is set).
  - `zone = [goal − 500, goal + 500]`, rounded to 100.
  - Fewer than 3 valid days → no zone; show "learning your usual".
  - User override in settings: fixed zone (low, high).
  - **In plain words** (used on the phone settings page): the zone sits just above a typical day from your last 10 days, so it stays within reach and rises as you move more; it never goes above 10,000. Someone whose days hover around 5,600 steps gets a zone of about 5,500–6,500, not 10,000. If nothing changes, the goal is met on about 4 of 10 days.
- **Consistency** = number of the last 7 days with `steps ≥ zone.low` → "5 of 7 days in your zone" (D-14). No streaks.

### 4.2 Sleep periods
- Source: `HealthActivitySleep` sessions from `health_service_activities_iterate()`.
- **Merge** sessions whose gap is ≤ 60 min into one sleep period (D-15).
- A period belongs to the **local date on which it ends** (wake date).
- **Main sleep** for a date = the longest period ending on that date. Other periods are **naps**.
- `time_in_bed` = main period end − start. `estimated_sleep` = sum of sleep-session minutes inside it.
- **Sleep/wake bitmap** per local day: 1440 bits (180 bytes); bit *i* = minute *i* lies inside any sleep session (main or nap).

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
- Pebble's sleep detection is not GGIR (the method Windred used), so absolute SRI values are not directly comparable. The bands are a starting point to recalibrate after S9.
- The SRI number is **not shown on the watch**; it is stored and exported.
- **Wake-time spread** = standard deviation of main-sleep end times over the last 7 nights, rounded to 5 min → "Wake time varied ±40 min". Trends only: ≤ 30 min "a little", 30–60 min "somewhat", > 60 min "a lot" (§4.7).

### 4.5 Resting heart rate
- **Nightly RHR** = 10th percentile (nearest-rank) of `heart_rate_bpm > 0` samples from worn minutes inside the main sleep period. Needs ≥ 12 samples, else no value for that night (D-18).
- **Displayed value** = median of the valid nightly values among the last 7 nights, rounded to 1 bpm. Needs ≥ 3 valid nights; before that, "learning your usual".
- **Usual range** = P10–P90 of the 28 valid nights before the last 7. Needs ≥ 14 such nights, else "range in N nights".
- Trend word: "usual" if the displayed value is inside the usual range; otherwise "lower than usual" or "higher than usual" (§4.7).
- **Elevation note** (opt-in, off by default, D-19): if each of the last 3 consecutive nights is ≥ baseline median + 5 bpm, the RHR screen shows: "Higher than your usual for 3 nights. This often happens with illness, alcohol, short sleep or stress." Text only: no vibration, no colour change. In Trends only the wording is the same (it contains no measurement).
- Wearable nightly RHR is lower than clinic RHR, so no population thresholds are shown (brief §3.5).

### 4.6 Still time (sedentary)
- **Still minute** = awake (outside all sleep periods), worn, `steps == 0` and `vmc ≤ VMC_STILL`. `VMC_STILL` comes from calibration (S6). Until it is calibrated, use `steps == 0` alone.
- **Long still spell** = ≥ 60 consecutive still minutes. A single non-still minute with < 10 steps does not end a spell; two consecutive non-still minutes, any minute with ≥ 10 steps, sleep, or a non-worn minute does (D-20).
- Daily values: `still_minutes`, `long_still_spells`, `longest_spell_min`.
- **Weekly value** = mean long spells per day over the last 7 days with ≥ 10 h worn. Needs ≥ 4 such days. Shown as "1.4 spells a day" (D-50).
- No goal and no judgement: it is shown as context.

### 4.7 Trends and their wording (D-49)

Every metric has a **trend** that compares the last 7 days with your usual (§4 general rules). The standard home shows it as the grey qualifier; **Trends only** (D-26) shows it instead of the measurement, on home, detail screens and the glance.

| Metric | Rule | Standard home qualifier | Trends only: home value | Trends only: detail headline / sub |
|---|---|---|---|---|
| Steps | Days in zone (D-14); weekly mean vs usual: within ±10% → "around your usual", else "more than usual" / "less than usual" | "5 of 7 in zone" | "5 of 7 days in zone" | "5 of 7 days" / "in zone · around your usual" |
| Sleep | Length: 7-night mean vs usual, within ±20 min → usual, else shorter / longer. Timing: SRI band (§4.4); "consistent" = fairly or very consistent | Timing band: "fairly consistent" | "Usual · consistent" (e.g. "Shorter · variable", "Longer · consistent") | "Usual duration" (or "Shorter than usual", "Longer than usual") / "Fairly consistent timing" |
| Resting HR | 7-night median vs usual range (§4.5) | "usual" / "lower than usual" / "higher than usual" | "Usual range" / "Lower than usual" / "Higher than usual" | same as home value / "vs the 4 weeks before" |
| Still time | Weekly mean spells/day vs usual: within ±20% or ±0.3 spells/day (whichever is larger) → usual, else fewer / more | "usual" / "fewer than usual" / "more than usual" | "Usual" / "Fewer than usual" / "More than usual" | same as home value / "long still spells (60+ min)" |

Thresholds are provisional (Claude) and live in one table in `derive.c` so they can be tuned. Before "your usual" exists, every trend shows "learning your usual".

## 5. Watch storage layout (persist, algorithm/schema v1)

Key = `uint32 (kind << 24) | (day_index << 8) | block`, where `day_index` is days since 2020-01-01.

| Kind | Content | Record | Per 256-B value | Retention on watch |
|---|---|---|---|---|
| `0x01` MIN | Minute records | 6 B | 42 minutes (252 B) → 35 values/day | Unsynced: up to 45 days. Synced: 14 days |
| `0x02` SES | Activity sessions (all types) | 10 B | 25 sessions, key by chunk sequence | Synced and > 90 days: pruned |
| `0x03` DAY | Daily summary | 32 B | 8 days, block = day_index / 8 | 400 days |
| `0x04` BMP | Sleep/wake bitmap | 180 B | 1 day | 30 days |
| `0x10` | Settings | — | 1 value | — |
| `0x11` | State: ingest cursors, sync cursors, wakeup id, gap log | — | 1–2 values | — |

Worst case ≈ 45 × 8.6 KB + 18 KB + 13 KB + 5.4 KB ≈ 430 KB, below the 1 MB limit. Confirm the limit with `persist_get_max_size()` (S8).

**Minute record (6 bytes, little-endian):**

| Byte | Field |
|---|---|
| 0 | `steps` (u8) |
| 1–2 | `vmc` (u16) |
| 3 | `heart_rate_bpm` (u8, 0 = no sample) |
| 4 | `orientation` (u8, raw) |
| 5 | flags: bit0 `is_invalid`, bits1–3 `light` (AmbientLightLevel), bit4 `missing` (the OS returned no record for this minute), bits5–7 reserved |

**Session record (10 bytes):** u8 `type` (HealthActivity), u8 reserved, u32 `start` (UTC epoch), u32 `end`.

**Daily summary (32 bytes):**

| Offset | Type | Field |
|---|---|---|
| 0 | u16 | day_index |
| 2 | u8 | algo_version (= 1) |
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

- Transport: AppMessage. Message keys: `Cmd` (int), `Seq` (int), `Data` (byte array), `Cursor` (int), plus the settings keys in §8.
- **The phone drives:** on `ready`, JS sends `HELLO` with its cursors from `localStorage`. The watch streams everything after them, **one message in flight**, and waits for `outbox_sent` before sending the next.
- **Durability:** the phone replies `ACK(seq)` only after `localStorage.setItem()` has succeeded. The watch advances its synced cursors only on `ACK`. All phone writes are idempotent upserts keyed by date/block, so resends are harmless.
- **Order per session:** `META` → `DAY` batches (always including the last 3 days, which may have changed) → `BMP` → `SES` → `MIN` blocks oldest-first → `DONE`.
- **Chunk size:** fill each message up to `min(app_message_outbox_size_maximum(), 1024)` bytes (tune after S3).
- **Failure:** retry a NACKed message 3 times with backoff (0.5 s, 1 s, 2 s), then stop the session; the next launch resumes from the cursors.
- **Phone storage full:** the phone replies `ACK` with status `FULL` for minute blocks. The watch stops sending `MIN` and keeps buffering up to 45 days. Beyond that, the oldest unsynced minute blocks are dropped and the dropped range is written to the gap log, which is synced and exported (D-39).

| Cmd | Direction | Payload |
|---|---|---|
| 1 `HELLO` | phone → watch | `Data`: cursors (min_ts u32, ses_seq u32, day_rev u32), phone schema version |
| 2 `ACK` | phone → watch | `Seq`, status (0 ok, 1 full, 2 error) |
| 3 `SETTINGS` | phone → watch | settings keys (§8) |
| 10 `META` | watch → phone | app version, algo version, schema version, persist max size, gap log |
| 11 `DAY` | watch → phone | n × 32-B daily summaries |
| 12 `BMP` | watch → phone | day_index + 180-B bitmap |
| 13 `SES` | watch → phone | n × 10-B sessions + chunk seq |
| 14 `MIN` | watch → phone | day_index, block, 252-B minute block |
| 15 `DONE` | watch → phone | totals sent |

## 7. Watch UI

Display 200×228, light theme only (D-48), system Gothic fonts. Colour tokens (D-31): background white, text black, secondary `GColorDarkGray`, bands and separators `GColorLightGray`, accent **`GColorJaegerGreen` (#00AA55)** for data marks and the selected row, with **black text on the accent**. The accent is used the same way for every value; no colour signals good or bad. The design principles behind every screen: weekly first, daily on request; no scores; rounded values with "≈"; neutral words (brief §6).

### 7.1 Navigation
- **Home**: Up/Down move the selection between the four rows; Select opens a detail; long-press Select opens the menu; Back exits.
- **Detail**: Up/Down move between pages (week → longer trend → "How accurate is this?"); Back returns home.

### 7.2 Home ("Last 7 days")
Header: "Last 7 days" and the date range ("1–7 Dec"), in both modes. Four rows of 48 px (native). The selected row is the accent colour with black text, as in Pebble menus.

- **Standard**: line 1 = label (left) and the trend qualifier (right, grey, Gothic 14); line 2 = the rounded weekly value (Gothic 24 bold).
- **Trends only** (D-26): line 1 = label only, no grey qualifier; line 2 = the trend (Gothic 18 bold).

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
- Trends only: headline "5 of 7 days", sub "in zone · around your usual", footer "Grey band: your zone"; page 2 keeps the line and band without number labels.

### 7.4 Sleep detail
- Page 1: sleep timing chart: 7 horizontal bars (main sleep per night, labelled by wake day) on a 22:00–10:00 axis, so consistent timing looks aligned. Nights that fall outside the axis are clipped at its edges. Header "≈7 h 15 m a night", sub "Fairly consistent timing", footer "Wake time varied ±40 min". With "Hide individual nights" on (D-28), only the weekly average window and the spread are drawn.
- Page 2: "Time in bed ≈7 h 30 m · estimated sleep ≈7 h 15 m" and a 12-week trend of weekly average sleep with the 7–9 h band.
- Page 3: accuracy: wrist trackers overestimate sleep and miss time awake; this shows timing and trends, not sleep quality; deep sleep is not shown because the wrist cannot measure it reliably.
- Trends only: headline "Usual duration", sub "Fairly consistent timing", footer "Wake time varied somewhat". Clock times stay on the axis (they place the nights; they are not measurements). Page 2 shows "Time in bed is longer than estimated sleep, as usual for wrist trackers" and the trend bars without hour labels.

### 7.5 Resting HR detail
- Page 1: header "54 bpm", sub "In your usual range · 51–57"; 90 nightly dots with the usual range as a grey band; the last 7 nights drawn larger in the accent colour. The opt-in elevation note appears here as text.
- Page 2: accuracy: measured from the lowest heart rates during sleep, so it is lower than a clinic resting HR; compare with your own trend, not with charts online.
- Trends only: headline "Usual range", sub "vs the 4 weeks before", footer "Grey band: your usual range"; no bpm values.

### 7.6 Still time detail
- Page 1: today's timeline (06:00–24:00): moving, still, long spells (accent), sleep and no-data segments; black line = now. Header "2 long spells", sub "60+ min · longest 1 h 40 m", footer "This week: 1.4 spells a day".
- Page 2: the last 7 days as small timelines, with the average spells per day.
- Page 3: accuracy: estimated from wrist movement; typing can look active and pushing a trolley can look still.
- Trends only: header right "Last 7 days", headline "Fewer than usual", sub "long still spells (60+ min)"; today's timeline stays as a picture labelled "Today so far", without counts or durations.

### 7.7 Menu (long-press Select)
"Trends only" (sub "Show trends, hide numbers"), "Pause insights" (sub "Data is still saved"), "Sync" (status only: "Last synced 2 h ago"; syncing happens automatically), "About" (these metrics and their limits).

### 7.8 States
- **Learning** (D-33): the qualifier says "learning your usual" and the value line says "N more days" / "N more nights". Resting HR shows its value after 3 valid nights, with the qualifier "range in N nights" until the usual range exists. The header's right side says "N days so far".
- **Insights paused** (D-27): home shows "Insights paused. Your data is still being saved." No reminder to resume.
- **Not synced for > 14 days**: a single quiet line in the menu ("Last synced 16 days ago"). No home-screen warning.
- **Saving (wakeup launch)**: "Saving today's data…", then exit.

### 7.9 First run
Check `health_service_metric_accessible()` for steps, sleep and HR. If health is unavailable: "Turn on Pebble Health in the Pebble app to use Joie de vivre." Then show the Learning state.

### 7.10 App Glance (D-34)
- **Steps and sleep are shown only when** learning is done, Trends only is off and insights are not paused: "≈7.4k steps · ≈7 h 15 m" (last 7 days; "sleep" is dropped so the line fits the 200 px launcher row).
- Learning: "Learning your usual".
- Insights paused: "Insights paused".
- Trends only: no second line (app name only).

## 8. Settings (phone page ⇄ watch)

| Setting | Default | Message key | Notes |
|---|---|---|---|
| Trends only | Off | `TrendsOnly` | Trends instead of measurements on every watch screen and the glance; exports unaffected |
| Pause insights | Off | `PauseInsights` | Hides metrics and the glance line; capture and sync continue |
| Steps target | Adaptive | `ZoneMode` | Adaptive or fixed. Help text explains adaptive with the 5,600-step example (§4.1) |
| Fixed zone low/high | 7,000 / 8,000 | `ZoneLow`, `ZoneHigh` | Only when fixed |
| Age group | Under 60 | `Age60` | Sets the reference band and the target cap |
| Hide individual nights | Off | `HideNights` | Sleep "morning lock" |
| Resting HR note | Off | `RhrNote` | Elevation note opt-in |
| Daily save & sync | On, 04:00 | `WakeOn`, `WakeMin` | Minutes after midnight |

Trends only and Pause insights can also be toggled in the watch menu; the watch sends the change to the phone on the next sync.

Phone-only items: storage status, last sync, last export, export buttons, "About these metrics".

**Phone page colours:** iOS-style grouped list; accent dark green `#0A7A3E` for buttons and switches (white text on it passes 4.5:1, which the watch's `#00AA55` would not).

## 9. Phone side (PebbleKit JS)

### 9.1 Storage (D-41, D-42)
- `meta`: JSON (schema version, watch info, algo version, cursors, `chars_stored`, `capacity_chars`, last sync, last export, export cursor, gap log).
- `settings`: JSON.
- `d:YYYY-MM-DD`: daily summary as JSON (decoded fields).
- `b:YYYY-MM-DD`: base64 sleep bitmap.
- `s:YYYY-MM`: JSON array of sessions.
- `m:YYYY-MM-DD:BB`: base64 of a 252-byte minute block (BB = 00–34).
- `idx`: sorted list of dates that have data.
- Always write with `setItem()` (Android persists property assignments only when JS stops).
- **Retention: forever** (user decision). `chars_stored` is tracked on every write. At ≥ 80% of `capacity_chars` (measured in S2) the settings page shows a warning. On a `setItem` exception: set `storage_full`, reply `ACK FULL` to minute blocks, show a banner. The only deletion is a manual "Clear minute data for months already exported", behind a confirmation.
- Estimated growth: ≈ 12 K characters per day of minute data plus ~0.6 K of derived data, so ≈ 4.6 M characters per year. Whether that fits depends on S2.

### 9.2 Settings page (D-43)
On `showConfiguration`, `settings_page.js` builds a self-contained HTML page (inline CSS/JS, no network), embeds the current settings, storage status and the export payload, and calls `Pebble.openURL('data:text/html;base64,…')`. **Save settings** returns the settings via `pebblejs://close#<json>`; `webviewclosed` stores them and sends `SETTINGS` to the watch.

### 9.3 Export (D-44, D-45, D-46)
- **Summary CSV** (`joie-de-vivre-summary-YYYYMMDD.csv`): one row per day, all time. Columns: `date, steps, worn_hours, zone_low, zone_high, in_zone, long_still_spells, longest_still_min, still_min, sleep_start, sleep_end, time_in_bed_min, estimated_sleep_min, nap_min, resting_hr_bpm, rhr_samples, sri_7d, utc_offset_min, flags`.
- **Full archive JSON** (`joie-de-vivre-export-YYYYMMDD[-partN].json`):

```json
{
  "format": "joie-de-vivre-export", "schema_version": 1,
  "exported_at": "2026-12-08T09:00:00+01:00",
  "app_version": "1.0.0", "algo_version": 1,
  "watch": { "platform": "emery", "firmware": "…" },
  "settings": { },
  "part": { "index": 1, "count": 3, "from": "2026-09-01", "to": "2026-11-30" },
  "gaps": [ { "from": "…", "to": "…", "reason": "watch_buffer_overflow" } ],
  "daily": [ { "date": "2026-11-30", "steps": 7412, "…": "…" } ],
  "sessions": [ { "type": "sleep", "start": "…", "end": "…" } ],
  "sleep_bitmaps": { "2026-11-30": "<base64, 180 bytes>" },
  "minutes": {
    "encoding": "jdv-minute-v1", "record_bytes": 6,
    "layout": ["steps:u8", "vmc:u16le", "hr_bpm:u8", "orientation:u8", "flags:u8"],
    "days": { "2026-11-30": "<base64, 8640 bytes, minute 0 = local midnight>" }
  }
}
```

- **Parts:** summary CSV, daily, sessions, bitmaps and gaps are always complete (small). Minute data is added month by month until the embed limit `MAX_EMBED` (from S1) is reached. If more remains, the page says "Part 1 of 3 · tap the settings gear again for part 2"; an export cursor tracks progress.
- **Saving the file, in order of preference** (the winning method is chosen by S1): `navigator.share({ files })` → `<a download>` with a Blob URL → for the CSV only, "Copy to clipboard" plus a text view. Export stays inside the settings page; there is no server upload (user decision).
- Exports contain **exact values** regardless of Trends only; rounding and trend wording are display-only.
- `tools/decode_export.py` decodes `minutes.days` into per-minute rows and serves as the format reference.

## 10. Spikes (run before building)

| ID | Question | Method | Blocks |
|---|---|---|---|
| **S1** | Can the settings page in the Core Pebble app save a file? On iPhone and Android: max `data:` URL size for `openURL`; `navigator.share({files})`; `<a download>` + Blob; `navigator.share({text})`; clipboard | Throwaway app with a test page of 0.1/1/2/5 MB | Export (D-44, D-45) |
| **S2** | `localStorage` capacity in PebbleKit JS (iOS JavaScriptCore, Android WebView) | Write 100 KB strings until an exception; record total characters | Storage warning (D-41) |
| **S3** | AppMessage max sizes and throughput on emery with the Core app | Log `app_message_*_size_maximum()`; time 200 KB of `MIN` blocks | Chunk size, wakeup time budget |
| **S4** | How far back does `health_service_get_minute_history()` return data on Time 2? | Request 30 days ago, 14, 7 … | Buffer sizes (D-07) |
| **S5** | HR samples per night on Time 2 (default sampling) | Count `heart_rate_bpm > 0` minutes in main sleep over 5 nights | RHR minimum-sample rule (D-18) |
| **S6** | `VMC_STILL` threshold | Log VMC while sitting, typing, standing, walking for 10 min each | Still minute definition (D-20) |
| **S7** | Wakeup launch behaviour: screen, backlight, vibration? Does JS start when the iOS app is backgrounded? Time to `ready` | Wakeup at night with logging | Default wakeup time (D-36) |
| **S8** | Persist limit and write speed on emery | `persist_get_max_size()`; time 35 × 256-B writes | Storage plan (§5) |
| **S9** | SRI band calibration | After ≥ 4 weeks of data, compare Pebble SRI with the expected population spread | SRI bands (D-17) |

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
| D-10 | Each run recomputes derived data for touched days plus the last 2 days | Claude | Sleep sessions arrive late; today is partial | — |
| D-11 | Derived records carry `algo_version` | Claude | Allows recomputation and honest exports when algorithms change | — |
| D-12 | "Last 7 days" = 7 complete days; today only as a partial value in details; valid day = ≥ 10 h worn | Claude | Weekly framing first (brief §6.2); the 10 h wear rule is standard in accelerometry | — |
| D-13 | Adaptive step zone: P60 of last 10 valid days, ±500, capped at 10k (8k for 60+); none before 3 valid days; fixed override. The settings page explains it in plain words with a worked example (5,600-step days → zone ≈ 5,500–6,500) | Claude (rule) / User (clearer explanation, v1.1) | Adams et al. 2017 RCT (brief §6.1); cap at the plateau of the dose-response (brief §3.1); autonomy via override; the zone nudges gently above your own typical day rather than towards 10k | Field experience |
| D-14 | Consistency shown as "X of 7 days in your zone"; no streaks | Claude | Broken streaks reduce engagement (Silverman & Barasch 2023; brief §6.3) | — |
| D-15 | Sleep sessions merged across gaps ≤ 60 min; main sleep = longest period ending that date; naps excluded from duration but included in SRI | Claude | Pebble splits nights into sessions; SRI is defined over all sleep | S9 |
| D-16 | Sleep duration as 7-night mean, rounded to 15 min, with time in bed beside it; band 7–9 h | Claude | AASM/SRS guideline; wrist overestimates sleep (brief §3.9) | — |
| D-17 | Regularity as SRI over 8 days (≥ 120 h valid pairs), shown as three bands from Windred 2024 quintiles (< 71.6 / 71.6–83.2 / ≥ 83.2) plus wake-time spread; SRI number not shown on watch | Claude (provisional) | Brief §3.10 recommends regularity as the main sleep-quality signal, in plain bands; Windred's thresholds come from a different sleep-detection method | S9 |
| D-18 | Nightly RHR = P10 of in-sleep HR samples (≥ 12); display = median of last 7 nights (≥ 3 valid); usual range = P10–P90 of previous 28 valid nights (≥ 14) | Claude (provisional) | Brief §3.5: a robust low percentile, not the single minimum; self-referenced range instead of population norms | S5 |
| D-19 | RHR elevation note opt-in, off by default: ≥ +5 bpm for 3 consecutive nights, neutral text only | Claude | Brief §3.5 (opt-in, neutral language); avoids health anxiety (brief §5.5) | — |
| D-20 | Still minute = awake, worn, 0 steps, VMC ≤ threshold; long spell ≥ 60 min with single-minute tolerance; shown as context, no goal | Claude (provisional) | Brief §3.4; tolerance avoids fidgeting breaking spells | S6 |
| D-21 | No calories, sleep stages, restful sleep, readiness, HR zones, cadence, MVPA or light views | Claude | Brief Low-value/Context tiers; v1 is core-only | v2 |
| D-22 | HRV (new in the API) not used in v1 | Claude | Not a core metric; evidence brief §0.1 needs an update first | Brief v1.2 |
| D-23 | Home shows last-7-days summaries; daily values only inside details | Claude | Brief §6.2, design rule 2 | — |
| D-24 | No scores, no pass/fail; no colour encodes good or bad (the single accent is used for every value alike; no red) | Claude | Brief §6 rules 3 and 7; nocebo evidence (Gavriloff 2018) | — |
| D-25 | Display rounding: steps to 100 ("≈7.4k"), sleep to 15 min, RHR to 1 bpm; "≈" on estimates | Claude | Brief §6.6 honest precision | — |
| D-26 | "Trends only" mode (replaces "Words only"): every watch screen shows trends instead of measurements. Home keeps the same header, drops the grey qualifier and shows the trend as the value; detail headlines become trend phrases; charts keep shapes and bands but lose number labels (clock times stay); the glance has no second line. Exports unaffected | User (name, home layout, sleep showing length + timing, trends on details, v1.1) / Claude (detail and chart rules) | Brief §6.7 qualitative mode; a trend is more useful than words describing a hidden number | — |
| D-27 | "Pause insights" (renamed from "Pause"): hides metrics and the glance line; capture and sync continue; no reminders to resume | User (name, v1.1) / Claude (behaviour) | Brief §6.7; the name says only the display changes | — |
| D-28 | "Hide individual nights" option for sleep, off by default | Claude | Brief §6.7 morning-lock idea; default off because the weekly chart is already the primary view | — |
| D-29 | No notifications or vibrations in v1 (sedentary nudges deferred) | Claude | Brief §6.5: notifications off by default; keeps v1 to metrics. The app also never vibrates during Quiet Time if nudges are added later | v2 |
| D-30 | Each detail ends with a "How accurate is this?" page | Claude | Brief §6.6 | — |
| D-31 | Light theme; system Gothic fonts; fresh green accent `GColorJaegerGreen` #00AA55 for data marks and the selected row, with black text on it (≈ 6.9:1; white would be ≈ 3:1); greys for bands; phone page uses darker #0A7A3E | User (green, v1.1) / Claude (shade, text colour) | Calm and legible on the MIP display; the mockup's Tweaks offer #55AA00 and #00AA00 as alternatives | Visual review on the device |
| D-32 | Up/Down/Select navigation; long-press Select for the menu; detail pages scroll | Claude | Standard Pebble interaction | — |
| D-33 | Explicit learning states with "N more days" | Claude | Honest about thresholds (D-13, D-17, D-18) instead of showing unstable numbers | — |
| D-34 | App Glance shows steps and sleep only when learning is done, Trends only is off and insights are not paused; otherwise "Learning your usual", "Insights paused", or nothing (Trends only). Set from C | User (rule, v1.1) / Claude (fallback texts) | Keeps numbers out of the launcher when the user chose not to see them; `appGlanceReload` from JS is unsupported | — |
| D-35 | Sync over AppMessage to PebbleKit JS | Claude | Datalogging cannot reach PebbleKit JS | — |
| D-36 | Sync on every app open plus one daily wakeup at a user-set time; default 04:00 | User (daily wakeup at a set time) / Claude (default time) | 04:00: phone usually nearby, watch not in use. Move to daytime if S7 shows the wakeup lights the screen or vibrates | S7 |
| D-37 | Wakeup run: save, sync if the phone's JS says `HELLO` within 15 s, exit within 60 s, reschedule the next wakeup | Claude | Keeps the interruption short | S3, S7 |
| D-38 | Phone-driven cursors, one message in flight, ACK after `setItem`, idempotent upserts, recent derived days always resent | Claude | Simple and loss-free given JS only runs while the app is open | S3 |
| D-39 | Unsynced minute data is kept up to 45 days on the watch; older is dropped and logged as a gap (synced and exported) | Claude | Bounded watch storage; gaps are recorded, not hidden | S8 |
| D-40 | Phone side = settings + export only; no charts or computation | User | — | v2 |
| D-41 | Phone keeps all data forever; warns at 80% of measured capacity; on quota errors stops minute sync and shows a banner; only manual clearing of already-exported months | User (forever + warn) / Claude (mechanics) | — | S2 |
| D-42 | `localStorage` layout with per-block minute keys, a date index and `setItem()` only | Claude | Idempotent upserts; works on iOS JavaScriptCore (no Blob/DOM) | S2 |
| D-43 | Settings page = generated self-contained HTML opened as a `data:` URL, not Clay | Claude | Works offline with no hosting; Clay cannot do export | S1 |
| D-44 | Export only from the settings page, no server upload; save via share(files) → download → copy, chosen by S1 | User (settings page only) / Claude (method chain) | — | S1 |
| D-45 | Two export formats: summary CSV (all days) and full archive JSON (schema v1, base64 binary minute data), split into monthly parts above the embed limit | Claude | CSV for spreadsheets, JSON for complete analysis; base64 binary keeps minute data ~4× smaller than CSV | S1 |
| D-46 | Exports contain exact values; rounding and trend wording are display-only | Claude | Exports are for analysis; honest precision applies to what the user sees daily | — |
| D-47 | No network access anywhere in v1 | Claude | Data stays on watch and phone until the user exports | — |
| D-48 | No dark mode in v1; add it once PebbleOS exposes a system dark mode to apps. Colours go through theme tokens (`theme.c`) so a dark theme is a token swap | User (v1.1) / Claude (tokens) | SDK 4.44's Preferences API has no theme or dark-mode query; a system dark mode exists only as a PebbleOS pull request | PebbleOS ships a system dark mode with an app API |
| D-49 | Trend vocabulary and thresholds (§4.7): usual = the 28 days before the last 7; steps ±10%, sleep length ±20 min, still time ±20% or ±0.3 spells/day; sleep trend combines length and timing ("Usual · consistent"); wake spread a little / somewhat / a lot at 30 and 60 min | User (sleep shows both, v1.1; "Usual duration" on the detail screen, v1.2) / Claude (provisional thresholds) | One shared vocabulary for the standard qualifiers, Trends only and the glance | After 4 weeks of real data |
| D-50 | Still-time home row: qualifier is the trend ("usual" / "fewer than usual" / "more than usual"), and the unit moves into the value ("1.4 spells a day") | User (trend qualifier, v1.1) / Claude (value wording) | All four qualifiers now describe the trend, not the metric; the value must then carry its own unit | — |

## 12. Open items (not blocking)

- Final app name (working name "Joie de vivre", D-04).
- Licence (AGPL-3.0 was considered for Grosso Modo).
- Recalibrate SRI bands (S9), `VMC_STILL` (S6), the RHR sample minimum (S5) and the trend thresholds (D-49) from real data.
- Dark mode when PebbleOS exposes it to apps (D-48).
- Update the evidence brief to v1.2 for the new HRV API (brief §0.2 trigger).

## 13. Milestones

| # | Deliverable | Done when |
|---|---|---|
| M0 | Spikes S1–S8 | Results recorded in this file; provisional decisions updated |
| M1 | `ingest`, `store`, `derive` (incl. trends) + host unit tests | Fixture days produce the expected daily summaries, SRI, RHR and trend words |
| M2 | Watch UI (home, four details, menu, states, Trends only) | Matches the mockup on the emery emulator |
| M3 | Sync + phone storage | 30 days of data sync loss-free; restart mid-sync resumes |
| M4 | Settings page | Settings round-trip to the watch, including toggles changed in the watch menu |
| M5 | Export | Both formats open in a spreadsheet / decode with `decode_export.py` |
| M6 | Wakeup + App Glance | Nightly save/sync runs for 7 nights without user action; glance follows D-34 in every state |
