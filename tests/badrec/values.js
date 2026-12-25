// SPDX-License-Identifier: MPL-2.0
// BAD RECEPTION's values, presets, clips and throws: one table for the page, the rack, the Move's screen and the words spoken
import { DEF, GRIDS, PATS, HOWS, SETS, HITS, hash, universe } from "./radio.js";
export const HUE = { dial: "#1edcbe", cross: "#ffaa00", air: "#8282ff", hit: "#ff6e14" };
export const TRACK = ["#ff6e14", "#ffaa00", "#ffe61e", "#96eb28", "#1edcbe", "#3caaff", "#8282ff", "#b45aff"];
export const PAGES = ["DIAL", "CROSS", "AIR"];
const pct = (v) => Math.round(v * 100) + "%", GN = ["1/16", "1/8", "1/4", "1/2", "1 BAR"], steps = (v) => v < 0.02 ? "OFF" : pct(v);
// where the needle stands, in the radio's own numbers
export const mhz = (u) => (88 + u / 8 * 20).toFixed(1);
export const VALUES = [
  { key: "tune", page: 0, label: "TUNE", name: "Tune", kind: "cont", say: (v) => mhz(v * 8), info: "Where the needle stands. On a station you hear it. Between two, one plays its tune in the other's beat." },
  { key: "recep", page: 0, label: "RECEPT", name: "Reception", kind: "cont", say: pct, info: "All the way up: only the strongest station, clean. Down: its neighbours get in. Holding a pad does this by hand." },
  { key: "reach", page: 0, label: "REACH", name: "Reach", kind: "cont", say: pct, info: "How far each station carries. Low leaves empty air between them, high lays them over one another." },
  { key: "lock", page: 0, label: "LOCK", name: "Lock", kind: "cont", say: steps, info: "How hard a station pulls the needle in when it comes near." },
  { key: "drift", page: 0, label: "DRIFT", name: "Drift", kind: "cont", say: steps, info: "The needle wanders by itself. OFF holds it still, and so does a held pad." },
  { key: "fade", page: 0, label: "FADE", name: "Fade", kind: "cont", say: steps, info: "Stations come and go in strength, each at its own pace, always the same way in the same bar." },
  { key: "pace", page: 0, label: "PACE", name: "Pace", kind: "cont", say: (v) => { const b = 8 / (0.25 * Math.pow(16, v)); return (b >= 10 ? Math.round(b) : b.toFixed(1)) + " BARS"; }, info: "How long one wandering of DRIFT and FADE takes." },
  { key: "slip", page: 0, label: "SLIP", name: "Slip", kind: "cont", say: (v) => { const b = 0.02 + 3 * v * v; return b < 0.05 ? "AT ONCE" : b < 1 ? (b * 4).toFixed(1) + " BEATS" : b.toFixed(1) + " BARS"; }, info: "How long the reception a pad won lasts after you let go." },
  { key: "borrow", page: 1, label: "BORROW", name: "Borrow", kind: "cont", say: steps, info: "How readily one station takes the other's beat. OFF: they only take turns." },
  { key: "how", page: 1, label: "HOW", name: "How a beat is borrowed", kind: "pick", min: 0, max: 2, names: HOWS, say: (v) => HOWS[v], info: "" },
  { key: "grid", page: 1, label: "GRID", name: "Grid", kind: "pick", min: 0, max: 4, names: GN, say: (v) => GN[v], info: "How long each choice lasts before the air chooses again." },
  { key: "pat", page: 1, label: "REPEAT", name: "Repeat", kind: "pick", min: 0, max: 3, names: PATS.map((b) => b + (b > 1 ? " BARS" : " BAR")), say: (v) => PATS[v] + (PATS[v] > 1 ? " BARS" : " BAR"), info: "The choices come round again after this many bars, so a place on the dial has a groove of its own." },
  { key: "length", page: 1, label: "LENGTH", name: "Length", kind: "cont", say: pct, info: "How long a borrowed note sounds: a click, its own length, or right up to the next." },
  { key: "bleed", page: 1, label: "BLEED", name: "Bleed", kind: "cont", say: steps, info: "Torn bits of other stations get in, on their own hits." },
  { key: "far", page: 1, label: "FAR", name: "Far", kind: "cont", say: (v) => v < 0.1 ? "NEXT" : v > 0.9 ? "ANYWHERE" : pct(v), info: "How far along the dial the bits may come from." },
  { key: "hit", page: 1, label: "ON HIT", name: "On hit", kind: "pick", min: 0, max: 3, names: HITS, say: (v) => HITS[v], info: "What a step does to the sound before it is heard. It is made for locking on a step." },
  { key: "static", page: 2, label: "STATIC", name: "Static", kind: "cont", say: steps, info: "The hiss of a bad signal. Good reception is always silent behind the music." },
  { key: "pulse", page: 2, label: "PULSE", name: "Pulse", kind: "cont", say: pct, info: "Left, the static is a steady hiss. Right, it plays the beat of the station you are losing." },
  { key: "whistle", page: 2, label: "WHISTLE", name: "Whistle", kind: "cont", say: steps, info: "Two whistles, one for each station near you. They move only to notes of the song's key, on the sixteenth." },
  { key: "range", page: 2, label: "RANGE", name: "Range", kind: "cont", say: (v) => (1 + 2 * v).toFixed(1) + " OCT", info: "How far a whistle climbs between a station and the next." },
  { key: "glide", page: 2, label: "GLIDE", name: "Glide", kind: "cont", say: steps, info: "The whistles slide from note to note." },
  { key: "dirt", page: 2, label: "DIRT", name: "Dirt", kind: "cont", say: steps, info: "How broken a bad signal sounds." },
  { key: "set", page: 2, label: "SET", name: "The set", kind: "pick", min: 0, max: 4, names: SETS, say: (v) => SETS[v], info: "Which radio it comes out of." },
  { key: "level", page: 2, label: "LEVEL", name: "Level", kind: "cont", say: (v) => v < 0.01 ? "OFF" : (20 * Math.log10(v / 0.8)).toFixed(1) + " DB", info: "How loud the radio is." },
];
export const BY = Object.fromEntries(VALUES.map((q) => [q.key, q]));
export const HOWINFO = ["OPEN: the beat's hits open and shut the tune as it plays on. Works on any sound, live or kept.", "DEAL: the tune is cut into its notes, and the beat's hits deal them out in order. For kept sounds.", "NOTES: the tune's own instrument plays the notes again in the other's beat. For live tracks, whose notes Fever Dream knows."];
export const norm = (q, v) => q.kind === "cont" ? v : (v - q.min) / Math.max(1, q.max - q.min);

// ---- presets: each a radio with a habit, its clip with it
const P = (name, clip, o) => ({ name, clip, v: { ...DEF, ...o } });
export const PRESETS = [
  P("BAD RECEPTION", "NONE", { tune: 0.262, recep: 0.42 }),
  P("NIGHT DRIVE", "NONE", { tune: 0.62, recep: 0.35, drift: 0.75, pace: 0.35, fade: 0.55, reach: 0.75, static: 0.35, set: 2, whistle: 0.25, uni: 212 }),
  P("TWO AT ONCE", "NONE", { tune: 0.5, recep: 0.1, lock: 0, drift: 0, fade: 0, reach: 0.9, borrow: 1, bleed: 0, static: 0.15, whistle: 0, length: 0.7 }),
  P("WHISTLER", "NONE", { tune: 0.72, recep: 0.3, whistle: 0.95, range: 0.8, glide: 0.65, drift: 0.9, pace: 0.8, lock: 0, static: 0.2, bleed: 0.1, uni: 77 }),
  P("STATIC HATS", "NONE", { tune: 0.33, recep: 0.2, static: 1, pulse: 1, whistle: 0.1, bleed: 0.15, borrow: 0.9, reach: 0.5 }),
  P("CUT-UP", "CUT-UP", { tune: 0.1, recep: 0.6, slip: 0.05, grid: 1, bleed: 0.4, far: 1, drift: 0, static: 0.25 }),
  P("POCKET SET", "NONE", { tune: 0.81, recep: 0.4, set: 3, dirt: 0.7, bleed: 0.5, grid: 0, pat: 0, uni: 530 }),
  P("LAST BAR DICE", "LAST BAR", { tune: 0.4, recep: 0.4, bleed: 0.3, drift: 0.1 }),
];
// a clip's step: st: the station it tunes to, -1 none; vel: how good the reception is; len in steps; lock: values of its own
const at = (o) => Array.from({ length: 16 }, (_, i) => o[i] ? { st: -1, vel: 0.6, len: 1, lock: null, ...o[i] } : null);
export const CLIPS = [
  { name: "NONE", steps: () => at({}) },
  { name: "CUT-UP", steps: () => at({ 0: { st: 0, vel: 0.9, len: 3 }, 3: { st: 4, vel: 0.5, len: 1 }, 4: { st: 0, vel: 0.9, len: 2 }, 6: { st: 5, vel: 0.8, len: 4 }, 10: { st: 3, vel: 0.6, len: 2 }, 12: { st: 0, vel: 1, len: 2 }, 14: { st: 7, vel: 0.5, len: 2 } }) },
  { name: "CALL", steps: () => at({ 0: { st: 5, vel: 0.95, len: 8 }, 8: { st: 4, vel: 0.35, len: 6 }, 14: { lock: { static: 1, recep: 0 } } }) },
  { name: "LAST BAR", steps: () => at({ 0: { lock: { hit: 3 } }, 12: { lock: { hit: 2 } }, 14: { lock: { hit: 1 } } }) },
];
export const clipSteps = (name) => (CLIPS.find((c) => c.name === name) || CLIPS[0]).steps();

// ---- DICE: a universe, 1 to 1023: where the stations stand, how strong they are, which seed the air has, and the habits of the set.
// TUNE, LEVEL, SLIP and ON HIT are yours and stay. The same number is the same universe everywhere
export const SIDES = 1024;
export function throwOf(n, v) {
  const h = (i) => hash(n, i, 99), r = (i, a, b) => a + (b - a) * h(i), w = (i, list) => list[Math.floor(h(i) * list.length)];
  return { ...v, uni: n, recep: r(1, 0.2, 0.55), reach: r(2, 0.35, 1), lock: r(3, 0, 0.6), drift: h(4) < 0.35 ? 0 : r(5, 0.1, 0.8), fade: h(6) < 0.4 ? 0 : r(7, 0.1, 0.7), pace: r(8, 0.1, 0.8), borrow: r(9, 0.6, 1), grid: w(10, [0, 1, 1, 2, 2, 2, 3]), pat: w(11, [0, 1, 1, 1, 2]), length: r(12, 0.2, 0.9), bleed: r(13, 0, 0.6), far: h(14), dirt: r(15, 0, 0.7),
    static: r(16, 0.05, 0.7), pulse: r(17, 0.4, 1), whistle: h(18) < 0.4 ? 0.1 : r(19, 0.2, 0.7), range: h(20), glide: r(21, 0, 0.7), set: w(22, [0, 0, 0, 1, 2, 2, 3, 4]) };
}
// NUDGE: four values a little to one side
export function nudged(v, n) {
  const keys = ["tune", "recep", "reach", "drift", "fade", "borrow", "length", "bleed", "far", "dirt", "static", "pulse", "whistle", "range", "glide"], o = { ...v }; let moved = 0;
  for (let i = 0; moved < 4 && i < 30; i++) { const k = keys[Math.floor(hash(n, i, 5) * keys.length)]; if (o[k] !== v[k]) continue; const d = (hash(n, i, 6) < 0.5 ? -1 : 1) * (0.06 + 0.14 * hash(n, i, 7)) * (k === "tune" ? 0.35 : 1); o[k] = Math.max(0, Math.min(1, v[k] + d)); if (Math.abs(o[k] - v[k]) > 0.01) moved++; else o[k] = v[k]; }
  return { v: o, moved };
}
export { DEF, universe, HITS };
