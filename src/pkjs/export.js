// export.js: the export files (DESIGN.md §9.3): the summary CSV and the full
// archive JSON, split into parts by days of minute data.
//
// Pure: reads the phone's keys (§9.1) through get(key), so test/test_pkjs.js
// runs it on the messages test_sync.c packs. Values are exact (D-46).
//
// In a launch (§3): when the settings page opens (index.js builds the files
// into it) and when the plugin saves to a folder.
// Spec: §9.3; D-45, D-46, D-83, D-84, D-88. The formats, field by field:
// docs/EXPORT-FORMATS.md (change it with this file).

var DF = { VALID: 1, MAIN_SLEEP: 2, RHR_VALID: 4, SRI_VALID: 8, PAUSED: 16, PARTIAL: 32, ZONE_OVERRIDE: 64 };
var SESSION_TYPES = { 1: 'sleep', 2: 'restful_sleep', 4: 'walk', 8: 'run', 16: 'workout' };

var COLUMNS = ['date', 'steps', 'worn_hours', 'zone_low', 'zone_high', 'in_zone', 'long_still_spells',
               'longest_still_min', 'still_min', 'sleep_start', 'sleep_end', 'time_in_bed_min',
               'estimated_sleep_min', 'nap_min', 'resting_hr_bpm', 'rhr_samples', 'sri_7d',
               'utc_offset_min', 'flags', 'algo_version'];

// Minute blocks (§5): 35 values per day, 42 minutes each (12 in the last); 6 bytes a minute,
// a multiple of 3, so a day's base64 is its blocks' base64 joined.
var BLOCKS = 35, PER_BLOCK = 42, MIN_PER_DAY = 1440;
var MISSING = 'AAAAAAAQ';  // base64 of one minute with only the "missing" flag (0x10)
var DAY_B64 = MIN_PER_DAY * 8;  // base64 characters of a day (8,640 bytes)

function pad2(n) { return n < 10 ? '0' + n : '' + n; }

function repeat(s, n) {
  var out = '';
  for (var i = 0; i < n; i++) out += s;
  return out;
}

var MISSING_BLOCK = repeat(MISSING, PER_BLOCK);
var MISSING_LAST = repeat(MISSING, MIN_PER_DAY - (BLOCKS - 1) * PER_BLOCK);

// "2026-12-08" plus n days
function addDays(date, n) {
  var t = Date.UTC(+date.slice(0, 4), +date.slice(5, 7) - 1, +date.slice(8, 10)) + n * 86400000;
  return new Date(t).toISOString().slice(0, 10);
}

// Local date and time of a minute relative to the local midnight of date: "2026-12-07T22:41".
function localTime(date, min) {
  var day = Math.floor(min / 1440), m = min - day * 1440;
  return addDays(date, day) + 'T' + pad2(Math.floor(m / 60)) + ':' + pad2(m % 60);
}

function isoUtc(sec) { return new Date(sec * 1000).toISOString().replace('.000Z', 'Z'); }

// Local time with its UTC offset: "2026-12-09T10:15:00+01:00".
function isoLocal(ms) {
  var t = new Date(ms), off = -t.getTimezoneOffset(), a = Math.abs(off);
  return t.getFullYear() + '-' + pad2(t.getMonth() + 1) + '-' + pad2(t.getDate()) + 'T' +
         pad2(t.getHours()) + ':' + pad2(t.getMinutes()) + ':' + pad2(t.getSeconds()) +
         (off < 0 ? '-' : '+') + pad2(Math.floor(a / 60)) + ':' + pad2(a % 60);
}

function compactDate(ms) {
  var t = new Date(ms);
  return t.getFullYear() + pad2(t.getMonth() + 1) + pad2(t.getDate());
}

// baseline-summary-20261209.csv, baseline-export-20261209-part2.json
function fileName(kind, ms, part) {
  return 'baseline-' + kind + '-' + compactDate(ms) + (part ? '-part' + part : '') +
         (kind === 'summary' ? '.csv' : '.json');
}

// One day as the CSV and the archive's "daily" list have it (null = none).
function dailyRow(date, d) {
  var sleep = (d.flags & DF.MAIN_SLEEP) !== 0;
  return {
    date: date,
    steps: d.steps,
    worn_hours: Math.round(d.worn_min / 60 * 100) / 100,
    zone_low: d.zone_low || null,
    zone_high: d.zone_high || null,
    in_zone: d.zone_low ? (d.steps >= d.zone_low ? 1 : 0) : null,
    long_still_spells: d.long_still_spells,
    longest_still_min: d.longest_still_min,
    still_min: d.still_min,
    sleep_start: sleep ? localTime(date, d.sleep_start) : null,
    sleep_end: sleep ? localTime(date, d.sleep_end) : null,
    time_in_bed_min: sleep ? d.time_in_bed_min : null,
    estimated_sleep_min: sleep ? d.est_sleep_min : null,
    nap_min: d.nap_min,
    resting_hr_bpm: (d.flags & DF.RHR_VALID) ? d.rhr_bpm : null,
    rhr_samples: d.rhr_samples,
    sri_7d: d.sri_7d === undefined ? null : d.sri_7d,
    utc_offset_min: d.utc_offset_min,
    flags: d.flags,
    // The version this day was derived with (D-11): older days keep theirs
    // when the algorithm changes, so one export can hold both (F-05).
    algo_version: d.algo === undefined ? null : d.algo,
  };
}

function readJSON(get, key) {
  var v = get(key);
  if (v === null || v === undefined) return null;
  try { return JSON.parse(v); } catch (e) { return null; }
}

// The days to show and export: idx from the first day with any data on (D-88). A watch's first
// launch reads back 100 days, and the days before its health data began come out empty; days
// without data after that stay, as the gaps they are. minuteDates: the days with minutes (midx).
function dataDates(get, idx, minuteDates) {
  var withMinutes = {};
  for (var i = 0; i < (minuteDates || []).length; i++) withMinutes[minuteDates[i]] = true;
  for (var j = 0; j < idx.length; j++) {
    var date = idx[j], d = readJSON(get, 'd:' + date);
    if (withMinutes[date] || get('b:' + date) ||
        (d && (d.steps > 0 || d.worn_min > 0 || d.nap_min > 0 || d.rhr_samples > 0 ||
               (d.flags & (DF.MAIN_SLEEP | DF.RHR_VALID))))) {
      return j ? idx.slice(j) : idx;
    }
  }
  return [];
}

// dates: the days with a summary (idx), in order.
function rows(get, dates) {
  var out = [];
  for (var i = 0; i < dates.length; i++) {
    var d = readJSON(get, 'd:' + dates[i]);
    if (d) out.push(dailyRow(dates[i], d));
  }
  return out;
}

function csv(get, dates) {
  var lines = [COLUMNS.join(',')], list = rows(get, dates);
  for (var i = 0; i < list.length; i++) {
    var r = list[i], cells = [];
    for (var k = 0; k < COLUMNS.length; k++) {
      var v = r[COLUMNS[k]];
      cells.push(v === null ? '' : String(v));
    }
    lines.push(cells.join(','));
  }
  return lines.join('\r\n') + '\r\n';
}

// A day's minute records as base64 of 8,640 bytes (minute 0 = local midnight), or null
// when no block is stored.
function minuteDay(get, date) {
  var out = '', any = false;
  for (var b = 0; b < BLOCKS; b++) {
    var v = get('m:' + date + ':' + pad2(b));
    if (v) {
      out += v;
      any = true;
    } else {
      out += b === BLOCKS - 1 ? MISSING_LAST : MISSING_BLOCK;
    }
  }
  return any ? out : null;
}

function hasMinutes(get, date) {
  for (var b = 0; b < BLOCKS; b++) if (get('m:' + date + ':' + pad2(b))) return true;
  return false;
}

// Splits the days of minute data into parts of at most `budget` characters, `perDay` each:
// whole months while they fit; a month that alone is too big is split by days.
function plan(dates, budget, perDay) {
  var cap = Math.max(1, Math.floor(budget / perDay));  // days per part
  var parts = [], cur = [];
  var i = 0;
  while (i < dates.length) {
    var month = dates[i].slice(0, 7), j = i;
    while (j < dates.length && dates[j].slice(0, 7) === month) j++;
    var m = dates.slice(i, j);
    if (cur.length + m.length <= cap) {
      cur = cur.concat(m);
    } else if (cur.length) {
      parts.push(cur);
      cur = [];
      continue;  // the month again, into an empty part
    } else {
      for (var k = 0; k < m.length; k += cap) {
        var piece = m.slice(k, k + cap);
        if (piece.length === cap) parts.push(piece);
        else cur = piece;
      }
    }
    i = j;
  }
  if (cur.length) parts.push(cur);
  return parts;
}

// The archive's header fields from the phone's keys: meta (the watch's last META and the
// watch info the phone script saw) and the settings values.
function info(now, meta, settingsValues) {
  var w = meta && meta.watch;
  // "major.minor.patch"; "major.minor" from a watch whose META had no patch (before F-23).
  var app = w ? (w.app >> 8) + '.' + (w.app & 255) + (typeof w.app_patch === 'number' ? '.' + w.app_patch : '') : null;
  return { now: now, app_version: app, algo_version: w ? w.algo : null,
           watch: (meta && meta.watch_info) || { platform: 'emery', model: null, firmware: null },
           settings: settingsValues || null };
}

// One part of the full archive as an object (JSON.stringify it to save).
//   dates: the days with a summary (all, always complete); minuteDates: this part's minutes;
//   part: { index, count, from, to }; info: { now, app_version, algo_version, watch, settings }.
function archive(get, dates, minuteDates, part, info) {
  var sessions = [], sleep = {}, worn = {}, days = {};
  if (dates.length) {
    // Sessions are kept per start day, which can be the day before the first summary.
    for (var d = addDays(dates[0], -1); d <= dates[dates.length - 1]; d = addDays(d, 1)) {
      var list = readJSON(get, 's:' + d) || [];
      for (var i = 0; i < list.length; i++) {
        sessions.push({ type: SESSION_TYPES[list[i][0]] || String(list[i][0]),
                        start: isoUtc(list[i][1]), end: isoUtc(list[i][2]) });
      }
    }
  }
  for (var j = 0; j < dates.length; j++) {
    var b = get('b:' + dates[j]);  // 360 bytes: sleep, then worn (180 bytes = 240 characters each)
    if (b && b.length >= 480) {
      sleep[dates[j]] = b.slice(0, 240);
      worn[dates[j]] = b.slice(240, 480);
    }
  }
  for (var k = 0; k < minuteDates.length; k++) {
    var m = minuteDay(get, minuteDates[k]);
    if (m) days[minuteDates[k]] = m;
  }
  return {
    format: 'baseline-export',
    schema_version: 1,
    exported_at: isoLocal(info.now),
    app_version: info.app_version,
    algo_version: info.algo_version,
    watch: info.watch,
    settings: info.settings,
    part: { index: part.index, count: part.count, from: part.from, to: part.to },
    daily: rows(get, dates),
    sessions: sessions,
    sleep_bitmaps: sleep,
    worn_bitmaps: worn,
    bitmap_encoding: 'bit i = minute i after local midnight, least significant bit first',
    minutes: {
      encoding: 'jdv-minute-v1',
      record_bytes: 6,
      layout: ['steps:u8', 'vmc:u16le', 'hr_bpm:u8', 'orientation:u8', 'flags:u8'],
      flags: { invalid: 1, light_mask: 14, missing: 16 },
      days: days,
    },
  };
}

module.exports = {
  COLUMNS: COLUMNS, DAY_B64: DAY_B64, csv: csv, archive: archive, plan: plan, minuteDay: minuteDay,
  hasMinutes: hasMinutes, fileName: fileName, isoLocal: isoLocal, localTime: localTime, addDays: addDays,
  info: info, dataDates: dataDates,
};
