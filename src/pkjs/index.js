// index.js: the phone side of sync (DESIGN.md §6, §9.1), protocol 1.
//
// Runs in the Pebble app (iOS JavaScriptCore / Android) while Joie de vivre is
// open on the watch. The watch drives: after JS says HELLO, the watch sends
// META; the reply carries this phone's cursor; the watch then streams day
// records, bitmaps, sessions and minute blocks, one message at a time, and
// each is acknowledged only after localStorage.setItem() has succeeded.

var PROTOCOL = 1;
var CMD = { HELLO: 1, ACK: 2, META: 10, DAY: 11, BMP: 12, SES: 13, MIN: 14, DONE: 15 };
var ACK_OK = 0, ACK_FULL = 1, ACK_ERROR = 2;
var WATCH_SOURCE = 2;  // only this watch's own data is stored (no demo data)

// ------------------------------------------------------------ bytes

function u16(a, i) { return a[i] | (a[i + 1] << 8); }
function i16(a, i) { var v = u16(a, i); return v >= 0x8000 ? v - 0x10000 : v; }
function i8(a, i) { return a[i] >= 0x80 ? a[i] - 0x100 : a[i]; }
function u32(a, i) { return (a[i] | (a[i + 1] << 8) | (a[i + 2] << 16)) + a[i + 3] * 16777216; }

var B64 = 'ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/';

// btoa() is not available everywhere the Pebble app runs JS.
function base64(a, from, to) {
  var out = '';
  for (var i = from; i < to; i += 3) {
    var n = to - i;
    var v = (a[i] << 16) | ((n > 1 ? a[i + 1] : 0) << 8) | (n > 2 ? a[i + 2] : 0);
    out += B64.charAt((v >> 18) & 63) + B64.charAt((v >> 12) & 63) +
           (n > 1 ? B64.charAt((v >> 6) & 63) : '=') + (n > 2 ? B64.charAt(v & 63) : '=');
  }
  return out;
}

// Local date of a day index (days since 2020-01-01), as YYYY-MM-DD.
function dateOf(day) {
  return new Date(Date.UTC(2020, 0, 1) + day * 86400000).toISOString().slice(0, 10);
}

function pad2(n) { return n < 10 ? '0' + n : '' + n; }

// The 32-byte daily summary (§5).
function decodeDay(a, i) {
  return {
    day: u16(a, i), algo: a[i + 2], flags: a[i + 3], steps: u32(a, i + 4),
    worn_min: u16(a, i + 8), zone_low: u16(a, i + 10), zone_high: u16(a, i + 12),
    still_min: u16(a, i + 14), long_still_spells: a[i + 16], utc_offset_min: i8(a, i + 17) * 15,
    longest_still_min: u16(a, i + 18), sleep_start: i16(a, i + 20), sleep_end: i16(a, i + 22),
    time_in_bed_min: u16(a, i + 24), est_sleep_min: u16(a, i + 26), rhr_bpm: a[i + 28],
    rhr_samples: a[i + 29], sri_7d: i8(a, i + 30) === 127 ? null : i8(a, i + 30), nap_min: a[i + 31],
  };
}

// ------------------------------------------------------------ storage (§9.1)

function readJSON(key, fallback) {
  try {
    var v = localStorage.getItem(key);
    return v ? JSON.parse(v) : fallback;
  } catch (e) {
    return fallback;
  }
}

var meta = readJSON('meta', null) || {
  schema: 1, sync_day: 0, last_sync: 0, chars_stored: 0, storage_full: false, watch: null,
};
var idx = readJSON('idx', []);
var session = null;  // what this sync has received so far

// setItem() only (Android keeps property assignments only when JS stops).
// Throws when storage is full.
function put(key, value) {
  var old = localStorage.getItem(key);
  localStorage.setItem(key, value);
  meta.chars_stored += key.length + value.length - (old === null ? 0 : key.length + old.length);
}

function saveMeta() { put('meta', JSON.stringify(meta)); }

function addDates(dates) {
  if (!dates.length) return;
  var seen = {};
  for (var i = 0; i < idx.length; i++) seen[idx[i]] = true;
  var changed = false;
  for (var j = 0; j < dates.length; j++) {
    if (!seen[dates[j]]) { idx.push(dates[j]); seen[dates[j]] = true; changed = true; }
  }
  if (changed) { idx.sort(); put('idx', JSON.stringify(idx)); }
}

// ------------------------------------------------------------ messages

function storeDays(a) {
  var dates = [];
  for (var i = 0; i + 32 <= a.length; i += 32) {
    var d = decodeDay(a, i);
    var date = dateOf(d.day);
    put('d:' + date, JSON.stringify(d));
    dates.push(date);
  }
  addDates(dates);
  return dates.length;
}

function storeBitmaps(a) {
  var n = 0;
  for (var i = 0; i + 362 <= a.length; i += 362, n++) {
    put('b:' + dateOf(u16(a, i)), base64(a, i + 2, i + 362));  // sleep then worn
  }
  return n;
}

function storeSessions(a) {
  var n = 0;
  for (var i = 0; i + 3 <= a.length; n++) {
    var day = u16(a, i), count = a[i + 2], list = [];
    i += 3;
    for (var k = 0; k < count; k++, i += 10) list.push([a[i], u32(a, i + 2), u32(a, i + 6)]);
    put('s:' + dateOf(day), JSON.stringify(list));  // [type, start, end] (UTC seconds)
  }
  return n;
}

function storeMinutes(a) {
  var n = 0;
  for (var i = 0; i + 4 <= a.length; n++) {
    var day = u16(a, i), block = a[i + 2], minutes = a[i + 3];
    put('m:' + dateOf(day) + ':' + pad2(block), base64(a, i + 4, i + 4 + minutes * 6));
    i += 4 + minutes * 6;
  }
  return n;
}

function ack(seq, status, cursor) {
  var msg = { Cmd: CMD.ACK, Seq: seq, Status: status };
  if (cursor !== undefined) msg.Cursor = cursor;
  Pebble.sendAppMessage(msg, function () {}, function () {
    console.log('sync: ack ' + seq + ' not delivered (the watch will resend)');
  });
}

function onMessage(p) {
  var cmd = p.Cmd, seq = p.Seq, data = p.Data || [];
  if (cmd === CMD.META) {
    session = null;
    if (data[3] !== WATCH_SOURCE) {
      console.log('sync: the watch shows demo data; nothing is stored');
      ack(seq, ACK_ERROR);
      return;
    }
    session = { started: Date.now(), days: 0, bitmaps: 0, sessions: 0, blocks: 0 };
    meta.watch = { protocol: data[0], algo: data[1], schema: data[2], today: dateOf(u16(data, 4)),
                   utc_offset_min: i16(data, 6), persist_max: u32(data, 12), app: u16(data, 16) };
    ack(seq, ACK_OK, meta.sync_day || 0);
    return;
  }
  if (!session) { ack(seq, ACK_ERROR); return; }
  try {
    if (cmd === CMD.DAY) session.days += storeDays(data);
    else if (cmd === CMD.BMP) session.bitmaps += storeBitmaps(data);
    else if (cmd === CMD.SES) session.sessions += storeSessions(data);
    else if (cmd === CMD.MIN) {
      if (meta.storage_full) { ack(seq, ACK_FULL); return; }
      session.blocks += storeMinutes(data);
    } else if (cmd === CMD.DONE) {
      meta.sync_day = p.Cursor;
      meta.last_sync = Date.now();
      saveMeta();
      console.log('sync: done in ' + (Date.now() - session.started) + ' ms: ' + session.days +
                  ' days, ' + session.bitmaps + ' bitmaps, ' + session.sessions + ' session days, ' +
                  session.blocks + ' minute blocks; ' + meta.chars_stored + ' characters stored');
      session = null;
      ack(seq, ACK_OK);
      return;
    }
    saveMeta();
    ack(seq, ACK_OK);
  } catch (e) {
    // Storage full (§9.1, D-41): stop minute data, keep the rest.
    console.log('sync: storing failed: ' + e);
    meta.storage_full = true;
    try { saveMeta(); } catch (e2) { /* nothing more to do */ }
    ack(seq, cmd === CMD.MIN ? ACK_FULL : ACK_ERROR);
  }
}

function hello(tries) {
  Pebble.sendAppMessage({ Cmd: CMD.HELLO, Seq: PROTOCOL }, function () {}, function () {
    if (tries < 5) setTimeout(function () { hello(tries + 1); }, 1000);
  });
}

Pebble.addEventListener('ready', function () {
  console.log('sync: ready; ' + idx.length + ' days stored, cursor ' + meta.sync_day);
  hello(0);
});

Pebble.addEventListener('appmessage', function (e) { onMessage(e.payload); });
