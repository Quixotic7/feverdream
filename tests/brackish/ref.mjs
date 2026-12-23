// SPDX-License-Identifier: MPL-2.0
// BRACKISH as it was approved, for the engine to be measured against (docs/BRACKISH-SPEC.md 2.1). tank.js, values.js and throw.js
// beside this file are the approved sound and are never edited. Here is the same sound as the engine is to play it: the few places
// where the engine differs from the mockup are in Ref, below, and nowhere else.
//
//   node ref.mjs cases DIR           every case as a text file DIR/<name>.txt, for the engine's own tool to play
//   node ref.mjs check DIR [name]    each case played here and set against DIR/<name>.f32, what that tool wrote: left and right in
//                                    turn, 32-bit floats, 44100 a second, as the instrument gives it, before the track's trim. Exits 1 if any differs
//   node ref.mjs throws FILE         the 1024 sides of the dice and 1024 nudges, a line each: the 33 values
//   node ref.mjs hash FILE           the hash at 4000 places
//   node ref.mjs list                the names of the cases
import { mkdirSync, readFileSync, writeFileSync, existsSync } from "node:fs";
import { join } from "node:path";
import { pathToFileURL } from "node:url";
import * as TANK from "./tank.js";
import { VALUES, DEF, PRESETS, preset, MATERIAL, LIQUID, STONES, CREATURE, NOTES, MOTION, GRID, CLIPS } from "./values.js";
import { hash, throwOf, nudged, SIDES } from "./throw.js";

export const SR = 44100, TICK = 64, KEYS = VALUES.map((q) => q.key);
const NONE = 0.00003;                                   // a tank this quiet is still

// ---- the engine's instrument: the approved one, and what is different in the engine
export const refOf = (Brackish) => class Ref extends Brackish {
  constructor(v, seed = 7, bpm = 104) { super(SR, seed); Object.assign(this.v, v); this.bpm = bpm; this.was = false; this.beats = 0; this.actAt = null; for (const T of this.tanks) this.over(T, null); }
  // a stretch of sound begins: the song's clock at its first frame, whether it runs, the tempo
  clockIs(playing, beats, bpm) {
    const spb = 60 / bpm * SR;
    if (playing && (!this.was || beats < this.beats)) this.begin();       // Play, or Play from the top
    if (!playing && this.was) this.own(false);
    if (playing) { const a = this.now - (TICK - this.at) - beats * spb; if (!this.was || Math.abs(a - this.anchor) > 0.01) this.anchor = a; }      // the grid is the song's. (TICK - at: frames of the tick made last that are not given yet)
    this.playing = this.was = playing; this.beats = beats; this.bpm = bpm;
  }
  // Play: all that is counted begins again, so that a song is the same each time it is played. Silent, it is a new instrument to the bit.
  // Else what still rings, rings on from where it is, and the rest is new
  begin() {
    const rings = (T) => T.held || T.loud >= NONE, silent = !this.tanks.some(rings) && !this.fades.length && ![...this.pings, ...this.songs, ...this.bubs].some((p) => p.on), press = this.press;
    this.own(false); this.actAt = null; this.acted = -1e9; this.loose = 0; if (silent) { this.reset(); for (const T of this.tanks) this.over(T, null); this.press = press; return; }
    this.queue = []; this.later = []; this.offs = []; const t0 = this.now; this.now = 0;
    for (let i = 0; i < 8; i++) {
      const O = this.tanks[i], T = this.fresh(i); this.tanks[i] = T; this.over(T, null); if (!rings(O)) continue;
      for (const k of ["re", "im", "c", "s", "ex", "eg", "pg", "loud", "note", "held", "V", "base", "locked", "vel", "s1", "v1", "s2", "v2", "nz", "nl", "wet", "wg", "ck", "cl", "rng", "dropE", "ed", "wetEar", "fc", "dry", "phi", "lean", "lside", "lift", "up"]) T[k] = O[k]; T.used = O.used - t0;
    }
  }
  act(k, at) {                                          // a chord throws once: by the song's place, not by time gone
    if (!k) return;
    if (!this.playing) { super.act(k, at); return; }
    const gone = this.actAt === null ? 1 : this.beats - this.actAt; if (gone >= 0 && gone < 0.12) return;
    this.actAt = this.beats; const anchor = this.anchor, n = Math.floor(this.beats * 8 + 0.27);
    this.acted = -1e9; this.anchor = 0; super.act(k, n / 8 * 60 / this.bpm * this.sr); this.anchor = anchor; this.acted = -1e9;
  }
  tankFor(note, ghost) {                                // the tank whose own note it is comes first
    const h = this.home.indexOf(note), T = h < 0 ? null : this.tanks[h];
    if (T && (T.note === note ? !(ghost && T.held) : !T.held)) { if (T.note !== note) this.retune(T, note); return T; }
    return super.tankFor(note, ghost);
  }
  noteOn(note, vel, lock = null, x, ghost = false, base) {      // struck at 0.3 and 0.7 in turn, unless the pad said where
    if (x === undefined) { const T = this.tankFor(note, ghost); x = T && T.count & 1 ? 0.7 : 0.3; }
    return super.noteOn(note, vel, lock, x, ghost, base);
  }
  on(pitch, vel, lock, place) {
    const x = place ? place / 100 : undefined, i = pitch & 7, L = lock && Object.keys(lock).length ? lock : null;
    if (pitch >= 24) { this.noteOn(pitch, vel, L, x); return; }
    if (L && L.onhit !== undefined) this.act(L.onhit, this.now);      // the three rows act only by their own step
    if (pitch >= 8 && pitch < 16) this.touch("feed", i, true, vel, x === undefined ? 0.3 + 0.4 * hash(this.seed, i, this.now >> 6, 61) : x);
    else this.touch(pitch < 8 ? "shake" : "drop", i, true, vel, 0.5);
  }
  off(pitch) { if (pitch >= 24) this.noteOff(pitch); else if (pitch < 8) this.touch("shake", pitch, false); else if (pitch >= 16) this.touch("drop", pitch & 7, false); }
  lock(L) { const k = L.onhit || 0; this.act(k, this.now); for (const T of this.tanks) if (T.held) this.over(T, { ...(T.locked ? T.V : {}), ...L }, k ? this.heard() : T.base); }
};
export const Ref = refOf(TANK.Brackish);

// ---- the cases. at: a frame, a multiple of 128; then what happens
const F = (beat, bpm = 104) => Math.round(beat * 60 / bpm * SR / 128) * 128, V = (v) => ({ ...DEF, ...v });
// a phrase that has everything a line of notes can: one struck again while it rings, two together, one held long, a short one
const PHRASE = [[0, 69, 1.5, 112], [1.5, 72, 0.4, 84], [2, 69, 0.8, 100], [2, 76, 0.8, 92], [3, 57, 2.2, 120], [4, 64, 0.4, 70]];
const notes = (list, bpm) => list.flatMap(([b, n, len, vel, lock, place]) => [{ at: F(b, bpm), do: "on", n, vel, lock, place: place || 0 }, { at: F(b + len, bpm), do: "off", n }]);
const RANK = { off: 0, press: 1, set: 2, lock: 3, on: 4 };
const one = (name, v, ev = notes(PHRASE), more = {}) => ({ name, v: V(v), ev: ev.sort((a, b) => a.at - b.at || RANK[a.do] - RANK[b.do]), frames: 128 * 1378, bpm: 104, seed: 7, playing: 1, ...more });
const low = (w) => w.toLowerCase().replace(/[^a-z0-9]+/g, "-");
export function cases() {
  const out = [], still = { motion: 0, creature: 0, many: 0, splash: 0 };
  PRESETS.forEach((p, i) => { const c = CLIPS[p.clip % 5]; out.push(one("preset-" + low(p.name), preset(i), notes(c.n.flatMap(([s, ns, len, vel]) => ns.map((n) => [s / 4, n, len / 4 - 0.02, vel])), c.bpm), { bpm: c.bpm })); });
  MOTION.forEach((w, i) => out.push(one("motion-" + low(w), { creature: 0, motion: i, force: 0.8, many: 5, speed: 3 })));
  CREATURE.forEach((w, i) => out.push(one("creature-" + low(w), { motion: 0, many: 0, creature: i, count: 3, nerves: 0.8, grid: i & 1 ? 3 : 0 })));
  LIQUID.forEach((w, i) => { out.push(one("liquid-" + low(w), { liquid: i, slosh: 0.7, splash: 0.6, water: 0.7 })); out.push(one("liquid-boiling-" + low(w), { liquid: i, heat: 0.95, water: 0.6, motion: 0, creature: 0, grid: 3 })); });
  MATERIAL.forEach((w, i) => out.push(one("material-" + low(w), { ...still, material: i, hard: 0.6 })));
  ["tube", "bowl", "bell", "dish", "slab"].forEach((w, i) => out.push(one("shape-" + w, { ...still, shape: i / 4, water: 0.3 })));
  STONES.forEach((w, i) => out.push(one("stones-" + low(w), { creature: 0, stones: i, many: 6, motion: 5, speed: 3 })));
  NOTES.forEach((w, i) => out.push(one("notes-" + low(w), { notes: i, motion: 2, ripple: 3 })));
  GRID.forEach((w, i) => out.push(one("grid-" + low(w), { grid: i, creature: 1, count: 2, nerves: 0.9, motion: 0, rain: 0.4 })));
  [["frozen", { heat: 0 }], ["crack", { crack: 0.9 }], ["rub", { rub: 0.9 }], ["rain", { rain: 0.9 }], ["focus", { focus: 1, eary: 0.3 }], ["tilt", { tilt: 0.9, many: 5 }], ["ripple-down", { ripple: -7, rtime: 1 }], ["low", { octave: -2 }], ["high", { octave: 2 }]].forEach(([w, v]) => out.push(one("value-" + w, { ...still, ...v })));
  for (let i = 0; i < 32; i++) { const k = (i * 331 + 88) % SIDES; out.push(one("dice-" + k, throwOf(k))); }
  // what the hand and the steps do
  out.push(one("rows", { grid: 3 }, [...notes([[0, 62, 0.3, 100], [0.5, 1, 1.2, 110], [2, 10, 0.2, 100], [2.5, 19, 1, 120], [4, 60, 1.2, 90, null, 85]]), { at: F(4), do: "press", x: 0.8 }]));
  out.push(one("locks", {}, [...notes([[0, 69, 1, 110, { shape: 0.9, water: 0.8 }], [1, 72, 1, 90, { octave: 1, ring: 0.3 }], [2, 69, 1.5, 100, { material: 1, level: 0.9 }], [3, 64, 1, 100]]), { at: F(2.5), do: "lock", lock: { water: 0.2, crack: 0.6 } }]));
  out.push(one("on-hit", {}, [...notes([[0, 57, 0.6, 112, { onhit: 2 }], [1, 69, 0.6, 104, { onhit: 1 }], [2, 60, 0.6, 110, { onhit: 2 }], [2, 64, 0.6, 110, { onhit: 2 }], [3, 72, 0.6, 104, { onhit: 3 }], [4, 57, 0.6, 104]]), { at: F(1.5), do: "lock", lock: { onhit: 1 } }]));
  out.push(one("on-hit-always", { onhit: 2, ripple: 2 }));
  out.push(one("turned", {}, [...notes(PHRASE), ...[[0.25, 0, 0.8], [0.5, 8, 0.9], [0.75, 13, 0.3], [1, 2, 0.8], [1.25, 16, 7], [2.5, 24, 5], [3.5, 31, 0.8]].map(([b, id, x]) => ({ at: F(b), do: "set", id, x }))]));
  out.push(one("stopped", { onhit: 1 }, notes(PHRASE), { playing: 0 }));
  return out;
}
export const caseText = (c) => ["case " + c.name, "frames " + c.frames, "bpm " + c.bpm, "seed " + c.seed, "playing " + c.playing, "values " + KEYS.map((k) => +c.v[k].toFixed(6)).join(" "),
  ...c.ev.map((e) => { const L = e.lock ? " " + Object.entries(e.lock).map(([k, x]) => KEYS.indexOf(k) + "=" + x).join(" ") : ""; return e.do === "on" ? `${e.at} on ${e.n} ${e.vel} ${e.place}${L}` : e.do === "off" ? `${e.at} off ${e.n}` : e.do === "lock" ? `${e.at} lock${L}` : e.do === "set" ? `${e.at} set ${e.id} ${e.x}` : `${e.at} press ${e.x}`; }), "end", ""].join("\n");
export function render(c, C = Ref, B = 128) {
  const f32 = (L) => (L ? Object.fromEntries(Object.entries(L).map(([k, x]) => [k, Math.fround(x)])) : null);
  const m = new C(f32(Object.fromEntries(KEYS.map((k) => [k, +c.v[k].toFixed(6)]))), c.seed, c.bpm), out = new Float32Array(c.frames * 2), l = new Float32Array(B), r = new Float32Array(B); let e = 0;
  for (let f = 0; f < c.frames; f += B) {
    m.clockIs(!!c.playing, c.playing ? f / SR * c.bpm / 60 : 0, c.bpm);
    for (; e < c.ev.length && c.ev[e].at <= f; e++) { const q = c.ev[e]; if (q.do === "on") m.on(q.n, q.vel, f32(q.lock), q.place); else if (q.do === "off") m.off(q.n); else if (q.do === "lock") m.lock(f32(q.lock)); else if (q.do === "set") m.hand(KEYS[q.id], Math.fround(q.x)); else m.press = Math.fround(q.x); }
    m.render(l, r, B); for (let i = 0; i < B && f + i < c.frames; i++) { out[2 * (f + i)] = l[i]; out[2 * (f + i) + 1] = r[i]; }
  }
  return out;
}
// ---- how close: what is left when one is taken from the other, under the sound itself, over the whole case; and the same over its worst tenth of a second
export function differ(a, b) {
  let s = 0, d = 0, worst = -200, at = 0; const n = Math.min(a.length, b.length), w = 8820;
  for (let i = 0; i < n; i++) { s += a[i] * a[i]; d += (a[i] - b[i]) ** 2; }
  const all = Math.sqrt(s / n) || 1e-9;
  for (let i = 0; i + w <= n; i += w) { let q = 0; for (let j = i; j < i + w; j++) q += (a[j] - b[j]) ** 2; const db = 20 * Math.log10(Math.sqrt(q / w) / all + 1e-10); if (db > worst) { worst = db; at = i / 2 / SR; } }
  return { all: 10 * Math.log10(d / (s || 1e-18) + 1e-20), worst, at, bad: a.length !== b.length || b.some((x) => !Number.isFinite(x)) };
}
export const LIMIT = -40, WORST = -30;

if (process.argv[1] && import.meta.url === pathToFileURL(process.argv[1]).href) {
  const [, , what, to, only] = process.argv;
  if (what === "list") console.log(cases().map((c) => c.name).join("\n"));
  else if (what === "cases" && to) { mkdirSync(to, { recursive: true }); const L = cases(); for (const c of L) writeFileSync(join(to, c.name + ".txt"), caseText(c)); writeFileSync(join(to, "list.txt"), L.map((c) => c.name).join("\n") + "\n"); console.log(L.length + " cases"); }
  else if (what === "throws" && to) { const row = (v) => KEYS.map((k) => (k === "onhit" ? 0 : +v[k].toFixed(7))).join(" "); writeFileSync(to, Array.from({ length: SIDES }, (_, k) => "d " + k + " " + row(throwOf(k))).concat(Array.from({ length: SIDES }, (_, k) => { const q = nudged(throwOf(k), k * 977); return "n " + k * 977 + " " + q.moved + " " + row(q.v); })).join("\n") + "\n"); }
  else if (what === "hash" && to) writeFileSync(to, Array.from({ length: 4000 }, (_, i) => { const a = [(i * 7919) % 100003, i % 97 - 40, (i * 31) % 211, i % 133]; return a.join(" ") + " " + Math.round(hash(...a) * 4294967296); }).join("\n") + "\n");
  else if (what === "check" && to) {
    let bad = 0, n = 0;
    for (const c of cases()) if (!only || c.name === only) {
      n++; const f = join(to, c.name + ".f32"); if (!existsSync(f)) { console.log("FAIL " + c.name + "  not there"); bad++; continue; }
      const b = readFileSync(f), q = differ(render(c), new Float32Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length))), ok = !q.bad && q.all <= LIMIT && q.worst <= WORST; bad += !ok;
      console.log(`${ok ? "ok  " : "FAIL"} ${c.name}  ${q.all.toFixed(1)} dB, worst ${q.worst.toFixed(1)} dB at ${q.at.toFixed(1)} s`);
    }
    console.log(bad ? `${bad} of ${n} differ` : `all ${n} the same`); process.exit(bad ? 1 : 0);
  } else { console.log("node ref.mjs list | cases DIR | check DIR [name] | throws FILE | hash FILE"); process.exit(2); }
}
