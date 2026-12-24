// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---------------------------------------------------------------- note bends (docs/M0-AUDIT.md 809): each note of a clip has a bend and a pressure of its own
// The clip editor's roll has two ways to work, NOTES and BEND, one bar of two parts over it (17-routes-lower.js, drawClip, which calls what is here).
// In BEND the notes stay where they are, dim, and each has its line: its two ends are dragged, the right one on to the next chord to glide there;
// the green dots of a chosen note are IN and OUT; the first lane is the pressure; and the chosen notes' eight values stand at the left (on a phone over
// the roll), or with none chosen the track's for new notes. Which notes are chosen is the roll's own, the same in both. The picture is the approved
// mock-up's (docs/mockups/note-bends/browser.js), the sums are js/shape.js. Nothing is kept here of what is dragged: that is the press's own (drag.v0),
// gone with it, and every value sent in one press is one step of undo (js/cmds.js, gesture)
const NBN = 8, NBPHONE = 44, NBGREEN = "#4bd26b", NBBLUE = "#3caaff";      // the values; the room they take over a phone's roll; IN and OUT, and an end that glides on
const NBLO = [-24, 5, 5, -24, 0, -100, 0, 0], NBHI = [24, 100, 100, 24, 1, 100, 100, 100], NBBY = [1, 5, 5, 1, 1, 10, 5, 5];      // (core/shape.c; the last: a step of a drag)
const NBNAME = ["START", "IN", "OUT", "END", "TO NEXT", "CURVE", "PRESS START", "PRESS END"], NBLAB = ["START", "IN", "OUT", "END", "TO NEXT", "CURVE", "P START", "P END"];
const NBTIP = ["Start: how far off its pitch a note begins, in semitones", "In: how much of the note it takes to come to its pitch", "Out: how much of the note the way to its end takes", "End: how far off its pitch a note ends, in semitones",
  "To next: the note glides on to a note of the next chord", "Curve: over 0 the bend is fast first, under 0 slow first", "Press start: how hard a note is pressed as it begins", "Press end: how hard a note is pressed as it ends"];
const nbSemi = (d) => d === SHAPE.START || d === SHAPE.END, nbPress = (d) => d === SHAPE.PRESS0 || d === SHAPE.PRESS1;
// key: the clip its steps' times are of; at: when each step last began; step: the one that plays; drawn: the frame the roll was last drawn in BEND;
// told: words owed when the hand lets go; last: the note last clicked, for a double click
const nbend = { key: "", at: new Map(), step: -1, drawn: -1, told: "", last: "" };

// ---- what the track shown does with its notes' shapes: this one function answers it. The engine says it with what moves (S.sh, three bytes: core/shape.c, m_shape_has,
// m_next_why, m_press_heard); from an engine that does not, it is worked out here by the same rules. bends: its notes bend; next: why TO NEXT strikes the next chord all
// the same, a place in NBWHY, 0 where it carries on; heard: pressure 0 by nothing, 1 by the instrument itself, 2 by a mapping, 3 by a mapping still to be made
let NBWHY = [["", ""], ["MIDI FX", "a MIDI effect needs the note"], ["OTHER TRACK", "another track plays it"], ["MIDI OUT", "it goes out as MIDI"], ["STRUCK SOUND", "this sound is struck"], ["ONE BEND", "this instrument has one bend"], ["TOO FAR", "it is more than 48 semitones away"]];
const NBFAR = 6;                                       // (TOO FAR: of one note, not of the track)
function nbWhyIs(line) { if (line) line.split("|").forEach((q, i) => { NBWHY[i] = [q.split(":")[0], q.split(":").slice(1).join(":")]; }); }      // (the engine's own, with its first message: w_trignames, the third line)
const NBOWN = new Set(["june", "quartet", "strum", "waves", "brackish", "badrec"]), NBSTRUCK = new Set(["pluck", "strum", "brackish"]), MPEOUT = 17, SMMODE = 8, XPRESS = 3, NBSHOWS = new Set(["monitor", "harmonoscope"]);      // (core/core.h: FD_MPE, SM_MODE, XS_PRESS; and the MIDI effects that only show what passes)
function nbDoes(t) {
  if (S && S.sh && t === sel.t) return { bends: S.sh[0] === 2, next: S.sh[1], heard: S.sh[2] };
  const T = (model && model.tracks[t]) || {}, y = srcType(t), p = (y && y.panel) || "", synth = T.type === 0, smp = T.type === 1, mpe = (T.mo | 0) === MPEOUT;
  if (T.type === 2 || T.type === 3) return { bends: false, next: 0, heard: 0 };
  const bends = smp || (synth && !!y && !y.uid && p !== "badrec"), src = find(T.devices, "src");
  const next = (T.devices || []).some((d) => d.role === "midi" && d.on && !NBSHOWS.has((CAT.byType.get(d.type) || {}).panel)) ? 1 : evsOf(T) ? 2 : T.mo && !mpe ? 3 : smp ? (src && !(src.p[SMMODE] >= 0.5) ? 4 : 0) : !synth ? 0 : NBSTRUCK.has(p) ? 4 : p === "elasti" || !bends ? 5 : 0;
  const heard = !(bends || mpe || synth) ? 0 : synth && NBOWN.has(p) ? 1 : (T.maps || []).some((m) => m[2] === ML_EXP && m[3] === XPRESS) ? 2 : 3;
  return { bends: bends || mpe, next, heard };
}
const nbAnyPress = (t) => { const T = model.tracks[t], v = defShapeOf(T); return v[SHAPE.PRESS0] > 0 || v[SHAPE.PRESS1] > 0 || T.clips.some((q) => (q.notes || []).some((n) => shaped(n) && (n[14] > 0 || n[15] > 0))); };

// ---- the two ways, and the notes chosen
const nbCan = (t) => !(showMaster && strip >= 0) && t >= 0 && tr(t).type !== 2 && tr(t).type !== 3;      // a kit's notes do not bend, an audio track has none, and a return's or the master's steps play none
const nbOn = (t) => nbCan(t) && ui.rbend === 1;
function nbMode(t, on) {
  ui.rbend = on ? 1 : 0; keep();
  say(!on ? "NOTES: A DRAG MOVES A NOTE." : "BEND: DRAG A NOTE'S ENDS UP OR DOWN. PULL ITS RIGHT END ONTO THE NEXT CHORD TO GLIDE THERE." + (nbDoes(t).bends ? "" : " THIS INSTRUMENT DOES NOT BEND."));
}
const nbNotes = (t, c) => clipOf(model, t, c).notes, nbIn = (l, s, p) => l.find((n) => n[0] === s && n[2] === p);
function nbChosen(t, c) {                               // the chosen notes as the project has them: several, one, or none
  const many = manyNotes(t, c), q = proj.selNote;
  if (many.length) return many;
  const one = q && q.t === t && q.c === c ? nbIn(nbNotes(t, c), q.s, q.p) : null;
  return one ? [one] : [];
}
const nbName = (s, p, t) => noteOf(p, t) + " OF STEP " + (s + 1);
const nbWho = (k) => (k.def ? ", FOR NEW NOTES." : k.l.length === 1 ? ", " + nbName(k.l[0].s, k.l[0].p, k.t) + "." : ", " + k.l.length + " NOTES.");
const nbTxt = (d, v) => { v = v || 0; const plus = v > 0 ? "+" : ""; return nbSemi(d) ? plus + (v % 1 ? v.toFixed(1) : v) : d === SHAPE.NEXT ? (v ? "ON" : "OFF") : d === SHAPE.CURVE ? plus + Math.round(v) : Math.round(v) + "%"; };

// ---- where a note's line runs. n: a note of the roll as drawClip has it, sh its shape; u, p: where it is drawn (a note being moved: where it would land)
function nbGeo(G, n, u = G.posOf(n), p = n.p) {
  const gl = n.sh[SHAPE.NEXT] ? glideOf(G.q, n.s) : null, L = gl ? Math.max(1, gl.span * 24 - n.m + gl.late.get(n.p)) : n.lu, x0 = Math.round(G.xOf(u)) + 1;
  const lim = Math.round(G.xOf((n.s < G.lpB ? G.lpB : G.len) * 24));      // (what plays ends at the loop's end: a glide round the loop is drawn to there)
  return { x0, p, w: Math.max(2, Math.round(G.xOf(u + L)) - x0), own: Math.round(G.xOf(u + n.lu)) - x0, lim, end: gl ? gl.map.get(n.p) - n.p : n.sh[SHAPE.NEXT] ? 0 : n.sh[SHAPE.END], gl, L };
}
const nbRow = (G, p) => {                              // the row a pitch lies in, parts of one too; with only the scale's rows shown, between the two it lies between
  const R = G.rowList; if (!R) return 127 - p;
  let i = 0; while (i < R.length - 2 && R[i + 1] > p) i++;
  return R.length < 2 ? 0 : i + (R[i] - p) / (R[i] - R[i + 1]);
};
const nbPitch = (G, r) => { const R = G.rowList; if (!R) return 127 - r; const i = Math.max(0, Math.min(R.length - 2, Math.floor(r))); return R.length < 2 ? R[0] : R[i] - (r - i) * (R[i] - R[i + 1]); };      // .. and back
const nbY = (G, p) => G.gy + (nbRow(G, p) - G.top) * G.RH + G.RH / 2 - 0.5;
// when each step began, so that a note's dot goes as smoothly as the clock: a step comes a step after the one before it, whenever the page is told of it
function nbClock(G, play, dur) {
  const key = G.t + ":" + G.c, t0 = nbend.at.get(nbend.step);
  if (play < 0 || nbend.key !== key) { nbend.at.clear(); nbend.step = -1; nbend.key = key; if (play < 0) return; }
  if (play === nbend.step) return;
  const due = t0 === undefined ? now : t0 + dur;
  nbend.at.set(play, Math.abs(now - due) < dur * 0.75 ? due : now); nbend.step = play;
}
const nbInto = (n, L, dur) => { const t0 = nbend.at.get(n.s); if (t0 === undefined) return -1; const x = ((now - t0) / dur * 24 - n.m) / L; return x >= 0 && x < 1 ? x : -1; };      // how far along a note is, 0 to 1; -1: it does not sound
const nbDot = (x, y, z, c) => { x = Math.round(x); y = Math.floor(y); rect(x - z - 1, y - z - 1, 2 * z + 3, 2 * z + 3, PAPER); rect(x - z, y - z, 2 * z + 1, 2 * z + 1, c); };
function nbLine(G, o, c, over) {                        // the line: two dots thick, or up to six where it is pressed; dashed past the note's own length. over: its colour off its own bar
  const { n, geo } = o, y0 = nbY(G, geo.p), i0 = Math.max(0, G.gx - geo.x0), i1 = Math.min(geo.w, geo.lim - geo.x0, G.gx + G.gwid - geo.x0);
  let last = null;
  for (let i = i0; i <= i1; i++) {
    const u = i / geo.w, y = nbY(G, geo.p + shapeBend(n.sh, u, geo.end)), th = 2 + Math.round(4 * shapePress(n.sh, u)), a = last === null ? y : Math.min(y, last), b = last === null ? y : Math.max(y, last);
    if (i <= geo.own || i % 3 < 2) rect(geo.x0 + i, Math.round(a - (th - 1) / 2), 1, Math.round(b - a) + th, over && Math.abs(y - y0) >= 3 ? over : c);
    last = y;
  }
  const f = G.dur ? nbInto(n, geo.L, G.dur) : -1, fx = geo.x0 + f * geo.w;
  if (f >= 0 && fx < geo.lim) nbDot(fx, nbY(G, geo.p + shapeBend(n.sh, f, geo.end)), 2, NBGREEN);      // where it is now
}
function nbEnds(G, n, on) {                             // a note's places to take hold of: both ends, and on a chosen one IN and OUT. z: how much nearer another has to be to be taken first; show: it is drawn
  const o = nbGeo(G, n), v = n.sh, xe = Math.min(o.x0 + o.w, o.lim - 1), xOut = o.x0 + (1 - v[SHAPE.OUT] / 100) * o.w, c = on ? INK : G.col, z = on ? 0 : 3, out = [];
  out.push({ d: SHAPE.START, n, o, x: o.x0 + 2, y: nbY(G, n.p + v[SHAPE.START]), z, r: 2, c, show: on || !!v[SHAPE.START] }, { d: SHAPE.END, n, o, x: xe - 2, y: nbY(G, n.p + o.end), z, r: 2, c: v[SHAPE.NEXT] ? NBBLUE : c, show: on || !!v[SHAPE.END] || !!v[SHAPE.NEXT] });
  if (on && v[SHAPE.START]) out.push({ d: SHAPE.IN, n, o, x: o.x0 + v[SHAPE.IN] / 100 * o.w, y: nbY(G, n.p), z: 1, r: 1, c: NBGREEN, show: true });
  if (on && o.end && xOut < o.lim) out.push({ d: SHAPE.OUT, n, o, x: xOut, y: nbY(G, n.p), z: 1, r: 1, c: NBGREEN, show: true });
  return out;
}
const nbOrder = (G) => [...G.notes].sort((a, b) => G.on(a) - G.on(b));      // the chosen ones over the others
function nbDraw(G, drawn) {                             // over the roll's bars, inside its frame. drawn: each note where its bar is (NOTES: one being moved too)
  if (!G.bend) { for (const o of drawn) if (heardShape(o.n.sh)) nbLine(G, { n: o.n, geo: nbGeo(G, o.n, o.u, o.p) }, PAPER, G.col); return; }
  const l = nbOrder(G);
  for (const n of l) nbLine(G, { n, geo: nbGeo(G, n) }, G.on(n) ? INK : G.col);
  for (const n of l) for (const e of nbEnds(G, n, G.on(n))) if (e.show && e.x > G.gx - 4 && e.x < G.gx + G.gwid + 4) nbDot(e.x, e.y, e.r, e.c);
}
const nbReach = () => 22 * FW / cv.getBoundingClientRect().width;      // how near a handle is caught: 22 of the window's points, in dots
function nbNear(G, p) {                                 // the handle meant at p: the nearest, but a note under the pointer goes before one that is not close
  const R = nbReach(), x = p.x - G.ox;
  let best = null, bd = R;
  for (const n of G.notes) for (const e of nbEnds(G, n, G.on(n))) {
    if (e.x < G.gx - 2 || e.x > G.gx + G.gwid + 2 || e.y < G.gy - 2 || e.y > G.gy + G.ghei + 2) continue;
    const d = Math.hypot(e.x - x, e.y - p.y) + e.z * R / 11;
    if (d < bd) { bd = d; best = e; }
  }
  return best && !(G.noteAt(p.x, p.y) && bd > 7 * R / 11) ? best : null;
}

// ---- what a press holds: the notes it changes with their values as it began, and what was sent last. It is over when its clip, its project or its view is
// not the one shown any more, or its note is gone (an undo, another page): then it sends nothing more. (An item of the timeline that becomes its own clip as it is first changed: it goes with it)
const nbTake = (t, c, l) => (nbend.told = "", { nb: true, proj, t, c, dead: false, asked: false, any: nbAnyPress(t), last: new Map(), l: l.map((n) => ({ s: n[0], p: n[2], v: shapeOf(n), g: null })) });
const nbTakeDef = (t, c) => ({ ...nbTake(t, c, []), def: true, l: [{ s: -1, p: -1, v: defShapeOf(model.tracks[t]) }] });
function nbLives(k, s = -1, p = -1) {
  const own = proj.ownTo;
  if (!k.dead && k.proj === proj && sel.t === k.t && sel.c !== k.c && own && own.t === k.t && own.from === k.c && own.to === sel.c) k.c = sel.c;
  if (k.dead || k.proj !== proj || sel.t !== k.t || sel.c !== k.c || !nbOn(k.t) || nbend.drawn < drawnN - 1) { k.dead = true; return false; }
  const l = k.def ? null : nbNotes(k.t, k.c);
  if (l && !(s >= 0 ? nbIn(l, s, p) : k.l.some((q) => nbIn(l, q.s, q.p)))) { k.dead = true; return false; }
  return true;
}
function nbSend(k, d, vals) {                           // vals: [[a note held, its new value]]. What it has already is not sent; a whole chord to one value is one command
  const go = new Map(), of = d === SHAPE.NEXT || d === SHAPE.END ? "e" : d, first = nbPress(d) && !k.asked && !k.any && nbDoes(k.t).heard === 3 && vals.some(([, v]) => v > 0);
  for (const [q, v] of vals) {
    const key = of + ":" + q.s + ":" + q.p, was = k.last.has(key) ? k.last.get(key) : of === "e" ? (q.v[SHAPE.NEXT] ? "N" : q.v[SHAPE.END]) : q.v[d], to = d !== SHAPE.NEXT ? v : v ? "N" : q.v[SHAPE.END];
    if (was === to) continue;
    if (!go.has(q.s)) go.set(q.s, []);
    go.get(q.s).push([q, v, key, to]);
  }
  for (const [s, l] of go) {
    const all = k.def ? null : nbNotes(k.t, k.c).filter((n) => n[0] === s), one = !k.def && l.length > 1 && l.length === all.length && l.every((q) => q[1] === l[0][1]);
    for (const [q, v, key, to] of l) {
      if (!k.def && !nbIn(all, s, q.p)) continue;        // (gone since: another page's doing)
      if ((k.def ? send("w_shapedef", k.t, d, v) : !one || q === l[0][0] ? send("w_noteshape", k.t, k.c, s, one ? -1 : q.p, d, v) : true) === false) { k.dead = true; return false; }      // (its clip is being recorded into: the page has said so)
      k.last.set(key, to);
      if (first && !k.asked) { k.asked = true; const t = k.t; whenDone((a) => nbMapped(t, a.result | 0)); }
    }
  }
  return true;
}
// The first pressure of a track whose sound hears none is given a value to move, by the engine, as an ordinary mapping: which one it is, is its answer
function nbMapped(t, r) {
  const y = srcType(t), q = r > 0 && y ? y.params.find((x) => x.id === r - 1) : null, w = q ? "PRESSURE NOW MOVES " + q.label + ": AN ORDINARY MAPPING, UNDER EXPRESSION." : nbDoes(t).heard === 3 ? "NOTHING IS MAPPED TO PRESSURE." : "";
  if (drag && drag.v0 && drag.v0.nb) nbend.told = w; else if (w) say(w);      // (still in the hand: its own words go on, and these are said as it lets go)
}
const nbLetGo = () => { const w = nbend.told; nbend.told = ""; if (w) say(w); };
function nbAfter(k, d, next) {                          // what else is said of a value set: that it is not heard here, and why
  const w = nbDoes(k.t);
  if (nbPress(d)) return w.heard === 0 ? " THIS INSTRUMENT HEARS NO PRESSURE." : w.heard === 3 && k.any ? " NOTHING IS MAPPED TO PRESSURE." : "";
  if (!w.bends) return " THIS INSTRUMENT DOES NOT BEND.";
  const why = next ? nbStrikes(k.t, k.c, k.def ? [] : k.l) : ""; return why ? " STRIKES THE NEXT CHORD: " + why.toUpperCase() + "." : "";
}
function nbStrikes(t, c, l) {                           // why the notes l, which glide on, strike the next chord all the same; "": they carry on
  const w = nbDoes(t), q = clipOf(model, t, c), far = !w.next && l.some((n) => { const g2 = glideOf(q, n.s); return g2 && Math.abs(g2.map.get(n.p) - n.p) > 48; });
  return (NBWHY[w.next || (far ? NBFAR : 0)] || ["", ""])[1];
}

// ---- the roll in BEND
const nbTenths = () => mods.shift || shiftHeld;
const nbHold = (v, d) => { const a = Math.max(NBLO[d], Math.min(NBHI[d], v)); return nbSemi(d) ? Math.round(a * 10) / 10 || 0 : Math.round(a) || 0; };      // a value within its range, as the engine keeps it
function nbGrab(G, e) {                                 // a handle's first move: its note is chosen if it was not, and every chosen one goes with it
  const at = nbChosen(G.t, G.c), n = e.n;
  let l = at; if (!nbIn(at, n.s, n.p)) { notesSet(G.t, G.c, [nKey(n.s, n.p)]); l = [nbIn(nbNotes(G.t, G.c), n.s, n.p)]; }
  if (!l[0]) return null;
  const k = nbTake(G.t, G.c, l);
  for (const q of k.l) { const g2 = q.v[SHAPE.NEXT] ? glideOf(G.q, q.s) : null; q.end = g2 ? g2.map.get(q.p) - q.p : q.v[SHAPE.NEXT] ? 0 : q.v[SHAPE.END]; }      // (where each ends now, for a glide pulled back)
  k.me = k.l.find((q) => q.s === n.s && q.p === n.p);
  const go = e.d === SHAPE.END ? nextChord(G.q, n.s) : null;      // where the right end catches: past the note's own end and on the next chord, or at the edge of what is seen
  k.catch = go ? Math.min(Math.max(e.o.x0 + e.o.own, Math.round(G.xOf(G.posOf(n) + go.span * 24 - n.m))), e.o.lim, G.gx + G.gwid) + 2 : Infinity;
  return k;
}
function nbPull(G, e, k, d) {                           // the handle e, d dots from where it stood (from there, not from the finger, which may have caught it 22 points away)
  const me = k.me, D = e.d, px = e.x + d.dx, put = (v0, v) => nbSend(k, D, k.l.map((q) => [q, nbHold((D === SHAPE.END ? q.end : q.v[D]) + v - v0, D)]));
  if (D === SHAPE.IN || D === SHAPE.OUT) {
    const u = (px - e.o.x0) / e.o.w, v = nbHold(Math.round((D === SHAPE.IN ? u : 1 - u) * 20) * 5, D);
    if (put(me.v[D], v)) say(NBNAME[D] + " " + v + "% OF THE NOTE" + nbWho(k) + nbAfter(k, D));
    return;
  }
  if (D === SHAPE.END && px > k.catch) {
    if (!nbSend(k, SHAPE.NEXT, k.l.map((q) => [q, 1]))) return;
    const go = glideOf(G.q, me.s), to = go && go.map.get(me.p);
    say("END: GLIDES TO " + (to == null ? "THE NEXT CHORD" : noteOf(to, k.t)) + nbWho(k) + nbAfter(k, SHAPE.NEXT, true)); return;
  }
  const v0 = D === SHAPE.END ? me.end : me.v[D], raw = nbPitch(G, nbRow(G, me.p + v0) + d.dy / G.RH) - me.p, v = nbHold(nbTenths() ? raw : Math.round(raw), D);
  if (put(v0, v)) say(NBNAME[D] + " " + nbTxt(D, v) + nbWho(k) + nbAfter(k, D));
}
const nbSaid = (t, c) => { const l = nbChosen(t, c); say(!l.length ? "NO NOTE IS CHOSEN." : l.length === 1 ? nbName(l[0][0], l[0][2], t) + " IS CHOSEN." : l.length + " NOTES ARE CHOSEN."); };
function nbClick(G, p, twice) {                         // a click chooses a note, the same again lets it go; a double click chooses its whole chord
  const { t, c } = G, h = G.noteAt(p.x, p.y), key = h ? nKey(h.n.s, h.n.p) : "", again = twice && key && key === nbend.last, l = nbChosen(t, c);
  nbend.last = key;
  if (nbTenths()) { if (!h) return; const had = l.map((n) => nKey(n[0], n[2])); notesSet(t, c, had.includes(key) ? had.filter((q) => q !== key) : [...had, key]); return nbSaid(t, c); }
  if (!h) { if (nbNear(G, p)) return; notesSet(t, c, []); return nbSaid(t, c); }
  if (again) { nbend.last = ""; notesSet(t, c, nbNotes(t, c).filter((n) => n[0] === h.n.s).map((n) => nKey(n[0], n[2]))); return nbSaid(t, c); }
  notesSet(t, c, l.length === 1 && nbIn(l, h.n.s, h.n.p) ? [] : [key]);
  noteIs(h.n.p); nbSaid(t, c);
}
function nbRollHit(G) {                                 // the roll takes the pointer: a handle, a note, or a box over empty roll
  const { t, c } = G, seen = G.inG && !drag, e = seen ? nbNear(G, mouse) : null, h = seen && !e ? G.noteAt(mouse.x, mouse.y) : null, w = nbDoes(t), no = w.bends ? "" : ". This instrument does not bend";
  const name = (n) => noteSaid(n.p, t) + ", step " + (n.s + 1), n = e ? e.n : h ? h.n : null, st = (v) => nbTxt(SHAPE.START, v) + (Math.abs(v) === 1 ? " semitone" : " semitones");
  const strikes = n && n.sh[SHAPE.NEXT] ? nbStrikes(t, c, [n]) : "", glides = n && n.sh[SHAPE.NEXT] ? "glides to " + (e && e.o.gl ? noteSaid(e.o.gl.map.get(n.p), t) : "the next chord") + (strikes ? ", but strikes it: " + strikes : "") : "";
  const tip = !G.inG ? "" : e ? (e.d === SHAPE.START ? "The start of " + name(n) + ": " + st(n.sh[SHAPE.START]) + " off its pitch. Drag it up or down, with Shift by tenths" : e.d === SHAPE.END ? "The end of " + name(n) + ": " + (glides || st(n.sh[SHAPE.END]) + " off its pitch") + ". Drag it up or down, with Shift by tenths; pull it onto the next chord to glide there"
    : e.d === SHAPE.IN ? "In: " + name(n) + " comes to its pitch in " + n.sh[SHAPE.IN] + "% of the note. Drag it along" : "Out: the way to the end of " + name(n) + " takes " + n.sh[SHAPE.OUT] + "% of the note. Drag it along") + no
    : h ? name(n) + (n.sh[SHAPE.NEXT] ? ": it " + glides : "") + ". Click to choose it, double-click for its chord; drag an end to bend it" + no : "Click a note to choose it, double-click for its chord; drag over empty rows to choose the notes a box covers";
  hit(G.gx, G.gy, G.gwid, G.ghei, { nbRoll: G, tip, cursor: e ? "grab" : h ? "pointer" : "default",
    start: (p) => {
      const e2 = nbNear(G, p), more = nbTenths();
      pickIs("notes");
      if (e2) return { e: e2, k: null, nb: true };
      return more || !G.noteAt(p.x, p.y) ? { box: G.box(p, more) } : {};
    },
    drag: (d, v) => {
      if (v.box) return G.boxTo(v.box);
      if (!v.e || (v.k && v.k.dead)) return;
      if (!v.k) v.k = (proj === G.proj && nbGrab(G, v.e)) || { dead: true };
      if (!v.k.dead && nbLives(v.k, v.e.n.s, v.e.n.p)) nbPull(G, v.e, v.k, d);
    },
    drop: () => { if (proj.noteBox) nbSaid(t, c); }, end: () => { G.boxNone(); nbLetGo(); },
    menu: () => G.menu(), click: (p) => nbClick(G, p, false), dbl: (p) => nbClick(G, p, true) });
}

// ---- the lane under it: how hard each note is pressed, from its start to its end
function nbLane(G, ly, LH, left, right0) {
  const { t, c, col } = G, right = Math.min(right0, G.gx + G.gwid), lb = ly + LH - 2, lh = LH - 6, by = new Map(), at = [];
  for (const n of nbOrder(G)) { if (!by.has(n.s)) by.set(n.s, []); by.get(n.s).push(n); }
  rect(G.gx, lb, G.gwid, 1, OFF);
  clipTo({ x: left, y: ly, w: right - left, h: LH });
  g.save(); g.beginPath(); g.rect(left, ly, right - left, LH); g.clip();
  for (const [s, l] of [...by].sort((a, b) => a[0] - b[0])) {
    let wide = 0, x = 1e9;
    for (const n of l) {
      const o = nbGeo(G, n), w = Math.min(o.w, o.lim - o.x0) - 1, on = G.on(n), c2 = on ? INK : col;
      x = Math.min(x, o.x0); wide = Math.max(wide, o.x0 + w);
      for (let i = Math.max(0, left - o.x0); i < w && o.x0 + i < right; i++) { const h = Math.round((lh - 1) * shapePress(n.sh, i / o.w)); if (on || l.length === 1) rect(o.x0 + i, lb - h, 1, h, fade(col, 0.36)); rect(o.x0 + i, lb - h - 1, 1, 2, c2); }
    }
    at.push({ s, x, w: wide - x, l });
  }
  const of = (px) => at.filter((q) => px >= q.x && px < q.x + q.w).pop(), sides = (q, px) => (px < q.x + q.w / 2 ? SHAPE.PRESS0 : SHAPE.PRESS1), mine = (q) => { const on = q.l.filter(G.on); return on.length ? on : q.l; };
  const mx = mouse.x - G.ox, q = mouse.y >= ly && mouse.y < ly + LH && mx >= left && mx < right ? of(mx) : null, m = q && mine(q);
  const says = (d) => { const v = m.map((n) => n.sh[d]); return v.every((a) => a === v[0]) ? v[0] + "%" : "the notes differ"; }, hd = nbDoes(t).heard;
  hit(left, ly + 1, right - left, LH - 1, { nbLane: at, cursor: q ? "ns-resize" : "default",
    tip: !q ? "Pressure: how hard each note is pressed, from its start to its end" : "Pressure of " + (m.length === 1 ? noteSaid(m[0].p, t) : m.length + " notes") + ", step " + (q.s + 1) + ": " + says(SHAPE.PRESS0) + " to " + says(SHAPE.PRESS1) + ". Drag its left half for its start, its right half for its end"
      + (hd === 0 ? ". This instrument hears no pressure" : hd === 3 ? ". Nothing is mapped to pressure yet" : ""),
    start: (p) => { const px = p.x - G.ox, a = of(px); pickIs("notes"); return a ? { p, d: sides(a, px), l: mine(a), k: null, nb: true } : {}; },
    drag: (d, v) => {
      if (!v.l || (v.k && v.k.dead)) return;
      if (!v.k) { const have = proj === G.proj ? nbNotes(t, c) : [], l = v.l.map((n) => nbIn(have, n.s, n.p)).filter(Boolean); v.k = l.length ? nbTake(t, c, l) : { dead: true }; }
      if (v.k.dead || !nbLives(v.k)) return;
      const a = nbHold(Math.round((lb - v.p.y - d.dy) / (lh - 1) * 20) * 5, v.d);
      if (nbSend(v.k, v.d, v.k.l.map((n) => [n, a]))) say(NBNAME[v.d] + " " + a + "%" + nbWho(v.k) + nbAfter(v.k, v.d));
    }, end: nbLetGo });
  g.restore(); clipTo(null);
}

// ---- the eight numbers: the chosen notes', or the track's for new notes. cols: two a row at the left, four over a phone's roll; rh: a row's height
const nbTall = (cols, rh) => 9 + NBN / cols * rh;
function nbNumbers(t, c, col, x, y, w, cols, rh) {
  const l = nbChosen(t, c), v = l.length ? l.map(shapeOf) : [defShapeOf(model.tracks[t])], w1 = Math.floor((w - (cols - 1) * 2) / cols), does = nbDoes(t), same = l.every((n) => n[0] === l[0][0]);
  const long = !l.length ? "NEW NOTES" : (l.length === 1 ? noteOf(l[0][2], t) : l.length + " NOTES") + (same ? ", STEP " + (l[0][0] + 1) : "");
  text(x, y, tw(long) < w ? long : fitw(l.length === 1 ? long : l.length + " NOTES", w), l.length ? INK : DIM);
  const take = () => (l.length ? nbTake(t, c, nbChosen(t, c)) : nbTakeDef(t, c)), who = !l.length ? "new notes" : l.length === 1 ? noteSaid(l[0][2], t) + ", step " + (l[0][0] + 1) : l.length + " notes";
  const set = (k, d, vals) => { if (!nbLives(k) || !nbSend(k, d, vals)) return; const n = vals.map((q) => q[1]), one = n.every((a) => a === n[0]); say(NBNAME[d] + " " + (one ? nbTxt(d, n[0]) : "VARIES") + nbWho(k) + nbAfter(k, d, d === SHAPE.NEXT && n[0] > 0)); };
  for (let d = 0; d < NBN; d++) {
    const cx = x + (d % cols) * (w1 + 2), cy = y + 9 + Math.floor(d / cols) * rh, ch = rh - 1, next = v.map((q) => q[SHAPE.NEXT]), at = d === SHAPE.END && next.every((q) => q) ? "NEXT" : v.every((q) => q[d] === v[0][d]) && !(d === SHAPE.END && next.some((q) => q)) ? nbTxt(d, v[0][d]) : "VARIES";
    const none = nbPress(d) ? does.heard === 0 : !does.bends, strikes = d === SHAPE.NEXT && next[0] ? nbStrikes(t, c, l.map((n) => ({ s: n[0], p: n[2] }))) : "";
    const step = (k, by) => { const f = nbSemi(d) && nbTenths() ? 0.1 : NBBY[d]; return k.l.map((q) => { const was = q.now !== undefined ? q.now : d === SHAPE.END && q.v[SHAPE.NEXT] ? 0 : q.v[d]; q.now = nbHold(was + by * f, d); return [q, q.now]; }); };
    const over = hit(cx, cy, w1, ch, { nbNum: d, cursor: "ns-resize", tip: NBTIP[d] + ". " + (l.length ? "Of " : "For ") + who + ": " + at + (strikes ? ", but it strikes the next chord: " + strikes : "") + (d === SHAPE.NEXT ? ". Click for on or off" : ". Drag up or down" + (nbSemi(d) ? ", with Shift by tenths" : "") + "; double-click for plain")
        + (none ? (nbPress(d) ? ". This instrument hears no pressure" : ". This instrument does not bend") : nbPress(d) && does.heard === 3 ? ". Nothing is mapped to pressure yet" : ""),
      start: () => ({ nb: true, k: null, n: 0 }),
      drag: (q, h) => {
        const n = Math.trunc(upOf(q) / (9 * FW / cv.getBoundingClientRect().width)), by = n - h.n;      // (nine of the window's points a step)
        if (!by || (h.k && h.k.dead)) return;
        if (!h.k) h.k = take();
        h.n = n; set(h.k, d, step(h.k, by));
      },
      click: d === SHAPE.NEXT ? () => { const k = take(), to = k.l[0].v[SHAPE.NEXT] ? 0 : 1; set(k, d, k.l.map((q) => [q, to])); } : null,
      dbl: () => { const k = take(); set(k, d, k.l.map((q) => [q, SHAPE_PLAIN[d]])); }, end: nbLetGo });
    fillr(cx, cy, w1, ch, over ? OFF : PANEL);
    const pad = Math.max(0, (ch - 13) >> 1), mid = (s) => cx + Math.max(0, (w1 - tw(s) + 1) >> 1);
    inFace(SILKF, () => { const s = tw(NBNAME[d]) <= w1 - 2 ? NBNAME[d] : NBLAB[d]; text(mid(s), cy + pad - 1, s, DIM); });      // (that face stands one lower: its five dots, one free, then the value's seven)
    text(mid(at), cy + pad + 6, at, none ? GREY : col);
  }
}
