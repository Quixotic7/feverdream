// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let vsScale = null;      // a slider's scale, where it is not the plain one: [sections, lines in each] (QUARTET's envelopes: 7 of 4, as the instrument's own panel)
// The patch side, in the chain (FLIP), as mock-up 10b draws it (11.10): a module a titled box in its colour, its rows'
// names by its columns' heads (PM's names), a socket where a row meets a column, an output's name on a filled chip;
// ATTENUATORS a row each with its AMT knob, IN, CV, OUT; the dotted lines for what is joined inside; the cables ropes
const QPM = [      // [title, colour, rows [name, out], heads [name, out | "knob"], skip "r.c", the point at (row, col): [out, id] or a value id for a knob]
  ["KEYS", "#9aa1b5", [["PITCH", 1], ["GATE", 1], ["VEL", 1], ["PRESS", 1]], [["", 0]], [], (r) => [1, 1 + r]],
  ["LFO 1", "#9b7bff", [["RATE", 0], ["SYNC", 0], ["WAVE", 1], ["S&H", 1], ["NOISE", 1]], [["", 0]], [], (r) => r < 2 ? [0, 1 + r] : [1, 3 + r]],
  ["OSCILLATORS", "#2cc6d2", [["PITCH", 0], ["LIN FM", 0], ["PWM", 0], ["WAVE", 1]], [["1", 0], ["2", 0], ["3", 0], ["4", 0]], [], (r, c) => r < 3 ? [0, 3 + 3 * c + r] : [1, 8 + c]],
  ["MIXER", "#4bd26b", [["OSC 1", 0], ["OSC 2", 0], ["OSC 3", 0], ["OSC 4", 0], ["NOISE", 0]], [["IN", 0], ["OUT", 1]], ["1.1", "2.1", "3.1", "4.1"], (r, c) => c ? [1, 12] : [0, 15 + r]],
  ["FILTERS", "#f07a28", [["IN", 0], ["CUT", 0], ["AMT", 0], ["OUT", 1]], [["1", 0], ["2", 0]], ["2.1"], (r, c) => r === 0 ? [0, 20 + c] : r === 1 ? [0, 22 + c] : r === 2 ? [0, 24] : [1, 13 + c]],
  ["ENVELOPES", "#f2d22e", [["TRIG", 0], ["ENV", 1], ["END", 1]], [["FILT", 0], ["AMP", 0]], [], (r, c) => r === 0 ? [0, 25 + c] : [1, 15 + 2 * c + (r - 1)]],
  ["OUTPUT", "#4bd26b", [["IN", 0], ["CV", 0]], [["1", 0], ["2", 0]], [], (r, c) => [0, 27 + 2 * r + c]],
  ["DELAY", "#f25fa7", [["IN", 0], ["TIME", 0], ["FB", 0], ["MIX", 0]], [["1", 0], ["2", 0]], ["3.1"], (r, c) => r === 3 ? [0, 37] : [0, 31 + 2 * r + c]],
  ["ATTENUATORS", "#9b7bff", [["ATT 1", 0], ["ATT 2", 0], ["ATT 3", 0]], [["AMT", "knob"], ["IN", 0], ["CV", 0], ["OUT", 1]], [], (r, c) => c === 0 ? 47 + r : c === 1 ? [0, 38 + 2 * r] : c === 2 ? [0, 39 + 2 * r] : [1, 19 + r]],
  ["LFO 2", "#9b7bff", [["RATE", 0], ["TRI", 1], ["SQR", 1]], [["", 0]], [], (r) => r === 0 ? [0, 44] : [1, 21 + r]]];
function drawQuartetBack(x0, y0) {
  const P = (i) => par.get(i), pts = [], rs = 19, cs0 = 22, top = 33, hd = 15, gap = 16, sw = 7, hh = 128;
  let x = x0;
  const lab = (lx, ly, t, out) => { if (!t) return; if (out) { fillr(lx - 2, ly - 1, tw(t) + 4, 9, DIM); text(lx, ly, t, PAPER); } else text(lx, ly, t, DIM); };
  const knobs = [];
  for (const [title, col, rows, heads, skip, at] of QPM) {
    const lw = Math.max(...rows.map((r) => tw(r[0]))), gx = x + lw + 6, cs = Math.max(cs0, Math.max(...heads.map((h) => tw(h[0]))) + 6);
    const w = Math.max(lw + 6 + heads.length * cs - (cs - sw), tw(title) + 2);
    section(x, y0, w, title, col, hh);
    const cx0 = heads.map((_, i) => gx + i * cs + (sw >> 1));
    heads.forEach(([hn, ho], i) => lab(cx0[i] - (tw(hn) >> 1), y0 + hd, hn, ho === 1));
    rows.forEach(([rn, ro], r) => {
      const cy = y0 + top + r * rs;
      lab(x, cy - 3, rn, ro === 1);
      heads.forEach(([hn, ho], c) => {
        if (skip.includes(r + "." + c)) return;
        const a = at(r, c);
        if (ho === "knob") { knobs.push([a, cx0[c], cy, col]); return; }
        pts.push({ key: (a[0] ? "o" : "i") + a[1], out: !!a[0], id: a[1], x: cx0[c], y: cy, label: "", mod: title });
      });
    });
    x += w + gap;
  }
  { const at = new Map(pts.map((p) => [p.key, p]));         // what is joined inside with nothing plugged in: dotted (QJOIN, 11.10)
    for (const [o, i] of qtJoins(val(P(22)), val(P(33)) === 1)) { const A = at.get("o" + o), B = at.get("i" + i); if (!A || !B) continue;
      const n = Math.max(2, Math.floor(Math.max(Math.abs(B.x - A.x), Math.abs(B.y - A.y)) / 3)); for (let k = 1; k < n; k++) rect(Math.round(A.x + (B.x - A.x) * k / n), Math.round(A.y + (B.y - A.y) * k / n), 1, 1, GREY); } }
  qtPatch("back", pts, clip, y0 + hh - 4);
  for (const [id, kx, ky, col] of knobs) { inkTo(col); rect(kx - 7, ky - 7, 15, 15, PAPER); const p = P(id); if (p) { turn(2, p, kx - 7, ky - 7, 15, 15, p.label); knob(kx - 6, ky - 6, p.v, col, 13); } }
  return y0 + hh;
}
// ---- QUARTET expanded (docs/DEVICES-PLAN.md 9.10 to 9.17; picture docs/mockups/20-quartet-panel.png): the whole
// instrument on one face, module by module in the order and places of the hardware it is modelled on, each with its
// points at the top, a picture of what it does and its controls under that; under the modules the strip marked BACK
// (9.13); under that the cables in use, a chip each. Places are the picture's, in dots from each module's corner.
// One row, scrolled sideways when the page is narrower (the lead, 9.10 and 9.14).
const QMH = 302, QBACK = -55, QTOP = 57, QCHIP = 364;  // (the BACK strip above the modules, the owner, 7 December 2026: QBACK from the modules' top; QTOP, where they begin)              // a module's height; where the BACK strip and the chips begin, from the top
const QMOD = [                                          // [name, colour, x, width]
  ["KEYS", "#8b8fa3", 0, 112], ["ARP / SEQ", "#f2d22e", 116, 114], ["LFO 1", "#9b7bff", 233, 109], ["UTILITIES", "#8b8fa3", 346, 83],
  ["OSCILLATORS", "#2cc6d2", 432, 262], ["MIXER", "#4bd26b", 697, 121], ["FILTERS", "#f07a28", 823, 152], ["UTILITIES", "#8b8fa3", 980, 83],
  ["ENVELOPES", "#f2d22e", 1067, 213], ["DELAY", "#f25fa7", 1284, 113], ["OUTPUT", "#4bd26b", 1401, 72]];      // (KEYS 112 wide for its three square keys: the owner, 7 December 2026)
const QBK = [["FINE TUNE", "#8b8fa3", 35, 68], ["AUDIO", "#4bd26b", 108, 148], ["DELAY", "#f25fa7", 261, 194], ["KEYBOARD", "#8b8fa3", 459, 287], ["ARP / SEQ", "#f2d22e", 751, 194]];
const QO_MULT = 34, QI_MULT = 51;                       // (core/quartet.h: the MULTs' points, as outputs and as inputs)
const qtWheel = { bend: 0.5, mod: 0 };                  // the KEYS wheels as last moved here (they are the track's, 9.17 #11)
let qtTaps = [], qtTapTempo = [], qtSyncDown = 0;
let qtSyncWas = false;                                  // SYNC as it was before a run of taps on SYNC / TAP
const qtMultOf = (out, id) => out ? (id >= QO_MULT && id < QO_MULT + 8 ? (id - QO_MULT) >> 2 : -1) : (id >= QI_MULT && id < QI_MULT + 8 ? (id - QI_MULT) >> 2 : -1);
const qtSelfFeed = (src, dst) => qtMultOf(true, src) >= 0 && qtMultOf(true, src) === qtMultOf(false, dst);      // a MULT cannot feed itself (9.17 #10)
function qtKeys(dv, p, x, y, w, words, col, at = (i) => i, n = words.length) {   // a row of keys, the one in use lit (MODE, DIRECTION, OCT / BANK, SEQUENCE)
  if (!p) return;
  const kw = Math.floor((w - (n - 1) * 2) / n), cur = val(p);
  words.forEach((wd, i) => button(x + i * (kw + 2), y, kw, 11, wd, cur === at(i), { tip: p.label + ": " + wd + (cur === at(i) ? ", as it is" : ". Click for it") + helpOf(p),
    click: () => { setPar(dv, p, (at(i) - p.min) / Math.max(1, p.max - p.min)); say(p.label.replace(" / ", " OR ") + " " + wd + "."); }, menu: pmenu(dv, p) }, col));
}
function qtPop(dv, p, x, y, w, words, col, title) {    // a value as a coloured chip with its list under a click (MODE, VCA MODE, VOICES)
  if (!p) return;
  const cur = val(p) - p.min, over = hit(x, y, w, 9, { tip: title + ": " + words[cur] + ". Click for the list" + helpOf(p), click: () => openMenu(x, y + 10, title,
    words.map((wd, i) => ({ label: wd, on: i === cur, tip: title + ": " + wd, pick: () => { setPar(dv, p, i / Math.max(1, p.max - p.min)); say(title + " " + wd + "."); } }))), menu: pmenu(dv, p) });
  fillr(x, y, w, 9, over ? INK : col); text(x + 3, y + 1, words[cur] || "", PAPER); lockSign(p, x + w - 4, y, true);
  for (let k = 0; k < 3; k++) rect(x + w - 8 + k, y + 3 + k, 5 - 2 * k, 1, PAPER);      // its little arrow
}
function qtWell(x, y, w, h, col) { fillr(x, y, w, h, WELL); box(x, y, w, h, col); }
function qtWheelBar(x, y, h, label, key, a, spring) {    // KEYS PITCH and MOD: the track's own wheels, shown and dragged (9.17 #11); PITCH springs back
  const v = qtWheel[key], over = hit(x - 8, y, 16, h, { tip: label + " wheel of the track: " + Math.round(v * 100) + "%. Drag up or down" + (spring ? "; let go, it springs back to the middle" : ""),
    start: () => qtWheel[key], drag: (d, v0) => { qtWheel[key] = clamp(v0 - d.dy / h); send("w_expr", sel.t, a, qtWheel[key]); },
    end: () => { if (spring) { qtWheel[key] = 0.5; send("w_expr", sel.t, a, 0.5); } } });
  fillr(x - 8, y, 16, h, WELL); box(x - 8, y, 16, h, over ? INK : GREY);
  for (let k = 1; k < h / 6; k++) rect(x - 5, y + k * 6, 10, 1, fade(GREY, 0.5));
  const hy = y + 2 + Math.round((1 - v) * (h - 8));
  fillr(x - 6, hy, 12, 5, over ? tcol(sel.t) : INK); rect(x - 4, hy + 2, 8, 1, PAPER);
  text(x - (tw(label) >> 1), y + h + 5, label, DIM);
}
function qtTap(t) {                                     // KEYS TAP: three or more taps in a row set the project's tempo, one step of undo (the lead, 9.17 #13)
  const now = performance.now();
  qtTapTempo = qtTapTempo.filter((s) => now - s < 2000);
  if (qtTapTempo.length && now - qtTapTempo[qtTapTempo.length - 1] > 2000) qtTapTempo = [];
  qtTapTempo.push(now);
  if (qtTapTempo.length < 3) return say("TAP " + qtTapTempo.length + ".");
  const gaps = qtTapTempo.slice(1).map((s, i) => s - qtTapTempo[i]), bpm = Math.max(20, Math.min(300, 60000 / (gaps.reduce((a, b) => a + b, 0) / gaps.length)));
  send(qtTapTempo.length === 3 ? "w_bpmtap" : "w_bpm", Math.round(bpm * 10) / 10);
  say("TEMPO " + Math.round(bpm) + ".");
}
function qtDelayTap(P) {                                // DELAY SYNC / TAP, a quick click: three or more set TIME from their spacing (9.17 #6)
  const now = performance.now();
  if (qtTaps.length && now - qtTaps[qtTaps.length - 1] > 2000) qtTaps = [];
  qtTaps.push(now);
  if (qtTaps.length < 3) return say("TAP " + qtTaps.length + ".");
  const gaps = qtTaps.slice(1).map((s, i) => s - qtTaps[i]), ms = gaps.reduce((a, b) => a + b, 0) / gaps.length, tp = P(39);
  if (val(P(43))) {                                     // with SYNC, the division nearest the taps at this tempo
    const beat = 60000 / (S.state[1] || 120), DIV = [0.125, 0.25, 1 / 3, 0.5, 2 / 3, 1, 2, 4];
    let best = 0; DIV.forEach((d, i) => { if (Math.abs(Math.log(d * beat / ms)) < Math.abs(Math.log(DIV[best] * beat / ms))) best = i; });
    setPar(2, tp, (best + 0.5) / 8); say("DELAY TIME " + qtDiv((best + 0.5) / 8) + ", FROM THE TAPS.");
  } else { const v = clamp(Math.log(Math.max(20, Math.min(1000, ms)) / 20) / Math.log(50)); setPar(2, tp, v); say("DELAY TIME " + Math.round(ms) + " MILLISECONDS, FROM THE TAPS."); }
}
// QUARTET's LFO 1 shapes as the instrument's own (the owner, 7 December 2026): SINE, SAW rising, RAMP falling, SQR, STEPPED
// and RANDOM (its sample and hold held, or glided to); for the pictures, a made-up random line that keeps still
const qtRnd = (n) => { const x = Math.sin(n * 12.9898) * 43758.5453; return (x - Math.floor(x)) * 2 - 1; };
// where LFO 1's playhead is across its picture's three cycles: the engine gives the phase in one, the page counts the wraps
let qtLfoN = 0, qtLfoLast = 0;
function qtLfoAt(ph) {
  const f = fr(ph);
  if (f < qtLfoLast - 0.5) qtLfoN = (qtLfoN + 1) % 3;
  qtLfoLast = f;
  return (qtLfoN + f) / 3;
}
function qtLfo(lw, u) {
  const q = fr(u), n = Math.floor(u);
  return lw === 0 ? Math.sin(TAU * q) : lw === 1 ? 2 * q - 1 : lw === 2 ? 1 - 2 * q : lw === 3 ? (q < 0.5 ? 1 : -1) : lw === 4 ? qtRnd(n) : qtRnd(n - 1) + (qtRnd(n) - qtRnd(n - 1)) * q * q * (3 - 2 * q);
}
function qtPanel(x0, y0, pts) {
  const P = (i) => par.get(i), L = S.live, t = sel.t, now = performance.now();
  const pt = (bx, out, id, rx, ry, label, mod, twin) => pts.push({ key: (out ? "o" : "i") + id, out, id, x: Math.round(bx + rx), y: Math.round(y0 + ry), label, mod, twin });
  const K = (bx, id, cx, ly, label, n = 17, cw = 44) => { cw = Math.max(cw, tw(label) + 3); knobCell(2, P(id), Math.round(bx + cx - cw / 2), Math.round(y0 + ly - 3), label, cw, "", n); };     // (as wide as its word: no label cut)
  const lab = (bx, cx, cy, s, c = DIM) => text(Math.round(bx + cx - (tw(s) >> 1)), Math.round(y0 + cy - 3), s, c);
  const mult = (bx, m, name) => {                       // a MULT: four joined points, each an input and an output at once (9.17 #10)
    const xy = [[26.5, 26], [56.5, 26], [26.5, 52.5], [56.5, 52.5]];
    rect(bx + 27, y0 + 26, 30, 1, GREY); rect(bx + 27, y0 + 52, 30, 1, GREY); rect(bx + 26, y0 + 26, 1, 27, GREY); rect(bx + 56, y0 + 26, 1, 27, GREY);
    xy.forEach(([rx, ry], j) => { const nm = name + " " + "ABCD"[j]; pt(bx, false, QI_MULT + 4 * m + j, rx, ry, "", nm, "o" + (QO_MULT + 4 * m + j)); pt(bx, true, QO_MULT + 4 * m + j, rx, ry, "", nm, "i" + (QI_MULT + 4 * m + j)); });
    lab(bx, 41.5, 64.5, "MULT");
  };
  const atten = (bx, k, ly) => {                        // an attenuator: its knob, IN and OUT side by side, CV under
    K(bx, 47 + k, 40.5, ly, "ATTEN " + (k + 1));
    pt(bx, false, 38 + 2 * k, 25.5, ly + 48, "IN", "ATTEN " + (k + 1)); pt(bx, true, 19 + k, 57.5, ly + 48, "OUT", "ATTEN " + (k + 1)); pt(bx, false, 39 + 2 * k, 41.5, ly + 72, "CV", "ATTEN " + (k + 1));
  };
  const sq = (bx, cx, ry, label, on, o, col) => {      // a square key centred at cx, its word under it: filled while on or pressed (the owner, 7 December 2026: the instrument's own keys)
    const x = Math.round(bx + cx - 6), y = Math.round(y0 + ry), over = hit(x - 3, y - 2, 18, 26, o);
    fillr(x, y, 12, 12, on || (over && drag) ? col : WELL); box(x, y, 12, 12, over ? INK : col);
    text(Math.round(bx + cx - (tw(label) >> 1)), y + 15, label, over ? INK : col);
    if (o && o.menu && o.menu.par) lockSign(o.menu.par, x + 14, y);      // (beside the square: its lock, 167)
    return over;
  };
  const key = (bx, rx, ry, w, h, label, on, tip, click, col, menu) => button(Math.round(bx + rx), Math.round(y0 + ry), w, h, label, on, { tip, click, menu }, col);
  const toggle = (bx, id, rx, ry, w, h, label, col, words) => { const p = P(id); if (!p) return; const on = !!val(p);
    key(bx, rx, ry, w, h, label, on, p.label + (on ? ": on. Click for off" : ": off. Click for on") + helpOf(p), () => { setPar(2, p, on ? 0 : 1); say(words + (on ? " OFF." : " ON.")); }, col, pmenu(2, p)); };
  QMOD.forEach(([name, col, rx, w]) => section(x0 + rx + 3, y0 + 3, w - 6, name, col, QMH - 4));
  const X = (i) => x0 + QMOD[i][2];
  { // KEYS: GLIDE; PLAY, HOLD and TAP (ARP / SEQ's keys); the track's PITCH and MOD wheels
    const bx = X(0), col = QMOD[0][1];
    inkTo(col); { const gp = P(45); if (gp) knobCell(2, gp.v > 0 ? gp : { ...gp, text: "OFF" }, bx + 2, y0 + 19, "GLIDE", 34, "", 11); }      // (at nothing, OFF: as the picture words it)
    { const sw = (id, cx, l, words) => { const p = P(id); if (!p) return; const on = !!val(p);      // PLAY and HOLD: each a square key that stays lit while on
        sq(bx, cx, 24, l, on, { tip: p.label + (on ? ": on. Click for off" : ": off. Click for on") + helpOf(p), click: () => { setPar(2, p, on ? 0 : 1); say(words + (on ? " OFF." : " ON.")); }, menu: pmenu(2, p) }, "#9b7bff"); };
      sw(104, 46, "PLAY", "ARP / SEQ PLAY"); sw(105, 72, "HOLD", "HOLD");
      sq(bx, 98, 24, "TAP", false, { tip: "TAP: three or more taps in a row set the project's tempo", click: () => qtTap(t) }, "#9b7bff"); }
    qtWheelBar(bx + 36, y0 + 72, 149, "PITCH", "bend", 1, true); qtWheelBar(bx + 76, y0 + 72, 149, "MOD", "mod", 2, false);
  }
  { // ARP / SEQ (9.12): its points, RATE / DIV and its light, MODE, DIRECTION, OCT / BANK, SEQUENCE, and REST, TIE, RATCHET
    const bx = X(1), col = QMOD[1][1]; inkTo(col);
    pt(bx, false, 47, 22.5, 29.5, "RATE IN", "ARP / SEQ"); pt(bx, true, 30, 90, 29.5, "CV", "ARP / SEQ");
    pt(bx, true, 31, 39, 57.5, "VEL", "ARP / SEQ"); pt(bx, true, 32, 74, 57.5, "GATE", "ARP / SEQ");
    K(bx, 106, 56.5, 86, "RATE / DIV", 23, 64);
    { const dv = [0.125, 0.25, 1 / 3, 0.5, 2 / 3, 1, 2, 4][val(P(106)) | 0] || 0.25, ph = fr(now / 1000 * (S.state[1] || 120) / 60 / dv);      // its light blinks with it (9.12)
      rect(bx + 83, y0 + 105, 3, 3, val(P(104)) && ph < 0.5 ? col : GREY); }
    text(bx + 5, y0 + 138, "MODE", DIM); qtKeys(2, P(107), bx + 5, y0 + 148, 104, ["ARP", "SEQ", "REC"], col);
    text(bx + 5, y0 + 166, "DIRECTION", DIM); qtKeys(2, P(108), bx + 5, y0 + 176, 104, ["ORD", "FW/BW", "RND"], col);
    text(bx + 5, y0 + 194, "OCT / BANK", DIM); qtKeys(2, P(109), bx + 5, y0 + 204, 104, ["1", "2", "3"], col, (i) => i + 1);
    text(bx + 5, y0 + 222, "SEQUENCE", DIM); qtKeys(2, P(110), bx + 5, y0 + 232, 104, ["1", "2", "3", "4"], col, (i) => i + 1);
    [["REST", 19, 1], ["TIE", 53, 2], ["RATCHET", 90, 3]].forEach(([l, cx, a]) => {      // REC's keys (9.12): three square keys, lit while pressed
      const rec = val(P(107)) === 2;
      sq(bx, cx, 262, l, false, { tip: l + (a === 1 ? ": a silent step put in" : a === 2 ? ": the last step lasts a step more" : ": the last step played once more in its step, 1 to 4") + (rec ? "" : ". MODE must be at REC"),
        click: () => { if (!rec) return say("MODE IS NOT REC: " + l + " PUTS STEPS IN WHILE REC IS LIT."); send("w_qtseq", t, a); say(l + "."); } }, col);
    });
  }
  { // LFO 1, laid out as the instrument's own MODULATION section (the owner, 7 December 2026): RATE IN and NOISE; SYNC,
    // S&H and WAVE; RATE large with its light; its wave moving; WAVE and PITCH; PITCH MOD ASSIGN; CUTOFF and PULSE W
    const bx = X(2), col = QMOD[2][1]; inkTo(col);
    pt(bx, false, 1, 30, 27.5, "RATE", "LFO 1"); pt(bx, true, 7, 80, 27.5, "NOISE", "LFO 1");
    pt(bx, false, 2, 19.5, 54, "SYNC", "LFO 1"); pt(bx, true, 6, 54.5, 54, "S&H", "LFO 1"); pt(bx, true, 5, 89.5, 54, "WAVE", "LFO 1");
    const lw = val(P(35)), ph = L && L.length > 34 && L[34] >= 0 ? L[34] : lfoPh(0, 0.05 * Math.pow(2000, P(34).v)) % 1;
    K(bx, 34, 54.5, 82, "RATE", 23, 60);
    rect(bx + 53, y0 + 124, 3, 3, fr(ph) < 0.5 ? col : GREY);       // its light, blinking at its rate
    const lf = (u) => qtLfo(lw, u);
    qtWell(bx + 3, y0 + 131, 103, 22, col); plot(bx + 5, y0 + 133, 99, 18, (u) => lf(u * 3) * 0.85, col);
    rect(bx + 5 + Math.round(qtLfoAt(ph) * 98), y0 + 132, 1, 20, INK);
    K(bx, 35, 30, 162, "WAVE"); K(bx, 36, 80, 162, "PITCH");
    text(bx + 5, y0 + 206, "PITCH TO", DIM); if (P(111)) qtKeys(2, P(111), bx + 5, y0 + 216, 99, ["1&3", "ALL", "2&4"], col);
    K(bx, 37, 30, 242, "CUTOFF"); K(bx, 102, 80, 242, "PULSE W");
  }
  { const bx = X(3); inkTo(QMOD[3][1]); mult(bx, 0, "MULT 1"); atten(bx, 0, 82); atten(bx, 1, 186); }
  { // OSCILLATORS: four columns, each its points, its wave, OCTAVE, FREQ and SYNC (2 to 4) or SYNC ENABLE (1), and WAVE
    const bx = X(4), col = QMOD[4][1]; inkTo(col);
    for (let k = 1; k < 4; k++) rect(bx + 3 + 64 * k, y0 + 14, 1, 282, fade(col, 0.3));
    for (let k = 0; k < 4; k++) {
      const cx = 64 * k, m = "OSCILLATOR " + (k + 1);
      lab(bx, cx + 35, 17, String(k + 1), col);
      pt(bx, false, 3 + 3 * k, cx + 19.5, 27.5, "PITCH", m); pt(bx, true, 8 + k, cx + 51.5, 27.5, "WAVE", m);
      pt(bx, false, 5 + 3 * k, cx + 19.5, 54, "PWM", m); pt(bx, false, 4 + 3 * k, cx + 51.5, 54, "FM", m);
      qtWell(bx + cx + 8, y0 + 106, 55, 25, col); qtWave(bx + cx + 10, y0 + 108, 51, 21, val(P(k)), val(P(4 + k)), col);
      K(bx, 4 + k, cx + 35, 145, "OCTAVE");
      if (k) {
        K(bx, 7 + k, cx + 35, 195, "FREQ");
        text(bx + cx + 24, y0 + 238, k + "<", DIM);
        toggle(bx, 10 + k, cx + 34, 236, 20, 9, "SYN", col, "OSCILLATOR " + (k + 1) + " SYNC TO " + k);
      } else {
        lab(bx, 35, 195, "SYNC"); lab(bx, 35, 204, "ENABLE");
        const p = P(101), on = p && !!val(p);
        if (p) key(bx, 18, 214, 35, 16, on ? "ON" : "OFF", on, "SYNC ENABLE: " + (on ? "on, the three syncs act as set. Click for off: none acts, each keeps its setting" : "off: none of the three syncs acts. Click for on"), () => { setPar(2, p, on ? 0 : 1); say("SYNC ENABLE " + (on ? "OFF." : "ON.")); }, col, pmenu(2, p));
      }
      K(bx, k, cx + 35, 255.5, "WAVE");
    }
  }
  { // MIXER: its points, its five levels as bars, NOISE and the four oscillators
    const bx = X(5), col = QMOD[5][1]; inkTo(col);
    pt(bx, false, 19, 17, 41, "NOISE", "MIXER"); pt(bx, false, 15, 45.5, 27.5, "1", "MIXER"); pt(bx, false, 16, 75.5, 27.5, "2", "MIXER");
    pt(bx, false, 17, 45.5, 54, "3", "MIXER"); pt(bx, false, 18, 75.5, 54, "4", "MIXER"); pt(bx, true, 12, 103, 41, "OUT", "MIXER");
    qtWell(bx + 3, y0 + 106, 115, 25, col);
    [14, 15, 16, 17, 18].forEach((id, i) => { const v = P(id).v, hh = Math.max(1, Math.round(v * 19)); fillr(bx + 9 + i * 22, y0 + 128 - hh, 15, hh, i === 0 ? "#f07a28" : i < 4 ? col : fade(col, 0.5)); });
    K(bx, 18, 59.5, 145, "NOISE"); K(bx, 14, 33.5, 195, "OSC 1"); K(bx, 15, 85.5, 195, "OSC 2"); K(bx, 16, 33.5, 255.5, "OSC 3"); K(bx, 17, 85.5, 255.5, "OSC 4");
  }
  { // FILTERS: its points, the two filters' curves as MODE joins them (9.17 #1), CUTOFF, RES 1 and RES 2, MODE, SPACING, KEY TRK, ENV AMT
    const bx = X(6), col = QMOD[6][1]; inkTo(col);
    pt(bx, false, 20, 20, 27.5, "IN 1", "FILTERS"); pt(bx, false, 21, 57.5, 27.5, "IN 2", "FILTERS"); pt(bx, true, 13, 94, 27.5, "OUT 1", "FILTERS"); pt(bx, true, 14, 126.5, 27.5, "OUT 2", "FILTERS");
    pt(bx, false, 22, 38.5, 54, "CUT 1", "FILTERS"); pt(bx, false, 23, 76, 54, "CUT 2", "FILTERS"); pt(bx, false, 24, 112.5, 54, "ENV AMT", "FILTERS");
    const cut = P(19), mode = val(P(22)), c2 = L && L.length > 33 && L[32] >= 0 ? L[32] : L && L.length > 33 && L[33] >= 0 ? L[33] : cut.v, sp = (P(21).v * 2 - 1) * 3 / 10, c1 = c2 + sp, r1 = P(20).v, r2 = P(98) ? P(98).v : r1;
    const f1 = (u) => resp(u, c1, r1, mode === 2 ? 0 : 2), f2 = (u) => resp(u, c2, r2, 0);
    qtWell(bx + 3, y0 + 106, 146, 25, col);
    area(bx + 5, y0 + 108, 142, 21, (u) => mode === 0 ? Math.min(f1(u), f2(u)) : mode === 1 ? Math.max(f1(u), f2(u)) : f2(u), fade(col, 0.55));
    plot(bx + 5, y0 + 108, 142, 21, (u) => f1(u) * 2 - 1, col);
    K(bx, 19, 75, 141.5, "CUTOFF", 23, 56); K(bx, 20, 23.5, 161, "RES 1"); K(bx, 98, 126, 161, "RES 2");
    lab(bx, 75, 205, "MODE"); qtPop(2, P(22), bx + 26, y0 + 213, 100, ["SERIES HP/LP", "PARALLEL HP/LP", "STEREO LP/LP"], col, "FILTER MODE");
    K(bx, 21, 23.5, 239.5, "SPACING"); K(bx, 24, 75, 261.5, "KEY TRK"); K(bx, 23, 125, 239.5, "ENV AMT");
  }
  { const bx = X(7); inkTo(QMOD[7][1]); mult(bx, 1, "MULT 2"); atten(bx, 2, 82);       // the second UTILITIES: MULT 2, ATTEN 3, LFO 2
    K(bx, 38, 40.5, 186, "LFO 2 RATE", 17, 70);
    pt(bx, false, 44, 19, 233.5, "RATE", "LFO 2"); pt(bx, true, 23, 65.5, 233.5, "SQR", "LFO 2"); pt(bx, true, 22, 43.5, 260, "TRI", "LFO 2"); }
  { // ENVELOPES: FILTER and AMPLITUDE, each its points, its shape (its points dragged), ATTACK, DECAY, RELEASE and a SUSTAIN slider
    const bx = X(8), col = QMOD[8][1]; inkTo(col);
    rect(bx + 105, y0 + 14, 1, 282, fade(col, 0.3));
    [["FILTER", 25, 15, 16, 25, 0, [L && L[1], L && L[2]]], ["AMPLITUDE", 26, 17, 18, 29, 106, [L && L[3], L && L[4]]]].forEach(([nm, trg, eo, end, b0, ox, lv]) => {
      const m = nm + " ENVELOPE";
      lab(bx, ox + 52, 15.5, nm, col);
      pt(bx, false, trg, ox + 24.5, 29.5, "TRIG IN", m); pt(bx, true, eo, ox + 76, 29.5, "ENV OUT", m); pt(bx, true, end, ox + 50.5, 54, "END OUT", m);
      const ps = [b0, b0 + 1, b0 + 2, b0 + 3].map(P);
      qtWell(bx + ox + 3, y0 + 82, 98, 49, col); envPic(bx + ox + 4, y0 + 83, 96, 47, ps[0].v, ps[1].v, ps[2].v, ps[3].v, L && lv[0] !== undefined ? lv : null, 2, ps);
      K(bx, b0, ox + 29, 145, "ATTACK"); K(bx, b0 + 1, ox + 29, 195, "DECAY"); K(bx, b0 + 3, ox + 29, 255.5, "RELEASE");
      vsScale = [7, 4]; vslider(2, ps[2], bx + ox + 68, y0 + 142, 127, "SUSTAIN"); vsScale = null;      // (seven sections of four lines, as the instrument's own sliders are marked: the owner, 7 December 2026)
    });
  }
  { // DELAY: its points, its taps, TIME (a division with SYNC) and its light, SPACING, FEEDBACK, MIX, SYNC / TAP and PING PONG
    const bx = X(9), col = QMOD[9][1]; inkTo(col);
    pt(bx, false, 35, 10.5, 41, "FB", "DELAY"); pt(bx, false, 31, 38.5, 27.5, "IN 1", "DELAY"); pt(bx, false, 32, 74.5, 27.5, "IN 2", "DELAY"); pt(bx, false, 37, 102.5, 41, "MIX", "DELAY");
    pt(bx, false, 33, 38.5, 54, "TIME 1", "DELAY"); pt(bx, false, 34, 74.5, 54, "TIME 2", "DELAY");
    const w = 107, t1 = P(39).v, sp = P(40).v * 2 - 1, fb = P(41).v, mix = P(42).v, sy = !!val(P(43));
    qtWell(bx + 3, y0 + 79, w, 21, col);
    for (let side = 0; side < 2; side++) { const step = Math.max(4, (0.15 + 0.8 * t1) * (1 + (side ? sp : -sp) * 0.3) * (w - 6) / 3); for (let k = 1, a = 1; k * step < w - 4 && a > 0.05; k++, a *= fb) { const hh = Math.max(1, Math.round(16 * a * (0.3 + 0.7 * mix))); rect(bx + 5 + Math.round(k * step), y0 + 98 - hh, 2, hh, side ? "#f2d22e" : col); } }
    knobCell(2, sy ? { ...P(39), text: qtDiv(P(39).v) } : P(39), bx + 33, y0 + 106, "TIME", 44, "", 17);
    { const beat = 60000 / (S.state[1] || 120), ms = sy ? beat * [0.125, 0.25, 1 / 3, 0.5, 2 / 3, 1, 2, 4][Math.min(7, Math.floor(t1 * 7.99))] : 20 * Math.pow(50, t1);      // its light blinks at its time
      rect(bx + 90, y0 + 126, 3, 3, fr(now / ms) < 0.3 ? col : GREY); }
    K(bx, 40, 29.5, 157, "SPACING"); K(bx, 41, 82.5, 157, "FEEDBACK"); K(bx, 42, 55.5, 205, "MIX");
    { // SYNC / TAP, one key by the press terms (9.17 #6): a quick click a tap; held 300 ms, SYNC on or off. Lit while SYNC is on. Then PING PONG: two square keys (the owner, 7 December 2026)
      const p = P(43);
      sq(bx, 32, 258, "SYNC/TAP", sy, { tip: "SYNC / TAP: a click turns SYNC " + (sy ? "off" : "on") + ". Clicked three or more times in a row, quickly, it sets TIME by their spacing instead, and SYNC stays as it was",
        click: () => {                                  // (a click turns SYNC on or off; a second within a second makes it a run of taps: SYNC put back as it was before the run, and the taps time the delay: the owner, 7 December 2026)
          const t0 = performance.now(), run = t0 - qtSyncDown < 1000;
          if (!run) { qtSyncWas = sy; setPar(2, p, sy ? 0 : 1); say("DELAY SYNC " + (sy ? "OFF." : "ON: TIME IS A PART OF A BEAT.")); qtTaps = [t0]; }
          else { if (!!val(p) !== qtSyncWas) setPar(2, p, qtSyncWas ? 1 : 0); qtDelayTap(P); }
          qtSyncDown = t0;
        },
        menu: pmenu(2, p) }, col);
      const pp = P(100);
      if (pp) { const on = !!val(pp); sq(bx, 82, 258, "PING PONG", on, { tip: pp.label + (on ? ": on. Click for off" : ": off. Click for on") + helpOf(pp), click: () => { setPar(2, pp, on ? 0 : 1); say("PING PONG" + (on ? " OFF." : " ON.")); }, menu: pmenu(2, pp) }, col); }
    }
  }
  { // OUTPUT: its points, the level, VOLUME, VCA MODE, VOICES and MULTI TRIG
    const bx = X(10), col = QMOD[10][1]; inkTo(col);
    pt(bx, false, 27, 18.5, 27.5, "IN 1", "OUTPUT"); pt(bx, false, 28, 52, 27.5, "IN 2", "OUTPUT"); pt(bx, false, 29, 18.5, 54, "CV 1", "OUTPUT"); pt(bx, false, 30, 52, 54, "CV 2", "OUTPUT");
    qtWell(bx + 3, y0 + 79, 65, 21, col);
    { const lv = level(), n = 12; for (let r = 0; r < 2; r++) for (let i = 0; i < n; i++) rect(bx + 6 + i * 5, y0 + 83 + r * 7, 4, 5, i / n < lv ? (i >= n - 2 ? "#ef4b3f" : col) : OFF); }
    K(bx, 46, 35, 109.5, "VOLUME");
    lab(bx, 35, 147.5, "VCA MODE"); qtPop(2, P(33), bx + 5, y0 + 155, 61, ["AMP ENV", "SPLIT", "DRONE"], col, "VCA MODE");
    lab(bx, 35, 181.5, "VOICES"); qtPop(2, P(44), bx + 5, y0 + 189, 61, ["MONO", "DUO", "PARA"], "#9b7bff", "VOICES");
    toggle(bx, 99, 5, 238, 61, 13, "MULTI TRIG", col, "MULTI TRIG");
  }
  { // BACK (9.13): FINE TUNE, AUDIO, the delay's own, what the keyboard sends, and ARP / SEQ's clock
    const sy = y0 + QBACK, py = 27;
    text(x0 + 2, sy + 22, "BACK", DIM);
    QBK.forEach(([name, col, rx, w]) => section(x0 + rx + 3, sy + 3, w - 6, name, col, 47));
    const B = (i) => x0 + QBK[i][2], bp = (i, out, id, rx, label, mod) => pts.push({ key: (out ? "o" : "i") + id, out, id, x: Math.round(B(i) + rx), y: sy + py, label, mod });
    inkTo(QBK[0][1]); knobCell(2, P(103), B(0) + 12, sy + 13, " ", 44, "", 11, "FINE TUNE");
    bp(1, false, 46, 28, "INST IN", "AUDIO"); bp(1, true, 25, 74.5, "OUT L", "AUDIO"); bp(1, true, 26, 120.5, "OUT R", "AUDIO");
    bp(2, true, 27, 28, "OUT L", "DELAY"); bp(2, true, 28, 74, "OUT R", "DELAY"); bp(2, false, 45, 120, "SYNC", "DELAY"); bp(2, false, 36, 166, "FB 2", "DELAY");
    [[29, "EXP"], [24, "MOD WHL"], [1, "KB CV"], [3, "KB VEL"], [4, "PRESS"], [2, "KB GATE"]].forEach(([id, l], i) => bp(3, true, id, 29 + 46 * i, l, "KEYBOARD"));
    bp(4, false, 48, 28, "CLK IN", "ARP / SEQ"); bp(4, false, 49, 74, "ON/OFF", "ARP / SEQ"); bp(4, false, 50, 120, "RESET", "ARP / SEQ"); bp(4, true, 33, 166, "CLK OUT", "ARP / SEQ");
  }
}
// what the panel is, in the Info box (picture 20's own words)
const QT_PANEL_HELP = helpText("inst:quartet");        // web/js/help.js
  + "The modules stand where they stand on the instrument QUARTET is modelled on, its arpeggiator and sequencer first, with what is beside its keyboard in KEYS. The look is Feverdream's own.\n"
  + "Cables hang as ropes and swing as they are moved. With one in the hand, near a point that can take it the plug leaves the pointer and seats itself, and the point's ring lights. What lights is what is made.\n"
  + "Drag a rope's lowest point up or down for its depth. Drag either plug off its point to move it or pull it out.\n"
  + "The strip above the modules is the instrument's back: fine tune, the instrument input and the outputs to patch back in, the delay's own outputs, what the keyboard sends, and the clock of the arpeggiator.";
function drawQuartetBig(x, top, Wd, h) {
  const P = (i) => par.get(i);
  if (!P(110)) return;
  const need = QMOD[QMOD.length - 1][2] + QMOD[QMOD.length - 1][3] + 4, cs = qtCables(), view = { x, y: top, w: Wd, h };
  const was = clipTo(view);
  g.save(); g.beginPath(); g.rect(x, top, Wd, h); g.clip();
  const pts = [], x0 = panelScroll("quartet", x, top, Wd, h, need, QCHIP + 30, QT_PANEL_HELP), y0 = top + 2 - panelY.quartet;
  qtPanel(x0, y0 + QTOP, pts);      // (the modules under the BACK strip)
  { // the cables in use, a chip each: its colour, FROM > TO, its depth (dragged up and down); then what is in the hand
    let cx = x0, cy = y0 + QCHIP;
    cs.forEach((q) => {
      const nm = qtOutName(q.src) + " > " + qtInName(q.dst), dp = Math.round(q.depth * 100) + " %", cw = tw(nm) + tw(dp) + 18;
      if (cx + cw > x0 + need) cx = x0, cy += 14;
      const over = turn(2, q.p, cx, cy, cw, 11, "Cable " + (q.k + 1) + ", " + qtOutName(q.src) + " to " + qtInName(q.dst) + ": its depth. Drag up or down");
      fillr(cx, cy, cw, 11, over ? fade(QCOL[q.k & 7], 0.5) : OFF); rect(cx, cy, 2, 11, QCOL[q.k & 7]);
      text(cx + 5, cy + 2, nm, INK); text(cx + cw - tw(dp) - 4, cy + 2, dp, QCOL[q.k & 7]);
      cx += cw + 4;
    });
    if (qtHold && qtHold.view === "big") {
      const from = qtHold.k >= 0 ? cs.find((q) => q.k === qtHold.k) : null, a = qtHold.from ? +qtHold.from.slice(1) : 0;
      const w = from ? (qtHold.out ? "? > " + qtInName(from.dst) : qtOutName(from.src) + " > ?") : qtHold.out ? "? > " + qtInName(a) : qtOutName(a) + " > ?";
      text(cx + 6, cy + 2, "IN THE HAND: " + w.replace("?", qtHold.target ? (qtHold.target[0] === "o" ? qtOutName(+qtHold.target.slice(1)) : qtInName(+qtHold.target.slice(1))) : "?"), INK);
    }
  }
  qtPatch("big", pts, view, y0 + QTOP + QMH - 4);      // (the floor under the modules, the lowest panel: a cable to the BACK strip hangs free)
  g.restore(); clipTo(was);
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
function wvOscTo(o) { wvOsc = o; }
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
  const P = (i) => par.get(i), c = tcol(sel.t), V = S.wview, b = WVOFF(o), N = 12, sx = big ? 10 : 4, sy = big ? 9 : 2;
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
  const P = (i) => par.get(i), c = tcol(sel.t), k = val(P(o * 12)), nm = fitw(wvTabName(k), w - 34);
  const step = (d) => wvSetTab(o, (k + d + WVTAB.length) % WVTAB.length);
  button(x, y, 12, 11, "<", false, { tip: "The table before: " + wvTabName((k + WVTAB.length - 1) % WVTAB.length), click: () => step(-1) }, c);
  const over = hit(x + 14, y, w - 30, 11, { tip: "Oscillator " + "AB"[o] + "'s table, " + wvTabName(k) + ". Click to choose among all " + WVTAB.length + " in the large view; a sound file dropped here becomes its table",
    click: () => { wvOsc = o; if (bigKey !== "src") bigToggle("src"); } });
  fillr(x + 14, y, w - 30, 11, over ? GREY : OFF); text(x + 18, y + 2, nm, over ? INK : c);
  button(x + w - 14, y, 12, 11, ">", false, { tip: "The table after: " + wvTabName((k + 1) % WVTAB.length), click: () => step(1) }, c);
  if (P(o * 12).lock === 2) rect(x + w - 18, y + 1, 3, 3, c);
}
// WAVES on one face, as picture 22 draws it (docs/DEVICES-PLAN.md 11.3, approved 6 December): OSC A and OSC B (the
// table's picture, its name and the warp's kind as lists, POS WARP UNISON DETUNE as knobs, OCT SEMI FINE SPREAD PAN as
// numbers); MIX (A, B, SUB as knobs, SUB WAVE and SUB OCT as lists); FILTERS (two curves, each a type list and 12 / 24
// keys, CUTOFF RES DRIVE; under them SERIES / PARALLEL and KEY A>2 B>2 SUB>2 as numbers); ENVELOPES (AMP / ENV 2 / ENV 3
// keys, one picture, A D S R); LFOS (two, each its picture with its phase line, a wave list, FREE / KEY, RATE); MATRIX
// (eight rows source > target and depth: a name opens its list, the number is dragged); PLAY (MODE list, GLIDE, VEL,
// LEVEL). Places in dots from OSC A's corner, measured on the picture
let wvEnv = 0;
const WV_WARPW = ["NONE", "BEND", "MIRROR", "SYNC", "FOLD", "PWM", "FM"], WV_FTYPEW = ["LOW", "BAND", "HIGH", "NOTCH", "COMB"], WV_LFOW = ["SINE", "TRI", "SAW", "SQR", "S&H"];
function wvList(p, x, y, w, words, col, title) {         // a value as a coloured chip with its list under a click
  if (!p) return;
  const oxd = OX; const cur = val(p) - p.min, over = hit(x, y, w, 10, { tip: title + ": " + (words[cur] || p.text) + ". Click for the list", click: () => openMenu(x + oxd, y + 11, title, words.map((wd, i) => ({ label: wd, on: i === cur, pick: () => { setInt(2, p, p.min + i); say(title + " " + wd + "."); } }))), menu: pmenu(2, p) });
  fillr(x, y, w, 10, over ? GREY : OFF); text(x + 3, y + 2, fitw(words[cur] || p.text, w - 12), col); lockSign(p, x + w - 4, y);
  for (let i = 0; i < 3; i++) rect(x + w - 8 + i, y + 4 + i, 5 - 2 * i, 1, col);
}
function wvKeys(p, x, y, words, col, w) {                 // a row of keys, the one in use lit
  if (!p) return;
  let bx = x;
  words.forEach((wd, i) => { const bw = w || tw(wd) + 8, on = val(p) - p.min === i; button(bx, y, bw, 10, wd, on, { tip: p.label + ": " + wd + (on ? ", as it is" : ". Click for it"), click: () => setInt(2, p, p.min + i), menu: pmenu(2, p) }, col); bx += bw + 2; });
}
function drawWaves(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t), K = (id, cx, ly, l, cw = 36) => knobCell(2, P(id), Math.round(x + cx - cw / 2), y + ly, l, cw), L = S.live;
  if (!P(88)) return;
  const DEVC = ACC.dev, VI = "#9b7bff", GN = "#4bd26b", O = "#f07a28", Yc = "#f2d22e";
  wvDropAt = [];
  [0, 1].forEach((o) => {                               // the two oscillators
    const b = o * 12, ox = o * 159, col = o ? VI : DEVC;
    section(x + ox, y, 150, "OSC " + "AB"[o], col, 128);
    const ov = wvStack(x + ox, y + 9, 150, 38, o);
    if (ov) wvOsc = o;
    wvDropAt.push([x + ox - 3 + OX, y - 3, 156, 134, o]);
    { const k = val(P(b)), over = hit(x + ox, y + 52, 98, 10, { tip: "Oscillator " + "AB"[o] + "'s table, " + wvTabName(k) + ". Click to choose among all " + WVTAB.length + " in the large view; a sound file dropped on the picture becomes its table", click: () => { wvOsc = o; if (bigKey !== "src") bigToggle("src"); } });
      fillr(x + ox, y + 52, 98, 10, over ? GREY : OFF); text(x + ox + 3, y + 54, fitw(wvTabName(k), 86), col); for (let i = 0; i < 3; i++) rect(x + ox + 90 + i, y + 56 + i, 5 - 2 * i, 1, col); }
    wvList(P(b + 2), x + ox + 102, y + 52, 47, WV_WARPW, col, "OSCILLATOR " + "AB"[o] + " WARP");
    inkTo(col);
    [[1, "POS", 8], [3, "WARP", 40], [7, "UNISON", 72], [8, "DETUNE", 110]].forEach(([id, l, cx]) => K(b + id, ox + cx, 65, l, id === 7 || id === 8 ? 38 : 32));      // (cells side by side: UNISON and DETUNE ran into each other)
    [[4, "OCT", 0, 24], [5, "SEMI", 25, 30], [6, "FINE", 56, 29], [9, "SPREAD", 86, 40], [11, "PAN", 128, 22]].forEach(([id, l, nx, nw]) => numCell(2, P(b + id), x + ox + nx, y + 108, nw, l, col));
  });
  { const mx = x + 318; section(mx, y, 93, "MIX", GN, 128); inkTo(GN);      // MIX: A, B, SUB; SUB WAVE and SUB OCT as lists
    knobCell(2, P(10), mx, y + 13, "A", 36); knobCell(2, P(22), mx, y + 50, "B", 36); knobCell(2, P(26), mx, y + 87, "SUB", 36);     // (the picture's spacing, 13 50 87: B's value clear of SUB's name)
    text(mx + 44, y + 61, "SUB WAVE", DIM); wvList(P(24), mx + 44, y + 70, 47, ["SINE", "TRI", "SQR"], GN, "SUB WAVE");
    text(mx + 44, y + 87, "SUB OCT", DIM); wvList(P(25), mx + 44, y + 96, 47, ["-1 OCT", "-2 OCT"], GN, "SUB OCT"); }
  { const fx = x + 420; section(fx, y, 225, "FILTERS", O, 128); inkTo(O);      // FILTERS: two curves, each its type, 12 / 24, CUTOFF RES DRIVE
    [[27, 0, 1], [32, 116, 2]].forEach(([bb, ox, n]) => {
      const ty = val(P(bb)), cut = P(bb + 2), res = P(bb + 3);
      well(fx + ox, y + 9, 108, 39, O);
      if (ty === 4) area(fx + ox + 1, y + 10, 106, 37, (u) => 0.5 + 0.45 * Math.cos(TAU * u * (2 + cut.v * 10)) * (0.3 + 0.7 * res.v), fade(O, 0.6));
      else area(fx + ox + 1, y + 10, 106, 37, (u) => resp(u, L && L.length > 33 && L[n === 1 ? 32 : 33] >= 0 ? L[n === 1 ? 32 : 33] : cut.v, res.v, ty === 1 ? 1 : ty === 2 ? 2 : 0), fade(O, 0.6));
      pad2(fx + ox + 1, y + 10, 106, 37, 2, cut, res, "Filter " + n + ". Drag across for its cutoff " + cut.text + ", up and down for its resonance " + res.text);
      text(fx + ox + 3, y + 11, String(n), INK);
      wvList(P(bb), fx + ox, y + 53, 51, WV_FTYPEW, O, "FILTER " + n + " TYPE");
      wvKeys(P(bb + 1), fx + ox + 56, y + 53, ["12", "24"], O, 22);
      [[2, "CUTOFF", 14], [3, "RES", 49], [4, "DRIVE", 84]].forEach(([k, l, cx]) => K(bb + k, 420 + ox + cx, 66, l, 34));
    });
    wvKeys(P(37), fx, y + 109, ["SERIES", "PARALLEL"], O);
    [[41, "KEY", 99], [38, "A>2", 129], [39, "B>2", 159], [40, "SUB>2", 189]].forEach(([id, l, nx]) => numCell(2, P(id), fx + nx, y + 108, 30, l, O)); }
  { const ex = x + 654, b = 42 + 4 * wvEnv; section(ex, y, 104, "ENVELOPES", Yc, 128); inkTo(Yc);      // ENVELOPES: AMP / ENV 2 / ENV 3, one picture, A D S R
    ["AMP", "ENV 2", "ENV 3"].forEach((l, i) => button(ex + [0, 27, 63][i], y + 10, i ? 33 : 24, 10, l, wvEnv === i, { tip: (i ? "Envelope " + (i + 1) : "The amp envelope") + (wvEnv === i ? ", shown" : ". Click to show it"), click: () => { wvEnv = i; } }, Yc));
    const ps = [b, b + 1, b + 2, b + 3].map(P);
    well(ex, y + 22, 104, 36, Yc); envPic(ex + 1, y + 23, 102, 34, ps[0].v, ps[1].v, ps[2].v, ps[3].v, wvEnv === 0 && L ? [L[3], L[4]] : null, 2, ps);
    ["A", "D", "S", "R"].forEach((l, i) => knobCell(2, ps[i], ex + i * 26, y + 62, l, 26)); }
  { const lx = x + 767; section(lx, y, 92, "LFOS", GN, 128); inkTo(GN);      // LFOS: two, each its picture with its phase line, a wave list, FREE / KEY, RATE
    const lw = (w, u) => { const t = fr(u); return w === 0 ? Math.sin(TAU * t) : w === 1 ? 4 * Math.abs(t - 0.5) - 1 : w === 2 ? 1 - 2 * t : w === 3 ? (t < 0.5 ? 1 : -1) : 2 * scene.hash(Math.floor(u * 8), 3, 7) - 1; };
    [[54, 0], [57, 56]].forEach(([bb, oy], k) => {
      const w = val(P(bb)), hz = Math.max(0.05, parseFloat(P(bb + 1).text) || 1), ph = fr(lfoPh(k, hz) / 2);
      well(lx, y + 10 + oy, 51, 22, GN); plot(lx + 1, y + 11 + oy, 49, 20, (u) => lw(w, u * 3) * 0.8, GN); rect(lx + 1 + Math.round(ph * 48), y + 11 + oy, 1, 20, INK); text(lx + 2, y + 11 + oy, String(k + 1), INK);
      wvList(P(bb), lx, y + 36 + oy, 51, WV_LFOW, GN, "LFO " + (k + 1) + " WAVE");
      wvKeys(P(bb + 2), lx, y + 49 + oy, ["FREE", "KEY"], GN, 24);
      knobCell(2, P(bb + 1), lx + 55, y + 15 + oy, "RATE", 36);
    }); }
  { const mx = x + 868, rows = [];      // MATRIX: eight rows, source > target, depth
    for (let k = 0; k < 8; k++) rows.push(k);
    const used = rows.filter((k) => val(P(65 + 3 * k)) > 0 && val(P(66 + 3 * k)) > 0).length, SRCC = [GREY, Yc, Yc, Yc, GN, GN, VI, VI, VI, VI, VI];
    section(mx, y, 168, "MATRIX  " + used + " OF 8", VI, 128); inkTo(VI);
    rows.forEach((k) => {
      const ry = y + 10 + k * 14, s = P(65 + 3 * k), d = P(66 + 3 * k), dp = P(67 + 3 * k), sv = val(s), dvv = val(d), on = sv > 0 && dvv > 0, sc = SRCC[sv] || VI;
      fillr(mx, ry, 168, 11, OFF); if (on) rect(mx, ry, 2, 11, sc);
      const pick = (p, W2, what) => () => openMenu(mouse.x, mouse.y, "ROW " + (k + 1) + " " + what, W2.map((nm, i) => ({ label: nm, on: i === val(p), pick: () => setPar(2, p, i / (W2.length - 1)) })));
      const o1 = hit(mx, ry, 44, 11, { tip: "Row " + (k + 1) + "'s source: " + WV_SRCW[sv] + ". Click for the list", click: pick(s, WV_SRCW, "SOURCE") });
      const o2 = hit(mx + 52, ry, 80, 11, { tip: "Row " + (k + 1) + "'s target: " + WV_DSTW[dvv] + ". Click for the list", click: pick(d, WV_DSTW, "TARGET") });
      text(mx + 4, ry + 2, sv ? fitw(WV_SRCW[sv], 40) : "--", o1 ? INK : sv ? sc : DIM); text(mx + 44, ry + 2, ">", DIM); text(mx + 52, ry + 2, dvv ? fitw(WV_DSTW[dvv], 78) : "--", o2 ? INK : dvv ? INK : DIM);
      if (on) { const dt = dp.text.replace(" %", ""), dw = (dt.startsWith("-") || dt === "0" ? dt : "+" + dt), ov = turn(2, dp, mx + 136, ry, 32, 11, "Row " + (k + 1) + "'s depth, " + dp.text + ". Drag up or down"); text(mx + 166 - tw(dw), ry + 2, dw, ov ? INK : sc); }
    }); }
  { const px = x + 1045; section(px, y, 77, "PLAY", VI, 128); inkTo(VI);      // PLAY: MODE, GLIDE, VEL, LEVEL
    text(px, y + 10, "MODE", DIM); wvList(P(60), px, y + 19, 77, ["POLY", "MONO", "LEGATO"], VI, "MODE");
    knobCell(2, P(61), px, y + 36, "GLIDE", 36); knobCell(2, P(63), px + 40, y + 36, "VEL", 36); knobCell(2, P(62), px + 20, y + 78, "LEVEL", 36); }
}
// WAVES' large view, as picture 23 draws it (11.3): the oscillator's table as a surface, and under it POSITION, WARP,
// UNISON, DETUNE, FRAMES and OSC with the OSC A / OSC B keys; at the right THE CYCLE BEING READ with the dotted place
// to drop a sound, TABLES as thumbnails with their names (11.1), and TABLE CUT as FRAMES / CYCLES. The head names the
// oscillator, its table and its frames
const wvHead = () => { const o = wvOsc, V = S.wview, off = WVOFF(o), P = (i) => par.get(i); if (!P(88)) return ""; return "OSC " + "AB"[o] + ": " + wvTabName(val(P(o * 12))) + (V && V[off + 3] ? ", " + V[off + 3] + " FRAMES" : ""); };
function drawWavesBig(x, top, Wd, h) {
  const P = (i) => par.get(i), c = tcol(sel.t), DEVC = ACC.dev;
  if (!P(88)) return;
  const o = wvOsc, b = o * 12, V = S.wview, off = WVOFF(o), col = o ? "#9b7bff" : DEVC, sw = Math.min(600, Math.floor(Wd * 0.5)), sh = Math.max(80, Math.min(175, h - 40));
  inkTo(col);
  wvStack(x, top, sw, sh, o, true);
  const vy = top + sh + 8, ww = WV_WARPW[val(P(b + 2))] || "";
  [["POSITION", P(b + 1)], ["WARP", P(b + 3), ww + " "], ["UNISON", P(b + 7)], ["DETUNE", P(b + 8)]].forEach(([l, p, pre], i) => {
    const vx = x + 3 + i * 84, over = turn(2, p, vx, vy, 80, 18, l);
    text(vx, vy, l, over ? INK : DIM); text(vx, vy + 9, (pre || "") + p.text, col);
  });
  text(x + 339, vy, "FRAMES", DIM); text(x + 339, vy + 9, V && V[off + 3] ? String(V[off + 3]) : "-", col);
  text(x + 423, vy, "OSC", DIM); text(x + 423, vy + 9, "AB"[o], col);
  ["A", "B"].forEach((l, i) => button(x + sw - 78 + i * 40, vy - 1, 38, 10, "OSC " + l, o === i, { tip: "Show oscillator " + l + "'s table", click: () => { wvOsc = i; } }, i ? "#9b7bff" : DEVC));
  const rx = x + sw + 11;
  text(rx, top + 7, "THE CYCLE BEING READ", DIM);
  well(rx, top + 14, 149, 49, col);
  if (V && V[off + 3]) plot(rx + 1, top + 15, 147, 47, (u) => V[off + 5 + Math.min(127, Math.floor(u * 128))] / wvPeak(V, off + 5, 128) * 0.9, col);
  { const dx = rx + 161, over = hit(dx, top + 14, 15, 49, { tip: "Drop a sound file here, or click to choose one; or right-click a sample in the browser: it goes into sound " + (wvPlace(sel.t, o) + 1) + " of the track's sixteen and becomes oscillator " + "AB"[o] + "'s table, cut as TABLE CUT says", click: () => { wvOsc = o; pickSound(); } });
    for (let k = 0; k < 49; k += 2) { rect(dx, top + 14 + k, 1, 1, over ? INK : col); rect(dx + 14, top + 14 + k, 1, 1, over ? INK : col); }
    for (let k = 0; k < 15; k += 2) { rect(dx + k, top + 14, 1, 1, over ? INK : col); rect(dx + k, top + 62, 1, 1, over ? INK : col); }
    text(dx + 5, top + 18, "+", over ? INK : col);
    wvDropAt = [[dx + OX, top + 14, 15, 49, o], [x + OX, top, sw, sh, o]]; }
  text(rx, top + 75, "TABLES", DIM);
  { const T = S.wthumbs, cur = val(P(b)), pool = poolOf(model.tracks[sel.t]), cols = Math.max(4, Math.min(8, Math.floor((x + Wd - rx) / 76))), vis = Math.max(1, Math.floor((sh - 84 - 4) / 24));
    const nrow = Math.ceil(WVTAB.length / cols), wheel = (dx, dy) => { wvAcc += dy; const n = Math.trunc(wvAcc / 30); if (n) { wvAcc -= n * 30; wvRow += n; } };
    wvRow = Math.max(0, Math.min(Math.max(0, nrow - vis), wvRow));
    hit(rx, top + 84, cols * 76, vis * 24, { wheel });
    WVTAB.forEach((nm, k) => {
      const row = Math.floor(k / cols) - wvRow, cx = rx + (k % cols) * 76, yy = top + 84 + row * 24, mine = k >= WVBUILT, has = !mine || !!pool[k - WVBUILT];
      if (row < 0 || row >= vis) return;
      const lab = mine ? (has ? "YOURS: " + soundName(CAT, pool[k - WVBUILT]) : "SOUND " + (k - WVBUILT + 1)) : nm;
      const over = hit(cx, yy, 71, 22, { wheel, tip: (mine ? "Table from sound " + (k - WVBUILT + 1) + (has ? ", " + soundName(CAT, pool[k - WVBUILT]) : ": that place holds nothing yet") : nm) + (k === cur ? ". Oscillator " + "AB"[o] + " reads it now" : ". Click to put it on oscillator " + "AB"[o]), click: () => { if (has) wvSetTab(o, k); else say("THAT PLACE HOLDS NO SOUND YET: DROP A SOUND FILE ON THE DOTTED PLACE."); } });
      box(cx, yy, 71, 13, k === cur ? INK : over ? col : GREY);
      if (T && T[k * 32] < 9) plot(cx + 1, yy + 1, 69, 11, (u) => T[k * 32 + Math.min(31, Math.floor(u * 32))] / wvPeak(T, k * 32, 32) * 0.85, k === cur ? INK : col);
      else rect(cx + 1, yy + 6, 69, 1, fade(col, 0.3));
      text(cx, yy + 15, fitw(lab, 74), k === cur ? INK : has ? DIM : GREY);
    }); }
  text(rx + 27, vy, "TABLE CUT", DIM);
  { let bx = rx + 27; ["FRAMES", "CYCLES"].forEach((wd, i) => { const bw = tw(wd) + 8, on = val(P(64)) === i; button(bx, vy + 10, bw, 10, wd, on, { tip: "TABLE CUT " + wd + (i ? ": a sound made a table is cut into 64 cycles at its pitch" : ": a sound made a table is cut into frames of 2048 samples"), click: () => setInt(2, P(64), i), menu: pmenu(2, P(64)) }, col); bx += bw + 1; }); }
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
function stPluck(s, vel, at = 0) { noteFlash(); send("w_pad", sel.t, s, Math.max(1, Math.min(127, vel | 0)), at); send("w_pad", sel.t, s, 0); }      // at: where it is picked, 1..100 (a click's place on the string)
// the strings, low at the bottom, as the engine has them moving; a string the chord leaves out dashed
function stStrings(x, y, w, h) {
  const P = (i) => par.get(i), c = tcol(sel.t), V = S.sview, tu = val(P(0)), ns = tu === 6 ? 4 : 6, sp = h / 6, capo = val(P(1));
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
// The seven chords (docs/DEVICES-PLAN.md 11.4): the track's scale's seven degrees, each as its triad, its seventh or a
// sus, as the Move's chord pads build them (core/ctl.c c_strum_pad); stMode is which of the three (the large view's
// MAJOR / MINOR, 7TH, SUS / ADD). A chord value, or -1 past the scale's notes
let stMode = 0;
function stDegChord(d, mode = stMode) {
  const T = model.tracks[sel.t], src = T.ssrc | 0, sroot = src === 2 ? T.sroot | 0 : S.state[13] | 0, ivs = src === 1 ? [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11] : SCALE_IV[src === 2 ? T.sscale | 0 : S.state[14] | 0] || SCALE_IV[0], n = ivs.length;
  if (d >= n) return -1;
  const at = (k) => ivs[(d + k) % n] + 12 * Math.floor((d + k) / n), r = at(0), t3 = at(2) - r, t5 = at(4) - r, t4 = at(3) - r, t7 = at(6) - r;
  const minor = t3 === 3, dim = minor && t5 === 6;
  const col = mode === 0 ? (dim ? 2 : minor ? 1 : 0) : mode === 1 ? (dim ? 6 : minor ? 5 : t7 === 11 ? 4 : 3) : t4 === 5 ? 7 : 8;
  return 1 + ((sroot + r) % 12) * 10 + col;
}
const ST_SHORT = ["", "M", " DIM", "7", "MAJ7", "M7", "M7B5", "SUS4", "SUS2", "ADD9"];
const stShort = (c) => !c ? "OPEN" : NOTES[Math.floor((c - 1) / 10)] + ST_SHORT[(c - 1) % 10];
function stShapeWords() {                               // SHAPE: how the chord sits on the neck: OPEN or BARRE (or YOURS, edited by hand) and its lowest fret
  const P = (i) => par.get(i), SH = S.sshapes, ch = val(P(16)), ns = val(P(0)) === 6 ? 4 : 6;
  if (!SH || !ch) return "OPEN, FRET 0";
  const f = Array.from(SH.subarray(ch * 6, ch * 6 + ns)), lo = Math.min(99, ...f.filter((v) => v > 0)), edited = SH[121 * 6 + ch] > 0;
  return (edited ? "YOURS" : f.includes(0) ? "OPEN" : "BARRE") + ", FRET " + (lo === 99 ? 0 : lo);
}
// the rack's strings (mock-up 14): six across a framed well, the low one on top and thickest, as the engine has them
// moving; clicked, one is plucked; dragged across, they are strummed, harder the faster
function stRackStrings(x, y, w, h) {
  const P = (i) => par.get(i), c = tcol(sel.t), V = S.sview, tu = val(P(0)), ns = tu === 6 ? 4 : 6, sp = (h - 12) / 5;
  const row = (yy) => Math.max(0, Math.min(ns - 1, Math.round((yy - y - 6) / sp)));
  hit(x, y, w, h, {
    tip: "The strings. Click one to pluck it; drag across them to strum, harder the faster you go",
    start: (p) => { const s = row(p.y); stLast = s; stAt = performance.now(); stPluck(s, 100, 1 + Math.round(clamp(1 - (p.x - x) / w) * 99)); return 0; },      // (plucked where it is clicked: the right end the bridge)
    drag: () => {
      const s = row(mouse.y), t2 = performance.now();
      if (s === stLast) return;
      const v = 60 + Math.min(67, 30 * Math.abs(s - stLast) / Math.max(4, t2 - stAt) * 20);
      for (let k = stLast + Math.sign(s - stLast); ; k += Math.sign(s - stLast)) { stPluck(k, v); if (k === s) break; }
      stLast = s; stAt = t2;
    },
    end: () => { stLast = -1; } });
  for (let i = 0; i < ns; i++) {
    const SH = S.sshapes, f = SH ? SH[val(P(16)) * 6 + i] : 0, yy = Math.round(y + 6 + i * sp), o = V ? stOff(i) : 0, ring = V ? V[o + 2] : 0;
    const th = 1 + Math.floor((5 - i) / 3), hot = ring > 0.002, col = hot ? INK : f < 0 ? fade(FG, 0.35) : FG;
    if (hot) {
      let pk = 1e-6; for (let k = 0; k < 24; k++) pk = Math.max(pk, Math.abs(V[o + 4 + k]));
      const a = Math.min(sp * 0.45, ring * sp * 6);
      plotLine(x + 2, yy, w - 4, (u) => V[o + 4 + Math.min(23, Math.floor(u * 23.99))] / pk * a * Math.sin(Math.PI * u), col, th);
    } else if (f < 0) for (let k = x + 2; k < x + w - 2; k += 6) rect(k, yy, 3, th, col);
    else rect(x + 2, yy, w - 4, th, col);
  }
}
// STRUM in the rack, as mock-up 14 draws it (docs/DEVICES-PLAN.md 11.4, 11.14 and the lead's placements): STRINGS
// (the strings well, the seven chord keys, TUNING, CAPO and SHAPE, MUTE ALL and STRUM ALL at that line's end); STRING;
// PICK with FORCE BY; BODY with MIX and DRIVE under SIZE and AMP; STRUM; and the CHORD box (11.1) at the right end
function drawStrum(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t), K = (id, kx, ky, l, cw = 38) => knobCell(2, P(id), kx, ky, l, cw);
  if (!P(27)) return;
  const DEVC = ACC.dev, GN = "#4bd26b", Y = "#f2d22e", O = "#f07a28", PK = "#f25fa7";
  const keys = (kx, ky, p, words, col, w, pad = 8) => {  // a row of keys, the one in use lit (brow); each as wide as its word and pad, or w
    let bx = kx;
    words.forEach((wd, i) => { const bw = w || tw(wd) + pad, on = val(p) - p.min === i;
      button(bx, ky, bw, 10, wd, on, { tip: p.label + ": " + wd + (on ? ", as it is" : ". Click for it"), click: () => { setInt(2, p, p.min + i); say(p.label + " " + wd + "."); }, menu: pmenu(2, p) }, col); bx += bw + 1; });
  };
  const tu = val(P(0)), ch = val(P(16));
  section(x, y, 214, "STRINGS", DEVC, 128);
  well(x, y + 10, 214, 64, DEVC); stRackStrings(x, y + 10, 214, 64);
  for (let i = 0; i < 7; i++) {                          // the seven chords: the scale's degrees (keys 1 to 7 too)
    const v = stDegChord(i), on = v > 0 && v === ch, bx = x + i * 31, lab = v > 0 ? stShort(v) : "";
    const over = v > 0 && hit(bx, y + 78, 29, 14, { tip: "Degree " + (i + 1) + " of the scale: " + stChordName(v) + (on ? ", fretted" : ". Click to fret it") + ". Keys 1 to 7 too", click: () => { setInt(2, P(16), v); say("CHORD " + stChordName(v) + "."); } });
    fillr(bx, y + 78, 29, 14, on ? DEVC : OFF); if (over) box(bx, y + 78, 29, 14, INK);
    text(bx + ((29 - tw(lab)) >> 1), y + 81, lab, on ? PAPER : DEVC);
  }
  numCell(2, P(0), x, y + 96, 66, "TUNING", DEVC); numCell(2, P(1), x + 70, y + 96, 36, "CAPO", DEVC);
  text(x + 110, y + 96, "SHAPE", DIM); text(x + 110, y + 105, stShapeWords(), DEVC);
  hit(x + 110, y + 96, 58, 17, { tip: "The chord's shape on the neck: " + stShapeWords() + ". The large view shapes it" });
  { let kx = x + 214;                                    // MUTE ALL and STRUM ALL at the right end of the TUNING line (the lead), just under it: beside SHAPE's words they do not fit in 214
    [["STRUM ALL", 7, "Strums the chord across all six, as STRUM TIME and DIRECTION say"], ["MUTE ALL", 6, "Hold: a hand across all six, they stop"]].forEach(([l, pitch, tip]) => {
      const bw = tw(l) + 8, by = y + 115; kx -= bw;
      const over = hit(kx, by, bw, 10, { tip, start: () => { noteFlash(); send("w_pad", sel.t, pitch, 110); return 0; }, end: () => send("w_pad", sel.t, pitch, 0) });
      fillr(kx, by, bw, 10, over && drag ? DEVC : OFF); if (over) box(kx, by, bw, 10, INK);
      text(kx + 4, by + 2, l, over && drag ? PAPER : pitch === 6 ? Y : DEVC);
      kx -= 1;
    }); }
  x += 220;
  section(x, y, 114, "STRING", GN, 128);
  K(2, x, y + 11, "DECAY"); K(3, x + 38, y + 11, "DAMP"); K(4, x + 76, y + 11, "STIFF"); K(7, x, y + 49, "SYMPATH", 44);
  x += 123;
  section(x, y, 76, "PICK", Y, 128);
  K(5, x, y + 11, "PLACE"); K(6, x + 38, y + 11, "HARD");
  text(x, y + 51, "FORCE BY", DIM); keys(x, y + 61, P(27), ["VEL", "PRESS"], Y);
  x += 85;
  section(x, y, 78, "BODY", O, 128);
  keys(x, y + 11, P(8), ["WOOD", "STEEL", "BOX"], O, 0, 4);      // (each its own width: STEEL did not fit a fixed one, and ran into its neighbours)
  K(9, x, y + 25, "SIZE"); K(11, x + 38, y + 25, "AMP"); K(10, x, y + 63, "MIX"); K(12, x + 38, y + 63, "DRIVE");      // (MIX and DRIVE a row under SIZE and AMP: the lead, 11.14)
  x += 85;
  section(x, y, 76, "STRUM", PK, 128);
  K(13, x, y + 11, "TIME"); K(15, x + 38, y + 11, "HUMAN");
  keys(x, y + 51, P(14), ["DOWN", "UP", "ALT"], PK);
  x += 85;
  // the CHORD box (11.1, at the rack's right end: the lead): its chart, then its root and its colour
  section(x, y, 210, "CHORD", ACC.ok, 128);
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
// STRUM's large view, as mock-up 15 draws it (docs/DEVICES-PLAN.md 11.4, 11.14): THE NECK (frets 0 to 12 scaled as a
// neck's are and numbered, the string letters, the chord's fingers numbered and dragged along it, a click putting a
// finger or, at the nut, leaving a string out); the right hand's strings, strummed by dragging and plucked where
// clicked; CHORDS: the seven chords with MAJOR / MINOR, 7TH, SUS / ADD; TUNING and CAPO; the CHORD box (11.1) beside
// them; FORGET for an edited shape; MORE (HAND, STRING, VEL, LEVEL, and S1 to S6 while TUNING is OWN) at the lower right
const ST_LONG = ["MAJOR", "MINOR", "DIMINISHED", "7", "MAJOR 7", "MINOR 7", "MINOR 7 FLAT 5", "SUS 4", "SUS 2", "ADD 9"];
const stLong = (c) => !c ? "OPEN STRINGS" : NOTES[Math.floor((c - 1) / 10)] + " " + ST_LONG[(c - 1) % 10];
const stHead = () => { const ch = val(par.get(16)), w = stShapeWords().split(",")[0]; return stLong(ch) + (ch ? ", " + w + " SHAPE" : ""); };      // the large view's head: "A MINOR, OPEN SHAPE"
let stFinger = null;                                    // a finger in the hand: { s, f } while it is dragged along the neck
function stFingers(fret) {                              // which finger each fretted string takes: three or more at the lowest fret are one barre, finger 1; then the lowest fret first, the lower string first at a fret
  const order = fret.map((f, s) => [f, s]).filter(([f]) => f > 0).sort((p, q) => p[0] - q[0] || p[1] - q[1]), out = fret.map(() => 0);
  const lo = order.length ? order[0][0] : 0, barre = order.filter(([f]) => f === lo).length >= 3;
  let n = barre ? 1 : 0;
  order.forEach(([f, s]) => { out[s] = barre && f === lo ? 1 : Math.min(4, ++n); });
  return out;
}
function stMore(x, y) {                                  // MORE (11.14): its values, each of its kind, in cells 37 wide, two rows at most
  const P = (i) => par.get(i), own = val(P(0)) === 7, c = ACC.dev, w = 37 * (own ? 6 : 4);
  section(x, y, w, "MORE", c, own ? 92 : 50);
  knobCell(2, P(17), x, y + 10, "HAND", 37);
  { const p = P(18), cur = val(p), words = ["NEAREST", "STRING 1", "STRING 2", "STRING 3", "STRING 4", "STRING 5", "STRING 6"];      // STRING: a longer choice, a list
    text(x + 37 + ((37 - tw("STRING")) >> 1), y + 10, "STRING", DIM);
    const over = hit(x + 38, y + 21, 35, 9, { tip: "String: " + words[cur] + ". Click for the list", click: () => openMenu(x + 38, y + 31, "STRING", words.map((wd, i) => ({ label: wd, on: i === cur, pick: () => { setInt(2, p, i); say("STRING " + wd + "."); } }))), menu: pmenu(2, p) });
    fillr(x + 38, y + 21, 35, 9, over ? INK : c); text(x + 40, y + 22, fitw(cur ? "S " + cur : "NEAR", 31), PAPER); lockSign(p, x + 69, y + 21, true); }
  knobCell(2, P(19), x + 74, y + 10, "VEL", 37); knobCell(2, P(20), x + 111, y + 10, "LEVEL", 37);
  if (own) for (let i = 0; i < 6; i++) {                 // S1 to S6 while TUNING is OWN: a note each, from its list
    const p = P(21 + i), bx = x + i * 37, words = Array.from({ length: 61 }, (_, k) => noteName(24 + k));
    text(bx + ((37 - tw("S" + (i + 1))) >> 1), y + 52, "S" + (i + 1), DIM);
    const over = hit(bx + 1, y + 63, 35, 9, { tip: "Own tuning, string " + (i + 1) + ": " + p.text + ". Click for the list", click: () => openMenu(bx, y + 73, "STRING " + (i + 1), words.map((wd, k) => ({ label: wd, on: k === val(p), pick: () => setInt(2, p, k) }))), menu: pmenu(2, p) });
    fillr(bx + 1, y + 63, 35, 9, over ? INK : c); text(bx + 3, y + 64, fitw(p.text, 31), PAPER); lockSign(p, bx + 32, y + 63, true);
  }
}
function drawStrumBig(x, top, Wd, h) {
  const P = (i) => par.get(i), c = tcol(sel.t), V = S.sview, SH = S.sshapes, DEVC = ACC.dev, O = "#f07a28";
  if (!P(27)) return;
  inkTo(DEVC);
  const Y0 = top - 16, tu = val(P(0)), ns = tu === 6 ? 4 : 6, ch = val(P(16)), capo = val(P(1));
  const nx = x + 60, ny = Y0 + 30, nw = 560, nh = 130, fx = (f) => nx + Math.round(nw * (1 - Math.pow(0.5, f / 12)) * 2 * 0.98);
  const fret = SH && ch ? Array.from(SH.subarray(ch * 6, ch * 6 + ns)) : [], edited = SH && ch ? SH[121 * 6 + ch] > 0 : false;
  const sy = (s) => Math.round(ny + 8 + (ns - 1 - s) * (nh - 16) / Math.max(1, ns - 1));      // string s (low first) on the neck: the high string on top, as the letters go
  const LET = tu === 7 ? [0, 1, 2, 3, 4, 5].map((i) => P(21 + i).text.replace(/[0-9-]/g, "")) : (tu === 6 ? ["E", "A", "D", "G"] : ST_OPEN[tu].filter((n) => n >= 0).map((n) => NOTES[n % 12]));
  text(x + 4, Y0 + 20, "THE NECK", DIM);
  rect(nx, ny, nw, nh, fade(O, 0.22));
  for (let f = 0; f <= 12; f++) { rect(fx(f), ny, f ? 2 : 4, nh, f ? DIM : INK); const n = String(f + (f ? capo : 0)); text(fx(f) - (tw(n) >> 1), ny + nh + 4, n, DIM); }
  if (capo) { fillr(fx(0) - 6, ny - 3, 5, nh + 6, ACC.clip); text(x + 4, ny + nh + 4, "CAPO " + capo, ACC.clip); }
  const fingers = stFingers(fret);
  for (let s = 0; s < ns; s++) {
    const yy = sy(s), f = fret[s];
    text(x + 46, yy - 3, LET[s] || "", DIM);
    rect(nx, yy, nw, 1 + (s < 2 ? 1 : 0), fade(DEVC, 0.85));
    for (let k = 0; k <= 12; k++) {                       // a click: a finger there (again: off, the string open); at the nut, the string out or back in
      const x0 = k ? fx(k - 1) : nx - 14, x1 = k ? fx(k) : fx(0) + 2;
      hit(x0, yy - 9, x1 - x0, 18, { tip: ch ? (k ? "String " + LET[s] + " at fret " + (k + capo) + ": click to put a finger there, again to take it off" : "String " + LET[s] + ": click to leave it out, or back in open") : "Choose a chord first, then shape it here",
        click: () => { if (!ch || !fret.length) return; const nfr = fret.slice(); nfr[s] = k ? (f === k ? 0 : k) : f < 0 ? 0 : -1; stEdit(ch, nfr); } });
    }
    if (f < 0) text(nx - 10, yy - 3, "X", DIM);
    else if (f > 0 && f <= 12) {                         // a finger: numbered, dragged along the string to another fret
      const held = stFinger && stFinger.s === s, cx = held ? Math.max(fx(0) + 4, Math.min(fx(12) - 4, mouse.x - OX)) : Math.round((fx(f - 1) + fx(f)) / 2);
      hit(cx - 6, yy - 6, 13, 13, { tip: "Finger " + fingers[s] + " on string " + LET[s] + " at fret " + (f + capo) + ". Drag it along the neck to another fret",
        start: () => { stFinger = { s, f }; return 0; }, drag: () => {},
        end: () => { const mx = mouse.x - OX; let k = 1; while (k < 12 && fx(k) < mx) k++; stFinger = null; if (k !== f) { const nfr = fret.slice(); nfr[s] = k; stEdit(ch, nfr); say("FINGER " + fingers[s] + " TO FRET " + (k + capo) + "."); } } });
      fillr(cx - 5, yy - 5, 11, 11, INK); const fn = String(fingers[s]); text(cx - (tw(fn) >> 1), yy - 3, fn, PAPER);
    }
  }
  if (edited) button(nx + nw - 60, Y0 + 16, 60, 11, "FORGET", false, { tip: "Put back the shape found for " + stChordName(ch), click: () => { stEdit(ch, null); say("SHAPE FORGOTTEN: THE ONE FOUND IS BACK."); } }, DEVC);
  { // the right hand: the strings again, short, strummed by dragging across them, plucked where clicked
    const sx = x + 640;
    well(sx, ny, 200, nh, DEVC); stRackStrings(sx, ny, 200, nh);
    if (stLast >= 0) { const py = Math.round(ny + 6 + stLast * (nh - 12) / 5); fillr(Math.min(sx + 190, Math.max(sx + 2, mouse.x - OX - 4)), py - 4, 9, 9, INK); }      // (the pick, where the hand is)
  }
  { // CHORDS: the seven, and which kind of chord they are
    const by = Y0 + h - 38 + 16;
    text(x + 4, by + 4, "CHORDS", DIM);
    for (let i = 0; i < 7; i++) {
      const v = stDegChord(i), on = v > 0 && v === ch, bx = x + 60 + i * 44, lab = v > 0 ? stShort(v) : "";
      const over = v > 0 && hit(bx, by, 42, 16, { tip: "Degree " + (i + 1) + ": " + stChordName(v) + (on ? ", fretted" : ". Click to fret it"), click: () => { setInt(2, P(16), v); say("CHORD " + stChordName(v) + "."); } });
      fillr(bx, by, 42, 16, on ? DEVC : OFF); if (over) box(bx, by, 42, 16, INK); text(bx + ((42 - tw(lab)) >> 1), by + 4, lab, on ? PAPER : DEVC);
    }
    ["MAJOR / MINOR", "7TH", "SUS / ADD"].forEach((l, i) => button(x + 380 + i * 71, by + 2, 70, 10, l, stMode === i, { tip: "The seven chords as " + (i === 0 ? "their triads, major or minor as the scale has them" : i === 1 ? "sevenths" : "sus chords") + (stMode === i ? ", as they are" : ". Click for that"),
      click: () => { stMode = i; const d = [0, 1, 2, 3, 4, 5, 6].find((k) => stDegChord(k, 0) === ch || stDegChord(k, 1) === ch || stDegChord(k, 2) === ch); if (d !== undefined) setInt(2, P(16), stDegChord(d)); say("THE CHORDS AS " + l.replace(" / ", " OR ") + "."); } }, DEVC));
    numCell(2, P(0), x + 640, by - 2, 76, "TUNING", DEVC); numCell(2, P(1), x + 720, by - 2, 40, "CAPO", DEVC);
  }
  { // the CHORD box (11.1), beside them: every root and colour
    const bx = x + 860, by = ny;
    if (bx + 210 < x + Wd) {
      section(bx, by, 210, "CHORD", ACC.ok, 116);
      if (ch) stRoot = Math.floor((ch - 1) / 10);
      for (let r = 0; r < 12; r++) { const cx = bx + (r % 6) * 35, cy = by + 12 + Math.floor(r / 6) * 15, on = ch && Math.floor((ch - 1) / 10) === r;
        const over = hit(cx, cy, 34, 14, { tip: "Root " + NOTES[r], click: () => { stRoot = r; setInt(2, P(16), 1 + r * 10 + (ch ? (ch - 1) % 10 : 0)); } });
        fillr(cx, cy, 34, 14, on ? fade(c, 0.5) : over ? GREY : OFF); text(cx + 3, cy + 3, NOTES[r], on ? INK : DIM); }
      for (let k = 0; k < 10; k++) { const cx = bx + (k % 5) * 42, cy = by + 46 + Math.floor(k / 5) * 15, on = ch && (ch - 1) % 10 === k, nm = ST_COL[k] || "MAJ";
        const over = hit(cx, cy, 41, 14, { tip: NOTES[stRoot] + " " + nm + ". Click to fret it", click: () => setInt(2, P(16), 1 + stRoot * 10 + k) });
        fillr(cx, cy, 41, 14, on ? fade(c, 0.5) : over ? GREY : OFF); text(cx + 2, cy + 3, nm, on ? INK : DIM); }
      const ov = hit(bx, by + 80, 42, 14, { tip: "Open strings: no chord fretted", click: () => setInt(2, P(16), 0) });
      fillr(bx, by + 80, 42, 14, !ch ? fade(ACC.ok, 0.5) : ov ? GREY : OFF); text(bx + 4, by + 83, "OPEN", !ch ? INK : DIM);
    }
  }
  { const own = val(P(0)) === 7, mw = 37 * (own ? 6 : 4), mh = own ? 92 : 50; stMore(x + Wd - mw - 6, Y0 + h + 16 - mh - 6); }      // MORE, the last thing at the lower right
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
// the SID's envelope times for a setting of 0..15, in seconds, as its data sheet gives them: attack; decay and release
const EV_ATK = [0.002, 0.008, 0.016, 0.024, 0.038, 0.056, 0.068, 0.08, 0.1, 0.25, 0.5, 0.8, 1, 3, 5, 8];
const EV_DR = EV_ATK.map((t) => t * 3);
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
  return V ? { clk: V[EV.RUN], fps: V[EV.RUN + 1] > 0 ? V[EV.RUN + 1] : 50, beat: V[EV.RUN + 2], frac: V[EV.RUN + 3] } : { clk: performance.now() / 20, fps: 50, beat: -1, frac: 0 };     // (no picture from the engine yet: it lives by the page's own clock)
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
// a row's caption as mock-up 19 words it: frames a note and range (a chord), frames a cycle and fade (a wave), steps,
// frames a step and the loop point (OWN)
function evCaption(k) {
  const P = (i) => par.get(i), w = val(P(EV.PAL(k, 0))), to = val(P(EV.PAL(k, 1))), sp = P(EV.PAL(k, 2)).text.replace(/ FR(AMES?)?$/, ""), n = parseInt(sp) || 1, fade = P(EV.PAL(k, 5)), fd = fade ? fade.v * 2 - 1 : 0;
  const frames = (q) => q + (q === 1 ? " FRAME" : " FRAMES");
  if (w === 7) { const B = evBlob(), len = evOwnLen(B, k), loop = Math.max(1, Math.min(len, (B[k * EV.OWNN + EV.OLOOP] | 0) || 1)); return len + " STEPS, " + frames(n) + " A STEP" + (loop > 1 ? ", LOOPS FROM " + loop : ", ROUND AND ROUND"); }
  if (w >= 8) { const r = evRange(P(EV.PAL(k, 3)).v); return frames(n) + " A NOTE" + (evPitch(to) && r ? ", " + (r > 0 ? "UP " : "DOWN ") + Math.abs(r) + (Math.abs(r) === 1 ? " OCTAVE" : " OCTAVES") : ""); }
  return frames(n) + " A CYCLE" + (Math.abs(fd) < 0.01 ? "" : fd > 0 ? ", FADES IN" : ", FADES OUT");
}
// OWN in the large view (11.11): its 48 frames as stairs, the one being played bright; a handle a step, dragged up and
// down for its value; the LOOP flag at the top where it loops from (dragged across), and a dotted line where it has
// played through once (dragged across: its LENGTH)
function evOwnBig(x, y, w, h, V, k, c) {
  const ox = OX, B = evBlob(), b0 = k * EV.OWNN, len = evOwnLen(B, k), loop = Math.max(1, Math.min(len, (B[b0 + EV.OLOOP] | 0) || 1)), fwid = Math.floor(w / 48);
  const fps = Math.max(1, parseInt(par.get(EV.PAL(k, 2)).text) || 1), pitch = evPitch(val(par.get(EV.PAL(k, 1)))), mid = y + Math.floor((h - 4) / 2), half = (h - 14) / 2;
  evStairs(x, y, w, h, V, k, 48, c, false);
  const put = (i, v) => evBlobSet(b0 + i, pitch ? Math.round(Math.round(v * 24 / 100) * 100 / 24) : v);
  for (let s = 0; s < Math.min(16, len); s++) {           // a handle a step, where the step first plays
    const fx0 = s * fps; if (fx0 >= 48) break;
    const v = B[b0 + s] | 0, hx = x + fx0 * fwid + (fwid >> 1) - 2, hy = Math.round(mid - v / 100 * half) - 2;
    rect(hx, hy, 5, 5, PAPER); box(hx, hy, 5, 5, INK);
    hit(hx - 2, hy - 2, 9, 9, { tip: "Step " + (s + 1) + ": " + (pitch ? Math.round(v * 24 / 100) + " semitones" : v) + ". Drag up or down", start: () => v, drag: (d, v0) => put(s, Math.max(-100, Math.min(100, Math.round(v0 - d.dy / half * 100)))) });
  }
  const mark = (f, lab, tip, set) => {                   // a dotted line at a frame, with its flag
    const lx = x + f * fwid; if (f <= 0 || f >= 48) return;
    for (let d = 0; d < h - 2; d += 2) rect(lx, y + d, 1, 1, INK);
    if (lab) { fillr(lx, y, tw(lab) + 6, 9, INK); text(lx + 3, y + 1, lab, PAPER); }
    hit(lx - 3, y, Math.max(7, lab ? tw(lab) + 6 : 7), h, { tip, start: () => 0, drag: () => set(Math.max(1, Math.min(16, Math.round((mouse.x - ox - x) / fwid / fps)))) });
  };
  if (loop > 1) mark((loop - 1) * fps, "LOOP", "LOOP: from step " + loop + ", after the steps before it play once. Drag across", (n) => evBlobSet(b0 + EV.OLOOP, Math.min(len, n + 1)));
  mark(len * fps, "", "Played through: " + len + " steps. Drag across for its LENGTH", (n) => { evBlobSet(b0 + EV.OLEN, n); if (loop > n) evBlobSet(b0 + EV.OLOOP, n); });
}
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
// The wave an oscillator makes, as the chip makes it (core/third_party/sid/sid.c): waves chosen together are one wave, a
// bit high only where every chosen wave sets it and its neighbours do not pull it down (harder on the 6581 than the
// 8580); with the pulse among them, nothing while the pulse is low. Noise puts the others out: specks
const EV_COMB = [{}, {}];
function evComb(model, set) {                            // the combined output for every place of the accumulator's top 12 bits
  if (EV_COMB[model][set]) return EV_COMB[model][set];
  const W = [16, 8, 4, 2, 1], thr = model === 0 ? 205 : 172, out = new Uint16Array(4096);
  for (let idx = 0; idx < 4096; idx++) {
    const comp = [];
    if (set & 1) comp.push(((idx & 0x800) ? idx ^ 0xfff : idx) << 1 & 0xffe);
    if (set & 2) comp.push(idx);
    if (set & 4) comp.push(0xfff);
    const nc = comp.length, cnt = Array.from({ length: 12 }, (_, i) => comp.reduce((a, v) => a + (v >> i & 1), 0));
    let o = 0;
    for (let i = 0; i < 12; i++) {
      if (cnt[i] !== nc) continue;
      let num = 0, den = 0;
      for (let d = -4; d <= 4; d++) { const j = i + d; if (j < 0 || j > 11) continue; num += W[Math.abs(d)] * cnt[j]; den += W[Math.abs(d)]; }
      if (num * 256 >= thr * den * nc) o |= 1 << i;
    }
    out[idx] = o;
  }
  return (EV_COMB[model][set] = out);
}
function evOscWave(x, y, w, h, bits, pw, c, model = 0) { // two turns of the wave the oscillator makes (model: 0 the 6581, 1 the 8580)
  if (!bits) { for (let k = 0; k < w; k += 4) rect(x + k, y + (h >> 1), 2, 1, GREY); return; }
  if (bits & 8) { for (let k = 0; k < w; k += 2) rect(x + k, y + ((k * 2654435761 + (performance.now() / 60 | 0)) >>> 0) % h, 1, 1, c); return; }
  const set = bits & 7, one = set === 1 || set === 2 || set === 4, tab = one ? null : evComb(model, set);
  curve(x, y, w, h, (u) => {
    const idx = Math.min(4095, Math.floor(((u * 2) % 1) * 4096)), high = idx >= Math.round(pw * 4095);       // (the pulse is high past its width, as the chip compares)
    const v = set === 1 ? ((idx & 0x800) ? idx ^ 0xfff : idx) << 1 & 0xffe : set === 2 ? idx : set === 4 ? (high ? 0xfff : 0) : (set & 4) && !high ? 0 : tab[idx];
    return (v / 4095) * 1.7 - 0.85;
  }, c);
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
  const SH = 136;                                       // (its sections a little taller than most, so the clock's row under the machine sits inside PAL's frame)
  section(sx, y, 282, "PAL", GN, SH);
  text(sx, y + 126, "CLOCK", DIM); choice(sx + 32, y + 124, 68, 2, P(EV.CLOCK), ["50", "X2", "X4"], GN);      // (under the machine and its room: 11.11)
  well(sx, Y(13), 104, EVR.H + 4, GN); evMachine(sx + 2, Y(15), 1, V); evRoom(sx + 2, Y(15), 1, V, false);
  hit(sx, Y(13), 104, EVR.H + 4, { tip: "The Evil Genius: the SID chip's brain. Its liquid boils by PAL's frame clock; it laughs while a note sounds; the left screen is the wave leaving the chip, the right one modulator " + (evMod + 1) });
  const x0 = sx + 110, k = evMod, w = val(P(EV.PAL(k, 0))), to = val(P(EV.PAL(k, 1))), chord = w >= 8, own = w === 7;
  // (a word the page's list lacks is the engine's own: an index past the list once stopped the whole page drawing)
  ["1", "2", "3"].forEach((l, i) => button(x0 + i * 15, Y(13), 14, 11, l, i === evMod, { tip: "PAL " + l + ": " + String(EV_WAVEW[val(P(EV.PAL(i, 0)))] || P(EV.PAL(i, 0)).text).toLowerCase() + " to " + String(EV_TO[val(P(EV.PAL(i, 1)))] || P(EV.PAL(i, 1)).text).toLowerCase(), click: () => { evMod = i; } }, GN));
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
  sx += 291; section(sx, y, 150, "OSC", DV, SH);
  for (let n = 0; n < 3; n++) {
    const wx = sx + n * 51, me = n === evOsc, b = EV_BITS[val(P(EV.OSC(n, 0)))], md = val(P(EV.OSC(n, 4)));
    well(wx, Y(13), 48, 38, me ? INK : GREY); evOscWave(wx + 10, Y(17), 35, 30, b, P(EV.OSC(n, 3)).v, me ? DV : DIM, val(P(EV.CHIP)));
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
  sx += 159; section(sx, y, 130, "FILTER", O, SH);
  const mode = val(P(EV.MODE)), fin = val(P(EV.IN));
  const evCut = S.live && S.live.length > 32 && S.live[32] >= 0 ? S.live[32] : P(EV.FREQ).v;      // the cutoff the newest voice has now, its envelope, key and PAL in it (9.5)
  well(sx, Y(13), 130, 40, O); evFilterCurve(sx + 1, Y(14), 128, 38, mode, evCut, P(EV.RES).v, O); text(sx + 3, Y(15), String(val(P(EV.FREQ))), INK);
  pad2(sx, Y(13), 130, 40, 2, P(EV.FREQ), P(EV.RES), "The filter: " + P(EV.MODE).text + ". Drag across for FREQ, up and down for RES");
  evBits(sx, Y(57), ["LP", "BP", "HP"], mode, O, 20, (l, on) => "The filter's " + l + " bit, " + (on ? "lit" : "off") + ". LP and HP together are the notch; none, no filter", (nb) => setInt(2, P(EV.MODE), nb));
  text(sx + 72, Y(59), "IN", DIM);
  evBits(sx + 86, Y(57), ["1", "2", "3"], fin, O, 13, (l, on) => "Oscillator " + l + (on ? " passes through the filter" : " goes round it"), (nb) => setInt(2, P(EV.IN), nb));
  K(EV.FREQ, sx, Y(72), "FREQ", 32); K(EV.RES, sx + 32, Y(72), "RES", 32); K(EV.FENV, sx + 64, Y(72), "ENV", 32); K(EV.KEY, sx + 96, Y(72), "KEY", 32);
  text(sx, Y(114), "CHIP", DIM); choice(sx + 26, Y(112), 70, 2, P(EV.CHIP), ["6581", "8580"], O);
  // ENV: the chip's three envelopes and the filter's, a tab each
  sx += 139; section(sx, y, 104, "ENV", YE, SH);
  ["1", "2", "3", "FILTER"].forEach((l, i) => button(sx + [0, 15, 30, 45][i], Y(13), i < 3 ? 14 : 40, 11, l, i === evEnv, { tip: i < 3 ? "The chip's envelope " + l + ", for oscillator " + l : "The filter's envelope, a software one: the chip has none", click: () => { evEnv = i; } }, YE));
  const ids = evEnv < 3 ? [0, 1, 2, 3].map((f) => EV.ENV(evEnv, f)) : [EV.FA, EV.FD, EV.FS, EV.FR], ps = ids.map(P);
  well(sx, Y(26), 104, 34, YE); envPic(sx + 1, Y(27), 102, 32, ps[0].v, ps[1].v, ps[2].v, ps[3].v, evEnv === 3 ? (S.live ? [S.live[1], S.live[2]] : null) : NOTE, 2, ps,
    evEnv === 3 ? null : [EV_ATK[val(ps[0])], EV_DR[val(ps[1])], 0, EV_DR[val(ps[3])]]);      // the filter's from the engine; a chip's by the newest note's times, the chip's own (9.5)
  ["A", "D", "S", "R"].forEach((l, i) => K(ids[i], sx + i * 26, Y(64), l, 26));
  if (evEnv === 0) numCell(2, P(EV.RESTART), sx, Y(103), 60, "RESTART", YE);     // RESTART on tab 1, LINK on tabs 2 and 3 (11.11 as corrected)
  if (evEnv === 1 || evEnv === 2) { const lp = P(evEnv === 1 ? EV.LINK2 : EV.LINK3), on = val(lp) > 0; button(sx + 64, Y(107), 40, 11, "LINK", on, { tip: "Envelope " + (evEnv + 1) + (on ? " follows envelope 1. Click to give it its own" : " is its own. Click for it to follow envelope 1"), click: () => setInt(2, lp, on ? 0 : 1) }, YE); }
  if (evEnv === 3) K(EV.FENV, sx + 64, Y(98), "ENV", 40);
  // VOICE
  sx += 113; section(sx, y, 111, "VOICE", EV_VI, SH);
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
  if (m === 2) text(x + 4, ty, "CLOCK " + clk + " HZ    FRAME " + (V ? V[1] : 0), DIM);      // ("50 HZ": 11.11)
  else { text(x + 4, ty, "CLOCK " + clk + " HZ", DIM); text(x + 4, ty + 10, "FRAME " + (V ? V[1] : 0), DIM); }
  const fx = x + mw + 18, fw = Math.max(240, Math.min(560, Wd - mw - 18 - 24 - 300)), rh = Math.max(46, Math.min(70, Math.floor((h - 76) / 3)));
  const head = "THE FRAMES: WHAT THE BRAIN WRITES TO THE CHIP, A COLUMN A FRAME";
  text(fx, top + 4, tw(head) <= fw ? head : "THE FRAMES, A COLUMN A FRAME", DIM);
  { const fwid = Math.floor((fw - 2) / 48); for (let f = 0; f < 48; f += 8) text(fx + 2 + f * fwid, top + 15, String(f), DIM); }      // (the frame numbers 0 8 16 .. 40, under the head: 11.11)
  for (let k = 0; k < 3; k++) {
    const w = val(P(EV.PAL(k, 0))), to = val(P(EV.PAL(k, 1))), c = cols[k], ry = top + 26 + k * (rh + 6), own = w === 7;
    const sub = evCaption(k);
    text(fx, ry, (k + 1) + "  " + EV_WAVE[w] + "  >  " + EV_TO[to], c); text(fx + fw - tw(sub), ry, sub, DIM);
    hit(fx, ry, 120, 9, { tip: "Show PAL " + (k + 1) + " in the rack", click: () => { evMod = k; } });
    well(fx, ry + 10, fw, rh - 12, c);
    if (own) evOwnBig(fx + 1, ry + 11, fw - 2, rh - 13, V, k, c);
    else { evStairs(fx + 1, ry + 11, fw - 2, rh - 13, V, k, 48, c, true); pad2(fx + 1, ry + 11, fw - 2, rh - 13, 2, P(EV.PAL(k, 2)), P(EV.PAL(k, 3)), "PAL " + (k + 1) + ". Drag across for SPEED, up and down for DEPTH"); }
  }
  // the chip
  const cx = fx + fw + 24, mode = val(P(EV.MODE)), fin = val(P(EV.IN));
  text(cx, top + 4, "THE CHIP", DIM);
  for (let n = 0; n < 3; n++) {
    const oy = top + 16 + n * 27, b = EV_BITS[val(P(EV.OSC(n, 0)))];
    fillr(cx, oy, 62, 23, OFF); box(cx, oy, 62, 23, DV); text(cx + 3, oy + 2, String(n + 1), DV); evOscWave(cx + 14, oy + 3, 44, 17, b, P(EV.OSC(n, 3)).v, DV, val(P(EV.CHIP)));
    const through = (fin >> n) & 1 && mode, ly = oy + 11;
    rect(cx + 62, ly, through ? 20 : 138, 1, through ? DV : fade(DV, 0.6));
    if (through) rect(cx + 82, Math.min(ly, top + 40), 1, Math.abs(ly - (top + 40)) + 1, DV);
    else rect(cx + 200, Math.min(ly, top + 62), 1, Math.abs(ly - (top + 62)) + 1, fade(DV, 0.6));
  }
  const flx = cx + 104;
  fillr(flx, top + 18, 74, 44, OFF); box(flx, top + 18, 74, 44, O); text(flx + 3, top + 20, "FILTER " + P(EV.MODE).text, O); evFilterCurve(flx + 3, top + 30, 68, 30, mode, S.live && S.live.length > 32 && S.live[32] >= 0 ? S.live[32] : P(EV.FREQ).v, P(EV.RES).v, O);
  rect(cx + 82, top + 40, flx - cx - 82, 1, DV);
  const vx = cx + 226;
  fillr(vx, top + 34, 54, 39, OFF); box(vx, top + 34, 54, 39, EV_VI); text(vx + 3, top + 36, "VOLUME", EV_VI); text(vx + 16, top + 48, "15", INK, 2);
  rect(vx + 54, top + 53, 16, 1, INK); rect(vx + 67, top + 51, 1, 5, INK); rect(vx + 68, top + 52, 1, 3, INK);      // (the arrow out of VOLUME: 11.11)
  rect(flx + 74, top + 44, vx - flx - 74, 1, O); rect(cx + 200, top + 62, vx - cx - 200, 1, fade(DV, 0.6));
  text(cx, top + 106, "REGISTERS, AS LAST WRITTEN", DIM);
  const R = (i) => V ? V[EV.REGS + i] | 0 : 0, age = (i) => V ? V[EV.REGS + 25 + i] : 255, hx = (v, n) => v.toString(16).toUpperCase().padStart(n, "0");
  const rows = [0, 1, 2].map((n) => ["OSC " + (n + 1), [["FREQ", hx(R(n * 7) | R(n * 7 + 1) << 8, 4), [n * 7, n * 7 + 1]], ["PW", hx(R(n * 7 + 2) | (R(n * 7 + 3) & 15) << 8, 4), [n * 7 + 2, n * 7 + 3]],
    ["CTL", hx(R(n * 7 + 4), 2), [n * 7 + 4]], ["AD", hx(R(n * 7 + 5), 2), [n * 7 + 5]], ["SR", hx(R(n * 7 + 6), 2), [n * 7 + 6]]]]);
  rows.push(["FILTER", [["CUT", hx((R(21) & 7) | R(22) << 3, 3), [21, 22]], ["RES", hx(R(23) >> 4, 1), [23]], ["IN", hx(R(23) & 7, 1), [23]], ["MODE", ["OFF", "LP", "BP", "LP+BP", "HP", "NOTCH", "BP+HP", "ALL"][R(24) >> 4 & 7], [24]], ["VOL", hx(R(24) & 15, 1), [24]]]]);
  rows.forEach(([nm, cells], r) => {
    const ry = top + 118 + r * 12; let xx = cx + 44;
    text(cx, ry, nm, r === 3 ? O : DV);
    cells.forEach(([l, v, regs], i) => { const hot = V && V[0] > 0 && regs.some((q) => age(q) < 1); text(xx, ry, l, DIM); text(xx + tw(l) + 4, ry, v, hot ? INK : DIM); xx += [66, 54, 44, 50, 40][i]; });
  });
  { // the bottom row (11.11): the chosen PAL's PAL, TO, SPEED, RANGE, TRIG, FADE
    const k = evMod, w = val(P(EV.PAL(k, 0))), to = val(P(EV.PAL(k, 1))), chord = w >= 8, dp = P(EV.PAL(k, 3)), r = evRange(dp.v), by = top + h - 22 + 16 - 22 + 6;
    const items = [["PAL " + (k + 1), (chord ? "CHORD " : "") + EV_WAVE[w]], ["TO", EV_TO[to]], ["SPEED", P(EV.PAL(k, 2)).text], ["RANGE", chord && evPitch(to) ? (r ? (r > 0 ? "UP " : "DOWN ") + Math.abs(r) + (Math.abs(r) === 1 ? " OCTAVE" : " OCTAVES") : "OFF") : dp.text], ["TRIG", P(EV.PAL(k, 6)).text], ["FADE", P(EV.PAL(k, 5)) ? (P(EV.PAL(k, 5)).v === 0.5 ? "NONE" : P(EV.PAL(k, 5)).text) : ""]];
    items.forEach(([l, v], i) => { text(fx + i * 76, by, l, DIM); text(fx + i * 76, by + 10, fitw(v, 74), GN); });
    hit(fx, by, 6 * 76, 20, { tip: "PAL " + (k + 1) + ": its words. Click a row's name above to show another PAL here" });
  }
  if (!V || !(V[0] > 0)) {                              // the state drawn; what to do is the Info box's (review H)
    text(cx, top + 170, "NOTHING SOUNDS", DIM);
    hit(cx, top + 114, 330, 64, { tip: "The chip's registers: nothing sounds now. Play a note to see them written" });
  }
}
const isQuartet = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "quartet"; };
const PANELS = {
  sub: { w: 706, draw: (x, y) => drawSub(x, y) }, fm: { w: 482, draw: (x, y) => drawFM(x, y) }, pluck: { w: 388, draw: (x, y) => drawPluck(x, y) },
  sampler: { w: 466, draw: (x, y) => drawSampler(x, y) }, drum: { w: 262, draw: (x, y) => drawDrum(x, y) },
  drive: { w: 112, draw: (x, y, dv, m) => drawDrive(x, y, dv, m) }, crush: { w: 112, draw: (x, y, dv, m) => drawCrush(x, y, dv, m) },
  filter: { w: 168, draw: (x, y, dv, m) => drawFilterIns(x, y, dv, m) }, comp: { w: 132, draw: (x, y, dv, m) => drawComp(x, y, dv, m) },
  eq: { w: 150, draw: (x, y, dv, m) => drawEq(x, y, dv, m) }, strip: { w: 142, draw: (x, y, dv, m) => drawPadStrip(x, y, dv, m) },
  chorusfx: { w: (dev, m) => (m && m.get(6) ? 150 : 124), draw: (x, y, dv, m) => drawChorusFx(x, y, dv, m) },
  delayfx: { w: 198, draw: (x, y, dv, m) => drawDelay(x, y, dv, m, "MIX") }, reverbfx: { w: (dv, m) => rvOld(m) ? 198 : 270, draw: drawReverb },
  loop: { w: 250, draw: (x, y, dv, m) => drawLoop(x, y, dv, m) }, gate: { w: 160, draw: (x, y, dv, m) => drawGate(x, y, dv, m) },
  lofi: { w: 284, draw: (x, y, dv, m) => drawLofi(x, y, dv, m) }, multi: { w: 376, draw: (x, y) => drawMulti(x, y) }, zones: { w: 608, draw: (x, y) => drawZones(x, y) },
  ...Object.fromEntries(ECF.map((nm, k) => [nm, { w: ECF_LAY[k] ? ECF_LAY[k].pw : ecfW(k) + ([3, 11, 16].includes(k) ? 14 : 0), draw: (x, y, dv, m) => drawEcf(k, x, y, dv, m) }])),
  tone: { w: 734, draw: (x, y) => drawTone(x, y) }, elasti: { w: 664, draw: (x, y) => drawElasti(x, y) },
  june: { w: 698, draw: (x, y) => drawJune(x, y) }, quartet: { w: 744, draw: (x, y) => drawQuartet(x, y) },
  waves: { w: 1128, draw: (x, y) => drawWaves(x, y) },
  strum: { w: 812, draw: (x, y) => drawStrum(x, y) },
  brackish: { w: 752, draw: (x, y) => drawBrackish(x, y) }, badrec: { w: 752, draw: (x, y) => drawRadio(x, y) },
  evil: { w: 829, draw: (x, y) => drawEvil(x, y) },
  monitor: { w: 146, draw: (x, y, dv, m) => drawMonitor(x, y, dv, m) }, transpose: { w: 96, draw: (x, y, dv, m) => drawTranspose(x, y, dv, m) },      // the MIDI effects (docs/DEVICES-PLAN.md 2.5, 2.6)
  scale: { w: 112, draw: (x, y, dv, m) => drawScale(x, y, dv, m) }, chance: { w: 96, draw: (x, y, dv, m) => drawChanceMfx(x, y, dv, m) },
  mono: { w: 96, draw: (x, y, dv, m) => drawMono(x, y, dv, m) }, harmonize: { w: 122, draw: (x, y, dv, m) => drawHarmonize(x, y, dv, m) },
  arp: { w: 400, draw: (x, y, dv, m) => drawArp(x, y, dv, m) }, repeat: { w: 255, draw: (x, y, dv, m) => drawRepeat(x, y, dv, m) },      // group 2 (DEVICES-PLAN.md 2.1 to 2.5)
  chord: { w: 255, draw: (x, y, dv, m) => drawChord(x, y, dv, m) }, randomnote: { w: 212, draw: (x, y, dv, m) => drawRandomNote(x, y, dv, m) },
  select: { w: 94, draw: (x, y, dv, m) => drawSelect(x, y, dv, m) },
  choralroot: { w: 406, draw: (x, y, dv, m) => drawChoralRoot(x, y, dv, m) }, rake: { w: 196, draw: (x, y, dv, m) => drawRake(x, y, dv, m) },      // group 5 (2.4, 2.7, 2.8)
  griii: { w: 254, draw: (x, y, dv, m) => drawGriii(x, y, dv, m) },
  harmonoscope: { w: 262, draw: (x, y, dv, m) => drawHarmonoscope(x, y, dv, m) },      // docs/HARMONOSCOPE.md
  utility: { w: 232, draw: (x, y, dv, m) => drawUtility(x, y, dv, m) }, widthfx: { w: 230, draw: (x, y, dv, m) => drawWidthFx(x, y, dv, m) },      // the basics (10.7)
  scope: { w: (dev, m) => (dev && dev.blob && dev.blob[0] ? (scFeverDev(m) ? (val(m.get(7)) === SC_ZOE ? 543 : 479) : 393) : 315), draw: (x, y, dv, m) => drawScopeFx(x, y, dv, m) },      // (315 folded, 393 with OPTIONS open: 10.11)
  spectrum: { w: 408, draw: (x, y, dv, m) => drawSpectrumFx(x, y, dv, m) },
  eq8: { w: 520, draw: (x, y, dv, m) => drawEq8(x, y, dv, m) },
  levelgate: { w: 166, draw: (x, y, dv, m) => drawLevelGate(x, y, dv, m) }, stutter: { w: 260, draw: (x, y, dv, m) => drawStutter(x, y, dv, m) },      // the four the review asked for (docs/mockups/fx/new-*.png)
  resonator: { w: 223, draw: (x, y, dv, m) => drawResonator(x, y, dv, m) }, pitch: { w: 267, draw: (x, y, dv, m) => drawPitchFx(x, y, dv, m) },
};
function panelOf(dev, m) {                             // { w, draw, name, plain } for a device of the project
  const y = dev && CAT.byType.get(dev.type), own = y && PANELS[y.panel];
  return own ? { ...own, w: typeof own.w === "function" ? own.w(dev, m) : own.w, name: y.name, plain: false } : { w: plainW(m), draw: drawPlain, name: y ? y.name : "UNKNOWN", plain: true };
}

