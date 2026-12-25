// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let barW = 0;
let devRects = [];
let noChance = false;      // while a MIDI effect's body is drawn: its CHANCE is in its tab, not on it
// ---------------------------------------------------------------- the card's tabs: STEP, GEN, TOOLS (mock-up 34)
// STEP is the chosen step's card. GEN and TOOLS work on the page of steps shown, not on one step: no step need be chosen.
const SEQTAB = ["STEP", "GEN", "TOOLS"], SEQTABSAY = ["THE CHOSEN STEP", "THE GENERATOR: A SHAPE OVER THE PAGE'S STEPS", "THE STEP TOOLS"];
const SEQTABW = ["Step: the chosen step's values, a picture each", "Gen: a shape drawn over the page's steps, written to the row shown over the steps", "Tools: rotate, shift, density, reverse, invert and Euclid, over the page shown or the clip's loop"];
// Their scope (the owner's): the page shown, or every page of the clip. One bar beside the tabs, for both
const seqSpan = (G) => ui.seqScope ? [0, Math.max(0, G.len)] : [G.p0, Math.max(0, Math.min(16, G.len - G.p0))];     // the first step and how many
const seqSpanW = (G) => { const pn = Math.max(1, Math.ceil(G.len / 16)); return !ui.seqScope ? "PAGE " + ((G.p0 >> 4) + 1) : pn > 1 ? "ALL " + pn + " PAGES" : "THE CLIP'S ONE PAGE"; };
// GEN. A shape gives every step of the page a place between 0 and 1; LOW and HIGH say what that is in the row shown (a
// velocity, a length, a note ..). What is turned is written at once; a press is one step of undo. A tab or a shape
// chosen writes nothing.
const GENSH = ["RAMP", "WAVE", "STAIR", "RANDOM", "WALK", "EUCLID"];
const GENSHW = ["a line from low to high", "a sine, so many cycles to the page", "flat treads, stepping up", "each step its own draw", "each step a little from the last", "hits spread evenly over the page: the notes in hand go on each"];
const GENR = [[0, 127], [1, 127], [6, 768], [-23, 23], [1, 100], [0, 9], [1, 8], [0, 10]];     // a row's least and most
const GEND = [[-1, -1], [40, 120], [12, 48], [-8, 8], [25, 100], [1, 9], [1, 4], [0, 10]];    // LOW and HIGH at first (the notes': from the page)
const GENPIC = [[1, 2, 4, 5, 7, 9, 10, 12], [6, 10, 12, 10, 6, 2, 1, 2], [1, 1, 5, 5, 8, 8, 12, 12], [7, 3, 11, 4, 9, 2, 10, 6], [6, 7, 9, 8, 6, 5, 7, 8], [1, 0, 0, 1, 0, 1, 0, 0]];
function genOf() {
  const g = ui.gen || (ui.gen = {});
  if (!g.lo) { g.lo = GEND.map((q) => q[0]); g.hi = GEND.map((q) => q[1]); g.shape = 1; g.last = 1; g.empty = false; g.curve = 0; g.cycles = 2; g.phase = 0; g.stairs = 4; g.stride = 20; g.hits = 5; g.rot = 0; g.seed = 1; }
  return g;
}
const genShape = (kind) => { const g = genOf(); return kind === 7 ? 3 : g.shape === 5 && kind !== 0 ? g.last : g.shape; };      // (FN takes RANDOM only; EUCLID is the note row's)
const genRnd = (seed, i) => { let h = (Math.imul(seed | 0, 0x9E3779B1) ^ Math.imul(i + 1, 0x85EBCA6B)) >>> 0; h ^= h >>> 15; h = Math.imul(h, 0x2C1B3C6D); h ^= h >>> 12; h = Math.imul(h, 0x297A2D39); h ^= h >>> 15; return (h >>> 0) / 4294967296; };
function genVals(g, sh, n) {                              // the shape: a place from 0 to 1 for each of the page's n steps
  const out = []; let w = 0.5;
  for (let i = 0; i < n; i++) {
    let v;
    if (sh === 0) v = Math.pow(n > 1 ? i / (n - 1) : 1, Math.pow(4, -g.curve / 100));
    else if (sh === 1) v = 0.5 + 0.5 * Math.sin(2 * Math.PI * g.cycles * (i - g.phase % n) / n);
    else if (sh === 2) v = (Math.floor(i / n * g.cycles * g.stairs + 1e-9) % g.stairs) / (g.stairs - 1);
    else if (sh === 3) v = genRnd(g.seed, i);
    else if (sh === 4) { if (i) { w += (genRnd(g.seed, i) * 2 - 1) * g.stride / 100; if (w < 0) w = -w; if (w > 1) w = 2 - w; w = sqLim(w, 0, 1); } v = w; }
    else { const h = Math.min(g.hits, n); v = ((((i - g.rot) % n + n) % n) * h) % n < h ? 1 : 0; }
    out.push(v);
  }
  return out;
}
function genRange(G, kind) {                              // LOW and HIGH of the row. The notes' are the page's own until a knob is turned
  const g = genOf();
  if (kind || g.lo[0] >= 0) return [g.lo[kind], g.hi[kind]];
  const [s0, sn] = seqSpan(G);
  let lo = 127; for (let s = s0; s < s0 + sn; s++) for (const n of G.D.get(s) || []) lo = Math.min(lo, n[2]);
  if (lo === 127) lo = handOf(G.t)[0][0];
  return [lo, Math.min(127, lo + 12)];
}
const genWord = (kind, v) => kind === 0 ? noteOf(v) : kind === 7 ? SEQFN[v] || "NONE" : seqShort(kind, v);
const genAt = (kind, v, lo, hi) => { const r = lo + v * (hi - lo); return kind === 2 ? Math.max(6, Math.round(r / 6) * 6) : Math.round(r); };
// A press on the generator: what it has sent so far (the page's copy of the clip comes a moment after a command, so a
// value is compared with what was last sent), and the page's notes as they were, which a shape on the note row moves
let genSent = new Map(), genBase = new Map(), genCur = new Map(), genN = -1;
// SET ONLY (the owner's, docs/M0-AUDIT.md 163): of the page or of every page, only the steps where the row shown has a
// value: a note, for NOTE, VEL and LEN; a nudge off the grid; a chance under 100; a condition; a ratchet over 1; a
// function. A value on a step with no note counts. Which steps those are is read as a press begins, so a value turned
// through its rest (a function through NONE) does not drop its step from the press
const genIsSet = (kind, s, ns) => kind <= 2 ? ns.length > 0 : kind === 3 ? (ns.length ? ns.some((n) => n[1] !== 0) : ghostAt(s)[2] !== 0)
  : kind === 4 ? trigAt(s)[0] !== 100 : kind === 5 ? trigAt(s)[1] !== 0 : kind === 6 ? trigAt(s)[2] > 1 : trigAt(s)[3] !== 0;
let genSetAt = new Set(), genOn = false;                  // the steps set as the press began; a press on the generator is on
function genBegin(G) {
  genSent = new Map(); genBase = new Map(); genCur = new Map(); genN = -1; genSetAt = new Set(); genOn = true;
  const D = seqData(G.t, G.c, true), kind = seqKindOf();
  const [s0, sn] = seqSpan(G);
  for (let s = s0; s < s0 + sn; s++) { const ns = D.get(s) || [], ps = ns.map((n) => n[2]); genBase.set(s, ps); genCur.set(s, ps.slice()); if (genIsSet(kind, s, ns)) genSetAt.add(s); }
}
function genWrite(G) {                                    // the shape, written to the row shown
  const { t, c } = G, kind = seqKindOf(), g = genOf(), sh = genShape(kind), [p0, n] = seqSpan(G), kit = tr(t).type === 2;
  if (n < 1) return;
  const D = seqData(t, c, true), vs = genVals(g, sh, n), [lo, hi] = genRange(G, kind);
  const need = (key, v, cur) => { const was = genSent.has(key) ? genSent.get(key) : cur; genSent.set(key, v); return was !== v; };
  let wrote = 0;
  for (let k = 0; k < n; k++) {
    const s = p0 + k, ns = D.get(s) || [], base = genBase.get(s) || [], cur = genCur.get(s) || [];
    if (sh === 5) {                                       // Euclid: the notes in hand on each hit, in place of the page's (a kit: the chosen pad's alone)
      const hand = kit ? [[lastPitch, 100]] : handOf(t), want = vs[k] ? hand.map((q) => q[0]) : [];
      if (vs[k]) wrote++;
      if (want.length === cur.length && want.every((p) => cur.includes(p))) continue;
      if (cur.length) send("w_notedel", t, c, s, kit ? lastPitch : -1);
      if (vs[k]) for (const q of hand) send("w_noteput", t, c, s, q[0], q[1], 0);
      genCur.set(s, want);
    } else if (kind === 0) {                              // the notes: the step's chord moved through the scale, its lowest note to the shape's place
      if (!base.length || kit) continue;
      const want = genAt(0, vs[k], lo, hi), low = Math.min(...base);
      let m = 0, far = 1e9; for (let j = -60; j <= 60; j++) { const d = Math.abs(seqMoved(t, low, j, true) - want); if (d < far) { far = d; m = j; } }
      const to = base.map((p) => seqMoved(t, p, m, true));
      wrote++;
      if (to.some((p) => p < 0 || p > 127)) continue;
      const up = to[0] >= cur[0];
      for (const j of cur.map((_, j) => j).sort((a, b) => up ? cur[b] - cur[a] : cur[a] - cur[b])) if (to[j] !== cur[j] && !cur.includes(to[j])) { send("w_noteedit", t, c, s, cur[j], 2, to[j]); cur[j] = to[j]; }
    } else {
      const v = genAt(kind, vs[k], lo, hi), has = ns.length > 0 || base.length > 0;
      if (ui.seqSetOnly ? !genSetAt.has(s) : !has && !g.empty) continue;
      wrote++;
      if (kind <= 3) {
        const f = [0, 0, 1, 3][kind], at = [0, 3, 4, 1][kind];
        if (has) { for (const q of ns) if (need(kind + ":" + s + ":" + q[2], v, q[at])) send("w_noteedit", t, c, s, q[2], f, v); }
        else if (need(kind + ":" + s, v, ghostAt(s)[kind - 1])) send("w_noteedit", t, c, s, -1, f, v);
      } else if (need(kind + ":" + s, v, trigAt(s)[kind - 4])) send("w_trig", t, c, s, kind - 4, v);
    }
  }
  genN = wrote;
}
function genSay(G) {                                      // a press on the generator is over: what it wrote, in words
  genOn = false;
  if (genN < 0) return;
  const kind = seqKindOf(), sh = genShape(kind), g = genOf(), [lo, hi] = genRange(G, kind), kit = tr(G.t).type === 2, pg = seqSpanW(G), only = !!ui.seqSetOnly && kind > 0;
  if (sh === 5) say("EUCLID ON " + pg + ": " + genN + " HITS, TURNED " + g.rot % Math.max(1, seqSpan(G)[1]) + ". " + (kit ? padLabel(curPad()) : namesSaid(handOf(G.t).map((q) => q[0]), G.t).toUpperCase()) + " ON EACH.");
  else if (!genN) say(kind === 0 && kit ? "A KIT'S PAD HAS ONE NOTE: A SHAPE DOES NOT MOVE IT. EUCLID PLACES IT." : only && kind > 2 ? "NOTHING WRITTEN: " + pg + " HAS NO STEP WITH " + SEQK[kind] + " SET. SET ONLY OFF WRITES THE REST." : "NOTHING WRITTEN: " + pg + " HAS NO STEP WITH A NOTE." + (kind && !only ? " EMPTY TOO WRITES EVERY STEP." : ""));
  else say(GENSH[sh] + " WRITTEN TO " + SEQKN[kind].toUpperCase() + " OF " + genN + (only ? " SET" : "") + (genN > 1 ? " STEPS" : " STEP") + " ON " + pg + ": " + genWord(kind, lo) + " TO " + genWord(kind, hi) + ".");
  genN = -1; keep();
}
function seqGen(x, y, w, h, G) {
  const { t, col } = G, kind = seqKindOf(), g = genOf(), sh = genShape(kind), [f0, n] = seqSpan(G), kit = tr(t).type === 2, x0 = x + 6, y0 = y + 18;
  const nv = (ax, ay, label, value) => { text(ax, ay, label, DIM); text(ax + tw(label) + 5, ay, value, INK); };
  const [lo, hi] = genRange(G, kind), vs = genVals(g, sh, Math.max(1, n));
  // the shapes: six pictures, the one in use lit. EUCLID is the note row's; FN takes RANDOM alone
  nv(x0, y0 + 1, "SHAPE", GENSH[sh]);
  GENSH.forEach((nm, i) => {
    const bx = x0 + (i % 3) * 32, by = y0 + 12 + Math.floor(i / 3) * 26, off = (i === 5 && kind !== 0) || (kind === 7 && i !== 3), on = i === sh;
    const ov = hit(bx, by, 30, 24, off ? { tip: nm + ": " + (i === 5 ? "for the NOTE row only" : "FN takes RANDOM only") } : { tip: nm + ": " + GENSHW[i] + (on ? ". The shape now" : "\n- Click: the shape. Nothing is written until it is turned"),
      click: () => { g.shape = i; if (i !== 5) g.last = i; keep(); say("SHAPE " + nm + ": " + GENSHW[i].toUpperCase() + "."); } });
    fillr(bx, by, 30, 24, off ? PANEL : on ? col : OFF);
    const ink = off ? GREY : on ? PAPER : INK;
    GENPIC[i].forEach((q, j) => { if (i === 5) rect(bx + 4 + j * 3, by + 10, 2, 5, q ? ink : off ? PANEL : GREY); else rect(bx + 4 + j * 3, by + 18 - q, 2, q, ink); });
    if (ov && !off && !on) box(bx, by, 30, 24, INK);
  });
  nv(x0, y0 + 70, "WRITES", SEQK[kind]);
  { const off = kind === 0 || !!ui.seqSetOnly;            // EMPTY TOO: steps with no note take the value as ghost steps. (The notes have no ghost: dark there. Dark too while SET ONLY chooses the steps)
    if (off) { fillr(x0, y0 + 84, 62, 13, PANEL); text(x0 + ((62 - tw("EMPTY TOO")) >> 1), y0 + 87, "EMPTY TOO", GREY); hit(x0, y0 + 84, 62, 13, { tip: kind === 0 ? "Empty too: not for the NOTE row. A shape moves the notes there are; Euclid places notes" : "Empty too: Set Only is on, and chooses the steps: those where " + SEQK[kind] + " has a value" }); }
    else button(x0, y0 + 84, 62, 13, "EMPTY TOO", !!g.empty, { tip: g.empty ? "Empty too is on: steps with no note take the value too, as ghost steps\n- Click: only steps with notes are written" : "Empty too: steps with no note take the value too, as ghost steps\n- Off: only steps with notes are written",
      click: () => { g.empty = !g.empty; keep(); say(g.empty ? "EMPTY TOO ON: STEPS WITH NO NOTE ARE WRITTEN TOO." : "EMPTY TOO OFF: ONLY STEPS WITH NOTES ARE WRITTEN."); } }, col);
    const dOn = sh === 3 || sh === 4, dx = x0 + 68, dy = y0 + 85;
    const ov = hit(dx, dy, 10, 10, dOn ? { tip: "The dice: " + GENSH[sh] + " drawn again, and written", start: () => { genBegin(G); return 0; }, drag: () => {}, click: () => { g.seed = 1 + Math.floor(Math.random() * 1e6); genWrite(G); }, end: () => genSay(G) } : { tip: "The dice: for RANDOM and WALK" });
    const dc = !dOn ? GREY : ov ? INK : col; box(dx, dy, 10, 10, dc);
    for (const [ax, ay] of [[1, 1], [7, 1], [1, 7], [7, 7], [4, 4]]) rect(dx + ax, dy + ay, 2, 2, dc);
  }
  // the four knobs the shape takes; one it does not take is dark
  const K = (label, get, set, a, b, step, word, def) => ({ label, get, set, a, b, step, word, def });
  // (a length is turned by its place among the 44 lengths, as a column and the card's knob are)
  const LOW = kind === 2 ? K("LOW", () => Math.round(lenIx(lo)), (i) => { g.lo[2] = LENS[i]; }, 0, 43, 1, (i) => genWord(2, LENS[i]), 1)
    : K("LOW", () => lo, (v) => { if (!kind && g.lo[0] < 0) g.hi[0] = hi; g.lo[kind] = v; }, GENR[kind][0], GENR[kind][1], 1, (v) => genWord(kind, v), kind ? GEND[kind][0] : lo);
  const HIGH = kind === 2 ? K("HIGH", () => Math.round(lenIx(hi)), (i) => { g.hi[2] = LENS[i]; }, 0, 43, 1, (i) => genWord(2, LENS[i]), 7)
    : K("HIGH", () => hi, (v) => { if (!kind && g.lo[0] < 0) g.lo[0] = lo; g.hi[kind] = v; }, GENR[kind][0], GENR[kind][1], 1, (v) => genWord(kind, v), kind ? GEND[kind][1] : hi);
  const P = (label, key, a, b, def, word = String) => K(label, () => sqLim(g[key], a, b), (v) => { g[key] = v; }, a, b, 1, word, def), nn = Math.max(1, n);
  const CYC = P("CYCLES", "cycles", 1, 8, 2), ks = sh === 0 ? [LOW, HIGH, P("CURVE", "curve", -100, 100, 0), null] : sh === 1 ? [LOW, HIGH, CYC, P("PHASE", "phase", 0, nn - 1, 0)] : sh === 2 ? [LOW, HIGH, P("STAIRS", "stairs", 2, 8, 4), CYC]
    : sh === 3 ? [LOW, HIGH, null, null] : sh === 4 ? [LOW, HIGH, P("STRIDE", "stride", 5, 50, 20, (v) => v + "%"), null] : [P("HITS", "hits", 0, nn, Math.min(5, nn)), P("ROTATE", "rot", 0, nn - 1, 0), null, null];
  const turn = (q, per) => ({ start: () => { genBegin(G); return q.get(); },
    drag: (d, a) => { const nv2 = sqLim(a + Math.round(upOf(d) / per) * q.step, q.a, q.b); if (nv2 !== q.get()) { q.set(nv2); genWrite(G); } },
    end: () => genSay(G), dbl: () => { genBegin(G); q.set(q.def); genWrite(G); genSay(G); } });
  ks.forEach((q, i) => {
    const kx = x0 + 220 + (i % 2) * 44, ky = y0 + 6 + (i >> 1) * 46;
    if (!q) { text(kx + ((40 - tw("-")) >> 1), ky, "-", GREY); knob(kx + 13, ky + 10, 0, GREY); return; }
    const cnt = Math.max(1, (q.b - q.a) / q.step), per = sqLim(110 / cnt, 0.8, 12), v = q.get(), wd = q.word(v);
    hit(kx, ky - 2, 40, 42, { tip: q.label + ": " + wd + "\n- Drag up or right: more. It is written as it turns\n- Double-click: " + q.word(q.def), ...turn(q, per) });
    text(kx + ((40 - tw(q.label)) >> 1), ky, q.label, DIM);
    knob(kx + 13, ky + 10, (v - q.a) / Math.max(1, q.b - q.a), col);
    text(kx + ((40 - tw(wd)) >> 1), ky + 28, wd, INK);
  });
  // the pad: the page's steps as the shape makes them. It is dragged: up and down is HIGH (Euclid: the hits), across the
  // shape's own turn (the wave's phase, the ramp's curve, the stair's stairs, the walk's stride; Euclid: round)
  const px = x0 + 102, py = y0 + 15, pw = 112, ph = 83, eu = sh === 5;
  nv(px, y0 + 1, SEQK[kind], eu ? Math.min(g.hits, n) + " OF " + n : genWord(kind, lo) + " TO " + genWord(kind, hi));
  fillr(px, py, pw, ph, PANEL);
  // (every page: all the clip's steps side by side, as narrow as they must be, the page shown marked white over them)
  const r0 = kind ? GENR[kind][0] : Math.max(0, Math.min(lo, hi) - 12), r1 = kind ? GENR[kind][1] : Math.min(127, Math.max(lo, hi) + 12), wide = n > 16, at = (i) => wide ? px + Math.floor(i * pw / n) : px + i * 7;
  for (let i = 0; i < (wide ? n : 16); i++) {
    const bx = at(i), bw = wide ? Math.max(1, at(i + 1) - bx - (pw / n >= 3 ? 1 : 0)) : 6;
    if (!wide && i % 4 === 0) rect(bx, py - 3, 6, 2, GREY);
    if (wide && i % 16 === 0) rect(bx, py - 3, Math.max(2, at(Math.min(n, i + 16)) - bx - 1), 2, i === G.p0 ? INK : GREY);
    if (i >= n) continue;
    if (eu) fillr(bx, py + (ph >> 1) - 9, bw, 18, vs[i] ? col : OFF);
    else { const val = genAt(kind, vs[i], lo, hi), part = kind === 2 ? (lenIx(val) + 1) / 44 : (val - r0) / Math.max(1, r1 - r0), hh = Math.max(2, Math.round(part * (ph - 6))), st = f0 + i, left = !!ui.seqSetOnly && !(genOn ? genSetAt.has(st) : genIsSet(kind, st, G.D.get(st) || [])); rect(bx, py + ph - 3 - hh, bw, hh, left ? GREY : col); }     // (SET ONLY: a step it leaves is grey)
  }
  const UP = eu ? ks[0] : HIGH, AC = eu ? ks[1] : sh === 1 ? ks[3] : ks[2];
  hit(px, py, pw, ph, { tip: GENSH[sh] + " over " + (ui.seqScope ? "every page" : "the page") + ", on " + SEQK[kind] + "\n- Drag up or down: " + UP.label + "\n" + (AC ? "- Drag across: " + AC.label + "\n" : "") + "- Click: written as it is shown\n- One press is one step of undo",
    start: () => { genBegin(G); return { u: UP.get(), a: AC ? AC.get() : 0 }; },
    drag: (d, k0) => {
      const pu = sqLim(110 / ((UP.b - UP.a) / UP.step), 0.8, 12), nu = sqLim(k0.u + Math.round(-d.dy / pu) * UP.step, UP.a, UP.b);
      let ch = false;
      if (nu !== UP.get()) { UP.set(nu); ch = true; }
      if (AC) { const pa = AC.label === "PHASE" || AC.label === "ROTATE" ? 7 : sqLim(110 / (AC.b - AC.a), 0.8, 12), na = AC.label === "PHASE" || AC.label === "ROTATE" ? ((k0.a + Math.round(d.dx / pa)) % nn + nn) % nn : sqLim(k0.a + Math.round(d.dx / pa), AC.a, AC.b); if (na !== AC.get()) { AC.set(na); ch = true; } }
      if (ch) genWrite(G);
    },
    click: () => genWrite(G), end: () => genSay(G) });
}
// TOOLS: the engine's step tools (STEP_TOOL), over the clip's loop. Each cell: grey the page as it was, the track's
// colour as the tool leaves it. Rotate, shift and reverse move whole steps; invert, density and Euclid work on one row
// of notes: the last note played, or a kit's chosen pad. Dragged as knobs; reverse and invert are a click
let seqTool = null;                                       // a tool held: { id, was: the loop as it was, amt }
function seqTools(x, y, w, h, G) {
  // (every page: the clip's loop, as the engine's tools have it. The page shown: its steps alone, STEP_TOOL's v)
  const { t, c, col, p0 } = G, kit = tr(t).type === 2, Q = clipOf(model, t, c), sc = !!ui.seqScope, a = sc ? clipStart(Q) : p0, n = Math.max(1, sc ? Q.len | 0 : seqSpan(G)[1]), pgv = sc ? 0 : (p0 >> 4) + 1, P = SQS >= 0 ? 60 : kit ? 36 + curPad() : lastPitch, all = kit ? P : -1;     // (a strip's steps: one row, of pitch 60: 244)
  const row = SQS >= 0 ? "THE STEPS" : kit ? padLabel(curPad()) : noteSaid(P, t).toUpperCase(), what = kit ? row : "THE STEPS", where = (sc ? " IN " : " ON PAGE " + pgv + " OF ") + clipName(t, c).toUpperCase() + " OF " + (SQS >= 0 ? SNAME[SQS] : names[t] || ""), over = sc ? "the loop" : "the page";
  const any = new Array(n).fill(0), one = new Array(n).fill(0);
  for (const q of Q.notes || []) { const i = q[0] - a; if (i < 0 || i >= n) continue; if (q[2] === P) one[i] = 1; if (!kit || q[2] === P) any[i] = 1; }
  const cw = Math.min(150, (w - 20) / 3 | 0), ch = Math.min(70, (h - 28) >> 1), cnt = one.reduce((p, q) => p + q, 0), held = (id) => seqTool && seqTool.id === id ? seqTool : null;
  const cell = (i, label, value, tip, o, was, now) => {
    const cx = x + 6 + (i % 3) * (cw + 4), cy = y + 18 + Math.floor(i / 3) * (ch + 4), pw = cw - 10, bw = pw >> 4;
    const ov = hit(cx, cy, cw, ch, { tip, ...o });
    fillr(cx, cy, cw, ch, PANEL); if (ov) box(cx, cy, cw, ch, INK);
    text(cx + 5, cy + 5, label, DIM); if (value !== "") text(cx + 10 + tw(label), cy + 5, value, INK);
    for (let k = 0; k < 16; k++) { const j = p0 + k - a, inl = j >= 0 && j < n; rect(cx + 5 + k * bw, cy + 20, bw - 1, 7, !inl ? WELL : was[j] ? DIM : OFF); rect(cx + 5 + k * bw, cy + 32, bw - 1, 7, !inl ? WELL : now[j] ? col : OFF); }
  };
  const knobTool = (id, per, step) => ({ start: () => { seqTool = { id, was: (id === 1 || id === 2 ? any : one).slice(), amt: 0, v0: cnt }; return 0; },
    drag: (d) => { const k = Math.round(upOf(d) / per), T = seqTool; if (!T || k === T.amt) return; step(k, k - T.amt, T); T.amt = k; },
    end: () => { const T = seqTool; seqTool = null; if (T && T.amt) say((id === 1 ? "ROTATED " + what + " " + Math.abs(T.amt) + (T.amt > 0 ? " RIGHT" : " LEFT") : id === 2 ? "SHIFTED " + what + " " + Math.abs(T.amt) + (T.amt > 0 ? " RIGHT" : " LEFT") : id === 5 ? (T.amt > 0 ? "FILLED IN " : "THINNED OUT ") + row : "SPREAD " + sqLim(T.v0 + T.amt, 0, n) + " NOTES OF " + row + " EVENLY") + where + "."); } });
  const sg = (v) => (v > 0 ? "+" : "") + v, HOW = "\n- Drag up or right: more. Down or left: less\n- Undo puts it back";
  { const T = held(1); cell(0, "ROTATE", sg(T ? T.amt : 0), "Rotate: every step of " + what.toLowerCase() + " later or earlier; what passes an end comes round" + HOW, knobTool(1, 8, (k, dk) => send("w_tool", t, c, 1, all, dk, pgv)), T ? T.was : any, any); }
  { const T = held(2); cell(1, "SHIFT", sg(T ? T.amt : 0), "Shift: every step later or earlier; what passes an end is lost" + HOW, knobTool(2, 8, (k, dk) => send("w_tool", t, c, 2, all, dk, pgv)), T ? T.was : any, any); }
  { const T = held(5); cell(2, "DENSITY", Math.round(cnt * 100 / n) + "%", "Density of " + row + ": the share of " + over + "'s steps that have it\n- Drag up or right: empty steps fill in\n- Down or left: notes thin out\n- Undo puts it back", knobTool(5, 12, (k, dk) => { for (let j = 0; j < Math.abs(dk); j++) send("w_tool", t, c, 5, P, dk > 0 ? 115 : 85, pgv); }), T ? T.was : one, one); }
  cell(3, "REVERSE", "", "Reverse: " + over + " turned round, its last step first\n- Click: it is done\n- Undo puts it back", { click: () => { send("w_tool", t, c, 3, all, 0, pgv); say("REVERSED " + what + where + "."); } }, any, any.slice().reverse());
  cell(4, "INVERT", "", "Invert " + row + ": where it plays it rests, and where it rests it plays\n- Click: it is done\n- Undo puts it back", { click: () => { send("w_tool", t, c, 4, P, 0, pgv); say("INVERTED " + row + where + "."); } }, one, one.map((q) => 1 - q));
  { const T = held(0); cell(5, "EUCLID", String(cnt), "Euclid: so many notes of " + row + " spread evenly over " + over + ", in place of the ones there" + HOW, knobTool(0, 8, (k, dk, T2) => send("w_tool", t, c, 0, P, sqLim(T2.v0 + k, 0, n), pgv)), T ? T.was : one, one); }
}
// The step's card: the chosen step's values as eight pictures, two rows of four, every cell alike: name, value,
// picture. Each picture is its control. Several steps chosen: a change is made on all of them. In the rack the bar
// beside the notes opens and shuts it (seqCardBar); the expanded panel's is always open
function seqCard(x, y, w, h, G) {
  const { t, col, len, D } = G, steps = seqChosen(len), s = !steps.length ? -1 : lockSet.has(lockStep) && lockStep < len ? lockStep : steps[0], one = steps.length === 1, dim = s < 0, ox = OX, kitT = tr(t).type === 2;
  well(x, y, w, h);
  // The top line (mock-up 34): the card's tabs at the left, one bar, pick one; the chosen step at the right end of the same
  // line. What a drag is changing takes the step's place while the hand is on it
  const live = seqLive, tab = SQS >= 0 ? sqLim(ui.seqTab | 0, 1, 2) : sqLim(ui.seqTab | 0, 0, 2), tws = SEQTAB.map((l) => tw(l) + 10), tabW = SQS >= 0 ? tws[1] + tws[2] : tws.reduce((a, b) => a + b, 0);
  if (SQS >= 0) segBar(x + 4, y + 3, tws.slice(1), SEQTAB.slice(1), tab - 1, SEQTABW.slice(1).map((l, i) => l + (i + 1 === tab ? "" : "\n- Click: the card shows it")), (i) => { ui.seqTab = i + 1; keep(); say("THE CARD SHOWS " + SEQTABSAY[i + 1] + "."); }, col);     // (a strip's step has no notes for STEP's card: 244)
  else segBar(x + 4, y + 3, tws, SEQTAB, tab, SEQTABW.map((l, i) => l + (i === tab ? "" : "\n- Click: the card shows it")), (i) => { ui.seqTab = i; keep(); say("THE CARD SHOWS " + SEQTABSAY[i] + "."); }, col);
  const title = live ? "STEP " + (live.s + 1) + "  " + live.label + " " + live.val : dim ? "NO STEP" : one ? "STEP " + (s + 1) : steps.length + " STEPS", rw = tw(title) + 10, tx = x + 4 + tabW;
  if (live || !dim || tab === 0) { fillr(x + w - 4 - rw, y + 3, rw, 11, live ? INK : dim ? OFF : col); text(x + w - 4 - rw + 5, y + 5, title, dim && !live ? DIM : PAPER); }
  if (tab) segBar(tx + 8, y + 3, [tw("PAGE") + 10, tw("ALL") + 10], ["PAGE", "ALL"], ui.seqScope ? 1 : 0,
    ["Page: Gen and Tools work on the page of steps shown" + (ui.seqScope ? "\n- Click: the page shown alone" : ""), "All: Gen and Tools work on every page of the clip" + (ui.seqScope ? "" : "\n- Click: every page") + "\n- Tools: the clip's loop"],
    (i) => { ui.seqScope = i; keep(); say(i ? "GEN AND TOOLS WORK ON EVERY PAGE OF THE CLIP." : "GEN AND TOOLS WORK ON THE PAGE SHOWN."); }, col);
  if (tab === 1) {                                        // SET ONLY, Gen's alone: it narrows the page, or every page, to the steps where the row shown has a value
    const kd = seqKindOf(), bx = tx + 8 + tw("PAGE") + tw("ALL") + 20 + 4, bw = tw("SET ONLY") + 10, on = !!ui.seqSetOnly, eu = genShape(kd) === 5, what = kd <= 2 ? "there is a note" : SEQK[kd] + " has a value";
    if (eu) { fillr(bx, y + 3, bw, 11, PANEL); text(bx + 5, y + 5, "SET ONLY", GREY); hit(bx, y + 3, bw, 11, { tip: "Set Only: not for EUCLID, which places notes" }); }
    else button(bx, y + 3, bw, 11, "SET ONLY", on, { tip: on ? "Set Only is on: Gen writes only the steps where " + what + ", " + (ui.seqScope ? "on every page" : "on the page shown") + "\n- A step with no note counts, if the value is set there\n- Click: off" : "Set Only: Gen writes only the steps where " + what + "\n- Of the page, or of every page: the bar beside it\n- A step with no note counts, if the value is set there",
      click: () => { ui.seqSetOnly = !on; keep(); say(!on ? "SET ONLY ON: GEN WRITES ONLY THE STEPS WHERE " + what.toUpperCase() + "." : "SET ONLY OFF: GEN WRITES " + (genOf().empty && kd ? "EVERY STEP." : "THE STEPS WITH NOTES.")); } }, col);
    return seqGen(x, y, w, h, G);
  }
  if (tab === 2) return seqTools(x, y, w, h, G);
  const ns = dim ? [] : D.get(s) || [], hasN = ns.length > 0, q = dim ? [100, 0, 1, 0, 1, 0] : trigAt(s);
  if (!live) { const hand = handOf(t).map((k) => k[0]), room = w - 4 - rw - 6 - tx - 6 + x, re = x + w - 4 - rw - 6;
    const nm = dim ? "IN HAND  " + (kitT ? padLabel(lastPitch - 36) : hand.length > 1 ? chordOf(hand) : noteOf(hand[0])) : one ? (kitT ? (hasN ? padLabel(lastPitch - 36) : "") : namesOf(ns.map((n) => n[2]))) : steps.map((k) => k + 1).join(" ");
    const cut = fitw(nm, room); if (dim && !kitT && hand.length > 1) { const hw = tw("IN HAND  "); if (hw + htw(chordOf(hand)) <= room) { text(re - hw - htw(chordOf(hand)), y + 5, "IN HAND", DIM); htext(re - htw(chordOf(hand)), y + 4, chordOf(hand), DIM); } } else text(re - tw(cut), y + 5, cut, DIM); }
  const gh = dim || hasN ? [0, 0, 0] : ghostAt(s), gc = fade(col, 0.45);       // an empty step's own values: a ghost step's
  const ink = dim ? GREY : col, v = hasN ? ns[0][3] : gh[0] || 100, ln = hasN ? ns[0][4] : gh[1] || 24, nu = hasN ? ns[0][1] : gh[2], [ch, cv, ra, fv, amt, fl] = q;
  const cwd = (w - 24) >> 2, chh = (h - 28) >> 1, pw = cwd - 10, ph = chh - 22, my0 = ph >> 1, hb = Math.min(15, (ph >> 1) - 5);
  const all = (kind, val) => steps.forEach((k) => seqSet(G, kind, k, val)), who = () => stepsWord(steps), mx = () => mouse.x - ox;
  const told = (kind) => ({ last: null, done() { if (this.last !== null) say(SEQKN[kind > 7 ? 7 : kind].toUpperCase() + (kind === 8 ? " AMOUNT" : "") + " OF " + who() + ": " + seqWord(kind, this.last) + "."); } });
  const cell = (i, label, value, off) => {
    const cx = x + 6 + (i % 4) * (cwd + 4), cy = y + 18 + (i >> 2) * (chh + 4);
    fillr(cx, cy, cwd, chh, PANEL);
    if (label) { text(cx + 5, cy + 4, label, DIM); if (!dim && !off) text(cx + 10 + tw(label), cy + 4, fitw(value, cwd - 14 - tw(label)), INK); }
    return [cx + 5, cy + 18];
  };
  const noNote = "\n- The step has no note: it keeps the value, and a note put there takes it";
  // A picture is turned as a knob is (upOf): from the value it has, `per` pixels a unit, up or right for more; a double-click
  // is its first value. (It was the place under the pointer: the owner asked for a knob's drag)
  const HOW = "\n- Drag up or right: more. Down or left: less";
  const asKnob = (kind, T, v0, per, lo, hi, def, fix = (k) => k) => ({ start: () => v0,
    drag: (d, a) => { const nv = fix(sqLim(a + Math.round(upOf(d) / per), lo, hi)); if (nv !== (T.last === null ? fix(a) : T.last)) { T.last = nv; all(kind, nv); } },
    end: () => T.done(), dbl: () => { const dv = fix(def); all(kind, dv); T.last = dv; T.done(); T.last = null; } });
  { // velocity: a ramp of bars, lit as far as it is loud
    const [px, py] = cell(0, "VEL", String(v), !hasN && !gh[0]), bw = (pw + 1) >> 3, T = told(1);
    for (let i = 0; i < 8; i++) { const hh = Math.round(ph * (i + 2) / 9); rect(px + i * bw, py + ph - hh, bw - 1, hh, (hasN || gh[0]) && (i + 0.5) / 8 <= v / 127 ? (hasN ? ink : gc) : OFF); }
    if (!dim) hit(px, py, pw, ph, { tip: "Velocity of " + who().toLowerCase() + ": " + v + HOW + ", 1 to 127\n- Double-click: 100" + (hasN ? "\n- Every note of the step takes it" : noNote), ...asKnob(1, T, v, 110 / 126, 1, 127, 100) });
  }
  { // length: the note lying across its steps: four of them, and eight, sixteen or 32 as it grows past them
    const [px, py] = cell(1, "LEN", String(+(ln / 24).toFixed(2)), !hasN && !gh[1]), my = py + my0, T = told(2), nb = ln <= 96 ? 4 : ln <= 192 ? 8 : ln <= 384 ? 16 : 32, at = (i) => px + Math.floor(i * pw / nb);
    for (let i = 0; i < nb; i++) fillr(at(i), my - hb, Math.max(1, at(i + 1) - at(i) - 1), 2 * hb, OFF);
    if (hasN || gh[1]) rect(px, my - (hb >> 1), Math.max(2, Math.round(Math.min(768, ln) / 24 * pw / nb) - 1), hb, hasN ? ink : gc);
    if (!dim) hit(px, py, pw, ph, { tip: "Length of " + who().toLowerCase() + ": " + lenWord(ln).toLowerCase() + HOW + ", a quarter of a step to 32 steps\n- By quarters to four steps, then whole steps\n- Double-click: one step" + (hasN ? "" : noNote), ...asKnob(2, T, Math.round(lenIx(ln)), 4, 0, 43, 3, (k) => LENS[k]) });
  }
  { // nudge: the step's line, and the note before or after it
    const [px, py] = cell(2, "NUDGE", (nu > 0 ? "+" : "") + Math.round(nu * 100 / 24) + "%", !hasN && !gh[2]), my = py + my0, cx = px + (pw >> 1), reach = (pw >> 1) - 6, T = told(3);
    fillr(px, my - hb, pw, 2 * hb, OFF); rect(cx, my - hb - 4, 1, 2 * hb + 8, INK);
    if (hasN || gh[2]) rect(cx + Math.round(nu / 23 * reach) - (nu < 0 ? 8 : nu > 0 ? 0 : 4), my - (hb >> 1), 8, hb, hasN ? ink : gc);
    if (!dim) hit(px, py, pw, ph, { tip: "Nudge of " + who().toLowerCase() + ": " + seqWord(3, nu).toLowerCase() + "\n- Drag up or right: later. Down or left: earlier\n- Double-click: on its step" + (hasN ? "" : noNote), ...asKnob(3, T, nu, 110 / 46, -23, 23, 0) });
  }
  { // chance: ten blocks, as many lit as tens in a hundred
    const [px, py] = cell(3, "CHANCE", ch + "%"), bw = Math.floor(pw / 10), x0 = px + ((pw - 10 * bw) >> 1), T = told(4);
    for (let i = 0; i < 10; i++) rect(x0 + i * bw, py + 4, bw - 1, ph - 8, !dim && i < Math.round(ch / 10) ? ink : OFF);
    if (!dim) hit(px, py, pw, ph, { tip: "Chance of " + who().toLowerCase() + ": " + ch + " %" + HOW + ": how often it plays" + (tr(G.t).type === 2 && S.seq[G.t] === 1 ? ". Pads on a step whose own chances add to exactly 100 share one draw: one of them plays each time" : "") + "\n- Double-click: 100 %", ...asKnob(4, T, ch, 110 / 99, 1, 100, 100) });
  }
  { // ratchet: the step cut into its hits
    const [px, py] = cell(4, "RATCH", "X" + ra), T = told(6);
    fillr(px, py + 4, pw, ph - 8, OFF); sqSlices(px + 3, py + 7, pw - 6, ph - 14, dim ? 1 : ra, ink);
    if (!dim) hit(px, py, pw, ph, { tip: "Ratchet of " + who().toLowerCase() + ": " + ra + (ra > 1 ? " hits" : " hit") + HOW + ", one to eight hits in the step\n- Double-click: one hit", ...asKnob(6, T, ra, 12, 1, 8, 1) });
  }
  // condition and function: one grid for both, five across, two rows
  const pit = Math.floor(pw / 5), bs = pit - (pit < 14 ? 1 : 2), gx0 = (pw - 5 * pit + 2) >> 1, gy0 = (ph - 2 * pit + 2) >> 1;
  { const cd = condOf(dim ? 0 : cv), [px, py] = cell(5, "COND", condName(cv)), pp = Math.floor((5 * pit - 1) / 8), rx = px + gx0, ry = py + gy0;
    for (let i = 0; i < 8; i++) {
      const bx = rx + i * pp;
      if (cd.b && i < cd.b) fillr(bx, ry, pp - 1, bs, i === cd.a - 1 ? col : OFF);
      else { fillr(bx, ry, pp - 1, bs, WELL); rect(bx + (pp >> 1) - 1, ry + (bs >> 1) - 1, 2, 2, GREY); }
    }
    const said = (val) => say("CONDITION OF " + who() + ": " + condName(val) + "."), iAt = (ax) => sqLim(Math.floor((ax - ox - rx) / pp), 0, 7);
    if (!dim) hit(rx, ry, 8 * pp, bs, { tip: "Condition of " + who().toLowerCase() + ": " + (cd.b ? "it plays on pass " + cd.a + " of every " + cd.b : condName(cv).toLowerCase()) + "\n- Click a block: it plays on that pass\n- Drag to the row's end: how many passes\n- Click the lit block: none",
      start: () => ({ to: -1 }),
      click: (p) => { const i = iAt(p.x), b2 = cd.b && i < cd.b ? cd.b : Math.max(2, i + 1), val = cd.b && i < cd.b && cd.a === i + 1 ? 0 : condIx(cd.b && i < cd.b ? i + 1 : Math.min(cd.a || i + 1, b2), b2); all(5, val); said(val); },
      drag: (d, k) => { const b2 = Math.max(2, iAt(mouse.x) + 1), val = condIx(Math.min(cd.a || 1, b2), b2); if (val !== k.to) { k.to = val; all(5, val); } },
      end: () => {} });
    SEQCD.forEach((nm, i) => {
      const on = !dim && cd.g === i, bx = rx + i * pit, by = ry + pit, val = on ? 0 : CD_FILL + i * 2;
      sqBlock(bx, by, nm, col, on, false, bs);
      if (!dim) { if (hit(bx, by, bs, bs, { tip: "Condition " + nm + ": " + ["it plays while FILL is held", "it plays if the step before it with a condition played", "it plays if the track before this one played its step", "it plays the first time the clip goes round only"][i] + "\n- Click: sets it. Again: none\n- '!' beside it: its opposite", click: () => { all(5, val); said(val); } }) && !on) box(bx, by, bs, bs, INK); }
    });
    { const on = !dim && cd.neg, bx = rx + 4 * pit, by = ry + pit;
      sqBlock(bx, by, "NOT", col, on, false, bs);
      if (!dim) { if (hit(bx, by, bs, bs, { tip: "NOT: the opposite of FILL, PRE, NEI or 1ST" + (cd.g < 0 ? "\n- Choose one of the four first" : "\n- Click: " + condName(cv ^ 1).toLowerCase()), click: () => { if (cd.g < 0) return say("NOT GOES WITH FILL, PRE, NEI AND 1ST: CHOOSE ONE OF THEM FIRST."); const val = CD_FILL + cd.g * 2 + (cd.neg ? 0 : 1); all(5, val); said(val); } }) && !on) box(bx, by, bs, bs, INK); }
    }
  }
  { const [px, py] = cell(6, "FN", (SEQFN[fv] || "NONE") + (sqTakes(fv) ? " " + amt : ""));
    for (let i = 0; i < 10; i++) {
      const f = i + 1, on = !dim && fv === f, bx = px + gx0 + (i % 5) * pit, by = py + gy0 + Math.floor(i / 5) * pit, T = told(8);
      sqBlock(bx, by, SEQFN[f], col, on, false, bs);
      if (dim) continue;
      const over = hit(bx, by, bs, bs, { tip: "Function " + SEQFN[f] + ": " + ["the clip starts again from its first step", "the steps run backward from here", "the steps run forward from here", "the direction turns round", "a step at random is next", "one of the functions, at random", "the playhead leaps that many steps", "the playhead jumps to that step", "the playhead jumps to that page", "the step is played that many times"][i]
        + "\n- Click: sets it. Again: none" + (sqTakes(f) ? "\n- Drag up or down: its amount" + (on ? ", now " + amt : "") : ""),
        click: () => { const val = on ? 0 : f; all(7, val); say("FUNCTION OF " + who() + ": " + SEQFN[val] + (sqTakes(val) ? " " + amt : "") + "."); },
        ...(sqTakes(f) ? { start: () => ({ a: on ? amt : 1 }), drag: (d, k) => { const a = sqLim(k.a + Math.round(upOf(d) / 6), -32, 32); if (!on && !k.set) { k.set = true; all(7, f); } if (a !== T.last) { T.last = a; all(8, a); } }, end: () => { if (T.last !== null) say(SEQFN[f] + " OF " + who() + ": " + T.last + "."); } } : {}) });
      if (over && !on) box(bx, by, bs, bs, INK);
    }
  }
  { // slide and mute: two switches, a picture each
    const [px, py] = cell(7, "", ""), hw = (pw - 4) >> 1;
    [["SLIDE", 1, 9, 13, "Slide: the note glides into the next one"], ["MUTE", 2, 10, 9, "Mute: the step is kept and does not play"]].forEach(([nm, bit, kind, gw, tip], i) => {
      const bx = px + i * (hw + 4), on = !dim && !!(fl & bit);
      text(bx, py - 14, nm, DIM);
      const over = !dim && hit(bx, py + 4, hw, ph - 8, { tip: tip + "\n- " + who() + ": " + (on ? "on" : "off") + "\n- Click: " + (on ? "off" : "on"), click: () => { all(kind, on ? 0 : 1); say(nm + " OF " + who() + (on ? " OFF." : " ON.")); } });
      fillr(bx, py + 4, hw, ph - 8, on ? col : OFF); sqGlyph(bx + ((hw - gw) >> 1), py + (ph >> 1) - 4, nm, on ? PAPER : dim ? GREY : INK);
      if (over) box(bx, py + 4, hw, ph - 8, INK);
    });
  }
}
// The device in the rack. (x, y): where its picture starts, four in from its frame and under its title bar; h: the frame's height
const seqStepW = () => 304 + 8 + 64 + 2 + SEQBARW + (ui.seqCard ? 2 + 320 : 0) + 8;      // the steps, the notes in hand, the bar, and the card when it is open
function seqCardOpened() { seqShow = true; }
let seqShow = false;                                      // the card has just been opened: the rack moves along so that all of it is seen
const SXK = [2, 3, 4, 5, 7];                             // what a strip's step has: LEN, NUDGE, CHANCE, COND, FN (part 37)
const seqKindOf = () => (SQS >= 0 ? (SXK.includes(ui.sxKind) ? ui.sxKind : 2) : sqLim(ui.seqKind | 0, 0, 7));     // what the SEQ's columns show: a strip's row, or the track's (297)
function drawSeqStep(x, y, h) {
  if (SQS >= 0) {                                       // a strip's (244): its steps and their values, its pages and its direction; no notes in hand, no card
    const G = seqG(), H = Math.max(20, h - 68), kind = seqKindOf(), rx = x + 4;
    seqKinds(rx, y + 1, kind);
    seqTopMarks(rx, y + 13, 19, G);
    seqRow(rx, y + 16, kind, 19, H, { ...G, nums: true, flat: true });
    seqDiceFx(rx, y + 16, 19, H, G);
    seqPages(rx, y + 16 + H + 19, 19, G);
    seqDirs(x + 316, y, G);
    return;
  }
  const G = seqG(), H = Math.max(20, h - 68), kind = seqKindOf(), rx = x + 4;
  if (seqShow) { seqShow = false; const past = x + 397 + 320 + 8 - W; if (past > 0) scrollX += Math.min(past, Math.max(0, x + 316 - 8)); }     // (in a rack too narrow for both, the card is what is shown: steps are chosen under the rack too)
  seqKinds(rx, y + 1, kind);
  if (kind === 0 && tr(G.t).type !== 2) { const k = seqScaleOf(G.t), nm = k.chrom ? "every note: this track is chromatic" : NOTEN[k.root] + " " + (SCALEN[k.sc] || "");
    button(rx + 16 * 19 - 2 - 38, y + 1, 38, 11, "SCALE", !!ui.seqScale, { tip: "Scale Lock is " + (ui.seqScale ? "on: a step dragged up or down moves through " + nm + ", so a chord stays in the scale. Click for semitones" : "off: a step dragged up or down moves by semitones. Click to move through " + nm + " instead"), click: seqScaleFlip }, G.col); }
  seqTopMarks(rx, y + 13, 19, G);
  seqRow(rx, y + 16, kind, 19, H, { ...G, nums: true, flat: true });
  seqDiceFx(rx, y + 16, 19, H, G);                        // the dice held, and every row rolled
  seqPages(rx, y + 16 + H + 19, 19, G);
  seqDirs(x + 316, y, G);
  seqWell(x + 316, y + 15, h - 35, G);
  seqCardBar(x + 382, y, h - 20, G.col);
  if (ui.seqCard) seqCard(x + 397, y, 320, h - 20, G);
}
// EXPAND: the device where the clips were, as QUARTET and JUNE take that room. Left: every row at once. Right: the
// chosen step's card, always open. (The step's locks as lanes come under these rows: board 5, not built yet.)
// The lanes of locks (docs/mockups/32-seq-automation.png), under the rows of the sequencer's large view. A lane is one
// value of one of the track's devices over the clip's steps: a diamond is a lock, on its step, at its value; the
// dotted line is the track's own value, what the knob says; the line in the track's colour is what is heard. It is the
// lock the Move already makes (a step chosen, a knob turned), drawn: one kind of data. A click in the lane puts a lock
// there; a drag moves it, and across paints; a double click takes it off. A lane is added from a list (the last knob
// touched first, then the track's devices and their values); a right-click on its name clears its locks or takes it
// away. A lock plays as the engine plays it, and each lane has its way (the engine's LANE_*): TRIG, as ever, jumps at
// its step and holds until the next note starts; STEP, HOLD and GLIDE play by themselves, whatever the notes do: for
// the step only, until the next lock, or in a line from each lock to the next and round the loop's end. The mixer has
// lanes too: its level, pan and sends, and its mute, which is only ever a lock.
const laneAdd = new Map();                               // the lanes added by hand and still empty, a clip at a time ("t:c" -> ["inst:param"])
const LANEH = 32;
const LANEW = ["TRIG", "STEP", "HOLD", "GLIDE"];        // how a lane's locks play: the engine's LANE_*
const LANEWT = ["Trig, as ever: a lock jumps at its step and holds until the next note starts, then the track's own value again", "Step: it plays by itself. It jumps, holds for its own step only, and goes back. A short stab, whatever the notes do", "Hold: it plays by itself. It jumps and stays until the next lock. The track's own value is not heard while the clip plays", "Glide: it plays by itself, moving in a line from each lock to the next, and from the loop's last round to its first. This is what recording a knob writes"];
const laneQ = (dev, type, param) => (dev && dev.role === "mix" && param === MXBEND ? pbLane(dev) : type ? type.par.get(param) : null);     // (a mute is no lock, only an arranger lane: the owner, 265)
const laneWords = (q, v) => (q.bend ? pbWords(q, v) : wordsOf(CAT, q, v));
// The lane owner's devices, as its lanes read them: a track's, or a return's or the master's, its places and its MIX
// (the lane owner t below 0: docs/M0-AUDIT.md 272). A strip's MIX is a device of the page's own here, worded as
// sxMixType words it, its values where the strip stands now
function laneDevs(t) {
  if (t >= 0) return model.tracks[t].devices || [];
  const s = -1 - t, d = { id: (0xFFFFFF00 + s) >>> 0, role: "smix", at: s, type: -2, p: {} };
  for (const q of stripMix(s).values()) d.p[q.id] = q.v;
  return [...stripPlaces(s).map((P0) => P0.dev), d];
}
function laneType(d) {
  if (!d) return null;
  if (d.role !== "smix") return CAT.byType.get(d.type) || null;
  const y = sxMixType(d.at);
  return { ...y, par: new Map(y.params.map((q) => [q.id, q])) };
}
const laneDevOf = (t, inst) => laneDevs(t).find((d) => d.id >>> 0 === inst >>> 0);
function seqLanes(t, c) {                                // a clip's lanes: every value that has a lock, then the ones added
  if (!model || !CAT) return [];
  const m = new Map(), clip = clipOf(model, t, c), modes = clip.lmodes || [];
  const mode = (inst, param) => { const e = modes.find((e) => e[0] >>> 0 === inst >>> 0 && e[1] === param); return e ? e[2] & 3 : 0; };
  for (const [step, inst, param, v] of clip.locks || []) {
    const dev = laneDevOf(t, inst), type = laneType(dev), q = laneQ(dev, type, param);
    if (!dev || !q) continue;                           // (a lock whose device is gone: kept, and not drawn)
    const k = (inst >>> 0) + ":" + param;
    (m.get(k) || m.set(k, { k, inst: dev.id, param, dev, type, q, mode: mode(inst, param), locks: new Map() }).get(k)).locks.set(step, v);
  }
  for (const k of laneAdd.get(t + ":" + c) || []) {
    if (m.has(k)) continue;
    const [inst, param] = k.split(":").map(Number), dev = laneDevOf(t, inst), type = laneType(dev), q = laneQ(dev, type, param);
    if (q) m.set(k, { k, inst: dev.id, param, dev, type, q, mode: mode(inst, param), locks: new Map() });
  }
  return [...m.values()];
}
const seqLanesH = (t, c, narrow) => 8 + seqLanes(t, c).length * (LANEH + 4 + (narrow ? 13 : 0)) + 15;
const laneN = (q, v) => (q.flip ? 1 - v : q.kind === 0 ? v : q.max > q.min ? (v - q.min) / (q.max - q.min) : 0);      // a value as 0..1 of the lane's height, and back
const laneV = (q, n) => (q.flip ? (n < 0.5 ? 1 : 0) : q.kind === 0 ? sqLim(n, 0, 1) : Math.round(q.min + sqLim(n, 0, 1) * (q.max - q.min)));
// What a lane that plays by itself holds `frac` of the way from step s to the next, as the engine works it out
// (core/model.c, m_lanes_at): the loop is n steps from a. null: nothing, and the track's own value is heard
function laneAt(L, a, n, s, frac) {
  let prev = null, next = null, dp = n + 1, dn = n + 1;
  for (const [ls, v] of L.locks) {
    if (ls < a || ls >= a + n) continue;
    let d = (((s - ls) % n) + n) % n;
    if (d < dp) { dp = d; prev = v; }
    d = d ? n - d : n;
    if (d < dn) { dn = d; next = v; }
  }
  if (prev === null) return null;
  if (L.mode === 1) return dp ? null : prev;
  if (L.mode === 2 || dp + dn === n && L.locks.size === 1) return prev;
  return prev + (next - prev) * (dp + frac) / (dp + dn);
}
const laneDev = (L) => (L.q && L.q.bend ? "PITCH" : L.dev.role === "mix" ? "MIXER" : L.dev.role === "layer" ? padLabel(L.dev.pad | 0) : L.dev.role === "pad" ? padLabel(L.dev.at | 0) : L.dev.role === "strip" ? padLabel(L.dev.at | 0) + " ROUTING" : L.type.name || "");
function laneMenuAdd(x, y, t, c) {                       // ADD A LANE: the last knob touched, then the lane owner's devices, each with its values that a step can lock
  const have = new Set(seqLanes(t, c).map((l) => l.k)), devs = [];
  if (t >= 0) { const L = model.tracks[t].devices; for (const d of [find(L, "mix"), devAt(t, 2), ...[0, 1, 2, 3].map((i) => find(L, "midi", i)), ...[0, 1, 2, 3].map((i) => find(L, "ins", i)), devAt(t, 12)]) if (d && !devs.includes(d)) devs.push(d); }
  else { const L = laneDevs(t); devs.push(L[L.length - 1], ...L.slice(0, -1)); }      // a return's or the master's: its MIX, then its effects in their order (272)
  const add = (d, q) => { const k = (d.id >>> 0) + ":" + q.id, key = t + ":" + c, a = laneAdd.get(key) || laneAdd.set(key, []).get(key); if (!a.includes(k)) a.push(k); say("A LANE FOR " + String(q.name || q.label).toUpperCase() + ". A CLICK IN IT PUTS A LOCK."); };
  const items = [];
  const lastDev = !lastSet ? null : t >= 0 ? (lastSet.t === t ? devAt(t, lastSet.dv) : null) : sxDv(-1 - t, lastSet.dv) ? (lastSet.dv === 51 - t ? devs[0] : (stripPlaces(-1 - t).find((P0) => P0.dv === lastSet.dv) || {}).dev) : null;     // (a strip's knob: its MIX is 52 + s)
  if (lastDev) {
    const d = lastDev, y2 = laneType(d), q = y2 ? y2.par.get(lastSet.id) : null;
    if (q && q.lock && !have.has((d.id >>> 0) + ":" + q.id)) items.push({ label: "THE LAST KNOB: " + (q.name || q.label), tip: "A lane for the value last turned, " + (q.name || q.label) + " of " + y2.name, pick: () => add(d, q) }, { sep: true });
  }
  { const mx = t >= 0 ? find(model.tracks[t].devices, "mix") : null, q = mx && pbLane(mx);      // the track's pitch bend: a lane of its own, on no device (796)
    if (q && !have.has((mx.id >>> 0) + ":" + q.id)) items.push({ label: "BEND", tip: "A lane for the pitch bend of the track, up to " + pbSaid(q.max).toLowerCase() + " either way. With Record on, the pads' left column and a keyboard's pitch wheel are written into it", pick: () => add(mx, q) }); }
  for (const d of devs) {
    const y2 = laneType(d), qs = y2 ? y2.params.filter((q) => q.lock && !have.has((d.id >>> 0) + ":" + q.id)) : [];     // (no MUTE: a mute is no lock, only an arranger lane, the owner's: 265)
    if (!qs.length) continue;
    const nm = d.role === "strip" ? "PAD ROUTING" : d.role === "mix" ? "MIXER" : y2.name;
    items.push({ label: nm, tip: "The values of " + nm + " that a step can lock", pick: () => setTimeout(() => openMenu(x, y, nm, qs.map((q) => ({ label: q.name || q.label, tip: "A lane for " + (q.name || q.label) + " of " + nm, pick: () => add(d, q) }))), 0) });
  }
  if (!items.length) return say("EVERY VALUE THAT A STEP CAN LOCK HAS ITS LANE.");
  openMenu(x, y, "ADD A LANE", items);
}
function seqLane(x, y, cw, G, L, narrow) {               // one lane: the page shown, 16 steps from x
  const { t, c, col, len, play, p0, D } = G, la = clipStart(clipOf(model, t, c)), ln = Math.max(1, clipOf(model, t, c).len | 0), q = L.q, h = LANEH, ox = OX, nm = String(q.name || q.label).toUpperCase(), lab = String(q.label || q.name).toUpperCase(), dn = String(laneDev(L)).toUpperCase(), wid = 16 * cw;
  const ownV = t < 0 ? (t === -3 ? "The master's" : "The return's") + " own value: " : "The track's own value: ";     // (a return's lanes, 272)
  const base = laneN(q, L.dev.p && L.dev.p[q.id] !== undefined ? L.dev.p[q.id] : q.def), yv = (n) => y + h - 3 - Math.round(sqLim(n, 0, 1) * (h - 6));
  const laneMode = (i) => { send("w_lanemode", t, c, L.inst, L.param, i); say(nm + " PLAYS " + LANEW[i] + (i ? ", BY ITSELF." : ", WITH THE NOTES.")); };
  // how its locks play: a bar of four, beside the lane, or over it where there is no room beside
  { const ws = LANEW.map((w) => tw(w) + 8), bw = ws.reduce((a, b) => a + b, 0), bx = narrow ? x + wid - bw - 2 : x + wid + 8, by = narrow ? y : y + ((h - 11) >> 1);
    segBar(bx, by, ws, LANEW, L.mode, LANEWT, laneMode, col);
    if (narrow) y += 13; }
  // its name, and whose it is
  const lx = x - 50, over = hit(lx, y, 48, h, { tip: nm + " of " + dn + ": " + L.locks.size + (L.locks.size === 1 ? " lock" : " locks") + " in this clip. " + ownV + laneWords(q, laneV(q, base)) + "\n- Right-click: clear its locks, or take the lane away",
    menu: () => openMenu(mouse.x, mouse.y, nm, [
      ...LANEW.map((w, i) => ({ label: "PLAYS: " + w, on: L.mode === i, tip: LANEWT[i], pick: () => laneMode(i) })), { sep: true },
      { label: "CLEAR ITS LOCKS", tip: "Take every lock of " + nm + " off this clip. The lane stays", pick: () => { if (!locksOff(t, c, L)) return; const key = t + ":" + c, a = laneAdd.get(key) || laneAdd.set(key, []).get(key); if (!a.includes(L.k)) a.push(L.k); say("THE LOCKS OF " + nm + " ARE CLEARED."); } },
      { label: "TAKE THE LANE AWAY", tip: "The lane goes, and its locks with it", pick: () => { if (!locksOff(t, c, L)) return; const a = laneAdd.get(t + ":" + c); if (a && a.includes(L.k)) a.splice(a.indexOf(L.k), 1); say("THE LANE OF " + nm + " IS TAKEN AWAY."); } }]) });
  text(lx, y + 4, fitw(lab, 48), over ? col : INK); text(lx, y + 14, fitw(dn, 48), DIM);
  // what is heard at a step. TRIG: a lock holds from its step until the next note starts, then the track's own value
  // again. The other three play by themselves (laneAt): heard[k] where step k begins, ends[k] where it ends
  const heard = new Array(16).fill(base), ends = new Array(16).fill(base);
  if (!L.mode) { let v = null;                          // (from the page's start back to the lock that still holds, round the clip's end)
    for (let s0 = p0 - len; s0 < p0 + 16; s0++) { const s = ((s0 % len) + len) % len; if (L.locks.has(s)) v = laneN(q, L.locks.get(s)); else if (D.has(s)) v = null; if (s0 >= p0 && s0 - p0 < 16 && s0 < len) heard[s0 - p0] = ends[s0 - p0] = v === null ? base : v; } }
  else for (let k = 0; k < 16 && p0 + k < len; k++) {
    const v0 = laneAt(L, la, ln, p0 + k, 0), v1 = L.mode === 3 ? laneAt(L, la, ln, p0 + k, 1) : v0;
    heard[k] = v0 === null ? base : laneN(q, v0); ends[k] = v1 === null ? base : laneN(q, v1);
  }
  for (let k = 0; k < 16; k++) {
    const s = p0 + k, sx = x + k * cw;
    if (s >= len) { rect(sx + (cw >> 1) - 1, y + h - 3, 1, 1, GREY); continue; }
    fillr(sx, y, cw - 2, h, s === play ? GREY : WELL);
    const py = yv(heard[k]), pe = yv(ends[k]), pv = k && p0 + k - 1 < len ? yv(ends[k - 1]) : py;
    if (py === pe) {
      if (py < y + h - 2) dith(sx, py, cw - 2, y + h - 2 - py, "d25", col);
      rect(sx, py, cw - 2, 2, col);
    } else for (let px = 0; px < cw - 2; px++) {         // a line across the step
      const pp = Math.round(py + (pe - py) * px / (cw - 3));
      if (pp < y + h - 2) dith(sx + px, pp, 1, y + h - 2 - pp, "d25", col);
      rect(sx + px, pp, 1, 2, col);
    }
    if (Math.abs(py - pv) > 1) rect(sx, Math.min(py, pv), 1, Math.abs(py - pv) + 1, col);
  }
  for (let px = 0; px < wid - 2; px += 4) if (p0 + Math.floor(px / cw) < len && px % cw < cw - 2) rect(x + px, yv(base), 2, 1, DIM);     // the track's own value
  for (const [s, v] of L.locks) {                        // the locks: diamonds
    if (s < p0 || s >= p0 + 16) continue;
    const dx = x + (s - p0) * cw + 1, dy = yv(laneN(q, v)) - 2;
    rect(dx + 2, dy, 1, 5, INK); rect(dx + 1, dy + 1, 3, 3, INK); rect(dx, dy + 2, 5, 1, INK);
  }
  const at = () => { const k = sqLim(Math.floor((mouse.x - ox - x) / cw), 0, 15), s = p0 + k; return s < len ? { s, v: laneV(q, 1 - (mouse.y - y - 3) / (h - 6)) } : null; };
  const hs = mouse.x - ox >= x && mouse.x - ox < x + wid && mouse.y >= y && mouse.y < y + h ? at() : null, hw = hs ? (L.locks.has(hs.s) ? "locked at " + laneWords(q, L.locks.get(hs.s)) : "no lock") : "";
  let last = "";
  const put = () => { const a = at(); if (!a) return; const key = a.s + ":" + a.v; if (key === last) return; last = key; if (send("w_lockput", t, c, a.s, L.inst, L.param, a.v) === false) return; seqLiveSet(a.s, lab, laneWords(q, a.v)); seqLaneSaid = nm + " LOCKED ON STEP " + (a.s + 1) + ": " + laneWords(q, a.v) + "."; };
  hit(x, y, wid, h, { cursor: "crosshair", tip: hs ? nm + " of " + dn + ", step " + (hs.s + 1) + ": " + hw + ". " + ownV + laneWords(q, laneV(q, base)) + "\n- Click: a lock here, at the pointer's height\n- Drag: it moves, and across the steps it paints\n- Double-click: the lock comes off" : "",
    start: () => { send("w_mark", t, c); seqLaneSaid = ""; put(); return 0; },
    drag: () => put(),
    end: () => { if (seqLaneSaid) say(seqLaneSaid); seqLaneSaid = ""; },
    dbl: () => { const a = at(); if (a && L.locks.has(a.s)) { if (send("w_lockdel", t, c, a.s, L.inst, L.param) === false) return; const key = t + ":" + c, ar = laneAdd.get(key) || laneAdd.set(key, []).get(key); if (!ar.includes(L.k)) ar.push(L.k); seqLaneSaid = ""; say("THE LOCK OF " + nm + " ON STEP " + (a.s + 1) + " IS OFF."); } } });
}
let seqLaneSaid = "";
// A return's or the master's CLIP tab, right of its left column: the track's own lanes of locks (seqLane, each with its
// TRIG, STEP, HOLD and GLIDE) in the room a track's note grid has, the clip's pages over them, ADD A LANE under them.
// The wheel moves them up and down when there are more than the room shows (docs/M0-AUDIT.md 272)
let clipLaneTop = 0;
function drawClipLanes(t, c, y0, y1, IW, col) {
  const G = seqG(), x = IW + 56, ws = LANEW.map((w) => tw(w) + 8), bw = ws.reduce((a, b) => a + b, 0);
  let cw = Math.floor((W - x - bw - 16) / 16), narrow = false;
  if (cw < 13) { narrow = true; cw = Math.max(8, Math.floor((W - x - 8) / 16)); }
  cw = Math.min(36, cw);
  seqPages(x, y0 + 5, cw, G);
  // under them the track's lower lanes, as many as the left column's room leaves (drawClip's nlc), of what a return's step has (the design session, 272)
  const nlc = Math.max(1, Math.min(3, Math.floor((y1 - y0 - 65) / 22))), LHs = Array.from({ length: nlc }, (_, i) => laneH(i)), vy = y1 - Math.min(y1 - y0 - 60, LHs.reduce((a, b) => a + b, 0));
  { const V = sxView(-1 - t), n = Math.max(0, Math.min(16, G.len - G.p0));
    drawStepLanes({ t, c, col, IW, vy, nl: nlc, LH: 22, LHs, ox: OX, n, cw, x0: x, left: x, play: G.play - G.p0, step: (i) => G.p0 + i, vel: (i) => (V.steps[4 + (G.p0 + i) * 4] ? 100 : 0), pitch: -1, trigs: V.trigs, kinds: SXLANES }); }
  y1 = vy - 2;
  const ls = seqLanes(t, c), LHh = LANEH + 4 + (narrow ? 13 : 0), top = y0 + 24, fit = Math.max(1, Math.floor((y1 - top - 16) / LHh));
  clipLaneTop = Math.max(0, Math.min(Math.max(0, ls.length - fit), clipLaneTop));
  rect(x - 50, top - 3, 50 + 16 * cw, 1, LINE);
  let yy = top;
  for (let i = clipLaneTop; i < Math.min(ls.length, clipLaneTop + fit); i++) { seqLane(x, yy, cw, G, ls[i], narrow); yy += LHh; }
  const more = ls.length - clipLaneTop - fit;
  if (clipLaneTop > 0 || more > 0) text(x + 16 * cw - 70, y0 + 8 + 14, fitw((clipLaneTop ? clipLaneTop + " ABOVE" : "") + (clipLaneTop && more > 0 ? ", " : "") + (more > 0 ? more + " BELOW" : ""), 70), DIM);
  if (yy + 11 <= y1) button(x - 50, yy, 62, 11, "ADD A LANE", false, { tip: "A lane: one value of " + SNAME[-1 - t].toLowerCase() + " over the clip's steps, its locks drawn as diamonds. Choose the value from a list: the last knob touched first, then its MIX and its effects", click: () => laneMenuAdd(OX + x + 16, yy - 4, t, c) }, col);
  if (!ls.length && yy + 24 <= y1) text(x + 20, yy + 2, "NO LOCKS YET: ADD A LANE, THEN CLICK A STEP IN IT.", DIM);
  if (ls.length > fit) hits.push({ x: OX + IW, y: top, w: W - IW, h: y1 - top, wheel: (dx, dy) => { clipLaneTop += dy > 0 ? 1 : -1; } });
}
// The marks over the columns of the large view (the owner's): every step is one colour, and a bar two pixels high over a
// column says what it is: grey over the first step of each four, bright over a chosen step. No box round a chosen
// step's cells, no lighter cells
function seqTopMarks(x, y, cw, G) {
  for (let k = 0; k < 16; k++) {
    const s = G.p0 + k;
    if (s >= G.len) continue;
    if (lockSet.has(s)) rect(x + k * cw, y, cw - 2, 2, INK); else if (k % 4 === 0) rect(x + k * cw, y, cw - 2, 2, GREY);
  }
}
function seqLanesDraw(x, y, cw, G, narrow) {             // the lanes, and under them the way to another; x: where the steps start
  const ls = seqLanes(G.t, G.c), ox = OX;
  rect(x - 50, y + 2, 50 + 16 * cw, 1, LINE);
  if (ls.length && !narrow) seqTopMarks(x, y + 4, cw, G);
  let yy = y + 8;
  for (const L of ls) { seqLane(x, yy, cw, G, L, narrow); yy += LANEH + 4 + (narrow ? 13 : 0); }
  button(x - 50, yy, 62, 11, "ADD A LANE", false, { tip: "A lane: one value of one of the track's devices over the clip's steps, its locks drawn as diamonds. Choose the value from a list: the last knob touched first, then the track's devices", click: () => laneMenuAdd(ox + x + 16, yy - 4, G.t, G.c) }, G.col);
}
const SEQBIGH = [40, 20, 20, 20, 20, 14, 14, 14];
const seqBigRows = () => 8 + SEQBIGH.reduce((a, b) => a + b + 2, 0) + 14 + 5 + 15 + 4;     // (8: room over the rows for the columns' marks)
const seqBigNarrow = (Wd) => Wd < 64 + 16 * 22 + 8 + 300;      // no room for the card beside the rows: it goes under them
const seqBigTall = () => SQS >= 0 ? seqBigRows() + (seqBigNarrow(FW - TOPX - 16) ? 4 + 136 : 0) : seqBigRows() + seqLanesH(sel.t, sel.c, seqBigNarrow(FW - TOPX - 16)) + (seqBigNarrow(FW - TOPX - 16) ? 4 + 136 : 0);
function drawSeqBig(x, top, Wd) { inFace(SILKF, () => {
  if (SQS >= 0) {                                       // a strip's (244): its five rows, its pages, the card's GEN and TOOLS; its lanes are the CLIP tab's
    const G = seqG(), narrow = seqBigNarrow(Wd), cw = narrow ? sqLim(Math.floor((Wd - 66) / 16), 13, 22) : sqLim(Math.floor((Wd - 64 - 8 - 420) / 16), 22, 36), rx = x + 64, hh = seqBigRows();
    let yy = top + 8;
    seqTopMarks(rx, top + 4, cw, G);
    for (const k of SXK) { const H = k === 2 ? 40 : 26; seqDiceBtn(x + 3, yy + ((H - 10) >> 1), G.col, G, k, true); text(x + 16, yy + ((H - 5) >> 1) - 1, SEQK[k], DIM); seqRow(rx, yy, k, cw, H, { ...G, nums: k === 7, big: true }); yy += H + 2; }
    seqDiceFx(rx, top + 8, cw, yy - 2 - top - 8, G);
    seqPages(rx, yy + 14 + 3, cw, G);
    const cx = rx + 16 * cw + 8;
    if (narrow) seqCard(x + 2, top + hh, Math.min(560, Wd - 4), 136, G); else seqCard(cx, top + 4, Math.min(560, x + Wd - cx - 2), hh - 8, G);
    return;
  }
  const G = seqG(), narrow = seqBigNarrow(Wd), cw = narrow ? sqLim(Math.floor((Wd - 66) / 16), 13, 22) : sqLim(Math.floor((Wd - 64 - 8 - 420) / 16), 22, 36), rx = x + 64, hh = seqBigRows(), lh = seqLanesH(G.t, G.c, narrow);
  let yy = top + 8;
  seqTopMarks(rx, top + 4, cw, G);
  let fnY = yy;                                          // where the FN row begins: a roll that leaves FN stops above it
  SEQBIGH.forEach((H, k) => { if (k === 7) fnY = yy; seqDiceBtn(x + 3, yy + ((H - 10) >> 1), G.col, G, k, true); text(x + 16, yy + ((H - 5) >> 1) - 1, SEQK[k], DIM); seqRow(rx, yy, k, cw, H, { ...G, nums: k === 7, big: true }); yy += H + 2; });      // (a row's own dice: a click rolls that row, a hold every row)
  seqDiceFx(rx, top + 8, cw, ((seqCharge() >= 0 ? seqDice.charge.fn : seqDice.fn) ? yy : fnY) - 2 - top - 8, G);     // the dice held, and every row rolled: over all the rows it takes
  seqPages(rx, yy + 14 + 3, cw, G);
  seqLanesDraw(rx, top + hh - 2, cw, G, narrow);
  const cx = rx + 16 * cw + 8;
  if (narrow) seqCard(x + 2, top + hh + lh, Math.min(560, Wd - 4), 136, G); else seqCard(cx, top + 4, Math.min(560, x + Wd - cx - 2), hh - 8, G);
}); }
const seqHead = () => { if (SQS >= 0) { const G = seqG(), pn = Math.max(1, Math.ceil(G.len / 16)); return SNAME[SQS] + ", " + sclipName(SQS, G.c).toUpperCase() + ", PAGE " + ((G.p0 >> 4) + 1) + " OF " + pn + (lockSet.size ? ", " + lockWords() + " CHOSEN" : ""); }
  const len = S.steps[0] | S.steps[1] << 8, pages = Math.max(1, Math.ceil(len / 16)); return clipName(sel.t, sel.c).toUpperCase() + ", PAGE " + (stepPg + 1) + " OF " + pages + (lockSet.size ? ", " + lockWords() + " CHOSEN" : ""); };
// the chosen clip's steps, always under the devices: click one to turn it on or off; click its tab to choose it,
// and every knob above then locks its value on that step
let kitPads = [];
function stepsPads(kit) { kitPads = kit; }              // the chosen kit's pads, as this frame read them, for the steps' marks
// A strip's sixteen steps under its devices, as a track's (part 37; docs/M0-AUDIT.md 244): a click puts a step on or
// off; a hold or the tab under it chooses it, and a knob of the strip turned is locked there. On: the strip's colour;
// the playhead white; a step with locks a mark on its tab
const sxClipNote = (st, s) => (sclipOf(st, sselOf(st)).notes || []).find((n) => n[0] === s);
// The sixteen steps under the devices: the lane owner's, the chosen track's or a strip's while one is shown, by one code
// (part 37; 244; one copy since 268: a strip's steps were drawn by a second one)
function drawStrip() {
  const isx = showMaster && strip >= 0, G = isx ? seqG() : null, V = isx ? sxView(strip) : S, T = isx ? tr(-1 - strip) : tr(sel.t), c = isx ? SCOL[strip] : tcol(sel.t);
  const len = isx ? G.len : S.steps[0] | S.steps[1] << 8, play = isx ? G.play : T.clip === sel.c ? T.step : -1, y = STRIPY, x0 = 62, cw = Math.max(24, Math.min(64, Math.floor((W - x0 - 2) / 16)));
  const pads = kitPads, kit = !isx && T.type === 2, row = Math.max(0, Math.min(NPAD - 1, lastPitch - 36)), pg = stepPage(len, play), p0 = pg * 16, pages = Math.ceil(len / 16);
  const lt = loT(), lc = loC(), sxIds = isx ? new Set(sxDevs(strip).map((d) => d.id >>> 0)) : null;
  const unres = (st) => (isx ? (clipOf(model, lt, lc).locks || []).filter((l) => l[0] === st && !sxIds.has(l[1] >>> 0)).length : S.unres[st]);     // a lock whose device has gone: a strip's by its own devices
  rect(0, y, W, 1, LINE);
  if (!isx && T.type === 3) { text(4, y + 11, fitw(W >= 640 ? "AN AUDIO TRACK. ITS CLIPS ARE SOUND: NO STEPS, NO NOTES. THE CLIP TAB SHOWS THE CHOSEN CLIP'S SOUND LARGE." : "AN AUDIO TRACK: ITS CLIPS ARE SOUND. NO STEPS, NO NOTES.", W - 8), DIM); return; }
  if (lockStep >= 0) {
    const lost = !model ? [] : isx ? Array(unres(lockStep)).fill(0) : locksOf(CAT, model.tracks[sel.t], clipOf(model, sel.t, sel.c)).filter((l) => l.step === lockStep && !l.dev);
    text(4, y + 5, lockSet.size > 1 ? lockSet.size + " STEPS" : "S" + (lockStep + 1) + " LOCK", c);
    button(4, y + 15, 52, 11, "UNLOCK", false, { tip: "Take every lock off " + lockWords().toLowerCase() + (lost.length ? ", the " + lost.length + " on a device that is gone too" : ""),
      click: () => { if (isx) { send("w_mark", lt, lc); for (const st of lockSet.size ? lockSet : [lockStep]) send("w_lockdel", lt, lc, st, 0, -1); say("EVERY LOCK TAKEN OFF " + lockWords() + "."); } else send("w_unlock", sel.t, -1); } });     // (a strip's: off its own clip's steps, 268)
  } else if (pages > 1) {                               // a clip longer than a bar: which bar the steps are, and the way to the others
    text(4, y + 5, isx ? SNAME[strip].slice(0, 9) : fitw(clipWord(sel.t, sel.c), x0 - 8), isx ? c : INK);
    const go = (d) => { pageTo(Math.max(0, Math.min(pages - 1, pg + d))); }, lab = (pg + 1) + "/" + pages;
    hbtn(4, y + 15, 11, "<", { tip: "The bar before. The steps stop following the playhead", click: () => go(-1) });
    hbtn(45, y + 15, 11, ">", { tip: "The next bar. The steps stop following the playhead", click: () => go(1) });
    const ov = hit(16, y + 15, 28, 11, { tip: "Bar " + (pg + 1) + " of " + pages + " is shown" + (pgFollow ? ", following the playhead. Click to stay on this bar" : ". Click to follow the playhead again"), click: () => { followFlip(); } });
    text(16 + ((28 - tw(lab)) >> 1), y + 17, lab, ov ? INK : pgFollow ? c : DIM);
  } else if (isx) { text(4, y + 5, SNAME[strip].slice(0, 9), c); text(4, y + 16, sclipName(strip, lc).slice(0, 9), DIM); }      // (a strip's name, its clip's)
  else { text(4, y + 5, fitw(clipWord(sel.t, sel.c), x0 - 8)); if (kit) text(4, y + 16, padLabel(row).slice(0, 9)); else { const hd = handOf(sel.t).map((q) => q[0]); g.save(); g.beginPath(); g.rect(0, y, x0 - 4, 30); g.clip(); htext(4, y + 16, hd.length > 1 ? chordOf(hd) : noteOf(hd[0]), c); g.restore(); } }     // the notes in hand, named where 'STEPS' was (docs/mockups/28-seq-step-chords.png)
  if (!isx && S.seq[sel.t] === 2) { const m = "TUMBLE PLAYS THIS CLIP'S POLYGON. ITS STEPS REST.", mx = x0 + ((16 * cw - 2 - tw(m)) >> 1); dith(x0, y + 3, 16 * cw - 2, 24, "d12"); rect(mx - 6, y + 9, tw(m) + 12, 11, PAPER); text(mx, y + 11, m); return; }
  for (let k = 0; k < 16; k++) {
    const s = p0 + k, sx = x0 + k * cw, o = 4 + s * 4, dead = s >= len, on = !dead && (kit ? padAt16(row, s) : V.steps[o]), locks = dead ? 0 : V.steps[o + 3], me = lockSet.has(s), gone = dead ? 0 : unres(s);
    if (dead) { dith(sx, y + 3, cw - 2, 24, "d12"); continue; }
    const pick = isx ? (add) => seqPick(s, add === true) : (add) => { lockPick(s, add === true); send("w_lockstep", sel.c, lockStep); if (lockSet.size > 1) say(lockWords() + " CHOSEN: A VALUE TURNED IS LOCKED ON EACH. ESCAPE LETS GO."); };
    const sn = on && !isx ? seqData(sel.t, sel.c).get(s) || [] : [];
    const over = hit(sx, y + 3, cw - 2, 16, { tip: (isx ? "Step " + (s + 1) + " of " + SNAME[strip].toLowerCase() + ": " + (on ? "on" : "off") + (locks ? ", " + locks + (locks > 1 ? " locks" : " lock") : "") + "\n- Click: " + (on ? "off, its values and locks with it" : "on: its locks play for its length") + "\n- Hold: choose it. A knob of " + SNAME[strip].toLowerCase() + " turned is locked there\n- Right-click: menu" : "Step " + (s + 1) + ": " + (on ? (kit ? padLabel(row) : namesSaid(sn.map((n) => n[2]))) : "empty") + (isx ? "" : bkStepWords(sel.t, sel.c, s)) + "\n- Click: " + (on ? (kit ? "clear it, the pad's locks too" : "clear it, its values and locks too") : "the notes in hand go in") + (kit ? "" : ". Keys held: those")
        + "\n- Hold: choose it. A key then adds or takes out its note\n- Right-click: menu"),
      click: () => { if (mods.shift || mods.cmd) pick(true); else stepClick(s); }, hold: () => pick(false), sweep: () => pick(true), menu: () => stepMenu(s) });
    const goneWords = gone ? ". " + gone + (gone > 1 ? " are" : " is") + " unresolved: " + (gone > 1 ? "their" : "its") + " device is gone. Undo brings it back" : "";
    const overTab = hit(sx, y + 19, cw - 2, 8, { tip: (me ? "Step " + (s + 1) + " is chosen: knobs lock on it. Click to let go" : "Choose step " + (s + 1) + " to lock knobs on it" + (locks ? ". It has " + locks + (locks > 1 ? " locks" : " lock") : "")) + goneWords,
      click: () => pick(mods.shift || mods.cmd), sweep: () => pick(true) });
    fillr(sx, y + 3, cw - 2, 15, on ? (s === play ? INK : c) : s === play ? DIM : k % 4 ? OFF : GREY);     // a block a step: its track's colour when on, white as the playhead passes
    if (me || over) box(sx, y + 3, cw - 2, 15, INK);
    text(sx + 3, y + 7, k + 1, on || s === play ? PAPER : k % 4 ? DIM : INK);
    const sg = !isx && bkStepSign(sel.t, sel.c, s, sx + Math.min(cw - 10, Math.max((cw - 9) >> 1, tw(String(k + 1)) + 5)), y + 7, on || s === play);      // what a BRACKISH's step does to its sound, or a BAD RECEPTION's (757, 808)
    if (!kit && sn.length > 1 && !(sg && cw < 36)) for (let i = 0; i < sn.length; i++) rect(sx + cw - 6, y + (sn.length > 4 ? 17 - i * 2 : 12 - i * 3), 2, sn.length > 4 ? 1 : 2, PAPER);     // a chord: a mark a note
    fillr(sx, y + 20, cw - 2, 7, me ? INK : overTab ? GREY : WELL);      // under it, the tab that chooses the step for locking
    if (locks > gone) { const dx = sx + ((cw - 2) >> 1) - 2; rect(dx + 2, y + 21, 1, 5, me ? PAPER : INK); rect(dx + 1, y + 22, 3, 3, me ? PAPER : INK); rect(dx, y + 23, 5, 1, me ? PAPER : INK); }     // a lock: a white diamond
    if (gone) { rect(sx + cw - 8, y + 21, 5, 5, me ? PAPER : REC); rect(sx + cw - 6, y + 22, 1, 2, me ? c : PAPER); rect(sx + cw - 6, y + 25, 1, 1, me ? c : PAPER); }     // a warning mark: a lock that has lost its device
  }
}
// The drum rack: a kit's instrument, standing on its own. Sixteen pads in a grid, the lowest at the bottom left as on
// the Move; each holds a drum sampler or a drum synth. Press a pad to hear it and choose it: its device is shown beside
// the rack, where it is swapped and shaped. A drum or a sample dragged from the browser onto a pad lands on that pad.
// A kit's pads light as they sound. The engine counts each pad's strikes (S.lanes, the last of a lane's eight numbers),
// so it does not matter what played the pad: its sequencer, TUMBLE, another track's notes, a MIDI keyboard.
let padSeen = { t: -1, n: new Uint8Array(NPAD) }, padAt = new Float64Array(NPAD);
function padWatch() {
  const L = S.lanes;
  if (!L || L.length < NPAD * 8) return;
  const fresh = padSeen.t !== sel.t;                    // another track chosen: its counts are where it stands, not strikes
  for (let l = 0; l < NPAD; l++) { const n = L[l * 8 + 7]; if (!fresh && n !== padSeen.n[l]) padAt[l] = performance.now(); padSeen.n[l] = n; }
  if (fresh) { padSeen.t = sel.t; padAt.fill(0); }
}
function padRectsNone() { padRects = []; }
let padRects = [], rackBank = 0, rackSeen = -1, bankWait = { b: -1, t: 0 };
const CMDKEY = /Mac|iPhone|iPad/.test(navigator.platform || "") ? "Cmd" : "Ctrl";
// A pad let go over another: the two change places, so one let go over an empty pad has moved; with Alt held the other
// becomes a copy of it (as Live's Drum Rack does both). The sounds this page keeps for pads go the same way, in send().
function padDrop(t, from) {
  const r = padRects.find((q) => mouse.x >= q.x && mouse.x < q.x + q.w && mouse.y >= q.y && mouse.y < q.y + q.h);
  if (!r || r.l === from) return;
  const to = r.l, a = padLabel(from), was = kit[to] && !kit[to].empty ? padLabel(to) : "";
  if (cmdHeld) {                                        // with Cmd or Ctrl held: everything the carried pad holds becomes more layers of this one (docs/M0-AUDIT.md 84)
    const src = laysOf(t, from).filter(layFull).length, tgt = laysOf(t, to), have = tgt.length === 1 && !layFull(tgt[0]) ? 0 : tgt.length, fit = Math.min(src, NLAY - have);
    if (!src) return say("PAD " + (from + 1) + " HOLDS NOTHING TO ADD.");
    if (fit <= 0) return say("PAD " + (to + 1) + " HOLDS EIGHT LAYERS, WHICH IS ALL A PAD HOLDS.");
    send("w_padstack", t, from, to); ui.lay = true; keep();
    say("PAD " + (from + 1) + " " + a + " ADDED TO PAD " + (to + 1) + (was ? " " + was : "") + ": " + fit + (fit === 1 ? " LAYER" : " LAYERS") + " MORE, " + (have + fit) + " IN ALL" + (fit < src ? ". " + (src - fit) + " FOUND NO ROOM" : "") + ". PAD " + (from + 1) + " STAYS AS IT WAS. THIS CANNOT BE UNDONE.");
    noteIs(36 + to); send("w_padsel", t, to);
    return;
  }
  if (altHeld) { send("w_padcopy", t, from, to); say("PAD " + (from + 1) + " " + a + " COPIED TO PAD " + (to + 1) + (was ? ", IN PLACE OF " + was + ". UNDO BRINGS IT BACK" : "") + "."); }
  else { send("w_padswap", t, from, to); say(was ? "PAD " + (from + 1) + " " + a + " AND PAD " + (to + 1) + " " + was + " CHANGED PLACES." : a + " MOVED TO PAD " + (to + 1) + "."); }
  noteIs(36 + to); send("w_padsel", t, to);
}
// A pad baked (docs/M0-AUDIT.md 84, 85): the engine strikes it once, writes down what sounds, and puts that one
// sound on the pad in place of its layers. BAKE is the pad by itself; BAKE + FX is everything that sounds, through the
// track's effects, the returns and the master's. It takes as long as the sound lasts. A window asks how: how hard the
// pad is struck, one channel or two, and with the effects how long a tail is kept. It is a step of undo.
let padBaking = null;                                   // { t, pad, fx, was, ats, at, name }
// A question before a change that is more than it looks (7.4): a box over everything, its words, and two buttons.
// { title, words, yes, no, go }. Escape or a click away is NO
let askBox = null;
function askLetGo() { askBox = null; }
function ask(title, words, yes, go) { askBox = { title, words, yes, no: "CANCEL", go }; say(words + " PRESS " + yes + " OR " + askBox.no + "."); }
function drawAskBox() {
  const q = askBox, w = 220, lines = wrapWords(q.words, w - 8), h = 14 + lines.length * 9 + 20, x = (FW - w) >> 1, y = Math.max(SY, (H - STAT - h) >> 1), c = tcol(sel.t);
  const no = () => { askBox = null; say("NOT DONE."); };
  hit(0, 0, FW, H, { tip: "Click away: " + q.no.toLowerCase() + ", nothing changes", click: no });
  panel(x - 2, y - 2, w + 4, h + 4, c); fillr(x, y, w, 11, c); text(x + 4, y + 2, fitw(q.title, w - 8), PAPER);
  hit(x, y + 11, w, h - 11, { tip: q.words });
  lines.forEach((ln, i) => text(x + 4, y + 15 + i * 9, ln, INK));
  const by = y + h - 15;
  button(x + w - 4 - 50, by, 50, 12, q.no, false, { tip: "Nothing changes. Escape does the same", click: no });
  button(x + w - 4 - 50 - 4 - 60, by, 60, 12, q.yes, true, { tip: q.words, click: () => { askBox = null; q.go(); } }, c);
}
function bakeLetGo() { bakeWin = null; }
let bakeWin = null;                                     // { t, pad }: the window is open for that pad
const bakeOpt = { fx: false, vel: 100, stereo: true, tail: -1, fresh: false };       // what was chosen last: kept while the page is open. tail: seconds, under 0 until it is silent
const BAKE_TAIL_S = 10;
const padSig = (t, pad) => JSON.stringify(laysOf(t, pad).map((d) => (d ? [d.id, d.type, d.path] : 0)));
function padBake(t, pad, o = bakeOpt) {
  if (padBaking) return say("A PAD IS BEING BAKED ALREADY: WAIT FOR IT.");
  if (o.fx && S.state[0] > 0) return say("STOP THE TRANSPORT FIRST: BAKE + FX WRITES DOWN EVERYTHING THAT SOUNDS.");
  const name = padLabel(pad), vel = Math.max(1, Math.min(127, Math.round(o.vel))), dest = o.fresh ? kit.findIndex((k, i) => i < NPAD && (!k || k.empty)) : -1;
  if (o.fresh && dest < 0) return say("NO PAD IS FREE TO TAKE THE BAKED SOUND: EVERY PAD HOLDS SOMETHING.");
  padBaking = { t, pad, dest, fx: o.fx, name, was: padSig(t, dest < 0 ? pad : dest), ats: dest < 0 ? laysOf(t, pad).filter(Boolean).map((d) => d.at) : [], at: performance.now() };
  send("w_padbake", t, pad, o.fx ? 1 : 0, vel + (o.stereo ? 256 : 0) + (o.fresh ? 512 : 0), o.fx ? o.tail : -1);
  say("BAKING PAD " + (pad + 1) + " " + name + (o.fx ? " THROUGH EVERY EFFECT" : "") + ", STRUCK AT " + vel + ", " + (o.stereo ? "STEREO" : "MONO") + (dest < 0 ? "" : ", ONTO PAD " + (dest + 1)) + ": IT PLAYS ONCE, AND IS WRITTEN DOWN.");
}
function padBakeWatch() {                               // the baked sound has arrived on its pad, or never came (a refusal is said in the engine's own words)
  const q = padBaking;
  padsResync();
  if (!q || !model) return;
  const to = q.dest < 0 ? q.pad : q.dest;
  if (padSig(q.t, to) === q.was) { if (performance.now() - q.at > 50000) { padBaking = null; say("PAD " + (q.pad + 1) + " WAS NOT BAKED."); } return; }
  padBaking = null;
  q.ats.forEach((s) => userSamples.delete(q.t + ":" + s));
  keepSamples(); keepSoon();
  if (!engine) node.port.postMessage({ sound: { t: q.t, slot: to } });      // with the engine in this page the new sound is fetched, since nothing else holds it
  if (q.dest >= 0) { if (q.t === sel.t) { rackBank = q.dest >> 4; noteIs(36 + q.dest); send("w_padsel", q.t, q.dest); } return say("PAD " + (q.pad + 1) + " " + q.name + " BAKED ONTO PAD " + (q.dest + 1) + (q.fx ? " WITH ITS EFFECTS: THAT PAD GOES PAST THE TRACK'S EFFECTS" : "") + ". PAD " + (q.pad + 1) + " IS AS IT WAS. UNDO EMPTIES PAD " + (q.dest + 1) + " AGAIN."); }
  if (q.t === sel.t && q.pad === curPad()) layChoose(q.t, q.pad, 0);
  say("PAD " + (q.pad + 1) + " " + q.name + " BAKED" + (q.fx ? " WITH ITS EFFECTS: IT GOES PAST THE TRACK'S EFFECTS NOW" : "") + ". IT IS ONE SOUND NOW, IN A SAMPLER. UNDO BRINGS BACK WHAT IT HELD.");
}
// Undo or redo may have put a kit's pads back as they were (a bake, a pad moved, copied or emptied: docs/M0-AUDIT.md
// 85, 87), or a place of any track the sound it had before one was loaded or grabbed into it (docs/M0-AUDIT.md 132). With the engine in this page the engine holds those sounds and this page's own copies no longer match,
// so a moment later they are made to: every sound of a kit that is the page's is fetched again, and a copy kept for a
// place that holds no such sound now is let go.
let resyncAt = 0;
function resyncSoon(ms = 300) { resyncAt = performance.now() + ms; }
function padsResync() {
  if (!resyncAt || performance.now() < resyncAt || !model) return;
  resyncAt = 0;
  if (engine) return;
  model.tracks.forEach((T, t) => {
    if ((T.type !== 2 && T.type !== 3 && !smpLike(T) && !radioT(T)) || !T.devices) return;
    const src = smpLike(T) ? find(T.devices, "src") : null;
    const mine = T.type === 0 ? new Set(poolOf(T).map((r, k) => /^page:/.test(r) ? k : -1).filter((k) => k >= 0))      // an ELASTICAT's sixteen, a radio's kept sounds
      : T.type === 3 ? new Set((T.sounds || []).map((r, k) => /^page:/.test(r || "") ? k : -1).filter((k) => k >= 0))    // an audio track's sixteen (docs/M0-AUDIT.md 132)
      : smpLike(T) ? new Set(src && /^page:/.test(src.path || "") ? [0] : [])
      : new Set(T.devices.filter((d) => (d.role === "pad" || d.role === "layer") && d.at != null && /^page:/.test(d.path || "")).map((d) => d.at));
    for (const q of [...userSamples.values()]) if (q.t === t && !mine.has(q.slot)) userSamples.delete(t + ":" + q.slot);
    mine.forEach((slot) => node.port.postMessage({ sound: { t, slot } }));
  });
  keepSamples(); keepSoon();
}
// The project's colours, as the Move names and lights them (core/ctl.c, FD_PROJ_RGB)
const PROJ_COL = ["NONE", "RED", "ORANGE", "AMBER", "YELLOW", "LIME", "GREEN", "MINT", "CYAN", "SKY", "BLUE", "INDIGO", "PURPLE", "PINK", "ROSE", "WHITE"];
const PROJ_RGB = ["#282828", "#ff0000", "#ff4600", "#ff8c00", "#ffdc00", "#8cff00", "#00ff00", "#00ff78", "#00ffff", "#008cff", "#0000ff", "#5a00ff", "#aa00ff", "#ff00c8", "#ff3c6e", "#ffffff"];
const projCol = () => (S.state[8] >> 8) & 15;
function colourMenu(x) {
  openMenu(x, 22, "PROJECT COLOUR", PROJ_COL.map((nm, i) => ({ label: nm, on: projCol() === i, tip: i ? "The project is " + nm.toLowerCase() + ": the mark at the top left takes the colour, and the Move shows it in its list of projects" : "No colour",
    pick: () => { send("w_projcol", i); say("PROJECT COLOUR: " + nm + "."); } })));
}
// Grab (docs/M0-AUDIT.md 100, 130): the last bars of what the engine played, onto a kit's pad, a sampler or an audio
// track's clip, as the Move does it. The engine keeps 35 seconds, here as on the Move. When the sound has landed, with
// the engine in this page it is fetched, so the project keeps it; on an audio track the clip is then given it
let grabWait = null;                                    // { t, place, c, bars, was, at }: a grab sent, until its sound is seen
const GRAB_SECS = 35 - 8192 / 44100;                    // what the engine's ring can give (core/rec.c, rc_grab): the bars, and the part of a bar since the last bar line
const grabFits = (b) => { const bpm = S.state[1] || 120; while (b > 1 && (b + 1) * 240 / bpm > GRAB_SECS) b /= 2; return b; };
const grabPlace = (t) => { const used = new Set(model.tracks[t].clips.filter((q) => q.au).map((q) => q.au[0] - 1)); for (let i = 0; i < 16; i++) if (!used.has(i)) return i; return -1; };      // a place no clip plays, as the Move takes
function grabSig(t, place) {                            // what the place holds, to see the grab arrive
  const T = model && model.tracks[t];
  if (!T) return "";
  if (T.type === 2) return padSig(t, place);
  if (T.type === 1) { const d = T.devices && find(T.devices, "src"); return JSON.stringify(d ? [d.id, d.type, d.path] : 0); }
  return String((T.sounds || [])[place] || "") + (radioT(T) ? rxLong(t, place) : "");
}
function grabSend(t, place, c, b) {                     // the last b bars go into a place of track t; c: the clip that plays it, -1 none
  grabWait = { t, place, c, bars: grabFits(b), was: grabSig(t, place), at: performance.now() };
  send("w_grab", t, place, b);
}
function grabMenu(pt, t, place, c = -1) {
  const T = tr(t), where = T.type === 2 ? "PAD " + (place + 1) : T.type === 1 ? "THE SAMPLER" : clipWord(t, c), what = T.type === 2 ? "this pad's sound" : T.type === 1 ? "the sampler's sound" : "this clip's sound";
  const undo = T.type === 2 ? "Undo brings back what the pad held" : T.type === 1 ? "Undo brings back the sound the sampler had" : "It goes into a place of the track's sixteen that no clip plays, and the clip is made as long as it. One undo gives the clip back what it played and the place what it held";
  openMenu(pt.x, pt.y, "GRAB ONTO " + where, [1, 2, 4, 8].map((b) => ({ label: "THE LAST " + b + (b === 1 ? " BAR" : " BARS"), tip: "What was just heard, " + b + (b === 1 ? " bar" : " bars") + " of it, becomes " + what + ". While it plays the bars end on the bar line last passed. About thirty-five seconds are kept: fewer bars are taken below 64 beats a minute, or when less has played. " + undo,
    pick: () => {
      const at = T.type === 3 ? grabPlace(t) : T.type === 1 ? 0 : place;
      if (at < 0) return say(trackName(t) + " HOLDS SIXTEEN SOUNDS, AND A CLIP PLAYS EACH. EMPTY A CLIP FIRST.");
      grabSend(t, at, c, b);
    } })));
}
function grabWatch() {                                  // the grabbed sound has arrived, or never came (a refusal is said in the engine's own words)
  const q = grabWait;
  if (!q || !model) return;
  if (grabSig(q.t, q.place) === q.was) { if (performance.now() - q.at > 4000) grabWait = null; return; }
  grabWait = null; keepSoon();
  if (!engine) node.port.postMessage({ sound: { t: q.t, slot: q.place } });       // with the engine in this page nothing else holds it
  const bars = q.bars === 1 ? "THE LAST BAR" : "THE LAST " + q.bars + " BARS", kept = engine ? " IT IS STORED IN THE PROJECT'S FOLDER ON " + engineName() + "." : "";
  if (q.c >= 0) {
    send("w_audioclip", q.t, q.c, 0, q.place, 0); select(q.t, q.c); fitWhenKnown(q.t, q.c);
    return say(bars + (q.bars === 1 ? " IS" : " ARE") + " IN " + clipWord(q.t, q.c) + " OF " + trackName(q.t) + "." + kept + " ONE UNDO GIVES THE CLIP BACK WHAT IT PLAYED AND THE PLACE WHAT IT HELD.");
  }
  if (isRadio(q.t)) return say("STATION " + (q.place + 1) + " OF " + trackName(q.t) + " KEEPS WHAT WAS JUST HEARD: " + rxLongW(q.t, q.place) + "." + kept + " UNDO BRINGS BACK WHAT IT HAD.");
  say("GRABBED " + bars + " ONTO " + (tr(q.t).type === 2 ? "PAD " + (q.place + 1) : "THE SAMPLER") + " OF " + trackName(q.t) + "." + kept + (tr(q.t).type === 2 ? " UNDO BRINGS BACK WHAT THE PAD HELD." : " UNDO BRINGS BACK THE SOUND IT HAD."));
}
// Sampling into a kit's pad (docs/M0-AUDIT.md 128), as the Move's Sampling Mode does: the input, one side of it, the
// mix, or one track as it leaves its fader. It begins at once and the record button ends it; the pad then holds it
// the pad being recorded into, or asked to be a moment ago: it is drawn red and pulsing, as a clip being recorded into is (docs/M0-AUDIT.md 129)
const padRecording = (t, pad) => (recOn() && proj.recSeen && proj.recSeen.t === t && proj.recSeen.pad === pad) || (!!proj.padRecAsk && proj.padRecAsk.t === t && proj.padRecAsk.pad === pad && performance.now() - proj.padRecAsk.at < 1500);
const padRecTake = (t) => { const q = proj.padRecAsk; proj.padRecAsk = null; return q && q.t === t ? q.pad : -1; };      // a recording has begun on track t: the pad it was asked for, once; -1 none
function padRecMenu(pt, t, pad) {
  const go = (src, words) => async () => {
    let late = 0;
    if (recState() > 0) return say(recOn() ? "A RECORDING IS UNDER WAY ALREADY. PRESS RECORD TO END IT FIRST." : "THE LAST RECORDING IS STILL BEING PUT AWAY. TRY AGAIN IN A MOMENT.");
    const forProj = proj;
    if (src <= 2 && !engine) { if (!(await micOpen())) return; if (forProj !== proj) return otherSaid("NOTHING IS BEING RECORDED"); late = mic.late; }
    proj.padRecAsk = { t, pad, at: performance.now() };
    send("w_padrec", t, pad, src, late);
    say("RECORDING " + words + " INTO PAD " + (pad + 1) + " OF " + trackName(t) + ". PRESS RECORD, OR R, TO END.");
  };
  openMenu(pt.x, pt.y, "RECORD INTO PAD " + (pad + 1) + " FROM", [
    { label: "EXT. IN", tip: "The sound coming in from outside, both sides as one", pick: go(0, "THE INPUT") },
    { label: "EXT. IN LEFT", tip: "The input's left side alone", pick: go(1, "THE INPUT'S LEFT SIDE") },
    { label: "EXT. IN RIGHT", tip: "The input's right side alone", pick: go(2, "THE INPUT'S RIGHT SIDE") },
    { label: "RESAMPLING", tip: "What Feverdream itself plays, every track together", pick: go(3, "THE MIX") },
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((i) => tr(i).type !== 4).map((i) => ({ label: (i + 1) + " " + trackName(i), tip: trackName(i) + " alone, as it leaves its fader" + (i === t ? ": this kit itself" : ""), pick: go(5 + i, trackName(i)) }))]);
}
function padMenu(pt, t, pad) {
  const name = padLabel(pad), empty = !kit[pad] || kit[pad].empty;
  openMenu(pt.x, pt.y, "PAD " + (pad + 1) + (empty ? ", EMPTY" : " " + name), [
    recOn() && (S.live[7] | 0) === t && proj.recSeen && proj.recSeen.pad >= 0
      ? { label: "END THE RECORDING", tip: "The recording into pad " + (proj.recSeen.pad + 1) + " ends, and the pad holds it", pick: () => audioRec() }
      : { label: "RECORD INTO...", tip: "Sample into this pad: the sound from outside, the mix, or one track. A list asks which. It begins at once; the record button ends it. Undo brings back what the pad held", pick: () => setTimeout(() => padRecMenu(pt, t, pad), 0) },
    { label: "GRAB...", tip: "The last bars of what was just heard become this pad's sound: resampling after the fact. A list asks how many bars. Undo brings back what the pad held", pick: () => setTimeout(() => grabMenu(pt, t, pad), 0) },
    !empty && { label: "BAKE...", tip: "The pad is played once and what sounds is written down; the pad then holds that one sound in a sampler, in place of its layers. A window asks how: by itself or through every effect, onto this pad or a new one, how hard it is struck, mono or stereo, and how long a tail. Undo brings back what the pad held",
      pick: () => { if (!kit[pad] || kit[pad].empty) return say("PAD " + (pad + 1) + " HOLDS NOTHING TO BAKE."); bakeWin = { t, pad }; say("BAKE PAD " + (pad + 1) + " " + name + ": CHOOSE HOW, THEN BAKE."); } }].filter(Boolean));
}
// The Bake window, over everything, as a list is: what is baked, how hard the pad is struck, one channel or two, the
// tail; BAKE does it, CANCEL or a click away or Escape shuts it. The tail's row is there only with the effects.
function drawBakeWin() {
  const q = bakeWin, o = bakeOpt, c = tcol(sel.t), w = 176, rows = o.fx ? 5 : 4, h = 14 + rows * 14 + 18;
  const x = (FW - w) >> 1, y = Math.max(SY, (H - STAT - (14 + 5 * 14 + 18)) >> 1), n = laysOf(q.t, q.pad).length, name = padLabel(q.pad);      // (its top stays where it is as the tail's row comes and goes)
  const shutIt = () => { bakeWin = null; };
  hit(0, 0, FW, H, { tip: "Click away to shut the Bake window: nothing is baked", click: () => { shutIt(); say("NOT BAKED."); } });
  panel(x - 2, y - 2, w + 4, h + 4, c); fillr(x, y, w, 11, c); text(x + 4, y + 2, ("BAKE PAD " + (q.pad + 1) + " " + name).slice(0, 32), PAPER);
  hit(x, y + 11, w, h - 11, { tip: "Bake: the pad is played once and what sounds is written down. The pad then holds that one sound in a sampler, in place of " + (n > 1 ? "its " + n + " layers" : "what it held") + ". Undo brings that back" });
  const lx = x + 4, vx = x + 60, vw = w - 64;
  let ry = y + 15;
  const half = (vw - 2) >> 1;
  text(lx, ry + 2, "WHAT", DIM);
  button(vx, ry, half, 11, "PAD ALONE", !o.fx, { tip: "The pad by itself: its " + (n > 1 ? n + " layers" : "sound") + " as it is shaped, before any effect. Its routing stays as it is", click: () => { o.fx = false; say("BAKE: THE PAD ALONE, BEFORE ANY EFFECT."); } }, c);
  button(vx + half + 2, ry, half, 11, "WITH FX", o.fx, { tip: "Heard through the track's effects, the returns and the master's effects, which are then part of the sound: afterwards the pad goes past the track's effects, and the master's and the track's fader still act on it. Only while the transport is stopped", click: () => { o.fx = true; say("BAKE + FX: THROUGH THE TRACK'S EFFECTS, THE RETURNS AND THE MASTER'S."); } }, c);
  ry += 14;
  text(lx, ry + 2, "ONTO", DIM);
  { const free = kit.findIndex((k, i) => i < NPAD && (!k || k.empty));
    button(vx, ry, half, 11, "THIS PAD", !o.fresh, { tip: "The baked sound takes the place of what pad " + (q.pad + 1) + " holds. Undo brings that back", click: () => { o.fresh = false; say("BAKE: ONTO THIS PAD, IN PLACE OF WHAT IT HOLDS."); } }, c);
    button(vx + half + 2, ry, half, 11, "NEW PAD", o.fresh, { tip: "Pad " + (q.pad + 1) + " stays as it is, and the baked sound goes onto the first pad that holds nothing" + (free < 0 ? ": none is free now" : ": pad " + (free + 1) + " now") + ", with this pad's routing", click: () => { o.fresh = true; say("BAKE: ONTO A NEW PAD" + (free < 0 ? ". NONE IS FREE NOW." : ", PAD " + (free + 1) + ". THIS PAD STAYS AS IT IS.")); } }, c); }
  ry += 14;
  text(lx, ry + 2, "VELOCITY", DIM);
  const vf = (o.vel - 1) / 126, ov = hit(vx, ry, vw, 11, { tip: "How hard the pad is struck for the bake, 1 to 127: " + o.vel + ". A hit that hard on the baked pad sounds as it did. Drag across; double-click for 100", start: () => o.vel,
    drag: (dd, v0) => { o.vel = Math.max(1, Math.min(127, Math.round(v0 + upOf(dd) * 126 / (vw - 2)))); }, end: () => say("BAKE VELOCITY: " + o.vel + "."), dbl: () => { o.vel = 100; say("BAKE VELOCITY: 100."); } });
  fillr(vx, ry, vw, 11, OFF); fillr(vx, ry, Math.round((vw - 2) * vf) + 2, 11, ov ? c : fade(c, 0.6)); text(vx + vw - tw(String(o.vel)) - 3, ry + 2, String(o.vel), INK);
  ry += 14;
  text(lx, ry + 2, "CHANNELS", DIM);
  button(vx, ry, half, 11, "MONO", !o.stereo, { tip: "One channel: left and right as one. The pad's pan and anything wide in it are not in the sound", click: () => { o.stereo = false; say("BAKE: MONO."); } }, c);
  button(vx + half + 2, ry, half, 11, "STEREO", o.stereo, { tip: "Two channels: the pad's pan, and anything wide in it or in the effects, is in the sound", click: () => { o.stereo = true; say("BAKE: STEREO."); } }, c);
  if (o.fx) {                                           // the tail: a reverb or an echo ringing on after the pad's own sound has ended
    ry += 14;
    text(lx, ry + 2, "TAIL", DIM);
    const auto = o.tail < 0, said = () => (o.tail < 0 ? "UNTIL IT IS SILENT" : o.tail.toFixed(1) + " SECONDS");
    button(vx, ry, 30, 11, "AUTO", auto, { tip: "The tail is kept until everything has gone silent, thirty seconds at most", click: () => { o.tail = -1; say("BAKE TAIL: UNTIL IT IS SILENT."); } }, c);
    const bx = vx + 32, bw2 = vw - 32, tf = auto ? 0 : o.tail / BAKE_TAIL_S, ot = hit(bx, ry, bw2, 11, { tip: "How long the effects are let ring after the pad's own sound has ended: " + (auto ? "until silent" : o.tail.toFixed(1) + " seconds") + ". Drag across for a set length, none to " + BAKE_TAIL_S + " seconds; what still rings then is cut off with a short fade",
      start: () => (o.tail < 0 ? 0 : o.tail), drag: (dd, v0) => { o.tail = Math.max(0, Math.min(BAKE_TAIL_S, Math.round((v0 + upOf(dd) * BAKE_TAIL_S / (bw2 - 2)) * 10) / 10)); }, end: () => say("BAKE TAIL: " + said() + ".") });
    const tl = auto ? "TO SILENCE" : o.tail.toFixed(1) + " S";
    fillr(bx, ry, bw2, 11, OFF); if (!auto) fillr(bx, ry, Math.round((bw2 - 2) * tf) + 2, 11, ot ? c : fade(c, 0.6)); text(bx + bw2 - tw(tl) - 3, ry + 2, tl, auto ? DIM : INK);
  }
  ry += 17;
  button(x + 4, ry, half + 26, 12, "BAKE", true, { tip: "Bake pad " + (q.pad + 1) + " " + name + " now: " + (o.fx ? "through every effect" : "the pad alone") + ", struck at " + o.vel + ", " + (o.stereo ? "stereo" : "mono") + (o.fx ? ", the tail " + (o.tail < 0 ? "until silent" : o.tail.toFixed(1) + " seconds") : "") + (o.fresh ? ", onto a new pad" : "") + ". It takes as long as the sound lasts",
    click: () => { shutIt(); padBake(q.t, q.pad); } }, c);
  button(x + w - 4 - 50, ry, 50, 12, "CANCEL", false, { tip: "Shut the window: nothing is baked. Escape does the same", click: () => { shutIt(); say("NOT BAKED."); } });
}
function padEmpty(t, pad) {                             // Delete, with the rack or the pad's device chosen
  if (!kit[pad] || kit[pad].empty) return say("PAD " + (pad + 1) + " HOLDS NOTHING.");
  const was = padLabel(pad);
  laysOf(t, pad).slice(1).forEach((d) => dropSample(t, d.at));       // its further layers go with it, and the sounds this page keeps for them
  send("w_padclear", t, pad);
  say("PAD " + (pad + 1) + " EMPTIED: " + was + " IS GONE FROM IT. UNDO BRINGS IT BACK.");
}
function drawRack(bx, by, t, cur, ox) {
  const T = tr(t), c = tcol(t), PW = 40, PH = 30, BW = 24, gx = bx + BW, carrying = carry && drag && drag.moved;
  const reach = carrying && (carry.pad != null || carry.kind === "drum synth" || carry.kind === "sample");      // something a pad could take is on its way
  if (rackSeen !== t * 64 + cur) { rackSeen = t * 64 + cur; rackBank = cur >> 4; }       // the chosen pad's bank is the one shown, until the other is asked for
  padRects = [];
  const pulse = Math.floor(now / 180) % 2;
  for (let b = 0; b < 2; b++) {                         // the banks, at the left as Live has them, the lower notes below: each a small picture of its pads
    const y = by + (1 - b) * 61, on = b === rackBank, held = kit.slice(b * 16, b * 16 + 16).filter((k) => !k.empty).length;
    const over = hit(bx, y, BW - 3, 59, { tip: "Bank " + (b + 1) + ", pads " + (b * 16 + 1) + " to " + (b * 16 + 16) + ", from " + noteName(36 + b * 16) + ": " + (held ? held + " of them hold a sound" : "all empty") + (on ? ". The bank shown" : ". Click to show it. A pad or a sound carried over it reaches its pads"),
      click: () => { rackBank = b; } });
    if (reach && over && !on) { if (bankWait.b !== b) bankWait = { b, t: now }; else if (now - bankWait.t > 300) rackBank = b; }      // held over the other bank a moment: its pads come up
    else if (bankWait.b === b) bankWait.b = -1;
    fillr(bx, y, BW - 3, 59, WELL); box(bx, y, BW - 3, 59, on ? c : over ? INK : GREY);
    if (on) box(bx + 1, y + 1, BW - 5, 57, c);
    for (let l = 0; l < 16; l++) {
      const p = b * 16 + l, k = kit[p];
      rect(bx + 3 + (l % 4) * 4, y + 5 + (3 - (l >> 2)) * 4, 3, 3, padRecording(t, p) ? (pulse ? REC : fade(REC, 0.6)) : performance.now() - padAt[p] < 110 ? INK : p === cur ? INK : k && !k.empty ? c : OFF);
    }
    text(bx + 8, y + 27, b + 1, on ? INK : DIM);
    text(bx + 5, y + 42, noteName(36 + b * 16), on ? c : DIM);
  }
  for (let i = 0; i < 16; i++) {
    const l = rackBank * 16 + i, x = gx + (i % 4) * PW, y = by + (3 - (i >> 2)) * PH, k = kit[l] || { src: 0, empty: true, name: "" }, name = padLabel(l), me = l === cur;
    const sounding = T.type === 2 && !k.empty && performance.now() - padAt[l] < 110, recing = padRecording(t, l);
    const routed = (k.choke ? ", choke group " + k.choke : "") + (k.entry ? ", enters past " + (k.entry > 3 ? "every effect" : k.entry + (k.entry > 1 ? " effects" : " effect")) : "") + (k.sends ? ", with sends of its own" : "");
    const over = hit(x, y, PW - 1, PH - 1, { tip: "Pad " + (l + 1) + ", " + noteName(36 + l) + ": " + (recing ? "RECORDING INTO IT. Press record, or R, to end it; the pad then holds what was recorded. " : "") + (k.needs ? k.needs + ": a device this project names that is not loaded here. It is kept in the project as it was and plays nothing. " : "") + (k.empty ? "empty. Drop a sound on it from the browser, or carry another pad here. Press to choose it. Right-click to record into it"
        : name + (k.lays > 1 ? ", " + k.lays + " layers in " + PMODE[k.mode].toLowerCase() + " mode" : (k.src === 2 ? ", an instrument from outside" : ", a drum " + (k.src ? "synth" : "sampler"))) + (!k.src && missing(t, l) ? ". ITS SOUND IS MISSING, and a starter sound plays instead: load it again, or File > Find missing sounds" : "") + routed + ". Press to choose it" + (ui.padHear ? ", and hear it: Pad Preview is on" : "; its triangle plays it") + ". Drag it onto another pad to move it, with Alt held to copy it, or with " + CMDKEY + " held to add it to that pad as more layers. Right-click to bake it into one sound. Delete empties it"),
      menu: (pt) => padMenu(pt, t, l),
      start: () => { chooseDevice("rack"); itemLetGo(); if (l !== cur && ui.lay) say(layWords(t, l)); noteIs(36 + l); send("w_padsel", t, l); if (!k.empty && ui.padHear) { noteFlash(); send("w_pad", t, 36 + l, 100); } return 0; },
      drag: () => { if (!k.empty) carryUp({ label: name, pad: l }); }, drop: () => { if (carry && carry.pad === l) padDrop(t, l); },
      end: () => { carryLetGo(); if (!k.empty && ui.padHear) send("w_pad", t, 36 + l, 0); } });
    padRects.push({ l, x: ox + x, y, w: PW - 1, h: PH - 1 });
    const aim = reach && over && !(carry.pad === l);    // what is carried would land here
    if (k.empty) {                                      // a pad that holds nothing: dark, with its note
      fillr(x, y, PW - 1, PH - 1, recing ? (pulse ? REC : fade(REC, 0.6)) : over && !carrying ? OFF : WELL);
      box(x, y, PW - 1, PH - 1, me ? INK : recing ? REC : GREY);
      if (me) box(x + 1, y + 1, PW - 3, PH - 3, INK);
      text(x + 3, y + 3, name, recing ? PAPER : me ? INK : DIM);
      if (recing) { rect(x + PW - 9, y + PH - 9, 3, 5, PAPER); rect(x + PW - 10, y + PH - 8, 5, 3, PAPER); }      // the round record dot
      if (aim) box(x - 1, y - 1, PW + 1, PH + 1, INK);
      continue;
    }
    fillr(x, y, PW - 1, PH - 1, recing ? (pulse ? REC : fade(REC, 0.6)) : sounding ? INK : !k.heard ? fade(c, me ? 0.42 : over ? 0.36 : 0.26) : me ? c : fade(c, over ? 0.85 : 0.68));      // a pad: a block of the track's colour, bright when chosen, white as it sounds, sunk when it is not to be heard
    if (me) { box(x, y, PW - 1, PH - 1, INK); box(x + 1, y + 1, PW - 3, PH - 3, INK); }
    const ink = k.heard || recing ? PAPER : DIM;
    // Its name at the left, a word a line; at the right a column, set off by a line: mute, play, solo (the owner's
    // drawing, docs/M0-AUDIT.md 86). What else there is to say of it is a row of small marks under the name, which
    // then has two lines rather than three. A pad of several layers reads MULT, as a Drum Rack's does
    const shown = k.lays > 1 ? "MULT" : name, gone = !k.src && missing(t, l), marks = k.lays > 1 || k.src || k.choke || k.entry || k.sends || gone;
    const words = shown.split(" ").filter(Boolean), nl = marks ? 2 : 3, lines = words.length > nl ? [...words.slice(0, nl - 1), words.slice(nl - 1).join(" ")] : words;
    lines.forEach((w, j) => text(x + 3, y + 3 + j * 8, fitw(w, 25), ink));
    if (marks) {
      const my = y + PH - 8, mc = k.heard ? fade(PAPER, 0.6) : GREY;
      let mx = x + 3;
      if (k.lays > 1) { const n = Math.min(k.lays, 4); for (let j = 0; j < n; j++) rect(mx + j * 3, my, 2, 5, mc); mx += n * 3 + 2; }      // several layers: a mark for each (four at most are drawn)
      else if (k.src) { rect(mx + 1, my, 3, 1, mc); rect(mx + 1, my + 4, 3, 1, mc); rect(mx, my + 1, 1, 3, mc); rect(mx + 4, my + 1, 1, 3, mc); mx += 7; }      // a drum synth: a small ring. A sample: nothing
      if (k.entry) { rect(mx, my + 1, 3, 3, PAPER); mx += 5; }                                    // it does not take the whole chain
      if (k.sends) { rect(mx, my + 1, 3, 3, PAPER); rect(mx + 1, my + 2, 1, 1, c); mx += 5; }     // it sends by itself
      if (gone) { fillr(x + PW - 22, my - 2, 8, 8, REC); text(x + PW - 20, my - 1, "?", INK); }   // its sound is missing: a starter sound stands in
      else if (k.choke) text(x + PW - 19, my - 1, k.choke, ink);                                  // its choke group
    }
    const cx = x + PW - 12, line = fade(PAPER, k.heard ? 0.22 : 0.4);
    rect(cx, y + 2, 1, PH - 5, line);
    [["M", k.mute, INK, k.mute ? " is muted. Click to hear it again" : ". Click to mute it: its notes stay, and play nothing", () => { send("w_padmute", t, l, k.mute ? 0 : 1); say("PAD " + (l + 1) + " " + name + (k.mute ? " HEARD AGAIN." : " MUTED.")); }],
     [">", false, c, ". Press to hear it, for as long as it is held", null],
     ["S", k.solo, ACC.dev, k.solo ? " is soloed. Click to let the other pads back in" : ". Click to hear it alone among the kit's pads", () => { send("w_padsolo", t, l, k.solo ? 0 : 1); say("PAD " + (l + 1) + " " + name + (k.solo ? " NO LONGER SOLOED." : " SOLOED: THE OTHER PADS ARE SILENT.")); }]].forEach(([ch, on, hue, tip, click], j) => {
      const sx = cx + 1, sy = y + 1 + j * 9, o2 = hit(sx, sy, 10, 9, click ? { tip: "Pad " + (l + 1) + " " + name + tip, click }
        : { tip: "Pad " + (l + 1) + " " + name + tip, start: () => { noteFlash(); send("w_pad", t, 36 + l, 100); return 0; }, end: () => send("w_pad", t, 36 + l, 0) });
      const lit = on || (!click && sounding), pen = lit ? PAPER : k.heard ? fade(PAPER, o2 ? 1 : 0.55) : o2 ? INK : GREY;
      if (on) fillr(sx + 1, sy + 1, 8, 8, hue);         // off: a plain mark on the pad. On: a block of its own colour. Under the pointer: outlined
      else if (o2) fillr(sx + 1, sy + 1, 8, 8, k.heard ? tint(c, 0.45) : fade(INK, 0.3));      // a lighter tile of the pad's own colour, the mark dark on it (the owner, docs/M0-AUDIT.md 90)
      if (click) text(sx + 3, sy + 2, ch, pen);
      else for (let q = 0; q < 3; q++) rect(sx + 3 + q, sy + 2 + q, 1, 5 - 2 * q, sounding ? (me ? c : PAPER) : pen);      // play: a small triangle
    });
    if (carry && carry.pad === l && carrying) dith(x, y, PW - 1, PH - 1, "d25", PANEL);       // it is on its way somewhere
    if (aim) box(x - 1, y - 1, PW + 1, PH + 1, INK);
  }
}
function drawHollow(bx, by, t, pad, slot = pad) {       // the device of a pad, or of a layer, that holds nothing: how to give it something. slot: its place
  const lay = slot !== pad || laysOf(t, pad).length > 1;
  text(bx + 4, by + 6, lay ? "THIS LAYER HOLDS NOTHING." : "THIS PAD HOLDS NOTHING.", DIM);
  button(bx + 4, by + 22, 76, 12, "DRUM SYNTH", false, { tip: "Put a drum synth on " + slotWords(t, slot).toLowerCase(), click: () => { send("w_padsrc", t, slot, 1, pad % 8); say(slotWords(t, slot) + " HOLDS A DRUM SYNTH."); } });
}
let scrollX = 0;                                        // how far along the rack is drawn from
function rackToStart() { scrollX = 0; }
function rackTo(x) { scrollX = x; }
const drawBar = () => inFace(SILKF, drawBarIn);          // the words on a device are Silkscreen's
function drawBarIn() {
  // Every device is made for one height, DEVH, and keeps it: a taller panel does not stretch them. A panel tall
  // enough for two of them or more wraps: a device that would pass the right edge starts the next row instead
  // (docs/M0-AUDIT.md 83). A panel lower than one device squeezes it, as before.
  const t = sel.t, T = tr(t), room = STRIPY - BARY - (PHONE ? 6 : 14), h = Math.min(room, DEVH), rows = Math.max(1, Math.floor((room + 4) / (DEVH + 4))), name = names[t] || "", ox = OX, c = tcol(t);
  let y = BARY + 3, row = 0, widest = 0;
  clipTo({ x: 0, y: BARY, w: W, h: STRIPY - BARY });
  g.save(); g.beginPath(); g.rect(0, BARY, W, STRIPY - BARY); g.clip();
  // The rack's place is kept inside its range before anything is laid out from it, by last frame's width: a drag past
  // an end sets it past the end, and a picture drawn from that stood past the end for one frame, then sprang back on
  // the next frame that had no move in it (docs/M0-AUDIT.md 41). The same again below, for a rack that has just changed.
  if (barW) scrollX = Math.max(0, Math.min(Math.max(0, barW - W), scrollX));
  let x = 4 - scrollX;
  devRects = [];
  const add = (kind, slot, w) => { devRects.push({ kind, slot, x: ox + x, w, y, h }); x += 4 + w; };
  const fits = (w) => {                                 // before a device, or a run of them glued together, w wide: on to the next row if it would pass the edge and there is a row left
    if (row + 1 >= rows || x + scrollX <= 4 || x + scrollX + w <= W) return;
    widest = Math.max(widest, x + scrollX); row++; y += DEVH + 4; x = 4 - scrollX;
  };
  const sideW = () => 0;                                // (an instrument's side bar is gone: what it held is the track's, on the track bar: 9.2)
  // An instrument's extras (docs/M0-AUDIT.md 80): a bar of tabs glued to its right edge and, beyond it, whichever
  // is open. Where two of these boxes meet they share one straight line. last: nothing is glued on after them
  const side = (last) => {
    return;                                             // (9.2: nothing of these is an instrument's own now)
    if (shut[fkey("sound")]) return;
    const inst = instOf(t, 2), open = ui.side === "rnd" || ui.side === "exp" || ui.side === "mod";
    x -= 5; sideBar(x, y, h, inst, open || !last ? 3 : 1); x += SBW - 1;
    if (ui.side === "rnd") { rndStrip(x, y, h, inst, last ? 1 : 3); x += RNW - 1; }
    else if (ui.side === "exp") { expStrip(x, y, h, inst, last ? 1 : 3); x += EXW - 1; }
    else if (ui.side === "mod") { modStrip(x, y, h, last ? 1 : 3); x += MDW - 1; }
    x += 5;
  };
  if (showMaster && strip >= 0) {                     // a strip's own: its MIX, its effects, a + (part 36)
    drawStripBar({ x: () => x, y: () => y, h, fits, add, skip: (n) => { x += n; } });
  } else {
    const st = S.seq[t], power = (which, bit) => ({ on: !(T.off & bit), set: (on) => send("w_power", t, which, on ? 1 : 0) });
    const ed = T.type === 3 ? null : editorOf(t);
    if (T.type !== 4) {                               // the track's macros, at the chain's far left as a rack's are in Live: the track's, whichever device is chosen (7.4)
      fits(macWide());
      const ts = trackStrip();
      macBar(x, y, h, ts ? 2 : 0); x += SBW - 1;
      if (ts === "mac") { macStrip(x, y, h, 1); x += macW(nmacOf()) - 1; }
      else if (ts === "rnd") { rndStrip(x, y, h, instOf(t, 2), 1); x += RNW - 1; }
      else if (ts === "exp") { expStrip(x, y, h, instOf(t, 2), 1); x += EXW - 1; }
      else if (ts === "mod") { modStrip(x, y, h, 1); x += MDW - 1; }
      x += 5;
    }
    if (T.type === 3) {                               // an audio track: no sequencer; LOOP plays the launched clip's sound
      const lp = panelOf(devAt(t, 2), par);
      fits(lp.w);
      add("sound", 0, device(x, y, lp.w, h, "sound", "LOOP  " + (sound[1] || "").slice(0, 20), (bx, by) => lp.draw(bx, by, 2, par), { power: power(1, 2),
        tools: (xr, ty) => hbtn(xr - 30, ty, 30, "LOAD", { tip: "Load a sound file into " + clipWord(t, sel.c, "clip ") + ". Or drop one on the page", click: () => picker.click() }) }));
    } else add("seq", 0, device(x, y, ed.w + 8, h, "seq", "SEQ  " + ed.name, (bx, by) => ed.draw(bx, by, h), { acc: ACC.clip, power: power(0, 1), help: ed.help,
      big: st === 0 ? { open: bigKey === "seq", what: BIGS.step.what, toggle: () => bigToggle("seq") } : null,
      // which way the chosen clip's steps run: on the sequencer's head, as the Move has it on its Loop pads (docs/M0-AUDIT.md 96)
      tools: st === 2 ? null : (xr, ty) => { const dir = (clipOf(model, t, sel.c).dir | 0) % 4, w = st === 0 ? -2 : tw(DIRN[dir]) + 6;      // (the step sequencer's direction is under its notes in hand, as pictures)
        if (st !== 0) hbtn(xr - w, ty, w, DIRN[dir], { tip: "Direction: " + clipName(t, sel.c) + " of " + name + " plays " + DIRWORD[dir] + ". Click to choose",
          click: () => openMenu(mouse.x, mouse.y + 8, "DIRECTION", DIRN.map((nm, k) => ({ label: nm, on: k === dir, tip: "Its steps play " + DIRWORD[k], pick: () => { send("w_set", t, 1, 11, k); say(clipName(t, sel.c) + " OF " + name + " PLAYS " + DIRWORD[k].toUpperCase() + "."); } }))) });
        if (st === 0) {                               // FOLLOW: the steps turn the page with the playhead (docs/mockups/31-seq-step-editor.png)
          const fx = xr - w - 2 - 44, ov = hit(fx, ty, 42, 9, { tip: "Follow is " + (pgFollow ? "on: the steps turn the page with the playhead. Click to stay on this page" : "off: the page shown stays. Click to follow the playhead again"),
            click: () => { followFlip(); say(pgFollow ? "FOLLOW ON: THE STEPS TURN THE PAGE WITH THE PLAYHEAD." : "FOLLOW OFF: THE PAGE SHOWN STAYS."); } });
          rect(fx, ty, 42, 9, pgFollow ? c : PAPER); box(fx, ty, 42, 9, ov ? INK : pgFollow ? c : GREY); text(fx + ((42 - tw("FOLLOW")) >> 1), ty + 1, "FOLLOW", pgFollow ? PAPER : ov ? c : INK);
          // Step Preview: an icon alone, the small loudspeaker Pad Preview has; lit in the track's colour when on
          const on = !!ui.stepHear, bx = fx - 14, oh = hit(bx - 1, ty, 12, 10, { tip: on ? "Step Preview is on: a step chosen is heard once, as it would play. Click to switch it off" : "Step Preview is off: a step chosen is not heard. Click to hear each step as it is chosen, as a step held on the Move is",
            click: stepHearFlip });
          if (on) fillr(bx, ty, 10, 10, c); else if (oh) fillr(bx, ty, 10, 10, GREY);
          const pc = on ? PAPER : oh ? INK : DIM; rect(bx + 2, ty + 4, 2, 3, pc); rect(bx + 4, ty + 3, 1, 5, pc); rect(bx + 5, ty + 2, 1, 7, pc); rect(bx + 7, ty + 4, 1, 3, pc); if (on) rect(bx + 8, ty + 3, 1, 5, pc);
          if (S) seqDiceBtn(bx - 14, ty, c, seqG(), seqKindOf());
        } },
      swap: () => [...SEQ.map((nm, i) => ({ label: nm, on: st === i, pick: () => { setSeq(t, i); say(name + " IS PLAYED BY " + nm); } })).filter((it, i) => i !== 1 || T.type === 2).sort(byLabel),
        { label: "BAKE TO STEPS", tip: "What " + SEQ[st] + " plays of the chosen clip, written out as plain steps over a number of bars", pick: () => setTimeout(() => bakeMenu(Math.max(4, mouse.x - 40), mouse.y), 0) }] }));
    if (T.type !== 3) {                               // the MIDI effects, in the order a note passes them (docs/DEVICES-PLAN.md 1.1), and a place for one more
      const L = mfxOf(t);
      for (const d of L) {
        const i = d.at, y2 = CAT.byType.get(d.type), pn = y2 ? y2.panel : "", ip = panelOf(d, mfxp[i]), dvm = 18 + i, on = d.on !== 0 && d.on !== false;
        const chp = pn !== "chance" && mfxp[i] ? [...mfxp[i].values()].find((q) => q && q.label === "CHANCE") : null, chw = chp ? (chOpen.has(t + ":" + d.id) ? 59 : 16) : 0;
        fits(ip.w + chw);
        if (chp) x += chanceTab(x, y, h, t, d, dvm, chp, ip.name);
        const mtitle = pn === "arp" ? ip.name + " > " + (mfxPName[t + ":" + d.id] || "INIT") : ip.name;      // (ARP's head "ARP > INIT" with PRESETS: 11.9)
        const mtools = pn === "arp" ? (xr, ty) => hbtn(xr - 46, ty, 46, "PRESETS", { tip: "Your presets for " + ip.name, click: () => { const L2 = presetsFor("mfx" + i).map((q) => ({ ...q, pick: () => { mfxPName[t + ":" + d.id] = q.label.replace(/^YOURS  /, ""); q.pick(); } })); if (!L2.length) return say("YOU HAVE NO PRESETS FOR " + ip.name + " YET. RIGHT-CLICK ITS HEADER TO SAVE ONE."); openMenu(mouse.x, mouse.y, ip.name + " PRESETS", L2); } }) : null;
        add("mfx", i, device(x, y, ip.w, h, "mfx" + i, mtitle, (bx, by) => { noChance = !!chp; try { ip.draw(bx, by, dvm, mfxp[i]); } finally { noChance = false; } }, { acc: MIDIC, mslot: i, help: MFX_HELP[pn] || "", tools: mtools, glue: chp ? 1 : 0,
          power: { on, set: (v) => { send("w_mfx", t, 3, i, v ? 1 : 0); say(ip.name + (v ? " IS ON." : " IS OFF: NOTES PASS IT AS THEY CAME.")); } },
          big: BIGS[pn] ? { open: bigKey === "mfx" + i, what: BIGS[pn].what, toggle: () => bigToggle("mfx" + i) } : null }));      // (no swap button: the pictures have none, and the narrow ones have no room. Its right-click lists the others)
        devRects[devRects.length - 1].lead = chw;      // (its CHANCE bar, glued on before it: a slot line goes in the gap before that)
      }
      if (L.length < 4) {                             // the dotted pink +: one more MIDI effect
        fits(18);
        const ax = x, ay = y, over = hit(x, y, 14, h, { tip: "A place for a MIDI effect, which changes the notes before " + (T.type === 4 ? "an instrument" : "the instrument") + " gets them. Click for the list, or drag one here from the browser",
          click: () => mfxAddMenu(t, ox + ax, ay + 14) });
        for (let i = 0; i < h; i += 4) { rect(x, y + i, 1, 2, over ? INK : MIDIC); rect(x + 13, y + i, 1, 2, over ? INK : MIDIC); }
        for (let i = 0; i < 14; i += 4) { rect(x + i, y, 2, 1, over ? INK : MIDIC); rect(x + i, y + h - 1, 2, 1, over ? INK : MIDIC); }
        text(x + 4, y + 4, "+", over ? INK : MIDIC);
        devRects.push({ kind: "madd", slot: L.length, x: ox + x, w: 14, y, h }); x += 18;
      }
    }
    if (T.type === 3) ;                               // (its one device is drawn already)
    else if (T.type === 4) {                          // no instrument yet (docs/M0-AUDIT.md 93): the place for one, and what can go there
      add("sound", 0, device(x, y, 112, h, "sound", "NO INSTRUMENT", (bx, by) => button(bx + 12, by + 30, 84, 14, "ADD DEVICE", false, { tip: "Give " + name + " an instrument: a Drum Rack, a sampler, a synth or the audio player",
        click: () => addDeviceMenu(t, mouse.x, mouse.y) }), { help: helpText("track:empty") }));
    }
    else if (T.type === 0) {                          // a synth: its presets on the header; its swap lists the other synths
      const e = T.engine, tools0 = smpLike(T) ? (xr, ty) => { hbtn(xr - 30, ty, 30, "LOAD", { tip: "Load a sound file for this ELASTICAT to read. Or drop one on the page, or click a sound in the browser", click: () => { pickSound(); } }); }
        : (NPRE[e] || 1) < 2 ? null : (xr, ty) => {       // an instrument with one sound has no presets to step through
        hbtn(xr - 12, ty, 12, ">", { tip: "Next sound of this instrument's own: " + PRESETS[e][(T.preset + 1) % NPRE[e]], click: () => send("w_engine", t, e, (T.preset + 1) % NPRE[e]) });
        hbtn(xr - 26, ty, 12, "<", { tip: "The sound before: " + PRESETS[e][(T.preset + NPRE[e] - 1) % NPRE[e]], click: () => send("w_engine", t, e, (T.preset + NPRE[e] - 1) % NPRE[e]) });
        hbtn(xr - 76, ty, 48, "PRESETS", { tip: "This instrument's sounds, shown in the browser: the " + NPRE[e] + " it comes with and your own for it. The one in use is chosen there; double-click another to load it", click: () => showPresets(t) });
      };
      const sp = panelOf(devAt(t, 2), par), stitle = (sound[0] || "") + "  " + (isBrackish(t) ? bkName(t) : isRadio(t) ? rxName(t) : devName(t) || sound[1] || "") + (isQuartet(t) && qtFlip.has(t) ? "  PATCH SIDE" : "");      // ("PATCH SIDE" in the title: 11.10)
      fits(Math.max(sp.w, tw(stitle) + (tools0 || isQuartet(t) ? 146 : 68)) + sideW());
      const big = isZones(t) ? { open: bigKey === "src", what: BIGS.zones.what, toggle: () => bigToggle("src") } : isQuartet(t) ? { open: bigKey === "src", what: BIGS.quartet.what, toggle: () => bigToggle("src") } : isJune(t) ? { open: bigKey === "src", what: BIGS.june.what, toggle: () => bigToggle("src") } : isWaves(t) ? { open: bigKey === "src", what: BIGS.waves.what, toggle: () => bigToggle("src") } : isStrum(t) ? { open: bigKey === "src", what: BIGS.strum.what, toggle: () => bigToggle("src") } : isBrackish(t) || isRadio(t) ? { open: bigKey === "src", what: BIGS[isRadio(t) ? "badrec" : "brackish"].what, toggle: () => bigToggle("src") } : isEvil(t) ? { open: bigKey === "src", what: BIGS.evil.what, toggle: () => bigToggle("src") } : smpLike(T) ? { open: elBig, what: "the sound drawn as wide as the page, with a key under each slice and the loop's keys",
        toggle: () => { bigShut(); if (elBig) elClose(); else elOpen(); say(elBig ? "LARGE VIEW: THE SOUND, ITS SLICES AND THE KEYS THAT PLAY THEM." : "LARGE VIEW CLOSED."); } } : null;
      const tools = isQuartet(t) ? (xr, ty) => {          // QUARTET: FRONT / FLIP in the header beside EXPAND (11.10), its sounds' < > before it
        const fl = qtFlip.has(t);
        hbtn(xr - 38, ty, 38, fl ? "FRONT" : "FLIP", { tip: fl ? "Back to the front: its knobs and pictures" : "Turn it over: its patch side, the points for cables", click: () => { fl ? qtFlip.delete(t) : qtFlip.add(t); say(fl ? "QUARTET'S FRONT." : "QUARTET'S PATCH SIDE: DRAG FROM A POINT TO A POINT OF THE OTHER KIND FOR A CABLE."); } });
        if (tools0) tools0(xr - 40, ty);
      } : tools0;
      add("sound", 0, device(x, y, Math.max(sp.w, tw(stitle) + (tools ? 146 : 68)), h, "sound", stitle, (bx, by) => sp.draw(bx, by, 2, par), { tools, big, power: power(1, 2), glue: shut[fkey("sound")] ? 0 : 2,
        help: helpText("inst:" + catPanel(devAt(t, 2))),       // ZONES, EVIL GENIUS, STRUM, WAVES, QUARTET, JUNE, FM TONE, ELASTICAT, SUB, FM, PLUCK, MULTI: web/js/help.js
        swap: () => instSwap(t) }));
      side(true);
    } else {                                          // a sampler, or a kit's chosen pad: a sample or a drum synth
      // A kit shows what the chosen pad's chosen layer holds (docs/M0-AUDIT.md 82): slot is its place, the pad's own for its first layer
      const isKit = T.type === 2, pad = isKit ? curPad() : 0, LS = isKit ? laysOf(t, pad) : [], li = isKit ? curLay() : 0, slot = isKit ? curSlot(t) : 0, ld = LS[li], layered = isKit && (!!ui.lay || LS.length > 1);
      const k = isKit ? { src: ld && ld.type === 22 ? 1 : padExt(ld) ? 2 : 0, empty: !layFull(ld), name: layFull(ld) ? padName(ld) : "" } : { src: 0, name: sound[1] || "" };
      const drum = isKit && k.src === 1, di = Math.max(0, DRUMS.indexOf(k.name));
      const tools = (xr, ty) => {
        if (drum) {
          hbtn(xr - 12, ty, 12, ">", { tip: "Next drum sound", click: () => send("w_padsrc", t, slot, 1, (di + 1) % 8) });
          hbtn(xr - 26, ty, 12, "<", { tip: "Previous drum sound", click: () => send("w_padsrc", t, slot, 1, (di + 7) % 8) });
        } else hbtn(xr - 30, ty, 30, "LOAD", { tip: "Load a sound file into this " + (layered ? "layer" : isKit ? "pad" : "sampler") + ". Or drop one on the page", click: () => { pickSound(); } });
      };
      const hollow = isKit && !!k.empty, title = (layered ? "LAYER " + (li + 1) + "  " : isKit ? "PAD " + (pad + 1) + "  " : "SAMPLER  ") + (hollow ? "EMPTY" : k.name.slice(0, 12));
      // The rack and what its chosen pad holds are one thing, drawn glued as Live draws them: the sides that meet are
      // square and share one line, the outer corners round (docs/M0-AUDIT.md 50).
      const pp = hollow ? { w: 178, draw: (bx, by) => drawHollow(bx, by, t, pad, slot) } : panelOf(devAt(t, 2), par);
      if (isKit) { const md = layModeOf(t, pad);     // the rack and all that is glued to it, as wide as they will be drawn
        fits((shut[fkey("rack")] ? 0 : SBW - 1) + 194 + (ui.lay && !shut[fkey("rack")] ? LYW + (!hollow && (md === 1 || md === 3 || md === 4) ? LYOWN : 0) - 1 : 0) + pp.w + (hollow ? 0 : sideW() + 4 * GW + 8)); }
      else fits(pp.w + sideW());
      if (isKit && !shut[fkey("rack")]) {               // the rack's own strip at its left, joined to it as Live's rack buttons are: the pads' layers
        gluedPanel(x, y, SBW, h, GREY, 2);
        macLayTab(x, y - 22, t);
        x += SBW - 1;
      }
      if (isKit) add("sound", 0, device(x, y, 194, h, "rack", (kitHearing(t) ? "PREVIEW" : "DRUM RACK") + (devName(t) ? "  " + devName(t) : ""), (bx, by) => drawRack(bx, by, t, pad, ox), { power: power(1, 2), glue: shut[fkey("rack")] ? 2 : 3,
        preview: kitHearing(t) ? "Kit " + proj.kitTry.name + " is only being heard. A double-click on it in the browser, Enter, a drag or a value changed here keeps it; Escape, or a click on it again, gives back the pads the track had" : "",
        tools: (xr, ty) => {
          const on = !!ui.padHear, ov = hit(xr - 12, ty, 12, 10, { tip: on ? "Pad Preview is on: a pad pressed here is heard as it is chosen. Click to switch it off" : "Pad Preview is off: a pad pressed here is chosen and not heard; its triangle plays it. Click to hear pads as they are pressed",
          click: () => { ui.padHear = !on; keep(); say(on ? "PAD PREVIEW OFF: A PAD PRESSED IS CHOSEN, NOT HEARD." : "PAD PREVIEW ON: A PAD PRESSED IS HEARD."); } });
          if (on) fillr(xr - 11, ty, 10, 10, tcol(t)); else if (ov) fillr(xr - 11, ty, 10, 10, GREY);
          const pc = on ? PAPER : ov ? INK : DIM; rect(xr - 9, ty + 4, 2, 3, pc); rect(xr - 7, ty + 3, 1, 5, pc); rect(xr - 6, ty + 2, 1, 7, pc); rect(xr - 4, ty + 4, 1, 3, pc); if (on) rect(xr - 3, ty + 3, 1, 5, pc); },      // a small loudspeaker
        help: helpText("kit:pads") }) - 5);
      if (isKit && ui.lay && !shut[fkey("rack")]) x += layStrip(x, y, h, 3, t, pad) - 1;     // the chosen pad's layers, between the pads and the chosen layer's device
      else layRectsNone();
      add("sound", 0, device(x, y, pp.w, h, "sound", title, (bx, by) => pp.draw(bx, by, 2, par), { tools, power: isKit ? null : power(1, 2), glue: isKit ? (hollow ? 1 : 3) : hollow || shut[fkey("sound")] ? 0 : 2, help: hollow ? (layered ? helpText("pad:emptylayer") : helpText("pad:empty"))
        : helpText("inst:" + catPanel(devAt(t, 2))),       // the instrument's, or a pad's sampler or drum synth (web/js/help.js)
        swap: !isKit ? () => instSwap(t) : () => [{ label: "DRUM SAMPLER", on: !drum, tip: "A sample on this " + (layered ? "layer" : "pad"), pick: () => send("w_padsrc", t, slot, 0, pad % 8) },
          { label: "DRUM SYNTH", on: drum, tip: "A drum synth on this " + (layered ? "layer" : "pad") + ": its pitch is its own, whatever the pad", pick: () => send("w_padsrc", t, slot, 1, pad % 8) },
          ...CAT.engines.filter((e) => e.pad).map((e) => ({ label: e.name, on: k.src === 2 && ld && ld.type === e.type, tip: e.say + ", an instrument from outside, on this " + (layered ? "layer" : "pad") + ": a hit is middle C moved by the pad's PITCH",
            pick: () => send("w_padsrc", t, slot, 2, e.kind) }))].sort(byLabel) }));
      if (!hollow) side(!isKit);                      // what the instrument comes with: the randomizer, the expression mapper
      if (isKit && !hollow) {                         // the pad's own routing, whatever it holds
        x -= 5;                                       // (glued to the pad's device, as that is to the rack)
        const rp = panelOf(devAt(t, 12), stripPar);
        add("sound", 0, device(x, y, rp.w, h, "strip", "PAD " + (pad + 1) + "  ROUTING", (bx, by) => rp.draw(bx, by, 12, stripPar), { acc: ACC.mix, glue: 1, help: helpText("strip") }));
      }
    }
    const n = T.ins.filter((k) => k).length;          // the effects, in the order the sound passes them
    for (let i = 0; i < n; i++) {
      const kind = T.ins[i], m = ins[i] || new Map(), dv = i < 2 ? 4 + i : 8 + i;
      const ip = panelOf(devAt(t, dv), m);
      fits(ip.w);
      const y3 = CAT.byType.get((devAt(t, dv) || {}).type), basic = y3 && ["utility", "widthfx", "scope", "spectrum", "eq8", "ececho"].includes(y3.panel);      // (ECHO: its factory CAT DELAY, docs/mockups/fx/echo-after.png)
      const itools = basic ? (xr, ty) => hbtn(xr - 46, ty, 46, "PRESETS", { tip: "Your presets for " + ip.name, click: () => { const L2 = presetsFor("ins" + i); if (!L2.length) return say("YOU HAVE NO PRESETS FOR " + ip.name + " YET. RIGHT-CLICK ITS HEADER TO SAVE ONE."); openMenu(mouse.x, mouse.y, ip.name + " PRESETS", L2); } }) : null;      // (10.7: PRESETS in the header)
      add("ins", i, device(x, y, ip.w, h, "ins" + i, ip.name, (bx, by) => ip.draw(bx, by, dv, m), { acc: i % 2 ? ACC.mix : ACC.fx, slot: i, power: power(2 + i, 4 << i), tools: itools, help: helpText("fx:" + catPanel(devAt(t, dv))),
        big: y3 && BIGS[y3.panel] ? { open: bigKey === "ins" + i, what: BIGS[y3.panel].what, toggle: () => bigToggle("ins" + i) } : null,
        swap: () => [...effectKinds().map(([nm, k]) => ({ label: nm, on: kind === k, pick: () => send("w_insert", t, i, k) })), { label: "NOTHING: TAKE IT OUT", pick: () => { send("w_insert", t, i, 0); deviceLetGo(); } }] }));
    }
    if (n < 4) {                                      // room for another: drop an effect here, or click for the list
      fits(30);
      const ax = x, ay = y, over = hit(x, y, 30, h, { tip: "An empty place for an effect. Drag one here from the browser, or click for the list",
        click: () => openMenu(ox + ax, ay + 14, "ADD AN EFFECT", effectKinds().map(([nm, k]) => ({ label: nm, pick: () => { send("w_insadd", t, -1, k); sayDone("ADDED " + nm + " TO " + name); } }))) });
      for (let i = 0; i < h; i += 4) { rect(x, y + i, 1, 2, over ? c : GREY); rect(x + 29, y + i, 1, 2, over ? c : GREY); }
      for (let i = 0; i < 30; i += 4) { rect(x + i, y, 2, 1, over ? c : GREY); rect(x + i, y + h - 1, 2, 1, over ? c : GREY); }
      text(x + 12, y + 4, "+", over ? c : INK);
      [..."FX"].forEach((ch, i) => text(x + 12, y + 18 + i * 9, ch, over ? c : DIM));
      devRects.push({ kind: "add", slot: n, x: ox + x, w: 30, y, h }); x += 34;
    }
    fits(4 * GW + 8);
    add("mix", 0, device(x, y, 4 * GW + 8, h, "mix", "MIX", (bx, by) => { [...mix.values()].forEach((p, i) => knobCell(3, p, bx + i * GW, by, sendName(p.label), GW)); }, { acc: ACC.mix, help: helpText("mix") }));
    if (carry && drag && drag.moved && (carry.mmove != null || carry.kind === "midi effect")) {      // where the carried MIDI effect would land: moved along, or brought from the browser
      const at = mfxAt(), next = devRects.find((d) => (d.kind === "mfx" && d.slot >= at) || d.kind === "madd" || d.kind === "sound");
      if (at >= 0 && next) rect(next.x - ox - (next.lead || 0) - 3, next.y, 2, next.h, MIDIC);
    }
    if (carry && drag && drag.moved && (carry.move != null || carry.kind === "effect")) {      // where the carried effect would land
      const at = insertAt(), next = devRects.find((d) => (d.kind === "ins" && d.slot >= at) || d.kind === "add" || d.kind === "mix");
      if (at >= 0 && next) rect(next.x - ox - 3, next.y, 2, next.h, c);
    }
  }
  g.restore(); clipTo(null);
  barW = Math.max(widest, x + scrollX);
  const sy = STRIPY - 9, max = Math.max(0, barW - W);
  scrollX = Math.max(0, Math.min(max, scrollX));
  if (!PHONE) {                                         // (a phone has the devices' map over them: phoneDevices)
  rect(0, sy - 1, W, 10, PAPER);                       // the bar's own ground, over the devices: a clean box, nothing showing through (the owner, 7 December 2026)
  rect(0, sy - 1, W, 1, LINE);
  dith(0, sy, W, 8, "d25");
  if (max > 0) {
    const tw2 = Math.round(W * W / barW), tx = Math.round(scrollX / max * (W - tw2));
    fillr(tx, sy + 1, tw2, 6, GREY);
    hit(0, sy, W, 8, { tip: "Scroll the devices. Or turn the wheel, or drag with the middle button", start: () => scrollX, drag: (d, v0) => { scrollX = v0 + d.dx * barW / W; } });
  }
  }
  hits.push({ x: OX, y: BARY, w: W, h: STRIPY - BARY, wheel: (dx, dy) => { scrollX += Math.abs(dx) > Math.abs(dy) ? dx : dy; }, pan: { start: () => scrollX, drag: (d, v0) => { scrollX = v0 - d.dx; } } });
}
