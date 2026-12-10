#!/usr/bin/env python3
"""tools/decode_export.py on the archive test_pkjs.js writes (build/export.json),
which holds the store test_sync.c fills: days 2434..2533 (2026-08-31..2026-12-08),
minutes on the last 45 days; in a day d, blocks < 8 and (d + block) % 11 == 0 are
empty, other minutes have steps = d & 0xff and vmc = the minute; sleep bitmaps are
bytes of d & 0xff and worn bitmaps 0x0f (none on days d % 5 == 0).
Run: make -C test (after test_pkjs.js)."""
import contextlib
import datetime
import importlib.util
import io
import json
import os
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('decode_export', os.path.join(HERE, '..', 'tools', 'decode_export.py'))
dec = importlib.util.module_from_spec(spec)
spec.loader.exec_module(dec)

TODAY = 2533
TODAY_DATE = datetime.date(2026, 12, 8)
checks = failures = 0


def check(cond, what):
    global checks, failures
    checks += 1
    if not cond:
        failures += 1
        print('FAIL ' + what)


def eq(a, b, what):
    check(a == b, '%s: %r != %r' % (what, a, b))


def day_index(date):
    return TODAY - (TODAY_DATE - datetime.date.fromisoformat(date)).days


path = os.path.join(HERE, 'build', 'export.json')
archive = dec.load(path)

out = io.StringIO()
dec.describe(archive, out)
check('minute data: 45 days, 2026-10-25 to 2026-12-08' in out.getvalue(), 'describe: ' + out.getvalue())

# Every minute where it belongs.
rows = list(dec.minute_rows(archive))
eq(len(rows), 45 * 1440, 'a row per minute of 45 days')
eq(rows[0]['date'], '2026-10-25', 'first day')
eq(rows[-1]['time'], '23:59', 'last minute')
bad = []
for r in rows:
    d, i = day_index(r['date']), r['minute']
    empty = i // 42 < 8 or (d + i // 42) % 11 == 0 or (d == TODAY and i >= 630)  # today: stored up to 10:00
    if empty:
        ok = r['missing'] == 1 and r['steps'] == '' and r['vmc'] == ''
    else:
        ok = (r['missing'] == 0 and r['steps'] == d & 0xff and r['vmc'] == i and r['hr_bpm'] == ''
              and r['orientation'] == 0 and r['invalid'] == 0 and r['light'] == 0)
    bitmaps = r['date'] in archive['sleep_bitmaps']
    if bitmaps:
        ok = ok and r['asleep'] == ((d & 0xff) >> (i & 7)) & 1
        ok = ok and r['worn'] == ((i & 7) < 4 if d % 5 else 0)
    else:
        ok = ok and r['asleep'] == '' and r['worn'] == ''
    if not ok:
        bad.append(r)
check(not bad, 'minutes decode as test_sync.c wrote them; first wrong: %r' % (bad[:1],))
eq(rows[(44 * 1440) + 600]['time'], '10:00', 'minute 600 is 10:00')
eq(len(archive['sleep_bitmaps']), 24, 'bitmaps of the last 24 days')
check(all(day_index(k) > TODAY - 30 for k in archive['sleep_bitmaps']), 'bitmaps only where stored')

# A wrong length is refused.
try:
    dec.minutes('AAAA')
    check(False, 'short day refused')
except ValueError:
    check(True, 'short day refused')

# Not an archive: refused.
with tempfile.TemporaryDirectory() as tmp:
    other = os.path.join(tmp, 'other.json')
    with open(other, 'w') as f:
        json.dump({'format': 'something-else'}, f)
    try:
        dec.load(other)
        check(False, 'other files refused')
    except SystemExit:
        check(True, 'other files refused')

    # Two parts merge into the whole.
    days = sorted(archive['minutes']['days'])
    parts = []
    for n, chunk in enumerate((days[:20], days[20:])):
        a = json.loads(json.dumps(archive))
        a['minutes']['days'] = {k: archive['minutes']['days'][k] for k in chunk}
        a['part'] = {'index': n + 1, 'count': 2, 'from': chunk[0], 'to': chunk[-1]}
        p = os.path.join(tmp, 'part%d.json' % (n + 1))
        with open(p, 'w') as f:
            json.dump(a, f)
        parts.append(p)

    # The command line: both parts, minute and daily CSV.
    mins, daily = os.path.join(tmp, 'm.csv'), os.path.join(tmp, 'd.csv')
    with contextlib.redirect_stdout(io.StringIO()) as said:
        dec.main(parts + ['--minutes', mins, '--daily', daily])
    check('wrote 64800 minutes' in said.getvalue(), 'main: ' + said.getvalue())
    check('parts 1, 2 of 2' in said.getvalue(), 'main names the parts: ' + said.getvalue())
    with open(mins, newline='') as f:
        lines = f.read().split('\r\n')
    eq(lines[0], ','.join(dec.MINUTE_COLUMNS), 'minute CSV header')
    eq(len(lines), 64802, 'minute CSV: header, rows, final line break')
    d0 = day_index('2026-12-07')
    eq(lines[1 + 43 * 1440 + 498], '2026-12-07,498,08:18,%d,498,,0,0,0,0,%d,1' % (d0 & 0xff, (d0 & 0xff) >> 2 & 1),
       'a minute row')
    eq(lines[1 + 43 * 1440 + 400], '2026-12-07,400,06:40,,,,,0,0,1,%d,1' % ((d0 & 0xff) & 1), 'a missing minute row')

    # Parts of different archives are refused.
    with open(parts[1]) as f:
        a = json.load(f)
    a['part']['count'] = 3
    with open(parts[1], 'w') as f:
        json.dump(a, f)
    try:
        dec.main(parts)
        check(False, 'parts of different archives refused')
    except SystemExit:
        check(True, 'parts of different archives refused')
    # The daily CSV is the summary CSV the settings page saves.
    with open(daily, 'rb') as f, open(os.path.join(HERE, 'build', 'summary.csv'), 'rb') as g:
        eq(f.read(), g.read(), 'daily CSV from the archive == the summary CSV')

print('decode: %d checks, %d failures' % (checks, failures))
sys.exit(1 if failures else 0)
