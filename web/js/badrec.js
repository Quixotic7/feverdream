// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// BAD RECEPTION's pictures (docs/M0-AUDIT.md 808): the eight universes, the picture they are cut into, and the dial. The approved
// mockup's own drawing (docs/mockups/bad-reception: its worlds.js and picture.js), dot for dot: whole dots, flat colours, nothing
// smoothed. Everything drawn comes from the numbers the engine sends (core/badrec.c rx_view, slot 66), which rxRead names.
// The page's panel, large view, keys and words are js/main/23-badrec.js.
import { SILK } from "./silk.js";

const NS = 8;
const rect = (g, x, y, w, h, c) => { g.fillStyle = c; g.fillRect(Math.round(x), Math.round(y), Math.round(w), Math.round(h)); };
const hash = (a, b = 0, c = 0) => {                      // 0 to 1, drawn from whole numbers: the same on every machine
  let h = Math.imul(a ^ 0x9e3779b9, 0x85ebca6b) ^ Math.imul(b + 0x7f4a7c15, 0xc2b2ae35) ^ Math.imul(c + 0x165667b1, 0x27d4eb2f);
  h ^= h >>> 15; h = Math.imul(h, 0x2c1b3c6d); h ^= h >>> 12; h = Math.imul(h, 0x297a2d39); h ^= h >>> 15; return (h >>> 0) / 4294967296;
};
const cl = (v) => Math.max(0, Math.min(1, v));
const blend = (a, b, u) => "#" + [1, 3, 5].map((i) => Math.round(parseInt(a.slice(i, i + 2), 16) * (1 - u) + parseInt(b.slice(i, i + 2), 16) * u).toString(16).padStart(2, "0")).join("");
const WELL = "#0b0d13", GREY = "#3a4256", DIM = "#9aa1b5", OFF = "#2c3242";

// ---------------------------------------------------------------- the numbers of slot 66 (core/badrec.h, RXV_*), by name
export const RX_SLOT = 66, RX_NP = 24;
const VAL = 32, HITS = 56, ST = 64, PLACE = 72, POW = 80, KEPT = 88, PLAN = 96, NOTE = 192, RX_VIEW = 200;
export const RXS = { LIVE: 0, KEPT: 1, SELF: 2, INTO: 3, RADIO: 4, EMPTY: 5, MISSING: 6 };      // what a station is; from SELF on a gap
export function rxRead(v) {
  if (!v || v[0] !== 1 || v.length < RX_VIEW) return null;
  const plan = [];
  for (let i = 0; i < 16; i++) { const o = PLAN + 6 * i; plan.push({ m: v[o], r: v[o + 1], c: v[o + 2], lost: v[o + 3] > 0 || v[o] < 0, hit: v[o + 4], note: v[o + 5] }); }
  return { did: v[1], what: v[2], moved: v[3], thrown: v[4], uni: v[5], nudges: v[6], undo: v[7], ownUni: v[8], ownNudges: v[9], run: v[10] > 0, u: v[11], a: v[12], b: v[13], phi: v[14], m: v[15], r: v[16], c: v[17], lost: v[18] > 0 || v[15] < 0, q: v[19],
    step: v[20], wa: [v[21], v[22]], wn: [v[23], v[24]], air: v[25], way: v[26] - 1, why: v[27], locked: v[28] > 0, held: v[29], beat: v[30], bits: v[31], val: v.subarray(VAL, VAL + RX_NP), hits: v.subarray(HITS, HITS + NS), st: v.subarray(ST, ST + NS),
    place: v.subarray(PLACE, PLACE + NS), pow: v.subarray(POW, POW + NS), kept: v.subarray(KEPT, KEPT + NS), note: v.subarray(NOTE, NOTE + NS), plan };
}
export const rxOrder = (V) => [0, 1, 2, 3, 4, 5, 6, 7].sort((a, b) => V.place[a] - V.place[b]);      // the stations as they stand on the dial, from the left

// ---------------------------------------------------------------- the eight universes
// The same hill, the same house and the same radio mast, eight times over: CINDER, DUNES, LAMPS, SPORES, REEF, FROST, ORBIT, VOID.
// Each is a sky (whose tune is heard) and a ground (whose beat is heard), drawn apart so that one's sky can stand over another's ground
const F = Math.floor, R = Math.round, S = Math.sin;

const disc = (g, x, y, r, c) => { for (let j = -r; j <= r; j++) { const w = R(Math.sqrt(r * r + r * 0.6 - j * j)); if (w > 0) rect(g, x - w, y + j, w * 2, 1, c); } };
const ring = (g, x, y, r, c) => { for (let a = 0; a < 6.283; a += 0.7 / r) rect(g, x + R(r * Math.cos(a)), y + R(r * S(a)), 1, 1, c); };
// a sky of flat bands whose edges are broken by a dither of single dots
function bands(g, W, H, list) { let y = 0; list.forEach(([c, f], i) => { const y1 = R(H * f); rect(g, 0, y, W, y1 - y, c); if (i) for (let x = 0; x < W; x += 2) { rect(g, x, y - 1, 1, 1, c); if (x % 4 === 0) rect(g, x + 1, y - 3, 1, 1, c); if (x % 8 === 0) rect(g, x, y + 2, 1, 1, list[i - 1][0]); } y = y1; }); }
const stars = (g, W, H, n, c, seed) => { for (let i = 0; i < n; i++) rect(g, hash(seed, i, 1) * W, hash(seed, i, 2) * H, 1, 1, c[i % c.length]); };
// land: a height for every column, filled down to the floor
const land = (g, W, H, f, c, top) => { for (let x = 0; x < W; x++) { const y = R(f(x / W) * H); rect(g, x, y, 1, H - y, c); if (top) rect(g, x, y, 1, 1, top); } };
const tri = (g, x, y, w, h, c, lit) => { for (let j = 0; j < h; j++) { const q = R(w * (j + 1) / h / 2); rect(g, x - q, y + j, q * 2, 1, c); if (lit) rect(g, x - q, y + j, Math.max(1, F(q * 0.7)), 1, lit); } };
const hill = (x) => 0.70 - 0.10 * Math.exp(-Math.pow((x - 0.74) / 0.13, 2));               // the hill that all eight share
// the house and the mast, on the same spot everywhere. lean: dots the top stands to one side
function mast(g, x, y, h, c, lit, lean = 0) { for (let j = 0; j <= h; j++) { const w = R(1 + 5 * (1 - j / h)), X = R(x + lean * j * j / h / h); rect(g, X - w, y - j, 1, 1, c); rect(g, X + w, y - j, 1, 1, c); if (j % 5 === 0) rect(g, X - w, y - j, w * 2, 1, c); else { const q = (j % 5) / 5; rect(g, X + R((q * 2 - 1) * w) * (F(j / 5) % 2 ? 1 : -1), y - j, 1, 1, c); } } rect(g, x + lean, y - h - 5, 1, 5, c); rect(g, x + lean - 1, y - h - 6, 3, 2, lit); }
function house(g, x, y, wall, roof, win) { rect(g, x, y - 9, 15, 9, wall); for (let j = 0; j < 6; j++) rect(g, x - 2 + j, y - 10 - j, 19 - 2 * j, 1, roof); rect(g, x + 3, y - 7, 3, 3, win); rect(g, x + 9, y - 6, 3, 6, roof); }
const spot = (W, H) => ({ hx: R(W * 0.655), mx: R(W * 0.79), y: R(H * 0.615), mh: R(H * 0.34) });

// each: sky(g, W, H) and ground(g, W, H) stand still and are drawn once; body(...) is what the tune moves, act(...) what the beat strikes.
// t: seconds; p: the tune's height 0..1; n: how fresh its note is 1..0; k: how fresh the beat's hit is 1..0
const WORLD = [
  { // CINDER: a red plain under a low sun, a mountain that throws fire on the beat
    sky(g, W, H) { bands(g, W, H, [["#1c0a16", 0.14], ["#38101c", 0.3], ["#6b1a1e", 0.44], ["#b2381c", 0.55], ["#ff6e14", 0.64], ["#ffb03c", 1]]); stars(g, W, H * 0.25, 14, ["#a05050"], 1); },
    body(g, W, H, t, p, n) { const x = R(W * 0.42), y = R(H * (0.5 - 0.22 * p)), r = R(H * 0.13); disc(g, x, y, r + (n > 0.6 ? 2 : 0), "#ff8a28"); disc(g, x, y, r - 2, "#ffd25a"); for (let j = 1; j < r; j += 4) rect(g, x - r, y + j, r * 2, 1 + F(j / 7), "#c8441e"); },
    ground(g, W, H) { land(g, W, H, (x) => 0.64 - 0.05 * (S(x * 9) > 0.2) - 0.03 * (S(x * 23 + 1) > 0.5), "#5c1620"); const x = R(W * 0.17), y = R(H * 0.3), h = R(H * 0.42); for (let j = 0; j < h; j++) { const w = 5 + R(Math.pow(j / h, 1.5) * W * 0.16); rect(g, x - w, y + j, w * 2, 1, "#3a0f1c"); rect(g, x - w, y + j, R(w * 0.5), 1, "#521822"); } rect(g, x - 4, y, 8, 2, "#ff8a28"); land(g, W, H, (x) => hill(x) + 0.012 * S(x * 40), "#2a0c18", "#7a2420"); for (let i = 0; i < 9; i++) { let X = R(hash(3, i, 1) * W), Y = R(H * (0.8 + 0.16 * hash(3, i, 2))); for (let q = 0; q < 14; q++) { rect(g, X, Y, 2, 1, q % 5 ? "#ff6e14" : "#ffd25a"); X += 2; Y += hash(3, i, q) < 0.4 ? (hash(4, i, q) < 0.5 ? 1 : -1) : 0; } } const s = spot(W, H); house(g, s.hx, s.y, "#6b2420", "#1c0a16", "#ffd25a"); mast(g, s.mx, s.y, s.mh, "#d8602a", "#ffe08a"); },
    act(g, W, H, t, k) { const x = R(W * 0.17), y = R(H * 0.3); for (let i = 0; i < 12; i++) { const q = 1 - k, v = 0.5 + hash(9, i, 1), X = x + (hash(9, i, 2) - 0.5) * 44 * q * v, Y = y - 30 * v * q * k * 2.4 + 16 * q * q; if (k > 0.04) rect(g, X, Y, 2, 2, i % 3 ? "#ff8a28" : "#ffe08a"); } for (let i = 0; i < 5; i++) { const q = (t * 0.18 + i / 5) % 1; rect(g, x - 3 + 10 * S(q * 5 + i) * q, y - 4 - q * H * 0.24, 3 + 5 * q, 2, "#4a1c26"); } }
  },
  { // DUNES: amber sand, a half-buried ring of ribs, wind that lifts on the beat
    sky(g, W, H) { bands(g, W, H, [["#2a1430", 0.12], ["#5a2440", 0.26], ["#9a4038", 0.4], ["#d87a2c", 0.52], ["#ffaa00", 0.62], ["#ffd67a", 1]]); for (let i = 0; i < 5; i++) { const y = R(H * (0.16 + 0.07 * i)), x = hash(11, i, 1) * W; rect(g, x, y, 26 + 30 * hash(11, i, 2), 1, "#c0603a"); rect(g, x + 8, y + 1, 18, 1, "#c0603a"); } },
    body(g, W, H, t, p, n) { const x = R(W * 0.32), y = R(H * (0.42 - 0.24 * p)), r = R(H * 0.085); if (n > 0.5) ring(g, x, y, r + 5, "#ffe9b0"); disc(g, x, y, r, "#fff0c8"); disc(g, x + R(r * 1.9), y + R(r * 0.8), R(r * 0.38), "#ffd67a"); },
    ground(g, W, H) { land(g, W, H, (x) => 0.6 + 0.045 * S(x * 7 + 1), "#a8541e", "#e08a30"); for (let i = 0; i < 6; i++) { const X = R(W * (0.06 + 0.058 * i)), h = R(H * (0.13 + 0.17 * S((i + 0.6) / 6 * 3.14))); for (let j = 0; j < h; j++) rect(g, X + R(5 * S(j / h * 2.4)), R(H * 0.68) - j, 2, 1, j > h - 4 ? "#fff0c8" : "#e8c48a"); } land(g, W, H, (x) => hill(x) + 0.03 * S(x * 11 + 2), "#c8701e", "#ffc24a"); land(g, W, H, (x) => 0.86 + 0.05 * S(x * 6 + 4), "#8a4018", "#e08a30"); for (let i = 0; i < 26; i++) { const x = hash(12, i, 1) * W, y = R(H * (0.75 + 0.22 * hash(12, i, 2))); rect(g, x, y, 5 + 9 * hash(12, i, 3), 1, y > H * 0.87 ? "#a8541e" : "#e08a30"); } const s = spot(W, H); g.save(); g.beginPath(); g.rect(0, 0, W, s.y + 1); g.clip(); house(g, s.hx, s.y + 3, "#8a4a28", "#5a2440", "#2a1430"); g.restore(); mast(g, s.mx, s.y + 2, s.mh - 6, "#6a2c30", "#fff0c8", 9); },
    act(g, W, H, t, k) { for (let i = 0; i < 16; i++) { const q = 1 - k, x = (hash(13, i, 1) * W + 34 * q) % W, y = H * (0.66 + 0.2 * hash(13, i, 2)) - 9 * S(q * 3.14); if (k > 0.05) rect(g, x, y, 3 + 5 * k, 1, "#ffe9b0"); } }
  },
  { // LAMPS: a city at night whose windows are the beat
    sky(g, W, H) { bands(g, W, H, [["#0c0f24", 0.2], ["#161a3a", 0.36], ["#2c2a4c", 0.48], ["#5c4a44", 0.57], ["#a88a30", 0.64], ["#ffe61e", 1]]); stars(g, W, H * 0.4, 40, ["#5a6090", "#fff6b0", "#8a90c0"], 21); },
    body(g, W, H, t, p, n) { const x = R(W * 0.3), y = R(H * (0.38 - 0.24 * p)), r = R(H * 0.09); disc(g, x, y, r, "#fff6b0"); disc(g, x + R(r * 0.55), y - R(r * 0.25), R(r * 0.85), p > 0.6 ? "#0c0f24" : "#161a3a"); if (n > 0.4) for (const [a, b] of [[-1, 0], [0, 1], [-0.7, 0.7], [-0.7, -0.7]]) rect(g, x + a * (r + 5), y + b * (r + 5), 2, 2, "#fff6b0"); },
    ground(g, W, H) { for (let L = 0; L < 2; L++) { let x = -4; for (let i = 0; x < W; i++) { const w = 9 + F(hash(22 + L, i, 1) * 13), h = R(H * (L ? 0.1 + 0.2 * hash(22, i, 2) : 0.2 + 0.24 * hash(23, i, 2))), y = R(H * 0.72) - h; rect(g, x, y, w - 1, H, L ? "#1a1c34" : "#2a2a48"); if (i % 3 === L) rect(g, x + (w >> 1), y - 6, 1, 6, L ? "#1a1c34" : "#2a2a48"); for (let a = 2; a < w - 3; a += 3) for (let b = 3; b < h; b += 4) if (hash(24 + L, i * 40 + a, b) < 0.28) rect(g, x + a, y + b, 1, 2, "#a88a30"); x += w; } } land(g, W, H, (x) => hill(x) + 0.05, "#10122a", "#3a3a60"); land(g, W, H, () => 0.88, "#0a0c1c", "#ffe61e"); for (let x = 3; x < W; x += 16) { rect(g, x, R(H * 0.88) - 8, 1, 8, "#5a6090"); rect(g, x - 1, R(H * 0.88) - 9, 3, 1, "#fff6b0"); } const s = spot(W, H); house(g, s.hx, s.y + 6, "#3a3a60", "#0c0f24", "#ffe61e"); mast(g, s.mx, s.y + 6, s.mh + 4, "#8a90c0", "#ef4b3f"); },
    act(g, W, H, t, k) { if (k > 0.03) for (let i = 0; i < 70; i++) { const x = F(hash(26, i, 1) * W / 3) * 3 + 1, y = R(H * 0.5) + F(hash(26, i, 2) * H * 0.2 / 4) * 4; if (hash(26, i, 3) < k * 1.2) rect(g, x, y, 1, 2, "#ffe61e"); } for (let i = 0; i < 4; i++) { const x = ((t * (18 + 6 * i) * (i % 2 ? 1 : -1) + i * 90) % W + W) % W; rect(g, x, R(H * 0.92) + i * 2, 4, 1, i % 2 ? "#fff6b0" : "#ef4b3f"); } }
  },
  { // SPORES: a wet green night, mushrooms as tall as the mast
    sky(g, W, H) { bands(g, W, H, [["#06140f", 0.16], ["#0c2a1c", 0.32], ["#17482a", 0.46], ["#2f7a34", 0.57], ["#96eb28", 0.66], ["#d8ff7a", 1]]); for (let i = 0; i < 7; i++) { const x = hash(31, i, 1) * W; for (let j = 0; j < 12 + 16 * hash(31, i, 2); j++) rect(g, x + 2 * S(j * 0.3 + i), j, 1, 1, "#17482a"); } },
    body(g, W, H, t, p, n) { const x = R(W * 0.5), y = R(H * (0.36 - 0.2 * p)), r = R(H * 0.12); disc(g, x, y, r, "#d8ff7a"); disc(g, x - 3, y - 3, R(r * 0.7), "#f0ffc8"); disc(g, x + R(r * 0.35), y + R(r * 0.3), R(r * 0.2), "#b0e050"); for (let a = -r * 1.9; a <= r * 1.9; a++) rect(g, x + a, y + R(a * 0.22) + (n > 0.5 ? 1 : 0), 1, 1, Math.abs(a) < r * 0.8 ? "#5a9a30" : "#d8ff7a"); },
    ground(g, W, H) { land(g, W, H, (x) => 0.6 + 0.03 * S(x * 13) + 0.02 * S(x * 31), "#123a22"); const cap = (x, y, r, h, c, d) => { rect(g, x - 2, y, 4, h, "#c8e0a0"); rect(g, x + 1, y, 1, h, "#7aa060"); for (let j = 0; j < r; j++) { const w = R(Math.sqrt(r * r - (r - j) * (r - j)) * 1.6); rect(g, x - w, y - r + j + 1, w * 2, 1, c); } for (let i = 0; i < 5; i++) rect(g, x - r + i * R(r * 0.45), y - R(r * 0.45) + (i % 2) * 3, 2, 2, d); rect(g, x - R(r * 1.5), y + 1, R(r * 3), 1, "#0c2a1c"); }; cap(R(W * 0.13), R(H * 0.34), R(H * 0.13), R(H * 0.4), "#c83a5a", "#ffd0d8"); cap(R(W * 0.26), R(H * 0.5), R(H * 0.08), R(H * 0.3), "#e08a30", "#ffe9b0"); cap(R(W * 0.95), R(H * 0.44), R(H * 0.1), R(H * 0.34), "#8a4ac8", "#e8d0ff"); land(g, W, H, (x) => hill(x) + 0.008 * S(x * 60), "#0a2216", "#3f9a34"); for (let i = 0; i < 24; i++) { const x = hash(33, i, 1) * W, y = H * (0.84 + 0.14 * hash(33, i, 2)); for (let j = 0; j < 9; j++) { rect(g, x + j * 0.7, y - j, 1, 1, "#2f7a34"); rect(g, x - j * 0.7, y - j, 1, 1, "#3f9a34"); } } const s = spot(W, H); house(g, s.hx, s.y, "#3a5a34", "#123a22", "#d8ff7a"); mast(g, s.mx, s.y, s.mh, "#7aa060", "#d8ff7a"); for (let i = 0; i < 26; i++) rect(g, s.mx + 6 * S(i * 0.5) * (1 - i / 34), s.y - i * 1.3, 2, 1, "#2f7a34"); },
    act(g, W, H, t, k) { for (let i = 0; i < 18; i++) { const q = 1 - k, x = W * [0.13, 0.26, 0.95][i % 3] + (hash(34, i, 1) - 0.5) * (20 + 40 * q), y = H * [0.3, 0.46, 0.4][i % 3] - 22 * q * hash(34, i, 2); if (k > 0.05) rect(g, x, y, 1 + (k > 0.5), 1 + (k > 0.5), "#f0ffc8"); } for (let i = 0; i < 9; i++) rect(g, (hash(35, i, 1) * W + 8 * S(t * 0.7 + i)), H * (0.5 + 0.35 * hash(35, i, 2)) + 5 * S(t + i * 2), 1, 1, S(t * 3 + i) > 0 ? "#d8ff7a" : "#3f9a34"); }
  },
  { // REEF: the same hill at the bottom of the sea. The tune is a jellyfish
    sky(g, W, H) { bands(g, W, H, [["#8af0e0", 0.05], ["#1edcbe", 0.14], ["#14a89c", 0.28], ["#107a80", 0.44], ["#0c5262", 0.6], ["#0a3448", 1]]); for (let i = 0; i < 5; i++) { const x = W * (0.1 + 0.2 * i); for (let j = 0; j < H * 0.5; j += 2) rect(g, x - j * 0.45, j, 5 - j * 0.06 > 1 ? 5 - j * 0.06 : 1, 1, j < H * 0.14 ? "#8af0e0" : j < H * 0.3 ? "#1edcbe" : "#14a89c"); } },
    body(g, W, H, t, p, n) { const x = R(W * 0.4 + 5 * S(t * 0.8)), y = R(H * (0.42 - 0.26 * p)), r = R(H * 0.09), o = n > 0.5 ? 2 : 0; for (let j = 0; j < r; j++) { const w = R(Math.sqrt(r * r - (r - j) * (r - j)) * (1.2 - o * 0.08)) + o; rect(g, x - w, y - r + j, w * 2, 1, j < 3 ? "#ffd0e8" : "#f25fa7"); } for (let i = -3; i <= 3; i++) for (let j = 0; j < r * 1.8; j++) rect(g, x + i * R(r * 0.3) + 2 * S(j * 0.35 + t * 4 + i), y + j, 1, 1, j % 5 === 4 ? "#ffd0e8" : "#c84a90"); },
    ground(g, W, H) { land(g, W, H, (x) => 0.62 + 0.05 * S(x * 8 + 2), "#0a4a58"); for (let i = 0; i < 9; i++) { const x = R(W * (0.03 + 0.055 * i)), h = R(H * (0.14 + 0.24 * hash(41, i, 1))), c = ["#ff6a5a", "#ffaa00", "#f25fa7"][i % 3]; for (let b = -1; b <= 1; b++) for (let j = 0; j < h * (b ? 0.65 : 1); j++) rect(g, x + b * Math.min(5, j * 0.5), R(H * 0.76) - j, 2, 1, j > h * 0.6 ? "#ffe0d0" : c); } land(g, W, H, (x) => hill(x) + 0.01 * S(x * 34), "#c8b48a", "#fff0c8"); land(g, W, H, (x) => 0.86 + 0.02 * S(x * 19), "#a08a68", "#e8d8a8"); for (let i = 0; i < 30; i++) rect(g, hash(42, i, 1) * W, H * (0.76 + 0.22 * hash(42, i, 2)), 2, 1, i % 2 ? "#fff0c8" : "#7a6850"); const s = spot(W, H); house(g, s.hx, s.y, "#7a6850", "#ff6a5a", "#0a3448"); mast(g, s.mx, s.y, s.mh, "#d0e8d8", "#ffaa00"); for (let i = 0; i < 9; i++) rect(g, s.mx - 5 + hash(43, i, 1) * 10, s.y - 3 - hash(43, i, 2) * s.mh * 0.6, 3, 2, i % 2 ? "#ff6a5a" : "#f25fa7"); },
    act(g, W, H, t, k) { const s = spot(W, H); for (let i = 0; i < 8; i++) { const a = t * 0.9 + i * 0.5, x = s.mx + S(a) * 26, y = s.y - s.mh * 0.55 + 7 * Math.cos(a * 1.3) - 8 * k * (i % 2 ? 1 : -1); rect(g, x, y, 3, 2, "#ffe61e"); rect(g, x + (Math.cos(a) > 0 ? -1 : 3), y, 1, 2, "#ffaa00"); } if (k > 0.04) for (let i = 0; i < 12; i++) { const q = 1 - k; ring(g, R(W * 0.12 + W * 0.4 * hash(44, i, 1)), R(H * 0.72 - 40 * q * (0.4 + hash(44, i, 2))), 1 + (i % 2), "#c8fff4"); } }
  },
  { // FROST: northern lights over pines, the house with its lamp on
    sky(g, W, H) { bands(g, W, H, [["#081428", 0.2], ["#0e2644", 0.36], ["#1a4470", 0.48], ["#3caaff", 0.6], ["#b0e0ff", 1]]); stars(g, W, H * 0.4, 34, ["#b0e0ff", "#4a7ab0"], 51); for (let i = 0; i < 3; i++) for (let x = 0; x < W; x += 2) { const y = H * (0.12 + 0.08 * i) + 6 * S(x * 0.03 + i * 2), h = 5 + 7 * Math.abs(S(x * 0.07 + i)); rect(g, x, y, 1, h, ["#4be0a0", "#1edcbe", "#8282ff"][i]); } },
    body(g, W, H, t, p, n) { const x = R(W * 0.36), y = R(H * (0.46 - 0.26 * p)), r = R(H * 0.07); if (n > 0.3) ring(g, x, y, r + R(9 * (1 - n)) + 3, "#ffffff"); disc(g, x, y, r, "#ffffff"); ring(g, x, y, r + 7, "#b0e0ff"); for (const d of [-1, 1]) rect(g, x + d * (r + 7) - 1, y - 1, 3, 3, "#ffffff"); },
    ground(g, W, H) { for (const [x, h, w] of [[0.12, 0.34, 0.34], [0.34, 0.26, 0.28], [0.98, 0.3, 0.3], [0.55, 0.18, 0.2]]) { tri(g, R(W * x), R(H * (0.7 - h)), W * w, R(H * h), "#2a5a90", "#4a86c0"); tri(g, R(W * x), R(H * (0.7 - h)), W * w * 0.32, R(H * h * 0.32), "#ffffff"); } land(g, W, H, (x) => hill(x), "#d8eeff", "#ffffff"); for (let i = 0; i < 13; i++) { const x = R(W * (0.02 + 0.047 * i)), y = R(H * (0.78 + 0.05 * hash(52, i, 1))), h = R(H * (0.13 + 0.09 * hash(52, i, 2))); for (let q = 0; q < 3; q++) tri(g, x, y - h + R(q * h * 0.27), 8 + q * 4, R(h * 0.42), "#12385a", "#d8eeff"); rect(g, x - 1, y, 2, 3, "#0a2036"); } land(g, W, H, (x) => 0.87 + 0.02 * S(x * 9), "#b0d4f0", "#ffffff"); const s = spot(W, H); house(g, s.hx, s.y, "#6a3a34", "#ffffff", "#ffe08a"); mast(g, s.mx, s.y, s.mh, "#3a6a9a", "#ef4b3f"); for (let j = 0; j < 5; j++) rect(g, s.mx - 4 + j, s.y - j * 9 - 3, 3, 1, "#ffffff"); },
    act(g, W, H, t, k) { const s = spot(W, H); for (let i = 0; i < 44; i++) { const y = (hash(53, i, 1) * H + t * (9 + 8 * hash(53, i, 2))) % H, x = (hash(53, i, 3) * W + 6 * S(t + i)) % W; rect(g, x, y, 1, 1, "#ffffff"); } if (k > 0.04) for (let i = 0; i < 26; i++) { const q = 1 - k, x = W * (0.02 + 0.047 * (i % 13)); rect(g, x + (hash(54, i, 1) - 0.5) * 18, H * 0.68 + 20 * q * hash(54, i, 2), 2, 1, "#ffffff"); } for (let i = 0; i < 4; i++) { const q = (t * 0.3 + i / 4) % 1; rect(g, s.hx + 3 + 7 * q + 2 * S(q * 7), s.y - 17 - q * 20, 2 + 2 * q, 2, "#b0e0ff"); } }
  },
  { // ORBIT: no air at all. The mast is a dish
    sky(g, W, H) { rect(g, 0, 0, W, H, "#07081a"); bands(g, W, R(H), [["#07081a", 0.3], ["#0c0e28", 0.48], ["#151840", 0.6], ["#252a66", 1]]); stars(g, W, H * 0.7, 90, ["#8282ff", "#ffffff", "#4a4e90", "#ffd0e8"], 61); },
    body(g, W, H, t, p, n) { const x = R(W * 0.33), y = R(H * (0.44 - 0.2 * p)), r = R(H * 0.15); disc(g, x, y, r, "#3caaff"); for (let i = 0; i < 26; i++) { const a = hash(62, i, 1) * 2 - 1, b = hash(62, i, 2) * 2 - 1, w = 3 + 7 * hash(62, i, 3), X = ((a + t * 0.03 + 1) % 2) - 1; if (X * X + b * b < 0.75) rect(g, x + X * r, y + b * r, w * (1 - Math.abs(X) * 0.6), 2, i % 3 ? "#4bd26b" : "#ffffff"); } for (let j = -r; j <= r; j++) { const w = R(Math.sqrt(r * r - j * j)); rect(g, x + R(w * 0.45), y + j, w - R(w * 0.45), 1, "#151840"); } if (n > 0.4) ring(g, x, y, r + 3, "#8282ff"); },
    ground(g, W, H) { land(g, W, H, (x) => 0.63 + 0.02 * S(x * 21) + 0.015 * S(x * 47), "#4a4e90"); land(g, W, H, (x) => hill(x) + 0.01, "#8a8ec8", "#d0d2ff"); for (const [x, y, r] of [[0.1, 0.8, 11], [0.3, 0.9, 17], [0.46, 0.78, 8], [0.62, 0.93, 13], [0.9, 0.86, 15], [0.22, 0.76, 5]]) { const X = R(W * x), Y = R(H * y); for (let j = -3; j <= 3; j++) { const w = R(r * Math.sqrt(1 - j * j / 12)); rect(g, X - w, Y + j, w * 2, 1, j < 0 ? "#4a4e90" : "#6a6eb0"); } rect(g, X - r + 2, Y + 4, r * 2 - 4, 1, "#d0d2ff"); } const s = spot(W, H), Y = s.y + 1; for (let j = 0; j < 10; j++) { const w = R(Math.sqrt(100 - (10 - j) * (10 - j)) * 1.0); rect(g, s.hx + 7 - w, Y - 10 + j, w * 2, 1, "#ffffff"); rect(g, s.hx + 7 + R(w * 0.3), Y - 10 + j, R(w * 0.7), 1, "#b0b4e8"); } rect(g, s.hx + 4, Y - 5, 4, 5, "#252a66"); rect(g, s.mx - 1, Y - s.mh * 0.55, 3, s.mh * 0.55, "#d0d2ff"); const cy = Y - R(s.mh * 0.62); for (let j = -11; j <= 11; j++) { const w = R(6 * (1 - j * j / 121)); rect(g, s.mx - 3 - w + R(j * 0.5), cy + j, w + 3, 1, j < 0 ? "#ffffff" : "#b0b4e8"); } rect(g, s.mx + 1, cy - 5, 9, 1, "#d0d2ff"); rect(g, s.mx + 9, cy - 6, 3, 3, "#ef4b3f"); },
    act(g, W, H, t, k) { const s = spot(W, H), cy = s.y - R(s.mh * 0.62); if (k > 0.04) for (let q = 0; q < 3; q++) { const r = 5 + q * 6 + R(12 * (1 - k)); for (let a = -0.7; a <= 0.7; a += 0.12) rect(g, s.mx + 10 + r * Math.cos(a), cy - 5 + r * S(a), 1, 1, q / 3 < k ? "#8282ff" : "#4a4e90"); } const x = (t * 11) % (W * 1.4) - W * 0.2; rect(g, x, H * 0.12, 5, 2, "#d0d2ff"); rect(g, x - 4, H * 0.12, 3, 2, "#3caaff"); rect(g, x + 6, H * 0.12, 3, 2, "#3caaff"); if (k > 0.5) for (let i = 0; i < 10; i++) rect(g, W * hash(64, i, 1), H * (0.78 + 0.18 * hash(64, i, 2)) - 5 * (1 - k), 1, 1, "#ffffff"); }
  },
  { // VOID: the hill has come apart, and the sky looks at whoever is listening
    sky(g, W, H) { bands(g, W, H, [["#0c0418", 0.18], ["#1e0a34", 0.34], ["#3a1460", 0.5], ["#6a28a0", 0.6], ["#b45aff", 0.7], ["#6a28a0", 0.78], ["#3a1460", 0.88], ["#1e0a34", 1]]); for (let i = 0; i < 9; i++) { const x = hash(71, i, 1) * W, y = hash(71, i, 2) * H * 0.9, r = 2 + 3 * hash(71, i, 3); for (let j = 0; j < r * 2; j++) rect(g, x - (j < r ? j : r * 2 - j) / 2, y + j, (j < r ? j : r * 2 - j) + 1, 1, i % 2 ? "#6a28a0" : "#f25fa7"); } },
    body(g, W, H, t, p, n) { const x = R(W * 0.4), y = R(H * (0.42 - 0.2 * p)), a = R(H * 0.24), blink = (t % 5.3) < 0.12, h = blink ? 1 : R(H * 0.11) + (n > 0.5 ? 2 : 0); for (let i = -a; i <= a; i++) { const w = R(h * Math.pow(Math.cos(i / a * 1.5708), 0.7)); rect(g, x + i, y - w - 2, 1, w * 2 + 5, "#0c0418"); rect(g, x + i, y - w, 1, w * 2 + 1, "#f4e8ff"); } if (!blink) { const X = x + R(a * 0.3 * S(t * 0.5)); disc(g, X, y, R(h * 0.82), "#f25fa7"); disc(g, X, y, R(h * 0.45), "#0c0418"); rect(g, X - R(h * 0.4), y - R(h * 0.4), 3, 2, "#ffffff"); } },
    ground(g, W, H) { const isle = (x, y, w, c, top) => { for (let j = 0; j < w * 0.42; j++) { const q = R(w * 0.5 * (1 - Math.pow(j / (w * 0.42), 0.8)) * (0.86 + 0.28 * hash(72, R(x), j))); rect(g, x - q, y + j, q * 2, 1, j < 2 ? top : j < 5 ? c : "#1e0a34"); } }; isle(R(W * 0.12), R(H * 0.66), R(W * 0.2), "#4a1c78", "#d8a0ff"); isle(R(W * 0.36), R(H * 0.8), R(W * 0.16), "#4a1c78", "#b45aff"); isle(R(W * 0.95), R(H * 0.72), R(W * 0.13), "#4a1c78", "#d8a0ff"); const s = spot(W, H); isle(R(W * 0.74), s.y, R(W * 0.28), "#5a2490", "#f4e8ff"); house(g, s.hx, s.y, "#2a0e48", "#f25fa7", "#f4e8ff"); for (let q = 0; q < 3; q++) { g.save(); g.beginPath(); g.rect(0, s.y - R(s.mh * (q + 1) / 3), W, R(s.mh / 3) - 1); g.clip(); g.translate([0, 4, -3][q], [0, -3, -7][q]); mast(g, s.mx, s.y, s.mh, "#e0b8ff", "#f25fa7"); g.restore(); } for (let i = 0; i < 14; i++) rect(g, W * hash(73, i, 1), H * (0.7 + 0.28 * hash(73, i, 2)), 2 + 3 * hash(73, i, 3), 2, "#4a1c78"); },
    act(g, W, H, t, k) { for (let i = 0; i < 12; i++) { const q = 1 - k, x = W * hash(74, i, 1), y = H * (0.94 - 0.24 * hash(74, i, 2)) - (k > 0.02 ? 16 * S(q * 3.14) * hash(74, i, 3) : 0) + 2 * S(t * 1.3 + i); rect(g, x, y, 3, 3, i % 2 ? "#d8a0ff" : "#f25fa7"); rect(g, x + 1, y + 3, 1, 1, "#1e0a34"); } }
  },
];

const still = new Map(), pane = (W, H) => { const c = typeof OffscreenCanvas !== "undefined" ? new OffscreenCanvas(W, H) : Object.assign(document.createElement("canvas"), { width: W, height: H }); return c; };
function kept(k, what, W, H) { const id = k + what + W + "x" + H; let c = still.get(id); if (!c) { c = pane(W, H); WORLD[k][what](c.getContext("2d"), W, H); if (still.size > 60) still.clear(); still.set(id, c); } return c; }
// one universe's sky, or its ground, as it is at this moment. e: { p, n } for a sky, { k } for a ground
const live = new Map();
function layer(k, what, W, H, t, e) {
  const id = k + what + W; let c = live.get(id); if (!c || c.height !== H) { c = pane(W, H); if (live.size > 40) live.clear(); live.set(id, c); } const g = c.getContext("2d"); g.clearRect(0, 0, W, H); g.drawImage(kept(k, what, W, H), 0, 0);
  if (what === "sky") WORLD[k].body(g, W, H, t, e.p, e.n); else WORLD[k].act(g, W, H, t, e.k); return c;
}

// ---------------------------------------------------------------- the picture
// One bar of music: sixteen strips, one a sixteenth. Each strip's sky is the universe whose TUNE is heard there, its ground the one whose
// BEAT is heard. A clear station is one whole landscape; a bad one is two or three, cut into each other.
// what each station's sky does: the height of its last note, and how fresh it is. A: the page's own small memory of it
export function rxFollow(A, V, now) {
  if (!A.y) Object.assign(A, { y: new Float32Array(NS).fill(0.5), n: new Float32Array(NS), to: new Float32Array(NS).fill(0.5), k: new Float32Array(NS), h: new Float32Array(NS), s: -1, t: now });
  const dt = Math.min(0.1, Math.max(0, now - A.t)), s = Math.floor(V.step), P = s >= 0 ? V.plan[s & 15] : null; A.t = now;
  for (let k = 0; k < NS; k++) { if (V.hits[k] > A.h[k] + 0.02 && (!P || k !== P.m || P.m === P.r)) { A.n[k] = 1; A.to[k] = V.note[k]; } A.h[k] = V.hits[k]; }      // (its hit falls away until the next: a rise is a new one)
  if (s !== A.s) { A.s = s; if (P && P.m >= 0 && P.m !== P.r && P.hit) { A.n[P.m] = 1; A.to[P.m] = P.note; } }
  for (let k = 0; k < NS; k++) { A.y[k] += (A.to[k] - A.y[k]) * (1 - Math.exp(-dt / 0.05)); A.n[k] *= Math.exp(-dt / 0.16); A.k[k] = Math.max(V.hits[k], A.k[k] * Math.exp(-dt / 0.12)); }
  return A;
}
// col: the tracks' eight colours. calm: less movement; still: the clock stands and no pad is held, so no strip is now's. g is a canvas of its own, a dot of it a dot
export function rxPicture(g, W, H, V, A, t, col, o = {}) {
  const sw = W / 16, x0 = (i) => Math.round(i * sw), now = o.still || V.step < 0 ? -1 : Math.floor(V.step) & 15, bad = 1 - V.q, cont = Math.min(1, V.phi * 2), got = new Map();
  const L = (k, what) => { const id = k + what; if (!got.has(id)) got.set(id, layer(k, what, W, H, o.calm ? 2 : t, what === "sky" ? { p: A.y[k], n: A.n[k] } : { k: A.k[k] })); return got.get(id); };
  for (let i = 0; i < 16; i++) {
    const p = V.plan[i], a = x0(i), w = x0(i + 1) - a;
    if (p.lost) { rect(g, a, 0, w, H, "#14161f"); const f = o.calm ? 1 : Math.floor(t * 14); for (let j = 0; j < w * H / 5; j++) rect(g, a + hash(i, j, 3 + f) * w, hash(i, j, f) * H, 2, 1, j % 3 ? "#4a5068" : "#c8ccd8"); continue; }
    g.drawImage(L(p.m, "sky"), a, 0, w, H, a, 0, w, H); g.drawImage(L(p.r < 0 ? p.m : p.r, "ground"), a, 0, w, H, a, 0, w, H);
    if (p.c >= 0) { const y0 = Math.round(H * (0.2 + 0.3 * hash(i, p.c, 1))), h = Math.round(H * 0.26), S = L(p.c, "sky"), G = L(p.c, "ground"); for (let j = 0; j < h; j += 3) { const d = Math.round((hash(i, j, o.calm ? 1 : Math.floor(t * 9)) - 0.5) * 8 * (i === now ? 1.6 : 0.7)), n = 2, sx = Math.max(0, Math.min(W - w, a + d)); g.drawImage(S, sx, y0 + j, w, n, a, y0 + j, w, n); g.drawImage(G, sx, y0 + j, w, n, a, y0 + j, w, n); } }
  }
  // the signal: rows pulled aside and dots of snow, as many as the reception is bad
  if (!o.calm) { const f = Math.floor(t * 12), n = Math.round((bad * 0.5 + cont * 0.5) * bad * 9); for (let i = 0; i < n; i++) { const y = Math.floor(hash(f, i, 1) * (H - 4)), h = 1 + Math.floor(hash(f, i, 2) * 3), d = Math.round((hash(f, i, 3) - 0.5) * 14 * bad); if (d) g.drawImage(g.canvas, 0, y, W, h, d, y, W, h); } }
  { const f = o.calm ? 1 : Math.floor(t * 15), n = Math.round(W * H * 0.012 * bad * (0.25 + cont)); for (let i = 0; i < n; i++) rect(g, hash(f, i, 8) * W, hash(f, i, 9) * H, i % 4 ? 1 : 2, 1, i % 3 ? "#eae6d4" : WELL); }
  // the bar in two rows: whose tune over whose beat, a hit standing taller. White says now
  for (let i = 0; i < 16; i++) { const p = V.plan[i], a = x0(i), w = x0(i + 1) - a - 1; rect(g, a, H - 9, w + 1, 9, WELL); if (p.lost) { rect(g, a, H - 5, w, 1, GREY); continue; } const r = p.r < 0 ? p.m : p.r; rect(g, a, H - 8, w, 3, col[p.m]); if (p.hit) rect(g, a, H - 4, w, 3, col[r]); else rect(g, a, H - 2, w, 1, blend(WELL, col[r], 0.45)); if (p.c >= 0) rect(g, a, H - 11, 3, 2, col[p.c]); }
  if (now >= 0) { const a = x0(now), w = x0(now + 1) - a; rect(g, a, 0, w - 1, 2, "#ffffff"); rect(g, a, H - 9, w - 1, 1, "#ffffff"); }
}

// ---------------------------------------------------------------- the dial: every station as the hill of its reach, the needle over them
// A gap (this radio's own track, one it plays into, another radio, a track that is empty) is a dark hill with a grey number. reach, tune: the values as heard
const digit = (g, x, y, n, c) => SILK[16 + n].forEach((b, i) => { for (let j = 0; j < 7; j++) if (b >> j & 1) rect(g, x + i, y + j, 1, 1, c); });
export const rxReach = (v) => 0.35 + 0.95 * v;
export function rxLabel(W, H, V, x, y) {                 // the station whose number on the dial is at x, y; -1: none is. Two dots more than it is all round, for a finger
  let best = -1, far = 8;
  if (V && y >= H - 21) for (let k = 0; k < NS; k++) { const d = Math.abs(x - Math.round(V.place[k] / NS * W)); if (d < far) { far = d; best = k; } }
  return best;
}
export function rxDial(g, W, H, V, reachV, tune, col) {
  const reach = rxReach(reachV), base = H - 9, h = H - 15, sm = (d) => { d = cl((d - 0.12) / (reach - 0.12)); return 1 - d * d * (3 - 2 * d); }, gap = (k) => V.st[k] >= RXS.SELF;
  rect(g, 0, 0, W, H, WELL);
  for (let x = 0; x < W; x++) {
    const u = (x + 0.5) / W * NS, s = []; for (let k = 0; k < NS; k++) { const d = Math.abs(u - V.place[k]); if (d < reach) { if (gap(k)) { const n = Math.round(V.pow[k] * sm(d) * h); rect(g, x, base - n, 1, n, OFF); } else s.push([V.pow[k] * sm(d), k]); } }
    s.sort((a, b) => b[0] - a[0]); s.slice(0, 2).forEach(([q, k], i) => { const n = Math.round(q * h); if (!i) rect(g, x, base - n, 1, n, col[k]); else for (let j = 0; j < n; j++) if ((x + j) % 2) rect(g, x, base - j - 1, 1, 1, col[k]); });
  }
  for (let i = 0; i <= 40; i++) rect(g, Math.min(W - 1, i / 40 * W), base, 1, i % 5 ? 2 : 4, i % 5 ? GREY : DIM);
  for (let k = 0; k < NS; k++) { const x = Math.round(V.place[k] / NS * W), on = V.a === k && !gap(k); rect(g, x - 4, base - 9, 9, 9, on ? "#ffffff" : WELL); digit(g, x - (k ? 2 : 1), base - 8, k + 1, on ? WELL : gap(k) ? "#5b6379" : col[k]); }
  const nx = Math.max(0, Math.min(W - 1, Math.round(V.u / NS * W))), tx = Math.round(tune * (W - 1));
  rect(g, tx - 1, base + 5, 3, 1, "#f2d22e"); rect(g, tx, base + 4, 1, 1, "#f2d22e");
  rect(g, nx, 0, 1, H - 4, "#ffffff"); rect(g, nx - 1, 0, 3, 3, "#ef4b3f"); rect(g, nx, 3, 1, 1, "#ef4b3f");
}
