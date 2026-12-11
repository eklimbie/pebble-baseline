# JdV probe: hardware spikes (docs/spikes.md)

A throwaway watchapp that answers the spikes that need a real Pebble Time 2.
Results appear on screen (scroll with Up/Down) and in the app log.

```sh
cd spikes/probe
pebble build
pebble install --phone <ip>          # or --cloudpebble
pebble logs --phone <ip>             # only while you read results; stop it afterwards
```

The probe waits 3 s after launch before it starts, so you can start
`pebble logs` and then open the app and still catch the first results (S8).

| On launch / button | Spike | What to record in docs/spikes.md |
|---|---|---|
| launch | S8 | `persist_get_max_size()` and the time for 35 × 256 B writes/reads |
| launch | S3 (sizes) | `app_message_inbox/outbox_size_maximum()` |
| launch | access | the raw accessibility masks for steps, sleep and HR (sum check and averaged check) and the current HR |
| launch | S4 | today's lag (newest minute the OS returns vs. now); records per call and the range each call **actually returned** ("OUTSIDE" = not the range asked for); the oldest day with data inside the asked range; the oldest sleep session |
| launch | S5 | per night of the last 7: main sleep window, HR samples, valid minutes, P10 |
| launch | S6 | the newest 45 minutes the OS has (steps, VMC, HR). Sit, type, stand and walk for 10 min each, note the clock times, then open the probe (wait for the lag S4 reports) |
| Select | S3 (throughput) | B/s per message size, watch side and (in the log) phone side |
| hold Down | S8b | fills the probe's storage with 1,610 values of 252 B (the app's 45-day minute store), 7 at a time, and logs the time per 35 writes as it grows; when full, times 35 reads (newest, oldest, absent keys) and 7 rewrites; then deletes everything, also 7 at a time. Takes a few minutes; wait for "Done" |
| hold Select | S7 | schedules a wakeup 2 minutes ahead and exits. Note screen, backlight and vibration when it fires, and "JS ready after N ms" (try once with the phone app in the background) |

Emulator results (8 Dec 2026, only to check the probe works; they say nothing about the hardware):
outbox/inbox max 8200 B; persist max 1 MiB. The emulator only has minute data since it booted,
so its record counts mean nothing, and transfer timings and `time_ms` deltas are unreliable on QEMU.
It does show the behaviour behind D-58: asked for a range before its oldest data, the call returns
the oldest records it has, outside the range asked for. HR: sum check 4 (not supported), averaged
check at "now" 1 (available).

The probes run step by step (results appear as they come; the screen follows the newest line
until "Done", then jumps back to the top). Steps that take 100 ms or more print their time.
