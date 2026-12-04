// SPDX-License-Identifier: MPL-2.0
// Devices, as the page knows them (docs/M0-AUDIT.md 5.4, 14). Two things come from the engine: once, the catalog
// (core/registry.c: every kind of device there is, its parameters, pages, ports and cost), and the project, whose
// tracks each hold a list of devices (js/model.js). From those the page names a device, words its values and finds
// what a lock points at, without asking the engine: the engine no longer sends any of it as text.
//
// A device in the project: { id, role, at, type, ver, on, p: { "<parameter id>": value }, path?, preset? }.
// role is where it sits: "seq", "src" (the track's sound; a kit's is its rack), "pad" (at: which), "ins" (at: its
// place in the chain), "mix", and for the project "fx" (at 0 to 3: delay, reverb, chorus, master).

const K_CONT = 0, K_CHOICE = 2, K_TOGGLE = 3, CV_EXP = 1, CV_GAIN = 3;
const U_HZ = 1, U_MS = 2, U_DB = 3, U_PCT = 4, U_SEMI = 5, U_STEPS = 6, U_CENT = 7, U_LEN = 9, U_MICRO = 10, U_COND = 11, U_PAN = 12, U_X = 13, U_RPM = 14, U_NUM = 15, U_HUND = 16;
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
// A value in words: what is shown beside a knob, as core/devices.c's par_text words it for the Move's screen.
export function words(cat, q, v) {
  const r = real(q, v), i = Math.round(v);
  if (q.kind === K_CHOICE) return (q.choices || [])[Math.max(0, Math.min(q.max, i))] || "";
  if (q.kind === K_TOGGLE) return i ? "ON" : "OFF";
  if (q.texts && q.texts[i] !== undefined) return q.texts[i];      // a whole number with a word of its own there (FM TONE's INF, NOTE, a ratio: docs/M0-AUDIT.md 102)
  switch (q.unit) {
    case U_HZ: return r >= 1000 ? fixed(r / 1000, 2) + " KHZ" : fixed(r, r < 10 ? 2 : 0) + " HZ";
    case U_MS: return r >= 1000 ? fixed(r / 1000, 2) + " S" : fixed(r) + " MS";
    case U_DB: return r < 0.0001 ? "-INF DB" : signed(20 * Math.log10(r), 1) + " DB";
    case U_PAN: { const pv = Math.round(r); return pv === 0 ? "C" : (pv < 0 ? "L" : "R") + Math.abs(pv); }
    case U_SEMI: return signed(r) + " ST";
    case U_CENT: return fixed(r) + " CT";
    case U_PCT: return fixed(r) + " %";
    case U_STEPS: return i + " STEPS";
    case U_LEN: return (i % SUB === 0 ? String(i / SUB) : fixed(i / SUB, 2)) + " STEPS";
    case U_MICRO: return signed(i) + " /384";
    case U_COND: return (cat.conds || [])[i] || "NONE";
    case U_X: return i + " X";
    case U_RPM: return signed(r) + " RPM";
    case U_NUM: return fixed(r, 1);
    case U_HUND: return fixed(r, 2);
    default: return q.kind !== K_CONT && q.min < 0 ? signed(i) : String(i);
  }
}

// A device's values as the page's drawing code reads them: id to { id, label, name, v (0..1), text, kind, min, max,
// lock, def (where it stands in a new device, 0..1), unit }. lock: 0 it cannot be locked, 1 it can, 2 it is locked on the chosen step, and then v and text are the
// lock's. locked(id) gives the lock's value on the chosen step, or undefined.
export function params(cat, dev, locked) {
  const m = new Map(), y = dev && cat ? cat.byType.get(dev.type) : null;
  if (!y) return m;
  for (const q of y.params) {
    const lk = q.lock && locked ? locked(q.id) : undefined, raw = lk !== undefined ? lk : (dev.p && dev.p[q.id] !== undefined ? dev.p[q.id] : q.def);
    m.set(q.id, { id: q.id, label: q.label, name: q.name, v: norm(q, raw), text: words(cat, q, raw), kind: q.kind, min: q.min, max: q.max, lock: lk !== undefined ? 2 : q.lock ? 1 : 0, def: norm(q, q.def), unit: q.unit });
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
