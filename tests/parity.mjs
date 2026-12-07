// SPDX-License-Identifier: MPL-2.0
// Native vs WASM parity: the same project rendered by the native engine (tests/render.c, raw float) and by
// technobox.wasm in 128-frame blocks. Usage: node tests/parity.mjs WASM KIT REF.f32 SR
// Tolerance: 1e-5 absolute (see docs/testing.md); bit-identical output is expected and reported.
import fs from 'node:fs';
import { K } from '../web/src/constants.js';
const [wasmPath, kit, ref, srs] = process.argv.slice(2);
const sr = Number(srs || 48000);
const { instance } = await WebAssembly.instantiate(fs.readFileSync(wasmPath), {});
const x = instance.exports;
x.tb_w_init(sr);
const text = fs.readFileSync(kit);
new Uint8Array(x.memory.buffer, x.tb_w_text(), text.length).set(text);
const err = x.tb_w_parse(text.length);
if (err) { console.error(`parse error line ${err}`); process.exit(1); }
x.tb_w_cmd(K.C_LOAD, 0, 0, 0);
x.tb_w_cmd(K.C_PLAY, 0, 0, 0);
const refv = new Float32Array(fs.readFileSync(ref).buffer.slice(0));
const frames = refv.length / 2;
let done = 0, maxd = 0, same = 0;
while (done < frames) {
  const n = Math.min(128, frames - done);
  x.tb_w_render(n);
  const L = new Float32Array(x.memory.buffer, x.tb_w_l(), n), R = new Float32Array(x.memory.buffer, x.tb_w_r(), n);
  for (let i = 0; i < n; i++) {
    const a = refv[2 * (done + i)], b = refv[2 * (done + i) + 1];
    const d = Math.max(Math.abs(L[i] - a), Math.abs(R[i] - b));
    if (d > maxd) maxd = d;
    if (L[i] === a && R[i] === b) same++;
  }
  done += n;
}
const ok = maxd <= 1e-5;
console.log(`parity ${kit}: ${frames} frames, max |diff| ${maxd.toExponential(2)}, bit-identical ${(100 * same / frames).toFixed(2)} %  ${ok ? 'OK' : 'FAIL'}`);
process.exit(ok ? 0 : 1);
