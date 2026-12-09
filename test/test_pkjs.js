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
var msgs = JSON.parse(fs.readFileSync(process.argv[2] || path.join(__dirname, 'build/sync_dump.json'), 'utf8'));

// A phone: localStorage with a size limit (characters), and the Pebble object.
function phone(quota, store) {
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
  };
  var listeners = {}, sent = [], logs = [];
  var Pebble = {
    addEventListener: function (ev, fn) { listeners[ev] = fn; },
    sendAppMessage: function (m, ok) { sent.push(m); if (ok) ok(); },
  };
  var ctx = vm.createContext({
    Pebble: Pebble, localStorage: localStorage, setTimeout: setTimeout, Date: Date, JSON: JSON,
    console: { log: function (s) { logs.push(s); } },
  });
  vm.runInContext(code, ctx);
  listeners.ready({});
  return {
    data: data, sent: sent, logs: logs,
    send: function (payload) { listeners.appmessage({ payload: payload }); return sent[sent.length - 1]; },
  };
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
eq(p.sent[0].Seq, 1, 'HELLO carries the protocol');
var acks = sync(p, msgs, 2532);
eq(acks[0].Cursor, 0, 'META ack: an empty phone starts at 0');
check(acks.every(function (a, i) { return a.Cmd === 2 && a.Seq === i + 1 && a.Status === 0; }), 'every message acked OK');

var meta = JSON.parse(p.data.meta);
eq(meta.sync_day, 2532, 'cursor saved on DONE');
check(meta.last_sync > 0, 'last_sync saved');
eq(meta.watch.today, '2026-12-08', 'META today');
eq(meta.watch.utc_offset_min, 60, 'META UTC offset');
eq(meta.watch.persist_max, 1048576, 'META persist max');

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
eq(p4.send({ Cmd: 10, Seq: 1, Data: demoMeta }).Status, 2, 'demo data refused');
eq(p4.send({ Cmd: 11, Seq: 2, Data: msgs[1].data }).Status, 2, 'no session, no storing');
eq(Object.keys(p4.data).length, 0, 'nothing stored');

console.log('pkjs: ' + checks + ' checks, ' + failures + ' failures');
process.exit(failures ? 1 : 0);
