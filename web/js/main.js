// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Feverdream's page. One screen of chunky dots, drawn whole every frame from what the audio thread last sent. It fills
// the window: each dot is two points across where there is room, and never fewer than 640 x 400 dots. Every control registers the rectangle it was drawn in (hit), so the picture and the controls cannot
// disagree. The sound, the sequencer and the project live in fd.wasm (js/worklet.js).
import { FONT5 } from "./font5.js";
import { SILK } from "./silk.js";
import { FLAG_BACK, FLAG_CONT, command, gesture, sender } from "./cmds.js";
import { applyDelta, fromSnapshot } from "./model.js";
import { clipOf, derive, state as stateOf } from "./view.js";
import { catalogFrom, chordName, find, locksOf, params, soundName, words as wordsOf } from "./devices.js";
import { RemotePort, findEngine } from "./remote.js";
import { COMMIT, VERSION } from "./version.js";
import { startEngine } from "./extdev.js";
import { bundle, fileFor, isZip, nameOf, poolOf, refsOf, unbundle, unusedOf, wavFloat, wavRead } from "./bundle.js";
import { bootScene } from "./boot.js";
import { AGENT, AGENT_ZAP, C64, FLOOR, GENIUS_BIG, GENIUS_HA, LIFT, ROBOT } from "./genius.js";
import { decode as instDecode, isInstrument, kindOf as instKind, labelOf as instLabel, resolve as instResolve, textOf as instText } from "./multi.js";
import { chainOf, kitKind, kitOf, libraryFrom, libraryZip, merge, presetInfo, presetOf, sameName, tidy } from "./library.js";

let W = 640, H = 400, FW = 640, OX = 0;     // H and the full width in dots; W is the width of the part being drawn, which starts OX from the left
// The look (docs/DESIGN-LOOK.md): flat blocks of colour on dark panels. Every panel has an edge, a round corner and
// its name top left; a picture sits in a darker well; a thing that is off is a dark block, one that is on is a block
// of its track's colour, and white says now: the playhead, the chosen thing, what is under the pointer.
const INK = "#eae6d4", PAPER = "#0f1219", PANEL = "#1a1e2a", WELL = "#0b0d13", OFF = "#2c3242", REC = "#ef4b3f", LINE = "#2c3242", GREY = "#3a4256", DIM = "#9aa1b5";
const PAL = ["#f07a28", "#f2d22e", "#4bd26b", "#2cc6d2", "#4c8df6", "#9b7bff", "#f25fa7", "#a8d24b"];
const ACC = { top: "#f07a28", browser: "#2cc6d2", dev: "#2cc6d2", clip: "#f2d22e", fx: "#f07a28", mix: "#4bd26b", ok: "#4bd26b", warn: "#f2d22e" };
let FG = INK;                                           // what a shape is drawn in when it names no colour: a device's own colour while its picture is drawn
const fades = new Map();
function tint(c, a) {                                   // a colour lifted towards the ink: a of the ink, the rest it
  const n = parseInt(c.slice(1), 16), q = parseInt(INK.slice(1), 16), m = (sh) => Math.round(((q >> sh) & 255) * a + ((n >> sh) & 255) * (1 - a));
  return "#" + ((1 << 24) | m(16) << 16 | m(8) << 8 | m(0)).toString(16).slice(1);
}
function fade(c, a) {                                   // a colour sunk towards the page: a of it, the rest page
  const k = c + a;
  let v = fades.get(k);
  if (!v) {
    const n = parseInt(c.slice(1), 16), q = parseInt(PAPER.slice(1), 16), m = (sh) => Math.round(((n >> sh) & 255) * a + ((q >> sh) & 255) * (1 - a));
    v = "#" + ((1 << 24) | m(16) << 16 | m(8) << 8 | m(0)).toString(16).slice(1);
    fades.set(k, v);
  }
  return v;
}
const NPAD = 32;                                        // a kit's pads: two banks of sixteen (docs/M0-AUDIT.md 50)
const PADS = ["KICK", "SNARE", "HAT", "OPEN HAT", "CLAP", "RIM", "TOM LO", "TOM MID", "TOM HI", "COWBELL", "CRASH", "RIDE", "SHAKER", "CLAVE", "KICK LONG", "SNAP"];
const SHORT = ["WAVE 1", "WAVE 2", "OCT 2", "DETUNE", "MIX", "SUB", "NOISE", "GLIDE", "CUTOFF", "RESO", "ENV", "KEY", "A", "D", "S", "R", "A", "D", "S", "R",
  "VEL", "LEVEL", "RATE", "WAVE", "PITCH", "CUTOFF", "PW"];
const cv = document.getElementById("screen"), g = cv.getContext("2d"), words = document.getElementById("words");
g.imageSmoothingEnabled = false;

let view = "boot", t0 = performance.now(), now = 0, ac = null, node = null, starting = false, failed = "";
let S = null, names = [], par = new Map(), mix = new Map();
let sel = { t: 0, c: 0 }, hits = [], clip = null, drag = null, mouse = { x: -1, y: -1 }, status = "", said = "";
let scrollX = 0, barW = 0, shut = {}, lastPitch = 48, lockStep = -1, showMaster = false, flash = { text: "", until: 0 };
let modp = Array.from({ length: 8 }, () => new Map()), mfxp = [new Map(), new Map(), new Map(), new Map()], ins = [new Map(), new Map()], fx = [new Map(), new Map(), new Map(), new Map()], sound = ["", ""], kit = [], seqPar = new Map(), stripPar = new Map();
// The lists of devices and their presets. These are what the page shows before the engine's catalog arrives; the
// catalog (js/devices.js) then replaces them, so a device added to the engine is listed here without a line of this file.
let CAT = null, ENGINES = ["SUB", "FM", "PLUCK"], NPRE = [4, 5, 5], INSERTS = ["NONE", "DRIVE", "CRUSH", "FILTER", "COMP", "EQ"], FXNAME = ["DELAY", "REVERB", "CHORUS", "MASTER"];
let DRUMS = ["SYN KICK", "SYN SNARE", "SYN HAT", "SYN OPEN", "SYN CLAP", "SYN TOM", "SYN BELL", "SYN ZAP"];
let ret = [0, 1];                                       // what return A and return B hold: 0 the delay, 1 the reverb, 2 the chorus
let retDev = [null, null], retPar = [new Map(), new Map()];      // a return that holds an effect of the chains' instead (docs/M0-AUDIT.md 110): its device and its values
const retName = (b) => { const y = retDev[b] && CAT && CAT.byType.get(retDev[b].type); return y ? y.name : FXNAME[ret[b]]; };
const sendName = (label) => label === "SEND A" ? retName(0) : label === "SEND B" ? retName(1) : label;     // a send is called by what its return holds
const NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"], noteName = (n) => NOTES[n % 12] + (Math.floor(n / 12) - 1);
const held = new Map();
// how the user has the page laid out: kept in this browser
const ui = { bw: 150, bopen: true, mixH: null, botH: 212, tab: 0, lanes: [0, 1, 2], ptab: 0 };
const LANES = ["VELOCITY", "CHANCE", "CONDITION", "RATCHET", "FUNCTION", "FN AMOUNT"];
let FUNCS = [], CONDS = [];
const FRESH = new URLSearchParams(location.search).has("fresh");       // a look that leaves no trace: nothing is read from this browser or kept in it, the layout included
if (!FRESH) try { Object.assign(ui, JSON.parse(localStorage.getItem("fd.ui") || "{}")); } catch {}
if (ui.bcat === "CHAINS") ui.bcat = "RACKS";         // (the browser's CHAINS are RACKS since docs/DEVICES-PLAN.md 1.3)
if (!Array.isArray(ui.lanes) || ui.lanes.length !== 3) ui.lanes = [0, 1, 2];
let kept = "";
const keep = () => { const j = JSON.stringify(ui); if (j === kept || FRESH) return; kept = j; try { localStorage.setItem("fd.ui", j); } catch {} };

// ---------------------------------------------------------------- drawing
const atlas = new Map(), pats = new Map();
// The page writes in three faces (docs/DESIGN-LOOK.md). SANS, everywhere but the two places below: the core's 5 x 7
// with the feet and caps taken off the letters that had them, each letter as wide as it is, the figures all one
// width so a number does not shift as it changes. SILKF, on a device: Silkscreen, capitals, five dots tall
// (js/silk.js). MONO, the screen the page starts on: the core's 5 x 7 as the Move has it, every letter six dots.
// A face is its glyphs' columns, how far each moves the pen, where each is in the sheet glyphs() draws once a
// colour, and gap: the empty dots after a letter, which a width leaves off its last one.
const SANS5 = { I: "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ..#..", J: "....# ....# ....# ....# ....# #...# .###.", T: "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",
  1: "..#.. .##.. ..#.. ..#.. ..#.. ..#.. ..#..", i: "..#.. ..... ..#.. ..#.. ..#.. ..#.. ..#..", l: "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ...#." };
function face(id, cols, gap) {
  const adv = cols.map((q) => q.length + 1), at = []; let w = 0;
  cols.forEach((q) => { at.push(w); w += q.length; });
  return { id, cols, adv, at, w, gap };
}
const MONO = face("m", FONT5, 1);
const SANS = face("s", FONT5.map((gl, i) => {
  const rows = SANS5[String.fromCharCode(i + 32)];
  if (rows) { const r = rows.split(" "); gl = [0, 1, 2, 3, 4].map((cx) => r.reduce((v, row, y) => v | (row[cx] === "#" ? 1 << y : 0), 0)); }
  if (i === 0) return [0, 0, 0];
  if (i >= 16 && i <= 25) return gl;
  let a = 0, e = 4;
  while (a < 4 && !gl[a]) a++;
  while (e > a && !gl[e]) e--;
  return gl.slice(a, e + 1);
}), 1);
const SILKF = face("k", SILK.map((q, i) => q || SILK[i - 32]), 2);
let FACE = SANS;
// The page writes in capitals, but for a name somebody typed (a track's, a clip's, a scene's, a preset's, a kit's): that
// is written as they typed it, with ntext(), or inside cased() where it must be measured too. Silkscreen has no small
// letters, so a name on a device is in capitals whatever it holds, as it is on the Move's own screen.
let ASIS = false;
const cased = (fn) => { const was = ASIS; ASIS = true; try { return fn(); } finally { ASIS = was; } };
const upper = (s) => ASIS ? String(s) : String(s).toUpperCase();
const inFace = (F, fn) => { const was = FACE; FACE = F; try { return fn(); } finally { FACE = was; } };
function glyphs(c) {
  const F = FACE, key = F.id + c;
  let a = atlas.get(key);
  if (!a) {
    a = document.createElement("canvas"); a.width = F.w; a.height = 8;
    const x = a.getContext("2d"); x.fillStyle = c;
    F.cols.forEach((cols, i) => cols.forEach((bits, cx) => { for (let y = 0; y < 8; y++) if (bits >> y & 1) x.fillRect(F.at[i] + cx, y, 1, 1); }));
    atlas.set(key, a);
  }
  return a;
}
function text(x, y, s, c = INK, k = 1) {
  const F = FACE, a = glyphs(c); s = upper(s);
  for (let i = 0; i < s.length; i++) {
    const n = s.charCodeAt(i) - 32, q = F.cols[n];
    if (!q) { x += 6 * k; continue; }                  // a letter no face has: its room, empty
    if (n) g.drawImage(a, F.at[n], 0, q.length, 8, x, y, q.length * k, 8 * k);
    x += F.adv[n] * k;
  }
}
function tw(s, k = 1) {                                // how wide words are: to the last dot of their last letter
  s = upper(s);
  if (!s) return -k;
  let w = 0;
  for (let i = 0; i < s.length; i++) w += FACE.adv[s.charCodeAt(i) - 32] || 6;
  return (w - FACE.gap) * k;
}
const ntext = (x, y, s, c = INK, w = 0) => cased(() => text(x, y, w ? fitw(s, w) : s, c));      // a name, as it was typed; w: cut to that width
const fitw = (s, w, k = 1) => { s = String(s); while (s && tw(s, k) >= w) s = s.slice(0, -1); return s; };      // words, as many of their letters as go in a width
function rect(x, y, w, h, c = FG) { if (w > 0 && h > 0) { g.fillStyle = c; g.fillRect(x, y, w, h); } }
function box(x, y, w, h, c = FG) {                     // an outline; one large enough has its corners off
  const r = w >= 5 && h >= 5 ? 1 : 0;
  rect(x + r, y, w - 2 * r, 1, c); rect(x + r, y + h - 1, w - 2 * r, 1, c); rect(x, y + r, 1, h - 2 * r, c); rect(x + w - 1, y + r, 1, h - 2 * r, c);
}
function fillr(x, y, w, h, c = FG) { if (w < 5 || h < 5) rect(x, y, w, h, c); else { rect(x + 1, y, w - 2, h, c); rect(x, y + 1, w, h - 2, c); } }      // a filled shape, its corners off
function slab(x, y, w, h, c = FG) {                    // a filled block with round corners: the shape of a panel
  if (w < 7 || h < 7) return fillr(x, y, w, h, c);
  rect(x + 2, y, w - 4, 1, c); rect(x + 1, y + 1, w - 2, 1, c); rect(x, y + 2, w, h - 4, c); rect(x + 1, y + h - 2, w - 2, 1, c); rect(x + 2, y + h - 1, w - 4, 1, c);
}
function rim(x, y, w, h, c = FG) {                     // that shape's edge
  if (w < 7 || h < 7) return box(x, y, w, h, c);
  rect(x + 2, y, w - 4, 1, c); rect(x + 2, y + h - 1, w - 4, 1, c); rect(x, y + 2, 1, h - 4, c); rect(x + w - 1, y + 2, 1, h - 4, c);
  rect(x + 1, y + 1, 1, 1, c); rect(x + w - 2, y + 1, 1, 1, c); rect(x + 1, y + h - 2, 1, 1, c); rect(x + w - 2, y + h - 2, 1, 1, c);
}
function panel(x, y, w, h, edge = GREY, fill = PANEL) { slab(x, y, w, h, fill); rim(x, y, w, h, edge); }
// A panel glued to the one beside it, as Live draws a rack and what it holds: the corners of a glued side (1 its left,
// 2 its right) are square, and the others round.
function gluedPanel(x, y, w, h, edge, glue, fill = PANEL) {
  panel(x, y, w, h, edge, fill);
  for (const sx of [glue & 1 ? x : -1, glue & 2 ? x + w - 2 : -1]) {
    if (sx < 0) continue;
    const ex = sx === x ? x : x + w - 1, ix = sx === x ? x + 1 : x + w - 2;
    for (const cy of [y, y + h - 2]) { const ey = cy === y ? y : y + h - 1, iy = cy === y ? y + 1 : y + h - 2; rect(sx, cy, 2, 2, fill); rect(sx, ey, 2, 1, edge); rect(ex, cy, 1, 2, edge); rect(ix, iy, 1, 1, fill); }
  }
}
function well(x, y, w, h, edge = GREY) { fillr(x, y, w, h, WELL); box(x, y, w, h, edge); }     // where a picture or a readout sits
// the strip of segments on a panel's name bar: lit, left to right, by how loud the sound passing is
function chip(x, y, v) {
  const lit = Math.round(Math.max(0, Math.min(1, v)) * 6);
  fillr(x, y, 21, 9, WELL); box(x, y, 21, 9, GREY);
  for (let i = 0; i < 6; i++) rect(x + 2 + i * 3, y + 2, 2, 5, i < lit ? [ACC.top, ACC.top, ACC.warn, ACC.warn, ACC.dev, ACC.dev][i] : OFF);
}
// small pictures, seven dots square: what kind of thing a row or a track is
const ICONS = {
  wave: ["..#....", ".#.#...", ".#.#...", "#...#.#", "....#.#", "....#.#", ".....#."], keys: ["#######", "#.#.#.#", "#.#.#.#", "#.#.#.#", "#.....#", "#.#.#.#", "#######"],
  grid: ["##.##.#", "##.##.#", ".......", "##.##.#", "##.##.#", ".......", "##.##.#"], bars: ["...#...", "...#.#.", ".#.#.#.", ".#####.", ".#.#.#.", "...#.#.", "...#..."],
  fx: [".#####.", "#.....#", "#.###.#", "#.#.#.#", "#.###.#", "#.....#", ".#####."], steps: ["#.#.#.#", "#.#.#.#", ".......", "#...#..", "#...#..", ".......", "#.#...#"],
  audio: ["...#...", ".#.#...", ".#.#.#.", "#######", ".#.#.#.", ".#.#...", "...#..."],
  metro: ["...#...", "..###..", "..#.#..", ".##.#..", ".#.###.", ".#...#.", "#######"],
  note: ["...##..", "...#.#.", "...#..#", "...#...", ".###...", "####...", ".##...."],
  folder: [".##....", "#######", "#.....#", "#.....#", "#.....#", "#.....#", "#######"], drum: [".#####.", "#.....#", "#######", "#.#.#.#", "#.#.#.#", "#.....#", ".#####."],
};
function icon(x, y, name, c = FG) { const b = ICONS[name]; if (b) for (let j = 0; j < 7; j++) for (let i = 0; i < 7; i++) if (b[j][i] === "#") rect(x + i, y + j, 1, 1, c); }
// a meter: lit from one end, green, then yellow, then red at the far end; grey, all of it, for a track not heard
function meter(x, y, w, h, v, grey = false) {
  const up = h > w, n = Math.max(1, Math.floor(((up ? h : w) - 2) / 3)), lit = Math.round(Math.max(0, Math.min(1, v)) * n);
  rect(x, y, w, h, WELL);
  for (let i = 0; i < n; i++) {
    const f = i / n, c = i >= lit ? OFF : grey ? (f > 0.86 ? INK : GREY) : f > 0.86 ? REC : f > 0.62 ? ACC.warn : ACC.ok;
    if (up) rect(x + 1, y + h - 3 - i * 3, w - 2, 2, c); else rect(x + 1 + i * 3, y + 1, 2, h - 2, c);
  }
}
// A mixer's meter (docs/M0-AUDIT.md 53): in decibels, from 48 under full level to 6 over it. Its highest reading is
// held as a line for a second and a half and then falls; and a light at its end goes red when the level has been over
// 0 dB, and stays red until it is clicked.
const mixM = {};
// A track muted, or left out by another's solo, still shows what it would sound, in grey (docs/M0-AUDIT.md 135)
// not heard now, as the engine's gate has it (core/seq.c): every way out to the master has something muted on it, or something else is soloed (docs/M0-AUDIT.md 135, 136)
function below(t) {                                     // every track t's sound passes through, by any of its routes
  const k = model && model.tracks;
  let seen = 0, todo = k ? outsOf(k[t]) & ~(1 << t) : 0;
  while (todo) { const u = 31 - Math.clz32(todo & -todo); todo &= ~(1 << u); seen |= 1 << u; todo |= outsOf(k[u]) & ~(1 << u) & ~seen; }
  return seen & ~(1 << t);
}
function unheard(t) {
  const k = model && model.tracks;
  if (!k) return !!tr(t).mute;
  let seen = 0, todo = 1 << t, open = false;
  while (todo && !open) {
    const u = 31 - Math.clz32(todo & -todo); todo &= ~(1 << u); seen |= 1 << u;
    if (tr(u).mute) continue;
    if (toMaster(k[u]) || !(outsOf(k[u]) & ~(1 << u))) open = true;
    else todo |= outsOf(k[u]) & ~(1 << u) & ~seen;
  }
  if (!open) return true;
  const mine = below(t) | (1 << t);
  let solo = false;
  for (let i = 0; i < 8; i++) if (tr(i).solo) { solo = true; if ((mine >> i) & 1) return false; }
  if (!solo) return false;
  for (let i = 0; i < 8; i++) if (tr(i).solo && (below(i) >> t) & 1) return false;
  return true;
}
function mixMeter(x, y, w, h, key, v, name, grey = false) {
  const up = h > w, db = v > 0.000001 ? 20 * Math.log10(v) : -120, f = Math.max(0, Math.min(1, (db + 48) / 54)), t = performance.now();
  const q = mixM[key] || (mixM[key] = { pk: 0, db: -120, at: 0, clip: false });
  if (f >= q.pk) { q.pk = f; q.db = db; q.at = t; } else if (t - q.at > 1500) { q.pk = Math.max(f, q.pk - 0.012); q.db = q.pk * 54 - 48; }
  if (v > 1) q.clip = true;
  const mx = x, my = up ? y + 4 : y, mw = up ? w : w - 5, mh = up ? h - 4 : h;
  meter(mx, my, mw, mh, f, grey);
  if (q.pk > 0.02) { const c = grey ? GREY : q.pk > 0.889 ? REC : INK; if (up) rect(mx + 1, my + mh - 2 - Math.round(q.pk * (mh - 3)), mw - 2, 1, c); else rect(mx + 1 + Math.round(q.pk * (mw - 3)), my + 1, 1, mh - 2, c); }
  const ov = hit(x, y, w, h, { tip: (grey ? name + " is not heard: muted, or another track is soloed. Its meter, in grey, shows what it would sound. " : "") + name + (q.db > -47 ? " has peaked at " + (q.db > 0 ? "+" : "") + q.db.toFixed(1) + " dB" : " is silent") + (q.clip ? ". IT HAS BEEN OVER 0 DB: turn it down. Click to clear the warning" : ". The light at its end goes red if it passes 0 dB"),
    click: () => { q.clip = false; q.pk = 0; q.db = -120; } });
  if (up) rect(x, y, w, 3, q.clip ? REC : ov ? GREY : OFF); else rect(x + w - 4, y, 4, h, q.clip ? REC : ov ? GREY : OFF);
}
// the dithers: one dot of the 640 x 400 screen each, anchored to the screen so neighbours line up
const DITH = { d12: [4, 2, [[0, 0]]], d25: [2, 2, [[0, 0]]], d50: [2, 2, [[0, 0], [1, 1]]], d75: [2, 2, [[0, 0], [1, 1], [1, 0]]], hl: [1, 2, [[0, 0]]], vl: [2, 1, [[0, 0]]] };
const TINT = { d12: 0.1, d25: 0.2, d50: 0.42, d75: 0.66 };
function dith(x, y, w, h, kind, c = FG) {              // a tint: the colour let through in part. hl and vl stay as stripes
  if (w <= 0 || h <= 0) return;
  if (TINT[kind]) { g.globalAlpha = TINT[kind]; g.fillStyle = c; g.fillRect(x, y, w, h); g.globalAlpha = 1; return; }
  const key = kind + c;
  let p = pats.get(key);
  if (!p) {
    const [pw, ph, dots] = DITH[kind], a = document.createElement("canvas"); a.width = pw; a.height = ph;
    const q = a.getContext("2d"); q.fillStyle = c; dots.forEach(([dx, dy]) => q.fillRect(dx, dy, 1, 1));
    p = g.createPattern(a, "repeat"); pats.set(key, p);
  }
  g.fillStyle = p; g.fillRect(x, y, w, h);
}
function line(x0, y0, x1, y1, c = FG) {
  x0 = Math.round(x0), y0 = Math.round(y0), x1 = Math.round(x1), y1 = Math.round(y1);
  const dx = Math.abs(x1 - x0), dy = -Math.abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  for (let e = dx + dy; ; ) {
    rect(x0, y0, 1, 1, c);
    if (x0 === x1 && y0 === y1) break;
    const e2 = 2 * e;
    if (e2 >= dy) { e += dy; x0 += sx; }
    if (e2 <= dx) { e += dx; y0 += sy; }
  }
}
function tri(x, y, c = FG) { rect(x, y, 1, 5, c); rect(x + 1, y + 1, 1, 3, c); rect(x + 2, y + 2, 2, 1, c); }
const knobs = new Map();                                // a knob at each of its 55 positions in each colour and size, drawn once
// A knob of n dots (docs/M0-AUDIT.md 74, 78): a dark cap with a notch, like a knob on a machine, and its value an arc
// standing off the cap, filled with colour as far as it is turned. 13 dots, 19 (large) and 27 (big).
function knob(x, y, v, c = INK, n = 13) {
  const hue = c !== INK ? c : FG !== INK ? FG : PAL[sel.t], q = Math.round(Math.max(0, Math.min(1, v)) * 54), key = hue + (c === INK ? "i" : "h") + q + ":" + n;
  let a = knobs.get(key);
  if (!a) {
    a = document.createElement("canvas"); a.width = a.height = n;
    const k = a.getContext("2d"), put = (px, py, col, s = 1) => { k.fillStyle = col; k.fillRect(px, py, s, s); };
    const r = (n - 1) / 2, big = n >= 25, lg = n >= 19, out = r + 0.6, inn = r - (big ? 2.5 : lg ? 1.5 : 0.9), capR = inn - (big ? 2.2 : lg ? 1.6 : 1.3);
    for (let py = 0; py < n; py++) for (let px = 0; px < n; px++) {
      const dx = px - r, dy = py - r, d = Math.hypot(dx, dy), deg = Math.atan2(dx, -dy) * 180 / Math.PI;      // 0 at the top, clockwise
      const lit = (deg + 135) / 270 <= q / 54 + 0.02 && q > 0 ? hue : GREY, arc = deg >= -140 && deg <= 140;  // the gap at the bottom is the ends of its turn
      if (d > out) continue;
      if (d <= capR) put(px, py, d > capR - 1.1 ? GREY : OFF); else if (d >= inn && arc) put(px, py, lit);
    }
    const ang = (-135 + 270 * q / 54) * Math.PI / 180, ptr = c === INK ? INK : hue, off = big ? 0.5 : 0;
    for (let t = lg ? capR * 0.35 : 0.5; t <= capR - (lg ? 1.3 : 0.9); t += 0.5) put(Math.round(r - off + t * Math.sin(ang)), Math.round(r - off - t * Math.cos(ang)), ptr, big ? 2 : 1);
    knobs.set(key, a);
  }
  g.drawImage(a, x, y);
}

// ---------------------------------------------------------------- controls
function hit(x, y, w, h, o) {
  if (clip) {
    const x1 = Math.max(x, clip.x), y1 = Math.max(y, clip.y), x2 = Math.min(x + w, clip.x + clip.w), y2 = Math.min(y + h, clip.y + clip.h);
    if (x2 <= x1 || y2 <= y1) return false;
    x = x1, y = y1, w = x2 - x1, h = y2 - y1;
  }
  hits.push({ ...o, x: x + OX, y, w, h });
  // While something is dragged the pointer is its alone: nothing else it passes over lights, and what is held stays
  // lit where it was pressed. (A thing carried to be dropped somewhere is the exception: where it would land shows.)
  const m = drag && drag.p && drag.r && !drag.r.drop && !carry ? drag.p : mouse, mx = m.x - OX;
  return mx >= x && mx < x + w && m.y >= y && m.y < y + h;
}
// A handle that resizes a part of the page (docs/M0-AUDIT.md 60). It is a hit like any other, but it lies over
// everything drawn in the frame, whatever was drawn after it: a handle that other things covered in part was a few
// dots wide in places, and the pointer flickered between its two shapes as the hand crossed in and out.
let grips = [];
function grip(x, y, w, h, o) {
  grips.push({ ...o, x: x + OX, y, w, h });
  const mx = mouse.x - OX;
  return mx >= x && mx < x + w && mouse.y >= y && mouse.y < y + h;
}
function button(x, y, w, h, label, on, o, c = INK) {
  const over = hit(x, y, w, h, o), hue = c === INK ? ACC.top : c, ink = on ? PAPER : c === INK ? INK : hue;
  fillr(x, y, w, h, on ? hue : OFF);
  if (over) box(x, y, w, h, INK);
  if (typeof label === "function") label(ink); else text(x + ((w - tw(label)) >> 1), y + ((h - 7) >> 1), label, ink);
  return over;
}
// commands that change nothing worth keeping: playing, choosing, listening
const KIT_HEAR_OK = new Set(["w_kitload", "w_kittryback", "w_mute", "w_solo"]);     // what may be sent to a track while a kit is heard on it and leave it only heard (docs/M0-AUDIT.md 134)
const QUIET = new Set(["w_play", "w_pad", "w_padsel", "w_launch", "w_scene", "w_stopall", "w_arrseek", "w_arrmode", "w_mark", "w_lockstep", "w_rec", "w_audiorec", "w_padrec", "w_midiin", "w_tracksel", "w_devsel", "w_expr", "w_preview"]);
// Where the engine is. A page served by an engine's own host (the Move, or a headless one on a desk) controls that
// engine over a socket; a page served as plain files runs the engine itself, in this browser. ?local forces the latter.
let engine = null, link = "";                           // { host: "move" | "desk" } once the server has said so; "up" or "lost"
if (!new URLSearchParams(location.search).has("local")) findEngine().then((e) => { engine = e; libProbe(!e); });
const engineName = () => engine ? (engine.host === "move" ? "THE MOVE" : "THE DESK HOST") : "THIS BROWSER";
let model = null;                                       // the page's own copy of the project (js/model.js)
const utf8 = new TextDecoder();
const gest = gesture();                                 // which clips the press or key in hand has already changed: the first change of each is a step for undo
// The steps chosen for locks (docs/M0-AUDIT.md 92). One is chosen by holding a step or by its tab; a click with Shift,
// Cmd or Ctrl adds another, or takes one out. A value turned is locked on every one of them: lockStep is the last
// chosen, whose locks the knobs show
const lockSet = new Set();
function lockPick(s, add) {
  if (!add) { const same = lockSet.size === 1 && lockSet.has(s); lockSet.clear(); if (!same) lockSet.add(s); lockStep = same ? -1 : s; return !same; }
  if (lockSet.has(s)) { lockSet.delete(s); lockStep = lockSet.size ? [...lockSet].pop() : -1; return false; }
  lockSet.add(s); lockStep = s; return true;
}
function lockNone() { lockSet.clear(); lockStep = -1; }
const lockWords = () => { const a = [...lockSet].sort((p, q) => p - q).map((s) => s + 1); return a.length > 1 ? "STEPS " + a.slice(0, -1).join(", ") + " AND " + a[a.length - 1] : "STEP " + (a[0] || 0); };
const send = (f, ...a) => {
  if ((f === "w_set" || f === "w_unlock") && lockSet.size > 1 && !send.each) {      // several steps chosen: the same lock on each
    const last = lockStep;
    send.each = true;
    for (const s of [...lockSet].sort((p, q) => p - q)) { lockStep = s; send(f, ...a); }
    send.each = false; lockStep = last;
    return;
  }
  send1(f, ...a);
};
// A sound this page kept, given back to its engine where it was: no change, so no step of undo (docs/M0-AUDIT.md 132)
function sendBack(f, ...a) {
  const m = node && command(f, a, { sel, inst: instOf });
  if (!m) return;
  const { t, c, dv, pad, a: ka, b, d, v } = m.k;
  node.port.postMessage({ name: m.name, k: { t, c, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: FLAG_CONT | FLAG_BACK }, m.blob ? [m.blob.buffer] : []);
}
const send1 = (f, ...a) => {
  if (!node) return;
  if (f === "w_lockstep") return;                       // which step is chosen for locking is the page's own business: the lock rides in each command
  if (f === "w_mark") { gest.begin(); return; }
  if ((f === "w_pad" && a[2] > 0) || (f === "w_midiin" && (a[1] & 0xf0) === 0x90 && a[3] > 0)) zHandAt = performance.now();     // a note played by hand: ZONES' chosen zone follows it (zonesFollow)
  const m = command(f, a, { lock: { c: sel.c, step: lockStep }, sel, inst: instOf });        // the call as a command (js/cmds.js): what it means is all in the record
  if (!m) return;
  const { t, c, dv, pad, a: ka, b, d, v } = m.k;
  node.port.postMessage({ name: m.name, k: { t, c, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: gest.flags(m.name, m.k) }, m.blob ? [m.blob.buffer] : []);
  if (QUIET.has(f)) return;
  if (kitTry && t === kitTry.t && !KIT_HEAR_OK.has(f)) { const k = kitTry; kitTryEnd(true); say("KIT " + k.name + " KEPT ON " + trackName(t) + ": IT WAS CHANGED. UNDO BRINGS BACK THE PADS IT HAD."); }      // a kit being heard, changed: it is kept (docs/M0-AUDIT.md 134)
  dirty = true;                                         // kept in this browser a moment later
  if (f === "w_builtin" || f === "w_padsrc" || f === "w_padclear" || f === "w_padfile") dropSample(a[0], a[1]);     // the pad holds something else now: its sound file is let go
  if (f === "w_padswap" || f === "w_padcopy") {         // a pad moved or copied: the sound file this page keeps for it goes too
    const ka = a[0] + ":" + a[1], kb = a[0] + ":" + a[2], qa = userSamples.get(ka), qb = userSamples.get(kb);
    if (qa || qb) {
      userSamples.delete(kb); if (f === "w_padswap") userSamples.delete(ka);
      if (qa) userSamples.set(kb, { ...qa, slot: a[2] });
      if (qb && f === "w_padswap") userSamples.set(ka, { ...qb, slot: a[1] });
      keepSamples();
    }
    if (f === "w_padcopy" && model && model.tracks[a[0]]) {     // its further layers are copied too, each into the first free place, as the engine gives them out: their sounds go the same way
      const t = a[0], used = new Set(model.tracks[t].devices.filter((d) => d.role === "layer").map((d) => d.at));
      let any = false;
      laysOf(t, a[2]).slice(1).forEach((d) => { used.delete(d.at); any = userSamples.delete(t + ":" + d.at) || any; });
      laysOf(t, a[1]).slice(1).forEach((d) => { let s2 = NPAD; while (used.has(s2)) s2++; if (s2 >= NSLOT) return; used.add(s2); const q = userSamples.get(t + ":" + d.at); if (q) { userSamples.set(t + ":" + s2, { ...q, slot: s2 }); any = true; } });
      if (any) keepSamples();
    }
  }
  if (f === "w_trackcopy") {                            // a track became a copy of another: the sounds this page keeps for it are that one's
    const [to, from] = a;
    for (const k of [...userSamples.keys()]) if (k.startsWith(to + ":")) userSamples.delete(k);
    for (const [k, q] of [...userSamples]) if (k.startsWith(from + ":")) userSamples.set(to + ":" + q.slot, { ...q, t: to });
    keepSamples();
  }
  if (f === "w_padstack" && model && model.tracks[a[0]]) {     // a pad added to another as more layers: the sounds this page keeps go to the places the engine gives out, the pad's own if it held nothing, then the first free ones
    const t = a[0], used = new Set(model.tracks[t].devices.filter((d) => d.role === "layer").map((d) => d.at)), tgt = laysOf(t, a[2]);
    let hollow = tgt.length === 1 && !layFull(tgt[0]), n = tgt.length, any = false;
    laysOf(t, a[1]).filter(layFull).forEach((d) => {
      let s2 = a[2];
      if (hollow) hollow = false;
      else { if (n >= NLAY) return; s2 = NPAD; while (used.has(s2)) s2++; if (s2 >= NSLOT) return; used.add(s2); n++; }
      const q = userSamples.get(t + ":" + d.at);
      if (q) { userSamples.set(t + ":" + s2, { ...q, slot: s2 }); any = true; }
    });
    if (any) keepSamples();
  }
};
function select(t, c) {
  const kit = S && tr(t).type === 2;
  if (t !== sel.t || !S) lastPitch = kit ? 36 + (model && model.tracks[t] ? model.tracks[t].pad | 0 : 0) : 48;      // the note a new step gets: the kit's chosen pad, or C3
  if (t !== sel.t || c !== sel.c) { lockNone(); send("w_lockstep", c, -1); }
  showMaster = false;
  if (t !== sel.t) seldev = "";
  if (t !== sel.t && kit && model && model.tracks[t]) layChoose(t, model.tracks[t].pad | 0, model.tracks[t].laysel | 0);      // the layer that track's pad shows
  sel = { t, c };
  node && node.port.postMessage({ sel: { ...sel, wa: wz.a, wb: wz.a > 0 || wz.b < 1 ? wz.b : 0, wp: wz.wp | 0 } });
}
// ---------------------------------------------------------------- what is chosen, in step with everyone else
// The chosen track, each track's chosen device and a kit's chosen pad are the project's (docs/M0-AUDIT.md 49): choose
// one here and the Move's own controls and any other page show it; choose one there and this page does. Whichever
// side moved since the two last agreed wins. This page's own move is sent; another's is taken up. A project that has
// just arrived says what is chosen in it. The returns' and the master's devices are this page's own view.
let syn = null;
const devCode = (key) => key === "seq" ? 0 : key === "sound" || key === "rack" || key === "strip" ? 1 : key.startsWith("ins") ? 2 + +key.slice(3) : key === "mix" ? 6 : key.startsWith("mfx") ? 7 + +key.slice(3) : -1;      // (7 to 10: the MIDI effects)
function devKey(t, code) {
  const T = model.tracks[t];
  if (code === 0) return T.type === 3 ? "" : "seq";
  if (code === 1) return T.type === 2 && (seldev === "rack" || seldev === "strip") ? seldev : "sound";
  if (code >= 2 && code <= 5) return T.devices.some((d) => d.role === "ins" && d.at === code - 2) ? "ins" + (code - 2) : "";
  if (code >= 7 && code <= 10) return T.devices.some((d) => d.role === "midi" && d.at === code - 7) ? "mfx" + (code - 7) : "";
  return code === 6 ? "mix" : "";
}
function selSync() {
  if (!model || !S) return;
  if (!syn || syn.of !== model) syn = { of: model, t: sel.t, tw: 0, dev: {}, dw: {}, pad: {}, pw: {}, lay: {}, lw: {} };
  // A choice made here is sent, and takes a moment to come back in the page's copy of the project. Until it has (or a
  // second and a half have gone by), what the copy says is the old choice, not somebody else's new one: it is not taken up
  const at = performance.now(), mine = (until) => at < until;
  const mt = model.trk | 0;
  if (sel.t !== syn.t) { send("w_tracksel", sel.t); syn.t = sel.t; syn.tw = at + 1500; }
  else if (mt === syn.t) syn.tw = 0;
  else if (!mine(syn.tw) && mt < model.tracks.length) { syn.t = mt; select(mt, tr(mt).clip >= 0 ? tr(mt).clip : model.tracks[mt].clip | 0); }
  const t = sel.t, T = model.tracks[t];
  if (!showMaster) {
    const md = T.dev === undefined ? 1 : T.dev | 0, code = devCode(seldev);
    if (code >= 0 && code !== syn.dev[t]) { send("w_devsel", t, code); syn.dev[t] = code; syn.dw[t] = at + 1500; }
    else if (md === syn.dev[t]) syn.dw[t] = 0;
    else if (!mine(syn.dw[t] || 0)) { syn.dev[t] = md; const key = devKey(t, md); if (key && devCode(seldev) !== md) seldev = key; }
  }
  if (T.type === 2) {
    const mp = T.pad | 0, lp = curPad(), ml = T.laysel | 0;
    let moved = 0;                                      // the pad changed: 1 here, 2 taken up from elsewhere
    if (syn.pad[t] === undefined) { syn.pad[t] = mp; if (lp !== mp) lastPitch = 36 + mp; moved = 2; }
    else if (lp !== syn.pad[t]) { send("w_padsel", t, lp); syn.pad[t] = lp; syn.pw[t] = at + 1500; moved = 1; }
    else if (mp === syn.pad[t]) syn.pw[t] = 0;
    else if (!mine(syn.pw[t] || 0)) { syn.pad[t] = mp; lastPitch = 36 + mp; moved = 2; }
    // which of the chosen pad's layers is shown, the same way. Another pad chosen shows its first layer, here and in the engine
    if (layFor.slot >= 0 && (layFor.t !== t || laysOf(t, layFor.pad).length > layFor.i || at > layFor.until)) layFor.slot = -1;      // the layer asked for has come, or never will
    if (moved === 2) { layChoose(t, curPad(), ml); syn.lay[t] = ml; syn.lw[t] = 0; }
    else {
      if (moved === 1) { syn.lay[t] = 0; syn.lw[t] = at + 1500; }
      const ll = curLay();
      if (ll !== syn.lay[t]) { if (layFor.slot < 0) send("w_layer", t, curPad(), 2, ll); syn.lay[t] = ll; syn.lw[t] = at + 1500; }
      else if (ml === syn.lay[t]) syn.lw[t] = 0;
      else if (!mine(syn.lw[t] || 0)) { syn.lay[t] = ml; layChoose(t, curPad(), ml); }
    }
  }
}
// ---------------------------------------------------------------- devices, from the page's own copy of the project
// what a pad is called: what it holds, or, holding nothing, its note
function padLabel(l) { const k = kit[l]; return k ? (k.empty ? noteName(36 + l) : k.name || PADS[l & 15]) : PADS[l] || noteName(36 + l); }
const curPad = () => Math.max(0, Math.min(NPAD - 1, lastPitch - 36));         // the kit pad the page has chosen
// A kit pad's layers (docs/M0-AUDIT.md 82). A pad holds up to eight: its first is the pad's own device, each further
// one a device of role "layer" at a place of its own past the pads' (32 to 63), in the pad's order. layFor: which of
// the chosen pad's layers the page has chosen; slot: the place a layer just asked for will have, until the page's
// copy of the project shows it (the engine gives a new layer the first free place, and so does layNew).
const NLAY = 8, NSLOT = 64, PMODE = ["STACK", "VELOCITY", "CYCLE", "RANDOM", "MORPH", "SEQUENCE"], LAY_UNITY = 0.8, LAYC = "#2cc6d2";
let layFor = { t: -1, pad: -1, i: 0, slot: -1, until: 0 };
function laysOf(t, pad) {
  const L = model ? model.tracks[t].devices : [];
  return [find(L, "pad", pad) || null, ...L.filter((d) => d.role === "layer" && d.pad === pad)];
}
function curLay() {
  if (layFor.t !== sel.t || layFor.pad !== curPad() || !model) return 0;
  const n = laysOf(sel.t, layFor.pad).length;
  return layFor.i < n || (layFor.i === n && layFor.slot >= 0) ? layFor.i : n - 1;
}
function curSlot(t = sel.t) {                           // the place the track's chosen pad's chosen layer has: what is shown, shaped and loaded into
  if (!model || !model.tracks[t] || model.tracks[t].type !== 2) return 0;
  const T = model.tracks[t], mine = t === sel.t, pad = mine ? curPad() : T.pad | 0, i = mine ? curLay() : T.laysel | 0, L = laysOf(t, pad);
  return i > 0 && L[i] ? L[i].at : i > 0 && mine && i === L.length && layFor.slot >= 0 ? layFor.slot : pad;
}
const slotPad = (t, slot) => { if (slot < NPAD) return slot; const d = model && find(model.tracks[t].devices, "layer", slot); return d ? d.pad : -1; };      // the pad a place belongs to
const slotDev = (t, slot) => model ? find(model.tracks[t].devices, slot < NPAD ? "pad" : "layer", slot) : null;
function slotWords(t, slot) {                           // a place, said: its pad, and which layer when it is not the pad's only one
  const pad = slot < NPAD ? slot : slotPad(t, slot), L = pad >= 0 ? laysOf(t, pad) : [], i = L.findIndex((d) => d && d.at === slot && (slot < NPAD) === (d.role === "pad"));
  return pad < 0 ? "PAD " + (curPad() + 1) + ", A NEW LAYER" : "PAD " + (pad + 1) + (L.length > 1 ? ", LAYER " + (Math.max(0, i) + 1) : "");
}
function layChoose(t, pad, i) { layFor = { t, pad, i, slot: -1, until: 0 }; }
// One more layer on a pad, holding nothing: the engine is asked, and the place it will give is worked out here, so
// that a sound can be sent to it at once. -1, said: the pad has eight, or the kit's thirty-two further places are used.
function layNew(t, pad) {
  const L = laysOf(t, pad), used = new Set(model.tracks[t].devices.filter((d) => d.role === "layer").map((d) => d.at));
  if (layFor.t === t && layFor.slot >= 0) used.add(layFor.slot);
  if (L.length >= NLAY) { say("PAD " + (pad + 1) + " HOLDS EIGHT LAYERS, WHICH IS ALL A PAD HOLDS."); return -1; }
  let s = NPAD; while (s < NSLOT && used.has(s)) s++;
  if (s >= NSLOT) { say("THIS KIT HAS NO ROOM FOR ANOTHER LAYER: ITS PADS SHARE THIRTY-TWO PAST THEIR FIRST."); return -1; }
  send("w_layer", t, pad, 0);
  if (t === sel.t && pad === curPad()) layFor = { t, pad, i: L.length, slot: s, until: performance.now() + 2500 };
  return s;
}
// the device a place on a track means: dv is the number the panels have always used for it (core.h's DV_*)
function devAt(t, dv) {
  if (!model) return null;
  const T = model.tracks[t], L = T.devices, slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv];
  if (dv === 2) return T.type === 2 ? slotDev(t, curSlot(t)) : find(L, "src");      // a kit's: what the chosen pad's chosen layer holds
  if (dv === 3) return find(L, "mix");
  if (dv === 1) return find(L, "seq");
  if (dv === 12) return T.type === 2 ? find(L, "strip", t === sel.t ? curPad() : T.pad) : null;      // a kit pad's routing: a number of the page's own, past the core's
  if (slot !== undefined) return find(L, "ins", slot);
  if (dv >= 18 && dv <= 21) return find(L, "midi", dv - 18);      // a MIDI effect, by its place in the zone (DV_MFX1..4)
  if (dv >= DV_MOD1 && dv < DV_MOD1 + NMOD) return find(L, "mod", dv - DV_MOD1);      // a modulator, by its slot (DV_MOD1..8)
  if (dv === 16 || dv === 17) return retDev[dv - 16];   // the effect a return holds, where it is one of the chains'
  if (dv >= 6 && dv <= 9) return (model.devices || []).find((d) => d.role === "fx" && CAT && CAT.byType.get(d.type) && CAT.byType.get(d.type).cat !== "effect" && CAT.byType.get(d.type).kind === dv - 6) || null;     // a return or the master, by what it is
  return null;
}
const instOf = (t, dv) => { const d = devAt(t, dv); return d ? d.id : 0; };       // its instance id: what a command names it by
// The chosen track's devices as the panels read them (id to { label, v, text, lock, .. }), worded here from the
// copy and the catalog. With a step chosen for locking, a value locked on it shows the lock's value.
const baseSeen = new Map();                           // each played value's knob as last seen, and when it last moved (fromModel)
function fromModel() {
  const T = model.tracks[sel.t], L = T.devices, q = clipOf(model, sel.t, sel.c), isKit = T.type === 2;
  const lockAt = (d) => lockStep < 0 || !d ? null : (id) => { const l = q.locks.find((k) => k[0] === lockStep && k[1] === d.id && k[2] === id); return l ? l[3] : undefined; };
  // No step chosen: a value shows what is being played, not where its knob stands: a step's lock, what a random source
  // or the hand adds (docs/M0-AUDIT.md 112), what the track's modulators and an instrument's own LFO add (docs/DEVICES-
  // PLAN.md 7.2). The engine says which (S.now). What a note was given holds only while the clock runs; what is worked
  // out afresh (1024: a modulator, the hand, an instrument's own LFO) holds whether it runs or not
  const now = new Map();
  if (lockStep < 0 && S && S.now && S.state) {
    const run = S.state[0] > 0, w = new DataView(S.now.buffer, S.now.byteOffset, S.now.byteLength), n = Math.min(96, w.getUint32(0, true));
    for (let i = 0; i < n; i++) {
      const id = w.getUint32(4 + 12 * i, true), pa = w.getUint32(8 + 12 * i, true), v = w.getFloat32(12 + 12 * i, true);
      if (!run && !(pa & 1024)) continue;
      const m = now.get(id) || now.set(id, new Map()).get(id), was = m.get(pa & 255);
      const e = was || m.set(pa & 255, { off: 0, over: 0 }).get(pa & 255);
      if (pa & 512) e.over += v; else if (pa & 256) e.off += v; else e.abs = v;
      if (!(pa & 1792)) e.step = true;                  // (a step's lock: drawn as one)
    }
  }
  // A value being changed (dragged here, or turned on the Move) shows where it is being put, not what is played:
  // for as long as the drag lasts, and a second and a half after its last change (docs/M0-AUDIT.md 113)
  const tnow = performance.now();
  const playAt = (d) => { const m = d && now.get(d.id); return m ? (id) => {
    const e = m.get(id); if (!e) return undefined;
    const key = d.id + ":" + id, base = d.p ? d.p[id] : undefined, w = baseSeen.get(key);
    if (!w) { baseSeen.set(key, { v: base, t: -1e9, held: false }); return e; }
    if (w.v !== base) { w.v = base; w.t = tnow; w.held = !!drag; }
    if (w.held && !drag) { w.held = false; w.t = tnow; }
    return w.held || tnow - w.t < 1500 ? undefined : e;
  } : null; };
  const src = devAt(sel.t, 2), one = (d) => d ? params(CAT, d, lockAt(d), playAt(d)) : new Map();
  par = one(src); mix = one(find(L, "mix")); seqPar = params(CAT, find(L, "seq")); stripPar = one(devAt(sel.t, 12));
  ins = [0, 1, 2, 3].map((i) => one(find(L, "ins", i)));
  mfxp = [0, 1, 2, 3].map((i) => one(find(L, "midi", i)));      // the MIDI effects, by place
  modp = Array.from({ length: NMOD }, (_, i) => one(find(L, "mod", i)));      // the modulators, by slot
  fx = [new Map(), new Map(), new Map(), new Map()];    // by kind: the delay, the reverb, the chorus, the master; one a return does not hold has no values
  retDev = [null, null]; retPar = [new Map(), new Map()];
  for (const d of model.devices || []) {
    const y = CAT.byType.get(d.type);
    if (d.role !== "fx" || !y) continue;
    if (y.cat === "effect") { if (d.at < 2) { retDev[d.at] = d; retPar[d.at] = params(CAT, d); } }      // an effect of the chains' on a return: its kind is no return's number
    else { fx[y.kind] = params(CAT, d); if (d.at < 2) ret[d.at] = y.kind; }
  }
  const rack = find(L, "src"), y = rack && CAT.byType.get(rack.type);
  sound = T.type === 0 ? [y ? y.name : "", (CAT.presets[y ? y.kind : 0] || [])[rack.preset || 0] || ""] : T.type === 3 ? ["LOOP", q.au ? soundName(CAT, (T.sounds || [])[q.au[0] - 1]) : "NO SOUND"]
    : T.type === 4 ? ["EMPTY", ""] : [isKit ? "KIT" : "SAMPLER", soundName(CAT, isKit ? (find(L, "pad", 0) || {}).path : (rack || {}).path)];
  const lays = isKit ? L.filter((q) => q.role === "layer") : [], full = (q) => !!q && (q.type === 22 || !!q.path);
  kit = isKit ? Array.from({ length: NPAD }, (_, i) => { const LS = [find(L, "pad", i), ...lays.filter((q) => q.pad === i)], d = LS.find(full) || {}, s = (find(L, "strip", i) || {}).p || {}, empty = !full(d);     // (a pad of the second bank that holds nothing is not in the list at all). A pad is what its first layer that holds something is
    const bit = 2 ** i, pm = T.pmute || 0, ps = T.psolo || 0, mute = Math.floor(pm / bit) % 2 === 1, solo = Math.floor(ps / bit) % 2 === 1;     // (a bit a pad, thirty-two of them: past what << can count)
    return { src: d.type === 22 ? 1 : 0, empty, name: empty ? "" : soundName(CAT, d.path), choke: s[0] | 0, entry: s[1] | 0, sends: (s[2] > 0.001) + (s[3] > 0.001), mute, solo, heard: !mute && (!ps || solo), lays: LS.length, mode: s[5] | 0 }; }) : [];
}
function gotCatalog(text) {
  CAT = catalogFrom(text);
  ENGINES = CAT.engines.filter((y) => y.kind >= 0 && y.name !== "SAMPLER").map((y) => y.name);
  PRESETS = CAT.presets; NPRE = PRESETS.map((l) => l.length); DRUMS = CAT.drums;
  INSERTS = ["NONE"]; for (const y of CAT.effects) INSERTS[y.kind] = y.name;
  SEQ = []; for (const y of CAT.types) if (y.cat === "sequencer") SEQ[y.kind] = y.name;
}
// a parameter's 0..1 back to what the core keeps: 0..1 for a continuous one, a whole number for the rest
// While a value is being dragged its knob stands where the hand has put it, at once; its words are the engine's own,
// a moment later. inHand: the values the drag in hand has given, by device and id.
const inHand = new Map();
const mapOfDv = (dv) => dv === 1 ? seqPar : dv === 2 ? par : dv === 3 ? mix : dv === 4 || dv === 5 ? ins[dv - 4] : dv === 10 || dv === 11 ? ins[dv - 8] : dv >= 6 && dv <= 9 ? fx[dv - 6] : dv === 12 ? stripPar : dv >= 18 && dv <= 21 ? mfxp[dv - 18] : dv >= DV_MOD1 && dv < DV_MOD1 + NMOD ? modp[dv - DV_MOD1] : null;
// What the hand does to any value (docs/M0-AUDIT.md 110), whichever control turns it. With Cmd or Ctrl held it goes to
// the nearest common value: an eighth of its turn (so the middle, the ends, the quarters), or where a new device has it;
// a pitch in semitones goes by octaves. With Alt held and a step chosen for locks, it is not turned at all: its lock
// comes off that step. With Record on and the clip playing, the engine writes it as a lock on each step that plays
// while it is held (recTurn: so the release can tell the engine the hand has let go).
const LOCKDV = new Set([2, 4, 5, 10, 11, 12, 18, 19, 20, 21]), recArmed = () => !!S && (S.state[8] & 2) > 0;
let recTurn = false, recStep = -1, recWhy = "";
// Record is on and a value is turned: is it being recorded? Said either way, once a drag, so a turn that records
// nothing says why (docs/M0-AUDIT.md 111)
function recCheck(dv, p) {
  if (!drag || lockStep >= 0 || !S || !recArmed()) return false;
  const T = tr(sel.t), why = !(p.lock && LOCKDV.has(dv)) ? p.label + " IS NOT A VALUE A STEP CAN LOCK: IT IS JUST TURNED."
    : !(S.state[0] > 0) ? "RECORD IS ON BUT NOTHING PLAYS: " + p.label + " IS JUST TURNED. PRESS PLAY TO RECORD IT AS LOCKS."
    : T.clip < 0 ? "RECORD IS ON BUT " + trackName(sel.t) + " PLAYS NO CLIP: " + p.label + " IS JUST TURNED. LAUNCH A CLIP TO RECORD IT AS LOCKS." : "";
  if (why) { if (recWhy !== why) say(recWhy = why); return false; }
  if (!recTurn) say("RECORDING " + p.label + " AS LOCKS INTO CLIP " + (T.clip + 1) + " OF " + trackName(sel.t) + ", ON EACH STEP THAT PLAYS WHILE IT IS HELD.");
  return true;
}
function snapV(p, v) {
  if (p.kind !== 0) {
    if (p.unit !== 5 || p.max - p.min < 24) return v;   // (a choice or a short count is stepped already)
    const st = Math.round((p.min + v * (p.max - p.min)) / 12) * 12;
    return clamp((st - p.min) / (p.max - p.min));
  }
  const e = Math.round(v * 8) / 8;
  return p.def !== undefined && Math.abs(v - p.def) < Math.abs(v - e) ? p.def : e;
}
function unlockPar(dv, p) {                             // the value's lock off the chosen steps
  if (p.lock !== 2 && lockSet.size < 2) { say(p.label + " IS NOT LOCKED ON " + lockWords() + "."); return; }
  send("w_unlock", sel.t, p.id, instOf(sel.t, dv));
  say(p.label + " UNLOCKED FROM " + lockWords() + ".");
}
function setPar(dv, p, v) {
  if (mapping && p.kind === 0 && lockStep < 0) return;  // a source is being mapped: a knob is not turned, it is given to the source (mapTurn)
  const hb = heldBy(dv, p);
  if (hb >= 0) { say(macName(hb) + " HOLDS " + p.label + ": TURN THE MACRO, OR SWITCH ITS MAPPING OFF."); return; }
  if (altHeld && lockStep >= 0 && p.lock) {             // Alt: this value's lock comes off the step, and nothing is turned
    if (!drag || !drag.unlocked) unlockPar(dv, p);
    if (drag) drag.unlocked = true;
    return;
  }
  v = Math.max(0, Math.min(1, v));
  if (cmdHeld && drag) v = snapV(p, v);
  p.v = v;
  if (drag) inHand.set(dv + ":" + p.id, { dv, id: p.id, v });
  if (recCheck(dv, p)) { recTurn = true; recStep = tr(sel.t).step; }
  const nv = p.kind === 0 ? v : Math.round(p.min + v * (p.max - p.min));
  if (dv === 2 && isEvil(sel.t) && p.id >= 1 && p.id < 22 && (p.id - 1) % 7 === 0 && nv === 7) {     // EVIL's OWN chosen, never drawn: the shape is drawn in and DEPTH goes to 100 % (core/cmd.c): said (review F7)
    const k = (p.id - 1) / 7, B = (find(model.tracks[sel.t].devices, "src") || {}).blob || [], d = par.get(EV.PAL(k, 3));
    if (!(B[k * EV.OWNN + EV.OLEN] | 0) && d && Math.abs(d.v - 1) > 0.001) say("PAL " + (k + 1) + ": YOUR OWN SHAPE. WHAT WAS SOUNDING IS DRAWN IN TO BEND, AND DEPTH IS SET TO 100 %.");
  }
  send("w_set", sel.t, dv, p.id, nv);
}
// the mixer's faders and bars, which are not knobs of a panel: the same double click and the same snap
const mixDef = (id) => { const d = model && find(model.tracks[sel.t].devices, "mix"), y = d && CAT && CAT.byType.get(d.type), q = y && y.par.get(id); return q ? q.def : 0; };
const mixSnap = (id, v) => { if (!cmdHeld) return v; const e = Math.round(v * 8) / 8, d = mixDef(id); return Math.abs(v - d) < Math.abs(v - e) ? d : e; };
function mixReset(t, id, label) { send("w_set", t, 3, id, mixDef(id)); say(trackName(t) + "'S " + label + " BACK TO ITS FIRST VALUE."); }
function resetPar(dv, p) {                              // a double click: back to where a new device has it
  if (p.def === undefined) return;
  setPar(dv, p, p.def);
  say(p.label + (lockStep >= 0 && p.lock ? " LOCKED ON " + lockWords() + " AT ITS FIRST VALUE." : " BACK TO ITS FIRST VALUE."));
}
function turn(dv, p, x, y, w, h, what, idle) {    // drag up and down to turn it. idle: why it does nothing as things stand, if it does nothing
  const lk = (lockStep >= 0 && p.lock ? (p.lock === 2 ? ". Locked on step " + (lockStep + 1) + ": hold Alt and click to take the lock off" : ". Drag to lock it on step " + (lockStep + 1)) : ". Drag up or down")
    + ". Double-click for its first value; hold " + CMDKEY + " to snap to common values";
  const cl = claimed(dv, p, x, y, w, h, what || p.label);
  if (cl) return cl.over;
  return hit(x, y, w, h, { tip: (what || p.label) + " " + p.text + (idle ? ". It does nothing now: " + idle : "") + lk, start: () => p.v, drag: (d, v0) => setPar(dv, p, v0 - d.dy / 110),
    click: () => { if (altHeld && lockStep >= 0 && p.lock) unlockPar(dv, p); }, dbl: () => resetPar(dv, p), menu: (pt) => modWithMenu(dv, p, pt) });
}

// ---------------------------------------------------------------- values that follow a source (docs/M0-AUDIT.md 80)
// A device's four random sources, what the hand does to a note, and a kit's macros. A source is mapped the same way
// whichever it is: press its MAP (a macro's name), drag a knob for how far, click the knob to switch that off and
// on, Escape to end. While a source is being mapped the browser's place lists the mappings (drawMapList). Random and
// expression add to where a knob stands; a macro holds the knob, as Live's does, and the knob shows whose it is.
// A mapping as the project keeps it: [device's id, value's id, layer, source, flags (1 off, 2 both ways), a, b].
const ML_RND = 0, ML_EXP = 1, ML_MAC = 2, ML_MOD = 3, MP_VEL = 240, MP_TIME = 241, LATE_MS = 40;
const SRCC = ["#f07a28", "#f25fa7", "#9b7bff", "#a8d24b"], MACC = "#a8d24b", XSN = ["VELOCITY", "PITCH BEND", "MOD WHEEL", "AFTERTOUCH"], LAYN = ["RANDOM", "EXPRESSION", "MACRO", "MODULATOR"];
const SBW = 17, EXW = 96, RNW = 172, RNC = 84, MCW = 40, macW = (n) => (n >> 1) * MCW + 10;
const MAPDV = [2, 12, 4, 5, 10, 11, 3];                 // the places a macro reaches: the pad, its routing, the effects, the mix
const macReach = (dv) => MAPDV.includes(dv) || (dv >= 18 && dv <= 21) || (dv >= 23 && dv <= 30);     // .. and on every track, the MIDI effects and the modulators (docs/DEVICES-PLAN.md 1.3)
let mapping = null;                                     // the source being mapped: { layer, src, t }
const biWant = new Map();                               // a random source asked to reach both ways before anything follows it
const clamp = (v, lo = 0, hi = 1) => Math.max(lo, Math.min(hi, v));
const pc = (a) => (a < 0 ? "-" : "+") + Math.round(Math.abs(a) * 100) + " %";
const mapsOf = (t = sel.t) => (model && model.tracks[t] && model.tracks[t].maps) || [];
const mapFor = (inst, param, layer, src = -1) => mapsOf().find((m) => m[0] === inst && m[1] === param && m[2] === layer && (src < 0 || m[3] === src));     // (a modulator's: one a slot, so it is asked for by its slot)
const nmacOf = (t = sel.t) => (model && model.tracks[t] && model.tracks[t].nmac) || 8;
const macName = (i, t = sel.t) => ((model && model.tracks[t] && model.tracks[t].macn) || [])[i] || "MACRO " + (i + 1);
const srcName = (layer, src) => layer === ML_RND ? "RND " + (src + 1) : layer === ML_EXP ? XSN[src] : layer === ML_MOD ? modName(src) : macName(src);
const srcHue = (layer, src) => layer === ML_MAC ? MACC : layer === ML_MOD ? MOC[modKind(src)] || DIM : SRCC[src & 3];
const amtOf = (m) => m[2] === ML_MAC ? m[6] - m[5] : m[5];
const biOf = (m) => m[2] === ML_RND ? !!(m[4] & 2) : m[2] === ML_MOD ? !modUp(m[3]) : m[2] === ML_EXP && m[3] === 1;     // both ways about where the knob stands: a random source asked to, and the pitch wheel
const srcBi = (inst, src) => { const m = mapsOf().find((q) => q[0] === inst && q[2] === ML_RND && q[3] === src); return m ? !!(m[4] & 2) : !!biWant.get(inst + ":" + src); };
const mapCan = (dv, p) => !!mapping && (p.kind === 0 || mapping.layer === ML_MAC) && (mapping.layer === ML_MAC ? macReach(dv) : mapping.layer === ML_MOD ? modReach(dv) : farReach(dv));     // a macro takes a stepped value too, step by step (7.4)
// the random sources and the hand reach what a modulator does, every modulator's values included (docs/DEVICES-PLAN.md 1.2, review B6)
const farReach = (dv) => (dv === 2 && !(model && model.tracks[sel.t] && model.tracks[sel.t].type === 3)) || dv === 3 || dv === 12 || dv === 4 || dv === 5 || dv === 10 || dv === 11 || (dv >= 18 && dv <= 21) || (dv >= DV_MOD1 && dv < DV_MOD1 + NMOD);
// a modulator reaches the track's own values: its instrument, pads, effects, MIDI effects, mix, and the modulators below the one being mapped
const modReach = (dv) => (dv === 2 && !(model && model.tracks[sel.t] && model.tracks[sel.t].type === 3)) || dv === 3 || dv === 12 || dv === 4 || dv === 5 || dv === 10 || dv === 11 || (dv >= 18 && dv <= 21) || (dv >= DV_MOD1 && dv - DV_MOD1 > mapping.src && dv - DV_MOD1 < NMOD);
// what a source is doing now: 0..1, or -1..1 for one that reaches both ways (S.live 12..19: the random sources of the chosen instrument, then the hand)
const srcNow = (layer, src, bi) => { if (layer === ML_MOD) return modOut(src); const L = S && S.live, s = L && L.length >= 20 ? L[(layer === ML_RND ? 12 : 16) + src] : layer === ML_EXP && src === 1 ? 0.5 : 0; return bi ? 2 * s - 1 : s; };
function heldBy(dv, p) {                                // the macro that holds a value, or -1
  if (!model || !S || !macReach(dv) || tr(sel.t).type === 4) return -1;
  const m = mapFor(instOf(sel.t, dv), p.id, ML_MAC);
  return m && !(m[4] & 1) && m[3] < nmacOf() ? m[3] : -1;
}
function mapSrc(layer, src) {                           // begin mapping a source; the same one again ends it
  if (mapping && mapping.layer === layer && mapping.src === src) return mapEnd();
  mapping = { layer, src, t: sel.t };
  say("MAPPING " + srcName(layer, src) + ". DRAG A KNOB FOR HOW FAR IT MOVES IT; CLICK THE KNOB TO SWITCH THAT OFF AND ON. ESCAPE ENDS.");
}
function mapEnd() { if (mapping) { mapping = null; say("MAPPING ENDED. THE BROWSER IS BACK."); } }
function mapGuard() {                                   // what is being mapped is no longer on the page: mapping ends
  if (!mapping || !S) return;
  const T = tr(sel.t), l = mapping.layer;
  if (mapping.t !== sel.t || ui.tab !== 0 || showMaster || view !== "main" || (l === ML_MAC ? T.type === 4 || !ui.mac || mapping.src >= nmacOf() : l === ML_MOD ? T.type === 3 || ui.side !== "mod" || mapping.src >= modN() : T.type === 3 || ui.side !== (l === ML_RND ? "rnd" : "exp"))) mapping = null;
}
// A press on a value while a source is being mapped: a drag sets how far the source moves it (none at all takes the
// mapping away), a click switches it off and on. far: how that is worded.
function mapHit(x, y, w, h, inst, param, nm, delta, far = pc, more = "") {
  const { layer, src } = mapping, sn = srcName(layer, src), m = mapFor(inst, param, layer, layer === ML_MOD ? src : -1), mine = m && m[3] === src, off = m && (m[4] & 1);
  let last = null;
  return hit(x, y, w, h, { tip: nm + (mine ? ": " + sn + " moves it " + far(amtOf(m)) + (off ? ", switched off" : "") + ". Drag to change how far, back to nothing to take the mapping away; click to switch it " + (off ? "on" : "off")
      : m ? ": it follows " + srcName(layer, m[3]) + ". Drag to give it to " + sn + " instead" : ". Drag to have " + sn + " move it: up or right for more, down or left for less") + more,
    start: () => mine ? amtOf(m) : 0,
    drag: (d, v0) => { last = clamp(v0 + delta(d), -1, 1); send("w_map", sel.t, inst, param, layer, src, 0, last); },
    end: () => {
      if (last === null) return;
      if (Math.abs(last) < 0.01) return say(nm + " NO LONGER FOLLOWS " + sn + ".");
      if (layer === ML_RND && !mine && biWant.get(inst + ":" + src)) send("w_map", sel.t, inst, param, layer, src, 5, 1);     // the source was set both ways before it had anything: now it has
      say(sn + " MOVES " + nm + " " + far(last) + (layer === ML_MAC ? " FROM WHERE IT STOOD." : "."));
    },
    click: () => {
      if (!mine) return say("DRAG " + nm + " TO HAVE " + sn + " MOVE IT.");
      send("w_map", sel.t, inst, param, layer, src, 3, off ? 1 : 0);
      say(sn + " TO " + nm + (off ? " IS ON AGAIN." : " IS SWITCHED OFF: IT IS KEPT, AND DOES NOTHING."));
    } });
}
// A value that is not the hand's to turn as things stand: a source is being mapped, so a press gives the value to
// the source; or a macro holds it. Every control that turns a value asks here first, the ones with a drag of their
// own too (a sample's points, a handle on a picture). null: it is free. delta: how far a drag is, where not a knob's.
function claimed(dv, p, x, y, w, h, nm, delta) {
  if (!p) return null;
  if (mapping && lockStep < 0) return { over: mapTurn(dv, p, x, y, w, h, nm, delta) };
  const hb = heldBy(dv, p);
  if (hb < 0) return null;
  return { over: hit(x, y, w, h, { tip: nm + " " + p.text + ". " + macName(hb) + " holds it: turn that macro to move it. To move it by hand, switch the mapping off or take it away, in the list the macro's name opens",
    click: () => say(macName(hb) + " HOLDS " + nm + ": TURN THE MACRO.") }) };
}
// A picture, or a handle on one, that sets a value across and a value up and down, while a source is being mapped:
// the way the drag first goes says which of the two is given to the source. sw, sh: the dots a whole turn is.
function mapPic(x, y, w, h, dv, px, py, sw, sh, what) {
  const { layer, src } = mapping, sn = srcName(layer, src), inst = instOf(sel.t, dv), can = (p) => !!p && mapCan(dv, p);
  const mine = (p) => { const m = can(p) ? mapFor(inst, p.id, layer, layer === ML_MOD ? src : -1) : null; return m && m[3] === src ? m : null; }, both = can(px) && can(py);
  if (!can(px) && !can(py)) return hit(x, y, w, h, { tip: what + ". " + sn + " cannot be mapped to this. Escape ends mapping", click: () => say(sn + " CANNOT BE MAPPED TO THIS.") });
  const told = [px, py].filter(mine).map((p) => { const m = mine(p); return sn + " moves " + p.label + " " + pc(amtOf(m)) + (m[4] & 1 ? ", switched off" : ""); }).join("; ");
  let axis = 0, last = null;
  return hit(x, y, w, h, { tip: what + ". Drag " + (both ? "across to have " + sn + " move " + px.label + ", up and down for " + py.label : "to have " + sn + " move " + (can(px) ? px : py).label) + ". " + (told ? told + ". " : "") + "Click to switch what it moves here off and on",
    start: () => [mine(px) ? amtOf(mine(px)) : 0, mine(py) ? amtOf(mine(py)) : 0],
    drag: (d, v0) => {
      if (!axis) axis = !can(py) ? 1 : !can(px) ? 2 : Math.abs(d.dx) >= Math.abs(d.dy) ? 1 : 2;
      const p = axis === 1 ? px : py, a = clamp(axis === 1 ? v0[0] + d.dx / sw : v0[1] - d.dy / sh, -1, 1);
      last = { p, a }; send("w_map", sel.t, inst, p.id, layer, src, 0, a);
    },
    end: () => { if (last) say(Math.abs(last.a) < 0.01 ? last.p.label + " NO LONGER FOLLOWS " + sn + "." : sn + " MOVES " + last.p.label + " " + pc(last.a) + (layer === ML_MAC ? " FROM WHERE IT STOOD." : ".")); },
    click: () => {
      const ms = [px, py].map((p) => [p, mine(p)]).filter(([, m]) => m);
      if (!ms.length) return say("DRAG HERE TO HAVE " + sn + " MOVE " + [px, py].filter(can).map((p) => p.label).join(" OR ") + ".");
      const off = ms.every(([, m]) => m[4] & 1);
      ms.forEach(([p]) => send("w_map", sel.t, inst, p.id, layer, src, 3, off ? 1 : 0));
      say(sn + " TO " + ms.map(([p]) => p.label).join(" AND ") + (off ? " IS ON AGAIN." : " IS SWITCHED OFF."));
    } });
}
function mapTurn(dv, p, x, y, w, h, nm, delta) {        // a knob or a number, while a source is being mapped
  if (!mapCan(dv, p)) {
    const why = p.kind !== 0 && mapping.layer !== ML_MAC ? "Only a macro takes a value that moves in steps" : mapping.layer === ML_MAC ? "A macro reaches any smooth value of the track but its sequencer's"
      : mapping.layer === ML_MOD ? (dv >= DV_MOD1 ? "A modulator is moved only by one above it" : "A modulator reaches this track's own values, not the returns' or the sequencer's") : LAYN[mapping.layer].toLowerCase() + " reaches this track's own values, not the returns' or the sequencer's";
    return hit(x, y, w, h, { tip: nm + " " + p.text + ". " + why + ". Escape ends mapping", click: () => say(why.toUpperCase() + ".") });
  }
  return mapHit(x, y, w, h, instOf(sel.t, dv), p.id, nm, delta || ((d) => (d.dx - d.dy) / 110));
}
// A mapped value's reach, as its knob draws it: a band outside the knob from lo to hi, and a white mark where the
// value stands now. The band shown is the layer being mapped, or the open strip's, or the macros' when they are open.
function bandOf(dv, p) {
  if (!model || !S || p.kind !== 0 || !mapsOf().length) return null;
  const isKit = tr(sel.t).type === 2, inst = instOf(sel.t, dv), side = ui.side === "mod" ? ML_MOD : ui.side === "rnd" ? ML_RND : ui.side === "exp" ? ML_EXP : -1;
  const order = mapping ? [mapping.layer] : [side, tr(sel.t).type !== 4 && ui.mac && macReach(dv) ? ML_MAC : -1];
  for (const layer of order) {
    const m = layer < 0 ? null : layer === ML_MOD ? mapFor(inst, p.id, layer, mapping ? mapping.src : modSel()) || (mapping ? null : mapFor(inst, p.id, layer)) : mapFor(inst, p.id, layer);
    if (!m) continue;
    const off = m[4] & 1, bi = biOf(m), a = m[5], mine = !!mapping && mapping.src === m[3], hue = srcHue(layer, m[3]), c = off ? DIM : mapping && !mine ? fade(hue, 0.5) : hue;
    if (layer === ML_MAC) return { lo: Math.min(m[5], m[6]), hi: Math.max(m[5], m[6]), c, now: null, mine, words: pc(m[6] - m[5]) };
    const v = p.v;
    return { lo: bi ? v - Math.abs(a) : Math.min(v, v + a), hi: bi ? v + Math.abs(a) : Math.max(v, v + a), c, now: off ? null : clamp(v + a * srcNow(layer, m[3], bi)), mine, words: (bi ? "+-" : "") + (bi ? pc(Math.abs(a)).slice(1) : pc(a)) };
  }
  return null;
}
function band(x, y, n, md) {                            // round a knob of n dots at x, y
  const r = (n - 1) / 2, big = n >= 25, out = r + 0.6, m0 = out + 1, m1 = out + (big ? 3.3 : 2.3), pad = big ? 4 : 3, lo = clamp(md.lo) - 0.03, hi = clamp(md.hi) + 0.03;
  for (let py = -pad; py < n + pad; py++) for (let px = -pad; px < n + pad; px++) {
    const dx = px - r, dy = py - r, d = Math.hypot(dx, dy);
    if (d < m0 || d > m1) continue;
    const deg = Math.atan2(dx, -dy) * 180 / Math.PI, f = (deg + 135) / 270;
    if (Math.abs(deg) <= 140 && f >= lo && f <= hi) rect(x + px, y + py, 1, 1, md.c);
  }
  if (md.now !== null && md.now !== undefined) { const c = (-135 + 270 * md.now) * Math.PI / 180; for (let k = m0; k <= m1 + 0.3; k += 0.5) rect(x + Math.round(r + k * Math.sin(c)), y + Math.round(r - k * Math.cos(c)), 1, 1, INK); }
}
// a tab's picture, nine dots square: a die, a press, a knob
const TABI = {
  rnd: [".#######.", "#.......#", "#.#...#.#", "#.......#", "#...#...#", "#.......#", "#.#...#.#", "#.......#", ".#######."],
  exp: ["....#....", "....#....", "....#....", ".#..#..#.", "..#.#.#..", "...###...", "....#....", ".........", "#########"],
  mac: ["..#####..", ".#.....#.", "#.....#.#", "#....#..#", "#...#...#", "#.......#", "#.......#", ".#.....#.", "..#####.."],
  lay: ["....#....", "..#####..", "#########", "..#####..", "#...#...#", ".##...##.", "#..###..#", ".##...##.", "...###..."],      // layers: a sheet with two more under it
  mod: [".........", ".##......", "#..#.....", "#..#.....", "#...#...#", ".....#..#", ".....#..#", "......##.", "........."],      // modulators: a wave
};
function sideTab(x, y, key, hue, on, live, tip, click) {
  const over = hit(x, y, SBW - 4, 19, { tip, click });
  fillr(x, y, SBW - 4, 19, on ? hue : OFF);
  if (over) box(x, y, SBW - 4, 19, INK);
  TABI[key].forEach((row, r) => { for (let i = 0; i < 9; i++) if (row[i] === "#") rect(x + 2 + i, y + 5 + r, 1, 1, on ? PAPER : hue); });
  if (!on && live) rect(x + 10, y + 1, 2, 2, INK);      // put away, it still works: a dot says so
}
// At an instrument's right edge: a tab for each extra it comes with, one open at a time. glue: gluedPanel's.
function sideBar(x, y, h, inst, glue) {
  gluedPanel(x, y, SBW, h, GREY, glue);
  [["rnd", ML_RND, SRCC[0], "The randomizer", "Four random sources, each given a new number by every note; map one to a knob and that value lands somewhere new each time. It can also throw how hard a note is struck, and how late it sounds", "THE RANDOMIZER"],
   ["exp", ML_EXP, SRCC[2], "The expression mapper", "What the hand does to a note, mapped to this track's knobs: how hard it is struck, the pitch wheel, the mod wheel, aftertouch", "THE EXPRESSION MAPPER"],
   ["mod", ML_MOD, MOC[1], "The modulators", "Eight slots of LFOs, random lines and envelopes, each a number that moves by itself; map one to any knob of the track for how far it moves it", "THE MODULATORS"]].forEach(([key, layer, hue, name, what, loud], i) => {
    const on = ui.side === key, live = mapsOf().some((m) => (layer === ML_MOD || m[0] === inst) && m[2] === layer && !(m[4] & 1));
    sideTab(x + 2, y + 2 + i * 22, key, hue, on, live, name + ". " + what + (on ? ". Click to put it away" + (live ? ": what it does goes on" : "") : live ? ". Put away, and working. Click to open it" : ". Click to open it"), () => {
      if (mapping && mapping.layer !== ML_MAC) mapping = null;
      ui.side = on ? "" : key; keep();
      say(on ? loud + (key === "mod" ? " ARE PUT AWAY" + (live ? ": WHAT THEY DO GOES ON." : ".") : " IS PUT AWAY" + (live ? ": WHAT IT DOES GOES ON." : ".")) : key === "mod" ? modWords() : loud + " IS OPEN.");
    });
  });
}
function noteCell(inst, param, x, y, w) {               // how hard a note is struck, or how late it sounds: a line with the note as played in its middle, and how far a source throws it
  const vel = param === MP_VEL, nm = vel ? "VELOCITY" : "TIMING", m = mapFor(inst, param, ML_RND), on = !!mapping && mapping.layer === ML_RND, mine = on && m && m[3] === mapping.src;
  const off = m && (m[4] & 1), bi = m && (m[4] & 2), a = m ? m[5] : 0, hue = m ? (off ? DIM : SRCC[m[3]]) : GREY, px = (v) => x + Math.round(clamp(v) * (w - 1));
  const far = (q) => (q < 0 ? "-" : "+") + (vel ? Math.round(Math.abs(q) * 100) + " %" : Math.round(Math.abs(q) * LATE_MS) + " MS");
  const what = vel ? ". A random source makes each note harder or softer than it was played, up to twice as hard" : ". A random source makes each note of a clip sound late, up to " + LATE_MS + " milliseconds. A note is never early: one thrown that way lands on time, and a pad struck by hand sounds at once";
  const over = on ? mapHit(x - 2, y - 2, w + 4, 33, inst, param, nm, (d) => d.dx / ((w - 1) / 2), far, what)
    : hit(x - 2, y - 2, w + 4, 33, { tip: nm + (m ? ": RND " + (m[3] + 1) + " throws it " + far(a) + (off ? ", switched off" : "") : vel ? ": as played" : ": on the grid") + what + ". Press a source's MAP, then drag here" });
  text(x, y, nm, mine ? hue : over && on ? INK : DIM);
  rect(x, y + 12, w, 3, WELL);
  if (m) { const lo = bi ? 0.5 - Math.abs(a) / 2 : Math.min(0.5, 0.5 + a / 2), hi = bi ? 0.5 + Math.abs(a) / 2 : Math.max(0.5, 0.5 + a / 2); rect(px(lo), y + 11, px(hi) - px(lo) + 1, 5, hue); }
  rect(px(0.5), y + 9, 1, 9, INK);
  if (m && !off) rect(px(0.5 + a * srcNow(ML_RND, m[3], bi) / 2) - 1, y + 9, 3, 9, INK);
  text(x, y + 21, !m ? (vel ? "AS PLAYED" : "ON THE GRID") : (bi ? "+-" + far(a).slice(1) : far(a)), m ? hue : GREY);
  if (m && !mine) { const s = "RND " + (m[3] + 1); text(x + w - tw(s), y + 21, s, hue); }
}
function rndStrip(x, y, h, inst, glue) {                // the randomizer, glued to the bar
  const on = !!mapping && mapping.layer === ML_RND, by = y + DH + 4, rp = clamp(Math.floor((h - DH - 8) / 4), 26, 31);
  gluedPanel(x, y, RNW, h, on ? SRCC[mapping.src] : GREY, glue);
  hit(x + 1, y + 1, RNW - 2, h - 2, { tip: "The randomizer. Each of its four sources is given a new number by every note this track plays. Press a source's MAP, then drag a knob of this track's devices for how far that source moves it; click the knob to switch that off and on; Escape ends. UNI moves a value one way from where its knob stands, BI both ways about it" });
  text(x + 6, y + 3, "RANDOM", INK);
  for (let i = 0; i < 4; i++) {
    const ry = by + i * rp, c = SRCC[i], n = mapsOf().filter((m) => m[2] === ML_RND && m[3] === i).length, me = on && mapping.src === i, bi = srcBi(inst, i);
    text(x + 8, ry, "RND " + (i + 1), c);
    if (n) text(x + RNC - 8 - tw(String(n)), ry, n, DIM);
    button(x + 8, ry + 9, 34, 13, "MAP", me, { tip: "Random source " + (i + 1) + ", which " + (n ? "moves " + n + (n > 1 ? " values" : " value") : "moves nothing yet") + (me ? ". Being mapped: click to end, or press Escape" : ". Click to map it: then drag a knob on this track"), click: () => mapSrc(ML_RND, i) }, c);
    button(x + 45, ry + 9, 31, 13, bi ? "BI" : "UNI", false, { tip: "Random source " + (i + 1) + (bi ? " reaches both ways about where a knob stands. Click for one way" : " reaches one way from where a knob stands. Click for both ways"),
      click: () => { biWant.set(inst + ":" + i, !bi); for (const d of new Set([inst, ...mapsOf().filter((m) => m[2] === ML_RND && m[3] === i).map((m) => m[0])])) send("w_map", sel.t, d, 0, ML_RND, i, 5, bi ? 0 : 1); say("RND " + (i + 1) + (bi ? " REACHES ONE WAY FROM WHERE A KNOB STANDS." : " REACHES BOTH WAYS ABOUT WHERE A KNOB STANDS.")); } }, bi ? INK : DIM);
    rect(x + 8, ry + 23, 68, rp >= 28 ? 3 : 2, WELL); rect(x + 8, ry + 23, Math.round(clamp(srcNow(ML_RND, i, false)) * 68), rp >= 28 ? 3 : 2, c);      // the number its newest note gave it
  }
  const x1 = x + RNC + 4;
  rect(x1 - 5, by, 1, 4 * rp - 6, GREY);
  text(x1, by, "EACH NOTE", INK);
  noteCell(inst, MP_VEL, x1, by + 14, RNW - RNC - 12); noteCell(inst, MP_TIME, x1, by + 52, RNW - RNC - 12);
}
function expStrip(x, y, h, inst, glue) {                // the expression mapper: each source mapped as a random one is
  const on = !!mapping && mapping.layer === ML_EXP, by = y + DH + 4, rp = clamp(Math.floor((h - DH - 8) / 4), 26, 31), w = EXW - 16, bh = rp >= 30 ? 5 : 3;
  gluedPanel(x, y, EXW, h, on ? SRCC[mapping.src] : GREY, glue);
  hit(x + 1, y + 1, EXW - 2, h - 2, { tip: "The expression mapper. What the hand does to a note of this track: how hard it is struck, the pitch wheel, the mod wheel and aftertouch. Press a source's MAP, then drag a knob of this track's devices for how far that source moves it; click the knob to switch that off and on; Escape ends. The pitch wheel moves a value both ways about where its knob stands" });
  text(x + 6, y + 3, "EXPRESSION", INK);
  for (let i = 0; i < 4; i++) {
    const ry = by + i * rp, c = SRCC[i], n = mapsOf().filter((m) => m[2] === ML_EXP && m[3] === i).length, me = on && mapping.src === i, bi = i === 1;
    const s = clamp(srcNow(ML_EXP, i, false)), at = Math.round(s * (w - 1)), rd = bi ? pc(2 * s - 1) : Math.round(s * 100) + " %", low = XSN[i].toLowerCase();
    text(x + 8, ry, XSN[i], c);
    if (n) text(x + EXW - 8 - tw(String(n)), ry, n, DIM);
    button(x + 8, ry + 9, 34, 13, "MAP", me, { tip: "The " + low + ", which " + (n ? "moves " + n + (n > 1 ? " values" : " value") : "moves nothing yet") + (me ? ". Being mapped: click to end, or press Escape" : ". Click to map it: then drag a knob on this track"), click: () => mapSrc(ML_EXP, i) }, c);
    text(x + EXW - 8 - tw(rd), ry + 12, rd, DIM);
    const over = hit(x + 6, ry + 22, w + 4, bh + 2, i === 0 ? { tip: "How hard this track's newest note was struck: " + rd }
      : { tip: "The " + low + ", " + rd + ". Drag to move it by hand, as a keyboard's would" + (bi ? "; let go and it springs back to the middle" : ""), start: () => s,
          drag: (d, v0) => send("w_expr", sel.t, i, clamp(v0 + d.dx / (w - 1))), end: () => { if (bi) send("w_expr", sel.t, i, 0.5); } });
    rect(x + 8, ry + 23, w, bh, WELL);
    if (bi) { const mid = (w - 1) >> 1; rect(x + 8 + Math.min(mid, at), ry + 23, Math.abs(at - mid) + 1, bh, fade(c, 0.55)); } else rect(x + 8, ry + 23, at + 1, bh, fade(c, 0.55));
    rect(x + 8 + at - (over && i ? 1 : 0), ry + 22, over && i ? 3 : 1, bh + 2, over && i ? INK : c);
  }
}
// ---------------------------------------------------------------- the modulators (docs/DEVICES-PLAN.md 1.2, 3)
// The side bar's fourth tab, on every instrument (pictures 09, 10 and 12): the track's eight slots down the left,
// and the chosen one's panel beside them: its picture, its kind's shapes, its knobs, its MAP and what it reaches.
// A modulator is one number for the track that moves by itself; a value mapped to it is what its knob says plus the
// mapping's depth times that number. MAP works as the randomizer's: drag any knob of the track for the depth.
const NMOD = 8, DV_MOD1 = 23, MDW = 240, MOK = ["", "LFO", "RANDOM", "ENVELOPE"], MOSH = ["", "LFO", "RND", "ENV"], MOC = ["", "#5ed46c", "#f25fa7", "#f2c230"];
const MOPOL = [0, 9, 8, 10];                            // each kind's POLARITY, by id
const modDev = (i, t = sel.t) => model && model.tracks[t] ? find(model.tracks[t].devices, "mod", i) : null;
const modKind = (i, t = sel.t) => { const d = modDev(i, t), y = d && CAT ? CAT.byType.get(d.type) : null; return y ? y.kind : 0; };
const modN = (t = sel.t) => { let n = 0; while (n < NMOD && modDev(n, t)) n++; return n; };
const modName = (i, t = sel.t) => (MOK[modKind(i, t)] || "SLOT") + " " + (i + 1);
const modOn = (i) => { const d = modDev(i); return !!d && d.on !== 0 && d.on !== false; };
const modUp = (i) => { const p = modp[i] && modp[i].get(MOPOL[modKind(i)]); return !!p && val(p) === 1; };
const modView = (i) => { const m = S && S.mv; return m && m.length >= 32 ? m.subarray(i * 4, i * 4 + 4) : null; };
const modOut = (i) => { const v = modView(i); return v ? v[0] / 127.5 - 1 : 0; };
const modSel = () => Math.max(0, Math.min(Math.max(0, modN() - 1), ui.modSel | 0));
const modHist = new Map();                              // RANDOM's line as it was, a few seconds of it, for its picture
const modWords = () => { const n = modN(); return "THE MODULATORS ARE OPEN: " + (n ? n + " OF 8" + (n ? ", " + modName(modSel()) + " CHOSEN." : ".") : "NONE YET. CLICK A + TO ADD ONE."); };
function modAdd(kind) {
  const n = modN();
  if (n >= NMOD) return say("A TRACK HOLDS EIGHT MODULATORS, WHICH IS ALL IT HOLDS.");
  send("w_mod", sel.t, 1, -1, kind); ui.modSel = n; keep();
  say(MOK[kind] + " " + (n + 1) + " ADDED. PRESS ITS MAP, THEN DRAG A KNOB OF THE TRACK.");
}
const modAddMenu = (x, y) => openMenu(x, y, "ADD A MODULATOR", [1, 2, 3].map((k) => ({ label: MOK[k], tip: ["", "A wave: sine, triangle, saw, ramp, square, sample and hold or smooth, free in Hz or on the clock", "A line that moves by chance: stepped, gliding, drifting, or a new value each note", "Run by the track's notes: ADSR, AHR or ADHSR, each note, after silence, or again and again"][k], pick: () => modAdd(k) })));
function modFollow(from, to) {                          // a modulator moved while one is being mapped: the mapping goes on with the same one
  if (!mapping || mapping.layer !== ML_MOD) return;
  if (mapping.src === from) mapping.src = to;
  else if (mapping.src === to) mapping.src = from;
}
function modSlotMenu(i, x, y) {                         // a slot's right-click list
  const n = modN(), nm = modName(i), on = modOn(i), t = sel.t;
  openMenu(x, y, nm, [
    { label: "MAP", tip: "Map " + nm + ": then drag any knob of the track for how far it moves it", pick: () => { ui.modSel = i; mapSrc(ML_MOD, i); } },
    { label: on ? "SWITCH OFF" : "SWITCH ON", tip: on ? "It is kept, with what follows it, and gives nothing" : "It moves what follows it again", pick: () => { send("w_mod", t, 3, i, on ? 0 : 1); say(nm + (on ? " IS SWITCHED OFF: WHAT FOLLOWS IT STANDS STILL." : " IS ON AGAIN.")); } },
    ...[1, 2, 3].filter((k) => k !== modKind(i)).map((k) => ({ label: "REPLACE WITH " + MOK[k], tip: "A new " + MOK[k] + " in this slot. What followed " + nm + " lets go", pick: () => { send("w_mod", t, 0, i, k); say(nm + " REPLACED WITH " + MOK[k] + ". WHAT FOLLOWED IT LET GO."); } })),
    ...(i > 0 ? [{ label: "MOVE UP", tip: "One slot up. What it moves goes with it; one above it can no longer move it", pick: () => { send("w_mod", t, 2, i, i - 1); ui.modSel = i - 1; modFollow(i, i - 1); say(nm + " MOVED UP TO SLOT " + i + "."); } }] : []),
    ...(i < n - 1 ? [{ label: "MOVE DOWN", tip: "One slot down. What it moves goes with it", pick: () => { send("w_mod", t, 2, i, i + 1); ui.modSel = i + 1; modFollow(i, i + 1); say(nm + " MOVED DOWN TO SLOT " + (i + 2) + "."); } }] : []),
    { label: "REMOVE", tip: "Taken out, with what follows it. Undo brings both back", pick: () => { if (mapping && mapping.layer === ML_MOD) mapping = null; send("w_mod", t, 0, i, 0); if ((ui.modSel | 0) >= i && (ui.modSel | 0) > 0) ui.modSel = (ui.modSel | 0) - 1; keep(); say(nm + " REMOVED, WITH WHAT FOLLOWED IT."); } },
  ]);
}
// a knob's right-click: MAP TO MACRO, which lists the track's macros (7.4), and MODULATE WITH .. the track's modulators
function macroMenu(dv, p, pt) {
  const inst = instOf(sel.t, dv), nm = p.label, n = nmacOf(), held = mapsOf().find((m) => m[0] === inst && m[1] === p.id && m[2] === ML_MAC);
  openMenu(pt.x, pt.y, "MAP " + fitw(nm, 80) + " TO", Array.from({ length: n }, (_, i) => {
    const mine = held && held[3] === i, mn = macName(i), far = p.v < 0.5 ? 1 - p.v : -p.v;
    return { label: mn, on: mine, tip: mine ? mn + " holds " + nm + ". Click to let it go" : held ? nm + " follows " + macName(held[3]) + ". Click to give it to " + mn + " instead" : mn + " moves " + nm + " from where it stands to the far end of its range: map " + mn + " and drag the knob for another reach",
      pick: () => { if (mine) { send("w_map", sel.t, inst, p.id, ML_MAC, i, 4, 0); return say(nm + " NO LONGER FOLLOWS " + mn + "."); }
        send("w_map", sel.t, inst, p.id, ML_MAC, i, 0, far); if (!ui.mac) { ui.mac = true; keep(); } say(mn + " MOVES " + nm + " FROM WHERE IT STOOD."); } };
  }));
}
function modWithMenu(dv, p, pt) {
  const n = modN(), inst = instOf(sel.t, dv), nm = p.label, T = model.tracks[sel.t];
  const cap = p.kind !== 0 ? 0 : dv >= DV_MOD1 ? Math.min(n, dv - DV_MOD1) : n, reach = dv !== 1 && !(dv >= 6 && dv <= 9) && dv !== 16 && dv !== 17 && !(dv === 2 && T.type === 3);
  const mac = !!inst && T.type !== 4 && macReach(dv) ? [{ label: "MAP TO MACRO", tip: "The track's macros: one of them holds " + nm + " and moves it", pick: () => setTimeout(() => macroMenu(dv, p, pt), 0) }] : [];
  if (!inst || (!reach && !mac.length)) return;
  if (!reach || p.kind !== 0) return mac.length ? openMenu(pt.x, pt.y, fitw(nm, 80), mac) : undefined;
  const items = Array.from({ length: cap }, (_, i) => {
    const m = mapFor(inst, p.id, ML_MOD, i), sn = modName(i);
    return { label: sn + (m ? "  " + pc(m[5]) : ""), on: !!m, tip: m ? sn + " moves " + nm + " " + pc(m[5]) + ". Click to take that away" : "Have " + sn + " move " + nm + " by half its turn: drag the knob while " + sn + " is mapped for another depth",
      pick: () => { send("w_map", sel.t, inst, p.id, ML_MOD, i, m ? 4 : 0, m ? 0 : 0.5); say(m ? nm + " NO LONGER FOLLOWS " + sn + "." : sn + " MOVES " + nm + " +50 %."); } };
  });
  if (!items.length) items.push({ label: "OPEN THE MODULATORS", tip: "This track has no modulator yet: the side bar's fourth tab holds them", pick: () => { ui.side = "mod"; keep(); say(modWords()); } });
  openMenu(pt.x, pt.y, "MODULATE " + fitw(nm, 80) + " WITH", [...mac, ...items]);
}
// LFO: one cycle of its wave as SHAPE and BEND make it, the dot where it is now
function lfoAt(shape, bend, p) {
  if (shape !== 4 && bend) p = Math.pow(p, Math.pow(4, -bend));
  const SH = [0.7, -0.4, 0.2, -0.9, 0.5, -0.1, 0.85, -0.6];
  switch (shape) {
    case 1: return p < 0.5 ? 4 * p - 1 : 3 - 4 * p;
    case 2: return 1 - 2 * p;
    case 3: return 2 * p - 1;
    case 4: return p < 0.5 + 0.45 * bend ? 1 : -1;
    case 5: return SH[Math.min(7, Math.floor(p * 4))];
    case 6: { const k = Math.min(3, Math.floor(p * 4)), f = p * 4 - k; return SH[k] + (SH[k + 1] - SH[k]) * (1 - Math.cos(Math.PI * f)) / 2; }
    default: return Math.sin(2 * Math.PI * p);
  }
}
function modPic(x, y, w, h, i, dv, c) {
  const k = modKind(i), M = modp[i], P = (id) => M.get(id), v = modView(i), on = modOn(i), ink = on ? c : GREY;
  well(x, y, w, h, on ? c : GREY);
  const ix = x + 2, iy = y + 2, iw = w - 4, ih = h - 4, ym = (u) => iy + Math.round((1 - (u + 1) / 2) * (ih - 1));
  if (k === 1) {                                        // LFO
    const shape = val(P(0)), bend = P(6) ? P(6).v * 2 - 1 : 0, ph = P(4) ? P(4).v : 0, dep = P(5) ? P(5).v : 1, up = modUp(i);
    const at = (u) => { const s0 = lfoAt(shape, bend, (u + ph) % 1); return up ? (s0 + 1) * dep - 1 : s0 * dep; };      // as drawn: UP ONLY stands on the floor
    let py = null;
    for (let u = 0; u < iw; u++) { const yy = ym(at(u / iw)); if (py !== null) rect(ix + u, Math.min(py, yy), 1, Math.abs(py - yy) + 1, ink); py = yy; }
    if (v && on) { const px = ix + Math.round((v[2] / 255) * (iw - 1)), py2 = ym(up ? modOut(i) * 2 - 1 : modOut(i)); rect(px - 1, py2 - 1, 3, 3, INK); }
  } else if (k === 2) {                                 // RANDOM: what it made, scrolling
    const key = sel.t + ":" + i, H = modHist.get(key) || Object.assign([], { at: performance.now() }), tn = performance.now();
    const k2 = Math.min(iw, Math.floor((tn - H.at) / 25));        // one point each 25 ms, however often the page is drawn
    if (k2 > 0) { H.at += k2 * 25; for (let j = 0; j < k2; j++) H.push(modOut(i)); if (H.length > iw) H.splice(0, H.length - iw); }
    if (tn - H.at > 1000) H.at = tn;
    modHist.set(key, H);
    const up = modUp(i);
    let py = null;
    H.forEach((u, j) => { const yy = ym(up ? u * 2 - 1 : u), xx = ix + iw - H.length + j; rect(xx, py === null ? yy : Math.min(py, yy), 1, py === null ? 1 : Math.abs(py - yy) + 1, ink); py = yy; });
    if (H.length) rect(ix + iw - 2, py - 1, 3, 3, INK);
  } else if (k === 3) {                                 // ENVELOPE: its corners, the dot where it is
    const type = val(P(0)), sp = (id) => 0.12 + 0.88 * (P(id) ? P(id).v : 0), su = P(4) ? P(4).v : 0.5, held = P(3) && P(3).v >= 0.999;
    const segs = [["A", 1, 1], ...(type !== 1 ? [["D", 2, su]] : []), ...(type !== 0 && !(type === 2 && held) ? [["H", 3, type === 1 ? 1 : su]] : []), ...(type !== 1 && (type === 0 || held) ? [["S", -1, su]] : []), ["R", 5, 0]];
    const tot = segs.reduce((a, [, id]) => a + (id < 0 ? 0.6 : sp(id)), 0), pts = [[0, 0]];
    let ax = 0;
    segs.forEach(([, id, lvl]) => { ax += (id < 0 ? 0.6 : sp(id)) / tot; pts.push([ax, lvl]); });
    const lvAt = (u) => { for (let j = 1; j < pts.length; j++) if (u <= pts[j][0]) { const [x0, y0] = pts[j - 1], [x1, y1] = pts[j]; return y0 + (y1 - y0) * ((u - x0) / Math.max(1e-6, x1 - x0)); } return 0; };
    area(ix, iy, iw, ih, lvAt, ink);
    const corner = (j) => [ix + Math.round(pts[j][0] * (iw - 1)), iy + Math.round((1 - pts[j][1]) * (ih - 1))];
    segs.forEach(([nm, id], j) => {                     // a corner to drag: across for its time; the decay's up and down for the sustain
      if (id < 0) return;
      const [cx, cy] = corner(j + 1), p = P(id), ps = P(4);
      if (!p) return;
      const over = !mapping && hit(cx - 3, cy - 3, 7, 7, { tip: p.label + " " + p.text + (nm === "D" && type !== 1 ? ", sustain " + (ps ? ps.text : "") + ". Drag across for the decay, up and down for the sustain" : ". Drag across to change it"),
        start: () => [p.v, ps ? ps.v : 0], drag: (d, v0) => { setPar(dv, p, v0[0] + d.dx / 80); if (nm === "D" && ps && type !== 1) setPar(dv, ps, v0[1] - d.dy / (ih - 1)); } });
      box(cx - 2, cy - 2, 5, 5, over ? INK : ink);
    });
    if (v && on && v[1]) {                              // the dot: along its stage by its level
      const lvl = v[3] / 255, st = v[1], seg = st === 1 ? "A" : st === 2 ? "D" : st === 3 ? "H" : st === 4 ? "S" : "R", j = segs.findIndex(([nm]) => nm === seg) + 1;
      if (j > 0) {
        const [x0, y0] = pts[j - 1], [x1, y1] = pts[j], f = st === 3 || st === 4 ? 0.5 : Math.abs(y1 - y0) > 1e-4 ? clamp((lvl - y0) / (y1 - y0)) : 0.5;
        rect(ix + Math.round((x0 + (x1 - x0) * f) * (iw - 1)) - 1, iy + Math.round((1 - lvl) * (ih - 1)) - 1, 3, 3, INK);
      }
    }
  }
  if (!on) text(x + w - 4 - tw("OFF"), y + 3, "OFF", DIM);
}
function modStrip(x, y, h, glue) {                      // glued to the bar: the slots, and the chosen one
  const t = sel.t, n = modN(), i = modSel(), k = n ? modKind(i) : 0, c = MOC[k] || DIM, dv = DV_MOD1 + i, M = modp[i], P = (id) => M.get(id);
  const on = !!mapping && mapping.layer === ML_MOD, by = y + DH + 4;
  gluedPanel(x, y, MDW, h, on ? srcHue(ML_MOD, mapping.src) : GREY, glue);
  hit(x + 1, y + 1, MDW - 2, h - 2, { tip: "The modulators. Each is a number that moves by itself: an LFO's wave, a random line, an envelope the track's notes run. Click a + to add one; click one to show it; right-click one for its list. Press its MAP, then drag any knob of the track (the instrument, its pads, the effects, the MIDI effects, the mix, a modulator below it) for how far it moves it; Escape ends. Right-click any knob to MODULATE it WITH one" });
  text(x + 6, y + 3, "MODULATORS", INK);
  const lx = x + 5, lw = 64;
  for (let j = 0; j < NMOD; j++) {
    const ly = by + j * 12, kj = j < n ? modKind(j) : 0, cj = MOC[kj] || DIM, me = j === i && n > 0, onj = j < n && modOn(j);
    if (j < n) {
      const over = hit(lx, ly, lw, 11, { tip: modName(j) + (onj ? "" : ", switched off") + (me ? ", shown. Right-click for its list: MAP, SWITCH OFF, REPLACE, MOVE, REMOVE" : ". Click to show it; right-click for its list"),
        click: () => { ui.modSel = j; keep(); say(modName(j) + (onj ? "." : ", SWITCHED OFF.") + " IT MOVES " + mapRows(ML_MOD, j).length + "."); }, menu: (pt) => modSlotMenu(j, pt.x, pt.y) });
      fillr(lx, ly, lw, 11, me ? (onj ? cj : GREY) : OFF);
      if (over) box(lx, ly, lw, 11, INK);
      text(lx + 4, ly + 2, (j + 1) + " " + MOSH[kj], me ? PAPER : onj ? cj : GREY);
      const mc = mapRows(ML_MOD, j).length;
      if (mc) text(lx + lw - 4 - tw(String(mc)), ly + 2, String(mc), me ? PAPER : DIM);
    } else {
      const over = hit(lx, ly, lw, 11, { tip: j === n ? "Slot " + (j + 1) + ", empty. Click to add an LFO, a random line or an envelope" : "Slot " + (j + 1) + ", empty. Click to add a modulator: it goes into slot " + (n + 1), click: () => modAddMenu(mouse.x, mouse.y) });
      fillr(lx, ly, lw, 11, over ? OFF : PANEL);
      text(lx + 4, ly + 2, (j + 1) + " +", over ? INK : GREY);
    }
  }
  const rx = x + lw + 10, rw = MDW - lw - 16;
  if (!n) { ["NO MODULATOR YET.", "CLICK A + TO ADD", "AN LFO, A RANDOM", "LINE OR AN", "ENVELOPE."].forEach((l, j) => text(rx, by + 4 + j * 10, l, DIM)); return; }
  text(rx, by, fitw((i + 1) + " " + MOK[k], rw - 40), c);
  button(rx + rw - 34, by - 2, 34, 11, "MAP", on && mapping.src === i, { tip: modName(i) + (on && mapping.src === i ? " is being mapped: drag any knob of the track for how far it moves it. Click to end, or press Escape" : ". Click to map it: then drag any knob of the track"), click: () => mapSrc(ML_MOD, i) }, c);
  modPic(rx, by + 11, rw, 30, i, dv, c);
  const cy = by + 44, ky = by + 58, ny = by + 93, cw4 = Math.floor(rw / 4);
  if (k === 1) {
    choice(rx, cy, rw, dv, P(0), ["SIN", "TRI", "SAW", "RMP", "SQR", "S&H", "SMO"]);
    const clock = val(P(1)) === 1;
    knobCell(dv, clock ? P(3) : P(2), rx, ky, "RATE", cw4); knobCell(dv, P(5), rx + cw4, ky, "DEPTH", cw4); knobCell(dv, P(4), rx + 2 * cw4, ky, "PHASE", cw4); knobCell(dv, P(8), rx + 3 * cw4, ky, "FADE", cw4);
    numCell(dv, P(1), rx, ny, cw4 - 2, "SYNC", c); numCell(dv, P(6), rx + cw4, ny, cw4 - 2, "BEND", c); numCell(dv, P(7), rx + 2 * cw4, ny, cw4 - 2, "RETRIG", c); numCell(dv, P(9), rx + 3 * cw4, ny, cw4 - 2, "POL", c);
  } else if (k === 2) {
    choice(rx, cy, rw, dv, P(0), ["STEP", "GLIDE", "DRIFT", "NOTE"]);
    const clock = val(P(1)) === 1;
    knobCell(dv, clock ? P(3) : P(2), rx, ky, "RATE", cw4, val(P(0)) === 3 ? "NOTE: a new value with each note" : ""); knobCell(dv, P(4), rx + cw4, ky, "SMOOTH", cw4); knobCell(dv, P(5), rx + 2 * cw4, ky, "DEPTH", cw4); knobCell(dv, P(6), rx + 3 * cw4, ky, "SPREAD", cw4);
    numCell(dv, P(1), rx, ny, cw4 - 2, "SYNC", c); numCell(dv, P(7), rx + cw4, ny, cw4 - 2, "SEED", c, "", "SEED: 0 a new run each time; 1 to 99 the same run each time Play starts"); numCell(dv, P(8), rx + 2 * cw4, ny, 2 * cw4 - 2, "POLARITY", c);
  } else if (k === 3) {
    const type = val(P(0)), ids = type === 0 ? [1, 2, 4, 5] : type === 1 ? [1, 3, 5] : [1, 2, 3, 4, 5], cw = Math.floor(rw / ids.length), L = { 1: "A", 2: "D", 3: "H", 4: "S", 5: "R" };
    choice(rx, cy, rw, dv, P(0), ["ADSR", "AHR", "ADHSR"]);
    ids.forEach((id, j) => knobCell(dv, P(id), rx + j * cw, ky, L[id], cw));
    const c5 = Math.floor(rw / 5);
    numCell(dv, P(7), rx, ny, c5 - 2, "DEPTH", c); numCell(dv, P(6), rx + c5, ny, c5 - 2, "CURVE", c); numCell(dv, P(8), rx + 2 * c5, ny, c5 - 2, "VEL", c); numCell(dv, P(9), rx + 3 * c5, ny, c5 - 2, "TRIG", c); numCell(dv, P(10), rx + 4 * c5, ny, c5 - 2, "POL", c);
  }
  // what it reaches, and how far: click one to switch it off and on, right-click to take it away
  const rows = mapRows(ML_MOD, i), ty = ny + 21, room = Math.max(1, Math.floor((y + h - 4 - ty) / 9));
  if (!rows.length) text(rx, ty, fitw("MOVES NOTHING YET: PRESS MAP", rw), DIM);
  rows.slice(0, room).forEach((row, j) => {
    const m = row.m, off = m[4] & 1, ry = ty + j * 9, amt = pc(m[5]), nm = row.where + " " + row.value;
    const over = hit(rx, ry - 1, rw, 9, { tip: modName(i) + " moves " + row.value + " of " + row.where + " " + amt + (off ? ", switched off" : "") + ". Click to switch it " + (off ? "on" : "off") + "; right-click to take it away",
      click: () => { send("w_map", t, m[0], m[1], ML_MOD, i, 3, off ? 1 : 0); say(modName(i) + " TO " + nm + (off ? " IS ON AGAIN." : " IS SWITCHED OFF.")); },
      menu: () => { send("w_map", t, m[0], m[1], ML_MOD, i, 4, 0); say(nm + " NO LONGER FOLLOWS " + modName(i) + "."); } });
    text(rx, ry, fitw(nm, rw - tw(amt) - 6), off ? GREY : over ? INK : DIM);
    text(rx + rw - tw(amt), ry, amt, off ? GREY : c);
  });
  if (rows.length > room) text(rx + rw - tw("+" + (rows.length - room)), ty - 10, "+" + (rows.length - room), DIM);
}
// A track's macros, at its instrument's left as in Live's rack (a kit's, and since devices group 4 every track's). The bar:
// the tab that opens them and, under it, two more and two fewer; a kit's has its pads' layers' tab as well.
const macWide = () => SBW - 1 + (ui.mac ? macW(nmacOf()) - 1 : 0);
function macBar(x, y, h, glue) {
  const t = sel.t, n = nmacOf(), open = !!ui.mac, live = mapsOf().some((m) => m[2] === ML_MAC && !(m[4] & 1)), isKit = tr(t).type === 2, own = isKit ? "kit" : "track";
  gluedPanel(x, y, SBW, h, GREY, glue);
  sideTab(x + 2, y + 2, "mac", MACC, open, live, "The " + own + "'s macros. A macro is one knob that moves any number of knobs of the " + own + ", each between a MIN and a MAX of its own: " + (isKit ? "a pad's, its routing's and sends, " : "the instrument's, ") + "an effect's, a MIDI effect's, a modulator's, the mix's. A knob a macro holds is the macro's to turn" + (open ? ". Click to put them away" + (live ? ": they go on working" : "") : live ? ". Put away, and working. Click to open them" : ". Click to open them"), () => {
    if (mapping && mapping.layer === ML_MAC) mapping = null;
    ui.mac = !open; keep();
    say(open ? "THE MACROS ARE PUT AWAY" + (live ? ": THEY GO ON WORKING." : ".") : "THE " + own.toUpperCase() + "'S MACROS ARE OPEN: " + n + " OF 16.");
  });
  if (isKit) macLayTab(x, y, t);
  if (!open) return;
  macCount(x, y, t, n);
}
function macLayTab(x, y, t) {                          // a kit's: its pads' layers
  const lopen = !!ui.lay, llive = kit.some((k) => k.lays > 1);
  sideTab(x + 2, y + 24, "lay", LAYC, lopen, llive, "The pads' layers. A pad holds up to eight sounds, samplers or drum synths, and its mode says how a hit is shared among them: STACK, VELOCITY, CYCLE, RANDOM or MORPH. Every pad starts with one" + (lopen ? ". Click to put the list away" + (llive ? ": the layers go on sounding" : "") : llive ? ". Put away, and sounding. Click to show the chosen pad's layers" : ". Click to show the chosen pad's layers, and add more"), () => {
    ui.lay = !lopen; keep();
    say(lopen ? "THE LAYERS ARE PUT AWAY" + (llive ? ": THEY GO ON SOUNDING." : ".") : "LAYERS SHOWN. " + layWords(t, curPad()));
  });
}
function macCount(x, y, t, n) {                         // two more macros, or two fewer
  const count = (to) => {
    if (to < 2) return say("A TRACK HAS AT LEAST TWO MACROS.");
    if (to > 16) return say("A TRACK HAS AT MOST SIXTEEN MACROS.");
    const lost = mapsOf().filter((m) => m[2] === ML_MAC && m[3] >= to).length;
    if (mapping && mapping.layer === ML_MAC && mapping.src >= to) mapping = null;
    send("w_macron", t, to);
    say(trackName(t) + " HAS " + to + " MACROS." + (lost ? " THE TWO TAKEN AWAY LET GO OF " + lost + (lost > 1 ? " VALUES." : " VALUE.") : ""));
  };
  button(x + 2, y + 46, SBW - 4, 11, "+", false, { tip: n < 16 ? "Two more macros: " + (n + 2) + " of 16" : "A track has at most sixteen macros", click: () => count(n + 2) }, n < 16 ? INK : DIM);
  button(x + 2, y + 59, SBW - 4, 11, "-", false, { tip: n > 2 ? "Two fewer macros: " + (n - 2) + " of 16. The two taken away let go of what they hold" : "A track has at least two macros", click: () => count(n - 2) }, n > 2 ? INK : DIM);
}
function macStrip(x, y, h, glue) {                      // two rows that fill the instrument's height: each macro a name to click for mapping, a knob and its value
  const t = sel.t, n = nmacOf(), T = model.tracks[t], MW = macW(n), cols = n >> 1, on = !!mapping && mapping.layer === ML_MAC, cnt = n + "/16";
  const top = y + DH + 3, ch = Math.floor((h - DH - 9) / 2), ph = 17, kn = ch >= ph + 41 ? 27 : ch >= ph + 33 ? 19 : 13;
  gluedPanel(x, y, MW, h, on ? MACC : GREY, glue);
  text(x + 6, y + 3, fitw(trackName(t) + " MACROS", MW - 16 - tw(cnt)), INK);      // the track's, by its name (7.4)
  text(x + MW - 6 - tw(cnt), y + 3, cnt, DIM);
  for (let i = 0; i < n; i++) {
    const cx = x + 6 + (i % cols) * MCW, cy = top + Math.floor(i / cols) * (ch + 3), w = MCW - 2, me = on && mapping.src === i, v = (T.mac || [])[i] || 0, name = macName(i);
    const reach = mapsOf().filter((m) => m[2] === ML_MAC && m[3] === i).length, sp = name.lastIndexOf(" "), lines = tw(name) <= w - 4 || sp < 0 ? [fitw(name, w - 2)] : [fitw(name.slice(0, sp), w - 2), fitw(name.slice(sp + 1), w - 2)];
    fillr(cx, cy, w, ch, PAPER);
    const naming = () => rename(t, cx, cy + 4, { save: "macro", raw: true, max: 12, def: (T.macn || [])[i] || "", what: "MACRO " + (i + 1), ask: (nm) => { send("w_macname", t, i, nm); say(nm ? "MACRO " + (i + 1) + " IS NOW " + nm + "." : "MACRO " + (i + 1) + " HAS ITS OWN NAME BACK."); } });
    const overN = hit(cx, cy, w, ph, { tip: name + (reach ? ", which holds " + reach + (reach > 1 ? " values" : " value") : ", which holds nothing yet") + (me ? ". Being mapped: drag a knob of the track for how far it moves it, click the knob to switch that off and on. Click here to end, or press Escape" : ". Click to map it: then drag any knob of " + (T.type === 2 ? "a pad, its routing, " : "the instrument, ") + "an effect, a MIDI effect, a modulator or the mix") + ". Right-click to name it",
      click: () => mapSrc(ML_MAC, i), menu: (p) => openMenu(p.x, p.y, name, [{ label: "RENAME", tip: "Give " + name + " a name of its own, of up to twelve letters. An empty name gives it its number back", pick: () => setTimeout(naming, 0) },
        { label: me ? "END MAPPING" : "MAP IT", pick: () => mapSrc(ML_MAC, i) },
        { label: "CLEAR", tip: reach ? name + " lets go of the " + reach + (reach > 1 ? " values" : " value") + " it holds, each back at its MIN" : name + " holds nothing", pick: () => { if (!reach) return say(name + " HOLDS NOTHING."); send("w_macclear", t, i); say(name + " LETS GO OF " + reach + (reach > 1 ? " VALUES." : " VALUE.")); } }]) });
    fillr(cx, cy, w, ph, me ? MACC : OFF);
    if (overN && !me) box(cx, cy, w, ph, INK);
    lines.forEach((wd, j) => text(cx + ((w - tw(wd)) >> 1), cy + (lines.length > 1 ? 1 : 5) + j * 8, wd, me ? PAPER : reach ? MACC : DIM));
    const pct = Math.round(v * 100) + " %", ky = cy + ph + Math.max(2, (ch - ph - 9 - kn) >> 1), kx = cx + ((w - kn) >> 1);
    let last = null;
    const over = hit(cx, cy + ph, w, ch - ph, { tip: name + " at " + pct + (reach ? ". Drag up or down to turn it: every value it holds moves between its MIN and its MAX" : ". It holds nothing yet: click its name, then drag a knob of the track"), start: () => v,
      drag: (d, v0) => { last = clamp(v0 + (d.dx - d.dy) / 110); send("w_macro", t, i, last); }, end: () => { if (last !== null) say(name + " AT " + Math.round(last * 100) + " %."); } });
    knob(kx, ky, v, reach ? MACC : over ? INK : DIM, kn);
    text(cx + ((w - tw(pct)) >> 1), cy + ch - 9, pct, reach ? INK : DIM);
  }
}
// ---- a pad's layers (docs/M0-AUDIT.md 82), between the rack and the chosen layer's device when their tab is open.
// Over the rows, the pad's mode: one button that opens the list of the five. A row is a layer: its number (lit as it
// sounds; pressed, the layer is heard alone), what it holds, a ring for a drum synth, what the mode makes of it, its
// level, its mute and its solo. Past the last, the row a sound is dropped on to add one. The value a mode has of its
// own (FADE, NO REPEAT, MORPH) stands at the right, and the box is that much wider only then.
const LYW = 184, LYOWN = 52, LAYDEF = [LAY_UNITY, 0, 1, 1, 0, 0, 0], LAY_AFTER_MS = 5000;       // (the seventh, how long after the hit it sounds in SEQUENCE, is a value of its own in the file: d.after)
const PMTIP = ["Stack: every layer sounds on every hit", "Velocity: a layer sounds for hits inside its own range of how hard; FADE crosses one into the next where two ranges meet", "Cycle: one layer a hit, each in its turn; the turn begins again when the transport starts",
  "Random: one layer a hit, drawn by the layers' chances; NO REPEAT never draws the same one twice running", "Morph: the MORPH knob moves through the layers in their order, crossing each into the next. It can be held by a macro, and locked on a step",
  "Sequence: every layer sounds, each as long after the hit as its own bar says, up to five seconds: one, then the next"];
let layRects = [], laySeen = { key: "", n: new Uint8Array(NLAY) };
const layLit = new Float64Array(NLAY), layHand = new Map();
const layFull = (d) => !!d && (d.type === 22 || !!d.path), layName = (d) => layFull(d) ? soundName(CAT, d.path) : "EMPTY";
const layVal = (d, which) => { const hd = d ? layHand.get(d.at + ":" + which) : undefined; return hd !== undefined ? hd : which === 6 ? (d && d.after) || 0 : d && d.lay && d.lay[which] !== undefined ? d.lay[which] : LAYDEF[which]; };
const layDb = (v) => { const r = (v * 1.25) * (v * 1.25), db = 20 * Math.log10(r); return r < 0.0001 ? "-INF" : (db < -0.05 ? "-" : "+") + Math.abs(db).toFixed(1); };
const layModeOf = (t, pad) => { const sp = model ? find(model.tracks[t].devices, "strip", pad) : null; return sp && sp.p && sp.p[5] !== undefined ? sp.p[5] | 0 : 0; };
function layWords(t, pad) {                             // a pad and its layers, said
  const L = laysOf(t, pad), n = L.length, k = kit[pad];
  return "PAD " + (pad + 1) + (k && !k.empty ? " " + padLabel(pad) : "") + ": " + (n === 1 ? (layFull(L[0]) ? "1 LAYER." : "EMPTY.") : n + " LAYERS, " + PMODE[layModeOf(t, pad)] + ".");
}
function laySet(t, pad, i, d, which, v) { if (d) layHand.set(d.at + ":" + which, v); send("w_layer", t, pad, which === 6 ? 11 : 3 + which, i, v); }
function layRemove(t, pad, i) {                         // a layer taken off its pad; the sound this page keeps for it goes too
  const L = laysOf(t, pad), d = L[i];
  if (!d && L.length === 1) return say("PAD " + (pad + 1) + " HOLDS NOTHING.");
  const was = layName(d), a = userSamples.get(t + ":" + pad), b = L[1] ? userSamples.get(t + ":" + L[1].at) : null;
  if (i > 0) dropSample(t, d.at);
  else {                                                // its first: the second comes into the pad's own place
    userSamples.delete(t + ":" + pad);
    if (L[1]) { userSamples.delete(t + ":" + L[1].at); if (b) userSamples.set(t + ":" + pad, { ...b, slot: pad }); }
    if (a || b) keepSamples();
  }
  send("w_layer", t, pad, 1, i);
  if (t === sel.t && pad === curPad()) layChoose(t, pad, Math.max(0, Math.min(curLay() > i ? curLay() - 1 : curLay(), L.length - 2)));
  say(L.length > 1 ? "LAYER " + (i + 1) + " " + was + " TAKEN OFF PAD " + (pad + 1) + ": " + (L.length - 1) + (L.length === 2 ? " LAYER IS LEFT." : " LAYERS ARE LEFT.") + " THIS CANNOT BE UNDONE." : "PAD " + (pad + 1) + " EMPTIED: " + was + " IS GONE FROM IT. THIS CANNOT BE UNDONE.");
}
function layWatch(t, pad) {                             // which layers the newest hits sounded: the engine counts each layer's (S.live 22 to 29)
  const L = S.live, key = t + ":" + pad, fresh = laySeen.key !== key;
  if (!L || L.length < 30) return;
  for (let i = 0; i < NLAY; i++) { const n = L[22 + i] & 255; if (!fresh && n !== laySeen.n[i]) layLit[i] = performance.now(); laySeen.n[i] = n; }
  if (fresh) { laySeen.key = key; layLit.fill(0); }
}
function layStrip(x, y, h, glue, t, pad) {              // returns its width
  const L = laysOf(t, pad), n = L.length, hollow = n === 1 && !layFull(L[0]), P = (i) => stripPar.get(i), mode = P(5) ? val(P(5)) : 0, own = !hollow && (mode === 1 || mode === 3 || mode === 4), w = LYW + (own ? LYOWN : 0);
  const gx = OX, x0 = x + 6, by = y + DH + 4, rp = clamp(Math.floor((h - DH - 34) / NLAY), 11, 13), ry0 = by + 16, cur = curLay(), c = LAYC, at = performance.now(), cnt = (hollow ? 0 : n) + "/" + NLAY;
  const cx = x0 + 82, live = L.map((d, i) => (layFull(d) && layVal(d, 4) < 0.5 ? i : -1)).filter((i) => i >= 0), solo = L.some((d) => layFull(d) && layVal(d, 5) > 0.5);
  const carrying = carry && drag && drag.moved && (carry.kind === "sample" || carry.kind === "drum synth" || (carry.tag === "PAD" && String(carry.kind).endsWith(" preset")));
  const mid = (bx, bw, ty, str, col) => text(bx + ((bw - tw(str)) >> 1), ty, str, col), LV = S.live && S.live.length >= 30 ? S.live : null;
  const title = fitw("PAD " + (pad + 1) + " > " + (hollow ? "EMPTY" : padLabel(pad)), w - 18 - tw(cnt));
  layWatch(t, pad);
  gluedPanel(x, y, w, h, GREY, glue);
  hit(x + 1, y + 1, w - 2, h - 2, { tip: "The layers of pad " + (pad + 1) + ". A pad holds up to eight sounds, each a drum sampler or a drum synth with a device of its own; the pad's routing, choke group and sends stay the pad's. The button over them is the pad's mode: how a hit is shared among its layers. Click a layer to show its device; press its number to hear it alone; drag its level (in STACK the bar is the level); M mutes it, S solos it, and a soloed layer sounds on every hit, whatever the mode. Drop a sound from the browser on a layer to put it there, or on any empty row for one more layer. Right-click a layer to take it away" });
  text(x0, y + 3, title, INK); text(x + w - 6 - tw(cnt), y + 3, cnt, DIM);
  layRects = [];
  // the mode: a list button
  const canMode = !!P(5), overM = hit(x0, by, 64, 12, { tip: canMode ? "Pad " + (pad + 1) + "'s mode is " + PMODE[mode] + ". " + PMTIP[mode] + ". Click to choose another" : "An empty pad has no mode yet: give it a sound first",
    click: () => { if (!canMode) return say("PAD " + (pad + 1) + " HOLDS NOTHING: GIVE IT A SOUND FIRST."); openMenu(gx + x0, by + 13, "PAD " + (pad + 1) + " MODE", PMODE.map((nm, i) => ({ label: nm, on: i === mode, tip: PMTIP[i], pick: () => { setPar(12, P(5), i / (PMODE.length - 1)); say("PAD " + (pad + 1) + ": " + nm + "."); } }))); } });
  fillr(x0, by, 64, 12, OFF); if (overM) box(x0, by, 64, 12, INK);
  text(x0 + 4, by + 2, PMODE[mode], canMode ? c : DIM);
  for (let j = 0; j < 3; j++) rect(x0 + 55 + j, by + 5 + j, 5 - 2 * j, 1, overM ? INK : DIM);
  text(x0 + 150 - tw("DB"), by + 2, "DB", DIM);
  // the value the mode has of its own
  const ox1 = x0 + 177;
  if (own && mode === 1) knobCell(12, P(7), ox1, by + 15, "FADE", 50, live.length < 2 ? "the pad has one layer to sound" : "", 13, "Fade: how far a layer crosses into the next where their ranges meet");
  if (own && mode === 4) knobCell(12, P(6), ox1, by + 15, "MORPH", 50, live.length < 2 ? "the pad has one layer to sound" : "", 13, "Morph: where among the pad's layers a hit sounds");
  if (own && mode === 3 && P(8)) {
    const on = val(P(8)) === 1;
    mid(ox1, 50, by + 15, "NO", DIM); mid(ox1, 50, by + 23, "REPEAT", DIM);
    button(ox1 + 10, by + 34, 30, 12, on ? "ON" : "OFF", on, { tip: "No repeat is " + (on ? "on: the same layer is never drawn twice running. Click to let it be" : "off: a layer can be drawn twice running. Click to keep that from happening"),
      click: () => { setPar(12, P(8), on ? 0 : 1); say("PAD " + (pad + 1) + ": NO REPEAT " + (on ? "OFF." : "ON.")); } }, c);
  }
  // what the mode makes of each layer now
  const tot = live.reduce((a, i) => a + layVal(L[i], 3), 0), next = mode === 2 && LV && !solo ? LV[21] | 0 : -1, morph = P(6) ? P(6).v : 0, share = L.map(() => 0);
  if (mode === 4 && live.length === 1) share[live[0]] = 1;
  if (mode === 4 && live.length > 1) { const pos = morph * (live.length - 1), i0 = Math.min(live.length - 2, Math.floor(pos)), fq = pos - i0; share[live[i0]] = 1 - fq; share[live[i0 + 1]] = fq; }
  let note = "";
  for (let i = 0; i < NLAY; i++) {
    const ry = ry0 + i * rp, d = L[i], isAdd = hollow ? i === 0 : i === n;
    if (i >= n || hollow) {
      const aim = carrying && mouse.x - OX >= x0 - 2 && mouse.x - OX < x0 + 174 && mouse.y >= ry - 2 && mouse.y < ry - 2 + rp;
      const over = hit(x0 - 2, ry - 2, 176, rp, { tip: hollow ? "Pad " + (pad + 1) + " holds nothing. Drop a sound on it from the browser, or click for a drum synth or a sound file" : "One more layer on pad " + (pad + 1) + ", " + (n + 1) + " of " + NLAY + ". Drop a sound here from the browser, or click for a drum synth or a sound file",
        click: () => openMenu(gx + x0 + 12, ry + 9, hollow ? "PAD " + (pad + 1) : "LAYER " + (n + 1), [
          { label: "DRUM SYNTH", tip: "A drum synth" + (hollow ? " on this pad" : " as one more layer"), pick: () => { const s2 = hollow ? pad : layNew(t, pad); if (s2 < 0) return; seldev = "sound"; send("w_padsrc", t, s2, 1, (pad + n) % 8); say(hollow ? "PAD " + (pad + 1) + " HOLDS A DRUM SYNTH." : "LAYER " + (n + 1) + " OF PAD " + (pad + 1) + " IS A DRUM SYNTH."); } },
          { label: "A SOUND FILE", tip: "Choose a sound file from this computer" + (hollow ? " for this pad" : " as one more layer"), pick: () => { seldev = "sound"; pickNew = !hollow; picker.click(); } }]) });
      layRects.push({ pad, i: hollow ? 0 : -1, x: OX + x0 - 2, y: ry - 2, w: 176, h: rp });
      if (isAdd) { fillr(x0, ry - 1, 10, 9, OFF); mid(x0, 10, ry, "+", over || aim ? INK : DIM); text(x0 + 13, ry, "DROP A SOUND HERE", over || aim ? INK : DIM); }
      else { mid(x0, 10, ry, i + 1, over || aim ? INK : GREY); if (over && !carrying) text(x0 + 13, ry, "+", DIM); }     // every empty row takes a drop or a click: the sound becomes the next layer, whichever row it was
      if (aim) box(x0 - 2, ry - 2, 176, rp, INK);
      continue;
    }
    const full = layFull(d), on = cur === i, mute = layVal(d, 4) > 0.5, so = layVal(d, 5) > 0.5, lit = at - layLit[i] < 140, nm = layName(d), col = mute || !full ? GREY : c, soft = mute || !full ? GREY : fade(c, 0.5), what = "Layer " + (i + 1) + ", " + nm;
    const aim = carrying && mouse.x - OX >= x0 - 2 && mouse.x - OX < x0 + 174 && mouse.y >= ry - 2 && mouse.y < ry - 2 + rp;
    if (on) rect(x0 - 2, ry - 2, 176, rp, fade(c, 0.16));
    const hear = () => { if (full) send("w_layer", t, pad, 9, i, 100 / 127); }, quiet = () => { if (full) send("w_layer", t, pad, 9, i, 0); };      // (let go: a sample that sounds while it is held ends)
    const menu = (pt) => openMenu(pt.x, pt.y, "LAYER " + (i + 1) + " " + nm, [
      { label: "HEAR IT ALONE", tip: "This layer by itself, once, whatever the mode", pick: () => { hear(); setTimeout(quiet, 400); say(nm + ", ALONE."); } },
      { label: mute ? "LET IT SOUND" : "MUTE", pick: () => { laySet(t, pad, i, d, 4, mute ? 0 : 1); say(nm + (mute ? " SOUNDS AGAIN." : " MUTED.")); } },
      { label: n > 1 ? "TAKE THE LAYER AWAY" : "EMPTY THE PAD", tip: n > 1 ? "Layer " + (i + 1) + " goes, and those after it move up. This cannot be undone" : "The pad's only layer: the pad is emptied, and keeps its routing. This cannot be undone", pick: () => layRemove(t, pad, i) }]);
    hit(x0 - 2, ry - 2, 176, rp, { tip: what + (full ? ", a drum " + (d.type === 22 ? "synth" : "sampler") : ": it holds nothing; drop a sound on it") + (on ? ". Its device is the one shown" : ". Click to show its device") + ". Right-click to hear it alone, mute it or take it away",
      start: () => { layChoose(t, pad, i); seldev = "sound"; selArr = null; say("LAYER " + (i + 1) + ", " + nm + "."); return 0; }, menu });
    layRects.push({ pad, i, x: OX + x0 - 2, y: ry - 2, w: 176, h: rp });
    const o0 = hit(x0, ry - 1, 10, 9, { tip: what + ". Press to hear it alone, whatever the mode, and show its device",
      start: () => { layChoose(t, pad, i); seldev = "sound"; selArr = null; hear(); say(full ? nm + ", ALONE." : "LAYER " + (i + 1) + ": EMPTY."); return 0; }, end: quiet, menu });
    fillr(x0, ry - 1, 10, 9, lit ? INK : on ? c : OFF); mid(x0, 10, ry, i + 1, lit || on ? PAPER : o0 ? INK : DIM);
    text(x0 + 13, ry, fitw(nm, 58), mute || !full ? GREY : on ? INK : DIM);
    if (d && d.type === 22) { rect(x0 + 74, ry + 1, 5, 1, DIM); rect(x0 + 74, ry + 5, 5, 1, DIM); rect(x0 + 73, ry + 2, 1, 3, DIM); rect(x0 + 79, ry + 2, 1, 3, DIM); }     // a drum synth, not a sample: a small ring
    const lv = layVal(d, 0), db = layDb(lv);
    if (full && mode === 0) {                           // STACK: the bar is the layer's level, dragged across; it flashes as the layer sounds
      const os = hit(cx, ry - 1, 44, 9, { tip: what + ": its level, " + db + " dB. Drag across; double-click for 0 dB", start: () => lv, drag: (dd, v0) => laySet(t, pad, i, d, 0, clamp(v0 + dd.dx / 43)), end: () => say(nm + ": LEVEL " + layDb(layVal(d, 0)) + " DB."),
        dbl: () => { laySet(t, pad, i, d, 0, LAY_UNITY); say(nm + ": LEVEL 0 DB."); } });
      fillr(cx, ry, 44, 7, OFF); rect(cx, ry, Math.round(44 * lv), 7, lit ? INK : os ? col : soft); rect(cx + Math.round(44 * LAY_UNITY), ry, 1, 7, fade(INK, 0.35));
    }
    if (full && mode === 1) {                           // its range of how hard: each end dragged
      const lo = layVal(d, 1), hi = layVal(d, 2), a = Math.round(lo * 43), b = Math.max(a, Math.round(hi * 43)), m2 = (a + b) >> 1, said = Math.round(lo * 127) + " TO " + Math.round(hi * 127);
      rect(cx, ry + 3, 44, 1, OFF); rect(cx + a, ry, b - a + 1, 7, soft); rect(cx + a, ry, 1, 7, col); rect(cx + b, ry, 1, 7, col);
      const o1 = hit(cx + a - 3, ry - 1, m2 - a + 3, 9, { tip: what + ": it sounds for hits from " + Math.round(lo * 127) + " to " + Math.round(hi * 127) + " of 127. Drag this end, the softest hit that sounds it", start: () => lo, drag: (dd, v0) => laySet(t, pad, i, d, 1, clamp(Math.min(hi, v0 + dd.dx / 43))), end: () => say(nm + ": VELOCITY " + Math.round(layVal(d, 1) * 127) + " TO " + Math.round(layVal(d, 2) * 127) + ".") });
      const o2 = hit(cx + m2, ry - 1, b - m2 + 4, 9, { tip: what + ": it sounds for hits from " + Math.round(lo * 127) + " to " + Math.round(hi * 127) + " of 127. Drag this end, the hardest hit that sounds it", start: () => hi, drag: (dd, v0) => laySet(t, pad, i, d, 2, clamp(Math.max(lo, v0 + dd.dx / 43))), end: () => say(nm + ": VELOCITY " + Math.round(layVal(d, 1) * 127) + " TO " + Math.round(layVal(d, 2) * 127) + ".") });
      if (o1) rect(cx + a, ry, 1, 7, INK);
      if (o2) rect(cx + b, ry, 1, 7, INK);
      if (o1 || o2 || (drag && layHand.has(d.at + ":1")) || (drag && layHand.has(d.at + ":2"))) note = fitw(nm, 60) + ": VELOCITY " + said;
    }
    if (full && mode === 2) live.forEach((q, j) => { if (q === i) rect(cx + j * 5, ry, 4, 7, next === i ? INK : col); else rect(cx + j * 5, ry + 3, 4, 1, OFF); });      // its turn among the layers that sound; the next to sound is white
    if (full && mode === 3) {                           // its chance, dragged; the number is its share of the hits
      const ch = layVal(d, 3), sh = mute || !tot ? 0 : ch / tot, pct = Math.round(sh * 100) + " %";
      const o = hit(cx, ry - 1, 44, 9, { tip: what + ": its chance, " + Math.round(ch * 100) + " of 100, which is " + pct + " of the pad's hits as things stand. Drag across", start: () => ch, drag: (dd, v0) => laySet(t, pad, i, d, 3, clamp(v0 + dd.dx / 43)), end: () => say(nm + ": CHANCE " + Math.round(layVal(d, 3) * 100) + ".") });
      fillr(cx, ry, 44, 7, OFF); rect(cx, ry, Math.round(44 * ch), 7, o ? col : soft); mid(cx, 44, ry, pct, INK);
    }
    if (full && mode === 5) {                           // SEQUENCE: how long after the hit it sounds, dragged across (a finer drag than the bar is wide: 10 ms a dot)
      const af = layVal(d, 6), ms = Math.round(af * LAY_AFTER_MS), said = ms ? ms + " MS AFTER THE HIT" : "WITH THE HIT";
      const o = hit(cx, ry - 1, 44, 9, { tip: what + ": it sounds " + (ms ? ms + " ms after the hit" : "with the hit") + ". Drag across for later or sooner; double-click for with the hit", start: () => af, drag: (dd, v0) => laySet(t, pad, i, d, 6, clamp(v0 + dd.dx / 500)),
        end: () => say(nm + ": " + (Math.round(layVal(d, 6) * LAY_AFTER_MS) ? Math.round(layVal(d, 6) * LAY_AFTER_MS) + " MS AFTER THE HIT." : "WITH THE HIT.")), dbl: () => { laySet(t, pad, i, d, 6, 0); say(nm + ": WITH THE HIT."); } });
      fillr(cx, ry, 44, 7, OFF); rect(cx + Math.round(42 * af), ry, 2, 7, lit ? INK : o ? INK : col); rect(cx, ry + 3, Math.round(42 * af), 1, soft);       // a mark where it falls along the five seconds, and a line up to it
      if (ms) text(af < 0.5 ? cx + 43 - tw(String(ms)) : cx + 2, ry, String(ms), mute ? GREY : DIM);       // and its milliseconds, on the side the mark is not
      if (o || (drag && layHand.has(d.at + ":6"))) note = fitw(nm, 60) + ": " + said;
    }
    if (full && mode === 4) { fillr(cx, ry, 44, 7, OFF); rect(cx, ry, Math.round(44 * share[i]), 7, col); if (share[i] > 0.01) mid(cx, 44, ry, Math.round(share[i] * 100) + " %", INK); }
    const ol = hit(x0 + 128, ry - 1, 23, 9, { tip: what + ": its level, " + db + " dB. Drag up or down; double-click for 0 dB", start: () => lv, drag: (dd, v0) => laySet(t, pad, i, d, 0, clamp(v0 - dd.dy / 110)), end: () => say(nm + ": LEVEL " + layDb(layVal(d, 0)) + " DB."),
      dbl: () => { laySet(t, pad, i, d, 0, LAY_UNITY); say(nm + ": LEVEL 0 DB."); } });
    text(x0 + 150 - tw(db), ry, db, mute || !full ? GREY : ol ? c : INK);
    const om = hit(x0 + 153, ry - 1, 9, 9, { tip: what + (mute ? " is muted. Click to let it sound" : ". Click to mute it: the mode passes it over"), click: () => { laySet(t, pad, i, d, 4, mute ? 0 : 1); if (!mute && so) laySet(t, pad, i, d, 5, 0); say(nm + (mute ? " SOUNDS AGAIN." : " MUTED.")); } });
    fillr(x0 + 153, ry - 1, 9, 9, mute ? ACC.top : OFF); mid(x0 + 153, 9, ry, "M", mute ? PAPER : om ? INK : DIM);
    const os = hit(x0 + 163, ry - 1, 9, 9, { tip: what + (so ? " is soloed. Click to let the mode share the hits again" : ". Click to solo it: it sounds on every hit, whatever the mode"), click: () => { laySet(t, pad, i, d, 5, so ? 0 : 1); if (!so && mute) laySet(t, pad, i, d, 4, 0); say(nm + (so ? " WITH THE REST AGAIN." : ", ALONE ON EVERY HIT.")); } });
    fillr(x0 + 163, ry - 1, 9, 9, so ? ACC.clip : OFF); mid(x0 + 163, 9, ry, "S", so ? PAPER : os ? INK : DIM);
    if (aim) box(x0 - 2, ry - 2, 176, rp, INK);
  }
  // under the rows: the newest hit, or what a hand is on
  const hitN = layLit.filter((q, i) => i < n && at - q < 1500).length, vel = LV ? Math.round(LV[20] * 127) : 0, fresh = hitN > 0 && Math.max(...layLit) > 0;
  if (!hollow && mode === 1 && vel > 0 && !solo) rect(cx + Math.round(vel / 127 * 43), ry0 - 2, 1, n * rp - 1, INK);       // the newest hit, across every range
  if (!note && solo) note = "SOLOED: THE MODE IS PASSED OVER";
  if (!note && next >= 0 && L[next]) note = "NEXT: " + layName(L[next]);
  if (!note && fresh && vel > 0) note = "VELOCITY " + vel + ": " + hitN + (hitN === 1 ? " VOICE" : " VOICES");
  text(x0, ry0 + NLAY * rp + 2, fitw(note, w - 12), DIM);
  return w;
}
// The mappings of the layer being mapped, in the browser's place (as Live's Mapping Browser): every one on the track,
// the source in hand's standing out. A row: on and off, its source, where it is, the value, then where the value
// stands with the source at nothing (MIN) and at its full throw (MAX), both dragged; X takes it away.
function mapRows(layer = mapping.layer, src = -1) {
  const T = model.tracks[sel.t], n = nmacOf();
  return mapsOf().filter((m) => m[2] === layer && (layer !== ML_MAC || m[3] < n) && (src < 0 || m[3] === src)).map((m) => {
    const d = (T.devices || []).find((q) => q.id === m[0]), y = d && CAT ? CAT.byType.get(d.type) : null, q = y && m[1] < 240 ? y.params.find((k) => k.id === m[1]) : null;
    if (!d || !y || (!q && m[1] < 240)) return null;    // (its device is gone: the engine keeps it, and it does nothing)
    const pad = d.role === "pad" || d.role === "strip" ? d.at : d.role === "layer" ? d.pad : -1;
    return { m, d, q, pad, where: d.role === "layer" ? soundName(CAT, d.path) : pad >= 0 ? padLabel(pad) : d.role === "mix" ? "MIX" : d.role === "mod" ? y.name + " " + (d.at + 1) : y.name, value: q ? q.label : m[1] === MP_VEL ? "VELOCITY" : "TIMING", v: q ? (d.p && d.p[q.id] !== undefined ? d.p[q.id] : q.def) : 0.5 };
  }).filter(Boolean).sort((a, b) => a.m[3] - b.m[3] || a.pad - b.pad);
}
function drawMapList(top, bot, w, max) {                // in the browser's place and of its width, resized by the same edge; returns its width
  // its columns share the width it is given: the source, where, the value, MIN and MAX
  const kx = (w - 34) / 266, X1 = 14, X2 = X1 + Math.round(70 * kx), X3 = X2 + Math.round(46 * kx), X4 = X3 + Math.round(66 * kx), X5 = X4 + Math.round(42 * kx), XE = w - 20, NW = Math.max(12, XE - X5 - 2);
  const { layer, src } = mapping, hue = srcHue(layer, src), rows = mapRows(), t = sel.t, RH = 10, room = Math.max(1, Math.floor((bot - top - 46) / RH)), cnt = String(rows.length);
  panel(0, top + 1, w - 2, bot - top - 2, hue);
  hit(1, top + 1, w - 4, bot - top - 4, { tip: LAYN[layer] + " mappings. Everything on this track that follows " + (layer === ML_MAC ? "a macro" : layer === ML_RND ? "a random source" : layer === ML_MOD ? "a modulator" : "what the hand does") + ". " + srcName(layer, src) + " is being mapped: drag a knob for how far it moves it. Here, drag a MIN or a MAX up and down, click a row's square to switch it off and on, its X to take it away, its place to show it. Escape, or DONE, gives the browser back" });
  rect(7, top + 7, 5, 1, hue); text(17, top + 4, fitw(LAYN[layer] + " MAPPINGS", w - 46 - tw(cnt) - 22), INK);
  button(w - 40, top + 2, 34, 10, "DONE", false, { tip: "End mapping: the browser comes back. Or press Escape", click: mapEnd }, hue);
  text(w - 46 - tw(cnt), top + 4, cnt, DIM);
  [[X1, layer === ML_MAC ? "MACRO" : "SOURCE", X2 - X1], [X2, "WHERE", X3 - X2], [X3, "VALUE", X4 - X3], [X4, "MIN", X5 - X4], [X5, "MAX", NW + 2]].forEach(([x, s, cw]) => text(x, top + 17, fitw(s, cw - 2), DIM));
  rect(4, top + 26, w - 10, 1, GREY);
  if (!rows.length) text(14, top + 31, "NOTHING FOLLOWS " + (layer === ML_MAC ? "A MACRO" : layer === ML_RND ? "A RANDOM SOURCE" : layer === ML_MOD ? "A MODULATOR" : "THE HAND") + " YET.", DIM);
  rows.slice(0, room).forEach((row, i) => {
    const { m, q, d } = row, y = top + 31 + i * RH, off = m[4] & 1, mine = m[3] === src, h2 = srcHue(layer, m[3]), c = off ? GREY : mine ? h2 : fade(h2, 0.6), bi = biOf(m), inst = m[0], param = m[1], sn = srcName(layer, m[3]);
    const d1 = (dd) => (dd.dx - dd.dy) / 110, keepAmt = (a) => Math.abs(a) < 0.011 ? (a < 0 ? -0.011 : 0.011) : clamp(a, -1, 1);       // (a MIN or a MAX dragged here never takes the mapping away: X does)
    const wordAt = (u) => q ? wordsOf(CAT, q, clamp(u)) : (u < 0 ? "-" : u > 0 ? "+" : "") + (param === MP_VEL ? Math.round(Math.abs(u) * 100) + " %" : Math.round(Math.abs(u) * LATE_MS) + " MS");
    const ends = layer === ML_MAC ? [m[5], m[6]] : q ? (bi ? [row.v - Math.abs(m[5]), row.v + Math.abs(m[5])] : [row.v, row.v + m[5]]) : bi ? [-Math.abs(m[5]), Math.abs(m[5])] : [0, m[5]];
    if (mine) rect(3, y - 2, w - 8, RH, WELL);          // the source being mapped: its rows stand out
    const o1 = hit(4, y - 2, 9, RH, { tip: sn + " to " + row.value + " of " + row.where + (off ? ": switched off. Click to switch it on" : ": on. Click to switch it off; it is kept" + (layer === ML_MAC ? ", and lets the knob go" : "")),
      click: () => { send("w_map", t, inst, param, layer, m[3], 3, off ? 1 : 0); say(sn + " TO " + row.value + " OF " + row.where + (off ? " IS ON AGAIN." : " IS SWITCHED OFF.")); } });
    box(5, y, 6, 6, o1 ? INK : c); if (!off) rect(7, y + 2, 2, 2, c);
    const o2 = hit(13, y - 2, X2 - 15, RH, { tip: sn + (mine ? ", the source being mapped" : ". Click to map this one instead"), click: () => { if (!mine) { mapping = { layer, src: m[3], t }; say("MAPPING " + sn + "."); } } });
    text(X1, y, fitw(sn, X2 - X1 - 2), o2 && !mine ? INK : c);
    const o3 = hit(X2 - 2, y - 2, X4 - X2 - 2, RH, { tip: row.value + " of " + row.where + ". Click to show it among the devices", click: () => {
      if (row.pad >= 0) { lastPitch = 36 + row.pad; send("w_padsel", t, row.pad); }
      if (d.role === "layer" || d.role === "pad") layChoose(t, row.pad, Math.max(0, laysOf(t, row.pad).indexOf(d)));
      seldev = d.role === "strip" ? "strip" : d.role === "ins" ? "ins" + d.at : d.role === "mix" ? "mix" : "sound";
      say(row.value + " OF " + row.where + ".");
    } });
    text(X2, y, fitw(row.where, X3 - X2 - 2), off ? GREY : o3 ? INK : DIM); text(X3, y, fitw(row.value, X4 - X3 - 2), off ? GREY : o3 ? INK : DIM);
    const cell = (x, s, tip, start, dragTo, said) => {
      let last = null;
      const cw = x === X4 ? X5 - X4 - 2 : NW, over = hit(x - 2, y - 2, cw, RH, dragTo ? { tip, start, drag: (dd, s0) => { last = dragTo(dd, s0); }, end: () => { if (last !== null) say(said(last)); } } : { tip });
      text(x, y, fitv(s, cw), off ? GREY : dragTo ? INK : DIM);
      if (over && dragTo) rect(x, y + 8, Math.min(cw - 2, tw(fitv(s, cw))), 1, INK);
    };
    const saidEnd = (which) => () => sn + " TO " + row.value + " OF " + row.where + ": " + which + " MOVED.";
    if (layer === ML_MAC) {
      cell(X4, wordAt(ends[0]), "MIN: where " + row.value + " stands with " + sn + " at nothing. Drag up or down", () => m[5], (dd, v0) => { const v = clamp(v0 + d1(dd)); send("w_map", t, inst, param, layer, m[3], 1, v); return v; }, saidEnd("MIN"));
      cell(X5, wordAt(ends[1]), "MAX: where " + row.value + " stands with " + sn + " turned all the way. Drag up or down; under the MIN, the macro turns it backwards", () => m[6], (dd, v0) => { const v = clamp(v0 + d1(dd)); send("w_map", t, inst, param, layer, m[3], 2, v); return v; }, saidEnd("MAX"));
    } else if (bi) {
      const amt = (to) => { const a = keepAmt(Math.max(0.011, to)) * (m[5] < 0 ? -1 : 1); send("w_map", t, inst, param, layer, m[3], 0, a); return a; };
      cell(X4, wordAt(ends[0]), "The low end of its reach: as far under where the knob stands as the high end is over it. Drag up or down for a wider or a narrower reach", () => Math.abs(m[5]), (dd, a0) => amt(a0 - d1(dd)), saidEnd("ITS REACH"));
      cell(X5, wordAt(ends[1]), "The high end of its reach. Drag up or down for a wider or a narrower reach", () => Math.abs(m[5]), (dd, a0) => amt(a0 + d1(dd)), saidEnd("ITS REACH"));
    } else {
      cell(X4, wordAt(ends[0]), q ? "MIN: where the knob itself stands, which is where " + row.value + " is with " + sn + " at nothing. Drag up or down: the knob turns, and the MAX stays where it is" : "As played: " + sn + " throws it one way from there",
        () => ({ v: row.v, a: m[5] }), !q ? null : (dd, s0) => { const v = clamp(s0.v + d1(dd)); send("w_setinst", t, inst, param, v); send("w_map", t, inst, param, layer, m[3], 0, keepAmt(s0.v + s0.a - v)); return v; }, saidEnd("MIN"));
      cell(X5, wordAt(ends[1]), "MAX: where " + row.value + " is with " + sn + " at its full throw. Drag up or down", () => m[5], (dd, a0) => { const a = keepAmt(a0 + d1(dd)); send("w_map", t, inst, param, layer, m[3], 0, a); return a; }, saidEnd("MAX"));
    }
    const ox = hit(w - 18, y - 2, 10, RH, { tip: "Take this mapping away: " + row.value + " of " + row.where + " no longer follows " + sn, click: () => { send("w_map", t, inst, param, layer, m[3], 4, 0); say(row.value + " OF " + row.where + " NO LONGER FOLLOWS " + sn + "."); } });
    text(w - 16, y, "X", ox ? INK : GREY);
  });
  if (rows.length > room) text(14, top + 31 + room * RH, "+" + (rows.length - room) + " MORE", DIM);
  const overS = grip(w - 4, top, 8, bot - top, { tip: "Drag to resize the mappings: the browser keeps the width", cursor: "ew-resize", start: () => w, drag: (d, v0) => { ui.bw2 = Math.max(190, Math.min(max, v0 + d.dx)); } });
  if (overS || (drag && drag.r.cursor === "ew-resize")) rect(w - 1, top, 1, bot - top, hue);
  return w;
}

// ---------------------------------------------------------------- devices from outside (docs/M0-AUDIT.md 26)
// The page's own engine loads a device as a WebAssembly module. The server lists the ones it has in devices/index.json;
// FILE > LOAD A DEVICE takes one from this computer. With the engine on the Move or the desk host this is not used:
// that engine loads its devices itself, as native libraries.
let extDevices = [];
async function findDevices() {
  const out = [];
  try {
    const list = await (await fetch("./devices/index.json", { cache: "no-store" })).json();
    for (const name of Array.isArray(list) ? list : []) {
      const r = await fetch("./devices/" + encodeURIComponent(name), { cache: "no-store" });
      if (r.ok) out.push({ name: String(name).replace(/\.wasm$/, "").toUpperCase(), bytes: await r.arrayBuffer() });
    }
  } catch {}
  return out;
}
const devPicker = document.createElement("input");
devPicker.type = "file"; devPicker.accept = ".wasm,application/wasm"; devPicker.style.display = "none";
document.body.appendChild(devPicker);
devPicker.addEventListener("change", async () => {
  const f = devPicker.files[0];
  devPicker.value = "";
  if (!f || !node) return;
  if (engine) return say("THE ENGINE IS ON " + engineName() + ", WHICH LOADS ITS OWN DEVICES FROM ITS DEVICES FOLDER. NOTHING WAS LOADED HERE.");
  const bytes = await f.arrayBuffer(), name = f.name.replace(/\.wasm$/i, "").toUpperCase().slice(0, 24);
  extDevices.push({ name, bytes: bytes.slice(0) });
  node.port.postMessage({ device: bytes, name });
});

// ---------------------------------------------------------------- boot
// The screen before the sound starts (docs/M0-AUDIT.md 66), after the owner's mockup of it: a grey frame round a dark
// screen, on which a one-bit picture moves (js/boot.js: tentacles lift monitors, a creature, its third eye, a spiral)
// under the words of a home computer starting up. The words come line by line, the name falls into place a word at a
// time and shakes the screen as it lands, and then RUN is there. A click anywhere, or Return, starts it at any moment.
// The picture's dots are bootS of the page's dots across (2, or 1 on a window too small for that); the words are in
// the page's own letters. A frame is a thirtieth of a second.
const BOOTC = { bezel: "#6b6b6b", main: "#e8e4d5", gold: "#9e8f38", orange: "#e86f24", dark: "#0c0e13", shade: "#05060a", off: [12, 14, 19], on: [105, 105, 100] };
const scene = bootScene(), bootWords = new Map();
let bootS = 2, bootSkip = 0, bootRunAt = -1;
const BOOTHOLD = new URLSearchParams(location.search).get("bootframe");      // ?bootframe=N: the boot screen held at that frame, for a look at it
const bootFrame = () => (BOOTHOLD !== null && !starting ? +BOOTHOLD || 0 : Math.floor((now - t0) * 0.03) + bootSkip);
// The words, which are the owner's own (docs/M0-AUDIT.md 67): the frame a line is printed at, the line, and for a line
// that waits on something the frame its answer comes at and the answer; then how it is set (warn: in orange; mid: in
// the middle, the heading). They are timed to the picture behind them: the tentacles are checked as they rise, the
// warning comes as the creature takes shape, the signal as its third eye opens, the heading as that eye fills the
// screen and the name lands under it.
const BOOT_TEXT = [
  [4, "DISK IMAGE DETECTED....", 9, " OK"], [12, "READ ENABLED...........", 17, " OK"], [20, ""],
  [22, "ESTABLISHING LINK WITH MOVE CORE....", 30, " LINKED"], [32, "CHECKING TENTACLE ARRAY.............", 40, " OK"], [42, "PRIMING SONIC ABYSS.................", 50, " DONE"], [52, ""],
  [56, "WARNING:", 0, "", "warn"], [62, "THE MOVE CORE HAS BECOME SELF-AWARE", 0, "", "warn"], [80, "... PROCEEDING", 0, "", "warn"], [88, ""],
  [96, "SIGNAL ACQUIRED."], [104, ""],
  [108, "**** FEVER DREAM RESEARCH TERMINAL V0.1 ****", 0, "", "mid"], [111, "PSYCHOACOUSTIC DIVISION / NODE 08", 0, "", "mid"], [114, "8 TRACKS / 44100 HZ / LOCAL ENGINE LINKED", 0, "", "mid"], [118, ""],
  [122, "INITIALIZING:"], [128, "SEQ. CLIPS. SAMPLER. KIT. GRIDS. CHORDS."], [134, "SYNTH ENGINES. SENDS. ROUTES. CONDITIONS. CHANCE."], [140, ""],
  [144, "GROOVE CONTAINMENT...............", 150, " STABLE"], [152, "DREAM PRESSURE...................", 158, " RISING"], [160, "NORMALITY FILTER.................", 168, " DEACTIVATED"], [172, ""],
  [178, "THE MACHINE IS DREAMING."], [188, "YOU MAY BEGIN."]];
const BOOT_END = 210;                                   // the frame by which it is all there: RUN from fourteen before, the last line from ten before
// a line made to fit a screen `cols` letters across: a row of dots loses what is too many (as many whether its answer
// is there yet or not), a heading its stars, and anything else goes on to a second line at a space
function bootFit(str, tail, cols, answered) {
  const over = str.length + tail.length - cols;
  if (over <= 0) return [str + (answered ? tail : "")];
  const dots = /\.{4,}$/.exec(str);
  if (dots) return [str.slice(0, str.length - Math.min(over, dots[0].length - 3)) + (answered ? tail : "")];
  if (str.startsWith("**** ") && str.endsWith(" ****")) return bootFit(str.slice(5, -5), tail, cols, answered);
  const cut = str.lastIndexOf(" ", cols);
  return cut > 0 ? [str.slice(0, cut), ...bootFit(str.slice(cut + 1), tail, cols, answered)] : [str + (answered ? tail : "")];
}
function bootText(x, y, str, c = BOOTC.main) {          // words that stay readable over a picture that moves: a dark edge all round them
  for (const [dx, dy] of [[-1, 0], [1, 0], [0, -1], [0, 1], [-1, -1], [1, -1], [-1, 1], [1, 1], [0, 2]]) text(x + dx, y + dy, str, BOOTC.shade);
  text(x, y, str, c);
}
function bootWord(word, c) {                            // a word of the name in its own square letters, 18 x 20 each, drawn once
  let w = bootWords.get(word + c);
  if (!w) {
    w = document.createElement("canvas"); w.width = word.length * 20 - 2; w.height = 20;
    const x = w.getContext("2d"); x.fillStyle = c;
    [...word].forEach((ch, i) => scene.FONT[ch].forEach((row, r) => { for (let k = 0; k < 18; k++) if (row[k] === "1") x.fillRect(i * 20 + k, r, 1, 1); }));
    bootWords.set(word + c, w);
  }
  return w;
}
// the name: each word falls from above the logo's own strip, a dithered trail over it, lands with a line of dust and
// sparks thrown either way, and bounces twice
function bootLogo(lx, ly, k, f) {
  const dot = (x, y, c) => { if (x >= 0 && x < 210 && y >= 0 && y < 46) rect(lx + x * k, ly + y * k, k, k, c); };
  g.save(); g.beginPath(); g.rect(lx, ly, 210 * k, 46 * k); g.clip();
  for (const [word, x0, start, land, c, seed] of [["FEVER", 3, 114, 123, BOOTC.main, 901], ["DREAM", 109, 122, 131, BOOTC.gold, 907]]) {
    if (f < start) continue;
    const y = Math.round(scene.cargoY(f, start, land, -26, 20)), dt = f - land;
    if (f < land) [...word].forEach((ch, i) => { for (let trail = 1; trail < 8; trail++) for (let c2 = 0; c2 < 18; c2++) if (scene.FONT[ch][0][c2] === "1" && ((x0 + i * 20 + c2 + y - trail) & 1) === 0) dot(x0 + i * 20 + c2, y - trail, c); });
    g.drawImage(bootWord(word, c), lx + x0 * k, ly + y * k, 98 * k, 20 * k);
    if (dt < 0 || dt > 16) continue;
    if (dt <= 2) for (let x = x0 - 2; x < x0 + 100; x += 2) dot(x, 41, c);
    for (let i = 0; i < 28; i++) {
      const side = i & 1 ? 1 : -1, ox = x0 + scene.hash(i, 1, seed) * 98, vx = side * (1.2 + scene.hash(i, 2, seed) * 3.8), vy = -0.5 - scene.hash(i, 3, seed) * 1.6;
      if (scene.hash(i, dt, seed) < 1 - dt / 16 + 0.25) dot(Math.round(ox + vx * dt), Math.round(40 + vy * dt + 0.19 * dt * dt), c);
    }
  }
  g.restore();
}
function drawBoot() {
  const k = bootS, big = k === 2, f = bootFrame(), bz = 8 * k, gone = starting;
  const PW = scene.BW * k, BH = Math.max(big ? 150 : 160, Math.min(180, Math.floor((H - 2 * bz) / k))), PH = BH * k;
  let px = (FW - PW) >> 1, py = (H - PH) >> 1;
  rect(0, 0, FW, H, BOOTC.bezel); rect(0, 0, FW, 1, "#8a8a8a"); rect(0, H - 1, FW, 1, "#474747");
  hit(0, 0, FW, H, { tip: "Run Feverdream. Sound starts here", click: run });      // anywhere starts it, not only the button
  for (const [land, dir] of [[123, 1], [131, -1]]) {    // the screen shudders as each word of the name lands
    const dt = f - land;
    if (dt >= 0 && dt < 7) { py += (dt % 2 ? -1 : 1) * (dt < 3 ? (big ? 3 : 2) : 1); px += dir * (dt % 2 ? -1 : 1); }
  }
  const boost = bootRunAt >= 0 ? Math.max(0.25, Math.min(1, 1 - (f - bootRunAt) / 90)) : 0;      // once run, the spiral turns faster for a while
  g.drawImage(scene.background(f, boost, BH, BOOTC.off, BOOTC.on), px, py, PW, PH);
  g.save(); g.beginPath(); g.rect(px, py, PW, PH); g.clip(); g.translate(px + PW / 2, py + PH / 2); g.scale(PW / 2, PH / 2);      // darker towards the edges, so the words read
  const vg = g.createRadialGradient(0, 0, 0, 0, 0, 1.4143);
  vg.addColorStop(0, "rgba(12,14,19,0.12)"); vg.addColorStop(0.72, "rgba(12,14,19,0.48)"); vg.addColorStop(1, "rgba(8,10,14,0.82)");
  g.fillStyle = vg; g.fillRect(-1, -1, 2, 2); g.restore();
  // the words: a terminal that prints a line at a time and scrolls. Fourteen lines show where there is room, which
  // leaves the heading at the top once the last line is out
  const padX = big ? 18 : 6, top = big ? 14 : 4, PP = big ? 13 : 8;
  const footY = py + PH - (big ? 14 : 5) - 8, bh = big ? 22 : 13, bw = big ? 62 : 34, actY = footY - (big ? 12 : 3) - bh, logoY = actY - (big ? 8 : 3) - 46 * k;
  const area = logoY - (py + top) - (big ? 6 : 2), LP = Math.max(8, Math.min(13, Math.floor(area / 14))), cols = Math.floor((PW - 2 * padX) / 6), lines = [];
  for (const [at, str, tat, tail, kind] of BOOT_TEXT) {
    if (!gone && f < at) break;
    const here = engine ? str.replace("LOCAL ENGINE", engine.host === "move" ? "MOVE ENGINE" : "DESK ENGINE") : str;      // where the engine is, said as it is
    bootFit(here, tail || "", cols, !tail || gone || f >= tat).forEach((part) => lines.push([part, kind]));
  }
  if (gone) lines.push(["SYS 49152 // " + (engine ? "LINKING TO " + engineName() + "." : "STARTING THE ENGINE."), "warn"]);
  const shown = lines.slice(-Math.max(1, Math.floor(area / LP)));
  shown.forEach(([str, kind], i) => bootText(kind === "mid" ? px + ((PW - tw(str)) >> 1) : px + padX, py + top + i * LP, str, kind === "warn" ? BOOTC.orange : BOOTC.main));
  if (!gone && f < BOOT_END - 14 && shown.length && (now % 500) < 300) {      // the mark where the next letter will be
    const [str, kind] = shown[shown.length - 1];
    rect((kind === "mid" ? px + ((PW - tw(str)) >> 1) : px + padX) + (str ? tw(str) + 3 : 0), py + top + (shown.length - 1) * LP, 5, 7, BOOTC.main);
  }
  bootLogo(px + ((PW - 210 * k) >> 1), logoY, k, f);
  // RUN, and what to do
  const show = Math.max(0, Math.min(1, (f - (BOOT_END - 14)) / 8));
  if (show > 0) {
    g.globalAlpha = show;
    const bx = px + padX, over = hit(bx, actY, bw, bh, { tip: "Run Feverdream. Sound starts here", click: run }), label = gone ? "ONLINE" : "RUN";
    fillr(bx, actY + (big ? 2 : 1), bw, bh, "rgba(0,0,0,0.72)");
    fillr(bx, actY, bw, bh, gone ? BOOTC.main : over ? "#f58a45" : BOOTC.orange);
    text(bx + ((bw - tw(label)) >> 1), actY + ((bh - 7) >> 1), label, BOOTC.dark);
    const tx = bx + bw + (big ? 12 : 6), ty = actY + ((bh - PP - 8) >> 1);
    const words = failed ? [failed.slice(0, 40), failed.slice(40, 80)] : gone ? (engine ? ["THE ENGINE IS ON " + engineName() + ".", "WAITING FOR IT."] : ["AUDIO ENGINE ARMED (44100 HZ).", "LOADING."])
      : ["PRESS RETURN OR CLICK.", "SOUND STARTS HERE."];
    bootText(tx, ty, words[0], failed ? BOOTC.orange : BOOTC.main); bootText(tx, ty + PP, words[1], failed ? BOOTC.orange : BOOTC.main);
    if (!failed && (now % 850) < 425) rect(tx + tw(words[1]) + 4, ty + PP, 5, 7, BOOTC.main);
    g.globalAlpha = 1;
  }
  const foot = Math.max(0, Math.min(1, (f - (BOOT_END - 10)) / 10));
  if (foot > 0) { g.globalAlpha = foot; bootText(px + padX, footY, engine ? "THE ENGINE IS ON " + engineName() + "." + (big ? " THIS PAGE CONTROLS IT." : "") : (big ? "NOTHING IS INSTALLED. " : "") + "IT RUNS ON THIS COMPUTER."); g.globalAlpha = 1; }
  for (let y = py + 1; y < py + PH; y += 2) rect(px, y, PW, 1, "rgba(0,0,0,0.22)");      // the tube's lines
}
// The sound of it starting, as the mockup has it: a low note falling and six square notes running up. Only where the
// engine is in this page (elsewhere this page makes no sound), and as loud as the page was asked to be (?vol).
function bootSound(ctx) {
  const asked = new URLSearchParams(location.search).get("vol"), level = asked === null ? 1 : Math.max(0, Math.min(100, +asked || 0)) / 100;
  if (level <= 0) return;
  try {
    const t = ctx.currentTime, sub = ctx.createOscillator(), sg = ctx.createGain();
    sub.type = "triangle"; sub.frequency.setValueAtTime(55, t); sub.frequency.exponentialRampToValueAtTime(36.71, t + 0.9);
    sg.gain.setValueAtTime(0.001, t); sg.gain.linearRampToValueAtTime(0.24 * level, t + 0.06); sg.gain.exponentialRampToValueAtTime(0.001, t + 1.25);
    sub.connect(sg).connect(ctx.destination); sub.start(t); sub.stop(t + 1.3);
    [220, 261.63, 329.63, 440, 523.25, 659.25].forEach((hz, i) => {
      const o = ctx.createOscillator(), og = ctx.createGain(), at = t + i * 0.055;
      o.type = "square"; o.frequency.setValueAtTime(hz, at);
      og.gain.setValueAtTime(0.001, at); og.gain.linearRampToValueAtTime(0.075 * level, at + 0.01); og.gain.exponentialRampToValueAtTime(0.001, at + 0.22);
      o.connect(og).connect(ctx.destination); o.start(at); o.stop(at + 0.24);
    });
  } catch {}
}
async function run() {
  if (starting) return;
  starting = true; failed = "";
  if (bootFrame() < BOOT_END) bootSkip += BOOT_END - bootFrame();   // run before the screen had finished: it is finished
  bootRunAt = bootFrame();
  try {
    if (engine) {                                       // the engine is elsewhere: no sound is made here, and its project is not this browser's to keep
      KEEP = false;
      node = { port: new RemotePort((location.protocol === "https:" ? "wss://" : "ws://") + location.host + "/ws") };
    } else {
      ac = new AudioContext({ sampleRate: 44100, latencyHint: "interactive" });
      bootSound(ac);
      await ac.audioWorklet.addModule("./js/worklet.js");
      const wasm = await (await fetch("./fd.wasm")).arrayBuffer();
      extDevices = await findDevices();                 // devices from outside, as WebAssembly modules: loaded beside the engine (js/extdev.js)
      node = new AudioWorkletNode(ac, "feverdream", { numberOfInputs: 1, outputChannelCount: [2], processorOptions: { wasm, devices: extDevices } });
    }
    node.port.onmessage = (e) => {
      if (e.data.sound && e.data.seq != null) return listenGot(e.data);       // the host's sound, for a page that listens (a piece has its number; a place's sound, below, has none)
      if (!e.data.state) {
        if (e.data.link) {                              // the engine over the socket: found, or out of reach (it plays on by itself)
          link = e.data.link;
          if (link === "up" && lis.want) listenTell();  // found again: it is told again that this page listens
          say(link === "up" ? "CONNECTED TO THE ENGINE ON " + engineName() + ". THIS PAGE CONTROLS IT." : "LOST THE ENGINE ON " + engineName() + ". IT PLAYS ON BY ITSELF. LOOKING FOR IT.");
        }
        // the project: whole, as its file's text, then the pieces that change. The page changes it only by sending commands
        if (e.data.snapshot) model = fromSnapshot(utf8.decode(e.data.snapshot));
        if (e.data.delta && model && !applyDelta(model, JSON.parse(utf8.decode(e.data.delta)))) node.port.postMessage({ want: "snapshot" });
        if (e.data.catalog) gotCatalog(e.data.catalog);     // every kind of device there is: once, and again when a device from outside is added
        if (e.data.devices) {                               // devices from outside: what was loaded beside the engine, and what was refused and why
          const dv = e.data.devices;
          if (dv.refused.length) say(String(dv.refused[0]).toUpperCase().slice(0, 150) + ".");
          else if (dv.added) say("LOADED " + dv.loaded.map((q) => q.name).join(", ") + ". " + (dv.added === 1 ? "IT IS" : "THEY ARE") + " IN THE LIST OF EFFECTS.");
        }
        if (e.data.multi) { const f = muAsks.get(e.data.multi.ask); muAsks.delete(e.data.multi.ask); if (f) f(e.data.multi); }     // the engine's answer about an instrument handed to it
        if (e.data.midi) midiSend(e.data.midi, e.data.at);  // notes on their way out as MIDI
        if (e.data.sound && e.data.sound.ask) { const f = soundAsks.get(e.data.sound.ask); soundAsks.delete(e.data.sound.ask); if (f) f(e.data.sound); }
        else if (e.data.sound) gotSound(e.data.sound);           // a place's sound out of the engine: what was just recorded, for this page to keep
        if (e.data.names) names = e.data.names;
        if (e.data.refused) say(String(e.data.refused).toUpperCase() + ".");       // the engine said no, and why
        if (e.data.project) gotProject(e.data.project, e.data.why);
        if (e.data.loaded !== undefined) {
          const back = e.data.why === "restore";
          if (e.data.loaded) {
            arrClip.fill(-1); selArr = null; rollKey = -1; select(0, 0); fixPitch = true;
            if (!back) dropSamples();                   // another project: the sound files loaded into the last one do not belong to it
            missTold = -1;
            if (!back && bundleIn) { const b = bundleIn; bundleIn = null; feedBundle(b); }       // one opened with its sounds: they go in now
            const nb = e.data.notes | 0;                // what could not be brought across as it was
            say(nb & 16 ? "OPENED. IT IS MORE THAN " + (engine ? engineName() : "THIS ENGINE") + " CAN PLAY AT ONCE, SO SOME OF ITS EFFECTS ARE SWITCHED OFF. THEY ARE STILL IN IT: TAKE SOMETHING OUT AND SWITCH THEM ON AGAIN."
              : nb & 2 ? "OPENED, BUT IT HOLDS DEVICES THIS VERSION DOES NOT KNOW, AND NOT ALL COULD BE KEPT. SAVE IT UNDER ANOTHER NAME."
              : nb & 8 ? "OPENED. ITS THIRD RETURN, THE CHORUS, IS GONE: TRACKS THAT SENT TO IT HAVE A CHORUS OF THEIR OWN NOW, BUT NOT EVERY ONE HAD ROOM."
              : nb & 4 ? "OPENED. ITS THIRD RETURN, THE CHORUS, IS NOW A CHORUS ON EACH TRACK THAT SENT TO IT. IT SOUNDS THE SAME."
              : back ? "YOUR PROJECT IS BACK AS YOU LEFT IT. FILE HAS THE DEMO AND A NEW ONE." : "OPENED " + String(e.data.name || "").toUpperCase().slice(0, 40));
          } else if (!back) say("THAT FILE IS NOT A FEVERDREAM PROJECT. NOTHING WAS CHANGED.");
        }
        if (e.data.keynames) { const [a, b] = e.data.keynames.split("\n"); NOTEN = a.split("|"); SCALEN = (b || "").split("|"); }
        if (e.data.fninfo) FNINFO = e.data.fninfo.trim().split("\n").map((l) => { const q = l.split("|"); return { name: q[0], label: q[1], min: +q[2], max: +q[3] }; });
        if (e.data.trignames) { const [f, c] = e.data.trignames.split("\n"); FUNCS = f.split("|"); CONDS = (c || "").split("|"); }
        return;
      }      // the first message: only the names
      if (!model || !CAT) return;                         // the project itself, or the catalog of devices, has not arrived yet
      S = Object.assign(e.data, derive(model, sel.t, sel.c, e.data.lanes));      // the chosen clip, the session and the arrangement: from the page's own copy
      S.state = stateOf(e.data.state, model, CAT);
      S.seq = Uint8Array.from(model.tracks, (k) => { const d = find(k.devices, "seq"), y = d && CAT.byType.get(d.type); return y ? y.kind : 0; });     // which sequencer plays each track: the project's
      if (fixPitch) { fixPitch = false; lastPitch = tr(sel.t).type === 2 ? 36 + (model.tracks[sel.t].pad | 0) : 48; }     // a project just arrived: the note a new step gets
      if (S.cnames && !edit) { const q = S.cnames.split("\n").map((l) => l.split("|")); cnames = q.slice(0, 8); snames = q[8] || []; }
      const nm = (S.names || "").split("\n");
      if (nm.length >= 8 && !edit) names = nm.slice(0, 8);
      multiFollow(); zonesFollow(); strumMissed();
      selSync();                                          // what is chosen, in step with the engine's other clients and the Move's own controls
      fromModel();                                        // the devices' values, worded here from the page's copy of the project
      if (!drag) { inHand.clear(); layHand.clear(); }
      for (const h of inHand.values()) { const m = mapOfDv(h.dv), q = m && m.get(h.id); if (q) q.v = h.v; }     // a knob being dragged stands where the hand put it
      if (drag && recTurn && recArmed() && tr(sel.t).step !== recStep) {      // held still while Record is on: its lock goes on each step that plays (docs/M0-AUDIT.md 111)
        recStep = tr(sel.t).step;
        for (const h of inHand.values()) { const m = mapOfDv(h.dv), q = m && m.get(h.id); if (q && q.lock && LOCKDV.has(h.dv)) send("w_set", sel.t, h.dv, h.id, q.kind === 0 ? h.v : Math.round(q.min + h.v * (q.max - q.min))); }
      }
      if (now > 3000 && !drag) {                        // sounds the engine could not find: said once each time their number changes
        const ms = missingList(), n = ms.length;
        if (n !== missTold && !pendingKit && !kitBusy) { if (n && (missTold < 0 || n > missTold)) say(n + (n === 1 ? " SOUND IS MISSING: " : " SOUNDS ARE MISSING: ") + [...new Set(ms.map((r) => nameOf(r.ref)))].join(", ").slice(0, 60) + ". FILE > FIND MISSING SOUNDS."); missTold = n; }
      }
      inputWatch();                                     // the input is let go once no track hears it
      padWatch();                                       // a kit's pads struck since the last look, whatever struck them
      newWatch();                                       // a new clip being recorded: a bar more, or its end
      bakeWatch(); padBakeWatch(); grabWatch(); kitTryWatch();
      recWatch();                                       // a recording that began or ended since the last look
      if (pendingKit) {                                 // a kit just loaded: once the engine has said which of its sounds it could not find, the kit's own copies go in
        const k = pendingKit;
        if (now > k.until) pendingKit = null;
        else if (model.rev !== k.rev && ++k.seen >= 2) { pendingKit = null; feedSounds(k); }
      }
      if (pendingFit) {                                 // a built-in sound just put in an audio clip: now that its length is known, the clip is made to fit it
        const f = pendingFit;
        if (now > f.until) pendingFit = null;
        else if (sel.t === f.t && sel.c === f.c && S.live[1] > 0 && clipOf(model, f.t, f.c).au) { pendingFit = null; send("w_cliplen", f.t, f.c, fitSteps(S.live[1])); }
      }
      const T0 = tr(sel.t);                             // a step of the chosen clip that sounds: the pictures' playheads start
      if (T0.clip === sel.c && T0.step !== lastStep) {
        lastStep = T0.step;
        const row = Math.max(0, Math.min(NPAD - 1, lastPitch - 36));
        if (T0.step >= 0 && (T0.type === 2 ? padAt16(row, T0.step) : S.steps[4 + T0.step * 4])) trig = performance.now();
      }
    };
    if (ac) { node.connect(ac.destination); await ac.resume(); }
    if (KEEP) {                                         // the project this browser kept, and the sound files that were loaded into it
      const saved = await kvGet("project"), smp = await kvGet("samples");
      if (saved && saved.length > 2) {
        const copy = new Uint8Array(saved);
        node.port.postMessage({ load: copy, name: "", why: "restore" }, [copy.buffer]);
        for (const q of smp || []) {
          userSamples.set(q.t + ":" + q.slot, q);
          const data = new Float32Array(q.data);
          sendBack("w_sample", q.t, q.slot, data, q.name, q.ch, q.rate || 0);
        }
      }
    }
    if (KEEP && !engine) for (const k of (await kvGet("insts")) || []) { const q = await kvGet("inst:" + k); if (q && q.files) muKept.set(k, q); }     // the instruments MULTI was given in this browser
    muReady = true;
    if (!FRESH) {                                       // your presets and kits: this browser's, whichever project is open and wherever the engine is
      const lib = await kvGet("library");
      if (lib && Array.isArray(lib.presets) && Array.isArray(lib.kits)) { library = lib; marks(); userTags(); bopen["YOUR PRESETS"] = lib.presets.length > 0; bopen["YOUR KITS"] = lib.kits.length > 0; }
    }
    const vol = new URLSearchParams(location.search).get("vol");     // ?vol=0: start silent, for a quiet look
    if (vol !== null && !engine) send("w_master", Math.max(0, Math.min(100, +vol || 0)) / 100);
    select(0, 0);
    lastPitch = 36;                                     // track 1 is a kit
    view = "main";
  } catch (err) {
    failed = "COULD NOT START: " + String(err.message || err).slice(0, 60);
    starting = false; bootRunAt = -1;
  }
}

// ---------------------------------------------------------------- the top bar
const tr = (t) => { const o = 16 + t * 20, s = S.state; return { type: s[o], clip: s[o + 1], queued: s[o + 2], step: s[o + 3], meter: s[o + 4], used: s[o + 5], mute: s[o + 6], level: s[o + 7], engine: s[o + 8], preset: s[o + 9],
  ins: [s[o + 10], s[o + 11], s[o + 12], s[o + 13]], off: s[o + 14], solo: s[o + 15] & 1, pan: s[o + 16], sends: [s[o + 17], s[o + 18]], miss: ((s[o + 19] | 0) | ((s[o + 15] >> 1) << 16)) >>> 0 }; };     // (a missing sound: a bit a place, the second sixteen above the solo flag)
// ---------------------------------------------------------------- the project's sounds (docs/M0-AUDIT.md 21)
// A project points at its sounds. The engine says which it could not find (a bit a place); a starter sound plays
// there meanwhile, and the project goes on naming the one that is missing, so it can be found again.
const missing = (t, slot) => { const pad = slot < NPAD ? slot : slotPad(t, slot); return pad >= 0 && (tr(t).miss >>> pad & 1) === 1; };      // (a further layer's missing sound is told by its pad's bit)
function missingList() { return model ? refsOf(model).filter((r) => missing(r.t, r.slot)) : []; }
let missTold = -1;
// ---------------------------------------------------------------- what this browser keeps, and what it hands out
// The project is kept here a moment after every change, with the sound files loaded into it, so a reload carries on
// where it was. ?fresh in the address starts from the demo and keeps nothing.
let KEEP = !new URLSearchParams(location.search).has("fresh");
let dbp = null, dirty = false, fixPitch = false;
function db() {
  return dbp || (dbp = new Promise((ok, no) => {
    try { const r = indexedDB.open("feverdream", 1); r.onupgradeneeded = () => r.result.createObjectStore("kv"); r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error); } catch (e) { no(e); }
  }));
}
async function kvGet(k) { try { const d = await db(); return await new Promise((ok) => { const r = d.transaction("kv").objectStore("kv").get(k); r.onsuccess = () => ok(r.result); r.onerror = () => ok(undefined); }); } catch { return undefined; } }
async function kvPut(k, v) { try { const d = await db(); d.transaction("kv", "readwrite").objectStore("kv").put(v, k); } catch {} }
async function kvSet(k, v) { if (KEEP) await kvPut(k, v); }
// a track that reads one sound from its first place: a sampler, or a synth track whose instrument is ELASTICAT (docs/M0-AUDIT.md 103)
const smpLike = (T) => !!T && (T.type === 1 || (T.type === 0 && (T.devices ? T.devices.some((d) => d.role === "src" && d.type === 27) : T.engine === 5)));     // a sampler, or an ELASTICAT (device type 27, instrument 5): of the project's track, or of the engine's word on it
// the place of its sixteen an ELASTICAT's SAMPLE value names (docs/M0-AUDIT.md 110): what is shown, and what a load fills. 0 for any other track
const poolSlot = (t) => { const d = model && model.tracks[t] && model.tracks[t].type === 0 && find(model.tracks[t].devices, "src"); if (!d || d.type !== 27) return 0; const v = (d.p || {})[115]; return Math.max(0, Math.min(15, Math.round(v === undefined ? 1 : v) - 1)); };
const userSamples = new Map();                          // "track:slot" -> { t, slot, name, data }: the sound files loaded into pads and samplers
const keepSamples = () => kvSet("samples", [...userSamples.values()]);
function dropSample(t, slot) { if (userSamples.delete(t + ":" + slot)) keepSamples(); }
function dropSamples() { userSamples.clear(); keepSamples(); dirty = true; }
setInterval(() => { if (KEEP && dirty && node && S && !drag) { dirty = false; node.port.postMessage({ save: "auto" }); } }, 2500);
function gotProject(bytes, why) {
  if (why === "auto") { kvSet("project", bytes); return; }
  if (why === "export") { exportWav(bytes); return; }
  if (why === "bundle") { exportBundle(bytes); return; }
  if (why === "report") { saveReport(bytes); return; }
  hand(new Blob([bytes], { type: "application/json" }), "feverdream-project.json");
  say("SAVED AS FEVERDREAM-PROJECT.JSON, " + Math.round(bytes.length / 1024) + " KB. IT POINTS AT ITS SOUNDS. FILE > EXPORT WITH ITS SOUNDS PUTS THEM IN.");
}
// The project as one folder with every sound it plays inside it, zipped: something to give to another computer or
// to keep. A sound this page holds is written out; one the engine's host holds as a file is asked of the host.
async function exportBundle(bytes) {
  try {
    say("GATHERING THE PROJECT'S SOUNDS...");
    const proj = fromSnapshot(utf8.decode(bytes)), got = new Map();
    for (const r of refsOf(proj)) {
      const key = r.t + ":" + r.slot, mine = r.zone ? null : userSamples.get(key);
      if (r.zone && !engine) {                         // a ZONES' sound kept in this browser, under the name its zone gives it
        const z = await zoneData(r.ref);
        if (z) { const ch = z.ch === 2 ? 2 : 1, data = z.data.slice(0, z.n * ch); got.set(key, { file: fileFor(zName(r.ref), data), bytes: wavFloat(data, z.rate || 44100, ch) }); }
        continue;
      }
      if (mine && !missing(r.t, r.slot)) { const data = new Float32Array(mine.data); got.set(key, { file: fileFor(mine.name, data), bytes: wavFloat(data, 44100, mine.ch) }); continue; }
      if (!engine || (!r.zone && missing(r.t, r.slot))) continue;
      const res = await fetch("./sound/" + r.t + "/" + r.slot, { cache: "no-store" });
      if (res.ok) got.set(key, { file: r.ref.startsWith("proj:") ? r.ref.slice(5) : r.ref.replace(/^.*[\/\\]/, ""), bytes: new Uint8Array(await res.arrayBuffer()) });
    }
    const name = (proj.name || "feverdream-project").toLowerCase().replace(/[^a-z0-9-]+/g, "-").replace(/^-+|-+$/g, "") || "feverdream-project", b = bundle(bytes, got, name);
    hand(new Blob([b.zip], { type: "application/zip" }), name + ".zip");
    say("EXPORTED " + name.toUpperCase() + ".ZIP WITH " + b.kept + (b.kept === 1 ? " SOUND" : " SOUNDS") + " INSIDE, " + Math.round(b.zip.length / 1024) + " KB."
      + (b.lost.length ? " " + b.lost.length + " COULD NOT BE HAD AND " + (b.lost.length === 1 ? "IS" : "ARE") + " STILL ONLY POINTED AT: " + b.lost.map((r) => nameOf(r.ref)).join(", ").slice(0, 60) + "." : ""));
  } catch (err) { say("COULD NOT EXPORT: " + String(err.message || err).toUpperCase().slice(0, 60)); }
}
// the sounds of a bundle just opened, each into the places the project names it at
let bundleIn = null;
async function feedBundle(b) {
  let n = 0, bad = 0;
  for (const r of refsOf(b.model)) {
    const bytes = r.ref.startsWith("proj:") ? b.sounds.get(r.ref.slice(5)) : null;
    if (!bytes) continue;
    try {
      const s = await decodeSound(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength));
      if (r.zone) { const q = { data: s.data, n: s.n, ch: s.ch }; zoneSnd.set(r.ref, q); if (KEEP) kvPut("zsnd:" + r.ref, q); }       // a ZONES' sound: kept by its name, as a zone's own is
      else putSound(r.t, r.slot, s.data, nameOf(r.ref), s.ch, true);
      n++;
    } catch { bad++; }
  }
  say("OPENED WITH " + n + (n === 1 ? " SOUND" : " SOUNDS") + " FROM ITS OWN FOLDER." + (bad ? " " + bad + " COULD NOT BE READ." : ""));
}
// Unused sounds, let go. The engine empties the places nothing plays and its host deletes the stored files nothing
// names; this page lets go of its own copies of them. A file the project only points at is never touched.
function cleanSounds() {
  const gone = unusedOf(model), stale = [...userSamples.values()].filter((q) => { const T = model.tracks[q.t]; return (T.type === 0 && !smpLike(T) && !wavesLike(T)) || (T.type === 1 && q.slot > 0) || gone.some((r) => r.t === q.t && r.slot === q.slot); });
  send("w_clean");
  for (const q of stale) userSamples.delete(q.t + ":" + q.slot);
  keepSamples(); dirty = true;
  const n = Math.max(gone.length, stale.length);
  say(n ? n + (n === 1 ? " SOUND THAT NOTHING PLAYED WAS LET GO." : " SOUNDS THAT NOTHING PLAYED WERE LET GO.") + (engine ? " THEIR STORED FILES ARE DELETED FROM THE PROJECT'S FOLDER ON " + engineName() + "." : "")
    : "NOTHING TO CLEAN: EVERY SOUND THE PROJECT HOLDS IS PLAYED BY SOMETHING." + (engine ? " STORED FILES NOTHING NAMES WERE DELETED." : ""));
}
// Missing sounds, found again: sound files are chosen, and each goes into every place that misses a sound of its name.
async function findSounds(files) {
  const want = missingList();
  let n = 0;
  const left = new Set(want.map((r) => nameOf(r.ref)));
  for (const f of files) {
    const key = nameOf(f.name), places = want.filter((r) => nameOf(r.ref) === key);
    if (!places.length) continue;
    try { const s = await decodeSound(await f.arrayBuffer()); for (const r of places) { putSound(r.t, r.slot, s.data, key, s.ch, true); n++; } left.delete(key); } catch {}
  }
  say(n ? "FOUND " + n + (n === 1 ? " SOUND." : " SOUNDS.") + (left.size ? " STILL MISSING: " + [...left].join(", ").slice(0, 70) + "." : " NOTHING IS MISSING NOW.")
    : want.length ? "NONE OF THOSE FILES HAS THE NAME OF A MISSING SOUND. MISSING: " + [...left].join(", ").slice(0, 70) + "." : "NOTHING IS MISSING.");
}
// ---------------------------------------------------------------- recording sound (docs/M0-AUDIT.md 29)
// Into the chosen clip of an audio track: the input, or what Feverdream itself plays. The engine does the recording
// (core/rec.c) and says how it stands thirty times a second (S.live[6..11]); this page asks it to begin and end,
// opens this computer's input when that is what is recorded, and keeps its own copy of the result.
let mic = null, recSeen = null;
const recState = () => (S && S.live && S.live.length > 6 ? S.live[6] | 0 : 0);      // 0 nothing, 1 waiting for its bar, 2 recording, 3 ending at the bar, 4 and 5 being put away
const recOn = () => recState() >= 1 && recState() <= 3;
const recHere = (t, c) => recState() > 0 && (S.live[7] | 0) === t && (S.live[8] | 0) === c;
// Where a track's input comes from and when it is heard, as Live's Audio From and Monitor (docs/M0-AUDIT.md 126).
// An audio track records that input, with whatever other tracks are sent into it
const AF_WORD = ["EXT. IN", "EXT. IN L", "EXT. IN R", "RESAMPLING"], AF_SAY = ["THE INPUT", "THE INPUT'S LEFT", "THE INPUT'S RIGHT", "THE MIX"], MON_WORD = ["OFF", "IN", "AUTO"];
const afOf = (t) => (model && model.tracks[t] ? model.tracks[t].afrom | 0 : 0), monOf = (t) => (model && model.tracks[t] ? model.tracks[t].mon | 0 : 0);
const AF_NONE = 12;
const afWord = (t) => { const a = afOf(t); return a === AF_NONE ? "NO INPUT" : a < 4 ? AF_WORD[a] : (a - 3) + " " + trackName(a - 4); };
// where a track's sound and notes go: a bit a track, and the master unless it is taken away (docs/M0-AUDIT.md 136); a file from before names one track each
const outsOf = (k) => (k.outs !== undefined ? k.outs | 0 : (k.out | 0) ? 1 << ((k.out | 0) - 1) : 0);
const toMaster = (k) => (k.outs !== undefined ? !(k.nomst | 0) || !(k.outs | 0) : !(k.out | 0));
const evsOf = (k) => (k.evs !== undefined ? k.evs | 0 : (k.evto | 0) ? 1 << ((k.evto | 0) - 1) : 0);
const bitsOf = (m) => [0, 1, 2, 3, 4, 5, 6, 7].filter((i) => (m >> i) & 1);
const sentTo = (t) => (model ? model.tracks.map((k, i) => (i !== t && (outsOf(k) >> t) & 1 ? i : -1)).filter((i) => i >= 0) : []);
const recWords = (t) => {                               // what a recording into that track is made from, in words
  const a = afOf(t), s = sentTo(t).map((i) => trackName(i)).join(" AND "), own = a === AF_NONE ? "" : a >= 4 ? trackName(a - 4) : AF_SAY[a];
  return !s ? own || "NOTHING" : !own || (a <= 2 && monOf(t) === 0) ? s : own + " AND " + s;
};
const recNeedsMic = (t) => afOf(t) <= 2 && !(sentTo(t).length && monOf(t) === 0);
const recTip = () => recState() === 1 ? "Waiting for the next bar to record. Click to call it off" : recOn() ? "Recording sound into clip " + ((S.live[8] | 0) + 1) + " of " + trackName(S.live[7] | 0) + ". Click to end it" + (S.state[0] > 0 ? " at the coming bar" : "")
  : "Record " + recWords(sel.t).toLowerCase() + " into clip " + (sel.c + 1) + " of " + trackName(sel.t) + (S.state[0] > 0 ? ", from the next bar" : ", from now") + ". R";
function recPress() {                                   // the record button: sound on an audio track, the keys' notes on any other
  if (S && tr(sel.t).type === 3 || recOn()) audioRec();
  else send("w_rec", (S.state[8] & 2) > 0 ? 0 : 1);
}
// this computer's input, opened when a recording of it begins and let go when it ends: the browser asks the first time
async function micOpen() {
  if (mic) return true;
  if (!ac || !navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) { say("THIS BROWSER GIVES A PAGE NO INPUT. THE MIX CAN STILL BE RECORDED."); return false; }
  try {
    say("THE BROWSER IS ASKING WHETHER THIS PAGE MAY HEAR THE INPUT.");
    const stream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
    const src = ac.createMediaStreamSource(stream), set = stream.getAudioTracks()[0] && stream.getAudioTracks()[0].getSettings ? stream.getAudioTracks()[0].getSettings() : {};
    src.connect(node);                                  // into the engine only: it is not played back out
    // how late the input is against what is heard: the way out, the way in, and the block being made. The browser's own figures; nobody has measured them here
    mic = { stream, src, late: Math.max(0, Math.min(22050, Math.round(((ac.outputLatency || 0) + (ac.baseLatency || 0) + (set.latency || 0)) * 44100))) };
    return true;
  } catch { say("THE INPUT WAS NOT ALLOWED, OR THERE IS NONE. NOTHING IS RECORDED."); return false; }
}
function micClose() {
  if (!mic) return;
  try { mic.src.disconnect(); for (const k of mic.stream.getTracks()) k.stop(); } catch {}
  mic = null;
}
async function audioRec() {
  const st = recState(), t = sel.t, c = sel.c, playing = S.state[0] > 0;
  if (st >= 1 && st <= 3) {
    send("w_audiorec", S.live[7] | 0, S.live[8] | 0, 0);
    return say(st === 1 ? "NOT RECORDING AFTER ALL." : recSeen && recSeen.pad >= 0 ? "THE RECORDING HAS ENDED." : playing ? "THE RECORDING ENDS AT THE COMING BAR, AND ITS CLIP PLAYS ON." : "THE RECORDING HAS ENDED.");
  }
  if (st >= 4) return say("THE LAST RECORDING IS STILL BEING PUT AWAY. TRY AGAIN IN A MOMENT.");
  if (tr(t).type !== 3) return say(trackName(t) + " IS NOT AN AUDIO TRACK. SOUND IS RECORDED INTO AN AUDIO TRACK'S CLIP.");
  const from = 4, needs = recNeedsMic(t);            // what comes into the track: its Audio From, and what is sent to it
  let late = 0;
  if (needs && !engine) {                            // the input is this computer's
    if (!(await micOpen())) return;
    late = mic.late;
  }
  send("w_audiorec", t, c, 1, from, late);
  say("RECORDING " + recWords(t) + " INTO CLIP " + (c + 1) + " OF " + trackName(t) + (playing ? " FROM THE NEXT BAR. PRESS RECORD AGAIN TO END AT A BAR." : ". PRESS RECORD AGAIN TO END.")
    + (needs && engine ? " THE INPUT IS " + engineName() + "'S OWN." : ""));
}
// A new clip, recorded (docs/M0-AUDIT.md 51). An armed track's empty slots carry a record button, as Live's do. On
// an audio track it begins the recording of sound that the record button begins, into that slot. On any other it
// launches the empty clip and switches record on: what is played is written into it, and the clip grows a bar at a
// time for as long as the recording goes on, one bar always ready ahead of the playhead. Ended, the clip is cut to
// the bar it had reached, and plays on.
let recNew = null;                                      // { t, c, seen, at, step, grew }: the clip of notes being recorded
const recSlot = (t, k) => (recNew && recNew.t === t && recNew.c === k) || (tr(t).type === 3 && recHere(t, k) && recOn());
function recordClip(t, k) {
  const T = tr(t);
  if (recNew) recordEnd();
  select(t, k);
  if (T.type === 3) return audioRec();
  if (S.seq[t] === 2) return say(trackName(t) + " IS PLAYED BY TUMBLE, WHICH HAS NO STEPS TO RECORD INTO. SWAP ITS SEQUENCER FOR STEP" + (T.type === 2 ? " OR LANES" : "") + " FIRST.");
  recNew = { t, c: k, seen: false, at: performance.now(), step: -1, grew: 0 };
  send("w_cliplen", t, k, 16);
  send("w_launch", t, k); send("w_rec", 1);
  say("RECORDING A NEW CLIP IN SLOT " + (k + 1) + " OF " + trackName(t) + (S.state[0] > 0 ? ", FROM THE NEXT BAR" : "") + ". PLAY: IT GROWS A BAR AT A TIME. CLICK ITS BUTTON, OR RECORD, TO END.");
}
function recordEnd(why) {                               // cut to the bar reached; the clip plays on
  const q = recNew;
  if (!q) return;
  recNew = null;
  if ((S.state[8] & 2) > 0) send("w_rec", 0);
  const cl = clipOf(model, q.t, q.c), bars = Math.max(1, Math.floor(Math.max(0, q.step) / 16) + 1), n = cl.notes.length;
  if (cl.len !== bars * 16) send("w_cliplen", q.t, q.c, bars * 16);
  say(!q.seen ? "THE RECORDING NEVER BEGAN." : n ? "RECORDED " + bars + (bars === 1 ? " BAR" : " BARS") + ", " + n + (n === 1 ? " NOTE" : " NOTES") + ", INTO CLIP " + (q.c + 1) + " OF " + trackName(q.t) + (why ? ". " + why : ". IT PLAYS ON.")
    : "NOTHING WAS PLAYED: SLOT " + (q.c + 1) + " OF " + trackName(q.t) + " IS STILL EMPTY.");
}
function newWatch() {                                   // each look at what the engine is doing
  const q = recNew;
  if (!q || !model) return;
  const T = tr(q.t), on = T.clip === q.c, rec = (S.state[8] & 2) > 0, playing = S.state[0] > 0, t = performance.now();
  if (on && playing && T.step >= 0) { q.seen = true; q.step = Math.max(q.step, T.step); }
  if (q.seen && !playing) return recordEnd("THE CLOCK STOPPED.");
  if (q.seen && !rec) return recordEnd();
  if (q.seen && !on) return recordEnd("ANOTHER CLIP PLAYS NOW.");
  if (!q.seen && t - q.at > 8000 && T.queued !== q.c) return recordEnd();
  const len = clipOf(model, q.t, q.c).len;
  if (on && T.step >= len - 16 && len < 256 && t - q.grew > 400) { q.grew = t; send("w_cliplen", q.t, q.c, len + 16); }      // the last bar there is: one more
}
// What the engine says of its recorder, looked at each time it says it: a recording that has ended is told, the input
// let go, and with the engine in this page its sound fetched, since nothing else holds it
function recWatch() {
  const st = recState();
  if (st >= 1 && st <= 3 && !recSeen) { const t = S.live[7] | 0, c = S.live[8] | 0; recSeen = { t, c, was: JSON.stringify(clipOf(model, t, c).au || null), pad: padRecAsk && padRecAsk.t === t ? padRecAsk.pad : -1 }; padRecAsk = null; }
  if (st === 0 && mic && !(model && model.tracks.some((k) => k.ain))) micClose();     // unless a track is hearing it
  if (st !== 0 || !recSeen) return;
  const { t, c, was } = recSeen, q = clipOf(model, t, c), au = q.au, rpad = recSeen.pad;
  recSeen = null;
  if (rpad >= 0) {                                      // into a kit's pad: the pad holds it now, and with the engine in this page its sound is fetched
    say("RECORDED INTO PAD " + (rpad + 1) + " OF " + trackName(t) + (engine ? ". IT IS STORED IN THE PROJECT'S FOLDER ON " + engineName() + "." : ". EDIT > UNDO BRINGS BACK WHAT THE PAD HELD."));
    dirty = true; resyncAt = performance.now() + 300;
    if (!engine) node.port.postMessage({ sound: { t, slot: rpad } });
    return;
  }
  if (!au || JSON.stringify(au) === was) return say("NOTHING WAS RECORDED.");
  const bars = q.len / 16;
  say("RECORDED " + (bars >= 1 && Number.isInteger(bars) ? bars + (bars === 1 ? " BAR" : " BARS") : q.len + (q.len === 1 ? " STEP" : " STEPS")) + " INTO CLIP " + (c + 1) + " OF " + trackName(t)
    + (engine ? ". IT IS STORED IN THE PROJECT'S FOLDER ON " + engineName() + "." : ". EDIT > UNDO TAKES IT OUT AGAIN."));
  dirty = true;
  if (!engine) node.port.postMessage({ sound: { t, slot: au[0] - 1 } });
}
function gotSound(q) {
  if (!q.data || q.data.length < 2 || !model) return;
  const kd = !model.tracks[q.t].devices ? null : smpLike(model.tracks[q.t]) ? find(model.tracks[q.t].devices, "src") : model.tracks[q.t].devices.find((d) => (d.role === "pad" || d.role === "layer") && d.at === q.slot), ref = (model.tracks[q.t].sounds || [])[q.slot] || (kd && kd.path) || "";      // (a kit's pad, baked: its device names the sound)
  userSamples.set(q.t + ":" + q.slot, { t: q.t, slot: q.slot, name: nameOf(ref) || "REC", data: q.data, ch: q.ch === 2 ? 2 : 1 });
  keepSamples(); dirty = true;
}
// ---------------------------------------------------------------- your presets and kits (js/library.js, docs/M0-AUDIT.md 28)
// A preset is one synth's or one effect's settings under a name; a kit is a Drum Rack whole. They are a person's own,
// not a project's: this browser keeps them whichever project is open and wherever the engine runs, and they go into
// a project by a command. EDIT saves one, the browser lists them, FILE hands the whole library out as one file.
let library = { presets: [], kits: [] }, pendingKit = null, kitBusy = false;
const keepLibrary = () => { if (!FRESH) kvPut("library", library); };
const trackName = (t) => names[t] || "TRACK " + (t + 1);
const chosenEffect = () => seldev.startsWith("ins") && !showMaster ? +seldev.slice(3) : -1;
// A preset's or a kit's sound. A sound only this page or the project's own folder holds would be lost with the
// project, so a copy travels with the preset; a file somewhere else on the engine's computer is pointed at.
// Gives { name, wav }, or "points" for a file that is pointed at, or null when the sound is missing or cannot be had.
async function gatherSound(t, slot, ref) {
  const mine = userSamples.get(t + ":" + slot);
  if (missing(t, slot)) return null;
  if (mine) return { name: mine.name, wav: wavFloat(new Float32Array(mine.data), 44100, mine.ch) };
  if (!/^(page|proj):/.test(ref)) return "points";
  try {
    const res = engine ? await fetch("./sound/" + t + "/" + slot, { cache: "no-store" }) : null;
    return res && res.ok ? { name: nameOf(ref), wav: new Uint8Array(await res.arrayBuffer()) } : null;
  } catch { return null; }
}
// The chosen effect's preset, else the track's instrument's: its synth, its sampler, or on a kit the chosen pad's
// device. Its name is asked first. place: an effect's place, or -1 for the instrument
function savePresetAsk(place = chosenEffect()) {
  const t = sel.t, pad = curSlot(t), p = model && presetOf(model, t, place, CAT, "", pad);      // (pad: the place of the chosen pad's chosen layer)
  if (!p) return say(tr(t).type === 3 ? "AN AUDIO TRACK'S PLAYER HAS NO PRESET TO SAVE. CHOOSE ONE OF ITS EFFECTS." : "THERE IS NOTHING THERE TO SAVE.");
  const base = p.kind === "effect" || p.kind === "midi" ? p.device : p.kind === "pad" ? soundName(CAT, (slotDev(t, pad) || {}).path) || p.device : devName(t) || trackName(t);
  rename(t, ...devNameAt(), { save: place, pad, def: freeName(base, library.presets.filter((q) => q.device === p.device).map((q) => q.name)), what: p.device + " PRESET" });
}
function saveKitAsk(chain = false) {                   // a kit: the drum rack alone; a chain: the rack and the track's effects (docs/M0-AUDIT.md 138)
  const t = sel.t;
  if (chain && tr(t).type === 0) return saveChainAsk(t);       // a synth's chain: its instrument with the track's effects (139)
  if (tr(t).type !== 2) return say(trackName(t) + " IS NOT A KIT. A KIT IS A DRUM RACK: ITS PADS" + (chain ? "; A RACK IS A KIT WITH THE TRACK'S EFFECTS, MIDI EFFECTS, MODULATORS AND MACROS." : "."));
  rename(t, ...devNameAt(), { save: chain ? "chain" : "kit", def: freeName(devName(t) || trackName(t), library.kits.filter((q) => kitKind(q.text).chain === chain).map((q) => q.name)), what: chain ? "RACK" : "KIT" });
}
// A synth's chain (docs/M0-AUDIT.md 139): the instrument and the track's effects, kept as one, among your chains
const isChain = (p) => kitKind(p.text).chain;
function saveChainAsk(t) {
  const p = model && chainOf(model, t, CAT, "");
  if (!p) return say("THERE IS NOTHING THERE TO SAVE.");
  rename(t, ...devNameAt(), { save: "synthchain", def: freeName(devName(t) || trackName(t), library.presets.filter((q) => isChain(q) && q.device === p.device).map((q) => q.name)), what: p.device + " RACK" });
}
async function saveChain(t, name) {
  const p = model && chainOf(model, t, CAT, name);
  if (!p) return say(trackName(t) + " IS NOT A SYNTH TRACK NOW.");
  const entry = { name: p.name, kind: "chain", device: p.device, text: p.text }, got = p.ref ? await gatherSound(t, p.slot, p.ref) : "points";
  if (got && got.wav) entry.sound = got;
  for (const r of p.refs || []) { const g2 = await gatherSound(t, r.slot, r.ref); if (g2 && g2.wav) (entry.sounds = entry.sounds || []).push({ slot: r.slot, ...g2 }); }      // an ELASTICAT's other sounds
  const had = library.presets.some((q) => sameName(q.name, entry.name) && q.device === entry.device && isChain(q)), n = tr(t).ins.filter((q) => q).length;
  merge(library, { presets: [entry], kits: [] }); keepLibrary();
  send("w_devname", t, entry.name);                     // the instrument is called what it was saved as
  browseTo("RACKS"); bsel = entry.device + " chain" + entry.name;
  say((had ? "REPLACED YOUR RACK " : "SAVED YOUR RACK ") + entry.name + ": " + entry.device + " WITH " + (n || "NO") + (n === 1 ? " EFFECT" : " EFFECTS") + (got === null ? ". ITS SOUND IS MISSING AND IS NOT IN IT." : ". IT IS IN THE BROWSER, UNDER YOUR RACKS" + (FRESH ? ", UNTIL THIS PAGE IS CLOSED." : ".")));
}
async function savePreset(t, place, name, pad = 0) {
  const p = presetOf(model, t, place, CAT, name, pad);
  if (!p) return say("THERE IS NOTHING THERE TO SAVE NOW.");
  const entry = { name: p.name, kind: p.kind, device: p.device, text: p.text }, got = p.ref ? await gatherSound(t, p.slot, p.ref) : "points";
  if (got && got.wav) entry.sound = got;
  for (const r of p.refs || []) { const g2 = await gatherSound(t, r.slot, r.ref); if (g2 && g2.wav) (entry.sounds = entry.sounds || []).push({ slot: r.slot, ...g2 }); }      // an ELASTICAT's other sounds
  const had = library.presets.some((q) => sameName(q.name, entry.name) && q.device === entry.device);
  merge(library, { presets: [entry], kits: [] }); keepLibrary();
  if (p.kind === "instrument" || p.kind === "sampler") send("w_devname", t, entry.name);      // the instrument is called what it was saved as
  browseTo("PRESETS"); bsel = entry.device + " preset" + entry.name;
  say((had ? "REPLACED YOUR " : "SAVED YOUR ") + entry.device + " PRESET " + entry.name + (entry.sound ? " WITH ITS SOUND" : "") + (got === null ? ". ITS SOUND IS MISSING AND IS NOT IN IT." : ". IT IS IN THE BROWSER, UNDER YOUR PRESETS" + (FRESH ? ", UNTIL THIS PAGE IS CLOSED." : ".")));
}
async function saveKit(t, name, chain = false) {
  const k = kitOf(model, t, name, chain), sounds = [], what = chain ? "RACK" : "KIT";
  if (!k) return say(trackName(t) + " IS NOT A KIT.");
  let lost = 0;
  for (const r of k.refs) { const got = await gatherSound(t, r.slot, r.ref); if (got && got.wav) sounds.push({ slot: r.slot, ...got }); else if (got === null) lost++; }
  const one = { name: k.name, text: k.text, sounds }, had = library.kits.some((q) => sameName(q.name, one.name) && kitKind(q.text).chain === chain);
  merge(library, { presets: [], kits: [one] }); keepLibrary();
  send("w_devname", t, one.name);                       // the rack is called what it was saved as
  browseTo(chain ? "RACKS" : "KITS"); bsel = (chain ? "your rack" : "your kit") + one.name;
  say((had ? "REPLACED YOUR " : "SAVED YOUR ") + what + " " + one.name + (chain ? ((n) => ", WITH " + (n || "NO") + (n === 1 ? " EFFECT" : " EFFECTS"))(tr(t).ins.filter((q) => q).length) : "") + (sounds.length ? " WITH " + sounds.length + (sounds.length === 1 ? " SOUND" : " SOUNDS") + " OF ITS OWN" : "")
    + (lost ? ". " + lost + (lost === 1 ? " OF ITS SOUNDS IS MISSING AND IS NOT IN IT." : " OF ITS SOUNDS ARE MISSING AND ARE NOT IN IT.") : ". IT IS IN THE BROWSER, UNDER YOUR " + what + "S" + (FRESH ? ", UNTIL THIS PAGE IS CLOSED." : ".")));
}
// What a preset is for, as this engine knows it: the device installed here by that name, else what the preset said
// when it was saved. kind: "instrument" (a synth), "sampler", "pad" (a kit pad's sampler or drum synth) or "effect"
function presetFor(p) {
  const info = presetInfo(p.text), y = info && ((info.uid && CAT.types.find((q) => q.uid === info.uid)) || (!info.uid && CAT.byType.get(info.type)));
  return y ? { device: y.name, kind: isChain(p) ? "chain" : y.cat === "pad" ? "pad" : y.cat === "midi" ? "midi" : y.cat !== "instrument" ? "effect" : y.type === 19 ? "sampler" : "instrument", here: true, path: info.path }
    : { device: p.device || (info && info.uid) || "DEVICE", kind: p.kind || "effect", here: false, path: "" };
}
// the sound a preset carries, to be handed to the place it went to once the engine has said it could not find it
const carried = (p, f, slot) => p.sound && f.path ? [{ slot, path: f.path, name: p.sound.name, wav: p.sound.wav }] : [];
const presetPool = (p) => { try { const j = JSON.parse(p.text); return Array.isArray(j.pool) ? j.pool : null; } catch { return null; } };      // an ELASTICAT's preset: its sixteen sounds by place, or null
function loadPreset(p, t) {
  const T = tr(t), f = presetFor(p);
  if (!f.here) return say("YOUR " + (isChain(p) ? "RACK " : "PRESET ") + p.name + " IS FOR " + String(f.device).toUpperCase() + ", A DEVICE THAT IS NOT INSTALLED HERE.");
  if (f.kind === "chain") return loadChain(p, t, f);
  if (f.kind === "midi") {                              // a MIDI effect's: into the chosen one if it is that kind; else one more at the end of the zone
    if (T.type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: IT HAS NO NOTES FOR A MIDI EFFECT.");
    let at = -1;
    if (t === sel.t && chosenMfx() >= 0) { const d = find(model.tracks[t].devices, "midi", chosenMfx()), y = d && CAT.byType.get(d.type); if (y && y.name === f.device) at = d.at; }
    if (at < 0 && mfxOf(t).length >= 4) return say(trackName(t) + " HAS FOUR MIDI EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST, OR CHOOSE ITS " + f.device + ".");
    send("w_presetload", t, at < 0 ? -1 : 64 + at, p.text);
    return say(at >= 0 ? "LOADED YOUR PRESET " + p.name + " INTO THE " + f.device + " OF " + trackName(t) + "." : "ADDED " + f.device + " TO " + trackName(t) + " WITH YOUR PRESET " + p.name + ".");
  }
  if (f.kind === "pad" || f.kind === "sampler") {       // a kit's pad, or a sampler: the device, its values and its sound
    const isPad = f.kind === "pad", slot = isPad ? (t === sel.t ? curSlot(t) : 0) : 0;
    if (!isPad && T.type === 4) { send("w_tracktype", t, 1, 0); seldev = ""; }      // a sampler's preset on a track with no instrument: the sampler first
    else if (T.type !== (isPad ? 2 : 1)) return say(trackName(t) + (isPad ? " IS NOT A KIT. A PAD'S PRESET GOES ON A KIT'S PAD." : " IS NOT A SAMPLER TRACK. A SAMPLER'S PRESET GOES ON ONE."));
    userSamples.delete(t + ":" + slot); keepSamples();  // the sound that place had is not this preset's
    send("w_presetload", t, isPad ? slot : -1, p.text);
    pendingKit = { t, name: p.name, what: "PRESET", wants: carried(p, f, slot), rev: model.rev, seen: 0, until: now + 4000 };
    return say("LOADED YOUR PRESET " + p.name + (isPad ? " ON " + slotWords(t, slot) + " OF " : " ON ") + trackName(t) + ".");
  }
  if (f.kind === "instrument") {
    if (T.type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: ITS CLIPS ARE SOUND, AND IT HAS NO INSTRUMENT TO REPLACE.");
    if (T.type !== 0) {                                 // no instrument yet, a sampler or a kit: it becomes that instrument first, as an instrument dropped there does
      const ei = ENGINES.indexOf(f.device);
      if (ei < 0) return say(f.device + " IS NOT AN INSTRUMENT THAT CAN BE PUT ON " + trackName(t) + ".");
      send("w_tracktype", t, 0, ei + 1); seldev = "";
    }
    const pool = f.device === "ELASTICAT" ? presetPool(p) : null;
    if (f.device === "ELASTICAT" && (f.path || pool)) { for (let k = pool ? 15 : 0; k >= 0; k--) userSamples.delete(t + ":" + k); keepSamples(); }      // it names the sounds it reads: the ones those places had are not this preset's
    send("w_presetload", t, -1, p.text);
    if (f.device === "ELASTICAT" && (f.path || pool)) pendingKit = { t, name: p.name, what: "PRESET", wants: [...carried(p, f, 0), ...(pool ? (p.sounds || []).map((q) => ({ slot: q.slot, path: pool[q.slot], name: q.name, wav: q.wav })).filter((q) => q.path) : [])], rev: model.rev, seen: 0, until: now + 4000 };
    return say("LOADED YOUR PRESET " + p.name + " ON " + trackName(t) + ": " + f.device + ".");
  }
  let at = -1;                                          // into the chosen effect if it is that kind of effect; else one more at the end of the chain
  if (t === sel.t && chosenEffect() >= 0) { const d = find(model.tracks[t].devices, "ins", chosenEffect()), y = d && CAT.byType.get(d.type); if (y && y.name === f.device) at = d.at; }
  if (at < 0 && T.ins.indexOf(0) < 0) return say(trackName(t) + " HAS FOUR EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST, OR CHOOSE ITS " + f.device + ".");
  send("w_presetload", t, at, p.text);
  say(at >= 0 ? "LOADED YOUR PRESET " + p.name + " INTO THE " + f.device + " OF " + trackName(t) + "." : "ADDED " + f.device + " TO " + trackName(t) + " WITH YOUR PRESET " + p.name + ".");
}
// A synth's chain onto a synth track (docs/M0-AUDIT.md 139): its instrument, and its effects in place of the track's,
// as one step of undo. A track with no instrument becomes a synth first, as one with an instrument's preset does
function loadChain(p, t, f = presetFor(p)) {
  const T = tr(t);
  if (T.type !== 0 && !f.convert) {                    // another kind of track: asked first (7.4); an empty one is simply made a synth track
    if (T.type === 4) return loadChain(p, t, { ...f, convert: true });
    return ask("LOAD RACK " + p.name, rackWords(t, T.type, p.name, "A SYNTH", "A KIT'S NOTES PLAY THE SYNTH'S KEYS."), "CONVERT", () => loadChain(p, t, { ...f, convert: true }));
  }
  const pool = f.device === "ELASTICAT" ? presetPool(p) : null;
  if (f.device === "ELASTICAT" && (f.path || pool)) { for (let k = pool ? 15 : 0; k >= 0; k--) userSamples.delete(t + ":" + k); keepSamples(); }
  send("w_presetload", t, -1, p.text, true, T.type !== 0);
  if (f.device === "ELASTICAT" && (f.path || pool)) pendingKit = { t, name: p.name, what: "RACK", wants: [...carried(p, f, 0), ...(pool ? (p.sounds || []).map((q) => ({ slot: q.slot, path: pool[q.slot], name: q.name, wav: q.wav })).filter((q) => q.path) : [])], rev: model.rev, seen: 0, until: now + 4000 };
  say("LOADED YOUR RACK " + p.name + " ON " + trackName(t) + ": " + f.device + ", WITH ITS DEVICES AND MACROS. UNDO BRINGS BACK WHAT IT HAD.");
}
// A kit onto a kit track: its pads and effects in place of the track's, its clips, sequencer and mix kept. The engine
// keeps the track as it was, its sounds too, as one step of undo (docs/M0-AUDIT.md 99), so nothing is asked first
// (docs/M0-AUDIT.md 133); undo brings back the pads it had, and this page fetches their sounds again (padsResync)
// the question a rack asks of a track of another kind (7.4)
function rackWords(t, type, name, is, notes) {
  const was = ["A SYNTH", "A SAMPLER", "A KIT", "AN AUDIO TRACK"][type] || "EMPTY";
  return "TRACK " + (t + 1) + " IS " + was + ". YOUR RACK " + name + " IS " + is + ". CONVERT THE TRACK? ITS CLIPS STAY; " + (type === 3 ? "ITS RECORDINGS STAY IN THE PROJECT BUT ARE NOT PLAYED. " : notes) + " UNDO BRINGS IT ALL BACK.";
}
function kitPut(k, t, chain = false) {                  // chain: with its effects, in place of the track's; else they stay (docs/M0-AUDIT.md 138)
  const pads = JSON.parse(k.text).devices.filter((d) => d.role === "pad" || d.role === "layer");
  for (let s = 0; s < NSLOT; s++) userSamples.delete(t + ":" + s);     // the sounds loaded into the pads it had are not this kit's
  keepSamples();
  send("w_kitload", t, k.text, chain, tr(t).type !== 2);
  pendingKit = { t, name: k.name, what: "KIT", whose: k.move ? "THE MOVE'S" : "YOUR", wants: (k.sounds || []).map((q) => ({ slot: q.slot, path: (pads.find((d) => d.at === q.slot) || {}).path, name: q.name, wav: q.wav })).filter((q) => q.path),
    rev: model.rev, seen: 0, until: now + 4000 };
}
function loadKit(k, t, chain = false, convert = false) {
  if (tr(t).type !== 2 && !(chain && convert)) {       // a kit's rack on another kind of track: asked first, an empty one simply made a kit track (7.4)
    if (!chain) return say(trackName(t) + " IS NOT A KIT. A KIT GOES ON A KIT TRACK.");
    if (tr(t).type === 4) return loadKit(k, t, chain, true);
    return ask("LOAD RACK " + k.name, rackWords(t, tr(t).type, k.name, "A KIT", "ITS NOTES PLAY THE PADS THEY FALL ON."), "CONVERT", () => loadKit(k, t, chain, true));
  }
  kitSeq++;
  const words = "LOADED " + (k.move ? "THE MOVE'S" : "YOUR") + (chain ? " RACK " : " KIT ") + k.name + " ON " + trackName(t) + (chain ? ", WITH ITS DEVICES AND MACROS. UNDO BRINGS BACK THE PADS AND DEVICES IT HAD." : ": ITS EFFECTS STAYED. UNDO BRINGS BACK THE PADS IT HAD.");
  if (kitTry && kitTry.t === t && kitTry.name === k.name && kitTry.chain === chain) { kitTryEnd(true); return say(words); }      // the one being heard: kept as it is
  kitTryEnd(true, true);                                // another being heard: taken off, and what plays goes on playing
  kitPut(k, t, chain);
  say(words);
}
// A kit heard before it is kept (docs/M0-AUDIT.md 133, 134), as the Move's list of kits does it (docs/M0-AUDIT.md
// 99): a kit chosen in the browser, by a click or the arrow keys, is put on the chosen kit track and heard there, with
// the track's own clip, its sequencer and the song around it. The clip is launched if the track plays none, and the
// clock started if it is stopped, once for as long as kits are being heard (kitHear), so one kit after another plays
// on. Kept: a double-click, Enter, LOAD, a drag, or a value of the track changed. Put back as it was: the same kit
// clicked again, Escape, anything else chosen in the browser, the browser shut or another track chosen; then the clock
// stops again if it was started for it. Taking a kit off is an undo the engine does only while it is still its newest
// step (UNDO, b 1), so an edit made meanwhile keeps it on. The rack says PREVIEW while one is heard
let kitTry = null, kitHear = null, kitSeq = 0;         // kitTry: { key, t, name }, the kit on the track now; kitHear: { t, key, started, launched, go }, kits being heard
const kitHearing = (t) => !!kitTry && kitTry.t === t;
function kitTryUndo() {                                  // the kit on the track taken off, if it is still the newest step
  const k = kitTry;
  kitTry = null;
  if (k) { send("w_kittryback", k.t); resyncAt = performance.now() + 300; }
}
function kitTryEnd(keep, playOn = false) {               // kits are no longer being heard: kept, or the track put back as it was
  const h = kitHear;
  if (keep) kitTry = null; else kitTryUndo();
  kitHear = null;
  if (!h || keep || playOn || !h.go) return;
  if (h.started) send("w_play", 0); else if (h.launched) send("w_launch", h.t, -1);
}
async function kitTryOn(it) {
  const t = sel.t, key = it.kind + it.label, seq = ++kitSeq;
  if (tr(t).type !== 2) { kitTryEnd(false); return say(it.label + ": CHOOSE A KIT TRACK TO HEAR IT THERE. DOUBLE-CLICK OR DRAG TO LOAD IT."); }
  if (kitHear && kitHear.t !== t) kitTryEnd(false);
  if (!kitHear) kitHear = { t, started: !(S.state[0] > 0), launched: tr(t).clip < 0, go: false };
  kitHear.key = key;
  kitTryUndo();                                         // the one heard before: off, while what plays goes on
  const k = await it.kit();
  if (!k || seq !== kitSeq || !kitHear || bsel !== key || sel.t !== t || tr(t).type !== 2) return;     // something else chosen meanwhile
  kitPut(k, t, !!it.chain);
  kitTry = { key, t, name: k.name, chain: !!it.chain };
  if (!kitHear.go) {                                    // the first heard: the clip, and the clock if it was stopped
    kitHear.go = true;
    if (kitHear.launched) send("w_launch", t, sel.c); else if (kitHear.started) send("w_play", 1);
  }
  say("HEARING " + (k.move ? "THE MOVE'S" : "YOUR") + (it.chain ? " RACK " : " KIT ") + k.name + " ON " + trackName(t) + ".");
}
function kitTryCancel(unchoose = true) {                 // the same kit clicked again, or Escape: the track as it was
  const h = kitHear;
  if (!h) return false;
  if (unchoose) bsel = "";
  kitTryEnd(false);
  say(trackName(h.t) + " HAS ITS OWN PADS AGAIN.");
  return true;
}
// The arrow keys in the browser's list (docs/M0-AUDIT.md 134), as in Live's: up and down choose the row before and
// after, which is heard as a click would make it heard (a kit on the kit track); Enter loads it, as a double-click
function browKey(key) {
  const rows = browList.filter((it) => !it.head && it.enter === undefined && !it.act);
  if (!rows.length) return;
  const i = rows.findIndex((it) => it.kind + it.label === bsel);
  if (key === "Enter") { if (i >= 0) rows[i].load(sel.t); return; }
  const j = i < 0 ? 0 : Math.max(0, Math.min(rows.length - 1, i + (key === "ArrowDown" ? 1 : -1)));
  if (j === i) return say(rows[i].label + " IS THE " + (key === "ArrowDown" ? "LAST" : "FIRST") + " IN THE LIST.");
  const it = rows[j];
  bsel = bkeep = it.kind + it.label;
  if (!(it.kit && ui.hear !== false)) say(it.label + ", " + it.kind + (it.tag ? ", " + it.tag : "") + ".");
  hearChoose(it, ui.hear !== false);
}
function kitTryWatch() {                                 // anything else chosen, the browser shut or another track chosen: the track as it was
  if (kitHear && (bsel !== kitHear.key || !ui.bopen || (ui.bcat !== "KITS" && ui.bcat !== "RACKS") || sel.t !== kitHear.t)) kitTryCancel(false);
}
// A kit's or a preset's own sounds, each into the place that names it and that the engine could not find a sound for
async function feedSounds(f) {
  const t = f.t, L = model.tracks[t].devices, at = (slot) => model.tracks[t].type === 0 ? { path: poolOf(model.tracks[t])[slot] } : smpLike(model.tracks[t]) ? find(L, "src") : slotDev(t, slot);      // (an ELASTICAT: the place of its sixteen)
  let n = 0, bad = 0;
  kitBusy = true;
  try {
    for (const s of f.wants) {
      const have = at(s.slot);
      if (!have || have.path !== s.path || !missing(t, s.slot)) continue;
      try {
        const raw = wavRead(s.wav), w = raw && raw.rate === 44100 ? raw : ac ? await decodeSound(s.wav.buffer.slice(s.wav.byteOffset, s.wav.byteOffset + s.wav.byteLength)) : raw;
        if (w) { putSound(t, s.slot, w.data, s.name, w.ch, true); n++; } else bad++;
      } catch { bad++; }
    }
  } finally { kitBusy = false; }
  if (n || bad) say("LOADED " + (f.whose || "YOUR") + " " + f.what + " " + f.name + " ON " + trackName(t) + " WITH " + (n === 1 && f.what === "PRESET" ? "ITS SOUND." : n + (n === 1 ? " SOUND" : " SOUNDS") + " OF ITS OWN.") + (bad ? " " + bad + " COULD NOT BE READ." : ""));
}
// Your presets and kits that could stand in a device's place: a list's rows. key: the device's place in the chain
function presetsFor(key) {
  const t = sel.t, T = tr(t);
  if (!model || !CAT) return [];
  if (key === "rack") return [...library.kits.filter((k) => !kitKind(k.text).chain).map((k) => ({ label: "YOUR KIT  " + k.name, tip: "Your kit " + k.name + ": its pads in place of these; the track's effects stay. Undo brings these back", pick: () => setTimeout(() => loadKit(k, t), 0) })),
    ...library.kits.filter((k) => kitKind(k.text).chain || kitKind(k.text).fx).map((k) => ({ label: "YOUR RACK  " + k.name, tip: "Your rack " + k.name + ": its pads, effects, MIDI effects, modulators and macros in place of these and the track's. Undo brings these back", pick: () => setTimeout(() => loadKit(k, t, true), 0) }))];
  const want = key.startsWith("ins") ? "effect" : key.startsWith("mfx") ? "midi" : key !== "sound" ? "" : T.type === 2 ? "pad" : T.type === 1 ? "sampler" : T.type === 0 ? "instrument" : "";
  if (!want) return [];
  const here = want === "effect" ? find(model.tracks[t].devices, "ins", +key.slice(3)) : want === "midi" ? find(model.tracks[t].devices, "midi", +key.slice(3)) : null, dev = here && CAT.byType.get(here.type) ? CAT.byType.get(here.type).name : "";
  return [...library.presets.map((p) => [p, presetFor(p)]).filter(([, f]) => f.here && f.kind === want && ((want !== "effect" && want !== "midi") || f.device === dev))
    .map(([p, f]) => ({ label: "YOURS  " + p.name, tip: "Your preset " + p.name + ", for " + f.device + (want === "pad" ? ": onto " + slotWords(t, curSlot(t)).toLowerCase() : want === "effect" || want === "midi" ? ": into this one" : ""), pick: () => { seldev = key; loadPreset(p, t); } })),
    ...(want === "instrument" ? library.presets.map((p) => [p, presetFor(p)]).filter(([, f]) => f.here && f.kind === "chain")      // a synth's chains (docs/M0-AUDIT.md 139)
      .map(([p, f]) => ({ label: "YOUR RACK  " + p.name, tip: "Your rack " + p.name + ": " + f.device + " and its devices and macros in place of this instrument and the track's. Undo brings these back", pick: () => { seldev = key; loadChain(p, t, f); } })) : [])];
}
// What a right-click on a device's header opens: save what it holds as yours, and your own that could take its place
// what a track's instrument holds is called, where it has a name of its own: a kit's, or a preset's
const devName = (t) => (model && model.tracks[t] && model.tracks[t].dname) || "";
let devHeadAt = null;                                   // where the chosen device's header was drawn last: a name asked for from a menu at the top is typed there
let devMenuAt = null;                                   // where a device's menu was opened: its name is written there, on the device, not at the row's left end
const devNameAt = () => { const at = devMenuAt; devMenuAt = null; return at ? [Math.max(0, Math.min(at.x - BWID - 30, W - 88)), at.y - 5] : devHeadAt ? [Math.min(devHeadAt.x - BWID, W - 88), devHeadAt.y] : [0, TABY + TABH + 2]; };      // (used once: a save asked for from the EDIT menu has no device under the pointer)
function devRename(t, what) {
  rename(t, ...devNameAt(), { save: "ask", def: devName(t) || trackName(t), what, ask: (name) => { send("w_devname", t, name); say(name ? "IT IS CALLED " + name + " NOW." : "IT HAS NO NAME OF ITS OWN NOW."); } });
}
function deviceMenu(key, title) {
  const rack = key === "rack", ty = tr(sel.t).type, inst = rack || (key === "sound" && ty !== 2 && ty !== 4), can = rack || key.startsWith("ins") || key.startsWith("mfx") || key === "sound";      // (inst: the track's instrument, whole)
  if (!can) return;
  seldev = key;
  if (key.startsWith("mfx")) {                          // a MIDI effect: saved, copied, taken out (docs/DEVICES-PLAN.md 1.1)
    const at = +key.slice(3);
    return openMenu(mouse.x, mouse.y, title.replace("  ", " > "), [
      { label: "SAVE AS A PRESET", tip: "The settings of " + title + " kept under a name as yours: in the browser for any project", pick: () => savePresetAsk(64 + at) },
      { label: "COPY", tip: "Remember " + title + " as it stands, to paste it on another track. " + CMDKEY + "+C does the same", pick: () => copyDevice(64 + at) },
      { label: "PASTE", tip: clipboard && clipboard.kind === "device" ? "Put the copied " + clipboard.entry.device + " on " + trackName(sel.t) : "No device is copied yet", pick: () => { if (!clipboard || clipboard.kind !== "device") return say("NO DEVICE IS COPIED YET."); pasteChosen(); } },
      ...presetsFor(key),
      ...mfxKinds().filter((k) => k.name !== title).map((k) => ({ label: "SWAP FOR " + k.name, tip: title + " out, " + k.name + " in its place, with its first values", pick: () => { send("w_mfx", sel.t, 0, at, k.kind); say(title + " IS NOW " + k.name + "."); } })),
      { label: "DELETE", tip: "Take " + title + " out: notes pass on without it. Undo brings it back", pick: () => mfxRemove(sel.t, at) }]);
  }
  if (key === "sound" && ty === 4) return addDeviceMenu(sel.t, mouse.x, mouse.y);
  devMenuAt = { x: mouse.x, y: mouse.y };
  if (key === "sound" && ty === 3) return openMenu(mouse.x, mouse.y, title.replace("  ", " > "), [{ label: "DELETE", tip: "Take the audio player out: the track is left empty, for another device. Undo brings it back", pick: () => removeDevice(sel.t) }]);
  const named = rack || (key === "sound" && tr(sel.t).type !== 2);       // the rack, a synth, a sampler: what it holds has a name
  openMenu(mouse.x, mouse.y, title.replace("  ", " > "), [
    ...(named ? [{ label: "RENAME", tip: rack ? "Give this Drum Rack a name of its own: it is kept with the project, and is the name it is saved as a kit under" : "Give what " + trackName(sel.t) + "'s instrument holds a name of its own, kept with the project", pick: () => setTimeout(() => devRename(sel.t, rack ? "DRUM RACK" : "INSTRUMENT"), 0) }] : []),
    ...(rack ? [{ label: "SAVE THE KIT", tip: "The sixteen pads and each pad's routing, kept under a name as yours: in the browser for any project. Loaded, it leaves a track's effects as they are", pick: () => saveKitAsk() },
      { label: "SAVE AS A RACK", tip: "The kit with the track's effects, MIDI effects, modulators and macros, kept under a name as yours: loaded, they all come too", pick: () => saveKitAsk(true) }]
      : [{ label: "SAVE AS A PRESET", tip: "The settings of " + title.replace("  ", " ") + (tr(sel.t).type === 2 && key === "sound" ? ", with the sound it plays," : "") + " kept under a name as yours: in the browser for any project", pick: () => savePresetAsk(key.startsWith("ins") ? +key.slice(3) : -1) },
        ...(key === "sound" && ty === 0 ? [{ label: "SAVE AS A RACK", tip: "This instrument with the track's effects, MIDI effects, modulators and macros, kept under a name as yours: loaded, they all come too", pick: () => saveChainAsk(sel.t) }] : [])]),
    ...(key === "sound" && ty === 1 ? [{ label: "GRAB...", tip: "The last bars of what was just heard become the sampler's sound: resampling after the fact. A list asks how many bars", pick: () => { const pt = { x: mouse.x, y: mouse.y }; setTimeout(() => grabMenu(pt, sel.t, 0), 0); } }] : []),
    { label: "COPY", tip: "Remember " + title.replace("  ", " ") + " as it stands, to paste it on another track. " + CMDKEY + "+C does the same", pick: () => copyDevice(rack ? "kit" : key.startsWith("ins") ? +key.slice(3) : -1) },
    { label: "PASTE", tip: clipboard && (clipboard.kind === "device" || clipboard.kind === "kit") ? "Put the copied " + (clipboard.kind === "kit" ? "kit" : clipboard.entry.device) + " on " + trackName(sel.t) : "No device is copied yet", pick: () => { if (!clipboard || (clipboard.kind !== "device" && clipboard.kind !== "kit")) return say("NO DEVICE IS COPIED YET."); pasteChosen(); } },
    ...presetsFor(key),
    ...(inst ? [{ label: "DELETE", tip: (rack ? "Take the Drum Rack out whole" : "Take the instrument out") + ": the track is left empty, for another device. Its clips, effects and mix are kept. Undo brings it back", pick: () => removeDevice(sel.t) }] : [])]);
}
// ---------------------------------------------------------------- copy and paste (docs/M0-AUDIT.md 110)
// One thing is remembered at a time: a clip, a track, a device as it stands (with the sound it plays) or a kit. Cmd or
// Ctrl with C copies what was last pressed: a track's header is the track, a clip's slot the clip, a device the device.
// V pastes onto what is chosen now. A paste is the engine's own command, so undo takes it back (a kit asks first).
let focusKind = "clip", gridFocus = false;               // gridFocus: the session's slots were what was last pressed, so Delete means the chosen clip
function copyClip(t, c) { clipboard = { kind: "clip", t, c }; say("COPIED " + clipName(t, c) + " OF " + trackName(t) + ". CHOOSE A SLOT, THEN PASTE."); }
function copyTrack(t) {
  if (tr(t).type === 4) return say(trackName(t) + " IS EMPTY: THERE IS NOTHING ON IT TO COPY.");
  clipboard = { kind: "track", t }; say("COPIED TRACK " + trackName(t) + ". CHOOSE ANOTHER TRACK, THEN PASTE: IT BECOMES A COPY.");
}
function pasteTrack(to) {
  const from = clipboard.t;
  if (from === to) return say("THAT IS THE TRACK THAT WAS COPIED. CHOOSE ANOTHER TRACK TO PASTE IT OVER.");
  if (tr(from).type === 4) return say("THE TRACK THAT WAS COPIED IS EMPTY NOW.");
  const was = trackName(to), nm = trackName(from);
  send("w_trackcopy", to, from); seldev = ""; lockNone();
  say(was + " IS NOW A COPY OF " + nm + ": ITS INSTRUMENT, SOUNDS, EFFECTS, MIX AND CLIPS. UNDO BRINGS BACK WHAT IT WAS.");
}
async function copyDevice(place = seldev === "rack" ? "kit" : chosenMfx() >= 0 ? 64 + chosenMfx() : chosenEffect()) {
  const t = sel.t, T = tr(t);
  if (!model) return;
  if (place === "kit") {                                // a Drum Rack whole: its pads, their routing, its effects and its own sounds
    const k = kitOf(model, t, devName(t) || trackName(t)), sounds = [];
    if (!k) return say(trackName(t) + " IS NOT A KIT.");
    for (const r of k.refs) { const got = await gatherSound(t, r.slot, r.ref); if (got && got.wav) sounds.push({ slot: r.slot, ...got }); }
    clipboard = { kind: "kit", kit: { name: k.name, text: k.text, sounds } };
    return say("COPIED THE KIT " + k.name + ". CHOOSE A KIT TRACK, THEN PASTE.");
  }
  if (place < 0 && (seldev === "seq" || seldev === "mix" || seldev === "strip")) return say("A SEQUENCER, A MIXER OR A PAD'S ROUTING IS NOT COPIED BY ITSELF. COPY THE TRACK, OR AN INSTRUMENT OR EFFECT.");
  const pad = curSlot(t), p = presetOf(model, t, place, CAT, "", pad);
  if (!p) return say(T.type === 3 ? "AN AUDIO TRACK'S PLAYER IS NOT COPIED BY ITSELF. COPY THE TRACK, OR ONE OF ITS EFFECTS." : "THERE IS NO DEVICE THERE TO COPY.");
  const entry = { name: (place < 0 && devName(t)) || p.name, kind: p.kind, device: p.device, text: p.text }, got = p.ref ? await gatherSound(t, p.slot, p.ref) : "points";
  if (got && got.wav) entry.sound = got;
  for (const r of p.refs || []) { const g2 = await gatherSound(t, r.slot, r.ref); if (g2 && g2.wav) (entry.sounds = entry.sounds || []).push({ slot: r.slot, ...g2 }); }      // an ELASTICAT's other sounds
  clipboard = { kind: "device", entry };
  say("COPIED " + p.device + (p.kind === "pad" ? " OF " + slotWords(t, pad) : "") + (entry.sound ? " WITH ITS SOUND" : "") + ". CHOOSE A TRACK" + (p.kind === "pad" ? " AND A PAD" : "") + ", THEN PASTE.");
}
function copyChosen() {
  if (!S || !model) return;
  if (focusKind === "track") return copyTrack(sel.t);
  if (focusKind === "device" && seldev) return copyDevice();
  if (focusKind === "device") return say("CHOOSE A DEVICE FIRST: PRESS ITS HEADER.");
  if (!(tr(sel.t).used >> sel.c & 1)) return say("THAT SLOT HOLDS NO CLIP TO COPY.");
  copyClip(sel.t, sel.c);
}
function pasteChosen() {
  if (!S || !model) return;
  const cb = clipboard;
  if (!cb) return say("NOTHING IS COPIED YET. " + CMDKEY.toUpperCase() + "+C COPIES THE CHOSEN CLIP, TRACK OR DEVICE.");
  if (cb.kind === "clip") { send("w_clipcopy", cb.t, cb.c, sel.t, sel.c); return say("PASTED " + clipName(cb.t, cb.c) + " INTO CLIP " + (sel.c + 1) + " OF " + trackName(sel.t) + "."); }
  if (cb.kind === "track") return pasteTrack(sel.t);
  if (cb.kind === "kit") return loadKit(cb.kit, sel.t);
  const was = flash && flash.text;
  loadPreset(cb.entry, sel.t);
  if (flash && flash.text !== was) flash.text = flash.text.replace("LOADED YOUR PRESET " + cb.entry.name, "PASTED " + cb.entry.device).replace("WITH YOUR PRESET " + cb.entry.name, "AS IT WAS COPIED").replace("YOUR PRESET " + cb.entry.name, "WHAT WAS COPIED");
}
function forgetMenu(x) {
  const ask = (what, name, go) => () => openMenu(x, 22, "FORGET " + name + "?", [{ label: "YES. THIS CANNOT BE UNDONE", tip: "Your " + what + " " + name + " is deleted from this browser. Projects that used it keep what they took from it",
    pick: () => { go(); keepLibrary(); say("FORGOT YOUR " + what.toUpperCase() + " " + name + "."); } }, { label: "NO, KEEP IT", pick: () => {} }]);
  const items = [...library.presets.map((p) => ({ label: p.name + "  " + (p.device || "PRESET"), tip: "Your preset " + p.name + ", for " + (p.device || "a device"), pick: ask("preset", p.name, () => { library.presets = library.presets.filter((q) => q !== p); }) })),
    ...library.kits.map((k) => ({ label: k.name + (kitKind(k.text).chain ? "  RACK" : "  KIT"), tip: (kitKind(k.text).chain ? "Your rack " : "Your kit ") + k.name, pick: ask("kit", k.name, () => { library.kits = library.kits.filter((q) => q !== k); }) }))];
  if (!items.length) return say("YOU HAVE NO PRESETS OR KITS YET. EDIT > SAVE AS A PRESET MAKES ONE.");
  openMenu(x, 22, "FORGET WHICH?", items.slice(0, 24));
}
function exportLibrary() {
  const np = library.presets.length, nk = library.kits.length;
  if (!np && !nk) return say("YOU HAVE NO PRESETS OR KITS YET. EDIT > SAVE AS A PRESET MAKES ONE.");
  const zip = libraryZip(library);
  hand(new Blob([zip], { type: "application/zip" }), "feverdream-library.zip");
  say("EXPORTED FEVERDREAM-LIBRARY.ZIP: " + np + (np === 1 ? " PRESET AND " : " PRESETS AND ") + nk + (nk === 1 ? " KIT, " : " KITS, ") + Math.max(1, Math.round(zip.length / 1024)) + " KB.");
}
// a library file, or one preset's own text, into the library. false: the bytes are neither
async function importLibrary(bytes) {
  const more = await libraryFrom(bytes);
  if (!more) return false;
  for (const p of more.presets) { const f = presetFor(p); if (f.here || !p.device) { p.device = f.device; p.kind = f.kind; } }
  const np = more.presets.length, nk = more.kits.length;
  merge(library, more); keepLibrary();
  if (np) bopen["YOUR PRESETS"] = true;
  if (nk) bopen["YOUR KITS"] = true;
  say("TOOK IN " + np + (np === 1 ? " PRESET AND " : " PRESETS AND ") + nk + (nk === 1 ? " KIT." : " KITS.") + " THEY ARE IN THE BROWSER. ONE OF THE SAME NAME WAS REPLACED.");
  return true;
}
const libPicker = document.createElement("input");
libPicker.type = "file"; libPicker.accept = ".zip,.json,.fizzsnd,.fizzlib,application/zip,application/json"; libPicker.style.display = "none";
document.body.appendChild(libPicker);
libPicker.addEventListener("change", async () => {
  const f = libPicker.files[0];
  libPicker.value = "";
  if (f && !(await importLibrary(new Uint8Array(await f.arrayBuffer())))) say("THAT FILE HOLDS NO FEVERDREAM PRESETS OR KITS. NOTHING WAS CHANGED.");
});
function hand(blob, name) {                             // a file for the person to keep
  const a = document.createElement("a"), url = URL.createObjectURL(blob);
  a.href = url; a.download = name;
  document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
}
// The song as a sound file. A second copy of the engine plays the project as fast as it can, away from the speakers:
// the arrangement from its first bar to its last if it holds anything, else eight bars of what each track is playing.
async function exportWav(bytes) {
  try {
    say("RENDERING THE SONG...");
    const x = startEngine(new WebAssembly.Module(await (await fetch("./fd.wasm")).arrayBuffer()), extDevices).x;      // with the same devices from outside as the engine that plays
    const tx = sender(x), run = (f, ...a) => { const m = command(f, a); return tx(m.name, m.k, m.blob); };       // a second engine, given the same commands
    if (!run("w_load", bytes).ok) throw new Error("THE PROJECT WOULD NOT LOAD");
    for (const q of userSamples.values()) run("w_sample", q.t, q.slot, new Float32Array(q.data), q.name, q.ch, q.rate || 0);
    const proj = fromSnapshot(utf8.decode(bytes));
    let end = 0;
    for (const k of proj.tracks) for (let i = 0; i < k.arr.length; i += 3) end = Math.max(end, k.arr[i] + k.arr[i + 1]);
    const bpm = proj.bpm || 120, bars = end || 8;
    if (proj.master < 0.05) run("w_master", 0.8);             // the volume was down for listening; the file is not silent for it
    if (end) { run("w_arrloop", 0, 0); run("w_arrseek", 0); run("w_arrmode", 1); run("w_play", 1); }
    else { let any = false; for (let t = 0; t < 8; t++) { const c = tr(t).clip; if (c >= 0) { run("w_launch", t, c); any = true; } } if (!any) run("w_play", 1); }
    const main = Math.ceil(bars * 240 / bpm * 44100 / 128), total = main + Math.ceil(44100 * 3 / 128), L = new Float32Array(total * 128), R = new Float32Array(total * 128);
    for (let i = 0; i < total; i++) {
      if (i === main) run("w_play", 0);                 // the last notes and the echoes ring out
      const f = new Float32Array(x.memory.buffer, x.w_render(128), 256);
      L.set(f.subarray(0, 128), i * 128); R.set(f.subarray(128, 256), i * 128);
      if (i % 500 === 499) { say("RENDERING THE SONG... " + Math.round(i / total * 100) + " PERCENT"); await new Promise((r) => setTimeout(r, 0)); }
    }
    let n = total * 128;
    while (n > main * 128 && Math.abs(L[n - 1]) < 1e-4 && Math.abs(R[n - 1]) < 1e-4) n--;       // no need to keep the silence after the tail
    const wav = new DataView(new ArrayBuffer(44 + n * 4)), str = (at, t) => { for (let i = 0; i < t.length; i++) wav.setUint8(at + i, t.charCodeAt(i)); };
    str(0, "RIFF"); wav.setUint32(4, 36 + n * 4, true); str(8, "WAVEfmt "); wav.setUint32(16, 16, true); wav.setUint16(20, 1, true); wav.setUint16(22, 2, true);
    wav.setUint32(24, 44100, true); wav.setUint32(28, 44100 * 4, true); wav.setUint16(32, 4, true); wav.setUint16(34, 16, true); str(36, "data"); wav.setUint32(40, n * 4, true);
    let peak = 0;
    for (let i = 0; i < n; i++) {
      const l = Math.max(-1, Math.min(1, L[i])), r = Math.max(-1, Math.min(1, R[i]));
      peak = Math.max(peak, Math.abs(l), Math.abs(r));
      wav.setInt16(44 + i * 4, Math.round(l * 32767), true); wav.setInt16(46 + i * 4, Math.round(r * 32767), true);
    }
    hand(new Blob([wav.buffer], { type: "audio/wav" }), "feverdream.wav");
    say("EXPORTED " + (n / 44100).toFixed(1) + " SECONDS AS FEVERDREAM.WAV: " + (end ? end + " BARS OF THE ARRANGEMENT" : "8 BARS OF THE SESSION") + ", PEAK " + Math.round(peak * 100) + " PERCENT.");
  } catch (err) { say("COULD NOT EXPORT: " + String(err.message || err).toUpperCase().slice(0, 60)); }
}
// MIDI keyboards, where the browser has Web MIDI: they play the chosen track, as the computer's keys do
let midi = null, midiN = 0;
function onMidi(e) {
  const st = e.data[0] & 0xf0, d1 = e.data[1], d2 = e.data[2];
  if (!S || view !== "main" || edit) return;
  // The engine decides which tracks play it (the ROUTES tab: the chosen track, and any track that listens for its
  // channel). Under TUMBLE the chosen track takes a key as a note thrown in, not played: it is left out of the count
  const chosen = S.seq[sel.t] === 2 ? -1 : sel.t;
  if (st === 0x90 && d2 > 0) {
    lastPitch = d1; trig = now;
    if (tr(sel.t).type === 2 && d1 >= 36 && d1 < 52) send("w_padsel", sel.t, d1 - 36);
    if (S.seq[sel.t] === 2) dropNote(sel.t, d1);
    send("w_midiin", chosen, e.data[0], d1, d2);
  } else if (st === 0x80 || (st === 0x90 && d2 === 0)) send("w_midiin", chosen, 0x80 | (e.data[0] & 15), d1, 0);
  else if (st === 0xe0 || st === 0xd0 || st === 0xa0 || (st === 0xb0 && d1 === 1)) send("w_midiin", chosen, e.data[0], d1, d2 || 0);     // the pitch wheel, pressure, the mod wheel: what the expression mapper follows
}
// Notes on their way out of the engine, to every MIDI output this browser has. Each carries the frame of its block:
// it is sent to sound when that frame is heard, not when the message happened to arrive here.
function midiSend(q, at) {
  if (!midi || !ac) return;
  let base = performance.now();
  try { const ts = ac.getOutputTimestamp(); base = ts.performanceTime + (at - ts.contextTime) * 1000; } catch { base += (at - ac.currentTime) * 1000 + (ac.outputLatency || 0) * 1000; }
  for (let i = 0; i + 3 < q.length; i += 4) for (const out of midi.outputs.values()) { try { out.send([q[i + 1], q[i + 2], q[i + 3]], Math.max(performance.now(), base + q[i] / 44.1)); } catch {} }
}
const midiOuts = () => (midi ? [...midi.outputs.values()].length : 0);
async function midiOn() {
  if (!navigator.requestMIDIAccess) { say("THIS BROWSER HAS NO WEB MIDI. CHROME AND EDGE DO."); return; }
  try {
    midi = await navigator.requestMIDIAccess();
    const hook = () => { midiN = 0; for (const inp of midi.inputs.values()) { midiN++; inp.onmidimessage = onMidi; } };
    hook(); midi.onstatechange = hook;
    say(midiN ? "LISTENING TO " + midiN + " MIDI INPUT" + (midiN > 1 ? "S" : "") + ". THEY PLAY THE CHOSEN TRACK." : "NO MIDI INPUT IS PLUGGED IN YET. PLUG ONE IN AND IT WILL BE HEARD.");
  } catch { say("MIDI WAS NOT ALLOWED."); }
}

// The meter (docs/M0-AUDIT.md 32): what the engine costs, measured where the engine can time its blocks, and what the
// project is reckoned at against what a Move can play. It opens under CPU and shuts on a click anywhere.
let showRes = false;
function drawRes() {
  if (!showRes || !S) return;
  const r = S.res || new Float32Array(12), cpu = Math.max(0, Math.min(1, S.cpu || 0)), timed = r[2] > 0, pc = (v) => Math.round(v * 100) + " %", cost = r[10] / 10, budget = r[11] / 10;
  const rows = [
    ["BUSY", pc(timed ? r[0] : cpu), "The share of each block's time the sound takes, on average"],
    ["99 OF 100 BLOCKS", timed ? "UNDER " + pc(r[2]) : "NOT TIMED HERE", timed ? "Ninety-nine blocks of a hundred took less than this share of their time, over the last ten seconds. The aim is under 70 percent" : "A browser's own engine cannot time its blocks finely. A Move or a desk host can"],
    ["LONGEST BLOCK", timed ? pc(r[3]) + ", EVER " + pc(r[4]) : "NOT TIMED HERE", "The longest block of the last ten seconds, and the longest since the engine began"],
    ["BLOCKS TOO LONG", timed ? String(r[6] | 0) : String(S.late | 0), timed ? "Blocks that took longer than they last, since the engine began: each is a click or a gap" : "Blocks the browser's sound thread took longer than they last (on its millisecond clock), since the page began: each is a click or a gap"],
    ["PAGE TO SOUND", Math.round(S.gps || 0) + " A SECOND", "How many messages the page sends the sound thread a second: a turn, a note, what is chosen. Each is a little of the thread's time"],
    ["VOICES", (S.state[6] | 0) + (r[7] > 0 ? ", MOST " + (r[7] | 0) : ""), "The notes sounding now, and the most that sounded at once lately"],
    ["SOUND HELD", r[8].toFixed(1) + " MB", "The sound files and recordings the tracks hold in memory"],
    ["NOTES DROPPED", String(r[9] | 0), "Notes that were not started because a track's cap or a queue was full"],
    ["THE PROJECT", cost.toFixed(0) + " % OF A MOVE", "What this project's devices are reckoned to cost on a Move, at their dearest: a Move plays up to 70 percent"]];
  const w = 214, h = 16 + rows.length * 11 + 13, x = Math.max(2, Math.min(FW - w - 2, FW - 250)), y = 22, over70 = cost > 70;
  hit(0, 0, FW, H, { tip: "Click to shut the meter", click: () => { showRes = false; } });
  panel(x - 2, y - 2, w + 4, h + 4, ACC.mix); fillr(x, y, w, 11, ACC.mix); text(x + 4, y + 2, "WHAT IT COSTS" + (engine ? " ON " + engineName() : " IN THIS BROWSER"), PAPER);
  rows.forEach((q, i) => {
    const ry = y + 13 + i * 11, ov = hit(x + 1, ry, w - 2, 11, { tip: q[2], click: () => { showRes = false; } });
    if (ov) fillr(x + 1, ry, w - 2, 11, OFF);
    text(x + 4, ry + 2, q[0], DIM); text(x + w - 4 - tw(q[1]), ry + 2, q[1], i === 8 && over70 ? ACC.warn : i === 3 && (timed ? r[6] : S.late) > 0 ? REC : INK);
  });
  const note = over70 ? "MORE THAN A MOVE CAN PLAY AT ONCE" : budget > 0 ? "A DEVICE PAST 70 % IS REFUSED HERE" : "NOTHING IS REFUSED HERE";
  text(x + 4, y + 15 + rows.length * 11, note, over70 ? ACC.warn : DIM);
}
// The top bar: the menus, the transport with record, the tempo, where the music is, the key, then the two views,
// how hard the audio thread is working, and the Move.
let NOTEN = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"], SCALEN = ["MAJOR", "MINOR"];
function fileMenu(x) {
  openMenu(x, 22, "FILE", [
    { label: "NEW PROJECT", tip: "An empty project. This one is thrown away unless you saved it", pick: () => openMenu(x, 22, "THROW THIS PROJECT AWAY?", [
      { label: "YES, START A NEW ONE", pick: () => { send("w_newempty"); node.port.postMessage({ fresh: true }); dropSamples(); select(0, 0); fixPitch = true; say("A NEW PROJECT"); } }, { label: "NO, KEEP IT", pick: () => {} }]) },
    { label: "THE DEMO PROJECT", tip: "The project this started with. This one is thrown away unless you saved it", pick: () => openMenu(x, 22, "THROW THIS PROJECT AWAY?", [
      { label: "YES, THE DEMO", pick: () => { send("w_demo"); node.port.postMessage({ fresh: true }); dropSamples(); select(0, 0); fixPitch = true; say("THE DEMO PROJECT"); } }, { label: "NO, KEEP IT", pick: () => {} }]) },
    { label: "OPEN A PROJECT FILE", tip: "Open a project saved from here, or one exported with its sounds (a zip). It replaces this one", pick: () => projPicker.click() },
    { label: "PROJECT COLOUR  " + PROJ_COL[projCol()], tip: "A colour for this project, kept with it. The Move lights its pads in it while its list of projects is on the one", pick: () => setTimeout(() => colourMenu(x), 0) },
    { label: "SAVE AS A FILE", tip: "Save the project as a file on this computer. It points at its sounds where they are; they are not in it. Command S", pick: saveProject },
    { label: "EXPORT WITH ITS SOUNDS", tip: "The project as one folder, zipped, with every sound it plays copied inside: for another computer, or to keep", pick: () => node.port.postMessage({ save: "bundle" }) },
    { label: "FIND MISSING SOUNDS" + (missingList().length ? "  " + missingList().length : ""), tip: missingList().length ? "Missing: " + [...new Set(missingList().map((r) => nameOf(r.ref)))].join(", ").slice(0, 90) + ". Choose their files, and each goes where a sound of its name is missing"
      : "No sound is missing", pick: () => { if (missingList().length) findPicker.click(); else say("NOTHING IS MISSING."); } },
    { label: "CLEAN OUT UNUSED SOUNDS", tip: "Let go of every sound the project holds that nothing plays. Sounds it only points at are not touched", pick: () => setTimeout(() => openMenu(x, 22, "LET GO OF UNUSED SOUNDS?", [
      { label: "YES. THIS CANNOT BE UNDONE", tip: "Sounds stored with the project that nothing plays are deleted, and undo is emptied", pick: cleanSounds }, { label: "NO, KEEP THEM", pick: () => {} }]), 0) },
    { label: "EXPORT AS A WAV FILE", tip: "The song as a sound file: the arrangement, or eight bars of the session if the arrangement is empty", pick: () => node.port.postMessage({ save: "export" }) },
    { label: "LOAD A SOUND FILE", tip: "A sound file into the chosen sampler or pad", pick: () => picker.click() },
    { label: "EXPORT YOUR PRESETS AND KITS" + (library.presets.length + library.kits.length ? "  " + (library.presets.length + library.kits.length) : ""), tip: "Every preset and kit you saved, as one zip file: for another browser or computer, or to keep", pick: exportLibrary },
    { label: "TAKE IN PRESETS AND KITS", tip: "A file exported from here, or one preset's own file; also a FIZZ sound (.fizzsnd) or a FIZZ library (.fizzlib), whose sounds become FM TONE presets. What it holds joins your presets and kits", pick: () => libPicker.click() },
    { label: "LOAD A DEVICE", tip: "A device made outside Feverdream, as a .wasm file from this computer. It joins the list of effects until the page is closed. Load only what you trust", pick: () => devPicker.click() }]);
}
// What this is and a report of a fault (docs/DEVICES-PLAN.md 8), under HELP as Live has them. The about box says the
// version and the commit this page was built from, and the engine's when it runs elsewhere; SAVE REPORT is one file to
// attach to a report: what this is, the project whole as its own file has it, and what the page said and what went
// wrong, newest last.
const PAGE_LOG = [];
function pageLog(line) {
  PAGE_LOG.push(new Date().toISOString().slice(0, 19).replace("T", " ") + " " + String(line).slice(0, 400));
  if (PAGE_LOG.length > 2000) PAGE_LOG.splice(0, PAGE_LOG.length - 2000);
}
addEventListener("error", (e) => pageLog("ERROR " + (e.message || "") + (e.filename ? " at " + e.filename.split("/").pop() + ":" + e.lineno : "")));
addEventListener("unhandledrejection", (e) => pageLog("ERROR " + (e.reason && (e.reason.stack || e.reason.message) || e.reason)));
const spell = (c) => String(c).replace("+", "").split("").join(" ") + (String(c).includes("+") ? ", WITH CHANGES NOT COMMITTED" : "");
function aboutBox(x) {
  const rows = [{ label: "FEVERDREAM " + VERSION, tip: "This page's version" },
    { label: "COMMIT " + COMMIT.toUpperCase(), tip: "The commit of the source this page was built from" + (COMMIT.includes("+") ? ", with changes not committed" : "") }];
  if (engine && engine.version) rows.push({ label: engineName() + " " + engine.version + "  " + String(engine.commit || "").toUpperCase(), tip: "The engine this page plays: its version and commit" });
  rows.push({ label: "CODE: MPL-2.0", tip: "Feverdream's code is under the Mozilla Public License 2.0. The parts from elsewhere, and their licences, are in THIRD_PARTY_LICENSES.md" },
    { label: "SOUNDS: FREE IN MUSIC", tip: "The factory sounds and presets may be used freely in music, and may not be given on or sold as a pack (CONTENT-LICENSE.md)" },
    { label: "SOURCE: GITHUB QUIXOTIC7", tip: "github.com/Quixotic7/feverdream" });
  openMenu(x, 22, "ABOUT", rows.map((r) => ({ ...r, pick: () => {} })));
  say("FEVERDREAM " + VERSION + ", BUILT FROM COMMIT " + spell(COMMIT) + "." + (engine && engine.version ? " " + engineName() + " RUNS " + engine.version + ", COMMIT " + spell(engine.commit || "") + "." : ""));
}
function saveReport(bytes) {
  const made = new Date(), stamp = made.toISOString().slice(0, 19).replace(/[-:]/g, "").replace("T", "-");
  const head = { "feverdream-report": 1, version: VERSION, commit: COMMIT, made: made.toISOString(), host: "page", engine: engine || "this browser",
    browser: navigator.userAgent, screen: FW + " x " + H + " dots", late: S ? S.late || 0 : 0 };
  const text = JSON.stringify(head, null, 0).slice(0, -1) + ',\n"project": ' + utf8.decode(bytes) + ',\n"log": ' + JSON.stringify(PAGE_LOG.join("\n")) + "\n}\n";
  hand(new Blob([text], { type: "application/json" }), "REPORT-" + stamp + ".json");
  say("REPORT SAVED AS REPORT-" + stamp + ".JSON: THIS PROJECT AND WHAT THE PAGE SAID. ATTACH IT TO A REPORT OF THE FAULT.");
}
async function moveReport() {
  try {
    const r = await fetch("./report", { cache: "no-store" });
    if (!r.ok) { say("THE MOVE HAS NO REPORT YET. ON THE MOVE: SHIFT + STEP 2, SAVE REPORT."); return; }
    const text = await r.text(), m = text.match(/"made": "([0-9-]+) ([0-9:]+)"/), stamp = m ? m[1].replace(/-/g, "") + "-" + m[2].replace(/:/g, "") : "MOVE";
    hand(new Blob([text], { type: "application/json" }), "REPORT-" + stamp + ".json");
    say("THE MOVE'S NEWEST REPORT, REPORT-" + stamp + ".JSON, SAVED HERE. ATTACH IT TO A REPORT OF THE FAULT.");
  } catch { say("THE MOVE'S REPORT COULD NOT BE FETCHED."); }
}
function helpMenu(x) {
  openMenu(x, 22, "FEVERDREAM", [
    { label: "ABOUT FEVERDREAM", tip: "The version and the commit this was built from, and the licences", pick: () => setTimeout(() => aboutBox(x), 0) },
    { label: "SAVE REPORT", tip: "One file to attach to a report of a fault: this project whole, and what the page said and what went wrong", pick: () => { if (node) node.port.postMessage({ save: "report" }); } },
    ...(engine && engine.host === "move" ? [{ label: "THE MOVE'S NEWEST REPORT", tip: "The report made on the Move last (Shift + Step 2, SAVE REPORT), saved on this computer", pick: moveReport }] : [])]);
}
function editMenu(x) {
  openMenu(x, 22, "EDIT", [
    { label: "UNDO", tip: "Take back the last change to a clip. Command Z", pick: () => { send("w_undo", 0); resyncAt = performance.now() + 300; say("UNDO"); } },
    { label: "REDO", tip: "Bring back what was undone. Shift Command Z", pick: () => { send("w_undo", 1); resyncAt = performance.now() + 300; say("REDO"); } },
    { label: "RECORD SESSION TO ARRANGE", on: (S.state[8] & 8) > 0, tip: "While this is on and the session plays, what each track plays is written onto the arrangement's timeline, bar by bar, from where its playhead is",
      pick: () => { const on = (S.state[8] & 8) > 0; if (!on && arrange) setArrange(false); send("w_arrrec", on ? 0 : 1); say(on ? "THE SESSION IS NO LONGER WRITTEN TO THE ARRANGEMENT." : "WHAT THE SESSION PLAYS IS NOW WRITTEN TO THE ARRANGEMENT, FROM BAR " + (S.state[9] + 1) + "."); } },
    { label: "NAME THE CLIP", tip: "Give the chosen clip a name of up to eleven letters", pick: nameClip },
    { label: "NAME A SCENE", tip: "Give a scene a name", pick: () => openMenu(x, 22, "WHICH SCENE?", Array.from({ length: ROWS }, (_, k) => ({ label: "SCENE " + (k + 1) + (snames[k] ? "  " + snames[k] : ""),
      pick: () => nameScene(k) }))) },
    { label: "COPY THE CLIP", tip: "Remember the chosen clip, to paste it into another slot", pick: () => { copyClip(sel.t, sel.c); } },
    { label: "PASTE INTO THIS SLOT", tip: "Put the copied clip in the chosen slot, replacing what is there", pick: () => {
      if (!clipboard || clipboard.kind !== "clip") return say("NO CLIP IS COPIED YET. CHOOSE A CLIP AND COPY IT FIRST.");
      pasteChosen(); } },
    { label: "DUPLICATE THE CLIP", tip: "A copy of the chosen clip in the track's next empty slot", pick: () => {
      const T = tr(sel.t); let k = -1;
      for (let i = 1; i < 16 && k < 0; i++) if (!(T.used >> ((sel.c + i) % 16) & 1)) k = (sel.c + i) % 16;
      if (k < 0) return say("EVERY SLOT OF " + (names[sel.t] || "") + " IS FULL.");
      send("w_clipcopy", sel.t, sel.c, sel.t, k); say("COPIED TO CLIP " + (k + 1)); select(sel.t, k); } },
    { label: "COPY THE TRACK", tip: "Remember " + trackName(sel.t) + " whole, to paste it over another track. " + CMDKEY + "+C copies whatever was last pressed: a track's header, a clip or a device", pick: () => copyTrack(sel.t) },
    { label: "COPY THE DEVICE", tip: "Remember the chosen instrument or effect as it stands, to paste it on another track", pick: () => copyDevice() },
    { label: "PASTE  " + CMDKEY.toUpperCase() + "+V", tip: clipboard ? "Paste what was copied (a " + clipboard.kind + ") onto what is chosen" : "Nothing is copied yet", pick: () => pasteChosen() },
    { label: "SAVE AS A PRESET", tip: "The settings of the chosen effect, or else of " + trackName(sel.t) + "'s instrument (its synth, its sampler, or the chosen pad of its kit), kept under a name as yours. A right-click on a device does the same", pick: () => savePresetAsk() },
    { label: "SAVE THE KIT", tip: "A kit track's sixteen pads and each pad's routing, kept under a name as yours: in the browser for any project. Loaded, it leaves a track's effects as they are", pick: () => saveKitAsk() },
    { label: "SAVE AS A RACK", tip: "A kit track's kit, or a synth track's instrument, with the track's effects, MIDI effects, modulators and macros, kept under a name as yours: loaded, they all come too (docs/DEVICES-PLAN.md 1.3)", pick: () => saveKitAsk(true) },
    { label: "LOAD A RACK", tip: "One of your racks in place of " + trackName(sel.t) + "'s instrument and devices: a kit's on a kit track, an instrument's on a synth or an empty track. Undo brings back what it had", pick: () => setTimeout(() => rackMenu(sel.t, x, 22), 0) },
    { label: "FORGET A PRESET OR KIT", tip: "Delete one of the presets or kits you saved", pick: () => forgetMenu(x) },
    { label: "STEP TOOLS", tip: "Rotate, shift, reverse, invert, thin out, fill in, or spread hits evenly: in the clip's editor, where they stay at hand", pick: () => { ui.tab = 1; ui.ctab = 1; keep(); say("THE STEP TOOLS ARE IN THE CLIP TAB, AT ITS LEFT."); } },
    { label: "BAKE TO STEPS", tip: "What " + trackName(sel.t) + "'s sequencer plays of the chosen clip, written out as plain steps over a number of bars", pick: () => setTimeout(() => bakeMenu(x, 22), 0) },
    { label: "KIND OF TRACK", tip: (names[sel.t] || "The chosen track") + " is " + KINDS[tr(sel.t).type][1] + ". Make it another kind: a synth, a sampler, a kit or an audio track", pick: () => setTimeout(() => kindMenu(sel.t, x, 22), 0) },
    { label: "EMPTY THE CLIP", tip: "Take every note out of the chosen clip", pick: () => { send("w_clipop", sel.t, sel.c, 0); say("EMPTIED CLIP " + (sel.c + 1) + " OF " + (names[sel.t] || "")); } },
    { label: "DOUBLE THE CLIP", tip: "The chosen clip's steps again after themselves", pick: () => { send("w_clipop", sel.t, sel.c, 1); say("DOUBLED CLIP " + (sel.c + 1) + " OF " + (names[sel.t] || "")); } }]);
}
// The step tools. On a kit they work on the chosen pad's lane; on any other track rotate, shift and reverse move
// whole steps (their notes, trigs and locks), and the tools that need one row of notes work on the last note played.
// .. in the clip editor's left column, switched on by its TOOLS button (docs/M0-AUDIT.md 54): they stay at hand
// there, where the notes they change are seen changing.
function drawTools(t, c, ya, yb) {
  const isKit = tr(t).type === 2, pitch = isKit ? 36 + curPad() : lastPitch, all = isKit ? pitch : -1;
  const row = isKit ? padLabel(curPad()) : noteName(pitch), what = isKit ? row : "THE STEPS", lw = what.toLowerCase(), where = " IN CLIP " + (c + 1) + " OF " + (names[t] || "");
  let y = ya;
  const B = (x, w, label, tip, id, p, amt, said) => { if (y + 10 <= yb) button(x, y, w, 10, label, false, { tip, click: () => { send("w_tool", t, c, id, p, amt); say(said + where + "."); } }); };
  if (S.seq[t] !== 2) {
    B(3, 40, "ROT <", "Rotate left: every step of " + lw + " one earlier; the first goes round to the last", 1, all, -1, "ROTATED " + what + " ONE STEP LEFT");
    B(45, 40, "ROT >", "Rotate right: every step of " + lw + " one later; the last comes round to the first", 1, all, 1, "ROTATED " + what + " ONE STEP RIGHT"); y += 11;
    B(3, 40, "SHIFT<", "Shift left: every step one earlier; what passes the start is lost", 2, all, -1, "SHIFTED " + what + " ONE STEP LEFT");
    B(45, 40, "SHIFT>", "Shift right: every step one later; what passes the end is lost", 2, all, 1, "SHIFTED " + what + " ONE STEP RIGHT"); y += 11;
    B(3, 45, "REVERSE", "Reverse: the loop turned round, its last step first", 3, all, 0, "REVERSED " + what);
    B(49, 36, "INVERT", "Invert " + row + ": where it plays it rests, and where it rests it plays", 4, pitch, 0, "INVERTED " + row); y += 11;
    B(3, 40, "THIN", "Thin out " + row + ": about half its notes are taken out", 5, pitch, 50, "THINNED OUT " + row);
    B(45, 40, "FILL", "Fill in " + row + ": about half the empty steps get a note of it", 5, pitch, 150, "FILLED IN " + row); y += 11;
    if (y + 10 <= yb) text(3, y + 2, "SPREAD", DIM);
    [3, 4, 5, 7].forEach((n, i) => B(42 + i * 11, 10, String(n), "Spread " + n + ": " + n + " notes of " + row + " spread evenly over the loop, replacing the ones there", 0, pitch, n, "SPREAD " + n + " NOTES OF " + row + " EVENLY")); y += 11;
  } else { wrapWords("TUMBLE PLAYS THIS TRACK: ITS STEPS REST. BAKE WRITES WHAT IT PLAYS AS STEPS.", 77).forEach((l) => { if (y + 9 <= yb - 11) { text(3, y, l, DIM); y += 9; } }); y += 2; }
  if (y + 10 <= yb) { const by = y; button(3, y, 82, 10, "BAKE TO STEPS", false, { tip: "Bake: what " + (SEQ[S.seq[t]] || "STEP") + " plays of this clip, written out as plain steps over a number of bars", click: () => bakeMenu(OX + 3, by + 12) }); }
}
// Baking (docs/M0-AUDIT.md 52): what the track's sequencer plays of the chosen clip over a number of bars, written into
// the clip as plain steps. TUMBLE's polygon, a kit's lanes that drift against each other, a step's chance, its
// ratchets and conditions, the clip's live functions: all played once, without sound, and kept as notes.
let baked = null;                                       // { t, c, bars, was, rev, at }: a bake sent, to be told of
function bakeMenu(x, y) {
  const t = sel.t, c = sel.c, T = tr(t), sq = SEQ[S.seq[t]] || "STEP";
  if (T.type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: ITS CLIPS ARE SOUND. THERE ARE NO NOTES TO BAKE.");
  openMenu(x, y, "BAKE CLIP " + (c + 1) + ": WHAT " + sq + " PLAYS", [1, 2, 4, 8, 16].map((bars) => ({ label: bars + (bars === 1 ? " BAR" : " BARS"),
    tip: "What " + sq + " plays of clip " + (c + 1) + " over " + bars + (bars === 1 ? " bar" : " bars") + " at this tempo becomes the clip's own notes, " + bars * 16 + " steps long"
      + (S.seq[t] === 2 ? ". " + trackName(t) + "'s sequencer becomes STEP, which plays them; the polygon is kept, and undo twice takes it all back" : ". Chance, ratchets, conditions and live functions are played into the notes and taken off the clip"),
    pick: () => { baked = { t, c, bars, was: S.seq[t], rev: model.rev, at: performance.now() }; send("w_bake", t, c, bars); } })));
}
function bakeWatch() {                                  // the bake has arrived, or was refused (the engine's own words are said then)
  const q = baked;
  if (!q || !model) return;
  if (model.rev === q.rev) { if (performance.now() - q.at > 3000) baked = null; return; }
  baked = null;
  const cl = clipOf(model, q.t, q.c), n = cl.notes.length;
  if (cl.len !== q.bars * 16) return;
  say("BAKED " + q.bars + (q.bars === 1 ? " BAR" : " BARS") + " OF " + (SEQ[q.was] || "STEP") + " INTO CLIP " + (q.c + 1) + " OF " + trackName(q.t) + ": " + n + (n === 1 ? " NOTE" : " NOTES") + ", AS PLAIN STEPS."
    + (q.was === 2 ? " ITS SEQUENCER IS STEP NOW. UNDO TWICE TAKES IT BACK." : ""));
}
function viewMenu(x) {
  openMenu(x, 22, "VIEW", [
    { label: "SESSION", on: !arrange, pick: () => setArrange(false) }, { label: "ARRANGE", on: arrange, pick: () => setArrange(true) },
    { label: "BROWSER", on: !!ui.bopen, pick: () => { ui.bopen = !ui.bopen; keep(); } },
    { label: "DEVICES", on: ui.tab === 0 && !showMaster, pick: () => { ui.tab = 0; showMaster = false; keep(); } },
    { label: "CLIP NOTES", on: ui.tab === 1, pick: () => { ui.tab = 1; keep(); } },
    { label: "ROUTES", on: ui.tab === 2, pick: () => { ui.tab = 2; showMaster = false; keep(); } },
    { label: "MASTER DEVICES", on: showMaster, pick: () => { showMaster = !showMaster; ui.tab = 0; scrollX = 0; } },
    { label: "THE USUAL SIZES", tip: "Put the browser, the mixer and the lower part back to their usual sizes", pick: () => { ui.mixH = null; ui.botH = 212; ui.bw = 150; keep(); } }]);
}
function drawTop() {
  const s = S.state, playing = s[0] > 0, rec = (s[8] & 2) > 0, c = PAL[sel.t];
  [5, 11, 7, 13, 9].forEach((hh, i) => rect(3 + i * 2, 11 - (hh >> 1), 1, hh, projCol() ? PROJ_RGB[projCol()] : ACC.top));     // the mark: a burst of sound
  text(15, 8, "FEVER"); text(45, 8, "DREAM", ACC.top);
  hit(1, 3, 72, 16, { tip: "Feverdream: about it, and SAVE REPORT", click: () => helpMenu(2) });     // the app's own menu, where Live keeps About Live
  [["FILE", fileMenu], ["EDIT", editMenu], ["VIEW", viewMenu]].forEach(([nm, open], i) => {
    const x = 76 + i * 30, over = hit(x, 5, 29, 13, { tip: nm + " menu", click: () => open(x) });
    if (over) fillr(x, 5, 29, 13, OFF);
    text(x + 3, 8, nm, over ? INK : DIM);
  });
  dith(167, 5, 1, 13, "hl");
  button(172, 5, 18, 13, (cc) => tri(179, 9, cc), playing, { tip: "Play. Space", click: () => send("w_play", 1) }, ACC.ok);
  button(192, 5, 18, 13, (cc) => rect(198, 9, 5, 5, cc), false, { tip: arrange && !playing ? "Back to bar 1" : "Stop. Space", click: () => { if (arrange && !playing) send("w_arrseek", 0); else send("w_play", 0); } });
  const ar = tr(sel.t).type === 3, lit = ar ? recOn() && (recState() !== 2 || Math.floor(now / 300) % 2 === 0) : rec;       // on an audio track it records sound
  button(212, 5, 18, 13, (cc) => { rect(219, 9, 3, 5, lit ? PAPER : REC); rect(218, 10, 5, 3, lit ? PAPER : REC); }, lit,
    { tip: ar ? recTip() : rec ? "Recording: what you play on the keys is written into the chosen track's playing clip. Click to stop recording" : "Record: write what you play on the keys into the chosen track's playing clip", click: recPress }, REC);
  const bpm = s[1].toFixed(1);
  button(236, 5, 46, 13, bpm, false, { tip: "Tempo " + bpm + " beats a minute. Drag up or down", start: () => s[1], drag: (d, v0) => send("w_bpm", Math.round((v0 - d.dy / 3) * 2) / 2) });
  const metro = (s[8] & 4) > 0;
  button(288, 5, 18, 13, (cc) => icon(294, 8, "metro", cc), metro, { tip: metro ? "The metronome is on: a click on every beat while it plays. Click to turn it off" : "Metronome: a click on every beat while it plays", click: () => send("w_metro", metro ? 0 : 1) });
  if (arrange) text(312, 8, (s[9] + 1) + "." + (Math.floor(s[12] * 4) + 1) + "." + (Math.floor(s[12] * 16) % 4 + 1));      // where the timeline is
  else text(312, 8, playing ? (s[2] + 1) + "." + (s[3] + 1) + "." + (s[4] + 1) : "1.1.1");   // the clock runs on while stopped
  const root = s[13] | 0, scale = s[14] | 0, rn = NOTEN[root] || "C", sn = SCALEN[scale] || "";
  button(360, 5, 22, 13, rn, false, { tip: "The key's note is " + rn + ". Click to choose. The clip editor marks the notes outside the key",
    click: () => openMenu(360, 22, "THE KEY'S NOTE", NOTEN.map((nm, i) => ({ label: nm, on: i === root, pick: () => send("w_key", i, scale) }))) });
  button(384, 5, tw(sn) + 8, 13, sn, false, { tip: "The scale is " + sn + ". Click to choose",
    click: () => openMenu(384, 22, "THE SCALE", SCALEN.map((nm, i) => ({ label: nm, on: i === scale, pick: () => send("w_key", root, i) }))) });
  // from the right: the Move, the audio thread's load, the two views
  const xm = W - 50, xc = xm - 30, xs = xc - 26 - 94, cpu = Math.max(0, Math.min(1, S.cpu || 0));
  if (engine) {                                         // left of the views: hear the engine's host on this page
    const on = lis.want, dry = on && performance.now() - lis.dryAt < 5000, st = lis.said, lx = xs - 78;
    button(lx, 5, 50, 13, (cc) => { rect(lx + 4, 9, 5, 5, !on ? cc : lis.state === "on" && !dry ? ACC.ok : ACC.warn); text(lx + 12, 8, "LISTEN", cc); }, on,
      { tip: on ? "Listening to " + engineName().toLowerCase() + " here" + (lis.state === "on" ? "" : ": WAITING, nothing is heard now") + ". Pieces arriving: " + lis.rate + " a second (50 are due)" + (st ? "; " + st.ms + " milliseconds in store; run dry " + st.dry + (st.dry === 1 ? " time" : " times") : "; the player has not reported yet")
          + "; this browser's sound is " + (lis.ctx ? lis.ctx.state : "not started") + (lis.asks || lis.wakes ? "; put right by itself " + (lis.asks + lis.wakes) + (lis.asks + lis.wakes === 1 ? " time" : " times") + ", the last because " + lis.why.toLowerCase() : "") + ". Click to stop, and give it its own sound back"
        : "Hear " + engineName().toLowerCase() + "'s sound on this computer. About a quarter of a second behind: for listening, not for playing in time. It is quiet itself meanwhile, unless SPK is on", click: () => { if (lis.want) listenStop(); else listenStart(); } }, ACC.browser);
    if (on) button(lx + 52, 5, 24, 13, "SPK", listenSpk(), { tip: listenSpk() ? engineName() + " plays on too while this page listens. Click to make it quiet" : engineName() + " is quiet while this page listens. Click to let it play on too", click: () => { ui.spk = !listenSpk(); keep(); listenTell(); say(listenSpk() ? engineName() + " PLAYS ON TOO." : engineName() + " IS QUIET WHILE THIS PAGE LISTENS."); } }, ACC.browser);
  }
  if (engine) button(xm, 5, 46, 13, link === "up" ? (engine.host === "move" ? "MOVE ON" : "DESK ON") : "LOST", link === "up", { tip: link === "up" ? "The engine is on " + engineName().toLowerCase() + ". This page controls it; closing the page stops nothing" : "The engine is out of reach. It plays on by itself; the page is looking for it",
    click: () => say(link === "up" ? "THE ENGINE IS ON " + engineName() + ". THIS PAGE CONTROLS IT. CLOSING THE PAGE STOPS NOTHING." : "THE ENGINE ON " + engineName() + " IS OUT OF REACH. IT PLAYS ON BY ITSELF.") });
  else button(xm, 5, 46, 13, midiN ? "MIDI " + midiN : "MOVE --", midiN > 0, { tip: midiN ? midiN + " MIDI input" + (midiN > 1 ? "s play" : " plays") + " the chosen track" : "The engine is in this browser. Click for MIDI keyboards",
    click: () => openMenu(xm - 60, 22, "PLAYED FROM OUTSIDE", [{ label: "USE MIDI KEYBOARDS", on: midiN > 0, tip: "Let MIDI keyboards plugged into this computer play the chosen track", pick: midiOn },
      { label: "THE MOVE: NOT YET", tip: "Linking a Move comes after the web version", pick: () => say("NO MOVE IS LINKED. THAT COMES AFTER THE WEB VERSION.") }]) });
  const rs = S.res || [], dear = rs[10] > 700;         // the project reckoned at more than a Move can play
  hit(xc - 20, 5, 46, 13, { tip: "The audio thread is busy " + Math.round(cpu * 100) + " percent of the time. " + s[6] + (s[6] === 1 ? " voice sounds" : " voices sound") + (dear ? ". This project is more than a Move can play" : "") + ". Click for the meter",
    click: () => { showRes = !showRes; } });
  text(xc - 20, 8, "CPU", dear ? ACC.warn : showRes ? INK : DIM);
  well(xc, 7, 24, 9); for (let i = 0; i < 7; i++) rect(xc + 2 + i * 3, 9, 2, 5, i < Math.round(cpu * 7) ? (cpu > 0.8 ? REC : ACC.ok) : OFF);
  ["SESSION", "ARRANGE"].forEach((nm, i) => button(xs + i * 47, 5, 46, 13, nm, arrange === !!i, { tip: arrange === !!i ? nm + " view is shown" : i ? "The arrange view: the clips along a timeline, which then plays" : "The session view: clips to launch by hand",
    click: () => setArrange(!!i) }, ACC.top));
  if (s[8] & 8) { rect(xs + 47 + 39, 7, 3, 5, REC); rect(xs + 47 + 38, 8, 5, 3, REC); }      // the session is being written into the arrangement
  const keys = "SPACE PLAY   TAB NOTES OR DEVICES   A TO K KEYS", kx = 392 + tw(sn) + 12;
  if (xs - kx > tw(keys) + 12) text(kx + ((xs - kx - tw(keys)) >> 1), 8, keys, DIM);
  rect(0, 23, W, 1, LINE);
}
// the project as a file: saved from the audio thread's copy, opened into it
const projPicker = document.createElement("input");
projPicker.type = "file"; projPicker.accept = ".json,.zip,application/json,application/zip"; projPicker.style.display = "none";
document.body.appendChild(projPicker);
function saveProject() { if (node) node.port.postMessage({ save: "file" }); }
projPicker.addEventListener("change", async () => {
  const f = projPicker.files[0];
  projPicker.value = "";
  if (!f || !node) return;
  let data = new Uint8Array(await f.arrayBuffer());
  bundleIn = null;
  if (isZip(data)) {                                    // a project exported with its sounds: the folder, zipped
    try { bundleIn = await unbundle(data); } catch { bundleIn = null; }
    if (!bundleIn) { if (!(await importLibrary(data))) say("THAT ZIP HOLDS NO FEVERDREAM PROJECT. NOTHING WAS CHANGED."); return; }      // a library of presets and kits is taken in as one
    data = bundleIn.text.slice();
  } else if (presetInfo(utf8.decode(data))) { await importLibrary(data); return; }       // one preset's own file
  node.port.postMessage({ load: data, name: f.name, why: "file" }, [data.buffer]);
});
const findPicker = document.createElement("input");
findPicker.type = "file"; findPicker.multiple = true; findPicker.accept = "audio/*,.wav,.aif,.aiff,.mp3,.flac,.ogg"; findPicker.style.display = "none";
document.body.appendChild(findPicker);
findPicker.addEventListener("change", () => { const fs = [...findPicker.files]; findPicker.value = ""; findSounds(fs); });

// ---------------------------------------------------------------- the session: tracks, clips, scenes, mixer
const HEAD = 14, NROW = 8, MAXROW = 16, NGRID = NROW + 2, TABH = 12, STRIPH = 30, STAT = 14;     // at least eight rows of clips, a slot under them that adds a row, and at the foot the row that stops
// The rows of clips. A project has sixteen to a track; the page shows eight, more when asked (the slot under the last
// scene) and always enough for every clip that holds something and for the chosen one. When they do not all fit
// they scroll, and the row that stops stays where it is: at the foot of the columns, just above the meters.
let ROWS = NROW, VIS = NROW, rowTop = 0, STOPY = 0, rowSeen = -1, rowAcc = 0;
const rowY = (k) => SY + HEAD + (k - rowTop) * ROW;
const rowShown = (k) => k >= rowTop && k < rowTop + VIS;
function rowsWanted() {
  let n = Math.max(NROW, ui.rows | 0, sel.c + 1);
  if (S) for (let t = 0; t < 8; t++) { const u = tr(t).used; if (u) n = Math.max(n, 32 - Math.clz32(u)); }
  return Math.min(MAXROW, n);
}
function showRow(k) { if (k < rowTop) rowTop = k; else if (k >= rowTop + VIS) rowTop = k - VIS + 1; rowTop = Math.max(0, rowTop); }
let SY = 24, BOT = 0;                                     // where the tracks begin under the top bar; where the lower part ends
let CW = 68, SCW = 96, ROW = 13, MIXH = 44, MIXY = 0, TABY = 0, BARY = 0, STRIPY = 0, IOH = 0;
// Where things go in the part right of the browser, W wide. From the bottom: the status line, then the lower part
// (devices or the clip editor) under its tab row, whose height is the user's (ui.botH); above it the mixer, whose
// height is the user's too (ui.mixH) or, left alone, whatever the clips do not need; the clips take the rest.
function layout() {
  const bottom = H - STAT, top = SY + HEAD, maxBot = bottom - top - NGRID * 13 - 44;
  const botH = Math.max(Math.min(100, maxBot), Math.min(maxBot, +ui.botH || 212));
  TABY = bottom - botH; BARY = TABY + TABH;
  STRIPY = ui.tab === 0 ? bottom - STRIPH : bottom;
  BOT = bottom;
  IOH = ui.io ? 116 : 0;                                 // the In/Out section, shown or not (docs/M0-AUDIT.md 126)
  const area = TABY - top - IOH;
  ROWS = rowsWanted();
  const slots = ROWS + (ROWS < MAXROW ? 1 : 0), need = slots + 1;       // the rows, the slot that adds one, and the row that stops
  // a mixer left to size itself gives way to the rows: it is tall while every row has room to be tall, and short before any row must scroll
  MIXH = Math.max(44, Math.min(area - NGRID * 13, ui.mixH == null ? (area >= need * 16 + 96 ? Math.max(96, area - need * 26) : 44) : +ui.mixH || 44));
  ROW = Math.max(13, Math.min(26, Math.floor((area - MIXH) / (slots + 1))));
  MIXY = TABY - MIXH;
  STOPY = MIXY - IOH - ROW;                             // the stop row: the last thing above the In/Out section and the meters
  VIS = Math.max(1, Math.floor((STOPY - top) / ROW));
  if (rowSeen !== sel.t * 16 + sel.c) { rowSeen = sel.t * 16 + sel.c; showRow(sel.c); }      // the chosen clip is brought into view once, when it is chosen
  rowTop = Math.max(0, Math.min(Math.max(0, slots - VIS), rowTop));
  SCW = W >= 640 ? 96 : 60;
  CW = Math.max(54, Math.min(150, Math.floor((W - SCW) / 8)));
}
function drawSession() {
  const blink = Math.floor(now / 180) % 2, tall = MIXH >= 80, by = tall ? TABY - 19 : MIXY + 18, ty = (ROW - 8) >> 1;
  const fy = MIXY + 7, fh = by - 8 - fy;              // a tall mixer's meter and fader
  for (let t = 0; t < 8; t++) {
    const x = t * CW, T = tr(t), c = PAL[t], isSel = t === sel.t, name = names[t] || "";
    hit(x, SY, CW, HEAD, { tip: "Track " + (t + 1) + " " + name + ". Double-click to rename it; right-click for more", click: () => select(t, T.clip >= 0 ? T.clip : sel.t === t ? sel.c : 0), dbl: () => rename(t, Math.min(t * CW, W - 88), SY),
      menu: () => trackMenu(t) });
    fillr(x + 1, SY + 1, CW - 3, HEAD - 2, isSel ? c : OFF);      // a track's header: a block of its colour when it is the chosen one, else a dark block with its name in its colour
    text(x + 4, SY + 3, t + 1, isSel ? PAPER : c);
    ntext(x + 14, SY + 3, name, isSel ? PAPER : c, CW - (CW >= 70 ? 30 : 18));
    if (CW >= 70) {                                   // what kind of track it is; a click changes that
      const ko = hit(x + CW - 16, SY + 1, 13, HEAD - 2, { tip: name + " is " + KINDS[T.type][1] + ". Click to make it another kind of track", click: () => kindMenu(t, Math.min(x, W - 150), SY + HEAD) });
      if (ko) box(x + CW - 16, SY + 1, 13, HEAD - 2, isSel ? PAPER : c);
      icon(x + CW - 13, SY + 3, T.type === 3 ? "audio" : T.type === 2 ? "grid" : T.type === 1 ? "bars" : T.engine === 1 ? "keys" : "wave", isSel ? PAPER : c);
    }
    rect(x + CW - 1, SY + HEAD, 1, TABY - SY - HEAD, LINE);
    for (let k = rowTop; k < Math.min(ROWS, rowTop + VIS); k++) {
      const y = rowY(k), used = (T.used >> k & 1) | (madeOf(t) >> k & 1), on = T.clip === k, cue = T.queued === k, me = isSel && sel.c === k, lit = on || (cue && blink);
      // the clip itself chooses it, to edit; its button on the left plays or stops it
      const over = hit(x + 1, y, CW - 3, ROW - 1, { tip: used ? "Clip " + (k + 1) + " of " + name + (me ? ", chosen. Double-click for its notes" : ". Click to choose it; double-click for its notes")
        : "Empty slot" + (me ? ", chosen. Double-click for a new clip in it" : ". Click to choose it; double-click for a new clip in it"), click: () => select(t, k), dbl: () => { select(t, k); if (!used) newClip(t, k); ui.tab = 1; },
        menu: () => clipMenu(t, k) });
      if (recSlot(t, k)) {                              // being recorded into: red, pulsing; its button ends the recording
        const bw = Math.min(ROW + 1, 18), ix = x + 2 + ((bw - 4) >> 1), iy = y + ((ROW - 5) >> 1), note = T.type !== 3, bars = note && recNew.step >= 0 ? Math.floor(recNew.step / 16) + 1 : 0;
        fillr(x + 2, y + 1, CW - 5, ROW - 2, blink ? REC : fade(REC, 0.6));
        const ob = hit(x + 2, y + 1, bw, ROW - 2, { tip: "Recording into clip " + (k + 1) + " of " + name + ". Click to end the recording" + (note ? ": the clip is cut to the bar it has reached, and plays on" : ""),
          click: () => { if (note) recordEnd(); else audioRec(); } });
        if (ob) rect(x + 3, y + 2, bw - 1, ROW - 4, PAPER);
        rect(ix, iy, 5, 5, ob ? REC : PAPER);
        text(x + bw + 7, y + ty, (CW >= 66 ? "REC" : "") + (bars ? " " + bars : ""), PAPER);
      } else if (used) {
        const bw = Math.min(ROW + 1, 18);
        const ink = PAPER;                                // a clip is a block of its track's colour: bright while it plays, sunk while it waits
        fillr(x + 2, y + 1, CW - 5, ROW - 2, lit ? c : fade(c, over ? 0.85 : 0.68));
        const ob = hit(x + 2, y + 1, bw, ROW - 2, { tip: on ? "Stop " + name + ": clip " + (k + 1) + " is playing" : "Play clip " + (k + 1) + " of " + name,
          click: () => { if (on) send("w_launch", t, -1); else { select(t, k); send("w_launch", t, k); } } });
        if (ob) rect(x + 3, y + 2, bw - 1, ROW - 4, PAPER);
        const ic = ob ? c : PAPER, ix = x + 2 + ((bw - 4) >> 1), iy = y + ((ROW - 5) >> 1);
        if (on) rect(ix, iy, 5, 5, ic); else tri(ix, iy, ic);
        if (CW >= 86 && T.type === 3) [3, 7, 5, 8, 4].forEach((bh, i) => rect(x + CW - 15 + i * 2, y + ((ROW - bh) >> 1), 1, bh, fade(PAPER, 0.45)));     // a clip of sound
        else if (CW >= 86) for (let i = 0; i < 9; i++) rect(x + CW - 14 + (i % 3) * 3, y + ((ROW - 8) >> 1) + ((i / 3) | 0) * 3, 2, 2, fade(PAPER, 0.45));     // a clip of steps
        const cn = cnames[t] && cnames[t][k];
        ntext(x + bw + 7, y + ty, String(cn ? cn : CW >= 66 ? "CLIP " + (k + 1) : k + 1), ink, CW - bw - 10 - (CW >= 86 ? 14 : 0));
      } else {                                          // an empty slot: a dark block. On the armed track it has a record button, as Live's has
        fillr(x + 2, y + 1, CW - 5, ROW - 2, over ? GREY : OFF);
        if (isSel) {
          const bw = Math.min(ROW + 1, 18), ix = x + 2 + ((bw - 4) >> 1), iy = y + ((ROW - 5) >> 1);
          const ob = hit(x + 2, y + 1, bw, ROW - 2, { tip: T.type === 3 ? "Record sound into this slot of " + name + ": " + recWords(t).toLowerCase() + (S.state[0] > 0 ? ", from the next bar" : "")
            : "Record a new clip here: " + name + " plays this slot and what you play is written into it, a bar longer for every bar you play. Click again to end", click: () => recordClip(t, k) });
          if (ob) rect(x + 3, y + 2, bw - 1, ROW - 4, REC);
          rect(ix + 1, iy, 3, 5, ob ? PAPER : REC); rect(ix, iy + 1, 5, 3, ob ? PAPER : REC);     // a round dot
        }
        if (over && !isSel) text(x + ((CW - 6) >> 1), y + ty, "+", INK);
      }
      if (on && used) box(x + 2, y + 1, CW - 5, ROW - 2, INK);       // playing: a white edge
      if (me) { box(x + 1, y, CW - 3, ROW, INK); box(x + 2, y + 1, CW - 5, ROW - 2, INK); }      // the chosen clip: a white edge two dots thick
    }
    {   // under the clips: the track's stop. Lit while one of its clips plays; it blinks while the stop waits for its bar
      const y = STOPY, going = T.clip >= 0, wait = T.queued === -2;
      const over = hit(x + 1, y, CW - 3, ROW - 1, { tip: going ? "Stop " + name + (S.state[0] > 0 ? " at the next bar" : ": it will not start with the others") : name + " plays no clip", click: () => send("w_launch", t, -1) });
      fillr(x + 2, y + 1, CW - 5, ROW - 2, over ? GREY : WELL);
      rect(x + ((CW - 6) >> 1), y + ((ROW - 5) >> 1), 5, 5, wait ? (blink ? c : GREY) : going ? (over ? INK : c) : GREY);
    }
    if (IOH) drawIO(t, x, MIXY - IOH);
    rect(x, MIXY, CW, 1, LINE);
    if (tall) {                                         // room for a meter that stands up and a fader beside it
      const m = Math.round(Math.min(1, T.meter * 1.4) * (fh - 2)), lv = Math.round(T.level * 100), fx0 = x + 16;
      mixMeter(x + 4, fy, 8, fh, t, T.meter, name, unheard(t));
      const overF = hit(fx0, fy, 20, fh, { tip: "Level of " + name + " " + lv + ". Drag up or down", start: () => T.level,
        drag: (d, v0) => send("w_set", t, 3, 0, mixSnap(0, Math.max(0, Math.min(1, v0 - d.dy / (fh - 4))))), dbl: () => mixReset(t, 0, "LEVEL") });
      rect(fx0 + 8, fy, 3, fh, WELL);                    // a fader: a light cap in a dark slot
      fillr(fx0 + 3, fy + fh - 5 - Math.round(T.level * (fh - 5)), 13, 5, overF ? c : INK);
      const rx = x + 40, rw = CW - 44;                  // beside the fader: the three sends, the pan, the level in dB
      if (rw >= 22) {
        const row = (i, label, v, tip, id, mid) => {
          const yy = fy + i * 10, bw = rw - 9;
          if (yy + 9 > fy + fh) return;
          const ob = hit(rx, yy, rw, 9, { tip: tip + ". Drag left or right. Double-click for its first value", start: () => v, drag: (d, v0) => send("w_set", t, 3, id, mixSnap(id, Math.max(0, Math.min(1, v0 + d.dx / bw)))), dbl: () => mixReset(t, id, label) });
          text(rx, yy + 1, label, ob ? c : DIM);
          rect(rx + 8, yy + 1, bw, 7, ob ? GREY : WELL);
          if (mid) { rect(rx + 8 + (bw >> 1), yy + 2, 1, 5, GREY); rect(rx + 9 + Math.round(v * (bw - 4)), yy + 2, 2, 5, c); }
          else rect(rx + 9, yy + 2, Math.round(v * (bw - 2)), 5, c);
        };
        const pn = Math.round((T.pan - 0.5) * 200), db = T.level > 0.002 ? (40 * Math.log10(T.level * 1.25)).toFixed(1) : "-INF";
        row(0, "A", T.sends[0], name + " to return A, the " + retName(0).toLowerCase() + ": " + Math.round(T.sends[0] * 100) + " percent", 2);
        row(1, "B", T.sends[1], name + " to return B, the " + retName(1).toLowerCase() + ": " + Math.round(T.sends[1] * 100) + " percent", 3);
        row(2, "P", T.pan, name + " pan: " + (pn ? Math.abs(pn) + (pn < 0 ? " left" : " right") : "centre"), 1, true);
        if (fy + 39 <= fy + fh) text(rx, fy + 32, fitw(db + (rw >= 46 ? " DB" : ""), rw), DIM);
      } else text(fx0 + 22, fy + fh - 7, lv);
    } else {
      mixMeter(x + 3, MIXY + 5, CW - 7, 7, t, T.meter, name, unheard(t));
    }
    const nb = 3, bq = Math.min(18, Math.floor((CW - 6 - (nb - 1) * 2) / nb)), bx2 = (i) => x + 3 + i * (bq + 2), armed = t === sel.t, recOn = (S.state[8] & 2) > 0;
    button(bx2(0), by, bq, 13, String(t + 1), !T.mute, { tip: name + (T.mute ? " is muted. Click to unmute" : " is on. Click to mute"), click: () => send("w_mute", t, T.mute ? 0 : 1) }, c);
    button(bx2(1), by, bq, 13, "S", !!T.solo, { tip: name + (T.solo ? " is soloed. Click to let the others back in" : ". Click to hear it alone"), click: () => send("w_solo", t, T.solo ? 0 : 1) }, c);
    button(bx2(2), by, bq, 13, (cc) => { rect(bx2(2) + ((bq - 3) >> 1), by + 4, 3, 5, cc); rect(bx2(2) + ((bq - 5) >> 1), by + 5, 5, 3, cc); }, armed,
      { tip: armed ? name + " is armed: the keys play it, and record writes to it" : "Arm " + name + ": the keys play it, and record writes to it", click: () => select(t, T.clip >= 0 ? T.clip : sel.t === t ? sel.c : 0) }, armed && recOn ? REC : c);
  }
  const x = 8 * CW, wide = W - x >= 90;
  button(x + 2, SY + 1, 20, 11, "IO", !!ui.io, { tip: ui.io ? "The In/Out section is shown under the clips: where each track's input comes from, whether it is heard, and where its sound goes. Click to hide it" : "Show the In/Out section under the clips: where each track's input comes from (the input, the mix or another track), whether it is heard, and where its sound goes",
    click: () => { ui.io = !ui.io; keep(); say(ui.io ? "IN AND OUT SHOWN: AUDIO FROM, MONITOR AND AUDIO TO FOR EACH TRACK." : "IN AND OUT HIDDEN."); } });
  button(x + 24, SY + 1, W - x - 26, 11, W - x - 26 >= 40 ? "MASTER" : "MST", showMaster, { tip: showMaster ? "The returns and the master are shown below. Click a track to leave" : "Show the delay, reverb, chorus and master below",
    click: () => { showMaster = !showMaster; scrollX = 0; ui.tab = 0; } });
  rect(x, SY + HEAD - 1, W - x, 1, LINE);
  for (let k = rowTop; k < Math.min(ROWS, rowTop + VIS); k++) {
    const y = rowY(k);
    const over = hit(x + 1, y, W - x - 2, ROW - 1, { tip: "Launch scene " + (k + 1) + (snames[k] ? ", " + snames[k] : "") + ". Right-click to name it", click: () => send("w_scene", k), menu: () => sceneMenu(k) });
    // a scene waits for its bar while any track has its clip queued: it flashes. It is lit while every track that has a clip in its row plays that clip
    const rows = [0, 1, 2, 3, 4, 5, 6, 7].map(tr), cue = rows.some((T) => T.queued === k), mine = rows.filter((T) => T.used >> k & 1), lit = cue ? blink : mine.length > 0 && mine.every((T) => T.clip === k);
    fillr(x + 2, y + 1, W - x - 4, ROW - 2, lit ? ACC.ok : over ? GREY : OFF);
    if (lit && !cue) box(x + 2, y + 1, W - x - 4, ROW - 2, INK);
    tri(x + 8, y + ((ROW - 5) >> 1), lit ? PAPER : over ? ACC.ok : DIM); ntext(x + 16, y + ty, String(snames[k] || k + 1), lit ? PAPER : snames[k] || over ? INK : DIM, W - x - 18);
  }
  if (ROWS < MAXROW && rowShown(ROWS)) {                // under the last scene: one more row of clips
    const y = rowY(ROWS), sw = W - x - 4, label = sw >= 40 ? "ADD" : "";
    const over = hit(x + 1, y, W - x - 2, ROW - 1, { tip: "Add a row of clips: scene " + (ROWS + 1) + ". There is room for " + MAXROW + ". A right-click on a scene takes empty rows away again",
      click: () => { ui.rows = ROWS + 1; keep(); rowTop = MAXROW; say("ROW " + (ROWS + 1) + " ADDED" + (ROWS + 1 === MAXROW ? ", THE LAST THERE IS ROOM FOR." : ".")); } });
    box(x + 2, y + 1, sw, ROW - 2, over ? INK : GREY);
    text(x + 8, y + ty, "+", over ? INK : DIM); if (label) text(x + 18, y + ty, label, over ? INK : DIM);
  }
  if (ROWS + (ROWS < MAXROW ? 1 : 0) > VIS) {           // more rows than fit: the wheel moves them, and a mark at the edge says where they stand
    const top = SY + HEAD, vh = VIS * ROW, total = ROWS + (ROWS < MAXROW ? 1 : 0), th = Math.max(8, Math.round(vh * VIS / total));
    rect(W - 4, top, 3, vh, WELL); rect(W - 4, top + Math.round(rowTop / (total - VIS) * (vh - th)), 3, th, ACC.browser);
    hits.push({ x: OX, y: top, w: W, h: vh, wheel: (dx, dy) => { rowAcc += dy; const n = Math.trunc(rowAcc / ROW); if (n) { rowAcc -= n * ROW; rowTop += n; } },
      pan: { start: () => rowTop, drag: (d, v0) => { rowTop = Math.max(0, Math.min(total - VIS, v0 - Math.round(d.dy / ROW))); } } });
  }
  {   // at the foot of the scenes, level with the tracks' stops: stop every clip
    const y = STOPY, any = S.state.length > 16 && [0, 1, 2, 3, 4, 5, 6, 7].some((t) => tr(t).clip >= 0), sw = W - x - 4, label = sw >= 70 ? "STOP ALL" : sw >= 40 ? "ALL" : "";
    const over = hit(x + 1, y, W - x - 2, ROW - 1, { tip: any ? "Stop every clip" + (S.state[0] > 0 ? " at the next bar" : ": none will start with Play") : "No clip is playing", click: () => send("w_stopall") });
    fillr(x + 2, y + 1, sw, ROW - 2, over ? GREY : WELL);
    rect(x + 8, y + ((ROW - 5) >> 1), 5, 5, any ? (over ? INK : ACC.ok) : GREY);
    if (label) text(x + 18, y + ty, label, over ? INK : any ? INK : DIM);
  }
  rect(x, MIXY, W - x, 1, LINE);
  if (tall) {
    const s = S.state, m = Math.round(Math.min(1, s[5] * 1.4) * (fh - 2)), vol = Math.round(s[7] * 100), fx0 = x + 16;
    mixMeter(x + 4, fy, 8, fh, "m", s[5], "The master");
    {                                                   // the master's limiter at work (docs/DEVICES-PLAN.md 7.5): a bar down from the top, as much as it takes off, 12 dB the whole height
      const lg = s[176] > 0 && s[176] <= 1 ? s[176] : 1, gr = -20 * Math.log10(lg), lh = Math.round(Math.min(1, gr / 12) * (fh - 4));
      if (lh > 0) rect(x + 13, fy + 4, 2, lh, ACC.fx);
      hit(x + 12, fy, 4, fh, { tip: gr >= 0.1 ? "The limiter is taking " + gr.toFixed(1) + " dB off the loudest moments, so nothing passes 0 dB" : "The limiter: it takes the loudest moments down so nothing passes 0 dB. It is doing nothing now" });
    }
    const overF = hit(fx0, fy, 20, fh, { tip: "Volume " + vol + ". Drag up or down", start: () => s[7], drag: (d, v0) => send("w_master", Math.max(0, Math.min(1, v0 - d.dy / (fh - 4)))) });
    rect(fx0 + 8, fy, 3, fh, WELL);
    fillr(fx0 + 3, fy + fh - 5 - Math.round(s[7] * (fh - 5)), 13, 5, overF ? PAL[sel.t] : INK);
    text(fx0 + 22, fy + fh - 7, vol);
  } else {
    const vol = Math.round(S.state[7] * 100) + "", mw = W - x - 6 - 28;      // a short mixer: the output's meter, and its volume as a number
    mixMeter(x + 3, MIXY + 5, mw, 7, "m", S.state[5], "The master");
    button(W - 28, MIXY + 3, 25, 11, vol, false, { tip: "Volume " + vol + ". Drag up or down", start: () => S.state[7], drag: (d, v0) => send("w_master", Math.max(0, Math.min(1, v0 - d.dy / 100))) });
  }
  // the line between the clips and the mixer is a handle
  const overM = grip(0, MIXY - 3, W, 7, { tip: "Drag to resize the mixer. Double-click to let it size itself", cursor: "ns-resize", start: () => MIXH, drag: (d, v0) => { ui.mixH = Math.max(44, v0 - d.dy); }, dbl: () => { ui.mixH = null; } });
  if (overM || (drag && drag.r.cursor === "ns-resize" && drag.p.y < TABY)) rect(0, MIXY, W, 1, PAL[sel.t]);
}
// What a right-click opens: on a track's header, a scene, a clip. Each begins with its name
function trackMenu(t) {
  const T = tr(t), name = trackName(t), x = mouse.x, y = mouse.y;
  openMenu(x, y, "TRACK " + (t + 1) + " " + name, [
    { label: "RENAME", tip: "Give " + name + " a name of up to eleven letters", pick: () => { if (arrange) setArrange(false); rename(t, Math.min(t * CW, W - 88), SY); } },
    { label: "KIND OF TRACK", tip: name + " is " + KINDS[T.type][1] + ". Make it another kind: a synth, a sampler, a kit or an audio track", pick: () => setTimeout(() => kindMenu(t, x - BWID, y), 0) },
    { label: T.mute ? "UNMUTE" : "MUTE", tip: T.mute ? "Let " + name + " be heard again" : "Silence " + name, pick: () => send("w_mute", t, T.mute ? 0 : 1) },
    { label: T.solo ? "END THE SOLO" : "SOLO", tip: T.solo ? "Let the other tracks back in" : "Hear " + name + " alone", pick: () => send("w_solo", t, T.solo ? 0 : 1) },
    { label: "STOP ITS CLIP", tip: "Stop " + name, pick: () => send("w_launch", t, -1) },
    { label: "COPY THE TRACK", tip: "Remember " + name + " whole, to paste it over another track: its instrument, its sounds, its effects, its mix and every clip. " + CMDKEY + "+C does the same with a track's header chosen", pick: () => copyTrack(t) },
    { label: "PASTE OVER IT", tip: clipboard && clipboard.kind === "track" ? name + " becomes a copy of " + trackName(clipboard.t) + ". Undo brings back what it was" : clipboard && clipboard.kind === "device" ? "Put the copied " + clipboard.entry.device + " on " + name : "No track or device is copied yet",
      pick: () => { if (!clipboard || clipboard.kind === "clip") return say("NO TRACK OR DEVICE IS COPIED YET."); if (clipboard.kind === "track") pasteTrack(t); else { if (t !== sel.t) select(t, tr(t).clip >= 0 ? tr(t).clip : 0); pasteChosen(); } } },
    ...(T.type === 0 || T.type === 2 ? [{ label: "SAVE AS A RACK", tip: name + "'s " + (T.type === 2 ? "kit" : "instrument") + " with its effects, MIDI effects, modulators and macros, kept under a name as yours: the track is the rack (docs/DEVICES-PLAN.md 1.3)", pick: () => { if (t !== sel.t) select(t, tr(t).clip >= 0 ? tr(t).clip : 0); saveKitAsk(true); } }] : []),
    ...(T.type === 0 || T.type === 2 || T.type === 4 ? [{ label: "LOAD A RACK", tip: "One of your racks in place of " + name + "'s instrument and devices. Undo brings back what it had", pick: () => setTimeout(() => rackMenu(t, x - BWID, y), 0) }] : []),
    { label: "ROUTES: IN AND OUT", tip: "Where " + name + "'s sound and notes go, whether its notes go out as MIDI, which keys from outside it plays, and whether it hears the input", pick: () => { select(t, tr(t).clip >= 0 ? tr(t).clip : 0); ui.tab = 2; keep(); } }]);
}
function sceneMenu(k) {
  openMenu(mouse.x, mouse.y, "SCENE " + (k + 1) + (snames[k] ? " " + snames[k] : ""), [
    { label: "RENAME", tip: "Give scene " + (k + 1) + " a name of up to eleven letters", pick: () => nameScene(k) },
    { label: "LAUNCH", tip: "Play this row of clips on every track", pick: () => send("w_scene", k) },
    ...(ROWS > NROW ? [{ label: "TAKE EMPTY ROWS AWAY", tip: "Show eight rows again, or as many as hold a clip. Nothing is deleted: a row is only hidden", pick: () => { ui.rows = NROW; keep(); if (sel.c >= NROW) select(sel.t, 0); rowTop = 0; say("THE EMPTY ROWS AT THE END ARE PUT AWAY."); } }] : [])]);
}
// A new clip in an empty slot (docs/M0-AUDIT.md 111): a bar long, with nothing in it yet, as a double click makes one in Live
const madeOf = (t) => { let m = 0; if (model && model.tracks[t]) for (const q of model.tracks[t].clips) if (q.name) m |= 1 << q.i; return m; };      // the slots a clip was made in by hand, with nothing in it yet: it has its name
function newClip(t, k) {
  if (tr(t).type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: ITS CLIPS ARE RECORDED, OR A SOUND IS DROPPED ON A SLOT.");
  send("w_cliplen", t, k, 16); send("w_clipname", t, k, "CLIP " + (k + 1));      // (named, which is what tells an empty clip from an empty slot)
  say("A NEW CLIP IN SLOT " + (k + 1) + " OF " + trackName(t) + ": ONE BAR, EMPTY. ITS NOTES ARE BELOW.");
}
function deleteClip(t, k) {                             // the slot empty again; a clip that plays is stopped first. Undo brings it back
  if (!((tr(t).used | madeOf(t)) >> k & 1)) return say("SLOT " + (k + 1) + " OF " + trackName(t) + " IS EMPTY ALREADY.");
  const nm = (cnames[t] && cnames[t][k]) || "CLIP " + (k + 1);
  if (tr(t).clip === k) send("w_launch", t, -1);
  send("w_clipop", t, k, 0);
  say(nm + " OF " + trackName(t) + " DELETED. UNDO BRINGS IT BACK.");
}
function clipMenu(t, k) {
  const used = (tr(t).used | madeOf(t)) >> k & 1, on = tr(t).clip === k;
  select(t, k);
  openMenu(mouse.x, mouse.y, "CLIP " + (k + 1) + " OF " + trackName(t), [
    { label: "RENAME", tip: "Give this clip a name of up to eleven letters", pick: nameClip },
    { label: on ? "STOP" : "PLAY", tip: on ? "Stop " + trackName(t) : used ? "Play this clip" : "Play this empty slot: the track falls silent", pick: () => send("w_launch", t, on ? -1 : k) },
    { label: "COPY", tip: "Remember this clip, to paste it into another slot", pick: () => copyClip(t, k) },
    { label: "PASTE HERE", tip: clipboard && clipboard.kind === "clip" ? "Put the copied clip in this slot, replacing what is there" : "No clip is copied yet", pick: () => {
      if (!clipboard || clipboard.kind !== "clip") return say("NO CLIP IS COPIED YET. COPY A CLIP FIRST.");
      send("w_clipcopy", clipboard.t, clipboard.c, t, k); say("PASTED INTO CLIP " + (k + 1) + " OF " + trackName(t)); } },
    ...(used ? [{ label: "DELETE", tip: "Take this clip out: its slot is empty again. Undo brings it back. The Delete key does the same for the chosen clip", pick: () => deleteClip(t, k) }]
      : [{ label: "NEW CLIP", tip: "A new clip here, a bar long and empty. A double click on the slot does the same", pick: () => { newClip(t, k); ui.tab = 1; } }]),
    ...(tr(t).type === 3 ? [{ label: "GRAB...", tip: "The last bars of what was just heard become this clip's sound: resampling after the fact. A list asks how many bars", pick: () => { const pt = { x: mouse.x, y: mouse.y }; setTimeout(() => grabMenu(pt, t, -1, k), 0); } }] : [])]);
}
// A track's kind. Changing it keeps the track's clips, effects and mix and replaces its sequencer and its sound. It is
// a step of undo (docs/M0-AUDIT.md 89), so nothing is asked.
const DIRWORD = ["forward", "in reverse", "forward and back", "in any order"];
const KINDS = [["SYNTH", "a synth track: notes play an instrument"], ["SAMPLER", "a sampler track: notes play one sound across the keys"], ["KIT", "a kit: sixteen pads, each a drum"], ["AUDIO", "an audio track: its clips are sound, played in time"], ["EMPTY", "an empty track: no instrument until a device is added"]];
// What an empty track can be given (docs/M0-AUDIT.md 93): the track becomes that kind. A step of undo
// An instrument put on a track, in place of the one it has (docs/M0-AUDIT.md 104): a synth's engine is changed where it
// stands; a sampler, a kit or a track with none becomes a synth of that kind. ei: the instrument, or -1 for a SAMPLER.
// Returns whether it went there, having said why not where it did not.
function putInst(t, ei, pi = 0) {
  const T = tr(t), nm = names[t] || "TRACK " + (t + 1);
  if (T.type === 3) { say(nm + " IS AN AUDIO TRACK: ITS CLIPS ARE SOUND, AND IT HAS NO INSTRUMENT TO REPLACE."); return false; }
  if (ei < 0) {
    if (T.type === 1) { say(nm + " IS A SAMPLER ALREADY."); return false; }
    send("w_tracktype", t, 1, 0); seldev = "";
    say(nm + " IS NOW A SAMPLER." + (T.type === 4 ? "" : " ITS CLIPS AND EFFECTS WERE KEPT. UNDO BRINGS BACK WHAT IT WAS.")); return true;
  }
  if (T.type === 0) { send("w_engine", t, ei, pi); return true; }
  send("w_tracktype", t, 0, ei + 1); if (pi) send("w_engine", t, ei, pi); seldev = "";
  if (T.type !== 4) say(nm + (T.type === 2 ? "'S DRUM RACK" : "'S SAMPLER") + " WAS REPLACED BY " + ENGINES[ei] + ". ITS CLIPS AND EFFECTS WERE KEPT. UNDO BRINGS IT BACK.");
  return true;
}
// what an instrument's header lists to take its place: the sampler, and every synth
function instSwap(t) {
  const T = tr(t), name = names[t] || "TRACK " + (t + 1);
  return [{ label: "SAMPLER", on: T.type === 1, tip: "A sampler: one sound played across the keys. The track's sound is replaced", pick: () => putInst(t, -1) },
    ...ENGINES.map((nm, i) => ({ label: nm, on: T.type === 0 && T.engine === i, tip: nm + ": the track's sound is replaced", pick: () => { if (putInst(t, i) && T.type === 0) say(name + " IS NOW " + nm + " " + PRESETS[i][0]); } }))];
}
function addDeviceMenu(t, x, y) {
  const name = names[t] || "TRACK " + (t + 1), go = (type, eng, nm) => () => { send("w_tracktype", t, type, eng); seldev = ""; say(nm + " ADDED TO " + name + ". UNDO TAKES IT OUT AGAIN."); };
  openMenu(x, y, "ADD DEVICE", [{ label: "DRUM RACK", tip: "A kit: pads in two banks of sixteen, each a drum sampler or a drum synth", pick: go(2, 0, "A DRUM RACK") },
    { label: "SAMPLER", tip: "One sound played across the keys", pick: go(1, 0, "A SAMPLER") },
    ...ENGINES.map((nm, i) => ({ label: nm, tip: nm + ": a synth", pick: go(0, i + 1, nm) })),
    { label: "AUDIO", tip: "An audio track's player: its clips are sound, played in time. It has no sequencer", pick: go(3, 0, "THE AUDIO PLAYER") }]);
}
function removeDevice(t) {
  const name = names[t] || "TRACK " + (t + 1);
  send("w_tracktype", t, 4); seldev = ""; say(name + "'S INSTRUMENT WAS TAKEN OUT. ITS CLIPS AND EFFECTS WERE KEPT. UNDO BRINGS IT BACK.");
}
// A rack onto track t (docs/DEVICES-PLAN.md 1.3): a kit's on a kit track, an instrument's on a synth track or an empty one
function rackMenu(t, x, y) {
  const T = tr(t), rows = T.type === 2 ? library.kits.filter((k) => kitKind(k.text).chain || kitKind(k.text).fx).map((k) => ({ label: k.name + "  KIT", tip: "Your rack " + k.name + ": its pads, effects, MIDI effects, modulators and macros in place of the track's. Undo brings these back", pick: () => setTimeout(() => loadKit(k, t, true), 0) }))
    : T.type === 0 || T.type === 4 ? library.presets.map((p) => [p, presetFor(p)]).filter(([, f]) => f.here && f.kind === "chain").map(([p, f]) => ({ label: p.name + "  " + f.device, tip: "Your rack " + p.name + ": " + f.device + " with its devices and macros in place of the track's. Undo brings these back", pick: () => loadChain(p, t, f) })) : [];
  if (T.type === 1 || T.type === 3) return say(trackName(t) + " IS " + (T.type === 1 ? "A SAMPLER" : "AN AUDIO") + " TRACK. A RACK IS A KIT'S OR AN INSTRUMENT'S, AND GOES ON A KIT, A SYNTH OR AN EMPTY TRACK.");
  if (!rows.length) return say("YOU HAVE NO RACK FOR " + trackName(t) + " YET. SAVE AS A RACK, IN THE SAME LIST, KEEPS ONE.");
  openMenu(x, y, "LOAD A RACK", rows);
}
function kindMenu(t, x, y) {
  const name = names[t] || "TRACK " + (t + 1), cur = tr(t).type;
  openMenu(x, y, name + " IS A", KINDS.map(([label, what], k) => ({ label: label + (k === cur ? "  NOW" : ""), on: k === cur, tip: k === cur ? name + " is " + what : "Make " + name + " " + what + ". Its clips, effects and mix are kept; its sound is replaced. Undo brings it back",
    pick: () => { if (k === cur) return; send("w_tracktype", t, k); seldev = ""; say(name + " IS NOW " + what.split(":")[0].toUpperCase() + ". ITS CLIPS AND EFFECTS WERE KEPT. UNDO BRINGS IT BACK."); } })));
}
// how many steps a sound of that many seconds lasts at this tempo: whole bars by halves and doubles, a quarter bar to sixteen
function fitSteps(secs) {
  const bars = secs * S.state[1] / 240;
  let best = 0.25;
  while (best < 16 && bars > best * 1.4142) best *= 2;
  return best * 16;
}
// the place among an audio track's sixteen sounds that a new sound for clip c goes into: the clip's own if no other clip plays it, else a free one
function audioPlace(t, c) {
  const L = model.tracks[t].clips, mine = clipOf(model, t, c).au, used = new Set(L.filter((q) => q.au && q.i !== c).map((q) => q.au[0] - 1));
  if (mine && !used.has(mine[0] - 1)) return mine[0] - 1;
  for (let i = 0; i < 16; i++) if (!used.has(i)) return i;
  return -1;
}
let pendingFit = null;                                  // a clip whose length waits to be fitted to its sound, once the engine has said how long that is
function drawEdit() {                                   // a name being typed: over its track's header, wide enough for all of it
  if (!edit) return;
  const t = edit.t, c = edit.scene !== undefined ? ACC.top : PAL[t], ex = edit.x, ey = edit.y, v = nameIn.value;
  const a = nameIn.selectionStart == null ? v.length : nameIn.selectionStart, b = nameIn.selectionEnd == null ? a : nameIn.selectionEnd;
  const ew = edit.max ? 28 + edit.max * 6 : 87;
  rect(ex, ey, ew, HEAD - 1, PAPER); box(ex, ey, ew, HEAD - 1, c);
  rect(ex + 2, ey + 2, 11, 9, c); text(ex + 5, ey + 3, edit.save !== undefined ? "+" : (edit.scene !== undefined ? edit.scene : edit.clip !== undefined ? edit.clip : t) + 1, PAPER);
  cased(() => {
    const ax = ex + 16 + (a ? tw(v.slice(0, a)) + 1 : 0);
    if (b > a) rect(ax - 1, ey + 2, tw(v.slice(a, b)) + 2, 9, c);
    text(ex + 16, ey + 3, v);
    if (b > a) text(ax, ey + 3, v.slice(a, b), PAPER);
    else if (Math.floor(now / 400) % 2) rect(ax - 1, ey + 2, 1, 9, c);
  });
}
// a track's name is typed into a real text field that sits unseen over the header, so a phone's keyboard, paste and a
// screen reader all work; the screen draws what it holds
const nameIn = document.createElement("input");
nameIn.type = "text"; nameIn.maxLength = 11; nameIn.spellcheck = false; nameIn.autocapitalize = "words";
nameIn.setAttribute("aria-label", "Track name");
nameIn.style.cssText = "position:absolute;left:0;top:0;width:120px;height:20px;border:0;padding:0;opacity:0;pointer-events:none;font-size:16px";
document.body.appendChild(nameIn);
let edit = null;
let cnames = [], snames = [], clipboard = null;          // what the clips and the scenes are called; the clip last copied
const clipName = (t, c) => (cnames[t] && cnames[t][c]) || "CLIP " + (c + 1);
// Where a name is typed when its caller has no place of its own for it (docs/M0-AUDIT.md 109): over the thing that was
// pressed or right-clicked to ask for it, a row of the browser at its name. nameSpot: that thing, as it was drawn.
let nameSpot = null;
function spotAt(key) {
  const b = key ? browAt.get(key) : null;
  if (b) return [b.x - BWID - 16, b.y - 2];
  const r = nameSpot;
  return r ? [Math.min(r.x - BWID, W - 88), r.y + Math.max(-2, (r.h - HEAD) >> 1)] : [0, TABY + TABH + 2];
}
function rename(t, x, y, what) {                        // x, y: where the name is, in the part right of the browser. what: { clip } or { scene } for one of those; else the track
  const r = cv.getBoundingClientRect(), k = r.width / FW;
  edit = { t, x, y, ...what };
  nameIn.maxLength = edit.max || 11;
  nameIn.value = edit.raw ? edit.def : edit.save !== undefined ? tidy(edit.def) : edit.scene !== undefined ? snames[edit.scene] || "" : edit.clip !== undefined ? (cnames[t] && cnames[t][edit.clip]) || "" : names[t] || "";
  nameIn.style.left = r.left + (BWID + x) * k + "px"; nameIn.style.top = r.top + y * k + "px";
  nameIn.focus(); nameIn.select();
}
function renameEnd(ok) {
  if (!edit) return;
  const e = edit, t = e.t, name = nameIn.value.replace(/[^ -~]/g, "").replace(/\|/g, "").trim().slice(0, e.max || 11);
  edit = null;
  if (e.save !== undefined) { if (ok) { if (e.ask) e.ask(name); else if (e.save === "kit" || e.save === "chain") saveKit(t, name, e.save === "chain"); else if (e.save === "synthchain") saveChain(t, name); else savePreset(t, e.save, name, e.pad); } }
  else if (ok && e.scene !== undefined) { snames[e.scene] = name; send("w_scenename", e.scene, name); say(name ? "SCENE " + (e.scene + 1) + " IS NOW " + name : "SCENE " + (e.scene + 1) + " HAS NO NAME"); }
  else if (ok && e.clip !== undefined) { (cnames[t] = cnames[t] || [])[e.clip] = name; send("w_clipname", t, e.clip, name); say(name ? "CLIP " + (e.clip + 1) + " OF " + (names[t] || "") + " IS NOW " + name : "THE CLIP HAS NO NAME"); }
  else if (ok && name && name !== names[t]) { names[t] = name; send("w_rename", t, name); say("TRACK " + (t + 1) + " IS NOW " + name); }
  cv.focus();
}
function nameScene(k) { if (arrange) setArrange(false); showRow(k); rename(0, Math.max(0, W - 88), rowY(k) + ((ROW - HEAD) >> 1), { scene: k }); }
function nameClip() { const t = sel.t, c = sel.c; if (!arrange && rowShown(c)) rename(t, Math.min(t * CW, W - 88), rowY(c) + ((ROW - HEAD) >> 1), { clip: c }); else rename(t, ...spotAt(), { clip: c }); }
nameIn.addEventListener("keydown", (e) => { e.stopPropagation(); if (e.key === "Enter") renameEnd(true); else if (e.key === "Escape") renameEnd(false); });
nameIn.addEventListener("keyup", (e) => e.stopPropagation());
nameIn.addEventListener("blur", () => renameEnd(true));

// ---------------------------------------------------------------- the arrange view: the tracks' clips along a timeline
// Each track is a row and time runs across in bars. An item is one of the track's clips for a number of bars. Drag
// across an empty stretch to lay the track's chosen clip there (its C button chooses which); drag an item to move it
// and its right edge to change its length; Delete takes the chosen one out. On the ruler a click moves the playhead
// and a drag sets the loop. While this view is up the timeline plays, not the session's launches.
const TLW = 108, BWD = 24, APAT = ["d25", "d50", "d75", "hl", "vl", "d12", "d25", "d50"], HEADC = ACC.clip;
let arrange = false, arrX = 0, selArr = null, ghost = null, ARH = 20, lastLoop = [0, 4];
const arrClip = new Array(8).fill(-1);
function setArrange(on) { arrange = on; selArr = null; if (on && S && (S.state[8] & 8)) send("w_arrrec", 0); send("w_arrmode", on ? 1 : 0); }     // the timeline cannot play and be written at once
function arrParse() {
  const a = S.arr || [], out = [];
  let o = 0;
  for (let t = 0; t < 8; t++) {
    const n = a[o++] || 0, list = [];
    for (let i = 0; i < n; i++, o += 5) list.push({ bar: a[o] | a[o + 1] << 8, len: a[o + 2] | a[o + 3] << 8, clip: a[o + 4] });
    out.push(list);
  }
  return out;
}
function brush(t) {                                     // the clip a track lays down: the one its C button shows
  if (arrClip[t] >= 0) return arrClip[t];
  if (t === sel.t) return sel.c;
  const used = tr(t).used;
  for (let k = 0; k < 16; k++) if (used >> k & 1) return k;
  return 0;
}
function drawArrange() {
  const s = S.state, items = arrParse(), top = SY + HEAD, ox = OX, gx = TLW, gw = W - gx, playing = s[0] > 0, abar = s[9], frac = s[12], la = s[10], ln = s[11];
  ARH = Math.max(14, Math.min(30, Math.floor((TABY - top) / 8)));
  const AR = ARH, last = Math.max(16, ...items.flat().map((i) => i.bar + i.len)) + 16;
  if (playing && !drag) { const px = abar * BWD - arrX; if (px < 0 || px > gw - BWD) arrX = abar * BWD; }      // keep the playhead in sight
  arrX = Math.max(0, Math.min(Math.max(0, last * BWD - gw), arrX));
  const sx = Math.round(arrX), bx = (b) => gx + b * BWD - sx, barAt = (p) => Math.max(0, Math.floor((p.x - ox - gx + sx) / BWD));
  const mb = mouse.x - ox >= gx ? barAt(mouse) : -1;
  // the corner: the loop, and the way to the master's devices
  const lt = ln ? "LOOP " + (la + 1) + "-" + (la + ln) : "NO LOOP";
  const ol = hit(0, SY, 64, HEAD, { tip: ln ? "The loop is bars " + (la + 1) + " to " + (la + ln) + ". Click to take it off" : "No loop. Click to bring the last one back, or drag along the ruler",
    click: () => { if (ln) { lastLoop = [la, ln]; send("w_arrloop", la, 0); } else send("w_arrloop", lastLoop[0], lastLoop[1]); } });
  text(3, SY + 3, lt.slice(0, 10), ol ? PAL[sel.t] : INK);
  button(66, SY + 1, 40, 11, "MASTER", showMaster, { tip: showMaster ? "The returns and the master are shown below. Click a track to leave" : "Show the delay, reverb, chorus and master below",
    click: () => { showMaster = !showMaster; scrollX = 0; ui.tab = 0; } });
  rect(0, SY + HEAD - 1, W, 1, LINE);
  rect(gx - 1, SY, 1, TABY - SY, LINE);
  // the tracks, down the left
  for (let t = 0; t < 8; t++) {
    const y = top + t * AR, T = tr(t), c = PAL[t], isSel = t === sel.t, name = names[t] || "", ty = (AR - 8) >> 1, bc = brush(t);
    hit(0, y, TLW - 1, AR, { tip: "Track " + (t + 1) + " " + name + ". Double-click to rename it", click: () => { selArr = null; select(t, t === sel.t ? sel.c : bc); }, dbl: () => rename(t, 0, y + ((AR - HEAD) >> 1)) });
    if (isSel) rect(0, y, TLW - 1, AR - 1, c);
    rect(2, y + ty - 1, 11, 9, isSel ? PAPER : c);
    text(5, y + ty, t + 1, isSel ? c : PAPER);
    ntext(16, y + ty, name, isSel ? PAPER : INK, 36);
    const by = y + ((AR - 11) >> 1), put = (x, w, label, on, o) => { rect(x, by, w, 11, PAPER); button(x, by, w, 11, label, on, o, c); };
    put(56, 22, "C" + (bc + 1), false, { tip: name + " lays down clip " + (bc + 1) + " when you drag along its row. Click to choose another",
      click: () => openMenu(ox + 56, by + 12, "LAY DOWN", Array.from({ length: ROWS }, (_, k) => ({ label: "CLIP " + (k + 1) + (T.used >> k & 1 ? "" : "  EMPTY"), on: k === bc, pick: () => { arrClip[t] = k; } }))) });
    put(80, 12, "M", !!T.mute, { tip: name + (T.mute ? " is muted. Click to unmute" : ". Click to mute"), click: () => send("w_mute", t, T.mute ? 0 : 1) });
    put(93, 12, "S", !!T.solo, { tip: name + (T.solo ? " is soloed. Click to let the others back in" : ". Click to hear it alone"), click: () => send("w_solo", t, T.solo ? 0 : 1) });
    rect(0, y + AR - 1, W, 1, t === 7 ? INK : GREY);
  }
  // the timeline: clipped to its own part of the screen
  clip = { x: gx, y: SY, w: gw, h: TABY - SY };
  g.save(); g.beginPath(); g.rect(gx, SY, gw, TABY - SY); g.clip();
  for (let b = Math.floor(sx / BWD); bx(b) < W; b++) {      // the ruler
    const x = bx(b);
    rect(x, SY + (b % 4 ? 8 : 0), 1, b % 4 ? HEAD - 9 : HEAD - 1, b % 4 ? GREY : INK);
    text(x + 3, SY + 3, b + 1, b % 4 ? DIM : INK);
    if (b % 4 === 0) rect(x, top, 1, 8 * AR, GREY);
  }
  if (ln) { dith(bx(la), SY + HEAD - 5, ln * BWD, 4, "d50", HEADC); rect(bx(la), SY + HEAD - 6, 1, 5, HEADC); rect(bx(la + ln) - 1, SY + HEAD - 6, 1, 5, HEADC); }
  hit(gx, SY, gw, HEAD, { tip: mb >= 0 ? "Bar " + (mb + 1) + ". Click to move the playhead here; drag along to set the loop; double-click to take the loop off" : "",
    start: (p) => barAt(p), click: (p) => send("w_arrseek", barAt(p)), dbl: () => send("w_arrloop", la, 0),
    drag: (d, b) => { const e = barAt(mouse); send("w_arrloop", Math.min(b, e), Math.abs(e - b) + 1); } });
  for (let t = 0; t < 8; t++) {                         // the rows of items
    const y = top + t * AR, c = PAL[t], name = names[t] || "", bc = brush(t), two = AR >= 22;
    const paint = (b) => { const e = barAt(mouse); ghost = { t, bar: Math.min(b, e), len: Math.abs(e - b) + 1, clip: bc }; };
    hit(gx, y, gw, AR - 1, { tip: mb >= 0 ? name + ", bar " + (mb + 1) + ", empty. Drag along to lay clip " + (bc + 1) + " here; double-click for four bars of it" : "",
      start: (p) => barAt(p), drag: (d, b) => paint(b), end: () => { ghost = null; },
      drop: () => { if (ghost) { send("w_arrput", t, ghost.bar, ghost.len, ghost.clip); selArr = { t, bar: ghost.bar }; } },
      click: () => { selArr = null; if (t !== sel.t) select(t, bc); },
      dbl: (p) => { const b = barAt(p), nx = Math.min(...items[t].filter((i) => i.bar > b).map((i) => i.bar), b + 4); send("w_arrput", t, b, nx - b, bc); selArr = { t, bar: b }; } });
    for (const it of items[t]) {
      const x = bx(it.bar), w = it.len * BWD - 1;
      if (x + w < gx || x > W) continue;
      const here = (s[8] & 1) > 0 && abar >= it.bar && abar < it.bar + it.len, me = selArr && selArr.t === t && selArr.bar === it.bar, label = clipName(t, it.clip);
      const moved = (d) => Math.max(0, it.bar + Math.round(d.dx / BWD)), longer = (d) => Math.max(1, it.len + Math.round(d.dx / BWD));
      const over = hit(x, y, w, AR - 1, { tip: label + " of " + name + ", bars " + (it.bar + 1) + " to " + (it.bar + it.len) + ". Drag to move it; drag its right edge for its length; double-click for its notes; Delete takes it out",
        click: () => { selArr = { t, bar: it.bar }; seldev = ""; select(t, it.clip); selArr = { t, bar: it.bar }; }, dbl: () => { select(t, it.clip); selArr = { t, bar: it.bar }; ui.tab = 1; },
        drag: (d) => { ghost = { t, bar: moved(d), len: it.len, clip: it.clip }; }, end: () => { ghost = null; },
        drop: () => { if (ghost && ghost.bar !== it.bar) { send("w_arrset", t, it.bar, ghost.bar, it.len); selArr = { t, bar: ghost.bar }; } } });
      hit(x + w - 4, y, 5, AR - 1, { tip: "The end of " + label + ". Drag to make it longer or shorter", cursor: "ew-resize",
        drag: (d) => { ghost = { t, bar: it.bar, len: longer(d), clip: it.clip }; }, end: () => { ghost = null; },
        drop: () => { if (ghost && ghost.len !== it.len) send("w_arrset", t, it.bar, it.bar, ghost.len); } });
      rect(x, y + 1, w, AR - 3, PAPER);
      box(x, y + 1, w, AR - 3, over || me ? c : fade(c, 0.6));
      if (me) box(x + 1, y + 2, w - 2, AR - 5, c);
      const lw = Math.min(w - 2, two ? w - 2 : cased(() => tw(label)) + 6);
      if (here) rect(x + 1, y + 2, lw, two ? 9 : AR - 5, c);
      if (w > 14) ntext(x + 3, y + (two ? 3 : (AR - 8) >> 1), label, here ? PAPER : INK, w - 4);
      if (two) { rect(x + 1, y + 11, w - 2, 1, over || me ? c : fade(c, 0.6)); dith(x + 2, y + 13, w - 4, AR - 17, APAT[t], c); }
      else if (w - lw > 6) dith(x + lw + 2, y + 3, w - lw - 4, AR - 7, APAT[t], c);
    }
    if (ghost && ghost.t === t) {                       // where a dragged or new item would lie
      const x = bx(ghost.bar), w = ghost.len * BWD - 1;
      dith(x, y + 1, w, AR - 3, "d50", c); box(x, y + 1, w, AR - 3, c);
      rect(x + 2, y + 3, tw("CLIP " + (ghost.clip + 1)) + 4, 9, PAPER); text(x + 4, y + 4, "CLIP " + (ghost.clip + 1), c);
    }
  }
  const px = Math.round(bx(abar) + frac * BWD);          // the playhead
  rect(px, SY, 1, 8 * AR + HEAD, HEADC); rect(px - 3, SY, 7, 4, HEADC);
  g.restore(); clip = null;
  hits.push({ x: ox + gx, y: SY, w: gw, h: TABY - SY, wheel: (dx, dy) => { arrX += Math.abs(dx) > Math.abs(dy) ? dx : dy; }, pan: { start: () => arrX, drag: (d, v0) => { arrX = v0 - d.dx; } } });
}

// ---------------------------------------------------------------- listening: the host's sound, heard on this page
// (docs/M0-AUDIT.md 59; the design is RemoteFM1 for Move's). The engine's host sends what it plays, twenty
// milliseconds a piece; this plays it through a small store of sound that rides out the network's unevenness: a
// little is kept back before playing begins, more after each time it runs dry, and it is played a touch faster when
// too much has gathered. The host itself is quiet meanwhile, unless SPK asks it to play on. Leaving the page, or
// hiding it, ends the listening, so the host is never left silent by a page nobody is looking at.
class ListenStore {
  constructor(outRate) {
    this.N = 65536; this.buf = new Float32Array(this.N * 2);      // a second and a half, two channels
    this.step = 44100 / outRate; this.least = 6615; this.most = 22050;      // kept back: 150 ms, to 500 ms
    this.dry = 0; this.skips = 0; this.taken = 0;
    this.clear();
  }
  clear() { this.w = 0; this.r = 0; this.going = false; this.back = this.least; this.calm = 0; }
  put(pcm) {                                            // two 16-bit channels, one after the other
    const n = pcm.length >> 1, m = this.N - 1;
    if (this.w + n - this.r > this.N - 8) { this.r = this.w + n - this.back; this.skips++; }      // nowhere to put it: the oldest is let go
    for (let i = 0; i < n; i++) { const o = ((this.w + i) & m) * 2; this.buf[o] = pcm[2 * i] / 32768; this.buf[o + 1] = pcm[2 * i + 1] / 32768; }
    this.w += n; this.taken += n;
  }
  take(L, R) {
    const n = L.length, m = this.N - 1, b = this.buf;
    if (this.w - this.r > this.back + 17640) { this.r = this.w - this.back; this.skips++; }      // far too much has gathered: jump to where it should be
    const step = this.w - this.r > this.back + 2646 ? this.step * 1.02 : this.step;            // somewhat too much: a fiftieth faster
    for (let i = 0; i < n; i++) {
      const have = this.w - this.r;
      if (!this.going && have >= this.back) this.going = true;
      if (this.going && have < 2) { this.going = false; this.dry++; this.calm = 0; this.back = Math.min(this.most, this.back + 2205); }     // ran dry: more is kept back from now on
      if (!this.going) { L[i] = 0; R[i] = 0; continue; }
      const k = Math.floor(this.r), f = this.r - k, a = (k & m) * 2, c = ((k + 1) & m) * 2;
      L[i] = b[a] + (b[c] - b[a]) * f; R[i] = b[a + 1] + (b[c + 1] - b[a + 1]) * f;
      this.r += step;
    }
    this.calm += n * this.step;
    if (this.calm > 20 * 44100 && this.back > this.least) { this.back = Math.max(this.least, this.back - 882); this.calm = 0; }       // twenty seconds without running dry: a little less
  }
  said() { return { ms: Math.round((this.w - this.r) / 44.1), back: Math.round(this.back / 44.1), dry: this.dry, skips: this.skips, taken: this.taken, going: this.going }; }
}
const lis = { want: false, state: "off", ctx: null, node: null, store: null, gain: null, hb: 0, said: null, dryAt: 0, seq: -1, gaps: 0, pieces: 0,
  gotAt: 0, saidAt: 0, rate: 0, was: 0, asks: 0, wakes: 0, why: "" };      // when a piece last came, when the player last reported; pieces a second; what the watch has had to do
const listenSpk = () => ui.spk === true;
function listenTell() { if (node && node.port && engine) node.port.postMessage({ listen: { on: lis.want, spk: listenSpk() } }); }
// The player that plays the store: off the page's thread where the browser allows it, else on it. Made again by the
// watch if it has stopped reporting.
async function listenPlayer() {
  if (lis.node) { try { lis.node.disconnect(); } catch {} lis.node.onaudioprocess = null; lis.node = null; lis.store = null; }
  if (window.isSecureContext && lis.ctx.audioWorklet && !new URLSearchParams(location.search).has("sp")) {      // (?sp: the other way, for a check)
    if (!lis.module) {
      const src = ListenStore.toString() + '\nregisterProcessor("fd-listen", class extends AudioWorkletProcessor {\n constructor() { super(); this.s = new ListenStore(sampleRate); this.t = 0; this.port.onmessage = (e) => { if (e.data === "clear") this.s.clear(); else this.s.put(new Int16Array(e.data)); }; }\n process(_, o) { this.s.take(o[0][0], o[0][1] || o[0][0]); if ((this.t += o[0][0].length) >= sampleRate / 4) { this.t = 0; this.port.postMessage(this.s.said()); } return true; }\n});';
      const url = URL.createObjectURL(new Blob([src], { type: "application/javascript" }));
      await lis.ctx.audioWorklet.addModule(url); URL.revokeObjectURL(url);
      lis.module = true;
    }
    lis.node = new AudioWorkletNode(lis.ctx, "fd-listen", { numberOfInputs: 0, outputChannelCount: [2] });
    lis.node.port.onmessage = (e) => listenSaid(e.data);
  } else {                                              // a plain http page (the Move's own) is given no worklet: the same store, on this thread
    lis.store = new ListenStore(lis.ctx.sampleRate);
    lis.node = lis.ctx.createScriptProcessor(2048, 0, 2);
    let t = 0;
    const store = lis.store;
    lis.node.onaudioprocess = (e) => { const o = e.outputBuffer; store.take(o.getChannelData(0), o.getChannelData(1)); if ((t += o.length) >= lis.ctx.sampleRate / 4) { t = 0; listenSaid(store.said()); } };
  }
  lis.node.connect(lis.gain);
  lis.saidAt = performance.now();
}
// Once a second while listening (docs/M0-AUDIT.md 61): the host is told again that this page listens, and each link of
// the chain is looked at, because any of them can stop while the button still says LISTEN. The browser's own sound
// paused: it is woken. The player gone quiet: it is made again. No piece from the host for two seconds: the light
// says so; for five: the asking is begun afresh. What was done is counted, and the button's tip says where it stands.
function listenWatch() {
  if (!lis.want) return;
  const t = performance.now(), up = link === "up";
  lis.rate = lis.pieces - lis.was; lis.was = lis.pieces;
  listenTell();
  if (lis.ctx && lis.ctx.state !== "running") { lis.wakes++; lis.why = "THE BROWSER HAD PAUSED ITS SOUND"; lis.ctx.resume().catch(() => {}); }
  else if (lis.ctx && t - lis.saidAt > 2500) { lis.wakes++; lis.why = "THE PLAYER HAD STOPPED"; listenPlayer().catch(() => {}); }
  if (up && t - lis.gotAt > 5000 && t - lis.askedAt > 5000) {     // nothing is arriving: stop asking, and ask afresh
    lis.asks++; lis.askedAt = t; lis.why = "NO SOUND WAS ARRIVING FROM " + engineName();
    node.port.postMessage({ listen: { on: false, spk: listenSpk() } });
    setTimeout(() => { if (lis.want) { if (lis.store) lis.store.clear(); else if (lis.node) lis.node.port.postMessage("clear"); listenTell(); } }, 150);
    say("NO SOUND WAS ARRIVING FROM " + engineName() + ". ASKING FOR IT AGAIN.");
  }
  lis.state = !up || t - lis.gotAt > 2000 || (lis.ctx && lis.ctx.state !== "running") ? "wait" : lis.said && lis.said.going ? "on" : "wait";
}
async function listenStart() {                          // from a click: a browser lets sound begin only from one
  if (!engine) return say("THE ENGINE IS IN THIS BROWSER: ITS SOUND IS HERE ALREADY.");
  if (link !== "up") return say("THE ENGINE ON " + engineName() + " IS OUT OF REACH. THERE IS NOTHING TO HEAR.");
  try {
    if (!lis.ctx) {
      lis.ctx = new (window.AudioContext || window.webkitAudioContext)({ latencyHint: "interactive" });
      lis.gain = lis.ctx.createGain(); lis.gain.connect(lis.ctx.destination);
      const asked = new URLSearchParams(location.search).get("vol");     // ?vol=N: a page asked to be that loud listens that loud
      lis.gain.gain.value = asked !== null ? Math.pow(Math.max(0, Math.min(100, +asked || 0)) / 100, 2) : 1;
      await listenPlayer();
    }
    await lis.ctx.resume();
  } catch { lis.state = "off"; return say("THIS BROWSER WOULD NOT START THE SOUND. NOTHING IS HEARD HERE."); }
  if (lis.store) lis.store.clear(); else lis.node.port.postMessage("clear");
  lis.want = true; lis.state = "wait"; lis.seq = -1; lis.said = null; lis.gotAt = lis.saidAt = lis.askedAt = performance.now(); lis.was = lis.pieces; lis.rate = 0;
  listenTell();
  clearInterval(lis.hb); lis.hb = setInterval(listenWatch, 1000);    // said again each second: a page that has stopped saying so is let go by the host. And the chain is looked at
  say("LISTENING TO " + engineName() + " HERE. " + (listenSpk() ? "IT PLAYS ON TOO." : "IT IS QUIET ITSELF MEANWHILE: SPK LETS IT PLAY ON TOO."));
}
function listenStop(why) {
  if (!lis.want) return;
  lis.want = false; lis.state = "off";
  clearInterval(lis.hb);
  listenTell();
  if (lis.ctx) lis.ctx.suspend().catch(() => {});
  if (why !== "quiet") say("NO LONGER LISTENING HERE. " + engineName() + " HAS ITS OWN SOUND BACK.");
}
function listenGot(d) {                                 // a piece of the host's sound
  if (!lis.want || !lis.node) return;
  if (lis.seq >= 0 && d.seq !== ((lis.seq + 1) >>> 0)) lis.gaps++;
  lis.seq = d.seq; lis.pieces++; lis.gotAt = performance.now();
  if (lis.store) lis.store.put(d.sound); else lis.node.port.postMessage(d.sound.buffer, [d.sound.buffer]);
}
function listenSaid(s) { if (lis.said && s.dry > lis.said.dry) lis.dryAt = performance.now(); lis.said = s; lis.saidAt = performance.now(); if (lis.want && performance.now() - lis.gotAt < 2000) lis.state = s.going ? "on" : "wait"; }
document.addEventListener("visibilitychange", () => { if (document.hidden && lis.want) listenStop("quiet"); });
addEventListener("pagehide", () => { if (lis.want) listenStop("quiet"); });

// ---------------------------------------------------------------- the browser: what can be loaded, down the left
// Double-click a thing to load it on the chosen track, or drag it to a track. It folds to a rail, and its right edge
// is a handle.
let PRESETS = [["BASS", "LEAD", "PAD", "PLUCK"], ["E PIANO", "BELL", "FM BASS", "ORGAN", "BRASS"], ["NYLON", "STEEL", "HARP", "MUTED", "KOTO"]];     // until the catalog says
let BWID = 0, bscroll = 0, bsel = "", carry = null, bseen = false;
// the box that finds a thing by name: a field of the page's own, out of sight, that takes the typing
const findIn = document.createElement("input");
findIn.type = "text"; findIn.maxLength = 20; findIn.spellcheck = false; findIn.autocapitalize = "characters";
findIn.setAttribute("aria-label", "Find in the browser");
findIn.style.cssText = "position:absolute;left:0;top:0;width:120px;height:20px;border:0;padding:0;opacity:0;pointer-events:none;font-size:16px";
document.body.appendChild(findIn);
findIn.addEventListener("input", () => { bfind = findIn.value.toUpperCase().replace(/[^ -~]/g, ""); bscroll = 0; });
findIn.addEventListener("keydown", (e) => { e.stopPropagation(); if (e.key === "Escape") { bfind = ""; findIn.value = ""; findIn.blur(); } else if (e.key === "Enter") findIn.blur(); });
findIn.addEventListener("keyup", (e) => e.stopPropagation());
findIn.addEventListener("focus", () => { bfocus = true; });
findIn.addEventListener("blur", () => { bfocus = false; });
function findFocus() { const r = cv.getBoundingClientRect(); findIn.style.left = r.left + 90 + "px"; findIn.style.top = r.top + 40 + "px"; findIn.value = bfind; findIn.focus(); }
const bopen = {};                                       // (what the folding list kept; the kinds are a column now)
// The browser in two columns, as Live's (docs/M0-AUDIT.md 57): the kinds of thing down the left, the things of the
// chosen kind on the right, under a box to find one by name and the marks to narrow them by: what device a thing is
// for, and what sort of sound it is. A thing that can be heard has a small player under the list.
const BCATS = [["PRESETS", "keys", "Your presets: what Save as a preset kept"], ["KITS", "drum", "Your kits: what Save the kit kept. Loaded, a track's effects stay"], ["RACKS", "fx", "Your racks: a kit or an instrument with the track's effects, MIDI effects, modulators and macros, what Save as a rack kept. A chain saved before racks were loads as one"], ["SOUNDS", "wave", "The synths' sounds"],
  ["INSTRUMENTS", "keys", "The instruments themselves: the sampler and the synths"], ["DRUM SYNTHS", "drum", "Drum synths, for a kit's pads"], ["MULTISAMPLE", "keys", "Sampled instruments, for MULTI: SFZ files and DecentSampler presets"], ["SAMPLES", "bars", "Samples, for a sampler, a kit's pad or an audio clip"],
  ["MIDI FX", "note", "MIDI effects, which change a track's notes before its instrument gets them"], ["AUDIO FX", "fx", "Effects, for a track's chain"], ["SEQUENCERS", "steps", "What plays a track's clips"], ["TAGS", "", "Your own tags for samples: made, renamed and forgotten here"]];
// What a preset of yours is tagged (docs/M0-AUDIT.md 106): the first tag a FIZZ sound came with, else YOURS.
const tagOf = new WeakMap();
function presetTag(q) {
  if (!tagOf.has(q)) { let g = ""; try { const j = JSON.parse(q.text); if (j && Array.isArray(j.tags) && j.tags[0]) g = String(j.tags[0]).toUpperCase().slice(0, 8); } catch { } tagOf.set(q, g || "YOURS"); }
  return tagOf.get(q);
}
const SOUND_TAG = { BASS: "BASS", "FM BASS": "BASS", LEAD: "LEAD", PAD: "PAD", PLUCK: "PLUCK", NYLON: "PLUCK", STEEL: "PLUCK", HARP: "PLUCK", MUTED: "PLUCK", KOTO: "PLUCK", "E PIANO": "KEYS", ORGAN: "KEYS", BELL: "BELL", BRASS: "BRASS",
  EP: "KEYS", CLAV: "KEYS", "GLASS PAD": "PAD", HOLLOW: "PAD", STRINGS: "PAD", DRONE: "PAD", "SQUARE LEAD": "LEAD", METAL: "BELL", MARIMBA: "PLUCK", WOBBLE: "BASS", FEEDBACK: "FX", "NOISE-ISH": "FX" };     // (FM TONE's, by FIZZ's kinds)
const FX_TAG = { DRIVE: "DIRT", CRUSH: "DIRT", LOFI: "DIRT", FILTER: "TONE", EQ: "TONE", COMP: "DYNAMICS", GATE: "DYNAMICS", TREMOLO: "MOVEMENT", CHORUS: "MOVEMENT", WOBBLE: "MOVEMENT", DELAY: "SPACE", REVERB: "SPACE",
  "CAT DELAY": "SPACE", "CAT VERB": "SPACE", ECHO: "SPACE", BLACKHOLE: "SPACE", "TAPE ECHO": "SPACE", "CAT LOFI": "DIRT", DESTROY: "DIRT", CASSETTE: "DIRT", RINGS: "DIRT",
  "CAT COMP": "DYNAMICS", DUCK: "DYNAMICS", LIMIT: "DYNAMICS", "CAT CHOR": "MOVEMENT", FLANGER: "MOVEMENT", PHASER: "MOVEMENT", MOTION: "MOVEMENT", "DJ EQ": "TONE" };
const drumTag = (n) => /KICK/.test(n) ? "KICK" : /SNARE|RIM/.test(n) ? "SNARE" : /CLAP|SNAP/.test(n) ? "CLAP" : /HAT|OPEN/.test(n) ? "HAT" : /TOM/.test(n) ? "TOM" : /CRASH|RIDE/.test(n) ? "CYMBAL" : "PERC";
let bcat = "SOUNDS", bfind = "", bfocus = false;
// Marks (docs/M0-AUDIT.md 64): the stars, none to five, and the tags a person gives a sample. Kept in this browser
// with their presets and kits. A mark remembers what its sample is called and where it is, so that every marked
// sample can be listed whatever folder is open.
const marks = () => library.marks || (library.marks = {}), userTags = () => library.tags || (library.tags = []);
const markOf = (key) => marks()[key] || { r: 0, t: [] };
function markSet(it, change) {
  const was = markOf(it.mk), m = { r: was.r | 0, t: [...(was.t || [])], name: it.label, ref: it.ref };
  change(m);
  if (!m.r && !m.t.length) delete marks()[it.mk]; else marks()[it.mk] = m;
  keepLibrary();
}
function star(x, y, col) { rect(x + 2, y, 1, 5, col); rect(x, y + 2, 5, 1, col); rect(x + 1, y + 1, 3, 3, col); }      // a small star: five dots across
function tagNew(then) {                                 // a tag of your own, named in the field every name is typed in
  rename(sel.t, ...spotAt(), { save: "ask", def: "", what: "TAG", ask: (name) => {
    name = name.toUpperCase();
    if (!name) return say("A TAG NEEDS A NAME.");
    if (!userTags().includes(name)) userTags().push(name);
    keepLibrary();
    if (then) then(name);
    say("YOUR TAG " + name + (then ? " IS ON IT." : " IS MADE. A RIGHT-CLICK ON A SAMPLE, A PRESET OR A KIT OF YOURS PUTS IT ON."));
  } });
}
// Your tags on a preset or a kit of yours (docs/M0-AUDIT.md 109): kept on it, as { tags } beside its name
const keptTags = (one) => one.tags || [];
const tagUses = (tg) => Object.values(marks()).filter((m) => (m.t || []).includes(tg)).length + [...library.presets, ...library.kits].filter((q) => keptTags(q).includes(tg)).length;
function keptTagMenu(one) {
  const has = (tg) => keptTags(one).includes(tg), put = (tg) => { one.tags = has(tg) ? keptTags(one).filter((q) => q !== tg) : [...keptTags(one), tg]; keepLibrary(); say(has(tg) ? "YOUR TAG " + tg + " IS ON " + one.name + "." : "YOUR TAG " + tg + " IS OFF " + one.name + "."); };
  openMenu(mouse.x, mouse.y, "TAGS OF " + one.name, [...userTags().map((tg) => ({ label: tg, on: has(tg), tip: has(tg) ? "Take your tag " + tg + " off " + one.name : "Put your tag " + tg + " on " + one.name, pick: () => put(tg) })),
    { label: "NEW TAG...", tip: "Make a tag of your own and put it on " + one.name, pick: () => setTimeout(() => tagNew((name) => { if (!has(name)) { one.tags = [...keptTags(one), name]; keepLibrary(); } }), 0) }]);
}
function tagMenu(it) {
  const has = (tg) => markOf(it.mk).t.includes(tg);
  openMenu(mouse.x, mouse.y, "TAGS OF " + it.label, [...userTags().map((tg) => ({ label: tg, on: has(tg), tip: has(tg) ? "Take your tag " + tg + " off " + it.label : "Put your tag " + tg + " on " + it.label,
    pick: () => markSet(it, (m) => { const i = m.t.indexOf(tg); if (i >= 0) m.t.splice(i, 1); else m.t.push(tg); }) })),
    { label: "NEW TAG...", tip: "Make a tag of your own and put it on " + it.label, pick: () => setTimeout(() => tagNew((name) => markSet(it, (m) => { if (!m.t.includes(name)) m.t.push(name); })), 0) }]);
}
function sampleMenu(it) {
  const r = markOf(it.mk).r;
  openMenu(mouse.x, mouse.y, it.label, [{ label: "LOAD ON " + trackName(sel.t), tip: "As a double-click does", pick: () => it.load(sel.t) },
    ...[5, 4, 3, 2, 1, 0].map((n) => ({ label: n ? n + (n > 1 ? " STARS" : " STAR") : "NO STARS", on: r === n, tip: n ? "Give " + it.label + " " + n + (n > 1 ? " stars" : " star") : "Take its stars away", pick: () => markSet(it, (m) => { m.r = n; }) })),
    { label: "TAGS...", tip: "Put your own tags on " + it.label + ", or take them off", pick: () => setTimeout(() => tagMenu(it), 0) },
    ...(it.ref && it.ref.place === 0 ? libMenu(it.ref.rel, false, it.label) : [])]);
}
// a sample as a row of the browser, from what it is: a starter sound, or a file in a library
function sampleItem(label, ref, tag) {
  const it = ref.builtin !== undefined
    ? { label, kind: "sample", dev: "STARTER", tag, mk: "builtin:" + ref.builtin, ref, hear: { builtin: ref.builtin }, load: (t) => loadStarter(t, ref.builtin, label) }
    : { label, kind: "sample", tag, mk: "lib:" + ref.place + ":" + ref.rel, ref, hear: { url: libBase + "/libfile/" + ref.place + "/" + enc(ref.rel) },
      load: (t) => (libFar || ref.place === 4 ? loadFar(t, libBase + "/libfile/" + ref.place + "/" + enc(ref.rel), ref.file, label) : loadHostFile(t, ref.path, label)) };
  it.menu = () => sampleMenu(it);
  return it;
}
function markedItems(f) {                               // every marked sample that the chosen stars and tag let through
  const mine = userTags().includes(f.tag);
  return Object.values(marks()).filter((m) => m.ref && (m.r | 0) >= (f.stars | 0) && (!mine || (m.t || []).includes(f.tag))).map((m) => sampleItem(m.name, m.ref, "")).sort((a, b) => markOf(b.mk).r - markOf(a.mk).r || (a.label < b.label ? -1 : 1));
}
function loadStarter(t, i, label) {                     // a starter sound onto a track: a kit's chosen pad, a sampler, or an audio track's chosen clip
  const T = tr(t), nm = names[t] || "TRACK " + (t + 1), pad = t === sel.t ? curSlot(t) : 0;
  if (T.type === 3) {
    const c = t === sel.t ? sel.c : 0, at = audioPlace(t, c);
    if (at < 0) return say(nm + " HOLDS SIXTEEN SOUNDS, WHICH IS ALL IT CAN. EMPTY A CLIP FIRST.");
    send("w_builtin", t, at, i); send("w_audioclip", t, c, 0, at, 0); select(t, c); pendingFit = { t, c, until: now + 2000 };
    return say("LOADED " + label + " INTO CLIP " + (c + 1) + " OF " + nm);
  }
  if (T.type === 4) return say(nm + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
  if (T.type === 0 && !smpLike(T)) return say(nm + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
  send("w_builtin", t, T.type === 2 ? pad : poolSlot(t), i); say("LOADED " + label + (T.type === 2 ? " ON " + slotWords(t, pad) + " OF " : " ON ") + nm);
}
// A name that nothing in the list has yet: the one asked for, or it with the next number after it
function freeName(base, taken) {
  const b = tidy(base) || "MINE", has = (s) => taken.some((q) => sameName(q, s));
  if (!has(b)) return b;
  for (let n = 2; n < 1000; n++) { const s2 = b.slice(0, 11 - String(n).length - 1).trim() + " " + n; if (!has(s2)) return s2; }
  return b;
}
// One of your presets or kits, by a right-click on it in the browser: loaded, given another name, copied, forgotten
// A kit or a preset of yours renamed where it stands in the browser's list (docs/M0-AUDIT.md 106): from its menu, by a
// second click on it once it is chosen, or by Command or Control with R
let browList = [], bkeep = "";                          // bkeep: a row chosen by the keys, brought into view as little as will do                                      // the rows of the browser's list as last drawn, for the arrow keys
const browAt = new Map();                               // where each row of the list was drawn last: its key, to where its name begins
let renameWait = 0;
function keptRename(kind, one) {
  const list = kind === "kit" ? library.kits : library.presets, same = (q) => q !== one && (kind === "kit" || (q.device === one.device && isChain(q) === isChain(one))), what = kind === "kit" ? "KIT" : (one.device || "") + (isChain(one) ? " RACK" : " PRESET");
  const key = (kind === "kit" ? "your kit" : one.device + (isChain(one) ? " chain" : " preset")) + one.name;
  rename(sel.t, ...spotAt(key), { save: "ask", def: one.name, what, ask: (name) => {
    if (!name || name === one.name) return;
    if (list.some((q) => same(q) && sameName(q.name, name))) return say("YOU HAVE A " + what + " CALLED " + name + " ALREADY. IT KEEPS ITS NAME, AND SO DOES THIS ONE.");
    const was = one.name; one.name = name; try { const j = JSON.parse(one.text); j.name = name; one.text = JSON.stringify(j); } catch {}
    keepLibrary(); bsel = (kind === "kit" ? "your kit" : one.device + (isChain(one) ? " chain" : " preset")) + name;
    say("YOUR " + what + " " + was + " IS NOW " + name + ".");
  } });
}
function keptMenu(kind, one) {
  const list = kind === "kit" ? library.kits : library.presets, same = (q) => q !== one && (kind === "kit" || (q.device === one.device && isChain(q) === isChain(one))), what = kind === "kit" ? "KIT" : (one.device || "") + (isChain(one) ? " RACK" : " PRESET");
  const named = (q, name) => { q.name = name; try { const j = JSON.parse(q.text); j.name = name; q.text = JSON.stringify(j); } catch {} };
  openMenu(mouse.x, mouse.y, "YOUR " + what + " " + one.name, [
    { label: "LOAD ON " + trackName(sel.t), tip: "As a double-click does", pick: () => setTimeout(() => (kind === "kit" ? loadKit(one, sel.t, ui.bcat === "RACKS") : loadPreset(one, sel.t)), 0) },
    { label: "RENAME", tip: "Give your " + what.toLowerCase() + " " + one.name + " another name. A second click on it in the list does the same, and so does Command or Control with R", pick: () => setTimeout(() => keptRename(kind, one), 0) },
    { label: "TAGS...", tip: "Put a tag of yours on " + one.name + ", or take one off. The browser's tag buttons then show only what carries it", pick: () => setTimeout(() => keptTagMenu(one), 0) },
    { label: "MAKE A COPY", tip: "A second one like it, under the next free name", pick: () => { const copy = JSON.parse(JSON.stringify({ ...one, sound: undefined, sounds: undefined })); if (one.sound) copy.sound = one.sound; if (one.sounds) copy.sounds = one.sounds;
      named(copy, freeName(one.name, list.filter((q) => kind === "kit" || q.device === one.device).map((q) => q.name))); list.push(copy); keepLibrary(); say("COPIED YOUR " + what + " " + one.name + " AS " + copy.name + "."); } },
    { label: "FORGET", tip: "Delete your " + what.toLowerCase() + " " + one.name + " from this browser. Projects that used it keep what they took from it", pick: () => setTimeout(() => openMenu(mouse.x, mouse.y, "FORGET " + one.name + "?", [
      { label: "YES. THIS CANNOT BE UNDONE", pick: () => { if (kind === "kit") library.kits = library.kits.filter((q) => q !== one); else library.presets = library.presets.filter((q) => q !== one); keepLibrary(); say("FORGOT YOUR " + what + " " + one.name + "."); } },
      { label: "NO, KEEP IT", pick: () => {} }]), 0) }]);
}
// The sample libraries of the engine's host (docs/M0-AUDIT.md 58): the person's own samples and the Move's factory
// ones, where the page controls an engine that has them. The host lists a folder (GET lib/P/...) and hands out a
// file to be heard (GET libfile/P/...); it writes nothing and names nothing outside the two. A sample is loaded by
// its path on that host: the project points at the file where it is.
const LIBS = [{ name: "STARTER", has: true }, { name: "MY SAMPLES", has: false }, { name: "MOVE LIBRARY", has: false }, { name: "PROJECTS", has: true }];      // (the last: the sounds projects keep themselves, docs/M0-AUDIT.md 119)
let projLib = false;                                    // the host lists its projects' kept sounds (its place 4)
let bplace = 0;
const bpath = ["", "", "", ""], libCache = new Map(), enc = (rel) => rel.split("/").map(encodeURIComponent).join("/");
// Where the libraries are (docs/M0-AUDIT.md 63): this page's own host when that is an engine's; else the Move on the
// network (move.local, or ?move=name:port), which lets a page of this computer read them. From there a file cannot be
// pointed at, the engine being in this browser: it is fetched and put into this page's engine, as a file of this
// computer's is.
const MOVE_AT = "http://" + (new URLSearchParams(location.search).get("move") || "move.local:7730");
let libBase = ".", libFar = false;
const libWhere = () => (libFar ? "the Move at " + MOVE_AT.slice(7) : engineName().toLowerCase());
async function libProbe(far) {
  libBase = far ? MOVE_AT : "."; libFar = far;
  for (const p of [0, 1]) try { const r = await fetch(libBase + "/lib/" + p, { cache: "no-store", signal: AbortSignal.timeout(4000) }); if (r.ok) { libCache.set(p + ":", await r.json()); LIBS[p + 1].has = true; } } catch {}
  projLib = false; try { const r = await fetch(libBase + "/lib/4", { cache: "no-store", signal: AbortSignal.timeout(4000) }); if (r.ok) { libCache.set("4:", await r.json()); projLib = true; } } catch {}
  for (const p of [0, 3]) try { const r = await fetch(libBase + "/lib/inst/" + p, { cache: "no-store", signal: AbortSignal.timeout(4000) }); if (r.ok) { libCache.set("i" + p + ":", await r.json()); instLibs[p] = true; } } catch {}
  try { const r = await fetch(libBase + "/lib/2", { cache: "no-store", signal: AbortSignal.timeout(4000) }); if (r.ok) { const j = await r.json(); libCache.set("2:", j); moveKits = j.dirs.length + j.files.length > 0; } } catch {}
}
// The Move's own kits (docs/M0-AUDIT.md 64): the engine's host lists them (place 2 of its libraries) and hands one
// out written as a kit of Feverdream's, each pad naming one of the Move's samples where it lies. Where the engine is
// in this page and the Move is across the network, the kit's samples are fetched and kept by the page, as one sample
// loaded from there is.
let moveKits = false, kplace = 0;
const kitLabel = (file) => file.replace(/\.json$/i, "").replace(/ Kit(?= |$)/i, "").toUpperCase();
function moveKitRows() {
  const top = libList(2, ""), rows = [];
  if (!top) return [{ head: "READING THE MOVE'S KITS..." }];
  for (const dir of top.dirs) {
    const L = libList(2, dir);
    if (!L) { rows.push({ head: "READING " + dir.toUpperCase() + "..." }); continue; }
    L.files.forEach((f) => { const rel = dir + "/" + f, label = kitLabel(f); rows.push({ label, kind: "Move kit", tag: dir.toUpperCase(), icon: "drum", kit: () => fetchMoveKit(rel, label), load: (t) => loadMoveKit(rel, label, t),
      menu: () => openMenu(mouse.x, mouse.y, "THE MOVE'S KIT " + label, [{ label: "LOAD ON " + trackName(sel.t), tip: "As a double-click does", pick: () => setTimeout(() => loadMoveKit(rel, label, sel.t), 0) }]) }); });
  }
  if (!rows.length) rows.push({ head: "NONE FOUND." });
  return rows;
}
const moveKitGot = new Map();                         // the last few of the Move's kits read: a kit tried and then kept is read once
async function fetchMoveKit(rel, label) {
  if (moveKitGot.has(rel)) return moveKitGot.get(rel);
  try {
    const r = await fetch(libBase + "/lib/kit/2/" + enc(rel), { cache: "no-store" });
    if (!r.ok) throw new Error("not there");
    const text = await r.text(), j = JSON.parse(text), k = { name: j.name || label, text, sounds: [], move: true };
    if (libFar) {                                       // the engine is in this page: the kit's samples are fetched from the Move
      const root = (libCache.get("1:") || {}).dir || "", pads = j.devices.filter((d) => d.role === "pad" && d.path && root && d.path.startsWith(root + "/"));
      say("FETCHING THE " + pads.length + " SOUNDS OF " + k.name + " FROM THE MOVE...");
      await Promise.all(pads.map(async (d) => {
        try { const q = await fetch(libBase + "/libfile/1/" + enc(d.path.slice(root.length + 1)), { cache: "no-store" });
          if (q.ok) k.sounds.push({ slot: d.at, name: d.path.slice(d.path.lastIndexOf("/") + 1).replace(/\.[^.]+$/, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23), wav: new Uint8Array(await q.arrayBuffer()) }); } catch {}
      }));
    }
    if (moveKitGot.size >= 4) moveKitGot.delete(moveKitGot.keys().next().value);
    moveKitGot.set(rel, k);
    return k;
  } catch { say("COULD NOT READ THE MOVE'S KIT " + label + "."); return null; }
}
async function loadMoveKit(rel, label, t) {
  if (tr(t).type !== 2) return say(trackName(t) + " IS NOT A KIT. A KIT GOES ON A KIT TRACK.");
  const seq = ++kitSeq, k = await fetchMoveKit(rel, label);
  if (k && seq === kitSeq) loadKit(k, t);
}
async function loadFar(t, url, file, label) {           // a file of the Move's, from a page whose engine is here: fetched, then loaded as this computer's own would be
  if (tr(t).type === 4) return say((names[t] || "") + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
  if (tr(t).type === 0 && !smpLike(tr(t)) && !isZones(t)) return say((names[t] || "") + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
  say("FETCHING " + label + (libFar ? " FROM THE MOVE..." : "..."));
  try {
    const r = await fetch(url, { cache: "no-store" });
    if (!r.ok) throw new Error("not there");
    const ab = await r.arrayBuffer();
    if (t !== sel.t) select(t, tr(t).clip >= 0 ? tr(t).clip : 0);
    await loadFile({ name: file, arrayBuffer: async () => ab });
  } catch { say("COULD NOT FETCH " + label + " FROM THE MOVE."); }
}
function libList(place, rel) {                          // a folder's listing, asked for once; null while it is on its way
  const key = place + ":" + rel;
  if (!libCache.has(key)) {
    libCache.set(key, null);
    fetch(libBase + "/lib/" + place + (rel ? "/" + enc(rel) : ""), { cache: "no-store" }).then((r) => (r.ok ? r.json() : Promise.reject())).then((j) => libCache.set(key, j)).catch(() => libCache.set(key, { dirs: [], files: [], bad: true }));
  }
  return libCache.get(key);
}
function loadHostFile(t, path, label) {                     // a file of the host's onto a track: a kit's chosen pad, a sampler, or an audio track's chosen clip
  const T = tr(t), nm = names[t] || "TRACK " + (t + 1);
  if (T.type === 4) return say(nm + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
  if (isZones(t)) return zonesAdd(t, [{ path, name: path.slice(path.lastIndexOf("/") + 1) }]);
  if (T.type === 0 && !smpLike(T)) return say(nm + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
  if (path.length >= 160) return say("THAT FILE'S PATH IS " + path.length + " LETTERS LONG, AND A PROJECT KEEPS 159 AT THE MOST. MOVE OR RENAME IT.");
  if (T.type === 3) {
    const c = t === sel.t ? sel.c : 0, at = audioPlace(t, c);
    if (at < 0) return say(nm + " HOLDS SIXTEEN SOUNDS, WHICH IS ALL IT CAN. EMPTY A CLIP FIRST.");
    send("w_padfile", t, at, path); send("w_audioclip", t, c, 0, at, 0); select(t, c); pendingFit = { t, c, until: now + 2000 };
    return say("LOADED " + label + " INTO CLIP " + (c + 1) + " OF " + nm);
  }
  const slot = T.type === 2 ? (t === sel.t ? curSlot(t) : 0) : poolSlot(t);
  send("w_padfile", t, slot, path);
  say("LOADED " + label + (T.type === 2 ? " ON " + slotWords(t, slot) + " OF " : " ON ") + nm);
}
// a sound file's samples, for hearing it: a WAV or an AIFF, folded to one channel, its first thirty seconds
function pcmOf(ab) {
  const v = new DataView(ab), id = (o) => String.fromCharCode(v.getUint8(o), v.getUint8(o + 1), v.getUint8(o + 2), v.getUint8(o + 3));
  if (ab.byteLength < 44) return null;
  let ch = 0, bits = 0, rate = 0, at = -1, bytes = 0, little = true, float = false;
  if (id(0) === "RIFF" && id(8) === "WAVE") {
    for (let o = 12; o + 8 <= ab.byteLength;) {
      const k = id(o), n = v.getUint32(o + 4, true);
      if (k === "fmt ") { let tag = v.getUint16(o + 8, true); ch = v.getUint16(o + 10, true); rate = v.getUint32(o + 12, true); bits = v.getUint16(o + 22, true); if (tag === 0xFFFE && n >= 26) tag = v.getUint16(o + 32, true); float = tag === 3; if (tag !== 1 && tag !== 3) return null; }
      else if (k === "data") { at = o + 8; bytes = Math.min(n, ab.byteLength - at); break; }
      o += 8 + n + (n & 1);
    }
  } else if (id(0) === "FORM" && (id(8) === "AIFF" || id(8) === "AIFC")) {
    little = false;
    for (let o = 12; o + 8 <= ab.byteLength;) {
      const k = id(o), n = v.getUint32(o + 4);
      if (k === "COMM") {
        ch = v.getUint16(o + 8); bits = v.getUint16(o + 14);
        const e = (v.getUint16(o + 16) & 0x7FFF) - 16383 - 63; rate = (v.getUint32(o + 18) * 4294967296 + v.getUint32(o + 22)) * Math.pow(2, e);
        if (id(8) === "AIFC" && n >= 22) { const cmp = id(o + 26); little = cmp === "sowt"; float = cmp === "fl32" || cmp === "FL32"; if (!little && !float && cmp !== "NONE" && cmp !== "twos") return null; }
      } else if (k === "SSND") { const off = v.getUint32(o + 8); at = o + 16 + off; bytes = Math.min(n - 8 - off, ab.byteLength - at); }
      o += 8 + n + (n & 1);
    }
  } else return null;
  const bps = (bits + 7) >> 3;
  if (at < 0 || ch < 1 || ch > 8 || bps < 1 || bps > 4 || rate < 1000 || (float && bps !== 4)) return null;
  const frames = Math.min(Math.floor(bytes / (ch * bps)), Math.floor(rate * 30)), pcm = new Float32Array(frames);
  for (let i = 0; i < frames; i++) {
    let x = 0;
    for (let c = 0; c < ch; c++) {
      const o = at + (i * ch + c) * bps;
      x += float ? v.getFloat32(o, little) : bps === 1 ? (little ? (v.getUint8(o) - 128) / 128 : v.getInt8(o) / 128) : bps === 2 ? v.getInt16(o, little) / 32768
        : bps === 3 ? (little ? (v.getUint8(o) | v.getUint8(o + 1) << 8 | v.getInt8(o + 2) << 16) : (v.getInt8(o) << 16 | v.getUint8(o + 1) << 8 | v.getUint8(o + 2))) / 8388608 : v.getInt32(o, little) / 2147483648;
    }
    pcm[i] = x / ch;
  }
  pcm.rate = rate;
  return pcm;
}
const bfilt = {};                                       // by kind: { dev, tag }, each "" for all
const bunf = new Set();                                // the instruments unfolded in the browser, to show their sounds
// A device's sounds shown in the browser (docs/M0-AUDIT.md 105): the instruments, that one unfolded, the sound in use chosen and in view
function showPresets(t) {
  const T = tr(t), e = ENGINES[T.engine], own = devName(t), key = own && library.presets.some((q) => q.name === own) ? e + " preset" + own : e + " sound" + PRESETS[T.engine][T.preset || 0];
  ui.bopen = true; browseTo("INSTRUMENTS"); bfind = ""; findIn.value = ""; bunf.add(e); bsel = bseek = key; keep();
  say(e + "'S SOUNDS ARE IN THE BROWSER: " + (PRESETS[T.engine].length) + " OF ITS OWN" + (own ? ", AND YOURS." : "."));
}
function browseTo(cat) { if (bcat !== cat) { bcat = cat; bscroll = 0; } ui.bcat = cat; }
function browserItems(cat) {
  const list = [], nm = (t) => names[t] || "TRACK " + (t + 1), pad = (t) => t === sel.t ? curSlot(t) : 0;
  if (cat === "PRESETS") {                              // a person's own: what EDIT > SAVE AS A PRESET kept
    const mine = library.presets.filter((p) => !isChain(p));      // (a synth's chains are under CHAINS: 139)
    if (!mine.length) list.push({ head: "NONE YET.", head2: "EDIT > SAVE AS A PRESET" });
    mine.forEach((p) => { const f = presetFor(p); list.push({ label: p.name, kind: f.device + " preset", dev: f.device, tag: f.kind.toUpperCase(), right: f.device, utags: keptTags(p), rename: () => keptRename("preset", p), icon: f.kind === "instrument" ? "keys" : f.kind === "pad" ? "drum" : f.kind === "sampler" ? "bars" : "fx", load: (t) => loadPreset(p, t), menu: () => keptMenu("preset", p) }); });
  }
  if (cat === "KITS" && moveKits && kplace === 1) list.push(...moveKitRows());
  else if (cat === "KITS") {
    const kits = library.kits.filter((k) => !kitKind(k.text).chain);
    if (!kits.length) list.push({ head: "NONE YET.", head2: "EDIT > SAVE THE KIT" });
    kits.forEach((k) => list.push({ label: k.name, kind: "your kit", icon: "drum", utags: keptTags(k), rename: () => keptRename("kit", k), kit: () => k, load: (t) => loadKit(k, t), menu: () => keptMenu("kit", k) }));
  } else if (cat === "RACKS") {                        // a kit with its effects: saved as a chain, or a kit saved before chains were that holds effects (docs/M0-AUDIT.md 138)
    const chains = library.kits.filter((k) => kitKind(k.text).chain || kitKind(k.text).fx), synths = library.presets.filter(isChain);
    if (!chains.length && !synths.length) list.push({ head: "NONE YET.", head2: "EDIT > SAVE AS A RACK" });
    chains.forEach((k) => list.push({ label: k.name, kind: "your rack", icon: "fx", tag: "KIT", utags: keptTags(k), rename: () => keptRename("kit", k), kit: () => k, chain: true, load: (t) => loadKit(k, t, true), menu: () => keptMenu("kit", k) }));
    synths.forEach((p) => { const f = presetFor(p); list.push({ label: p.name, kind: f.device + " chain", dev: f.device, tag: "INSTRUMENT", right: f.device, icon: "keys", utags: keptTags(p), rename: () => keptRename("preset", p), load: (t) => loadChain(p, t, f), menu: () => keptMenu("preset", p) }); });      // a synth's (docs/M0-AUDIT.md 139)
  }
  // an instrument's sounds: the ones it comes with, then your own presets for it
  const soundRows = (e, ei, ind) => [...PRESETS[ei].map((label, pi) => ({ label, kind: e + " sound", dev: e, ind, tag: (e === "FM TONE" && CAT.ptags && CAT.ptags[pi]) || SOUND_TAG[label] || "", hear: { sound: [ei, pi] }, load: (t) => {
      const was = tr(t).type;
      if (putInst(t, ei, pi) && (was === 0 || was === 4)) say("LOADED " + label + " ON " + nm(t));
    } })), ...(ind ? library.presets.map((q) => [q, presetFor(q)]).filter(([, f]) => f.here && f.kind === "instrument" && f.device === e)
      .map(([q, f]) => ({ label: q.name, kind: f.device + " preset", dev: e, ind, tag: presetTag(q), utags: keptTags(q), icon: "keys", rename: () => keptRename("preset", q), load: (t) => loadPreset(q, t), menu: () => keptMenu("preset", q) })) : [])];
  if (cat === "SOUNDS") ENGINES.forEach((e, ei) => list.push(...soundRows(e, ei, 0)));
  if (cat === "INSTRUMENTS") {                          // the sampler is one of them, as in Live: any of them takes the place of the track's instrument
    list.push({ label: "SAMPLER", kind: "instrument", fold: null, tip: "A sampler: one sound played across the keys. Double-click to put it on " + (names[sel.t] || "the chosen track") + " in place of its instrument, or drag it to a track", load: (t) => { putInst(t, -1); } });
    ENGINES.forEach((label, ei) => {                    // one that has sounds to choose from unfolds to show them, as a device does in Live's browser
      const kids = soundRows(label, ei, 1), open = bunf.has(label);
      list.push({ label, kind: "instrument", fold: kids.length > 1 ? open : null, toggle: () => { if (open) bunf.delete(label); else bunf.add(label); }, right: kids.length > 1 ? kids.length : undefined, hear: { sound: [ei, 0] }, load: (t) => {
        const was = tr(t).type;
        if (putInst(t, ei) && (was === 0 || was === 4)) say(nm(t) + " IS NOW " + label + " " + PRESETS[ei][0]);
      } });
      if (open && kids.length > 1) list.push(...kids);
    });
  }
  if (cat === "DRUM SYNTHS") DRUMS.forEach((label, i) => list.push({ label, kind: "drum synth", tag: drumTag(label), hear: { drum: i }, load: (t) => {
    if (tr(t).type !== 2) return say(nm(t) + " IS NOT A KIT. A DRUM SYNTH GOES ON A KIT'S PAD.");
    const at = pad(t); send("w_padsrc", t, at, 1, i); say("LOADED " + label + " ON " + slotWords(t, at) + " OF " + nm(t));
  } }));
  if (cat === "MULTISAMPLE") list.push(...multiRows());
  if (cat === "SAMPLES" && bplace === 3 && (bpath[3] === "" || bpath[3] === "@")) {      // the sounds projects keep (docs/M0-AUDIT.md 119): this one's, and where the host lists them the others'
    if (bpath[3] === "") {
      const mine = ownSounds().length;
      list.push({ label: "THIS PROJECT", kind: "folder", icon: "folder", enter: "@", right: mine || undefined, tip: "The sounds this project keeps itself: files loaded from this computer, recordings, and sounds that were trimmed or otherwise changed" });
      const L = projLib ? libList(4, "") : null;
      if (L) L.dirs.forEach((d) => list.push({ label: d.toUpperCase(), kind: "folder", icon: "folder", enter: d + "/sounds" }));
      else if (!projLib) list.push({ head: "NO OTHER PROJECTS HERE." });      // (they are listed where the engine keeps them as folders: on the Move, or a computer that runs the engine)
    } else {
      list.push({ label: "..", kind: "the folder above", icon: "folder", pin: true, enter: "" });
      const own = ownSounds();
      own.forEach((r) => { const label = soundName(CAT, r.ref), q = { t: r.t, slot: r.slot, path: r.ref, name: label, zone: r.zone };
        list.push({ label, kind: "sample", tag: "", hear: { wav: () => soundWav(q) }, tip: "Kept with this project, and played by " + trackName(r.t),
          load: async (t) => { const w = await soundWav(q); if (!w) return say("COULD NOT GET " + label + " FROM WHERE IT IS KEPT."); if (t !== sel.t) select(t, tr(t).clip >= 0 ? tr(t).clip : 0); await loadFile({ name: label + ".wav", arrayBuffer: async () => w.buffer.slice(w.byteOffset, w.byteOffset + w.byteLength) }); } }); });
      if (!own.length) list.push({ head: "THIS PROJECT KEEPS NO SOUNDS OF ITS OWN YET." });
    }
  } else if (cat === "SAMPLES" && bplace > 0 && LIBS[bplace].has) {      // a folder of one of the host's libraries
    const place = bplace === 3 ? 4 : bplace - 1, rel = bpath[bplace], L = libList(place, rel);
    if (rel) list.push({ label: "..", kind: "the folder above", icon: "folder", pin: true, enter: place === 4 && /^[^\/]+\/sounds$/.test(rel) ? "" : rel.includes("/") ? rel.slice(0, rel.lastIndexOf("/")) : "" });
    if (place === 0) list.push({ label: "NEW FOLDER...", kind: "make a folder here", icon: "folder", pin: true, tip: "Make a folder in " + (rel ? rel.toUpperCase() : "MY SAMPLES") + ", the folder shown. A right-click on the list does the same", act: () => libFolderAsk(rel) });
    if (!L) list.push({ head: "READING..." });
    else {
      L.dirs.forEach((d) => { const to = rel ? rel + "/" + d : d; list.push({ label: d.toUpperCase(), kind: "folder", icon: "folder", enter: to, ...(place === 0 ? { menu: () => openMenu(mouse.x, mouse.y, d.toUpperCase(), libMenu(to, true, d.toUpperCase())) } : {}) }); });
      L.files.forEach((f) => { const label = f.replace(/\.[^.]+$/, "").toUpperCase(), r2 = rel ? rel + "/" + f : f, guess = drumTag(label);
        list.push(sampleItem(label, { place, rel: r2, path: L.dir + "/" + f, file: f }, guess === "PERC" && !/PERC|SHAKER|CLAVE|COWBELL|CONGA|BONGO|TAMB|WOOD|BELL/.test(label) ? "" : guess)); });
      if (!L.dirs.length && !L.files.length) list.push({ head: L.bad ? "COULD NOT BE READ." : "NOTHING HERE." });
    }
  } else if (cat === "SAMPLES") {
    list.push({ label: "LOAD A FILE", kind: "a sound file from this computer", pin: true, load: (t) => {
      if (tr(t).type === 4) return say(nm(t) + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
      if (tr(t).type === 0 && !smpLike(tr(t))) return say(nm(t) + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
      picker.click();
    } });
    PADS.forEach((label, i) => list.push(sampleItem(label, { builtin: i }, drumTag(label))));
  }
  if (cat === "MIDI FX") mfxKinds().forEach((k) => list.push({ label: k.name, kind: "midi effect", tag: k.name === "MONITOR" ? "TOOL" : "NOTES", tip: MFX_HELP[k.panel], load: (t) => mfxAdd(t, k.kind, k.name) }));
  if (cat === "AUDIO FX") INSERTS.slice(1).forEach((label, i) => list.push({ label, kind: "effect", tag: FX_TAG[label] || "OTHER", load: (t, at = -1) => {
    if (tr(t).ins.indexOf(0) < 0) return say(nm(t) + " HAS FOUR EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST.");
    send("w_insadd", t, at, i + 1); say("ADDED " + label + " TO " + nm(t));
  } }));
  if (cat === "TAGS") {                                 // your own tags: made, renamed and forgotten here
    list.push({ label: "+ NEW TAG", kind: "tag", pin: true, tip: "Make a tag of your own, to put on samples, presets and kits", act: () => tagNew() });
    if (!userTags().length) list.push({ head: "NONE YET. RIGHT-CLICK A", head2: "SAMPLE, PRESET OR KIT." });
    userTags().forEach((tg) => { const n = tagUses(tg), kept = library.presets.some((q) => keptTags(q).includes(tg)) ? "PRESETS" : library.kits.some((q) => keptTags(q).includes(tg)) ? "KITS" : "", smp = Object.values(marks()).some((m) => (m.t || []).includes(tg)), to = smp || !kept ? "SAMPLES" : kept;
      list.push({ label: tg, kind: "tag", right: n, tip: "Your tag " + tg + ", on " + n + (n === 1 ? " thing" : " things") + ". Click to see them; right-click to rename or forget it",
      act: () => { browseTo(to); (bfilt[to] || (bfilt[to] = { dev: "", tag: "", stars: 0 })).tag = tg; bscroll = 0; },
      menu: () => openMenu(mouse.x, mouse.y, "YOUR TAG " + tg, [
        { label: "RENAME", tip: "Call it something else, on everything that carries it", pick: () => setTimeout(() => rename(sel.t, ...spotAt("tag" + tg), { save: "ask", def: tg, what: "TAG", ask: (name) => {
          name = name.toUpperCase();                    // a tag is a word of the page's, in capitals as the tags it comes with are
          if (!name || name === tg) return;
          if (userTags().includes(name)) return say("YOU HAVE A TAG CALLED " + name + " ALREADY.");
          library.tags = userTags().map((q) => (q === tg ? name : q)); for (const m of Object.values(marks())) m.t = (m.t || []).map((q) => (q === tg ? name : q)); for (const q of [...library.presets, ...library.kits]) if (q.tags) q.tags = q.tags.map((x) => (x === tg ? name : x)); keepLibrary(); say("YOUR TAG " + tg + " IS NOW " + name + ".");
        } }), 0) },
        { label: "FORGET", tip: "Delete the tag, and take it off the " + n + (n === 1 ? " thing" : " things") + " that carry it", pick: () => { library.tags = userTags().filter((q) => q !== tg);
          for (const [k, m] of Object.entries(marks())) { m.t = (m.t || []).filter((q) => q !== tg); if (!m.r && !m.t.length) delete marks()[k]; } for (const q of [...library.presets, ...library.kits]) if (q.tags) q.tags = q.tags.filter((x) => x !== tg); keepLibrary(); say("FORGOT YOUR TAG " + tg + "."); } }]) }); });
  }
  if (cat === "SEQUENCERS") SEQ.forEach((label, i) => list.push({ label, kind: "sequencer", load: (t) => {
    if (tr(t).type === 3) return say(nm(t) + " IS AN AUDIO TRACK. ITS CLIPS ARE SOUND: IT HAS NO SEQUENCER.");
    if (i === 1 && tr(t).type !== 2) return say("LANES IS A KIT'S SEQUENCER. " + nm(t) + " IS NOT A KIT.");
    setSeq(t, i); say(nm(t) + " IS PLAYED BY " + label);
  } }));
  return list;
}
// ---- hearing a thing before it is loaded (docs/M0-AUDIT.md 57). A second engine, beside the one that plays and
// away from the speakers, makes the sound: a starter sample as it is, a drum synth struck once, a synth's sound
// playing one note. It is kept, drawn as a wave, and played through the page's own way out at the master's level.
const heard = new Map();                                // by a thing's key: Float32Array, one channel, 44100 a second
let hearEng = null, hearSrc = null, hearing = { key: "", label: "", pcm: null, t0: 0, busy: false, out: null, ow: 0 };
async function hearEngine() {
  if (!hearEng) hearEng = (async () => {
    const x = startEngine(new WebAssembly.Module(await (await fetch("./fd.wasm")).arrayBuffer()), extDevices).x, tx = sender(x);
    return { x, run: (f, ...a) => { const m = command(f, a); return tx(m.name, m.k, m.blob); } };
  })();
  return hearEng;
}
async function hearPcm(key, h) {
  if (heard.has(key)) return heard.get(key);
  let pcm;
  if (h.url) {                                          // a file of the host's: fetched, and read here
    const r = await fetch(h.url, { cache: "no-store" });
    if (!r.ok || !(pcm = pcmOf(await r.arrayBuffer()))) throw new Error("not a sound this page reads");
    if (heard.size > 24) heard.delete(heard.keys().next().value);
    heard.set(key, pcm);
    return pcm;
  }
  if (h.wav) {                                          // a sound the project keeps: asked of whoever holds it
    const w = await h.wav();
    if (!w || !(pcm = pcmOf(w.buffer.slice(w.byteOffset, w.byteOffset + w.byteLength)))) throw new Error("not to be had");
    return pcm;
  }
  const { x, run } = await hearEngine();
  if (h.builtin !== undefined) {
    run("w_builtin", 0, 0, h.builtin);
    pcm = new Float32Array(x.memory.buffer, x.w_sound(0, 0), x.w_soundlen(0, 0)).slice();
  } else {
    const t = h.drum !== undefined ? 0 : 1, pitch = h.drum !== undefined ? 37 : 48, hold = h.drum !== undefined ? 30 : 170, total = h.drum !== undefined ? 420 : 620;     // in blocks of 128
    if (h.drum !== undefined) run("w_padsrc", 0, 1, 1, h.drum); else run("w_engine", 1, h.sound[0], h.sound[1]);
    for (let i = 0; i < 40; i++) x.w_render(128);       // what rang before is let die away
    pcm = new Float32Array(total * 128);
    run("w_pad", t, pitch, 100);
    for (let i = 0; i < total; i++) {
      if (i === hold) run("w_pad", t, pitch, 0);
      const f = new Float32Array(x.memory.buffer, x.w_render(128), 256);
      for (let k = 0; k < 128; k++) pcm[i * 128 + k] = (f[k] + f[128 + k]) * 0.5;
    }
    let n = pcm.length;
    while (n > 4410 && Math.abs(pcm[n - 1]) < 2e-4) n--;
    pcm = pcm.slice(0, n);
  }
  heard.set(key, pcm);
  return pcm;
}
function hearStop() { if (hearSrc) { try { hearSrc.stop(); } catch {} hearSrc = null; } }
function hearPlay() {
  const pcm = hearing.pcm;
  if (!pcm || !pcm.length) return;
  hearStop();
  const asked0 = new URLSearchParams(location.search).get("vol");
  if (node && !(engine && asked0 !== null)) {           // through the engine's master, where everything else is heard (docs/M0-AUDIT.md 83): out of the Move when the engine is the Move's, and to this computer when LISTEN is on
    const rate = pcm.rate || 44100, n = Math.min(Math.floor(pcm.length * 44100 / rate), 44100 * 20);
    let data = pcm;
    if (rate !== 44100) { data = new Float32Array(n); for (let i = 0; i < n; i++) { const q = i * rate / 44100, i0 = Math.floor(q), f = q - i0; data[i] = pcm[i0] * (1 - f) + (pcm[Math.min(pcm.length - 1, i0 + 1)] || 0) * f; } }
    else if (pcm.length > n) data = pcm.subarray(0, n);
    const src = { stop: () => send("w_preview", null) };
    send("w_preview", data);
    hearSrc = src; hearing.t0 = performance.now();
    setTimeout(() => { if (hearSrc === src) hearSrc = null; }, Math.ceil(n / 44.1) + 60);
    return;
  }
  try {
    const a = ac || (hearing.ac = hearing.ac || new AudioContext({ sampleRate: 44100 }));
    const buf = a.createBuffer(1, pcm.length, pcm.rate || 44100), src = a.createBufferSource(), gn = a.createGain(), m = S ? S.state[7] : 0.8;
    buf.copyToChannel(pcm, 0);
    const asked = new URLSearchParams(location.search).get("vol");       // ?vol=N: a page asked to be that loud previews that loud, whatever engine it controls
    gn.gain.value = asked !== null ? Math.pow(Math.max(0, Math.min(100, +asked || 0)) / 100 * 1.25, 2) : Math.min(1, m * 1.25 * m * 1.25);      // else the master's level
    src.buffer = buf; src.connect(gn); gn.connect(a.destination);
    src.onended = () => { if (hearSrc === src) hearSrc = null; };
    src.start(); hearSrc = src; hearing.t0 = performance.now();
  } catch { hearSrc = null; }
}
async function hearChoose(it, play) {                   // a thing chosen in the browser: its sound made ready, and played if asked
  const key = it.hear && it.hear.url ? it.hear.url : it.kind + it.label;
  if (!it.hear) { if (hearing.key !== key) { hearStop(); hearing = { ...hearing, key, label: it.label, pcm: null, busy: false, out: null }; } if (it.kit && play && !(kitHear && kitHear.key === key)) kitTryOn(it); return; }      // a kit: heard on the kit track (docs/M0-AUDIT.md 133)
  if (hearing.key !== key) { hearStop(); hearing = { ...hearing, key, label: it.label, pcm: heard.get(key) || null, busy: !heard.has(key), out: null }; }
  try { const pcm = await hearPcm(key, it.hear); if (hearing.key === key) { hearing.pcm = pcm; hearing.busy = false; hearing.out = null; if (play) hearPlay(); } }
  catch { if (hearing.key === key) { hearing.busy = false; say("THAT SOUND COULD NOT BE MADE READY TO HEAR."); } }
}
function drawHear(x, y, w, h, c, it) {                  // the player: the thing's wave, where the playing is, and its buttons; a sample's stars and tags
  const mk = it && it.mk ? markOf(it.mk) : null, top2 = mk ? 12 : 0;
  const pcm = hearing.pcm, ww = w - 4, wh = h - 16 - top2, wy = y + 13 + top2, playing = !!hearSrc, secs = pcm ? pcm.length / (pcm.rate || 44100) : 0;
  if (mk) {                                             // under its name: five stars to click, and its tags
    for (let n = 1; n <= 5; n++) {
      const sx = x + 2 + (n - 1) * 9, ov = hit(sx, y + 13, 9, 10, { tip: mk.r === n ? "It has " + n + (n > 1 ? " stars" : " star") + ". Click to take them away" : "Give " + it.label + " " + n + (n > 1 ? " stars" : " star"), click: () => markSet(it, (m) => { m.r = m.r === n ? 0 : n; }) });
      star(sx + 2, y + 15, n <= mk.r ? ACC.top : ov ? INK : GREY);
    }
    const tx = x + 52, words = mk.t.join(" "), room = Math.max(0, Math.floor((w - 52 - 34) / 6));
    text(tx, y + 15, words.slice(0, room), ACC.clip);
    const ob = hit(x + w - 31, y + 13, 29, 10, { tip: "Put your own tags on " + it.label + ", or take them off", click: () => tagMenu(it) });
    rim(x + w - 31, y + 13, 29, 10, ob ? ACC.clip : GREY); text(x + w - 28, y + 15, "#TAG", ob ? ACC.clip : INK);
  }
  rect(x, y, w, 1, GREY);
  const ob = hit(x + 2, y + 2, 11, 10, { tip: playing ? "Stop " + hearing.label : "Hear " + hearing.label, click: () => { if (hearSrc) hearStop(); else hearPlay(); } });
  fillr(x + 2, y + 2, 11, 10, ob ? c : OFF);
  if (playing) rect(x + 5, y + 5, 5, 5, ob ? PAPER : c); else tri(x + 6, y + 5, ob ? PAPER : c);
  text(x + 16, y + 4, fitw(hearing.label, w - 60), INK);
  if (pcm) { const s = secs.toFixed(secs < 10 ? 2 : 1) + "S"; text(x + w - 2 - tw(s), y + 4, s, DIM); }
  rect(x + 2, wy, ww, wh, WELL);
  if (hearing.busy || !pcm) { text(x + 6, wy + ((wh - 7) >> 1), hearing.busy ? "..." : "", DIM); return; }
  if (!hearing.out || hearing.ow !== ww) {              // its outline, a dot wide at a time: the loudest and the quietest there
    const out = new Float32Array(ww * 2), per = pcm.length / ww;
    for (let i = 0; i < ww; i++) { let lo = 0, hi = 0; const a = Math.floor(i * per), b = Math.max(a + 1, Math.floor((i + 1) * per)), st = Math.max(1, Math.floor((b - a) / 64));
      for (let k = a; k < b && k < pcm.length; k += st) { const v = pcm[k]; if (v < lo) lo = v; if (v > hi) hi = v; }
      out[i * 2] = lo; out[i * 2 + 1] = hi; }
    let pk = 0.05; for (let i = 0; i < out.length; i++) pk = Math.max(pk, Math.abs(out[i]));
    for (let i = 0; i < out.length; i++) out[i] /= pk;
    hearing.out = out; hearing.ow = ww;
  }
  const mid = wy + (wh >> 1), half = (wh >> 1) - 1, at = playing ? Math.min(1, (performance.now() - hearing.t0) / 1000 / Math.max(0.01, secs)) : -1;
  for (let i = 0; i < ww; i++) { const a = Math.round(hearing.out[i * 2 + 1] * half), b = Math.round(-hearing.out[i * 2] * half); rect(x + 2 + i, mid - a, 1, Math.max(1, a + b), at >= 0 && i / ww <= at ? INK : c); }
  if (at >= 0) rect(x + 2 + Math.round(at * (ww - 1)), wy, 1, wh, INK);
  hit(x + 2, wy, ww, wh, { tip: hearing.label + ": " + secs.toFixed(2) + " seconds. Click to hear it" + (ui.hear === false ? "" : "; it is also heard when it is chosen"), click: () => hearPlay() });
}
function dropTrack() {                                  // the track under the mouse, for a thing being carried; -1: nowhere
  const x = mouse.x - BWID;
  if (x < 0 || mouse.y < SY || mouse.y >= H - STAT) return -1;
  if (mouse.y >= TABY) return sel.t;
  if (arrange) { const r = Math.floor((mouse.y - SY - HEAD) / ARH); return r >= 0 && r < 8 ? r : -1; }
  return x < 8 * CW ? Math.floor(x / CW) : -1;
}
function drawBrowser() {                                // returns its width
  const top = SY, bot = infoOn() ? infoTop() : H - STAT, max = Math.max(190, Math.min(330, FW - 450)), c = ACC.browser;
  if (mapping) return drawMapList(top, bot, Math.max(190, Math.min(max, +ui.bw2 || 244)) & ~1, max);     // a source is being mapped: its mappings take the browser's place, at its width
  if (!ui.bopen) {                                      // folded: a rail
    const over = hit(0, top, 14, bot - top, { tip: "Open the browser", click: () => { ui.bopen = true; } });
    rect(13, top, 1, bot - top, fade(c, 0.5));
    box(1, top + 1, 12, 10, over ? c : GREY); text(4, top + 3, "+", over ? c : INK);
    [..."BROWSER"].forEach((ch, i) => text(4, top + 18 + i * 9, ch, c));
    return 14;
  }
  const bw = Math.max(190, Math.min(max, +ui.bw2 || 244)) & ~1, RH = 10, LW = 82;
  panel(0, top + 1, bw - 2, bot - top - 2, GREY);       // the browser is a panel like any other
  const oc = hit(1, top + 1, 12, 10, { tip: "Fold the browser away", click: () => { ui.bopen = false; } });
  fillr(3, top + 3, 10, 9, oc ? GREY : OFF); rect(5, top + 7, 6, 1, INK);
  icon(17, top + 4, "folder", c); text(28, top + 4, "BROWSER", INK);
  {   // at its head, on the right: whether a thing chosen is heard at once
    const on = ui.hear !== false, bx = bw - 50;
    const ov = hit(bx, top + 2, 44, 10, { tip: on ? "Preview is on: a sound, a drum or a sample is heard when it is chosen. Click to switch that off" : "Preview is off: a thing chosen is not heard until its player's button is pressed. Click to switch it on",
      click: () => { ui.hear = !on; keep(); if (on) hearStop(); say(on ? "PREVIEW IS OFF." : "PREVIEW IS ON: A THING CHOSEN IS HEARD."); } });
    fillr(bx, top + 2, 44, 10, on ? c : OFF); if (ov && !on) box(bx, top + 2, 44, 10, c);
    text(bx + 1, top + 4, "PREVIEW", on ? PAPER : DIM);
  }
  if (ui.bcat && BCATS.some((k) => k[0] === ui.bcat) && !bseen) { bcat = ui.bcat; } bseen = true;
  const y0 = top + DH + 2, vh = bot - y0 - 2, rx = LW + 3, rw = bw - rx - 5;
  // the kinds, down the left
  BCATS.forEach(([name, ic, what], i) => {
    const y = y0 + i * (RH + 1) + (name === "TAGS" ? 6 : 0), me = bcat === name, n = name === "PRESETS" ? library.presets.filter((p) => !isChain(p)).length : name === "KITS" ? library.kits.filter((k) => !kitKind(k.text).chain).length : name === "RACKS" ? library.kits.filter((k) => kitKind(k.text).chain || kitKind(k.text).fx).length + library.presets.filter(isChain).length : name === "TAGS" ? userTags().length : -1;
    if (y + RH > bot - 2) return;
    const over = hit(2, y, LW - 3, RH, { tip: what + (n >= 0 ? ": " + n : "") + (me ? ". Shown on the right" : ". Click to show them"), click: () => { browseTo(name); keep(); } });
    if (me) fillr(3, y, LW - 5, RH - 1, c); else if (over) box(3, y, LW - 5, RH - 1, c);
    if (name === "TAGS") { rect(4, y - 4, LW - 8, 1, GREY); text(7, y + 1, "#", me ? PAPER : ACC.clip); }
    else icon(6, y + 1, ic, me ? PAPER : over ? c : fade(c, 0.75));
    text(16, y + 1, name, me ? PAPER : n === 0 ? DIM : INK);
  });
  rect(LW, y0, 1, vh, GREY);
  // on the right: a box to find a thing by name
  let y = y0;
  {
    const ov = hit(rx, y, rw, 11, { tip: bfind ? "Showing the " + bcat.toLowerCase() + " with " + bfind + " in their name. Click to type; the X clears it" : "Find one of the " + bcat.toLowerCase() + " by name. Click and type", click: () => findFocus() });
    rect(rx, y, rw, 11, WELL); box(rx, y, rw, 11, bfocus ? c : ov ? INK : GREY);
    let shown = bfind; while (shown.length > 1 && tw(shown) >= rw - 24) shown = shown.slice(1);
    if (bfind || bfocus) { text(rx + 3, y + 2, shown, INK); if (bfocus && Math.floor(now / 400) % 2 === 0) rect(rx + 3 + tw(shown) + 2, y + 2, 1, 7, INK); }
    else text(rx + 3, y + 2, "FIND", DIM);
    if (bfind) { const ox2 = hit(rx + rw - 11, y, 11, 11, { tip: "Show them all again", click: () => { bfind = ""; findIn.value = ""; bscroll = 0; } }); text(rx + rw - 8, y + 2, "X", ox2 ? c : INK); }
    y += 13;
  }
  // The rows that narrow the list (docs/M0-AUDIT.md 64), each kind drawn its own way so that one is not taken for
  // another: where things are from, and what device they are for, as boxes joined in a strip, in the browser's colour;
  // under a line, what sort a thing is and the tags a person has given it, as separate rounded marks in yellow after a
  // #; and the stars, in orange after a star.
  const TAGC = ACC.clip, STARC = ACC.top;
  const strip = (opts, cur, pick, tipOf) => {
    let cx = rx;
    opts.forEach(([val, word]) => {
      const cwid = tw(word) + 8, on = cur === val;
      if (cx + cwid > rx + rw && cx > rx) { cx = rx; y += 11; }
      const ov = hit(cx, y, cwid, 10, { tip: tipOf(val, on), click: () => pick(val, on) });
      rect(cx, y, cwid, 10, on ? c : OFF); if (!on) box(cx, y, cwid, 10, ov ? c : GREY);
      text(cx + 4, y + 2, word, on ? PAPER : ov ? c : INK);
      cx += cwid - 1;
    });
    y += 12;
  };
  const marksRow = (lead, col, opts, cur, pick, tipOf) => {
    let cx = rx + 9;
    lead(rx, y + 2, col);
    opts.forEach(([val, word, mine]) => {
      const cwid = tw(word) + 10, on = cur === val;       // (two dots clear of the rim on every side: docs/M0-AUDIT.md 109)
      if (cx + cwid > rx + rw && cx > rx + 9) { cx = rx + 9; y += 13; }
      const ov = hit(cx, y, cwid, 11, { tip: tipOf(val, on, mine), click: () => pick(val, on) });
      if (on) fillr(cx, y, cwid, 11, col); else rim(cx, y, cwid, 11, ov ? col : mine ? fade(col, 0.7) : GREY);
      text(cx + 5, y + 2, word, on ? PAPER : ov || mine ? col : INK);
      cx += cwid + 3;
    });
    y += 13;
  };
  if (bcat === "SAMPLES") {      // where the samples are: the engine's starter sounds, or one of its host's libraries
    if (!LIBS[bplace].has) bplace = 0;
    strip(LIBS.map((L, i) => [i, L.name]).filter(([i]) => LIBS[i].has), bplace, (i) => { bplace = i; bscroll = 0; },
      (i) => (i === 0 ? "The engine's own starter sounds" : i === 1 ? "Your samples on " + libWhere() + ": its User Library" + (libFar ? ". One loaded is fetched, and kept by this page" : "") : i === 3 ? "The sounds projects keep themselves: this project's trimmed, changed and recorded sounds" + (projLib ? ", and those of the other projects on " + libWhere() + ". One loaded from another project is copied into this one" : "") : "The Move's factory sounds, from " + libWhere() + (libFar ? ". One loaded is fetched, and kept by this page" : "")));
    if (bplace > 0) { const where = "/" + (bplace === 3 ? bpath[3].replace(/^@$/, "THIS PROJECT").replace(/\/sounds$/, "") : bpath[bplace]).toUpperCase(), tail = (s) => { while (s.length > 1 && tw("<" + s) >= rw) s = s.slice(1); return "<" + s; }; text(rx + 1, y, tw(where) >= rw ? tail(where) : where, DIM); y += 10; }
  }
  if (bcat === "KITS" && moveKits)                    // whose kits: the ones you saved, or the ones the Move comes with
    strip([[0, "YOURS"], [1, "MOVE KITS"]], kplace, (i) => { kplace = i; bscroll = 0; }, (i) => (i ? "The kits the Move comes with, from " + libWhere() + ": each pad plays one of the Move's own samples" + (libFar ? ". One loaded has its samples fetched, and kept by this page" : "") : "The kits you saved"));
  const all = browserItems(bcat), f = bfilt[bcat] || (bfilt[bcat] = { dev: "", tag: "", stars: 0 }), marked = all.some((it) => it.mk), mine = marked || all.some((it) => it.utags) ? userTags() : [];
  {
    const vals = [...new Set(all.map((it) => it.dev).filter(Boolean))];
    if (vals.length < 2) f.dev = "";
    else {
      if (f.dev && !vals.includes(f.dev)) f.dev = "";
      strip([["", "ALL"], ...vals.map((v) => [v, v])], f.dev, (v, on) => { f.dev = on ? "" : v; bscroll = 0; }, (v, on) => (v ? "Show only what is for " + v + (on ? ". Shown now: click for all" : "") : "Show every device's"));
    }
  }
  {
    const sorts = [...new Set(all.map((it) => it.tag).filter(Boolean))], vals = [...sorts.map((v) => [v, v, false]), ...mine.filter((v) => !sorts.includes(v)).map((v) => [v, v, true])];
    if (f.tag && !vals.some(([v]) => v === f.tag)) f.tag = "";
    if (vals.length > 1 || mine.length) {
      rect(rx, y, rw, 1, GREY); y += 3;                 // a line between where things are from and what they are
      marksRow((x, yy, col) => text(x, yy, "#", col), TAGC, [["", "ALL", false], ...vals], f.tag, (v, on) => { f.tag = on ? "" : v; bscroll = 0; },
        (v, on, own) => (v ? (own ? (marked ? "Your tag " + v + ": show the samples that carry it, from every place" : "Your tag " + v + ": show only what carries it") : "Show only the " + v.toLowerCase() + " ones") + (on ? ". Shown now: click for all" : "") : "Show every sort"));
    }
    if (marked) marksRow((x, yy, col) => star(x + 1, yy + 1, col), STARC, [[0, "ANY", false], ...[1, 2, 3, 4, 5].map((n) => [n, n < 5 ? n + "+" : "5", false])], f.stars | 0, (v) => { f.stars = v; bscroll = 0; },
      (v) => (v ? "Show only the samples you gave " + v + (v < 5 ? " stars or more" : " stars") + ", from every place" : "Stars do not narrow the list"));
  }
  // with a tag of your own or stars chosen, the list is every sample you have marked that fits, wherever it is
  const yours = marked && ((f.stars | 0) > 0 || mine.includes(f.tag));
  const pool = yours ? [{ head: "MARKED, FROM EVERY PLACE:" }, ...markedItems(f)] : all;
  const items = pool.filter((it) => it.head || it.pin || ((!f.dev || it.dev === f.dev) && (yours || !f.tag || it.tag === f.tag || (it.utags || []).includes(f.tag)) && (!bfind || it.label.includes(bfind))));
  const chosen = items.find((it) => !it.head && it.kind + it.label === bsel), ph = chosen && chosen.hear ? (chosen.mk ? 62 : 50) : 0;
  const ly = y + 1, lh = bot - ly - 2 - ph, total = items.length * RH;
  bscroll = Math.max(0, Math.min(Math.max(0, total - lh), bscroll));
  clip = { x: rx, y: ly, w: rw + 2, h: lh };
  bfolderOver = null;
  if (bseek) {                                          // a row asked for by name is brought into view, once its folder has been read
    const i = items.findIndex((it) => !it.head && it.kind + it.label === bseek);
    if (i >= 0) { bscroll = Math.max(0, Math.min(Math.max(0, total - lh), i * RH - (lh >> 1))); bseek = ""; }
    else if (!items.some((it) => it.head && String(it.head).startsWith("READING"))) bseek = "";
  }
  if (bcat === "SAMPLES" && bplace === 1 && LIBS[1].has && !yours) {
    const sc = drag && carry && carry.sound && drag.moved && mouse.x < BWID;
    hit(rx, ly, rw, lh, { tip: "Your own samples" + (bpath[1] ? ", in " + bpath[1].toUpperCase() : "") + ". Right-click to make a folder here. A sampler's sound carried here is kept in this folder as a file", menu: () => openMenu(mouse.x, mouse.y, "MY SAMPLES" + (bpath[1] ? " / " + bpath[1].toUpperCase().slice(-18) : ""), libMenu("", false, "")) });
    if (sc) box(rx, ly, rw, lh, c);                     // a sound is carried over it: it would land here
  }
  if (bkeep) {
    const i = items.findIndex((it) => !it.head && it.kind + it.label === bkeep);
    if (i >= 0) bscroll = Math.max(0, Math.min(Math.max(0, total - lh), i * RH < bscroll ? i * RH : (i + 1) * RH > bscroll + lh ? (i + 1) * RH - lh : bscroll));
    bkeep = "";
  }
  browAt.clear();
  browList = items;
  g.save(); g.beginPath(); g.rect(rx, ly, rw + 2, lh); g.clip();
  items.forEach((it, i) => {
    const iy = ly + i * RH - Math.round(bscroll);
    if (iy + RH < ly || iy > ly + lh) return;
    if (it.head) { text(rx + 3, iy + 1, it.head, DIM); if (it.head2) text(rx + 3, iy + 1 + RH, it.head2, DIM); return; }
    const key = it.kind + it.label, me = bsel === key, mk = it.mk ? markOf(it.mk) : null;
    const over = it.enter !== undefined ? hit(rx, iy, rw - 2, RH, { tip: it.label === ".." ? "Back to the folder above" : it.label + ", a folder. Click to open it" + (it.menu ? ". Right-click to rename it. A sampler's sound carried here is kept in it" : ""), click: () => { bpath[bplace] = it.enter; bscroll = 0; }, ...(it.menu ? { menu: () => it.menu() } : {}) })
      : it.act ? hit(rx, iy, rw - 2, RH, { tip: it.tip || it.label, click: () => { bsel = key; it.act(); }, ...(it.menu ? { menu: () => { bsel = key; it.menu(); } } : {}) })
      : hit(rx, iy, rw - 2, RH, { tip: it.label + ", " + it.kind + (it.tag ? ", " + it.tag.toLowerCase() : "") + (mk && mk.r ? ", " + mk.r + (mk.r > 1 ? " stars" : " star") : "") + (mk && mk.t.length ? ", tagged " + mk.t.join(", ") : "") + (it.utags && it.utags.length ? ", tagged " + it.utags.join(", ") : "")
        + (it.fold != null ? ". The triangle " + (it.fold ? "folds its sounds away" : "unfolds its sounds") : "") + (it.kit ? ". A click hears it on " + (names[sel.t] || "") + " playing its clip" + (ui.hear === false ? ", while PREVIEW is on" : "") + "; a click again or Escape gives back the track's own pads; a double-click, Enter or a drag keeps it" : ". Double-click or Enter to load it on " + (names[sel.t] || "") + ", or drag it to a track") + (it.kind === "effect" ? " or into the chain of devices" : "") + (it.hear ? ". Its player is under the list" : "") + ". Up and down go through the list" + (it.menu ? ". Right-click for more" : ""),
      click: () => { clearTimeout(renameWait); focusKind = "browser";      // the arrow keys go through the list from here (docs/M0-AUDIT.md 134)
        if (me && it.kit && kitHear && kitHear.key === key) { renameWait = setTimeout(() => { if (bsel === key && !drag) kitTryCancel(); }, 300); return; }      // the kit being heard clicked again: the track as it was, unless the click is half a double-click
        if (me && it.rename) renameWait = setTimeout(() => { if (bsel === key && !drag) it.rename(); }, 430);      // a second click on the one chosen: its name is typed over, unless a third makes it a double-click
        bsel = key; hearChoose(it, ui.hear !== false); if (it.fold != null && mouse.x < rx + 11) it.toggle(); }, dbl: () => { clearTimeout(renameWait); bsel = key; it.load(sel.t); }, drag: () => { bsel = key; carry = it; }, end: () => { carry = null; }, ...(it.menu ? { menu: () => { bsel = key; it.menu(); } } : {}),
      drop: (t) => { if (t < 0) return; const at = t === sel.t ? insertAt() : -1, pr = t === sel.t && padRects.find((r) => mouse.x >= r.x && mouse.x < r.x + r.w && mouse.y >= r.y && mouse.y < r.y + r.h);
        if (pr) { lastPitch = 36 + pr.l; send("w_padsel", t, pr.l); layChoose(t, pr.l, 0); }       /* let go over a pad of the drum rack: that pad takes it, as its first layer */
        const padish = it.kind === "sample" || it.kind === "drum synth" || (it.tag === "PAD" && String(it.kind).endsWith(" preset"));
        const lr = t === sel.t && !pr && padish && layRects.find((r) => mouse.x >= r.x && mouse.x < r.x + r.w && mouse.y >= r.y && mouse.y < r.y + r.h);
        if (lr) { seldev = "sound"; if (lr.i < 0) { if (layNew(t, lr.pad) < 0) return; } else layChoose(t, lr.pad, lr.i); }       /* let go over a layer of the chosen pad: that layer takes it; over the row past the last, it is one more layer */
        if (t !== sel.t) select(t, tr(t).clip >= 0 ? tr(t).clip : 0); it.load(t, at); } });
    if (over && it.enter !== undefined && it.menu) bfolderOver = it.enter;       // a folder of your own, under the pointer: where a sound carried here would be kept
    if (me) fillr(rx, iy, rw - 3, RH - 1, c); else if (over) box(rx, iy, rw - 3, RH - 1, c);
    const off = (it.fold !== undefined ? 8 : 0) + (it.ind || 0) * 16;
    browAt.set(key, { x: rx + 13 + off, y: iy, it });      // room for the triangle that unfolds it; what it unfolds stands further in
    if (it.fold != null) { const tc = me ? PAPER : over ? INK : DIM; if (it.fold) { rect(rx + 3, iy + 3, 5, 1, tc); rect(rx + 4, iy + 4, 3, 1, tc); rect(rx + 5, iy + 5, 1, 1, tc); } else { rect(rx + 4, iy + 2, 1, 5, tc); rect(rx + 5, iy + 3, 1, 3, tc); rect(rx + 6, iy + 4, 1, 1, tc); } }
    if (it.kind === "tag") text(rx + 4, iy + 1, "#", me ? PAPER : TAGC);
    else icon(rx + 3 + off, iy + 1, it.icon || { effect: "fx", sequencer: "steps", sample: "bars", instrument: "keys", "drum synth": "drum" }[it.kind] || (it.kind.startsWith("a sound") ? "folder" : "wave"), me ? PAPER : over ? c : fade(c, 0.75));
    const room = Math.floor((rw - 18 - off) / 6), right = it.right !== undefined ? String(it.right) : mk && mk.r ? "" : it.tag || "", tagw = right && room - it.label.length > right.length + 1 ? right : "";
    ntext(rx + 13 + off, iy + 1, it.label.slice(0, mk && mk.r ? Math.max(4, room - 6) : room), me ? PAPER : INK);
    if (tagw) text(rx + rw - 5 - tw(tagw), iy + 1, tagw, me ? PAPER : DIM);      // what sort it is, at the right when there is room
    if (mk && mk.r) for (let k = 0; k < mk.r; k++) star(rx + rw - 9 - k * 6, iy + 2, me ? PAPER : STARC);      // .. or the stars it was given
    if (mk && mk.t.length) rect(rx + 1, iy + 3, 1, 3, me ? PAPER : TAGC);      // a mark at its left: it carries a tag of yours
  });
  g.restore(); clip = null;
  if (!items.some((it) => !it.head && !it.pin) && pool.some((it) => !it.head && !it.pin)) text(rx + 3, ly + (items.length ? RH + 2 : 2), "NONE LIKE THAT.", DIM);
  else if (yours && items.length < 2) text(rx + 3, ly + RH + 2, "NONE YET.", DIM);
  if (total > lh) { const th = Math.max(8, Math.round(lh * lh / total)); rect(bw - 5, ly + Math.round(bscroll / (total - lh) * (lh - th)), 2, th, fade(c, 0.7)); }
  else if (lh - total > 78 && rw >= 100 && !ph) sunset(rx + 2, bot - 74, rw - 6, 70);
  hits.push({ x: rx, y: ly, w: rw, h: lh, wheel: (dx, dy) => { bscroll += dy; }, pan: { start: () => bscroll, drag: (d, v0) => { bscroll = v0 - d.dy; } } });
  if (ph) drawHear(rx, bot - 2 - ph, rw + 1, ph, c, chosen);
  const overS = grip(bw - 4, top, 8, bot - top, { tip: "Drag to resize the browser", cursor: "ew-resize", start: () => bw, drag: (d, v0) => { ui.bw2 = Math.max(190, Math.min(max, v0 + d.dx)); } });
  if (overS || (drag && drag.r.cursor === "ew-resize")) rect(bw - 1, top, 1, bot - top, c);
  return bw;
}

// ---------------------------------------------------------------- the device bar: the chosen track's chain
const DH = 12, DEVH = 156;                              // a device's header; the height every device is made for
function hbtn(x, y, w, label, o) {                  // a button on a device's header
  const over = hit(x, y, w, 9, o);                      // (nine high from the header's second line: clear of the edge a chosen device is given)
  rect(x, y, w, 9, PAPER); box(x, y, w, 9, over ? PAL[sel.t] : GREY);
  text(x + ((w - tw(label)) >> 1), y + 1, label, over ? PAL[sel.t] : INK);
}
// A device is one thing in the track's chain, with its own box. Its header: fold it away (left corner), its name,
// then on the right what is its own (presets, load), a swap button that lists what could stand in its place, and its
// power. Clicking the header chooses the device; an effect's header can be dragged to another place in the chain.
let seldev = "", devRects = [], menu = null;
function powerIcon(x, y, c) { box(x, y + 2, 6, 6, c); rect(x + 2, y + 2, 2, 1, PAPER); rect(x + 2, y, 2, 5, c); }
function swapIcon(x, y, c) { rect(x, y + 1, 7, 1, c); rect(x + 5, y, 1, 3, c); rect(x + 1, y + 5, 7, 1, c); rect(x + 2, y + 4, 1, 3, c); }
// the effects there are, each with its number. The numbers have gaps where an outside device that is not an effect
// has one, and a list made straight from INSERTS had an empty place in it there: a list with one could not be measured,
// and was not drawn
const effectKinds = () => INSERTS.map((nm, k) => [nm, k]).filter(([nm, k]) => k && nm);
function openMenu(x, y, title, items) { menu = { x, y, title, items }; }
function drawMenu(again) {                              // a list to choose from, over everything; a click elsewhere shuts it. again: painted once more, over the Info box, which is drawn after it
  if (again && !menu) return;
  const hitm = again ? (x, y, w, h) => mouse.x >= x && mouse.x < x + w && mouse.y >= y && mouse.y < y + h : hit;
  if (!menu && bakeWin) return drawBakeWin();
  if (!menu && askBox) return drawAskBox();
  if (!menu) return;
  const c = PAL[sel.t], w = Math.max(tw(menu.title) + 8, ...menu.items.map((i) => tw(i.label) + 20)), h = 14 + menu.items.length * 11;
  const x = Math.max(2, Math.min(FW - w - 2, menu.x)), y = Math.max(SY, Math.min(H - STAT - h - 1, menu.y));
  hitm(0, 0, FW, H, { tip: "Click away to shut the list", click: () => { menu = null; } });
  panel(x - 2, y - 2, w + 4, h + 4, c); fillr(x, y, w, 11, c); text(x + 4, y + 2, menu.title, PAPER);
  menu.items.forEach((it, i) => {
    const iy = y + 12 + i * 11, over = hitm(x + 1, iy, w - 2, 11, { tip: it.tip || it.label + (it.on ? ", in use now" : ""), click: () => { menu = null; it.pick(); } });
    if (over) fillr(x + 1, iy, w - 2, 11, OFF);
    if (it.on) rect(x + 5, iy + 3, 5, 5, c);
    text(x + 14, iy + 2, it.label, over || it.on ? INK : DIM);
  });
}
// a device's fold is its track's: the chosen track's devices fold apart from another's at the same place (the master's, its own)
function fkey(key) { return (showMaster ? "M:" : sel.t + ":") + key; }
function device(x, y, w, h, key, title, body, o = {}) {     // returns its width
  const c = PAL[sel.t], acc = o.acc || ACC.dev, closed = shut[fkey(key)], on = !o.power || o.power.on, me = seldev === key && !showMaster, edge = me ? acc : fade(acc, 0.5);
  if (me) devHeadAt = { x: x + OX + 10, y: y + 1 };
  if (closed) {
    panel(x, y, 16, h, me ? acc : GREY);
    button(x + 2, y + 2, 12, 10, "+", false, { tip: "Open " + title, click: () => { shut[fkey(key)] = false; } }, acc);
    [...title].forEach((ch, i) => text(x + 5, y + 18 + i * 9, ch, on ? INK : DIM));
    return 16;
  }
  if (o.glue) gluedPanel(x, y, w, h, me ? acc : GREY, o.glue); else panel(x, y, w, h, me ? acc : GREY);      // every device is a panel; the chosen one's edge is its colour, twice
  if (me) { if (o.glue) box(x + 1, y + 1, w - 2, h - 2, acc); else rim(x + 1, y + 1, w - 2, h - 2, acc); }
  if (o.preview) box(x + 1, y + 1, w - 2, h - 2, Math.floor(now / 400) % 2 ? ACC.top : fade(ACC.top, 0.45));     // a kit being heard, not yet kept: its edge pulses (docs/M0-AUDIT.md 134)
  const grab = o.slot != null ? { drag: () => { seldev = key; carry = { label: title, move: o.slot }; }, end: () => { carry = null; }, drop: () => moveDevice(o.slot) }
    : o.mslot != null ? { drag: () => { seldev = key; carry = { label: title, mmove: o.mslot }; }, end: () => { carry = null; }, drop: () => mfxMove(o.mslot) } : {};      // a MIDI effect: along the MIDI effects
  const saves = key === "rack" || o.slot != null || o.mslot != null || (key === "sound" && tr(sel.t).type !== 3);       // it can be saved as yours: a right-click says how
  hit(x + 14, y, w - 14, DH, { tip: (o.preview ? o.preview + ". " : "") + title + (on ? "" : ", switched off") + (o.slot == null && o.mslot == null ? ". Click to choose it" : ". Click to choose it; drag it along the chain to move it; Delete takes it out") + (saves ? ". Right-click to save it as " + (key === "rack" ? "a kit" : "a preset") + " of yours, or load one" : ""),
    click: () => { seldev = key; selArr = null; }, ...(saves ? { menu: () => deviceMenu(key, title) } : {}), ...grab });
  const of = hit(x + 2, y + 1, 11, 10, { tip: "Fold " + title + " away", click: () => { shut[fkey(key)] = true; } });
  fillr(x + 3, y + 2, 10, 9, of ? GREY : OFF); rect(x + 5, y + 6, 6, 1, INK);
  icon(x + 17, y + 3, o.mslot != null ? "note" : key === "seq" ? "steps" : key === "rack" ? "grid" : key === "mix" ? "bars" : key === "sound" ? (title.startsWith("PAD") || title.startsWith("LAYER") ? "drum" : title.startsWith("SAMPLER") ? "bars" : title.startsWith("FM") ? "keys" : "wave") : "fx", on ? acc : GREY);
  text(x + 28, y + 3, title.replace("  ", " > ") + (on ? "" : "  OFF"), o.preview ? ACC.top : on ? INK : DIM);
  let xr = x + w - 3;
  if (o.power) {                                        // at the far right, the same place on every device: its power
    xr -= 12;
    const ov = hit(xr, y + 1, 12, 10, { tip: title + (on ? " is on. Click to switch it off" : " is off. Click to switch it on"), click: () => o.power.set(!on) });
    powerIcon(xr + 3, y + 2, ov ? INK : on ? ACC.ok : DIM);
    xr -= 2;
  }
  if (w >= 112 + tw(title)) { xr -= 21; chip(xr, y + 2, on ? (showMaster ? S.state[5] * 1.4 : level()) : 0); xr -= 3; }     // beside it the sound passing, when there is room beside the name
  if (o.swap) {
    xr -= 12;
    const sx = xr, ov = hit(xr, y + 1, 12, 10, { tip: "Swap " + title + " for something else", click: () => openMenu(OX + sx - 40, y + DH + 1, "SWAP FOR", [...o.swap(), ...presetsFor(key)]) });
    swapIcon(xr + 2, y + 3, ov ? acc : INK);
    xr -= 2;
  }
  if (o.big) {                                          // its large view (docs/DEVICES-PLAN.md 1.4): the frame's button, the same on every device that has one
    xr -= 46;
    hbtn(xr, y + 2, 44, o.big.open ? "CLOSE" : "EXPAND", { tip: o.big.open ? "Close the large view: the clips and the mixer come back" : "Open the large view: " + o.big.what + ", in place of the clips and the mixer", click: o.big.toggle });
    xr -= 2;
  }
  if (o.tools) o.tools(xr, y + 2);
  if (o.help) hit(x + 1, y + DH, w - 2, h - DH - 1, { tip: title.replace("  ", " > ") + ". " + o.help });      // what it has to explain: the Info box's, not written on it
  FG = DACC = acc;                                      // its picture is drawn in its own colour
  body(x + 4, y + DH + 4);
  FG = INK;
  if (!on) dith(x + 1, y + DH + 1, w - 2, h - DH - 2, "d75", PAPER);      // switched off: its picture fades
  return w;
}
// the corner of the browser when it has room to spare: a low sun over a ridge and a plain
function sunset(x, y, w, h) {
  const cx = x + (w >> 1), r = Math.min(26, (w >> 1) - 6), hy = y + h - 22, cols = ["#f2d22e", "#f2b82c", "#f19a2a", "#f07a28", "#ef6233", "#ef4b3f"];
  for (let j = -r; j <= 0; j++) {                       // the sun: bands of colour, cut by the sky lower down
    const half = Math.round(Math.sqrt(r * r - j * j)), k = (j + r) / r;
    if (k > 0.45 && Math.floor((j + r) / 3) % 2 === 1 && k > 0.6) continue;
    rect(cx - half, hy + j, half * 2, 1, cols[Math.min(5, Math.floor(k * 6))]);
  }
  for (let i = 0; i < w; i++) {                         // the ridge
    const u = i / w, m = Math.round(9 * Math.abs(Math.sin(u * 9)) * (0.4 + 0.6 * Math.abs(Math.sin(u * 3.1 + 1))) + 2);
    rect(x + i, hy - m, 1, m, OFF);
    rect(x + i, hy - m, 1, 1, GREY);
  }
  rect(x, hy, w, 1, ACC.browser);
  for (let k = 1; k < 5; k++) rect(x, hy + k * k + 1, w, 1, fade(ACC.browser, 0.75 - k * 0.12));      // the plain: lines closing on the horizon
  for (let k = -5; k <= 5; k++) line(cx + k * 3, hy + 1, cx + k * (w / 9), y + h - 1, fade(ACC.browser, 0.45));
}
// where in the chain of effects a carried one would land: 0 is first; -1 when the mouse is not over the devices
function insertAt() {
  if (ui.tab !== 0 || showMaster || mouse.y < BARY || mouse.y >= STRIPY || mouse.x < BWID) return -1;
  let at = 0;
  for (const d of devRects) if (d.kind === "ins" && (mouse.y >= d.y + d.h + 2 || (mouse.y >= d.y - 2 && mouse.x > d.x + d.w / 2))) at = d.slot + 1;     // (rows: a device on a row above the pointer is before it)
  return at;
}
function moveDevice(from) {
  const at = insertAt(), to = at > from ? at - 1 : at, T = tr(sel.t);
  if (at < 0 || to === from) return;
  const k = (i) => fkey("ins" + i), was = shut[k(from)];      // its fold goes with it
  if (from < to) for (let i = from; i < to; i++) shut[k(i)] = shut[k(i + 1)]; else for (let i = from; i > to; i--) shut[k(i)] = shut[k(i - 1)];
  shut[k(to)] = was;
  send("w_insmove", sel.t, from, to);
  seldev = "ins" + to;
  say(INSERTS[T.ins[from]] + " IS NOW EFFECT " + (to + 1) + " OF " + (names[sel.t] || ""));
}
// where among the MIDI effects a carried one would land, and moving it there; adding and taking out (docs/DEVICES-PLAN.md 1.1)
function mfxAt() {
  if (ui.tab !== 0 || showMaster || mouse.y < BARY || mouse.y >= STRIPY || mouse.x < BWID) return -1;
  let at = 0;
  for (const d of devRects) if (d.kind === "mfx" && (mouse.y >= d.y + d.h + 2 || (mouse.y >= d.y - 2 && mouse.x > d.x + d.w / 2))) at = d.slot + 1;
  return at;
}
function mfxMove(from) {
  const at = mfxAt(), to = at > from ? at - 1 : at, d = find(model.tracks[sel.t].devices, "midi", from), y = d && CAT.byType.get(d.type);
  if (at < 0 || to === from || !y) return;
  const k = (i) => fkey("mfx" + i), was = shut[k(from)];
  if (from < to) for (let i = from; i < to; i++) shut[k(i)] = shut[k(i + 1)]; else for (let i = from; i > to; i--) shut[k(i)] = shut[k(i - 1)];
  shut[k(to)] = was;
  send("w_mfx", sel.t, 2, from, to);
  seldev = "mfx" + to; if (bigKey === "mfx" + from) bigKey = "mfx" + to;
  say(y.name + " IS NOW MIDI EFFECT " + (to + 1) + " OF " + trackName(sel.t) + ".");
}
let mfxGuess = { t: -1, rev: -1, n: 0 };                // adds sent that the page's copy of the project has not caught up with yet: two quick ones count as two
function mfxAdd(t, kind, name, at = -1) {
  if (tr(t).type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: IT HAS NO NOTES FOR A MIDI EFFECT.");
  const n0 = mfxOf(t).length, n = mfxGuess.t === t && mfxGuess.rev === model.rev ? Math.max(n0, mfxGuess.n) : n0;
  if (n >= 4) return say(trackName(t) + " HAS FOUR MIDI EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST.");
  send("w_mfx", t, 1, at, kind);
  mfxGuess = { t, rev: model.rev, n: n + 1 };
  if (t === sel.t) seldev = "mfx" + (at < 0 || at > n ? n : at);
  say("ADDED " + name + " TO " + trackName(t) + ": MIDI EFFECT " + ((at < 0 || at > n ? n : at) + 1) + " OF " + (n + 1) + ".");
}
function mfxRemove(t, at) {
  const d = find(model.tracks[t].devices, "midi", at), y = d && CAT.byType.get(d.type);
  if (!y) return;
  send("w_mfx", t, 0, at, 0);
  if (t === sel.t) { if (seldev === "mfx" + at) seldev = ""; if (bigKey.startsWith("mfx")) bigKey = ""; }
  say("TOOK " + y.name + " OUT OF " + trackName(t) + ". UNDO BRINGS IT BACK.");
}
const mfxAddMenu = (t, x, y) => openMenu(x, y, "ADD A MIDI EFFECT", mfxKinds().map((k) => ({ label: k.name, tip: (MFX_HELP[k.panel] || k.name).split(". ")[0], pick: () => mfxAdd(t, k.kind, k.name) })));
const setSeq = (t, type) => send("w_seqtype", t, type);
const GW = 46;                                         // a knob's cell in a plain grid: seven letters and a gap
// A knob's cell (docs/M0-AUDIT.md 74): its label above it, in the quiet ink of a label, then the knob, then its value.
// n: the knob's size, 13, or 19 (large) or 27 (big). idle: why it does nothing as things stand (it is drawn grey, and can still be turned)
function fitv(s, w) {                                  // a value in the room it has: whole; or closed up to its unit; a time in seconds, fewer places; or with the unit's first letter; or the number alone
  if (tw(s) < w) return s;
  const sp = s.lastIndexOf(" "), num = sp > 0 ? s.slice(0, sp) : s, unit = sp > 0 ? s.slice(sp + 1) : "";
  if (tw(num + unit) < w) return num + unit;
  const u = unit.toUpperCase();
  if ((u === "MS" || u === "S") && /^\d*\.?\d+$/.test(num)) {       // "300 MS" is "0.3S", not "300M"; "1000 MS" is "1.0S", not "1000" (review H)
    const sec = +num / (u === "MS" ? 1000 : 1);
    for (let d = 2; d >= 0; d--) { const q = sec.toFixed(d) + "S"; if ((d < 2 || sec < 10) && +sec.toFixed(d) > 0 && tw(q) < w) return q; }
  }
  return unit && tw(num + unit[0]) < w ? num + unit[0] : fitw(num, w);
}
function knobCell(dv, p, x, y, label, cw = 38, idle = "", n = 13, what = "") {      // what: its name in the Info box, where that is not the engine's
  if (!p) return;
  const over = turn(dv, p, x, y, cw, n + 21, what || (label === p.label ? "" : p.label), idle), kx = x + ((cw - n) >> 1);
  const hb = heldBy(dv, p), bd = bandOf(dv, p), mine = bd && bd.mine;      // held by a macro; and its reach under the source in view
  const l = fitw(label || p.label, cw - 2), v = mine ? fitv(bd.words, cw - 2) : fitv(cw < 36 ? p.text.replace(" DB", "") : p.text, cw - 2);
  text(x + ((cw - tw(l)) >> 1), y, l, mine ? bd.c : idle ? GREY : over ? INK : DIM);
  knob(kx, y + 10, p.v, hb >= 0 ? MACC : idle ? GREY : over || (drag && drag.id === dv + ":" + p.id) ? PAL[sel.t] : INK, n);
  if (bd) band(kx, y + 10, n, bd);
  text(x + ((cw - tw(v)) >> 1), y + n + 13, v, mine ? bd.c : idle ? GREY : p.lock === 2 ? PAL[sel.t] : INK);
  if (hb >= 0) { const s = String(hb + 1); text(Math.min(kx + n + (bd ? 5 : 2), x + cw - tw(s)), y + 10, s, MACC); }      // a macro's: its colour and its number, whether the macros are open or not
  else if (p.lock === 2) rect(kx + n + 2, y + 10, 4, 4, PAL[sel.t]);    // locked on the chosen step
}
function fader(dv, p, x, y, label) {
  if (!p) return;
  const over = turn(dv, p, x, y, 28, 58, p.label);
  rect(x + 12, y, 3, 36, WELL);
  fillr(x + 9, y + 32 - Math.round(p.v * 32), 9, 4, over ? PAL[sel.t] : INK);
  text(x + 12, y + 40, label);
  const v = fitw(p.text.split(" ")[0], 24);
  text(x + ((28 - tw(v)) >> 1), y + 49, v);
  if (p.lock === 2) rect(x + 20, y, 4, 4, PAL[sel.t]);
}
// ---------------------------------------------------------------- panels: each device as a picture of what it does
// A panel's main values are set by dragging on its picture, which moves as the sound does; a choice is a row of
// words; what is left is a few knobs or faders beside it. The pictures read the track's own signal (S.scope), the
// sub synth's newest voice (S.live) and a sample's outline (S.wave).
let trig = 0, lastStep = -2;
const WV = ["SAW", "SQR", "TRI", "SIN"], RATIOS = [0.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14], TAU = Math.PI * 2;   // grey for lines; a lighter one for words
const fr = (t) => t - Math.floor(t), val = (p) => Math.round(p.min + p.v * (p.max - p.min));
const OSC = (w, t, pw) => w === 0 ? 2 * t - 1 : w === 1 ? (t < pw ? 1 : -1) : w === 2 ? 4 * Math.abs(t - 0.5) - 1 : Math.sin(2 * Math.PI * t);
const level = () => Math.min(1, tr(sel.t).meter * 2.5);         // how loud the chosen track is now, 0..1
function plot(x, y, w, h, fn, c = FG) {                        // a line, one dot wide, joined up
  let py = null;
  for (let i = 0; i < w; i++) {
    const v = Math.max(-1, Math.min(1, fn(i / (w - 1)))), yy = Math.round(y + (h - 1) * (0.5 - v * 0.5));
    if (py === null) py = yy;
    rect(x + i, Math.min(py, yy), 1, Math.abs(py - yy) + 1, c);
    py = yy;
  }
}
function scope(x, y, w, h, buf, c = FG, gain = 0) {            // the signal itself, held still on a rising crossing
  let z = 0, pk = 0.02;
  for (let i = 1; i < 256; i++) if (buf[i - 1] < 0 && buf[i] >= 0) { z = i; break; }
  for (let i = 0; i < 256; i++) pk = Math.max(pk, Math.abs(buf[z + i]));
  plot(x, y, w, h, (u) => buf[z + Math.floor(u * 255)] * (gain || 0.9 / pk), c);
  return pk > 0.021;
}
function pad2(x, y, w, h, dv, px, py, tip) {                    // a picture dragged on: across for one value, up and down for another
  const bx = px && bandOf(dv, px), by = py && bandOf(dv, py);
  if (bx) rect(x + w - 4, y + 1, 3, 3, bx.c);                   // something moves one of its values: a dot of that source's colour, in its corner
  if (by) rect(x + w - (bx ? 8 : 4), y + 1, 3, 3, by.c);
  if (mapping && lockStep < 0) return mapPic(x, y, w, h, dv, px, py, w, h, String(tip).split(". ")[0]);
  return hit(x, y, w, h, { tip, start: () => [px ? px.v : 0, py ? py.v : 0],
    drag: (d, v0) => { if (px) setPar(dv, px, v0[0] + d.dx / w); if (py) setPar(dv, py, v0[1] - d.dy / h); } });
}
function grab(hx, hy, dv, px, py, w, h, tip) {                  // a handle on a picture: a hollow square, dragged across for px and up and down for py (either may be missing)
  const bx = px && bandOf(dv, px), by = py && bandOf(dv, py), held = (px && heldBy(dv, px) >= 0) || (py && heldBy(dv, py) >= 0);
  if (bx) rect(hx + Math.round((clamp(bx.lo) - px.v) * w), hy, Math.round((clamp(bx.hi) - clamp(bx.lo)) * w) + 1, 1, bx.c);      // how far a source moves it: a line through the handle, along the way it goes
  if (by) rect(hx, hy - Math.round((clamp(by.hi) - py.v) * h), 1, Math.round((clamp(by.hi) - clamp(by.lo)) * h) + 1, by.c);
  const over = mapping && lockStep < 0 ? mapPic(hx - 5, hy - 5, 11, 11, dv, px, py, w, h, String(tip).split(". ")[0])
    : hit(hx - 5, hy - 5, 11, 11, { tip, start: () => [px ? px.v : 0, py ? py.v : 0], drag: (d, v0) => { if (px) setPar(dv, px, v0[0] + d.dx / w); if (py) setPar(dv, py, v0[1] - d.dy / h); } });
  mark(hx, hy, over ? PAL[sel.t] : held ? MACC : (bx && bx.mine) || (by && by.mine) ? (bx && bx.mine ? bx : by).c : INK);
}
function mark(hx, hy, c = INK) { rect(hx - 2, hy - 2, 5, 5, c); rect(hx - 1, hy - 1, 3, 3, PAPER); }      // a breakpoint on a picture
function area(x, y, w, h, fn, c = FG) {                         // a shape standing on its base: filled faintly, its top edge bright. fn(u) is its height, 0..1
  let py = null;
  g.globalAlpha = 0.22; g.fillStyle = c;
  const tops = [];
  for (let i = 0; i < w; i++) { const top = y + h - 1 - Math.round(Math.max(0, Math.min(1, fn(i / (w - 1)))) * (h - 1)); tops.push(top); g.fillRect(x + i, top, 1, y + h - top); }
  g.globalAlpha = 1;
  for (let i = 0; i < w; i++) { const top = tops[i]; if (py === null) py = top; rect(x + i, Math.min(py, top), 1, Math.abs(py - top) + 1, c); py = top; }
}
function choice(x, y, w, dv, p, words, col = PAL[sel.t]) {      // a choice as a row of words; col: what the chosen one is lit in (a MIDI effect's own colour)
  if (!p) return;
  const cw = Math.floor(w / words.length), cur = val(p) - p.min, cl = claimed(dv, p, x, y, w, 11, p.label);      // (being mapped, or a macro's: the row is one value to give or to leave)
  words.forEach((wd, i) => cl ? (fillr(x + i * cw, y, cw - 1, 11, i === cur ? fade(col, 0.6) : OFF), text(x + i * cw + ((cw - 1 - tw(wd)) >> 1), y + 2, wd, i === cur ? PAPER : DIM))
    : button(x + i * cw, y, cw - 1, 11, wd, i === cur, { tip: p.label + ": " + wd, click: () => setPar(dv, p, i / (p.max - p.min || 1)), menu: (pt) => modWithMenu(dv, p, pt) }, col));
  if (cl && mapping && mapCan(dv, p)) box(x - 1, y - 1, w + 1, 13, srcHue(mapping.layer, mapping.src));
}
const NOTE = {};                                       // envPic's lv: follow the track's newest note by its times
// a time as a knob words it ("36 MS", "1.20 S"), in seconds; -1: it does not read as a time
function secsOf(p) { const m = p && /(-?[\d.]+)\s*(MS|S)\b/.exec(String(p.text).toUpperCase()); return m ? +m[1] * (m[2] === "MS" ? 0.001 : 1) : -1; }
function envPic(x, y, w, h, a, d, s, r, lv, dv, ps, secs) {      // secs: its four times in seconds, where its knobs do not word them as times           // an envelope; lv: where the newest voice is on it; ps: its four parameters, for the handles
  const seg = (w - 20) / 3, xs = [a * seg + 2, d * seg + 2, 16, r * seg + 2], c = PAL[sel.t];
  const at = (k) => k < xs[0] ? k / xs[0] : k < xs[0] + xs[1] ? 1 - (1 - s) * (k - xs[0]) / xs[1] : k < xs[0] + xs[1] + xs[2] ? s : Math.max(0, s * (1 - (k - xs[0] - xs[1] - xs[2]) / xs[3]));
  area(x, y, w, h, (u) => at(u * (w - 1)));
  rect(x, y + h - 1, w, 1, fade(FG, 0.5));
  // Where the newest note is on it: a line down the picture that goes along it, and a dot where it meets the curve
  // (docs/M0-AUDIT.md 115). lv is [stage, level] where the engine says how the envelope itself stands (SUB, MULTI);
  // else NOTE: how long ago the note began and was let go, laid along the picture by the times its knobs read
  let dx = -1, lvl = -1;
  if (lv === NOTE) lv = S && S.live && S.live.length >= 32 && S.live[30] > 0 ? { age: S.live[30] - 1, rel: S.live[31] > 0 ? S.live[31] - 1 : -1 } : null;
  if (Array.isArray(lv) && lv[0] >= 0) {
    const l = lvl = Math.max(0, Math.min(1, lv[1]));
    dx = lv[0] === 0 ? xs[0] * l : lv[0] === 1 ? xs[0] + xs[1] * (s >= 0.999 ? 1 : Math.min(1, (1 - l) / (1 - s))) + (l <= s + 0.01 ? xs[2] / 2 : 0)
      : xs[0] + xs[1] + xs[2] + xs[3] * (1 - l / Math.max(s, 0.001));
  } else if (lv && !Array.isArray(lv) && ps) {
    const T = secs || ps.map(secsOf), ta = Math.max(T[0], 1e-4), td = Math.max(T[1], 1e-4), trl = Math.max(T[3], 1e-4);
    if (T[0] >= 0 && T[1] >= 0 && T[3] >= 0) {
      const hold = lv.rel < 0 ? lv.age : lv.age - lv.rel;      // how long it was, or has been, held
      const held = hold < ta ? xs[0] * hold / ta : hold < ta + td ? xs[0] + xs[1] * (hold - ta) / td : xs[0] + xs[1] + xs[2] / 2;
      if (lv.rel < 0) dx = held;
      else if (lv.rel <= trl) dx = xs[0] + xs[1] + xs[2] + xs[3] * lv.rel / trl;
      if (dx >= 0) lvl = lv.rel < 0 ? at(dx) : at(Math.min(held, xs[0] + xs[1])) * (1 - lv.rel / trl);
    }
  }
  if (dx >= 0) {
    const px = x + Math.round(Math.min(w - 2, dx));
    rect(px, y, 1, h, INK);
    rect(px - 1, y + h - 2 - Math.round(lvl * (h - 1)) - 1, 3, 3, INK);
  }
  const X = (k) => x + Math.round(Math.min(w - 3, k)), Y = (v) => y + h - 1 - Math.round(v * (h - 1));
  if (!ps) { mark(X(xs[0]), Y(1)); mark(X(xs[0] + xs[1]), Y(s)); mark(X(xs[0] + xs[1] + xs[2]), Y(s)); mark(X(xs[0] + xs[1] + xs[2] + xs[3]), Y(0)); return; }
  mark(X(xs[0] + xs[1] + xs[2]), Y(s));                 // where the note is let go
  grab(X(xs[0]), Y(1), dv, ps[0], null, seg, h, "Attack " + ps[0].text + ". Drag across");
  grab(X(xs[0] + xs[1]), Y(s), dv, ps[1], ps[2], seg, h, "Decay " + ps[1].text + " and sustain " + ps[2].text + ". Drag across for the decay, up and down for the sustain");
  grab(X(xs[0] + xs[1] + xs[2] + xs[3]), Y(0), dv, ps[3], null, seg, h, "Release " + ps[3].text + ". Drag across");
}
// A part of a device: its own box, name and colour. What is drawn after it takes that colour, until the next part.
let DACC = INK;
function section(x, y, w, title, col, h = 132) {
  FG = col || DACC;
  fillr(x - 3, y - 3, w + 6, h + 4, fade(PAPER, 0.55)); box(x - 3, y - 3, w + 6, h + 4, fade(FG, 0.45));
  text(x, y, title, FG);
}
// a filter's response at u (0..1 across ten octaves) as a height 0..1
function resp(u, cut, res, type) {
  const q = 0.7 + res * 9, r = Math.pow(2, (u - cut) * 10), den = Math.sqrt((1 - r * r) ** 2 + (r / q) ** 2);
  const m = type === 2 ? r * r / den : type === 1 ? (r / q) / den * (1 + res * 2) : 1 / den;
  return (Math.max(-30, Math.min(18, 20 * Math.log10(Math.max(m, 1e-4)))) + 30) / 48;
}
function filterPic(x, y, w, h, dv, cut, res, type, liveCut) {
  const c = PAL[sel.t];
  const cv = liveCut >= 0 ? Math.max(0, Math.min(1, liveCut)) : cut.v;      // where a sounding note's envelope, key and LFO have the cutoff now: the curve itself goes there, as ELASTICAT's does
  area(x, y, w, h, (u) => resp(u, cv, res.v, type));
  rect(x, y + h, w, 1, fade(FG, 0.5));
  rect(x, y, tw(cut.text) + 2, 9, PAPER); text(x + 1, y, cut.text);
  const over = pad2(x, y, w, h, dv, cut, res, "Filter. Drag across for cutoff " + cut.text + ", up and down for resonance " + res.text);
  mark(x + Math.round(cut.v * (w - 1)), y + h - 1 - Math.round(resp(cut.v, cut.v, res.v, type) * (h - 1)), over ? c : INK);
}

function drawSub(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t], L = S.live;
  if (!P(26)) return;
  section(x, y, 190, "OSC", ACC.dev);                 // the two oscillators and the sub as one wave, beating as they detune
  const w1 = val(P(0)), w2 = val(P(1)), oct = Math.pow(2, val(P(2))), mixv = P(4).v, sub = P(5).v, pw = 0.05 + 0.9 * P(26).v, drift = now / 1000 * (0.15 + P(3).v * 3);
  plot(x, y + 11, 190, 25, (u) => (OSC(w1, fr(u * 2), pw) * (1 - mixv) + OSC(w2, fr(u * 2 * oct + drift), pw) * mixv + (fr(u) < 0.5 ? sub : -sub)) / (1 + sub * 0.8) * 0.85);
  choice(x, y + 40, 92, 2, P(0), WV);
  choice(x + 98, y + 40, 92, 2, P(1), WV);
  [2, 3, 4, 5, 6].forEach((id, i) => knobCell(2, P(id), x + i * 38, y + 56, SHORT[id]));
  [7, 26, 20, 21].forEach((id, i) => knobCell(2, P(id), x + i * 38, y + 94, SHORT[id]));
  x += 198;
  section(x, y, 114, "FILTER", ACC.fx);
  filterPic(x, y + 12, 114, 60, 2, P(8), P(9), 0, L[1] >= 0 ? L[0] : -1);
  [9, 10, 11].forEach((id, i) => knobCell(2, P(id), x + i * 38, y + 80, SHORT[id]));
  x += 122;
  [["FILTER ENV", 12, 1, ACC.mix], ["AMP ENV", 16, 3, ACC.clip]].forEach(([title, b, li, col]) => {
    section(x, y, 124, title, col);
    const [a, d, s, r] = [0, 1, 2, 3].map((i) => P(b + i));
    envPic(x, y + 12, 124, 60, a.v, d.v, s.v, r.v, [L[li], L[li + 1]], 2, [a, d, s, r]);
    [a, d, s, r].forEach((p, i) => knobCell(2, p, x + i * 31, y + 82, "ADSR"[i], 31));
    x += 132;
  });
  section(x, y, 114, "LFO", ACC.ok);                          // the LFO's wave, a dot riding it at its own rate
  const lw = val(P(23)), hz = 0.05 * Math.pow(600, P(22).v), ph = fr(now / 1000 * hz / 2);
  const lf = (u) => { const t = fr(u * 2); return lw === 0 ? Math.sin(2 * Math.PI * t) : lw === 1 ? 4 * Math.abs(t - 0.5) - 1 : lw === 2 ? (t < 0.5 ? 1 : -1) : Math.sin(Math.floor(u * 8) * 91.7) * 0.9; };
  plot(x, y + 12, 114, 38, (u) => lf(u) * 0.85);
  rect(x + Math.round(ph * 113) - 1, y + 12 + Math.round(37 * (0.5 - lf(ph) * 0.425)) - 1, 3, 3, c);
  choice(x, y + 56, 114, 2, P(23), ["SIN", "TRI", "SQR", "RND"]);
  [22, 24, 25].forEach((id, i) => knobCell(2, P(id), x + i * 38, y + 74, SHORT[id]));
}

// ---- JUNE, the six-voice DCO synth (docs/DEVICES-PLAN.md 5.1), as its picture 09-june-lfo has it: the wave being
// made (saw, pulse and sub added, the pulse's width moving with what moves it), the filter's curve, the envelope with
// its handles, the LFO, the chorus as its two buttons, and PLAY. Ids are core/june.h's JU_*.
function drawJune(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t], L = S.live;
  if (!P(29)) return;
  section(x, y, 154, "DCO", ACC.dev);
  const by = val(P(5)), hz = 0.1 * Math.pow(300, P(0).v), lfo = Math.sin(2 * Math.PI * fr(now / 1000 * hz));
  const env = L && L[3] >= 0 ? Math.max(0, Math.min(1, L[4])) : 0, pw = 0.5 - 0.45 * P(4).v * (by === 2 ? 1 : by === 1 ? env : 0.5 + 0.5 * lfo);
  const pu = val(P(6)), sa = val(P(7)), sub = P(8).v, nz = P(9).v;
  plot(x, y + 11, 154, 30, (u) => {
    const t = fr(u * 2), n = nz ? (fr(Math.sin(u * 977.3 + now * 0.01) * 43758.5) * 2 - 1) * nz * 0.5 : 0;
    return Math.max(-1, Math.min(1, ((pu ? (t < pw ? 1 : -1) : 0) + (sa ? 1 - 2 * t : 0)) * 0.42 + (fr(u) < 0.5 ? 1 : -1) * sub * 0.38 + n));
  });
  [[6, "PULSE"], [7, "SAW"]].forEach(([id, l], i) => button(x + i * 33, y + 45, 32, 11, l, !!val(P(id)), { tip: P(id).name + ": " + (val(P(id)) ? "on" : "off") + ". Click to turn it " + (val(P(id)) ? "off" : "on"), click: () => setPar(2, P(id), val(P(id)) ? 0 : 1) }, c));
  choice(x + 82, y + 45, 72, 2, P(2), ["16'", "8'", "4'"]);
  [[4, "PWM"], [8, "SUB"], [9, "NOISE"], [3, "LFO"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * 38, y + 62, l));
  text(x, y + 109, "PWM BY", DIM);
  choice(x + 40, y + 107, 114, 2, P(5), ["LFO", "ENV", "MAN"]);
  x += 162;
  section(x, y, 132, "VCF", ACC.fx);
  filterPic(x, y + 12, 132, 36, 2, P(11), P(12), 0, -1);
  [[11, "FREQ"], [12, "RES"], [13, "ENV"]].forEach(([id, l], i) => knobCell(2, P(id), x + 2 + i * 44, y + 54, l, 40));
  [[14, "LFO"], [15, "KEY"]].forEach(([id, l], i) => knobCell(2, P(id), x + 2 + i * 44, y + 92, l, 40));
  text(x + 92, y + 94, "HPF", DIM);
  choice(x + 90, y + 106, 42, 2, P(10), ["0", "1", "2", "3"]);
  x += 140;
  section(x, y, 112, "ENV", ACC.clip);
  const [a, d, s, r] = [18, 19, 20, 21].map(P);
  envPic(x, y + 12, 112, 48, a.v, d.v, s.v, r.v, L ? [L[3], L[4]] : null, 2, [a, d, s, r]);
  [a, d, s, r].forEach((q, i) => knobCell(2, q, x + i * 28, y + 66, "ADSR"[i], 28));
  text(x, y + 109, "VCA", DIM);
  choice(x + 26, y + 107, 86, 2, P(16), ["ENV", "GATE"]);
  x += 120;
  section(x, y, 46, "LFO", ACC.ok);
  knobCell(2, P(0), x + 1, y + 14, "RATE", 44);
  knobCell(2, P(1), x + 1, y + 54, "DELAY", 44);
  rect(x + 3 + Math.round((lfo * 0.5 + 0.5) * 38), y + 104, 3, 3, c);         // the LFO itself, a dot going to and fro at its rate
  rect(x + 4, y + 105, 40, 1, fade(FG, 0.4));
  x += 54;
  section(x, y, 52, "CHORUS", "#ef5fa7");
  const ch = val(P(22));
  [["I", 1], ["II", 2]].forEach(([l, bit], i) => {
    const on = !!(ch & bit), over = hit(x + i * 27, y + 14, 25, 30, { tip: "Chorus " + l + ": " + (on ? "on" : "off") + ". Both on is I+II, both off is no chorus", click: () => setPar(2, P(22), (ch ^ bit) / 3) });
    fillr(x + i * 27, y + 14, 25, 30, on ? c : over ? OFF : PANEL); box(x + i * 27, y + 14, 25, 30, on ? c : GREY);
    text(x + i * 27 + ((25 - tw(l)) >> 1), y + 25, l, on ? PAPER : DIM);
  });
  knobCell(2, P(23), x + 4, y + 56, "HISS", 44);
  x += 60;
  section(x, y, 158, "PLAY", "#9b7cf2");
  text(x, y + 12, "ASSIGN", DIM);
  choice(x, y + 22, 158, 2, P(24), ["POLY 1", "POLY 2", "UNISON"]);
  [[25, "PORTA"], [26, "BEND"], [27, "BEND VCF"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * 53, y + 40, l, 52));
  [[28, "MOD LFO"], [29, "VEL"], [17, "LEVEL"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * 53, y + 80, l, 52));
}

function drawFM(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t];
  if (!P(17)) return;
  section(x, y, 100, "OPERATORS", ACC.dev);                    // the stack: each modulator pours into the one below it
  const bx = x + 14, o2 = y + 12, o1 = y + 56, oc = y + 100;
  [[P(7), "MOD 2", o2], [P(0), "MOD 1", o1], [null, "CARRIER", oc]].forEach(([p, nm, oy]) => {
    const over = p && turn(2, p, bx, oy, 40, 22, nm + " ratio");
    box(bx, oy, 40, 22, over ? c : FG);
    const n = p ? p.text : "1";
    text(bx + ((40 - tw(n, 2)) >> 1), oy + 4, n, INK, 2);
    text(bx + 44, oy + 3, nm);
    text(bx + 44, oy + 12, p ? "RATIO" : "OUT", DIM);
  });
  [[P(8), o2 + 22, "Index 2: how much modulator 2 pours into modulator 1"], [P(2), o1 + 22, "Index: how much modulator 1 pours into the carrier"]].forEach(([p, py, tip]) => {
    const wd = 2 + Math.round(p.v * 14), px = bx + 20 - (wd >> 1), over = turn(2, p, bx + 2, py, 36, 22, tip);
    rect(px - 1, py, 1, 22, over ? c : GREY); rect(px + wd, py, 1, 22, over ? c : GREY);
    if (p.v > 0.01) for (let k = 0; k < 4; k++) rect(px, py + Math.floor((now / 28 + k * 5.5) % 21), wd, 2, c);
    text(bx + 44, py + 7, p.text, DIM);
  });
  const fb = P(3), fo = turn(2, fb, x, o1, 13, 22, "Feedback: modulator 1 into itself"), fc = fb.v > 0.01 ? c : GREY;
  rect(x + 3, o1 + 5, 11, 1, fo ? INK : fc); rect(x + 3, o1 + 5, 1, 12, fo ? INK : fc); rect(x + 3, o1 + 16, 11, 1, fo ? INK : fc);
  if (fb.v > 0.01) { const q = Math.floor(now / (160 - fb.v * 120)) % 3; rect(x + 2 + (q === 1 ? 0 : 6), o1 + (q === 0 ? 4 : q === 1 ? 10 : 15), 3, 3, INK); }
  x += 108;
  section(x, y, 112, "TONE", ACC.ok, 54);             // the sound itself while it plays; the wave it would make while it rests
  const r1 = RATIOS[val(P(0))] || 1, idx = P(2).v * P(2).v * 9 * (1 - P(4).v + P(4).v * (P(6).v + (1 - P(6).v) * 0.5));
  if (level() < 0.03 || !scope(x, y + 12, 112, 42, S.scope)) plot(x, y + 12, 112, 42, (u) => Math.sin(4 * Math.PI * u + idx * Math.sin(4 * Math.PI * u * r1)) * 0.85);
  section(x, y + 62, 112, "INDEX ENV", ACC.fx, 70);
  const ia = P(4).v, is = P(6).v, td = 0.03 + P(5).v * 0.5;
  area(x, y + 71, 112, 44, (u) => 1 - ia + ia * (is + (1 - is) * Math.exp(-u / td)));
  rect(x, y + 114, 112, 1, fade(FG, 0.5));
  grab(x + Math.round(P(5).v * 108) + 2, y + 114 - Math.round((1 - ia + ia * is) * 43), 2, P(5), P(6), 112, 44, "Index envelope. Drag across for its decay, up and down for where it settles");
  x += 120;
  section(x, y, 124, "AMP ENV", ACC.clip);
  const [a, d, s, r] = [10, 11, 12, 13].map(P);
  envPic(x, y + 12, 124, 60, a.v, d.v, s.v, r.v, NOTE, 2, [a, d, s, r]);
  [a, d, s, r].forEach((p, i) => knobCell(2, p, x + i * 31, y + 82, "ADSR"[i], 31));
  x += 132;
  section(x, y, 114, "TOUCH", ACC.mix);
  [[1, "FINE"], [4, "I ENV"], [9, "VEL>I"], [16, "V RATE"], [17, "VIB"], [14, "VEL"], [15, "LEVEL"]].forEach(([id, l], i) => knobCell(2, P(id), x + (i % 3) * 38, y + 12 + Math.floor(i / 3) * 40, l));
}

function drawPluck(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t];
  if (!P(9)) return;
  section(x, y, 180, "STRING", ACC.dev, 74);                       // the string, moving as loud as the track is; the mark is where it is picked
  const pos = 0.04 + 0.46 * P(3).v, A = level(), tone = P(0).v, uni = P(4).v, sy = y + 14;
  const shape = (ph, amp) => (u) => { let v = 0; for (let k = 1; k <= 5; k++) v += Math.sin(k * Math.PI * u) * Math.sin(k * Math.PI * pos) / k * Math.cos(now / 45 * k + ph * k); return v * amp; };
  rect(x, sy + 14, 2, 26); rect(x + 178, sy + 14, 2, 26);
  if (uni > 0.01) plot(x + 2, sy + 4, 176, 52, shape(now / 700 * (0.3 + P(5).v * 3), A * uni * 0.8), GREY);
  plot(x + 2, sy, 176, 52, shape(0, A * 0.95));
  const mx = x + 2 + Math.round(pos * 176), ms = 2 + Math.round(tone * 4);
  for (let i = 0; i <= ms; i++) rect(mx - (ms - i), sy - 2 + i, 2 * (ms - i) + 1, 1, c);
  pad2(x, sy - 2, 180, 58, 2, P(3), P(0), "String. Drag across for where it is picked, up and down for how bright the pick is");
  x += 188;
  section(x, y, 100, "DECAY", ACC.clip, 74);          // how long it rings; brighter, its line is whiter
  const td = 0.05 + P(2).v * 0.6, br = P(1).v, tr2 = 0.02 + P(6).v * 0.3;
  area(x, y + 14, 100, 55, (u) => Math.exp(-u / td), br > 0.66 ? INK : br > 0.33 ? FG : fade(FG, 0.6));
  plot(x, y + 14, 100, 109, (u) => Math.exp(-u / tr2), c);
  rect(x, y + 68, 100, 1, fade(FG, 0.5));
  pad2(x, y + 12, 100, 56, 2, P(2), P(1), "Decay. Drag across for how long it rings, up and down for how bright it stays. The line is the release");
  x -= 188; FG = DACC;
  [[4, "UNISON"], [5, "DETUNE"], [6, "RELEASE"], [7, "DRIVE"], [8, "VEL"], [9, "LEVEL"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * GW, y + 80, l, GW));
}

function drawDrum(x, y) {
  const D = (i) => par.get(i), c = PAL[sel.t];
  if (!D(10) || D(11)) return;                          // (a sampler's values, still there for a moment after the pad is given a drum synth)
  section(x, y, 170, "SHAPE", ACC.dev, 92);           // the hit over time: the tone's body, the noise over it, the pitch's fall above
  const w = 170, h = 76, py = y + 12, hh = h - 22, ta = 0.03 + D(4).v * 0.6, tn = 0.02 + D(6).v * 0.6, ts = 0.01 + D(3).v * 0.4, lvl = D(10).v, nz = D(5).v, sw = D(2).v;
  area(x, py + h - hh, w, hh, (u) => Math.exp(-u / ta) * lvl);
  area(x, py + h - hh, w, hh, (u) => Math.exp(-u / tn) * nz, c);
  plot(x, py, w, 20, (u) => sw * Math.exp(-u / ts) * 2 - 1, ACC.warn);
  rect(x, py + h, w, 1, fade(FG, 0.5));
  const age = (now - trig) / (250 + D(4).v * 1200);
  if (age >= 0 && age < 1) rect(x + Math.round(age * (w - 1)), py, 1, h, INK);
  grab(x + Math.round(D(4).v * (w - 6)) + 3, py + h - Math.round(lvl * hh), 2, D(4), D(10), w, hh, "Tone. Drag across for its decay " + D(4).text + ", up and down for its level");
  grab(x + Math.round(D(6).v * (w - 6)) + 3, py + h - Math.round(nz * hh), 2, D(6), D(5), w, hh, "Noise. Drag across for its decay " + D(6).text + ", up and down for how much");
  grab(x + Math.round(D(3).v * (w - 6)) + 3, py + 19 - Math.round(sw * 19), 2, D(3), D(2), w, 20, "Pitch sweep. Drag across for how long it falls, up and down for how far");
  const rx = x + 178, p = D(1);
  p.text = noteName(val(p));
  const over = turn(2, p, rx, y + 12, 76, 24, "Pitch " + p.text + ": the note this drum plays, whatever pad it is on");
  text(rx, y, "PITCH");
  box(rx, y + 12, 76, 24, over ? c : FG);
  text(rx + ((76 - tw(p.text, 2)) >> 1), y + 17, p.text, INK, 2);
  text(rx, y + 44, "WAVE");
  choice(rx, y + 54, 76, 2, D(0), ["SIN", "TRI", "SQR", "MTL"]);
  [[7, "N TONE"], [8, "DRIVE"], [9, "PAN"]].forEach(([id, l], i) => knobCell(2, D(id), x + i * 44, y + 98, l));
}

// The sampler (docs/M0-AUDIT.md 69). Its picture is the sound's outline: the part that plays is lit, from its start
// to its end; where it loops, the loop's two ends stand over it. The picture can be drawn in close: dragged up it
// shows less of the sound, larger, and down more of it; dragged sideways it moves along the sound. The two ends, and
// the loop's two, are each dragged where they stand. Under it: how it plays (out, or while held), which way, whether
// it loops, its filter; then its knobs.
const wz = { key: "", a: 0, b: 1 };                     // the stretch of the sound the picture shows, each end 0..1 of it
function waveWin(a, b) {                                // .. set, and the engine told, which sends the outline of that stretch
  const wd = Math.max(0.002, Math.min(1, b - a));
  a = Math.max(0, Math.min(1 - wd, a));
  if (Math.abs(a - wz.a) < 1e-6 && Math.abs(a + wd - wz.b) < 1e-6) return;
  wz.a = a; wz.b = a + wd;
  node && node.port.postMessage({ sel: { ...sel, wa: wz.a, wb: wz.b > wz.a && (wz.a > 0 || wz.b < 1) ? wz.b : 0, wp: wz.wp | 0 } });
}
// The sampler's second face and its effect (docs/M0-AUDIT.md 79). CONTROLS, where SAMPLE shows the sound: the filter's
// shape, the LFO, and the pitch envelope, each a picture with its values as numbers under it. The effect has a box of
// its own at the right: its kind, a picture of what that kind does to a sound, and its two knobs, named by the kind.
let smpTab = 0;                                         // 0 SAMPLE, 1 CONTROLS: the page's own, the same for every sampler
const SFX = [["OFF", "A", "B", "No effect"],
  ["STRETCH", "FACTOR", "GRAIN", "Stretch: the sound made up to eight times as long at the same pitch, out of grains. FACTOR is how many times as long; GRAIN is a grain's length, 5 to 200 milliseconds"],
  ["LOOP", "OFFSET", "LENGTH", "Loop: a short stretch of the sound goes round and round for as long as the sound would have lasted. OFFSET is where along the sound it begins; LENGTH is how long it is, 4 to 500 milliseconds"],
  ["PITCH ENV", "AMOUNT", "DECAY", "Pitch envelope: the note begins off its pitch and comes home. AMOUNT is from two octaves under to two over, nothing in the middle; DECAY is how long it takes, 5 milliseconds to 2 seconds"],
  ["PUNCH", "AMOUNT", "TIME", "Punch: the front of the sound made louder. AMOUNT is how much, to four times; TIME is how long that takes to fall away, 5 to 300 milliseconds"],
  ["8-BIT", "RATE", "BITS", "8-Bit: the sound read at fewer frames a second and kept in fewer levels. RATE turned up reads fewer frames, down to 400 a second; BITS turned up keeps fewer levels, from eight bits down to two"],
  ["FM", "AMOUNT", "FREQ", "FM: a sine bends the pitch the sound is read at. AMOUNT is how far; FREQ is the sine's frequency, 1 Hz to 4 kHz"],
  ["RING MOD", "AMOUNT", "FREQ", "Ring mod: the sound times a sine, which moves it to either side of the sine's frequency. AMOUNT is how much of it; FREQ is 20 Hz to 5 kHz"],
  ["SUB OSC", "AMOUNT", "FREQ", "Sub osc: a low sine under the sound, as loud as the sound is at each moment. AMOUNT is how much; FREQ is 30 to 200 Hz"],
  ["NOISE", "AMOUNT", "COLOR", "Noise: noise with the sound, as loud as the sound is at each moment. AMOUNT is how much; COLOR is how bright the noise is"]];
const LFOW = ["SINE", "TRIANGLE", "SAW", "SQUARE", "RANDOM"];
function curve(x, y, w, h, fn, c = FG) {                // a line: fn(u) is -1..1 about the middle
  let py = null;
  for (let i = 0; i < w; i++) { const q = y + Math.round((1 - Math.max(-1, Math.min(1, fn(i / (w - 1))))) / 2 * (h - 1)); if (py === null) py = q; rect(x + i, Math.min(py, q), 1, Math.abs(py - q) + 1, c); py = q; }
}
function numCell(dv, p, x, y, w, label, col, idle = "", what = "") {      // a value as a number under its name, dragged up and down
  if (!p) return;
  const over = turn(dv, p, x, y, w, 17, what || (label === p.label ? "" : p.label), idle);
  const hb = heldBy(dv, p), bd = bandOf(dv, p), v = fitv(bd && bd.mine ? bd.words : p.text, w - 1);
  text(x, y, fitw(label, w - 1), bd && bd.mine ? bd.c : idle ? GREY : over ? INK : DIM); text(x, y + 9, v, hb >= 0 ? MACC : bd && bd.mine ? bd.c : idle ? GREY : p.lock === 2 ? INK : col);
  if (bd) rect(x, y + 17, tw(v), 1, bd.c);              // something moves it: a line of that source's colour
  else if (over) rect(x, y + 17, tw(v), 1, INK);
}
function drawSmpControls(M, x, y, w) {
  const c = PAL[sel.t], top = y + 13, py = y + 23, ph = 34, ny = y + 60, filt = val(M(15)), noF = filt ? "" : "the filter is off", ox = OX;      // (ox: where the rack stands now, for a list opened later)
  // the filter: its shape, as its kind, frequency and resonance make it
  text(x, top, "FILTER", filt ? INK : DIM);
  fillr(x, py, 80, ph, WELL);
  if (filt) area(x, py, 80, ph, (u) => resp(u, M(5).v, M(16).v, filt === 2 ? 2 : filt === 3 ? 1 : 0), c); else rect(x, py + (ph >> 1), 80, 1, GREY);
  hit(x, py, 80, ph, { tip: filt ? "The filter's shape: " + M(15).text + " at " + M(5).text + ", resonance " + M(16).text + ". Its kind is chosen under this box" : "The filter is off: choose a kind under this box" });
  numCell(2, M(5), x, ny, 46, "FREQ", c, noF, "FILTER FREQ"); numCell(2, M(16), x + 50, ny, 30, "RES", c, noF, "FILTER RES");
  // the LFO: its wave, its rate, and how far it moves each of four things
  const lx = x + 86, wave = val(M(24)), moving = [25, 26, 27, 28].some((id) => M(id).v > 0.001), noL = moving ? "" : "the LFO moves nothing yet: turn up one of its four amounts";
  const shape = (u) => { const ph2 = (u * 2) % 1; return wave === 1 ? (ph2 < 0.5 ? ph2 * 4 - 1 : 3 - ph2 * 4) : wave === 2 ? 1 - ph2 * 2 : wave === 3 ? (ph2 < 0.5 ? 1 : -1) : wave === 4 ? [0.3, -0.7, 0.8, -0.2, 0.5, -0.9, 0.1, 0.6][Math.floor(u * 8) % 8] : Math.sin(ph2 * 2 * Math.PI); };
  text(lx, top, "LFO", moving ? INK : DIM);
  fillr(lx, py, 46, ph, WELL); curve(lx + 2, py + 4, 42, ph - 8, (u) => shape(u) * 0.9, moving ? c : GREY);
  hit(lx, py, 46, ph, { tip: "The LFO's wave, " + LFOW[wave] + ", at " + M(23).text + ". It begins afresh with each note" + (moving ? "" : ". It moves nothing yet: turn up one of its four amounts") });
  button(lx + 50, py, 78, 11, LFOW[wave], false, { tip: "The LFO's wave: " + LFOW[wave] + ". Click to choose another",
    click: () => openMenu(lx + 50 + ox, py + 12, "LFO WAVE", LFOW.map((nm, i) => ({ label: nm, on: i === wave, pick: () => { setPar(2, M(24), i / 4); say("LFO WAVE " + nm + "."); } }))) }, c);
  numCell(2, M(23), lx + 50, py + 16, 78, "RATE", c, noL);
  [[25, "LEVEL"], [26, "PITCH"], [27, "PAN"], [28, "FILTER"]].forEach(([id, l], i) => numCell(2, M(id), lx + i * 32, ny, 31, l, c, id === 28 && !filt ? "the filter is off" : ""));
  // the pitch envelope: where the note's pitch begins, and how long it takes to come home
  const px = x + 218, amt = M(29).v * 2 - 1, tau = 0.005 * Math.pow(1000, M(30).v), noP = Math.abs(amt) < 0.002 ? "the pitch envelope's amount is at nothing" : "";
  text(px, top, "PITCH ENV", noP ? DIM : INK);
  fillr(px, py, 80, ph, WELL); rect(px, py + (ph >> 1), 80, 1, GREY);
  if (!noP) curve(px, py + 2, 80, ph - 4, (u) => amt * Math.exp(-u / tau), c);
  hit(px, py, 80, ph, { tip: noP ? "The pitch envelope is at nothing: the note begins at its own pitch. Turn AMOUNT to begin it above or below" : "The pitch envelope: the note begins " + M(29).text + " off its pitch and comes home over " + M(30).text + ". The picture is the first second" });
  numCell(2, M(29), px, ny, 40, "AMOUNT", c, "", "PITCH ENV AMOUNT"); numCell(2, M(30), px + 42, ny, 38, "DECAY", c, noP, "PITCH ENV DECAY");
}
// ---------------------------------------------------------------- a sampler's sound, as a thing of its own (docs/M0-AUDIT.md 88)
// The sound the chosen sampler holds can be found in the browser, trimmed to its start and end, made as loud as can
// be, carried onto an audio track's clip, and carried into a folder of your own samples to be kept there as a file.
// A sound changed is the project's own from then on: the file it came from is never touched.
const soundAsks = new Map();                            // answers awaited from the engine in this page: a number -> what to do with the sound
let soundAskN = 0, bseek = "", bfolderOver = null;
function curSound(t = sel.t) {                          // { t, slot, path, name } of the chosen sampler's sound, or null
  const T = model && model.tracks[t];
  if (!T || !T.devices || (!smpLike(T) && T.type !== 2)) return null;
  if (T.type === 0) { const slot = poolSlot(t), path = poolOf(T)[slot]; return path ? { t, slot, path, name: soundName(CAT, path) } : null; }      // an ELASTICAT: the one of its sixteen its SAMPLE value names
  const slot = T.type === 2 ? curSlot(t) : 0, d = T.type === 2 ? T.devices.find((q) => (q.role === "pad" || q.role === "layer") && q.at === slot) : find(T.devices, "src");
  return d && d.path && d.type !== 22 ? { t, slot, path: d.path, name: soundName(CAT, d.path) } : null;
}
async function soundWav(q) {                            // the sound as a WAV file's bytes, or null where it cannot be had
  if (q.zone && !engine) { const z = await zoneData(q.path), ch = z && z.ch === 2 ? 2 : 1; return z ? wavFloat(z.data.slice(0, z.n * ch), z.rate || 44100, ch) : null; }    // a ZONES' sound, kept here by its name
  const mine = q.zone ? null : userSamples.get(q.t + ":" + q.slot);
  if (mine) return wavFloat(new Float32Array(mine.data), 44100, mine.ch);
  if (engine) { try { const res = await fetch("./sound/" + q.t + "/" + q.slot, { cache: "no-store" }); return res.ok ? new Uint8Array(await res.arrayBuffer()) : null; } catch { return null; } }
  const got = await new Promise((done) => { const ask = ++soundAskN; soundAsks.set(ask, done); node.port.postMessage({ sound: { t: q.t, slot: q.slot, ask } }); setTimeout(() => { if (soundAsks.delete(ask)) done(null); }, 4000); });
  return got && got.data && got.data.length >= 2 ? wavFloat(got.data, 44100, got.ch) : null;
}
const ownSounds = () => { const seen = new Set(), out = []; if (model) for (const r of refsOf(model)) if (/^(page|proj):/.test(r.ref) && !seen.has(r.ref)) { seen.add(r.ref); out.push(r); } return out; };      // the sounds the open project keeps itself, each once
function soundFind(q) {                                 // the browser opened where the sound lies, with it chosen
  const show = (place, folder, label) => { ui.bopen = true; browseTo("SAMPLES"); bplace = place; if (place) bpath[place] = folder; bfind = ""; bfilt.SAMPLES = { dev: "", tag: "", stars: 0 }; bsel = bseek = "sample" + label; keep();
    say(label + " IS IN " + LIBS[place].name + (folder ? ", IN " + folder.toUpperCase() : "") + "."); };
  if (q.path.startsWith("builtin:")) return show(0, "", q.name);
  for (const p of [0, 1]) {
    const root = (libCache.get(p + ":") || {}).dir;
    if (root && q.path.startsWith(root + "/")) { const rel = q.path.slice(root.length + 1), cut = rel.lastIndexOf("/"); return show(p + 1, cut < 0 ? "" : rel.slice(0, cut), rel.slice(cut + 1).replace(/\.[^.]+$/, "").toUpperCase()); }
  }
  if (/^(page|proj):/.test(q.path)) { show(3, "@", q.name); return say(q.name + " IS KEPT WITH THIS PROJECT: A FILE LOADED FROM THIS COMPUTER, A RECORDING, OR A SOUND THAT WAS CHANGED. SHOWN IN SAMPLES, PROJECTS, THIS PROJECT."); }
  say(q.name + " IS NOT IN A LIBRARY THE BROWSER SHOWS.");
}
function soundEdit(q, what) {
  send("w_sedit", q.t, q.slot, what); resyncAt = performance.now() + 300;
  say(what ? "MAKING " + q.name + " AS LOUD AS IT CAN BE. THE NEW SOUND IS THE PROJECT'S OWN; UNDO BRINGS BACK THE OLD." : "TRIMMING " + q.name + (tr(q.t).type === 0 ? " TO ITS RANGE" : " TO ITS START AND END") + ". THE NEW SOUND IS THE PROJECT'S OWN; UNDO BRINGS BACK THE OLD.");
}
function soundMenu(q) {
  openMenu(mouse.x, mouse.y, q.name, [
    { label: "FIND IN BROWSER", tip: "Open the browser at the folder this sound's file lies in, with it chosen", pick: () => soundFind(q) },
    { label: tr(q.t).type === 0 ? "TRIM TO RANGE" : "TRIM TO START AND END", tip: (tr(q.t).type === 0 ? "Cut away what lies outside the range, the box in the picture: the sound is then just the range, and the loop stays where it was in it." : "Cut away what lies before its start and after its end: the sound is then just the part that plays.") + " The new sound is kept with the project; the file it came from is not touched. Undo brings back the old", pick: () => soundEdit(q, 0) },
    { label: "NORMALIZE", tip: "Make it as loud as it can be without clipping: its loudest moment at full level. The new sound is kept with the project; the file it came from is not touched. Undo brings back the old", pick: () => soundEdit(q, 1) }]);
}
// The sound carried out of its sampler and let go: over an audio track, into the clip under the pointer (or its
// chosen clip); over the browser showing your own samples, into the folder shown, or the folder under the pointer.
async function soundDrop(q, t) {
  if (mouse.x < BWID) {
    if (!LIBS[1].has) return say("THERE IS NO LIBRARY OF YOUR OWN SAMPLES TO KEEP IT IN: THAT IS ON THE MOVE, OR ON A COMPUTER THAT RUNS THE ENGINE.");
    if (bcat !== "SAMPLES" || bplace !== 1) return say("OPEN SAMPLES > MY SAMPLES IN THE BROWSER, AT THE FOLDER IT SHOULD GO IN, AND CARRY IT THERE. ONLY YOUR OWN SAMPLES CAN BE WRITTEN TO.");
    return libSave(q, bfolderOver != null ? bfolderOver : bpath[1]);
  }
  if (t < 0 || tr(t).type !== 3) return say("LET " + q.name + " GO ON AN AUDIO TRACK'S CLIP, OR IN MY SAMPLES IN THE BROWSER.");
  const row = !arrange && mouse.y < TABY ? Math.floor((mouse.y - SY - HEAD) / ROW) + rowTop : -1, c = row >= 0 && row < MAXROW ? row : t === sel.t ? sel.c : 0, at = audioPlace(t, c), nm = names[t] || "TRACK " + (t + 1);
  if (at < 0) return say(nm + " HOLDS SIXTEEN SOUNDS, WHICH IS ALL IT CAN. EMPTY A CLIP FIRST.");
  if (engine && !/^(page|proj|builtin):/.test(q.path)) {  // a file on the engine's own computer: the clip points at it where it is
    send("w_padfile", t, at, q.path); send("w_audioclip", t, c, 0, at, 0); select(t, c); pendingFit = { t, c, until: now + 2000 };
    return say(q.name + " IS IN CLIP " + (c + 1) + " OF " + nm + ".");
  }
  const wav = await soundWav(q);
  if (!wav) return say("COULD NOT GET " + q.name + " OUT OF ITS SAMPLER.");
  try {
    const buf = await decodeSound(wav.buffer.slice(wav.byteOffset, wav.byteOffset + wav.byteLength)), steps = fitSteps(buf.n / 44100);
    userSamples.set(t + ":" + at, { t, slot: at, name: q.name, data: buf.data.slice(), ch: buf.ch });
    keepSamples(); dirty = true;
    send("w_sample", t, at, buf.data, q.name, buf.ch); send("w_audioclip", t, c, 0, at, 0); send("w_cliplen", t, c, steps); select(t, c);
    say(q.name + " IS IN CLIP " + (c + 1) + " OF " + nm + ": " + (buf.n / 44100).toFixed(2) + " SECONDS.");
  } catch { say("COULD NOT READ " + q.name + "."); }
}
// ---- your own samples on the engine's host, written to: a sound kept as a file, a folder made, a name changed.
// The host does these (POST), only inside that library, and never writes over or takes away anything.
async function libPost(what, rel, body) {
  try { const r = await fetch(libBase + "/lib" + what + "/0/" + enc(rel), { method: "POST", body: new Blob([body || ""], { type: "text/plain" }), signal: AbortSignal.timeout(20000) }); return r.status; } catch { return 0; }
}
const libFresh = () => { for (const k of [...libCache.keys()]) if (k.startsWith("0:")) libCache.delete(k); };
const libWhy = (st) => (st === 409 ? "THERE IS ONE OF THAT NAME ALREADY." : st === 0 || st === 404 || st === 405 ? libWhere().toUpperCase() + " DID NOT ANSWER, OR ITS ENGINE IS AN OLDER ONE THAT CANNOT WRITE." : "THAT NAME CANNOT BE USED THERE.");
const fileName = (s) => String(s).replace(/[\/\\:*?"<>|]/g, " ").replace(/[^ -~]/g, "").replace(/\s+/g, " ").trim().replace(/^\.+|\.+$/g, "").slice(0, 60);
async function libSave(q, folder) {
  say("KEEPING " + q.name + " IN MY SAMPLES...");
  const wav = await soundWav(q), base = fileName(q.name) || "SOUND";
  if (!wav) return say("COULD NOT GET " + q.name + " OUT OF ITS SAMPLER" + (engine ? ": ONLY A WAV FILE CAN BE COPIED FROM THERE." : "."));
  for (let n = 1; n <= 20; n++) {
    const file = base + (n > 1 ? " " + n : "") + ".wav", st = await libPost("put", (folder ? folder + "/" : "") + file, wav);
    if (st === 409) continue;
    if (st !== 200) return say("COULD NOT KEEP " + q.name + ": " + libWhy(st));
    libFresh(); ui.bopen = true; bpath[1] = folder; bsel = bseek = "sample" + file.replace(/\.wav$/, "").toUpperCase();
    return say("KEPT AS " + file.toUpperCase() + " IN MY SAMPLES" + (folder ? ", IN " + folder.toUpperCase() : "") + ". THE SAMPLER STILL PLAYS ITS OWN COPY.");
  }
  say("COULD NOT KEEP " + q.name + ": TWENTY OF THAT NAME ARE THERE ALREADY.");
}
function libFolderAsk(folder) {
  rename(sel.t, ...spotAt(), { save: "lib", what: "NEW FOLDER", def: "New Folder", raw: true, max: 40, ask: async (name) => {
    name = fileName(name);
    if (!name) return say("A FOLDER NEEDS A NAME.");
    const st = await libPost("mk", (folder ? folder + "/" : "") + name);
    if (st !== 200) return say("COULD NOT MAKE THE FOLDER " + name.toUpperCase() + ": " + libWhy(st));
    libFresh(); say("MADE THE FOLDER " + name.toUpperCase() + " IN MY SAMPLES" + (folder ? ", IN " + folder.toUpperCase() : "") + ".");
  } });
}
function libRenameAsk(rel, isFolder) {
  const cut = rel.lastIndexOf("/"), old = rel.slice(cut + 1), ext = isFolder ? "" : (old.match(/\.[^.]+$/) || [""])[0], stem = old.slice(0, old.length - ext.length);
  rename(sel.t, ...spotAt(), { save: "lib", what: isFolder ? "FOLDER" : "SAMPLE", def: stem, raw: true, max: 40, ask: async (name) => {
    name = fileName(name);
    if (!name || name === stem) return;
    const st = await libPost("mv", rel, name + ext);
    if (st !== 200) return say("COULD NOT RENAME " + stem.toUpperCase() + ": " + libWhy(st));
    libFresh();
    if (!isFolder) { const from = "lib:0:" + rel, to = "lib:0:" + rel.slice(0, cut + 1) + name + ext, M = marks(); if (M[from]) { M[to] = M[from]; delete M[from]; keepLibrary(); } bsel = bseek = "sample" + name.toUpperCase(); }
    say((isFolder ? "THE FOLDER " : "") + stem.toUpperCase() + " IS NOW " + name.toUpperCase() + ". A PROJECT THAT PLAYED IT UNDER ITS OLD NAME WILL NOT FIND IT.");
  } });
}
function libMenu(rel, isFolder, label) {                  // a right-click in your own samples: on a folder, on a sample (after its own list), or on the list itself
  const here = bpath[1];
  return [...(rel ? [{ label: "RENAME...", tip: "Give " + label + " another name where it lies. A project that plays it under its old name will not find it afterwards", pick: () => setTimeout(() => libRenameAsk(rel, isFolder), 0) }] : []),
    { label: "NEW FOLDER HERE...", tip: "Make a folder in " + (here ? here.toUpperCase() : "MY SAMPLES") + ", the folder shown", pick: () => setTimeout(() => libFolderAsk(here), 0) }];
}
function drawSmpFx(M, x, y) {
  const c = PAL[sel.t], kind = Math.max(0, Math.min(SFX.length - 1, val(M(20)))), K = SFX[kind], a = M(21).v, b = M(22).v, w = 82, py = y + 30, ph = 62, TAU = 2 * Math.PI, ox = OX;
  section(x, y, w, "FX", ACC.dev);
  const over = button(x, y + 12, w, 13, K[0], kind > 0, { tip: (kind ? K[3] : "The sampler's own effect: none chosen") + ". Click to choose" + (lockStep >= 0 ? ": with step " + (lockStep + 1) + " chosen, the kind is locked on that step" : " another. A step can lock which effect its note has"),
    click: () => openMenu(x + ox, y + 26, "FX", SFX.map((q, i) => ({ label: q[0], on: i === kind, tip: q[3], pick: () => { setPar(2, M(20), i / (SFX.length - 1)); say("FX " + q[0] + (lockStep >= 0 ? " ON STEP " + (lockStep + 1) + "." : ".")); } }))) }, c);
  if (M(20).lock === 2) rect(x + w - 6, y + 14, 4, 4, over ? INK : PAPER);      // locked on the chosen step
  fillr(x, py, w, ph, WELL);
  const noise = (u) => { const s = Math.sin(u * 9173.13) * 43758.5453; return (s - Math.floor(s)) * 2 - 1; };
  const pic = [(u) => 0,
    (u) => Math.sin(TAU * 9 * u) * Math.exp(-u * 7 / (1 + a * a * 7)),
    (u) => { const L = 0.06 + b * 0.3, q = a * 0.6 + (u % L); return Math.sin(TAU * 7 * q) * (0.25 + q * 0.9); },
    (u) => { const t2 = 0.03 + b * 0.5; return Math.sin(TAU * (5 * u + (a * 2 - 1) * 9 * t2 * (1 - Math.exp(-u / t2)))) * 0.85; },
    (u) => Math.sin(TAU * 9 * u) * (0.3 + a * 0.7 * Math.exp(-u / (0.02 + b * 0.3))),
    (u) => { const n = 64 - a * 56, lv = 1 + (1 - b) * 7; return Math.round(Math.sin(TAU * 3 * Math.floor(u * n) / n) * lv) / lv * 0.85; },
    (u) => Math.sin(TAU * (5 * u + a * 1.2 * Math.sin(TAU * u * (2 + b * 12)))) * 0.85,
    (u) => Math.sin(TAU * 5 * u) * (1 - a + a * Math.sin(TAU * u * (3 + b * 22))) * 0.85,
    (u) => 0.35 * Math.sin(TAU * 12 * u) + a * 0.6 * Math.sin(TAU * u * (1 + b * 3)),
    (u) => 0.45 * Math.sin(TAU * 6 * u) + a * 0.5 * noise(Math.floor(u * (16 + b * 66)))][kind];
  if (kind) curve(x + 2, py + 4, w - 4, ph - 8, pic, c); else rect(x + 2, py + (ph >> 1), w - 4, 1, GREY);
  hit(x, py, w, ph, { tip: kind ? K[3] : "No effect is chosen. Click the name over this picture to choose one" });
  const idle = kind ? "" : "no effect is chosen";
  knobCell(2, M(21), x, y + 98, K[1], 40, idle, 13, kind ? K[0] + " " + K[1] : ""); knobCell(2, M(22), x + 42, y + 98, K[2], 40, idle, 13, kind ? K[0] + " " + K[2] : "");
}
function drawSampler(x, y) {
  const M = (i) => par.get(i), c = PAL[sel.t], CW = 58, wx = x + CW + 6, w = 362 - CW - 6, h = 44, py = y + 12, wv = S.wave, ax = wx + OX, LC = ACC.clip;
  if (!M(18)) return;
  const key = sel.t + ":" + (tr(sel.t).type === 2 ? curSlot(sel.t) : 0);
  if (wz.key !== key) { wz.key = key; waveWin(0, 1); }  // another sound: the whole of it
  const classic = val(M(8)) === 1, loopOn = val(M(12)) === 1, loop = classic && loopOn, rev = val(M(9)) === 1, filt = val(M(15));
  // the column at the left: how it plays, and under that which way, and whether it goes round
  text(x, y, "MODE", ACC.dev);
  [["1-SHOT", "1-Shot: the sound plays out once, whatever the hand does. Its own knobs are a fade in and a fade out"], ["CLASSIC", "Classic: the sound lasts while the note is held. Its own knobs are an envelope: attack, decay, sustain, release. It can loop"]]
    .forEach(([wd, tip], i) => button(x, y + 12 + i * 15, CW, 13, wd, val(M(8)) === i, { tip: tip + (val(M(8)) === i ? ". Chosen" : ". Click to choose it"), click: () => setPar(2, M(8), i) }, c));
  button(x, y + 46, CW, 13, "REVERSE", rev, { tip: rev ? "It plays backwards, from its end to its start. Click for forwards" : "Reverse: play the sound backwards, from its end to its start", click: () => setPar(2, M(9), rev ? 0 : 1) }, c);
  button(x, y + 61, CW, 13, "LOOP", loopOn, { tip: classic ? (loopOn ? "The loop is on: while a note is held the sound goes round between the loop's two ends, which stand over the picture. Click to switch it off"
    : "Loop: while a note is held, the sound goes round between two places you set. Click to switch it on") : "Loop is for CLASSIC, where the sound lasts as long as the note is held. In 1-SHOT the sound plays out once" + (loopOn ? ": it is switched on, and waits" : ""),
    click: () => setPar(2, M(12), loopOn ? 0 : 1) }, classic ? LC : GREY);
  if (M(19)) { const snap = val(M(19)) === 1; button(x, y + 76, CW, 13, "SNAP", snap, { tip: snap ? "Snap is on: the start, the end and the loop's ends are each played from the nearest place where the sound comes up through nothing, so none of them clicks. Click to switch it off"
    : "Snap: play the start, the end and the loop's ends from the nearest place where the sound crosses nothing (within 23 milliseconds), so that none of them clicks. Click to switch it on", click: () => setPar(2, M(19), snap ? 0 : 1) }, c); }
  const more = !!M(30), ctl = more && smpTab === 1;      // (an engine from before the effect has neither the second face nor the effect's box)
  section(wx, y, w, more ? "" : "SAMPLE", ACC.dev, 78);
  if (more) {
    [["SAMPLE", "The sound itself: its start, its end and its loop"], ["CONTROLS", "The filter's shape, the LFO and the pitch envelope"]].forEach(([wd, tip], i) =>
      button(wx + i * 64, y - 1, 62, 11, wd, smpTab === i, { tip: tip + (smpTab === i ? ". Shown" : ". Click to show it"), click: () => { smpTab = i; say("SAMPLER " + wd + "."); } }, ACC.dev));
    drawSmpFx(M, x + 376, y);
    FG = ACC.dev;
  }
  const snd = curSound();
  if (snd) {                                            // the sound itself, by name: carried from here, and its list on a right-click
    const cx0 = wx + (more ? 132 : 50), nm = fitw(snd.name, w - (more ? 132 : 50) - 14), cw2 = tw(nm) + 14;
    const ov = hit(cx0, y - 1, cw2, 11, { tip: "The sound, " + snd.name + ". Drag it onto an audio track's clip to play it there, or into MY SAMPLES in the browser to keep it as a file in the folder shown. Right-click to find it in the browser, trim it to its start and end, or normalize it",
      cursor: "grab", drag: () => { carry = { label: snd.name, sound: snd }; }, end: () => { carry = null; }, drop: (t) => soundDrop(snd, t), menu: () => soundMenu(snd) });
    fillr(cx0, y - 1, cw2, 11, ov ? GREY : OFF); icon(cx0 + 2, y + 1, "bars", ov ? INK : c); text(cx0 + 12, y + 1, nm, ov ? INK : DIM);
  }
  if (ctl) drawSmpControls(M, wx, y, w);
  else {
  const zw = wz.b - wz.a, X = (v) => Math.round((v - wz.a) / zw * (w - 1)), near = (v) => v >= wz.a - 1e-6 && v <= wz.b + 1e-6;
  const st = M(0).v, en = Math.max(st, M(1).v), ls = st + M(13).v * (en - st), le = st + M(14).v * (en - st);
  for (let i = 0; i < w; i++) {
    const u = wz.a + i / (w - 1) * zw, bh = Math.max(1, Math.round(wv[4 + Math.min(127, Math.floor(i * 128 / w))] / 255 * (h - 2)));
    rect(wx + i, py + ((h - bh) >> 1), 1, bh, u >= st && u <= en ? FG : GREY);
  }
  if (zw < 0.999) {                                     // drawn in close: where the stretch shown lies in the whole sound, along the bottom
    rect(wx, py + h + 2, w, 1, GREY); rect(wx + Math.round(wz.a * (w - 1)), py + h + 1, Math.max(2, Math.round(zw * (w - 1))), 3, c);
  }
  if (near(st)) { rect(wx + X(st), py, 1, h, c); rect(wx + X(st), py + h - 4, 5, 4, c); }
  if (near(en)) { rect(wx + X(en), py, 1, h, c); rect(wx + X(en) - 4, py + h - 4, 5, 4, c); }
  if (loop) {                                           // the loop: a bar over the part that goes round, a flag at each of its ends
    const a2 = Math.max(0, X(ls)), b2 = Math.min(w - 1, X(le));
    if (b2 > a2) rect(wx + a2, py - 2, b2 - a2 + 1, 2, LC);
    if (near(ls)) { rect(wx + X(ls), py - 2, 1, h + 2, LC); rect(wx + X(ls), py - 2, 5, 5, LC); }
    if (near(le)) { rect(wx + X(le), py - 2, 1, h + 2, LC); rect(wx + X(le) - 4, py - 2, 5, 5, LC); }
  }
  const frames = wv[0] | wv[1] << 8 | wv[2] << 16 | wv[3] << 24, secs = frames / 44100 * (en - st) / Math.pow(2, (M(2).v * 48 - 24) / 12);
  if (!classic && secs > 0) {                           // played out: the slopes it comes in and goes out by, as far along as each lasts
    const ms = (p) => p.v < 0.001 ? 0 : Math.pow(4000, p.v) / 1000, fi = Math.min(1, ms(M(17)) / secs) * (en - st), fo = Math.min(en - st - fi, ms(M(18)) / secs * (en - st));      // they do not cross: the fade in comes first, the fade out has what is left
    const slope = (u0, u1, up) => { const x0 = Math.max(0, X(u0)), x1 = Math.min(w - 1, X(u1)); for (let k = x0; k <= x1; k++) { const f = x1 > x0 ? (k - X(u0)) / (X(u1) - X(u0)) : 1; rect(wx + k, py + Math.round((up ? 1 - f : f) * (h - 1)), 1, 1, INK); } };
    if (fi > 0) slope(rev ? en - fi : st, rev ? en : st + fi, !rev);
    if (fo > 0) slope(rev ? st : en - fo, rev ? st + fo : en, rev);
  }
  const at = S.live ? S.live[0] : -1;                  // where its newest note is reading the sound, as the engine says: in every mode, round the loop, backwards
  if (at >= 0 && near(at)) rect(wx + X(at), py, 1, h, INK);
  // the picture itself: up and down for how close, sideways to move along
  hit(wx, py - 2, w, h + 2, { tip: "The sound, " + (zw < 0.999 ? "drawn in close: " + Math.round(zw * 100) + " percent of it shows" : "whole") + ". Drag up to look closer and down to draw back; drag sideways to move along it. Double-click for the whole of it again. The lit part is what plays. Right-click to find the sound in the browser, trim it or normalize it",
    cursor: "move", start: (p0) => ({ a: wz.a, wd: wz.b - wz.a, u: Math.max(0, Math.min(1, (p0.x - ax) / w)) }),
    drag: (d, s0) => { const wd = Math.max(0.002, Math.min(1, s0.wd * Math.exp(d.dy * 0.02))), a0 = s0.a + s0.u * s0.wd - s0.u * wd - d.dx / w * wd; waveWin(a0, a0 + wd); },
    dbl: () => waveWin(0, 1), ...(snd ? { menu: () => soundMenu(snd) } : {}) });
  // its two ends, and the loop's: each dragged where it stands (with a step chosen for locks, the lock is that step's)
  const lockTip = (p) => lockStep >= 0 ? (p.lock === 2 ? ". Locked on step " : ". Drag to lock it on step ") + (lockStep + 1) : ". Drag it";
  // (while a source is being mapped the drag gives the point to the source, as far as it is dragged; one a macro holds is the macro's)
  const grab1 = (v, y0, hh, tip, get, put, p, nm, k = 1) => {
    if (!near(v)) return;
    const cl = claimed(2, p, wx + X(v) - 3, y0, 7, hh, nm, (d) => d.dx / (w - 1) * zw * k);
    if (!cl) hit(wx + X(v) - 3, y0, 7, hh, { tip, cursor: "ew-resize", start: get, drag: (d, v0) => put(v0 + d.dx / (w - 1) * zw) });
  };
  const reach = (p, y0, at) => { const bd = bandOf(2, p); if (!bd) return; const a = Math.max(0, Math.min(w - 1, X(at(clamp(bd.lo))))), b = Math.max(0, Math.min(w - 1, X(at(clamp(bd.hi))))); rect(wx + a, y0, b - a + 1, 2, bd.c); };
  reach(M(0), py + h - 2, (u) => u); reach(M(1), py + h - 2, (u) => u);      // how far a source moves a point: a line along the picture's foot, the loop's along its head
  if (loop) { reach(M(13), py - 5, (u) => st + u * (en - st)); reach(M(14), py - 5, (u) => st + u * (en - st)); }
  grab1(st, py + 12, h - 12, "Start " + M(0).text + ": where in the sound it begins" + lockTip(M(0)), () => M(0).v, (v) => setPar(2, M(0), Math.min(v, M(1).v - 0.002)), M(0), "START");
  grab1(en, py + 12, h - 12, "End " + M(1).text + ": where in the sound it stops" + lockTip(M(1)), () => M(1).v, (v) => setPar(2, M(1), Math.max(v, M(0).v + 0.002)), M(1), "END");
  if (loop && en - st > 0.001) {
    grab1(ls, py - 2, 14, "Loop start " + M(13).text + ", a place between the start and the end" + lockTip(M(13)), () => st + M(13).v * (en - st), (v) => setPar(2, M(13), Math.min((v - st) / (en - st), M(14).v - 0.005)), M(13), "LOOP START", 1 / (en - st));
    grab1(le, py - 2, 14, "Loop end " + M(14).text + ", a place between the start and the end" + lockTip(M(14)), () => st + M(14).v * (en - st), (v) => setPar(2, M(14), Math.max((v - st) / (en - st), M(13).v + 0.005)), M(14), "LOOP END", 1 / (en - st));
  }
  // .. and each as a number under the picture, in its marker's colour: dragged up and down (docs/M0-AUDIT.md 74)
  const num = (i, p, label, col, tip, put) => {
    const fx = wx + i * 76, cl = claimed(2, p, fx, y + 61, 70, 17, label), hb = heldBy(2, p), bd = bandOf(2, p), vt = bd && bd.mine ? bd.words : p.text;
    const over = cl ? cl.over : hit(fx, y + 61, 70, 17, { tip: tip + lockTip(p).replace("Drag it", "Drag up or down"), cursor: "ns-resize", start: () => p.v, drag: (d, v0) => put(v0 - d.dy / 300) });
    text(fx, y + 61, label, bd && bd.mine ? bd.c : over ? INK : DIM); text(fx, y + 70, vt, hb >= 0 ? MACC : bd && bd.mine ? bd.c : p.lock === 2 ? INK : col);
    if (hb >= 0) text(fx + tw(vt) + 4, y + 70, String(hb + 1), MACC);       // a macro's: its colour and its number
    if (bd) rect(fx, y + 78, tw(vt), 1, bd.c);          // something moves it: a line of that source's colour
    else if (over) rect(fx, y + 78, tw(p.text), 1, INK);
  };
  num(0, M(0), "START", c, "Start " + M(0).text + ": where in the sound it begins", (v) => setPar(2, M(0), Math.min(v, M(1).v - 0.002)));
  num(1, M(1), "END", c, "End " + M(1).text + ": where in the sound it stops", (v) => setPar(2, M(1), Math.max(v, M(0).v + 0.002)));
  num(2, M(13), "LOOP START", loop ? LC : GREY, "Loop start " + M(13).text + ", a place between the start and the end" + (loop ? "" : ". The loop is off"), (v) => setPar(2, M(13), Math.min(v, M(14).v - 0.005)));
  num(3, M(14), "LOOP END", loop ? LC : GREY, "Loop end " + M(14).text + ", a place between the start and the end" + (loop ? "" : ". The loop is off"), (v) => setPar(2, M(14), Math.max(v, M(13).v + 0.005)));
  }
  text(wx, y + 85, "FILTER", filt ? INK : DIM);
  choice(wx + 40, y + 83, 124, 2, M(15), ["OFF", "LOW", "HIGH", "BAND"]);
  // the knobs: the tuning, then the mode's own, then the filter's (grey while there is none), then where and how loud
  const noF = filt ? "" : "the filter is off";
  knobCell(2, M(2), x, y + 98, "TUNE");
  if (classic) [[3, "ATTACK"], [4, "DECAY"], [10, "SUS"], [11, "REL"]].forEach(([id, l], i) => knobCell(2, M(id), x + 40 + i * 40, y + 98, l));
  else [[17, "FADE IN"], [18, "FADE OUT"]].forEach(([id, l], i) => knobCell(2, M(id), x + 42 + i * 54, y + 98, l, 52));
  [[5, "CUTOFF", noF], [16, "RES", noF], [6, "PAN", ""], [7, "LEVEL", ""]].forEach(([id, l, idle], i) => knobCell(2, M(id), x + 200 + i * 40, y + 98, l, 38, idle));
}

// ---- a device with no picture of its own yet
// The engine can hold a kind of device this page has never heard of: the catalog names it and lists its values, and
// this panel is made from that list, a knob each. It is a stand-in, and says so, until a picture of the device is drawn.
const plainW = (m) => Math.max(2, Math.ceil(m.size / 3)) * GW + 8;
function drawPlain(x, y, dv, m) {
  const list = [...m.values()], cols = Math.max(2, Math.ceil(list.length / 3));
  list.forEach((p, i) => knobCell(dv, p, x + (i % cols) * GW, y + Math.floor(i / cols) * 38, p.label, GW));
  text(x, y + Math.ceil(list.length / cols) * 38 + 2, "PLAIN PANEL", DIM);
  hit(x, y + Math.ceil(list.length / cols) * 38, cols * GW, 10, { tip: "This device has no picture of its own yet. Its values are these knobs: drag one up or down" });
}
// A kit pad's routing (docs/M0-AUDIT.md 16). The picture is the track's chain of effects, left to right, with a
// node before each effect and one past the last: the pad's sound comes in at the bright node and passes what lies to
// the right of it. Under it, the pad's choke group, and what the pad sends to the returns by itself.
function drawPadStrip(x, y, dv, m) {
  const P = (i) => m.get(i), c = PAL[sel.t], t = sel.t;
  if (!P(3)) return;
  const fxn = [4, 5, 10, 11].map((d) => devAt(t, d)).filter(Boolean).map((d) => (CAT.byType.get(d.type) || { name: "?" }).name), n = fxn.length;
  const entry = Math.min(val(P(1)), n), setTo = (p, k) => setPar(dv, p, (k - p.min) / (p.max - p.min)), gw = Math.min(38, Math.floor(132 / (n + 0.6)));
  text(x, y, "ENTERS THE EFFECTS", DIM);
  for (let e = 0; e <= n; e++) {
    const nx = x + e * gw, ny = y + 20, me = e === entry;
    const where = n === 0 ? "nothing: the track has no effects, so the pad goes straight to the mix" : e === n ? "past " + fxn[n - 1] + ": it passes no effect and stays dry, whatever is added later" : "before " + fxn[e];
    const over = hit(nx - 5, ny - 10, Math.min(gw - 2, 20), 22, { tip: "Pad " + (curPad() + 1) + " enters " + where + (me ? ". It does now" : ". Click to send it in here"), click: () => { setTo(P(1), e === n ? P(1).max : e); say("PAD " + (curPad() + 1) + " NOW ENTERS " + where.toUpperCase().split(":")[0] + "."); } });
    if (e < n) { rect(nx + 7, ny + 3, gw - 7, 1, e >= entry ? c : GREY); text(nx + 9, ny - 8, fitw(fxn[e], gw - 9), e >= entry ? INK : GREY); }
    else { rect(nx + 7, ny + 3, 8, 1, c); tri(nx + 15, ny + 1, c); text(nx + 21, ny, "MIX", INK); }
    if (me) fillr(nx, ny, 7, 7, c); else box(nx, ny, 7, 7, over ? c : GREY);
  }
  text(x, y + 32, n === 0 ? "NO EFFECTS YET" : entry === n ? "DRY: PAST THEM ALL" : "BEFORE " + fxn[entry], c);
  text(x, y + 48, "CHOKE", DIM);
  for (let g = 0; g <= 8; g++)
    button(x + g * 13, y + 57, 12, 11, g ? String(g) : "-", val(P(0)) === g, { tip: g ? "Choke group " + g + (val(P(0)) === g ? ": this pad is in it" : "") + ". When a pad of a group sounds, the group's other pads fall silent" : "No choke group: nothing silences this pad",
      click: () => { setTo(P(0), g); say(g ? "PAD " + (curPad() + 1) + " IS IN CHOKE GROUP " + g + "." : "PAD " + (curPad() + 1) + " IS IN NO CHOKE GROUP."); } }, c);
  [2, 3].forEach((id, i) => knobCell(dv, P(id), x + i * 40, y + 76, sendName(P(id).label), 40));
  if (P(4)) knobCell(dv, P(4), x + 84, y + 76, "FX SEND", 46, n === 0 ? "the track has no effects" : entry === n ? "the pad goes past the effects" : "");      // how much of it goes into the effects where it enters; the rest goes past them
}
// The panel registry: a device's picture and width, by the name its type gives in the catalog ("panel"). A type with
// none, or with one this page does not have, gets the plain panel.
const ECF = ["ecdelay", "ecverb", "eclofi", "eccomp", "ecdestroy", "ececho", "ecbhole", "ecchorus", "ecflanger", "ecphaser", "ecdjeq", "ecduck", "ectape", "eccass", "ecmotion", "ecrings", "eclimit"];
const ECF_LAB = [["TIME", "FDBK", "TONE", "MIX"], ["SIZE", "DAMP", "MIX"], ["BITS", "RATE", "MIX"], ["THRSH", "RATIO", "ATK", "REL", "MAKE", "MIX"],
  ["CRUSH", "SRR", "WARB", "DRIVE", "FOLD", "SAT", "TONE", "LEVEL", "MIX"], ["TIME", "OFFS", "FDBK", "MODE", "TONE", "WOBL", "MIX"],
  ["SIZE", "GRAV", "MOD", "LOW", "HIGH", "PRE", "MIX"], ["RATE", "DEPTH", "WIDTH", "TONE", "MIX"], ["RATE", "DEPTH", "FDBK", "TONE", "MIX"],
  ["RATE", "DEPTH", "CNTR", "STAGE", "FDBK", "MIX"], ["LOW", "MID", "HIGH", "X LOW", "X HI", "MIX"], ["AMT", "SENS", "ATK", "REL", "MIX"],
  ["TIME", "FDBK", "WOW", "FLUT", "SAT", "TONE", "MIX"], ["WOW", "FLUT", "NOISE", "CRKL", "DROP", "TONE", "MIX"], ["WIDTH", "RATE", "TREM", "PAN", "SHAPE", "MIX"],
  ["MODE", "FREQ", "FINE", "FDBK", "TONE", "MIX"], ["GAIN", "CEIL", "REL", "MIX"]];
const ECF_BEATS = [0.125, 1 / 6, 0.25, 1 / 3, 0.375, 0.5, 2 / 3, 0.75, 1, 4 / 3, 1.5, 2, 3, 4, 8, 16];
const ECF_WORD = { 0: [0], 5: [0, 3], 9: [3], 12: [0], 14: [1, 4], 15: [0] };      // which of a machine's values are words: those get a wider place
const ecfCell = (k, i) => (ECF_WORD[k] || []).includes(i) ? 46 : 34, ecfW = (k) => Math.max(150, ECF_LAB[k].reduce((w, _, i) => w + ecfCell(k, i), 0));
// ---- QUARTET (docs/DEVICES-PLAN.md 5.2)
// ---- QUARTET, four oscillators, paraphonic, semi-modular (docs/DEVICES-PLAN.md 5.2). Its front: the four waves, the
// mixer, the two filters' curves with the space between them, the two envelopes, LFO 1 and 2, the delay, and PATCH,
// the cables in use. FLIP turns it to its back: the ten sections with their points, as the instrument is patched,
// and the cables hanging between them. Ids are core/quartet.h's QT_*: a cable k is QC + 3k (from), + 1 (to), + 2 (depth).
const QC = 50, QNC = 16, QO_N = 24, QI_N = 45;
const QCOL = ["#f07a28", "#2cc6d2", "#f2d22e", "#4bd26b", "#ef5fa7", "#9b7cf2", "#eae6d4", "#ef4b3f"];      // a cable's colour, by its number
// the back, section by section: its name, columns, and its points [label, out?, point id, column, row]
const QSEC = [
  ["KEYS", 2, [["PITCH", 1, 1, 0, 0], ["GATE", 1, 2, 1, 0], ["VEL", 1, 3, 0, 1], ["PRESS", 1, 4, 1, 1]]],
  ["LFO 1", 3, [["RATE", 0, 1, 0, 0], ["SYNC", 0, 2, 1, 0], ["WAVE", 1, 5, 0, 1], ["S&H", 1, 6, 1, 1], ["NOISE", 1, 7, 2, 1]]],
  ["OSCILLATORS", 4, [0, 1, 2, 3].flatMap((k) => [["PITCH", 0, 3 + 3 * k, k, 0], ["FM", 0, 4 + 3 * k, k, 1], ["PWM", 0, 5 + 3 * k, k, 2], ["OSC " + (k + 1), 1, 8 + k, k, 3]])],
  ["MIXER", 3, [["1", 0, 15, 0, 0], ["2", 0, 16, 1, 0], ["3", 0, 17, 2, 0], ["4", 0, 18, 0, 1], ["NOISE", 0, 19, 1, 1], ["OUT", 1, 12, 2, 2]]],
  ["FILTERS", 3, [["IN 1", 0, 20, 0, 0], ["IN 2", 0, 21, 1, 0], ["AMT", 0, 24, 2, 0], ["CUT 1", 0, 22, 0, 1], ["CUT 2", 0, 23, 1, 1], ["OUT 1", 1, 13, 0, 2], ["OUT 2", 1, 14, 1, 2]]],
  ["ENVELOPES", 2, [["F TRG", 0, 25, 0, 0], ["A TRG", 0, 26, 1, 0], ["F ENV", 1, 15, 0, 1], ["A ENV", 1, 17, 1, 1], ["F END", 1, 16, 0, 2], ["A END", 1, 18, 1, 2]]],
  ["OUTPUT", 2, [["IN 1", 0, 27, 0, 0], ["IN 2", 0, 28, 1, 0], ["CV 1", 0, 29, 0, 1], ["CV 2", 0, 30, 1, 1]]],
  ["DELAY", 4, [["IN 1", 0, 31, 0, 0], ["IN 2", 0, 32, 1, 0], ["TIME1", 0, 33, 2, 0], ["TIME2", 0, 34, 3, 0], ["FB 1", 0, 35, 0, 1], ["FB 2", 0, 36, 1, 1], ["MIX", 0, 37, 2, 1]]],
  ["ATTEN", 3, [0, 1, 2].flatMap((k) => [["IN", 0, 38 + 2 * k, k, 0], ["CV", 0, 39 + 2 * k, k, 1], ["OUT " + (k + 1), 1, 19 + k, k, 2]])],
  ["LFO 2", 2, [["RATE", 0, 44, 0, 0], ["TRI", 1, 22, 0, 1], ["SQR", 1, 23, 1, 1]]],
];
const QCELL = 30, QROW = 26, QGAP = 6;
// what is joined inside with nothing plugged in (5.2): the keys into oscillator 1, each oscillator and the noise into its
// mixer channel, the mixer into filter 1, the filters into the amplifiers, the gate into both envelopes, the amp
// envelope into both amplifiers' CV. [output, input]
const QJOIN = [[1, 3], [8, 15], [9, 16], [10, 17], [11, 18], [7, 19], [12, 20], [2, 25], [2, 26], [17, 30]];
// what is joined inside as FILT MODE and SPLIT have it: SERIES filter 1 into filter 2 and filter 2 into both amplifiers,
// PARALLEL the mixer into both filters and both into both amplifiers, STEREO the mixer into both and each into its own;
// SPLIT the filter envelope on amplifier 1's CV, else the amp envelope
const qtJoins = (fmode, split) => QJOIN.concat(fmode === 0 ? [[13, 21], [14, 27], [14, 28]] : fmode === 1 ? [[12, 21], [13, 27], [14, 27], [13, 28], [14, 28]] : [[12, 21], [13, 27], [14, 28]], [[split ? 15 : 17, 29]]);
const qtDiv = (v) => ["1/32", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1 BAR"][v > 0 ? (v < 1 ? Math.floor(v * 7.99) : 7) : 0];      // TIME with SYNC, as core/quartet.c qt_div_name (review D5)
const qtFlip = new Set();                               // the tracks whose QUARTET shows its back
let qtWire = null;                                       // a cable being drawn: { out?, id, x, y, k (the cable picked up, or -1) }
function qtCables() {                                    // the cables in use: { k, src, dst, depth }
  const P = (i) => par.get(i), out = [];
  for (let k = 0; k < QNC; k++) {
    const s = P(QC + 3 * k), d = P(QC + 3 * k + 1), a = P(QC + 3 * k + 2);
    if (s && d && val(s) > 0 && val(d) > 0) out.push({ k, src: val(s), dst: val(d), depth: a.v * 2 - 1, p: a });
  }
  return out;
}
const qtWords = (id) => { const y = CAT && CAT.byType.get(30), q = y && y.params.find((r) => r.id === id); return (q && q.choices) || []; };     // a point's names, from the catalogue
const qtOutName = (i) => qtWords(QC)[i] || String(i), qtInName = (i) => qtWords(QC + 1)[i] || String(i);
function qtSetCable(k, src, dst, depth) {                // a cable's three values (src 0: none)
  const P = (i) => par.get(i);
  setPar(2, P(QC + 3 * k), src / (QO_N - 1));
  setPar(2, P(QC + 3 * k + 1), dst / (QI_N - 1));
  if (depth !== undefined) setPar(2, P(QC + 3 * k + 2), (depth + 1) / 2);
}
function qtWave(x, y, w, h, wave, oct, c) {              // one oscillator's wave, an octave higher drawn as more turns
  const turns = Math.pow(2, oct - 2) * 2;
  plot(x, y, w, h, (u) => { const t = fr(u * turns); return (wave === 0 ? 4 * Math.abs(t - 0.5) - 1 : wave === 1 ? 1 - 2 * t : t < (wave === 3 ? 0.12 : 0.5) ? 1 : -1) * 0.8; }, c);
}
function drawQuartet(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t], L = S.live, t = sel.t;
  if (!P(QC + 3 * QNC - 1)) return;
  const flip = (fx) => button(fx, y - 1, 34, 11, qtFlip.has(t) ? "FRONT" : "FLIP", false, { tip: qtFlip.has(t) ? "Back to the front: its knobs and pictures" : "Turn it over: its patch side, the points for cables", click: () => { qtFlip.has(t) ? qtFlip.delete(t) : qtFlip.add(t); say(qtFlip.has(t) ? "QUARTET'S PATCH SIDE: DRAG FROM A FILLED NAME TO A POINT FOR A CABLE." : "QUARTET'S FRONT."); } }, c);
  if (qtFlip.has(t)) { drawQuartetBack(x, y, 860, false); flip(x + 870); return; }
  // the oscillators: a column each, its wave, its octave and (2 to 4) fine tune and SYNC
  section(x, y, 168, "OSC", ACC.dev);
  for (let k = 0; k < 4; k++) {
    const cx = x + k * 42, w = P(k), o = P(4 + k), wv = val(w);
    qtWave(cx, y + 11, 38, 16, wv, val(o), FG);
    const nm = ["TRI", "SAW", "SQR", "NAR"][wv];
    button(cx, y + 30, 38, 11, nm, false, { tip: "Oscillator " + (k + 1) + "'s wave: " + w.text + ". Click for the next", click: () => setPar(2, w, ((wv + 1) % 4) / 3) }, c);
    knobCell(2, o, cx, y + 44, "OCT", 40);
    if (k) { knobCell(2, P(7 + k), cx, y + 78, "FINE", 40); button(cx, y + 112, 38, 11, "SYNC", !!val(P(10 + k)), { tip: "Sync: oscillator " + (k + 1) + " starts again with " + k + "'s every turn", click: () => setPar(2, P(10 + k), val(P(10 + k)) ? 0 : 1) }, c); }
    else { knobCell(2, P(45), cx, y + 78, "GLIDE", 40); }
  }
  x += 176;
  section(x, y, 100, "MIXER", ACC.mix);
  [14, 15, 16, 17, 18].forEach((id, i) => knobCell(2, P(id), x + (i % 3) * 33, y + 14 + Math.floor(i / 3) * 40, i < 4 ? "OSC " + (i + 1) : "NOISE", 33));
  choice(x, y + 98, 100, 2, P(44), ["MONO", "DUO", "PARA"]);
  knobCell(2, P(46), x + 66, y + 54, "LEVEL", 34);
  x += 108;
  section(x, y, 150, "FILTERS", ACC.fx);
  {   // the two curves: filter 2 SPACING from filter 1, drawn as the mode joins them
    const cut = P(19), res = P(20), sp = (P(21).v * 2 - 1) * 3 / 10, mode = val(P(22));
    area(x, y + 12, 150, 40, (u) => mode === 0 ? Math.min(resp(u, cut.v, res.v, 0), resp(u, cut.v + sp, res.v, 0)) : resp(u, cut.v, res.v, 0), FG);
    plot(x, y + 12, 150, 40, (u) => resp(u, cut.v + sp, res.v, 0) * 2 - 1, fade(FG, 0.6));
    pad2(x, y + 12, 150, 40, 2, cut, res, "Filters. Drag across for the cutoff " + cut.text + ", up and down for the resonance " + res.text);
    choice(x, y + 56, 150, 2, P(22), ["SERIES", "PARALLEL", "STEREO"]);
    [[21, "SPACING"], [23, "ENV AMT"], [24, "KEY"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * 50, y + 72, l, 50));
    text(x, y + 112, cut.text + "  RES " + res.text, DIM);
  }
  x += 158;
  section(x, y, 124, "ENVELOPES", ACC.clip);
  {
    const f = [25, 26, 27, 28].map(P), a = [29, 30, 31, 32].map(P);
    text(x, y + 11, "FILTER", DIM);
    envPic(x, y + 19, 124, 34, f[0].v, f[1].v, f[2].v, f[3].v, L ? [L[1], L[2]] : null, 2, f);
    text(x, y + 58, "AMP", DIM);
    envPic(x, y + 66, 124, 34, a[0].v, a[1].v, a[2].v, a[3].v, L ? [L[3], L[4]] : null, 2, a);
    button(x, y + 107, 50, 11, "SPLIT", !!val(P(33)), { tip: "Split: the filter envelope on amplifier 1, the amp envelope on 2", click: () => setPar(2, P(33), val(P(33)) ? 0 : 1) }, c);
  }
  x += 132;
  section(x, y, 90, "LFO", ACC.ok);
  {
    const hz = P(34), lw = val(P(35)), ph = fr(now / 1000 * (0.05 * Math.pow(2000, hz.v)));
    const lf = (u) => { const q = fr(u * 2); return lw === 0 ? 4 * Math.abs(q - 0.5) - 1 : lw === 1 ? (q < 0.5 ? 1 : -1) : lw === 2 ? 1 - 2 * q : 2 * q - 1; };
    plot(x, y + 12, 90, 18, (u) => lf(u) * 0.85);
    rect(x + Math.round(ph * 89) - 1, y + 12 + Math.round(17 * (0.5 - lf(ph) * 0.425)) - 1, 3, 3, c);
    choice(x, y + 33, 90, 2, P(35), ["TRI", "SQR", "SAW", "RMP"]);
    [[34, "RATE"], [36, "PITCH"], [37, "CUT"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * 30, y + 48, l, 30));
    knobCell(2, P(38), x + 26, y + 88, "LFO 2", 38);
  }
  x += 98;
  section(x, y, 100, "DELAY", "#9b7cf2");
  [[39, "TIME"], [40, "SPACING"], [41, "FEEDBK"], [42, "MIX"]].forEach(([id, l], i) => knobCell(2, id === 39 && val(P(43)) ? { ...P(39), text: qtDiv(P(39).v) } : P(id), x + (i % 2) * 50, y + 14 + Math.floor(i / 2) * 40, l, 50));
  button(x, y + 98, 100, 11, "SYNC", !!val(P(43)), { tip: "Sync: the time as a part of a beat, from a 32nd to a bar", click: () => setPar(2, P(43), val(P(43)) ? 0 : 1) }, c);
  x += 108;
  section(x, y, 112, "PATCH", "#ef5fa7");
  const cs = qtCables();
  if (!cs.length) {                                      // the state drawn; how to patch is the Info box's (no instruction on a device; review H)
    text(x, y + 14, "NO CABLES", DIM);
    hit(x, y + 10, 112, 100, { tip: "PATCH: no cables yet. Flip the panel to patch a cable from an output to an input" });
  }
  cs.slice(0, 9).forEach((q, i) => {
    const ry = y + 12 + i * 12, nm = fitw(qtOutName(q.src) + ">" + qtInName(q.dst), 84), dp = Math.round(q.depth * 100);
    rect(x, ry + 2, 3, 5, QCOL[q.k & 7]);
    const over = turn(2, q.p, x, ry, 112, 11, "Cable " + (q.k + 1) + ", " + qtOutName(q.src) + " to " + qtInName(q.dst) + ": its depth");
    text(x + 6, ry + 1, nm, over ? INK : DIM);
    text(x + 112 - tw((dp > 0 ? "+" : "") + dp), ry + 1, (dp > 0 ? "+" : "") + dp, INK);
  });
  if (cs.length > 9) text(x, y + 122, "+" + (cs.length - 9) + " MORE", DIM);
  flip(x + 78);
}
// The back: a section a module, its points in a grid, outputs on filled chips; the cables hanging between them. big:
// the large view's size
function drawQuartetBack(x0, y0, w, big, hmax = 0) {
  const P = (i) => par.get(i), c = PAL[sel.t], at = new Map(), ox = OX;        // where each point is: "o5" / "i12" -> [x, y]; ox: where the page has the panel now, for the drop
  // where each section goes: one row; or, in a large view narrower than one row needs, two (KEYS to MIXER, then the rest)
  const colsOf = (a, b) => QSEC.slice(a, b).reduce((n, s) => n + s[1], 0), gaps = (n) => QGAP * (n - 1);
  const two = big && w < colsOf(0, QSEC.length) * QCELL + gaps(QSEC.length);
  const k2 = !big ? 1 : two ? Math.max(1, Math.min(2.2, (w - gaps(6)) / (colsOf(4, 10) * QCELL))) : Math.max(1, Math.min(2.2, (w - gaps(QSEC.length)) / (28 * QCELL)));
  const rows = two ? 2 : 1, ky = !big ? 1 : Math.max(0.85, Math.min(k2, hmax > 0 ? ((hmax - 12 * (rows - 1)) / rows - 50) / (3 * QROW) : k2));      // (the rows' spacing by the height there is, the columns' by the width)
  const sh = big ? Math.round(Math.max(14 + 4 * QROW * ky + 4, 14 + 3 * QROW * ky + 36)) : 132, lay = [];      // (room for ATTEN's knobs under its points)
  { let x = x0, y = y0; QSEC.forEach(([, cols], si) => { if (two && si === 4) x = x0, y += sh + 12; const sw = Math.round(cols * QCELL * k2); lay.push([x, y, sw]); x += sw + QGAP; }); }
  QSEC.forEach(([name, cols, pts], si) => {
    const [x, y, sw] = lay[si];
    section(x, y, sw, name, si % 2 ? ACC.dev : ACC.mix, sh);
    pts.forEach(([lab, out, id, col, row]) => {
      const px = Math.round(x + col * QCELL * k2 + (QCELL * k2 - 7) / 2), py = Math.round(y + 14 + row * QROW * ky);
      at.set((out ? "o" : "i") + id, [px + 3, py + 3]);
    });
    if (name === "ATTEN") [0, 1, 2].forEach((k) => knobCell(2, P(47 + k), Math.round(x + k * QCELL * k2), Math.round(y + 14 + 3 * QROW * ky), String(k + 1), Math.round(QCELL * k2)));
  });
  const cs = qtCables(), bottom = lay[lay.length - 1][1] + sh;
  if (big) qtJoins(val(P(22)), val(P(33)) >= 1).forEach(([o, i]) => {                    // what is joined inside with nothing plugged in, dotted: gone where a cable takes its place
    const a = at.get("o" + o), b = at.get("i" + i);
    if (!a || !b || cs.some((q) => q.dst === i)) return;
    const n = Math.max(6, Math.round(Math.hypot(b[0] - a[0], b[1] - a[1]) / 4));
    for (let s = 0; s < n; s += 2) {
      const u0 = s / n, u1 = (s + 1) / n;
      line(a[0] + (b[0] - a[0]) * u0, a[1] + (b[1] - a[1]) * u0, a[0] + (b[0] - a[0]) * u1, a[1] + (b[1] - a[1]) * u1, fade(FG, 0.45));
    }
  });
  cs.forEach((q) => {                                    // the cables, behind the names: hanging, the further apart the lower
    const a = at.get("o" + q.src), b = at.get("i" + q.dst);
    if (!a || !b) return;
    const low = bottom - 6, sag = Math.max(4, Math.min(12 + Math.abs(b[0] - a[0]) * 0.18, low - (a[1] + b[1]) / 2)), col = fade(QCOL[q.k & 7], 0.35 + 0.65 * Math.abs(q.depth));      // (never below the panel)
    let px = a[0], py = a[1];
    for (let s = 1; s <= 24; s++) {
      const u = s / 24, nx = a[0] + (b[0] - a[0]) * u, ny = a[1] + (b[1] - a[1]) * u + sag * 4 * u * (1 - u);
      line(px, py, nx, ny, col); line(px, py + 1, nx, ny + 1, col);
      px = nx, py = ny;
    }
    const mx = (a[0] + b[0]) / 2, my = (a[1] + b[1]) / 2 + sag;       // its middle: dragged up and down for its depth
    grab(Math.round(mx), Math.round(my), 2, null, q.p, 40, 60, "Cable " + (q.k + 1) + ", " + qtOutName(q.src) + " to " + qtInName(q.dst) + ", " + Math.round(q.depth * 100) + "%. Drag up or down for its depth; drag an end off its point to pull it out");
  });
  QSEC.forEach(([name, cols, pts]) => {                   // the points, over the cables: an output's name on a filled chip
    pts.forEach(([lab, out, id]) => {
      const [cx, cy] = at.get((out ? "o" : "i") + id), lw = tw(lab), ly = cy + 6;
      const used = cs.some((q) => (out ? q.src : q.dst) === id), over = hit(cx - 6, cy - 6, 13, 18, {
        tip: (out ? "Output " : "Input ") + lab + " of " + name + ". Drag to " + (out ? "an input" : "an output") + " to make a cable" + (used && !out ? "; its cable is picked up: drop it on another input to move it, anywhere else to pull it out. A second cable into it is drawn from an output" : ""),
        start: () => { const was = out ? -1 : (cs.find((q) => q.dst === id) || { k: -1 }).k; qtWire = { out, id, x: cx, y: cy, k: was }; return 0; },
        drag: () => {},
        end: () => qtDrop(at, ox),
      });
      if (out) { fillr(cx - Math.max(8, (lw >> 1) + 2), ly, Math.max(16, lw + 4), 9, used ? c : GREY); text(cx - (lw >> 1), ly + 1, lab, PAPER); }
      else text(cx - (lw >> 1), ly + 1, lab, over ? INK : DIM);
      box(cx - 3, cy - 3, 7, 7, over ? c : INK); rect(cx - 1, cy - 1, 3, 3, used ? c : PAPER);
    });
  });
  if (qtWire && drag) line(qtWire.x, qtWire.y, mouse.x - OX, mouse.y, c);      // the cable being drawn follows the pointer
  return bottom;
}
// a cable let go: on a point of the other kind it is made (or moved there); anywhere else, one picked up is pulled out
function qtDrop(at, ox) {
  const w = qtWire;
  qtWire = null;
  if (!w) return;
  let best = null;
  for (const [key, [px, py]] of at) if (Math.abs(mouse.x - ox - px) <= 6 && Math.abs(mouse.y - py) <= 8) best = key;
  const cs = qtCables();
  if (w.k >= 0) {                                        // a cable picked up by its input end
    const q = cs.find((r) => r.k === w.k);
    if (best && best[0] === "i" && q) { qtSetCable(w.k, q.src, +best.slice(1)); say("CABLE " + (w.k + 1) + " MOVED TO " + qtInName(+best.slice(1)) + "."); }
    else if (best !== "i" + w.id) { qtSetCable(w.k, 0, 0); say("CABLE " + (w.k + 1) + " PULLED OUT."); }       // (dropped on an output too)
    return;
  }
  if (!best || (best[0] === "o") === w.out) return;
  const src = w.out ? w.id : +best.slice(1), dst = w.out ? +best.slice(1) : w.id;
  const P = (i) => par.get(i);
  let k = -1;
  for (let j = 0; j < QNC && k < 0; j++) if (val(P(QC + 3 * j)) === 0 || val(P(QC + 3 * j + 1)) === 0) k = j;
  if (k < 0) { say("ALL SIXTEEN CABLES ARE IN USE: PULL ONE OUT FIRST."); return; }
  qtSetCable(k, src, dst, 1);
  say("CABLE " + (k + 1) + ": " + qtOutName(src) + " TO " + qtInName(dst) + ".");
}
// QUARTET's large view: the patch side at a size to work on, what is joined inside dotted, the cables in use as a row of
// chips under it, each with its depth
function drawQuartetBig(x, top, Wd, h) {
  const P = (i) => par.get(i);
  if (!P(QC + 3 * QNC - 1)) return;
  const bottom = drawQuartetBack(x + 4, top + 6, Wd - 8, true, h - 44);
  let cx = x + 4, cy = bottom + 20;
  text(cx, cy - 12, "CABLES IN USE", DIM);
  const cs = qtCables();
  if (!cs.length) text(cx, cy, "NONE: DRAG FROM AN OUTPUT (A FILLED NAME) TO AN INPUT.", DIM);
  cs.forEach((q) => {
    const nm = qtOutName(q.src) + " > " + qtInName(q.dst), dp = Math.round(q.depth * 100), lab = nm + "  " + (dp > 0 ? "+" : "") + dp, cw = tw(lab) + 14;
    if (cx + cw > x + Wd) cx = x + 4, cy += 16;
    const over = turn(2, q.p, cx, cy, cw, 13, "Cable " + (q.k + 1) + ", " + qtOutName(q.src) + " to " + qtInName(q.dst) + ": its depth. Drag up or down");
    fillr(cx, cy, cw, 13, over ? QCOL[q.k & 7] : fade(QCOL[q.k & 7], 0.35));
    text(cx + 7, cy + 3, lab, over ? PAPER : INK);
    cx += cw + 6;
  });
}
// ---- WAVES, two wavetable oscillators, a sub and two filters (docs/DEVICES-PLAN.md 5.3). Ids are core/waves.h's:
// oscillator A's twelve from 0, B's from 12 (TABLE, POSITION, WARP, AMOUNT, OCT, SEMI, FINE, UNISON, DETUNE, SPREAD,
// LEVEL, PAN), the sub 24, the filters 27 and 32, routing 37 to 41, the envelopes 42, 46 and 50, the LFOs 54 and 57,
// MODE 60, GLIDE, LEVEL, VEL, TABLE CUT 64, then the matrix's eight rows of source, target and depth from 65.
// The engine's picture of it (S.wview, core/view.c w_waves): for each oscillator the table, position and warp it
// reads now, its frames, whether it sounds, the cycle it reads, and twelve frames across the table for the stack.
const WVTAB = ["BASIC", "SINE TO SAW", "PWM", "SAW SYNC", "SQUARE SYNC", "SINE SYNC", "FOLD", "TRI FOLD", "FM 1:1", "FM 2:1",
  "FM 3:1", "FM 1:3", "FEEDBACK FM", "VOWELS", "FORMANT", "ODD HARMS", "EVEN HARMS", "ORGAN", "OCTAVES", "BELL",
  "GLASS", "HARM SWEEP", "COMB", "PHASE DIST", "RESONANT", "RES PULSE", "BIT CRUSH", "STEPS", "BIT PATTERN", "DIGITAL",
  "NOISE CYCLES", "RANDOM WALK", "CHEBYSHEV", "WAVESHAPE", "HALF SINE", "TRI SKEW", "SINE BURST", "TWIN SAW", "DUAL PULSE", "RIPPLE",
  ...Array.from({ length: 16 }, (_, k) => "SOUND " + (k + 1))];      // (core/waves.c's WV_TAB_NAME: the forty built in, then the track's sixteen sounds)
const WVBUILT = 40, WVOFF = (o) => 1 + o * (5 + 128 + 12 * 64), WV_TABS = ["FILTERS", "ENVS", "LFOS", "MATRIX", "PLAY"];
const WV_SRCW = ["NONE", "ENV 1", "ENV 2", "ENV 3", "LFO 1", "LFO 2", "VELOCITY", "KEY", "MOD WHEEL", "PRESSURE", "RANDOM"];
const WV_DSTW = ["NONE", "A POS", "A AMOUNT", "A PITCH", "A LEVEL", "B POS", "B AMOUNT", "B PITCH", "B LEVEL", "PITCH", "SUB LEVEL", "CUTOFF 1", "RES 1", "CUTOFF 2", "RES 2", "PAN", "LEVEL", "LFO 1 RATE", "LFO 2 RATE"];
let wvTab = 0, wvOsc = 0, wvDropAt = null, wvRow = 0, wvAcc = 0;              // the tab shown; the oscillator a file loaded goes to (the one last touched); where a file let go on the large view lands
const isWaves = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "waves"; };
const wavesLike = (T) => !!T && T.type === 0 && !!T.devices && T.devices.some((d) => d.role === "src" && d.type === 31);     // a synth track whose instrument is WAVES (device type 31): its sixteen sounds are tables
const wvTabName = (k) => WVTAB[Math.max(0, Math.min(WVTAB.length - 1, k | 0))];
function wvSetTab(o, k) {                               // the oscillator reads table k
  const p = par.get(o * 12);
  if (!p) return;
  wvOsc = o;
  setPar(2, p, k / (WVTAB.length - 1));
  if (!altHeld) say((lockStep >= 0 ? lockWords() + ": " : "") + "TABLE " + "AB"[o] + ": " + wvTabName(k) + (k >= WVBUILT && !poolOf(model.tracks[sel.t])[k - WVBUILT] ? ". THAT PLACE HOLDS NO SOUND YET: DROP A SOUND FILE ON THE OSCILLATOR." : "."));
}
// the place a sound file loaded for oscillator o goes to: the place its table already reads, or the first empty one, or the first
function wvPlace(t, o) {
  const p = par.get(o * 12), k = p ? val(p) : 0, pool = poolOf(model.tracks[t]);
  if (k >= WVBUILT) return k - WVBUILT;
  const e = pool.findIndex((r) => !r);
  return e >= 0 ? e : 0;
}
// an oscillator's table seen from the side: its frames one behind another, the one it reads now bright. Drag up and
// down for POSITION, across for AMOUNT
// the largest swing of n values from i0: tables are matched by loudness, so each is drawn by its own peak
const wvPeak = (V, i0, n) => { let m = 1e-6; for (let i = 0; i < n; i++) m = Math.max(m, Math.abs(V[i0 + i])); return m; };
function wvStack(x, y, w, h, o, big) {
  const P = (i) => par.get(i), c = PAL[sel.t], V = S.wview, b = WVOFF(o), N = 12, sx = big ? 10 : 4, sy = big ? 9 : 2;
  const fw = w - (N - 1) * sx, fh = h - (N - 1) * sy, has = V && V[0] > 0 && V[b + 3] > 0;
  const frame = (k, pts, n, col, d) => { const ox = x + Math.round(d * sx), oy = y + (N - 1) * sy - Math.round(d * sy); let py = null; for (let i = 0; i < fw; i++) { const v = Math.max(-1, Math.min(1, pts(Math.floor(i * n / fw)))), yy = Math.round(oy + (fh - 1) * (0.5 - v * 0.47)); if (py === null) py = yy; rect(ox + i, Math.min(py, yy), 1, Math.abs(py - yy) + 1, col); py = yy; } };
  if (!has) { text(x + 4, y + (h >> 1) - 4, val(P(o * 12)) >= WVBUILT ? "NO SOUND IN THAT PLACE" : "MAKING THE TABLE...", DIM); }
  else {
    const pos = V[b + 1], at = pos * (N - 1), pk = wvPeak(V, b + 5, 128 + N * 64);
    for (let k = N - 1; k >= 0; k--) frame(k, (i) => V[b + 5 + 128 + k * 64 + i] / pk, 64, fade(FG, Math.abs(k - at) < 0.5 ? 0.6 : 0.22), k);
    frame(-1, (i) => V[b + 5 + i] / pk, 128, V[b + 4] > 0 ? INK : c, at);      // the cycle it reads, where it reads it: white while a voice sounds
  }
  return pad2(x, y, w, h, 2, P(o * 12 + 3), P(o * 12 + 1), "Oscillator " + "AB"[o] + ", " + wvTabName(val(P(o * 12))) + ", seen from the side. Drag up and down for its position " + P(o * 12 + 1).text + ", across for its warp's amount " + P(o * 12 + 3).text + (has ? ", " + V[b + 3] + " frames" : ""));
}
function wvTableChip(x, y, w, o) {                       // its table's name: click for the large view's table browser; the arrows step through them
  const P = (i) => par.get(i), c = PAL[sel.t], k = val(P(o * 12)), nm = fitw(wvTabName(k), w - 34);
  const step = (d) => wvSetTab(o, (k + d + WVTAB.length) % WVTAB.length);
  button(x, y, 12, 11, "<", false, { tip: "The table before: " + wvTabName((k + WVTAB.length - 1) % WVTAB.length), click: () => step(-1) }, c);
  const over = hit(x + 14, y, w - 30, 11, { tip: "Oscillator " + "AB"[o] + "'s table, " + wvTabName(k) + ". Click to choose among all " + WVTAB.length + " in the large view; a sound file dropped here becomes its table",
    click: () => { wvOsc = o; if (bigKey !== "src") bigToggle("src"); } });
  fillr(x + 14, y, w - 30, 11, over ? GREY : OFF); text(x + 18, y + 2, nm, over ? INK : c);
  button(x + w - 14, y, 12, 11, ">", false, { tip: "The table after: " + wvTabName((k + 1) % WVTAB.length), click: () => step(1) }, c);
  if (P(o * 12).lock === 2) rect(x + w - 18, y + 1, 3, 3, c);
}
function drawWaves(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t], K = (id, kx, ky, l, cw = 38) => knobCell(2, P(id), kx, ky, l, cw);
  if (!P(88)) return;
  wvDropAt = [];
  [0, 1].forEach((o) => {                               // the two oscillators, always in sight
    const b = o * 12;
    section(x, y, 236, "OSC " + "AB"[o], o ? ACC.ok : ACC.dev);
    wvTableChip(x + 40, y - 1, 196, o);
    const ov = wvStack(x, y + 13, 236, 40, o);
    if (ov) wvOsc = o;
    wvDropAt.push([x - 3 + OX, y - 3, 242, 136, o]);
    [[2, "WARP"], [3, "AMOUNT"], [4, "OCT"], [5, "SEMI"], [6, "FINE"], [10, "LEVEL"]].forEach(([id, l], i) => K(b + id, x + i * 39, y + 56, l, 39));
    [[7, "UNISON"], [8, "DETUNE"], [9, "SPREAD"], [11, "PAN"]].forEach(([id, l], i) => K(b + id, x + i * 39, y + 92, l, 39));
    text(x + 160, y + 98, P(b + 1).text, DIM); text(x + 160, y + 108, "POSITION", DIM);
    x += 244;
  });
  WV_TABS.forEach((nm, i) => button(x, y + i * 18 + 2, 46, 14, nm, wvTab === i, { tip: nm + (wvTab === i ? ": shown now" : ": click to show it"), click: () => { wvTab = i; } }, c));
  x += 54;
  const fpic = (fx, fy, fw, fh, base) => {               // a filter as its curve; the comb as its teeth
    const ty = val(P(base)), cut = P(base + 2), res = P(base + 3);
    if (ty === 4) { area(fx, fy, fw, fh, (u) => 0.5 + 0.45 * Math.cos(TAU * u * (2 + cut.v * 10)) * (0.3 + 0.7 * res.v) * (val(P(base + 1)) ? -1 : 1)); pad2(fx, fy, fw, fh, 2, cut, res, "Comb. Drag across for its pitch " + cut.text + ", up and down for its feedback " + res.text); }
    else filterPic(fx, fy, fw, fh, 2, cut, res, ty === 1 ? 1 : ty === 2 ? 2 : 0, -1);
    if (ty === 3) text(fx + fw - tw("NOTCH") - 2, fy, "NOTCH", DIM);
  };
  if (wvTab === 0) {
    [[27, "FILTER 1", ACC.fx], [32, "FILTER 2", ACC.clip]].forEach(([b, nm, col]) => {
      section(x, y, 152, nm, col);
      fpic(x, y + 12, 152, 34, b);
      K(b, x, y + 52, "TYPE", 38); K(b + 1, x + 38, y + 52, "SLOPE", 38); K(b + 2, x + 76, y + 52, "CUTOFF", 38); K(b + 3, x + 114, y + 52, "RES", 38);
      K(b + 4, x, y + 90, "DRIVE", 38);
      if (b === 27) K(41, x + 38, y + 90, "KEY", 38);
      x += 160;
    });
    section(x, y, 116, "ROUTING", ACC.mix);
    choice(x, y + 12, 116, 2, P(37), ["SERIES", "PARALLEL"]);
    text(x, y + 30, val(P(37)) ? "EACH ONE'S SHARE TO 2:" : "1 INTO 2. TO 2 ONLY:", DIM);
    K(38, x, y + 44, "A", 38); K(39, x + 38, y + 44, "B", 38); K(40, x + 76, y + 44, "SUB", 38);
  } else if (wvTab === 1) {
    [[42, "ENV 1: AMP", ACC.clip], [46, "ENV 2", ACC.fx], [50, "ENV 3", ACC.ok]].forEach(([b, nm, col]) => {
      section(x, y, 140, nm, col);
      const [a, d, s, r] = [b, b + 1, b + 2, b + 3].map(P);
      envPic(x, y + 12, 140, 56, a.v, d.v, s.v, r.v, NOTE, 2, [a, d, s, r]);
      [a, d, s, r].forEach((q, i) => knobCell(2, q, x + i * 35, y + 80, "ADSR"[i], 35));
      x += 148;
    });
  } else if (wvTab === 2) {
    const lw = (w, u) => { const t = fr(u); return w === 0 ? Math.sin(TAU * t) : w === 1 ? 4 * Math.abs(t - 0.5) - 1 : w === 2 ? 1 - 2 * t : w === 3 ? (t < 0.5 ? 1 : -1) : 2 * scene.hash(Math.floor(u * 8), 3, 7) - 1; };      // (as core/waves.c's lfo_wave draws them)
    [[54, "LFO 1", ACC.ok], [57, "LFO 2", ACC.mix]].forEach(([b, nm, col]) => {
      section(x, y, 150, nm, col);
      const w = val(P(b)), hz = Math.max(0.05, parseFloat(P(b + 1).text) || 1), ph = fr(now / 1000 * hz / 2);
      plot(x, y + 12, 150, 36, (u) => lw(w, u * 2) * 0.85);
      rect(x + Math.round(ph * 149) - 1, y + 12 + Math.round(35 * (0.5 - lw(w, ph * 2) * 0.425)) - 1, 3, 3, c);
      choice(x, y + 54, 150, 2, P(b), ["SIN", "TRI", "SAW", "SQR", "S&H"]);
      K(b + 1, x, y + 72, "RATE", 50);
      choice(x + 56, y + 80, 94, 2, P(b + 2), ["FREE", "KEY"]);
      x += 158;
    });
  } else if (wvTab === 3) {
    section(x, y, 420, "MATRIX: SOURCE, TARGET, DEPTH", ACC.dev);
    for (let k = 0; k < 8; k++) {
      const rx = x + (k >> 2) * 212, ry = y + 14 + (k & 3) * 29, s = P(65 + 3 * k), d = P(66 + 3 * k), dp = P(67 + 3 * k), on = val(s) > 0 && val(d) > 0;
      text(rx, ry + 3, String(k + 1), DIM);
      [[s, WV_SRCW, 10, 62, "SOURCE"], [d, WV_DSTW, 76, 70, "TARGET"]].forEach(([p, W2, ox, cw, what]) => {
        const v = val(p), over = hit(rx + ox, ry, cw, 12, { tip: "Row " + (k + 1) + "'s " + what.toLowerCase() + ": " + W2[v] + ". Click to choose",
          click: () => openMenu(mouse.x, mouse.y, "ROW " + (k + 1) + " " + what, W2.map((nm, i) => ({ label: nm, on: i === v, pick: () => setPar(2, p, i / (W2.length - 1)) }))) });
        fillr(rx + ox, ry, cw, 12, over ? GREY : v ? fade(c, 0.35) : OFF); text(rx + ox + 3, ry + 3, fitw(W2[v], cw - 4), v ? INK : DIM);
      });
      const bx = rx + 150, bw = 56, mid = bx + (bw >> 1), dv = (dp.v - 0.5) * 2, ov2 = turn(2, dp, bx, ry, bw, 12, "Row " + (k + 1) + "'s depth, " + dp.text + ". Drag up or down");
      rect(bx, ry + 5, bw, 2, WELL); rect(mid, ry + 1, 1, 10, GREY);
      fillr(dv >= 0 ? mid : mid + Math.round(dv * (bw >> 1)), ry + 3, Math.round(Math.abs(dv) * (bw >> 1)), 6, ov2 ? INK : on ? c : GREY);
      text(bx, ry + 15, fitw(dp.text, bw), on ? INK : DIM);
    }
  } else {
    section(x, y, 110, "SUB", ACC.fx);
    choice(x, y + 12, 110, 2, P(24), ["SIN", "TRI", "SQR"]);
    choice(x, y + 28, 110, 2, P(25), ["-1 OCT", "-2 OCT"]);
    K(26, x, y + 46, "LEVEL", 38);
    x += 118;
    section(x, y, 196, "PLAY", "#9b7cf2");
    choice(x, y + 12, 196, 2, P(60), ["POLY", "MONO", "LEGATO"]);
    [[61, "GLIDE"], [62, "LEVEL"], [63, "VEL"]].forEach(([id, l], i) => K(id, x + i * 50, y + 30, l, 50));
    text(x, y + 74, "A SOUND MADE A TABLE IS CUT INTO", DIM);
    choice(x, y + 86, 196, 2, P(64), ["FRAMES", "CYCLES"]);
    text(x, y + 102, val(P(64)) ? "64 CYCLES AT ITS PITCH" : "FRAMES OF 2048 SAMPLES", DIM);
  }
}
// The large view: one oscillator's table at full size, the frames as a surface, the cycle being read under it, the
// table browser beside it with each table's picture, and the place to drop a sound file to make a table of it.
function drawWavesBig(x, top, Wd, h) {
  const P = (i) => par.get(i), c = PAL[sel.t];
  if (!P(88)) return;
  const o = wvOsc, b = o * 12, lw = Math.max(320, Math.min(560, Math.floor(Wd * 0.48))), V = S.wview, off = WVOFF(o);
  ["A", "B"].forEach((l, i) => button(x + i * 74, top + 4, 72, 14, "OSC " + l, o === i, { tip: "Show oscillator " + l + "'s table", click: () => { wvOsc = i; } }, c));
  text(x + 156, top + 7, wvTabName(val(P(b))) + "  " + (V && V[off + 3] ? V[off + 3] + " FRAMES" : ""), c);
  const sh = Math.max(120, Math.floor((h - 60) * 0.62));
  wvStack(x, top + 24, lw, sh, o, true);
  const cy = top + 32 + sh;
  text(x, cy, "THE CYCLE IT READS, AT " + P(b + 1).text, DIM);
  box(x, cy + 10, lw, h - (cy + 10 - top) - 4, GREY);
  if (V && V[off + 3]) plot(x + 1, cy + 12, lw - 2, h - (cy + 14 - top) - 4, (u) => V[off + 5 + Math.min(127, Math.floor(u * 128))] / wvPeak(V, off + 5, 128) * 0.95, c);
  // the browser: every table as a cell with its picture; a click puts it on the oscillator shown
  const bx = x + lw + 16, bw = Wd - lw - 16, cols = Math.max(4, Math.floor(bw / 74)), cw = Math.floor(bw / cols), ch = 26, T = S.wthumbs, cur = val(P(b));
  const pool = poolOf(model.tracks[sel.t]), nrow = Math.ceil(WVTAB.length / cols), vis = Math.max(1, Math.floor((h - 50) / (ch + 2)));
  const wheel = (dx, dy) => { wvAcc += dy; const n = Math.trunc(wvAcc / 30); if (n) { wvAcc -= n * 30; wvRow += n; } };
  wvRow = Math.max(0, Math.min(nrow - vis, wvRow));
  hit(bx, top + 4, bw, vis * (ch + 2), { wheel });
  if (nrow > vis) {                                     // more than fit: a bar at its right shows where the rows shown are; the wheel moves them
    rect(bx + bw - 3, top + 4, 2, vis * (ch + 2) - 2, OFF);
    fillr(bx + bw - 3, top + 4 + Math.round(wvRow / nrow * (vis * (ch + 2) - 2)), 2, Math.max(4, Math.round(vis / nrow * (vis * (ch + 2) - 2))), c);
  }
  WVTAB.forEach((nm, k) => {
    const row = Math.floor(k / cols) - wvRow, cx = bx + (k % cols) * cw, yy = top + 4 + row * (ch + 2), mine = k >= WVBUILT, has = !mine || !!pool[k - WVBUILT];
    if (row < 0 || row >= vis) return;
    const over = hit(cx, yy, cw - 6, ch, { wheel, tip: (mine ? "Table from sound " + (k - WVBUILT + 1) + (has ? ", " + soundName(CAT, pool[k - WVBUILT]) : ": that place holds nothing yet, drop a sound file below first") : nm) + (k === cur ? ". Oscillator " + "AB"[o] + " reads it now" : ". Click to put it on oscillator " + "AB"[o]), click: () => wvSetTab(o, k) });
    fillr(cx, yy, cw - 6, ch, k === cur ? fade(c, 0.4) : over ? GREY : OFF);
    if (k === cur) box(cx, yy, cw - 6, ch, c);
    text(cx + 2, yy + 2, fitw(mine ? "SOUND " + (k - WVBUILT + 1) : nm, cw - 10), has ? INK : DIM);
    if (T && T[k * 32] < 9) plot(cx + 2, yy + 11, cw - 10, ch - 13, (u) => T[k * 32 + Math.min(31, Math.floor(u * 32))] / wvPeak(T, k * 32, 32) * 0.9, k === cur ? INK : fade(FG, 0.7));
    else rect(cx + 2, yy + 11 + ((ch - 13) >> 1), cw - 10, 1, fade(FG, 0.25));
  });
  // the drop target: a sound file let go here, or chosen with a click, becomes the table of the oscillator shown
  const dy = top + h - 40, dw = bw - 134;
  const over = hit(bx, dy, dw, 36, { tip: "Drop a sound file here, or click to choose one: it goes into sound " + (wvPlace(sel.t, o) + 1) + " of the track's sixteen and becomes oscillator " + "AB"[o] + "'s table, cut as TABLE CUT says", click: () => { wvOsc = o; pickNew = false; picker.click(); } });
  box(bx, dy, dw, 36, over ? c : GREY);
  text(bx + 8, dy + 8, "DROP A SOUND FILE HERE", over ? INK : c);
  text(bx + 8, dy + 20, "IT BECOMES TABLE " + "AB"[o] + ", IN SOUND " + (wvPlace(sel.t, o) + 1), DIM);
  wvDropAt = [[bx + OX, dy, dw, 36, o]];
  text(bx + dw + 10, dy, "TABLE CUT", DIM);
  choice(bx + dw + 10, dy + 12, 120, 2, P(64), ["FRAMES", "CYCLES"]);
  text(bx + dw + 10, dy + 28, val(P(64)) ? "64 CYCLES, AT PITCH" : "2048 SAMPLES EACH", DIM);
}
// STRUM (docs/DEVICES-PLAN.md 5.4): six strings across the panel, as the engine moves them (S.sview, core/view.c
// w_strum). A click on a string plucks it; a drag across them strums, each string as the hand crosses it, as hard as the
// hand moves fast. The strum row's own notes (0..5 a string, 6 MUTE ALL, 7 STRUM ALL) go in as a pad press would, so a
// clip keeps them. The chord is chosen beside them: its root, then its colour.
const ST_COL = ["", "MIN", "DIM", "7", "MAJ7", "MIN7", "M7B5", "SUS4", "SUS2", "ADD9"];
const ST_TUNEW = ["STANDARD", "DROP D", "OPEN G", "OPEN D", "DADGAD", "BARITONE", "BASS", "OWN"];
const ST_OPEN = [[40, 45, 50, 55, 59, 64], [38, 45, 50, 55, 59, 64], [38, 43, 50, 55, 59, 62], [38, 45, 50, 54, 57, 62], [38, 45, 50, 55, 57, 62], [35, 40, 45, 50, 54, 59], [28, 33, 38, 43, -1, -1]];
const stChordName = (c) => !c ? "OPEN" : NOTES[Math.floor((c - 1) / 10)] + (ST_COL[(c - 1) % 10] ? (ST_COL[(c - 1) % 10].length > 1 ? " " : "") + ST_COL[(c - 1) % 10] : "");
// a key STRUM's strings cannot play (below the lowest, past the twentieth fret, or every string taken) is said, not
// left silent with no word (review E7): once for each key, again for the same one after a few seconds
let stMiss = { t: -1, n: 0, key: -1, at: 0 };
function strumMissed() {
  const V = S && S.sview;
  if (!V || V.length < 1 + 6 + 6 * 28 + 2 || !isStrum(sel.t)) return;
  const n = V[1 + 6 + 6 * 28], key = V[1 + 6 + 6 * 28 + 1];
  if (stMiss.t !== sel.t) { stMiss = { t: sel.t, n, key: -1, at: 0 }; return; }
  if (n === stMiss.n) return;
  stMiss.n = n;
  if (key === stMiss.key && now - stMiss.at < 3000) return;
  stMiss.key = key, stMiss.at = now;
  say(noteName(key) + ": NO STRING OF " + (names[sel.t] || "STRUM") + " CAN PLAY IT. ITS STRINGS AND TWENTY FRETS, WITH THE CAPO, ARE ALL IT REACHES.");
}
const isStrum = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "strum"; };
let stRoot = 0, stLast = -1, stAt = 0;
const stOff = (s) => 1 + 6 + s * 28;                    // string s's numbers in the picture
function stPluck(s, vel) { trig = now; send("w_pad", sel.t, s, Math.max(1, Math.min(127, vel | 0))); send("w_pad", sel.t, s, 0); }
// the strings, low at the bottom, as the engine has them moving; a string the chord leaves out dashed
function stStrings(x, y, w, h) {
  const P = (i) => par.get(i), c = PAL[sel.t], V = S.sview, tu = val(P(0)), ns = tu === 6 ? 4 : 6, sp = h / 6, capo = val(P(1));
  const row = (yy) => Math.max(0, Math.min(ns - 1, Math.floor((y + h - yy) / sp)));
  hit(x, y, w, h, {
    tip: "The strings. Click one to pluck it; drag across them to strum, harder the faster you go",
    start: (p) => { const s = row(p.y); stLast = s; stAt = performance.now(); stPluck(s, 100); return 0; },
    drag: () => {
      const s = row(mouse.y), t2 = performance.now();
      if (s === stLast) return;
      const v = 60 + Math.min(67, 30 * Math.abs(s - stLast) / Math.max(4, t2 - stAt) * 20);
      for (let k = stLast + Math.sign(s - stLast); ; k += Math.sign(s - stLast)) { stPluck(k, v); if (k === s) break; }
      stLast = s; stAt = t2;
    },
    end: () => { stLast = -1; } });
  for (let i = 0; i < ns; i++) {
    const SH = S.sshapes, f = SH ? SH[val(P(16)) * 6 + i] : 0, op = tu === 7 ? 24 + val(P(21 + i)) : ST_OPEN[tu][i];
    const yy = Math.round(y + h - sp * (i + 0.5)), o = V ? stOff(i) : 0, out = f < 0, ring = V ? V[o + 2] : 0;
    const thick = i < 2 ? 2 : 1, col = ring > 0.002 ? INK : out ? fade(FG, 0.3) : fade(FG, 0.75);
    if (V && ring > 0.002) {
      let pk = 1e-6; for (let k = 0; k < 24; k++) pk = Math.max(pk, Math.abs(V[o + 4 + k]));
      const a = Math.min(sp * 0.4, ring * sp * 6);
      plotLine(x + 34, yy, w - 34, (u) => V[o + 4 + Math.min(23, Math.floor(u * 23.99))] / pk * a * Math.sin(Math.PI * u), col, thick);
    } else if (out) for (let k = x + 34; k < x + w; k += 6) rect(k, yy, 3, thick, col);
    else rect(x + 34, yy, w - 34, thick, col);
    text(x, yy - 3, out ? "X" : noteName(op + capo + f), out ? DIM : ring > 0.002 ? c : DIM);
  }
}
function plotLine(x, y, w, f, c, th) { let py = y + Math.round(f(0)); for (let k = 1; k < w; k++) { const yy = y + Math.round(f(k / (w - 1))); rect(x + k - 1, Math.min(py, yy), 1, Math.abs(yy - py) + th, c); py = yy; } }
// a chord as a chart draws it: the neck upright, six strings down, the frets across, a dot a finger
function stChart(x, y, w, h, fret, c) {
  const ns = fret.length, sp = Math.floor((w - 8) / (ns - 1)), fh = Math.floor((h - 12) / 4);
  let lo = 99; fret.forEach((f) => { if (f > 0 && f < lo) lo = f; }); lo = lo === 99 || lo <= 2 ? 1 : lo;
  rect(x + 4, y + 8, sp * (ns - 1) + 1, lo === 1 ? 3 : 1, FG);
  for (let k = 1; k <= 4; k++) rect(x + 4, y + 8 + k * fh, sp * (ns - 1) + 1, 1, fade(FG, 0.4));
  if (lo > 1) text(x + 4 + sp * (ns - 1) + 4, y + 8 + fh / 2 - 3, String(lo), DIM);
  fret.forEach((f, s) => {
    const sx = x + 4 + s * sp;
    if (f < 0) { text(sx - 2, y - 1, "X", DIM); return; }
    rect(sx, y + 8, 1, 4 * fh + 1, fade(FG, 0.7));
    if (f === 0) box(sx - 2, y + 1, 5, 5, DIM);
    else if (f >= lo && f < lo + 4) fillr(sx - 3, y + 8 + (f - lo) * fh + Math.max(1, (fh >> 1) - 3), 7, 7, c);
  });
}
function drawStrum(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t], K = (id, kx, ky, l, cw = 38) => knobCell(2, P(id), kx, ky, l, cw), V = S.sview;
  if (!P(26)) return;
  const tu = val(P(0)), ch = val(P(16));
  section(x, y, 330, "STRINGS: " + stChordName(ch) + (val(P(1)) ? "  CAPO " + val(P(1)) : ""), ACC.dev);
  stStrings(x, y + 14, 330, 84);
  const mom = (bx, w, label, pitch, tip) => {
    const over = hit(bx, y + 104, w, 16, { tip, start: () => { trig = now; send("w_pad", sel.t, pitch, 110); return 0; }, end: () => send("w_pad", sel.t, pitch, 0) });
    fillr(bx, y + 104, w, 16, over ? GREY : OFF); text(bx + (w - tw(label)) / 2, y + 108, label, pitch === 6 ? ACC.clip : INK);
  };
  mom(x, 104, "MUTE ALL", 6, "Hold: a hand across all six, they stop");
  mom(x + 110, 104, "STRUM ALL", 7, "Strums the chord across all six, as STRUM TIME and DIRECTION say");
  choice(x + 220, y + 104, 110, 2, P(14), ["DOWN", "UP", "ALT"]);
  x += 338;
  // the chord: its chart, then its root and its colour
  section(x, y, 210, "CHORD", ACC.ok);
  const cur = S.sshapes ? Array.from(S.sshapes.subarray(ch * 6, ch * 6 + (tu === 6 ? 4 : 6))) : [];
  if (ch && cur.length) stChart(x, y + 14, 66, 62, cur, c); else text(x + 4, y + 36, "OPEN", DIM);
  text(x + 74, y + 16, stChordName(ch), c, 2);
  if (ch) stRoot = Math.floor((ch - 1) / 10);
  const setCh = (v) => setInt(2, P(16), v);
  for (let r = 0; r < 12; r++) {
    const bx = x + 74 + (r % 6) * 22, by = y + 36 + Math.floor(r / 6) * 15, on = ch && Math.floor((ch - 1) / 10) === r;
    const over = hit(bx, by, 21, 14, { tip: "Root " + NOTES[r] + ". Click: " + stChordName(1 + r * 10 + (ch ? (ch - 1) % 10 : 0)), click: () => { stRoot = r; setCh(1 + r * 10 + (ch ? (ch - 1) % 10 : 0)); } });
    fillr(bx, by, 21, 14, on ? fade(c, 0.5) : over ? GREY : OFF); text(bx + 2, by + 3, NOTES[r], on ? INK : DIM);
  }
  for (let k = 0; k < 10; k++) {
    const bx = x + (k % 5) * 42, by = y + 84 + Math.floor(k / 5) * 15, on = ch && (ch - 1) % 10 === k, nm = ST_COL[k] || "MAJ";
    const over = hit(bx, by, 41, 14, { tip: NOTES[stRoot] + " " + nm + ". Click to fret it", click: () => setCh(1 + stRoot * 10 + k) });
    fillr(bx, by, 41, 14, on ? fade(c, 0.5) : over ? GREY : OFF); text(bx + 2, by + 3, nm, on ? INK : DIM);
  }
  const ov = hit(x + 168, y + 16, 42, 14, { tip: "Open strings: no chord fretted", click: () => setCh(0) });
  fillr(x + 168, y + 16, 42, 14, !ch ? fade(ACC.ok, 0.5) : ov ? GREY : OFF); text(x + 172, y + 19, "OPEN", !ch ? INK : DIM);
  x += 218;
  section(x, y, 158, "NECK", ACC.mix);
  const tov = hit(x, y + 14, 158, 14, { tip: "Tuning: " + ST_TUNEW[tu] + ". Click to choose", click: () => openMenu(mouse.x, mouse.y, "TUNING", ST_TUNEW.map((nm, i) => ({ label: nm, on: i === tu, pick: () => setInt(2, P(0), i) }))) });
  fillr(x, y + 14, 158, 14, tov ? GREY : OFF); text(x + 3, y + 17, ST_TUNEW[tu] + "  " + (tu === 7 ? [21, 22, 23, 24, 25, 26].map((i) => P(i).text).join(" ") : ST_OPEN[tu].filter((n) => n >= 0).map((n) => NOTES[n % 12]).join("")), INK);
  K(1, x, y + 34, "CAPO", 34); K(17, x + 34, y + 34, "HAND", 34); K(18, x + 68, y + 34, "STRING", 50); K(19, x + 118, y + 34, "VEL", 38);      // STRING wider: NEAREST and STRING 1 whole (review H)
  if (tu === 7) [21, 22, 23, 24, 25, 26].forEach((id, i) => K(id, x + i * 26, y + 72, "S" + (i + 1), 26));
  else { K(13, x, y + 72, "STRUM", 39); K(15, x + 39, y + 72, "HUMAN", 39); K(20, x + 78, y + 72, "LEVEL", 39); }
  x += 166;
  section(x, y, 196, "STRING & PICK", ACC.fx);
  [[2, "DECAY"], [3, "DAMP"], [4, "STIFF"], [5, "PICK"], [6, "HARD"]].forEach(([id, l], i) => K(id, x + i * 39, y + 14, l, 39));
  K(7, x, y + 52, "SYMPATHY", 49);
  x += 204;
  section(x, y, 158, "BODY & AMP", ACC.clip);
  choice(x, y + 14, 158, 2, P(8), ["WOOD", "STEEL", "BOX"]);
  K(9, x, y + 32, "SIZE", 39); K(10, x + 39, y + 32, "MIX", 39); K(11, x + 78, y + 32, "AMP", 39); K(12, x + 117, y + 32, "DRIVE", 39);
}
// The large view: the neck across the page, the chord's shape on it, and every chord to choose and edit. A click on a
// string at a fret puts a finger there (again on that finger takes it off: the string open); at the nut, the string is
// left out or back in. The shape is kept for this chord in this tuning and capo (the track's blob, DEVICES-PLAN.md
// 1.1.2); FORGET puts back the shape found.
const stBlob = () => { const d = model && find(model.tracks[sel.t].devices, "src"); return d && d.blob ? d.blob : []; };
function stEdit(chord, fret) {
  const d = model && find(model.tracks[sel.t].devices, "src"), P = (i) => par.get(i);
  if (!d) return;
  if (!d.blob) d.blob = [];
  const B = d.blob, key = val(P(0)) * 16 + val(P(1)), set = (i, v) => { while (B.length <= i) B.push(0); if (B[i] !== v) { B[i] = v; send("w_mblob", sel.t, 2, i, v); } };
  let n = B[0] | 0, at = -1;
  for (let k = 0; k < n; k++) if ((B[1 + k * 8] | 0) === chord && (B[2 + k * 8] | 0) === key) at = k;
  if (fret === null) {                                  // forget it: the last kept one moves into its place
    if (at < 0) return;
    for (let i = 0; i < 8; i++) set(1 + at * 8 + i, B[1 + (n - 1) * 8 + i] | 0);
    set(0, n - 1); return;
  }
  if (at < 0) { if (n >= 31) { say("THIRTY-ONE SHAPES ARE KEPT ALREADY. FORGET ONE FIRST."); return; } at = n; set(1 + at * 8, chord); set(2 + at * 8, key); }
  fret.forEach((f, s) => set(3 + at * 8 + s, f));
  if (at === n) set(0, n + 1);
}
function drawStrumBig(x, top, Wd, h) {
  const P = (i) => par.get(i), c = PAL[sel.t], V = S.sview, SH = S.sshapes;
  if (!P(26)) return;
  const tu = val(P(0)), ns = tu === 6 ? 4 : 6, ch = val(P(16)), capo = val(P(1)), nf = 13;      // thirteen frets in sight, from the nut, or further up where the shape is (it may reach fret 19)
  const nw = Math.min(900, Math.floor(Wd * 0.56)), nh = Math.max(60, Math.min(170, h - 54)), fw = Math.floor((nw - 40) / nf), sp = nh / ns;
  const fret = SH && ch ? Array.from(SH.subarray(ch * 6, ch * 6 + ns)) : [], hi = Math.max(0, ...fret), bo = hi > nf ? hi - nf : 0;
  const edited = SH && ch ? SH[121 * 6 + ch] > 0 : false;
  text(x, top + 6, stChordName(ch) + (edited ? "  (YOUR SHAPE)" : ch ? "  (FOUND NEAR THE HAND)" : "") + (capo ? "  CAPO " + capo : ""), c);
  if (edited) button(x + nw - 70, top + 2, 70, 14, "FORGET", false, { tip: "Put back the shape found for " + stChordName(ch), click: () => stEdit(ch, null) }, c);
  const ny = top + 22;
  for (let f = 0; f <= nf; f++) rect(x + 40 + f * fw, ny, f === 0 && !bo ? 3 : 1, nh, f === 0 && !bo ? FG : fade(FG, 0.4));
  for (let k = 1; k <= nf; k++) if ([3, 5, 7, 9, 12, 15, 17, 19].includes(k + bo)) { fillr(x + 40 + Math.round((k - 0.5) * fw) - 3, ny + nh + 4, 6, 6, DIM); text(x + 40 + Math.round((k - 0.5) * fw) - 3, ny + nh + 12, String(k + bo + capo), DIM); }
  if (capo) { fillr(x + 34, ny - 3, 8, nh + 6, ACC.clip); text(x + 4, ny + nh + 12, "CAPO", ACC.clip); }
  for (let s = 0; s < ns; s++) {
    const yy = Math.round(ny + nh - sp * (s + 0.5)), f = fret[s];
    rect(x + 40, yy, nw - 40, s < 2 ? 2 : 1, fade(FG, 0.75));
    for (let k = 0; k <= nf; k++) {                       // 0 the nut (left of it), k a finger between fret lines k - 1 and k
      hit(k ? x + 40 + (k - 1) * fw : x, yy - sp / 2, k ? fw : 40, sp, { tip: ch ? (k ? "String " + (s + 1) + " at fret " + (k + bo + capo) + ": click to put a finger there" : "String " + (s + 1) + ": click to leave it out, or back in open") : "Choose a chord first, then shape it here",
        click: () => { if (!ch || !fret.length) return; const nfr = fret.slice(); nfr[s] = k ? (f === k + bo ? 0 : k + bo) : f < 0 ? 0 : -1; stEdit(ch, nfr); } });
    }
    if (f < 0) text(x + 4, yy - 3, "X", DIM);
    else if (f === 0) box(x + 26, yy - 4, 9, 9, c);
    else if (f > 0) fillr(x + 40 + Math.round((f - bo - 0.5) * fw) - 6, yy - 6, 13, 13, c);
    const o = V ? stOff(s) : 0;
    if (V && V[o + 2] > 0.002) rect(x + nw - 4, yy - 3, 4, 7, INK);
  }
  // every chord, beside the neck: a row a root, a cell a colour; the ones with a kept shape marked; a click frets it
  const tx = x + nw + 24, cw = Math.max(30, Math.floor((Wd - nw - 24 - 22) / 10)), rh = Math.max(11, Math.min(16, Math.floor((h - 18) / 13))), ty = top + 4;
  ST_COL.forEach((k, i) => text(tx + 22 + i * cw + 2, ty, fitw(k || "MAJ", cw - 4), DIM));
  for (let r = 0; r < 12; r++) {
    const by = ty + 12 + r * rh;
    text(tx, by + (rh - 10) / 2 + 1, NOTES[r], DIM);
    for (let k = 0; k < 10; k++) {
      const v = 1 + r * 10 + k, bx = tx + 22 + k * cw, mine = SH && SH[121 * 6 + v] > 0;
      const over = hit(bx, by, cw - 2, rh - 1, { tip: stChordName(v) + (mine ? ", your shape" : "") + ". Click to fret it", click: () => setInt(2, P(16), v) });
      fillr(bx, by, cw - 2, rh - 1, v === ch ? fade(c, 0.5) : over ? GREY : OFF);
      if (mine) rect(bx + cw - 7, by + 2, 3, 3, c);
      text(bx + 2, by + (rh - 10) / 2 + 1, fitw(stChordName(v), cw - 6), v === ch ? INK : mine ? c : DIM);
    }
  }
}
// EVIL GENIUS (docs/DEVICES-PLAN.md 5.5): a whole SID chip a voice, with PAL, three modulators inside it that move
// once a frame. Its picture is the owner's Evil Genius (js/genius.js), alive by the device itself (S.evview, core/view.c
// w_evil): the liquid boils by its frame clock, the brain laughs on the beat and while a note sounds, a bolt flies on
// each new note, the left monitor is the wave leaving the chip and the right one the chosen modulator; under it the
// room, where the agent lands on each note (docs/DEVICES-PLAN.md 7.3). Its ids are core/evil.h's.
const EV = { CLOCK: 0, PAL: (k, f) => 1 + k * 7 + f, OSC: (n, f) => 22 + n * 5 + f, DETUNE: 37, ENV: (n, f) => 38 + n * 4 + f, LINK2: 50, LINK3: 51, RESTART: 52,
  FREQ: 53, RES: 54, MODE: 55, IN: 56, FENV: 57, KEY: 58, FA: 59, FD: 60, FS: 61, FR: 62, CHIP: 63, VMODE: 64, UNISON: 65, UDET: 66, SPREAD: 67, PORTA: 68,
  GLIDE: 69, VEL: 70, LEVEL: 71, OWNN: 18, OLEN: 16, OLOOP: 17, HEAD: 8, MODN: 52, FR: 48, REGS: 164, WAV: 214,
  RUN: 278, ROOM: 320, RHEAD: 9, RPLAT: 7, RNP: 8 };      // (core/evil.h: EVV_RUN, EVV_ROOM, EVR_HEAD, EVR_PLAT, EVR_NP; the view is 385 numbers)
const EV_WAVE = ["TRI", "SIN", "SAW", "SQR", "S&H", "EXP", "RMP", "OWN", "OCT", "5TH", "MAJ", "MIN", "SUS", "7", "MI7", "MA7", "DIM"];
const EV_WAVEW = ["TRIANGLE", "SINE", "SAW", "SQUARE", "SAMPLE AND HOLD", "EXPONENTIAL", "RAMP", "YOUR OWN SHAPE", "OCTAVE", "FIFTH", "MAJOR", "MINOR", "SUS", "SEVENTH", "MINOR SEVENTH", "MAJOR SEVENTH", "DIMINISHED"];
const EV_TO = ["OFF", "PITCH", "PITCH 1", "PITCH 2", "PITCH 3", "WIDTH 1", "WIDTH 2", "WIDTH 3", "WIDTH ALL", "FREQ", "RES", "FILTER ENV", "DETUNE", "LEVEL"];
const EV_CHORDS = [[0, 12], [0, 7], [0, 4, 7], [0, 3, 7], [0, 5, 7], [0, 4, 7, 10], [0, 3, 7, 10], [0, 4, 7, 11], [0, 3, 6]];
const EV_BITS = [0, 1, 2, 4, 8, 3, 5, 6, 7], EV_OFBITS = (b) => (b & 8 ? 4 : Math.max(0, EV_BITS.indexOf(b & 7)));      // the nine waves' bits (TRI 1, SAW 2, PUL 4, NOI 8); noise does not combine
const EV_PK = "#f25fa7", EV_VI = "#9b7bff";
const isEvil = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "evil"; };
const evPitch = (to) => to >= 1 && to <= 4;
let evMod = 0, evOsc = 0, evEnv = 0;
const evBlob = () => { const d = model && find(model.tracks[sel.t].devices, "src"); return d && d.blob ? d.blob : []; };
function evBlobSet(i, v) {                              // a number of OWN's (the track's blob, DEVICES-PLAN.md 1.1.2)
  const d = model && find(model.tracks[sel.t].devices, "src");
  if (!d) return;
  if (!d.blob) d.blob = [];
  while (d.blob.length <= i) d.blob.push(0);
  if (d.blob[i] !== v) { d.blob[i] = v; send("w_mblob", sel.t, 2, i, v); }
}
function evSprite(x, y, d, k) { for (let i = 0; i < d.length; i += 5) rect(x + d[i] * k, y + d[i + 1] * k, d[i + 2] * k, d[i + 3] * k, C64[d[i + 4]]); }
// The machine at k dots a cell, as EvilGenius's idle screen draws it (the same author's, MPL-2.0: core/ui/ui_idle.c,
// draw_machine and ui_genius_bubbles): the spark between the pylons and the one under its feet coming and going, a
// beat each while Play runs; the liquid boiling by PAL's frame clock (X2 and X4 boil faster); the laugh, shaking, on
// each beat while Play runs and while a note sounds; the monitors (the wave leaving the chip, the chosen modulator's
// frames) with a light under them stepping with the beat. V: the picture's numbers, or null
const evIh = (a, b) => { let h = (Math.imul(a, 0x9E3779B1) ^ Math.imul((b + 0x7F4A7C15) >>> 0, 0x85EBCA77)) >>> 0; h = Math.imul(h ^ (h >>> 15), 0x2C1B3C6D) >>> 0; return (h ^ (h >>> 12)) >>> 0; };     // ui_idle.c's ih
function evClock(V) {                                   // the frame clock in frames, frames a second, the beat (-1 stopped) and how far into it
  return V ? { clk: V[EV.RUN], fps: V[EV.RUN + 1] > 0 ? V[EV.RUN + 1] : 50, beat: V[EV.RUN + 2], frac: V[EV.RUN + 3] } : { clk: 0, fps: 50, beat: -1, frac: 0 };
}
function evMachine(x, y, k, V) {
  const { clk, fps, beat, frac } = evClock(V), t = clk / 50, playing = beat >= 0;
  const laugh = !!V && (V[0] > 0 || (playing && frac < 0.25)), flick = playing ? beat : Math.floor(clk / fps * 6);
  evSprite(x, y, GENIUS_BIG, k);
  if (!(flick & 1)) rect(x + 37 * k, y + k, 33 * k, 9 * k, WELL);       // the pylons' spark: there, gone
  if (flick & 2) rect(x + 33 * k, y + 83 * k, 30 * k, 5 * k, WELL);     // .. and the one under its feet
  for (let i = 0; i < 8; i++) {                         // bubbles up the liquid at the brain's sides, each a ring or a dot, a white pop at the surface
    const h = evIh(i, 9), rise = t * (25 * (3 + (h & 3)) / 11) + (h >>> 8 & 31), r = Math.floor(rise) % 25;
    const bx = x + ((i & 1 ? 74 : 29) + (h >>> 16 & 3) + (((r >> 1) + i) & 1)) * k, by = y + (56 - r) * k;
    if (r >= 22) rect(bx, by, k, k, C64[1]);
    else if (i < 4) for (const [dx, dy] of [[0, -1], [0, 1], [-1, 0], [1, 0]]) rect(bx + dx * k, by + dy * k, k, k, C64[13]);
    else rect(bx, by, k, k, C64[13]);
  }
  for (let i = 28; i < 78; i++) if ((i < 44 || i > 66) && (i + Math.floor(t * 7)) % 7 < 2) rect(x + i * k, y + 30 * k, k, k, C64[13]);      // the surface running, clear of the brain
  if (laugh) evSprite(x + 33 * k, y + (28 - (Math.floor(t * 12) & 1)) * k, GENIUS_HA, k);
  if (V) {                                              // the monitors: the wave leaving the chip; the chosen modulator's frames
    let pk = 1e-4; for (let i = 0; i < 64; i++) pk = Math.max(pk, Math.abs(V[EV.WAV + i]));
    for (let i = 0; i < 10; i++) rect(x + (10 + i) * k, y + (48 - Math.round(V[EV.WAV + Math.floor(i * 6.3)] / pk * 2.4)) * k, k, k, C64[13]);
    const o = EV.HEAD + evMod * EV.MODN, now = Math.max(0, V[o]), f0 = Math.max(0, Math.min(EV.FR - 10, now - 5));
    for (let i = 0; i < 10; i++) { const u = V[o + 4 + f0 + i] / (V[o + 1] > 0 ? 24 : 1); rect(x + (86 + i) * k, y + (48 - Math.round(Math.max(-1, Math.min(1, u)) * 2.4)) * k, k, k, f0 + i === now ? C64[1] : C64[13]); }
    if (playing) for (const mx of [10, 86]) rect(x + (mx + (beat & 3) * 3) * k, y + 51 * k, 2 * k, k, C64[1]);
  }
}
// a sprite of rows (genius.js) with its corner at cell cx, cy; flipped left to right, or every colour but its outline one tint
function evPix(ox, oy, k, cx, cy, S, flip, tint) {
  const w = S[0].length;
  S.forEach((row, j) => { for (let i = 0; i < w; i++) { const ch = row[flip ? w - 1 - i : i]; if (ch !== ".") rect(ox + (cx + i) * k, oy + (cy + j) * k, k, k, tint && ch !== "0" ? tint : C64[parseInt(ch, 16)]); } });
}
function evLine(ox, oy, k, x0, y0, x1, y1, c) {         // a line of cells
  const dx = Math.abs(x1 - x0), dy = -Math.abs(y1 - y0), sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
  for (let e = dx + dy; ;) {
    rect(ox + x0 * k, oy + y0 * k, k, k, c);
    if (x0 === x1 && y0 === y1) break;
    const e2 = 2 * e;
    if (e2 >= dy) { e += dy; x0 += sx; }
    if (e2 <= dx) { e += dx; y0 += sy; }
  }
}
// The room under the machine (docs/DEVICES-PLAN.md 7.3), at k dots a cell with the machine's corner at x, y: as
// EvilGenius's own rooms draw it (core/ui/ui_room.c and ui_idle.c): the girder, the lift's shaft at its right, a
// platform a note (cyan on blue, white while it sounds, a chord's other notes thin lines under it), the agent, and the
// bolt from under the computer with its burst where it lands. Where everything is, the engine works out (core/evil.c
// ev_room, S.evview from EV.ROOM): the page only draws it. robots: the two patrol robots as well (the large view)
const EVR = { FLOOR: 104, X0: 1, X1: 80, SHAFT: 90, PH: 15, H: 108 };   // the girder's top, the agent's run (his left), the shaft, a note's highest
function evRoom(x, y, k, V, robots) {
  const F = EVR.FLOOR, { clk, fps } = evClock(V), sec = clk / fps, u = sec % 11, R = EV.ROOM;
  const px = (a) => EVR.X0 + a * (EVR.X1 - EVR.X0), ph = (h) => F - Math.round(h * EVR.PH);
  for (let gx = 0; gx < 88; gx += 8) evSprite(x + gx * k, y + F * k, FLOOR, k);
  for (let yy = 89; yy < F + 4; yy += 2) for (const [rx, c] of [[0, 11], [9, 11], [1, 12], [10, 12]]) rect(x + (EVR.SHAFT + rx) * k, y + (yy + (c === 12)) * k, k, k, C64[c]);
  evPix(x, y, k, EVR.SHAFT + 1, 90 + Math.round(5 * (1 - Math.cos(2 * Math.PI * 2 * u / 11))), LIFT);     // the lift riding its shaft, twice a loop
  rect(x + (EVR.SHAFT + 1) * k, y + F * k, 8 * k, k, C64[11]);
  if (!V) { evPix(x, y, k, EVR.X1, F - 16, AGENT[0], true); return; }
  for (let i = 0; i < Math.min(EV.RNP, V[R + 8]); i++) {      // the notes of this bar
    const q = R + EV.RHEAD + i * EV.RPLAT, x0 = Math.round(px(V[q])), w = Math.max(5, Math.round(px(V[q + 1])) + 8 - x0), py = ph(V[q + 2]), lit = V[q + 3] > 0;
    const hi = lit ? C64[1] : C64[3], lo = lit ? C64[15] : C64[6];
    for (let j = 0; j < 3; j++) if (V[q + 4 + j] >= 0) rect(x + x0 * k, y + ph(V[q + 4 + j]) * k, Math.min(5, w) * k, k, lo);
    rect(x + x0 * k, y + py * k, w * k, k, hi); rect(x + x0 * k, y + (py + 1) * k, w * k, k, lo);
  }
  if (V[R + 6] >= 0) {                                  // a new note's bolt, lit a quarter of a second, flickering, and where it lands
    const f = Math.floor(V[R + 6] * 30), tx = Math.round(px(V[R + 7])) + 4, seed = ((V[2] | 0) * 7 + f) >>> 0, c = f & 1 ? C64[1] : C64[7];
    let bx0 = 50, by0 = 86;
    for (let i = 1; i <= 3; i++) {
      const bx = 50 + Math.trunc((tx - 50) * i / 3) + (i < 3 ? evIh(i, seed) % 9 - 4 : 0), by = 86 + Math.trunc((F - 1 - 86) * i / 3);
      evLine(x, y, k, bx0, by0, bx, by, c); bx0 = bx; by0 = by;
    }
    rect(x + (tx - 3) * k, y + (F - 1) * k, 7 * k, k, C64[7]);
    rect(x + (tx - 4) * k, y + (F - 3) * k, k, k, C64[1]); rect(x + (tx + 4) * k, y + (F - 3) * k, k, k, C64[1]); rect(x + tx * k, y + (F - 4) * k, k, k, C64[7]);
  }
  let ax = Math.round(px(V[R])), feet = ph(V[R + 1]) - Math.round(V[R + 2] * 16), pose = V[R + 3] | 0;
  if (robots) for (let r = 0; r < 2; r++) {             // the patrol robots, to and fro; the agent somersaults one he meets on the girder
    const w = 2 * Math.PI * (2 + r) * u / 11 + r * 1.7, rx = [27, 64][r] - 5 + Math.floor(9 * Math.sin(w) + 0.5), dx = (ax + 4) - (rx + 5);
    evPix(x, y, k, rx, F - 12, ROBOT[(Math.floor(u * 4) + r) % 2], Math.cos(w) < 0);
    if (V[R + 1] === 0 && pose !== 0 && Math.abs(dx) < 13) { const q = dx / 13; feet = F - Math.round(15 * (1 - q * q)); pose = Math.abs(dx) < 13 * 2 / 3 ? 4 : 2; }
  }
  const S = AGENT[pose] || AGENT[0], sx = ax + ((9 - S[0].length) >> 1), sy = feet - S.length - (pose === 4 ? 4 : 0), face = V[R + 4] > 0;
  if (V[R + 5] > 0 && Math.floor(sec * 30) & 1) evPix(x, y, k, ax, feet - 16, AGENT_ZAP);      // caught by the bolt: to the bone
  else evPix(x, y, k, sx, sy, S, face, V[R + 5] > 0 ? C64[7] : null);
}
// a modulator's frames as stairs: n frames across, a tick a frame along the foot, the frame being played bright
function evStairs(x, y, w, h, V, k, n, c, names) {
  const o = EV.HEAD + k * EV.MODN, fw = Math.floor(w / n), now = V ? V[o] : -1, pitch = V && V[o + 1] > 0;
  const f0 = now < 0 || n >= EV.FR ? 0 : Math.max(0, Math.min(EV.FR - n, now - (n >> 2)));
  let pk = pitch ? 12 : 1;
  if (V && pitch) for (let i = 0; i < n; i++) pk = Math.max(pk, Math.abs(V[o + 4 + f0 + i]));
  for (let i = 0; i < n; i++) {
    const v = V ? V[o + 4 + f0 + i] / pk : 0, u = (v + 1) / 2, yy = y + h - 4 - Math.round(Math.max(0, Math.min(1, u)) * (h - (names ? 14 : 7))), on = f0 + i === now;
    rect(x + i * fw, yy, fw - 1, y + h - 3 - yy, fade(c, on ? 0.6 : 0.25)); rect(x + i * fw, yy, fw - 1, fw < 8 ? 1 : 2, on ? INK : c);
    rect(x + i * fw, y + h - 2, 1, 2, on ? INK : GREY);
    if (names && pitch && fw >= 8) text(x + i * fw + 1, y + 1, NOTES[(((V[4] >= 0 ? V[4] : 60) + Math.round(V[o + 4 + f0 + i])) % 12 + 12) % 12], on ? INK : DIM);
  }
}
const evRange = (v) => { const d = v * 2 - 1, a = Math.abs(d), r = a >= 0.665 ? 3 : a >= 0.335 ? 2 : a > 0.001 ? 1 : 0; return d < 0 ? -r : r; };   // a chord's octaves on a pitch from DEPTH, as core/evil.c ev_range
const evOwnLen = (B, k) => { const n = B[k * EV.OWNN + EV.OLEN] | 0; return n < 1 ? 16 : Math.min(16, n); };   // as core/evil.h reads it: never drawn, all sixteen
// OWN drawn on its sixteen steps: drag in a column for that step; the marks at its foot are LENGTH (the line) and LOOP (the flag)
function evOwnEdit(x, y, w, h, k, c, big) {
  const ox = OX;                                        // (kept: a press and a drag come between pictures, when OX is not this view's)
  const B = evBlob(), b0 = k * EV.OWNN, len = evOwnLen(B, k), loop = Math.max(1, Math.min(len, (B[b0 + EV.OLOOP] | 0) || 1)), sw = Math.floor(w / 16), mid = y + Math.floor((h - 10) / 2);
  const pitch = evPitch(val(par.get(EV.PAL(k, 1)))), col = (mx) => Math.max(0, Math.min(15, Math.floor((mx - x) / sw))), at = (my) => Math.max(-100, Math.min(100, Math.round((mid - my) / ((h - 10) / 2) * 100)));
  const put = (i, v) => evBlobSet(b0 + i, pitch ? Math.round(Math.round(v * 24 / 100) * 100 / 24) : v);
  hit(x, y, w, h - 10, { tip: "Your own shape: drag in a column for that step's value" + (pitch ? ", in semitones" : ""), start: () => { put(col(mouse.x - ox), at(mouse.y)); return 0; }, drag: () => put(col(mouse.x - ox), at(mouse.y)) });
  rect(x, mid, w, 1, GREY);
  for (let i = 0; i < 16; i++) {
    const v = B[b0 + i] | 0, hh = Math.round(v / 100 * (h - 10) / 2), on = i < len;
    if (on) fillr(x + i * sw + 1, hh >= 0 ? mid - hh : mid, sw - 2, Math.max(1, Math.abs(hh)), fade(c, 0.7));
    else rect(x + i * sw + 1, hh >= 0 ? mid - hh : mid, sw - 2, Math.max(1, Math.abs(hh)), GREY);
    if (big && on) text(x + i * sw + 2, y + 1, String(pitch ? Math.round(v * 24 / 100) : v), DIM);
  }
  const fy = y + h - 9, lx = x + len * sw, fx = x + (loop - 1) * sw;
  hit(lx - 4, fy, 9, 9, { tip: "LENGTH: " + len + " steps. Drag across", start: () => 0, drag: () => { const n = Math.max(1, Math.min(16, Math.round((mouse.x - ox - x) / sw))); evBlobSet(b0 + EV.OLEN, n); if (loop > n) evBlobSet(b0 + EV.OLOOP, n); } });
  rect(lx, y, 1, h - 1, INK); fillr(lx - 3, fy + 2, 7, 7, INK);
  hit(fx, fy, 9, 9, { tip: loop > 1 ? "LOOP: from step " + loop + ", after the steps before it play once. Drag across" : "LOOP: all of it, round and round. Drag across to loop from a later step", start: () => 0, drag: () => evBlobSet(b0 + EV.OLOOP, Math.max(1, Math.min(len, col(mouse.x - ox) + 1))) });
  rect(fx, fy, 1, 9, c); fillr(fx + 1, fy, 6, 5, c);
}
function evLbtn(x, y, w, label, on, c, o) {              // a value chosen from a list that pops up: its name, and the mark that it opens
  button(x, y, w, 11, (ink) => { text(x + 3, y + 2, fitw(label, w - 12), ink); for (let i = 0; i < 3; i++) rect(x + w - 9 + i, y + 4 + i, 5 - 2 * i, 1, ink); }, on, o, c);
}
function evBits(x, y, labels, bits, c, w, tip, set) {   // the chip's bits as buttons: light more than one and the chip combines them
  labels.forEach((l, i) => button(x + i * (w + 1), y, w, 11, l, (bits >> i) & 1, { tip: tip(l, (bits >> i) & 1), click: () => set(bits ^ (1 << i)) }, c));
}
function evOscWave(x, y, w, h, bits, pw, c) {           // an oscillator's wave bits drawn over one another, noise as specks
  if (!bits) { for (let k = 0; k < w; k += 4) rect(x + k, y + (h >> 1), 2, 1, GREY); return; }
  if (bits & 1) curve(x, y, w, h, (u) => 1 - 4 * Math.abs(((u * 2) % 1) - 0.5), c);
  if (bits & 2) curve(x, y, w, h, (u) => ((u * 2) % 1) * 2 - 1, c);
  if (bits & 4) curve(x, y, w, h, (u) => ((u * 2) % 1) < pw ? 0.85 : -0.85, c);
  if (bits & 8) for (let k = 0; k < w; k += 2) rect(x + k, y + ((k * 2654435761 + (performance.now() / 60 | 0)) >>> 0) % h, 1, 1, c);
}
function evFilterCurve(x, y, w, h, bits, cut, res, c) {  // the filter's bits as the curve they make; LP + HP the notch
  if (!bits) { rect(x, y + (h >> 1), w, 1, c); return; }
  curve(x, y, w, h, (u) => {
    const f = (u - cut) * 3; let g = 0;
    if (bits & 1) g = Math.max(g, f < 0 ? 1 : 1 - 2.2 * f);
    if (bits & 4) g = Math.max(g, f > 0 ? 1 : 1 + 2.2 * f);
    if (bits & 2) g = Math.max(g, 1 - 2.2 * Math.abs(f));
    return Math.max(-1, Math.min(1, g * 1.4 - 0.9 + res * 0.6 * Math.exp(-f * f * 30)));
  }, c);
}
function drawEvil(x, y) {
  const P = (i) => par.get(i), V = S.evview, K = (id, kx, ky, l, cw = 37) => knobCell(2, P(id), kx, ky, l, cw), Y = (k) => y + k - 3;
  if (!P(EV.LEVEL)) return;
  const GN = ACC.ok, DV = ACC.dev, O = ACC.fx, YE = ACC.clip;
  // PAL: the machine, the clock, then the chosen modulator
  let sx = x;
  section(sx, y, 282, "PAL", GN);
  text(sx + 24, y, "CLOCK", DIM); choice(sx + 56, y - 2, 72, 2, P(EV.CLOCK), ["50", "X2", "X4"], GN);      // (in the head: the machine and its room take the column)
  well(sx, Y(13), 104, EVR.H + 4, GN); evMachine(sx + 2, Y(15), 1, V); evRoom(sx + 2, Y(15), 1, V, false);
  hit(sx, Y(13), 104, EVR.H + 4, { tip: "The Evil Genius: the SID chip's brain. Its liquid boils by PAL's frame clock; it laughs while a note sounds; the left screen is the wave leaving the chip, the right one modulator " + (evMod + 1) });
  const x0 = sx + 110, k = evMod, w = val(P(EV.PAL(k, 0))), to = val(P(EV.PAL(k, 1))), chord = w >= 8, own = w === 7;
  ["1", "2", "3"].forEach((l, i) => button(x0 + i * 15, Y(13), 14, 11, l, i === evMod, { tip: "PAL " + l + ": " + EV_WAVEW[val(P(EV.PAL(i, 0)))].toLowerCase() + " to " + EV_TO[val(P(EV.PAL(i, 1)))].toLowerCase(), click: () => { evMod = i; } }, GN));
  text(x0 + 54, Y(15), "TO", DIM);
  evLbtn(x0 + 68, Y(13), 70, EV_TO[to], false, GN, { tip: "What PAL " + (k + 1) + " moves: " + EV_TO[to] + ". Click to choose", click: () => openMenu(mouse.x, mouse.y, "PAL " + (k + 1) + " TO", EV_TO.map((nm, i) => ({ label: nm, on: i === to, pick: () => setInt(2, P(EV.PAL(k, 1)), i) }))) });
  well(x0, Y(25), 172, 39, GN);
  if (own) evOwnEdit(x0 + 2, Y(26), 168, 38, k, GN, false);
  else {
    evStairs(x0 + 2, Y(26), 168, 38, V, k, 24, GN, false);
    pad2(x0 + 2, Y(26), 168, 38, 2, P(EV.PAL(k, 2)), P(EV.PAL(k, 3)), "PAL " + (k + 1) + "'s frames as steps, the one being played bright. Drag across for SPEED, up and down for " + (chord && evPitch(to) ? "RANGE" : "DEPTH"));
  }
  text(x0, Y(69), "SHAPE", DIM);
  evLbtn(x0 + 32, Y(67), 46, chord ? "--" : EV_WAVE[w], !chord, GN, { tip: "A shape: " + EV_WAVE.slice(0, 8).join(", ") + ". OWN is one you draw on the stairs. Click to choose", click: () => openMenu(mouse.x, mouse.y, "SHAPE", EV_WAVE.slice(0, 8).map((nm, i) => ({ label: nm, on: i === w, tip: EV_WAVEW[i], pick: () => setInt(2, P(EV.PAL(k, 0)), i) }))) });
  text(x0 + 86, Y(69), "CHORD", DIM);
  evLbtn(x0 + 120, Y(67), 46, chord ? EV_WAVE[w] : "--", chord, GN, { tip: "A chord: its notes one after another, a step each. Click to choose", click: () => openMenu(mouse.x, mouse.y, "CHORD", EV_WAVE.slice(8).map((nm, i) => ({ label: nm, on: i + 8 === w, tip: EV_WAVEW[i + 8] + ": " + EV_CHORDS[i].join(" "), pick: () => setInt(2, P(EV.PAL(k, 0)), i + 8) }))) });
  K(EV.PAL(k, 2), x0, Y(80), "SPEED", 43); if (chord && evPitch(to)) { const dp = P(EV.PAL(k, 3)), r = evRange(dp.v); knobCell(2, { ...dp, text: r ? (r > 0 ? "UP " : "DOWN ") + Math.abs(r) : "OFF" }, x0 + 43, Y(80), "RANGE", 43); } else K(EV.PAL(k, 3), x0 + 43, Y(80), "DEPTH", 43); K(EV.PAL(k, 4), x0 + 86, Y(80), "PHASE", 43); K(EV.PAL(k, 5), x0 + 129, Y(80), "FADE", 43);
  text(x0, Y(119), "TRIG", DIM); choice(x0 + 26, Y(117), 112, 2, P(EV.PAL(k, 6)), ["FREE", "NOTE", "ONCE", "HOLD"], GN);
  // OSC: the three oscillators' waves side by side, the chosen one framed; S or R where one syncs or rings the next
  sx += 291; section(sx, y, 150, "OSC", DV);
  for (let n = 0; n < 3; n++) {
    const wx = sx + n * 51, me = n === evOsc, b = EV_BITS[val(P(EV.OSC(n, 0)))], md = val(P(EV.OSC(n, 4)));
    well(wx, Y(13), 48, 38, me ? INK : GREY); evOscWave(wx + 10, Y(17), 35, 30, b, P(EV.OSC(n, 3)).v, me ? DV : DIM);
    fillr(wx, Y(13), 8, 9, me ? DV : GREY); text(wx + 2, Y(14), String(n + 1), PAPER);
    if (md) { text(wx + 2, Y(41), md === 1 ? "S" : md === 2 ? "R" : "SR", EV_PK); for (const [dx, dy] of [[-1, 0], [-2, -1], [-2, 1], [-3, -2], [-3, 2]]) rect(wx + dx, Y(44) + dy, 1, 1, EV_PK); }
    if (me) pad2(wx, Y(13), 48, 38, 2, P(EV.OSC(n, 3)), P(EV.OSC(n, 1)), "Oscillator " + (n + 1) + ": " + P(EV.OSC(n, 0)).text + ". Drag across for WIDTH, up and down for COARSE");
    else hit(wx, Y(13), 48, 38, { tip: "Oscillator " + (n + 1) + ": " + P(EV.OSC(n, 0)).text + ". Click to show it", click: () => { evOsc = n; } });
  }
  const ob = EV_BITS[val(P(EV.OSC(evOsc, 0)))], om = val(P(EV.OSC(evOsc, 4))), by = (evOsc + 2) % 3 + 1;
  text(sx, Y(54), "WAVE", DIM);
  evBits(sx, Y(64), ["TRI", "SAW", "PUL", "NOI"], ob, DV, 22, (l, on) => "Oscillator " + (evOsc + 1) + "'s " + l + " bit, " + (on ? "lit" : "off") + ". Light more than one and the chip combines them; noise puts the others out", (nb) => setInt(2, P(EV.OSC(evOsc, 0)), EV_OFBITS(nb & 8 && !(ob & 8) ? 8 : nb & 7)));
  text(sx + 97, Y(54), "BY OSC " + by, DIM);
  evBits(sx + 97, Y(64), ["SYNC", "RING"], om, EV_PK, 26, (l, on) => l + " by oscillator " + by + ", " + (on ? "on" : "off") + (l === "RING" ? ": rings on its triangle" : ": begins again with it"), (nb) => setInt(2, P(EV.OSC(evOsc, 4)), nb & 3));
  K(EV.OSC(evOsc, 1), sx, Y(78), "COARSE"); K(EV.OSC(evOsc, 2), sx + 37, Y(78), "FINE"); K(EV.OSC(evOsc, 3), sx + 74, Y(78), "WIDTH"); K(EV.DETUNE, sx + 111, Y(78), "DETUNE");
  // FILTER: the curve the bits make, the bits, and which oscillators pass through it
  sx += 159; section(sx, y, 130, "FILTER", O);
  const mode = val(P(EV.MODE)), fin = val(P(EV.IN));
  well(sx, Y(13), 130, 40, O); evFilterCurve(sx + 1, Y(14), 128, 38, mode, P(EV.FREQ).v, P(EV.RES).v, O); text(sx + 3, Y(15), String(val(P(EV.FREQ))), INK);
  pad2(sx, Y(13), 130, 40, 2, P(EV.FREQ), P(EV.RES), "The filter: " + P(EV.MODE).text + ". Drag across for FREQ, up and down for RES");
  evBits(sx, Y(57), ["LP", "BP", "HP"], mode, O, 20, (l, on) => "The filter's " + l + " bit, " + (on ? "lit" : "off") + ". LP and HP together are the notch; none, no filter", (nb) => setInt(2, P(EV.MODE), nb));
  text(sx + 72, Y(59), "IN", DIM);
  evBits(sx + 86, Y(57), ["1", "2", "3"], fin, O, 13, (l, on) => "Oscillator " + l + (on ? " passes through the filter" : " goes round it"), (nb) => setInt(2, P(EV.IN), nb));
  K(EV.FREQ, sx, Y(72), "FREQ", 32); K(EV.RES, sx + 32, Y(72), "RES", 32); K(EV.FENV, sx + 64, Y(72), "ENV", 32); K(EV.KEY, sx + 96, Y(72), "KEY", 32);
  text(sx, Y(114), "CHIP", DIM); choice(sx + 26, Y(112), 70, 2, P(EV.CHIP), ["6581", "8580"], O);
  // ENV: the chip's three envelopes and the filter's, a tab each
  sx += 139; section(sx, y, 104, "ENV", YE);
  ["1", "2", "3", "FILTER"].forEach((l, i) => button(sx + [0, 15, 30, 45][i], Y(13), i < 3 ? 14 : 40, 11, l, i === evEnv, { tip: i < 3 ? "The chip's envelope " + l + ", for oscillator " + l : "The filter's envelope, a software one: the chip has none", click: () => { evEnv = i; } }, YE));
  const ids = evEnv < 3 ? [0, 1, 2, 3].map((f) => EV.ENV(evEnv, f)) : [EV.FA, EV.FD, EV.FS, EV.FR], ps = ids.map(P);
  well(sx, Y(26), 104, 34, YE); envPic(sx + 1, Y(27), 102, 32, ps[0].v, ps[1].v, ps[2].v, ps[3].v, null, 2, ps);
  ["A", "D", "S", "R"].forEach((l, i) => K(ids[i], sx + i * 26, Y(64), l, 26));
  if (evEnv === 0) numCell(2, P(EV.RESTART), sx, Y(103), 60, "RESTART", YE);
  if (evEnv === 1 || evEnv === 2) { const lp = P(evEnv === 1 ? EV.LINK2 : EV.LINK3), on = val(lp) > 0; button(sx + 64, Y(107), 40, 11, "LINK", on, { tip: "Envelope " + (evEnv + 1) + (on ? " follows envelope 1. Click to give it its own" : " is its own. Click for it to follow envelope 1"), click: () => setInt(2, lp, on ? 0 : 1) }, YE); }
  if (evEnv === 3) K(EV.FENV, sx + 64, Y(98), "ENV", 40);
  // VOICE
  sx += 113; section(sx, y, 111, "VOICE", EV_VI);
  choice(sx, Y(13), 70, 2, P(EV.VMODE), ["POLY", "MONO"], EV_VI);
  K(EV.UNISON, sx, Y(27), "UNISON"); K(EV.UDET, sx + 37, Y(27), "DETUNE"); K(EV.SPREAD, sx + 74, Y(27), "SPREAD");
  K(EV.PORTA, sx, Y(65), "PORTA"); K(EV.VEL, sx + 37, Y(65), "VEL"); K(EV.LEVEL, sx + 74, Y(65), "LEVEL");
  text(sx, Y(108), "GLIDE", DIM); choice(sx + 34, Y(106), 76, 2, P(EV.GLIDE), ["ALL", "LEGATO"], EV_VI);
}
// The large view: the machine and its room at two dots a cell, the patrol robots in the room too; the frames, a row a
// modulator, 48 across, a chord's notes named over them and OWN drawn with room; the chip: its oscillators, which pass
// the filter, and its registers as the newest voice last wrote them, a number bright in the frame it changed
function drawEvilBig(x, top, Wd, h) {
  const P = (i) => par.get(i), V = S.evview, GN = ACC.ok, DV = ACC.dev, O = ACC.fx, cols = [GN, DV, EV_PK];
  if (!P(EV.LEVEL)) return;
  const m = Wd >= 222 + 240 + 24 + 300 && h >= 2 * EVR.H + 30 ? 2 : 1, mw = 102 * m;   // the machine and its room at two dots a cell when the frames and the chip (300 at the right) still fit, else at one
  well(x + 2, top + 2, mw, EVR.H * m + 4, GN); evMachine(x + 4, top + 4, m, V); evRoom(x + 4, top + 4, m, V, true);
  const clk = ["50", "100", "200"][val(P(EV.CLOCK))], ty = top + EVR.H * m + 12;
  if (m === 2) text(x + 4, ty, "CLOCK " + clk + " A SECOND    FRAME " + (V ? V[1] : 0), DIM);
  else { text(x + 4, ty, "CLOCK " + clk + " A SECOND", DIM); text(x + 4, ty + 10, "FRAME " + (V ? V[1] : 0), DIM); }
  const fx = x + mw + 18, fw = Math.max(240, Math.min(560, Wd - mw - 18 - 24 - 300)), rh = Math.max(46, Math.min(70, Math.floor((h - 40) / 3)));
  const head = "THE FRAMES: WHAT THE BRAIN WRITES TO THE CHIP, A COLUMN A FRAME";
  text(fx, top + 4, tw(head) <= fw ? head : "THE FRAMES, A COLUMN A FRAME", DIM);
  for (let k = 0; k < 3; k++) {
    const w = val(P(EV.PAL(k, 0))), to = val(P(EV.PAL(k, 1))), c = cols[k], ry = top + 16 + k * (rh + 6), own = w === 7;
    const sub = own ? "YOUR SHAPE, " + evOwnLen(evBlob(), k) + " STEPS" : P(EV.PAL(k, 2)).text + " A STEP, " + P(EV.PAL(k, 6)).text;
    text(fx, ry, (k + 1) + "  " + EV_WAVE[w] + "  >  " + EV_TO[to], c); text(fx + fw - tw(sub), ry, sub, DIM);
    hit(fx, ry, 120, 9, { tip: "Show PAL " + (k + 1) + " in the rack", click: () => { evMod = k; } });
    well(fx, ry + 10, fw, rh - 12, c);
    if (own) evOwnEdit(fx + 1, ry + 11, fw - 2, rh - 13, k, c, true);
    else { evStairs(fx + 1, ry + 11, fw - 2, rh - 13, V, k, 48, c, true); pad2(fx + 1, ry + 11, fw - 2, rh - 13, 2, P(EV.PAL(k, 2)), P(EV.PAL(k, 3)), "PAL " + (k + 1) + ". Drag across for SPEED, up and down for DEPTH"); }
  }
  // the chip
  const cx = fx + fw + 24, mode = val(P(EV.MODE)), fin = val(P(EV.IN));
  text(cx, top + 4, "THE CHIP", DIM);
  for (let n = 0; n < 3; n++) {
    const oy = top + 16 + n * 27, b = EV_BITS[val(P(EV.OSC(n, 0)))];
    fillr(cx, oy, 62, 23, OFF); box(cx, oy, 62, 23, DV); text(cx + 3, oy + 2, String(n + 1), DV); evOscWave(cx + 14, oy + 3, 44, 17, b, P(EV.OSC(n, 3)).v, DV);
    const through = (fin >> n) & 1 && mode, ly = oy + 11;
    rect(cx + 62, ly, through ? 20 : 138, 1, through ? DV : fade(DV, 0.6));
    if (through) rect(cx + 82, Math.min(ly, top + 40), 1, Math.abs(ly - (top + 40)) + 1, DV);
    else rect(cx + 200, Math.min(ly, top + 62), 1, Math.abs(ly - (top + 62)) + 1, fade(DV, 0.6));
  }
  const flx = cx + 104;
  fillr(flx, top + 18, 74, 44, OFF); box(flx, top + 18, 74, 44, O); text(flx + 3, top + 20, "FILTER " + P(EV.MODE).text, O); evFilterCurve(flx + 3, top + 30, 68, 30, mode, P(EV.FREQ).v, P(EV.RES).v, O);
  rect(cx + 82, top + 40, flx - cx - 82, 1, DV);
  const vx = cx + 226;
  fillr(vx, top + 34, 54, 39, OFF); box(vx, top + 34, 54, 39, EV_VI); text(vx + 3, top + 36, "VOLUME", EV_VI); text(vx + 16, top + 48, "15", INK, 2);
  rect(flx + 74, top + 44, vx - flx - 74, 1, O); rect(cx + 200, top + 62, vx - cx - 200, 1, fade(DV, 0.6));
  text(cx, top + 106, "REGISTERS, AS LAST WRITTEN", DIM);
  const R = (i) => V ? V[EV.REGS + i] | 0 : 0, age = (i) => V ? V[EV.REGS + 25 + i] : 255, hx = (v, n) => v.toString(16).toUpperCase().padStart(n, "0");
  const rows = [0, 1, 2].map((n) => ["OSC " + (n + 1), [["FREQ", hx(R(n * 7) | R(n * 7 + 1) << 8, 4), [n * 7, n * 7 + 1]], ["PW", hx(R(n * 7 + 2) | (R(n * 7 + 3) & 15) << 8, 3), [n * 7 + 2, n * 7 + 3]],
    ["CTL", hx(R(n * 7 + 4), 2), [n * 7 + 4]], ["AD", hx(R(n * 7 + 5), 2), [n * 7 + 5]], ["SR", hx(R(n * 7 + 6), 2), [n * 7 + 6]]]]);
  rows.push(["FILTER", [["CUT", hx((R(21) & 7) | R(22) << 3, 3), [21, 22]], ["RES", hx(R(23) >> 4, 1), [23]], ["IN", hx(R(23) & 7, 1), [23]], ["MODE", hx(R(24) >> 4 & 7, 1), [24]], ["VOL", hx(R(24) & 15, 1), [24]]]]);
  rows.forEach(([nm, cells], r) => {
    const ry = top + 118 + r * 12; let xx = cx + 44;
    text(cx, ry, nm, r === 3 ? O : DV);
    cells.forEach(([l, v, regs], i) => { const hot = V && V[0] > 0 && regs.some((q) => age(q) < 1); text(xx, ry, l, DIM); text(xx + tw(l) + 4, ry, v, hot ? INK : DIM); xx += [66, 54, 44, 50, 40][i]; });
  });
  if (!V || !(V[0] > 0)) {                              // the state drawn; what to do is the Info box's (review H)
    text(cx, top + 170, "NOTHING SOUNDS", DIM);
    hit(cx, top + 114, 330, 64, { tip: "The chip's registers: nothing sounds now. Play a note to see them written" });
  }
}
const isQuartet = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "quartet"; };
const PANELS = {
  sub: { w: 706, draw: (x, y) => drawSub(x, y) }, fm: { w: 482, draw: (x, y) => drawFM(x, y) }, pluck: { w: 296, draw: (x, y) => drawPluck(x, y) },
  sampler: { w: 466, draw: (x, y) => drawSampler(x, y) }, drum: { w: 262, draw: (x, y) => drawDrum(x, y) },
  drive: { w: 112, draw: (x, y, dv, m) => drawDrive(x, y, dv, m) }, crush: { w: 112, draw: (x, y, dv, m) => drawCrush(x, y, dv, m) },
  filter: { w: 122, draw: (x, y, dv, m) => drawFilterIns(x, y, dv, m) }, comp: { w: 132, draw: (x, y, dv, m) => drawComp(x, y, dv, m) },
  eq: { w: 150, draw: (x, y, dv, m) => drawEq(x, y, dv, m) }, strip: { w: 142, draw: (x, y, dv, m) => drawPadStrip(x, y, dv, m) },
  chorusfx: { w: 124, draw: (x, y, dv, m) => drawChorusFx(x, y, dv, m) },
  delayfx: { w: 198, draw: (x, y, dv, m) => drawDelay(x, y, dv, m, "MIX") }, reverbfx: { w: 198, draw: (x, y, dv, m) => drawReverb(x, y, dv, m, 0, "MIX") },
  loop: { w: 250, draw: (x, y, dv, m) => drawLoop(x, y, dv, m) }, gate: { w: 160, draw: (x, y, dv, m) => drawGate(x, y, dv, m) },
  lofi: { w: 284, draw: (x, y, dv, m) => drawLofi(x, y, dv, m) }, multi: { w: 376, draw: (x, y) => drawMulti(x, y) }, zones: { w: 376, draw: (x, y) => drawZones(x, y) },
  ...Object.fromEntries(ECF.map((nm, k) => [nm, { w: ecfW(k) + ([3, 11, 16].includes(k) ? 14 : 0), draw: (x, y, dv, m) => drawEcf(k, x, y, dv, m) }])),
  tone: { w: 734, draw: (x, y) => drawTone(x, y) }, elasti: { w: 664, draw: (x, y) => drawElasti(x, y) },
  june: { w: 698, draw: (x, y) => drawJune(x, y) }, quartet: { w: 904, draw: (x, y) => drawQuartet(x, y) },
  waves: { w: 986, draw: (x, y) => drawWaves(x, y) },
  strum: { w: 1100, draw: (x, y) => drawStrum(x, y) },
  evil: { w: 829, draw: (x, y) => drawEvil(x, y) },
  monitor: { w: 146, draw: (x, y, dv, m) => drawMonitor(x, y, dv, m) }, transpose: { w: 96, draw: (x, y, dv, m) => drawTranspose(x, y, dv, m) },      // the MIDI effects (docs/DEVICES-PLAN.md 2.5, 2.6)
  scale: { w: 112, draw: (x, y, dv, m) => drawScale(x, y, dv, m) }, chance: { w: 96, draw: (x, y, dv, m) => drawChanceMfx(x, y, dv, m) },
  mono: { w: 96, draw: (x, y, dv, m) => drawMono(x, y, dv, m) }, harmonize: { w: 122, draw: (x, y, dv, m) => drawHarmonize(x, y, dv, m) },
  arp: { w: 370, draw: (x, y, dv, m) => drawArp(x, y, dv, m) }, repeat: { w: 176, draw: (x, y, dv, m) => drawRepeat(x, y, dv, m) },      // group 2 (DEVICES-PLAN.md 2.1 to 2.5)
  chord: { w: 130, draw: (x, y, dv, m) => drawChord(x, y, dv, m) }, randomnote: { w: 150, draw: (x, y, dv, m) => drawRandomNote(x, y, dv, m) },
  select: { w: 94, draw: (x, y, dv, m) => drawSelect(x, y, dv, m) },
  choralroot: { w: 430, draw: (x, y, dv, m) => drawChoralRoot(x, y, dv, m) }, rake: { w: 196, draw: (x, y, dv, m) => drawRake(x, y, dv, m) },      // group 5 (2.4, 2.7, 2.8)
  griii: { w: 250, draw: (x, y, dv, m) => drawGriii(x, y, dv, m) },
};
function panelOf(dev, m) {                             // { w, draw, name, plain } for a device of the project
  const y = dev && CAT.byType.get(dev.type), own = y && PANELS[y.panel];
  return own ? { ...own, name: y.name, plain: false } : { w: plainW(m), draw: drawPlain, name: y ? y.name : "UNKNOWN", plain: true };
}

// ---- FM TONE, FIZZ's four-operator FM voice (docs/M0-AUDIT.md 102). It has 115 values, as FIZZ has, so its panel is
// in two parts: at the left the algorithm, always in view (the four operators as boxes, each showing its ratio, a line
// from each one that shapes to the one it shapes, the ones that are heard filled); at the right one group of its values
// at a time, chosen by the words between them. Each group has its own picture. The ids are FIZZ's (QD_QP_*).
// TN_ALGO: algorithms 1 to 8 as the engine has them (tn_algo): for C, A, B1 and B2 which operators shape it (bit 0 C ..
// bit 3 B2); the one that feeds itself; the ones heard at each end of MIX.
const TN_ALGO = [[[6, 0, 8, 0], 1, 1, 4], [[2, 0, 8, 0], 3, 1, 4], [[2, 0, 2, 2], 1, 9, 4], [[2, 4, 8, 0], 3, 1, 4], [[2, 12, 0, 0], 2, 1, 2], [[10, 0, 10, 0], 1, 1, 4], [[2, 0, 8, 0], 1, 3, 12], [[2, 0, 0, 0], 2, 9, 4]];
const TN_TABS = [["ENV", "The two operator envelopes: A shapes operator A, B shapes B1 and B2"],
  ["FILTER", "The filter, its envelope, and the base-width filter"], ["AMP", "The level envelope, drive and the crusher"], ["LFO", "The three LFOs"], ["MOD", "Eight ways for a source to move a value"], ["VOICE", "Each operator's offset and which phases a note resets; voices, unison and glide"]];
let toneTab = 0;
// (Six groups, each drawn 336 to 364 wide in a device of one width: docs/M0-AUDIT.md 108. TONE's few values are VOICE's now.)
const isJune = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "june"; };
const isTone = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "tone"; };
// TN_LAY: where the Digitone's own diagrams stand each operator (docs/M0-AUDIT.md 105): for C, A, B1 and B2 a column
// and a row, modulators above what they shape, carriers at the foot with X and Y under them; and how many rows.
const TN_LAY = [[[[1, 2], [0, 1], [2, 1], [2, 0]], 3], [[[0, 1], [0, 0], [2, 1], [2, 0]], 2], [[[0, 1], [1, 0], [2, 1], [1, 1]], 2], [[[1, 3], [1, 2], [1, 1], [1, 0]], 4],
  [[[1, 2], [1, 1], [0, 0], [2, 0]], 3], [[[0, 1], [0, 0], [2, 1], [2, 0]], 2], [[[0, 1], [0, 0], [2, 1], [2, 0]], 2], [[[0, 1], [0, 0], [2, 1], [1, 1]], 2]];
// One wave of the sound as its values would make it, for the picture: the four operators in the algorithm's routing at
// their ratios, HARM's shaping, FEEDBACK, the two envelope levels as how deep A and B shape, MIX, then the filter. A
// likeness worked out in the page, not the engine's own arithmetic.
let toneWaveKey = "", toneWaveBuf = null;
function toneWave(P, algo) {
  const [mod, fb, ox, oy] = TN_ALGO[algo - 1], r = [1, 2, 3, 71].map((id) => parseFloat(P(id).text) || 1), ft = val(P(36));
  const key = [algo, ...r, P(4).v, P(6).v, P(7).v, P(15).v, P(19).v, ft, P(34).v].map((v) => Math.round(v * 500)).join(",");
  if (key === toneWaveKey) return toneWaveBuf;
  const W = 124, OS = 4, cyc = W * OS / 2, n = cyc * 3, out = new Float32Array(W), h = P(4).v * 2 - 1, lev = [0, P(15).v * 4, P(19).v * 4, P(19).v * 4], fbv = P(6).v * 1.6, mix = P(7).v;
  const shape = (ph, amt) => { if (amt < 0.01) return Math.sin(ph); const top = 1 + amt * 11; let v = 0; for (let k = 1; k < top + 1; k++) v += Math.sin(k * ph) / k * Math.min(1, top + 1 - k); return v * 0.75; };
  const amt = [h < 0 ? -h : 0, h > 0 ? h : 0, h > 0 ? h : 0, 0], o = [0, 0, 0, 0], was = [0, 0, 0, 0];
  const fc = 0.5 * 2 ** (P(34).v * 8), k = 1 - Math.exp(-TAU * fc / cyc);
  let l1 = 0, l2 = 0, pk = 0.02;
  for (let i = 0; i < n; i++) {
    const t = TAU * i / cyc;
    for (let q = 3; q >= 0; q--) {
      let m = q === fb ? fbv * (o[q] + was[q]) / 2 : 0;
      for (let j = 0; j < 4; j++) if (j !== q && ((mod[q] >> j) & 1)) m += o[j] * lev[j];
      was[q] = o[q]; o[q] = shape(t * r[q] + m, amt[q]);
    }
    let x = 0, yv = 0;
    for (let q = 0; q < 4; q++) { if ((ox >> q) & 1) x += o[q]; if ((oy >> q) & 1) yv += o[q]; }
    let v = (1 - mix) * x + mix * yv;
    if (ft === 1 || ft === 2 || ft === 3) { l1 += k * (v - l1); l2 += k * (l1 - l2); v = ft === 2 ? v - l1 : ft === 3 ? l2 : l1; }
    if (i >= cyc && (i - cyc) % OS === 0) { out[(i - cyc) / OS] = v; pk = Math.max(pk, Math.abs(v)); }
  }
  for (let i = 0; i < W; i++) out[i] *= 0.88 / pk;
  toneWaveKey = key; toneWaveBuf = out;
  return out;
}
// a value that is one of a few words: its name, the word, and a click that opens the list of them
function listCell(dv, p, x, y, w, label, col) {
  if (!p) return;
  if (lockStep >= 0 || mapping) return numCell(dv, p, x, y, w, label, col);
  const d = devAt(sel.t, dv), ty = d && CAT.byType.get(d.type), q = ty && ty.par.get(p.id), n = Math.round(p.max - p.min), cur = Math.round(p.v * n);
  const over = hit(x, y, w, 17, { tip: (label === p.label ? "" : p.label + ": ") + label + " " + p.text + ". Click to choose from a list",
    click: () => openMenu(mouse.x - 8, mouse.y + 6, label, Array.from({ length: n + 1 }, (_, i) => ({ label: q ? wordsOf(CAT, q, p.min + i) : String(p.min + i), on: i === cur, pick: () => { setPar(dv, p, n ? i / n : 0); say(label + " " + (q ? wordsOf(CAT, q, p.min + i) : p.min + i) + "."); } }))) });
  const v = fitv(p.text, w - 8);
  text(x, y, fitw(label, w - 1), over ? INK : DIM); text(x, y + 9, v, col);
  rect(x + tw(v) + 3, y + 11, 5, 1, over ? INK : DIM); rect(x + tw(v) + 4, y + 12, 3, 1, over ? INK : DIM); rect(x + tw(v) + 5, y + 13, 1, 1, over ? INK : DIM);      // a small arrowhead: it opens a list
  if (over) rect(x, y + 17, tw(v), 1, INK);
}
function drawTone(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t], A = level();
  if (!P(114)) return;
  const algo = Math.max(1, Math.min(8, val(P(0)))), [mod, fb, ox, oy] = TN_ALGO[algo - 1], opId = [1, 2, 3, 71], opNm = ["C", "A", "B1", "B2"], [lay, rows] = TN_LAY[algo - 1];
  // ---- the algorithm, as the Digitone draws it; under it the algorithm's number, the three ratios, and MIX
  section(x, y, 172, "ALGORITHM", ACC.dev);
  const BW = 28, BH = 11, mixv = P(7).v, bx = (i) => x + 28 + lay[i][0] * 44, by = (i) => y + 13 + Math.round(lay[i][1] * 47 / (rows - 1)), lc = fade(FG, 0.8), foot = y + 71;
  const b1 = val(P(3)), b2 = val(P(71)), nb = Math.round(P(3).max) + 1;      // RATIO B is one value, as FIZZ has it: B1's step times nineteen and B2's, B2 the fast hand
  const pairDrag = (hx, hy, hw, hh, what) => {
    let s1 = b1, s2 = b2;
    return hit(hx, hy, hw, hh, { tip: what + ": B2 " + P(71).text + ", B1 " + P(3).text + ". One value for the pair: drag up or down and B2 steps, B1 one step each time B2 comes round",
      start: () => b1 * nb + b2, drag: (d, v0) => { const v = Math.max(0, Math.min(nb * nb - 1, v0 + Math.round(-d.dy / 5))), n1 = Math.floor(v / nb), n2 = v % nb;
        if (n2 !== s2) send("w_set", sel.t, 2, 71, s2 = n2); if (n1 !== s1) send("w_set", sel.t, 2, 3, s1 = n1); } });
  };
  let lane = 0;
  const flow = (pts, k) => {                            // a line through those corners; a dot runs along it while the track sounds
    let span = 0;
    for (let i = 1; i < pts.length; i++) { const [ax, ay] = pts[i - 1], [qx, qy] = pts[i]; rect(Math.min(ax, qx), Math.min(ay, qy), Math.abs(qx - ax) + 1, Math.abs(qy - ay) + 1, lc); span += Math.abs(qx - ax) + Math.abs(qy - ay); }
    if (A <= 0.03 || !span) return;
    let q = (now / 22 + k * 9) % span;
    for (let i = 1; i < pts.length; i++) { const [ax, ay] = pts[i - 1], [qx, qy] = pts[i], l = Math.abs(qx - ax) + Math.abs(qy - ay);
      if (q <= l) { rect(Math.round(ax + Math.sign(qx - ax) * q) - 1, Math.round(ay + Math.sign(qy - ay) * q) - 1, 3, 3, c); return; } q -= l; }
  };
  for (let i = 0; i < 4; i++) for (let m = 0; m < 4; m++) if (i !== m && ((mod[i] >> m) & 1)) {      // each line: out of the foot of the one that shapes, into the head of the one shaped
    const sx = bx(m) + BW / 2, sy = by(m) + BH, tx = bx(i) + BW / 2, ty = by(i);
    if (sx === tx) flow([[sx, sy], [tx, ty - 1]], lane);
    else { const dir = Math.sign(tx - sx), my = ty - 4 - (lane % 3) * 3; flow([[sx + dir * 7, sy], [sx + dir * 7, my], [tx - dir * 7, my], [tx - dir * 7, ty - 1]], lane); }
    const ax = sx === tx ? tx : tx - Math.sign(tx - sx) * 7;
    rect(ax - 1, ty - 2, 3, 1, lc); rect(ax - 2, ty - 3, 5, 1, lc);
    lane++;
  }
  for (let i = 0; i < 4; i++) {
    const p = P(opId[i]), heard = ((ox | oy) >> i) & 1, far = heard && !((ox >> i) & 1) ? mixv : heard && !((oy >> i) & 1) ? 1 - mixv : 1;      // an end of MIX turned away from is fainter
    const X = bx(i), Y = by(i), what = "Operator " + opNm[i] + (heard ? ", heard at " + (((ox >> i) & 1) ? "X" : "Y") : ", which shapes another");
    const over = i < 2 ? turn(2, p, X, Y, BW, BH, what + ". Its ratio") : pairDrag(X, Y, BW, BH, what + ". RATIO B");
    if (heard) { fillr(X, Y, BW, BH, fade(c, 0.35 + 0.65 * far)); if (over) box(X, Y, BW, BH, INK); } else { fillr(X, Y, BW, BH, PAPER); box(X, Y, BW, BH, over ? c : FG); }
    text(X + ((BW - tw(opNm[i])) >> 1), Y + 2, opNm[i], heard ? PAPER : INK);
    if (heard) {                                        // what is heard goes down to X or to Y
      const end = (ox >> i) & 1 ? "X" : "Y", low = lay[i][1] === rows - 1, lx = low ? X + BW / 2 : X + BW + 6;
      if (low) flow([[lx, Y + BH], [lx, foot]], 5 + i); else flow([[X + BW, Y + 5], [lx, Y + 5], [lx, foot]], 5 + i);
      text(lx - 2, foot + 2, end, (end === "X" ? mixv < 0.5 : mixv >= 0.5) ? INK : DIM);
    }
    if (i === fb) {                                     // the one that feeds itself: a loop at its side, a dot going round it when FEEDBACK is up
      const fx = X - 7, fy = Y + 2, fv = P(6).v;
      box(fx, fy, 8, 7, fv > 0.01 ? c : GREY);
      if (fv > 0.01) { const q = Math.floor(now / (170 - fv * 120)) % 4; rect(fx + (q === 1 || q === 2 ? 5 : 0), fy + (q >= 2 ? 4 : 0), 3, 3, INK); }
    }
  }
  numCell(2, P(0), x, y + 84, 28, "ALGO", c, "", "Algorithm: which operators shape which, and which are heard. Eight of them");
  numCell(2, P(1), x + 30, y + 84, 42, "RATIO C", c); numCell(2, P(2), x + 74, y + 84, 42, "RATIO A", c);
  { const bo = pairDrag(x + 118, y + 84, 54, 24, "RATIO B");      // as the Digitone and FIZZ show the pair: B2, the one that steps first, on top; B1 under it
    text(x + 118, y + 84, "RATIO B", bo ? INK : DIM);
    text(x + 118, y + 92, P(71).text, c); text(x + 118 + 30, y + 92, "B2", bo ? INK : DIM);
    text(x + 118, y + 100, P(3).text, c); text(x + 118 + 30, y + 100, "B1", bo ? INK : DIM); }
  { const names = (bits) => opNm.filter((_, i) => (bits >> i) & 1).join("+") || "-", mx = x + 4 + Math.round(mixv * 163), mt = "MIX " + P(7).text;      // MIX: what is heard at X, at Y, and where it stands between them
    rect(x - 2, y + 109, 176, 1, fade(FG, 0.3));
    text(x, y + 112, "X " + names(ox), mixv < 0.5 ? INK : DIM); text(x + 172 - tw(names(oy) + " Y"), y + 112, names(oy) + " Y", mixv >= 0.5 ? INK : DIM);
    text(x + ((172 - tw(mt)) >> 1), y + 112, mt, c);
    rect(x + 4, y + 125, 164, 1, fade(FG, 0.6)); fillr(mx - 3, y + 122, 7, 7, c);
    pad2(x, y + 110, 172, 20, 2, P(7), null, "Mix " + P(7).text + ": between what is heard at X (" + names(ox) + ") and at Y (" + names(oy) + "). Drag across"); }
  x += 180;
  const K = (id, kx, ky, l, cw = 38) => knobCell(2, P(id), kx, ky, l || P(id).label, cw), N = (id, nx, ny, w = 44, l) => numCell(2, P(id), nx, ny, w, l || P(id).label, c);
  // ---- the wave: the sound itself while it plays, at rest the wave its values would make; and the three knobs that shape it most
  section(x, y, 124, "WAVE", ACC.ok);
  hit(x, y + 12, 124, 46, { tip: "The wave. While the track sounds, the sound itself; at rest, one made here from the algorithm, the ratios, HARM, FEEDBACK, the envelopes' levels, MIX and the filter: a likeness of what a note would be" });
  rect(x, y + 35, 124, 1, fade(FG, 0.25));
  if (A < 0.03 || !scope(x, y + 12, 124, 46, S.scope)) { const wv = toneWave(P, algo); plot(x, y + 12, 124, 46, (u) => wv[Math.min(123, Math.round(u * 123))]); }
  [[4, "HARM"], [6, "FEEDBK"], [5, "DETUNE"]].forEach(([id, l], i) => K(id, x + 2 + i * 40, y + 66, l, 40));
  x += 132;
  // ---- which group of values
  TN_TABS.forEach(([nm, tip], i) => button(x, y + i * 21 + 2, 44, 16, nm, toneTab === i, { tip: tip + (toneTab === i ? ". Shown now" : ". Click to show it"), click: () => { toneTab = i; } }, c));
  x += 54;
  const lfoWave = (w, u) => { const t = fr(u); return w === 0 ? 1 - 4 * Math.abs(t - 0.5) : w === 1 ? Math.sin(TAU * t) : w === 2 ? (t < 0.5 ? 1 : -1) : w === 3 ? 1 - 2 * t : w === 4 ? 2 * t - 1 : w === 5 ? 2 * Math.exp(-4 * t) - 1 : 2 * scene.hash(Math.floor(u * 8), 3, 7) - 1; };
  if (toneTab === 0) {                           // ENV: A and B, each a rise to its level and a fall to its end
    [[12, "ENV A", [28], ["A KEY"], ACC.clip], [16, "ENV B", [29, 72], ["B1 KEY", "B2 KEY"], ACC.fx]].forEach(([b, title, keys, kl, col], e) => {
      const sx = x + e * 168, at = P(b), de = P(b + 1), en = P(b + 2), lv = P(b + 3), dl = P(e ? 24 : 20);
      section(sx, y, 160, title, col);
      const ta = 0.02 + at.v * 0.3, td = 0.03 + de.v * 0.35, d0 = dl.v * 0.2;
      area(sx, y + 12, 160, 40, (u) => u < d0 ? 0 : (u - d0 < ta ? (u - d0) / ta : en.v + (1 - en.v) * Math.exp(-(u - d0 - ta) / td)) * Math.max(0.04, lv.v));
      rect(sx, y + 51, 160, 1, fade(FG, 0.5));
      grab(sx + Math.round((d0 + ta) * 159), y + 51 - Math.round(Math.max(0.04, lv.v) * 39), 2, at, lv, 160 * 0.3, 40, title + ". Drag across for its attack " + at.text + ", up and down for its level " + lv.text);
      grab(sx + Math.min(157, Math.round((d0 + ta + td * 2) * 159)), y + 51 - Math.round(en.v * Math.max(0.04, lv.v) * 39), 2, de, en, 160 * 0.35, 40, title + ". Drag across for its decay " + de.text + ", up and down for where it ends " + en.text);
      [[b, "ATK"], [b + 1, "DEC"], [b + 2, "END"], [b + 3, "LEVEL"]].forEach(([id, l], i) => K(id, sx + i * 40, y + 58, l, 40));
      [[e ? 24 : 20, "DELAY"], [e ? 25 : 21, "TRIG"], [e ? 26 : 22, "RESET"]].forEach(([id, l], i) => N(id, sx + i * 36, y + 94, 34, l));
      keys.forEach((id, i) => N(id, sx + 108, y + 94 + i * 18, 50, kl[i]));
    });
    x += 336;
  } else if (toneTab === 1) {                           // FILTER
    const ft = val(P(36)), off = ft === 0;
    section(x, y, 132, "FILTER", ACC.fx);
    if (off) { rect(x, y + 36, 132, 1, GREY); hit(x, y + 12, 132, 48, { tip: "The filter is off: F TYPE under this picture chooses a kind" }); }
    else if (ft === 5 || ft === 6) { area(x, y + 12, 132, 48, (u) => 0.5 + 0.45 * (ft === 5 ? 1 : -1) * Math.cos(TAU * u * (2 + P(34).v * 10)) * (0.3 + 0.7 * P(35).v)); pad2(x, y + 12, 132, 48, 2, P(34), P(35), "Comb filter. Drag across for its frequency " + P(34).text + ", up and down for its resonance " + P(35).text); }
    else filterPic(x, y + 12, 132, 48, 2, P(34), P(35), ft === 2 ? 2 : ft === 4 || ft === 7 ? 1 : 0, -1);
    [[34, "FREQ"], [35, "RESO"]].forEach(([id, l], i) => K(id, x + i * 40, y + 64, l, 40));
    listCell(2, P(36), x + 84, y + 64, 48, "F TYPE", c); N(80, x + 84, y + 84, 48, "F SHAPE");
    N(81, x, y + 104, 40, "F GAIN"); N(39, x + 44, y + 104, 40, "KEY TRK");
    x += 140;
    section(x, y, 124, "FILTER ENV", ACC.clip);
    const [fa, fd, fs, frl] = [30, 31, 32, 33].map(P);
    envPic(x, y + 12, 124, 48, fa.v, fd.v, fs.v, frl.v, NOTE, 2, [fa, fd, fs, frl]);
    [fa, fd, fs, frl].forEach((p, i) => knobCell(2, p, x + i * 31, y + 64, "ADSR"[i], 31));
    N(37, x, y + 104, 58, "DEPTH"); N(38, x + 62, y + 104, 58, "DELAY");
    x += 132;
    section(x, y, 84, "BASE-WIDTH", ACC.mix);             // a second, plain filter: what lies between BASE and BASE + WIDTH passes
    const b0 = P(40).v, b1 = Math.min(1, b0 + P(41).v);
    rect(x, y + 40, 84, 1, fade(FG, 0.5)); fillr(x + Math.round(b0 * 83), y + 18, Math.max(2, Math.round((b1 - b0) * 83)), 22, fade(FG, 0.45));
    pad2(x, y + 12, 84, 34, 2, P(40), P(41), "Base-width filter. Drag across for its base " + P(40).text + ", up and down for its width " + P(41).text);
    [[40, "BASE"], [41, "WIDTH"]].forEach(([id, l], i) => K(id, x + i * 42, y + 52, l, 42));
    N(82, x, y + 96, 84, "THE FILTER COMES");
    x += 92;
  } else if (toneTab === 2) {                           // AMP
    section(x, y, 124, "AMP ENV", ACC.clip);
    const [a, d, sv, r] = [42, 43, 44, 45].map(P);
    envPic(x, y + 12, 124, 48, a.v, d.v, sv.v, r.v, NOTE, 2, [a, d, sv, r]);
    [a, d, sv, r].forEach((p, i) => knobCell(2, p, x + i * 31, y + 64, "ADSR"[i], 31));
    N(74, x, y + 104, 58, "MODE"); N(75, x + 62, y + 104, 58, "HOLD");
    x += 132;
    section(x, y, 84, "LEVEL", ACC.mix);
    K(46, x, y + 14, "LEVEL", 42); K(27, x + 42, y + 14, "VEL", 42);
    rect(x + 4, y + 62, 10, 60, WELL); fillr(x + 4, y + 122 - Math.round(A * 60), 10, Math.round(A * 60), c);      // how loud the track is now
    text(x + 20, y + 62, "NOW", DIM);
    x += 92;
    section(x, y, 124, "DRIVE + CRUSH", ACC.fx);
    const dr = P(73).v, bits = P(83).v, srr = P(84).v, stp = bits > 0.01 ? 2 + Math.round((1 - bits) * 14) : 0;
    plot(x, y + 12, 124, 40, (u) => { let v = Math.tanh(Math.sin(TAU * (srr > 0.01 ? Math.floor(u * (48 - srr * 40)) / (48 - srr * 40) : u) * 2) * (1 + dr * 8)) * 0.85; if (stp) v = Math.round(v * stp) / stp; return v; });
    [[73, "DRIVE"], [83, "BITS"], [84, "RATE"]].forEach(([id, l], i) => K(id, x + i * 41, y + 58, l, 41));
    N(79, x, y + 100, 58, "DRIVE IS"); N(85, x + 62, y + 100, 58, "CRUSH IS");
    x += 132;
  } else if (toneTab === 3) {                           // LFO: three, each its wave, moving at its speed
    for (let l = 0; l < 3; l++) {
      const b = 47 + l * 8, sx = x + l * 116, wv = val(P(b + 4)), dp = Math.abs(P(b + 7).v * 2 - 1), sp = Math.abs(P(b).v * 2 - 1);
      section(sx, y, 108, "LFO " + (l + 1) + (val(P(b + 3)) ? " > " + P(b + 3).text : ""), [ACC.dev, ACC.clip, ACC.fx][l]);
      plot(sx, y + 12, 108, 30, (u) => lfoWave(wv, u * 2 + now / 1000 * (0.2 + sp * 3) + P(b + 5).v) * (0.15 + 0.8 * dp));
      [[b, "SPEED"], [b + 7, "DEPTH"], [b + 2, "FADE"]].forEach(([id, lb], i) => K(id, sx + i * 36, y + 46, lb, 36));
      N(b + 3, sx, y + 84, 52, "DEST"); N(b + 4, sx + 56, y + 84, 50, "WAVE");
      N(b + 1, sx, y + 104, 34, "MULT"); N(b + 5, sx + 38, y + 104, 34, "PHASE"); N(b + 6, sx + 74, y + 104, 34, "TRIG");
    }
    x += 340;
  } else if (toneTab === 4) {                           // MOD: eight slots, a row each: a source, what it moves, how far
    section(x, y, 332, "MOD: SOURCE > VALUE, HOW FAR", ACC.dev);
    for (let m = 0; m < 8; m++) {
      const b = 86 + m * 3, sx = x + (m >> 2) * 168, sy = y + 14 + (m & 3) * 29, on = val(P(b)) > 0 && val(P(b + 1)) > 0, dv = P(b + 2).v * 2 - 1;
      text(sx, sy + 9, String(m + 1), on ? c : GREY);
      N(b, sx + 10, sy, 40, "SOURCE"); N(b + 1, sx + 54, sy, 44, "VALUE"); N(b + 2, sx + 102, sy, 34, "DEPTH");
      rect(sx + 140, sy + 4, 1, 14, GREY); if (on && Math.abs(dv) > 0.005) fillr(dv > 0 ? sx + 141 : sx + 140 - Math.round(-dv * 12), sy + 8, Math.max(1, Math.round(Math.abs(dv) * 12)), 6, c);
    }
    x += 340;
  } else {                                              // VOICE: how many voices a note takes, and how one note moves to the next
    section(x, y, 84, "OPERATORS", ACC.fx);             // each operator's offset, and which phases a note starts again
    [[8, "OFS C"], [9, "OFS A"], [10, "OFS B1"], [11, "OFS B2"]].forEach(([id, l], i) => N(id, x + (i & 1) * 44, y + 14 + (i >> 1) * 22, 40, l));
    listCell(2, P(23), x, y + 64, 84, "PHASE RESET", c);
    x += 92;
    section(x, y, 160, "VOICES", ACC.dev);
    const uni = val(P(111)), mono = val(P(110)) === 1, spr = P(113).v, det = P(112).v;
    for (let k = 0; k < uni; k++) {                     // a note's voices, as far apart across the left and the right as SPREAD has them
      const u = uni > 1 ? k / (uni - 1) * 2 - 1 : 0, vx = x + 80 + Math.round(u * spr * 72), wob = uni > 1 ? Math.round(Math.sin(now / 300 + k * 1.7) * det * 5) : 0;
      fillr(vx - 3, y + 26 + wob, 7, 14, A > 0.03 ? c : fade(c, 0.6));
    }
    rect(x, y + 48, 160, 1, fade(FG, 0.5)); text(x, y + 52, "L", DIM); text(x + 155, y + 52, "R", DIM);
    choice(x + 26, y + 52, 108, 2, P(110), ["POLY", "MONO"]);
    [[111, "UNISON"], [112, "DETUNE"], [113, "SPREAD"]].forEach(([id, l], i) => K(id, x + i * 42, y + 70, l, 42));
    N(114, x + 126, y + 70, 34, "PRIO");
    text(x, y + 112, mono ? "ONE VOICE: A NEW KEY TAKES IT" : "EIGHT VOICES FOR THE TRACK", DIM);
    x += 168;
    section(x, y, 96, "GLIDE", ACC.clip);
    const po = val(P(76)), gt = P(77).v;
    plot(x, y + 12, 96, 40, (u) => po ? (u < 0.15 ? -0.6 : u > 0.15 + gt * 0.7 ? 0.6 : -0.6 + 1.2 * (u - 0.15) / Math.max(0.01, gt * 0.7)) : (u < 0.5 ? -0.6 : 0.6), po ? FG : GREY);
    choice(x, y + 58, 96, 2, P(76), ["OFF", "ON", "LEGATO"]);
    K(77, x, y + 76, "TIME", 42); N(78, x + 48, y + 80, 48, "SLOPE");
    x += 96;
  }
  FG = DACC;
}

// ---- ELASTICAT, Elasticat's engine (docs/M0-AUDIT.md 103). At the left the sound it reads, always in view: the stretch
// it plays between two posts that are dragged, a tick at each slice, a bar where it reads, its grains while a grain warp
// runs; under it what a note does (the machine). In the middle the groups of its values, and at the right the one
// chosen. The ids are elasti.h's (EL_*).
const EL_TABS = [["WARP", "How the sound is read: fourteen ways, each with its own values"], ["PLAY", "Slices, loop keys and how a note moves the playhead"], ["FILTER", "The filter machine and its envelope"],
  ["AMP", "The level envelope, level and pan"], ["LFO", "Two LFOs, the mod envelope and four macros"], ["MOD", "Eight ways for a source to move pitch, cutoff, resonance, level or pan"]];
const EL_WARP = [[10], [10, 11], [22, 23, 24, 25, 26, 27], [16, 17, 18, 19, 20, 21], [37, 38, 17], [39, 40, 19], [34, 35, 36], [41, 42, 43, 44, 45], [46, 47], [48, 47], [16, 17, 19], [16, 17, 19], [22, 23, 24, 25, 26, 27], [37, 38]];
const EL_WARP_SAY = ["TAPE: speed and pitch move together", "TEMPO VARISPEED: the stretch is fitted to STEPS steps of the tempo", "DOMINO: slices knocked on one after another", "GRANULAR: a cloud of grains",
  "RANDOM OLA: grains that wander", "PITCH CORRECT: the speed changes, the pitch stays", "HARMONIZER: up to three intervals beside the sound", "WAVETABLE: a cycle cut from the sound, as an oscillator",
  "SPECTRAL FREEZE: the spectrum held", "FORMANT: the vowel moved, the pitch kept", "GSTRETCH: a granular stretch", "GSTRETCH 2: a smoother one", "CHOPPED: gated slices in step",
  "CLEAN STRETCH: the speed follows the tempo and PITCH moves the pitch alone, with drum hits kept sharp"];
const EL_WARPS = ["TAPE", "VARI", "DOMINO", "GRAIN", "OLA", "PITCH", "HARM", "WTBL", "FREEZE", "FORMNT", "GSTR", "GSTR2", "CHOP", "STRTCH"], EL_FILT = ["CLASSC", "MORPH", "LADDER", "COMB", "FORMNT", "SVF"];
let elTab = 0;
// ELASTICAT's picture of its sound (docs/M0-AUDIT.md 110, 116): drawn at any size, so the device and the large view
// (docs/M0-AUDIT.md 118) show and take the same things. Returns how a place in the sound lies in the picture
function elWave(x, py, W, wh, snd, big) {
  const P = (i) => par.get(i), c = PAL[sel.t], V = S.eview || new Float32Array(62), slices = val(P(0)) >= 2;
  // The picture (docs/M0-AUDIT.md 110), as Elasticat's own screen draws it: the stretch's two ends are flags that stay
  // put, and the bright part is what the engine is playing now: the whole stretch, or while a loop key is held the
  // division it holds; a sounding slice is a block of light with the sound cut out of it. Drawn close, as a sampler's is
  const rs = P(6).v, re = Math.max(rs, P(7).v), lo = rs + (re - rs) * Math.min(P(2).v, P(3).v), hi = rs + (re - rs) * Math.max(P(2).v, P(3).v);
  // the large view shows the range and no more, and is not drawn closer or further (docs/M0-AUDIT.md 124); the device's shows what its own window does
  const za = big ? rs : wz.a, zb = big ? Math.max(rs + 1e-4, re) : wz.b, zw = zb - za, X = (u) => Math.round((u - za) / zw * (W - 1)), near = (u) => u >= za - 1e-6 && u <= zb + 1e-6, nsl = val(P(28));
  const wv = big ? bigOutline(za, zb) : S.wave.subarray(4), NC = wv.length;
  const sounding = V[0] > 0, live = sounding && !slices && V[3] > V[2] + 1e-5 && (Math.abs(V[2] - lo) > 0.004 || Math.abs(V[3] - hi) > 0.004), pa = live ? V[2] : lo, pb = live ? V[3] : hi;      // what plays now
  // the lines between its slices (docs/M0-AUDIT.md 116): where the count puts each, or where the hand moved it
  const cuts = (model.tracks[sel.t] || {}).cuts || [], cutAt = (k) => k <= 0 ? 0 : k >= nsl ? 1 : cuts[k - 1] > 0 && cuts[k - 1] < 1 ? cuts[k - 1] : k / nsl;
  const sliceOf = (u) => { const f = (u - lo) / Math.max(1e-6, hi - lo); let k = 0; while (k < nsl - 1 && f + 1e-5 >= cutAt(k + 1)) k++; return k; };
  const sliceOn = (u) => { if (!sounding || !slices || u < lo || u > hi) return false; const k = sliceOf(u); for (let i = 0; i < 8; i++) { const q = V[5 + i]; if (q >= 0 && sliceOf(q) === k) return true; } return false; };
  for (let i = 0; i < W; i++) {
    const u = za + i / (W - 1) * zw, bh = snd ? Math.max(1, Math.round(wv[Math.min(NC - 1, Math.floor(i * NC / W))] / 255 * (wh - 2))) : 1;      // (a place that holds nothing: a line)
    if (sliceOn(u)) { rect(x + i, py, 1, wh, INK); rect(x + i, py + ((wh - bh) >> 1), 1, bh, PAPER); continue; }
    const inl = u >= lo && u <= hi, inp = live && u >= pa && u <= pb;
    if (inl) rect(x + i, py, 1, wh, fade(inp ? INK : c, inp ? 0.3 : 0.22));      // the loop: that part of the picture lit, and what is held of it lit more (docs/M0-AUDIT.md 111)
    rect(x + i, py + ((wh - bh) >> 1), 1, bh, inp ? INK : inl ? (live ? fade(FG, 0.6) : FG) : u >= rs && u <= re ? fade(FG, 0.35) : GREY);
  }
  if (!big) { // the range: a box round it, all four sides, with a flag in each top corner to drag
    const a2 = Math.max(0, X(rs)), b2 = Math.min(W - 1, X(re));
    if (b2 >= a2 && rs <= wz.b && re >= wz.a) { rect(x + a2, py - 1, b2 - a2 + 1, 1, c); rect(x + a2, py + wh, b2 - a2 + 1, 1, c); }
    if (near(rs)) { rect(x + X(rs), py - 1, 1, wh + 2, c); rect(x + X(rs), py - 1, 5, 4, c); }
    if (near(re)) { rect(x + X(re), py - 1, 1, wh + 2, c); rect(x + X(re) - 4, py - 1, 5, 4, c); }
  }
  if (!big && zw < 0.999) { rect(x, py + wh + 3, W, 1, GREY); rect(x + Math.round(wz.a * (W - 1)), py + wh + 2, Math.max(2, Math.round(zw * (W - 1))), 3, c); }      // drawn in close: where the part shown lies in the whole
  if (slices) for (let i = 1; i < nsl; i++) { const u = lo + (hi - lo) * cutAt(i), byHand = cuts[i - 1] > 0; if (near(u)) { rect(x + X(u), py + wh - (byHand ? 9 : 5), 1, byHand ? 9 : 5, byHand ? INK : c); if (byHand) rect(x + X(u) - 1, py + wh - 2, 3, 2, INK); } }      // (a line moved by hand stands taller, on a foot)
  if (sounding) {
    if (slices) { for (let i = 0; i < 8; i++) if (V[5 + i] >= 0 && near(V[5 + i])) rect(x + X(V[5 + i]), py, 1, wh, c); }
    else if (near(V[1])) rect(x + X(V[1]), py - 1, 1, wh + 2, live ? c : INK);
    for (let i = 0; i < Math.min(16, V[13]); i++) {      // its grains: each where it reads, as wide as it reads, as tall as it is loud
      const gp = V[14 + 3 * i], gl = V[15 + 3 * i], gv = V[16 + 3 * i], gh = Math.max(2, Math.round(gv * 14));
      if (near(gp)) fillr(x + X(gp), py + wh - 2 - gh - (i % 3) * 9, Math.max(2, Math.round(gl / zw * (W - 1))), gh, fade(c, 0.4 + 0.6 * gv));
    }
  }
  const ax = x + OX, zoomTo = (wd, u, at) => { wd = Math.max(0.002, Math.min(1, wd)); const a0 = at - u * wd; waveWin(a0, a0 + wd); };
  if (big) big({ X, lo, hi, rs, re, nsl, cutAt, slices }); else hit(x, py - 2, W, wh + 4, { tip: "The sound ELASTICAT reads" + (snd ? ", " + snd.name : ": none yet. LOAD one at the device's head, or drop a file on the page") + (zw < 0.999 ? ", drawn in close: " + Math.round(zw * 100) + " percent of it shows" : "")
      + ". Drag up to look closer and down to draw back, or turn the wheel; drag sideways to move along it. Double-click for the whole of it again. The box is the range and the lit part is the loop inside it: drag either edge of the lit part, or a flag in a corner of the box",
    cursor: "move", start: (p0) => ({ a: wz.a, wd: wz.b - wz.a, u: Math.max(0, Math.min(1, (p0.x - ax) / W)) }),
    drag: (d, s0) => { const wd = Math.max(0.002, Math.min(1, s0.wd * Math.exp(d.dy * 0.02))), a0 = s0.a + s0.u * s0.wd - s0.u * wd - d.dx / W * wd; waveWin(a0, a0 + wd); },
    wheel: (dx, dy) => { const u = Math.max(0, Math.min(1, (mouse.x - ax) / W)); if (Math.abs(dx) > Math.abs(dy)) waveWin(wz.a + dx / 600 * zw, wz.b + dx / 600 * zw); else zoomTo(zw * Math.exp(dy * 0.004), u, wz.a + u * zw); },
    dbl: () => waveWin(0, 1), ...(snd ? { menu: () => soundMenu(snd) } : {}) });
  // each end is dragged where it stands in the picture: the loop's two by their edge of the lit part, anywhere down
  // it; the range's two by the flag in their corner of the box
  const span = (W - 1) / zw * Math.max(0.05, re - rs), fwd = P(2).v <= P(3).v, pLo = fwd ? P(2) : P(3), pHi = fwd ? P(3) : P(2);
  const edge = (u, q, sp, ex, ey, ew, eh, tip, flag) => {
    if (!near(u)) return;
    const ov = hit(ex, ey, ew, eh, { tip: tip + ", " + q.text + ". Drag across" + (lockStep >= 0 ? " to lock it on " + lockWords().toLowerCase() : "") + "; double-click for its first value", cursor: "ew-resize",
      start: () => q.v, drag: (d, v0) => setPar(2, q, v0 + d.dx / sp), dbl: () => resetPar(2, q) });
    if (ov || (drag && inHand.has("2:" + q.id))) { if (flag) fillr(x + X(u) - (flag > 0 ? 0 : 4), py - 1, 5, 4, INK); else rect(x + X(u), py, 1, wh, INK); }
  };
  edge(lo, pLo, span, x + X(lo) - 3, py + 4, 7, wh - 4, "Where the loop starts: the lit part's left edge", 0);
  edge(hi, pHi, span, x + X(hi) - 3, py + 4, 7, wh - 4, "Where the loop ends: the lit part's right edge", 0);
  if (slices && nsl < 32) hit(x, py + wh - 5, W, 6, { tip: "The foot of the picture, where the slices' lines stand. Double-click to cut a new slice here: " + nsl + " slices become " + (nsl + 1) + ". Drag a line's foot to move it; right-click one to take it out", cursor: "copy",
    dbl: () => { const f = (za + (mouse.x - ax) / (W - 1) * zw - lo) / Math.max(1e-6, hi - lo); if (f > 0 && f < 1) { send("w_elcut", sel.t, 0, f, 1); say("A SLICE CUT BY HAND: " + (nsl + 1) + " SLICES."); } else say("A SLICE IS CUT INSIDE THE LOOP, THE LIT PART."); } });
  if (slices) for (let i = 1; i < nsl; i++) {             // a slice's line is dragged by its foot, at the bottom of the picture
    const u = lo + (hi - lo) * cutAt(i), byHand = cuts[i - 1] > 0, sp = (W - 1) / zw * Math.max(0.01, hi - lo);
    if (!near(u)) continue;
    const ov = hit(x + X(u) - 3, py + wh - 9, 7, 10, { tip: "The line between slices " + i + " and " + (i + 1) + (byHand ? ", moved by hand" : ", where the count of " + nsl + " puts it") + ". Drag across to move it; double-click to put it back where the count does",
      cursor: "ew-resize", start: () => cutAt(i), drag: (d, v0) => send("w_elcut", sel.t, i - 1, Math.max(0.001, Math.min(0.999, v0 + d.dx / sp))),
      dbl: () => { send("w_elcut", sel.t, i - 1, 0); say("THE LINE BETWEEN SLICES " + i + " AND " + (i + 1) + " IS BACK WHERE THE COUNT PUTS IT."); },
      menu: () => openMenu(mouse.x, mouse.y, "SLICES", [
        { label: "TAKE THIS LINE OUT", tip: "Slices " + i + " and " + (i + 1) + " become one: " + (nsl - 1) + " slices, every other line where it lies", pick: () => { send("w_elcut", sel.t, i - 1, 0, 2); say("LINE TAKEN OUT: " + (nsl - 1) + " SLICES."); } },
        { label: "THIS LINE BACK", tip: "Put this line back where the count of slices puts it", pick: () => send("w_elcut", sel.t, i - 1, 0) },
        { label: "EVERY LINE BACK", tip: "Put every line back where the count puts it: " + nsl + " slices of one length", pick: () => { send("w_elcut", sel.t, -1, 0); say("EVERY SLICE IS OF ONE LENGTH AGAIN."); } }]) });
    if (ov) rect(x + X(u), py, 1, wh, INK);
  }
  if (!big) {
    edge(rs, P(6), (W - 1) / zw, x + X(rs) - 3, py - 3, 9, 9, "Where the range starts: the box's left side", 1);
    edge(re, P(7), (W - 1) / zw, x + X(re) - 5, py - 3, 9, 9, "Where the range ends: the box's right side", -1);
  }
  if (big && slices) for (let i = 0; i < nsl; i++) {     // the large view numbers its slices
    const u = lo + (hi - lo) * cutAt(i), u2 = lo + (hi - lo) * cutAt(i + 1);
    if (near(u) && X(u2) - X(u) >= 12) text(x + X(u) + 3, py + 3, String(i + 1), sliceOn((u + u2) / 2) ? PAPER : INK);
  }
  return { X, near, lo, hi, nsl, cutAt, sliceOf, zw, slices, sounding };
}
// ELASTICAT's large view (docs/M0-AUDIT.md 118): opened from the device's head, it takes the place of the clips and
// the mixer, as Live's Wavetable opens upward. The same picture, as wide as the page; under each slice the key that
// plays it, or under the loop its loop keys; and what is set most while cutting a sound up
let elBig = false;
const elHeld = new Map();                               // the keys of the large view held down by Shift or Cmd: pitch to the track they play
let elPress = null;                                     // the press that is in the picture now
const bigWin = { a: 0, b: 0 };                          // the stretch the large view shows, told to the engine, which sends its outline (S.wave2)
function bigAsk(a, b) { if (Math.abs(a - bigWin.a) < 1e-6 && Math.abs(b - bigWin.b) < 1e-6) return; bigWin.a = a; bigWin.b = b; node && node.port.postMessage({ big: { a, b } }); }
function bigOutline(a, b) {                             // the outline of that stretch: the engine's, or until it comes (and from an engine that sends none) cut from the device's
  bigAsk(a, b);
  if (S.wave2 && S.wave2.length) return S.wave2;
  const o = new Uint8Array(128), w = S.wave, whole = wz.b - wz.a > 0.999;
  if (whole) for (let i = 0; i < 128; i++) o[i] = w[4 + Math.min(127, Math.floor((a + (b - a) * (i + 0.5) / 128) * 128))];
  return o;
}
const isElasti = (t) => { const T = model && model.tracks[t]; return !!T && T.type === 0 && smpLike(T); };
const kbBase = () => isElasti(sel.t) ? 36 : 48;         // the computer's keys: on ELASTICAT the A key is C2, its first slice and its first loop key
function elUnlatch() { for (const [p, t] of elHeld) send("w_pad", t, p, 0); elHeld.clear(); }
function elClose() { elBig = false; elUnlatch(); bigAsk(0, 0); }
function drawElastiBig() {
  const P = (i) => par.get(i), c = PAL[sel.t], top = SY, h = TABY - top, t = sel.t;
  rect(0, top, W, h, PAPER);
  hit(0, top, W, h, {});                                // (nothing under it is reached)
  if (!P(114)) return;
  for (const [, ht] of elHeld) if (ht !== t) { elUnlatch(); break; }
  const shown = P(115) ? Math.round(P(115).v * 15) : 0, spath = poolOf(model.tracks[t])[shown], snd = spath ? { t, slot: shown, path: spath, name: soundName(CAT, spath) } : null;
  const x = 8, Wd = W - 16, py = top + 20, wh = Math.max(30, h - 20 - (Wd >= 700 ? 52 : 78));
  FG = c;                                               // its picture in the track's colour
  icon(x, top + 6, "bars", c); ntext(x + 12, top + 6, "ELASTICAT  " + (snd ? snd.name : "NO SOUND"), INK, Wd - 120);
  button(x + Wd - 44, top + 4, 44, 11, "CLOSE", false, { tip: "Close the large view: the clips and the mixer come back", click: () => { elClose(); say("LARGE VIEW CLOSED."); } }, c);
  // The picture is the keys (docs/M0-AUDIT.md 124), as Samplr's is: each slice, or each division the loop keys hold,
  // is the part of the picture it plays. Pressed it plays; dragged across, the next; with Shift or Cmd it stays held
  const keys = (G) => {
    const loopKeys = !G.slices, n = G.slices ? G.nsl : Math.min(32, Math.max(2, val(P(13)) & ~1));
    const U = (i) => G.slices ? G.lo + (G.hi - G.lo) * G.cutAt(i) : G.rs + (G.re - G.rs) * i / n, kx = (i) => x + G.X(U(i));
    const keyAt = (mx, near) => { for (let i = 0; i < n; i++) if (mx >= kx(i) && mx < kx(i + 1) + (i === n - 1 ? 1 : 0)) return i; return near ? (mx < kx(0) ? 0 : n - 1) : -1; };
    const what = loopKeys ? "Loop key " : "Slice ", WHAT = loopKeys ? "LOOP KEY " : "SLICE ";
    const down = (k) => { trig = now; lastPitch = 36 + k; send("w_pad", t, 36 + k, 100); }, up = (k) => send("w_pad", t, 36 + k, 0);
    const lockTo = (a, b, again) => {                   // a step is chosen: the key is put on it (again: the press is being dragged on)
      if (loopKeys) {
        // the same key again, as on Elasticat: the lock stays on the start alone, and the loop ends where it does on the other steps
        const near = (q, v) => q && q.lock === 2 && Math.abs(q.v - v) < 0.002;
        if (a === b && !again && near(P(2), a / n) && near(P(3), (a + 1) / n)) { unlockPar(2, P(3)); say(lockWords() + " LOCKED TO THE START OF " + WHAT + (a + 1) + " ALONE. PRESS IT AGAIN FOR ITS END TOO."); return; }
        setPar(2, P(2), a / n); setPar(2, P(3), (b + 1) / n); say(lockWords() + " LOCKED TO " + WHAT + (a + 1) + (b > a ? " TO " + (b + 1) : "") + "."); return;
      }
      for (const st of lockSet) { const o = 4 + st * 4, on = S.steps[o], was = S.steps[o + 1]; if (on && was === 36 + a) continue; if (on) send("w_toggle", t, sel.c, st, was); send("w_toggle", t, sel.c, st, 36 + a); }
      say(lockWords() + " PLAYS SLICE " + (a + 1) + ".");
    };
    for (let i = 1; i < n; i++) rect(kx(i), py, 1, wh, fade(c, 0.45));      // the lines between the keys
    if (loopKeys) for (let i = 0; i < n; i++) if (kx(i + 1) - kx(i) >= 12) text(kx(i) + 3, py + 3, String(i + 1), INK);
    const ox = OX;                                      // (kept: a press and a drag come between pictures, when OX is not this view's)
    const hk = keyAt(mouse.x - ox, false), over = mouse.y >= py && mouse.y < py + wh;
    const ov = hit(x, py, Wd, wh, { cursor: "pointer",
      tip: (hk < 0 ? "The picture is the keys: press a part of it to play it" : what + (hk + 1) + " of " + n + ", the key " + noteName(36 + hk) + (loopKeys ? ": while held, the loop is this division of the range" : ": press to play it"))
        + ". Drag across for " + (loopKeys ? "every division from the first to where the hand is" : "the next slice") + "; with Shift or " + (MAC ? "Cmd" : "Ctrl") + " a key stays held, and several can be"
        + (lockStep >= 0 ? ". " + lockWords() + " is chosen: the key pressed is locked on it" + (loopKeys ? ", and pressed again locks its start alone" : "") : ". With a step chosen below, the key pressed is locked on that step"),
      start: (p0) => {
        const k = keyAt(p0.x - ox, false); elPress = null;        // (where the press fell: the pointer's last place may be a moment old)
        if (k < 0) return 0;
        if (mods.shift || mods.cmd) { const p = 36 + k; if (elHeld.has(p)) { elHeld.delete(p); up(k); } else { elHeld.set(p, t); down(k); } say(WHAT + (k + 1) + (elHeld.has(p) ? " HELD." : " LET GO.") + (elHeld.size > 1 ? " " + elHeld.size + " HELD." : "")); return 0; }
        elUnlatch();
        if (lockStep >= 0) lockTo(k, k);
        down(k); elPress = { a: k, cur: k, lock: lockStep >= 0 };
        return 0;
      },
      drag: () => {
        const q = elPress; if (!q) return;
        const k = keyAt(mouse.x - ox, true); if (k === q.cur) return;
        if (loopKeys) { if (q.cur !== q.a) up(q.cur); if (k !== q.a) down(k); } else { up(q.cur); down(k); }
        q.cur = k;
        if (q.lock) lockTo(loopKeys ? Math.min(q.a, k) : k, loopKeys ? Math.max(q.a, k) : k, true);
      },
      end: () => { const q = elPress; elPress = null; if (!q) return; up(q.cur); if (loopKeys && q.cur !== q.a) up(q.a); } });
    const lit = (k, col) => { const a = kx(k), b = kx(k + 1); if (b - a >= 3) box(a, py, b - a + 1, wh, col); };
    if (ov && over && hk >= 0 && !elPress) lit(hk, GREY);
    for (const [p] of elHeld) if (p - 36 < n) lit(p - 36, INK);
    if (elPress) { const a = loopKeys ? Math.min(elPress.a, elPress.cur) : elPress.cur, b = loopKeys ? Math.max(elPress.a, elPress.cur) : elPress.cur; box(kx(a), py, kx(b + 1) - kx(a) + 1, wh, INK); }
  };
  const G = elWave(x, py, Wd, wh, snd, keys);
  // what is set while cutting it up: laid along a row, and on a second where the page is narrow
  FG = INK;
  let nx = x, cy = py + wh + 6;
  const room = (w) => { if (nx + w > x + Wd && nx > x) { nx = x; cy += 26; } const at = nx; nx += w + 4; return at; };
  const N = (id, l, w = 44) => numCell(2, P(id), room(w), cy + 2, w, l, c), B = (w, label, on, o) => button(room(w), cy + 4, w, 13, label, on, o, c);
  choice(room(200), cy + 4, 200, 2, P(0), ["LOOP", "TRIG", "SLICE", "S.POLY"]); nx += 8;
  N(2, "START"); N(3, "END"); N(6, "RANGE"); N(7, "TO"); nx += 8;
  if (G.slices) {
    N(28, "SLICES"); N(29, "PLAY", 48);
    B(40, "EVEN", false, { tip: "Every line back where the count puts it: " + G.nsl + " slices of one length. To cut a slice by hand, double-click the foot of the picture; drag a line's foot to move it; right-click it to take it out",
      click: () => { send("w_elcut", sel.t, -1, 0); say("EVERY SLICE IS OF ONE LENGTH AGAIN."); } });
    B(54, "REVERSE", val(P(30)) === 1, { tip: "Slice Reverse: each slice is read backwards", click: () => setPar(2, P(30), val(P(30)) ? 0 : 1) });
    B(40, "SYNC", val(P(31)) === 1, { tip: "Slice Sync: a slice lasts its share of the stretch's steps at the tempo", click: () => setPar(2, P(31), val(P(31)) ? 0 : 1) });
  } else { N(13, "DIVISION", 52); N(14, "RETURN", 48); N(11, "STEPS"); }
}
function drawElasti(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t], A = level(), V = S.eview || new Float32Array(62), wv = S.wave;
  if (!P(114)) return;
  const K = (id, kx, ky, l, cw = 38) => knobCell(2, P(id), kx, ky, l || P(id).label, cw), N = (id, nx, ny, w = 44, l) => numCell(2, P(id), nx, ny, w, l || P(id).label, c);
  const mach = val(P(0)), warp = val(P(8)), slices = mach >= 2, W = 228, wh = 44, py = y + 12, sx = x;
  x += 30;                                              // (its sounds stand down the left)
  // the sound shown: the one SAMPLE names, which with a step chosen is the one that step locks (docs/M0-AUDIT.md 111)
  const shown = P(115) ? Math.round(P(115).v * 15) : 0, spath = poolOf(model.tracks[sel.t])[shown], snd = spath ? { t: sel.t, slot: shown, path: spath, name: soundName(CAT, spath) } : null;
  const wp = shown !== poolSlot(sel.t) ? shown + 1 : 0;
  if ((wz.wp | 0) !== wp) { wz.wp = wp; node && node.port.postMessage({ sel: { ...sel, wa: wz.a, wb: wz.b > wz.a && (wz.a > 0 || wz.b < 1) ? wz.b : 0, wp } }); }
  // ---- the sound
  section(x, y, W, "", ACC.dev, 60);
  const zkey = "el" + sel.t + ":" + (snd ? snd.path : "");
  if (wz.key !== zkey) { wz.key = zkey; waveWin(0, 1); }  // another sound: the whole of it
  if (snd) {
    const nm = fitw(snd.name, W - 62), cw2 = tw(nm) + 14;
    const ov = hit(x, y - 1, cw2, 11, { tip: "The sound, " + snd.name + ". Click to show it in the browser; right-click to trim it or normalize it. LOAD at the device's head, a file dropped on the page or a click in the browser gives it another",
      click: () => soundFind(snd), menu: () => soundMenu(snd) });
    fillr(x, y - 1, cw2, 11, ov ? GREY : OFF); icon(x + 2, y + 1, "bars", ov ? INK : c); text(x + 12, y + 1, nm, ov ? INK : DIM);
    button(x + W - 44, y - 1, 44, 11, "BROWSE", false, { tip: "Show " + snd.name + " in the browser, where its file lies", click: () => soundFind(snd) }, c);
  } else text(x, y, "NO SOUND", DIM);
  const { sliceOf } = elWave(x, py, W, wh, snd, false);
  // its sixteen sounds (docs/M0-AUDIT.md 110), down the left in two columns of eight so the picture has the height (docs/M0-AUDIT.md 117): a cell a place, filled where it holds one, the one it reads lit. A
  // click chooses, which with a step chosen locks that step to it; a load fills the one chosen
  if (P(115)) {
    const pool = poolOf(model.tracks[sel.t]), cur = Math.round(P(115).v * 15), own = poolSlot(sel.t);
    for (let i = 0; i < 16; i++) {
      const cx = sx + (i >> 3) * 14, cy = y - 1 + (i & 7) * 17, has = !!pool[i], on = i === cur, nm = has ? soundName(CAT, pool[i]) : "";
      const ov = hit(cx, cy, 13, 15, { tip: "Sound " + (i + 1) + " of sixteen: " + (has ? nm : "nothing yet") + (on ? ". The one it reads now" : "") + ". Click to read this one"
          + (lockStep >= 0 ? ": " + lockWords() + " is locked to it" : "; a sound loaded then goes here. With a step chosen below, the click locks that step to it instead") + ". Right-click for more",
        click: () => { setPar(2, P(115), i / 15); if (!altHeld) say(lockStep >= 0 ? lockWords() + " LOCKED TO SOUND " + (i + 1) + (has ? ", " + nm : ", WHICH HOLDS NOTHING YET") + "." : "SOUND " + (i + 1) + (has ? ": " + nm + "." : " HOLDS NOTHING YET. LOAD ONE, OR CLICK ONE IN THE BROWSER.")); },
        menu: () => openMenu(mouse.x, mouse.y, "SOUND " + (i + 1) + (has ? "  " + nm : ""), [
          ...(has ? [{ label: "FIND IN BROWSER", tip: "Open the browser at the folder this sound's file lies in, with it chosen", pick: () => soundFind({ t: sel.t, slot: i, path: pool[i], name: nm }) }] : []),
          ...(has && i > 0 ? [{ label: "EMPTY THIS PLACE", tip: "The place holds nothing again. A step locked to it then plays the sound that was playing", pick: () => { send("w_builtin", sel.t, i, 16); say("SOUND " + (i + 1) + " HOLDS NOTHING NOW."); } }] : []),
          { label: "LOAD A FILE HERE", tip: "Choose a sound file from this computer for this place. It becomes the one ELASTICAT reads", pick: () => { send("w_setinst", sel.t, instOf(sel.t, 2), 115, i + 1); pickNew = false; picker.click(); } }]) });
      fillr(cx, cy, 13, 15, on ? INK : ov ? GREY : has ? fade(c, 0.45) : OFF);
      if (i === own && !on) { rect(cx, cy, 13, 1, c); rect(cx, cy + 14, 13, 1, c); }      // the track's own, while a step's lock shows another
      text(cx + (i < 9 ? 4 : 1), cy + 5, String(i + 1), on ? PAPER : has ? INK : DIM);
    }
  }
  // ---- what a note does
  section(x, y + 68, W, "MACHINE", ACC.clip, 64);
  choice(x, y + 80, W, 2, P(0), ["LOOP", "TRIG", "SLICE", "S.POLY"]);
  K(1, x, y + 96, "PITCH", 38); N(2, x + 42, y + 96, 40, "START"); N(3, x + 86, y + 96, 40, "END"); N(5, x + 130, y + 96, 44, "XFADE");
  button(x + 180, y + 98, 48, 13, "REVERSE", val(P(4)) === 1, { tip: val(P(4)) ? "It reads backwards. Click for forwards" : "Reverse: read the stretch backwards", click: () => setPar(2, P(4), val(P(4)) ? 0 : 1) }, c);
  N(6, x + 42, y + 114, 40, "RANGE"); N(7, x + 86, y + 114, 40, "TO");
  numCell(2, P(11), x + 130, y + 114, 44, "STEPS", c, "", "How many steps of the tempo the range lasts: at 16 the range plays once a bar, whatever part of the sound it is. The warps that keep time fit it; RATE on the WARP tab then speeds or slows it");
  if (slices) numCell(2, P(28), x + 180, y + 114, 48, "SLICES", c, "", "How many slices the loop is cut into, 1 to 32: the key C2 plays the first, each key up the next. Each is the same length unless its line is moved: drag a line by its foot at the bottom of the picture");      // (the count, where the machine is chosen: it is also on the PLAY tab)
  x += W + 8;
  EL_TABS.forEach(([nm, tip], i) => button(x, y + i * 18 + 2, 44, 14, nm, elTab === i, { tip: tip + (elTab === i ? ". Shown now" : ". Click to show it"), click: () => { elTab = i; } }, c));
  x += 54;
  const lfoWave = (w, u) => { const t = fr(u); return w === 0 ? Math.sin(TAU * t) : w === 1 ? 1 - 4 * Math.abs(t - 0.5) : w === 2 ? 2 * t - 1 : w === 3 ? 1 - 2 * t : w === 4 ? (t < 0.5 ? 1 : -1) : 2 * scene.hash(Math.floor(u * 8), 3, 7) - 1; };
  const envOf = (x0, title, col, mode, ids, extra) => {   // an envelope: ADSR, or attack, hold and release
    section(x0, y, 132, title, col);
    const [a, d, s2, r, h] = ids.map(P), ahr = val(P(mode)) === 1;
    if (ahr) area(x0, y + 12, 132, 44, (u) => { const ta = 0.02 + a.v * 0.3, th = 0.15 + Math.min(1, h.v) * 0.4; return u < ta ? u / ta : u < ta + th ? 1 : Math.max(0, 1 - (u - ta - th) / (0.02 + r.v * 0.4)); });
    else envPic(x0, y + 12, 132, 44, a.v, d.v, s2.v, Math.min(1, r.v), NOTE, 2, [a, d, s2, r], [a, d, s2, r].map((q) => { const v = val(q); return v >= 128 ? 1e9 : 8 * (Math.exp(6 * v / 127) - 1) / (Math.exp(6) - 1); }));      // (its steps as seconds: ec_dsp.c, ec_xf_env_seconds)
    choice(x0, y + 60, 132, 2, P(mode), ["ADSR", "AHR"]);
    (ahr ? [[ids[0], "ATK"], [ids[4], "HOLD"], [ids[3], "REL"]] : [[ids[0], "A"], [ids[1], "D"], [ids[2], "S"], [ids[3], "R"]]).forEach(([id, l], i, arr) => K(id, x0 + i * Math.floor(132 / arr.length), y + 76, l, Math.floor(132 / arr.length)));
    if (extra) extra(x0);
  };
  if (elTab === 0) {                                    // WARP: the fourteen, and the chosen one's own values
    section(x, y, 184, "WARP: " + EL_WARP_SAY[warp].split(":")[0], ACC.dev);
    EL_WARPS.slice(0, P(8).max + 1).forEach((wd, i) => button(x + (i % 4) * 46, y + 14 + (i >> 2) * 16, 45, 13, wd, i === warp, { tip: EL_WARP_SAY[i] + (i === warp ? ". In use" : ". Click for it"), click: () => setPar(2, P(8), i / (P(8).max || 1)) }, c));
    K(9, x, y + 84, "MACRO", 46); N(12, x + 50, y + 88, 56, "MODE FADE");
    const rateToo = !EL_WARP[warp].includes(10) && warp !== 0;      // RATE speeds every warp that keeps time, so it is always in sight (docs/M0-AUDIT.md 111)
    if (rateToo) N(10, x + 110, y + 88, 36, "RATE");
    { const nx = rateToo ? x + 150 : x + 116, nw = rateToo ? 34 : 64; text(nx, y + 88, "NOW", DIM); rect(nx, y + 100, nw, 8, WELL); fillr(nx, y + 100, Math.round(A * nw), 8, c); }
    x += 192;
    section(x, y, 148, P(8).text + "'S OWN", ACC.fx);
    const own = EL_WARP[warp];
    own.forEach((id, i) => { const p = P(id), kx = x + (i % 3) * 50, ky = y + 14 + Math.floor(i / 3) * 50; if (p.kind === 2) N(id, kx, ky + 8, 46); else K(id, kx, ky, p.label, 48); });
    x += 156;
  } else if (elTab === 1) {                             // PLAY
    section(x, y, 168, "SLICES", slices ? ACC.dev : GREY);
    const n = val(P(28));
    for (let i = 0; i < n; i++) { const sw = Math.floor(168 / n), on = V[0] > 0 && slices && [...V.slice(5, 13)].some((q) => q >= 0 && sliceOf(q) === i); fillr(x + i * sw, y + 14, Math.max(1, sw - 1), 16, on ? c : slices ? fade(FG, 0.35) : OFF); }
    hit(x, y + 14, 168, 16, { tip: slices ? "The slices: " + n + " of them across the stretch. The key C2 plays the first, each key up the next, and past the last it goes round again" : "Slices are played by the SLICE and S.POLY machines: MACHINE is " + P(0).text });
    K(28, x, y + 36, "COUNT", 42); K(32, x + 42, y + 36, "RATE", 42); N(29, x + 88, y + 40, 40, "PLAY"); 
    button(x, y + 78, 54, 13, "REVERSE", val(P(30)) === 1, { tip: "Slice Reverse: each slice is read backwards", click: () => setPar(2, P(30), val(P(30)) ? 0 : 1) }, c);
    button(x + 57, y + 78, 54, 13, "SYNC", val(P(31)) === 1, { tip: "Slice Sync: a slice lasts its share of the stretch's steps at the tempo", click: () => setPar(2, P(31), val(P(31)) ? 0 : 1) }, c);
    button(x + 114, y + 78, 54, 13, "POLY", val(P(33)) === 1, { tip: "Poly: a slice's voices do not take each other's place", click: () => setPar(2, P(33), val(P(33)) ? 0 : 1) }, c);
    x += 176;
    section(x, y, 148, "LOOP KEYS", mach <= 1 ? ACC.clip : GREY);
    const dv = val(P(13)) & ~1;
    for (let i = 0; i < dv; i++) { const sw = Math.floor(148 / dv); fillr(x + i * sw, y + 14, Math.max(1, sw - 1), 16, mach <= 1 ? fade(FG, 0.35) : OFF); }
    hit(x, y + 14, 148, 16, { tip: "Loop keys, for the LOOP and TRIG machines: the keys from C2 up, one for each division of the range. While one is held the loop is its division; two held, everything from the lower to the higher. A key above them plays the whole loop. RETURN is where the playhead goes when they are let go" });
    K(13, x, y + 36, "DIVISION", 50); N(14, x + 54, y + 40, 46, "RETURN");
    button(x + 104, y + 42, 44, 13, "PORTA", val(P(15)) === 1, { tip: "Portamento: a pitch change slides", click: () => setPar(2, P(15), val(P(15)) ? 0 : 1) }, c);
    x += 156;
  } else if (elTab === 2) {                             // FILTER
    const fm = val(P(49)), ft = val(P(50));
    section(x, y, 196, "FILTER: " + P(49).text, ACC.fx);
    if (fm === 3) area(x, y + 12, 196, 30, (u) => 0.5 + 0.45 * Math.cos(TAU * u * (2 + P(51).v * 10)) * (0.3 + 0.7 * P(52).v));
    else filterPic(x, y + 12, 196, 30, 2, P(51), P(52), ft === 1 ? 2 : ft === 2 ? 1 : 0, -1);
    if (fm === 3) pad2(x, y + 12, 196, 30, 2, P(51), P(52), "Comb filter. Drag across for its frequency " + P(51).text + ", up and down for its resonance " + P(52).text);
    EL_FILT.forEach((wd, i) => button(x + (i % 3) * 66, y + 46 + Math.floor(i / 3) * 14, 64, 12, wd, i === fm, { tip: "Filter machine " + wd + (i === fm ? ": in use" : ". Click for it"), click: () => setPar(2, P(49), i / 5) }, c));
    choice(x, y + 76, 120, 2, P(50), ["LP", "HP", "BP", "NOTCH"]); choice(x + 124, y + 76, 72, 2, P(57), ["ST", "M/S"]);
    [[51, "CUT"], [52, "RES"], [53, "DRIVE"], [54, "MORPH"], [55, "BAL"], [56, "MIX"]].forEach(([id, l], i) => K(id, x + i * 33, y + 92, l, 33));
    x += 204;
    envOf(x, "FILTER ENV", ACC.clip, 58, [59, 60, 61, 62, 63], (x0) => N(64, x0, y + 114, 60, "DEPTH"));
    x += 140;
  } else if (elTab === 3) {                             // AMP
    envOf(x, "AMP ENV", ACC.clip, 65, [66, 67, 68, 69, 70]);
    x += 140;
    section(x, y, 100, "LEVEL", ACC.mix);
    K(71, x, y + 14, "LEVEL", 50); K(72, x + 50, y + 14, "PAN", 50);
    rect(x + 4, y + 62, 10, 60, WELL); fillr(x + 4, y + 122 - Math.round(A * 60), 10, Math.round(A * 60), c);
    text(x + 20, y + 62, "NOW", DIM);
    x += 108;
  } else if (elTab === 4) {                             // LFO: two, the mod envelope, the macros
    for (let l = 0; l < 2; l++) {
      const b = 73 + l * 4, sx = x + l * 100, wvn = val(P(b)), dp = Math.abs(P(b + 3).v * 2 - 1), sp = val(P(b + 2));
      section(sx, y, 92, "LFO " + (l + 1), [ACC.dev, ACC.clip][l]);
      plot(sx, y + 12, 92, 30, (u) => lfoWave(wvn, u * 2 + now / 1000 * (0.1 * Math.pow(2, sp * 0.7))) * (0.15 + 0.8 * dp));
      K(b + 3, sx, y + 46, "DEPTH", 44); N(b + 2, sx + 46, y + 50, 44, "SPEED");
      N(b, sx, y + 88, 44, "WAVE"); N(b + 1, sx + 46, y + 88, 44, "MODE");
    }
    x += 200;
    section(x, y, 132, "MOD ENV + MACROS", ACC.fx);
    const [ma, md, ms, mr] = [81, 82, 83, 84].map(P);
    envPic(x, y + 12, 132, 30, ma.v, md.v, ms.v, mr.v, NOTE, 2, [ma, md, ms, mr]);
    [[81, "A"], [82, "D"], [83, "S"], [84, "R"]].forEach(([id, l], i) => K(id, x + i * 33, y + 46, l, 33));
    N(85, x, y + 84, 42, "DEPTH"); N(86, x + 46, y + 84, 42, "VEL");
    [87, 88, 89, 90].forEach((id, i) => N(id, x + i * 33, y + 106, 31, "M" + (i + 1)));
    x += 140;
  } else {                                              // MOD: eight slots, a row each
    section(x, y, 332, "MOD: SOURCE > WHAT IT MOVES, HOW FAR", ACC.dev);
    for (let m = 0; m < 8; m++) {
      const b = 91 + m * 3, sx = x + (m >> 2) * 168, sy = y + 14 + (m & 3) * 29, on = val(P(b)) > 0, dv2 = P(b + 2).v * 2 - 1;
      text(sx, sy + 9, String(m + 1), on ? c : GREY);
      N(b, sx + 10, sy, 40, "SOURCE"); N(b + 1, sx + 54, sy, 44, "MOVES"); N(b + 2, sx + 102, sy, 34, "DEPTH");
      rect(sx + 140, sy + 4, 1, 14, GREY); if (on && Math.abs(dv2) > 0.005) fillr(dv2 > 0 ? sx + 141 : sx + 140 - Math.round(-dv2 * 12), sy + 8, Math.max(1, Math.round(Math.abs(dv2) * 12)), 6, c);
    }
    x += 340;
  }
  FG = DACC;
}

// ---- Elasticat's effect machines (docs/M0-AUDIT.md 103, core/elasti_fx.c): seventeen effects, each a picture of
// what it does to drag on, and under it its values in Elasticat's order with MIX last.
function drawEcf(k, x, y, dv, m) {
  const P = (i) => m.get(i), c = PAL[sel.t], lab = ECF_LAB[k];
  if (!P(lab.length - 1)) return;
  const W = 150, H = 64, t = now / 1000, slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv], gr = S.insgr && S.insgr[slot] !== undefined ? Math.max(0, Math.min(1, S.insgr[slot])) : 1;
  const ix = x + 2, iy = y + 2, iw = W - 4, ih = H - 4, base = iy + ih, mid = iy + (ih >> 1), bpm = S.state[1] > 20 ? S.state[1] : 120;
  const reel = (cx, cy, r, turn) => {                   // a tape reel: a rim and three spokes, turning
    for (let a = 0; a < 20; a++) rect(Math.round(cx + Math.cos(a / 20 * TAU) * r), Math.round(cy + Math.sin(a / 20 * TAU) * r), 1, 1, c);
    for (let sp = 0; sp < 3; sp++) for (let q = 2; q < r; q += 2) rect(Math.round(cx + Math.cos(turn + sp * TAU / 3) * q), Math.round(cy + Math.sin(turn + sp * TAU / 3) * q), 1, 1, INK);
    rect(cx - 1, cy - 1, 3, 3, INK);
  };
  const taps = (beats, fb, row, shift, wob) => {         // echoes: the sound, then each repeat, as far apart as the time and as tall as what is left
    const sp = Math.max(5, Math.min(iw - 8, Math.round(beats / 4 * iw * 0.9))), hh = row ? (ih >> 1) - 1 : ih, top = row === 2 ? mid + 1 : iy;
    for (let i = 0, a = 1; a > 0.04 && i < 40; i++, a *= Math.min(0.97, fb)) {
      const bx = ix + shift + i * sp + Math.round(wob ? Math.sin(t * 2.2 + i) * wob : 0), bh = Math.max(1, Math.round(a * (hh - 2)));
      if (bx > ix + iw - 3) break;
      if (bx >= ix) rect(bx, top + hh - bh, 3, bh, i ? fade(c, 0.35 + 0.65 * a) : INK);
      if (fb < 0.02) break;
    }
  };
  well(x, y, W, H);
  switch (k) {
  case 0: taps(ECF_BEATS[val(P(0))], P(1).v, 0, 0, 0);
    pad2(x, y, W, H, dv, P(0), P(1), "Delay. Each bar is a repeat. Drag across for the time between them, " + P(0).text + ", up and down for how much comes back, " + P(1).text); break;
  case 1: area(ix, iy, iw, ih, (u) => Math.exp(-u * (7 - 6 * P(0).v)) * (1 - 0.6 * P(1).v * u) * (0.9 + 0.1 * Math.sin(u * 40 + t * 5)), c);
    pad2(x, y, W, H, dv, P(0), P(1), "Reverb: how the sound dies away. Drag across for the size of the room, " + P(0).text + ", up and down for how fast its highs go, " + P(1).text); break;
  case 2: { const bits = 1 + 23 * P(0).v, q = bits >= 16 ? 0 : Math.pow(2, bits - 1), n = Math.round(5 + 110 * Math.pow(P(1).v, 2)), ph = t / 2.4;
    plot(ix, iy, iw, ih, (u) => Math.sin(TAU * (u * 1.5 + ph)) * 0.7, GREY);
    plot(ix, iy, iw, ih, (u) => { const v = Math.sin(TAU * (Math.floor(u * n) / n * 1.5 + ph)) * 0.7; return q ? (Math.floor(v * q) + 0.5) / q * 0.95 : v; }, c);
    pad2(x, y, W, H, dv, P(1), P(0), "Lo-fi: the wave as it leaves. Drag across for the sample rate, " + P(1).text + ", up and down for the bits, " + P(0).text); break; }
  case 3: { const thr = 0.02 + 0.98 * P(0).v, slope = Math.pow(0.05, P(1).v), f = (u) => u <= thr ? u : thr + (u - thr) * slope;
    for (let i = 0; i < ih; i += 3) rect(ix + Math.round(i * iw / ih), base - i, 1, 1, GREY);
    for (let i = 0; i < iw; i++) rect(ix + i, base - Math.round(f(i / iw) * (ih - 1)), 1, 1, c);
    rect(ix + Math.round(thr * iw), iy, 1, ih, fade(c, 0.4));
    meter(x + W + 4, y, 8, H, (1 - gr) * 2);
    pad2(x, y, W, H, dv, P(0), P(1), "Compressor: what comes out for what goes in. Past the post the line leans over. Drag across for the threshold, " + P(0).text + ", up and down for the ratio, " + P(1).text + ". The bar beside it is how much it is taking away"); break; }
  case 4: { const dr = 1 + P(3).v * 8, fold = P(4).v, sat = P(5).v, cr = P(0).v, srr = P(1).v, wb = P(2).v, q = cr > 0.01 ? Math.pow(2, 1 + 6 * (1 - cr)) : 0, n = Math.round(110 - 100 * srr);
    plot(ix, iy, iw, ih, (u) => { const uu = srr > 0.01 ? Math.floor(u * n) / n : u; let v = Math.sin(TAU * (uu * 2 + t * 0.4 + wb * 0.15 * Math.sin(t * 3 + uu * 5))) * 0.6 * dr;
      if (fold > 0.01) { const lim = 1 - fold * 0.7; while (Math.abs(v) > lim) v = v > 0 ? 2 * lim - v : -2 * lim - v; } else v = Math.max(-1, Math.min(1, v));
      v = v + (Math.tanh(v * (1 + sat * 6)) - v) * sat; return (q ? Math.round(v * q) / q : v) * 0.9; }, c);
    pad2(x, y, W, H, dv, P(3), P(4), "Destroy: the wave as it leaves. Drag across for drive, " + P(3).text + ", up and down for fold, " + P(4).text + ". Crush, sample rate, warble and saturation are the knobs under it"); break; }
  case 5: { const b = ECF_BEATS[val(P(0))], sp = Math.max(5, Math.min(iw - 8, Math.round(b / 4 * iw * 0.9))), ping = val(P(3)) === 1, off = Math.round((P(1).v * 2 - 1) * sp * 0.45);
    rect(ix, mid, iw, 1, GREY);
    taps(ping ? b * 2 : b, ping ? P(2).v * P(2).v : P(2).v, 1, 0, P(5).v * 2); taps(ping ? b * 2 : b, ping ? P(2).v * P(2).v : P(2).v, 2, (ping ? sp : 0) + Math.max(0, off), P(5).v * 2);
    text(ix + iw - 6, iy + 1, "L", DIM); text(ix + iw - 6, mid + 3, "R", DIM);
    pad2(x, y, W, H, dv, P(0), P(2), "Echo: the left side's repeats above, the right's below" + (ping ? ", going from side to side" : "") + ". Drag across for the time, " + P(0).text + ", up and down for feedback, " + P(2).text); break; }
  case 6: { const cx = ix + (iw >> 1), cy = mid, size = 10 + P(0).v * 18, g = (P(1).v - 0.5) * 2;
    for (let r = 0; r < 5; r++) { const u = fr(r / 5 - t * 0.12 * (g >= 0 ? 1 : -1) * (0.3 + Math.abs(g))), rad = 4 + u * size, n = 14 + r * 4;
      for (let a = 0; a < n; a++) { const an = a / n * TAU + u * 3 + P(2).v * Math.sin(t + a); rect(Math.round(cx + Math.cos(an) * rad * 2.2), Math.round(cy + Math.sin(an) * rad), 1, 1, fade(c, 0.25 + 0.75 * (1 - u))); } }
    for (let a = 0; a < 16; a++) rect(Math.round(cx + Math.cos(a / 16 * TAU) * 7), Math.round(cy + Math.sin(a / 16 * TAU) * 3.2), 1, 1, INK);
    pad2(x, y, W, H, dv, P(0), P(1), "Black hole: a reverb that never quite lands. The rings fall in or swell out with gravity. Drag across for size, " + P(0).text + ", up and down for gravity, " + P(1).text); break; }
  case 7: case 8: case 9: { const hz = (k === 7 ? 0.05 : 0.02) * Math.pow(k === 7 ? 160 : 200, P(0).v), d = P(1).v, ph = t * hz * TAU;
    if (k === 7) { rect(ix, mid, iw, 1, GREY); const wd = P(2).v;
      plot(ix, iy, iw, ih, (u) => Math.sin(u * 9 + Math.sin(ph) * d * 3) * 0.6, fade(c, 0.5)); plot(ix, iy, iw, ih, (u) => Math.sin(u * 9 + Math.sin(ph + 1.57 + wd * 1.57) * d * 3 + wd) * 0.6, c);
    } else if (k === 8) { const sw = 3 + (1 + Math.sin(ph)) * 0.5 * d * 9, fbk = Math.abs(P(2).v * 2 - 1);
      area(ix, iy, iw, ih, (u) => Math.pow(Math.abs(Math.cos(u * sw * Math.PI * 0.5 + 0.2)), 1 / (1 + fbk * 5)) * 0.92, c);
    } else { const st = val(P(3)) + 1, notches = Math.max(1, st >> 1), ctr = 0.15 + 0.7 * P(2).v + Math.sin(ph) * d * 0.14, fbk = P(4).v;
      area(ix, iy, iw, ih, (u) => { let v = 1; for (let i = 0; i < notches; i++) { const at = ctr + (i - (notches - 1) / 2) * 0.16, dd = Math.abs(u - at) / (0.05 - 0.03 * fbk); v = Math.min(v, Math.min(1, dd)); } return 0.12 + v * 0.8; }, c); }
    pad2(x, y, W, H, dv, P(0), k === 9 ? P(2) : P(1), (k === 7 ? "Chorus: the sound and a copy of it that drifts" : k === 8 ? "Flanger: the notches it cuts in the sound, sweeping" : "Phaser: " + (val(P(3)) + 1) + " stages cut their notches around the centre, sweeping")
      + ". Drag across for the rate, " + P(0).text + ", up and down for " + (k === 9 ? "the centre, " + P(2).text : "the depth, " + P(1).text)); break; }
  case 10: { const xl = ix + Math.round((0.12 + 0.28 * P(3).v) * iw), xh = ix + Math.round((0.55 + 0.35 * P(4).v) * iw), edges = [ix, xl, xh, ix + iw];
    rect(ix, mid, iw, 1, GREY);
    [0, 1, 2].forEach((b) => { const g = P(b).v * 2 - 1, bw = edges[b + 1] - edges[b] - 2, hh = Math.round(Math.abs(g) * (ih / 2 - 3)), kill = g <= -0.99;
      if (kill) dith(edges[b] + 1, iy + 1, bw, ih - 2, "vl", GREY); else fillr(edges[b] + 1, g >= 0 ? mid - hh : mid + 1, bw, Math.max(1, hh), g >= 0 ? c : fade(c, 0.5));
      text(edges[b] + 3, iy + 1, kill ? "KILL" : ["LOW", "MID", "HIGH"][b], kill ? REC : DIM);
      grab(edges[b] + (bw >> 1), mid - Math.round(g * (ih / 2 - 3)), dv, null, P(b), 1, ih - 6, ["Low", "Mid", "High"][b] + " band, " + P(b).text + ". Drag up for more, down for less; all the way down kills it"); });
    rect(xl, iy, 1, ih, INK); rect(xh, iy, 1, ih, INK);
    break; }
  case 11: { const amt = P(0).v, rel = 0.1 + P(3).v * 0.6, atk = 0.02 + P(2).v * 0.15, ph = (u) => fr(u * 2 - t * bpm / 240);
    area(ix, iy, iw, ih, (u) => { const q = ph(u); return 0.95 - amt * 0.85 * (q < atk ? q / atk : Math.max(0, 1 - (q - atk) / rel)); }, c);
    meter(x + W + 4, y, 8, H, (1 - gr) * 2);
    pad2(x, y, W, H, dv, P(3), P(0), "Duck: the sound dips when it is loud and comes back. Drag across for how slowly it comes back, " + P(3).text + ", up and down for how far it dips, " + P(0).text + ". The bar beside it is how far it is down now"); break; }
  case 12: { const wow = P(2).v, turn = t * (1.5 + Math.sin(t * 0.8) * wow);
    reel(ix + 14, iy + 12, 9, turn); reel(ix + iw - 15, iy + 12, 9, turn);
    for (let i = 0; i < iw - 46; i += 4) rect(ix + 23 + ((i + Math.floor(t * 20)) % (iw - 46)), iy + 21 + Math.round(Math.sin(t * 9 + i) * P(3).v * 1.5), 2, 1, fade(c, 0.6));
    { const sp = Math.max(5, Math.min(iw - 8, Math.round(ECF_BEATS[val(P(0))] / 4 * iw * 0.9))), fb = P(1).v;
      for (let i = 0, a = 1; a > 0.04 && i < 40; i++, a *= Math.min(0.97, fb)) { const bx = ix + i * sp + Math.round(Math.sin(t * 2.2 + i) * wow * 2), bh = Math.max(1, Math.round(a * 30)); if (bx > ix + iw - 4) break; rect(bx, base - bh, 3 + Math.round(P(4).v * 2), bh, i ? fade(c, 0.35 + 0.65 * a) : INK); if (fb < 0.02) break; } }
    pad2(x, y, W, H, dv, P(0), P(1), "Tape echo: repeats off a tape that does not run true. Drag across for the time, " + P(0).text + ", up and down for feedback, " + P(1).text); break; }
  case 13: { const wow = P(0).v, turn = t * (1.2 + Math.sin(t * 0.7) * wow * 1.2);
    box(ix + 8, iy + 4, iw - 16, ih - 10, c); box(ix + 30, iy + 12, iw - 60, 26, GREY);
    reel(ix + 46, iy + 25, 9, turn); reel(ix + iw - 47, iy + 25, 9, turn * 1.3);
    for (let i = 0; i < Math.round(P(2).v * 40); i++) rect(ix + 10 + Math.floor(scene.hash(i, Math.floor(t * 12), 5) * (iw - 20)), iy + 42 + Math.floor(scene.hash(i, Math.floor(t * 12), 9) * 8), 1, 1, DIM);
    if (P(3).v > 0.01 && scene.hash(Math.floor(t * 9), 1, 3) < P(3).v) rect(ix + 12 + Math.floor(scene.hash(Math.floor(t * 9), 2, 3) * (iw - 26)), iy + 41, 2, 9, INK);
    if (P(4).v > 0.01 && scene.hash(Math.floor(t * 4), 4, 3) < P(4).v * 0.7) dith(ix + 9, iy + 5, iw - 18, ih - 12, "vl", GREY);
    pad2(x, y, W, H, dv, P(0), P(2), "Cassette: wow and flutter, hiss, crackle and drop-outs. Drag across for wow, " + P(0).text + ", up and down for hiss, " + P(2).text); break; }
  case 14: { const beats = ECF_BEATS[val(P(1))], sh = val(P(4)), q = fr(t * bpm / 60 / beats), lf = sh === 0 ? Math.sin(q * TAU) : sh === 1 ? 1 - 4 * Math.abs(q - 0.5) : q < 0.5 ? 1 : -1;
    const pan = lf * P(3).v, lev = 1 - P(2).v * (0.5 + 0.5 * lf), cx = ix + (iw >> 1) + Math.round(pan * (iw / 2 - 10)), r = Math.max(2, Math.round(3 + lev * 9)), wd = P(0).v * 2 - 1;
    rect(ix + (iw >> 1), iy, 1, ih, GREY); text(ix + 2, iy + 1, "L", DIM); text(ix + iw - 7, iy + 1, "R", DIM);
    plot(ix, iy + ih - 14, iw, 12, (u) => { const qq = fr(u * 2); return (sh === 0 ? Math.sin(qq * TAU) : sh === 1 ? 1 - 4 * Math.abs(qq - 0.5) : qq < 0.5 ? 1 : -1) * 0.8; }, fade(c, 0.5));
    fillr(cx - r - Math.round(Math.abs(wd) * 8), mid - 6 - (r >> 1), 2 * r + Math.round(Math.abs(wd) * 16), r, c);
    pad2(x, y, W, H, dv, P(3), P(2), "Motion: the sound moved from side to side and up and down in level, in time. Drag across for how far it pans, " + P(3).text + ", up and down for tremolo, " + P(2).text + ". It turns once every " + P(1).text); break; }
  case 15: { const fq = P(1).v * 2 - 1, car = 2 + Math.abs(fq) * 22, shift = val(P(0)) === 1;
    rect(ix, mid, iw, 1, GREY);
    plot(ix, iy, iw, ih, (u) => Math.sin(TAU * (u * 2 + t * 0.3)) * 0.8, GREY);
    plot(ix, iy, iw, ih, (u) => shift ? Math.sin(TAU * (u * (2 + fq * 6) + t * 0.3)) * 0.8 : Math.sin(TAU * (u * 2 + t * 0.3)) * Math.sin(TAU * (u * car + t * 0.9)) * 0.8, c);
    pad2(x, y, W, H, dv, P(1), P(3), (shift ? "Rings, shifting: every part of the sound moved up or down by the same amount" : "Rings: the sound multiplied by a tone") + ". Drag across for that tone's frequency, " + P(1).text + ", up and down for feedback, " + P(3).text); break; }
  default: { const g = Math.pow(10, P(0).v * 18 / 20), ceil = Math.pow(10, (-12 + 12 * P(1).v) / 20), cy2 = Math.round(ceil * (ih / 2 - 2));
    plot(ix, iy, iw, ih, (u) => Math.max(-1, Math.min(1, Math.sin(TAU * (u * 2 + t * 0.4)) * 0.35 * g)) , GREY);
    plot(ix, iy, iw, ih, (u) => Math.max(-ceil, Math.min(ceil, Math.sin(TAU * (u * 2 + t * 0.4)) * 0.35 * g)) * 0.97, c);
    dith(ix, mid - cy2 - 1, iw, 1, "vl", INK); dith(ix, mid + cy2 + 1, iw, 1, "vl", INK);
    meter(x + W + 4, y, 8, H, (1 - gr) * 2);
    pad2(x, y, W, H, dv, P(0), P(1), "Limiter: nothing passes the two lines. Drag across for the gain into it, " + P(0).text + ", up and down for the ceiling, " + P(1).text + ". The bar beside it is how much it is holding back"); }
  }
  let kx = x;
  lab.forEach((l, i) => { const q = P(i), cw = ecfCell(k, i); if (cw > 34) numCell(dv, q, kx, y + 80, cw - 2, l, c); else knobCell(dv, q, kx, y + 76, l, 34); kx += cw; });
}

// ---- MULTI, the multisample player (docs/M0-AUDIT.md 101). Where the engine has files (the Move, the desk host) an
// instrument is loaded by its path there and the engine reads it. Where the engine is in this page it has none, so the
// page hands the instrument over (js/multi.js): from a folder of this computer, or fetched from the Move; what was
// handed over is kept in this browser under the name the project points at, "page:NAME.sfz", so a reload, an undo or
// the project opened again finds it.
const muSt = [], muHave = new Array(8).fill(null), muSrc = new Map(), muKept = new Map(), muAsks = new Map(), instLibs = { 0: false, 3: false };
let muAskN = 0, muChain = Promise.resolve(), muReady = false, muTold = null, mnav = { place: -1, rel: "" };
const isMulti = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "multi"; };
const multiPath = (t) => { const d = isMulti(t) ? find(model.tracks[t].devices, "src") : null; return d && d.path && isInstrument(d.path) ? d.path : ""; };     // (what the place held before it was MULTI's is no instrument)
const muAsk = (m, xfer) => new Promise((done) => {
  const ask = ++muAskN;
  muAsks.set(ask, done); node.port.postMessage({ multi: { ...m, ask } }, xfer || []);
  setTimeout(() => { if (muAsks.delete(ask)) done({ n: -1, ok: 0, why: "the engine did not answer" }); }, 20000);
});
const keptSrc = (key) => { const k = muKept.get(key); return k ? { main: k.main, get: async (p) => k.files.get(p.toLowerCase()) || null } : null; };
const farSrc = (place, rel) => ({ main: rel, get: async (p) => { try { const r = await fetch(libBase + "/libfile/" + place + "/" + enc(p), { cache: "no-store" }); return r.ok ? await r.arrayBuffer() : null; } catch { return null; } } });
function muKeep(key, main, files) {
  muKept.set(key, { key, main, files });
  if (KEEP) { kvPut("inst:" + key, muKept.get(key)); kvPut("insts", [...muKept.keys()]); }
}
async function multiHand(t, key) {                      // the instrument the project says track t plays, into this page's engine
  if (multiPath(t) !== key) return;
  const src = muSrc.get(key) || keptSrc(key), label = instLabel(key), nm = trackName(t);
  if (!src) { muSt[t] = { key, state: "gone" }; return; }
  const st = muSt[t] = { key, state: "loading", done: 0, n: 0 }, used = new Map(), dir = src.main.includes("/") ? src.main.slice(0, src.main.lastIndexOf("/")) : "";
  const get = async (p) => { const ab = await src.get(p); if (ab) used.set(p.toLowerCase(), ab); return ab; };
  const fail = (why) => { st.state = "failed"; say("COULD NOT READ " + label + ": " + why.toUpperCase().replace(/\.$/, "") + "."); };
  const txt = await instText(src.main, get);
  if (txt === null) return fail("its file is not there");
  const r = await muAsk({ t, kind: instKind(src.main), text: new TextEncoder().encode(txt) });
  if (r.n < 0) return fail(r.why || "it is not an instrument");
  st.n = r.n;
  let missing = 0, full = 0;
  for (let i = 0; i < r.n; i++) {
    if (multiPath(t) !== key) return;                   // the track plays something else by now
    const ab = await get(instResolve(dir, r.want[i])), d = ab ? await instDecode(ab, pcmOf, 2880000) : null;
    if (!d) missing++;
    else if (!(await muAsk({ t, i, put: d.data, frames: d.frames, ch: d.ch, rate: d.rate }, [d.data.buffer])).ok) full++;
    st.done = i + 1;
  }
  if (multiPath(t) !== key) return;
  if (r.n > 0 && missing >= r.n) return fail("none of its recordings could be found");
  await muAsk({ t, commit: 1 });
  st.state = "ready";
  if (muSrc.has(key) || !muKept.has(key)) muKeep(key, src.main, used);
  muSrc.delete(key);
  if (muTold && muTold.key === key) { muTold = null; say("LOADED " + label + " ON " + nm + ": " + (r.n - missing - full) + (r.n - missing - full === 1 ? " RECORDING" : " RECORDINGS")
    + (missing ? ". " + missing + " COULD NOT BE FOUND" : "") + (full ? ". " + full + " WERE LEFT OUT: IT IS MORE THAN A BROWSER'S ENGINE HOLDS" : "") + "."); }
}
function multiFollow() {                                // each track is given what the project says it plays, whenever that changes
  if (engine) {                                         // the engine reads its own files: only what it says of one asked for here is passed on
    const V = S.mview;
    if (muTold && V && sel.t === muTold.t && multiPath(sel.t) === muTold.key && now > muTold.at + 500 && V[0] >= 2) {
      say(V[0] === 2 ? "LOADED " + muTold.label + " ON " + trackName(sel.t) + ": " + V[1] + (V[1] === 1 ? " REGION" : " REGIONS") + (V[5] ? ". " + V[5] + " OF ITS " + V[2] + " RECORDINGS COULD NOT BE FOUND." : ".") : "COULD NOT READ " + muTold.label + ".");
      muTold = null;
    }
    return;
  }
  if (!muReady || !model || !node) return;
  for (let t = 0; t < 8; t++) {
    const want = multiPath(t);
    if (want === muHave[t]) continue;
    muHave[t] = want;
    if (!want) { node.port.postMessage({ multi: { t, drop: 1 } }); muSt[t] = null; }
    else muChain = muChain.then(() => multiHand(t, want)).catch(() => {});
  }
}
function multiSet(t, key, src, label) {                 // an instrument onto a track: a synth track becomes MULTI for it, as a sound of another synth's makes it that synth
  if (tr(t).type !== 0) return say(trackName(t) + " IS NOT A SYNTH TRACK. A MULTISAMPLE GOES ON A SYNTH TRACK.");
  if (key.length >= 160) return say("THAT FILE'S PATH IS " + key.length + " LETTERS LONG, AND A PROJECT KEEPS 159 AT THE MOST. MOVE OR RENAME IT.");
  if (!isMulti(t)) send("w_engine", t, ENGINES.indexOf("MULTI"), 0);
  if (src) muSrc.set(key, src);
  if (multiPath(t) === key) muHave[t] = null;           // the same name again: read again
  muTold = { t, key, label, at: now };
  send("w_padfile", t, 0, key);
  say("LOADING " + label + " ON " + trackName(t) + "...");
}
function multiChoose() { ui.bopen = true; browseTo("MULTISAMPLE"); keep(); }
// a folder of this computer, with an instrument in it: its files by their paths in the folder
const instPicker = document.createElement("input");
instPicker.type = "file"; instPicker.webkitdirectory = true; instPicker.multiple = true; instPicker.style.display = "none";
document.body.appendChild(instPicker);
instPicker.addEventListener("change", () => {
  const files = new Map([...instPicker.files].map((f) => [(f.webkitRelativePath || f.name).toLowerCase(), f])), t = sel.t;
  const base = new Map([...instPicker.files].map((f) => [f.name.toLowerCase(), f]));
  const mains = [...instPicker.files].filter((f) => isInstrument(f.name)).map((f) => f.webkitRelativePath || f.name).sort();
  instPicker.value = "";
  const load = (main) => multiSet(t, "page:" + main.slice(main.lastIndexOf("/") + 1), { main, get: async (p) => { const q = p.toLowerCase(), f = files.get(q) || base.get(q.slice(q.lastIndexOf("/") + 1)); return f ? await f.arrayBuffer() : null; } }, instLabel(main));     // by its path in the folder; failing that, by its name alone
  if (!mains.length) return say("THERE IS NO SFZ FILE OR DECENTSAMPLER PRESET IN THAT FOLDER.");
  if (mains.length === 1) return load(mains[0]);
  openMenu(mouse.x, mouse.y, "WHICH INSTRUMENT", mains.slice(0, 24).map((m) => ({ label: instLabel(m), tip: "Load " + m + " on " + trackName(t), pick: () => setTimeout(() => load(m), 0) })));
});
function instList(place, rel) {                         // a folder's instruments and folders, asked for once; null while it is on its way
  const key = "i" + place + ":" + rel;
  if (!libCache.has(key)) {
    libCache.set(key, null);
    fetch(libBase + "/lib/inst/" + place + (rel ? "/" + enc(rel) : ""), { cache: "no-store" }).then((r) => (r.ok ? r.json() : Promise.reject())).then((j) => libCache.set(key, j)).catch(() => libCache.set(key, { dirs: [], files: [], bad: true }));
  }
  return libCache.get(key);
}
function multiRows() {                                  // the browser's MULTISAMPLE: what is kept in this browser, and the libraries of the engine's host
  const list = [], go = (to) => () => { mnav = to; bscroll = 0; };
  if (mnav.place >= 0 && !instLibs[mnav.place]) mnav = { place: -1, rel: "" };
  if (mnav.place < 0) {
    if (!engine) list.push({ label: "LOAD A FOLDER", kind: "an instrument's folder, from this computer", icon: "folder", pin: true,
      tip: "Choose the folder an instrument lies in: its SFZ file or DecentSampler preset, with its recordings. It is loaded on " + trackName(sel.t) + " and kept in this browser", act: () => instPicker.click() });
    if (!engine) for (const k of muKept.values()) { const label = instLabel(k.key); list.push({ label, kind: "multisample", tag: "KEPT HERE", icon: "keys", load: (t) => multiSet(t, k.key, null, label),
      menu: () => openMenu(mouse.x, mouse.y, label, [{ label: "LOAD ON " + trackName(sel.t), tip: "As a double-click does", pick: () => multiSet(sel.t, k.key, null, label) },
        { label: "FORGET IT", tip: "Take " + label + " out of this browser. A track that plays it keeps playing it until the page is loaded again", pick: () => { muKept.delete(k.key); if (KEEP) { kvPut("inst:" + k.key, null); kvPut("insts", [...muKept.keys()]); } say("FORGOT " + label + "."); } }]) }); }
    for (const [p, name, what] of [[0, "MY SAMPLES", "Instruments among your own samples on " + libWhere()], [3, "SFZ LIBRARY", "The instruments of the Multisampler module on " + libWhere()]])
      if (instLibs[p]) list.push({ label: name, kind: "folder", icon: "folder", tip: what + ". Click to open it", act: go({ place: p, rel: "" }) });
    if (!list.length) list.push({ head: "NONE HERE." });
    return list;
  }
  const { place, rel } = mnav, L = instList(place, rel);
  list.push({ label: "..", kind: "the folder above", icon: "folder", pin: true, tip: "Back to the folder above", act: go(rel ? { place, rel: rel.includes("/") ? rel.slice(0, rel.lastIndexOf("/")) : "" } : { place: -1, rel: "" }) });
  if (!L) list.push({ head: "READING..." });
  else {
    L.dirs.forEach((d) => list.push({ label: d.toUpperCase(), kind: "folder", icon: "folder", tip: d + ", a folder. Click to open it", act: go({ place, rel: rel ? rel + "/" + d : d }) }));
    L.files.forEach((f) => { const label = instLabel(f), r2 = rel ? rel + "/" + f : f;
      list.push({ label, kind: "multisample", tag: /\.dspreset$/i.test(f) ? "DECENT" : "SFZ", icon: "keys", load: (t) => (libFar ? multiSet(t, "page:" + f, farSrc(place, r2), label) : multiSet(t, L.dir + "/" + f, null, label)),
        menu: () => openMenu(mouse.x, mouse.y, label, [{ label: "LOAD ON " + trackName(sel.t), tip: "As a double-click does", pick: () => (libFar ? multiSet(sel.t, "page:" + f, farSrc(place, r2), label) : multiSet(sel.t, L.dir + "/" + f, null, label)) }]) }); });
    if (!L.dirs.length && !L.files.length) list.push({ head: L.bad ? "COULD NOT BE READ." : "NOTHING HERE." });
  }
  return list;
}
// Its picture: the keys the instrument covers. A key that plays is bright, one that sounds is in the track's colour.
function drawMulti(x, y) {
  const P = (i) => par.get(i), c = PAL[sel.t], t = sel.t, V = S.mview || new Float32Array(24), path = multiPath(t), st = engine ? null : muSt[t], W = 368;
  if (!P(7)) return;
  const state = !path ? "none" : st && st.key === path && st.state !== "ready" ? st.state : engine ? ["none", "loading", "ready", "failed"][V[0] | 0] || "none" : V[0] === 2 ? "ready" : "loading";
  const ready = state === "ready", name = instLabel(path), ky = y + 13, kh = 42;
  section(x, y, W, "INSTRUMENT", ACC.dev, 74);
  if (name) text(x + W - tw(name), y, name, INK);
  let lo = ready ? V[6] | 0 : 36, hi = ready ? V[7] | 0 : 96;
  lo = Math.max(0, Math.floor(lo / 12) * 12); hi = Math.min(127, Math.ceil((hi + 1) / 12) * 12 - 1);
  if (hi - lo < 23) hi = Math.min(127, lo + 23);
  const black = (k) => [1, 3, 6, 8, 10].includes(k % 12), bit = (o, k) => ((V[o + (k >> 4)] | 0) >> (k & 15)) & 1, pos = {};
  let nw = 0;
  for (let k = lo; k <= hi; k++) if (!black(k)) nw++;
  const ww = Math.max(2, Math.floor(W / nw)), bw = Math.max(2, Math.round(ww * 0.6)), bh = Math.round(kh * 0.6);
  let wx = x + Math.floor((W - ww * nw) / 2);
  for (let k = lo; k <= hi; k++) if (!black(k)) { rect(wx, ky, ww - 1, kh, ready && bit(8, k) ? c : ready && bit(16, k) ? INK : fade(INK, 0.2)); if (k % 12 === 0 && ww >= 4) rect(wx, ky + kh + 1, ww - 1, 1, DIM); pos[k] = wx; wx += ww; }
  for (let k = lo; k <= hi; k++) if (black(k) && pos[k - 1] !== undefined && k < hi) { const bx = pos[k - 1] + ww - 1 - Math.floor(bw / 2), on = ready && bit(8, k);
    rect(bx, ky, bw, bh, on ? c : PAPER); if (ready && bit(16, k) && !on) rect(bx, ky + bh - 2, bw, 2, DIM); }
  const word = (s2, col) => { const w2 = tw(s2) + 8; fillr(x + (W - w2) / 2 | 0, ky + 14, w2, 13, PAPER); text((x + (W - w2) / 2 | 0) + 4, ky + 17, s2, col); };
  if (state === "loading") {
    const n = engine ? V[2] : st ? st.n : 0, d = engine ? V[3] : st ? st.done : 0;
    word("LOADING" + (n ? " " + d + " OF " + n : ""), INK);
    box(x, ky + kh - 8, W, 7, DIM); rect(x + 2, ky + kh - 6, Math.round((W - 4) * (n ? d / n : 0)), 3, c);
  } else if (state === "none") word("NO INSTRUMENT", DIM);
  else if (state === "failed") word("COULD NOT BE READ", ACC.warn);
  else if (state === "gone") word("NOT IN THIS BROWSER", ACC.warn);
  if (ready) {
    const line = (V[1] | 0) + (V[1] === 1 ? " REGION  " : " REGIONS  ") + (V[2] | 0) + (V[2] === 1 ? " RECORDING" : " RECORDINGS") + (V[4] ? "  " + (V[4] | 0) + " FROM DISK" : "");
    text(x, y + 61, line, DIM);
    if (V[5]) text(x + tw(line) + 8, y + 61, (V[5] | 0) + " MISSING", ACC.warn);
  }
  hit(x, ky - 2, W, kh + 4, { tip: "MULTI plays an instrument made of many recordings laid over the keys: an SFZ file or a DecentSampler preset"
    + (state === "gone" ? ". This one was loaded in another browser, and its recordings are not in this one: load its folder again" : state === "failed" ? ". This one could not be read" : "")
    + ". Click to choose one in the browser; right-click for more. A key that plays is bright, a key that sounds has the track's colour" + (ready && V[4] ? ". Its long recordings are read from the disk as they play" : ""),
    click: () => multiChoose(), menu: () => openMenu(mouse.x, mouse.y, "MULTI" + (name ? " " + name : ""), [{ label: "CHOOSE AN INSTRUMENT...", tip: "Open the browser at the instruments MULTI plays", pick: () => multiChoose() },
      ...(engine ? [] : [{ label: "LOAD A FOLDER...", tip: "Choose the folder an instrument lies in, on this computer: its SFZ file or DecentSampler preset, with its recordings", pick: () => instPicker.click() }]),
      ...(path && ready ? [{ label: "OPEN AS ZONES", tip: "This instrument's regions, the first 64, as ZONES' zones to change by hand. Each points at its recording where it is", pick: () => { send("w_zone", t, 6); say("OPENED AS ZONES."); } }] : []),
      ...(!engine && path ? [{ label: "READ IT AGAIN", tip: "Hand " + name + " to the engine again, from what this browser keeps of it", pick: () => { muHave[t] = null; muTold = { t, key: path, label: name, at: now }; } }] : [])]) });
  FG = DACC;
  [[0, "LEVEL"], [1, "TUNE"], [2, "ATTACK"], [3, "RELEASE"], [4, "CUTOFF"], [5, "RES"], [6, "VEL"], [7, "VOICES"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * GW, y + 80, l, GW));
}

// ---- ZONES, the multisampler built by hand (docs/DEVICES-PLAN.md 4). Its zones are kept in the track (the src
// device's "zones" and "groups" in the project's text); the engine plays them through MULTI's voices. Where the
// engine is in this page the sounds are handed over as MULTI's are: each zone's sound is kept in this browser under
// the name its zone gives it ("page:NAME"), and the instrument is handed over again whenever a sound changes.
const ZF = { LO: 0, HI: 1, ROOT: 2, VLO: 3, VHI: 4, GRP: 5, WHEN: 6, LOOP: 7, TUNE: 8, LEVEL: 9, PAN: 10, START: 11, END: 12, LS: 13, LE: 14 };
const ZT_NAME = ["STACK", "VELOCITY", "ROUND ROBIN", "RANDOM", "CYCLE"], ZT_TIP = ["all the zones that fit play together", "the zone whose velocity range holds the note plays; XFADE blends neighbours",
  "the next zone each time, in order", "any zone, never the same twice running", "the next zone each time, back to the first when a bar starts"];
const zoneSnd = new Map(), zHave = new Array(8).fill(null), zSt = [];
let zGeom = null, zTab = -1, zLastSeen = [-1, -1, -1, -1, -1, -1, -1, -1], zHandAt = -1e9;
const isZones = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "zones"; };
function zonesOf(t) {
  const d = isZones(t) ? find(model.tracks[t].devices, "src") : null;
  if (!d) return { zones: [], groups: [], sel: 0 };
  return { zones: (d.zones || []).map((q) => ({ path: q.path || "", z: q.z || [] })), groups: d.groups || [], sel: d.zsel | 0 };
}
const zName = (p) => !p ? "NO SOUND" : p.slice(p.lastIndexOf("/") + 1).replace(/^page:/, "").replace(/\.[^.]+$/, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23);
const zGrp = (Z, g) => Z.groups[g] || [0, 0, 0];
const zCol = (g) => PAL[(g + 4) & 7];
function zKeyOfName(name) {                             // a sound's name that ends in a note's name (C3, F#2, Bb1) or a key's number: that key
  const b = name.replace(/\.[^.]+$/, ""), m = /(?:^|[^A-Za-z])([A-Ga-g])([#sb]?)(-?\d)$/.exec(b);
  if (m) { const k = "C D EF G A B".indexOf(m[1].toUpperCase()) + (m[2] === "#" || m[2] === "s" ? 1 : m[2] === "b" ? -1 : 0) + 12 * (+m[3] + 1); if (k >= 0 && k < 128) return k; }
  const n = /(?:^|\D)(\d{2,3})$/.exec(b);
  return n && +n[1] < 128 ? +n[1] : -1;
}
function zNextKey(t) { const zs = zonesOf(t).zones; let k = -1; for (const q of zs) k = Math.max(k, q.z[ZF.HI] | 0); return k < 0 ? 60 : Math.min(127, k + 1); }
function zDropKey() {                                   // the key under the pointer, where it is over the zones' map
  const g = zGeom, m = mouse;
  if (!g || g.t !== sel.t || m.x - g.ox < g.x || m.x - g.ox >= g.x + g.w || m.y < g.y || m.y >= g.y + g.h) return -1;
  return Math.max(0, Math.min(127, g.lo + Math.floor((m.x - g.ox - g.x) / g.kw)));
}
// sounds added as zones: one on the key dropped on (or the next free one), several spread across from there, a name
// ending in a note's name or number placed by it. items: [{ path, name }]
function zonesAdd(t, items, at = -1) {
  let k = at >= 0 ? at : zNextKey(t), n = zonesOf(t).zones.length, done = 0;
  for (const q of items) {
    if (n >= 64) { say("ZONES HOLDS 64 ZONES, WHICH IS ALL IT HAS. " + (items.length - done) + " WERE LEFT OUT."); break; }
    if (q.path.length >= 160) { say("THAT FILE'S PATH IS " + q.path.length + " LETTERS LONG, AND A PROJECT KEEPS 159 AT THE MOST. MOVE OR RENAME IT."); continue; }
    const named = zKeyOfName(q.name), key = named >= 0 ? named : k;
    send("w_zone", t, 1, key, key, 0, q.path);
    if (named < 0) k = Math.min(127, k + 1);
    n++, done++;
  }
  if (done) say(done === 1 ? "ZONE ADDED: " + zName(items[0].path) + "." : done + " ZONES ADDED.");
}
async function zonesLoadFiles(t, files) {                // sound files of this computer, as zones: kept in this browser, where the engine is here
  if (engine) return say("A FILE OF THIS COMPUTER GOES ONTO THE MOVE FIRST: DROP IT ON MY SAMPLES IN THE BROWSER, THEN CLICK IT THERE.");
  const items = [], at = zDropKey();
  for (const f of files) {
    if (!/\.(wav|aif|aiff|aifc|mp3|m4a|flac|ogg)$/i.test(f.name)) continue;
    try {
      const buf = await decodeSound(await f.arrayBuffer()), path = ("page:" + f.name).slice(0, 159), q = { data: buf.data.slice(), n: buf.n, ch: buf.ch };
      zoneSnd.set(path, q);
      if (KEEP) kvPut("zsnd:" + path, q);
      items.push({ path, name: f.name });
    } catch { say("COULD NOT READ " + f.name.toUpperCase().slice(0, 40)); }
  }
  if (items.length) zonesAdd(t, items, at);
}
async function zoneData(path) {
  if (zoneSnd.has(path)) return zoneSnd.get(path);
  const q = KEEP ? await kvGet("zsnd:" + path) : null;
  if (q && q.data) { zoneSnd.set(path, q); return q; }
  for (const key of [...muSrc.keys(), ...muKept.keys()]) {        // a MULTI kept here, opened as ZONES: "page:X.sfz/" and the sound as it names it
    if (!path.startsWith(key + "/")) continue;
    const src = muSrc.get(key) || keptSrc(key), dir = src && src.main.includes("/") ? src.main.slice(0, src.main.lastIndexOf("/")) : "";
    const ab = src ? await src.get(instResolve(dir, path.slice(key.length + 1))) : null, d = ab ? await instDecode(ab, pcmOf, 2880000) : null;
    if (!d) return null;
    const z = { data: d.data, n: d.frames, ch: d.ch, rate: d.rate || 44100 };
    zoneSnd.set(path, z);
    return z;
  }
  return null;
}
const zKey = (t) => isZones(t) ? zonesOf(t).zones.map((q) => q.path).join("\n") + "|" + zonesOf(t).zones.length : null;
async function zonesHand(t, key) {                       // the track's zones' sounds, into this page's engine
  if (zKey(t) !== key) return;
  const zs = zonesOf(t).zones, txt = zs.map((q, i) => q.path && !q.path.startsWith("builtin:") ? "<region> fd_zone=" + i + " fd_sample=" + q.path + "\n" : "").join("");
  if (!txt) { node.port.postMessage({ multi: { t, drop: 1 } }); zSt[t] = { key, state: "none" }; return; }
  const r = await muAsk({ t, kind: 0, text: new TextEncoder().encode(txt) });
  if (r.n < 0) { zSt[t] = { key, state: "failed" }; return; }
  const st = zSt[t] = { key, state: "loading", n: r.n, done: 0, missing: 0, full: 0 };
  for (let i = 0; i < r.n; i++) {
    if (zKey(t) !== key) return;
    const d = await zoneData(r.want[i]);
    if (!d) st.missing++;
    else { const data = d.data.slice(0, d.n * d.ch); if (!(await muAsk({ t, i, put: data, frames: d.n, ch: d.ch, rate: d.rate || 44100 }, [data.buffer])).ok) st.full++; }
    st.done = i + 1;
  }
  if (zKey(t) !== key) return;
  await muAsk({ t, commit: 1 });
  st.state = "ready";
  if (st.full !== (zFullSaid[t] || 0)) {                // sounds past what a browser's engine holds: said once, and again when that changes (review C4)
    zFullSaid[t] = st.full;
    if (st.full) say(trackName(t) + ": " + st.full + (st.full === 1 ? " ZONE IS" : " ZONES ARE") + " SILENT HERE. ITS SOUNDS ARE MORE THAN A BROWSER'S ENGINE HOLDS. THE MOVE PLAYS THEM ALL.");
  }
}
const zFullSaid = [];
function zonesFollow() {                                // each ZONES track is handed its sounds whenever they change; and the zone that sounded is chosen
  if (!model) return;
  const V = S && S.zs, t0 = sel.t;
  if (V && isZones(t0) && V[0] >= 0 && V[4] !== zLastSeen[t0]) {     // a zone began: chosen if a note played by hand began it, not the clock's (as on the Move)
    zLastSeen[t0] = V[4];
    if (performance.now() - zHandAt < 300 && V[0] !== zonesOf(t0).sel && V[0] < zonesOf(t0).zones.length) send("w_zone", t0, 5, V[0]);
  }
  if (engine || !muReady || !node) return;
  for (let t = 0; t < 8; t++) {
    const want = zKey(t);
    if (want === zHave[t]) continue;
    const was = zHave[t];
    zHave[t] = want;
    if (want === null) { if (was !== null) { node.port.postMessage({ multi: { t, drop: 1 } }); zSt[t] = null; } }
    else muChain = muChain.then(() => zonesHand(t, want)).catch(() => {});
  }
}
// the map: the keys along the bottom, each zone a block as wide as its keys and as tall as its velocity range, in its
// group's colour; a zone sounding is lit, the chosen one outlined. big: its edges are dragged (the large view)
function zoneMap(x, y, w, h, t, Z, big) {
  const zs = Z.zones, V = S && S.zs, MV = S && S.mview, c = PAL[t], ox0 = OX;
  let lo = 36, hi = 83;
  for (const q of zs) { lo = Math.min(lo, q.z[ZF.LO] | 0); hi = Math.max(hi, q.z[ZF.HI] | 0); }
  lo = Math.max(0, Math.floor(lo / 12) * 12); hi = Math.min(127, Math.ceil((hi + 1) / 12) * 12 - 1);
  const nk = hi - lo + 1, kw = Math.max(1, Math.floor(w / nk)), mw = kw * nk, kh = big ? 20 : 9, bh = h - kh - 2, x0 = x + ((w - mw) >> 1);
  zGeom = { t, x: x0, y, w: mw, h, lo, kw, ox: OX };
  fillr(x0 - 1, y, mw + 2, bh, WELL);
  const sounding = (i) => !!V && (((i < 32 ? V[1] >>> i : V[2] >>> (i - 32)) & 1) === 1);
  const keyOn = (k) => !!MV && (((MV[8 + (k >> 4)] | 0) >> (k & 15)) & 1) === 1;
  keyStrip(x0, y + bh + 2, nk, kw, kh, lo, (i) => keyOn(lo + i) ? c : null);
  for (let o = Math.ceil(lo / 12) * 12; o <= hi && big; o += 12) text(x0 + (o - lo) * kw + 1, y + bh + 2 + kh + 2, noteName(o), DIM);
  hit(x0, y, mw, bh, { tip: zs.length ? "The zones: a block a zone, as wide as its keys and as tall as its velocity range, in its group's colour. Click one to choose it; right-click for more. Drop sounds here: one lands on the key it is dropped on, several spread across from there"
    : "No zones yet. Drop sounds here from this computer, or click one in the browser: each becomes a zone. One lands on the key it is dropped on, several spread across from there; a name that ends in a note's name or number goes to that key",
    menu: () => zMapMenu(t) });
  const blk = (q) => { const z = q.z, bx = x0 + ((z[ZF.LO] | 0) - lo) * kw, bw = ((z[ZF.HI] | 0) - (z[ZF.LO] | 0) + 1) * kw, ty = y + Math.round((127 - (z[ZF.VHI] | 0)) / 127 * (bh - 2)) + 1, by = y + Math.round((128 - (z[ZF.VLO] | 0)) / 127 * (bh - 2)) + 1; return [bx, ty, bw, Math.max(3, by - ty)]; };
  zs.forEach((q, i) => {
    const [bx, ty, bw, bht] = blk(q), g = q.z[ZF.GRP] | 0, on = sounding(i), chosen = i === Z.sel, gc = zCol(g);
    rect(bx, ty, Math.max(1, bw - 1), bht, on ? gc : fade(gc, chosen ? 0.6 : 0.35));
    if (chosen) box(bx - 1, ty - 1, bw + 1, bht + 2, INK);
    const rk = (q.z[ZF.ROOT] | 0) - lo;
    if (rk >= 0 && rk < nk) rect(x0 + rk * kw + (kw >> 1), ty, 1, bht, on ? PAPER : INK);
    if (big && bw >= 24 && bht >= 9) text(bx + 2, ty + 2, fitw(zName(q.path), bw - 4), on ? PAPER : INK);
    const tip = "Zone " + (i + 1) + ": " + zName(q.path) + ", keys " + noteName(q.z[ZF.LO] | 0) + " to " + noteName(q.z[ZF.HI] | 0) + ", root " + noteName(q.z[ZF.ROOT] | 0) + ", velocity " + (q.z[ZF.VLO] | 0) + " to " + (q.z[ZF.VHI] | 0)
      + ", group " + (g + 1) + ((q.z[ZF.WHEN] | 0) ? ", on release" : "") + ". Click to choose it" + (big ? "; drag an edge for its range, the middle to move it" : "") + "; right-click for more";
    hit(bx, ty, Math.max(2, bw - 1), bht, { tip, click: () => { send("w_zone", t, 5, i); zTab = g; },
      menu: () => zZoneMenu(t, i),
      start: big ? (p) => { const px = p.x - ox0; return { e: px < bx + 3 ? "lo" : px >= bx + bw - 4 ? "hi" : p.y < ty + 3 ? "vhi" : p.y >= ty + bht - 3 ? "vlo" : "mid", z: q.z.slice() }; } : undefined,
      drag: big ? (d, s) => { if (!s || !s.z) return; zDrag(t, i, s, Math.round(d.dx / kw), -Math.round(d.dy / Math.max(1, bh - 2) * 127)); } : undefined });
  });
}
function zDrag(t, i, s, dk, dv) {                        // a block's edge, or the whole of it, moved by dk keys and dv in velocity
  const z = s.z, set = (f, v) => { const was = zonesOf(t).zones[i]; if (was && (was.z[f] | 0) !== v) send("w_zone", t, 0, i, f, v); };
  const cl = (v, a, b) => Math.max(a, Math.min(b, v));
  if (s.e === "lo") set(ZF.LO, cl(z[ZF.LO] + dk, 0, z[ZF.HI]));
  else if (s.e === "hi") set(ZF.HI, cl(z[ZF.HI] + dk, z[ZF.LO], 127));
  else if (s.e === "vhi") set(ZF.VHI, cl(z[ZF.VHI] + dv, z[ZF.VLO], 127));
  else if (s.e === "vlo") set(ZF.VLO, cl(z[ZF.VLO] + dv, 1, z[ZF.VHI]));
  else { const k = cl(dk, -z[ZF.LO], 127 - z[ZF.HI]); set(ZF.LO, z[ZF.LO] + k); set(ZF.HI, z[ZF.HI] + k); set(ZF.ROOT, cl(z[ZF.ROOT] + k, 0, 127)); }
}
function zZoneMenu(t, i) {
  const q = zonesOf(t).zones[i];
  if (!q) return;
  const z = q.z, rel = (z[ZF.WHEN] | 0) === 1, loop = (z[ZF.LOOP] | 0) === 1, key = typeof lastPitch === "number" ? lastPitch : -1;
  openMenu(mouse.x, mouse.y, "ZONE " + (i + 1) + " " + zName(q.path), [
    { label: "SET ROOT FROM THE KEY", tip: key >= 0 ? "The root becomes " + noteName(key) + ", the key played last" : "Play a key first", pick: () => { if (key >= 0) { send("w_zone", t, 0, i, ZF.ROOT, key); say("ROOT " + noteName(key) + "."); } } },
    { label: rel ? "ON PRESS" : "ON RELEASE", tip: rel ? "It plays when the key goes down" : "It plays when the key comes up, softer the longer it was held (its group's RELEASE FADE)", pick: () => { send("w_zone", t, 0, i, ZF.WHEN, rel ? 0 : 1); say(rel ? "ZONE " + (i + 1) + " PLAYS ON PRESS." : "ZONE " + (i + 1) + " PLAYS ON RELEASE."); } },
    { label: loop ? "LOOP OFF" : "LOOP ON", tip: loop ? "It plays once through" : "It loops between its loop points while the key is held", pick: () => send("w_zone", t, 0, i, ZF.LOOP, loop ? 0 : 1) },
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((g) => g !== (z[ZF.GRP] | 0)).map((g) => ({ label: "INTO GROUP " + (g + 1), tip: "Group " + (g + 1) + " chooses its zones by " + ZT_NAME[zGrp(zonesOf(t), g)[0] | 0], pick: () => { send("w_zone", t, 0, i, ZF.GRP, g); zTab = g; } })),
    { label: "DUPLICATE", tip: "A copy of this zone, as the last", pick: () => { send("w_zone", t, 4, i); say("ZONE " + (i + 1) + " DUPLICATED."); } },
    { label: "REMOVE", tip: "Take this zone out", pick: () => { send("w_zone", t, 2, i); say("ZONE " + (i + 1) + " REMOVED."); } }]);
}
function zMapMenu(t) {
  const Z = zonesOf(t), zs = Z.zones, n = zs.length, c = zs[Z.sel];
  const lo0 = n ? Math.min(...zs.map((q) => q.z[ZF.LO] | 0)) : 36, hi0 = n ? Math.max(...zs.map((q) => q.z[ZF.HI] | 0)) : 96;
  openMenu(mouse.x, mouse.y, "ZONES", [
    { label: "ADD A SAMPLE...", tip: "Choose a sound file: it becomes a zone. Sounds from the browser are clicked there", pick: () => { pickNew = false; picker.click(); } },
    ...(n > 1 ? [{ label: "SPREAD EVENLY", tip: "The zones laid side by side over " + noteName(lo0) + " to " + noteName(hi0) + " in the order of their roots, each as wide as the others; their roots stay", pick: () => {
      const order = zs.map((q, i) => i).sort((a, b) => (zs[a].z[ZF.ROOT] - zs[b].z[ZF.ROOT]) || a - b), span = (hi0 - lo0 + 1) / n;
      order.forEach((i, k) => { const a = Math.round(lo0 + k * span), b = Math.max(a, Math.round(lo0 + (k + 1) * span) - 1); send("w_zone", t, 0, i, ZF.LO, a); send("w_zone", t, 0, i, ZF.HI, b); });
      say("ZONES SPREAD EVENLY OVER " + noteName(lo0) + " TO " + noteName(hi0) + "."); } },
    { label: "ONE ZONE A KEY", tip: "Each zone on one key of its own, from " + noteName(lo0) + " up, in their order", pick: () => {
      zs.forEach((q, i) => { const k = Math.min(127, lo0 + i); send("w_zone", t, 0, i, ZF.LO, k); send("w_zone", t, 0, i, ZF.HI, k); send("w_zone", t, 0, i, ZF.ROOT, k); });
      say("ONE ZONE A KEY, FROM " + noteName(lo0) + "."); } }] : []),
    ...(c ? [{ label: "VELOCITY LAYERS FROM THE CHOSEN", tip: "The zones over the chosen zone's keys share the velocities between them, softest first, and their group chooses by VELOCITY", pick: () => {
      const a = c.z[ZF.LO] | 0, b = c.z[ZF.HI] | 0, g = c.z[ZF.GRP] | 0, ly = zs.map((q, i) => i).filter((i) => (zs[i].z[ZF.HI] | 0) >= a && (zs[i].z[ZF.LO] | 0) <= b), m = ly.length;
      ly.forEach((i, k) => { send("w_zone", t, 0, i, ZF.VLO, Math.max(1, Math.round(1 + k * 127 / m))); send("w_zone", t, 0, i, ZF.VHI, Math.min(127, Math.round((k + 1) * 127 / m))); send("w_zone", t, 0, i, ZF.GRP, g); });
      send("w_zone", t, 3, g, 0, 1);
      say(m + (m === 1 ? " VELOCITY LAYER" : " VELOCITY LAYERS") + " IN GROUP " + (g + 1) + "."); } }] : [])]);
}
function zoneState(t) {
  const V = S.mview || new Float32Array(24), st = engine ? null : zSt[t], n = zonesOf(t).zones.length;
  if (!n) return "none";
  if (st && st.state !== "ready") return st.state;
  return engine ? ["none", "loading", "ready", "failed"][V[0] | 0] || "none" : V[0] === 2 ? "ready" : "loading";
}
function drawZones(x, y) {
  const P = (i) => par.get(i), t = sel.t, Z = zonesOf(t), W = 368, n = Z.zones.length, q = Z.zones[Z.sel], st = zoneState(t);
  if (!P(14)) return;
  section(x, y, W, "ZONES", ACC.dev, 74);
  const full = !engine && zSt[t] && zSt[t].full || 0;          // (sounds past what a browser's engine holds: those zones are silent here, review C4)
  const head = n + (n === 1 ? " ZONE" : " ZONES") + (st === "loading" ? "  LOADING" : st === "failed" ? "  NOT READ" : full ? "  " + full + " SILENT" : "");
  text(x + W - tw(head), y, head, st === "failed" || full ? ACC.warn : DIM);
  zoneMap(x, y + 13, W, 46, t, Z, false);
  if (!n) { const w2 = tw("DROP SOUNDS HERE") + 8, bx = x + ((W - w2) >> 1); fillr(bx, y + 22, w2, 13, PAPER); text(bx + 4, y + 25, "DROP SOUNDS HERE", DIM); }
  if (q) text(x, y + 63, fitw("ZONE " + (Z.sel + 1) + "  " + zName(q.path) + "  " + noteName(q.z[ZF.LO] | 0) + "-" + noteName(q.z[ZF.HI] | 0) + "  ROOT " + noteName(q.z[ZF.ROOT] | 0) + "  GROUP " + ((q.z[ZF.GRP] | 0) + 1) + ((q.z[ZF.WHEN] | 0) ? "  RELEASE" : ""), W), INK);
  FG = DACC;
  [[0, "LEVEL"], [1, "TUNE"], [2, "ATTACK"], [3, "RELEASE"], [4, "CUTOFF"], [5, "RES"], [10, "F ENV"], [11, "GLIDE"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * GW, y + 80, l, GW));
}
// a zone's number as a number under its name, dragged up and down (the large view's)
function zNum(x, y, w, label, t, i, f, v, show, lo, hi, per, tip) {
  const over = hit(x, y, w, 18, { tip: label + " " + show + ". " + tip, start: () => v, drag: (d, v0) => { const nv = Math.max(lo, Math.min(hi, v0 - d.dy * per)); send("w_zone", t, 0, i, f, nv); } });
  text(x, y, label, over ? INK : DIM); text(x, y + 9, show, PAL[t]);
}
function drawZonesBig(x, top, Wd, h) {
  const t = sel.t, Z = zonesOf(t), P = (i) => par.get(i), c = PAL[t], q = Z.zones[Z.sel], mh = Math.max(50, Math.min(200, h - 160));
  if (!P(14)) return;
  zoneMap(x + 4, top + 4, Wd - 8, mh, t, Z, true);
  let y = top + mh + 18;
  // the groups, as tabs, each with its TRIGGER; the tab chosen is the chosen zone's group unless one was clicked
  const g = zTab >= 0 ? zTab : q ? q.z[ZF.GRP] | 0 : 0, G = zGrp(Z, g);
  for (let k = 0; k < 8; k++) {
    const nz = Z.zones.filter((zq) => (zq.z[ZF.GRP] | 0) === k).length;
    button(x + 4 + k * 64, y, 60, 13, "GROUP " + (k + 1) + (nz ? " " + nz : ""), k === g, { tip: "Group " + (k + 1) + ": " + nz + (nz === 1 ? " zone" : " zones") + ", chosen by " + ZT_NAME[zGrp(Z, k)[0] | 0], click: () => { zTab = k; } }, zCol(k));
  }
  y += 16;
  text(x + 4, y + 3, "TRIGGER", DIM);
  const tb = Math.min(80, Math.floor((Wd - 186) / 5)), fx = x + 46 + 5 * tb + 6;
  ZT_NAME.forEach((wd, k) => button(x + 46 + k * tb, y, tb - 4, 13, wd, (G[0] | 0) === k, { tip: "TRIGGER " + wd + ": " + ZT_TIP[k], click: () => { send("w_zone", t, 3, g, 0, k); say("GROUP " + (g + 1) + " CHOOSES BY " + wd + "."); } }, zCol(g)));
  const xf = +G[1] || 0, rf = +G[2] || 0;
  { const over = hit(fx, y - 3, 46, 18, { tip: "XFADE " + Math.round(xf * 100) + " %: how far VELOCITY blends a zone into its neighbours. Drag up or down", start: () => xf, drag: (d, v0) => send("w_zone", t, 3, g, 1, Math.max(0, Math.min(1, v0 - d.dy / 110))) });
    text(fx, y - 3, "XFADE", over ? INK : DIM); text(fx, y + 6, Math.round(xf * 100) + " %", (G[0] | 0) === 1 ? c : GREY); }
  { const over = hit(fx + 50, y - 3, 76, 18, { tip: "RELEASE FADE " + rf.toFixed(1) + " s: a release zone of this group plays softer the longer its key was held, and not at all past this. 0: always as loud. Drag up or down", start: () => rf, drag: (d, v0) => send("w_zone", t, 3, g, 2, Math.max(0, Math.min(10, v0 - d.dy / 20))) });
    text(fx + 50, y - 3, "REL FADE", over ? INK : DIM); text(fx + 50, y + 6, rf ? rf.toFixed(1) + " S" : "OFF", c); }
  y += 18;
  // the chosen zone: its sound's wave with START, END and the loop drawn over it, and every number of it
  if (q) {
    const z = q.z, d = zoneSnd.get(q.path), ww = Math.min(300, Math.floor(Wd * 0.38)), wh = 34;
    text(x + 4, y, fitw("ZONE " + (Z.sel + 1) + "  " + zName(q.path), ww), INK);
    fillr(x + 4, y + 10, ww, wh, WELL);
    if (d && d.n > 1) {
      const step = d.n / ww;
      for (let i = 0; i < ww; i++) { let m = 0; for (let j = Math.floor(i * step), e = Math.min(d.n, Math.floor((i + 1) * step)); j < e; j += Math.max(1, (e - j) >> 4)) m = Math.max(m, Math.abs(d.data[j])); const a = Math.max(1, Math.round(m * (wh - 4) / 2)); rect(x + 4 + i, y + 10 + (wh >> 1) - a, 1, 2 * a, fade(c, 0.7)); }
    } else text(x + 10, y + 22, engine ? "THE WAVE IS ON THE MOVE" : "NOT IN THIS BROWSER", DIM);
    const mark = (f, col) => rect(x + 4 + Math.round(Math.max(0, Math.min(1, z[f])) * (ww - 1)), y + 10, 1, wh, col);
    mark(ZF.START, INK); mark(ZF.END, INK);
    if ((z[ZF.LOOP] | 0) === 1) { mark(ZF.LS, ACC.warn); mark(ZF.LE, ACC.warn); }
    const by = y + 48;
    button(x + 4, by, 70, 13, (z[ZF.WHEN] | 0) ? "ON RELEASE" : "ON PRESS", (z[ZF.WHEN] | 0) === 1, { tip: "WHEN it plays: click for " + ((z[ZF.WHEN] | 0) ? "on press" : "on release"), click: () => send("w_zone", t, 0, Z.sel, ZF.WHEN, (z[ZF.WHEN] | 0) ? 0 : 1) }, c);
    button(x + 78, by, 46, 13, "LOOP", (z[ZF.LOOP] | 0) === 1, { tip: "LOOP " + ((z[ZF.LOOP] | 0) ? "on: it loops between its loop points while held" : "off: it plays once through"), click: () => send("w_zone", t, 0, Z.sel, ZF.LOOP, (z[ZF.LOOP] | 0) ? 0 : 1) }, c);
    button(x + 128, by, 70, 13, "DUPLICATE", false, { tip: "A copy of this zone, as the last", click: () => send("w_zone", t, 4, Z.sel) }, c);
    button(x + 202, by, 58, 13, "REMOVE", false, { tip: "Take this zone out", click: () => send("w_zone", t, 2, Z.sel) }, c);
    const pc = (v) => (v * 100).toFixed(1) + " %", cx = x + ww + 14, cw = Math.min(70, Math.floor((Wd - ww - 18) / 6));
    const cells = [["LOW", ZF.LO, noteName(z[ZF.LO] | 0), 0, 127, 0.2], ["HIGH", ZF.HI, noteName(z[ZF.HI] | 0), 0, 127, 0.2], ["ROOT", ZF.ROOT, noteName(z[ZF.ROOT] | 0), 0, 127, 0.2], ["VEL LOW", ZF.VLO, String(z[ZF.VLO] | 0), 1, 127, 0.5],
      ["VEL HIGH", ZF.VHI, String(z[ZF.VHI] | 0), 1, 127, 0.5], ["TUNE", ZF.TUNE, (z[ZF.TUNE] > 0 ? "+" : "") + (+z[ZF.TUNE]).toFixed(2), -48, 48, 0.05], ["LEVEL", ZF.LEVEL, (+z[ZF.LEVEL]).toFixed(1) + " DB", -60, 12, 0.2], ["PAN", ZF.PAN, (+z[ZF.PAN]).toFixed(2), -1, 1, 0.01],
      ["START", ZF.START, pc(z[ZF.START]), 0, 1, 0.002], ["END", ZF.END, pc(z[ZF.END]), 0, 1, 0.002], ["L START", ZF.LS, pc(z[ZF.LS]), 0, 1, 0.002], ["L END", ZF.LE, pc(z[ZF.LE]), 0, 1, 0.002]];
    cells.forEach(([l, f, s2, lo, hi, per], k) => zNum(cx + (k % 6) * cw, y + Math.floor(k / 6) * 24, cw - 4, l, t, Z.sel, f, +z[f], s2, lo, hi, per, "Drag up or down"));
  } else text(x + 4, y + 20, "NO ZONE CHOSEN. DROP SOUNDS ON THE MAP, OR CLICK ONE IN THE BROWSER.", DIM);
  y += 66;
  FG = DACC;
  const kw = Math.min(62, Math.floor((Wd - 8) / 7));      // the values the device's own panel has no room for (it is under this, with the other eight)
  [[6, "VELOCITY"], [7, "VOICES"], [8, "DECAY"], [9, "SUSTAIN"], [12, "LFO RATE"], [13, "LFO PITCH"], [14, "LFO FILT"]]
    .forEach(([id, l], i) => knobCell(2, P(id), x + 4 + i * kw, y, l, kw));
}

// ---- the inserts
function drawDrive(x, y, dv, m) {                     // what comes out for what goes in; the dot rides it as loud as the track
  const P = (i) => m.get(i), c = PAL[sel.t];
  if (!P(3)) return;
  const g = 1 + P(0).v * P(0).v * 12, f = (v) => Math.tanh(v * g) / Math.tanh(g), a = Math.sin(now / 70) * level();
  dith(x + 30, y, 1, 60, "hl", GREY); dith(x, y + 30, 60, 1, "vl", GREY);
  plot(x, y, 60, 60, (u) => f(u * 2 - 1));
  rect(x + 29 + Math.round(a * 29), y + 29 - Math.round(f(a) * 29), 3, 3, c);
  pad2(x, y, 60, 60, dv, P(1), P(0), "Drive " + P(0).text + ". Drag up and down for drive, across for tone " + P(1).text);
  knobCell(dv, P(2), x + 66, y + 6, "MIX", 38, "", 27);
  [[0, "DRIVE"], [1, "TONE"], [3, "LEVEL"]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 34, y + 72, l, 34));
}
function drawCrush(x, y, dv, m) {                     // a sine as the effect leaves it: fewer bits, fewer samples
  const P = (i) => m.get(i), c = PAL[sel.t];
  if (!P(2)) return;
  const q = Math.pow(2, 1 + 6 * (1 - P(0).v)), n = Math.round(6 + 58 * Math.pow(1 - P(1).v, 2)), ph = now / 2400;
  plot(x, y, 104, 60, (u) => Math.sin(2 * Math.PI * (u * 1.5 + ph)) * 0.9, GREY);
  plot(x, y, 104, 60, (u) => Math.round(Math.sin(2 * Math.PI * (Math.floor(u * n) / n * 1.5 + ph)) * q) / q * 0.9, c);
  pad2(x, y, 104, 60, dv, P(1), P(0), "Crush. Drag across for fewer samples " + P(1).text + ", up and down for fewer bits " + P(0).text);
  [[0, "BITS"], [1, "RATE"], [2, "MIX"]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 34, y + 72, l, 34));
}
function drawFilterIns(x, y, dv, m) {
  const P = (i) => m.get(i);
  if (!P(2)) return;
  filterPic(x, y, 114, 60, dv, P(0), P(1), val(P(2)), -1);
  choice(x, y + 68, 114, dv, P(2), ["LOW", "BAND", "HIGH"]);
  knobCell(dv, P(0), x + 13, y + 86, "FREQ", 44, "", 19); knobCell(dv, P(1), x + 57, y + 86, "RES", 44, "", 19);
}

function drawComp(x, y, dv, m) {                      // what comes out for what goes in, bent over at the threshold; the dot is the track now, the meter how much is held back
  const P = (i) => m.get(i), c = PAL[sel.t];
  if (!P(3)) return;
  const thr = P(0).v * 48 - 48, ratio = Math.max(1, val(P(1))), f = (db) => db < thr ? db : thr + (db - thr) / ratio, slot = dv < 6 ? dv - 4 : dv - 8;
  const gr = S.insgr ? S.insgr[slot] : 1, lv = Math.max(-48, 20 * Math.log10(Math.max(0.004, tr(sel.t).meter)));
  dith(x, y, 60, 60, "d12");
  line(x, y + 59, x + 59, y, GREY);
  plot(x, y, 60, 60, (u) => f(u * 48 - 48) / 24 + 1);
  const tx = x + Math.round((thr + 48) / 48 * 59);
  dith(tx, y, 1, 60, "hl", INK);
  rect(x + Math.round((lv + 48) / 48 * 59) - 1, y + 59 - Math.round((f(lv) + 48) / 48 * 59) - 1, 3, 3, INK);
  pad2(x, y, 60, 60, dv, P(0), P(1), "Compressor. Drag across for the threshold " + P(0).text + ", up and down for the ratio " + P(1).text);
  meter(x + 66, y, 8, 60, (1 - gr) * 2.5);
  text(x + 78, y + 2, "HOLDS", DIM); text(x + 78, y + 12, "BACK", DIM);
  text(x + 78, y + 26, (gr < 0.999 ? (20 * Math.log10(gr)).toFixed(1) : "0.0"), gr < 0.999 ? c : DIM); text(x + 78, y + 36, "DB", DIM);
  [[0, "THR"], [1, "RATIO"], [2, "REL"], [3, "GAIN"]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 31, y + 72, l, 31));
}
function drawEq(x, y, dv, m) {                        // what the three bands do across the range: a handle each, dragged up and down, the middle one across too
  const P = (i) => m.get(i), w = 142, h = 60;
  if (!P(3)) return;
  const gl = (P(0).v - 0.5) * 30, gm = (P(1).v - 0.5) * 30, gh = (P(3).v - 0.5) * 30, fm = 200 * Math.pow(30, P(2).v), F = (u) => 30 * Math.pow(600, u), U = (f) => Math.log(f / 30) / Math.log(600);
  const at = (u) => { const f = F(u), q = Math.log2(f / fm); return gl / (1 + (f / 150) ** 2) + gm * Math.exp(-q * q / 1.3) + gh * (f / 5000) ** 2 / (1 + (f / 5000) ** 2); };
  const Y = (db) => y + (h >> 1) - Math.round(Math.max(-15, Math.min(15, db)) / 15 * ((h >> 1) - 1));
  rect(x, y + (h >> 1), w, 1, GREY);
  g.globalAlpha = 0.22; g.fillStyle = FG;
  for (let i = 0; i < w; i++) { const yy = Y(at(i / (w - 1))), mid = y + (h >> 1); g.fillRect(x + i, Math.min(yy, mid), 1, Math.abs(yy - mid) + 1); }
  g.globalAlpha = 1;
  plot(x, y, w, h, (u) => Math.max(-15, Math.min(15, at(u))) / 15 * (1 - 2 / h));
  grab(x + Math.round(U(150) * (w - 1)), Y(gl), dv, null, P(0), w, h, "Low band " + P(0).text + ". Drag up and down");
  grab(x + Math.round(U(fm) * (w - 1)), Y(gm), dv, P(2), P(1), w * 0.62, h, "Middle band " + P(1).text + " at " + P(2).text + ". Drag across for where, up and down for how much");
  grab(x + Math.round(U(5000) * (w - 1)), Y(gh), dv, null, P(3), w, h, "High band " + P(3).text + ". Drag up and down");
  [[0, "LOW"], [1, "MID"], [2, "FREQ"], [3, "HIGH"]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 35, y + 72, l, 35));
}
// ---- the returns and the master
// The delay's picture is the same whether the delay is a return's or sits in a track's chain: it is drawn from whichever
// device's values it is given (m), and its controls name that device (dv). So with the reverb's below.
function drawDelay(x, y, dv = 6, m = fx[0], last = "RETURN") {       // the echoes: how far apart, how fast they fade, which side; the one sounding now is lit
  const P = (i) => m.get(i), c = PAL[sel.t];
  if (!P(4)) return;
  const steps = [0.5, 2 / 3, 1, 4 / 3, 2, 3, 4, 6, 8][val(P(0))], gap = 8 + Math.round(steps * 5), fb = P(1).v * 0.95, wdt = P(3).v, tone = P(2).v;
  const beat = S.state[0] > 0 ? Math.floor(now / (steps * 15000 / S.state[1])) : -1, n = Math.floor(186 / gap);
  rect(x, y + 32, 190, 1, GREY);
  for (let k = 0; k <= n; k++) {
    const hgt = Math.max(1, Math.round(Math.pow(fb, k) * 30)), up = wdt < 0.3 || k % 2 === 0, lit = beat >= 0 && beat % (n + 1) === k, dull = Math.pow(tone, k * 0.5);
    const bx = x + k * gap, by = up ? y + 32 - hgt : y + 33;
    if (lit) rect(bx, by, 4, hgt, c); else if (dull > 0.6) rect(bx, by, 4, hgt); else dith(bx, by, 4, hgt, dull > 0.3 ? "d75" : "d50");
  }
  pad2(x, y, 190, 64, dv, P(0), P(1), "Delay. Drag across for the time " + P(0).text + ", up and down for feedback " + P(1).text);
  [[0, "TIME"], [1, "FEEDBK"], [2, "TONE"], [3, "WIDTH"], [4, last]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 38, y + 76, l));
}
function drawReverb(x, y, dv = 7, m = fx[1], o = 5, last = "RETURN") {      // the room: more dots for a longer tail, wider for a bigger room, thinner at the top when damped
  const P = (i) => m.get(i - 5 + o), c = PAL[sel.t];
  if (!P(9)) return;
  const size = P(5).v, dec = P(6).v, damp = P(7).v, pre = Math.round(P(8).v * 30), n = 50 + Math.round(dec * 170), tick = Math.floor(now / 130), loud = Math.min(1, (dv === 7 ? S.state[5] : tr(sel.t).meter) * 2);
  const rnd = (i) => fr(Math.sin(i * 127.1) * 43758.5453);
  rect(x + pre, y, 1, 64, GREY);
  for (let i = 0; i < n; i++) {
    const u = Math.pow(rnd(i), 1.6 - dec), px = pre + u * (60 + size * 126), spread = 31 * (1 - u * damp * 0.8), py = 32 + (rnd(i + 500) * 2 - 1) * spread;
    if (px > 188 || fr(rnd(i + tick) * 7) < 0.25) continue;                   // a quarter of them out at any moment: it shimmers
    rect(x + Math.round(px), y + Math.round(py), u < 0.25 ? 2 : 1, u < 0.25 ? 2 : 1, u < 0.1 + loud * 0.5 ? c : u > 0.7 ? GREY : INK);
  }
  pad2(x, y, 190, 64, dv, P(6), P(5), "Reverb. Drag across for decay " + P(6).text + ", up and down for size " + P(5).text);
  [[5, "SIZE"], [6, "DECAY"], [7, "DAMP"], [8, "PREDLY"], [9, last]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 38, y + 76, l));
}
function drawChorus(x, y) {                           // two copies drifting against the straight line of the sound
  const P = (i) => fx[2].get(i), c = PAL[sel.t];
  if (!P(12)) return;
  const hz = 0.05 * Math.pow(120, P(10).v), d = P(11).v, ph = now / 1000 * hz * 2 * Math.PI;
  rect(x, y + 32, 116, 1, GREY);
  plot(x, y, 116, 64, (u) => Math.sin(u * 9 + Math.sin(ph) * d * 3) * (0.25 + d * 0.6));
  plot(x, y, 116, 64, (u) => Math.sin(u * 9 + Math.sin(ph + 1.57) * d * 3 + 1) * (0.25 + d * 0.6), c);
  pad2(x, y, 116, 64, 8, P(10), P(11), "Chorus. Drag across for rate " + P(10).text + ", up and down for depth " + P(11).text);
  [[10, "RATE"], [11, "DEPTH"], [12, "RETURN"]].forEach(([id, l], i) => knobCell(8, P(id), x + i * 38, y + 76, l));
}
// ---- an audio track's player, and the picture of a clip's sound that it and the clip editor share
// The outline of the chosen clip's sound, w dots wide: the stretch that plays is in the track's colour and the rest
// grey; in SLICE mode a tick stands where each piece begins; a white line runs where LOOP is reading. The left half
// drags the stretch's start, the right half its end.
function soundPic(x, y, w, h, tall) {
  const t = sel.t, c = sel.c, q = clipOf(model, t, c), au = q.au, col = PAL[t], wv = S.wave, mode = par.get(0) ? val(par.get(0)) : 0;
  well(x - 1, y - 1, w + 2, h + 2);
  if (!au) {
    const m1 = recHere(t, c) && recOn() ? (recState() === 1 ? "WAITING FOR THE BAR" : "RECORDING") : "NO SOUND IN THIS CLIP", m2 = recHere(t, c) && recOn() ? "PRESS REC AGAIN TO END" : tall ? "PRESS REC, DROP A SOUND FILE ON THE PAGE, OR CLICK HERE TO CHOOSE ONE" : "DROP A FILE OR PRESS LOAD";
    text(x + ((w - tw(m1)) >> 1), y + (h >> 1) - 9, m1, INK); text(x + Math.max(2, (w - tw(m2)) >> 1), y + (h >> 1) + 2, fitw(m2, w), DIM);
    hit(x, y, w, h, { tip: "Clip " + (c + 1) + " holds no sound yet. Click to choose a sound file, or drop one on the page", click: () => picker.click() });
    return;
  }
  const as = au[1], ae = au[2], xs = Math.round(as * (w - 1)), xe = Math.max(xs + 2, Math.round(ae * (w - 1)) + 1);
  for (let i = 0; i < w; i++) { const bh = Math.max(1, Math.round(wv[4 + Math.floor(i * 128 / w)] / 255 * (h - 2))); rect(x + i, y + ((h - bh) >> 1), 1, bh, i >= xs && i < xe ? col : GREY); }
  if (mode === 1 && par.get(1)) {                       // SLICE: where each piece begins
    const per = [4, 2, 1, 0.5][val(par.get(1))] || 1, n = Math.max(1, Math.round(q.len / per));
    if ((xe - xs) / n >= 3) for (let k = 0; k < n; k++) rect(x + xs + Math.round(k * (xe - xs) / n), y, 1, tall ? 6 : 4, INK);
  }
  rect(x + xs, y, 1, h, INK); rect(x + xs, y, 4, 3, INK);
  rect(x + xe - 1, y, 1, h, INK); rect(x + xe - 4, y + h - 3, 4, 3, INK);
  if (S.live[0] >= 0 && S.live[2] === c && S.state[0] > 0) rect(x + Math.round(S.live[0] * (w - 1)), y, 1, h, "#ffffff");
  const mid = (xs + xe) >> 1, pc = (v) => Math.round(v * 100) + " percent";
  hit(x, y, mid, h, { tip: "The stretch starts " + pc(as) + " of the way into the sound. Drag across to move where it starts", start: () => as, drag: (d, v0) => send("w_audioclip", t, c, 1, 0, Math.max(0, Math.min(ae - 0.005, v0 + d.dx / w))), menu: () => audioMenu(t, c) });
  hit(x + mid, y, w - mid, h, { tip: "The stretch ends " + pc(ae) + " of the way into the sound. Drag across to move where it ends", start: () => ae, drag: (d, v0) => send("w_audioclip", t, c, 2, 0, Math.max(as + 0.005, Math.min(1, v0 + d.dx / w))), menu: () => audioMenu(t, c) });
}
// how far from its own speed REPITCH plays the chosen clip's stretch, in semitones; null when that is not known
function loopShift() {
  const q = clipOf(model, sel.t, sel.c), secs = S.live[1];
  if (!q.au || !(secs > 0)) return null;
  return 12 * Math.log2(secs * (q.au[2] - q.au[1]) / (q.len * 15 / S.state[1]));
}
function drawLoop(x, y, dv, m) {
  const P = (i) => m.get(i);
  if (!P(5)) return;
  const mode = val(P(0)), sh = loopShift();
  section(x, y, 242, ["REPITCH: AS LONG AS THE CLIP", "SLICE: EACH PIECE ON ITS BEAT", "FREE: AT ITS OWN SPEED", "WARP: THE CLIP'S TIME, ITS OWN PITCH"][mode] || "LOOP", ACC.dev);
  soundPic(x, y + 12, 242, 54, false);
  choice(x, y + 72, 178, dv, P(0), ["REPITCH", "SLICE", "FREE", "WARP"]);      // (WARP: stretched to the clip's length at its own pitch, docs/M0-AUDIT.md 123)
  choice(x + 182, y + 72, 60, dv, P(4), ["FWD", "REV"]);
  if (mode === 1) knobCell(dv, P(1), x, y + 92, "GRID"); else if (mode === 0) {                // REPITCH has no grid: say what it does to the pitch instead
    const s = sh == null ? "" : Math.abs(sh) < 0.05 ? "OWN" : (sh > 0 ? "+" : "") + sh.toFixed(1);
    if (sh != null) { const u = Math.abs(sh) < 0.05 ? "SPEED" : "SEMI"; text(x + ((40 - tw("PITCH")) >> 1), y + 96, "PITCH", DIM); text(x + ((40 - tw(s)) >> 1), y + 106, s, INK); text(x + ((40 - tw(u)) >> 1), y + 116, u, DIM); }
    hit(x, y + 92, 40, 34, { tip: sh == null ? "Launch the clip to see how far from its own speed the sound is played" : Math.abs(sh) < 0.05 ? "The sound is played at its own speed and pitch" : "To last the clip's length the sound is played " + Math.abs(sh).toFixed(1) + " semitones " + (sh > 0 ? "up" : "down") + ". Change the clip's length, or choose SLICE to keep its pitch" });
  }
  if (mode !== 0) knobCell(dv, P(2), x + 40, y + 92, "PITCH");
  if (mode === 1) knobCell(dv, P(3), x + 80, y + 92, "LENGTH");
  knobCell(dv, P(5), x + 200, y + 92, "LEVEL");
}
// The pulse gate: one quarter note of its pulses. A block is as wide as the gate stays open and the gap after it as
// low as it shuts; soft edges lean. The bar under it is what it lets through now.
function drawGate(x, y, dv, m) {
  const P = (i) => m.get(i), c = PAL[sel.t];
  if (!P(3)) return;
  const n = [1, 2, 3, 4, 6, 8][val(P(0))] || 4, depth = P(1).v, width = 0.05 + 0.9 * P(2).v, sm = P(3).v, slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv], open = S.insgr ? Math.max(0, Math.min(1, S.insgr[slot])) : 1;
  const w = 152, h = 58, pw = (w - 4) / n, low = Math.round((h - 6) * (1 - depth));
  well(x, y, w, h + 6);
  for (let k = 0; k < n; k++) {
    const bx = x + 2 + Math.round(k * pw), ow = Math.max(1, Math.round(pw * width)), gw = Math.round((k + 1) * pw) - Math.round(k * pw) - ow, lean = Math.min(gw, Math.round(sm * gw * 0.8));
    rect(bx, y + 3, ow, h - 6, c);
    for (let i = 0; i < gw; i++) { const hh = i < lean ? Math.round(low + (h - 6 - low) * (1 - (i + 1) / (lean + 1))) : low; rect(bx + ow + i, y + h - 3 - Math.max(1, hh), 1, Math.max(1, hh), i < lean ? fade(c, 0.75) : hh > 1 ? fade(c, 0.5) : GREY); }
  }
  rect(x + 2, y + h, Math.round((w - 4) * open), 3, INK);
  pad2(x, y, w, h + 6, dv, P(2), P(1), "Pulse gate, " + P(0).text + " notes. Drag across for how much of each pulse is open, " + P(2).text + ", up and down for how far it shuts between them, " + P(1).text);
  [[0, "RATE"], [1, "DEPTH"], [2, "WIDTH"], [3, "SMOOTH"]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 38, y + 76, l));
}
// LOFI, three pictures to drag on: the wave as it leaves (driven, with fewer samples and fewer levels); the sine it is
// multiplied by; and a tape of what the device has just done, a block every tenth of a second: the sound passing, a
// hole, or a piece played again. The tape is the device's own word (its meter), not a guess at it.
const lofiTape = new Map();
function drawLofi(x, y, dv, m) {
  const P = (i) => m.get(i), c = PAL[sel.t];
  if (!P(7)) return;
  const slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv], st = S.insgr && S.insgr[slot] !== undefined ? S.insgr[slot] : 1;
  const bits = 16 - val(P(0)), q = bits >= 16 ? 0 : Math.pow(2, bits - 1), n = Math.round(4 + 92 * Math.pow(1 - P(2).v, 2)), d = P(1).v, gn = 1 + d * d * 40, wet = Math.min(1, d * 8), ph = now / 2400;
  const drive = (v) => v + (Math.tanh(v * gn) / Math.tanh(Math.min(gn, 4)) - v) * wet, crush = (v) => q <= 0 ? v : Math.abs(v) < 0.002 ? 0 : (Math.floor(v * q) + 0.5) / q;
  well(x, y, 104, 60);
  plot(x + 2, y + 2, 100, 56, (u) => Math.sin(TAU * (u * 1.5 + ph)) * 0.6, GREY);
  plot(x + 2, y + 2, 100, 56, (u) => crush(drive(Math.sin(TAU * (Math.floor(u * n) / n * 1.5 + ph)) * 0.6)) * 0.95, c);
  pad2(x, y, 104, 60, dv, P(2), P(0), "The wave as it leaves. Drag across to keep fewer samples, " + P(2).text + ", up and down for fewer bits, " + P(0).text + ". Drive " + P(1).text + " flattens its tops");
  const dep = P(5).v, cyc = 1 + 5 * P(4).v, mp = now / 1000 * (0.4 + 3 * P(4).v), mod = (u) => 1 - dep + dep * Math.sin(TAU * (u * cyc + mp));
  well(x + 108, y, 60, 60);
  rect(x + 110, y + 30, 56, 1, GREY);
  plot(x + 110, y + 2, 56, 56, (u) => -Math.abs(mod(u)) * 0.9, fade(c, 0.5));
  plot(x + 110, y + 2, 56, 56, (u) => Math.abs(mod(u)) * 0.9, c);
  pad2(x + 108, y, 60, 60, dv, P(4), P(5), "The sine the sound is multiplied by. Drag across for how fast, " + P(4).text + ", up and down for how much, " + P(5).text);
  const key = sel.t + ":" + dv;
  let h = lofiTape.get(key);
  if (!h) lofiTape.set(key, h = { t: now, a: new Array(19).fill(1), low: 1 });
  h.low = Math.min(h.low, st);                          // the least it was since the last block: a short hole is not missed
  if (now - h.t >= 100) { h.a.push(h.low); h.a.shift(); h.t = now; h.low = 1; }
  well(x + 172, y, 104, 60);
  h.a.forEach((v, i) => {
    const bx = x + 175 + i * 5, last = i === h.a.length - 1;
    if (v < 0.25) rect(bx, y + 44, 4, 2, GREY);         // a hole: nothing there
    else if (v < 0.75) { rect(bx, y + 18, 4, 28, fade(c, 0.5)); rect(bx, y + 18, 4, 2, INK); }      // a piece played again
    else rect(bx, y + 18, 4, 28, c);
    if (last) rect(bx, y + 50, 4, 2, INK);              // now
  });
  text(x + 176, y + 4, st < 0.25 ? "HOLE" : st < 0.75 ? "FROZEN" : "", INK);
  pad2(x + 172, y, 104, 60, dv, P(6), P(3), "What it has just done: the sound passing, a hole, or a piece played again. Drag across for more freezes, " + P(6).text + ", up and down for more holes, " + P(3).text + ". A frozen piece is " + P(7).text + " long");
  [[0, "BITS"], [1, "DRIVE"], [2, "REDUX"], [3, "DROP"], [4, "RATE"], [5, "DEPTH"], [6, "FRZ"], [7, "TIME"]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 34 + 2, y + 72, l, 34));
}
function drawChorusFx(x, y, dv, m) {                  // the chorus on a track: the same picture, its own three values
  const P = (i) => m.get(i), c = PAL[sel.t];
  if (!P(2)) return;
  const hz = 0.05 * Math.pow(120, P(0).v), d = P(1).v, ph = now / 1000 * hz * 2 * Math.PI, amt = 0.2 + P(2).v * 0.6;
  rect(x, y + 32, 116, 1, GREY);
  plot(x, y, 116, 64, (u) => Math.sin(u * 9 + Math.sin(ph) * d * 3) * amt);
  plot(x, y, 116, 64, (u) => Math.sin(u * 9 + Math.sin(ph + 1.57) * d * 3 + 1) * amt, c);
  pad2(x, y, 116, 64, dv, P(0), P(1), "Chorus. Drag across for rate " + P(0).text + ", up and down for depth " + P(1).text);
  [[0, "RATE"], [1, "DEPTH"], [2, "MIX"]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 38, y + 76, l));
}
function drawMaster(x, y) {                           // what leaves: the signal, the line glue holds it to, and how hard it is holding
  const P = (i) => fx[3].get(i), c = PAL[sel.t];
  if (!P(14)) return;
  const thr = 1 - 0.8 * P(14).v, gr = 1 - Math.max(0, Math.min(1, S.live[5])), out = Math.min(1, S.state[5]);
  scope(x, y, 150, 64, S.mscope, FG, 0.9);
  if (P(14).v > 0.01) { dith(x, y + 32 - Math.round(thr * 28), 150, 1, "vl", c); dith(x, y + 32 + Math.round(thr * 28), 150, 1, "vl", c); }
  pad2(x, y, 150, 64, 9, P(13), P(14), "Master. Drag up and down for glue " + P(14).text + ", across for drive " + P(13).text);
  meter(x + 156, y, 8, 64, gr * 3); meter(x + 168, y, 8, 64, out);
  text(x + 154, y + 68, "GR", DIM); text(x + 167, y + 68, "OUT", DIM);
  knobCell(9, P(13), x, y + 76, "DRIVE"); knobCell(9, P(14), x + 38, y + 76, "GLUE");
}

// ---- the MIDI effects (docs/DEVICES-PLAN.md 1.1, 2.5, 2.6). They sit between the sequencer and the instrument, four
// at most, in the order a note passes them; pink is theirs. Each is a picture to drag and a few values; what a device
// has to explain is its help, in the Info box. MONITOR changes nothing: it shows what reaches its place.
const MIDIC = "#f25fa7";
const SCALE_IV = [[0, 2, 4, 5, 7, 9, 11], [0, 2, 3, 5, 7, 8, 10], [0, 2, 3, 5, 7, 9, 10], [0, 2, 4, 5, 7, 9, 10], [0, 2, 4, 6, 7, 9, 11], [0, 1, 3, 5, 7, 8, 10], [0, 1, 3, 5, 6, 8, 10],
  [0, 2, 3, 5, 7, 8, 11], [0, 2, 3, 5, 7, 9, 11], [0, 2, 4, 7, 9], [0, 3, 5, 7, 10], [0, 3, 5, 6, 7, 10]];      // the project's twelve scales (core/model.c), for SCALE's picture
const mfxOf = (t) => model && model.tracks[t] ? model.tracks[t].devices.filter((d) => d.role === "midi").sort((a, b) => a.at - b.at) : [];
const mfxKinds = () => CAT ? CAT.types.filter((y) => y.cat === "midi").sort((a, b) => a.kind - b.kind) : [];      // the kinds there are, each with its number for MIDI_FX
const chosenMfx = () => seldev.startsWith("mfx") && !showMaster ? +seldev.slice(3) : -1;
const MFX_HELP = {
  monitor: "MONITOR shows what passes and changes nothing. The list is the last notes, newest at the top: each one's name and velocity. The keys under it light for the notes sounding now. NOTES lists each note as it begins; ALL lists its end too, as a row of its own. HOLD stops the list so it can be read. First among the MIDI effects it shows what is played; last, what the instrument gets. EXPAND opens its large view: the last 64, with the time each came, its length and where it came from.",
  transpose: "TRANSPOSE moves every note by SEMIS semitones and OCTAVE octaves. The picture is a note and where it lands on the keys: drag across it for SEMIS. A note moved past the lowest or the highest note there is is dropped. CHANCE is how many of the notes are moved: one that fails goes through untouched.",
  scale: "SCALE keeps every note in a scale: a note outside it goes down to the nearest note that is in it. The twelve cells are an octave from the root, lit where the scale has a note. TRACK uses the track's own scale, or the project's (a track with no scale lets every note through); OWN uses the ROOT and SCALE here. Drag across the cells for the root. CHANCE is how many notes are put in the scale: one that fails goes through untouched.",
  chance: "CHANCE lets a share of the notes through and drops the rest. The sixteen cells are that share, lit: drag up or down on them, or turn the knob.",
  mono: "MONO lets one note sound at a time: a new note ends the one before it. CHANCE is how many notes do so: one that fails sounds with the others.",
  arp: "ARP plays the keys held one after another, in its PATTERN, at its RATE, over so many OCTAVES. ON plays while keys are held; 1-SHOT plays its notes once a key; ONCE plays the keys through once; HOLD goes on after the keys are let go. Drag the pattern's picture for another. Its two patterns have lengths of their own: click a MOD step for its kind (PLAY, REST, TIE, REPEAT, an octave down or up, POWER, CHORD, or a key held by its number); drag a TRANSPOSE bar up or down for its semitones. RESET says when the patterns start again; QUANT when the arp starts, on the beat or at once. EXPAND opens its large view. On the Move its steps are its mod pattern: hold one and turn the wheel for its kind, knob 1 for its semitones.",
  repeat: "REPEAT strikes each held note again and again at its RATE, each on its own clock. ON and HOLD go on; ONCE and 1-SHOT strike REPEATS times. FADE VEL makes the strikes grow louder or softer from VEL START to VEL END; FADE RATE speeds them up or slows them down from RATE START to RATE END. RATE's first, HZ, strikes so many times a second. The picture is the strikes, as loud as each will be: drag across it for REPEATS.",
  chord: "CHORD makes a chord of each note. BASIC: one of 37 chords (CUSTOM: your own six), BALANCE saying how loud each note of it is and in which octave. INTERVAL: notes stacked in thirds from the note's place in a scale, then voiced (VOICING, SPREAD, ROTATE, QUARTAL, UP DOWN). The picture is the keys: the chord on C, each note's bar as loud as it plays. CHANCE is how many notes become chords: one that fails plays alone.",
  randomnote: "RANDOM NOTE moves each note by chance: by up to NOTE- or NOTE+ semitones, OCT- or OCT+ octaves, its velocity by VEL- or VEL+. LENGTH holds the notes longer; DELAY holds them back, from DELAY to TO. The box is how far a note may move; a dot lights for each note sounding. CHANCE is how many are moved: one that fails goes through as it came.",
  select: "SELECT sends each note to one of the next COUNT MIDI effects and past the rest: in turn (UP or DOWN) or by chance (RND). Put it before two or three others, say a CHORD and a HARMONIZE, so each note gets one of them. CHANCE is how many notes are sent: one that fails passes all of them.",
  choralroot: "CHORALROOT makes a chord of each note, the root, from its eight chord keys: the types DIM, MIN, MAJ and SUS over the extensions 6, M7 (the minor seventh), MAJ7 and 9, which stack. With LOCK on a key clicked stays down; off, it counts while held. VOICING moves the lowest note up an octave a step, or the highest down; BASS adds the root again, low. KEY snaps roots to its scale, and a root with no chord key plays the chord that belongs on it there. SECRET lets two types make a power chord (DIM and SUS), an augmented one (MAJ and SUS) or a minor fourth chord (MIN and SUS). STYLE says what a chord key does while a root is down: SIMPLE nothing, ADVANCED plays the chord again, FREE also sounds the last root's chord with no root down. EXT: a late extension adds its note, or strikes the chord. The chord pads keep a chord sounding: click an empty one; click a kept one to play it, right-click to clear it. PERFORM plays the chord in time: STRUM and HARP one note after another RATE apart, SLOP unevenly, ARP and PATTERN on the clock at DIV. CHANCE: a note that fails goes through alone.",
  rake: "RAKE puts the notes held into it round a ring, in STYLE's order and again an octave up for each step of RANGE. A pick goes round with momentum and each note it crosses sounds, as hard as it goes; nothing plays by itself. Drag round the ring to spin it, and let go while moving to keep it turning; click it to stop. FRICTION slows it (none: it turns for ever). GATE is each note's length. ENGINE: STRUM goes round; WALL turns back at the top; CHIMES hangs each note as a pendulum that two meeting both sound; WIND the same with a silent pick. Its LFO swings the pick (LFO is how far); QUANTIZE moves each note toward the grid by AMOUNT. LATCH keeps the last chord on the ring. On the Move the wheel is the pick, and a press of it stops it.",
  griii: "GRIII plays four drum voices while the transport runs: KICK, SNARE, HAT and PERC, each a ring of LENGTH steps with its density's share of them hit, spread evenly and turned by ROTATE, at RATE times the sixteenths. Notes that come in go through beside it. Click a ring to choose its voice and set its numbers under the rings (NOTE is the pad it plays); double-click a ring to mute it. CHAOS adds hits by chance each bar, faint on the rings; HUMAN moves velocity and time; SWING holds back every other step; FILL is half as dense again; DROP fades the groups out in turn, percussion, snare, hats, kick, then the hats come back. KEEP B keeps what is set as a second scene, and SCENE slides toward it. Its map engine (Grids) waits on a licence question; this is its Euclid engine.",
  harmonize: "HARMONIZE plays more notes with each note: up to seven, NOTE 2 to NOTE 8, each so many semitones from it, or OFF. ORIGINAL plays the note itself as well. The picture is the keys: the note in white, each other note where it lands. Drag a mark across to move it; drag it up out of the picture to switch it off. CHANCE is how many notes are harmonized: one that fails plays alone.",
};
const MFX_W = { monitor: 146, transpose: 96, scale: 112, chance: 96, mono: 96, harmonize: 122, arp: 370, repeat: 176, chord: 130, randomnote: 150, select: 94, choralroot: 402, rake: 196, griii: 250 };
const mfxSlot = (dv) => dv - 18;
const iv = (p) => p ? val(p) : 0;
function keyStrip(x, y, n, kw, h, first, lit) {          // a strip of keys: the black ones dark, a lit one in its colour
  for (let i = 0; i < n; i++) { const k = (first + i) % 12, blk = [1, 3, 6, 8, 10].includes((k + 12) % 12), c = lit && lit(i); rect(x + i * kw, y, kw - 1, h, c || (blk ? OFF : DIM)); }
}
// A MONITOR's list from the engine (core.h, FD_ZMON): { now, n, nps, running, sounding(p), ev(i) }; null where there is none
function monView(slot) {
  const m = S && S.mon;
  if (!m || !(m[0] >> slot & 1)) return null;
  const o = m.byteOffset + 4 + slot * 800, dv = new DataView(m.buffer, o, 800);
  return { now: dv.getUint32(0, true), n: dv.getUint8(4), nps: dv.getUint8(8), running: dv.getUint8(12), sounding: (p) => (dv.getUint8(16 + (p >> 3)) >> (p & 7) & 1) === 1,
    ev: (i) => { const r = 32 + 12 * i; return { tick: dv.getInt32(r, true), len: dv.getInt32(r + 4, true), pitch: dv.getUint8(r + 8), vel: dv.getUint8(r + 9), from: dv.getUint8(r + 10) }; } };
}
const monFrom = (t, f) => f === 0 ? "CLIP" : f === 1 ? "PAD" : f === 2 ? "MIDI IN" : f >= 32 ? ((d) => d && CAT.byType.get(d.type) ? CAT.byType.get(d.type).name : "MIDI FX")(find(model.tracks[t].devices, "midi", f - 32)) : f >= 8 ? trackName(f - 8) : "";
// the clock's ticks: 4608 a quarter (core/model.c, FD_SPEED_TICKS: 1152 a step at 1X). Shown as bar, beat and 96ths of the beat
const QT = 4608;
const monTime = (tk) => tk < 0 ? "STOPPED" : (Math.floor(tk / (4 * QT)) + 1) + "." + (Math.floor(tk / QT) % 4 + 1) + "." + String(Math.floor((tk % QT) / 48)).padStart(2, "0");
const monLen = (n) => { if (n < 0) return "HELD"; const q = Math.round(n / 48), w = { 6: "1/64", 12: "1/32", 16: "1/16T", 24: "1/16", 32: "1/8T", 36: "1/16.", 48: "1/8", 64: "1/4T", 72: "1/8.", 96: "1/4", 144: "1/4.", 192: "1/2", 288: "1/2.", 384: "1/1" }; for (const k in w) if (Math.abs(q - k) <= Math.max(1, k / 24)) return w[k]; return (q / 96).toFixed(2) + " BEATS"; };
function monSay(t, slot) {                                // the newest note, said
  const v = monView(slot);
  for (let i = 0; v && i < v.n; i++) { const e = v.ev(i); if (e.vel) return "THE LAST NOTE: " + noteName(e.pitch) + ", VELOCITY " + e.vel + ", FROM " + monFrom(t, e.from) + "."; }
  return "NO NOTE HAS PASSED YET.";
}
function drawMonitor(x, y, dv, m) {
  const P = (i) => m.get(i), slot = mfxSlot(dv), v = monView(slot), bw = 138, t = sel.t;
  if (!P(0)) return;
  well(x, y, bw, 76, MIDIC);
  let row = 0;
  for (let i = 0; v && i < v.n && row < 7; i++) {
    const e = v.ev(i);
    if (!e.vel && val(P(0)) === 0) continue;
    const c = row ? DIM : INK, vt = e.vel ? String(e.vel) : "END";
    text(x + 4, y + 4 + row * 10, noteName(e.pitch), c); text(x + bw - 5 - tw(vt), y + 4 + row * 10, vt, c);
    row++;
  }
  if (!row) text(x + 4, y + 4, "NOTHING YET", GREY);
  hit(x, y, bw, 76, { tip: "MONITOR: " + monSay(t, slot).toLowerCase() + " Click EXPAND for the last 64" });
  // the keys sounding now: four octaves, from the lowest sounding one's C
  let lo = 127; for (let p = 0; v && p < 128; p++) if (v.sounding(p)) { lo = p; break; }
  const first = lo === 127 ? 48 : Math.max(0, Math.min(80, lo - (lo % 12)));
  keyStrip(x, y + 82, 34, 4, 14, first, (i) => v && v.sounding(first + i) ? INK : null);
  choice(x, y + 104, 64, dv, P(0), ["NOTES", "ALL"], MIDIC);
  button(x, y + 118, 30, 10, "HOLD", val(P(1)) === 1, { tip: val(P(1)) ? "HOLD is on: the list is stopped. Click to let it run" : "Click to stop the list, to read it", click: () => setPar(dv, P(1), val(P(1)) ? 0 : 1) }, MIDIC);
}
function drawTranspose(x, y, dv, m) {
  const P = (i) => m.get(i);
  if (!P(2)) return;
  well(x, y, 88, 52, MIDIC);
  const tot = iv(P(0)) + 12 * iv(P(1)), from = tot >= 0 ? 3 : 18, to = Math.max(0, Math.min(21, from + tot)), kx = (i) => x + 4 + i * 4;
  keyStrip(x + 4, y + 30, 21, 4, 16, 0, (i) => i === to ? INK : i === from ? GREY : null);
  if (to !== from) { const a = Math.min(kx(from), kx(to)) + 1, b = Math.max(kx(from), kx(to)) + 1; rect(a, y + 22, b - a, 1, MIDIC); rect(kx(to) + 1, y + 20, 1, 5, MIDIC); }
  const lab = (tot > 0 ? "+" : "") + tot + " ST"; text(x + 44 - (tw(lab) >> 1), y + 6, lab, from + tot !== to ? DIM : INK);
  hit(x, y, 88, 52, { tip: "TRANSPOSE " + lab.trim() + ". Drag across: a key's width a semitone", start: () => iv(P(0)),      // a key's width a semitone, as the keys are drawn
    drag: (d, v0) => setPar(dv, P(0), (Math.max(-24, Math.min(24, v0 + Math.round(d.dx / 4))) + 24) / 48), dbl: () => resetPar(dv, P(0)) });
  knobCell(dv, P(0), x, y + 58, "SEMIS"); knobCell(dv, P(1), x + 38, y + 58, "OCTAVE"); knobCell(dv, P(2), x, y + 96, "CHANCE");
}
function drawScale(x, y, dv, m) {
  const P = (i) => m.get(i), T = model.tracks[sel.t], s = S.state;
  if (!P(3)) return;
  well(x, y, 104, 52, MIDIC);
  const own = val(P(0)) === 1, src = T.ssrc | 0, none = !own && src === 1;
  const root = own ? val(P(1)) : src === 2 ? T.sroot | 0 : s[13] | 0, sc = own ? val(P(2)) : src === 2 ? T.sscale | 0 : s[14] | 0, ivs = SCALE_IV[sc] || SCALE_IV[0];
  for (let i = 0; i < 12; i++) fillr(x + 5 + i * 8, y + 16, 7, 22, none ? GREY : ivs.includes(i) ? MIDIC : OFF);
  text(x + 5, y + 4, none ? "NO SCALE" : (NOTEN[root] || "C") + " " + (SCALEN[sc] || ""), none ? GREY : DIM);
  if (own) pad2(x, y, 104, 52, dv, P(1), null, "SCALE " + P(1).text + " " + P(2).text + ". Drag across for the root");
  else hit(x, y, 104, 52, { tip: none ? "The track has no scale: every note passes. Click OWN for one of this device's own" : "SCALE follows the " + (src === 2 ? "track's own scale" : "project's scale") + ": " + (NOTEN[root] || "") + " " + (SCALEN[sc] || "") + ". Click OWN for one of its own" });
  choice(x, y + 58, 64, dv, P(0), ["TRACK", "OWN"], MIDIC);
  numCell(dv, P(1), x, y + 74, 38, "ROOT", MIDIC, own ? "" : "it follows the track");
  numCell(dv, P(2), x + 40, y + 74, 60, "SCALE", MIDIC, own ? "" : "it follows the track");
  knobCell(dv, P(3), x, y + 98, "CHANCE");
}
function drawChanceMfx(x, y, dv, m) {
  const P = (i) => m.get(i);
  if (!P(0)) return;
  well(x, y, 88, 52, MIDIC);
  const n = Math.round(P(0).v * 16);
  for (let i = 0; i < 16; i++) { const on = (Math.floor((i + 1) * n / 16) - Math.floor(i * n / 16)) > 0; fillr(x + 6 + (i % 8) * 10, y + 12 + (i >> 3) * 16, 8, 12, on ? MIDIC : OFF); }
  pad2(x, y, 88, 52, dv, null, P(0), "CHANCE " + P(0).text + ". Drag up or down");
  knobCell(dv, P(0), x + 20, y + 62, "CHANCE", 46, "", 27);
}
function drawMono(x, y, dv, m) {
  const P = (i) => m.get(i);
  if (!P(0)) return;
  well(x, y, 88, 52, MIDIC);
  const cut = P(0).v;
  rect(x + 8, y + 14, 34, 8, MIDIC); rect(x + 42, y + 14, 20, 8, fade(MIDIC, 0.3 + 0.7 * (1 - cut))); rect(x + 42, y + 30, 36, 8, MIDIC); rect(x + 42, y + 10, 1, 32, INK);
  hit(x, y, 88, 52, { tip: "MONO: a new note ends the one before it" });
  knobCell(dv, P(0), x, y + 58, "CHANCE");
}
function drawHarmonize(x, y, dv, m) {
  const P = (i) => m.get(i);
  if (!P(8)) return;
  well(x, y, 114, 52, MIDIC);
  const LO = -12, n = 37, kw = 3, kx = (st) => x + 2 + (Math.max(LO, Math.min(LO + n - 1, st)) - LO) * kw;      // the keys: an octave under the note to two above
  keyStrip(x + 2, y + 38, n, kw, 10, 0, (i) => i === -LO ? GREY : null);
  if (val(P(0))) rect(kx(0), y + 8, 2, 28, INK);
  for (let k = 1; k <= 7; k++) {
    const p = P(k), st = iv(p);
    if (!p || !st) continue;
    const hx = kx(st), hh = 10 + ((k * 7) % 4) * 4;
    const ov = hit(hx - 2, y + 36 - hh, 6, hh + 2, { tip: "NOTE " + (k + 1) + ": " + p.text + ". Drag across to move it; up out of the picture to switch it off", start: () => st,
      drag: (d, v0) => { if (d.dy < -24) { if (iv(p)) setPar(dv, p, 24 / 48); return; } const to = Math.max(-24, Math.min(24, v0 + Math.round(d.dx / kw))); setPar(dv, p, (to + 24) / 48); } });
    rect(hx, y + 36 - hh, 2, hh, ov ? INK : MIDIC);
  }
  button(x, y + 58, 44, 10, "ORIGINAL", val(P(0)) === 1, { tip: val(P(0)) ? "ORIGINAL is on: the note itself plays as well. Click to play only the others" : "Click to play the note itself as well", click: () => setPar(dv, P(0), val(P(0)) ? 0 : 1) }, MIDIC);
  for (let k = 1; k <= 7; k++) { const p = P(k); if (p) numCell(dv, { ...p, text: p.text.replace(/ ST$/, "") }, x + ((k - 1) % 4) * 28, y + 72 + Math.floor((k - 1) / 4) * 22, 27, "N" + (k + 1), iv(p) ? MIDIC : GREY, "", "NOTE " + (k + 1)); }      // (as the picture words them: "+7", not "+7 ST")
  knobCell(dv, P(8), x + 84, y + 94, "CHANCE");
}
// ---- group 2's MIDI effects (docs/DEVICES-PLAN.md 2.1 to 2.5; pictures 01, 02 and 04)
// what a MIDI effect that plays by itself is doing, from the engine (core/view.c, w_zview): 32 bytes a place
const zView = (slot) => { const z = S && S.zv; return z && z.length >= 128 ? z.subarray(slot * 32, slot * 32 + 32) : null; };
// a MIDI effect's numbers beside its values (DEVICES-PLAN.md 1.1.2): the ARP's two patterns, CHORD's CUSTOM
const mfxDev = (slot) => model && find(model.tracks[sel.t].devices, "midi", slot);
const blobOf = (slot) => { const d = mfxDev(slot); return (i) => d && d.blob ? d.blob[i] | 0 : 0; };
function blobSet(slot, i, v) {
  const d = mfxDev(slot);
  if (!d) return;
  if (!d.blob) d.blob = [];
  while (d.blob.length <= i) d.blob.push(0);
  if (d.blob[i] === v) return;
  d.blob[i] = v;                                         // (the page's copy at once; the engine's comes back with the project)
  send("w_mblob", sel.t, 18 + slot, i, v);
}
const setInt = (dv, p, n) => setPar(dv, p, (n - p.min) / (p.max - p.min || 1));
function inl(dv, p, x, y, w, label, c = MIDIC, lw = 34, num = false) {      // a value on one line after its name, dragged up and down; num: the number alone
  if (!p) return;
  const over = turn(dv, p, x, y - 1, w, 9, p.label);
  text(x, y, label, over ? INK : DIM); text(x + lw, y, num ? String(val(p)) : fitv(p.text, w - lw), c);
}
// ARP (2.1): a step's kind, as the mod pattern's cells draw it and as the Move says it
const ARPK = ["PLAY", "REST", "TIE", "REPEAT", "LO -OCT", "HI +OCT", "POWER", "CHORD", "NOTE 1", "NOTE 2", "NOTE 3", "NOTE 4", "NOTE 5", "NOTE 6"];
const ARPK_TIP = ["the arp's next note", "nothing: the arp waits", "the note before held on", "the note before again", "the next note an octave down",
  "the next note an octave up", "the next note with its fifth", "the next note with the keys held as a chord", ...[1, 2, 3, 4, 5, 6].map((n) => "the key held " + n + (n === 1 ? "st" : n === 2 ? "nd" : n === 3 ? "rd" : "th") + " from the bottom")];
function arpGlyph(cx, cy, k, c) {
  if (k === 0) rect(cx - 1, cy - 1, 3, 3, c);
  else if (k === 2) rect(cx - 4, cy - 1, 9, 2, c);
  else if (k === 3) { box(cx - 3, cy - 3, 7, 7, c); rect(cx - 1, cy - 1, 3, 3, c); }
  else if (k === 4 || k === 5) { const u = k === 5 ? -1 : 1; rect(cx, cy - 3, 1, 7, c); rect(cx - 1, cy + 2 * u, 3, 1, c); rect(cx - 2, cy + 3 * u, 5, 1, c); }
  else if (k === 6) { rect(cx - 3, cy - 2, 7, 1, c); rect(cx - 3, cy + 1, 7, 1, c); }
  else if (k === 7) { rect(cx - 3, cy - 3, 7, 1, c); rect(cx - 3, cy, 7, 1, c); rect(cx - 3, cy + 3, 7, 1, c); }
  else if (k >= 8) text(cx - 2, cy - 3, String(k - 7), c);
}
let arpSel = 0;                                          // the step last clicked, whose kind and semitones are written under the patterns
function arpKindMenu(slot, i) {
  const B = blobOf(slot);
  arpSel = i;
  openMenu(mouse.x, mouse.y + 8, "MOD STEP " + (i + 1), ARPK.map((nm, k) => ({ label: nm, on: B(i) === k, tip: nm + ": " + ARPK_TIP[k],
    pick: () => { blobSet(slot, i, k); say("MOD STEP " + (i + 1) + ": " + nm + "."); } })));
}
// a pattern's path for four keys, the lowest 0, as the arp walks them (core/midifx.c's ar_walk, shortened)
const ARPPATH = [[0, 1, 2, 3], [3, 2, 1, 0], [0, 1, 2, 3, 2, 1], [3, 2, 1, 0, 1, 2], [0, 1, 2, 3, 3, 2, 1, 0], [3, 2, 1, 0, 0, 1, 2, 3], [0, 3, 1, 2], [1, 2, 0, 3],
  [0, 3, 1, 2, 1, 2, 0, 3], [3, 0, 3, 1, 3, 2], [3, 0, 3, 1, 3, 2, 3, 1], [0, 1, 0, 2, 0, 3], [0, 1, 0, 2, 0, 3, 0, 2], [2, 0, 3, 1, 3, 0], [1, 3, 0, 2, 0, 3], [2, 0, 3, 1], [1, 3, 0, 2]];
function arpPath(x, y, w, h, pat, z, c) {               // the keys held as the arp walks them, else the pattern on four keys
  let L = [], n = 4;
  if (z && z[2]) { n = z[2]; for (let i = 0; i < 16 && z[16 + i]; i++) L.push(z[16 + i] - 1); }
  if (!L.length) L = ARPPATH[pat] || ARPPATH[0], n = 4;
  let px = -1, py = -1;
  L.forEach((r, i) => {
    const qx = x + Math.round(L.length > 1 ? i * (w - 3) / (L.length - 1) : (w - 3) / 2), qy = y + h - 3 - Math.round(n > 1 ? r * (h - 3) / (n - 1) : (h - 3) / 2);
    if (px >= 0) line(px + 1, py + 1, qx + 1, qy + 1, fade(c, 0.6));
    rect(qx, qy, 3, 3, c); px = qx; py = qy;
  });
}
const ARPMODE_TIP = ["ON: it plays while keys are held", "1-SHOT: it plays its notes once for each key", "ONCE: it plays the keys through once and stops", "HOLD: it goes on after the keys are let go, until new ones come"];
function drawArp(x, y, dv, m) {
  const P = (i) => m.get(i), slot = mfxSlot(dv), B = blobOf(slot), z = zView(slot), c = MIDIC;
  if (!P(12)) return;
  // PATTERN: its path, the mode, how it starts again and when
  text(x, y, "PATTERN", c);
  well(x, y + 9, 72, 44, c);
  arpPath(x + 5, y + 13, 62, 36, val(P(1)), z, z && z[3] ? INK : c);
  pad2(x, y + 9, 72, 44, dv, P(1), null, "PATTERN " + P(1).text + ". Drag across for another");
  text(x + 36 - (tw(fitw(P(1).text, 72)) >> 1), y + 57, fitw(P(1).text, 72), INK);
  ["ON", "1-SHOT", "ONCE", "HOLD"].forEach((wd, i) => button(x + (i % 2) * 37, y + 67 + (i >> 1) * 13, 35, 11, wd, val(P(0)) === i, { tip: ARPMODE_TIP[i], click: () => setInt(dv, P(0), i) }, c));
  inl(dv, P(7), x, y + 97, 74, "RESET"); inl(dv, P(8), x, y + 107, 74, "QUANT"); inl(dv, P(9), x, y + 117, 74, "VEL");
  // STEPS: the mod pattern's sixteen cells, the transpose pattern's sixteen bars, each with its own length
  const sx = x + 80, cw = 11, ml = val(P(11)), tl = val(P(12));
  text(sx, y, "STEPS", c);
  text(sx, y + 10, "MOD", DIM); inl(dv, P(11), sx + 150, y + 10, 30, "LEN", c, 18, true);
  for (let i = 0; i < 16; i++) {
    const cx = sx + i * cw, k = B(i), on = i < ml, now = z && z[0] === i + 1, me = i === arpSel;
    fillr(cx, y + 19, cw - 1, 11, me ? INK : now ? fade(c, 0.45) : on ? OFF : WELL);
    const over = hit(cx, y + 19, cw - 1, 11, { tip: "MOD STEP " + (i + 1) + ": " + ARPK[k] + (on ? "" : ", past the length") + ". Click for its kind", click: () => arpKindMenu(slot, i) });
    if (over) box(cx, y + 19, cw - 1, 11, INK);
    arpGlyph(cx + 5, y + 24, k, me ? PAPER : on ? c : fade(c, 0.35));
  }
  const ty = y + 34, th = 52, mid = ty + (th >> 1);
  rect(sx, mid, 16 * cw - 1, 1, GREY);
  for (let i = 0; i < 16; i++) {
    const cx = sx + i * cw, st = B(16 + i), on = i < tl, now = z && z[1] === i + 1, hh = Math.round(Math.max(-24, Math.min(24, st)) * (th / 2 - 1) / 24);
    if (now) rect(cx, ty, cw - 1, th, fade(c, 0.18));
    if (hh) rect(cx + 1, hh > 0 ? mid - hh : mid + 1, cw - 3, Math.abs(hh), on ? c : fade(c, 0.35));
    else rect(cx + 2, mid - 1, cw - 5, 1, on ? c : fade(c, 0.35));
    const over = hit(cx, ty, cw - 1, th, { tip: "TRANSPOSE STEP " + (i + 1) + ": " + (st > 0 ? "+" : "") + st + " ST" + (on ? "" : ", past the length") + ". Drag up or down; double-click for 0",
      start: () => { arpSel = i; return B(16 + i); }, drag: (d, v0) => blobSet(slot, 16 + i, Math.max(-48, Math.min(48, v0 - Math.round(d.dy / 2)))), dbl: () => blobSet(slot, 16 + i, 0) });
    if (over) box(cx, ty, cw - 1, th, INK);
  }
  text(sx, y + 92, "TRANSPOSE", DIM); inl(dv, P(12), sx + 150, y + 92, 30, "LEN", c, 18, true);
  const ss = B(16 + arpSel);
  text(sx, y + 106, "STEP " + (arpSel + 1), DIM); text(sx + 46, y + 106, ARPK[B(arpSel)], c); text(sx + 112, y + 106, (ss > 0 ? "+" : "") + ss + " ST", c);
  // PLAY: the knobs
  const px = x + 272;
  text(px, y, "PLAY", c);
  knobCell(dv, P(2), px, y + 10, "RATE", 44); knobCell(dv, P(5), px + 46, y + 10, "GATE", 44);
  knobCell(dv, P(3), px, y + 46, "OCTS", 44); knobCell(dv, P(6), px + 46, y + 46, "SWING", 44);
  knobCell(dv, P(4), px, y + 82, "DIST", 44); knobCell(dv, P(10), px + 46, y + 82, "CHANCE", 44);
}
// the ARP's large view (picture 02): the two patterns at full width, the keys held numbered in the order they play
function drawArpBig(x, top, Wd, h, d) {
  const slot = d.at, m = mfxp[slot], P = (i) => m.get(i), dv = 18 + slot, B = blobOf(slot), z = zView(slot), c = MIDIC;
  if (!P(12)) return;
  const ml = val(P(11)), tl = val(P(12)), cw = Math.floor((Wd - 8) / 16), h0 = h - 22, ch = Math.max(18, Math.min(34, Math.round(h0 * 0.16))), kh = 28;      // (the rows fitted to the height there is)
  let y = top + 22;
  text(x + 4, y, "MOD PATTERN", DIM); inl(dv, P(11), x + 90, y, 80, "LENGTH", c, 42, true);
  y += 12;
  for (let i = 0; i < 16; i++) {
    const cx = x + 4 + i * cw, k = B(i), on = i < ml, now = z && z[0] === i + 1;
    fillr(cx, y, cw - 2, ch, now ? INK : on ? OFF : WELL);
    const over = hit(cx, y, cw - 2, ch, { tip: "MOD STEP " + (i + 1) + ": " + ARPK[k] + (on ? "" : ", past the length") + ". Click for its kind", click: () => arpKindMenu(slot, i) });
    if (over) box(cx, y, cw - 2, ch, INK);
    const ink = now ? PAPER : on ? c : fade(c, 0.35);
    arpGlyph(cx + (cw >> 1) - 1, y + 9, k, ink);
    const nm = fitw(ARPK[k], cw - 4); text(cx + ((cw - 2 - tw(nm)) >> 1), y + ch - 10, nm, now ? PAPER : on ? INK : DIM);
  }
  y += ch + 8;
  text(x + 4, y, "TRANSPOSE PATTERN", DIM); inl(dv, P(12), x + 120, y, 80, "LENGTH", c, 42, true);
  y += 12;
  const th = Math.max(20, Math.min(150, h0 - (12 + ch + 8 + 12 + 12 + 4 + 12 + kh) - 2)), mid = y + (th >> 1);
  rect(x + 4, mid, 16 * cw - 2, 1, GREY);
  for (let i = 0; i < 16; i++) {
    const cx = x + 4 + i * cw, st = B(16 + i), on = i < tl, now = z && z[1] === i + 1, hh = Math.round(Math.max(-24, Math.min(24, st)) * (th / 2 - 1) / 24);
    fillr(cx, y, cw - 2, th, now ? fade(c, 0.18) : WELL);
    if (hh) rect(cx + 1, hh > 0 ? mid - hh : mid + 1, cw - 4, Math.abs(hh), on ? c : fade(c, 0.35));
    const lab = (st > 0 ? "+" : "") + st; text(cx + ((cw - 2 - tw(lab)) >> 1), y + th + 3, lab, on ? INK : DIM);
    const over = hit(cx, y, cw - 2, th, { tip: "TRANSPOSE STEP " + (i + 1) + ": " + lab + " ST. Drag up or down; double-click for 0",
      start: () => { arpSel = i; return B(16 + i); }, drag: (dd, v0) => blobSet(slot, 16 + i, Math.max(-48, Math.min(48, v0 - Math.round(dd.dy * 24 / (th / 2))))), dbl: () => blobSet(slot, 16 + i, 0) });
    if (over) box(cx, y, cw - 2, th, INK);
  }
  y += th + 14;
  text(x + 4, y, "KEYS HELD, IN THE ORDER THEY PLAY", DIM);
  y += 12;
  const held = [], order = new Map();
  if (z) { for (let i = 0; i < z[2] && i < 8; i++) held.push(z[8 + i]); for (let i = 0; i < 16 && z[16 + i]; i++) { const p = held[z[16 + i] - 1]; if (p !== undefined && !order.has(p)) order.set(p, order.size + 1); } }
  const lo = held.length ? Math.max(0, Math.min(79, held[0] - (held[0] % 12))) : 48, kw = Math.max(5, Math.min(12, Math.floor((Wd - 250) / 49)));
  keyStrip(x + 4, y, 49, kw, kh, lo, (i) => order.has(lo + i) ? c : null);
  order.forEach((n, p) => { const i = p - lo; if (i >= 0 && i < 49) text(x + 4 + i * kw + ((kw - 1 - tw(String(n))) >> 1), y + kh - 9, String(n), PAPER); });
  if (!held.length) text(x + 4 + tw("KEYS HELD, IN THE ORDER THEY PLAY") + 8, y - 12, "NONE NOW: PLAY SOME, OR START THE CLOCK", GREY);
  const rx = x + 12 + 49 * kw;
  [[1, "PATTERN"], [2, "RATE"], [3, "OCTAVES"], [5, "GATE"], [7, "RESET"], [0, "MODE"]].forEach(([id, l], k) => numCell(dv, P(id), rx + (k % 3) * 78, y - 12 + Math.floor(k / 3) * 21, 74, l, c));
}
// REPEAT (2.2): each strike a bar, as loud as its velocity, as far from the last as its rate
const RDEN = [1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 64];
function drawRepeat(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, z = zView(mfxSlot(dv));
  if (!P(14)) return;
  const hz = val(P(1)) === 0, fv = val(P(6)) === 1, fr = val(P(9)) === 1, n = Math.min(14, val(P(3))), sounding = z && z[0], W2 = 168, cw = 42;      // (cw: V START whole, docs/M0-AUDIT.md 146)
  well(x, y, W2, 36, sounding ? INK : c);
  const gap = (u) => { if (hz) { const a = fr ? P(13).v + (P(14).v - P(13).v) * u : P(2).v; return Math.round(16 - 10 * a); } const r = fr ? Math.round(val(P(10)) + (val(P(11)) - val(P(10))) * u) : Math.max(0, val(P(1)) - 1); return Math.max(6, Math.min(16, Math.round(96 / RDEN[r]))); };
  let bx = x + 6;
  for (let i = 0; i < n && bx < x + W2 - 8; i++) {
    const u = n > 1 ? i / (n - 1) : 0, lv = fv ? P(7).v + (P(8).v - P(7).v) * u : 1, hh = Math.max(2, Math.round(lv * 28));
    rect(bx, y + 32 - hh, 4, hh, c);
    bx += gap(u);
  }
  if (val(P(0)) === 0 || val(P(0)) === 3) text(x + W2 - 6 - tw("..."), y + 4, "...", DIM);      // ON and HOLD: on and on
  pad2(x, y, W2, 36, dv, P(3), fv ? P(8) : null, "REPEAT: " + P(3).text + " STRIKES" + (fv ? ", ENDING AT " + P(8).text : "") + ". Drag across for how many" + (fv ? ", up and down for how loud the last" : ""));
  button(x, y + 40, 82, 11, "FADE VEL", fv, { tip: fv ? "FADE VEL is on: the strikes go from V START to V END. Click to switch it off" : "Click for strikes that grow louder or softer", click: () => setInt(dv, P(6), fv ? 0 : 1) }, c);
  button(x + 86, y + 40, 82, 11, "FADE RATE", fr, { tip: fr ? "FADE RATE is on: the strikes go from R START to R END. Click to switch it off" : "Click for strikes that speed up or slow down", click: () => setInt(dv, P(9), fr ? 0 : 1) }, c);
  knobCell(dv, P(1), x, y + 54, "RATE", 56); knobCell(dv, P(3), x + 56, y + 54, "REPEATS", 56); knobCell(dv, P(4), x + 112, y + 54, "GATE", 56);
  numCell(dv, P(0), x, y + 91, cw, "MODE", c); numCell(dv, P(5), x + cw, y + 91, cw, "QUANT", c);
  numCell(dv, P(2), x + 2 * cw, y + 91, cw, "HZ", c, hz ? "" : "RATE is not HZ"); numCell(dv, P(12), x + 3 * cw, y + 91, cw, "CHANCE", c);
  numCell(dv, P(7), x, y + 110, cw, "V START", c, fv ? "" : "FADE VEL is off"); numCell(dv, P(8), x + cw, y + 110, cw, "V END", c, fv ? "" : "FADE VEL is off");
  numCell(dv, hz ? P(13) : P(10), x + 2 * cw, y + 110, cw, "R START", c, fr ? "" : "FADE RATE is off"); numCell(dv, hz ? P(14) : P(11), x + 3 * cw, y + 110, cw, "R END", c, fr ? "" : "FADE RATE is off");
}
// CHORD (2.3): the keys, each tone of the chord on C a bar as loud as it plays; INTERVAL, the last chord made
const CHORDT = [[4, 7], [3, 7], [2, 7], [5, 7], [3, 6], [4, 6], [4, 8], [4, 14], [3, 6, 9], [3, 6, 10], [3, 7, 8], [3, 7, 9], [3, 7, 10], [3, 7, 11], [3, 7, 14], [3, 8, 10],
  [3, 10, 13], [3, 10, 14], [4, 5, 9], [4, 6, 10], [4, 6, 11], [4, 6, 14], [4, 7, 8], [4, 7, 9], [4, 7, 10], [4, 7, 11], [4, 7, 14], [4, 8, 10], [4, 10, 13], [4, 11, 14], [4, 11, 21], [5, 7, 8],
  [5, 7, 10], [5, 8, 13], [5], [7]];
const CBAL = [[-10, -10, -10], [0, -10, -10], [0, 0, -10], [0, 0, 0], [0, 0, 0], [-10, 0, 0], [-1, 0, 0], [-1, -10, 0], [-1, -1, 0], [-1, -1, -10], [-1, -1, -1], [-10, -1, -1], [0, -1, -1], [0, -10, -1],
  [0, 0, -1], [0, 0, -10], [0, 0, 0], [-10, 0, 0], [1, 0, 0], [1, -10, 0], [1, 1, 0], [1, 1, -10], [1, 1, 1]];
function chordOnC(ch, bal, B) {                          // [semitones from the note, how loud 0..1], as core/midifx.c's cd_note makes them
  const row = Math.min(22, Math.floor(bal / 10)), t = (bal - row * 10) / 10, out = [];
  if (ch >= 36) { out.push([B(0), 1]); for (let i = 1; i < 6; i++) if (B(i)) out.push([B(i), 1]); return out; }
  out.push([0, 1]);
  (CHORDT[ch] || []).forEach((iv, k) => {
    const cur = CBAL[row][k], nx = row < 22 ? CBAL[row + 1][k] : cur, ty = t > 0 && nx > -10 ? nx : cur, v1 = cur <= -10 ? 0 : 1, v2 = nx <= -10 ? 0 : 1;
    if (ty > -10) out.push([iv + 12 * ty, v1 + t * (v2 - v1)]);
  });
  return out;
}
function drawChord(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, slot = mfxSlot(dv), z = zView(slot), B = blobOf(slot);
  if (!P(15)) return;
  const basic = val(P(0)) === 0, wh = basic ? 48 : 34;
  choice(x, y, 100, dv, P(0), ["BASIC", "INTERVAL"], MIDIC);
  well(x, y + 14, 122, wh, c);
  const lo = -12, nk = 40, kw = 3, kx = (st) => x + 1 + (st - lo) * kw, ky = y + 14 + wh - 12;
  keyStrip(x + 1, ky, nk, kw, 10, 0, (i) => i === -lo ? GREY : null);
  const tones = basic ? chordOnC(val(P(1)), val(P(2)), B) : z && z[0] ? Array.from({ length: z[0] }, (_, i) => [z[1 + i] - z[1], z[7 + i] / 127]) : [];
  tones.forEach(([st, v]) => { if (st >= lo && st < lo + nk) { const hh = Math.max(2, Math.round(v * (wh - 18))); rect(kx(st), ky - 2 - hh, kw - 1, hh, st === 0 ? INK : c); } });
  if (!basic && !tones.length) text(x + 4, y + 18, "PLAY A NOTE", GREY);
  if (basic) pad2(x, y + 14, 122, wh, dv, P(1), null, "CHORD " + P(1).text + ". Drag across for another");
  else hit(x, y + 14, 122, wh, { tip: "INTERVAL: the last chord made, its first note on the white key" });
  if (basic) {
    numCell(dv, P(1), x, y + 66, 60, "CHORD", c); numCell(dv, P(2), x + 62, y + 66, 60, "BALANCE", c);
    knobCell(dv, P(15), x, y + 88, "CHANCE", 44);
    if (val(P(1)) === 36) for (let i = 0; i < 6; i++) {      // CUSTOM: its six offsets, dragged
      const ox = x + 46 + (i % 3) * 26, oy = y + 92 + Math.floor(i / 3) * 18, v = B(i), sv = (v > 0 ? "+" : "") + v;
      const over = hit(ox, oy, 24, 16, { tip: "CUSTOM NOTE " + (i + 1) + ": " + sv + " ST" + (i ? " (0: none)" : "") + ". Drag up or down", start: () => B(i), drag: (d, v0) => blobSet(slot, i, Math.max(-48, Math.min(48, v0 - Math.round(d.dy / 3)))), dbl: () => blobSet(slot, i, 0) });
      text(ox, oy, "N" + (i + 1), over ? INK : DIM); text(ox, oy + 8, sv, i && !v ? GREY : c);
    }
  } else {
    [[6, "NOTES"], [7, "DEGREE"], [8, "OCT"], [9, "TRANSP"], [10, "SPREAD"], [11, "ROTATE"], [12, "VOICING"], [3, "SCALE"]].forEach(([id, l], k) => numCell(dv, P(id), x + (k % 4) * 31, y + 52 + Math.floor(k / 4) * 19, 30, l, c));
    numCell(dv, P(4), x, y + 90, 30, "ROOT", c, val(P(3)) ? "" : "it follows the track"); numCell(dv, P(5), x + 31, y + 90, 30, "SC", c, val(P(3)) ? "" : "it follows the track", "SCALE");
    button(x + 62, y + 92, 30, 11, "U/D", val(P(13)) === 1, { tip: "UP DOWN: every other note an octave up, the rest an octave down", click: () => setInt(dv, P(13), val(P(13)) ? 0 : 1) }, c);
    button(x + 93, y + 92, 29, 11, "4THS", val(P(14)) === 1, { tip: "QUARTAL: the chord spread in fourths", click: () => setInt(dv, P(14), val(P(14)) ? 0 : 1) }, c);
    numCell(dv, P(15), x, y + 109, 60, "CHANCE", c);
  }
}
// RANDOM NOTE (2.5): the cloud of notes a note may become, the ones sounding lit
function drawRandomNote(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, z = zView(mfxSlot(dv));
  if (!P(9)) return;
  well(x, y, 134, 52, c);
  const nd = val(P(0)), nu = val(P(1)), od = val(P(2)), ou = val(P(3)), cx = x + 67, cy = y + 26;
  const sx = 4, sy = Math.min(4, 22 / Math.max(1, od + ou)), bw = Math.max(2, (nd + nu) * sx), bh = Math.max(2, Math.round((od + ou) * sy * 2));
  const by0 = cy - Math.round(ou * sy * 2);
  box(cx - nd * sx - 2, by0 - 2, bw + 5, bh + 5, fade(c, 0.5));
  for (let i = 0; i < 18; i++) { const u = ((i * 7919) % 97) / 97, v = ((i * 104729) % 89) / 89; rect(cx - nd * sx + Math.round(u * bw), by0 + Math.round(v * bh), 2, 2, fade(c, 0.7)); }
  rect(cx - 1, cy - 1, 3, 3, INK);
  for (let i = 0; z && i < z[0]; i++) { const off = (z[1 + 2 * i] << 24) >> 24, oc = Math.round(off / 12), st = off - 12 * oc; rect(cx + st * sx - 1, cy - Math.round(oc * sy * 2) - 1, 4, 4, INK); }
  hit(x, y, 134, 52, { tip: "RANDOM NOTE: the box is how far a note may move, semitones across and octaves up and down; a dot lights for each note it is sounding" });
  const row = (k, ids, ls) => ids.forEach((id, j) => numCell(dv, P(id), x + j * 37, y + 56 + k * 20, 36, ls[j], c));      // (36: LENGTH and CHANCE whole, 146)
  row(0, [0, 1, 2, 3], ["NOTE-", "NOTE+", "OCT-", "OCT+"]);
  row(1, [4, 5, 6, 9], ["VEL-", "VEL+", "LENGTH", "CHANCE"]);
  row(2, [7, 8], ["DELAY", "TO"]);
}
// SELECT (2.4): the note goes down one of the lanes, to one of the next MIDI effects
function drawSelect(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, z = zView(mfxSlot(dv)), n = P(1) ? val(P(1)) : 2, last = z ? z[0] : 0;
  if (!P(2)) return;
  well(x, y, 86, 52, c);
  for (let i = 0; i < n; i++) {
    const ly = y + 26 + Math.round((i - (n - 1) / 2) * 15), on = last === i + 1;
    line(x + 6, y + 26, x + 26, ly, on ? INK : fade(c, 0.5));
    if (on) fillr(x + 28, ly - 5, 52, 11, c); else box(x + 28, ly - 5, 52, 11, c);
  }
  hit(x, y, 86, 52, { tip: "SELECT sends each note to one of the next " + n + " MIDI effects" + (last ? "; the last went to number " + last : "") });
  choice(x, y + 56, 86, dv, P(0), ["RND", "UP", "DOWN"], MIDIC);
  knobCell(dv, P(1), x, y + 72, "COUNT", 43); knobCell(dv, P(2), x + 43, y + 72, "CHANCE", 43);
}
// ---- devices group 5 (docs/DEVICES-PLAN.md 2.4, 2.7, 2.8): CHORALROOT, RAKE, GRIII
// a number of a MIDI effect's data, under its name, dragged up and down; fmt words it
function blobNum(slot, i, x, y, w, label, lo, hi, c = MIDIC, fmt = (n) => String(n), idle = "") {
  const B = blobOf(slot), n = B(i);
  const over = hit(x, y - 1, w, 19, { tip: label + " " + fmt(n) + (idle ? " (" + idle + ")" : "") + ". Drag up or down", start: () => B(i), drag: (d, v0) => blobSet(slot, i, Math.max(lo, Math.min(hi, v0 - Math.round(d.dy / 4)))) });
  text(x, y, fitw(label, w - 1), idle ? GREY : over ? INK : DIM); text(x, y + 9, fitw(fmt(n), w - 1), idle ? GREY : c);
  if (over) rect(x, y + 17, tw(fitw(fmt(n), w - 1)), 1, INK);
}
const CR_TYPES = ["DIM", "MIN", "MAJ", "SUS"], CR_EXTS = ["6", "M7", "MAJ7", "9"], CR_QUAL = ["DIM", "MIN", "MAJ", "SUS", "5", "AUG", "MIN4"];
const CR_VIO = "#9a7cf0", CR_ORA = "#ef8a30", CR_TEAL = "#2db3ad", CR_MODES = ["STRUM", "SLOP", "ARP", "PATTERN", "HARP"];
let crBank = 0, crPerf = 1;                              // the chord pads' bank in view; the perform mode ON gives back
const crName = chordName;                                // (devices.js: the Move's rule too)
const crTonic = {};                                      // each CHORALROOT's tonic, kept while KEY is off, so ON brings it back (not C)
function crKeyOn(dv, P, kon) {
  if (kon) crTonic[dv] = val(P(3));
  setInt(dv, P(3), kon ? 0 : crTonic[dv] || 1);
}
// a chord key: LOCK on, a click puts it down or up (a type takes the other type's place, unless SECRET allows the two);
// LOCK off, it is down while held
function crKeyHit(dv, slot, P, kx, ky, w, h, bit, name) {
  const B = blobOf(slot), keys = B(0), down = keys >> bit & 1, lock = val(P(0)) === 1, type = bit < 4;
  const put = (on) => {
    let k = B(0);
    if (!on) k &= ~(1 << bit);
    else if (type && lock && !(val(P(8)) > 0 && (k & 15) && !((k & 15) & ((k & 15) - 1)))) k = (k & ~15) | 1 << bit;
    else k |= 1 << bit;
    blobSet(slot, 0, k);
    if (type && on) blobSet(slot, 1, bit);
  };
  return hit(kx, ky, w, h, lock
    ? { tip: name + (down ? " is down. Click to let it up" : ". Click to put it down") + (type ? "" : ": an extension, added to the type"), click: () => put(!down) }
    : { tip: name + ": down while held (LOCK is off)", start: () => { put(true); return 0; }, end: () => put(false) });
}
function crKeys(dv, slot, P, x, y, kw, kh) {             // the eight chord keys: names, types, extensions, names. kw, kh: a key's size
  const keys = blobOf(slot)(0);
  for (let k = 0; k < 4; k++) {
    const kx = x + k * (kw + 1), on = keys >> k & 1, eon = keys >> (k + 4) & 1;
    text(kx + (kw >> 1) - (tw(CR_TYPES[k]) >> 1), y, CR_TYPES[k], on ? INK : DIM);
    fillr(kx, y + 9, kw, kh, on ? CR_VIO : fade(CR_VIO, 0.3));
    if (crKeyHit(dv, slot, P, kx, y + 9, kw, kh, k, CR_TYPES[k])) box(kx, y + 9, kw, kh, INK);
    fillr(kx, y + 11 + kh, kw, kh, eon ? CR_ORA : fade(CR_ORA, 0.3));
    if (crKeyHit(dv, slot, P, kx, y + 11 + kh, kw, kh, k + 4, CR_EXTS[k])) box(kx, y + 11 + kh, kw, kh, INK);
    text(kx + (kw >> 1) - (tw(CR_EXTS[k]) >> 1), y + 14 + 2 * kh, CR_EXTS[k], eon ? INK : DIM);
  }
}
// the chord pads of a bank: 8 in rows of `cols`; a click on an empty one keeps the chord sounding, on a kept one plays it
function crPads(dv, slot, P, z, x, y, pw, ph, cols) {
  const B = blobOf(slot), keys = B(0), n = z ? z[0] : 0, root = z ? z[11] : 60;
  for (let i = 0; i < 8; i++) {
    const px = x + (i % cols) * (pw + 1), py = y + Math.floor(i / cols) * (ph + 2), at = 16 + 3 * (crBank * 8 + i), kept = B(at) & 256, pk = B(at) & 255, pr = B(at + 1), pv = B(at + 2);
    fillr(px, py, pw, ph, kept ? CR_TEAL : WELL);
    text(px + 3, py + ((ph - 7) >> 1), kept ? fitw(crName(pk, pr), pw - 4) : String(crBank * 8 + i + 1), kept ? PAPER : GREY);
    const tip = kept ? "CHORD PAD " + (crBank * 8 + i + 1) + ": " + crName(pk, pr) + ". Click to play it; right-click to clear it" : "CHORD PAD " + (crBank * 8 + i + 1) + ": empty." + (n ? " Click to keep the chord sounding here" : " Play a chord, then click to keep it here");
    const over = hit(px, py, pw, ph, { tip,
      start: () => { if (kept) { blobSet(slot, 0, pk); setInt(dv, P(1), pv); send("w_midiin", sel.t, 0x90, pr, 100); } return 0; },
      end: () => { if (kept) send("w_midiin", sel.t, 0x80, pr, 0); },
      click: () => { if (!kept && n) { blobSet(slot, at, keys | 256); blobSet(slot, at + 1, root); blobSet(slot, at + 2, val(P(1))); } },
      menu: () => { if (kept) { blobSet(slot, at, 0); blobSet(slot, at + 1, 0); blobSet(slot, at + 2, 0); say("CHORD PAD " + (crBank * 8 + i + 1) + " CLEARED."); } } });
    if (over) box(px, py, pw, ph, INK);
  }
}
function crBankHit(x, y, w) {                            // "BANK 1", right-aligned in w; a click for the next
  const bl = "BANK " + (crBank + 1), over = hit(x + w - tw(bl) - 1, y - 1, tw(bl) + 2, 10, { tip: bl + " of 8. Click for the next", click: () => { crBank = (crBank + 1) % 8; } });
  text(x + w - tw(bl), y, bl, over ? INK : CR_TEAL);
}
// the values a perform mode has: [kind, id or data number, label, low, high, words]; kind "p" a value, "b" its data
function crModeCells(pf) {
  const pct = (n) => n + " %", sgn = (n) => (n > 0 ? "+" : "") + n;
  return pf === 2 ? [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"], ["b", 2, "AMOUNT", 0, 100, pct], ["p", 15, "CHANCE"]]
    : pf === 3 ? [["p", 11, "DIV"], ["p", 12, "ORDER"], ["p", 13, "RANGE"], ["p", 14, "GATE"], ["b", 3, "SWING", 50, 75, pct], ["p", 15, "CHANCE"]]
    : pf === 4 ? [["p", 11, "DIV"], ["b", 4, "PATTERN", 1, 12], ["p", 13, "RANGE"], ["p", 14, "GATE"], ["b", 5, "ROTATE", -5, 6, sgn], ["b", 3, "SWING", 50, 75, pct], ["p", 15, "CHANCE"]]
    : pf === 5 ? [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"], ["p", 14, "GATE"], ["p", 15, "CHANCE"]]
    : [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"], ["p", 15, "CHANCE"]];
}
function crCell(dv, slot, P, e, x, y, w, idle) {
  if (e[0] === "p") numCell(dv, P(e[1]), x, y, w, e[2], MIDIC, idle); else blobNum(slot, e[1], x, y, w, e[2], e[3], e[4], MIDIC, e[5], idle);
}
function drawChoralRoot(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, slot = mfxSlot(dv), B = blobOf(slot), z = zView(slot);
  if (!P(15)) return;
  const keys = B(0);
  // CHORD: the eight keys, types over extensions
  text(x, y, "CHORD", c);
  crKeys(dv, slot, P, x, y + 10, 28, 16);
  knobCell(dv, P(1), x, y + 68, "VOICING", 40); knobCell(dv, P(2), x + 40, y + 68, "BASS", 40);
  button(x + 82, y + 72, 34, 11, "LOCK", val(P(0)) === 1, { tip: val(P(0)) ? "LOCK is on: a chord key stays down until clicked again. Click to switch it off" : "LOCK is off: a chord key counts while held. Click to switch it on", click: () => setInt(dv, P(0), val(P(0)) ? 0 : 1) }, c);
  button(x + 82, y + 86, 34, 11, "BASS", val(P(2)) > 0, { tip: val(P(2)) ? "BASS is on: the root again, low. Click to switch it off" : "BASS is off. Click for the root again an octave under the chord", click: () => setInt(dv, P(2), val(P(2)) ? 0 : 3) }, c);
  // KEY: the chord's name and notes, the tonic, the chord pads
  const kx = x + 124, kon = val(P(3)) > 0, n = z ? z[0] : 0, root = z ? z[11] : 60;
  text(kx, y, "KEY", c);
  button(kx + 22, y - 1, 22, 11, "ON", kon, { tip: kon ? "KEY is on: roots snap to " + P(3).text + " " + P(4).text + ". Click to switch it off" : "KEY is off: a root alone is a single note. Click to switch it on", click: () => crKeyOn(dv, P, kon) }, c);
  ["MAJ", "MIN"].forEach((wd, i) => button(kx + 62 + i * 28, y - 1, 26, 11, wd, val(P(4)) === i, { tip: "KEY's scale: " + (i ? "minor" : "major"), click: () => setInt(dv, P(4), i) }, c));
  well(kx, y + 12, 116, 31, c);
  const nm = n ? crName(z[12] ? keys : 0, root, z[12] - 1) : "";
  if (n) {
    text(kx + 4, y + 15, fitw(nm, 54), INK, 2);
    const notes = Array.from({ length: n }, (_, i) => noteName(z[1 + i])).join(" ");
    text(kx + 4, y + 33, fitw(notes, 108), DIM);
  } else text(kx + 4, y + 22, "-", GREY, 2);
  hit(kx, y + 12, 116, 31, { tip: n ? "The chord sounding: " + nm + ", " + Array.from({ length: n }, (_, i) => noteName(z[1 + i])).join(" ") : "No chord sounding" });
  const lo = n ? Math.floor(Math.min(...Array.from({ length: n }, (_, i) => z[1 + i]), z[13] ? z[13] - 1 : 127) / 12) * 12 : 48;
  keyStrip(kx, y + 45, 29, 4, 9, 0, (i) => { const p = lo + i; if (!n) return null; if (z[13] && p === z[13] - 1) return CR_TEAL; for (let j = 0; j < n; j++) if (z[1 + j] === p) return p % 12 === root % 12 ? INK : c; return null; });
  for (let k = 0; k < 12; k++) {
    const tx = kx + k * 9 + 4, blk = [1, 3, 6, 8, 10].includes(k), on = kon && val(P(3)) === k + 1;
    rect(tx, y + 57, 8, 8, on ? c : blk ? OFF : DIM);
    if (!kon && crTonic[dv] === k + 1) box(tx + 2, y + 59, 4, 4, c);   // (KEY off: the tonic ON brings back)
    if (hit(tx, y + 57, 8, 8, { tip: "KEY's tonic " + NOTES[k] + (on ? ": chosen" : ". Click to choose it"), click: () => setInt(dv, P(3), k + 1) })) box(tx, y + 57, 8, 8, INK);
  }
  text(kx, y + 69, "PADS", DIM); crBankHit(kx, y + 69, 116);
  crPads(dv, slot, P, z, kx, y + 79, 28, 13, 4);
  // PERFORM: the five modes, the chosen one's values, then STYLE, EXT, 6TH, SECRET
  const px = x + 246, pf = val(P(9)), pon = pf > 0;
  if (pon) crPerf = pf;
  text(px, y, "PERFORM", c);
  button(px + 128, y - 1, 26, 11, "ON", pon, { tip: pon ? "PERFORM is on: " + CR_MODES[pf - 1] + ". Click to play chords at once" : "PERFORM is off: the chord at once. Click to play it in time", click: () => setInt(dv, P(9), pon ? 0 : crPerf) }, c);
  CR_MODES.forEach((wd, i) => button(px, y + 12 + i * 13, 46, 11, wd, pf === i + 1, { tip: "PERFORM " + wd + (pf === i + 1 ? ": in use" : ". Click to use it"), click: () => setInt(dv, P(9), i + 1) }, c));
  const gx = px + 50;
  crModeCells(pf).forEach((e, k) => crCell(dv, slot, P, e, gx + (k % 3) * 43, y + 12 + Math.floor(k / 3) * 21, 42, pon ? "" : "PERFORM is off"));      // 42 wide: PATTERN, AMOUNT and CHANCE whole, a gap between (review H)
  if (pf === 3 || pf === 4) {
    if (pf === 3) button(gx, y + 76, 50, 11, "HOLD", B(6) & 1, { tip: B(6) & 1 ? "HOLD is on: the arp goes on after the root is let go. Click to switch it off" : "Click for an arp that goes on after the root is let go", click: () => blobSet(slot, 6, B(6) & 1 ? 0 : 1) }, c);
    button(gx + 54, y + 76, 50, 11, "RETRIG", B(7) & 1, { tip: B(7) & 1 ? "RETRIG is on: a new root starts the walk from its first note. Click to switch it off" : "Click for a new root to start the walk from its first note", click: () => blobSet(slot, 7, B(7) & 1 ? 0 : 1) }, c);
  }
  [[5, "STYLE"], [6, "EXT"], [7, "6TH"], [8, "SECRET"]].forEach(([id, l], k) => numCell(dv, P(id), px + k * 39, y + 94, 38, l, c));
}
// RAKE (2.7): the ring of the chord's notes, the pick going round; drag round it to spin
const RK_ENG = ["STRUM", "WALL", "CHIMES", "WIND"];
let rkDrag = null;
// the ring at x, y, size wide and tall: its markers by pitch height, the pick a comet; a drag round it spins it. names: each marker's note
function rakeRing(slot, P, x, y, size, names) {
  const c = MIDIC, B = blobOf(slot), z = zView(slot), cx = x + (size >> 1), cy = y + (size >> 1), R = Math.round(size * 0.4), k = size / 100;
  const n = z ? z[0] : 0, pick = z ? z[1] / 256 : 0, sp = z ? z[2] / 64 : 0, sw = z ? z[3] / 512 : 0, eng = val(P(0));
  well(x, y, size, size, c);
  const at = (u, r = R) => [cx + Math.round(r * Math.sin(u * 2 * Math.PI)), cy - Math.round(r * Math.cos(u * 2 * Math.PI))];
  for (let i = 0; i < 64; i++) { const [px, py] = at(i / 64); rect(px, py, 1, 1, GREY); }
  for (let i = 0; i < n; i++) {
    const p = z[4 + Math.min(i, 27)], h = Math.max(0, Math.min(1, (p - 36) / 60)), wob = eng >= 2 ? sw * Math.sin(performance.now() / 120 + i * 1.7) : 0;
    const [mx, my] = at(i / n + wob, R - Math.round((2 + h * 6) * k)), s = Math.max(3, Math.round(3 * k));
    rect(mx - (s >> 1), my - (s >> 1), s, s, h > 0.5 ? INK : c);
    if (names && i < 28) { const nm = noteName(p), [lx, ly] = at(i / n + wob, R - Math.round(20 * k)); text(lx - (tw(nm) >> 1), ly - 3, nm, DIM); }
  }
  if (eng !== 3) for (let j = 0; j < 6; j++) {            // the pick, a comet: its tail behind it as far as it is going fast
    const [tx, ty] = at(pick - j * Math.min(0.02, sp * 0.01), R + Math.round(4 * k)), s = Math.max(2, Math.round((j ? 2 : 3) * k));
    rect(tx - (s >> 1), ty - (s >> 1), s, s, j ? fade(c, 1 - j / 7) : INK);
  }
  const ox = OX, turnAt = (p) => Math.atan2(p.x - (cx + ox), -(p.y - cy)) / (2 * Math.PI);
  hit(x, y, size, size, { tip: "RAKE's ring: " + n + " notes. Drag round it to spin the pick; a flick keeps it turning. Click to stop it",
    start: (p) => { rkDrag = { a: turnAt(p), t: performance.now(), p }; return 0; },
    drag: (d) => {
      const q = { x: rkDrag.p.x + d.dx, y: rkDrag.p.y + d.dy }, a = turnAt(q), t = performance.now();
      if (t - rkDrag.t < 25) return;
      let da = a - rkDrag.a; da -= Math.round(da);
      const s = Math.max(-8, Math.min(8, da / ((t - rkDrag.t) / 1000)));
      rkDrag.a = a, rkDrag.t = t;
      blobSet(slot, 3, 1); blobSet(slot, 1, Math.round(s * 1000)); blobSet(slot, 0, (B(0) + 1) & 0x7fff);
    },
    click: () => blobSet(slot, 2, (B(2) + 1) & 0x7fff) });
}
function drawRake(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, slot = mfxSlot(dv);
  if (!P(11)) return;
  const eng = val(P(0));
  rakeRing(slot, P, x, y + 2, 100);
  RK_ENG.forEach((wd, i) => button(x + 104 + (i % 2) * 46, y + 2 + (i >> 1) * 13, 44, 11, wd, eng === i, { tip: "ENGINE " + wd + (eng === i ? ": in use" : ". Click to use it"), click: () => setInt(dv, P(0), i) }, c));
  const g = (k, id, l) => numCell(dv, P(id), x + 104 + (k % 2) * 46, y + 30 + Math.floor(k / 2) * 20, 44, l, c);
  g(0, 2, "RANGE"); g(1, 3, "FRICT"); g(2, 4, "GATE"); g(3, 8, "LFO"); g(4, 6, "SHAPE"); g(5, 7, "LFO RATE");
  inl(dv, P(1), x, y + 106, 100, "STYLE", c); inl(dv, P(9), x, y + 116, 100, "QUANT", c);      // the values a gap from their names (review H)
  button(x + 104, y + 108, 44, 11, "LATCH", val(P(5)) === 1, { tip: val(P(5)) ? "LATCH is on: the last chord stays on the ring. Click to switch it off" : "LATCH is off: the ring is what is held. Click to switch it on", click: () => setInt(dv, P(5), val(P(5)) ? 0 : 1) }, c);
  numCell(dv, P(10), x + 150, y + 90, 44, "AMOUNT", c, val(P(9)) ? "" : "QUANTIZE is off"); numCell(dv, P(11), x + 150, y + 110, 44, "CHANCE", c);
}
// GRIII (2.8), its Euclid engine: four rings, one a voice, the chosen voice's numbers under them
const GR_V = ["KICK", "SNARE", "HAT", "PERC"], GR_RATE = ["1/4", "1/3", "1/2", "1/1", "2/1", "3/1", "4/1", "6/1", "8/1"];
let grSel = 0;
function grEuclid(hits, len, rot) { const o = []; for (let s = 0; s < len; s++) o.push(hits > 0 && ((((s + rot) % len + len) % len) * hits) % len < hits); return o; }
// a voice's ring at x, y, w by h: its steps round it (by chance only, faint), the step playing now bright
function grRing(slot, P, v, rx, y, w, h) {
  const c = MIDIC, B = blobOf(slot), z = zView(slot), playing = !!S && S.state[0] > 0, R = Math.round(Math.min(w, h) * 0.38), cx = rx + (w >> 1), cy = y + (h >> 1);
  const len = Math.max(1, Math.min(32, B(8 * v + 2) || 16)), rot = B(8 * v + 1), muted = B(8 * v + 7), me = v === grSel, d = Math.max(2, Math.round(R / 9));
  const base = grEuclid(Math.round(val(P(v)) / 255 * len), len, rot), zl = z && z[20 + v], bits = zl ? z[4 * v] | z[4 * v + 1] << 8 | z[4 * v + 2] << 16 | z[4 * v + 3] << 24 : 0, pos = z ? z[16 + v] : -1;
  well(rx, y, w, h, me ? INK : c);
  for (let s = 0; s < len; s++) {
    const u = s / len, px = cx + Math.round(R * Math.sin(u * 2 * Math.PI)), py = cy - Math.round(R * Math.cos(u * 2 * Math.PI));
    const on = zl && playing ? (bits >>> s & 1) : base[s], extra = zl && playing && on && !base[s], now = playing && s === pos;
    rect(px - (d >> 1), py - (d >> 1), now ? d + 1 : d, now ? d + 1 : d, muted ? GREY : now ? INK : on ? (extra ? fade(c, 0.5) : c) : OFF);
  }
  const word = z && z[24] >> v & 1 ? "DROP" : muted ? "MUTE" : "";
  if (word) text(cx - (tw(word) >> 1), cy - 3, word, GREY);
  hit(rx, y, w, h, { tip: GR_V[v] + ": " + Math.round(val(P(v)) / 255 * len) + " hits in " + len + " steps" + (muted ? ", muted" : "") + (me ? ", chosen" : ". Click to choose it") + "; double-click to mute it", click: () => { grSel = v; }, dbl: () => blobSet(slot, 8 * v + 7, muted ? 0 : 1) });
}
function grKeepB(slot, P) {                              // what is set now kept as SCENE B
  const B = blobOf(slot);
  blobSet(slot, 33, val(P(4))); blobSet(slot, 34, Math.round(P(5).v * 100)); blobSet(slot, 35, Math.round(P(6).v * 75));
  for (let v = 0; v < 4; v++) { blobSet(slot, 36 + 3 * v, val(P(v))); blobSet(slot, 37 + 3 * v, B(8 * v + 1)); blobSet(slot, 38 + 3 * v, B(8 * v + 2) || 16); }
  blobSet(slot, 32, 1); say("SCENE B KEPT.");
}
// a voice's numbers (the chosen one's), from x in rows of cols, each w wide
function grVoice(slot, x, y, w, cols = 6, v = grSel) {
  const vb = 8 * v, c = MIDIC;
  [[0, "RATE", 0, 8, (n) => GR_RATE[n] || "1/1"], [1, "ROTATE", -31, 31], [2, "LENGTH", 1, 32], [3, "NOTE", 0, 127, (n) => noteName(n)], [5, "V LOW", 1, 127], [6, "V HIGH", 1, 127]]
    .forEach(([i, l, a, b, f], k) => blobNum(slot, vb + i, x + (k % cols) * w, y + Math.floor(k / cols) * 21, w - 1, l, a, b, c, f));
}
function drawGriii(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, slot = mfxSlot(dv), B = blobOf(slot);
  if (!P(9)) return;
  for (let v = 0; v < 4; v++) { grRing(slot, P, v, x + v * 62, y, 58, 50); knobCell(dv, P(v), x + v * 62 + 4, y + 53, GR_V[v], 50); }
  text(x, y + 89, GR_V[grSel], c);
  grVoice(slot, x + 34, y + 89, 36);
  [[4, "CHAOS"], [5, "HUMAN"], [6, "SWING"], [8, "DROP"], [9, "SCENE"]].forEach(([id, l], k) => numCell(dv, P(id), x + k * 34, y + 110, 33, l, c, id === 9 && !B(32) ? "no scene B kept" : ""));
  button(x + 170, y + 112, 34, 11, "FILL", val(P(7)) === 1, { tip: val(P(7)) ? "FILL is on: half as dense again. Click to switch it off" : "FILL: half as dense again while on. Click to switch it on", click: () => setInt(dv, P(7), val(P(7)) ? 0 : 1) }, c);
  button(x + 207, y + 112, 37, 11, "KEEP B", !!B(32),      /* inside the panel's edge (review H) */ { tip: B(32) ? "SCENE B is kept: SCENE slides toward it. Click to keep what is set now as B instead; right-click to forget it" : "Click to keep what is set now as SCENE B, for SCENE to slide toward",
    click: () => grKeepB(slot, P),
    menu: () => { blobSet(slot, 32, 0); say("SCENE B FORGOTTEN."); } }, c);
}
// CHORALROOT's large view (2.4, picture 08): the keys large, the chord's name large with its pads, every perform mode at once, the chord on a keyboard
function drawChoralRootBig(x, top, Wd, h, d) {
  const slot = d.at, m = mfxp[slot], P = (i) => m.get(i), dv = 18 + slot, z = zView(slot), c = MIDIC, B = blobOf(slot);
  if (!P(15)) return;
  const y = top + 22, kw = Math.max(28, Math.min(60, Math.floor(Wd * 0.22 / 4))), kh = Math.max(16, Math.min(40, Math.round((h - 120) * 0.25)));
  text(x + 4, y, "CHORD", c);
  crKeys(dv, slot, P, x + 4, y + 12, kw, kh);
  const ky = y + 42 + 2 * kh;
  knobCell(dv, P(1), x + 4, ky, "VOICING", 52, "", 25); knobCell(dv, P(2), x + 58, ky, "BASS", 52, "", 25);
  button(x + 114, ky + 4, 44, 11, "LOCK", val(P(0)) === 1, { tip: "LOCK: chord keys stay down until clicked again", click: () => setInt(dv, P(0), val(P(0)) ? 0 : 1) }, c);
  // the chord's name, the key, the pads
  const nx = x + 4 + 4 * (kw + 1) + 24, nw = Math.max(180, Math.floor(Wd * 0.26)), n = z ? z[0] : 0, root = z ? z[11] : 60, kon = val(P(3)) > 0;
  text(nx, y, "KEY", c);
  button(nx + 26, y - 1, 24, 11, "ON", kon, { tip: "KEY: roots snap to its scale", click: () => crKeyOn(dv, P, kon) }, c);
  numCell(dv, P(3), nx + 60, y - 1, 40, "TONIC", c, kon ? "" : "KEY is off"); numCell(dv, P(4), nx + 104, y - 1, 40, "SCALE", c, kon ? "" : "KEY is off");
  well(nx, y + 22, nw, 44, c);
  if (n) { text(nx + 6, y + 27, fitw(crName(z[12] ? B(0) : 0, root, z[12] - 1), Math.floor((nw - 12) / 3)), INK, 3); text(nx + 6, y + 55, fitw(Array.from({ length: n }, (_, i) => noteName(z[1 + i])).join(" "), nw - 12), DIM); }
  else text(nx + 6, y + 36, "-", GREY, 3);
  text(nx, y + 74, "PADS", DIM); crBankHit(nx, y + 74, nw);
  const pw = Math.floor((nw - 3) / 4);
  crPads(dv, slot, P, z, nx, y + 86, pw, 20, 4);
  // every perform mode, the one in use lit: five across where there is room, else three and two
  const px = nx + nw + 20, aw = x + Wd - px - 4, cols = aw >= 5 * 132 ? 5 : 3, bw = Math.floor(aw / cols), pf = val(P(9));
  text(px, y, "PERFORM", c);
  button(px + 60, y - 1, 26, 11, "OFF", pf === 0, { tip: "PERFORM off: the chord at once", click: () => setInt(dv, P(9), 0) }, c);
  CR_MODES.forEach((wd, i) => {
    const mx = px + (i % cols) * bw, my = y + 14 + Math.floor(i / cols) * 82, on = pf === i + 1, cw = Math.floor((bw - 6) / 3);
    button(mx, my, bw - 6, 13, wd, on, { tip: "PERFORM " + wd + (on ? ": in use" : ". Click to use it"), click: () => setInt(dv, P(9), i + 1) }, c);
    crModeCells(i + 1).forEach((e, k) => crCell(dv, slot, P, e, mx + (k % 3) * cw, my + 17 + Math.floor(k / 3) * 21, cw - 2, on ? "" : wd + " is not in use"));
  });
  [[5, "STYLE"], [6, "EXT"], [7, "6TH"], [8, "SECRET"]].forEach(([id, l], k) => numCell(dv, P(id), x + 4 + k * (kw + 1), y + 150, kw, l, c));
  // the chord as voiced on a keyboard: the root white, extensions orange, the bass teal, a bar under each octave of RANGE
  const kbY = top + h - 30, nk = Math.min(61, Math.floor((Wd - 8) / 6)), kw2 = Math.floor((Wd - 8) / nk), lo = 24, rng = val(P(13));
  if (kbY > y + 172) {
    keyStrip(x + 4, kbY, nk, kw2, 22, 0, (i) => { const p = lo + i; if (!n) return null; if (z[13] && p === z[13] - 1) return CR_TEAL; for (let j = 0; j < n; j++) if (z[1 + j] === p) return p % 12 === root % 12 ? INK : j >= 3 ? CR_ORA : c; return null; });
    if (n) for (let r = 0; r < rng; r++) { const a = z[1] + 12 * r - lo; if (a >= 0 && a < nk) rect(x + 4 + a * kw2, kbY + 24, Math.min(12, nk - a) * kw2 - 1, 2, fade(c, 0.6)); }
  }
}
// RAKE's large view (picture 06): the ring large enough to play, its notes named, the values beside it
function drawRakeBig(x, top, Wd, h, d) {
  const slot = d.at, m = mfxp[slot], P = (i) => m.get(i), dv = 18 + slot, c = MIDIC;
  if (!P(11)) return;
  const size = Math.max(120, Math.min(h - 30, Math.floor(Wd * 0.5))), eng = val(P(0));
  rakeRing(slot, P, x + 4, top + 22, size, true);
  const vx = x + size + 28;
  text(vx, top + 22, "ENGINE", DIM);
  RK_ENG.forEach((wd, i) => button(vx + i * 62, top + 32, 58, 13, wd, eng === i, { tip: "ENGINE " + wd, click: () => setInt(dv, P(0), i) }, c));
  [[1, "STYLE"], [2, "RANGE"], [3, "FRICTION"], [4, "GATE"], [9, "QUANTIZE"], [10, "AMOUNT"], [6, "LFO SHAPE"], [7, "LFO RATE"], [8, "LFO DEPTH"], [11, "CHANCE"]]
    .forEach(([id, l], k) => numCell(dv, P(id), vx + (k % 4) * 62, top + 56 + Math.floor(k / 4) * 26, 60, l, c, id === 10 && !val(P(9)) ? "QUANTIZE is off" : ""));
  button(vx, top + 140, 58, 13, "LATCH", val(P(5)) === 1, { tip: "LATCH: the last chord stays on the ring", click: () => setInt(dv, P(5), val(P(5)) ? 0 : 1) }, c);
}
// GRIII's large view (picture 07): the rings large, each voice's numbers under its ring, the scene, DROP and FILL
function drawGriiiBig(x, top, Wd, h, d) {
  const slot = d.at, m = mfxp[slot], P = (i) => m.get(i), dv = 18 + slot, B = blobOf(slot), c = MIDIC;
  if (!P(9)) return;
  const rw = Math.floor((Wd - 16) / 4), rh = Math.max(80, Math.min(rw - 8, h - 150));
  for (let v = 0; v < 4; v++) {
    const rx = x + 4 + v * rw;
    grRing(slot, P, v, rx, top + 22, rw - 8, rh);
    knobCell(dv, P(v), rx, top + 28 + rh, GR_V[v], 60, "", 19);
    grVoice(slot, rx + 62, top + 28 + rh, Math.floor((rw - 70) / 3), 3, v);
  }
  const gy = top + rh + 76;
  [[4, "CHAOS"], [5, "HUMANIZE"], [6, "SWING"], [8, "DROP"], [9, "SCENE"]].forEach(([id, l], k) => knobCell(dv, P(id), x + 4 + k * 64, gy, l, 62, id === 9 && !B(32) ? "no scene B kept" : "", 19));
  button(x + 340, gy + 6, 60, 13, "FILL", val(P(7)) === 1, { tip: "FILL: half as dense again while on", click: () => setInt(dv, P(7), val(P(7)) ? 0 : 1) }, c);
  button(x + 404, gy + 6, 60, 13, "KEEP B", !!B(32), { tip: "Keep what is set now as SCENE B; right-click to forget it", click: () => grKeepB(slot, P), menu: () => { blobSet(slot, 32, 0); say("SCENE B FORGOTTEN."); } }, c);
}
// MONITOR's large view (docs/DEVICES-PLAN.md 2.6, picture 03): the last 64, with when each came, and the keys sounding now
function drawMonitorBig(x, top, Wd, h, d) {
  const t = sel.t, slot = d.at, v = monView(slot), m = mfxp[slot], P = (i) => m.get(i), dvn = 18 + slot, c = MIDIC;
  const cols = [["TIME", 0], ["NOTE", 60], ["NUMBER", 100], ["VELOCITY", 148], ["LENGTH", 206], ["FROM", 262]], ty = top + 24, k0 = Math.max(1, Math.min(2.2, Wd * 0.58 / 360)), lw = Math.round(360 * k0);
  const sx = (k) => Math.round(cols[k][1] * k0);
  cols.forEach(([l], k) => text(x + 4 + sx(k), ty, l, DIM));
  const rows = Math.max(1, Math.floor((h - 44) / 10));
  let r = 0;
  for (let i = 0; v && i < v.n && r < rows; i++) {
    const e = v.ev(i);
    if (!e.vel && val(P(0)) === 0) continue;
    const ry = ty + 14 + r * 10;
    if (!r) fillr(x, ry - 1, lw, 10, OFF);
    const cs = r ? DIM : INK;
    [monTime(e.tick), noteName(e.pitch), String(e.pitch), e.vel ? String(e.vel) : "END", e.vel ? monLen(e.len) : "", monFrom(t, e.from)].forEach((s, k) => text(x + 4 + sx(k), ry, s, cs));
    r++;
  }
  if (!r) text(x + 4, ty + 14, "NO NOTE HAS PASSED YET. PLAY ONE, OR START THE CLOCK.", GREY);
  const rx = x + lw + 24, rw = Math.max(122, Wd - lw - 28);
  text(rx, ty, "SOUNDING NOW", DIM);
  const nk = rw >= 244 ? 61 : 37, kw = Math.max(2, Math.floor(rw / nk)), lo = nk === 61 ? 36 : 48;      // five octaves from C2, or three from C3 where there is less room
  keyStrip(rx, ty + 14, nk, kw, 40, lo, (i) => v && v.sounding(lo + i) ? INK : null);
  const wide = rw >= 330, at = (k) => wide ? [rx + k * 110, ty + 70] : [rx, ty + 66 + k * 22];      // the three side by side, or one under another
  [["NOTES A SECOND", v ? String(v.nps) : "0"], ["SHOW", P(0) ? P(0).text : ""], ["HOLD", P(1) && val(P(1)) ? "ON" : "OFF"]].forEach(([l, s], k) => { const [lx, ly] = at(k); text(lx, ly, l, DIM); text(lx, ly + 10, s, c); });
  hit(...at(1), 90, 20, { tip: "SHOW " + (P(0) ? P(0).text : "") + ". Click for " + (val(P(0)) ? "notes only" : "their ends too"), click: () => setPar(dvn, P(0), val(P(0)) ? 0 : 1) });
  hit(...at(2), 90, 20, { tip: "HOLD " + (val(P(1)) ? "is on: the list is stopped. Click to let it run" : "is off. Click to stop the list"), click: () => setPar(dvn, P(1), val(P(1)) ? 0 : 1) });
}
// The large view, for any device that has one (docs/DEVICES-PLAN.md 1.4): it takes the clips' and the mixer's place
// and is not kept with the project. Its head is the frame's: the device's icon, name and a line of state, CLOSE.
// ELASTICAT's is drawn by itself (drawElastiBig) and opened by the same button on its head.
const BIGS = { choralroot: { draw: drawChoralRootBig, what: "the chord keys, the chord's name and pads, and every perform mode at a size to play", open: "LARGE VIEW: CHORALROOT'S KEYS, ITS CHORD AND PADS, AND EVERY PERFORM MODE." },
  rake: { draw: drawRakeBig, what: "the ring large enough to play, its notes named", open: "LARGE VIEW: RAKE'S RING, LARGE ENOUGH TO PLAY. DRAG ROUND IT TO SPIN." },
  griii: { draw: drawGriiiBig, what: "the four rings large, each voice's numbers under it", open: "LARGE VIEW: GRIII'S FOUR RINGS, EACH VOICE'S NUMBERS UNDER IT." },
  arp: { draw: drawArpBig, what: "its two patterns at full width, and the keys held in the order they play", open: "LARGE VIEW: THE ARP'S TWO PATTERNS, AND THE KEYS HELD IN THE ORDER THEY PLAY." },
  quartet: { draw: drawQuartetBig, what: "the patch side at a size to work on, with the cables in use under it", open: "LARGE VIEW: QUARTET'S PATCH SIDE. DRAG FROM A FILLED NAME TO A POINT FOR A CABLE." },
  evil: { draw: drawEvilBig, what: "the machine at twice the size, each PAL modulator's 48 frames with your own shapes drawn there, and the chip's registers", open: "LARGE VIEW: THE EVIL GENIUS. EACH ROW IS A PAL MODULATOR'S FRAMES; DRAG ON ONE FOR ITS SPEED AND DEPTH, OR DRAW YOUR OWN SHAPE ON IT." },
  strum: { draw: drawStrumBig, what: "the neck across the page with the chord's shape on it, a finger at a click, and every chord to choose", open: "LARGE VIEW: STRUM'S NECK. CLICK A STRING AT A FRET TO PUT A FINGER THERE, AT THE NUT TO LEAVE IT OUT; CLICK A CHORD BELOW TO FRET IT." },
  waves: { draw: drawWavesBig, what: "one oscillator's table at full size, the cycle it reads, every table to choose from and the place to drop a sound file", open: "LARGE VIEW: WAVES' TABLES. CLICK ONE TO PUT IT ON THE OSCILLATOR SHOWN, OR DROP A SOUND FILE TO MAKE ONE." },
  zones: { draw: drawZonesBig, what: "the zones' map at full width, edges to drag, the groups and the chosen zone's every number", open: "LARGE VIEW: THE ZONES' MAP. DRAG A BLOCK'S EDGES FOR ITS RANGE." },
  monitor: { draw: drawMonitorBig, what: "the last 64 notes, with their time, and the keys sounding now", open: "LARGE VIEW: THE LAST 64 NOTES, WITH THEIR TIME, AND THE KEYS SOUNDING NOW.", tools: (d) => [["CLEAR", "Forget the notes listed", () => { send("w_mfx", sel.t, 4, d.at); say("MONITOR CLEARED."); }]] } };
let bigKey = "";                                         // the device whose large view is open ("mfx0".."mfx3"), on the chosen track
const bigDev = () => { if (!bigKey || !model || showMaster) return null; const d = bigKey.startsWith("mfx") ? find(model.tracks[sel.t].devices, "midi", +bigKey.slice(3)) : bigKey === "src" ? find(model.tracks[sel.t].devices, "src") : null, y = d && CAT.byType.get(d.type); return y && BIGS[y.panel] ? { d, y, big: BIGS[y.panel] } : null; };
function bigToggle(key) {
  if (elBig) elClose();
  bigKey = bigKey === key ? "" : key;
  const b = bigDev();
  say(b ? b.big.open : "LARGE VIEW CLOSED.");
}
function drawBig() {
  const b = bigDev(), top = SY, h = TABY - top, x = 8, Wd = W - 16, c = MIDIC;
  rect(0, top, W, h, PAPER);
  hit(0, top, W, h, {});                                // (nothing under it is reached)
  if (!b) return;
  icon(x, top + 6, "note", c); ntext(x + 12, top + 6, b.y.name + "  " + (b.y.panel === "monitor" ? "LAST 64" : ""), INK, Wd - 160);
  let bx = x + Wd - 44;
  button(bx, top + 4, 44, 11, "CLOSE", false, { tip: "Close the large view: the clips and the mixer come back", click: () => { bigKey = ""; say("LARGE VIEW CLOSED."); } }, c);
  for (const [l, tip, go] of (b.big.tools ? b.big.tools(b.d) : [])) { bx -= tw(l) + 12; button(bx, top + 4, tw(l) + 10, 11, l, false, { tip, click: go }, c); }
  b.big.draw(x, top + 16, Wd, h - 16, b.d);
}
let SEQ = ["STEP", "LANES", "TUMBLE"];
const dropNote = (t, pitch) => send("w_tumble", t, sel.c, 0, pitch, 0);       // a note into the chosen clip's polygon
function tknob(x, y, label, v, shown, set) {            // a knob the page keeps: the tumble sequencer's
  const over = hit(x, y, 38, 34, { tip: label + " " + shown + ". Drag up or down", start: () => v, drag: (d, v0) => set(Math.max(0, Math.min(1, v0 - d.dy / 110))) });
  text(x + ((38 - tw(label)) >> 1), y, label, over ? INK : DIM);
  knob(x + 12, y + 10, v, over ? PAL[sel.t] : INK);
  text(x + ((38 - tw(shown)) >> 1), y + 26, shown);
}
// TUMBLE's editor: the polygon, the notes in it, and its shape. The notes are the chosen clip's; while that clip
// plays they are drawn where the engine has them (S.tum), and at rest where they will be dropped from.
function drawTumble(x, y) {
  const c = PAL[sel.t], cx = x + 56, cy = y + 56, r = 54, t = sel.t, T = tr(t), q = clipOf(model, t, sel.c), notes = (q.tum || []).slice(1), seed = (q.tum || [0])[0];
  const P = (i) => seqPar.get(i), n = P(0) ? Math.round(P(0).min + P(0).v * (P(0).max - P(0).min)) : 5, live = S.state[0] > 0 && T.clip === sel.c && S.tum[1] > 0;
  const a0 = live ? S.tum[0] : 0;
  for (let i = 0; i < n; i++) {
    const a = a0 + i * 2 * Math.PI / n, b = a0 + (i + 1) * 2 * Math.PI / n;
    line(cx + r * Math.cos(a), cy + r * Math.sin(a), cx + r * Math.cos(b), cy + r * Math.sin(b));
  }
  notes.forEach((pitch, k) => {
    const bx = live ? S.tum[2 + k * 4] : (k % 3 - 1) * 0.2, by = live ? S.tum[3 + k * 4] : -0.2 + Math.floor(k / 3) * 0.14, ringing = live ? S.tum[5 + k * 4] : 0, d = ringing > 28 ? 3 : 2;
    rect(Math.round(cx + bx * r) - d, Math.round(cy + by * r) - d, d * 2 + 1, d * 2 + 1, ringing ? c : INK);
  });
  hit(cx - r, cy - r, 2 * r, 2 * r, { tip: notes.length ? "The polygon holds " + notes.length + (notes.length > 1 ? " notes: " : " note: ") + notes.map(noteName).join(" ") + ". Each sounds when it strikes a wall. Play a key to drop another in"
    : "The polygon is empty. Play a key to drop a note in" });
  if (!notes.length) { text(cx - 27, cy - 8, "PLAY A KEY"); text(cx - 39, cy + 2, "TO DROP A NOTE"); }
  const kx = x + 122;
  [[0, "SIDES"], [1, "SPIN"], [2, "GRAV"], [3, "BOUNCE"]].forEach(([id, l], i) => knobCell(1, P(id), kx + (i % 2) * 38, y + (i >> 1) * 40, l, 38));
  tknob(kx + 76, y, "SEED", seed / 99, String(seed), (v) => send("w_tumble", t, sel.c, 3, 0, Math.round(v * 99)));
  button(kx + 4, y + 84, 68, 13, "CLEAR " + notes.length, false, { tip: "Take every note out of this clip's polygon", click: () => { send("w_tumble", t, sel.c, 2, 0, 0); say("THE POLYGON OF CLIP " + (sel.c + 1) + " IS EMPTY."); } });
  button(kx + 76, y + 84, 34, 13, "BACK", false, { tip: "Take the newest note out of the polygon", click: () => send("w_tumble", t, sel.c, 1, -1, 0) });
  text(kx + 4, y + 104, live ? "TURNING" : T.clip === sel.c && S.state[0] > 0 ? "EMPTY" : "LAUNCH THE CLIP", live ? c : INK);
}
// The editor registry: a sequencer's own picture, by the name its type gives in the catalog. One this page has no
// editor for gets the plain panel, as a device with no picture does.
const EDITORS = { step: { w: 16 * 13, draw: (x, y) => drawSteps(x, y, false), help: "One bar of the chosen clip, a column a step. A bar standing in a column is a note there: the taller, the higher its pitch. A mark on top of it: more than one note, a chord. Click a step to put in the last note played, or to take its notes out. A clip longer than a bar is shown a bar at a time; the step strip below has the way to the other bars. The Clip tab has every note" },
  lanes: { w: 54 + 16 * 13, draw: (x, y) => drawSteps(x, y, true), help: "A kit's lanes: a row a pad, a block a step, eight pads at a time (the eight the chosen pad is among). Click a block to switch the pad on or off there; click a pad's name to hear it and choose it. Each lane can have a length, a rate and a direction of its own, set in the Clip tab, and then drifts against the others. A clip longer than a bar is shown a bar at a time" },
  tumble: { w: 122 + 3 * 38, draw: (x, y) => drawTumble(x, y), help: "TUMBLE drops the clip's notes into a turning polygon. Each falls, bounces off the walls, and sounds when it strikes one: the harder, the louder. The same notes, shape and seed play the same every time. Bake to steps, in its swap list, writes what it plays into the clip as plain steps" } };
function editorOf(t) {
  const d = devAt(t, 1), y = d && CAT.byType.get(d.type), own = y && EDITORS[y.panel];
  return own ? { ...own, name: y.name } : { w: plainW(seqPar), draw: (x, yy) => drawPlain(x, yy, 1, seqPar), name: y ? y.name : "UNKNOWN", help: "" };
}
// Which bar of the chosen clip the step views show (docs/M0-AUDIT.md 51). They show sixteen steps, and a clip may be
// sixteen bars: while the clip plays they follow its playhead, until a bar is asked for by hand; choosing a clip, or
// a click on the bar's number, follows again.
let stepPg = 0, pgKey = -1, pgFollow = true;
function stepPage(len, play) {
  const pages = Math.max(1, Math.ceil(len / 16));
  if (pgKey !== S.at) { pgKey = S.at; stepPg = 0; pgFollow = true; }
  if (pgFollow && play >= 0 && pages > 1) stepPg = Math.floor(play / 16);
  return (stepPg = Math.max(0, Math.min(pages - 1, stepPg)));
}
const padAt16 = (row, st) => (S.grid && S.grid.length > st * 32 + row ? S.grid[st * 32 + row] : st < 16 ? S.rows[row * 16 + st] : 0);      // a kit pad's note on a step of any bar
function drawSteps(x, y0, kit) {
  const y = y0;
  const T = tr(sel.t), c = PAL[sel.t], len = S.steps[0] | S.steps[1] << 8, play = T.clip === sel.c ? T.step : -1, CS = 13, pg = stepPage(len, play), p0 = pg * 16, pages = Math.ceil(len / 16);
  const pickStep = (s, pitch, add) => {                      // a step chosen for locks: every knob then locks its value on it. The same one again lets go
    const row = pitch >= 0 && lastPitch !== pitch;       // (a kit: another pad's row is another choice, not this one let go)
    if (row) { lastPitch = pitch; send("w_padsel", sel.t, pitch - 36); if (!add) lockNone(); }
    const on = lockPick(s, add && !row);
    send("w_lockstep", sel.c, lockStep);
    say(lockSet.size > 1 ? lockWords() + " CHOSEN: A VALUE TURNED IS LOCKED ON EACH. ESCAPE LETS GO." : !on && !lockSet.size ? "STEP " + (s + 1) + " LET GO."
      : lockWords() + (pitch >= 0 ? " OF " + padLabel(pitch - 36) : "") + " CHOSEN: TURN A VALUE TO LOCK IT THERE. SHIFT OR " + (MAC ? "CMD" : "CTRL") + " AND A CLICK ADDS ANOTHER STEP. ESCAPE LETS GO.");
  };
  const LOCKTIP = ". Hold it, or click with Shift or " + (MAC ? "Cmd" : "Ctrl") + ", to choose it for locks: a value turned then is locked on this step";
  if (kit) {
    const r0 = curPad() & ~7;                           // the eight lanes the chosen pad is among
    const lk = new Set();                               // which pads have a lock on which steps: a lock is its device's, and a device is a pad's
    if (model) for (const l of locksOf(CAT, model.tracks[sel.t], clipOf(model, sel.t, sel.c))) if (l.dev) { const pd = l.dev.role === "layer" ? l.dev.pad : l.dev.role === "pad" || l.dev.role === "strip" ? l.dev.at : -1; if (pd >= 0) lk.add(pd * 256 + l.step); }
    for (let r = r0; r < r0 + 8; r++) {
      const ry = y + (r - r0) * CS, name = fitw(padLabel(r), 48);
      const over = hit(x, ry, 52, CS - 1, { tip: name + ". Click to hear it and choose it", click: () => { lastPitch = 36 + r; trig = now; send("w_padsel", sel.t, r); send("w_pad", sel.t, 36 + r, 100); } });
      text(x, ry + 3, name, kit[r] && !kit[r].heard ? GREY : over || lastPitch === 36 + r ? c : INK);         // a lane whose pad is muted, or soloed over, is named in grey
      const LL = S.lanes ? S.lanes[r * 8] : len, lp = S.lanes && T.clip === sel.c ? S.lanes[r * 8 + 4] - 1 : play;
      for (let k = 0; k < 16; k++) {
        const s = p0 + k, sx = x + 54 + k * CS, on = padAt16(r, s), dead = s >= LL, play = lp;
        const locked = lk.has(r * 256 + s), me = lockSet.has(s) && lastPitch === 36 + r;
        const o2 = !dead && hit(sx, ry, CS - 1, CS - 1, { tip: name + " step " + (s + 1) + (on ? ", on" : locked ? ", a ghost step: no note, and its locks move what is sounding" : ", off") + (locked ? ", with locks" : "") + ". Click to turn it " + (on ? "off" : "on") + LOCKTIP,
          click: () => { if (mods.shift || mods.cmd) pickStep(s, 36 + r, true); else send("w_toggle", sel.t, sel.c, s, 36 + r); }, hold: () => pickStep(s, 36 + r, false) });
        if (dead) fillr(sx, ry, CS - 1, CS - 1, WELL);
        else {
          fillr(sx, ry, CS - 1, CS - 1, on ? (s === play ? INK : c) : s === play ? DIM : k % 4 ? OFF : GREY);
          if (locked) { const ink = on ? PAPER : c, dx = sx + ((CS - 1) >> 1) - 2, dy = ry + ((CS - 1) >> 1) - 2; rect(dx + 2, dy, 1, 5, ink); rect(dx + 1, dy + 1, 3, 3, ink); rect(dx, dy + 2, 5, 1, ink); }     // a lock: a diamond. On a step with no note it is all there is: a ghost step
          if (me) { box(sx, ry, CS - 1, CS - 1, INK); box(sx + 1, ry + 1, CS - 3, CS - 3, on ? PAPER : INK); } else if (o2) box(sx, ry, CS - 1, CS - 1, INK);
        }
      }
    }
    if (pages > 1) text(x, y + 8 * CS + 6, "BAR " + (pg + 1) + " OF " + pages, DIM);
    return;
  }
  for (let k = 0; k < 16; k++) {
    const s = p0 + k, sx = x + k * CS, o = 4 + s * 4, n = s < len ? S.steps[o] : 0, pitch = S.steps[o + 1], dead = s >= len;
    const over = !dead && hit(sx, y, CS - 1, 60, { tip: "Step " + (s + 1) + (n ? ", " + n + (n > 1 ? " notes" : " note") + ". Click to change it" : ", empty. Click to add the last note played") + LOCKTIP,
      click: () => { if (mods.shift || mods.cmd) pickStep(s, -1, true); else send("w_toggle", sel.t, sel.c, s, n ? pitch : lastPitch); }, hold: () => pickStep(s, -1, false) });
    if (dead) { fillr(sx, y, CS - 1, 60, WELL); continue; }
    fillr(sx, y, CS - 1, 60, s === play ? GREY : k % 4 ? WELL : fade(GREY, 0.5));       // a column a step: its note stands in it, taller for a higher one
    if (lockSet.has(s)) { box(sx, y, CS - 1, 60, INK); box(sx + 1, y + 1, CS - 3, 58, INK); } else if (over) box(sx, y, CS - 1, 60, INK);
    if (n) { const h = Math.max(4, Math.min(56, (pitch - 24) * 1)); rect(sx + 2, y + 58 - h, CS - 5, h, s === play ? INK : c); }
    if (n > 1) rect(sx + 2, y + 2, CS - 5, 2, c);
    text(sx + (k < 9 ? 3 : 0), y + 64, k + 1, s === play ? c : INK);
  }
  if (pages > 1) text(x, y + 80, "BAR " + (pg + 1) + " OF " + pages, DIM);
}
// the chosen clip's steps, always under the devices: click one to turn it on or off; click its tab to choose it,
// and every knob above then locks its value on that step
let kitPads = [];
function drawStrip() {
  const T = tr(sel.t), c = PAL[sel.t], len = S.steps[0] | S.steps[1] << 8, play = T.clip === sel.c ? T.step : -1, y = STRIPY, x0 = 62, cw = Math.max(24, Math.min(64, Math.floor((W - x0 - 2) / 16)));
  const pads = kitPads, kit = T.type === 2, row = Math.max(0, Math.min(NPAD - 1, lastPitch - 36)), pg = stepPage(len, play), p0 = pg * 16, pages = Math.ceil(len / 16);
  rect(0, y, W, 1, LINE);
  if (showMaster) { text(4, y + 11, "THE TWO RETURNS AND THE MASTER. SENDS A AND B COME BACK HERE. A RETURN'S SWAP BUTTON CHANGES WHAT IT HOLDS."); return; }
  if (T.type === 3) { text(4, y + 11, fitw(W >= 640 ? "AN AUDIO TRACK. ITS CLIPS ARE SOUND: NO STEPS, NO NOTES. THE CLIP TAB SHOWS THE CHOSEN CLIP'S SOUND LARGE." : "AN AUDIO TRACK: ITS CLIPS ARE SOUND. NO STEPS, NO NOTES.", W - 8), DIM); return; }
  if (lockStep >= 0) {
    const lost = model ? locksOf(CAT, model.tracks[sel.t], clipOf(model, sel.t, sel.c)).filter((l) => l.step === lockStep && !l.dev) : [];
    text(4, y + 5, lockSet.size > 1 ? lockSet.size + " STEPS" : "S" + (lockStep + 1) + " LOCK", c);
    button(4, y + 15, 52, 11, "UNLOCK", false, { tip: "Take every lock off " + lockWords().toLowerCase() + (lost.length ? ", the " + lost.length + " on a device that is gone too" : ""), click: () => send("w_unlock", sel.t, -1) });
  } else if (pages > 1) {                               // a clip longer than a bar: which bar the steps are, and the way to the others
    text(4, y + 5, "CLIP " + (sel.c + 1));
    const go = (d) => { stepPg = Math.max(0, Math.min(pages - 1, pg + d)); pgFollow = false; }, lab = (pg + 1) + "/" + pages;
    hbtn(4, y + 15, 11, "<", { tip: "The bar before. The steps stop following the playhead", click: () => go(-1) });
    hbtn(45, y + 15, 11, ">", { tip: "The next bar. The steps stop following the playhead", click: () => go(1) });
    const ov = hit(16, y + 15, 28, 11, { tip: "Bar " + (pg + 1) + " of " + pages + " is shown" + (pgFollow ? ", following the playhead. Click to stay on this bar" : ". Click to follow the playhead again"), click: () => { pgFollow = !pgFollow; } });
    text(16 + ((28 - tw(lab)) >> 1), y + 17, lab, ov ? INK : pgFollow ? c : DIM);
  } else { text(4, y + 5, "CLIP " + (sel.c + 1)); text(4, y + 16, kit ? padLabel(row).slice(0, 9) : "STEPS"); }
  if (S.seq[sel.t] === 2) { const m = "TUMBLE PLAYS THIS CLIP'S POLYGON. ITS STEPS REST.", mx = x0 + ((16 * cw - 2 - tw(m)) >> 1); dith(x0, y + 3, 16 * cw - 2, 24, "d12"); rect(mx - 6, y + 9, tw(m) + 12, 11, PAPER); text(mx, y + 11, m); return; }
  for (let k = 0; k < 16; k++) {
    const s = p0 + k, sx = x0 + k * cw, o = 4 + s * 4, dead = s >= len, on = !dead && (kit ? padAt16(row, s) : S.steps[o]), locks = dead ? 0 : S.steps[o + 3], me = lockSet.has(s), gone = dead ? 0 : S.unres[s];
    if (dead) { dith(sx, y + 3, cw - 2, 24, "d12"); continue; }
    const pick = (add) => { lockPick(s, add === true); send("w_lockstep", sel.c, lockStep); if (lockSet.size > 1) say(lockWords() + " CHOSEN: A VALUE TURNED IS LOCKED ON EACH. ESCAPE LETS GO."); };
    const over = hit(sx, y + 3, cw - 2, 16, { tip: "Step " + (s + 1) + (on ? ", on" : ", off") + ". Click to turn it " + (on ? "off" : "on") + ". Hold it, or click with Shift or " + (MAC ? "Cmd" : "Ctrl") + ", to choose it for locks",
      click: () => { if (mods.shift || mods.cmd) pick(true); else send("w_toggle", sel.t, sel.c, s, kit ? 36 + row : S.steps[o] ? S.steps[o + 1] : lastPitch); }, hold: () => pick(false) });
    const goneWords = gone ? ". " + gone + (gone > 1 ? " are" : " is") + " unresolved: " + (gone > 1 ? "their" : "its") + " device is gone. Undo brings it back" : "";
    const overTab = hit(sx, y + 19, cw - 2, 8, { tip: (me ? "Step " + (s + 1) + " is chosen: knobs lock on it. Click to let go" : "Choose step " + (s + 1) + " to lock knobs on it" + (locks ? ". It has " + locks + (locks > 1 ? " locks" : " lock") : "")) + goneWords,
      click: () => pick(mods.shift || mods.cmd) });
    fillr(sx, y + 3, cw - 2, 15, on ? (s === play ? INK : c) : s === play ? DIM : k % 4 ? OFF : GREY);     // a block a step: its track's colour when on, white as the playhead passes
    if (me || over) box(sx, y + 3, cw - 2, 15, INK);
    text(sx + 3, y + 7, k + 1, on || s === play ? PAPER : k % 4 ? DIM : INK);
    fillr(sx, y + 20, cw - 2, 7, me ? INK : overTab ? GREY : WELL);      // under it, the tab that chooses the step for locking
    if (locks > gone) { const dx = sx + ((cw - 2) >> 1) - 2; rect(dx + 2, y + 21, 1, 5, me ? PAPER : INK); rect(dx + 1, y + 22, 3, 3, me ? PAPER : INK); rect(dx, y + 23, 5, 1, me ? PAPER : INK); }     // a lock: a white diamond
    if (gone) { rect(sx + cw - 8, y + 21, 5, 5, me ? PAPER : REC); rect(sx + cw - 6, y + 22, 1, 2, me ? c : PAPER); rect(sx + cw - 6, y + 25, 1, 1, me ? c : PAPER); }     // a warning mark: a lock that has lost its device
  }
}
// The drum rack: a kit's instrument, standing on its own. Sixteen pads in a grid, the lowest at the bottom left as on
// the Move; each holds a drum sampler or a drum synth. Press a pad to hear it and choose it: its device is shown beside
// the rack, where it is swapped and shaped. A drum or a sample dragged from the browser onto a pad lands on that pad.
// A kit's pads light as they sound. The engine counts each pad's strikes (S.lanes, the last of a lane's eight numbers),
// so it does not matter what played the pad: its sequencer, TUMBLE, another track's notes, a MIDI keyboard.
let padSeen = { t: -1, n: new Uint8Array(NPAD) }, padAt = new Float64Array(NPAD);
function padWatch() {
  const L = S.lanes;
  if (!L || L.length < NPAD * 8) return;
  const fresh = padSeen.t !== sel.t;                    // another track chosen: its counts are where it stands, not strikes
  for (let l = 0; l < NPAD; l++) { const n = L[l * 8 + 7]; if (!fresh && n !== padSeen.n[l]) padAt[l] = performance.now(); padSeen.n[l] = n; }
  if (fresh) { padSeen.t = sel.t; padAt.fill(0); }
}
let padRects = [], rackBank = 0, rackSeen = -1, bankWait = { b: -1, t: 0 }, altHeld = false, cmdHeld = false;
const CMDKEY = /Mac|iPhone|iPad/.test(navigator.platform || "") ? "Cmd" : "Ctrl";
// A pad let go over another: the two change places, so one let go over an empty pad has moved; with Alt held the other
// becomes a copy of it (as Live's Drum Rack does both). The sounds this page keeps for pads go the same way, in send().
function padDrop(t, from) {
  const r = padRects.find((q) => mouse.x >= q.x && mouse.x < q.x + q.w && mouse.y >= q.y && mouse.y < q.y + q.h);
  if (!r || r.l === from) return;
  const to = r.l, a = padLabel(from), was = kit[to] && !kit[to].empty ? padLabel(to) : "";
  if (cmdHeld) {                                        // with Cmd or Ctrl held: everything the carried pad holds becomes more layers of this one (docs/M0-AUDIT.md 84)
    const src = laysOf(t, from).filter(layFull).length, tgt = laysOf(t, to), have = tgt.length === 1 && !layFull(tgt[0]) ? 0 : tgt.length, fit = Math.min(src, NLAY - have);
    if (!src) return say("PAD " + (from + 1) + " HOLDS NOTHING TO ADD.");
    if (fit <= 0) return say("PAD " + (to + 1) + " HOLDS EIGHT LAYERS, WHICH IS ALL A PAD HOLDS.");
    send("w_padstack", t, from, to); ui.lay = true; keep();
    say("PAD " + (from + 1) + " " + a + " ADDED TO PAD " + (to + 1) + (was ? " " + was : "") + ": " + fit + (fit === 1 ? " LAYER" : " LAYERS") + " MORE, " + (have + fit) + " IN ALL" + (fit < src ? ". " + (src - fit) + " FOUND NO ROOM" : "") + ". PAD " + (from + 1) + " STAYS AS IT WAS. THIS CANNOT BE UNDONE.");
    lastPitch = 36 + to; send("w_padsel", t, to);
    return;
  }
  if (altHeld) { send("w_padcopy", t, from, to); say("PAD " + (from + 1) + " " + a + " COPIED TO PAD " + (to + 1) + (was ? ", IN PLACE OF " + was + ". UNDO BRINGS IT BACK" : "") + "."); }
  else { send("w_padswap", t, from, to); say(was ? "PAD " + (from + 1) + " " + a + " AND PAD " + (to + 1) + " " + was + " CHANGED PLACES." : a + " MOVED TO PAD " + (to + 1) + "."); }
  lastPitch = 36 + to; send("w_padsel", t, to);
}
// A pad baked (docs/M0-AUDIT.md 84, 85): the engine strikes it once, writes down what sounds, and puts that one
// sound on the pad in place of its layers. BAKE is the pad by itself; BAKE + FX is everything that sounds, through the
// track's effects, the returns and the master's. It takes as long as the sound lasts. A window asks how: how hard the
// pad is struck, one channel or two, and with the effects how long a tail is kept. It is a step of undo.
let padBaking = null;                                   // { t, pad, fx, was, ats, at, name }
// A question before a change that is more than it looks (7.4): a box over everything, its words, and two buttons.
// { title, words, yes, no, go }. Escape or a click away is NO
let askBox = null;
function ask(title, words, yes, go) { askBox = { title, words, yes, no: "CANCEL", go }; say(words + " PRESS " + yes + " OR " + askBox.no + "."); }
function drawAskBox() {
  const q = askBox, w = 220, lines = wrapWords(q.words, w - 8), h = 14 + lines.length * 9 + 20, x = (FW - w) >> 1, y = Math.max(SY, (H - STAT - h) >> 1), c = PAL[sel.t];
  const no = () => { askBox = null; say("NOT DONE."); };
  hit(0, 0, FW, H, { tip: "Click away: " + q.no.toLowerCase() + ", nothing changes", click: no });
  panel(x - 2, y - 2, w + 4, h + 4, c); fillr(x, y, w, 11, c); text(x + 4, y + 2, fitw(q.title, w - 8), PAPER);
  hit(x, y + 11, w, h - 11, { tip: q.words });
  lines.forEach((ln, i) => text(x + 4, y + 15 + i * 9, ln, INK));
  const by = y + h - 15;
  button(x + w - 4 - 50, by, 50, 12, q.no, false, { tip: "Nothing changes. Escape does the same", click: no });
  button(x + w - 4 - 50 - 4 - 60, by, 60, 12, q.yes, true, { tip: q.words, click: () => { askBox = null; q.go(); } }, c);
}
let bakeWin = null;                                     // { t, pad }: the window is open for that pad
const bakeOpt = { fx: false, vel: 100, stereo: true, tail: -1, fresh: false };       // what was chosen last: kept while the page is open. tail: seconds, under 0 until it is silent
const BAKE_TAIL_S = 10;
const padSig = (t, pad) => JSON.stringify(laysOf(t, pad).map((d) => (d ? [d.id, d.type, d.path] : 0)));
function padBake(t, pad, o = bakeOpt) {
  if (padBaking) return say("A PAD IS BEING BAKED ALREADY: WAIT FOR IT.");
  if (o.fx && S.state[0] > 0) return say("STOP THE TRANSPORT FIRST: BAKE + FX WRITES DOWN EVERYTHING THAT SOUNDS.");
  const name = padLabel(pad), vel = Math.max(1, Math.min(127, Math.round(o.vel))), dest = o.fresh ? kit.findIndex((k, i) => i < NPAD && (!k || k.empty)) : -1;
  if (o.fresh && dest < 0) return say("NO PAD IS FREE TO TAKE THE BAKED SOUND: EVERY PAD HOLDS SOMETHING.");
  padBaking = { t, pad, dest, fx: o.fx, name, was: padSig(t, dest < 0 ? pad : dest), ats: dest < 0 ? laysOf(t, pad).filter(Boolean).map((d) => d.at) : [], at: performance.now() };
  send("w_padbake", t, pad, o.fx ? 1 : 0, vel + (o.stereo ? 256 : 0) + (o.fresh ? 512 : 0), o.fx ? o.tail : -1);
  say("BAKING PAD " + (pad + 1) + " " + name + (o.fx ? " THROUGH EVERY EFFECT" : "") + ", STRUCK AT " + vel + ", " + (o.stereo ? "STEREO" : "MONO") + (dest < 0 ? "" : ", ONTO PAD " + (dest + 1)) + ": IT PLAYS ONCE, AND IS WRITTEN DOWN.");
}
function padBakeWatch() {                               // the baked sound has arrived on its pad, or never came (a refusal is said in the engine's own words)
  const q = padBaking;
  padsResync();
  if (!q || !model) return;
  const to = q.dest < 0 ? q.pad : q.dest;
  if (padSig(q.t, to) === q.was) { if (performance.now() - q.at > 50000) { padBaking = null; say("PAD " + (q.pad + 1) + " WAS NOT BAKED."); } return; }
  padBaking = null;
  q.ats.forEach((s) => userSamples.delete(q.t + ":" + s));
  keepSamples(); dirty = true;
  if (!engine) node.port.postMessage({ sound: { t: q.t, slot: to } });      // with the engine in this page the new sound is fetched, since nothing else holds it
  if (q.dest >= 0) { if (q.t === sel.t) { rackBank = q.dest >> 4; lastPitch = 36 + q.dest; send("w_padsel", q.t, q.dest); } return say("PAD " + (q.pad + 1) + " " + q.name + " BAKED ONTO PAD " + (q.dest + 1) + (q.fx ? " WITH ITS EFFECTS: THAT PAD GOES PAST THE TRACK'S EFFECTS" : "") + ". PAD " + (q.pad + 1) + " IS AS IT WAS. UNDO EMPTIES PAD " + (q.dest + 1) + " AGAIN."); }
  if (q.t === sel.t && q.pad === curPad()) layChoose(q.t, q.pad, 0);
  say("PAD " + (q.pad + 1) + " " + q.name + " BAKED" + (q.fx ? " WITH ITS EFFECTS: IT GOES PAST THE TRACK'S EFFECTS NOW" : "") + ". IT IS ONE SOUND NOW, IN A SAMPLER. UNDO BRINGS BACK WHAT IT HELD.");
}
// Undo or redo may have put a kit's pads back as they were (a bake, a pad moved, copied or emptied: docs/M0-AUDIT.md
// 85, 87), or a place of any track the sound it had before one was loaded or grabbed into it (docs/M0-AUDIT.md 132). With the engine in this page the engine holds those sounds and this page's own copies no longer match,
// so a moment later they are made to: every sound of a kit that is the page's is fetched again, and a copy kept for a
// place that holds no such sound now is let go.
let resyncAt = 0;
function padsResync() {
  if (!resyncAt || performance.now() < resyncAt || !model) return;
  resyncAt = 0;
  if (engine) return;
  model.tracks.forEach((T, t) => {
    if ((T.type !== 2 && T.type !== 3 && !smpLike(T)) || !T.devices) return;
    const src = smpLike(T) ? find(T.devices, "src") : null;
    const mine = T.type === 0 ? new Set(poolOf(T).map((r, k) => /^page:/.test(r) ? k : -1).filter((k) => k >= 0))      // an ELASTICAT's sixteen
      : T.type === 3 ? new Set((T.sounds || []).map((r, k) => /^page:/.test(r || "") ? k : -1).filter((k) => k >= 0))    // an audio track's sixteen (docs/M0-AUDIT.md 132)
      : smpLike(T) ? new Set(src && /^page:/.test(src.path || "") ? [0] : [])
      : new Set(T.devices.filter((d) => (d.role === "pad" || d.role === "layer") && d.at != null && /^page:/.test(d.path || "")).map((d) => d.at));
    for (const q of [...userSamples.values()]) if (q.t === t && !mine.has(q.slot)) userSamples.delete(t + ":" + q.slot);
    mine.forEach((slot) => node.port.postMessage({ sound: { t, slot } }));
  });
  keepSamples(); dirty = true;
}
// The project's colours, as the Move names and lights them (core/ctl.c, FD_PROJ_RGB)
const PROJ_COL = ["NONE", "RED", "ORANGE", "AMBER", "YELLOW", "LIME", "GREEN", "MINT", "CYAN", "SKY", "BLUE", "INDIGO", "PURPLE", "PINK", "ROSE", "WHITE"];
const PROJ_RGB = ["#282828", "#ff0000", "#ff4600", "#ff8c00", "#ffdc00", "#8cff00", "#00ff00", "#00ff78", "#00ffff", "#008cff", "#0000ff", "#5a00ff", "#aa00ff", "#ff00c8", "#ff3c6e", "#ffffff"];
const projCol = () => (S.state[8] >> 8) & 15;
function colourMenu(x) {
  openMenu(x, 22, "PROJECT COLOUR", PROJ_COL.map((nm, i) => ({ label: nm, on: projCol() === i, tip: i ? "The project is " + nm.toLowerCase() + ": the mark at the top left takes the colour, and the Move shows it in its list of projects" : "No colour",
    pick: () => { send("w_projcol", i); say("PROJECT COLOUR: " + nm + "."); } })));
}
// Grab (docs/M0-AUDIT.md 100, 130): the last bars of what the engine played, onto a kit's pad, a sampler or an audio
// track's clip, as the Move does it. The engine keeps 35 seconds, here as on the Move. When the sound has landed, with
// the engine in this page it is fetched, so the project keeps it; on an audio track the clip is then given it
let grabWait = null;                                    // { t, place, c, bars, was, at }: a grab sent, until its sound is seen
const GRAB_SECS = 35 - 8192 / 44100;                    // what the engine's ring can give (core/rec.c, rc_grab): the bars, and the part of a bar since the last bar line
const grabFits = (b) => { const bpm = S.state[1] || 120; while (b > 1 && (b + 1) * 240 / bpm > GRAB_SECS) b /= 2; return b; };
const grabPlace = (t) => { const used = new Set(model.tracks[t].clips.filter((q) => q.au).map((q) => q.au[0] - 1)); for (let i = 0; i < 16; i++) if (!used.has(i)) return i; return -1; };      // a place no clip plays, as the Move takes
function grabSig(t, place) {                            // what the place holds, to see the grab arrive
  const T = model && model.tracks[t];
  if (!T) return "";
  if (T.type === 2) return padSig(t, place);
  if (T.type === 1) { const d = T.devices && find(T.devices, "src"); return JSON.stringify(d ? [d.id, d.type, d.path] : 0); }
  return String((T.sounds || [])[place] || "");
}
function grabMenu(pt, t, place, c = -1) {
  const T = tr(t), where = T.type === 2 ? "PAD " + (place + 1) : T.type === 1 ? "THE SAMPLER" : "CLIP " + (c + 1), what = T.type === 2 ? "this pad's sound" : T.type === 1 ? "the sampler's sound" : "this clip's sound";
  const undo = T.type === 2 ? "Undo brings back what the pad held" : T.type === 1 ? "Undo brings back the sound the sampler had" : "It goes into a place of the track's sixteen that no clip plays, and the clip is made as long as it. One undo gives the clip back what it played and the place what it held";
  openMenu(pt.x, pt.y, "GRAB ONTO " + where, [1, 2, 4, 8].map((b) => ({ label: "THE LAST " + b + (b === 1 ? " BAR" : " BARS"), tip: "What was just heard, " + b + (b === 1 ? " bar" : " bars") + " of it, becomes " + what + ". While it plays the bars end on the bar line last passed. About thirty-five seconds are kept: fewer bars are taken below 64 beats a minute, or when less has played. " + undo,
    pick: () => {
      const at = T.type === 3 ? grabPlace(t) : T.type === 1 ? 0 : place;
      if (at < 0) return say(trackName(t) + " HOLDS SIXTEEN SOUNDS, AND A CLIP PLAYS EACH. EMPTY A CLIP FIRST.");
      grabWait = { t, place: at, c, bars: grabFits(b), was: grabSig(t, at), at: performance.now() };
      send("w_grab", t, at, b);
    } })));
}
function grabWatch() {                                  // the grabbed sound has arrived, or never came (a refusal is said in the engine's own words)
  const q = grabWait;
  if (!q || !model) return;
  if (grabSig(q.t, q.place) === q.was) { if (performance.now() - q.at > 4000) grabWait = null; return; }
  grabWait = null; dirty = true;
  if (!engine) node.port.postMessage({ sound: { t: q.t, slot: q.place } });       // with the engine in this page nothing else holds it
  const bars = q.bars === 1 ? "THE LAST BAR" : "THE LAST " + q.bars + " BARS", kept = engine ? " IT IS STORED IN THE PROJECT'S FOLDER ON " + engineName() + "." : "";
  if (q.c >= 0) {
    send("w_audioclip", q.t, q.c, 0, q.place, 0); select(q.t, q.c); pendingFit = { t: q.t, c: q.c, until: now + 2000 };
    return say(bars + (q.bars === 1 ? " IS" : " ARE") + " IN CLIP " + (q.c + 1) + " OF " + trackName(q.t) + "." + kept + " ONE UNDO GIVES THE CLIP BACK WHAT IT PLAYED AND THE PLACE WHAT IT HELD.");
  }
  say("GRABBED " + bars + " ONTO " + (tr(q.t).type === 2 ? "PAD " + (q.place + 1) : "THE SAMPLER") + " OF " + trackName(q.t) + "." + kept + (tr(q.t).type === 2 ? " UNDO BRINGS BACK WHAT THE PAD HELD." : " UNDO BRINGS BACK THE SOUND IT HAD."));
}
// Sampling into a kit's pad (docs/M0-AUDIT.md 128), as the Move's Sampling Mode does: the input, one side of it, the
// mix, or one track as it leaves its fader. It begins at once and the record button ends it; the pad then holds it
let padRecAsk = null;                                   // { t, pad, at }: the recording asked for, until the engine says it has begun
// the pad being recorded into, or asked to be a moment ago: it is drawn red and pulsing, as a clip being recorded into is (docs/M0-AUDIT.md 129)
const padRecording = (t, pad) => (recOn() && recSeen && recSeen.t === t && recSeen.pad === pad) || (!!padRecAsk && padRecAsk.t === t && padRecAsk.pad === pad && performance.now() - padRecAsk.at < 1500);
function padRecMenu(pt, t, pad) {
  const go = (src, words) => async () => {
    let late = 0;
    if (recState() > 0) return say(recOn() ? "A RECORDING IS UNDER WAY ALREADY. PRESS RECORD TO END IT FIRST." : "THE LAST RECORDING IS STILL BEING PUT AWAY. TRY AGAIN IN A MOMENT.");
    if (src <= 2 && !engine) { if (!(await micOpen())) return; late = mic.late; }
    padRecAsk = { t, pad, at: performance.now() };
    send("w_padrec", t, pad, src, late);
    say("RECORDING " + words + " INTO PAD " + (pad + 1) + " OF " + trackName(t) + ". PRESS RECORD, OR R, TO END.");
  };
  openMenu(pt.x, pt.y, "RECORD INTO PAD " + (pad + 1) + " FROM", [
    { label: "EXT. IN", tip: "The sound coming in from outside, both sides as one", pick: go(0, "THE INPUT") },
    { label: "EXT. IN LEFT", tip: "The input's left side alone", pick: go(1, "THE INPUT'S LEFT SIDE") },
    { label: "EXT. IN RIGHT", tip: "The input's right side alone", pick: go(2, "THE INPUT'S RIGHT SIDE") },
    { label: "RESAMPLING", tip: "What Feverdream itself plays, every track together", pick: go(3, "THE MIX") },
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((i) => tr(i).type !== 4).map((i) => ({ label: (i + 1) + " " + trackName(i), tip: trackName(i) + " alone, as it leaves its fader" + (i === t ? ": this kit itself" : ""), pick: go(5 + i, trackName(i)) }))]);
}
function padMenu(pt, t, pad) {
  const name = padLabel(pad), empty = !kit[pad] || kit[pad].empty;
  openMenu(pt.x, pt.y, "PAD " + (pad + 1) + (empty ? ", EMPTY" : " " + name), [
    recOn() && (S.live[7] | 0) === t && recSeen && recSeen.pad >= 0
      ? { label: "END THE RECORDING", tip: "The recording into pad " + (recSeen.pad + 1) + " ends, and the pad holds it", pick: () => audioRec() }
      : { label: "RECORD INTO...", tip: "Sample into this pad: the sound from outside, the mix, or one track. A list asks which. It begins at once; the record button ends it. Undo brings back what the pad held", pick: () => setTimeout(() => padRecMenu(pt, t, pad), 0) },
    { label: "GRAB...", tip: "The last bars of what was just heard become this pad's sound: resampling after the fact. A list asks how many bars. Undo brings back what the pad held", pick: () => setTimeout(() => grabMenu(pt, t, pad), 0) },
    !empty && { label: "BAKE...", tip: "The pad is played once and what sounds is written down; the pad then holds that one sound in a sampler, in place of its layers. A window asks how: by itself or through every effect, onto this pad or a new one, how hard it is struck, mono or stereo, and how long a tail. Undo brings back what the pad held",
      pick: () => { if (!kit[pad] || kit[pad].empty) return say("PAD " + (pad + 1) + " HOLDS NOTHING TO BAKE."); bakeWin = { t, pad }; say("BAKE PAD " + (pad + 1) + " " + name + ": CHOOSE HOW, THEN BAKE."); } }].filter(Boolean));
}
// The Bake window, over everything, as a list is: what is baked, how hard the pad is struck, one channel or two, the
// tail; BAKE does it, CANCEL or a click away or Escape shuts it. The tail's row is there only with the effects.
function drawBakeWin() {
  const q = bakeWin, o = bakeOpt, c = PAL[sel.t], w = 176, rows = o.fx ? 5 : 4, h = 14 + rows * 14 + 18;
  const x = (FW - w) >> 1, y = Math.max(SY, (H - STAT - (14 + 5 * 14 + 18)) >> 1), n = laysOf(q.t, q.pad).length, name = padLabel(q.pad);      // (its top stays where it is as the tail's row comes and goes)
  const shutIt = () => { bakeWin = null; };
  hit(0, 0, FW, H, { tip: "Click away to shut the Bake window: nothing is baked", click: () => { shutIt(); say("NOT BAKED."); } });
  panel(x - 2, y - 2, w + 4, h + 4, c); fillr(x, y, w, 11, c); text(x + 4, y + 2, ("BAKE PAD " + (q.pad + 1) + " " + name).slice(0, 32), PAPER);
  hit(x, y + 11, w, h - 11, { tip: "Bake: the pad is played once and what sounds is written down. The pad then holds that one sound in a sampler, in place of " + (n > 1 ? "its " + n + " layers" : "what it held") + ". Undo brings that back" });
  const lx = x + 4, vx = x + 60, vw = w - 64;
  let ry = y + 15;
  const half = (vw - 2) >> 1;
  text(lx, ry + 2, "WHAT", DIM);
  button(vx, ry, half, 11, "PAD ALONE", !o.fx, { tip: "The pad by itself: its " + (n > 1 ? n + " layers" : "sound") + " as it is shaped, before any effect. Its routing stays as it is", click: () => { o.fx = false; say("BAKE: THE PAD ALONE, BEFORE ANY EFFECT."); } }, c);
  button(vx + half + 2, ry, half, 11, "WITH FX", o.fx, { tip: "Heard through the track's effects, the returns and the master's effects, which are then part of the sound: afterwards the pad goes past the track's effects, and the master's and the track's fader still act on it. Only while the transport is stopped", click: () => { o.fx = true; say("BAKE + FX: THROUGH THE TRACK'S EFFECTS, THE RETURNS AND THE MASTER'S."); } }, c);
  ry += 14;
  text(lx, ry + 2, "ONTO", DIM);
  { const free = kit.findIndex((k, i) => i < NPAD && (!k || k.empty));
    button(vx, ry, half, 11, "THIS PAD", !o.fresh, { tip: "The baked sound takes the place of what pad " + (q.pad + 1) + " holds. Undo brings that back", click: () => { o.fresh = false; say("BAKE: ONTO THIS PAD, IN PLACE OF WHAT IT HOLDS."); } }, c);
    button(vx + half + 2, ry, half, 11, "NEW PAD", o.fresh, { tip: "Pad " + (q.pad + 1) + " stays as it is, and the baked sound goes onto the first pad that holds nothing" + (free < 0 ? ": none is free now" : ": pad " + (free + 1) + " now") + ", with this pad's routing", click: () => { o.fresh = true; say("BAKE: ONTO A NEW PAD" + (free < 0 ? ". NONE IS FREE NOW." : ", PAD " + (free + 1) + ". THIS PAD STAYS AS IT IS.")); } }, c); }
  ry += 14;
  text(lx, ry + 2, "VELOCITY", DIM);
  const vf = (o.vel - 1) / 126, ov = hit(vx, ry, vw, 11, { tip: "How hard the pad is struck for the bake, 1 to 127: " + o.vel + ". A hit that hard on the baked pad sounds as it did. Drag across; double-click for 100", start: () => o.vel,
    drag: (dd, v0) => { o.vel = Math.max(1, Math.min(127, Math.round(v0 + dd.dx * 126 / (vw - 2)))); }, end: () => say("BAKE VELOCITY: " + o.vel + "."), dbl: () => { o.vel = 100; say("BAKE VELOCITY: 100."); } });
  fillr(vx, ry, vw, 11, OFF); fillr(vx, ry, Math.round((vw - 2) * vf) + 2, 11, ov ? c : fade(c, 0.6)); text(vx + vw - tw(String(o.vel)) - 3, ry + 2, String(o.vel), INK);
  ry += 14;
  text(lx, ry + 2, "CHANNELS", DIM);
  button(vx, ry, half, 11, "MONO", !o.stereo, { tip: "One channel: left and right as one. The pad's pan and anything wide in it are not in the sound", click: () => { o.stereo = false; say("BAKE: MONO."); } }, c);
  button(vx + half + 2, ry, half, 11, "STEREO", o.stereo, { tip: "Two channels: the pad's pan, and anything wide in it or in the effects, is in the sound", click: () => { o.stereo = true; say("BAKE: STEREO."); } }, c);
  if (o.fx) {                                           // the tail: a reverb or an echo ringing on after the pad's own sound has ended
    ry += 14;
    text(lx, ry + 2, "TAIL", DIM);
    const auto = o.tail < 0, said = () => (o.tail < 0 ? "UNTIL IT IS SILENT" : o.tail.toFixed(1) + " SECONDS");
    button(vx, ry, 30, 11, "AUTO", auto, { tip: "The tail is kept until everything has gone silent, thirty seconds at most", click: () => { o.tail = -1; say("BAKE TAIL: UNTIL IT IS SILENT."); } }, c);
    const bx = vx + 32, bw2 = vw - 32, tf = auto ? 0 : o.tail / BAKE_TAIL_S, ot = hit(bx, ry, bw2, 11, { tip: "How long the effects are let ring after the pad's own sound has ended: " + (auto ? "until silent" : o.tail.toFixed(1) + " seconds") + ". Drag across for a set length, none to " + BAKE_TAIL_S + " seconds; what still rings then is cut off with a short fade",
      start: () => (o.tail < 0 ? 0 : o.tail), drag: (dd, v0) => { o.tail = Math.max(0, Math.min(BAKE_TAIL_S, Math.round((v0 + dd.dx * BAKE_TAIL_S / (bw2 - 2)) * 10) / 10)); }, end: () => say("BAKE TAIL: " + said() + ".") });
    const tl = auto ? "TO SILENCE" : o.tail.toFixed(1) + " S";
    fillr(bx, ry, bw2, 11, OFF); if (!auto) fillr(bx, ry, Math.round((bw2 - 2) * tf) + 2, 11, ot ? c : fade(c, 0.6)); text(bx + bw2 - tw(tl) - 3, ry + 2, tl, auto ? DIM : INK);
  }
  ry += 17;
  button(x + 4, ry, half + 26, 12, "BAKE", true, { tip: "Bake pad " + (q.pad + 1) + " " + name + " now: " + (o.fx ? "through every effect" : "the pad alone") + ", struck at " + o.vel + ", " + (o.stereo ? "stereo" : "mono") + (o.fx ? ", the tail " + (o.tail < 0 ? "until silent" : o.tail.toFixed(1) + " seconds") : "") + (o.fresh ? ", onto a new pad" : "") + ". It takes as long as the sound lasts",
    click: () => { shutIt(); padBake(q.t, q.pad); } }, c);
  button(x + w - 4 - 50, ry, 50, 12, "CANCEL", false, { tip: "Shut the window: nothing is baked. Escape does the same", click: () => { shutIt(); say("NOT BAKED."); } });
}
function padEmpty(t, pad) {                             // Delete, with the rack or the pad's device chosen
  if (!kit[pad] || kit[pad].empty) return say("PAD " + (pad + 1) + " HOLDS NOTHING.");
  const was = padLabel(pad);
  laysOf(t, pad).slice(1).forEach((d) => dropSample(t, d.at));       // its further layers go with it, and the sounds this page keeps for them
  send("w_padclear", t, pad);
  say("PAD " + (pad + 1) + " EMPTIED: " + was + " IS GONE FROM IT. UNDO BRINGS IT BACK.");
}
function drawRack(bx, by, t, cur, ox) {
  const T = tr(t), c = PAL[t], PW = 40, PH = 30, BW = 24, gx = bx + BW, carrying = carry && drag && drag.moved;
  const reach = carrying && (carry.pad != null || carry.kind === "drum synth" || carry.kind === "sample");      // something a pad could take is on its way
  if (rackSeen !== t * 64 + cur) { rackSeen = t * 64 + cur; rackBank = cur >> 4; }       // the chosen pad's bank is the one shown, until the other is asked for
  padRects = [];
  const pulse = Math.floor(now / 180) % 2;
  for (let b = 0; b < 2; b++) {                         // the banks, at the left as Live has them, the lower notes below: each a small picture of its pads
    const y = by + (1 - b) * 61, on = b === rackBank, held = kit.slice(b * 16, b * 16 + 16).filter((k) => !k.empty).length;
    const over = hit(bx, y, BW - 3, 59, { tip: "Bank " + (b + 1) + ", pads " + (b * 16 + 1) + " to " + (b * 16 + 16) + ", from " + noteName(36 + b * 16) + ": " + (held ? held + " of them hold a sound" : "all empty") + (on ? ". The bank shown" : ". Click to show it. A pad or a sound carried over it reaches its pads"),
      click: () => { rackBank = b; } });
    if (reach && over && !on) { if (bankWait.b !== b) bankWait = { b, t: now }; else if (now - bankWait.t > 300) rackBank = b; }      // held over the other bank a moment: its pads come up
    else if (bankWait.b === b) bankWait.b = -1;
    fillr(bx, y, BW - 3, 59, WELL); box(bx, y, BW - 3, 59, on ? c : over ? INK : GREY);
    if (on) box(bx + 1, y + 1, BW - 5, 57, c);
    for (let l = 0; l < 16; l++) {
      const p = b * 16 + l, k = kit[p];
      rect(bx + 3 + (l % 4) * 4, y + 5 + (3 - (l >> 2)) * 4, 3, 3, padRecording(t, p) ? (pulse ? REC : fade(REC, 0.6)) : performance.now() - padAt[p] < 110 ? INK : p === cur ? INK : k && !k.empty ? c : OFF);
    }
    text(bx + 8, y + 27, b + 1, on ? INK : DIM);
    text(bx + 5, y + 42, noteName(36 + b * 16), on ? c : DIM);
  }
  for (let i = 0; i < 16; i++) {
    const l = rackBank * 16 + i, x = gx + (i % 4) * PW, y = by + (3 - (i >> 2)) * PH, k = kit[l] || { src: 0, empty: true, name: "" }, name = padLabel(l), me = l === cur;
    const sounding = T.type === 2 && !k.empty && performance.now() - padAt[l] < 110, recing = padRecording(t, l);
    const routed = (k.choke ? ", choke group " + k.choke : "") + (k.entry ? ", enters past " + (k.entry > 3 ? "every effect" : k.entry + (k.entry > 1 ? " effects" : " effect")) : "") + (k.sends ? ", with sends of its own" : "");
    const over = hit(x, y, PW - 1, PH - 1, { tip: "Pad " + (l + 1) + ", " + noteName(36 + l) + ": " + (recing ? "RECORDING INTO IT. Press record, or R, to end it; the pad then holds what was recorded. " : "") + (k.empty ? "empty. Drop a sound on it from the browser, or carry another pad here. Press to choose it. Right-click to record into it"
        : name + (k.lays > 1 ? ", " + k.lays + " layers in " + PMODE[k.mode].toLowerCase() + " mode" : ", a drum " + (k.src ? "synth" : "sampler")) + (!k.src && missing(t, l) ? ". ITS SOUND IS MISSING, and a starter sound plays instead: load it again, or File > Find missing sounds" : "") + routed + ". Press to choose it" + (ui.padHear ? ", and hear it: Pad Preview is on" : "; its triangle plays it") + ". Drag it onto another pad to move it, with Alt held to copy it, or with " + CMDKEY + " held to add it to that pad as more layers. Right-click to bake it into one sound. Delete empties it"),
      menu: (pt) => padMenu(pt, t, l),
      start: () => { seldev = "rack"; selArr = null; if (l !== cur && ui.lay) say(layWords(t, l)); lastPitch = 36 + l; send("w_padsel", t, l); if (!k.empty && ui.padHear) { trig = now; send("w_pad", t, 36 + l, 100); } return 0; },
      drag: () => { if (!k.empty) carry = { label: name, pad: l }; }, drop: () => { if (carry && carry.pad === l) padDrop(t, l); },
      end: () => { carry = null; if (!k.empty && ui.padHear) send("w_pad", t, 36 + l, 0); } });
    padRects.push({ l, x: ox + x, y, w: PW - 1, h: PH - 1 });
    const aim = reach && over && !(carry.pad === l);    // what is carried would land here
    if (k.empty) {                                      // a pad that holds nothing: dark, with its note
      fillr(x, y, PW - 1, PH - 1, recing ? (pulse ? REC : fade(REC, 0.6)) : over && !carrying ? OFF : WELL);
      box(x, y, PW - 1, PH - 1, me ? INK : recing ? REC : GREY);
      if (me) box(x + 1, y + 1, PW - 3, PH - 3, INK);
      text(x + 3, y + 3, name, recing ? PAPER : me ? INK : DIM);
      if (recing) { rect(x + PW - 9, y + PH - 9, 3, 5, PAPER); rect(x + PW - 10, y + PH - 8, 5, 3, PAPER); }      // the round record dot
      if (aim) box(x - 1, y - 1, PW + 1, PH + 1, INK);
      continue;
    }
    fillr(x, y, PW - 1, PH - 1, recing ? (pulse ? REC : fade(REC, 0.6)) : sounding ? INK : !k.heard ? fade(c, me ? 0.42 : over ? 0.36 : 0.26) : me ? c : fade(c, over ? 0.85 : 0.68));      // a pad: a block of the track's colour, bright when chosen, white as it sounds, sunk when it is not to be heard
    if (me) { box(x, y, PW - 1, PH - 1, INK); box(x + 1, y + 1, PW - 3, PH - 3, INK); }
    const ink = k.heard || recing ? PAPER : DIM;
    // Its name at the left, a word a line; at the right a column, set off by a line: mute, play, solo (the owner's
    // drawing, docs/M0-AUDIT.md 86). What else there is to say of it is a row of small marks under the name, which
    // then has two lines rather than three. A pad of several layers reads MULT, as a Drum Rack's does
    const shown = k.lays > 1 ? "MULT" : name, gone = !k.src && missing(t, l), marks = k.lays > 1 || k.src || k.choke || k.entry || k.sends || gone;
    const words = shown.split(" ").filter(Boolean), nl = marks ? 2 : 3, lines = words.length > nl ? [...words.slice(0, nl - 1), words.slice(nl - 1).join(" ")] : words;
    lines.forEach((w, j) => text(x + 3, y + 3 + j * 8, fitw(w, 25), ink));
    if (marks) {
      const my = y + PH - 8, mc = k.heard ? fade(PAPER, 0.6) : GREY;
      let mx = x + 3;
      if (k.lays > 1) { const n = Math.min(k.lays, 4); for (let j = 0; j < n; j++) rect(mx + j * 3, my, 2, 5, mc); mx += n * 3 + 2; }      // several layers: a mark for each (four at most are drawn)
      else if (k.src) { rect(mx + 1, my, 3, 1, mc); rect(mx + 1, my + 4, 3, 1, mc); rect(mx, my + 1, 1, 3, mc); rect(mx + 4, my + 1, 1, 3, mc); mx += 7; }      // a drum synth: a small ring. A sample: nothing
      if (k.entry) { rect(mx, my + 1, 3, 3, PAPER); mx += 5; }                                    // it does not take the whole chain
      if (k.sends) { rect(mx, my + 1, 3, 3, PAPER); rect(mx + 1, my + 2, 1, 1, c); mx += 5; }     // it sends by itself
      if (gone) { fillr(x + PW - 22, my - 2, 8, 8, REC); text(x + PW - 20, my - 1, "?", INK); }   // its sound is missing: a starter sound stands in
      else if (k.choke) text(x + PW - 19, my - 1, k.choke, ink);                                  // its choke group
    }
    const cx = x + PW - 12, line = fade(PAPER, k.heard ? 0.22 : 0.4);
    rect(cx, y + 2, 1, PH - 5, line);
    [["M", k.mute, INK, k.mute ? " is muted. Click to hear it again" : ". Click to mute it: its notes stay, and play nothing", () => { send("w_padmute", t, l, k.mute ? 0 : 1); say("PAD " + (l + 1) + " " + name + (k.mute ? " HEARD AGAIN." : " MUTED.")); }],
     [">", false, c, ". Press to hear it, for as long as it is held", null],
     ["S", k.solo, ACC.dev, k.solo ? " is soloed. Click to let the other pads back in" : ". Click to hear it alone among the kit's pads", () => { send("w_padsolo", t, l, k.solo ? 0 : 1); say("PAD " + (l + 1) + " " + name + (k.solo ? " NO LONGER SOLOED." : " SOLOED: THE OTHER PADS ARE SILENT.")); }]].forEach(([ch, on, hue, tip, click], j) => {
      const sx = cx + 1, sy = y + 1 + j * 9, o2 = hit(sx, sy, 10, 9, click ? { tip: "Pad " + (l + 1) + " " + name + tip, click }
        : { tip: "Pad " + (l + 1) + " " + name + tip, start: () => { trig = now; send("w_pad", t, 36 + l, 100); return 0; }, end: () => send("w_pad", t, 36 + l, 0) });
      const lit = on || (!click && sounding), pen = lit ? PAPER : k.heard ? fade(PAPER, o2 ? 1 : 0.55) : o2 ? INK : GREY;
      if (on) fillr(sx + 1, sy + 1, 8, 8, hue);         // off: a plain mark on the pad. On: a block of its own colour. Under the pointer: outlined
      else if (o2) fillr(sx + 1, sy + 1, 8, 8, k.heard ? tint(c, 0.45) : fade(INK, 0.3));      // a lighter tile of the pad's own colour, the mark dark on it (the owner, docs/M0-AUDIT.md 90)
      if (click) text(sx + 3, sy + 2, ch, pen);
      else for (let q = 0; q < 3; q++) rect(sx + 3 + q, sy + 2 + q, 1, 5 - 2 * q, sounding ? (me ? c : PAPER) : pen);      // play: a small triangle
    });
    if (carry && carry.pad === l && carrying) dith(x, y, PW - 1, PH - 1, "d25", PANEL);       // it is on its way somewhere
    if (aim) box(x - 1, y - 1, PW + 1, PH + 1, INK);
  }
}
function drawHollow(bx, by, t, pad, slot = pad) {       // the device of a pad, or of a layer, that holds nothing: how to give it something. slot: its place
  const lay = slot !== pad || laysOf(t, pad).length > 1;
  text(bx + 4, by + 6, lay ? "THIS LAYER HOLDS NOTHING." : "THIS PAD HOLDS NOTHING.", DIM);
  button(bx + 4, by + 22, 76, 12, "DRUM SYNTH", false, { tip: "Put a drum synth on " + slotWords(t, slot).toLowerCase(), click: () => { send("w_padsrc", t, slot, 1, pad % 8); say(slotWords(t, slot) + " HOLDS A DRUM SYNTH."); } });
}
const drawBar = () => inFace(SILKF, drawBarIn);          // the words on a device are Silkscreen's
function drawBarIn() {
  // Every device is made for one height, DEVH, and keeps it: a taller panel does not stretch them. A panel tall
  // enough for two of them or more wraps: a device that would pass the right edge starts the next row instead
  // (docs/M0-AUDIT.md 83). A panel lower than one device squeezes it, as before.
  const t = sel.t, T = tr(t), room = STRIPY - BARY - 14, h = Math.min(room, DEVH), rows = Math.max(1, Math.floor((room + 4) / (DEVH + 4))), name = names[t] || "", ox = OX, c = PAL[t];
  let y = BARY + 3, row = 0, widest = 0;
  clip = { x: 0, y: BARY, w: W, h: STRIPY - BARY };
  g.save(); g.beginPath(); g.rect(0, BARY, W, STRIPY - BARY); g.clip();
  // The rack's place is kept inside its range before anything is laid out from it, by last frame's width: a drag past
  // an end sets it past the end, and a picture drawn from that stood past the end for one frame, then sprang back on
  // the next frame that had no move in it (docs/M0-AUDIT.md 41). The same again below, for a rack that has just changed.
  if (barW) scrollX = Math.max(0, Math.min(Math.max(0, barW - W), scrollX));
  let x = 4 - scrollX;
  devRects = [];
  const add = (kind, slot, w) => { devRects.push({ kind, slot, x: ox + x, w, y, h }); x += 4 + w; };
  const fits = (w) => {                                 // before a device, or a run of them glued together, w wide: on to the next row if it would pass the edge and there is a row left
    if (row + 1 >= rows || x + scrollX <= 4 || x + scrollX + w <= W) return;
    widest = Math.max(widest, x + scrollX); row++; y += DEVH + 4; x = 4 - scrollX;
  };
  const sideW = () => (shut[fkey("sound")] ? 0 : SBW - 1 + (ui.side === "rnd" ? RNW - 1 : ui.side === "exp" ? EXW - 1 : ui.side === "mod" ? MDW - 1 : 0));
  // An instrument's extras (docs/M0-AUDIT.md 80): a bar of tabs glued to its right edge and, beyond it, whichever
  // is open. Where two of these boxes meet they share one straight line. last: nothing is glued on after them
  const side = (last) => {
    if (shut[fkey("sound")]) return;
    const inst = instOf(t, 2), open = ui.side === "rnd" || ui.side === "exp" || ui.side === "mod";
    x -= 5; sideBar(x, y, h, inst, open || !last ? 3 : 1); x += SBW - 1;
    if (ui.side === "rnd") { rndStrip(x, y, h, inst, last ? 1 : 3); x += RNW - 1; }
    else if (ui.side === "exp") { expStrip(x, y, h, inst, last ? 1 : 3); x += EXW - 1; }
    else if (ui.side === "mod") { modStrip(x, y, h, last ? 1 : 3); x += MDW - 1; }
    x += 5;
  };
  if (showMaster) {                                   // the project's returns and master
    ret.forEach((kind0, b) => {                       // return A and return B: each holds the delay, the reverb or the chorus, or any effect a chain can hold (docs/M0-AUDIT.md 110)
      const rd = retDev[b], kind = rd ? -1 : kind0, rk = rd ? CAT.byType.get(rd.type).kind : -1, AB = "AB"[b];
      const swap = () => [...FXNAME.slice(0, 3).map((nm, k2) => ({ label: nm, on: kind === k2, tip: !retDev[1 - b] && ret[1 - b] === k2 ? nm + " is what the other return holds" : "Return " + AB + " holds the " + nm.toLowerCase() + ", put in fresh",
          pick: () => { const taken = !retDev[1 - b] && ret[1 - b] === k2; send("w_return", b, k2); say(taken ? "THE OTHER RETURN HOLDS THE " + nm + ". ONE OF EACH." : "RETURN " + AB + " NOW HOLDS THE " + nm + "."); } })),
        ...effectKinds().map(([nm, k]) => ({ label: nm, on: rk === k, tip: "Return " + AB + " holds " + nm + ", put in fresh: what the tracks send there passes through it, and only what it makes of them is heard",
          pick: () => { if (rk === k) return; send("w_return", b, 16 + k); say("RETURN " + AB + " NOW HOLDS " + nm + "."); } }))];
      if (rd) {
        const ip = panelOf(rd, retPar[b]);
        x += 4 + device(x, y, ip.w, h, "ret" + b, "RETURN " + AB + "  " + ip.name, (bx, by) => ip.draw(bx, by, 16 + b, retPar[b]), { acc: [ACC.dev, ACC.mix][b], swap });
      } else x += 4 + device(x, y, [198, 198, 124][kind], h, "ret" + b, "RETURN " + AB + "  " + FXNAME[kind], [drawDelay, drawReverb, drawChorus][kind], { acc: [ACC.dev, ACC.mix][b], swap });
    });
    x += 4 + device(x, y, 186, h, "fx3", "MASTER", drawMaster, { acc: ACC.top });
  } else {
    const st = S.seq[t], power = (which, bit) => ({ on: !(T.off & bit), set: (on) => send("w_power", t, which, on ? 1 : 0) });
    const ed = T.type === 3 ? null : editorOf(t);
    if (T.type !== 4) {                               // the track's macros, at the chain's far left as a rack's are in Live: the track's, whichever device is chosen (7.4)
      fits(macWide());
      macBar(x, y, h, ui.mac ? 2 : 0); x += SBW - 1;
      if (ui.mac) { macStrip(x, y, h, 1); x += macW(nmacOf()) - 1; }
      x += 5;
    }
    if (T.type === 3) {                               // an audio track: no sequencer; LOOP plays the launched clip's sound
      const lp = panelOf(devAt(t, 2), par);
      fits(lp.w);
      add("sound", 0, device(x, y, lp.w, h, "sound", "LOOP  " + (sound[1] || "").slice(0, 20), (bx, by) => lp.draw(bx, by, 2, par), { power: power(1, 2),
        tools: (xr, ty) => hbtn(xr - 30, ty, 30, "LOAD", { tip: "Load a sound file into clip " + (sel.c + 1) + ". Or drop one on the page", click: () => picker.click() }) }));
    } else add("seq", 0, device(x, y, ed.w + 8, h, "seq", "SEQ  " + ed.name, (bx, by) => ed.draw(bx, by), { acc: ACC.clip, power: power(0, 1), help: ed.help,
      // which way the chosen clip's steps run: on the sequencer's head, as the Move has it on its Loop pads (docs/M0-AUDIT.md 96)
      tools: st === 2 ? null : (xr, ty) => { const dir = (clipOf(model, t, sel.c).dir | 0) % 4, w = tw(DIRN[dir]) + 6;
        hbtn(xr - w, ty, w, DIRN[dir], { tip: "Direction: " + clipName(t, sel.c) + " of " + name + " plays " + DIRWORD[dir] + ". Click to choose",
          click: () => openMenu(mouse.x, mouse.y + 8, "DIRECTION", DIRN.map((nm, k) => ({ label: nm, on: k === dir, tip: "Its steps play " + DIRWORD[k], pick: () => { send("w_set", t, 1, 11, k); say(clipName(t, sel.c) + " OF " + name + " PLAYS " + DIRWORD[k].toUpperCase() + "."); } }))) }); },
      swap: () => [...SEQ.map((nm, i) => ({ label: nm, on: st === i, pick: () => { setSeq(t, i); say(name + " IS PLAYED BY " + nm); } })).filter((it, i) => i !== 1 || T.type === 2),
        { label: "BAKE TO STEPS", tip: "What " + SEQ[st] + " plays of the chosen clip, written out as plain steps over a number of bars", pick: () => setTimeout(() => bakeMenu(Math.max(4, mouse.x - 40), mouse.y), 0) }] }));
    if (T.type !== 3) {                               // the MIDI effects, in the order a note passes them (docs/DEVICES-PLAN.md 1.1), and a place for one more
      const L = mfxOf(t);
      for (const d of L) {
        const i = d.at, y2 = CAT.byType.get(d.type), pn = y2 ? y2.panel : "", ip = panelOf(d, mfxp[i]), dvm = 18 + i, on = d.on !== 0 && d.on !== false;
        fits(ip.w);
        add("mfx", i, device(x, y, ip.w, h, "mfx" + i, ip.name, (bx, by) => ip.draw(bx, by, dvm, mfxp[i]), { acc: MIDIC, mslot: i, help: MFX_HELP[pn] || "",
          power: { on, set: (v) => { send("w_mfx", t, 3, i, v ? 1 : 0); say(ip.name + (v ? " IS ON." : " IS OFF: NOTES PASS IT AS THEY CAME.")); } },
          big: BIGS[pn] ? { open: bigKey === "mfx" + i, what: BIGS[pn].what, toggle: () => bigToggle("mfx" + i) } : null }));      // (no swap button: the pictures have none, and the narrow ones have no room. Its right-click lists the others)
      }
      if (L.length < 4) {                             // the dotted pink +: one more MIDI effect
        fits(18);
        const ax = x, ay = y, over = hit(x, y, 14, h, { tip: "A place for a MIDI effect, which changes the notes before " + (T.type === 4 ? "an instrument" : "the instrument") + " gets them. Click for the list, or drag one here from the browser",
          click: () => mfxAddMenu(t, ox + ax, ay + 14) });
        for (let i = 0; i < h; i += 4) { rect(x, y + i, 1, 2, over ? INK : MIDIC); rect(x + 13, y + i, 1, 2, over ? INK : MIDIC); }
        for (let i = 0; i < 14; i += 4) { rect(x + i, y, 2, 1, over ? INK : MIDIC); rect(x + i, y + h - 1, 2, 1, over ? INK : MIDIC); }
        text(x + 4, y + 4, "+", over ? INK : MIDIC);
        devRects.push({ kind: "madd", slot: L.length, x: ox + x, w: 14, y, h }); x += 18;
      }
    }
    if (T.type === 3) ;                               // (its one device is drawn already)
    else if (T.type === 4) {                          // no instrument yet (docs/M0-AUDIT.md 93): the place for one, and what can go there
      add("sound", 0, device(x, y, 112, h, "sound", "NO INSTRUMENT", (bx, by) => button(bx + 12, by + 30, 84, 14, "ADD DEVICE", false, { tip: "Give " + name + " an instrument: a Drum Rack, a sampler, a synth or the audio player",
        click: () => addDeviceMenu(t, mouse.x, mouse.y) }), { help: "This track has no instrument yet. ADD DEVICE lists what it can be given: a Drum Rack, a sampler, a synth, the audio player. Until then its notes play nothing here, though they can play another track or go out as MIDI, and other tracks' sound can pass through its effects. An instrument is taken out again from its right-click menu: DELETE." }));
    }
    else if (T.type === 0) {                          // a synth: its presets on the header; its swap lists the other synths
      const e = T.engine, tools = smpLike(T) ? (xr, ty) => { hbtn(xr - 30, ty, 30, "LOAD", { tip: "Load a sound file for this ELASTICAT to read. Or drop one on the page, or click a sound in the browser", click: () => { pickNew = false; picker.click(); } }); }
        : (NPRE[e] || 1) < 2 ? null : (xr, ty) => {       // an instrument with one sound has no presets to step through
        hbtn(xr - 12, ty, 12, ">", { tip: "Next sound of this instrument's own: " + PRESETS[e][(T.preset + 1) % NPRE[e]], click: () => send("w_engine", t, e, (T.preset + 1) % NPRE[e]) });
        hbtn(xr - 26, ty, 12, "<", { tip: "The sound before: " + PRESETS[e][(T.preset + NPRE[e] - 1) % NPRE[e]], click: () => send("w_engine", t, e, (T.preset + NPRE[e] - 1) % NPRE[e]) });
        hbtn(xr - 76, ty, 48, "PRESETS", { tip: "This instrument's sounds, shown in the browser: the " + NPRE[e] + " it comes with and your own for it. The one in use is chosen there; double-click another to load it", click: () => showPresets(t) });
      };
      const sp = panelOf(devAt(t, 2), par), stitle = (sound[0] || "") + "  " + (devName(t) || sound[1] || "");
      fits(Math.max(sp.w, tw(stitle) + (tools ? 146 : 68)) + sideW());
      const big = isZones(t) ? { open: bigKey === "src", what: BIGS.zones.what, toggle: () => bigToggle("src") } : isQuartet(t) ? { open: bigKey === "src", what: BIGS.quartet.what, toggle: () => bigToggle("src") } : isWaves(t) ? { open: bigKey === "src", what: BIGS.waves.what, toggle: () => bigToggle("src") } : isStrum(t) ? { open: bigKey === "src", what: BIGS.strum.what, toggle: () => bigToggle("src") } : isEvil(t) ? { open: bigKey === "src", what: BIGS.evil.what, toggle: () => bigToggle("src") } : smpLike(T) ? { open: elBig, what: "the sound drawn as wide as the page, with a key under each slice and the loop's keys",
        toggle: () => { bigKey = ""; if (elBig) elClose(); else elBig = true; say(elBig ? "LARGE VIEW: THE SOUND, ITS SLICES AND THE KEYS THAT PLAY THEM." : "LARGE VIEW CLOSED."); } } : null;
      add("sound", 0, device(x, y, Math.max(sp.w, tw(stitle) + (tools ? 146 : 68)), h, "sound", stitle, (bx, by) => sp.draw(bx, by, 2, par), { tools, big, power: power(1, 2), glue: shut[fkey("sound")] ? 0 : 2,
        help: isZones(t) ? "ZONES, a sampler built by hand from sounds. The map is the keys: each zone a block as wide as its keys and as tall as its velocity range, in its group's colour; a zone sounding is lit, the chosen one outlined. Drop sounds on the map (one lands on the key it is dropped on, several spread across from there, a name ending in a note's name or number goes to that key) or click them in the browser. Click a zone to choose it, right-click it for its root, ON RELEASE, its group, DUPLICATE and REMOVE; right-click the map to spread the zones evenly, one a key, or as velocity layers. EXPAND opens the large view, where a block's edges are dragged and each group's TRIGGER is chosen: STACK, VELOCITY, ROUND ROBIN, RANDOM or CYCLE."
          : isEvil(t) ? "EVIL GENIUS, a whole SID chip a voice: its three oscillators, its three envelopes and its filter. The wave and filter buttons are the chip's bits: light two and the chip combines them as the real one does. PAL is the brain's three modulators, which move once a frame (50 times a second, or 100 or 200 by CLOCK) as a C64 tune's player does: a chord plays its notes one a frame on one voice, and every voice has its own. The stairs are the chosen modulator's next frames, the one playing bright: drag across for SPEED, up and down for DEPTH (RANGE for a chord on a pitch). SHAPE and CHORD each open a list. OWN, last in SHAPE, is a shape you draw on the stairs, a column a step; the line at its foot is its LENGTH and the flag where it loops from. The first time it is chosen, what was sounding is copied in to bend. Drag an oscillator's picture across for WIDTH and up and down for COARSE; the filter's across for FREQ and up and down for RES. Its sounds are EvilGenius's own, all but its words. Choose a step for locks: any value but CLOCK, MODE and UNISON can be locked on it"
          : isStrum(t) ? "STRUM, six plucked strings on one neck, a body and a small amp. The strings are drawn as they move: click one to pluck it, drag across them to strum (harder the faster), MUTE ALL held stops them, STRUM ALL strums the chord. A note from the keys goes to the string nearest the HAND, or to STRING. CHORD frets the strings: a root, then its colour; OPEN leaves them open. The shape is found where the hand is, as a guitarist finds it; the large view shows the neck, where a click puts a finger and the shape is kept for that chord, tuning and capo. TUNING, CAPO, the string's DECAY, DAMP and STIFF, where it is picked and how hard, SYMPATHY (the others ringing along), the BODY and its SIZE, the AMP and its DRIVE"
          : isWaves(t) ? "WAVES, two wavetable oscillators, a sub, two filters, three envelopes, two LFOs and a matrix of eight rows. Each oscillator's table is drawn from the side, its frames one behind another, the one it reads now bright (white while a note sounds): drag up and down on it for POSITION, across for the AMOUNT of its WARP (BEND, MIRROR, SYNC, FOLD, PWM, or FM from the other oscillator). Its name over it: the arrows step through the tables, a click opens the large view with all of them. A sound file dropped on an oscillator goes into one of the track's sixteen sounds and becomes its table, cut into frames of 2048 samples or into 64 cycles at its pitch, as TABLE CUT says (on the PLAY tab). The tabs at the middle show the filters, the envelopes (ENV 1 is the level's), the LFOs, the matrix (click a source or a target to choose it, drag the depth) and the sub and PLAY. It plays six notes at once. UNISON costs most: at most 16 readers sound, so with many notes held each one's UNISON comes down"
          : isQuartet(t) ? "QUARTET, four oscillators that can play one note (MONO), two (DUO) or four (PARA), through one mixer, two filters, two envelopes and a delay. At the front: each oscillator's wave (click for the next) and octave, FINE and SYNC on 2, 3 and 4; the mixer; the filters' two curves, dragged across for the cutoff and up and down for the resonance, SPACING the distance between them; the two envelopes with their handles; LFO 1; the delay; PATCH lists the cables in use, each dragged up or down for its depth. FLIP turns it over: its patch side, a section for each module with its points. Drag from an output (a filled name) to an input to make a cable, and drag a cable's end off its input to pull it out; drag the middle of a cable up or down for its depth. A cable into a sound's input takes the place of what was joined there; into a control it adds to the knob. EXPAND opens the patch side large, with what is joined inside dotted."
          : isJune(t) ? "JUNE, a six-voice synth: one oscillator a voice with a saw and a pulse that can sound together, a square an octave down, noise, one low-pass filter that sings by itself at the top of RES, one envelope, one LFO and the two-button chorus. The wave at the left is the sound being made; PULSE and SAW turn each on or off, and PWM BY says what moves the pulse's width (at MAN, PWM is the width itself). The filter's curve is dragged across for FREQ and up and down for RES; the envelope's handles for A, D, S and R. VCA GATE plays at full while a key is down, whatever the envelope does. Chorus I and II can be on together. ASSIGN: POLY 1 lets every note ring out, POLY 2 cuts the releases short at the next key, UNISON puts all six voices on the last key. The pitch wheel bends by BEND (and the filter by BEND VCF); the mod wheel, or a pad's pressure on the Move, brings the LFO onto the pitch by MOD LFO. PRESETS on its header shows its sounds."
          : isTone(t) ? "FM TONE, a four-operator FM voice. At the left its algorithm, drawn as the Digitone draws it: the boxes are the operators, one that shapes another stands above it with a line down into it, and the filled ones are heard, at X or at Y. Under the picture: ALGO chooses among the eight, dragged up or down; RATIO C and RATIO A; RATIO B, one value for B1 and B2 together; and MIX, between X and Y. A box is dragged for its ratio too. Beside it the wave: the sound while it plays, and at rest a likeness made from these values and the filter. The words in the middle choose which group of its values the right side shows: each group has its picture, and its handles are dragged. PRESETS on its header shows its sounds in the browser; FIZZ's own sound files are taken in with TAKE IN PRESETS."
          : smpLike(T) ? "ELASTICAT reads a sound and bends it. The picture is the sound: the box is its range, the lit part inside is the loop, and what plays now is lit most. Drag either edge of the lit part for the loop's ends, and a flag in a corner of the box for the range's. Drag the picture up or turn the wheel to look closer; double-click for the whole of it. Under it are its sixteen sounds: click one to read it, and a sound loaded then goes there. With a step chosen below, the click locks that step to that sound. BROWSE shows the sound's file in the browser. STEPS is how many steps the range lasts: at 16 the range plays once a bar, with the warps that keep time. RATE, beside MODE FADE, speeds that up or slows it down: at 1.00 it is exact. MACHINE is what a note does. LOOP: the sound runs with the transport once a note has opened it. TRIG: a note plays the stretch at the note's pitch. On both, the keys from C2 up are the loop keys, one for each DIVISION of the range: held, the loop is that division, and two held everything between them; a key above them plays the whole loop. SLICE and S.POLY: each note is a slice, C2 the first. On this device the computer's A key is C2 (Z and X move the keys an octave). EXPAND at the device's head opens the large view, where the picture itself is the keys. WARP is how the sound is read: the right side shows the chosen warp's own values. The words in the middle choose the other groups: how it plays, the filter, the amp, the LFOs and what moves what. Load a sound with LOAD, by dropping a file, or from the browser." : "",
        swap: () => instSwap(t) }));
      side(true);
    } else {                                          // a sampler, or a kit's chosen pad: a sample or a drum synth
      // A kit shows what the chosen pad's chosen layer holds (docs/M0-AUDIT.md 82): slot is its place, the pad's own for its first layer
      const isKit = T.type === 2, pad = isKit ? curPad() : 0, LS = isKit ? laysOf(t, pad) : [], li = isKit ? curLay() : 0, slot = isKit ? curSlot(t) : 0, ld = LS[li], layered = isKit && (!!ui.lay || LS.length > 1);
      const k = isKit ? { src: ld && ld.type === 22 ? 1 : 0, empty: !layFull(ld), name: layFull(ld) ? soundName(CAT, ld.path) : "" } : { src: 0, name: sound[1] || "" };
      const drum = isKit && k.src === 1, di = Math.max(0, DRUMS.indexOf(k.name));
      const tools = (xr, ty) => {
        if (drum) {
          hbtn(xr - 12, ty, 12, ">", { tip: "Next drum sound", click: () => send("w_padsrc", t, slot, 1, (di + 1) % 8) });
          hbtn(xr - 26, ty, 12, "<", { tip: "Previous drum sound", click: () => send("w_padsrc", t, slot, 1, (di + 7) % 8) });
        } else hbtn(xr - 30, ty, 30, "LOAD", { tip: "Load a sound file into this " + (layered ? "layer" : isKit ? "pad" : "sampler") + ". Or drop one on the page", click: () => { pickNew = false; picker.click(); } });
      };
      const hollow = isKit && !!k.empty, title = (layered ? "LAYER " + (li + 1) + "  " : isKit ? "PAD " + (pad + 1) + "  " : "SAMPLER  ") + (hollow ? "EMPTY" : k.name.slice(0, 12));
      // The rack and what its chosen pad holds are one thing, drawn glued as Live draws them: the sides that meet are
      // square and share one line, the outer corners round (docs/M0-AUDIT.md 50).
      const pp = hollow ? { w: 178, draw: (bx, by) => drawHollow(bx, by, t, pad, slot) } : panelOf(devAt(t, 2), par);
      if (isKit) { const md = layModeOf(t, pad);     // the rack and all that is glued to it, as wide as they will be drawn
        fits(194 + (ui.lay && !shut[fkey("rack")] ? LYW + (!hollow && (md === 1 || md === 3 || md === 4) ? LYOWN : 0) - 1 : 0) + pp.w + (hollow ? 0 : sideW() + 4 * GW + 8)); }
      else fits(pp.w + sideW());
      if (isKit) add("sound", 0, device(x, y, 194, h, "rack", (kitHearing(t) ? "PREVIEW" : "DRUM RACK") + (devName(t) ? "  " + devName(t) : ""), (bx, by) => drawRack(bx, by, t, pad, ox), { power: power(1, 2), glue: 2,
        preview: kitHearing(t) ? "Kit " + kitTry.name + " is only being heard. A double-click on it in the browser, Enter, a drag or a value changed here keeps it; Escape, or a click on it again, gives back the pads the track had" : "",
        tools: (xr, ty) => { const on = !!ui.padHear, ov = hit(xr - 12, ty, 12, 10, { tip: on ? "Pad Preview is on: a pad pressed here is heard as it is chosen. Click to switch it off" : "Pad Preview is off: a pad pressed here is chosen and not heard; its triangle plays it. Click to hear pads as they are pressed",
          click: () => { ui.padHear = !on; keep(); say(on ? "PAD PREVIEW OFF: A PAD PRESSED IS CHOSEN, NOT HEARD." : "PAD PREVIEW ON: A PAD PRESSED IS HEARD."); } });
          if (on) fillr(xr - 11, ty, 10, 10, PAL[t]); else if (ov) fillr(xr - 11, ty, 10, 10, GREY);
          const pc = on ? PAPER : ov ? INK : DIM; rect(xr - 9, ty + 4, 2, 3, pc); rect(xr - 7, ty + 3, 1, 5, pc); rect(xr - 6, ty + 2, 1, 7, pc); rect(xr - 4, ty + 4, 1, 3, pc); if (on) rect(xr - 3, ty + 3, 1, 5, pc); },      // a small loudspeaker
        help: "A kit's pads, in two banks of sixteen; the tiles at the left show each bank and which of its pads hold a sound. Press a pad to choose it (and, with Pad Preview on at the rack's head, to hear it); the triangle on a pad plays it: what it holds is shown beside the rack. Drag a pad onto another to move it there (the two change places if that one holds a sound); hold it over the other bank's tile to reach that bank. Hold Alt while dragging to copy it. Delete empties the chosen pad. A sound dragged from the browser onto a pad lands on that pad" }) - 5);
      if (isKit && ui.lay && !shut[fkey("rack")]) x += layStrip(x, y, h, 3, t, pad) - 1;     // the chosen pad's layers, between the pads and the chosen layer's device
      else layRects = [];
      add("sound", 0, device(x, y, pp.w, h, "sound", title, (bx, by) => pp.draw(bx, by, 2, par), { tools, power: isKit ? null : power(1, 2), glue: isKit ? (hollow ? 1 : 3) : hollow || shut[fkey("sound")] ? 0 : 2, help: hollow ? (layered ? "A layer that holds nothing. Drop a sound on it from the browser, press LOAD for a sound file, or put a drum synth on it" : "An empty pad. Drop a sound on it from the browser, carry another pad to it, press LOAD for a sound file, or put a drum synth on it")
        : pp.draw === PANELS.sampler.draw ? "A sampler. The picture is its sound: the lit part plays, from its start to its end, and each end is dragged where it stands, or its number under the picture is dragged up and down. Drag the picture up to look closer, down to draw back, sideways to move along; double-click for the whole. 1-SHOT plays the sound out, with a fade in and a fade out; CLASSIC sounds while the note is held, with an envelope, and can LOOP between two places of its own. SNAP plays each of those places from the nearest point where the sound crosses nothing. The filter is off until a kind is chosen, and its knobs are grey till then. CONTROLS, beside SAMPLE, shows the filter's shape, an LFO, which moves the level, the pitch, the pan or the filter once one of its amounts is turned up, and a pitch envelope; their numbers are dragged up and down. FX at the right is the sampler's own effect: click its name to choose one of nine, and its two knobs are named for the kind. Choose a step for locks, and the start, the end, the loop's ends, the fades and the kind of effect can each be locked on it" : pp.draw === PANELS.tone.draw ? "FM TONE, FIZZ's four-operator FM voice. At the left is its algorithm: four operators, C, A, B1 and B2. A line runs from an operator that shapes to the one it shapes; the filled ones are heard; the small loop marks the one that feeds itself. Drag a box up or down for that operator's ratio, and click a number under them for another algorithm. The words beside it choose which of its values are shown: the two operator envelopes, the filter, the level, three LFOs, eight ways for a source to move a value, and its voices with each operator's offset. A picture is dragged where it has a small square; a number is dragged up and down. Its sounds are FIZZ's sixteen and ninety-three more from a FIZZ library, drums among them: on the arrows in its header, and under FM TONE in the browser; a sound file of FIZZ's (.fizzsnd) or a FIZZ library (.fizzlib) is taken in by FILE > TAKE IN PRESETS AND KITS, or dropped on the page. Choose a step for locks: any value but those of VOICE can be locked on it" : "",
        swap: !isKit ? () => instSwap(t) : () => [{ label: "DRUM SAMPLER", on: !drum, tip: "A sample on this " + (layered ? "layer" : "pad"), pick: () => send("w_padsrc", t, slot, 0, pad % 8) },
          { label: "DRUM SYNTH", on: drum, tip: "A drum synth on this " + (layered ? "layer" : "pad") + ": its pitch is its own, whatever the pad", pick: () => send("w_padsrc", t, slot, 1, pad % 8) }] }));
      if (!hollow) side(!isKit);                      // what the instrument comes with: the randomizer, the expression mapper
      if (isKit && !hollow) {                         // the pad's own routing, whatever it holds
        x -= 5;                                       // (glued to the pad's device, as that is to the rack)
        const rp = panelOf(devAt(t, 12), stripPar);
        add("sound", 0, device(x, y, rp.w, h, "strip", "PAD " + (pad + 1) + "  ROUTING", (bx, by) => rp.draw(bx, by, 12, stripPar), { acc: ACC.mix, glue: 1 }));
      }
    }
    const n = T.ins.filter((k) => k).length;          // the effects, in the order the sound passes them
    for (let i = 0; i < n; i++) {
      const kind = T.ins[i], m = ins[i] || new Map(), dv = i < 2 ? 4 + i : 8 + i;
      const ip = panelOf(devAt(t, dv), m);
      fits(ip.w);
      add("ins", i, device(x, y, ip.w, h, "ins" + i, ip.name, (bx, by) => ip.draw(bx, by, dv, m), { acc: i % 2 ? ACC.mix : ACC.fx, slot: i, power: power(2 + i, 4 << i),
        swap: () => [...effectKinds().map(([nm, k]) => ({ label: nm, on: kind === k, pick: () => send("w_insert", t, i, k) })), { label: "NOTHING: TAKE IT OUT", pick: () => { send("w_insert", t, i, 0); seldev = ""; } }] }));
    }
    if (n < 4) {                                      // room for another: drop an effect here, or click for the list
      fits(30);
      const ax = x, ay = y, over = hit(x, y, 30, h, { tip: "An empty place for an effect. Drag one here from the browser, or click for the list",
        click: () => openMenu(ox + ax, ay + 14, "ADD AN EFFECT", effectKinds().map(([nm, k]) => ({ label: nm, pick: () => { send("w_insadd", t, -1, k); say("ADDED " + nm + " TO " + name); } }))) });
      for (let i = 0; i < h; i += 4) { rect(x, y + i, 1, 2, over ? c : GREY); rect(x + 29, y + i, 1, 2, over ? c : GREY); }
      for (let i = 0; i < 30; i += 4) { rect(x + i, y, 2, 1, over ? c : GREY); rect(x + i, y + h - 1, 2, 1, over ? c : GREY); }
      text(x + 12, y + 4, "+", over ? c : INK);
      [..."FX"].forEach((ch, i) => text(x + 12, y + 18 + i * 9, ch, over ? c : DIM));
      devRects.push({ kind: "add", slot: n, x: ox + x, w: 30, y, h }); x += 34;
    }
    fits(4 * GW + 8);
    add("mix", 0, device(x, y, 4 * GW + 8, h, "mix", "MIX", (bx, by) => { [...mix.values()].forEach((p, i) => knobCell(3, p, bx + i * GW, by, sendName(p.label), GW)); }, { acc: ACC.mix }));
    if (carry && drag && drag.moved && carry.mmove != null) {      // where the carried MIDI effect would land
      const at = mfxAt(), next = devRects.find((d) => (d.kind === "mfx" && d.slot >= at) || d.kind === "madd" || d.kind === "sound");
      if (at >= 0 && next) rect(next.x - ox - 3, next.y, 2, next.h, MIDIC);
    }
    if (carry && drag && drag.moved && (carry.move != null || carry.kind === "effect")) {      // where the carried effect would land
      const at = insertAt(), next = devRects.find((d) => (d.kind === "ins" && d.slot >= at) || d.kind === "add" || d.kind === "mix");
      if (at >= 0 && next) rect(next.x - ox - 3, next.y, 2, next.h, c);
    }
  }
  g.restore(); clip = null;
  barW = Math.max(widest, x + scrollX);
  const sy = STRIPY - 9, max = Math.max(0, barW - W);
  scrollX = Math.max(0, Math.min(max, scrollX));
  rect(0, sy - 1, W, 1, LINE);
  dith(0, sy, W, 8, "d25");
  if (max > 0) {
    const tw2 = Math.round(W * W / barW), tx = Math.round(scrollX / max * (W - tw2));
    fillr(tx, sy + 1, tw2, 6, GREY);
    hit(0, sy, W, 8, { tip: "Scroll the devices. Or turn the wheel, or drag with the middle button", start: () => scrollX, drag: (d, v0) => { scrollX = v0 + d.dx * barW / W; } });
  }
  hits.push({ x: OX, y: BARY, w: W, h: STRIPY - BARY, wheel: (dx, dy) => { scrollX += Math.abs(dx) > Math.abs(dy) ? dx : dy; }, pan: { start: () => scrollX, drag: (d, v0) => { scrollX = v0 - d.dx; } } });
}
// ---------------------------------------------------------------- routes: where each track's sound and notes go
// A grid, a row a track. On the left, where its sound goes: the master, or into another track before that track's
// effects; one place, so a click moves it. On the right, which other track's instrument its notes play as well.
// The engine checks every change (core/model.c, m_route_why) and refuses, in words, one that would make a loop.
// The routes (docs/M0-AUDIT.md 17, 31). A row a track. Where its sound goes and which tracks its notes also play,
// as before; then the three ends outside the engine: its notes out as MIDI, which keys from outside it plays, and
// whether it hears the sound coming in.
const MIDI_IN_WORD = (mi) => mi === 17 ? "ALL" : mi ? "CH " + mi : "CHOSEN";
function routeOutMenu(t, x, y) {                         // a track's notes out as MIDI: not, or on a channel
  const name = trackName(t), mo = model.tracks[t].mo | 0;
  openMenu(x, y, name + "'S NOTES GO OUT", [{ label: "NOT AS MIDI", on: !mo, tip: name + "'s notes stay inside Feverdream", pick: () => { send("w_route", t * 4 + 1, 35, 0); say(name + "'S NOTES NO LONGER GO OUT AS MIDI."); } },
    ...Array.from({ length: 16 }, (_, i) => ({ label: "MIDI CHANNEL " + (i + 1), on: mo === i + 1, tip: name + "'s notes also go out as MIDI on channel " + (i + 1) + ", whether or not its own instrument is on", pick: () => {
      send("w_route", t * 4 + 1, 35, 1, i + 1);
      if (engine) return say(name + "'S NOTES NOW GO OUT OF " + engineName() + "'S MIDI PORT ON CHANNEL " + (i + 1) + ".");
      const told = () => say(name + "'S NOTES NOW GO OUT ON CHANNEL " + (i + 1) + (midiOuts() ? ", TO " + midiOuts() + " MIDI OUTPUT" + (midiOuts() > 1 ? "S." : ".") : ". THIS BROWSER SHOWS NO MIDI OUTPUT YET: PLUG ONE IN."));
      if (midi) told(); else midiOn().then(told);      // the browser asks once whether the page may use MIDI
    } }))]);
}
const notesFrom = (t) => (model ? model.tracks.map((k, i) => (i !== t && (evsOf(k) >> t) & 1 && k.type !== 3 && k.type !== 4 ? i : -1)).filter((i) => i >= 0) : []);      // the tracks whose notes also play this one
function routeKeysMenu(t, x, y) {                        // which notes a track plays: the keys from outside, and other tracks' (docs/M0-AUDIT.md 127)
  const name = trackName(t), mi = model.tracks[t].mi | 0, from = notesFrom(t);
  openMenu(x, y, "MIDI FROM", [
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((i) => i !== t && tr(i).type !== 4 && tr(i).type !== 3).map((i) => {
      const on = from.includes(i), far = trackName(i);
      return { label: (i + 1) + " " + far, on, tip: on ? far + "'s notes also play " + name + ". Click to stop that" : "Let " + far + "'s clips and pads play " + name + " as well as its own instrument, and wherever else they go",
        pick: () => { send("w_route", i * 4 + 1, t * 4, on ? 0 : 2); say(on ? far + "'S NOTES NO LONGER PLAY " + name + "." : far + "'S NOTES NOW ALSO PLAY " + name + "."); } };
    }),{ label: "WHILE IT IS THE CHOSEN TRACK", on: !mi, tip: "A MIDI keyboard plays " + name + " while it is the chosen track, as every track does unless told otherwise", pick: () => { send("w_route", 36, t * 4, 0); say(name + " PLAYS OUTSIDE KEYS ONLY WHILE IT IS CHOSEN."); } },
    { label: "ALWAYS, EVERY CHANNEL", on: mi === 17, tip: name + " plays every note that comes in, chosen or not", pick: () => { send("w_route", 36, t * 4, 1, 0); say(name + " NOW PLAYS EVERY NOTE THAT COMES IN."); if (!midi && !engine) midiOn(); } },
    ...Array.from({ length: 16 }, (_, i) => ({ label: "ALWAYS, CHANNEL " + (i + 1), on: mi === i + 1, tip: name + " plays the notes that come in on MIDI channel " + (i + 1) + ", chosen or not", pick: () => { send("w_route", 36, t * 4, 1, i + 1); say(name + " NOW PLAYS THE NOTES THAT COME IN ON CHANNEL " + (i + 1) + "."); if (!midi && !engine) midiOn(); } }))]);
}
// The In/Out section of a track (docs/M0-AUDIT.md 126), laid out as Live's: where its input comes from, whether that
// is heard, and where its sound goes. An instrument's shows its notes' two ends instead of the first two
function audioFromMenu(t, x, y) {
  const name = trackName(t), a = afOf(t);
  const pick = (v, words) => async () => {
    if (v <= 2 && !engine && monOf(t) === 1 && !(await micOpen())) return;
    send("w_audiofrom", t, v, -1);
    say(name + (tr(t).type === 3 ? " NOW RECORDS " : " NOW TAKES IN ") + words + (monOf(t) === 0 && v !== 3 ? ". IT IS NOT HEARD THROUGH " + name + ": MONITOR IS OFF." : "."));
  };
  openMenu(x, y, "AUDIO FROM", [
    { label: "EXT. IN", on: a === 0, tip: "The sound coming in from outside, both sides as one: a microphone or a line", pick: pick(0, "THE INPUT") },
    { label: "EXT. IN LEFT", on: a === 1, tip: "The input's left side alone: a guitar or a microphone plugged into one side", pick: pick(1, "THE INPUT'S LEFT SIDE") },
    { label: "EXT. IN RIGHT", on: a === 2, tip: "The input's right side alone", pick: pick(2, "THE INPUT'S RIGHT SIDE") },
    { label: "RESAMPLING", on: a === 3, tip: "What Feverdream itself plays, every track together, before the master's level. It is recorded and never heard through the track", pick: pick(3, "THE MIX") },
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((i) => i !== t && tr(i).type !== 4).map((i) => ({ label: (i + 1) + " " + trackName(i), on: a === 4 + i,
      tip: trackName(i) + " as it leaves its fader. It goes on playing where it does; " + name + " takes a copy", pick: pick(4 + i, trackName(i)) })),
    { label: "NO INPUT", on: a === AF_NONE, tip: name + " has no input of its own. A track sent into it with Audio To is still heard through it" + (tr(t).type === 3 ? ", and recorded" : ""), pick: () => { send("w_audiofrom", t, AF_NONE, -1); say(name + " HAS NO INPUT OF ITS OWN NOW."); } }]);
}
function monitorSet(t, m) {
  const name = trackName(t), ext = afOf(t) <= 2;
  const go = async () => {
    if (m && ext && !engine && !(await micOpen())) return;
    send("w_audiofrom", t, -1, m);
    const j = S.state[8] | 0, howl = m && ext && engine && (j & 32) > 0 && ((j & 128) > 0 || !(j & 64));
    say(name + ": MONITOR " + MON_WORD[m] + (m === 0 ? ". ITS INPUT IS NOT HEARD THROUGH IT, AND IS STILL RECORDED." : m === 1 ? ". ITS INPUT IS ALWAYS HEARD THROUGH IT." : ". ITS INPUT IS HEARD WHILE IT RECORDS.")
      + (howl ? " " + engineName() + " IS ON ITS OWN SPEAKER BESIDE ITS MICROPHONE: IT WILL HOWL UNLESS ITS VOLUME IS LOW." : m && ext ? " USE HEADPHONES: A SPEAKER NEAR A MICROPHONE HOWLS." : ""));
  };
  go();
}
function audioToMenu(t, x, y) {
  const name = trackName(t), k = model.tracks[t], outs = outsOf(k), mst = toMaster(k);
  openMenu(x, y, "AUDIO TO", [                          // each a place of its own: as many as wanted, the master among them (docs/M0-AUDIT.md 136)
    { label: "MASTER", on: mst, tip: mst ? name + "'s sound goes to the master" + (outs ? ". Click to take it away, so it is heard only through the tracks it goes into" : "") : "Send " + name + "'s sound to the master as well",
      pick: () => routeSound(t, -1, mst) },
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((i) => i !== t && tr(i).type !== 4).map((i) => ({ label: (i + 1) + " " + trackName(i), on: ((outs >> i) & 1) > 0,
      tip: (outs >> i) & 1 ? name + "'s sound goes into " + trackName(i) + ". Click to stop that" : "Send " + name + "'s sound into " + trackName(i) + " as well, before its effects: heard through it, and recorded by it if it is an audio track",
      pick: () => routeSound(t, i, ((outs >> i) & 1) > 0) }))]);
}
function routeSound(t, d, on) {                         // one place a track's sound goes, made or taken away: d -1 the master
  const name = trackName(t), k = model.tracks[t], far = d >= 0 ? trackName(d) : "";
  if (d < 0 && on && !outsOf(k)) { say(name + "'S SOUND GOES NOWHERE ELSE: SEND IT INTO A TRACK FIRST, THEN TAKE THE MASTER AWAY."); return; }
  send("w_route", t * 4 + 3, d >= 0 ? d * 4 + 2 : 32, on ? 0 : 2);     // (a loop is refused by the engine, in words)
  const outs = outsOf(k) & ~(d >= 0 && on ? 1 << d : 0), left = bitsOf(outs).map((i) => trackName(i));
  say(d < 0 ? (on ? name + " NO LONGER GOES TO THE MASTER: IT IS HEARD THROUGH " + left.join(" AND ") + "." : name + " GOES TO THE MASTER AS WELL.")
    : on ? name + " NO LONGER GOES INTO " + far + (outs || !toMaster(k) ? "." : ": IT GOES TO THE MASTER.") : name + " ALSO GOES INTO " + far + (tr(d).type === 3 ? ", WHICH RECORDS IT." : "."));
}
function drawIO(t, x, y0) {
  const T = tr(t), k = model && model.tracks[t], c = PAL[t], name = trackName(t), audio = T.type === 3, w = CW - 5, mx = Math.min(x, W - 130) + OX;
  rect(x, y0, CW, 1, LINE);
  if (!k || T.type === 4) return;
  const cell = (i, label, value, lit, tip, click) => {
    const yy = y0 + 4 + i * 22;
    text(x + 3, yy, fitw(label, w), DIM);
    const ov = hit(x + 2, yy + 8, w, 11, { tip: tip + ". Click to choose", click: () => click(mx, yy + 20) });
    fillr(x + 2, yy + 8, w, 11, ov ? GREY : OFF);
    ntext(x + 5, yy + 10, value, lit ? c : INK, w - 12);
    rect(x + w - 6, yy + 12, 5, 1, ov ? INK : DIM); rect(x + w - 5, yy + 13, 3, 1, ov ? INK : DIM); rect(x + w - 4, yy + 14, 1, 1, ov ? INK : DIM);     // a list opens
  };
  // five rows, each at the same height on every track: an audio track has no notes, so its first and last are bare
  const outs = bitsOf(outsOf(k)), mst = toMaster(k), sent = sentTo(t), a = afOf(t), m = monOf(t), mi = k.mi | 0, mo = k.mo | 0, from = notesFrom(t);
  if (!audio)
    cell(0, "MIDI FROM", from.length ? from.map((i) => i + 1).join("+") + " " + (from.length === 1 ? trackName(from[0]) : "") : mi === 17 ? "ALL CH" : mi ? "CH " + mi : "ALL INS", mi > 0 || from.length > 0,
      name + " plays the keys from outside " + (mi === 17 ? "always, on every channel" : mi ? "always, on channel " + mi : "while it is the chosen track") + (from.length ? ", and the notes of " + from.map((i) => trackName(i)).join(" and ") : ""), (px, py) => routeKeysMenu(t, px, py));
  cell(1, "AUDIO FROM", afWord(t), a > 0 && a !== AF_NONE, audio ? name + " takes its input from " + recWords(t).toLowerCase() + (sent.length ? " (" + sent.map((i) => trackName(i)).join(" and ") + " sent into it)" : "") + ": that is what it records"
    : name + " can take in " + (a === AF_NONE ? "nothing of its own" : a >= 4 ? trackName(a - 4) : AF_SAY[Math.min(a, 3)].toLowerCase()) + ", heard through its effects when Monitor is IN", (px, py) => audioFromMenu(t, px, py));
  {
    const yy = y0 + 4 + 2 * 22, bw = Math.floor((w - 4) / 3);
    text(x + 3, yy, "MONITOR", DIM);
    [[1, "IN", "always heard through " + name], [2, "AUTO", audio ? "heard through " + name + " while it records" : "heard through " + name + " while an audio track records it"], [0, "OFF", "not heard through " + name + (audio ? ", and still recorded" : "")]]
      .filter(([v]) => audio || v !== 2).forEach(([v, label, tip], i, all) => {
        const bw2 = all.length === 3 ? bw : Math.floor((w - 2) / 2);
        button(x + 2 + i * (bw2 + 2), yy + 8, bw2, 11, label, m === v || (!audio && v === 0 && m === 2), { tip: "Monitor " + label + ": its input is " + tip + (a === 3 ? ". The mix is never heard through a track" : a === AF_NONE ? ". It has no input now" : ""), click: () => monitorSet(t, v) }, c);
      });
  }
  cell(3, "AUDIO TO", !outs.length ? "MASTER" : outs.length === 1 && !mst ? outs[0] + 1 + " " + trackName(outs[0]) : (mst ? ["M"] : []).concat(outs.map((i) => i + 1)).join("+"), outs.length > 0,
    name + "'s sound goes to " + (mst ? ["the master"] : []).concat(outs.map((i) => trackName(i))).join(" and "), (px, py) => audioToMenu(t, px, py));
  if (!audio)
    cell(4, "MIDI TO", mo ? "CH " + mo : "NONE", mo > 0, name + "'s notes " + (mo ? "also go out as MIDI on channel " + mo : "stay inside Feverdream"), (px, py) => routeOutMenu(t, px, py));
}
// the input stays open while a track hears it; with nothing hearing it and nothing recording it, it is let go
function inputWatch() {
  if (engine || !model) return;
  const hears = model.tracks.some((k) => k.ain);
  if (!hears && mic && recState() === 0) micClose();
}
function drawRoutes() {
  const y0 = TABY + TABH + 5, rh = Math.max(11, Math.min(16, Math.floor((H - STAT - y0 - 34) / 8))), wide = 44, fw = 62, mw = 38, cw = Math.max(14, Math.min(28, Math.floor((W - 96 - 44 - 2 * (wide + 2) - fw - mw - 4) / 17)));
  const lx = 92, nx = lx + 9 * cw + 12, ox2 = nx + 8 * cw + 2, kx = ox2 + wide + 12, ix = kx + wide + 12, mx2 = ix + fw + 2, ty = (rh - 9) >> 1, port = (t, k2) => t * 4 + k2;
  text(lx, y0, "ITS SOUND GOES TO", DIM); text(nx, y0, "ITS NOTES ALSO PLAY", DIM); text(kx, y0, "OUTSIDE", DIM);
  for (let d = 0; d <= 8; d++) text(lx + d * cw + (d ? ((cw - 8) >> 1) : 1), y0 + 10, d ? d : cw >= 22 ? "MST" : "M", d ? PAL[d - 1] : INK);
  for (let d = 1; d <= 8; d++) text(nx + (d - 1) * cw + ((cw - 8) >> 1), y0 + 10, d, PAL[d - 1]);
  text(ox2 + 2, y0 + 10, "MIDI OUT", INK); text(kx + 2, y0 + 10, "KEYS", INK); text(ix, y0, "ITS INPUT", DIM); text(ix + 2, y0 + 10, "AUDIO FROM", INK); text(mx2 + 2, y0 + 10, "MON", INK);
  const cell = (cx, y, w, label, lit, c, o) => {
    const over = hit(cx, y, w - 2, rh - 2, o);
    fillr(cx, y, w - 2, rh - 2, lit ? c : over ? GREY : OFF);
    if (over) box(cx, y, w - 2, rh - 2, INK);
    if (label) text(cx + 3, y + ty, fitw(label, w - 6), lit ? PAPER : over ? INK : DIM);
  };
  for (let t = 0; t < 8; t++) {
    const y = y0 + 21 + t * rh, k = model.tracks[t], name = names[t] || "TRACK " + (t + 1), c = PAL[t], outs = outsOf(k), mst = toMaster(k), evs = evsOf(k), audio = k.type === 3, mo = k.mo | 0, mi = k.mi | 0;
    ntext(4, y + ty, (t + 1) + " " + name.slice(0, 11), t === sel.t ? INK : c);
    for (let d = 0; d <= 8; d++) {
      const cx = lx + d * cw, me = d ? ((outs >> (d - 1)) & 1) > 0 : mst, far = d ? names[d - 1] || "TRACK " + d : "";
      if (d === t + 1) { fillr(cx, y, cw - 2, rh - 2, WELL); continue; }      // a track cannot feed itself
      // each cell a place of its own: the master and any of the others at once (docs/M0-AUDIT.md 136)
      cell(cx, y, cw, "", me, c, { tip: me ? (d ? name + "'s sound goes into " + far + ", before " + far + "'s effects. Click to stop that" : name + "'s sound goes to the master" + (outs ? ". Click to take it away: heard only through the tracks it goes into" : ""))
        : d ? "Send " + name + "'s sound into " + far + " as well, before " + far + "'s effects" : "Send " + name + "'s sound to the master as well",
        click: () => routeSound(t, d - 1, me) });
    }
    for (let d = 1; d <= 8; d++) {
      const cx = nx + (d - 1) * cw, me = ((evs >> (d - 1)) & 1) > 0, far = names[d - 1] || "TRACK " + d;
      if (d === t + 1 || audio) { fillr(cx, y, cw - 2, rh - 2, WELL); continue; }      // itself; or an audio track, which has no notes
      cell(cx, y, cw, "", me, c, { tip: me ? name + "'s notes also play " + far + "'s instrument. Click to stop that" : "Let " + name + "'s notes play " + far + "'s instrument as well as its own",
        click: () => { send("w_route", port(t, 1), port(d - 1, 0), me ? 0 : 2); say(me ? name + "'S NOTES NO LONGER PLAY " + far + "." : name + "'S NOTES NOW ALSO PLAY " + far + "."); } });
    }
    if (audio) { fillr(ox2, y, wide - 2, rh - 2, WELL); fillr(kx, y, wide - 2, rh - 2, WELL); }
    else {
      cell(ox2, y, wide, mo ? "CH " + mo : "OFF", mo > 0, c, { tip: mo ? name + "'s notes also go out as MIDI on channel " + mo + ". Click to change that" : "Send " + name + "'s notes out as MIDI too: to a synth or a computer outside. Click to choose a channel",
        click: () => routeOutMenu(t, OX + ox2, y + rh) });
      cell(kx, y, wide, MIDI_IN_WORD(mi), mi > 0, c, { tip: mi ? name + " always plays the notes that come in from outside" + (mi === 17 ? "" : " on channel " + mi) + ". Click to change that" : "A keyboard from outside plays " + name + " while it is the chosen track. Click to make it listen always, on a channel or on all",
        click: () => routeKeysMenu(t, OX + kx, y + rh) });
    }
    if (k.type === 4) { fillr(ix, y, fw - 2, rh - 2, WELL); fillr(mx2, y, mw - 2, rh - 2, WELL); }
    else {                                              // its own input and when it is heard: the In/Out section's two, here as well (docs/M0-AUDIT.md 127)
      const af = afOf(t), mon = monOf(t);
      cell(ix, y, fw, afWord(t), af > 0 && af !== AF_NONE, c, { tip: name + "'s input is " + (af === AF_NONE ? "nothing of its own" : af >= 4 ? trackName(af - 4) : AF_SAY[af].toLowerCase()) + (audio ? ": what it records" : ", heard through its effects when its monitor is IN") + ". Click to choose",
        click: () => audioFromMenu(t, OX + ix - 20, y + rh) });
      cell(mx2, y, mw, MON_WORD[audio || mon !== 2 ? mon : 0], mon === 1 || (audio && mon === 2), c, { tip: "Monitor: " + name + "'s input is " + (mon === 1 ? "always heard through it" : mon === 2 && audio ? "heard through it while it records" : "not heard through it") + ". Click to choose",
        click: () => openMenu(OX + mx2 - 30, y + rh, "MONITOR", [[1, "IN", "Always heard through " + name + ". Use headphones: a speaker near a microphone howls"], [2, "AUTO", "Heard through " + name + " while it records"], [0, "OFF", "Not heard through " + name + (audio ? ", and still recorded" : "")]]
          .filter(([v]) => audio || v !== 2).map(([v, label, tip]) => ({ label, on: mon === v, tip, pick: () => monitorSet(t, v) }))) });
    }
  }
  const hint = !engine && model.tracks.some((k) => k.ain) && !mic ? "A TRACK IS SET TO HEAR THE INPUT, BUT THIS PAGE HAS NOT BEEN LET TO HEAR IT YET: CLICK ITS INPUT AND CHOOSE AGAIN."
    : "SOUND AND NOTES CAN GO TO SEVERAL PLACES AT ONCE. A ROUTE THAT WOULD MAKE A LOOP IS REFUSED.";
  text(4, y0 + 23 + 8 * rh, fitw(hint, W - 8), DIM);
}
// ---------------------------------------------------------------- the lower part: the devices, or the clip's notes
// Its top row holds the two tabs and is the handle that sizes it.
function drawBottom() {
  const c = PAL[sel.t], what = (names[sel.t] || "") + "  CLIP " + (sel.c + 1);
  kitPads = kit;
  rect(0, TABY, W, 1, LINE);
  dith(0, TABY + 1, W, TABH - 1, "d25");
  // Its handle is the line along its top, four dots tall, and no more (docs/M0-AUDIT.md 60): it was the whole row of
  // tabs, so the pointer became a resizing one in every gap between and beside the tabs, and flashed as it crossed them.
  const over = grip(0, TABY - 3, W, 4, { tip: "Drag to resize this part. Double-click for its usual height", cursor: "ns-resize", start: () => H - STAT - TABY, drag: (d, v0) => { ui.botH = Math.max(60, v0 - d.dy); }, dbl: () => { ui.botH = 212; } });
  if (over || (drag && drag.r.cursor === "ns-resize" && drag.p.y >= TABY - 3)) rect(0, TABY, W, 1, c);
  ["DEVICES", "CLIP", "ROUTES"].forEach((nm, i) => {
    rect(2 + i * 58, TABY + 1, 56, TABH - 1, PAPER);
    button(2 + i * 58, TABY + 1, 56, TABH - 1, nm, ui.tab === i, { tip: [ui.tab === 0 ? "The chosen track's devices are shown" : "Show the chosen track's devices. Tab", ui.tab === 1 ? "The chosen clip is shown: its notes, or on an audio track its sound" : "Show the chosen clip: its notes, or on an audio track its sound. Tab",
      ui.tab === 2 ? "Where each track's sound and notes go is shown" : "Show where each track's sound and notes go"][i], click: () => { ui.tab = i; } }, [ACC.dev, ACC.clip, ACC.mix][i]);
  });
  box(0, TABY, W, H - STAT - TABY + 1, fade([ACC.dev, ACC.clip, ACC.mix][ui.tab] || ACC.dev, 0.45));      // the part's own colour round it
  cased(() => { rect(W - tw(what) - 10, TABY + 1, tw(what) + 8, TABH - 1, PAPER); text(W - tw(what) - 6, TABY + 3, what, c); });
  if (ui.tab === 0) { drawBar(); drawStrip(); } else if (ui.tab === 2) drawRoutes(); else { FG = GREY; drawClip(); FG = INK; }      // the editor's own lines are quiet; its notes carry the colour
}
// A clip's live functions, in the clip editor's left column: a chain that changes the notes as they play, top to
// bottom, while the notes stay as written. A row is a function: its power, its name (click for a list: move it, swap
// it, take it out) and its amount (drag). The dashed row adds one.
let FNINFO = [];
function drawFns(t, c, y, bottom, col, ox) {
  const F = S.fns || [0], n = F[0], RH = 12;
  if (bottom - y < 22 || !FNINFO.length) return;
  text(3, y, "FUNCTIONS", DIM);
  let ry = y + 10;
  for (let i = 0; i < n; i++, ry += RH) {
    if (ry + RH > bottom) { text(60, y, "+" + (n - i), DIM); return; }      // no room for the rest: make this part taller
    const o = 1 + i * 4, kind = F[o], on = !F[o + 1], amt = (F[o + 2] | F[o + 3] << 8) << 16 >> 16, q = FNINFO[kind] || FNINFO[0];
    const val = q.min < 0 && amt > 0 ? "+" + amt : String(amt), ink = on ? PAPER : INK;
    if (on) rect(3, ry, 80, RH - 1); else box(3, ry, 80, RH - 1);
    const op = hit(3, ry, 13, RH - 1, { tip: q.name + (on ? " is on. Click to switch it off" : " is off. Click to switch it on"), click: () => send("w_fn", t, c, 4, i, on ? 0 : 1) });
    const onm = hit(16, ry, 41, RH - 1, { tip: q.name + " " + val + ", function " + (i + 1) + " of " + n + ". Click to move it, swap it or take it out",
      click: () => openMenu(ox + 16, ry + RH, q.name, [
        ...(i > 0 ? [{ label: "MOVE IT UP", pick: () => send("w_fn", t, c, 2, i, i - 1) }] : []), ...(i < n - 1 ? [{ label: "MOVE IT DOWN", pick: () => send("w_fn", t, c, 2, i, i + 1) }] : []),
        { label: "TAKE IT OUT", pick: () => send("w_fn", t, c, 1, i, 0) },
        ...FNINFO.slice(1).map((k, j) => ({ label: "MAKE IT " + k.name, on: j + 1 === kind, pick: () => send("w_fn", t, c, 5, i, j + 1) }))]) });
    const ov = hit(57, ry, 26, RH - 1, { tip: q.name + " " + val + ". Drag up or down", start: () => amt, drag: (d, v0) => send("w_fn", t, c, 3, i, v0 - Math.round(d.dy / 2)) });
    if (op) rect(3, ry, 13, RH - 1, col); if (onm) rect(16, ry, 41, RH - 1, col); if (ov) rect(57, ry, 26, RH - 1, col);
    box(6, ry + 4, 6, 5, op ? PAPER : ink); rect(8, ry + 4, 2, 1, op ? col : on ? INK : PAPER); rect(8, ry + 2, 2, 4, op ? PAPER : ink);
    text(18, ry + 2, q.label, onm ? PAPER : ink);
    text(81 - tw(val), ry + 2, val, ov ? PAPER : ink);
  }
  if (n < 6 && ry + RH <= bottom) {
    const oa = hit(3, ry, 80, RH - 1, { tip: "Add a live function. It changes the notes as they play; the notes stay as written",
      click: () => openMenu(ox + 3, ry + RH, "ADD A FUNCTION", FNINFO.slice(1).map((k, j) => ({ label: k.name, pick: () => send("w_fn", t, c, 0, 0, j + 1) }))) });
    for (let x = 3; x < 83; x += 4) { rect(x, ry, 2, 1, oa ? col : GREY); rect(x, ry + RH - 2, 2, 1, oa ? col : GREY); }
    rect(3, ry, 1, RH - 1, oa ? col : GREY); rect(82, ry, 1, RH - 1, oa ? col : GREY);
    text(40, ry + 2, "+", oa ? col : INK);
  }
}
// The clip editor. Notes sit on steps: across is the clip's steps, up and down is pitch (a kit: its pads). Click an
// empty place for a note and a note to take it out; drag a note sideways for its length. The lane underneath is each
// step's velocity. The wheel or the middle button moves the view.
let rollTop = 0, rollX = 0, rollKey = -1;
// An audio track's clip: its sound large, the stretch of it that plays, and how long that stretch lasts.
// What can be done to an audio clip's sound (docs/M0-AUDIT.md 121): the list a right-click on its picture opens, and SOUND at the left
function audioSoundEdit(t, c, what) {
  send("w_aedit", t, c, what); resyncAt = performance.now() + 300;
  say(what ? "MAKING CLIP " + (c + 1) + "'S SOUND AS LOUD AS IT CAN BE. THE NEW SOUND IS THE PROJECT'S OWN; THE OLD ONE IS NOT TOUCHED, AND UNDO GOES BACK TO IT." : "TRIMMING CLIP " + (c + 1) + "'S SOUND TO THE STRETCH IT PLAYS. THE NEW SOUND IS THE PROJECT'S OWN; THE OLD ONE IS NOT TOUCHED, AND UNDO GOES BACK TO IT.");
}
function audioMenu(t, c) {
  const q = clipOf(model, t, c);
  if (!q.au) return;
  openMenu(mouse.x, mouse.y, clipName(t, c), [
    { label: "TRIM TO THE STRETCH", tip: "Cut away what lies before the stretch's start and after its end: the clip's sound is then just what it plays. The new sound is kept with the project in a place of its own; other clips that play the old one are left alone. Undo goes back", pick: () => audioSoundEdit(t, c, 0) },
    { label: "NORMALIZE", tip: "Make the clip's sound as loud as it can be without clipping. The new sound is kept with the project in a place of its own; the file it came from is not touched. Undo goes back", pick: () => audioSoundEdit(t, c, 1) },
    { label: "SLICE TO KIT...", tip: "Cut the stretch into equal slices, a pad of a kit each, with a clip of notes on the kit's track that plays them in order: the same sound, now in pieces to play and rearrange", pick: () => setTimeout(() => sliceAsk(t, c), 0) }]);
}
// An audio clip's stretch sliced onto a kit (docs/M0-AUDIT.md 122): how many slices, then which track. The slices
// are equal and fall on steps, so only counts that divide the clip's length are offered. The track is a kit already
// (its first pads are given the slices) or one with no instrument (it becomes a kit). The notes go in the first of
// the kit's clips that holds nothing, the row of the audio clip if that one is free.
function sliceAsk(t, c) {
  const q = clipOf(model, t, c), ns = [2, 4, 8, 16, 32].filter((n) => q.len % n === 0);
  if (!q.au) return;
  if (!ns.length) return say("CLIP " + (c + 1) + " LASTS " + q.len + " STEPS, WHICH NO COUNT OF SLICES DIVIDES EVENLY. GIVE IT A LENGTH OF WHOLE BEATS FIRST.");
  openMenu(mouse.x, mouse.y, "HOW MANY SLICES", ns.map((n) => ({ label: n + " SLICES", tip: n + " slices, each " + (q.len / n) + (q.len / n === 1 ? " step" : " steps") + " long", pick: () => setTimeout(() => sliceTrackAsk(t, c, n), 0) })));
}
function sliceTrackAsk(t, c, n) {
  const rows = [];
  for (let to = 0; to < 8; to++) { const ty = tr(to).type; if (to !== t && (ty === 2 || ty === 4)) rows.push({ label: trackName(to) + (ty === 2 ? "  KIT" : "  EMPTY"), tip: ty === 2 ? "This kit's first " + n + " pads are given the slices: what they held is replaced" : "This track has no instrument: it becomes a kit, and its first " + n + " pads are the slices", pick: () => sliceToKit(t, c, n, to) }); }
  if (!rows.length) return say("THE SLICES GO ONTO A KIT, OR A TRACK WITH NO INSTRUMENT, AND THERE IS NEITHER. MAKE A TRACK A KIT, OR TAKE A TRACK'S INSTRUMENT OUT, FIRST.");
  openMenu(mouse.x, mouse.y, "ONTO WHICH TRACK", rows);
}
function sliceToKit(t, c, n, to) {
  const q = clipOf(model, t, c), free = (cc) => { const k = clipOf(model, to, cc); return !k.au && !(k.notes && k.notes.length); };
  let c2 = free(c) ? c : -1;
  for (let i = 0; c2 < 0 && i < MAXROW; i++) if (free(i)) c2 = i;
  if (c2 < 0) return say(trackName(to) + " HAS NO EMPTY CLIP FOR THE NOTES. EMPTY ONE FIRST.");
  if (tr(to).type === 4) send("w_tracktype", to, 2);
  for (let i = 0; i < n; i++) send("w_aslice", t, c, to, i, i, n);
  send("w_mark", to, c2); send("w_cliplen", to, c2, q.len);
  for (let i = 0; i < n; i++) { send("w_toggle", to, c2, i * q.len / n, 36 + i); send("w_note", to, c2, i * q.len / n, 36 + i, 100, q.len / n); }      // (a note made, then given its slice's length)
  resyncAt = performance.now() + 400;
  say("CLIP " + (c + 1) + " OF " + trackName(t) + " IS " + n + " SLICES ON THE FIRST " + n + " PADS OF " + trackName(to) + ", AND CLIP " + (c2 + 1) + " THERE PLAYS THEM IN ORDER.");
}
function drawAudioClip() {
  const t = sel.t, c = sel.c, T = tr(t), col = PAL[t], y0 = BARY, y1 = BOT, name = names[t] || "", q = clipOf(model, t, c), len = q.len, on = T.clip === c, IW = 88;
  FG = INK;
  rect(IW - 1, y0, 1, y1 - y0, LINE);
  rect(3, y0 + 4, IW - 8, 11, col); ntext(6, y0 + 6, clipName(t, c) + " " + name, PAPER, IW - 13);
  hit(3, y0 + 4, IW - 8, 11, { tip: clipName(t, c) + " of " + name + ". Double-click to name it", dbl: () => rename(t, 0, y0 + 3, { clip: c }) });
  button(3, y0 + 19, 44, 13, (cc) => { if (on) rect(8, y0 + 23, 5, 5, cc); else tri(8, y0 + 23, cc); text(17, y0 + 22, on ? "STOP" : "PLAY", cc); }, on,
    { tip: on ? "Stop " + name : "Play this clip", click: () => send("w_launch", t, on ? -1 : c) }, col);
  const here = recHere(t, c), rst = here ? recState() : 0, rlit = rst === 2 ? Math.floor(now / 300) % 2 === 0 : rst === 1 || rst === 3;
  button(49, y0 + 19, 31, 13, (cc) => { rect(54, y0 + 23, 3, 5, rlit ? PAPER : REC); rect(53, y0 + 24, 5, 3, rlit ? PAPER : REC); text(61, y0 + 22, "REC", cc); }, rlit, { tip: recTip(), click: audioRec }, REC);
  const bars = len / 16, bt = (bars >= 1 ? (Number.isInteger(bars) ? bars : bars.toFixed(2)) + (bars === 1 ? " BAR" : " BARS") : len + " STEPS");
  text(3, y0 + 38, "LASTS");
  button(3, y0 + 48, 16, 13, "/2", false, { tip: "Half as long: " + Math.max(1, len >> 1) + " steps. In REPITCH the sound plays twice as fast, and higher; in WARP twice as fast at the same pitch", click: () => { send("w_cliplen", t, c, Math.max(1, len >> 1)); say("CLIP " + (c + 1) + " NOW LASTS " + Math.max(1, len >> 1) + " STEPS."); } });
  button(21, y0 + 48, 30, 13, String(len), false, { tip: "The stretch lasts " + len + " steps, " + bt.toLowerCase() + ". Drag up or down", start: () => len, drag: (d, v0) => send("w_cliplen", t, c, Math.max(1, Math.min(256, v0 - Math.round(d.dy / 3)))) });
  button(53, y0 + 48, 16, 13, "X2", false, { tip: "Twice as long: " + Math.min(256, len * 2) + " steps. In REPITCH the sound plays half as fast, and lower; in WARP half as fast at the same pitch", click: () => { send("w_cliplen", t, c, Math.min(256, len * 2)); say("CLIP " + (c + 1) + " NOW LASTS " + Math.min(256, len * 2) + " STEPS."); } });
  text(3, y0 + 65, bt, DIM);
  if (y1 - y0 >= 96) {
    const secs = S.live[1], fit = q.au && secs > 0 ? fitSteps(secs * (q.au[2] - q.au[1])) : 0;
    button(3, y0 + 77, 66, 13, "FIT", false, { tip: fit ? "Set the length to the whole bars nearest the stretch's own length at this tempo: " + fit + " steps" : "Nothing to fit yet: the clip holds no sound",
      click: () => { if (!fit) return say("NOTHING TO FIT: CLIP " + (c + 1) + " HOLDS NO SOUND."); send("w_cliplen", t, c, fit); say("CLIP " + (c + 1) + " NOW LASTS " + fit + " STEPS, THE NEAREST TO ITS SOUND'S OWN LENGTH."); } });
  }
  if (y1 - y0 >= 114 && q.au) button(3, y0 + 94, 66, 13, "NO SOUND", false, { tip: "Take the sound out of this clip. The sound itself stays in the track", click: () => { send("w_audioclip", t, c, 0, -1, 0); say("CLIP " + (c + 1) + " OF " + name + " HOLDS NO SOUND NOW."); } });
  if (y1 - y0 >= 131 && q.au) button(3, y0 + 111, 66, 13, "SOUND...", false, { tip: "What can be done to this clip's sound: trim it to the stretch, normalize it, slice it onto a kit. A right-click on the picture opens the same list", click: () => audioMenu(t, c) }, col);
  const gx = IW + 8, gw = W - gx - 8, gy = y0 + 16, gh = y1 - gy - 16, sh = loopShift(), mode = par.get(0) ? val(par.get(0)) : 0;
  if (gw < 40 || gh < 20) return;
  if (here && rst >= 1 && rst <= 3) {                   // while it records: how it stands, and the input's level when that is what is heard
    const m = rst === 1 ? "WAITING FOR THE BAR" : "RECORDING " + S.live[9].toFixed(1) + " S" + (rst === 3 ? ", TO THE BAR" : "");
    text(gx, y0 + 5, m, REC);
    if ((S.live[11] | 0) < 3) { const lx = gx + tw(m) + 8, lw = Math.min(60, gw - tw(m) - 100), lv = Math.min(1, Math.sqrt(Math.max(0, S.live[10]))); if (lw > 12) { rect(lx, y0 + 6, lw, 5, OFF); rect(lx, y0 + 6, Math.round(lv * lw), 5, lv > 0.97 ? REC : ACC.ok); } }
  } else text(gx, y0 + 5, (sound[1] || "").slice(0, 24), col);
  if (q.au && S.live[1] > 0 && !(here && rst)) { const s = (S.live[1] * (q.au[2] - q.au[1])).toFixed(2) + " S OF " + S.live[1].toFixed(2); text(gx + gw - tw(s), y0 + 5, s, DIM); }
  else if (!q.au || (here && rst)) {                    // nothing here yet, or being recorded: what a recording is made from
    const fl = "FROM " + afWord(t), fw = tw(fl) + 8;
    if (gw > fw + 150) button(gx + gw - fw, y0 + 2, fw, 11, fl, false, { tip: "What REC records: " + recWords(t).toLowerCase() + ". Click to choose where this track's input comes from", click: () => audioFromMenu(t, BWID + gx + gw - fw, y0 + 14) }, col);
  }
  soundPic(gx, gy, gw, gh, true);
  if (q.au) {                                           // under the picture: the clip's beats along the stretch, and what the mode does with it
    const xs = Math.round(q.au[1] * (gw - 1)), xe = Math.round(q.au[2] * (gw - 1)) + 1;
    if ((xe - xs) / (len / 4) >= 3) for (let s = 0; s <= len; s += 4) rect(gx + xs + Math.min(xe - xs - 1, Math.round(s / len * (xe - xs))), gy + gh + 2, 1, s % 16 === 0 ? 5 : 2, s % 16 === 0 ? INK : DIM);
    const m = mode === 0 ? (sh == null ? "REPITCH" : Math.abs(sh) < 0.05 ? "REPITCH: AT ITS OWN SPEED AND PITCH" : "REPITCH: " + Math.abs(sh).toFixed(1) + " SEMITONES " + (sh > 0 ? "UP" : "DOWN") + " TO LAST " + bt)
      : mode === 1 ? "SLICE: ITS OWN PITCH, EACH PIECE ON ITS BEAT" : mode === 3 ? "WARP: STRETCHED TO LAST " + bt + ", AT ITS OWN PITCH" + (par.get(2) && val(par.get(2)) ? " MOVED " + par.get(2).text : "") : "FREE: ITS OWN SPEED, FROM THE CLIP'S START";
    text(gx, gy + gh + 8, fitw(m, gw), DIM);
  }
}
const SPEEDS = ["1/16X", "1/8X", "1/4X", "1/2X", "3/4X", "1X", "3/2X", "2X"], STEPLEN = ["a whole note", "a half note", "a quarter note", "an eighth note", "an eighth-note triplet", "a sixteenth note", "a sixteenth-note triplet", "a thirty-second note"];
let selNote = null, noteHand = null;                    // the chosen note { t, c, s, p }; a note being moved or stretched, drawn where it would land
function drawClip() {
  if (tr(sel.t).type === 3 && model) return drawAudioClip();
  const t = sel.t, c = sel.c, T = tr(t), col = PAL[t], isKit = T.type === 2, y0 = BARY, y1 = BOT, R = S.roll, name = names[t] || "", ox = OX;
  if (!R || S.at !== t * 16 + c) return;                // the audio thread has not answered for this clip yet
  const len = Math.max(1, R[0] | R[1] << 8), nn = R[2] | R[3] << 8, notes = [], play = T.clip === c ? T.step : -1, on = T.clip === c;
  // each note as the project has it: its step, how far off the step it starts (m, in 24ths of a step), its length in
  // 24ths (lu) and, for what counts in whole steps, in steps (l)
  for (const q of clipOf(model, t, c).notes) notes.push({ s: q[0], m: q[1], p: q[2], v: q[3], lu: q[4], l: Math.max(1, Math.min(255, Math.floor((q[4] + 23) / 24))) });
  // what the clip is, on the left
  const IW = 88, pages = Math.ceil(len / 16);
  rect(IW - 1, y0, 1, y1 - y0, LINE);
  rect(3, y0 + 4, IW - 8, 11, col); ntext(6, y0 + 6, clipName(t, c) + " " + name, PAPER, IW - 13);
  hit(3, y0 + 4, IW - 8, 11, { tip: clipName(t, c) + " of " + name + ". Double-click to name it", dbl: () => rename(t, 0, y0 + 3, { clip: c }) });
  button(3, y0 + 19, 44, 13, (cc) => { if (on) rect(8, y0 + 23, 5, 5, cc); else tri(8, y0 + 23, cc); text(17, y0 + 22, on ? "STOP" : "PLAY", cc); }, on,
    { tip: on ? "Stop " + name : "Play this clip", click: () => send("w_launch", t, on ? -1 : c) }, col);
  {   // the clip's rate: how long a step lasts, against a sixteenth (docs/M0-AUDIT.md 56)
    const sp = S.steps[2] & 7, nm = SPEEDS[sp];
    button(49, y0 + 19, 36, 13, nm, sp !== 5, { tip: "Rate " + nm.toLowerCase() + ": a step of this clip lasts " + STEPLEN[sp] + ". Sixteen steps are still a page. Click to choose",
      click: () => openMenu(ox + 49, y0 + 33, "RATE", SPEEDS.map((w, k) => ({ label: w, on: k === sp, tip: "A step lasts " + STEPLEN[k], pick: () => { send("w_set", t, 1, 8, k); say(clipName(t, c) + " OF " + name + " PLAYS AT " + w + ": A STEP LASTS " + STEPLEN[k].toUpperCase() + "."); } }))) }, col);
    const gr = Math.max(0, Math.min(2, ui.grid | 0));
    button(71, y0 + 62, 15, 13, ["16", "32", "--"][gr], gr > 0, { tip: "Grid: " + ["sixteenths. Notes are put in, moved and made longer a step at a time", "thirty-seconds. Notes are put in, moved and made longer half a step at a time", "off. Notes are moved and made longer freely, a twenty-fourth of a step at a time"][gr] + ". Click for the next",
      click: () => { ui.grid = (gr + 1) % 3; keep(); say("GRID: " + ["SIXTEENTHS", "THIRTY-SECONDS", "OFF"][ui.grid] + "."); } }, col);
  }
  {   // which way its steps run (docs/M0-AUDIT.md 96): here beside its rate, as well as on the sequencer device's head
    const dir = (clipOf(model, t, c).dir | 0) % 4;
    button(3, y0 + 34, 82, 13, DIRN[dir], dir !== 0, { tip: "Direction: this clip's steps play " + DIRWORD[dir] + ". Click to choose",
      click: () => openMenu(ox + 3, y0 + 48, "DIRECTION", DIRN.map((w, k) => ({ label: w, on: k === dir, tip: "Its steps play " + DIRWORD[k], pick: () => { send("w_set", t, 1, 11, k); say(clipName(t, c) + " OF " + name + " PLAYS " + DIRWORD[k].toUpperCase() + "."); } }))) }, col);
  }
  text(3, y0 + 52, "LENGTH");
  button(3, y0 + 62, 13, 13, "-", false, { tip: "A page shorter: 16 steps", click: () => send("w_cliplen", t, c, Math.max(1, len - 16)) });
  button(18, y0 + 62, 36, 13, String(len), false, { tip: "Length " + len + " steps. Drag up or down", start: () => len, drag: (d, v0) => send("w_cliplen", t, c, Math.max(1, Math.min(256, v0 - Math.round(d.dy / 3)))) });
  button(56, y0 + 62, 13, 13, "+", false, { tip: "A page longer: 16 steps", click: () => send("w_cliplen", t, c, Math.min(256, len + 16)) });
  const room = y1 - Math.max(1, Math.min(3, Math.floor((y1 - y0 - 65) / 22))) * 22 - y0;      // what the lanes leave of this column
  button(47, y0 + 50, 38, 11, "TOOLS", ui.ctab === 1, { tip: ui.ctab === 1 ? "The step tools are shown. Click for the clip's live functions again" : "Show the step tools here: rotate, shift, reverse, invert, thin out, fill in, spread, and bake to steps",
    click: () => { ui.ctab = ui.ctab === 1 ? 0 : 1; keep(); } }, col);
  if (ui.ctab === 1) drawTools(t, c, y0 + 80, y0 + room - 2); else drawFns(t, c, y0 + 80, y0 + room - 2, col, ox);
  if (isKit && S.seq[t] === 1 && S.lanes && W >= 400) return drawLaneEd(t, c, y0, y1, IW, notes, col, ox);      // a kit under LANES: each lane its own
  // the grid
  const KW = isKit ? 58 : 30, RH = isKit ? 10 : 8, RUL = 9, LH = 22, nl = Math.max(1, Math.min(3, Math.floor((y1 - y0 - RUL - 56) / LH))), VH = nl * LH, gx = IW + KW, gy = y0 + RUL, vy = y1 - VH;
  const rows = isKit ? NPAD : 128, pitchOf = (r) => isKit ? 36 + r : 127 - r, rowOf = (p) => isKit ? p - 36 : 127 - p;
  const vis = Math.max(1, Math.min(rows, Math.floor((vy - gy - 1) / RH))), cw = Math.max(8, Math.min(28, Math.floor((W - gx - 8) / len))), cols = Math.max(1, Math.min(len, Math.floor((W - gx - 8) / cw)));
  if (rollKey !== S.at) {                               // a clip just chosen: its notes in the middle
    rollKey = S.at; rollX = 0;
    const ps = notes.map((n) => n.p), mid = ps.length ? (Math.min(...ps) + Math.max(...ps)) / 2 : 60;
    rollTop = isKit ? 0 : rowOf(Math.round(mid)) - vis / 2;
  }
  if (play >= 0 && cols < len && !drag && (play < Math.round(rollX) || play >= Math.round(rollX) + cols)) rollX = Math.floor(play / cols) * cols;    // follow the playing step
  rollTop = Math.max(0, Math.min(rows - vis, rollTop)); rollX = Math.max(0, Math.min(len - cols, rollX));
  const top = Math.round(rollTop), sx = Math.round(rollX), gwid = cols * cw, ghei = vis * RH;
  for (let i = 0; i <= cols; i++) {                     // the ruler and the upright lines: a page, a beat
    const s = sx + i, x = gx + i * cw;
    if (s % 16 === 0) { rect(x, y0, 1, RUL + ghei); if (i < cols) text(x + 3, y0 + 1, s / 16 + 1); }
    else if (s % 4 === 0) { rect(x, y0 + 5, 1, 4, GREY); rect(x, gy, 1, ghei, GREY); }
  }
  rect(gx, gy - 1, gwid + 1, 1); rect(gx, gy + ghei, gwid + 1, 1); rect(gx + gwid, y0, 1, RUL + ghei);
  if (play >= sx && play < sx + cols) rect(gx + (play - sx) * cw + 1, y0 + RUL - 3, cw - 1, 2, col);
  for (let i = 0; i < vis; i++) {                       // the rows: keys, or a kit's pads
    const r = top + i, p = pitchOf(r), y = gy + i * RH, pc = p % 12, black = pc === 1 || pc === 3 || pc === 6 || pc === 8 || pc === 10;
    const label = isKit ? padLabel(r) : noteName(p);
    const overK = hit(IW, y, KW, RH, { tip: label + ". Press to hear it", start: () => { lastPitch = p; if (isKit) send("w_padsel", t, r); trig = now; send("w_pad", t, p, 100); return 0; }, drag: () => {}, end: () => send("w_pad", t, p, 0) });
    if (isKit) {
      text(IW + 3, y + 1, label.slice(0, 9), overK || lastPitch === p ? col : INK);
      if (r % 4 === 0 && i) rect(gx, y, gwid, 1, GREY);
    } else {
      if (black) rect(IW, y, 17, RH - 1, overK ? col : GREY); else rect(IW, y, KW - 2, RH - 1, overK || lastPitch === p ? col : INK);
      if (pc === 0) { text(IW + KW - 3 - tw(label), y, label, PAPER); rect(gx, y + RH - 1, gwid, 1, GREY); }
      if (!(S.state[15] >> pc & 1)) dith(gx + 1, y, gwid - 1, RH - 1, "d12");     // a note outside the key
    }
  }
  // The notes, each where it starts and as long as it is, to a twenty-fourth of a step (docs/M0-AUDIT.md 56). A note
  // is taken hold of: by its body, to move it along the steps and up and down the pitches; by either end, to make it
  // longer or shorter. It is drawn where it would land, and lands when it is let go. A press and release chooses it;
  // a double-click or Delete takes it out. A click on nothing puts a note there.
  const SNAP = [24, 12, 1][Math.max(0, Math.min(2, ui.grid | 0))], posOf = (n) => n.s * 24 + n.m, xOf = (u) => gx + (u / 24 - sx) * cw;
  const hand = noteHand && noteHand.t === t && noteHand.c === c ? noteHand : null, chosen = selNote && selNote.t === t && selNote.c === c ? selNote : null;
  g.save(); g.beginPath(); g.rect(gx, gy - 1, gwid + 1, ghei + 2); g.clip();
  for (const n of notes) {
    const held = hand && hand.s === n.s && hand.p === n.p, u = held ? hand.u : posOf(n), lu = held ? hand.lu : n.lu, r = rowOf(held ? hand.pitch : n.p) - top;
    const xa = Math.round(xOf(u)), xb = Math.max(xa + 3, Math.round(xOf(u + lu)));
    if (r < 0 || r >= vis || xb <= gx || xa >= gx + gwid) continue;
    const y = gy + r * RH, w = xb - xa;
    rect(xa + 1, y, w - 1, RH - 1, held ? INK : play >= n.s && play < n.s + n.l ? INK : col);
    if (n.v < 80 && w > 5 && !held) dith(xa + 2, y + 1, w - 3, RH - 3, "d50", PAPER);      // a soft note is lighter
    if (chosen && chosen.s === n.s && chosen.p === n.p && !held) box(xa, y - 1, w + 1, RH + 1, INK);      // the chosen one
  }
  g.restore();
  const noteAt = (px, py) => {                          // the note under a point, and its ends
    const lx = px - ox, pitch = pitchOf(top + Math.floor((py - gy) / RH));
    let best = null;
    for (const n of notes) { if (n.p !== pitch) continue; const xa = Math.round(xOf(posOf(n))), xb = Math.max(xa + 3, Math.round(xOf(posOf(n) + n.lu))); if (lx >= xa && lx < xb + 1) best = { n, xa, xb }; }
    return best;
  };
  const zoneOf = (h, lx) => { const w = h.xb - h.xa; return lx >= h.xb - (w >= 6 ? 3 : 1) ? 2 : w >= 9 && lx < h.xa + 3 ? 1 : 0; };      // 2: its end; 1: its start; 0: its body
  const unitAt = (px) => Math.max(0, Math.floor(((px - ox - gx) / cw + sx) * 24)), pitchAt = (py) => pitchOf(Math.max(0, Math.min(rows - 1, top + Math.floor((py - gy) / RH))));
  const putAt = (p) => {                                // a note where there is none
    const u = Math.floor(unitAt(p.x) / SNAP) * SNAP, st = Math.floor(u / 24), m = u - st * 24, pitch = pitchAt(p.y), there = notes.find((n) => n.s === st && n.p === pitch);
    if (st >= len) return;
    lastPitch = pitch; if (isKit) send("w_padsel", t, pitch - 36);
    if (there) { selNote = { t, c, s: st, p: pitch }; return say("THAT STEP HAS A NOTE OF THAT PITCH ALREADY: IT IS CHOSEN."); }
    if (SNAP === 24) send("w_toggle", t, c, st, pitch);
    else { send("w_noteput", t, c, st, pitch, 100, SNAP === 12 ? 12 : 0); if (m) send("w_noteedit", t, c, st, pitch, 3, m); }
    selNote = { t, c, s: st, p: pitch };
  };
  const mx = mouse.x - ox, inG = mx >= gx && mx < gx + gwid && mouse.y >= gy && mouse.y < gy + ghei, hov = inG && !drag ? noteAt(mouse.x, mouse.y) : null, hz = hov ? zoneOf(hov, mx) : 0;
  const qp = inG ? pitchAt(mouse.y) : 0, qn = inG ? (isKit ? padLabel(qp - 36) : noteName(qp)) : "", qs = inG ? Math.floor(unitAt(mouse.x) / 24) : 0;
  const parts = (v) => (v % 24 ? (v / 24).toFixed(2).replace(/0$/, "") : String(v / 24)) + (v === 24 ? " step" : " steps");
  hit(gx, gy, gwid, ghei, { cursor: hov ? (hz ? "ew-resize" : "move") : "default",
    tip: !inG ? "" : hov ? qn + ", step " + (hov.n.s + 1) + ": a note " + parts(hov.n.lu) + " long, velocity " + hov.n.v + (hov.n.m ? ", " + Math.abs(hov.n.m) + " twenty-fourths of a step " + (hov.n.m < 0 ? "early" : "late") : "")
        + (hz === 2 ? ". Drag its end to make it longer or shorter" : hz === 1 ? ". Drag its start: its end stays" : ". Drag it to another step or pitch; drag an end for its length; double-click or Delete takes it out")
      : qn + ", step " + (qs + 1) + ", empty. Click to put a note here",
    start: (p) => {
      const h = noteAt(p.x, p.y);
      if (!h) return {};
      selNote = { t, c, s: h.n.s, p: h.n.p }; lastPitch = h.n.p; if (isKit) send("w_padsel", t, h.n.p - 36);
      return { n: h.n, zone: zoneOf(h, p.x - ox), u0: posOf(h.n), row0: rowOf(h.n.p) };
    },
    drag: (d, k) => {
      if (!k.n) return;
      const raw = d.dx / cw * 24, end0 = k.u0 + k.n.lu, lim = len * 24;
      let u = k.u0, lu = k.n.lu, pitch = k.n.p;
      if (k.zone === 2) lu = Math.max(SNAP === 1 ? 1 : 3, Math.min(lim, Math.round((end0 + raw) / SNAP) * SNAP) - k.u0);       // its end, to the grid
      else if (k.zone === 1) { u = Math.max(0, Math.min(end0 - (SNAP === 1 ? 1 : 3), Math.round((k.u0 + raw) / SNAP) * SNAP)); lu = end0 - u; }      // its start; the end stays
      else { u = Math.max(0, Math.min(lim - 1, k.u0 + Math.round(raw / SNAP) * SNAP)); pitch = pitchOf(Math.max(0, Math.min(rows - 1, k.row0 + Math.round(d.dy / RH)))); }     // the whole note, keeping how far off the grid it is
      noteHand = { t, c, s: k.n.s, p: k.n.p, u, lu, pitch, zone: k.zone, u0: k.u0, lu0: k.n.lu };
    },
    drop: () => {                                       // let go: it lands
      const h = noteHand;
      if (!h || h.t !== t || h.c !== c) return;
      if (h.zone === 2) { if (h.lu !== h.lu0) send("w_noteedit", t, c, h.s, h.p, 1, h.lu); }
      else if (h.zone === 1) { if (h.u !== h.u0) { send("w_noteedit", t, c, h.s, h.p, 4, h.u); selNote = { t, c, s: Math.floor((h.u + 6) / 24), p: h.p }; } }
      else if (h.u !== h.u0 || h.pitch !== h.p) { send("w_notemove", t, c, h.s, h.p, h.u, h.pitch); selNote = { t, c, s: Math.floor((h.u + 6) / 24), p: h.pitch }; lastPitch = h.pitch; if (isKit) send("w_padsel", t, h.pitch - 36); }
    },
    end: () => { noteHand = null; },
    click: (p) => { if (!noteAt(p.x, p.y)) putAt(p); },  // a note pressed and let go is chosen, not taken out
    dbl: (p) => { const h = noteAt(p.x, p.y); if (h) { send("w_toggle", t, c, h.n.s, h.n.p); selNote = null; } else putAt(p); } });
  if (inG && !hov && !drag) { const u = Math.floor(unitAt(mouse.x) / SNAP) * SNAP; box(Math.round(xOf(u)), gy + (rowOf(qp) - top) * RH - 1, Math.max(4, Math.round(cw * (SNAP === 1 ? 24 : SNAP) / 24)) + 1, RH + 1, col); }
  const has = new Array(cols).fill(0);
  for (const n of notes) if (n.s >= sx && n.s < sx + cols) has[n.s - sx] = Math.max(has[n.s - sx], n.v);
  drawStepLanes({ t, c, col, IW, vy, nl, LH, ox, n: cols, cw, x0: gx, left: gx, play: play - sx, step: (i) => sx + i, vel: (i) => has[i], pitch: -1 });
  // where the view is, and moving it
  if (vis < rows) { const th = Math.max(6, Math.round(ghei * vis / rows)); rect(W - 5, gy + Math.round(top / (rows - vis) * (ghei - th)), 3, th, GREY);
    hit(W - 7, gy, 7, ghei, { tip: "Scroll the notes up and down", start: () => rollTop, drag: (d, v0) => { rollTop = v0 + d.dy * rows / ghei; } }); }
  if (cols < len) { const tw2 = Math.max(6, Math.round(gwid * cols / len)); rect(gx + Math.round(sx / (len - cols) * (gwid - tw2)), y1 - 1, tw2, 1, col); }
  hits.push({ x: ox + IW, y: y0, w: W - IW, h: y1 - y0, wheel: (dx, dy, e) => { if (e.shiftKey || Math.abs(dx) > Math.abs(dy)) rollX += (dx || dy) / cw; else rollTop += dy / RH; },
    pan: { start: () => [rollX, rollTop], drag: (d, v0) => { rollX = v0[0] - d.dx / cw; rollTop = v0[1] - d.dy / RH; } } });
}
// The lanes under a clip's notes: each shows one thing about every step, and its button chooses which. G says where
// the steps are: n of them, each cw wide from x0 (nothing is drawn left of G.left), the i-th being the clip's step
// G.step(i). G.vel(i) is the velocity of what sounds there (0: nothing) and G.pitch the pitch a velocity is written
// to (-1: every note of the step).
function drawStepLanes(G) {
  const { t, c, col, IW, vy, nl, LH, ox, n, cw, x0, left, play } = G, tg = S.trigs || [], mx = mouse.x - ox, right = W - 6;
  rect(IW, vy, W - IW, 1, LINE);
  for (let li = 0; li < nl; li++) {
    const kind = ui.lanes[li] % LANES.length, ly = vy + li * LH, lb = ly + LH - 2, lh = LH - 5, name2 = LANES[kind];
    if (li) rect(IW, ly, W - IW, 1, GREY);
    const ob = hit(3, ly + 5, IW - 8, 13, { tip: "Lane " + (li + 1) + " shows " + name2 + ". Click to choose what it shows",
      click: () => openMenu(ox + 3, ly - 60, "LANE " + (li + 1) + " SHOWS", LANES.map((nm, k) => ({ label: nm, on: k === kind, pick: () => { ui.lanes[li] = k; keep(); } }))) });
    box(3, ly + 5, IW - 8, 13, ob ? col : INK); text(6, ly + 8, name2.slice(0, 10), ob ? col : INK);
    rect(IW - 14, ly + 10, 5, 1, ob ? col : INK); rect(IW - 13, ly + 11, 3, 1, ob ? col : INK); rect(IW - 12, ly + 12, 1, 1, ob ? col : INK);
    const val = (i) => { const o = G.step(i) * 6; return kind === 0 ? G.vel(i) : kind === 1 ? tg[o] : kind === 2 ? tg[o + 1] : kind === 3 ? tg[o + 2] : kind === 4 ? tg[o + 3] : tg[o + 4] - 128; };
    const word = (v) => kind === 2 ? (v ? CONDS[v] || String(v) : "") : kind === 3 ? (v > 1 ? "X" + v : "") : kind === 4 ? (v ? (FUNCS[v] || String(v)).slice(0, 6) : "") : String(v);
    clip = { x: left, y: ly, w: right - left, h: LH };
    g.save(); g.beginPath(); g.rect(left, ly, right - left, LH); g.clip();
    for (let i = 0; i < n; i++) {
      const x = x0 + i * cw, v = val(i), lit = i === play, hv = G.vel(i);
      if (x + cw < left || x > right) continue;
      if (kind === 0) { if (v) rect(x + 1, lb - Math.max(1, Math.round(v / 127 * lh)), cw - 2, Math.max(1, Math.round(v / 127 * lh)), lit ? INK : col); else rect(x + (cw >> 1), lb - 1, 1, 1, GREY); }
      else if (kind === 1) { const bh = Math.max(1, Math.round((v || 100) / 100 * lh)); if (hv || v < 100) { dith(x + 1, lb - bh, cw - 2, bh, "d50", hv ? col : GREY); rect(x + 1, lb - bh, cw - 2, 1, hv ? col : GREY); } else rect(x + (cw >> 1), lb - 1, 1, 1, GREY); }
      else {
        const w5 = word(v), shown = kind === 5 ? tg[G.step(i) * 6 + 3] > 0 : w5 !== "";
        if (shown) { rect(x + 1, ly + 5, tw(w5) + 5, 12, PAPER); box(x + 1, ly + 5, tw(w5) + 5, 12, col); text(x + 4, ly + 8, w5, lit ? col : INK); } else rect(x + (cw >> 1), lb - 1, 1, 1, GREY);
      }
    }
    const hi = Math.floor((mx - x0) / cw), hov = hi >= 0 && hi < n && mx >= left && mouse.y >= ly && mouse.y < ly + LH ? hi : -1;
    const tip = hov < 0 ? "" : name2 + " of step " + (G.step(hov) + 1) + ": " + (kind === 0 ? (G.vel(hov) || "no note") : kind === 1 ? val(hov) + " %" : word(val(hov)) || "none") + (kind < 2 ? ". Drag up or down, and across for more steps" : ". Drag up or down; click to set or clear it");
    if (kind < 2) {                                     // bars: painted with the mouse
      const paint = () => {
        const i = Math.floor((mouse.x - ox - x0) / cw), v = Math.max(0, Math.min(1, (lb - mouse.y) / lh));
        if (i < 0 || i >= n) return 0;
        if (kind === 0) send("w_note", t, c, G.step(i), G.pitch, Math.max(1, Math.round(v * 127)), -1); else send("w_trig", t, c, G.step(i), 0, Math.max(1, Math.round(v * 100)));
        return 0;
      };
      hit(x0, ly + 1, n * cw, LH - 1, { tip, start: paint, drag: paint });
    } else {                                            // words: a step's own value, dragged up and down
      const field = kind - 1, at = (p) => Math.max(0, Math.min(n - 1, Math.floor((p.x - ox - x0) / cw))), rest = kind === 3 ? 1 : kind === 5 ? 1 : 0;
      hit(x0, ly + 1, n * cw, LH - 1, { tip, start: (p) => ({ s: G.step(at(p)), v: val(at(p)) }),
        drag: (d, k) => send("w_trig", t, c, k.s, field, k.v - Math.round(d.dy / 4)),
        click: (p) => { const i = at(p), v = val(i); send("w_trig", t, c, G.step(i), field, v === rest ? rest + 1 : rest); } });
    }
    g.restore(); clip = null;
  }
}
// The lane editor: a kit's clip under the LANES sequencer. Each pad is a lane with its own row of steps, and beside
// its name what its pad holds, the pitch it plays, and its own length, rate, direction and hits (spread evenly over
// its length). Time runs across: a lane at a slower rate has wider steps. Solid cells are the lane's own steps; the
// dithered ones after them are the same steps coming round again.
const RATES = ["1/1", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"], RT16 = [16, 8, 4, 2, 4 / 3, 1, 2 / 3, 0.5];
const DIRS = [">", "<", "<>", "?"], DIRN = ["FORWARD", "REVERSE", "THERE AND BACK", "RANDOM"];
let laneX = 0;                                          // how far along the view starts, in sixteenths
// A lane's right-click list (docs/M0-AUDIT.md 55): its notes out, or its length, rate and direction the clip's again.
function laneMenu(t, c, l) {
  const label = padLabel(l), q = S.lanes ? S.lanes[l * 8 + 3] : 0, n = clipOf(model, t, c).notes.filter((k) => k[2] === 36 + l).length;
  lastPitch = 36 + l; send("w_padsel", t, l);
  openMenu(mouse.x, mouse.y, "LANE " + (l + 1) + "  " + label, [
    { label: "CLEAR THE LANE", tip: n ? "Take " + label + "'s " + n + (n === 1 ? " note" : " notes") + " out of this clip. Its length, rate and direction stay" : label + " has no notes in this clip",
      pick: () => { if (!n) return say(label + " HAS NO NOTES IN THIS CLIP."); send("w_notedel", t, c, -1, 36 + l); say("CLEARED " + label + ": " + n + (n === 1 ? " NOTE" : " NOTES") + " OUT OF CLIP " + (c + 1) + "."); } },
    { label: "RESET TO DEFAULTS", tip: q ? label + "'s length, rate and direction become the clip's again. Its notes stay" : label + " already follows the clip",
      pick: () => { if (!q) return say(label + " ALREADY FOLLOWS THE CLIP."); send("w_lane", t, c, l, 0, 0); send("w_lane", t, c, l, 1, -1); send("w_lane", t, c, l, 2, -1); say(label + " FOLLOWS THE CLIP AGAIN: ITS LENGTH, RATE AND DIRECTION."); } },
    { label: "CLEAR AND RESET", tip: "Both: " + label + "'s notes out, and its length, rate and direction the clip's again",
      pick: () => { send("w_notedel", t, c, -1, 36 + l); send("w_lane", t, c, l, 0, 0); send("w_lane", t, c, l, 1, -1); send("w_lane", t, c, l, 2, -1); say(label + " IS CLEARED AND FOLLOWS THE CLIP AGAIN."); } }]);
}
function drawLaneEd(t, c, y0, y1, IW, notes, col, ox) {
  const L = S.lanes, KW = 150, RH = 12, RUL = 9, LH = 22, nl = Math.max(1, Math.min(3, Math.floor((y1 - y0 - RUL - 56) / LH))), vy = y1 - nl * LH, gx = IW + KW, gy = y0 + RUL, gw = W - gx - 8;
  const vis = Math.max(1, Math.min(16, Math.floor((vy - gy - 1) / RH))), W16 = Math.max(6, Math.min(14, Math.floor(gw / 32))), cur = Math.max(0, Math.min(NPAD - 1, lastPitch - 36));
  const lane = (l) => ({ len: Math.max(1, L[l * 8]), sp: L[l * 8 + 1] & 7, dir: L[l * 8 + 2] & 3, own: L[l * 8 + 3], pos: L[l * 8 + 4] - 1, src: L[l * 8 + 5], plays: L[l * 8 + 6] });
  const cwOf = (q) => Math.max(2, Math.round(W16 * RT16[q.sp])), has = (l, st) => notes.find((n) => n.p === 36 + l && n.s === st);
  if (rollKey !== S.at) { rollKey = S.at; rollTop = 0; laneX = 0; }
  let maxT = 16;
  for (let l = 0; l < NPAD; l++) { const q = lane(l); maxT = Math.max(maxT, q.len * RT16[q.sp] * 2); }
  rollTop = Math.max(0, Math.min(NPAD - vis, rollTop)); laneX = Math.max(0, Math.min(Math.max(0, maxT - gw / W16), laneX));
  const top = Math.round(rollTop), sx = Math.round(laneX * W16), mx = mouse.x - ox;
  [["LANE", 3], ["LEN", 54], ["RATE", 78], ["DIR", 108], ["HITS", 127]].forEach(([w, x]) => text(IW + x, y0 + 1, w, DIM));
  rect(gx - 1, y0, 1, vy - y0, LINE);
  for (let i = 0; i < vis; i++) {                       // each lane's own things, beside its name
    const l = top + i, q = lane(l), y = gy + i * RH, label = padLabel(l), me = l === cur, cnt = notes.filter((n) => n.p === 36 + l && n.s < q.len).length;
    const overN = hit(IW, y, 50, RH, { tip: label + ", pad " + noteName(36 + l) + ". Press to hear it and choose its lane", start: () => { lastPitch = 36 + l; send("w_padsel", t, l); trig = now; send("w_pad", t, 36 + l, 100); return 0; }, drag: () => {}, end: () => send("w_pad", t, 36 + l, 0), menu: () => laneMenu(t, c, l) });
    if (me) rect(IW, y, 2, RH - 1, col);
    text(IW + 4, y + 2, label.slice(0, 7), overN || me ? col : INK);
    const cell = (x, w, word, on, o) => button(IW + x, y, w, RH - 1, word, on, { ...o, menu: () => laneMenu(t, c, l) }, col);
    cell(52, 22, String(q.len), !!(q.own & 1), { tip: label + " is " + q.len + " steps long" + (q.own & 1 ? ", its own length" : ", the clip's") + ". Drag up or down; double-click for the clip's length",
      start: () => q.len, drag: (d, v0) => send("w_lane", t, c, l, 0, Math.max(1, Math.min(64, v0 - Math.round(d.dy / 4)))), dbl: () => send("w_lane", t, c, l, 0, 0) });
    const ry = y, rateList = () => [...RATES.map((nm, k) => ({ label: nm, on: !!(q.own & 2) && q.sp === k, tip: "A step of " + label + " lasts " + nm, pick: () => send("w_lane", t, c, l, 1, k) })),
      { label: "THE CLIP'S RATE", on: !(q.own & 2), pick: () => send("w_lane", t, c, l, 1, -1) }];
    cell(76, 32, RATES[q.sp], !!(q.own & 2), { tip: "A step of " + label + " lasts " + RATES[q.sp] + (q.own & 2 ? ", its own rate" : ", the clip's") + ". Click to choose", click: () => openMenu(ox + IW + 76, ry + RH, "A STEP LASTS", rateList()) });
    cell(110, 14, DIRS[q.dir], !!(q.own & 4), { tip: label + " runs " + DIRN[q.dir] + ". Click for " + DIRN[(q.dir + 1) % 4], click: () => send("w_lane", t, c, l, 2, (q.dir + 1) % 4) });
    cell(126, 20, String(cnt), false, { tip: label + " has " + cnt + (cnt === 1 ? " hit" : " hits") + " in its " + q.len + " steps. Drag up or down to spread that many evenly",
      start: () => cnt, drag: (d, v0) => send("w_lane", t, c, l, 3, Math.max(0, Math.min(q.len, v0 - Math.round(d.dy / 4)))) });
  }
  // the steps: clipped to their part of the screen
  clip = { x: gx, y: y0, w: gw + 2, h: vy - y0 };
  g.save(); g.beginPath(); g.rect(gx, y0, gw + 2, vy - y0); g.clip();
  for (let b = Math.floor(laneX / 4); gx + b * 4 * W16 - sx < gx + gw; b++) {      // the ruler: bars and beats
    const x = gx + b * 4 * W16 - sx;
    if (b % 4 === 0) { rect(x, y0, 1, RUL + vis * RH); text(x + 3, y0 + 1, b / 4 + 1); } else rect(x, y0 + 5, 1, 4, GREY);
  }
  for (let i = 0; i < vis; i++) {
    const l = top + i, q = lane(l), y = gy + i * RH, cw = cwOf(q), label = padLabel(l);
    const kAt = (px) => Math.floor((px - ox - gx + sx) / cw), hk = mx >= gx && mouse.y >= y && mouse.y < y + RH ? kAt(mouse.x) : -1;
    for (let k = Math.max(0, Math.floor(sx / cw)); gx + k * cw - sx < gx + gw; k++) {
      const x = gx + k * cw - sx, st = k % q.len, on = has(l, st), rep = k >= q.len, lit = !rep && st === q.pos;
      if (rep) { if (on) dith(x + 1, y + 1, cw - 1, RH - 3, "d50", col); else if (cw > 3) rect(x + (cw >> 1), y + (RH >> 1) - 1, 1, 1, GREY); }
      else if (on) fillr(x + 1, y + 1, cw - 1, RH - 3, lit ? INK : col);
      else box(x + 1, y + 1, cw - 1, RH - 3, k === hk ? col : lit ? INK : st % 4 ? LINE : GREY);
    }
    hit(gx, y, gw, RH, { menu: () => laneMenu(t, c, l), tip: hk < 0 ? "" : label + ", step " + (hk % q.len + 1) + " of " + q.len + (has(l, hk % q.len) ? ", on" : ", off") + (hk >= q.len ? ". This is the lane coming round again" : "") + ". Click to turn it " + (has(l, hk % q.len) ? "off" : "on"),
      click: (p) => { const k = kAt(p.x); if (k < 0) return; lastPitch = 36 + l; send("w_padsel", t, l); send("w_toggle", t, c, k % q.len, 36 + l); } });
    {   // where the lane's own steps end: a handle, dragged along to make the lane longer or shorter
      const ex = gx + q.len * cw - sx, grab = drag && drag.r.lane === l;
      const oe = ex >= gx - 3 && hit(ex - 3, y, 7, RH, { lane: l, cursor: "ew-resize", menu: () => laneMenu(t, c, l),
        tip: label + " is " + q.len + (q.len === 1 ? " step" : " steps") + " long" + (q.own & 1 ? ", its own length" : ", the clip's") + ". Drag its end along to make it longer or shorter, to 64 steps. Double-click for the clip's length",
        start: () => q.len, drag: (d, v0) => send("w_lane", t, c, l, 0, Math.max(1, Math.min(64, v0 + Math.round(d.dx / cw)))), dbl: () => send("w_lane", t, c, l, 0, 0) });
      rect(ex, y, 1, RH - 1, q.own ? col : GREY);
      if (oe || grab) rect(ex - 1, y, 3, RH - 1, INK);
    }
  }
  g.restore(); clip = null;
  if (vis < 16) { const th = Math.max(6, Math.round(vis * RH * vis / 16)); rect(W - 5, gy + Math.round(top / (16 - vis) * (vis * RH - th)), 3, th, GREY);
    hit(W - 7, gy, 7, vis * RH, { tip: "Scroll the lanes up and down", start: () => rollTop, drag: (d, v0) => { rollTop = v0 + d.dy * NPAD / (vis * RH); } }); }
  // under them, the chosen lane's steps one by one
  const q = lane(cur), cw = cwOf(q);
  drawStepLanes({ t, c, col, IW, vy, nl, LH, ox, n: q.len, cw, x0: gx - sx, left: gx, play: q.pos, step: (i) => i, vel: (i) => { const n = has(cur, i); return n ? n.v : 0; }, pitch: 36 + cur });
  hits.push({ x: ox + gx, y: y0, w: W - gx, h: y1 - y0, wheel: (dx, dy, e) => { if (e.shiftKey || Math.abs(dx) > Math.abs(dy)) laneX += (dx || dy) / W16; else rollTop += dy / RH; },
    pan: { start: () => [laneX, rollTop], drag: (d, v0) => { laneX = v0[0] - d.dx / W16; rollTop = v0[1] - d.dy / RH; } } });
}
// The Info box (docs/M0-AUDIT.md 53): as Live's Info View, a frame at the lower left, as tall as the devices, that
// says in full what the thing under the pointer is and does. The ? at the left of the status line opens and shuts it.
// What a device has to explain is said here (its `help`), not written on the device.
const infoOn = () => ui.info !== false && !PHONE;
const infoTop = () => (TABY > SY + 40 && TABY < H - STAT - 40 ? TABY : H - STAT - 212);
let infoText = "";
function wrapWords(str, wide) {                         // wide: the room, in dots
  const out = [];
  for (const para of String(str).split("\n")) {
    let ln = "";
    for (const w of para.split(" ")) {
      if (ln && tw(ln + " " + w) > wide) { out.push(ln); ln = w; } else ln = ln ? ln + " " + w : w;
      while (ln.length > 1 && tw(ln) > wide) { const head = fitw(ln, wide + 1) || ln[0]; out.push(head); ln = ln.slice(head.length); }
    }
    out.push(ln);
  }
  return out;
}
function drawInfo(tip) {
  if (!infoOn()) return;
  const y = infoTop(), h = H - STAT - y, w = BWID, c = ACC.browser, inside = mouse.x >= 0 && mouse.x < w && mouse.y >= y && mouse.y < y + h;
  panel(0, y + 1, w - 2, h - 2, GREY);
  const oc = hit(1, y + 1, 12, 10, { tip: "Shut the Info box. The ? at the lower left opens it again", click: () => { ui.info = false; keep(); } });
  fillr(3, y + 3, 10, 9, oc ? GREY : OFF); rect(5, y + 7, 6, 1, INK);
  text(17, y + 4, "?", c); text(28, y + 4, "INFO", INK);
  if (tip && !inside) infoText = tip;
  const words = (infoText || "Point at anything to read what it is and what it does.\nThis box shuts with the ? at the lower left.").toUpperCase();
  const cut = words.search(/[.:] /), head = cut > 0 && cut < 60 ? words.slice(0, cut + 1) : "", rest = head ? words.slice(cut + 2) : words, cols = Math.max(48, w - 13);
  const hl = head ? wrapWords(head, cols) : [], rl = wrapWords(rest, cols), room = Math.floor((h - 22) / 9);
  [...hl.map((l) => [l, INK]), ...(head ? [["", INK]] : []), ...rl.map((l) => [l, DIM])].slice(0, room).forEach(([l, col], i) => text(6, y + 18 + i * 9, l, col));
}
function drawStatus() {
  rect(0, H - STAT, W, 1, LINE);
  const inside = (r) => mouse.x >= r.x && mouse.x < r.x + r.w && mouse.y >= r.y && mouse.y < r.y + r.h;
  const over = [...hits].reverse().find((r) => r.tip && inside(r)), topHit = [...hits].reverse().find((r) => (r.click || r.drag || r.dbl) && inside(r));
  status = edit && edit.save !== undefined ? "NAME YOUR " + edit.what + ". RETURN SAVES IT, ESCAPE DOES NOT." : edit ? "RENAMING TRACK " + (edit.t + 1) + ". RETURN KEEPS THE NAME, ESCAPE LEAVES IT AS IT WAS." : now < flash.until ? flash.text
    : drag && carry && carry.pad != null ? "CARRYING PAD " + (carry.pad + 1) + " " + carry.label + ". LET GO ON ANOTHER PAD TO MOVE IT THERE; THE TWO CHANGE PLACES IF THAT ONE HOLDS A SOUND. HOLD ALT TO COPY IT."
    : drag && carry && carry.sound ? "CARRYING " + carry.label + ". LET GO ON AN AUDIO TRACK'S CLIP, OR IN MY SAMPLES IN THE BROWSER TO KEEP IT AS A FILE THERE."
    : drag && carry ? (carry.move != null ? "MOVING " + carry.label + ". LET GO WHERE IT SHOULD SIT IN THE CHAIN." : "CARRYING " + carry.label + ". LET GO OVER A TRACK" + (carry.kind === "effect" ? ", OR IN THE CHAIN OF DEVICES." : ".")) : over ? over.tip : "READY.";
  {                                                     // at the lower left: the Info box's switch
    const on = infoOn(), ov = !PHONE && hit(1, H - STAT + 1, 13, STAT - 2, { tip: on ? "Shut the Info box" : "Open the Info box: what the thing under the pointer is and does, in full", click: () => { ui.info = !on; keep(); } });
    if (!PHONE) { fillr(2, H - STAT + 2, 12, STAT - 3, on ? ACC.browser : ov ? GREY : OFF); text(5, H - 10, "?", on ? PAPER : INK); }
  }
  text(PHONE ? 4 : 18, H - 10, fitw(status, W - (PHONE ? 8 : 22)));
  if (status !== said) { said = status; words.textContent = status; }
  drawInfo(over && !(drag && carry) ? over.tip : null);
  if (menu && infoOn()) drawMenu(true);                 // a list that reaches down over the Info box stays whole
  const cur = drag && drag.r.cursor ? drag.r.cursor : !drag && topHit && topHit.cursor ? topHit.cursor : "default";
  if (cv.style.cursor !== cur) cv.style.cursor = cur;
  if (carry && drag && drag.moved) {                    // a thing from the browser on its way to a track
    const overPad = carry.pad != null && padRects.some((q) => q.l !== carry.pad && mouse.x >= q.x && mouse.x < q.x + q.w && mouse.y >= q.y && mouse.y < q.y + q.h);
    const t = carry.pad != null ? (overPad ? sel.t : -1) : carry.move != null ? (insertAt() >= 0 ? sel.t : -1) : dropTrack();
    if (t >= 0 && carry.move == null && carry.pad == null) { if (mouse.y < TABY && arrange) box(BWID, SY + HEAD + t * ARH, W - BWID, ARH - 1, PAL[t]); else if (mouse.y < TABY) box(BWID + t * CW, SY, CW - 1, TABY - SY, PAL[t]); else box(BWID, TABY, W - BWID, H - STAT - TABY, PAL[t]); }
    const tag = (carry.pad != null && cmdHeld ? "+ LAYER " : carry.pad != null && altHeld ? "+ " : "") + carry.label;      // (a copy, while Alt is held; more layers for the pad under it, while Cmd or Ctrl is)
    rect(mouse.x + 8, mouse.y + 6, tw(tag) + 8, 11, t >= 0 ? PAL[t] : INK);
    text(mouse.x + 12, mouse.y + 8, tag, PAPER);
  }
}

// ---------------------------------------------------------------- a phone held upright
// Too narrow for the desk's layout, so its own: the transport, a row of the eight tracks, a row of the chosen track's
// clips, then one of four pages chosen along the bottom. CLIPS is every track's clips with the mixer under them;
// ARRANGE the timeline; SOUND the chosen track's devices, its clip's steps and something to play it with; NOTES the
// clip editor. There is no browser here: a device's swap list and its add list stand in for it.
let PHONE = false;
function phoneNotes() {                                 // the notes a synth's touch pads play: the key's own, upward from its note in octave 3
  const mask = S.state[15] || 4095, out = [];
  for (let p = 48 + (S.state[13] | 0); out.length < 24 && p < 120; p++) if (mask >> (p % 12) & 1) out.push(p);
  return out;
}
function drawPhone() {
  const s = S.state, playing = s[0] > 0, rec = (s[8] & 2) > 0, metro = (s[8] & 4) > 0, t = sel.t, T = tr(t), c = PAL[t], cw = Math.floor(W / 8), top = 58, tabsY = H - STAT - 22, ptab = ui.ptab | 0, blink = Math.floor(now / 180) % 2;
  // the transport
  button(2, 2, 24, 16, (cc) => tri(12, 8, playing ? cc : ACC.top), playing, { tip: playing ? "Playing. Tap to stop" : "Play", click: () => send("w_play", playing ? 0 : 1) });
  button(28, 2, 24, 16, (cc) => rect(38, 8, 5, 5, cc), false, { tip: arrange && !playing ? "Back to bar 1" : "Stop", click: () => { if (arrange && !playing) send("w_arrseek", 0); else send("w_play", 0); } });
  button(54, 2, 24, 16, (cc) => { rect(65, 7, 3, 5, rec ? PAPER : REC); rect(64, 8, 5, 3, rec ? PAPER : REC); }, rec || recOn(), { tip: tr(sel.t).type === 3 ? recTip() : rec ? "Recording what the pads play into the playing clip. Tap to stop recording" : "Record what the pads play into the playing clip", click: recPress }, REC);
  const bpm = s[1].toFixed(0);
  button(82, 2, 34, 16, bpm, false, { tip: "Tempo " + bpm + ". Drag up or down", start: () => s[1], drag: (d, v0) => send("w_bpm", Math.round(v0 - d.dy / 3)) });
  text(122, 7, arrange ? (s[9] + 1) + "." + (Math.floor(s[12] * 4) + 1) : playing ? (s[2] + 1) + "." + (s[3] + 1) + "." + (s[4] + 1) : "1.1.1");
  button(W - 26, 2, 24, 16, (cc) => { for (let i = 0; i < 3; i++) rect(W - 20, 6 + i * 4, 12, 1, cc); }, false, { tip: "Menu: file, edit, metronome, MIDI, help",
    click: () => openMenu(W - 132, 20, "MENU", [{ label: "FILE", pick: () => fileMenu(W - 150) }, { label: "EDIT", pick: () => editMenu(W - 150) },
      { label: "METRONOME", on: metro, pick: () => send("w_metro", metro ? 0 : 1) }, { label: "MIDI KEYBOARDS", on: midiN > 0, pick: midiOn },
      { label: "MASTER DEVICES", on: showMaster, pick: () => { showMaster = !showMaster; ui.ptab = 2; scrollX = 0; if (arrange) setArrange(false); } },
      { label: "HELP", pick: () => helpMenu(W - 150) }]) });
  rect(0, 19, W, 1, LINE);
  for (let k = 0; k < 8; k++) {                         // the tracks
    const x = k * cw, K = tr(k), me = k === t && !showMaster, name = names[k] || "";
    hit(x, 20, cw, 18, { tip: "Track " + (k + 1) + " " + name, click: () => select(k, K.clip >= 0 ? K.clip : k === t ? sel.c : 0), dbl: () => rename(k, Math.min(x, W - 88), 21) });
    fillr(x + 1, 21, cw - 2, 16, me ? PAL[k] : fade(PAL[k], 0.45));
    if (me) box(x, 20, cw, 18, INK);
    ntext(x + 3, 26, (k + 1) + name, PAPER, cw - 4);
  }
  for (let k = 0; k < 8; k++) {                         // the chosen track's clips: tap to choose, tap the chosen one to play or stop it
    const x = k * cw, used = T.used >> k & 1, on = T.clip === k, cue = T.queued === k, me = sel.c === k, lit = on || (cue && blink);
    hit(x, 38, cw, 18, { tip: (used ? clipName(t, k) : "Empty slot") + (me ? (used ? ", chosen. Tap again to " + (on ? "stop" : "play") + " it" : ", chosen") : ". Tap to choose it"),
      click: () => { if (me && used) send("w_launch", t, on ? -1 : k); else select(t, k); }, dbl: () => { select(t, k); ui.ptab = 3; if (arrange) setArrange(false); } });
    if (lit) fillr(x + 1, 39, cw - 2, 16, c); else if (used) box(x + 1, 39, cw - 2, 16, fade(c, 0.6));
    if (me) box(x, 38, cw, 18, INK);
    if (used) { if (on) rect(x + 4, 44, 5, 5, PAPER); else tri(x + 4, 44, lit ? PAPER : c); ntext(x + 12, 44, String((cnames[t] && cnames[t][k]) || k + 1), lit ? PAPER : INK, cw - 14); }
    else text(x + (cw >> 1) - 2, 44, "+", GREY);
  }
  rect(0, 56, W, 1, LINE);
  BOT = tabsY; kitPads = kit;
  if (ptab === 0) { TABY = H; phoneClips(top, tabsY); }
  else if (ptab === 1) { TABY = tabsY; drawArrange(); }
  else if (ptab === 2) {
    TABY = top - 2; BARY = top; STRIPY = top + 170;
    drawBar();
    if (!showMaster) { phoneSteps(STRIPY + 3); phoneKeys(STRIPY + 46, tabsY - STRIPY - 48); }
  } else { TABY = top - 2; BARY = top; FG = GREY; drawClip(); FG = INK; }
  drawEdit();
  rect(0, tabsY, W, 1, LINE);
  ["CLIPS", "ARRANGE", "SOUND", "NOTES"].forEach((nm, i) => button(i * (W >> 2) + 1, tabsY + 2, (W >> 2) - 2, 18, nm, ptab === i, {
    tip: ["Every track's clips, and the mixer", "The clips along a timeline, which then plays", "The chosen track's devices, steps and pads", "The chosen clip's notes"][i],
    click: () => { ui.ptab = i; if ((i === 1) !== arrange) setArrange(i === 1); } }, [ACC.top, ACC.top, ACC.dev, ACC.clip][i]));
}
function phoneClips(y0, y1) {                           // every track's clips in a grid, the scenes down the right, the mixer under them
  const cw = Math.floor((W - 34) / 8), rh = 20, blink = Math.floor(now / 180) % 2, my = y0 + 8 * rh + 6, mh = y1 - my - 20;
  for (let t = 0; t < 8; t++) {
    const T = tr(t), c = PAL[t], x = t * cw;
    for (let k = 0; k < 8; k++) {
      const y = y0 + k * rh, used = T.used >> k & 1, on = T.clip === k, cue = T.queued === k, me = sel.t === t && sel.c === k, lit = on || (cue && blink);
      hit(x, y, cw, rh, { tip: (used ? clipName(t, k) + " of " + (names[t] || "") : "Empty slot") + (me && used ? ", chosen. Tap again to " + (on ? "stop" : "play") + " it" : ". Tap to choose it"),
        click: () => { if (me && used) send("w_launch", t, on ? -1 : k); else select(t, k); } });
      fillr(x + 1, y + 1, cw - 2, rh - 2, used ? (lit ? c : fade(c, 0.68)) : OFF);       // a clip is a block of its track's colour; an empty slot a dark one
      if (on && used) box(x + 1, y + 1, cw - 2, rh - 2, INK);
      if (me) { box(x, y, cw, rh, INK); box(x + 1, y + 1, cw - 2, rh - 2, INK); }
      if (used) ntext(x + 3, y + 7, String((cnames[t] && cnames[t][k]) || k + 1), PAPER, cw - 4);
    }
    if (mh < 30) continue;
    meter(x + 2, my, 7, mh, T.meter * 1.4, unheard(t));              // its strip: a meter, a fader, its mute
    const over = hit(x + 10, my, cw - 11, mh, { tip: "Level of " + (names[t] || "") + " " + Math.round(T.level * 100) + ". Drag up or down", start: () => T.level, drag: (d, v0) => send("w_set", t, 3, 0, Math.max(0, Math.min(1, v0 - d.dy / (mh - 5)))) });
    rect(x + 9 + ((cw - 11) >> 1), my, 3, mh, WELL);
    fillr(x + 11, my + mh - 5 - Math.round(T.level * (mh - 5)), cw - 13, 5, over ? c : INK);
    button(x + 1, y1 - 17, cw - 2, 15, String(t + 1), !T.mute, { tip: (names[t] || "") + (T.mute ? " is muted. Tap to unmute" : " is on. Tap to mute"), click: () => send("w_mute", t, T.mute ? 0 : 1) }, c);
  }
  const x = 8 * cw + 1;
  for (let k = 0; k < 8; k++) button(x, y0 + k * rh + 1, W - x - 1, rh - 2, (cc) => { tri(x + 4, y0 + k * rh + 8, cc); ntext(x + 12, y0 + k * rh + 7, String(snames[k] || k + 1).slice(0, 3), cc); }, false, { tip: "Launch scene " + (k + 1) + (snames[k] ? ", " + snames[k] : ""), click: () => send("w_scene", k) }, ACC.top);
  if (mh < 30) return;
  meter(x + 2, my, 7, mh, S.state[5] * 1.4);
  const ov = hit(x + 10, my, W - x - 11, mh, { tip: "Volume " + Math.round(S.state[7] * 100) + ". Drag up or down", start: () => S.state[7], drag: (d, v0) => send("w_master", Math.max(0, Math.min(1, v0 - d.dy / (mh - 5)))) });
  rect(x + 9 + ((W - x - 11) >> 1), my, 3, mh, WELL);
  fillr(x + 11, my + mh - 5 - Math.round(S.state[7] * (mh - 5)), W - x - 13, 5, ov ? ACC.top : INK);
  button(x, y1 - 17, W - x - 1, 15, (cc) => rect(x + ((W - x - 6) >> 1), y1 - 12, 5, 5, cc), false, { tip: "Stop every clip", click: () => send("w_stopall") });
}
function phoneSteps(y) {                                // the chosen clip's first sixteen steps, in two rows of eight
  const T = tr(sel.t), c = PAL[sel.t], len = S.steps[0] | S.steps[1] << 8, play = T.clip === sel.c ? T.step : -1, cw = Math.floor(W / 8), isKit = T.type === 2, row = Math.max(0, Math.min(NPAD - 1, lastPitch - 36));
  if (S.seq[sel.t] === 2) { text(4, y + 14, "TUMBLE PLAYS THIS CLIP'S POLYGON. ITS STEPS REST.", DIM); return; }
  for (let st = 0; st < 16; st++) {
    const x = (st % 8) * cw, yy = y + (st >> 3) * 20, o = 4 + st * 4, dead = st >= len, on = !dead && (isKit ? S.rows[row * 16 + st] : S.steps[o]);
    if (dead) { fillr(x + 1, yy, cw - 2, 18, WELL); continue; }
    hit(x, yy, cw, 20, { tip: "Step " + (st + 1) + (on ? ", on" : ", off") + ". Tap to turn it " + (on ? "off" : "on"), click: () => send("w_toggle", sel.t, sel.c, st, isKit ? 36 + row : S.steps[o] ? S.steps[o + 1] : lastPitch) });
    fillr(x + 1, yy, cw - 2, 18, on ? (st === play ? INK : c) : st === play ? DIM : st % 4 ? OFF : GREY);
    text(x + 4, yy + 6, st + 1, on || st === play ? PAPER : st % 4 ? DIM : INK);
  }
}
function phoneKeys(y, h) {                              // something to play the chosen track with: a kit's pads, or the notes of the key
  const t = sel.t, T = tr(t), c = PAL[t], isKit = T.type === 2, cols = isKit ? 4 : 8, rows = isKit ? 4 : Math.max(1, Math.min(3, Math.floor(h / 26))), cw = Math.floor(W / cols), ch = Math.min(48, Math.floor(h / rows));
  if (h < 26) return;
  const notes = isKit ? null : phoneNotes(), y0 = y + h - rows * ch;
  for (let r = 0; r < rows; r++) for (let k = 0; k < cols; k++) {
    const i = r * cols + k, p = isKit ? 36 + (curPad() & 16) + i : notes[i], x = k * cw, yy = y0 + (rows - 1 - r) * ch;
    if (p === undefined) continue;
    const label = isKit ? padLabel(p - 36) : noteName(p), down = lastPitch === p && now - trig < 120, home = !isKit && (p - (S.state[13] | 0)) % 12 === 0;
    hit(x, yy, cw, ch, { tip: label + ". Press to play it", start: () => { lastPitch = p; trig = now; if (isKit) send("w_padsel", t, p - 36); if (S.seq[t] === 2) dropNote(t, p); else send("w_pad", t, p, 100); return 0; },
      drag: () => {}, end: () => { if (S.seq[t] !== 2) send("w_pad", t, p, 0); } });
    if (down) fillr(x + 1, yy + 1, cw - 2, ch - 2, c); else { if (home) dith(x + 2, yy + 2, cw - 4, ch - 4, "d25", c); box(x + 1, yy + 1, cw - 2, ch - 2, lastPitch === p ? c : fade(c, 0.6)); }
    text(x + 4, yy + ((ch - 7) >> 1), fitw(label, cw - 6), down ? PAPER : INK);
  }
}

// ---------------------------------------------------------------- the frame, the mouse, the keys
let wasBoot = null;
function frame(ts) {
  draw(ts);
  requestAnimationFrame(frame);
}
function draw(ts) {
  now = ts;
  holdWatch();
  hits = []; grips = [];
  const boot = view === "boot" || !S;
  if (boot !== wasBoot) { wasBoot = boot; fit(); mouse = { x: -1, y: -1 }; }      // the screen's dots change size: where the mouse was means nothing now
  W = FW; OX = 0;
  g.setTransform(SS, 0, 0, SS, 0, 0);                   // everything below is drawn in dots
  rect(0, 0, FW, H, PAPER);
  if (boot) inFace(MONO, drawBoot);
  else if (PHONE) { BWID = 0; drawPhone(); drawMenu(); drawStatus(); }
  else {
    drawTop();
    mapGuard();
    BWID = drawBrowser();
    if (infoOn()) BWID = Math.max(BWID, 150);           // the Info box needs its width though the browser is folded
    OX = BWID; W = FW - BWID;                           // the rest is drawn from the browser's edge
    layout();
    g.save(); g.translate(OX, 0);
    if (elBig && isElasti(sel.t)) drawElastiBig(); else if (bigDev()) drawBig(); else if (arrange) drawArrange(); else drawSession();
    drawBottom();
    drawEdit();                                         // a name being typed lies over whatever it names, the lower part too
    g.restore();
    OX = 0; W = FW;
    drawRes();
    hits.push(...grips);                                // the handles, over all of it; a list that is open, over them
    drawMenu();
    drawStatus();
  }
}
// The screen fills the window. A dot is two points across (three and up on a very tall window, so the screen never
// passes 800 dots high); on a window too small for 640 x 412 dots at that size, the dots shrink until they fit. The
// boot screen is a picture 512 dots across with a frame round it (256 on a small window), so its dots are as large
// as the window allows.
let SS = 1;                                             // the canvas's pixels a dot
function fit() {
  const iw = innerWidth, ih = innerHeight, dpr = devicePixelRatio || 1, boot = view === "boot" || !S;
  PHONE = !boot && iw < 600 && ih > iw;                 // a phone held upright: its own layout, 260 dots across
  SY = PHONE ? 56 : 24;
  bootS = iw >= 544 && ih >= 352 ? 2 : 1;               // the boot picture's dots: two of the page's across, where the window has room
  let k = boot ? (bootS === 2 ? Math.min(iw / 544, ih / 352) : Math.min(iw / 272, ih / 176)) : PHONE ? Math.max(1, Math.min(2, iw / 260)) : Math.min(Math.max(2, Math.ceil(ih / 800)), iw / 640, ih / 412);
  const snap = Math.floor(k * dpr + 1e-6) / dpr;        // whole dots of the display itself, while that keeps them big
  if (snap >= 1.5) k = snap;
  FW = Math.max(boot ? 272 * bootS : PHONE ? 240 : 640, Math.floor(iw / k + 1e-6));
  H = Math.max(boot ? 176 * bootS : PHONE ? 380 : 412, Math.floor(ih / k + 1e-6));
  if (!boot) H = Math.min(800, H);
  W = FW;
  // A dot that is not a whole number of the display's own pixels would come out uneven, one column wide and the next
  // narrow, and a picture that slides (a view dragged along) shakes as its lines cross the narrow columns. There the
  // screen is drawn with more pixels a dot than it is shown at, and the browser smooths it down: every dot the same.
  const per = k * dpr, whole = Math.abs(per - Math.round(per)) < 1e-3;
  SS = whole ? 1 : Math.ceil(per);
  cv.style.imageRendering = whole ? "pixelated" : "auto";
  if (cv.width !== FW * SS || cv.height !== H * SS) { cv.width = FW * SS; cv.height = H * SS; g.imageSmoothingEnabled = false; }
  cv.style.width = FW * k + "px"; cv.style.height = H * k + "px";
}
function at(e) { const r = cv.getBoundingClientRect(); return { x: Math.floor((e.clientX - r.left) * FW / r.width), y: Math.floor((e.clientY - r.top) * H / r.height) }; }
const under = (p, f) => [...hits].reverse().find((r) => f(r) && p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h);
let lastClick = { key: "", t: 0 };
cv.addEventListener("pointerdown", (e) => {
  cv.focus();
  gest.begin();
  const p = at(e);
  mouse = p;
  draw(now);                                            // so the press lands on what is there now, not on the last frame's picture
  if (S && view === "main" && e.button === 0 && p.y >= TABY && p.x >= BWID) send("w_mark", sel.t, sel.c);     // a clip may be about to change: keep it for undo
  if (e.button === 1) {                                 // the middle button drags a view along: the devices, the notes, the browser
    const r = under(p, (r) => r.pan);
    if (!r) return;
    e.preventDefault();
    try { cv.setPointerCapture(e.pointerId); } catch {}
    drag = { r: { cursor: "grabbing", ...r.pan }, p, v0: r.pan.start(), moved: false, cx: e.clientX, cy: e.clientY };     // (the pointer shows the view is held)
    return;
  }
  if (e.button > 0 || (e.ctrlKey && MAC)) return;       // the other button: its list opens on the browser's own event for it, below
  const r = under(p, (r) => r.click || r.drag || r.dbl);
  if (!r) return;
  if (!menu) nameSpot = r;                              // (a list's own rows are not what is named: the thing the list was opened on is)
  if (!menu && S && view === "main" && p.x >= BWID && p.y >= SY) focusKind = p.y >= TABY ? (ui.tab === 0 ? "device" : "clip") : arrange ? "track" : p.y < SY + HEAD ? "track" : p.y < MIXY ? "clip" : "track";      // what Cmd+C means now
  gridFocus = !menu && !!S && view === "main" && p.x >= BWID && p.y >= SY + HEAD && p.y < MIXY && !arrange;
  try { cv.setPointerCapture(e.pointerId); } catch {}
  mods = { shift: e.shiftKey, cmd: e.metaKey || (e.ctrlKey && !MAC) }; cmdHeld = e.metaKey || e.ctrlKey; altHeld = e.altKey;
  drag = { r, p, v0: r.start ? r.start(p) : 0, moved: false, id: r.id, cx: e.clientX, cy: e.clientY, t0: performance.now(), held: false };
});
let mods = { shift: false, cmd: false };                // what was held on the keyboard as the press began
function holdWatch() {                                  // a press kept still for the hold window (300 ms, as the Move's): the thing's hold, if it has one, and no click at the release
  if (drag && drag.r.hold && !drag.held && !drag.moved && performance.now() - drag.t0 >= 300) { drag.held = true; drag.r.hold(drag.p); }
}
cv.addEventListener("pointermove", (e) => {
  mouse = at(e); altHeld = e.altKey; cmdHeld = e.metaKey || e.ctrlKey;
  if (!drag) return;
  const d = { dx: mouse.x - drag.p.x, dy: mouse.y - drag.p.y };
  // a finger never rests still: a touch is a tap until it has gone 8 points, a mouse 2
  if (Math.abs(e.clientX - drag.cx) + Math.abs(e.clientY - drag.cy) > (e.pointerType === "mouse" ? 2 : 8)) drag.moved = true;
  if (drag.r.drag && drag.moved) drag.r.drag(d, drag.v0);
});
function release(cancelled) {                           // a click, a second click soon after on the same thing, or the end of a drag
  const d = drag;
  drag = null;
  if (!d) return;
  const r = d.r, t = performance.now(), key = r.x + "," + r.y + "," + r.w + "," + r.h;
  if (!cancelled && d.moved) { if (r.drop) r.drop(dropTrack()); }
  else if (!cancelled && !d.held) {
    if (r.dbl && lastClick.key === key && t - lastClick.t < 400) { lastClick = { key: "", t: 0 }; r.dbl(d.p); }
    else { lastClick = { key, t }; if (r.click) r.click(d.p); }
  }
  if (r.end) r.end();
  if (recTurn) {                                        // values turned while Record was on: their locks are on the steps that played, and each device's own value comes back
    const pc = S ? tr(sel.t).clip : -1;
    recTurn = false; send("w_lockrecend");
    if (pc >= 0 && pc !== sel.c) select(sel.t, pc);      // the clip that was recorded into is the one shown, so its locks are seen
    say("RECORDED AS LOCKS IN CLIP " + (pc + 1) + " OF " + trackName(sel.t) + ", ON THE STEPS THAT PLAYED: THE DIAMONDS UNDER THE STEPS. UNDO TAKES THEM OFF.");
  }
  recWhy = "";
  keep();
}
const MAC = /Mac|iPhone|iPad/.test(navigator.platform || "");
cv.addEventListener("contextmenu", (e) => {             // a right-click: the list of what can be done with the thing under it, if it has one
  e.preventDefault();
  if (!S || view !== "main" || edit) return;
  mouse = at(e);
  draw(now);
  const r = under(mouse, (r) => r.menu || r.click || r.dbl);     // the thing on top there: something lying over a header keeps its list from opening through it
  if (r && r.menu) { menu = null; nameSpot = r; r.menu(mouse); }
});
cv.addEventListener("pointerup", (e) => { altHeld = e.altKey; cmdHeld = e.metaKey || e.ctrlKey; release(false); });     // (what is held as the thing is let go decides: a copy, or more layers)
cv.addEventListener("pointercancel", () => release(true));
cv.addEventListener("pointerleave", () => { if (!drag) mouse = { x: -1, y: -1 }; });
cv.addEventListener("wheel", (e) => {
  if (drag) { e.preventDefault(); return; }             // a mouse's wheel is also its middle button: rolled a little while it is held, it must not fight the drag
  const pw = at(e), r = hits.filter((q) => q.wheel && pw.x >= q.x && pw.x < q.x + q.w && pw.y >= q.y && pw.y < q.y + q.h).sort((a, b) => a.w * a.h - b.w * b.h)[0];     // the smallest thing there that takes the wheel: a picture inside a strip that scrolls
  if (!r) return;
  const unit = (e.deltaMode === 1 ? 32 : e.deltaMode === 2 ? 300 : 1) / 2;      // some mice count in lines, not points
  r.wheel(e.deltaX * unit, e.deltaY * unit, e);
  e.preventDefault();
}, { passive: false });
cv.addEventListener("mousedown", (e) => { if (e.button === 1) e.preventDefault(); });     // no browser auto-scroll on the middle button
cv.addEventListener("auxclick", (e) => e.preventDefault());
// a sound file, from the picker or dropped on the page: decoded here, at most a minute, folded to one channel
const picker = document.createElement("input");
picker.type = "file"; picker.accept = "audio/*,.wav,.aif,.aiff,.mp3,.flac,.ogg"; picker.style.display = "none";
document.body.appendChild(picker);
const say = (text) => { flash = { text, until: now + 4000 }; pageLog(text); };
// a sound file's bytes as the engine takes them: one channel or two (ch 2: the left's frames, then the right's; more
// than two are folded to one), at most a minute. n: its frames kept; length: its frames in all
async function decodeSound(arrayBuffer, own = false) {
  if (own) {                                            // a table for WAVES: its frames as the file has them, at its own rate, so a frame of 2048 is the file's (review E5)
    const pcm = pcmOf(arrayBuffer);
    if (pcm && pcm.rate !== 44100) return { data: pcm, n: pcm.length, ch: 1, length: pcm.length, rate: pcm.rate };
  }
  let buf = null;
  try { buf = await ac.decodeAudioData(arrayBuffer.slice(0)); } catch {}
  if (!buf) {                                           // a kind this browser does not read (an AIFF, in most): read here, and brought to the engine's rate
    const pcm = pcmOf(arrayBuffer);
    if (!pcm) throw new Error("not a sound");
    const k = (pcm.rate || 44100) / 44100, n = Math.min(Math.floor(pcm.length / k), 44100 * 60), data = new Float32Array(n);
    for (let i = 0; i < n; i++) { const x = i * k, a = Math.floor(x), f = x - a; data[i] = pcm[a] + ((a + 1 < pcm.length ? pcm[a + 1] : pcm[a]) - pcm[a]) * f; }
    return { data, n, ch: 1, length: Math.floor(pcm.length / k) };
  }
  const n = Math.min(buf.length, 44100 * 60), two = buf.numberOfChannels === 2, data = new Float32Array(two ? n * 2 : n);
  if (two) { data.set(buf.getChannelData(0).subarray(0, n)); data.set(buf.getChannelData(1).subarray(0, n), n); }
  else for (let c = 0; c < buf.numberOfChannels; c++) { const d = buf.getChannelData(c); for (let i = 0; i < n; i++) data[i] += d[i] / buf.numberOfChannels; }
  return { data, n, ch: two ? 2 : 1, length: buf.length };
}
// a sound into a place: this page keeps its copy, and the engine is sent it. back: the sound the place already names,
// found (a project's own folder, a kit's sounds, a missing one found), which is no step of undo (docs/M0-AUDIT.md 132)
function putSound(t, slot, data, name, ch = 1, back = false) {
  userSamples.set(t + ":" + slot, { t, slot, name, data: data.slice(), ch });
  keepSamples(); dirty = true;
  (back ? sendBack : send)("w_sample", t, slot, data, name, ch);
}
async function loadFile(file, asNew = false) {           // asNew: on a kit, as one more layer of the chosen pad
  if (!S || !file) return;
  if (/\.(fizzsnd|fizzlib)$/i.test(file.name)) {         // a sound of FIZZ's, or a library of them: FM TONE presets (docs/M0-AUDIT.md 102)
    if (!(await importLibrary(new Uint8Array(await file.arrayBuffer())))) say("THAT FILE HOLDS NO FIZZ SOUNDS. NOTHING WAS CHANGED.");
    return;
  }
  if (model && isZones(sel.t)) return zonesLoadFiles(sel.t, [file]);
  if (isInstrument(file.name)) return say("AN INSTRUMENT NEEDS ITS RECORDINGS TOO. LOAD ITS WHOLE FOLDER: MULTISAMPLE IN THE BROWSER, LOAD A FOLDER.");
  const T = tr(sel.t);
  if (T.type === 4) { say((names[sel.t] || "") + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST."); return; }
  if (T.type === 0 && !smpLike(T) && !wavesLike(model.tracks[sel.t])) { say("CHOOSE A SAMPLER OR KIT TRACK FIRST: " + (names[sel.t] || "") + " IS A SYNTH."); return; }
  try {
    const buf = await decodeSound(await file.arrayBuffer(), wavesLike(model.tracks[sel.t])), n = buf.n, data = buf.data, ch = buf.ch;
    if (T.type === 3) {                                // an audio track: into the chosen clip, which is made as long as the sound
      const t = sel.t, c = sel.c, at = audioPlace(t, c), nm2 = file.name.replace(/\.[^.]+$/, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23), steps = fitSteps(n / 44100);
      if (at < 0) { say((names[t] || "") + " HOLDS SIXTEEN SOUNDS, WHICH IS ALL IT CAN. EMPTY A CLIP FIRST."); return; }
      userSamples.set(t + ":" + at, { t, slot: at, name: nm2, data: data.slice(), ch });
      keepSamples(); dirty = true;
      send("w_sample", t, at, data, nm2, ch); send("w_audioclip", t, c, 0, at, 0); send("w_cliplen", t, c, steps);
      say("LOADED " + nm2 + " INTO CLIP " + (c + 1) + ": " + (n / 44100).toFixed(2) + " SECONDS, " + (steps >= 16 ? steps / 16 + (steps === 16 ? " BAR" : " BARS") : steps + " STEPS") + (buf.length > n ? ". ONLY ITS FIRST MINUTE WAS KEPT." : "."));
      return;
    }
    const name = file.name.replace(/\.[^.]+$/, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23);
    if (wavesLike(model.tracks[sel.t])) {             // WAVES: into one of its sixteen, which the oscillator last touched then reads as its table (docs/DEVICES-PLAN.md 5.3)
      const o = wvOsc, place = wvPlace(sel.t, o);
      userSamples.set(sel.t + ":" + place, { t: sel.t, slot: place, name, data: data.slice(), ch, rate: buf.rate || 0 });
      keepSamples(); dirty = true;
      send("w_sample", sel.t, place, data, name, ch, buf.rate || 0);
      wvSetTab(o, WVBUILT + place);
      say("LOADED " + name + " INTO SOUND " + (place + 1) + ": OSCILLATOR " + "AB"[o] + "'S TABLE, CUT INTO " + (par.get(64) && val(par.get(64)) ? "64 CYCLES AT ITS PITCH." : "FRAMES OF 2048 SAMPLES."));
      return;
    }
    const slot = T.type !== 2 ? poolSlot(sel.t) : asNew ? layNew(sel.t, curPad()) : curSlot(sel.t);       // a kit: the chosen pad's chosen layer, or one more layer on that pad
    if (slot < 0) return;
    userSamples.set(sel.t + ":" + slot, { t: sel.t, slot, name, data: data.slice(), ch });
    keepSamples(); dirty = true;
    send("w_sample", sel.t, slot, data, name, ch);
    say("LOADED " + name + (T.type === 2 ? " INTO " + slotWords(sel.t, slot) : "") + (ch === 2 ? ", IN STEREO" : ""));
  } catch (err) { say("COULD NOT READ " + file.name.toUpperCase().slice(0, 40)); }
}
let pickNew = false;                                    // the picker was opened for one more layer
picker.addEventListener("change", () => { loadFile(picker.files[0], pickNew); pickNew = false; picker.value = ""; });
addEventListener("dragover", (e) => e.preventDefault());
addEventListener("dragover", (e) => { if (S && view === "main") { const p = at(e); if (p.x !== mouse.x || p.y !== mouse.y) mouse = p; } });      // (so the folder a file is held over shows, as it does for a sound carried from a sampler)
addEventListener("drop", (e) => {
  e.preventDefault();
  const files = [...e.dataTransfer.files];
  if (S && view === "main" && files.length) { mouse = at(e); draw(now); if (!PHONE && ui.bopen && mouse.x < BWID && bcat === "SAMPLES") return filesToLib(files); }
  if (S && model && isZones(sel.t) && !/\.(fizzsnd|fizzlib)$/i.test(files[0] ? files[0].name : "")) return zonesLoadFiles(sel.t, files);
  if (S && model && isWaves(sel.t) && wvDropAt) for (const [dx, dy, dw, dh, o] of wvDropAt) if (mouse.x >= dx && mouse.x < dx + dw && mouse.y >= dy && mouse.y < dy + dh) wvOsc = o;      // let go on an oscillator: its table
  loadFile(files[0]);
});
// Sound files dropped from this computer on the browser's samples (docs/M0-AUDIT.md 120): copied into MY SAMPLES on
// the engine's host, the Move when that is where it is: into the folder shown, or the folder they are let go on. A
// WAV file goes as it is; any other this browser can read is written out as a WAV first. Nothing is written over.
async function filesToLib(files) {
  if (!LIBS[1].has) return say("THERE IS NO LIBRARY OF YOUR OWN SAMPLES TO COPY TO: THAT IS ON THE MOVE, OR ON A COMPUTER THAT RUNS THE ENGINE. CONNECT TO THE MOVE FIRST.");
  const folder = bplace === 1 ? (bfolderOver != null ? bfolderOver : bpath[1]) : "", sounds = files.filter((f) => /\.(wav|aif|aiff|aifc|mp3|m4a|flac|ogg)$/i.test(f.name));
  if (!sounds.length) return say("NO SOUND FILE AMONG WHAT WAS DROPPED: A WAV, AIFF, MP3, M4A, FLAC OR OGG FILE IS COPIED TO MY SAMPLES.");
  let done = 0, last = "", why = "";
  for (const [i, f] of sounds.entries()) {
    say("COPYING " + (i + 1) + " OF " + sounds.length + " TO MY SAMPLES ON " + libWhere().toUpperCase() + ": " + f.name.toUpperCase() + "...");
    try {
      let bytes = new Uint8Array(await f.arrayBuffer());
      if (!/\.wav$/i.test(f.name)) { const buf = await decodeSound(bytes.buffer); bytes = wavFloat(buf.data, 44100, buf.ch); }
      const base = fileName(f.name.replace(/\.[^.]+$/, "")) || "SOUND";
      let st = 409;
      for (let n = 1; n <= 20 && st === 409; n++) { const file = base + (n > 1 ? " " + n : "") + ".wav"; st = await libPost("put", (folder ? folder + "/" : "") + file, bytes); if (st === 200) last = file; }
      if (st === 200) done++; else why = st === 409 ? "TWENTY OF THAT NAME ARE THERE ALREADY." : libWhy(st);
    } catch { why = "IT COULD NOT BE READ."; }
  }
  libFresh();
  if (done) { ui.bopen = true; bplace = 1; bpath[1] = folder; bsel = bseek = "sample" + last.replace(/\.wav$/, "").toUpperCase(); keep(); }
  say((done ? "COPIED " + done + (done > 1 ? " SOUNDS" : " SOUND") + " TO MY SAMPLES ON " + libWhere().toUpperCase() + (folder ? ", IN " + folder.toUpperCase() : "") + "." : "NOTHING WAS COPIED.") + (done < sounds.length ? " " + (sounds.length - done) + " COULD NOT BE: " + why : ""));
}
const KEYS = "awsedftgyhujk";
let kbOct = 0;                                          // how many octaves off C3 the computer's keys play
addEventListener("keydown", (e) => { altHeld = e.altKey; cmdHeld = e.metaKey || e.ctrlKey; }, true);
addEventListener("keyup", (e) => { altHeld = e.altKey; cmdHeld = e.metaKey || e.ctrlKey; }, true);
addEventListener("keydown", (e) => {
  gest.begin();
  if ((e.metaKey || e.ctrlKey) && S && view === "main") {       // Command or Control: undo, redo, save
    const k = e.key.toLowerCase();
    if (k === "z") { e.preventDefault(); send("w_undo", e.shiftKey ? 1 : 0); resyncAt = performance.now() + 300; say(e.shiftKey ? "REDO" : "UNDO"); }
    else if (k === "s") { e.preventDefault(); saveProject(); }
    else if (k === "c" && !edit) { e.preventDefault(); copyChosen(); }
    else if (k === "v" && !edit) { e.preventDefault(); pasteChosen(); }
    else if (k === "r") {                               // rename, as in Live: the kit or preset of yours chosen in the browser if the pointer is there, else the track
      e.preventDefault();
      const b = mouse.x < BWID && browAt.get(bsel);
      if (b && b.it.rename) b.it.rename(); else if (b) say("ONLY A KIT OR A PRESET OF YOURS IS RENAMED HERE.");
      else if (arrange) rename(sel.t, 0, SY + HEAD + sel.t * ARH + ((ARH - HEAD) >> 1)); else rename(sel.t, Math.min(sel.t * CW, W - 88), SY);
    }
    return;
  }
  if (e.metaKey || e.ctrlKey || e.altKey) return;
  if (view === "boot") { if (e.key === "Enter" || e.key === " ") { e.preventDefault(); run(); } return; }
  if (!S) return;
  if (showMaster && e.key !== " ") return;
  if (e.key === " ") { e.preventDefault(); send("w_play", S.state[0] > 0 ? 0 : 1); return; }
  if ((e.key === "r" || e.key === "R") && !e.metaKey && !e.ctrlKey && !e.altKey && (tr(sel.t).type === 3 || recOn())) { e.preventDefault(); audioRec(); return; }      // on an audio track R records sound into the chosen clip
  if (focusKind === "browser" && !menu && ui.bopen && (e.key === "ArrowUp" || e.key === "ArrowDown" || e.key === "Enter")) { e.preventDefault(); browKey(e.key); return; }
  if (e.key === "Escape" && focusKind === "browser" && !menu && (kitHear || hearSrc)) { if (!kitTryCancel()) { hearStop(); say("STOPPED."); } return; }
  if (e.key === "Escape") { if (menu) menu = null; else if (askBox) { askBox = null; say("NOT DONE."); } else if (bakeWin) { bakeWin = null; say("NOT BAKED."); } else if (mapping) mapEnd(); else if (lockStep >= 0) { lockNone(); send("w_lockstep", sel.c, -1); say("NO STEP IS CHOSEN FOR LOCKS."); } return; }
  if ((e.key === "Delete" || e.key === "Backspace") && !arrange && gridFocus && focusKind === "clip") { e.preventDefault(); deleteClip(sel.t, sel.c); return; }      // the chosen clip, when the slots were what was last pressed
  if ((e.key === "Delete" || e.key === "Backspace") && arrange && selArr) { e.preventDefault(); send("w_arrdel", selArr.t, selArr.bar); selArr = null; return; }
  if ((e.key === "Delete" || e.key === "Backspace") && ui.tab === 1 && selNote && selNote.t === sel.t && selNote.c === sel.c && model) {      // the chosen note
    e.preventDefault();
    if (clipOf(model, sel.t, sel.c).notes.some((q) => q[0] === selNote.s && q[2] === selNote.p)) send("w_toggle", sel.t, sel.c, selNote.s, selNote.p);
    selNote = null;
    return;
  }
  if ((e.key === "Delete" || e.key === "Backspace") && seldev && ui.tab === 0 && !showMaster) {      // the chosen device, if it is an effect
    e.preventDefault();
    if (tr(sel.t).type === 2 && seldev === "sound" && laysOf(sel.t, curPad()).length > 1) { layRemove(sel.t, curPad(), curLay()); return; }      // one of a pad's several layers: that layer
    if (tr(sel.t).type === 2 && (seldev === "rack" || seldev === "sound")) { padEmpty(sel.t, curPad()); return; }      // a kit's chosen pad, as in Live's Drum Rack
    if (seldev === "sound" && tr(sel.t).type !== 4) { removeDevice(sel.t); return; }      // a synth, a sampler, the audio player: taken out whole, the track left empty (a Drum Rack: from its menu)
    if (seldev.startsWith("mfx")) { mfxRemove(sel.t, +seldev.slice(3)); return; }
    if (!seldev.startsWith("ins")) { say("ONLY AN INSTRUMENT OR AN EFFECT CAN BE TAKEN OUT. SWAP THIS ONE FOR ANOTHER WITH ITS SWAP BUTTON."); return; }
    send("w_insert", sel.t, +seldev.slice(3), 0); seldev = "";
    return;
  }
  // The arrows go by what is in hand (docs/M0-AUDIT.md 111). A step chosen for locks: left and right choose the one
  // before and after, so one step after another is locked without the mouse leaving the knob (Shift adds it to those
  // chosen). Else, in the session: the clip slot chosen moves with them, a track left and right, a slot up and down,
  // and Enter launches it, or stops it if it plays
  if (e.key.startsWith("Arrow") && lockStep >= 0 && (e.key === "ArrowLeft" || e.key === "ArrowRight")) {
    e.preventDefault();
    const len = S.steps[0] | S.steps[1] << 8, s2 = lockStep + (e.key === "ArrowRight" ? 1 : -1);
    if (s2 < 0 || s2 >= len) { say("STEP " + (lockStep + 1) + " IS THE " + (s2 < 0 ? "FIRST" : "LAST") + " OF THE CLIP."); return; }
    if (e.shiftKey) { if (!lockSet.has(s2)) lockPick(s2, true); else lockStep = s2; } else { lockNone(); lockPick(s2, false); }
    stepPg = s2 >> 4; pgFollow = false;
    send("w_lockstep", sel.c, lockStep);
    const nl = S.steps[4 + s2 * 4 + 3] | 0;
    say(lockSet.size > 1 ? lockWords() + " CHOSEN: A VALUE TURNED IS LOCKED ON EACH." : "STEP " + (s2 + 1) + " CHOSEN FOR LOCKS" + (nl ? ": IT HAS " + nl + (nl > 1 ? " LOCKS." : " LOCK.") : "."));
    return;
  }
  if (e.key.startsWith("Arrow") && !arrange && !menu && (focusKind === "clip" || focusKind === "track")) {
    e.preventDefault();
    const t2 = Math.max(0, Math.min(7, sel.t + (e.key === "ArrowRight" ? 1 : e.key === "ArrowLeft" ? -1 : 0))), c2 = Math.max(0, Math.min(7, sel.c + (e.key === "ArrowDown" ? 1 : e.key === "ArrowUp" ? -1 : 0)));
    if (t2 === sel.t && c2 === sel.c) return;
    select(t2, c2); focusKind = "clip"; gridFocus = true;
    const T2 = tr(t2), has = model && clipOf(model, t2, c2) && (clipOf(model, t2, c2).notes.length > 0 || T2.type === 3 && clipOf(model, t2, c2).au);
    say(trackName(t2) + ", " + ((cnames[t2] && cnames[t2][c2]) || "SLOT " + (c2 + 1)) + (T2.clip === c2 ? ", PLAYING. ENTER STOPS IT." : has ? ". ENTER LAUNCHES IT." : ", EMPTY. ENTER STOPS THE TRACK."));
    return;
  }
  if (e.key === "Enter" && !arrange && !menu && focusKind === "clip" && lockStep < 0) {
    e.preventDefault();
    const on = tr(sel.t).clip === sel.c;
    send("w_launch", sel.t, on ? -1 : sel.c);
    say(on ? trackName(sel.t) + " STOPS." : trackName(sel.t) + ": " + ((cnames[sel.t] && cnames[sel.t][sel.c]) || "SLOT " + (sel.c + 1)) + " LAUNCHED.");
    return;
  }
  if (e.key === "Tab") { e.preventDefault(); ui.tab = ui.tab ? 0 : 1; keep(); return; }      // the devices, or the clip's notes
  if (e.key === "F2") { e.preventDefault(); if (arrange) rename(sel.t, 0, SY + HEAD + sel.t * ARH + ((ARH - HEAD) >> 1)); else rename(sel.t, Math.min(sel.t * CW, W - 88), SY); return; }
  if ((e.key === "z" || e.key === "x") && !e.repeat) {   // Z and X: the computer's keys an octave down or up, as in Live
    kbOct = Math.max(-2, Math.min(3, kbOct + (e.key === "x" ? 1 : -1)));
    say("THE KEYS A TO K NOW PLAY FROM " + noteName(kbBase() + 12 * kbOct) + ". Z IS AN OCTAVE DOWN, X AN OCTAVE UP.");
    return;
  }
  if (e.key >= "1" && e.key <= "7" && !e.repeat && isStrum(sel.t) && par.get(16)) {      // STRUM: 1 to 7 fret the triad on that degree of the project's scale, as its chord pads do
    const T = model.tracks[sel.t], src = T.ssrc | 0, sroot = src === 2 ? T.sroot | 0 : S.state[13] | 0, ivs = src === 1 ? [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11] : SCALE_IV[src === 2 ? T.sscale | 0 : S.state[14] | 0] || SCALE_IV[0], d = +e.key - 1, n = ivs.length;      // the track's scale, as its pads read it (core/ctl.c c_strum_pad)
    if (d >= n) { say("THE SCALE HAS " + n + " NOTES."); return; }
    const at = (k) => ivs[(d + k) % n] + 12 * Math.floor((d + k) / n), r = at(0), t3 = at(2) - r, t5 = at(4) - r;
    const col = t3 !== 3 ? 0 : t5 === 6 ? 2 : 1, root = (sroot + r) % 12;
    setInt(2, par.get(16), 1 + root * 10 + col); say("CHORD " + stChordName(1 + root * 10 + col) + ".");
    return;
  }
  const i = KEYS.indexOf(e.key.toLowerCase());
  const code = e.code || e.key;
  if (i < 0 || e.repeat || held.has(code)) return;
  const kit = tr(sel.t).type === 2, pitch = (kit ? 36 + rackBank * 16 : kbBase() + 12 * kbOct) + i;      // a kit: the pads of the bank shown
  lastPitch = pitch;
  if (kit) send("w_padsel", sel.t, pitch - 36);
  held.set(code, [sel.t, pitch]);
  if (S.seq[sel.t] === 2) { dropNote(sel.t, pitch); return; }     // into the polygon
  trig = now;
  send("w_pad", sel.t, pitch, 100);
});
addEventListener("keyup", (e) => { const h = held.get(e.code || e.key); if (h) { held.delete(e.code || e.key); send("w_pad", h[0], h[1], 0); } });
addEventListener("resize", fit);
fit();
requestAnimationFrame(frame);
