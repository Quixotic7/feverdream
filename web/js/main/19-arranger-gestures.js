// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---------------------------------------------------------------- the arranger's gestures (docs/mockups/arranger-page/NOTES.md 2, 3 and 4)
// New empty clips, bent lines and notes recorded onto the timeline: what only the Move's arranger had. 05-session.js draws the arranger
// and asks here.

// ---- a new empty clip (740): NEW CLIP HERE in an empty place's list, a bar long; NEW CLIP picked in a row's LAY DOWN, then a drag along the row for its length.
// It is the timeline's own (ARR_NEW), so it takes no slot of the session. Not on an audio track: its clips are sounds. proj.arrNew: the rows it is picked on
const newPicked = (t) => !!proj.arrNew[t] && !rowAudio(t);
function newPick(t, on) { proj.arrNew[t] = on; }
function newClipLay(t, at, len) {
  if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
  send("w_arrnew", t, at, len); arrPick(t, at);
  whenDone(() => {                                      // laid: chosen, its notes open below, unless something else was chosen meanwhile
    const it = arrParse()[t].find((i) => i.at === at);
    if (!it) return;
    say(rowClip(t, it.clip) + " IS NEW ON " + rowName(t).toUpperCase() + ", AT " + posWords(at).toUpperCase() + ": " + lenWords(it.len) + ", EMPTY.");
    if (!arrange || !proj.selArr || proj.selArr.t !== t || proj.selArr.at !== at) return;
    deviceLetGo(); arrShow(t, it); ui.tab = 1; keep();
  });
}
const newHereRow = (t, at) => rowAudio(t) ? [] : [{ label: "NEW CLIP HERE", tip: "Lay a new empty clip here, one bar long, trimming what it covers, and open its notes. It is on the timeline only: it takes no slot of the session", pick: () => newClipLay(t, at, 16) }];
const layDownRows = (t) => rowAudio(t) ? [] : [{ label: "NEW CLIP", on: newPicked(t), tip: "Drag along the row for a new empty clip, as long as the drag. It is on the timeline only: it takes no slot of the session", pick: () => newPick(t, true) }, { sep: true }];

// ---- a bent line (741): Alt over a line between two points of a lane turns it white; dragged up or down it bends (ARR_RAMP), and goes where the pointer takes it.
// The bend is only drawn while it is dragged and sent once, as it is let go, so it is one step of undo however long the drag, and Escape leaves
// nothing behind. The engine writes a point every sixteenth; a line one sixteenth long, a level one, and a lane that moves in steps do not bend.
// arrBend: the line held: { t, id, p0, v0, p1, v1 (its two points), u (how far along it was taken, 0 to 1), up (rising), h (its height in dots), b (BEND), moved, off (called off), of (the project) }
let arrBend = null;
const bendGone = (u, b) => Math.pow(u, Math.pow(4, -b / 100));      // the share of the way gone at u of it, bent by b (core/cmd.c, ARR_RAMP)
const bendWord = (b) => (b > 0 ? "+" : "") + b;
const bendFrom = (q) => "FROM " + posWords(q.p0).toUpperCase() + " TO " + posWords(q.p1).toUpperCase();
// the line at mx, my, within r dots of it, that can bend. L: the lane as it is drawn { t, id, pts, x0, pw, yv, jump }
function bendSeg(L, mx, my, r, level = false) {      // (level: a level one instead, which does not bend, for its help)
  if (L.id < 0 || L.jump || L.pts.length < 2) return null;
  const p = (mx - L.x0) / L.pw, k = L.pts.findIndex((q, i) => q[0] <= p && i + 1 < L.pts.length && L.pts[i + 1][0] > p);
  if (k < 0) return null;
  const [[p0, v0], [p1, v1]] = [L.pts[k], L.pts[k + 1]];
  if (p1 - p0 < 2 || (Math.abs(v1 - v0) < 0.002) !== level) return null;
  for (const [q, v] of [[p0, v0], [p1, v1]]) { const px = Math.round(L.x0 + q * L.pw), py = L.yv(v); if (mx >= px - 4 && mx < px + 5 && my >= py - 3 && my < py + 6) return null; }      // (on a point: the point is what is taken)
  for (let dx = -r; dx <= r; dx++) {
    const u = ((mx + dx - L.x0) / L.pw - p0) / (p1 - p0);
    if (u >= 0 && u <= 1 && Math.hypot(dx, L.yv(v0 + (v1 - v0) * u) - my) <= r) return { t: L.t, id: L.id, p0, v0, p1, v1, u: Math.max(0.02, Math.min(0.98, (p - p0) / (p1 - p0))), up: L.yv(v1) < L.yv(v0), h: Math.abs(L.yv(v1) - L.yv(v0)), b: 0, moved: false, off: false, of: proj };
  }
  return null;
}
// what lane L shows of it now: the line held, or the one under the pointer with Alt down
function bendLook(L, inside) {
  if (arrBend && (!drag || arrBend.of !== proj)) arrBend = null;      // (another project opened under the hand: its drag is gone, and no end came)
  if (arrBend) return arrBend.t === L.t && arrBend.id === L.id && !arrBend.off ? arrBend : null;
  return altHeld && inside && !drag && !menu && !askBox ? bendSeg(L, mouse.x - OX, mouse.y, 6) : null;
}
const BEND_FLAT = "This line is level: it begins and ends at the same value, so there is nothing to bend. Drag one of its points up or down first";
const bendFlat = (L, inside) => altHeld && inside && !drag && !menu && !askBox && !!bendSeg(L, mouse.x - OX, mouse.y, 6, true);
function bendTake(q) { arrBend = q; }
function bendDrag(d) {                                  // the line goes with the pointer, there where it was taken; on a low one the pointer goes further than it, or a dot would be a big step
  const q = arrBend; if (!q || q.off) return;
  q.moved = true;
  const s = Math.max(1e-4, Math.min(1 - 1e-4, q.u + (q.up ? -d.dy : d.dy) / Math.max(q.h, 36)));
  q.b = Math.max(-100, Math.min(100, Math.round(-100 * Math.log(Math.log(s) / Math.log(q.u)) / Math.log(4))));
}
const bendAt = (q, p) => q.v0 + (q.v1 - q.v0) * bendGone((p - q.p0) / (q.p1 - q.p0), q.b);
// is the line still what it was: its two points in place, and (whole) none between them
function bendStill(q, whole) {
  const pts = q.of === proj && rowTl(q.t) ? lanePts(q.t, q.id).filter((p) => p[0] >= q.p0 && p[0] <= q.p1) : [], a = pts[0], b = pts[pts.length - 1];
  return pts.length > 1 && (!whole || pts.length === 2) && a[0] === q.p0 && b[0] === q.p1 && Math.abs(a[1] - q.v0) < 1e-4 && Math.abs(b[1] - q.v1) < 1e-4;
}
function bendSend(q, b, whole) {
  if (arrWriting()) { say(WRITING_WHY.toUpperCase() + "."); return false; }
  if (!bendStill(q, whole)) { say("THE LINE IS NOT WHAT IT WAS: IT IS NOT BENT."); return false; }
  send("w_arrramp", q.t, q.id, q.p0, q.p1, q.v0, q.v1, b);
  return true;
}
function bendEnd(cancelled) {                           // let go: sent, unless it was called off or never moved off straight
  const q = arrBend; arrBend = null;
  if (!q || q.off || cancelled || !q.b) return;
  if (bendSend(q, q.b, true)) say(laneName(q.t, q.id) + " OF " + rowName(q.t).toUpperCase() + " BENDS BY " + bendWord(q.b) + ", " + bendFrom(q) + ".");
}
function bendOff() {                                    // Escape: called off, true if there was one
  if (!arrBend || arrBend.off) return false;
  arrBend.off = true; say("NOT BENT."); return true;
}
function bendDraw(q, L, y, ih, gx, gw) {                // the straight line it was, in dashes, and BEND's label over the pointer
  if (!q.moved) return;
  const a = L.x0 + q.p0 * L.pw, b = L.x0 + q.p1 * L.pw;
  for (let x = Math.max(gx, Math.round(a) + 3); x < Math.min(gx + gw, b - 2); x++) if ((x - Math.round(a) - 3) % 8 < 4) rect(x, L.yv(q.v0 + (q.v1 - q.v0) * (x - a) / (b - a)), 1, 1, GREY);
}
function bendLabel(q, y, ih, gx, gw) {
  if (!q.moved) return;
  const w2 = "BEND " + bendWord(q.b), w = tw(w2) + 6, x = Math.max(gx + 1, Math.min(gx + gw - w - 1, mouse.x - OX + 7 - w)), ly = Math.max(y, Math.min(y + ih - 11, mouse.y - 14));
  rect(x, ly, w, 11, INK); text(x + 3, ly + 2, w2, PAPER);
}
const bendTip = (q, what) => "The line of " + what + " from " + posWords(q.p0) + " to " + posWords(q.p1) + ". Drag it up or down to bend it: BEND goes from -100 to +100. Escape calls it off. A bend is written as a point every sixteenth: to bend it again, undo first or draw a new line over it";
// a finger's way, and in the right-click list too: EARLY, STRAIGHT and LATE for the line the list was opened on. The list stays open, so one can be tried after the other
const BENDS = [["EARLY", 70], ["STRAIGHT", 0], ["LATE", -70]];
function bendRows(L) {
  const q = bendSeg(L, mouse.x - OX, mouse.y, lastPtr === "mouse" ? 6 : 10);
  if (!q) return [];
  let last = 1;
  return [{ seg: BENDS.map((b) => b[0]), tips: ["Bend this line: most of the way is gone early", "This line straight, from point to point", "Bend this line: most of the way is gone late"],
    get cur() { return q.of === proj && rowTl(q.t) && lanePts(q.t, q.id).some((p) => p[0] > q.p0 && p[0] < q.p1) ? last : 1; },
    pick: (i) => { if (!bendSend(q, BENDS[i][1], false)) { listLetGo(); return; } last = i; say(laneName(q.t, q.id) + " OF " + rowName(q.t).toUpperCase() + (i === 1 ? " IS STRAIGHT, " : " BENDS " + BENDS[i][0] + ", ") + bendFrom(q) + "."); } }, { sep: true }];
}
// a point with others less than 7 dots away on both sides has no mark until the pointer is on it, so a bend reads as a curve
const ptHidden = (pts, i, pw) => i > 0 && i + 1 < pts.length && (pts[i][0] - pts[i - 1][0]) * pw < 7 && (pts[i + 1][0] - pts[i][0]) * pw < 7;

// ---- notes recorded onto the timeline (742): Record in the arranger, the chosen track following the arrangement, with nothing where the recording would begin. The
// engine makes the clip and grows it a bar at a time (REC_TL) and says how it stands (S.rtl); this page draws it as sound being recorded is (593), and chooses it when it is done
const recNotes = () => { const q = S && S.rtl; return q && q[0] >= 0 && q[0] < 8 ? { t: q[0] | 0, at: q[1] | 0, len: q[2] | 0, st: q[3] === 1 ? 1 : proj.tlRec && proj.tlRec.ending ? 3 : 2, notes: true } : null; };
const recShown = () => recTl() || recNotes();
function recNotesAt() {                                 // where one would begin: the next bar, round the loop as the playhead goes; the clock standing, the playhead
  const p = (S.state[9] + S.state[12]) * 16, la = S.state[10], ln = S.state[11];
  if (!(S.state[0] > 0)) return Math.round(p);
  const at = Math.ceil(p / 16 - 1e-3) * 16;
  return ln > 0 && p < la + ln && at >= la + ln ? la : at;
}
function recOnto() {                                    // does Record make a clip on the timeline now? Else it does what it does in the session
  if (!S || !model || !arrange || PHONE || (showMaster && strip >= 0) || rowAudio(sel.t) || !follows(sel.t) || (S.state[8] & 2) > 0) return false;
  const at = recNotesAt();
  return !arrParse()[sel.t].some((i) => i.at <= at && i.at + i.len > at);
}
function recNotesTip() {
  const q = recNotes();
  if (q) return q.st === 1 ? "Waiting for the next bar to record. Click to call it off" : "Recording notes onto the timeline of " + trackName(q.t) + ". Click to end it" + (S.state[0] > 0 ? " at the coming bar" : "");
  return recOnto() ? "Record what you play on the keys onto the timeline of " + trackName(sel.t) + ", in a new clip" + (S.state[0] > 0 ? ", from the next bar" : ", from the playhead: it starts playing") + ". R" : "";
}
function recNotesPress() {                              // Record pressed, or R. true: it was this
  const q = recNotes(), w = proj.tlRec;
  if (!q && w && !w.seen) { send("w_rec", 0); proj.tlRec = null; say("NOT RECORDING AFTER ALL."); return true; }      // (pressed again before the engine has said that it began)
  if (q) {
    if (q.st === 1 || !(S.state[0] > 0)) { send("w_rec", 0); say(q.st === 1 ? "NOT RECORDING AFTER ALL." : "THE RECORDING HAS ENDED."); }
    else if (q.st === 3) say("THE RECORDING ENDS AT THE COMING BAR.");
    else { send("w_rec", 2); if (w) w.ending = true; say("THE RECORDING ENDS AT THE COMING BAR. STOP ENDS IT AT ONCE."); }
    return true;
  }
  if (!recOnto()) return false;
  send("w_rectl", sel.t);
  proj.tlRec = { t: sel.t, at: -1, len: 0, seen: false, begun: false, ending: false, since: performance.now() };
  const mine = proj.tlRec;
  whenDone(() => { mine.done = true; }); mine.wait = proj.doneWaits[proj.doneWaits.length - 1];
  say("RECORDING NOTES ONTO THE TIMELINE OF " + trackName(sel.t) + (S.state[0] > 0 ? " FROM THE NEXT BAR" : " FROM THE PLAYHEAD") + ". PRESS RECORD AGAIN TO END AT A BAR" + (S.state[11] > 0 ? ", OR THE LOOP'S END ENDS IT." : "."));
  return true;
}
// Each look at the engine: one that has begun, whoever began it, and its end, whatever ended it
function recNotesWatch() {
  const q = recNotes(), w = proj.tlRec;
  if (q) {
    if (!w || (w.seen && (w.t !== q.t || (w.begun && w.at !== q.at)))) { proj.tlRec = { t: q.t, at: q.at, len: q.len, seen: true, begun: q.st !== 1, ending: false, since: performance.now() }; return; }
    w.t = q.t; w.at = q.at; w.len = q.len; w.seen = true; if (q.st !== 1) w.begun = true;
    return;
  }
  if (!w) return;
  if (!w.seen) { if ((!w.done && !proj.doneWaits.includes(w.wait)) || performance.now() - w.since > 6000) proj.tlRec = null; return; }      // (refused: its words are said by themselves; else not begun yet)
  if (!w.begun) { proj.tlRec = null; return; }          // (it came to nothing while it waited: called off, or 691 says why)
  w.over ||= performance.now();
  const it = arrParse()[w.t].find((i) => i.at === w.at && i.own);
  if ((!it || it.len !== w.len) && performance.now() - w.over < 1500) return;      // (its last bar, or its notes, are still on their way)
  proj.tlRec = null;
  if (!it) return;                                      // (undone already)
  const n = clipOf(model, w.t, it.clip).notes.length;
  if (arrange && sel.t === w.t && !(showMaster && strip >= 0)) { deviceLetGo(); arrShow(w.t, it); ui.tab = 1; keep(); }
  say((n ? "RECORDED " + lenWords(it.len) + ", " + n + (n === 1 ? " NOTE," : " NOTES,") + " ONTO" : "NOTHING WAS PLAYED: " + lenWords(it.len) + " OF SILENCE" + (it.len === 16 ? " IS" : " ARE") + " ON") + " THE TIMELINE OF " + trackName(w.t) + ", AT " + posWords(it.at).toUpperCase() + ". UNDO TAKES IT OUT AGAIN.");
}
