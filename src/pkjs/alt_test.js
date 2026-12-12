// alt_test.js: the altitude test (prototype; S21, D-116, DESIGN.md §9.4).
//
// Can this phone tell the altitude where the user sleeps? Altitude raises
// resting heart rate (brief §3.17), and the watch cannot measure it. Off by
// default. When it is on, every start of the phone script (each launch of
// Baseline on the watch, the daily save at 23:55 included) asks the Pebble app
// for this phone's position before it says HELLO, and keeps one result: when,
// what started it, how long the answer took, the altitude and the horizontal
// accuracy in whole metres, or the error. Never the coordinates. The settings
// page shows the results, takes one on request ("Test now") and deletes them.
//
// Why HELLO waits: the phone script stops when the watch app exits, and the
// daily save exits as soon as its sync is done. The watch waits 15 s for HELLO
// (§7.11), so a position that takes up to TIMEOUT still leaves room for the
// sync; at CAP the script stops waiting and goes on without one.
//
// What the Pebble app does (coredevices/mobileapp, 12 Dec 2026): when no
// position comes within the time limit, it returns the last one it knows,
// without its age. A result that came at the time limit is probably that old
// position. It passes the altitude on unchecked, so a position without one
// (Wi-Fi or cell) gives 0.
//
// In a launch (§3): step 3, on the phone: index.js asks for a position on
// 'ready', before HELLO, and for the settings page.
// Spec: §9.4; D-116; S21.

var TIMEOUT = 11000;   // the position's own time limit (ms)
var CAP = 12000;       // no answer by then: go on without one
var LATE_MS = TIMEOUT - 500;  // an answer this late came at the time limit
var KEEP = 100;        // results kept, oldest dropped first
var SOURCES = ['launch', 'test', 'on'];

function isNum(v) { return typeof v === 'number' && isFinite(v); }
function isNumOrNull(v) { return v === null || isNum(v); }

function okEntry(e) {
  return e !== null && typeof e === 'object' && isNum(e.t) && SOURCES.indexOf(e.src) >= 0 && isNum(e.ms) &&
         isNumOrNull(e.alt) && isNumOrNull(e.acc) && (e.err === null || typeof e.err === 'string');
}

// The stored state, or the default: { on, log: [entry] }. Entries that are not
// well formed are dropped.
function clean(v) {
  if (v === null || typeof v !== 'object' || Array.isArray(v)) return { on: false, log: [] };
  return { on: v.on === true, log: Array.isArray(v.log) ? v.log.filter(okEntry).slice(-KEEP) : [] };
}

function whole(v) { return isNum(v) ? Math.round(v) : null; }

// st: the state as clean() gives it; save(st) stores it; geo: navigator.geolocation
// or null; later(fn, ms): setTimeout.
function create(st, save, geo, later) {
  function keep() {
    try { save(st); } catch (e) { /* save logs its own failure */ }
  }

  // Asks for a position and keeps the result; then done(entry), exactly once.
  function take(src, done) {
    var t0 = Date.now(), over = false;
    function finish(alt, acc, err) {
      if (over) return;
      over = true;
      var e = { t: t0, src: src, ms: Date.now() - t0, alt: alt, acc: acc, err: err };
      st.log.push(e);
      if (st.log.length > KEEP) st.log.splice(0, st.log.length - KEEP);
      keep();
      done(e);
    }
    later(function () { finish(null, null, 'no answer'); }, CAP);
    if (!geo || typeof geo.getCurrentPosition !== 'function') {
      finish(null, null, 'no geolocation');
      return;
    }
    try {
      geo.getCurrentPosition(function (p) {
        var c = (p && p.coords) || {};
        finish(whole(c.altitude), whole(c.accuracy), null);
      }, function (er) {
        finish(null, null, String((er && er.message) || 'error').slice(0, 80));
      }, { timeout: TIMEOUT, maximumAge: 0, enableHighAccuracy: true });
    } catch (x) {
      finish(null, null, String((x && x.message) || x).slice(0, 80));
    }
  }

  return {
    on: function () { return st.on; },
    setOn: function (on) { st.on = on === true; keep(); },
    clear: function () { st.log = []; keep(); },
    take: take,
    // For the settings page.
    page: function () { return { on: st.on, log: st.log, late_ms: LATE_MS }; },
  };
}

// For the phone log: no altitude (D-103's rule for health values, applied here).
function describe(e) {
  return (e.err ? e.err : e.alt === null || e.alt === 0 ? 'no altitude' : 'an altitude') +
         ' after ' + e.ms + ' ms' + (!e.err && e.ms >= LATE_MS ? ' (at the time limit: probably an old position)' : '');
}

module.exports = {
  clean: clean, create: create, describe: describe,
  TIMEOUT: TIMEOUT, CAP: CAP, LATE_MS: LATE_MS, KEEP: KEEP,
};
