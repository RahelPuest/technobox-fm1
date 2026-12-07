// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 TECHNOBOX contributors
// The AudioWorklet: the TECHNOBOX engine (technobox.wasm, the same C as on the FM-1) renders each 128-frame
// quantum here. The page sends commands; this sends state about 30 times a second and dumps on request.
// No allocation in process(): the views onto WASM memory are made once (the memory never grows).

import { K } from './constants.js';

class TechnoboxProcessor extends AudioWorkletProcessor {
  constructor(options) {
    super();
    this.x = null;
    this.frames = 0;
    this.stateEvery = Math.round(sampleRate / 30);
    this.lastLog = 0;
    try {
      const mod = new WebAssembly.Module(options.processorOptions.wasm);
      const inst = new WebAssembly.Instance(mod, {});
      this.x = inst.exports;
      this.x.tb_w_init(sampleRate);
      const mem = this.x.memory.buffer;
      this.L = new Float32Array(mem, this.x.tb_w_l(), 1024);
      this.R = new Float32Array(mem, this.x.tb_w_r(), 1024);
      this.text = new Uint8Array(mem, this.x.tb_w_text(), this.x.tb_w_text_cap());
      this.port.postMessage({ type: 'ready', sampleRate, engineBytes: this.x.tb_w_engine_size() });
    } catch (e) {
      this.port.postMessage({ type: 'error', message: String(e && e.message || e) });
    }
    this.port.onmessage = (ev) => this.onMessage(ev.data);
  }

  // text crosses as UTF-8 bytes: TextEncoder / TextDecoder are not in every AudioWorkletGlobalScope
  writeBytes(b) {
    if (b.length >= this.text.length) return -1;
    this.text.set(b);
    return b.length;
  }

  onMessage(m) {
    const x = this.x;
    if (!x) return;
    switch (m.type) {
      case 'cmd':
        for (const c of m.list) {
          if (c.lock) x.tb_w_lock(c.t, c.s, c.id, c.v);
          else x.tb_w_cmd(c.op, c.a | 0, c.b | 0, c.v === undefined ? 0 : c.v);
        }
        if (m.dump) { x.tb_w_sync(); this.port.postMessage({ type: 'dump', dump: this.dump(), id: m.dump }); }
        break;
      case 'load': {
        const n = this.writeBytes(m.bytes);
        const err = n < 0 ? -1 : x.tb_w_parse(n);
        if (err === 0) { x.tb_w_cmd(K.C_LOAD, 0, 0, 0); x.tb_w_sync(); }
        this.port.postMessage({ type: 'loaded', err, id: m.id, name: m.name, pending: x.tb_w_load_pending() });
        break;
      }
      case 'export': {
        const n = x.tb_w_write();
        this.port.postMessage({ type: 'exported', bytes: this.text.slice(0, n), id: m.id });
        break;
      }
      case 'dump':
        x.tb_w_sync();
        this.port.postMessage({ type: 'dump', dump: this.dump(), id: m.id });
        break;
    }
  }

  dump() {
    const x = this.x, K = this.K || (this.K = { g0: x.tb_w_g0(), gend: x.tb_w_gend(), tp: x.tb_w_tpcount(), nt: x.tb_w_ntrk() });
    const g = [];
    for (let id = K.g0; id < K.gend; id++) g.push(x.tb_w_param(0, id));
    const tracks = [];
    for (let t = 0; t < K.nt; t++) {
      const p = [];
      for (let i = 0; i < K.tp; i++) p.push(x.tb_w_param(t, i));
      const steps = [];
      const len = x.tb_w_len(t);
      for (let s = 0; s < 64; s++) {
        const locks = [];
        for (let k = 0; k < 4; k++) { const id = x.tb_w_lock_id(t, s, k); if (id !== 255) locks.push({ id, v: x.tb_w_lock_v(t, s, k) }); }
        steps.push({ trig: x.tb_w_step(t, s, 0), acc: x.tb_w_step(t, s, 1), slide: x.tb_w_step(t, s, 2), note: x.tb_w_step(t, s, 3),
          gate: x.tb_w_step(t, s, 4), micro: x.tb_w_step(t, s, 5), rat: x.tb_w_step(t, s, 6), cond: x.tb_w_step(t, s, 7),
          condN: x.tb_w_step(t, s, 8), condK: x.tb_w_step(t, s, 9), ltrig: x.tb_w_step(t, s, K.SFLD_LOCKTRIG), locks });
      }
      tracks.push({ machine: x.tb_w_machine(t), len, reset: x.tb_w_reset_bars(t), flags: x.tb_w_trk_flags(t), p, steps, mute: x.tb_w_mute(t) });
    }
    const curves = [0, 1].map((c) => {
      const n = x.tb_w_curve_n(c), pts = [];
      for (let i = 0; i < n; i++) pts.push({ t: x.tb_w_curve_t(c, i), l: x.tb_w_curve_l(c, i), seg: x.tb_w_curve_seg(c, i) });
      return pts;
    });
    return { g, tracks, curves, pat: x.tb_w_cur_pat() };
  }

  state() {
    const x = this.x, nt = 8, pos = [], mute = [], pend = [], meter = [], loop = [], pi = [], piPend = [];
    for (let t = 0; t < nt; t++) {
      pos.push(x.tb_w_pos(t)); mute.push(x.tb_w_mute(t)); pend.push(x.tb_w_mute_pending(t));
      meter.push(x.tb_w_trk_meter(t)); loop.push(x.tb_w_loop(t));
    }
    for (let i = 0; i < 6; i++) { pi.push(x.tb_w_pi_on(i)); piPend.push(x.tb_w_pi_pend(i)); }
    const nlog = x.tb_w_nlog(), log = [];
    for (let i = Math.max(this.lastLog, nlog - 32); i < nlog; i++)
      log.push([x.tb_w_log(i, 0), x.tb_w_log(i, 1), x.tb_w_log(i, 2), x.tb_w_log(i, 3), x.tb_w_log(i, 4), x.tb_w_log(i, 5)]);
    this.lastLog = nlog;
    if (!this.usedTick || ++this.usedTick > 15) { // which patterns hold something (twice a second)
      this.usedTick = 1;
      this.patUsed = 0;
      for (let k = 0; k < 16; k++) if (x.tb_w_pat_used(k)) this.patUsed |= 1 << k;
    }
    return { type: 'state', playing: x.tb_w_playing(), step: x.tb_w_cur_step(), now: x.tb_w_now(), pos, mute, pend,
      ab: x.tb_w_ab(), abPend: x.tb_w_ab_pending(), loadPend: x.tb_w_load_pending(), peak: [x.tb_w_peak(0), x.tb_w_peak(1)],
      rIn: x.tb_w_rumble_in(), rOut: x.tb_w_rumble_out(), shGain: x.tb_w_shaper_gain(), shLevel: x.tb_w_shaper_level(),
      nan: x.tb_w_nan(), log, meter, loop, pi, piPend, snap: x.tb_w_snap_valid(), recallPend: x.tb_w_recall_pending(), scenes: x.tb_w_scenes(),
      patPend: x.tb_w_pat_pending(), pat: x.tb_w_cur_pat(), patUsed: this.patUsed, macro: x.tb_w_macro(), fill: x.tb_w_fill() };
  }

  process(inputs, outputs) {
    const out = outputs[0];
    if (!this.x || !out || !out[0]) return true;
    const n = out[0].length;
    this.x.tb_w_render(n);
    if (n !== this.qn) { this.qn = n; this.qL = this.L.subarray(0, n); this.qR = this.R.subarray(0, n); } // (views made once)
    out[0].set(this.qL);
    if (out[1]) out[1].set(this.qR);
    this.frames += n;
    if (this.frames >= this.stateEvery) { this.frames = 0; this.port.postMessage(this.state()); }
    return true;
  }
}
registerProcessor('technobox', TechnoboxProcessor);
