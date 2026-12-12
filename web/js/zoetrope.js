// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ZOETROPE, SCOPE's tenth kind (docs/M0-AUDIT.md 170). The owner's short loops, made with his Dreamloop in full
// colour (each channel eight levels through a four by four pattern, pixel size 2), one to eight bars each. One plays
// at a time, round and round, and what is heard changes which.
//   - which loop (LOOP, SCOPE's SHAPE): AUTO, a hit of what FOLLOWS hears changes it for another, by chance, none
//     coming twice before all have come; REACT is how readily (at full every hit, lower a hit only after a while, at
//     nothing never). EVOLVE changes it by itself every so many bars. NEXT goes to the one after, each time NEXT
//     comes (by hand or a step's lock). RANDOM is AUTO, and each time the loop comes round to its start another plays
//     in its place, by chance. A loop named stays
//   - what a hit changes (HITS, WAVE's TRIGGER in the engine): the COLOUR, the LOOP, BOTH; or CHORD, where one note
//     of the track's changes the colour and two or more together the loop (the notes are heard whatever FOLLOWS is; a
//     chord's are waited for, a twentieth of a second). A change of colour: in two tones the next pair; in colour the
//     colours turned a sixth of the way round the wheel. Choosing a palette, or HITS put to LOOP, lets those changes go
//   - what is heard (FOLLOWS): the level, the bass, the highs, the track's notes, or ALL: its notes, and the bass and
//     the highs each for themselves, the bass pulling the picture nearer and the highs pulling its colours apart
//   - how it gives way (CUT, SCOPE's ART): CUT at once, DISSOLVE dot by dot, BLINDS in upright strips, SCATTER in
//     blocks; RANDOM, one of the four each time, by chance
//   - SPEED: a quarter, half, its own, double, four times. With SYNC a loop's bars are the song's (the song stopped,
//     its tempo's); without, its own twelve frames a second
//   - MADNESS: a hit pulls the picture nearer, tears rows of it sideways and pulls its red and blue apart; past the
//     middle a hit may turn the loop to run backward, and near the top a hard one shows it in negative for a moment
//   - PALETTE: OWN, the loops' colours as he made them; the six pairs, in two tones by how light a dot is; HEAT, ICE
//     and NEON, a run of colours from dark to light; NEGATIVE; HUE SPIN, its colours turned round the wheel; MORPH
//     1 BIT, through the six pairs, and MORPH HUE, through OWN, HEAT, ICE and NEON, each by itself, evenly from one to
//     the next in MORPH's bars (WAVE's CHANNEL in the engine; HUE SPIN turns once in twice as many)
// The loops are one film, one after another (loops/loops.mp4, by tools/loops_bake.py: 320 by 132 pixels, each two by
// two in the film, in smooth colour with his look's tone in it; js/zoetab.js says where each is). The look's last
// step, the eight levels and the pattern, is done here, pixel by pixel, after the colours are changed: so any palette
// is as much of the machine's as his own. The film is shown by seeking, never played. The Move plays its own small copy (core/zoe.c).
import { ZOE_FILMK, ZOE_FPS, ZOE_FRAMES, ZOE_H, ZOE_LOOPS, ZOE_W } from "./zoetab.js";
const N = ZOE_LOOPS.length, FPS = ZOE_FPS, BAY = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], RATE = [0.25, 0.5, 1, 2, 4];
const FREE = 3;                                         // LOOP's first loop by name, after AUTO, NEXT and RANDOM (the engine's SC_ZOELOOP0)
const WHAT = [2, 1, 3, 0];                              // HITS: COLOUR, LOOP, BOTH; CHORD's notes are told apart, and the sound's hits change nothing in it
// the pairs: ink, paper (LIGHTHOUSE's)
const PAIRS = [[[255, 168, 40], [20, 12, 5]], [[230, 233, 236], [12, 15, 21]], [[244, 208, 96], [22, 17, 6]], [[112, 236, 124], [6, 19, 10]], [[226, 214, 186], [25, 21, 18]], [[242, 72, 60], [22, 6, 8]]];
// the runs, dark to light
const hx = (s) => s.split(" ").map((c) => [0, 2, 4].map((i) => parseInt(c.slice(i, i + 2), 16)));
const RUNS = [hx("000000 5A0010 E02000 FFA000 FFFF90"), hx("000010 002060 0060C0 40C0F0 F0F8FF"), hx("080020 6000A0 E000A0 FF8060 F0FF40")].map((st) => {
  const t = new Uint8Array(768);
  for (let i = 0; i < 256; i++) { const u = i / 255 * (st.length - 1), a = Math.min(st.length - 2, u | 0), f = u - a; for (let k = 0; k < 3; k++) t[i * 3 + k] = Math.round(st[a][k] + (st[a + 1][k] - st[a][k]) * f); }
  return t;
});
// a channel's eight levels through the pattern, as his export has them: Q[place in the pattern][value]
const Q = new Uint8Array(16 * 256);
for (let b = 0; b < 16; b++) for (let v = 0; v < 256; v++) Q[b * 256 + v] = Math.round(Math.min(7, Math.floor(v / 255 * 7 + (BAY[b] + 0.5) / 16)) * 255 / 7);
const mix = (a, b, c) => { let h = Math.imul(a, 0x9E3779B1) ^ Math.imul(b, 0x85EBCA77) ^ Math.imul(c, 0xC2B2AE3D); h ^= h >>> 15; h = Math.imul(h, 0x2C1B3C6D); h ^= h >>> 12; return h >>> 0; };

let vid = null, url = "", state = "off", why = "", used = 0, timer = 0, asked = -1, landed = -1;
let Z = null;

function drop() {
  if (vid) { vid.removeAttribute("src"); try { vid.load(); } catch { /* it is going anyway */ } }
  if (url) URL.revokeObjectURL(url);
  vid = null; url = ""; state = "off"; asked = landed = -1; owner = ""; faces.clear(); base = null; clearInterval(timer); timer = 0;
}
function load() {
  drop();
  state = "loading"; why = "";
  const el = document.createElement("video");
  el.muted = true; el.playsInline = true; el.preload = "auto"; el.setAttribute("playsinline", ""); el.setAttribute("muted", "");
  // (the whole file first, as one piece: a server that cannot give a part of a file, as the Move's, is no trouble then)
  fetch("loops/loops.mp4").then((r) => { if (!r.ok) throw Error("THE LOOPS ARE NOT THERE"); return r.blob(); }).then((b) => {
    if (state !== "loading") return;
    url = URL.createObjectURL(new Blob([b], { type: "video/mp4" }));
    el.onloadeddata = () => { if (vid !== el) return; state = "ready"; };
    el.onseeked = () => { if (vid === el) landed = asked; };
    // (an iPhone or iPad gives a film's frames to a picture only once it has been started: started and stopped at once, silent)
    if (/iP(hone|ad|od)/.test(navigator.userAgent) || (navigator.maxTouchPoints > 1 && /Mac/.test(navigator.platform || ""))) el.onloadedmetadata = () => { const p = el.play(); if (p && p.then) p.then(() => el.pause()).catch(() => {}); };
    el.onerror = () => { if (vid !== el) return; state = "failed"; why = "THE LOOPS CANNOT BE SHOWN HERE"; };
    vid = el; el.src = url; el.load();
  }).catch((e) => { if (state !== "loading") return; state = "failed"; why = String(e.message || e).toUpperCase().slice(0, 60); console.warn("ZOETROPE", e); });
  timer = setInterval(() => { if (performance.now() - used > 60000) drop(); }, 10000);
}
export const zoeState = () => ({ state, why, frame: landed, frames: ZOE_FRAMES });

const clamp01 = (x) => (x < 0 ? 0 : x > 1 ? 1 : x);
const rnd = () => { Z.rng = (Math.imul(Z.rng, 1664525) + 1013904223) >>> 0; return Z.rng; }, frnd = () => (rnd() >>> 8) / 16777216;
const loopOf = (frame) => { for (let i = N - 1; i >= 0; i--) if (frame >= ZOE_LOOPS[i][1]) return i; return 0; };
function begin(key, f) {
  let seed = 0x20E7; for (let i = 0; i < key.length; i++) seed = (Math.imul(seed, 31) + key.charCodeAt(i)) >>> 0;
  Z = { key, cur: 0, pos: 0, live: -1, wait: false, trans: 1, serial: 0, t: 0, avg: [0, 0], last: [0, 0], env: 0, quiet: 0, punch: 0, inv: 0, since: 99, bars: 0, rev: false, nx: f.next, every: -1, slot: 0,
    notes: f.count, rng: seed, seen: 0, tear: 0, cut: 0, at: performance.now(), hits: 0, changes: 0, cw: 0, cn: 0, cstep: 0, hue: 0, ink: null, paper: null, way: 0, lap: 0, lapset: false, chords: 0, run: 0, pal: -1 };
  Z.cur = f.loop >= FREE ? Math.min(N - 1, f.loop - FREE) : (rnd() >>> 8) % N;
  Z.seen = 1 << Z.cur;
}
function pick() {
  let left = 0;
  for (let i = 0; i < N; i++) if (i !== Z.cur && !((Z.seen >> i) & 1)) left++;
  if (!left) { Z.seen = 0; left = N - 1; }
  let k = (rnd() >>> 8) % left;
  for (let i = 0; i < N; i++) if (i !== Z.cur && !((Z.seen >> i) & 1) && !k--) return i;
  return Z.cur;
}
function change(to) {
  if (to === Z.cur || to < 0 || to >= N) return;
  Z.cur = to; Z.pos = 0; Z.seen |= 1 << to; Z.since = 0; Z.changes++; Z.wait = true; Z.lapset = false; Z.run = 0;      // (the picture changes when the film has come to the new loop: below)
}
// a hit, s strong. what: 1 it may change the loop, 2 the colour (HITS says which)
function hit(s, what, free, react, mad) {
  Z.punch = Math.max(Z.punch, s); Z.quiet = 0; Z.tear = rnd(); Z.hits++;
  if (mad > 0.4 && frnd() < (mad - 0.4) * 0.8) Z.rev = !Z.rev;
  if (mad > 0.66 && s > 0.8) Z.inv = 0.07;
  if ((what & 2) && react > 0.02) Z.cstep++;
  if ((what & 1) && free && react > 0.02 && Z.since >= 8 * (1 - react) * (1 - react)) change(pick());
}
// band k of the sound, at d now: how strong a hit it is at this moment (0: none): well over its own mean, and rising
function onset(k, d, dt) {
  const s = d - Z.avg[k] > 0.1 && d > Z.last[k] + 0.03 && Z.quiet > 0.09 ? clamp01((d - Z.avg[k]) * 3) + 0.001 : 0;
  Z.avg[k] += (d - Z.avg[k]) * (1 - Math.exp(-dt * 1.5)); Z.last[k] = d;
  return s;
}
// It is moved on once a page frame (as core/zoe.c's is). f: what moves it
function advance(key, f) {
  const now = performance.now();
  if (!Z || Z.key !== key) begin(key, f);
  let dt = Math.max(0, Math.min(0.1, (now - Z.at) / 1000));
  Z.at = now;
  const dtc = dt;                                       // (the colours glide to what is chosen though the picture is held)
  if (f.frozen) dt = 0;
  const react = clamp01(f.react), mad = clamp01(f.mad), fol = f.follows | 0, sh = f.loop | 0, bpm = Math.max(20, f.bpm || 120), rate = RATE[Math.max(0, Math.min(4, f.rate | 0))], beat = f.beats, every = f.every | 0;
  const hits = Math.max(0, Math.min(3, f.hits | 0)), free = sh < FREE, named = Math.min(N - 1, sh - FREE), notes = fol >= 3 || hits === 3, what = WHAT[hits];
  const bass = clamp01((f.bass - 0.25) * 1.6), high = clamp01((f.high - 0.2) * 1.8);
  if (beat < 0) Z.bars += dt * bpm / 240;
  const bars = beat >= 0 ? beat / 4 : Z.bars;
  if (!free) change(named);
  if (f.next !== Z.nx) { Z.nx = f.next; if (free && dt > 0) change((Z.cur + 1) % N); }
  if (every !== Z.every) { Z.every = every; Z.slot = every ? Math.floor(bars / every) : 0; }
  else if (every && Math.floor(bars / every) !== Z.slot) { Z.slot = Math.floor(bars / every); if (free && dt > 0) change(pick()); }
  // the track's notes: each a hit; in CHORD waited on a moment, to tell one from several together
  if (f.count !== Z.notes) {
    const come = (f.count - Z.notes) & 0xFFFF;
    Z.notes = f.count;
    if (notes && dt > 0) {
      Z.env = clamp01(f.vel / 127);
      if (hits !== 3) hit(0.4 + 0.6 * Z.env, what, free, react, mad);
      else { if (Z.cw <= 0) { Z.cw = 0.05; Z.cn = 0; } Z.cn += come; }
    }
  }
  if (Z.cw > 0 && dt > 0 && (Z.cw -= dt) <= 0) { Z.cw = 0; if (Z.cn >= 2) Z.chords++; hit(0.4 + 0.6 * Z.env, Z.cn >= 2 ? 1 : 2, free, react, mad); }
  Z.env = f.held && Z.env > 0.35 ? Z.env + (0.35 - Z.env) * (1 - Math.exp(-dt * 4)) : Z.env * Math.exp(-dt * 4);
  if (dt > 0) {
    // the sound: the one band FOLLOWS names; in ALL the bass and the highs, each for itself
    let s0 = 0, s1 = 0;
    if (fol === 4) { s0 = onset(0, bass, dt); s1 = onset(1, high, dt); }
    else if (fol !== 3) s0 = onset(0, fol === 1 ? bass : fol === 2 ? high : clamp01(f.level), dt);
    if (s0 > 0 || s1 > 0) hit(Math.max(s0, s1), what, free, react, mad);
    const n = ZOE_LOOPS[Z.cur][2];
    Z.quiet += dt; Z.t += dt; Z.since += dt * bpm / 60;
    Z.punch *= Math.exp(-dt * 6); Z.inv -= dt;
    if (Z.trans < 1) Z.trans += dt / 0.22;
    let round = false;
    if (f.sync) {
      const ph = bars * rate / ZOE_LOOPS[Z.cur][3], lap = Math.floor(ph), fr = ph - lap; Z.pos = (Z.rev ? 1 - fr : fr) * n;
      if (!Z.lapset) { Z.lap = lap; Z.lapset = true; } else if (lap !== Z.lap) { Z.lap = lap; round = true; }
    } else { Z.pos += dt * FPS * rate * (Z.rev ? -1 : 1); Z.run += dt * FPS * rate; if (Z.run >= n) { Z.run -= n; round = true; } }       // (round: it has played its length, forward or backward)
    Z.pos -= Math.floor(Z.pos / n) * n;
    if (round && sh === 2) change(pick());              // RANDOM: it has come round, another plays
  }
  // the film's frame: asked for by seeking; what is drawn is the newest one it has come to
  const L = ZOE_LOOPS[Z.cur], want = L[1] + Math.min(L[2] - 1, Math.floor(Z.pos));
  if (!vid.seeking && want !== asked) { asked = want; try { vid.currentTime = (want + 0.5) / FPS; } catch { asked = -1; } }
  // a change is seen when the film has come to the new loop: then the old picture gives way, CUT's way
  if (Z.wait && landed >= 0 && loopOf(landed) === Z.cur) { Z.wait = false; Z.serial++; Z.way = (f.cut | 0) === 4 ? (rnd() >>> 8) % 4 : Math.max(0, Math.min(3, f.cut | 0)); Z.trans = Z.way ? 0 : 1; Z.cut = rnd(); }
  if (landed >= 0 && !Z.wait) Z.live = loopOf(landed);
  // the colours. Two tones: a pair, the one chosen or (MORPH 1 BIT) on its way from each to the next, and as many
  // pairs on as there have been changes of colour, glided to. Colour: OWN or a run, or (MORPH HUE) part one and part
  // the next; turned round the wheel a sixth for each change of colour, and by itself in HUE SPIN
  if ((f.pal | 0) !== Z.pal || hits === 1) { Z.pal = f.pal | 0; Z.cstep = 0; }      // (a palette chosen is that palette: the hits' changes of colour are let go; and so with HITS at LOOP, which makes none)
  const pal = Math.max(0, Math.min(13, f.pal | 0)), mb = Math.max(1, f.morph | 0), two = (pal >= 1 && pal <= 6) || pal === 12, mod = (x, m) => ((x % m) + m) % m;
  let a = 0, b = 0, part = 0;
  if (two) {
    const ph = (pal === 12 ? bars / mb : pal - 1) + Z.cstep, at = Math.floor(ph), fr = ph - at, A = PAIRS[mod(at, 6)], B = PAIRS[mod(at + 1, 6)];
    const ink = A[0].map((x, i) => x + (B[0][i] - x) * fr), paper = A[1].map((x, i) => x + (B[1][i] - x) * fr), kc = Z.ink ? 1 - Math.exp(-dtc * 12) : 1;
    if (!Z.ink) { Z.ink = ink.slice(); Z.paper = paper.slice(); }
    for (let i = 0; i < 3; i++) { Z.ink[i] += (ink[i] - Z.ink[i]) * kc; Z.paper[i] += (paper[i] - Z.paper[i]) * kc; }
  } else if (pal === 13) { const ph = bars / mb, at = Math.floor(ph); a = mod(at, 4); b = mod(at + 1, 4); part = ph - at; }
  else if (pal >= 7 && pal <= 9) a = pal - 6;
  Z.hue += (Z.cstep * Math.PI / 3 - Z.hue) * (1 - Math.exp(-dtc * 10));
  const all = fol === 4;
  Z.d = { way: Z.way, trans: Z.trans, zoom: 1 + Z.punch * 0.25 * (0.3 + mad) + (all ? bass * react * 0.12 : 0), tear: Z.punch * mad, split: Z.punch * mad * 6 + (all ? high * react * 3 : 0), two, a, b, part,
    neg: (pal === 10) !== (Z.inv > 0), hue: Z.hue + (pal === 11 ? (bars / (2 * mb)) * Math.PI * 2 + Z.punch * mad * 1.5 : 0) };
}
// One dot's colour as PALETTE has it now, before the pattern: [r, g, b] in, the same array out
function tint(c, D) {
  let r = c[0], g = c[1], b = c[2];
  if (D.neg) { r = 255 - r; g = 255 - g; b = 255 - b; }
  if (D.a || D.part > 0) {
    const l = ((r * 77 + g * 150 + b * 29) >> 8) * 3, A = D.a ? RUNS[D.a - 1] : null, B = D.b ? RUNS[D.b - 1] : null;
    const r1 = A ? A[l] : r, g1 = A ? A[l + 1] : g, b1 = A ? A[l + 2] : b;
    if (D.part > 0) { r = r1 + ((B ? B[l] : r) - r1) * D.part; g = g1 + ((B ? B[l + 1] : g) - g1) * D.part; b = b1 + ((B ? B[l + 2] : b) - b1) * D.part; } else { r = r1; g = g1; b = b1; }
  }
  if (D.m0 !== 1) { const R = r * D.m0 + g * D.m1 + b * D.m2, G = r * D.m2 + g * D.m0 + b * D.m1, B2 = r * D.m1 + g * D.m2 + b * D.m0; r = R; g = G; b = B2; }
  c[0] = r < 0 ? 0 : r > 255 ? 255 : r | 0; c[1] = g < 0 ? 0 : g > 255 ? 255 : g | 0; c[2] = b < 0 ? 0 : b > 255 ? 255 : b | 0;
  return c;
}
// the colours turned about grey by D.hue: the three numbers of that turn (1, 0, 0: not turned)
function turned(D) {
  const h = D.hue % (Math.PI * 2);
  if (D.two || Math.abs(h) < 0.004 || Math.abs(Math.abs(h) - Math.PI * 2) < 0.004) { D.m0 = 1; D.m1 = D.m2 = 0; return; }
  const c = Math.cos(h), q = (1 - c) / 3, r3 = Math.sin(h) / Math.sqrt(3); D.m0 = c + q; D.m1 = q - r3; D.m2 = q + r3;
}
// A picture of it, in its own pixels: 320 by 132 of them at PIXEL 1 (the loops' own, as he made them), fewer and
// larger at 2, 4 and 8 (each the mean of the pixels it covers). A pixel is one colour and has hard edges: the owner,
// "the video should use a nearest neighbor algo to keep it looking chunky pixeling. And maybe offer option to make
// more chunky pixely". The pattern is by pixel, so it is his look's at 1. Whoever shows the picture makes each pixel
// a whole number of dots and leaves out what is over at the edges (main.js zoeWell); nothing is ever smoothed.
const faces = new Map();
let base = null, baseTick = -1;
function film() {                                       // the film's frame in the loops' pixels: each is two by two in the film, and their mean is taken
  if (!base) { const c = document.createElement("canvas"); c.width = ZOE_W; c.height = ZOE_H; base = { c, g: c.getContext("2d", { willReadFrequently: true }), px: null }; base.g.imageSmoothingEnabled = true; base.g.imageSmoothingQuality = "low"; }
  if (baseTick !== tick) { baseTick = tick; base.g.drawImage(vid, 0, 0, vid.videoWidth || ZOE_W * ZOE_FILMK, vid.videoHeight || ZOE_H * ZOE_FILMK, 0, 0, ZOE_W, ZOE_H); base.px = base.g.getImageData(0, 0, ZOE_W, ZOE_H).data; }
  return base.px;
}
function render(P) {
  const w = Math.ceil(ZOE_W / P), h = Math.ceil(ZOE_H / P);
  let F = faces.get(P);
  if (!F) {
    F = { tick: -1, used: 0, serial: Z.serial, fresh: true };
    F.out = document.createElement("canvas"); F.out.width = w; F.out.height = h; F.og = F.out.getContext("2d"); F.img = F.og.createImageData(w, h);
    F.px = P > 1 ? new Uint8ClampedArray(w * h * 4) : null; F.keep = new Uint8ClampedArray(w * h * 4); F.prev = new Uint8ClampedArray(w * h * 4);
    faces.set(P, F);
  }
  F.used = performance.now();
  if (F.tick === tick) return F.out;
  F.tick = tick;
  const D = Z.d, src = film();
  let px = src;
  if (P > 1) {                                          // larger pixels: each the mean of the loop's pixels under it
    px = F.px;
    for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
      let r = 0, g = 0, b = 0, n = 0;
      for (let y = j * P; y < Math.min(ZOE_H, j * P + P); y++) for (let x = i * P, k = (y * ZOE_W + x) * 4; x < Math.min(ZOE_W, i * P + P); x++, k += 4) { r += src[k]; g += src[k + 1]; b += src[k + 2]; n++; }
      const k4 = (j * w + i) * 4; px[k4] = r / n; px[k4 + 1] = g / n; px[k4 + 2] = b / n;
    }
  }
  const o = F.img.data, old = F.prev;
  if (F.serial !== Z.serial) { F.serial = Z.serial; if (!F.fresh) old.set(F.keep); }       // (the loop has changed: what was last seen is what gives way)
  const trans = F.fresh ? 1 : D.trans, way = D.way, sc = 1 / P, strip = Math.max(2, Math.round(16 * sc)), block = Math.max(2, Math.round(20 * sc));
  const zoom = D.zoom, tear = D.tear, split = Math.round(D.split * sc), still = Math.abs(zoom - 1) < 0.002 && tear <= 0.06 && !split, cx = (w - 1) / 2, cy = (h - 1) / 2;
  turned(D);
  const two = D.two, plain = !two && !D.neg && !D.a && !(D.part > 0) && D.m0 === 1, ink = two ? Z.ink.map(Math.round) : null, paper = two ? Z.paper.map(Math.round) : null, neg = D.neg, c3 = [0, 0, 0];
  for (let j = 0, n = 0; j < h; j++) {
    let shift = 0;
    if (tear > 0.06) { const th = mix((j / Math.max(1, Math.round(5 * sc))) | 0, Z.tear, 7); if (!(th & 3)) shift = Math.round((((th >>> 4) % 17) - 8) * tear * 4 * sc); }
    const sy = still ? j : Math.max(0, Math.min(h - 1, Math.round((j - cy) / zoom + cy)));
    for (let i = 0; i < w; i++, n++) {
      const b = (j & 3) * 4 + (i & 3);
      let from = px;
      if (trans < 1 && (way === 1 ? BAY[b] >= trans * 16 : way === 2 ? (i % strip) >= trans * strip : (mix((i / block) | 0, (j / block) | 0, Z.cut) & 255) >= trans * 256)) from = old;
      let r, gg, bl;
      if (still) { const k = n * 4; r = from[k]; gg = from[k + 1]; bl = from[k + 2]; }
      else {
        let sx = Math.round((i - cx) / zoom + cx) + shift;
        const xr = sx - split, xb = sx + split;
        sx = sx < 0 ? 0 : sx >= w ? w - 1 : sx;
        const row = sy * w;
        gg = from[(row + sx) * 4 + 1]; r = from[(row + (xr < 0 ? 0 : xr >= w ? w - 1 : xr)) * 4]; bl = from[(row + (xb < 0 ? 0 : xb >= w ? w - 1 : xb)) * 4 + 2];
      }
      const k4 = n * 4;
      if (two) {
        let l = (r * 77 + gg * 150 + bl * 29) >> 8; if (neg) l = 255 - l;
        const c = l * 1.15 > (BAY[b] + 0.5) * 15.9375 ? ink : paper;
        o[k4] = c[0]; o[k4 + 1] = c[1]; o[k4 + 2] = c[2];
      } else {
        if (!plain) { c3[0] = r; c3[1] = gg; c3[2] = bl; tint(c3, D); r = c3[0]; gg = c3[1]; bl = c3[2]; }
        const qb = b * 256;
        o[k4] = Q[qb + r]; o[k4 + 1] = Q[qb + gg]; o[k4 + 2] = Q[qb + bl];
      }
      o[k4 + 3] = 255;
    }
  }
  F.keep.set(px); F.fresh = false;
  F.og.putImageData(F.img, 0, 0);
  return F.out;
}

// There is one of it, as there is one LIGHTHOUSE: it moves one step a page frame, moved by the first device that
// asks; every ZOETROPE picture in sight is of that one
let tick = 0, stepped = -1, owner = "", ownerAt = 0;
export function zoeTick() { tick++; }
// One frame of it for the picture of device key, from what moves it. -> its canvas, in its own pixels (f.pixel: how
// many of the loops' pixels each is across, 1, 2, 4 or 8), or null while the loops are not here yet
export function zoeFrame(key, f) {
  const now = performance.now();
  used = now;
  if (state === "off") load();
  if (state !== "ready") return null;
  try {
    if (key === owner || now - ownerAt >= 400) {
      owner = key; ownerAt = now;
      if (stepped !== tick) { stepped = tick; advance(key, f); }
    }
    if (!Z || !Z.d || landed < 0) return null;
    if (faces.size > 2) for (const [k, F] of faces) if (now - F.used > 2000) faces.delete(k);
    return render([1, 2, 4, 8].includes(f.pixel) ? f.pixel : 1);
  } catch (e) { why = String(e.message || e).toUpperCase().slice(0, 60); state = "failed"; console.warn("ZOETROPE", e); return null; }
}
// which loop is in the picture now (for its words), and for the checks: where it is, what it has taken
export const zoeLook = () => (Z ? { loop: Z.cur, live: Z.live, name: ZOE_LOOPS[Z.cur][0], pos: Z.pos, hits: Z.hits, changes: Z.changes, rev: Z.rev, trans: Z.trans, frame: landed, frames: ZOE_FRAMES,
  colours: Z.cstep, chords: Z.chords, way: Z.way, hue: Z.hue, part: Z.d ? Z.d.part : 0, ink: Z.ink ? Z.ink.map(Math.round) : null } : null);
// What PALETTE makes of colours now, for a strip of them beside its list: the two tones, or nine colours from dark to
// light through the wheel, each as the picture's dots of that colour are (before the pattern)
const STRIP = hx("101018 2030A0 7020B0 C02060 E05020 E0A020 60C040 30C0C0 F0F0E8");
export function zoeSwatch() {
  if (!Z || !Z.d) return null;
  if (Z.d.two) return Z.ink ? [Z.paper.map(Math.round), Z.ink.map(Math.round)] : null;
  turned(Z.d);
  return STRIP.map((c) => tint(c.slice(), Z.d));
}
