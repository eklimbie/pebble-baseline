// The phone plugin (DESIGN.md §9.3, D-86): saves the summary CSV and the complete archive
// in a folder the user picked on the settings page. It shares localStorage with the phone
// script (same app uuid), so it reads the synced data itself: no page-size limit, no parts.
//
// tools/make_plugin.py joins src/pkjs/export.js (as `exporter`) and this file into
// src/plugin/plugin.js, the script package.json names. The page talks to it with
// Pebble.sendMessage('plugin', message):
//   { type: 'status' }                 -> { folder: name or null }
//   { type: 'folder', id, name }       -> { ok, folder }       (id from Pebble.showDirectoryPicker)
//   { type: 'export', now }            -> { ok, folder, files: [{ name, chars }] } or { error, code }
//
// In a launch (§3): only when the settings page saves to a folder.
// Spec: §9.3; D-86, D-88.

var FOLDER_KEY = 'export_folder';
var CHUNK = 1000000;  // characters per write

function readJSON(key) {
  try { return JSON.parse(localStorage.getItem(key)); } catch (e) { return null; }
}

function get(key) { return localStorage.getItem(key); }

// The two files, as the phone script's page would offer them, but with every day of minutes.
function exportFiles(now) {
  var idx = readJSON('idx') || [];
  var midx = readJSON('midx');
  if (!midx) midx = idx.filter(function (d) { return exporter.hasMinutes(get, d); });
  var settings = readJSON('settings') || {};
  var dates = exporter.dataDates(get, idx, midx);  // from the first day with data (D-88)
  var part = { index: 1, count: 1, from: midx[0] || null, to: midx[midx.length - 1] || null };
  var arc = exporter.archive(get, dates, midx, part, exporter.info(now, readJSON('meta'), settings.values));
  return [
    { name: exporter.fileName('summary', now), text: exporter.csv(get, dates) },
    { name: exporter.fileName('export', now), text: JSON.stringify(arc) },
  ];
}

// Writes text to dir/name, replacing a file of that name.
function writeFile(dir, name, text) {
  return dir.getFileHandle(name, { create: true }).then(function (file) {
    return file.createWritable();
  }).then(function (out) {
    var at = 0;
    function next() {
      if (at >= text.length) return out.close();
      var chunk = text.slice(at, at + CHUNK);
      at += CHUNK;
      return out.write(chunk).then(next);
    }
    return next();
  });
}

function saveAll(folder, now) {
  return Pebble.fileSystem.getHandle(folder.id).then(function (dir) {
    var files = exportFiles(now), done = [];
    function next(i) {
      if (i >= files.length) return done;
      return writeFile(dir, files[i].name, files[i].text).then(function () {
        done.push({ name: files[i].name, chars: files[i].text.length });
        return next(i + 1);
      });
    }
    return next(0);
  });
}

function errorOf(e) {
  return { error: String((e && e.message) || e || 'failed'), code: (e && (e.name || e.code)) || null };
}

Pebble.registerConfigHandler(function (message, respond) {
  var m = message || {};
  var folder = readJSON(FOLDER_KEY);
  // As stored below; anything else counts as no folder chosen (F-35).
  if (!folder || typeof folder !== 'object' || typeof folder.id !== 'string' || !folder.id) folder = null;
  else folder.name = String(folder.name || '');
  if (m.type === 'status') {
    respond({ folder: folder ? folder.name : null });
  } else if (m.type === 'folder') {
    if (typeof m.id !== 'string' || !m.id) {
      respond({ error: 'no folder id', code: 'BadRequest' });
      return;
    }
    folder = { id: m.id, name: String(m.name || '') };
    localStorage.setItem(FOLDER_KEY, JSON.stringify(folder));
    respond({ ok: true, folder: folder.name });
  } else if (m.type === 'export') {
    if (!folder) {
      respond({ error: 'no folder chosen', code: 'NoFolder' });
      return;
    }
    var now = typeof m.now === 'number' ? m.now : Date.now();
    return saveAll(folder, now).then(function (files) {
      console.log('export: ' + files.map(function (f) { return f.name + ' (' + f.chars + ')'; }).join(', ') +
                  ' saved in ' + folder.name);
      respond({ ok: true, folder: folder.name, files: files });
    }, function (e) {
      console.log('export: saving in ' + folder.name + ' failed: ' + e);
      respond(errorOf(e));
    });
  } else {
    respond({ error: 'unknown message', code: 'BadRequest' });
  }
});
