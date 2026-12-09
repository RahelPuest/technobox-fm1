// SPDX-License-Identifier: MPL-2.0
// Copyright (C) 2026 TECHNOBOX contributors
// The TECHNOBOX browser emulator's page: the panel, the AudioWorklet, files, WAV export, Web MIDI.
// The engine runs in the worklet; a second instance of the same technobox.wasm here gives the parameter
// descriptors, value texts and the offline WAV render.
import { K, VERSION, SHAPER_PRESETS, RUMBLE_PRESETS } from './constants.js';

const $ = (id) => document.getElementById(id);
const BASE = new URL('.', document.baseURI); // works under any sub-path
const TRACK_NAMES = ['KICK', 'RUMBLE', 'T3', 'T4', 'T5', 'T6', 'T7', 'T8'];
const LIVE_TRACKS = 8;
const PUNCH = [['CUT', 'Rumble Cut'], ['SLICE', 'Rumble Slice'], ['THROW', 'Echo Throw'], ['BAND', 'Band Cut'], ['REPEAT', 'Repeat'], ['FREEZE', 'Freeze']];
const LS_KEY = 'technobox.project.v1';

const ui = { trk: 0, page: 0, step: -1, editCurve: 0, pt: -1, rtab: 'SPACE', dump: null, st: null, fill: false };
let ctx = null, node = null, wasmBytes = null, X = null, reqId = 1;
const waiters = new Map();

// ------------------------------------------------------------------ the local wasm (descriptors, offline) --
const dec = new TextDecoder();
function xs(n) { return dec.decode(new Uint8Array(X.memory.buffer, X.tb_w_text(), n)); }
const P = {}; // param id -> descriptor
function loadDescriptors() {
  for (let id = 0; id < K.TP_COUNT; id++) P[id] = desc(id);
  for (let id = K.TB_G0; id < K.G_END; id++) P[id] = desc(id);
}
function desc(id) {
  const d = { id, name: xs(X.tb_w_pname(id)), label: xs(X.tb_w_plabel(id)), unit: xs(X.tb_w_punit(id)), min: X.tb_w_pmin(id),
    max: X.tb_w_pmax(id), def: X.tb_w_pdef(id), kind: X.tb_w_pkind(id), lockable: X.tb_w_plockable(id), choices: [] };
  for (let i = 0; i < X.tb_w_pnchoices(id); i++) d.choices.push(xs(X.tb_w_pchoice(id, i)));
  return d;
}
const machines = [];
function loadMachines() {
  for (let m = 0; m < X.tb_w_nmachines(); m++) {
    const labels = [];
    for (let i = 0; i < 8; i++) labels.push(xs(X.tb_w_mplabel(m, i)));
    machines.push({ id: m, name: xs(X.tb_w_mname(m)), label: xs(X.tb_w_mlabel(m)), kind: X.tb_w_mkind(m), labels });
  }
}
const text = (id, v, m) => xs(X.tb_w_ptext(id, v, m));
const fromKnob = (m, id, k) => X.tb_w_from_knob(m, id, k);
const toKnob = (m, id, v) => X.tb_w_to_knob(m, id, v);

// ---------------------------------------------------------------------------------------- messages --
function say(s, kind) { const m = $('msg'); m.textContent = s; m.className = 'msg ' + (kind || ''); }
function post(msg) { if (node) node.port.postMessage(msg); }
function request(msg) {
  if (!node) return new Promise(() => {}); // (no audio: never answered, nothing kept waiting)
  const id = reqId++;
  return new Promise((res) => { waiters.set(id, res); post({ ...msg, id }); });
}
let cmdBuf = [], cmdTimer = 0;
// commands batch per animation frame; the dump after them refreshes the page's copy of the pattern
function cmd(op, a, b, v) { cmdBuf.push({ op, a, b, v }); flushSoon(); }
function lock(t, s, id, v) { cmdBuf.push({ lock: 1, t, s, id, v }); flushSoon(); }
function flushSoon() {
  if (cmdTimer) return;
  cmdTimer = requestAnimationFrame(() => {
    cmdTimer = 0;
    const list = cmdBuf; cmdBuf = [];
    if (!node) return; // (no audio yet: nothing to send, no answer to wait for)
    const id = reqId++;
    waiters.set(id, (d) => { ui.dump = d; render(); });
    post({ type: 'cmd', list, dump: id });
  });
}
const setParam = (t, id, v) => cmd(K.C_PARAM, id >= K.TB_G0 ? 255 : t, id, v);

// -------------------------------------------------------------------------------------- audio start --
async function startAudio() {
  if (ctx) { if (ctx.state !== 'running') await ctx.resume(); return; }
  try {
    if (!window.AudioWorkletNode) throw new Error('Dieser Browser hat kein AudioWorklet (bitte aktuellen Chrome, Firefox oder Safari verwenden).');
    ctx = new AudioContext({ sampleRate: 48000, latencyHint: 'interactive' });
    await ctx.audioWorklet.addModule(new URL('src/worklet.js', BASE));
    node = new AudioWorkletNode(ctx, 'technobox', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2], processorOptions: { wasm: wasmBytes } });
    node.port.onmessage = (ev) => onWorklet(ev.data);
    node.onprocessorerror = () => say('Audio-Fehler im Worklet: die Engine wurde angehalten. Seite neu laden.', 'err');
    node.connect(ctx.destination);
    // interrupted (a call, the tab in the background on iOS): the button resumes it
    ctx.onstatechange = () => { if (!ctx || !node) return; const b = $('audio'), run = ctx.state === 'running'; b.disabled = run; b.textContent = run ? 'Audio an' : 'Audio fortsetzen'; };
    await ctx.resume();
  } catch (e) {
    say('Audio konnte nicht starten: ' + (e && e.message || e), 'err');
    if (ctx) ctx.close().catch(() => {});
    ctx = null; node = null;
  }
}

async function onReady(m) {
  say(`Audio läuft (${m.sampleRate} Hz). Demo-Kit geladen – Leertaste startet.`, 'ok');
  document.querySelectorAll('button:disabled, input:disabled, select:disabled').forEach((e) => { e.disabled = false; });
  $('audio').textContent = 'Audio an';
  $('audio').disabled = true;
  await loadKit($('kit').value || 'kits/01-first-cut.tbx', true);
}

function onWorklet(m) {
  if (m.type === 'ready') onReady(m);
  else if (m.type === 'error') say('Engine konnte nicht starten: ' + m.message, 'err');
  else if (m.type === 'state') { ui.st = m; status(); }
  else if (waiters.has(m.id)) { const f = waiters.get(m.id); waiters.delete(m.id); f(m.type === 'dump' ? m.dump : m); }
}

// --------------------------------------------------------------------------------------- the files --
async function loadText(textIn, name) {
  const r = await request({ type: 'load', bytes: new TextEncoder().encode(textIn), name });
  if (r.err) {
    say(`${name}: ungültiges Projekt (Zeile ${r.err}). Nichts geändert.`, 'err');
    return false;
  }
  say(r.pending ? `${name}: wird auf der nächsten Eins übernommen.` : `${name} geladen.`, 'ok');
  ui.dump = await request({ type: 'dump' });
  ui.step = -1;
  render();
  return true;
}
async function loadKit(path, quiet) {
  try {
    const res = await fetch(new URL(path, BASE));
    if (!res.ok) throw new Error(res.status + ' ' + res.statusText);
    const ok = await loadText(await res.text(), path.split('/').pop());
    if (ok && quiet) say('Audio läuft. Demo-Kit geladen – Leertaste oder Play startet.', 'ok');
  } catch (e) { say(`Kit ${path} nicht ladbar: ${e.message}`, 'err'); }
}
// the project as text; an empty result (the text buffer too small) is an error, never an empty file or save
async function exportText() {
  const b = (await request({ type: 'export' })).bytes;
  if (!b || !b.length) throw new Error('Projekt zu groß für den Export');
  return new TextDecoder().decode(b);
}
function download(name, blob) {
  const a = document.createElement('a');
  a.href = URL.createObjectURL(blob);
  a.download = name;
  document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(a.href), 4000);
}

// offline WAV: a fresh instance of the same wasm, the current project, bars FROM..TO rendered in 128-frame blocks
async function renderWav() {
  const from = Math.min(64, Math.max(1, $('wavFrom').value | 0)), to = Math.min(64, Math.max(from, $('wavTo').value | 0)), sr = 48000;
  const t = await exportText();
  const { instance } = await WebAssembly.instantiate(wasmBytes, {});
  const x = instance.exports;
  x.tb_w_init(sr);
  const b = new TextEncoder().encode(t);
  new Uint8Array(x.memory.buffer, x.tb_w_text(), b.length).set(b);
  if (x.tb_w_parse(b.length)) { say('WAV: Projekt nicht lesbar.', 'err'); return; }
  x.tb_w_cmd(K.C_LOAD, 0, 0, 0);
  x.tb_w_cmd(K.C_PLAY, 0, 0, 0);
  const bpm = x.tb_w_param(0, K.G_TEMPO), bar = sr * 60 / bpm * 4;
  const skip = Math.round((from - 1) * bar), frames = Math.round((to - from + 1) * bar);
  const pcm = new Int16Array(frames * 2);
  let done = -skip;
  while (done < frames) {
    const n = Math.min(128, frames - done);
    x.tb_w_render(n);
    const L = new Float32Array(x.memory.buffer, x.tb_w_l(), n), R = new Float32Array(x.memory.buffer, x.tb_w_r(), n);
    for (let i = 0; i < n; i++) {
      const k = done + i;
      if (k < 0) continue;
      pcm[2 * k] = Math.max(-32768, Math.min(32767, Math.round(L[i] * 32767)));
      pcm[2 * k + 1] = Math.max(-32768, Math.min(32767, Math.round(R[i] * 32767)));
    }
    done += n;
  }
  const hdr = new DataView(new ArrayBuffer(44));
  const w = (o, s) => { for (let i = 0; i < 4; i++) hdr.setUint8(o + i, s.charCodeAt(i)); };
  w(0, 'RIFF'); hdr.setUint32(4, 36 + pcm.byteLength, true); w(8, 'WAVE'); w(12, 'fmt '); hdr.setUint32(16, 16, true);
  hdr.setUint16(20, 1, true); hdr.setUint16(22, 2, true); hdr.setUint32(24, sr, true); hdr.setUint32(28, sr * 4, true);
  hdr.setUint16(32, 4, true); hdr.setUint16(34, 16, true); w(36, 'data'); hdr.setUint32(40, pcm.byteLength, true);
  download(`technobox-takt${from}-${to}.wav`, new Blob([hdr, pcm], { type: 'audio/wav' }));
  say(`WAV Takt ${from}–${to} gerendert (${(frames / sr).toFixed(1)} s, dieselbe Engine).`, 'ok');
}

// ----------------------------------------------------------------------------------------- knobs --
// a knob: a slider (role=slider) dragged vertically with mouse or touch, arrows / Page / Home / End on the keyboard,
// double-click or double-tap to the default
function knob(parent, { id, trk, label, get, set, lockable, getLock, machine }) {
  const el = document.createElement('div');
  el.className = 'knob';
  el.tabIndex = 0;
  el.setAttribute('role', 'slider');
  el.setAttribute('aria-label', label);
  el.innerHTML = '<div class="dial"><svg viewBox="0 0 40 40"><circle class="track" cx="20" cy="20" r="16"/><path class="arc"/></svg></div><div class="kl"></div><div class="kv"></div>';
  parent.appendChild(el);
  el.querySelector('.kl').textContent = label;
  let k0 = 0, y0 = 0, lastTap = 0;
  const m = () => machine();
  const cur = () => { const lv = getLock && getLock(); return lv !== undefined ? lv : get(); };
  const draw = () => {
    const v = cur(), kk = Math.max(0, Math.min(1, toKnob(m(), id, v)));
    const a0 = -225 * Math.PI / 180, a1 = a0 + kk * 270 * Math.PI / 180;
    const p = (a) => `${20 + 16 * Math.cos(a)} ${20 + 16 * Math.sin(a)}`;
    el.querySelector('.arc').setAttribute('d', `M ${p(a0)} A 16 16 0 ${kk > 0.6667 ? 1 : 0} 1 ${p(a1)}`);
    const t = text(id, v, m());
    el.querySelector('.kv').textContent = t;
    el.setAttribute('aria-valuetext', t);
    el.setAttribute('aria-valuenow', String(Math.round(kk * 100)));
    el.classList.toggle('locked', !!(getLock && getLock() !== undefined));
    el.classList.toggle('lockable', !!lockable);
  };
  const write = (kk) => set(fromKnob(m(), id, Math.max(0, Math.min(1, kk))));
  el.addEventListener('pointerdown', (e) => {
    el.setPointerCapture(e.pointerId); el.focus();
    k0 = toKnob(m(), id, cur()); y0 = e.clientY;
    const now = performance.now();
    if (now - lastTap < 300) set(id >= K.TB_G0 ? P[id].def : X.tb_w_tdef(m(), id));
    lastTap = now;
    e.preventDefault();
  });
  el.addEventListener('pointermove', (e) => {
    if (!el.hasPointerCapture(e.pointerId)) return;
    const fine = e.shiftKey ? 0.25 : 1;
    write(k0 + (y0 - e.clientY) / 160 * fine);
  });
  const end = (e) => { if (el.hasPointerCapture(e.pointerId)) el.releasePointerCapture(e.pointerId); };
  el.addEventListener('pointerup', end);
  el.addEventListener('pointercancel', end);
  el.addEventListener('keydown', (e) => {
    const kk = toKnob(m(), id, cur());
    const stepK = (P[id] && P[id].kind && P[id].kind !== 0) ? 1 / Math.max(1, P[id].max - P[id].min) : 0.01;
    const map = { ArrowUp: stepK, ArrowRight: stepK, ArrowDown: -stepK, ArrowLeft: -stepK, PageUp: 0.1, PageDown: -0.1 };
    if (e.key in map) { write(kk + map[e.key]); e.preventDefault(); e.stopPropagation(); }
    else if (e.key === 'Home') { write(0); e.preventDefault(); }
    else if (e.key === 'End') { write(1); e.preventDefault(); }
  });
  el.draw = draw;
  draw();
  return el;
}
// a select for an enum parameter
function choice(parent, id, label) {
  const l = document.createElement('label');
  l.className = 'choice';
  l.textContent = label + ' ';
  const s = document.createElement('select');
  P[id].choices.forEach((c, i) => { const o = document.createElement('option'); o.value = i; o.textContent = c; s.appendChild(o); });
  s.addEventListener('change', () => setParam(0, id, Number(s.value)));
  l.appendChild(s);
  parent.appendChild(l);
  l.draw = () => { s.value = String(Math.round(g(id))); };
  return l;
}

// a select for a track's enum parameter (the LFO's): its base value
function trackChoice(parent, t, id, label) {
  const l = document.createElement('label');
  l.className = 'choice';
  l.textContent = label + ' ';
  const s = document.createElement('select');
  P[id].choices.forEach((c, i) => { const o = document.createElement('option'); o.value = i; o.textContent = c; s.appendChild(o); });
  s.addEventListener('change', () => setParam(t, id, Number(s.value)));
  l.appendChild(s);
  parent.appendChild(l);
  l.draw = () => {
    const d = tr(t);
    if ((id === K.TP_LFO_DEST || id === K.TP_ENV_DEST) && d && d.machine) /* P1..P8 by the machine's names */
      [...s.options].forEach((o, i) => { if (i >= 3 && i <= 10) o.textContent = machines[d.machine].labels[i - 3]; });
    s.value = String(Math.round(d ? d.p[id] : P[id].def));
  };
  return l;
}

// --------------------------------------------------------------------------------- the page model --
const g = (id) => ui.dump ? ui.dump.g[id - K.TB_G0] : P[id].def;
const tr = (t) => ui.dump ? ui.dump.tracks[t] : null;
const lockOf = (t, s, id) => {
  const d = tr(t); if (!d || s < 0) return undefined;
  const l = d.steps[s].locks.find((x) => x.id === id);
  return l ? l.v : undefined;
};
const lockTarget = () => ($('lockMode').checked && ui.step >= 0) ? ui.step : -1;

// a parameter control writes the base value, or a lock on the selected step in lock mode
function paramSetter(t, id) {
  return (v) => {
    const s = lockTarget();
    if (s >= 0 && P[id].lockable) lock(t, s, id, v);
    else setParam(t, id, v);
  };
}
function trackKnob(parent, t, id, label) {
  return knob(parent, { id, trk: t, label: label || P[id].label, machine: () => (tr(t) ? tr(t).machine : 1),
    get: () => (tr(t) ? tr(t).p[id] : 0), set: paramSetter(t, id), lockable: true,
    getLock: () => (lockTarget() >= 0 ? lockOf(t, lockTarget(), id) : undefined) });
}
function globalKnob(parent, id, label) {
  const lt = () => (lockTarget() >= 0 && P[id].lockable ? lockOf(ui.trk, lockTarget(), id) : undefined);
  return knob(parent, { id, trk: 0, label: label || P[id].label, machine: () => 0, get: () => g(id),
    set: (v) => { const s = lockTarget(); if (s >= 0 && P[id].lockable) lock(ui.trk, s, id, v); else setParam(0, id, v); },
    lockable: P[id].lockable, getLock: lt });
}

// ------------------------------------------------------------------------------------------ build --
const drawers = [];
function trackLabel(t) {
  if (t === 1) return 'RUMBLE';
  const d = tr(t);
  const m = d ? d.machine : 0;
  return m ? `${t + 1} ${machines[m].label}` : `${t + 1} —`;
}
function buildTracks() {
  const list = $('tracklist');
  list.innerHTML = '';
  for (let t = 0; t < LIVE_TRACKS; t++) {
    const row = document.createElement('div');
    row.className = 'trk';
    row.innerHTML = `<button class="sel" aria-pressed="false"></button><i class="meter-bar"></i><button class="mute tog" aria-pressed="false" title="Mute (quantisiert nach Auswahl unten)">M</button><span class="pend"></span>`;
    row.querySelector('.sel').addEventListener('click', () => selectTrack(t));
    row.querySelector('.mute').addEventListener('click', () => {
      const d = tr(t); const want = d && d.mute ? 0 : 1;
      cmd(K.C_MUTE, t, Number($('muteq').value), want);
    });
    list.appendChild(row);
  }
}
function selectTrack(t) { ui.trk = t; ui.step = -1; ui.page = 0; buildMachine(); render(); }

function buildMachine() {
  const k = $('knobs');
  k.innerHTML = '';
  drawers.length = 0;
  const t = ui.trk, d = tr(t);
  const sel = $('machine');
  sel.innerHTML = '';
  if (t !== K.TRK_RUMBLE) {
    // the kick takes kick machines; tracks 3..8 every percussion, bass and synth machine (or none)
    const ok = (m) => (t === K.TRK_KICK ? m.kind === K.MK_KICK : m.kind !== K.MK_KICK && (m.id === 0 || m.kind !== 0)); // (ACID: merged into the 303)
    const groups = t === K.TRK_KICK ? [['Kick', [K.MK_KICK]]] : [['—', [0]], ['Percussion', [K.MK_PERC]], ['Bass', [K.MK_BASS]], ['Synth', [K.MK_SYNTH]]];
    for (const [gname, kinds] of groups) {
      const og = document.createElement('optgroup');
      og.label = gname;
      machines.filter((m) => ok(m) && kinds.includes(m.kind)).forEach((m) => { const o = document.createElement('option'); o.value = m.id; o.textContent = m.id ? m.label : 'keine'; og.appendChild(o); });
      sel.appendChild(og);
    }
    $('machineRow').hidden = false;
    const m = d ? d.machine : 0;
    $('machTitle').textContent = `${t === 0 ? 'KICK' : 'SPUR ' + (t + 1)} · ${m ? machines[m].label : 'keine Machine'}`;
    // the kick: its eight; tracks 3..8: the four sounds, then PLAY (TUNE, DECAY, GLIDE), the filter envelope's AMOUNT below
    const nm = t === K.TRK_KICK ? 8 : 7;
    if (m) for (let i = 0; i < nm; i++) if (machines[m].labels[i] !== '-') drawers.push(trackKnob(k, t, K.TP_M0 + i, machines[m].labels[i]));
    drawers.push(trackKnob(k, t, K.TP_ACC, 'ACCENT'));
    // the track filter: CUTOFF, RESO, TYPE (LP24, LP12, BP, HP), DRIVE; its envelope (each hit), AMOUNT the machine's
    drawers.push(trackKnob(k, t, K.TP_FLT, 'CUTOFF'));
    drawers.push(trackKnob(k, t, K.TP_RES, 'RESO'));
    drawers.push(trackChoice(k, t, K.TP_FTYPE, 'TYPE'));
    drawers.push(trackKnob(k, t, K.TP_DRV, 'DRIVE'));
    if (t >= 2 && m) {
      drawers.push(trackKnob(k, t, K.TP_FE_ATK, 'F-ENV ATTACK'));
      drawers.push(trackKnob(k, t, K.TP_FE_DEC, 'F-ENV DECAY'));
      drawers.push(trackKnob(k, t, K.TP_M0 + 7, m === K.M_TB303 ? 'ENV MOD' : 'F-ENV AMOUNT'));
    }
    drawers.push(trackKnob(k, t, K.TP_LEVEL, 'LEVEL'));
    drawers.push(trackKnob(k, t, K.TP_PAN, 'PAN'));
    drawers.push(trackKnob(k, t, K.TP_SEND, t === 0 ? 'RUMBLE SEND' : 'FX SEND'));
    drawers.push(trackKnob(k, t, K.TP_CRUSH, 'CRUSH'));
    if (t >= 2) { // the track's duck: against the kick or a fixed beat
      drawers.push(trackKnob(k, t, K.TP_DUCK, 'DUCK'));
      drawers.push(trackChoice(k, t, K.TP_DK_SRC, 'DUCK GEGEN'));
      drawers.push(trackKnob(k, t, K.TP_DK_REL, 'DUCK RETURN'));
    }
    // the track's LFO: in note values, on the song's steps
    drawers.push(trackChoice(k, t, K.TP_LFO_RATE, 'LFO RATE'));
    drawers.push(trackChoice(k, t, K.TP_LFO_SHAPE, 'LFO WAVE'));
    drawers.push(trackKnob(k, t, K.TP_LFO_DEPTH, 'LFO DEPTH'));
    drawers.push(trackChoice(k, t, K.TP_LFO_DEST, 'LFO ZIEL'));
    // the modulation envelope: each hit starts it, its targets as the LFO's
    drawers.push(trackKnob(k, t, K.TP_ENV_ATK, 'ENV ATTACK'));
    drawers.push(trackKnob(k, t, K.TP_ENV_DEC, 'ENV DECAY'));
    drawers.push(trackKnob(k, t, K.TP_ENV_DEPTH, 'ENV DEPTH'));
    drawers.push(trackChoice(k, t, K.TP_ENV_DEST, 'ENV ZIEL'));
  } else {
    $('machineRow').hidden = true;
    $('machTitle').textContent = 'RUMBLE-SPUR';
    const p = document.createElement('p');
    p.className = 'hint';
    p.textContent = 'Die Trigs dieser Spur spielen Ghost-Hits: die Kick-Maschine, nur in den Rumble, gestimmt nach der Note des Steps (C2 = Tonhöhe der Kick; GHOST 0 schaltet sie ab). Im Modus STEP starten sie außerdem den Volume Shaper; ihre Locks (Ghost, Depth, Shift, Shape A/B, Tone, Reso, Decay, Drives) formen die laufende Fahne.';
    k.appendChild(p);
    [K.R_GHOST, K.SH_DEPTH, K.SH_SHIFT, K.SH_HIDEPTH, K.R_DECAY, K.R_LP, K.R_RES, K.R_HP, K.R_IN_DRIVE, K.R_RET_DRIVE].forEach((id) => drawers.push(globalKnob(k, id)));
    drawers.push(choice(k, K.SH_AB, 'SHAPE'));
  }
}

// the performance section: the punch-in bank, macro, loops, snapshot, patterns and their settings
const pDrawers = [];
function buildPerform() {
  const box = $('punches');
  box.innerHTML = '';
  PUNCH.forEach(([name, title], i) => {
    const b = document.createElement('button');
    b.innerHTML = `${name}<kbd>${i + 1}</kbd>`;
    b.title = title + ' (gehalten)';
    b.setAttribute('aria-pressed', 'false');
    b.setAttribute('aria-keyshortcuts', String(i + 1));
    holdButton(b, (on) => punch(i, on));
    box.appendChild(b);
  });
  holdButton($('macro'), (on) => { ui.macro = on; cmd(K.C_MACRO, 0, 0, on ? 1 : 0); });
  document.querySelectorAll('button.loop').forEach((b) => holdButton(b, (on) => cmd(K.C_LOOP, ui.trk, on ? Number(b.dataset.n) : 0, 0)));
  $('snap').addEventListener('click', () => { cmd(K.C_SNAP, 0, 0, 0); say('Snapshot gespeichert.', 'ok'); });
  $('recall').addEventListener('click', () => cmd(K.C_RECALL, 0, 0, 0));
  for (let i = 0; i < K.TB_NSCENE; i++) {
    const b = document.createElement('button');
    b.className = 'tog scene';
    b.textContent = String(i + 1);
    b.setAttribute('aria-pressed', 'false');
    b.title = `Szene ${i + 1}: Klick ruft sie ab (RECALL Q), Umschalt+Klick speichert den Klang jetzt`;
    b.addEventListener('click', (ev) => {
      if (ev.shiftKey) { cmd(K.C_SCENE_STORE, 0, i, 0); say(`Szene ${i + 1} gespeichert.`, 'ok'); return; }
      if (!(ui.scenes & (1 << i))) { say(`Szene ${i + 1} ist leer: Umschalt+Klick speichert sie.`); return; }
      cmd(K.C_UNDO_MARK, 0, 0, 0);
      cmd(K.C_SCENE_RECALL, 0, i, 0);
      setTimeout(() => request({ type: 'dump' }).then((d) => { ui.dump = d; render(); }), 80);
    });
    $('scenes').appendChild(b);
  }
  $('rpresetApply').addEventListener('click', () => {
    cmd(K.C_UNDO_MARK, 0, 0, 0);
    cmd(K.C_RUMBLE_PRESET, 0, Number($('rpreset').value), 0);
    say(`Rumble-Preset ${RUMBLE_PRESETS[Number($('rpreset').value)]} geladen (Undo holt den alten Klang zurück).`, 'ok');
    setTimeout(() => request({ type: 'dump' }).then((d) => { ui.dump = d; render(); }), 80);
  });
  for (let i = 0; i < 16; i++) {
    const b = document.createElement('button');
    b.className = 'tog pat';
    b.textContent = String(i + 1);
    b.setAttribute('aria-pressed', String(i === 0));
    b.title = `Pattern ${i + 1} (Umschalt: das laufende hierher kopieren)`;
    b.addEventListener('click', (ev) => {
      if (ev.shiftKey) { cmd(K.C_PAT_COPY, 0, i, 0); say(`Laufendes Pattern nach ${i + 1} kopiert.`, 'ok'); }
      else cmd(K.C_PATTERN, 0, i, 0);
    });
    $('pats').appendChild(b);
  }
  const clearOp = (id, op, a, b, msg) => $(id).addEventListener('click', () => {
    cmd(K.C_UNDO_MARK, 0, 0, 0); cmd(op, a(), b(), 0); say(msg(), 'ok'); // (the dump after the commands shows it)
  });
  clearOp('patInit', K.C_PAT_INIT, () => 0, () => K.TB_PAT_NOW, () => 'Pattern wie neu (Undo holt es zurück).');
  clearOp('trkClear', K.C_TRK_CLEAR, () => ui.trk, () => K.TC_STEPS, () => `Spur ${ui.trk + 1} geleert (Undo holt sie zurück).`);
  clearOp('trkLocks', K.C_TRK_CLEAR, () => ui.trk, () => K.TC_LOCKS, () => `Locks der Spur ${ui.trk + 1} gelöscht.`);
  clearOp('trkInit', K.C_TRK_INIT, () => ui.trk, () => 0, () => `Klang der Spur ${ui.trk + 1} zurückgesetzt.`);
  clearOp('patClear', K.C_PAT_CLEAR, () => 0, () => K.TB_PAT_NOW, () => 'Pattern geleert (Undo holt es zurück).');
  $('undo').addEventListener('click', () => { cmd(K.C_UNDO, 0, 0, 0); setTimeout(() => request({ type: 'dump' }).then((d) => { ui.dump = d; render(); }), 80); });
  const k = $('perfKnobs');
  [K.PI_THROW_T, K.PI_BAND_T, K.PI_REPEAT_T, K.PI_REPEAT_DIV, K.PI_SLICE_Q, K.PI_REPEAT_Q, K.PI_REL_Q, K.FILL_SHAPE, K.SN_Q, K.PAT_Q]
    .forEach((id) => pDrawers.push(choice(k, id, P[id].label)));
  pDrawers.push(choice(k, K.G_MORPH_TO, P[K.G_MORPH_TO].label));
  [K.PI_THROW_AMT, K.FILL_SEND, K.MACRO_DEPTH].forEach((id) => pDrawers.push(globalKnob(k, id)));
  const f = $('fxKnobs');
  pDrawers.push(choice(f, K.FX_SYNC, 'FX SYNC'));
  [K.FX_TIME, K.FX_FB, K.FX_LP, K.FX_HP, K.FX_LEVEL].forEach((id) => pDrawers.push(globalKnob(f, id)));
  const mk = $('masterKnobs');
  pDrawers.push(choice(mk, K.MS_FINISH, 'FINISH'));
  [K.MS_FLT, K.MS_RES, K.MS_LOW, K.MS_HIGH, K.MS_DRIVE, K.MS_GLUE, K.G_MASTER, K.G_SWING, K.G_LIFE, K.G_MORPH].forEach((id) => pDrawers.push(globalKnob(mk, id)));
  [[K.AC1_T, K.AC1_A], [K.AC2_T, K.AC2_A], [K.AC3_T, K.AC3_A]].forEach(([t, a]) => { pDrawers.push(choice(f, t, P[t].label)); pDrawers.push(globalKnob(f, a)); });
}
// a momentary button: pointer (mouse, touch) held, released on up, cancel or a lost capture
function holdButton(b, set) {
  let on = false;
  const go = (v) => { if (on === v) return; on = v; set(v); };
  b.addEventListener('pointerdown', (e) => { b.setPointerCapture(e.pointerId); go(true); e.preventDefault(); });
  ['pointerup', 'pointercancel', 'lostpointercapture'].forEach((ev) => b.addEventListener(ev, () => go(false)));
  b.addEventListener('keydown', (e) => { if ((e.key === 'Enter' || e.key === ' ') && !e.repeat) { go(true); e.preventDefault(); e.stopPropagation(); } });
  b.addEventListener('keyup', (e) => { if (e.key === 'Enter' || e.key === ' ') { go(false); e.preventDefault(); e.stopPropagation(); } });
  b.addEventListener('click', (e) => e.preventDefault());
  b.release = () => go(false);
}
const held = new Set();
function punch(i, on) {
  if (on) held.add(i); else held.delete(i);
  cmd(K.C_PUNCH, i, 0, on ? 1 : 0);
}
// stop, a lost focus, a hidden page: every held punch-in, the fill, the macro and the loops let go
function punchKeys() { /* the state messages show the bank (30 per second) */ }
function releaseAll() {
  held.clear();
  ui.macro = false;
  document.querySelectorAll('#punches button, #macro, button.loop, #fill').forEach((b) => b.release && b.release());
  if (node) cmd(K.C_PERF_CLEAR, 0, 0, 0);
}

// the Rumble as on the FM-1: one page of eight, SPACE for the room and the repeats; the rest behind EXPERT
const RTABS = {
  MACHINE: [['c', K.R_MACH], ['k', K.R_MA], ['k', K.R_MB], ['k', K.R_TUNE], ['k', K.R_RO_WAVE], ['k', K.R_RO_SUB], ['k', K.R_RS_DETUNE],
    ['k', K.R_TP_FLUT], ['k', K.R_SM_REV]],
  SPACE: [['c', K.R_ROUTE], ['c', K.R_DSYNC], ['k', K.R_FB], ['k', K.R_WIDTH], ['k', K.R_HP], ['k', K.R_RES], ['k', K.R_GHOST],
    ['k', K.R_IN_DRIVE], ['c', K.R_HALL], ['c', K.R_PSYNC], ['k', K.R_PREDELAY], ['k', K.R_DAMP]],
  EXPERT: [['c', K.R_TAP], ['c', K.R_TAP_POST], ['k', K.R_DTIME], ['k', K.R_FBLP], ['c', K.R_IN_TYPE],
    ['k', K.R_IN_TRIM], ['c', K.R_FB_TYPE], ['k', K.R_FB_DRIVE], ['k', K.R_FB_TRIM], ['c', K.R_RET_TYPE], ['k', K.R_RET_TRIM],
    ['k', K.R_POSTLP]],
};
const rDrawers = [];
function buildRumble() {
  const main = $('rumbleMain');
  main.innerHTML = '';
  rDrawers.length = 0;
  rDrawers.push(knob(main, { id: K.TP_SEND, label: 'SEND', machine: () => (tr(0) ? tr(0).machine : 1), get: () => (tr(0) ? tr(0).p[K.TP_SEND] : 0),
    set: (v) => { const s = lockTarget(); if (s >= 0 && ui.trk === 0) lock(0, s, K.TP_SEND, v); else setParam(0, K.TP_SEND, v); }, lockable: true,
    getLock: () => (lockTarget() >= 0 && ui.trk === 0 ? lockOf(0, lockTarget(), K.TP_SEND) : undefined) }));
  [K.R_DECAY, K.R_LP, K.R_LEVEL, K.SH_DEPTH, K.SH_LEN, K.R_RET_DRIVE, K.R_SIZE].forEach((id) => rDrawers.push(globalKnob(main, id)));
  const rp = $('rpreset');
  if (!rp.options.length) RUMBLE_PRESETS.forEach((n, i) => { const o = document.createElement('option'); o.value = i; o.textContent = n; rp.appendChild(o); });
  const tabs = $('rtabs');
  tabs.innerHTML = '';
  for (const name of Object.keys(RTABS)) {
    const b = document.createElement('button');
    b.textContent = name;
    b.setAttribute('role', 'tab');
    b.addEventListener('click', () => { ui.rtab = name; buildDetail(); });
    tabs.appendChild(b);
  }
  buildDetail();
}
function buildDetail() {
  const d = $('rumbleDetail');
  d.innerHTML = '';
  [...$('rtabs').children].forEach((b) => b.setAttribute('aria-selected', String(b.textContent === ui.rtab)));
  const list = RTABS[ui.rtab];
  if (ui.rtab === 'MACHINE') { // the machine's own: its names for A, B, TUNE; what it does not use hidden
    const m = Math.round(g(K.R_MACH));
    const own = { [K.R_RO_WAVE]: 1, [K.R_RO_SUB]: 1, [K.R_RS_DETUNE]: 2, [K.R_TP_FLUT]: 3, [K.R_SM_REV]: 4 };
    const ab = [K.R_MA, K.R_MB, K.R_TUNE];
    d.drawers = list.filter(([, id]) => (id in own ? own[id] === m : !ab.includes(id) || xs(X.tb_w_rmlabel(m, ab.indexOf(id))) !== '-'))
      .map(([kind, id]) => (kind === 'c' ? choice(d, id, P[id].label)
        : globalKnob(d, id, ab.includes(id) ? xs(X.tb_w_rmlabel(m, ab.indexOf(id))) : P[id].label)));
    d.mach = m;
    d.drawers.forEach((x) => x.draw());
    return;
  }
  d.drawers = list.map(([kind, id]) => (kind === 'c' ? choice(d, id, P[id].label) : globalKnob(d, id)));
  d.drawers.forEach((x) => x.draw());
}
const shDrawers = [];
function buildShaper() {
  const k = $('shaperKnobs');
  k.innerHTML = '';
  [K.SH_MODE, K.SH_RATCH, K.SH_LOOP, K.SH_QUANT, K.SH_LSYNC].forEach((id) => shDrawers.push(choice(k, id, P[id].label)));
  [K.SH_LEN, K.SH_DEPTH, K.SH_SHIFT, K.SH_SPLIT, K.SH_HIDEPTH].forEach((id) => shDrawers.push(globalKnob(k, id)));
  const ps = $('preset');
  SHAPER_PRESETS.forEach((n, i) => { const o = document.createElement('option'); o.value = i; o.textContent = n; ps.appendChild(o); });
}

// ------------------------------------------------------------------------------------------ grid --
function buildGrid() {
  const grid = $('grid');
  grid.innerHTML = '';
  for (let i = 0; i < 16; i++) {
    const b = document.createElement('button');
    b.className = 'step';
    b.dataset.i = i;
    let timer = 0, long = false;
    b.addEventListener('pointerdown', () => { long = false; timer = setTimeout(() => { long = true; selectStep(ui.page * 16 + i); }, 450); });
    const clear = () => clearTimeout(timer);
    b.addEventListener('pointerup', clear);
    b.addEventListener('pointercancel', clear);
    b.addEventListener('pointerleave', clear);
    b.addEventListener('contextmenu', (e) => { e.preventDefault(); selectStep(ui.page * 16 + i); });
    b.addEventListener('click', (e) => {
      if (long) return;
      const s = ui.page * 16 + i;
      if (s >= tr(ui.trk).len) return;
      if ($('selMode').checked || e.shiftKey || e.altKey) { selectStep(s); return; }
      cmd(K.C_STEP, ui.trk, s | (K.SFLD_TRIG << 8), tr(ui.trk).steps[s].trig ? 0 : 1);
    });
    b.addEventListener('keydown', (e) => {
      const s = ui.page * 16 + i;
      if (e.key === 'e' || e.key === 'E') { selectStep(s); e.preventDefault(); e.stopPropagation(); }
    });
    grid.appendChild(b);
  }
}
function selectStep(s) { ui.step = s; $('lockMode').checked = true; render(); }

// --------------------------------------------------------------------------------------- curve --
let SVGW = 400; const SVGH = 160;
let drag = -1;
function curvePts() { return ui.dump ? ui.dump.curves[ui.editCurve] : []; }
function drawCurve() {
  const svg = $('curve'), pts = curvePts();
  SVGW = Math.max(200, Math.round(svg.clientWidth * SVGH / Math.max(1, svg.clientHeight))); // 1:1 units: round points
  svg.setAttribute('viewBox', `0 0 ${SVGW} ${SVGH}`);
  const px = (t) => 8 + t * (SVGW - 16), py = (l) => 8 + (1 - l) * (SVGH - 16);
  let d = '';
  const N = 200;
  for (let i = 0; i <= N; i++) {
    const u = i / N;
    d += (i ? 'L' : 'M') + px(u).toFixed(1) + ' ' + py(evalCurve(pts, u)).toFixed(1);
  }
  let html = `<rect class="bg" x="0" y="0" width="${SVGW}" height="${SVGH}"/>`;
  for (let i = 1; i < 4; i++) html += `<line class="gridl" x1="${px(i / 4)}" x2="${px(i / 4)}" y1="0" y2="${SVGH}"/>`;
  html += `<path class="curve" d="${d}"/>`;
  pts.forEach((p, i) => { html += `<circle class="pt${i === ui.pt ? ' sel' : ''}" data-i="${i}" cx="${px(p.t)}" cy="${py(p.l)}" r="7" tabindex="0" role="button" aria-label="Punkt ${i + 1}: Zeit ${(p.t * 100).toFixed(0)} %, Pegel ${(p.l * 100).toFixed(0)} %"/>`; });
  if (ui.st && g(K.SH_MODE) > 0) html += `<rect class="gain" x="${SVGW - 6}" y="${py(ui.st.shGain)}" width="6" height="${SVGH - py(ui.st.shGain)}"/>`;
  svg.innerHTML = html;
  const p = pts[ui.pt];
  $('ptInfo').textContent = p ? `Punkt ${ui.pt + 1}/${pts.length}: t ${(p.t * 100).toFixed(1)} %, Pegel ${(p.l * 100).toFixed(0)} %` : `Punkt – (${pts.length}/8)`;
  if (p) $('ptSeg').value = String(p.seg);
  $('editA').setAttribute('aria-pressed', String(ui.editCurve === 0));
  $('editB').setAttribute('aria-pressed', String(ui.editCurve === 1));
}
// the same rule as tb_curve_eval (the editor's drawing only; the sound comes from the engine)
function evalCurve(pts, u) {
  if (!pts.length) return 1;
  if (u <= pts[0].t) return pts[0].l;
  for (let i = 1; i < pts.length; i++) {
    const a = pts[i - 1], b = pts[i];
    if (u < b.t) {
      const span = b.t - a.t;
      if (span <= 1e-6 || b.seg === 2) return a.l;
      let x = (u - a.t) / span;
      if (b.seg === 1) x = x * x * (3 - 2 * x);
      return a.l + (b.l - a.l) * x;
    }
  }
  return pts[pts.length - 1].l;
}
function svgPoint(e) {
  const r = $('curve').getBoundingClientRect();
  const t = Math.max(0, Math.min(1, ((e.clientX - r.left) / r.width * SVGW - 8) / (SVGW - 16)));
  const l = Math.max(0, Math.min(1, 1 - ((e.clientY - r.top) / r.height * SVGH - 8) / (SVGH - 16)));
  return { t, l };
}
// the engine sorts the points by time after every field written (stable): the time goes first, then the level and
// the segment go to where the point landed; the page's copy is sorted the same way. Returns the point's new index.
function setPoint(i, t, l, seg) {
  const c = ui.editCurve, pts = curvePts();
  let j = 0;
  pts.forEach((q, k) => { if (k !== i && (k < i ? q.t <= t : q.t < t)) j++; });
  cmd(K.C_CURVE_PT, c, i | (0 << 8), t);
  cmd(K.C_CURVE_PT, c, j | (1 << 8), l);
  if (seg !== undefined) cmd(K.C_CURVE_PT, c, j | (2 << 8), seg);
  const p = i < pts.length ? pts.splice(i, 1)[0] : { t, l, seg: seg || 0 };
  p.t = t; p.l = l; if (seg !== undefined) p.seg = seg;
  pts.splice(j, 0, p);
  return j;
}
function bindCurve() {
  const svg = $('curve');
  svg.addEventListener('pointerdown', (e) => {
    const pts = curvePts();
    const tgt = e.target.closest('circle');
    svg.setPointerCapture(e.pointerId);
    if (tgt) { drag = ui.pt = Number(tgt.dataset.i); }
    else if (pts.length < 8) {
      const p = svgPoint(e);
      drag = ui.pt = setPoint(pts.length, p.t, p.l, 0);
    }
    drawCurve();
    e.preventDefault();
  });
  svg.addEventListener('pointermove', (e) => {
    if (drag < 0 || !svg.hasPointerCapture(e.pointerId)) return;
    const p = svgPoint(e);
    drag = ui.pt = setPoint(drag, p.t, p.l);
    drawCurve();
  });
  const up = (e) => { drag = -1; if (svg.hasPointerCapture(e.pointerId)) svg.releasePointerCapture(e.pointerId); };
  svg.addEventListener('pointerup', up);
  svg.addEventListener('pointercancel', up);
  svg.addEventListener('keydown', (e) => {
    const pts = curvePts();
    const t = e.target.closest('circle');
    if (t) ui.pt = Number(t.dataset.i);
    const p = pts[ui.pt];
    if (!p) return;
    const d = e.shiftKey ? 0.05 : 0.01;
    const mv = { ArrowLeft: [-d, 0], ArrowRight: [d, 0], ArrowUp: [0, d], ArrowDown: [0, -d] }[e.key];
    if (mv) { ui.pt = setPoint(ui.pt, Math.max(0, Math.min(1, p.t + mv[0])), Math.max(0, Math.min(1, p.l + mv[1]))); drawCurve(); e.preventDefault(); e.stopPropagation(); }
    else if (e.key === 'Delete' || e.key === 'Backspace') { deletePoint(); e.preventDefault(); }
  });
  $('ptSeg').addEventListener('change', () => { const p = curvePts()[ui.pt]; if (p) ui.pt = setPoint(ui.pt, p.t, p.l, Number($('ptSeg').value)); });
  $('ptDel').addEventListener('click', deletePoint);
  $('editA').addEventListener('click', () => { ui.editCurve = 0; ui.pt = -1; drawCurve(); });
  $('editB').addEventListener('click', () => { ui.editCurve = 1; ui.pt = -1; drawCurve(); });
  $('presetApply').addEventListener('click', () => { cmd(K.C_CURVE_PRESET, ui.editCurve, Number($('preset').value), Number($('presetAmt').value)); ui.pt = -1; });
}
function deletePoint() {
  const pts = curvePts().slice();
  if (ui.pt < 0 || pts.length <= 1) return;
  pts.splice(ui.pt, 1);
  // the points after it move down one: each still in order, so the engine's sort moves nothing
  pts.forEach((p, i) => {
    cmd(K.C_CURVE_PT, ui.editCurve, i | (0 << 8), p.t);
    cmd(K.C_CURVE_PT, ui.editCurve, i | (1 << 8), p.l);
    cmd(K.C_CURVE_PT, ui.editCurve, i | (2 << 8), p.seg);
  });
  cmd(K.C_CURVE_N, ui.editCurve, pts.length, 0);
  curvePts().splice(ui.pt, 1);
  ui.pt = -1;
  drawCurve();
}

// ------------------------------------------------------------------------------------------ render --
function noteName(n) { return ['C', 'C#', 'D', 'D#', 'E', 'F', 'F#', 'G', 'G#', 'A', 'A#', 'B'][n % 12] + (Math.floor(n / 12) - 1); }
function render() {
  const d = tr(ui.trk);
  if (!d) return;
  // tracks
  [...$('tracklist').querySelectorAll('.trk')].forEach((row, t) => {
    row.querySelector('.sel').setAttribute('aria-pressed', String(t === ui.trk));
    row.querySelector('.mute').setAttribute('aria-pressed', String(!!tr(t).mute));
  });
  $('seqTitle').textContent = trackLabel(ui.trk);
  $('len').value = d.len;
  $('reset').value = d.reset;
  $('pswitch').checked = !!(d.flags & K.TF_RESET_ON_SWITCH);
  $('tspeed').value = String((d.flags & K.TF_SPEED) >> K.TF_SPEED_SHIFT);
  if (ui.trk !== 1) {
    if ($('machine').value !== String(d.machine) || ui.builtFor !== `${ui.trk}:${d.machine}`) { ui.builtFor = `${ui.trk}:${d.machine}`; buildMachine(); }
    $('machine').value = String(d.machine);
  }
  [...$('tracklist').querySelectorAll('.trk')].forEach((row, t) => { row.querySelector('.sel').textContent = trackLabel(t); });
  const tonal = d.machine && (machines[d.machine].kind === K.MK_BASS || machines[d.machine].kind === K.MK_SYNTH || d.machine === K.M_HATS);
  $('sNoteL').hidden = !tonal;
  // pages
  const npg = Math.ceil(d.len / 16);
  if (ui.page >= npg) ui.page = 0;
  const pg = $('pages');
  pg.innerHTML = '';
  if (npg > 1) for (let i = 0; i < npg; i++) {
    const b = document.createElement('button');
    b.textContent = `${i * 16 + 1}–${Math.min(d.len, i * 16 + 16)}`;
    b.setAttribute('aria-pressed', String(i === ui.page));
    b.addEventListener('click', () => { ui.page = i; render(); });
    pg.appendChild(b);
  }
  [...$('grid').children].forEach((b, i) => {
    const s = ui.page * 16 + i, st = d.steps[s], on = s < d.len;
    b.disabled = !on;
    b.classList.toggle('on', on && !!st.trig);
    b.classList.toggle('acc', on && !!st.acc);
    b.classList.toggle('lk', on && st.locks.length > 0);
    b.classList.toggle('sel', s === ui.step);
    b.classList.toggle('beat', i % 4 === 0);
    const extra = (st.rat > 1 ? `×${st.rat}` : '') + (st.micro ? (st.micro > 0 ? '›' : '‹') : '') + (st.cond ? '?' : '');
    b.textContent = `${s + 1}${extra ? ' ' + extra : ''}`;
    b.setAttribute('aria-label', `Step ${s + 1}${st.trig ? ', Trig' : ''}${st.acc ? ', Accent' : ''}${st.locks.length ? `, ${st.locks.length} Locks` : ''}`);
    b.setAttribute('aria-pressed', String(!!st.trig));
  });
  // step editor
  const se = $('stepedit');
  se.hidden = ui.step < 0;
  if (ui.step >= 0) {
    const st = d.steps[ui.step];
    $('stepTitle').textContent = `Step ${ui.step + 1}`;
    $('sTrig').checked = !!st.trig;
    $('sAcc').checked = !!st.acc;
    $('sMicro').value = st.micro;
    $('sMicroV').textContent = `${st.micro > 0 ? '+' : ''}${st.micro} %`;
    $('sRat').value = st.rat;
    $('sCond').value = st.cond === 4 ? 'p' + (st.condN || 8) : st.cond;
    $('sCondNK').hidden = st.cond !== 3;
    $('sCondN').value = st.condN || 2;
    $('sCondK').value = st.condK || 1;
    $('sNote').value = st.note;
    $('sNoteV').textContent = noteName(st.note) + (d.machine === K.M_HATS ? (st.note === 46 ? ' (offen)' : ' (geschlossen, 46 = offen)') : '');
    $('sGate').value = st.gate;
    $('sSlide').checked = !!st.slide;
    $('sLtrig').checked = !!st.ltrig;
    const ll = $('lockList');
    ll.innerHTML = st.locks.length ? '' : '<span class="hint">keine Locks – im Lock-Modus einen Regler bewegen (max. 4)</span>';
    st.locks.forEach((l) => {
      const c = document.createElement('span');
      c.className = 'lockchip';
      c.textContent = `${P[l.id] ? (l.id >= K.TP_M0 && l.id <= K.TP_M0 + 7 ? machines[d.machine].labels[l.id - K.TP_M0] : P[l.id].label) : l.id}: ${text(l.id, l.v, d.machine)} `;
      const x = document.createElement('button');
      x.textContent = '✕';
      x.setAttribute('aria-label', 'Lock entfernen');
      x.addEventListener('click', () => lock(ui.trk, ui.step, l.id, NaN));
      c.appendChild(x);
      ll.appendChild(c);
    });
  }
  drawers.forEach((k) => k.draw());
  pDrawers.forEach((k) => k.draw());
  rDrawers.forEach((k) => k.draw());
  shDrawers.forEach((k) => k.draw());
  if (ui.rtab === 'MACHINE' && $('rumbleDetail').mach !== Math.round(g(K.R_MACH))) buildDetail(); // another machine: its controls
  ($('rumbleDetail').drawers || []).forEach((k) => k.draw());
  // rumble toggles
  const tg = (id, on) => $(id).setAttribute('aria-pressed', String(!!on));
  tg('sendcut', g(K.R_SENDCUT) > 0.5);
  tg('retmute', g(K.R_MUTE) > 0.5);
  tg('freeze', g(K.R_FREEZE) > 0.5);
  const ab = ui.st ? ui.st.ab : g(K.SH_AB);
  $('abBtn').textContent = `Shape ${ab ? 'B' : 'A'}`;
  tg('abBtn', ab);
  if (document.activeElement !== $('tempo')) $('tempo').value = g(K.G_TEMPO);
  drawCurve();
}

function status() {
  const s = ui.st;
  if (!s) return;
  const st = s.step;
  $('pos').textContent = s.playing ? `${Math.floor(st / 16) + 1}.${Math.floor(st / 4) % 4 + 1}.${st % 4 + 1}` : 'Stop';
  $('play').textContent = s.playing ? 'Stop' : 'Play';
  $('play').setAttribute('aria-pressed', String(!!s.playing));
  // playhead
  const d = tr(ui.trk);
  if (d) [...$('grid').children].forEach((b, i) => b.classList.toggle('ph', s.playing && ui.page * 16 + i === s.pos[ui.trk]));
  // pending quantized actions
  const p = [];
  s.pend.forEach((v, t) => { if (v) p.push(`${trackLabel(t)} ${v === 2 ? 'Mute' : 'Unmute'}`); });
  if (s.abPend) p.push(`Shape ${s.abPend === 2 ? 'B' : 'A'}`);
  if (s.loadPend) p.push('Projekt-Wechsel');
  if (s.recallPend) p.push('Recall');
  if (s.patPend) p.push(`Pattern ${s.patPend}`);
  if (s.scenes >> 8) p.push(`Szene ${s.scenes >> 8}`);
  s.piPend.forEach((v, i) => { if (v) p.push(`${PUNCH[i][0]} ${v === 1 ? 'an' : 'aus'}`); });
  // the punch-in bank, the macro, loops, snapshot, pattern
  [...$('punches').children].forEach((b, i) => { b.setAttribute('aria-pressed', String(!!s.pi[i])); b.classList.toggle('pend', !!s.piPend[i]); });
  $('macro').setAttribute('aria-pressed', String(s.macro > 0.01));
  document.querySelectorAll('button.loop').forEach((b) => b.setAttribute('aria-pressed', String(s.loop[ui.trk] === Number(b.dataset.n))));
  $('recall').disabled = !s.snap;
  ui.scenes = s.scenes & 0xff;
  [...$('scenes').querySelectorAll('button.scene')].forEach((b, i) => {
    b.setAttribute('aria-pressed', String(!!(s.scenes >> i & 1)));
    b.classList.toggle('pend', (s.scenes >> 8) === i + 1);
  });
  if (ui.wasScene && !(s.scenes >> 8)) request({ type: 'dump' }).then((d) => { ui.dump = d; render(); });
  ui.wasScene = s.scenes >> 8;
  [...$('pats').querySelectorAll('button.pat')].forEach((b, i) => {
    b.setAttribute('aria-pressed', String(s.pat === i));
    b.classList.toggle('pend', s.patPend === i + 1);
    b.classList.toggle('used', !!(s.patUsed >> i & 1));
  });
  if (ui.lastPat !== undefined && ui.lastPat !== s.pat) request({ type: 'dump' }).then((d) => { ui.dump = d; render(); });
  ui.lastPat = s.pat;
  if (ui.wasRecall && !s.recallPend) request({ type: 'dump' }).then((d) => { ui.dump = d; render(); });
  ui.wasRecall = s.recallPend;
  if (ui.wasLoad && !s.loadPend) request({ type: 'dump' }).then((d) => { ui.dump = d; render(); }); // a load landed on the one
  ui.wasLoad = s.loadPend;
  $('pending').textContent = p.length ? 'wartet: ' + p.join(' · ') : 'keine wartenden Aktionen';
  [...$('tracklist').querySelectorAll('.trk')].forEach((row, t) => {
    row.querySelector('.pend').textContent = s.pend[t] ? '⏱' : '';
    row.querySelector('.mute').setAttribute('aria-pressed', String(!!s.mute[t]));
    row.querySelector('.meter-bar').style.setProperty('--v', Math.min(1, (t === 1 ? s.rOut : s.meter[t]) * 2).toFixed(3));
  });
  const bar = (id, v) => { $(id).style.setProperty('--v', Math.min(1, v).toFixed(3)); };
  bar('mIn', s.rIn); bar('mOut', s.rOut * 2); bar('mSh', s.shGain); bar('pk', Math.max(s.peak[0], s.peak[1]));
  $('nan').textContent = s.nan ? `NaN: ${s.nan}` : '';
  if (s.log.length) {
    const names = { 1: 'TRIG', 2: 'STEP', 3: 'LOAD', 4: 'PLAY', 5: 'STOP', 6: 'MUTE', 7: 'A/B', 8: 'PUNCH', 9: 'RECALL', 10: 'PATTERN', 11: 'SNAP', 12: 'LOOP' };
    const pre = $('log');
    const lines = s.log.map((l) => `${String(l[0]).padStart(9)}  g${String(l[1]).padStart(4)}  ${names[l[2]] || l[2]} ${l[2] === 8 ? PUNCH[l[3]][0] + (l[4] ? ' an' : ' aus') : (TRACK_NAMES[l[3]] || '')} s${l[4] + 1}${l[5] ? ' r' + l[5] : ''}`);
    pre.textContent = (pre.textContent.split('\n').slice(-40).concat(lines)).join('\n');
  }
  $('abBtn').textContent = `Shape ${s.ab ? 'B' : 'A'}`;
  if (g(K.SH_MODE) > 0) drawCurveGain();
}
function drawCurveGain() {
  const r = $('curve').querySelector('rect.gain');
  if (r && ui.st) { const y = 8 + (1 - ui.st.shGain) * (SVGH - 16); r.setAttribute('y', y); r.setAttribute('height', SVGH - y); }
  else if (ui.st) drawCurve();
}

// -------------------------------------------------------------------------------------------- MIDI --
async function enableMidi() {
  if (!navigator.requestMIDIAccess) { say('Web MIDI ist in diesem Browser nicht verfügbar. Audio und Sequencer laufen ohne.', 'warn'); return; }
  try {
    const acc = await navigator.requestMIDIAccess();
    const bind = () => acc.inputs.forEach((i) => { i.onmidimessage = onMidi; });
    bind();
    acc.onstatechange = bind;
    say(`MIDI an: ${acc.inputs.size} Eingang/Eingänge. Note 36 = Kick, 37 = Rumble-Spur; Start/Stop folgen.`, 'ok');
    $('midi').setAttribute('aria-pressed', 'true');
  } catch (e) { say('MIDI verweigert: ' + e.message + ' – alles andere läuft weiter.', 'warn'); }
}
function onMidi(e) {
  const [st, d1, d2] = e.data;
  const hi = st & 0xf0;
  // as the FM-1: notes 36..43 (any channel) play tracks 1..8, velocity > 100 an accent, note-off closes the gate
  if (hi === 0x90 && d2 > 0 && d1 >= 36 && d1 <= 43) cmd(K.C_NOTE_ON, d1 - 36, 36, d2 > 100 ? 1 : 0);
  else if ((hi === 0x80 || (hi === 0x90 && d2 === 0)) && d1 >= 36 && d1 <= 43) cmd(K.C_NOTE_OFF, d1 - 36, 36, 0);
  else if (st === 0xfa) cmd(K.C_PLAY, 0, 0, 0);
  else if (st === 0xfc) cmd(K.C_STOP, 0, 0, 0);
}

// ------------------------------------------------------------------------------------------- wire --
function toggleGlobal(id) { setParam(0, id, g(id) > 0.5 ? 0 : 1); }
function wire() {
  $('audio').addEventListener('click', startAudio);
  $('play').addEventListener('click', () => { if (ui.st && ui.st.playing) releaseAll(); cmd(ui.st && ui.st.playing ? K.C_STOP : K.C_PLAY, 0, 0, 0); });
  $('tempo').addEventListener('change', () => setParam(0, K.G_TEMPO, Number($('tempo').value)));
  const fillOn = (v) => { if (ui.fill === v) return; ui.fill = v; cmd(K.C_FILL, 0, 0, v ? 1 : 0); $('fill').setAttribute('aria-pressed', String(v)); };
  $('fill').addEventListener('pointerdown', (e) => { $('fill').setPointerCapture(e.pointerId); fillOn(true); });
  ['pointerup', 'pointercancel', 'lostpointercapture'].forEach((ev) => $('fill').addEventListener(ev, () => fillOn(false)));
  $('sendcut').addEventListener('click', () => toggleGlobal(K.R_SENDCUT));
  $('retmute').addEventListener('click', () => toggleGlobal(K.R_MUTE));
  $('freeze').addEventListener('click', () => toggleGlobal(K.R_FREEZE));
  $('abBtn').addEventListener('click', () => cmd(K.C_AB, 0, ui.st && ui.st.ab ? 0 : 1, 0));
  $('len').addEventListener('change', () => cmd(K.C_LEN, ui.trk, Math.max(1, Math.min(64, $('len').value | 0)), 0));
  $('reset').addEventListener('change', () => cmd(K.C_RESET_BARS, ui.trk, Math.max(0, Math.min(16, $('reset').value | 0)), 0));
  $('machine').addEventListener('change', () => cmd(K.C_MACHINE, ui.trk, Number($('machine').value), 0));
  const sf = (f, v) => cmd(K.C_STEP, ui.trk, ui.step | (f << 8), v);
  $('sTrig').addEventListener('change', () => sf(K.SFLD_TRIG, $('sTrig').checked ? 1 : 0));
  $('sAcc').addEventListener('change', () => sf(K.SFLD_ACCENT, $('sAcc').checked ? 1 : 0));
  $('sMicro').addEventListener('input', () => sf(K.SFLD_MICRO, Number($('sMicro').value)));
  $('sRat').addEventListener('change', () => sf(K.SFLD_RATCHET, Number($('sRat').value)));
  $('sCond').addEventListener('change', () => {
    const v = $('sCond').value;
    if (v[0] === 'p') { sf(K.SFLD_COND, 4); sf(K.SFLD_COND_N, Number(v.slice(1))); } // a chance in sixteenths
    else sf(K.SFLD_COND, Number(v));
  });
  $('sCondN').addEventListener('change', () => sf(K.SFLD_COND_N, Number($('sCondN').value)));
  $('sCondK').addEventListener('change', () => sf(K.SFLD_COND_K, Number($('sCondK').value)));
  $('sClear').addEventListener('click', () => sf(K.SFLD_CLEAR, 0));
  $('sNote').addEventListener('change', () => sf(K.SFLD_NOTE, Number($('sNote').value)));
  $('sGate').addEventListener('change', () => sf(K.SFLD_GATE, Number($('sGate').value)));
  $('sSlide').addEventListener('change', () => sf(K.SFLD_SLIDE, $('sSlide').checked ? 1 : 0));
  const trkFlags = () => ($('pswitch').checked ? K.TF_RESET_ON_SWITCH : 0) | (Number($('tspeed').value) << K.TF_SPEED_SHIFT);
  $('pswitch').addEventListener('change', () => cmd(K.C_TRK_FLAGS, ui.trk, trkFlags(), 0));
  $('tspeed').addEventListener('change', () => cmd(K.C_TRK_FLAGS, ui.trk, trkFlags(), 0));
  $('sLtrig').addEventListener('change', () => sf(K.SFLD_LOCKTRIG, $('sLtrig').checked ? 1 : 0));
  $('euGo').addEventListener('click', () => {
    cmd(K.C_UNDO_MARK, 0, 0, 0);
    cmd(K.C_EUCLID, ui.trk, (Number($('euK').value) & 255) | ((Number($('euR').value) & 63) << 8), 0);
    say(`Euclid ${$('euK').value} auf Spur ${ui.trk + 1}.`, 'ok');
  });
  let acidSeed = 0;
  $('acid').addEventListener('click', () => {
    if (ui.trk < 2) { say('Die 303-Linie gibt es auf den Spuren 3 bis 8.', 'warn'); return; }
    acidSeed = (acidSeed + 7 + Math.floor(Math.random() * 64)) & 1023;
    cmd(K.C_UNDO_MARK, 0, 0, 0);
    cmd(K.C_ACID, ui.trk, acidSeed | (Number($('acidScale').value) << 10), 0.75);
    say(`Spur ${ui.trk + 1}: neue 303-Linie (Undo holt die alte zurück).`, 'ok');
  });
  $('mutate').addEventListener('click', () => { cmd(K.C_UNDO_MARK, 0, 0, 0); cmd(K.C_MUTATE, ui.trk, 30, 0); say(`Spur ${ui.trk + 1} variiert (Undo holt sie zurück).`, 'ok'); });
  $('trkCopy').addEventListener('click', () => { ui.clip = { pat: ui.st ? ui.st.pat : 0, trk: ui.trk }; say(`Spur ${ui.trk + 1} gemerkt.`, 'ok'); });
  $('trkPaste').addEventListener('click', () => {
    if (!ui.clip) { say('Erst eine Spur kopieren.', 'err'); return; }
    cmd(K.C_UNDO_MARK, 0, 0, 0);
    cmd(K.C_TRK_PASTE, ui.trk, (ui.clip.pat << 3) | ui.clip.trk, 0);
    say(`Spur ${ui.clip.trk + 1} auf Spur ${ui.trk + 1} eingefügt (Undo holt sie zurück).`, 'ok');
  });
  $('sClose').addEventListener('click', () => { ui.step = -1; $('lockMode').checked = false; render(); });
  $('lockMode').addEventListener('change', render);
  $('kit').addEventListener('change', () => {
    // live: a kit replaces the whole project, so ask first while it plays
    if (ui.st && ui.st.playing && !confirm('Das laufende Projekt durch dieses Kit ersetzen? (Ungespeicherte Änderungen gehen verloren.)')) return;
    loadKit($('kit').value);
  });
  $('export').addEventListener('click', async () => {
    try { download('technobox-projekt.tbx', new Blob([await exportText()], { type: 'text/plain' })); }
    catch (e) { say('Export fehlgeschlagen: ' + e.message + '.', 'err'); }
  });
  $('import').addEventListener('change', async () => {
    const f = $('import').files[0];
    if (!f) return;
    if (f.size > 1048575) { say(`${f.name}: zu groß (${f.size} B). Nichts geändert.`, 'err'); $('import').value = ''; return; }
    await loadText(await f.text(), f.name);
    $('import').value = '';
  });
  $('save').addEventListener('click', async () => {
    try { localStorage.setItem(LS_KEY, await exportText()); say('Im Browser gespeichert.', 'ok'); }
    catch (e) { say('Speichern im Browser nicht möglich (' + e.message + '). Nichts überschrieben.', 'warn'); }
  });
  $('restore').addEventListener('click', async () => {
    let t = null;
    try { t = localStorage.getItem(LS_KEY); } catch (e) { /* storage blocked */ }
    if (!t) { say('Kein lokal gespeichertes Projekt gefunden.', 'warn'); return; }
    loadText(t, 'lokales Projekt');
  });
  $('wav').addEventListener('click', () => renderWav().catch((e) => say('WAV-Export fehlgeschlagen: ' + e.message, 'err')));
  $('midi').addEventListener('click', enableMidi);
  // keyboard: global shortcuts unless typing in a field
  document.addEventListener('keydown', (e) => {
    const tag = (e.target.tagName || '').toLowerCase();
    if (tag === 'input' || tag === 'select' || tag === 'textarea' || e.metaKey || e.ctrlKey) return;
    if (!node) return;
    const k = e.key;
    if (k === ' ' && tag !== 'button') { $('play').click(); e.preventDefault(); }
    else if (k === 'f' || k === 'F') { if (!e.repeat) fillOn(true); }
    else if (k === 'q' || k === 'Q') toggleGlobal(K.R_SENDCUT);
    else if (k === 'w' || k === 'W') toggleGlobal(K.R_MUTE);
    else if (k === 'e' && tag !== 'button') toggleGlobal(K.R_FREEZE);
    else if (k === 'b' || k === 'B') $('abBtn').click();
    else if (k >= '1' && k <= '6') { if (!e.repeat) { punch(Number(k) - 1, true); punchKeys(); } e.preventDefault(); }
    else if (k === 'm' || k === 'M') { if (!e.repeat) { ui.macro = true; cmd(K.C_MACRO, 0, 0, 1); } }
    else if (k === '[' || k === ']') selectTrack((ui.trk + (k === ']' ? 1 : 7)) % 8);
    else if (k === 'Escape') { ui.step = -1; $('lockMode').checked = false; render(); }
    else if (k === 'ArrowRight' || k === 'ArrowLeft') {
      const len = tr(ui.trk).len;
      ui.step = ((ui.step < 0 ? 0 : ui.step + (k === 'ArrowRight' ? 1 : -1)) + len) % len;
      ui.page = Math.floor(ui.step / 16);
      render();
      e.preventDefault();
    } else if (k === 'Enter' && ui.step >= 0 && tag !== 'button') {
      cmd(K.C_STEP, ui.trk, ui.step | (K.SFLD_TRIG << 8), tr(ui.trk).steps[ui.step].trig ? 0 : 1);
    }
  });
  document.addEventListener('keyup', (e) => {
    // only what a key holds lets go (typing digits into a field sends nothing)
    if ((e.key === 'f' || e.key === 'F') && ui.fill) fillOn(false);
    if (e.key >= '1' && e.key <= '6' && held.has(Number(e.key) - 1)) { punch(Number(e.key) - 1, false); punchKeys(); }
    if ((e.key === 'm' || e.key === 'M') && ui.macro) { ui.macro = false; cmd(K.C_MACRO, 0, 0, 0); }
  });
  // focus lost: momentary actions are released
  window.addEventListener('blur', () => { fillOn(false); releaseAll(); });
  document.addEventListener('visibilitychange', () => { if (document.hidden) { fillOn(false); releaseAll(); } });
}

// ------------------------------------------------------------------------------------------- boot --
async function boot() {
  $('ver').textContent = 'v' + VERSION;
  try {
    const res = await fetch(new URL('technobox.wasm', BASE));
    if (!res.ok) throw new Error('technobox.wasm: ' + res.status);
    wasmBytes = await res.arrayBuffer();
    const { instance } = await WebAssembly.instantiate(wasmBytes, {});
    X = instance.exports;
    X.tb_w_init(48000);
    loadDescriptors();
    loadMachines();
    const kits = await (await fetch(new URL('kits/index.json', BASE))).json();
    kits.forEach((k) => { const o = document.createElement('option'); o.value = 'kits/' + k.file; o.textContent = k.name; $('kit').appendChild(o); });
    // the page's copy before audio runs: the default project from the local instance
    ui.dump = localDump();
  } catch (e) {
    say('Emulator konnte nicht geladen werden: ' + e.message + ' (Seite über einen Webserver öffnen, nicht als file://).', 'err');
    return;
  }
  buildTracks();
  buildGrid();
  buildMachine();
  buildRumble();
  buildShaper();
  buildPerform();
  bindCurve();
  wire();
  render();
  window.technobox = { ui, K, cmd, exportText, loadText, request, get ctx() { return ctx; }, get node() { return node; } }; // for tests
}
function localDump() {
  const g0 = [];
  for (let id = K.TB_G0; id < K.G_END; id++) g0.push(X.tb_w_param(0, id));
  const tracks = [];
  for (let t = 0; t < K.TB_NTRK; t++) {
    const p = []; for (let i = 0; i < K.TP_COUNT; i++) p.push(X.tb_w_param(t, i));
    const steps = []; for (let s = 0; s < 64; s++) steps.push({ trig: 0, acc: 0, slide: 0, note: 36, gate: 50, micro: 0, rat: 1, cond: 0, condN: 0, condK: 0, locks: [] });
    tracks.push({ machine: X.tb_w_machine(t), len: X.tb_w_len(t), reset: 0, flags: 0, p, steps, mute: 0 });
  }
  const curves = [0, 1].map((c) => { const pts = []; for (let i = 0; i < X.tb_w_curve_n(c); i++) pts.push({ t: X.tb_w_curve_t(c, i), l: X.tb_w_curve_l(c, i), seg: X.tb_w_curve_seg(c, i) }); return pts; });
  return { g: g0, tracks, curves, pat: 0 };
}
window.addEventListener('resize', () => { if (ui.dump) drawCurve(); });
boot();
