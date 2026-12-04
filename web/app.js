// Thumpsten, mobile version: the page.  The sound and the settings come from the engine of the plugin (engine.cpp).
// Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
'use strict';
(async () => {
const $ = id => document.getElementById(id);
const el = (tag, parent, text = '') => { const e = document.createElement(tag); e.textContent = text; parent?.append(e); return e; };
const clamp = (v, a, b) => Math.min(b, Math.max(a, v));

// ---- the engine: one instance here (settings, presets), one in the audio thread, one in a worker (display)

// also the start of the source of the two others; the few functions the module imports (clock, files) are not used
function engine(wasm) {
  const module = new WebAssembly.Module(wasm), imports = {};
  for (const i of WebAssembly.Module.imports(module)) (imports[i.module] ??= {})[i.name] = () => 0;
  const x = new WebAssembly.Instance(module, imports).exports;
  x._initialize();
  return x;
}

// the same for the page itself, where some browsers refuse to compile at once
async function engineHere() {
  const module = await WebAssembly.compile(wasm), imports = {};
  for (const i of WebAssembly.Module.imports(module)) (imports[i.module] ??= {})[i.name] = () => 0;
  const x = (await WebAssembly.instantiate(module, imports)).exports;
  x._initialize();
  return x;
}

const PLAYER = `${engine}
registerProcessor('thumpsten', class extends AudioWorkletProcessor {
  constructor(o) {
    super();
    const x = this.x = engine(o.processorOptions.wasm);
    x.start(sampleRate);
    this.peak = this.blocks = 0;
    this.port.postMessage(0);   // ready
    this.port.onmessage = e => { for (const [name, ...args] of e.data) x[name](...args); };
  }
  process(inputs, [out]) {
    const n = out[0].length;
    this.x.process(n);
    out.forEach((o, c) => o.set(new Float32Array(this.x.memory.buffer, this.x.output(c), n)));
    for (const s of out[0]) this.peak = Math.max(this.peak, Math.abs(s));
    if (++this.blocks % 12 === 0) { this.port.postMessage(this.peak); this.peak = 0; }
    return true;
  }
});`;

// 'draw': lowest and highest sample of each column and the pitch; 'export': the samples of each channel
const RENDERER = `${engine}
let x;
onmessage = ({ data: d }) => {
  if (d.wasm) { x = engine(d.wasm); return; }
  new Float32Array(x.memory.buffer, x.values(), d.values.length).set(d.values);
  const kick = channel => { const n = x.render(d.note, d.rate, channel); return new Float32Array(x.memory.buffer, x.kick(), n).slice(); };
  if (d.job === 'export') { postMessage({ channels: x.stereo() ? [kick(-1), kick(1)] : [kick(0)] }); return; }
  const k = kick(0), w = d.columns, low = new Float32Array(w), high = new Float32Array(w), pitch = new Float32Array(w);
  let peak = 0;
  for (let c = 0; c < w; ++c) {
    const a = Math.floor(c * k.length / w), b = Math.max(a + 1, Math.floor((c + 1) * k.length / w));
    let lo = k[a], hi = k[a];
    for (let i = a; i < b; ++i) { lo = Math.min(lo, k[i]); hi = Math.max(hi, k[i]); }
    low[c] = lo; high[c] = hi; pitch[c] = x.frequency(d.note, a / d.rate);
    peak = Math.max(peak, -lo, hi);
  }
  postMessage({ low, high, pitch, peak, seconds: k.length / d.rate });
};`;

const wasm = Uint8Array.from(atob(WASM), c => c.charCodeAt(0));
const blobUrl = source => URL.createObjectURL(new Blob([source], { type: 'text/javascript' }));

// ---- settings: the table of the engine, how the page shows them

const ENUMS = {
  shape: [['Off', 0], ['Soft', 1], ['Hard', 2], ['Fold', 3], ['Asym', 4]],
  route: [['S1', 0], ['S2', 2], ['S3', 3], ['Out', 1], ['Clip', 4]],
  wave: [['Sine', 0], ['Triangle', 1]],
  clipper: [['Off', 0], ['Soft', 1], ['Hard', 2]],
  stage: [['S1', 0], ['S2', 1], ['S3', 2]],
  mode: [['Rendered', 0], ['Live', 1]],
  toggle: [['Off', 0], ['On', 1]],
};
const stage = n => `shape${n}=Shape:shape drive${n}=Drive low_cut${n}=Low_cut peak_freq${n}=Peak_freq peak_gain${n}=Peak_gain peak_q${n}=Peak_Q high_cut${n}=High_cut`;
const SECTIONS = {
  Body: 'tune=Tune pitch_start=Pitch_start pitch_time=Pitch_time pitch_curve=Pitch_curve attack=Attack hold=Hold decay=Decay length=Length fade=Fade',
  Punch: 'punch_level=Level punch_wave=Wave:wave punch_route=Into:route punch_start=Start punch_end=End punch_time=Time punch_decay=Decay punch_tone=Tone',
  Click: 'click_level=Level click_route=Into:route click_decay=Decay click_tone=Tone click_stereo=Stereo:toggle',
  Sub: 'sub_dry=Dry sub_wet=Wet sub_split=Split',
  'Stage 1': stage(1),
  Sweep: 'sweep_gain=Gain sweep_start=Start sweep_end=End sweep_time=Time sweep_q=Q',
  'Stage 2': stage(2),
  'Stage 3': stage(3),
  Output: 'clipper=Clipper:clipper output=Output out_low_cut=Low_cut width=Width width_above=Width_above',
  Mod: 'mod_target=Stage:stage mod_depth=Depth mod_rate=Rate',
  Live: 'mode=Mode:mode sustain=Sustain:toggle release=Release glide=Glide glide_time=Glide_time legato=Legato:toggle portamento=Portamento bend=Bend',
  Keys: '',
};

let params, index, presets;   // params[i]: { symbol, unit, min, max, def, integer, sound }; index[symbol] = i
let values, undo = [];
let presetName = 'Factory/Default', noteNow = 29, tempo = 150, looping = false;
let userPresets = {};

function readTables(x) {
  const bytes = new Uint8Array(x.memory.buffer);
  const text = p => new TextDecoder().decode(bytes.slice(p, bytes.indexOf(0, p)));
  params = Array.from({ length: x.param_count() }, (_, i) => ({ symbol: text(x.param_symbol(i)), unit: text(x.param_unit(i)),
    min: x.param_min(i), max: x.param_max(i), def: x.param_def(i), integer: !!x.param_integer(i), sound: !!x.param_in_presets(i) }));
  index = Object.fromEntries(params.map((p, i) => [p.symbol, i]));
  presets = Array.from({ length: x.preset_count() }, (_, k) => ({ name: text(x.preset_name(k)), values: params.map((_, i) => x.preset_value(k, i)) }));
  values = params.map(p => p.def);
}

const get = symbol => values[index[symbol]];

// place on the bar, 0 to 1, and back: the laws of the plugin (ThumpstenUI.cpp)
const FADER = [[-60, 0], [-40, 0.12], [-24, 0.30], [-12, 0.50], [0, 0.78], [12, 1]];
function piecewise(points, x, from, to) {
  for (let i = 1; i < points.length; ++i) {
    const a = points[i - 1], b = points[i];
    if (x <= b[from] || i === points.length - 1) return a[to] + (b[to] - a[to]) * (x - a[from]) / (b[from] - a[from]);
  }
}
const isFader = p => p.symbol === 'sub_dry' || p.symbol === 'sub_wet';
const isLog = p => p.min > 0 && p.max / p.min >= 20;
function toPlace(p, v) {
  if (isFader(p)) return piecewise(FADER, v, 0, 1);
  if (isLog(p)) return Math.log(v / p.min) / Math.log(p.max / p.min);
  const n = (v - p.min) / (p.max - p.min);
  return p.symbol === 'attack' ? Math.sqrt(n) : n;
}
function fromPlace(p, n) {
  if (isFader(p)) return piecewise(FADER, n, 1, 0);
  if (isLog(p)) return p.min * (p.max / p.min) ** n;
  return p.min + (p.symbol === 'attack' ? n * n : n) * (p.max - p.min);
}

const OFF_LOW = /^(click_level|punch_level|sub_dry|sub_wet|low_cut\d)$/, OFF_HIGH = /^(high_cut\d|punch_tone)$/;
const OFF_ZERO = /^(peak_gain\d|sweep_gain|mod_depth|width)$/;
function isOff(symbol) {
  const p = params[index[symbol]], v = get(symbol);
  return OFF_LOW.test(symbol) ? v <= p.min + 1e-3 : OFF_HIGH.test(symbol) ? v >= p.max - 1e-3 : OFF_ZERO.test(symbol) && Math.abs(v) <= 1e-3;
}

// settings without effect with the others, shown faint (knobActive in ThumpstenUI.cpp)
function idle(s) {
  const st = s.match(/^(drive|low_cut|peak_freq|peak_gain|peak_q|high_cut)(\d)$/), live = get('mode') > 0.5, held = live && get('sustain') > 0.5;
  if (st) return get('shape' + st[2]) < 0.5 || (/^peak_[fq]/.test(s) && isOff('peak_gain' + st[2]));
  for (const group of ['click', 'punch']) if (s.startsWith(group + '_') && s !== group + '_level') return isOff(group + '_level');
  switch (s) {
    case 'sweep_start': case 'sweep_end': case 'sweep_time': case 'sweep_q': return isOff('sweep_gain');
    case 'mod_rate': case 'mod_target': return isOff('mod_depth');
    case 'sub_split': return isOff('sub_dry') && Math.abs(get('sub_wet')) < 1e-3;
    case 'width_above': return isOff('width');
    case 'sustain': case 'legato': case 'bend': return !live;
    case 'glide': case 'release': return !held;
    case 'glide_time': return !held || get('glide') === 0;
    case 'portamento': return !live || get('legato') < 0.5;
  }
  return false;
}

function valueText(p, v) {
  const signed = (digits, unit) => (v > 0 ? '+' : '') + v.toFixed(digits) + ' ' + unit;
  if (isOff(p.symbol)) return 'off';
  if (p.symbol === 'release' && v <= p.min + 1e-3) return '= decay';
  if (p.symbol.startsWith('drive')) return v.toFixed(1) + ' dB';
  switch (p.unit) {
    case 'Hz': return p.symbol === 'mod_rate' ? v.toFixed(1) + ' Hz' : v >= 1000 ? (v / 1000).toFixed(1) + ' kHz' : v.toFixed(0) + ' Hz';
    case 'ms': return v < 10 ? v.toFixed(1) + ' ms' : v < 1000 ? v.toFixed(0) + ' ms' : (v / 1000).toFixed(2) + ' s';
    case 'dB': case 'st': return signed(1, p.unit);
    case '%': return v.toFixed(0) + ' %';
    case 'oct': return v.toFixed(1) + ' oct';
  }
  return v.toFixed(2);
}
const noteName = n => ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'][n % 12] + (Math.floor(n / 12) - 1);

// ---- sound

let audio, send = () => {}, queue = [];

async function startAudio() {
  if (navigator.audioSession) navigator.audioSession.type = 'playback';   // iPhone: heard with the silent switch on
  audio = new (window.AudioContext || window.webkitAudioContext)({ latencyHint: 'interactive' });
  let node;
  try {
    await audio.audioWorklet.addModule(blobUrl(PLAYER));
    node = new AudioWorkletNode(audio, 'thumpsten', { numberOfInputs: 0, outputChannelCount: [2], processorOptions: { wasm } });
    node.connect(audio.destination);
    await new Promise((ready, failed) => { node.port.onmessage = ready; node.onprocessorerror = failed; });
    node.port.onmessage = e => showLevel(e.data);
    send = (...c) => node.port.postMessage([c]);
  } catch (e) {
    // no audio thread (page opened from http:// or from a file on some phones): the sound is made by the page
    node?.disconnect();
    const x = await engineHere();
    node = audio.createScriptProcessor(1024, 0, 2);
    x.start(audio.sampleRate);
    node.onaudioprocess = ({ outputBuffer: b }) => {
      x.process(b.length);
      for (const c of [0, 1]) b.getChannelData(c).set(new Float32Array(x.memory.buffer, x.output(c), b.length));
      showLevel(b.getChannelData(0).reduce((m, s) => Math.max(m, Math.abs(s)), 0));
    };
    node.connect(audio.destination);
    startAudio.keep = node;   // some browsers drop a node nobody holds
    send = (name, ...args) => x[name](...args);
  }
  values.forEach((v, i) => send('set_param', i, v));
  queue.forEach(c => send(...c));
  queue = null;
  document.documentElement.dataset.audio = startAudio.keep ? 'page' : 'thread';   // for the tests
}

// notes and loop: kept until the sound is ready
const play = (...c) => { queue ? queue.push(c) : send(...c); };

// browsers let the sound start at the end of a touch only
for (const type of ['pointerup', 'keydown', 'click'])
  addEventListener(type, () => { if (audio && audio.state !== 'running') audio.resume(); }, true);

let shown = 0;
function showLevel(peak) {
  shown = Math.max(peak, shown * 0.85);
  $('level').style.transform = `scaleX(${shown < 1e-3 ? 0 : clamp(1 + Math.log10(shown) / 2, 0, 1)})`;   // 40 dB
}

function setLoop(on) {
  looping = on;
  play('set_loop', on ? noteNow : -1, tempo);
  $('play').textContent = on ? 'Stop' : 'Play';
  $('play').setAttribute('aria-pressed', on);
}

// ---- the kick drawn

const renderer = new Worker(blobUrl(RENDERER));
renderer.postMessage({ wasm });
let drawn = null, busy = false, dirty = false, exported = null;
const rate = () => audio ? audio.sampleRate : 48000;

function redraw() {
  if (!values) return;   // settings not read yet
  if (busy) { dirty = true; return; }
  busy = true;
  dirty = false;
  renderer.postMessage({ values, note: noteNow, rate: rate(), columns: Math.max(50, Math.round($('pad').clientWidth)) });
}

renderer.onmessage = ({ data }) => {
  if (data.channels) { exported(data.channels); return; }
  drawn = data;
  busy = false;
  paint();
  if (dirty) redraw();
};

function paint() {
  const canvas = document.querySelector('#pad canvas'), w = canvas.clientWidth, h = canvas.clientHeight, dpr = devicePixelRatio || 1;
  canvas.width = w * dpr;
  canvas.height = h * dpr;
  if (!drawn || !w) return;
  const g = canvas.getContext('2d'), n = drawn.low.length, mid = h / 2 + 6, half = h / 2 - 22;
  g.scale(dpr, dpr);
  g.fillStyle = '#ff8a30';
  for (let c = 0; c < n; ++c) {
    const top = mid - half * drawn.high[c], bottom = mid - half * drawn.low[c];
    g.fillRect(c * w / n, top - 0.5, w / n + 0.3, bottom - top + 1);
  }
  g.strokeStyle = '#78beff';
  g.lineWidth = 2;
  g.beginPath();
  for (let c = 0; c < n; ++c) g.lineTo(c * w / n, h - 8 - (h - 34) * clamp(Math.log(drawn.pitch[c] / 20) / Math.log(500), 0, 1));   // 20 Hz to 10 kHz
  g.stroke();
  $('info').textContent = `${valueText({ symbol: '', unit: 'ms' }, 1000 * drawn.seconds)}, peak ${drawn.peak > 0 ? (20 * Math.log10(drawn.peak)).toFixed(1) : '-inf'} dB`;
}
const resized = new ResizeObserver(() => redraw());
resized.observe($('pad'));

// ---- controls

// a bar dragged sideways.  o: label, get, set(v), text(v), place(v) and value(place) or step(pixels, v), def, start
function bar(parent, o) {
  const b = el('div', parent), fill = o.place ? el('i', b) : null;
  b.className = 'bar';
  el('span', b, o.label);
  const out = el('output', b);
  Object.assign(b, { tabIndex: 0, role: 'slider', ariaLabel: o.label });
  b.show = () => {
    const v = o.get();
    out.textContent = b.ariaValueText = o.text(v);
    if (fill) {
      const a = o.place(v), z = o.zero ?? 0;   // settings on both sides of 0: filled from there
      fill.style.left = 100 * Math.min(a, z) + '%';
      fill.style.width = 100 * Math.abs(a - z) + '%';
    }
    b.classList.toggle('off', !!o.idle?.());
  };
  let drag = null, lastTap = 0;
  b.onpointerdown = e => {
    if (e.target.tagName === 'INPUT') return;
    drag = { x: e.clientX, v: o.get(), moved: false, value: e.target === out };
    b.setPointerCapture(e.pointerId);
  };
  b.onpointermove = e => {
    if (!drag) return;
    const dx = e.clientX - drag.x;
    if (!drag.moved) {
      if (Math.abs(dx) < 6) return;
      Object.assign(drag, { moved: true, x: e.clientX });
      o.start?.();
      b.classList.add('drag');
      return;
    }
    o.set(o.place ? o.value(clamp(o.place(drag.v) + dx / b.clientWidth, 0, 1)) : o.step(dx, drag.v));
  };
  b.onpointercancel = () => { drag = null; b.classList.remove('drag'); };
  b.onpointerup = e => {
    const d = drag;
    b.onpointercancel();
    if (!d || d.moved) return;
    if (d.value && o.type) { type(); return; }
    if (e.timeStamp - lastTap < 350) { o.start?.(); o.set(o.def); }
    lastTap = e.timeStamp;
  };
  b.onkeydown = e => {
    const d = { ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1 }[e.key];
    if (e.target !== b || !(d || (e.key === 'Enter' && o.type))) return;
    e.preventDefault();
    if (!d) type();
    else o.set(o.place ? o.value(clamp(o.place(o.get()) + d / 50, 0, 1)) : o.step(d * 10, o.get()));
  };
  function type() {
    const i = el('input', b);
    i.inputMode = o.signed ? 'text' : 'decimal';   // the decimal keyboard of the iPhone has no minus sign
    i.value = +o.get().toFixed(2);
    i.ariaLabel = o.label;
    let open = true;
    const end = keep => {
      if (!open) return;
      open = false;
      const v = parseFloat(i.value.replace(',', '.'));
      i.remove();
      if (keep && isFinite(v)) { o.start?.(); o.set(v); }
    };
    i.onblur = () => end(true);
    i.onkeydown = e => { e.stopPropagation(); if (e.key === 'Enter' || e.key === 'Escape') end(e.key === 'Enter'); };
    i.focus();
    i.select();
  }
  b.show();
  return b;
}

function choice(parent, label, options, o) {
  const d = el('div', parent), buttons = options.map(() => null);
  d.className = 'choice';
  el('span', d, label);
  options.forEach(([text, v], k) => {
    buttons[k] = el('button', d, text);
    buttons[k].onclick = () => { o.start(); o.set(v); };
  });
  d.show = () => {
    options.forEach(([, v], k) => buttons[k].setAttribute('aria-pressed', Math.round(o.get()) === v));
    d.classList.toggle('off', o.idle());
  };
  d.show();
}

function setValue(i, v) {
  const p = params[i];
  values[i] = clamp(p.integer ? Math.round(v) : v, p.min, p.max);
  send('set_param', i, values[i]);
  changed();
}

function changed() {
  for (const c of $('panel').children) c.show?.();
  redraw();
  keep();
}

let tab = 'Body';
function showTab(name) {
  tab = name;
  for (const b of $('tabs').children) b.setAttribute('aria-selected', b.textContent === name);
  const panel = $('panel');
  panel.replaceChildren();
  panel.scrollTop = 0;
  if (name === 'Keys') { keyboard(panel); return; }
  for (const item of SECTIONS[name].split(' ')) {
    const [, symbol, text, list] = item.match(/^(\w+)=(\w+):?(\w*)$/), i = index[symbol], p = params[i], label = text.replace('_', ' ');
    const o = { label, get: () => values[i], set: v => setValue(i, v), idle: () => idle(symbol), start: remember };
    if (list) choice(panel, label, ENUMS[list], o);
    else bar(panel, { ...o, text: v => valueText(p, v), place: v => toPlace(p, v), value: n => fromPlace(p, n), def: p.def, type: true,
      signed: p.min < 0, zero: p.min < 0 && p.max > 0 && !OFF_LOW.test(symbol) ? toPlace(p, 0) : 0 });
  }
}

// ---- notes: the pad and the keys, several fingers at once

function touchNotes(area, noteAt, shown) {
  const down = new Map();   // pointer -> note
  const set = (id, n, velocity) => {
    const old = down.get(id);
    if (n === old) return;
    if (n !== undefined) play('note', n, velocity);   // the new one first: legato in Live mode
    if (old !== undefined) play('note', old, 0);
    n === undefined ? down.delete(id) : down.set(id, n);
    shown([...down.values()]);
  };
  area.onpointerdown = e => { area.setPointerCapture(e.pointerId); set(e.pointerId, ...noteAt(e)); };
  area.onpointermove = e => { if (down.has(e.pointerId)) { const at = noteAt(e); if (at.length) set(e.pointerId, ...at); } };
  area.onpointerup = area.onpointercancel = area.onlostpointercapture = e => set(e.pointerId);
}

let octave = 24;   // C1
function keyboard(parent) {
  const box = el('div', parent), row = el('div', box), board = el('div', box);
  box.id = 'keys';
  board.id = 'board';
  for (const [text, d] of [['Octave down', -12], ['Octave up', 12]])
    el('button', row, text).onclick = () => { octave = clamp(octave + d, 12, 60); showTab('Keys'); };
  for (let k = 0, white = 0; k <= 12; ++k) {
    const black = [1, 3, 6, 8, 10].includes(k), b = el('b', board, k % 12 ? '' : noteName(octave + k)), w = 100 / 8;
    b.dataset.note = octave + k;
    b.className = black ? 'black' : '';
    b.style.cssText = black ? `left:${white * w - w * 0.32}%;width:${w * 0.64}%` : `left:${white++ * w}%;width:${w}%`;
  }
  touchNotes(board, e => {
    const key = document.elementsFromPoint(e.clientX, e.clientY).find(b => b.dataset.note);
    if (!key) return [];
    const r = key.getBoundingClientRect();
    return [+key.dataset.note, Math.round(40 + 87 * clamp((e.clientY - r.top) / r.height, 0, 1))];   // louder lower on the key
  }, notes => { for (const b of board.children) b.classList.toggle('down', notes.includes(+b.dataset.note)); });
}

// ---- presets, undo, what is kept in the browser

const state = () => ({ values: Object.fromEntries(params.map((p, i) => [p.symbol, values[i]])), presetName });
const remember = () => { undo.push(JSON.stringify(state())); undo = undo.slice(-50); $('undo').disabled = false; };

// settings by symbol, the missing ones at their default; soundOnly: the way of playing is kept
function load(settings, name, soundOnly) {
  params.forEach((p, i) => {
    if (soundOnly && !p.sound) return;
    const v = settings[p.symbol];
    values[i] = typeof v === 'number' && isFinite(v) ? clamp(v, p.min, p.max) : p.def;
    send('set_param', i, values[i]);
  });
  presetName = name;
  listPresets();
  changed();
}

function listPresets() {
  const s = $('preset');
  s.replaceChildren();
  const group = (label, names) => {
    if (!names.length) return;
    const g = el('optgroup', s);
    g.label = label;
    for (const n of names) { const o = el('option', g, n); o.value = label + '/' + n; o.selected = presetName === o.value; }
  };
  group('Factory', presets.map(p => p.name));
  group('Yours', Object.keys(userPresets).sort());
  if (!presetName.includes('/')) { const o = el('option', s, presetName); o.value = presetName; o.selected = true; }   // Random, Unsaved
  $('delete').hidden = !presetName.startsWith('Yours/');
}

let keepTimer;
function keep() {
  clearTimeout(keepTimer);
  keepTimer = setTimeout(() => {
    try { localStorage.setItem('thumpsten', JSON.stringify({ ...state(), note: noteNow, tempo, userPresets })); } catch { /* not kept */ }
  }, 300);
}

function restore() {
  let s = null;
  try { s = JSON.parse(localStorage.getItem('thumpsten')); } catch { /* none */ }
  if (s) {
    userPresets = s.userPresets ?? {};
    noteNow = clamp(Math.round(s.note) || 29, 12, 72);
    tempo = clamp(+s.tempo || 150, 40, 400);
  }
  load(s?.values ?? Object.fromEntries(params.map((p, i) => [p.symbol, presets[1].values[i]])), s?.presetName ?? 'Factory/' + presets[1].name);
}

function wavFile(channels) {
  const n = channels[0].length, c = channels.length, b = new DataView(new ArrayBuffer(44 + 4 * n * c));
  const text = (at, s) => [...s].forEach((l, i) => b.setUint8(at + i, l.charCodeAt(0)));
  text(0, 'RIFF'); b.setUint32(4, 36 + 4 * n * c, true); text(8, 'WAVEfmt '); b.setUint32(16, 16, true);
  b.setUint16(20, 3, true); b.setUint16(22, c, true); b.setUint32(24, rate(), true); b.setUint32(28, rate() * 4 * c, true);   // 32-bit float
  b.setUint16(32, 4 * c, true); b.setUint16(34, 32, true); text(36, 'data'); b.setUint32(40, 4 * n * c, true);
  channels.forEach((x, k) => x.forEach((v, i) => b.setFloat32(44 + 4 * (i * c + k), v, true)));
  return new Blob([b], { type: 'audio/wav' });
}

async function exportWav() {
  const channels = await new Promise(done => { exported = done; renderer.postMessage({ job: 'export', values, note: noteNow, rate: rate() }); });
  const data = wavFile(channels), filename = `Thumpsten ${presetName.split('/').pop()} ${noteName(noteNow)}.wav`;
  const downloads = await window.claude?.use?.('downloads');   // page shown by claude.ai: no ordinary download there
  if (downloads) { await downloads.save({ filename, data }).catch(() => {}); return; }
  const a = el('a', document.body);
  a.href = URL.createObjectURL(data);
  a.download = filename;
  a.click();
  a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 60000);
}

// ---- start

readTables(await engineHere());
for (const name of Object.keys(SECTIONS)) el('button', $('tabs'), name).onclick = e => { showTab(name); e.target.scrollIntoView({ inline: 'center', block: 'nearest' }); };
restore();
showTab(tab);

const setTempo = v => { tempo = clamp(Math.round(v * 10) / 10, 40, 400); tempoBar.show(); if (looping) setLoop(true); keep(); };
const tempoBar = bar($('tempo'), { label: 'BPM', get: () => tempo, set: setTempo, text: v => String(v), step: (dx, v) => Math.round(v + dx / 4), def: 150, type: true });
const noteBar = bar($('note'), { label: 'Note', get: () => noteNow, text: noteName, step: (dx, v) => v + Math.round(dx / 12), def: 29,
  set: v => { noteNow = clamp(Math.round(v), 12, 72); noteBar.show(); if (looping) setLoop(true); redraw(); keep(); } });

$('play').onclick = () => setLoop(!looping);
let taps = [];
$('tap').onpointerdown = e => {   // tempo of the last taps
  if (taps.length && e.timeStamp - taps[taps.length - 1] > 2000) taps = [];
  taps = [...taps, e.timeStamp].slice(-6);
  if (taps.length > 1) setTempo(Math.round(60000 * (taps.length - 1) / (taps[taps.length - 1] - taps[0])));
};
touchNotes($('pad'), () => [noteNow, 127], notes => { $('pad').classList.toggle('down', notes.length > 0); if (notes.length) $('hint').hidden = true; });

$('preset').onchange = e => {
  const [group, ...rest] = e.target.value.split('/'), name = rest.join('/');
  remember();
  load(group === 'Yours' ? userPresets[name] : Object.fromEntries(params.map((p, i) => [p.symbol, presets.find(q => q.name === name).values[i]])), e.target.value, true);
};
$('random').onclick = () => {   // every setting of the sound, over the travel of its bar; the clipper is kept
  remember();
  const s = {};
  for (const p of params) {
    const steps = p.symbol === 'punch_wave' ? 2 : p.max - p.min + 1;   // no sample here
    s[p.symbol] = p.symbol === 'clipper' ? get('clipper') : p.integer ? p.min + Math.floor(Math.random() * steps) : fromPlace(p, Math.random());
  }
  load(s, 'Random', true);
};
$('undo').onclick = () => {
  const s = JSON.parse(undo.pop());
  $('undo').disabled = !undo.length;
  load(s.values, s.presetName);
};
$('menu').onclick = () => $('sheet').showModal();
$('close').onclick = () => $('sheet').close();
$('save').onsubmit = e => {
  e.preventDefault();
  const name = $('name').value.trim();
  if (!name) return;
  userPresets[name] = Object.fromEntries(params.flatMap((p, i) => p.sound ? [[p.symbol, values[i]]] : []));
  presetName = 'Yours/' + name;
  $('name').value = '';
  listPresets();
  keep();
  $('sheet').close();
};
$('delete').onclick = () => {   // its sound stays
  delete userPresets[presetName.slice('Yours/'.length)];
  presetName = 'Unsaved';
  listPresets();
  keep();
  $('sheet').close();
};
$('export').onclick = () => { exportWav(); $('sheet').close(); };

startAudio();
})();
