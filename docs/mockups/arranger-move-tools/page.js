// SPDX-License-Identifier: MPL-2.0
// The page round the small Move (move.js): its controls laid out for a phone or as on the unit, and SHOW ME
(() => {
const M = window.Move, $ = (i) => document.getElementById(i), unit = $("unit"), hex = (c) => "rgb(" + c.join(",") + ")";
const TOOLS = [
  { name: "Move", text: "<p><b>Hold a clip and turn the wheel.</b> The clip moves in the arranger view, and the view follows it.</p>", show: () => showMove(), start: 0 },
  { name: "Edit", text: "<p><b>Copy, cut, paste and undo as today.</b> A strip says what happened, and the clips show it.</p>", show: () => showEdit(), start: 0 },
  { name: "Bars", text: "<p><b>Hold a step and turn the wheel.</b> Right adds empty bars there, left cuts bars.</p>", show: () => showBars(), start: 0 },
  { name: "Paste", text: "<p><b>Copy a clip, then hold Copy and press a step.</b> Everything after it moves later.</p>", show: () => showPaste(), start: 256 },
  { name: "Render", text: "<p><b>Shift + press the wheel, then RENDER.</b> The loop plays once and becomes audio.</p>", show: () => showRender(), start: 256 }];
// where each control is: on the unit without its knobs (1008 x 470, Move Designer's geometry) and on a phone held upright (369 x 340)
const WIDE = { W: 1008, H: 394 }, NARROW = { W: 369, H: 340 };
{
  const r = (g, c, x, y, q) => (g[c] = [x - q, y - q, 2 * q, 2 * q, 1]);
  for (const [c, x, y, q] of [["back", 45, 269, 24], ["mode", 104, 269, 24], ["capture", 903, 139, 24], ["sample", 961, 139, 24], ["loop", 903, 204, 24], ["mute", 961, 204, 24], ["delete", 903, 269, 24], ["copy", 961, 269, 24], ["undo", 903, 334, 24], ["shift", 961, 334, 24],
    ["left", 892, 411, 19], ["right", 973, 411, 19], ["plus", 933, 390, 19], ["minus", 933, 432, 19], ["play", 48, 411, 24], ["rec", 104, 411, 24], ["wheel", 75, 172, 52], ["press", 75, 172, 25]]) r(WIDE, c, x, y, q);
  for (let i = 0; i < 32; i++) { WIDE["pad" + (i + 1)] = [191 + (i % 8) * 85.3, 114 + (i >> 3) * 64.9, 76, 56]; NARROW["pad" + (i + 1)] = [29 + (i % 8) * 42.5, (i >> 3) * 41, 40, 38]; }
  for (let i = 0; i < 16; i++) { r(WIDE, "step" + (i + 1), 208 + i * 42.65, 411, 19); NARROW["step" + (i + 1)] = [29 + i * 21.25, 165, 19.5, 40]; }
  for (let i = 0; i < 4; i++) { WIDE["trk" + (i + 1)] = [148, 117 + i * 64.9, 28, 50]; NARROW["trk" + (i + 1)] = [0, i * 41, 25, 38]; }
  const n = (c, x, y, w = 74) => (NARROW[c] = [138 + x * 78.5, 211 + y * 44, w, 41]);
  for (const c in WIDE) if (Array.isArray(WIDE[c])) WIDE[c][1] -= 76;
  n("back", 0, 0); n("undo", 1, 0); n("play", 2, 0); n("shift", 0, 1); n("copy", 1, 1); n("delete", 2, 1); n("loop", 0, 2); n("plus", 1, 2, 36); n("minus", 1.49, 2, 36); n("left", 2, 2, 36); n("right", 2.49, 2, 36);
  NARROW.wheel = [0, 209, 130, 130, 1]; NARROW.press = [36, 245, 58, 58, 1];
}
const LABEL = { back: "Back", mode: "Sess", capture: "Capt", sample: "Samp", loop: "Loop", mute: "Mute", delete: "Del", copy: "Copy", undo: "Undo", shift: "Shift", left: "\u2039", right: "\u203a", plus: "+", minus: "\u2212", play: "Play", rec: "Rec" };
const SPOKEN = { left: "Left", right: "Right", plus: "Plus", minus: "Minus", wheel: "Wheel, turn", press: "Wheel, press", delete: "Delete", mode: "Session", capture: "Capture", sample: "Sample", rec: "Record" };
const KIND = { pad: "Pad ", step: "Step ", trk: "Track button " }, seq = (p, n) => Array.from({ length: n }, (_, i) => p + (i + 1));
const el = {}, order = ["back", "mode", "wheel", "press", ...seq("trk", 4), ...seq("pad", 32), ...seq("step", 16), "play", "rec", "capture", "sample", "loop", "mute", "delete", "copy", "undo", "shift", "left", "plus", "minus", "right"];
const LATCH = new Set(["shift", "copy", "delete"]);
let turned = 0, demo = false, timer = 0, marks = {}, cur = 0, G = null;
for (const c of order) {
  const b = document.createElement("button"), m = c.match(/^(pad|step|trk)(\d+)$/);
  b.type = "button"; b.id = c === "wheel" || c === "press" ? c : "c-" + c; b.textContent = LABEL[c] || "";
  b.setAttribute("aria-label", m ? KIND[m[1]] + m[2] : SPOKEN[c] || LABEL[c]);
  if (m) b.classList.add("light");
  if (c === "wheel") b.innerHTML = "<i></i>";
  el[c] = b; unit.append(b);
  if (c === "wheel") turnable(b); else holdable(b, c);
}
const flip = (c) => (M.isDown(c) ? M.release(c) : M.press(c));
function holdable(b, c) {
  let id = null;
  b.addEventListener("pointerdown", (e) => {
    if (e.button) return;
    e.preventDefault(); stop();
    if (e.pointerType === "mouse" && LATCH.has(c)) return void flip(c);
    id = e.pointerId; try { b.setPointerCapture(id); } catch { /* the pointer is gone already */ }
    M.press(c);
  });
  const up = (e) => { if (id === e.pointerId) { id = null; M.release(c); } };
  for (const t of ["pointerup", "pointercancel", "lostpointercapture"]) b.addEventListener(t, up);
  const mine = (e) => e.key === " " || e.key === "Enter";
  b.addEventListener("keydown", (e) => { if (mine(e) && !e.repeat) { e.preventDefault(); stop(); LATCH.has(c) ? flip(c) : M.press(c); } });
  b.addEventListener("keyup", (e) => { if (mine(e) && !LATCH.has(c)) M.release(c); });
}
function turn(d) {
  if (!d) return;
  turned += d; el.wheel.firstChild.style.transform = "rotate(" + turned * 15 + "deg)";
  for (let i = 0; i < Math.abs(d); i++) M.wheel(Math.sign(d));
}
function turnable(b) {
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
  const up = (e) => {
    if (e.pointerId !== id) return;
    id = null;
    if (!moved && e.type === "pointerup") { const r = b.getBoundingClientRect(); turn(e.clientX > r.left + r.width / 2 ? 1 : -1); }      // a tap on its right or left half: a click that way
  };
  b.addEventListener("pointerup", up); b.addEventListener("pointercancel", up);
  b.addEventListener("keydown", (e) => { const d = { ArrowRight: 1, ArrowUp: 1, ArrowLeft: -1, ArrowDown: -1 }[e.key]; if (d) { e.preventDefault(); stop(); turn(d); } });
}
let wy = 0;
unit.addEventListener("wheel", (e) => {
  e.preventDefault(); stop();
  wy += Math.abs(e.deltaY) >= Math.abs(e.deltaX) ? -e.deltaY : e.deltaX;
  const n = Math.trunc(wy / 40);
  if (n) { wy -= n * 40; turn(Math.max(-2, Math.min(2, n))); }
}, { passive: false });
unit.addEventListener("contextmenu", (e) => e.preventDefault());

// ---- SHOW ME: the same controls, pressed by the page. A ring says which hand: L or R
const goBtn = (on) => { const g = $("go"); if (g) { g.textContent = on ? "Stop" : "Show me"; g.setAttribute("aria-pressed", String(on)); } };
function stop() {
  if (!demo) return;
  demo = false; clearTimeout(timer); marks = {};
  M.S.bars = M.S.ins = M.S.mv = null;                                   // what was half done is called off
  for (const c of [...M.down.keys()]) { M.down.get(c).used = true; M.release(c); }
  goBtn(false);
}
function run(list) {
  stop(); fresh(); demo = true; goBtn(true);
  let i = 0;
  const next = () => { if (!demo) return; if (i >= list.length) return void stop(); const [ms, f] = list[i++]; if (f) f(); timer = setTimeout(next, ms); };
  next();
}
const P = (c, h) => () => { marks[c] = h; M.press(c); }, U = (c) => () => { delete marks[c]; M.release(c); }, W = (d) => () => { marks.wheel = "L"; turn(d); }, WO = () => { delete marks.wheel; };
const tap = [[260, P("press", "L")], [500, U("press")]], times = (n, x) => Array.from({ length: n }, () => x);
const letStep = (c) => () => { U(c)(); WO(); };
function showMove() { run([[900], [1300, P("pad11", "R")], ...times(4, [420, W(1)]), [900], ...times(32, [130, W(1)]), [1800], [1900, () => { U("pad11")(); WO(); }]]); }
const at = (a, b, ms) => [[350, P(a, "R")], [200, P(b, "L")], [ms, () => { U(b)(); U(a)(); }]];
function showEdit() { run([[900], ...at("copy", "pad21", 1900), ...at("copy", "pad17", 2100), [200, P("undo", "R")], [2100, U("undo")], ...at("delete", "pad11", 2100), [200, P("undo", "R")], [2300, U("undo")]]); }
function showBars() { run([[900], [900, P("step9", "R")], ...times(4, [380, W(1)]), [1100], [1900, letStep("step9")], [900, P("step9", "R")], ...times(4, [380, W(-1)]), [1300], [1700, letStep("step9")]]); }
function showPaste() { run([[900], [500, P("shift", "R")], ...tap, [700, U("shift")], [900, W(1)], [200, WO], ...tap, [900], [500, P("copy", "R")], ...tap, [900], [1700, P("step9", "L")], [2200, U("step9")], [1500, U("copy")]]); }
function showRender() { run([[900], [500, P("shift", "R")], ...tap, [600, U("shift")], ...times(5, [330, W(1)]), [700, WO], ...tap, [1300], [900, W(1)], [900, W(-1)], [200, WO], ...tap, [10200]]); }

// ---- the tabs, the sizes, the picture
TOOLS.forEach((t, i) => { const b = document.createElement("button"); b.type = "button"; b.setAttribute("role", "tab"); b.textContent = t.name; b.onclick = () => pick(i); $("tabs").append(b); });
function pick(i) {
  stop(); cur = i;
  [...$("tabs").children].forEach((b, k) => b.setAttribute("aria-selected", String(k === i)));
  $("text").innerHTML = TOOLS[i].text;
  fresh();
}
function fresh() {
  M.reset(); M.S.at = TOOLS[cur].start;
  if (TOOLS[cur].start) M.S.play = TOOLS[cur].start;
  if (TOOLS[cur].name === "Render") M.S.loop = { a: 256, n: 64, on: true };
}
$("go").onclick = () => (demo ? stop() : TOOLS[cur].show());
$("over").onclick = () => { stop(); fresh(); };
function size() {
  const g = innerWidth >= 760 ? WIDE : NARROW, w = unit.clientWidth;
  if (g !== G) { G = g; unit.classList.toggle("wide", g === WIDE); }
  unit.style.height = w * g.H / g.W + "px";
  for (const c of order) {
    const q = g[c], s = el[c].style;
    s.display = q ? "" : "none"; if (!q) continue;
    s.left = q[0] / g.W * 100 + "%"; s.top = q[1] / g.H * 100 + "%"; s.width = q[2] / g.W * 100 + "%"; s.height = q[3] / g.H * 100 + "%";
    el[c].classList.toggle("rd", !!q[4]);
  }
  const dpr = devicePixelRatio || 1, room = g === WIDE ? Math.min(520, innerWidth * 0.5) : w, k = Math.max(1, Math.floor(room * dpr / 128)), cv = $("scr");      // whole device dots to a dot
  cv.width = 128 * k; cv.height = 64 * k; cv.style.width = 128 * k / dpr + "px"; cv.style.height = 64 * k / dpr + "px"; cv._k = k;
}
addEventListener("resize", size); size();
const now = {}, put = (c, v) => { if (now[c] !== v) { now[c] = v; el[c].style.background = v; } };
function frame() {
  M.tick();
  const L = M.lights(), p = M.screen(), cv = $("scr"), k = cv._k, g = cv.getContext("2d");
  g.fillStyle = "#060608"; g.fillRect(0, 0, cv.width, cv.height); g.fillStyle = "#eef0e8";
  for (let y = 0; y < 64; y++) for (let x = 0; x < 128; x++) if (p[y * 128 + x]) { let e = x; while (e < 128 && p[y * 128 + e]) e++; g.fillRect(x * k, y * k, (e - x) * k, k); x = e; }
  L.pads.forEach((c, i) => put("pad" + (i + 1), hex(c))); L.steps.forEach((c, i) => put("step" + (i + 1), hex(c))); L.trk.forEach((c, i) => put("trk" + (i + 1), hex(c)));
  for (const c of order) {
    if (c in LABEL) el[c].classList.toggle("dn", M.isDown(c) || (c === "play" && M.S.run));
    el[c].classList.toggle("ring", !!marks[c]); if (marks[c]) el[c].dataset.h = marks[c];
  }
  requestAnimationFrame(frame);
}
M.onSay((t) => { $("says").textContent = "Says: \u201c" + t + "\u201d"; });
pick(0); frame();
window.MockPage = { pick, stop, show: () => TOOLS[cur].show(), on: () => demo, turn };
})();
