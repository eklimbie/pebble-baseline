# Joie de vivre

A Pebble Time 2 (`emery`) watchapp that shows weekly trends for four core health
metrics (steps, sleep, resting heart rate and still time) against your personal
baseline. The spec is [DESIGN.md](DESIGN.md), the decisions behind it are in
[docs/decisions.md](docs/decisions.md), and the mockups are in [design/mockups/](design/mockups/).

## Status

A prototype. Where it stands and what comes next: [docs/STATUS.md](docs/STATUS.md).

## The prototype menu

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

## Building, testing and the code

How to build, test and check a change, and a map of the code, are in
[AGENTS.md](AGENTS.md). It is written for both people and coding agents.
