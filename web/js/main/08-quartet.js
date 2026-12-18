// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- QUARTET (docs/DEVICES-PLAN.md 5.2)
// ---- QUARTET, four oscillators, paraphonic, semi-modular (docs/DEVICES-PLAN.md 5.2). Its front: the four waves, the
// mixer, the two filters' curves with the space between them, the two envelopes, LFO 1 and 2, the delay, and PATCH,
// the cables in use. FLIP turns it to its back: the ten sections with their points, as the instrument is patched,
// and the cables hanging between them. Ids are core/quartet.h's QT_*: a cable k is QC + 3k (from), + 1 (to), + 2 (depth).
const QC = 50, QNC = 16, QO_N = 42, QI_N = 59;       // (core/quartet.h: the outputs and the inputs, each with NONE)
const QCOL = ["#f07a28", "#2cc6d2", "#f2d22e", "#4bd26b", "#ef5fa7", "#9b7cf2", "#eae6d4", "#ef4b3f"];      // a cable's colour, by its number
// the back, section by section: its name, columns, and its points [label, out?, point id, column, row]
const QSEC = [
  ["KEYS", 2, [["PITCH", 1, 1, 0, 0], ["GATE", 1, 2, 1, 0], ["VEL", 1, 3, 0, 1], ["PRESS", 1, 4, 1, 1]]],
  ["LFO 1", 3, [["RATE", 0, 1, 0, 0], ["SYNC", 0, 2, 1, 0], ["WAVE", 1, 5, 0, 1], ["S&H", 1, 6, 1, 1], ["NOISE", 1, 7, 2, 1]]],
  ["OSCILLATORS", 4, [0, 1, 2, 3].flatMap((k) => [["PITCH", 0, 3 + 3 * k, k, 0], ["FM", 0, 4 + 3 * k, k, 1], ["PWM", 0, 5 + 3 * k, k, 2], ["OSC " + (k + 1), 1, 8 + k, k, 3]])],
  ["MIXER", 3, [["1", 0, 15, 0, 0], ["2", 0, 16, 1, 0], ["3", 0, 17, 2, 0], ["4", 0, 18, 0, 1], ["NOISE", 0, 19, 1, 1], ["OUT", 1, 12, 2, 2]]],
  ["FILTERS", 3, [["IN 1", 0, 20, 0, 0], ["IN 2", 0, 21, 1, 0], ["AMT", 0, 24, 2, 0], ["CUT 1", 0, 22, 0, 1], ["CUT 2", 0, 23, 1, 1], ["OUT 1", 1, 13, 0, 2], ["OUT 2", 1, 14, 1, 2]]],
  ["ENVELOPES", 2, [["F TRG", 0, 25, 0, 0], ["A TRG", 0, 26, 1, 0], ["F ENV", 1, 15, 0, 1], ["A ENV", 1, 17, 1, 1], ["F END", 1, 16, 0, 2], ["A END", 1, 18, 1, 2]]],
  ["OUTPUT", 2, [["IN 1", 0, 27, 0, 0], ["IN 2", 0, 28, 1, 0], ["CV 1", 0, 29, 0, 1], ["CV 2", 0, 30, 1, 1]]],
  ["DELAY", 4, [["IN 1", 0, 31, 0, 0], ["IN 2", 0, 32, 1, 0], ["TIME1", 0, 33, 2, 0], ["TIME2", 0, 34, 3, 0], ["FB 1", 0, 35, 0, 1], ["FB 2", 0, 36, 1, 1], ["MIX", 0, 37, 2, 1]]],
  ["ATTEN", 3, [0, 1, 2].flatMap((k) => [["IN", 0, 38 + 2 * k, k, 0], ["CV", 0, 39 + 2 * k, k, 1], ["OUT " + (k + 1), 1, 19 + k, k, 2]])],
  ["LFO 2", 2, [["RATE", 0, 44, 0, 0], ["TRI", 1, 22, 0, 1], ["SQR", 1, 23, 1, 1]]],
];
const QCELL = 30, QROW = 26, QGAP = 6;
// what is joined inside with nothing plugged in (5.2): the keys into oscillator 1, each oscillator and the noise into its
// mixer channel, the mixer into filter 1, the filters into the amplifiers, the gate into both envelopes, the amp
// envelope into both amplifiers' CV. [output, input]
const QJOIN = [[1, 3], [8, 15], [9, 16], [10, 17], [11, 18], [7, 19], [12, 20], [2, 25], [2, 26], [17, 30]];
// what is joined inside as FILT MODE and SPLIT have it: SERIES filter 1 into filter 2 and filter 2 into both amplifiers,
// PARALLEL the mixer into both filters and both into both amplifiers, STEREO the mixer into both and each into its own;
// SPLIT the filter envelope on amplifier 1's CV, else the amp envelope
const qtJoins = (fmode, split) => QJOIN.concat(fmode === 0 ? [[13, 21], [14, 27], [14, 28]] : fmode === 1 ? [[12, 21], [13, 27], [14, 27], [13, 28], [14, 28]] : [[12, 21], [13, 27], [14, 28]], [[split ? 15 : 17, 29]]);
const qtDiv = (v) => ["1/32", "1/16", "1/8T", "1/8", "1/4T", "1/4", "1/2", "1 BAR"][v > 0 ? (v < 1 ? Math.floor(v * 7.99) : 7) : 0];      // TIME with SYNC, as core/quartet.c qt_div_name (review D5)
const qtFlip = new Set();                               // the tracks whose QUARTET shows its back
function qtCables() {                                    // the cables in use: { k, src, dst, depth }
  const P = (i) => par.get(i), out = [];
  for (let k = 0; k < QNC; k++) {
    const s = P(QC + 3 * k), d = P(QC + 3 * k + 1), a = P(QC + 3 * k + 2);
    if (s && d && val(s) > 0 && val(d) > 0) out.push({ k, src: val(s), dst: val(d), depth: a.v * 2 - 1, p: a });
  }
  return out;
}
const qtWords = (id) => { const y = CAT && CAT.byType.get(30), q = y && y.params.find((r) => r.id === id); return (q && q.choices) || []; };     // a point's names, from the catalogue
const qtOutName = (i) => qtWords(QC)[i] || String(i), qtInName = (i) => qtWords(QC + 1)[i] || String(i);
function qtSetCable(k, src, dst, depth) {                // a cable's three values (src 0: none)
  const P = (i) => par.get(i);
  setPar(2, P(QC + 3 * k), src / (QO_N - 1));
  setPar(2, P(QC + 3 * k + 1), dst / (QI_N - 1));
  if (depth !== undefined) setPar(2, P(QC + 3 * k + 2), (depth + 1) / 2);
}
function qtWave(x, y, w, h, wave, oct, c) {              // one oscillator's wave, an octave higher drawn as more turns
  const turns = Math.pow(2, oct - 2) * 2;
  plot(x, y, w, h, (u) => { const t = fr(u * turns); return (wave === 0 ? 4 * Math.abs(t - 0.5) - 1 : wave === 1 ? 1 - 2 * t : t < (wave === 3 ? 0.12 : 0.5) ? 1 : -1) * 0.8; }, c);
}
// QUARTET's front, as mock-up 10 draws it (docs/DEVICES-PLAN.md 11.10, 11.14): OSCILLATORS (each its wave, its wave
// key, its octave as text dragged, TUNE on 2 to 4; SYNC 2 > 1 under 1, and 3 > 2, 4 > 3 kept (11.1); MODE), MIX as five
// faders, FILTERS (the curves, CUTOFF, SPACE, RES, the mode row), ENVELOPES, DELAY (TIME, SPACE, FDBK, MIX, SYNC),
// LFO 1 (its wave, RATE, WAVE, PITCH, CUT) and PATCH "n OF 16" as two-line cards, each dragged for its depth.
// FRONT / FLIP is in the header (QUARTET's tools). GLIDE, LEVEL, ENV AMT, KEY, VCA MODE and LFO 2 are the panel's (11.14)
function drawQuartet(x, y) {
  const P = (i) => par.get(i), t = sel.t, L = S.live, DEVC = ACC.dev, GN = "#4bd26b", O = "#f07a28", Yc = "#f2d22e", PK = "#f25fa7", V = "#9b7bff";
  if (!P(QC + 3 * QNC - 1)) return;
  if (qtFlip.has(t)) { drawQuartetBack(x, y); return; }
  section(x, y, 150, "OSCILLATORS", DEVC, 128);
  const WN = ["TRI", "SAW", "SQR", "NAR"], OCTW = ["32'", "16'", "8'", "4'", "2'"];
  for (let k = 0; k < 4; k++) {
    const ox = x + k * 38, w = P(k), wv = val(w), o = P(4 + k);
    well(ox, y + 10, 36, 24, DEVC); qtWave(ox + 1, y + 11, 34, 22, wv, val(o), DEVC);
    button(ox, y + 37, 36, 10, WN[wv], false, { tip: "Oscillator " + (k + 1) + "'s wave: " + w.text + ". Click for the next" + helpOf(w), click: () => setPar(2, w, ((wv + 1) % 4) / 3), menu: pmenu(2, w) }, DEVC);
    { const ow = OCTW[val(o) - o.min] || o.text, over = turn(2, o, ox, y + 49, 36, 10, "Oscillator " + (k + 1) + " octave"); text(ox + ((36 - tw(ow)) >> 1), y + 50, ow, over ? DEVC : INK); }      // (OCT is the drawn text, dragged: 11.14)
    if (k) knobCell(2, P(7 + k), ox - 1, y + 61, "TUNE", 38);
  }
  text(x, y + 63, "SYNC", DIM);
  const syn = (k, bx, by, l) => { const p = P(10 + k), on = !!val(p); button(bx, by, 34, 10, l, on, { tip: "Sync: oscillator " + (k + 1) + " starts again with " + k + "'s every turn" + (on ? ". On: click for off" : ". Off: click for on") + helpOf(p), click: () => { setPar(2, p, on ? 0 : 1); say("OSCILLATOR " + (k + 1) + " SYNC " + (on ? "OFF." : "ON, TO " + k + ".")); }, menu: pmenu(2, p) }, DEVC); };
  syn(1, x, y + 73, "2 > 1"); syn(2, x + 76, y + 115, "3 > 2"); syn(3, x + 114, y + 115, "4 > 3");      // (2 > 1 as 10 draws it; 3 > 2 and 4 > 3 kept, 11.1)
  text(x, y + 103, "MODE", DIM);
  { let bx = x + 30; ["MONO", "DUO", "PARA"].forEach((wd, i) => { const bw = tw(wd) + 8, on = val(P(44)) === i; button(bx, y + 101, bw, 10, wd, on, { tip: "MODE " + wd + (on ? ", as it is" : ". Click for it") + helpOf(P(44)), click: () => { setPar(2, P(44), i / 2); say("MODE " + wd + "."); }, menu: pmenu(2, P(44)) }, DEVC); bx += bw + 1; }); }
  x += 159;
  section(x, y, 70, "MIX", GN, 128);
  [14, 15, 16, 17, 18].forEach((id, i) => {              // five faders: 1 2 3 4 N
    const p = P(id), fx = x + 4 + i * 13, hy = y + 13 + Math.round((1 - p.v) * 56);
    const over = turn(2, p, fx - 2, y + 11, 11, 64, i < 4 ? "Mixer " + (i + 1) : "Noise");
    rect(fx + 2, y + 13, 3, 60, WELL); fillr(fx - 1, hy, 9, 4, over ? GN : INK); text(fx + 1, y + 77, i < 4 ? String(i + 1) : "N", DIM);
  });
  x += 79;
  section(x, y, 122, "FILTERS", O, 128);
  { const cut = P(19), mode = val(P(22)), c2 = L && L.length > 33 && L[32] >= 0 ? L[32] : L && L.length > 33 && L[33] >= 0 ? L[33] : cut.v, sp = (P(21).v * 2 - 1) * 3 / 10, r1 = P(20).v, r2 = P(98) ? P(98).v : r1;
    well(x, y + 10, 122, 40, O);
    area(x + 1, y + 11, 120, 38, (u) => resp(u, c2, r2, 0), fade(O, 0.6));
    plot(x + 1, y + 11, 120, 38, (u) => resp(u, c2 + sp, r1, mode === 2 ? 0 : 2) * 2 - 1, Yc);
    pad2(x + 1, y + 11, 120, 38, 2, cut, P(20), "Filters. Drag across for the cutoff " + cut.text + ", up and down for the resonance " + P(20).text); }
  knobCell(2, P(19), x, y + 55, "CUTOFF", 41); knobCell(2, P(21), x + 41, y + 55, "SPACE", 41); knobCell(2, P(20), x + 82, y + 55, "RES", 41);
  { let bx = x; [["SERIES", 0], ["PAR", 1], ["STEREO", 2]].forEach(([wd, i]) => { const bw = tw(wd) + 8, on = val(P(22)) === i; button(bx, y + 95, bw, 10, wd, on, { tip: "Filter mode " + ["SERIES: a high-pass into a low-pass", "PARALLEL: a high-pass beside a low-pass", "STEREO: a low-pass a side"][i] + (on ? ", as it is" : ". Click for it") + helpOf(P(22)), click: () => { setPar(2, P(22), i / 2); say("FILTER MODE " + ["SERIES", "PARALLEL", "STEREO"][i] + "."); }, menu: pmenu(2, P(22)) }, O); bx += bw + 1; }); }
  x += 131;
  section(x, y, 84, "ENVELOPES", Yc, 128);
  { const f = [25, 26, 27, 28].map(P), a = [29, 30, 31, 32].map(P);
    text(x, y + 11, "FILTER", DIM); well(x, y + 20, 84, 34, Yc); envPic(x + 1, y + 21, 82, 32, f[0].v, f[1].v, f[2].v, f[3].v, L ? [L[1], L[2]] : null, 2, f);
    text(x, y + 59, "AMP", DIM); well(x, y + 68, 84, 34, Yc); envPic(x + 1, y + 69, 82, 32, a[0].v, a[1].v, a[2].v, a[3].v, L ? [L[3], L[4]] : null, 2, a); }
  x += 93;
  section(x, y, 76, "DELAY", PK, 128);
  knobCell(2, val(P(43)) ? { ...P(39), text: qtDiv(P(39).v) } : P(39), x, y + 11, "TIME", 38); knobCell(2, P(40), x + 38, y + 11, "SPACE", 38);
  knobCell(2, P(41), x, y + 49, "FDBK", 38); knobCell(2, P(42), x + 38, y + 49, "MIX", 38);
  { const sy = !!val(P(43)); button(x, y + 89, 30, 10, "SYNC", sy, { tip: "Sync: the time as a part of a beat, from a 32nd to a bar" + (sy ? ". On: click for off" : ". Off: click for on") + helpOf(P(43)), click: () => { setPar(2, P(43), sy ? 0 : 1); say("DELAY SYNC " + (sy ? "OFF." : "ON.")); }, menu: pmenu(2, P(43)) }, PK); }
  x += 85;
  section(x, y, 76, "LFO 1", V, 128);
  { const lw = val(P(35)), ph = L && L.length > 34 && L[34] >= 0 ? L[34] : 0, lf = (u) => qtLfo(lw, u);
    well(x, y + 10, 76, 22, V); plot(x + 1, y + 11, 74, 20, (u) => lf(u * 3) * 0.85, V); rect(x + 1 + Math.round(qtLfoAt(ph) * 73), y + 11, 1, 20, INK); }
  knobCell(2, P(34), x, y + 37, "RATE", 38); knobCell(2, P(35), x + 38, y + 37, "WAVE", 38);      // (WAVE a knob, SINE among its waves: 11.10)
  knobCell(2, P(36), x, y + 75, "PITCH", 38); knobCell(2, P(37), x + 38, y + 75, "CUT", 38);
  x += 85;
  const cs = qtCables();
  section(x, y, 92, "PATCH  " + cs.length + " OF 16", V, 128);
  if (!cs.length) hit(x, y + 10, 92, 110, { tip: "PATCH: no cables yet. FLIP, or the large view, to patch a cable from an output to an input" });
  cs.slice(0, 5).forEach((q, i) => {                     // two-line cards, each dragged up and down for its depth
    const yy = y + 12 + i * 22, col = QCOL[q.k & 7], over = turn(2, q.p, x, yy, 92, 20, "Cable " + (q.k + 1) + ", " + qtOutName(q.src) + " to " + qtInName(q.dst) + ": its depth, " + Math.round(q.depth * 100) + "%");
    fillr(x, yy, 92, 20, over ? GREY : OFF); rect(x, yy, 2, 20, col);
    text(x + 5, yy + 2, fitw(qtOutName(q.src), 60), col); const dp = Math.round(q.depth * 100) + "%"; text(x + 90 - tw(dp), yy + 2, dp, DIM);
    text(x + 5, yy + 11, fitw("> " + qtInName(q.dst), 85), INK);
  });
  if (cs.length > 5) text(x, y + 122, "+" + (cs.length - 5) + " MORE", DIM);
}
// The patching (docs/DEVICES-PLAN.md 9.9), one layer for both places QUARTET is patched: its back in the chain, and the
// expanded panel. pts: the points as drawn here, { key "o5"/"i12", out, id, x, y, label, chip }, in the panel's own
// dots. Only the points inside clip can be taken (what is hidden under something else never is). The cables are ropes
// (js/qtpatch.js), pinned at their points; one end of a cable, or a new cable, can be in the hand: the plug follows the
// pointer, and near a point the same function that the drop uses says which it would take, so what lights is what is
// made. floor: the lowest a rope may hang.
const qtRopes = new Map();                              // view:cable -> its rope
const QRING = [];                                       // the dots of a socket's ring, about its middle: 12 across, 2 thick
for (let dy = -6; dy <= 6; dy++) for (let dx = -6; dx <= 6; dx++) { const d = Math.hypot(dx, dy); if (d >= 3.6 && d <= 5.9) QRING.push([dx, dy]); }
let qtHold = null, qtLastLit = null;
const qtSeen = {};                                      // each view's points as last drawn (for the page's own check, ?selftest)                                      // what is in the hand: { view, k (-1 new), out (the kind it would go into), from (the key it hangs from), x, y, seat, seatAt, target }
function qtPatch(view, pts, clipR, floor) {
  const c = tcol(sel.t), cs = qtCables(), now = performance.now(), mx = mouse.x - OX, my = mouse.y;
  const vis = (p) => !clipR || (p.x >= clipR.x && p.x < clipR.x + clipR.w && p.y >= clipR.y && p.y < clipR.y + clipR.h);
  pts.forEach((p) => { p.vis = vis(p); });
  qtSeen[view] = { pts, ox: OX };
  const at = new Map(pts.map((p) => [p.key, p])), H = qtHold && qtHold.view === view ? qtHold : null;
  if (qtHold && !drag) qtHold = null;                   // (a hold that lost its drag: let go)
  let plug = null;
  if (H) {                                              // where the plug is: following the pointer, or seating itself in the point it would take
    const tg = pickPoint(pts, H.out, mx, my);
    const tk = tg ? tg.key : null;
    if (tk !== H.seat) H.seat = tk, H.seatAt = now;
    H.target = tk;
    const u = tg ? seated(H.seatAt, now) : 0;
    plug = tg ? [mx + (tg.x - mx) * u, my + (tg.y - my) * u, u] : [mx, my, 0];
  }
  const colOf = (q) => fade(QCOL[q.k & 7], 0.4 + 0.6 * Math.abs(q.depth));
  const drawRope = (r, col) => { for (let s = 1; s < r.n; s++) { const [x0, y0] = r.p[s - 1], [x1, y1] = r.p[s]; line(x0, y0, x1, y1, col); line(x0, y0 + 1, x1, y1 + 1, col); } };
  const seen = new Set();
  // the cable a press on a socket takes: of the cables in it (a MULT's, either side), the one whose rope passes
  // nearest the pointer; lit while the pointer is near, so the one taken is the one seen (the owner, 7 December 2026)
  const inSock = (r) => cs.filter((q) => (r.out ? q.src : q.dst) === r.id).map((q) => ({ q, out: r.out }));
  const nearest = (p) => {
    const all = [p, p.twin && at.get(p.twin)].filter(Boolean).flatMap(inSock);
    if (all.length < 2 || Math.hypot(mx - p.x, my - p.y) < 1.5) return all[all.length - 1] || null;      // (one cable, or the pointer dead on the socket: the newest)
    let best = null, bd = 1e9;
    const pa = Math.atan2(my - p.y, mx - p.x);
    for (const e of all) {                               // by the side the pointer is on: the rope that leaves the socket that way
      const r = qtRopes.get(view + ":" + e.q.k);
      if (!r || !r.p) continue;
      const pts2 = e.out ? r.p : [...r.p].reverse(), far = pts2.find(([x, y]) => Math.hypot(x - p.x, y - p.y) >= 10) || pts2[pts2.length - 1];
      const d = Math.abs(((Math.atan2(far[1] - p.y, far[0] - p.x) - pa) % TAU + TAU + Math.PI) % TAU - Math.PI);
      if (d < bd) bd = d, best = e;
    }
    return best || all[all.length - 1];
  };
  const hoverPt = !H && !drag ? pts.find((p) => p.vis && Math.abs(mx - p.x) <= 6 && Math.abs(my - p.y) <= 6) : null, lit = hoverPt ? nearest(hoverPt) : null;
  const caps = new Map();                                // each socket with a cable in it: the colour of the plug seated there
  cs.forEach((q) => {                                    // the cables: ropes pinned at their points; the held end at the plug
    const A = at.get("o" + q.src), B = at.get("i" + q.dst);
    if (!A || !B) return;
    const held = H && H.k === q.k, a = held && H.out ? [plug[0], plug[1]] : [A.x, A.y], b = held && !H.out ? [plug[0], plug[1]] : [B.x, B.y];
    const key = view + ":" + q.k; seen.add(key);
    const r = qtRopes.get(key) || qtRopes.set(key, new Rope(16)).get(key);
    r.step(a, b, floor);
    drawRope(r, lit && lit.q.k === q.k ? INK : colOf(q));
    if (!(held && H.out)) caps.set("o" + q.src, lit && lit.q.k === q.k ? INK : QCOL[q.k & 7]);
    if (!(held && !H.out)) caps.set("i" + q.dst, lit && lit.q.k === q.k ? INK : QCOL[q.k & 7]);
    if (!held) {                                         // the rope's lowest point: dragged up and down for its depth
      const [lx, ly] = r.lowest();
      grab(Math.round(lx), Math.round(Math.min(ly, floor - 3)), 2, null, q.p, 40, 60, "Cable " + (q.k + 1) + ", " + qtOutName(q.src) + " to " + qtInName(q.dst) + ", " + Math.round(q.depth * 100) + "%. Drag up or down for its depth; drag either plug off its point to move it or pull it out", true);      // (no square drawn there: the owner, 7 December 2026; the low point is still dragged for its depth)
    }
  });
  if (H && H.k < 0) {                                    // a new cable: a rope from the point it began at to the plug
    const F = at.get(H.from), key = view + ":new";
    if (F) { const r = qtRopes.get(key) || qtRopes.set(key, new Rope(16)).get(key); r.step([F.x, F.y], [plug[0], plug[1]], floor); drawRope(r, c); seen.add(key); }
  }
  for (const k of [...qtRopes.keys()]) if (k.startsWith(view + ":") && !seen.has(k)) qtRopes.delete(k);
  pts.forEach((p) => {                                   // the points, over the ropes: every one an open socket; an output's ring brighter and its name on a filled chip
    if (!p.vis) return;
    const want = H && !!p.out === !!H.out, aim = H && H.target === p.key, plugged = cs.some((q) => (p.out ? q.src : q.dst) === p.id);
    const ring = aim ? INK : want ? c : H ? fade(GREY, 0.5) : p.out ? INK : GREY;
    const pHelp = HELP.controls && HELP.controls["QUARTET/" + (p.out ? "OUT " + qtOutName(p.id) : "IN " + qtInName(p.id))];      // what it carries and why it is patched
    const over = hit(p.x - 6, p.y - 6, 13, 13, { tip: (p.out ? "Output " : "Input ") + p.label + (p.mod ? " of " + p.mod : "") + ". " + (pHelp ? pHelp + "\n" : "") + (plugged ? (p.out ? "Its cable's plug: drag it off to move that end or pull it out; a new cable from it is drawn from its name" : "Its cable's plug: drag it off to move that end or pull it out; a second cable into it is drawn from an output") : "Drag to " + (p.out ? "an input" : "an output") + " to make a cable"),
      start: () => {                                     // (a MULT's point is an input and an output at once: a plug in either is picked up first; of several, the lit one)
        const e = nearest(p);
        if (e) {
          const q = e.q;
          qtHold = { view, k: q.k, out: e.out, from: e.out ? "i" + q.dst : "o" + q.src, seat: null, seatAt: now, target: null };
          say("CABLE " + (q.k + 1) + "'S " + (e.out ? "OUTPUT" : "INPUT") + " END IN THE HAND.");
          return 0;
        }
        qtHold = { view, k: -1, out: !p.out, from: p.key, seat: null, seatAt: now, target: null };
        return 0;
      }, drag: () => {}, end: () => qtRelease(view) });
    fillr(p.x - 3, p.y - 3, 7, 7, OFF);                  // the socket: a thick ring round a dark hole, an output's brighter (picture 20)
    for (const [dx, dy] of QRING) rect(p.x + dx, p.y + dy, 1, 1, over && !H ? c : p.out && !p.twin && !H ? INK : p.twin && !H ? GREY : ring);      // (a MULT's point, both at once, as an input's)
    { const cap = caps.get(p.key) || (p.twin && caps.get(p.twin));      // a cable in it: its plug seated there, a cap of the cable's colour over the hole
      if (cap) { for (let dy = -4; dy <= 4; dy++) for (let dx = -4; dx <= 4; dx++) if (Math.hypot(dx, dy) <= 4.3) rect(p.x + dx, p.y + dy, 1, 1, cap);
        rect(p.x - 2, p.y - 2, 2, 1, fade(INK, 0.7)); rect(p.x, p.y, 1, 1, PAPER); } }
    if (aim) { const u = seated(H.seatAt, now); if (u < 1) for (let a = 0; a < 24; a++) { const t = a / 24 * TAU, rr = 5 + 4 * u; rect(Math.round(p.x + rr * Math.cos(t)), Math.round(p.y + rr * Math.sin(t)), 1, 1, fade(INK, 1 - u)); } }      // the ring flashes as the plug seats
    const lw = tw(p.label), ly = p.y + 8;
    if (p.label) {
      if (p.out) {
        fillr(p.x - Math.max(7, (lw >> 1) + 2), ly, Math.max(14, lw + 4), 9, aim ? INK : want ? c : H ? fade(GREY, 0.5) : plugged ? c : GREY); text(p.x - (lw >> 1), ly + 1, p.label, PAPER);
        if (!H) hit(p.x - Math.max(7, (lw >> 1) + 2), ly, Math.max(14, lw + 4), 9, { tip: "Output " + p.label + (p.mod ? " of " + p.mod : "") + ": drag from its name for a new cable from it" + (HELP.controls && HELP.controls["QUARTET/OUT " + qtOutName(p.id)] ? "\n" + HELP.controls["QUARTET/OUT " + qtOutName(p.id)] : ""),
          start: () => { qtHold = { view, k: -1, out: false, from: p.key, seat: null, seatAt: now, target: null }; return 0; }, drag: () => {}, end: () => qtRelease(view) });
      } else text(p.x - (lw >> 1), ly + 1, p.label, aim ? INK : want ? c : H ? fade(GREY, 0.6) : DIM);
    }
  });
  if (H) {                                               // the plug in the hand: its barrel and its tip, pushed in as it seats
    const [px, py, u] = plug, col = H.k >= 0 ? QCOL[H.k & 7] : c, lift = Math.round(9 * (1 - u));
    rect(Math.round(px) - 2, Math.round(py) - 13 - lift + 4, 5, 9, col); rect(Math.round(px) - 1, Math.round(py) - 4 - lift + 4, 3, 4 - Math.round(3 * u) + 1, INK);
    if (!H.target) rect(Math.round(px) - 2, Math.round(py) - 1, 5, 1, fade(col, 0.4));
  }
}
// what is in the hand let go: into the point it was seating in, made (or that end moved there); anywhere else it falls
// away (a cable picked up is pulled out). The point is the one that was lit: the frame's own pick
function qtRelease(view) {
  const H = qtHold;
  qtHold = null;
  qtLastLit = H ? H.target : null;
  if (!H || H.view !== view) return;
  const tk = H.target, cs = qtCables();
  if (H.k >= 0) {
    const q = cs.find((r) => r.k === H.k);
    if (!q) return;
    if (tk && tk[0] === (H.out ? "o" : "i")) {
      const id = +tk.slice(1), src = H.out ? id : q.src, dst = H.out ? q.dst : id;
      if (src === q.src && dst === q.dst) return say("CABLE " + (q.k + 1) + " PUT BACK.");
      if (qtSelfFeed(src, dst)) return say("A MULT CANNOT FEED ITSELF: CABLE " + (q.k + 1) + " STAYS WHERE IT WAS.");
      qtSetCable(H.k, src, dst); say("CABLE " + (H.k + 1) + " MOVED: " + qtOutName(src) + " TO " + qtInName(dst) + ".");
    } else { qtSetCable(H.k, 0, 0); say("CABLE " + (H.k + 1) + " PULLED OUT."); }
    return;
  }
  if (!tk) return say("LET GO IN THE OPEN: NO CABLE MADE.");
  const from = +H.from.slice(1), to = +tk.slice(1), src = H.out ? to : from, dst = H.out ? from : to;
  const P = (i) => par.get(i);
  if (qtSelfFeed(src, dst)) return say("A MULT CANNOT FEED ITSELF: NO CABLE MADE.");
  let k = -1;
  for (let j = 0; j < QNC && k < 0; j++) if (val(P(QC + 3 * j)) === 0 || val(P(QC + 3 * j + 1)) === 0) k = j;
  if (k < 0) return say("ALL SIXTEEN CABLES ARE IN USE: PULL ONE OUT FIRST.");
  qtSetCable(k, src, dst, 1);
  { const nr = qtRopes.get(view + ":new");
    if (nr) {                                            // (a cable's rope runs from its output to its input: one begun at an input is turned round)
      if (H.from[0] === "i" && nr.p) { nr.p.reverse(); nr.q.reverse(); [nr.a, nr.b] = [nr.b, nr.a]; }
      qtRopes.set(view + ":" + k, nr); qtRopes.delete(view + ":new");
    } }      // the new cable keeps the rope it was drawn with: it does not drop and settle again
  say("CABLE " + (k + 1) + ": " + qtOutName(src) + " TO " + qtInName(dst) + ".");
}
