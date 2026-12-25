// SPDX-License-Identifier: MPL-2.0
// The clip both halves of the mock-up share: its notes, each with a shape of its own (bend and pressure), the pairing of a chord with the next one, undo, and a small synth to hear it
(() => {
const N = 16, NAMES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"], name = (p) => NAMES[p % 12] + (Math.floor(p / 12) - 1), spoken = (p) => name(p).replace("#", " sharp ");
// a: START, semitones off the pitch; i: IN, the part of the note until it is there; o: OUT, the part of the note the way to its END takes; b: END, semitones; next: TO NEXT; c: CURVE -1..1; p, q: pressure at its start and its end
const PLAIN = { a: 0, i: 0.25, o: 0.4, b: 0, next: false, c: 0, p: 0.5, q: 0.5 }, KEYS = Object.keys(PLAIN);
const CHORDS = [[0, [60, 63, 67]], [4, [56, 60, 65]], [8, [58, 65, 70]], [12, [62, 67, 70]]];
const S = { notes: [], play: false, flat: false, carry: true, undo: [], redo: [], def: { ...PLAIN }, bpm: 96 };
let uid = 0, change = () => {};
const chord = (s) => S.notes.filter((n) => n.s === s).sort((x, y) => x.pitch - y.pitch), clamp = (v, a, b) => Math.max(a, Math.min(b, v));
function load(set = {}) {                                           // the four chords; set: step -> the shapes of its notes from the lowest, or one for all
  S.notes = CHORDS.flatMap(([s, ps]) => ps.map((pitch, k) => ({ id: ++uid, s, pitch, len: 4, ...PLAIN, ...(Array.isArray(set[s]) ? set[s][k] : set[s] || {}) })));
  S.undo.length = S.redo.length = 0; S.def = { ...PLAIN }; change();
}
const keep = (what) => { S.undo.push({ what, notes: JSON.stringify(S.notes) }); if (S.undo.length > 99) S.undo.shift(); S.redo.length = 0; };
const back = (from, to) => { const u = from.pop(); if (!u) return null; to.push({ what: u.what, notes: JSON.stringify(S.notes) }); S.notes = JSON.parse(u.notes); change(); return u.what; };

// the next step that has notes, going round; in steps from s (16: itself)
function gap(s) { for (let k = 1; k <= N; k++) if (S.notes.some((n) => n.s === (s + k) % N)) return k; return N; }
// each note of a step and the note of the next chord it goes to: no two cross, and the way they go together is the shortest there is
function pairs(s) {
  const A = chord(s), B = chord((s + gap(s)) % N), n = A.length, m = B.length, out = new Map(); if (!n || !m) return out;
  const best = {}, cost = (i, j) => Math.abs(A[i].pitch - B[j].pitch);
  const go = (i, j) => { if (i === n) return [0]; const k = i + ":" + j; if (best[k]) return best[k]; let r = [1e9]; for (let t = j; t < m; t++) { if (n <= m && m - t < n - i) break; const q = go(i + 1, n <= m ? t + 1 : t), c = cost(i, t) + q[0]; if (c < r[0]) r = [c, t, ...q.slice(1)]; } return (best[k] = r); };
  go(0, 0).slice(1).forEach((t, i) => out.set(A[i].id, B[t]));
  return out;
}
const target = (n) => pairs(n.s).get(n.id), lenOf = (n) => (n.next ? gap(n.s) : Math.min(n.len, 64)), endOf = (n) => (n.next ? target(n).pitch - n.pitch : n.b);
const curve = (u, c) => (c === 0 ? u : c > 0 ? 1 - (1 - u) ** (1 + 4 * c) : u ** (1 - 4 * c));
function bendAt(n, x, come = false) {                               // x: 0..1 of the note; come: another note glided here, so it begins at its pitch
  let v = 0; const e = endOf(n);
  if (!come && n.a && x < n.i) v += n.a * (1 - curve(x / n.i, n.c));
  if (e && x > 1 - n.o) v += e * curve((x - 1 + n.o) / n.o, n.c);
  return v;
}
const pressAt = (n, x) => n.p + (n.q - n.p) * x;

// ---- the sound: two saws and a triangle a voice through a lowpass; pressure opens it
let A = null, timer = 0, step = 0, at = 0, line = [], live = new Set(), due = new Map();
const spq = () => 30 / S.bpm;                                       // a step is an eighth: the clip's rate is 1/2X
function audio() {
  if (A) return A;
  try { if (navigator.audioSession) navigator.audioSession.type = "playback"; } catch { /* not there */ }
  const ctx = new (window.AudioContext || window.webkitAudioContext)(), out = ctx.createGain(), wet = ctx.createDelay(1), fb = ctx.createGain(), wg = ctx.createGain(), cmp = ctx.createDynamicsCompressor();
  out.gain.value = 0.16; wet.delayTime.value = 0.31; fb.gain.value = 0.32; wg.gain.value = 0.28;
  out.connect(cmp); out.connect(wet); wet.connect(fb); fb.connect(wet); wet.connect(wg); wg.connect(cmp); cmp.connect(ctx.destination);
  return (A = { ctx, out });
}
function strike(p, t) {
  const { ctx, out } = audio(), bend = ctx.createConstantSource(), lp = ctx.createBiquadFilter(), env = ctx.createGain(), amp = ctx.createGain(), os = [["sawtooth", -7, 0.5], ["sawtooth", 7, 0.5], ["triangle", 0, 0.7]].map(([type, d, g]) => {
    const o = ctx.createOscillator(), a = ctx.createGain(); o.type = type; o.frequency.value = 440 * 2 ** ((p - 69) / 12); o.detune.value = d; bend.offset.value = 0; bend.connect(o.detune); a.gain.value = g; o.connect(a); a.connect(lp); o.start(t); return o; });
  lp.type = "lowpass"; lp.Q.value = 1.5; lp.connect(amp); amp.connect(env); env.connect(out); bend.start(t);
  env.gain.setValueAtTime(0, t); env.gain.linearRampToValueAtTime(1, t + 0.012); env.gain.setTargetAtTime(0.72, t + 0.02, 0.25);
  const v = { p, bend, lp, amp, env, os, end(q, tail = 0.09) { v.env.gain.cancelScheduledValues(q); v.env.gain.setTargetAtTime(0, q, tail); for (const o of v.os) o.stop(q + 1); v.bend.stop(q + 1); v.os[0].onended = () => live.delete(v); } };
  live.add(v); return v;
}
function sound(n, t, v, come) {                                     // one note from t on: a voice of its own, or the one that glided here
  const d = (S.flat ? n.len : lenOf(n)) * spq(), K = Math.max(8, Math.min(60, Math.round(d / 0.02))), f = S.flat ? { ...n, ...PLAIN } : n, base = (n.pitch - v.p) * 100;
  for (let k = 0; k <= K; k++) {
    const x = k / K, q = t + d * x, pr = pressAt(f, x), how = k ? "linearRampToValueAtTime" : "setValueAtTime";
    v.bend.offset[how](base + 100 * bendAt(f, x, come), q); if (come && !k) continue;      // a voice that glided here: its pressure moves on without a step
    v.lp.frequency[how](380 * 2 ** (pr * 3.9), q); v.amp.gain[how](0.35 + 0.75 * pr, q);
  }
  return t + d;
}
function tick() {
  const { ctx } = A;
  if (at < ctx.currentTime - 0.3) { for (const v of [...live]) v.end(ctx.currentTime); due.clear(); at = ctx.currentTime + 0.05; }      // the page slept: go on from now
  while (at < ctx.currentTime + 0.13) {
    line.push({ step, t: at }); if (line.length > 40) line.shift();
    const come = due.get(step) || new Map(), P = S.flat ? null : pairs(step); due.delete(step);
    for (const n of chord(step)) {
      const q = come.get(n.id); let v = q && q.shift();
      const e = sound(n, at, v || (v = strike(n.pitch, at)), !!q);
      if (n.next && P && P.get(n.id) && S.carry) { const s2 = (step + gap(step)) % N, m = due.get(s2) || new Map(), id = P.get(n.id).id; m.set(id, [...(m.get(id) || []), v]); due.set(s2, m); } else v.end(e);
    }
    for (const q of come.values()) for (const v of q) v.end(at);    // two that glided to one pitch, or to a note since taken away
    step = (step + 1) % N; at += spq();
  }
}
function play(on = !S.play) {
  if (on === S.play) return;
  S.play = on;
  if (on) { const { ctx } = audio(); ctx.resume(); step = 0; at = ctx.currentTime + 0.06; line = []; due.clear(); timer = setInterval(tick, 25); tick(); }
  else { clearInterval(timer); const t = A.ctx.currentTime + 0.01; for (const v of [...live]) { v.env.gain.cancelScheduledValues(t); v.end(t, 0.05); } due.clear(); line = []; }
}
// where it plays now: the step, and how far into it
function now() { if (!S.play || !A) return null; const t = A.ctx.currentTime; let q = null; for (const l of line) if (l.t <= t) q = l; return q ? { s: q.step, f: Math.min(1, (t - q.t) / spq()) } : null; }
// how far into a note of step s the clip is, 0..1, or -1
function into(n) { const q = now(); if (!q) return -1; const d = (q.s - n.s + N) % N + q.f, l = lenOf(n); return d < l ? d / l : -1; }
window.Clip = { S, N, PLAIN, KEYS, CHORDS, name, spoken, chord, clamp, load, keep, undo: () => back(S.undo, S.redo), redo: () => back(S.redo, S.undo), gap, pairs, target, lenOf, endOf, curve, bendAt, pressAt, play, now, into, changed: () => change(), onChange: (f) => (change = f), add: (s, pitch, x = {}) => { const n = { id: ++uid, s, pitch, len: 4, ...S.def, ...x }; S.notes.push(n); return n; }, peek: () => ({ live: live.size, state: A && A.ctx.state }) };
load();
})();
