// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- FM TONE, FIZZ's four-operator FM voice (docs/M0-AUDIT.md 102). It has 115 values, as FIZZ has, so its panel is
// in two parts: at the left the algorithm, always in view (the four operators as boxes, each showing its ratio, a line
// from each one that shapes to the one it shapes, the ones that are heard filled); at the right one group of its values
// at a time, chosen by the words between them. Each group has its own picture. The ids are FIZZ's (QD_QP_*).
// TN_ALGO: algorithms 1 to 8 as the engine has them (tn_algo): for C, A, B1 and B2 which operators shape it (bit 0 C ..
// bit 3 B2); the one that feeds itself; the ones heard at each end of MIX.
const TN_ALGO = [[[6, 0, 8, 0], 1, 1, 4], [[2, 0, 8, 0], 3, 1, 4], [[2, 0, 2, 2], 1, 9, 4], [[2, 4, 8, 0], 3, 1, 4], [[2, 12, 0, 0], 2, 1, 2], [[10, 0, 10, 0], 1, 1, 4], [[2, 0, 8, 0], 1, 3, 12], [[2, 0, 0, 0], 2, 9, 4]];
const TN_TABS = [["ENV", "The two operator envelopes: A shapes operator A, B shapes B1 and B2"],
  ["FILTER", "The filter, its envelope, and the base-width filter"], ["AMP", "The level envelope, drive and the crusher"], ["LFO", "The three LFOs"], ["MOD", "Eight ways for a source to move a value"], ["VOICE", "Each operator's offset and which phases a note resets; voices, unison and glide"]];
let toneTab = 0;
// (Six groups, each drawn 336 to 364 wide in a device of one width: docs/M0-AUDIT.md 108. TONE's few values are VOICE's now.)
const isJune = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "june"; };
const isTone = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "tone"; };
// TN_LAY: where the Digitone's own diagrams stand each operator (docs/M0-AUDIT.md 105): for C, A, B1 and B2 a column
// and a row, modulators above what they shape, carriers at the foot with X and Y under them; and how many rows.
const TN_LAY = [[[[1, 2], [0, 1], [2, 1], [2, 0]], 3], [[[0, 1], [0, 0], [2, 1], [2, 0]], 2], [[[0, 1], [1, 0], [2, 1], [1, 1]], 2], [[[1, 3], [1, 2], [1, 1], [1, 0]], 4],
  [[[1, 2], [1, 1], [0, 0], [2, 0]], 3], [[[0, 1], [0, 0], [2, 1], [2, 0]], 2], [[[0, 1], [0, 0], [2, 1], [2, 0]], 2], [[[0, 1], [0, 0], [2, 1], [1, 1]], 2]];
// One wave of the sound as its values would make it, for the picture: the four operators in the algorithm's routing at
// their ratios, HARM's shaping, FEEDBACK, the two envelope levels as how deep A and B shape, MIX, then the filter. A
// likeness worked out in the page, not the engine's own arithmetic.
let toneWaveKey = "", toneWaveBuf = null;
function toneWave(P, algo) {
  const [mod, fb, ox, oy] = TN_ALGO[algo - 1], r = [1, 2, 3, 71].map((id) => parseFloat(P(id).text) || 1), ft = val(P(36));
  const key = [algo, ...r, P(4).v, P(6).v, P(7).v, P(15).v, P(19).v, ft, P(34).v].map((v) => Math.round(v * 500)).join(",");
  if (key === toneWaveKey) return toneWaveBuf;
  const W = 124, OS = 4, cyc = W * OS / 2, n = cyc * 3, out = new Float32Array(W), h = P(4).v * 2 - 1, lev = [0, P(15).v * 4, P(19).v * 4, P(19).v * 4], fbv = P(6).v * 1.6, mix = P(7).v;
  const shape = (ph, amt) => { if (amt < 0.01) return Math.sin(ph); const top = 1 + amt * 11; let v = 0; for (let k = 1; k < top + 1; k++) v += Math.sin(k * ph) / k * Math.min(1, top + 1 - k); return v * 0.75; };
  const amt = [h < 0 ? -h : 0, h > 0 ? h : 0, h > 0 ? h : 0, 0], o = [0, 0, 0, 0], was = [0, 0, 0, 0];
  const fc = 0.5 * 2 ** (P(34).v * 8), k = 1 - Math.exp(-TAU * fc / cyc);
  let l1 = 0, l2 = 0, pk = 0.02;
  for (let i = 0; i < n; i++) {
    const t = TAU * i / cyc;
    for (let q = 3; q >= 0; q--) {
      let m = q === fb ? fbv * (o[q] + was[q]) / 2 : 0;
      for (let j = 0; j < 4; j++) if (j !== q && ((mod[q] >> j) & 1)) m += o[j] * lev[j];
      was[q] = o[q]; o[q] = shape(t * r[q] + m, amt[q]);
    }
    let x = 0, yv = 0;
    for (let q = 0; q < 4; q++) { if ((ox >> q) & 1) x += o[q]; if ((oy >> q) & 1) yv += o[q]; }
    let v = (1 - mix) * x + mix * yv;
    if (ft === 1 || ft === 2 || ft === 3) { l1 += k * (v - l1); l2 += k * (l1 - l2); v = ft === 2 ? v - l1 : ft === 3 ? l2 : l1; }
    if (i >= cyc && (i - cyc) % OS === 0) { out[(i - cyc) / OS] = v; pk = Math.max(pk, Math.abs(v)); }
  }
  for (let i = 0; i < W; i++) out[i] *= 0.88 / pk;
  toneWaveKey = key; toneWaveBuf = out;
  return out;
}
// a value that is one of a few words: its name, the word, and a click that opens the list of them
function listCell(dv, p, x, y, w, label, col) {
  if (!p) return;
  if (lockStep >= 0 || mapping) return numCell(dv, p, x, y, w, label, col);
  const d = devAt(sel.t, dv), ty = d && CAT.byType.get(d.type), q = ty && ty.par.get(p.id), n = Math.round(p.max - p.min), cur = Math.round(p.v * n);
  const over = hit(x, y, w, 17, { tip: (label === p.label ? "" : p.label + ": ") + label + " " + p.text + ". Click to choose from a list",
    click: () => openMenu(mouse.x - 8, mouse.y + 6, label, Array.from({ length: n + 1 }, (_, i) => ({ label: q ? wordsOf(CAT, q, p.min + i) : String(p.min + i), on: i === cur, pick: () => { setPar(dv, p, n ? i / n : 0); say(label + " " + (q ? wordsOf(CAT, q, p.min + i) : p.min + i) + "."); } }))) });
  const v = fitv(p.text, w - 8);
  text(x, y, fitw(label, w - 1), over ? INK : DIM); text(x, y + 9, v, col);
  rect(x + tw(v) + 3, y + 11, 5, 1, over ? INK : DIM); rect(x + tw(v) + 4, y + 12, 3, 1, over ? INK : DIM); rect(x + tw(v) + 5, y + 13, 1, 1, over ? INK : DIM);      // a small arrowhead: it opens a list
  if (over) rect(x, y + 17, tw(v), 1, INK);
}
function drawTone(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t), A = level();
  if (!P(114)) return;
  const algo = Math.max(1, Math.min(8, val(P(0)))), [mod, fb, ox, oy] = TN_ALGO[algo - 1], opId = [1, 2, 3, 71], opNm = ["C", "A", "B1", "B2"], [lay, rows] = TN_LAY[algo - 1];
  // ---- the algorithm, as the Digitone draws it; under it the algorithm's number, the three ratios, and MIX
  section(x, y, 172, "ALGORITHM", ACC.dev);
  const BW = 28, BH = 11, mixv = P(7).v, bx = (i) => x + 28 + lay[i][0] * 44, by = (i) => y + 13 + Math.round(lay[i][1] * 47 / (rows - 1)), lc = fade(FG, 0.8), foot = y + 71;
  const b1 = val(P(3)), b2 = val(P(71)), nb = Math.round(P(3).max) + 1;      // RATIO B is one value, as FIZZ has it: B1's step times nineteen and B2's, B2 the fast hand
  const pairDrag = (hx, hy, hw, hh, what) => {
    let s1 = b1, s2 = b2;
    return hit(hx, hy, hw, hh, { tip: what + ": B2 " + P(71).text + ", B1 " + P(3).text + ". One value for the pair: drag up or down and B2 steps, B1 one step each time B2 comes round",
      start: () => b1 * nb + b2, drag: (d, v0) => { const v = Math.max(0, Math.min(nb * nb - 1, v0 + Math.round(upOf(d) / 5))), n1 = Math.floor(v / nb), n2 = v % nb;
        if (n2 !== s2) setInt(2, P(71), s2 = n2); if (n1 !== s1) setInt(2, P(3), s1 = n1); } });
  };
  let lane = 0;
  const flow = (pts, k) => {                            // a line through those corners; a dot runs along it while the track sounds
    let span = 0;
    for (let i = 1; i < pts.length; i++) { const [ax, ay] = pts[i - 1], [qx, qy] = pts[i]; rect(Math.min(ax, qx), Math.min(ay, qy), Math.abs(qx - ax) + 1, Math.abs(qy - ay) + 1, lc); span += Math.abs(qx - ax) + Math.abs(qy - ay); }
    if (A <= 0.03 || !span) return;
    let q = (now / 22 + k * 9) % span;
    for (let i = 1; i < pts.length; i++) { const [ax, ay] = pts[i - 1], [qx, qy] = pts[i], l = Math.abs(qx - ax) + Math.abs(qy - ay);
      if (q <= l) { rect(Math.round(ax + Math.sign(qx - ax) * q) - 1, Math.round(ay + Math.sign(qy - ay) * q) - 1, 3, 3, c); return; } q -= l; }
  };
  for (let i = 0; i < 4; i++) for (let m = 0; m < 4; m++) if (i !== m && ((mod[i] >> m) & 1)) {      // each line: out of the foot of the one that shapes, into the head of the one shaped
    const sx = bx(m) + BW / 2, sy = by(m) + BH, tx = bx(i) + BW / 2, ty = by(i);
    if (sx === tx) flow([[sx, sy], [tx, ty - 1]], lane);
    else { const dir = Math.sign(tx - sx), my = ty - 4 - (lane % 3) * 3; flow([[sx + dir * 7, sy], [sx + dir * 7, my], [tx - dir * 7, my], [tx - dir * 7, ty - 1]], lane); }
    const ax = sx === tx ? tx : tx - Math.sign(tx - sx) * 7;
    rect(ax - 1, ty - 2, 3, 1, lc); rect(ax - 2, ty - 3, 5, 1, lc);
    lane++;
  }
  for (let i = 0; i < 4; i++) {
    const p = P(opId[i]), heard = ((ox | oy) >> i) & 1, far = heard && !((ox >> i) & 1) ? mixv : heard && !((oy >> i) & 1) ? 1 - mixv : 1;      // an end of MIX turned away from is fainter
    const X = bx(i), Y = by(i), what = "Operator " + opNm[i] + (heard ? ", heard at " + (((ox >> i) & 1) ? "X" : "Y") : ", which shapes another");
    const over = i < 2 ? turn(2, p, X, Y, BW, BH, what + ". Its ratio") : pairDrag(X, Y, BW, BH, what + ". RATIO B");
    if (heard) { fillr(X, Y, BW, BH, fade(c, 0.35 + 0.65 * far)); if (over) box(X, Y, BW, BH, INK); } else { fillr(X, Y, BW, BH, PAPER); box(X, Y, BW, BH, over ? c : FG); }
    text(X + ((BW - tw(opNm[i])) >> 1), Y + 2, opNm[i], heard ? PAPER : INK);
    if (heard) {                                        // what is heard goes down to X or to Y
      const end = (ox >> i) & 1 ? "X" : "Y", low = lay[i][1] === rows - 1, lx = low ? X + BW / 2 : X + BW + 6;
      if (low) flow([[lx, Y + BH], [lx, foot]], 5 + i); else flow([[X + BW, Y + 5], [lx, Y + 5], [lx, foot]], 5 + i);
      text(lx - 2, foot + 2, end, (end === "X" ? mixv < 0.5 : mixv >= 0.5) ? INK : DIM);
    }
    if (i === fb) {                                     // the one that feeds itself: a loop at its side, a dot going round it when FEEDBACK is up
      const fx = X - 7, fy = Y + 2, fv = P(6).v;
      box(fx, fy, 8, 7, fv > 0.01 ? c : GREY);
      if (fv > 0.01) { const q = Math.floor(now / (170 - fv * 120)) % 4; rect(fx + (q === 1 || q === 2 ? 5 : 0), fy + (q >= 2 ? 4 : 0), 3, 3, INK); }
    }
  }
  numCell(2, P(0), x, y + 84, 28, "ALGO", c, "", "Algorithm: which operators shape which, and which are heard. Eight of them");
  numCell(2, P(1), x + 30, y + 84, 42, "RATIO C", c); numCell(2, P(2), x + 74, y + 84, 42, "RATIO A", c);
  { const bo = pairDrag(x + 118, y + 84, 54, 24, "RATIO B");      // as the Digitone and FIZZ show the pair: B2, the one that steps first, on top; B1 under it
    text(x + 118, y + 84, "RATIO B", bo ? INK : DIM);
    text(x + 118, y + 92, P(71).text, c); text(x + 118 + 30, y + 92, "B2", bo ? INK : DIM);
    text(x + 118, y + 100, P(3).text, c); text(x + 118 + 30, y + 100, "B1", bo ? INK : DIM); }
  { const names = (bits) => opNm.filter((_, i) => (bits >> i) & 1).join("+") || "-", mx = x + 4 + Math.round(mixv * 163), mt = "MIX " + P(7).text;      // MIX: what is heard at X, at Y, and where it stands between them
    rect(x - 2, y + 109, 176, 1, fade(FG, 0.3));
    text(x, y + 112, "X " + names(ox), mixv < 0.5 ? INK : DIM); text(x + 172 - tw(names(oy) + " Y"), y + 112, names(oy) + " Y", mixv >= 0.5 ? INK : DIM);
    text(x + ((172 - tw(mt)) >> 1), y + 112, mt, c);
    rect(x + 4, y + 125, 164, 1, fade(FG, 0.6)); fillr(mx - 3, y + 122, 7, 7, c);
    pad2(x, y + 110, 172, 20, 2, P(7), null, "Mix " + P(7).text + ": between what is heard at X (" + names(ox) + ") and at Y (" + names(oy) + "). Drag across"); }
  x += 180;
  const K = (id, kx, ky, l, cw = 38) => knobCell(2, P(id), kx, ky, l || P(id).label, cw), N = (id, nx, ny, w = 44, l) => numCell(2, P(id), nx, ny, w, l || P(id).label, c);
  // ---- the wave: the sound itself while it plays, at rest the wave its values would make; and the three knobs that shape it most
  section(x, y, 124, "WAVE", ACC.ok);
  hit(x, y + 12, 124, 46, { tip: "The wave. While the track sounds, the sound itself; at rest, one made here from the algorithm, the ratios, HARM, FEEDBACK, the envelopes' levels, MIX and the filter: a likeness of what a note would be" });
  rect(x, y + 35, 124, 1, fade(FG, 0.25));
  if (A < 0.03 || !scope(x, y + 12, 124, 46, S.scope)) { const wv = toneWave(P, algo); plot(x, y + 12, 124, 46, (u) => wv[Math.min(123, Math.round(u * 123))]); }
  [[4, "HARM"], [6, "FEEDBK"], [5, "DETUNE"]].forEach(([id, l], i) => K(id, x + 2 + i * 40, y + 66, l, 40));
  x += 132;
  // ---- which group of values
  TN_TABS.forEach(([nm, tip], i) => button(x, y + i * 21 + 2, 44, 16, nm, toneTab === i, { tip: tip + (toneTab === i ? ". Shown now" : ". Click to show it"), click: () => { toneTab = i; } }, c));
  x += 54;
  const lfoWave = (w, u) => { const t = fr(u); return w === 0 ? 1 - 4 * Math.abs(t - 0.5) : w === 1 ? Math.sin(TAU * t) : w === 2 ? (t < 0.5 ? 1 : -1) : w === 3 ? 1 - 2 * t : w === 4 ? 2 * t - 1 : w === 5 ? 2 * Math.exp(-4 * t) - 1 : 2 * scene.hash(Math.floor(u * 8), 3, 7) - 1; };
  if (toneTab === 0) {                           // ENV: A and B, each a rise to its level and a fall to its end
    [[12, "ENV A", [28], ["A KEY"], ACC.clip], [16, "ENV B", [29, 72], ["B1 KEY", "B2 KEY"], ACC.fx]].forEach(([b, title, keys, kl, col], e) => {
      const sx = x + e * 168, at = P(b), de = P(b + 1), en = P(b + 2), lv = P(b + 3), dl = P(e ? 24 : 20);
      section(sx, y, 160, title, col);
      const ta = 0.02 + at.v * 0.3, td = 0.03 + de.v * 0.35, d0 = dl.v * 0.2;
      area(sx, y + 12, 160, 40, (u) => u < d0 ? 0 : (u - d0 < ta ? (u - d0) / ta : en.v + (1 - en.v) * Math.exp(-(u - d0 - ta) / td)) * Math.max(0.04, lv.v));
      rect(sx, y + 51, 160, 1, fade(FG, 0.5));
      grab(sx + Math.round((d0 + ta) * 159), y + 51 - Math.round(Math.max(0.04, lv.v) * 39), 2, at, lv, 160 * 0.3, 40, title + ". Drag across for its attack " + at.text + ", up and down for its level " + lv.text);
      grab(sx + Math.min(157, Math.round((d0 + ta + td * 2) * 159)), y + 51 - Math.round(en.v * Math.max(0.04, lv.v) * 39), 2, de, en, 160 * 0.35, 40, title + ". Drag across for its decay " + de.text + ", up and down for where it ends " + en.text);
      [[b, "ATK"], [b + 1, "DEC"], [b + 2, "END"], [b + 3, "LEVEL"]].forEach(([id, l], i) => K(id, sx + i * 40, y + 58, l, 40));
      [[e ? 24 : 20, "DELAY"], [e ? 25 : 21, "TRIG"], [e ? 26 : 22, "RESET"]].forEach(([id, l], i) => N(id, sx + i * 36, y + 94, 34, l));
      keys.forEach((id, i) => N(id, sx + 108, y + 94 + i * 18, 50, kl[i]));
    });
    x += 336;
  } else if (toneTab === 1) {                           // FILTER
    const ft = val(P(36)), off = ft === 0;
    section(x, y, 132, "FILTER", ACC.fx);
    if (off) { rect(x, y + 36, 132, 1, GREY); hit(x, y + 12, 132, 48, { tip: "The filter is off: F TYPE under this picture chooses a kind" }); }
    else if (ft === 5 || ft === 6) { area(x, y + 12, 132, 48, (u) => 0.5 + 0.45 * (ft === 5 ? 1 : -1) * Math.cos(TAU * u * (2 + P(34).v * 10)) * (0.3 + 0.7 * P(35).v)); pad2(x, y + 12, 132, 48, 2, P(34), P(35), "Comb filter. Drag across for its frequency " + P(34).text + ", up and down for its resonance " + P(35).text); }
    else filterPic(x, y + 12, 132, 48, 2, P(34), P(35), ft === 2 ? 2 : ft === 4 || ft === 7 ? 1 : 0, -1);
    [[34, "FREQ"], [35, "RESO"]].forEach(([id, l], i) => K(id, x + i * 40, y + 64, l, 40));
    listCell(2, P(36), x + 84, y + 64, 48, "F TYPE", c); N(80, x + 84, y + 84, 48, "F SHAPE");
    N(81, x, y + 104, 40, "F GAIN"); N(39, x + 44, y + 104, 40, "KEY TRK");
    x += 140;
    section(x, y, 124, "FILTER ENV", ACC.clip);
    const [fa, fd, fs, frl] = [30, 31, 32, 33].map(P);
    envPic(x, y + 12, 124, 48, fa.v, fd.v, fs.v, frl.v, NOTE, 2, [fa, fd, fs, frl]);
    [fa, fd, fs, frl].forEach((p, i) => knobCell(2, p, x + i * 31, y + 64, "ADSR"[i], 31));
    N(37, x, y + 104, 58, "DEPTH"); N(38, x + 62, y + 104, 58, "DELAY");
    x += 132;
    section(x, y, 84, "BASE-WIDTH", ACC.mix);             // a second, plain filter: what lies between BASE and BASE + WIDTH passes
    const b0 = P(40).v, b1 = Math.min(1, b0 + P(41).v);
    rect(x, y + 40, 84, 1, fade(FG, 0.5)); fillr(x + Math.round(b0 * 83), y + 18, Math.max(2, Math.round((b1 - b0) * 83)), 22, fade(FG, 0.45));
    pad2(x, y + 12, 84, 34, 2, P(40), P(41), "Base-width filter. Drag across for its base " + P(40).text + ", up and down for its width " + P(41).text);
    [[40, "BASE"], [41, "WIDTH"]].forEach(([id, l], i) => K(id, x + i * 42, y + 52, l, 42));
    N(82, x, y + 96, 84, "THE FILTER COMES");
    x += 92;
  } else if (toneTab === 2) {                           // AMP
    section(x, y, 124, "AMP ENV", ACC.clip);
    const [a, d, sv, r] = [42, 43, 44, 45].map(P);
    envPic(x, y + 12, 124, 48, a.v, d.v, sv.v, r.v, NOTE, 2, [a, d, sv, r]);
    [a, d, sv, r].forEach((p, i) => knobCell(2, p, x + i * 31, y + 64, "ADSR"[i], 31));
    N(74, x, y + 104, 58, "MODE"); N(75, x + 62, y + 104, 58, "HOLD");
    x += 132;
    section(x, y, 84, "LEVEL", ACC.mix);
    K(46, x, y + 14, "LEVEL", 42); K(27, x + 42, y + 14, "VEL", 42);
    rect(x + 4, y + 62, 10, 60, WELL); fillr(x + 4, y + 122 - Math.round(A * 60), 10, Math.round(A * 60), c);      // how loud the track is now
    text(x + 20, y + 62, "NOW", DIM);
    x += 92;
    section(x, y, 124, "DRIVE + CRUSH", ACC.fx);
    const dr = P(73).v, bits = P(83).v, srr = P(84).v, stp = bits > 0.01 ? 2 + Math.round((1 - bits) * 14) : 0;
    plot(x, y + 12, 124, 40, (u) => { let v = Math.tanh(Math.sin(TAU * (srr > 0.01 ? Math.floor(u * (48 - srr * 40)) / (48 - srr * 40) : u) * 2) * (1 + dr * 8)) * 0.85; if (stp) v = Math.round(v * stp) / stp; return v; });
    [[73, "DRIVE"], [83, "BITS"], [84, "RATE"]].forEach(([id, l], i) => K(id, x + i * 41, y + 58, l, 41));
    N(79, x, y + 100, 58, "DRIVE IS"); N(85, x + 62, y + 100, 58, "CRUSH IS");
    x += 132;
  } else if (toneTab === 3) {                           // LFO: three, each its wave, moving at its speed
    for (let l = 0; l < 3; l++) {
      const b = 47 + l * 8, sx = x + l * 116, wv = val(P(b + 4)), dp = Math.abs(P(b + 7).v * 2 - 1), sp = Math.abs(P(b).v * 2 - 1);
      section(sx, y, 108, "LFO " + (l + 1) + (val(P(b + 3)) ? " > " + P(b + 3).text : ""), [ACC.dev, ACC.clip, ACC.fx][l]);
      plot(sx, y + 12, 108, 30, (u) => lfoWave(wv, u * 2 + now / 1000 * (0.2 + sp * 3) + P(b + 5).v) * (0.15 + 0.8 * dp));
      [[b, "SPEED"], [b + 7, "DEPTH"], [b + 2, "FADE"]].forEach(([id, lb], i) => K(id, sx + i * 36, y + 46, lb, 36));
      N(b + 3, sx, y + 84, 52, "DEST"); N(b + 4, sx + 56, y + 84, 50, "WAVE");
      N(b + 1, sx, y + 104, 34, "MULT"); N(b + 5, sx + 38, y + 104, 34, "PHASE"); N(b + 6, sx + 74, y + 104, 34, "TRIG");
    }
    x += 340;
  } else if (toneTab === 4) {                           // MOD: eight slots, a row each: a source, what it moves, how far
    section(x, y, 332, "MOD: SOURCE > VALUE, HOW FAR", ACC.dev);
    for (let m = 0; m < 8; m++) {
      const b = 86 + m * 3, sx = x + (m >> 2) * 168, sy = y + 14 + (m & 3) * 29, on = val(P(b)) > 0 && val(P(b + 1)) > 0, dv = P(b + 2).v * 2 - 1;
      text(sx, sy + 9, String(m + 1), on ? c : GREY);
      N(b, sx + 10, sy, 40, "SOURCE"); N(b + 1, sx + 54, sy, 44, "VALUE"); N(b + 2, sx + 102, sy, 34, "DEPTH");
      rect(sx + 140, sy + 4, 1, 14, GREY); if (on && Math.abs(dv) > 0.005) fillr(dv > 0 ? sx + 141 : sx + 140 - Math.round(-dv * 12), sy + 8, Math.max(1, Math.round(Math.abs(dv) * 12)), 6, c);
    }
    x += 340;
  } else {                                              // VOICE: how many voices a note takes, and how one note moves to the next
    section(x, y, 84, "OPERATORS", ACC.fx);             // each operator's offset, and which phases a note starts again
    [[8, "OFS C"], [9, "OFS A"], [10, "OFS B1"], [11, "OFS B2"]].forEach(([id, l], i) => N(id, x + (i & 1) * 44, y + 14 + (i >> 1) * 22, 40, l));
    listCell(2, P(23), x, y + 64, 84, "PHASE RESET", c);
    x += 92;
    section(x, y, 160, "VOICES", ACC.dev);
    const uni = val(P(111)), mono = val(P(110)) === 1, spr = P(113).v, det = P(112).v;
    for (let k = 0; k < uni; k++) {                     // a note's voices, as far apart across the left and the right as SPREAD has them
      const u = uni > 1 ? k / (uni - 1) * 2 - 1 : 0, vx = x + 80 + Math.round(u * spr * 72), wob = uni > 1 ? Math.round(Math.sin(now / 300 + k * 1.7) * det * 5) : 0;
      fillr(vx - 3, y + 26 + wob, 7, 14, A > 0.03 ? c : fade(c, 0.6));
    }
    rect(x, y + 48, 160, 1, fade(FG, 0.5)); text(x, y + 52, "L", DIM); text(x + 155, y + 52, "R", DIM);
    choice(x + 26, y + 52, 108, 2, P(110), ["POLY", "MONO"]);
    [[111, "UNISON"], [112, "DETUNE"], [113, "SPREAD"]].forEach(([id, l], i) => K(id, x + i * 42, y + 70, l, 42));
    N(114, x + 126, y + 70, 34, "PRIO");
    text(x, y + 112, mono ? "ONE VOICE: A NEW KEY TAKES IT" : "EIGHT VOICES FOR THE TRACK", DIM);
    x += 168;
    section(x, y, 96, "GLIDE", ACC.clip);
    const po = val(P(76)), gt = P(77).v;
    plot(x, y + 12, 96, 40, (u) => po ? (u < 0.15 ? -0.6 : u > 0.15 + gt * 0.7 ? 0.6 : -0.6 + 1.2 * (u - 0.15) / Math.max(0.01, gt * 0.7)) : (u < 0.5 ? -0.6 : 0.6), po ? FG : GREY);
    choice(x, y + 58, 96, 2, P(76), ["OFF", "ON", "LEGATO"]);
    K(77, x, y + 76, "TIME", 42); N(78, x + 48, y + 80, 48, "SLOPE");
    x += 96;
  }
  inkTo(DACC);
}

// ---- ELASTICAT, Elasticat's engine (docs/M0-AUDIT.md 103). At the left the sound it reads, always in view: the stretch
// it plays between two posts that are dragged, a tick at each slice, a bar where it reads, its grains while a grain warp
// runs; under it what a note does (the machine). In the middle the groups of its values, and at the right the one
// chosen. The ids are elasti.h's (EL_*).
const EL_TABS = [["WARP", "How the sound is read: fourteen ways, each with its own values"], ["PLAY", "Slices, loop keys and how a note moves the playhead"], ["FILTER", "The filter machine and its envelope"],
  ["AMP", "The level envelope, level and pan"], ["LFO", "Two LFOs, the mod envelope and four macros"], ["MOD", "Eight ways for a source to move pitch, cutoff, resonance, level or pan"]];
const EL_WARP = [[10], [10, 11], [22, 23, 24, 25, 26, 27], [16, 17, 18, 19, 20, 21], [37, 38, 17], [39, 40, 19], [34, 35, 36], [41, 42, 43, 44, 45], [46, 47], [48, 47], [16, 17, 19], [16, 17, 19], [22, 23, 24, 25, 26, 27], [37, 38]];
const EL_WARP_SAY = ["TAPE: speed and pitch move together", "TEMPO VARISPEED: the stretch is fitted to STEPS steps of the tempo", "DOMINO: slices knocked on one after another", "GRANULAR: a cloud of grains",
  "RANDOM OLA: grains that wander", "PITCH CORRECT: the speed changes, the pitch stays", "HARMONIZER: up to three intervals beside the sound", "WAVETABLE: a cycle cut from the sound, as an oscillator",
  "SPECTRAL FREEZE: the spectrum held", "FORMANT: the vowel moved, the pitch kept", "GSTRETCH: a granular stretch", "GSTRETCH 2: a smoother one", "CHOPPED: gated slices in step",
  "CLEAN STRETCH: the speed follows the tempo and PITCH moves the pitch alone, with drum hits kept sharp"];
const EL_WARPS = ["TAPE", "VARI", "DOMINO", "GRAIN", "OLA", "PITCH", "HARM", "WTBL", "FREEZE", "FORMNT", "GSTR", "GSTR2", "CHOP", "STRTCH"], EL_FILT = ["CLASSC", "MORPH", "LADDER", "COMB", "FORMNT", "SVF"];
let elTab = 0;
// ELASTICAT's picture of its sound (docs/M0-AUDIT.md 110, 116): drawn at any size, so the device and the large view
// (docs/M0-AUDIT.md 118) show and take the same things. Returns how a place in the sound lies in the picture
function elWave(x, py, W, wh, snd, big) {
  const P = (i) => par.get(i), c = tcol(sel.t), V = S.eview || new Float32Array(62), slices = val(P(0)) >= 2;
  // The picture (docs/M0-AUDIT.md 110), as Elasticat's own screen draws it: the stretch's two ends are flags that stay
  // put, and the bright part is what the engine is playing now: the whole stretch, or while a loop key is held the
  // division it holds; a sounding slice is a block of light with the sound cut out of it. Drawn close, as a sampler's is
  const rs = P(6).v, re = Math.max(rs, P(7).v), lo = rs + (re - rs) * Math.min(P(2).v, P(3).v), hi = rs + (re - rs) * Math.max(P(2).v, P(3).v);
  // the large view shows the range and no more, and is not drawn closer or further (docs/M0-AUDIT.md 124); the device's shows what its own window does
  const za = big ? rs : wz.a, zb = big ? Math.max(rs + 1e-4, re) : wz.b, zw = zb - za, X = (u) => Math.round((u - za) / zw * (W - 1)), near = (u) => u >= za - 1e-6 && u <= zb + 1e-6, nsl = val(P(28));
  const wv = big ? bigOutline(za, zb) : S.wave.subarray(4), NC = wv.length;
  const sounding = V[0] > 0, live = sounding && !slices && V[3] > V[2] + 1e-5 && (Math.abs(V[2] - lo) > 0.004 || Math.abs(V[3] - hi) > 0.004), pa = live ? V[2] : lo, pb = live ? V[3] : hi;      // what plays now
  // the lines between its slices (docs/M0-AUDIT.md 116): where the count puts each, or where the hand moved it
  const cuts = (model.tracks[sel.t] || {}).cuts || [], cutAt = (k) => k <= 0 ? 0 : k >= nsl ? 1 : cuts[k - 1] > 0 && cuts[k - 1] < 1 ? cuts[k - 1] : k / nsl;
  const sliceOf = (u) => { const f = (u - lo) / Math.max(1e-6, hi - lo); let k = 0; while (k < nsl - 1 && f + 1e-5 >= cutAt(k + 1)) k++; return k; };
  const sliceOn = (u) => { if (!sounding || !slices || u < lo || u > hi) return false; const k = sliceOf(u); for (let i = 0; i < 8; i++) { const q = V[5 + i]; if (q >= 0 && sliceOf(q) === k) return true; } return false; };
  for (let i = 0; i < W; i++) {
    const u = za + i / (W - 1) * zw, bh = snd ? Math.max(1, Math.round(wv[Math.min(NC - 1, Math.floor(i * NC / W))] / 255 * (wh - 2))) : 1;      // (a place that holds nothing: a line)
    if (sliceOn(u)) { rect(x + i, py, 1, wh, INK); rect(x + i, py + ((wh - bh) >> 1), 1, bh, PAPER); continue; }
    const inl = u >= lo && u <= hi, inp = live && u >= pa && u <= pb;
    if (inl) rect(x + i, py, 1, wh, fade(inp ? INK : c, inp ? 0.3 : 0.22));      // the loop: that part of the picture lit, and what is held of it lit more (docs/M0-AUDIT.md 111)
    rect(x + i, py + ((wh - bh) >> 1), 1, bh, inp ? INK : inl ? (live ? fade(FG, 0.6) : FG) : u >= rs && u <= re ? fade(FG, 0.35) : GREY);
  }
  if (!big) { // the range: a box round it, all four sides, with a flag in each top corner to drag
    const a2 = Math.max(0, X(rs)), b2 = Math.min(W - 1, X(re));
    if (b2 >= a2 && rs <= wz.b && re >= wz.a) { rect(x + a2, py - 1, b2 - a2 + 1, 1, c); rect(x + a2, py + wh, b2 - a2 + 1, 1, c); }
    if (near(rs)) { rect(x + X(rs), py - 1, 1, wh + 2, c); rect(x + X(rs), py - 1, 5, 4, c); }
    if (near(re)) { rect(x + X(re), py - 1, 1, wh + 2, c); rect(x + X(re) - 4, py - 1, 5, 4, c); }
  }
  if (!big && zw < 0.999) { rect(x, py + wh + 3, W, 1, GREY); rect(x + Math.round(wz.a * (W - 1)), py + wh + 2, Math.max(2, Math.round(zw * (W - 1))), 3, c); }      // drawn in close: where the part shown lies in the whole
  if (slices) for (let i = 1; i < nsl; i++) { const u = lo + (hi - lo) * cutAt(i), byHand = cuts[i - 1] > 0; if (near(u)) { rect(x + X(u), py + wh - (byHand ? 9 : 5), 1, byHand ? 9 : 5, byHand ? INK : c); if (byHand) rect(x + X(u) - 1, py + wh - 2, 3, 2, INK); } }      // (a line moved by hand stands taller, on a foot)
  if (sounding) {
    if (slices) { for (let i = 0; i < 8; i++) if (V[5 + i] >= 0 && near(V[5 + i])) rect(x + X(V[5 + i]), py, 1, wh, c); }
    else if (near(V[1])) rect(x + X(V[1]), py - 1, 1, wh + 2, live ? c : INK);
    for (let i = 0; i < Math.min(16, V[13]); i++) {      // its grains: each where it reads, as wide as it reads, as tall as it is loud
      const gp = V[14 + 3 * i], gl = V[15 + 3 * i], gv = V[16 + 3 * i], gh = Math.max(2, Math.round(gv * 14));
      if (near(gp)) fillr(x + X(gp), py + wh - 2 - gh - (i % 3) * 9, Math.max(2, Math.round(gl / zw * (W - 1))), gh, fade(c, 0.4 + 0.6 * gv));
    }
  }
  const ax = x + OX, zoomTo = (wd, u, at) => { wd = Math.max(0.002, Math.min(1, wd)); const a0 = at - u * wd; waveWin(a0, a0 + wd); };
  if (big) big({ X, lo, hi, rs, re, nsl, cutAt, slices }); else hit(x, py - 2, W, wh + 4, { tip: "The sound ELASTICAT reads" + (snd ? ", " + snd.name : ": none yet. LOAD one at the device's head, or drop a file on the page") + (zw < 0.999 ? ", drawn in close: " + Math.round(zw * 100) + " percent of it shows" : "")
      + ". Drag up to look closer and down to draw back, or turn the wheel; drag sideways to move along it. Double-click for the whole of it again. The box is the range and the lit part is the loop inside it: drag either edge of the lit part, or a flag in a corner of the box",
    cursor: "move", start: (p0) => ({ a: wz.a, wd: wz.b - wz.a, u: Math.max(0, Math.min(1, (p0.x - ax) / W)) }),
    drag: (d, s0) => { const wd = Math.max(0.002, Math.min(1, s0.wd * Math.exp(d.dy * 0.02))), a0 = s0.a + s0.u * s0.wd - s0.u * wd - d.dx / W * wd; waveWin(a0, a0 + wd); },
    wheel: (dx, dy) => { const u = Math.max(0, Math.min(1, (mouse.x - ax) / W)); if (Math.abs(dx) > Math.abs(dy)) waveWin(wz.a + dx / 600 * zw, wz.b + dx / 600 * zw); else zoomTo(zw * Math.exp(dy * 0.004), u, wz.a + u * zw); },
    dbl: () => waveWin(0, 1), ...(snd ? { menu: () => soundMenu(snd) } : {}) });
  // each end is dragged where it stands in the picture: the loop's two by their edge of the lit part, anywhere down
  // it; the range's two by the flag in their corner of the box
  const span = (W - 1) / zw * Math.max(0.05, re - rs), fwd = P(2).v <= P(3).v, pLo = fwd ? P(2) : P(3), pHi = fwd ? P(3) : P(2);
  const edge = (u, q, sp, ex, ey, ew, eh, tip, flag) => {
    if (!near(u)) return;
    const ov = hit(ex, ey, ew, eh, { tip: tip + ", " + q.text + ". Drag across" + (lockStep >= 0 ? " to lock it on " + lockWords().toLowerCase() : "") + "; double-click for its first value", cursor: "ew-resize",
      start: () => q.v, drag: (d, v0) => setPar(2, q, v0 + d.dx / sp), dbl: () => resetPar(2, q) });
    if (ov || (drag && inHand.has("2:" + q.id))) { if (flag) fillr(x + X(u) - (flag > 0 ? 0 : 4), py - 1, 5, 4, INK); else rect(x + X(u), py, 1, wh, INK); }
  };
  edge(lo, pLo, span, x + X(lo) - 3, py + 4, 7, wh - 4, "Where the loop starts: the lit part's left edge", 0);
  edge(hi, pHi, span, x + X(hi) - 3, py + 4, 7, wh - 4, "Where the loop ends: the lit part's right edge", 0);
  if (slices && nsl < 32) hit(x, py + wh - 5, W, 6, { tip: "The foot of the picture, where the slices' lines stand. Double-click to cut a new slice here: " + nsl + " slices become " + (nsl + 1) + ". Drag a line's foot to move it; right-click one to take it out", cursor: "copy",
    dbl: () => { const f = (za + (mouse.x - ax) / (W - 1) * zw - lo) / Math.max(1e-6, hi - lo); if (f > 0 && f < 1) { send("w_elcut", sel.t, 0, f, 1); say("A SLICE CUT BY HAND: " + (nsl + 1) + " SLICES."); } else say("A SLICE IS CUT INSIDE THE LOOP, THE LIT PART."); } });
  if (slices) for (let i = 1; i < nsl; i++) {             // a slice's line is dragged by its foot, at the bottom of the picture
    const u = lo + (hi - lo) * cutAt(i), byHand = cuts[i - 1] > 0, sp = (W - 1) / zw * Math.max(0.01, hi - lo);
    if (!near(u)) continue;
    const ov = hit(x + X(u) - 3, py + wh - 9, 7, 10, { tip: "The line between slices " + i + " and " + (i + 1) + (byHand ? ", moved by hand" : ", where the count of " + nsl + " puts it") + ". Drag across to move it; double-click to put it back where the count does",
      cursor: "ew-resize", start: () => cutAt(i), drag: (d, v0) => send("w_elcut", sel.t, i - 1, Math.max(0.001, Math.min(0.999, v0 + d.dx / sp))),
      dbl: () => { send("w_elcut", sel.t, i - 1, 0); say("THE LINE BETWEEN SLICES " + i + " AND " + (i + 1) + " IS BACK WHERE THE COUNT PUTS IT."); },
      menu: () => openMenu(mouse.x, mouse.y, "SLICES", [
        { label: "TAKE THIS LINE OUT", tip: "Slices " + i + " and " + (i + 1) + " become one: " + (nsl - 1) + " slices, every other line where it lies", pick: () => { send("w_elcut", sel.t, i - 1, 0, 2); say("LINE TAKEN OUT: " + (nsl - 1) + " SLICES."); } },
        { label: "THIS LINE BACK", tip: "Put this line back where the count of slices puts it", pick: () => send("w_elcut", sel.t, i - 1, 0) },
        { label: "EVERY LINE BACK", tip: "Put every line back where the count puts it: " + nsl + " slices of one length", pick: () => { send("w_elcut", sel.t, -1, 0); say("EVERY SLICE IS OF ONE LENGTH AGAIN."); } }]) });
    if (ov) rect(x + X(u), py, 1, wh, INK);
  }
  if (!big) {
    edge(rs, P(6), (W - 1) / zw, x + X(rs) - 3, py - 3, 9, 9, "Where the range starts: the box's left side", 1);
    edge(re, P(7), (W - 1) / zw, x + X(re) - 5, py - 3, 9, 9, "Where the range ends: the box's right side", -1);
  }
  if (big && slices) for (let i = 0; i < nsl; i++) {     // the large view numbers its slices
    const u = lo + (hi - lo) * cutAt(i), u2 = lo + (hi - lo) * cutAt(i + 1);
    if (near(u) && X(u2) - X(u) >= 12) text(x + X(u) + 3, py + 3, String(i + 1), sliceOn((u + u2) / 2) ? PAPER : INK);
  }
  return { X, near, lo, hi, nsl, cutAt, sliceOf, zw, slices, sounding };
}
// ELASTICAT's large view (docs/M0-AUDIT.md 118): opened from the device's head, it takes the place of the clips and
// the mixer, as Live's Wavetable opens upward. The same picture, as wide as the page; under each slice the key that
// plays it, or under the loop its loop keys; and what is set most while cutting a sound up
let elBig = false;
function elOpen() { elBig = true; }
const elHeld = new Map();                               // the keys of the large view held down by Shift or Cmd: pitch to the track they play
let elPress = null;                                     // the press that is in the picture now
const bigWin = { a: 0, b: 0 };                          // the stretch the large view shows, told to the engine, which sends its outline (S.wave2)
function bigAsk(a, b) { if (Math.abs(a - bigWin.a) < 1e-6 && Math.abs(b - bigWin.b) < 1e-6) return; bigWin.a = a; bigWin.b = b; node && node.port.postMessage({ big: { a, b } }); }
function bigOutline(a, b) {                             // the outline of that stretch: the engine's, or until it comes (and from an engine that sends none) cut from the device's
  bigAsk(a, b);
  if (S.wave2 && S.wave2.length) return S.wave2;
  const o = new Uint8Array(128), w = S.wave, whole = wz.b - wz.a > 0.999;
  if (whole) for (let i = 0; i < 128; i++) o[i] = w[4 + Math.min(127, Math.floor((a + (b - a) * (i + 0.5) / 128) * 128))];
  return o;
}
const isElasti = (t) => { const T = model && model.tracks[t]; return !!T && T.type === 0 && smpLike(T); };
const kbBase = () => isElasti(sel.t) ? 36 : 48;         // the computer's keys: on ELASTICAT the A key is C2, its first slice and its first loop key
function elUnlatch() { for (const [p, t] of elHeld) send("w_pad", t, p, 0); elHeld.clear(); }
function elClose() { elBig = false; elUnlatch(); bigAsk(0, 0); }
function drawElastiBig() {
  const P = (i) => par.get(i), c = tcol(sel.t), top = SY, h = TABY - top, t = sel.t;
  rect(0, top, W, h, PAPER);
  hit(0, top, W, h, {});                                // (nothing under it is reached)
  if (!P(114)) return;
  for (const [, ht] of elHeld) if (ht !== t) { elUnlatch(); break; }
  const shown = P(115) ? Math.round(P(115).v * 15) : 0, spath = poolOf(model.tracks[t])[shown], snd = spath ? { t, slot: shown, path: spath, name: soundName(CAT, spath) } : null;
  const x = 8, Wd = W - 16, py = top + 20, wh = Math.max(30, h - 20 - (Wd >= 700 ? 52 : 78));
  inkTo(c);                                               // its picture in the track's colour
  icon(x, top + 6, "bars", c); ntext(x + 12, top + 6, "ELASTICAT  " + (snd ? snd.name : "NO SOUND"), INK, Wd - 120);
  button(x + Wd - 44, top + 4, 44, 11, "CLOSE", false, { tip: "Close the large view: the clips and the mixer come back", click: () => { elClose(); say("LARGE VIEW CLOSED."); } }, c);
  // The picture is the keys (docs/M0-AUDIT.md 124), as Samplr's is: each slice, or each division the loop keys hold,
  // is the part of the picture it plays. Pressed it plays; dragged across, the next; with Shift or Cmd it stays held
  const keys = (G) => {
    const loopKeys = !G.slices, n = G.slices ? G.nsl : Math.min(32, Math.max(2, val(P(13)) & ~1));
    const U = (i) => G.slices ? G.lo + (G.hi - G.lo) * G.cutAt(i) : G.rs + (G.re - G.rs) * i / n, kx = (i) => x + G.X(U(i));
    const keyAt = (mx, near) => { for (let i = 0; i < n; i++) if (mx >= kx(i) && mx < kx(i + 1) + (i === n - 1 ? 1 : 0)) return i; return near ? (mx < kx(0) ? 0 : n - 1) : -1; };
    const what = loopKeys ? "Loop key " : "Slice ", WHAT = loopKeys ? "LOOP KEY " : "SLICE ";
    const down = (k) => { notePlayed(36 + k); send("w_pad", t, 36 + k, 100); }, up = (k) => send("w_pad", t, 36 + k, 0);
    const lockTo = (a, b, again) => {                   // a step is chosen: the key is put on it (again: the press is being dragged on)
      if (loopKeys) {
        // the same key again, as on Elasticat: the lock stays on the start alone, and the loop ends where it does on the other steps
        const near = (q, v) => q && q.lock === 2 && Math.abs(q.v - v) < 0.002;
        if (a === b && !again && near(P(2), a / n) && near(P(3), (a + 1) / n)) { unlockPar(2, P(3)); say(lockWords() + " LOCKED TO THE START OF " + WHAT + (a + 1) + " ALONE. PRESS IT AGAIN FOR ITS END TOO."); return; }
        setPar(2, P(2), a / n); setPar(2, P(3), (b + 1) / n); say(lockWords() + " LOCKED TO " + WHAT + (a + 1) + (b > a ? " TO " + (b + 1) : "") + "."); return;
      }
      for (const st of lockSet) { const o = 4 + st * 4, on = S.steps[o], was = S.steps[o + 1]; if (on && was === 36 + a) continue; if (on) send("w_notedel", t, sel.c, st, was); send("w_toggle", t, sel.c, st, 36 + a); }      // (the note alone comes off: the step is not taken away, and keeps its values and locks)
      say(lockWords() + " PLAYS SLICE " + (a + 1) + ".");
    };
    for (let i = 1; i < n; i++) rect(kx(i), py, 1, wh, fade(c, 0.45));      // the lines between the keys
    if (loopKeys) for (let i = 0; i < n; i++) if (kx(i + 1) - kx(i) >= 12) text(kx(i) + 3, py + 3, String(i + 1), INK);
    const ox = OX;                                      // (kept: a press and a drag come between pictures, when OX is not this view's)
    const hk = keyAt(mouse.x - ox, false), over = mouse.y >= py && mouse.y < py + wh;
    const ov = hit(x, py, Wd, wh, { cursor: "pointer",
      tip: (hk < 0 ? "The picture is the keys: press a part of it to play it" : what + (hk + 1) + " of " + n + ", the key " + noteName(36 + hk) + (loopKeys ? ": while held, the loop is this division of the range" : ": press to play it"))
        + ". Drag across for " + (loopKeys ? "every division from the first to where the hand is" : "the next slice") + "; with Shift or " + (MAC ? "Cmd" : "Ctrl") + " a key stays held, and several can be"
        + (lockStep >= 0 ? ". " + lockWords() + " is chosen: the key pressed is locked on it" + (loopKeys ? ", and pressed again locks its start alone" : "") : ". With a step chosen below, the key pressed is locked on that step"),
      start: (p0) => {
        const k = keyAt(p0.x - ox, false); elPress = null;        // (where the press fell: the pointer's last place may be a moment old)
        if (k < 0) return 0;
        if (mods.shift || mods.cmd) { const p = 36 + k; if (elHeld.has(p)) { elHeld.delete(p); up(k); } else { elHeld.set(p, t); down(k); } say(WHAT + (k + 1) + (elHeld.has(p) ? " HELD." : " LET GO.") + (elHeld.size > 1 ? " " + elHeld.size + " HELD." : "")); return 0; }
        elUnlatch();
        if (lockStep >= 0) lockTo(k, k);
        down(k); elPress = { a: k, cur: k, lock: lockStep >= 0 };
        return 0;
      },
      drag: () => {
        const q = elPress; if (!q) return;
        const k = keyAt(mouse.x - ox, true); if (k === q.cur) return;
        if (loopKeys) { if (q.cur !== q.a) up(q.cur); if (k !== q.a) down(k); } else { up(q.cur); down(k); }
        q.cur = k;
        if (q.lock) lockTo(loopKeys ? Math.min(q.a, k) : k, loopKeys ? Math.max(q.a, k) : k, true);
      },
      end: () => { const q = elPress; elPress = null; if (!q) return; up(q.cur); if (loopKeys && q.cur !== q.a) up(q.a); } });
    const lit = (k, col) => { const a = kx(k), b = kx(k + 1); if (b - a >= 3) box(a, py, b - a + 1, wh, col); };
    if (ov && over && hk >= 0 && !elPress) lit(hk, GREY);
    for (const [p] of elHeld) if (p - 36 < n) lit(p - 36, INK);
    if (elPress) { const a = loopKeys ? Math.min(elPress.a, elPress.cur) : elPress.cur, b = loopKeys ? Math.max(elPress.a, elPress.cur) : elPress.cur; box(kx(a), py, kx(b + 1) - kx(a) + 1, wh, INK); }
  };
  const G = elWave(x, py, Wd, wh, snd, keys);
  // what is set while cutting it up: laid along a row, and on a second where the page is narrow
  inkTo(INK);
  let nx = x, cy = py + wh + 6;
  const room = (w) => { if (nx + w > x + Wd && nx > x) { nx = x; cy += 26; } const at = nx; nx += w + 4; return at; };
  const N = (id, l, w = 44) => numCell(2, P(id), room(w), cy + 2, w, l, c), B = (w, label, on, o) => button(room(w), cy + 4, w, 13, label, on, o, c);
  choice(room(200), cy + 4, 200, 2, P(0), ["LOOP", "TRIG", "SLICE", "S.POLY"]); nx += 8;
  N(2, "START"); N(3, "END"); N(6, "RANGE"); N(7, "TO"); nx += 8;
  if (G.slices) {
    N(28, "SLICES"); N(29, "PLAY", 48);
    B(40, "EVEN", false, { tip: "Every line back where the count puts it: " + G.nsl + " slices of one length. To cut a slice by hand, double-click the foot of the picture; drag a line's foot to move it; right-click it to take it out",
      click: () => { send("w_elcut", sel.t, -1, 0); say("EVERY SLICE IS OF ONE LENGTH AGAIN."); } });
    B(54, "REVERSE", val(P(30)) === 1, { tip: "Slice Reverse: each slice is read backwards", click: () => setPar(2, P(30), val(P(30)) ? 0 : 1) });
    B(40, "SYNC", val(P(31)) === 1, { tip: "Slice Sync: a slice lasts its share of the stretch's steps at the tempo", click: () => setPar(2, P(31), val(P(31)) ? 0 : 1) });
  } else { N(13, "DIVISION", 52); N(14, "RETURN", 48); N(11, "STEPS"); }
}
function drawElasti(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t), A = level(), V = S.eview || new Float32Array(62), wv = S.wave;
  if (!P(114)) return;
  const K = (id, kx, ky, l, cw = 38) => knobCell(2, P(id), kx, ky, l || P(id).label, cw), N = (id, nx, ny, w = 44, l) => numCell(2, P(id), nx, ny, w, l || P(id).label, c);
  const mach = val(P(0)), warp = val(P(8)), slices = mach >= 2, W = 228, wh = 44, py = y + 12, sx = x;
  x += 30;                                              // (its sounds stand down the left)
  // the sound shown: the one SAMPLE names, which with a step chosen is the one that step locks (docs/M0-AUDIT.md 111)
  const shown = P(115) ? Math.round(P(115).v * 15) : 0, spath = poolOf(model.tracks[sel.t])[shown], snd = spath ? { t: sel.t, slot: shown, path: spath, name: soundName(CAT, spath) } : null;
  const wp = shown !== poolSlot(sel.t) ? shown + 1 : 0;
  if ((wz.wp | 0) !== wp) { wz.wp = wp; node && node.port.postMessage({ sel: { ...sel, wa: wz.a, wb: wz.b > wz.a && (wz.a > 0 || wz.b < 1) ? wz.b : 0, wp } }); }
  // ---- the sound
  section(x, y, W, "", ACC.dev, 60);
  const zkey = "el" + sel.t + ":" + (snd ? snd.path : "");
  if (wz.key !== zkey) { wz.key = zkey; waveWin(0, 1); }  // another sound: the whole of it
  if (snd) {
    const nm = fitw(snd.name, W - 62), cw2 = tw(nm) + 14;
    const ov = hit(x, y - 1, cw2, 11, { tip: "The sound, " + snd.name + ". Click to show it in the browser; right-click to trim it or normalize it. LOAD at the device's head, a file dropped on the page or a click in the browser gives it another",
      click: () => soundFind(snd), menu: () => soundMenu(snd) });
    fillr(x, y - 1, cw2, 11, ov ? GREY : OFF); icon(x + 2, y + 1, "bars", ov ? INK : c); text(x + 12, y + 1, nm, ov ? INK : DIM);
    button(x + W - 44, y - 1, 44, 11, "BROWSE", false, { tip: "Show " + snd.name + " in the browser, where its file lies", click: () => soundFind(snd) }, c);
  } else text(x, y, "NO SOUND", DIM);
  const { sliceOf } = elWave(x, py, W, wh, snd, false);
  // its sixteen sounds (docs/M0-AUDIT.md 110), down the left in two columns of eight so the picture has the height (docs/M0-AUDIT.md 117): a cell a place, filled where it holds one, the one it reads lit. A
  // click chooses, which with a step chosen locks that step to it; a load fills the one chosen
  if (P(115)) {
    const pool = poolOf(model.tracks[sel.t]), cur = Math.round(P(115).v * 15), own = poolSlot(sel.t);
    for (let i = 0; i < 16; i++) {
      const cx = sx + (i >> 3) * 14, cy = y - 1 + (i & 7) * 17, has = !!pool[i], on = i === cur, nm = has ? soundName(CAT, pool[i]) : "";
      const ov = hit(cx, cy, 13, 15, { tip: "Sound " + (i + 1) + " of sixteen: " + (has ? nm : "nothing yet") + (on ? ". The one it reads now" : "") + ". Click to read this one"
          + (lockStep >= 0 ? ": " + lockWords() + " is locked to it" : "; a sound loaded then goes here. With a step chosen below, the click locks that step to it instead") + ". Right-click for more",
        click: () => { setPar(2, P(115), i / 15); if (!altHeld) say(lockStep >= 0 ? lockWords() + " LOCKED TO SOUND " + (i + 1) + (has ? ", " + nm : ", WHICH HOLDS NOTHING YET") + "." : "SOUND " + (i + 1) + (has ? ": " + nm + "." : " HOLDS NOTHING YET. LOAD ONE, OR CLICK ONE IN THE BROWSER.")); },
        menu: () => openMenu(mouse.x, mouse.y, "SOUND " + (i + 1) + (has ? "  " + nm : ""), [
          ...(has ? [{ label: "FIND IN BROWSER", tip: "Open the browser at the folder this sound's file lies in, with it chosen", pick: () => soundFind({ t: sel.t, slot: i, path: pool[i], name: nm }) }] : []),
          ...(has && i > 0 ? [{ label: "EMPTY THIS PLACE", tip: "The place holds nothing again. A step locked to it then plays the sound that was playing", pick: () => { send("w_builtin", sel.t, i, 16); say("SOUND " + (i + 1) + " HOLDS NOTHING NOW."); } }] : []),
          { label: "LOAD A FILE HERE", tip: "Choose a sound file from this computer for this place. It becomes the one ELASTICAT reads", pick: () => { send("w_setinst", sel.t, instOf(sel.t, 2), 115, i + 1); pickSound(); } }]) });
      fillr(cx, cy, 13, 15, on ? INK : ov ? GREY : has ? fade(c, 0.45) : OFF);
      if (i === own && !on) { rect(cx, cy, 13, 1, c); rect(cx, cy + 14, 13, 1, c); }      // the track's own, while a step's lock shows another
      text(cx + (i < 9 ? 4 : 1), cy + 5, String(i + 1), on ? PAPER : has ? INK : DIM);
    }
  }
  // ---- what a note does
  section(x, y + 68, W, "MACHINE", ACC.clip, 64);
  choice(x, y + 80, W, 2, P(0), ["LOOP", "TRIG", "SLICE", "S.POLY"]);
  K(1, x, y + 96, "PITCH", 38); N(2, x + 42, y + 96, 40, "START"); N(3, x + 86, y + 96, 40, "END"); N(5, x + 130, y + 96, 44, "XFADE");
  button(x + 180, y + 98, 48, 13, "REVERSE", val(P(4)) === 1, { tip: val(P(4)) ? "It reads backwards. Click for forwards" : "Reverse: read the stretch backwards", click: () => setPar(2, P(4), val(P(4)) ? 0 : 1) }, c);
  N(6, x + 42, y + 114, 40, "RANGE"); N(7, x + 86, y + 114, 40, "TO");
  numCell(2, P(11), x + 130, y + 114, 44, "STEPS", c, "", "How many steps of the tempo the range lasts: at 16 the range plays once a bar, whatever part of the sound it is. The warps that keep time fit it; RATE on the WARP tab then speeds or slows it");
  if (slices) numCell(2, P(28), x + 180, y + 114, 48, "SLICES", c, "", "How many slices the loop is cut into, 1 to 32: the key C2 plays the first, each key up the next. Each is the same length unless its line is moved: drag a line by its foot at the bottom of the picture");      // (the count, where the machine is chosen: it is also on the PLAY tab)
  x += W + 8;
  EL_TABS.forEach(([nm, tip], i) => button(x, y + i * 18 + 2, 44, 14, nm, elTab === i, { tip: tip + (elTab === i ? ". Shown now" : ". Click to show it"), click: () => { elTab = i; } }, c));
  x += 54;
  const lfoWave = (w, u) => { const t = fr(u); return w === 0 ? Math.sin(TAU * t) : w === 1 ? 1 - 4 * Math.abs(t - 0.5) : w === 2 ? 2 * t - 1 : w === 3 ? 1 - 2 * t : w === 4 ? (t < 0.5 ? 1 : -1) : 2 * scene.hash(Math.floor(u * 8), 3, 7) - 1; };
  const envOf = (x0, title, col, mode, ids, extra) => {   // an envelope: ADSR, or attack, hold and release
    section(x0, y, 132, title, col);
    const [a, d, s2, r, h] = ids.map(P), ahr = val(P(mode)) === 1;
    if (ahr) area(x0, y + 12, 132, 44, (u) => { const ta = 0.02 + a.v * 0.3, th = 0.15 + Math.min(1, h.v) * 0.4; return u < ta ? u / ta : u < ta + th ? 1 : Math.max(0, 1 - (u - ta - th) / (0.02 + r.v * 0.4)); });
    else envPic(x0, y + 12, 132, 44, a.v, d.v, s2.v, Math.min(1, r.v), NOTE, 2, [a, d, s2, r], [a, d, s2, r].map((q) => { const v = val(q); return v >= 128 ? 1e9 : 8 * (Math.exp(6 * v / 127) - 1) / (Math.exp(6) - 1); }));      // (its steps as seconds: ec_dsp.c, ec_xf_env_seconds)
    choice(x0, y + 60, 132, 2, P(mode), ["ADSR", "AHR"]);
    (ahr ? [[ids[0], "ATK"], [ids[4], "HOLD"], [ids[3], "REL"]] : [[ids[0], "A"], [ids[1], "D"], [ids[2], "S"], [ids[3], "R"]]).forEach(([id, l], i, arr) => K(id, x0 + i * Math.floor(132 / arr.length), y + 76, l, Math.floor(132 / arr.length)));
    if (extra) extra(x0);
  };
  if (elTab === 0) {                                    // WARP: the fourteen, and the chosen one's own values
    section(x, y, 184, "WARP: " + EL_WARP_SAY[warp].split(":")[0], ACC.dev);
    EL_WARPS.slice(0, P(8).max + 1).forEach((wd, i) => button(x + (i % 4) * 46, y + 14 + (i >> 2) * 16, 45, 13, wd, i === warp, { tip: EL_WARP_SAY[i] + (i === warp ? ". In use" : ". Click for it"), click: () => setPar(2, P(8), i / (P(8).max || 1)) }, c));
    K(9, x, y + 84, "MACRO", 46); N(12, x + 50, y + 88, 56, "MODE FADE");
    const rateToo = !EL_WARP[warp].includes(10) && warp !== 0;      // RATE speeds every warp that keeps time, so it is always in sight (docs/M0-AUDIT.md 111)
    if (rateToo) N(10, x + 110, y + 88, 36, "RATE");
    { const nx = rateToo ? x + 150 : x + 116, nw = rateToo ? 34 : 64; text(nx, y + 88, "NOW", DIM); rect(nx, y + 100, nw, 8, WELL); fillr(nx, y + 100, Math.round(A * nw), 8, c); }
    x += 192;
    section(x, y, 148, P(8).text + "'S OWN", ACC.fx);
    const own = EL_WARP[warp];
    own.forEach((id, i) => { const p = P(id), kx = x + (i % 3) * 50, ky = y + 14 + Math.floor(i / 3) * 50; if (p.kind === 2) N(id, kx, ky + 8, 46); else K(id, kx, ky, p.label, 48); });
    x += 156;
  } else if (elTab === 1) {                             // PLAY
    section(x, y, 168, "SLICES", slices ? ACC.dev : GREY);
    const n = val(P(28));
    for (let i = 0; i < n; i++) { const sw = Math.floor(168 / n), on = V[0] > 0 && slices && [...V.slice(5, 13)].some((q) => q >= 0 && sliceOf(q) === i); fillr(x + i * sw, y + 14, Math.max(1, sw - 1), 16, on ? c : slices ? fade(FG, 0.35) : OFF); }
    hit(x, y + 14, 168, 16, { tip: slices ? "The slices: " + n + " of them across the stretch. The key C2 plays the first, each key up the next, and past the last it goes round again" : "Slices are played by the SLICE and S.POLY machines: MACHINE is " + P(0).text });
    K(28, x, y + 36, "COUNT", 42); K(32, x + 42, y + 36, "RATE", 42); N(29, x + 88, y + 40, 40, "PLAY"); 
    button(x, y + 78, 54, 13, "REVERSE", val(P(30)) === 1, { tip: "Slice Reverse: each slice is read backwards", click: () => setPar(2, P(30), val(P(30)) ? 0 : 1) }, c);
    button(x + 57, y + 78, 54, 13, "SYNC", val(P(31)) === 1, { tip: "Slice Sync: a slice lasts its share of the stretch's steps at the tempo", click: () => setPar(2, P(31), val(P(31)) ? 0 : 1) }, c);
    button(x + 114, y + 78, 54, 13, "POLY", val(P(33)) === 1, { tip: "Poly: a slice's voices do not take each other's place", click: () => setPar(2, P(33), val(P(33)) ? 0 : 1) }, c);
    x += 176;
    section(x, y, 148, "LOOP KEYS", mach <= 1 ? ACC.clip : GREY);
    const dv = val(P(13)) & ~1;
    for (let i = 0; i < dv; i++) { const sw = Math.floor(148 / dv); fillr(x + i * sw, y + 14, Math.max(1, sw - 1), 16, mach <= 1 ? fade(FG, 0.35) : OFF); }
    hit(x, y + 14, 148, 16, { tip: "Loop keys, for the LOOP and TRIG machines: the keys from C2 up, one for each division of the range. While one is held the loop is its division; two held, everything from the lower to the higher. A key above them plays the whole loop. RETURN is where the playhead goes when they are let go" });
    K(13, x, y + 36, "DIVISION", 50); N(14, x + 54, y + 40, 46, "RETURN");
    button(x + 104, y + 42, 44, 13, "PORTA", val(P(15)) === 1, { tip: "Portamento: a pitch change slides", click: () => setPar(2, P(15), val(P(15)) ? 0 : 1) }, c);
    x += 156;
  } else if (elTab === 2) {                             // FILTER
    const fm = val(P(49)), ft = val(P(50));
    section(x, y, 196, "FILTER: " + P(49).text, ACC.fx);
    if (fm === 3) area(x, y + 12, 196, 30, (u) => 0.5 + 0.45 * Math.cos(TAU * u * (2 + P(51).v * 10)) * (0.3 + 0.7 * P(52).v));
    else filterPic(x, y + 12, 196, 30, 2, P(51), P(52), ft === 1 ? 2 : ft === 2 ? 1 : 0, -1);
    if (fm === 3) pad2(x, y + 12, 196, 30, 2, P(51), P(52), "Comb filter. Drag across for its frequency " + P(51).text + ", up and down for its resonance " + P(52).text);
    EL_FILT.forEach((wd, i) => button(x + (i % 3) * 66, y + 46 + Math.floor(i / 3) * 14, 64, 12, wd, i === fm, { tip: "Filter machine " + wd + (i === fm ? ": in use" : ". Click for it"), click: () => setPar(2, P(49), i / 5) }, c));
    choice(x, y + 76, 120, 2, P(50), ["LP", "HP", "BP", "NOTCH"]); choice(x + 124, y + 76, 72, 2, P(57), ["ST", "M/S"]);
    [[51, "CUT"], [52, "RES"], [53, "DRIVE"], [54, "MORPH"], [55, "BAL"], [56, "MIX"]].forEach(([id, l], i) => K(id, x + i * 33, y + 92, l, 33));
    x += 204;
    envOf(x, "FILTER ENV", ACC.clip, 58, [59, 60, 61, 62, 63], (x0) => N(64, x0, y + 114, 60, "DEPTH"));
    x += 140;
  } else if (elTab === 3) {                             // AMP
    envOf(x, "AMP ENV", ACC.clip, 65, [66, 67, 68, 69, 70]);
    x += 140;
    section(x, y, 100, "LEVEL", ACC.mix);
    K(71, x, y + 14, "LEVEL", 50); K(72, x + 50, y + 14, "PAN", 50);
    rect(x + 4, y + 62, 10, 60, WELL); fillr(x + 4, y + 122 - Math.round(A * 60), 10, Math.round(A * 60), c);
    text(x + 20, y + 62, "NOW", DIM);
    x += 108;
  } else if (elTab === 4) {                             // LFO: two, the mod envelope, the macros
    for (let l = 0; l < 2; l++) {
      const b = 73 + l * 4, sx = x + l * 100, wvn = val(P(b)), dp = Math.abs(P(b + 3).v * 2 - 1), sp = val(P(b + 2));
      section(sx, y, 92, "LFO " + (l + 1), [ACC.dev, ACC.clip][l]);
      plot(sx, y + 12, 92, 30, (u) => lfoWave(wvn, u * 2 + now / 1000 * (0.1 * Math.pow(2, sp * 0.7))) * (0.15 + 0.8 * dp));
      K(b + 3, sx, y + 46, "DEPTH", 44); N(b + 2, sx + 46, y + 50, 44, "SPEED");
      N(b, sx, y + 88, 44, "WAVE"); N(b + 1, sx + 46, y + 88, 44, "MODE");
    }
    x += 200;
    section(x, y, 132, "MOD ENV + MACROS", ACC.fx);
    const [ma, md, ms, mr] = [81, 82, 83, 84].map(P);
    envPic(x, y + 12, 132, 30, ma.v, md.v, ms.v, mr.v, NOTE, 2, [ma, md, ms, mr]);
    [[81, "A"], [82, "D"], [83, "S"], [84, "R"]].forEach(([id, l], i) => K(id, x + i * 33, y + 46, l, 33));
    N(85, x, y + 84, 42, "DEPTH"); N(86, x + 46, y + 84, 42, "VEL");
    [87, 88, 89, 90].forEach((id, i) => N(id, x + i * 33, y + 106, 31, "M" + (i + 1)));
    x += 140;
  } else {                                              // MOD: eight slots, a row each
    section(x, y, 332, "MOD: SOURCE > WHAT IT MOVES, HOW FAR", ACC.dev);
    for (let m = 0; m < 8; m++) {
      const b = 91 + m * 3, sx = x + (m >> 2) * 168, sy = y + 14 + (m & 3) * 29, on = val(P(b)) > 0, dv2 = P(b + 2).v * 2 - 1;
      text(sx, sy + 9, String(m + 1), on ? c : GREY);
      N(b, sx + 10, sy, 40, "SOURCE"); N(b + 1, sx + 54, sy, 44, "MOVES"); N(b + 2, sx + 102, sy, 34, "DEPTH");
      rect(sx + 140, sy + 4, 1, 14, GREY); if (on && Math.abs(dv2) > 0.005) fillr(dv2 > 0 ? sx + 141 : sx + 140 - Math.round(-dv2 * 12), sy + 8, Math.max(1, Math.round(Math.abs(dv2) * 12)), 6, c);
    }
    x += 340;
  }
  inkTo(DACC);
}

// ---- Elasticat's effect machines (docs/M0-AUDIT.md 103, core/elasti_fx.c): seventeen effects, each a picture of
// what it does to drag on, and under it its values in Elasticat's order with MIX last.
// ---- the effects as the review's mock-ups lay them out (docs/mockups/fx, render/fill.py build2): a picture across the
// top, 92 tall over one row of controls or 58 over two, the rows on one grid so a lower control sits under an upper one.
// The page's x is the mock-up's less 8, its y the mock-up's less 20. A cell is { t, p, l, fw }: "k" a knob, "v" a list
// (its word in a box, a click for the list), "b" a switch (txt its word), "bar" a pick-one bar (words, bw a segment's
// width); fw a width of its own. null leaves its place empty.
const FXK = (p, l, fw, bd) => ({ t: "k", p, l, fw, bd }), FXV = (p, l, c, fw, arrow = true) => ({ t: "v", p, l, c, fw, arrow }), FXB = (p, txt, l, c, fw) => ({ t: "b", p, txt, l, c, fw }), FXBAR = (p, l, words, bw, fw) => ({ t: "bar", p, l, words, bw, fw });
const FXL = (p, l, fw) => ({ t: "l", p, l, fw });       // a list as its word under its name, no box (the KEY of DUCK and COMP)
// a key's word: a track's is its number and name (T1 KIT), a return's R1, its own THIS
const keyWord = (w) => { const m = /^T(\d)$/.exec(w); return m && model && model.tracks[+m[1] - 1] ? w + " " + trackName(+m[1] - 1) : w; };
const fxPicH = (rows) => rows.length === 2 ? 58 : 92;
function fxGrid(x, y, dv, pw, rows, col = tcol(sel.t)) {
  const A = pw - 6, n = Math.max(...rows.map((r) => r.length)), kys = rows.length === 2 ? [64, 101] : [99];
  rows.forEach((row, r) => {
    let cx = x - 2;
    row.forEach((c, i) => { const w = (c && c.fw) || Math.floor(A / n) + (i < A % n ? 1 : 0); if (c && c.p) fxCell(cx, y + kys[r], w, dv, c, col); cx += w; });
  });
}
function fxCell(x, y, w, dv, s, col) {
  const p = s.p;
  if (s.t === "k") { knobCell(dv, p, x, y, s.l, w, s.idle); if (s.bd) band(x + ((w - 13) >> 1), y + 10, 13, s.bd); return; }
  const lab = s.l || "", ctr = (str) => x + ((w - tw(str)) >> 1);
  if (lab) text(ctr(lab), y, lab, DIM);
  if (s.t === "v") {                                    // a list: its word in a box, an arrow, the list under a click
    const words = fxWords(p), cur = val(p) - p.min, word = words[cur] || p.text, bw = tw(word) + (s.arrow ? 16 : 9), bx = x + ((w - bw) >> 1), c = s.c || col, oxd = OX;
    const over = hit(bx, y + 10, bw, 13, { tip: (lab || p.label) + ": " + word + ". Click for the list" + helpOf(p), click: () => openMenu(bx + oxd, y + 24, lab || p.label, words.map((wd, i) => ({ label: wd, on: i === cur, pick: () => { setInt(dv, p, p.min + i); say((lab || p.label) + " " + wd + "."); } }))), menu: pmenu(dv, p) });
    fillr(bx, y + 10, bw, 13, c); if (over) box(bx, y + 10, bw, 13, INK);
    text(bx + 4, y + 13, word, PAPER);
    if (s.arrow) for (let i = 0; i < 3; i++) rect(bx + bw - 9 + i, y + 15 + i, 5 - 2 * i, 1, PAPER);
    lockSign(p, bx + bw - 4, y + 10);
  } else if (s.t === "l") {                             // a list as its word, a click for the list
    const words = fxWords(p), cur = val(p) - p.min, word = fitw(keyWord(words[cur] || p.text), w - 2), oxd = OX, lb = lab || p.label;
    const over = hit(x + 1, y + 8, w - 2, 12, { tip: lb + ": " + keyWord(words[cur] || p.text) + ". Click for the list" + helpOf(p), click: () => openMenu(x + 1 + oxd, y + 20, lb, words.map((wd, i) => ({ label: keyWord(wd), on: i === cur, pick: () => { setInt(dv, p, p.min + i); say(lb + " " + keyWord(wd) + "."); } }))), menu: pmenu(dv, p) });
    text(ctr(word), y + 10, word, over ? INK : ACC.warn);
  } else if (s.t === "b") {                             // a switch, lit when on
    const on = val(p) === p.max, bw = tw(s.txt) + 12;
    button(x + ((w - bw) >> 1), y + 10, bw, 13, s.txt, on, { tip: (lab || s.txt) + (on ? " is on. Click to switch it off" : " is off. Click to switch it on") + helpOf(p), click: () => { setInt(dv, p, on ? p.min : p.max); say(s.txt + (on ? " OFF." : " ON.")); }, menu: pmenu(dv, p) }, s.c || col);
  } else if (s.t === "bar") {                           // a pick-one bar: one bar, its outer ends round
    const n = s.words.length, tot = n * s.bw + n - 1, cur = val(p) - p.min;
    segBar(x + ((w - tot) >> 1), y + 11, s.words.map((_, i) => s.bw + (i ? 1 : 0)), s.words, cur, s.words.map((wd) => (lab || p.label) + " " + wd + helpOf(p)), (i) => { setInt(dv, p, p.min + i); say((lab || p.label) + " " + s.words[i] + "."); }, col);
  }
}
const duckHist = new Map();                             // DUCK's key: when it last hit, per track and place
const FX_SKY = "#22b4f0", FX_STEEL = "#7aa5d8";          // the blues of the pictures the owner sent for TAPE ECHO, ECHO and CASSETTE (docs/mockups/fx)
function disc(cx, cy, r, c) { for (let dy = -r; dy <= r; dy++) { const hw = Math.floor(Math.sqrt((r + 0.5) ** 2 - dy * dy)); rect(cx - hw, cy + dy, 2 * hw + 1, 1, c); } }
// ECHO (docs/mockups/fx/echo-after.png): a lane for each side with its tag, the sound at the left and each repeat after it,
// left then right with PING; FREEZE holds them all up
function ecfEcho(x, y, dv, P, c, t) {
  const lw = 253, lh = 44, b = ECF_BEATS[val(P(0))], ping = val(P(3)) === 1, fb = Math.min(0.97, P(2).v), frz = !!P(7) && val(P(7)) > 0, wob = P(5).v * 2;
  const sp = Math.max(6, Math.min(lw - 24, Math.round(b / 4 * (lw - 20) * 0.9))), off = Math.round((P(1).v * 2 - 1) * sp * 0.45);
  for (let i = 0; i < 2; i++) {
    const ly = y + i * 48, base = ly + lh - 5;
    well(x, ly, lw, lh, FX_SKY); fillr(x + lw - 11, ly, 11, 10, FX_SKY); text(x + lw - 8, ly + 1, "LR"[i], PAPER);
    for (let px = x + 8; px < x + lw - 14; px += 4) rect(px, base, 1, 1, GREY);
    rect(x + 3, ly + 4, 4, lh - 8, INK);
    for (let k = 1, a = fb; k < 40 && a > 0.04; k++, a = frz ? a : a * fb) {
      if (ping && (k - 1) % 2 !== i) continue;
      const bx = x + 3 + k * sp + (i ? Math.max(0, off) : Math.max(0, -off)) + Math.round(Math.sin(t * 2.2 + k) * wob);
      if (bx > x + lw - 16) break;
      const hh = Math.max(2, Math.round((lh - 12) * a));
      rect(bx, base + 1 - hh, 3, hh, frz ? c : fade(c, 0.35 + 0.65 * a));
    }
  }
  pad2(x, y, lw, 92, dv, P(0), P(2), "Echo: the left side's repeats above, the right's below" + (ping ? ", going from side to side" : "") + (frz ? ". Frozen: they go round and round" : "") + ". Drag across for the time, " + P(0).text + ", up and down for feedback, " + P(2).text);
  rect(x + 28, y + 101, 1, 32, FX_STEEL); rect(x + 214, y + 101, 1, 32, FX_STEEL);      // the row parted by rules: TIME, and FREEZE, set off
}
// TAPE ECHO's loop: its gain at FDBK and SAT, 1 where the repeats begin to feed themselves (core/elasti_fx.c, ecf_tape_loop)
function ecfTapeLoop(fb, sat) { const h = Math.PI / 2 * sat; return Math.min(fb, 0.95) * (Math.cos(h) + Math.sin(h) * 0.9 * (1 + 5 * sat) / (1 + 1.2 * sat)); }      // (the engine's ecf_tape_loop, core/elasti_fx.c)
function ecfTapeRed(P) {                                // FDBK's arc: red from where the repeats feed themselves
  const sat = P(4) ? P(4).v : 0; let lo = 1;
  for (let f = 0; f <= 1.0001; f += 0.01) if (ecfTapeLoop(f, sat) >= 1) { lo = f; break; }
  return lo < 1 ? { lo, hi: 1, c: REC } : null;
}
function spool(cx, cy, r, turn, c) {                    // a full spool: three tapered windows, turning, round a post
  disc(cx, cy, r, c);
  for (let w = 0; w < 3; w++) {
    const a = turn + w * TAU / 3, ux = Math.cos(a), uy = Math.sin(a);
    for (let u = 6.5; u <= r - 3.5; u += 0.5) { const hw = 1.8 + (r - 3.5 - u) * 0.3; for (let v = -hw; v <= hw; v += 0.7) rect(Math.round(cx + u * ux - v * uy), Math.round(cy + u * uy + v * ux), 1, 1, WELL); }
  }
  disc(cx, cy, 4, WELL); disc(cx, cy, 3, FX_STEEL); disc(cx, cy, 2, WELL); rect(cx, cy, 1, 1, FX_STEEL);
}
// TAPE ECHO (tape-echo-after.png): a deck with full spools over the echoes; LOOP and TIME in a column beside it
function ecfTape(x, y, dv, P, c, t) {
  const W = 153, ix = x + 2, iy = y + 2, w = 149, h = 88, dh = h - 32, r = 20, c1 = ix + 33, c2 = ix + w - 34, cy = iy + 23, mid = ix + (w >> 1), wow = P(2).v;
  fillr(x, y, W, 92, WELL); box(x, y, W, 92, FX_STEEL);
  for (const [sx, sy] of [[ix + 5, iy + 4], [ix + w - 9, iy + 4], [ix + 5, iy + dh - 10], [ix + w - 9, iy + dh - 10]]) box(sx, sy, 4, 4, FX_STEEL);
  const t0 = c1 + 13, t1 = c2 - 13;
  for (let o = 0; o < 2; o++) plot(t0, cy - 16 + o, t1 - t0 + 1, 21, (u) => 1 - 2 * (1 - (u * 2 - 1) ** 2), INK);       // the tape, slack between the spools
  const turn = t * (1.5 + Math.sin(t * 0.8) * wow);
  spool(c1, cy, r, -turn, INK); spool(c2, cy, r, -turn * 1.05, INK);
  const ty = iy + dh - 7;                               // the tray, and the heads between the spools
  box(mid - 12, ty - 11, 25, 13, FX_STEEL); box(mid - 7, ty - 6, 3, 3, FX_STEEL); box(mid + 5, ty - 6, 3, 3, FX_STEEL);
  for (const [sg, cc] of [[-1, c1], [1, c2]]) { const e = cc + sg * 12, st = mid + sg * 24, nb = mid + sg * 12;
    rect(Math.min(e, e + sg), ty - 5, 2, 7, FX_STEEL); rect(Math.min(e, st), ty, Math.abs(st - e) + 1, 2, FX_STEEL);
    rect(Math.min(st, st + sg), ty - 4, 2, 6, FX_STEEL); rect(Math.min(st, nb), ty - 4, Math.abs(nb - st) + 1, 2, FX_STEEL); }
  rect(ix - 1, iy + dh, w + 2, 1, FX_STEEL);
  const base = iy + h - 1, sp = Math.max(6, Math.min(w - 10, Math.round(ECF_BEATS[val(P(0))] / 4 * w * 0.9))), g = Math.min(1.2, ecfTapeLoop(P(1).v, P(4).v));
  rect(ix + 3, base - 26, 4, 26, INK);                  // the sound, then its repeats off the tape
  for (let k = 1, a = g; k < 40 && a > 0.04; k++, a *= g) { const bx = ix + 3 + k * sp + Math.round(Math.sin(t * 2.2 + k) * wow * 2); if (bx > ix + w - 5) break; const hh = Math.max(1, Math.round(Math.min(1, a) * 26)); rect(bx, base - hh, 4, hh, FX_SKY); }
  pad2(x, y, W, 92, dv, P(0), P(1), "Tape echo: repeats off a tape that does not run true. Drag across for the time, " + P(0).text + ", up and down for feedback, " + P(1).text);
  const sx = x + W + 6, cx = sx + 6, cw = 76, lg = ecfTapeLoop(P(1).v, P(4).v);       // the column: the loop's gain against one, and TIME
  rect(sx, y + 2, 1, 88, GREY);
  text(cx, y + 9, "LOOP", DIM); text(cx + cw - tw("X1"), y + 9, "X1", FX_SKY);
  box(cx, y + 21, cw, 11, FX_STEEL); rect(cx + 2, y + 23, Math.round((cw - 4) * Math.min(1, lg * 0.72)), 7, lg >= 1 ? REC : FX_SKY); rect(cx + Math.round(cw * 0.72), y + 19, 1, 15, FX_SKY);
  hit(cx, y + 19, cw, 15, { tip: "The loop's gain: " + lg.toFixed(2) + " times. Past the line at X1 each repeat comes back louder than the last. FDBK and SAT set it" });
  text(cx, y + 60, "TIME", DIM); { const word = fxWords(P(0))[val(P(0))] || P(0).text, bw = tw(word) + 12; fxListBox(cx + cw - bw, y + 56, bw, dv, P(0), "TIME", FX_SKY); }
}
// CASSETTE (cassette-after.png): one cassette, its hubs turning with WOW, over the hiss; a crackle and a drop-out shown as they come
function ecfCassette(x, y, w, h, dv, P, c, t) {
  box(x - 2, y - 2, w + 4, h + 4, FX_STEEL); box(x + 3, y + 3, 4, 4, FX_STEEL); box(x + w - 7, y + 3, 4, 4, FX_STEEL);
  const cw = 130, ch = 76, cx = x + ((w - cw) >> 1), cy = y + 2, turn = t * (1.2 + Math.sin(t * 0.7) * P(0).v * 1.2);
  const hiss = P(2).v, gate = P(7) && val(P(7)) === 1, quiet = gate && level() < 0.02, drop = P(4).v > 0.01 && scene.hash(Math.floor(t * 4), 4, 3) < P(4).v * 0.7;
  box(cx, cy, cw, ch, INK);
  for (const [sx, sy] of [[cx + 5, cy + 5], [cx + cw - 9, cy + 5], [cx + 5, cy + ch - 11], [cx + cw - 9, cy + ch - 11]]) box(sx, sy, 4, 4, FX_STEEL);
  rect(cx + 14, cy + 6, cw - 28, 11, FX_STEEL);
  for (let i = 0; i < 4; i++) rect(cx + 14, cy + 6 + i, 4 - i, 1, WELL);
  for (let k = 0; k < 3; k++) for (let i = 0; i < 11; i++) rect(cx + cw - 50 + 10 * k + (10 - i), cy + 6 + i, 4, 1, WELL);
  box(cx + 10, cy + 22, cw - 20, 33, INK);
  for (const [hx, sgn] of [[cx + 34, 1], [cx + cw - 35, 1.3]]) {
    const hy = cy + 38; disc(hx, hy, 12, INK); disc(hx, hy, 5, WELL);
    for (let n = 0; n < 6; n++) { const a = turn * sgn + n * TAU / 6; rect(Math.round(hx + Math.cos(a) * 7) - 1, Math.round(hy + Math.sin(a) * 7) - 1, 3, 3, WELL); }
  }
  box(cx + 52, cy + 31, cw - 104, 15, INK); rect(cx + 57, cy + 35, 2, 7, INK); rect(cx + cw - 59, cy + 35, 2, 7, INK);
  plot(cx + 24, cy + 61, 6, ch - 60, (u) => 1 - 2 * u, INK); plot(cx + cw - 30, cy + 61, 6, ch - 60, (u) => 2 * u - 1, INK);       // the foot
  rect(cx + 29, cy + 61, cw - 58, 1, INK); rect(cx + 24, cy + ch + 1, cw - 48, 1, INK);
  box(cx + 38, cy + 66, 4, 4, FX_STEEL); box(cx + cw - 42, cy + 66, 4, 4, FX_STEEL);
  if (!quiet) for (let i = 0; i < Math.round(hiss * 400); i++) {       // the hiss, thickest at the floor, round the cassette; none with GATE and nothing passing
    const f1 = scene.hash(i, Math.floor(t * 12), 5), f2 = scene.hash(i, Math.floor(t * 12), 9), f3 = scene.hash(i, 3, 7), hx = x + 3 + Math.floor(f1 * (w - 6)), hy = y + h - 2 - Math.floor(f2 * f2 * 22);
    if (!(hx >= cx - 3 && hx <= cx + cw + 2 && hy <= cy + ch + 3)) rect(hx, hy, 1, 1, f3 < 0.6 ? FX_STEEL : FX_SKY);
  }
  if (P(3).v > 0.01 && scene.hash(Math.floor(t * 9), 1, 3) < P(3).v) rect(x + 6 + Math.floor(scene.hash(Math.floor(t * 9), 2, 3) * (w - 12)), y + h - 12, 2, 10, INK);       // a crackle
  if (drop) dith(x, y, w, h, "vl", GREY);               // a drop-out
  pad2(x - 2, y - 2, w + 4, h + 4, dv, P(0), P(2), "Cassette: wow and flutter, hiss, crackle and drop-outs. Drag across for wow, " + P(0).text + ", up and down for hiss, " + P(2).text + (gate ? ". HISS GATE: hiss only while sound passes" : ""));
}
// DESTROY (destroy-after.png): the picture nearer square at the left, its knobs in a grid at its right
function ecfDestroy(x, y, dv, P, c, t) {
  well(x, y, 108, 130);
  const ix = x + 2, iy = y + 2, iw = 104, ih = 126, dr = 1 + P(3).v * 8, fold = P(4).v, sat = P(5).v, cr = P(0).v, srr = P(1).v, wb = P(2).v, q = cr > 0.01 ? Math.pow(2, 1 + 6 * (1 - cr)) : 0, n = Math.round(110 - 100 * srr);
  plot(ix, iy, iw, ih, (u) => { const uu = srr > 0.01 ? Math.floor(u * n) / n : u; let v = Math.sin(TAU * (uu * 2 + t * 0.4 + wb * 0.15 * Math.sin(t * 3 + uu * 5))) * 0.6 * dr;
    if (fold > 0.01) { const lim = 1 - fold * 0.7; while (Math.abs(v) > lim) v = v > 0 ? 2 * lim - v : -2 * lim - v; } else v = Math.max(-1, Math.min(1, v));
    v = v + (Math.tanh(v * (1 + sat * 6)) - v) * sat; return (q ? Math.round(v * q) / q : v) * 0.9; }, c);
  pad2(x, y, 108, 130, dv, P(3), P(4), "Destroy: the wave as it leaves. Drag across for drive, " + P(3).text + ", up and down for fold, " + P(4).text);
  const grid = [[[0, "CRUSH"], [1, "SRR"], [2, "WARB"], [3, "DRIVE"]], [[4, "FOLD"], [5, "SAT"], [6, "TONE"], [7, "LEVEL"]], [[9, "AUTO", 1], [8, "MIX"]]];
  grid.forEach((row, r) => { const cw = Math.floor(132 / row.length); row.forEach(([id, l, sw], i) => { const cx = x + 114 + i * cw, cy = y + 6 + 44 * r;
    if (sw) { if (P(id)) fxCell(cx, cy, cw, dv, FXB(P(id), l, "", ACC.top), c); } else knobCell(dv, P(id), cx, cy, l, cw); }); });
}
// GATE's sixteen steps (gate-after.png): each a pulse at RATE, clicked on and off; the one playing now is marked under it
function gateSteps(x, y, w, h, dv, P, c) {
  const pat = val(P(6)) & 0xffff, sw = (w - 4) / 16, base = y + h - 5, n = [1, 2, 3, 4, 6, 8][val(P(0))] || 4, playing = S.state[0] > 0;
  const now16 = playing ? Math.floor(((S.state[2] * 16 + S.state[3] * 4 + S.state[4]) * n / 4)) % 16 : -1;
  for (let k = 0; k < 16; k++) {
    const sx = x + 2 + Math.round(k * sw) + 1, bw = Math.round(sw) - 3, on = (pat >> k) & 1;
    const over = hit(sx - 1, y + 1, bw + 2, h - 2, { tip: "Step " + (k + 1) + (on ? " lets the sound through. Click to shut it" : " is shut. Click to let the sound through"), click: () => { setInt(dv, P(6), pat ^ (1 << k)); say("STEP " + (k + 1) + (on ? " SHUT." : " OPEN.")); } });
    if (on) { rect(sx, y + 3, bw, base - y - 3, k === now16 ? INK : c); rect(sx + bw, y + 9, 1, base - y - 9, fade(c, 0.5)); }
    else rect(sx, base - 6, bw, 6, over ? GREY : OFF);
    if (over) box(sx - 1, y + 2, bw + 2, base - y - 1, INK);
    if (k % 4 === 0) rect(sx, base + 1, 1, 3, INK);
  }
  rect(x + 2, base, w - 4, 1, GREY);
}
function fxSwitch(x, y, w, h, dv, p, lab, c) {          // a switch, lit when on
  const on = val(p) === p.max;
  button(x, y, w, h, lab, on, { tip: p.label + (on ? " is on. Click to switch it off" : " is off. Click to switch it on") + helpOf(p), click: () => { setInt(dv, p, on ? p.min : p.max); say(lab + (on ? " OFF." : " ON.")); }, menu: pmenu(dv, p) }, c);
}
const fxWords = (p) => p.choices || (p.q && p.q.choices) || [];      // a list's words
// ---- the four effects the review asked for (docs/mockups/fx/new-*.png): a picture across the top, one row of controls
// under it, each control as wide as the mock-ups make it (render/fill.py build). Their views come from the engine's x_fx_view
function nfxRow(x, y, dv, cells, c) {                   // the row: a cell is [kind, p, label, width, extra]
  let cx = x - 2;
  for (const [kind, p, lab, w, ex] of cells) {
    if (p) {
      const ky = y + 99;
      if (kind === "k") knobCell(dv, p, cx, ky, lab, w);
      else if (kind === "l") {                          // its name and its word, a click for the list
        const words = fxWords(p), cur = val(p) - p.min, word = words[cur] || p.text, oxd = OX, x0 = cx;
        text(cx + 4, ky, lab, DIM);
        const over = hit(cx + 2, ky + 8, w - 4, 12, { tip: lab + ": " + word + ". Click for the list" + helpOf(p), click: () => openMenu(x0 + 4 + oxd, ky + 20, lab, words.map((wd, i) => ({ label: wd, on: i === cur, pick: () => { setInt(dv, p, p.min + i); say(lab + " " + wd + "."); } }))), menu: pmenu(dv, p) });
        text(cx + 4, ky + 10, word, over ? INK : c);
      } else if (kind === "b") fxSwitch(cx + 3, ky + 10, w - 6, 13, dv, p, lab, c);
      else if (kind === "bar") { const W2 = fxWords(p), ws = W2.map((l) => tw(l) + 8); text(cx + ((w - tw(lab)) >> 1), ky, lab, DIM); segBar(cx + 4, ky + 11, ws, W2, val(p) - p.min, W2.map((l) => lab + " " + l + helpOf(p)), (i) => { setInt(dv, p, p.min + i); say(lab + " " + W2[i] + "."); }, c); }
      else if (kind === "hold") {                       // HOLD: held down, it catches and loops; LATCH keeps it going after one press
        const on = val(p) > 0, lp = ex;
        button(cx + 4, ky - 1, 56, 21, "HOLD", on, { tip: "HOLD: hold it down to catch the last " + lab + " and loop it. Let go and the sound comes back" + helpOf(p), sets: !!lp && val(lp) > 0,
          start: () => { setInt(dv, p, 1); say("HOLD."); return 0; }, drag: () => {}, end: () => { if (!(lp && val(lp) > 0)) setInt(dv, p, 0); }, menu: pmenu(dv, p) }, c);
        if (lp) fxSwitch(cx + 4, ky + 22, 56, 11, dv, lp, "LATCH", ACC.top);
      }
    }
    cx += w;
  }
}
// GATE (new-noise-gate.png): the sound's level, bright where it passes; THR the dotted line, dragged; the meter what is held back
function drawLevelGate(x, y, dv, m) {
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(3)) return;
  const v = fxWatch(dv, 64), W = 144, H = 92, ix = x + 2, iy = y + 2, iw = W - 4, ih = H - 4, base = iy + ih - 6, span = ih - 10, thr = P(0).v;
  well(x, y, W, H);
  if (v && v.length >= 128) {
    for (let i = 0; i < iw; i++) {
      const j = Math.min(63, Math.floor(i / iw * 64)), e = v[j], op = v[64 + j] > 0.5, yy = base - Math.round(e * span);
      rect(ix + i, yy, 1, base - yy, op ? fade(c, 0.3) : mix(GREY, WELL, 0.6)); rect(ix + i, yy, 1, 1, op ? c : GREY);
      if (op) rect(ix + i, base + 1, 1, 3, c);
    }
  }
  const ty = base - Math.round(thr * span);
  for (let px = ix; px < ix + iw; px += 3) rect(px, ty, 1, 1, INK);
  grab(ix + iw - 8, ty, dv, null, P(0), iw, span, "THR: the level that opens it, " + P(0).text + ". Drag up or down");
  const gr = S.insgr ? S.insgr[{ 4: 0, 5: 1, 10: 2, 11: 3 }[dv]] : 1;
  const lvNow = v && v.length >= 64 ? v[63] : 0;       // (what is held back: nothing while nothing comes in)
  meter(x + W + 3, y, 9, H, (1 - Math.max(0, Math.min(1, gr === undefined ? 1 : gr))) * Math.min(1, lvNow * 2));
  nfxRow(x, y, dv, [["k", P(0), "THR", 40], ["k", P(1), "HOLD", 40], ["k", P(2), "REL", 40], ["k", P(3), "FLOOR", 40]], c);
}
// STUTTER (new-stutter.png): what came in, slice by slice; the slice caught, outlined, and its repeats after it, fading by DECAY
function drawStutter(x, y, dv, m) {
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(6)) return;
  const v = fxWatch(dv, 16), W = 250, H = 92, ix = x + 2, iy = y + 2, iw = W - 4, ih = H - 4, sw = iw / 16, base = iy + ih - 5, at = v && v.length >= 18 ? Math.round(v[16]) : -1, dec = P(4).v;
  well(x, y, W, H);
  for (let k = 0; k < 16; k++) {
    const sx = ix + Math.round(k * sw) + 1, bw = Math.round(sw) - 3, lv = v ? Math.max(0, Math.min(1, v[k])) : 0;
    if (at >= 0 && k > at) { const hh = Math.max(2, Math.round((v ? v[at] : 0.6) * (ih - 12) * Math.pow(1 - dec * 0.5, k - at))); rect(sx, base - hh, bw, hh, fade(c, 0.85 - 0.06 * (k - at))); }
    else { const hh = Math.max(1, Math.round(lv * (ih - 12))); rect(sx, base - hh, bw, hh, k === at ? c : GREY); }
    if (k === at) box(sx - 2, iy + 1, bw + 4, base - iy + 2, INK);
    if (k % 4 === 0) rect(sx, base + 2, 1, 3, INK);
  }
  rect(ix, base, iw, 1, GREY);
  nfxRow(x, y, dv, [["hold", P(0), fxWords(P(2))[val(P(2))] || "", 64, P(1)], ["l", P(2), "LENGTH", 42], ["k", P(3), "CHANCE", 40], ["k", P(4), "DECAY", 36], ["k", P(5), "PITCH", 36], ["k", P(6), "MIX", 36]], c);
}
// RESONATOR (new-resonator.png): the note it rings at and what rings over it, as peaks across the range; the note's name in the corner
const RES_CHORD = [[1], [1, 2], [1, 1.5], [1, 1.2599, 1.4983], [1, 1.1892, 1.4983]];
function drawResonator(x, y, dv, m) {
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(5)) return;
  const v = fxWatch(dv, 1), W = 217, H = 92, ix = x + 2, iy = y + 2, iw = W - 4, ih = H - 4, base = iy + ih - 2, keys = val(P(0)) > 0;
  const heard = keys && v && v.length && v[0] >= 0 ? v[0] : -1, note = (heard >= 0 ? heard : 48) + (parseFloat(P(2).text) || 0), f0 = 440 * Math.pow(2, (note - 69) / 12);
  const lo = f0 / 1.6, U = (f) => Math.log(f / lo) / Math.log(24), ratios = RES_CHORD[val(P(1))] || [1], q = 1 + (1 - P(3).v) * 4;      // (longer DECAY, narrower peaks)
  well(x, y, W, H);
  const peaks = [];
  ratios.forEach((r, ri) => { for (let h = 1; h <= (ri ? 1 : 7); h++) { const f = f0 * r * h; if (f < lo * 24) peaks.push([U(f), Math.pow(0.6 + 0.25 * P(4).v, h - 1) * (ri ? 0.75 : 1)]); } });
  area(ix, iy, iw, ih, (u) => Math.min(0.94, peaks.reduce((s2, [pu, a]) => s2 + a * 0.9 / (1 + ((u - pu) * iw / q) ** 2), 0.02)), c);
  text(ix + 2, iy + 1, noteName(Math.max(0, Math.min(127, Math.round(note)))), INK);
  nfxRow(x, y, dv, [["b", P(0), "KEYS", 42], ["l", P(1), "CHORD", 49], ["k", P(2), "TUNE", 36], ["k", P(3), "DECAY", 36], ["k", P(4), "TONE", 36], ["k", P(5), "MIX", 36]], c);
}
// PITCH (new-pitch.png): the sound, and the sound moved by PITCH and FINE; how far, in the corner
function drawPitchFx(x, y, dv, m) {
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(5)) return;
  const W = 257, H = 92, ix = x + 2, iy = y + 2, iw = W - 4, ih = H - 4, st = (parseFloat(P(1).text) || 0) + (parseFloat(P(2).text) || 0) / 100, ratio = Math.pow(2, st / 12), ph = now / 3000;
  well(x, y, W, H);
  rect(ix, iy + (ih >> 1), iw, 1, GREY);
  plot(ix, iy, iw, ih, (u) => Math.sin(TAU * (u * 4.7 + ph)) * 0.72, fade(INK, 0.45));
  plot(ix, iy, iw, ih, (u) => Math.sin(TAU * (u * 4.7 * ratio + ph)) * 0.72, c);
  text(ix + 2, iy + 1, P(1).text, INK);
  pad2(x, y, W, H, dv, P(1), P(3), "The sound, grey, and the sound moved " + P(1).text + ". Drag across for PITCH, up and down for feedback, " + P(3).text);
  nfxRow(x, y, dv, [["bar", P(0), "FOR", 81], ["k", P(1), "PITCH", 36], ["k", P(2), "FINE", 36], ["k", P(3), "FDBK", 36], ["k", P(4), "TONE", 36], ["k", P(5), "MIX", 36]], c);
}
// a list as a box holding its word (a click for the list), bw wide at bx
function fxListBox(bx, by, bw, dv, p, lab, c) {
  const words = fxWords(p), cur = val(p) - p.min, word = words[cur] || p.text, oxd = OX;
  const over = hit(bx, by, bw, 13, { tip: lab + ": " + word + ". Click for the list" + helpOf(p), click: () => openMenu(bx + oxd, by + 14, lab, words.map((wd, i) => ({ label: wd, on: i === cur, pick: () => { setInt(dv, p, p.min + i); say(lab + " " + wd + "."); } }))), menu: pmenu(dv, p) });
  fillr(bx, by, bw, 13, c); if (over) box(bx, by, bw, 13, INK);
  text(bx + ((bw - tw(word)) >> 1), by + 3, word, PAPER); lockSign(p, bx + bw - 4, by);
}
// a column of settings beside the picture, behind a rule (render/fill.py s_col): ["list", p, label] its word in a box at
// the right, ["btn", p, label] a switch the column's width, ["num", p, label] a number dragged up and down
function fxSide(sx, y, w, h, dv, items, c) {
  rect(sx, y + 2, 1, h - 4, GREY);
  const x = sx + 6, n = items.length, gap = (h - 13 * n) / (n + 1);
  items.forEach(([kind, p, lab], i) => {
    if (!p) return;
    const iy = Math.round(y + gap * (i + 1) + 13 * i);
    if (kind === "btn") { const on = val(p) === p.max; button(x, iy, w, 13, lab, on, { tip: p.label + (on ? " is on. Click to switch it off" : " is off. Click to switch it on") + helpOf(p), click: () => { setInt(dv, p, on ? p.min : p.max); say(lab + (on ? " OFF." : " ON.")); }, menu: pmenu(dv, p) }, c); return; }
    text(x, iy + 3, lab, DIM);
    if (kind === "list") { const word = fxWords(p)[val(p) - p.min] || p.text, bw = tw(word) + 12; fxListBox(x + w - bw, iy, bw, dv, p, lab, c); }
    else { const v = p.text, bw = Math.max(tw(v) + 12, 30); turn(dv, p, x + w - bw, iy, bw, 13, p.label, ""); fillr(x + w - bw, iy, bw, 13, c); text(x + w - bw + ((bw - tw(v)) >> 1), iy + 3, v, PAPER); }
  });
}
function drawEcf(k, x, y, dv, m) {
  const P = (i) => m.get(i), c = tcol(sel.t), lab = ECF_LAB[k];
  if (!P(lab.length - 1)) return;
  const L = ECF_LAY[k], H = L ? fxPicH(L.rows(P)) : 64, W = L ? L.pw - 10 - (L.meter ? 12 : 0) - (L.side ? L.side + 12 : 0) : 150, t = now / 1000, slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv], gr = S.insgr && S.insgr[slot] !== undefined ? Math.max(0, Math.min(1, S.insgr[slot])) : 1;
  const ix = x + 2, iy = y + 2, iw = W - 4, ih = H - 4, base = iy + ih, mid = iy + (ih >> 1), bpm = S.state[1] > 20 ? S.state[1] : 120;
  const reel = (cx, cy, r, turn) => {                   // a tape reel: a rim and three spokes, turning
    for (let a = 0; a < 20; a++) rect(Math.round(cx + Math.cos(a / 20 * TAU) * r), Math.round(cy + Math.sin(a / 20 * TAU) * r), 1, 1, c);
    for (let sp = 0; sp < 3; sp++) for (let q = 2; q < r; q += 2) rect(Math.round(cx + Math.cos(turn + sp * TAU / 3) * q), Math.round(cy + Math.sin(turn + sp * TAU / 3) * q), 1, 1, INK);
    rect(cx - 1, cy - 1, 3, 3, INK);
  };
  const taps = (beats, fb, row, shift, wob) => {         // echoes: the sound, then each repeat, as far apart as the time and as tall as what is left
    const sp = Math.max(5, Math.min(iw - 8, Math.round(beats / 4 * iw * 0.9))), hh = row ? (ih >> 1) - 1 : ih, top = row === 2 ? mid + 1 : iy;
    for (let i = 0, a = 1; a > 0.04 && i < 40; i++, a *= Math.min(0.97, fb)) {
      const bx = ix + shift + i * sp + Math.round(wob ? Math.sin(t * 2.2 + i) * wob : 0), bh = Math.max(1, Math.round(a * (hh - 2)));
      if (bx > ix + iw - 3) break;
      if (bx >= ix) rect(bx, top + hh - bh, 3, bh, i ? fade(c, 0.35 + 0.65 * a) : INK);
      if (fb < 0.02) break;
    }
  };
  if (L && L.body) { L.body(x, y, dv, P, c, t); return fxGrid(x, y, dv, L.pw, L.rows(P), c); }      // (one drawn its own way: ECHO, TAPE ECHO, DESTROY)
  well(x, y, W, H);
  switch (k) {
  case 0: taps(ECF_BEATS[val(P(0))], P(1).v, 0, 0, 0);
    pad2(x, y, W, H, dv, P(0), P(1), "Delay. Each bar is a repeat. Drag across for the time between them, " + P(0).text + ", up and down for how much comes back, " + P(1).text); break;
  case 1: area(ix, iy, iw, ih, (u) => Math.exp(-u * (7 - 6 * P(0).v)) * (1 - 0.6 * P(1).v * u) * (0.9 + 0.1 * Math.sin(u * 40 + t * 5)), c);
    pad2(x, y, W, H, dv, P(0), P(1), "Reverb: how the sound dies away. Drag across for the size of the room, " + P(0).text + ", up and down for how fast its highs go, " + P(1).text); break;
  case 2: { const bits = 1 + 23 * P(0).v, q = bits >= 16 ? 0 : Math.pow(2, bits - 1), n = Math.round(5 + 110 * Math.pow(P(1).v, 2)), ph = t / 2.4;
    plot(ix, iy, iw, ih, (u) => Math.sin(TAU * (u * 1.5 + ph)) * 0.7, GREY);
    plot(ix, iy, iw, ih, (u) => { const v = Math.sin(TAU * (Math.floor(u * n) / n * 1.5 + ph)) * 0.7; return q ? (Math.floor(v * q) + 0.5) / q * 0.95 : v; }, c);
    pad2(x, y, W, H, dv, P(1), P(0), "Lo-fi: the wave as it leaves. Drag across for the sample rate, " + P(1).text + ", up and down for the bits, " + P(0).text); break; }
  case 3: { const thr = 0.02 + 0.98 * P(0).v, slope = Math.pow(0.05, P(1).v), f = (u) => u <= thr ? u : thr + (u - thr) * slope;
    for (let i = 0; i < ih; i += 3) rect(ix + Math.round(i * iw / ih), base - i, 1, 1, GREY);
    for (let i = 0; i < iw; i++) rect(ix + i, base - Math.round(f(i / iw) * (ih - 1)), 1, 1, c);
    rect(ix + Math.round(thr * iw), iy, 1, ih, fade(c, 0.4));
    meter(x + W + (L ? 3 : 4), y, L ? 9 : 8, H, (1 - gr) * 2);
    pad2(x, y, W, H, dv, P(0), P(1), "Compressor: what comes out for what goes in. Past the post the line leans over. Drag across for the threshold, " + P(0).text + ", up and down for the ratio, " + P(1).text + ". The bar beside it is how much it is taking away"); break; }
  case 4: { const dr = 1 + P(3).v * 8, fold = P(4).v, sat = P(5).v, cr = P(0).v, srr = P(1).v, wb = P(2).v, q = cr > 0.01 ? Math.pow(2, 1 + 6 * (1 - cr)) : 0, n = Math.round(110 - 100 * srr);
    plot(ix, iy, iw, ih, (u) => { const uu = srr > 0.01 ? Math.floor(u * n) / n : u; let v = Math.sin(TAU * (uu * 2 + t * 0.4 + wb * 0.15 * Math.sin(t * 3 + uu * 5))) * 0.6 * dr;
      if (fold > 0.01) { const lim = 1 - fold * 0.7; while (Math.abs(v) > lim) v = v > 0 ? 2 * lim - v : -2 * lim - v; } else v = Math.max(-1, Math.min(1, v));
      v = v + (Math.tanh(v * (1 + sat * 6)) - v) * sat; return (q ? Math.round(v * q) / q : v) * 0.9; }, c);
    pad2(x, y, W, H, dv, P(3), P(4), "Destroy: the wave as it leaves. Drag across for drive, " + P(3).text + ", up and down for fold, " + P(4).text + ". Crush, sample rate, warble and saturation are the knobs under it"); break; }
  case 5: { const b = ECF_BEATS[val(P(0))], sp = Math.max(5, Math.min(iw - 8, Math.round(b / 4 * iw * 0.9))), ping = val(P(3)) === 1, off = Math.round((P(1).v * 2 - 1) * sp * 0.45);
    rect(ix, mid, iw, 1, GREY);
    taps(ping ? b * 2 : b, ping ? P(2).v * P(2).v : P(2).v, 1, 0, P(5).v * 2); taps(ping ? b * 2 : b, ping ? P(2).v * P(2).v : P(2).v, 2, (ping ? sp : 0) + Math.max(0, off), P(5).v * 2);
    text(ix + iw - 6, iy + 1, "L", DIM); text(ix + iw - 6, mid + 3, "R", DIM);
    pad2(x, y, W, H, dv, P(0), P(2), "Echo: the left side's repeats above, the right's below" + (ping ? ", going from side to side" : "") + ". Drag across for the time, " + P(0).text + ", up and down for feedback, " + P(2).text); break; }
  case 6: if (L) {                                     // (blackhole-after.png: a cloud falling in, or swelling out, with gravity)
      const cx = ix + (iw >> 1), cy = mid, g = (P(1).v - 0.5) * 2, size = 0.45 + 0.55 * P(0).v;
      for (let i = 0; i < 560; i++) {
        const a0 = scene.hash(i, 1, 11) * TAU, r0 = 0.12 + 0.88 * Math.pow(scene.hash(i, 2, 11), 0.9), u = fr(r0 - t * 0.05 * g), a = a0 + t * (0.15 + P(2).v * 0.6) * (1 - u);
        const rr = (0.12 + 0.88 * u) * size, px = cx + rr * (iw / 2 - 6) * Math.cos(a), py = cy + rr * (ih / 2 - 4) * Math.sin(a);
        rect(Math.round(px), Math.round(py), 1, 1, fade(c, 1 - 0.78 * u));
      }
      for (let a = 0; a < 20; a++) rect(Math.round(cx + 11 * Math.cos(a / 20 * TAU)), Math.round(cy + 5 * Math.sin(a / 20 * TAU)), 1, 1, INK);
      pad2(x, y, W, H, dv, P(0), P(1), "Black hole: a reverb that never quite lands. The cloud falls in or swells out with gravity. Drag across for size, " + P(0).text + ", up and down for gravity, " + P(1).text); break;
    } { const cx = ix + (iw >> 1), cy = mid, size = 10 + P(0).v * 18, g = (P(1).v - 0.5) * 2;
    for (let r = 0; r < 5; r++) { const u = fr(r / 5 - t * 0.12 * (g >= 0 ? 1 : -1) * (0.3 + Math.abs(g))), rad = 4 + u * size, n = 14 + r * 4;
      for (let a = 0; a < n; a++) { const an = a / n * TAU + u * 3 + P(2).v * Math.sin(t + a); rect(Math.round(cx + Math.cos(an) * rad * 2.2), Math.round(cy + Math.sin(an) * rad), 1, 1, fade(c, 0.25 + 0.75 * (1 - u))); } }
    for (let a = 0; a < 16; a++) rect(Math.round(cx + Math.cos(a / 16 * TAU) * 7), Math.round(cy + Math.sin(a / 16 * TAU) * 3.2), 1, 1, INK);
    pad2(x, y, W, H, dv, P(0), P(1), "Black hole: a reverb that never quite lands. The rings fall in or swell out with gravity. Drag across for size, " + P(0).text + ", up and down for gravity, " + P(1).text); break; }
  case 7: case 8: case 9: { const hz = (k === 7 ? 0.05 : 0.02) * Math.pow(k === 7 ? 160 : 200, P(0).v), d = P(1).v, ph = t * hz * TAU;
    if (k === 7) { rect(ix, mid, iw, 1, GREY); const wd = P(2).v;
      plot(ix, iy, iw, ih, (u) => Math.sin(u * 9 + Math.sin(ph) * d * 3) * 0.6, fade(c, 0.5)); plot(ix, iy, iw, ih, (u) => Math.sin(u * 9 + Math.sin(ph + 1.57 + wd * 1.57) * d * 3 + wd) * 0.6, c);
    } else if (k === 8) { const fbk = Math.abs(P(2).v * 2 - 1), sw = (q) => 3 + (1 + Math.sin(q)) * 0.5 * d * 9, at = (q) => (u) => Math.pow(Math.abs(Math.cos(u * sw(q) * Math.PI * 0.5 + 0.2)), 1 / (1 + fbk * 5)) * 0.92;
      area(ix, iy, iw, ih, at(ph), c);
      if (P(6) && P(6).v > 0.005) plot(ix, iy, iw, ih, (u) => at(ph - P(6).v * TAU)(u) * 2 - 1, fade(INK, 0.55));      // the right side, SPREAD behind the left
    } else { const st = P(3).max === 3 ? (val(P(3)) + 1) * 2 : val(P(3)) + 1, notches = Math.max(1, st >> 1), fbk = P(4).v;
      const at = (q) => (u) => { const ctr = 0.15 + 0.7 * P(2).v + Math.sin(q) * d * 0.14; let v = 1; for (let i = 0; i < notches; i++) { const a = ctr + (i - (notches - 1) / 2) * 0.16, dd = Math.abs(u - a) / (0.05 - 0.03 * fbk); v = Math.min(v, Math.min(1, dd)); } return 0.12 + v * 0.8; };
      area(ix, iy, iw, ih, at(ph), c);
      if (P(6) && P(6).v > 0.005) plot(ix, iy, iw, ih, (u) => at(ph - P(6).v * TAU)(u) * 2 - 1, fade(INK, 0.55)); }      // the right side, SPREAD behind the left
    pad2(x, y, W, H, dv, P(0), k === 9 ? P(2) : P(1), (k === 7 ? "Chorus: the sound and a copy of it that drifts" : k === 8 ? "Flanger: the notches it cuts in the sound, sweeping" : "Phaser: " + (P(3).max === 3 ? (val(P(3)) + 1) * 2 : val(P(3)) + 1) + " stages cut their notches around the centre, sweeping")
      + ". Drag across for the rate, " + P(0).text + ", up and down for " + (k === 9 ? "the centre, " + P(2).text : "the depth, " + P(1).text)); break; }
  case 10: { const xl = ix + Math.round((0.12 + 0.28 * P(3).v) * iw), xh = ix + Math.round((0.55 + 0.35 * P(4).v) * iw), edges = [ix, xl, xh, ix + iw];
    rect(ix, mid, iw, 1, GREY);
    [0, 1, 2].forEach((b) => { const g = P(b).v * 2 - 1, bw = edges[b + 1] - edges[b] - 2, hh = Math.round(Math.abs(g) * (ih / 2 - 3)), kill = g <= -0.99;
      if (kill) dith(edges[b] + 1, iy + 1, bw, ih - 2, "vl", GREY); else fillr(edges[b] + 1, g >= 0 ? mid - hh : mid + 1, bw, Math.max(1, hh), g >= 0 ? c : fade(c, 0.5));
      text(edges[b] + 3, iy + 1, kill ? "KILL" : ["LOW", "MID", "HIGH"][b], kill ? REC : DIM);
      grab(edges[b] + (bw >> 1), mid - Math.round(g * (ih / 2 - 3)), dv, null, P(b), 1, ih - 6, ["Low", "Mid", "High"][b] + " band, " + P(b).text + ". Drag up for more, down for less; all the way down kills it"); });
    rect(xl, iy, 1, ih, INK); rect(xh, iy, 1, ih, INK);
    break; }
  case 11: if (L) {                                    // (duck-after.png) the key's hits, the last two seconds of them, along the foot: each a mark under the dip it makes
      const kv = fxWatch(dv, 2), key = sel.t + ":" + dv, hst = duckHist.get(key) || { a: [], up: false };
      duckHist.set(key, hst);
      const lv = kv && kv.length ? kv[0] : 0, hitNow = lv > 0.3 && !hst.up; hst.up = lv > 0.3 ? true : lv < 0.15 ? false : hst.up;
      hst.a.push({ t: now, hit: hitNow }); while (hst.a.length && now - hst.a[0].t > 2000) hst.a.shift();
    } { const amt = P(0).v, rel = 0.1 + P(3).v * 0.6, atk = 0.02 + P(2).v * 0.15, ph = (u) => fr(u * 2 - t * bpm / 240);
    area(ix, iy, iw, ih, (u) => { const q = ph(u); return 0.95 - amt * 0.85 * (q < atk ? q / atk : Math.max(0, 1 - (q - atk) / rel)); }, c);
    if (L) { const hst = duckHist.get(sel.t + ":" + dv); if (hst) for (const h of hst.a) if (h.hit) rect(ix + iw - 3 - Math.round((now - h.t) / 2000 * (iw - 4)), base - 6, 3, 6, INK); }
    meter(x + W + (L ? 3 : 4), y, L ? 9 : 8, H, (1 - gr) * 2);
    pad2(x, y, W, H, dv, P(3), P(0), "Duck: the sound dips when it is loud and comes back. Drag across for how slowly it comes back, " + P(3).text + ", up and down for how far it dips, " + P(0).text + ". The bar beside it is how far it is down now"); break; }
  case 12: { const wow = P(2).v, turn = t * (1.5 + Math.sin(t * 0.8) * wow);
    reel(ix + 14, iy + 12, 9, turn); reel(ix + iw - 15, iy + 12, 9, turn);
    for (let i = 0; i < iw - 46; i += 4) rect(ix + 23 + ((i + Math.floor(t * 20)) % (iw - 46)), iy + 21 + Math.round(Math.sin(t * 9 + i) * P(3).v * 1.5), 2, 1, fade(c, 0.6));
    { const sp = Math.max(5, Math.min(iw - 8, Math.round(ECF_BEATS[val(P(0))] / 4 * iw * 0.9))), fb = P(1).v;
      for (let i = 0, a = 1; a > 0.04 && i < 40; i++, a *= Math.min(0.97, fb)) { const bx = ix + i * sp + Math.round(Math.sin(t * 2.2 + i) * wow * 2), bh = Math.max(1, Math.round(a * 30)); if (bx > ix + iw - 4) break; rect(bx, base - bh, 3 + Math.round(P(4).v * 2), bh, i ? fade(c, 0.35 + 0.65 * a) : INK); if (fb < 0.02) break; } }
    pad2(x, y, W, H, dv, P(0), P(1), "Tape echo: repeats off a tape that does not run true. Drag across for the time, " + P(0).text + ", up and down for feedback, " + P(1).text); break; }
  case 13: if (L) { ecfCassette(ix, iy, iw, ih, dv, P, c, t); break; } { const wow = P(0).v, turn = t * (1.2 + Math.sin(t * 0.7) * wow * 1.2);
    box(ix + 8, iy + 4, iw - 16, ih - 10, c); box(ix + 30, iy + 12, iw - 60, 26, GREY);
    reel(ix + 46, iy + 25, 9, turn); reel(ix + iw - 47, iy + 25, 9, turn * 1.3);
    for (let i = 0; i < Math.round(P(2).v * 40); i++) rect(ix + 10 + Math.floor(scene.hash(i, Math.floor(t * 12), 5) * (iw - 20)), iy + 42 + Math.floor(scene.hash(i, Math.floor(t * 12), 9) * 8), 1, 1, DIM);
    if (P(3).v > 0.01 && scene.hash(Math.floor(t * 9), 1, 3) < P(3).v) rect(ix + 12 + Math.floor(scene.hash(Math.floor(t * 9), 2, 3) * (iw - 26)), iy + 41, 2, 9, INK);
    if (P(4).v > 0.01 && scene.hash(Math.floor(t * 4), 4, 3) < P(4).v * 0.7) dith(ix + 9, iy + 5, iw - 18, ih - 12, "vl", GREY);
    pad2(x, y, W, H, dv, P(0), P(2), "Cassette: wow and flutter, hiss, crackle and drop-outs. Drag across for wow, " + P(0).text + ", up and down for hiss, " + P(2).text); break; }
  case 14: { const beats = ECF_BEATS[val(P(1))], sh = val(P(4)), q = fr(t * bpm / 60 / beats), lf = sh === 0 ? Math.sin(q * TAU) : sh === 1 ? 1 - 4 * Math.abs(q - 0.5) : q < 0.5 ? 1 : -1;
    const pan = lf * P(3).v, lev = 1 - P(2).v * (0.5 + 0.5 * lf), cx = ix + (iw >> 1) + Math.round(pan * (iw / 2 - 10)), r = Math.max(2, Math.round(3 + lev * 9)), wd = P(0).v * 2 - 1;
    rect(ix + (iw >> 1), iy, 1, ih, GREY); text(ix + 2, iy + 1, "L", DIM); text(ix + iw - 7, iy + 1, "R", DIM);
    plot(ix, iy + ih - 14, iw, 12, (u) => { const qq = fr(u * 2); return (sh === 0 ? Math.sin(qq * TAU) : sh === 1 ? 1 - 4 * Math.abs(qq - 0.5) : qq < 0.5 ? 1 : -1) * 0.8; }, fade(c, 0.5));
    fillr(cx - r - Math.round(Math.abs(wd) * 8), mid - 6 - (r >> 1), 2 * r + Math.round(Math.abs(wd) * 16), r, c);
    if (L) for (let b = 0; b < 5; b++) rect(ix + Math.round(b * (iw - 1) / 4), iy + ih - 6, 1, 6, INK);      // the beats: the cycle begins where a bar does
    pad2(x, y, W, H, dv, P(3), P(2), "Motion: the sound moved from side to side and up and down in level, in time. Drag across for how far it pans, " + P(3).text + ", up and down for tremolo, " + P(2).text + ". It turns once every " + P(1).text); break; }
  case 15: { const fq = P(1).v * 2 - 1, car = 2 + Math.abs(fq) * 22, shift = val(P(0)) === 1;
    rect(ix, mid, iw, 1, GREY);
    plot(ix, iy, iw, ih, (u) => Math.sin(TAU * (u * 2 + t * 0.3)) * 0.8, GREY);
    plot(ix, iy, iw, ih, (u) => shift ? Math.sin(TAU * (u * (2 + fq * 6) + t * 0.3)) * 0.8 : Math.sin(TAU * (u * 2 + t * 0.3)) * Math.sin(TAU * (u * car + t * 0.9)) * 0.8, c);
    pad2(x, y, W, H, dv, P(1), P(3), (shift ? "Rings, shifting: every part of the sound moved up or down by the same amount" : "Rings: the sound multiplied by a tone") + ". Drag across for that tone's frequency, " + P(1).text + ", up and down for feedback, " + P(3).text); break; }
  default: { const g = Math.pow(10, P(0).v * 18 / 20), ceil = Math.pow(10, (-12 + 12 * P(1).v) / 20), cy2 = Math.round(ceil * (ih / 2 - 2));
    plot(ix, iy, iw, ih, (u) => Math.max(-1, Math.min(1, Math.sin(TAU * (u * 2 + t * 0.4)) * 0.35 * g)) , GREY);
    plot(ix, iy, iw, ih, (u) => Math.max(-ceil, Math.min(ceil, Math.sin(TAU * (u * 2 + t * 0.4)) * 0.35 * g)) * 0.97, c);
    dith(ix, mid - cy2 - 1, iw, 1, "vl", INK); dith(ix, mid + cy2 + 1, iw, 1, "vl", INK);
    meter(x + W + (L ? 3 : 4), y, L ? 9 : 8, H, (1 - gr) * 2);
    pad2(x, y, W, H, dv, P(0), P(1), "Limiter: nothing passes the two lines. Drag across for the gain into it, " + P(0).text + ", up and down for the ceiling, " + P(1).text + ". The bar beside it is how much it is holding back"); }
  }
  if (L && L.side) fxSide(x + W + 6, y, L.side, H, dv, L.items(P), c);
  if (L) return fxGrid(x, y, dv, L.pw, L.rows(P), c);     // laid out as the review's mock-ups have it
  let kx = x;
  // a value in words (a time, a mode) as a number under its name, its name on the knobs' row and kept clear of the knob before it
  lab.forEach((l, i) => { const q = P(i), cw = ecfCell(k, i); if (cw > 34) numCell(dv, q, kx + 6, y + 76, cw - 8, l, c); else knobCell(dv, q, kx, y + 76, l, 34); kx += cw; });
}

