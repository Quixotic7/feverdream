// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- the basics (docs/DEVICES-PLAN.md 10, pictures 24 and 25; 10.7 describes them control by control). Their live
// pictures are the engine's, asked for only while a panel is drawn (fxWatch: the worklet asks for no others)
const FXC = ACC.fx, FX_RED = "#ef4b3f";
const fxSlot = (dv) => dv === 16 || dv === 17 ? 0 : dv >= 40 && dv < 52 ? (dv - 40) % 4 : ({ 4: 0, 5: 1, 10: 2, 11: 3 })[dv];     // (a strip's place: its pictures are the strip's, FD_PT_STRIP, part 36)
let fxSeen = [], fxSent = "";
function fxSeenAs(a) { const was = fxSeen; fxSeen = a; return was; }      // (the rack drawn where it is not seen asks for no pictures: 20-phone-layout.js)
function fxWatch(dv, n = 0) { const s = fxSlot(dv); if (s === undefined) return null; fxSeen.push([s, n]); return S && S.fxv ? S.fxv[s] || null : null; }
function fxWatchSend() { const fxt = showMaster && strip >= 0 ? 10 + strip : -1, k = JSON.stringify(fxSeen) + fxt; if (k !== fxSent) { fxSent = k; if (node) node.port.postMessage({ fxw: fxSeen, fxt }); } fxSeen = []; }     // (fxt: a strip's, FD_PT_STRIP; -1 the chosen track's)
function fxKey(dv, p, x, y, w, label, c = FXC, h = 10) {            // a switch: a lit key
  if (!p) return;
  const on = val(p) === p.max;
  button(x, y, w, h, label, on, { tip: p.label + (on ? " is on. Click to switch it off" : " is off. Click to switch it on") + helpOf(p), click: () => { setInt(dv, p, on ? p.min : p.max); say(label + (on ? " OFF." : " ON.")); }, menu: pmenu(dv, p) }, c);
}
function fxList(dv, p, x, y, w, c = FXC, title = "", words = null) {   // a value as a list button: its word, the list under a click
  if (!p) return;
  const W2 = words || p.choices || [], cur = val(p) - p.min, nm = title || p.label;
  const oxd = OX; const over = hit(x, y, w, 10, { tip: nm + ": " + (W2[cur] || p.text) + ". Click for the list" + helpOf(p), click: () => openMenu(x + oxd, y + 11, nm, W2.map((wd, i) => ({ label: wd, on: i === cur, pick: () => { setInt(dv, p, p.min + i); say(nm + " " + wd + "."); } }))), menu: pmenu(dv, p) });
  fillr(x, y, w, 10, over ? GREY : OFF); text(x + 3, y + 2, fitw(W2[cur] || p.text, w - 12), c); lockSign(p, x + w - 4, y);
  for (let i = 0; i < 3; i++) rect(x + w - 8 + i, y + 4 + i, 5 - 2 * i, 1, c);
}
const fxHeld = new Map();                                // the meters' and the fold's last readings, a little slowed so they can be read
function fxEase(key, v, fall = 0.85) { const was = fxHeld.get(key); const n = was === undefined || v > was ? v : was * fall + v * (1 - fall); fxHeld.set(key, n); return n; }
function fxMeter(x, y, h, a, b) {                        // two bars, left and right, -60 to 0 dB from the bottom
  [a, b].forEach((pk, i) => {
    const f = Math.max(0, Math.min(1, (20 * Math.log10(Math.max(1e-6, pk)) + 60) / 60)), lit = Math.round(f * h);
    rect(x + i * 4, y, 3, h, OFF); rect(x + i * 4, y + h - lit, 3, lit, pk >= 1 ? FX_RED : ACC.ok);
  });
}
function drawUtility(x, y, dv, m) {                      // 10.4: INPUT and OUTPUT, the meters in and out either side
  const P = (i) => m.get(i), c = FXC;
  if (!P(11)) return;
  const v = fxWatch(dv), k = sel.t + ":" + dv + ":", e = (i) => fxEase(k + i, v && v.length >= 4 ? v[i] : 0);
  fxMeter(x, y + 13, 108, e(0), e(1)); fxMeter(x + 213, y + 13, 108, e(2), e(3));
  section(x + 13, y + 2, 92, "INPUT", c, 129);
  fxKey(dv, P(0), x + 13, y + 13, 44, "PHASE L"); fxKey(dv, P(1), x + 60, y + 13, 44, "PHASE R");
  text(x + 13, y + 28, "CHANNEL", DIM); fxList(dv, P(2), x + 13, y + 36, 91, c, "CHANNEL");
  knobCell(dv, P(3), x + 17, y + 50, "WIDTH", 34);
  fxKey(dv, P(4), x + 60, y + 59, 44, "MONO", c, 12);
  fxKey(dv, P(5), x + 13, y + 95, 57, "BASS MONO"); fxKey(dv, P(7), x + 73, y + 95, 31, "HEAR");
  numCell(dv, P(6), x + 13, y + 110, 60, "BELOW", c);
  section(x + 115, y + 2, 92, "OUTPUT", c, 129);
  const pan = P(12) && val(P(12)) === 1;               // (utility-after.png: BAL / PAN chooses what the knob does; DELAY lines tracks up)
  knobCell(dv, P(8), x + 115, y + 17, "GAIN", 42, "", 19); knobCell(dv, P(9), x + 161, y + 17, pan ? "PAN" : "BALANCE", 42, "", 19);
  if (P(13)) knobCell(dv, P(13), x + 115, y + 87, "DELAY", 34);
  if (P(12)) segBar(x + 159, y + 102, [21, 21], ["BAL", "PAN"], pan ? 1 : 0, ["BALANCE: each side turned down to favour the other", "PAN: the sound moved across, both sides kept"], (i) => { setInt(dv, P(12), i); say(i ? "PAN." : "BALANCE."); }, c);
  fxKey(dv, P(10), x + 114, y + 73, 45, "MUTE", c, 11); fxKey(dv, P(11), x + 162, y + 73, 45, "DC", c, 11);
}
function drawWidthFx(x, y, dv, m) {                      // 10.3: the stereo picture, dragged, and how it folds to mono
  const P = (i) => m.get(i), c = FXC;
  if (!P(4)) return;
  const v = fxWatch(dv), wx = x + 4, wy = y + 12, ww = 84, cx = wx + (ww >> 1), cy = wy + (ww >> 1), R = ww * 0.42;
  section(x + 3, y + 2, 87, "STEREO", c, 129);
  well(wx, wy, ww, ww, c);
  rect(cx, wy + 4, 1, ww - 8, GREY); rect(wx + 4, cy, ww - 8, 1, GREY);
  text(wx + 3, wy + 3, "L", DIM); text(wx + ww - 8, wy + 3, "R", DIM);
  if (v && v.length > 2) {                               // left against right, turned so a mono sound is a line straight up
    const n = (v.length - 1 - (v.length >= 323 ? 2 : 0)) >> 1;      // (after the points, PEAK's two numbers)
    for (let i = 0; i < n; i++) {
      const a = v[1 + i], b = v[1 + n + i], px = Math.round(cx + Math.max(-1, Math.min(1, (b - a) * 0.7071)) * R), py = Math.round(cy - Math.max(-1, Math.min(1, (a + b) * 0.7071)) * R);
      rect(px, py, 1, 1, c);
    }
  }
  pad2(wx, wy, ww, ww, dv, P(0), P(2), "The sound, left against right: a mono sound is a line straight up. Drag across for WIDTH, " + P(0).text + "; up and down for SPREAD, " + P(2).text);
  const fold = fxEase(sel.t + ":" + dv + ":fold", v && v.length ? v[0] : 1, 0.9), word = fold >= 0.75 ? "FOLDS WELL" : fold >= 0.4 ? "FOLDS THIN" : "CANCELS", wc = fold >= 0.75 ? ACC.ok : fold >= 0.4 ? ACC.warn : FX_RED;
  text(x + 3, y + 102, "MONO", DIM); rect(x + 31, y + 102, 59, 6, OFF); rect(x + 31, y + 102, Math.round(59 * Math.max(0, Math.min(1, fold))), 6, wc);
  text(x + 3, y + 114, word, wc);
  hit(x + 3, y + 100, 87, 22, { tip: "How well it folds to mono: " + word.toLowerCase() + ". The bar is the sound summed to mono against the sound as it is" });
  section(x + 100, y + 2, 115, "WIDTH", c, 129);
  knobCell(dv, P(0), x + 100, y + 17, "WIDTH", 56); knobCell(dv, P(2), x + 158, y + 17, "SPREAD", 56);
  knobCell(dv, P(1), x + 100, y + 55, "BASS MONO", 56); knobCell(dv, P(3), x + 158, y + 55, "SIDE TONE", 56);
  knobCell(dv, P(4), x + 137, y + 93, "LEVEL", 40);
  if (v && v.length >= 323) {                           // (width-after.png) PEAK: how much louder the louder side comes out than the input
    const pk = fxEase(sel.t + ":" + dv + ":peak", Math.max(v[321], v[322]), 0.95), word = (pk >= 0 ? "+" : "") + pk.toFixed(1);
    text(x + 180, y + 92, "PEAK", DIM); text(x + 180, y + 101, word, pk > 3 ? ACC.warn : INK);
    hit(x + 178, y + 90, 32, 20, { tip: "PEAK: the louder side comes out " + word + " dB against the input. Wide settings raise each side's peaks while the sum stays: watch the level after it" });
  }
}
// SCOPE (10.11, pictures 26 and 27): the picture is the device. KIND chooses it: WAVE and XY look at the sound; FRACTAL,
// TUNNEL, STARFIELD, PLASMA and BARS are for looks and move with it. Each is worked out from the engine's tap (core/fx.c
// x_scope_view, x_scope_art) as on the Move; FRACTAL and PLASMA come as what they are made from and are drawn here, in
// the page's own thread. OPTIONS at the picture's right edge folds a column of settings in and out: whether it is open
// is the first number of SCOPE's block, so it is kept with the device
const SC_KINDS = ["WAVE", "XY", "FRACTAL", "TUNNEL", "STARFIELD", "PLASMA", "BARS", "FEVER DREAM", "LIGHTHOUSE", "ZOETROPE"];
// an effect's own words for the Info box (10.12 gives SCOPE's)
const FX_HELP = new Proxy({}, { get: (_, k) => helpText("fx:" + String(k)) });     // the effects' help: web/js/help.js
const SC_SHAPE = [null, null, ["JULIA", "DRAGON", "DUST"], ["SQUARE", "ROUND", "DIAMOND"], ["OUT", "IN", "ACROSS"], ["SOFT", "BANDS", "RINGS"], ["BLOCKS", "SOLID", "MIRROR"], null, ["BEAM", "RINGS", "STORM"], null];
const SC_FEVER = 7, SC_ARTW = ["ONEIRIC", "HYBRID", "CINEMA", "PROCEDURAL"], SC_PALW = ["AMBER", "MONO", "GOLD", "GREEN", "BONE", "RED"];
// LIGHTHOUSE (docs/M0-AUDIT.md 169; the engine's SC_LIGHT): its films by name (FD_SCFILM), and PALETTE with the five FADEs after
// the six: the two tones fade from each pair to the next by themselves, in that many bars (SC_FADEBARS)
const SC_LIGHT = 8, SC_FILMW = ["TUNNEL WHITE"], SC_FADEBARS = [1, 2, 4, 8, 16], SC_PALWL = [...SC_PALW, ...SC_FADEBARS.map((b) => "FADE " + b + (b > 1 ? " BARS" : " BAR"))];
// ZOETROPE (docs/M0-AUDIT.md 170; the engine's SC_ZOE): its LOOP (the engine's SHAPE: AUTO, NEXT, RANDOM, then each loop
// by name, FD_ZOELOOP), its CUT (the engine's ART), its own fourteen of PALETTE; SPEED is one of five rates and EVOLVE
// a number of bars (the engine's fd_zoe_rate and fd_zoe_every). Three of WAVE's values are its own: TRIGGER is HITS,
// CHANNEL is MORPH (bars: fd_zoe_morph), GAIN is PIXEL (fd_zoe_pixel). FOLLOWS has a fifth here, ALL
const SC_ZOE = 9, SC_ZFREE = 3, SC_LOOPW = ["AUTO", "NEXT", "RANDOM", ...ZOE_LOOPS.map((l) => l[0])], SC_CUTW = ["CUT", "DISSOLVE", "BLINDS", "SCATTER", "RANDOM"];
const SC_PALWZ = ["OWN", "AMBER", "MONO", "GOLD", "GREEN", "BONE", "RED", "HEAT", "ICE", "NEON", "NEGATIVE", "HUE SPIN", "MORPH 1 BIT", "MORPH HUE"];
const SC_HITW = ["COLOUR", "LOOP", "BOTH", "CHORD"], SC_MORPHW = ["1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS", "32 BARS"], SC_FOLZ = ["LEVEL", "BASS", "HIGHS", "NOTE", "ALL"], zoePixel = (v) => Math.max(0, Math.min(3, Math.round(v * 3)));
const SC_RATEW = ["1/4X", "1/2X", "1X", "2X", "4X"], zoeRate = (v) => Math.max(0, Math.min(4, Math.round(v * 4))), zoeEvery = (v) => [0, 16, 8, 4, 2, 1][Math.max(0, Math.min(5, Math.round(v * 5)))];
const zoeEveryW = (v) => { const n = zoeEvery(v); return !n ? "OFF" : n + (n > 1 ? " BARS" : " BAR"); };
// FEVER DREAM's SCENE (SCOPE's SHAPE in that kind, docs/M0-AUDIT.md 166; the engine's FD_SCSCENE): AUTO, NEXT, the visualizer's own scenes
const SC_SCENEW = ["AUTO", "NEXT", "THE AWAKENING", "THOUSAND EYES", "THE HUNGER", "A CHOIR OF TEETH", "DREAM PARASITE", "DEATH MASKS", "GEOMETRY IS A LIE", "THE BLACK CATHEDRAL", "THE SUNKEN DREAM", "THE DOOR BEYOND", "NON-EUCLIDEAN", "THE EVENT HORIZON", "THE BLOOM", "SIGNAL POSSESSION", "THE ORACLE", "WITNESS CROWN", "THE DROWNED", "HYPNAGOGIC SERMON", "THE FIVEFOLD GATE", "ORACLE BLOOM", "KALEIDO TRANCE", "NEURAL MELT", "THE WATCHING SWARM", "DIMENSION RIFT", "LIVING LATTICE", "MANDALA OF TEETH", "FIVEFOLD HYPNOSIS", "INFINITE WITNESS", "IMPOSSIBLE FOLD"];
// A SCOPE's picture is of what plays, not of what is being set: while the song runs its values are the ones a step's
// lock, a lane or a modulator has them at this moment, a step chosen for locking or not (166: with one chosen the
// picture stood at that step's values for as long as the song played). The song stopped, they are the ones shown on
// its controls: a chosen step's locks, to see what that step will look like. All but its KIND, which is the engine's
// at every moment: the engine draws the other kinds, and draws the one it has
const scPlayP = (dv, P) => {
  const s = dv >= 4 && dv < 6 ? dv - 4 : dv >= 10 && dv < 12 ? dv - 8 : -1, m = s >= 0 && !showMaster ? insPlay[s] : null;
  if (!m || !m.get(11)) return P;
  return S && S.state && S.state[0] > 0 ? (i) => m.get(i) : (i) => (i === 7 ? m.get(7) : P(i));
};
const SC_BAY = [0, 2, 3, 1];                             // the dithers' order in two by two: one dot, two across, three, all (as DITH's)
const scOpen = (slot) => iblobOf(slot)(0) === 1;
const scFeverDev = (m) => !!m && typeof m.get === "function" && !!m.get(15) && val(m.get(7)) >= 7;     // FEVER DREAM, LIGHTHOUSE and ZOETROPE have a second column of settings: their device is that much wider open
let scImg = null, scHalf = false, scSlow = 0;            // FRACTAL drawn at half size while a whole one takes too long for the frame (10.11)
function scRaster(x, y, w, h, half, cell) {              // a picture of five levels, each dot lit as the screen's dithers have it
  const cw = half ? Math.ceil(w / 2) : w, ch = half ? Math.ceil(h / 2) : h;
  if (!scImg || scImg.width !== w || scImg.height !== h) { scImg = document.createElement("canvas"); scImg.width = w; scImg.height = h; }
  const q = scImg.getContext("2d"), im = q.createImageData(w, h), d = im.data, ink = parseInt(FXC.slice(1), 16), r = ink >> 16, gg = (ink >> 8) & 255, b = ink & 255;
  const lv = new Uint8Array(cw * ch);
  for (let j = 0; j < ch; j++) for (let i = 0; i < cw; i++) lv[j * cw + i] = cell(i, j, cw, ch);
  for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) {
    const L = half ? lv[(j >> 1) * cw + (i >> 1)] : lv[j * cw + i];
    if (L > SC_BAY[((x + i + OX) & 1) + 2 * ((y + j) & 1)]) { const o = (j * w + i) * 4; d[o] = r; d[o + 1] = gg; d[o + 2] = b; d[o + 3] = 255; }
  }
  q.putImageData(im, 0, 0); g.drawImage(scImg, x, y);
}
function scFractal(x, y, w, h, cr, ci) {                 // the Julia set at the engine's constant: inside full, the edge in three dithers (as fx.c)
  const t0 = performance.now();
  scRaster(x, y, w, h, scHalf, (i, j, W2, H2) => {
    const sy = 1.9 / H2;
    let zr = (i + 0.5 - W2 * 0.5) * sy, zi = (j + 0.5 - H2 * 0.5) * sy, n = 0;
    for (; n < 40 && zr * zr + zi * zi < 4; n++) { const nr = zr * zr - zi * zi + cr; zi = 2 * zr * zi + ci; zr = nr; }
    return n >= 40 ? 4 : n >= 16 ? 3 : n >= 9 ? 2 : n >= 6 ? 1 : 0;
  });
  const took = performance.now() - t0;                   // more than half a frame, three times running: half size; well under, whole again
  scSlow = took > 8 ? scSlow + 1 : took < (scHalf ? 2 : 8) ? Math.max(0, scSlow - 1) : scSlow;
  if (!scHalf && scSlow >= 3) { scHalf = true; scSlow = 0; } else if (scHalf && scSlow === 0 && took < 1.5) scHalf = false;
}
function scPlasma(x, y, w, h, tt, cu, cy, shape) {      // four sines summed, the fourth's centre where the engine puts it (as fx.c)
  const asp = w / h, cx = asp * cu, S = Math.sin;
  scRaster(x, y, w, h, false, (i, j) => {
    const px = asp * (i + 0.5) / w, py = (j + 0.5) / h, dd = Math.hypot(px - cx, py - cy);
    const f = shape === 2 ? 2.2 * S(dd * 22 - tt * 2) + 0.9 * S(px * 5 + tt) + 0.9 * S(py * 6 - tt) : S(px * 7 + tt) + S(py * 6 - tt) + S((px + py) * 5 + tt) + S(dd * 12 - tt);
    let u = (f + 4) / 8;
    if (shape === 1) u = u * 3 - Math.floor(u * 3);
    return Math.max(0, Math.min(4, Math.floor(u * 5)));
  });
}
function scLine(x0, y0, x1, y1, X, Y, W2, H2, c) {       // a line kept inside the picture
  const n = Math.max(Math.abs(x1 - x0), Math.abs(y1 - y0), 1);
  if (y0 === y1) { const a = Math.max(X, Math.round(Math.min(x0, x1))), b = Math.min(X + W2 - 1, Math.round(Math.max(x0, x1))), yy = Math.round(y0); if (yy >= Y && yy < Y + H2 && b >= a) rect(a, yy, b - a + 1, 1, c); return; }
  if (x0 === x1) { const a = Math.max(Y, Math.round(Math.min(y0, y1))), b = Math.min(Y + H2 - 1, Math.round(Math.max(y0, y1))), xx = Math.round(x0); if (xx >= X && xx < X + W2 && b >= a) rect(xx, a, 1, b - a + 1, c); return; }
  for (let k = 0; k <= n; k++) { const px = Math.round(x0 + (x1 - x0) * k / n), py = Math.round(y0 + (y1 - y0) * k / n); if (px >= X && px < X + W2 && py >= Y && py < Y + H2) rect(px, py, 1, 1, c); }
}
function scArt(x, y, w, h, v, c) {                       // the five kinds for looks, inside a well's edge
  const X = x + 1, Y = y + 1, W2 = w - 2, H2 = h - 2, kind = v[0], shape = v[4], n = v[7], cxm = X + W2 / 2, cym = Y + H2 / 2;
  if (kind === 2 && n >= 2) scFractal(X, Y, W2, H2, v[8], v[9]);
  else if (kind === 5 && n >= 3) scPlasma(X, Y, W2, H2, v[8], v[9], v[10], shape);
  else if (kind === 3) for (let j = 0; j < n; j++) {     // TUNNEL: the rectangles, SQUARE, ROUND (corners cut) or DIAMOND
    const sz = v[8 + 3 * j], hw = sz * W2 / 2, hh = sz * H2 / 2, cx = cxm + v[9 + 3 * j] * W2 / 2, cy = cym + v[10 + 3 * j] * H2 / 2, L = (a, b, e, f) => scLine(a, b, e, f, X, Y, W2, H2, c);
    if (hw < 1) continue;
    if (shape === 2) { L(cx - hw, cy, cx, cy - hh); L(cx, cy - hh, cx + hw, cy); L(cx + hw, cy, cx, cy + hh); L(cx, cy + hh, cx - hw, cy); continue; }
    const k = shape === 1 ? hh * 0.4 : 0;
    L(cx - hw + k, cy - hh, cx + hw - k, cy - hh); L(cx - hw + k, cy + hh, cx + hw - k, cy + hh); L(cx - hw, cy - hh + k, cx - hw, cy + hh - k); L(cx + hw, cy - hh + k, cx + hw, cy + hh - k);
    if (k) { L(cx - hw, cy - hh + k, cx - hw + k, cy - hh); L(cx + hw - k, cy - hh, cx + hw, cy - hh + k); L(cx - hw, cy + hh - k, cx - hw + k, cy + hh); L(cx + hw - k, cy + hh, cx + hw, cy + hh - k); }
  } else if (kind === 4) for (let j = 0; j < n; j++) {   // STARFIELD: white stars
    const px = Math.round(cxm + v[8 + 3 * j] * W2 / 2), py = Math.round(cym + v[9 + 3 * j] * H2 / 2), z = v[10 + 3 * j];
    if (px >= X && px + z <= X + W2 && py >= Y && py + z <= Y + H2) rect(px, py, z, z, INK);
  } else if (kind === 6) {                               // BARS: blocks 3 high with a gap of 2, each bar's top two blocks white; SOLID; MIRROR from the middle
    const bw = Math.floor((W2 - 4) / 24), x0 = X + Math.floor((W2 - bw * 24) / 2) + 1, full = shape === 2 ? Math.floor(H2 / 2) - 2 : H2 - 4;
    for (let j = 0; j < n; j++) {
      const hgt = Math.round(Math.max(0, Math.min(1, v[8 + j])) * full), bx = x0 + j * bw, ww = bw - 3;
      if (shape === 1) { if (hgt > 0) { rect(bx, Y + H2 - 2 - hgt, ww, hgt, c); rect(bx, Y + H2 - 2 - hgt, ww, Math.min(hgt, 8), INK); } continue; }
      const nb = Math.floor(hgt / 5);
      for (let k = 0; k < nb; k++) {
        const col = k >= nb - 2 ? INK : c;
        if (shape === 2) { rect(bx, Math.round(cym) - 1 - 5 * k - 3, ww, 3, col); rect(bx, Math.round(cym) + 1 + 5 * k, ww, 3, col); }
        else rect(bx, Y + H2 - 2 - 5 * k - 3, ww, 3, col);
      }
    }
  }
}
// SCOPE's picture at any size: WAVE and XY as the engine gives them, the trigger's LEVEL dragged at its left edge;
// the other kinds by scArt
// FEVER DREAM (the owner's visualizer, docs/M0-AUDIT.md 165): his file itself draws it (js/fever.js), at the size it is
// shown: its own shape, 256 by 136, as large as fits the well, made no more than 512 across and shown at a whole
// multiple. What moves it comes from the engine's tap (core/fx.c, x_scope_art): the sound in three bands and the wave
// itself, or the track's notes, as FOLLOWS says; its place in the song, so its scenes change on the bar
function feverWell(x, y, w, h, dv, P, c) {
  well(x, y, w, h, c);
  const v = fxWatch(dv, 1), ok = v && v[0] === SC_FEVER && v.length >= 276, X = x + 1, Y = y + 1, W2 = w - 2, H2 = h - 2;
  const fit = Math.min(W2, Math.floor(H2 * 256 / 136)), k = Math.max(1, Math.ceil(fit / 512)), rw = Math.floor(fit / k), rh = Math.min(Math.floor(H2 / k), Math.round(rw * 136 / 256));
  const dw = rw * k, dh = rh * k, px = X + ((W2 - dw) >> 1), py = Y + ((H2 - dh) >> 1), fol = val(P(10)), notes = fol === 3;
  const cvs = feverFrame(sel.t + ":" + dv, rw, rh, { sens: Math.max(25, Math.min(250, Math.round(P(9).v * 171))), chaos: Math.round(P(12).v * 100), speed: Math.min(200, Math.round(P(8).v * 250)), evolve: Math.round(P(13).v * 200),
    style: FEVER_ARTS[val(P(14))] || FEVER_ARTS[0], palette: FEVER_PALS[val(P(15))] || FEVER_PALS[0], frozen: val(P(6)) === 1, bpm: ok && v[17] > 20 ? v[17] : 120, beats: ok ? v[16] : -1,
    bass: ok && fol < 2 ? v[9] : 0, mid: ok && fol === 0 ? v[10] : 0, high: ok && (fol === 0 || fol === 2) ? v[11] : 0, wave: ok && !notes ? v.subarray(20, 276) : null,
    notes, count: ok ? v[12] : 0, pitch: ok ? v[13] : 60, vel: ok ? v[14] : 0, held: ok ? v[15] > 0 : false, scene: Math.min(SC_SCENEW.length - 1, val(P(11))), next: ok ? v[18] : -1 });
  const scn = val(P(11)), nowIn = feverScene().toUpperCase();
  const st = feverState();
  if (cvs) g.drawImage(cvs, px, py, dw, dh);
  else { const wd = st.state === "failed" ? "FEVER DREAM DID NOT LOAD" : "LOADING FEVER DREAM"; text(x + ((w - tw(wd)) >> 1), y + (h >> 1) - 3, wd, st.state === "failed" ? INK : c); if (st.why) text(x + ((w - tw(st.why)) >> 1), y + (h >> 1) + 8, st.why, DIM); }
  hit(x, y, w, h, { tip: "FEVER DREAM, drawn " + SC_ARTW[val(P(14))] + " in " + SC_PALW[val(P(15))] + (st.state === "failed" ? ": it did not load" + (st.why ? " (" + st.why.toLowerCase() + ")" : "") : cvs && !feverReady() ? ": its paintings are still loading" : !cvs ? ": loading" : "")
    + (nowIn ? "\n- Now in " + nowIn : "") + (scn >= 2 ? "\n- SCENE " + SC_SCENEW[scn] + ": it stays there" : "\n- It wanders by itself: a new scene every eight bars") + "\n- A step's lock on any of its values plays here: SCENE NEXT on a step sends it elsewhere there\n- What it hears, " + (notes ? "the track's notes" : fol === 1 ? "the bass" : fol === 2 ? "the highs" : "the sound") + ", moves it by REACT " + P(9).text + "\n- MADNESS " + P(12).text + ", EVOLVE " + P(13).text + ", SPEED " + P(8).text + (val(P(6)) ? "\n- FROZEN" : "") });
}
// LIGHTHOUSE (docs/M0-AUDIT.md 169): the owner's film, travelled and lit (js/lighthouse.js), made at the size it is
// shown and dithered there. What moves it comes from the engine's tap, as FEVER DREAM's does
function lightWell(x, y, w, h, dv, P, c) {
  well(x, y, w, h, c);
  const v = fxWatch(dv, 1), ok = v && v[0] === SC_LIGHT && v.length >= 20, X = x + 1, Y = y + 1, W2 = w - 2, H2 = h - 2;
  // It fills the room it is given, in the device and in the large view, the owner's word ("the image should fill up
  // the space, it's fine if it gets cropped a bit"; "the image doesn't fill in the device"): made at that size, a dot of
  // it a dot of the page, the film's middle kept (past some 400 000 dots, a whole multiple, to stay quick)
  const k = Math.max(1, Math.ceil(Math.sqrt(W2 * H2 / 400000))), rw = Math.floor(W2 / k), rh = Math.floor(H2 / k);
  const dw = rw * k, dh = rh * k, px = X + ((W2 - dw) >> 1), py = Y + ((H2 - dh) >> 1), fol = val(P(10)), lt = Math.min(2, val(P(11))), pal = Math.min(SC_PALWL.length - 1, val(P(15))), fm = Math.min(SC_FILMW.length - 1, val(P(14)));
  const cvs = lightFrame(sel.t + ":" + dv, rw, rh, { film: fm, speed: P(8).v, react: P(9).v, mad: P(12).v, evolve: P(13).v * 2, light: lt, pal: Math.min(pal, 6), fadeBars: pal >= 6 ? SC_FADEBARS[pal - 6] : 0, bpm: ok ? v[17] : 120, frozen: val(P(6)) === 1, follows: fol,
    level: ok ? v[8] : 0, bass: ok ? v[9] : 0, high: ok ? v[11] : 0, count: ok ? v[12] : 0, vel: ok ? v[14] : 0, held: ok ? v[15] > 0 : false, beats: ok ? v[16] : -1 });
  const st = lightState();
  if (cvs) g.drawImage(cvs, px, py, dw, dh);
  else { const wd = st.state === "failed" ? "LIGHTHOUSE DID NOT LOAD" : "LOADING LIGHTHOUSE"; text(x + ((w - tw(wd)) >> 1), y + (h >> 1) - 3, wd, st.state === "failed" ? INK : c); if (st.why) text(x + ((w - tw(st.why)) >> 1), y + (h >> 1) + 8, st.why, DIM); }
  hit(x, y, w, h, { tip: "LIGHTHOUSE, the film " + SC_FILMW[fm] + " in " + SC_PALWL[pal] + (st.state === "failed" ? ": it did not load" + (st.why ? " (" + st.why.toLowerCase() + ")" : "") : !cvs ? ": its film is loading" : "")
    + "\n- A journey down a tunnel of pictures, in two tones: it goes forward by itself at SPEED " + P(8).text
    + "\n- What it hears, " + (fol === 3 ? "the track's notes" : fol === 1 ? "the bass" : fol === 2 ? "the highs" : "the sound") + ", pushes it on by REACT " + P(9).text + "; a hit sends it forward in a rush"
    + "\n- LIGHT " + SC_SHAPE[SC_LIGHT][lt] + ": " + (lt === 0 ? "two beams turn about the middle, once every two bars" : lt === 1 ? "each hit sends a ring of light out from the middle" : "dark, and each hit is lightning")
    + "\n- MADNESS " + P(12).text + " bends it; PALETTE glides from one pair of tones to the next, EVOLVE " + P(13).text + (pal >= 6 ? "; FADE goes through them all by itself, from each pair to the next in " + (SC_FADEBARS[pal - 6] > 1 ? SC_FADEBARS[pal - 6] + " bars" : "a bar") : "")
    + "\n- A step's lock on any of its values plays here" + (val(P(6)) ? "\n- FREEZE holds it" : "") });
}
// ZOETROPE (docs/M0-AUDIT.md 170): the owner's loops, one playing at a time (js/zoetrope.js), made at the size it is
// shown and patterned there; it fills the room it is given, as LIGHTHOUSE does. What moves it comes from the engine's tap
function zoeWell(x, y, w, h, dv, P, c) {
  well(x, y, w, h, c);
  const v = fxWatch(dv, 1), ok = v && v[0] === SC_ZOE && v.length >= 20, X = x + 1, Y = y + 1, W2 = w - 2, H2 = h - 2;
  const fol = Math.min(4, val(P(10))), lp = Math.min(SC_LOOPW.length - 1, val(P(11))), pal = Math.min(SC_PALWZ.length - 1, val(P(15))), cut = Math.min(SC_CUTW.length - 1, val(P(14)));
  const rate = zoeRate(P(8).v), every = zoeEvery(P(13).v), sync = val(P(1)) === 1, hw = Math.min(3, val(P(4))), morph = 1 << Math.min(5, val(P(3))), pix = 1 << zoePixel(P(2).v);
  const cvs = zoeFrame(sel.t + ":" + dv, { loop: lp, cut, pal, rate, every, sync, hits: hw, morph, pixel: pix, react: P(9).v, mad: P(12).v, bpm: ok ? v[17] : 120, frozen: val(P(6)) === 1, follows: fol,
    level: ok ? v[8] : 0, bass: ok ? v[9] : 0, high: ok ? v[11] : 0, count: ok ? v[12] : 0, vel: ok ? v[14] : 0, held: ok ? v[15] > 0 : false, beats: ok ? v[16] : -1, next: ok ? v[18] : 0 });
  const st = zoeState(), zl = zoeLook();
  if (cvs) {
    // Its pixels are whole dots, hard-edged, the owner's word ("the video should use a nearest neighbor algo to keep it
    // looking chunky pixeling"): each the fewest dots across that still fills the room, the picture's middle kept
    // and what is over at the edges left out. In the device at PIXEL 1 a pixel of the loop is one dot
    const cell = pix * Math.max(1, Math.ceil(Math.max(W2 / (cvs.width * pix), H2 / (cvs.height * pix)) - 1e-6)), ox = Math.floor((cvs.width * cell - W2) / 2), oy = Math.floor((cvs.height * cell - H2) / 2);
    g.imageSmoothingEnabled = false; g.drawImage(cvs, ox / cell, oy / cell, W2 / cell, H2 / cell, X, Y, W2, H2);
  } else { const wd = st.state === "failed" ? "ZOETROPE DID NOT LOAD" : "LOADING ZOETROPE"; text(x + ((w - tw(wd)) >> 1), y + (h >> 1) - 3, wd, st.state === "failed" ? INK : c); if (st.why) text(x + ((w - tw(st.why)) >> 1), y + (h >> 1) + 8, st.why, DIM); }
  const heard = fol === 3 ? "the track's notes" : fol === 1 ? "the bass" : fol === 2 ? "the highs" : fol === 4 ? "the track's notes, the bass and the highs" : "the sound";
  hit(x, y, w, h, { tip: "ZOETROPE" + (zl && cvs ? ", the loop " + zl.name : "") + " in " + SC_PALWZ[pal] + (st.state === "failed" ? ": it did not load" + (st.why ? " (" + st.why.toLowerCase() + ")" : "") : !cvs ? ": its loops are loading" : "")
    + "\n- " + ZOE_LOOPS.length + " short loops, one playing at a time at SPEED " + SC_RATEW[rate] + (sync ? ", its bars the song's (SYNC)" : "") + ", PIXEL " + pix + "X"
    + "\n- LOOP " + SC_LOOPW[lp] + ": " + (lp >= SC_ZFREE ? "this one stays" : (lp === 2 ? "each time it comes round another plays, by chance" : "it plays round and round") + (every ? "; another by itself every " + (every > 1 ? every + " bars" : "bar") + " (EVOLVE)" : ""))
    + "\n- HITS " + SC_HITW[hw] + ": " + (hw === 3 ? "one note of the track's changes the colour, two or more together the loop" : "a hit of what it hears, " + heard + ", changes " + (hw === 0 ? "the colour" : hw === 1 ? "the loop for another, by chance" : "the loop and the colour")) + ", by REACT " + P(9).text
    + "\n- CUT " + SC_CUTW[cut] + " is how one gives way to the next" + (cut === 4 ? ": one of the four, by chance" : "") + "; NEXT goes to the one after"
    + "\n- MADNESS " + P(12).text + ": a hit pulls it nearer, tears it and pulls its colours apart; turned up, a hit may run it backward"
    + "\n- PALETTE " + SC_PALWZ[pal] + (pal === 0 ? ": its own colours" : pal <= 6 ? ": two tones" : pal <= 9 ? ": a run of colours, dark to light" : pal === 10 ? "" : pal === 11 ? ": its colours turn round the wheel, once in " + morph * 2 + " bars" : pal === 12 ? ": through the six pairs of tones, " + SC_MORPHW[Math.min(5, val(P(3)))].toLowerCase() + " each (MORPH)" : ": through OWN, HEAT, ICE and NEON, " + SC_MORPHW[Math.min(5, val(P(3)))].toLowerCase() + " each (MORPH)")
    + "\n- A step's lock on any of its values plays here" + (val(P(6)) ? "\n- FREEZE holds it" : "") });
}
function scopeWell(x, y, w, h, dv, P, c) {
  const kind = val(P(7));
  if (kind === SC_ZOE && P(15)) return zoeWell(x, y, w, h, dv, P, c);
  if (kind === SC_FEVER && P(15)) return feverWell(x, y, w, h, dv, P, c);
  if (kind === SC_LIGHT && P(15)) return lightWell(x, y, w, h, dv, P, c);
  if (kind >= 2) {
    well(x, y, w, h, c);
    const v = fxWatch(dv, 1), fol = SCOPE_FOL[val(P(10))] || "";
    if (v && v[0] === kind) scArt(x, y, w, h, v, c);
    hit(x, y, w, h, { tip: SC_KINDS[kind] + (SC_SHAPE[kind] ? ", " + SC_SHAPE[kind][Math.min(2, val(P(11)))] : "") + ": for looks, moving at SPEED " + P(8).text + "; what it hears, " + fol + ", moves it by REACT " + P(9).text + (val(P(6)) ? ". FROZEN" : "") });
    return;
  }
  const v = fxWatch(dv);
  well(x, y, w, h, c);
  const mode = v ? v[0] : 0, two = mode === 1;
  if (mode !== 2) for (let k = 1; k < 8; k++) rect(x + Math.round(k * w / 8), y + 1, 1, h - 2, OFF);      // (time's grid: none for XY)
  const mids = two ? [y + Math.round(h / 4), y + Math.round(3 * h / 4)] : [y + (h >> 1)], half = two ? h / 4 - 2 : h / 2 - 2;
  if (mode !== 2) mids.forEach((my) => rect(x + 1, my, w - 2, 1, GREY));
  if (v && mode === 2) {                                 // XY: left against right, turned so a mono sound is a line straight up
    const n = (v.length - 4) >> 1, sq = Math.min(w, h) / 2 - 2, cx = x + (w >> 1), cy = y + (h >> 1);
    rect(cx, y + 3, 1, h - 6, OFF);
    for (let i = 0; i < n; i++) { const a = v[4 + i], b = v[4 + n + i]; rect(Math.round(cx + Math.max(-1, Math.min(1, (b - a) * 0.7071)) * sq), Math.round(cy - Math.max(-1, Math.min(1, (a + b) * 0.7071)) * sq), 1, 1, c); }
  } else if (v) {
    const N = 256;
    for (let ch = 0; ch < (two ? 2 : 1); ch++) {
      const lo = 4 + ch * 2 * N, my = mids[ch];
      let prev = null;
      for (let i = 0; i < w - 2; i++) {
        const j = Math.min(N - 1, Math.floor(i * N / (w - 2))), Y = (q) => Math.round(my - Math.max(-1, Math.min(1, q)) * half);
        let a = Y(v[lo + N + j]), b = Y(v[lo + j]);
        if (prev !== null) { a = Math.min(a, prev); b = Math.max(b, prev); }
        rect(x + 1 + i, a, 1, Math.max(1, b - a + 1), c);
        prev = Math.round((a + b) / 2);
      }
    }
  }
  const trig = val(P(4)), tick = (trig === 1 || trig === 2) && !two && mode !== 2;
  const tt = val(P(1)) ? qtDiv(P(0).v) : P(0).text;      // (TIME with SYNC: a part of a beat, 10.12)
  text(x + 4, y + 3, tt, DIM);
  if (v) { const pk = v[1] <= -119 ? "-INF DB" : v[1].toFixed(1) + " DB"; text(x + w - 4 - tw(pk), y + 3, pk, INK); }
  hit(x + 8, y, w - 8, h, { tip: (mode === 2 ? "Left against right: a mono sound is a line straight up" : "The wave, " + tt + " across") + (v ? ", its peak " + (v[1] <= -119 ? "nothing" : v[1].toFixed(1) + " dB") + ", its level " + (v[2] <= -119 ? "nothing" : v[2].toFixed(1) + " dB") : "") });
  if (tick) {                                            // the trigger's level: a tick at the left edge, dragged up and down
    const lv = P(5).v <= 0.001 ? 0 : Math.pow(10, (-60 + P(5).v * 60) / 20), gn = Math.pow(64, P(2).v), ty = Math.round(mids[0] - Math.max(-1, Math.min(1, lv * gn)) * half);
    const over = hit(x, y, 8, h, { tip: "The trigger's LEVEL, " + P(5).text + ": drag the tick up and down", start: () => P(5).v, drag: (d, v0) => setPar(dv, P(5), Math.max(0, Math.min(1, v0 - d.dy / h))) });
    rect(x, ty - (over ? 1 : 0), over ? 5 : 3, over ? 3 : 1, over ? c : INK);
  }
}
const SCOPE_FOL = ["LEVEL", "BASS", "HIGHS", "NOTE"];
// OPTIONS: three sliders, each with its knob somewhere else, and an arrow at its foot: the column in or out. (It was
// the word written downward; the owner: "The options label should be an icon which would look more nice".)
function scopeTab(x, y, h, slot, open, c) {
  const over = hit(x, y, 9, h, { tip: open ? "OPTIONS: click to fold the settings away; there is only the picture" : "OPTIONS: click to open the settings beside the picture", click: () => { iblobSet(slot, 0, open ? 0 : 1); say(open ? "OPTIONS FOLDED." : "OPTIONS OPEN."); } });
  [[1], [4], [2]].forEach(([k], i) => { const yy = y + 7 + i * 5; rect(x + 1, yy, 7, 1, over ? INK : c); fillr(x + 1 + k, yy - 1, 2, 3, over ? INK : c); });
  const ay = y + h - 8;                                  // the arrow: < folded (it opens out), > open
  for (let i = 0; i < 3; i++) rect(open ? x + 6 - i : x + 2 + i, ay - i, 1, 1 + 2 * i, over ? INK : c);
}
function scDim(x, y, w, word, tip) { hit(x, y, w, 10, { tip }); fillr(x, y, w, 10, OFF); text(x + 3, y + 2, fitw(word, w - 12), GREY); }
// what SPEED, REACT and SHAPE are called in each kind of picture that gives them a meaning of their own (core/devices.c fd_sc_label)
const SC_NAMES = { 2: ["DRIFT", "WARP", "SET"], 3: ["FLIGHT", "PUSH", "FORM"], 4: ["FLIGHT", "BOOST", "DIRECTION"], 5: ["FLOW", "SWIRL", "PATTERN"], 6: ["FALL", "HEIGHT", "STYLE"] };
function scopeCol(x, y, dv, P, c) {                      // the column, top to bottom: KIND, two knobs, two lists, two keys
  const kind = val(P(7)), art = kind >= 2, xy = kind === 1;
  text(x + 2, y + 2, "KIND", DIM); fxList(dv, P(7), x + 2, y + 11, kind === SC_ZOE && P(15) ? 222 : kind >= SC_FEVER && P(15) ? 158 : 72, c, "KIND", SC_KINDS);     // (FEVER DREAM and LIGHTHOUSE have two columns, ZOETROPE three: the name has the room of them all)
  if (kind === SC_ZOE && P(15)) {
    // ZOETROPE's own (docs/M0-AUDIT.md 170): five knobs, then three columns: what is heard and what a hit does; the
    // loops; the colours. SPEED is one of five rates, EVOLVE a number of bars, PIXEL one of four sizes; FOLLOWS has a fifth, ALL
    knobCell(dv, { ...P(8), text: SC_RATEW[zoeRate(P(8).v)] }, x, y + 25, "RATE", 42); knobCell(dv, P(9), x + 42, y + 25, "REACT", 42);
    knobCell(dv, P(12), x + 84, y + 25, "MADNESS", 50); knobCell(dv, { ...P(13), text: zoeEveryW(P(13).v) }, x + 134, y + 25, "EVOLVE", 46);
    knobCell(dv, { ...P(2), text: (1 << zoePixel(P(2).v)) + "X" }, x + 180, y + 25, "PIXEL", 44, "", 13, "PIXEL");
    text(x + 2, y + 62, "FOLLOWS", DIM); fxList(dv, P(10), x + 2, y + 71, 58, c, "FOLLOWS", SC_FOLZ);
    text(x + 2, y + 85, "HITS", DIM); fxList(dv, P(4), x + 2, y + 94, 58, c, "HITS", SC_HITW);
    text(x + 64, y + 62, "LOOP", DIM); fxList(dv, P(11), x + 64, y + 71, 76, c, "LOOP", SC_LOOPW);
    text(x + 64, y + 85, "CUT", DIM); fxList(dv, P(14), x + 64, y + 94, 76, c, "CUT", SC_CUTW);
    text(x + 144, y + 62, "PALETTE", DIM); fxList(dv, P(15), x + 144, y + 71, 80, c, "PALETTE", SC_PALWZ);
    text(x + 144, y + 85, "MORPH", DIM); fxList(dv, P(3), x + 144, y + 94, 80, c, "MORPH", SC_MORPHW);
    fxKey(dv, P(6), x + 2, y + 110, 44, "FREEZE"); fxKey(dv, P(1), x + 48, y + 110, 36, "SYNC");
    button(x + 88, y + 110, 52, 10, "NEXT", false, { tip: "NEXT: goes to the loop after this one now. With a step chosen it is locked there instead: the loop changes each time that step plays" + helpOf(P(11)),
      click: () => { setInt(dv, P(11), 1); say(lockStep >= 0 ? "LOOP NEXT, LOCKED ON " + lockWords() + "." : "NEXT LOOP."); }, menu: pmenu(dv, P(11)) }, c);
    { // the colours as they are now, under PALETTE and MORPH: its two tones, or nine colours from dark to light as the picture has them
      const sw = zoeSwatch(), sx = x + 144, sy = y + 110, hex = (q) => "#" + q.map((n) => Math.round(n).toString(16).padStart(2, "0")).join("");
      hit(sx, sy, 80, 10, { tip: "The colours now: what PALETTE makes of the picture" + (sw && sw.length === 2 ? ", two tones" : sw ? ", dark to light through the wheel" : "") });
      fillr(sx, sy, 80, 10, OFF);
      if (sw && sw.length === 2) { rect(sx + 1, sy + 1, 39, 8, hex(sw[0])); rect(sx + 40, sy + 1, 39, 8, hex(sw[1])); }
      else if (sw) sw.forEach((q, i) => rect(sx + 4 + i * 8, sy + 1, 8, 8, hex(q)));
    }
    return;
  }
  if (art) {
    const nm = SC_NAMES[kind] || ["SPEED", "REACT", "SHAPE"];      // (a knob's name follows the kind: docs/mockups/fx/NOTES.md, SCOPE)
    knobCell(dv, P(8), x, y + 25, nm[0], 38); knobCell(dv, P(9), x + 38, y + 25, nm[1], 38);
    text(x + 2, y + 62, "FOLLOWS", DIM); fxList(dv, P(10), x + 2, y + 71, 72, c, "FOLLOWS", SCOPE_FOL);
    if (kind === SC_LIGHT && P(15)) {                      // LIGHTHOUSE's own (docs/M0-AUDIT.md 169): LIGHT (the engine's SHAPE), FILM (its ART); PALETTE has its FADEs
      text(x + 2, y + 85, "LIGHT", DIM); fxList(dv, { ...P(11), v: Math.min(P(11).v, 2 / 30) }, x + 2, y + 94, 72, c, "LIGHT", SC_SHAPE[SC_LIGHT]);
      knobCell(dv, P(12), x + 78, y + 25, "MADNESS", 46); knobCell(dv, P(13), x + 124, y + 25, "EVOLVE", 38);
      text(x + 76, y + 62, "PALETTE", DIM); fxList(dv, P(15), x + 76, y + 71, 84, c, "PALETTE", SC_PALWL);
      text(x + 76, y + 85, "FILM", DIM); fxList(dv, { ...P(14), v: Math.min(P(14).v, (SC_FILMW.length - 1) / 3) }, x + 76, y + 94, 84, c, "FILM", SC_FILMW);     // (the wider of the two: a film's name is a clip's)
      fxKey(dv, P(6), x + 2, y + 110, 72, "FREEZE");     // (no SYNC: its beams keep the song's time by themselves)
      return;
    }
    if (kind === SC_FEVER && P(15)) {                      // FEVER DREAM's own (docs/M0-AUDIT.md 165): ART where SHAPE is, and a second column
      text(x + 2, y + 85, "ART", DIM); fxList(dv, P(14), x + 2, y + 94, 72, c, "ART", SC_ARTW);
      knobCell(dv, P(12), x + 78, y + 25, "MADNESS", 46); knobCell(dv, P(13), x + 124, y + 25, "EVOLVE", 38);
      text(x + 82, y + 62, "PALETTE", DIM); fxList(dv, P(15), x + 82, y + 71, 78, c, "PALETTE", SC_PALW);
      text(x + 82, y + 85, "SCENE", DIM); fxList(dv, P(11), x + 82, y + 94, 78, c, "SCENE", SC_SCENEW);       // (SHAPE's place in the engine: 166)
      fxKey(dv, P(6), x + 2, y + 110, 72, "FREEZE");     // (no SYNC: it keeps the song's time by itself)
      button(x + 82, y + 110, 78, 10, "NEXT", false, { tip: "NEXT: sends the dream to another scene now. With a step chosen it is locked there instead: the dream changes scene each time that step plays" + helpOf(P(11)),
        click: () => { setInt(dv, P(11), 1); say(lockStep >= 0 ? "SCENE NEXT, LOCKED ON " + lockWords() + "." : "NEXT SCENE."); }, menu: pmenu(dv, P(11)) }, c);
      return;
    }
    text(x + 2, y + 85, nm[2], DIM); fxList(dv, { ...P(11), v: Math.min(P(11).v, 2 / 30) }, x + 2, y + 94, 72, c, nm[2], SC_SHAPE[kind]);     // (three in every kind but FEVER DREAM)
  } else {
    knobCell(dv, val(P(1)) ? { ...P(0), text: qtDiv(P(0).v) } : P(0), x, y + 25, "TIME", 38); knobCell(dv, P(2), x + 38, y + 25, "GAIN", 38);      // (TIME with SYNC: a part of a beat, 10.12)
    text(x + 2, y + 62, "CHANNEL", xy ? GREY : DIM); text(x + 2, y + 85, "TRIGGER", xy ? GREY : DIM);
    if (xy) { scDim(x + 2, y + 71, 72, P(3).text, "XY has no CHANNEL: it draws left against right"); scDim(x + 2, y + 94, 72, P(4).text, "XY has no TRIGGER: it draws the newest frames"); }
    else { fxList(dv, P(3), x + 2, y + 71, 72, c, "CHANNEL"); fxList(dv, P(4), x + 2, y + 94, 72, c, "TRIGGER"); }
  }
  fxKey(dv, P(6), x + 2, y + 110, 35, "FREEZE"); fxKey(dv, P(1), x + 39, y + 110, 35, "SYNC");
}
function drawScopeFx(x, y, dv, m) {                      // 10.11: the picture fills the device; OPTIONS folds the column in and out
  const P = (i) => m.get(i), c = FXC, slot = ibSlot(dv);
  if (!P(11)) return;
  const open = scOpen(slot);
  scopeWell(x, y, 300, 124, dv, scPlayP(dv, P), c);     // (the body starts 4 in from the frame: 4 + 300 + the tab's 9 is the 315 folded)
  scopeTab(x + 300, y, 124, slot, open, c);
  if (P(16) && val(P(7)) < 2) fxKey(dv, P(16), x + 3, y + 110, 40, "1 SHOT", ACC.top, 11);      // (scope-after.png: catch one sweep and hold it)
  if (open) scopeCol(x + 311, y, dv, P, c);
}
// SPECTRUM's graph (core/fx.c x_spectrum_view): the spectrum filled in the accent, the held peak a thin grey line,
// the pointer's frequency, note and level at the top beside its line
const fxHz = (f) => f >= 1000 ? (f >= 10000 ? Math.round(f / 1000) : (f / 1000).toFixed(1)) + " KHZ" : Math.round(f) + " HZ";
function specGraph(x, y, w, h, dv, P, v, c) {
  well(x, y, w, h, c);
  const scale = val(P(6)), fx = (f) => scale === 0 ? f / 20000 : Math.log(Math.max(20, f) / 20) / Math.log(1000), fAt = (u) => scale === 0 ? u * 20000 : 20 * Math.pow(1000, u);
  const lines = [[100, "100"], [1000, "1K"], [10000, "10K"]].map(([f, l]) => [x + 1 + Math.round(fx(f) * (w - 2)), l]);
  lines.forEach(([lx]) => rect(lx, y + 1, 1, h - 2, OFF));
  const labels = () => lines.forEach(([lx, l]) => text(lx + 2, y + h - 9, l, DIM));      // (over the spectrum: drawn last)
  if (!v || !v[0]) return labels();
  const n = v[0], top = v[1], bot = v[2], span = Math.max(1, top - bot), Y = (d) => Math.round(y + 1 + (1 - Math.max(0, Math.min(1, (d - bot) / span))) * (h - 3));
  const bars = val(P(4)) === 1, held = val(P(5)) === 1;
  let prev = null;
  for (let i = 0; i < w - 2; i++) {
    const j = Math.min(n - 1, Math.round(i / (w - 3) * (n - 1)));
    const yy = Y(v[6 + n + (bars ? Math.round(Math.floor(i / 4) * 4 / (w - 3) * (n - 1)) : j)]);
    if (bars && i % 4 === 3) { prev = null; continue; }
    rect(x + 1 + i, yy, 1, y + h - 1 - yy, fade(c, 0.35));
    const a = prev === null || bars ? yy : Math.min(yy, prev), b = prev === null || bars ? yy : Math.max(yy, prev);
    rect(x + 1 + i, a, 1, b - a + 1, c);
    prev = yy;
    if (held) rect(x + 1 + i, Y(v[6 + 2 * n + j]), 1, 1, GREY);
  }
  if (v[5] > 0.5) {                                    // COMPARE (spectrum-after.png): the second trace, the right side, a line over the first
    let pv = null;
    for (let i = 0; i < w - 2; i++) { const j = Math.min(n - 1, Math.round(i / (w - 3) * (n - 1))), yy = Y(v[6 + 3 * n + j]), a = pv === null ? yy : Math.min(yy, pv), b = pv === null ? yy : Math.max(yy, pv); rect(x + 1 + i, a, 1, b - a + 1, INK); pv = yy; }
    text(x + 8, y + 4, "L", c); text(x + 16, y + 4, "R", INK);
  }
  labels();
  const over = hit(x, y, w, h, { tip: "The frequencies. The pointer gives the frequency, the note and the level under it" });
  if (over) {
    const px = mouse.x - OX, u = Math.max(0, Math.min(1, (px - x - 1) / (w - 2))), f = fAt(u), j = Math.min(n - 1, Math.round(u * (n - 1)));
    const midi = 69 + 12 * Math.log2(Math.max(1, f) / 440), nn = Math.round(midi), ct = Math.round((midi - nn) * 100), d = v[6 + n + j];
    const words = fxHz(f) + "  " + noteName(Math.max(0, Math.min(127, nn))) + " " + (ct >= 0 ? "+" : "") + ct + " CT  " + Math.round(d) + " DB";
    rect(px, y + 1, 1, h - 2, INK);
    const tx = px + 4 + tw(words) < x + w - 2 ? px + 4 : px - 4 - tw(words);
    text(tx, y + 4, words, INK);
  }
}
function specSide(x, y, dv, P, c) {                      // SPECTRUM's controls down the left (picture 25)
  [[0, "BLOCK", 5], [1, "CHANNEL", 26], [6, "SCALE", 47], [10, "SLOPE", 68]].forEach(([id, l, yy]) => { text(x + 1, y + yy, l, DIM); fxList(dv, P(id), x + 1, y + yy + 7, 60, c, l); });
  text(x + 1, y + 89, "RANGE", DIM); fxList(dv, P(7), x + 1, y + 96, 60, c, "RANGE");      // (10.9: AUTO, 48, 72, 96 or 120 dB)
  fxKey(dv, P(5), x + 1, y + 110, 29, "MAX", c, 11); fxKey(dv, P(11), x + 32, y + 110, 29, "FRZ", c, 11);
  text(x + 67, y + 5, "GRAPH", DIM);
  ["LINE", "BARS"].forEach((wd, i) => button(x + 67 + i * 31, y + 12, 29, 10, wd, val(P(4)) === i, { tip: "GRAPH " + wd, click: () => { setInt(dv, P(4), i); say("GRAPH " + wd + "."); }, menu: pmenu(dv, P(4)) }, c));
  knobCell(dv, P(2), x + 75, y + 31, "REFRESH", 44); knobCell(dv, P(3), x + 75, y + 73, "AVERAGE", 44);
  if (P(12)) { text(x + 76, y + 111, "COMPARE", DIM); fxList(dv, P(12), x + 76, y + 120, 50, c, "COMPARE", fxWords(P(12))); }      // (spectrum-after.png: a second trace)
}
function drawSpectrumFx(x, y, dv, m) {                   // 10.2
  const P = (i) => m.get(i), c = FXC;
  if (!P(11)) return;
  specSide(x, y, dv, P, c);
  specGraph(x + 134, y + 3, 261, 119, dv, P, fxWatch(dv, 256), c);
}
// EQ 8 (10.5, picture 25): the graph is the device. Each band that is on is a numbered square on the curve: dragged for
// frequency and gain, the wheel (or Shift and drag) for Q, double-clicked to reset it, right-clicked for its type; a
// double click on the empty graph makes one of a band that is off. Its bands' numbers are in its block (core.h E8_*):
// the first set's FREQ and GAIN are its values, the sixteen a macro can reach
const E8 = { ON: 0, TYPE: 1, FREQ: 2, GAIN: 3, Q: 4, B: (b, f) => b * 5 + f, MODE: 80, EDIT: 81, SCALE: 82, OUT: 83, ADQ: 84, OS: 85, SPEC: 86, BAND: 87 };
const E8_TYPES = ["LOW CUT 12", "LOW CUT 24", "LOW CUT 48", "LOW SHELF", "BELL", "NOTCH", "HIGH SHELF", "HIGH CUT 12", "HIGH CUT 24", "HIGH CUT 48"], E8_RANGE = 18;      // (as core/fx.c FD_E8_TYPE: the 24 dB cuts between 12 and 48)
// slot: a track's effect's place (0 to 3), or 1000 + a strip place's device number, so EQ 8's bands and SCOPE's options on a
// return or the master read and write that place's, not the chosen track's (review 3)
const ibSlot = (dv) => (dv === 16 || dv === 17 || (dv >= 40 && dv < 52) ? 1000 + dv : fxSlot(dv));
const insDv = (slot) => slot >= 1000 ? slot - 1000 : slot < 2 ? 4 + slot : 8 + slot;
const iblobDev = (slot) => model && (slot >= 1000 ? devAt(sel.t, slot - 1000) : find(model.tracks[sel.t].devices, "ins", slot));
const iblobOf = (slot) => { const d = iblobDev(slot); return (i) => d && d.blob ? d.blob[i] | 0 : 0; };
function iblobSet(slot, i, v) {
  const d = iblobDev(slot);
  if (!d) return;
  if (!d.blob) d.blob = [];
  while (d.blob.length <= i) d.blob.push(0);
  v = Math.round(v);
  if (d.blob[i] === v) return;
  d.blob[i] = v;                                         // (the page's copy at once; the engine's comes back with the project)
  send("w_mblob", sel.t, insDv(slot), i, v);
}
function ibKnob(slot, i, x, y, label, cw, lo, hi, fmt, c = FXC, def = null) {      // a knob over a number of the block
  const B = iblobOf(slot), n = B(i), u = (n - lo) / (hi - lo || 1), kx = x + ((cw - 13) >> 1);
  const over = hit(x, y, cw, 34, { tip: label + " " + fmt(n) + ". Drag up or down" + (def !== null ? "; double-click for " + fmt(def) : ""), start: () => n,
    drag: (d, v0) => iblobSet(slot, i, Math.max(lo, Math.min(hi, v0 + upOf(d) * (hi - lo) / 120))), dbl: def !== null ? () => iblobSet(slot, i, def) : undefined });
  const l = fitw(label, cw - 2), v = fitv(fmt(n), cw - 2);
  text(x + ((cw - tw(l)) >> 1), y, l, over ? INK : DIM); knob(kx, y + 10, u, over ? c : INK); text(x + ((cw - tw(v)) >> 1), y + 26, v, INK);
}
// a band's FREQ (Hz) and GAIN (dB) and where they live: the first set's are values, the second's in the block
function e8Band(slot, P, set, k) {
  const B = iblobOf(slot), b = set * 8 + k, sc = B(E8.SCALE) / 100;
  const f = set ? 20 * Math.pow(2, B(E8.B(b, E8.FREQ)) / 1200) : 20 * Math.pow(1000, P(k).v), g = set ? B(E8.B(b, E8.GAIN)) / 100 : -15 + 30 * P(8 + k).v;
  return { b, k, f, g, sc, on: !!B(E8.B(b, E8.ON)), ty: B(E8.B(b, E8.TYPE)), q: B(E8.B(b, E8.Q)) / 100 };
}
function e8Set(slot, P, set, k, f, g) {                  // a band moved: its FREQ and GAIN where they live
  const dv = insDv(slot), b = set * 8 + k;
  f = Math.max(20, Math.min(20000, f)); g = Math.max(-15, Math.min(15, g));
  if (set) { iblobSet(slot, E8.B(b, E8.FREQ), 1200 * Math.log2(f / 20)); iblobSet(slot, E8.B(b, E8.GAIN), g * 100); }
  else { setPar(dv, P(k), Math.log(f / 20) / Math.log(1000)); setPar(dv, P(8 + k), (g + 15) / 30); }
}
function e8Graph(x, y, w, h, slot, P, c) {
  const dv = insDv(slot), B = iblobOf(slot), v = fxWatch(dv, Math.max(64, Math.min(512, w - 2))), mode = B(E8.MODE), set = mode ? (B(E8.EDIT) ? 1 : 0) : 0, chosen = B(E8.BAND) & 7;
  well(x, y, w, h, c);
  const fx = (f) => x + 1 + Math.log(Math.max(20, f) / 20) / Math.log(1000) * (w - 2), fAt = (px) => 20 * Math.pow(1000, (px - x - 1) / (w - 2));
  const gy = (g) => y + 1 + (1 - (Math.max(-E8_RANGE, Math.min(E8_RANGE, g)) + E8_RANGE) / (2 * E8_RANGE)) * (h - 3), gAt = (py) => E8_RANGE - (py - y - 1) / (h - 3) * 2 * E8_RANGE;
  [100, 1000, 10000].forEach((f) => rect(Math.round(fx(f)), y + 1, 1, h - 2, OFF));
  rect(x + 1, Math.round(gy(0)), w - 2, 1, OFF);
  if (v && v[0]) {
    const n = v[0], col = (i) => Math.min(n - 1, Math.round(i / (w - 3) * (n - 1)));
    if (v[3]) for (let i = 0; i < w - 2; i++) {              // the spectrum, faint behind (-90 to 0 dB, the whole height)
      const d = v[4 + 3 * n + col(i)], yy = Math.round(y + 1 + (1 - Math.max(0, Math.min(1, (d + 90) / 90))) * (h - 3));
      rect(x + 1 + i, yy, 1, y + h - 1 - yy, fade(c, 0.22));
    }
    const curve = (o, ink) => { let prev = null; for (let i = 0; i < w - 2; i++) { const yy = Math.round(gy(v[4 + o * n + col(i)])); const a = prev === null ? yy : Math.min(yy, prev), b2 = prev === null ? yy : Math.max(yy, prev); rect(x + 1 + i, a, 1, b2 - a + 1, ink); prev = yy; } };
    if (mode) curve(2, fade(INK, 0.3));                  // the other set, faint
    curve(1, INK);                                       // the sum, white
  }
  // the empty graph: a double click makes a band of one that is off, there
  hit(x, y, w, h, { tip: "EQ 8's graph. Drag a band's square for its frequency and gain; the wheel or Shift and drag for its Q; double-click a square to reset it, the empty graph to make one; right-click a square for its type",
    dbl: () => { for (let k = 0; k < 8; k++) { const q = e8Band(slot, P, set, k); if (!q.on) { iblobSet(slot, E8.B(q.b, E8.ON), 1); if (q.ty !== 4) iblobSet(slot, E8.B(q.b, E8.TYPE), 4); e8Set(slot, P, set, k, fAt(mouse.x - OX), gAt(mouse.y)); iblobSet(slot, E8.BAND, k); say("BAND " + (k + 1) + " MADE: BELL."); return; } } say("ALL EIGHT BANDS ARE IN USE."); } });
  for (let k = 0; k < 8; k++) {
    const q = e8Band(slot, P, set, k);
    if (!q.on) continue;                                 // (a band that is off is not drawn)
    const cut = q.ty <= 2 || q.ty >= 7 || q.ty === 5, px = Math.round(fx(q.f)), py = Math.round(gy(cut ? 0 : q.g * q.sc)), me = k === chosen;
    const over = hit(px - 5, py - 5, 11, 11, { tip: "Band " + (k + 1) + ": " + E8_TYPES[q.ty] + ", " + fxHz(q.f) + (cut ? "" : ", " + (q.g >= 0 ? "+" : "") + q.g.toFixed(1) + " DB") + ", Q " + q.q.toFixed(2),
      start: () => { iblobSet(slot, E8.BAND, k); return [q.f, q.g, q.q]; },
      drag: (d, v0) => { if (mods.shift) iblobSet(slot, E8.B(q.b, E8.Q), Math.max(10, Math.min(1800, v0[2] * 100 * Math.pow(2, -d.dy / 40)))); else e8Set(slot, P, set, k, v0[0] * Math.pow(1000, d.dx / (w - 2)), cut ? v0[1] : v0[1] - d.dy / (h - 3) * 2 * E8_RANGE); },
      wheel: (dx, dy) => iblobSet(slot, E8.B(q.b, E8.Q), Math.max(10, Math.min(1800, q.q * 100 * Math.pow(2, -dy / 200)))),
      dbl: () => { e8Set(slot, P, set, k, q.f, 0); iblobSet(slot, E8.B(q.b, E8.Q), 71); say("BAND " + (k + 1) + " RESET."); },
      menu: () => openMenu(mouse.x, mouse.y, "BAND " + (k + 1), E8_TYPES.map((tn, i) => ({ label: tn, on: i === q.ty, pick: () => { iblobSet(slot, E8.B(q.b, E8.TYPE), i); say("BAND " + (k + 1) + " " + tn + "."); } }))) });
    fillr(px - 4, py - 4, 9, 9, me ? INK : c); if (over) box(px - 5, py - 5, 11, 11, INK);
    text(px - 2, py - 3, String(k + 1), me ? PAPER : PAPER);
  }
}
function e8Row(x, y, slot, P, c) {                       // under the graph: the chosen band, a divider, MODE and EDIT, SCALE and OUT, ADAPT Q, OVERSAMPLE, SPECTRUM
  const dv = insDv(slot), B = iblobOf(slot), mode = B(E8.MODE), set = mode ? (B(E8.EDIT) ? 1 : 0) : 0, k = B(E8.BAND) & 7, q = e8Band(slot, P, set, k);
  text(x + 1, y, "BAND " + (k + 1), INK);
  hit(x + 1, y - 1, 36, 9, { tip: "The chosen band: " + (k + 1) + ". Drag up or right for more, down or left for less, or click a square, for another", start: () => k, drag: (d, v0) => iblobSet(slot, E8.BAND, Math.max(0, Math.min(7, v0 + Math.round(upOf(d) / 8)))) });
  button(x + 39, y - 2, 22, 10, "ON", q.on, { tip: "Band " + (k + 1) + (q.on ? " is on. Click to switch it off" : " is off. Click to switch it on"), click: () => { iblobSet(slot, E8.B(q.b, E8.ON), q.on ? 0 : 1); say("BAND " + (k + 1) + (q.on ? " OFF." : " ON.")); } }, c);
  { const oxd = OX; const over = hit(x + 1, y + 8, 60, 10, { tip: "Band " + (k + 1) + "'s type: " + E8_TYPES[q.ty] + ". Click for the list", click: () => openMenu(x + 1 + oxd, y + 19, "BAND " + (k + 1), E8_TYPES.map((tn, i) => ({ label: tn, on: i === q.ty, pick: () => { iblobSet(slot, E8.B(q.b, E8.TYPE), i); say("BAND " + (k + 1) + " " + tn + "."); } }))) });
    const tn = E8_TYPES[q.ty], room = tw(tn) < 48;     // (a long name has the arrow's room: no name cut)
    fillr(x + 1, y + 8, 60, 10, over ? GREY : OFF); text(room ? x + 4 : x + 2, y + 10, tn, c); if (room) for (let i = 0; i < 3; i++) rect(x + 53 + i, y + 12 + i, 5 - 2 * i, 1, c); }
  if (set) {
    ibKnob(slot, E8.B(q.b, E8.FREQ), x + 63, y, "FREQ", 40, 0, 11959, (n) => fxHz(20 * Math.pow(2, n / 1200)), c);
    ibKnob(slot, E8.B(q.b, E8.GAIN), x + 105, y, "GAIN", 40, -1500, 1500, (n) => (n >= 0 ? "+" : "") + (n / 100).toFixed(1) + " DB", c, 0);
  } else { knobCell(dv, P(k), x + 63, y, "FREQ", 40); knobCell(dv, P(8 + k), x + 105, y, "GAIN", 40); }
  ibKnob(slot, E8.B(q.b, E8.Q), x + 144, y, "Q", 40, 10, 1800, (n) => (n / 100).toFixed(n < 1000 ? 2 : 1), c, 71);
  rect(x + 183, y - 4, 1, 42, GREY);
  text(x + 191, y, "MODE", DIM);
  [["STEREO", 193, 38], ["L/R", 233, 23], ["M/S", 258, 23]].forEach(([wd, bx, bw], i) => button(x + bx, y + 8, bw, 10, wd, mode === i, { tip: "MODE " + wd + (mode === i ? ", as it is" : ". Click for it"), click: () => { iblobSet(slot, E8.MODE, i); say("MODE " + wd + "."); } }, c));
  if (mode) {                                            // (hidden in STEREO)
    text(x + 191, y + 25, "EDIT", DIM);
    (mode === 1 ? ["LEFT", "RIGHT"] : ["MID", "SIDE"]).forEach((wd, i) => button(x + 218 + i * 29, y + 21, 27, 10, wd, set === i, { tip: "EDIT " + wd + ": its bands in the picture and on the knobs, the other set faint behind", click: () => { iblobSet(slot, E8.EDIT, i); say("EDITING " + wd + "."); } }, c));
  }
  ibKnob(slot, E8.SCALE, x + 291, y, "SCALE", 40, -200, 200, (n) => n + " %", c, 100);
  ibKnob(slot, E8.OUT, x + 328, y, "OUT", 40, -1200, 1200, (n) => (Math.abs(n) < 5 ? "0.0" : (n > 0 ? "+" : "") + (n / 100).toFixed(1)) + " DB", c, 0);
  [["ADAPT Q", E8.ADQ, 0], ["OVERSAMPLE", E8.OS, 13]].forEach(([wd, i, dy]) => { const on = !!B(i); button(x + 373, y + dy, 60, 10, wd, on, { tip: wd + (on ? " is on. Click to switch it off" : " is off. Click to switch it on"), click: () => { iblobSet(slot, i, on ? 0 : 1); say(wd + (on ? " OFF." : " ON.")); } }, c); });
  text(x + 439, y, "SPECTRUM", DIM);
  { const oxd = OX; const cur = B(E8.SPEC), W3 = ["OFF", "PRE", "POST"], over = hit(x + 439, y + 8, 60, 10, { tip: "The spectrum behind the curve: " + W3[cur] + ". Click for the list", click: () => openMenu(x + 439 + oxd, y + 19, "SPECTRUM", W3.map((wd, i) => ({ label: wd, on: i === cur, pick: () => { iblobSet(slot, E8.SPEC, i); say("SPECTRUM " + wd + "."); } }))) });
    fillr(x + 439, y + 8, 60, 10, over ? GREY : OFF); text(x + 442, y + 10, W3[cur] || "", c); for (let i = 0; i < 3; i++) rect(x + 491 + i, y + 12 + i, 5 - 2 * i, 1, c); }
}
function drawEq8(x, y, dv, m) {
  const P = (i) => m.get(i), c = FXC, slot = ibSlot(dv);
  if (!P(15) || slot === undefined) return;
  e8Graph(x + 2, y + 3, 501, 77, slot, P, c);
  e8Row(x, y + 88, slot, P, c);
}
function drawChorusFx(x, y, dv, m) {                  // the chorus on a track: the same picture, its own three values
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(2)) return;
  const hz = 0.05 * Math.pow(120, P(0).v), d = P(1).v, ph = now / 1000 * hz * 2 * Math.PI, amt = 0.2 + P(2).v * 0.6;
  if (P(6)) {                                           // (chorus-after.png) the voices drifting against the sound, over two rows of controls
    const n = Math.max(1, Math.min(3, val(P(3)))), v = fxWatch(dv), ix = x + 2, iy = y + 2, iw = 136, ih = 54;      // (its view: the voices, then each left copy's delay 0..1, then the right's; -1 not playing)
    well(x, y, 140, 58); rect(ix, iy + (ih >> 1), iw, 1, GREY);
    const cols = [fade(INK, 0.6), fade(c, 0.55), c];
    for (let k = 0; k < n; k++) {
      const dl = v && v.length >= 7 && v[1 + k] >= 0 ? v[1 + k] : 0.5 + 0.5 * Math.sin(ph + k * TAU / 3), a = (0.8 - 0.12 * k) * (0.5 + 0.5 * P(2).v);
      plot(ix, iy, iw, ih, (u) => Math.sin(u * 13 + (dl - 0.5) * d * 6 + k * 2.1) * a, cols[3 - n + k]);
    }
    pad2(x, y, 140, 58, dv, P(0), P(1), "Chorus: " + n + (n === 1 ? " voice" : " voices") + " drifting against the sound. Drag across for rate " + P(0).text + ", up and down for depth " + P(1).text);
    return fxGrid(x, y, dv, 150, [[FXK(P(0), "RATE"), FXK(P(1), "DEPTH"), FXK(P(3), "VOICE"), FXK(P(4), "FDBK")], [FXK(P(5), "TONE"), FXK(P(6), "WIDTH"), FXK(P(2), "DRY/WET")]], c);
  }
  rect(x, y + 32, 116, 1, GREY);
  plot(x, y, 116, 64, (u) => Math.sin(u * 9 + Math.sin(ph) * d * 3) * amt);
  plot(x, y, 116, 64, (u) => Math.sin(u * 9 + Math.sin(ph + 1.57) * d * 3 + 1) * amt, c);
  pad2(x, y, 116, 64, dv, P(0), P(1), "Chorus. Drag across for rate " + P(0).text + ", up and down for depth " + P(1).text);
  [[0, "RATE"], [1, "DEPTH"], [2, "DRY/WET"]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 38 - (i === 2 ? 4 : 0), y + 76, l, i === 2 ? 46 : 38));     // (DRY/WET whole: review 5)
}
function drawMaster(x, y) {                           // what leaves: the signal, the line glue holds it to, and how hard it is holding
  const P = (i) => fx[3].get(i), c = tcol(sel.t);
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
const mfxKinds = () => CAT ? CAT.types.filter((y) => y.cat === "midi").sort((a, b) => byName(a.name, b.name)) : [];      // the kinds there are, by name, each with its number for MIDI_FX
const chosenMfx = () => seldev.startsWith("mfx") && !showMaster ? +seldev.slice(3) : -1;
const MFX_HELP = new Proxy({}, { get: (_, k) => helpText("mfx:" + String(k)) });     // the MIDI effects' help: web/js/help.js
const MFX_OUTSIDE = "A MIDI effect made outside Fever Dream. It changes the notes before the instrument gets them";      // (one with no help of its own: core/device.h)
const MFX_W = { monitor: 146, transpose: 96, scale: 112, chance: 96, mono: 96, harmonize: 122, arp: 370, repeat: 176, chord: 130, randomnote: 150, select: 94, choralroot: 402, rake: 196, griii: 250, harmonoscope: 262 };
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
  for (let i = 0; v && i < v.n; i++) { const e = v.ev(i); if (e.vel) return "THE LAST NOTE: " + noteSaid(e.pitch, t).toUpperCase() + ", VELOCITY " + e.vel + ", FROM " + monFrom(t, e.from) + "."; }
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
    text(x + 4, y + 4 + row * 10, noteOf(e.pitch, t), c); text(x + bw - 5 - tw(vt), y + 4 + row * 10, vt, c);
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
  hit(x, y, 88, 52, { tip: "TRANSPOSE " + lab.trim() + ". Drag up or right for more, down or left for less: a key's width a semitone", start: () => iv(P(0)),      // a key's width a semitone, as the keys are drawn
    drag: (d, v0) => setPar(dv, P(0), (Math.max(-24, Math.min(24, v0 + Math.round(upOf(d) / 4))) + 24) / 48), dbl: () => resetPar(dv, P(0)) });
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
  if (P(4)) text(x, y + 98, "PULL", DIM), choice(x, y + 106, 64, dv, P(4), ["NEAR", "DOWN"], MIDIC);      // (CHANCE lives in its side tab: the room under ROOT is PULL's)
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
  hit(x, y, 88, 52, { tip: "MONO: a new note ends the one before it; when it ends, a key still held sounds again" });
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
// what a MIDI effect that plays by itself is doing, from the engine (core/view.c, w_zview): 52 bytes a place (the last 4
// the zone's own: 48 its last CHANCE roll, 1 hit 2 miss; 49 how many rolls)
const zView = (slot) => { const z = S && S.zv; return z && z.length >= 208 ? z.subarray(slot * 52, slot * 52 + 52) : null; };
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
// ARP in the rack, as mock-up 01 draws it (11.9, 11.14): PATTERN, STEPS and PLAY as titled boxes; VEL stays in PLAY
// as a knob, a column beside the picture's six
function drawArp(x, y, dv, m) {
  const P = (i) => m.get(i), slot = mfxSlot(dv), B = blobOf(slot), z = zView(slot), c = MIDIC;
  if (!P(12)) return;
  section(x + 3, y + 3, 70, "PATTERN", c, 128);
  well(x + 3, y + 14, 70, 44, c);
  arpPath(x + 8, y + 18, 60, 36, val(P(1)), z, z && z[3] ? INK : c);
  pad2(x + 3, y + 14, 70, 44, dv, P(1), null, "PATTERN " + P(1).text + ". Drag across for another");
  { const w = fitw(P(1).text, 70); text(x + 3 + ((70 - tw(w)) >> 1), y + 62, w, INK); }
  ["ON", "1-SHOT", "ONCE", "HOLD"].forEach((wd, i) => button(x + 3 + (i % 2) * 36, y + 76 + (i >> 1) * 12, 34, 10, wd, val(P(0)) === i, { tip: ARPMODE_TIP[i], click: () => setInt(dv, P(0), i) }, c));
  inl(dv, P(7), x + 3, y + 104, 72, "RESET"); inl(dv, P(8), x + 3, y + 114, 72, "QUANT");
  const sx = x + 85, cw = 11, ml = val(P(11)), tl = val(P(12));
  section(sx, y + 3, 180, "STEPS", c, 128);
  text(sx, y + 14, "MOD", DIM); inl(dv, P(11), sx + 147, y + 14, 33, "LEN", c, 18, true);
  for (let i = 0; i < 16; i++) {
    const cx = sx + i * cw, k = B(i), on = i < ml, now = z && z[0] === i + 1, me = i === arpSel;
    fillr(cx, y + 24, cw - 1, 13, me ? INK : now ? fade(c, 0.45) : on ? (i % 4 ? OFF : GREY) : WELL);
    const over = hit(cx, y + 24, cw - 1, 13, { tip: "MOD STEP " + (i + 1) + ": " + ARPK[k] + (on ? "" : ", past the length") + ". Click for its kind", click: () => arpKindMenu(slot, i) });
    if (over) box(cx, y + 24, cw - 1, 13, INK);
    arpGlyph(cx + 5, y + 30, k, me ? PAPER : on ? c : fade(c, 0.35));
  }
  const ty = y + 39, th = 52, mid = ty + (th >> 1);
  for (let i = 0; i < 16; i++) {
    const cx = sx + i * cw, st = B(16 + i), on = i < tl, now = z && z[1] === i + 1, hh = Math.round(Math.max(-24, Math.min(24, st)) * (th / 2 - 1) / 24);
    rect(cx, ty, cw - 1, th, now ? fade(c, 0.18) : WELL);
    if (hh) rect(cx + 1, hh > 0 ? mid - hh : mid + 1, cw - 3, Math.abs(hh), on ? c : fade(c, 0.35));
    else rect(cx + 2, mid - 1, cw - 5, 1, on ? c : fade(c, 0.35));
    const over = hit(cx, ty, cw - 1, th, { tip: "TRANSPOSE STEP " + (i + 1) + ": " + (st > 0 ? "+" : "") + st + " ST" + (on ? "" : ", past the length") + ". Drag up or down; double-click for 0",
      start: () => { arpSel = i; return B(16 + i); }, drag: (d, v0) => blobSet(slot, 16 + i, Math.max(-48, Math.min(48, v0 - Math.round(d.dy / 2)))), dbl: () => blobSet(slot, 16 + i, 0) });
    if (over) box(cx, ty, cw - 1, th, INK);
  }
  text(sx, y + 96, "TRANSPOSE", DIM); inl(dv, P(12), sx + 147, y + 96, 33, "LEN", c, 18, true);
  const ss = B(16 + arpSel);
  text(sx, y + 110, "STEP " + (arpSel + 1), INK); text(sx + 43, y + 110, fitw(ARPK[B(arpSel)] + "  " + (ss > 0 ? "+" : "") + ss + " ST", 135), c);
  const px = x + 277;
  section(px, y + 3, 117, "PLAY", c, 128);
  knobCell(dv, P(2), px - 1, y + 16, "RATE"); knobCell(dv, P(5), px + 39, y + 16, "GATE");
  knobCell(dv, P(3), px - 1, y + 54, "OCTS"); knobCell(dv, P(6), px + 39, y + 54, "SWING");
  knobCell(dv, P(4), px - 1, y + 92, "DIST"); knobCell(dv, P(10), px + 39, y + 92, "CHANCE");
  knobCell(dv, P(9), px + 79, y + 16, "VEL");      // (VEL stays in PLAY as a knob: 11.14)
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
// MORE (docs/DEVICES-PLAN.md 11.14): a titled box in the device's colour holding the named values in order, each of
// its kind (smooth or a number: a knob cell; a choice of up to four: a row of keys; a longer one: a popup list; on or
// off: a key), cells 37 wide, two rows at most. items: [param, label, idle] or ["b", slot, i, lo, hi, label, fmt, idle]
// A MIDI effect's CHANCE (docs/HARMONOSCOPE.md): a bar of one tab glued to its left edge, which pulls out a strip with
// the amount as a slider and the last roll as a die. Returns how wide they are (the device is glued on after them)
const DIE = [[4, 4], [14, 4], [9, 9], [4, 14], [14, 14]];
function chanceTab(x, y, h, t, d, dv, p, name) {
  const key = t + ":" + d.id, open = chOpen.has(key), live = p.v < 0.9995, slot = d.at;
  gluedPanel(x, y, 17, h, GREY, 2);
  sideTab(x + 2, y + 2, "pct", ACC.warn, open, live, "CHANCE of " + name + ": " + p.text + " of the notes are acted on; a note that misses goes on past it as it came" + (open ? ". Click to put it away" : ". Click to pull it out"),
    () => { if (open) chOpen.delete(key); else chOpen.add(key); say("CHANCE OF " + name + (open ? " IS PUT AWAY: " : " IS OUT: ") + p.text + "."); });
  if (!open) return 16;
  const sx = x + 16, w = 44, z = zView(slot), res = z ? z[48] : 0;
  gluedPanel(sx, y, w, h, GREY, 3);
  text(sx + ((w - tw("CHANCE")) >> 1), y + 3, "CHANCE", INK);
  const over = turn(dv, p, sx + 6, y + 14, w - 12, 94, "", "");
  well(sx + 8, y + 16, w - 16, 90, ACC.warn);
  const fh = Math.round(86 * p.v);
  rect(sx + 10, y + 18 + 86 - fh, w - 20, fh, ACC.warn); rect(sx + 9, y + 18 + 86 - fh, w - 18, 2, over ? tcol(sel.t) : INK);
  const v = fitw(p.text, w - 4); text(sx + ((w - tw(v)) >> 1), y + 111, v, INK);
  const dx = sx + (w >> 1) - 10, dy = y + 124;      // the last roll: a die, lit on a hit; dark, and MISS, on a miss
  fillr(dx, dy, 20, 20, res === 1 ? ACC.warn : OFF);
  for (const [ex, ey] of DIE) rect(dx + ex - 1, dy + ey - 1, 3, 3, res === 1 ? PAPER : DIM);
  if (res === 2) text(sx + ((w - tw("MISS")) >> 1), y + 146, "MISS", ACC.warn);
  hit(dx, dy, 20, 20, { tip: res === 1 ? "The last note it rolled for was acted on" : res === 2 ? "The last note it rolled for missed: it went on as it came" : "No note has come yet" });
  return 16 + w - 1;
}
function moreBox(dv, x, y, items, c = MIDIC) {
  items = items.filter((it) => !(noChance && it.includes("CHANCE")));
  const cols = Math.ceil(items.length / 2), w = cols * 37;
  section(x, y, w, "MORE", c, 72);
  items.forEach((it, k) => {
    const cx = x + (k % cols) * 37, cy = y + 10 + Math.floor(k / cols) * 36;
    if (it[0] === "b") { const [, slot, i, lo, hi, label, fmt, idle] = it; tknobB(slot, i, cx, cy, label, lo, hi, (fmt || String)(blobOf(slot)(i)), idle || "", 37); return; }
    const [p, label, idle] = it;
    if (!p) return;
    const ch = p.choices, tog = p.kind !== 0 && !ch && p.max === 1 && p.min === 0;
    if (p.kind === 0 || (!ch && !tog)) { knobCell(dv, p, cx, cy, label, 37, idle || ""); return; }
    text(cx + ((37 - tw(fitw(label, 36))) >> 1), cy, fitw(label, 36), DIM);
    if (tog) { const on = !!val(p); button(cx + 2, cy + 12, 33, 11, on ? "ON" : "OFF", on, { tip: p.label + (on ? ": on. Click for off" : ": off. Click for on"), click: () => setInt(dv, p, on ? 0 : 1), menu: pmenu(dv, p) }, c); return; }
    const cur = val(p) - p.min, words = ch.slice(0, p.max - p.min + 1);
    if (words.length <= 4) { const kw = Math.floor((35 - (words.length - 1)) / words.length); words.forEach((wd, i) => button(cx + 1 + i * (kw + 1), cy + 12, kw, 11, fitw(wd, kw - 2), i === cur, { tip: p.label + ": " + wd, click: () => setInt(dv, p, p.min + i), menu: pmenu(dv, p) }, c)); return; }
    const over = hit(cx + 1, cy + 12, 35, 11, { tip: p.label + ": " + (words[cur] || p.text) + (idle ? " (" + idle + ")" : "") + ". Click for the list", click: () => openMenu(cx + 1, cy + 24, p.label.toUpperCase(), words.map((wd, i) => ({ label: wd, on: i === cur, pick: () => setInt(dv, p, p.min + i) }))), menu: pmenu(dv, p) });
    fillr(cx + 1, cy + 12, 35, 11, idle ? GREY : over ? INK : c); text(cx + 3, cy + 14, fitw(words[cur] || p.text, 26), PAPER); lockSign(p, cx + 32, cy + 12, true);
    for (let i = 0; i < 3; i++) rect(cx + 28 + i, cy + 16 + i, 5 - 2 * i, 1, PAPER);
  });
  return w;
}
// REPEAT (2.2): each strike a bar, as loud as its velocity, as far from the last as its rate
const RDEN = [1, 2, 3, 4, 5, 6, 8, 10, 12, 16, 20, 24, 32, 40, 48, 64];
function drawRepeat(x, y, dv, m) {                       // as mock-up 04 draws it (11.9): 132 wide, the picture 56 high; MORE at the right (11.14)
  const P = (i) => m.get(i), c = MIDIC, z = zView(mfxSlot(dv));
  if (!P(14)) return;
  const hz = val(P(1)) === 0, fv = val(P(6)) === 1, fr = val(P(9)) === 1, n = Math.min(14, val(P(3))), sounding = z && z[0], W2 = 132;
  well(x, y, W2, 56, sounding ? INK : c);
  const gap = (u) => { if (hz) { const a = fr ? P(13).v + (P(14).v - P(13).v) * u : P(2).v; return Math.round(16 - 10 * a); } const r = fr ? Math.round(val(P(10)) + (val(P(11)) - val(P(10))) * u) : Math.max(0, val(P(1)) - 1); return Math.max(5, 18 - r); };
  let bx = x + 6;
  for (let i = 0; i < n && bx < x + W2 - 8; i++) {
    const u = n > 1 ? i / (n - 1) : 0, lv = fv ? P(7).v + (P(8).v - P(7).v) * u : 1, hh = Math.max(2, Math.round(lv * 46));
    rect(bx, y + 52 - hh, 6, hh, c);
    bx += gap(u) + 4;
  }
  if (val(P(0)) === 0 || val(P(0)) === 3) text(x + W2 - 6 - tw("..."), y + 4, "...", DIM);
  pad2(x, y, W2, 56, dv, P(3), fv ? P(8) : null, "REPEAT: " + P(3).text + " STRIKES" + (fv ? ", ENDING AT " + P(8).text : "") + ". Drag across for how many" + (fv ? ", up and down for how loud the last" : ""));
  button(x, y + 60, tw("FADE VEL") + 8, 10, "FADE VEL", fv, { tip: fv ? "FADE VEL is on: the strikes go from V START to VEL END. Click to switch it off" : "Click for strikes that grow louder or softer", click: () => setInt(dv, P(6), fv ? 0 : 1) }, c);
  button(x + tw("FADE VEL") + 9, y + 60, tw("FADE RATE") + 8, 10, "FADE RATE", fr, { tip: fr ? "FADE RATE is on: the strikes go from R START to R END. Click to switch it off" : "Click for strikes that speed up or slow down", click: () => setInt(dv, P(9), fr ? 0 : 1) }, c);
  knobCell(dv, P(1), x, y + 76, "RATE", 40); knobCell(dv, P(3), x + 40, y + 76, "REPEATS", 44); knobCell(dv, P(4), x + 84, y + 76, "GATE", 36);
  numCell(dv, P(0), x, y + 114, 38, "MODE", c); numCell(dv, P(8), x + 40, y + 114, 42, "VEL END", c, fv ? "" : "FADE VEL is off"); numCell(dv, P(12), x + 84, y + 114, 44, "CHANCE", c);
  moreBox(dv, x + 141, y + 3, [[P(5), "QUANT"], [P(2), "HZ", hz ? "" : "RATE is not HZ"], [P(7), "V START", fv ? "" : "FADE VEL is off"], [hz ? P(13) : P(10), "R START", fr ? "" : "FADE RATE is off"], [hz ? P(14) : P(11), "R END", fr ? "" : "FADE RATE is off"]]);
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
// CHORD's balance as OMX-27 draws it (omx_disp.cpp, dispChordBalance): four figures, the root and the chord's three
// tones. Each stands as high as it is loud; an octave up it is short, an octave down it is bigger and hollow; a tone
// that does not sound is not there. Turning BALANCE moves them
function balanceOf(ch, bal) {                           // [{ oct, vel }] for the root and the chord's tones (oct -10: silent)
  const row = Math.min(22, Math.floor(bal / 10)), t = (bal - row * 10) / 10, n = (CHORDT[ch] || []).length, out = [{ oct: 0, vel: 1 }];
  for (let k = 0; k < 3; k++) {
    if (k >= n) { out.push({ oct: -10, vel: 0 }); continue; }
    const cur = CBAL[row][k], nx = row < 22 ? CBAL[row + 1][k] : cur, oct = t > 0 && nx > -10 ? nx : cur, v1 = cur <= -10 ? 0 : 1, v2 = nx <= -10 ? 0 : 1;
    out.push({ oct, vel: v1 + t * (v2 - v1) });
  }
  return out;
}
function balanceFigures(x, y, tones, c) {               // 64 wide, 34 high: the four, side by side
  tones.forEach(({ oct, vel }, i) => {
    if (oct <= -10 || vel <= 0) return;
    const bx = x + i * 16 + 3, by = y + 2 + Math.round((1 - vel) * 16);
    if (oct === 0) { rect(bx, by, 10, 16, c); rect(bx + 2, by + 2, 2, 4, PANEL); rect(bx + 6, by + 2, 2, 4, PANEL); }
    else if (oct < 0) { rect(bx - 2, by, 14, 20, c); rect(bx, by + 2, 10, 16, PANEL); rect(bx + 2, by + 4, 2, 2, c); rect(bx + 6, by + 4, 2, 2, c); }
    else { rect(bx, by, 10, 10, c); rect(bx + 2, by + 2, 2, 4, PANEL); rect(bx + 6, by + 2, 2, 4, PANEL); }
  });
}
function drawChord(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, slot = mfxSlot(dv), z = zView(slot), B = blobOf(slot);
  if (!P(15)) return;
  const mode = val(P(0)), wh = mode === 1 ? 40 : 66;      // three modes as one bar (docs/HARMONOSCOPE.md); the keys' well the full width
  segBar(x, y, [38, 54, 48], ["BASIC", "INTERVAL", "MANUAL"], mode, ["BASIC: one of 36 named chords on each note", "INTERVAL: thirds stacked in a scale from the note's degree", "MANUAL: six notes you set, in semitones from the note"],
    (i) => { setInt(dv, P(0), i); say("CHORD IS " + ["BASIC", "INTERVAL", "MANUAL"][i] + "."); });
  well(x, y + 14, 243, wh, c);
  // what it plays: the last chord it made, or (none yet) the chord it makes on C
  const root = z && z[0] ? z[1] : 48, made = z && z[0] ? Array.from({ length: z[0] }, (_, i) => z[1 + i]) : [];
  const tones = mode === 0 ? chordOnC(val(P(1)), val(P(2)), B).filter(([, v]) => v > 0).map(([st]) => st) : mode === 2 ? chordOnC(36, 0, B).map(([st]) => st) : [];
  const pitches = mode === 1 ? made : tones.map((st) => root + st);      // (BASIC and MANUAL: what it makes on the last note played, C before one, as the knobs stand now)
  const sh = { c: null, pitches, ivs: SCALE_IV[S.state[14] | 0] || SCALE_IV[0], root: S.state[13] | 0 };
  if (pitches.length) {
    const lo = Math.min(...pitches);
    let mask = 0;
    for (const q of pitches) mask |= 1 << (q % 12);
    sh.c = hsName(mask | (lo % 12) << 12, lo % 12, sh.root, sh.ivs, false);
  }
  if (sh.c) htext(x + 4, y + 17, sh.c.name, INK); else text(x + 4, y + 17, "PLAY A NOTE", GREY);
  hsKeys(x + 6, y + 27, 36, 71, 11, wh === 66 ? 26 : 12, sh, c, wh === 66);
  hit(x, y + 14, 243, wh, { tip: sh.c ? "CHORD makes " + sh.c.words.toUpperCase() + (mode === 1 ? ": the last chord it made" : z && z[0] ? " on the last note played, as its knobs stand" : ": its chord on C, before a note comes") : "INTERVAL: the last chord made shows here" });
  if (mode === 0) {
    numCell(dv, P(1), x, y + 84, 90, "CHORD", c);
    text(x + 96, y + 84, "ROOT", DIM); text(x + 96, y + 93, "FROM NOTE", c); hit(x + 96, y + 84, 66, 17, { tip: "ROOT: in BASIC the chord is built on the note played" });
    knobCell(dv, P(2), x + 180, y + 96, "BALANCE", 60);
    balanceFigures(x + 100, y + 102, balanceOf(val(P(1)), val(P(2))), c);
    hit(x + 100, y + 102, 66, 36, { tip: "BALANCE: the root and the chord's three tones, each as high as it is loud; short an octave up, bigger and hollow an octave down, gone when silent" });
    text(x, y + 124, "36 NAMED CHORDS", DIM);
  } else if (mode === 2) {
    const sv = (v) => (v > 0 ? "+" : "") + v;
    for (let k = 0; k < 6; k++) tknobB(slot, k, x + k * 40, y + 90, "N" + (k + 1), -24, 24, k && !B(k) ? "OFF" : sv(B(k)), "", 40);
  } else {
    [[6, "NOTES"], [7, "DEGREE"], [8, "OCT"], [9, "TRANSP"], [10, "SPREAD"], [11, "ROTATE"], [12, "VOICING"], [3, "SCALE"]].forEach(([id, l], k) => numCell(dv, P(id), x + (k % 4) * 60, y + 58 + Math.floor(k / 4) * 19, 58, l, c));
    numCell(dv, P(4), x, y + 96, 58, "ROOT", c, val(P(3)) ? "" : "it follows the track"); numCell(dv, P(5), x + 60, y + 96, 58, "SC", c, val(P(3)) ? "" : "it follows the track", "SCALE");
    button(x + 120, y + 98, 40, 11, "U/D", val(P(13)) === 1, { tip: "UP DOWN: every other note an octave up, the rest an octave down", click: () => setInt(dv, P(13), val(P(13)) ? 0 : 1) }, c);
    button(x + 164, y + 98, 40, 11, "4THS", val(P(14)) === 1, { tip: "QUARTAL: the chord spread in fourths", click: () => setInt(dv, P(14), val(P(14)) ? 0 : 1) }, c);
    numCell(dv, P(15), x, y + 115, 60, "CHANCE", c);
  }
}
// ---- HARMONOSCOPE (docs/HARMONOSCOPE.md): it changes no note; it names the chord its notes make, in the project's key,
// and says how it is built. Names in the 5x7 face with small letters (Dm7 is not DM7), with ♭ ♯ ø ° drawn to match
const HGLYPH = { "♭": ["#...", "#...", "#.#.", "##.#", "#..#", "#.#.", "##.."], "♯": [".#.#.", ".#.#.", "#####", ".#.#.", "#####", ".#.#.", ".#.#."],
  "ø": ["....#", ".###.", "#..##", "#.#.#", "##..#", ".###.", "#...."], "°": [".##.", "#..#", "#..#", ".##."] };
function htw(s, k = 1) {                                // how wide a name is in the 5x7 face, signs and all
  let w = 0;
  for (const part of String(s).split(/([♭♯ø°])/)) if (part) w += HGLYPH[part] ? (HGLYPH[part][0].length + 1) * k : inFace(SANS, () => cased(() => tw(part, k))) + k;
  return Math.max(0, w - k);
}
function htext(x, y, s, c = INK, k = 1) {               // a name as written, in the 5x7 face; returns where it ends
  for (const part of String(s).split(/([♭♯ø°])/)) {
    if (!part) continue;
    const gl = HGLYPH[part];
    if (gl) { gl.forEach((row, r) => { for (let i = 0; i < row.length; i++) if (row[i] === "#") rect(x + i * k, y + r * k, k, k, c); }); x += (gl[0].length + 1) * k; }
    else { inFace(SANS, () => cased(() => text(x, y, part, c, k))); x += inFace(SANS, () => cased(() => tw(part, k))) + k; }
  }
  return x;
}
// a mode group: one bar split into segments, only its outer ends round (the owner, 7 December 2026)
function segBar(x, y, ws, labels, cur, tips, pick, col = MIDIC) {
  let sx = x;
  labels.forEach((l, i) => {
    const w = ws[i], on = cur === i, over = hit(sx, y, w, 11, { tip: tips[i], click: () => pick(i) });
    rect(sx, y, w, 11, on ? col : OFF);
    if (i) rect(sx, y, 1, 11, PANEL);
    if (over && !on) box(sx + (i ? 1 : 0), y, w - (i ? 1 : 0), 11, INK);
    text(sx + ((w - tw(l)) >> 1) + (i ? 1 : 0), y + 2, l, on ? PAPER : col);
    sx += w;
  });
  for (const [cx, cy] of [[x, y], [x, y + 10], [sx - 1, y], [sx - 1, y + 10]]) rect(cx, cy, 1, 1, PANEL);
}
const HS_FMT = ["NAME", "NOTES", "DEGREES", "ROMAN", "SOLFEGE"];
const HS_FMTW = ["the chord's name, like Dm7♭5", "its notes, spelled from its root", "each note's degree over the root, like R ♭3 ♭5 ♭7", "its place in the project's key, like iiø7", "its notes sung: DO is the key's tonic (MOVABLE) or C (FIXED)"];
const PIN = ["..###..", "..###..", "..###..", ".#####.", "#######", "...#...", "...#...", "...#...", "...#..."];
// the chord a HARMONOSCOPE shows, from the engine's view (core/midifx.c, hs_view): { c (named), pitches, hist[] }
function hsShown(slot, m) {
  const z = zView(slot), P = (i) => m.get(i), out = { c: null, pitches: [], hist: [], back: P(3) ? val(P(3)) : 0 };
  if (!z || z[0] !== 72) return out;
  const root = S.state[13] | 0, ivs = SCALE_IV[S.state[14] | 0] || SCALE_IV[0], fixed = P(2) ? val(P(2)) === 1 : false;
  for (let i = 0; i < z[11]; i++) { const k = z[12 + 2 * i] | z[13 + 2 * i] << 8; out.hist.push(k); }
  const name = (key) => hsName(key & 0xfff, key >> 12 & 15, root, ivs, fixed);
  if (out.back > 0 && out.hist[out.back]) {
    const k = out.hist[out.back], b = k >> 12 & 15;
    out.c = name(k);
    out.pitches = out.c.pc.map((pc) => 48 + ((pc - b + 12) % 12) + b);
  } else if (z[1] & 1) {
    for (let i = 0; i < z[2]; i++) out.pitches.push(z[3 + i]);
    let mask = 0;
    for (const p of out.pitches) mask |= 1 << (p % 12);
    out.c = name(mask | (out.pitches[0] % 12) << 12);
  }
  out.name = name; out.root = root; out.ivs = ivs;
  return out;
}
function hsLine(c, f) { return !c ? "" : [c.name, c.note.join(" "), c.deg.join(" "), c.roman, c.solf.join(" ")][f]; }
// the Info box's words for a chord: what it is, each note, why it has its name, how to play it by hand
function hsWhy(c, keyName) {
  if (!c || !c.ok) return "";
  const has = (d) => c.deg.includes(d), lines = [];
  if (c.n === 1) return c.words.toUpperCase() + ": ONE NOTE, NOT A CHORD.";
  if (has("♭3") && has("♭5")) lines.push("A MINOR THIRD AND A FLAT FIFTH MAKE IT DIMINISHED.");
  else if (has("♭3")) lines.push("THE MINOR THIRD (3 SEMITONES UP) MAKES IT MINOR.");
  else if (has("3") && has("♯5")) lines.push("A MAJOR THIRD AND A SHARP FIFTH MAKE IT AUGMENTED.");
  else if (has("3")) lines.push("THE MAJOR THIRD (4 SEMITONES UP) MAKES IT MAJOR.");
  else if (has("4")) lines.push("NO THIRD: THE FOURTH STANDS IN ITS PLACE (SUS4).");
  else if (has("2")) lines.push("NO THIRD: THE SECOND STANDS IN ITS PLACE (SUS2).");
  if (has("♭7") && has("♭3") && has("♭5")) lines.push("WITH A MINOR SEVENTH IT IS HALF-DIMINISHED, WRITTEN ø.");
  else if (has("♭7")) lines.push("THE MINOR SEVENTH MAKES IT A SEVENTH CHORD." + (has("3") ? " MAJOR THIRD AND MINOR SEVENTH: A DOMINANT SEVENTH, WHICH WANTS TO RESOLVE." : ""));
  if (has("7")) lines.push("MAJ7 IS A MAJOR SEVENTH: ONE SEMITONE UNDER THE OCTAVE.");
  if (has("♭♭7")) lines.push("THE SEVENTH LOWERED TWICE: A DIMINISHED SEVENTH, EVERY NOTE 3 SEMITONES APART.");
  if (has("6")) lines.push("THE 6 IS THE SIXTH NOTE OF THE ROOT'S MAJOR SCALE.");
  for (const d of c.deg) {
    const n = parseInt(d.replace(/[♭♯]/g, ""), 10);
    if (n >= 9) lines.push(d + " IS THE " + ({ 9: "SECOND", 11: "FOURTH", 13: "SIXTH" }[n] || n) + " NOTE AN OCTAVE UP" + (d[0] === "♭" ? ", LOWERED A SEMITONE" : d[0] === "♯" ? ", RAISED A SEMITONE" : "") + ".");
  }
  if (c.root !== c.bass) lines.push("THE SLASH NAMES THE BASS NOTE: CHORD / BASS.");
  if (c.out) lines.push("ITS ROOT IS NOT IN " + keyName + ": A COLOUR FROM ANOTHER KEY.");
  return lines.join(" ");
}
function hsInfo(c, keyName) {
  if (!c || !c.ok) return "";
  const ri = c.pc.indexOf(c.root), order = c.pc.map((pc, i) => { const d = c.deg[i], n = d === "R" ? 1 : parseInt(d.replace(/[♭♯]/g, ""), 10), s = (pc - c.root + 12) % 12; return { i, s: n >= 9 ? s + 12 : s }; }).sort((a, b) => a.s - b.s);
  const steps = order.slice(1).map((o, k) => o.s - order[k].s);
  return c.words.toUpperCase() + "\nNOTES: " + c.note.join(" ") + "\nSOLFEGE: " + c.solf.join(" ") + "\n\n" +
    order.map((o) => "- " + c.deg[o.i] + " " + c.note[o.i] + " +" + o.s + ": " + (IVNAME[c.deg[o.i]] || "")).join("\n") + "\n\n" + hsWhy(c, keyName) +
    (c.n > 1 ? "\n\nTO PLAY IT: " + c.note[ri] + (steps.length ? ", THEN UP " + steps.join(", ") + " SEMITONES" : "") + "." : "");
}
const hsKeyName = () => (NOTEN[S.state[13] | 0] || "C") + " " + (SCALEN[S.state[14] | 0] || "MAJOR");
function hsKeys(x, y, lo, hi, kw, kh, sh, col, labels) {    // a keyboard, its lit keys the track's colour, each one's degree under it
  const isB = (m) => [1, 3, 6, 8, 10].includes(m % 12), wx = {}, lit = new Map();
  let n = 0;
  for (let m = lo; m <= hi; m++) if (!isB(m)) { wx[m] = x + n * kw; n++; }
  if (sh.c) sh.pitches.forEach((p, i) => { let q = p; while (q < lo) q += 12; while (q > hi) q -= 12; const k = sh.c.pc.indexOf(p % 12); lit.set(q, k); });
  for (let m = lo; m <= hi; m++) if (!isB(m)) rect(wx[m], y, kw - 1, kh, lit.has(m) ? col : "#c9c5b6");
  const bw = Math.max(3, Math.round(kw * 0.6)), bh = Math.round(kh * 0.6);
  for (let m = lo; m <= hi; m++) if (isB(m)) { const bx = wx[m - 1] + kw - (bw >> 1) - 1; rect(bx, y, bw, bh, lit.has(m) ? col : WELL); wx[m] = bx - ((kw - bw) >> 1); }
  if (!labels || !sh.c) return;
  let last = -99, row = 0;
  [...lit.entries()].sort((a, b) => a[0] - b[0]).forEach(([m, k]) => {
    const cx = wx[m] + (kw >> 1), d = sh.c.deg[k], out = !sh.ivs.includes(((sh.c.pc[k] - sh.root) % 12 + 12) % 12);
    row = cx - last < 14 ? 1 - row : 0; last = cx;
    htext(cx - (htw(d) >> 1), y + kh + 3 + row * 9, d, out ? ACC.warn : INK);
  });
}
function drawHarmonoscope(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, slot = mfxSlot(dv);
  if (!P(4)) return;
  const sh = hsShown(slot, m), f = val(P(0)), hold = val(P(1)) === 1, kn = hsKeyName(), ch = sh.c;
  well(x, y, 250, 34, c);
  const line = ch ? hsLine(ch, f) : "", big = line && htw(line, 2) <= 236 ? 2 : 1;
  if (ch) htext(x + 6, y + (big === 2 ? 4 : 8), line, INK, big); else text(x + 6, y + 8, "PLAY A CHORD", GREY);
  if (ch) htext(x + 6, y + 24, f === 1 ? ch.solf.join(" ") : ch.note.join(" "), DIM);
  text(x + 244 - tw("IN " + kn), y + 24, "IN " + kn, DIM);
  hit(x, y, 250, 34, { tip: ch ? hsInfo(ch, kn) : "HARMONOSCOPE names the chord its notes make, in " + kn + ". Play a chord, or put it after a CHORD or an ARP" });
  well(x, y + 38, 250, 52, GREY);
  hsKeys(x + 9, y + 42, 36, 71, 11, 24, sh, tcol(sel.t), true);
  segBar(x, y + 94, [50, 50, 50, 50, 50], HS_FMT, f, HS_FMTW.map((w) => "Show " + w), (i) => { setInt(dv, P(0), i); say("HARMONOSCOPE SHOWS " + HS_FMT[i] + "."); });
  text(x, y + 110, "HISTORY", DIM);
  if (f === 4) {                                       // DO, only with SOLFEGE
    const fx = val(P(2)) === 1, l = fx ? "FIXED DO" : "MOVABLE DO";
    button(x + 250 - 64, y + 107, 64, 11, l, false, { tip: fx ? "FIXED DO: C is always DO. Click for MOVABLE" : "MOVABLE DO: DO is the key's tonic. Click for FIXED", click: () => { setInt(dv, P(2), fx ? 0 : 1); say(fx ? "MOVABLE DO." : "FIXED DO."); } }, c);
  }
  for (let i = 0; i < 4; i++) {                        // the last four chords, the newest on the right; one clicked is held
    const j = 3 - i, key = sh.hist[j], hx = x + i * 57;
    if (key === undefined) { rect(hx, y + 120, 55, 15, OFF); continue; }
    const hc = sh.name(key), now = sh.back === j;
    const over = hit(hx, y + 120, 55, 15, { tip: hc.words.toUpperCase() + (j ? ", " + j + " BACK. Click to hold it" : ", the newest") + (sh.back === j && j ? ". Click again to follow the playing" : ""),
      click: () => { setInt(dv, P(3), sh.back === j ? 0 : j); say(sh.back === j ? "HARMONOSCOPE FOLLOWS THE PLAYING." : hc.words.toUpperCase() + "."); } });
    rect(hx, y + 120, 55, 15, "#232837");
    if (now || over) box(hx, y + 120, 55, 15, INK);
    const sn = hc.shortn;
    htext(hx + ((55 - htw(sn)) >> 1), y + 124, sn, now ? INK : DIM);
  }
  const px = x + 235, py = y + 120, pov = hit(px, py, 15, 15, { tip: hold ? "HOLD is on: the last chord stays shown after the keys are let go, until the next. Click for off" : "HOLD is off: the chord clears when the notes end. Click for on",
    click: () => { setInt(dv, P(1), hold ? 0 : 1); say(hold ? "HOLD IS OFF." : "HOLD IS ON."); } });
  rect(px, py, 15, 15, hold ? c : OFF);
  if (pov) box(px, py, 15, 15, INK);
  PIN.forEach((row, r) => { for (let i = 0; i < 7; i++) if (row[i] === "#") rect(px + 4 + i, py + 3 + r, 1, 1, hold ? PAPER : c); });
}
// its large view: the chord taken apart (the ladder), three octaves of keys, the last ten chords as a progression
function drawHarmonoscopeBig(x, top, Wd, h, d) {
  const slot = d.at, m = mfxp[slot], P = (i) => m.get(i), dv = 18 + slot, c = MIDIC;
  if (!P(4)) return;
  const sh = hsShown(slot, m), ch = sh.c, f = val(P(0)), kn = hsKeyName();
  well(x, top, 330, 60, c);
  if (ch) { htext(x + 8, top + 6, ch.name, INK, 3); htext(x + 8, top + 34, ch.note.join(" "), DIM); htext(x + 8, top + 46, "SOLFEGE: " + ch.solf.join(" "), DIM); htext(x + 322 - htw(ch.roman), top + 34, ch.roman, ch.out ? ACC.warn : c); }
  else text(x + 8, top + 8, "PLAY A CHORD", GREY);
  text(x + 322 - tw("IN " + kn), top + 6, "IN " + kn, DIM);
  hit(x, top, 330, 60, { tip: ch ? hsInfo(ch, kn) : "Play a chord" });
  well(x, top + 64, 330, 82, GREY);
  hsKeys(x + 6, top + 68, 36, 71, 15, 52, sh, tcol(sel.t), true);
  well(x + 336, top, Math.max(180, Wd - 342), 146, GREY);
  text(x + 342, top + 4, "THE LADDER", DIM);
  if (ch) {
    const order = ch.pc.map((pc, i) => { const dd = ch.deg[i], n = dd === "R" ? 1 : parseInt(dd.replace(/[♭♯]/g, ""), 10), s = (pc - ch.root + 12) % 12; return { i, s: n >= 9 ? s + 12 : s }; }).sort((a, b) => a.s - b.s);
    order.slice(0, 6).forEach((o, k) => {
      const yy = top + 14 + k * 22, out = !sh.ivs.includes(((ch.pc[o.i] - sh.root) % 12 + 12) % 12);
      rect(x + 340, yy, Math.max(172, Wd - 350), 20, "#141824");
      htext(x + 346, yy + 4, ch.deg[o.i], out ? ACC.warn : c, 2);
      htext(x + 392, yy + 3, ch.note[o.i], INK); text(x + 422, yy + 3, "+" + o.s + " SEMITONES", DIM);
      text(x + 392, yy + 12, IVNAME[ch.deg[o.i]] || "", DIM); text(x + 336 + Math.max(180, Wd - 342) - 10 - tw(ch.solf[o.i]), yy + 3, ch.solf[o.i], DIM);
    });
  }
  text(x, top + 150, "PROGRESSION", DIM);
  for (let i = 0; i < 10; i++) {
    const j = 9 - i, key = sh.hist[j], hx = x + i * 55;
    rect(hx, top + 160, 51, 34, OFF);
    if (key === undefined) continue;
    const hc = sh.name(key), now = sh.back === j;
    hit(hx, top + 160, 51, 34, { tip: hc.words.toUpperCase() + ". Click to hold it", click: () => setInt(dv, P(3), sh.back === j ? 0 : j) });
    if (now) box(hx, top + 160, 51, 34, INK);
    const rn = hc.out ? "out" : hc.roman.replace(/maj7♯11|maj7|♯11/g, "");
    htext(hx + ((51 - htw(rn)) >> 1), top + 164, rn, hc.out ? ACC.warn : c);
    htext(hx + ((51 - htw(hc.shortn)) >> 1), top + 178, hc.shortn, now ? INK : DIM);
  }
  segBar(x, top + 200, [62, 62, 62, 62, 62], HS_FMT, f, HS_FMTW.map((w) => "Show " + w), (i) => setInt(dv, P(0), i));
  const hold = val(P(1)) === 1, px = x + 315, py = top + 198;
  hit(px, py, 15, 15, { tip: hold ? "HOLD is on. Click for off" : "HOLD is off. Click for on", click: () => setInt(dv, P(1), hold ? 0 : 1) });
  rect(px, py, 15, 15, hold ? c : OFF);
  PIN.forEach((row, r) => { for (let i = 0; i < 7; i++) if (row[i] === "#") rect(px + 4 + i, py + 3 + r, 1, 1, hold ? PAPER : c); });
}
// RANDOM NOTE (2.5): the cloud of notes a note may become, the ones sounding lit
function drawRandomNote(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, z = zView(mfxSlot(dv));
  if (!P(9)) return;
  well(x, y, 126, 52, c);      // (126 wide: 11.9)
  const nd = val(P(0)), nu = val(P(1)), od = val(P(2)), ou = val(P(3)), cx = x + 63, cy = y + 26;
  const sx = 4, sy = Math.min(4, 22 / Math.max(1, od + ou)), bw = Math.max(2, (nd + nu) * sx), bh = Math.max(2, Math.round((od + ou) * sy * 2));
  const by0 = cy - Math.round(ou * sy * 2);
  box(cx - nd * sx - 2, by0 - 2, bw + 5, bh + 5, fade(c, 0.5));
  for (let i = 0; i < 18; i++) { const u = ((i * 7919) % 97) / 97, v = ((i * 104729) % 89) / 89; rect(cx - nd * sx + Math.round(u * bw), by0 + Math.round(v * bh), 2, 2, fade(c, 0.7)); }
  rect(cx - 1, cy - 1, 3, 3, INK);
  for (let i = 0; z && i < z[0]; i++) { const off = (z[1 + 2 * i] << 24) >> 24, oc = Math.round(off / 12), st = off - 12 * oc; rect(cx + st * sx - 1, cy - Math.round(oc * sy * 2) - 1, 4, 4, INK); }
  hit(x, y, 126, 52, { tip: "RANDOM NOTE: the box is how far a note may move, semitones across and octaves up and down; a dot lights for each note it is sounding" });
  // the six knobs (11.9, 11.14): NOTE, OCT and VEL are the upper ends, worded with the lower; DELAY is its upper end
  const span = (lo, hi) => { const a = P(lo).text.replace(/ ST$/, ""), b = P(hi).text.replace(/ ST$/, ""); return (a.startsWith("-") || a === "0" ? a : "-" + a) + " " + (b.startsWith("+") || b === "0" ? b : "+" + b); };
  knobCell(dv, { ...P(1), text: span(0, 1) }, x, y + 58, "NOTE", 38); knobCell(dv, { ...P(3), text: span(2, 3) }, x + 38, y + 58, "OCT", 38); knobCell(dv, { ...P(5), text: span(4, 5) }, x + 76, y + 58, "VEL", 38);
  knobCell(dv, P(6), x, y + 96, "LENGTH", 38); knobCell(dv, P(8), x + 38, y + 96, "DELAY", 38); knobCell(dv, P(9), x + 76, y + 96, "CHANCE", 38);
  moreBox(dv, x + 135, y + 3, [[P(0), "NOTE -"], [P(2), "OCT -"], [P(4), "VEL -"], [P(7), "DELAY FROM"]]);      // (MORE: the lower ends, 11.14)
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
