// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---------------------------------------------------------------- BAD RECEPTION: a radio whose stations are the song's tracks (docs/M0-AUDIT.md 808)
// Its art is js/badrec.js, ported dot for dot from the approved mockup: here is what the page does with it. The picture is the engine's
// (core/badrec.c rx_view, slot 66), asked for only while the panel is drawn. The hand has the dial, the pads (tune in, beat, bits, and the
// kept moments) and DICE, NUDGE, UNDO and KEEP, which with a step chosen are locked on that step, as BRACKISH's are (21-brackish.js:
// what the two share is there).
const RXP = { TUNE: 0, RECEP: 1, REACH: 2, LOCK: 3, DRIFT: 4, FADE: 5, PACE: 6, SLIP: 7, BORROW: 8, HOW: 9, GRID: 10, PAT: 11, LENGTH: 12, BLEED: 13, FAR: 14, ONHIT: 15, STATIC: 16, PULSE: 17, WHISTLE: 18, RANGE: 19, GLIDE: 20, DIRT: 21, SET: 22, LEVEL: 23 };      // the values' ids (core/badrec.h)
const RXHUE = ["#1edcbe", "#ffaa00", "#8282ff"], RXPAGE = ["DIAL", "CROSS", "AIR"], RXDARK = "#5b6379";      // its three pages; the ink of what is not there
const RX_UNI = { 1: 212, 3: 77, 6: 530 };               // the presets that stand in a universe of their own (core/badrec_tab.h)
const RX_ROWS = [["TUNE IN", "in", 60], ["BEAT", "beat", 8], ["BITS", "bits", 0], ["KEPT", "kept", -1]];      // the pads' rows from the top, and the note of the first in each (core/badrec.h)
const RXB = { MOM: 10, VMOM: 26 };                      // where the kept moments are among the numbers beside its values (core/badrec.h, RXB_*)
// what the page keeps of it. V: the picture, read this frame, of track t; at: when; old: the last track's, still there for a moment; since: from when
// this one is looked at; A: what its skies are doing; did, count, act: what was last thrown or nudged, for the blocks' movement; wait: a press whose
// answer is still to come; part: which of its three pages a narrow large view shows; tip: what a screen reader is told of it; dev: the device that was
// chosen; down: the pads held, by what holds them; keep: the KEPT pad held; press: the pressure last sent; fingers: the second finger's and the third's; tune: the hand on
// the picture or the dial (rxGrab)
const rx = { V: null, t: -1, at: -1e9, old: null, since: 0, A: {}, did: 0, count: 0, act: null, wait: null, part: 0, tip: "", dev: "", down: new Map(), keep: null, press: 0, sent: 0, fingers: new Map(), tune: null };
const isRadio = (t) => { const d = t >= 0 && model && CAT && model.tracks[t] && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "badrec"; };
const rxMhz = (v) => wordsOf(CAT, par.get(RXP.TUNE).q, v);      // a place on the dial, 0 to 1, in the radio's own numbers
// the sound station k of the radio on track t keeps: { n: how long (core/badrec.h, RXB_KEPT), path, name }; null: it plays its track
function rxKept(t, k) {
  const T = model && model.tracks[t], d = radioT(T) && find(T.devices, "src"), n = d ? (d.blob || [])[2 + k] | 0 : 0, path = n > 0 ? (T.sounds || [])[k] || "" : "";
  return n > 0 ? { n, path, name: path && path !== "builtin:16" ? soundName(CAT, path) : "NO SOUND" } : null;
}
const rxLong = (t, k) => { const q = rxKept(t, k); return q ? q.n : 0; };
const rxLongW = (t, k) => { const n = rxLong(t, k); return n > 128 ? "THE FIRST 8 BARS OF IT" : n % 16 ? n + (n === 1 ? " SIXTEENTH" : " SIXTEENTHS") : n / 16 + (n === 16 ? " BAR" : " BARS"); };
const rxStation = (k, t = sel.t) => { const q = rxKept(t, k); return q ? q.name : names[k] || "TRACK " + (k + 1); };      // a station is called what its track is, or the sound it keeps
// its notes are no pitches but what is done with a station: "TUNE 3", said "Tune in 3". ("": none of its own)
const rxNote = (p, said) => (p >= 24 ? (said ? "Tune in " : "TUNE ") + (((p - 60) % 8 + 8) % 8 + 1) : p >= 0 && p < 16 ? (said ? ["Bits of ", "Beat of "] : ["BITS ", "BEAT "])[p >> 3] + ((p & 7) + 1) : "");

function rxLook() {                                     // the picture, read once a frame. Another track: what is still there of the last one is not shown as its own
  if (rx.at === now) { if (!fxSeen.some((q) => q[0] === RX_SLOT)) bkWatch(RX_SLOT); return rx.V; }      // (a phone's small map of the rack is drawn first, and asks for nothing: 20-phone-layout.js)
  const v = bkWatch(RX_SLOT);
  if (rx.t !== sel.t) Object.assign(rx, { t: sel.t, V: null, old: v, since: now, did: -1, act: null, A: {} });
  if (v && v !== rx.old) { rx.old = null; rx.V = rxRead(v); }
  rx.at = now;
  const V = rx.V;
  if (V) {
    rxFollow(rx.A, V, now / 1000);
    if (rx.did >= 0 && V.did !== rx.did && now - rx.since > 400 && BK_KIND[V.what]) { rx.act = { k: BK_KIND[V.what], at: now }; rx.count++; }      // a step has thrown, nudged or taken one back: its block moves
    rx.did = V.did;
    if (V.thrown && lockStep < 0) for (let i = 0; i < 24; i++) {      // what is heard is what steps threw: the knobs show that. (A value in the hand stands where the hand has it)
      const p = i !== RXP.ONHIT && par.get(i);
      if (!p || inHand.has("2:" + i) || clickHand.has("2:" + i)) continue;
      p.v = p.kind === 0 ? V.val[i] : (V.val[i] - p.min) / (p.max - p.min || 1); p.text = wordsOf(CAT, p.q, V.val[i]);
    }
    // what a screen reader is told of it. While the song plays it changes at every sixteenth: with the pointer on it, it stays what it was
    if (!rx.tip || V.step < 0 || !(rx.pic && mouse.x >= rx.pic[0] && mouse.x < rx.pic[0] + rx.pic[2] && mouse.y >= rx.pic[1] && mouse.y < rx.pic[1] + rx.pic[3]))
      rx.tip = rxMhz(V.u / 8) + ". " + (V.lost ? "Lost" : "Tune of " + (V.m + 1) + ", beat of " + ((V.r < 0 ? V.m : V.r) + 1));
  }
  return V;
}
const rxSeen = (t) => (rx.t === t && now - rx.at < 500 ? rx.V : null);
// what the sound is called: the name the player gave it, or the dice's number, or the preset; and how many nudges since. While something thrown is heard, that (core/badrec.c, rx_title)
function rxName(t) {
  const d = model && find(model.tracks[t].devices, "src"), B = (d && d.blob) || [], V = rxSeen(t), dice = !!V && V.thrown === 2, uni = dice ? V.uni : B[0] | 0, n = V && V.thrown ? V.nudges : B[1] | 0, at = d ? d.preset || 0 : 0;
  const nm = !dice && devName(t) ? devName(t) : dice || uni !== (RX_UNI[at] || 0) ? "DICE " + uni : (d && (CAT.presets[CAT.byType.get(d.type).kind] || [])[at]) || "";
  return nm + (n > 0 ? " +" + n : "");
}
const rxOwnHelp = () => rxHelp(lastPtr === "mouse" ? "STATION" : "STATION BY TOUCH");      // (how a station gets a sound of its own: with a finger a held pad is a pad, and its number on the dial has its list)
const rxHelp = (w) => { const q = HELP.controls && HELP.controls["BAD RECEPTION/" + w]; return q ? "\n" + q : ""; };
// why a value does nothing now, in the engine's own words (rx_idle in core/badrec.c); "": it does something. The rack, the large view and the Move grey the same
function rxIdle(id) {
  const v = (k) => par.get(k).v, off = (k) => v(k) < 0.02, full = v(RXP.RECEP) >= 0.995;
  return id === RXP.PACE && off(RXP.DRIFT) && off(RXP.FADE) ? "Drift and Fade are off" : id === RXP.FAR && off(RXP.BLEED) ? "Bleed is off" : full && (id === RXP.BORROW || (id >= RXP.STATIC && id <= RXP.GLIDE)) ? "Reception is full"
    : id === RXP.PULSE && off(RXP.STATIC) ? "Static is off" : (id === RXP.RANGE || id === RXP.GLIDE) && off(RXP.WHISTLE) ? "Whistle is off" : "";
}
// why a station is only a gap in the air, and why its notes cannot be moved, so that OPEN is at work (core/badrec.h, RXS_* and RXW_*; the engine's words)
const RX_GAP = ["", "", "That is this radio", "This radio plays into that track", "That is a radio too", "That track is empty", "Its sound is missing"];
const RX_WHY = [() => "", (n) => "NOTES needs track " + n + " muted", (n) => "Track " + n + "'s notes go elsewhere", (n) => "Track " + n + " plays no clip", (n) => "Track " + n + " is audio: its hits have no pitch", (n) => "Track " + n + " has a device that plays by itself", (n) => "Another radio moves track " + n + "'s notes", (n) => "Track " + n + "'s sequencer is off"];
const rxGap = (V, k) => !!V && V.st[k] >= RXS.SELF;
const rxGapWhy = (V, k) => (V.st[k] === RXS.EMPTY && model.tracks[k].clips && model.tracks[k].clips.some((c) => c && ((c.notes && c.notes.length) || c.audio)) ? "That track is not playing" : RX_GAP[V.st[k]] + (V.st[k] === RXS.MISSING ? ": " + rxStation(k) : ""));

// ---- DICE, NUDGE, UNDO and KEEP, and the kept moments (BK_ACTS: the two instruments' blocks are the same four)
const rxCan = (k) => (k === "undo" ? lockStep >= 0 || !!(rx.V && rx.V.undo > 0) : k === "keep" ? lockStep < 0 : true);
function rxDo(k, pad = -1) {                            // k: one of the four, or "recall". pad: the KEPT pad it is for; -1: KEEP takes the next that is free
  const q = BK_ACTS.find((a) => a[0] === k), t = sel.t;
  if (!rxCan(k)) return;
  if (q) { rx.act = { k, at: now }; rx.count++; }
  if (lockStep >= 0 && q) {                             // a step chosen: it does this when it plays; the same again takes it off
    const p = par.get(RXP.ONHIT);
    if (!p) return;
    if (bkStepAct() === q[3]) { send("w_unlock", t, RXP.ONHIT, instOf(t, 2)); say(bkLow(q[1]) + " taken off " + bkSteps()); }
    else { setInt(2, p, q[3]); say(bkLow(bkSteps()) + (lockSet.size > 1 ? " now do " : " now does ") + k); }
    return;
  }
  const side = k === "dice" ? 1 + Math.floor(Math.random() * 1023) : k === "nudge" ? Math.floor(Math.random() * 1e6) : pad, was = sentId;
  send("w_instact", t, q ? q[3] : 5, side);
  if (sentId !== was) rx.wait = { id: sentId, k, t, ans: null };
}
function rxAnswer(a) { if (rx.wait && rx.wait.id === a.id) { if (a.ok) rx.wait.ans = a; else rx.wait = null; } }
const rxMoment = (t, k) => { const d = model && find(model.tracks[t].devices, "src"), B = (d && d.blob) || [], o = RXB.MOM + k * RXB.VMOM; return B[o] > 0 ? { uni: B[o] - 1, nudges: B[o + 1] | 0, tune: (B[o + 2] | 0) / 9999 } : null; };      // kept moment k of track t's, or null
const rxFull = (V, k) => (rxMoment(sel.t, k) ? true : false);
const rxMhzOf = (t, v) => { const d = find(model.tracks[t].devices, "src"); return wordsOf(CAT, CAT.byType.get(d.type).par.get(RXP.TUNE), v); };
// Once a frame, whatever is on the screen: what was done is said once the page's copy has it (what a step throws is never said: it would not stop);
// a held TUNE IN pad leans in; a held KEPT pad keeps
function rxTick() {
  const q = rx.wait, t0 = performance.now();
  if (q && q.ans && revAt(q.ans.rev)) {
    rx.wait = null;
    if (isRadio(q.t)) {
      const n = q.ans.result, m = n > 0 && (q.k === "keep" || q.k === "recall") ? rxMoment(q.t, n - 1) : null;
      if (q.k === "dice") say("Dice " + n);
      else if (q.k === "nudge") say(n + (n === 1 ? " value moved a little" : " values moved a little"));
      else if (q.k === "undo") { if (n > 0) say("Undone"); }
      else if (m) say((q.k === "keep" ? "Kept on pad " : "Kept ") + n + ", " + rxMhzOf(q.t, m.tune));
    }
  }
  if (proj.rxPlace && (proj.rxPlace.t !== sel.t || !isRadio(sel.t) || (!proj.rxPlace.drop && !PHONE && !ui.bopen))) proj.rxPlace = null;      // (another track chosen, or the browser closed: the station waits for a sound no longer)
  if (rx.keep && !rx.keep.done && !rx.keep.off && t0 - rx.keep.t0 >= (rx.keep.full ? 1500 : 300)) { rx.keep.done = true; if (sel.t === rx.keep.t) rxDo("keep", rx.keep.k); }
  let press = 0, t = -1;
  for (const h of rx.down.values()) if (h.kind === "in") { if (!h.slid) h.lean = Math.min(0.78, 0.45 + 0.165 * (t0 - h.t0) / 1000); press = Math.max(press, h.lean); t = h.t; }      // (a hand that stays leans in: two seconds from 0.45 to 0.78)
  if (t >= 0 && Math.abs(press - rx.press) > 0.008 && t0 - rx.sent > 40) { rx.press = press; rx.sent = t0; send("w_expr", t, 3, press); }
}
// block: one of the four, x y w h; its icon and its word where the mockup has them at 38 high (UNDO and KEEP: 28), and closer together in less
function rxBlock(k, x, y, w, h) {
  const [, word, col, n] = BK_ACTS.find((q) => q[0] === k), no = !rxCan(k), age = !bkCalm && rx.act && rx.act.k === k ? (now - rx.act.at) / 1000 : 9, small = k === "undo" || k === "keep", dim = no ? RXDARK : null, low = h < (small ? 17 : 22);      // (low: no room for its icon, the word alone)
  hit(x, y, w, h, { tip: word + rxHelp(word), click: () => rxDo(k) });
  fillr(x, y, w, h, no ? OFF : age < 0.12 ? INK : col);
  if (!low) {                                           // (a die that hops stays inside its block)
    g.save(); g.beginPath(); g.rect(x, y, w, h); g.clip();
    bkIcon(g, k, x + ((w - 16) >> 1), y + (small ? 1 + Math.round((h - 28) * 0.45) : Math.max(0, 6 + Math.round((h - 38) / 2))), age, small ? 0 : rx.count, dim);
    g.restore();
  }
  text(x + ((w - tw(word)) >> 1), low ? y + ((h - 8) >> 1) : y + h - 10 + (small ? (h < 28 ? 1 : 0) : h < 24 ? 3 : h < 30 ? 2 : 0), word, dim || PAPER);
  if (n <= 3 && bkStepAct() === n) box(x, y, w, h, "#ffffff");
}

// ---- a hand on it
// a pad held, by whatever holds it (id: the mouse or the first finger, another finger, a key of the computer's), and let go. The same path as the keys A
// to K have: a step chosen takes the note, TUMBLE's polygon gets a ball
function rxDown(id, kind, k) {
  const t = sel.t, t0 = performance.now();
  if (kind === "kept") { rx.keep = { id, k, t, t0, full: !!rxMoment(t, k), done: false, off: false }; return; }
  const p = RX_ROWS.find((q) => q[1] === kind)[2] + k, vel = kind === "in" ? 57 : 100;      // (57: a reception of 0.45, from where it leans in)
  if (rx.down.has(id)) rxUp(id);
  rx.down.set(id, { kind, k, t, p, t0, lean: 0.45, slid: false });
  noteIs(p); handDown(t, p, vel);
  if (S.seq[t] === 2) { dropNote(t, p); return; }
  noteFlash(); send("w_pad", t, p, vel, 0);
}
function rxSlide(id, up) { const h = rx.down.get(id); if (h && h.kind === "in" && (h.slid || Math.abs(up) > 3)) { h.slid = true; h.lean = clamp(0.45 + up / 45, 0.05, 1); } }      // up is harder, and the reception clears
// where the hand that holds a KEPT pad is: off the pad it keeps nothing, and let go there nothing happens (a finger: as near as a press on it may be)
function rxOver(id, p) { const q = rx.keep, on = (h) => h.rxPad && h.rxPad[0] === "kept" && h.rxPad[1] === q.k; if (q && q.id === id) q.off = !(lastPtr === "mouse" ? under(p, on) : nearby(p, on)); }
function rxUp(id, gone = false) {                       // gone: broken off, by the system or by a second finger
  if (rx.keep && rx.keep.id === id) {                   // a KEPT pad: a tap goes back to it; one held long enough has kept already
    const q = rx.keep;
    rx.keep = null;
    if (!gone && !q.off && !q.done && q.t === sel.t && performance.now() - q.t0 < 300) { if (q.full) rxDo("recall", q.k); else say("Kept pad " + (q.k + 1) + " is empty. Hold it to keep what you hear"); }
    return;
  }
  const h = rx.down.get(id);
  if (!h) return;
  rx.down.delete(id); handUp(h.t, h.p);
  if (h.kind === "in" && rx.press && ![...rx.down.values()].some((q) => q.kind === "in")) { rx.press = 0; send("w_expr", h.t, 3, 0); }
  if (S.seq[h.t] !== 2) send("w_pad", h.t, h.p, 0);
}
addEventListener("blur", () => { for (const id of [...rx.down.keys()]) rxUp(id); rx.keep = null; });      // (the window left with a key of the computer's down: 159)
// Two pads held by two fingers: the first gives the tune, the second the beat (18-phone-frame-fingers.js asks at each finger's down, move and up, as for BRACKISH's keys)
function rxFinger(e) {
  if (!rx.fingers.size && !(drag && drag.r && drag.r.rxPad)) return false;
  const p = at(e), r = two ? null : under(p, (q) => q.rxPad || q.click || q.drag);
  rx.keep = null;                                       // (a KEPT pad under the first is let be: that was no press by itself)
  if (!r || !r.rxPad) return false;
  try { cv.setPointerCapture(e.pointerId); } catch {}
  rx.fingers.set(e.pointerId, p.y); rxDown("f" + e.pointerId, ...r.rxPad);
  return true;
}
function rxFingerMove(e) { if (!rx.fingers.has(e.pointerId)) return false; rxSlide("f" + e.pointerId, rx.fingers.get(e.pointerId) - at(e).y); rxOver("f" + e.pointerId, at(e)); return true; }
function rxFingerUp(e, gone) { if (!rx.fingers.has(e.pointerId)) return false; rx.fingers.delete(e.pointerId); rxUp("f" + e.pointerId, gone); return true; }
// The computer's keys on a radio: 1 to 8 tune in to its stations, 9 NUDGE, 0 DICE. True: taken
function rxKey(e) {
  if (!(e.key >= "0" && e.key <= "9") || e.repeat || !isRadio(sel.t)) return false;
  if (e.key === "9" || e.key === "0") rxDo(e.key === "9" ? "nudge" : "dice");
  else if (!rx.down.has(e.code || e.key)) rxDown(e.code || e.key, "in", +e.key - 1);
  return true;
}
const RX_PADW = { in: "Tune in ", beat: "Beat of ", bits: "Bits of ", kept: "Kept " }, RX_PADH = { in: "TUNE IN", beat: "BEAT", bits: "BITS", kept: "KEPT" };
function rxPadHit(kind, k, x, y, w, h, V) {             // a press on a pad, wherever it is drawn
  const m = kind === "kept" ? rxMoment(sel.t, k) : null, gap = kind !== "kept" && rxGap(V, k) ? "\n- Only static there: " + rxGapWhy(V, k) : "";
  const own = kind !== "kept" && rxKept(sel.t, k), words = RX_PADW[kind] + (k + 1) + (kind !== "kept" ? ", " + rxStation(k) + (own ? ", a kept sound, " + rxLongW(sel.t, k).toLowerCase() : "") : m ? ", " + rxMhz(m.tune) + (m.uni ? ", dice " + m.uni : "") : ", empty");
  return hit(x, y, w, h, { tip: words + rxHelp(kind === "kept" && !m ? "KEPT EMPTY" : RX_PADH[kind]) + (kind !== "kept" ? rxOwnHelp() : "") + gap, rxPad: [kind, k], ...(kind !== "kept" ? { menu: (q) => rxStationMenu(q, k) } : {}), hold: () => {}, start: () => { rxDown("pad", kind, k); return 0; }, drag: (d) => { rxSlide("pad", -d.dy); rxOver("pad", mouse); }, end: (gone) => rxUp("pad", gone) });
}

// ---- the picture and the dial
// A hand on TUNE, by the picture or the dial (rx.tune, from its press to its end): on which track, where TUNE was, the value it goes on from. A press of the
// mouse on the dial sets it at once. A finger's may still be a scroll or a hold for the station's list: it is set when the finger is lifted, or drawn along.
// Broken off, TUNE is where it was. Another track chosen meanwhile, by the Move or another page: the hand turns nothing there
function rxGrab(v, now1) { const p = par.get(RXP.TUNE); rx.tune = { t: sel.t, was: p.v, had: p.lock === 2, v, set: false }; if (now1) rxTuneTo(v); return rx.tune; }
function rxTuneTo(v) { const s = rx.tune; if (s && s.t === sel.t && isRadio(s.t)) { s.set = true; setPar(2, par.get(RXP.TUNE), clamp(v)); } }
function rxTuneEnd(gone) {
  const s = rx.tune;
  if (gone && s && s.set) { if (lockStep >= 0 && !s.had && s.t === sel.t) send("w_unlock", s.t, RXP.TUNE, instOf(s.t, 2)); else rxTuneTo(s.was); }
  rx.tune = null;
}
const rxCanvas = () => { const c = document.createElement("canvas"); c.width = c.height = 1; return c; };
const rxRackAt = { pic: rxCanvas(), dial: rxCanvas() }, rxBigAt = { pic: rxCanvas(), dial: rxCanvas() };      // each view's own: rows of the picture are pulled aside on it, before it is put on the page whole
function rxOn(c, w, h, draw) { if (c.width !== w || c.height !== h) { c.width = w; c.height = h; } const q = c.getContext("2d"); q.imageSmoothingEnabled = false; draw(q); return c; }
function rxPic(x, y, w, h, V, at) {                     // drag it across, and the needle moves a little
  const p = par.get(RXP.TUNE);
  if (V) g.drawImage(rxOn(at.pic, w, h, (q) => rxPicture(q, w, h, V, rx.A, now / 1000, rxCols(), { calm: bkCalm, still: V.step < 0 && !V.held })), x, y); else rect(x, y, w, h, WELL);
  rx.pic = [x + OX, y, w, h];
  hit(x, y, w, h, { tip: rx.tip + rxHelp("PICTURE"), rxPic: true, start: () => rxGrab(p.v, false), drag: (d, s) => rxTuneTo(s.v + d.dx / w * 0.6), end: rxTuneEnd, menu: pmenu(2, p), par: p, pdv: 2 });
}
const rxCols = () => [0, 1, 2, 3, 4, 5, 6, 7].map(tcol);
function rxTuner(x, y, w, h, V, at) {                   // the dial itself: the needle goes where it is pressed, and follows
  const p = par.get(RXP.TUNE), ox = OX, own = pmenu(2, p), label = (q) => rxLabel(w, h, V, q.x - ox - x, q.y - y);
  if (V) g.drawImage(rxOn(at.dial, w, h, (q) => rxDial(q, w, h, V, par.get(RXP.REACH).v, p.v, rxCols())), x, y); else rect(x, y, w, h, WELL);
  const at0 = label(mouse), near = at0 >= 0 && mouse.x >= ox + x && mouse.x < ox + x + w && mouse.y < y + h;      // (on a station's number: what that station is)
  hit(x, y, w, h, { tip: "TUNE  " + p.text + rxHelp("TUNE") + (near ? "\n- Station " + (at0 + 1) + ": " + rxStation(at0) + (rxKept(shownT(), at0) ? ", a kept sound" : "") + rxOwnHelp() : ""), rxDial: label, cursor: "ew-resize", start: (q) => rxGrab(clamp((q.x - ox - x) / w), lastPtr === "mouse"), drag: (d, s) => rxTuneTo(s.v + d.dx / w), click: () => { if (rx.tune && !rx.tune.set) rxTuneTo(rx.tune.v); }, end: rxTuneEnd, menu: (q) => { const k = label(q); if (k >= 0) rxStationMenu(q, k); else own(q); }, par: p, pdv: 2 });
}

// ---- kept sounds: a station plays a sound of its own in place of its track (docs/M0-AUDIT.md 808)
const rxPlaced = (t) => (proj.rxPlace && proj.rxPlace.t === t && isRadio(t) ? proj.rxPlace.k : -1);      // the station the next sound goes to; -1: none is chosen
function rxTakes(t) {                                   // .. asked for by a sound on its way: with none chosen it is not guessed, and what to do is said
  const k = rxPlaced(t);
  if (k < 0) say(trackName(t) + " IS A RADIO: WHICH STATION? LET THE SOUND GO ON A STATION'S PAD, OR " + (lastPtr === "mouse" ? "RIGHT-CLICK THE PAD" : "HOLD ITS NUMBER ON THE DIAL") + ", CHOOSE A SOUND, AND LOAD IT THEN.");
  return k;
}
function rxMissed() { if (proj.rxPlace && (proj.rxPlace.drop || PHONE)) proj.rxPlace = null; }      // the sound did not come: it could not be read or fetched, or none was picked on the phone
function rxDropAt(t) {                                  // something let go over a pad, or a station's number on the dial: that station takes it
  if (t !== sel.t || showMaster || !isRadio(t)) return;
  const r = under(mouse, (q) => q.rxPad || q.rxDial), k = !r ? -1 : r.rxPad ? (r.rxPad[0] === "kept" ? -1 : r.rxPad[1]) : r.rxDial(mouse);
  if (k >= 0) proj.rxPlace = { t, k, drop: true };
}
// a sound sent to station k: once it has landed the station chosen for it waits for no other; one let go on a station was for that sound alone, landed or refused
function rxLanded(t, k, label) { const p = proj.rxPlace, q = p && p.t === t && p.k === k ? p : null; if (q && q.drop) proj.rxPlace = null; whenDone(() => { if (q && proj.rxPlace === q) proj.rxPlace = null; if (rxKept(t, k)) say("STATION " + (k + 1) + " OF " + trackName(t) + " KEEPS " + label + ": " + rxLongW(t, k) + "."); }); }      // (refused, the engine's own words say why)
function rxStationMenu(pt, k) {                         // a station's list: what it plays
  const t = sel.t, kept = rxKept(t, k), st = "STATION " + (k + 1), undo = ". Undo brings back what the station had", own = names[k] || "TRACK " + (k + 1);
  openMenu(pt.x, pt.y, st + ": " + rxStation(k) + (kept ? ", " + rxLongW(t, k) : ""), [
    ...[1, 2, 4, 8].map((b) => ({ label: "KEEP THE LAST " + b + (b === 1 ? " BAR" : " BARS"), tip: "What was just heard, " + b + (b === 1 ? " bar" : " bars") + " of it, becomes this station's own sound. While it plays the bars end on the bar line last passed. About thirty-five seconds are kept: fewer bars are taken below 64 beats a minute, or when less has played" + undo,
      pick: () => grabSend(t, k, -1, b) })),
    { sep: true },
    { label: "A SOUND...", tip: "A sound file for this station: " + (PHONE ? "choose one on this device" : "load one from the browser's samples, or let one go on its pad") + ". It plays eight bars of it at most" + undo,
      pick: () => { proj.rxPlace = { t, k }; if (PHONE) return pickSound(); ui.bopen = true; browseTo("SAMPLES"); keep(); say("THE NEXT SOUND YOU LOAD GOES TO " + st + ": DOUBLE-CLICK ONE IN THE BROWSER."); } },
    { label: "A SCENE...", tip: "A scene is played through out of hearing, without this radio, and its sound becomes this station's. A list asks which" + undo, pick: () => setTimeout(() => rxSceneMenu(pt, t, k), 0) },
    { sep: true },
    { label: "THE TRACK ITSELF", on: !kept, tip: "This station plays track " + (k + 1) + ", " + own + ", as it plays now" + (kept ? undo : ""),
      pick: () => { if (!kept) return say(st + " PLAYS " + own + " ALREADY."); send("w_builtin", t, k, 16); whenDone(() => say(st + " PLAYS " + own + " AGAIN. UNDO BRINGS ITS SOUND BACK.")); } }]);
}
// how long scene k is, in bars, as the engine counts it (core/badrec_kept.c, rx_scene_bars): its longest clip with something in it, at its rate and
// feel, to the bar line after it, eight at most. 0: no clip in it but track t's own
const RX_STEP = [16, 8, 4, 2, 4 / 3, 1, 2 / 3, 0.5];    // how many sixteenths a step lasts at each RATE (17-routes-lower.js, SPEEDS)
const rxSceneBars = (t, k) => clamp(Math.ceil(Math.max(0, ...model.tracks.map((T, i) => {
  const q = i !== t && tr(i).used >> k & 1 ? clipOf(model, i, k) : null;
  return q ? q.len * RX_STEP[(q.speed ?? 5) & 7] * (q.feel ? 4 / 3 : 1) : 0;
})) / 16 - 0.01), 0, 8);
function rxSceneMenu(pt, t, k) {
  const rows = Array.from({ length: 16 }, (_, i) => ({ i, n: rxSceneBars(t, i) })).filter((q) => q.n > 0);
  if (!rows.length) return say("NO SCENE HOLDS A CLIP OF ANOTHER TRACK YET.");
  openMenu(pt.x, pt.y, "A SCENE FOR STATION " + (k + 1), rows.map(({ i, n }) => ({ label: (i + 1) + (snames[i] ? " " + snames[i] : ""), tip: "Scene " + (i + 1) + (snames[i] ? ", " + snames[i] : "") + ": " + n + (n === 1 ? " bar" : " bars") + ", as every track but this radio plays it. A muted track is not in it",
    pick: () => renderAsk({ to: "station", t, st: k, k: i, a: 0, n: n * 16, name: (snames[i] || "SCENE " + (i + 1)).toUpperCase() }) })));
}
// The scene, played by the second engine that has the project in it (04-library.js, renderLoop): twice round, and the second time is kept, so that what
// rings on over its end is there at its beginning. What every track and return gives the master, before the master's effects: the radio's own track passes those
async function rxScene({ x, run, song, lost }, q, words) {
  const n = Math.round(q.n * 15 / (song.bpm || 120) * 44100), no = " NOTHING WAS KEPT.", most = sndSecs(model.tracks[q.t]), noMem = () => say("THERE WAS NO MEMORY FOR " + q.name + "." + no);
  if (n > most * 44100) return say(q.name + " IS " + Math.ceil(n / 44100) + " SECONDS LONG AT THIS TEMPO, AND A STATION KEEPS " + most + " AT MOST." + no);
  let D, peak = 0;
  try { D = new Float32Array(n * 2); } catch { return noMem(); }
  const stems = x.w_stems(1);
  run("w_metro", 0); run("w_arrmode", 0); run("w_solo", q.t, 0); run("w_mute", q.t, 1); run("w_scene", q.k);
  for (let i = 0, at = 0; at < 2 * n; i++, at += 128) {
    if (renderStop) return say("THE RENDER IS CALLED OFF." + no);
    x.w_render(128);
    if (at + 128 > n) {
      const f = new Float32Array(x.memory.buffer, stems, 2560);
      for (let j = Math.max(0, n - at), m = Math.min(128, 2 * n - at); j < m; j++) { let l = 0, r = 0; for (let c = 0; c < 2560; c += 256) l += f[c + j], r += f[c + 128 + j]; D[at + j - n] = l; D[at + j] = r; peak = Math.max(peak, Math.abs(l), Math.abs(r)); }
    }
    if (i % 500 === 499) { say(words + " " + Math.round(at / n * 50) + " PERCENT"); await new Promise((d) => setTimeout(d, 0)); }
  }
  if (peak < 1e-4) return say("NOTHING SOUNDS IN " + q.name + ": ITS TRACKS ARE MUTED, OR EMPTY." + no + lackWords(lost));
  await new Promise((d) => setTimeout(d, 250));         // (what the engine said while this was busy is heard first: a tempo changed, another project opened)
  if (q.proj !== proj) return otherSaid("NOTHING WAS KEPT IN IT");
  if (!isRadio(q.t)) return say(trackName(q.t) + " IS NO RADIO ANY MORE." + no);
  if (Math.abs(S.state[1] - (song.bpm || 120)) > 0.01) return say("THE TEMPO WAS CHANGED WHILE " + q.name + " WAS RENDERED: THE SOUND NO LONGER FITS." + no);
  try { putSound(q.t, q.st, D, q.name.slice(0, 23), 2); } catch { return noMem(); }
  whenDone(() => { if (rxKept(q.t, q.st)) say("STATION " + (q.st + 1) + " OF " + trackName(q.t) + " KEEPS " + q.name + ": " + rxLongW(q.t, q.st) + "." + lackWords(lost)); },
    (a) => (!a.words || /^That sound could not be taken in/.test(a.words) ? noMem() : say(String(a.words).toUpperCase() + "." + no)));      // (its length is right: what is left is memory, which the engine refuses without a word)
}

// ---- values
// a value's words as short as the rack has room for (the mockup's own shortenings)
const rxShort = (s) => s.replace(" %", "%").replace(" BARS", "B").replace(" BAR", "B").replace(" BEATS", " BT").replace("AT ONCE", "0").replace("ANYWHERE", "ALL").replace(" OCT", " OC").replace(" DB", "");
function rxKnob(id, x, y, cw = 38) {                    // the page's knob, 19 across; on it the short word, in its help the whole one
  const p = par.get(id), was = p.text, idle = rxIdle(id);
  inkTo(RXHUE[id >> 3]);
  p.text = rxShort(was);
  try { knobCell(2, p, x, y, p.label, cw, idle, 19, "", true); } finally { p.text = was; }
  const h = hits[hits.length - 1];
  if (h && h.par === p && typeof h.tip === "string") h.tip = h.tip.replace("  " + rxShort(was), "  " + was);
  inkTo(INK);
}
// a choice as a bar of its words, round at its outer ends only: x, y, how wide with its label, the label's room, how high
function rxPick(id, x, y, w, lab, V, h = 11) {
  const p = par.get(id), hue = RXHUE[id >> 3], L = p.q.choices || [], n = L.length, cur = val(p) - p.min, X = x + lab, W0 = w - lab, wide = L.map((s) => tw(rxShort(s)) + 4), sum = wide.reduce((a, b) => a + b, 0), ty = y + ((h - 7) >> 1);
  const work = id === RXP.HOW && V && V.way >= 0 && V.way !== cur ? V.way : -1, why = work >= 0 && V.m >= 0 ? (RX_WHY[V.why] || RX_WHY[0])(V.m + 1) : "", deal = id === RXP.HOW && V && !V.st.some((k) => k === RXS.KEPT);
  let sx = X, mark = null;
  if (lab) text(x, ty, p.label, DIM);
  L.forEach((s, i) => {
    const w1 = i === n - 1 ? X + W0 - sx : Math.round(wide[i] / sum * W0), on = cur === i, idle = deal && i === 1 ? "No station is a kept sound" : "";
    const over = hit(sx, y - 1, w1, h + 2, { tip: p.label + ": " + s + (on ? ", chosen" : "") + helpOf(p) + (id === RXP.HOW ? rxHelp(s) : "") + (idle ? "\n- It does nothing now: " + idle : "") + (work >= 0 && (on || i === work) ? "\n- At work now: " + L[work] + (why ? ". " + why : "") : "") + lockTipOf(p, "Set it"), click: () => { setInt(2, p, p.min + i); say(p.label + " " + s + "."); }, menu: pmenu(2, p) });
    rect(sx, y, w1 - 1, h, on ? hue : OFF);
    if (over && !on) box(sx, y, w1 - 1, h, INK);
    text(sx + ((w1 - 1 - tw(rxShort(s))) >> 1), ty, rxShort(s), on ? PAPER : idle ? RXDARK : DIM);
    if (i === work) rect(sx + 1, y + h - 2, w1 - 3, 1, hue);      // (the one at work, where that is not the one chosen)
    for (const cx of [i ? -1 : sx, i === n - 1 ? sx + w1 - 2 : -1]) if (cx >= 0) { rect(cx, y, 1, 1, PANEL); rect(cx, y + h - 1, 1, 1, PANEL); }
    if (on) mark = sx + w1 - 6;
    sx += w1;
  });
  if (lab) lockSign(p, x + lab - 6, y + ((h - 4) >> 1)); else if (mark !== null) lockSign(p, mark, y, true);
}
const rxLit = (c, u) => { const n = (s, q) => parseInt(s.slice(1 + 2 * q, 3 + 2 * q), 16); return "#" + [0, 1, 2].map((q) => Math.round(n(PANEL, q) * (1 - u) + n(c, q) * u).toString(16).padStart(2, "0")).join(""); };      // so much of a colour over the panel's

// ---- the rack's panel. Its places are the mockup's, 4 to the left and 16 up
const RX_KNOBS = [[0, 1, 2, 3, 4, 5, 6, 7], [8, 12, 13, 14], [16, 17, 18, 19, 20, 21, 23]], RX_PICKS = [9, 10, 11, 15];
function rxOnAir(x, y, w, V, spread) {                  // where the needle stands, whose tune and whose beat, and the reception. spread: across the large view, and the reception in numbers
  if (!V) return;
  const r = V.r < 0 ? V.m : V.r, part = (X, k, word, room) => { const nm = fitw(rxStation(k), room - tw(word) - 4); text(X, y, nm, tcol(k)); text(X + tw(nm) + 4, y, word, DIM); return X + tw(nm) + 4 + tw(word); }, half = (w - 38 - 24) >> 1;
  text(x, y, rxMhz(V.u / 8), INK);
  if (V.lost) text(x + ((w - tw("LOST")) >> 1), y, "LOST", DIM); else { part(x + 37, V.m, "TUNE", half - 2); part(spread ? x + (w >> 1) + 4 : x + 115, r, "BEAT", half - 2); }
  if (spread) { const s = Math.round(clamp(V.q) * 100) + "%"; return void text(x + w - tw(s), y, s, DIM); }      // (as a number where there is room, as the mockup has it)
  const q = Math.round(V.q * 5), bx = x + w - 15;
  for (let i = 0; i < 5; i++) rect(bx + i * 3, y + 5 - i, 2, i + 2, i < q ? INK : OFF);
}
function drawRadio(x, y) {
  if (x + 748 <= 0 || x - 4 >= W || !par.get(RXP.LEVEL)) return;      // scrolled out of sight: nothing is drawn and nothing is asked of the engine
  const V = rxLook(), X = (n) => x + n - 4, Y = (n) => y + n - 16, BX = [268, 430, 592], BW = 154;
  rxPic(X(6), Y(15), 208, 90, V, rxRackAt);
  if (rx.dev !== seldev) { if (seldev === "src" && V && !drag) say("Bad Reception. " + rx.tip); rx.dev = seldev; }      // the instrument chosen: where it stands
  rxOnAir(X(7), Y(107), 208, V, false);
  rxTuner(X(6), Y(116), 208, 35, V, rxRackAt);
  let ay = Y(15);
  for (const [k] of BK_ACTS) { const h = k === "undo" || k === "keep" ? 28 : 38; rxBlock(k, X(218), ay, 44, h); ay += h + 1; }
  RXPAGE.forEach((w, p) => section(X(BX[p]), Y(18), BW, w, RXHUE[p], 133)); inkTo(INK);
  RX_KNOBS.forEach((ids, p) => ids.forEach((id, i) => rxKnob(id, X(BX[p] + (i % 4) * 38), Y(30 + (i >> 2) * 43))));
  RX_PICKS.forEach((id, i) => rxPick(id, X(BX[1]), Y(78 + i * 18), BW - 1, 40, V));
  text(X(BX[2]) + ((BW - tw("SET")) >> 1), Y(121), "SET", DIM); rxPick(RXP.SET, X(BX[2]), Y(132), BW - 1, 0, V);
  if (V) {                                              // the stations as they stand on the dial: each a button, how strong it is on it
    const near = V.a < 0 || rxGap(V, V.a) ? RXDARK : tcol(V.a);
    if (V.a >= 0) { text(X(BX[0]), Y(118), "STATION " + (V.a + 1), DIM); text(X(BX[0] + 62), Y(118), fitw(rxStation(V.a), 90), near); } else text(X(BX[0]), Y(118), "NO STATION", DIM);
    rxOrder(V).forEach((k, i) => {
      const sx = X(BX[0] + i * 19), sy = Y(118), on = V.a === k && !rxGap(V, k), c = rxGap(V, k) ? RXDARK : tcol(k), num = String(k + 1), over = rxPadHit("in", k, sx, sy + 9, 19, 22, V), down = V.held >> k & 1;
      rect(sx, sy + 11, 18, 18, on ? c : OFF); if (over || down) box(sx, sy + 11, 18, 18, INK);
      text(sx + ((18 - tw(num)) >> 1), sy + 13, num, on ? PAPER : c);
      for (let j = 0; j < 3; j++) { const n = Math.round(4 * V.pow[k] * (j + 1) / 3); rect(sx + 4 + j * 4, sy + 26 - n, 2, n, on ? PAPER : rxGap(V, k) ? GREY : DIM); }
    });
  }
}

// ---- the large view: over the session, the rack still under it. The picture with the four blocks at its right, the dial, the four rows of pads, and the
// three pages side by side; narrower than 540: one page at a time
const RX_PADT = 20, RX_PARTT = 106, rxTall = () => (W - 16 < 540 ? 344 : 329);
function drawRadioBig(x, top, Wd, h) { if (par.get(RXP.LEVEL)) inFace(SILKF, () => rxBig(x, top, Wd, h)); }
function rxBig(x, top, Wd, h) {
  const V = rxLook(), narrow = Wd < 540, ph = clamp(h - 2 - 11 - 36 - 3 - (4 * RX_PADT + 6) - 3 - RX_PARTT - (narrow ? 15 : 0), 60, 140);
  rxPic(x, top, Wd - 46, ph, V, rxBigAt);
  { const u = (ph - 3) / 4.6, a = Math.round(1.3 * u), b = Math.round(u), hs = [a, a, b, ph - 3 - 2 * a - b]; let y = top; BK_ACTS.forEach(([k], i) => { rxBlock(k, x + Wd - 44, y, 44, hs[i]); y += hs[i] + 1; }); }
  let y = top + ph + 2;
  rect(x, y, Wd, 11, WELL); rxOnAir(x + 4, y + 2, Wd - 8, V, true);
  rxTuner(x, y + 11, Wd, 36, V, rxBigAt);
  y += 11 + 36 + 3;
  rxPads(x, y, Wd, RX_PADT, V);
  y += 4 * (RX_PADT + 2) + 1;
  if (narrow) {
    RXPAGE.forEach((w, i) => { const bx = x + Math.round(i * Wd / 3), bw = x + Math.round((i + 1) * Wd / 3) - bx; bkSeg(bx, y, bw, 13, w, rx.part === i, i === 0, i === 2, { tip: w + (rx.part === i ? ": shown" : ": click to show it"), click: () => { rx.part = i; } }, RXHUE[i]); });
    rxPart(rx.part, x, y + 15, Wd, V);
  } else for (let i = 0; i < 3; i++) { const a = Math.round(i * (Wd + 4) / 3), b = Math.round((i + 1) * (Wd + 4) / 3); rxPart(i, x + a, y, b - a - 4, V); }
}
function rxPads(x, y, Wd, h, V) {                       // the four rows of eight, h high each; those that are on the step chosen are framed
  const lab = 42, at8 = (i) => x + lab + Math.round(i * (Wd - lab + 2) / 8), onStep = lockStep >= 0 ? (seqData(sel.t, sel.c).get(lockStep) || []).map((n) => n[2]) : [];
  RX_ROWS.forEach(([word, kind, n0]) => {
    text(x, y + ((h - 7) >> 1), word, DIM);
    for (let k = 0; k < 8; k++) rxPad(kind, k, at8(k), y, at8(k + 1) - at8(k) - 2, h, V, n0 >= 0 && onStep.some((p) => p === n0 + k || (kind === "in" && p >= 24 && (p - 60 - k) % 8 === 0)));
    y += h + 2;
  });
}
function radioPads(x, y, Wd, h) { if (par.get(RXP.LEVEL) && h >= 40) inFace(SILKF, () => rxPads(x + 2, y, Wd - 4, Math.floor(h / 4) - 2, rxLook())); }      // .. on an upright phone, in the place of the keys (20-phone-layout.js)
function rxPad(kind, k, x, y, w, h, V, onStep) {        // one of the thirty-two
  const kept = kind === "kept", m = kept ? rxMoment(sel.t, k) : null, gap = !kept && rxGap(V, k), c = kept ? "#4bd26b" : tcol(k), held = [...rx.down.values()].find((q) => q.kind === kind && q.k === k && q.t === sel.t), hold = kept && rx.keep && rx.keep.k === k && rx.keep.t === sel.t ? rx.keep : null;
  const down = !!held || (!!V && !V.lost && kind !== "kept" && (kind === "in" ? V.held >> k & 1 : kind === "beat" ? V.beat === k : V.bits === k)), lit = !down && !gap && !!V && !V.lost && (kind === "in" ? V.m === k : kind === "beat" ? V.r === k : kind === "bits" && V.c === k);
  const over = rxPadHit(kind, k, x, y, w, h, V), off = kept ? !m : gap, building = hold && !hold.done && performance.now() - hold.t0 > 300;
  fillr(x, y, w, h, down ? c : lit ? rxLit(c, 0.4) : PANEL);
  if (kind === "in" && V && !gap && !down && V.a === k) { const n = Math.round(clamp(V.q) * (h - 2)); rect(x + 1, y + h - 2 - n, w - 2, n, rxLit(c, 0.55)); }      // how well it is heard
  if (building) rect(x + 1, y + h - 4, Math.round((w - 2) * clamp((performance.now() - hold.t0 - 300) / 1200)), 2, INK);
  rect(x + 1, y + h - 2, w - 2, 1, building || (kind === "beat" && V && V.hits[k] > 0.35) ? "#ffffff" : off ? OFF : c); rect(x + 2, y + h - 1, w - 4, 1, off ? OFF : c);
  const word = kind === "in" ? fitw(rxStation(k), w - 3) : kept ? (m ? rxMhz(m.tune) : "-") : String(k + 1);
  text(x + ((w - tw(word)) >> 1), y + ((h - 9) >> 1), word, down ? PAPER : off ? RXDARK : lit ? "#ffffff" : c);
  if (onStep) box(x, y, w, h, "#ffffff"); else if (over && !down) box(x, y, w, h, INK);
}
function rxPart(p, X, Y, w, V) {                        // one page: its choices, and its knobs in fours
  const x = X + 3, wd = w - 6, step = Math.floor(wd / 4), cx = (i) => x + (i % 4) * step + ((step - 38) >> 1);
  section(x, Y + 3, wd, "", RXHUE[p], RX_PARTT - 4); inkTo(INK);
  text(x, Y + 6, RXPAGE[p], RXHUE[p]);
  if (p === 0) RX_KNOBS[0].forEach((id, i) => rxKnob(id, cx(i), Y + 20 + (i >> 2) * 42));
  if (p === 1) { rxPick(RXP.HOW, x + tw("CROSS") + 8, Y + 3, wd - tw("CROSS") - 8, tw("HOW") + 7, V, 13); RX_PICKS.slice(1).forEach((id, i) => rxPick(id, x, Y + 19 + i * 15, wd, 42, V, 13)); RX_KNOBS[1].forEach((id, i) => rxKnob(id, cx(i), Y + 66)); }
  if (p === 2) { text(x + ((wd - tw("SET")) >> 1), Y + 6, "SET", DIM); rxPick(RXP.SET, x, Y + 15, wd, 0, V); RX_KNOBS[2].forEach((id, i) => rxKnob(id, cx(i), Y + 28 + (i >> 2) * 38)); }
}
