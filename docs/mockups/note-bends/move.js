// SPDX-License-Identifier: MPL-2.0
// The Move with a step held: the TRIG page as it is today (core/ui.c), and the new BEND page after it. Its screen is drawn dot for dot
(() => {
const C = window.Clip, S = C.S, HOLD = 300, SHOW = 1400;
const TRK = [255, 200, 20], WHITE = [255, 255, 255], GREY = [84, 84, 84], DGREY = [42, 42, 42], OFF = [20, 21, 24], GREEN = [0, 224, 80], BLUE = [40, 110, 255];
const mix = (c, k) => c.map((v) => Math.round(v * k)), R1 = (v) => Math.round(v * 10) / 10;
// the eight knobs: the way they lie is the way the line runs, from its start to its end
const KN = [
  { k: "a", name: "START", say: "Start", kind: "semi" }, { k: "i", name: "IN", say: "In", kind: "part" }, { k: "o", name: "OUT", say: "Out", kind: "part" }, { k: "b", name: "END", say: "End", kind: "semi" },
  { k: "next", name: "TO NEXT", say: "To the next chord", kind: "bool" }, { k: "c", name: "CURVE", say: "Curve", kind: "bi" }, { k: "p", name: "PRESS START", say: "Pressure at the start", kind: "pct" }, { k: "q", name: "PRESS END", say: "Pressure at the end", kind: "pct" }];
const M = { page: "home", hold: -1, sel: null, card: null, toast: null, shift: false, last: [60, 63, 67], scale: null, home: "home" }, down = new Map();
let onSay = () => {}, said = "";
const say = (t) => { said = t; onSay(t); }, isDown = (c) => down.has(c), toast = (t) => (M.toast = { t, until: performance.now() + SHOW });
const IV = [0, 2, 3, 5, 7, 8, 10], padPitch = (i) => { const d = (3 - (i >> 3)) * 3 + (i & 7); return 48 + 12 * Math.floor(d / 7) + IV[d % 7]; };      // ISO KEY in C minor, three steps of the scale a row
const held = () => (M.hold >= 0 ? C.chord(M.hold) : []), chosen = () => held().filter((n) => !M.sel || n.pitch === M.sel);
const vtxt = (d, v) => (d.kind === "semi" ? (v > 0 ? "+" : "") + R1(v) : d.kind === "bool" ? (v ? "ON" : "OFF") : d.kind === "bi" ? (Math.abs(v) < 0.02 ? "0" : (v > 0 ? "+" : "") + Math.round(v * 100)) : Math.round(v * 100) + "%");
const unit = (d, v) => (d.kind === "semi" ? (Math.abs(v) === 1 ? "SEMITONE" : "SEMITONES") : d.kind === "part" ? "OF THE NOTE" : d.k === "c" ? (Math.abs(v) < 0.02 ? "STRAIGHT" : v > 0 ? "FAST FIRST" : "SLOW FIRST") : "");
function words(d, v) {
  if (d.kind === "semi") return v ? Math.abs(R1(v)) + (Math.abs(v) === 1 ? " semitone " : " semitones ") + (v > 0 ? "above" : "below") : "on the note's pitch";
  if (d.kind === "bool") return v ? "on" : "off";
  return d.k === "c" ? (Math.abs(v) < 0.02 ? "straight" : Math.round(Math.abs(v) * 100) + "%, " + (v > 0 ? "fast first" : "slow first")) : Math.round(v * 100) + "%" + (d.kind === "part" ? " of the note" : "");
}
const who = () => { const h = held(); return !h.length ? "no notes" : M.sel ? C.spoken(M.sel) : h.length === 1 ? C.spoken(h[0].pitch) : "all " + h.length + " notes"; };

// ---- the hands. A press shows only as a press; a step held for the hold window is held, let go sooner it is a click
function press(c) {
  if (down.has(c)) return;
  if (!c.startsWith("step")) tickHands(true); else tickHands();
  const b = { t: performance.now(), used: false }; down.set(c, b);
  const m = c.match(/^(step|pad)(\d+)$/), i = m ? +m[2] - 1 : 0;
  if (m && m[1] === "step") {
    if (M.hold >= 0 && M.hold !== i) { b.used = true; const n = held(), d = (i - M.hold + 16) % 16 + 1; if (n.length) { C.keep("LENGTH"); const to = n.every((q) => q.len === d) ? 1 : d; n.forEach((q) => (q.len = to)); C.changed(); lenSaid(to); } }
  } else if (m) pad(padPitch(i), b);
  else if (c === "press") wheelPress();
  else if (c === "play") { C.play(); say(S.play ? "Playing" : "Stopped"); }
  else if (c === "undo") { const u = isDown("shift") ? C.redo() : C.undo(); toast(u ? (isDown("shift") ? "REDO " : "UNDO ") + u : isDown("shift") ? "NOTHING TO REDO" : "NOTHING TO UNDO"); say(u ? (isDown("shift") ? "Redo, " : "Undo, ") + u.toLowerCase() : "Nothing to undo"); }
  else if (c === "back") { if (M.page !== "home") { M.page = "home"; M.sel = null; say(M.hold >= 0 ? stepWords() : "Sub synth"); } }
  else if (["plus", "minus", "left", "right", "loop", "copy", "mute", "sample", "capture", "mode", "rec"].includes(c)) { toast("NOT IN THIS MOCKUP"); say("Not in this mockup"); }
}
function release(c) {
  const b = down.get(c); if (!b) return; down.delete(c);
  const m = c.match(/^step(\d+)$/); if (!m) return;
  const s = +m[1] - 1;
  if (M.hold === s) { M.hold = -1; M.sel = null; M.card = null; return; }
  if (b.used || M.hold >= 0) return;
  C.keep("STEP"); const h = C.chord(s);                              // a click: the step off, or on with the notes last played, which take the shape for new notes
  if (h.length) { S.notes = S.notes.filter((n) => n.s !== s); say("Step " + (s + 1) + " off"); } else { M.last.forEach((p) => C.add(s, p)); say("Step " + (s + 1) + " on"); }
  C.changed();
}
const stepWords = () => "Step " + (M.hold + 1) + (held().length ? ": " + held().map((n) => C.spoken(n.pitch)).join(", ") : ", empty");
function wheelPress() {
  if (M.hold < 0) { toast("HOLD A STEP FIRST"); return say("Hold a step first"); }
  M.page = M.page === "home" ? "trig" : M.page === "trig" ? "bend" : "home"; M.sel = null; M.card = null;
  say(M.page === "trig" ? "Trig page" : M.page === "bend" ? "Bend page, " + who() : stepWords());
}
function lenSaid(l) { M.card = { len: l, until: performance.now() + SHOW }; say("Note length: " + l + (l === 1 ? " step" : " steps")); }
let wt = 0;
function wheel(d) {                                                 // with a step held it is the notes' length, as today, on every page
  tickHands(true);
  if (M.hold < 0) { toast("HOLD A STEP FIRST"); return; }
  const n = held(); if (!n.length) return;
  if (performance.now() - wt > 600) C.keep("LENGTH"); wt = performance.now();
  n.forEach((q) => (q.len = C.clamp(q.len + d, 1, 16))); C.changed(); lenSaid(n[0].len);
}
function pad(p, b) {
  if (M.hold < 0) { M.last = [...[...down.keys()].filter((c) => c.startsWith("pad")).map((c) => padPitch(+c.slice(3) - 1))]; M.last = [...new Set(M.last)]; return; }
  const h = held(), on = h.find((n) => n.pitch === p);
  if (M.page === "bend" && on) { M.sel = M.sel === p || h.length === 1 ? null : p; M.card = null; return say(M.sel ? "Only " + C.spoken(p) : "All " + h.length + " notes"); }      // NEW: here a lit pad chooses its note, and again: all of them
  C.keep("NOTE");
  if (on) { S.notes = S.notes.filter((n) => n !== on); say(C.spoken(p) + " off"); } else if (h.length < 8) { C.add(M.hold, p, h.length ? { len: h[0].len } : {}); say(C.spoken(p) + " on"); }
  C.changed();
}
const touched = { k: -1, kept: false };
function touch(k, on) {                                             // a finger on a knob shows its card; a turn changes it; one touch is one step of undo
  if (on) tickHands(true);
  if (M.page !== "bend") { if (on) { toast("AS TODAY"); say(M.page === "trig" ? "The Trig page's knobs are as today" : "The knobs are as today"); } return; }
  if (on) { touched.k = k; touched.kept = false; touched.acc = 0; M.card = { k, until: Infinity }; cardSay(k); if (isDown("delete")) reset(k); } else if (M.card && M.card.k === k) { M.card.until = performance.now() + 700; touched.k = -1; }
}
const list = () => (M.hold >= 0 ? chosen() : [S.def]);
function cardSay(k) { const d = KN[k], l = list(); if (!l.length) return say("No notes on this step"); const same = l.every((n) => vtxt(d, n[d.k]) === vtxt(d, l[0][d.k])); say(d.say + ": " + (d.k === "b" && l[0].next ? "the next chord" : same ? words(d, l[0][d.k]) : "the notes differ") + (M.hold < 0 ? ", for new notes" : "")); }
const keepOnce = () => { if (!touched.kept && M.hold >= 0) { C.keep("BEND"); touched.kept = true; } };
function reset(k) { keepOnce(); for (const n of list()) n[KN[k].k] = C.PLAIN[KN[k].k]; C.changed(); cardSay(k); }
function knob(k, d) {                                               // d: clicks. A semitone a click, with Shift a tenth
  if (M.page !== "bend" || !d) return;
  const q = KN[k], l = list(); if (!l.length) { toast("NO NOTES HERE"); return say("No notes on this step"); }
  keepOnce();
  for (const n of l) {
    if (q.kind === "semi") { if (q.k === "b" && n.next) { n.next = false; n.b = 0; } n[q.k] = R1(C.clamp((isDown("shift") ? n[q.k] : Math.round(n[q.k])) + d * (isDown("shift") ? 0.1 : 1), -24, 24)); }
    else if (q.kind === "bool") n.next = d > 0;
    else n[q.k] = C.clamp(Math.round((n[q.k] + d * (q.k === "c" ? 0.1 : 0.05)) * 100) / 100, q.k === "c" ? -1 : q.kind === "part" ? 0.05 : 0, 1);
  }
  M.card = { k, until: touched.k === k ? Infinity : performance.now() + SHOW }; C.changed(); cardSay(k);
}
function tickHands(now) {                                            // now: another control joins in, so the step counts as held at once
  const t = performance.now();
  if (M.hold < 0) for (const [c, b] of down) { const m = c.match(/^step(\d+)$/); if (m && !b.used && (now || t - b.t >= HOLD)) { M.hold = +m[1] - 1; b.used = true; M.sel = null; M.scale = null; say(M.page === "bend" ? "Step " + (M.hold + 1) + ", " + who() : stepWords()); break; } }
  if (M.sel && !held().some((n) => n.pitch === M.sel)) M.sel = null;
}

// ---- the lights
function lights() {
  const q = C.now(), pads = [], steps = [], h = held(), ch = new Set(chosen().map((n) => n.pitch)), on = new Set(h.map((n) => n.pitch)), to = new Set(), pl = new Set();
  if (M.page === "bend" && h.length) { const p = C.pairs(M.hold); for (const n of chosen()) if (n.next && p.get(n.id)) to.add(p.get(n.id).pitch); }
  if (q && M.hold < 0) for (const n of S.notes) if (C.into(n) >= 0) pl.add(n.pitch);
  for (let i = 0; i < 32; i++) {
    const p = padPitch(i); let c = p % 12 === 0 ? mix(TRK, 0.42) : GREY;
    if (M.hold >= 0) c = mix(c, 0.5);
    if (to.has(p)) c = BLUE;                                         // NEW: where the notes glide to
    if (pl.has(p)) c = GREEN;
    if (on.has(p)) c = M.page !== "bend" || ch.has(p) ? WHITE : mix(TRK, 0.75);
    if (isDown("pad" + (i + 1)) && M.hold < 0) c = WHITE;
    pads.push(c);
  }
  for (let i = 0; i < 16; i++) { let c = C.chord(i).length ? TRK : i % 4 ? DGREY : GREY; if (q && q.s === i) c = GREEN; if (isDown("step" + (i + 1)) || M.hold === i) c = WHITE; steps.push(c); }
  const l = list()[0], knobs = KN.map((d) => { if (M.page !== "bend" || !l) return M.page === "bend" ? OFF : mix(TRK, 0.45); const v = l[d.k]; const f = d.kind === "semi" ? (d.k === "b" && l.next ? 1 : Math.abs(v) / 24) : d.kind === "bool" ? +v : Math.abs(v); return mix(TRK, 0.1 + 0.9 * Math.min(1, f)); });
  return { pads, steps, knobs };
}

// ---- the screen, 128 x 64 dots
const px = new Uint8Array(128 * 64), F5 = window.FONT5;
const TINY = { 32: 0, 37: 0o51245, 43: 0o02720, 45: 0o00700, 46: 0o00002, 47: 0o11244, 48: 0o75557, 49: 0o26227, 50: 0o61247, 51: 0o61216, 52: 0o55711, 53: 0o74616, 54: 0o34757, 55: 0o71222, 56: 0o75757, 57: 0o75716, 58: 0o02020, 65: 0o25755, 66: 0o65656, 67: 0o34443, 68: 0o65556, 69: 0o74647, 70: 0o74644, 71: 0o34553, 72: 0o55755, 73: 0o72227, 74: 0o11152, 75: 0o55655, 76: 0o44447, 77: 0o57555, 78: 0o65555, 79: 0o25552, 80: 0o65644, 81: 0o25571, 82: 0o65655, 83: 0o34216, 84: 0o72222, 85: 0o55557, 86: 0o55552, 87: 0o55575, 88: 0o55255, 89: 0o55222, 90: 0o71247 };
const set = (x, y, v = 1) => { x |= 0; y |= 0; if (x >= 0 && x < 128 && y >= 0 && y < 64) px[y * 128 + x] = v; };
const fill = (x, y, w, h, v = 1) => { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) set(x + i, y + j, v); };
const hl = (x, y, w, v = 1) => fill(x, y, w, 1, v), vl = (x, y, h, v = 1) => fill(x, y, 1, h, v), rect = (x, y, w, h) => { hl(x, y, w); hl(x, y + h - 1, w); vl(x, y, h); vl(x + w - 1, y, h); };
const dotsH = (x, y, w, s) => { for (let i = 0; i < w; i += s) set(x + i, y); }, dotsV = (x, y, h, s) => { for (let i = 0; i < h; i += s) set(x, y + i); };
const w5 = (t, k = 1) => (t.length ? (t.length * 6 - 1) * k : 0), wt3 = (t, k = 1) => (t.length ? (t.length * 4 - 1) * k : 0);
function t5(x, y, t, v = 1, k = 1) { for (const ch of t) { const g = F5[ch.charCodeAt(0) - 32] || F5[0]; for (let c = 0; c < 5; c++) for (let r = 0; r < 7; r++) if (g[c] >> r & 1) fill(x + c * k, y + r * k, k, k, v); x += 6 * k; } }
function tiny(x, y, t, v = 1, k = 1) { for (const ch of t) { const g = TINY[ch.charCodeAt(0)] || 0; for (let r = 0; r < 5; r++) for (let c = 0; c < 3; c++) if (g >> ((4 - r) * 3 + (2 - c)) & 1) fill(x + c * k, y + r * k, k, k, v); x += 4 * k; } }
const YT = (sc, y0, h) => (p) => y0 + h - 1 - (p - sc.lo) / (sc.hi - sc.lo) * (h - 1);
// a note's line: as thick as it is pressed; not chosen: one dot thick
function lineOf(n, x0, w, Y, thick, u0 = 0, u1 = 1) {
  let y1 = null;
  for (let x = Math.round(u0 * (w - 1)); x <= Math.round(u1 * (w - 1)); x++) {
    const u = w > 1 ? x / (w - 1) : 0, y = Math.round(Y(n.pitch + C.bendAt(n, u))), a = y1 === null ? y : Math.min(y, y1), b = y1 === null ? y : Math.max(y, y1), t = thick ? 1 + Math.round(4 * C.pressAt(n, u)) : 1, up = (t - 1) >> 1;
    vl(x0 + x, a - up, b - a + t); y1 = y;
  }
}
// a step's notes over the time to the next chord, at their pitches; the next chord's stand at the right edge
function picture(s, y0, h, pick) {
  const ns = C.chord(s), g = C.gap(s), T = Math.max(g, ...ns.map(C.lenOf)), x0 = 4, W = 112, nx = C.chord((s + g) % 16), ps = [];
  if (!ns.length) return;
  for (const n of ns) { ps.push(n.pitch, n.pitch + n.a, n.pitch + C.endOf(n)); } for (const n of nx) if (g < 16) ps.push(n.pitch);
  let lo = Math.min(...ps) - 1.5, hi = Math.max(...ps) + 1.5; if (hi - lo < 14) { const m = (14 - hi + lo) / 2; lo -= m; hi += m; }
  const k = M.scale && M.scale.s === s ? M.scale : (M.scale = { s, lo, hi }); k.lo += (lo - k.lo) * 0.2; k.hi += (hi - k.hi) * 0.2;
  const Y = YT(k, y0, h), xe = x0 + Math.round(g / T * W);
  if (g < 16) { dotsV(xe, y0, h, 3); for (const n of nx) fill(xe + 3, Math.round(Y(n.pitch)) - 1, 8, 3); }
  for (const n of ns) { const w = Math.min(W, Math.round(C.lenOf(n) / T * W)); dotsH(x0, Math.round(Y(n.pitch)), w, 4); }
  const mine = (n) => !pick || pick.includes(n);
  for (const q of [false, true]) for (const n of ns) if (mine(n) === q) lineOf(n, x0, Math.min(W, Math.round(C.lenOf(n) / T * W)), Y, q);
  const f = ns.map((n) => C.into(n) * C.lenOf(n) / T).find((v) => v >= 0);
  if (f !== undefined && S.play) { const x = x0 + Math.round(f * W); for (let y = y0; y < y0 + h; y++) set(x, y, y & 1); }
}
function bendPage() {
  const h = held(), c = chosen(), q = C.now();
  if (M.hold < 0) {                                                 // no step held: what plays, live
    t5(2, 1, "BEND", 1, 2); let s = q ? q.s : 0; for (let k = 0; k < 16; k++) if (C.chord((s - k + 16) % 16).length) { s = (s - k + 16) % 16; break; }
    const l = "STEP " + (s + 1); t5(126 - w5(l), 5, l); picture(s, 19, 43, null); return;
  }
  t5(2, 1, !h.length ? "EMPTY" : M.sel ? C.name(M.sel) : h.length === 1 ? C.name(h[0].pitch) : "ALL " + h.length, 1, 2); t5(126 - w5("BEND", 2), 1, "BEND", 1, 2);
  picture(M.hold, 19, 43, c);
}
function card(k) {                                                  // a knob touched: its name, its own picture and its value have the screen
  const d = KN[k], l = list(), n = l[0]; if (!n) return bendPage();
  fill(0, 0, 128, 9); tiny(3, 2, d.name, 0); tiny(125 - wt3("K" + (k + 1)), 2, "K" + (k + 1), 0);
  const toN = d.k === "b" && n.next, same = l.every((q) => vtxt(d, q[d.k]) === vtxt(d, n[d.k]) && q.next === n.next), v = toN ? "NEXT" : same ? vtxt(d, n[d.k]) : "VARIES", u = toN ? (l.length === 1 && C.target(n) ? "IS " + C.name(C.target(n).pitch) : "CHORD") : same ? unit(d, n[d.k]) : "";
  tiny(70, 17, v, 1, 2); if (u) tiny(70, 30, u);
  const bx = 70, by = 40, bw = 56;
  if (d.kind === "bool") { [0, 1].forEach((i) => (i === +n.next ? fill : rect)(bx + i * 30, by, 26, 9)); }
  else { rect(bx, by, bw, 9); const bi = d.kind === "semi" || d.kind === "bi", f = toN ? 1 : d.kind === "semi" ? n[d.k] / 24 : n[d.k]; if (bi) { const m = bx + bw / 2, w = Math.round(f * (bw / 2 - 2)); vl(m, by - 1, 11); w > 0 ? fill(m, by + 2, w, 5) : fill(m + w, by + 2, -w, 5); } else fill(bx + 2, by + 2, Math.round(f * (bw - 4)), 5); }
  // the picture: the note's line, the part this knob makes thick, a dot running along it
  const m = M.hold >= 0 ? n : { ...n, pitch: 60, next: false }, X = 4, W = 54, e = C.endOf(m), lo = Math.min(0, m.a, e) - 1, hi = Math.max(0, m.a, e) + 1, r = Math.max(hi - lo, 6), mid = (lo + hi) / 2, Y = YT({ lo: m.pitch + mid - r / 2, hi: m.pitch + mid + r / 2 }, 16, 40), P = d.k === "p" || d.k === "q";
  dotsH(X, Math.round(Y(m.pitch)), W, 3); lineOf(m, X, W, Y, P);
  const flat = { ...m, p: 0.4, q: 0.4 }, part = { a: [0, m.i], i: [0, m.i], o: [1 - m.o, 1], b: [1 - m.o, 1], next: [1 - m.o, 1], c: null }[d.k];
  if (part) lineOf(flat, X, W, Y, true, ...part); else if (d.k === "c") { lineOf(flat, X, W, Y, true, 0, m.a ? m.i : 0); lineOf(flat, X, W, Y, true, e ? 1 - m.o : 1, 1); }
  if (d.k === "i" && !m.a || d.k === "o" && !e) { const a = X + Math.round(part[0] * W), b = X + Math.round(part[1] * W); hl(a, 58, b - a); vl(a, 56, 5); vl(b - 1, 56, 5); }
  if (d.k === "next" || toN) { const y = Math.round(Y(m.pitch + e)); if (m.next) fill(X + W + 1, y - 2, 5, 5); }
  const f = (performance.now() % 1400) / 1400, x = X + Math.round(f * (W - 1)), y = Math.round(Y(m.pitch + C.bendAt(m, f))); fill(x - 3, y - 3, 7, 7, 0); fill(x - 2, y - 2, 5, 5);
}
function lenCard(l) { fill(0, 0, 128, 9); tiny(3, 2, "LENGTH", 0); tiny(70, 17, String(l), 1, 2); tiny(70, 30, l === 1 ? "STEP" : "STEPS"); rect(70, 40, 56, 9); fill(72, 42, Math.round(l / 16 * 52), 5); fill(4, 26, Math.min(58, Math.round(l * 3.6)), 10); for (let i = 0; i < 16; i++) vl(4 + Math.round(i * 3.6), 40, i % 4 ? 4 : 8); }
function stepCard() {                                               // a step held on any other page: as it is today
  const h = held(), t = h.map((n) => C.name(n.pitch)).join(" ").slice(0, 7); t5(2, 4, h.length ? t : "EMPTY", 1, 2); if (!h.length) return;
  t5(126 - w5("100", 2), 1, "100", 1, 2); fill(90, 18, 38, 4); hl(119, 20, 8, 0);
  for (let i = 0; i < 21; i++) set(4 + i * 6, 46); for (let i = 0; i < 6; i++) vl(4 + i * 24, 44, 3); vl(28, 27, 21); fill(28, 30, Math.min(99, h[0].len * 24), 10);
}
function homePage() {                                               // the synth's own page, as it is today (its picture stands still here)
  tiny(1, 1, "SUB"); for (let i = 0; i < 7; i++) i === 3 ? fill(108, 1, 3, 5) : hl(92 + i * 5 + (i > 3 ? 2 : 0), 3, 3); dotsH(0, 7, 128, 2);
  for (let i = 0; i < 9; i++) vl(3 + i * 3, 23 + (i > 7 ? 10 : i > 6 ? 4 : 0), 16 - (i > 7 ? 10 : i > 6 ? 4 : 0)), vl(4 + i * 3, 23 + (i > 7 ? 10 : i > 6 ? 4 : 0), 16 - (i > 7 ? 10 : i > 6 ? 4 : 0)); dotsH(31, 38, 28, 3); vl(64, 10, 29);
  for (let i = 0; i < 60; i++) set(66 + i, 24 + Math.round(6 * Math.sin(i / 7 + performance.now() / 260) * (S.play ? 1 : 0.15)));
  [0.35, 0.3, 0.75, 0.3, 0.02, 0.15, 0.2, 0.75].forEach((v, i) => { const x = 7 + i * 16 + (i > 3 ? 1 : 0); dotsV(x, 44, 18, 2); hl(x - 1, 43, 3); hl(x - 1, 61, 3); const y = 57 - Math.round(v * 13); fill(x - 4, y, 9, 5); hl(x - 3, y + 2, 7, 0); });
}
function screen() {
  px.fill(0); tickHands();
  const t = performance.now(), c = M.card && t < M.card.until ? M.card : null;
  if (M.toast && t < M.toast.until) { const w = M.toast.t, k = w5(w, 2) <= 126 ? 2 : 1; t5(64 - w5(w, k) / 2, 28 - 3 * k + 3, w, 1, k); return px; }
  if (c && c.len) lenCard(c.len); else if (c && M.page === "bend") card(c.k); else if (M.page === "bend") bendPage(); else if (M.hold >= 0) stepCard(); else homePage();
  return px;
}
function restart(page = "home") { for (const c of [...down.keys()]) { down.get(c).used = true; down.delete(c); } Object.assign(M, { page, hold: -1, sel: null, card: null, toast: null, scale: null, last: [60, 63, 67] }); say(page === "bend" ? "Bend page" : "Sub synth"); }
window.Move = { M, KN, TINY, down: () => down, press, release, wheel, touch, knob, lights, screen, isDown, restart, padPitch, vtxt, unit, onSay: (f) => (onSay = f), said: () => said };
})();
