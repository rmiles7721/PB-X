// kitty-tap.js - Kitty graphics and TAP sound for the Shadowscope web terminal
// Shadowscope BBS, 12-2026.  Loaded after media.js; media.js hands it the
// APC strings (ESC _ G ... ESC \ for pictures, ESC _ A ... ESC \ for sound).
//
// Kitty graphics (https://sw.kovidgoyal.net/kitty/graphics-protocol/), the
// parts BBS doors use (bbs-common's kitty package):
//   a=t store, a=T store + show, a=p show, a=d delete, a=q query,
//   a=f / a=c on frame 1 (edit a stored picture in place), PNG (f=100) and
//   raw RGB/RGBA (f=24/32), zlib (o=z), chunked uploads (m=1), quiet (q=1/2).
//   Animation (a=a, extra frames) is answered "not supported", so doors fall
//   back to sending whole pictures.  Pixels are "SyncTERM pixels": 8x16 per
//   character, scaled to the real character size like the sixel pictures,
//   and ESC[14t / ESC[16t report that size.  Pictures stick to their text
//   line (they scroll with it) and are cleared by clear screen (ESC[2J).
//
// TAP sound (terminal audio protocol, complete clips; bbs-common's tap
// package) with the rg-mix-1 extension: a=q query, a=t upload (raw/s16le or
// ogg/opus, chunked), a=p play (p=1) / pause (p=2) / stop (p=3) with volume
// (v), loops (L) and fades (F), a=d delete.  Two buses (b=0 effects, b=1
// music), one sound at a time on each.
(function () {
  'use strict';
  var CW = 8, CH = 16;                         // SyncTERM character cell, in picture pixels
  var LIMIT = 64 * 1024 * 1024;                // decoded picture bytes kept
  var term = null, send = function () {}, layer = null, lctx = null;
  var images = {}, placements = [], pending = null, used = 0, autoId = 0x7f000000;
  var drawQueued = false;

  function ascii(s) { var o = new Uint8Array(s.length); for (var i = 0; i < s.length; i++) o[i] = s.charCodeAt(i) & 255; return o; }
  function b64(s) {
    var bin = atob(s.replace(/[^A-Za-z0-9+/=]/g, ''));
    var out = new Uint8Array(bin.length);
    for (var i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }
  function keys(str) {
    var o = {};
    str.split(',').forEach(function (kv) { var i = kv.indexOf('='); if (i > 0) o[kv.slice(0, i)] = kv.slice(i + 1); });
    return o;
  }
  function num(o, k, d) { var v = parseInt(o[k], 10); return isNaN(v) ? d : v; }

  // ------------------------------------------------------------ replies
  function reply(k, msg) {
    var q = num(k, 'q', 0);
    if (msg === 'OK' ? q >= 1 : q >= 2) return;
    var id = k.i, n = k.I;
    if (id === undefined && n === undefined) return;          // nothing to answer to
    var head = 'i=' + (id || 0) + (n !== undefined ? ',I=' + n : '') + (k.p !== undefined ? ',p=' + k.p : '');
    send(ascii('\x1b_G' + head + ';' + msg + '\x1b\\'));
  }

  // ------------------------------------------------------------ geometry
  function cellPx() {
    try {
      var d = term._core._renderService.dimensions.css.cell;
      if (d && d.width > 0) return { w: d.width, h: d.height };
    } catch (e) {}
    var el = term.element && term.element.querySelector('.xterm-screen');
    return el ? { w: el.clientWidth / term.cols, h: el.clientHeight / term.rows } : { w: 8, h: 16 };
  }
  function cursor() {
    var b = term.buffer.active;
    return { x: b.cursorX, y: b.cursorY };
  }
  function rowOf(p) { return p.marker.line - term.buffer.active.viewportY; }

  // ------------------------------------------------------------ pictures
  function pngSize(bytes) {
    if (bytes.length < 24 || bytes[1] !== 0x50 || bytes[2] !== 0x4e || bytes[3] !== 0x47) return null;
    var w = ((bytes[16] << 24) | (bytes[17] << 16) | (bytes[18] << 8) | bytes[19]) >>> 0;
    var h = ((bytes[20] << 24) | (bytes[21] << 16) | (bytes[22] << 8) | bytes[23]) >>> 0;
    return (w && h) ? { w: w, h: h } : null;
  }
  function inflate(bytes) {
    if (!window.DecompressionStream) return Promise.reject(new Error('no zlib'));
    var ds = new DecompressionStream('deflate');
    var stream = new Blob([bytes]).stream().pipeThrough(ds);
    return new Response(stream).arrayBuffer().then(function (ab) { return new Uint8Array(ab); });
  }
  function newCanvas(w, h) { var c = document.createElement('canvas'); c.width = w; c.height = h; return c; }
  function rawToCanvas(bytes, f, w, h) {
    var bpp = f === 24 ? 3 : 4;
    if (!(w > 0 && h > 0) || w * h > 16e6 || bytes.length < w * h * bpp) return null;
    var c = newCanvas(w, h), x = c.getContext('2d'), id = x.createImageData(w, h), d = id.data;
    for (var i = 0, j = 0; i < w * h; i++, j += bpp) {
      d[i * 4] = bytes[j]; d[i * 4 + 1] = bytes[j + 1]; d[i * 4 + 2] = bytes[j + 2];
      d[i * 4 + 3] = bpp === 4 ? bytes[j + 3] : 255;
    }
    x.putImageData(id, 0, 0);
    return c;
  }
  function pngToCanvas(bytes) {
    return createImageBitmap(new Blob([bytes], { type: 'image/png' })).then(function (bm) {
      var c = newCanvas(bm.width, bm.height);
      c.getContext('2d').drawImage(bm, 0, 0);
      if (bm.close) bm.close();
      return c;
    });
  }
  // Decodes a payload: calls done(canvas) now when it can, otherwise later
  // (returns a promise).  Returns {sync: canvas|null, size, promise}.
  function decode(k, bytes) {
    var f = num(k, 'f', 32), comp = k.o === 'z';
    if ((k.t || 'd') !== 'd') return { error: 'EINVAL:only direct transmission (t=d) is supported' };
    if (f !== 24 && f !== 32 && f !== 100) return { error: 'EINVAL:unknown format' };
    var w = num(k, 's', 0), h = num(k, 'v', 0);
    if (f === 100) {
      if (comp) return { size: null, promise: inflate(bytes).then(pngToCanvas) };
      var sz = pngSize(bytes);
      if (!sz) return { error: 'EBADPNG:not a PNG' };
      return { size: sz, promise: pngToCanvas(bytes) };
    }
    if (comp) return { size: { w: w, h: h }, promise: inflate(bytes).then(function (b) {
      var c = rawToCanvas(b, f, w, h); if (!c) throw new Error('size'); return c; }) };
    var c = rawToCanvas(bytes, f, w, h);
    if (!c) return { error: 'ENODATA:insufficient pixel data' };
    return { size: { w: w, h: h }, sync: c };
  }

  function forget(img) {
    if (img.canvas) used -= img.canvas.width * img.canvas.height * 4;
    delete images[img.id];
  }
  function makeRoom(extra) {
    if (used + extra <= LIMIT) return;
    var ids = Object.keys(images).sort(function (a, b) { return images[a].touched - images[b].touched; });
    for (var n = 0; n < ids.length && used + extra > LIMIT; n++) {
      var img = images[ids[n]];
      if (!placements.some(function (p) { return p.img === img; })) forget(img);
    }
  }
  function setCanvas(img, c) {
    makeRoom(c.width * c.height * 4);
    if (img.canvas) used -= img.canvas.width * img.canvas.height * 4;
    img.canvas = c; img.w = c.width; img.h = c.height;
    used += c.width * c.height * 4;
    redraw();
  }

  function store(k, bytes, then) {
    var id = k.i !== undefined ? num(k, 'i', 0) : (k.I !== undefined ? (k.i = String(++autoId), autoId) : ++autoId);
    var d = decode(k, bytes);
    if (d.error) { reply(k, d.error); return null; }
    var old = images[id];
    if (old) { placements = placements.filter(function (p) { if (p.img === old) { p.marker.dispose(); return false; } return true; }); forget(old); }
    var img = { id: id, w: d.size ? d.size.w : 0, h: d.size ? d.size.h : 0, canvas: null, touched: Date.now() };
    images[id] = img;
    if (d.sync) { setCanvas(img, d.sync); reply(k, 'OK'); if (then) then(img); }
    else {
      if (then) then(img);
      d.promise.then(function (c) { if (images[id] === img) { setCanvas(img, c); reply(k, 'OK'); } },
                     function () { if (images[id] === img) delete images[id]; reply(k, 'EBADPNG:could not decode'); });
    }
    return img;
  }

  function place(k, img) {
    var c = cursor();
    var sx = num(k, 'x', 0), sy = num(k, 'y', 0);
    var p = { img: img, pid: num(k, 'p', 0), z: num(k, 'z', 0),
              x: sx, y: sy, w: num(k, 'w', 0), h: num(k, 'h', 0),
              X: num(k, 'X', 0), Y: num(k, 'Y', 0), col: c.x,
              cols: num(k, 'c', 0), rows: num(k, 'r', 0), marker: term.registerMarker(0) };
    if (!p.marker) return;
    var srcW = (p.w || (img.w - sx)), srcH = (p.h || (img.h - sy));
    // c and/or r given: the picture is scaled into that box (one of them
    // alone keeps the picture's shape); neither: natural size.
    p.fit = p.cols && p.rows ? 'box' : p.cols ? 'cols' : p.rows ? 'rows' : '';
    if (p.fit === 'cols' && srcW > 0) p.rows = Math.max(1, Math.ceil((p.cols * CW - p.X) * srcH / srcW / CH));
    if (p.fit === 'rows' && srcH > 0) p.cols = Math.max(1, Math.ceil((p.rows * CH - p.Y) * srcW / srcH / CW));
    if (!p.cols) p.cols = Math.max(1, Math.ceil((srcW + p.X) / CW));
    if (!p.rows) p.rows = Math.max(1, Math.ceil((srcH + p.Y) / CH));
    if (p.pid) placements = placements.filter(function (q) {           // same placement id: move it
      if (q.img === img && q.pid === p.pid) { q.marker.dispose(); return false; } return true; });
    placements.push(p);
    if (num(k, 'C', 0) !== 1) moveCursor(p.cols, p.rows);
    redraw();
  }
  function moveCursor(cols, rows) {
    try {
      var core = term._core, buf = core.buffer, ih = core._inputHandler;
      for (var i = 1; i < rows; i++) ih.lineFeed();
      buf.x = Math.min(term.cols - 1, buf.x + cols);
    } catch (e) {}
  }

  function hits(p, sel, k) {
    var r = rowOf(p), cur = cursor();
    var inCell = function (x, y) { return x >= p.col && x < p.col + p.cols && y >= r && y < r + p.rows; };
    switch (sel) {
      case 'a': return true;
      case 'i': return p.img.id === num(k, 'i', -1) && (!k.p || p.pid === num(k, 'p', 0));
      case 'c': return inCell(cur.x, cur.y);
      case 'p': return inCell(num(k, 'x', 1) - 1, num(k, 'y', 1) - 1);
      case 'x': var x = num(k, 'x', 1) - 1; return x >= p.col && x < p.col + p.cols;
      case 'y': var y = num(k, 'y', 1) - 1; return y >= r && y < r + p.rows;
      case 'z': return p.z === num(k, 'z', 0);
    }
    return false;
  }
  function del(k) {
    var d = k.d || 'a', sel = d.toLowerCase(), free = d !== sel, gone = [];
    placements = placements.filter(function (p) {
      if (hits(p, sel, k)) { p.marker.dispose(); gone.push(p.img); return false; }
      return true;
    });
    if (free) {
      gone.forEach(function (img) { if (!placements.some(function (p) { return p.img === img; })) forget(img); });
      if (sel === 'i' && images[num(k, 'i', -1)] && !k.p) forget(images[num(k, 'i', -1)]);
    }
    redraw();
  }

  function edit(k, bytes) {                     // a=f on frame 1: paint into the stored picture
    var img = images[num(k, 'i', -1)];
    if (!img || !img.canvas) { reply(k, 'ENOENT:no such image'); return; }
    var d = decode(k, bytes);
    if (d.error) { reply(k, d.error); return; }
    var x = num(k, 'x', 0), y = num(k, 'y', 0), replace = num(k, 'X', 0) === 1;
    function paint(c) {
      var g = img.canvas.getContext('2d');
      if (replace) g.clearRect(x, y, c.width, c.height);
      g.drawImage(c, x, y);
      img.touched = Date.now(); redraw(); reply(k, 'OK');
    }
    if (d.sync) paint(d.sync); else d.promise.then(paint, function () { reply(k, 'EBADPNG:could not decode'); });
  }
  function compose(k) {                          // a=c within frame 1
    var img = images[num(k, 'i', -1)];
    if (!img || !img.canvas) { reply(k, 'ENOENT:no such image'); return; }
    var w = num(k, 'w', img.w), h = num(k, 'h', img.h), sx = num(k, 'x', 0), sy = num(k, 'y', 0);
    var dx = num(k, 'X', 0), dy = num(k, 'Y', 0);
    var tmp = newCanvas(w, h); tmp.getContext('2d').drawImage(img.canvas, sx, sy, w, h, 0, 0, w, h);
    var g = img.canvas.getContext('2d');
    if (num(k, 'C', 0) === 1) g.clearRect(dx, dy, w, h);
    g.drawImage(tmp, dx, dy);
    redraw(); reply(k, 'OK');
  }

  function command(k, payload) {
    var a = k.a || 't';
    if (a === 'd') { del(k); return; }
    if (a === 'p') {
      var img = images[num(k, 'i', -1)];
      if (!img) { reply(k, 'ENOENT:no such image'); return; }
      img.touched = Date.now(); place(k, img); reply(k, 'OK'); return;
    }
    if (a === 'a') { reply(k, 'ENOTSUP:animation is not supported'); return; }
    if (a === 'c') {
      if (num(k, 'r', 1) === 1 && num(k, 'c', 1) === 1) compose(k); else reply(k, 'ENOTSUP:only frame 1');
      return;
    }
    var bytes;
    try { bytes = b64(payload); } catch (e) { reply(k, 'EINVAL:bad base64'); return; }
    if (a === 'f') { if (num(k, 'r', 0) === 1) edit(k, bytes); else reply(k, 'ENOTSUP:only frame 1'); return; }
    if (a === 'q') { var d = decode(k, bytes); reply(k, d.error || 'OK'); return; }
    if (a === 't') { store(k, bytes); return; }
    if (a === 'T') { store(k, bytes, function (img) { place(k, img); }); return; }
    reply(k, 'EINVAL:unknown action');
  }

  // One graphics APC string (after the leading "G"), in the terminal's
  // parse order, so the cursor is where the BBS left it.
  function graphics(s) {
    var semi = s.indexOf(';');
    var k = keys(semi < 0 ? s : s.slice(0, semi)), payload = semi < 0 ? '' : s.slice(semi + 1);
    var more = num(k, 'm', 0) === 1;
    if (pending) {                               // a chunk of an upload in progress
      pending.parts.push(payload);
      if (k.q !== undefined) pending.k.q = k.q;
      if (more) return;
      var p = pending; pending = null;
      command(p.k, p.parts.join(''));
      return;
    }
    if (more) { pending = { k: k, parts: [payload] }; return; }
    command(k, payload);
  }

  function clearPlacements() { placements.forEach(function (p) { p.marker.dispose(); }); placements = []; redraw(); }

  // ------------------------------------------------------------ drawing
  function redraw() {
    if (drawQueued) return;
    drawQueued = true;
    requestAnimationFrame(draw);
  }
  function draw() {
    drawQueued = false;
    if (!term || !term.element) return;
    var screen = term.element.querySelector('.xterm-screen');
    if (!screen) return;
    if (!layer) {
      layer = document.createElement('canvas');
      layer.className = 'kitty-layer';
      layer.style.cssText = 'position:absolute;left:0;top:0;pointer-events:none;z-index:10;';
      screen.appendChild(layer);
      lctx = layer.getContext('2d');
    }
    var dpr = window.devicePixelRatio || 1, cw = screen.clientWidth, ch = screen.clientHeight;
    if (layer.width !== Math.round(cw * dpr) || layer.height !== Math.round(ch * dpr)) {
      layer.width = Math.round(cw * dpr); layer.height = Math.round(ch * dpr);
      layer.style.width = cw + 'px'; layer.style.height = ch + 'px';
    }
    lctx.setTransform(1, 0, 0, 1, 0, 0);
    lctx.clearRect(0, 0, layer.width, layer.height);
    if (!placements.length) return;
    placements = placements.filter(function (p) { return !p.marker.isDisposed; });
    var cell = cellPx(), sx = cell.w / CW, sy = cell.h / CH;
    lctx.setTransform(dpr, 0, 0, dpr, 0, 0);
    lctx.imageSmoothingEnabled = false;
    placements.slice().sort(function (a, b) { return a.z - b.z; }).forEach(function (p) {
      var img = p.img;
      if (!img.canvas) return;
      var r = rowOf(p);
      if (r + p.rows < 0 || r >= term.rows) return;
      var srcW = p.w || (img.w - p.x), srcH = p.h || (img.h - p.y);
      if (srcW <= 0 || srcH <= 0) return;
      var x = p.col * cell.w + p.X * sx, y = r * cell.h + p.Y * sy;
      var w = srcW * sx, h = srcH * sy;
      if (p.fit === 'box') { w = p.cols * cell.w - p.X * sx; h = p.rows * cell.h - p.Y * sy; }
      else if (p.fit === 'cols') { w = p.cols * cell.w - p.X * sx; h = w * srcH / srcW; }
      else if (p.fit === 'rows') { h = p.rows * cell.h - p.Y * sy; w = h * srcW / srcH; }
      lctx.drawImage(img.canvas, p.x, p.y, srcW, srcH, x, y, w, h);
    });
  }

  function attach(t, sendFn) {
    term = t; send = sendFn || send;
    // Kitty strings reach the parser as OSC 7779 (xterm.js 5 has no APC hook).
    term.parser.registerOscHandler(7779, function (data) {
      try { graphics(data); } catch (e) { if (window.console) console.warn('kitty', e); }
      return true;
    });
    term.parser.registerCsiHandler({ final: 'J' }, function (params) {
      if (params[0] === 2 || params[0] === 3) clearPlacements();
      return false;                              // xterm.js still clears the text
    });
    term.parser.registerEscHandler({ final: 'c' }, function () { reset(); return false; });
    term.parser.registerCsiHandler({ final: 't' }, function (params) {
      if (params[0] === 14) { send(ascii('\x1b[4;' + term.rows * CH + ';' + term.cols * CW + 't')); return true; }
      if (params[0] === 16) { send(ascii('\x1b[6;' + CH + ';' + CW + 't')); return true; }
      return false;
    });
    term.onRender(redraw);
    term.onResize(redraw);
    term.onScroll(redraw);
  }

  function reset() {
    clearPlacements();
    images = {}; used = 0; pending = null;
    tapReset();
  }

  // ------------------------------------------------------------ TAP sound
  var actx = null, clips = {}, uploads = {}, buses = [null, null];
  var OPUS = (function () { try { return !!new Audio().canPlayType('audio/ogg; codecs="opus"'); } catch (e) { return false; } })();

  function ctx() {
    if (!actx) {
      var AC = window.AudioContext || window.webkitAudioContext;
      if (!AC) return null;
      try { actx = new AC(); } catch (e) { return null; }
    }
    if (actx.state === 'suspended') { try { actx.resume(); } catch (e) {} }
    return actx;
  }
  ['keydown', 'mousedown', 'touchstart'].forEach(function (ev) { document.addEventListener(ev, function () { if (actx) ctx(); }, true); });

  function pcmBuffer(c, bytes, rate, chans) {
    var frames = Math.floor(bytes.length / (2 * chans));
    if (!frames) return null;
    var buf = c.createBuffer(chans, frames, rate);
    for (var ch = 0; ch < chans; ch++) {
      var out = buf.getChannelData(ch);
      for (var i = 0; i < frames; i++) {
        var o = (i * chans + ch) * 2, v = bytes[o] | (bytes[o + 1] << 8);
        if (v & 0x8000) v -= 0x10000;
        out[i] = v / 32768;
      }
    }
    return buf;
  }

  function finishUpload(u) {
    var c = ctx(), bytes = u.parts.length === 1 ? u.parts[0] : concat(u.parts);
    if (!c) return;
    var clip = { bus: u.bus, buffer: null };
    stopClip(u.id, 0);
    clips[u.id] = clip;
    if (u.fmt === 'raw/s16le') clip.buffer = pcmBuffer(c, bytes, u.rate, u.chans);
    else if (u.fmt === 'ogg/opus') {
      clip.ready = c.decodeAudioData(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.length))
        .then(function (b) { clip.buffer = b; if (clip.wantPlay) { var w = clip.wantPlay; clip.wantPlay = null; start(u.id, w); } },
              function () { delete clips[u.id]; });
    }
  }
  function concat(parts) {
    var n = 0; parts.forEach(function (p) { n += p.length; });
    var out = new Uint8Array(n), o = 0;
    parts.forEach(function (p) { out.set(p, o); o += p.length; });
    return out;
  }

  function stopBus(bus, fadeMs) {
    var cur = buses[bus];
    if (!cur) return;
    buses[bus] = null;
    var c = actx, t = c ? c.currentTime : 0;
    try {
      if (fadeMs > 0 && c) {
        cur.gain.gain.cancelScheduledValues(t);
        cur.gain.gain.setValueAtTime(cur.gain.gain.value, t);
        cur.gain.gain.linearRampToValueAtTime(0, t + fadeMs / 1000);
        cur.src.stop(t + fadeMs / 1000 + 0.02);
      } else cur.src.stop();
    } catch (e) {}
  }
  function stopClip(id, fadeMs) {
    for (var b = 0; b < 2; b++) if (buses[b] && buses[b].id === id) stopBus(b, fadeMs);
  }

  function start(id, o) {
    var clip = clips[id], c = ctx();
    if (!clip || !c) return;
    if (!clip.buffer) { if (clip.ready) clip.wantPlay = o; return; }
    var bus = clip.bus;
    stopBus(bus, o.fade);                        // one sound at a time per bus
    var src = c.createBufferSource(), g = c.createGain(), t = c.currentTime;
    var vol = (o.vol > 0 && o.vol <= 100 ? o.vol : 100) / 100;
    src.buffer = clip.buffer;
    src.connect(g); g.connect(c.destination);
    if (o.fade > 0) { g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(vol, t + o.fade / 1000); }
    else g.gain.value = vol;
    var offset = o.offset || 0, dur = clip.buffer.duration;
    if (o.loops === -1) src.loop = true;
    else if (o.loops > 0) { src.loop = true; src.start(t, offset); src.stop(t + dur * (o.loops + 1) - offset); }
    if (!(o.loops > 0)) src.start(t, offset);
    var entry = { id: id, src: src, gain: g, began: t - offset, dur: dur, opts: o };
    buses[bus] = entry;
    src.onended = function () { if (buses[bus] === entry) buses[bus] = null; };
  }

  function tap(s) {                              // one APC string after the leading "A"
    var semi = s.indexOf(';');
    var k = keys(semi < 0 ? s : s.slice(0, semi)), payload = semi < 0 ? '' : s.slice(semi + 1);
    var a = k.a, id = num(k, 'i', 0);
    if (a === 'q') {
      send(ascii('\x1b_Aa=q;OK;V=1,r=48000|44100,c=1|2,s=raw/s16le' + (OPUS ? '|ogg/opus' : '') + ',x=rg-mix-1\x1b\\'));
      return;
    }
    if (a === 't') {
      var u = uploads[id];
      if (!u || k.t !== undefined) {            // first chunk
        u = uploads[id] = { id: id, fmt: k.s || 'raw/s16le', rate: num(k, 'r', 48000), chans: num(k, 'c', 1),
                            bus: num(k, 'b', 0) === 1 ? 1 : 0, parts: [] };
      }
      try { u.parts.push(b64(payload)); } catch (e) { delete uploads[id]; return; }
      if (num(k, 'm', 0) !== 1) { delete uploads[id]; finishUpload(u); }
      return;
    }
    if (a === 'p') {
      var p = num(k, 'p', 1), fade = Math.min(10000, num(k, 'F', 0));
      if (p === 3) { stopClip(id, fade); return; }
      if (p === 2) {
        for (var b = 0; b < 2; b++) {
          var cur = buses[b];
          if (cur && cur.id === id && actx) {
            clips[id].paused = (actx.currentTime - cur.began) % cur.dur;
            clips[id].pausedOpts = cur.opts;
            stopBus(b, fade);
          }
        }
        return;
      }
      var clip = clips[id];
      if (!clip) return;
      var loops = k.L === undefined ? 0 : (k.L === '4294967295' ? -1 : num(k, 'L', 0));
      var opts = { vol: num(k, 'v', 100), loops: loops, fade: fade, offset: 0 };
      if (num(k, 'k', 0) === 1 && clip.paused !== undefined) opts.offset = clip.paused;
      clip.paused = undefined;
      start(id, opts);
      return;
    }
    if (a === 'd') { stopClip(id, 0); delete clips[id]; delete uploads[id]; }
  }

  function tapReset() {
    stopBus(0, 0); stopBus(1, 0);
    clips = {}; uploads = {};
  }

  window.SSKittyTap = { attach: attach, graphics: graphics, tap: tap, reset: reset,
    stats: function () {                        // for testing / the browser console
      return { placements: placements.map(function (p) { return [p.img.id, rowOf(p), p.col]; }),
               images: Object.keys(images).length, bytes: used,
               buses: buses.map(function (b) { return b && b.id; }), clips: Object.keys(clips).length };
    } };
})();
