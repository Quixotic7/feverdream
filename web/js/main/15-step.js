// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---------------------------------------------------------------- SEQ > STEP: the step editor
// docs/mockups/28-seq-step-chords.png and 31-seq-step-editor.png. In the rack the device is a bar that chooses what its
// sixteen columns show (the notes, or one of seven values to paint), the steps' numbers, which choose a step, the
// clip's pages, and a card that folds: folded it shows the notes in hand, open the chosen step's values as eight
// pictures. EXPAND takes the clips' place: every row at once, and the same card larger.
const SEQK = ["NOTE", "VEL", "LEN", "NUDGE", "CHANCE", "COND", "RATCH", "FN"];
const SEQKN = ["The notes", "Velocity", "Length", "Nudge", "Chance", "Condition", "Ratchet", "Function"];
const SEQFN = ["NONE", "RESTART", "REVERSE", "FORWARD", "FLIP", "RANDOM", "RND FN", "LEAP", "JUMP", "JUMP PG", "REPEAT"], SEQCD = ["FILL", "PRE", "NEI", "1ST"];
const sqTakes = (f) => f >= 7 && f <= 10;               // the functions that take an amount: LEAP, JUMP, JUMP PG, REPEAT
const CD_FILL = 36;                                     // (core/core.h: none, 1:2 .. 8:8, then FILL, !FILL, PRE, !PRE, NEI, !NEI, 1ST, !1ST)
// a picture for every condition and every function: nine dots square, one ink (SLIDE: thirteen wide)
const SEQG = {
  "FILL": [".........", ".#######.", ".#######.", ".#######.", ".#######.", ".#######.", ".#######.", ".#######.", "........."],
  "PRE": [".........", ".........", "###...###", "###...#.#", "#######.#", "###...#.#", "###...###", ".........", "........."],
  "NEI": ["..#####..", "..#####..", "..#####..", "....#....", "....#....", "..#####..", "..#...#..", "..#####..", "........."],
  "1ST": ["..##.....", ".###.....", "..##.....", "..##.....", "..##.....", "..##.....", ".####.#.#", ".........", "........."],
  "RESTART": ["##.......", "##....#..", "##...##..", "##..###..", "##.######", "##..###..", "##...##..", "##....#..", "##......."],
  "REVERSE": [".........", "....#....", "...##....", "..###....", ".########", "..###....", "...##....", "....#....", "........."],
  "FORWARD": [".........", "....#....", "....##...", "....###..", "########.", "....###..", "....##...", "....#....", "........."],
  "FLIP": [".........", ".....#...", ".######..", ".....#...", ".........", "...#.....", "..######.", "...#.....", "........."],
  "RANDOM": ["###...###", "###...###", "###...###", "...###...", "...###...", "...###...", "###...###", "###...###", "###...###"],
  "RND FN": ["..#####..", ".##...##.", "......##.", ".....##..", "....##...", "....##...", ".........", "....##...", "....##..."],
  "LEAP": ["..####...", ".#....#..", "#......#.", "#.....###", ".......#.", ".........", "##.##.##.", "##.##.##.", "........."],
  "JUMP": [".......##", ".......##", "..#....##", "...#...##", "#####..##", "...#...##", "..#....##", ".......##", ".......##"],
  "JUMP PG": ["....#####", "....#...#", "#...#...#", ".#..#...#", "###.#...#", ".#..#...#", "#...#...#", "....#...#", "....#####"],
  "REPEAT": [".#######.", "........#", "........#", "........#", "..#.....#", ".##.....#", "########.", ".##......", "..#......"],
  "SLIDE": ["........#####", "........#####", ".......#.....", "......#......", ".....#.......", "....#........", "#####........", "#####........", "............."],
  "NOT": ["...###...", "...###...", "...###...", "...###...", "...###...", ".........", "...###...", "...###...", "........."],
  "MUTE": ["#########", "#......##", "#.....#.#", "#....#..#", "#...#...#", "#..#....#", "#.#.....#", "##......#", "#########"] };
const sqLim = (v, a, b) => Math.max(a, Math.min(b, v));
function sqGlyph(x, y, name, c) { const b = SEQG[name]; if (b) for (let j = 0; j < b.length; j++) for (let i = 0; i < b[j].length; i++) if (b[j][i] === "#") rect(x + i, y + j, 1, 1, c); }
function sqBlock(x, y, name, c, on = true, hollow = false, s = 13) {       // a picture on its block: lit, hollow (NOT), or at rest
  const o = (s - 9) >> 1;
  if (hollow) { fillr(x, y, s, s, c); fillr(x + 1, y + 1, s - 2, s - 2, PAPER); sqGlyph(x + o, y + o, name, c); }
  else if (on) { fillr(x, y, s, s, c); sqGlyph(x + o, y + o, name, PAPER); }
  else { fillr(x, y, s, s, OFF); sqGlyph(x + o, y + o, name, INK); }
}
function sqPasses(x, y, w, h, a, b, c) {                 // a condition of passes: b blocks, the one that plays lit
  const bw = Math.max(1, Math.floor((w + 1) / b) - 1), x0 = x + ((w - (b * (bw + 1) - 1)) >> 1);
  for (let i = 0; i < b; i++) rect(x0 + i * (bw + 1), y, bw, h, i === a - 1 ? c : GREY);
}
function sqSlices(x, y, w, h, n, c) {                    // a ratchet: the step cut into its hits
  const sw = Math.max(1, Math.floor((w + 1) / n) - 1), x0 = x + ((w - (n * (sw + 1) - 1)) >> 1);
  for (let i = 0; i < n; i++) rect(x0 + i * (sw + 1), y, sw, h, c);
}
// The same two in a tall column (the owner's): the blocks one over another, the first on top, in the middle of it.
// lit: the one block that plays, or 0 for every one (a ratchet's hits)
function sqStack(x, y, w, h, n, lit, c) {
  const ch = sqLim(Math.floor((h + 1) / n) - 1, 2, 7), y0 = y + ((h - (n * (ch + 1) - 1)) >> 1);
  for (let i = 0; i < n; i++) rect(x, y0 + i * (ch + 1), w, ch, !lit || i === lit - 1 ? c : GREY);
}
function sqChev(x, y, left, c = INK) { for (let i = 0; i < 3; i++) { const cx = x + (left ? 2 - i : i); rect(cx, y + i, 2, 1, c); rect(cx, y + 4 - i, 2, 1, c); } }     // the fold mark: which way the card goes
// One octave as a keyboard, 48 by 20 (the owner's: every key the same square shape, and it is played). Seven white keys
// the whole height, five black keys over their joins: at rest the white are light and the black dark, on is the
// track's colour. key(pc): what a press of that key does (a hit's start and end), and its tip; none, it is a picture
function sqPiano(x, y, mask, c, key = null) {
  const W7 = [0, 2, 4, 5, 7, 9, 11], B5 = [[1, 0], [3, 1], [6, 3], [8, 4], [10, 5]], over = new Set();
  if (key) { W7.forEach((pc, i) => { if (hit(x + i * 7, y, 6, 20, key(pc))) over.add(pc); }); for (const [pc, i] of B5) if (hit(x + i * 7 + 4, y, 6, 12, key(pc))) { over.clear(); over.add(pc); } }     // (the black keys after: they are over the white)
  W7.forEach((pc, i) => rect(x + i * 7, y, 6, 20, mask >> pc & 1 ? c : over.has(pc) ? INK : DIM));
  for (const [pc, i] of B5) { rect(x + i * 7 + 4, y, 6, 13, WELL); rect(x + i * 7 + 5, y, 4, 12, mask >> pc & 1 ? c : over.has(pc) ? GREY : PANEL); }
}
// a condition's number taken apart: a:b, or one of the four pictures (g) and whether it is its NOT
function condOf(v) {
  if (v >= CD_FILL) return { a: 0, b: 0, g: (v - CD_FILL) >> 1 & 3, neg: !!((v - CD_FILL) & 1) };
  let k = 1;
  for (let b = 2; b <= 8; b++) for (let a = 1; a <= b; a++, k++) if (k === v) return { a, b, g: -1, neg: false };
  return { a: 0, b: 0, g: -1, neg: false };
}
const condIx = (a, b) => ((b - 2) * (b + 1) >> 1) + a;
const condName = (v) => { const q = condOf(v); return q.b ? q.a + ":" + q.b : q.g >= 0 ? (q.neg ? "!" : "") + SEQCD[q.g] : "NONE"; };

// The notes in hand (board 1): the last notes played on a track. Keys down together are one chord, as pads are on
// the Move (core/ctl.c, the last notes): a key pressed with no other down starts it again. A kit's is its chosen pad.
const hands = new Map();                                  // track -> { n: [pitch], v: [velocity], down: Set }
function handDown(t, pitch, vel = 100) {
  let h = hands.get(t);
  if (!h) hands.set(t, h = { n: [], v: [], down: new Set() });
  if (!h.down.size) { h.n = []; h.v = []; }
  h.down.add(pitch);
  if (!h.n.includes(pitch) && h.n.length < 8) { h.n.push(pitch); h.v.push(vel); }
  if (lockSet.size && t === sel.t && S && S.seq[t] !== 2 && tr(t).type !== 3) stepKey(t, pitch, vel);
}
function handUp(t, pitch) { const h = hands.get(t); if (h) h.down.delete(pitch); }
function handOf(t) {                                      // [pitch, velocity] each, the lowest first
  const h = hands.get(t);
  if (tr(t).type === 2 || !h || !h.n.includes(lastPitch)) return [[lastPitch, 100]];      // (something else chose the last note: a key of the roll, a pad)
  return h.n.map((p, i) => [p, h.v[i]]).sort((a, b) => a[0] - b[0]);
}
const handHeld = (t) => { const h = hands.get(t); return !!h && h.down.size > 0 && tr(t).type !== 2 && h.n.includes(lastPitch); };
// The window is left with a key of the computer's still down: its release goes to whatever has the keys next and never
// comes here, so the note is let go now (it sounded on until that key was pressed again: docs/M0-AUDIT.md 159)
addEventListener("blur", () => { for (const h of held.values()) send("w_pad", h[0], h[1], 0); held.clear(); for (const h of hands.values()) h.down.clear(); });
const namesOf = (ps) => ps.map((p) => noteOf(p)).join(" ");      // (as drawn; as said: namesSaid)
function chordOf(ps) {                                    // what some notes are called together: a chord's name, or how many they are
  if (ps.length < 2) return ps.length ? noteOf(ps[0]) : "";
  if (ps.some((p) => bkDoes(p))) return ps.length + " NOTES";      // (what is done to a tank is no part of a chord: 762)
  const lo = Math.min(...ps), c = hsName(ps.reduce((m, p) => m | 1 << p % 12, 0), lo % 12, S.state[13] | 0, SCALE_IV[S.state[14] | 0] || SCALE_IV[0], false);
  return c.tmpl >= 0 ? c.name : ps.length + " NOTES";
}
// A step's notes, by step: lowest first. A kit's are its chosen pad's alone, as its steps under the rack are
let seqC = { at: -1, key: "", m: new Map() };
function seqData(t, c, fresh) {
  const kitT = tr(t).type === 2, key = t + ":" + c + ":" + (kitT ? lastPitch : -1);
  if (!fresh && seqC.at === now && seqC.key === key) return seqC.m;
  const m = new Map();
  if (model) for (const n of clipOf(model, t, c).notes || []) { if (kitT && n[2] !== lastPitch) continue; const a = m.get(n[0]); if (a) a.push(n); else m.set(n[0], [n]); }
  for (const a of m.values()) a.sort((p, q) => p[2] - q[2]);
  seqC = { at: now, key, m };
  return m;
}
const trigAt = (s) => { const q = ((SQS >= 0 ? sxView(SQS) : S) || {}).trigs || [], o = s * 6; return o + 5 < q.length ? [q[o], q[o + 1], q[o + 2] || 1, q[o + 3], q[o + 4] - 128, q[o + 5]] : [100, 0, 1, 0, 1, 0]; };     // chance, condition, ratchet, function, amount, flags
function seqG() {
  if (SQS >= 0) {                                       // a strip's (244): its chosen clip, its colour
    const t = sxT(SQS), c = sselOf(SQS), V = sxView(SQS), len = V.steps[0] | V.steps[1] << 8, T = tr(t), play = T.clip === c && S.state[0] > 0 ? T.step : -1, pg = stepPage(len, play);
    return { t, c, col: SCOL[SQS], len, play, p0: pg * 16, D: seqData(t, c) };
  }
  const t = sel.t, c = sel.c, T = tr(t), len = S.steps[0] | S.steps[1] << 8, play = T.clip === c ? T.step : -1, pg = stepPage(len, play);
  return { t, c, col: tcol(t), len, play, p0: pg * 16, D: seqData(t, c) };
}
// One of a step's values set. kind 1 velocity, 2 length (24ths of a step), 3 nudge: every note of the step. 4 chance,
// 5 condition, 6 ratchet, 7 function, 8 its amount, 9 slide, 10 muted: the step's trig
// A ghost step's own velocity, length and offset (0: none): drawn on a step with no note, they play nothing, and a note
// put on the step takes them (core.h, fd_trig; the owner's: a value is drawn straight in, on any step)
const ghostAt = (s) => { const q = ((SQS >= 0 ? sxView(SQS) : S) || {}).ghost || [], o = s * 3; return o + 2 < q.length ? [q[o], q[o + 1], q[o + 2]] : [0, 0, 0]; };
function seqSet(G, kind, s, v) {
  const { t, c, D } = G;
  if (kind <= 3) {
    const f = [0, 0, 1, 3][kind], at = [0, 3, 4, 1][kind], ns = D.get(s) || [];
    for (const n of ns) if (n[at] !== v) send("w_noteedit", t, c, s, n[2], f, v);
    if (!ns.length && ghostAt(s)[kind - 1] !== v) send("w_noteedit", t, c, s, -1, f, v);      // no note there: the step's own
  }
  else if (kind > 8 || trigAt(s)[kind - 4] !== v) send("w_trig", t, c, s, kind - 4, v);
}
// A step's length (the owner's: up to 32 steps): a quarter of a step to four steps by quarters, then whole steps to 32.
// 44 places; a column, a knob and the generator go by the place, so a short note is not lost at the foot of a long scale
const LENS = [...Array(16).keys()].map((i) => (i + 1) * 6).concat([...Array(28).keys()].map((i) => (i + 5) * 24));
const lenIx = (v) => v <= 96 ? Math.max(0, v / 6 - 1) : Math.min(43, 15 + (v - 96) / 24);      // a length's place among them (between two: a part of a place)
const lenWord = (u) => String(+(u / 24).toFixed(2)) + (u === 24 ? " STEP" : " STEPS");
const seqWord = (kind, v) => kind === 1 ? String(v) : kind === 2 ? lenWord(v) : kind === 3 ? (v > 0 ? "+" : "") + Math.round(v * 100 / 24) + "%" + (v > 0 ? " LATE" : v < 0 ? " EARLY" : "") : kind === 4 ? v + "%" : kind === 5 ? condName(v) : kind === 6 ? "X" + v : kind === 7 ? SEQFN[v] || "NONE" : String(v);
const stepsWord = (a) => a.length > 1 ? "STEPS " + a.slice(0, -1).map((s) => s + 1).join(", ") + " AND " + (a[a.length - 1] + 1) : "STEP " + ((a[0] | 0) + 1);
// Step Preview (the owner's): with it on, a step chosen is heard once, as it would play, as a step held on the Move is
// (FC_AUDITION). Off at first: choosing a step is silent. On a kit it is the chosen pad's note of the step
const stepHearFlip = () => { ui.stepHear = !ui.stepHear; keep(); say(ui.stepHear ? "STEP PREVIEW ON: A STEP CHOSEN IS HEARD." : "STEP PREVIEW OFF: A STEP CHOSEN IS NOT HEARD."); };
function seqPick(s, add) {                                // a step chosen: its values are on the card, and a knob turned is locked on it. The same one again lets go
  if (SQS >= 0) {                                       // a strip's (244): a knob of its MIX or effects turned is locked on it
    const on2 = lockPick(s, add);
    say(lockSet.size > 1 ? lockWords() + " CHOSEN: A VALUE TURNED IS LOCKED ON EACH. ESCAPE LETS GO." : !on2 && !lockSet.size ? "STEP " + (s + 1) + " LET GO." : lockWords() + " CHOSEN: A KNOB OF " + SNAME[SQS] + " TURNED IS LOCKED THERE. ESCAPE LETS GO.");
    return;
  }
  const on = lockPick(s, add);
  send("w_lockstep", sel.c, lockStep);
  if (on && ui.stepHear) send("w_audition", sel.t, sel.c, s, tr(sel.t).type === 2 ? lastPitch : 0);
  say(lockSet.size > 1 ? lockWords() + " CHOSEN: A VALUE CHANGED IS CHANGED ON EACH. ESCAPE LETS GO." : !on && !lockSet.size ? "STEP " + (s + 1) + " LET GO."
    : lockWords() + " CHOSEN: ITS VALUES ARE ON ITS CARD, AND A KNOB TURNED IS LOCKED THERE. ESCAPE LETS GO.");
}
function stepFill(t, c, s, hand) {                        // the notes in hand onto an empty step: the last is toggled in, so the step is heard when nothing plays
  hand.slice(0, -1).forEach(([p, v]) => send("w_noteput", t, c, s, p, v, 0));
  const [p, v] = hand[hand.length - 1];
  if (v === 100) send("w_toggle", t, c, s, p); else send("w_noteput", t, c, s, p, v, 0);
}
// A click on a step (board 1): an empty one takes the notes in hand; a full one is cleared, all of it: its notes, its
// values and its locks, as on the Move, and not a switch that keeps them (the owner's, docs/M0-AUDIT.md 171); with keys
// held it becomes exactly those. A kit's step is its chosen pad's note, on or off: off, the pad's own locks go with it
// (the engine's doing, cmd.c FC_NOTE_TOGGLE)
function stepClick(s) {
  if (SQS >= 0) {                                       // a strip's step: on or off, as on the Move (244)
    const on = (seqData(sxT(SQS), sselOf(SQS), true).get(s) || []).length > 0;
    send("w_toggle", sxT(SQS), sselOf(SQS), s, 60);     // (the track's NOTE_TOGGLE on the strip's address, its row's pitch 60: 282)
    say("STEP " + (s + 1) + " OF " + SNAME[SQS] + (on ? " OFF: ITS VALUES AND LOCKS WITH IT. UNDO PUTS THEM BACK." : " ON: ITS LOCKS PLAY FOR ITS LENGTH."));
    return;
  }
  const t = sel.t, c = sel.c, has = seqData(t, c, true).get(s) || [], hand = handOf(t), names = namesSaid(hand.map((q) => q[0]), t).toUpperCase();
  if (tr(t).type === 2) { send("w_toggle", t, c, s, lastPitch); say("STEP " + (s + 1) + (has.length ? " OFF: THE PAD'S NOTE AND ITS LOCKS. UNDO PUTS THEM BACK." : " ON: " + padLabel(lastPitch - 36) + ".")); return; }
  if (handHeld(t)) { if (has.length) send("w_notedel", t, c, s, -1); stepFill(t, c, s, hand); say("STEP " + (s + 1) + " IS NOW " + names + "."); }
  else if (has.length) { send("w_stepclear", t, c, s); say("STEP " + (s + 1) + " OFF: NOTES, VALUES AND LOCKS. UNDO PUTS THEM BACK."); }
  else { stepFill(t, c, s, hand); say("STEP " + (s + 1) + " ON: " + names + "."); }
}
function stepKey(t, pitch, vel) {                         // a step chosen, then a key: its note goes in, or comes out if it is there (the Move: a step held, then a pad)
  if (showMaster && strip >= 0) return;                // a return's or the master's steps chosen: no note goes into any clip (it holds none); the key still plays the track (BETA-18-REVIEW A6, 288)
  const c = sel.c, all = clipOf(model, t, c).notes, steps = [...lockSet].sort((a, b) => a - b);
  let put = 0, out = 0;
  for (const s of steps) {
    if (all.some((n) => n[0] === s && n[2] === pitch)) { send("w_notedel", t, c, s, pitch); out++; }
    else { send("w_noteput", t, c, s, pitch, vel, 0); put++; }
  }
  const nm = tr(t).type === 2 ? padLabel(pitch - 36) : noteSaid(pitch, t).toUpperCase();
  say(nm + (put && out ? " IN OR OUT OF " : put ? " INTO " : " OUT OF ") + stepsWord(steps) + ".");
}
function stepMenu(s, kind = 0) {                          // a step's right-click list. kind: the row it was opened in (a value's row: that value is cleared from here too)
  if (SQS >= 0) {                                       // a strip's (244)
    const G = seqG(), on = (G.D.get(s) || []).length > 0, nm = "STEP " + (s + 1);
    openMenu(mouse.x, mouse.y, nm, [
      ...(SXK.includes(kind) ? [{ label: "CLEAR " + SEQK[kind], tip: SEQKN[kind] + " back to what a new step has", pick: () => { seqClear(G, kind, s); seqClearSay(kind, s); } }] : []),
      { label: on ? "PUT IT OFF  DEL" : "PUT IT ON", tip: on ? "Off: its values and its locks go with it. Undo puts them back" : "On: its locks play for its length", pick: () => stepClick(s) },
      { sep: true },
      { label: "CUT  " + CMDKEY.toUpperCase() + "+X", tip: "The step cut: remembered whole, and cleared", pick: () => copySteps(true, [s]) },     // (as a track's step: the same clipboard, 268)
      { label: "COPY  " + CMDKEY.toUpperCase() + "+C", tip: "The step remembered whole: on or off, its values and its locks", pick: () => copySteps(false, [s]) },
      { label: "PASTE  " + CMDKEY.toUpperCase() + "+V", tip: clipboard && clipboard.kind === "steps" ? "The copied step" + (clipboard.steps.length > 1 ? "s, from this step on" : ", onto this one") + ": its locks onto the same kind of device here" : "Nothing is copied yet", pick: () => pasteSteps(s) },
      { sep: true },
      { label: lockSet.has(s) ? "LET GO" : "CHOOSE FOR LOCKS", tip: "A step chosen: a knob of " + SNAME[SQS].toLowerCase() + " turned is locked on it", pick: () => seqPick(s, lockSet.has(s) && lockSet.size > 1) }]);
    return;
  }
  const t = sel.t, c = sel.c, has = seqData(t, c, true).get(s) || [], hand = handOf(t), kitT = tr(t).type === 2, nm = "STEP " + (s + 1);
  const mine = lockSet.has(s) && lockSet.size > 1 ? seqChosen(stepTop(t, c)) : [s], who = mine.length > 1 ? "The " + mine.length + " chosen steps" : "The step", whoL = mine.length > 1 ? mine.length + " STEPS" : "STEP";     // (one of several chosen: all of them)
  openMenu(mouse.x, mouse.y, nm, [
    ...(kind >= 1 && kind <= 7 ? [{ label: "CLEAR " + SEQK[kind], tip: SEQKN[kind] + " let go on " + who.toLowerCase() + ": the track's own again\n- A double-click on it does the same", pick: () => { send("w_mark", t, c); for (const st of mine) seqClear({ t, c }, kind, st); say(SEQKN[kind].toUpperCase() + " OF " + stepsWords(mine) + " CLEARED: THE TRACK'S OWN AGAIN."); } }, { sep: true }] : []),
    ...(kitT ? [] : [{ label: "TAKE ITS NOTES", tip: has.length ? "Its notes become the notes in hand: a click on another step then puts them there" : "The step is empty: there is nothing to take",
      pick: () => { if (!has.length) return say(nm + " IS EMPTY."); hands.set(t, { n: has.map((n) => n[2]), v: has.map((n) => n[3]), down: new Set() }); noteIs(has[0][2]); say("IN HAND: " + namesSaid(has.map((n) => n[2]), t).toUpperCase() + ". A CLICK ON A STEP PUTS THEM THERE."); } },
    { label: "PUT THE LAST NOTES", tip: "The step becomes the notes in hand: " + namesSaid(hand.map((q) => q[0]), t),
      pick: () => { if (has.length) send("w_notedel", t, c, s, -1); stepFill(t, c, s, hand); say(nm + " IS NOW " + names + "."); } }]),
    { label: "CLEAR NOTES", tip: "Every note comes off the step. Its values and its locks stay", pick: () => { if (!has.length) return say(nm + " HAS NO NOTE."); send("w_notedel", t, c, s, kitT ? lastPitch : -1); say(nm + " OFF. ITS VALUES STAY."); } },
    { label: "CLEAR " + whoL + "  DEL", tip: (kitT ? "The pad's note and its locks off " + who.toLowerCase() + ". The other pads keep theirs\n- No other pad there: the step's values go too" : "Notes, values and locks: all off " + who.toLowerCase()) + "\n- Delete does the same for the chosen steps", pick: () => clearSteps(mine) },
    { sep: true },
    { label: "CUT  " + CMDKEY.toUpperCase() + "+X", tip: who + " cut: remembered" + (kitT ? " for this pad" : " whole") + ", and cleared", pick: () => copySteps(true, mine) },
    { label: "COPY  " + CMDKEY.toUpperCase() + "+C", tip: who + " remembered" + (kitT ? " for this pad: its note, the step's values, its locks" : " whole: notes, values and locks"), pick: () => copySteps(false, mine) },
    { label: "PASTE  " + CMDKEY.toUpperCase() + "+V", tip: clipboard && clipboard.kind === "steps" ? (clipboard.steps.length > 1 ? "The " + clipboard.steps.length + " copied steps, from this step on" : "The copied step, onto this one") + (kitT ? ", onto this pad" : ", over what is there") : "No step is copied yet", pick: () => pasteSteps(s) },
    { sep: true },
    { label: lockSet.has(s) ? "LET GO" : "CHOOSE FOR LOCKS", tip: "A step chosen shows its values on the card, and a knob turned is locked on it", pick: () => seqPick(s, lockSet.has(s) && lockSet.size > 1) }]);
}
// One row of the sixteen steps, showing one of their values. The notes: a click fills or clears. A value that is a
// bar: a drag in a column sets it, across paints. Condition, ratchet and function: a drag up or down, a click sets or clears
let seqPaint = { kind: -1, set: new Set(), last: null };
// A step's value let go (the owner's, docs/M0-AUDIT.md 164): a double-click on it in its row, or a bar dragged out
// below its row. It is the track's own again, as a step never set has it; a step with no note loses its own of it.
// seqTap: the last press in a row, so two clicks are a double-click only on one step
const SEQUN = [-1, 7, 8, 9, 0, 1, 2, 3, 4];             // a row's value as STEP_UNSET names it (8: a function's amount)
let seqTap = { k: -1, s: -1, at: 0, same: false };
const seqTapAt = (kind, s) => { const n = performance.now(); seqTap = { k: kind, s, at: n, same: seqTap.k === kind && seqTap.s === s && n - seqTap.at < 400 }; };
function seqClear(G, kind, s) { send("w_stepunset", G.t, G.c, s, SEQUN[kind], tr(G.t).type === 2 ? lastPitch : -1); }
const seqClearSay = (kind, s) => say(SEQKN[kind].toUpperCase() + " OF STEP " + (s + 1) + " CLEARED: THE TRACK'S OWN AGAIN.");
// A step's notes moved up or down by a drag on it in the NOTE row (the owner's): a semitone a notch, or with Scale Lock
// on a place of the track's scale a notch, so C E G goes to D F A in C major. A note out of the scale is taken as the
// scale's note under it. seqXp: the drag in hand, for what is said at its end
let seqXp = null;
// What a drag is changing, shown large while the hand is on it (the owner's): the step, what of it, and its value now.
// In the rack it is in the notes' box at the right of the steps; in the large view on the card's title. Gone at release
let seqLive = null;
function seqLiveNone() { seqLive = null; }
const seqLiveSet = (s, label, val) => { seqLive = { s, label, val: String(val) }; };
const seqShort = (kind, v) => kind === 2 ? String(+(v / 24).toFixed(2)) : kind === 3 ? (v > 0 ? "+" : "") + Math.round(v * 100 / 24) + "%" : kind === 8 ? String(v) : seqWord(kind, v);
const seqScaleOf = (t) => { const T = model.tracks[t], src = T.ssrc | 0; return { root: src === 2 ? T.sroot | 0 : S.state[13] | 0, sc: src === 2 ? T.sscale | 0 : S.state[14] | 0, chrom: src === 1 }; };
const seqScaleFlip = () => { ui.seqScale = !ui.seqScale; keep(); const k = seqScaleOf(sel.t); say(ui.seqScale ? "SCALE LOCK ON: A STEP DRAGGED UP OR DOWN MOVES THROUGH " + (k.chrom ? "EVERY NOTE: THIS TRACK IS CHROMATIC" : NOTEN[k.root] + " " + (SCALEN[k.sc] || "")) + "." : "SCALE LOCK OFF: A STEP DRAGGED UP OR DOWN MOVES BY SEMITONES."); };
function seqMoved(t, p, n, lock = ui.seqScale) {          // pitch p moved n places
  const k = seqScaleOf(t);
  if (!n || !lock || k.chrom) return p + n;
  const iv = SCALE_IV[k.sc] || SCALE_IV[0], L = iv.length, rel = p - k.root, oct = Math.floor(rel / 12), pc = rel - oct * 12;
  let i = 0; while (i + 1 < L && iv[i + 1] <= pc) i++;
  const d = oct * L + i + n, o2 = Math.floor(d / L);
  return k.root + o2 * 12 + iv[d - o2 * L];
}
function seqXpose(G, s, k, n) {                           // the drag's notes, k.ps as they were, to n places from there
  const to = k.ps.map((p) => seqMoved(G.t, p, n));
  if (to.some((p) => p < 0 || p > 127)) return;
  const order = k.ps.map((_, i) => i).sort((a, b) => n > k.n ? k.cur[b] - k.cur[a] : k.cur[a] - k.cur[b]);      // going up, the highest first: none lands on one yet to move
  for (const i of order) {
    if (to[i] === k.cur[i] || k.cur.includes(to[i])) continue;
    send("w_noteedit", G.t, G.c, s, k.cur[i], 2, to[i]); k.cur[i] = to[i];
  }
  k.n = n; seqXp = { s, n, ps: k.cur.slice() };
  if (!lockSet.has(s)) { lockPick(s, false); send("w_lockstep", sel.c, lockStep); }      // the step being moved is the chosen one: its box says which
  seqLiveSet(s, ui.seqScale && !seqScaleOf(G.t).chrom ? "IN SCALE" : "SEMITONES", (n > 0 ? "+" : "") + n);
}
// The dice (the owner's): a click rolls the row shown over the page of steps shown, a hold rolls every row of it, and
// the dice tumble while they are held. Only steps with notes are rolled: an empty step stays empty. The notes move
// through the track's scale around where the page's notes are, a chord keeping its shape; a kit's notes are its pads
// and stay. One press is one step of undo (js/cmds.js, gesture)
const seqDice = { until: 0, all: -1e9, kind: -1, fn: false, charge: null };     // until: they tumble till then. all: when every row was last rolled. kind: the row a click rolled. fn: that roll took FN too
const seqRolling = () => performance.now() < seqDice.until;
// The dice held (the owner's, docs/M0-AUDIT.md 163): the roll of every row is not at once. It builds from the hold
// window's end to a second and a half after the press, seen all the way; let go before, and nothing is rolled.
// charge: { t0: the press, fn: FN is rolled too, d: the press itself }. FN is rolled with the rest only when it is the
// row shown (the large view: when the dice held is FN's own); a roll of the row shown may write any function
const DICE_MS = 1500;
const seqCharge = () => { const q = seqDice.charge; return q && drag === q.d ? sqLim((performance.now() - q.t0 - 300) / (DICE_MS - 300), 0, 1) : -1; };     // how full, 0 to 1; -1: not held
function seqRollAll(G, fn) {
  const n = performance.now();
  seqDice.charge = null; seqDice.all = n; seqDice.until = n + 700; seqDice.fn = !!fn;
  seqRoll(G, fn ? [0, 1, 2, 3, 4, 5, 6, 7] : [0, 1, 2, 3, 4, 5, 6]);
}
function seqChargeTick() {                                // (by a timer: the roll comes on time though no frame is drawn just then)
  const q = seqDice.charge;
  if (!q) return;
  if (drag !== q.d) { seqDice.charge = null; return; }
  if (performance.now() - q.t0 < DICE_MS) return void setTimeout(seqChargeTick, 20);
  seqRollAll(seqG(), q.fn);
}
// What the held dice show on the steps: while the roll builds, the steps that will be rolled fill from the foot,
// restless, in the track's colour; as it rolls they flash (below)
function seqDiceFx(rx, y0, cw, H, G) {
  const now = performance.now(), ch = seqCharge(), fl = now - seqDice.all, w = cw - 2;
  if (ch >= 0) {
    const tick = Math.floor(now / 60);
    for (let k = 0; k < 16; k++) {
      const st = G.p0 + k; if (st >= G.len || !(G.D.get(st) || []).length) continue;
      const hh = Math.max(1, Math.round(H * ch * (0.6 + 0.4 * genRnd(tick, k))));
      dith(rx + k * cw, y0 + H - hh, w, hh, ch < 0.4 ? "d25" : ch < 0.8 ? "d50" : "d75", G.col); rect(rx + k * cw, y0 + H - hh, w, 1, INK);
    }
  } else if (fl < 130) {
    // The roll (the owner's: "flashy, quick, powerful"; a band crossing the steps was weak, and bars that trailed off
    // after the flash were not wanted: "gone in an instant"). Two strokes and no more: the whole block of steps solid
    // white, the track's colour, white again, a ring going out from it; then nothing. An eighth of a second
    const n = Math.min(16, G.len - G.p0), W = n * cw - 2, g = 1 + Math.floor(fl / 16);
    if (n < 1) return;
    box(rx - g, y0 - g, W + 2 * g, H + 2 * g, INK); box(rx - g + 1, y0 - g + 1, W + 2 * g - 2, H + 2 * g - 2, INK);
    rect(rx, y0, W, H, fl >= 50 && fl < 90 ? G.col : INK);
  }
}
function seqRoll(G, kinds) {
  if (G.t < 0) kinds = kinds.filter((k) => k === 2 || k === 3 || k === 4 || k === 5 || k === 7);     // a strip's step: LEN, NUDGE, CHANCE, COND, FN only; no note, velocity or ratchet to roll (266)
  if (!kinds.length) return say((G.t < -2 ? "THE MASTER'S" : "A RETURN'S") + " STEPS PLAY NO NOTES: THAT ROW IS NOT THEIRS TO ROLL.");
  const { t, c, p0, len, D } = G, kit = tr(t).type === 2, R = (a, b) => a + Math.floor(Math.random() * (b - a + 1)), steps = [];
  for (let s = p0; s < Math.min(len, p0 + 16); s++) if ((D.get(s) || []).length) steps.push(s);
  if (!steps.length) return say("NOTHING TO ROLL: THIS PAGE HAS NO STEP WITH A NOTE.");
  const lows = steps.map((s) => Math.min(...D.get(s).map((n) => n[2]))), mean = Math.round(lows.reduce((a, b) => a + b, 0) / lows.length);
  const order = kinds.slice().sort((a, b) => (a === 0) - (b === 0));      // (the notes last: the other rows name a note by its pitch as it was)
  for (const [i, s] of steps.entries()) for (const kind of order) {
    if (kind === 0) {
      if (kit) continue;
      const want = seqMoved(t, mean, R(-4, 4), true), ps = D.get(s).map((n) => n[2]), cur = ps.slice();
      let n = 0, far = 1e9; for (let k = -40; k <= 40; k++) { const d = Math.abs(seqMoved(t, lows[i], k, true) - want); if (d < far) { far = d; n = k; } }
      const to = ps.map((p) => seqMoved(t, p, n, true));
      if (!n || to.some((p) => p < 0 || p > 127)) continue;
      for (const j of ps.map((_, j) => j).sort((a, b) => n > 0 ? ps[b] - ps[a] : ps[a] - ps[b])) if (to[j] !== cur[j] && !cur.includes(to[j])) { send("w_noteedit", t, c, s, cur[j], 2, to[j]); cur[j] = to[j]; }
    } else if (kind === 7) { const f = Math.random() < 0.75 ? 0 : R(1, 10); seqSet(G, 7, s, f); if (sqTakes(f)) seqSet(G, 8, s, R(1, 4)); }
    else seqSet(G, kind, s, kind === 1 ? R(45, 127) : kind === 2 ? 6 * R(1, 8) : kind === 3 ? (Math.random() < 0.5 ? 0 : R(-8, 8)) : kind === 4 ? R(25, 100) : kind === 5 ? (Math.random() < 0.5 ? 0 : R(1, 9)) : Math.random() < 0.6 ? 1 : R(2, 4));
  }
  const what = kinds.length > 1 ? (kinds.includes(7) ? "EVERY ROW" : "EVERY ROW BUT FN") : kinds[0] === 0 && kit ? "" : SEQKN[kinds[0]].toUpperCase();
  say(!what ? "A KIT'S NOTES ARE ITS PADS: THE DICE LEAVE THEM. THE OTHER ROWS ROLL." : "ROLLED: " + what + " OF " + steps.length + (steps.length > 1 ? " STEPS" : " STEP") + ", " + (p0 + 1) + " TO " + Math.min(len, p0 + 16) + ". UNDO PUTS THEM BACK.");
}
function seqDiceBtn(bx, ty, c, G, kind, own = false) {     // the dice: ten points square, an icon alone. own: one of a row each (the large view): only its row's tumble
  const now = performance.now(), ch = seqCharge(), mine = ch >= 0 && (!own || kind !== 7 || seqDice.charge.fn);     // (held: every dice whose row will be rolled fills)
  const every = seqRolling() && now - seqDice.all < 700 && (!own || kind !== 7 || seqDice.fn);
  const roll = seqRolling() && (!own ? now - seqDice.all >= 700 || every : seqDice.kind === kind && now - seqDice.all >= 700 || every);
  const face = mine ? 1 + (Math.floor(now / (150 - 100 * ch)) * 5 + 2) % 6 : roll ? 1 + (Math.floor(now / 70) * 5 + 2) % 6 : 5;
  const ov = hit(bx - 1, ty, 12, 10, { tip: "The dice: " + SEQKN[kind].toLowerCase() + " of this page's steps, rolled\n- Click: rolls " + (own ? "this row" : "the row shown") + "\n- Hold till it is full: every row" + (kind === 7 ? ", FN too" : " but FN") + "\n- FN rolls only from " + (own ? "its own dice" : "here when it is shown") + "\n- Only steps with notes. Undo puts them back",
    click: () => { seqDice.until = performance.now() + 350; seqDice.kind = kind; seqDice.all = -1e9; seqRoll(G, [kind]); },
    hold: () => { const d = drag; if (!d) return; seqDice.charge = { t0: d.t0, fn: kind === 7, d }; setTimeout(seqChargeTick, Math.max(0, DICE_MS - (performance.now() - d.t0)) + 5);
      say("KEEP HOLDING: " + (kind === 7 ? "EVERY ROW" : "EVERY ROW BUT FN") + " ROLLS WHEN THE DICE IS FULL."); },
    end: () => { if (seqDice.charge) { seqDice.charge = null; say("LET GO EARLY: NOTHING ROLLED. HOLD THE DICE UNTIL IT IS FULL."); } } });
  const P1 = [[4, 4]], P2 = [[1, 1], [7, 7]], P4 = [[1, 1], [7, 1], [1, 7], [7, 7]], pips = [P1, P2, [...P2, ...P1], P4, [...P4, ...P1], [...P4, [1, 4], [7, 4]]][face - 1];
  if (mine) {                                             // held: it fills from the foot as the roll builds, tumbling faster
    const fh = Math.round(10 * ch);
    rect(bx, ty + 10 - fh, 10, fh, c); box(bx, ty, 10, 10, INK);
    for (const [px, py] of pips) rect(bx + px, ty + py, 2, 2, py >= 10 - fh ? PAPER : INK);
    return;
  }
  if (every) c = INK;                                     // (every row: the dice are white, and stop by themselves)
  const pc = roll ? PAPER : ov ? INK : DIM;
  if (roll) fillr(bx, ty, 10, 10, c); else if (ov) fillr(bx, ty, 10, 10, GREY); else box(bx, ty, 10, 10, DIM);
  for (const [px, py] of pips) rect(bx + px, ty + py, 2, 2, pc);
}
function seqRow(x, y, kind, cw, H, G) {
  const { t, c, col, p0, len, play, D } = G, w = cw - 2, ox = OX, base = y + H - 2, span = Math.max(1, H - 4), mid = y + (H >> 1), half = Math.max(1, (H >> 1) - 3), kitT = tr(t).type === 2;
  const kAt = (px) => sqLim(Math.floor((px - ox - x) / cw), 0, 15);
  const inRow = !drag && mouse.y >= y && mouse.y < y + H && mouse.x - ox >= x && mouse.x - ox < x + 16 * cw, hs = inRow ? p0 + kAt(mouse.x) : -1;
  const hOf = (p) => sqLim(Math.round((p - 24) / 72 * span), 4, span);
  // FN: two buttons a step (the owner's): the function, and its amount where it takes one. In a tall column the amount
  // is under the function; in a short row beside it, where there is room (else it is on the step's card alone)
  const fnTall = H >= 40, fnBs = fnTall ? 13 : Math.min(13, H - 2), fnTwo = fnTall || w >= fnBs + 13;
  const fnAt = (sx) => fnTall ? { fx: sx + ((w - fnBs) >> 1), fy: y + ((H - 28) >> 1), ax: sx + 1, ay: y + ((H - 28) >> 1) + 15, aw: w - 2 }
    : { fx: sx + ((w - (fnTwo ? fnBs + 1 + 12 : fnBs)) >> 1), fy: y + ((H - fnBs) >> 1), ax: sx + ((w - (fnBs + 1 + 12)) >> 1) + fnBs + 1, ay: y + ((H - fnBs) >> 1), aw: 12 + ((w - (fnBs + 13)) & 1) };
  const fnPart = (p, s) => { const g = fnAt(x + (s - p0) * cw); return fnTwo && sqTakes(trigAt(s)[3]) && (fnTall ? p.y >= g.ay - 1 : p.x - ox >= g.ax - 1) ? 8 : 7; };     // which of the two the pointer is on
  for (let k = 0; k < 16; k++) {
    const s = p0 + k, sx = x + k * cw;
    if (s >= len) { dith(sx, y, w, H, "d12", GREY); continue; }
    const ns = D.get(s) || [], on = ns.length > 0, lit = s === play, ink = lit ? INK : col, q = trigAt(s), gh = on ? [0, 0, 0] : ghostAt(s), gc = fade(col, 0.45);     // (gc: a ghost step's value, with no note)
    fillr(sx, y, w, H, lit ? GREY : G.big || G.flat || k % 4 ? WELL : fade(GREY, 0.5));        // (big: every step one colour; the marks are over the columns, seqTopMarks)
    if (kind === 0) {
      if (on && kitT) { const h = Math.max(4, Math.round(ns[0][3] / 127 * span)); rect(sx + 2, base - h, w - 4, h, ink); }
      else if (on) { rect(sx + 2, base - hOf(ns[0][2]), w - 4, hOf(ns[0][2]), ink); for (const n of ns.slice(1)) rect(sx + 2, base - hOf(n[2]) - 1, w - 4, 2, ink); }     // its lowest note is the bar; each note above it a block at its own pitch
      hit(sx, y, cw, H, { tip: "Step " + (s + 1) + ": " + (on ? (kitT ? padLabel(lastPitch - 36) : namesSaid(ns.map((n) => n[2]))) : "empty") + "\n- Click: " + (on ? (kitT ? "clear it, the pad's locks too" : "clear it, its values and locks too") : "the notes in hand go in") + (kitT ? "" : ". Keys held: those")
        + "\n- Hold: choose it. A key then adds or takes out its note" + (on && !kitT ? "\n- Drag up or down: moves its notes, " + (ui.seqScale ? "a place of the scale a notch (Scale Lock)" : "a semitone a notch") : "") + "\n- Right-click: menu",
        click: () => { if (mods.shift || mods.cmd) seqPick(s, true); else stepClick(s); }, hold: () => seqPick(s, false), sweep: () => seqPick(s, true), menu: () => stepMenu(s),
        ...(on && !kitT ? { start: () => ({ ps: ns.map((n) => n[2]), cur: ns.map((n) => n[2]), n: 0 }),
          drag: (d, k) => { if (drag && drag.held) return; const n = Math.round(-d.dy / 4); if (n !== k.n) seqXpose(G, s, k, n); },
          end: () => { const p = seqXp; seqXp = null; if (p && p.n) say("STEP " + (p.s + 1) + " MOVED " + (p.n > 0 ? "UP " : "DOWN ") + Math.abs(p.n) + (ui.seqScale && !seqScaleOf(t).chrom ? " IN THE SCALE: " : Math.abs(p.n) > 1 ? " SEMITONES: " : " SEMITONE: ") + namesSaid(p.ps.slice().sort((a, b) => a - b)).toUpperCase() + "."); } } : {}) });
    } else if (kind === 1) { if (on || gh[0]) { const h = Math.max(1, Math.round((on ? ns[0][3] : gh[0]) / 127 * span)); rect(sx + 2, base - h, w - 4, h, on ? ink : gc); } }
    else if (kind === 2) { if (on || gh[1]) { const h = Math.max(2, Math.round((lenIx(on ? ns[0][4] : gh[1]) + 1) / 44 * span)); rect(sx + 2, base - h, w - 4, h, on ? ink : gc); } }
    else if (kind === 3) {
      rect(sx, mid, w, 1, GREY);
      if (on || gh[2]) { const v = on ? ns[0][1] : gh[2], h = Math.round(Math.abs(v) / 23 * half), ic = on ? ink : gc; if (v > 0) rect(sx + 2, mid - h, w - 4, h + 1, ic); else if (v < 0) rect(sx + 2, mid, w - 4, h + 1, ic); else rect(sx + 2, mid - 1, w - 4, 3, ic); }
    } else if (kind === 4) { if (on || q[0] !== 100) { const h = Math.max(1, Math.round(q[0] / 100 * span)), ic = on ? ink : gc; dith(sx + 2, base - h, w - 4, h, "d50", ic); rect(sx + 2, base - h, w - 4, 1, ic); } }
    else {
      const v = kind === 5 ? q[1] : kind === 6 ? (q[2] > 1 ? q[2] : 0) : q[3], bs = Math.min(13, H - 2), by = y + ((H - bs) >> 1), bx = sx + ((w - bs) >> 1);
      const tall = H >= 40;                               // a tall column: the blocks stand one over another
      if (v && kind === 6) { if (tall) sqStack(sx + 3, y + 4, w - 6, H - 8, v, 0, ink); else sqSlices(sx + 1, by + 1, w - 2, bs - 2, v, ink); }
      else if (v && kind === 5) { const cd = condOf(v); if (cd.b) { if (tall) sqStack(sx + 3, y + 4, w - 6, H - 8, cd.b, cd.a, ink); else sqPasses(sx + 1, by + 1, w - 2, bs - 2, cd.a, cd.b, ink); } else sqBlock(bx, by, SEQCD[cd.g], ink, true, cd.neg, bs); }
      else if (v && fnTwo) {
        const g = fnAt(sx), a = q[4], lab = String(Math.abs(a)), lw = tw(lab) + (a < 0 ? 4 : 0);
        sqBlock(g.fx, g.fy, SEQFN[v], ink, true, false, fnBs);
        if (sqTakes(v)) { const lx = g.ax + ((g.aw - lw) >> 1), over = s === hs && fnPart(mouse, s) === 8;
          fillr(g.ax, g.ay, g.aw, fnBs, over ? ink : OFF);
          if (a < 0) rect(lx, g.ay + (fnBs >> 1), 3, 1, over ? PAPER : ink);
          text(lx + (a < 0 ? 4 : 0), g.ay + ((fnBs - 7) >> 1), lab, over ? PAPER : ink); }
      }
      else if (v) sqBlock(bx, by, SEQFN[v], ink, true, false, bs);
      else if (on) rect(sx + (w >> 1) - 1, y + (H >> 1), 2, 2, GREY);
    }
    if ((kind === 1 || kind === 2 || kind === 4) && !on && !(kind === 4 ? q[0] !== 100 : gh[kind - 1])) rect(sx + (w >> 1), y + H - 3, 1, 1, GREY);
    if (lockSet.has(s) && !G.big) { box(sx, y, w, H, INK); if (H > 15) box(sx + 1, y + 1, w - 2, H - 2, INK); }
    else if (s === hs && kind === 0) box(sx, y, w, H, INK);
  }
  const live = hs >= 0 && hs < len, hn = live ? D.get(hs) || [] : [], hq = live ? trigAt(hs) : null;
  if (kind >= 1 && kind <= 4) {                           // bars: painted with the pointer
    const hg = live ? ghostAt(hs) : [0, 0, 0], hv = kind === 4 ? (live ? hq[0] : 0) : hn.length ? hn[0][[0, 3, 4, 1][kind]] : hg[kind - 1];
    const cur = !live ? "" : hn.length ? seqWord(kind, hv).toLowerCase() : (kind === 4 ? hv !== 100 : hv) ? seqWord(kind, hv).toLowerCase() + (SQS >= 0 ? ", a ghost step: no lock there" : ", a ghost step: no note there") : SQS >= 0 ? "No lock there: draw, and the step keeps it" : "no note there: draw, and the step keeps it";     // (a return's step: the design session's words, 283)
    const paint = () => {
      const s = p0 + kAt(mouse.x), f = sqLim((base - mouse.y) / span, 0, 1);
      if (s >= len) return 0;                              // (no note there: the value is the step's own, a ghost step)
      const nv = sqLim(Math.round((mid - mouse.y) / half * 23), -23, 23);
      const v = kind === 1 ? Math.max(1, Math.round(f * 127)) : kind === 2 ? LENS[sqLim(Math.round(f * 44) - 1, 0, 43)] : kind === 3 ? (Math.abs(nv) < 2 ? 0 : nv) : Math.max(1, Math.round(f * 100));
      if (seqPaint.kind !== kind) seqPaint = { kind, set: new Set(), last: null, clr: new Set() };
      seqPaint.set.add(s);
      if (mouse.y >= y + H + 4) {                          // dragged out below the row: the value is let go
        if (!seqPaint.clr.has(s)) { seqPaint.clr.add(s); seqClear(G, kind, s); }
        seqPaint.last = [s, null]; seqLiveSet(s, SEQK[kind], "CLEAR");
        return 0;
      }
      seqPaint.clr.delete(s); seqPaint.last = [s, v];
      seqSet(G, kind, s, v); seqLiveSet(s, SEQK[kind], seqShort(kind, v));
      return 0;
    };
    hit(x, y, 16 * cw, H, { tip: SEQKN[kind] + (live ? " of step " + (hs + 1) + ": " + cur : "") + "\n- Drag in a column: sets it\n- Drag across: paints\n- Double-click, or a drag out below: clears it\n- Right-click: the step's list\n- " + (SQS >= 0 ? "No lock there" : "No note there") + ": the step keeps it" + (kind === 3 ? "\n- Up: late. Down: early" : kind === 2 ? "\n- A quarter of a step to 32 steps\n- By quarters to four, then whole steps" : ""),
      start: () => { seqTapAt(kind, p0 + kAt(mouse.x)); return paint(); }, drag: paint, menu: () => { const s = p0 + kAt(mouse.x); if (s < len) stepMenu(s, kind); },
      dbl: (p) => { const s = p0 + kAt(p.x); if (s >= len || !seqTap.same) return; seqPaint = { kind: -1, set: new Set(), last: null }; seqClear(G, kind, s); seqClearSay(kind, s); },
      end: () => { const p = seqPaint; seqPaint = { kind: -1, set: new Set(), last: null }; if (p.last && p.kind === kind) say(SEQKN[kind].toUpperCase() + " OF " + (p.set.size > 1 ? p.set.size + " STEPS PAINTED. THE LAST, STEP " + (p.last[0] + 1) + ": " : "STEP " + (p.last[0] + 1) + ": ") + (p.last[1] === null ? "CLEARED, THE TRACK'S OWN AGAIN" : seqWord(kind, p.last[1])) + "."); } });
  } else if (kind >= 5) {                                 // pictures: a step's own value, dragged up and down
    const rest = kind === 6 ? 1 : 0, max = kind === 5 ? 43 : kind === 6 ? 8 : 10, per = kind === 5 ? 3 : 5;
    const amtOn = kind === 7 && live && fnPart(mouse, hs) === 8;      // the pointer is on a function's amount
    const picClick = (p) => { const s = p0 + kAt(p.x); if (s >= len) return; const q = trigAt(s);
      if (kind === 7 && fnPart(p, s) === 8) { const a = Math.min(32, q[4] + 1); seqSet(G, 8, s, a); return say(SEQFN[q[3]] + " OF STEP " + (s + 1) + ": " + a + "."); }
      const v = q[kind - 4] === rest ? rest + 1 : rest; seqSet(G, kind, s, v); say(SEQKN[kind].toUpperCase() + " OF STEP " + (s + 1) + ": " + seqWord(kind, v) + "."); };
    hit(x, y, 16 * cw, H, { tip: amtOn ? "Amount of " + SEQFN[hq[3]] + " on step " + (hs + 1) + ": " + hq[4] + "\n- Drag up or right: more. Down or left: less\n- Click: one more\n- Double-click: 1"
        : SEQKN[kind] + (live ? " of step " + (hs + 1) + ": " + seqWord(kind, hq[kind - 4]).toLowerCase() : "") + "\n- Drag up or right: the next. Down or left: the one before\n- Click: sets or clears it\n- Double-click: clears it, the track's own again" + (kind === 7 && fnTwo ? "\n- Its amount: the button " + (fnTall ? "under" : "beside") + " it" : "") + "\n- Its pictures: on the step's card",
      start: (p) => { const s = p0 + kAt(p.x), part = kind === 7 && s < len ? fnPart(p, s) : kind; seqTapAt(part, s); return { s, part, v: trigAt(s)[part - 4], to: -1 }; },
      drag: (d, k) => { if (k.s >= len) return; const v = k.part === 8 ? sqLim(k.v + Math.round(upOf(d) / 6), -32, 32) : sqLim(k.v + Math.round(upOf(d) / per), rest, max);
        if (v !== k.to) { k.to = v; seqSet(G, k.part, k.s, v); seqPaint = { kind: -2, set: new Set(), last: [k.s, v, k.part] }; seqLiveSet(k.s, k.part === 8 ? SEQFN[trigAt(k.s)[3]] : SEQK[kind], seqShort(k.part, v)); } },
      click: (p) => picClick(p), menu: () => { const s = p0 + kAt(mouse.x); if (s < len) stepMenu(s, kind); },
      dbl: (p) => { const s = p0 + kAt(p.x); if (s >= len) return; if (!seqTap.same) return picClick(p);      // (two clicks on two steps: each its own click)
        if (kind === 7 && fnPart(p, s) === 8) { seqSet(G, 8, s, 1); say(SEQFN[trigAt(s)[3]] + " OF STEP " + (s + 1) + ": 1."); }
        else { seqClear(G, kind, s); seqClearSay(kind, s); } },
      end: () => { const p = seqPaint; if (p.kind === -2) { seqPaint = { kind: -1, set: new Set(), last: null }; say(p.last[2] === 8 ? SEQFN[trigAt(p.last[0])[3]] + " OF STEP " + (p.last[0] + 1) + ": " + p.last[1] + "." : SEQKN[kind].toUpperCase() + " OF STEP " + (p.last[0] + 1) + ": " + seqWord(kind, p.last[1]) + "."); } } });
  }
  if (!G.nums) return;
  const ny = y + H + 3;                                   // the steps' numbers: a click chooses one, a drag across them several
  for (let k = 0; k < 16; k++) {
    const s = p0 + k, sx = x + k * cw, me = lockSet.has(s);
    if (s >= len) continue;
    const lab = tw(String(s + 1)) <= w ? String(s + 1) : String((s + 1) % 100).padStart(2, "0");      // (past 99 only its last two figures fit: the page under it says which hundred)
    if (me) fillr(sx, ny, w, 11, INK);
    text(sx + ((w - tw(lab)) >> 1), ny + 2, lab, me ? PAPER : s === play ? col : k % 4 === 0 ? INK : DIM);
  }
  const Qc = clipOf(model, t, c), lpos = clipStart(Qc), lend = Math.min(len, lpos + Math.max(1, Qc.len | 0)), endHere = lend > p0 && lend <= p0 + 16;      // the loop's last page is shown: the clip's last, or the one looped alone
  hit(x, ny, 16 * cw, 11, { tip: "The steps' numbers" + (lockSet.size ? ": " + lockWords().toLowerCase() + " chosen" : "") + "\n- Click one: choose that step, or let it go\n- Drag across: choose several\n- Shift or " + (MAC ? "Cmd" : "Ctrl") + " and a click: one more\n- Chosen: " + CMDKEY + "+C copies, +X cuts, +V pastes, Delete clears\n- Right-click: the step's list",
    start: (p) => { const s = p0 + kAt(p.x); if (s < len) seqPick(s, mods.shift || mods.cmd); return s; }, menu: () => { const s = p0 + kAt(mouse.x); if (s < len) stepMenu(s); },
    drag: (d, s0) => { const s = p0 + kAt(mouse.x); if (s < len && !lockSet.has(s)) { if (!lockSet.has(s0) && s0 < len) lockPick(s0, true); seqPick(s, true); } } });
  if (endHere) {                                         // the loop's last page's length in steps (the owner's): the end is dragged
    const ex = x + (lend - p0) * cw - 2;
    const oe = hit(ex - 3, ny - 1, 8, 13, { cursor: "ew-resize", tip: (lend === len ? "The clip's last step: " : "The loop's last step: ") + lend + ". This page plays " + (lend - p0) + " of 16\n- Drag: the page is that many steps long\n- Kept: whichever page the loop ends on is that long",
      start: () => ({ n: lend - p0 }),
      drag: (d, k) => { const n = sqLim(Math.round((mouse.x - ox - x) / cw), 1, 16); if (n !== k.n) { k.n = n; send("w_clipspan", t, c, -1, p0 + n - lpos, -1); seqEndSaid = p0 + n; } },
      end: () => { const e = seqEndSaid; seqEndSaid = 0; if (e) say(clipName(t, c).toUpperCase() + (lpos + (clipOf(model, t, c).len | 0) >= (S.steps[0] | S.steps[1] << 8) ? " ENDS AT STEP " + e + ": ITS LAST PAGE HAS " : " LOOPS TO STEP " + e + ": THE LOOP'S LAST PAGE PLAYS ") + (e - p0) + (e - p0 > 1 ? " STEPS." : " STEP.")); } });
    rect(ex, ny - 1, 2, 13, oe ? col : INK); rect(ex - 1, ny + 10, 4, 2, oe ? col : INK);
  }
}
// The clip's pages, sixteen steps each: a small picture of each, sixteen at most. The one shown is the track's colour,
// the one playing has a white line under it, and the white mark after the last is the clip's end, which is dragged
// The clip's pages, under the steps. As the Move's Loop button has them (the owner's): a click shows a page, a double-click
// loops that page alone (again: the whole clip), a drag across pages loops just those. A page outside the loop is
// drawn hollow: it is kept and can be written, and is not played
let seqLoopSaid = null, seqEndSaid = 0;
function seqPages(x, y, cw, G) {
  const { t, c, col, len, play, D, p0 } = G, Q = clipOf(model, t, c), pages = Math.max(1, Math.ceil(len / 16)), shown = p0 >> 4, playing = play >= 0 ? play >> 4 : -1, ox = OX, w = cw - 2;
  const l0 = Math.min(pages - 1, Q.la | 0), l1 = Math.min(pages - 1, Math.floor((clipStart(Q) + Math.max(1, Q.len | 0) - 1) / 16)), whole = l0 === 0 && l1 === pages - 1;
  const kAt = (px) => sqLim(Math.floor((px - ox - x) / cw), 0, pages - 1), hp = kAt(mouse.x);
  const tail = ((clipStart(Q) + Math.max(1, Q.len | 0) - 1) & 15) + 1;      // the loop's last page's length: kept, whichever page the loop ends on (the owner's)
  const span = (a, b2) => { const A = a === (Q.la | 0) ? clipStart(Q) : a * 16; send("w_cliploop", t, c, A, b2 * 16 + tail - A); };      // (its first page moved: whole pages, from that page's first step, as the Move's Loop; its end alone: the loop's step kept, 541)
  for (let k = 0; k < 16; k++) {
    const sx = x + k * cw;
    if (k >= pages) { rect(sx + (w >> 1), y + 5, 2, 2, GREY); continue; }
    const me = k === shown, inl = k >= l0 && k <= l1;
    if (inl) fillr(sx, y, w, 11, me ? col : OFF); else { fillr(sx, y, w, 11, me ? col : OFF); fillr(sx + 1, y + 1, w - 2, 9, PANEL); }     // (hollow: outside the loop)
    const x0 = sx + ((w - 15) >> 1);
    for (let i = 0; i < 16; i++) if (D.has(k * 16 + i)) rect(x0 + (i % 8) * 2, y + 2 + (i >> 3) * 4, 1, 3, !inl ? GREY : me ? PAPER : col);
    if (k === playing) rect(sx, y + 12, w, 2, INK);
  }
  const over = hit(x, y, pages * cw - 4, 14, { tip: "Page " + (hp + 1) + " of " + pages + ": steps " + (hp * 16 + 1) + " to " + Math.min(len, hp * 16 + 16) + (hp === shown ? ", shown" : "") + (hp === playing ? ", playing" : "")
      + (whole ? "" : hp >= l0 && hp <= l1 ? ", in the loop" : ", outside the loop: not played") + "\n- Click: show it\n- Double-click: loop it alone. Again: the whole clip\n- Drag across pages: loop just those\n- Shift or " + (MAC ? "Cmd" : "Ctrl") + " and a click: the loop reaches this page too",
    start: (p) => ({ a: kAt(p.x), to: -1 }),
    click: (p) => { const k = kAt(p.x);
      if ((mods.shift || mods.cmd) && pages > 1) {       // one more page: the loop reaches it, and every page between (a loop is one run of pages)
        const a2 = Math.min(l0, k), e2 = Math.max(l1, k);
        if (a2 === l0 && e2 === l1) return say("PAGE " + (k + 1) + " IS IN THE LOOP ALREADY: PAGES " + (l0 + 1) + " TO " + (l1 + 1) + ".");
        span(a2, e2); return say("PAGES " + (a2 + 1) + " TO " + (e2 + 1) + " LOOP" + (tail < 16 ? ", THE LAST FOR " + tail + (tail > 1 ? " STEPS." : " STEP.") : "."));
      }
      pageTo(k); say("PAGE " + (k + 1) + " OF " + pages + ": STEPS " + (k * 16 + 1) + " TO " + Math.min(len, k * 16 + 16) + "."); },
    dbl: (p) => { const k = kAt(p.x); if (pages < 2) return say("THE CLIP HAS ONE PAGE: IT LOOPS.");
      const of = tail < 16 ? ", " + tail + (tail > 1 ? " STEPS OF IT" : " STEP OF IT") : "";
      if (l0 === k && l1 === k) { span(0, pages - 1); say("THE WHOLE CLIP LOOPS AGAIN: " + pages + " PAGES" + (tail < 16 ? ", THE LAST OF " + tail + (tail > 1 ? " STEPS." : " STEP.") : ".")); } else { span(k, k); say("PAGE " + (k + 1) + " LOOPS ALONE" + of + ". DOUBLE-CLICK IT AGAIN FOR THE WHOLE CLIP."); } },
    drag: (d, k) => { const b2 = kAt(mouse.x); if (b2 === k.to || (k.to < 0 && b2 === k.a)) return; k.to = b2; const a2 = Math.min(k.a, b2), e2 = Math.max(k.a, b2); span(a2, e2); seqLoopSaid = [a2, e2]; },
    end: () => { const q = seqLoopSaid; seqLoopSaid = null; if (q) say((q[0] === q[1] ? "PAGE " + (q[0] + 1) + " LOOPS ALONE" : "PAGES " + (q[0] + 1) + " TO " + (q[1] + 1) + " LOOP") + (tail < 16 ? ", THE LAST FOR " + tail + (tail > 1 ? " STEPS." : " STEP.") : ".")); } });
  if (over && hp < pages) box(x + hp * cw, y, w, 11, INK);
  const ex = x + pages * cw - 2;
  const oe = hit(ex - 3, y - 1, 8, 14, { cursor: "ew-resize", tip: "The clip's end: " + pages + (pages > 1 ? " pages, " : " page, ") + len + " steps\n- Drag: the clip is that many pages long",
    start: () => ({ n: pages }),
    drag: (d, k) => { const n = sqLim(Math.round((mouse.x - ox - x) / cw), 1, 16); if (n !== k.n) { k.n = n; k.moved = true;
      const a2 = whole ? 0 : Math.min(l0, n - 1), e2 = whole ? n - 1 : Math.min(l1, n - 1); send("w_clipspan", t, c, a2, (e2 - a2) * 16 + tail, n); } },
    end: () => { const n = Math.max(1, Math.ceil((S.steps[0] | S.steps[1] << 8) / 16)); if (n !== pages) say(clipName(t, c).toUpperCase() + " IS " + n + (n > 1 ? " PAGES" : " PAGE") + " LONG, " + n * 16 + " STEPS."); } });
  rect(ex, y - 1, 2, 13, oe ? col : INK); rect(ex - 1, y - 1, 4, 2, oe ? col : INK);
}
function seqKinds(x, y, kind) {                           // the bar over the steps: what the columns show
  if (SQS >= 0) {                                       // a strip's: what its step has (244)
    const L = SXK.map((i) => SEQK[i]);
    segBar(x, y, L.map((l) => tw(l) + 8), L, SXK.indexOf(kind), SXK.map((i) => "The columns show " + SEQKN[i].toLowerCase() + ": drag in a column to set it. A click on a step's number puts it on or off"),
      (j) => { ui.sxKind = SXK[j]; keep(); say("THE COLUMNS SHOW " + SEQKN[SXK[j]].toUpperCase() + "."); }, SCOL[SQS]);
    return;
  }
  segBar(x, y, SEQK.map((l) => tw(l) + 8), SEQK, kind, SEQK.map((l, i) => "The columns show " + SEQKN[i].toLowerCase() + (i ? ": drag in a column to set it" : ": click a step to fill or clear it")),
    (i) => { ui.seqKind = i; keep(); say("THE COLUMNS SHOW " + SEQKN[i].toUpperCase() + "."); }, tcol(sel.t));
}
const seqChosen = (len) => [...lockSet].filter((s) => s < len).sort((a, b) => a - b);
// The notes in hand, as board 1 has them, and which step is chosen. It stays where it is with the card open or shut
function seqWell(x, y, h, G) {
  const { t, col, len, D } = G, w = 64, steps = seqChosen(len), hand = handOf(t).map((q) => q[0]), kitT = tr(t).type === 2;
  well(x, y, w, h);
  text(x + 6, y + 5, "NOTES", DIM);
  hit(x + 1, y + 16, w - 2, 52, { tip: "The notes in hand: " + (kitT ? padLabel(lastPitch - 36) : namesSaid(hand)) + "\n- The last notes played on this track\n- Keys down together are one chord\n- A click on a step puts them there" });
  if (kitT) { text(x + 6, y + 19, fitw(padLabel(lastPitch - 36), w - 10), INK); text(x + 6, y + 31, "PAD " + (lastPitch - 35), DIM); }
  else {
    // the little keyboard is played: a key is that note, heard, and the note in hand; with Shift (or Cmd) it joins the
    // chord in hand, or leaves it. In the octave of the lowest note in hand. A step chosen: it goes in, or comes out
    const base = Math.floor(hand[0] / 12) * 12, more = () => mods.shift || mods.cmd;
    const key = (pc) => { const p = Math.min(127, base + pc), inHand = hand.includes(p);
      return { tip: noteSaid(p) + (inHand ? ", in hand" : "") + "\n- Click: play it. It is the note in hand\n- Shift and a click: into the chord in hand, or out of it" + (lockSet.size ? "\n- A step is chosen: it goes into it, or comes out" : ""),
        start: () => {
          const h = hands.get(t), add = more() && h && h.n.includes(lastPitch);
          if (add && h.n.includes(p)) { if (h.n.length > 1) { const i = h.n.indexOf(p); h.n.splice(i, 1); h.v.splice(i, 1); noteIs(h.n[h.n.length - 1]); say((noteSaid(p) + " OUT OF THE HAND: " + namesSaid(handOf(t).map((q) => q[0]))).toUpperCase() + "."); } return { p: -1 }; }
          if (add) { h.down.add(-1); handDown(t, p); h.down.delete(-1); }      // (-1: a key that stays down, so the chord in hand is added to and not begun again)
          else handDown(t, p);
          noteIs(p); keyNow.add(p); send("w_pad", t, p, 100);
          say((add ? noteSaid(p) + " INTO THE HAND: " + namesSaid(handOf(t).map((q) => q[0])) : "IN HAND: " + noteSaid(p)).toUpperCase() + ".");
          return { p };
        },
        drag: () => {},
        end: () => { for (const q of [...keyNow]) if (!keyHeld.has(q)) { keyNow.delete(q); handUp(t, q); send("w_pad", t, q, 0); } } }; };
    sqPiano(x + 6, y + 17, hand.reduce((m, p) => m | 1 << p % 12, 0), col, key);
    if (hand.length > 1) htext(x + 6, y + 42, chordOf(hand), INK); text(x + 6, y + (hand.length > 1 ? 55 : 43), noteOf(hand[0]), hand.length > 1 ? DIM : INK);
  }
  const chg = seqLive ? -1 : seqCharge();
  if (seqLive || chg >= 0 || performance.now() - seqDice.all < 900) {  // what a drag is changing, large; or the dice held, and their roll of every row
    const L = seqLive || (chg >= 0 ? { s: -1, label: "", val: "HOLD" } : { s: -1, label: "ROLLED", val: "ALL" }), k = tw(L.val, 2) <= w - 8 ? 2 : 1, top = y + h - 46;
    fillr(x + 3, top, w - 6, 11, INK); text(x + 7, top + 2, L.s < 0 ? ((chg >= 0 ? seqDice.charge.fn : seqDice.fn) ? "EVERY ROW" : "ALL BUT FN") : "STEP " + (L.s + 1), PAPER);
    text(x + ((w - tw(L.val, k)) >> 1), top + (k === 2 ? 14 : 18), fitw(L.val, w - 8), INK, k);
    if (chg >= 0) { box(x + 6, top + 33, w - 12, 6, DIM); rect(x + 8, top + 35, Math.round((w - 16) * chg), 2, col); }     // (held: how full)
    else text(x + ((w - tw(L.label)) >> 1), top + 33, fitw(L.label, w - 8), DIM);
    return;
  }
  if (steps.length && h >= 100) {
    fillr(x + 3, y + h - 28, w - 6, 11, col); text(x + 7, y + h - 26, steps.length === 1 ? "STEP " + (steps[0] + 1) : steps.length + " STEPS", PAPER);
    if (steps.length === 1 && !kitT) text(x + 7, y + h - 13, fitw(namesOf((D.get(steps[0]) || []).map((n) => n[2])), w - 10), DIM);
  }
}
// Which way the steps run: four pictures in a row under the device's title and over the notes' box, the one in use lit
function seqDirs(x, y, G) {
  const { t, col } = G, dir = (clipOf(model, t, G.c).dir | 0) % 4, name = t < 0 ? SNAME[-1 - t] : names[t] || "";
  ["FORWARD", "REVERSE", "FLIP", "RANDOM"].forEach((gl, k) => {
    const bx = x + 2 + k * 16, on = k === dir;
    const ov = hit(bx, y, 12, 12, { tip: "Direction " + DIRN[k] + ": " + clipName(t, G.c) + " of " + name + " plays " + DIRWORD[k] + (on ? ". It does now" : "\n- Click: it plays that way"),
      click: () => { send("w_set", t, 1, 11, k); say(clipName(t, G.c) + " OF " + name + " PLAYS " + DIRWORD[k].toUpperCase() + "."); } });
    sqBlock(bx, y, gl, col, on, false, 12);
    if (ov && !on) box(bx, y, 12, 12, INK);
  });
}
// The bar that opens and shuts the step's card (the owner's sketch): as tall as the device, at the right of the notes in
// hand. Shut: dark, its arrow to the right. Open: the track's colour, its arrow back to the left; the card is at its
// right, and the notes stay where they were. At its top, the card as a picture: eight cells, two rows of four
const SEQBARW = 13;
function seqCardBar(x, y, h, col) {
  const open = !!ui.seqCard, w = SEQBARW, cy = y + (h >> 1) - 4, cx = x + 4;
  const ov = hit(x, y, w, h, { tip: (open ? "The step's card is open" : "The step's card is shut") + ": the chosen step's values as eight pictures: velocity, length, nudge, chance, ratchet, condition, function, slide and mute\n- Click: " + (open ? "shut it. The device is narrow again" : "open it, at the right. The notes in hand stay"),
    click: () => { ui.seqCard = !open; if (!open) seqCardOpened(); keep(); say(open ? "THE STEP'S CARD IS SHUT." : "THE STEP'S CARD IS OPEN: VELOCITY, LENGTH, NUDGE, CHANCE, RATCHET, CONDITION, FUNCTION, SLIDE AND MUTE."); } });
  const ink = open ? PAPER : ov ? INK : DIM;
  fillr(x, y, w, h, open ? (ov ? INK : col) : ov ? GREY : OFF);
  for (let i = 0; i < 8; i++) rect(x + 1 + (i % 4) * 3, y + 5 + (i >> 2) * 3, 2, 2, ink);
  for (let i = 0; i < 5; i++) { const px = cx + (open ? 4 - i : i); rect(px, cy + i, 2, 1, open ? PAPER : INK); rect(px, cy + 8 - i, 2, 1, open ? PAPER : INK); }
}
