// Browser runtime for Cardputer apps: screen, keyboards, sound, sensors, NVS.
// The wasm side (web/shim/web_platform.cpp) calls window.CP; the page calls CP.start({app, factory}).
(function () {
  'use strict';
  const W = 240, H = 135;

  // ---------- keyboard matrix (same coordinates as M5Cardputer: x 0..13, y 0..3) ----------
  const ROWS = [
    ['`', '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', '-', '=', 'del'],
    ['tab', 'q', 'w', 'e', 'r', 't', 'y', 'u', 'i', 'o', 'p', '[', ']', '\\'],
    ['fn', 'shift', 'a', 's', 'd', 'f', 'g', 'h', 'j', 'k', 'l', ';', "'", 'enter'],
    ['ctrl', 'opt', 'alt', 'z', 'x', 'c', 'v', 'b', 'n', 'm', ',', '.', '/', 'space'],
  ];
  const SHIFTED = { '`': '~', '1': '!', '2': '@', '3': '#', '4': '$', '5': '%', '6': '^', '7': '&', '8': '*', '9': '(', '0': ')', '-': '_', '=': '+', '[': '{', ']': '}', '\\': '|', ';': ':', "'": '"', ',': '<', '.': '>', '/': '?' };
  const POS = {};
  ROWS.forEach((r, y) => r.forEach((k, x) => { POS[k] = [x, y]; }));
  const FN = POS.fn;
  const ARROW = { ArrowUp: POS[';'], ArrowDown: POS['.'], ArrowLeft: POS[','], ArrowRight: POS['/'] };  // Fn + ; . , /  on the device
  const CODE = { Backquote: '`', Escape: '`', Minus: '-', Equal: '=', Backspace: 'del', Delete: 'del', Tab: 'tab', BracketLeft: '[', BracketRight: ']', Backslash: '\\',
    Semicolon: ';', Quote: "'", Enter: 'enter', NumpadEnter: 'enter', Comma: ',', Period: '.', Slash: '/', Space: 'space',
    ShiftLeft: 'shift', ShiftRight: 'shift', ControlLeft: 'ctrl', ControlRight: 'ctrl', MetaLeft: 'opt', MetaRight: 'opt', AltLeft: 'fn', AltRight: 'fn', F3: 'alt' };
  for (let i = 0; i < 10; i++) CODE['Digit' + i] = String(i);
  for (const c of 'ABCDEFGHIJKLMNOPQRSTUVWXYZ') CODE['Key' + c] = c.toLowerCase();

  const held = new Map();        // source id -> [x, y]
  const latched = new Set();     // on-screen modifiers latched for the next key
  let g0 = 0;                    // BtnA (the G0 button)
  const listeners = [];
  const changed = () => listeners.forEach((f) => f());

  function press(id, pos) { held.set(id, pos); changed(); }
  function release(id) { if (held.delete(id)) changed(); }

  function activeKeys() {
    const seen = new Set(), out = [];
    const add = (p) => { const k = p[0] + ',' + p[1]; if (!seen.has(k)) { seen.add(k); out.push(p); } };
    held.forEach((p) => add(p));
    latched.forEach((m) => add(POS[m]));
    return out;
  }

  // ---------- tilt ----------
  const tilt = { pad: [0, 0], dev: null, devOn: false };
  function imu() {
    if (tilt.devOn && tilt.dev) return tilt.dev;
    const ax = tilt.pad[0], ay = tilt.pad[1];
    return [ax, ay, Math.sqrt(Math.max(0, 1 - ax * ax - ay * ay))];
  }

  // ---------- sound ----------
  const snd = (function () {
    let ctx = null, master = null, vol = 1;
    const CH = 8;
    const chs = [];
    for (let i = 0; i < CH; i++) chs.push({ osc: null, gain: null, until: 0, next: 0, src: [], vol: 1, pend: null, rr: 0 });
    let rr = 0;
    // The browser only lets sound start after a user gesture: before that the context does not exist and
    // queued PCM runs on a virtual clock (so the app's audio loop keeps its pace), tones are dropped.
    let unlocked = false;
    const vnow = () => (ctx ? ctx.currentTime : performance.now() / 1000);
    function ensure() {
      if (!ctx && unlocked) {
        const AC = window.AudioContext || window.webkitAudioContext;
        if (!AC) return null;
        ctx = new AC({ latencyHint: 'interactive' });
        master = ctx.createGain(); master.gain.value = vol * 0.5; master.connect(ctx.destination);
        chs.forEach((c) => { c.next = 0; c.pend = null; });
      }
      return ctx;
    }
    const hooks = [];
    function resume() {
      unlocked = true; const c = ensure(); if (c && c.state !== 'running') c.resume().catch(() => {});
      if (c) while (hooks.length) hooks.shift()();
      return c;
    }
    function pick(ch, stop) {
      if (ch >= 0) return Math.min(ch, CH - 1);
      if (stop) return 0;
      for (let i = 0; i < CH; i++) { const c = chs[(rr + i) % CH]; if (!c.osc && c.next < vnow()) { rr = (rr + i + 1) % CH; return (rr + CH - 1) % CH; } }
      rr = (rr + 1) % CH; return rr;
    }
    function killTone(c) {
      if (c.osc) { try { c.osc.stop(); } catch (e) {} try { c.osc.disconnect(); c.gain.disconnect(); } catch (e) {} c.osc = null; }
    }
    function tone(f, ms, ch, stop) {
      const x = ensure(); if (!x) return;
      ch = pick(ch, stop);
      const c = chs[ch];
      if (stop || c.osc) killTone(c);
      if (!(f > 0)) return;
      const t = x.currentTime, dur = Math.min(ms, 3600000) / 1000;
      const o = x.createOscillator(), g = x.createGain();
      o.type = 'square'; o.frequency.value = f;
      g.gain.setValueAtTime(0, t); g.gain.linearRampToValueAtTime(c.vol, t + 0.003);
      g.gain.setValueAtTime(c.vol, t + Math.max(0.004, dur - 0.004)); g.gain.linearRampToValueAtTime(0, t + dur);
      o.connect(g); g.connect(master);
      o.start(t); o.stop(t + dur + 0.01);
      c.osc = o; c.gain = g; c.until = t + dur;
      o.onended = () => { if (c.osc === o) c.osc = null; };
    }
    function flush(c) {
      const p = c.pend; if (!p || !p.n) return; c.pend = null;
      const x = ctx; if (!x) return;
      const frames = p.n / p.ch;
      const buf = x.createBuffer(p.ch, frames, p.rate);
      for (let k = 0; k < p.ch; k++) {
        const d = buf.getChannelData(k);
        let o = 0;
        for (const part of p.parts) for (let i = k; i < part.length; i += p.ch) d[o++] = part[i];
      }
      const t0 = Math.max(x.currentTime + 0.012, c.next);
      const s = x.createBufferSource(); s.buffer = buf;
      const g = x.createGain(); g.gain.value = c.vol; s.connect(g); g.connect(master);
      s.start(t0); c.next = t0 + buf.duration;
      c.src.push(s); s.onended = () => { c.src = c.src.filter((q) => q !== s); try { g.disconnect(); } catch (e) {} };
    }
    function pcm(a, kind, rate, stereo, rep, ch, stop) {
      const x = ensure();
      ch = pick(ch, stop); const c = chs[ch];
      if (stop) { stopCh(ch); }
      if (!x) { const t = Math.max(vnow(), c.next); c.next = t + a.length / (stereo ? 2 : 1) / rate * Math.max(1, Math.min(rep || 1, 64)); return; }
      const nch = stereo ? 2 : 1;
      const f = new Float32Array(a.length);
      if (kind === 2) for (let i = 0; i < a.length; i++) f[i] = a[i] / 32768;
      else if (kind === 1) for (let i = 0; i < a.length; i++) f[i] = (a[i] - 128) / 128;
      else for (let i = 0; i < a.length; i++) f[i] = a[i] / 128;
      const reps = Math.max(1, Math.min(rep || 1, 64));
      if (!c.pend || c.pend.rate !== rate || c.pend.ch !== nch) { flush(c); c.pend = { parts: [], n: 0, rate, ch: nch }; }
      for (let r = 0; r < reps; r++) { c.pend.parts.push(f); c.pend.n += f.length; }
      if (c.pend.n / nch / rate >= 0.01) flush(c);
    }
    function stopCh(ch) {
      const list = ch < 0 ? chs : [chs[Math.min(ch, CH - 1)]];
      for (const c of list) {
        killTone(c); c.pend = null;
        c.src.forEach((s) => { try { s.stop(); } catch (e) {} });
        c.src = []; c.next = 0;
      }
    }
    return {
      tone, pcm, stop: stopCh,
      volume(v, ch) {
        const g = Math.pow(v / 255, 1.3);
        if (ch < 0) { vol = g; if (master) master.gain.value = g * 0.5; } else chs[Math.min(ch, CH - 1)].vol = v / 255;
      },
      ahead(ch) {
        const now = vnow();
        let m = 0;
        const list = ch < 0 ? chs : [chs[Math.min(ch, CH - 1)]];
        for (const c of list) {
          let a = (c.next - now) * 1000;
          if (c.pend) a += c.pend.n / c.pend.ch / c.pend.rate * 1000;
          if (a > m) m = a;
        }
        return m;
      },
      toneActive(ch) { if (!ctx) return false; const list = ch < 0 ? chs : [chs[Math.min(ch, CH - 1)]]; return list.some((c) => c.osc && c.until > ctx.currentTime); },
      flushAll() { chs.forEach(flush); },
      resume, ensure, onUnlock(f) { hooks.push(f); },
      get ctx() { return ctx; },
      // peak level of what is being played right now (0..1); used by the checks, handy for a level meter too
      peak() {
        if (!ctx) return 0;
        if (!this._an) { this._an = ctx.createAnalyser(); this._an.fftSize = 2048; master.connect(this._an); this._buf = new Float32Array(2048); }
        this._an.getFloatTimeDomainData(this._buf);
        let m = 0; for (const v of this._buf) m = Math.max(m, Math.abs(v)); return m;
      },
    };
  })();

  // ---------- microphone (tuner, dictaphone) ----------
  const mic = (function () {
    let stream = null, node = null, src = null, ring = new Float32Array(48000 * 2), w = 0, srcRate = 48000, on = false, asked = false;
    function init() {
      const x = snd.ctx; if (!x) return;
      srcRate = x.sampleRate;
      if (!navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) return;
      navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } }).then((s) => {
        stream = s; src = x.createMediaStreamSource(s);
        node = x.createScriptProcessor(1024, 1, 1);
        node.onaudioprocess = (e) => {
          const d = e.inputBuffer.getChannelData(0);
          for (let i = 0; i < d.length; i++) { ring[w] = d[i]; w = (w + 1) % ring.length; }
        };
        const mute = x.createGain(); mute.gain.value = 0;
        src.connect(node); node.connect(mute); mute.connect(x.destination);
      }).catch((e) => { console.warn('mic: ' + e.message); });
    }
    function start() {
      on = true;
      if (asked) return true;
      asked = true;
      if (snd.ctx) init(); else snd.onUnlock(init);   // the microphone asks for permission after the first key press / tap
      return true;
    }
    return {
      start,
      stop() { on = false; },
      // the last n samples at the requested rate (nearest-neighbour from the browser's rate)
      read(heap16, off, n, rate) {
        if (!on || !stream) return 0;
        const r = rate || 16000, step = srcRate / r;
        const need = Math.ceil(n * step);
        let p = (w - need + ring.length) % ring.length;
        for (let i = 0; i < n; i++) {
          const v = ring[(p + Math.floor(i * step)) % ring.length];
          heap16[off + i] = Math.max(-32768, Math.min(32767, Math.round(v * 32767)));
        }
        return n;
      },
    };
  })();

  // ---------- NVS in localStorage ----------
  const ls = (function () {
    const key = (ns, k) => 'cp:' + ns + ':' + k;
    const enc = (u8) => { let s = ''; for (let i = 0; i < u8.length; i++) s += String.fromCharCode(u8[i]); return btoa(s); };
    const dec = (s) => { const b = atob(s), u = new Uint8Array(b.length); for (let i = 0; i < b.length; i++) u[i] = b.charCodeAt(i); return u; };
    return {
      get(ns, k) { try { const v = localStorage.getItem(key(ns, k)); return v == null ? null : dec(v); } catch (e) { return null; } },
      set(ns, k, u8) { try { localStorage.setItem(key(ns, k), enc(u8)); } catch (e) { console.warn('nvs: ' + e.message); } },
      remove(ns, k) { try { localStorage.removeItem(key(ns, k)); } catch (e) {} },
      clear(ns) { try { const p = 'cp:' + ns + ':'; Object.keys(localStorage).filter((x) => x.startsWith(p)).forEach((x) => localStorage.removeItem(x)); } catch (e) {} },
    };
  })();

  // ---------- screen ----------
  const screen = { canvas: null, g: null, img: null, ptr: 0, heap: null, dirty: false, frames: 0 };
  function draw() {
    const s = screen;
    if (s.ptr && s.heap) {
      const px = s.img.data, h = s.heap, p = s.ptr;
      for (let i = 0, o = 0; i < W * H; i++, o += 4) {
        const hi = h[p + 2 * i], lo = h[p + 2 * i + 1];   // RGB565, big-endian in the sprite
        const r = hi & 0xF8, g = ((hi & 7) << 5) | ((lo >> 3) & 0x1C), b = (lo & 0x1F) << 3;
        px[o] = r | (r >> 5); px[o + 1] = g | (g >> 6); px[o + 2] = b | (b >> 5); px[o + 3] = 255;
      }
      s.g.putImageData(s.img, 0, 0);
      s.frames++;
    }
    requestAnimationFrame(draw);
  }

  function fitScreen() {
    const c = screen.canvas, box = c.parentElement;
    const dpr = window.devicePixelRatio || 1;
    const availW = Math.min(box.clientWidth || window.innerWidth, 960);
    const availH = window.innerHeight * (window.innerWidth > window.innerHeight ? 0.62 : 0.5);
    const fit = Math.min(availW * dpr / W, availH * dpr / H);
    let sc = Math.floor(fit);
    if (sc < 1) sc = 1;
    if (sc < fit * 0.8 && fit < 4) sc = fit;   // small screens: fill the width even if the pixels are not all equal
    c.style.width = (W * sc / dpr) + 'px';
    c.style.height = (H * sc / dpr) + 'px';
    document.documentElement.style.setProperty('--screen-w', (W * sc / dpr + 12) + 'px');   // +12: the canvas border
  }

  // ---------- on-screen keyboard ----------
  function buildOsk(root) {
    root.innerHTML = '';
    const mods = ['fn', 'shift', 'ctrl', 'opt', 'alt'];
    const arrowChar = { ';': '↑', ',': '←', '.': '↓', '/': '→' };
    ROWS.forEach((r, y) => {
      const row = document.createElement('div'); row.className = 'osk-row';
      r.forEach((k, x) => {
        const b = document.createElement('button');
        b.type = 'button'; b.className = 'key' + (mods.includes(k) ? ' mod' : '') + (k === 'space' || k === 'enter' || k === 'del' || k === 'tab' ? ' wide' : '');
        b.dataset.k = k;
        const main = k === 'space' ? '\u2423' : (k.length === 1 ? k.toUpperCase() === k ? k : k : k);
        b.innerHTML = '<span class="k1">' + main + '</span>' + (SHIFTED[k] ? '<span class="k2">' + SHIFTED[k] + '</span>' : '') + (arrowChar[k] ? '<span class="k3">' + arrowChar[k] + '</span>' : '');
        let downAt = 0, id = 'osk:' + k;
        const isMod = mods.includes(k);
        const down = (e) => {
          e.preventDefault(); snd.resume();
          try { b.setPointerCapture(e.pointerId); } catch (er) {}
          downAt = performance.now();
          if (isMod) {
            if (latched.has(k)) { latched.delete(k); b.classList.remove('on'); b.dataset.held = ''; changed(); }
            else { latched.add(k); b.classList.add('on'); b.dataset.held = '1'; changed(); }
          } else { press(id + ':' + e.pointerId, POS[k]); b.classList.add('down'); }
        };
        const up = (e) => {
          e.preventDefault();
          if (isMod) {
            if (b.dataset.held && performance.now() - downAt > 400) { latched.delete(k); b.classList.remove('on'); changed(); }
            b.dataset.held = '';
          } else {
            release(id + ':' + e.pointerId); b.classList.remove('down');
            // one-shot modifiers end with the next ordinary key
            setTimeout(() => { if (latched.size) { latched.clear(); root.querySelectorAll('.mod.on').forEach((m) => m.classList.remove('on')); changed(); } }, 60);
          }
        };
        b.addEventListener('pointerdown', down);
        b.addEventListener('pointerup', up);
        b.addEventListener('pointercancel', up);
        b.addEventListener('contextmenu', (e) => e.preventDefault());
        row.appendChild(b);
      });
      root.appendChild(row);
    });
  }

  // ---------- action keys (per app) ----------
  // [key name from ROWS, label]. Set per app here, or pass CP.start({ actions: [...] }).
  const ACTION_KEYS = {
    carve: [['enter', 'Enter'], ['`', 'Esc'], ['l', 'L']],
    casino: [['enter', 'Enter'], ['`', 'Esc'], ['[', '['], [']', ']']],
    coinflip: [['enter', 'Enter'], ['`', 'Esc'], ['l', 'L'], ['m', 'M']],
    cruise: [['space', 'Space'], ['s', 'S'], ['t', 'T'], ['tab', 'Tab']],
    days: [['enter', 'Enter'], ['n', 'N'], ['x', 'X'], ['`', 'Esc']],
    dino: [['space', 'Space'], ['s', 'S'], ['m', 'M']],
    drift: [['space', 'Space'], ['w', 'W'], ['s', 'S'], ['tab', 'Tab']],
    drone: [['space', 'Space'], ['t', 'T'], ['tab', 'Tab'], ['enter', 'Enter']],
    drums: [['space', 'Space'], ['enter', 'Enter'], ['tab', 'Tab'], ['`', 'Esc']],
    dungeon: [['space', 'Space'], ['enter', 'Enter'], ['tab', 'Tab']],
    frogfarm: [['enter', 'Enter'], ['b', 'B'], ['tab', 'Tab']],
    guitar: [['space', 'Space'], ['enter', 'Enter'], ['t', 'T'], ['`', 'Esc']],
    onebutton: [['space', 'Space']],
    pomodoro: [['enter', 'Enter'], ['tab', 'Tab'], ['opt', 'Opt'], ['del', 'Del']],
    puzzles: [['enter', 'Enter'], ['r', 'R'], ['`', 'Esc'], ['tab', 'Tab']],
    rhythm: [['a', 'A'], ['s', 'S'], ['d', 'D'], ['f', 'F']],
    skate: [['space', 'Space'], ['enter', 'Enter'], ['tab', 'Tab']],
    study: [['enter', 'Enter'], ['`', 'Esc'], ['del', 'Del'], ['l', 'L']],
    synth: [['space', 'Space'], ['tab', 'Tab'], ['enter', 'Enter'], ['`', 'Esc']],
    'card-critter': [['enter', 'Enter'], ['s', 'S'], ['f', 'F'], ['`', 'Esc']],
    tapper: [['enter', 'Enter'], ['1', '1'], ['2', '2'], ['tab', 'Tab']],
    tuner: [['tab', 'Tab'], ['space', 'Space'], ['n', 'N'], ['enter', 'Enter']],
    worldclock: [['a', 'A'], ['x', 'X'], ['p', 'P'], ['enter', 'Enter']],
  };
  const ACTION_DEFAULT = [['enter', 'Enter'], ['`', 'Esc'], ['tab', 'Tab']];
  function buildActions(root, list) {
    if (!root) return;
    root.innerHTML = '';
    list.forEach(([k, label]) => {
      const b = document.createElement('button');
      b.type = 'button'; b.className = 'act'; b.textContent = label; b.dataset.k = k;
      const id = 'act:' + k;
      b.addEventListener('pointerdown', (e) => { e.preventDefault(); snd.resume(); try { b.setPointerCapture(e.pointerId); } catch (er) {} press(id, POS[k]); b.classList.add('down'); });
      const up = (e) => { e.preventDefault(); release(id); b.classList.remove('down'); };
      b.addEventListener('pointerup', up); b.addEventListener('pointercancel', up);
      b.addEventListener('contextmenu', (e) => e.preventDefault());
      root.appendChild(b);
    });
  }

  // ---------- page wiring ----------
  function bindKeyboard() {
    const handle = (e, down) => {
      if (e.metaKey && !/^Meta/.test(e.code)) return;
      const a = ARROW[e.code];
      if (a) {
        e.preventDefault();
        if (down) { press('kb:' + e.code, a); press('kb:fn:' + e.code, FN); } else { release('kb:' + e.code); release('kb:fn:' + e.code); }
        return;
      }
      if (e.code === 'Insert' || e.code === 'Home') { e.preventDefault(); g0 = down ? 1 : 0; changed(); return; }
      const name = CODE[e.code];
      if (!name) return;
      e.preventDefault();
      if (down) press('kb:' + e.code, POS[name]); else release('kb:' + e.code);
    };
    window.addEventListener('keydown', (e) => { snd.resume(); if (!e.repeat) handle(e, true); else if (CODE[e.code] || ARROW[e.code]) e.preventDefault(); });
    window.addEventListener('keyup', (e) => handle(e, false));
    window.addEventListener('blur', () => { held.clear(); g0 = 0; changed(); });
  }

  function bindTilt(pad, sensorBtn) {
    if (pad) {
      const set = (e) => {
        const r = pad.getBoundingClientRect();
        const x = Math.max(-1, Math.min(1, ((e.clientX - r.left) / r.width - 0.5) * 2));
        const y = Math.max(-1, Math.min(1, ((e.clientY - r.top) / r.height - 0.5) * 2));
        tilt.pad = [x * 0.9, y * 0.9];
        const dot = pad.querySelector('i'); if (dot) { dot.style.left = (50 + x * 45) + '%'; dot.style.top = (50 + y * 45) + '%'; }
      };
      let on = false;
      pad.addEventListener('pointerdown', (e) => { on = true; pad.setPointerCapture(e.pointerId); set(e); e.preventDefault(); });
      pad.addEventListener('pointermove', (e) => { if (on) set(e); });
      const end = () => { on = false; tilt.pad = [0, 0]; const dot = pad.querySelector('i'); if (dot) { dot.style.left = '50%'; dot.style.top = '50%'; } };
      pad.addEventListener('pointerup', end); pad.addEventListener('pointercancel', end);
    }
    if (sensorBtn) {
      const ios = /iPhone|iPad|iPod/.test(navigator.userAgent);
      const handler = (e) => {
        const a = e.accelerationIncludingGravity; if (!a || a.x == null) return;
        let x = a.x, y = a.y, z = a.z;
        if (ios) { x = -x; y = -y; z = -z; }
        const ang = (screen_angle() + 360) % 360;
        let sx, sy;   // sx: screen-right, sy: screen-up
        if (ang === 90) { sx = -y; sy = x; } else if (ang === 270) { sx = y; sy = -x; } else if (ang === 180) { sx = -x; sy = -y; } else { sx = x; sy = y; }
        tilt.dev = [Math.max(-1, Math.min(1, sx / 9.81)), Math.max(-1, Math.min(1, -sy / 9.81)), Math.max(-1, Math.min(1, z / 9.81))];
      };
      sensorBtn.addEventListener('click', async () => {
        if (tilt.devOn) { tilt.devOn = false; sensorBtn.classList.remove('on'); window.removeEventListener('devicemotion', handler); return; }
        try {
          if (typeof DeviceMotionEvent !== 'undefined' && typeof DeviceMotionEvent.requestPermission === 'function') {
            const r = await DeviceMotionEvent.requestPermission(); if (r !== 'granted') return;
          }
          window.addEventListener('devicemotion', handler);
          tilt.devOn = true; sensorBtn.classList.add('on');
        } catch (e) { console.warn('sensors: ' + e.message); }
      });
    }
  }
  function screen_angle() { return (window.screen.orientation && window.screen.orientation.angle) || window.orientation || 0; }

  function bindG0(btn) {
    if (!btn) return;
    const d = (e) => { e.preventDefault(); snd.resume(); try { btn.setPointerCapture(e.pointerId); } catch (er) {} g0 = 1; btn.classList.add('down'); changed(); };
    const u = (e) => { e.preventDefault(); g0 = 0; btn.classList.remove('down'); changed(); };
    btn.addEventListener('pointerdown', d); btn.addEventListener('pointerup', u); btn.addEventListener('pointercancel', u);
  }


  // Page chrome i18n: same language as the installer (localStorage 'cplang', en|ru|es; en by default).
  const I18N = {
    en: { title: 'Cardputer in the browser', back: '&larr; to the installer', tag: 'in the browser', screen: 'Cardputer screen', loading: 'Loading…',
      g0tip: 'G0 button (BtnA), on a computer: Insert', arrows: 'Arrows (Fn + ; , . /)', tilttip: 'Board tilt: drag the dot', tilt: 'tilt',
      senstip: 'Tilt with your phone (sensors)', sensors: 'sensors', kbd: 'keyboard', oskl: 'Cardputer keyboard', controls: 'Controls',
      help1: 'Computer: letters, digits, Enter, Backspace, Tab and Space work as on the Cardputer. Arrows = Fn + <b>; , . /</b>. Fn = Alt, Shift, Ctrl, Opt = Cmd/Win, Esc = the "`" key. G0 = Insert or Home. Volume: Fn + "-" / "=" (that is Alt + "-" / "=").',
      help2: 'Phone: use the on-screen keyboard. Fn, Shift, Ctrl, Opt, Alt: tap once (it lights up), then tap the key you need; holding works as a normal press. For volume: Fn, then "-" or "=". Tilt: "sensors" (allow access) or drag the "tilt" dot.',
      help3: 'Sound starts after your first tap or key press on the page. High scores and settings are stored in this browser.',
      err: 'Error: ', fail: 'Could not start: ' },
    ru: { title: 'Cardputer в браузере', back: '&larr; к установщику', tag: 'в браузере', screen: 'Экран Cardputer', loading: 'Загрузка…',
      g0tip: 'Кнопка G0 (BtnA), на компьютере: Insert', arrows: 'Стрелки (Fn + ; , . /)', tilttip: 'Наклон платы: потяните точку', tilt: 'наклон',
      senstip: 'Наклон телефоном (датчики)', sensors: 'датчики', kbd: 'клавиатура', oskl: 'Клавиатура Cardputer', controls: 'Управление',
      help1: 'Компьютер: буквы, цифры, Enter, Backspace, Tab, пробел как на Cardputer. Стрелки = Fn + <b>; , . /</b>. Fn = Alt, Shift, Ctrl, Opt = Cmd/Win, Esc = клавиша «`». G0 = Insert или Home. Громкость: Fn + «-» / «=» (то есть Alt + «-» / «=»).',
      help2: 'Телефон: экранная клавиатура. Fn, Shift, Ctrl, Opt, Alt: нажать один раз (зажигается), затем нужную клавишу; удержание работает как обычный зажим. Для громкости: Fn, затем «-» или «=». Наклон: «датчики» (разрешить доступ) или точка «наклон».',
      help3: 'Звук включается после первого нажатия на странице. Рекорды и настройки хранятся в этом браузере.',
      err: 'Ошибка: ', fail: 'Не удалось запустить: ' },
    es: { title: 'Cardputer en el navegador', back: '&larr; al instalador', tag: 'en el navegador', screen: 'Pantalla del Cardputer', loading: 'Cargando…',
      g0tip: 'Botón G0 (BtnA), en el ordenador: Insert', arrows: 'Flechas (Fn + ; , . /)', tilttip: 'Inclinación de la placa: arrastra el punto', tilt: 'inclinar',
      senstip: 'Inclinar con el móvil (sensores)', sensors: 'sensores', kbd: 'teclado', oskl: 'Teclado del Cardputer', controls: 'Controles',
      help1: 'Ordenador: letras, números, Enter, Backspace, Tab y espacio funcionan como en el Cardputer. Flechas = Fn + <b>; , . /</b>. Fn = Alt, Shift, Ctrl, Opt = Cmd/Win, Esc = la tecla "`". G0 = Insert o Home. Volumen: Fn + "-" / "=" (es decir, Alt + "-" / "=").',
      help2: 'Móvil: usa el teclado en pantalla. Fn, Shift, Ctrl, Opt, Alt: toca una vez (se ilumina) y luego la tecla que necesites; mantener pulsado funciona como una pulsación normal. Para el volumen: Fn y luego "-" o "=". Inclinación: "sensores" (permite el acceso) o arrastra el punto "inclinar".',
      help3: 'El sonido se activa tras tu primer toque o tecla en la página. Los récords y ajustes se guardan en este navegador.',
      err: 'Error: ', fail: 'No se pudo iniciar: ' },
  };
  let LANG = 'en';
  try { const l = localStorage.getItem('cplang'); if (l && I18N[l]) LANG = l; } catch (e) {}
  const tr = (k) => I18N[LANG][k];
  function applyI18n() {
    document.documentElement.lang = LANG;
    const h1 = document.querySelector('h1'), name = h1 ? h1.textContent : '';
    document.title = name + ' | ' + tr('title');
    document.querySelectorAll('[data-i18n]').forEach((e) => { e.innerHTML = tr(e.dataset.i18n); });
    document.querySelectorAll('[data-i18n-html]').forEach((e) => { e.innerHTML = tr(e.dataset.i18nHtml); });
    document.querySelectorAll('[data-i18n-title]').forEach((e) => { e.title = tr(e.dataset.i18nTitle); });
    document.querySelectorAll('[data-i18n-aria]').forEach((e) => { e.setAttribute('aria-label', tr(e.dataset.i18nAria)); });
  }

  const CP = {
    keys: () => activeKeys(),
    btn: () => g0,
    imu,
    snd, mic, ls,
    fb(ptr, w, h, heap) { screen.ptr = ptr; screen.heap = heap; snd.flushAll(); },
    stats: () => ({ frames: screen.frames }),
    serial: { available: () => 0, read: () => -1 },
    held, latched,
    start(opts) {
      const $ = (id) => document.getElementById(id);
      applyI18n();
      screen.canvas = $('screen');
      screen.canvas.width = W; screen.canvas.height = H;
      screen.g = screen.canvas.getContext('2d');
      screen.img = screen.g.createImageData(W, H);
      fitScreen(); window.addEventListener('resize', fitScreen);
      buildOsk($('osk'));
      buildActions($('actions'), opts.actions || ACTION_KEYS[opts.app] || ACTION_DEFAULT);
      bindKeyboard(); bindTilt($('tilt'), $('sensors')); bindG0($('g0'));
      const oskToggle = $('osk-toggle');
      if (oskToggle) oskToggle.addEventListener('click', () => document.body.classList.toggle('osk-on'));
      document.querySelectorAll('[data-arrow]').forEach((b) => {
        const a = ARROW[b.dataset.arrow], id = 'arrow:' + b.dataset.arrow;
        b.addEventListener('pointerdown', (e) => { e.preventDefault(); snd.resume(); try { b.setPointerCapture(e.pointerId); } catch (er) {} press(id, a); press(id + ':fn', FN); b.classList.add('down'); });
        const up = (e) => { e.preventDefault(); release(id); release(id + ':fn'); b.classList.remove('down'); };
        b.addEventListener('pointerup', up); b.addEventListener('pointercancel', up);
      });
      listeners.push(() => {
        const act = new Set(activeKeys().map((p) => p[0] + ',' + p[1]));
        document.querySelectorAll('#osk .key').forEach((b) => { const p = POS[b.dataset.k]; b.classList.toggle('lit', act.has(p[0] + ',' + p[1])); });
      });
      const status = $('status');
      window.addEventListener('error', (e) => { if (status) status.textContent = tr('err') + e.message; });
      window.addEventListener('unhandledrejection', (e) => { if (status) status.textContent = tr('err') + (e.reason && e.reason.message || e.reason); });
      requestAnimationFrame(draw);
      const m = opts.factory({ print: (t) => console.log(t), printErr: (t) => console.warn(t) });
      m.then((mod) => { CP.module = mod; if (status) status.textContent = ''; }).catch((e) => { if (status) status.textContent = tr('fail') + e; console.error(e); });
      return m;
    },
  };
  window.CP = CP;
})();
