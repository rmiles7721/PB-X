// media.js - sixel pictures and SyncTERM sound for the Shadowscope web terminal
// Shadowscope BBS, 11-2026.  Used by term.js; needs xterm.js 5.5 and
// addon-image.js (xterm.js image addon 0.8.0, MIT).
//
// Pictures: doors such as NESDoor draw with sixel graphics sized for
// SyncTERM's 640x400 screen (8x16 pixel characters).  The image addon puts
// one sixel pixel on one browser pixel, which would make pictures the wrong
// size for our scaled font, so here every picture is taken in as if the
// characters were 8x16 and then scaled to the real character size (with
// hard pixel edges), exactly like the text around it.
//
// Sound: SyncTERM's audio commands arrive as APC strings
//   ESC _ SyncTERM:C;S;<name>;<base64 file> ESC \     store a file
//   ESC _ SyncTERM:A;Load;S=<slot>;<name> ESC \       load it into a slot
//   ESC _ SyncTERM:A;Queue;C=<ch>;S=<slot>;V=<vol> ESC \   play after what's queued
//   ESC _ SyncTERM:A;Flush;C=<ch> ESC \               stop the channel
// They are taken out of the data before it reaches xterm.js and played with
// the browser's Web Audio.  WAV (PCM 8/16 bit) files are understood.
//
// Kitty graphics (ESC _ G) and TAP sound (ESC _ A a=...) are passed on to
// kitty-tap.js.
(function () {
  'use strict';

  var NOMINAL = { width: 8, height: 16 };     // SyncTERM character cell

  // ------------------------------------------------------------ pictures
  function attachImages(term) {
    if (!window.ImageAddon || !window.ImageAddon.ImageAddon) return null;
    var addon = new window.ImageAddon.ImageAddon({
      sixelSupport: true, iipSupport: false, sixelScrolling: true,
      storageLimit: 64, showPlaceholder: false
    });
    term.loadAddon(addon);
    try {
      var st = addon._storage, rd = addon._renderer;
      var desc = Object.getOwnPropertyDescriptor(Object.getPrototypeOf(rd), 'cellSize');
      var nominal = false;
      Object.defineProperty(rd, 'cellSize', {
        configurable: true,
        get: function () { return nominal ? NOMINAL : desc.get.call(rd); }
      });
      var addImage = st.addImage;
      st.addImage = function (img) {
        nominal = true;
        try { return addImage.call(st, img); } finally { nominal = false; }
      };
      // scale pictures with hard pixel edges (the addon's own scaling smooths them)
      rd._rescaleImage = function (spec, cw, ch) {
        if (cw === spec.actualCellSize.width && ch === spec.actualCellSize.height) return;
        var ow = spec.origCellSize.width, oh = spec.origCellSize.height;
        if (cw === ow && ch === oh) {
          spec.actual = spec.orig;
          spec.actualCellSize.width = ow; spec.actualCellSize.height = oh;
          return;
        }
        // The addon cuts the picture into ceil(width / cell width) tiles per
        // row; keep that equal to the count it was stored with (a scaled
        // width like 193px over 19.26px cells would otherwise give one more
        // tile per row and scramble every row after the first).
        var cols = Math.ceil(spec.orig.width / ow), rows = Math.ceil(spec.orig.height / oh);
        var w = Math.max(1, Math.min(Math.ceil(spec.orig.width * cw / ow), Math.floor(cols * cw - 0.01)));
        var h = Math.max(1, Math.min(Math.ceil(spec.orig.height * ch / oh), Math.floor(rows * ch - 0.01)));
        var c = document.createElement('canvas');
        c.width = w; c.height = h;
        var ctx = c.getContext('2d');
        if (!ctx) return;
        ctx.imageSmoothingEnabled = false;
        ctx.drawImage(spec.orig, 0, 0, w, h);
        spec.actual = c;
        spec.actualCellSize.width = cw; spec.actualCellSize.height = ch;
      };
    } catch (e) {
      if (window.console) console.warn('media.js: picture scaling not available', e);
    }
    return addon;
  }

  // ------------------------------------------------------------ sound
  var actx = null, files = {}, slots = {}, chans = {};

  function audioContext() {
    if (!actx) {
      var AC = window.AudioContext || window.webkitAudioContext;
      if (!AC) return null;
      try { actx = new AC(); } catch (e) { return null; }
    }
    if (actx.state === 'suspended') { try { actx.resume(); } catch (e) {} }
    return actx;
  }
  // browsers only allow sound after the visitor clicks or types
  function unlock() { audioContext(); }
  document.addEventListener('keydown', unlock, true);
  document.addEventListener('mousedown', unlock, true);
  document.addEventListener('touchstart', unlock, true);

  function b64bytes(s) {
    var bin = atob(s.replace(/[^A-Za-z0-9+/=]/g, ''));
    var out = new Uint8Array(bin.length);
    for (var i = 0; i < bin.length; i++) out[i] = bin.charCodeAt(i);
    return out;
  }

  function wavToBuffer(ctx, b) {               // PCM WAV -> AudioBuffer
    function u32(o) { return b[o] | (b[o + 1] << 8) | (b[o + 2] << 16) | (b[o + 3] << 24) >>> 0; }
    function u16(o) { return b[o] | (b[o + 1] << 8); }
    if (b.length < 44 || String.fromCharCode(b[0], b[1], b[2], b[3]) !== 'RIFF') return null;
    var p = 12, fmt = null, data = null, dlen = 0;
    while (p + 8 <= b.length) {
      var id = String.fromCharCode(b[p], b[p + 1], b[p + 2], b[p + 3]), len = u32(p + 4);
      if (id === 'fmt ') fmt = p + 8;
      else if (id === 'data') { data = p + 8; dlen = Math.min(len, b.length - data); break; }
      p += 8 + len + (len & 1);
    }
    if (fmt === null || data === null || u16(fmt) !== 1) return null;
    var ch = u16(fmt + 2), rate = u32(fmt + 4), bits = u16(fmt + 14);
    var bytes = bits / 8, frames = Math.floor(dlen / (bytes * ch));
    if (!frames || ch < 1 || (bits !== 8 && bits !== 16) || rate < 3000 || rate > 192000) return null;
    var buf = ctx.createBuffer(ch, frames, rate);
    for (var c = 0; c < ch; c++) {
      var out = buf.getChannelData(c);
      for (var i = 0; i < frames; i++) {
        var o = data + (i * ch + c) * bytes;
        if (bits === 8) out[i] = (b[o] - 128) / 128;
        else { var v = b[o] | (b[o + 1] << 8); if (v & 0x8000) v -= 0x10000; out[i] = v / 32768; }
      }
    }
    return buf;
  }

  function chan(n) {
    if (!chans[n]) chans[n] = { next: 0, playing: [] };
    return chans[n];
  }

  function queue(c, slot, vol) {
    var ctx = audioContext();
    var buf = slots[slot];
    if (!ctx || !buf || ctx.state !== 'running') return;
    var ch = chan(c), now = ctx.currentTime;
    if (ch.next < now + 0.05) ch.next = now + 0.15;   // (re)start with a small cushion
    if (ch.next > now + 2) return;                    // fell far behind - drop, don't lag
    var src = ctx.createBufferSource(), g = ctx.createGain();
    g.gain.value = Math.max(0, Math.min(100, vol)) / 100;
    src.buffer = buf;
    src.connect(g); g.connect(ctx.destination);
    src.start(ch.next);
    ch.next += buf.duration;
    ch.playing.push(src);
    src.onended = function () {
      var i = ch.playing.indexOf(src);
      if (i >= 0) ch.playing.splice(i, 1);
    };
  }

  function flush(c) {
    var ch = chan(c);
    ch.playing.forEach(function (s) { try { s.stop(); } catch (e) {} });
    ch.playing = []; ch.next = 0;
  }

  function args(parts) {                       // ["S=3","V=70"] -> {S:"3",V:"70"}
    var o = {};
    parts.forEach(function (p) { var i = p.indexOf('='); if (i > 0) o[p.slice(0, i)] = p.slice(i + 1); });
    return o;
  }

  function command(s) {                        // one APC string, without ESC _ / ESC \
    if (s.slice(0, 9) !== 'SyncTERM:') return;
    var body = s.slice(9);
    if (body.slice(0, 4) === 'C;S;') {        // store file: C;S;name;base64
      var semi = body.indexOf(';', 4);
      if (semi < 0) return;
      var name = body.slice(4, semi);
      try { files[name] = b64bytes(body.slice(semi + 1)); } catch (e) {}
      return;
    }
    var parts = body.split(';');
    if (parts[0] !== 'A') return;
    var op = parts[1], a = args(parts.slice(2));
    if (op === 'Load') {
      var fname = parts[parts.length - 1], ctx = audioContext();
      if (ctx && files[fname] && a.S !== undefined) {
        var buf = wavToBuffer(ctx, files[fname]);
        if (buf) slots[a.S] = buf;
      }
    } else if (op === 'Queue') {
      queue(a.C || '0', a.S, a.V === undefined ? 100 : +a.V);
    } else if (op === 'Flush') {
      flush(a.C || '0');
    }
  }

  // ------------------------------------------------------------ APC filter
  // Takes the raw bytes from the BBS, returns them minus any APC strings
  // (which are handled above).  Works across chunk boundaries.
  var st = 0, apc = [];                        // 0 data, 1 ESC, 2 in APC, 3 APC ESC
  var MAXAPC = 4 * 1024 * 1024;
  function filter(bytes) {
    var n = bytes.length, i;
    if (st === 0) {                            // fast path: nothing that could start an APC
      for (i = 0; i < n; i++) if (bytes[i] === 27) break;
      if (i === n) return bytes;
    }
    var out = [];
    for (i = 0; i < n; i++) {
      var b = bytes[i];
      if (st === 0) {
        if (b === 27) st = 1;
        else out.push(b);
      } else if (st === 1) {
        if (b === 95) { st = 2; apc = []; }                     // ESC _
        else { st = 0; out.push(27); if (b === 27) { st = 1; } else out.push(b); }
      } else if (st === 2) {
        if (b === 27) st = 3;
        else if (apc.length < MAXAPC) apc.push(b);
      } else {                                                  // after ESC inside APC
        if (b === 92) {                                         // ESC \ = end
          st = 0;
          var s = '';
          for (var j = 0; j < apc.length; j += 8192)
            s += String.fromCharCode.apply(null, apc.slice(j, j + 8192));
          apc = [];
          var K = window.SSKittyTap;
          if (K && s.charCodeAt(0) === 71) {                   // "G": Kitty graphics -
            // handed to xterm.js in stream order as OSC 7779 (kitty-tap.js),
            // so the picture lands where the cursor is at that point
            out.push(27, 93, 55, 55, 55, 57, 59);
            for (var q = 1; q < s.length; q++) out.push(s.charCodeAt(q));
            out.push(27, 92);
          } else if (K && s.charCodeAt(0) === 65 && s.charAt(1) !== ';') {   // "A": TAP sound
            try { K.tap(s.slice(1)); } catch (e) {}
          } else {
            try { command(s); } catch (e) {}
          }
        } else { st = 2; apc.push(27); if (b !== 27) apc.push(b); else st = 3; }
      }
    }
    return out;
  }
  // a pending lone ESC at a chunk end is held until the next chunk
  function reset() { st = 0; apc = []; Object.keys(chans).forEach(flush); }


  // ------------------------------------------------------------ ANSI music
  // Old DOS doors play tunes with  ESC [ M <BASIC PLAY string> Ctrl-N  (also
  // ESC [ N and ESC [ | as the start).  The string is taken out of the data and
  // played as a PC-speaker style square wave.  ESC [ M is also "delete line",
  // so it is only treated as music when everything up to the Ctrl-N is valid
  // PLAY text; otherwise the bytes are passed through unchanged.
  var mst = 0, mbuf = [], mnext = 0;
  var MML = /^[A-Ga-gLlOoTtPpRrNnMmBbFfSs0-9#+\-.<> ]$/;
  function playMML(str) {
    var ctx = audioContext();
    if (!ctx || ctx.state !== 'running') return;
    var s = str.toUpperCase(), i = 0, tempo = 120, len = 4, oct = 4, art = 7 / 8;
    var t = Math.max(mnext, ctx.currentTime + 0.05);
    if (t > ctx.currentTime + 30) return;                // way behind - skip
    function num() { var m = /^\d+/.exec(s.slice(i)); if (!m) return null; i += m[0].length; return +m[0]; }
    function dots(d) { var f = 1, add = 0.5; while (s[i] === '.') { f += add; add /= 2; i++; } return d * f; }
    function dur(l) { return (4 / l) * (60 / tempo); }
    function tone(semi, d) {                             // semi: 0 = C in octave 0
      var f = 261.63 * Math.pow(2, (semi - 36) / 12);   // octave 3 starts at middle C
      var on = d * art;
      if (f < 20 || f > 12000) { t += d; return; }
      var o = ctx.createOscillator(), g = ctx.createGain();
      o.type = 'square'; o.frequency.value = f;
      g.gain.setValueAtTime(0.06, t); g.gain.setValueAtTime(0, t + on);
      o.connect(g); g.connect(ctx.destination);
      o.start(t); o.stop(t + on + 0.01);
      t += d;
    }
    var SEMI = { C: 0, D: 2, E: 4, F: 5, G: 7, A: 9, B: 11 };
    while (i < s.length) {
      var c = s[i++], n;
      if (c === ' ') continue;
      if (SEMI[c] !== undefined) {
        var semi = SEMI[c];
        if (s[i] === '#' || s[i] === '+') { semi++; i++; } else if (s[i] === '-') { semi--; i++; }
        n = num();
        tone(oct * 12 + semi, dots(dur(n || len)));
      } else if (c === 'N') {
        n = num() || 0;
        var d = dots(dur(len));
        if (n === 0) t += d; else tone(n - 1, d);
      } else if (c === 'P' || c === 'R') {
        n = num(); t += dots(dur(n || len));
      } else if (c === 'L') { n = num(); if (n) len = Math.min(64, Math.max(1, n)); }
      else if (c === 'O') { n = num(); if (n !== null) oct = Math.min(6, Math.max(0, n)); }
      else if (c === 'T') { n = num(); if (n) tempo = Math.min(255, Math.max(32, n)); }
      else if (c === '<') { if (oct > 0) oct--; }
      else if (c === '>') { if (oct < 6) oct++; }
      else if (c === 'M') {
        var m = s[i++];
        if (m === 'N') art = 7 / 8; else if (m === 'L') art = 1; else if (m === 'S') art = 3 / 4;
      }
    }
    mnext = t;
  }
  function music(bytes) {
    var n = bytes.length, i;
    if (mst === 0) {
      for (i = 0; i < n; i++) if (bytes[i] === 27) break;
      if (i === n) return bytes;
    }
    var out = [];
    function spill() { for (var k = 0; k < mbuf.length; k++) out.push(mbuf[k]); mbuf = []; }
    for (i = 0; i < n; i++) {
      var b = bytes[i];
      if (mst === 0) {
        if (b === 27) { mst = 1; mbuf = [27]; } else out.push(b);
      } else if (mst === 1) {
        if (b === 91) { mst = 2; mbuf.push(b); }
        else { mst = 0; spill(); i--; }
      } else if (mst === 2) {
        if (b === 77 || b === 78 || b === 124) { mst = 3; mbuf.push(b); }
        else { mst = 0; spill(); i--; }
      } else {
        if (b === 14) {                                  // Ctrl-N ends the tune
          var str = String.fromCharCode.apply(null, mbuf.slice(3));
          mbuf = []; mst = 0;
          try { playMML(str); } catch (e) {}
        } else if (mbuf.length < 2048 && MML.test(String.fromCharCode(b))) {
          mbuf.push(b);
        } else { mst = 0; spill(); i--; }
      }
    }
    return out;
  }

  window.SSMedia = { attachImages: attachImages, filter: function (b) { return music(filter(b)); }, reset: function () { reset(); mst = 0; mbuf = []; mnext = 0; if (window.SSKittyTap) SSKittyTap.reset(); }, unlock: unlock };
})();
