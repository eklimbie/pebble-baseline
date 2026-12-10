#!/usr/bin/env python3
"""Reference decoder for the Joie de vivre full archive (DESIGN.md §9.3).

    python3 tools/decode_export.py joie-de-vivre-export-20261209.json
    python3 tools/decode_export.py EXPORT.json --minutes minutes.csv --daily daily.csv

Without options it prints what the file holds. --minutes writes one row per
minute of every day with minute data: the 6-byte records ("jdv-minute-v1",
little-endian: steps u8, vmc u16, hr_bpm u8, orientation u8, flags u8;
minute 0 = local midnight) with the sleep and worn bitmaps of that day.
--daily writes the daily summaries, the same columns as the summary CSV.
Several parts of one archive can be given at once; their minute days are merged.
"""
import argparse
import base64
import csv
import json
import struct
import sys

RECORD = struct.Struct('<BHBBB')  # steps, vmc, hr_bpm, orientation, flags
MIN_PER_DAY = 1440
FLAG_INVALID = 0x01
FLAG_LIGHT_MASK = 0x0E
FLAG_MISSING = 0x10

MINUTE_COLUMNS = ['date', 'minute', 'time', 'steps', 'vmc', 'hr_bpm', 'orientation', 'invalid', 'light',
                  'missing', 'asleep', 'worn']


def load(path):
    with open(path, encoding='utf-8') as f:
        archive = json.load(f)
    if archive.get('format') != 'joie-de-vivre-export' or archive.get('schema_version') != 1:
        raise SystemExit('%s: not a Joie de vivre archive (schema 1)' % path)
    if archive['minutes'].get('encoding') != 'jdv-minute-v1':
        raise SystemExit('%s: unknown minute encoding %r' % (path, archive['minutes'].get('encoding')))
    return archive


def bit(bitmap, i):
    """Bit i of a bitmap (bit i = minute i after local midnight, least significant bit first)."""
    return (bitmap[i >> 3] >> (i & 7)) & 1 if bitmap else None


def minutes(day_b64):
    """The 1,440 records of one day as tuples (steps, vmc, hr_bpm, orientation, flags)."""
    raw = base64.b64decode(day_b64)
    if len(raw) != MIN_PER_DAY * RECORD.size:
        raise ValueError('a day of minutes has %d bytes, not %d' % (len(raw), MIN_PER_DAY * RECORD.size))
    return [RECORD.unpack_from(raw, i * RECORD.size) for i in range(MIN_PER_DAY)]


def minute_rows(archive):
    """One dict per minute, days in order."""
    sleep = archive.get('sleep_bitmaps', {})
    worn = archive.get('worn_bitmaps', {})
    for date in sorted(archive['minutes']['days']):
        s = base64.b64decode(sleep[date]) if date in sleep else None
        w = base64.b64decode(worn[date]) if date in worn else None
        for i, (steps, vmc, hr, orientation, flags) in enumerate(minutes(archive['minutes']['days'][date])):
            missing = bool(flags & FLAG_MISSING)
            yield {
                'date': date, 'minute': i, 'time': '%02d:%02d' % divmod(i, 60),
                'steps': '' if missing else steps, 'vmc': '' if missing else vmc,
                'hr_bpm': '' if missing or hr == 0 else hr, 'orientation': '' if missing else orientation,
                'invalid': int(bool(flags & FLAG_INVALID)), 'light': (flags & FLAG_LIGHT_MASK) >> 1,
                'missing': int(missing), 'asleep': '' if s is None else bit(s, i), 'worn': '' if w is None else bit(w, i),
            }


def merge(archives):
    """Parts of one archive: the first part's summaries, every part's minute days."""
    counts = set((a.get('part') or {}).get('count') for a in archives)
    indexes = [(a.get('part') or {}).get('index') for a in archives]
    if len(archives) > 1 and (len(counts) != 1 or len(set(indexes)) != len(indexes)):
        raise SystemExit('these files are not different parts of one archive')
    base = dict(archives[0])
    base['minutes'] = dict(base['minutes'])
    days = {}
    for a in archives:
        days.update(a['minutes']['days'])
    base['minutes']['days'] = days
    base['parts'] = sorted(i for i in indexes if i is not None)
    return base


def describe(archive, out=None):
    out = out or sys.stdout
    part = archive.get('part') or {}
    parts = archive.get('parts') or [part.get('index')]
    days = sorted(archive['minutes']['days'])
    present = missing = 0
    for date in days:
        for rec in minutes(archive['minutes']['days'][date]):
            if rec[4] & FLAG_MISSING:
                missing += 1
            else:
                present += 1
    daily = archive.get('daily', [])
    print('exported %s by app %s (algorithm %s), part%s %s of %s' % (
        archive.get('exported_at'), archive.get('app_version'), archive.get('algo_version'),
        's' if len(parts) > 1 else '', ', '.join(str(i) for i in parts), part.get('count')), file=out)
    if daily:
        print('daily summaries: %d, %s to %s' % (len(daily), daily[0]['date'], daily[-1]['date']), file=out)
    print('sessions: %d; sleep bitmaps: %d; worn bitmaps: %d' % (
        len(archive.get('sessions', [])), len(archive.get('sleep_bitmaps', {})),
        len(archive.get('worn_bitmaps', {}))), file=out)
    if days:
        print('minute data: %d days, %s to %s; %d minutes recorded, %d missing' % (
            len(days), days[0], days[-1], present, missing), file=out)
    else:
        print('minute data: none in this part', file=out)


def write_csv(path, columns, rows):
    with open(path, 'w', newline='', encoding='utf-8') as f:
        w = csv.DictWriter(f, fieldnames=columns, extrasaction='ignore')
        w.writeheader()
        n = 0
        for row in rows:
            w.writerow({k: ('' if v is None else v) for k, v in row.items()})
            n += 1
    return n


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__.split('\n\n')[0])
    ap.add_argument('archive', nargs='+', help='joie-de-vivre-export-*.json (all parts of one archive)')
    ap.add_argument('--minutes', metavar='CSV', help='write one row per minute')
    ap.add_argument('--daily', metavar='CSV', help='write the daily summaries')
    args = ap.parse_args(argv)
    archive = merge([load(p) for p in args.archive])
    describe(archive)
    if args.minutes:
        n = write_csv(args.minutes, MINUTE_COLUMNS, minute_rows(archive))
        print('wrote %d minutes to %s' % (n, args.minutes))
    if args.daily and archive.get('daily'):
        n = write_csv(args.daily, list(archive['daily'][0].keys()), archive['daily'])
        print('wrote %d days to %s' % (n, args.daily))


if __name__ == '__main__':
    main()
