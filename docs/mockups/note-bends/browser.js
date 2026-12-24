// SPDX-License-Identifier: MPL-2.0
// The browser's clip editor with BEND beside NOTES: the same clip as on the Move. Dots are two screen dots, as in the page
(() => {
const C = window.Clip, S = C.S, M = window.Move, cv = document.getElementById("roll"), vals = document.getElementById("vals"), info = document.getElementById("info");
const COL = "#ffe61e", INK = "#eae6d4", PAPER = "#0f1219", PANEL = "#1a1e2a", WELL = "#0b0d13", OFF = "#2c3242", GREY = "#3a4256", DIM = "#9aa1b5", F5 = window.FONT5, SCALE = [0, 2, 3, 5, 7, 8, 10];
const HI = 75, ROWS = 24, KW = 30, TOP = 16, RUL = 9, LANE = 34;
const U = { mode: "bend", sel: new Set(), fix: null }, H = [];
let RH = 8, HT = 0, g = null, W = 184, k = 2, drag = null;
const fade = (c, a) => { const h = (s) => [1, 3, 5].map((i) => parseInt(s.slice(i, i + 2), 16)), p = h(PAPER); return "rgb(" + h(c).map((v, i) => Math.round(p[i] + (v - p[i]) * a)).join(",") + ")"; };
const R = (x, y, w, h, c) => { g.fillStyle = c; const a = Math.round(x) * k, b = Math.round(y) * k; g.fillRect(a, b, Math.round(x + w) * k - a, Math.round(y + h) * k - b); };
function T(x, y, s, c) { for (const ch of s) { const q = F5[ch.charCodeAt(0) - 32] || F5[0]; for (let i = 0; i < 5; i++) for (let r = 0; r < 7; r++) if (q[i] >> r & 1) R(x + i, y + r, 1, 1, c); x += 6; } }
function small(x, y, s, c) { for (const ch of s) { const q = M.TINY[ch.charCodeAt(0)] || 0; for (let r = 0; r < 5; r++) for (let i = 0; i < 3; i++) if (q >> ((4 - r) * 3 + 2 - i) & 1) R(x + i, y + r, 1, 1, c); x += 4; } }
const tw = (s) => s.length * 6 - 1, gx = () => KW + 1, gy = TOP + RUL, cw = () => (W - KW - 9) / 16, X = (s) => gx() + s * cw(), Y = (p) => gy + (HI - p) * RH + RH / 2 - 0.5, laneY = () => gy + ROWS * RH + 6;
const say = (t) => { info.textContent = t; };
const picked = () => S.notes.filter((n) => U.sel.has(n.id)), both = (n) => (U.sel.has(n.id) && U.sel.size > 1 ? picked() : [n]);
const wide = (n) => C.lenOf(n) * cw();

function draw() {
  if (!g) return;
  H.length = 0; R(0, 0, W, HT, PAPER);
  T(2, 4, "C MINOR", DIM);
  { let x = W - 2; for (const [id, nm] of [["bend", "BEND"], ["notes", "NOTES"]]) { const w = tw(nm) + 9; x -= w; const on = U.mode === id; R(x, 1, w - 1, 12, on ? COL : OFF); if (id === "notes") { R(x, 1, 1, 1, PAPER); R(x, 12, 1, 1, PAPER); } else { R(x + w - 2, 1, 1, 1, PAPER); R(x + w - 2, 12, 1, 1, PAPER); } T(x + 4, 4, nm, on ? PAPER : COL); H.push({ x: x - 1, y: -4, w: w + 1, h: 22, tap: () => { U.mode = id; say(id === "bend" ? "BEND: drag a note's ends up or down. Pull its right end onto the next chord to glide there." : "NOTES: a drag moves a note, as today."); } }); } }
  const q = C.now();
  for (let r = 0; r < ROWS; r++) {
    const p = HI - r, pc = p % 12, y = gy + r * RH, blk = [1, 3, 6, 8, 10].includes(pc), ins = SCALE.includes(pc), root = pc === 0;
    R(gx(), y, 16 * cw(), RH - 1, root ? OFF : ins ? PANEL : WELL);
    if (blk) R(0, y, 17, RH - 1, ins ? GREY : OFF); else R(0, y, KW - 2, RH - 1, root ? COL : ins ? INK : fade(INK, 0.4));
    if (ins && !root) R(KW - 2, y, 2, RH - 1, COL);
  }
  for (let r = 0; r < ROWS; r++) if ((HI - r) % 12 === 0) small(KW - 12, gy + r * RH + (RH > 6), C.name(HI - r), PAPER);
  R(gx(), TOP, 16 * cw(), RUL, fade(COL, 0.35));
  for (let i = 0; i <= 16; i++) { if (i % 4 === 0) { R(X(i), i % 16 ? TOP + 5 : TOP, 1, ROWS * RH + (i % 16 ? 4 : RUL), i % 16 ? GREY : DIM); } } T(gx() + 3, TOP + 1, "1", INK);
  if (q) R(X(q.s), TOP + RUL - 3, cw(), 2, COL);
  const bend = U.mode === "bend", has = (n) => n.a || n.b || n.next || n.p !== 0.5 || n.q !== 0.5, order = [...S.notes].sort((a, b) => U.sel.has(a.id) - U.sel.has(b.id));
  for (const n of order) {
    const x = X(n.s), y = Math.round(Y(n.pitch) - RH / 2 + 0.5), w = Math.min(n.len, 16 - n.s) * cw() - 1, on = U.sel.has(n.id);
    R(x + 1, y, w, RH - 1, bend ? fade(COL, 0.36) : on ? INK : COL);
    H.push({ x, y, w: w + 1, h: RH, note: n, drag: bend ? null : move(n), tap: () => pick(n), dbl: () => pick(n, true), press: () => { if (!bend) pick(n); } });
  }
  for (const n of order) if (bend || has(n)) {
    const on = U.sel.has(n.id), c = bend ? (on ? INK : COL) : PAPER, x0 = X(n.s) + 1, w = wide(n) - 1, room = X(16) - x0;
    let y1 = null;
    for (let i = 0; i <= Math.min(w, room); i++) { const u = i / w, y = Y(n.pitch + C.bendAt(n, u)), t = 1 + Math.round(5 * C.pressAt(n, u)), a = y1 === null ? y : Math.min(y, y1), b = y1 === null ? y : Math.max(y, y1), out = i > n.len * cw() - 1; if (!out || i % 3 < 2) R(x0 + i, Math.round(a - (t - 1) / 2), 1, Math.round(b - a) + t, bend || Math.abs(y - Y(n.pitch)) < 3 ? c : COL); y1 = y; }
    const f = C.into(n); if (f >= 0 && !S.flat && f * w < room) { const y = Y(n.pitch + C.bendAt(n, f)); R(x0 + f * w - 3, y - 3, 7, 7, PAPER); R(x0 + f * w - 2, y - 2, 5, 5, "#4bd26b"); }
  }
  if (bend) for (const n of order) {                                // the handles: its two ends; and for a chosen note where the way in ends and the way out begins
    const x0 = X(n.s) + 1, w = wide(n) - 1, e = C.endOf(n), on = U.sel.has(n.id), xe = Math.min(x0 + w, X(16) - 1), c = on ? INK : COL, dot = (x, y, z, col) => { R(x - z - 1, y - z - 1, 2 * z + 3, 2 * z + 3, PAPER); R(x - z, y - z, 2 * z + 1, 2 * z + 1, col); };
    const y0 = Y(n.pitch + n.a), ye = Y(n.pitch + e);
    if (on || n.a) { dot(x0 + 2, y0, 2, c); } H.push({ at: [x0 + 2, y0], z: on ? 0 : 3, drag: end(n, "a") });
    if (on || n.b || n.next) { dot(xe - 2, ye, 2, n.next ? "#3caaff" : c); } H.push({ at: [xe - 2, ye], z: on ? 0 : 3, drag: end(n, "b") });
    if (on && n.a) { const x = x0 + n.i * w; dot(x, Y(n.pitch), 1, "#4bd26b"); H.push({ at: [x, Y(n.pitch)], z: 1, drag: knee(n, "i") }); }
    if (on && e && x0 + (1 - n.o) * w < X(16)) { const x = x0 + (1 - n.o) * w; dot(x, Y(n.pitch), 1, "#4bd26b"); H.push({ at: [x, Y(n.pitch)], z: 1, drag: knee(n, "o") }); }
  }
  // the lane under the notes: how hard each is pressed, from its start to its end
  const ly = laneY(); R(0, ly - 3, W, 1, OFF); T(0, ly + 1, "PRESS", INK); R(gx(), ly + LANE - 1, 16 * cw(), 1, OFF);
  for (const [s] of new Map(S.notes.map((n) => [n.s, 1]))) {
    const ns = C.chord(s), x = X(s) + 1, w = Math.min(ns[0].len, 16 - s) * cw() - 2, sel = ns.filter((n) => U.sel.has(n.id));
    for (const n of [...ns.filter((n) => !U.sel.has(n.id)), ...sel]) { const on = U.sel.has(n.id); for (let i = 0; i < w; i++) { const h = Math.round((LANE - 4) * C.pressAt(n, i / w)); if (on || ns.length === 1) R(x + i, ly + LANE - 1 - h, 1, h, fade(COL, 0.36)); R(x + i, ly + LANE - 2 - h, 1, 2, on ? INK : COL); } }
    H.push({ x, y: ly, w, h: LANE, drag: { start: (p) => { C.keep("PRESSURE"); return { ns: sel.length ? sel : ns, k: p.x < x + w / 2 ? "p" : "q" }; }, move: (p, d) => { const v = C.clamp(Math.round((ly + LANE - p.y) / (LANE - 4) * 20) / 20, 0, 1); for (const n of d.ns) n[d.k] = v; C.changed(); say((d.k === "p" ? "PRESS START " : "PRESS END ") + Math.round(v * 100) + "%" + who(d.ns)); } } });
  }
  values();
}
const who = (l) => ", " + (l.length === 1 ? C.name(l[0].pitch) + " OF STEP " + (l[0].s + 1) : l.length + " NOTES") + ".";
function pick(n, all) { const c = C.chord(n.s); if (all) U.sel = new Set(c.map((q) => q.id)); else U.sel = U.sel.size === 1 && U.sel.has(n.id) ? new Set() : new Set([n.id]); say(U.sel.size ? "CHOSEN" + who(picked()) : "NOTHING CHOSEN."); }
const pt = (e) => { const r = cv.getBoundingClientRect(); return { x: (e.clientX - r.left) * W / r.width, y: (e.clientY - r.top) * HT / r.height, shift: e.shiftKey }; };
function end(n, key) {                                              // an end pulled up or down, a semitone at a time (with Shift a tenth); the right one pulled on to the next chord catches there
  return { start: (p) => { if (!U.sel.has(n.id)) U.sel = new Set([n.id]); C.keep("BEND"); return { y: p.y, v: C.endOf(n), a: n.a, l: both(n), x1: X(n.s) + n.len * cw() }; },
    move: (p, d) => {
      const g1 = C.gap(n.s) * cw() + X(n.s), next = key === "b" && p.x > Math.max(d.x1, g1) + 2, by = (d.y - p.y) / RH, r = (v) => C.clamp(p.shift ? Math.round(v * 10) / 10 : Math.round(v), -24, 24);
      for (const q of d.l) { if (key === "a") q.a = r(d.a + by); else { q.next = next; if (!next) q.b = r(d.v + by); } }
      C.changed(); say(key === "a" ? "START " + M.vtxt(M.KN[0], n.a) + who(d.l) : next ? "END: GLIDES TO " + C.name(C.target(n).pitch) + who(d.l) : "END " + M.vtxt(M.KN[3], n.b) + who(d.l));
    } };
}
const knee = (n, key) => ({ start: () => { C.keep("BEND"); return { l: both(n) }; }, move: (p, d) => { const u = (p.x - X(n.s) - 1) / (wide(n) - 1), v = C.clamp(Math.round((key === "i" ? u : 1 - u) * 20) / 20, 0.05, 1); for (const q of d.l) q[key] = v; C.changed(); say((key === "i" ? "IN " : "OUT ") + Math.round(v * 100) + "% OF THE NOTE" + who(d.l)); } });
const move = (n) => ({ start: (p) => { C.keep("MOVE"); return { x: p.x, y: p.y, s: n.s, q: n.pitch }; }, move: (p, d) => { const s = C.clamp(d.s + Math.round((p.x - d.x) / cw()), 0, 15), q = C.clamp(d.q - Math.round((p.y - d.y) / RH), HI - ROWS + 1, HI); if (S.notes.some((o) => o !== n && o.s === s && o.pitch === q)) return; n.s = s; n.pitch = q; C.changed(); say("MOVED TO " + C.name(q) + ", STEP " + (s + 1) + "."); } });

function hitAt(p) {
  let best = null, bd = 11;
  for (const h of H) if (h.at) { const d = Math.hypot(h.at[0] - p.x, h.at[1] - p.y) + h.z; if (d < bd) { bd = d; best = h; } }
  const on = H.find((h) => h.note && p.x >= h.x && p.x <= h.x + h.w && p.y >= h.y && p.y <= h.y + h.h);
  if (best && !(on && bd > 7)) return { ...best, note: on && on.note, tap: on && on.tap, dbl: on && on.dbl };
  return on || H.find((h) => !h.at && !h.note && p.x >= h.x && p.x <= h.x + h.w && p.y >= h.y && p.y <= h.y + h.h) || best;
}
let lastTap = 0, lastNote = null;
cv.addEventListener("pointerdown", (e) => {
  if (e.button || drag) return; window.MockPage.stop(); const p = pt(e), h = hitAt(p); if (!h) { U.sel = new Set(); return; }
  e.preventDefault(); try { cv.setPointerCapture(e.pointerId); } catch { /* gone already */ }
  drag = { h, p, id: e.pointerId, d: null }; if (h.press) h.press();
});
cv.addEventListener("pointermove", (e) => {
  const p = pt(e); if (!drag) { const h = hitAt(p); cv.style.cursor = h ? (h.at ? "grab" : "pointer") : "default"; return; }
  if (e.pointerId !== drag.id || !drag.h.drag) return;
  if (!drag.d) { if (Math.hypot(p.x - drag.p.x, p.y - drag.p.y) < 2) return; drag.d = drag.h.drag.start(drag.p); }
  drag.h.drag.move(p, drag.d);
});
const up = (e) => { if (!drag || e.pointerId !== drag.id) return; const { h, d } = drag; drag = null; if (d || e.type !== "pointerup") return; const t = performance.now(); if (h.dbl && h.note === lastNote && t - lastTap < 300) h.dbl(); else if (h.tap) h.tap(); lastTap = t; lastNote = h.note; };
cv.addEventListener("pointerup", up); cv.addEventListener("pointercancel", up);

// the chosen notes' numbers, the same eight as the Move's knobs
M.KN.forEach((d, i) => {
  const b = document.createElement("button"); b.type = "button"; b.id = "v-" + d.k; b.innerHTML = "<span></span><b></b>"; b.firstChild.textContent = d.name; vals.append(b);
  let y0 = 0, acc = 0, id = null, kept = false;
  const by = (n) => { const l = picked(); if (!l.length) return say("CHOOSE A NOTE FIRST."); if (!kept) { C.keep("BEND"); kept = true; } for (const q of l) { if (d.kind === "bool") q.next = n > 0; else if (d.kind === "semi") { if (d.k === "b" && q.next) { q.next = false; q.b = 0; } q[d.k] = C.clamp(q[d.k] + n, -24, 24); } else q[d.k] = C.clamp(Math.round((q[d.k] + n * (d.k === "c" ? 0.1 : 0.05)) * 100) / 100, d.k === "c" ? -1 : d.kind === "part" ? 0.05 : 0, 1); } C.changed(); say(d.name + " " + M.vtxt(d, l[0][d.k]) + who(l)); };
  b.addEventListener("pointerdown", (e) => { if (e.button) return; id = e.pointerId; y0 = e.clientY; acc = 0; kept = false; try { b.setPointerCapture(id); } catch { /* gone */ } });
  b.addEventListener("pointermove", (e) => { if (e.pointerId !== id) return; const n = Math.trunc((y0 - e.clientY) / 9); if (n !== acc) { by(n - acc); acc = n; } });
  b.addEventListener("pointerup", () => { if (id !== null && !acc && d.kind === "bool" && picked().length) { kept = false; by(picked()[0].next ? -1 : 1); } id = null; }); b.addEventListener("pointercancel", () => (id = null));
  b.addEventListener("keydown", (e) => { const n = { ArrowUp: 1, ArrowRight: 1, ArrowDown: -1, ArrowLeft: -1 }[e.key]; if (n) { e.preventDefault(); kept = false; by(n); } });
});
function values() {
  const l = picked(); document.getElementById("vwho").textContent = !l.length ? "Choose a note" : l.length === 1 ? C.name(l[0].pitch) + ", step " + (l[0].s + 1) : l.length + " notes, step " + (l[0].s + 1);
  M.KN.forEach((d, i) => { const b = vals.children[i], v = !l.length ? "-" : d.k === "b" && l[0].next ? "NEXT" : l.every((n) => n[d.k] === l[0][d.k]) ? M.vtxt(d, l[0][d.k]) : "VARIES"; if (b.lastChild.textContent !== v) b.lastChild.textContent = v; b.classList.toggle("dim", !l.length); });
}
function size() { const dpr = devicePixelRatio || 1, w = cv.parentElement.clientWidth; k = Math.max(1, Math.round(2 * dpr)); RH = innerWidth < 760 ? 6 : 8; HT = TOP + RUL + ROWS * RH + 6 + LANE + 2; W = Math.floor(w * dpr / k); cv.width = W * k; cv.height = HT * k; cv.style.width = W * k / dpr + "px"; cv.style.height = HT * k / dpr + "px"; g = cv.getContext("2d"); }
new ResizeObserver(size).observe(cv.parentElement);
window.Roll = { U, H, draw, pickStep: (s, p) => { U.sel = new Set(C.chord(s).filter((n) => !p || n.pitch === p).map((n) => n.id)); }, X, Y, dims: () => ({ W, HT }), say };
})();
