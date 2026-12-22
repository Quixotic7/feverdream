// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// BRACKISH's pictures (docs/M0-AUDIT.md 757): the tank and all that is in it, the drowned place it stands in, the
// creatures, and the signs of DICE, NUDGE, UNDO and KEEP. The approved mockup's own drawing (docs/mockups/brackish: its
// scene.js, life.js, draw.js and part of panels.js), dot for dot: whole dots, flat colours, nothing smoothed. Everything
// drawn comes from the numbers the engine sends (core/brackish.c, slots 64 and 65), which bkRead makes into a tank.
// The page's panel, large view, keys and words are js/main/21-brackish.js.

// ---------------------------------------------------------------- the place
// BRACKISH's world: the drowned place the tanks stand in, and every colour in the picture. Flat clusters, one dot size, no outlines;
// a colour goes towards violet as it goes into shadow. The place answers the sound: LIQUID and HEAT choose its light, and the eight
// standing stones are the eight tanks, each lit for as long as its tank rings.
const rect = (g, x, y, w, h, c) => { if (w > 0 && h > 0 && c) { g.fillStyle = c; g.fillRect(Math.round(x), Math.round(y), Math.round(w), Math.round(h)); } };
const mix = (a, b, u) => "#" + [1, 3, 5].map((i) => Math.round(parseInt(a.slice(i, i + 2), 16) * (1 - u) + parseInt(b.slice(i, i + 2), 16) * u).toString(16).padStart(2, "0")).join("");
const hash = (n) => { const v = Math.sin(n * 127.1 + 11.7) * 43758.5453; return v - Math.floor(v); };
const mixes = (A, B, u) => u <= 0 ? A : A.map((a, i) => mix(a, B[i], u));

// the sky from the top to the horizon; the liquid from its surface to its floor
const SKY = [
  ["#0b0a1c", "#130f2c", "#1f1642", "#33205c", "#562a70", "#8b3578", "#cf4f7c", "#ff8f86"],      // WATER: dusk
  ["#07101f", "#0a1a2e", "#0f2a40", "#174452", "#22665f", "#3a8f77", "#7bbf8c", "#e2e6a0"],      // HONEY: a green evening
  ["#0a0a1a", "#14122c", "#221b46", "#372866", "#573a8c", "#8156b0", "#b680cf", "#f0b8e0"],      // MERCURY: violet
  ["#060d1a", "#08182a", "#0c273b", "#123b4c", "#1c545c", "#31746c", "#63967a", "#c9b27a"],      // LAVA: a cold sky over it
];
const COLD = ["#050a1a", "#09142c", "#0f2244", "#183660", "#27527e", "#45799c", "#7cabbd", "#cfeaec"], HOT = ["#10061a", "#210926", "#3e0e31", "#691539", "#9f243d", "#d4433d", "#f37d40", "#ffc468"];
const LIQ = [
  ["#dcfff0", "#5cf2da", "#22bdbd", "#177d96", "#17456f", "#1a244c"],
  ["#fff4c8", "#ffd45c", "#f79a30", "#c95a32", "#7f2d48", "#401a42"],
  ["#ffffff", "#d6def4", "#9ca8d4", "#666fab", "#403f7b", "#251f50"],
  ["#fff2b4", "#ffb440", "#ff603c", "#cb2c4d", "#701c4b", "#301138"],
];
const ICE = ["#ffffff", "#c4f3ff", "#86cdee", "#5290cc", "#35589e", "#243069"];
const PINK = "#ff3f8e", ROSE = "#ffb3c8", CYAN = "#4df0e0", BONE = "#fff3dc", NIGHT = "#0b0a1c";
const METAL = ["#cfdcf6", "#7f8cc0", "#474d86", "#292a56", "#17173a"];
const kept = new Map();
// the colours for this tank, now. HEAT in twelve steps, so the place is drawn again only when it changes
function colours(T) {
  const q = Math.round((T.heat - 0.5) * 24), id = T.liquid + "/" + q; let p = kept.get(id); if (p) return p;
  const cold = Math.max(0, -q) / 12, hot = Math.max(0, q) / 12, sky = mixes(mixes(SKY[T.liquid], COLD, cold), HOT, hot * 0.85), water = mixes(LIQ[T.liquid], ["#fff6d8", "#ffc890", "#f07a78", "#b83e78", "#5c2468", "#2a1444"], hot * 0.3);
  p = { id, sky, water, ice: mixes(ICE, LIQ[T.liquid], 0.18), far: mix(sky[3], sky[4], 0.45), farL: mix(sky[4], sky[5], 0.6), mid: mix(sky[1], "#101a3a", 0.35), midL: mix(sky[3], "#2f6f8c", 0.4), midD: mix(sky[0], "#0a0c20", 0.5), ground: ["#0a0b1c", mix(sky[1], "#0e1430", 0.6), mix(sky[2], "#1d3a5c", 0.55), mix(water[2], sky[3], 0.35)], cold, hot };
  kept.set(id, p); return p;
}
const sheets = new Map();
// what stands still, drawn once for a size and a light and kept
function still(w, h, mid, floor, P) {
  const id = [w, h, mid, floor, P.id].join(); let c = sheets.get(id); if (c) return c;
  if (sheets.size > 40) sheets.clear();
  c = document.createElement("canvas"); c.width = w; c.height = h; const g = c.getContext("2d"), hy = floor - Math.round(h * 0.13), S = P.sky;
  // the sky, in eight flat bands; their edges are banks of cloud
  const cut = [0, 0.26, 0.44, 0.58, 0.7, 0.8, 0.89, 0.955, 1].map((q) => Math.round(q * hy)); for (let i = 0; i < 8; i++) rect(g, 0, cut[i], w, cut[i + 1] - cut[i], S[i]);
  // a low sun, cut by the cloud in front of it
  const sr = Math.round(h * 0.24), sx = Math.round(mid + Math.min(w * 0.2, h * 0.5)), sy = hy - Math.round(h * 0.33); for (let y = -sr; y <= sr; y++) { const e = Math.round(Math.sqrt(sr * sr - y * y)); rect(g, sx - e, sy + y, 2 * e + 1, 1, y < sr * 0.1 ? S[5] : S[6]); }
  for (let i = 1; i < 8; i++) for (let n = 0; n < w / 22; n++) { const r = (q) => hash(i * 31 + n * 7 + q), bw = 8 + r(1) * 30, x = r(2) * (w + 20) - 20, up = 1 + Math.floor(r(3) * 3); rect(g, x, cut[i] - up, bw, up, S[i]); rect(g, x + 4, cut[i] - up - 1, bw * 0.5, 1, S[i]); if (i > 3) rect(g, x + bw * 0.4, cut[i] + 1 + Math.floor(r(4) * 3), bw * 0.7, 1, S[i - 1]); }
  for (let n = 0; n < w * h / 900; n++) rect(g, hash(n + 400) * w, hash(n + 500) * hy * 0.5, 1, 1, S[4 + (n % 3)]);      // the first stars
  // far off: what is left of something very large, its ribs standing out of the sea
  { const n = 6, x0 = mid - Math.min(mid * 0.98, h * 1.25), span = Math.min(mid * 0.8, h * 0.86); for (let i = 0; i < n; i++) { const u = i / (n - 1), top = h * (0.2 + 0.27 * Math.sin(Math.PI * (0.15 + 0.8 * u))), bx = x0 + u * span, lean = h * 0.13; for (let y = 0; y < top; y++) { const v = y / top, x = bx + lean * (Math.sin(v * 2.5) - v * 0.1), tk = Math.max(1, Math.round(h * 0.062 * Math.pow(1 - v, 0.7))); if (i === 3 && v > 0.62) break; rect(g, x - tk / 2, hy - y, tk, 1, P.far); if (tk > 1) rect(g, x + tk / 2 - 1, hy - y, 1, 1, P.farL); if (tk > 4 && (y + i * 5) % 13 === 0) rect(g, x - tk / 2, hy - y, tk - 2, 1, P.sky[3]); } }
    for (let x = 0; x < span + 16; x++) { const y = hy - 3 - Math.round(3 * Math.sin(x / (span + 16) * Math.PI)); rect(g, x0 - 4 + x, y, 1, hy - y, P.far); if (x % 6 < 4) rect(g, x0 - 4 + x, y, 1, 1, P.farL); } }
  // and a ring that something used to turn, broken
  { const R = h * 0.4, rx = mid + Math.min((w - mid) * 0.82, h * 1.15), ry = hy - R * 0.42; for (let y = -Math.ceil(R); y <= R; y++) for (let x = -Math.ceil(R); x <= R; x++) { const d = Math.hypot(x, y); if (d > R || d < R * 0.8 || ry + y > hy) continue; const a = Math.atan2(y, x), seg = Math.floor((a + Math.PI) / 0.42); if (seg === 6 || (seg === 10 && d > R * 0.88) || (seg === 5 && d < R * 0.9)) continue; const joint = Math.abs(((a + Math.PI) % 0.42) - 0.02) < 1.2 / R; rect(g, rx + x, ry + y, 1, 1, joint ? S[3] : d > R - 1.3 && y < 0 ? P.farL : d < R * 0.8 + 1.4 && y > -R * 0.7 ? P.farL : P.far); } }
  // the sea between: flat, with the sky lying in it
  rect(g, 0, hy, w, floor - hy, mix(S[2], P.water[4], 0.5)); rect(g, 0, hy, w, 1, S[6]); for (let n = 0; n < w / 5; n++) { const v = hash(n + 90), y = hy + 1 + Math.floor(v * v * (floor - hy - 2)), x = hash(n + 130) * w, near = Math.abs(x - sx) < sr; rect(g, x, y, 3 + v * 12, 1, near ? S[n % 2 ? 6 : 5] : n % 3 ? S[3] : mix(S[4], P.water[3], 0.4)); }
  // the eight standing stones, four a side; their lights are drawn over them as they sound
  stones(w, h, mid, floor).forEach(({ x, y, bw, i }) => { const bh = floor - y; for (let j = 0; j < bh; j++) { const slant = Math.max(0, Math.round((i % 2 ? bw * 0.6 : bw * 0.35)) - j), a = i & 2 ? slant : 0, b = i & 2 ? 0 : slant, chip = hash(i * 17 + (j >> 2)) > 0.86 ? 1 : 0; rect(g, x + a, y + j, bw - a - b, 1, P.mid); const lit = x < sx ? x + bw - b - 1 - chip : x + a; rect(g, lit, y + j, 1, 1, chip ? P.mid : P.midL); rect(g, x < sx ? x + a : x + bw - b - 2, y + j, 2, 1, P.midD); } rect(g, x + 1, y + Math.round(bh * 0.58), bw - 2, 1, P.midD); rect(g, x + 1, y + Math.round(bh * 0.8), bw - 2, 1, P.midD); });
  // the shelf the tanks stand on, wet at its edge
  const F = P.ground, d = h - floor; rect(g, 0, floor, w, d, F[1]); for (let x = 0; x < w;) { const q = 7 + Math.floor(hash(x + 3) * 17), up = hash(x + 5) > 0.72 ? 1 : 0; rect(g, x, floor - up, q - 1, 1 + up, F[2]); rect(g, x, floor - up, Math.max(2, q * 0.4), 1, F[3]); rect(g, x + q - 1, floor + 1, 1, d, F[0]); if (d > 4 && hash(x + 9) > 0.5) rect(g, x + 2, floor + 3 + Math.floor(hash(x) * (d - 4)), 3, 1, F[2]); x += q; } rect(g, 0, h - 2, w, 2, F[0]);
  // what grows on it: square leaves, and one plant of crystal
  for (const [x, s, k] of [[0.03, 1, 0], [0.2, 0.6, 1], [0.83, 0.7, 0], [0.965, 1.1, 1]]) { const X = Math.round(x * w), z = Math.round(h * 0.12 * s), A = k ? [mix(PINK, S[3], 0.55), mix(PINK, S[3], 0.2), ROSE] : [mix(P.water[4], F[0], 0.3), mix(P.water[3], S[2], 0.25), P.water[2]]; for (let i = 0; i < 7; i++) { const r = hash(i + X), bx = X + (i - 3) * z * 0.22, bh = z * (0.4 + 0.6 * r) * (1 - Math.abs(i - 3) * 0.16); if (k) { for (let j = 0; j < bh; j++) rect(g, bx + (i - 3) * j * 0.12, floor - j, j > bh - 2 ? 1 : 3, 1, A[i % 2]); rect(g, bx + (i - 3) * bh * 0.12, floor - bh, 1, 2, A[2]); } else { rect(g, bx, floor - bh, 3, bh, A[0]); rect(g, bx - 1, floor - bh, 4, 2, A[1]); rect(g, bx, floor - bh, 2, 1, A[2]); if (bh > 7) rect(g, bx + 2, floor - bh * 0.5, 3, 2, A[1]); } } }
  sheets.set(id, c); return c;
}
function stones(w, h, mid, floor) { const out = []; for (let i = 0; i < 8; i++) { const left = i < 4, n = left ? 3 - i : i - 4, room = left ? mid : w - mid, gap = Math.max(9, Math.min(h * 0.3, (room - h * 0.3) / 4)), bw = Math.round(Math.max(6, Math.min(13, gap * 0.62))), x = Math.round(left ? mid - h * 0.31 - n * gap - bw : mid + h * 0.31 + n * gap), tall = h * [0.33, 0.46, 0.38, 0.52, 0.5, 0.36, 0.47, 0.31][i]; out.push({ i, x, bw, y: Math.round(floor - tall) }); } return out; }
const RUNES = [["###", "#..", "###", "..#", "###"], [".#.", "###", ".#.", "#.#", "#.#"], ["#.#", "###", "..#", ".##", "#.."], ["##.", ".##", "#.#", ".#.", "###"], ["#..", "###", "#.#", "###", "..#"], ["###", ".#.", "#.#", ".#.", "###"], [".##", "#..", "###", "..#", "##."], ["#.#", ".#.", "###", ".#.", ".#."]];
// the whole place behind the tank. o: w, h, floor, mid; views the eight tanks; t; calm nothing drifts
function scene(g, T, o) {
  const { w, h, floor, mid, t, views } = o, P = colours(T); g.drawImage(still(w, h, mid, floor, P), 0, 0);
  const hy = floor - Math.round(h * 0.13);
  for (let i = 0; i < w / 26; i++) { const v = hash(i + 700), x = (hash(i + 710) * w + t * (1.5 + 3 * v)) % (w + 14) - 14; rect(g, x, hy + 2 + v * (floor - hy - 4), 5 + 8 * v, 1, Math.floor(t * 1.5 + i) % 4 ? P.sky[4] : P.sky[6]); }      // light moving on the sea
  if (views) stones(w, h, mid, floor).forEach(({ i, x, y, bw }) => {
    const V = views[i], on = V.loud > 0.02, l = Math.min(1, V.loud * 1.5), c = on ? (V.hit >= 0 && V.hit < 0.09 ? "#ffffff" : V.held ? CYAN : PINK) : P.midL, rx = x + ((bw - 3) >> 1), ry = y + Math.round(bw * 0.8) + 2; RUNES[i].forEach((r, j) => [...r].forEach((q, n) => { if (q === "#") rect(g, rx + n, ry + j, 1, 1, c); }));
    if (on) { const n = Math.round(l * (floor - ry - 10)); for (let j = 0; j < n; j += 3) rect(g, rx + 1, floor - 3 - j, 1, 2, c); }                  // how loud, as a line of light climbing it
  });
}
// what drifts in front: dust, snow or sparks, and the rain that is falling everywhere
function weather(g, T, o) {
  const { w, h, floor, t, rain } = o, P = colours(T), n = Math.round(w * h / 1300);
  for (let i = 0; i < n; i++) { const r = hash(i + 900), s = hash(i + 950), up = P.hot > 0.3, sp = up ? 9 + 14 * r : P.cold > 0.3 ? -(6 + 8 * r) : 1.5 + 2.5 * r, y = ((hash(i + 970) * floor - t * sp) % floor + floor) % floor, x = (s * w + Math.sin(t * (0.3 + 0.4 * r) + i) * 7 + t * (up ? 2 : 1.2) + w) % w, big = r > 0.7 ? 2 : 1; rect(g, x, y, big, big, up ? (i % 2 ? "#ff8a3c" : "#ffd060") : P.cold > 0.3 ? "#e8fbff" : i % 3 ? P.sky[5] : P.water[1]); }
  if (rain > 0.02) for (let i = 0; i < rain * w * 0.3; i++) { const r = hash(i + 40), y = ((r * 97 + t * (150 + 60 * hash(i))) % (floor + 8)) - 8, x = hash(i + 60) * w; rect(g, x, y, 1, 5, i % 3 ? P.sky[4] : P.water[2]); if (y > floor - 8) rect(g, x - 1, floor - 1, 3, 1, P.water[2]); }
}

// ---------------------------------------------------------------- the creatures
// What lives in the tanks: drawn by hand, dot by dot, facing right, no outlines. Each has five tones that go from cream through its own
// colour to violet, a part that moves (a tail, legs, a lure, gills), and something it does when it is heard.
const INKS = {                                              // letters to colours, a set for each
  1: { a: "#5e1a4c", b: "#b92b50", c: "#ff5a3c", d: "#ff9a48", e: "#ffe29a", w: "#fff6e4", k: "#1a0f28" },
  2: { a: "#2a4a86", b: "#c8dcf0", c: "#4df0e0", p: "#ff3f8e", k: "#1a0f28" },
  3: { a: "#5a2a86", b: "#a83a94", c: "#f25fa7", d: "#ff9cc4", e: "#ffe0ee" },
  4: { a: "#4a1646", b: "#9c1f48", c: "#e03a44", d: "#ff7a50", e: "#ffd08a", w: "#fff6e4", k: "#1a0f28" },
  5: { a: "#143050", b: "#17626e", c: "#22a884", d: "#8cf06a", e: "#f6ff9a", w: "#fff6e4", k: "#1a0f28" },
  6: { a: "#1c1a50", b: "#2c3a8e", c: "#4568c6", d: "#80acee", e: "#dcecff", w: "#fff6e4", k: "#120c22" },
  7: { a: "#2a1546", b: "#56225e", c: "#8c336a", d: "#c84f68", e: "#ff9a68", m: "#12081c", r: "#c22a5c", w: "#fff6e4", k: "#1a0f28", l: "#d8fff0" },
  8: { a: "#5a3678", b: "#a4628e", c: "#e59c96", d: "#ffcfae", e: "#fff2d8", m: "#8c2f68", k: "#1a0f28", x: "#a4628e" },
  9: { a: "#94296c", b: "#e85a94", c: "#ff94b6", d: "#ffc4d0", e: "#fff0ee", g: "#c01a66", h: "#ff3f8e", w: "#ffffff", k: "#1a0f28" },
};
const ART = {
  1: ["........bbb........", ".......bccdb.......", "a.....bccddddb.....", "bb...bccdddeeddb...", "bcb.bcccddeeeeddc..", ".bcbccccdddeedwwkc.", "..bcccccddddddwkkcc", ".bcbbcccccddddddcb.", "bcb..bbcccccccccb..", "bb.....bbbccccbb...", "a.......bab.ba.....", ".......ba...b......"],
  2: ["..bbb.", "ppcccbk", "..aab."],
  3: ["....ddddd....", "..ddeeeeddd..", ".cdeeddddddc.", ".cdedcddcdcc.", "ccddccddccdcb", "cccdcccdcccbb", "bcccccccccbbb", ".bacbacbacba."],
  4: [".bc...........cb.", "bcd...........dcb", "bd.b...w.w...b.db", "bcdb..wkwkw..bdcb", ".bcb...c.c...bcb.", "..bb.ccdddcc.bb..", "...bccddeeddccb..", "..bccdddddddddcb.", "..abcccddddccccb.", "...aabcccccccba.."],
  7: ["...........dddd.........", "........cdddeeddd.......", "......ccccddddddddc.....", "a....ccccccdddddwwdc....", "ba..bccccccccdddwkddc...", "bba.bbccccccccccddddcc..", ".bbbbbbccccccccccccccdd.", "..bbbbbbccccccccbwbwbwb.", "..babbbbbcccccbmmmmmmm..", ".bbabbbbbbcccbmrrmmmm...", "bba.abbbbbbccbmrrrmmw...", "ba..aabbbbbbccbmwmwmwd..", "a....aabbbbbbcccwcwcdc..", "......aaabbbbbccccccc...", "........aaabbbbbbb......", "...........aaaa........."],
  8: ["......cdd...cddd...cdd......", "....cdeeec.cdeeeec.cdeeeec..", "...cdeeeddbdeeeeddbdeeeeedc.", "..bcdeeddcbddeeddcbddeeeeddc", "..bcddddccbcddddccbcddkkdddd", "..bccddccabccddccabccdkkddem", "..abccccaaabcccaaaabccddddem", "...aabbaa..abbbaa...abbbccm."],
  9: ["..................dddddd....", "................ddeeeeeedd..", "aa.............ddeeeeeeeeddc", "abba...........deekkeeekkedc", ".abcb.....cddddceekweeekwedc", ".abccccccdddeeeddeeeeeeeeedc", "..abbccccddddddddcekeeekeedb", "..aabbbbcccccddddccekkkeedcb", "....aabbbbbcccccccbccddddcb.", ".......aabbbbbbbbb..bbbbb..."],
};
const SMALL = {                                          // for a small tank and for the Move's screen
  1: ["b....ccc...", "bb.cccdddc.", ".bcccddewkc", "bb.bccccdc.", "b....bcc..."], 2: ["p.bbb.", ".pccck", "p.ab.."], 3: ["..ddddd..", ".ddeeddc.", "cdddddccc", "bcccccccb", ".b.b.b.b.", ".b..b..b.", "..b..b.b."],
  4: ["c.........c", "cd.w...w.dc", ".c.ccccc.c.", "..ckcccke..", "..ccccccc..", ".b.b.b.b.b."], 5: ["..cc......cc..", ".cddc....cdewd", "cc..cd..dc.dkd", "c....cddc..cc.", "......bb......"], 6: ["c.....ccccc...", "cc..cccccccdd.", ".cccccccccdwkd", "..bbccccccdddd", "...beeeeeee...", "....bb..bb...."],
  7: ["......bbl..", "..cccb..l..", ".cdddcc....", "bccddwkc...", ".bccccccw..", "bbbccmmw...", "b.bbccccc..", "...bbbb...."], 8: ["..cd.cd.cd..", ".cddxcdxddd.", "ccddxcdxdkdd", "bccdxccxcddm", ".bccxbcxbcc.", ".b.b.b.b.b.."], 9: [".......h.h.h", "........hhh.", "b......ddddd", "bb....hdkddk", ".bccccdddddd", "..bccccdkkd.", "..bbccccdd..", "...b..b....."],
};
const tri = (v) => 2 * Math.abs(2 * (v - Math.floor(v + 0.5))) - 1;
const HALF = { 1: [9, 6], 2: [9, 5], 3: [6.5, 8], 4: [8.5, 6], 5: [14, 5], 6: [16, 7], 7: [12, 9], 8: [14, 6], 9: [14, 7] };      // half its length, half its height
// put(x, y, colour): one dot, from its middle; right is the way it faces, down is down. o: t, f how awake, flash since it was heard, u how far on its way, slow (cold), n which one it is
function creature(put, kind, o) {
  const { t, f, flash = 9, u = 0, slow = 1, n = 0 } = o, P = INKS[kind], hot = flash >= 0 && flash < 0.14, w = (t * (4 + 10 * f) * slow + n * 1.7);
  const stamp = (rows, ox, oy, bend) => rows.forEach((r, j) => { for (let i = 0; i < r.length; i++) if (r[i] !== ".") put(ox + i, oy + j + (bend ? Math.round(bend(i)) : 0), P[r[i]]); });
  if (kind === 1) { stamp(ART[1], -9, -6, (i) => i < 8 ? Math.sin(w - i * 0.35) * 1.7 * (8 - i) / 8 : 0); const fin = Math.sin(w * 0.8) > 0 ? 1 : 0; put(1, 2 + fin, P.b); put(0, 3 + fin, P.b); put(-1, 3 + fin, P.a); put(1, 3 + fin, P.a); if (hot) { put(10, 0, P.w); put(10, 1, P.k); } }
  if (kind === 2) for (let q = 0; q < 5; q++) { const x = Math.round((q - 2) * 4 + Math.sin(w * 0.3 + q * 2) * 1.5), y = Math.round(((q * 5) % 7 - 3) * 1.3 + Math.sin(w * 0.4 + q)); ART[2].forEach((r, j) => { for (let i = 0; i < r.length; i++) if (r[i] !== ".") put(x + i - 3 + (i < 2 && Math.sin(w * 1.6 + q) > 0 ? 0 : 0), y + j - 1 + (i < 1 && Math.sin(w * 1.6 + q * 2) > 0 ? 1 : 0), P[hot && r[i] === "c" ? "b" : r[i]]); }); }
  if (kind === 3) {                                      // it squeezes, and what hangs from it follows late
    const sq = u < 0.35 ? Math.sin(u / 0.35 * Math.PI) : 0, rows = ART[3]; for (let k = 0; k < 7; k++) { const x0 = (k - 3) * 1.8 * (1 - 0.35 * sq), len = k % 2 ? 11 : 7; for (let j = 0; j < len; j++) put(Math.round(x0 + Math.sin(w * 0.35 - j * 0.5 + k) * (0.4 + j * 0.16)), 2 + j - Math.round(sq * 2), j > len - 3 ? P.a : k % 2 ? P.b : j & 1 ? P.c : P.d); }
    rows.forEach((r, j) => { const e = 1 - 0.28 * sq * (j / 7); for (let i = -7; i <= 7; i++) { const q = Math.round(i / e) + 6; if (q >= 0 && q < 13 && r[q] !== ".") put(i, j - 6 - Math.round(sq * 2), hot ? P.e : P[r[q]]); } });
  }
  if (kind === 4) { for (const s of [-1, 1]) for (let q = 0; q < 3; q++) { const up = Math.sin(w * 1.5 + q * 2 + s) > 0 ? 1 : 0, x = s * (5 + q * 1.5); put(Math.round(x), 4 - q * 0.5 | 0, P.b); put(Math.round(x + s), 5 - up, P.b); put(Math.round(x + s * 2), 6 - up, P.a); } const snap = hot ? 1 : 0; ART[4].forEach((r, j) => { for (let i = 0; i < r.length; i++) if (r[i] !== ".") { const claw = j < 5 && (i < 4 || i > 12); put(i - 8, j - 5 - (claw ? snap + (Math.sin(w * 0.5 + (i < 8 ? 0 : 2)) > 0.3 ? 1 : 0) : 0), P[r[i]]); } }); }
  if (kind === 5) {                                      // a ribbon that is all muscle; it lights along itself as it lets go
    const L = 28; for (let s = 0; s <= L; s++) { const q = s / L, y = Math.sin(s * 0.42 - w * 0.9) * (3.6 - 2.6 * q), tk = q < 0.12 ? 1 : q < 0.3 ? 2 : 3, x = s - 14, lit = hot && (s + Math.floor(t * 60)) % 6 < 3, Y = Math.round(y); for (let j = -1; j <= tk; j++) put(x, Y + j - 1, lit ? (j & 1 ? "#ffffff" : P.e) : j === -1 ? (s % 2 ? P.b : P.a) : j === 0 ? P.d : j === tk ? P.a : s % 5 === 0 ? P.e : j === 1 ? P.c : P.b); }
    const y = Math.round(Math.sin(28 * 0.42 - w * 0.9)); for (const [x, j, c] of [[13, -2, "c"], [14, -2, "d"], [15, -2, "d"], [16, -1, "d"], [17, -1, "c"], [14, -1, "d"], [15, -1, "w"], [15, 0, "k"], [14, 0, "c"], [16, 0, "c"], [17, 0, "c"], [13, 1, "b"], [14, 1, "b"], [15, 2, "a"], [16, 2, "b"], [13, 2, "a"], [14, 2, "a"]]) put(x, y + j, P[c]); if (!hot) { put(16, y + 1, P.r || "#c22a5c"); put(17, y + 1, "#c22a5c"); }
  }
  if (kind === 6) {                                      // drawn from its back and its belly, column by column
    const back = [0, 0, 1, 1, 1, 0, 0, -1, -1, -2, -3, -3, -4, -4, -5, -5, -5, -5, -6, -6, -6, -6, -6, -6, -6, -5, -5, -5, -4, -4, -3, -2, -1], belly = [1, 1, 2, 2, 2, 2, 3, 3, 3, 4, 4, 4, 5, 5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 6, 6, 6, 5, 5, 5, 4, 4, 3, 2];
    for (let i = 0; i < 33; i++) { const b = i < 14 ? Math.sin(w * 0.22 - i * 0.16) * 2.2 * (14 - i) / 14 : 0, y0 = Math.round(back[i] + b), y1 = Math.round(belly[i] + b); for (let y = y0; y <= y1; y++) { const v = (y - y0) / Math.max(1, y1 - y0); put(i - 16, y, y === y0 && i > 8 ? P.d : v < 0.3 && i > 6 ? P.c : v < 0.62 || i < 12 ? P.b : i > 14 ? (i % 2 ? P.e : P.d) : P.a); } }
    const b = Math.round(Math.sin(w * 0.22) * 2.2); for (const [x, y, c] of [[-17, -1, "c"], [-18, -2, "c"], [-19, -3, "d"], [-20, -3, "b"], [-17, 2, "b"], [-18, 3, "b"], [-19, 3, "a"], [-18, -1, "b"], [-18, 2, "a"]]) put(x, y + b, P[c]);
    const fl = Math.round(Math.sin(w * 0.25) * 1.4); for (let q = 0; q < 6; q++) { put(1 - q, 4 + q * 0.5 + (q > 2 ? fl : 0) | 0, P.a); put(2 - q, 4 + q * 0.5 + (q > 2 ? fl : 0) | 0, P.c); } put(9, 0, P.w); put(9, 1, P.k); put(10, 1, P.k); for (let q = 0; q < 5; q++) put(11 + q, 2 - (q > 2 ? 1 : 0), P.a);
  }
  if (kind === 7) {                                      // its lamp swings in front of it. It bites when it is time
    const bite = o.bite >= 0 && o.bite < 0.16, glow = o.lure >= 0 ? Math.max(0, 1 - o.lure / 0.5) : 0, open = bite ? 0 : 1 + (glow > 0.5 ? 1 : 0); ART[7].forEach((r, j) => { for (let i = 0; i < r.length; i++) { const q = r[i]; if (q === ".") continue; const jaw = j > 7 && i > 12, wag = i < 6 ? Math.round(Math.sin(w * 0.6 - i * 0.4) * 1.4 * (6 - i) / 6) : 0; if (bite && jaw && j < 11 && (q === "m" || q === "r")) { put(i - 12, j - 8, P.c); continue; } put(i - 12, j - 8 + wag + (jaw && j > 10 ? (bite ? -1 : open - 1) : 0), P[q]); } });
    const sw = Math.sin(t * 1.9 * slow + n) * 1.6, lx = Math.round(13 + sw), ly = Math.round(-10 + Math.cos(t * 1.9 + n) * 0.8); for (const [x, y] of [[0, -9], [1, -10], [2, -11], [4, -12], [6, -13], [8, -13], [10, -12], [12, -11]]) { const v = x / 12; put(Math.round(x + sw * v), y, P.d); put(Math.round(x + 1 + sw * v), y, P.c); }
    const c = glow > 0.05 ? "#ffffff" : P.l; for (const [x, y] of [[0, 0], [1, 0], [0, 1], [1, 1]]) put(lx + x, ly + y, c); for (const [x, y] of [[-1, 0], [2, 0], [-1, 1], [2, 1], [0, -1], [1, -1], [0, 2], [1, 2]]) put(lx + x, ly + y, "#5cf2da"); if (glow > 0.05) { const r = 3 + Math.round((1 - glow) * 5); for (const [x, y] of [[r, 0], [-r, 0], [0, r], [0, -r], [r - 1, r - 1], [1 - r, r - 1], [r - 1, 1 - r], [1 - r, 1 - r]]) { put(lx + x, ly + y, glow > 0.4 ? "#d8fff0" : "#22bdbd"); } }
  }
  if (kind === 8) {                                      // eight legs, two and two, and never in a hurry
    for (const far of [1, 0]) for (let q = 0; q < 4; q++) { const go = tri(o.walk * 0.5 + q * 0.25 + far * 0.5), x = -10 + q * 5.8 + far * 1.5 + go * 1.6, up = go > 0.2 && f > 0.06 ? 1 : 0; for (let j = 0; j < 4; j++) for (let i = 0; i < 3; i++) put(Math.round(x + i), 2 + j - up, far ? P.a : i === 0 ? P.b : j < 2 ? P.d : P.c); put(Math.round(x), 6 - up, far ? P.a : P.e); put(Math.round(x + 2), 6 - up, far ? P.a : P.e); }
    const br = Math.sin(t * 2.2 + n) > 0.4 ? 1 : 0; ART[8].forEach((r, j) => { for (let i = 0; i < r.length; i++) if (r[i] !== ".") { const c = hot && r[i] === "m" ? "#ff3f8e" : P[r[i]]; put(i - 14, j - 5 - (j < 3 ? br : 0), c); if (br && j === 2) put(i - 14, j - 5, c); } });
  }
  if (kind === 9) {                                      // gills like feathers, and a face that has never known trouble
    const fl = hot ? 1 : 0; for (const [x0, y0, dx, dy, s] of [[3, -4, -0.9, -1, 0], [6, -6, -0.35, -1.2, 1], [1, -1, -1.2, -0.45, 2], [10, -6, 0.35, -1.2, 3], [13, -4, 0.8, -1, 4]]) for (let j = 0; j < 5 + fl; j++) { const wv = Math.sin(t * (2.4 + 3 * f) - j * 0.7 + s) * 0.35 * j, x = Math.round(x0 + dx * j + wv), y = Math.round(y0 + dy * j); put(x, y, P.g); if (j) { put(x + 1, y, hot ? "#ffffff" : P.h); if (j % 2) put(x - 1, y + 1, P.h); } }
    for (const [x, q] of [[-5, 0], [-2, 1.6]]) { const s = Math.round(Math.sin(w * 0.6 + q) * 1.4); for (let j = 0; j < 4; j++) { put(x + Math.round(s * j / 3), 3 + j, j < 3 ? P.c : P.b); put(x + 1 + Math.round(s * j / 3), 3 + j, P.b); } }
    const tail = (i) => i < 12 ? Math.sin(w * 0.55 - i * 0.35) * 2.4 * (12 - i) / 12 : 0; for (let i = 0; i < 11; i++) { const y = Math.round(-3 + i * 0.25 + tail(i)); put(i - 15, y - 1, P.b); put(i - 15, y, P.c); } stamp(ART[9], -14, -5, tail);
    if (hot) for (const [x, y, c] of [[6, 2, "k"], [7, 2, "g"], [8, 2, "k"], [6, 3, "k"], [7, 3, "h"], [8, 3, "k"]]) put(x, y, P[c]);      // (it sings)
  }
}
// the small ones: a stamp in its own colours
export function little(g, kind, cx, cy, dir) {
  const q = SMALL[kind], w = q[0].length, h = q.length, x0 = Math.round(cx - w / 2), y0 = Math.round(cy - h / 2), P = INKS[kind];
  q.forEach((row, j) => { for (let i = 0; i < w; i++) { const p = row[dir < 0 ? w - 1 - i : i]; if (!p || p === ".") continue; g.fillStyle = P[p]; g.fillRect(x0 + i, y0 + j, 1, 1); } });
}
little.colour = (kind, letter) => INKS[kind][letter];
const littleSize = (kind) => [SMALL[kind][0].length, SMALL[kind].length];
const littleAt = (kind, i, j, dir) => { const r = SMALL[kind][j]; return r ? r[dir < 0 ? SMALL[kind][0].length - 1 - i : i] || "." : "."; };

// ---------------------------------------------------------------- the tank
const M = METAL;
const BODY = [["#ecfff8", "#a4ece6", "#58b0c0", "#2d6488"], ["#f2f6ff", "#aebbe0", "#6874aa", "#383c70"], ["#ffd6a8", "#ec8a5e", "#b44660", "#602452"], ["#ffd394", "#cc8050", "#884646", "#48264c"], ["#fff2d6", "#f2c89e", "#bc7e80", "#664268"]];      // GLASS, STEEL, CLAY, WOOD, SKIN: lit to shaded
const STONEC = [[["#b8c8e0", "#7484a8", "#434a78"], ["#d8b8c8", "#94688c", "#54386a"], ["#a8d8c8", "#5c9890", "#345a70"]], [["#ffe0ee", "#ff3f8e", "#8c2468"], ["#dcfff0", "#22bdbd", "#17456f"], ["#fff2b4", "#ff8a3c", "#9c2c54"]], [["#fff2b4", "#ffc23c", "#b05a2c"], ["#fff2b4", "#ffc23c", "#b05a2c"], ["#ffe0c0", "#f28a4c", "#9c3c4c"]], [["#fff6d0", "#ffd060", "#a8583c"], ["#fff6d0", "#ffd060", "#a8583c"], ["#fff6d0", "#ffd060", "#a8583c"]]];
const line = (g, x0, y0, x1, y1, k, c) => { const n = Math.max(1, Math.ceil(Math.max(Math.abs(x1 - x0), Math.abs(y1 - y0)))); for (let i = 0; i <= n; i++) rect(g, x0 + (x1 - x0) * i / n - (k >> 1), y0 + (y1 - y0) * i / n - (k >> 1), k, k, c); };
const LID = [0, 0, 0, 0, 1, 1, 0, 0, 0, 1, 1, 1];
// how the wall runs: 1 straight, less where the tank narrows. h 0 the floor, 1 the rim; v SHAPE. A pipe is straight, a bowl is round below, a bell is narrow above, a dish is round, a slab is straight
const CUT = [0, 1, 0.1, 1, 0], CONE = [0, 0, 1, 0, 0], at5 = (A, v) => { const p = Math.min(3.999, v * 4), i = Math.floor(p); return A[i] + (A[i + 1] - A[i]) * (p - i); };
const wall = (v, h) => { const b = Math.max(0, 1 - h / 0.45); return 1 - at5(CUT, v) * 0.42 * b * b - at5(CONE, v) * 0.42 * Math.pow(Math.max(0, h), 1.5); };
// cracks: where they start on the glass and how they run, each longer as CRACK goes up
const CRACKS = [[[-0.5, 0.18], [-0.36, 0.1], [-0.3, 0.24], [-0.16, 0.12], [-0.08, 0.2], [0.04, 0.02]], [[0.5, -0.12], [0.38, -0.2], [0.33, -0.04], [0.2, -0.16], [0.1, -0.08]], [[0.22, 0.5], [0.2, 0.36], [0.3, 0.28], [0.18, 0.16], [0.26, 0.04], [0.14, -0.04]], [[-0.2, -0.5], [-0.24, -0.36], [-0.12, -0.28], [-0.2, -0.16], [-0.06, -0.12]]];
// a block of old metal: lit from above, dark below
const block = (g, x, y, w, h, a = 1) => { rect(g, x, y, w, h, M[a + 1]); rect(g, x, y, w, 1, M[a]); if (h > 2) rect(g, x, y + h - 1, w, 1, M[Math.min(4, a + 2)]); if (w > 4) rect(g, x + w - 1, y, 1, h, M[Math.min(4, a + 2)]); };

// ---- the tank. It can lean, turn over and fly, and its water stays level: every dot asks where it is inside the tank
// w, h: the picture. H: the tank's height in dots. big: with its place and every detail; else a small one, for a key.
// views: the eight, for the standing stones. grips: draw what a finger can take hold of. Gives back where those are
export function tank(g, T, o) {
  const { w, h, H: H0, t, big = false, grips = false, low = big ? 9 : 3 } = o, water = T.water, material = T.material, kindC = T.creature, P = colours(T), cold = Math.max(0, 0.5 - T.heat) * 2, hot = Math.max(0, T.heat - 0.5) * 2, k = big ? 2 : 1;
  const floor = h - low, beam = big ? 5 : 2, mid = Math.round(w / 2), near = 0.74 + 0.26 * T.z, H = Math.round(H0 * T.hs * near), W = Math.round(H0 * T.hs * T.asp * near), restY = floor - H0 / 2 - (big ? 1 : 0);
  const cx = mid + T.x * H0, cy = restY - T.y * H0 + (H0 - H) / 2, ca = Math.cos(T.ang), sa = Math.sin(T.ang), out = (lx, ly) => [cx + lx * ca + ly * sa, cy + lx * sa - ly * ca];      // from inside the tank (ly up) to the picture
  const th = k, kind = T.k, hw = W / 2, hh = H / 2, wide = (ly) => hw * wall(T.shape, (ly + hh) / H), rim = wide(hh), tl = out(-rim, hh), tr = out(rim, hh), bl = out(-wide(-hh), -hh), br = out(wide(-hh), -hh), beatOn = T.a && T.p % 0.25 < 0.05, lamp = T.loud > 0.02 ? (T.held ? CYAN : PINK) : M[2];
  if (big) scene(g, T, { w, h, floor, mid, t, views: o.views });
  const L0 = (x0, y0, x1, y1, a = 1) => line(g, x0, y0, x1, y1, 1, M[a]), slab = (x, y, a, b, q = 1) => block(g, x, y, a, b, q);
  // ---- what holds it
  const ground = () => { if (!big) rect(g, 0, floor, w, 1, M[3]); };
  if (kind <= 2) {                                       // a carriage on a rail, and its lines
    const a = H0 * 0.62; if (big) { rect(g, 0, beam - 3, w, 2, M[3]); rect(g, 0, beam - 3, w, 1, M[2]); for (let x = 6; x < w; x += 14) rect(g, x, beam - 2, 1, 1, M[4]); } else rect(g, mid - H0 * 0.8, beam, H0 * 1.6, 1, M[3]);
    if (kind === 2) { L0(mid, beam, ...tl); L0(mid, beam, ...tr); if (big) { block(g, mid - 7, beam - 3, 14, 6, 1); rect(g, mid - 2, beam - 1, 4, 2, beatOn ? "#ffffff" : lamp); rect(g, mid - 6, beam + 3, 3, 2, M[3]); rect(g, mid + 3, beam + 3, 3, 2, M[3]); } else rect(g, mid - 1, beam - 1, 3, 3, M[1]); }
    else for (const s of [-1, 1]) { const x = mid + s * a; L0(x, beam, ...(s < 0 ? tl : tr)); if (big) { block(g, x - 4, beam - 3, 8, 6, 1); rect(g, x - 1, beam - 1, 2, 2, beatOn ? "#ffffff" : lamp); } }
  }
  if (kind === 3) { ground(); const y0 = (bl[1] + br[1]) / 2, x0 = (bl[0] + br[0]) / 2, n = 8; for (const s of [-1, 1]) { let px = mid + s * H0 * 0.28, py = floor; for (let i = 1; i <= n; i++) { const u = i / n, x = mid + (x0 - mid) * u + s * H0 * 0.28 + (i === n ? 0 : (i & 1 ? 1 : -1) * H0 * 0.1), y = floor + (y0 - floor) * u; line(g, px, py, x, y, big ? 2 : 1, M[i & 1 ? 1 : 2]); px = x; py = y; } } if (big) block(g, mid - H0 * 0.5, floor - 2, H0, 3, 1); }
  if (kind === 4) {                                      // a pad, and what throws it up
    ground(); const up = T.y > 0.12 ? 0 : H0 * 0.1; slab(mid - W * 0.55, floor - up - 1, W * 1.1, big ? 3 : 1); if (up && big) for (const s of [-1, 1]) block(g, mid + s * W * 0.3 - 2, floor - up + 2, 4, up, 2);
    if (T.air > 0.05) for (let i = 0; i < 7; i++) { const x = cx + (i - 3) * W * 0.12, y = cy + H * 0.56 + (i & 1) * 2, q = H0 * (0.14 + 0.16 * hash(i + Math.floor(t * 18))) * (1 - Math.abs(i - 3) * 0.18); for (let j = 0; j < q && y + j < floor; j++) rect(g, x - (1 - j / q) * k, y + j, Math.max(1, 2 * k * (1 - j / q)), 1, j < q * 0.3 ? "#ffffff" : j < q * 0.65 ? CYAN : PINK); }
  }
  if (kind === 5) { ground(); for (const s of [-1, 1]) { line(g, mid + s * H0 * 0.66, floor, cx, cy, big ? 3 : 1, M[3]); line(g, mid + s * H0 * 0.66 - (big ? 1 : 0), floor, cx - (big ? 1 : 0), cy, 1, M[1]); } if (big) for (const s of [-1, 1]) block(g, mid + s * H0 * 0.66 - 5, floor - 2, 10, 3, 1); }
  if (kind === 6) { const s0 = T.a ? 16 * (T.n + T.p) : 0, sp = H0 * 0.23, wx = H0 * 0.37; for (let x = 0; x < w; x++) { const s = s0 + (x - mid - wx) / sp; let v = 0; if (T.bumps) for (let i = 0; i < 16; i++) { const d = Math.abs((((s - i) % 16) + 24) % 16 - 8); v = Math.max(v, T.bumps[i] * Math.max(0, 1 - d / 0.7)); } const y = floor - Math.round(v * H0 * 0.13); rect(g, x, y, 1, floor + 1 - y, v > 0.02 ? P.water[4] : M[3]); if (v > 0.02) rect(g, x, y, 1, 1, P.water[2]); else if (big && Math.floor(s * 2) % 3 === 0) rect(g, x, y, 1, 1, M[2]); } }
  const post = () => { rect(g, mid - (k >> 1), beam, k, floor - beam, M[2]); if (big) { rect(g, mid - 1, beam, 1, floor - beam, M[1]); block(g, mid - 8, beam - 3, 16, 5, 1); rect(g, mid - 1, beam - 1, 3, 1, lamp); block(g, mid - H0 * 0.3, floor - 2, H0 * 0.6, 3, 1); } else rect(g, mid - H0 * 0.3, floor, H0 * 0.6, 1, M[2]); };
  if (kind === 7) { for (let i = 0; i < 32; i++) { const a = Math.PI * 2 * i / 32, lit = T.a && Math.floor(T.p * 32) === i; if (i % 2 && !lit) continue; rect(g, mid + H0 * 0.72 * Math.sin(a), floor - H0 * (0.02 + 0.42 * (0.5 - 0.5 * Math.cos(a))), lit ? 2 : k, 1, lit ? PINK : M[2]); } if (T.z > 0.5) post(); }
  if (kind === 8) { ground(); const bw = H0 * 0.8, bh = Math.max(3, H0 * 0.18); slab(mid - bw / 2, floor - bh, bw, bh + 1, 1); const a = T.a ? T.p * 4 : -1, n = big ? 8 : 4; for (let i = 0; i < n; i++) rect(g, mid - bw / 2 + 2 + i * (bw - 4) / n, floor - bh / 2 - 1, Math.max(1, (bw - 4) / n - 2), big ? 2 : 1, a >= 0 && Math.floor(a * n / 4) === i ? CYAN : M[3]); }
  if (kind === 9) { ground(); for (const s of [-1, 1]) { const bw = big ? 12 : 3, wl = s < 0 ? mid - H0 * 1.35 - bw : mid + H0 * 1.35, edge = cx + s * W / 2, x0 = s < 0 ? wl + bw : edge, x1 = s < 0 ? edge : wl; rect(g, x0, cy - (big ? 2 : 0), x1 - x0, big ? 4 : 1, M[2]); if (big) { rect(g, x0, cy - 2, x1 - x0, 1, M[0]); rect(g, x0, cy + 1, x1 - x0, 1, M[3]); } slab(wl, cy - H * 0.26, bw, H * 0.52, 1); if (big) { rect(g, wl + 4, cy - 2, 4, 4, beatOn ? "#ffffff" : lamp); rect(g, wl + 2, cy + H * 0.26, bw - 4, floor - cy - H * 0.26, M[3]); } } }
  if (kind === 10) { ground(); if (big) block(g, mid - W * 0.62, floor - 1, W * 1.24, 2, 1); }
  if (kind === 11) for (let i = 0; i < (big ? 9 : 5); i++) { const x = mid + (hash(i + 3) - 0.5) * H0 * 2.6 + Math.sin(t * 0.5 + i) * 2, y = floor - H0 * (0.15 + 1.35 * hash(i + 43)) + Math.sin(t * 0.7 + i * 2) * 2, q = big ? 3 + Math.floor(hash(i) * 5) : 1; rect(g, x, y, q, Math.max(1, q - 2), P.mid); rect(g, x, y, q, 1, P.midL); if (q > 4) rect(g, x + 1, y + q - 2, q - 3, 1, P.midD); }
  // ---- HEAT, over the middle: flames under it, as high as it is hot
  if (hot > 0.04) { const n = big ? 11 : 5, by = Math.max(bl[1], br[1]), base = Math.min(floor, by + H0 * 0.2 + 2); for (let i = 0; i < n; i++) { const f = hot * H0 * 0.3 * (0.5 + 0.5 * Math.sin(t * 11 + i * 2.4) * Math.sin(t * 7 + i)) * (1 - Math.abs(i - (n - 1) / 2) / n), x = cx + (i - (n - 1) / 2) * W * 0.84 / n, r = big ? 2.5 : 1; for (let y = 0; y < f + 1; y++) { const e = r * (1 - y / (f + 1)), v = y / (f + 1), sway = Math.sin(t * 9 + i + y * 0.5) * v * 1.5; rect(g, x - e + sway, base - y - 1, Math.max(1, 2 * e), 1, v < 0.25 ? "#fff2b4" : v < 0.55 ? "#ffb440" : v < 0.8 ? "#ff5a4c" : "#c22a6c"); } } }
  // ---- the water's own up, and how high it stands
  const nx = Math.sin(T.phi), ny = Math.cos(T.phi), foot = big ? 4 : 1, Wi = W - 2 * th, Hi = H - foot, spanA = Math.abs(nx) * Wi, spanB = Math.abs(ny) * Hi, lo = -(spanA + spanB) / 2, s = Math.min(spanA, spanB) + 0.001, l = Math.max(spanA, spanB), wv = Math.min(0.99, water);
  const T0 = wv < s / (2 * l) ? Math.sqrt(2 * s * l * wv) : wv < 1 - s / (2 * l) ? wv * l + s / 2 : spanA + spanB - Math.sqrt(2 * s * l * (1 - wv)), oy = foot / 2, spin = kind === 8 ? T.a * (1 - cold) : 0, rough = Math.min(1, water * 3), blob = Math.min(1.08, Math.sqrt(4 * water / Math.PI)), air = T.air * (1 - cold);
  const wave = (u) => (0.07 * H * T.s2 * Math.cos(2 * Math.PI * u) + (hot > 0.4 ? (hot - 0.4) * 0.05 * H * Math.sin(u * 40 + t * 23) : 0)) * rough + (spin ? spin * 1.25 * H * Math.min(water, 1 - water * 0.75) * (Math.pow(Math.abs(2 * u - 1), 0.7) - 0.59) : 0), frost = cold > 0.94 ? 1e9 : cold * cold * T0 * 0.9;
  // ---- the picture of it, dot by dot
  const n = Math.ceil(Math.hypot(W, H)) + 6, half = n / 2, ox = Math.round(cx - half), oyy = Math.round(cy - half), ring = T.loud > 0.012 && Math.floor(t * 30) & 1 ? (T.loud > 0.16 && big ? 1.5 : 0.7) : 0, flash = T.hit >= 0 && T.hit < 0.07 && T.loud > 0.01, B = BODY[material], lid = LID[kind], A = P.water, I = P.ice, collar = big && material ? 4 : 0;
  const glyph = [["#.#", "###", ".#."], ["###", "#.#", "###"], [".#.", "#.#", "###"], ["##.", ".#.", ".##"], ["#.#", ".#.", "#.#"]][material];
  const band = (lx, e, y, rows) => {                      // a collar or a foot, y dots from its lit edge: seen from the front, round, so it goes from light to shade
    const u = lx / Math.max(1, e); if (y === 0) return u < 0.45 ? B[0] : B[1]; if (y >= rows - 1) return B[3]; const q = Math.round(lx + 200);
    if (material === 1 && q % 7 === 0 && y === 1) return B[0]; if (material === 2 && (q + (y & 1) * 2) % 6 < 2) return PINK; if (material === 3 && q % 6 === 0) return B[3]; if (material === 4 && (q + y * 2) % 7 === 0) return B[3];
    return u < -0.5 ? B[1] : u < 0.5 ? (material ? B[2] : B[1]) : B[2];
  };
  const wet = (dx, dy, lx, ly) => {                       // how far under the surface a place is; 0 or less is out of it
    if (water < 0.01) return [0, 0]; const up = lx * nx + (ly - oy) * ny - lo, u = Math.min(1, Math.max(0, (lx * ny - ly * nx) / Wi + 0.5)); let f = T0 + wave(u) - up, q = f / Math.max(1, T0);
    if (air > 0.01) { const qx = lx / (Wi / 2), qy = ly / (Hi / 2), d = Math.hypot(qx, qy), a = Math.atan2(qy, qx), rr = blob * (1 + 0.1 * Math.sin(3 * a + 2.2 * t) + 0.07 * Math.sin(5 * a - 3.1 * t)); f = f * (1 - air) + (rr - d) * Hi / 2 * air; if (air > 0.5) q = 1 - d / rr; } return [f, q];
  };
  const dot = (x, y) => {                                 // what is at this dot: a colour, or nothing
    const dx = ox + x + 0.5 - cx, dy = cy - (oyy + y + 0.5), lx = dx * ca - dy * sa, ly = dx * sa + dy * ca, al = Math.abs(lx), top = hh - ly, bot = ly + hh; if (top < 0 || bot < 0) return null; const e = wide(ly), lip = lid ? 0 : k;
    if (al > e + (top < k ? lip : 0)) return null;
    if (flash && (al > e - th || bot < foot || top < 1)) return "#ffffff";
    if (al > e) return lx < 0 ? B[0] : B[1];            // the lip of an open tank
    if (bot < foot) { if (big && T.loud > 0.02 && al < 1.6 && bot >= 0.5 && bot < 3.5 && glyph[2 - Math.floor(bot - 0.5)] && glyph[2 - Math.floor(bot - 0.5)][Math.floor(lx + 1.5)] === "#") return T.held ? "#ffffff" : ROSE; return big ? band(lx, e, Math.floor(foot - bot), foot) : B[2]; }
    if (top < collar) return band(lx, e, Math.floor(top), collar); if (lid && top < th) return lx < e * 0.3 ? B[0] : B[1];
    if (al + ring > e - th) return al > e - 1 || !big ? (lx < 0 ? B[1] : B[2]) : lx < 0 ? B[0] : B[3];
    const [f, q] = wet(dx, dy, lx, ly); if (f <= 0) return null;
    if (frost > 0.5 && f < frost) { const a = Math.floor((lx + ly * 0.6 + 300) / (big ? 7 : 4)), b = Math.floor((lx * 0.5 - ly + 300) / (big ? 9 : 5)), z = hash(a * 13.7 + b * 7.3); return f < 1 ? I[0] : big && (Math.abs((lx + ly * 0.6 + 300) % 7) < 1 && z > 0.5) ? I[1] : I[1 + Math.floor(z * 2.2 + q * 1.8)] || I[4]; }      // frozen in facets, from the top down
    if (f < 1) return A[0]; if (!big) return q > 0.72 ? A[4] : A[3]; if (f < 3) return A[1];
    const shaft = Math.floor(dx + dy * 0.55 + 400 + Math.sin(t * 0.3) * 4) % 37, lit = (shaft < 7 || (shaft > 11 && shaft < 14)) && q < 0.86 ? 1 : 0, z = q + Math.sin(dx * 0.21 + t * 0.9) * 0.02 + Math.sin(dx * 0.47 - t * 0.6) * 0.015;
    if (q > 0.9 && f > 6 && hash(Math.floor(dx / 3) + Math.floor(t * 2.5) * 5) > 0.8) return A[3];      // light on the floor of it
    return A[Math.max(2, (z < 0.24 ? 2 : z < 0.52 ? 3 : z < 0.8 ? 4 : 5) - lit)];
  };
  for (let y = 0; y < n; y++) { let was = null, from = 0; for (let x = 0; x <= n; x++) { const c = x < n ? dot(x, y) : null; if (c !== was) { if (was) { g.fillStyle = was; g.fillRect(ox + from, oyy + y, x - from, 1); } was = c; from = x; } } }
  const inside = (X, Y) => { const dx = X + 0.5 - cx, dy = cy - (Y + 0.5), lx = dx * ca - dy * sa, ly = dx * sa + dy * ca; return ly > -hh + foot && ly < hh - (lid ? th : 0) - collar && Math.abs(lx) < wide(ly) - th; }, dab = (X, Y, a, b, c) => { X = Math.round(X); Y = Math.round(Y); for (let j = 0; j < b; j++) for (let i = 0; i < a; i++) if (inside(X + i, Y + j)) rect(g, X + i, Y + j, 1, 1, c); };
  if (spin) for (let i = 0; i < 8; i++) { const a = 2 * Math.PI * (T.p + i / 7) + i, d = 0.12 + 0.1 * i, r = (0.16 + 0.32 * d) * Wi, X = cx + r * Math.sin(a), Y = cy + H / 2 - th - d * T0 * 0.8, len = Math.max(k, Math.abs(Math.cos(a)) * H * 0.22 * spin); dab(X - len / 2, Y, Math.round(len), 1, i % 2 ? A[1] : A[0]); }
  // a place in the water: x along it, d 0 the lowest point, 1 the surface; or up the whole tank, if it is a stone
  const sx1 = Math.sin(T.up), sy1 = Math.cos(T.up), lo1 = -(Math.abs(sx1) * Wi + Math.abs(sy1) * Hi) / 2;      // (a stone lies where the tank leans; only the water rocks)
  const place = (x, d, m, stone, side = m) => stone ? put0(x, d, m, stone, side, sx1, sy1, lo1) : put0(x, d, m, stone, side, nx, ny, lo), put0 = (x, d, m, stone, side, nx, ny, lo) => {
    const span = -2 * lo, q = stone ? Math.min(span - m, m + d * (span - 2 * m)) : Math.max(m, Math.min(T0 - m * (big ? 1.1 : 0.7), d * T0)), hgt = lo + q, wx = Wi / 2 - side, wy = Hi / 2 - m; let a = -1e9, b = 1e9;      // the width of the tank at that height
    if (Math.abs(ny) > 1e-3) { const p1 = (-wx - hgt * nx) / ny, p2 = (wx - hgt * nx) / ny; a = Math.max(a, Math.min(p1, p2)); b = Math.min(b, Math.max(p1, p2)); }
    if (Math.abs(nx) > 1e-3) { const p1 = (hgt * ny - wy) / nx, p2 = (hgt * ny + wy) / nx; a = Math.max(a, Math.min(p1, p2)); b = Math.min(b, Math.max(p1, p2)); }
    const v = a < b ? a + (b - a) * x : (a + b) / 2; let lx = hgt * nx + v * ny, ly = hgt * ny - v * nx;
    if (air > 0.01) { const r = Math.min(0.9, blob); lx = lx * (1 - air) + (x - 0.5) * Wi * 0.85 * (stone ? 1 : r) * air; ly = ly * (1 - air) + (d - 0.5) * Hi * 0.75 * (stone ? 1 : r) * air; }
    ly = Math.max(-wy, Math.min(wy, ly)) + oy; const e = Math.max(0, Math.min(wx, wide(ly) - th - side)); return out(Math.max(-e, Math.min(e, lx)), ly);
  };
  // a blow: a white cross that opens, with splinters flying off it
  const star = (X, Y, f, c = "#ffffff") => { X = Math.round(X); Y = Math.round(Y); if (!big) { const z = Math.round(1 + f * 34); for (const [dx, dy] of [[-z, 0], [z, 0], [0, -z], [0, z]]) rect(g, X + dx, Y + dy, 1, 1, c); return; } const r = 2 + Math.round(f * 46), len = Math.max(1, 4 - Math.floor(f * 28)); for (const [dx, dy] of [[1, 0], [-1, 0], [0, 1], [0, -1]]) for (let i = 0; i < len; i++) rect(g, X + dx * (r + i), Y + dy * (r + i), 1, 1, f < 0.06 ? "#ffffff" : c); if (f < 0.045) rect(g, X - 1, Y - 1, 3, 3, "#ffffff"); for (let i = 0; i < 4; i++) { const a = i * 1.57 + 0.78, q = r * 0.95 + 1; rect(g, X + Math.cos(a) * q, Y + Math.sin(a) * q, f < 0.08 ? 2 : 1, f < 0.08 ? 2 : 1, PINK); } };
  // ---- the stones: pebbles are rough, marbles have a twist in them, coins turn as they fly, bells have a foot
  const sr = big ? 3 : 1.5; T.st.forEach((c, i) => { let [X, Y] = place(spin ? 0.5 + (0.44 * Math.sin(2 * Math.PI * (T.p - i / 4)) * spin + (c.x - 0.5) * (1 - spin)) : c.x, c.y, sr, true), hit = c.flash >= 0 && c.flash < 0.12, Z = STONEC[T.stones][i % 3]; X = Math.round(X); Y = Math.round(Y); const p = (x, y, a, b, q) => rect(g, X + x, Y + y, a, b, hit ? "#ffffff" : q);
    if (!big) { if (T.stones === 2) p(-1, 0, 3, 1, Z[0]); else p(-1, -1, 2, 2, Z[T.stones ? 0 : 1]); }
    else if (T.stones === 0) { p(-3, -1, 6, 3, Z[1]); p(-2, -2, 4, 1, Z[0]); p(-3, -1, 2, 1, Z[0]); p(-3, 2, 6, 1, Z[2]); p(1 + i % 2, 0, 1, 1, Z[2]); }
    else if (T.stones === 1) { p(-2, -3, 4, 6, Z[1]); p(-3, -2, 6, 4, Z[1]); p(-3, 1, 6, 1, Z[2]); p(-2, 2, 4, 1, Z[2]); p(-1, 0, 3, 1, Z[0]); p(1, -1, 1, 1, Z[0]); p(-2, -2, 1, 1, "#ffffff"); }
    else if (T.stones === 2) { const q = c.y > 0.05 ? Math.abs(Math.sin(t * 13 + i)) : 0.2, r = Math.max(1, Math.round(3 * q)); p(-3, 2 - 2 * r + (c.y > 0.05 ? r : 0), 6, 2 * r, Z[1]); p(-2, 2 - 2 * r + (c.y > 0.05 ? r : 0), 4, 1, Z[0]); p(-3, 1 + (c.y > 0.05 ? r : 0), 6, 1, Z[2]); if (r > 2) p(-1, 1, 2, 2, Z[2]); }
    else { p(-1, -4, 2, 1, Z[2]); p(-2, -3, 4, 2, Z[1]); p(-2, -3, 1, 4, Z[0]); p(-1, -1, 3, 2, Z[1]); p(-3, 1, 6, 1, Z[0]); p(2, -2, 1, 3, Z[2]); p(-1, 2, 2, 1, PINK); }
    if (hit) star(X, Y, c.flash + 0.02); });
  for (const b of T.bubs) if (!b.pop) { const [X, Y] = place(b.x, b.y, 2), r = T.liquid === 3 ? 5 : big ? 3 : 1; if (!big) dab(X, Y, r, r, A[0]); else { dab(X - 1, Y - 1, r, r, A[1]); dab(X, Y, r - 2, r - 2, A[3]); dab(X - 1, Y - 1, 1, 1, "#ffffff"); } }
  // ---- what lives in it
  T.fish.forEach((c, i) => {
    const count = Math.max(1, T.fish.length), fx = spin ? 0.5 + (c.x - 0.5) * (1 - spin) + 0.4 * spin * Math.sin(2 * Math.PI * (T.p + i / count)) : c.x, [lw, lh] = big ? HALF[kindC] : littleSize(kindC).map((q) => q / 2), walks = kindC === 8, side = walks ? c.rot : 0, [X0, Y0] = walks ? out((c.x - 0.5) * 2 * Math.max(1, wide((c.y - 0.5) * H * 0.9) - th - (side ? lh : lw)), (c.y - 0.5) * (Hi - 2 * (side ? lw : lh)) + oy) : place(0.05 + fx * 0.9, water > 0.02 ? c.y / water : 0, lh, false, lw), X = Math.round(X0), Y = Math.round(Y0), slow = 1 - 0.92 * cold * (walks ? 0 : 1);
    const hot2 = c.flash >= 0 && c.flash < 0.16, turn = Math.round(T.ang / (Math.PI / 2)), way = (((side === 1 ? 3 : side === 3 ? 1 : 0) + (walks ? turn : 0)) % 4 + 4) % 4, put = (px, py, q) => { px *= c.to; const [a, b] = way === 0 ? [px, py] : way === 1 ? [-py, px] : way === 2 ? [-px, -py] : [py, -px]; if (q && inside(X + a, Y + b)) rect(g, X + a, Y + b, 1, 1, q); };
    if (big) creature(put, kindC, { t: calmT(t, o), f: c.f, flash: c.flash, u: c.u, slow, n: i, walk: c.walk || 0, lure: c.lure, bite: c.bite });
    else { const [sw, sh] = littleSize(kindC), wob = Math.floor(t * (3 + 14 * c.f) * slow + i) & 1; for (let j = 0; j < sh; j++) for (let q = 0; q < sw; q++) { const z = littleAt(kindC, q, j, 1); if (z === ".") continue; const x = q - (sw >> 1), y = j - (sh >> 1) + (wob && q < 3 && !walks ? 1 : 0); put(x, y, little.colour(kindC, z)); } }
    if (kindC === 6 && c.f > 0.05 && c.u < 0.8 && big) for (let q = 0; q < 3; q++) if (Math.floor(t * 6) % 3 >= q) for (const d of [-1, 0, 1]) rect(g, X + c.to * (20 + q * 4 - Math.abs(d)), Y + d * (2 + q), 1, 2, "#aeb6ff");      // it sings
    if (kindC === 9 && hot2 && big) for (let q = 0; q < 2; q++) { const r = c.flash * 60 + q * 4; rect(g, X + c.to * (14 + r), Y - 1 - q * 2, 1, 3 + q * 2, ROSE); }
    if (hot2 && c.at) { const [fx2, fy2] = place(c.at[0], water > 0.02 ? c.at[1] / water : 0, 2); if (kindC === 5) { let zx = fx2, zy = fy2; for (let q = 0; q < 6; q++) { const x2 = zx + (hash(q + Math.floor(t * 30)) - 0.5) * (big ? 14 : 5), y2 = zy - (big ? 5 : 2); line(g, zx, zy, x2, y2, big && q < 3 ? 2 : 1, q % 2 ? "#ffffff" : "#f6ff9a"); zx = x2; zy = y2; } } else if (kindC < 5 || kindC === 7) star(fx2, fy2, c.flash, kindC === 7 ? "#ff8a9c" : BONE); else if (walks) for (const d of [-1, 1]) for (let q = 0; q < 2; q++) put(d * (10 + q * 3 + Math.floor(c.flash * 30)) / (big ? 1 : 2), (big ? 6 : 2) - q, "#fff2d8"); }
  });
  // ---- the front of the glass: two streaks of light, and how high the water stands on a rule
  if (big) { for (const [u, a, b] of [[-0.74, 0.34, -0.08], [-0.6, 0.12, -0.02], [0.76, -0.08, -0.26]]) for (let y = b * H; y < a * H; y++) { const e = wide(y) - th - 1, [X, Y] = out(u * e, y); if (inside(Math.round(X), Math.round(Y))) { const f = wet(0, 0, u * e, y)[0]; if (f > 1) rect(g, X, Y, u < -0.7 ? 2 : 1, 1, A[1]); else if (f < -1 && u < -0.7) rect(g, X, Y, 1, 1, B[2]); } } }
  if (kind === 6) for (const sd of [-1, 1]) { const [X, Y] = out(sd * Math.min(H0 * 0.37, wide(-hh) * 0.8), -H / 2), r = H0 * 0.1; for (let y = -r; y <= r; y++) { const e = Math.sqrt(Math.max(0, r * r - y * y)); rect(g, X - e, Y + r + y, 2 * e, 1, y < -r * 0.2 ? M[1] : M[2]); } const a = T.a ? T.p * 40 : 0; if (big) rect(g, X - 1, Y + r - 1, 2, 2, lamp); rect(g, X + Math.cos(a) * r * 0.6 - (k >> 1), Y + r + Math.sin(a) * r * 0.6 - (k >> 1), k, k, M[4]); }
  if (kind === 5) { slab(cx - 2 * k, cy - 2 * k, 4 * k, 4 * k, 0); if (big) rect(g, cx - 1, cy - 1, 2, 2, lamp); }
  if (kind === 7 && T.z <= 0.5) post();
  if (T.crack > 0.02) CRACKS.forEach((Q, i) => { const len = Math.max(0, Math.min(1, T.crack * 1.7 - i * 0.22)) * (Q.length - 1); for (let j = 0; j < len; j++) { const u = Math.min(1, len - j), a = Q[j], b = Q[j + 1], e = (q) => 2 * wide(q * H) - th, p0 = out(a[0] * e(a[1]), a[1] * (H - th)), p1 = out((a[0] + (b[0] - a[0]) * u) * e(b[1]), (a[1] + (b[1] - a[1]) * u) * (H - th)); if (big) line(g, p0[0] + 1, p0[1] + 1, p1[0] + 1, p1[1] + 1, 1, PINK); line(g, ...p0, ...p1, 1, "#ffffff"); } });
  // ---- RUB: a light that goes round the rim, and what it leaves behind it
  if (T.rub > 0.02) { const m2 = big ? 9 : 1; for (let q = m2; q >= 0; q--) { const a = t * (2.2 + 2 * T.rub) - q * 0.12, [X, Y] = out(rim * 0.98 * Math.sin(a), hh + (big ? 1.5 : 1) - Math.cos(a) * (big ? 1.5 : 0.5)), r = big ? (q ? 1 : 2 + Math.round(T.rub * 2)) : 2; rect(g, X - r / 2, Y - r / 2, r, r, q === 0 ? "#ffffff" : q < 3 ? ROSE : q < 6 ? PINK : "#8c2468"); } }
  // ---- RAIN: each drop falls to where it lands as it is heard
  for (const [x, age] of T.rain) { const X = cx + (x - 0.5) * W * 0.92, to = Math.min(tl[1], tr[1]) + (lid ? 0 : H * (1 - Math.min(1, water)) * 0.9); if (age < 0) { const u = 1 + age / 0.12; if (u > 0) { rect(g, X, u * u * to, 1, big ? 5 : 3, A[1]); rect(g, X, u * u * to + (big ? 4 : 2), 1, 1, "#ffffff"); } } else if (age < 0.12) for (const sd of [-1, 1]) for (let q = 1; q < 3; q++) rect(g, X + sd * (1 + age * 40 * q) * k * 0.7, to - k - age * 26 * k / q, 1, 1, A[q - 1]); }
  // ---- what is thrown up: drops that leave the rim and fall
  if (!lid && cold < 0.7 && T.spl >= 0 && T.spl < 0.6 && T.spa > 0.08) for (let i = 0; i < (big ? 18 : 7); i++) { const vx = (hash(i + T.spn * 9) - 0.5) * 2.2, vy = 0.7 + 1.9 * hash(i * 3 + 50 + T.spn), s2 = T.spl - 0.05 * hash(i + 70), X = cx + (vx * s2 + (hash(i + 9) - 0.5) * 0.8) * H0, Y = tl[1] * 0.5 + tr[1] * 0.5 - (vy * s2 - 4.2 * s2 * s2) * H0 * Math.min(1, T.spa * 1.4), z = big && i % 3 === 0 ? 2 : 1; if (Y < floor && s2 > 0.02) rect(g, X, Y, z, z, A[i % 3]); }
  if ((kind === 4 || kind === 10 || kind === 3) && T.spl >= 0 && T.spl < 0.25 && T.spa > 0.08 && T.y < 0.5) for (const sd of [-1, 1]) for (let i = 0; i < 5; i++) rect(g, cx + sd * (W * 0.5 + (0.1 + T.spl * 3) * H0 * (0.4 + 0.3 * i)), floor - k * (1 + (i & 1) * 2) - i, big ? 3 : 1, big ? 2 : 1, P.midL);
  if (T.rip >= 0 && T.rip < 0.5) for (const sd of [-1, 1]) for (let r = 0; r < (big ? 2 : 1); r++) { const d = W / 2 + (3 + T.rip * 50 - r * 3) * k; for (let y = -3; y <= 3; y++) rect(g, cx + sd * (d - Math.abs(y) * k * 0.7), cy + y * 2 * k, 1, k * 2, r ? "#8c2468" : PINK); }      // RIPPLE goes on to the next
  // ---- the ear: on its wire, in the tank with everything else. Under water it lights
  const [ex, ey] = out((T.earx - 0.5) * 2 * Math.max(0, wide((T.eary - 0.5) * H) - 4 * k), (T.eary - 0.5) * (H - 7 * k)), under = T.under > 0.5, X = Math.round(ex), Y = Math.round(ey);
  if (big) { const [rx, ry] = out((T.earx - 0.5) * 2 * rim * 0.9, hh + 5); line(g, X, Y - 4, rx, ry, 1, BONE); rect(g, X - 2, Y - 4, 4, 1, M[1]); rect(g, X - 3, Y - 3, 6, 6, BONE); rect(g, X - 2, Y + 3, 4, 1, "#d8a890"); rect(g, X + 2, Y - 3, 1, 6, "#d8a890"); rect(g, X - 1, Y - 1, 2, 2, under ? PINK : "#2a1546"); if (under) for (const sd of [-1, 1]) { const r = 5 + Math.floor(t * 6) % 3; rect(g, X + sd * r - (sd < 0 ? 1 : 0), Y - 2, 1, 4, ROSE); } }
  if (big) { weather(g, T, { w, h, floor, t, rain: T.rain.length ? Math.min(1, 0.25 + T.rain.length * 0.08) : 0 }); if (T.crack > 0.45 && T.loud > 0.03 && !o.calm && o.sx !== undefined) for (let i = 0; i < 3; i++) { const r = hash(Math.floor(t * 9) * 3 + i), a = (T.crack - 0.45) * Math.min(1, T.loud * 4); if (r > 0.35 + a) continue; const y = Math.round(hash(Math.floor(t * 9) + i * 7) * (floor - 8)), q = 2 + Math.floor(r * 9), d = Math.round((hash(i + Math.floor(t * 9) * 5) - 0.5) * 14 * (0.4 + a)); g.drawImage(g.canvas, o.sx, o.sy + y, w, q, d, y, w, q); rect(g, r * w, y, 14 + 30 * r, 1, i % 2 ? PINK : CYAN); } }      // CRACK: the picture tears where the sound does
  // ---- what a finger can take hold of: the corner (SHAPE), the surface (WATER), the ear
  const corner = out(rim + 3 * k, hh + 3 * k), surf = [cx - W / 2 - 5 * k, Math.max(cy - H / 2 - 2 * k, Math.min(cy + H / 2, cy + H / 2 - th - water * (H - th)))];
  if (grips) { const [a, b] = corner.map(Math.round), [u, v] = surf.map(Math.round); rect(g, a - 4, b - 2, 8, 2, BONE); rect(g, a + 2, b - 2, 2, 8, BONE); rect(g, a - 4, b, 6, 1, "#7a3a68"); rect(g, a + 1, b, 1, 6, "#7a3a68"); for (let i = 0; i < 5; i++) rect(g, u - 2 + i, v - 4 + i, 1, 9 - 2 * i, i < 1 ? A[2] : A[0]); }
  return { ear: [ex, ey], corner, surf, cx, cy, W, H, ang: T.ang, wide, k };
}
const calmT = (t, o) => o.calm ? 0.4 : t;

// ---------------------------------------------------------------- DICE, NUDGE and UNDO: the same three pictures everywhere
const PIPS = [[], [[1, 1]], [[0, 0], [2, 2]], [[0, 0], [1, 1], [2, 2]], [[0, 0], [2, 0], [0, 2], [2, 2]], [[0, 0], [2, 0], [1, 1], [0, 2], [2, 2]], [[0, 0], [2, 0], [0, 1], [2, 1], [0, 2], [2, 2]]];
// a die, 16 by 16: n its face; flat: seen from the front, as it is while it tumbles. A: its lit side, its middle, its shade, its pips
function die(g, x, y, n, flat, A) {
  if (flat) { rect(g, x + 2, y + 2, 12, 12, A[1]); rect(g, x + 2, y + 2, 12, 1, A[0]); rect(g, x + 2, y + 13, 12, 1, A[2]); rect(g, x + 13, y + 3, 1, 11, A[2]); for (const [a, b] of PIPS[n]) rect(g, x + 4 + a * 3, y + 4 + b * 3, 2, 2, A[3]); return; }
  for (let j = 0; j < 8; j++) { const e = j < 4 ? (j + 1) * 2 : (8 - j) * 2; rect(g, x + 8 - e, y + j, 2 * e, 1, A[0]); } for (let i = 0; i < 8; i++) { const t = y + 4 + (i >> 1); rect(g, x + i, t, 1, 8, A[1]); rect(g, x + 15 - i, t, 1, 8, A[2]); }
  rect(g, x + 7, y + 3, 3, 2, A[3]); const m = n % 3; for (const [a, b] of [[[2, 8], [5, 12]], [[4, 10]], [[1, 7], [4, 10], [6, 14]]][m]) rect(g, x + a, y + b, 1, 2, A[3]); for (const [a, b] of [[[12, 10]], [[10, 13], [13, 8]], [[10, 9], [13, 12]]][m]) rect(g, x + a, y + b, 1, 2, A[0]);
}
const DARK = ["#5a2a6a", "#38194c", "#221036", "#ffb3c8"];
// act: dice, nudge or undo. age: seconds since it was pressed, for the tumble; w, h its place; the colour behind it is the caller's
export function actIcon(g, act, x, y, age, count, one = null) {
  const go = age >= 0 && age < 0.42, A = one ? [one, one, one, "#000"] : DARK, hop = go ? Math.round(5 * Math.sin(Math.PI * age / 0.42)) : 0, f = go ? Math.floor(age * 24) : 0;
  if (act === "dice") die(g, x, y - hop, 1 + (count * 5 + f * 2) % 6, go && f % 2 === 1, A);
  if (act === "nudge") { const s = go ? [-2, 2, -1, 1, 0, 0][Math.min(5, Math.floor(age * 14))] : 0; rect(g, x + 4 + s, y + 4, 8, 8, A[1]); rect(g, x + 4 + s, y + 4, 8, 1, A[0]); rect(g, x + 4 + s, y + 11, 8, 1, A[2]); for (const [a, b] of [[5, 6], [9, 6], [7, 8], [5, 9], [9, 9]]) rect(g, x + a + s, y + b, 1, 1, A[3]); for (const d of [0, 1]) for (let j = 0; j < 3; j++) { rect(g, d ? x + 14 + (j === 1 ? 1 : 0) : x + 1 - (j === 1 ? 1 : 0), y + 6 + j, 1, 1, A[1]); } rect(g, x + 1, y + 5, 1, 1, A[1]); rect(g, x + 1, y + 9, 1, 1, A[1]); rect(g, x + 14, y + 5, 1, 1, A[1]); rect(g, x + 14, y + 9, 1, 1, A[1]); }
  if (act === "keep") ["....###....", "....###....", "..#######..", "...#####...", "#...###...#", "#....#....#", "#.........#", "###########"].forEach((r, j) => [...r].forEach((q, i) => { if (q === "#") rect(g, x + 2 + i, y + 4 + j + (go && j < 6 && i > 0 && i < 10 ? 1 : 0), 1, 1, one || A[1]); }));
  if (act === "undo") ["....#.......", "...##.......", "..#########.", "...##.....##", "....#......#", "...........#", "..........##", "...#######.."].forEach((r, j) => [...r].forEach((q, i) => { if (q === "#") rect(g, x + 2 + i - (go ? 1 : 0), y + 4 + j, 1, 1, one || A[1]); }));
}
// a step's ON HIT, seven dots square, for the step's button: 1 nudge, 2 dice, 3 undo
export const STEPSIGN = [null, ["..#.#..", ".##.##.", "###.###", ".##.##.", "..#.#.."], ["#######", "#.###.#", "#######", "###.###", "#######", "#.###.#", "#######"], ["..#....", ".##....", "######.", ".##...#", "..#...#", ".....#.", ".####.."]];
// one movement of the tank as a strip: where the stones land, and where it is now
export function beats(g, x, y, w, T, col, h = 5) { rect(g, x, y + h - 1, w, 1, "#2c3242"); for (const [p, a] of T.marks || []) rect(g, x + p * (w - 1), y + h - 1 - Math.max(1, Math.round(a * h)), 1, Math.max(1, Math.round(a * h)), col); if (T.a) rect(g, x + T.p * (w - 1), y - 1, 1, h + 1, "#eae6d4"); }

// ---------------------------------------------------------------- the numbers the engine sends (core/brackish.h, BKV_* and BKT_*)
export const BK_SLOT = 64, BK_SLOT_ALL = 65, BK_VTANK = 134;
const VAL = 11, NP = 33, TANKS = 44, WHOLE = 100;
// one tank's 134, as tank() above takes it
function readTank(v, o) {
  const n = (i) => v[o + i], st = [], fish = [];
  for (let i = 0; i < n(36); i++) st.push({ x: n(38 + 3 * i), y: n(39 + 3 * i), flash: n(40 + 3 * i) });
  for (let i = 0; i < n(37); i++) { const b = 56 + 13 * i; fish.push({ x: n(b), y: n(b + 1), to: n(b + 2), f: n(b + 3), u: n(b + 4), flash: n(b + 5), at: [n(b + 6), n(b + 7)], runs: n(b + 8), rot: n(b + 9), walk: n(b + 10), lure: n(b + 11), bite: n(b + 12) }); }
  return { note: n(0), held: n(1) > 0, loud: n(2), locked: n(3) > 0, ang: n(4), up: n(5), x: n(6), y: n(7), z: n(8), air: n(9), k: n(10), p: n(11), a: n(12), n: n(13), phi: n(14), s2: n(15), spl: n(16), spa: n(17), spn: n(18), rip: n(19), asp: n(20) || 1, hs: n(21) || 1,
    shape: n(22), water: n(23), liquid: n(24), material: n(25), creature: n(26), heat: n(27), crack: n(28), earx: n(29), eary: n(30), under: n(31), fc: n(32), stones: n(33), rub: n(34), hit: n(35), st, fish, marks: [], rain: [], bubs: [], bumps: null };
}
// slot 64: what steps have done, the values as heard, the eight tanks in short, and the one in front whole
export function bkRead(v) {
  if (!v || v[0] !== 1 || v.length < WHOLE + BK_VTANK) return null;
  const T = readTank(v, WHOLE), views = [];
  let b = WHOLE + BK_VTANK;
  for (let i = 0; i < v[b]; i++) T.marks.push([v[b + 1 + 2 * i], v[b + 2 + 2 * i]]);
  b += 65;
  for (let i = 0; i < v[b]; i++) T.rain.push([v[b + 1 + 3 * i], v[b + 2 + 3 * i], v[b + 3 + 3 * i]]);
  b += 85;
  for (let i = 0; i < v[b]; i++) T.bubs.push({ x: v[b + 1 + 3 * i], y: v[b + 2 + 3 * i], pop: v[b + 3 + 3 * i] > 0 });
  b += 49;
  if (T.k === 6) T.bumps = v.subarray(b, b + 16);
  for (let i = 0; i < 8; i++) { const o = TANKS + 7 * i; views.push({ note: v[o], held: v[o + 1] > 0, loud: v[o + 2], locked: v[o + 3] > 0, hit: v[o + 4], knock: v[o + 5], used: v[o + 6] }); }
  return { front: v[1], did: v[2], what: v[3], moved: v[4], thrown: v[5] > 0, side: v[6], nudges: v[7], undo: v[8], ownSide: v[9], ownNudges: v[10], val: v.subarray(VAL, VAL + NP), views, T };
}
// slot 65: all eight, whole
export function bkReadAll(v) { return v && v.length >= 8 * BK_VTANK ? [0, 1, 2, 3, 4, 5, 6, 7].map((i) => readTank(v, i * BK_VTANK)) : null; }
