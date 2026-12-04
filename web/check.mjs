// Thumpsten - check of the mobile version, run by web/build.sh: every setting of the engine is on the page; each
// factory preset rendered and played in a loop by the WebAssembly engine is the kick of build/render (to 1e-5).
// Copyright (C) 2026 Thumpsten authors - SPDX-License-Identifier: GPL-3.0-or-later
import { execFileSync } from 'node:child_process';
import { existsSync, readFileSync } from 'node:fs';

const module = new WebAssembly.Module(readFileSync('build/wasi/engine.wasm')), imports = {};
for (const i of WebAssembly.Module.imports(module)) (imports[i.module] ??= {})[i.name] = () => 0;
const x = new WebAssembly.Instance(module, imports).exports;
x._initialize();
const text = p => { const b = new Uint8Array(x.memory.buffer); return new TextDecoder().decode(b.slice(p, b.indexOf(0, p))); };
const floats = (p, n) => new Float32Array(x.memory.buffer, p, n);
let failures = 0;
const check = (ok, what) => { if (!ok) { ++failures; console.log('FAIL ' + what); } };

const page = readFileSync('web/app.js', 'utf8');
for (let i = 0; i < x.param_count(); ++i) {
  const s = text(x.param_symbol(i));
  check(s === 'punch_shift' /* samples only */ || page.includes(s + '=') || page.includes(s.replace(/[123]$/, '${n}') + '='), 'not on the page: ' + s);
}
for (let k = 0; existsSync('build/render') && k < x.preset_count(); ++k) {
  execFileSync('build/render', ['-p', text(x.preset_name(k)), '-n', '29', 'build/wasi/ref.wav']);
  const file = readFileSync('build/wasi/ref.wav'), ref = new Float32Array(file.buffer.slice(file.byteOffset + 44, file.byteOffset + file.length));
  const gap = (a, shift, n) => { let g = 0; for (let i = 0; i < n; ++i) g = Math.max(g, Math.abs(a[i + shift] - ref[i])); return g; };
  x.start(48000);
  for (let i = 0; i < x.param_count(); ++i) { x.set_param(i, x.preset_value(k, i)); floats(x.values(), x.param_count())[i] = x.preset_value(k, i); }
  const n = x.render(29, 48000, 0);
  check(n === ref.length && gap(floats(x.kick(), n), 0, n) < 1e-5, 'rendered: ' + text(x.preset_name(k)));
  x.set_loop(29, 60);
  const played = new Float32Array(128 * 375);   // one beat, 57 samples of latency
  for (let b = 0; b < 375; ++b) { x.process(128); played.set(floats(x.output(0), 128), b * 128); }
  x.set_loop(-1, 60);
  check(gap(played, 57, Math.min(n, played.length - 57)) < 1e-5, 'played: ' + text(x.preset_name(k)));
}
console.log(failures ? failures + ' failures' : 'mobile version: checks passed');
process.exit(failures ? 1 : 0);
