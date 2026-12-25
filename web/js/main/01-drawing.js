// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Feverdream's page. One screen of chunky dots, drawn whole every frame from what the audio thread last sent. It fills
// the window: each dot is two points across where there is room, and never fewer than 640 x 400 dots. Every control registers the rectangle it was drawn in (hit), so the picture and the controls cannot
// disagree. The sound, the sequencer and the project live in fd.wasm (js/worklet.js).
import { FONT5 } from "./font5.js";
import { SILK } from "./silk.js";
import { FLAG_BACK, FLAG_CONT, busyClip, command, gesture, isClipEdit, sender } from "./cmds.js";
import { applyDelta, defShapeOf, fromSnapshot, noteWhy, SHAPE, SHAPE_PLAIN, shaped, shapeHere, shapeOf } from "./model.js";
import { glideOf, heardShape, nextChord, shapeBend, shapePress } from "./shape.js";
import { clipOf, derive, state as stateOf, stepsCut, stepsPut, stepsTake } from "./view.js";
import { FEVER_ARTS, FEVER_PALS, feverFrame, feverReady, feverScene, feverState, feverTick } from "./fever.js";
import { lightFrame, lightLook, lightState, lightTick } from "./lighthouse.js";
import { zoeFrame, zoeLook, zoeState, zoeSwatch, zoeTick } from "./zoetrope.js";
import { ZOE_LOOPS } from "./zoetab.js";
import { BK_SLOT, BK_SLOT_ALL, STEPSIGN, actIcon as bkIcon, beats as bkBeats, bkRead, bkReadAll, little as bkLittle, tank as bkTank } from "./brackish.js";
import { RXS, RX_SLOT, rxDial, rxFollow, rxLabel, rxOrder, rxPicture, rxRead } from "./badrec.js";
import { catalogFrom, chordName, find, locksOf, params, soundName, words as wordsOf } from "./devices.js";
import { RemotePort, findEngine } from "./remote.js";
import { Fm1Relay } from "./fm1relay.js";
import { prebuiltWhy, startEngine } from "./extdev.js";
import { hsName, IVNAME } from "./harmon.js";
import { pickPoint, Rope, seated } from "./qtpatch.js";
import { bundle, crc32, fileFor, isZip, nameOf, poolOf, refsOf, unbundle, unusedOf, unzip, wavFloat, wavHead, wavRead, zipParts, zonesSrc } from "./bundle.js";
import { bootScene } from "./boot.js";
import { AGENT, AGENT_ZAP, C64, FLOOR, GENIUS_BIG, GENIUS_HA, LIFT, ROBOT } from "./genius.js";
import { decode as instDecode, isInstrument, kindOf as instKind, labelOf as instLabel, resolve as instResolve, textOf as instText } from "./multi.js";
import { chainOf, fxRackText, kitKind, kitOf, libraryFrom, libraryZip, merge, presetInfo, presetOf, presetOfFx, sameName, tidy } from "./library.js";
// web/build.mjs writes version.js at each build; it is not kept in git, so a page served before any build still starts
// What the Info box says about each device (web/js/help.js, the help editor's file); a page served before any is made still starts
const HELP = (await import("./help.js").catch(() => ({ default: {} }))).default || {};
const helpText = (key) => (HELP.devices && HELP.devices[key]) || "";
// a device's help key: its kind's panel name in the catalog, or its name when it has no panel of its own (TREMOLO)
const catPanel = (d) => { const y = d && CAT && CAT.byType.get(d.type); return y ? y.panel || String(y.name || "").toLowerCase().replace(/[^a-z0-9]/g, "") : ""; };
const helpSummary = (key) => helpText(key).split("\n")[0];
// a help or a tip as one run of sentences: for the screen reader's line, the footer on a phone, and lists' tips
const helpFlat = (t) => !t ? "" : !String(t).includes("\n") ? String(t) : String(t).split("\n").map((l) => l.replace(/^#\s*/, "").replace(/^-\s*/, "").trim()).filter(Boolean).map((l) => /[.:;!?]$/.test(l) ? l : l + ".").join(" ");
const { COMMIT, VERSION, BETA = "" } = await import("./version.js").catch(() => ({ COMMIT: "unbuilt", VERSION: "unknown" }));
const BETAW = BETA ? "BETA " + BETA : "";                // "BETA 4", or "BETA 4+": beta 4 and changes made after it

let OX = 0;      // where the part being drawn starts, from the left
// The look (docs/DESIGN-LOOK.md): flat blocks of colour on dark panels. Every panel has an edge, a round corner and
// its name top left; a picture sits in a darker well; a thing that is off is a dark block, one that is on is a block
// of its track's colour, and white says now: the playhead, the chosen thing, what is under the pointer.
const INK = "#eae6d4", PAPER = "#0f1219", PANEL = "#1a1e2a", WELL = "#0b0d13", OFF = "#2c3242", REC = "#ef4b3f", LINE = "#2c3242", GREY = "#3a4256", DIM = "#9aa1b5";
// The tracks' eight colours, the Move's (core/model.c FD_TRACK_RGB): orange, amber, yellow, chartreuse, turquoise, sky,
// periwinkle, purple; track n's is colour n until it is given another. Everything in a track's colour asks tcol for it (docs/M0-AUDIT.md 558)
const PAL = ["#ff6e14", "#ffaa00", "#ffe61e", "#96eb28", "#1edcbe", "#3caaff", "#8282ff", "#b45aff"], COLN = ["ORANGE", "AMBER", "YELLOW", "CHARTREUSE", "TURQUOISE", "SKY", "PERIWINKLE", "PURPLE"];
const ownCol = (t) => (model && model.tracks && model.tracks[t] ? model.tracks[t].col : undefined), tcol = (t) => PAL[ownCol(t) ?? t];      // (a track's "col" is there only when it is not its default: 559)
const ZPAL = ["#f07a28", "#f2d22e", "#4bd26b", "#2cc6d2", "#4c8df6", "#9b7bff", "#f25fa7", "#a8d24b"];      // the ZONES panel's groups and its frames: no track's colour
const ACC = { top: "#f07a28", browser: "#2cc6d2", dev: "#2cc6d2", clip: "#f2d22e", fx: "#f07a28", mix: "#4bd26b", ok: "#4bd26b", warn: "#f2d22e" };
let FG = INK;                                           // what a shape is drawn in when it names no colour: a device's own colour while its picture is drawn
function inkTo(c) { const was = FG; FG = c; return was; }      // const was = inkTo(c) ... inkTo(was): it answers what it was, to put back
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

let t0 = performance.now();
let zHandAt = -1e9;
let lastSet = null;      // the last value turned: { t, dv, id }
let sel = { t: 0, c: 0 };
let clip = null;                                        // the part of the screen being drawn in, a list that scrolls or a rack: what is outside it cannot be pressed. null: the whole of it
function clipTo(r) { const was = clip; clip = r; return was; }      // as inkTo

let shut = {}, lastPitch = 48, lockStep = -1, showMaster = false;
let trig = 0;                                           // when a note was last heard: the pictures' playheads start from it
function noteIs(p) { lastPitch = p; }                   // the note the next step gets, and a kit's lane: chosen, not heard
function noteFlash(at = now) { trig = at; }
function notePlayed(p) { noteIs(p); noteFlash(); }      // chosen and heard
function lockLast(s) { lockStep = s; }                  // one of the chosen steps made the one whose locks the knobs show
function originTo(x) { OX = x; }                        // where the part being drawn starts, from the left
let strip = -1;                                         // the strip the lower part is (showMaster then), else -1
let SQS = -1;                                           // the strip whose steps and SEQ are shown, else -1 (05-session.js, "A strip sequences as a track does")
function stripShown(s) { strip = s; showMaster = true; SQS = s; }      // (its steps with it, as select: T4, 318)
function stepsOwner() { SQS = showMaster && strip >= 0 ? strip : -1; }
// The lists of devices and their presets. These are what the page shows before the engine's catalog arrives; the
// catalog (js/devices.js) then replaces them, so a device added to the engine is listed here without a line of this file.
let FXNAME = ["DELAY", "REVERB", "CHORUS", "MASTER"];
let ret = [0, 1];                                       // what return A and return B hold: 0 the delay, 1 the reverb, 2 the chorus
const retName = (b) => { const y = retDev[b] && CAT && CAT.byType.get(retDev[b].type); return y ? y.name : FXNAME[ret[b]]; };
const sendName = (label) => label === "SEND A" ? retName(0) : label === "SEND B" ? retName(1) : label;     // a send is called by what its return holds
const NOTES = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"], noteName = (n) => NOTES[n % 12] + (Math.floor(n / 12) - 1);
const held = new Map();
// how the user has the page laid out: kept in this browser
const ui = { bw: 150, bopen: true, mixH: null, botH: 212, tab: 0, lanes: [0, 1, 2], ptab: 0 };
const LANES = ["VELOCITY", "CHANCE", "CONDITION", "RATCHET", "FUNCTION", "FN AMOUNT"];
const SXLANES = [1, 2, 4, 5];                            // a return's lower lanes: what its step has (no velocity, no ratchet: the design session, 272)
const FRESH = new URLSearchParams(location.search).has("fresh");       // a look that leaves no trace: nothing is read from this browser or kept in it, the layout included
if (!FRESH) try { Object.assign(ui, JSON.parse(localStorage.getItem("fd.ui") || "{}")); } catch {}
if (ui.bcat === "CHAINS") ui.bcat = "RACKS";         // (the browser's CHAINS are RACKS since docs/DEVICES-PLAN.md 1.3)
if (!Array.isArray(ui.lanes) || ui.lanes.length !== 3) ui.lanes = [0, 1, 2];
delete ui.abwd;                                         // (a page opened: the arranger's zoom is the project's step, 513)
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
const fitw = (s, w, k = 1) => { const was = s = String(s); while (s && tw(s, k) >= w) s = s.slice(0, -1); if (fitCut && s !== was) fitCut.push(was + ">" + s); return s; };      // words, as many of their letters as go in a width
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
  const hue = c !== INK ? c : FG !== INK ? FG : tcol(sel.t), q = Math.round(Math.max(0, Math.min(1, v)) * 54), key = hue + (c === INK ? "i" : "h") + q + ":" + n;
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
  const q = { ...o, x: x + OX, y, w, h }, mp = o && o.menu && o.menu.par;
  if (mp) {                                             // a value's key or list (pmenu): its lock is said in its help, and Alt-click takes it off the chosen step, as on a knob
    q.par = mp; q.pdv = o.menu.dv;                      // (the value it is, for Touch: held while pressed, 529)
    if (typeof q.tip === "string") q.tip += lockTipOf(mp, "Set it");
    if (typeof q.click === "function") { const f = q.click, dv = o.menu.dv; q.click = (...a) => (altHeld && lockStep >= 0 && mp.lock === 2 ? unlockPar(dv, mp) : f(...a)); }
  }
  if (OX) {                                             // what it does, done with the OX it was drawn with: by the time it is clicked or dragged, drawing has put OX back to 0
    const ox = OX;
    for (const k of ["click", "menu", "drag", "start", "end", "dbl"]) if (typeof q[k] === "function") { const f = q[k]; q[k] = (...a) => { const was = OX; OX = ox; try { return f(...a); } finally { OX = was; } }; }
  }
  hits.push(q);
  // While something is dragged the pointer is its alone: nothing else it passes over lights, and what is held stays
  // lit where it was pressed. (A thing carried to be dropped somewhere is the exception: where it would land shows.)
  const m = drag && drag.p && drag.r && !drag.r.drop && !carry ? drag.p : mouse, mx = m.x - OX;
  return mx >= x && mx < x + w && m.y >= y && m.y < y + h;
}
// A handle that resizes a part of the page (docs/M0-AUDIT.md 60). It is a hit like any other, but it lies over
// everything drawn in the frame, whatever was drawn after it: a handle that other things covered in part was a few
// dots wide in places, and the pointer flickered between its two shapes as the hand crossed in and out.
function grip(x, y, w, h, o) {
  grips.push({ ...o, x: x + OX, y, w, h });
  const mx = mouse.x - OX;
  return mx >= x && mx < x + w && mouse.y >= y && mouse.y < y + h;
}
// A bar that scrolls, down the right of what it moves or along under it (790). On a screen for fingers it is as wide as one, and the whole of it is
// pressed; elsewhere it is a thin mark, and a mouse has a few dots more than it shows. A press beside the grip brings it there, a drag carries it.
// at, seen, all: the first thing shown, how many are, how many there are; set(at) moves it, by parts of one
let bigBars = navigator.maxTouchPoints > 0;             // (a screen that takes fingers: always wide there, so nothing moves about between a finger and a mouse)
const BARW = () => (bigBars ? 18 : 7);                  // the room it takes; its grip is drawn 3 dots wide, or 12
function scrollBar(x, y, len, down, at, seen, all, set, c, tip) {
  const bw = BARW(), grip = Math.min(len, Math.max(bigBars ? 24 : 6, Math.round(len * seen / all))), most = Math.max(0.001, all - seen), run = Math.max(1, len - grip), from = Math.round(Math.min(1, at / most) * run), th = bigBars ? 12 : 3, in0 = bigBars ? 3 : 2;
  const over = hit(x, y, down ? bw : len, down ? len : bw, { tip, own: true, cursor: down ? "ns-resize" : "ew-resize",
    start: (p) => { const q = (down ? p.y - y : p.x - OX - x) - from; if (q >= 0 && q < grip) return at; const v = Math.max(0, Math.min(most, (from + q - grip / 2) / run * most)); set(v); return v; },
    drag: (d, v0) => set(Math.max(0, Math.min(most, v0 + (down ? d.dy : d.dx) / run * most))) }), k = over && !menu ? INK : c;
  if (bigBars) { if (down) { fillr(x + in0, y, th, len, WELL); fillr(x + in0, y + from, th, grip, k); } else { fillr(x, y + in0, len, th, WELL); fillr(x + from, y + in0, grip, th, k); } }
  else if (down) { rect(x + in0, y, th, len, WELL); rect(x + in0, y + from, th, grip, k); } else { rect(x, y + in0, len, th, WELL); rect(x + from, y + in0, grip, th, k); }
}
// Is that edge lit: the pointer over it with nothing held, or the edge itself dragged, wherever the drag has taken it (714)
const edgeOn = (over, id) => (drag ? drag.r.id === id : over && !menu);
// A value's lock, shown (docs/M0-AUDIT.md 167; the owner: "If I lock a button or enum it needs to visually communicate
// that it is locked", and of a knob with no step chosen: "no visual communication to say that a knob has a lock on one
// of the steps in the current clip"). One sign for every kind of control, a square four dots a side in the track's
// colour: FILLED, the value shown is a lock's (the chosen step's, or the one playing now); HOLLOW, it is locked on
// some step of this clip and what is shown is where it stands. A knob has it beside it, a slider at its top, a key or
// a list in its top right corner (lit: on a lit key, where it has a corner of the paper's colour under it)
// The sign is faint (168; the owner: "a different color when I don't have a step selected ... so it doesn't pop out",
// and then "when I have a step selected, the parameter lock icon should remain faint unless it has a lock on the
// selected step"): full colour says one thing only, this value is locked on the step chosen.
let LOCK_FAINT = 0.3;                                 // how much of the sign's colour is left with no step chosen
function lockSign(p, x, y, lit = false) {
  if (!p || !p.lock) return;
  const c = tcol(sel.t), any = p.lock === 2 || (p.at && p.at.length);
  if (!any) return;
  if (lit) rect(x - 1, y, 5, 5, PAPER);                 // (on a lit key: the same sign, on a corner of the paper's colour)
  if (lockStep < 0 || p.lock !== 2) g.globalAlpha = LOCK_FAINT;       // faint, there without standing out, but for a lock on the chosen step (168)
  if (p.lock === 2) rect(x, y, 4, 4, c);
  else rect(x, y, 4, 1, c), rect(x, y + 3, 4, 1, c), rect(x, y + 1, 1, 2, c), rect(x + 3, y + 1, 1, 2, c);     // (no dot drawn twice: it is see-through)
  g.globalAlpha = 1;
}
// .. and said, in a control's help: how (what is done to it to lock it: "Turn it", "Set it")
function lockTipOf(p, how) {
  if (!p || !p.lock) return "";
  const at = (p.at || []).map((s) => s + 1), cut = at.slice(0, 8), more = at.length - cut.length;
  const list = !at.length ? "" : (cut.length > 1 ? "steps " + cut.slice(0, -1).join(", ") + (more ? ", " + cut[cut.length - 1] + " and " + more + " more" : " and " + cut[cut.length - 1]) : "step " + cut[0]);
  if (lockStep >= 0) return "\n# LOCK\n" + (p.lock === 2 ? "- Locked on step " + (lockStep + 1) + ": Alt-click or REMOVE LOCK takes it off" : "- " + how + " to lock it on step " + (lockStep + 1)) + (at.length > (p.lock === 2 ? 1 : 0) ? "\n- Locked in this clip on " + list : "");
  return list ? "\n# LOCK\n- Locked on " + list + " of this clip. Choose a step to see or change its lock" : "";
}
// a key's or a list's right-click list, which also says whose control it is: hit and button show and say its lock from that
const pmenu = (dv, p) => { const f = (pt) => modWithMenu(dv, p, pt); f.par = p; f.dv = dv; return f; };
const LATW = ["NOW", "BEAT", "BAR"], LATL = ["AT ONCE", "NEXT BEAT", "NEXT BAR"];      // the project's LAUNCH AT, on its button and in its list
function button(x, y, w, h, label, on, o, c = INK) {
  const over = hit(x, y, w, h, o), hue = c === INK ? ACC.top : c, ink = on ? PAPER : c === INK ? INK : hue;
  fillr(x, y, w, h, on ? hue : OFF);
  if (over) box(x, y, w, h, INK);
  if (typeof label === "function") label(ink); else text(x + ((w - tw(label)) >> 1), y + ((h - 7) >> 1), label, ink);
  const mp = o && o.menu && o.menu.par;                 // a value's key: the lit one of a row carries the sign; a switch carries it lit or not
  if (mp && (on || mp.kind === 3)) lockSign(mp, x + w - 4, y, on);
  return over;
}
// commands that change nothing worth keeping: playing, choosing, listening
const KIT_HEAR_OK = new Set(["w_kitload", "w_kittryback", "w_mute", "w_solo"]);     // (w_kitload: the kit being heard put on; an effects rack loaded is a change, which keeps it: BETA-18-REVIEW-2 T6, 320)     // what may be sent to a track while a kit is heard on it and leave it only heard (docs/M0-AUDIT.md 134)
const QUIET = new Set(["w_play", "w_pad", "w_padsel", "w_launch", "w_press", "w_fill", "w_scene", "w_stopall", "w_arrseek", "w_arrmode", "w_mark", "w_lockstep", "w_rec", "w_audiorec", "w_padrec", "w_midiin", "w_tracksel", "w_devsel", "w_expr", "w_preview"]);
// Where the engine is. A page served by an engine's own host (the Move, or a headless one on a desk) controls that
// engine over a socket; a page served as plain files runs the engine itself, in this browser. ?local forces the latter.
let engine = null;      // { host: "move" | "desk" } once the server has said so
if (!new URLSearchParams(location.search).has("local")) findEngine().then((e) => { engine = e; libProbe(!e); });
const engineName = () => engine ? (engine.host === "move" ? "THE MOVE" : "THE DESK HOST") : "THIS BROWSER";
const utf8 = new TextDecoder();
// Every command the page posts has an id, a counter from 1 that wraps at 2^32, which the engine gives back in the command's answer
// ({ answer: { id, ok, code, result, rev, words } }, js/worklet.js and js/remote.js). `pending` holds what was sent under each id
// until its answer comes (docs/REFACTOR-SPEC.md, phase 1)
let cmdSeq = 0, sentId = 0;                             // sentId: the id of the newest command posted
const pending = new Map();                              // id -> { name, k, f }
const nextId = () => (cmdSeq = (cmdSeq + 1) >>> 0) || (cmdSeq = 1);
const FD_OK = 0, FD_E_REFUSED = 1, FD_E_REC_BUSY = 2, FD_E_KIT_STAYS = 3, FD_E_NO_ENGINE = 4, FD_E_NOT_ANSWERING = 5;      // core/cmd.h's codes
const gest = gesture();                                 // which clips the press or key in hand has already changed: the first change of each is a step for undo
// The steps chosen for locks (docs/M0-AUDIT.md 92). One is chosen by holding a step or by its tab; a click with Shift,
// Cmd or Ctrl adds another, or takes one out. A value turned is locked on every one of them: lockStep is the last
// chosen, whose locks the knobs show
const lockSet = new Set();
function lockPick(s, add) {
  stepsHeld = true;                                     // (every way a step is chosen comes through here: the strip under the rack, the lanes, the large view, the arrow keys. Seen: only the numbers' row said so, and Cmd+X after any other cut nothing)
  if (!add) { const same = lockSet.size === 1 && lockSet.has(s); lockSet.clear(); if (!same) lockSet.add(s); lockStep = same ? -1 : s; return !same; }
  if (lockSet.has(s)) { lockSet.delete(s); lockStep = lockSet.size ? [...lockSet].pop() : -1; return false; }
  lockSet.add(s); lockStep = s; return true;
}
function lockNone() { lockSet.clear(); lockStep = -1; }
// Steps were what was last chosen, not a device: Cmd+C, Cmd+X and Delete mean them (docs/M0-AUDIT.md 164). A device's
// header or body pressed after takes it back; so does Escape, which lets the steps go
let stepsHeld = false;
function stepsLetGo() { stepsHeld = false; }
const stepsOn = () => stepsHeld && lockSet.size > 0 && ui.tab === 0 && (focusKind === "device" || bigOver());     // (the large view lies over the session: steps chosen in it are still the steps)
const lockWords = () => { const a = [...lockSet].sort((p, q) => p - q).map((s) => s + 1); return a.length > 1 ? "STEPS " + a.slice(0, -1).join(", ") + " AND " + a[a.length - 1] : "STEP " + (a[0] || 0); };
const send = (f, ...a) => {
  if (f === "w_set") lastSet = { t: a[0], dv: a[1], id: a[2] };      // the last value turned: the first row of ADD A LANE
  if ((f === "w_set" || f === "w_unlock") && lockSet.size > 1 && !send.each) {      // several steps chosen: the same lock on each
    const last = lockStep;
    send.each = true;
    for (const s of [...lockSet].sort((p, q) => p - q)) { lockStep = s; send(f, ...a); }
    send.each = false; lockStep = last;
    return;
  }
  return send1(f, ...a);      // (false: not sent, its clip being recorded into, 474)
};
// A sound this page kept, given back to its engine where it was: no change, so no step of undo (docs/M0-AUDIT.md 132)
function sendBack(f, ...a) {
  const m = node && command(f, a, { sel, inst: instOf });
  if (!m) return;
  const { t, c, dv, pad, a: ka, b, d, v } = m.k, id = nextId();
  pending.set(id, { name: m.name, k: m.k, f });
  node.port.postMessage({ id, name: m.name, k: { t, c, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: FLAG_CONT | FLAG_BACK }, m.blob ? [m.blob.buffer] : []);
}
// `ownTo` kept true to the project at every change of the page's copy (docs/M0-AUDIT.md 367): let go when its item is gone, plays another
// clip, or was seen as its own and is linked again (an undo took the making away); so an item laid again at the same bar is made its own afresh
function ownFollow() {
  if (!proj.ownTo || !model || !model.tracks[proj.ownTo.t]) return;
  const its = model.tracks[proj.ownTo.t].items || [];
  let clip = -1;
  for (let i = 0; i < its.length; i += 4) if (its[i] === proj.ownTo.at) { clip = its[i + 2]; break; }
  if (clip === proj.ownTo.to) proj.ownTo.seen = true;
  else if (clip < 0 || proj.ownTo.seen || clip !== proj.ownTo.from) proj.ownTo = null;
}
const SXE = new Set(["w_toggle", "w_noteput", "w_notedel", "w_stepclear", "w_noteedit", "w_trig", "w_stepunset", "w_lockput", "w_lockdel", "w_lockcarry", "w_clipspan", "w_cliploop", "w_mark", "w_lanemode", "w_launch", "w_press", "w_cliplaunch", "w_cliplen", "w_clipname", "w_clipop", "w_clipcopy", "w_clipmove", "w_cliphold", "w_clipput", "w_trackcopy", "w_tool", "w_fn", "w_kitload"]);     // a strip's step by the track's own commands, on the strip's address 8 + s, as the engine takes them (255, 266)
const send1 = (f, ...a) => {
  if (SQS >= 0 && SXMM.has(f) && a[0] === sel.t) a = [8 + SQS, ...a.slice(1)];     // a strip's macros, mappings and modulators (248)
  else if (SXE.has(f) && typeof a[0] === "number" && a[0] < 0 && a[0] >= -3) { a = [8 + (-1 - a[0]), ...a.slice(1)]; if ((f === "w_clipcopy" || f === "w_clipmove") && a[2] < 0 && a[2] >= -3) a[2] = 8 + (-1 - a[2]); if (f === "w_trackcopy" && a[1] < 0 && a[1] >= -3) a[1] = 8 + (-1 - a[1]); if (f === "w_tool") a[3] = a[2] === 0 || a[2] === 4 || a[2] === 5 ? 60 : -1; }     // (a SEQ tool: the track's STEP_TOOL on its address, its steps one row at the pitch they are put at: 278)     // (no translation into the strip's own commands: the track's, 266)
  else if (f !== "w_sstep" && f !== "w_sclip" && f !== "w_slock" && f !== "w_sunlock" && typeof a[0] === "number" && a[0] < 0 && SXF.has(f) && sxSend(f, a)) return;     // a strip's step (244)
  if (f === "w_set" && SQS >= 0 && lockStep >= 0 && sxDv(SQS, a[1])) { send1("w_slock", SQS, lockStep, a[1], a[2], a[3]); return; }     // a strip's step chosen and its knob turned: a lock there (244)
  let noRec = false;
  if (f === "w_set" && recArmed()) {
    const t = recRow(a[1]);
    if (!drag && !handSets) noRec = !(arrWriting() && (a[1] === 3 || a[1] === 51 - t)) && !laneTwice(a[1], a[2], t);     // a click, a list, a double click: nothing is held, so the value is set and stays (it went back at the next let-go, 815); but the mixer's is written with the session, and a knob pressed twice into its lane, which its press has begun
    else if (t < 0 && ui.arm !== false) {               // a return's or the master's value turned, no step of it chosen: into its lane, or a lock on the step that plays, in its own clip; else not recorded, and never into the track's clip (as on the Move, 258; 266; 815)
      const at = recWhere(a[1], { id: a[2], label: "", lock: 1 }, t)[0];
      if (at === "lock") { send1("w_slock", -1 - t, -1, a[1], a[2], a[3]); return; }
      noRec = at !== "lane";
    }
  }
  if (!node) return;
  if (f === "w_lockstep") return;                       // which step is chosen for locking is the page's own business: the lock rides in each command
  if (f === "w_mark") { if (!drag) gest.begin(); return; }
  if ((f === "w_pad" && a[2] > 0) || (f === "w_midiin" && (a[1] & 0xf0) === 0x90 && a[3] > 0)) zHandAt = performance.now();     // a note played by hand: ZONES' chosen zone follows it (zonesFollow)
  const m = command(f, a, { lock: { t: loT(), c: loC(), step: lockStep }, sel, inst: instOf, arm: !noRec && ui.arm !== false, au: (q) => q >= 0 && q < 8 && tr(q).type === 3 });     // (the chosen step's owner, the lane owner: a return's step locks only the return's values, BETA-18-REVIEW-2 R3, 306)        // the call as a command (js/cmds.js): what it means is all in the record
  if (!m) return;
  { const t0 = m.k.t, i0 = !model || !(t0 >= 0 && t0 < 8) ? -1 : m.k.c >= 0 && m.k.c < 16 ? m.k.c : model.tracks[t0].clip | 0;     // the page's copy of its clip; with no session clip named, the track's chosen one (503)
    const bc = busyClip(m.name, m.k, i0 >= 0 ? { ...clipOf(model, t0, i0), i: i0 } : null); if (bc >= 0 && recSlot(m.k.t, bc)) { recBusy(m.k.t, bc); return false; } }     // (its clip being recorded into: not sent, 474)
  let flags = null;
  const auEdit = m.k.t >= 0 && m.k.t < 8 && tr(m.k.t).type === 3 && (m.name === "AUDIO_CLIP" || (m.name === "PARAM_SET" && m.k.dv === 2));      // an audio clip's stretch or its LOOP, from the device as from the clip's editor (574)
  if (arrange && (auEdit || (ui.tab === 1 && isClipEdit(m.name, m.k))) && m.k.c >= 0 && m.k.c < 16) {      // the first change to a linked item's notes, opened from the timeline: it becomes its own (the arranger's notes 1), one step of undo with the change
    const it = arrChosen();
    if (proj.ownTo && (!it || it.t !== proj.ownTo.t || it.at !== proj.ownTo.at)) proj.ownTo = null;
    if (proj.ownTo && proj.ownTo.t === m.k.t && proj.ownTo.from === m.k.c) m.k.c = proj.ownTo.to, flags = FLAG_CONT;
    else if (it && !it.own && it.t === m.k.t && it.clip === m.k.c) {
      const k = arrMakeOwn(it.t, it, true);
      if (k >= 0) { proj.ownTo = { t: it.t, at: it.at, from: it.clip, to: k }; m.k.c = k; flags = FLAG_CONT; gest.see(it.t, k); if (loopDrag && loopDrag.t === it.t && loopDrag.c === it.clip) loopDrag.c = k; /* (a loop mark held: its drag and its edge hold follow the item to its own clip, BETA-18-REVIEW-6 S12) */ say(clipName(it.t, it.clip) + " ON THE TIMELINE IS NOW ITS OWN CLIP."); }
    }
  }
  const { t, c, dv, pad, a: ka, b, d, v } = m.k, id = sentId = nextId();
  pending.set(id, { name: m.name, k: m.k, f });
  node.port.postMessage({ id, name: m.name, k: { t, c, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: flags ?? gest.flags(m.name, m.k) }, m.blob ? [m.blob.buffer] : []);
  if (QUIET.has(f)) return;
  if (proj.kitTry && t === proj.kitTry.t && !(KIT_HEAR_OK.has(f) && !(f === "w_kitload" && a[4])) && !(m.name === "PARAM_SET" && [0, 1, 2].some((q) => sxDv(q, dv)))) { const k = proj.kitTry; kitTryEnd(true); say("KIT " + k.name + " KEPT ON " + trackName(t) + ": IT WAS CHANGED. UNDO BRINGS BACK THE PADS IT HAD."); }      // a kit being heard, changed: it is kept (docs/M0-AUDIT.md 134); a return's or the master's value, sent on the chosen track's address, is not the kit track's (305)
  keepSoon();                                         // kept in this browser a moment later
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
  if (t !== sel.t || c !== sel.c || showMaster) { lockNone(); send("w_lockstep", c, -1); }     // (and from a strip to a track: its chosen steps are the strip's, as a track's are its own, 269)
  if (t !== sel.t || showMaster) deviceLetGo();          // (a return's device chosen is not the track's: 297)
  showMaster = false; strip = -1; SQS = -1;            // (the steps' and modulators' owner with it, not a frame later: BETA-18-REVIEW-2 T4, 318)
  if (t !== sel.t && kit && model && model.tracks[t]) layChoose(t, model.tracks[t].pad | 0, model.tracks[t].laysel | 0);      // the layer that track's pad shows
  if (model && S && t < 8 && tr(t).type === 3) auUsed(t, c);
  sel = { t, c };
  node && node.port.postMessage({ sel: { ...sel, wa: wz.a, wb: wz.a > 0 || wz.b < 1 ? wz.b : 0, wp: wz.wp | 0 } });
}
// the hidden track's chosen clip changed while a return or the master is shown (BETA-18-REVIEW-6 S5): taken up, and nothing of what is shown changes
function selHidden(t, c) {
  if (t === sel.t && c === sel.c) return;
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
// An undo or redo (the project come whole) never moves the choice off a timeline item's own clip still in the project (459): the clip the chosen
// item plays when the choice was that item's clip (its own, or, the making undone, its linked one, and back by a redo); else an own clip still
// there; else the project's choice. The mark itself follows the item (pickFollow). A project opened or made new chooses afresh (select(0, 0))
let selArrClip = -1;                                    // the clip the chosen timeline item played at the last look
function itemClipNow(t, at) { const its = (model && model.tracks[t] && model.tracks[t].items) || []; for (let i = 0; i < its.length; i += 4) if (its[i] === at) return its[i + 2]; return -1; }
function keepChoice(t, mc) {
  if (sel.t !== t) return mc;
  const sa = typeof proj === "undefined" ? null : proj.selArr;      // (web/test.mjs runs selSync alone, without the timeline)
  if (sa && sa.t === t && sel.c === selArrClip) { const c2 = itemClipNow(t, sa.at); if (c2 >= 0) return c2; }
  if (sel.c >= 16 && (model.tracks[t].clips || []).some((q) => q.i === sel.c)) return sel.c;
  return mc;
}
function selSync() {
  if (!model || !S) return;
  if (!syn || syn.of !== model) syn = { of: model, t: sel.t, tw: 0, dev: {}, dw: {}, own: {}, pad: {}, pw: {}, lay: {}, lw: {}, c: Object.fromEntries(model.tracks.map((k, i) => [i, k.clip | 0])), cw: {}, first: true };
  // A choice made here is sent, and takes a moment to come back in the page's copy of the project. Until it has (or a
  // second and a half have gone by), what the copy says is the old choice, not somebody else's new one: it is not taken up
  const at = performance.now(), mine = (until) => at < until;
  const mt = model.trk | 0;
  if (sel.t !== syn.t) { send("w_tracksel", sel.t); syn.t = sel.t; syn.tw = at + 1500; }
  else if (mt === syn.t) syn.tw = 0;
  else if (!mine(syn.tw) && mt < model.tracks.length) { syn.t = mt; select(mt, model.tracks[mt].clip | 0); syn.c[mt] = sel.c; syn.cw[mt] = 0; }
  const t = sel.t, T = model.tracks[t];
  // each track's chosen clip, the same way: the one the Move shows, and whose steps the sequencer shows here
  { const mc = T.clip | 0;
    if (syn.first) { syn.first = false; syn.c[t] = mc; const want = keepChoice(t, mc); if (sel.c !== want) { if (showMaster && strip >= 0) selHidden(t, want); else select(t, want); } }      // a project come anew (every undo or redo sends it whole): its choice is taken up, but never off an item's own clip still there (459); a return shown stays shown (430)
    else if (sel.c >= 0 && sel.c < 16 && sel.c !== syn.c[t]) { send("w_clipsel", t, sel.c);      // (an own clip is in no session slot: the chosen one stays)
      syn.c[t] = sel.c; syn.cw[t] = at + 1500; }
    else if (mc === syn.c[t]) syn.cw[t] = 0;
    else if (!mine(syn.cw[t] || 0)) { syn.c[t] = mc; if (showMaster && strip >= 0) selHidden(t, mc); else select(t, mc); }      // (a return shown: the hidden track's choice taken up out of sight, BETA-18-REVIEW-6 S5)
    selArrClip = typeof proj !== "undefined" && proj.selArr && proj.selArr.t === t ? itemClipNow(t, proj.selArr.at) : -1; }
  if (!showMaster) {
    const md = T.dev === undefined ? 1 : T.dev | 0, code = devCode(seldev);
    // (the Move on a box this page has none of, its MACROS or a modulator: this page stays where it is, and what it has chosen
    // is not sent as a choice until it is another: it took the Move's wheel off that box, docs/M0-AUDIT.md 203)
    if (code >= 0 && code !== syn.dev[t] && code !== syn.own[t]) { send("w_devsel", t, code); syn.dev[t] = code; syn.dw[t] = at + 1500; delete syn.own[t]; }
    else if (md === syn.dev[t]) syn.dw[t] = 0;
    else if (!mine(syn.dw[t] || 0)) { syn.dev[t] = md; const key = devKey(t, md); if (key) delete syn.own[t]; else syn.own[t] = code; if (key && devCode(seldev) !== md) chooseDevice(key); }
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
