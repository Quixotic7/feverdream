// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---------------------------------------------------------------- the session: tracks, clips, scenes, mixer
const HEAD = 14, NROW = 8, MAXROW = 16, NGRID = NROW + 2, TABH = 12, STRIPH = 30, STAT = 14;     // at least eight rows of clips, a slot under them that adds a row, and at the foot the row that stops
// The rows of clips. A project has sixteen to a track; the page shows eight, more when asked (the slot under the last
// scene) and always enough for every clip that holds something and for the chosen one. When they do not all fit
// they scroll, and the row that stops stays where it is: at the foot of the columns, just above the meters.
let ROWS = NROW, VIS = NROW, rowTop = 0, STOPY = 0, rowSeen = -1, rowAcc = 0;
const rowY = (k) => SY + HEAD + (k - rowTop) * ROW;
const rowShown = (k) => k >= rowTop && k < rowTop + VIS;
function rowsWanted() {                                  // every row a track, a return or the master uses, and the shown clip's (BETA-18-REVIEW-3 V5, 333)
  let n = Math.max(NROW, ui.rows | 0, sel.c + 1, shownC() + 1);
  if (S) for (let t = stripsOn() ? -3 : 0; t < 8; t++) { const u = tr(t).used; if (u) n = Math.max(n, 32 - Math.clz32(u)); }     // (the returns' and the master's rows only while MST shows them: BETA-18-REVIEW-4 Z6, 347)
  return Math.min(MAXROW, n);
}
function showRow(k) { if (k < rowTop) rowTop = k; else if (k >= rowTop + VIS) rowTop = k - VIS + 1; rowTop = Math.max(0, rowTop); }
let BOT = 0;      // where the lower part ends
let CW = 68, SCW = 96, ROW = 13, MIXH = 44, MIXY = 0, TABY = 0, BARY = 0, STRIPY = 0, IOH = 0;
function lowerAt(tab, bar = BARY, foot = STRIPY) { TABY = tab; BARY = bar; STRIPY = foot; }      // its tab row, its devices or clip, and the strip of steps under them
function footAt(y) { BOT = y; }
// Where things go in the part right of the browser, W wide. From the bottom: the status line, then the lower part
// (devices or the clip editor) under its tab row, whose height is the user's (ui.botH); above it the mixer, whose
// height is the user's too (ui.mixH) or, left alone, whatever the clips do not need; the clips take the rest.
function layout() {
  const bottom = H - STAT - keysH(), top = SY + HEAD, maxBot = bottom - top - NGRID * 13 - 44;     // (the keyboard on the screen, when it is open, has the foot)
  const botH = Math.max(Math.min(100, maxBot), Math.min(maxBot, +ui.botH || 212));
  TABY = bottom - botH; BARY = TABY + TABH;
  STRIPY = ui.tab === 0 ? bottom - STRIPH : bottom;
  BOT = bottom;
  IOH = ui.io ? 142 : 0;                                 // the In/Out section, shown or not (docs/M0-AUDIT.md 126)
  const area = TABY - top - IOH;
  ROWS = rowsWanted();
  const slots = ROWS + (ROWS < MAXROW ? 1 : 0), need = slots + 1;       // the rows, the slot that adds one, and the row that stops
  // a mixer left to size itself gives way to the rows: it is tall while every row has room to be tall, and short before any row must scroll
  MIXH = Math.max(44, Math.min(area - NGRID * 13, ui.mixH == null ? (area >= need * 16 + 96 ? Math.max(96, area - need * 26) : 44) : +ui.mixH || 44));
  ROW = Math.max(13, Math.min(26, Math.floor((area - MIXH) / (slots + 1))));
  MIXY = TABY - MIXH;
  STOPY = MIXY - IOH - ROW;                             // the stop row: the last thing above the In/Out section and the meters
  VIS = Math.max(1, Math.floor((STOPY - top) / ROW));
  if (rowSeen !== (shownT() + 3) * 16 + shownC()) { rowSeen = (shownT() + 3) * 16 + shownC(); showRow(shownC()); }      // the chosen clip is brought into view once, when it is chosen: the shown return's too (V5, 333)
  rowTop = Math.max(0, Math.min(Math.max(0, slots - VIS), rowTop));
  if (mixView) { MIXH = Math.max(44, area); MIXY = TABY - MIXH; STOPY = MIXY - IOH - ROW; VIS = 0; }     // MIX: no clips, the mixer from the headers down (the In/Out section above it)
  const TW = FW - TOPX;                                  // (the upper part's width: the clips' columns are sized by it)
  SCW = TW >= 640 ? 96 : 60;
  stripRoom = mixView || TW - SCW >= 11 * 44;            // (beside a wide browser there is no room for all: the returns and the master give way, or the scenes would be off the screen, 790)
  CW = Math.max(44, Math.min(150, Math.floor((TW - SCW) / (8 + nStrips()))));     // (with MST on, the three strips beside the eight: part 36)     // narrower than 54 only where the eight and the scenes would otherwise run off the right (a 640-dot screen beside a wide browser)
}
// ---------------------------------------------------------------- the strips: return A, return B and the master (docs/mockups/move-screen/NOTES.md 36;
// docs/M0-AUDIT.md 237). In SESS and MIX they stand at the right of track 8, before the scenes, while MST is on: a header
// named for the letter and the first effect, clip slots, a fader and a meter, a return's pan and mute. Chosen, the lower
// part is the strip's own: DEVICES its MIX, its effects as a track's effects' panels and a +; CLIP its clip's lanes of locks.
const SCOL = ["#7aa5d8", "#b29cf5", "#eae6d4"], SXB = 188, SNAME = ["RETURN A", "RETURN B", "MASTER"];
const stripsOn = () => ui.strips !== false;             // MST: on as shipped
let stripRoom = true;                                   // is there room for them beside the eight and the scenes (layout, 790)
const nStrips = () => (stripsOn() && stripRoom ? 3 : 0);
function stripSt(s) {                                   // what the engine says of a strip, each tick (core/view.c w_state)
  const o = SXB + s * 8, z = S && S.state && S.state.length > o + 7 ? S.state : null;
  return z ? { clip: z[o] | 0, queued: z[o + 1] | 0, step: z[o + 2] | 0, meter: z[o + 3], used: z[o + 4] | 0, level: z[o + 5], pan: z[o + 6], mute: z[o + 7] > 0.5 }
    : { clip: -1, queued: -1, step: -1, meter: 0, used: 0, level: s < 2 ? 0.64 : 0.8, pan: 0.5, mute: false };
}
function stripPlaces(s) {                               // its effects, in the order the sound passes them: { dev, dv, pl }
  if (!model) return [];
  const D = model.devices || [], out = [];
  if (s < 2) { const d = D.find((q) => q.role === "fx" && q.at === s && CAT.byType.get(q.type) && CAT.byType.get(q.type).cat === "effect"); if (d) out.push({ dev: d, dv: 16 + s, pl: 0 }); }
  for (let i = s < 2 ? 1 : 0; i < 4; i++) { const d = D.find((q) => q.role === "sfx" && q.at === s * 4 + i); if (d) out.push({ dev: d, dv: 40 + s * 4 + i, pl: i }); }
  return out;
}
const stripDevName = (d) => (d && CAT.byType.get(d.type) ? CAT.byType.get(d.type).name : "?");
function stripName(s) { if (s === 2) return "MASTER"; const P0 = stripPlaces(s)[0]; return "AB"[s] + " " + (P0 ? stripDevName(P0.dev) : "EMPTY"); }
const sselOf = (s) => (model && model.ssel ? model.ssel[s] | 0 : 0);
// what the arrow keys say of the slot they chose: a track's, and a return's or the master's (P8, docs/M0-AUDIT.md 360)
function arrowSaid(t2, c2) {
  const T2 = tr(t2), has = model && clipOf(model, t2, c2) && (clipOf(model, t2, c2).notes.length > 0 || T2.type === 3 && clipOf(model, t2, c2).au);
  say(trackName(t2) + ", " + (slotName(t2, c2) || "SLOT " + (c2 + 1)) + (T2.clip === c2 ? ", PLAYING. ENTER STOPS IT." : has ? ". ENTER LAUNCHES IT." : ", EMPTY. ENTER STOPS THE TRACK."));
}
function stripArrowSaid(s, k) {
  const st = stripSt(s), used = st.used >> k & 1;
  say(SNAME[s] + ", " + (used ? sclipName(s, k) : "SLOT " + (k + 1)) + (st.clip === k ? ", PLAYING. ENTER STOPS IT." : used ? ". ENTER LAUNCHES IT." : ", EMPTY. ENTER STOPS ITS CLIP."));
}
// A strip sequences as a track does (part 37; docs/M0-AUDIT.md 244). Its steps and its SEQ > STEP are the track's own
// code: a strip has a track's address below 0 there (-1 - s), by which that code reads the strip's chosen clip
// (js/view.js clipOf, tr, sxView), and what it sends for a track's step goes on the strip's address (SXE). SQS: the strip
// whose steps and SEQ are shown, else -1
const sxT = (s) => -1 - s;
let sxVc = { at: -1, key: "", v: null }, sxKindT = 0;
function sxView(s) {                                    // the strip's chosen clip as the track's step code reads one (js/view.js derive)
  const k = sselOf(s), q = sclipOf(s, k), key = s + ":" + k + ":" + (model ? model.rev | 0 : 0);
  if (sxVc.at === now && sxVc.key === key) return sxVc.v;
  const one = { tracks: [{ devices: [], clips: [{ ...q, i: k, notes: q.notes || [], trigs: q.trigs || [], locks: q.locks || [] }], type: 0, items: [], name: "" }], scenes: (model && model.scenes) || [] };
  sxVc = { at: now, key, v: derive(one, 0, k) };
  return sxVc.v;
}
// What of a track's calls is left for a strip's address once SXE has sent its steps, locks, loop and clips on 8 + s (282):
// the clip's rate and direction (w_set of SEQ, said as the strip's clip's), and what plays a note, which goes nowhere
const SXF = new Set(["w_set", "w_audition", "w_pad", "w_padsel"]);
function sxMixType(s) {                                // a strip's MIX worded as a track's mixer is (its LEVEL and PAN the same ids), DRIVE and GLUE as percents (248)
  const tm = CAT && CAT.byType.get(64), dl = CAT && CAT.effects.find((z) => z.name === "DELAY"), dw = dl && dl.params.find((q) => q.label === "DRY/WET" || q.label === "MIX");     // (a percent of 0..1, worded as DELAY's DRY/WET is)
  const pct = (id, label) => ({ ...(dw || {}), id, label, name: label[0] + label.slice(1).toLowerCase() });
  const own = (q, nm) => q && { ...q, name: nm };       // (its own words, not the track mixer's "Track level": 272)
  const L = [own(tm && tm.par.get(0), "Level")].concat(s < 2 ? [own(tm && tm.par.get(1), "Pan")] : [pct(1, "DRIVE"), pct(2, "GLUE")]).filter(Boolean);
  return { name: "MIX", params: L };
}
function sxDevs(s) {                                    // a strip's devices for its mappings' rows: its places, its MIX, its modulators (248)
  const out = stripPlaces(s).map((P0) => P0.dev), mx = stripMix(s);
  out.push({ id: (0xFFFFFF00 + s) >>> 0, role: "smix", at: s, type: -2, mx });
  for (const d of model.devices || []) if (d.role === "smod" && (d.at >> 3) === s) out.push(d);
  return out;
}
const SXMM = new Set(["w_map", "w_macro", "w_macron", "w_macname", "w_macclear", "w_mod"]);     // the track's macro, mapping and modulator commands: a strip's while it is shown (FD_NT + s, 248)
const sxDv = (s, dv) => (s < 2 && dv === 16 + s) || (dv >= 40 + 4 * s && dv < 44 + 4 * s) || dv === 52 + s;     // a device of strip s, by its number
function sxSend(f, a) {
  const s = -1 - a[0];
  if (s < 0 || s > 2) return 1;
  switch (f) {                                          // (a strip's steps, values and loop go on its address 8 + s by the track's own commands, SXE: 282)
    case "w_set": if (a[1] === 1 && (a[2] === 11 || a[2] === 8)) send1("w_sclip", s, a[2] === 8 ? 4 : 6, a[3]); return 1;     // SEQ's DIRECTION, the clip's rate (272)
    default: return 1;                                  // (an undo mark, a step chosen in the engine, an audition: a track's own)
  }
}
function sclipOf(s, k) {
  const L = (model && model.sclips && model.sclips[s]) || [];
  return L.find((q) => q.i === k) || { i: k, name: "", len: 16, la: 0, speed: 5, dir: 0, pages: 1, locks: [] };
}
const sclipName = (s, k) => sclipOf(s, k).name || (k < 16 ? "CLIP " + (k + 1) : "OWN CLIP");
// The shown return's or the master's chosen effect: its place among its effects (stripPlaces), or -1. The one answer to that question:
// a key the page makes is "sfx" + s + ":" + i (its title bar's click); one of another return, or none, is -1 (BETA-18-REVIEW-3 U3, 325)
function shownFx() { const m = /^sfx(\d):(\d+)$/.exec(seldev); return m && showMaster && strip >= 0 && +m[1] === strip && stripPlaces(strip)[+m[2]] ? +m[2] : -1; }
function selectStrip(s, k) {                            // the lower part becomes the strip's own
  const other = strip !== s || !showMaster;             // (another return, or from a track; the one shown chosen again keeps its chosen effect and its lane's place, as select keeps a track's: BETA-18-REVIEW-2 R6, 309)
  if (other || (k != null && k !== sselOf(s))) lockNone();     // (a track's chosen steps are not the strip's: 244; nor another clip's of the same strip, BETA-18-REVIEW C9, 297)
  stripShown(s);
  if (other) deviceLetGo(), rackToStart();
  if (ui.tab === 2) ui.tab = 0;
  if (k != null && k !== sselOf(s)) send("w_sclip", s, 2, k);
}
// a strip's MIX, as the values a knob turns: a return's LEVEL and PAN, the master's LEVEL, DRIVE and GLUE (dv 52 + s)
// A step of a strip's clip chosen (lockStep): the value its lock there holds on the device with that id, else undefined; null
// when no step is chosen. What the panels read, as a track's read theirs, so a knob turned shows the lock it makes
function sxLockAt(s, inst) {
  if (lockStep < 0) return null;
  const L = (sclipOf(s, sselOf(s)).locks || []).filter((l) => l[0] === lockStep && (l[1] >>> 0) === (inst >>> 0));
  return (id) => { const l = L.find((q) => q[2] === id); return l ? l[3] : undefined; };
}
function stripMix(s, now = null, locked = null) {       // now: what its clip's locks play now, by the value's id (review 9); locked: a chosen step's
  const st0 = stripSt(s), lk = (id) => (locked ? locked(id) : undefined), at = (id, v) => (lk(id) !== undefined ? lk(id) : now && now.get(id) ? now.get(id).abs : v), st = { ...st0, level: at(0, st0.level), pan: at(1, st0.pan) }, m = new Map(),
    K = (id, label, name, v, text) => m.set(id, { id, label, name, v, text, kind: 0, min: 0, max: 1, lock: lk(id) !== undefined ? 2 : 1, at: null });
  const pc = (v) => Math.round(v * 100) + "%";
  K(0, "LEVEL", "Level", st.level, st.level > 0.002 ? (40 * Math.log10(st.level * 1.25)).toFixed(1) + " DB" : "-INF");
  if (s < 2) { const pn = Math.round((st.pan - 0.5) * 200); K(1, "PAN", "Pan", st.pan, pn ? Math.abs(pn) + (pn < 0 ? "L" : "R") : "C"); }
  else { const md = model && (model.devices || []).find((q) => q.role === "fx" && q.at === 3), p = (md && md.p) || {}; const dr = at(1, p[13] || 0), gl = at(2, p[14] || 0); K(1, "DRIVE", "Drive", dr, pc(dr)); K(2, "GLUE", "Glue", gl, pc(gl)); }
  return m;
}
const folMark = (x, y, ink) => { const fx = x + CW - 11, fy = y + ((ROW - 7) >> 1); rect(fx, fy, 5, 1, ink); rect(fx + 4, fy, 1, 5, ink); rect(fx + 2, fy + 4, 5, 1, ink); rect(fx + 3, fy + 5, 3, 1, ink); rect(fx + 4, fy + 6, 1, 1, ink); };      // a slot's FOLLOW: an arrow that turns down
// A strip's column in SESS and MIX: drawn as a track's is, in its own colour
function drawStripCol(s, x, k0) {
  const { blink, tall, by, ty, fy, fh } = k0, st = stripSt(s), c = SCOL[s], me = showMaster && strip === s, name = stripName(s), who = SNAME[s].toLowerCase(), hc = rowByArr(8 + s) ? DIM : c;
  hit(x, SY, CW, HEAD, { tip: SNAME[s] + ": " + name + (rowByArr(8 + s) ? HEADTIP : "") + ". Click for its devices and its clips below" + (s < 2 ? ". What the tracks send to " + "AB"[s] + " comes here" : ": every track and both returns come here"), click: () => { selectStrip(s); say(SNAME[s] + ". ITS DEVICES AND ITS CLIPS ARE BELOW."); }, menu: () => trackMenu(sxT(s)) });     // (the track's column menu, its rows that have a meaning there: 276)
  fillr(x + 1, SY + 1, CW - 3, HEAD - 2, me ? hc : OFF);
  ntext(x + 4, SY + 3, name, me ? PAPER : hc, CW - 8);
  rect(x + CW - 1, SY + HEAD, 1, TABY - SY - HEAD, LINE);
  for (let k = rowTop; k < Math.min(ROWS, rowTop + VIS); k++) {
    const y = rowY(k), used = st.used >> k & 1, pl = slotPlays(8 + s, st.clip, k), on = pl === "session", cue = st.queued === k, chosen = me && sselOf(s) === k, lit = on || (cue && blink);
    const over = hit(x + 1, y, CW - 3, ROW - 1, { tip: (used ? sclipName(s, k) + " of " + who + ", its locks" + (pl === "arr" ? ARRTIP : "") : "Empty slot of " + who) + (chosen ? ", chosen" : ". Click to choose it") + ". Double-click for its lanes of locks; right-click for more" + (used ? ". Drag it to another slot to move it; with Alt, to copy it" : ""),
      click: () => selectStrip(s, k), dbl: () => { selectStrip(s, k); if (!used) newClip(sxT(s), k); ui.tab = 1; }, menu: () => clipMenu(sxT(s), k),
      own: !!used, drag: () => clipCarry(sxT(s), k), drop: clipDrop, end: () => { if (carry && carry.clip) carryLetGo(); } });     // (dragged to another slot: 369)     // (the track's slot menu and new clip, 274)
    if (used) {
      const bw = Math.min(ROW + 1, 18);
      fillr(x + 2, y + 1, CW - 5, ROW - 2, lit ? c : fade(c, over ? 0.85 : 0.68));
      const ob = hit(x + 2, y + 1, bw, ROW - 2, { tip: pressTip(sxT(s), k, st.clip === k, who), ...pressOf(sxT(s), k, () => selectStrip(s, k)) });     // (its MODE, as a track's clip's: 274)
      if (ob) rect(x + 3, y + 2, bw - 1, ROW - 4, PAPER);
      const ic = ob ? c : PAPER, ix = x + 2 + ((bw - 4) >> 1), iy = y + ((ROW - 5) >> 1);
      if (on) rect(ix, iy, 5, 5, ic); else tri(ix, iy, ic);
      const fol = model && (clipOf(model, sxT(s), k) || {}).fol | 0;     // (its FOLLOW, as a track's slot shows it: 274)
      if (fol) folMark(x, y, PAPER);
      ntext(x + bw + 7, y + ty, sclipName(s, k), PAPER, CW - bw - 10 - (fol ? 10 : 0));
    } else {
      fillr(x + 2, y + 1, CW - 5, ROW - 2, over ? GREY : OFF);
      if (over && !chosen) text(x + ((CW - 6) >> 1), y + ty, "+", INK);
    }
    if (on && used) box(x + 2, y + 1, CW - 5, ROW - 2, INK);
    if (chosen) { box(x + 1, y, CW - 3, ROW, INK); box(x + 2, y + 1, CW - 5, ROW - 2, INK); }
    if (pl === "arr" && used) arrEdge(x, y, chosen);
  }
  if (!mixView) {
    const y = STOPY, going = st.clip >= 0, wait = st.queued === -2;      // (with the clock stopped too, as a track's: 564)
    const over = hit(x + 1, y, CW - 3, ROW - 1, { tip: going ? "Stop " + who + "'s clip" + (S.state[0] > 0 ? " at the next bar" : ": it will not start with the others") : who[0].toUpperCase() + who.slice(1) + " plays no clip", click: () => send("w_sclip", s, 1) });
    fillr(x + 2, y + 1, CW - 5, ROW - 2, over ? GREY : WELL);
    rect(x + ((CW - 6) >> 1), y + ((ROW - 5) >> 1), 5, 5, wait ? (blink ? c : GREY) : going ? (over ? INK : c) : GREY);
  }
  rect(x, MIXY, CW, 1, LINE);
  const lvSet = (v) => mixTurn(sxT(s), 0, Math.max(0, Math.min(1, v)));
  if (tall) {
    const fx0 = x + 16;
    mixMeter(x + 4, fy, 8, fh, "s" + s, st.meter, SNAME[s], false);
    if (s === 2) {                                      // the master's limiter at work: a bar down from the top, as much as it takes off, 12 dB the whole height
      const lg = S.state[176] > 0 && S.state[176] <= 1 ? S.state[176] : 1, gr = -20 * Math.log10(lg), lh = Math.round(Math.min(1, gr / 12) * (fh - 4));
      if (lh > 0) rect(x + 13, fy + 4, 2, lh, ACC.fx);
      hit(x + 12, fy, 4, fh, { tip: gr >= 0.1 ? "The limiter is taking " + gr.toFixed(1) + " dB off the loudest moments, so nothing passes 0 dB" : "The limiter: it takes the loudest moments down so nothing passes 0 dB. It is doing nothing now" });
    }
    const overF = hit(fx0, fy, 20, fh, { tip: "Level of " + who + " " + Math.round(st.level * 100) + ". Drag up or down", start: () => st.level, drag: (d, v0) => lvSet(v0 - d.dy / (fh - 4)) });
    rect(fx0 + 8, fy, 3, fh, WELL);
    fillr(fx0 + 3, fy + fh - 5 - Math.round(st.level * (fh - 5)), 13, 5, overF ? c : INK);
    const rx = x + 40, rw = CW - 44;
    if (s < 2 && rw >= 22) {                            // a return's pan, beside its fader
      const bw = rw - 9, pn = Math.round((st.pan - 0.5) * 200);
      const ob = hit(rx, fy, rw, 9, { tip: SNAME[s] + " pan: " + (pn ? Math.abs(pn) + (pn < 0 ? " left" : " right") : "centre") + ". Drag up or right for more, down or left for less", start: () => st.pan, drag: (d, v0) => mixTurn(sxT(s), 1, Math.max(0, Math.min(1, v0 + upOf(d) / bw))) });
      text(rx, fy + 1, "P", ob ? c : DIM);
      rect(rx + 8, fy + 1, bw, 7, ob ? GREY : WELL);
      rect(rx + 8 + (bw >> 1), fy + 2, 1, 5, GREY); rect(rx + 9 + Math.round(st.pan * (bw - 4)), fy + 2, 2, 5, c);
    }
    if (rw >= 22) text(rx, fy + 32, fitw((st.level > 0.002 ? (40 * Math.log10(st.level * 1.25)).toFixed(1) : "-INF") + (rw >= 46 ? " DB" : ""), rw), DIM);
  } else mixMeter(x + 3, MIXY + 5, CW - 7, 7, "s" + s, st.meter, SNAME[s], false);
  if (s < 2) {                                          // a return's mute: its letter, lit while it is heard
    const bq = Math.min(18, Math.floor((CW - 10) / 3));
    button(x + 3, by, bq, 13, "AB"[s], !st.mute, { tip: SNAME[s] + (st.mute ? " is muted. Click to unmute" : " is on. Click to mute"), click: () => { send("w_stripfx", s, 4, 0, st.mute ? 0 : 1); say(SNAME[s] + (st.mute ? " ON." : " MUTED.")); } }, c);
  } else {
    const bq = Math.min(18, Math.floor((CW - 10) / 3));
    button(x + 3, by, bq, 13, "M", true, { tip: "The master: every track and both returns come here, then its effects, its level and the limiter", click: () => selectStrip(2) }, c);
  }
}
// The lower part's DEVICES for a strip: its effects as the same panels a track's have, a + while a place is free, then MIX, as a track's (part 37); a
// place is free. Drag a title bar along the chain to move it; right-click it or its swap for a list (docs/mockups/move-screen 36)
function drawStripBar(cx) {
  const s = strip, { y, h, fits, add } = cx, c = SCOL[s], who = SNAME[s];
  const L = stripPlaces(s);
  {                                                     // its macros and modulators first, as a track's bar at the chain's far left (part 37; 248): MACROS and MODULATORS (no expression: nothing plays a strip)
    const side = ui.mac ? "mac" : ui.side === "mod" ? "mod" : ui.side === "rnd" ? "rnd" : "";
    fits(SBW - 1 + (side === "mac" ? macW(nmacOf()) - 1 : side === "mod" ? MDW - 1 : side === "rnd" ? rnW() - 1 : 0));
    const bx = cx.x(), by = y(), rk = () => stripRackBarMenu(s);
    gluedPanel(bx, by, SBW, h, GREY, side ? 2 : 0);
    hit(bx, by, SBW, h, { tip: who + "'s bar: its macros, modulators and randomizer. Right-click to save its effects as a rack or load one", menu: rk });     // (under its tabs; their right-click is the same list, 283)
    const liveM = mapsOf().some((m) => m[2] === ML_MAC && !(m[4] & 1)), liveO = mapsOf().some((m) => m[2] === ML_MOD && !(m[4] & 1));
    sideTab(bx + 2, by + 2, "mac", MACC, side === "mac", liveM, who + "'s macros. A macro is one knob that moves any number of " + who.toLowerCase() + "'s values, each between a MIN and a MAX of its own: its effects', its MIX's and its modulators'" + (side === "mac" ? ". Click to put them away" : ". Click to open them"), () => {
      trackOpen("mac"); say(side === "mac" ? who + "'S MACROS ARE PUT AWAY" + (liveM ? ": THEY GO ON WORKING." : ".") : who + "'S MACROS ARE OPEN: " + nmacOf() + " OF 16.");
    }, rk);
    sideTab(bx + 2, by + 24, "mod", MOC[1], side === "mod", liveO, who + "'s modulators. Eight slots of LFOs, random lines and envelopes, each a number that moves by itself; map one to any value of its effects, its MIX or a modulator below it. Its on steps are its notes" + (side === "mod" ? ". Click to put them away" : ". Click to open them"), () => {
      trackOpen("mod"); say(side === "mod" ? who + "'S MODULATORS ARE PUT AWAY" + (liveO ? ": WHAT THEY DO GOES ON." : ".") : modWords().replace(/^THE /, who + "'S "));
    }, rk);
    { const liveR = mapsOf().some((m) => m[2] === ML_RND && !(m[4] & 1));
      sideTab(bx + 2, by + 46, "rnd", SRCC[0], side === "rnd", liveR, who + "'s randomizer. Four random sources, each given a new number by every on step of its clip; map one to any value of its effects, its MIX or its modulators and that value lands somewhere new each step" + (side === "rnd" ? ". Click to put it away" : ". Click to open it"), () => {
        trackOpen("rnd"); say(side === "rnd" ? who + "'S RANDOMIZER IS PUT AWAY" + (liveR ? ": WHAT IT DOES GOES ON." : ".") : who + "'S RANDOMIZER IS OPEN: FOUR SOURCES, A NEW NUMBER EACH ON STEP.");
      }, rk); }
    cx.skip(SBW - 1);
    if (side === "rnd") { rndStrip(cx.x(), by, h, stripPlaces(s)[0] ? stripPlaces(s)[0].dev.id : (0xFFFFFF00 + s) >>> 0, 1); cx.skip(rnW() - 1 + 4); }
    else if (side === "mac") { macStrip(cx.x(), by, h, 1); cx.skip(macW(nmacOf()) - 1 + 4); }
    else if (side === "mod") { modStrip(cx.x(), by, h, 1); cx.skip(MDW - 1 + 4); }
    else cx.skip(4);
  }
  fits(392);                                            // its SEQ first, as a track's (part 37; 244): the track's SEQ > STEP, on its chosen clip
  add("sseq", 0, device(cx.x(), y(), 392, h, "sseq" + s, "SEQ  STEP", (bx, by) => drawSeqStep(bx, by, h), { acc: c, help: helpText("ret:seq"),
    big: { open: bigKey === "sseq", what: BIGS.step.what, toggle: () => bigToggle("sseq") } }));
  const now = new Map();                                // what its clip's locks play now (w_snow), while the clock runs: the panels follow it, as a track's (239)
  if (S && S.snow) {                                   // (stopped too: its modulators run on, 248)
    const w = new DataView(S.snow.buffer, S.snow.byteOffset, S.snow.byteLength), n = Math.min(96, w.getUint32(0, true));
    for (let i = 0; i < n; i++) { const id = w.getUint32(4 + 12 * i, true), pa = w.getUint32(8 + 12 * i, true); (now.get(id) || now.set(id, new Map()).get(id)).set(pa & 255, { abs: w.getFloat32(12 + 12 * i, true), step: !(pa & 1024) }); }     // (1024: a modulator moves it, not a step's lock: 248)
  }
  L.forEach((P0, i) => {
    const pm = now.get(P0.dev.id), m = params(CAT, P0.dev, sxLockAt(s, P0.dev.id), pm && !drag ? (id) => pm.get(id) : null), ip = panelOf(P0.dev, m), y3 = CAT.byType.get(P0.dev.type), kind = y3 ? y3.kind : 0;
    fits(ip.w);
    const bk = "sfx" + s + ":" + i, bg = y3 && BIGS[y3.panel];     // (its large view, as a track's effect has: 277)
    add("sfx", i, device(cx.x(), y(), ip.w, h, "sfx" + s + ":" + i, ip.name, (bx, by) => ip.draw(bx, by, P0.dv, m), { acc: c, sslot: i, help: helpText("fx:" + catPanel(P0.dev)),
      big: bg ? { open: bigKey === bk, what: bg.what, toggle: () => bigToggle(bk) } : null,
      power: { on: P0.dev.on !== false && P0.dev.on !== 0, set: (on) => { send("w_stripfx", s, 3, i, on ? 1 : 0); say(ip.name + " OF " + who + (on ? " ON." : " OFF.")); } },
      swap: () => [...effectKinds().map(([nm, k]) => ({ label: nm, on: kind === k, pick: () => { send("w_stripfx", s, 5, i, k); sayDone(who + ": " + ip.name + " SWAPPED FOR " + nm + ", IN ITS PLACE."); }     /* (one command: refused, the old one stays: review 13) */ })),
        { label: "NOTHING: TAKE IT OUT", pick: () => { send("w_stripfx", s, 1, i); deviceLetGo(); say(ip.name + " TAKEN OUT OF " + who + ". UNDO BRINGS IT BACK."); } }] }));
  });
  if (L.length < 4) {                                   // room for another: click for the list
    fits(30);
    const ax = cx.x(), ay = y(), over = hit(ax, ay, 30, h, { tip: "An empty place for an effect on " + who.toLowerCase() + ". Click for the list",
      click: () => openMenu(OX + ax, ay + 14, "ADD AN EFFECT TO " + who, effectKinds().map(([nm, k]) => ({ label: nm, pick: () => { send("w_stripfx", s, 0, k); sayDone("ADDED " + nm + " TO " + who + (s < 2 ? ", FULLY WET." : ".")); } }))) });
    for (let i = 0; i < h; i += 4) { rect(ax, ay + i, 1, 2, over ? c : GREY); rect(ax + 29, ay + i, 1, 2, over ? c : GREY); }
    for (let i = 0; i < 30; i += 4) { rect(ax + i, ay, 2, 1, over ? c : GREY); rect(ax + i, ay + h - 1, 2, 1, over ? c : GREY); }
    text(ax + 12, ay + 4, "+", over ? c : INK);
    [..."FX"].forEach((ch, i) => text(ax + 12, ay + 18 + i * 9, ch, over ? c : DIM));
    cx.skip(34);
  }
  const mx = stripMix(s, drag ? null : now.get((0xFFFFFF00 + s) >>> 0), sxLockAt(s, (0xFFFFFF00 + s) >>> 0)), mw = Math.max((s < 2 ? 2 : 3) * GW + 8, 28 + tw(who + " > MIX") + 6);      // MIX last, as a track's (part 37); as wide as its title needs, never narrower (252)
  fits(mw);
  add("mix", 0, device(cx.x(), y(), mw, h, "smix" + s, who + "  MIX", (bx, by) => { [...mx.values()].forEach((p, i) => knobCell(52 + s, p, bx + i * GW, by, p.label, GW)); }, { acc: c, help: helpText(s < 2 ? "ret:mix" : "ret:master") }));
  if (carry && drag && drag.moved && carry.smove != null) {      // where the carried effect would land
    const at = stripAt(), next = devRects.find((d) => d.kind === "sfx" && d.slot >= at);
    if (at >= 0) { const nx = next ? next.x - OX - 3 : (devRects.filter((d) => d.kind === "sfx").pop() || { x: OX, w: 0 }).x - OX + (devRects.filter((d) => d.kind === "sfx").pop() || { w: 0 }).w + 1; rect(nx, y(), 2, h, c); }
  }
}
function stripFxRemove(s, at, nm) { send("w_stripfx", s, 1, at); deviceLetGo(); say(nm + " TAKEN OUT OF " + SNAME[s] + ". UNDO BRINGS IT BACK."); }
function stripAt() {                                    // where along a strip's effects a carried one would land: 0 is first; -1 off them
  if (ui.tab !== 0 || !showMaster || mouse.y < BARY || mouse.y >= STRIPY || mouse.x < BWID) return -1;
  let at = 0;
  for (const d of devRects) if (d.kind === "sfx" && (mouse.y >= d.y + d.h + 2 || (mouse.y >= d.y - 2 && mouse.x > d.x + d.w / 2))) at = d.slot + 1;
  return at;
}
function stripMove(from) {
  const at = stripAt(), to = at > from ? at - 1 : at, L = stripPlaces(strip);
  if (at < 0 || to === from || to >= L.length) return;
  send("w_stripfx", strip, 2, from, to);
  chooseDevice("sfx" + strip + ":" + to);
  say(stripDevName(L[from].dev) + " IS NOW EFFECT " + (to + 1) + " OF " + SNAME[strip] + ".");
}
// What a slot shows of its player (564). Row r of the engine's (a track 0 to 7, a strip 8 + s) plays clip k: "session", its session plays it, or
// with the clock stopped will with Play: bright, a white edge; "arr", the arranger plays it now: an edge in ARRC, the block as at rest, for
// nothing was launched here. A row that follows its arrangement shows none with the clock stopped: the timeline says what Play starts
const ARRC = "#2f6bff";
const slotPlays = (r, clip, k) => (clip !== k ? "" : !follows(r) ? "session" : S.state[0] > 0 ? "arr" : "");
const rowByArr = (r) => !mixView && follows(r);         // a column's name is grey in the session while its row follows its arrangement, as a row's is in the arranger while it plays its session (564)
const ARRTIP = ". The arranger is playing it", HEADTIP = ". It plays the arrangement: launch a clip or a scene and it plays its session";
function arrEdge(x, y, me) { if (!me) box(x + 1, y, CW - 3, ROW, ARRC); box(x + 2, y + 1, CW - 5, ROW - 2, ARRC); }      // two dots thick; on the chosen clip one, inside its white one
function drawSession() {
  const blink = Math.floor(now / 180) % 2, tall = MIXH >= 80, by = tall ? TABY - 19 : MIXY + 18, ty = (ROW - 8) >> 1;
  const fy = MIXY + 7, fh = by - 8 - fy;              // a tall mixer's meter and fader
  for (let t = 0; t < 8; t++) {
    const x = t * CW, T = tr(t), c = tcol(t), isSel = t === sel.t, name = names[t] || "", hc = rowByArr(t) ? DIM : c;
    hit(x, SY, CW, HEAD, { tip: "Track " + (t + 1) + " " + name + (rowByArr(t) ? HEADTIP : "") + ". Double-click to rename it; right-click for more", click: () => select(t, T.clip >= 0 ? T.clip : sel.t === t ? sel.c : 0), dbl: () => rename(t, Math.min(t * CW, W - 88), SY),
      menu: () => trackMenu(t) });
    fillr(x + 1, SY + 1, CW - 3, HEAD - 2, isSel ? hc : OFF);      // a track's header: a block of its colour when it is the chosen one, else a dark block with its name in its colour; grey for the colour while it plays the arrangement (564)
    text(x + 4, SY + 3, t + 1, isSel ? PAPER : hc);
    ntext(x + 14, SY + 3, name, isSel ? PAPER : hc, CW - (CW >= 70 ? 30 : 18));
    if (CW >= 70) {                                   // what kind of track it is; a click changes that
      const ko = hit(x + CW - 16, SY + 1, 13, HEAD - 2, { tip: name + " is " + KINDS[T.type][1] + ". Click to make it another kind of track", click: () => kindMenu(t, Math.min(x, W - 150), SY + HEAD) });
      if (ko) box(x + CW - 16, SY + 1, 13, HEAD - 2, isSel ? PAPER : hc);
      icon(x + CW - 13, SY + 3, T.type === 3 ? "audio" : T.type === 2 ? "grid" : T.type === 1 ? "bars" : T.engine === 1 ? "keys" : "wave", isSel ? PAPER : hc);
    }
    rect(x + CW - 1, SY + HEAD, 1, TABY - SY - HEAD, LINE);
    for (let k = rowTop; k < Math.min(ROWS, rowTop + VIS); k++) {
      const y = rowY(k), used = (T.used >> k & 1) | (madeOf(t) >> k & 1), pl = slotPlays(t, T.clip, k), on = pl === "session", cue = T.queued === k, me = isSel && sel.c === k, lit = on || (cue && blink);
      // the clip itself chooses it, to edit; its button on the left plays or stops it
      const over = hit(x + 1, y, CW - 3, ROW - 1, { tip: used ? (slotName(t, k) || "Clip " + (k + 1)) + " of " + name + (pl === "arr" ? ARRTIP : "") + (me ? ", chosen. Double-click for its notes" : ". Click to choose it; double-click for its notes") + ". Drag it to another slot to move it; with Alt, to copy it"
        : "Empty slot" + (me ? ", chosen. Double-click for a new clip in it" : ". Click to choose it; double-click for a new clip in it"), click: () => select(t, k), dbl: () => { select(t, k); if (!used) newClip(t, k); ui.tab = 1; },
        own: !!used, drag: () => clipCarry(t, k), drop: clipDrop, end: () => { if (carry && carry.clip) carryLetGo(); },     // (dragged to another slot: 369)
        menu: () => clipMenu(t, k) });
      if (recSlot(t, k)) {                              // being recorded into: red; blinking, as a queued clip does, while its end waits for the bar line. Its button ends the recording (365)
        const bw = Math.min(ROW + 1, 18), ix = x + 2 + ((bw - 4) >> 1), iy = y + ((ROW - 5) >> 1), note = T.type !== 3, waits = recWaits(t, k), bars = note && T.clip === k && T.step >= 0 ? Math.floor(T.step / 16) + 1 : 0;
        fillr(x + 2, y + 1, CW - 5, ROW - 2, waits && !blink ? fade(REC, 0.6) : REC);
        const ob = hit(x + 2, y + 1, bw, ROW - 2, { tip: "Recording into clip " + (k + 1) + " of " + name + (waits ? ". It ends at the coming bar, and the clip plays on" : ". Click: the recording ends at the next bar and the clip plays on"), click: () => recordStop(t, k) });
        if (ob) { rect(x + 3, y + 2, bw - 1, ROW - 4, PAPER); tri(ix, iy, REC); }       // under the pointer: play, which is what the click does to it
        else { rect(ix + 1, iy, 3, 5, PAPER); rect(ix, iy + 1, 5, 3, PAPER); }       // at rest: the record button's round dot, lit
        text(x + bw + 7, y + ty, (CW >= 66 ? "REC" : "") + (bars ? " " + bars : ""), PAPER);
      } else if (used) {
        const bw = Math.min(ROW + 1, 18);
        const ink = PAPER;                                // a clip is a block of its track's colour: bright while it plays, sunk while it waits
        fillr(x + 2, y + 1, CW - 5, ROW - 2, lit ? c : fade(c, over ? 0.85 : 0.68));
        const ob = hit(x + 2, y + 1, bw, ROW - 2, { tip: pressTip(t, k, T.clip === k, name), ...pressOf(t, k, () => { if (!on) select(t, k); }) });
        if (ob) rect(x + 3, y + 2, bw - 1, ROW - 4, PAPER);
        const ic = ob ? c : PAPER, ix = x + 2 + ((bw - 4) >> 1), iy = y + ((ROW - 5) >> 1);
        if (on) rect(ix, iy, 5, 5, ic); else tri(ix, iy, ic);
        const fol = model && (clipOf(model, t, k) || {}).fol | 0;
        if (fol) folMark(x, y, ink);                     // FOLLOW does something: an arrow that turns down
        else if (CW >= 86 && T.type === 3) [3, 7, 5, 8, 4].forEach((bh, i) => rect(x + CW - 15 + i * 2, y + ((ROW - bh) >> 1), 1, bh, fade(PAPER, 0.45)));     // a clip of sound
        else if (CW >= 86) for (let i = 0; i < 9; i++) rect(x + CW - 14 + (i % 3) * 3, y + ((ROW - 8) >> 1) + ((i / 3) | 0) * 3, 2, 2, fade(PAPER, 0.45));     // a clip of steps
        const cn = slotName(t, k);
        ntext(x + bw + 7, y + ty, String(cn ? cn : CW >= 66 ? "CLIP " + (k + 1) : k + 1), ink, CW - bw - 10 - (fol ? 10 : CW >= 86 ? 14 : 0));      // (its name cut ten dots sooner for the sign)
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
      if (pl === "arr" && used) arrEdge(x, y, me);
    }
    if (!mixView) {   // under the clips: the track's stop. Lit while one of its clips plays; it blinks while the stop waits for its bar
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
        drag: (d, v0) => mixTurn(t, 0, mixSnap(0, Math.max(0, Math.min(1, v0 - d.dy / (fh - 4))))), dbl: () => mixReset(t, 0) });
      rect(fx0 + 8, fy, 3, fh, WELL);                    // a fader: a light cap in a dark slot
      fillr(fx0 + 3, fy + fh - 5 - Math.round(T.level * (fh - 5)), 13, 5, overF ? c : INK);
      const rx = x + 40, rw = CW - 44;                  // beside the fader: the three sends, the pan, the level in dB
      if (rw >= 22) {
        const row = (i, label, v, tip, id, mid) => {
          const yy = fy + i * 10, bw = rw - 9;
          if (yy + 9 > fy + fh) return;
          const ob = hit(rx, yy, rw, 9, { tip: tip + ". Drag up or right for more, down or left for less. Double-click for its first value", start: () => v, drag: (d, v0) => mixTurn(t, id, mixSnap(id, Math.max(0, Math.min(1, v0 + upOf(d) / bw)))), dbl: () => mixReset(t, id) });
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
    const nb = 3, bq = Math.min(18, Math.floor((CW - 6 - (nb - 1) * 2) / nb)), bx2 = (i) => x + 3 + i * (bq + 2), armed = isArmed(t), recOn = (S.state[8] & 2) > 0;
    button(bx2(0), by, bq, 13, String(t + 1), !T.mute, { tip: name + (T.mute ? " is muted. Click to unmute" : " is on. Click to mute"), click: () => send("w_mute", t, T.mute ? 0 : 1) }, c);
    button(bx2(1), by, bq, 13, "S", !!T.solo, { tip: name + (T.solo ? " is soloed. Click to let the others back in" : ". Click to hear it alone"), click: () => send("w_solo", t, T.solo ? 0 : 1) }, c);
    button(bx2(2), by, bq, 13, (cc) => { rect(bx2(2) + ((bq - 3) >> 1), by + 4, 3, 5, cc); rect(bx2(2) + ((bq - 5) >> 1), by + 5, 5, 3, cc); }, armed,
      { tip: armTip(t, name), click: () => { if (mods.shift) armAsWell(t); else select(t, T.clip >= 0 ? T.clip : sel.t === t ? sel.c : 0); } }, armed && recOn ? REC : c);
  }
  for (let s2 = 0; s2 < nStrips(); s2++) drawStripCol(s2, (8 + s2) * CW, { blink, tall, by, ty, fy, fh });     // the returns and the master (part 36)
  const x = (8 + nStrips()) * CW, wide = W - x >= 90;
  button(x + 2, SY + 1, 20, 11, "IO", !!ui.io, { tip: ui.io ? "The In/Out section is shown under the clips: where each track's input comes from, whether it is heard, and where its sound goes. Click to hide it" : "Show the In/Out section under the clips: where each track's input comes from (the input, the mix or another track), whether it is heard, and where its sound goes",
    click: () => { ui.io = !ui.io; keep(); say(ui.io ? "IN AND OUT SHOWN: AUDIO FROM, MONITOR AND AUDIO TO FOR EACH TRACK." : "IN AND OUT HIDDEN."); } });
  button(x + 24, SY + 1, W - x - 26, 11, "MST", nStrips() > 0, { tip: stripsOn() && !stripRoom ? "There is no room for return A, return B and the master beside the browser: shut it, or make it narrower" : stripsOn() ? "Return A, return B and the master are shown beside the tracks. Click to hide them" : "Show return A, return B and the master beside the tracks",
    click: () => { if (stripsOn() && !stripRoom) return say("NO ROOM FOR THE RETURNS AND THE MASTER BESIDE THE BROWSER. SHUT IT, OR MAKE IT NARROWER."); ui.strips = !stripsOn(); if (!stripsOn() && showMaster) select(sel.t, sel.c); keep(); say(stripsOn() ? "THE RETURNS AND THE MASTER ARE SHOWN BESIDE THE TRACKS." : "THE RETURNS AND THE MASTER ARE HIDDEN."); } });
  rect(x, SY + HEAD - 1, W - x, 1, LINE);
  const rowsIn = ROWS + (ROWS < MAXROW ? 1 : 0), rowsRun = !mixView && rowsIn > VIS, E = W - (rowsRun && bigBars ? BARW() : 0);      // (more rows than fit: their bar has the right edge, and on a screen for fingers the scenes make room for it, 790)
  for (let k = rowTop; k < Math.min(ROWS, rowTop + VIS); k++) {
    const y = rowY(k);
    const over = hit(x + 1, y, E - x - 2, ROW - 1, { tip: "Launch scene " + (k + 1) + (snames[k] ? ", " + snames[k] : "") + ". Right-click to name it", click: () => send("w_scene", k), menu: () => sceneMenu(k) });
    // a scene waits for its bar while any track has its clip queued: it flashes. It is lit while every track that has a clip in its row plays that clip
    const rows = [0, 1, 2, 3, 4, 5, 6, 7].map(tr), cue = rows.some((T) => T.queued === k), mine = [0, 1, 2, 3, 4, 5, 6, 7].filter((t) => rows[t].used >> k & 1), lit = cue ? blink : mine.length > 0 && mine.every((t) => slotPlays(t, rows[t].clip, k) === "session");     // (in their sessions: the arranger playing the same clips is no scene, 564)
    fillr(x + 2, y + 1, E - x - 4, ROW - 2, lit ? ACC.ok : over ? GREY : OFF);
    if (lit && !cue) box(x + 2, y + 1, E - x - 4, ROW - 2, INK);
    tri(x + 8, y + ((ROW - 5) >> 1), lit ? PAPER : over ? ACC.ok : DIM); ntext(x + 16, y + ty, String(snames[k] || k + 1), lit ? PAPER : snames[k] || over ? INK : DIM, E - x - 18);
  }
  if (ROWS < MAXROW && rowShown(ROWS)) {                // under the last scene: one more row of clips
    const y = rowY(ROWS), sw = E - x - 4, label = sw >= 36 ? "ADD" : "";
    const over = hit(x + 1, y, E - x - 2, ROW - 1, { tip: "Add a row of clips: scene " + (ROWS + 1) + ". There is room for " + MAXROW + ". A right-click on a scene takes empty rows away again",
      click: () => { ui.rows = ROWS + 1; keep(); rowTop = MAXROW; say("ROW " + (ROWS + 1) + " ADDED" + (ROWS + 1 === MAXROW ? ", THE LAST THERE IS ROOM FOR." : ".")); } });
    box(x + 2, y + 1, sw, ROW - 2, over ? INK : GREY);
    text(x + 8, y + ty, "+", over ? INK : DIM); if (label) text(x + 18, y + ty, label, over ? INK : DIM);
  }
  if (rowsRun) {                                        // more rows than fit: the wheel moves them, a finger drawn up or down over empty slots and scenes, or the bar at the right edge
    const top = SY + HEAD, vh = VIS * ROW, total = rowsIn;
    scrollBar(W - BARW(), top, vh, true, rowTop, VIS, total, (v) => { rowTop = Math.round(v); }, ACC.browser, "Scroll the clips up and down: rows " + (rowTop + 1) + " to " + Math.min(ROWS, rowTop + VIS) + " of " + ROWS + " show. Drag the bar, or turn the wheel" + (bigBars ? ". A finger drawn up or down over empty slots or the scenes does it too, and two fingers anywhere" : ""));
    hits.push({ x: OX, y: top, w: W, h: vh, list: true, wheel: (dx, dy) => { rowAcc += dy; const n = Math.trunc(rowAcc / ROW); if (n) { rowAcc -= n * ROW; rowTop += n; } },
      pan: { start: () => rowTop, drag: (d, v0) => { rowTop = Math.max(0, Math.min(total - VIS, v0 - Math.round(d.dy / ROW))); } } });
  }
  if (!mixView) {   // at the foot of the scenes, level with the tracks' stops: stop every clip
    const y = STOPY, any = S.state.length > 16 && [0, 1, 2, 3, 4, 5, 6, 7].some((t) => tr(t).clip >= 0), sw = W - x - 4, label = sw >= 70 ? "STOP ALL" : sw >= 40 ? "ALL" : "";
    const over = hit(x + 1, y, W - x - 2, ROW - 1, { tip: any ? "Stop every clip" + (S.state[0] > 0 ? " at the next bar" : ": none will start with Play") : "No clip is playing", click: () => send("w_stopall") });
    fillr(x + 2, y + 1, sw, ROW - 2, over ? GREY : WELL);
    rect(x + 8, y + ((ROW - 5) >> 1), 5, 5, any ? (over ? INK : ACC.ok) : GREY);
    if (label) text(x + 18, y + ty, label, over ? INK : any ? INK : DIM);
  }
  rect(x, MIXY, W - x, 1, LINE);
  if (nStrips()) ;                                    // (the master is its own strip, beside the returns)
  else if (tall) {
    const s = S.state, m = Math.round(Math.min(1, s[5] * 1.4) * (fh - 2)), lv = stripSt(2).level, vol = Math.round(lv * 100), fx0 = x + 16;      // (the volume is the master's fader, recorded and shown as it is: 815)
    mixMeter(x + 4, fy, 8, fh, "m", s[5], "The master");
    {                                                   // the master's limiter at work (docs/DEVICES-PLAN.md 7.5): a bar down from the top, as much as it takes off, 12 dB the whole height
      const lg = s[176] > 0 && s[176] <= 1 ? s[176] : 1, gr = -20 * Math.log10(lg), lh = Math.round(Math.min(1, gr / 12) * (fh - 4));
      if (lh > 0) rect(x + 13, fy + 4, 2, lh, ACC.fx);
      hit(x + 12, fy, 4, fh, { tip: gr >= 0.1 ? "The limiter is taking " + gr.toFixed(1) + " dB off the loudest moments, so nothing passes 0 dB" : "The limiter: it takes the loudest moments down so nothing passes 0 dB. It is doing nothing now" });
    }
    const overF = hit(fx0, fy, 20, fh, { tip: "Volume " + vol + ". Drag up or down", start: () => lv, drag: (d, v0) => mixTurn(sxT(2), 0, Math.max(0, Math.min(1, v0 - d.dy / (fh - 4)))) });
    rect(fx0 + 8, fy, 3, fh, WELL);
    fillr(fx0 + 3, fy + fh - 5 - Math.round(lv * (fh - 5)), 13, 5, overF ? tcol(sel.t) : INK);
    text(fx0 + 22, fy + fh - 7, vol);
  } else {
    const lv = stripSt(2).level, vol = Math.round(lv * 100) + "", mw = W - x - 6 - 28;      // a short mixer: the output's meter, and its volume as a number
    mixMeter(x + 3, MIXY + 5, mw, 7, "m", S.state[5], "The master");
    button(W - 28, MIXY + 3, 25, 11, vol, false, { tip: "Volume " + vol + ". Drag up or right for more, down or left for less", start: () => lv, drag: (d, v0) => mixTurn(sxT(2), 0, Math.max(0, Math.min(1, v0 + upOf(d) / 100))) });
  }
  // the line between the clips and the mixer is a handle (in MIX the mixer has the whole height: no handle)
  if (mixView) return;
  const overM = grip(0, MIXY - 3, W, 7, { id: "mixEdge", tip: "Drag to resize the mixer. Double-click to let it size itself", cursor: "ns-resize", start: () => MIXH, drag: (d, v0) => { ui.mixH = Math.max(44, v0 - d.dy); }, dbl: () => { ui.mixH = null; } });
  if (edgeOn(overM, "mixEdge")) rect(0, MIXY - 1, W, 3, tcol(sel.t));
}
// What a right-click opens: on a track's header, a scene, a clip. Each begins with its name
// A return's and the master's column (t below 0) have the track's rows that mean something there (the design session, 276):
// MUTE on a return, STOP ITS CLIP on all three, COPY THE TRACK and PASTE OVER IT between the two returns. A copied
// return is offered to the other return only: its paste row is not on a track's or the master's menu, nor a copied
// track's on a return's
function stripTrackMenu(t) {
  const s = -1 - t, T = tr(t), name = trackName(t), x = mouse.x, y = mouse.y, cb = clipboard && clipboard.kind === "track" ? clipboard : null;
  openMenu(x, y, s < 2 ? name + " " + stripName(s).slice(2) : name, [     // ("RETURN A DELAY", as "TRACK 1 KIT")
    ...(s < 2 ? [{ label: T.mute ? "UNMUTE" : "MUTE", tip: T.mute ? "Let " + name + " be heard again" : "Silence " + name, pick: () => { send("w_stripfx", s, 4, 0, T.mute ? 0 : 1); say(name + (T.mute ? " ON." : " MUTED.")); } }] : []),
    { label: "STOP ITS CLIP", tip: "Stop " + name, pick: () => send("w_launch", t, -1) },
    ...(s < 2 ? [{ label: "COPY THE TRACK", tip: "Remember " + name + " whole, to paste it over the other return: its effects, its mix, its macros and modulators and every clip", pick: () => copyTrack(t) }] : []),
    ...(s < 2 && !(cb && cb.t >= 0) ? [{ label: "PASTE OVER IT", tip: cb ? name + " becomes a copy of " + trackName(cb.t) + ". Undo brings back what it was" : clipboard && clipboard.kind === "device" ? "Put the copied " + clipboard.entry.device + " on " + name : "No return or device is copied yet",
      pick: () => { if (!clipboard || clipboard.kind === "clip") return say("NO RETURN OR DEVICE IS COPIED YET."); if (clipboard.kind === "track") pasteTrack(t); else { selectStrip(s); pasteChosen(); } } }] : []),
    ...(fxCount(t) ? [{ label: "SAVE AS A RACK", tip: name + "'s effects, in order, with its macros and modulators, kept under a name as yours: an effects rack, for any track, return or the master. Its mix is not in it", pick: () => saveFxRackAsk(t) }] : []),
    { label: "LOAD A RACK", tip: "One of your effects racks in place of " + name + "'s effects, macros and modulators. Undo brings back what it had", pick: () => setTimeout(() => rackMenu(t, x - BWID, y), 0) }]);
}
// A track's colour (559): the eight as swatches, DEFAULT, its number's own, before them; each a step of undo
function trackColours(t, x, y) {
  const own = ownCol(t), name = trackName(t), all = [{ name: "DEFAULT", c: PAL[t], on: own === undefined, a: -1 }, ...PAL.map((c, i) => ({ name: COLN[i], c, on: own === i, a: i }))];
  const sw = all.map((q) => ({ ...q, pick: () => { send("w_trackcol", t, q.a); say(name + " IS NOW " + COLN[q.a < 0 ? t : q.a] + "."); } }));
  openMenu(x, y, "COLOUR", [0, 4, 8].map((i) => ({ sw: sw.slice(i, i + 4) })));
}
function trackMenu(t) {
  if (t < 0) return stripTrackMenu(t);
  const T = tr(t), name = trackName(t), x = mouse.x, y = mouse.y;
  openMenu(x, y, "TRACK " + (t + 1) + " " + name, [
    { label: "RENAME", tip: "Give " + name + " a name of up to eleven letters", pick: () => { if (arrange) setArrange(false); rename(t, Math.min(t * CW, W - 88), SY); } },
    { label: "COLOUR", tip: "Give this track another colour", pick: () => setTimeout(() => trackColours(t, x, y), 0) },
    { label: "KIND OF TRACK", tip: name + " is " + KINDS[T.type][1] + ". Make it another kind: a synth, a sampler, a kit or an audio track", pick: () => setTimeout(() => kindMenu(t, x - BWID, y), 0) },
    { label: T.mute ? "UNMUTE" : "MUTE", tip: T.mute ? "Let " + name + " be heard again" : "Silence " + name, pick: () => send("w_mute", t, T.mute ? 0 : 1) },
    { label: T.solo ? "END THE SOLO" : "SOLO", tip: T.solo ? "Let the other tracks back in" : "Hear " + name + " alone", pick: () => send("w_solo", t, T.solo ? 0 : 1) },
    { label: "STOP ITS CLIP", tip: "Stop " + name, pick: () => send("w_launch", t, -1) },
    { label: "COPY THE TRACK", tip: "Remember " + name + " whole, to paste it over another track: its instrument, its sounds, its effects, its mix and every clip. " + CMDKEY + "+C does the same with a track's header chosen", pick: () => copyTrack(t) },
    ...(clipboard && clipboard.kind === "track" && clipboard.t < 0 ? [] : [{ label: "PASTE OVER IT", tip: clipboard && clipboard.kind === "track" ? name + " becomes a copy of " + trackName(clipboard.t) + ". Undo brings back what it was" : clipboard && clipboard.kind === "device" ? "Put the copied " + clipboard.entry.device + " on " + name : "No track or device is copied yet",
      pick: () => { if (!clipboard || clipboard.kind === "clip") return say("NO TRACK OR DEVICE IS COPIED YET."); if (clipboard.kind === "track") pasteTrack(t); else { if (t !== sel.t || showMaster) select(t, tr(t).clip >= 0 ? tr(t).clip : 0); pasteChosen(); } } }]),
    ...(T.type === 0 || T.type === 2 ? [{ label: "SAVE AS A RACK", tip: name + "'s " + (T.type === 2 ? "kit" : "instrument") + " with its effects, MIDI effects, modulators and macros, kept under a name as yours: the track is the rack (docs/DEVICES-PLAN.md 1.3)", pick: () => { if (t !== sel.t || showMaster) select(t, tr(t).clip >= 0 ? tr(t).clip : 0); saveKitAsk(true); } }] : []),
    ...(fxCount(t) ? [{ label: "SAVE EFFECTS AS A RACK", tip: name + "'s audio effects alone, in order, with its macros and modulators, kept under a name as yours: an effects rack, for any track, return or the master", pick: () => saveFxRackAsk(t) }] : []),
    { label: "LOAD A RACK", tip: "One of your racks in place of " + name + "'s " + (T.type === 1 || T.type === 3 ? "effects: an effects rack" : "instrument and devices, or an effects rack in place of its effects") + ". Undo brings back what it had", pick: () => setTimeout(() => rackMenu(t, x - BWID, y), 0) },
    { label: "ROUTES: IN AND OUT", tip: "Where " + name + "'s sound and notes go, whether its notes go out as MIDI, which keys from outside it plays, and whether it hears the input", pick: () => { select(t, tr(t).clip >= 0 ? tr(t).clip : 0); ui.tab = 2; keep(); } }]);
}
let sceneCopied = false;                                // a scene's row is remembered in the engine (core/cmd.def SCENE_OP)
function sceneOp(k, op, words) { send("w_sceneop", k, op); sayDone(words); }      // (refused, as with something in scene 16: why, and no more: 813)
function sceneMenu(k) {
  openMenu(mouse.x, mouse.y, "SCENE " + (k + 1) + (snames[k] ? " " + snames[k] : ""), [
    { label: "RENAME", tip: "Give scene " + (k + 1) + " a name of up to eleven letters", pick: () => nameScene(k) },
    { label: "LAUNCH", tip: "Play this row of clips on every track", pick: () => send("w_scene", k) },
    { label: "COPY", tip: "Remember scene " + (k + 1) + "'s row: its name and its clip on every track", pick: () => { send("w_sceneop", k, 0); whenDone(() => { sceneCopied = true; say("SCENE " + (k + 1) + " IS COPIED: ITS NAME AND ITS CLIP ON EVERY TRACK."); }); } },
    { label: "PASTE OVER IT", tip: sceneCopied ? "Make scene " + (k + 1) + "'s row the copied one. A track whose copied slot was empty is emptied here. Undo brings back what it was" : "No scene is copied yet",
      pick: () => { if (!sceneCopied) return say("NO SCENE IS COPIED YET."); send("w_sceneop", k, 1); sayDone("THE COPIED SCENE IS PASTED OVER SCENE " + (k + 1) + "."); } },
    { label: "INSERT A SCENE", tip: "Put an empty row under scene " + (k + 1) + "; the rows below move down one. Not while scene 16 holds a clip or a name",
      pick: () => sceneOp(k, 2, "AN EMPTY SCENE IS PUT IN UNDER SCENE " + (k + 1) + "; THE SCENES BELOW MOVE DOWN ONE.") },
    { label: "DELETE", tip: "Take scene " + (k + 1) + "'s row out, its clips with it; the rows below move up one. A clip of it that plays is stopped first. Undo brings it back",
      pick: () => sceneOp(k, 3, "SCENE " + (k + 1) + " IS DELETED, ITS CLIPS WITH IT; THE SCENES BELOW MOVE UP ONE.") },
    // (with a return shown it stays shown, and the hidden track's chosen clip comes back into the rows: the design session's P8, docs/M0-AUDIT.md 360)
    ...(ROWS > NROW ? [{ label: "TAKE EMPTY ROWS AWAY", tip: "Show eight rows again, or as many as hold a clip. Nothing is deleted: a row is only hidden", pick: () => { ui.rows = NROW; keep(); if (sel.c >= NROW) { if (showMaster && strip >= 0) selHidden(sel.t, 0); else select(sel.t, 0); } if (showMaster && strip >= 0 && sselOf(strip) >= NROW && !(tr(sxT(strip)).used >> sselOf(strip) & 1)) selectStrip(strip, 0); rowTop = 0; say("THE EMPTY ROWS AT THE END ARE PUT AWAY."); } }] : [])]);     // (a return's chosen empty slot as the track's: Z6, 347)
}
// A new clip in an empty slot (docs/M0-AUDIT.md 111): a bar long, with nothing in it yet, as a double click makes one in Live
const madeOf = (t) => { let m = 0; if (model && model.tracks[t]) for (const q of model.tracks[t].clips) if (q.name && q.i < 16) m |= 1 << q.i; return m; };      // the slots a clip was made in by hand, with nothing in it yet: it has its name
function newClip(t, k) {
  if (tr(t).type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: ITS CLIPS ARE RECORDED, OR A SOUND IS DROPPED ON A SLOT.");
  send("w_cliplen", t, k, 16); send("w_clipname", t, k, "CLIP " + (k + 1));      // (named, which is what tells an empty clip from an empty slot)
  say("A NEW CLIP IN SLOT " + (k + 1) + " OF " + trackName(t) + ": ONE BAR, EMPTY. ITS NOTES ARE BELOW.");
}
function deleteClip(t, k) {                             // the slot empty again; a clip that plays is stopped first. Undo brings it back
  if (noSlot(t, k)) return;
  if (!((tr(t).used | madeOf(t)) >> k & 1)) return say("SLOT " + (k + 1) + " OF " + trackName(t) + " IS EMPTY ALREADY.");
  const nm = clipName(t, k);
  if (tr(t).clip === k) send("w_launch", t, -1);
  send("w_clipop", t, k, 0);
  say(nm + " OF " + trackName(t) + " DELETED. UNDO BRINGS IT BACK.");
}
// An audio track's clips are sound and the others' notes, so a clip goes between tracks of one kind (BETA-18-REVIEW-6 S10); from one audio track to another its
// sound goes with it (604). The words of the refusal, the same for a drop and a paste; "" when it may go
const AU_KIND = "AUDIO CLIPS GO ON AUDIO TRACKS, NOTE CLIPS ON THE OTHERS.";
// fromAu: the clip is sound, as it was when copied (a paste) or as it is (a drag): the reader's 436
// on its own track, the kind as copied against the track's kind now (450)
const auWhy = (from, to, fromAu = from >= 0 && tr(from).type === 3) => from < 0 || to < 0 ? ""
  : from === to ? (fromAu === (tr(to).type === 3) ? "" : fromAu ? "THE CLIP COPIED IS SOUND, AND " + trackName(to) + " NOW HOLDS NOTES: IT IS NOT PASTED." : "THE CLIP COPIED HOLDS NOTES, AND " + trackName(to) + " IS NOW AN AUDIO TRACK: IT IS NOT PASTED.")
  : fromAu === (tr(to).type === 3) ? "" : AU_KIND;
// The sound file this page keeps for a place goes with a clip to another audio track (604): the engine gives it a place there, and once this page's copy of the
// project shows the clip landed, the file is kept under that place too. its: [{ t, snd, to, at }]: the sound (one more than its place) of track t that a clip
// plays, the track it went to, and which clip that is there, asked when it has landed. After the command just sent
const sndOf = (t, c) => { const a = clipOf(model, t, c).au; return a ? a[0] : 0; };
const itemAt = (t, at) => { const it = arrParse()[t].find((i) => i.at === at); return it ? it.clip : -1; };
function soundsGo(its) {
  const go = its.filter((i) => i.t !== i.to && i.snd && i.t >= 0 && i.t < 8 && i.to >= 0 && i.to < 8).map((i) => ({ ...i, file: userSamples.get(i.t + ":" + (i.snd - 1)) })).filter((i) => i.file);
  if (go.length) whenDone(() => {
    for (const i of go) { const n = sndOf(i.to, i.at()); if (n) keepFile(i.to, n - 1, { ...i.file, t: i.to, slot: n - 1 }); }
    keepSamples();
  });
}
// The copied clip into slot k of t (a track, or a return or the master below 0): the slot menu's PASTE HERE and Cmd+V, one
// code with one set of refusals (274; 287)
function pasteClip(t, k) {
  const sx = t < 0;
  if (!clipboard || clipboard.kind !== "clip") return say("NO CLIP IS COPIED YET. COPY A CLIP FIRST.");
  if ((clipboard.t < 0) !== sx) return say(sx ? "A CLIP OF A TRACK HOLDS NOTES: IT IS PASTED ONTO A TRACK. " + trackName(t) + "'S CLIPS HOLD LOCKS ONLY." : "A CLIP OF " + trackName(clipboard.t) + " HOLDS LOCKS ONLY: IT IS PASTED ONTO A RETURN OR THE MASTER.");
  if (noSlot(t, k)) return;
  if (t >= 0 && recSlot(t, k)) return say("SLOT " + (k + 1) + " OF " + trackName(t) + " IS BEING RECORDED INTO: NOTHING IS PASTED ONTO IT.");      // (as a drop onto it is refused: BETA-18-REVIEW-6 S10)
  { const why = auWhy(clipboard.t, t, !!clipboard.au); if (why) return say(why); }      // (the clip as it was copied: 436)
  const s0 = sentId; send("w_clipput", t, k);
  if (sentId !== s0) soundsGo([{ t: clipboard.t, snd: clipboard.snd, to: t, at: () => k }]);
  const id = sentId !== s0 ? sentId : 0, words = "PASTED INTO CLIP " + (k + 1) + " OF " + trackName(t);
  if (clipboard.t !== t) landSay(id, t, k, clipboard.nl | 0, words); else { landSay(id, t, k, 0, words, true); say(words + "."); }
}
// A clip dragged to another slot (docs/PAGE-CLIPS-SPEC.md 1, docs/M0-AUDIT.md 369): the slot under the pointer, a track's or (t below 0) a
// return's or the master's; null outside the session's slots
function slotAt() {
  if (arrange || !S || mouse.y < SY + HEAD || mouse.y >= MIXY || mouse.x < TOPX || bigOver()) return null;
  const col = Math.floor((mouse.x - TOPX) / CW), k = rowTop + Math.floor((mouse.y - SY - HEAD) / ROW);
  if (k < rowTop || k >= Math.min(ROWS, rowTop + VIS)) return null;
  return col < 8 ? { t: col, k } : col - 8 < nStrips() ? { t: -1 - (col - 8), k } : null;
}
const slotUsed = (t, k) => !!(((tr(t).used | (t >= 0 ? madeOf(t) : 0)) >> k) & 1);
const clipCarry = (t, k) => { if (!carry && slotUsed(t, k) && !(t >= 0 && recSlot(t, k))) carryUp({ label: clipName(t, k), clip: { t, k } }); };      // (an empty slot, or one being recorded into, is not carried: rule 9)
// let go: on another slot it moves there (with Alt held, a copy), replacing what is there; on itself, outside the slots, or after Escape nothing.
// A move or copy onto another track or return as PASTE HERE allows it, in its words; the moved clip, if it was the one chosen, is chosen where it lands
function clipDrop() {
  const q = carry && carry.clip, to = q && slotAt();
  if (!to || (to.t === q.t && to.k === q.k)) return;
  if ((to.t < 0) !== (q.t < 0)) return say(to.t < 0 ? "A CLIP OF A TRACK HOLDS NOTES: IT IS PASTED ONTO A TRACK. " + trackName(to.t) + "'S CLIPS HOLD LOCKS ONLY." : "A CLIP OF " + trackName(q.t) + " HOLDS LOCKS ONLY: IT IS PASTED ONTO A RETURN OR THE MASTER.");
  if (to.t >= 0 && recSlot(to.t, to.k)) return say("SLOT " + (to.k + 1) + " OF " + trackName(to.t) + " IS BEING RECORDED INTO: NOTHING IS MOVED ONTO IT.");
  if (auWhy(q.t, to.t)) return say(auWhy(q.t, to.t));      // (S10)
  const copy = altHeld, nm = carry.label, nl = (clipOf(model, q.t, q.k).locks || []).length;
  const chosen = q.t < 0 ? showMaster && strip === -1 - q.t && sselOf(-1 - q.t) === q.k : !showMaster && sel.t === q.t && sel.c === q.k;
  const s0 = sentId, snd = q.t >= 0 ? sndOf(q.t, q.k) : 0; send(copy ? "w_clipcopy" : "w_clipmove", q.t, q.k, to.t, to.k);
  if (sentId !== s0) soundsGo([{ t: q.t, snd, to: to.t, at: () => to.k }]);
  const id = sentId !== s0 ? sentId : 0;
  if (!copy && chosen) { if (to.t < 0) selectStrip(-1 - to.t, to.k); else select(to.t, to.k); }
  const words = nm + " OF " + trackName(q.t) + (copy ? " COPIED TO SLOT " : " MOVED TO SLOT ") + (to.k + 1) + (to.t !== q.t ? " OF " + trackName(to.t) : "");
  if (to.t !== q.t) landSay(id, to.t, to.k, nl, words); else { landSay(id, to.t, to.k, 0, words, true); say(words + "."); }
}
// A return's or the master's slot (t below 0) has the same rows, on its own clip, by the same commands (274)
function clipMenu(t, k) {
  const used = (tr(t).used | madeOf(t)) >> k & 1, on = tr(t).clip === k, sx = t < 0;
  if (sx) selectStrip(-1 - t, k); else select(t, k);
  openMenu(mouse.x, mouse.y, (sx || used ? clipName(t, k) : "CLIP " + (k + 1)) + " OF " + trackName(t), [
    { label: "RENAME", tip: "Give this clip a name of up to eleven letters", pick: () => nameClip(t, k) },     // (this slot, whatever the engine has chosen by the pick: V6, 334)
    { label: on ? "STOP" : "PLAY", tip: on ? "Stop " + trackName(t) : used ? "Play this clip" : "Play this empty slot: the track falls silent", pick: () => send("w_launch", t, on ? -1 : k) },
    { label: "COPY", tip: "Remember this clip as it is now, to paste it into another slot. " + CMDKEY + "+C does the same with its slot chosen", pick: () => copyClip(t, k) },
    { label: "CUT", tip: "Remember this clip and take it out of its slot, to paste it into another. Undo puts it back. " + CMDKEY + "+X does the same with its slot chosen", pick: () => cutClip(t, k) },
    { label: "PASTE HERE", tip: clipboard && clipboard.kind === "clip" ? "Put the copied clip in this slot, replacing what is there" : "No clip is copied yet", pick: () => pasteClip(t, k) },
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
    send("w_tracktype", t, 1, 0); deviceLetGo();
    say(nm + " IS NOW A SAMPLER." + (T.type === 4 ? "" : " ITS CLIPS AND EFFECTS WERE KEPT. UNDO BRINGS BACK WHAT IT WAS.")); return true;
  }
  if (T.type === 0) { send("w_engine", t, ei, pi); return true; }
  send("w_tracktype", t, 0, ei + 1); if (pi) send("w_engine", t, ei, pi); deviceLetGo();
  if (T.type !== 4) say(nm + (T.type === 2 ? "'S DRUM RACK" : "'S SAMPLER") + " WAS REPLACED BY " + ENGINES[ei] + ". ITS CLIPS AND EFFECTS WERE KEPT. UNDO BRINGS IT BACK.");
  return true;
}
// what an instrument's header lists to take its place: the sampler, and every synth
function instSwap(t) {
  const T = tr(t), name = names[t] || "TRACK " + (t + 1);
  return [{ label: "SAMPLER", on: T.type === 1, tip: "A sampler: one sound played across the keys. The track's sound is replaced", pick: () => putInst(t, -1) },
    ...ENGINES.map((nm, i) => ({ label: nm, on: T.type === 0 && T.engine === i, tip: nm + ": the track's sound is replaced", pick: () => { if (putInst(t, i) && T.type === 0) say(name + " IS NOW " + nm + " " + PRESETS[i][0]); } }))].sort(byLabel);
}
function addDeviceMenu(t, x, y) {
  const name = names[t] || "TRACK " + (t + 1), go = (type, eng, nm) => () => { send("w_tracktype", t, type, eng); deviceLetGo(); say(nm + " ADDED TO " + name + ". UNDO TAKES IT OUT AGAIN."); };
  openMenu(x, y, "ADD DEVICE", [{ label: "DRUM RACK", tip: "A kit: pads in two banks of sixteen, each a drum sampler or a drum synth", pick: go(2, 0, "A DRUM RACK") },
    { label: "SAMPLER", tip: "One sound played across the keys", pick: go(1, 0, "A SAMPLER") },
    ...ENGINES.map((nm, i) => ({ label: nm, tip: nm + ": a synth", pick: go(0, i + 1, nm) })),
    { label: "AUDIO", tip: "An audio track's player: its clips are sound, played in time. It has no sequencer", pick: go(3, 0, "THE AUDIO PLAYER") }].sort(byLabel));
}
function removeDevice(t) {
  const name = names[t] || "TRACK " + (t + 1);
  send("w_tracktype", t, 4); deviceLetGo(); say(name + "'S INSTRUMENT WAS TAKEN OUT. ITS CLIPS AND EFFECTS WERE KEPT. UNDO BRINGS IT BACK.");
}
// A rack onto track t (docs/DEVICES-PLAN.md 1.3): a kit's on a kit track, an instrument's on a synth track or an empty one
function rackMenu(t, x, y) {
  if (t < 0) return fxRackMenu(t, x, y);
  const T = tr(t), rows = T.type === 2 ? library.kits.filter(kitRack).map((k) => ({ label: k.name + "  KIT", tip: "Your rack " + k.name + ": its pads, effects, MIDI effects, modulators and macros in place of the track's. Undo brings these back", pick: () => setTimeout(() => loadKit(k, t, true), 0) }))
    : T.type === 0 || T.type === 4 ? library.presets.map((p) => [p, presetFor(p)]).filter(([, f]) => f.here && f.kind === "chain").map(([p, f]) => ({ label: p.name + "  " + f.device, tip: "Your rack " + p.name + ": " + f.device + " with its devices and macros in place of the track's. Undo brings these back", pick: () => loadChain(p, t, f) })) : [];
  rows.push(...fxRackRows(t));                          // effects racks, on every kind of track (281)
  if (!rows.length) return say("YOU HAVE NO RACK FOR " + trackName(t) + " YET. SAVE AS A RACK, IN THE SAME LIST, KEEPS ONE.");
  openMenu(x, y, "LOAD A RACK", rows);
}
// An effects rack (docs/M0-AUDIT.md 281): a chain of audio effects in order, with the macros, modulators and mappings it was saved
// with, and nothing that plays notes: the track rack's own text with the mark "effects" (library.js fxRackText), kept among your
// racks. Loaded on a track its effects take the place of the track's, and the track keeps its instrument, MIDI effects, macros,
// modulators, clips and name; on a return or the master its macros and modulators come too (the owner's rule)
const fxRack = (k) => kitKind(k.text).effects, kitRack = (k) => { const q = kitKind(k.text); return (q.chain || q.fx) && !q.effects; };
const fxName = (t) => (t < 0 ? SNAME[-1 - t] : trackName(t));
function fxChainOf(t) {                                 // t a track, or a return or the master (below 0): its effects in order, its modulators, its macros and mappings
  if (!model) return { fx: [], mods: [], mm: {} };
  if (t < 0) { const s = -1 - t; return { fx: stripPlaces(s).map((P0) => P0.dev), mods: (model.devices || []).filter((d) => d.role === "smod" && (d.at >> 3) === s).sort((a, b) => a.at - b.at), mm: (model.smm || [])[s] || {} }; }
  const T = model.tracks[t], L = T.devices || [];
  return { fx: L.filter((d) => d.role === "ins").sort((a, b) => a.at - b.at), mods: L.filter((d) => d.role === "mod").sort((a, b) => a.at - b.at), mm: T };
}
const fxCount = (t) => fxChainOf(t).fx.length;
function fxRackRows(t) {
  return library.kits.filter(fxRack).map((k) => ({ label: k.name + "  EFFECTS", tip: "Your effects rack " + k.name + ": its effects in place of " + fxName(t) + "'s" + (t < 0 ? ", with its macros and modulators" : "; the track keeps its instrument, MIDI effects, macros and modulators") + ". Undo brings these back", pick: () => setTimeout(() => loadFxRack(k, t), 0) }));
}
function stripRackBarMenu(s) {                          // a return's or the master's left bar, right-clicked: its effects as a rack (283)
  devMenuHere();
  const t = sxT(s);
  openMenu(mouse.x, mouse.y, SNAME[s] + " > RACK", [
    ...(fxCount(t) ? [{ label: "SAVE AS A RACK", tip: SNAME[s] + "'s effects, in order, with its macros and modulators, kept under a name as yours: an effects rack, for any track, return or the master. Its mix is not in it", pick: () => saveFxRackAsk(t) }] : []),
    { label: "LOAD A RACK", tip: "One of your effects racks in place of " + SNAME[s] + "'s effects, macros and modulators. Undo brings back what it had", pick: () => setTimeout(() => fxRackMenu(t, mouse.x, mouse.y), 0) }]);
}
function fxRackMenu(t, x, y) {                          // a return's or the master's LOAD A RACK: effects racks only
  const rows = fxRackRows(t);
  if (!rows.length) return say("YOU HAVE NO EFFECTS RACK YET. SAVE AS A RACK, IN THE SAME LIST, KEEPS " + fxName(t) + "'S EFFECTS AS ONE.");
  openMenu(x, y, "LOAD A RACK", rows);
}
function saveFxRackAsk(t) {
  if (!fxCount(t)) return say(fxName(t) + " HAS NO AUDIO EFFECT TO SAVE.");
  rename(sel.t, ...devNameAt(), { save: "ask", ask: (name) => saveFxRack(t, name), def: freeName(fxName(t), library.kits.filter(fxRack).map((q) => q.name)), what: "EFFECTS RACK" });
}
function saveFxRack(t, name) {
  const c = fxChainOf(t), n = c.fx.length;
  if (!n) return say(fxName(t) + " HAS NO AUDIO EFFECT TO SAVE.");
  const r = fxRackText(name, c.fx, c.mods, c.mm), had = library.kits.some((q) => sameName(q.name, r.name) && fxRack(q)), more = c.mods.length || (c.mm.nmac | 0) ? ", WITH ITS MACROS AND MODULATORS" : "";
  merge(library, { presets: [], kits: [{ name: r.name, text: r.text, sounds: [] }] }); keepLibrary();
  browseTo("RACKS"); browChoose("your effects rack" + r.name);
  say((had ? "REPLACED YOUR EFFECTS RACK " : "SAVED YOUR EFFECTS RACK ") + r.name + ": " + n + (n === 1 ? " EFFECT" : " EFFECTS") + more + ". IT IS IN THE BROWSER, UNDER YOUR RACKS" + (FRESH ? ", UNTIL THIS PAGE IS CLOSED." : "."));
}
function loadFxRack(k, t) {                             // t a track, or a return or the master (below 0)
  let n = 0;
  try { n = (JSON.parse(k.text).devices || []).filter((d) => d.role === "ins").length; } catch { return say("YOUR EFFECTS RACK " + k.name + " CANNOT BE READ."); }
  if (n > 4) return say("YOUR EFFECTS RACK " + k.name + " HOLDS " + n + " EFFECTS, AND " + fxName(t) + " HAS PLACES FOR FOUR. NOTHING WAS CHANGED.");
  send("w_kitload", t, k.text, false, false, true);
  say("LOADED YOUR EFFECTS RACK " + k.name + " ON " + fxName(t) + ": ITS " + (n === 1 ? "EFFECT" : n + " EFFECTS") + (t < 0 ? ", WITH ITS MACROS AND MODULATORS," : "") + " IN PLACE OF " + fxName(t) + "'S"
    + (t < 0 ? "" : ". ITS INSTRUMENT, MIDI EFFECTS, MACROS AND MODULATORS STAY") + ". UNDO BRINGS BACK WHAT IT HAD.");
}
function kindMenu(t, x, y) {
  const name = names[t] || "TRACK " + (t + 1), cur = tr(t).type;
  openMenu(x, y, name + " IS A", KINDS.map(([label, what], k) => ({ label: label + (k === cur ? "  NOW" : ""), on: k === cur, tip: k === cur ? name + " is " + what : "Make " + name + " " + what + ". Its clips, effects and mix are kept; its sound is replaced. Undo brings it back",
    pick: () => { if (k === cur) return; send("w_tracktype", t, k); deviceLetGo(); say(name + " IS NOW " + what.split(":")[0].toUpperCase() + ". ITS CLIPS AND EFFECTS WERE KEPT. UNDO BRINGS IT BACK."); } })));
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
  if (clipboard && clipboard.kind === "clip" && clipboard.t === t && clipboard.snd) used.add(clipboard.snd - 1);      // (what a clip copied or cut plays is in use too: 604)
  if (mine && !used.has(mine[0] - 1)) return mine[0] - 1;
  for (let i = 0; i < 16; i++) if (!used.has(i)) return i;
  return -1;
}
// Where a sound carried over audio track t would land (docs/M0-AUDIT.md 565): { c } a clip it goes into: the slot under the pointer, the clip an
// item under it plays (item: where that item is); { at } the timeline's sixteenth, for new clips there; else the track's chosen clip, as a
// double-click loads it. null: nothing is put there now (a slot or a timeline being written)
function audioSpot(t) {
  const own = { c: t === sel.t && !showMaster ? sel.c : Math.max(0, Math.min(15, tr(t).clip)), why: "chosen" };
  if (bigOver() || mouse.y >= TABY) return own;
  if (!arrange) { const q = slotAt(); return !q || q.t !== t ? own : recSlot(t, q.k) ? null : { c: q.k, why: "slot", fresh: !slotUsed(t, q.k) }; }
  if (mouse.x < TOPX + TLW) return own;
  if (arrWriting()) return null;
  const p = Math.max(0, Math.floor((mouse.x - TOPX - TLW + Math.round(arrX)) / (BWD / 16))), it = arrParse()[t].find((q) => p >= q.at && p < q.at + q.len);
  return it ? { c: it.clip, why: "item", item: it.at } : { c: -1, why: "line", at: afloor(p) };
}
const ownSpot = (t) => ({ c: t === sel.t && !showMaster ? sel.c : 0, why: "chosen" });
let spotNow = null;                                     // where the sound being let go lands: set by the drop for the load it calls, which takes it at once (takeSpot)
function atSpot(q, load) { spotNow = q; load(); spotNow = null; }
function takeSpot(t) { const q = spotNow; spotNow = null; return q || ownSpot(t); }
// A sound into an audio track where `spot` says. put(place): sends the sound into that place of the track's sixteen. path: what the project would
// call it; where the track holds that very sound already, that place is used again. The engine then makes the clip, or the timeline's clips, as long
// as the sound (AUDIO_LAY); a file it has not read yet is asked about again until it has
function audioInto(t, spot, name, put, path = "") {
  const held = (model.tracks[t].sounds || []).findIndex((q, i) => path && q === path && !(tr(t).miss >> i & 1)), place = held >= 0 ? held : audioPlace(t, spot.c);
  if (place < 0) { say(trackName(t) + " HOLDS SIXTEEN SOUNDS, WHICH IS ALL IT CAN. EMPTY A CLIP FIRST."); return false; }
  if (held < 0) put(place);
  const q = { id: 0, t, spot, place, name, until: performance.now() + 15000, again: 0, ans: null };
  proj.layWaits.push(q); layAsk(q);
  return true;
}
function layAsk(q) { const s0 = sentId; q.again = 0; send("w_audiolay", q.t, q.spot.c, q.spot.at | 0, q.place, q.spot.join); if (sentId !== s0) q.id = sentId; }
function layAnswer(a) {                                 // the engine's answer to one of them: done, how many clips play it; 0: not read yet; refused: its words are said as any refusal's
  const i = proj.layWaits.findIndex((q) => q.id && q.id === a.id); if (i < 0) return;
  const q = proj.layWaits[i]; q.id = 0;
  if (!a.ok) proj.layWaits.splice(i, 1);
  else if (a.result > 0) q.ans = a;
  else q.again = performance.now() + 120;
}
const lenWords = (n) => (n % 16 ? (n / 16 >= 1 ? (n / 16).toFixed(2).replace(/0$/, "") + " BARS" : n + (n === 1 ? " STEP" : " STEPS")) : n / 16 + (n === 16 ? " BAR" : " BARS"));
// An item just laid, copied, moved or cut: chosen at once, and its clip shown below as soon as the engine has made it (the owner, 582: the copy was
// marked on the timeline while the clip view went on with the clip it came from). Called straight after the command is sent; what the person
// chooses meanwhile stands
function arrPick(t, at) {
  const w = proj.arrWait, s = proj.selArr, quick = w && !w.ans && s && s.t === w.t && s.at === w.at;      // (the one before is not answered yet: it may be refused too, 815)
  lastPick = "item"; proj.selArr = { t, at }; proj.arrWait = { id: sentId, t, at, ans: null, had: quick ? w.had : s, was: quick ? [...w.was, w] : [] };
}
function arrPickAnswer(a) { const e = proj.arrWait && proj.arrWait.was.find((w) => w.id === a.id); if (e && a.ok) proj.arrWait.had = { t: e.t, at: e.at }; if (proj.arrWait && proj.arrWait.id === a.id) { if (a.ok) proj.arrWait.ans = a; else { const q = proj.arrWait, s = proj.selArr; proj.arrWait = null; if (s && s.t === q.t && s.at === q.at) proj.selArr = q.had; } } }      // (refused: what was chosen before is again, not a place with nothing on it, 813)
function arrPickWatch() {
  const q = proj.arrWait; if (!q || !q.ans || !revAt(q.ans.rev)) return;
  proj.arrWait = null;
  const it = proj.selArr && proj.selArr.t === q.t && proj.selArr.at === q.at ? arrParse()[q.t].find((i) => i.at === q.at) : null;
  if (it) arrShow(q.t, it);
}
function arrShow(t, it) { rowSelect(t, it.clip); lastPick = "item"; proj.selArr = { t, at: it.at }; }      // an item chosen, its clip with it
// ---- several items chosen at once (the owner, 19 December; 586): by a box drawn with Shift held, or with SELECT on, which is a finger's way; by Shift
// and a click, or with SELECT on a click, one more or one less. selArr is the first of them and its clip is the one shown; another item or an empty
// place pressed lets them go. arrMany: their places, [{ t, at }]; at least two, or none
let selMode = false;
const itemLetGo = () => { proj.selArr = null; }, itemsLetGo = () => { proj.arrMany = []; }, pointLetGo = () => { proj.selPt = null; };      // none chosen on the timeline: the item, several, the point
const boxing = () => selMode || mods.shift || shiftHeld;
const manyAt = (t, at) => proj.arrMany.some((q) => q.t === t && q.at === at);
function manyItems() {                                  // the chosen items as they are now, first to last; none unless there are two
  if (proj.arrMany.length < 2 || !S || !S.arr) return [];
  const rows = arrParse(), out = [];
  for (const q of proj.arrMany) { const it = rows[q.t].find((i) => i.at === q.at); if (it) out.push({ ...it, t: q.t }); }
  return out.sort((a, b) => a.at - b.at || a.t - b.t);
}
function manySet(list, show = true) {                   // chosen: these [{ t, at }]. One alone is chosen as a click chooses it
  proj.arrMany = list.length > 1 ? list.map((q) => ({ t: q.t, at: q.at })) : [];
  if (!list.length) { proj.selArr = null; return; }
  if (!show) return;
  const f = list.reduce((a, b) => (b.at < a.at || (b.at === a.at && b.t < a.t) ? b : a)), it = arrParse()[f.t].find((i) => i.at === f.at);
  deviceLetGo(); if (it) arrShow(f.t, it);
}
function manyFollow() {                                 // let go once the first of them is not the chosen item any more
  if (proj.arrMany.length && !(proj.selArr && manyAt(proj.selArr.t, proj.selArr.at))) proj.arrMany = [];
}
function manyToggle(t, at) {
  const had = proj.arrMany.length ? proj.arrMany : proj.selArr && arrParse()[proj.selArr.t].some((i) => i.at === proj.selArr.at) ? [{ ...proj.selArr }] : [];
  manySet(had.some((q) => q.t === t && q.at === at) ? had.filter((q) => q.t !== t || q.at !== at) : [...had, { t, at }]); manySay();
}
const manySay = () => say(proj.arrMany.length ? proj.arrMany.length + " CLIPS ARE CHOSEN. DRAG ONE: THEY ALL MOVE." : proj.selArr ? "ONE CLIP IS CHOSEN." : "NO CLIP IS CHOSEN.");
function whenDone(fn, no) { proj.doneWaits.push({ id: sentId, fn, no, ans: null }); }      // after the command just sent: when it is done and this page's copy shows it. Refused: nothing, its words are said; or no(answer) is what is done, and says it
function sayDone(words) { whenDone(() => say(words)); }      // what the command just sent did, said once it is done: refused, the engine's own words are all that is said (813: it said IS SPLIT, IS MOVED TO, ADDED before it knew)
function doneAnswer(a) {                                // (a command may have more than one thing follow it.) 1: refused, and one of them has said so
  let told = 0;
  for (const q of proj.doneWaits.filter((w) => w.id === a.id)) if (a.ok) q.ans = a; else { proj.doneWaits.splice(proj.doneWaits.indexOf(q), 1); if (q.no) { q.no(a); told = 1; } }
  return told;
}
function doneWatch() { for (const q of [...proj.doneWaits]) if (q.ans && revAt(q.ans.rev)) { proj.doneWaits.splice(proj.doneWaits.indexOf(q), 1); q.fn(q.ans); } }
// where the chosen items would go: by dt sixteenths and dr rows, held so none is before bar 1 and none leaves its kind of row (tracks, or returns and master;
// an audio clip on an audio track's row, a note clip on another's)
function manyFit(its, dt, dr) {
  dt = Math.max(dt, -Math.min(...its.map((i) => i.at)));
  const ok = (d) => its.every((i) => { const b = i.t + d; return b >= 0 && b < ANR && (b >= 8) === (i.t >= 8) && rowAudio(i.t) === rowAudio(b); });
  while (dr && !ok(dr)) dr -= Math.sign(dr);
  return { dt, dr };
}
function manyMove(dt, dr, copy) {
  if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
  const its = manyItems(); if (!its.length || (!dt && !dr)) return;
  const snds = dr ? its.map((i) => ({ t: i.t, snd: i.t < 8 ? sndOf(i.t, i.clip) : 0, to: i.t + dr, at: () => itemAt(i.t + dr, i.at + dt) })) : [];
  send("w_arrgroup", copy ? 1 : 0, dt, dr, its.map((i) => [i.t, i.at]));
  soundsGo(snds);
  whenDone(() => { manySet(its.map((i) => ({ t: i.t + dr, at: i.at + dt }))); say(its.length + " CLIPS ARE " + (copy ? "COPIED." : "MOVED.")); });
}
function manyDel() {
  if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
  const its = manyItems(); if (!its.length) return;
  send("w_arrgroup", 2, 0, 0, its.map((i) => [i.t, i.at])); proj.arrMany = []; proj.selArr = null; sayDone(its.length + " CLIPS ARE DELETED. UNDO BRINGS THEM BACK.");
}
function manyCopy(cut, its = manyItems()) {              // held by the engine, their clips with them, so they paste when they are gone too. its: one alone, cut (734)
  if (cut && arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
  if (!its.length) return;
  const name = rowClip(its[0].t, its[0].clip), shape = its.map((i) => ({ t: i.t, at: i.at, len: i.len, snd: i.t < 8 ? sndOf(i.t, i.clip) : 0 }));
  send("w_arrgroup", 3, 0, 0, its.map((i) => [i.t, i.at]));
  whenDone(() => {                                      // (said, and for a cut taken off, only once the engine holds them: one refused, as more than it can hold, leaves them where they are, and what was copied before: 598)
    proj.arrCopy = { many: its.length, held: true, name, t: Math.min(...its.map((i) => i.t)), shape, base: Math.min(...its.map((i) => i.at)), cb: clipboard };
    if (cut) { gest.begin(); send("w_arrgroup", 2, 0, 0, its.map((i) => [i.t, i.at])); proj.arrMany = []; proj.selArr = null; }
    say((its.length > 1 ? its.length + " CLIPS ARE " : name + " IS ") + (cut ? "CUT." : "COPIED."));
  });
}
function manyPaste(at, dr, quiet = false) {             // the first at sixteenth at, dr rows from where they were. quiet: its words are the caller's
  const q = proj.arrCopy; send("w_arrgroup", 4, at, dr);
  if (quiet) { soundsGo(q.shape.map((i) => ({ t: i.t, snd: i.snd, to: i.t + dr, at: () => itemAt(i.t + dr, i.at - q.base + at) }))); return whenDone(() => manySet(q.shape.map((i) => ({ t: i.t + dr, at: i.at - q.base + at })))); }
  soundsGo(q.shape.map((i) => ({ t: i.t, snd: i.snd, to: i.t + dr, at: () => itemAt(i.t + dr, i.at - q.base + at) })));
  whenDone(() => manySet(q.shape.map((i) => ({ t: i.t + dr, at: i.at - q.base + at }))));
  sayDone((q.many > 1 ? q.many + " CLIPS ARE" : q.name + " IS") + " PASTED AT " + posWords(at).toUpperCase() + ".");
}
const manySpan = (its) => { const a = Math.min(...its.map((i) => i.at)), n = Math.max(...its.map((i) => i.at + i.len)) - a; return Math.ceil(n / agrid()) * agrid(); };
function manyMenu(t, line) {
  const n = manyItems().length;
  openMenu(mouse.x, mouse.y, n + " CLIPS", [
    { label: "COPY", tip: "Remember them all, to paste with PASTE HERE or " + CMDKEY + "+V at the playhead", pick: () => manyCopy(false) },
    { label: "CUT", tip: "Remember them all and take them off the timeline", pick: () => manyCopy(true) },
    { label: "DUPLICATE", tip: "Lay a copy of them all straight after them, on the grid", pick: () => manyMove(manySpan(manyItems()), 0, true) },
    { label: "DELETE", tip: "Take them all off the timeline. Undo brings them back", pick: () => manyDel() },
    { label: "CHOOSE NONE", tip: "Let them go", pick: () => { proj.arrMany = []; proj.selArr = null; } }, { sep: true }, ...pasteRows(t, line)]);
}
// The box: from where the press began to the pointer, what it covers chosen as it grows; with Shift, beside what was chosen. Held at the timeline's edge it goes on
function boxStart(p, posF) { return (proj.itemBox = { p0: posF(p.x), p1: posF(p.x), y0: p.y + proj.arrY, y1: p.y + proj.arrY, base: (mods.shift || shiftHeld) ? (proj.arrMany.length ? [...proj.arrMany] : proj.selArr ? [{ ...proj.selArr }] : []) : [], moved: false }); }
function boxTake(posF) {
  const q = proj.itemBox; if (!q) return;
  q.p1 = posF(mouse.x); q.y1 = mouse.y + proj.arrY; q.moved = true;
  const a = Math.min(q.p0, q.p1), b = Math.max(q.p0, q.p1), ya = Math.min(q.y0, q.y1) - proj.arrY, yb = Math.max(q.y0, q.y1) - proj.arrY, rows = arrParse(), got = [...q.base];
  for (let t = 0; t < ANR; t++) if (ARY[t] < yb && ARY[t] + arrRowH(t) > ya) for (const it of rows[t]) if (it.at < b && it.at + it.len > a && !got.some((g2) => g2.t === t && g2.at === it.at)) got.push({ t, at: it.at });
  proj.arrMany = got; proj.selArr = got.length ? { t: got[0].t, at: got[0].at } : null;
}
function boxEnd(kept) { const q = proj.itemBox; proj.itemBox = null; if (q && q.moved && kept) { lastPick = "item"; manySet(proj.arrMany); lastPick = "item"; manySay(); } }
function soundLandWatch() {
  for (const q of [...proj.layWaits]) {
    if (q.again && performance.now() >= q.again) { if (performance.now() > q.until) { proj.layWaits.splice(proj.layWaits.indexOf(q), 1); say("COULD NOT READ " + q.name + "."); } else layAsk(q); continue; }
    if (!q.ans || !revAt(q.ans.rev)) continue;
    proj.layWaits.splice(proj.layWaits.indexOf(q), 1);
    if (q.then) { q.then(q); continue; }                  // (what a render made: its own words, 732)
    const { spot, t } = q, nm = trackName(t);
    if (spot.why === "line") {
      const run = arrParse()[t].filter((i) => i.at >= spot.at && i.own).sort((a, b) => a.at - b.at).slice(0, q.ans.result), len = run.reduce((n, i) => n + i.len, 0);
      if (run[0]) { arrShow(t, run[0]); auUsed(t, run[0].clip); } else { select(t, t === sel.t ? sel.c : Math.max(0, Math.min(15, tr(t).clip))); lastPick = "item"; proj.selArr = { t, at: spot.at }; }
      say(q.name + " IS ON THE TIMELINE OF " + nm + " AT " + posWords(spot.at).toUpperCase() + ": " + (inTime() ? tlLen(len).toUpperCase() : lenWords(len)) + (run.length > 1 ? ", IN " + run.length + " CLIPS" : "") + ".");
    } else if (spot.why === "item") {
      auUsed(t, spot.c);
      rowSelect(t, spot.c); lastPick = "item"; proj.selArr = { t, at: spot.item }; say(q.name + " IS WHAT " + rowClip(t, spot.c) + " OF " + nm + " PLAYS NOW.");
    } else {
      select(t, spot.c);
      const cq = clipOf(model, t, spot.c), len = cq.len | 0, cut = cq.au && cq.au[2] < 0.999 ? ", AS MUCH AS A CLIP HOLDS: ON THE TIMELINE THE WHOLE OF IT FITS" : "";      // (its own length and speed: 571)
      say(spot.fresh ? q.name + " IS A NEW CLIP IN SLOT " + (spot.c + 1) + " OF " + nm + ": " + lenWords(len) + cut + "." : "LOADED " + q.name + " INTO " + clipWord(t, spot.c) + " OF " + nm + ": " + lenWords(len) + cut + ".");
    }
  }
}
// The mark of where a carried sound would land: the slot, the item, or the sixteenth on the timeline. true: drawn, in place of the track's frame
function audioMark(t) {
  const q = audioSpot(t), c = tcol(t);
  if (!q) return true;
  if (q.why === "slot") { box(TOPX + t * CW + 1, rowY(q.c), CW - 3, ROW - 1, c); return true; }
  const pw = BWD / 16, gx = TOPX + TLW, x = (p) => gx + Math.round(p * pw) - Math.round(arrX), h = arrRowH(t) - 1;
  if (q.why === "item") { const it = arrParse()[t].find((i) => i.at === q.item), a = Math.max(gx, x(it.at)), b = Math.min(W, x(it.at + it.len)); box(a, ARY[t], Math.max(3, b - a), h, INK); return true; }
  if (q.why === "line") {                               // from its sixteenth on: as long as it is, where its length is known (it was heard)
    const pcm = hearing && carry && hearing.label === carry.label && hearing.pcm, n = pcm ? Math.max(1, Math.ceil(pcm.length / (pcm.rate || 44100) * S.state[1] / 15 - 0.02)) : 0, a = Math.max(gx, x(q.at)), b = Math.min(W, n ? x(q.at + n) : a + 24);
    rect(a, ARY[t], 2, h, INK); rect(a, ARY[t], Math.max(3, b - a), 1, INK); rect(a, ARY[t] + h - 1, Math.max(3, b - a), 1, INK); if (n) rect(Math.max(a, b - 1), ARY[t], 1, h, INK);
    return true;
  }
  return false;
}
function drawEdit() {                                   // a name being typed: over its track's header, wide enough for all of it
  if (!edit) return;
  const t = edit.t, c = edit.scene !== undefined ? ACC.top : tcol(t), ex = edit.x, ey = edit.y, v = nameIn.value;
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
// A session clip's name (608): its own name wins; else, for a clip that plays a sound, that sound's name, as its device shows it; "" for
// neither, where each place puts CLIP n, SLOT n or the number. Nothing is stored: renaming still wins, and a name cleared brings the sound's back
const clipSound = (t, c) => { const a = model && t >= 0 && t < 8 && clipOf(model, t, c).au, path = a && (model.tracks[t].sounds || [])[a[0] - 1]; return path ? soundName(CAT, path) : ""; };
const slotName = (t, c) => (cnames[t] && cnames[t][c]) || clipSound(t, c);
const clipName = (t, c) => t < 0 ? sclipName(-1 - t, c) : c >= 16 ? (model && clipOf(model, t, c).name) || "OWN CLIP" : slotName(t, c) || "CLIP " + (c + 1);      // (an own clip keeps the name it had)
// .. and by its slot's number, where the slot is what is meant: CLIP n; a timeline's own clip has no slot, so it is its name or OWN CLIP there too, never CLIP 17 (813), nor
// CLIP 1, the name an unnamed one keeps from the clip it was made from, which is still there (815)
const clipWord = (t, c, w = "CLIP ") => { if (c < 16) return w + (c + 1); const nm = clipName(t, c); return /^CLIP \d+$/.test(nm) ? "OWN CLIP" : nm; };
// What is done to a slot, asked of a timeline's own clip, which has none: said, and true (815: it spoke of SLOT 17)
const noSlot = (t, c) => c >= 16 && (say(clipWord(t, c) + " OF " + trackName(t) + " IS ON THE TIMELINE, IN NO SLOT. CHOOSE A SLOT, OR WORK ON IT IN ARRANGE."), true);
// Where a name is typed when its caller has no place of its own for it (docs/M0-AUDIT.md 109): over the thing that was
// pressed or right-clicked to ask for it, a row of the browser at its name. nameSpot: that thing, as it was drawn.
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
  nameIn.value = edit.raw ? edit.def : edit.save !== undefined ? tidy(edit.def) : edit.scene !== undefined ? snames[edit.scene] || "" : edit.clip !== undefined ? (model && clipOf(model, t, edit.clip).name) || "" : names[t] || "";
  edit.was = nameIn.value;                              // (a clip's name from the project itself, a timeline's own too; renameEnd looks whether it was changed: 813)
  nameIn.style.left = Math.max(0, Math.min(r.left + (BWID + x) * k, innerWidth - 124)) + "px"; nameIn.style.top = Math.max(0, Math.min(r.top + y * k, innerHeight - 24)) + "px";
  nameIn.focus({ preventScroll: true }); nameIn.select();     // (the hidden field kept inside the window: past its right edge it widened the page, which then scrolled sideways, 282)
}
function renameEnd(ok) {
  if (!edit) return;
  const e = edit, t = e.t, name = nameIn.value.replace(/[^ -~]/g, "").replace(/\|/g, "").trim().slice(0, e.max || 11);
  edit = null;
  if (e.save === "sclip" && nameIn.value === e.was) { }                  // (a return's or the master's clip: as a track's, below)
  else if (e.save !== undefined) { if (ok) { if (e.ask) e.ask(name); else if (e.save === "kit" || e.save === "chain") saveKit(t, name, e.save === "chain"); else if (e.save === "synthchain") saveChain(t, name); else savePreset(t, e.save, name, e.pad); } }
  else if (ok && (e.scene !== undefined || e.clip !== undefined) && nameIn.value === e.was) { }      // (shut as it was opened: nothing is sent, so there is no step of undo that undoes nothing, and an empty slot stays one: 813)
  else if (ok && e.scene !== undefined) { snames[e.scene] = name; send("w_scenename", e.scene, name); say(name ? "SCENE " + (e.scene + 1) + " IS NOW " + name : "SCENE " + (e.scene + 1) + " HAS NO NAME"); }
  else if (ok && e.clip !== undefined) { (cnames[t] = cnames[t] || [])[e.clip] = name; send("w_clipname", t, e.clip, name); say(name ? (e.clip < 16 ? "CLIP " + (e.clip + 1) : "OWN CLIP") + " OF " + (names[t] || "") + " IS NOW " + name : "THE CLIP HAS NO NAME"); }
  else if (ok && name && name !== names[t]) { names[t] = name; send("w_rename", t, name); say("TRACK " + (t + 1) + " IS NOW " + name); }
  cv.focus();
}
function nameScene(k) { if (arrange) setArrange(false); showRow(k); rename(0, Math.max(0, W - 88), rowY(k) + ((ROW - HEAD) >> 1), { scene: k }); }
// the shown clip: a return's or the master's by its own name, never the hidden track's (BETA-18-REVIEW-2 R1, 304); or the slot a menu was
// opened on, named by the menu, never by what the engine has chosen by then (BETA-18-REVIEW-3 V6, 334). Off the rows shown: where it can be seen
function nameClip(t = shownT(), c = shownC()) {
  if (t < 0) return rename(0, ...(!arrange && rowShown(c) ? [Math.min((8 - 1 - t) * CW, W - 88), rowY(c) + ((ROW - HEAD) >> 1)] : spotAt()), { save: "sclip", def: sclipOf(-1 - t, c).name, ask: (n2) => { send("w_clipname", t, c, n2); say(n2 ? (c < 16 ? "CLIP " + (c + 1) : "OWN CLIP") + " OF " + trackName(t) + " IS NOW " + n2 : "THE CLIP HAS NO NAME"); } });
  if (!arrange && rowShown(c)) rename(t, Math.min(t * CW, W - 88), rowY(c) + ((ROW - HEAD) >> 1), { clip: c }); else rename(t, ...spotAt(), { clip: c });
}
function nameLetGo() { const had = !!edit; renameEnd(false); return had; }      // the box shut, its name not given
nameIn.addEventListener("keydown", (e) => { e.stopPropagation(); if (e.key === "Enter") renameEnd(true); else if (e.key === "Escape") renameEnd(false); });
nameIn.addEventListener("keyup", (e) => e.stopPropagation());
nameIn.addEventListener("blur", () => renameEnd(true));

// ---------------------------------------------------------------- the arrange view: the tracks' clips along a timeline
// Each track is a row and time runs across in bars. An item is one of the track's clips for a number of bars. Drag
// across an empty stretch to lay the track's chosen clip there (its C button chooses which); drag an item to move it
// and its right edge to change its length; Delete takes the chosen one out. On the ruler a click moves the playhead.
// Over the ruler, the loop strip (docs/M0-AUDIT.md 512): the loop drawn in it, dragged by its ends or its middle, or
// drawn anew where there is none; a click on it, or on the LOOP switch at the ruler's left, turns it on or off. What
// plays is each track's own: its arrangement or its session (527), whatever view is up.
// The timeline counts in sixteenths, sixteen to a bar (docs/mockups/arranger/NOTES.md 3). GRID: what laying, moving,
// trimming, splitting, the loop, the playhead's click and a lane's points land on. BWD: a bar's width in dots, any
// whole number from what shows the whole song (743; 12 where it fits so) to the timeline's whole width, never under 96 (513, 556): the page's own (ui.abwd), the project keeping the nearest of the four steps. The track list is 14 dots wider than it was, for each track's lanes button (5).
const LSH = 10;                                         // the loop strip's height, over the ruler (512; 10 dots with its handles, 523)
let TLW = 135;                                          // the width of the timeline's heads: whole, the tracks' numbers only (791), or a phone's narrow ones (20-phone-layout.js, 799)
const TLNUM = 18, APAT = ["d25", "d50", "d75", "hl", "vl", "d12", "d25", "d50"], HEADC = ACC.clip;
const AGRID = [16, 8, 4, 2, 1], AGRIDW = ["BAR", "HALF BAR", "BEAT", "1/8", "1/16"], AZOOM = [12, 24, 48, 96];
let BWD = 24, arrGW = 421, arrSong = 16;                // arrGW: the timeline's width in dots, arrSong: the bars up to the end of what lies on it, both as last drawn (556, 743)
// The zoom's one clamp: in until one bar fills the timeline (556); out until the whole song shows, a bar 12 dots wide or less, down to 1 (743). A song made shorter while it is further out than that stays as it is
const arrZMax = () => Math.max(96, arrGW), arrZMin = () => Math.max(1, Math.min(12, Math.floor((arrGW - 4) / arrSong))), arrZClamp = (bw) => Math.max(Math.min(arrZMin(), BWD), Math.min(arrZMax(), bw));
const arrWhole = () => BWD < 12 && BWD <= arrZMin() && arrSong * BWD <= arrGW, dotsWide = (n) => n + (n === 1 ? " dot" : " dots") + " wide";
const arrZSaid = () => say(((arrWhole() ? "The whole song is in view: a bar is " : "A bar is ") + dotsWide(BWD) + ".").toUpperCase());
const arrZStep = () => AZOOM.reduce((b, z, i) => (Math.abs(z - BWD) < Math.abs(AZOOM[b] - BWD) ? i : b), 0);      // the nearest of the project's four steps
// GRID and zoom are the project's (the owner, audit 183): the engine keeps them, read here from its state
const gridI = () => S ? Math.min(4, (S.state[8] >> 15) & 7) : 0, zoomI = () => S ? (S.state[8] >> 18) & 3 : 1;
const agrid = () => AGRID[gridI()];
const asnap = (p) => Math.max(0, Math.round(p / agrid()) * agrid());       // the grid line nearest
const afloor = (p) => Math.max(0, Math.floor(p / agrid()) * agrid());      // the grid line at or before
// The arranger's zoom (513): dragged up or down on the ruler (left or middle button), the wheel over the ruler, or
// Cmd or Ctrl with the wheel over the timeline. The time under the pointer stays under it. The width is the page's
// (ui.abwd), any whole number of dots from arrZMin to the timeline's width (arrZMax); the project keeps the nearest of 12, 24, 48 and 96, sent when a
// zoom ends (answer 1). A project loaded or a page opened starts from the project's step (projectGone)
let arrZ0 = null, arrWheel = null;                      // a drag's zoom as it began; a wheel's, until it has been still 300 ms (answer 8)
// asked for by a phone's page (20-phone-layout.js, 799): the timeline's place, SELECT, the heads' width, no item chosen
function arrAlong(x) { arrX = Math.max(0, x); return arrX; }
function selectTurn() { selMode = !selMode; }
function headsWide(w) { TLW = w; }
function itemLet() { proj.selArr = null; }
function arrZoomAt(bw, at, ax) { const nb = Math.round(arrZClamp(bw)); ui.abwd = nb; BWD = nb; arrX = arrWhole() ? 0 : Math.max(0, at * nb - ax); }
function arrZoomEnd(bw0) {
  if (BWD === bw0) return;
  keep();
  const zi = arrZStep();
  if (zi !== zoomI()) send("w_arrgrid", -1, zi);
  arrZSaid();
}
function arrWheelZoom(dy, at, ax) {
  if (!arrWheel) arrWheel = { f: BWD, bw0: BWD, t: 0 };
  arrWheel.f = arrZClamp(arrWheel.f * Math.exp(-dy * 0.004));
  arrZoomAt(arrWheel.f, at, ax);
  clearTimeout(arrWheel.t); arrWheel.t = setTimeout(() => { const w = arrWheel; arrWheel = null; if (w) arrZoomEnd(w.bw0); }, 300);
}
const pinchTip = (where) => lastPtr === "mouse" ? "" : ". Pinch two fingers anywhere over " + where + " to zoom too";      // (told to a finger alone, 700)
const posWords = (p) => inTime() ? placeClock(p) : "bar " + (Math.floor(p / 16) + 1) + (p % 16 ? ", sixteenth " + (p % 16 + 1) : "");
function pickIs(what) { lastPick = what; }
let lastPick = "";                                     // what a press or a list's row chose last, where Delete looks first: "point" (a timeline lane's point), "item" (a timeline item), or "" (the design session's P1, P2: docs/M0-AUDIT.md 358)
// The pencil and the box (docs/ARRANGER-STRIPS-SPEC.md 8, audit 530): Cmd or Ctrl and a drag along a lane draws, a point at the
// start of each grid step passed at the pointer's height, the points already in it taken out (ARR_SPAN), one step of undo; a drag
// on an empty place of a lane draws a box, the points in it chosen (Shift adds to the choice), drawn in a white box as a chosen
// point is; Delete, or DELETE THE POINTS, takes the chosen out
let arrBox = null, arrPen = null;      // the box being drawn; the stroke being drawn
const PENCIL = 'url("data:image/svg+xml,' + encodeURIComponent('<svg xmlns="http://www.w3.org/2000/svg" width="16" height="16"><path d="M1 15 L3 10 L12 1 L15 4 L6 13 Z" fill="#eae6d4" stroke="#0f1219"/><path d="M1 15 L3 10 L6 13 Z" fill="#0f1219"/></svg>') + '") 1 15, crosshair';
const chosenPt = (t, id, p) => !!proj.selPts && proj.selPts.t === t && proj.selPts.id === id && proj.selPts.pos.has(p);
function arrPointsDel() {
  if (!proj.selPts || !proj.selPts.pos.size) return;
  const { t, id, pos } = proj.selPts, L = alaneAt(t, id), nm = laneName(t, id), n = pos.size;
  for (const p of [...pos].sort((a, b) => a - b)) send("w_arrlane", t, 1, L.param, p, 0, id);
  proj.selPts = null; proj.selPt = null;
  say(n + " POINTS OF " + nm + " ARE TAKEN OUT.");
}
let arrAlt = false, arrange = false, arrX = 0, ghost = null, ARH = 20, lastLoop = [0, 64];
// A track's lanes on the timeline (docs/mockups/33-seq-record-buttons.png, and the arranger's notes 5): its mixer's
// moves, written while the session is recorded into the arrangement with "knob moves are written" on, or drawn here
// by hand, and played when the arrangement plays. The lanes a track shows (its right-click on the lanes button), each
// its own height, under it unless folded away. ARY: where each track's row begins, its lanes counted in
// The lanes as the engine keeps them (docs/M0-AUDIT.md 516, 525): a timeline's "alanes", four numbers a lane (the device's
// id, 0 for the mixer; the value's id, the mixer's by ARR_LANE's numbers; shown; its height), whether they are folded
// ("alfold"), and the points ("apts": sixteenth, lane, value). A lane is named by its number among them
const ALH = 18, ALN = ["LEVEL", "PAN", "SEND A", "SEND B", "MUTE"];
let ARY = Array.from({ length: 11 }, (_, t) => 34 + t * 20);
// The arranger's rows (docs/ARRANGER-STRIPS-SPEC.md 3, audit 526): the eight tracks, then RETURN A, RETURN B and MASTER
// (rows 8, 9, 10: the engine's FD_NT + s). A strip's row is the lane owner -1 - s to the rest of the page
const rowPT = (t) => (t < 8 ? t : -1 - (t - 8)), rowCol = (t) => (t < 8 ? tcol(t) : SCOL[t - 8]), rowName = (t) => (t < 8 ? names[t] || "" : SNAME[t - 8]);
const rowClip = (t, c) => clipName(rowPT(t), c), rowAudio = (t) => t < 8 && tr(t).type === 3, rowKind = (t) => (t < 8 ? 0 : 1);
const rowMix = (t) => (t < 8 ? [0, 1, 2, 3, 4] : t < 10 ? [0, 1, 4] : [0]);      // the mixer's values a row's lanes can be: a return's level, pan and mute; the master's level
const rowTl = (t) => (!model ? null : t < 8 ? model.tracks[t] : (model.stl && model.stl[t - 8]) || null);      // a row's timeline: a track's (t 0 to 7), a strip's (8 + s)
function rowLanes(t) { const L = (rowTl(t) && rowTl(t).alanes) || [], out = []; for (let i = 0; i + 3 < L.length; i += 4) out.push({ n: i >> 2, inst: L[i] >>> 0, param: L[i + 1] | 0, show: !!L[i + 2], h: L[i + 3] | 0 || ALH }); return out; }
const rowFold = (t) => !!(rowTl(t) && rowTl(t).alfold);
const laneOf = (t, inst, param) => (rowLanes(t).find((l) => l.inst === inst && l.param === param) || { n: -1 }).n;      // a value's lane, or -1
const alaneAt = (t, n) => (n < 0 ? { n, inst: 0, param: -1 - n, show: false, h: ALH } : rowLanes(t)[n] || { n, inst: 0, param: 0, show: false, h: ALH });      // (n below 0: the mixer's value -1 - n, which has no lane yet: the clip editor's view of the timeline under an item)
const laneFlip = (L) => L.inst === 0 && L.param === 4;      // the mute's lane: low is muted
// A lane of a device's value (528): its device and value as the clip's lanes find them (laneDevOf, laneType, laneQ), named by
// both ("FILTER CUTOFF", answer 16); a device taken out leaves the lane asleep, named as last seen with " (GONE)" after it
const laneNames = new Map();                            // a device lane's name as last seen: "t:inst:param"
function laneQOf(t, L) {
  if (!L.inst || !model || !CAT) return null;
  const dev = laneDevOf(rowPT(t), L.inst), type = laneType(dev), q = laneQ(dev, type, L.param);
  return q ? { dev, type, q } : null;
}
const laneGone = (t, n) => { const L = alaneAt(t, n); return L.inst !== 0 && !laneQOf(t, L); };
function laneName(t, n) {
  const L = alaneAt(t, n);
  if (L.inst === 0) return ALN[L.param] || "VALUE";
  const D = laneQOf(t, L), key = t + ":" + L.inst + ":" + L.param;
  if (!D) return (laneNames.get(key) || "VALUE") + " (GONE)";
  const nm = (laneDev(D) + " " + (D.q.name || D.q.label)).toUpperCase();
  laneNames.set(key, nm);
  return nm;
}
const aPoints = (t) => ((rowTl(t) && rowTl(t).apts) || []).length > 0;
const ALHMAX = 432;                                     // a lane's tallest: six times the 72 it was (528)
const arrLanes = (t) => (rowFold(t) ? [] : rowLanes(t).filter((l) => l.show).map((l) => ({ ...l, id: l.n, h: Math.max(ALH, Math.min(ALHMAX, l.h)) })));
const arrLanesH = (t) => arrLanes(t).reduce((n, l) => n + l.h, 0);
// A row's height (docs/ARRANGER-FEEDBACK-SPEC.md 4, audit 560): small, the one computed for them all (ARH), until its lower edge is
// dragged; then its own ("ah", ARR_VIEW 3), up to 432, and never under small
const arrRowH = (t) => Math.max(ARH, Math.min(ALHMAX, (rowTl(t) && rowTl(t).ah) | 0)), ARTALL = 40;      // ARTALL: from here a row shows its clips' notes or sound
const arrRowAt = (y) => { for (let t = 0; t < ANR; t++) if (y >= ARY[t] && y < ARY[t] + arrRowH(t)) return t; return -1; };
const mixVal = (id, v) => id === 4 ? (v > 0.5 ? "MUTED" : "ON") : id === 1 ? (Math.abs(v - 0.5) < 0.01 ? "CENTRE" : Math.round(Math.abs(v - 0.5) * 200) + (v < 0.5 ? " LEFT" : " RIGHT")) : Math.round(v * 100) + "%";
const laneVal = (t, n, v) => { const L = alaneAt(t, n); if (L.inst === 0) return mixVal(L.param, v); const D = laneQOf(t, L); return D ? String(laneWords(D.q, v)) : String(v); };
function lanePts(t, n) { const a = (rowTl(t) && rowTl(t).apts) || [], pts = []; for (let i = 0; i + 2 < a.length; i += 3) if (a[i + 1] === n) pts.push([a[i], a[i + 2]]); return pts.sort((p, q) => p[0] - q[0]); }
// One lane's row: x0, where the timeline's first sixteenth is drawn, and pw the dots a sixteenth. Worked on by hand: a
// click on an empty place puts a point there (on the grid in time, at the pointer's height in value); a point is
// dragged, in time between its neighbours and in value; a double click, Delete or its right-click takes it out.
// While the session is written here the timeline is for looking (writing: why not)
function arrLane(t, id, y, h, gx, gw, x0, pw, from = 0, to = 1e9, writing = null) {      // id: the lane's number
  const L = alaneAt(t, id), pts = lanePts(t, id), c = rowCol(t), name = rowName(t), flip = laneFlip(L), ih = h - 2, nm = laneName(t, id), put = (at, v) => send("w_arrlane", t, 0, L.param, at, v, id >= 0 ? id : -1);
  const D = laneQOf(t, L), Q = D && D.q, jump = flip || (!!Q && Q.kind !== 0);      // (a device's value in its own units, as a lock's: laneN, laneV; one that moves in steps is held from point to point, 528)
  const N = (v) => (Q ? laneN(Q, v) : flip ? 1 - v : Math.max(0, Math.min(1, v))), V = (n) => (Q ? laneV(Q, n) : flip ? (1 - n > 0.5 ? 1 : 0) : n);
  const yv = (v) => y + ih - 2 - Math.round(N(v) * (ih - 4));
  const vOf = (py) => V(Math.max(0, Math.min(1, (y + ih - 2 - py) / Math.max(1, ih - 4))));
  const pOf = (px) => asnap((px - x0) / pw);
  const BL = { t, id, pts, x0, pw, yv, jump: jump || !!writing }, inside = mouse.x - OX >= gx && mouse.x - OX < gx + gw && mouse.y >= y && mouse.y < y + ih && (!clip || (mouse.y >= clip.y && mouse.y < clip.y + clip.h)), bend = bendLook(BL, inside);      // the line about to be bent, or being bent (741)
  if (bend) bendDraw(bend, BL, y, ih, gx, gw);
  let k = 0;                                            // the last point at or before the column being drawn
  for (let x = Math.max(gx, x0 + from * pw); x < Math.min(gx + gw, x0 + to * pw); x += 2) {
    if (!pts.length) break;
    const p = (x - x0) / pw;
    while (k + 1 < pts.length && pts[k + 1][0] <= p) k++;
    const a0 = pts[k], a1 = pts[k + 1];
    const bent = bend && p >= bend.p0 && p <= bend.p1;
    const v = bent ? bendAt(bend, p) : jump ? (a0[0] <= p || !flip ? a0[1] : 0) : a0[0] > p ? a0[1] : !a1 ? a0[1] : a0[1] + (a1[1] - a0[1]) * (p - a0[0]) / (a1[0] - a0[0]);
    const py = yv(v);
    if (py < y + ih - 1) dith(x, py, 2, y + ih - 1 - py, "d25", c);
    rect(x, py, 2, 2, bent ? INK : c);
  }
  const stroke = (x1) => {                              // the pencil: each grid step from the last passed to the one under x1
    const g = agrid(), s1 = Math.max(from, Math.floor(Math.max(0, (x1 - x0) / pw) / g) * g), s0 = arrPen.last < 0 ? s1 : arrPen.last, dir = s1 >= s0 ? g : -g, v = vOf(mouse.y);
    for (let st = arrPen.last < 0 ? s1 : s0 + dir; dir > 0 ? st <= s1 : st >= s1; st += dir) { if (st < from || st >= to) continue; send("w_arrspan", t, id, st, st + g); put(st, v); }
    arrPen.last = s1;
  };
  const keys = MAC ? "Cmd or Ctrl" : "Ctrl";
  hit(gx, y, gw, ih, { tip: writing ? writing : bend ? bendTip(bend, nm + " of " + name) : bendFlat(BL, inside) ? BEND_FLAT : nm + " of " + name + " on the timeline: " + pts.length + (pts.length === 1 ? " point" : " points") + ". Click an empty place to put a point there; drag a point to move it; double-click it to take it out" + (flip ? ": low is muted" : ", in a line from point to point") + (jump ? "" : ". " + (MAC ? "Option" : "Alt") + " and a drag up or down on a line bends it; to bend it again, undo first or draw a new line over it") + ". " + keys + " and a drag draws; a drag on an empty place chooses points; Delete takes out the chosen",
    cursor: cmdHeld && !writing && id >= 0 ? PENCIL : bend ? "ns-resize" : undefined,
    start: (p) => { bendTake(null); if (writing || id < 0) return null; if (altHeld && !cmdHeld) { const q = bendSeg(BL, p.x - OX, p.y, 6); if (q) { bendTake(q); return null; } } if (cmdHeld) { arrPen = { t, id, last: -1 }; stroke(p.x - OX); return null; } return { x0: p.x - OX, y0: p.y, add: mods.shift }; },
    drag: (d, b0) => { if (arrBend) return bendDrag(d); if (arrPen && arrPen.t === t && arrPen.id === id) return stroke(mouse.x - OX); if (b0) arrBox = { t, id, x0: b0.x0, y0: b0.y0, x1: mouse.x - OX, y1: mouse.y, add: b0.add }; },
    end: (cancelled) => {
      if (arrBend) return bendEnd(cancelled);
      if (arrPen) { arrPen = null; proj.selPts = null; return; }
      const b = arrBox; arrBox = null;
      if (!b || b.t !== t || b.id !== id) return;
      const xa = Math.min(b.x0, b.x1), xb = Math.max(b.x0, b.x1), ya = Math.min(b.y0, b.y1), yb = Math.max(b.y0, b.y1);
      const inside = pts.filter(([p, v]) => { const px = Math.round(x0 + p * pw), py = yv(v); return px >= xa && px <= xb && py >= ya - 2 && py <= yb + 2 && p >= from && p < to; }).map((q) => q[0]);
      const pos = b.add && proj.selPts && proj.selPts.t === t && proj.selPts.id === id ? new Set([...proj.selPts.pos, ...inside]) : new Set(inside);
      proj.selPts = pos.size ? { t, id, pos } : null; proj.selPt = null; lastPick = proj.selPts ? "points" : lastPick;
    },
    click: (p) => { if (writing) return say(writing.toUpperCase() + "."); if (arrBend) return; const at = pOf(p.x - OX), v = vOf(p.y); if (at < from || at >= to) return; proj.selPts = null; put(at, v); (lastPick = "point", proj.selPt = { t, id, pos: at }); say(nm + " " + laneVal(t, id, v) + " AT " + posWords(at).toUpperCase() + "."); },
    menu: () => arrLaneMenu(t, id, bendRows(BL)) });
  if (arrBox && arrBox.t === t && arrBox.id === id) { const xa = Math.min(arrBox.x0, arrBox.x1), ya = Math.max(y, Math.min(arrBox.y0, arrBox.y1)); box(xa, ya, Math.abs(arrBox.x1 - arrBox.x0) + 1, Math.min(y + ih, Math.max(arrBox.y0, arrBox.y1)) - ya + 1, INK); }      // the box being drawn
  pts.forEach(([p, v], i) => {
    const dx = Math.round(x0 + p * pw) - 2, dy = yv(v) - 1;
    if (dx < gx - 5 || dx > gx + gw || p < from || p >= to) return;
    const lo = i ? pts[i - 1][0] + 1 : 0, hi = i + 1 < pts.length ? pts[i + 1][0] - 1 : 1e9, me = (proj.selPt && proj.selPt.t === t && proj.selPt.id === id && proj.selPt.pos === p) || chosenPt(t, id, p);
    let cur = p;
    const ov = hit(dx - 2, dy - 2, 9, 9, { tip: nm + " " + laneVal(t, id, v) + " at " + posWords(p) + ". Drag to move it; double-click or Delete to take it out",
      start: () => { (lastPick = "point", proj.selPt = { t, id, pos: p }); cur = p; return 0; }, click: () => { (lastPick = "point", proj.selPt = { t, id, pos: p }); say(nm + " " + laneVal(t, id, v) + " AT " + posWords(p).toUpperCase() + "."); },
      drag: (d) => { if (writing) return; const np = Math.max(lo, Math.min(hi, asnap(p + d.dx / pw))), nv = vOf(dy + 1 + d.dy); if (np !== cur) send("w_arrlane", t, 1, L.param, cur, 0, id); put(np, nv); cur = np; (lastPick = "point", proj.selPt = { t, id, pos: np }); },
      dbl: () => { if (writing) return say(writing.toUpperCase() + "."); arrPointDel(t, id, p); }, menu: () => arrPointMenu(t, id, p) });
    if (ov || me) box(dx - 2, dy - 2, 9, 9, INK);         // the point under the pointer, in a white box
    if (!ov && !me && ptHidden(pts, i, pw)) return;       // (close to others on both sides: 741)
    rect(dx + 2, dy, 1, 5, INK); rect(dx + 1, dy + 1, 3, 3, INK); rect(dx, dy + 2, 5, 1, INK);
  });
  if (bend) bendLabel(bend, y, ih, gx, gw);
}
// The timeline's item and point chosen, after any change of the project (an undo among them): a mark whose thing is no longer there, at that
// very place, is dropped, so Delete never takes an item or point that is not drawn as chosen (BETA-18-REVIEW-6 S4). lastPick stays: the
// timeline is still what was last pressed, and Delete then takes nothing at all
// (a mark just made names a thing the engine has not answered with yet: it is dropped only once seen there and then gone, or never seen in 0.4 s: a look or two of the engine's)
// (437: the grace runs from the first project state of a new revision after the mark was made, so a slow link to the Move does not drop it;
// with no such state at all it ends after 3 s)
const pickLook = new WeakMap();
function pickGone(m, here) {
  if (here) { pickLook.set(m, { seen: true }); return false; }
  const now2 = performance.now(), l = pickLook.get(m), rev = model ? model.rev : -1;
  if (!l) { pickLook.set(m, { rev, of: model, at: now2, from: 0 }); setTimeout(pickFollow, 3100); return false; }
  if (l.seen) return true;
  if (!l.from && (rev !== l.rev || model !== l.of)) l.from = now2;      // (a whole project, which carries no rev, is a new revision too: 447)
  return l.from ? now2 - l.from > 400 : now2 - l.at > 3000;
}
function pickFollow() {
  if (!model || !S) return;
  manyFollow();
  if (proj.selArr && pickGone(proj.selArr, !!S.arr && arrParse()[proj.selArr.t].some((i) => i.at === proj.selArr.at))) proj.selArr = null;
  if (proj.selPt && pickGone(proj.selPt, !!rowTl(proj.selPt.t) && lanePts(proj.selPt.t, proj.selPt.id).some((q) => q[0] === proj.selPt.pos))) proj.selPt = null;
}
function arrPointDel(t, id, p) { send("w_arrlane", t, 1, alaneAt(t, id).param, p, 0, id); if (proj.selPt && proj.selPt.t === t && proj.selPt.id === id && proj.selPt.pos === p) proj.selPt = null; say("THE " + laneName(t, id) + " POINT AT " + posWords(p).toUpperCase() + " IS TAKEN OUT."); }
function arrPointMenu(t, id, p) {
  const many = chosenPt(t, id, p) && proj.selPts.pos.size > 1 ? [{ label: "DELETE THE POINTS", tip: "Take these points of " + laneName(t, id) + " out", pick: () => arrPointsDel() }] : [];      // (a chosen point's: 530)
  openMenu(mouse.x, mouse.y, laneName(t, id) + " OF " + rowName(t).toUpperCase(), [...many,
    { label: "DELETE THE POINT", tip: "Take this point of " + laneName(t, id) + " out", pick: () => arrPointDel(t, id, p) }, ...arrLaneRows(t, id)]);
}
const arrLaneRows = (t, id) => [
  { label: "CLEAR THE LANE", tip: "Take every point of " + laneName(t, id) + " off the timeline. The track's own " + (laneFlip(alaneAt(t, id)) ? "mute" : "value") + " is heard again", pick: () => { send("w_arrlane", t, 2, alaneAt(t, id).param, 0, 0, id); say("THE " + laneName(t, id) + " LANE OF " + rowName(t).toUpperCase() + " IS CLEARED."); } },
  { label: "DELETE THE LANE", tip: "Take out this lane and every point in it", pick: () => arrLaneDel(t, id) },
  { label: "CLEAR ALL ITS LANES", tip: "Take every point of every lane of " + rowName(t) + " off the timeline", pick: () => { send("w_arrlane", t, 2, -1); say("EVERY LANE OF " + rowName(t).toUpperCase() + " IS CLEARED."); } }];
function arrLaneDel(t, id) {                            // a lane and its points taken out, one step of undo (ARR_ALANE 1: 528)
  const nm = laneName(t, id);
  send("w_alane", t, 1, 0, 0, id); if (proj.selPt && proj.selPt.t === t && proj.selPt.id === id) proj.selPt = null;
  say("THE " + nm + " LANE OF " + rowName(t).toUpperCase() + " IS TAKEN OUT.");
}
// ADD A LANE (528): the mixer's values without a lane, then each device's values that a step can lock, under the device's name
function arrAddLane(t, inst, id, value) {
  if (rowFold(t)) send("w_arrview", t, 0, 0);
  send("w_alane", t, 0, inst, id);
  say(value + " OF " + rowName(t).toUpperCase() + " HAS A LANE ON THE TIMELINE.");
}
function arrLaneDevs(t) {                               // a row's devices whose values can have a lane: as the clip's ADD A LANE lists them, the mixer apart
  if (t >= 8) return stripPlaces(t - 8).map((P0) => P0.dev).filter(Boolean);
  const L = model.tracks[t].devices, out = [];
  for (const d of [devAt(t, 2), ...[0, 1, 2, 3].map((i) => find(L, "midi", i)), ...[0, 1, 2, 3].map((i) => find(L, "ins", i)), devAt(t, 12)]) if (d && d.role !== "mix" && !out.includes(d)) out.push(d);
  return out;
}
function arrAddMenu(t, x, y) {
  const name = rowName(t), items = [];
  for (const id of rowMix(t)) if (laneOf(t, 0, id) < 0) items.push({ label: ALN[id], tip: "A lane for " + ALN[id] + " of " + name, pick: () => arrAddLane(t, 0, id, ALN[id]) });
  for (const d of arrLaneDevs(t)) {
    const y2 = laneType(d), qs = y2 ? y2.params.filter((q) => q.lock && laneOf(t, d.id >>> 0, q.id) < 0) : [];
    if (!qs.length) continue;
    const nm = laneDev({ dev: d, type: y2 }).toUpperCase();
    if (items.length) items.push({ sep: true });
    items.push({ label: nm, tip: "The values of " + nm + " that a step can lock", pick: () => setTimeout(() => openMenu(x, y, nm, qs.map((q) => { const vn = String(q.name || q.label).toUpperCase(); return { label: vn, tip: "A lane for " + vn + " of " + nm, pick: () => arrAddLane(t, d.id >>> 0, q.id, nm + " " + vn) }; })), 0) });
  }
  if (!items.length) return say("EVERY VALUE THAT A STEP CAN LOCK HAS ITS LANE.");
  openMenu(x, y, "ADD A LANE", items);
}
function arrLaneMenu(t, id, first = []) { openMenu(mouse.x, mouse.y, laneName(t, id) + " OF " + rowName(t).toUpperCase(), [...first, ...arrLaneRows(t, id)]); }
// the lanes button's right-click: the five lanes, each marked when it is shown
function arrLanesList(t, x, y) {
  const fold = rowFold(t), name = rowName(t).toUpperCase(), shownOf = (id) => { const n = laneOf(t, 0, id); return n >= 0 && alaneAt(t, n).show; };
  const none = !arrLanes(t).length, add = none ? [{ label: "ADD A LANE", tip: "Add an automation lane to " + rowName(t), pick: () => setTimeout(() => arrAddMenu(t, x, y), 0) }, { sep: true }] : [];      // (no lane shows: the way to add one, answer 16)
  openMenu(x, y, "LANES OF " + name, [...add, ...rowMix(t).map((id) => [ALN[id], id]).map(([nm, id]) => ({ label: nm, on: shownOf(id), tip: (shownOf(id) ? "Hide " : "Show ") + nm + " under " + rowName(t) + ". Hiding deletes nothing: it still plays",
    pick: () => { const on = !shownOf(id); send("w_arrview", t, 1, id, on ? 1 : 0); if (on && fold) send("w_arrview", t, 0, 0); say(nm + " OF " + name + (on ? " IS SHOWN." : " IS HIDDEN. IT STILL PLAYS.")); } }))]);
}
// The MIX view (the session's own mixer, in the clips' place): the tracks' headers, the In/Out section when it is
// shown, and the faders the whole height under them, so a small or zoomed window reaches them without resizing.
let mixView = false;
// Tab switches what was last worked in (docs/M0-AUDIT.md 510): the upper half (the session's clips, the arranger's
// timeline, the mixer, the top bar's SESSION / ARRANGE / MIX) or the lower half (the device bar, the devices, the clip
// tab, the routes tab). A page just opened counts the lower half. lastFlat: SESSION or MIX, whichever was shown last
// before ARRANGE, where Tab from ARRANGE goes back to
let lastFlat = "session";
function tabViews() { if (!arrange) setArrange(true); else if (lastFlat === "mix") setMix(); else setArrange(false); }
function setMix() { if (arrange) setArrange(false); mixView = true; say("THE MIXER IS SHOWN IN PLACE OF THE CLIPS."); }
// While the session is written to the timeline, the arrange view opens to watch it and the writing goes on: the
// session still drives the tracks (docs/mockups/arranger/NOTES.md 6). Otherwise the timeline drives them
function setArrange(on) { if (on && !arrange) lastFlat = mixView ? "mix" : "session"; if (!on && arrange) slotShown(); arrange = on; mixView = false; proj.selArr = null; proj.selPt = null; }      // (the view decides nothing heard: no ARR_MODE, 527)
// The session opened with a timeline's own clip chosen, which has no slot there: the clip it was made from is chosen, else the one that plays, else the first (815)
function slotOf(t, c) {
  const q = clipOf(model, t, c) || {}, on = tr(t).clip;
  return c < 16 ? c : q.src < 16 && slotUsed(t, q.src) ? q.src : on >= 0 && on < 16 ? on : 0;
}
function slotShown() {
  if (!S || !model) return;
  const sx = showMaster && strip >= 0;
  if (sel.c >= 16) { const c = slotOf(sel.t, sel.c); if (sx) selHidden(sel.t, c); else select(sel.t, c); }
  if (sx && sselOf(strip) >= 16) selectStrip(strip, slotOf(sxT(strip), sselOf(strip)));
}
// What plays, Live's way (docs/ARRANGER-STRIPS-SPEC.md 6, audit 527): each track and strip follows its arrangement or plays its
// session, the project's "afol" (a bit a row, the engine's t; 2047 every one). A launch or a scene takes it to its session; BACK TO
// ARRANGEMENT brings every one back. Its name in the arranger is DIM while it plays its session
const AFOL_ALL = 2047, afol = () => (model && model.afol !== undefined ? model.afol | 0 : AFOL_ALL), follows = (t) => (afol() >> t & 1) === 1;
const onSession = () => { let n = 0; for (let t = 0; t < 11; t++) if (!follows(t)) n++; return n; };
let afolSaid = AFOL_ALL;                                // the rows already told of as playing their session (said once a row, until it is back)
function afolWatch() {                                  // a row taken to its session: said once, while the arranger is shown
  const a = afol(), gone = afolSaid & ~a & AFOL_ALL;
  afolSaid = (afolSaid | a) & ~gone;                    // (a row back on its arrangement may be told of again)
  if (gone && arrange) { const w = []; for (let t = 0; t < 11; t++) if (gone >> t & 1) w.push(trackName(t < 8 ? t : -1 - (t - 8)) + " PLAYS ITS SESSION. BACK TO ARRANGEMENT TAKES IT BACK."); say(w.join(" ")); }
}
// Knob moves into the lanes, by Touch (docs/ARRANGER-STRIPS-SPEC.md 7, audit 529): with "rlanes" on, a value's control pressed
// is the value held (LANE_TOUCH 1), let go at the release (0), for the track (or the return or the master) shown; the engine
// writes its lane while Record is on and the track follows its arrangement. Into the clips, nothing is sent
let laneHeld = null;                                    // the value held: { t, dv, id }
function laneTouch(r, on) {
  if (on) {
    if (!r || !r.par || r.pdv == null || !model || !model.rlanes || ui.arm === false) return;      // (KNOB MOVES off: nothing is written; it drew a flat line at the value before, 815)
    laneHeld = { t: showMaster && strip >= 0 ? 8 + strip : sel.t, dv: r.pdv, id: r.par.id };
    send("w_lanetouch", laneHeld.t, 1, laneHeld.dv, laneHeld.id);
  } else if (laneHeld) { const h = laneHeld; laneHeld = null; send("w_lanetouch", h.t, 0, h.dv, h.id); if (h.twice) send("w_lockrecend"); }
}
// a knob pressed twice for its first value, or a key of a list pressed: the press has begun its lane, so that value goes into the lane as well, and the knob's own comes back at the let-go (815)
const laneTwice = (dv, id, t) => !!(laneHeld && laneHeld.dv === dv && laneHeld.id === id && recWhere(dv, { id, label: "", lock: 1 }, t)[0] === "lane" && (laneHeld.twice = true));
function backSign(x, y, c) { rect(x + 6, y, 1, 7, c); rect(x, y + 3, 5, 1, c); rect(x + 3, y + 1, 1, 5, c); rect(x + 2, y + 2, 1, 3, c); }      // BACK TO ARRANGEMENT: an arrow back into a bar
function rowsSign(x, y, c, open) { for (let i = 0; i < 3; i++) { const w = open ? 2 * i + 1 : 5 - 2 * i; rect(x + 3 - (w >> 1), y + i, w, 1, c); rect(x + 3 - (w >> 1), y + 6 - i, w, 1, c); } }      // every row taller: away from each other; small again: towards each other (592)
// Every track's row tall enough to show its notes or its sound, or every row small again (the owner, 19 December: by a finger the edges were hard to take hold of;
// 592). A row taller already stays as it is. The chosen track stays where it was on the screen
const ARSHOW = 44, rowsTall = () => [0, 1, 2, 3, 4, 5, 6, 7].every((t) => arrRowH(t) >= ARTALL);
function rowsAll() {
  const close = rowsTall(), k = showMaster && strip >= 0 ? 8 + strip : sel.t, top = SY + LSH + HEAD, was = ARY[k] - top;
  let sent = false;
  for (let t = 0; t < (close ? ANR : 8); t++) { const h = close ? 0 : Math.max(ARSHOW, (rowTl(t) && rowTl(t).ah) | 0); if (((rowTl(t) && rowTl(t).ah) | 0) !== h) { send("w_arrview", t, 3, 0, h); sent = true; } }
  if (sent) whenDone(() => { let y = 0; for (let t = 0; t < k; t++) y += arrRowH(t) + arrLanes(t).reduce((n, q) => n + q.h, 0); proj.arrY = Math.max(0, y - Math.max(0, was)); });
  say(close ? "EVERY TRACK IS SMALL AGAIN." : "EVERY TRACK SHOWS ITS NOTES OR ITS SOUND. TWO FINGERS, OR THE WHEEL, SCROLL THE ROWS.");
}
// Play from the top (567): the arrangement from the loop's start while the loop is on, else from bar 1, and every clip a session plays from its first step
function playFromTop() {
  send("w_play", 2);
  say(arrWriting() ? "EVERY PLAYING CLIP BEGINS AGAIN." : S.state[11] > 0 ? "PLAYING FROM THE LOOP'S START, " + posWords(S.state[10] | 0).toUpperCase() + "." : "PLAYING FROM THE START.");
}
// Stop, and pressed again, back to where the song begins: the loop's start while the loop is on, else bar 1; the playhead goes there and the timeline's view with
// it (715). The second press may come before the engine has said it stopped (a Move over the network), so a press just made counts as the first
let stopSent = 0;                                       // when Stop was pressed while the clock ran; 0 once the clock is seen standing
const songTop = () => (S.state[11] > 0 ? S.state[10] | 0 : 0);
function stopTip() {
  const at = S.state[11] > 0 ? "the loop's start, " + posWords(songTop()) : "the start";
  if (S.state[0] > 0) return "Stop. Space. Press again to go back to " + at;
  stopSent = 0;
  return "Back to " + at;
}
const stopping = () => stopSent > 0 && performance.now() - stopSent < 1500;
function stopPress() {
  const t = performance.now();
  if (S.state[0] > 0 && !stopping()) { stopSent = t; send("w_play", 0); return; }
  const at = songTop();
  stopSent = S.state[0] > 0 ? t : 0;                    // (not seen standing yet: until it is, the view does not follow the playhead back)
  send("w_arrseek16", at);
  arrX = Math.max(0, at * BWD / 16 - arrGW / 8);        // at the view's left eighth, where the view turns to as it plays; held in bounds as it is drawn
  say(S.state[11] > 0 ? "THE PLAYHEAD IS AT THE LOOP'S START, " + posWords(at).toUpperCase() + "." : "THE PLAYHEAD IS AT THE START.");
}
const arrWriting = () => !!(S && (S.state[8] & 8));
const WRITING_WHY = "The session is being written here: the timeline is for looking until the writing ends (its button in the top bar)";
function arrParse() {                                   // each track's items: { at, len, clip, off }, in sixteenths (js/view.js)
  const a = S.arr || [], out = [];
  let o = 0;
  for (let t = 0; t < 8; t++) {
    const n = a[o++] || 0, list = [];
    for (let i = 0; i < n; i++, o += 9) list.push({ at: a[o] | a[o + 1] << 8 | a[o + 2] << 16, len: a[o + 3] | a[o + 4] << 8, clip: a[o + 5], off: a[o + 6] | a[o + 7] << 8, own: !!a[o + 8] });
    out.push(list);
  }
  for (let s = 0; s < 3; s++) {                         // a strip's, from the page's copy of the project (model.stl, the head's "stl": 515, 526)
    const a = (model && model.stl && model.stl[s] && model.stl[s].items) || [], list = [];
    for (let i = 0; i + 3 < a.length; i += 4) list.push({ at: a[i], len: a[i + 1], clip: a[i + 2], off: a[i + 3], own: a[i + 2] >= 16 });
    out.push(list);
  }
  return out;
}
// The sound last used on an audio track (dropped, laid, or its clip chosen): what a drag along its row lays (the owner, 577). { clip, place }: the clip,
// and its sound's place, so another clip of that sound serves when that one is gone
function auUsed(t, c) { const q = clipOf(model, t, c); if (q.au) proj.auLast[t] = { clip: c, place: q.au[0] }; }
function auBrush(t) {
  const l = proj.auLast[t]; if (!l || t >= 8 || tr(t).type !== 3) return -1;
  const is = (c) => { const q = clipOf(model, t, c); return !!q.au && q.au[0] === l.place; };
  if (is(l.clip)) return l.clip;
  const o = model.tracks[t].clips.find((q) => q.au && q.au[0] === l.place); return o ? o.i : -1;
}
function brush(t) {                                     // the clip a track lays down: the one its C button shows
  const al = auBrush(t); if (al >= 0) return al;
  if (proj.arrClip[t] >= 0) return proj.arrClip[t];
  if (t >= 8) { const s = t - 8; if (showMaster && strip === s && sselOf(s) < 16) return sselOf(s); for (let k = 0; k < 16; k++) if (stripSt(s).used >> k & 1) return k; return 0; }      // (a strip's: its chosen clip while it is shown, else its first)
  if (t === sel.t && sel.c < 16) return sel.c;          // (an own clip lays down nothing: it is its item's)
  const used = tr(t).used;
  for (let k = 0; k < 16; k++) if (used >> k & 1) return k;
  return 0;
}
// the item chosen, with its notes open below: what the lower panel's corner and its timeline lanes say
function arrChosen() {
  if (!proj.selArr || !arrange || !S) return null;
  const it = arrParse()[proj.selArr.t].find((i) => i.at === proj.selArr.at);
  return it ? { t: proj.selArr.t, ...it } : null;
}
const itemWords = (t, it) => rowClip(t, it.clip) + (inTime() ? " FROM " + stretchWords(it.at, it.len) : " ON BARS " + (Math.floor(it.at / 16) + 1) + (it.len > 16 ? "-" + Math.ceil((it.at + it.len) / 16) : ""));
// a row's clip chosen, with the lower part its own: a track's, or a strip's (526)
function rowSelect(t, k) { if (t < 8) select(t, k); else selectStrip(t - 8, k); }
// An item's right-click (docs/mockups/arranger/NOTES.md 4)
function itemMenu(t, it, at, line = afloor(at)) {
  const name = rowName(t), label = rowClip(t, it.clip), w = itemWords(t, it);
  openMenu(mouse.x, mouse.y, label + ", " + (inTime() ? stretchWords(it.at, it.len) : "BARS " + (Math.floor(it.at / 16) + 1) + " TO " + Math.ceil((it.at + it.len) / 16)), [
    { label: "RENAME", tip: "Give " + label + " a name of up to eleven letters" + (it.own ? "" : ". It is the session's clip: its slot takes the name too"),      // (the clip it plays: a linked item's is the session's, 524)
      pick: () => nameClip(rowPT(t), it.clip) },
    { label: "ITS NOTES", tip: "Open " + label + "'s notes below", pick: () => { rowSelect(t, it.clip); (lastPick = "item", proj.selArr = { t, at: it.at }); ui.tab = 1; } },
    { label: "COPY", tip: "Remember this item, to paste it with PASTE HERE or the paste key at the playhead. " + CMDKEY + "+C does the same with it chosen", pick: () => { arrShow(t, it); arrCopyItem(t, it); } },     // (it is chosen too: the paste key then goes onto its track, 361)
    { label: "DUPLICATE", tip: "Lay a copy straight after it", pick: () => { if (arrWriting()) return say(WRITING_WHY.toUpperCase() + "."); send("w_arredit", t, it.at, 4, 0); arrPick(t, it.at + it.len); sayDone(w + " IS DUPLICATED AFTER ITSELF."); } },
    { label: "SPLIT HERE", tip: "Cut it in two at the grid line nearest the pointer. Nothing heard changes", pick: () => {
      if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
      if (at <= it.at || at >= it.at + it.len) return say("A SPLIT FALLS INSIDE THE ITEM: THE GRID LINE NEAREST THE POINTER IS AT ITS EDGE.");
      send("w_arredit", t, it.at, 3, at); sayDone(label + " IS SPLIT AT " + posWords(at).toUpperCase() + "."); } },
    ...(it.own ? ((clipOf(model, rowPT(t), it.clip).src | 0) === 255 ? [] : [{ label: "LINK IT TO ITS CLIP AGAIN", tip: "Play its session clip again, " + rowClip(t, (clipOf(model, rowPT(t), it.clip).src | 0)) + "; its own clip is thrown away. Undo brings it back", pick: () => {     // (not offered when its session clip is gone, src 255: the engine refuses it, docs/REFACTOR-SPEC.md 2.4)
      if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
      const s0 = sentId, src = clipOf(model, rowPT(t), it.clip).src | 0; send("w_arredit", t, it.at, 7, 0);
      landSay(sentId !== s0 ? sentId : 0, rowPT(t), src, 0, label + " ON THE TIMELINE IS LINKED TO ITS SESSION CLIP AGAIN"); } }])     // (said from its answer: a refusal says its own words, docs/M0-AUDIT.md 503)
      : [{ label: "MAKE IT ITS OWN", tip: "Give this item a copy of its clip that is its alone: a change to it is heard here only", pick: () => { if (arrWriting()) return say(WRITING_WHY.toUpperCase() + "."); arrMakeOwn(t, it); } }]),
    { label: "DELETE", tip: "Take it off the timeline" + (it.own ? ", its own clip with it" : "") + ". Undo brings it back", pick: () => { if (arrWriting()) return say(WRITING_WHY.toUpperCase() + "."); send("w_arredit", t, it.at, 5, 0); proj.selArr = null; sayDone(w + " IS DELETED."); } },
    { sep: true }, ...pasteRows(t, line)]);
}
// An item made its own (the arranger's notes 1): the slot the engine gives its clip is the first own one free, as
// the page's copy of the project shows it (core/model.c m_own_slot); it is chosen, and the item with it
function ownSlot(t) { const used = new Set((t < 8 ? model.tracks[t].clips : (model.sclips && model.sclips[t - 8]) || []).filter((q) => q.i >= 16).map((q) => q.i)); for (let k = 16; k < 80; k++) if (!used.has(k)) return k; return -1; }
function arrMakeOwn(t, it, quiet) {
  const k = ownSlot(t);
  if (k < 0) { say("NO ROOM FOR ANOTHER CLIP OF ITS OWN: A TRACK HAS 64."); return -1; }
  send("w_arredit", t, it.at, 6, 0); if (!quiet) sayDone(rowClip(t, it.clip) + " ON THE TIMELINE IS NOW ITS OWN CLIP.");      // (asked for here: rowSelect sends too)
  if (t < 8 ? sel.t === t && sel.c === it.clip : showMaster && strip === t - 8 && sselOf(t - 8) === it.clip) rowSelect(t, k);
  return k;
}
function arrCopyItem(t, it) {                           // (and held by the engine as several are, so the shifting pastes lay it as it was copied, 734)
  const q = proj.arrCopy = { t, len: it.len, clip: it.clip, off: it.off, cb: clipboard, name: rowClip(t, it.clip), base: it.at, shape: [{ t, at: it.at, len: it.len, snd: t < 8 ? sndOf(t, it.clip) : 0 }] };
  send("w_arrgroup", 3, 0, 0, [[t, it.at]]); whenDone(() => { q.held = true; }); say(itemWords(t, it) + " IS COPIED.");
}
function arrPaste(t, at) {                              // the copied item laid there, trimming what it covers
  if (!proj.arrCopy) return say("NO ITEM IS COPIED YET.");
  if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
  if (proj.arrCopy.many) return manyPaste(at, t - proj.arrCopy.t);      // (several: the topmost on this row, 586)
  if (rowKind(proj.arrCopy.t) !== rowKind(t)) return say("CLIPS PASTE BETWEEN TRACKS, OR BETWEEN RETURNS AND MASTER.");      // (never between a track and a strip: the engine's words, 526)
  if (proj.arrCopy.held && proj.arrCopy.clip >= 16) {      // a clip of the timeline's own: laid as it was copied, whatever its slot holds now (its notes changed, or it gone and the slot another's: 734)
    const q = proj.arrCopy;
    if (rowAudio(t) !== rowAudio(q.t)) return say(AU_KIND);
    manyPaste(at, t - q.t, true);
    return sayDone(q.name + (q.t !== t ? " OF " + trackName(rowPT(q.t)) : "") + " IS PASTED AT " + posWords(at).toUpperCase() + (q.t !== t ? ", ITS OWN COPY ON " + trackName(rowPT(t)) : "") + ".");
  }
  if (proj.arrCopy.t !== t) {                                // another track's (the owner, audit 183): an own copy of its clip, notes and all
    const from = trackName(rowPT(proj.arrCopy.t));
    if (rowAudio(t) !== rowAudio(proj.arrCopy.t)) return say(AU_KIND);
    if (ownSlot(t) < 0) return say("NO ROOM FOR ANOTHER CLIP OF ITS OWN: A TRACK HAS 64.");
    const snd = { t: proj.arrCopy.t, snd: t < 8 ? sndOf(proj.arrCopy.t, proj.arrCopy.clip) : 0, to: t, at: () => itemAt(t, at) };
    send("w_arrlay", t, at, proj.arrCopy.len, proj.arrCopy.clip, proj.arrCopy.off, proj.arrCopy.t); arrPick(t, at); soundsGo([snd]);
    return sayDone(rowClip(proj.arrCopy.t, proj.arrCopy.clip) + " OF " + from + " IS PASTED AT " + posWords(at).toUpperCase() + ", ITS OWN COPY ON " + trackName(rowPT(t)) + ".");
  }
  send("w_arrlay", t, at, proj.arrCopy.len, proj.arrCopy.clip, proj.arrCopy.off); arrPick(t, at); sayDone(rowClip(t, proj.arrCopy.clip) + " IS PASTED AT " + posWords(at).toUpperCase() + ".");
}
// An item laid as a copy by Alt and a drag (524): what COPY then PASTE HERE would lay there, in their refusals; t0 its
// track, t the row it is let go on. Answers whether it was sent
function arrDragCopy(t0, it, t, at) {
  if (arrWriting()) { say(WRITING_WHY.toUpperCase() + "."); return false; }
  if (rowKind(t) !== rowKind(t0)) { say("CLIPS PASTE BETWEEN TRACKS, OR BETWEEN RETURNS AND MASTER."); return false; }      // (the engine's words: 526)
  if (rowAudio(t) !== rowAudio(t0)) { say(AU_KIND); return false; }
  const snd = { t: t0, snd: t < 8 ? sndOf(t0, it.clip) : 0, to: t, at: () => itemAt(t, at) };
  if ((t !== t0 || it.own) && ownSlot(t) < 0) { say("NO ROOM FOR ANOTHER CLIP OF ITS OWN: A TRACK HAS 64."); return false; }
  if (t !== t0) send("w_arrlay", t, at, it.len, it.clip, it.off, t0); else send("w_arrlay", t, at, it.len, it.clip, it.off);
  arrPick(t, at); soundsGo([snd]);
  sayDone(itemWords(t0, it) + " IS COPIED TO " + (t !== t0 ? trackName(rowPT(t)) + ", " : "") + posWords(at).toUpperCase() + ".");
  return true;
}
// An item dragged onto another track's row (525): laid there as PASTE HERE lays it (a clip of that track's own, notes and
// all) and taken off its own row, one step of undo (ARR_EDIT 8), in PASTE HERE's refusals
function arrDragMove(t0, it, t, at) {
  if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
  if (rowKind(t) !== rowKind(t0)) return say("CLIPS MOVE BETWEEN TRACKS, OR BETWEEN RETURNS AND MASTER.");      // (as a clip dragged between them is refused today: 526)
  if (rowAudio(t) !== rowAudio(t0)) return say(AU_KIND);
  const snd = { t: t0, snd: t < 8 ? sndOf(t0, it.clip) : 0, to: t, at: () => itemAt(t, at) };
  if (ownSlot(t) < 0) return say("NO ROOM FOR ANOTHER CLIP OF ITS OWN: A TRACK HAS 64.");
  send("w_arredit", t0, it.at, 8, at, t);
  arrPick(t, at); soundsGo([snd]);
  sayDone(itemWords(t0, it) + " IS MOVED TO " + trackName(rowPT(t)) + ", " + posWords(at).toUpperCase() + ".");
}
function chainSign(x, y, c) { box(x, y + 1, 5, 5, c); box(x + 3, y + 1, 5, 5, c); }      // the chain: an item that plays its session clip
// What a tall row's item shows under its name (560): a note clip's notes as small bars, time across and pitch up, the clip's loop
// repeated from the item's offset as it is heard; from its lowest note to its highest, an octave at least, or a kit's, a row for
// each pad that has notes. x, w: the item; y, h: the room under its name; x16: where a sixteenth is drawn; x0 to x1: what shows.
// Answers whether it drew anything: what has nothing to show keeps its tint
function arrMini(t, it, x, w, y, h, x16, x0, x1, c) {
  if (t >= 8 || !model) return false;
  if (rowAudio(t)) return arrSound(t, it, x, w, y, h, x0, x1, c);
  const q = clipOf(model, t, it.clip), A = (q.la | 0) * 16 + (q.lo | 0), L = Math.max(1, q.len | 0), sl = stepLen16(q.speed & 7), round = L * sl;
  const notes = (q.notes || []).filter((n) => n[0] >= A && n[0] < A + L);      // (what the loop plays)
  if (!notes.length) return false;
  const ps = [...new Set(notes.map((n) => n[2]))].sort((a, b) => a - b), kit = tr(t).type === 2;
  let lo = ps[0], hi = ps[ps.length - 1];
  if (hi - lo < 12) { lo -= (12 - (hi - lo)) >> 1; hi = lo + 12; }      // (an octave at least, its notes in the middle)
  const n = kit ? ps.length : hi - lo + 1, rowOf = (p) => (kit ? ps.indexOf(p) : p - lo), each = h / n, bh = Math.max(1, Math.floor(each) - (each >= 3 ? 1 : 0)), yOf = (p) => (n > 1 ? y + h - bh - Math.round(rowOf(p) * (h - bh) / (n - 1)) : y + ((h - bh) >> 1));
  const a = Math.max(x + 1, x0), b = Math.min(x + w - 1, x1), end = it.at + it.len, off = it.off | 0;
  for (let k = Math.floor(off / round); ; k++) {
    const from = it.at - off + k * round;                 // where this round of the loop begins, in sixteenths
    if (from >= end || x16(from) >= b) break;
    if (x16(from + round) < a) continue;
    for (const nt of notes) {
      const s = from + (nt[0] - A + nt[1] / 24) * sl;
      if (s < it.at - 1e-6 || s >= end) continue;         // (not heard: before the item, or after it)
      const xa = Math.max(a, x16(s)), xe = x16(Math.min(end, s + nt[4] / 24 * sl)), xb = Math.min(b, Math.max(x16(s) + 1, xe - (xe - x16(s) >= 3 ? 1 : 0)));
      rect(xa, yOf(nt[2]), xb - xa, bh, c);
    }
  }
  return true;
}
// An audio clip's sound in a tall row (561): its 128 peaks, kept by track and clip with what they were asked for, the clip's sound
// (au[0]) and how often its track's sounds have changed (S.state 178 and 179, six bits a track); asked for again when either is
// another, and after 3 s with no answer
const peaksKept = new Map();
const peaksKey = (t, au) => au[0] + ":" + ((S.state[178 + (t >> 2)] | 0) >> (t % 4 * 6) & 63);
function peaksOf(t, c, au) {
  const id = t + ":" + c, key = peaksKey(t, au), ms = performance.now();
  let p = peaksKept.get(id);
  if (!p) peaksKept.set(id, p = { w: null, n: 0, key: "", ask: "", at: 0 });
  if (p.key !== key && (p.ask !== key || ms - p.at > 3000)) { p.ask = key; p.at = ms; if (node) node.port.postMessage({ peaks: [[t, c]] }); }
  return p;
}
function peaksGot(m) { const p = peaksKept.get(m.t + ":" + m.c); if (p) { p.key = p.ask; p.n = m.n; p.w = m.w; } }
// The clip plays au[1] to au[2] of its sound over its length, round and round from the item's offset, backwards with REV; in FREE at the
// sound's own speed and its PITCH, then nothing until it comes round
function arrSound(t, it, x, w, y, h, x0, x1, c) {
  const q = clipOf(model, t, it.clip), au = q.au;
  if (!au) return false;
  const pk = peaksOf(t, it.clip, au);
  if (!pk.w || !pk.n) return false;
  const d = find(model.tracks[t].devices, "src"), P = (i) => (q.lp ? q.lp[i] : (d && d.p && d.p[i]) || 0), as = Math.max(0, au[1]), ae = au[2] > as ? Math.min(1, au[2]) : 1, pw = BWD / 16, L = Math.max(1, q.len | 0) * stepLen16(q.speed & 7), free = Math.round(P(0)) === 2, rev = P(4) > 0.5;
  const each = free ? 15 / S.state[1] * 44100 * Math.pow(2, Math.round(P(2)) / 12) / pk.n : (ae - as) / L;      // how much of the sound a sixteenth plays
  for (let px = Math.max(x + 1, x0); px < Math.min(x + w - 1, x1); px++) {
    const u = ((px - x) / pw + (it.off | 0)) % L, a = u * each, b = Math.min(ae - as, a + each / pw);
    if (a >= ae - as) continue;                         // (FREE: the stretch has ended)
    let i0 = Math.floor((rev ? ae - b : as + a) * 128), i1 = Math.ceil((rev ? ae - a : as + b) * 128), m = 0;
    i0 = Math.max(0, Math.min(127, i0)); i1 = Math.max(i0 + 1, Math.min(128, i1));
    for (let i = i0; i < i1; i++) m = Math.max(m, pk.w[i]);
    const bh = Math.max(1, Math.round(m / 255 * h)); rect(px, y + ((h - bh) >> 1), 1, bh, c);
  }
  return true;
}
function laneSign(x, y, c, open) { for (let i = 0; i < 3; i++) { if (open) rect(x + 1 + i, y + 2 + i, 6 - 2 * i, 1, c); else rect(x + 3 + i, y + i, 1, 7 - 2 * i, c); } }
// The loop turned on or off (512), by its switch or a click on it: off, it keeps its place in lastLoop, as before
// (a loop's end: its last sixteenth as posWords writes it, but a bar's sixteenth 16 is the bar alone, as a bar's first is; answer 9)
const loopEndWords = (p) => p % 16 === 15 ? "bar " + (Math.floor(p / 16) + 1) : posWords(p);
const arrLoopWords = (a, n) => inTime() ? "THE LOOP IS ON, FROM " + stretchWords(a, n) + "." : "THE LOOP IS ON, FROM " + posWords(a).toUpperCase() + " TO THE END OF " + loopEndWords(a + n - 1).toUpperCase() + ".";
let loopNow = [0, 0, 0, 0];                             // the loop a drag in the strip has sent last: start, length, on, and whether it sent any (for its words at the let-go)
function loopTurn(la, ln) {
  if (ln) { lastLoop = [la, ln]; send("w_arrloop16", la, 0); say("THE LOOP IS OFF."); }
  else { send("w_arrloop16", lastLoop[0], lastLoop[1]); say(arrLoopWords(lastLoop[0], lastLoop[1])); }
}
function loopSaid() { if (loopNow[3]) { loopNow[3] = 0; say(arrLoopWords(loopNow[0], loopNow[1])); } }
// ---- the arranger's lists (docs/mockups/arranger-page/NOTES.md 1, 5, 6 and 7; audits 730 to 734): the loop strip's is THE LOOP, the ruler's THE RULER, and an empty place
// or a clip has the paste rows. A row with `show` says what it would do: drawn over the rows while the pointer is on it (drawMenuShow). One with `off` cannot be done now: its tip says why
// The song's places in minutes and seconds, or in bars (TIME_SHOW, "tsec": the project's, one with the Move's TIME; 733). A length in sixteenths, sat: how many seconds
const inTime = () => !!(model && model.tsec), secOf = (n16) => n16 * 15 / Math.max(1, (S && S.state[1]) || 120);
const clockOf = (sec) => { const n = Math.floor(sec * 10 + 1e-3); return Math.floor(n / 600) + ":" + String(Math.floor(n % 600 / 10)).padStart(2, "0") + "." + n % 10; };
const placeClock = (p16) => clockOf(Math.round(secOf(p16) * 10) / 10);
const tlLen = (n) => { if (!inTime()) return n % 16 ? n + " sixteenths" : n / 16 + (n === 16 ? " bar" : " bars"); const s = Math.round(secOf(n) * 10) / 10; return s < 60 ? s.toFixed(1) + " seconds" : clockOf(s); };
const barsN = (n) => n + (n === 1 ? " BAR" : " BARS");
// a stretch by name, always in bars: a rendered clip's, a file's. Off the bar, the sixteenth after a point
const stretchName = (a, n) => { const w = (p) => Math.floor(p / 16) + 1 + (p % 16 ? "." + (p % 16 + 1) : ""), z = a + n, e = z % 16 ? w(z - 1) : String(z / 16); return w(a) === e ? "BAR " + e : "BARS " + w(a) + "-" + e; };
const stretchWords = (a, n) => inTime() ? placeClock(a).toUpperCase() + " TO " + placeClock(a + n) : stretchName(a, n).replace("-", " TO ");
function timeShow(on) { send("w_timeshow", on ? 1 : 0); say(on ? "THE SONG'S PLACES READ IN MINUTES AND SECONDS." : "THE SONG'S PLACES READ IN BARS."); }
function drawSecs(gx, gw, sx, RY, pw) {                 // the ruler in seconds: a number wherever there is room for one, lines between
  const px = pw / secOf(1), LAB = [1, 2, 5, 10, 15, 30, 60, 120, 300, 600, 1200], last = secOf((sx + gw) / pw), wide = tw(clockOf(last).slice(0, -2)) + 8;
  const st = LAB.find((q) => q * px >= wide) || 1200, bright = { 1: 5, 2: 10, 5: 30, 10: 60, 15: 60, 30: 120, 60: 300, 120: 600, 300: 1200, 600: 3600, 1200: 3600 }[st];
  const fine = [0.1, 0.2, 0.5, 1, 2, 5, 10, 20, 60, 100, 300].find((q) => q * px >= 8 && q < st && Math.abs(st / q - Math.round(st / q)) < 1e-6) || st, k = Math.round(st / fine);
  for (let i = Math.max(0, Math.floor(sx / px / fine) - k); i * fine <= last; i++) {
    const x = gx + Math.round(i * fine * px) - sx, sec = Math.round(i * fine);
    if (i % k) { rect(x, RY + HEAD - 5, 1, 4, GREY); continue; }
    rect(x, RY, 1, HEAD - 1, INK); text(x + 3, RY + 3, clockOf(sec).slice(0, -2), sec % bright ? DIM : INK);
  }
}
// what the row under a mouse's pointer would do, over the rows (a finger has none: there the row acts at once). at: a place; rows: which; n: how long
const rowTall = (t) => arrRowH(t) + arrLanesH(t);
function drawMenuShow(x16, top, bottom) {
  const q = menu && !menu.finger && menu.over && !menu.over.off && menu.over.show; if (!q) return;
  const x = x16(q.at), w = Math.max(2, x16(q.at + (q.n || 0)) - x), h = bottom - top;
  if (q.kind === "line") for (const t of q.rows || [...Array(ANR).keys()]) { if (t >= 0 && t < ANR) rect(x - 1, ARY[t], 2, rowTall(t), INK); }
  else if (q.kind === "cut") { g.save(); g.globalAlpha = 0.42; rect(x, top, w, h, REC); g.restore(); rect(x, top, 1, h, REC); rect(x + w - 1, top, 1, h, REC); }
  else if (q.kind === "frame") { box(x, top, w, h, INK); box(x + 1, top + 1, w - 2, h - 2, INK); }
  else if (q.kind === "lit" && q.t >= 0) { rect(x, ARY[q.t], w, arrRowH(q.t) - 1, fade(rowCol(q.t), 0.45)); box(x, ARY[q.t], w, arrRowH(q.t) - 1, INK); }
}
// The loop where it is, on or off. Off, it is this page's own to remember (lastLoop), so bars put in move it here by the engine's rule: one that begins there or later goes along, one across grows
function loopMakesRoom(at, n) { const [a, len] = lastLoop; lastLoop = a >= at ? [a + n, len] : a + len > at ? [a, len + n] : [a, len]; }
const noWrite = () => { if (!arrWriting()) return true; say(WRITING_WHY.toUpperCase() + "."); return false; };
function barsAdd(at, n) {                               // empty bars at sixteenth `at` on every row
  if (!noWrite()) return;
  const off = !(S.state[11] > 0); send("w_arrbars", 0, at, n);
  whenDone(() => { if (off) loopMakesRoom(at, n); say(barsN(n / 16) + (n === 16 ? " IS" : " ARE") + " ADDED AT " + posWords(at).toUpperCase() + ", ON EVERY TRACK. UNDO TAKES " + (n === 16 ? "IT" : "THEM") + " OUT."); });
}
function loopBars(cut, a, n) {                          // over the loop: its length put in at its start, or what is in it taken out
  if (!noWrite()) return;
  if (S.state[11] !== n || S.state[10] !== a) return say("THE LOOP HAS MOVED SINCE THE LIST WAS OPENED. OPEN IT AGAIN.");
  const w = stretchWords(a, n), many = n !== 16 && !/^BAR /.test(w); send("w_arrbars", cut ? 1 : 0);
  whenDone(() => { if (cut) lastLoop = [a, n]; say(cut ? w + (many ? " ARE" : " IS") + " CUT FROM EVERY TRACK. UNDO BRINGS " + (many ? "THEM" : "IT") + " BACK." : (n % 16 ? "THE LOOP'S LENGTH IS" : barsN(n / 16) + (n === 16 ? " IS" : " ARE")) + " ADDED AT " + posWords(a).toUpperCase() + ", ON EVERY TRACK. UNDO TAKES " + (n === 16 || n % 16 ? "IT" : "THEM") + " OUT."); });
}
const LOOPFIRST = "Set the loop over the bars first: drag along the strip over the ruler, or turn the loop on";
function loopRowsOwn(a, n, on) {                        // THE LOOP's own rows: the bars added and cut, and rendered
  const whole = a % 16 === 0 && n % 16 === 0, b = n / 16, off = !on, tip = (w) => (off ? LOOPFIRST : w), menuAt = { x: mouse.x, y: mouse.y };
  return [
    { label: whole ? "ADD " + barsN(b) + " HERE" : "ADD THE LOOP'S LENGTH HERE", off, show: { kind: "line", at: a }, tip: tip("Put empty bars as long as the loop in at its start, on every track. Everything after them goes later; the loop stays over the gap"), pick: () => loopBars(false, a, n) },
    { label: whole ? (b === 1 ? "CUT THIS BAR" : "CUT THESE " + barsN(b)) : "CUT WHAT IS IN THE LOOP", off, show: { kind: "cut", at: a, n }, tip: tip("Take what is in the loop out of every track, with its automation. What comes after closes up"), pick: () => loopBars(true, a, n) },
    { sep: true },
    { label: "RENDER TO AN AUDIO TRACK", off, show: { kind: "frame", at: a, n }, tip: tip("Make one sound of what is heard in the loop, as long as it exactly, on an audio track you choose, in one channel. Muted tracks are not in it. Up to four minutes. Your clips stay"), pick: () => renderToList(a, n, menuAt) },
    { label: "RENDER TO A WAV FILE", off, show: { kind: "frame", at: a, n }, tip: tip("Save what is heard in the loop as a sound file, as long as it exactly, in stereo, with the master's effects. Muted tracks are not in it"), pick: () => renderAsk({ to: "wav", a, n }) }];
}
function renderToList(a, n, p) {
  if (secOf(n) > 240) return say("AN AUDIO TRACK HOLDS FOUR MINUTES OF SOUND, AND THE LOOP IS LONGER. MAKE IT SHORTER, OR RENDER IT TO A WAV FILE.");
  if (!noWrite()) return;
  const free = [...Array(8).keys()].find((t) => tr(t).type === 4), rows = [];
  for (let t = 0; t < 8; t++) if (tr(t).type === 3) rows.push({ label: (t + 1) + " " + trackName(t), show: { kind: "lit", at: a, n, t }, tip: "Lay the sound on " + trackName(t) + ", at the loop's start. What lies there on that track gives way", pick: () => renderAsk({ to: "track", a, n, t }) });
  if (free !== undefined) rows.push({ label: "NEW AUDIO TRACK", show: { kind: "lit", at: a, n, t: free }, tip: "Make track " + (free + 1) + ", which is empty, an audio track and lay the sound on it", pick: () => renderAsk({ to: "track", a, n, t: free, fresh: true }) });
  if (!rows.length) return say("NO TRACK IS AN AUDIO TRACK AND NONE IS EMPTY. EMPTY ONE FIRST, OR RENDER TO A WAV FILE.");
  openMenu(p.x, p.y, "RENDER " + (n % 16 ? "THE LOOP" : barsN(n / 16)) + " TO", rows);
}
function loopStripMenu(a, n, on, loopRows) { openMenu(mouse.x, mouse.y, "THE LOOP", [...loopRowsOwn(a, n, on), { sep: true }, ...loopRows]); }
function rulerMenu(loopRows) {                          // while the session is written here, only how places read
  const at = Math.floor(S.state[9]) * 16, p = { x: mouse.x, y: mouse.y }, sw = { seg: ["BARS", "MIN:SEC"], cur: inTime() ? 1 : 0, tips: ["Places in the song in bars", "Places in the song in minutes and seconds. The lines down the rows stay on the bars. Kept with the project, and one with the Move's TIME"], pick: (i) => { if (sw.cur !== i) { sw.cur = i; timeShow(i === 1); } } };
  openMenu(p.x, p.y, "THE RULER", !loopRows.length ? [sw] : [sw, { sep: true },
    { label: "ADD BARS AT THE PLAYHEAD", show: { kind: "line", at }, tip: "Put empty bars in at the start of the bar the playhead is in, on every track. No loop is needed. Everything after them goes later, a loop there too", pick: () => openMenu(p.x, p.y, "ADD AT " + posWords(at).toUpperCase(), [1, 2, 4, 8, 16].map((b) => ({ label: barsN(b), show: { kind: "line", at }, tip: "Put " + barsN(b).toLowerCase() + " of nothing in at " + posWords(at) + ", on every track", pick: () => barsAdd(at, b * 16) }))) },
    ...shiftRows(at, 0), { sep: true }, ...loopRows]);
}
// The paste rows (734): PASTE HERE as ever, and the two that make room. What is copied is in the engine's hands (ARR_GROUP 3), one clip as several, so it pastes when its original is gone
const copySpan = (q) => Math.ceil(Math.max(...q.shape.map((i) => i.at + i.len - q.base)) / 16) * 16;
function shiftRows(at, dr) {
  const q = proj.arrCopy && proj.arrCopy.held ? proj.arrCopy : null, off = !q, none = "No clip is copied yet", b = q ? tlLen(copySpan(q)) : "", rows = q ? [...new Set(q.shape.map((i) => i.t + dr))] : [], one = !q || q.shape.length < 2;
  return [
    { label: "PASTE AND SHIFT TRACK" + (one ? "" : "S"), off, show: { kind: "line", at, rows }, tip: off ? none : "Lay what is copied at " + posWords(at) + ". On the tracks it goes to, everything from there goes " + b + " later, automation too", pick: () => pasteShift(at, dr, false) },
    { label: "PASTE AND SHIFT ALL", off, show: { kind: "line", at }, tip: off ? none : "Lay what is copied at " + posWords(at) + ". Everything from there goes " + b + " later on every track, the returns and the master too", pick: () => pasteShift(at, dr, true) }];
}
function pasteRows(t, at) {
  const q = proj.arrCopy;
  return [{ label: "PASTE HERE", off: !q, tip: !q ? "No clip is copied yet" : "Lay what is copied at " + posWords(at) + ", trimming what it covers" + (!q.many && q.t !== t ? ". It is another track's: this track gets its own copy of the clip, notes and all" : ""), pick: () => arrPaste(t, at) }, ...shiftRows(at, q ? t - q.t : 0)];
}
function pasteShift(at, dr, all) {
  if (!noWrite()) return;
  const q = proj.arrCopy; if (!q || !q.held) return say("NO CLIP IS COPIED YET.");
  const span = copySpan(q), off = !(S.state[11] > 0), rows = [...new Set(q.shape.map((i) => i.t + dr))].sort((a, b) => a - b), n = q.shape.length;
  send("w_arrpaste", at, dr, all ? 1 : 0);
  soundsGo(q.shape.map((i) => ({ t: i.t, snd: i.snd, to: i.t + dr, at: () => itemAt(i.t + dr, i.at - q.base + at) })));
  whenDone(() => {
    if (all && off) loopMakesRoom(at, span);
    lastPick = "item"; manySet(q.shape.map((i) => ({ t: i.t + dr, at: i.at - q.base + at })));
    const nm = rows.map((r) => trackName(rowPT(r))), who = all ? "EVERY TRACK IS " : (nm.length > 1 ? nm.slice(0, -1).join(", ") + " AND " : "") + nm[nm.length - 1] + (nm.length > 1 ? " ARE " : " IS ");
    say((n > 1 ? n + " CLIPS ARE" : q.name + " IS") + " PASTED AT " + posWords(at).toUpperCase() + ". " + who + tlLen(span).toUpperCase() + " LATER FROM THERE.");
  });
}
// The heads as numbers only (791): each track's number in its block of colour, and the room to the timeline. An arrow over the heads turns them, and VIEW; kept with the page's layout
function numHead(y, ch, c, me, mute, solo, plays) {      // muted: the number in an empty box. Soloed: a line of the loop's colour under it. Greyed: it plays its session (527). The chosen one: on a block of its colour
  const k = me ? PAPER : plays ? c : fade(c, 0.5);
  if (mute) box(3, y - 1, 11, 9, k); else rect(3, y - 1, 11, 9, k);
  text(ch === "M" ? 5 : 6, y, ch, mute ? k : me ? c : PAPER);
  if (solo) rect(3, y + 8, 11, 2, me ? PAPER : HEADC);
}
function headsTurn() { ui.arrNums = !ui.arrNums; keep(); say(ui.arrNums ? "THE TRACKS ARE THEIR NUMBERS ONLY: MORE ROOM FOR THE TIMELINE. THE ARROW OVER THEM BRINGS THEIR NAMES AND BUTTONS BACK." : "THE TRACKS HAVE THEIR NAMES AND BUTTONS AGAIN."); }
function drawArrange() {
  const slim = !PHONE && !!ui.arrNums; if (!PHONE) TLW = slim ? TLNUM : 135;      // (a phone's own: drawPhone)
  const s = S.state, RY = SY + LSH, items = arrParse(), top = RY + HEAD, ox = OX, gx = TLW, gw = W - gx, playing = s[0] > 0, abar = s[9], frac = s[12], la = s[10], ln = s[11], writing = arrWriting();
  { const all = gw !== arrGW && arrWhole(); arrGW = gw; if (all) ui.abwd = arrZMin(); }      // (all the way out it stays so when the window or the browser changes the room: 743)
  BWD = ui.abwd >= 1 ? Math.min(arrZMax(), ui.abwd | 0) : AZOOM[zoomI()];
  const pw = BWD / 16, lanes = [...Array(ANR).keys()].map(arrLanes), lh = lanes.map((l) => l.reduce((n, q) => n + q.h, 0)), LR = ANR - 1;
  ARH = Math.max(14, Math.min(30, Math.floor((TABY - top - lh.reduce((a, b) => a + b, 0)) / ANR)));
  const rh = lanes.map((_, t) => arrRowH(t)), allH = rh.reduce((a, b) => a + b, 0) + lh.reduce((a, b) => a + b, 0), room = TABY - top;      // rows taller than the room: scrolled up and down by the wheel (528, answer 16; 557)
  proj.arrY = Math.max(0, Math.min(Math.max(0, allH - room), proj.arrY));      // (a fraction kept: a trackpad's small turns add up, 557)
  { let y = top - Math.round(proj.arrY); ARY = lanes.map((l, t) => { const at = y; y += rh[t] + lh[t]; return at; }); }
  const gridH = Math.min(room, ARY[LR] + rh[LR] + lh[LR] - top), last16 = Math.max(256, ...items.flat().map((i) => i.at + i.len), ...[...Array(ANR).keys()].map((t) => { const a = (rowTl(t) && rowTl(t).apts) || []; let m = 0; for (let i = 0; i < a.length; i += 3) m = Math.max(m, a[i]); return m; })) + 256;
  arrSong = Math.ceil((last16 - 256) / 16);
  if (playing && !drag && !two && !stopping()) { const at = (abar + frac) * BWD, px = at - arrX; if (px < 0 || px >= gw) arrX = at - (writing ? gw / 2 : gw / 8); }      // keep the playhead in sight: once it leaves the view, the view turns so it is at its left eighth, as Live turns the page (556; while written, in its middle); not while a hand drags, or two fingers are down (557)
  arrX = Math.max(0, Math.min(Math.max(0, last16 * pw - gw), arrX));
  const sx = Math.round(arrX), x16 = (p) => gx + Math.round(p * pw) - sx, bx = (b) => x16(b * 16), posAt = (p) => Math.max(0, Math.floor((p.x - ox - gx + sx) / pw));
  const mp = mouse.x - ox >= gx ? posAt(mouse) : -1;
  // the corner: the loop, or while the session is written here WRITING; and the way to the master's devices. With the tracks as numbers only it is drawn
  // over the ruler's right end, beside SELECT, with no MASTER (its row's own letter is the way there): x0 where it starts, lw LOOP's width
  const corner = (x0, lw) => {
    if (writing) { rect(x0 + 3, RY + 4, 5, 5, REC); text(x0 + 10, RY + 3, "WRITING", REC); hit(x0, RY, 54, HEAD, { tip: WRITING_WHY }); }
    else {                                              // the LOOP switch: a block of the loop's colour while it is on, dark while it is off (512)
      const ol = hit(x0, RY, lw + 4, HEAD, { tip: "The loop is " + (ln ? "on" : "off") + ". Click to turn it " + (ln ? "off" : "on"), click: () => loopTurn(la, ln) });
      fillr(x0 + 2, RY + 1, lw, 11, ln ? HEADC : OFF); if (ol) box(x0 + 2, RY + 1, lw, 11, INK);
      text(x0 + 2 + ((lw - tw("LOOP")) >> 1), RY + 3, "LOOP", ln ? PAPER : INK);
    }
    const bx0 = slim ? x0 + 56 : 94, tx0 = bx0 + 20;
    {                                                   // BACK TO ARRANGEMENT, beside LOOP and MASTER (527): lit while any row plays its session
      const n = onSession(), bo = hit(bx0, RY + 1, 18, 11, { tip: n ? n + " TRACKS PLAY THEIR SESSION. Click: every track plays the arrangement again" : "Every track plays the arrangement",
        click: () => { if (!onSession()) return; send("w_arrback"); say("EVERY TRACK PLAYS THE ARRANGEMENT AGAIN."); } });
      fillr(bx0, RY + 1, 18, 11, n ? HEADC : OFF); if (bo) box(bx0, RY + 1, 18, 11, INK);
      backSign(bx0 + 6, RY + 3, n ? PAPER : DIM);
    }
    { const tall = rowsTall(); button(tx0, RY + 1, 18, 11, (cc) => rowsSign(tx0 + 6, RY + 3, cc, !tall), tall, { tip: tall ? "Every track is tall. Click: all of them small again, the returns and the master too" : "Make every track tall enough to show its notes or its sound. Click again for small. One track alone: drag its lower edge, or with a finger its name, up or down", click: rowsAll }); }
  };
  if (PHONE) {                                          // (its tools are in a row of their own: phoneArrTools) the arrow that opens the heads, and folds them again
    const wide = !!ui.phHeads, ov = hit(0, SY, TLW - 1, LSH + HEAD, { tip: wide ? "Make the tracks' heads narrow, for more of the timeline" : "Open the tracks' heads: each track's own buttons", click: () => { ui.phHeads = !wide; keep(); say(wide ? "THE TRACKS' HEADS ARE NARROW." : "THE TRACKS' HEADS ARE OPEN."); } });
    if (writing) { rect(3, RY + 4, 5, 5, REC); } else for (let i = 0; i < 4; i++) rect(TLW - 11 + i, RY + (wide ? 3 - i : i), 1, 1 + 2 * (wide ? i : 3 - i), ov ? INK : DIM);
    text(3, RY + 1, wide ? "TRACKS" : "TRK", ov ? INK : DIM);
  } else {                                              // over the heads: the arrow that makes them numbers only, or whole again (791)
    const ov = hit(0, SY, TLW - 1, slim ? LSH + HEAD - 1 : LSH, { tip: slim ? "The tracks are their numbers only. Click to have their names and buttons back" : "Make the tracks their numbers only, for more of the timeline", click: headsTurn }), k = ov ? INK : DIM;
    if (slim) for (let i = 0; i < 4; i++) rect(7 + i, SY + 8 + i, 1, 7 - 2 * i, k);
    else { text(3, SY + 2, "TRACKS", k); for (let i = 0; i < 4; i++) rect(TLW - 9 - i, SY + 1 + i, 1, 7 - 2 * i, k); }
  }
  if (!slim && !PHONE) {
    corner(0, 50);
    button(54, RY + 1, 38, 11, "MASTER", showMaster, { tip: showMaster ? "A return or the master is shown below. Click to go back to the chosen track" : "Show the master's devices below: its MIX and its effects. The returns are beside the tracks in the session",
      click: () => { if (showMaster) select(sel.t, sel.c); else { selectStrip(2); ui.tab = 0; } } });
  }
  rect(0, RY + HEAD - 1, W, 1, LINE);
  rect(gx - 1, SY, 1, TABY - SY, LINE);
  // the tracks, down the left; then the returns and the master (526); clipped to the rows' room, which scrolls (528)
  clipTo({ x: 0, y: top, w: W, h: room });
  g.save(); g.beginPath(); g.rect(0, top, W, room); g.clip();
  const edge = (y, w, h, o) => (y + h > top && y < TABY ? grip(0, Math.max(top, y), w, Math.min(TABY, y + h) - Math.max(top, y), o) : false);      // a handle, only where the rows show (560: one scrolled out of the room lay over the ruler)
  for (let t = 0; t < ANR; t++) {
    const sx3 = t - 8, AR = rh[t], isStrip = t >= 8, T = isStrip ? null : tr(t), st3 = isStrip ? stripSt(sx3) : null;
    const y = ARY[t], c = rowCol(t), isSel = isStrip ? showMaster && strip === sx3 : t === sel.t && !showMaster, name = rowName(t), ty = (ARH - 8) >> 1, bc = brush(t), anyShown = rowLanes(t).some((l) => l.show), shown = lanes[t].length > 0, pts = aPoints(t);
    // its height: by its lower edge, and for a finger, which that is too thin for, by its name: up or down (592)
    const high = { start: () => AR, drag: (d, h0) => { const nh = Math.min(ALHMAX, Math.round(h0 + d.dy)), v = nh <= ARH ? 0 : nh; if (v !== ((rowTl(t) && rowTl(t).ah) | 0)) send("w_arrview", t, 3, 0, v); } }, byFinger = lastPtr !== "mouse", fTip = byFinger ? ". Drag it up or down for its height" : "";
    let ly = y + AR;
    lanes[t].forEach(({ id, h, param }, li) => {        // its lanes' names, under it; a lane's lower edge is its height's handle
      const nm = laneName(t, id), gone = laneGone(t, id);
      const ov = hit(0, ly, TLW - 1, h - 3, { tip: nm + " of " + name + " on the timeline: the mixer's moves, written while the session was recorded into the arrangement, or drawn by hand\n- Right-click: clear the lane" + (byFinger ? "\n- Drag it up or down: its height" : ""), menu: () => arrLaneMenu(t, id),
        ...(byFinger ? { start: () => h, drag: (d, h0) => { const nh = Math.max(18, Math.min(ALHMAX, Math.round(h0 + d.dy))); if (nh !== alaneAt(t, id).h) send("w_arrview", t, 2, param, nh, id); } } : {}) });
      if (!slim) text(TLW < 100 ? 3 : 16, ly + Math.min(5, (h - 8) >> 1), fitw(nm, TLW - (TLW < 100 ? 5 : 32)), ov && !gone ? c : DIM);
      if (li === 0 && TLW >= 100) {                        // the first lane's: + for ADD A LANE (answer 16)
        const py = ly + Math.max(0, Math.min(3, (h - 13) >> 1));
        button(TLW - 15, py, 12, 11, "+", false, { tip: "Add an automation lane to " + name, click: () => arrAddMenu(t, ox + TLW - 15, py + 12) }, c);
      }
      const hy = ly + h - 1, hov = edge(hy - 2, W, 4, { tip: nm + " of " + name + " is " + h + " dots tall. Drag its lower edge for its height, 18 to 432; double-click for 18", cursor: "ns-resize",
        start: () => h, drag: (d, h0) => { const nh = Math.max(18, Math.min(ALHMAX, Math.round(h0 + d.dy))); if (nh !== alaneAt(t, id).h) send("w_arrview", t, 2, param, nh, id); }, dbl: () => { send("w_arrview", t, 2, param, 18, id); say(nm + " OF " + name.toUpperCase() + " IS 18 DOTS TALL AGAIN."); } });
      rect(0, hy, W, 1, hov || (drag && drag.r.cursor === "ns-resize" && Math.abs(drag.p.y - hy) < 3) ? INK : t === LR && id === lanes[t][lanes[t].length - 1].id ? INK : GREY);
      ly += h;
    });
    if (PHONE && TLW < 100) arrSlimHead(t, y, AR, byFinger ? high : {});
    else if (isStrip) {                                 // a strip's: as the session's column header has it, its name with no box, its words as the tip, no renaming (answers 11)
      hit(0, y, TLW - 1, AR, { tip: SNAME[sx3] + ": " + stripName(sx3) + ". Click for its devices and its clips below" + (sx3 < 2 ? ". What the tracks send to " + "AB"[sx3] + " comes here" : ": every track and both returns come here") + fTip, ...(byFinger ? high : {}),
        click: () => { proj.selArr = null; selectStrip(sx3); say(SNAME[sx3] + ". ITS DEVICES AND ITS CLIPS ARE BELOW."); }, menu: () => trackMenu(sxT(sx3)) });
      if (isSel) rect(0, y, TLW - 1, AR - 1, c);
      if (slim) numHead(y + ty, "ABM"[sx3], c, isSel, sx3 < 2 && st3.mute, false, follows(t));
      else ntext(16, y + ty, stripName(sx3), !follows(t) ? DIM : isSel ? PAPER : c, 36);      // (DIM: it plays its session, 527)
    } else {
      hit(0, y, TLW - 1, AR, { tip: "Track " + (t + 1) + " " + name + ". Double-click to rename it; right-click for more" + fTip, ...(byFinger ? high : {}), click: () => { proj.selArr = null; select(t, t === sel.t ? sel.c : bc < 16 ? bc : Math.max(0, Math.min(15, T.clip))); }, dbl: () => rename(t, 0, y + ((ARH - HEAD) >> 1)), menu: () => trackMenu(t) });
      if (isSel) rect(0, y, TLW - 1, AR - 1, c);
      if (slim) numHead(y + ty, String(t + 1), c, isSel, !!T.mute, !!T.solo, follows(t));
      else {
        rect(2, y + ty - 1, 11, 9, isSel ? PAPER : c);
        text(5, y + ty, t + 1, isSel ? c : PAPER);
        ntext(16, y + ty, name, !follows(t) ? DIM : isSel ? PAPER : INK, 36);
      }      // (DIM: it plays its session, 527)
    }
    if (TLW >= 100) {                                   // (as numbers only, or on a phone's narrow heads, a track has its number and its list: 791, 799)
    const by = y + ((ARH - 11) >> 1), put = (x, w, label, on, o) => { rect(x, by, w, 11, PAPER); button(x, by, w, 11, label, on, o, c); }, used3 = isStrip ? st3.used : T.used;
    const isNew = newPicked(t);                            // (NEW CLIP is what this row lays down: 740)
    put(56, 22, isNew ? "NEW" : bc < 16 ? "C" + (bc + 1) : (cc) => icon(63, by + 2, "audio", cc), false, { tip: name + " lays down " + (isNew ? "a new empty clip" : bc < 16 ? "clip " + (bc + 1) : rowClip(t, bc) + ", the sound last used on it,") + " when you drag along its row. Click to choose another",
      click: () => openMenu(ox + 56, by + 12, "LAY DOWN", layDownRows(t).concat(Array.from({ length: ROWS }, (_, k) => ({ label: rowClip(t, k) + (used3 >> k & 1 ? "" : "  EMPTY"), on: k === bc && !isNew, pick: () => { newPick(t, false); if (!isStrip && T.type === 3 && clipOf(model, t, k).au) auUsed(t, k); else { proj.arrClip[t] = k; delete proj.auLast[t]; } } })))) });
    if (isStrip) {                                      // a strip has no solo and no arm; a return has its mute, the master none (526)
      if (sx3 < 2) put(80, 12, "M", st3.mute, { tip: name + (st3.mute ? " is muted. Click to unmute" : ". Click to mute"), click: () => send("w_stripfx", sx3, 4, 0, st3.mute ? 0 : 1) });
    } else {
    put(80, 12, "M", !!T.mute, { tip: name + (T.mute ? " is muted. Click to unmute" : ". Click to mute"), click: () => send("w_mute", t, T.mute ? 0 : 1) });
    put(93, 12, "S", !!T.solo, { tip: name + (T.solo ? " is soloed. Click to let the others back in" : ". Click to hear it alone"), click: () => send("w_solo", t, T.solo ? 0 : 1) });
    {                                                   // its arm, after S (docs/mockups/arm/NOTES.md 3): lit in its colour while armed, red while Record is on
      const armed = isArmed(t), dot = (cc) => { rect(106 + 4, by + 3, 3, 5, cc); rect(106 + 3, by + 4, 5, 3, cc); };
      rect(106, by, 12, 11, PAPER);
      button(106, by, 12, 11, dot, armed, { tip: armTip(t, name), click: () => { if (mods.shift) armAsWell(t); else { proj.selArr = null; select(t, t === sel.t ? sel.c : bc); } } }, armed && (s[8] & 2) > 0 ? REC : c);
    }
    }
    {                                                   // its lanes: shown or folded away. A block of its colour while it has any point, so a folded lane is not forgotten
      const lo = hit(119, by, 12, 11, { tip: (shown ? name + "'s lanes show" : name + "'s lanes are folded away") + (pts ? "; it has lane points" : "") + ". Click to " + (shown ? "fold them away: they still play" : "show them" + (anyShown ? "" : ", LEVEL first")) + ". Right-click: which lanes show",
        click: () => { send("w_arrview", t, 0, shown ? 1 : 0); say(shown ? name.toUpperCase() + "'S LANES ARE FOLDED AWAY. THEY STILL PLAY." : name.toUpperCase() + "'S LANES ARE SHOWN" + (anyShown ? "." : ": LEVEL.")); },
        menu: () => arrLanesList(t, ox + 119, by + 12) });
      const bg = pts ? (isSel ? PAPER : c) : OFF, fg = pts ? (isSel ? c : PAPER) : c;
      rect(119, by, 12, 11, PAPER); fillr(119, by, 12, 11, bg); if (lo) box(119, by, 12, 11, INK); laneSign(121, by + 2, fg, shown);
    }
    }
    const he = edge(y + AR - 2, TLW - 1, 3, { tip: name + " is " + AR + " dots tall. Drag its lower edge for its height, up to 432; double-click for small", cursor: "ns-resize",
      ...high, dbl: () => { send("w_arrview", t, 3, 0, 0); say(name.toUpperCase() + " IS SMALL AGAIN."); } });
    rect(0, y + AR - 1, W, 1, t === LR && !shown ? INK : GREY); if (he) rect(0, y + AR - 1, TLW - 1, 1, INK);
    if (byFinger && AR >= 30 && TLW >= 100) { const gc = isSel ? PAPER : GREY; rect(28, y + AR - 4, 14, 1, gc); rect(28, y + AR - 2, 14, 1, gc); }      // where a finger may pull: two short lines under the name
  }
  g.restore(); clipTo(null);
  // the timeline: clipped to its own part of the screen
  clipTo({ x: gx, y: SY, w: gw, h: TABY - SY });
  g.save(); g.beginPath(); g.rect(gx, SY, gw, TABY - SY); g.clip();
  { // the ruler: a number on every bar it has room for; from 48 dots a bar, its beats marked, and from 32 dots a beat numbered (5.2).
    // Down the rows (556): a line every 4 bars; at every bar from 48 dots a bar, every beat from 24 dots a beat, every sixteenth from 12 dots a sixteenth;
    // a beat's line half as strong as a bar's, a sixteenth's a quarter. Under 12 dots a bar (743): a number and a line down the rows every 4, 8, 16 or 32 bars, whichever first has 24 dots, and four marks to each
    const every = BWD >= 24 ? 1 : 2, secs = inTime(), num = BWD >= 12 ? 4 : [4, 8, 16].find((n) => n * BWD >= 24) || 32, tick = BWD >= 12 ? 1 : num / 4;
    if (secs) drawSecs(gx, gw, sx, RY, pw);
    for (let b = Math.floor(sx / BWD / tick) * tick; bx(b) < W; b += tick) {
      const x = bx(b);
      if (!secs) {
      rect(x, RY + (b % num ? 8 : 0), 1, b % num ? HEAD - 9 : HEAD - 1, b % num ? GREY : INK);
      if (b % every === 0 && (BWD >= 12 + 4 * String(b + 1).length || b % num === 0)) text(x + 3, RY + 3, b + 1, b % num ? DIM : INK);
      if (BWD >= 48) for (let q = 1; q < 4; q++) { const qx = x16(b * 16 + q * 4); rect(qx, RY + HEAD - 4, 1, 3, GREY); if (BWD >= 128) text(qx + 3, RY + 3, (b + 1) + "." + (q + 1), DIM); }
      }
      const every16 = BWD >= 192 ? 1 : BWD >= 96 ? 4 : 16;
      for (let q = every16; q < 16; q += every16) rect(x16(b * 16 + q), top, 1, gridH, fade(GREY, q % 4 ? 0.25 : 0.5));
      if (b % num === 0 || BWD >= 48) rect(x, top, 1, gridH, GREY);
    }
  }
  { // the loop strip (512): the loop as a block from its first to its last sixteenth, the loop's colour while it is on and
    // a shade lighter than the strip while it is off, where it was (lastLoop). On the GRID: a drag where there is no loop
    // draws a new one, on; a drag on an end moves that end, on its middle the whole loop; a click turns it on or off
    const A = ln ? la : lastLoop[0], N = ln ? ln : lastLoop[1], lx = x16(A), lw = Math.max(1, x16(A + N) - lx), g16 = agrid();
    const span = (a, n) => { a = Math.max(0, a); n = Math.max(g16, n); if (a !== loopNow[0] || n !== loopNow[1] || !loopNow[2]) { loopNow = [a, n, 1, 1]; send("w_arrloop16", a, n); } };
    const ends = lw >= 10;                              // (523: a loop under 10 dots wide has no handles, all middle)
    rect(gx, SY, gw, LSH, WELL);
    rect(lx, SY, lw, LSH, ln ? HEADC : GREY);
    if (ends) { const hc = ln ? INK : DIM; rect(lx, SY, 3, LSH, hc); rect(lx + lw - 3, SY, 3, LSH, hc); }      // its handles: 3 dots, white, dim while off (523)
    hit(gx, SY, gw, LSH, { tip: "The loop. Drag along here to draw it", start: (p) => { loopNow = [A, N, ln ? 1 : 0, 0]; return asnap(posAt(p)); },
      drag: (d, p0) => { const e = asnap(posAt(mouse)); if (e !== p0) span(Math.min(p0, e), Math.abs(e - p0)); }, end: () => loopSaid() });
    const tip = "The loop, from " + posWords(A) + (inTime() ? " to " + posWords(A + N) : " to the end of " + loopEndWords(A + N - 1)) + ". Drag its ends or its middle to change it; click to turn it " + (ln ? "off" : "on");
    const move = (a, n) => { if (ln) return span(a, n); lastLoop = [Math.max(0, a), Math.max(g16, n)]; };      // (off: only the kept loop moves, no step of undo, nothing said: answer 2)
    const start0 = () => { loopNow = [A, N, ln ? 1 : 0, 0]; return 0; };
    hit(lx, SY, lw, LSH, { tip, cursor: "move", start: start0, click: () => loopTurn(la, ln), end: () => loopSaid(),
      drag: (d) => move(asnap(A + d.dx / pw), N) });
    if (ends) {
      hit(lx, SY, 4, LSH, { tip, cursor: "ew-resize", start: start0, click: () => loopTurn(la, ln), end: () => loopSaid(),
        drag: (d) => { const a = Math.max(0, Math.min(A + N - g16, asnap(A + d.dx / pw))); move(a, A + N - a); } });
      hit(lx + lw - 4, SY, 4, LSH, { tip, cursor: "ew-resize", start: start0, click: () => loopTurn(la, ln), end: () => loopSaid(),
        drag: (d) => { const e = Math.max(A + g16, asnap(A + N + d.dx / pw)); move(A, e - A); } });
    }
  }
  // the ruler: a click moves the playhead; a drag up or down zooms and sideways moves along, the time pressed staying
  // under the pointer (513)
  // the loop's ends brought to the playhead (the owner, 578): in the right-click list of the ruler, the loop strip and an empty place in a row
  const lA = ln ? la : lastLoop[0], lN = ln ? ln : lastLoop[1], ph16 = Math.round((abar + frac) * 16), loopTo = (a, n) => { send("w_arrloop16", a, n); say("THE LOOP IS ON, " + posWords(a).toUpperCase() + " TO " + posWords(a + n).toUpperCase() + "."); };
  const loopRows = writing ? [] : [
    { label: "MOVE LOOP TO PLAYHEAD", tip: "The whole loop goes to the playhead, " + posWords(ph16) + ", as long as it is, and is on", pick: () => loopTo(ph16, lN > 0 ? lN : 16) },
    { label: "LOOP STARTS AT THE PLAYHEAD", tip: "The loop begins where the playhead is, " + posWords(ph16) + ", and is on. Its end stays, or goes along when the playhead is past it", pick: () => loopTo(ph16, lN > 0 && ph16 < lA + lN ? lA + lN - ph16 : lN > 0 ? lN : 16) },
    { label: "LOOP ENDS AT THE PLAYHEAD", tip: "The loop ends where the playhead is, " + posWords(ph16) + ", and is on. Its start stays, or goes along when the playhead is before it", pick: () => { if (ph16 < 1) return say("THE PLAYHEAD IS AT THE START: THE LOOP CANNOT END THERE."); const a = lN > 0 && ph16 > lA ? lA : Math.max(0, ph16 - (lN > 0 ? lN : 16)); loopTo(a, ph16 - a); } }];
  if (loopRows.length) for (const h of hits) if (h.y === SY && h.h === LSH && h.x >= ox + gx - 1 && !h.menu && (h.tip || "").length) h.menu = () => loopStripMenu(lA, lN, ln > 0, loopRows);
  const zStart = (p) => (arrZ0 = { bw: BWD, at: (p.x - ox - gx + arrX) / BWD }), zDrag = (d, z0) => arrZoomAt(z0.bw * Math.exp(-d.dy * 0.02), z0.at, mouse.x - ox - gx);
  const zEnd = () => { const z0 = arrZ0; arrZ0 = null; if (z0) arrZoomEnd(z0.bw); };
  hit(gx, RY, gw - (PHONE ? 0 : 132), HEAD, { tip: mp >= 0 ? posWords(asnap(mp)).replace(/^b/, "B") + ". Click to move the playhead here. Drag up or down to zoom, sideways to move along" + pinchTip("the timeline") : "",
    start: zStart, drag: zDrag, end: zEnd, click: (p) => send("w_arrseek16", asnap(posAt(p))), menu: () => rulerMenu(loopRows) });
  const boxPos = (mx) => Math.max(0, (mx - ox - gx + Math.round(arrX)) / pw);      // (a box's edges: anywhere, off the grid)
  const clip0 = clipTo({ x: gx, y: top, w: gw, h: room });      // the rows: clipped to their room, which scrolls (528)
  g.save(); g.beginPath(); g.rect(gx, top, gw, room); g.clip();
  for (let t = 0; t < ANR; t++) {                      // the rows of items (the strips' too: 526)
    const y = ARY[t], c = rowCol(t), name = rowName(t), bc = brush(t), AR = rh[t], two = AR >= 22;
    { let ly = y + AR; lanes[t].forEach(({ id, h }) => { arrLane(t, id, ly, h, gx, gw, x16(0), pw, 0, 1e9, writing ? WRITING_WHY : null); ly += h; }); }
    const paint = (p0) => { const e = afloor(posAt(mouse)), a = Math.min(p0, e), b = Math.max(p0, e) + agrid(); ghost = { t, at: a, len: b - a, clip: bc, off: 0, fresh: newPicked(t) }; };
    const boxOn = (p) => boxStart(p, boxPos), boxHit = { start: boxOn, drag: () => boxTake(boxPos), end: () => boxEnd(false), drop: () => boxEnd(true) };
    hit(gx, y, gw, AR - 1, boxing() && !writing ? { tip: "Draw a box: the clips it covers are chosen. Drag one of them and they all move", cursor: "crosshair", ...boxHit,
      click: () => { if (proj.arrMany.length || proj.selArr) { proj.arrMany = []; proj.selArr = null; say("NO CLIP IS CHOSEN."); } },
      menu: () => { const at = afloor(mp); openMenu(mouse.x, mouse.y, (name + ", " + posWords(at)).toUpperCase(), [...newHereRow(t, at), ...pasteRows(t, at), ...(loopRows.length ? [{ sep: true }] : []), ...loopRows]); } }
      : { tip: writing ? WRITING_WHY : mp >= 0 ? name + ", " + posWords(afloor(mp)) + ", empty. Drag along to lay " + (newPicked(t) ? "a new empty clip" : bc < 16 ? "clip " + (bc + 1) : rowClip(t, bc)) + " here; double-click for " + (newPicked(t) ? "one bar" : rowAudio(t) ? "the whole of it" : "four bars of it") + (proj.arrCopy ? "; right-click to paste the copied item" : "") + (rowAudio(t) ? "" : (proj.arrCopy ? ", or for" : "; right-click for") + " a new clip") : "",
      start: (p) => afloor(posAt(p)), drag: (d, p0) => { if (!writing) paint(p0); }, end: () => { ghost = null; },
      drop: () => { if (ghost && ghost.fresh) return newClipLay(t, ghost.at, ghost.len); if (ghost && !writing) { send("w_arrlay", t, ghost.at, ghost.len, ghost.clip, 0); arrPick(t, ghost.at); } },
      click: () => { if (writing) return say(WRITING_WHY.toUpperCase() + "."); proj.selArr = null; if (t >= 8) { if (!showMaster || strip !== t - 8) selectStrip(t - 8); } else if (t !== sel.t || showMaster) select(t, bc < 16 ? bc : Math.max(0, Math.min(15, tr(t).clip))); },
      dbl: (p) => { if (writing) return; const b = afloor(posAt(p)), bq = rowAudio(t) ? clipOf(model, t, bc) : null, nx = Math.min(...items[t].filter((i) => i.at > b).map((i) => i.at), b + (bq && bq.len ? Math.max(1, Math.round(bq.len * stepLen16(bq.speed & 7))) : newPicked(t) ? 16 : 64)); if (newPicked(t)) return newClipLay(t, b, nx - b); send("w_arrlay", t, b, nx - b, bc, 0); arrPick(t, b); },
      menu: () => { const at = afloor(mp); openMenu(mouse.x, mouse.y, (name + ", " + posWords(at)).toUpperCase(), [...newHereRow(t, at), ...pasteRows(t, at), ...(loopRows.length ? [{ sep: true }] : []), ...loopRows]); } });
    for (const it of items[t]) {
      const x = x16(it.at), w = Math.max(2, Math.round(it.len * pw) - 1);
      if (x + w < gx || x > W) continue;
      const here = follows(t) && (abar + frac) * 16 >= it.at && (abar + frac) * 16 < it.at + it.len, me = proj.selArr && proj.selArr.t === t && proj.selArr.at === it.at, label = rowClip(t, it.clip), linked = !it.own;
      const inMany = proj.arrMany.length > 1 && manyAt(t, it.at), boxy = boxing() && !writing;
      const moved = (d) => asnap(it.at + d.dx / pw), longer = (d) => Math.max(agrid(), asnap(it.at + it.len + d.dx / pw) - it.at), lefter = (d) => Math.min(it.at + it.len - 1, asnap(it.at + d.dx / pw));
      const tip0 = label + " of " + name + (linked ? ", linked to its session clip" : ", its own clip") + ", " + posWords(it.at) + " for " + tlLen(it.len);
      const over = hit(x, y, w, AR - 1, { tip: writing ? tip0 + ". " + WRITING_WHY : tip0 + ". Drag to move it; drag either edge; double-click for its notes; right-click for more; Delete takes it out",
        click: () => { if (writing) return say(WRITING_WHY.toUpperCase() + "."); if (boxy) { manyToggle(t, it.at); lastPick = "item"; return; } proj.arrMany = []; (lastPick = "item", proj.selArr = { t, at: it.at }); deviceLetGo(); rowSelect(t, it.clip); (lastPick = "item", proj.selArr = { t, at: it.at }); say(itemWords(t, it) + (linked ? ", LINKED." : ", ITS OWN CLIP.")); },
        dbl: () => { if (writing) return; if (boxy) { manyToggle(t, it.at); lastPick = "item"; return; } proj.arrMany = []; rowSelect(t, it.clip); (lastPick = "item", proj.selArr = { t, at: it.at }); ui.tab = 1; },
        start: (p) => { arrAlt = altHeld; return inMany ? { many: manyItems() } : boxy && !me ? { box: boxOn(p) } : 0; },     // (one of several chosen: all of them; with SELECT or Shift, one not chosen: the box begins on it, 586. Alt held as the drag begins: a copy, 524; the ghost on the row it would land on, 525)
        drag: (d, k) => { if (writing) return; const r = arrRowAt(mouse.y); if (k && k.box) return boxTake(boxPos); if (k && k.many) { proj.manyGhost = { ...manyFit(k.many, moved(d) - it.at, (r >= 0 ? r : t + (proj.manyGhost ? proj.manyGhost.dr : 0)) - t), copy: arrAlt }; return; }
          const to = r >= 0 ? r : ghost ? ghost.t : t; ghost = { t: to, at: moved(d), len: it.len, clip: it.clip, off: it.off, copy: arrAlt }; }, end: () => { ghost = null; proj.manyGhost = null; boxEnd(false); },
        drop: () => {
          if (proj.itemBox) return boxEnd(true);
          if (proj.manyGhost) return manyMove(proj.manyGhost.dt, proj.manyGhost.dr, proj.manyGhost.copy);
          if (!ghost) return;
          const to = ghost.t, at = ghost.at;
          if (ghost.copy) { if (to !== t || at !== it.at) arrDragCopy(t, it, to, at); }
          else if (to !== t) arrDragMove(t, it, to, at);
          else if (at !== it.at) { send("w_arredit", t, it.at, 0, at); arrPick(t, at); } },
        menu: () => (inMany ? manyMenu(t, afloor(posAt(mouse))) : itemMenu(t, it, asnap(posAt(mouse)), afloor(posAt(mouse)))) });
      const whole = boxy || inMany || (BWD < 12 && w < 10);      // (zoomed out past 12 dots a bar, an item under 10 dots wide has no edges to take, all middle, as the loop has: 523, 743)
      const hr = whole ? false : hit(x + w - 4, y, 5, AR - 1, { tip: "The end of " + label + ". Drag to make it longer or shorter", cursor: "ew-resize",
        drag: (d) => { if (!writing) ghost = { t, at: it.at, len: longer(d), clip: it.clip, off: it.off }; }, end: () => { ghost = null; },
        drop: () => { if (ghost && ghost.len !== it.len) send("w_arredit", t, it.at, 1, ghost.len); } });
      const hl = whole ? false : hit(x, y, 4, AR - 1, { tip: "The start of " + label + ". Drag to move it; what is heard at every bar stays as it was", cursor: "ew-resize",
        drag: (d) => { if (!writing) { const a = lefter(d); ghost = { t, at: a, len: it.at + it.len - a, clip: it.clip, off: it.off }; } }, end: () => { ghost = null; },
        drop: () => { if (ghost && ghost.at !== it.at) { send("w_arredit", t, it.at, 2, ghost.at); arrPick(t, ghost.at); } } });
      rect(x, y + 1, w, AR - 3, PAPER);
      const going = inMany && proj.manyGhost && !proj.manyGhost.copy;      // (being moved with the others: faded where it was, so where it would lie is what shows)
      box(x, y + 1, w, AR - 3, going ? fade(c, 0.4) : inMany ? INK : over || me ? c : fade(c, 0.6));
      if ((me || inMany) && !going && w > 4) box(x + 1, y + 2, w - 2, AR - 5, inMany ? INK : c);
      if (hl) rect(x, y + 1, 2, AR - 3, INK);           // an edge under the pointer: white, a handle
      if (hr) rect(x + w - 2, y + 1, 2, AR - 3, INK);
      const lw = Math.min(w - 2, two ? w - 2 : cased(() => tw(label)) + 6 + (linked ? 10 : 0));
      if (here) rect(x + 1, y + 2, lw, two ? 9 : AR - 5, c);
      const ink = here ? PAPER : INK, lx = x + 3, lyy = y + (two ? 3 : (AR - 8) >> 1);
      // (zoomed out past 12 dots a bar, a clip too short for both has its name, not the sign: 743)
      if (linked && w > (BWD < 12 ? 34 : 24)) { chainSign(lx, lyy, here ? PAPER : c); if (w > 34) ntext(lx + 10, lyy, label, ink, w - 14); }
      else if (w > 14) ntext(lx, lyy, label, ink, w - 4);
      if (two) { rect(x + 1, y + 11, w - 2, 1, over || me ? c : fade(c, 0.6)); if (AR < ARTALL || !arrMini(t, it, x, w, y + 13, AR - 17, x16, gx, W, c)) dith(x + 2, y + 13, w - 4, AR - 17, APAT[t % 8], c); }
      else if (w > 4 && w <= 14 && !here) dith(x + 2, y + 3, w - 4, AR - 7, APAT[t % 8], c);      // (too short for a name: filled, 743)
      else if (w - lw > 6) dith(x + lw + 2, y + 3, w - lw - 4, AR - 7, APAT[t % 8], c);
    }
    { const q = recShown();                             // sound, or notes (742), being recorded onto this row (593): where it waits to begin, then as long as it has got
      if (q && q.t === t && q.st <= 3) {
        const x = x16(q.at), w = Math.max(2, Math.round((q.st === 1 ? 16 : Math.max(0.5, q.len)) * pw) - 1), on = Math.floor(now / 300) % 2 === 0;
        if (q.st === 1) { if (on) box(x, y + 1, w, AR - 3, REC); }
        else {
          rect(x, y + 1, w, AR - 3, q.st === 3 && !on ? fade(REC, 0.6) : REC);
          if (w > 8) { rect(x + 3, y + 5, 3, 5, PAPER); rect(x + 2, y + 6, 5, 3, PAPER); }
          if (w > 34) text(x + 11, y + (two ? 4 : (AR - 8) >> 1), "REC", PAPER);
          if (w > 74) text(x + 33, y + (two ? 4 : (AR - 8) >> 1), (q.len / 16).toFixed(q.notes ? 0 : 1), PAPER);
        }
      } }
    if (proj.manyGhost) for (const it of manyItems()) if (it.t + proj.manyGhost.dr === t) {      // .. and where several would (586)
      const x = x16(it.at + proj.manyGhost.dt), w = Math.max(2, Math.round(it.len * pw) - 1); dith(x, y + 1, w, AR - 3, "d50", c); box(x, y + 1, w, AR - 3, INK);
      if (proj.manyGhost.copy && w > 8) { rect(x + 2, y + 3, 7, 9, PAPER); text(x + 3, y + 4, "+", c); }
    }
    if (ghost && ghost.t === t) {                       // where a dragged or new item would lie
      const x = x16(ghost.at), w = Math.max(2, Math.round(ghost.len * pw) - 1);
      dith(x, y + 1, w, AR - 3, "d50", c); box(x, y + 1, w, AR - 3, c);
      const gl = ghost.fresh ? "NEW" : (ghost.copy ? "+ " : "") + rowClip(ghost.t, ghost.clip);      // (a copy's: "+ " before it, as the session's Alt and a drag shows, 524)
      rect(x + 2, y + 3, tw(gl) + 4, 9, PAPER); text(x + 4, y + 4, gl, c);
    }
  }
  if (proj.itemBox && proj.itemBox.moved) {                         // the box, over the rows; held at an edge, the timeline goes on under it
    const q = proj.itemBox, mx = mouse.x - ox, step = Math.max(2, Math.round(gw / 90));
    if (mx > gx + gw - 8 || mx < gx + 4) { arrX = Math.max(0, arrX + (mx < gx + 4 ? -step : step)); boxTake(boxPos); }
    const a = x16(Math.min(q.p0, q.p1)), b = x16(Math.max(q.p0, q.p1)), ya = Math.min(q.y0, q.y1) - Math.round(proj.arrY), yb = Math.max(q.y0, q.y1) - Math.round(proj.arrY);
    dith(a, ya, Math.max(1, b - a), Math.max(1, yb - ya), "d12", INK); box(a, ya, Math.max(2, b - a), Math.max(2, yb - ya), INK);
  }
  drawMenuShow(x16, top, Math.min(TABY, top + gridH));
  g.restore(); clipTo(clip0);
  const px = Math.round(bx(abar) + frac * BWD), pc = writing ? REC : HEADC;      // the playhead: red while the session is written here
  rect(px, RY, 1, gridH + HEAD, pc); rect(px - 3, RY, 7, 4, pc);
  g.restore(); clipTo(null);
  if (!PHONE) { // GRID and the zoom, over the ruler's right end (answer 3)
    const x = W - 86, gi = gridI(), zi = zoomI();
    rect(x - 46, RY, 132, HEAD - 1, PAPER);
    if (slim) { rect(x - 144, RY, 98, HEAD - 1, PAPER); corner(x - 144, 50); }
    button(x - 44, RY + 1, 42, 11, "SELECT", selMode, { tip: "Select: " + (selMode ? "on. A drag draws a box and the clips it covers are chosen; a click adds one or lets it go. Click for laying clips down again" : "off. Click, and a drag draws a box to choose clips. With a mouse, Shift and a drag does it without this"),
      click: () => { selMode = !selMode; say(selMode ? "SELECT IS ON: DRAW A BOX OVER CLIPS, THEN DRAG ONE OF THEM." : "SELECT IS OFF: A DRAG LAYS A CLIP DOWN."); } });
    const go = hit(x, RY + 1, 58, 11, { tip: "Grid: " + AGRIDW[gi].toLowerCase() + ". Laying, moving, trimming, splitting, the loop, the playhead's click and a lane's points land on it. Kept with the project, as the zoom is. Click to choose",
      click: () => openMenu(ox + x, RY + 13, "GRID", AGRIDW.map((w, i) => ({ label: w, on: i === gi, pick: () => { send("w_arrgrid", i, -1); say("THE TIMELINE'S GRID: " + w + "."); } }))) });
    fillr(x, RY + 1, 58, 11, OFF); if (go) box(x, RY + 1, 58, 11, INK);
    text(x + 4, RY + 3, "GRID", DIM); text(x + 30, RY + 3, fitw(AGRIDW[gi], 27), INK);
    const zFar = arrZMin(), zOut = [...AZOOM].reverse().find((z) => z < BWD) || Math.min(BWD, zFar), zIn = AZOOM.find((z) => z > BWD) || arrZMax();      // (the next of the four steps either way: 513; past 96, one bar the timeline's width: 556; past 12, the whole song: 743)
    const zoom = (z) => { if (z === BWD) return; const mid = (arrX + gw / 2) / BWD; ui.abwd = z; keep(); BWD = z; if (arrZStep() !== zi) send("w_arrgrid", -1, arrZStep()); arrX = arrWhole() ? 0 : Math.max(0, mid * z - gw / 2); arrZSaid(); };
    button(x + 60, RY + 1, 12, 11, "-", false, { tip: arrWhole() ? "All the way out: the whole song is in view, a bar " + dotsWide(BWD) : "Zoom out: " + (zOut < 12 && arrSong * zOut <= gw ? "the whole song in view, " : "") + "a bar " + dotsWide(zOut) + " (now " + BWD + ")", click: () => zoom(zOut) });
    button(x + 73, RY + 1, 12, 11, "+", false, { tip: "Zoom in: a bar " + zIn + " dots wide (now " + BWD + ")", click: () => zoom(zIn) });
  }
  const pan = { start: () => [arrX, proj.arrY], drag: (d, v0) => { arrX = v0[0] - d.dx; proj.arrY = v0[1] - d.dy; } };      // the middle button, or two fingers: both ways (557)
  hits.push({ x: ox, y: top, w: gx, h: room, wheel: (dx, dy) => { proj.arrY += dy; }, pan });      // the track list: the wheel scrolls the rows up and down (answer 16)
  const atX = () => (mouse.x - ox - gx + arrX) / BWD;     // (the time under the pointer, in bars)
  // two fingers pinched over the timeline, its rows, lanes, ruler or loop strip (700): the time zooms, and the bar and the row that were under the fingers stay under them
  const pinch = { start: (x, y) => ({ bw: BWD, at: (x - ox - gx + arrX) / BWD, row: y + proj.arrY }), to: (v, k, x, y) => { arrZoomAt(v.bw * k, v.at, x - ox - gx); proj.arrY = v.row - y; }, end: (bw0) => arrZoomEnd(bw0) };
  hits.push({ x: ox + gx, y: SY, w: gw, h: TABY - SY, wheel: (dx, dy, e) => { if (e && (e.metaKey || e.ctrlKey)) return arrWheelZoom(dy || dx, atX(), mouse.x - ox - gx); if (Math.abs(dx) > Math.abs(dy)) arrX += dx; else if (e && e.shiftKey) arrX += dy; else proj.arrY += dy; }, pan, pinch });      // the timeline, Live's way: the wheel scrolls the rows; with Shift, or sideways, it moves time (557)
  hits.push({ x: ox + gx, y: RY, w: gw - (PHONE ? 0 : slim ? 230 : 132), h: HEAD, wheel: (dx, dy) => { if (Math.abs(dx) > Math.abs(dy)) arrX += dx; else arrWheelZoom(dy, atX(), mouse.x - ox - gx); },      // the ruler: the wheel zooms; the middle button zooms and moves along as the left does
    pan: { cursor: "move", start: () => zStart(mouse), drag: zDrag, end: zEnd } });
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
  gotAt: 0, saidAt: 0, rate: 0, was: 0, asks: 0, wakes: 0, why: "", host: 0, run: 0 };      // when a piece last came, when the player last reported; pieces a second; what the watch has had to do
const listenSpk = () => ui.spk === true;
function listenTell(click) { if (node && node.port && engine) node.port.postMessage({ listen: { on: lis.want, spk: listenSpk(), click: !!click } }); }     // click: LISTEN was clicked just now: only that takes the host's own sound from it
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
// A hidden page's timers are slowed (to once a minute after five minutes, in Chrome, while it is silent), but the
// player's own report, four times a second from the sound thread, is not: so the watch runs from that report, at most
// once a second, and the timer is only the stand-by for a player that has stopped reporting (docs/DEVICES-PLAN.md 9.1).
function listenBeat() { if (lis.want && performance.now() - (lis.watchAt || 0) >= 900) listenWatch(); }
function listenWatch() {
  if (!lis.want) return;
  const t = performance.now(), up = link === "up";
  lis.watchAt = t;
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
  soundIs("playback");                                  // (an iPhone in Silent Mode hears it too: 789)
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
  lis.run = lis.host;                                   // the launch it listens to
  listenTell(true);
  clearInterval(lis.hb); lis.hb = setInterval(listenBeat, 1000);    // said again each second: a page that has stopped saying so is let go by the host. And the chain is looked at
  say("LISTENING TO " + engineName() + " HERE. " + (listenSpk() ? "IT PLAYS ON TOO." : "IT IS QUIET ITSELF MEANWHILE: SPK LETS IT PLAY ON TOO."));
}
function listenStop(why) {
  if (!lis.want) return;
  lis.want = false; lis.state = "off";
  clearInterval(lis.hb);
  listenTell();
  if (lis.ctx) lis.ctx.suspend().catch(() => {});
  soundIs("auto");
  if (why !== "quiet") say("NO LONGER LISTENING HERE. " + engineName() + " HAS ITS OWN SOUND BACK.");
}
function listenGot(d) {                                 // a piece of the host's sound
  if (!lis.want || !lis.node) return;
  if (lis.seq >= 0 && d.seq !== ((lis.seq + 1) >>> 0)) lis.gaps++;
  lis.seq = d.seq; lis.pieces++; lis.gotAt = performance.now();
  if (lis.store) lis.store.put(d.sound); else lis.node.port.postMessage(d.sound.buffer, [d.sound.buffer]);
}
function listenSaid(s) { if (lis.said && s.dry > lis.said.dry) lis.dryAt = performance.now(); lis.said = s; lis.saidAt = performance.now(); if (lis.want && performance.now() - lis.gotAt < 2000) lis.state = s.going ? "on" : "wait"; listenBeat(); }
// LISTEN plays on while the page is not in front: it stops when it is turned off, when the link is lost, or when the
// page is closed (docs/DEVICES-PLAN.md 9.1)
addEventListener("pagehide", () => { if (lis.want) listenStop("quiet"); });

