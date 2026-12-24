// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---------------------------------------------------------------- the pitch bend (docs/M0-AUDIT.md 797)
// The track's PAD BEND and BEND RANGE, chosen where the keys' LAYOUT is and on the phone's SOUND page, and the strip that stands
// in place of the keys' left column while PAD BEND is on: a finger drags it up or down from where it lands, and let go it
// springs back. It shows the bend itself, whoever bends it. While it is there the keys and the strip are played by as many
// fingers as there are: one bends what the others hold
const PBC = ["#10204f", "#2b52d6", "#6f95ff"], PBTOP = 24, MXBEND = 5;      // (the Move's three blues for its column: core/ctl_bend.c; the lane BEND's number on a track's mixer: core.h, MX_BEND)
// by: what holds the strip ("drag" or a finger's id), on which track, how far it has gone; drawn: the frame it was last on the screen; fingers: the second finger's and the others'
const pb = { by: null, t: -1, y0: null, v: 0.5, drawn: -1, fingers: new Map() };
const srcType = (t) => { const d = t >= 0 && model && CAT && model.tracks[t] && find(model.tracks[t].devices, "src"); return d ? CAT.byType.get(d.type) || null : null; };
// a track's two values, and why it has none: the Move's words (core/ctl_bend.c, c_bend_idle)
function pbOf(t) {
  const T = (t >= 0 && model && model.tracks[t]) || {}, lay = T.layout | 0, y = srcType(t), june = isJune(t), q = june && y.params.find((p) => p.label === "BEND"), d = june && find(T.devices, "src");
  const never = T.type === 2 ? "Not on a kit" : T.type === 3 ? "Not on audio" : T.type !== 0 && T.type !== 1 ? "Empty track" : T.type === 0 && (!y || y.uid) ? "This device does not bend" : "";
  const own = never ? "" : lay === 4 && isStrum(t) ? "Not on STRUM" : lay === 5 && isBrackish(t) ? "Not on TANKS" : lay === 6 && isRadio(t) ? "Not on RADIO" : "";
  return { on: !!(T.bend | 0), range: june ? Math.round(d.p[q.id] === undefined ? q.def : d.p[q.id]) : T.brange === undefined ? 2 : T.brange | 0, june, never, own, why: never || own, strip: !!(T.bend | 0) && !never && !own };
}
const pbRanges = (june) => (june ? [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12] : [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, PBTOP]);
const pbSaid = (n) => n + (n === 1 ? " SEMITONE" : " SEMITONES");
function pbSet(t, on) {
  if (send("w_set", t, 0, 5, on ? 1 : 0) === false) return;
  say("PAD BEND: " + (on ? "ON. THE LEFT COLUMN BENDS." : "OFF."));
}
function pbRangeMenu(t, x, y) {
  const b = pbOf(t);
  openMenu(x, y, "BEND RANGE", pbRanges(b.june).map((n) => ({ label: n + " ST", on: n === b.range, tip: "The track bends by " + pbSaid(n).toLowerCase() + " up or down" + (b.june ? ". It is JUNE's own BEND" : ""),
    pick: () => { if (send("w_set", t, 0, 6, n) !== false) say("BEND RANGE: " + pbSaid(n) + "."); } })));
}
const pbTip = (b, piano) => (b.why ? "Pad bend: " + (b.on ? "on" : "off") + ". " + b.why : "Pad bend: " + (b.on ? "on" : "off") + ". The left column of the pads bends the pitch, and springs back when it is let go" + (piano ? ". The piano here has none" : ""));
const pbRangeTip = (b) => "Bend range: " + pbSaid(b.range).toLowerCase() + (b.never ? ". " + b.never : ". How far the whole track bends either way, by the pads or a keyboard's pitch wheel" + (b.june ? ". It is JUNE's own BEND" : ""));
function pbRows(t, x, y, piano) {                     // the two values as rows of the keys' LAYOUT list
  const b = pbOf(t);
  return [{ sep: true }, { label: "PAD BEND", on: b.on && !b.why, off: !!b.why, tip: b.why || pbTip(b, piano), pick: () => pbSet(t, !b.on) },
    { label: "BEND RANGE: " + b.range + " ST", off: !!b.never, tip: b.never || pbRangeTip(b), pick: () => setTimeout(() => pbRangeMenu(t, x, y), 0) }];
}
function phoneBend(y, h, piano) {                       // the same two on the phone's SOUND page, over what plays the track. Returns the height they took
  const t = sel.t, b = pbOf(t);
  if (b.never || h < 46) return 0;                      // (a kit or an audio track has none; and what plays the track comes first)
  const w = W >> 1;
  button(1, y, w - 2, 16, "PAD BEND " + (b.on ? "ON" : "OFF"), b.on && !b.why, { tip: pbTip(b, piano) + (b.why ? "" : ". Tap to turn it " + (b.on ? "off" : "on")), click: () => (b.why ? say(b.why.toUpperCase() + ".") : pbSet(t, !b.on)) }, PBC[2]);
  button(w + 1, y, W - w - 2, 16, "BEND RANGE " + b.range + " ST", false, { tip: pbRangeTip(b) + ". Tap to choose", click: () => pbRangeMenu(t, w + 1, y - 60) }, PBC[2]);
  return 20;
}
// ---- the strip
function pbStrip(t, x, y, w, h) {
  const v = clamp(srcNow(ML_EXP, 1, false)), b = pbOf(t), mid = y + (h >> 1), at = Math.round((0.5 - v) * (h - 6)), st = (2 * v - 1) * b.range, cx = x + (w >> 1);
  pb.drawn = drawnN;
  hit(x, y, w, h, { cursor: "ns-resize", bendStrip: true, tip: "Pitch bend" + (Math.abs(st) < 0.005 ? "" : ": " + (st < 0 ? "-" : "+") + Math.abs(st).toFixed(2) + " semitones") + ". Drag up or down from where you press; let go and it springs back. All the way is " + pbSaid(b.range).toLowerCase(),
    start: () => { pbDown("drag", t); return 0; }, drag: (d) => pbTo("drag", d.dy, h), end: () => pbUp("drag") });
  fillr(x, y, w, h, PBC[0]);
  if (at) rect(x + 2, Math.min(mid, mid + at), w - 4, Math.abs(at), PBC[1]);
  rect(x + 2, mid + at - 1, w - 4, 3, PBC[2]);         // where the bend is
  for (let k = 0; k < 4; k++) { rect(cx - k, y + 4 + k, 2 * k + 1, 1, v > 0.505 ? PBC[2] : PBC[1]); rect(cx - k, y + h - 5 - k, 2 * k + 1, 1, v < 0.495 ? PBC[2] : PBC[1]); }     // up, and down
  if (at < -1 || at > 1) { rect(x + 2, mid, 3, 1, PBC[2]); rect(x + w - 5, mid, 3, 1, PBC[2]); }     // .. and where it rests
}
function pbDown(by, t) { if (pb.by !== null) return; pb.by = by; pb.t = t; pb.y0 = null; pb.v = 0.5; pb.drawn = drawnN; }
function pbTo(by, dy, h) {                            // half the strip's height is all the way
  if (pb.by !== by) return;
  if (pb.y0 === null) pb.y0 = dy;                   // (a finger's first move is told only once it has gone a few points: from there, so that it does not jump)
  let v = clamp(0.5 - (dy - pb.y0) / h);
  if (v === 0.5) v = 0.50001;                            // (still in the hand: a half exactly is a wheel let go)
  if (Math.abs(v - pb.v) < 1e-6) return;
  pb.v = v; send("w_expr", pb.t, 1, v);
}
function pbUp(by) {
  if (pb.by !== by) return;
  pb.by = null;
  if (pb.v !== 0.5) { pb.v = 0.5; send("w_expr", pb.t, 1, 0.5, -1); }
}
function pbWatch() { if (pb.by !== null && (pb.drawn < drawnN - 1 || pb.t !== sel.t || menu)) pbUp(pb.by); }      // the strip gone from the screen, another track or a list while it is held: let go, never left hanging
addEventListener("blur", () => { if (pb.by !== null) pbUp(pb.by); for (const f of [...pb.fingers.values()]) f.r.end(true); pb.fingers.clear(); });
// Several fingers on the keys and the strip, each a press of its own, while the strip is there (18-phone-frame-fingers.js asks at each
// finger's down, move and up). Without the strip a second finger is what it always was
const pbPlays = (r) => !!r && (!!r.bendKey || !!r.bendStrip);
function pbFinger(e) {
  if (pb.drawn < drawnN - 1 || two || (!pb.fingers.size && !(drag && pbPlays(drag.r)))) return false;
  const p = at(e), r = under(p, (q) => pbPlays(q) || q.click || q.drag);
  if (!pbPlays(r)) return false;
  try { cv.setPointerCapture(e.pointerId); } catch {}
  pb.fingers.set(e.pointerId, { r, y: p.y });
  if (r.bendStrip) pbDown(e.pointerId, sel.t); else r.start();
  return true;
}
function pbFingerMove(e) {
  const f = pb.fingers.get(e.pointerId);
  if (f && f.r.bendStrip) pbTo(e.pointerId, at(e).y - f.y, f.r.h);
  return !!f;
}
function pbFingerUp(e) {
  const f = pb.fingers.get(e.pointerId);
  if (!f) return false;
  pb.fingers.delete(e.pointerId);
  if (f.r.bendStrip) pbUp(e.pointerId); else f.r.end();
  return true;
}
// ---- the clip's lane BEND (796): the page's own value, as the engine has none of that name on the mixer it is kept with: semitones, by the range the track has now
function pbLane(dev) {
  const t = model ? model.tracks.findIndex((T) => (T.devices || []).includes(dev)) : -1, b = pbOf(t);
  if (t < 0 || b.never) return null;
  return { id: MXBEND, name: "Bend", label: "BEND", kind: 0, min: -b.range, max: b.range, def: 0.5, curve: 0, unit: 5, lock: 1, bend: true };
}
const pbWords = (q, v) => { const n = Math.round((2 * v - 1) * q.max * 100) / 100; return (n > 0 ? "+" : "") + (n || 0).toFixed(n % 1 ? 2 : 0) + " ST"; };      // (to the hundredth: a bend is seldom a whole semitone)
