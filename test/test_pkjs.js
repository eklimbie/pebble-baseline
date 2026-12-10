// Feeds the messages test_sync wrote (build/sync_dump.json) to the phone side
// (src/pkjs/index.js) with a fake Pebble and localStorage, and checks what it
// stores (DESIGN.md §9.1) and acknowledges.
// Run: make -C test (needs node)
'use strict';
var fs = require('fs');
var path = require('path');
var vm = require('vm');

var failures = 0, checks = 0;
function check(cond, what) {
  checks++;
  if (!cond) { failures++; console.log('FAIL ' + what); }
}
function eq(a, b, what) { check(a === b, what + ': ' + JSON.stringify(a) + ' !== ' + JSON.stringify(b)); }

var code = fs.readFileSync(path.join(__dirname, '../src/pkjs/index.js'), 'utf8');
var MODULES = {
  './settings_page': fs.readFileSync(path.join(__dirname, '../src/pkjs/settings_page.js'), 'utf8'),
  './export': fs.readFileSync(path.join(__dirname, '../src/pkjs/export.js'), 'utf8'),
};
function load(name) {
  if (!MODULES[name]) throw new Error('no module ' + name);
  var mod = { exports: {} };
  vm.runInNewContext(MODULES[name], { module: mod, exports: mod.exports });
  return mod.exports;
}
var exporter = load('./export');
var msgs = JSON.parse(fs.readFileSync(process.argv[2] || path.join(__dirname, 'build/sync_dump.json'), 'utf8'));

// A phone: localStorage with a size limit (characters), and the Pebble object.
// opts: offline (the watch cannot be reached), pageLimit (the settings page's limit, characters).
function phone(quota, store, opts) {
  var data = store || {};
  var used = function () {
    var n = 0;
    for (var k in data) n += k.length + data[k].length;
    return n;
  };
  var localStorage = {
    getItem: function (k) { return Object.prototype.hasOwnProperty.call(data, k) ? data[k] : null; },
    setItem: function (k, v) {
      v = String(v);
      var old = this.getItem(k);
      if (quota && used() - (old === null ? 0 : k.length + old.length) + k.length + v.length > quota) {
        throw new Error('QuotaExceededError');
      }
      data[k] = v;
    },
    removeItem: function (k) { delete data[k]; },
  };
  var listeners = {}, sent = [], logs = [], timers = [], urls = [];
  var self = {
    data: data, sent: sent, logs: logs, urls: urls,
    reachable: true,  // false: every sendAppMessage fails (the watch app is closed)
    send: function (payload) { listeners.appmessage({ payload: payload }); return sent[sent.length - 1]; },
    flush: function () { while (timers.length) timers.shift()(); },  // run the retries
    emit: function (ev, e) { listeners[ev](e || {}); },
  };
  var Pebble = {
    addEventListener: function (ev, fn) { listeners[ev] = fn; },
    sendAppMessage: function (m, ok, fail) {
      if (!self.reachable) { if (fail) fail({}); return; }
      sent.push(m);
      if (ok) ok();
    },
    openURL: function (u) { urls.push(u); },
  };
  var console_ = { log: function (s) { logs.push(s); } };
  var ctx = vm.createContext({
    Pebble: Pebble, localStorage: localStorage, Date: Date, JSON: JSON, console: console_,
    setTimeout: function (fn) { timers.push(fn); },
    require: load,
  });
  var src = code;
  if (opts && opts.pageLimit) {
    src = code.replace(/var PAGE_LIMIT = \d+;/, 'var PAGE_LIMIT = ' + opts.pageLimit + ';');
    if (src === code) throw new Error('no PAGE_LIMIT in index.js');
  }
  vm.runInContext(src, ctx);
  if (opts && opts.offline) self.reachable = false;
  listeners.ready({});
  self.flush();
  return self;
}

function bytesOf(b64) { return Array.from(Buffer.from(b64, 'base64')); }
function u16(a, i) { return a[i] | (a[i + 1] << 8); }
function dateOf(day) { return new Date(Date.UTC(2020, 0, 1) + day * 86400000).toISOString().slice(0, 10); }

// Sends META and every message like the watch; returns the phone.
function sync(p, list, cursor) {
  var seq = 1, acks = [];
  list.forEach(function (m) {
    var payload = { Cmd: m.cmd, Seq: seq++, Data: m.data };
    if (m.cmd === 15) payload.Cursor = cursor;
    acks.push(p.send(payload));
  });
  return acks;
}

// ------------------------------------------------------------ a full sync

var p = phone(0);
eq(p.sent[0].Cmd, 1, 'HELLO first');
eq(p.sent[0].Seq, 2, 'HELLO carries the protocol');
var acks = sync(p, msgs, 2532);
eq(acks[0].Cursor, 0, 'META ack: an empty phone starts at 0');
check(acks.every(function (a, i) { return a.Cmd === 2 && a.Seq === i + 1 && a.Status === 0; }), 'every message acked OK');

var meta = JSON.parse(p.data.meta);
eq(meta.sync_day, 2532, 'cursor saved on DONE');
check(meta.last_sync > 0, 'last_sync saved');
eq(meta.watch.today, '2026-12-08', 'META today');
eq(meta.watch.utc_offset_min, 60, 'META UTC offset');
eq(meta.watch.persist_max, 1048576, 'META persist max');
eq(meta.watch.source, 2, 'META source');
// The watch's settings in META (test_sync.c SET).
var set = JSON.parse(p.data.settings);
eq(set.pending, false, 'settings from the watch are not pending');
eq(JSON.stringify(set.values), JSON.stringify({ zone_low: 6500, zone_high: 7500, wake_min: 270,
  trends_only: true, paused: false, zone_fixed: false, age60: true, hide_nights: false,
  rhr_note: false, wake_on: true }), 'settings from META');

var idx = JSON.parse(p.data.idx);
eq(idx.length, 100, 'idx holds every day');
eq(idx[0], dateOf(2434), 'idx sorted, first');
eq(idx[99], '2026-12-08', 'idx last');

var d = JSON.parse(p.data['d:2026-12-08']);
eq(d.day, 2533, 'day index');
eq(d.steps, 2533 * 3, 'steps');
eq(d.utc_offset_min, 60, 'day UTC offset');
eq(d.sleep_start, -90, 'negative sleep start');
eq(d.sri_7d, null, 'no SRI');

// Bitmaps: 360 bytes, sleep then worn.
var bkeys = Object.keys(p.data).filter(function (k) { return k.indexOf('b:') === 0; });
var b = bytesOf(p.data['b:2026-12-07']);
eq(b.length, 360, 'bitmap length');
eq(b[0], 2532 & 0xff, 'sleep bitmap');
eq(b[180], 0x0f, 'worn bitmap');

// Sessions per start day.
var s = JSON.parse(p.data['s:2026-12-08']);
eq(s.length, 2533 % 7 === 1 ? 30 : 2533 % 3, 'sessions of today');
var sKeys = Object.keys(p.data).filter(function (k) { return k.indexOf('s:') === 0; });

// Minute blocks: 42 × 6 bytes, the last 12 × 6.
var mkeys = Object.keys(p.data).filter(function (k) { return k.indexOf('m:') === 0; });
var m = bytesOf(p.data['m:2026-12-07:21']);
eq(m.length, 252, 'minute block length');
eq(m[0], 2532 & 0xff, 'minute steps');
eq(u16(m, 1), 21 * 42, 'minute vmc');
var last = bytesOf(p.data['m:2026-12-07:34']);
eq(last.length, 72, 'last block length');

// The counts DONE reports match what was stored.
var done = msgs[msgs.length - 1].data;
eq(bkeys.length, u16(done, 2), 'bitmaps stored');
eq(sKeys.length, u16(done, 4), 'session days stored');
eq(mkeys.length, u16(done, 6), 'minute blocks stored');

var chars = 0;
for (var k in p.data) if (k !== 'meta') chars += k.length + p.data[k].length;
check(Math.abs(meta.chars_stored - chars - 'meta'.length - p.data.meta.length) < 50, 'chars_stored tracks storage (' + meta.chars_stored + ' vs ' + chars + ')');
console.log('  full sync: ' + msgs.length + ' messages, ' + Object.keys(p.data).length + ' keys, ' + chars + ' characters');

// ------------------------------------------------------------ the next sync

// Restarted JS (same storage): the META ack carries the stored cursor; a
// resent day overwrites, the index does not grow.
var p2 = phone(0, p.data);
var a2 = sync(p2, [msgs[0], msgs[1], { cmd: 15, data: [0, 0, 0, 0, 0, 0, 0, 0] }], 2532);
eq(a2[0].Cursor, 2532, 'second sync starts at the stored cursor');
eq(JSON.parse(p2.data.idx).length, 100, 'idx unchanged');

// ------------------------------------------------------------ storage full

var p3 = phone(150000);
var a3 = sync(p3, msgs, 2532);
var full = a3.filter(function (a) { return a.Status === 1; }).length;
var err = a3.filter(function (a) { return a.Status === 2; }).length;
check(full > 0, 'minute blocks refused with FULL once storage is full');
eq(err, 0, 'no ERROR acks for summaries');
check(JSON.parse(p3.data.meta).storage_full, 'storage_full saved');
eq(JSON.parse(p3.data.idx).length, 100, 'every day summary stored');
check(p3.logs.some(function (l) { return /storing failed/.test(l); }), 'logged');

// ------------------------------------------------------------ demo data

var p4 = phone(0);
var demoMeta = msgs[0].data.slice();
demoMeta[3] = 0;
var demoAck = p4.send({ Cmd: 10, Seq: 1, Data: demoMeta });
eq(demoAck.Status, 0, 'demo META acknowledged (its settings are kept)');
eq(demoAck.Cursor, undefined, 'no cursor: no records follow');
eq(p4.send({ Cmd: 11, Seq: 2, Data: msgs[1].data }).Status, 2, 'no session, no storing');
eq(Object.keys(p4.data).sort().join(), 'meta,settings', 'only meta and settings stored');
eq(JSON.parse(p4.data.meta).watch.source, 0, 'demo source noted for the page');

// ------------------------------------------------------------ settings page (§8, §9.2)

function page(ph) {
  ph.urls.length = 0;
  ph.emit('showConfiguration');
  eq(ph.urls.length, 1, 'showConfiguration opens one page');
  var u = ph.urls[0];
  check(u.indexOf('data:text/html;charset=utf-8,') === 0, 'a data: URL');
  return decodeURIComponent(u.slice(u.indexOf(',') + 1));
}
function closePage(ph, values) {
  ph.emit('webviewclosed', { response: values === null ? '' : encodeURIComponent(JSON.stringify(values)) });
  ph.flush();
}
function lastSettingsMsg(ph) {
  var l = ph.sent.filter(function (m) { return m.Cmd === 3; });
  return l[l.length - 1];
}

// The page shows the stored settings and the phone's data.
var html = page(p);
check(/<input class="sw" type="checkbox" id="trends_only" checked>/.test(html), 'page: Trends only on');
check(/id="paused">/.test(html), 'page: Pause insights off');
check(/value="04:30"/.test(html), 'page: wake time');
check(/Never rises above <span id="cap">8,000<\/span>/.test(html), 'page: the 60+ cap');
check(/100 days stored<\/span><span class="val">31 Aug – 8 Dec 2026/.test(html), 'page: days stored');
check(/Last sync<\/span><span class="val">Today \d\d:\d\d/.test(html), 'page: last sync');
check(html.indexOf('demo data') < 0 && html.indexOf('reach the watch') < 0, 'page: no notes');
check(/demo data/.test(page(p4)), 'page: the demo note');
check(/Nothing from the watch yet/.test(page(phone(0))), 'page: never connected');
check(/is full/.test(page(p3)), 'page: storage full note');

// Saving sends SETTINGS with the packed bytes.
var mine = { trends_only: false, paused: true, zone_fixed: true, zone_low: 5000, zone_high: 6200,
             age60: false, hide_nights: true, rhr_note: true, wake_on: false, wake_min: 23 * 60 + 15 };
closePage(p, mine);
var sm = lastSettingsMsg(p);
eq(JSON.stringify(sm.Data), JSON.stringify([2 | 4 | 16 | 32, 5000 & 255, 5000 >> 8, 6200 & 255, 6200 >> 8,
                                            (1395) & 255, 1395 >> 8]), 'SETTINGS bytes');
eq(JSON.parse(p.data.settings).pending, false, 'delivered: not pending');
eq(JSON.parse(p.data.settings).values.wake_min, 1395, 'saved on the phone');
check(/value="23:15"/.test(page(p)), 'page shows the saved values');

// Cancelled or broken answers change nothing.
var before = p.data.settings, nSent = p.sent.length;
closePage(p, null);
p.emit('webviewclosed', { response: 'CANCELLED' });
eq(p.data.settings, before, 'cancel: settings unchanged');
eq(p.sent.length, nSent, 'cancel: nothing sent');
// Out of range values keep the old ones; an already decoded answer is accepted.
p.emit('webviewclosed', { response: JSON.stringify({ zone_fixed: true, zone_low: 9000, zone_high: 8000, wake_min: 2000, trends_only: 'yes' }) });
p.flush();
var cv = JSON.parse(p.data.settings).values;
eq(cv.zone_low + '-' + cv.zone_high, '5000-6200', 'bad zone keeps the old one');
eq(cv.wake_min, 1395, 'bad time keeps the old one');
eq(cv.trends_only, false, 'not a boolean keeps the old value');

// The watch app is closed: the settings wait and go first on the next start.
var p5 = phone(0, JSON.parse(JSON.stringify(p.data)));
p5.reachable = false;
closePage(p5, { trends_only: true, paused: false, zone_fixed: false, zone_low: 7000, zone_high: 8000,
                age60: true, hide_nights: false, rhr_note: false, wake_on: true, wake_min: 300 });
eq(JSON.parse(p5.data.settings).pending, true, 'unreachable: pending');
check(p5.logs.some(function (l) { return /did not answer/.test(l); }), 'unreachable: logged');
check(/reach the watch the next time/.test(page(p5)), 'page: the pending note');
var p6 = phone(0, JSON.parse(JSON.stringify(p5.data)));  // the app opens on the watch: JS starts again
eq(p6.sent[0].Cmd, 3, 'pending SETTINGS go before HELLO');
eq(p6.sent[0].Data[5] | p6.sent[0].Data[6] << 8, 300, 'the pending values');
eq(p6.sent[1].Cmd, 1, 'then HELLO');
eq(JSON.parse(p6.data.settings).pending, false, 'delivered');
// META then reports the watch's settings again.
var meta2 = msgs[0].data.slice();
meta2[18] = 1;  // the watch's menu: Trends only, nothing else
p6.send({ Cmd: 10, Seq: 50, Data: meta2 });
eq(JSON.parse(p6.data.settings).values.wake_on, false, 'META settings replace the shown ones');

// META while settings are pending: they are kept and sent after the ack.
var p7 = phone(0, JSON.parse(JSON.stringify(p5.data)), { offline: true });
p7.reachable = true;
var n7 = p7.sent.length;
p7.send({ Cmd: 10, Seq: 1, Data: msgs[0].data });
eq(p7.sent[n7].Cmd, 2, 'META acked first');
eq(p7.sent[n7 + 1].Cmd, 3, 'then the pending SETTINGS');
eq(JSON.parse(p7.data.settings).values.wake_min, 300, 'pending values not replaced by META');
eq(JSON.parse(p7.data.settings).pending, false, 'and delivered');

// ------------------------------------------------------------ the page's answer (version 2)

function answer(ph, r) {
  ph.emit('webviewclosed', { response: encodeURIComponent(JSON.stringify(r)) });
  ph.flush();
}
var cur = JSON.parse(p.data.settings).values;
nSent = p.sent.length;
answer(p, { v: 2, settings: cur });
eq(p.sent.length, nSent, 'unchanged settings are not sent again');
answer(p, { v: 2, settings: Object.assign({}, cur, { trends_only: true }) });
eq(lastSettingsMsg(p).Data[0] & 1, 1, 'a changed setting is sent');

// ------------------------------------------------------------ export (§9.3)

function embedded(html, id) {
  var m = new RegExp('<script type="[a-z/]+" id="' + id + '">([\\s\\S]*?)</script>').exec(html);
  return m ? m[1] : null;
}
var TODAY = 2533;
function sesCount(d) { return d % 7 === 0 ? 0 : d % 7 === 1 ? 30 : d % 3; }  // as test_sync.c

// The days with minutes (midx), kept on sync and found once on older storage.
var midxList = JSON.parse(p.data.midx);
eq(midxList.length, 45, 'midx: 45 days of minutes');
eq(midxList[0], dateOf(TODAY - 44), 'midx first');
var old = JSON.parse(JSON.stringify(p.data));
delete old.midx;
var pOld = phone(0, old);
page(pOld);
eq(pOld.data.midx, p.data.midx, 'midx rebuilt from the minute keys');

html = page(p);
var csvText = JSON.parse(embedded(html, 'csv_data'));
fs.writeFileSync(path.join(__dirname, 'build', 'summary.csv'), csvText);  // test_decode.py compares
var lines = csvText.split('\r\n');
eq(lines[0], exporter.COLUMNS.join(','), 'CSV header');
eq(lines.length, 102, 'CSV: a row per day and a final line break');
var last = lines[100].split(',');
eq(last[0], '2026-12-08', 'CSV last day');
eq(last[1], String(TODAY * 3), 'CSV steps');
eq(last[9], '', 'CSV: no main sleep, no sleep start');
eq(last[16], '', 'CSV: no SRI');
eq(last[17], '60', 'CSV UTC offset');
eq(exporter.localTime('2026-12-08', -90), '2026-12-07T22:30', 'sleep start the evening before');
eq(exporter.localTime('2026-12-08', 1500), '2026-12-09T01:00', 'past midnight');
eq(exporter.fileName('export', Date.UTC(2026, 11, 9, 12), 2), 'joie-de-vivre-export-20261209-part2.json', 'archive file name');

var arc = JSON.parse(embedded(html, 'archive_data'));
eq(arc.format, 'joie-de-vivre-export', 'archive format');
eq(arc.part.index + '/' + arc.part.count, '1/1', 'one part with the default limit');
eq(arc.daily.length, 100, 'archive daily');
eq(arc.daily[99].steps, TODAY * 3, 'archive daily steps');
var nSes = 0;
for (var dd = TODAY - 89; dd <= TODAY; dd++) nSes += sesCount(dd);
eq(arc.sessions.length, nSes, 'archive sessions');
eq(arc.sessions[0].type, 'walk', 'session type name');
eq(Object.keys(arc.sleep_bitmaps).length, bkeys.length, 'sleep bitmaps');
eq(Buffer.from(arc.sleep_bitmaps['2026-12-07'], 'base64')[0], (TODAY - 1) & 0xff, 'sleep bitmap bytes');
eq(Buffer.from(arc.worn_bitmaps['2026-12-07'], 'base64')[0], 0x0f, 'worn bitmap bytes');
eq(Object.keys(arc.minutes.days).length, 45, 'minute days');
var md = Buffer.from(arc.minutes.days['2026-12-07'], 'base64');
eq(md.length, 8640, 'a day of minutes: 8,640 bytes');
// test_sync.c: blocks < 8 and (day + block) % 11 == 0 are empty; else steps = day, vmc = minute.
var okMin = true;
for (var mi = 0; mi < 1440; mi++) {
  var blk = Math.floor(mi / 42), empty = blk < 8 || (TODAY - 1 + blk) % 11 === 0, o = mi * 6;
  if (empty ? md[o + 5] !== 0x10 : md[o] !== ((TODAY - 1) & 0xff) || u16(md, o + 1) !== mi || md[o + 5] !== 0) okMin = false;
}
check(okMin, 'every minute of a day where it belongs; empty blocks marked missing');
var mt = Buffer.from(arc.minutes.days['2026-12-08'], 'base64');
eq(mt[(600 + 42) * 6 + 5], 0x10, 'today after the last stored block: missing');
fs.writeFileSync(path.join(__dirname, 'build', 'export.json'), JSON.stringify(arc));
check(/Last full archive<\/span><span class="val" id="last_full">Not yet/.test(html), 'page: no archive yet');

// Saving the summary and the archive's only part.
answer(p, { v: 2, settings: JSON.parse(p.data.settings).values, saved: { csv: true, archive: arc.part ? Object.assign({ next: null }, arc.part) : null } });
var xs = JSON.parse(p.data['export']);
check(xs.last_csv > 0 && xs.last_full > 0, 'summary and archive saved');
eq(xs.done, 0, 'archive complete');
check(xs.months['2026-10'] > 0 && xs.months['2026-12'] > 0, 'months noted');

// A small page limit: the archive comes in parts, whole months while they fit.
var pp = phone(0, JSON.parse(JSON.stringify(p.data)), { pageLimit: 285000 });
var seenDays = [], partsSeen = [], guard = 0;
do {
  var ph = page(pp), u = pp.urls[0];
  check(u.length <= 285000, 'part ' + (partsSeen.length + 1) + ' fits the limit (' + u.length + ')');
  var a = JSON.parse(embedded(ph, 'archive_data'));
  partsSeen.push(a.part);
  seenDays = seenDays.concat(Object.keys(a.minutes.days).sort());
  var m2 = /data-v="0"/.test(ph) && /part (\d) of (\d)/.exec(ph);
  check(m2 && +m2[1] === a.part.index, 'page labels part ' + a.part.index);
  answer(pp, { v: 2, settings: JSON.parse(pp.data.settings).values, saved: { archive: JSON.parse(embedded(ph, 'archive_data')).part && cfgPart(ph) } });
} while (JSON.parse(pp.data['export']).done && ++guard < 10);
function cfgPart(h) {  // the part as the page returns it (with next)
  var m3 = /"part":(\{[^}]*\})/.exec(h.slice(h.lastIndexOf('<script>')));
  return JSON.parse(m3[1]);
}
check(partsSeen.length > 1, 'several parts (' + partsSeen.length + ')');
console.log('  archive parts at a 285,000-character limit: ' + partsSeen.map(function (x) { return x.from.slice(5) + '..' + x.to.slice(5); }).join(', '));
eq(partsSeen[0].to, '2026-10-31', 'part 1: October alone (November does not fit with it)');
eq(seenDays.join(), midxList.join(), 'every day of minutes exactly once, in order');
check(partsSeen.every(function (x) { return x.count === partsSeen.length; }), 'part count stable');
check(JSON.parse(pp.data['export']).last_full > 0, 'last part completes the archive');
eq(JSON.parse(embedded(page(pp), 'archive_data')).part.index, 1, 'then a new archive starts at part 1');

// A limit below the summaries alone: the archive is left out, the page stays under the limit (D-85).
var pt = phone(0, JSON.parse(JSON.stringify(p.data)), { pageLimit: 114000 });
var htb = page(pt);
check(pt.urls[0].length <= 114000, 'too big: the page stays under the limit (' + pt.urls[0].length + ')');
check(embedded(htb, 'archive_data') === null, 'too big: no archive');
eq(JSON.parse(embedded(htb, 'csv_data')), csvText, 'too big: the summary still there');
check(/The full archive has grown too big for this page/.test(htb), 'too big: the page says so');
// Below even the summary: neither.
pt = phone(0, pt.data, { pageLimit: 1 });
htb = page(pt);
check(embedded(htb, 'csv_data') === null && embedded(htb, 'archive_data') === null, 'far too big: no data');
check(/Your data has grown too big to export from this page/.test(htb), 'far too big: the page says so');

// ------------------------------------------------------------ the prototype's tests, removed (D-80)

// A phone that ran S1 and S2: their results and any S2 keys go on the next start.
var pc = JSON.parse(JSON.stringify(p.data));
var tk = JSON.stringify({ s1: [{ method: 'copy', size: 100000, result: 'copied' }], s2_running: true,
                          embed: { ok: 10000000, failed: 0, trying: 0, next: 0 } });
pc.tests = tk;
pc['s2:3'] = 'xxx';
var pcMeta = JSON.parse(pc.meta);
pcMeta.chars_stored += 'tests'.length + tk.length;
pcMeta.capacity_chars = 50101418;
pc.meta = JSON.stringify(pcMeta);
var pcp = phone(0, pc);
check(!('tests' in pcp.data) && !('s2:3' in pcp.data), 'test results and keys removed');
var pcm = JSON.parse(pcp.data.meta);
eq(pcm.capacity_chars, undefined, 'no capacity in meta');
var pcDrop = pcMeta.chars_stored - pcm.chars_stored, tkLen = 'tests'.length + tk.length;
check(Math.abs(pcDrop - tkLen) < 60, 'the space used drops by the tests\' key (' + pcDrop + ' of ' + tkLen + ')');
var pcPage = page(pcp);
check(!/Tests|of the limit|Measure/.test(pcPage), 'the page has no tests');
check(/<span class="k">Space used<\/span><span class="val">[\d,]+ characters<\/span>/.test(pcPage), 'space used: characters alone');
eq(phone(0, pcp.data).data.meta, pcp.data.meta, 'removed once: the next start changes nothing');

// ------------------------------------------------------------ the first day with data (D-88)

// As on the iPhone: the watch's first launch read back 100 days, its data begins later.
var de = JSON.parse(JSON.stringify(p.data)), idxAll = JSON.parse(de.idx);
function emptyDay(date) {
  var d = JSON.parse(de['d:' + date]);
  d.steps = 0; d.worn_min = 0; d.nap_min = 0; d.rhr_samples = 0; d.flags = 0; d.still_min = 0;
  de['d:' + date] = JSON.stringify(d);
}
for (var ei = 0; ei < 50; ei++) emptyDay(idxAll[ei]);
emptyDay(idxAll[70]);  // a day without data later on (the watch was off)
var getE = function (k) { return Object.prototype.hasOwnProperty.call(de, k) ? de[k] : null; };
var dd = exporter.dataDates(getE, idxAll, JSON.parse(de.midx));
eq(dd[0], idxAll[50], 'data days start at the first day with data');
eq(dd.length, 50, 'and run to the last day');
check(dd.indexOf(idxAll[70]) >= 0, 'a day without data later on stays');
eq(exporter.dataDates(getE, idxAll.slice(0, 50), []).length, 0, 'only empty days: none');
var b0 = JSON.parse(JSON.stringify(de));
b0['b:' + idxAll[10]] = 'A'.repeat(480);
eq(exporter.dataDates(function (k) { return b0[k] === undefined ? null : b0[k]; }, idxAll, [])[0], idxAll[10],
   'a day with bitmaps has data');
var pE = phone(0, de), hE = page(pE);
check(/<span class="k">50 days stored<\/span><span class="val">/.test(hE), 'page: 50 days stored');
var csvE = JSON.parse(embedded(hE, 'csv_data')).split('\r\n');
eq(csvE[1].split(',')[0], idxAll[50], 'CSV starts at the first day with data');
eq(csvE.length, 52, 'CSV: those 50 days');
check(csvE.some(function (l) { return l.indexOf(idxAll[70] + ',0,0,') === 0; }), 'CSV keeps the empty day later on');
var arcE = JSON.parse(embedded(hE, 'archive_data'));
eq(arcE.daily[0].date, idxAll[50], 'archive daily starts there too');
eq(Object.keys(arcE.minutes.days).length, 45, 'archive minutes unchanged');
var allEmpty = JSON.parse(JSON.stringify(de));
for (var ej = 50; ej < idxAll.length; ej++) {
  var dx = JSON.parse(allEmpty['d:' + idxAll[ej]]);
  dx.steps = 0; dx.worn_min = 0; dx.nap_min = 0; dx.rhr_samples = 0; dx.flags = 0;
  allEmpty['d:' + idxAll[ej]] = JSON.stringify(dx);
  delete allEmpty['b:' + idxAll[ej]];
}
allEmpty.midx = '[]';
Object.keys(allEmpty).forEach(function (k) { if (k.indexOf('m:') === 0) delete allEmpty[k]; });
var hN = page(phone(0, allEmpty));
check(/<span class="k">0 days stored<\/span>/.test(hN) && /Nothing to export yet\./.test(hN), 'only empty days: nothing to show');

// ------------------------------------------------------------ the page's messages (Pebble app 2.0+)

// A save in a folder is noted at once, through a config message.
var dm = JSON.parse(JSON.stringify(p.data));
delete dm['export'];
var pm = phone(0, dm), reply = null;
pm.emit('configmessage', { data: JSON.stringify({ type: 'saved', saved: { csv: true, full: true } }),
                           respond: function (r) { reply = r; } });
eq(JSON.stringify(reply), '{"ok":true}', 'config message answered');
var xm = JSON.parse(pm.data['export']);
check(xm.last_full > 0 && xm.last_csv > 0 && xm.done === 0 && xm.next === null, 'complete archive noted');
eq(Object.keys(xm.months).sort().join(), '2026-10,2026-11,2026-12', 'every month noted');
check(/Last full archive<\/span><span class="val" id="last_full">\d+ Dec 2026/.test(page(pm)), 'page: the date of the archive');
pm.emit('configmessage', { data: { type: 'nonsense' }, respond: function (r) { reply = r; } });
check(reply && reply.error, 'unknown config message refused');

// ------------------------------------------------------------ the plugin (D-86)

function domError(name) { var e = new Error(name + ' (test)'); e.name = name; return e; }
function fakeDir() {
  var dir = { files: {}, writes: 0 };
  dir.getFileHandle = function (name, o) {
    if (!(o && o.create) && !(name in dir.files)) return Promise.reject(domError('NotFoundError'));
    return Promise.resolve({ createWritable: function () {
      var parts = [];
      return Promise.resolve({
        write: function (c) { dir.writes++; parts.push(c); return Promise.resolve(); },
        close: function () { dir.files[name] = parts.join(''); return Promise.resolve(); },
      });
    } });
  };
  return dir;
}
// The plugin as the Pebble app runs it: its own context, the app's localStorage, a file system.
function runPlugin(data, dirs) {
  var handler = null, logs = [];
  var storage = {
    getItem: function (k) { return Object.prototype.hasOwnProperty.call(data, k) ? data[k] : null; },
    setItem: function (k, v) { data[k] = String(v); },
    removeItem: function (k) { delete data[k]; },
  };
  var Pebble = {
    registerConfigHandler: function (fn) { handler = fn; },
    fileSystem: { getHandle: function (id) {
      return dirs[id] ? Promise.resolve(dirs[id]) : Promise.reject(domError('NotAllowedError'));
    } },
  };
  vm.runInContext(fs.readFileSync(path.join(__dirname, '..', 'src', 'plugin', 'plugin.js'), 'utf8'),
                  vm.createContext({ Pebble: Pebble, localStorage: storage, Date: Date, JSON: JSON,
                                     console: { log: function (l) { logs.push(l); } } }));
  return {
    logs: logs,
    call: function (msg) { return new Promise(function (ok) { handler(JSON.parse(JSON.stringify(msg)), ok); }); },
  };
}

async function pluginTests() {
  var data = JSON.parse(JSON.stringify(p.data)), dir = fakeDir();
  var pl = runPlugin(data, { F1: dir });
  eq(JSON.stringify(await pl.call({ type: 'status' })), '{"folder":null}', 'plugin: no folder yet');
  eq((await pl.call({ type: 'export' })).code, 'NoFolder', 'plugin: export needs a folder');
  eq((await pl.call({ type: 'folder', name: 'x' })).code, 'BadRequest', 'plugin: folder needs an id');
  eq(JSON.stringify(await pl.call({ type: 'folder', id: 'F1', name: 'Joie de vivre' })),
     '{"ok":true,"folder":"Joie de vivre"}', 'plugin: folder kept');
  eq(JSON.parse(data.export_folder).id, 'F1', 'plugin: folder id in the shared storage');
  // A fresh start (as the app starts the plugin per request) still knows the folder.
  pl = runPlugin(data, { F1: dir });
  eq((await pl.call({ type: 'status' })).folder, 'Joie de vivre', 'plugin: folder remembered');
  var now = Date.UTC(2026, 11, 10, 7);
  var r = await pl.call({ type: 'export', now: now });
  check(r.ok && r.folder === 'Joie de vivre', 'plugin: saved ' + JSON.stringify(r).slice(0, 200));
  var names = Object.keys(dir.files).sort();
  eq(names.join(), 'joie-de-vivre-export-20261210.json,joie-de-vivre-summary-20261210.csv', 'plugin: two files');
  eq(dir.files['joie-de-vivre-summary-20261210.csv'], csvText, 'plugin: the summary CSV the page offers');
  var pa = JSON.parse(dir.files['joie-de-vivre-export-20261210.json']);
  eq(pa.part.index + '/' + pa.part.count, '1/1', 'plugin: one file, no parts');
  eq(Object.keys(pa.minutes.days).length, 45, 'plugin: every day of minutes');
  eq(r.files[1].chars, dir.files['joie-de-vivre-export-20261210.json'].length, 'plugin: size reported');
  var same = JSON.parse(JSON.stringify(arc));
  delete same.exported_at;
  delete pa.exported_at;
  eq(JSON.stringify(pa), JSON.stringify(same), 'plugin: the same archive as the page (one part)');
  // Saving again the same day replaces the files.
  await pl.call({ type: 'export', now: now });
  eq(Object.keys(dir.files).length, 2, 'plugin: files replaced, not added');
  // A folder that can no longer be used.
  var gone = runPlugin(data, {});
  r = await gone.call({ type: 'export', now: now });
  eq(r.code, 'NotAllowedError', 'plugin: a folder withdrawn is reported');
  check(gone.logs.some(function (l) { return /failed/.test(l); }), 'plugin: failure logged');
  eq((await pl.call({ type: 'what' })).code, 'BadRequest', 'plugin: unknown message refused');
  fs.writeFileSync(path.join(__dirname, 'build', 'plugin-export.json'), dir.files['joie-de-vivre-export-20261210.json']);
  // The plugin's files start at the first day with data too.
  var dirE = fakeDir(), dataE = JSON.parse(JSON.stringify(de));
  var plE = runPlugin(dataE, { F2: dirE });
  await plE.call({ type: 'folder', id: 'F2', name: 'x' });
  await plE.call({ type: 'export', now: now });
  eq(dirE.files['joie-de-vivre-summary-20261210.csv'].split('\r\n')[1].split(',')[0], idxAll[50],
     'plugin: CSV from the first day with data');
  eq(JSON.parse(dirE.files['joie-de-vivre-export-20261210.json']).daily.length, 50, 'plugin: archive daily from there');
}

pluginTests().then(function () {
  console.log('pkjs: ' + checks + ' checks, ' + failures + ' failures');
  process.exit(failures ? 1 : 0);
}, function (e) { console.log('FAIL ' + e.stack); process.exit(1); });
