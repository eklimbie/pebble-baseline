// Phone side of the probe (spike S3): counts MIN-sized messages and reports.
var bytes = 0;
var msgs = 0;
var t0 = 0;

Pebble.addEventListener('ready', function () {
  console.log('probe: JS ready');
  Pebble.sendAppMessage({ Cmd: 1 });  // HELLO: lets the watch time JS start-up (S7)
});

Pebble.addEventListener('appmessage', function (e) {
  var p = e.payload;
  if (p.Cmd === 14) {
    if (!t0) t0 = Date.now();
    msgs++;
    bytes += p.Data ? p.Data.length : 0;
  } else if (p.Cmd === 15) {
    var ms = Date.now() - t0;
    console.log('S3 phone: chunk ' + p.Seq + ': ' + msgs + ' msgs, ' + bytes + ' bytes in ' +
                ms + ' ms (' + Math.round(bytes / Math.max(ms, 1)) + ' KB/s)');
    bytes = 0;
    msgs = 0;
    t0 = 0;
  }
});
