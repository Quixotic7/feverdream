// SPDX-License-Identifier: MPL-2.0
// The page round both halves: the small Move laid out as the unit or for a phone, the examples, and SHOW ME
(() => {
const C = window.Clip, S = C.S, M = window.Move, B = window.Roll, $ = (i) => document.getElementById(i), unit = $("unit"), hex = (c) => "rgb(" + c.join(",") + ")";
const G4 = { next: true, o: 0.45, c: -0.15 };
const UP = { p: 0.05, q: 1 }, FADE = { p: 0.7, q: 0.1 };
const EX = [
  { name: "Glide", text: "<b>Every note glides into the next chord.</b> Press Play. Hold a step and turn knob 5 to switch its glide off and on.", set: { 0: G4, 4: G4, 8: G4, 12: G4 }, show: () => showGlide() },
  { name: "One note", text: "<b>Bend one note of a chord.</b> Hold a step, tap one of its lit pads, then turn a knob.", set: { 0: [{}, {}, { b: 2, o: 0.35 }], 4: [{}, {}, { a: -2, i: 0.3 }], 8: [{}, {}, { b: -5, o: 0.5, c: -0.5 }], 12: [{}, { a: 1, i: 0.25 }, {}] }, show: () => showOne() },
  { name: "Swell", text: "<b>One note swells while the others fade.</b> Knobs 7 and 8 are its pressure at the start and the end.", set: { 0: [FADE, FADE, UP], 4: [UP, FADE, FADE], 8: [FADE, UP, FADE], 12: [{ p: 0.2, q: 0.8 }, { p: 0.2, q: 0.8 }, UP] }, show: () => showSwell() },
  { name: "Plain", text: "<b>Four plain chords.</b> Shape them yourself, on the Move or in the browser.", set: {}, show: null }];
// where each control is: on the unit (Move Designer's geometry) and on a phone held upright
const WIDE = { W: 1008, H: 462 }, NARROW = { W: 369, H: 352 };
{
  const r = (c, x, y, q) => (WIDE[c] = [x - q, y - q - 8, 2 * q, 2 * q, 1]);
  for (const [c, x, y, q] of [["back", 45, 269, 24], ["mode", 104, 269, 24], ["capture", 903, 139, 24], ["sample", 961, 139, 24], ["loop", 903, 204, 24], ["mute", 961, 204, 24], ["delete", 903, 269, 24], ["copy", 961, 269, 24], ["undo", 903, 334, 24], ["shift", 961, 334, 24],
    ["left", 892, 411, 19], ["right", 973, 411, 19], ["plus", 933, 390, 19], ["minus", 933, 432, 19], ["play", 48, 411, 24], ["rec", 104, 411, 24], ["wheel", 75, 172, 52], ["press", 75, 172, 25]]) r(c, x, y, q);
  for (let i = 0; i < 8; i++) { r("kn" + (i + 1), 229 + i * 85.3, 54, 27); NARROW["kn" + (i + 1)] = [3 + i * 46.2, 0, 39, 39, 1]; }
  for (let i = 0; i < 32; i++) { WIDE["pad" + (i + 1)] = [191 + (i % 8) * 85.3, 106 + (i >> 3) * 64.9, 76, 56]; NARROW["pad" + (i + 1)] = [(i % 8) * 46.2, 45 + (i >> 3) * 37, 43.5, 34]; }
  for (let i = 0; i < 16; i++) { r("step" + (i + 1), 208 + i * 42.65, 411, 19); NARROW["step" + (i + 1)] = [i * 23.1, 196, 21, 40]; }
  const n = (c, x, y) => (NARROW[c] = [134 + x * 80, 246 + y * 54, 75, 48]);
  n("back", 0, 0); n("undo", 1, 0); n("play", 2, 0); n("shift", 0, 1); n("delete", 1, 1);
  NARROW.wheel = [2, 243, 109, 109, 1]; NARROW.press = [31.5, 272.5, 50, 50, 1];
}
const LABEL = { back: "Back", mode: "Sess", capture: "Capt", sample: "Samp", loop: "Loop", mute: "Mute", delete: "Del", copy: "Copy", undo: "Undo", shift: "Shift", left: "\u2039", right: "\u203a", plus: "+", minus: "\u2212", play: "Play", rec: "Rec" };
const SPOKEN = { left: "Left", right: "Right", plus: "Plus", minus: "Minus", wheel: "Wheel, turn", press: "Wheel, press", delete: "Delete", mode: "Session", capture: "Capture", sample: "Sample", rec: "Record" };
const seq = (p, n) => Array.from({ length: n }, (_, i) => p + (i + 1)), el = {}, order = [...seq("kn", 8), "back", "mode", "wheel", "press", ...seq("pad", 32), ...seq("step", 16), "play", "rec", "capture", "sample", "loop", "mute", "delete", "copy", "undo", "shift", "left", "plus", "minus", "right"];
const LATCH = new Set(["shift", "delete", "copy"]);
let demo = false, timer = 0, marks = {}, cur = 0, G = null; const turned = {};
for (const c of order) {
  const b = document.createElement("button"), m = c.match(/^(pad|step|kn)(\d+)$/);
  b.type = "button"; b.id = c === "wheel" || c === "press" ? c : "c-" + c; b.textContent = LABEL[c] || "";
  b.setAttribute("aria-label", m ? (m[1] === "kn" ? "Knob " + m[2] + ", " + M.KN[m[2] - 1].name.toLowerCase() : m[1] === "pad" ? "Pad " + C.spoken(M.padPitch(m[2] - 1)) : "Step " + m[2]) : SPOKEN[c] || LABEL[c]);
  if (m && m[1] !== "kn") b.classList.add("light");
  if (m && m[1] === "kn") b.classList.add("kn");
  if (c === "wheel" || (m && m[1] === "kn")) b.innerHTML = "<i></i>";
  el[c] = b; unit.append(b);
  if (c === "wheel") round(b); else if (b.classList.contains("kn")) knob(b, +m[2] - 1); else holdable(b, c);
}
const flip = (c) => (M.isDown(c) ? M.release(c) : M.press(c)), spin = (c, d, deg) => { turned[c] = (turned[c] || 0) + d * deg; el[c].firstChild.style.transform = "rotate(" + turned[c] + "deg)"; };
let latched = null;
function holdable(b, c) {
  let id = null, t0 = 0;
  b.addEventListener("pointerdown", (e) => {
    if (e.button) return;
    e.preventDefault(); stop();
    if (e.pointerType === "mouse" && LATCH.has(c)) return void flip(c);
    if (latched === c) { latched = null; return M.release(c); }
    if (latched && c.startsWith("step") && e.pointerType === "mouse") { M.release(latched); latched = null; }
    id = e.pointerId; t0 = performance.now(); try { b.setPointerCapture(id); } catch { /* the pointer is gone already */ }
    M.press(c);
  });
  const up = (e) => { if (id !== e.pointerId) return; id = null; if (e.pointerType === "mouse" && c.startsWith("step") && performance.now() - t0 >= 320) { latched = c; return; } M.release(c); };      // one mouse has one finger: a step it held stays held
  for (const t of ["pointerup", "pointercancel", "lostpointercapture"]) b.addEventListener(t, up);
  const mine = (e) => e.key === " " || e.key === "Enter";
  b.addEventListener("keydown", (e) => { if (!mine(e) || e.repeat) return; e.preventDefault(); stop(); if (LATCH.has(c)) return void flip(c); if (latched === c) { latched = null; return void M.release(c); } M.press(c); t0 = performance.now(); });
  b.addEventListener("keyup", (e) => { if (!mine(e) || LATCH.has(c) || !M.isDown(c)) return; if (c.startsWith("step") && performance.now() - t0 >= 320) latched = c; else M.release(c); });
}
const turn = (d) => { if (!d) return; spin("wheel", d, 15); for (let i = 0; i < Math.abs(d); i++) M.wheel(Math.sign(d)); };
const click = (k, d) => { if (!d) return; spin("kn" + (k + 1), d, 14); M.knob(k, d); };
function knob(b, k) {
  let id = null, p0 = 0, n0 = 0, w = 0;
  b.addEventListener("pointerdown", (e) => { if (e.button) return; e.preventDefault(); stop(); id = e.pointerId; p0 = e.clientX - e.clientY; n0 = 0; try { b.setPointerCapture(id); } catch { /* gone */ } M.touch(k, true); });
  b.addEventListener("pointermove", (e) => { if (e.pointerId !== id) return; const n = Math.trunc((e.clientX - e.clientY - p0) / 11); if (n !== n0) { click(k, n - n0); n0 = n; } });
  const up = (e) => { if (e.pointerId !== id) return; id = null; M.touch(k, false); };
  b.addEventListener("pointerup", up); b.addEventListener("pointercancel", up);
  b.addEventListener("keydown", (e) => { const d = { ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1 }[e.key]; if (d) { e.preventDefault(); stop(); M.touch(k, true); click(k, d); M.touch(k, false); } });
  b.addEventListener("wheel", (e) => { e.preventDefault(); e.stopPropagation(); stop(); w -= e.deltaY; const n = Math.trunc(w / 40); if (n) { w -= n * 40; click(k, Math.max(-2, Math.min(2, n))); } }, { passive: false });
}
function round(b) {
  let id = null, a0 = 0, acc = 0, moved = false;
  const ang = (e) => { const r = b.getBoundingClientRect(); return Math.atan2(e.clientY - r.top - r.height / 2, e.clientX - r.left - r.width / 2) * 180 / Math.PI; };
  b.addEventListener("pointerdown", (e) => { if (e.button) return; e.preventDefault(); stop(); id = e.pointerId; try { b.setPointerCapture(id); } catch { /* as above */ } a0 = ang(e); acc = 0; moved = false; });
  b.addEventListener("pointermove", (e) => {
    if (e.pointerId !== id) return;
    let d = ang(e) - a0; a0 += d;
    if (d > 180) d -= 360;
    if (d < -180) d += 360;
    acc += d; const n = Math.trunc(acc / 18);
    if (n) { moved = true; acc -= n * 18; turn(n); }
  });
  const up = (e) => { if (e.pointerId !== id) return; id = null; if (!moved && e.type === "pointerup") { const r = b.getBoundingClientRect(); turn(e.clientX > r.left + r.width / 2 ? 1 : -1); } };
  b.addEventListener("pointerup", up); b.addEventListener("pointercancel", up);
  b.addEventListener("keydown", (e) => { const d = { ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1 }[e.key]; if (d) { e.preventDefault(); stop(); turn(d); } });
}
let wy = 0;
unit.addEventListener("wheel", (e) => { if (M.M.hold < 0) return; e.preventDefault(); stop(); wy -= e.deltaY; const n = Math.trunc(wy / 40); if (n) { wy -= n * 40; turn(Math.max(-2, Math.min(2, n))); } }, { passive: false });
unit.addEventListener("contextmenu", (e) => e.preventDefault());

// ---- SHOW ME: the same controls, pressed by the page. A ring says which hand: L or R
const goBtn = (on) => { const g = $("go"); if (g) { g.textContent = on ? "Stop it" : "Show me"; g.setAttribute("aria-pressed", String(on)); } };
function stop() { if (!demo) return; demo = false; clearTimeout(timer); marks = {}; for (let k = 0; k < 8; k++) M.touch(k, false); for (const c of [...M.down().keys()]) { M.down().get(c).used = true; M.release(c); } goBtn(false); }
function run(list) {
  stop(); M.restart(); latched = null; C.load(); demo = true; goBtn(true); C.play(true); let i = 0;
  const next = () => { if (!demo) return; if (i >= list.length) return void stop(); const [ms, f] = list[i++]; if (f) f(); timer = setTimeout(next, ms); };
  next();
}
const P = (c, h) => () => { marks[c] = h; M.press(c); }, L = (c) => () => { delete marks[c]; M.release(c); };
const T = (k) => () => { marks["kn" + (k + 1)] = "R"; M.touch(k, true); }, U = (k) => () => { delete marks["kn" + (k + 1)]; M.touch(k, false); };
const kn = (k, n, ms = 110) => [[450, T(k)], ...Array.from({ length: Math.abs(n) }, () => [ms, () => click(k, Math.sign(n))]), [650], [150, U(k)]];
const into = (s) => [[2600], [700, P("step" + s, "R")], [260, P("press", "L")], [900, L("press")], [260, P("press", "L")], [1000, L("press")], [500, L("step" + s)]];
const on = (s, ...x) => [[600, P("step" + s, "L")], ...x.flat(), [350, L("step" + s)]];
const pad = (p) => { let i = 31; while (M.padPitch(i) !== p) i--; return [[220, P("pad" + (i + 1), "R")], [650, L("pad" + (i + 1))]]; };
function showGlide() { run([...into(1), ...[1, 5, 9, 13].flatMap((s, i) => on(s, kn(4, 1), i ? [] : kn(5, -2))), [9000]]); }
function showOne() { run([...into(1), ...on(1, pad(67), kn(3, 2, 260)), ...on(5, pad(65), kn(0, -2, 260)), ...on(9, pad(70), kn(3, -5, 170), kn(2, 2)), [8000]]); }
function showSwell() { run([...into(1), ...on(1, kn(7, -8, 70), pad(67), kn(6, -9, 70), kn(7, 18, 50)), ...on(5, kn(7, -8, 70), pad(56), kn(6, -9, 70), kn(7, 18, 50)), [8000]]); }

// ---- the examples, the views, the sizes
EX.forEach((t, i) => { const b = document.createElement("button"); b.type = "button"; b.id = "t-" + i; b.setAttribute("role", "tab"); b.textContent = t.name; b.onclick = () => pick(i); $("tabs").append(b); });
function pick(i) {
  stop(); latched = null; cur = i; M.restart("bend"); C.load(EX[i].set); S.flat = false; B.say("Drag a note's ends up or down. Pull its right end onto the next chord to glide there."); B.pickStep(0, i === 1 || i === 2 ? 67 : 0);
  [...$("tabs").children].forEach((b, k) => b.setAttribute("aria-selected", String(k === i)));
  $("text").innerHTML = EX[i].text; $("go").style.visibility = EX[i].show ? "" : "hidden";
}
$("go").onclick = () => (demo ? stop() : EX[cur].show());
const both = (a, b, on1) => { $(a).setAttribute("aria-pressed", String(on1)); $(b).setAttribute("aria-pressed", String(!on1)); };
$("play").onclick = () => { if (S.play) stop(); C.play(); };
$("flat").onclick = () => { S.flat = !S.flat; };
$("undo").onclick = () => { stop(); const u = C.undo(); B.say(u ? "UNDO " + u + "." : "NOTHING TO UNDO."); };
$("c-on").onclick = () => { S.carry = true; both("c-on", "c-off", true); };
$("c-off").onclick = () => { S.carry = false; both("c-on", "c-off", false); };
for (const v of ["move", "page"]) $("w-" + v).onclick = () => { document.body.dataset.view = v; both("w-move", "w-page", v === "move"); size(); };
function size() {
  const g = innerWidth >= 760 ? WIDE : NARROW, w = unit.clientWidth; if (!w) return;
  if (g !== G) { G = g; unit.classList.toggle("wide", g === WIDE); }
  unit.style.height = w * g.H / g.W + "px";
  for (const c of order) {
    const q = g[c], s = el[c].style;
    s.display = q ? "" : "none"; if (!q) continue;
    s.left = q[0] / g.W * 100 + "%"; s.top = q[1] / g.H * 100 + "%"; s.width = q[2] / g.W * 100 + "%"; s.height = q[3] / g.H * 100 + "%";
    el[c].classList.toggle("rd", !!q[4]);
  }
  const dpr = devicePixelRatio || 1, room = g === WIDE ? Math.min(520, innerWidth * 0.5) : 264, k = Math.max(1, Math.floor(room * dpr / 128)), cv = $("scr");      // whole device dots to a dot
  cv.width = 128 * k; cv.height = 64 * k; cv.style.width = 128 * k / dpr + "px"; cv.style.height = 64 * k / dpr + "px"; cv._k = k;
}
addEventListener("resize", size); size();
const now = {}, put = (c, p, v) => { if (now[c + p] !== v) { now[c + p] = v; el[c].style[p] = v; } };
function paint() {
  const Q = M.lights(), p = M.screen(), cv = $("scr"), k = cv._k, g = cv.getContext("2d");
  g.fillStyle = "#060608"; g.fillRect(0, 0, cv.width, cv.height); g.fillStyle = "#eef0e8";
  for (let y = 0; y < 64; y++) for (let x = 0; x < 128; x++) if (p[y * 128 + x]) { let e = x; while (e < 128 && p[y * 128 + e]) e++; g.fillRect(x * k, y * k, (e - x) * k, k); x = e; }
  Q.pads.forEach((c, i) => put("pad" + (i + 1), "background", hex(c))); Q.steps.forEach((c, i) => put("step" + (i + 1), "background", hex(c))); Q.knobs.forEach((c, i) => put("kn" + (i + 1), "borderColor", hex(c)));
  for (const c of order) { if (c in LABEL) el[c].classList.toggle("dn", M.isDown(c) || (c === "play" && S.play)); el[c].classList.toggle("ring", !!marks[c]); if (marks[c]) el[c].dataset.h = marks[c]; }
  $("play").textContent = S.play ? "Stop" : "Play"; $("play").setAttribute("aria-pressed", String(S.play)); $("flat").setAttribute("aria-pressed", String(S.flat));
  B.draw();
}
let linked = "";
function link() { const m = M.M, k = m.hold < 0 ? "" : m.hold + ":" + m.sel; if (k !== linked && k) B.pickStep(m.hold, m.page === "bend" ? m.sel : 0); linked = k; }      // the step held on the Move is the one chosen in the roll
const frame = () => { link(); paint(); requestAnimationFrame(frame); };
M.onSay((t) => { $("says").textContent = "Says: \u201c" + t + "\u201d"; });
window.MockPage = { stop, pick, paint, click, turn, on: () => demo, show: () => EX[cur].show() };
pick(0); frame();
})();
