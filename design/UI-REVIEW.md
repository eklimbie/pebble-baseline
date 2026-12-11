# UI review: Joie de vivre watch UI (emery)

> **Closed on 10 December 2026.** DESIGN.md v1.13 applied the proposals (§7, D-90 to D-99), so the Status row below is out of date. This file is history and is not kept up to date. Its DESIGN.md section numbers are those of v1.12: §10 and §10.1 are now [docs/spikes.md](../docs/spikes.md), §11 is [docs/decisions.md](../docs/decisions.md), and §12 and §13 are [docs/STATUS.md](../docs/STATUS.md).

| | |
|---|---|
| **Status** | Phase 1 of the UI review: findings and proposals, **waiting for your approval**. DESIGN.md and `src/c/ui/` are unchanged |
| **Date** | 10 December 2026 |
| **Reviews** | DESIGN.md v1.12 (§2, §7, the decision log §11), `design/mockups/`, `src/c/ui/` at commit 6624ffd |
| **Evidence** | Findings A1–E of the review prompt (sources pinned there: PebbleOS @ `4c61236`, ui-patterns @ `f86bd9a`, cards-example @ `f61b461`); evidence brief §6; the installed SDK headers; emulator screenshots and measurements in [`ui-review/`](ui-review/) |
| **SDK** | Pebble SDK 4.44 (`sdk-core/manifest.json`); app API version 5.110 (`pebble_process_info.h:182–183`: major `0x5`, minor `0x6e`); pebble-tool 5.3.3 |

`pebble.h:N` means line N of `~/.local/share/pebble-sdk/SDKs/4.44/sdk-core/pebble/emery/include/pebble.h`. Proposed decisions are numbered from D-90, the next free number in DESIGN.md §11.

## Summary

- **The UI ignores the Text Size setting.** Every screen is pixel-identical at Medium, Large and ExtraLarge (image diff of [current-1](ui-review/current-1-home-steps-sleep-rhr.png) and [current-2](ui-review/current-2-still-accuracy-menu.png)). It also draws qualifiers, subs, footers, chart labels and menu subtitles in Gothic 14: below the recommended 18 (A1), and smaller than anything the system draws at emery's default Large (A5).
- **A type scale per Text Size fits, measured.** A throwaway app rendered every screen with the proposed fonts and laid each element out from measured text.
  - Medium and Large: home fits on one screen (220 and 226 px of 228), and every detail page 1 keeps its chart above its minimum height. Only the sleep accuracy text needs 2 screens at Large.
  - ExtraLarge: home scrolls, three of the four detail page 1s split into a text page and a chart page, and the sleep accuracy text takes 3 screens.
  - See [proposed-1 to proposed-4](ui-review/) and [textfit-log.txt](ui-review/textfit-log.txt).
- **The App Glance is cut at ExtraLarge**: the launcher shows "≈8.4k steps · ≈7 h …" ([current-3](ui-review/current-3-app-glance.png)).
- **Navigation needs few changes**:
  - Home becomes a MenuLayer.
  - The detail pages become one ScrollLayer with paging.
  - The menu gets a visible "Options" row on home.
  - The hand-drawn "more" arrow becomes the SDK's ContentIndicator, and the "Back: home" footer goes.
  - All motion is then the system's own (window push and pop, MenuLayer, ScrollLayer paging). The app adds no animation and no timer.
- **No screen needs the action-button semicircle, an ActionMenu or an action bar**, so Left-Handed Mode doesn't apply.
- **Not in the installed SDK:** dark mode, Left-Handed Mode and custom interpolation (Moook).

**Waiting for your decision** (details in [§6](#6-decisions-waiting-for-you)):
1. The "Options" row (item 4).
2. No motion on data (item 10).
3. Dark mode, D-48 (item 14).
4. The App Glance at ExtraLarge, if it has to drop sleep (item 2, D-34).
5. The SDK's linker warning (acceptance).

---

## 1. Inventory (Phase 0)

**Read:**
- DESIGN.md v1.12.
- `design/mockups/README.md` and the boards and screens.
- `src/c/ui/*.c`, `src/c/theme.h`, the UI strings in `src/c/text.c`, and the glance in `src/c/main.c`.

**The UI as built** (M2, matches the mockups at one size):
- **Home** ([home.c](../src/c/ui/home.c)):
  - One custom layer draws the header and four rows at fixed positions: header 22 px, rows 48 px ([theme.h:16–17](../src/c/theme.h#L16-L17)).
  - The label and qualifier are Gothic 14 ([home.c:62–64](../src/c/ui/home.c#L62-L64)). The value is Gothic 24 Bold, or 18 Bold for words ([home.c:67](../src/c/ui/home.c#L67)).
  - Up/Down redraw the selection, with no motion. Long-press Select opens the menu ([home.c:112](../src/c/ui/home.c#L112)).
- **Detail** ([detail.c](../src/c/ui/detail.c), [pages.c](../src/c/ui/pages.c)):
  - One custom layer. Up/Down change a page index and redraw, with no motion ([detail.c:14–19](../src/c/ui/detail.c#L14-L19)).
  - 3 pages, 2 for resting HR ([pages.c:16](../src/c/ui/pages.c#L16)), every one drawn at mockup pixel positions.
  - The header meta, sub and footer are Gothic 14 ([draw.c:46](../src/c/ui/draw.c#L46), [pages.c:33](../src/c/ui/pages.c#L33), [draw.c:53](../src/c/ui/draw.c#L53)).
  - The "more pages" arrow is a hand-drawn triangle ([draw.c:57](../src/c/ui/draw.c#L57)), and accuracy pages end with "Back: home" ([pages.c:55](../src/c/ui/pages.c#L55)).
- **Menu** ([menu.c](../src/c/ui/menu.c)):
  - A MenuLayer with rows of a fixed 44 px ([menu.c:26](../src/c/ui/menu.c#L26)). Titles are Gothic 24 Bold, subtitles Gothic 14 ([menu.c:132–133](../src/c/ui/menu.c#L132-L133)).
  - The highlight is green with black text, through `menu_layer_set_highlight_colors` ([menu.c:210](../src/c/ui/menu.c#L210)).
- **About** ([about.c](../src/c/ui/about.c)): a ScrollLayer with TextLayers in Gothic 18 Bold and 18.
- **Saving** ([saving.c](../src/c/ui/saving.c)): a static screen, laid out from measured text, redrawn only when progress changes.
- **Window changes** are animated pushes, except the wakeup's Saving window ([saving.c:78](../src/c/ui/saving.c#L78)).
- **Text Size:** nothing in the code reads `preferred_content_size()` or touch.

**Tools:**
- `pebble emu-set-content-size {small,medium,large,x-large}` sets the emulator's Text Size.
- `preferred_content_size()` returned 2 (Large) on the emulator's default, and 1 and 3 after the setting changed and the app was launched again (B1).

### API check against the installed SDK

| API | In SDK 4.44 | Where | Used for |
|---|---|---|---|
| `preferred_content_size`, `PreferredContentSize` | yes | `pebble.h:9367`, enum `9357–9362` | Type scale (items 1, 2) |
| `graphics_text_layout_get_content_size` | yes | `pebble.h:5212` | Every layout (items 1, 2, 6) |
| `menu_layer_set_callbacks`, `menu_layer_reload_data`, `menu_cell_layer_is_highlighted` | yes | `pebble.h:7926`, `8002`, `8011` | Home as a MenuLayer (item 3) |
| `menu_layer_set_highlight_colors` | yes | `pebble.h:8033` | Green selection with black text (D-31) |
| `menu_layer_set_center_focused` | yes | `pebble.h:8056` | Not needed: the default (D4) is wanted |
| `scroll_layer_set_paging` | yes | `pebble.h:7486` | Detail paging (item 5) |
| `scroll_layer_get_content_indicator`, `scroll_layer_set_callbacks` | yes | `pebble.h:7499`, `7404` | "More below" arrow (items 5, 15) |
| `content_indicator_create`, `_configure_direction`, `_set_content_available`; `ContentIndicatorConfig` (`times_out`, `alignment`) | yes | `pebble.h:7524`, `7537`, `7554`; `7511–7520` | Same |
| `action_menu_open`, `action_menu_level_create`, `action_menu_level_add_action` | yes | `pebble.h:8872`, `8821`, `8835` | Not used (item 9) |
| `app_touch_navigation_enable` | yes | `pebble.h:1045` | Touch (item 12) |
| `window_set_touch_bridge_disabled` | yes | `pebble.h:6027` | Needed after all (Phase 2): a window's own recognizers get touches only with the bridge off, so home turns it off on the paused and health-off screens (item 12, D-98) |
| `touch_service_is_enabled` | yes | `pebble.h:1037` | Not needed: no touch-specific UI (item 12) |
| `tap_recognizer_create`, `window_attach_recognizer` | yes | `pebble.h:5821`, `6015` | A tap on the paused and health-off screens (item 12) |
| `action_bar_layer_set_follows_orientation` | **missing** | not in `pebble.h` (SDK revision 114, C3) | Not needed: no action bar (item 13) |
| `action_bar_layer_is_on_left` | **missing** | same | Not needed |
| `dark_mode_service_peek` / `_subscribe` / `_unsubscribe` | **missing** | not in `pebble.h`; the installed API is 5.110, the service needs 113 (E) | Dark mode stays off (item 14) |
| `animation_set_custom_interpolation`, Moook | **missing** | not in `pebble.h` (D2) | Only option 5b would need it, through frame tables |
| `animation_set_implementation`, `animation_set_custom_curve`, `animation_spawn_create`, `animation_sequence_create` | yes | `pebble.h:6619`, `6443`, `6327`, `6308` | Only option 5b |
| `window_stack_push`, `window_stack_pop` | yes | `pebble.h:6183`, `6188` | Transitions (item 8) |
| `window_long_click_subscribe` | yes | `pebble.h:6128` | The long-press shortcut (item 4) |
| `ACTION_BAR_WIDTH`, `graphics_fill_circle` | yes | `pebble.h:8243`, `4467` | Not used (items 9, 13) |
| `app_glance_add_slice` | yes | `pebble.h:3693` | The glance at ExtraLarge (item 2) |
| Gothic fonts | 09, 14, 14B, 18, 18B, 24, 24B, 28, 28B | `pebble_fonts.h:4–12` | No Gothic 36 (A2) |

Every missing API has a fallback, so none of the proposals needs `PBL_API_EXISTS`.

### How the screenshots were made

- **Current app** ([current-1](ui-review/current-1-home-steps-sleep-rhr.png), [current-2](ui-review/current-2-still-accuracy-menu.png), [current-3](ui-review/current-3-app-glance.png)):
  - The real app with the prototype's "Demo: 100 days" data, on the emery emulator.
  - Each screen was taken at Medium, Large and ExtraLarge: home, page 1 of each metric, the sleep accuracy page, the menu and the launcher.
- **Proposed layouts** ([proposed-1](ui-review/proposed-1-home.png) to [proposed-4](ui-review/proposed-4-accuracy-menu-saving-paused.png)):
  - A throwaway text-fit app, not committed, as the prompt allows.
  - It renders the screens of §7 with the type scale of [§3](#3-type-scale-and-measured-fits) and lays every element out from `graphics_text_layout_get_content_size` (16 screens × 3 sizes).
  - Every measurement is logged in [textfit-log.txt](ui-review/textfit-log.txt).
  - Charts are hatched boxes labelled with their height and the minimum they need.
  - Arrows mark "more" where a ContentIndicator would be.

---

## 2. Checklist

### Item 1. Type scale

**Current design:**
- §7 says "system Gothic fonts".
- §7.2: "line 1 = label (left) and the trend qualifier (right, grey, Gothic 14); line 2 = the rounded weekly value (Gothic 24 bold)"; Trends only uses "Gothic 18 bold".
- D-54: "Text-heavy pages (accuracy, About) use Gothic 18; data screens keep the mockup sizes".
- In the code, Gothic 14 is also used for the header meta, subs, footers, axis labels, the still-time legend and menu subtitles (§1).

**Findings:**
- A1: 28 for items read at a glance, at least 18 for smaller ones. The home qualifier, subs and footers are 14 (A5).
- A2: the system's smallest text at emery's default Large (A3) is the Gothic 18 caption. Apps can't go above Gothic 28 (no Gothic 36).
- A4: the official examples use 14 only for status-bar-level text.
- B3: apps get no automatic scaling, so each role needs a font per Text Size.

**Options:**
- (a) **One scale for all sizes**, with 14 raised to 18. Simple, but it ignores Medium and ExtraLarge (item 2).
- (b) **A scale per Text Size modelled on A2**, capped at 28 and measured. Recommended.
- (c) **Add a custom 36 font resource for ExtraLarge.** Not proposed: you asked to be consulted first, and nothing measured needs it.

**Recommendation:** (b), the table in [§3](#3-type-scale-and-measured-fits) (D-90, replaces D-54).
- Gothic 14 remains only for chart labels at Medium, where it equals the system caption (A2).
- The Trends only home value grows from 18 Bold to 24 Bold, so it reads like the standard value. This touches the look of D-26 (yours), but not its layout: please check it in [proposed-1](ui-review/proposed-1-home.png).

### Item 2. Text Size support

**Current design:**
- §7.2: "Four rows of 48 px (native)".
- §2 lists `preferred_content_size()` but nothing uses it.
- Every page is drawn at fixed mockup positions ([pages.c:1–2](../src/c/ui/pages.c#L1-L2)).

**Findings:**
- B1: read the setting once at launch; it doesn't change while the app runs.
- B2: on emery, the three choices give Medium, Large and ExtraLarge.
- B5: row heights and layouts must come from measured text.
- Measured with the type scale of §3:

  | Screen | Medium | Large | ExtraLarge |
  |---|---|---|---|
  | Home, standard | 220 px of 228: fits | 226: fits | 258: scrolls 30 px |
  | Home, learning (day 3) | 220 | 226 | 330: the meta and two qualifiers move to their own lines |
  | Home, Trends only | 220 | 210 | 286: "18 nights to your range" wraps |
  | Detail page 1: chart height (minimum) | 118 px (all fit) | 108 (all fit) | Steps 92 (70): fits. Sleep 68 (84), resting HR 20 (60), still time 68 (100): split |
  | Accuracy, sleep (longest text) | 1 screen | 2 | 3 |
  | Saving screen | 121 px | 153 (title on 2 lines) | 165 |
  | Paused screen | 114 | 118 | 154 |
  | App Glance in the launcher | fits | fits | **cut**: "≈8.4k steps · ≈7 h …" |

**Options for ExtraLarge:**
- (a) **Taller rows and a scrolling home.** It scrolls 30 px when the selection reaches Still time; the MenuLayer centres the selection (D4).
- (b) **A smaller XL scale so home fits.** This needs labels at 18 and values at 24, so ExtraLarge would look almost like Medium and defeat the setting.
- (c) **Two screens of two metrics.** This breaks the one-list home.

**Options for the glance at ExtraLarge** (the launcher draws it; the app sets the text through `app_glance_add_slice`):
- (a) **A shorter sleep value** at ExtraLarge, "≈8.4k steps · ≈7.5 h", if it fits. Wording only (Claude).
- (b) **Steps only** at ExtraLarge, "≈8.4k steps a day". This changes what D-34 shows (yours).
- (c) **Leave it cut.**

**Recommendation** (D-91):
- **Follow the setting:**
  - Read it once at launch. Small, which emery doesn't offer (B2), uses Medium.
  - Lay out every screen from layer bounds and measured text.
  - Home rows get their height from their text; there are no fixed pixel rows.
- **At ExtraLarge** (option a):
  - Home scrolls.
  - The header meta and a row's qualifier move to a line of their own when they don't fit beside the title or label (measured, as in [proposed-1](ui-review/proposed-1-home.png)).
  - Trends only words wrap.
- **The glance at ExtraLarge:**
  - Phase 2 tries (a) in the launcher.
  - If (a) doesn't fit, I propose (b). **(b) needs your decision** (D-34).
  - The Saving screen fits at every size.

### Item 3. Home list

**Current design:**
- §7.2 and D-31: "The selected row is the accent colour with black text, as in Pebble menus".
- Built as custom-drawn fixed rows (§1).

**Findings:**
- D4: a MenuLayer brings the selection motion, button repeat and centring, and a new press restarts the motion without queueing.
- D10: it also brings touch.
- The custom rows have none of these and cannot scroll, which ExtraLarge needs (item 2).

**Options:**
- (a) **A MenuLayer** with custom `draw_row`, rows sized by `get_cell_height` from measured text, and the header in a separate layer above it. Recommended.
- (b) **Keep the custom rows** and add scrolling, repeat, motion and touch by hand.

**Recommendation:** (a) (D-92).
- **Header:** stays fixed while the list scrolls.
- **Selection:** stays green with black text (`menu_layer_set_highlight_colors`, `pebble.h:8033`, as the menu already does). Separators are drawn as now.
- **Other states:** the paused, health-off and loading screens stay custom layers, shown instead of the list.

### Item 4. Menu access

**Current design:** §7.1 and §7.7 say "long-press Select opens the menu" (D-32, Claude). The only hint is "Hold Select for the menu", and only on the paused and health-off screens ([home.c:79–82](../src/c/ui/home.c#L79-L82)).

**Findings:**
- C6: a long press is harder to discover; the core-experience guide prefers a single press on "…".
- C5: any button action users wouldn't expect must be visible on screen.
- With the Options row, home measures 254, 256 and 293 px at Medium, Large and ExtraLarge ([proposed-1](ui-review/proposed-1-home.png), last row of the sheet).

**Options:**
- (a) **Keep the long press only.** No space cost, but hidden on the normal home.
- (b) **An "Options" row under the four metrics.** Recommended. Select on it opens the menu.
  - At launch it sits just under the fold (8 px visible at Medium, 2 at Large). Down past Still time scrolls it in (D4).
  - The four metrics keep the first screen at Medium and Large.
- (c) **"Options" as the first row**, like the action item on top of the system Notifications and Alarms lists.
  - Visible at launch, but it pushes Still time below the fold at Medium and Large.
  - Home would no longer open on a metric, against DESIGN.md §7's "weekly first" (brief §6.2).
- (d) **A "…" in the header**, as in Music (C4, C6). Not workable: Select already opens the selected metric, so "…" would need its own button.

**Recommendation:** (b), and keep the long press as an unmarked shortcut (D-93).
- On the paused and health-off screens Select has nothing else to do, so it opens the menu at once, with the hint "Select: options" ([proposed-4](ui-review/proposed-4-accuracy-menu-saving-paused.png), Paused).
- **Needs your decision:** D-32 is mine to change, but you asked to see this.

### Item 5. Detail pages: motion

**Current design:**
- §7.1: "Up/Down move between pages (week → longer trend → 'How accurate is this?')". D-32: "detail pages scroll".
- Built as an instant redraw ([detail.c:14–19](../src/c/ui/detail.c#L14-L19)).

**Findings:**
- D6: Health pages whole cards vertically with Moook soft (≈264 ms), and a new press stops the running animation.
- D5: `scroll_layer_set_paging(true)` (`pebble.h:7486`) moves one frame per press with Moook. Paging and the top and bottom shadow can't be combined.
- D2: Moook isn't exported. A replica needs a custom `AnimationImplementation` with the frame tables. The source is Apache-2.0, which may be used in this AGPL-3.0 project with attribution ([LICENSE](../LICENSE)).
- D10: a ScrollLayer gets touch.

**Options:**
- (a) **One ScrollLayer per detail window, with paging.** Recommended.
  - Each page is a child layer one screen tall (228 px), stacked.
  - Motion is the OS's Moook, as in the system; the ScrollLayer handles repeat and touch.
  - Ends: nothing happens (item 7). There's no way to add a bounce.
  - The arrow is the ScrollLayer's ContentIndicator (`pebble.h:7499`). Configured with `times_out = false` and `alignment` (`pebble.h:7511–7520`), it can keep today's spot at the right end of the footer line, so layouts don't change.
- (b) **A custom spawn:** the old page slides out while the new one slides in, with a Moook-soft replica as in Health (D6).
  - Full control: a bounce at the ends (D7), the 10× debug flag works, and only two pages are drawn per frame.
  - Costs: the frame tables (attribution), touch through `swipe_recognizer_create` (`pebble.h:5840`), and our own interruption handling.

**Recommendation:** (a) (D-94).
- Less code, and the motion, touch and repeat are the system's own, so they behave like other scroll views.
- **Interruption** is the ScrollLayer's. Phase 3 checks it with presses 50 ms apart. If it queues presses or stops between pages, I switch to (b) and tell you.
- **The ContentIndicator:**
  - It shows "more below" on every page but the last.
  - There is no "more above" arrow: C5 says previous and next need no hint, and there's no free spot at the top without moving the header.

### Item 6. Detail pages: overflow

**Current design:**
- D-30: "Each detail ends with a 'How accurate is this?' page".
- The accuracy text is drawn from y = 30 down with no limit ([pages.c:52](../src/c/ui/pages.c#L52)). It fits today only because the size never changes.

**Findings:**
- Sleep accuracy measures 2 screens at Large and 3 at ExtraLarge. In round 1, resting HR accuracy measured 2 at ExtraLarge.
- At ExtraLarge, the charts on page 1 of sleep, resting HR and still time fall below their minimum (item 2).
- Scrolling text inside a paged view would fight the Up/Down page navigation (prompt item 6).
- Proposed minimum chart heights, from what each chart must show:
  - **Sleep:** 84 px, 7 bars of 10 px with 2-px gaps.
  - **Steps:** 70 px, so the 1,000-step zone band stays about 6 px tall.
  - **Resting HR:** 60 px, about 4 px per bpm over the usual span.
  - **Still time:** 100 px, the 28-px timeline, its axis and the legend.

**Options:**
- (a) **A page always fits one screen;** what doesn't fit becomes more pages. Recommended.
- (b) **Pages scroll inside the pager.** Rejected: Up/Down can't mean both "scroll" and "next page".
- (c) **Shrink fonts on long pages.** Rejected: it undoes the Text Size setting.

**Recommendation:** (a) (D-95).
- **Text** splits at paragraph boundaries (the `\n` in `text.c`), and inside a paragraph only if that paragraph alone is taller than a screen.
- **Charts:** a page whose chart would fall below its minimum splits into a text page (header, headline, sub) and a chart page (header, chart, axis, footer). See [proposed-2](ui-review/proposed-2-details.png) and [proposed-3](ui-review/proposed-3-details-chart-pages.png).
- **Page count:** measured when the detail opens, and again if the data or settings change while it's open (the current page is kept, clamped).
- The About page stays a free-scrolling ScrollLayer in its own window: it isn't paged, so nothing fights (D5).

### Item 7. Ends of the page sequence

**Current design:** Up on the first page and Down on the last do nothing ([detail.c:14–19](../src/c/ui/detail.c#L14-L19)). §7 doesn't say.

**Findings:**
- Health's first card pops the window on Up (D6).
- The cards example bounces at the end (D7).
- C5: Back always goes back one window, and Up/Down mean previous and next.

**Options:**
- (a) **Nothing.** Recommended.
- (b) **A small bounce** (D7). Needs option 5b.
- (c) **Wrap around.** Disorienting: the accuracy page would lead straight back to the week.
- (d) **Up on the first page goes back**, as in Health. That makes Up mean Back on one page only, against C5.

**Recommendation:** (a), part of D-94.
- The ContentIndicator already shows when nothing is below.
- Back is the only way out, as everywhere else.
- Home's MenuLayer doesn't wrap either.

### Item 8. Window transitions

**Current design:**
- Home, detail, menu and About are pushed with `window_stack_push(…, true)` ([detail.c:48](../src/c/ui/detail.c#L48), [menu.c:229](../src/c/ui/menu.c#L229), [about.c:42](../src/c/ui/about.c#L42), [home.c:139](../src/c/ui/home.c#L139)), and Back pops them with the system's animation.
- The wakeup's Saving window is pushed without animation ([saving.c:78](../src/c/ui/saving.c#L78)).

**Findings:** D3: animated push and pop slide with Moook (≈231 ms), and apps can't set custom transitions.

**Options:** none worth weighing; the design already complies.

**Recommendation:** keep it (part of D-96).
- Home → detail, home → menu (the Options row or the long press) and menu → About push animated, and Back pops animated.
- The Saving window stays unanimated: it's the first window of a wakeup launch at night and nothing precedes it.

### Item 9. Action button (semicircle)

**Current design:** none drawn, and §7 has none.

**Findings:**
- C1–C2: the semicircle means "Select opens actions for this content", an ActionMenu. Use it there and nowhere else.
- Where Select goes today, and under these proposals:

  | Screen | Select |
  |---|---|
  | Home rows | open a detail window |
  | Home "Options" | open the menu window |
  | Detail pages | nothing |
  | Menu toggles | switch in place, with a visible checkbox (D-53) |
  | Menu: Sync and Last wakeup rows | nothing (status) |
  | Menu: About | open the About window |
  | About | nothing |
  | Paused and health-off screens | open the menu |

  None of these opens actions on the content.
- The two toggles are one press each now. An ActionMenu would make them two presses and hide the state until opened.
- The Prototype rows that cycle values (data source, age group, steps target) could be ActionMenus, but they go before a release (D-56).

**Recommendation:** no semicircle, no ActionMenu and no action bar anywhere (D-97). **No screen needs one.**

### Item 10. Motion on data

**Current design:** no motion at all, so no motion on data either.

**Findings:**
- D9: fast animations draw attention to information that changes.
- DESIGN.md §7's principles ("weekly first …; no scores; rounded values …; neutral words") and brief §6.2 and §6.6, which the prompt sums up as neutral and calm, with no attention-grabbing emphasis on numbers.
- Animated values would also cost battery (D9).

**Options:**
- (a) **No count-ups, growing bars or animated value changes**; motion only for navigation. Recommended.
- (b) **A brief settle of the chart on page entry.** It adds continuity, but it draws the eye to the numbers.

**Recommendation:** (a), part of D-96. I agree with the prompt's recommendation and see no case against it. **Needs your decision**, as the prompt asks.

### Item 11. Battery

**Current design:**
- No animation, and no UI timer.
- The Saving and loading screens redraw only when progress changes ([saving.c](../src/c/ui/saving.c)).
- Every page recomputes its chart in its update proc, for example the 90 nights of resting HR and the dominant state of each pixel of the still-time timeline ([pages.c](../src/c/ui/pages.c)).

**Findings:**
- D9: animate only in response to user actions.
- With ScrollLayer paging (item 5), each of the ≈7 frames of a page change redraws the visible pages. Recomputing charts per frame is what the prompt's item 11 warns about.

**Recommendation** (part of D-96):
- No looping or idle animation, and no timers for motion.
- The Saving screen stays static apart from its progress bar.
- **Charts:** each page computes its chart geometry once, when the detail lays out its pages (and again if the data changes). The update proc only draws from that, so a transition costs drawing, not computing.

### Item 12. Touch

**Current design:** nothing; touch is off by default for apps (D10).

**Findings:**
- D10: with `app_touch_navigation_enable(true)` (`pebble.h:1045`), taps and swipes on a MenuLayer or ScrollLayer become button events. Custom layers get nothing.
- The installed SDK also has tap, pan and swipe recognizers (`pebble.h:5821–5840`) and `window_attach_recognizer` (`pebble.h:6015`).

**Options:**
- (a) **Opt in.** With items 3 and 5, every navigable screen is a MenuLayer or a ScrollLayer. Recommended.
- (b) **Stay opted out.** Buttons only.

**Recommendation:** (a) (D-98).

| Screen | Touch on | Touch off (setting, or `touch_service_is_enabled()` false) |
|---|---|---|
| Home (MenuLayer) | swipe moves the selection and scrolls; a tap on a row acts as Select | buttons |
| Detail (ScrollLayer, paging) | a vertical swipe pages | buttons |
| Menu (MenuLayer) | as home; a tap toggles | buttons |
| About (ScrollLayer) | swipe scrolls | buttons |
| Paused, health-off | a tap opens the menu (a tap recognizer) | Select |
| Loading, Saving | nothing | nothing |

- No screen shows a touch-specific hint, so `touch_service_is_enabled()` isn't needed. *Corrected in Phase 2:* `window_set_touch_bridge_disabled()` is needed, because the header says a window's own recognizers get touches only with the bridge off; home turns it off on the paused and health-off screens, where the tap recognizer works, and back on for the list.
- Whether a gesture maps to Back, and how paging feels under a finger, can only be settled on the watch: spike S10.

### Item 13. Left-Handed Mode

**Findings:** C3: only relevant with an action bar or a semicircle. Neither exists (item 9), and both APIs are missing from the installed SDK (§1).

**Recommendation:** nothing to do (part of D-97). If an action bar is ever added, use `action_bar_layer_set_follows_orientation` once the SDK has it.

### Item 14. Dark mode

**Current design:** D-48 (yours): "No dark mode in v1; add it once PebbleOS exposes a system dark mode to apps. Colours go through theme tokens (`theme.c`) so a dark theme is a token swap". Revisit when "PebbleOS ships a system dark mode with an app API".

**Findings:**
- E: `dark_mode_service_peek` and its subscribe and unsubscribe functions exist on PebbleOS `main` (SDK revision 113).
- They aren't in the installed SDK (API 5.110, §1). The trigger is half met: the OS has it, our SDK doesn't.
- The tokens exist ([theme.h](../src/c/theme.h)). Black text on the accent would stay, at the same contrast as today (D-31).

**Options:**
- (a) **Keep D-48 as it is.** Nothing changes now.
- (b) **Follow the system setting once an SDK with the service is installed.**
  - At launch `dark_mode_service_peek()` picks the light or dark token set, and a subscription redraws on change while the app is open.
  - Light stays the default.
  - Nothing to build until the SDK update.
- (c) **An app setting "Dark" on the phone page now**, independent of the system. Works today, but it adds a setting that can disagree with the system, which D-48 avoided.

**Recommendation:** (b), as a sharper trigger for D-48: "an installed SDK has `dark_mode_service` (API 5.113)". **Needs your decision.**

### Item 15. Consistency check

C5: Back always goes back, Up/Down always mean previous/next or scroll, and every non-obvious action is visible on screen.

| Screen (§7, mockup) | Back | Up/Down | Hidden or unclear actions today | Proposed |
|---|---|---|---|---|
| Home (§7.2, 1-home--1/2/3) | exits | selection | long-press Select for the menu, not shown (C6) | Options row (item 4) |
| Paused, health-off (§7.8, §7.9, 1-home--4) | exits | nothing | "Hold Select for the menu": shown, but a long press | Select opens the menu, hint "Select: options" |
| Loading ("Reading your data…") | exits | nothing | none | unchanged |
| Detail pages (§7.3–§7.6, 2-*, 3-*, 4-*) | home | pages | a hand-drawn ▾ (fine); "Back: home" on accuracy pages hints a button that needs none (C5) | ContentIndicator ▾; drop "Back: home" (D-94) |
| Menu (§7.7, 5-…--1) | home | rows | none: checkboxes show state; status rows say what they are | unchanged; type scale |
| About | menu | scrolls | none | unchanged; type scale |
| Saving (§7.11, 5-…--2) | ends the run early (D-89) | nothing | none | unchanged |

After the changes, every button means the same everywhere, and the only unmarked action is the optional long-press shortcut.

---

## 3. Type scale and measured fits

Fonts are Gothic; B = bold. A2's system scale is in brackets where a role has a system counterpart. Medium is "Smaller", Large "Default" and ExtraLarge "Larger" on emery (B2).

| Role | Where | Medium | Large | ExtraLarge | Today |
|---|---|---|---|---|---|
| Screen title | home "Last 7 days", detail titles, menu header, accuracy title | 18B [header 18B] | 24B [24B] | 28B [28B] | 18B |
| Header meta | date range, "Last 7 nights", "3 days so far" | 18 [caption 14, raised to A1's minimum] | 18 [18] | 24 [24] | 14 |
| Row label and qualifier | home line 1 | 18 | 18 | 24 | 14 |
| Row value, numbers | home line 2 | 24B [title 24B] | 28B [28B] | 28B [36B: not available] | 24B |
| Row value, words | Trends only and learning home line 2 | 24B | 24B | 28B | 18B (Trends only), 24B (learning) |
| Detail headline, numbers | page 1 | 28B | 28B | 28B | 28B |
| Detail headline, words; centred titles | Trends only page 1; Saving, Paused, health-off | 24B | 28B | 28B | 24B |
| Sub and headline suffix | under the headline; "a night" | 18 | 18 | 24 | 14 (sub), 18 (suffix) |
| Footer | page footers | 18 | 18 | 24 | 14 |
| Chart labels | axis ticks, day letters, "90 nights ago", still-time legend | 14 [caption 14] | 18 [18] | 18 [24: kept at 18 for chart room] | 14 |
| Body | accuracy pages, About, sleep page 2 sentence | 18 [body 24B] | 24 [28] | 28 [36: not available] | 18 |
| Menu title, Options row | menu rows | 24B [24B] | 24B [24B] | 28B [28B] | 24B |
| Menu subtitle | menu rows, wrapping to at most 2 lines | 18 [18] | 24 [24] | 28 [28] | 14 |
| Hint | "Select: options" | 18 | 18 | 24 | 14 |

Why the scale departs from the system's in three places:
- **Row labels at Large stay at 18, not the system's 24 for menu subtitles.** Measured line heights equal the font size (a Gothic 24 line is 24 px), so 24 would make each row 2 + 24 + 28 + 2 = 56 px. Home would then need 26 + 4 × 56 = 250 px, and would no longer fit at emery's default size.
- **Body text at Medium is 18, not 24B.** Medium is the "Smaller" choice. At 18, every accuracy page fits one screen (measured), as D-54 intended.
- **Chart labels at ExtraLarge stay at 18.** That keeps the steps chart on page 1 (92 px against 70).

**Measured fits** (all from [textfit-log.txt](ui-review/textfit-log.txt); "w" is the text width against the 184 px between the 8-px margins):

| Screen | Medium | Large | ExtraLarge |
|---|---|---|---|
| Home row height | 50 (3 + 18 + 24 + 5) | 50 (2 + 18 + 28 + 2) | 57 (2 + 24 + 28 + 3) |
| Home, header + rows | 20 + 200 = 220: fits | 26 + 200 = 226: fits | 30 + 228 = 258: scrolls |
| Home, learning | 220 | 226 ("learning your usual" w108 beside its label) | 54 + 276 = 330: "Last 7 days" w104 + "3 days so far" w85 don't fit on one line; two qualifiers move to a third line |
| Home, Trends only | 220 | 210 ("18 nights to your range" w172) | 286 ("18 nights to your range" w155 on 2 lines) |
| Home with the Options row | 254 | 256 | 293 |
| Steps page 1: chart (min 70) | 118 | 108 | 92: fits |
| Sleep page 1 (min 84) | 118 | 108 | 68: split, text page 86 px and chart page 124 |
| Resting HR page 1 (min 60) | 118 | 108 (sub w181: tight) | 20: split, the meta and the 2-line sub take 134 px; chart page 100 |
| Still time page 1 (min 100) | 118 | 108 | 68: split, chart page 124 |
| Sleep accuracy | 1 screen | 2 | 3 |
| Menu row heights | 51; 69 with a 2-line subtitle ("Yesterday 04:00 · phone not reached") | 53; 77 (About, Last wakeup) | 62; 90 (four rows) |
| Saving, Paused | 121, 114 | 153, 118 | 165, 154 |

Not covered by the text-fit app: the page 2s (12-week trends), the About page, the resting HR elevation note and the health-off screen. They follow the same rules, and Phase 2 measures them in the real app.

---

## 4. Motion spec

All durations come from the findings (D1–D6); the app sets none. "OS" means the system component does it.

| Interaction | Mechanism | Duration and curve | Interrupted (a press mid-motion) | Touch (item 12) |
|---|---|---|---|---|
| Home: Up/Down | MenuLayer (D4) | OS: highlight 100 ms ease-out, then 250 ms ease-out (≈350 ms); the list centres the selection, clamped; holding repeats every 100 ms | OS restarts from where it was headed; nothing queued (D4) | swipe moves and scrolls; a tap acts as Select |
| Home → detail, Options → menu, menu → About | `window_stack_push(w, true)` (D3) | OS Moook ≈231 ms, slides in from the right | OS (observed in Phase 3) | a tap on the row |
| Back from detail, menu or About | system pop (D3) | OS Moook ≈231 ms, slides in from the left | OS | Back button (S10: is there a gesture?) |
| Detail: Up/Down | ScrollLayer with paging (D5), pages 228 px tall | OS Moook, one page per press (≈231 ms) | OS; checked in Phase 3 with presses 50 ms apart. Fallback: option 5b | vertical swipe |
| Detail: Up on the first page, Down on the last | ScrollLayer stops | none | n/a | n/a |
| "More below" arrow | ContentIndicator, `times_out = false` | appears and disappears with the page; no motion | n/a | n/a |
| About: Up/Down | ScrollLayer (D5) | OS: 32 px per press, 250 ms ease-in-out, ease-out for a press mid-animation; repeat 100 ms | OS: smooth | swipe scrolls |
| Menu toggle | the checkbox redraws | none | n/a | a tap toggles |
| Values and charts | none (item 10) | none | n/a | n/a |
| Saving and loading screens | the progress bar redraws on progress | none | n/a | n/a |
| Wakeup launch | Saving window pushed without animation | none | n/a | n/a |

---

## 5. Mockup changes needed

The canvas is outside the repo, so these are instructions, not redrawn images. Each is backed by an emulator screenshot.

1. **Home (1-home--1, --2, --3):**
   - Label, qualifier and header meta in Gothic 18 (were 14).
   - Trends only value in 24 Bold (was 18 Bold).
   - Rows 50 px at Medium and Large (were 48).
   - Draw the reference board at Large, emery's default (A3).
   - If item 4 is approved, an Options row under Still time, just below the fold.
   - Add an ExtraLarge board with home scrolled and the learning state, its meta and two qualifiers on their own lines ([proposed-1](ui-review/proposed-1-home.png)).
2. **Insights paused (1-home--4):** hint "Select: options" instead of "Hold Select for the menu"; title 28 Bold at Large ([proposed-4](ui-review/proposed-4-accuracy-menu-saving-paused.png)).
3. **Details (2-details, 3-trends-only-details):**
   - Sub and footer in Gothic 18, axis labels 18 at Large.
   - The ▾ stays at the footer's right (now the system ContentIndicator).
   - Add an ExtraLarge board with the text page and chart page of sleep, resting HR and still time ([proposed-2](ui-review/proposed-2-details.png), [proposed-3](ui-review/proposed-3-details-chart-pages.png)).
4. **Accuracy (4-trend-and-accuracy-pages--3):**
   - Body Gothic 24 at Large; remove "Back: home".
   - Sleep accuracy over 2 pages at Large and 3 at ExtraLarge, split at paragraphs, with ▾ ([proposed-4](ui-review/proposed-4-accuracy-menu-saving-paused.png)).
   - The page 2s (4-…--1 and --2) take the type scale after Phase 2 measures them.
5. **Menu (5-menu-wakeup-glance--1):**
   - Header 24 Bold at Large; subtitles Gothic 24 at Large ("These metrics and their limits" wraps to 2 lines).
   - The board caption "Hold Select on home for the menu" becomes "Options on home opens the menu (or hold Select)".
6. **Saving (5-…--2):** title 28 Bold at Large, on two lines ("Saving today's / data…").
7. **App Glance (5-…--3):** add the ExtraLarge text chosen in item 2 ([current-3](ui-review/current-3-app-glance.png) shows the cut).
8. **Board 1-home caption:** "Select opens a metric, hold Select for the menu" becomes "Select opens a metric; Options at the bottom opens the menu".

---

## 6. Decisions waiting for you

1. **Item 4, menu access (D-93):** the Options row under the four metrics, with the long press kept as a shortcut, and Select opening the menu on the paused and health-off screens.
2. **Item 10, no motion on data (D-96):** recommended, as the prompt proposed.
3. **Item 14, dark mode (D-48, yours):** (a) keep, (b) follow the system once an SDK has `dark_mode_service` (recommended), or (c) an app setting now.
4. **Item 2, the App Glance at ExtraLarge (D-34, yours):** a shorter sleep value if it fits. If not, steps only at ExtraLarge (needs your yes), or leave it cut.
5. **Item 1, Trends only home value from 18 Bold to 24 Bold:** touches the look of D-26 (yours). Shown in [proposed-1](ui-review/proposed-1-home.png).
6. **The linker warning.** Every SDK 4.44 build, including a stock project, prints `ld: warning: … has a LOAD segment with RWX permissions` (from the SDK's linker script). The acceptance asks for zero warnings. Options:
   - add `-Wl,--no-warn-rwx-segments` to the link flags in `wscript`, with a comment;
   - or accept the one SDK warning and report it.

   I'd add the flag; the compiler warnings are already zero.

## 7. Proposed decision log entries and spikes (Phase 2)

| ID | Decision | By |
|---|---|---|
| D-90 | Type scale per Text Size (§3 of this review); replaces D-54 | Claude |
| D-91 | Follow the Text Size setting: read once at launch, Small as Medium; every layout from bounds and measured text. At ExtraLarge home scrolls, and the meta and qualifiers take their own line when they don't fit | Claude |
| D-92 | Home is a MenuLayer with custom rows and a fixed header layer; selection green with black text (D-31) | Claude |
| D-93 | "Options" row under the metrics opens the menu; long press kept as a shortcut; Select opens the menu on the paused and health-off screens | Claude, pending your decision |
| D-94 | Detail pages: one ScrollLayer with paging; every page one screen; nothing at the ends; ContentIndicator for "more below"; no "Back: home" | Claude |
| D-95 | Overflow: text splits at paragraphs; a chart below its minimum splits page 1 into a text page and a chart page; page count measured when the detail opens | Claude |
| D-96 | Motion is only the system's (window push and pop, MenuLayer, ScrollLayer); none on data; no idle animation; charts computed once per page layout | Claude, item 10 pending your decision |
| D-97 | No action button, ActionMenu or action bar; Left-Handed Mode does not apply | Claude |
| D-98 | Opt in to touch navigation; a tap recognizer on the paused and health-off screens | Claude |
| D-99 | App Glance text at ExtraLarge | Claude (wording) / you (if steps only) |
| D-48 | Revisit trigger: an installed SDK with `dark_mode_service` | yours |

| Spike | Question | Method |
|---|---|---|
| S10 | Touch on the Time 2: swipes on home, the pager and the menu; a tap on rows; is any gesture Back; accidental input | Use each screen for a day with touch on |
| S11 | Text Size on the Time 2: readability at Medium, Large and ExtraLarge, the ExtraLarge glance in the real launcher | Each size for a day; photos of the screens |
| S12 | Paging on the Time 2: smoothness with the charts, and presses mid-transition | Flip through every detail quickly with the debug log of frame times |

## 8. Deviations from the prompt, and open questions

- **Numbering:**
  - DESIGN.md is at v1.12, so Phase 2 makes v1.13, not v1.3.
  - §7.11 is the daily wakeup, so the new sections become §7.12 "Motion and transitions" and §7.13 "Type scale and Text Size".
  - Decision entries start at D-90, since D-51 to D-89 exist.
- **The 10× debug flag has nothing to slow** under these proposals: every animation is the system's (MenuLayer, ScrollLayer paging, window push and pop), and an app can't change their durations.
  - Phase 3 checks the OS motion at normal speed instead: end states, presses 50 ms apart, and screenshots for half-drawn screens.
  - If you prefer option 5b for the detail pages, the flag applies to that transition.
- **The current app's screenshots are identical at all three sizes** (image diff), so the size-specific evidence comes from the throwaway text-fit app. Its screenshots and log are committed; the app itself isn't.
- **Phase 0 produced no separate files.** Its inventory is §1 of this review, committed with Phase 1.
- **A tooling note from the test:** the emulator's log stream dropped every time a long log line with a curly apostrophe was logged. Cutting logged text at a character boundary fixed it, which suggests a line cut inside a multi-byte character breaks the stream. The real app logs short ASCII lines, so this is only a caution.
- **Open question:** whether you want "Options" or another word ("Settings", "More") on the home row.
