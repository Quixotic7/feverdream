// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let fitCut = null, bigCut = [];      // while a large view is drawn: the words cut to fit it (the self-test's bigLabels: none may be)
// ---- devices group 5 (docs/DEVICES-PLAN.md 2.4, 2.7, 2.8): CHORALROOT, RAKE, GRIII
// a number of a MIDI effect's data, under its name, dragged up and down; fmt words it
function blobNum(slot, i, x, y, w, label, lo, hi, c = MIDIC, fmt = (n) => String(n), idle = "", cell = fmt) {      // cell: its word as drawn, where that is shorter than the hint's
  const B = blobOf(slot), n = B(i), v = fitw(cell(B(i)), w - 1);
  const over = hit(x, y - 1, w, 19, { tip: label + " " + fmt(n) + (idle ? " (" + idle + ")" : "") + ". Drag up or right for more, down or left for less", start: () => B(i), drag: (d, v0) => blobSet(slot, i, Math.max(lo, Math.min(hi, v0 + Math.round(upOf(d) / 4)))) });
  text(x, y, fitw(label, w - 1), idle ? GREY : over ? INK : DIM); text(x, y + 9, v, idle ? GREY : c);
  if (over) rect(x, y + 17, tw(v), 1, INK);
}
const CR_TYPES = ["DIM", "MIN", "MAJ", "SUS"], CR_EXTS = ["6", "M7", "MAJ7", "9"], CR_QUAL = ["DIM", "MIN", "MAJ", "SUS", "5", "AUG", "MIN4"];
const CR_VIO = "#9a7cf0", CR_ORA = "#ef8a30", CR_TEAL = "#2db3ad", CR_MODES = ["STRUM", "SLOP", "ARP", "PATTERN", "HARP"];
let crBank = 0, crPerf = 1;
const mfxPName = {};                                     // a MIDI effect's preset's name, as loaded here ("track:id"): ARP's head shows it                              // the chord pads' bank in view; the perform mode ON gives back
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
function crPads(dv, slot, P, z, x, y, pw, ph, cols, nums = false, step = 0) {     // nums: each pad by its number (the rack, 11.8); step: from one pad to the next, where not pw + 1
  const B = blobOf(slot), keys = B(0), n = z ? z[0] : 0, root = z ? z[11] : 60;
  for (let i = 0; i < 8; i++) {
    const px = Math.round(x + (i % cols) * (step || pw + 1)), py = y + Math.floor(i / cols) * (ph + 2), at = 16 + 3 * (crBank * 8 + i), kept = B(at) & 256, pk = B(at) & 255, pr = B(at + 1), pv = B(at + 2);
    fillr(px, py, pw, ph, kept ? (nums ? fade(CR_TEAL, 0.32) : CR_TEAL) : WELL); if (!kept) box(px, py, pw, ph, OFF);
    { const w = kept && !nums ? fitw(crName(pk, pr), pw - 4) : String(crBank * 8 + i + 1); text(nums ? px + ((pw - tw(w)) >> 1) : px + 3, py + ((ph - 7) >> 1), w, kept ? (nums ? CR_TEAL : PAPER) : GREY); }
    const tip = kept ? "CHORD PAD " + (crBank * 8 + i + 1) + ": " + crName(pk, pr) + ". Click to play it; right-click to clear it" : "CHORD PAD " + (crBank * 8 + i + 1) + ": empty." + (n ? " Click to keep the chord sounding here" : " Play a chord, then click to keep it here");
    const over = hit(px, py, pw, ph, { tip, sets: true,
      start: () => { if (kept) { blobSet(slot, 0, pk); setInt(dv, P(1), pv); send("w_midiin", sel.t, 0x90, pr, 100); } return 0; },
      end: () => { if (kept) send("w_midiin", sel.t, 0x80, pr, 0); },
      click: () => { if (!kept && n) { blobSet(slot, at, keys | 256); blobSet(slot, at + 1, root); blobSet(slot, at + 2, val(P(1))); } },
      menu: () => { if (kept) { blobSet(slot, at, 0); blobSet(slot, at + 1, 0); blobSet(slot, at + 2, 0); say("CHORD PAD " + (crBank * 8 + i + 1) + " CLEARED."); } } });
    if (over) box(px, py, pw, ph, INK);
  }
}
function crTonic2(dv, P, x, y, kw, kh) {                // KEY's tonic as a piano of one octave, two rows, each key with its letter (11.8)
  const kon = val(P(3)) > 0, cur = kon ? val(P(3)) - 1 : -1, c = MIDIC;
  [[1, "C#", 0], [3, "D#", 1], [6, "F#", 3], [8, "G#", 4], [10, "A#", 5]].forEach(([k, n, i]) => {
    const bx = x + i * (kw + 1) + ((kw + 1) >> 1) + 1, on = k === cur, over = hit(bx, y, kw - 2, kh, { tip: "KEY's tonic " + n + (on ? ": chosen" : ". Click to choose it"), click: () => setInt(dv, P(3), k + 1) });
    fillr(bx, y, kw - 2, kh, on ? c : OFF); if (over) box(bx, y, kw - 2, kh, INK); text(bx + ((kw - 2 - tw(n)) >> 1), y + ((kh - 7) >> 1), n, on ? PAPER : DIM);
  });
  "CDEFGAB".split("").forEach((n, i) => {
    const k = [0, 2, 4, 5, 7, 9, 11][i], bx = x + i * (kw + 1), by = y + kh + 2, on = k === cur, over = hit(bx, by, kw, kh, { tip: "KEY's tonic " + n + (on ? ": chosen" : ". Click to choose it"), click: () => setInt(dv, P(3), k + 1) });
    fillr(bx, by, kw, kh, on ? c : GREY); if (over) box(bx, by, kw, kh, INK); text(bx + ((kw - tw(n)) >> 1), by + ((kh - 7) >> 1), n, on ? PAPER : INK);
    if (!kon && crTonic[dv] === k + 1) box(bx + 2, by + 2, kw - 4, kh - 4, c);      // (KEY off: the tonic ON brings back)
  });
}
function crBankHit(x, y, w) {                            // "BANK 1", right-aligned in w; a click for the next
  const bl = "BANK " + (crBank + 1), over = hit(x + w - tw(bl) - 1, y - 1, tw(bl) + 2, 10, { tip: bl + " of 8. Click for the next", click: () => { crBank = (crBank + 1) % 8; } });
  text(x + w - tw(bl), y, bl, over ? INK : CR_TEAL);
}
// the values a perform mode has: [kind, id or data number, label, low, high, words]; kind "p" a value, "b" its data
function crModeCells(pf) {
  const pct = (n) => n + " %", sgn = (n) => (n > 0 ? "+" : "") + n;
  return pf === 2 ? [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"], ["b", 2, "AMOUNT", 0, 100, pct]]
    : pf === 3 ? [["p", 11, "DIV"], ["p", 12, "ORDER"], ["p", 13, "RANGE"], ["p", 14, "GATE"], ["b", 3, "SWING", 50, 75, pct]]
    : pf === 4 ? [["p", 11, "DIV"], ["b", 4, "PATTERN", 1, 12], ["p", 13, "RANGE"], ["p", 14, "GATE"], ["b", 5, "ROTATE", -5, 6, sgn], ["b", 3, "SWING", 50, 75, pct]]
    : pf === 5 ? [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"], ["p", 14, "GATE"]]
    : [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"]];
}
function crCell(dv, slot, P, e, x, y, w, idle) {
  if (e[0] === "p") numCell(dv, P(e[1]), x, y, w, e[2], MIDIC, idle); else blobNum(slot, e[1], x, y, w, e[2], e[3], e[4], MIDIC, e[5], idle);
}
// CHORALROOT in the rack, as mock-up 05 draws it (docs/DEVICES-PLAN.md 11.8, 11.14): CHORD (the eight keys, VOICING
// and BASS as knobs, the BASS and LOCK keys, the 6TH key under them); KEY (ON, MAJ / MIN, the chord's name and notes,
// the notes on keys, the tonic as a two-row piano with letters, PADS numbered with BANK); PERFORM (ON, the five
// modes, the mode's values as knobs, HOLD and RETRIG, STYLE, EXT, SECRET)
function drawChoralRoot(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, slot = mfxSlot(dv), B = blobOf(slot), z = zView(slot);
  if (!P(15)) return;
  const keys = B(0), sx = x + 3, sy = y + 3;
  section(sx, sy, 116, "CHORD", c, 128);
  { // the eight keys: types over extensions, names above and below (ckeys: 28 by 24, 29 apart)
    for (let k = 0; k < 8; k++) {
      const col = k % 4, row = k >> 2, kc = row ? CR_ORA : CR_VIO, on = keys >> k & 1, kx = sx + col * 29, ky = y + 23 + row * 26, nm = (row ? CR_EXTS : CR_TYPES)[col];
      fillr(kx, ky, 28, 24, on ? kc : fade(kc, 0.32)); if (crKeyHit(dv, slot, P, kx, ky, 28, 24, k, nm) || on) box(kx, ky, 28, 24, INK);
      text(kx + ((28 - tw(nm)) >> 1), row ? y + 76 : y + 14, nm, on ? kc : DIM);
    }
  }
  knobCell(dv, P(1), sx, y + 90, "VOICING", 38); knobCell(dv, P(2), sx + 38, y + 90, "BASS", 38);
  { const six = val(P(7)) === 1; button(sx + 82, y + 83, 34, 10, "6TH", six, { tip: "6TH: " + (six ? "an octave up. Click for as played" : "as played. Click for an octave up"), click: () => setInt(dv, P(7), six ? 0 : 1), menu: pmenu(dv, P(7)) }, c); }      // (a key beside the extension keys: 11.14)
  button(sx + 82, y + 96, 34, 10, "BASS", val(P(2)) > 0, { tip: val(P(2)) ? "BASS is on: the root again, low. Click to switch it off" : "BASS is off. Click for the root again an octave under the chord", click: () => setInt(dv, P(2), val(P(2)) ? 0 : 3) }, c);
  button(sx + 82, y + 109, 34, 10, "LOCK", val(P(0)) === 1, { tip: val(P(0)) ? "LOCK is on: a chord key stays down until clicked again. Click to switch it off" : "LOCK is off: a chord key counts while held. Click to switch it on", click: () => setInt(dv, P(0), val(P(0)) ? 0 : 1) }, c);
  const kx = sx + 125, kon = val(P(3)) > 0, n = z ? z[0] : 0, root = z ? z[11] : 60;
  section(kx, sy, 100, "KEY", c, 128);
  button(kx + 24, y + 2, 18, 9, "ON", kon, { tip: kon ? "KEY is on: roots snap to " + P(3).text + " " + P(4).text + ". Click to switch it off" : "KEY is off: a root alone is a single note. Click to switch it on", click: () => crKeyOn(dv, P, kon) }, c);
  ["MAJ", "MIN"].forEach((wd, i) => button(kx + 54 + i * 23, y + 2, 22, 9, wd, val(P(4)) === i, { tip: "KEY's scale: " + (i ? "minor" : "major"), click: () => setInt(dv, P(4), i) }, c));
  well(kx, y + 14, 100, 38, c);
  const nm = n ? crName(z[12] ? keys : 0, root, z[12] - 1) : "";
  if (n) { text(kx + 5, y + 18, fitw(nm, 45), INK, 2); text(kx + 5, y + 32, fitw(Array.from({ length: n }, (_, i) => noteOf(z[1 + i])).join(" "), 92), DIM); }
  else text(kx + 5, y + 22, "-", GREY, 2);
  hit(kx, y + 14, 100, 38, { tip: n ? "The chord sounding: " + nm + ", " + namesSaid(Array.from({ length: n }, (_, i) => z[1 + i])) : "No chord sounding" });
  { const lo = n ? Math.floor(Math.min(...Array.from({ length: n }, (_, i) => z[1 + i])) / 12) * 12 : 48;      // the notes on 24 keys, a colour a zone: types violet, extensions orange, the bass teal
    for (let i = 0; i < 24; i++) { const p = lo + i, blk = [1, 3, 6, 8, 10].includes(p % 12); let col = blk ? OFF : DIM;
      for (let j = 0; n && j < n; j++) if (z[1 + j] === p) col = j >= 3 ? CR_ORA : CR_VIO;
      if (n && z[13] && p === z[13] - 1) col = CR_TEAL;
      rect(kx + 2 + i * 4, y + 42, 3, 8, col); } }
  crTonic2(dv, P, kx + 1, y + 56, 13, 11);
  text(kx, y + 86, "PADS", DIM); crBankHit(kx, y + 86, 100);
  crPads(dv, slot, P, z, kx, y + 96, 24, 13, 4, true, 25.34);
  const px = kx + 109, pf = val(P(9)), pon = pf > 0;
  if (pon) crPerf = pf;
  section(px, sy, 154, "PERFORM", c, 128);
  button(px + 134, y + 2, 20, 9, "ON", pon, { tip: pon ? "PERFORM is on: " + CR_MODES[pf - 1] + ". Click to play chords at once" : "PERFORM is off: the chord at once. Click to play it in time", click: () => setInt(dv, P(9), pon ? 0 : crPerf) }, c);
  CR_MODES.forEach((wd, i) => button(px, y + 15 + i * 13, 44, 11, wd, (pon ? pf : crPerf) === i + 1, { tip: "PERFORM " + wd + (pf === i + 1 ? ": in use" : ". Click to use it"), click: () => setInt(dv, P(9), i + 1) }, c));
  const cells = crModeCells(pon ? pf : crPerf).slice(0, 6);
  if (cells.length < 6) cells.splice(5, 0, ...cells.splice(cells.length - 1, 1, ...Array(6 - cells.length).fill(null)));     // (CHANCE, the last, in the last column: AMOUNT and CHANCE side by side touch)
  cells.forEach((e, k) => {      // the mode's values as knobs (11.8): a value's own knob, a data number's a knob of the page's
    if (!e) return;
    const kx2 = px + 48 + (k % 3) * 35 - 3, ky = y + 14 + Math.floor(k / 3) * 37;      // (41 wide about the picture's 35: PATTERN, AMOUNT and CHANCE named whole)
    if (e[0] === "p") knobCell(dv, P(e[1]), kx2, ky, e[2], 41, pon ? "" : "PERFORM is off");
    else { const v = B(e[1]), lo = e[3], hi = e[4], f = e[5] || ((q) => String(q));
      tknobB(slot, e[1], kx2, ky, e[2], lo, hi, f(v), pon ? "" : "PERFORM is off", 41); }
  });
  { const mode = pon ? pf : crPerf;
    button(px + 50, y + 90, 50, 10, "HOLD", !!(B(6) & 1), { tip: mode !== 3 ? "HOLD is ARP's" : B(6) & 1 ? "HOLD is on: the arp goes on after the root is let go. Click to switch it off" : "Click for an arp that goes on after the root is let go", click: () => blobSet(slot, 6, B(6) & 1 ? 0 : 1) }, c);
    button(px + 102, y + 90, 50, 10, "RETRIG", !!(B(7) & 1), { tip: B(7) & 1 ? "RETRIG is on: a new root starts the walk from its first note. Click to switch it off" : "Click for a new root to start the walk from its first note", click: () => blobSet(slot, 7, B(7) & 1 ? 0 : 1) }, c); }
  numCell(dv, P(5), px, y + 106, 44, "STYLE", c); numCell(dv, P(6), px + 46, y + 106, 62, "EXT", c); numCell(dv, P(8), px + 110, y + 106, 44, "SECRET", c);
}
// a knob for a MIDI effect's data number (CHORALROOT's AMOUNT, SWING, PATTERN, ROTATE as knobs, 11.8): dragged up and down
function tknobB(slot, i, x, y, label, lo, hi, shown, idle = "", cw = 35) {
  const B = blobOf(slot), v = B(i), over = hit(x, y, cw, 34, { tip: label + " " + shown + (idle ? " (" + idle + ")" : "") + ". Drag up or right for more, down or left for less", start: () => v, drag: (d, v0) => blobSet(slot, i, Math.max(lo, Math.min(hi, v0 + Math.round(upOf(d) / 4)))) });
  text(x + ((cw - tw(label)) >> 1), y, label, idle ? GREY : over ? INK : DIM);
  knob(x + ((cw - 13) >> 1), y + 10, (v - lo) / Math.max(1, hi - lo), idle ? GREY : over ? tcol(sel.t) : INK, 13);
  text(x + ((cw - tw(shown)) >> 1), y + 26, shown, idle ? GREY : INK);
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
    if (names && i < 28) { const nm = noteOf(p), [lx, ly] = at(i / n + wob, R - Math.round(20 * k)); text(lx - (tw(nm) >> 1), ly - 3, nm, DIM); }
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
  // the steps are the engine's, stopped or running: in MAPS the map's own pattern at the present X, Y and density, never
  // Euclid's spread (the lead's ruling on section 11); the page's Euclid only before the engine has answered
  const zl = z && z[20 + v], len = zl ? Math.max(1, Math.min(32, z[20 + v])) : Math.max(1, Math.min(32, B(8 * v + 2) || 16)), rot = B(8 * v + 1), muted = B(8 * v + 7), me = v === grSel, d = Math.max(2, Math.round(R / 9));
  const base = zl ? [] : grEuclid(Math.round(val(P(v)) / 255 * len), len, rot), bits = zl ? z[4 * v] | z[4 * v + 1] << 8 | z[4 * v + 2] << 16 | z[4 * v + 3] << 24 : 0, pos = z ? z[16 + v] : -1;
  well(rx, y, w, h, me ? INK : c);
  for (let s = 0; s < len; s++) {
    const u = s / len, px = cx + Math.round(R * Math.sin(u * 2 * Math.PI)), py = cy - Math.round(R * Math.cos(u * 2 * Math.PI));
    const on = zl ? (bits >>> s & 1) : base[s], extra = false, now = playing && s === pos;
    rect(px - (d >> 1), py - (d >> 1), now ? d + 1 : d, now ? d + 1 : d, muted ? GREY : now ? INK : on ? (extra ? fade(c, 0.5) : c) : OFF);
  }
  const word = z && z[24] >> v & 1 ? "DROP" : muted ? "MUTE" : "";
  if (word) text(cx - (tw(word) >> 1), cy - 3, word, GREY);
  hit(rx, y, w, h, { tip: GR_V[v] + ": " + (zl ? Array.from({ length: len }, (_, s) => bits >>> s & 1).reduce((a, b) => a + b, 0) : Math.round(val(P(v)) / 255 * len)) + " hits in " + len + " steps" + (muted ? ", muted" : "") + (me ? ", chosen" : ". Click to choose it") + "; double-click to mute it", click: () => { grSel = v; }, dbl: () => blobSet(slot, 8 * v + 7, muted ? 0 : 1) });
}
function grKeepB(slot, P) {                              // what is set now kept as SCENE B
  const B = blobOf(slot);
  blobSet(slot, 33, val(P(4))); blobSet(slot, 34, Math.round(P(5).v * 100)); blobSet(slot, 35, Math.round(P(6).v * 75));
  for (let v = 0; v < 4; v++) { blobSet(slot, 36 + 3 * v, val(P(v))); blobSet(slot, 37 + 3 * v, B(8 * v + 1)); blobSet(slot, 38 + 3 * v, B(8 * v + 2) || 16); }
  if (P(11)) { blobSet(slot, 48, val(P(11))); blobSet(slot, 49, val(P(12))); }      // (the map's place too: SCENE slides it, 2.8)
  blobSet(slot, 32, 1); say("SCENE B KEPT.");
}
// a voice's numbers (the chosen one's), from x in rows of cols, each w wide
function grVoice(slot, x, y, w, cols = 6, v = grSel) {
  const vb = 8 * v, c = MIDIC;
  [[0, "RATE", 0, 8, (n) => GR_RATE[n] || "1/1"], [1, "ROTATE", -31, 31], [2, "LENGTH", 1, 32], [3, "NOTE", 0, 127, (n) => noteOf(n)], [5, "V LOW", 1, 127], [6, "V HIGH", 1, 127]]
    .forEach(([i, l, a, b, f], k) => blobNum(slot, vb + i, x + (k % cols) * w, y + Math.floor(k / cols) * 21, w - 1, l, a, b, c, f));
}
// GRIII's MAP (11.6): the square with its grid, the dot where MAP X and Y are, dragged; X across, Y up
function grMap(dv, P, x, y, w, words) {
  const c = MIDIC, X = P(11), Yv = P(12);
  if (!X) return;
  well(x, y, w, w, c);
  for (let k = 1; k < 5; k++) { rect(x + Math.round(k * w / 5), y + 1, 1, w - 2, OFF); rect(x + 1, y + Math.round(k * w / 5), w - 2, 1, OFF); }
  const d = w > 60 ? 9 : 5, px = x + 1 + Math.round(val(X) / 255 * (w - 2 - d)), py = y + 1 + Math.round((1 - val(Yv) / 255) * (w - 2 - d));
  const euclid = val(P(10)) === 1;
  fillr(px, py, d, d, euclid ? GREY : INK);
  hit(x, y, w, w, { tip: "MAP: X " + val(X) + ", Y " + val(Yv) + (euclid ? ". MODE is EUCLID: the map is not played" : "") + ". Drag the dot: across for the style, up for how busy",
    start: (p) => { const set = (q) => { setInt(dv, X, Math.round(clamp((q.x - OX - x - d / 2) / (w - 2 - d)) * 255)); setInt(dv, Yv, Math.round(clamp(1 - (q.y - y - d / 2) / (w - 2 - d)) * 255)); }; set(p); return set; },
    drag: (dd, set) => set(mouse), menu: pmenu(dv, X) });
  if (words) text(x + 4, y + 4, "MAP  X " + val(X) + "  Y " + val(Yv), DIM);
}
const grSceneWords = (P) => { const v = P(9) ? P(9).v : 0; return v <= 0.001 ? "A" : v >= 0.999 ? "B" : "A>B " + Math.round(v * 100) + " %"; };
// GRIII's two held keys (11.6, the lead's ruling): FILL is on while held, never latched; DROP is at 80 while held and
// back at its knob's value when let go. The knob stays the value
let grDropKept = null;
function grHeld(dv, P, x, y, w, word, c) {
  const fill = word.startsWith("FILL"), p = P(fill ? 7 : 8), on = fill ? val(p) === 1 : grDropKept !== null;
  const over = hit(x, y, w, 10, { tip: fill ? word + ": half as dense again while held" : "DROP (HOLD): " + p.text + "; at 80 while held, back to its knob when let go",
    start: () => { if (fill) setInt(dv, p, 1); else { grDropKept = val(p); setInt(dv, p, 80); } say(fill ? "FILL." : "DROP 80."); return 0; }, drag: () => {},
    end: () => { if (fill) setInt(dv, p, 0); else if (grDropKept !== null) { setInt(dv, p, grDropKept); grDropKept = null; } } });
  fillr(x, y, w, 10, on ? c : OFF); if (over) box(x, y, w, 10, INK); text(x + ((w - tw(word)) >> 1), y + 2, word, on ? PAPER : c);
}
// GRIII in the rack, as mock-up 05 draws it (docs/DEVICES-PLAN.md 11.6, 11.14): the four voices' rings, each its
// density under it; the MAP with "MAP" and "X.. Y.."; MAPS / EUCLID; FILL; DROP; the SCENE readout; CHAOS, SWING,
// HUMAN, SCENE and DROP as knobs. The chosen voice's row has left the rack (11.14); double-click a ring to mute it
function drawGriii(x, y, dv, m) {
  const P = (i) => m.get(i), c = MIDIC, slot = mfxSlot(dv), B = blobOf(slot);
  if (!P(12)) return;
  for (let v = 0; v < 4; v++) { grRing(slot, P, v, x + v * 48, y, 46, 46); knobCell(dv, P(v), x + v * 48 + 4, y + 50, GR_V[v], 38); }
  grMap(dv, P, x + 196, y, 46, false);
  text(x + 196 + ((46 - tw("MAP")) >> 1), y + 50, "MAP", DIM);
  { const w = "X" + val(P(11)) + " Y" + val(P(12)); text(x + 196 + ((46 - tw(w)) >> 1), y + 60, w, c); }
  { let bx = x; ["MAPS", "EUCLID"].forEach((wd, i) => { const bw = tw(wd) + 8, on = val(P(10)) === i; button(bx, y + 88, bw, 10, wd, on, { tip: "MODE " + wd + (on ? ", as it is" : ". Click for it"), click: () => { setInt(dv, P(10), i); say("GRIII PLAYS " + (i ? "EUCLID RINGS." : "THE MAPS.")); }, menu: pmenu(dv, P(10)) }, c); bx += bw + 1; }); }
  grHeld(dv, P, x + 76, y + 88, 28, "FILL", c);
  grHeld(dv, P, x + 106, y + 88, 32, "DROP", c);
  text(x + 146, y + 90, "SCENE " + grSceneWords(P), DIM);
  [[4, "CHAOS"], [6, "SWING"], [5, "HUMAN"], [9, "SCENE"], [8, "DROP"]].forEach(([id, l], k) => knobCell(dv, P(id), x + k * 48, y + 102, l, 46, id === 9 && !B(32) ? "no scene B kept" : ""));
}
// CHORALROOT's large view, as mock-up 08 draws it (11.8, 11.14): the chord keys large; VOICING and BASS stacked beside
// them with the BASS and LOCK keys; STYLE, EXT, SECRET as rows of keys; the chord large with its notes coloured and
// "BASS F1"; KEY ON, MAJ / MIN and the tonic piano; 6TH as a key and CHANCE; the chord pads by name with BANK keys 1
// to 8; PERFORM's modes as a list of rows with dots, each its values, PATTERN's twelve keys; the chord on a keyboard,
// a colour a zone, C0 to C6. The head is the chord's line
const crHead = (slot) => { const z = zView(slot), B = blobOf(slot), m = mfxp[slot], P = (i) => m.get(i); if (!P(15)) return ""; const n = z ? z[0] : 0;
  const ch = n ? crName(z[12] ? B(0) : 0, z[11], z[12] - 1) : "NO CHORD"; return ch + (val(P(3)) > 0 ? " IN " + NOTES[val(P(3)) - 1] + (val(P(4)) ? " MINOR" : " MAJOR") : ""); };
const CR_ROWS = [["STRUM", 36, [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"]]], ["SLOP", 58, [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"], ["b", 2, "AMOUNT", 0, 100, (n) => n + " %"]]],
  ["ARP", 80, [["p", 11, "DIV"], ["p", 12, "ORDER"], ["p", 13, "RANGE"], ["p", 14, "GATE"], ["b", 3, "SWING", 50, 75, (n) => n + " %"], ["h", 6, "HOLD"], ["h", 7, "RETRIG"]]],
  ["PATTERN", 102, [["p", 11, "DIV"], ["p", 13, "RANGE"], ["p", 14, "GATE"], ["b", 5, "ROTATE", -5, 6, (n) => (n > 0 ? "+" : "") + n], ["b", 3, "SWING", 50, 75, (n) => n + " %"], ["h", 7, "RETRIG"]]],
  ["HARP", 144, [["p", 10, "RATE"], ["p", 12, "DIR"], ["p", 13, "RANGE"], ["p", 14, "GATE"]]]];
function drawChoralRootBig(x, top, Wd, h, d) {
  const slot = d.at, m = mfxp[slot], P = (i) => m.get(i), dv = 18 + slot, z = zView(slot), c = MIDIC, B = blobOf(slot);
  if (!P(15)) return;
  inkTo(c);
  const Y0 = top - 16, gx = x + 8, keys = B(0), n = z ? z[0] : 0, root = z ? z[11] : 60;
  for (let k = 0; k < 8; k++) {                          // the chord keys large: 46 by 44, 48 apart
    const col = k % 4, row = k >> 2, kc = row ? CR_ORA : CR_VIO, on = keys >> k & 1, kx = gx + col * 48, ky = Y0 + 29 + row * 46, nm = (row ? CR_EXTS : CR_TYPES)[col];
    fillr(kx, ky, 46, 44, on ? kc : fade(kc, 0.32)); if (crKeyHit(dv, slot, P, kx, ky, 46, 44, k, nm) || on) box(kx, ky, 46, 44, INK);
    text(kx + ((46 - tw(nm)) >> 1), row ? Y0 + 122 : Y0 + 20, nm, on ? kc : DIM);
  }
  const vx = x + 210;
  knobCell(dv, P(1), vx, Y0 + 26, "VOICING", 48, "", 27); knobCell(dv, P(2), vx, Y0 + 80, "BASS", 48, "", 19);
  button(vx + 2, Y0 + 124, 44, 10, "BASS", val(P(2)) > 0, { tip: val(P(2)) ? "BASS is on: the root again, low. Click to switch it off" : "BASS is off. Click for the root again an octave under the chord", click: () => setInt(dv, P(2), val(P(2)) ? 0 : 3) }, c);
  button(vx + 2, Y0 + 142, 44, 11, "LOCK", val(P(0)) === 1, { tip: "LOCK: chord keys stay down until clicked again", click: () => setInt(dv, P(0), val(P(0)) ? 0 : 1) }, c);
  [[5, "STYLE", ["SIMPLE", "ADVANCED", "FREE"]], [6, "EXT", ["ADD NOTE", "PLAY CHORD"]], [8, "SECRET", ["OFF", "SIMPLE", "ALL"]]].forEach(([id, l, opts], i) => {      // as rows of keys (11.8)
    text(gx, Y0 + 144 + i * 13, l, DIM);
    opts.forEach((wd, k) => button(gx + 44 + k * 51, Y0 + 142 + i * 13, 50, 11, wd, val(P(id)) === k, { tip: l + " " + wd + (val(P(id)) === k ? ", as it is" : ". Click for it"), click: () => setInt(dv, P(id), k), menu: pmenu(dv, P(id)) }, c));
  });
  const cx = x + 282;
  well(cx, Y0 + 20, 150, 62, c);
  if (n) {
    text(cx + 8, Y0 + 27, fitw(crName(z[12] ? keys : 0, root, z[12] - 1), 44), INK, 3);
    let tx = cx + 8; for (let j = 0; j < n; j++) { const w = noteOf(z[1 + j]); text(tx, Y0 + 56, w, j >= 3 ? CR_ORA : CR_VIO); tx += tw(w + "  "); }
    if (z[13]) text(cx + 8, Y0 + 68, "BASS " + noteOf(z[13] - 1), c);
  } else text(cx + 8, Y0 + 34, "-", GREY, 3);
  const kon = val(P(3)) > 0;
  text(cx, Y0 + 93, "KEY", DIM);
  button(cx + 24, Y0 + 91, 22, 11, "ON", kon, { tip: kon ? "KEY is on. Click to switch it off" : "KEY is off: a root alone is a single note. Click to switch it on", click: () => crKeyOn(dv, P, kon) }, c);
  ["MAJ", "MIN"].forEach((wd, i) => button(cx + 92 + i * 29, Y0 + 91, 28, 11, wd, val(P(4)) === i, { tip: "KEY's scale: " + (i ? "minor" : "major"), click: () => setInt(dv, P(4), i) }, c));
  crTonic2(dv, P, cx, Y0 + 106, 20, 15);
  { const six = val(P(7)) === 1; text(cx, Y0 + 150, "6TH", DIM); button(cx, Y0 + 160, 70, 11, six ? "OCTAVE UP" : "AS PLAYED", six, { tip: "6TH: " + (six ? "an octave up. Click for as played" : "as played. Click for an octave up"), click: () => setInt(dv, P(7), six ? 0 : 1), menu: pmenu(dv, P(7)) }, c); }      // (a key: 11.14)
  numCell(dv, P(15), cx + 76, Y0 + 150, 60, "CHANCE", c);
  const qx = cx + 170;
  text(qx, Y0 + 20, "CHORD PADS", DIM);
  crPads(dv, slot, P, z, qx, Y0 + 30, 40, 26, 4, false, 42);
  text(qx, Y0 + 93, "BANK", DIM);
  for (let i = 0; i < 8; i++) button(qx + i * 21, Y0 + 104, 20, 11, String(i + 1), crBank === i, { tip: "Bank " + (i + 1) + " of the chord pads", click: () => { crBank = i; } }, CR_TEAL);
  const rx = x + 640, pf = val(P(9)), pon = pf > 0;
  if (pon) crPerf = pf;
  text(rx, Y0 + 20, "PERFORM", DIM);
  button(rx + 52, Y0 + 18, 22, 11, "ON", pon, { tip: pon ? "PERFORM is on. Click to play chords at once" : "PERFORM is off. Click to play chords in time", click: () => setInt(dv, P(9), pon ? 0 : crPerf) }, c);
  CR_ROWS.forEach(([nm, ry, items], i) => {
    const on = (pon ? pf : crPerf) === i + 1, live = on && pon;
    if (on) rect(rx - 4, Y0 + ry - 3, 396, 23, fade(c, 0.14));
    hit(rx - 4, Y0 + ry - 3, 66, 23, { tip: "PERFORM " + nm + (on ? ": chosen" : ". Click to use it"), click: () => setInt(dv, P(9), i + 1) });
    fillr(rx, Y0 + ry + 1, 6, 6, live ? c : GREY); text(rx + 12, Y0 + ry, nm, on ? INK : DIM);
    items.forEach((e, k) => {
      const ix = rx + 70 + k * 46, iy = Y0 + ry, lab = on ? DIM : GREY, vc = on ? c : DIM;
      if (e[0] === "h") { const v = B(e[1]) & 1, over = hit(ix, iy - 1, 44, 19, { tip: e[2] + " " + (v ? "on" : "off") + ". Click for " + (v ? "off" : "on"), click: () => blobSet(slot, e[1], v ? 0 : 1) });      // HOLD and RETRIG as ON / OFF values (11.8)
        text(ix, iy, e[2], over ? INK : lab); text(ix, iy + 10, v ? "ON" : "OFF", vc); }
      else if (e[0] === "p") numCell(dv, P(e[1]), ix, iy, 44, e[2], vc);
      else blobNum(slot, e[1], ix, iy + 1, 44, e[2], e[3], e[4], vc, e[5]);
    });
  });
  for (let i = 0; i < 12; i++) { const on = B(4) === i + 1; button(rx + 70 + i * 23, Y0 + 126, 21, 11, String(i + 1), on, { tip: "PATTERN " + (i + 1) + (on ? ", chosen" : ". Click for it"), click: () => blobSet(slot, 4, i + 1) }, DIM); }      // PATTERN's twelve keys
  { const kx0 = x + 8, kw = 14, ky = Y0 + 188;              // the chord on the keys, a colour a zone; C0 to C6
    for (let i = 0; i < 73; i++) { const p = 12 + i, blk = [1, 3, 6, 8, 10].includes(p % 12); let col = blk ? OFF : DIM;
      for (let j = 0; n && j < n; j++) if (z[1 + j] === p) col = j >= 3 ? CR_ORA : CR_VIO;
      if (n && z[13] && p === z[13] - 1) col = c;
      rect(kx0 + i * kw, ky, kw - 1, 16, col); }
    if (n) { const lo = Math.min(...Array.from({ length: n }, (_, j) => z[1 + j])) - 12, rng = val(P(13)); rect(kx0 + lo * kw, ky + 18, Math.min(73 - lo, 12 * rng) * kw - 1, 2, CR_VIO); if (z[13]) rect(kx0 + (z[13] - 1 - 12) * kw, ky + 18, kw - 1, 2, c); }
    for (let o = 0; o < 7; o++) text(kx0 + o * 12 * kw, ky + 23, "C" + o, DIM); }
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
// GRIII's large view, as mock-up 07 draws it (11.6, 11.14): a column a voice, its ring large with its name, its
// density, and its numbers NOTE, RATE, LAYER, VEL (LOW to HIGH), then ROTATE, LENGTH; the MAP large; along the
// bottom MAPS / EUCLID, FILL (HOLD), DROP, the SCENE slider from A to B with KEEP B beside it, CHAOS, SWING, HUMANIZE
const GR_LAYER = ["BD", "SD", "HH"];
function drawGriiiBig(x, top, Wd, h, d) {
  const slot = d.at, m = mfxp[slot], P = (i) => m.get(i), dv = 18 + slot, B = blobOf(slot), c = MIDIC;
  if (!P(12)) return;
  inkTo(c);
  const Y0 = top - 16, cw = 150, by = top + h - 22;
  for (let v = 0; v < 4; v++) {
    const vx = x + 6 + v * cw, vb = 8 * v;
    rect(vx, Y0 + 18, cw - 8, 150, fade(c, 0.12));
    grRing(slot, P, v, vx + 10, Y0 + 26, cw - 28, 106);
    box(vx, Y0 + 18, cw - 8, 150, v === grSel ? INK : fade(c, 0.45));
    text(vx + 71 - (tw(GR_V[v]) >> 1), Y0 + 74, GR_V[v], INK);
    { const dw = Math.max(38, tw("DENSITY") + 3); knobCell(dv, P(v), vx + cw - 8 - dw, Y0 + 20, "DENSITY", dw); }      // (the four density knobs stay: 11.14; the cell as wide as its word)
    const lw = Math.max(28, tw("LAYER") + 2);           // (no label cut: the lead)
    blobNum(slot, vb + 3, vx + 5, Y0 + 138, 28, "NOTE", 0, 127, c, (n) => noteOf(n), "", (n) => noteFit(n, 27));
    blobNum(slot, vb + 0, vx + 35, Y0 + 138, 28, "RATE", 0, 8, c, (n) => GR_RATE[n] || "1/1");
    blobNum(slot, vb + 4, vx + 65, Y0 + 138, lw, "LAYER", 0, 2, c, (n) => GR_LAYER[n] || "BD");
    { const lo = B(vb + 5) || 1, hi = B(vb + 6) || 127, vx2 = vx + 65 + lw + 6, over = hit(vx2, Y0 + 137, 38, 19, { tip: "VEL " + lo + " to " + hi + ". Drag up or down to move the range; Shift and drag for its high end alone",
        start: () => [lo, hi], drag: (dd, v0) => { const k = Math.round(upOf(dd) / 4); if (mods.shift) blobSet(slot, vb + 6, Math.max(v0[0], Math.min(127, v0[1] + k))); else { const kk = Math.max(1 - v0[0], Math.min(127 - v0[1], k)); blobSet(slot, vb + 5, v0[0] + kk); blobSet(slot, vb + 6, v0[1] + kk); } } });
      text(vx2, Y0 + 138, "VEL", over ? INK : DIM); text(vx2, Y0 + 147, lo + "-" + hi, c); }
    blobNum(slot, vb + 1, vx + 5, Y0 + 172, 40, "ROTATE", -31, 31, c);
    blobNum(slot, vb + 2, vx + 50, Y0 + 172, 40, "LENGTH", 1, 32, c);
  }
  grMap(dv, P, x + 6 + 4 * cw, Y0 + 18, 150, true);
  { let bx = x + 6; ["MAPS", "EUCLID"].forEach((wd, i) => { const on = val(P(10)) === i; button(bx, by, 44, 10, wd, on, { tip: "MODE " + wd + (on ? ", as it is" : ". Click for it"), click: () => { setInt(dv, P(10), i); say("GRIII PLAYS " + (i ? "EUCLID RINGS." : "THE MAPS.")); }, menu: pmenu(dv, P(10)) }, c); bx += 45; }); }
  grHeld(dv, P, x + 110, by, 60, "FILL (HOLD)", c);
  grHeld(dv, P, x + 174, by, 44, "DROP", c);
  text(x + 240, by + 2, "SCENE  A", DIM);
  { const sp = P(9), sx = x + 290, sw = 160, hx = sx + Math.round(sp.v * (sw - 9));
    rect(sx, by + 4, sw, 3, WELL); fillr(hx, by + 1, 9, 9, B(32) ? INK : GREY);
    hit(sx, by - 2, sw, 14, { tip: "SCENE " + grSceneWords(P) + (B(32) ? ": from A, what is set, to B, what was kept. Drag along" : ". No scene B is kept yet: KEEP B keeps what is set now"), start: () => sp.v, drag: (dd, v0) => setPar(dv, sp, clamp(v0 + dd.dx / (sw - 9))), menu: pmenu(dv, sp) });
    text(x + 456, by + 2, "B", DIM);
    button(sx + 52, by - 14, 52, 10, "KEEP B", !!B(32), { tip: B(32) ? "SCENE B is kept: SCENE slides toward it. Click to keep what is set now as B instead; right-click to forget it" : "Click to keep what is set now as SCENE B, for SCENE to slide toward",      // (beside the scene slider: 11.14)
      click: () => grKeepB(slot, P), menu: () => { blobSet(slot, 32, 0); say("SCENE B FORGOTTEN."); } }, c); }
  [[4, "CHAOS"], [6, "SWING"], [5, "HUMANIZE"]].forEach(([id, l], k) => numCell(dv, P(id), x + 500 + k * 64, by - 2, 60, l, c));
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
    [monTime(e.tick), noteOf(e.pitch, t), String(e.pitch), e.vel ? String(e.vel) : "END", e.vel ? monLen(e.len) : "", monFrom(t, e.from)].forEach((s, k) => text(x + 4 + sx(k), ry, s, cs));
    r++;
  }
  if (!r) text(x + 4, ty + 14, "NO NOTE HAS PASSED YET. PLAY ONE, OR START THE CLOCK.", GREY);
  const rx = x + lw + 24, rw = Math.max(122, Wd - lw - 28);
  text(rx, ty, "SOUNDING NOW", DIM);
  const nk = rw >= 244 ? 61 : 37, kw = Math.max(2, Math.floor(rw / nk)), lo = nk === 61 ? 36 : 48;      // five octaves from C2, or three from C3 where there is less room
  keyStrip(rx, ty + 14, nk, kw, 40, lo, (i) => v && v.sounding(lo + i) ? INK : null);
  const wide = rw >= 330, at = (k) => wide ? [rx + k * 110, ty + 70] : [rx, ty + 66 + k * 22];      // the three side by side, or one under another
  { const [lx, ly] = at(0); text(lx, ly, "NOTES A SECOND", DIM); text(lx, ly + 10, v ? String(v.nps) : "0", c); }
  { const [lx, ly] = at(1); text(lx, ly, "SHOW", DIM);      // SHOW and HOLD drawn as keys (11.9)
    ["NOTES", "ALL"].forEach((wd, i) => button(lx + i * 41, ly + 9, 40, 10, wd, val(P(0)) === i, { tip: "SHOW " + wd + (i ? ": the notes and their ends" : ": the notes only"), click: () => setPar(dvn, P(0), i) }, c)); }
  { const [lx, ly] = at(2), on = !!(P(1) && val(P(1))); text(lx, ly, "HOLD", DIM);
    button(lx, ly + 9, 40, 10, "HOLD", on, { tip: "HOLD " + (on ? "is on: the list is stopped. Click to let it run" : "is off. Click to stop the list"), click: () => setPar(dvn, P(1), on ? 0 : 1) }, c); }
}
// The large view, for any device that has one (docs/DEVICES-PLAN.md 1.4): it takes the clips' and the mixer's place
// and is not kept with the project. Its head is the frame's: the device's icon, name and a line of state, CLOSE.
// ELASTICAT's is drawn by itself (drawElastiBig) and opened by the same button on its head.
const BIGS = { choralroot: { draw: drawChoralRootBig, what: "the chord keys, the chord's name and pads, and every perform mode at a size to play", open: "LARGE VIEW: CHORALROOT'S KEYS, ITS CHORD AND PADS, AND EVERY PERFORM MODE." },
  rake: { draw: drawRakeBig, what: "the ring large enough to play, its notes named", open: "LARGE VIEW: RAKE'S RING, LARGE ENOUGH TO PLAY. DRAG ROUND IT TO SPIN." },
  harmonoscope: { draw: drawHarmonoscopeBig, what: "the chord taken apart: each note's step from the root, three octaves of keys, and the last ten chords as a progression", open: "LARGE VIEW: HARMONOSCOPE'S CHORD TAKEN APART, AND THE PROGRESSION." },
  griii: { draw: drawGriiiBig, what: "the four rings large, each voice's numbers under it", open: "LARGE VIEW: GRIII'S FOUR RINGS, EACH VOICE'S NUMBERS UNDER IT." },
  arp: { draw: drawArpBig, what: "its two patterns at full width, and the keys held in the order they play", open: "LARGE VIEW: THE ARP'S TWO PATTERNS, AND THE KEYS HELD IN THE ORDER THEY PLAY." },
  june: { draw: drawJuneBig, tall: () => 6 + 210 + 6, what: "the whole instrument on one face, in the order of the instrument it is modelled on, with sliders, keys and switches", open: "EXPANDED: JUNE ON ONE FACE, PLAY, LFO, DCO, HPF, VCF, VCA, ENV, CHORUS." },
  quartet: { draw: drawQuartetBig, tall: () => QCHIP + 30 + 4, what: "the whole instrument on one face, module by module, each with its points, its picture and its controls, the cables patched across it", open: "EXPANDED: QUARTET ON ONE FACE, MODULE BY MODULE. DRAG FROM A POINT TO A POINT OF THE OTHER KIND FOR A CABLE." },
  evil: { draw: drawEvilBig, what: "the machine at twice the size, each PAL modulator's 48 frames with your own shapes drawn there, and the chip's registers", open: "LARGE VIEW: THE EVIL GENIUS. EACH ROW IS A PAL MODULATOR'S FRAMES; DRAG ON ONE FOR ITS SPEED AND DEPTH, OR DRAW YOUR OWN SHAPE ON IT." },
  strum: { draw: drawStrumBig, what: "the neck with the chord's fingers on it, the right hand's strings, and the seven chords", open: "LARGE VIEW: STRUM'S NECK AND THE RIGHT HAND'S STRINGS. DRAG ACROSS THE STRINGS TO STRUM; DRAG A FINGER ALONG THE NECK; CLICK A CHORD BELOW TO FRET IT." },
  brackish: { draw: (x, top, Wd, h) => drawBrackishBig(x, top, Wd, h), tall: () => 329, what: "the tank and everything in it, at a size to play, with its eight tanks and every value", open: "LARGE VIEW: BRACKISH. DRAG THE EAR, THE WATER OR THE TANK'S CORNER; CLICK A TANK TO STRIKE IT." },
  badrec: { draw: (x, top, Wd, h) => drawRadioBig(x, top, Wd, h), tall: () => rxTall(), what: "the picture and the dial, four rows of pads to tune, borrow a beat and go back to a kept moment, and every value", open: "LARGE VIEW: BAD RECEPTION. DRAG THE DIAL; HOLD A PAD TO TUNE IN, AND SLIDE UP TO HEAR IT CLEARER." },
  waves: { draw: drawWavesBig, what: "one oscillator's table at full size, the cycle it reads, every table to choose from and the place to drop a sound file", open: "LARGE VIEW: WAVES' TABLES. CLICK ONE TO PUT IT ON THE OSCILLATOR SHOWN, OR DROP A SOUND FILE TO MAKE ONE." },
  zones: { draw: drawZonesBig, what: "where an instrument is built: the zones' map, its groups, and the chosen zone's wave and numbers", open: "LARGE VIEW: THE ZONES' MAP. DROP SAMPLES ON THE MAP; DRAG A BLOCK'S EDGES FOR ITS RANGES." },
  scope: { draw: (x, top, Wd, h) => { const F = bigFx(); if (!F) return; const { dv, P, slot: i } = F; if (!P(11)) return; const open = scOpen(i), pw = Wd - 6 - 11 - (open ? (val(P(7)) === SC_ZOE ? 230 : val(P(7)) >= SC_FEVER ? 166 : 80) : 0);
      scopeWell(x + 3, top + 3, pw, h - 8, dv, scPlayP(dv, P), FXC); scopeTab(x + 5 + pw, top + 3, h - 8, i, open, FXC); if (open) scopeCol(x + 16 + pw, top + 3, dv, P, FXC); },
    what: "the picture with the room the clips had, the same OPTIONS beside it", open: "LARGE VIEW: SCOPE. THE PICTURE AT SIZE; OPTIONS FOLDS ITS SETTINGS IN AND OUT." },
  spectrum: { draw: (x, top, Wd, h) => { const F = bigFx(); if (!F) return; const { dv, P } = F; if (!P(11)) return; specSide(x, top, dv, P, FXC); specGraph(x + 134, top + 3, Wd - 140, h - 8, dv, P, fxWatch(dv, 256), FXC); },
    what: "the frequencies with the room the clips had", open: "LARGE VIEW: SPECTRUM. THE POINTER GIVES FREQUENCY, NOTE AND LEVEL." },
  eq8: { draw: (x, top, Wd, h) => { const F = bigFx(); if (!F) return; const { P, slot: i } = F; if (!P(15)) return; e8Graph(x + 2, top + 3, Wd - 4, h - 50, i, P, FXC); e8Row(x, top + h - 40, i, P, FXC); },
    what: "the graph with the room the clips had, the same row under it", open: "LARGE VIEW: EQ 8. DRAG A BAND'S SQUARE FOR FREQUENCY AND GAIN; THE WHEEL FOR ITS Q." },
  step: { draw: drawSeqBig, tall: () => seqBigTall(), what: "every row of the steps at once, and the chosen step's values as eight pictures", open: "EXPANDED: THE SEQUENCER. EVERY ROW OF ITS STEPS AT ONCE, AND THE CHOSEN STEP'S CARD.",
    tools: () => (SQS >= 0 ? (L) => L.filter((q) => q[0] !== "SCALE LOCK" && q[0] !== "SCALE LOCKED" && q[0] !== "PREVIEW" && q[0] !== "PREVIEWING") : (L) => L)([["ROLL", "The dice: every row of this page's steps but FN, rolled\n- FN: its own dice\n- Only steps with notes\n- Undo puts them back", () => seqRollAll(seqG(), false)], [ui.seqScale ? "SCALE LOCKED" : "SCALE LOCK", "Scale Lock is " + (ui.seqScale ? "on: a step dragged up or down in the NOTE row moves through the track's scale" : "off: a step dragged up or down in the NOTE row moves by semitones"), seqScaleFlip], [ui.stepHear ? "PREVIEWING" : "PREVIEW", "Step Preview is " + (ui.stepHear ? "on: a step chosen is heard once, as it would play" : "off: a step chosen is not heard"), stepHearFlip], [pgFollow ? "FOLLOWING" : "FOLLOW", "Follow is " + (pgFollow ? "on: the steps turn the page with the playhead" : "off: the page shown stays"), () => { pgFollow = !pgFollow; say(pgFollow ? "FOLLOW ON: THE STEPS TURN THE PAGE WITH THE PLAYHEAD." : "FOLLOW OFF: THE PAGE SHOWN STAYS."); }]]) },
  monitor: { draw: drawMonitorBig, what: "the last 64 notes, with their time, and the keys sounding now", open: "LARGE VIEW: THE LAST 64 NOTES, WITH THEIR TIME, AND THE KEYS SOUNDING NOW.", tools: (d) => [["CLEAR", "Forget the notes listed", () => { send("w_mfx", sel.t, 4, d.at); say("MONITOR CLEARED."); }]] } };
// the effect whose large view is open, as its panel reads it: its device number, its values and its place's data (a return's
// or the master's place, "sfx<s>:<i>", by the same dv and slot its panel uses: 277)
const bigFx = () => {
  if (bigKey.startsWith("sfx")) { const [s, i] = bigKey.slice(3).split(":").map(Number), P0 = showMaster && strip === s ? stripPlaces(s)[i] : null; if (!P0) return null; const m = params(CAT, P0.dev, sxLockAt(s, P0.dev.id)); return { dv: P0.dv, P: (k) => m.get(k), slot: ibSlot(P0.dv) }; }
  const i = +bigKey.slice(3); return ins[i] ? { dv: i < 2 ? 4 + i : 8 + i, P: (k) => ins[i].get(k), slot: i } : null;
};
let bigKey = "";                                         // the device whose large view is open ("mfx0".."mfx3"), on the chosen track
function bigShut() { bigKey = ""; }
function bigMoved(to) { bigKey = to; }                   // its device moved to another place, and the large view stays its own
const bigDev = () => { if (bigKey === "sseq" && model && showMaster && strip >= 0) { const y = [...CAT.byType.values()].find((k) => k.panel === "step"); return y ? { d: null, y, big: BIGS.step } : null; }     // a strip's SEQ (244)
  if (bigKey.startsWith("sfx") && model && showMaster) { const [s, i] = bigKey.slice(3).split(":").map(Number), P0 = strip === s ? stripPlaces(s)[i] : null, y = P0 && CAT.byType.get(P0.dev.type); return y && BIGS[y.panel] ? { d: P0.dev, y, big: BIGS[y.panel] } : null; }     // a return's or the master's effect, as a track's (277)
  if (!bigKey || !model || showMaster) return null; const d = bigKey.startsWith("mfx") ? find(model.tracks[sel.t].devices, "midi", +bigKey.slice(3)) : bigKey.startsWith("ins") ? find(model.tracks[sel.t].devices, "ins", +bigKey.slice(3)) : bigKey === "src" ? find(model.tracks[sel.t].devices, "src") : bigKey === "seq" ? devAt(sel.t, 1) : null, y = d && CAT.byType.get(d.type); return y && BIGS[y.panel] ? { d, y, big: BIGS[y.panel] } : null; };
// A large view lies over the session (the clips, the mixer, or the arrangement): what the frame draws there, and what a press there is
// on. A press inside it is a press on the device lane, for a track and a return alike, never on the slots it covers (BETA-18-REVIEW-4 X1)
const elOn = () => elBig && isElasti(sel.t) && !showMaster;     // the sampler's large view: the chosen track's, so never while a return or the master is shown; there again when its track is (the design session's P6, docs/M0-AUDIT.md 360)
const bigOver = () => elOn() || !!bigDev();
function bigToggle(key) {
  if (elBig) elClose();
  bigKey = bigKey === key ? "" : key;
  const b = bigDev();
  say(b ? b.big.open : "LARGE VIEW CLOSED.");
}
function drawBig() {
  const b = bigDev(), top = SY, h = TABY - top, x = 8, Wd = W - 16, c = bigKey.startsWith("ins") || bigKey.startsWith("sfx") ? FXC : bigKey === "seq" ? ACC.clip : bigKey === "sseq" ? SCOL[strip] || ACC.clip : MIDIC;
  rect(0, top, W, h, PAPER);
  hit(0, top, W, h, {});                                // (nothing under it is reached)
  if (!b) return;
  icon(x, top + 6, bigKey.startsWith("ins") ? "fx" : bigKey === "seq" || bigKey === "sseq" ? "steps" : "note", c); ntext(x + 12, top + 6, b.y.name + "  " + (b.y.panel === "step" ? seqHead() : b.y.panel === "monitor" ? "LAST 64" : b.y.panel === "june" ? "THE PANEL" : b.y.panel === "quartet" ? "THE PANEL, " + qtCables().length + " OF 16 CABLES" : b.y.panel === "strum" ? stHead() : b.y.panel === "zones" ? zHead() : b.y.panel === "griii" && b.d && mfxp[b.d.at] && mfxp[b.d.at].get(10) ? ["MAPS", "EUCLID"][val(mfxp[b.d.at].get(10))] || "" : b.y.panel === "choralroot" && b.d ? crHead(b.d.at) : b.y.panel === "waves" ? wvHead() : ""), INK, Wd - 160);      // (the panels' heads as their pictures write them: 20, 21)
  let bx = x + Wd - 44;
  button(bx, top + 4, 44, 11, "CLOSE", false, { tip: "Close the large view: the clips and the mixer come back", click: () => { bigKey = ""; say("LARGE VIEW CLOSED."); } }, c);
  for (const [l, tip, go] of (b.big.tools ? b.big.tools(b.d) : [])) { bx -= tw(l) + 12; button(bx, top + 4, tw(l) + 10, 11, l, false, { tip, click: go }, c); }
  fitCut = []; b.big.draw(x, top + 16, Wd, h - 16, b.d); bigCut = fitCut; fitCut = null;
}
const dropNote = (t, pitch) => send("w_tumble", t, sel.c, 0, pitch, 0);       // a note into the chosen clip's polygon
function tknob(x, y, label, v, shown, set) {            // a knob the page keeps: the tumble sequencer's
  const over = hit(x, y, 38, 34, { tip: label + " " + shown + ". Drag up or right for more, down or left for less", start: () => v, drag: (d, v0) => set(Math.max(0, Math.min(1, v0 + upOf(d) / 110))) });
  text(x + ((38 - tw(label)) >> 1), y, label, over ? INK : DIM);
  knob(x + 12, y + 10, v, over ? tcol(sel.t) : INK);
  text(x + ((38 - tw(shown)) >> 1), y + 26, shown);
}
// TUMBLE's editor: the polygon, the notes in it, and its shape. The notes are the chosen clip's; while that clip
// plays they are drawn where the engine has them (S.tum), and at rest where they will be dropped from.
function drawTumble(x, y) {
  const c = tcol(sel.t), cx = x + 56, cy = y + 56, r = 54, t = sel.t, T = tr(t), q = clipOf(model, t, sel.c), notes = (q.tum || []).slice(1), seed = (q.tum || [0])[0];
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
  hit(cx - r, cy - r, 2 * r, 2 * r, { tip: notes.length ? "The polygon holds " + notes.length + (notes.length > 1 ? " notes: " : " note: ") + namesSaid(notes) + ". Each sounds when it strikes a wall. Play a key to drop another in"
    : "The polygon is empty. Play a key to drop a note in" });
  if (!notes.length) { text(cx - 27, cy - 8, "PLAY A KEY"); text(cx - 39, cy + 2, "TO DROP A NOTE"); }
  const kx = x + 122;
  [[0, "SIDES"], [1, "SPIN"], [2, "GRAV"], [3, "BOUNCE"]].forEach(([id, l], i) => knobCell(1, P(id), kx + (i % 2) * 38, y + (i >> 1) * 40, l, 38));
  tknob(kx + 76, y, "SEED", seed / 99, String(seed), (v) => send("w_tumble", t, sel.c, 3, 0, Math.round(v * 99)));
  if (P(4)) knobCell(1, P(4), kx + 76, y + 40, "GRID", 38);
  button(kx + 4, y + 84, 68, 13, "CLEAR " + notes.length, false, { tip: "Take every note out of this clip's polygon", click: () => { send("w_tumble", t, sel.c, 2, 0, 0); say("THE POLYGON OF " + clipWord(t, sel.c) + " IS EMPTY."); } });
  button(kx + 76, y + 84, 34, 13, "BACK", false, { tip: "Take the newest note out of the polygon", click: () => send("w_tumble", t, sel.c, 1, -1, 0) });
  text(kx + 4, y + 104, live ? "TURNING" : T.clip === sel.c && S.state[0] > 0 ? "EMPTY" : "LAUNCH THE CLIP", live ? c : INK);
}
// The editor registry: a sequencer's own picture, by the name its type gives in the catalog. One this page has no
// editor for gets the plain panel, as a device with no picture does.
const EDITORS = { step: { get w() { return seqStepW(); }, draw: (x, y, h) => drawSeqStep(x, y, h), help: helpText("seq:step") },
  lanes: { w: 54 + 16 * 13, draw: (x, y) => drawSteps(x, y, true), help: helpText("seq:lanes") },
  tumble: { w: 122 + 3 * 38, draw: (x, y) => drawTumble(x, y), help: helpText("seq:tumble") } };
function editorOf(t) {
  const d = devAt(t, 1), y = d && CAT.byType.get(d.type), own = y && EDITORS[y.panel];
  return own ? { ...own, name: y.name } : { w: plainW(seqPar), draw: (x, yy) => drawPlain(x, yy, 1, seqPar), name: y ? y.name : "UNKNOWN", help: "" };
}
// Which bar of the chosen clip the step views show (docs/M0-AUDIT.md 51). They show sixteen steps, and a clip may be
// sixteen bars: while the clip plays they follow its playhead, until a bar is asked for by hand; choosing a clip, or
// a click on the bar's number, follows again.
let stepPg = 0, pgKey = -1, pgFollow = true;
function pageTo(k) { stepPg = k; pgFollow = false; }    // a page asked for by hand
function followFlip() { pgFollow = !pgFollow; }
function stepPage(len, play) {
  const pages = Math.max(1, Math.ceil(len / 16));
  if (pgKey !== S.at) { pgKey = S.at; stepPg = 0; pgFollow = true; }
  if (pgFollow && play >= 0 && pages > 1) stepPg = Math.floor(play / 16);
  return (stepPg = Math.max(0, Math.min(pages - 1, stepPg)));
}
const padAt16 = (row, st) => (S.grid && S.grid.length > st * 32 + row ? S.grid[st * 32 + row] : st < 16 ? S.rows[row * 16 + st] : 0);      // a kit pad's note on a step of any bar
function drawSteps(x, y0, kit) {
  const y = y0;
  const T = tr(sel.t), c = tcol(sel.t), len = S.steps[0] | S.steps[1] << 8, play = T.clip === sel.c ? T.step : -1, CS = 13, pg = stepPage(len, play), p0 = pg * 16, pages = Math.ceil(len / 16);
  const pickStep = (s, pitch, add) => {                      // a step chosen for locks: every knob then locks its value on it. The same one again lets go
    const row = pitch >= 0 && lastPitch !== pitch;       // (a kit: another pad's row is another choice, not this one let go)
    if (row) { noteIs(pitch); send("w_padsel", sel.t, pitch - 36); if (!add) lockNone(); }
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
      const over = hit(x, ry, 52, CS - 1, { tip: name + ". Click to hear it and choose it", click: () => { notePlayed(36 + r); send("w_padsel", sel.t, r); send("w_pad", sel.t, 36 + r, 100); } });
      text(x, ry + 3, name, kit[r] && !kit[r].heard ? GREY : over || lastPitch === 36 + r ? c : INK);         // a lane whose pad is muted, or soloed over, is named in grey
      const LL = S.lanes ? S.lanes[r * 8] : len, lp = S.lanes && T.clip === sel.c ? S.lanes[r * 8 + 4] - 1 : play;
      for (let k = 0; k < 16; k++) {
        const s = p0 + k, sx = x + 54 + k * CS, on = padAt16(r, s), dead = s >= LL, play = lp;
        const locked = lk.has(r * 256 + s), me = lockSet.has(s) && lastPitch === 36 + r;
        const o2 = !dead && hit(sx, ry, CS - 1, CS - 1, { tip: name + " step " + (s + 1) + (on ? ", on" : locked ? ", a ghost step: no note, and its locks move what is sounding" : ", off") + (locked ? ", with locks" : "") + ". Click to turn it " + (on ? "off, its locks with it" : "on") + LOCKTIP,
          click: () => { if (mods.shift || mods.cmd) pickStep(s, 36 + r, true); else send("w_toggle", sel.t, sel.c, s, 36 + r); }, hold: () => pickStep(s, 36 + r, false), sweep: () => pickStep(s, 36 + r, true) });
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
}
