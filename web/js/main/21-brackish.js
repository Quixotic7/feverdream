// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---------------------------------------------------------------- BRACKISH: eight tanks of water (docs/M0-AUDIT.md 757)
// Its art is js/brackish.js, ported dot for dot from the approved mockup: here is what the page does with it. The picture is the
// engine's (core/brackish.c bk_view, slot 64), asked for only while the panel is drawn, so what is seen is what is heard. The
// hand has the ear, the tank's corner, the water and the whole tank to take hold of; DICE, NUDGE, UNDO and KEEP stand at its
// side, and with a step chosen the first three are locked on that step. The eight tanks are eight keys.
const BKP = { SHAPE: 0, WATER: 8, HEAT: 10, EARX: 13, EARY: 14, MOTION: 16, SPEED: 18, TILT: 19, RIPPLE: 22, CREATURE: 24, ONHIT: 32, N: 33 };      // the values' ids this part names (core/brackish.h)
const BKH = { tank: "#4bd26b", hand: "#f2d22e", water: "#2cc6d2", ear: "#ebe6d4", motion: "#f25fa7", life: "#f07a28" };      // (the ear's is INK but for a hair: a knob given INK itself takes the track's colour)
// the four blocks: what each is called, its colour, and its number to the engine, which for the first three is ON HIT's too
const BK_ACTS = [["dice", "DICE", "#ff8a4c", 2], ["nudge", "NUDGE", "#f2d22e", 1], ["undo", "UNDO", "#7f8cc0", 3], ["keep", "KEEP", "#4bd26b", 4]], BK_KIND = ["", "nudge", "dice", "undo"], BK_DOES = ["", "nudges the sound", "throws the dice", "takes one back"];
// where each value sits on the rack: a part, its colour, its columns; then id, column, row, how many columns, its colour
const BK_PLACE = [
  ["TANK", BKH.tank, 3, [[0, 0, 0, 1, "tank"], [2, 1, 0, 1, "tank"], [3, 2, 0, 1, "tank"], [5, 0, 1, 1, "hand"], [6, 1, 1, 1, "hand"], [7, 2, 1, 1, "hand"], [4, 0, 2, 1, "tank"], [1, 1, 2, 2, "tank"]]],
  ["WATER", BKH.water, 3, [[8, 0, 0, 1, "water"], [10, 1, 0, 1, "water"], [11, 2, 0, 1, "water"], [12, 0, 1, 1, "water"], [9, 1, 1, 2, "water"], [13, 0, 2, 1, "ear"], [14, 1, 2, 1, "ear"], [15, 2, 2, 1, "ear"]]],
  ["MOTION", BKH.motion, 4, [[16, 0, 0, 2, "motion"], [17, 2, 0, 1, "motion"], [18, 3, 0, 1, "motion"], [19, 0, 1, 1, "motion"], [20, 1, 1, 2, "motion"], [21, 3, 1, 1, "motion"], [22, 0, 2, 1, "motion"], [23, 1, 2, 1, "motion"]]],
  ["LIFE", BKH.life, 4, [[24, 0, 0, 4, "life"], [25, 0, 1, 1, "life"], [26, 1, 1, 1, "life"], [27, 2, 1, 1, "life"], [28, 3, 1, 1, "life"], [29, 0, 2, 1, "hand"], [31, 1, 2, 1, "hand"], [30, 2, 2, 1, "hand"], [32, 3, 2, 1, "life"]]],
];
const BK_BEATS = [1, 4, 2, 2, 4, 4, 4, 4, 1, 1, 8, 8], BK_SPEEDS = [4, 2, 1, 0.5, 0.25];      // how many beats one movement of each MOTION takes, and what SPEED makes of it (core/brackish.c)
const BK_LISTS = new Set([1, 9, 16, 20, 23, 27, 28, 32]);
// what the page keeps of it. V: the picture, read this frame (bkRead), of track t; at: when; old: the last track's, still there for a moment; since:
// from when this one is looked at; did, count, act: what was last thrown or nudged, for the blocks' movement; wait: a press whose answer is still to
// come; hand, trail: the press on the tank, and where its handles were; tip: what a screen reader is told of it; dev: the device that was chosen;
// down: the tanks held, by what holds them; fingers: the second finger's and the third's; pressed: a finger slid up on a key
const bk = { V: null, t: -1, at: -1e9, old: null, since: 0, did: 0, count: 0, act: null, wait: null, hand: null, trail: [], tip: "", fresh: false, dev: "", down: new Map(), fingers: new Map(), pressed: false };
const isBrackish = (t) => { const d = t >= 0 && model && CAT && model.tracks[t] && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "brackish"; };
// Less movement, where the person has asked their computer for it: the die does not tumble, a cracked tank's picture does not
// tear and the weather stands still. The tank, the water and what lives there still move: they are the sound
const bkStill = matchMedia("(prefers-reduced-motion: reduce)");
let bkCalm = bkStill.matches;
bkStill.addEventListener("change", (e) => { bkCalm = e.matches; });
// its pictures, asked for as an effect's are: slot 64 the tank in front (n 1 to 8 one of them, 0 the one struck last) and the eight in short
function bkWatch(slot, n = 0) { fxSeen.push([slot, n]); return S && S.fxv ? S.fxv[slot] || null : null; }
function bkLook() {                                     // the picture, read once a frame. Another track: what is still there of the last one is not shown as its own
  if (bk.at === now) return bk.V;
  const v = bkWatch(BK_SLOT, bkFront());
  if (bk.t !== sel.t) { Object.assign(bk, { t: sel.t, V: null, old: v, since: now, did: -1, act: null, trail: [], hand: null }); }
  if (v && v !== bk.old) { bk.old = null; bk.V = bkRead(v); }
  bk.at = now;
  const V = bk.V;
  if (V) {
    if (bk.did >= 0 && V.did !== bk.did && now - bk.since > 400 && BK_KIND[V.what]) { bk.act = { k: BK_KIND[V.what], at: now }; bk.count++; }      // a step has thrown, nudged or taken one back: its block moves
    bk.did = V.did;
    if (V.thrown && lockStep < 0) for (let i = 0; i < BKP.N; i++) {      // what is heard is what steps threw: the knobs show that. (A value in the hand stands where the hand has it)
      const p = i !== BKP.ONHIT && par.get(i);
      if (!p || inHand.has("2:" + i) || clickHand.has("2:" + i)) continue;
      p.v = p.kind === 0 ? V.val[i] : (V.val[i] - p.min) / (p.max - p.min || 1); p.text = wordsOf(CAT, p.q, V.val[i]);
    }
  }
  return V;
}
const bkSeen = (t) => (bk.t === t && now - bk.at < 500 ? bk.V : null);      // the picture of track t, if it has just been looked at
const bkHome = (t, i) => { const k = model.tracks[t], s = trackScale(t), n = s.ivs ? s.ivs.length : 0; return clamp(60 + 12 * (k.oct | 0) + s.root + (n ? 12 * Math.floor(i / n) + s.ivs[i % n] : i), 24, 127); };      // the note tank i has of its own (core/brackish.c home_of)
const bkNote = (i) => { const V = bkSeen(sel.t); return V ? V.views[i].note : bkHome(sel.t, i); };
const bkFront = () => { let i = bk.hand ? bk.hand.i : -1; for (const k of bk.down.values()) if (k.t === sel.t) i = k.i; return i + 1; };
const bkLow = (s) => s.charAt(0).toUpperCase() + s.slice(1).toLowerCase();
const bkSteps = () => { const w = lockWords(); return w.toLowerCase(); };
const bkHelp = (w) => { const q = HELP.controls && HELP.controls["BRACKISH/" + w]; return q ? "\n" + q : ""; };
// what the sound is called: the name the player gave it, or the dice's number, or the preset; and how many nudges since. While
// something thrown is heard, that
function bkName(t) {
  const d = model && find(model.tracks[t].devices, "src"), B = (d && d.blob) || [], V = bkSeen(t), T = V && V.thrown ? V : null, own = B[0] | 0, side = T ? T.side : own, n = T ? T.nudges : B[1] | 0;
  const nm = T && T.side && T.side !== own ? "DICE " + (T.side - 1) : devName(t) || (side ? "DICE " + (side - 1) : (d && (CAT.presets[CAT.byType.get(d.type).kind] || [])[d.preset || 0]) || "");
  return nm + (n ? " +" + n : "");
}
const bkWord = (t, id) => { const d = find(model.tracks[t].devices, "src"), y = CAT.byType.get(d.type), q = y.par.get(id); return wordsOf(CAT, q, d.p && d.p[id] !== undefined ? d.p[id] : q.def); };

// ---- DICE, NUDGE, UNDO and KEEP
const bkStepAct = () => { const p = par.get(BKP.ONHIT); return lockStep >= 0 && p && p.lock === 2 ? val(p) : 0; };      // what the chosen step does when it plays
const bkCan = (k) => { const V = bk.V; return k === "undo" ? lockStep >= 0 || !!(V && V.undo > 0) : k === "keep" ? lockStep < 0 && !!(V && V.thrown) : true; };
function bkDo(k) {
  const [, w, , n] = BK_ACTS.find((q) => q[0] === k), t = sel.t;
  if (!bkCan(k)) return;
  bk.act = { k, at: now }; bk.count++;
  if (lockStep >= 0) {                                  // a step chosen: it does this when it plays; the same again takes it off
    const p = par.get(BKP.ONHIT);
    if (!p) return;
    if (bkStepAct() === n) { send("w_unlock", t, BKP.ONHIT, instOf(t, 2)); say(bkLow(w) + " taken off " + bkSteps()); }
    else { setInt(2, p, n); say(bkLow(bkSteps()) + (lockSet.size > 1 ? " now do " : " now does ") + k); }
    return;
  }
  const side = k === "dice" ? Math.floor(Math.random() * 1024) : k === "nudge" ? Math.floor(Math.random() * 1e6) : -1, was = sentId;
  send("w_instact", t, n, side);
  if (sentId !== was) bk.wait = { id: sentId, k, t, side, ans: null };
}
function bkAnswer(a) { if (bk.wait && bk.wait.id === a.id) { if (a.ok) { bk.wait.ans = a; bkSay(); } else bk.wait = null; } }
function bkSay() {                                      // done: said once the page's copy has it. What a step throws is never said: it would not stop
  const q = bk.wait;
  if (!q || !q.ans || !revAt(q.ans.rev)) return;
  bk.wait = null;
  if (!isBrackish(q.t)) return;
  const n = q.ans.result, live = bkWord(q.t, BKP.CREATURE).toLowerCase();
  if (q.k === "dice") say("Dice, " + q.side + ". " + bkLow(bkWord(q.t, BKP.MOTION)) + (live === "none" ? "" : ", " + live));
  else if (q.k === "nudge") say(n + (n === 1 ? " value moved a little" : " values moved a little"));
  else if (n > 0) say(q.k === "undo" ? "Undone" : bkLow(((CAT && bkOwnName(q.t)) || "")) + " kept");
}
function bkOwnName(t) { const was = bk.V; bk.V = null; try { return bkName(t); } finally { bk.V = was; } }      // the player's own, whatever is heard
// block: one of the four, x y w h; the icon and the word where the mockup has them
function bkBlock(k, x, y, w, h, iy, wy) {
  const [, word, col, n] = BK_ACTS.find((q) => q[0] === k), no = !bkCan(k), age = !bkCalm && bk.act && bk.act.k === k ? (now - bk.act.at) / 1000 : 9, small = k === "undo" || k === "keep", dim = no ? "#5b6379" : null;
  hit(x, y, w, h, { tip: word + bkHelp(word), click: () => bkDo(k) });
  fillr(x, y, w, h, no ? OFF : age < 0.12 ? INK : col);
  bkIcon(g, k, x + 14, y + iy, age, small ? 0 : bk.count, dim);
  text(x + ((w - tw(word)) >> 1), y + wy, word, dim || PAPER);
  if (n <= 3 && bkStepAct() === n) { box(x, y, w, h, INK); box(x + 1, y + 1, w - 2, h - 2, INK); ["..#..", ".###.", "#####", ".###.", "..#.."].forEach((r, j) => [...r].forEach((q, i) => { if (q === "#") rect(x + w - 8 + i, y + 3 + j, 1, 1, INK); })); }
}

// ---- the tank, and a hand on it
const bkCv = document.createElement("canvas");
// The picture at x, y, w by h; tall: the tank's height at rest; low: the floor. A cracked tank tears its own picture, so it is
// drawn on a canvas of its own and put on the page whole
function bkPicture(x, y, w, h, tall, low, V, col) {
  if (bkCv.width !== w || bkCv.height !== h) { bkCv.width = w; bkCv.height = h; }
  const q = bkCv.getContext("2d"), s = now / 1000;
  q.imageSmoothingEnabled = false; q.fillStyle = WELL; q.fillRect(0, 0, w, h);
  const G = bkTank(q, V.T, { w, h, H: tall, big: true, low, t: bkCalm ? 0 : s, grips: true, views: V.views, calm: bkCalm, sx: 0, sy: 0 });
  g.drawImage(bkCv, 1, 1, w - 2, h - 2, x + 1, y + 1, w - 2, h - 2);
  box(x, y, w, h, col);
  bk.trail.push({ t: s, ear: G.ear, corner: G.corner, surf: G.surf });      // where its handles have been: it swings, and a hand goes for where one was
  while (bk.trail.length && s - bk.trail[0].t > 0.45) bk.trail.shift();
  const ox = x + OX, playing = S.state[0] > 0, inside = mouse.x >= ox && mouse.x < ox + w && mouse.y >= y && mouse.y < y + h;
  // what a screen reader is told of it. While the song plays another tank is in front at every step: with the pointer on it, it stays what it was
  if (!inside || !playing || bk.fresh) { const live = (par.get(BKP.CREATURE) || {}).text; bk.fresh = false; bk.tip = "Tank " + (V.front + 1) + ", " + noteName(V.T.note) + ". " + bkLow((par.get(BKP.MOTION) || {}).text || "") + (live && live !== "NONE" ? ", " + live.toLowerCase() : ""); }
  hit(x, y, w, h, { tip: bk.tip, bkTank: true, hold: () => {}, start: (p) => bkGrab(G, p.x - ox, p.y - y, V.front), drag: (d, q2) => bkDrag(q2, G, d.dx, d.dy), end: () => bkLet() });
  return G;
}
function bkGrab(G, x, y, i) {                           // a press on it: the handle nearest, where it is or was a moment ago; none: the tank struck there
  const near = (k, r) => Math.min(...[G, ...bk.trail].map((q) => Math.hypot(x - q[k][0], y - q[k][1]) / r)), v = (id) => (par.get(id) ? par.get(id).v : 0);
  const [d, best] = [[near("ear", 14), "ear"], [near("corner", 15), "shape"], [near("surf", 13), "water"]].sort((a, b) => a[0] - b[0])[0], kind = d < 1 ? best : "tap";
  bk.hand = { kind, i, t: sel.t, G, v: { earx: v(BKP.EARX), eary: v(BKP.EARY), shape: v(BKP.SHAPE), water: v(BKP.WATER), tilt: v(BKP.TILT) }, own: ((find(model.tracks[sel.t].devices, "src") || {}).p || {})[BKP.TILT] };
  bk.fresh = true;
  if (lockStep < 0) bkDown("tank", i, kind === "tap" ? 100 : 70, Math.max(1, Math.round(100 * clamp(0.5 + (x - G.cx) / Math.max(1, G.W)))));      // (with a step chosen it makes no sound: what is dragged is locked)
  return bk.hand;
}
function bkDrag(s, G, dx, dy) {
  const set = (id, v) => { const p = par.get(id); if (p && s.t === sel.t) setPar(2, p, clamp(v)); };
  if (s.kind === "tap" && Math.hypot(dx, dy) > 4 * G.k) s.kind = Math.abs(dx) > Math.abs(dy) ? "tilt" : "water";
  if (s.kind === "ear") { set(BKP.EARX, s.v.earx + dx / (s.G.W - 8 * G.k)); set(BKP.EARY, s.v.eary - dy / (s.G.H - 7 * G.k)); }
  if (s.kind === "shape") set(BKP.SHAPE, s.v.shape + (dx - dy * 0.3) / (s.G.H * 1.7));
  if (s.kind === "water") set(BKP.WATER, s.v.water - dy / (s.G.H * 0.9));
  if (s.kind === "tilt") set(BKP.TILT, s.v.tilt + dx / (s.G.W * 2.2));
}
function bkLet() {                                      // let go: a tilted tank springs back, but on a step, where the tilt stays locked
  const s = bk.hand;
  bk.hand = null;
  if (s && s.kind === "tilt" && lockStep < 0 && isBrackish(s.t)) { const own = s.own === undefined ? 0.5 : s.own; if (s.t === sel.t && par.get(BKP.TILT)) setPar(2, par.get(BKP.TILT), own); else send("w_set", s.t, 2, BKP.TILT, own); }
  bkUp("tank");
}
// a tank struck with its own note, by whatever holds it (id: the mouse or the first finger, another finger, a key of the computer's), and let
// go. The same path as the keys A to K have: a step chosen takes the note, TUMBLE's polygon gets a ball
function bkDown(id, i, vel = 100, at = 0) {
  const t = sel.t, p = bkNote(i);
  if (bk.down.has(id)) bkUp(id);
  bk.down.set(id, { i, t, p });
  noteIs(p); handDown(t, p, vel);
  if (S.seq[t] === 2) { dropNote(t, p); return; }
  noteFlash(); send("w_pad", t, p, vel, at);
}
function bkUp(id) {
  const k = bk.down.get(id);
  if (!k) return;
  bk.down.delete(id); handUp(k.t, k.p);
  if (bk.pressed && !bk.down.size) { bk.pressed = false; send("w_expr", k.t, 3, 0); }
  if (S.seq[k.t] !== 2) send("w_pad", k.t, k.p, 0);
}
function bkPress(up) {                                  // a finger that slides up on a key presses harder: nothing for the first 8 dots, all of it 70 further on
  const v = clamp((up - 8) / 70);
  if (!(v > 0) && !bk.pressed) return;
  bk.pressed = v > 0; send("w_expr", sel.t, 3, v);
}
addEventListener("blur", () => { for (const id of [...bk.down.keys()]) bkUp(id); });      // (the window left with a key of the computer's down: 159)
// Two tank keys held by two fingers: a second finger that lands on a key while the first holds one, or the tank, is a press of its own,
// not Cmd nor a gesture (18-phone-frame-fingers.js asks at each finger's down, move and up)
function bkFinger(e) {
  if (!bk.fingers.size && !(drag && drag.r && (drag.r.bk8 !== undefined || drag.r.bkTank))) return false;
  const p = at(e), r = two ? null : under(p, (q) => q.bk8 !== undefined || q.click || q.drag);
  if (!r || r.bk8 === undefined) return false;
  try { cv.setPointerCapture(e.pointerId); } catch {}
  bk.fingers.set(e.pointerId, p.y); bkDown("f" + e.pointerId, r.bk8);
  return true;
}
function bkFingerMove(e) { if (!bk.fingers.has(e.pointerId)) return false; bkPress(bk.fingers.get(e.pointerId) - at(e).y); return true; }
function bkFingerUp(e) { if (!bk.fingers.has(e.pointerId)) return false; bk.fingers.delete(e.pointerId); bkUp("f" + e.pointerId); return true; }
// The computer's keys on a BRACKISH: 1 to 8 its tanks, 9 NUDGE, 0 DICE. True: taken
function bkKey(e) {
  if (!(e.key >= "0" && e.key <= "9") || e.repeat || !isBrackish(sel.t)) return false;
  if (e.key === "9" || e.key === "0") bkDo(e.key === "9" ? "nudge" : "dice");
  else if (!bk.down.has(e.code || e.key)) bkDown(e.code || e.key, +e.key - 1);
  return true;
}

// ---- the rack's panel. Its places are the mockup's, 4 to the left and 16 up
function drawBrackish(x, y) {
  if (x + 748 <= 0 || x - 4 >= W || !par.get(BKP.ONHIT)) return;      // scrolled out of sight: nothing is drawn and nothing is asked of the engine
  const V = bkLook(), X = (n) => x + n - 4, Y = (n) => y + n - 16, C = DACC;
  if (V) bkPicture(X(6), Y(15), 150, 112, 46, 7, V, C); else well(X(6), Y(15), 150, 112, C);
  if (bk.dev !== seldev) { if (seldev === "src" && V && !drag) say(bk.tip); bk.dev = seldev; }      // the instrument chosen: which tank is in front, and what is in it
  let ay = Y(15);
  for (const [k] of BK_ACTS) { const small = k === "undo" || k === "keep", h = k === "keep" ? 24 : small ? 25 : 40; bkBlock(k, X(160), ay, 44, h, small ? 0 : 7, small ? 15 : 29); ay += h + 2; }
  for (let i = 0; i < 8; i++) bkTankKey(i, X(6 + i * 19), Y(131), V, C);
  let px = X(214);
  for (const [title, col, cols, cells] of BK_PLACE) {
    const w = cols * 36;
    section(px, Y(18), w, title, col, 133);
    for (const [id, cx, cy, span, hue] of cells) bkCell(id, px + cx * 36, Y(30 + cy * 41), span * 36, BKH[hue], V);
    px += w + 9;
  }
}
function bkTankKey(i, x, y, V, c) {                     // one of the eight: its note, how loud it is, a mark if a step's locks hold it
  const T = V ? V.views[i] : { note: bkNote(i), held: false, loud: 0, locked: false }, on = T.held || T.loud > 0.02, nm = NOTES[T.note % 12], up = Math.round(6 * Math.min(1, T.loud * 1.6));
  hit(x, y - 2, 18, 23, { tip: "Tank " + (i + 1) + ", " + noteName(T.note) + "\nHold it and slide up to press harder: it rubs.", bk8: i, hold: () => {}, start: () => { bkDown("key", i); return 0; }, drag: (d) => bkPress(-d.dy), end: () => bkUp("key") });
  fillr(x, y, 17, 19, V && i === V.front ? blendOff(c) : OFF);
  if (on) rect(x + 2, y + 8 - up, 13, 1 + up, c);
  text(x + ((17 - tw(nm)) >> 1), y + 11, nm, on ? INK : DIM);
  if (T.locked) rect(x + 14, y + 1, 2, 2, INK);
}
const blendOff = (c) => { const n = parseInt(c.slice(1), 16), q = parseInt(OFF.slice(1), 16), m = (sh) => Math.round(((q >> sh) & 255) + (((n >> sh) & 255) - ((q >> sh) & 255)) * 0.35); return "#" + ((1 << 24) | m(16) << 16 | m(8) << 8 | m(0)).toString(16).slice(1); };      // the key in front: OFF with 35 % of the device's colour
// a value's word as short as a cell 36 wide has room for. SPEED is said as the length one movement has
function bkShort(id, p) {
  if (id === BKP.SPEED) return bkLong().replace(" BEATS", "B").replace(" BEAT", "B").replace(" BARS", "BAR").replace(" BAR", "BAR");
  return id === BKP.RIPPLE ? p.text.replace("DOWN", "DN") : id === BKP.EARX ? p.text.replace("MIDDLE", "MID") : id === BKP.HEAT ? p.text.replace("BOILING", "BOIL").replace("FROZEN", "FROZE") : p.text;
}
function bkLong() { const b = BK_BEATS[val(par.get(BKP.MOTION))] * BK_SPEEDS[val(par.get(BKP.SPEED))]; return b >= 4 ? b / 4 + (b > 4 ? " BARS" : " BAR") : b >= 1 ? b + (b > 1 ? " BEATS" : " BEAT") : "1/" + Math.round(4 / b); }
function bkKnob(id, x, y, cw, idle = "") {              // the page's knob; on it the short word, in its help the whole one
  const p = par.get(id), full = id === BKP.SPEED ? bkLong() : p.text, was = p.text;
  p.text = bkShort(id, p);
  const out = clamp(Math.ceil((Math.max(tw(p.label), tw(p.text)) - cw + 3) / 2), 0, 2);      // (NERVES fills its cell: a dot or two more on either side, or it would be cut)
  try { knobCell(2, p, x - out, y, p.label, cw + 2 * out, idle); } finally { p.text = was; }
  const h = hits[hits.length - 1];
  if (h && h.par === p && typeof h.tip === "string") h.tip = h.tip.replace("  " + bkShort(id, p), "  " + full);
}
function bkPick(p, i) { setInt(2, p, p.min + i); say(p.label + " " + (p.q.choices || [])[i] + "."); }
function bkCell(id, x, y, cw, hue, V) {
  const p = par.get(id);
  if (!p) return;
  inkTo(hue);
  if (id === BKP.CREATURE) return bkCreatures(p, x, y - 2, 5, 29, 28, 18, hue, x + 138, y - 12);
  if (!BK_LISTS.has(id)) return bkKnob(id, x, y, cw);
  // a list: its word on its colour, the page's list under a click
  const oxd = OX, L = p.q.choices || [], cur = val(p) - p.min, wide = cw > 36, over = hit(x, y - 1, cw, 26, { tip: p.label + ": " + p.text + ". Click for the list" + helpOf(p), menu: pmenu(2, p),
    click: () => openMenu(x + oxd, y + 22, p.label, L.map((wd, i) => ({ label: wd, on: i === cur, pick: () => bkPick(p, i) }))) });
  text(x + ((cw - tw(p.label)) >> 1), y, p.label, over ? INK : DIM);
  const onStep = p.lock === 2 && lockStep >= 0;
  fillr(x + 1, y + 10, cw - 3, 11, over || (onStep && !wide) ? INK : hue); text(x + 4, y + 12, fitw(p.text, wide ? cw - 14 : cw - 5), PAPER);
  if (wide) for (let i = 0; i < 3; i++) rect(x + cw - 10 + i, y + 14 + i, 5 - 2 * i, 1, PAPER);
  if (wide) lockSign(p, x + cw - 6, y - 1); else if (!onStep) lockSign(p, x + cw - 6, y + 23);      // (a narrow one is lit all over by a lock on the chosen step; elsewhere in the clip: the faint sign, under it, where no word is)
  if (id === BKP.MOTION && V) bkBeats(g, x + 1, y + 25, cw - 3, V.T, hue);      // one movement: where the stones land, and where it is now
}
function bkCreatures(p, x, y, cols, pitch, w, h, hue, lx, ly) {      // the ten, each its own picture; the one that lives there lit
  (p.q.choices || []).forEach((nm, i) => {
    const bx = x + (i % cols) * pitch, by = y + Math.floor(i / cols) * (h + 1), on = val(p) - p.min === i, over = hit(bx, by, pitch, h + 1, { tip: nm + bkHelp(nm), click: () => bkPick(p, i), menu: pmenu(2, p) });
    fillr(bx, by, w, h, on ? hue : WELL);
    if (on) fillr(bx + 2, by + 2, w - 4, h - 4, "#17456f");
    if (i) bkLittle(g, i, bx + (w >> 1), by + (h >> 1), 1); else rect(bx + (w >> 1) - 4, by + (h >> 1) - 1, 8, 2, DIM);
    if (over && !on) box(bx, by, w, h, INK);
  });
  lockSign(p, lx, ly);
}

// ---- what a step does, on its button: a die, two arrows, an arrow back (the phone's steps can ask the same)
const bkLocks = { at: -1, key: "", m: new Map() };
function bkStepOf(t, c, s) {                            // step s of clip c on track t: { hit, more } what it does when it plays, and what else it locks. null: neither, or no BRACKISH
  if (!isBrackish(t)) return null;
  const key = t + ":" + c;
  if (bkLocks.at !== now || bkLocks.key !== key) {
    const d = find(model.tracks[t].devices, "src"), y = CAT.byType.get(d.type);
    bkLocks.at = now; bkLocks.key = key; bkLocks.m = new Map();
    for (const [st, inst, pa, v] of clipOf(model, t, c).locks || []) if (inst === d.id) {
      const q = bkLocks.m.get(st) || bkLocks.m.set(st, { hit: 0, more: [] }).get(st);
      if (pa === BKP.ONHIT) q.hit = Math.max(0, Math.min(3, Math.round(v))); else if (y.par.get(pa)) q.more.push(y.par.get(pa).name);
    }
  }
  return bkLocks.m.get(s) || null;
}
function bkStepWords(t, c, s) { const q = bkStepOf(t, c, s); return !q ? "" : (q.hit ? ", " + BK_DOES[q.hit] : "") + (q.more.length ? ", locks " + q.more.join(", ") : ""); }
function bkStepSign(t, c, s, x, y, on) {                // 7 by 7 at x, y: dark on a step with a note, orange on one without. True: there is one
  const q = bkStepOf(t, c, s);
  if (!q || !q.hit) return false;
  STEPSIGN[q.hit].forEach((r, j) => [...r].forEach((k, i) => { if (k === "#") rect(x + i, y + j + (q.hit === 1 ? 1 : 0), 1, 1, on ? PAPER : "#ff8a4c"); }));
  return true;
}
