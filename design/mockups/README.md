# Joie de vivre — mockup exports

Exported on 8 December 2026 from the Design canvas (claude.ai, private) for **DESIGN.md v1.2**. The canvas is the source of truth: when it changes, re-export this folder. DESIGN.md is the spec; these images illustrate it. Where they disagree, DESIGN.md wins.

## Scale, fonts and colours

- Watch screens are drawn at **2×**: a 400×456 px image is the 200×228 px Pebble Time 2 (`emery`) display. Halve every pixel position and size in `html/` to get native values.
- The mockups use Roboto Condensed as a stand-in for Pebble's system Gothic fonts. Approximate mapping (confirm on the emulator): 22–26 px → `GOTHIC_14`; 32–36 px bold → `GOTHIC_18_BOLD`; 40–44 px bold → `GOTHIC_24_BOLD`; 52 px bold → `GOTHIC_28_BOLD`.
- Colours are Pebble palette values: `#00AA55` = `GColorJaegerGreen` (accent; black text on it), `#AAAAAA` = `GColorLightGray` (bands, separators), `#555555` = `GColorDarkGray` (secondary text), plus black and white.
- All numbers on the screens (7.4k, 54 bpm, dates) are example data.

## Folders

- `screens/`: one PNG per screen. Watch screens without the bezel (400×456); phone pages at 390×844.
- `boards/`: each canvas board as a whole, with the captions that explain the screens.
- `html/`: static HTML of each board, with exact positions and colours as CSS (absolute positioning in 2× px). Opens in any browser; the fonts load from Google Fonts.

## Screen index

| File in `screens/` | Screen | DESIGN.md |
|---|---|---|
| `1-home--1-home.png` | Home, standard | §7.2 |
| `1-home--2-home-trends-only.png` | Home, Trends only | §7.2, §4.7 |
| `1-home--3-learning-first-days.png` | Learning state (day 3) | §7.8 |
| `1-home--4-insights-paused.png` | Insights paused | §7.8 |
| `2-details--1-steps.png` | Steps detail, page 1 | §7.3 |
| `2-details--2-sleep.png` | Sleep detail, page 1 | §7.4 |
| `2-details--3-resting-heart-rate.png` | Resting HR detail, page 1 | §7.5 |
| `2-details--4-still-time.png` | Still time detail, page 1 | §7.6 |
| `3-trends-only-details--1-steps.png` | Steps detail, Trends only | §7.3, §4.7 |
| `3-trends-only-details--2-sleep.png` | Sleep detail, Trends only | §7.4, §4.7 |
| `3-trends-only-details--3-resting-heart-rate.png` | Resting HR detail, Trends only | §7.5, §4.7 |
| `3-trends-only-details--4-still-time.png` | Still time detail, Trends only | §7.6, §4.7 |
| `4-trend-and-accuracy-pages--1-steps-page-2.png` | Steps, 12-week trend | §7.3 |
| `4-trend-and-accuracy-pages--2-sleep-page-2.png` | Sleep, time in bed and 12-week trend | §7.4 |
| `4-trend-and-accuracy-pages--3-sleep-page-3.png` | "How accurate is this?" (pattern for every metric) | §7.4, D-30 |
| `5-menu-wakeup-glance--1-menu.png` | Menu (long-press Select) | §7.7 |
| `5-menu-wakeup-glance--2-daily-wakeup-default-04-00.png` | Saving screen during the daily wakeup | §7.8, D-37 |
| `5-menu-wakeup-glance--3-app-glance-in-the-launcher.png` | App Glance in the launcher | §7.10 |
| `6-phone-settings--1-settings.png` | Phone settings page, top | §8, §9.2 |
| `6-phone-settings--2-sync-storage-and-export.png` | Phone settings page, sync, storage and export | §9.1, §9.3 |

## Not drawn (build from DESIGN.md text)

Steps page 3 and the other accuracy pages, resting HR page 2, still-time pages 2 and 3, the opt-in resting HR elevation note, the fixed-zone inputs on the phone, export part 2, and the first-run "Turn on Pebble Health" message.
