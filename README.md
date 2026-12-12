# Baseline

A Pebble Time 2 (`emery`) watchapp that shows weekly trends for four core health
metrics (steps, sleep, resting heart rate and still time) against your personal
baseline. The spec is [DESIGN.md](DESIGN.md), and the decisions behind it are in
[docs/decisions.md](docs/decisions.md).

## Documentation for users

For people who wear the watch or work with its exports (all in [docs/user/](docs/user/)):

- [What Baseline shows, and when](docs/user/METRICS.md): every value, word and
  message on the watch, the rules and thresholds behind them, and how long each
  metric takes to learn your baseline.
- [Export formats](docs/user/EXPORT-FORMATS.md): the summary CSV and the full
  archive JSON, field by field, and how to read them.
- [The evidence brief](docs/user/pebble-health-evidence-brief.md): the research
  behind the four metrics, and why they are shown the way they are.

## Status

A prototype. Where it stands and what comes next: [docs/STATUS.md](docs/STATUS.md).

## The prototype menu

The menu (the Options row at the bottom of home, or hold Select) has a **Prototype** section that stands in
for the phone settings page: data source (demo 100 days, demo first days, this
watch), age group, fixed zone, hide nights, resting-HR note, **Test wakeup**
(a wakeup in 90 s: close the app and wait for the saving screen) and **Last
wakeup** (when the last wakeup ran and whether it reached the phone, e.g.
"Today 23:55 · sent to phone"). The daily save at 23:55 is not a setting: it
always runs.
Switching the data source clears the store and reads the new source from
scratch (on the emulator about 8 s for the 100-day demo; a normal launch takes about 0.15 s). Only "This watch" data is synced;
the Sync row in the menu shows its status. The settings themselves also live on
the phone's settings page; a change on either side reaches the other.

## Building, testing and the code

How to build, test and check a change, and a map of the code, are in
[AGENTS.md](AGENTS.md). It is written for both people and coding agents.

## App store description

Early build, in the store for testing purposes. Expect bugs and things breaking. 

Baseline shows how your week compares with your own normal. It shows four things the research supports: steps, sleep, resting heart rate and long still spells. You don't get scores, streaks, badges or buzzes.

Each metric is a weekly value next to a plain word: "5 of 7 in zone", "fairly consistent", "usual", "fewer than usual". Your baseline is the four weeks before the last seven days, so the app compares you with yourself and not with a chart from the internet. Open a metric to see the week's chart, a 12-week trend, and an honest page on how accurate a wrist tracker is for that metric.

Steps: a target zone that adapts to your recent days and stays within reach. Sleep: duration and how regular your timing is, with time in bed shown next to estimated sleep. Resting heart rate: measured during sleep, with your usual range. Still time: spells of an hour or more without moving, shown as context with no goal attached.

Would you rather not see numbers? Trends only replaces every number with a trend. Need a break? Pause insights hides it all while your data keeps being saved.

Baseline saves your minute-by-minute health data every night at 23:55 (you can change the time), before the watch deletes it, and syncs it to your phone. Nothing leaves your phone. From the settings page you can export a daily summary as CSV and the full archive as JSON, saved to a folder you choose.

For the Pebble Time 2, with Pebble Health turned on. Free and open source.

Built with Claude as coding assistant; designed and tested by me.