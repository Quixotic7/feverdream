// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Devices, as the page knows them (docs/M0-AUDIT.md 5.4, 14). Two things come from the engine: once, the catalog
// (core/registry.c: every kind of device there is, its parameters, pages, ports and cost), and the project, whose
// tracks each hold a list of devices (js/model.js). From those the page names a device, words its values and finds
// what a lock points at, without asking the engine: the engine no longer sends any of it as text.
//
// A device in the project: { id, role, at, type, ver, on, p: { "<parameter id>": value }, path?, preset? }.
// role is where it sits: "seq", "src" (the track's sound; a kit's is its rack), "pad" (at: which), "ins" (at: its
// place in the chain), "mix", and for the project "fx" (at 0 to 3: delay, reverb, chorus, master).

const K_CONT = 0, K_CHOICE = 2, K_TOGGLE = 3, CV_EXP = 1, CV_GAIN = 3;
const U_HZ = 1, U_MS = 2, U_DB = 3, U_PCT = 4, U_SEMI = 5, U_STEPS = 6, U_CENT = 7, U_LEN = 9, U_MICRO = 10, U_COND = 11, U_PAN = 12, U_X = 13, U_RPM = 14, U_NUM = 15, U_HUND = 16, U_DBV = 17, U_FADE = 18, U_TIMES = 19, U_BSHAPE = 20, U_BHARD = 21, U_BHEAT = 22, U_BEAR = 23, U_BTILT = 24, U_BRIP = 25, U_BOCT = 26, U_WAYS = 27, U_RTUNE = 28, U_ROFF = 29, U_RPACE = 30, U_RSLIP = 31, U_RFAR = 32, U_ROCT = 33, U_RLEV = 34;
const SUB = 24;                                         // a note's length is counted in 24ths of a step (core.h, FD_SUB)

// the catalog from its text, with its types found by number and each type's parameters by id
export function catalogFrom(text) {
  const cat = JSON.parse(text);
  cat.byType = new Map();
  for (const y of cat.types) { y.par = new Map(y.params.map((q) => [q.id, q])); cat.byType.set(y.type, y); }
  cat.effects = cat.types.filter((y) => y.cat === "effect").sort((a, b) => a.kind - b.kind);
  cat.engines = cat.types.filter((y) => y.cat === "instrument" && y.kind >= 0).sort((a, b) => a.kind - b.kind);
  return cat;
}

export const find = (list, role, at = 0) => (list || []).find((d) => d.role === role && d.at === at);
export const byId = (list, id) => (list || []).find((d) => d.id === id);

// what a continuous value means (core/devices.c, par_real), and any value as 0..1 for a knob (par_norm)
export const real = (q, v) => q.kind !== K_CONT ? v : q.curve === CV_EXP ? q.min * Math.pow(q.max / q.min, v) : q.curve === CV_GAIN ? (v * 1.25) * (v * 1.25) : q.min + (q.max - q.min) * v;
export const norm = (q, v) => q.kind === K_CONT ? v : q.max > q.min ? (v - q.min) / (q.max - q.min) : 0;

// a number to so many places as C's printf writes it: a value exactly half way goes to the even digit
function fixed(n, d = 0) {
  const m = Math.pow(10, d), x = Math.abs(n) * m, f = Math.floor(x), r = x - f === 0.5 ? (f % 2 ? f + 1 : f) : Math.round(x);
  return (n < 0 && r > 0 ? "-" : "") + (r / m).toFixed(d);
}
const signed = (n, digits = 0) => (n < 0 ? "-" : "+") + fixed(Math.abs(n), digits);
// BRACKISH's values that slide and yet say words (core/devices.c, bk_text). v is taken as the engine keeps it, in 32 bits
const FR = Math.fround, below = (v, steps) => { for (const [to, w] of steps) if (v < FR(to)) return w; return ""; };
function brackishWord(u, v) {
  v = FR(v);
  if (u === U_BSHAPE) { const p = v * 4, i = Math.max(0, Math.min(4, Math.round(p))), d = Math.round((p - i) * 100); return ["TUBE", "BOWL", "BELL", "DISH", "SLAB"][i] + (d > -6 && d < 6 ? "" : d > 0 ? "+" : "-"); }
  if (u === U_BHARD) return below(v, [[0.2, "FINGER"], [0.5, "MALLET"], [0.8, "STICK"], [9, "NAIL"]]);
  if (u === U_BHEAT) return below(v, [[0.03, "FROZEN"], [0.3, "ICY"], [0.44, "COLD"], [0.56, "ROOM"], [0.75, "WARM"], [0.93, "HOT"], [9, "BOILING"]]);
  if (u === U_BRIP) { const n = Math.round(v); return n ? (n > 0 ? "UP " : "DOWN ") + Math.abs(n) : "OFF"; }
  if (u === U_BEAR ? v >= FR(0.44) && v <= FR(0.56) : Math.abs(FR(v - 0.5)) < FR(0.02)) return u === U_BEAR ? "MIDDLE" : "LEVEL";
  return (v < 0.5 ? "L" : "R") + Math.round(Math.abs(v - 0.5) * 200);
}
// BAD RECEPTION's, the same way (core/devices.c, rx_text)
function radioWord(u, v) {
  v = FR(v);
  if (u === U_RTUNE) return fixed(88 + v * 20, 1);
  if (u === U_RPACE) { const b = 8 / (0.25 * Math.pow(16, v)); return (b >= 10 ? String(Math.floor(b + 0.5)) : fixed(b, 1)) + " BARS"; }
  if (u === U_RSLIP) { const b = 0.02 + 3 * v * v; return b < 0.05 ? "AT ONCE" : b < 1 ? fixed(b * 4, 1) + " BEATS" : fixed(b, 1) + " BARS"; }
  if (u === U_ROCT) return fixed(1 + 2 * v, 1) + " OCT";
  if (u === U_RLEV) return v < 0.01 ? "OFF" : fixed(20 * Math.log10(v / 0.8), 1) + " DB";
  if (u === U_RFAR && (v < 0.1 || v > 0.9)) return v < 0.1 ? "NEXT" : "ANYWHERE";
  return u === U_ROFF && v < 0.02 ? "OFF" : Math.floor(v * 100 + 0.5) + "%";
}
// A value in words: what is shown beside a knob, as core/devices.c's par_text words it for the Move's screen.
export function words(cat, q, v) {
  const r = real(q, v), i = Math.round(v);
  if (q.kind === K_CHOICE) return (q.choices || [])[Math.max(0, Math.min(q.max, i))] || "";
  if (q.kind === K_CONT && q.top && v >= 0.999) return q.top;      // a word for its top (ENVELOPE's HOLD: HELD)
  if (q.kind === K_CONT && q.bot && v <= 0.001) return q.bot;      // .. for its bottom (JUNE's PORTA: OFF)
  if (q.kind === K_TOGGLE) return i ? "ON" : "OFF";
  if (q.texts && q.texts[i] !== undefined) return q.texts[i];      // a whole number with a word of its own there (FM TONE's INF, NOTE, a ratio: docs/M0-AUDIT.md 102)
  switch (q.unit) {
    case U_HZ: return r >= 999.5 ? fixed(r / 1000, 2) + " KHZ" : fixed(r, r < 10 ? 2 : 0) + " HZ";
    case U_MS: return r >= 999.5 ? fixed(r / 1000, 2) + " S" : r < 9.95 ? fixed(r, 1) + " MS" : fixed(r) + " MS";      /* 999.7 is "1.00 S", not "1000 MS"; a short one keeps a decimal, "0.6 MS" */
    case U_FADE: { const a = Math.abs(r); return a < 5 ? "OFF" : (r < 0 ? "IN " : "OUT ") + (a >= 999.5 ? fixed(a / 1000, 1) + " S" : fixed(a) + " MS"); }     // EVIL's FADE: in or out over a time
    case U_DB: return r < 0.0001 ? "-INF DB" : signed(20 * Math.log10(r), 1) + " DB";
    case U_PAN: { const pv = Math.round(r); return pv === 0 ? "C" : (pv < 0 ? "L" : "R") + Math.abs(pv); }
    case U_SEMI: { const f = Math.fround(r); return signed(r, q.kind === K_CONT && Math.abs(f - Math.round(f)) >= Math.fround(0.005) ? 2 : 0) + " ST"; }     // a turned one to a hundredth (QUARTET's FREQ)
    case U_BOCT: return i ? signed(i) : "0";
    case U_WAYS: return i + " ST";                      // (it goes both ways: no plus)
    case U_BSHAPE: case U_BHARD: case U_BHEAT: case U_BEAR: case U_BTILT: case U_BRIP: return brackishWord(q.unit, v);
    case U_RTUNE: case U_ROFF: case U_RPACE: case U_RSLIP: case U_RFAR: case U_ROCT: case U_RLEV: return radioWord(q.unit, v);
    case U_CENT: return fixed(r) + " CT";
    case U_PCT: return fixed(r) + " %";
    case U_STEPS: return i + " STEPS";
    case U_LEN: return (i % SUB === 0 ? String(i / SUB) : fixed(i / SUB, 2)) + " STEPS";
    case U_MICRO: return signed(i) + " /384";
    case U_COND: return (cat.conds || [])[i] || "NONE";
    case U_X: return i + " X";
    case U_TIMES: return r < 9.95 ? "X" + (Math.round(r * 10) % 10 ? r.toFixed(1) : Math.round(r)) : "X" + Math.round(r);
    case U_RPM: return signed(r) + " RPM";
    case U_NUM: return fixed(r, 1);
    case U_HUND: return fixed(r, 2);
    case U_DBV: return (Math.abs(r) < 0.5 ? "+0" : signed(r)) + " DB";      // (never "-0")
    default: return q.kind !== K_CONT && q.min < 0 ? signed(i) : String(i);
  }
}

// A device's values as the page's drawing code reads them: id to { id, label, name, v (0..1), text, kind, min, max,
// lock, def (where it stands in a new device, 0..1), unit }. lock: 0 it cannot be locked, 1 it can, 2 it is locked on the chosen step, and then v and text are the
// lock's. locked(id) gives the lock's value on the chosen step, or undefined.
// locked(id): what a chosen step locks a value at. played(id): what is being played in its place while the clock
// runs: { abs: put in its place, off: added to where it stands, over: added to either } (docs/M0-AUDIT.md 112)
// where(id): the steps of the clip that lock it, in order (-> at; docs/M0-AUDIT.md 167), or nothing
export function params(cat, dev, locked, played, where) {
  const m = new Map(), y = dev && cat ? cat.byType.get(dev.type) : null;
  if (!y) return m;
  for (const q of y.params) {
    const base = dev.p && dev.p[q.id] !== undefined ? dev.p[q.id] : q.def, pl = played ? played(q.id) : undefined;
    const at = pl ? (pl.abs !== undefined ? pl.abs : base + (pl.off || 0)) + (pl.over || 0) : 0;      // (what a source adds does not reach a value its step locked; ELASTICAT's own matrix does)
    const lk = q.lock && locked ? locked(q.id) : !pl ? undefined : q.kind === K_CONT ? Math.max(0, Math.min(1, at)) : Math.max(q.min, Math.min(q.max, Math.round(at))), raw = lk !== undefined ? lk : base;
    const stepLk = lk !== undefined && (!pl || pl.step);      // a step's lock, drawn as one; a value a source moves is not (docs/DEVICES-PLAN.md 7.2)
    m.set(q.id, { id: q.id, label: q.label, name: q.name, v: norm(q, raw), text: words(cat, q, raw), kind: q.kind, min: q.min, max: q.max, lock: stepLk ? 2 : q.lock ? 1 : 0, at: (where && q.lock && where(q.id)) || null, live: lk !== undefined && !stepLk, def: norm(q, q.def), unit: q.unit, q, dev: y.name });      // dev: its device's name in the catalog, which its words in web/js/help.js go by
  }
  return m;
}

// what a pad or a sampler holds is called, from the path the project keeps for it
export function soundName(cat, path) {
  const s = String(path || "");
  if (s.startsWith("builtin:")) return cat.builtin[+s.slice(8)] || "EMPTY";
  if (s.startsWith("drum:")) return cat.drums[+s.slice(5)] || cat.drums[0];
  if (s.startsWith("page:")) return /\.(sfz|dspreset)$/i.test(s) ? s.slice(5).replace(/\.[^.]+$/, "").toUpperCase().slice(0, 23) : s.slice(5);      // (an instrument MULTI was handed: by its name alone)
  return s.replace(/^.*\//, "").replace(/\.[^.]+$/, "").toUpperCase().slice(0, 23) || "EMPTY";
}

// The locks of a clip, each with the device it points at on its track: { step, inst, param, v, dev, type, q }.
// dev is undefined when no device of the track has that id any more: the lock is unresolved. It is kept, plays
// nothing, and comes back to life if its device does (an undo).
export function locksOf(cat, track, clip) {
  return (clip.locks || []).map(([step, inst, param, v]) => {
    const dev = byId(track.devices, inst), type = dev ? cat.byType.get(dev.type) : null;
    return { step, inst, param, v, dev, type, q: type ? type.par.get(param) : null };
  });
}

// CHORALROOT's chord by name, "FMAJ7": the root's letter, the type as it sounds (kind 0 DIM .. 6 MIN4, from the device;
// -1: from the keys' lowest type; extensions alone are on MAJ), the extension keys. The Move's is the same rule (core/midifx.c z_chord_name): MAJ is
// left off under an extension, the minor seventh is "7", the major "MAJ7" (review G, 153)
export function chordName(keys, root, kind = -1) {
  const L = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"], Q = ["DIM", "MIN", "MAJ", "SUS", "5", "AUG", "MIN4"];
  const ty = keys & 15, q = kind >= 0 ? kind : ty ? 31 - Math.clz32(ty & -ty) : keys >> 4 & 15 ? 2 : -1, ex = q >= 0 ? keys >> 4 & 15 : 0;
  return L[((root % 12) + 12) % 12] + (q < 0 || q > 6 || (q === 2 && ex) ? "" : Q[q]) + (ex & 1 ? "6" : "") + (ex & 2 ? "7" : "") + (ex & 4 ? "MAJ7" : "") + (ex & 8 ? "9" : "");
}
