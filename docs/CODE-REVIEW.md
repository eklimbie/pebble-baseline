# Code review: Joie de vivre (Phase 1, applied in Phase 2, verified in Phase 3)

> **Closed on 10 December 2026.** Phase 2 applied the findings and Phase 3 verified them (at the end of this file); DESIGN.md v1.16 holds the outcome. This file is history and is not kept up to date. Its DESIGN.md section numbers are those of v1.15: §10 and §10.1 are now [spikes.md](spikes.md), §11 is [decisions.md](decisions.md), and §12 and §13 are [STATUS.md](STATUS.md).

Review of every file in `src/c`, `src/pkjs`, `src/plugin`, `test/`, `tools/`, `package.json` and `wscript` against DESIGN.md v1.15, evidence brief §6 and design/UI-REVIEW.md. Date: 10 December 2026. Nothing in the repo was changed for this review except this file and the logs in `docs/code-review/`.

How to read it:
- Findings are numbered **F-01 … F-38** in order of severity, plus F-39 from cppcheck (§12). Each checklist item (§1–§13) defines its own findings once; other items refer to them by number.
- **Severity**: **Critical** = data loss, crash or privacy leak; **High** = wrong value shown, or a mismatch with DESIGN.md; **Medium** = robustness or performance; **Low** = readability or style.
- **Changes**: whether the proposed fix changes behaviour (anything you see on the watch or phone, a derived value, a trend word), a stored format (§5, §6, §9.1, §9.3), or a "User" decision (§11).
- What I need from you is at the end: [Decisions for you](#decisions-for-you).
- Phase 2 added an **As applied** note to each finding it fixed. The result is at the end: [Phase 3: verification and final report](#phase-3-verification-and-final-report).

---

## 0. Baseline

| | Result | Log |
|---|---|---|
| SDK | Pebble SDK 4.44 (app API 5.110), pebble-tool 5.3.3, emery only | — |
| `pebble clean && pebble build` | Exit 0, **0 warnings**. RAM footprint 58,449 B of 128 KB; 72,623 B left for the heap | [baseline-build.log](code-review/baseline-build.log) |
| Host tests (`make -C test`) | derive 166 checks, store 197, sync 14,551, pkjs 215, decode 18: **0 failures**. Sync packs at most 8,012 B per message and does at most 56 store lookups per message | [baseline-tests.log](code-review/baseline-tests.log) |
| Host C tests with UBSan | Same counts, 0 failures, no trap. Trap mode (`-fsanitize=undefined -fsanitize-trap=all`) needs no runtime library. **ASan cannot run here**: `make SAN=1` fails to link (libasan and libubsan are not installed) | [baseline-ubsan.log](code-review/baseline-ubsan.log) |
| Static analysis | `gcc 16.2.1 -fanalyzer` on the pure files (derive, text, store, sync_pack) with `-Wconversion -Wsign-conversion`: no analyzer warning, one sign-conversion warning (F-36). cppcheck and valgrind are not installed | [baseline-analyzer.log](code-review/baseline-analyzer.log) |
| `scripts/validate_project.py` (skill) | Passes. Its warnings are false positives: "derive.c has main()", "not a watchface", "missing `#include <pebble.h>`" in files that include it through their own header | [baseline-validate.log](code-review/baseline-validate.log) |
| Emulator (emery) | Home, the four details (4/4/2/3 pages at Large), the menu and About open with no error in the log. A test wakeup (cookie 2) ran: next 04:00 wakeup scheduled first, build and sync in under 1 s, "sent to phone". The settings page was not opened through `pebble emu-app-config` yet (Phase 3) | [baseline-emulator.log](code-review/baseline-emulator.log) |
| Heap | Measured with a debug copy (not in the repo) that logs each new low of `heap_bytes_free()`; see §2 | [baseline-heap.log](code-review/baseline-heap.log) |

**Milestones as built (§13):** M1 (store, derive, trends, host tests), M2 on the emulator, M3 built (sync protocol 2, phone storage), M4 (settings page, on the Time 2 with the iPhone), M5 (export through the plugin, `decode_export.py`), App Glance. Partly: M0 (S1, S2, S3, S8, S8b done; S7 done per §13.1; S4, S5 wait for history; S6 open), M2 device review, M3 restart mid-sync on the iPhone, M6 seven nights. What is not built is listed under [Gaps](#gaps-unimplemented-milestones-and-plan-steps).

**API check.** Every SDK call the review relies on was checked in the installed header `~/.local/share/pebble-sdk/SDKs/4.44/sdk-core/pebble/emery/include/pebble.h`:

| API | pebble.h | What matters here |
|---|---|---|
| `persist_read_data` | 3398 | Returns bytes read or `E_DOES_NOT_EXIST` |
| `persist_write_data` | 3429 | Returns bytes written, **or a negative `StatusCode`** (e.g. `E_OUT_OF_STORAGE` = −6, line 3324) |
| `persist_delete`, `persist_exists` | 3442, 3364 | |
| `persist_get_max_size` | 3370 | Exists; the code does not call it (F-23) |
| `PERSIST_DATA_MAX_LENGTH` | 3298 | 256 B per value |
| `heap_bytes_free` | 3256 | |
| `app_message_open`, `app_message_outbox_size_maximum` | 2541, 2698 | |
| `app_message_outbox_begin`, `…_send` | 2715, 2728 | |
| `dict_write_data`, `dict_write_end`, `dict_find` | 2023, 2079, 2276 | `dict_write_end` returns 0 on error |
| `time_start_of_today`, `time_ms`, `struct tm.tm_gmtoff` | 9490, 9484, 9426 | `tm_gmtoff` includes DST |
| `wakeup_schedule` | 3480 | `E_RANGE`, `E_INVALID_ARGUMENT`, `E_OUT_OF_RESOURCES`, `E_INTERNAL` (3475–3479) |
| `wakeup_cancel_all`, `wakeup_query`, `wakeup_get_launch_event`, `launch_reason` | 3487, 3506, 3495, 3546 | |
| `app_glance_reload`, `app_glance_add_slice` | 3707, 3693 | Reload **clears** existing slices even if the callback adds none (3703–3705) |
| `health_service_get_minute_history` | 1531 | May return fewer records; check `is_invalid` (1527–1530) |
| `health_service_activities_iterate`, `health_service_sum`, `health_service_metric_accessible` | 1281, 1095, 1314 | |
| `tap_recognizer_create`, `recognizer_destroy` | 5821, 5889 | `recognizer_destroy` frees an *un-owned* recognizer (5885–5888) |
| `window_attach_recognizer`, `window_detach_recognizer`, `window_set_touch_bridge_disabled` | 6015, 6020, 6027 | |
| `app_touch_navigation_enable`, `preferred_content_size`, `scroll_layer_set_paging` | 1045, 9367, 7486 | |

---

## 1. derive.c against §4

**Checked:** every rule of §4.1–§4.7 against `jdv_derive_day`, `jdv_apply_zone`, `jdv_sri`, `jdv_summarize` and the weekly series; nearest-rank percentiles; all thresholds; day boundaries and the UTC offset; sleep across midnight; division by zero; overflow; signed/unsigned mixing.

**Correct as specified:**
- Nearest-rank percentile: rank = ⌈p·n/100⌉ (`derive.c:66`, `derive.c:87`). Median of an even count rounds half up (`derive.c:92-96`).
- Zone: P60 of the last 10 valid, complete days, cap 10,000 / 8,000, ±500, rounded to 100, none below 3 days, fixed override (`derive.c:305-332`).
- Windows (D-51): steps and still time use today−7…today−1 with the usual window today−35…today−8; sleep and RHR use today−6…today with today−34…today−7 (`derive.c:380-532`). 28 days each, as §4 says.
- Sleep: merge gap ≤ 3,600 s, period on its wake date, main = longest, naps summed (`derive.c:150-245`). RHR = P10 of HR samples from worn minutes in the main period, ≥ 12 samples, including minutes from the previous day (`derive.c:226-242`).
- Still spells: one fidget minute (< 10 steps) tolerated and counted in the length (D-55); two in a row, ≥ 10 steps, sleep or unworn ends it (`derive.c:274-290`).
- Trend rules: steps ±10 %, sleep ±20 min, RHR against P10–P90, still time max(20 %, 0.3) (`derive.c:355-359`, `408`, `460`, `491-492`, `530-531`). Elevation note: each of the last 3 nights ≥ baseline median + 5 (`derive.c:494-505`).
- **One table:** every trend threshold lives in `jdv_t` (`derive.c:10-36`), as §4.7 asks. Exceptions are listed in F-29.
- No division by zero in derive.c: every divisor is guarded by a minimum count (`valid ≥ 4`, `uval ≥ 14`, `nights ≥ 4`, `sdays ≥ 4`, `pairs ≥ 7,200`).
- No overflow: the largest products are `200 × agree` ≤ 2,016,000 (`derive.c:349`) and the spread sum ≤ 7 × (7 × 1,440)² ≈ 7.1 × 10⁸ < 2³² (`derive.c:427-436`, the comment is right).

### F-03 · High · Bands and trend words are decided on rounded values
- **Where:** SRI is rounded to an integer when it is stored (`derive.c:349`, `sri_7d` is an `int8_t`), and the band is taken from that integer (`derive.c:446-448`). Still time compares the mean rounded to 0.1 spells (`derive.c:520`, `529-531`).
- **Evidence:** `sri_7d × 10 ≥ 716` holds for every stored 72 and up, i.e. any exact SRI ≥ 71.5; `≥ 832` needs a stored 84, i.e. exact ≥ 83.5. So the effective band edges are **71.5 and 83.5**, not 71.6 and 83.2 (§4.4, D-17). An exact SRI of 83.3 shows "fairly consistent" where §4.4 says "very consistent". For still time, an exact weekly mean of 1.34 against a baseline of 1.0 rounds to 1.3 and reads "usual"; §4.7 (exact 1.34 > 1.3) says "more than usual".
- **Fix, option A (code):** keep the stored records as they are; compute the SRI band at build time from the exact agreement count (`jdv_sri` already has `agree` and `pairs`) for today and yesterday (always re-derived) and keep it in `JdvModel`; compare the still-time means with integer cross-multiplication instead of the rounded mean.
- **Fix, option B (spec):** amend §4.4 and §4.7 to say the bands and words apply to the values as stored and shown (SRI as an integer: ≥ 72 fairly, ≥ 84 very; still time at 0.1 spells). D-17 and D-49 are "Claude (provisional)" and are to be recalibrated after S9 anyway.
- **Recommendation:** B. The difference is far below what Pebble's sleep detection can resolve, and B keeps the word consistent with the number the user sees.
- **Changes:** A changes the shown band and word at the edges (no stored format; `algo_version` stays 1 because `sri_7d` is unchanged). B changes DESIGN.md only.

### F-04 · High · Wake-time spread is floored before it is rounded to 5 minutes
- **Where:** `derive.c:436-438`: `isqrt(ss / n³)` floors twice (integer division, then the integer square root), then `round_to(…, 5)`.
- **Evidence:** a standard deviation of 32.6 min becomes 32, then "±30 min" and "a little" (≤ 30). §4.4 says "rounded to 5 min": ±35 and "somewhat". Wrong for any SD within 1 min below a 2.5-min boundary (27.5–28, 32.5–33, …).
- **Fix:** round from the exact value: compare the variance with the squares of the midpoints (2.5, 7.5, 12.5 … min) in 64-bit integers, instead of rounding a floored square root. Pinned by a new fixture (§11).
- **Changes:** the shown spread and its word, in those edge cases. Not stored, so `algo_version` stays 1.
- **As applied (F-04 commit):** `jdv_summarize` finds the number of 5-minute steps from the exact variance. It adds a step while 4·ss ≥ ((2k + 1)·5)²·n³, all in whole numbers, so halves still round up. `isqrt` is gone. Fixture 2 now expects 30 for SD 27.60 (it was 25) and 35, "somewhat", for SD 32.60 (it was 30, "a little"). New cases: 27.42 → 25, 32.41 → 30, 32.54 → 35, 2.37 → 0, and exactly 2.5 (four nights) → 5. HEAD's code fails exactly the changed cases. On 199,939 random weeks of 4 to 7 nights, the result matches rounding done in floating point. The demo week still shows ±35 min. `algo_version` stays 1: the spread is not stored, and the exports do not include it.

### F-05 · High · Still minutes exclude sleep sessions, §4.6 says sleep periods
- **Where:** a minute is "sleep" if the session bitmap says so (`derive.c:196-202`, `265`); the merged periods (`derive.c:206`) are not used for still time.
- **Evidence:** §4.6: "Still minute = awake (outside all sleep periods)"; §4.2 defines periods as sessions merged across gaps ≤ 60 min. A night split into two sessions with a 40-minute gap counts those 40 minutes as still time (and a 60-minute gap can count as a long still spell). The valid-day rule (`derive.c:269`, "worn minutes outside sleep") uses the same bitmap.
- **Fix, option A (code):** mark the gaps inside the main and nap periods as sleep for still time and wear (the timeline can keep showing sessions). Stored `still_minutes`, `long_still_spells`, `longest_spell_min` and possibly `valid_day` change, so **`algo_version` should become 2** (D-11). Only the last 8 days are re-derived (`model.c:225`); older records keep version 1, and their minutes are gone after 45 days, so they cannot be re-derived.
- **Fix, option B (spec):** amend §4.6 and D-20 to "outside all sleep sessions". D-20 is "Claude (provisional)", to be recalibrated at S6.
- **Recommendation:** decide at S6 with real data; until then B, which changes nothing stored. If you prefer the usual accelerometry rule (the whole sleep window is excluded from sedentary time), A, with `algo_version` 2.
- **Changes:** A: derived values and stored records; B: DESIGN.md only.
- **As applied (F-05 commit), option A:** `jdv_derive_day` marks every minute of a sleep period as asleep. A period is sessions merged across gaps of up to 60 min (§4.2). The session bitmap is added for sessions past the cap. Asleep minutes are not still time, do not count toward the 10 h of a valid day, and show as asleep on the timeline. The stored sleep bitmap stays session by session, so SRI does not change. `JDV_ALGO_VERSION` is 2. Fixture 4 now expects 0 still minutes for the 40- and 60-minute gaps, and a valid day only at 600 worn awake minutes outside the period. New checks: a 61-minute gap stays awake (two periods), and the session bitmap leaves the gap out. On the emulator, a fresh demo build changes only the still minutes of nights with a gap: 12-06 went from 409 to 390, and today lost 18. Installed over a version-1 store, the build re-derives the last 8 days as version 2, with the same values as a fresh build. Older records stay version 1 on the watch and the phone, as above. Two things this leaves, for your decision: (1) the exports do not say which days are version 1: the CSV and the archive's `daily` have no per-day version, and the archive header gives the watch's current one; (2) the phone keeps its version-1 records of the six days before yesterday, because sync sends from its cursor (yesterday, D-65). For about five weeks the still-time baseline mixes both versions.
- **Your decisions on those two (10 December):** (1) add the version: the CSV and the archive's `daily` get an `algo_version` column, last, from each day's own record (`export.js`, DESIGN §9.3). (2) Leave the phone's six days as they are; the new column shows which they are.

### F-08 · High · 24-hour days: DST days are off by an hour (known, §12)
- **Where:** day starts are `today_start − n × 86,400` in `model.c:122-125`, `source_demo.c:31-33`, `sync_pack.c:140`, `menu.c:121-123`, `wake.c:35-38`; a day is always 86,400 s long (`derive.c:189`). The UTC offset of *today* is stored in every day derived in a build (`model.c:620`, `653`, `184`), not that day's own offset (D-09).
- **Evidence:** on the days before a DST change every boundary is an hour off, the SRI pairs do not skip the duplicated or missing hour (§4.4), and the wakeup fires an hour off on the night of the change. Next change: 28 March 2027.
- **Fix:** §13.1 step 5 (local midnights from `mktime`, a test per case). That is planned work, not a fix inside this review: listed under Gaps. F-30 prepares it.
- **Changes:** derived values on DST days, hence **`algo_version` 2** when it is built; a decision for step 5.

### F-25 · Low · Sleep start truncates toward zero before midnight
- **Where:** `derive.c:221-222`: `(start − day_start) / 60` with a negative numerator rounds toward zero (−29.5 → −29), where the minute is −30.
- **Evidence:** only matters for a session that does not start on a whole minute; HealthService and the demo source give whole minutes, so no stored value changes today.
- **Fix:** floor division in a small helper, and a fixture that pins it.
- **Changes:** none expected (verified by the fixtures before and after).
- **As applied (group 8):** `floor_div` in `derive.c` gives both `sleep_start` and `sleep_end`. Fixture 3's start 30 s after a whole minute now gives −90 (it was −89). Sources give whole minutes, so no stored value changes: a fresh 100-day demo build gives the same lines as HEAD.

### F-26 · Low · Silent caps in sleep periods and the zone window
- **Where:** `sleep_periods` keeps at most 24 sleep sessions and 16 periods and drops the rest without a trace (`derive.c:143-175`); `jdv_apply_zone` collects into `int32_t s[16]` and relies on `zone_days` (10) ≤ 16 (`derive.c:316-318`).
- **Fix:** bound the zone loop by the array's size as well as by `zone_days`, and log when a sleep cap is reached. No change with real data (24 sleep sessions in two days does not happen).
- **Changes:** none.
- **As applied (group 8):** `jdv_derive_day` now returns how many sleep sessions or periods the caps left out. `build_day` logs `derive: N sleep sessions over the cap left out`, with no date and no health values (F-02). Fixture 10 checks both caps and that a real night leaves nothing out. The zone loop also stops at the size of its array.

### F-29 · Low · Numbers that live outside the threshold table
- **Where:** P10 of night HR (`derive.c:240`), P10–P90 of the usual range (`derive.c:488-489`), zone rounding to 100 (`derive.c:327-328`), spread rounding to 5 (`derive.c:438`); texts that repeat a threshold: "Your zone: after 3 full days" (`text.c:291`, = `zone_min_days`), the RHR note's "3 nights" (`pages.c:34-36`, = `rhr_elev_nights`).
- **Fix:** move the numbers into `jdv_t` and build the two texts from them. The output stays byte for byte the same (pinned by `test_text`).
- **Changes:** none.
- **As applied (group 8):** new fields in `jdv_t`: `rhr_pct` (10), `range_lo_pct` (10), `range_hi_pct` (90), `zone_step` (100, also the lowest zone bound) and `spread_step_min` (5). The zone footer is formatted from `zone_min_days`. The note comes from the new `jdv_fmt_rhr_note`, into a 112-byte buffer in `pages.c`. `test_text` now pins both texts. On the emulator, the note (forced on in a scratch copy) wraps as before.

Day index arithmetic, sessions across midnight and the minute index are bounded everywhere I looked (`derive.c:199-201`, `229-236`, `load_prev` guards day 0 at `model.c:135`). The 32-bit `time_t` (`-Dtime_t=long`) ends in 2038; nothing to do now.

---

## 2. Memory

**Checked:** every `*_create`/`*_destroy` pair in `src/c/ui`, every `malloc`/`calloc`/`free`, stack frames, and the heap during a normal launch, a wakeup run and a 100-day demo backfill with the menu open.

**Heap, measured on the emulator** (debug copy with `heap_bytes_free()` logged at each new low; [baseline-heap.log](code-review/baseline-heap.log)):

| Point | Free heap |
|---|---|
| At launch | 72,263 B |
| After `g_model` (≈ 15 KB) | 57,312 B |
| After AppMessage (8,200 B outbox) and home | 47,968 B |
| After the builder (`Builder` ≈ 3.3 KB, two minute days 8.6 KB each, SRI ring 2.9 KB) | 24,356 B |
| After the watch source's buffer (2.9 KB) | 21,472 B |
| Lowest during a normal build | 19,500 B |
| Lowest during a 100-day demo backfill with the menu open | **18,376 B** |

The OS reports at exit: 52,756 B used at the peak of a normal launch, 52,124 B for a wakeup run, 53,824 B for the demo backfill, of a 72,200–72,616 B heap. About 18 KB stays free at the worst point. The 8 KB sync buffer is allocated only after the builder is freed (`model.c:504-508`), so the two never coexist.

**Stack** (measured with `-fstack-usage` and the SDK's own flags): the largest frames are `jdv_derive_day` 824 B, `jdv_percentile_u8` 528 B (its `uint16_t hist[256]`, `derive.c:63`), `paginate_accuracy` 480 B, `accuracy_draw` 456 B, `jdv_summarize` 424 B. The deepest data path (build tick → derive → percentile) is ≈ 1.6 KB. The 2,880-byte HR buffer is already `static` (`derive.c:227`). No change proposed.

**Create/destroy:** every window destroys its layers in `unload` (`about.c:32-36`, `detail.c:86-92`, `menu.c:242-247`, `saving.c:66-71`); home's window is destroyed in `home_destroy` at exit (`home.c:277-280`). The builder and the sync buffer are freed on every path (`model.c:462-477`, `sync.c:52-64`, `sync.c:335-340`, `sync.c:342-352`).

### F-13 · Medium · Two allocations are not checked
- **Where:** `g_model = calloc(…)` (`model.c:682-684`), then used without a check (`model.c:614-615`, `main.c:58`, `main.c:88`); the demo's `s_all = malloc(…)` (`source_demo.c:69`), written through in `add()` (`source_demo.c:41`).
- **Evidence:** 57 KB are free when `g_model` is allocated, so it cannot fail today; the demo buffer is about 3 KB for a 100-day backfill (3 sessions of 10 B per night). Either one failing is a NULL write, a crash.
- **Fix:** check both; for `g_model`, log and exit cleanly (no window); for the demo, skip sessions when `s_all` is NULL. The other allocations are checked (`model.c:643-666`, `sync.c:191-198`, `source_watch.c:46`).
- **Changes:** none.
- **As applied (group 3):** before it returns, `init` still schedules the daily wakeup. Otherwise a wakeup run that failed here would leave none (D-37). `deinit` then returns at once. On the emulator, a copy forced to fail exited to the watch face with 0 B still allocated.

### F-19 · Low · Home's tap recognizer is never freed (88 B at every exit)
- **Where:** `home.c:247`: `window_attach_recognizer(w, tap_recognizer_create(on_tap, NULL)); // the window owns it`.
- **Evidence:** the OS reports "Still allocated <88B>" at every exit of a launch that showed home ([baseline-heap.log](code-review/baseline-heap.log) lines 1, 58, 162). The header's example says the window owns an attached recognizer (`pebble.h:5765`), but the measured leak says it does not free it. In a scratch copy, keeping the pointer and calling `window_detach_recognizer` + `recognizer_destroy` in `unload` brought it to 0 B (lines 218 and 325), with no error.
- **Fix:** that change (3 lines). On the watch: a spike, below.
- **Changes:** none.

### F-32 · Low · The paused and health-off screens measure their text on every redraw
- **Where:** `draw_centered_message` runs two `ui_height` and two `ui_balanced_w` (a binary search of text measurements) per frame (`home.c:127-136`).
- **Fix:** measure once per mode, as `saving.c:57-60` does at load. These screens rarely redraw, so this is tidiness, not speed.
- **Changes:** none.

---

## 3. Persistent storage

**Checked:** every persist key and value size; every read and write and what happens to its return code; missing, short, older and corrupt values; unnecessary rewrites.

- **Sizes:** all values fit 256 B: a minute block 252 B, a DAY group 256 B, a bitmap 180 B, a session block 250 B, the state 46 B (`store.h:115-132`), settings 18 B, the last wakeup 8 B.
- **Missing and older values:** a short state (28 or 32 B) still reads (`store.c:256-266`); a short settings value keeps the defaults for the new fields (`model.c:32-40`); DAY slots check `algo_version ≠ 0` and the day (`store.c:146-149`); minute blocks and bitmaps must read their exact size (`store.c:78`, `242-243`).
- **Rewrites:** writes are skipped when the bytes are unchanged (`store.c:22-29`, D-61, D-100). The state is written every build, by design (D-100).

### F-01 · Critical · Failed persist writes are ignored, and the ingest cursor moves past them
- **Where:** `jdv_persist_write` returns `persist_write_data`'s result (`store_pebble.c:14-19`), and every caller drops it: minute blocks (`store.c:27`, `60`), sessions (`store.c:101`, `104-105`), DAY groups (`store.c:169`, `171`, `173`), bitmaps (`store.c:212-213`, `219-220`), the state (`store.c:270`). The day is still noted as stored (`store.c:64`, `109`, `165`, `215`, `221`). Then `finish()` advances the ingest cursor `min_end` to the newest minute read (`model.c:521`), and the next launch reads HealthService only from an hour before it (`model.c:397`, D-100).
- **Evidence:** `persist_write_data` returns a negative `StatusCode` on failure, e.g. `E_OUT_OF_STORAGE` (`pebble.h:3324`, `3429`). If a minute block's write fails, those minutes are never read from HealthService again: lost for good, with nothing in the log. §5's worst case (≈ 435 KB) is below 1 MB, so this needs an unexpected condition (a full store, a flash error), but nothing would tell.
- **Fix:** `store_put_*` report failures; `build_day` remembers the start of the earliest minute block that failed; `finish()` caps `min_end` there, so the next launch reads those minutes again (D-58 already reads from the cursor); one `APP_LOG` error line per build with the count and code. A test in `test_store.c` with a fake store that fails after N writes.
- **Changes:** none while writes succeed. No format change.
- **As applied (group 2), two differences from the fix above:**
  1. *Whole days, every kind.* Every store write goes through one checked helper (`store.c`, `write_value`), which counts failures and keeps the last result. `build_day` compares that count before and after a day's writes: minutes, sessions and bitmaps. `finish()` does the same for the DAY groups, which marks `derive_from`. The first day marked (`g_model->redo_day`) moves `min_end` back to that day's start. The day's hashes are dropped too: otherwise the next build would trust them and skip sessions or bitmaps that were never stored. Going back to the day's start, not the block's, costs a few more writes, and only after a failure.
  2. *The sync cursor is held at that day* (`JdvSyncIter.hold`, `jdv_sync_cursor`). Sync sends no minute block at or after `min_end` (`store.c:248`). Without the hold, the DONE cursor (yesterday) would pass a failed day older than yesterday, and its minutes would never reach the phone. The hold is set only when a write failed, so a normal sync is unchanged. The `Cursor` field and protocol 2 stay as they are.
  
  Failed writes no longer count in "minute values written". Tested by fixture 11 (`test_store.c`, `test_failed_writes`) and `test_hold` (`test_sync.c`). On the emulator, a debug copy that failed today's minute writes logged `store: 1 writes failed (last -6); next build reads from day 2535`. The real build's next launch then wrote all 26 of today's blocks again, with identical day lines. A fresh 100-day demo build matches [demo-build-before.log](code-review/demo-build-before.log) line for line.

### F-17 · Low · Settings read from persist are only partly checked, and a failed save is silent
- **Where:** `settings_load` checks version, source and wake minute (`model.c:35-37`), not the zone; the booleans are read as raw bytes. `settings_save` drops the result (`model.c:42-44`).
- **Evidence:** the phone path checks the zone (1,000 ≤ low < high ≤ 30,000, `sync_pack.c:29-31`); a corrupt stored value would show a zone like "0–0" or a reversed one. A failed save makes a toggle revert at the next launch.
- **Fix:** the same zone check as `jdv_settings_unpack` (keep the default zone if it fails), `!!` on the booleans, log a failed save.
- **Changes:** none for valid stored settings.

### F-24 · Low · Two structs are stored as raw C structs without a size check
- **Where:** `JdvSettings` (`model.h:20-33`) is written with `sizeof` (`model.c:43`); its layout comes from the compiler's padding (18 B now); only one offset is asserted (`model.c:13`). `LastRun` (`wake.c:11-16`, 8 B) has no assert.
- **Fix:** `_Static_assert` on both sizes and on each field's offset, so a future edit cannot shift stored bytes unnoticed. `JdvStoreState` is already `packed` (`store.h:115`).
- **Changes:** none (the asserts pin today's layout).

Also see **F-09** (a cursor in the future) under §8.

---

## 4. Untrusted input

**Checked on the watch:** each AppMessage tuple's type and length, `Cmd`, `Seq`, `Cursor`, `Status`, and `SETTINGS` data. **On the phone:** each watch message, the `pebblejs://close#` answer, `configmessage`, and values read back from `localStorage`.

Correct: `SETTINGS` checks the tuple type, length and every range before applying (`sync.c:81-102`, `sync_pack.c:21-35`); an `ACK` must match the `Seq` in flight (`sync.c:237`); the page's answer is parsed in `try/catch` (`index.js:333-340`) and every setting is type-checked and clamped (`index.js:135-147`).

### F-10 · Medium · On the phone, any exception while storing sets `storage_full` for good; stored JSON is not shape-checked
- **Where:** the `catch` in `onMessage` sets `meta.storage_full = true` for every exception (`index.js:448-453`), and from then on every minute block is answered `FULL` (`index.js:433`); nothing ever clears it. `readJSON` returns whatever parses (`index.js:67-74`): `meta`, `idx`, `settings`, `export`, `midx` are used without a type check (`index.js:76-79`, `150`, `207`, `210`).
- **Evidence:** a programming error or a corrupt index (say `midx` stored as an object: `list.push` throws in `addMinuteDates`, `index.js:222-228`) is treated as "storage full": minutes stop syncing on that phone for good, the watch keeps them only 45 days (§5), then prunes them. §9.1 means a failed `setItem`.
- **Fix (a), no behaviour change:** check the shape of each value read back (array, object, number) and fall back to the default when it is wrong, with a log line.
- **Fix (b), behaviour change:** set `storage_full` only when `setItem` itself threw (mark it in `put`); other errors answer `ERROR`, so the watch retries, then stops, and the cursor stays (§6). Which exception iOS throws when full is unknown: spike S16.
- **Changes:** (a) none; (b) the phone's answer to a non-storage error. Your decision for (b).
- **As applied (group 5), (a) only; (b) waits for spike S16:** every value read back at start-up is checked: `meta` field by field, `idx` and `midx` as lists of dates, `settings`, and `export` field by field. A wrong value takes its default, with a log line. A missing field is filled in silently (a stored `meta` from before a field existed used to give `NaN`). One addition: a damaged `idx` also sets the cursor to 0. The next sync then brings back every day the watch still has, instead of an index of only the newest days. A damaged `midx` is found again from `idx` by the code that already existed. Tested in fixture 13 (`test_pkjs.js`). On the old script the same damaged storage made every minute block fail and set `storage_full`.

### F-11 · Medium · On the phone, record lengths in `SES`, `MIN` and `META` are not checked
- **Where:** `storeSessions` trusts `count` (`index.js:375-384`); `storeMinutes` trusts `block` and `minutes` (`index.js:386-396`); `META` reads 25 bytes without checking the length (`index.js:410-412`).
- **Evidence:** a short or garbled message stores `NaN` or `undefined` values (reading past the array gives `undefined`), is acknowledged `OK`, and the watch's cursor moves on.
- **Fix:** check that each record fits (`i + 3 + 10·count ≤ length`; `block ≤ 34`, `minutes ≤ 42`, `i + 4 + 6·minutes ≤ length`; `META` ≥ 25 B) and answer `ERROR` otherwise. Cases added to `test_pkjs.js`.
- **Changes:** none for well-formed messages.
- **As applied (group 5):** one check before anything is stored (`wellFormed`, `index.js`), so a refused message leaves nothing half-stored. Two checks are stricter than the fix above:
  - a block must hold exactly its length (42 minutes, 12 in block 34), because the export puts the blocks together assuming that;
  - a session block holds at most 50 sessions.
  
  DAY and BMP data must be whole records too (they were silently cut), and `Data` must be a byte array.

### F-12 · Medium · Building the settings page has no `try/catch`
- **Where:** `index.js:473-475`: `Pebble.openURL(pageUrl(Date.now()))`.
- **Evidence:** `pageUrl` reads every stored day to build the summary CSV and the archive (`index.js:297-330`). If anything in it throws (a corrupt record, a bug in `export.js`), `openURL` is never called: the settings gear does nothing, so neither the settings nor the export can be reached.
- **Fix:** `try/catch`; on an error, log it and open the page without the export files, as `pageUrl` already does for a page that would be too big (`index.js:322-328`).
- **Changes:** none unless building the page throws.
- **As applied (group 5):** `plainPageUrl` builds the page with the settings and the day count, without the files. Its Export section then says "Nothing to export yet.", the page's sentence for no files. A sentence of its own would be a text change, so that was left to you. *Your decision in Phase 3: a sentence of its own, "The export could not be prepared. Your data is still on this phone." (`export_failed` in the page state; tested in `test_pkjs.js`).* Tested with a session record whose start is not a number: the old script threw a RangeError in `showConfiguration`, so the gear did nothing.

### F-15 · Medium · A cursor from the phone beyond today shortens the retention of unsynced minutes
- **Where:** the `META` ack's cursor is only clamped below (`sync.c:250`); `jdv_sync_begin` clamps it to today (`sync_pack.c:55`), and `DONE` then saves `synced_day` = yesterday (`sync_pack.c:202-205`, `sync.c:259`). Minutes before `synced_day` are pruned after 14 days instead of 45 (`store.c:291-295`).
- **Evidence:** a phone that sends a wrong cursor (a bug, or data restored from another watch) makes the watch believe the phone has minutes it never received; they go after 14 days.
- **Fix:** a cursor after today is treated as 0 (send everything) and logged.
- **Changes:** none with a correct phone script.
- **As applied (group 4):** in `sync.c` (with the log line) and in `jdv_sync_begin`, which used to clamp such a cursor to today. One existing test pinned the old rule ("a cursor past today (clock went back) sends today"). It now expects everything (fixture 12, `test_bad_input`). Travel cannot trigger this: the cursor is yesterday, and a time-zone change moves the date back by one day at most. So only a clock fix of more than a day, a phone bug or restored data sends everything again.

### F-22 · Low · Tuple types are not checked, and an `ACK` without `Status` counts as OK
- **Where:** `tuple_int` reads any tuple of length 1, 2 or 4 as an integer, whatever its type (`sync.c:104-113`); a missing `Status` defaults to `JDV_ACK_OK` (`sync.c:305`).
- **Fix:** accept only `TUPLE_INT`/`TUPLE_UINT`; a missing `Status` counts as an error (retried).
- **Changes:** none with the phone script as built (it always sends `Status`).

### F-33 · Low · Settings read from `localStorage` go into the page's HTML unchecked
- **Where:** `settings` is read back as stored (`index.js:150`) and its numbers are put into attribute values without escaping (`settings_page.js:449`, `451`, `464`).
- **Evidence:** only a corrupt or tampered `localStorage` could inject markup. Everything else on the page is escaped (§5).
- **Fix:** run `cleanSettings` on the values read at start-up.
- **Changes:** none for valid stored settings.

### F-34 · Low · Unknown commands get `ACK OK`; the `DONE` cursor is stored unchecked
- **Where:** a command that is none of `DAY`/`BMP`/`SES`/`MIN`/`DONE` falls through to `ACK OK` (`index.js:427-447`); `meta.sync_day = p.Cursor` takes any value (`index.js:436`).
- **Fix:** `ERROR` for unknown commands; store the cursor only if it is a whole number ≥ 0.
- **Changes:** none (the watch and the phone script ship in the same pbw).
- **As applied (group 5):** a `DONE` without a valid cursor is also answered `ERROR`, not `OK`. Then neither side records a finished sync: the watch keeps its cursor too and retries.

### F-35 · Low · Export bookkeeping trusts the page's fields
- **Where:** `noteSaved` checks `index` but not `from`, `to`, `next` or `count` (`index.js:250-282`); the plugin's stored folder record is used without a type check (`src/plugin/main.js:72`).
- **Fix:** type checks (strings in `YYYY-MM-DD`, whole numbers), default otherwise.
- **Changes:** none.

The watch's persist values are covered in §3 (F-17, F-24) and §8 (F-09).

---

## 5. Settings page escaping

**Checked:** every value inserted into the page's HTML text, attributes and inline scripts in `settings_page.js`, and every resource the page could load.

- Text is escaped with `esc()` (`settings_page.js:16-20`, used at `379`, `381`); other inserted values are numbers or fixed strings from the script.
- The CSV, the archive and the page's configuration go into `<script>` elements with every `<` written as `\u003c` (`settings_page.js:476-479`, `484`), so no `</script>` can end them early. The CSV and archive are in `type="application/json"` blocks read with `JSON.parse`. The configuration is evaluated as script; it holds only numbers, booleans, generated file names and dates, so U+2028 cannot occur in it.
- Messages to the user are set with `textContent` (`settings_page.js:238`, `287`, `349` via `status()`).
- **No external resources:** no `src=`, `href=`, `url(`, `@import`, `<link>`; the page is a `data:` URL (`settings_page.js:489-491`). `return_to` (`settings_page.js:189-190`) only exists for the emulator's query string; a `data:` URL has none on the phone.

Finding: **F-33** (§4). Nothing else.

---

## 6. Privacy

**Checked:** searched `src/` for `XMLHttpRequest`, `fetch(`, `http://`, `https://`, `WebSocket`, `sendBeacon`, `openURL`/`openUrl`, `navigator.*`; read every `console.log` and `APP_LOG`.

- **No network:** none of those appear in `src/pkjs`, `src/plugin/main.js` or the generated `plugin.js`. The only `openURL` opens the page's `data:` URL (`index.js:474`). The page uses `navigator.share` and `navigator.clipboard` only when you tap an export button (`settings_page.js:199`, `217-229`), which is the user-started export D-44 and D-86 allow.
- **Phone logs:** the 15 `console.log` calls print counts, sizes and states, never a health value.

### F-02 · High · Health values go to `APP_LOG` with no debug switch
- **Where:** `model_log` prints, per day for the last 8 days, steps, worn minutes, sleep times and minutes, RHR and samples, still spells, and the wear check; then the weekly summary (steps mean, zone, sleep, SRI, spread, RHR, range, spells) (`model.c:560-588`), after every build (`model.c:507`, `555`). The checklist asks for none outside a debug flag.
- **Evidence:** on the watch these lines reach a phone whenever a log connection is open (`pebble logs`, the developer connection). Whether PebbleOS also keeps them in its own logs that leave the watch (a support bundle) is unknown: spike S13. If it does, this is **Critical**. They are also in use: §13.1 step 1 and §12 (the wear definition, S5) ask you to send these lines.
- **Fix:** one compile-time switch, `JDV_LOG_HEALTH`, in one header, wrapping `model_log` and the wear-check counters (`model.c:195-213`, `model.h:43-45`). **On** by default while the prototype collects data for S5 and the wear rule; **off** for a release (§13.1 step 7). Debug-only logging, not a feature.
- **Changes:** none while the switch is on. You choose the default.
- **As applied (group 7), default off as you decided:** `JDV_LOG_HEALTH` is defined as 0 in `model.h`, after `JDV_TIMELINE_DAYS`. With 0, `model_log` writes only its "built N days" line, which holds no health values (count, source, time, free heap). The per-day lines, the wear check and its counters (`dbg_hr`, `dbg_zero`, `dbg_zero_run`), and the summary lines are left out of the build. For S5 and the wear check, set it to 1 in your own build. Its `#define` sits inside `#ifndef`, so a compiler flag can also set it. Checked on the emulator. Off: no health lines, and 884 B less RAM (59,125 B against 60,001 B). On: a fresh 100-day demo build gives the same lines as HEAD. Only today's line differs, by the minutes between runs, because the demo source fills today up to the current minute (`source_demo.c:39-41`). That also explains why today's line in `code-review/demo-build-before.log` differs from a later run.

---

## 7. Sync robustness

**Checked:** one message in flight, the cursor only on `ACK`, bounded retries, timers cancelled, resume, `FULL`, message size, against §6 and the protocol tests.

- **One in flight:** the next message is packed only in `on_ack` (`sync.c:236-283`); a late or foreign ack is ignored by `Seq` (`sync.c:237`); `Seq` is never reset (`sync.c:32`).
- **Cursor:** the watch saves `synced_day` only on the `DONE` ack (`sync.c:258-262`); the phone saves its cursor only on `DONE` (`index.js:435-438`). A restart mid-sync resends from the old cursor; every phone write is an upsert (§6).
- **Retries:** 3 after 0.5, 1 and 2 s, then `FAILED` (`sync.c:122-131`); a 10 s ack timeout (`sync.c:11`, `149`). All timers go through one handle and are cancelled in `end`, `sync_deinit` and `sync_build_started` (`sync.c:45-48`, `52-64`, `335-352`).
- **FULL:** stops `MIN` for the session and keeps the cursor (`sync.c:275-277`, `sync_pack.c:197-205`).
- **Size:** the buffer is `outbox − 48` (`sync.c:190`); the dictionary needs 34 B for the four tuples' headers and values, so `Data` always fits. Largest message in the tests: 8,012 B of 8,170.
- **HELLO during a sync** starts over (`sync.c:291-297`).

### F-14 · Medium · `sync_percent` can divide by zero
- **Where:** `sync.c:387-390`: `78 * (d − lo) / (hi − lo + 1)` with `lo` = the oldest stored minute day.
- **Evidence:** if the oldest minute day is after today (a fresh store, then the watch's date moves back: travelling west across midnight, or a clock fix), `hi − lo + 1` is 0 while a `SES` message is in flight with `MIN` next. C leaves division by zero undefined; whether the watch traps is untested.
- **Fix:** return 20 when `hi < lo`.
- **Changes:** none.

### F-18 · Low · `dict_write_*` results are not checked
- **Where:** `sync.c:142-146`.
- **Evidence:** safe today by construction (the 48 B margin above), but if a later change broke that, a message without `Data` would go out and the phone would acknowledge it `OK`.
- **Fix:** treat a failed write or `dict_write_end() == 0` as a send failure (retry).
- **Changes:** none.

### F-20 · Low · One message can do 56 store lookups; D-68 says at most 50
- **Where:** `pack_days` reads DAY groups without counting them (`sync_pack.c:77-87`); `pack_bitmaps` counts 1 per day but reads 2 values (`sync_pack.c:95-97`). The tests report "max 56 reads".
- **Fix:** count both against the budget.
- **Changes:** messages may split at slightly different places; the records, their order and the protocol are unchanged.
- **As applied (group 4):** DAY groups and both bitmap reads now count. A session day counts 2 when block 0 is full: block 1 is looked up at exactly 25 sessions too, which the old `n > 25` missed. With steps that cost 2, a pack can stop with 1 lookup left. The old "budget <= 0" check would then never fire, and `jdv_sync_next` would loop forever. So it now yields (`JDV_SYNC_AGAIN`) whenever it packed nothing and the command has more left. The tests now show at most 50 lookups per message (was 56), with the same message and AGAIN counts in every run. The dump the phone tests replay (162 messages) is byte-identical to the one before.

### F-21 · Low · `pack_days` would read `buf[-1]` with a buffer under 32 B
- **Where:** `sync_pack.c:81-84`: when `max == 0`, `n == max` and `((JdvDay *)buf)[n − 1]` is read.
- **Evidence:** the buffer is at least 2,000 B (`sync.c:326-331`), so it cannot happen today.
- **Fix:** return 0 when `max == 0`.
- **Changes:** none.
- **As applied (group 4):** the guard sits at the top of `jdv_sync_next` instead: a buffer under `JDV_SYNC_MIN_CAP` (512 B) packs nothing and returns 0. With `max == 0` alone, the DAY command would never end. A buffer under 362 B could never hold a bitmap record either. Either way the packer would spin. Tested in fixture 12, along with a full sync at exactly 512 B.

### F-23 · Low · `META` reports app version 0.1 and a fixed 1 MB
- **Where:** `APP_VERSION 0x0001` "0.1" (`sync.c:14`), while `package.json` says 0.2.0; `PERSIST_MAX` is a constant (`sync.c:13`), while §2 and §5 say to ask `persist_get_max_size()` (`pebble.h:3370`).
- **Evidence:** both go to the phone in `META` and into `meta.watch` (`index.js:410-412`), which the export reports.
- **Fix:** 0x0200 for 0.2.0; `persist_get_max_size()` at sync start.
- **Changes:** a value the phone stores and exports (the max size only if the watch reports something other than 1 MB). Your decision.
- **As applied (F-23 commit), with the `META` change you approved:** the wscript reads `version` from `package.json` and passes `JDV_VERSION_MAJOR`, `_MINOR` and `_PATCH` to the C build. The SDK already refuses a major or minor outside 0–255 and keeps only those two in the app (`generate_appinfo.py`), so the wscript checks the patch (0–65,535). A version without a patch counts as patch 0. `sync.c` stops with `#error` if the three are missing. `META` grows from 25 to 27 B: a u16 patch after the settings, with bytes 0–24 unchanged and protocol 2. The persist max is `persist_get_max_size()` when `META` is sent. The phone stores `app_patch` in `meta.watch` (`null` from a 25-byte `META`), and the archive header's `app_version` becomes `major.minor.patch`. Tests: 27 B and the patch in `test_sync.c`; 11.19.6, a 25-byte `META` and a stored `meta` without `app_patch` in `test_pkjs.js`. Builds with 1.2.70000, 1.2.x and 1.300.0 stop with an error (the last two in the SDK's own checks); 0.2 builds. On the emulator, a copy at 11.19.6 sent 27 B: app 2835 (11 × 256 + 19), patch 6, persist max 1,048,576, archive "11.19.6". `algo_version` does not change.

---

## 8. Wakeup, speed and battery

**Checked:** the 60 s budget (D-37, D-70), rescheduling on every path, timers and polling, chart computation, HealthService calls.

- **Budget:** a wakeup run exits when the sync is done, failed or demo, after 15 s without `HELLO`, or at 60 s (`main.c:57-75`, `121-128`); every exit records how it ended (`main.c:49-55`, `146`).
- **Rescheduling:** every launch cancels and schedules the next daily wakeup before the build (`main.c:133-134`, `wake.c:28-48`); a wakeup while open reschedules (`wake.c:65-68`); menu and phone changes reschedule (`menu.c:196-203`, `main.c:87`).
- **No polling:** the only repeating timers are the build ticks (5 ms, only while building, `model.c:447-459`, `499`) and sync's retry/ack timers. No tick-timer subscription, no accelerometer, no backlight, no vibration.
- **Charts** are computed once per page layout (`pages.c:38-40`, D-96).
- **HealthService:** one accessibility check per launch (`model.c:630-631`); per source day, one minute-history range from the cursor, one activity iteration and one sum (`source_watch.c:36-101`). Yesterday's sessions are read twice (once for each of the last two days' 2-day windows, `source_watch.c:93`): a few ms, not worth the code to avoid.

### F-09 · Medium · An ingest cursor in the future stops ingest
- **Where:** `min_end` only ever increases (`model.c:521`); the source reads from an hour before it (`model.c:397`, `source_watch.c:42-46`).
- **Evidence:** if the watch's clock was ever ahead (records stamped in the future) and is then corrected, `min_end` stays in the future: the source reads no minutes until real time passes it, and the minutes in between are never read.
- **Fix:** in `start_derive`, if `min_end` is after now, use now (log it).
- **Changes:** none with a correct clock.
- **As applied (group 3):** the cursor moves back to yesterday's start, not to now. From now, the source would re-read only the last hour and skip any minutes between the clock change and then. The daily wakeup runs at least once a day, so yesterday's start covers that gap. Only a cursor more than a minute ahead counts: in a normal build the end of the minute in progress is up to 60 s ahead (`source_demo.c:166`, `source_watch.c:88`). `jdv_check_cursor` (`store.c:374`) is pure and tested in `test_plan`. On the emulator, a cursor forced an hour ahead logged the warning, and the build re-read the day before yesterday's last hour, then yesterday and today.

### F-16 · Medium · A test wakeup that cannot be scheduled leaves no daily wakeup
- **Where:** `wake_schedule_test` cancels all wakeups, then schedules the test one (`wake.c:50-57`); if that fails, nothing is scheduled until the app is opened again.
- **Fix:** on failure, schedule the daily wakeup again.
- **Changes:** none (prototype menu only).

### F-38 · Low · A missing minute buffer is silent
- **Where:** `source_watch.c:20` allocates 2.9 KB; if it fails, the loop at `source_watch.c:46` reads nothing and says nothing.
- **Evidence:** safe (the cursor does not move, D-58), but invisible in the log.
- **Fix:** one `APP_LOG` warning.
- **Changes:** none.

---

## 9. PebbleKit JS subset

**Checked:** `src/pkjs/index.js`, `export.js`, `src/plugin/main.js` for `fetch`, `Blob`, `FileReader`, DOM access and `localStorage` property assignment.

No findings. Only `setItem`, `getItem` and `removeItem` are used (`index.js:84-98`, `104`); base64 is done in the script (§9.1); `settings_page.js` uses the DOM, but only inside the page, which runs in the WebView, not in PebbleKit JS.

---

## 10. Simplicity

**Checked:** duplicated code, dead code, work done twice, and what the prototype adds.

### F-27 · Low · Zones are applied twice at the end of every build
- **Where:** `model.c:517` then again in `model_resummarize` (`model.c:594`), called at `model.c:538`.
- **Fix:** call `model_resummarize()` before `store_put_days` and drop the first loop (no persist access moves, D-100).
- **Changes:** none.
- **As applied (group 8):** the build's timing line now says `zones+days` instead of `days+zones`, because that interval now includes the summary (a few ms).

### F-28 · Low · The menu re-summarises during a build
- **Where:** `menu.c:217` calls `model_resummarize()` even when the build is still running; the phone path checks `g_model->ready` first (`main.c:88`).
- **Evidence:** harmless (the build's end summarises again), but the two paths disagree.
- **Fix:** the same `ready` check.
- **Changes:** none.

### F-30 · Low · The start of a day is computed in five places
- **Where:** `model.c:122-125`, `source_demo.c:31-33`, `sync_pack.c:140`, `menu.c:121-123`, `wake.c:35-38`.
- **Fix:** one helper `jdv_day_start(today_start, today, day)` in derive.c (pure, host-tested). Plan step 5 (DST, F-08) then changes one function.
- **Changes:** none.
- **As applied (group 8), two differences:** the helper takes an offset, `jdv_day_start(start, days)`, not `(today_start, today, day)`, because `wake.c` has no day index. A second helper, `jdv_days_back(today_start, t)`, does the reverse for `menu.c` and the build plan (`store.c`). Both sit together in `derive.c`. They also replace the other places that added or took off a day: the cursor reset, the Health check in `model_build`, and `source_watch.c`'s day end and previous day. Still 24-hour days: `derive.c`'s 1,440-minute days are left for F-08.

### F-31 · Low · Two helpers exist twice
- **Where:** `block_len` (`store.c:33-37`) and `block_bytes` (`model.c:140-143`); the session-overlap filter in `stored_sessions` (`model.c:167-178`) and `timeline_day` (`model.c:369-378`).
- **Fix:** one of each.
- **Changes:** none.
- **As applied (group 8):** `store_block_len` is now public, and `model.c` uses it. The overlap test is `jdv_session_for_day` in `derive.c`. It also replaces a third copy in `source_demo.c`.

### F-36 · Low · One sign-conversion warning
- **Where:** `store.c:120`: `s_tmp + i * sizeof(JdvSession)` mixes `int` and `size_t`.
- **Fix:** `(size_t)i`.
- **Changes:** none.

Left as they are, with reasons: `prof.c` and the `prof_*` calls (they produced D-100's measurements; F-02's switch can cover them later); the demo sources and the menu's Prototype section (to go at release, D-56); the one-time cleanup of the S1/S2 test keys (`index.js:100-107`), removable once it has run on your phone; `wscript`'s glob of `src/common/**/*.js` (`wscript:67`), which is the SDK's stock template.

---

## 11. Tests

**Checked:** what the host tests cover, with `-Wall -Wextra -Werror` (`test/Makefile:4`) and with UBSan; the `decode_export.py` round trip.

- **Sanitizers:** UBSan in trap mode passes all C tests ([baseline-ubsan.log](code-review/baseline-ubsan.log)). ASan needs `libasan` (and the Makefile's `SAN=1` also needs `libubsan`); on Fedora: `sudo dnf install libasan libubsan`. §12 says sanitizers cannot run here; UBSan can (F-37).
- **Round trip:** `test_sync.c` fills a store, packs every message and dumps them; `test_pkjs.js` feeds them to the phone script and writes an export; `test_decode.py` decodes it, merges two parts, and checks that `decode_export.py --daily` equals the summary CSV byte for byte (18 checks).
- **Not covered:** band and trend edges, the spread's rounding, nights across midnight with HR in both days, gaps inside a sleep period, a partial today, persist write failures, a cursor after today, malformed phone messages, corrupt `localStorage`, and DST.

**Proposed fixture days** (added first, in Phase 2, to pin today's behaviour before anything else changes; where F-03/F-04/F-05 change a value, the fixture changes in the same commit, so the difference is visible):

| # | Fixture | Pins |
|---|---|---|
| 1 | Stored SRI 71, 72, 83, 84 | Bands: variable, fairly, fairly, very (F-03) |
| 2 | 7 wake times with SD 27.6, 30.0, 32.6, 60.0 min | Spread value and word (F-04) |
| 3 | Night 22:30–06:30 with HR samples on both dates | `sleep_start` −90, RHR from both days |
| 4 | Night split by a 40-min and by a 60-min awake gap | Still minutes and spells in the gap (F-05) |
| 5 | Today at 10:00 (`now_min` 600) | `partial` flag, excluded from the zone |
| 6 | Exactly 3 valid days; 10 days above the cap with age 60+; fixed zone | Zone edges |
| 7 | Weekly means at exactly ±10 % steps, ±20 min sleep, 0.3 and 20 % still time | Trend edges |
| 8 | Three nights at baseline + 5; one of them missing | Elevation note |
| 9 | 599 and 600 worn awake minutes; a day with none | Valid day |
| 10 | 25 sleep sessions in the 2-day window | The cap (F-26) |
| 11 | Store fake that fails after N writes | Cursor kept before the failure (F-01) |
| 12 | `META` ack with cursor > today; buffer under 32 B | F-15, F-21 |
| 13 | Truncated `SES`/`MIN`/`META`; `idx`/`midx`/`meta` of the wrong type; `pageUrl` throwing | F-10, F-11, F-12 |
| 14 | 23-hour and 25-hour days | Written with plan step 5 (F-08) |

---

## 12. Static analysis

Done; results in §0. No analyzer finding; one sign-conversion warning (F-36); `validate_project.py` passes with false positives.

**cppcheck 2.22** (installed after the first version of this review; every C file, the watch files with the SDK header; [cppcheck.log](code-review/cppcheck.log)): no error, warning, performance or portability finding. 52 style notes: 42 say a callback's parameter could be `const`, but the SDK fixes those signatures; 6 more are `const` or scope suggestions; one notes that `z >= 0` is always true in `jdv_civil` (`derive.c:117`), which keeps the general calendar algorithm intact for negative days; one is real:

### F-39 · Low · The same condition is tested twice in a row
- **Where:** `home.c:214-215`: `if (rows) …; if (rows) …; else …`.
- **Fix:** one `if (rows) { … } else { … }`.
- **Changes:** none.

Not done: **ASan** (needs `libasan`, above).

---

## 13. Documentation

**Checked:** comments in every file, and DESIGN.md against the code.

Comments are accurate and explain *why* (the D-100 notes in `model.c:71-76` and `store.c:268-269` are good examples), but they assume you already know C, the Pebble SDK and the D-numbers. No file says where it sits in the run sequence.

### F-37 · Low · DESIGN.md is behind the code in places
- §3 "Suggested project layout" lists `ingest.c`, `glance.c`, `settings.c`, `protocol.js`, `storage.js`; as built: `source_watch.c`/`source_demo.c` (ingest), `main.c` (glance), `model.c` (settings, build), `text.c`, `prof.c`, `store_pebble.c`, `sync_pack.c`, `index.js` (protocol and storage), `src/plugin/`.
- §3 run sequence step 5: the wakeup is scheduled at the start of every launch (`main.c:133-134`, D-70) and the glance is set at exit (`main.c:149`).
- §5 "State (32 bytes)": it is 46 B with the D-100 hashes (`store.h:115-132`).
- §9.1 "As built (protocol 1)": protocol 2.
- §12 "The host tests cannot run with sanitizers": UBSan in trap mode runs.
- §13 M0 says S7 is open on whether a closed Pebble app syncs; §13.1 step 1(b) says it was done on 10 Dec.
- **Fix:** update those lines (plus whichever side you choose for F-03, F-05, F-06). **Changes:** DESIGN.md only; your approval, since it is the spec.
- **As applied (F-37, the DESIGN.md commit, v1.16):** every line listed above, and the sides chosen for F-03 (B), F-05 (A) and F-06 (B). Also, so that the spec says what the code now does: algorithm version 2 (§4, §5, D-104); the failed-write rule and the held sync cursor (§5, §6, F-01); the ingest cursor in the future (§5, F-09); what the phone answers `ERROR` to (§6, F-11, F-34) and the check of its stored keys (§9.1, F-10); a phone cursor after today (§6, F-15); the glance (§7.10, F-07); `META` (§6, D-105, F-23); the log switch (§12, §13.1, D-103, F-02); spikes S13–S17 (§10). Decisions D-17, D-49 and D-57 say what changed and when; D-103 to D-105 are new. The comment in `sync.c` that sent the Time 2's storage limit to S15 now points to S8.

**Documentation plan for Phase 2** (comments and one new file; no code changes):
1. **A header block at the top of every file**: what it does; where it sits in the run sequence (§3: launch → ingest → derive → sync → UI → glance → wakeup); which DESIGN sections and D-numbers it implements; what it owns (memory it allocates and frees).
2. **C and Pebble concepts explained where they first appear**: pointers and who owns memory (`model.c`'s `Builder`); `static` (file-private functions and variables, `store.c`); structs and `__attribute__((packed))` (`derive.h`); fixed-width integers such as `uint16_t` (`derive.h`); byte packing and little-endian (`sync_pack.c`'s `put16`); callbacks (`main.c`, `sync.c`); create/destroy pairs and window `load`/`unload` (`ui/home.c`); why a wakeup launch exits (`main.c`); in JS, why `setItem` only and why base64 by hand (`index.js`).
3. **`docs/READING-THE-CODE.md`**: one launch from start to finish, naming files and functions in order:
   1. Before `main`: `package.json`, `wscript`, what the pbw holds.
   2. `main()` → `init()` (`main.c`): `launch_reason`, `settings_load` and `model_init` (`model.c`), `sync_init` (`sync.c`), `home_push` or `saving_push`, `wake_schedule` (`wake.c`), `model_build`.
   3. The build (`model.c`): `store_get_state` and `jdv_build_plan` (`store.c`), `start_derive`, the `tick` loop, `build_day` → `src->day` (`source_watch.c`, HealthService) → `jdv_derive_day` (`derive.c`) → `store_put_*` → `jdv_sri`; then `finish` → `jdv_apply_zone`, `store_put_days`, `store_prune`, `store_put_state`, `model_resummarize` → `jdv_summarize`; then the timelines.
   4. Sync (`sync.c`, `sync_pack.c` ⇄ `index.js`): `HELLO` → `start` → `send_meta` → the ack's cursor → `pack_next`/`jdv_sync_next` → `DAY`, `BMP`, `SES`, `MIN` → `DONE` → `synced_day`.
   5. The UI: `home.c` rows from `text.c`'s `jdv_home_row`; `detail.c` and `pages.c`; `menu.c`; `about.c`.
   6. Exit: `deinit` → `glance_reload` → `jdv_glance_text`.
   7. A wakeup launch: `saving.c`, the 15 s and 60 s timers, `exit_soon` → `wake_record` → `window_stack_pop_all`.
   8. The phone: `index.js` events, `settings_page.js`, `export.js`, the plugin (`src/plugin/main.js`).

**As applied (group 9):** every source file's header now gives its place in a launch ("In a launch"), what it implements ("Spec") and the memory it allocates and frees ("Owns"). For a module with a header file, that block is in the `.h` and the `.c` points to it. The concept notes start with `C:`, `Pebble:` or `JS:`, so one grep lists them all. They sit where the plan put them, plus two: the event loop at `main()`, and why AppMessage's callbacks are registered before `app_message_open()` (`pebble.h:2536-2539`). `docs/READING-THE-CODE.md` follows the code as it is after F-27: `finish()` calls `model_resummarize()` first. Only comments changed: the build is the same size, and every test and the emulator run as before.

---

## Outside the checklist: first run and glance

These came up while checking the glance and the first-run screen. The ground rules keep layout and type out of this review; these two are about which state is shown.

### F-06 · High · The first-run check tests steps only; §7.9 and D-57 say steps and sleep
- **Where:** `model.c:630-631` checks `HealthMetricStepCount` only.
- **Fix, option A (code):** also check `HealthMetricSleepSeconds`. Risk: on a new watch with no night recorded yet, sleep may not be "available", and the app would wrongly say "Turn on Pebble Health"; that needs a spike (S17).
- **Fix, option B (spec):** amend §7.9 and D-57 to "steps only" (D-57 is "Claude").
- **Recommendation:** B.
- **Changes:** A: which screen a new user sees; B: DESIGN.md only.

### F-07 · High · The glance ignores Pause and Trends only when health is off, and is cleared if the app closes mid-build
- **Where:** with health off, `glance_reload` shows "Learning your baseline" before looking at Pause or Trends only (`main.c:31-35`); if the build has not finished at exit, it adds no slice (`main.c:29`), and `app_glance_reload` then clears the old one (`pebble.h:3703-3705`).
- **Evidence:** D-34: paused → "Insights paused"; Trends only → no second line. Closing the app during a long first backfill (or a wakeup run that times out mid-build) leaves the launcher with no line until the next complete launch.
- **Fix:** let `jdv_glance_text` decide Pause and Trends only first, then health off; when the build has not finished at exit, do not call `app_glance_reload` at all, so the last slice stays.
- **Changes:** the launcher's text in those states. Your decision.
- **As applied (F-07 commit):** `glance_reload` no longer special-cases Health being off. `jdv_glance_text` decides, in D-34's order: Pause, then Trends only, then learning or the numbers. With Health off, the model holds no days (`model.c:706-711`), so its summary is empty and the text is "Learning your baseline", as before when neither Pause nor Trends only is on. `deinit` calls `app_glance_reload` only once the build has finished. Before that, the last line stays. New checks in `test_text` pin the empty summary's three texts. On the emulator, a copy forced to Health off, with Pause on, left "Insights paused" in the launcher (HEAD: "Learning your baseline"). With Pause off again it showed "Learning your baseline". A copy whose build waits 20 s, closed during "Reading your data…", kept the last line "≈8.4k steps · ≈7 h 30 m" (HEAD: the line was gone). The glance is not stored or exported, so `algo_version` does not change.

---

## Gaps: unimplemented milestones and plan steps

Not built, and not built in this review (ground rule: no features):

| Gap | Where it is planned |
|---|---|
| DST-correct day boundaries and wakeup time, the day's own UTC offset, SRI skipping the DST hour, with tests (F-08) | §12, §13.1 step 5, before 28 March 2027 |
| Gap log when unsynced minutes reach 45 days (D-39); the archive's `gaps` list | §12, §13.1 step 5 |
| Wear definition from HR samples | §12, §13.1 step 6 |
| `VMC_STILL` calibration (S6); still minutes use `steps == 0` only until then | §4.6, §13.1 step 6 |
| S4 retention, S5 RHR sample minimum, S9 SRI bands and trend thresholds | §10, §13.1 step 6 |
| M2 device review at each Text Size and with touch (S10–S12) | §13.1 step 1(e) |
| M3: restart mid-sync on the iPhone | §13 |
| M6: seven nights of wakeups on the watch | §13.1 step 1(c) |
| "Clear minute data for months already saved" (D-41) | §13.1 step 4 |
| Release: remove the Prototype menu section and demo sources (D-56), phone icon (D-79), name and licence | §13.1 step 7 |
| Dark mode once the SDK has `dark_mode_service` (D-48); evidence brief v1.2 for HRV | §12 |

## Spikes for the real Time 2 (proposed for DESIGN §10)

| # | Question | Decides |
|---|---|---|
| S13 | Do `APP_LOG` lines leave the watch without a developer connection (PebbleOS logs, a support bundle from the phone app)? | F-02 severity and the switch's default |
| S14 | Does the home tap recognizer leak on the watch too (heap "Still allocated" at exit, with and without the fix)? Does touch still work after the fix? | F-19 |
| S15 | What does `persist_write_data` return when the app's storage is full, and what does `persist_get_max_size()` return on the Time 2? | F-01 test, F-23. *The second question was already answered: S8 measured 1 MiB on the Time 2 (DESIGN §10.1). DESIGN §10 has S15 without it.* |
| S16 | What exception (name, code) does the iPhone's `localStorage.setItem` throw when it fails? | F-10 (b) |
| S17 | On a freshly reset watch, is sleep "available" to `health_service_metric_accessible` before the first night? | F-06 option A |
| — | A wakeup run with a 45-day backlog: does it finish within 60 s (D-37)? | Already part of M6 |

---

## Summary of findings

| # | Sev. | Finding | Where | Changes |
|---|---|---|---|---|
| F-01 | Critical | Failed persist writes ignored; ingest cursor moves past lost minutes | `store.c:27…270`, `model.c:521` | None |
| F-02 | High | Health values in `APP_LOG` with no debug switch | `model.c:560-588` | None (switch on); you choose the default |
| F-03 | High | SRI band and still-time word decided on rounded values | `derive.c:349`, `446-448`, `520-531` | A: words at edges; B: spec only |
| F-04 | High | Wake-time spread floored before rounding to 5 min | `derive.c:436-438` | Shown spread and word at edges |
| F-05 | High | Still minutes exclude sessions, §4.6 says periods | `derive.c:196-202`, `265` | A: stored values, `algo_version` 2; B: spec only |
| F-06 | High | First-run check: steps only, §7.9 says steps and sleep | `model.c:630-631` | A: first-run screen; B: spec only |
| F-07 | High | Glance with health off ignores Pause/Trends only; cleared if closed mid-build | `main.c:29-35` | Launcher text |
| F-08 | High | 24-hour days; today's UTC offset on every day (known) | `model.c:122-125` and 4 more | Gap (plan step 5); `algo_version` 2 then |
| F-09 | Medium | Ingest cursor in the future stops ingest | `model.c:397`, `521` | None |
| F-10 | Medium | Any phone exception sets `storage_full` for good; stored JSON shape unchecked | `index.js:448-453`, `67-79` | (a) none; (b) phone's answer to non-storage errors |
| F-11 | Medium | Phone does not check record lengths in `SES`/`MIN`/`META` | `index.js:375-396`, `410-412` | None |
| F-12 | Medium | `showConfiguration` has no `try/catch`: gear can do nothing | `index.js:473-475` | None |
| F-13 | Medium | `g_model` and demo session allocations unchecked | `model.c:682-684`, `source_demo.c:69` | None |
| F-14 | Medium | `sync_percent` can divide by zero | `sync.c:387-390` | None |
| F-15 | Medium | Phone cursor after today shortens unsynced minutes' retention | `sync.c:250-253` | None |
| F-16 | Medium | Failed test wakeup leaves no daily wakeup | `wake.c:50-57` | None |
| F-17 | Low | Stored settings' zone unchecked; failed save silent | `model.c:32-44` | None |
| F-18 | Low | `dict_write_*` results unchecked | `sync.c:142-146` | None |
| F-19 | Low | Home tap recognizer leaks 88 B per launch | `home.c:247` | None |
| F-20 | Low | Up to 56 lookups per message; D-68 says 50 | `sync_pack.c:77-97` | Message split points only |
| F-21 | Low | `pack_days` reads `buf[-1]` with a tiny buffer | `sync_pack.c:81-84` | None |
| F-22 | Low | Tuple types unchecked; `ACK` without `Status` = OK | `sync.c:104-113`, `305` | None |
| F-23 | Low | `META` says app 0.1 and a fixed 1 MB | `sync.c:13-14` | Exported values |
| F-24 | Low | Settings and last-run structs stored without size asserts | `model.h:20-33`, `wake.c:11-16` | None |
| F-25 | Low | `sleep_start` truncates toward zero | `derive.c:221-222` | None expected |
| F-26 | Low | Silent caps: 24 sessions, 16 periods, zone window 16 | `derive.c:143-175`, `316-318` | None |
| F-27 | Low | Zones applied twice per build | `model.c:517`, `594` | None |
| F-28 | Low | Menu re-summarises during a build | `menu.c:217` | None |
| F-29 | Low | Thresholds outside `jdv_t`, copied into texts | `derive.c:240`, `327`, `438`, `488`; `text.c:291`; `pages.c:34` | None |
| F-30 | Low | Day start computed in five places | `model.c:122` and 4 more | None |
| F-31 | Low | Duplicate helpers | `store.c:33`, `model.c:140`, `167`, `369` | None |
| F-32 | Low | Message screens measure text every redraw | `home.c:127-136` | None |
| F-33 | Low | Stored settings go into the page's HTML unchecked | `index.js:150`, `settings_page.js:449-464` | None |
| F-34 | Low | Unknown commands `ACK OK`; `DONE` cursor unchecked | `index.js:427-447`, `436` | None |
| F-35 | Low | Export bookkeeping trusts the page's and plugin's fields | `index.js:250-282`, `main.js:72` | None |
| F-36 | Low | Sign-conversion warning | `store.c:120` | None |
| F-37 | Low | DESIGN.md behind the code (§3, §5, §9.1, §12, §13) | DESIGN.md | Spec text; your approval |
| F-38 | Low | Missing minute buffer is silent | `source_watch.c:20`, `46` | None |
| F-39 | Low | Same condition tested twice (cppcheck) | `home.c:214-215` | None |

Nothing proposed here removes a learning state, display rounding, Trends only, Pause insights or a "How accurate is this?" page.

---

## Decisions for you

1. **Batch without behaviour change.** Approve as one batch: F-01, F-02 (switch on), F-09, F-10 (a), F-11 to F-22, F-24 to F-36, F-38, the fixture tests (§11) and the documentation plan (§13).
2. **Choices that change what you see or the spec:**
   - F-03: A (code) or B (spec, recommended). `algo_version` stays 1 either way.
   - F-04: fix the rounding? `algo_version` stays 1.
   - F-05: A (code, `algo_version` → 2) or B (spec, recommended until S6).
   - F-06: A (code) or B (spec, recommended).
   - F-07: fix the glance states?
   - F-10 (b): only a failed `setItem` sets `storage_full`?
   - F-23: report 0.2.0 and the measured max size in `META`?
   - F-37: update DESIGN.md as listed?
   - F-02: default of the health-log switch (on now, off at release, as proposed)?
3. **Tooling:** add a `make -C test ubsan` target? (Nothing else is added.)
4. **Commits.** Your note says I should not commit in this repo (signing fails from my shell), and the brief asks for one commit per item or group. Two ways:
   - (a) I apply one group, stop, and give you the commit message; you commit; I go on. Groups: 1 fixtures; 2 store write failures (F-01); 3 model, source and wake robustness (F-09, F-13, F-16, F-17, F-38); 4 sync (F-14, F-15, F-18, F-20, F-21, F-22); 5 phone script (F-10, F-11, F-12, F-33, F-34, F-35); 6 UI (F-19, F-28, F-32); 7 log switch (F-02); 8 simplifications (F-24 to F-27, F-29 to F-31, F-36, F-39); 9 documentation; then one commit per approved behaviour change.
   - (b) I apply everything and leave you a commit plan (files and messages per commit) to stage with `git add -p`.

   I recommend (a): each commit stays small enough to review.

---

## Your decisions (10 December 2026)

| Item | Decision | What it means for Phase 2 |
|---|---|---|
| Batch without behaviour change | Approved | F-01, F-09, F-10 (a), F-11 to F-22, F-24 to F-36, F-38, F-39, fixtures, documentation |
| F-02 | Switch, **default off** | Health lines are not logged unless `JDV_LOG_HEALTH` is set to 1; S5 and the wear check (§12, §13.1 step 1) need it on in your own build |
| F-03 | Option B | DESIGN §4.4 and §4.7: bands and words apply to the stored, rounded values; no code change |
| F-04 | Fix | Spread rounded from the exact value; `algo_version` stays 1 |
| F-05 | Option A | Still minutes and the valid-day rule exclude whole sleep periods; **`algo_version` 2** |
| F-06 | Option B | DESIGN §7.9 and D-57: steps only |
| F-07 | Fix | Pause and Trends only come first with Health off too; closing mid-build keeps the last launcher line. Not stored, so no `algo_version` change |
| F-08 | Not now | Stays a gap (§13.1 step 5) |
| F-10 (b) | After spike S16 | Only (a) now |
| F-23 | Fix; the version follows `package.json`, and 11.19.6 must work | Needs a change to `META` (proposal at the first stop) |
| F-37 | Fix | DESIGN.md updated |
| `make -C test ubsan` | Add | No reason against it: it only adds a Makefile target |
| Commits | Option (a) | One group at a time; you commit |

Fixtures 11 to 13 (§11) test new behaviour, so they come with their fixes (groups 2, 4 and 5); fixtures 1 to 10 pin today's behaviour first (group 1).

---

## Phase 3: verification and final report

10 December 2026, at `0a727fc` (DESIGN.md v1.16). The logs are in `docs/code-review/`, named `final-*` next to the baseline's.

### Acceptance

| Check | Baseline (§0) | Now | Log |
|---|---|---|---|
| `pebble clean && pebble build` | 0 warnings; RAM 58,449 B; heap 72,623 B | **0 warnings**; RAM 59,504 B (+1,055 B, see below); heap 71,568 B | [final-build.log](code-review/final-build.log) |
| Host tests (`make -C test`) | derive 166, store 197, sync 14,551, pkjs 215, decode 18; at most 56 lookups per message | derive 273, store 222, sync 22,219, pkjs 273, decode 18: **0 failures**; at most 50 lookups per message (D-68) | [final-tests.log](code-review/final-tests.log) |
| Host C tests with UBSan (trap mode) | Same counts, no trap | Same counts as above, **no trap** | [final-ubsan.log](code-review/final-ubsan.log) |
| Settings page in headless Chrome (`make -C test page`) | 67 checks, 0 failures (run on `2a05bea` in Phase 3) | 67 checks, 0 failures | [final-page.log](code-review/final-page.log) |
| `gcc -fanalyzer` with `-Wconversion -Wsign-conversion` on the pure files | One sign-conversion warning (F-36) | **No warning** | [final-analyzer.log](code-review/final-analyzer.log) |
| cppcheck (style) | Style hints, among them F-39's duplicate condition | The same hints at shifted line numbers, without F-39's; none new. The watch run now also covers the pure files, so their two hints appear twice | [final-cppcheck.log](code-review/final-cppcheck.log) |
| `scripts/validate_project.py` (skill) | Passes, with false positives | Passes, the same lines in another order | [final-validate.log](code-review/final-validate.log) |
| Emulator (emery) | See §0 | See below: no error or warning from the app in the log, and 0 B still allocated at every exit (the baseline left 88 B, F-19) | [final-emulator.log](code-review/final-emulator.log) |

**On the emulator,** with the committed build:
- **Screens:** home, the four details (4, 4, 2 and 3 pages at Large, as at the baseline), the menu, About and the learning states, all drawn in full.
- **Test wakeups:** two. On demo data: "demo, not sent". On This watch: "sent to phone" in under a second, with the next 04:00 wakeup scheduled first.
- **Settings page:** opened through `pebble emu-app-config`, with a headless Chrome as `$BROWSER` (a script in the session's scratch folder, not in the repo). The page showed the phone's data; Save with Pause insights on reached the watch ("Insights paused"), and off again brought the home screen back.
- **Export:** the files embedded in that page decode with `tools/decode_export.py`: app 0.2.0, algorithm 2, and `algo_version` as the CSV's last column.
- **Glance:** "Learning your baseline" with one day of watch data, and "≈8.4k steps · ≈7 h 30 m" with demo data.
- **Heap:** a 100-day This watch build in a wakeup run leaves 45,984 B free (baseline 45,996 B).
- **Afterwards:** the emulator is back on demo data, as it was.

**RAM per commit** (`Total footprint in RAM`, code and static data):

| Commit | Footprint | Change |
|---|---|---|
| `2a05bea` baseline, `26c8f08` fixtures | 58,449 B | — |
| `4e39171` F-01 | 58,857 B | +408 |
| `64b0d66` group 3 | 59,601 B | +744 |
| `79daa98` group 4 | 59,837 B | +236 |
| `45648bc` group 5 (phone only) | 59,837 B | 0 |
| `c3e9a82` group 6 | 60,009 B | +172 |
| `7185a70` F-02 (off) | 59,125 B | −884 |
| `c35a960` group 8 | 59,396 B | +271 |
| `004ca22` documentation | 59,396 B | 0 |
| `bad4b41` F-04 | 59,416 B | +20 |
| `cf0ff8c` F-05 | 59,512 B | +96 |
| `3e9a64a` export column (phone only) | 59,512 B | 0 |
| `3376187` F-07 | 59,472 B | −40 |
| `611d8ac` F-23 | 59,504 B | +32 |
| `0a727fc` DESIGN.md v1.16 | 59,504 B | 0 |

The checks and log lines of the fixes cost about 2.0 KB; the F-02 switch takes 0.9 KB of log text out again. The heap the app runs in is 1 KB smaller, with about 45 KB still free after a build.

### Stored formats, protocol and what you see: every change

| Change | Where | Approved |
|---|---|---|
| Still minutes, long still spells, the valid-day flag and the still-time timeline leave out whole sleep periods; with the valid day, step averages and zones can change on days near the limit; `algo_version` 2 | DAY records (§5), watch screens | F-05, option A |
| Each exported day carries its `algo_version` (last CSV column, `daily` in the archive) | Export (§9.3) | Your "add, algo version" |
| `META` is 27 B: the app's patch at the end, version from `package.json`, storage limit from `persist_get_max_size()`; the phone keeps `app_patch`; the archive header says "0.2.0" | Protocol (§6), phone `meta` (§9.1), export header | F-23, with the layout proposal |
| Wake-time spread at the 5-minute edges, and its word | Sleep detail | F-04 |
| The glance with Health off, and when the app closes mid-build | Launcher | F-07 |
| No health values in the app log unless `JDV_LOG_HEALTH` is 1 | App log | F-02, default off |
| Messages split at 50 store lookups instead of 56; the records and their bytes are unchanged | Sync (§6) | Batch (F-20) |
| Only after a failure: the phone answers `ERROR` to malformed messages, a `DONE` without a valid cursor and unknown commands; the sync cursor waits at a day whose writes failed; a phone cursor after today sends everything | Sync (§6) | Batch (F-01, F-11, F-15, F-34) |
| Only when the page's files cannot be built: the page opens, saying "The export could not be prepared. Your data is still on this phone.", instead of not at all | Settings page | Batch (F-12); the sentence after Phase 3, below |

Nothing else changed: the persist keys, the minute, session, bitmap and settings records, the store state, the phone's keys (apart from the added `app_patch`) and the CSV's other columns are as they were. The full sync the phone tests replay (162 messages, from `test_sync.c`) is byte for byte the baseline's, except `META` (27 B instead of 25).

### Waiting for you (all answered after the report)

1. **F-12 wording.** *Decided after Phase 3:* the page says "The export could not be prepared. Your data is still on this phone." instead of "Nothing to export yet.", which hid that something failed. Done in the commit after the report.
2. **F-10 (b)** waits for spike S16 (you agreed).
3. **F-08 (DST) and the gap log** stay in plan step 5, before 28 March 2027 (you agreed).
4. **Your own build for S5 and the wear check** (plan step 1) needs `JDV_LOG_HEALTH` set to 1 in `model.h` (D-103). The committed default is 0 (you noted it).

### Where Phase 2 differs from the proposals above

Each **As applied** note gives the reason. In short:
- **F-01:** whole days of every kind are read again, and sync holds its cursor at the failed day.
- **F-09:** the cursor goes back to yesterday's start, not to now.
- **F-10 (a):** a damaged `idx` also resets the cursor.
- **F-11:** stricter checks of block lengths and session counts.
- **F-15:** one existing test now expects the new rule.
- **F-20:** the packer yields whenever it packed nothing and the command has more to send, because one step can cost 2 lookups.
- **F-21:** the guard sits at the top of `jdv_sync_next`.
- **F-30:** two helpers, taking an offset.
- **F-34:** `DONE` without a valid cursor is answered `ERROR`.
- **Group 9:** two concept notes more than planned.
- **F-07:** no special case for Health off is left, with the same texts as proposed.
- **S15:** the storage-limit part is dropped, because S8 had already measured it.

### What only the Time 2 can check

- **Spikes S13 to S17** (DESIGN §10):
  - S13: whether the app log leaves the watch.
  - S14: home's tap recognizer and touch.
  - S15: a write to full storage.
  - S16: the iPhone's `setItem` exception.
  - S17: sleep availability before the first night.
- **The first launch of this build on your watch:** it re-derives the last 8 days as version 2, as on the emulator. The `prof` lines show whether launch time stayed where D-100 left it (data at ≈ 271 ms). On the emulator the build times are within its usual spread, but only the watch's count.
- **The export through the plugin on the iPhone:** `app_version` "0.2.0" in the archive header, `algo_version` as the CSV's last column.
- **M6:** seven nights of wakeups, now with the outcome in the menu (D-89).

