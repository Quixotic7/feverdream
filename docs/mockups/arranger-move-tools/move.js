// SPDX-License-Identifier: MPL-2.0
// A small Move with the arranger open, to try four changes by hand. The song, the lights and the screens follow the
// arranger as it is built (docs/mockups/arranger-move, core/ctl_arr*.c); what is new is marked NEW. No sound.
(() => {
const BAR = 16, HOLD = 300, DOUBLE = 300, END = 999 * BAR;
const TRK = [[255, 110, 20], [255, 170, 0], [255, 230, 30], [150, 235, 40], [30, 220, 190], [60, 170, 255], [130, 130, 255], [180, 90, 255], [122, 165, 216], [178, 156, 245], [234, 230, 212]];
const WHITE = [255, 255, 255], LGREY = [150, 150, 150], GREY = [84, 84, 84], DGREY = [42, 42, 42], OFF = [20, 21, 24], GREEN = [0, 224, 80], DGREEN = [0, 74, 28], RED = [255, 32, 32], DRED = [120, 18, 18], BLUE = [40, 90, 255], AMBER = [255, 170, 0];
const NAMES = ["KIT", "BASS", "KEYS", "LEAD", "PERC", "VOX", "PAD", "BELL", "RETURN A", "RETURN B", "MASTER"];
const KIND = ["KIT", "SYNTH", "SAMPLER", "SYNTH", "KIT", "AUDIO", "SYNTH", "AUDIO", "AUDIO", "AUDIO", "AUDIO"];
const SONG = [
  [[1, 4, "BEAT A"], [5, 8, "BEAT B"], [13, 4, "BEAT A"], [17, 8, "BEAT B"], [25, 6, "BEAT C"], [33, 8, "BEAT B"], [41, 4, "BEAT A"]],
  [[5, 8, "SUB 1"], [17, 8, "SUB 2"], [25, 4, "SUB 1"], [33, 8, "SUB 2"]],
  [[9, 6, "CHORDS"], [17, 4, "STABS"], [21, 4, "STABS"], [33, 8, "CHORDS"]],
  [[3, 2, "RISE"], [11, 2, "RISE"], [17, 8, "HOOK"], [37, 4, "HOOK"]],
  [[9, 8, "SHAKER"], [17, 8, "SHAKER"], [33, 8, "SHAKER"]],
  [[5, 4, "VOX 1"], [25, 8, "VOX 2"], [37, 8, "VOX 1"]],
  [[1, 12, "AIR"], [25, 8, "AIR"], [41, 4, "AIR"]],
  [[13, 4, "BELLS"], [33, 4, "BELLS"]],
  [[9, 8, "WASH"], [25, 8, "WASH"]], [], [[13, 4, "SWEEP"], [29, 4, "SWEEP"]]];
let uid = 0;
const S = {}, down = new Map();
function reset() {
  Object.assign(S, { rows: SONG.map((r) => r.map(([b, n, name]) => ({ a: (b - 1) * BAR, n: n * BAR, name, id: ++uid }))), loop: { a: 16 * BAR, n: 8 * BAR, on: true }, play: 4 * BAR, run: false,
    sel: new Set(), at: 0, step: BAR, bank: 0, trk: 1, clip: null, all: true, bars: null, ins: null, mv: null, list: null, render: null, rec: null, msg: null, fx: null, glide: null, fol: true, tag: null, undo: [], redo: [], secs: false, pages: false });
  down.clear(); say("Arranger, tracks 1 to 4, bars 1 to 16");
}

// ------------------------------------------------------------------ the song, and what the tools do to it
const clone = (rows) => rows.map((r) => r.map((i) => ({ ...i })));
const key = (r, i) => r + ":" + i.a;
const split = (row, at) => { const i = row.find((q) => q.a < at && q.a + q.n > at); if (i) { row.push({ ...i, a: at, n: i.a + i.n - at }); i.n = at - i.a; } row.sort((x, y) => x.a - y.a); };
const lay = (row, it) => { split(row, it.a); split(row, it.a + it.n); for (let k = row.length - 1; k >= 0; k--) if (row[k].a >= it.a && row[k].a < it.a + it.n) row.splice(k, 1); row.push(it); row.sort((x, y) => x.a - y.a); };
const later = (row, at, by) => { split(row, at); for (const i of row) if (i.a >= at) i.a += by; };
const addBars = (rows, at, n) => rows.forEach((r) => later(r, at, n));
function cutBars(rows, at, n) {
  for (const r of rows) {
    split(r, at); split(r, at + n);
    for (let k = r.length - 1; k >= 0; k--) if (r[k].a >= at && r[k].a < at + n) r.splice(k, 1);
    for (const i of r) if (i.a >= at + n) i.a -= n;
    for (let k = r.length - 2; k >= 0; k--) if (r[k].id === r[k + 1].id && r[k].a + r[k].n === r[k + 1].a) { r[k].n += r[k + 1].n; r.splice(k + 1, 1); }     // one across the whole cut is one again, shorter
  }
}
const whole = (n) => Math.ceil(n / BAR) * BAR;
function pasteShift(rows, clip, at, all) {
  const n = whole(clip.span), mine = new Set(clip.items.map((i) => i.row));
  rows.forEach((r, k) => { if (all || mine.has(k)) later(r, at, n); });
  for (const i of clip.items) lay(rows[i.row], { a: at + i.off, n: i.n, name: i.name, id: ++uid });
}
const loopAdd = (l, at, n) => ({ ...l, a: l.a >= at ? l.a + n : l.a, n: l.a < at && l.a + l.n > at ? l.n + n : l.n });
const loopCut = (l, at, n) => { const e = l.a + l.n, f = (x) => (x <= at ? x : x >= at + n ? x - n : at), a = f(l.a), b = f(e); return b > a ? { ...l, a, n: b - a } : { ...l, on: false }; };
const keep = (what, on, shift = null) => { S.undo.push({ rows: clone(S.rows), loop: { ...S.loop }, play: S.play, what, on, shift }); if (S.undo.length > 60) S.undo.shift(); S.redo.length = 0; S.fx = S.msg = null; };

// ------------------------------------------------------------------ words
const bar = (t) => Math.floor(t / BAR) + 1;
const place = (t) => { const b = bar(t), q = Math.floor((t % BAR) / 4) + 1; return t % BAR ? "bar " + b + ", beat " + q : "bar " + b; };
const range = (a, n) => (n <= BAR ? "bar " + bar(a) : "bars " + bar(a) + " to " + bar(a + n - 1));
const nbars = (n) => n / BAR + (n === BAR ? " bar" : " bars");
const cap = (s) => s[0].toUpperCase() + s.slice(1), low = (s) => cap(s.toLowerCase());
let said = "", onSay = () => {};
function say(t) { said = t; onSay(t); }
// NEW: no message covers the arranger. What was done stands in a filled strip over the clips (what at the left, which or where at the right), and the timeline
// itself shows it: what came or was taken along blinks, what is gone stays in dots, what goes later or earlier slides there, a dashed line where bars went in or out
const SHOW = 1500, SLIDE = 250;
const note = (a, b = "") => { S.msg = { a, b, until: performance.now() + SHOW }; };
function did(a, b, o = {}) {
  const t = performance.now(), fx = (S.fx = { t0: t, until: t + SHOW, flash: new Set((o.flash || []).map((q) => q.row + ":" + q.a)), gone: o.gone || [], shift: o.shift || null, marks: o.marks || [] });
  note(a, b);
  const list = o.marks && o.marks.length ? o.marks.map((a) => ({ a, n: 1 })) : [...(o.flash || []), ...((o.flash || []).length ? [] : fx.gone)], w = 16 * S.step;
  const inT = (q) => q.a < S.at + w && q.a + q.n > S.at, inR = (q) => q.row === undefined || (q.row >= S.bank && q.row < S.bank + 4);
  if (!list.length || list.some((q) => inT(q) && inR(q))) return;
  const q = list.find(inT) || list[0];                              // none of it on the screen: the view goes there, sliding
  if (!inR(q)) S.bank = q.row & ~3;
  if (!inT(q)) { S.glide = { from: S.at, t0: t }; S.at = Math.max(0, Math.floor(q.a / (2 * S.step) - 1) * 2 * S.step); fx.t0 = t + SLIDE; fx.until = S.msg.until = t + SLIDE + SHOW; }
  S.fol = S.play >= S.at && S.play < S.at + w;
}
const spot = (t) => "BAR " + bar(t) + (t % BAR ? "." + (Math.floor((t % BAR) / 4) + 1) : ""), trkName = (row) => (row < 8 ? row + 1 + " " : "") + NAMES[row];

// ------------------------------------------------------------------ the hands
const stepAt = (i) => S.at + i * S.step, padAt = (c) => S.at + c * 2 * S.step, barOf = (t) => Math.floor(t / BAR) * BAR;
const isDown = (c) => down.has(c), any = (p) => [...down.keys()].filter((c) => c.startsWith(p));
const padItem = (p) => { const row = S.bank + (p >> 3), a = padAt(p & 7), b = a + 2 * S.step, r = S.rows[row] || []; const h = r.find((i) => i.a >= a && i.a < b) || r.find((i) => i.a < a && i.a + i.n > a); return { row, a, it: h || null }; };
function copyItems(list, cut) {
  const a0 = Math.min(...list.map((q) => q.it.a)), e = Math.max(...list.map((q) => q.it.a + q.it.n));
  S.clip = { a: a0, span: e - a0, items: list.map(({ row, it }) => ({ row, off: it.a - a0, n: it.n, name: it.name })) };
  const nm = list.length > 1 ? list.length + " CLIPS" : list[0].it.name;
  if (cut) { keep("CUT", nm); for (const { row, it } of list) S.rows[row] = S.rows[row].filter((q) => q !== it); S.sel.clear(); }
  const what = list.map(({ row, it }) => ({ row, a: it.a, n: it.n })); did(cut ? "CUT" : "COPIED", nm, cut ? { gone: what } : { flash: what }); say((list.length > 1 ? list.length + " clips" : low(nm)) + (cut ? " cut" : " copied"));
}
const chosen = () => S.rows.flatMap((r, row) => r.filter((it) => S.sel.has(key(row, it))).map((it) => ({ row, it })));

let lastStep = -1, lastT = 0;
const there = () => { if (S.mv && !S.rows[S.mv.row].includes(S.mv.it)) S.mv = null; };      // (what was held is gone from under the finger: nothing is held)
function press(c) {
  if (down.has(c)) return;
  there();
  const t = performance.now(), b = { t, used: false, held: false };
  down.set(c, b);
  if (S.rec && c !== "back" && c !== "play" && c !== "rec") { b.used = true; return; }
  if (c.startsWith("step")) stepDown(+c.slice(4) - 1, b);
  else if (c.startsWith("pad")) padDown(+c.slice(3) - 1, b);
  else if (c.startsWith("trk")) { S.trk = S.bank + +c.slice(3) - 1; if (S.trk > 10) S.trk = 10; say("Track " + (S.trk + 1) + ", " + low(NAMES[S.trk])); }
  else if (c === "press") wheelPress();
  else if (c === "back") back();
  else if (c === "undo") undo();
  else if (c === "play") { if (S.rec) endRender(false); else { S.run = !S.run; say(S.run ? "Playing, " + place(S.play) : "Stopped"); } }
  else if (S.mv && (c === "plus" || c === "minus")) moveBy(0, c === "plus" ? -1 : 1);
  else if (S.mv && (c === "left" || c === "right")) moveBy(c === "left" ? -1 : 1, 0);
  else if (c === "plus" || c === "minus") { S.bank = Math.max(0, Math.min(8, S.bank + (c === "plus" ? -4 : 4))); say(["Tracks 1 to 4", "Tracks 5 to 8", "The returns and the master"][S.bank / 4]); }
  else if (c === "left" || c === "right") { view(S.at + (c === "left" ? -16 : 16) * S.step); }
  else if (["mute", "sample", "capture", "mode", "rec"].includes(c)) { note("NOT IN THIS MOCKUP"); say("Not in this mockup"); }
}
function release(c) {
  const b = down.get(c); if (!b) return;
  there();
  down.delete(c);
  if (c.startsWith("step")) stepUp(+c.slice(4) - 1, b);
  else if (c.startsWith("pad")) padUp(c);
  else if (c === "loop") { if (!b.used && !b.held) { if (S.loop.n) { S.loop.on = !S.loop.on; say(S.loop.on ? "Loop, " + range(S.loop.a, S.loop.n) : "Loop off"); } } S.pages = false; }
}
function stepDown(i, b) {
  if (S.list || S.render) { b.used = true; return; }
  if (S.pages) { down.get("loop").used = b.used = true; view(i * 16 * S.step); return; }
  if (S.mv) { b.used = true; cutHeld(stepAt(i)); return; }            // (a step inside a held clip cuts it there, as today)
  if (isDown("copy")) {                                             // NEW: Copy held + a step: paste here and push the rest later
    down.get("copy").used = true;
    if (!S.clip) { b.used = true; note("NOTHING COPIED"); say("Nothing copied yet. Hold Copy and press a clip"); return; }
    S.ins = { at: Math.max(0, stepAt(i)), c: "step" + (i + 1), show: false };
    return;
  }
  const o = any("step").filter((c) => c !== "step" + (i + 1)).map((c) => +c.slice(4) - 1);
  if (o.length && !(S.bars && S.bars.n)) {                           // two steps: the loop over them
    const lo = Math.min(i, o[0]), hi = Math.max(i, o[0]);
    S.bars = null; b.used = true; down.get("step" + (o[0] + 1)).used = true;
    S.loop = { a: stepAt(lo), n: stepAt(hi + 1) - stepAt(lo), on: true }; say("Loop, " + range(S.loop.a, S.loop.n));
    return;
  }
  if (o.length) { b.used = true; return; }
  const t = performance.now();
  if (lastStep === i && t - lastT < DOUBLE) { b.used = true; lastStep = -1; S.play = stepAt(i); S.run = true; say("Playing, " + place(S.play)); }
}
function stepUp(i, b) {
  if (S.ins && S.ins.c === "step" + (i + 1)) {
    const { at, show } = S.ins, was = S.clip, shift = { at, by: whole(was.span), rows: S.all ? null : new Set(was.items.map((q) => q.row)) }; S.ins = null;
    keep("PASTE", spot(at), shift); pasteShift(S.rows, was, at, S.all); if (S.all) S.loop = loopAdd(S.loop, at, whole(was.span));
    S.sel = new Set(was.items.map((q) => q.row + ":" + (at + q.off)));
    did("PASTED", spot(at), { flash: was.items.map((q) => ({ row: q.row, a: at + q.off, n: q.n })), shift: show ? null : shift });
    const what = was.items.length > 1 ? was.items.length + " items" : low(was.items[0].name);
    say("Pasted " + what + " at " + place(at) + ". " + (S.all ? "Every track" : was.items.length > 1 ? "Those tracks" : "That track") + " from there on is " + nbars(whole(was.span)) + " later");
    return;
  }
  if (S.bars && S.bars.c === "step" + (i + 1)) {
    const { at, n } = S.bars; S.bars = null;
    if (n) {
      const m = Math.abs(n) * BAR, shift = { at, by: n * BAR, rows: null }; keep(n > 0 ? "ADD BARS" : "CUT BARS", spot(at), shift);
      if (n > 0) { addBars(S.rows, at, m); S.loop = loopAdd(S.loop, at, m); } else { cutBars(S.rows, at, m); S.loop = loopCut(S.loop, at, m); if (S.play > at) S.play = Math.max(at, S.play - m); }
      S.sel.clear(); did((n > 0 ? "ADDED " : "CUT ") + nbars(m).toUpperCase(), spot(at), n > 0 ? { marks: [at, at + m] } : { marks: [at], shift }); say((n > 0 ? "Added " : "Cut ") + nbars(m) + " at " + place(at));
    }
    return;
  }
  if (!b.used && !b.held) { S.play = Math.max(0, stepAt(i)); lastStep = i; lastT = performance.now(); say(cap(place(S.play))); }
}
function padDown(p, b) {
  if (S.list || S.render) { b.used = true; return; }
  const { row, a, it } = padItem(p);
  if (row > 10) return;
  if (S.mv) { b.used = true; edge(row, a); return; }               // (a second pad: the clip's end there; one before it: its start, as today)
  if (isDown("delete")) { down.get("delete").used = true; if (it) copyItems([{ row, it }], true); return; }
  if (isDown("copy")) {
    down.get("copy").used = true;
    if (it) copyItems([{ row, it }], false);
    else if (S.clip) {
      const top = Math.min(...S.clip.items.map((q) => q.row)), put = []; keep("PASTE", spot(a));
      for (const q of S.clip.items) { const r = row + q.row - top; if (r < 11) { lay(S.rows[r], { a: a + q.off, n: q.n, name: q.name, id: ++uid }); put.push({ row: r, a: a + q.off, n: q.n }); } }
      did("PASTED", spot(a), { flash: put }); say("Pasted, " + place(a));
    }
    return;
  }
  if (!it) { if (S.sel.size) say("Nothing chosen"); S.sel.clear(); return; }
  S.sel = new Set([key(row, it)]); S.trk = row; S.tag = { t: it.name, until: performance.now() + 1000 };
  S.mv = { c: "pad" + (p + 1), row, it, d: 0, dr: 0, dl: 0, len: 0, edge: 0, show: false, at: S.at, bank: S.bank };
  say(low(it.name) + ", " + range(it.a, it.n));
}
// a held clip as it would be: d moved, dr rows, dl its start moved alone, len its length (0: its own)
const ma = (m) => m.it.a + m.d + m.dl, mn = (m) => m.len || m.it.n, changed = (m) => !!(m.d || m.dr || m.dl || (m.len && m.len !== m.it.n));
function letGo(m) {
  keep(m.d || m.dr ? "MOVE" : m.dl ? "START" : "LENGTH", m.it.name); const row = m.row + m.dr, q = { ...m.it, a: ma(m), n: mn(m) };
  S.rows[m.row] = S.rows[m.row].filter((x) => x.a !== m.it.a); lay(S.rows[row], q); S.sel = new Set([key(row, q)]); S.trk = row; S.fol = S.play >= S.at && S.play < S.at + 16 * S.step;
  return { row, q: S.rows[row].find((x) => x.a === q.a) };
}
function padUp(c) {
  const m = S.mv; if (!m || m.c !== c) return;
  S.mv = null;
  if (!m.show || !changed(m)) return;
  const { row, q } = letGo(m); m.edge ? sayEdge({ ...m, it: q, d: 0, dl: 0, len: 0 }) : sayMove(q, m.dr ? row : -1);
}
const sayEdge = (m) => say(low(m.it.name) + (m.edge === 1 ? ", " + (mn(m) % BAR ? mn(m) / 4 + " beats" : nbars(mn(m))) : " starts at " + place(ma(m))));
function edge(row, a) {
  const m = S.mv, at = ma(m), e = at + mn(m); if (row !== m.row + m.dr) return;
  if (a >= at) { m.len = a + 2 * S.step - at; m.edge = 1; } else { m.dl += a - at; m.len = e - a; m.edge = 2; }
  if (m.show) sayEdge(m);                                           // (before the hold is over nothing shows, and alone it changes nothing)
}
function cutHeld(p) {
  let m = S.mv; if (!m.show) m.dl = m.len = m.edge = 0;               // (an end set before the hold is over is not there yet)
  if (p <= ma(m) || p >= ma(m) + mn(m)) { say("A cut falls inside the clip"); return; }
  if (m.show && changed(m)) { const { row, q } = letGo(m); m = S.mv = { ...m, row, it: q, d: 0, dr: 0, dl: 0, len: 0, edge: 0, at: S.at, bank: S.bank }; }
  const row = m.row, r = S.rows[row], a = m.it.a; keep("SPLIT", spot(p)); split(r, p); m.it = r.find((i) => i.a === a); m.d = m.dr = m.dl = m.len = m.edge = 0; const q = r.find((i) => i.a === p);
  did("SPLIT", spot(p), { flash: [{ row, a: p, n: q.n }] }); say("Split at " + place(p));
}
const sayMove = (q, row) => say(low(q.name) + (row < 0 ? "" : row < 8 ? ", track " + (row + 1) : ", " + low(NAMES[row])) + ", " + place(q.a));
// NEW: the view goes with the clip, on the screen and the pads: it stands while the clip has two steps of room on the side it moves to, then goes along a step a click
function follow(d) {
  const m = S.mv, w = 16 * S.step, room = 2 * S.step, a = ma(m), e = a + Math.min(mn(m), w - 3 * room), by = Math.abs(d) * S.step;
  if (d > 0 && e + room > S.at + w) S.at += Math.min(by, Math.ceil((e + room - S.at - w) / S.step) * S.step);
  if (d < 0 && a - room < S.at) S.at = Math.max(0, S.at - Math.min(by, Math.ceil((S.at - a + room) / S.step) * S.step));
  if (a < S.at || a >= S.at + w) S.at = Math.max(0, Math.floor((a - room) / S.step) * S.step);
  S.bank = (m.row + m.dr) & ~3;
}
function moveBy(d, dr) {
  const m = S.mv, r2 = m.row + m.dr + dr;
  if (dr && (r2 < 0 || r2 > 10 || (r2 > 7) !== (m.row > 7))) { say("No row " + (dr < 0 ? "above" : "below") + " there for it"); return; }
  m.dr += dr; m.d = Math.max(0, ma(m) + d * S.step) - m.it.a - m.dl; m.show = true; m.edge = 0; S.msg = S.fx = null; follow(d); sayMove({ name: m.it.name, a: ma(m) }, m.dr ? r2 : -1);
}
const view = (t) => { S.at = Math.max(0, Math.min(END - 16 * S.step, Math.round(t / (2 * S.step)) * 2 * S.step)); S.fol = S.play >= S.at && S.play < S.at + 16 * S.step; say("Bars " + bar(S.at) + " to " + bar(S.at + 16 * S.step - 1)); };
const ZOOMS = [4, 8, 16, 32, 64];
function wheel(d) {
  if (S.rec) return;
  there();
  const st = any("step")[0];
  if (S.list) { S.list.i = Math.max(0, Math.min(ROWS.length - 1, S.list.i + d)); sayRow(); return; }
  if (S.render) { S.render.k = Math.max(0, Math.min(AUD.length - 1, S.render.k + d)); showRender(); sayRender(); return; }
  if (S.ins) { S.ins.show = true; S.all = d < 0; say(S.all ? "Shift all tracks" : S.clip.items.length > 1 ? "Shift only its tracks" : "Shift only its track"); return; }
  if (st && !down.get(st).used) {                                   // NEW: a step held + the wheel: bars put in there, or taken out
    const b = down.get(st);
    if (!S.bars) { S.bars = { at: barOf(Math.max(0, stepAt(+st.slice(4) - 1))), n: 0, c: st }; b.held = true; }
    S.bars.n = Math.max(-32, Math.min(32, S.bars.n + d));
    const n = S.bars.n; say(n ? (n > 0 ? "Add " : "Cut ") + nbars(Math.abs(n) * BAR) + (n < 0 ? ", " + range(S.bars.at, -n * BAR) : "") : "No bars");
    return;
  }
  if (S.mv) { moveBy(d, 0); return; }
  if (isDown("shift")) { const k = Math.max(0, Math.min(ZOOMS.length - 1, ZOOMS.indexOf(S.step) - Math.sign(d))); S.step = ZOOMS[k]; down.get("shift").used = true; S.at = Math.max(0, Math.floor(S.play / (16 * S.step)) * 16 * S.step); say("Zoom, a pad is " + { 4: "half a bar", 8: "1 bar", 16: "2 bars", 32: "4 bars", 64: "8 bars" }[S.step]); return; }
  view(S.at + d * 2 * S.step);
}
const ROWS = ["LANES", "TAKE LOOP", "ALL BACK", "ADD BARS", "CUT BARS", "RENDER", "TIME"], AUD = [5, 7];
const sayRow = () => { const r = ROWS[S.list.i], l = S.loop; say({ LANES: "Lanes", "TAKE LOOP": "Take loop", "ALL BACK": "All back", "ADD BARS": l.on ? "Add bars, " + l.n / BAR + ", at " + place(l.a) : "Add bars. The loop is off", "CUT BARS": l.on ? "Cut bars, " + range(l.a, l.n) : "Cut bars. The loop is off", RENDER: l.on ? "Render, " + range(l.a, l.n) + ", to an audio track" : "Render. The loop is off", TIME: "Time, " + (S.secs ? "seconds" : "beats") }[r]); };
const sayRender = () => { const s = S.loop.n / BAR * 2; say("To track " + (AUD[S.render.k] + 1) + ", " + low(NAMES[AUD[S.render.k]]) + ". It plays once, " + s + " seconds. Press to start"); };
function wheelPress() {
  if (S.rec) return;
  if (S.list) {
    const r = ROWS[S.list.i], l = S.loop;
    if (r === "TIME") { S.secs = !S.secs; sayRow(); return; }
    S.list = null;
    if (r === "LANES") { note("NOT IN THIS MOCKUP"); say("Not in this mockup"); return; }
    if (r === "ALL BACK") { note("ALL TRACKS", "ARRANGE"); say("Every track plays the arrangement"); return; }
    if (!l.on) { note("NO LOOP YET"); say("The loop is off. Hold a step and press a later one"); return; }
    if (r === "TAKE LOOP") { S.sel.clear(); S.rows.forEach((q, row) => q.forEach((i) => { if (i.a >= l.a && i.a < l.a + l.n) S.sel.add(key(row, i)); })); note("CHOSEN", S.sel.size + " CLIPS"); say(S.sel.size + " clips chosen"); return; }
    if (r === "ADD BARS") { const shift = { at: l.a, by: l.n, rows: null }; keep("ADD BARS", spot(l.a), shift); addBars(S.rows, l.a, l.n); did("ADDED " + nbars(l.n).toUpperCase(), spot(l.a), { marks: [l.a, l.a + l.n], shift }); say("Added " + nbars(l.n)); return; }
    if (r === "CUT BARS") { const shift = { at: l.a, by: -l.n, rows: null }; keep("CUT BARS", spot(l.a), shift); cutBars(S.rows, l.a, l.n); S.loop = { ...l, on: false }; did("CUT " + nbars(l.n).toUpperCase(), spot(l.a), { marks: [l.a], shift }); say("Cut " + nbars(l.n)); return; }
    S.render = { k: 0 }; showRender(); sayRender();                                // NEW: RENDER
    return;
  }
  if (S.render) { const row = AUD[S.render.k]; S.render = null; S.rec = { row, a: S.loop.a, n: S.loop.n, was: S.run, back: S.play }; S.play = S.loop.a; S.run = true; S.bank = row & ~3; S.trk = row; if (S.play < S.at || S.play >= S.at + 16 * S.step) S.at = Math.floor(S.play / (16 * S.step)) * 16 * S.step; say("Rendering " + range(S.rec.a, S.rec.n) + " to " + low(NAMES[row])); return; }
  if (isDown("shift")) { down.get("shift").used = true; S.sel.size ? (note("CLIP'S LIST", "AS TODAY"), say("The clip's list, as today")) : (S.list = { i: 0 }, sayRow()); return; }
  if (isDown("copy") || isDown("delete")) { const cut = isDown("delete"); down.get(cut ? "delete" : "copy").used = true; const q = chosen(); if (q.length) copyItems(q, cut); else { note("NOTHING CHOSEN"); say("Nothing chosen"); } return; }
  note("NOT IN THIS MOCKUP"); say("Not in this mockup");
}
// NEW: the track the wheel is on and the loop are on the screen, the clip to come in dots
function showRender() { const l = S.loop, w = 16 * S.step; S.bank = AUD[S.render.k] & ~3; if (l.a < S.at || l.a + Math.min(l.n, w - 2 * S.step) > S.at + w) { S.glide = { from: S.at, t0: performance.now() }; S.at = Math.max(0, Math.floor(l.a / (2 * S.step) - 1) * 2 * S.step); } }
function endRender(done) {
  const r = S.rec; S.rec = null; S.run = done && r.was; if (!done) { S.play = r.back; note("NOT RENDERED"); say("Not rendered. Nothing changed"); return; }
  keep("RENDER", trkName(r.row)); S.undo[S.undo.length - 1].play = r.back;
  const name = "BARS " + bar(r.a) + "-" + bar(r.a + r.n - 1), it = { a: r.a, n: r.n, name, id: ++uid }; lay(S.rows[r.row], it); S.sel = new Set([key(r.row, it)]); if (!r.was) S.play = r.back;
  did("RENDERED", trkName(r.row), { flash: [{ row: r.row, a: r.a, n: r.n }] }); say("Rendered " + range(r.a, r.n) + " to " + low(NAMES[r.row]));
}
function back() {
  if (S.rec) return endRender(false);
  if (S.bars) { const c = S.bars.c; S.bars = null; down.get(c) && (down.get(c).used = true); note("NOT CHANGED"); say("Not changed"); return; }
  if (S.ins) { const c = S.ins.c; S.ins = null; down.get(c) && (down.get(c).used = true); note("NOT PASTED"); say("Not pasted"); return; }
  if (S.mv) { const m = S.mv, was = changed(m); S.at = m.at; S.bank = m.bank; S.mv = null; if (was) { note(m.d || m.dr ? "NOT MOVED" : "NOT CHANGED"); say(m.d || m.dr ? "Not moved" : "Not changed"); } return; }
  if (S.render) { S.render = null; S.list = { i: 5 }; sayRow(); return; }
  if (S.list) { S.list = null; say("Arranger"); return; }
  if (S.sel.size) { S.sel.clear(); say("Nothing chosen"); }
}
// what differs between two songs: old as it would be after the shift, so that what only went later or earlier is not in it
function differ(old, neu, sh) {
  const flash = [], gone = [], sig = (i) => i.a + ":" + i.n + ":" + i.name;
  neu.forEach((r, row) => {
    const go = sh && (!sh.rows || sh.rows.has(row)), o = old[row].filter((i) => !(go && sh.by < 0 && i.a >= sh.at && i.a < sh.at - sh.by)).map((i) => (go && i.a >= sh.at ? { ...i, a: i.a + sh.by } : i));
    const A = new Set(o.map(sig)), B = new Set(r.map(sig));
    for (const i of r) if (!A.has(sig(i))) flash.push({ row, a: i.a, n: i.n });
    if (!sh) for (const i of o) if (!B.has(sig(i))) gone.push({ row, a: i.a, n: i.n });
  });
  return { flash, gone };
}
function undo() {
  const re = isDown("shift"), from = re ? S.redo : S.undo, to = re ? S.undo : S.redo; if (re) down.get("shift").used = true;
  if (S.rec) return;
  if (S.mv || S.bars || S.ins) { S.mv = S.bars = S.ins = null; for (const b of down.values()) b.used = true; }      // (called off with it)
  const u = from.pop(); if (!u) { note(re ? "NOTHING TO REDO" : "NOTHING TO UNDO"); say(re ? "Nothing to redo" : "Nothing to undo"); return; }
  const old = S.rows, shift = u.shift && { ...u.shift, by: re ? u.shift.by : -u.shift.by };
  to.push({ rows: clone(old), loop: { ...S.loop }, play: S.play, what: u.what, on: u.on, shift: u.shift });
  S.rows = u.rows; S.loop = u.loop; S.play = u.play; S.sel.clear();
  did((re ? "REDO " : "UNDO ") + u.what, u.on, { ...differ(old, S.rows, shift), shift, marks: shift ? [shift.at] : [] });
  say((re ? "Redo " : "Undo ") + u.what.toLowerCase() + ", " + (/^BAR |^\d/.test(u.on) ? u.on.toLowerCase() : low(u.on)));
}
let tl = performance.now();
function tick() {
  const t = performance.now(), dt = Math.min(1000, t - tl); tl = t;
  for (const [c, b] of down) if (!b.held && !b.used && t - b.t >= HOLD) {
    b.held = true;
    if (c.startsWith("step") && !S.list && !S.render && !S.ins && !S.bars) { S.bars = { at: barOf(Math.max(0, stepAt(+c.slice(4) - 1))), n: 0, c }; say("Bars, at " + place(S.bars.at)); }
    if (S.ins && S.ins.c === c) { S.ins.show = true; say("Paste at " + place(S.ins.at) + ". " + (S.all ? "Shift all tracks" : "Shift only its track")); }
    if (S.mv && S.mv.c === c) { S.mv.show = true; if (S.mv.edge) sayEdge(S.mv); }
    if (c === "loop") { S.pages = true; say("Song, " + range(S.at, 16 * S.step)); }
  }
  if (S.run) {
    S.play += dt / 125;                                              // 120 beats a minute: a sixteenth is 125 ms
    if (S.rec) { if (S.play >= S.rec.a + S.rec.n) endRender(true); } else if (S.loop.on && S.play >= S.loop.a + S.loop.n && S.play < S.loop.a + S.loop.n + 4) S.play = S.loop.a;
    if (S.play >= S.at + 16 * S.step && !down.size && (S.fol || S.rec)) S.at = Math.floor(S.play / (16 * S.step)) * 16 * S.step;
  }
}
// what is shown while something is held: the song as it would be
function shown() {
  if (S.bars && S.bars.n > 0) { const rows = clone(S.rows); addBars(rows, S.bars.at, S.bars.n * BAR); return { rows, loop: loopAdd(S.loop, S.bars.at, S.bars.n * BAR), gap: { a: S.bars.at, n: S.bars.n * BAR } }; }
  if (S.bars && S.bars.n < 0) return { rows: S.rows, loop: S.loop, cut: { a: S.bars.at, n: -S.bars.n * BAR } };
  if (S.ins && S.ins.show) { const rows = clone(S.rows), mine = new Set(S.clip.items.map((i) => i.row + ":" + (S.ins.at + i.off))); pasteShift(rows, S.clip, S.ins.at, S.all); return { rows, loop: S.all ? loopAdd(S.loop, S.ins.at, whole(S.clip.span)) : S.loop, sel: mine }; }
  if (S.mv && S.mv.show && changed(S.mv)) { const m = S.mv, rows = clone(S.rows), row = m.row + m.dr, q = { ...m.it, a: ma(m), n: mn(m) }; rows[m.row] = rows[m.row].filter((i) => i.a !== m.it.a); lay(rows[row], q); return { rows, loop: S.loop, sel: new Set([key(row, q)]) }; }
  const l = S.loop, r = S.list && l.on ? ROWS[S.list.i] : "";
  if (r === "ADD BARS") { const rows = clone(S.rows); addBars(rows, l.a, l.n); return { rows, loop: l, gap: { a: l.a, n: l.n } }; }
  if (r === "CUT BARS") return { rows: S.rows, loop: l, cut: { a: l.a, n: l.n } };
  return { rows: S.rows, loop: l };
}

// ------------------------------------------------------------------ the lights
const mix = (c, k) => c.map((v) => Math.round(v * k));
// what was done, for as long as its strip stands and nothing else is held over it; a blink: true, false, then neither
const fxNow = (v) => (S.fx && performance.now() < S.fx.until && v.rows === S.rows ? S.fx : null);
const blinkNow = (fx) => { const d = Math.max(0, performance.now() - fx.t0); return d < 1200 ? Math.floor(d / 200) % 2 === 0 : undefined; };
function lights() {
  const v = shown(), fx = fxNow(v), bl = fx ? blinkNow(fx) : undefined, sel = v.sel || S.sel, pads = [], steps = [], trk = [], inR = (q, a, b) => q && a < q.a + q.n && b > q.a;
  for (let p = 0; p < 32; p++) {
    const row = S.bank + (p >> 3), a = padAt(p & 7), b = a + 2 * S.step; let col = OFF, hit = null, head = false;
    if (row < 11) {
      hit = v.rows[row].find((i) => i.a >= a && i.a < b); head = !!hit; if (!hit) hit = v.rows[row].find((i) => i.a < a && i.a + i.n > a);
      if (hit) { col = head ? TRK[row] : mix(TRK[row], 0.34); if (sel.has(key(row, hit))) col = WHITE; }
      if (hit && bl !== undefined && fx.flash.has(key(row, hit))) col = bl ? WHITE : head ? TRK[row] : mix(TRK[row], 0.34);
      if (fx && !hit && fx.gone.some((q) => q.row === row && inR(q, a, b))) col = GREY;
      if (S.render && row === AUD[S.render.k] && inR(S.loop, a, b)) col = DRED;
      if (inR(v.gap, a, b) && !hit) col = GREY;
      if (inR(v.cut, a, b)) col = hit ? RED : DRED;
      if (S.rec && row === S.rec.row && a < S.play && b > S.rec.a) col = RED;
      if (S.pages) col = mix(col, 0.4);
      if (S.run && a <= S.play && S.play < b && !(S.rec && row === S.rec.row)) col = !hit ? DGREEN : blink() ? BLUE : TRK[row];
      if (S.clip && isDown("copy") && hit && !S.ins && S.clip.items.some((q) => q.row === row && q.name === hit.name && S.clip.a + q.off === hit.a)) col = blink() ? WHITE : TRK[row];
    }
    if (isDown("pad" + (p + 1)) && !(S.mv && S.mv.show)) col = WHITE;        // (a clip held: the pad under the finger shows what is there, or it looks like a second clip)
    pads.push(col);
  }
  for (let i = 0; i < 16; i++) {
    const a = stepAt(i), b = a + S.step, l = v.loop; let col = i % 4 ? DGREY : GREY;
    if (S.pages) { col = (i * 16 * S.step) === S.at ? WHITE : i * 16 * S.step < songEnd() ? LGREY : DGREY; steps.push(col); continue; }
    if (l.on && a < l.a + l.n && b > l.a) col = a <= l.a || b >= l.a + l.n ? WHITE : LGREY;
    if (S.play >= a && S.play < b) col = GREEN;
    if (v.gap && a < v.gap.a + v.gap.n && b > v.gap.a) col = WHITE;
    if (v.cut && a < v.cut.a + v.cut.n && b > v.cut.a) col = RED;
    if (S.clip && isDown("copy") && down.get("copy").held && !S.ins) col = a % (4 * BAR) ? mix(WHITE, 0.35) : LGREY;     // NEW: with Copy held the steps take the paste
    if (S.mv && S.mv.show && a > ma(S.mv) && a < ma(S.mv) + mn(S.mv)) col = AMBER;     // (a step inside the held clip cuts it there, as today)
    if (isDown("step" + (i + 1))) col = WHITE;
    steps.push(col);
  }
  for (let r = 0; r < 4; r++) { const row = S.bank + r; trk.push(row > 10 ? OFF : row === S.trk ? WHITE : TRK[row]); }
  return { pads, steps, trk };
}
const blink = () => Math.floor(performance.now() / 250) % 2 === 0;
const songEnd = (rows = S.rows) => Math.max(48 * BAR, ...rows.flat().map((i) => i.a + i.n));

// ------------------------------------------------------------------ the screen, 128 x 64 dots
const px = new Uint8Array(128 * 64), F5 = window.FONT5;
const TINY = { 32: 0, 45: 0o00700, 46: 0o00002, 47: 0o11244, 48: 0o75557, 49: 0o26227, 50: 0o61247, 51: 0o61216, 52: 0o55711, 53: 0o74616, 54: 0o34757, 55: 0o71222, 56: 0o75757, 57: 0o75716, 58: 0o02020, 65: 0o25755, 66: 0o65656, 67: 0o34443, 68: 0o65556, 69: 0o74647, 70: 0o74644, 71: 0o34553, 72: 0o55755, 73: 0o72227, 74: 0o11152, 75: 0o55655, 76: 0o44447, 77: 0o57555, 78: 0o65555, 79: 0o25552, 80: 0o65644, 81: 0o25571, 82: 0o65655, 83: 0o34216, 84: 0o72222, 85: 0o55557, 86: 0o55552, 87: 0o55575, 88: 0o55255, 89: 0o55222, 90: 0o71247 };
const set = (x, y, v = 1) => { x |= 0; y |= 0; if (x >= 0 && x < 128 && y >= 0 && y < 64) px[y * 128 + x] = v; };
const get = (x, y) => (x >= 0 && x < 128 && y >= 0 && y < 64 ? px[y * 128 + x] : 0);
const fill = (x, y, w, h, v = 1) => { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) set(x + i, y + j, v); };
const hl = (x, y, w, v = 1) => fill(x, y, w, 1, v), vl = (x, y, h, v = 1) => fill(x, y, 1, h, v);
const rect = (x, y, w, h, v = 1) => { hl(x, y, w, v); hl(x, y + h - 1, w, v); vl(x, y, h, v); vl(x + w - 1, y, h, v); };
const dotsH = (x, y, w, s) => { for (let i = 0; i < w; i += s) set(x + i, y); }, dotsV = (x, y, h, s) => { for (let i = 0; i < h; i += s) set(x, y + i); };
const w5 = (t, k = 1) => (t.length ? (t.length * 6 - 1) * k : 0);
function t5(x, y, t, v = 1, k = 1) { for (const ch of t.toUpperCase()) { const g = F5[ch.charCodeAt(0) - 32] || F5[0]; for (let c = 0; c < 5; c++) for (let r = 0; r < 7; r++) if (g[c] >> r & 1) fill(x + c * k, y + r * k, k, k, v); x += 6 * k; } return x; }
function tiny(x, y, t, v = 1) { for (const ch of t.toUpperCase()) { const g = TINY[ch.charCodeAt(0)] || 0; for (let r = 0; r < 5; r++) for (let c = 0; c < 3; c++) if (g >> ((4 - r) * 3 + (2 - c)) & 1) set(x + c, y + r, v); x += 4; } return x; }
function tab(x, y, h, kind, v = 1, w = 4) { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) { const on = kind === "SYNTH" ? true : kind === "KIT" ? (j % 3 !== 2 && j > 0 && j < h - 1) || i === 0 : kind === "SAMPLER" ? (i + j) % 2 === 0 || i === 0 : i === 0 || i === 1 + [0, 1, 2, 1][j % 4]; if (on) set(x + i, y + j, v); } }
const fit = (n, w) => { while (n && w5(n) > w) n = n.slice(0, -1).trimEnd(); return n; };
function box(xa, xb, y, h, name, kind, full) {
  const a = Math.max(-3, xa), w = Math.min(131, xb) - a - 1; if (xb <= 0 || xa >= 128 || w < 1) return;
  fill(a, y, w + 1, h, 0); full ? fill(a, y, w, h) : rect(a, y, w, h); set(a + w - 1, y, 0); set(a + w - 1, y + h - 1, 0);
  if (a >= 0) full ? tab(a + 1, y + 1, h - 2, kind, 0, 3) : tab(a, y, h, kind);      // (NEW: filled, its left side stays: cut out, the clip looked as if it began half a bar late)
  const tx = Math.max(a, 0) + (a >= 0 ? 6 : 3), nm = fit(name, Math.min(a + w, 128) - tx - 2); if (nm) t5(tx, y + ((h - 7) >> 1), nm, full ? 0 : 1);
}
function ghost(xa, xb, y, h) {      // where a held clip was, in dots (arr_ghost, core/ui.c: it is drawn today, under the card)
  for (let i = xa >= 0 ? xa : xa + Math.trunc((2 - xa) / 3) * 3; i < xb - 1 && i < 128; i += 3) { set(i, y); set(i, y + h - 1); }
  for (let j = 0; j < h; j += 3) { set(xa, y + j); set(xb - 2, y + j); }
}
let VA = 0;                                                         // the view's left edge as drawn: S.at, or on its way there
const X = (t) => Math.round((t - VA) * 8 / S.step);
const ease = (t0) => { const k = Math.max(0, Math.min(1, (performance.now() - t0) / SLIDE)); return (1 - k) * (1 - k); };      // 1 at first, 0 there
const dash = (x) => { if (x < 0 || x > 127) return; vl(x - 1, 10, 54, 0); vl(x + 1, 10, 54, 0); for (let y = 10; y < 64; y++) set(x, y, y % 5 < 3 ? 1 : 0); };
const lenTxt = (n) => (n % BAR ? n / 4 + " BEATS" : nbars(n).toUpperCase());
// two places in the line over the clips: what at the left, which or where at the right; filled once it is done
function two(a, b, done) {
  if (done) { fill(0, 0, 128, 10, 0); fill(0, 0, 128, 9); } else { const w = w5(b); hl(0, 7, w5(a) + 2, 0); if (w) hl(126 - w, 7, w + 2, 0); }
  t5(done ? 2 : 1, done ? 1 : 0, a, done ? 0 : 1); b = fit(b, 118 - w5(a)); t5((done ? 126 : 127) - w5(b), done ? 1 : 0, b, done ? 0 : 1);
}
const clock = (t) => { const s = t / 8; return Math.floor(s / 60) + ":" + String(Math.floor(s % 60)).padStart(2, "0"); };
function rest() {
  const v = shown(), sel = v.sel || S.sel, m = S.mv && S.mv.show ? S.mv : null, cur = m ? m.row + m.dr : S.render ? AUD[S.render.k] : S.trk, fx = fxNow(v), bl = fx ? blinkNow(fx) : undefined, sh = fx && fx.shift, off = sh ? -sh.by * ease(fx.t0) : 0;
  VA = S.at + (S.glide ? (S.glide.from - S.at) * ease(S.glide.t0) : 0);
  for (let r = 0; r < 4; r++) {
    const row = S.bank + r, y = 11 + r * 13; if (row > 10) continue;
    row === cur ? hl(0, y + 6, 128) : dotsH(0, y + 6, 128, 8);
    if (fx) for (const q of fx.gone) if (q.row === row) ghost(X(q.a), X(q.a + q.n), y, 12);
    const go = sh && (!sh.rows || sh.rows.has(row));
    for (const i of v.rows[row]) { const o = go && i.a >= sh.at + Math.max(0, sh.by) ? off : 0; box(X(i.a + o), X(i.a + i.n + o), y, 12, i.name, KIND[row], bl !== undefined && fx.flash.has(key(row, i)) ? bl : sel.has(key(row, i))); }
    if (S.rec && S.rec.row === row) box(X(S.rec.a), Math.max(X(S.rec.a) + 4, X(S.play)), y, 12, "NEW", "AUDIO", true);
    if (S.render && row === cur) { const p = X(S.loop.a), q = X(S.loop.a + S.loop.n); fill(p, y, q - p - 1, 12, 0); ghost(p, q, y, 12); t5(Math.max(p, 0) + 4, y + 2, fit("BARS " + bar(S.loop.a) + "-" + bar(S.loop.a + S.loop.n - 1), Math.min(q, 128) - Math.max(p, 0) - 7)); }
    if (m && m.row === row && changed(m)) ghost(X(m.it.a), X(m.it.a + m.it.n), y, 12);
  }
  // NEW: bars going in: the place they take, empty, between two dashed lines; bars going out: hatched
  if (v.gap) { const p = X(v.gap.a), q = X(v.gap.a + v.gap.n); fill(p, 10, q - p, 54, 0); dash(p); dash(q); }
  if (v.cut) { const p = Math.max(0, X(v.cut.a)), q = Math.min(128, X(v.cut.a + v.cut.n)); for (let y = 10; y < 64; y++) for (let x = p; x < q; x++) { const k = (x + y) % 8; if (k === 0) set(x, y, 1); else if (k === 1 || k === 7) set(x, y, 0); } dash(p); dash(q); }
  if (S.bars && !S.bars.n) dash(X(S.bars.at));
  if (S.ins && S.ins.show) dash(X(S.ins.at));
  if (fx) for (const a of fx.marks) dash(X(a));
  fill(0, 0, 128, 10, 0); dotsH(0, 7, 128, 2);
  const tag = S.tag && performance.now() < S.tag.until ? S.tag.t : S.secs ? clock(S.play) : bar(S.play) + "." + (Math.floor((S.play % BAR) / 4) + 1);
  // NEW: with something held, what it would do stands here, not filled yet: the same words in the same places as the strip once it is done
  const l = v.loop, n = S.bars ? S.bars.n : 0;
  if (S.bars) two(n ? (n > 0 ? "ADD " : "CUT ") + nbars(Math.abs(n) * BAR).toUpperCase() : "BARS", spot(S.bars.at));
  else if (S.ins && S.ins.show) two("PASTE", S.all ? "ALL TRACKS" : S.clip.items.length > 1 ? "ITS TRACKS" : "ITS TRACK");
  else if (S.render) two("RENDER TO", trkName(cur));
  else if (S.rec) two("RENDER", "BAR " + Math.min(S.rec.n / BAR, bar(S.play - S.rec.a)) + "/" + S.rec.n / BAR);
  else {
    if (m) {                                                        // a clip held: in the same place, larger, where it starts (or how long it is now) and its track
      const e = t5(1, 0, m.edge === 1 ? lenTxt(mn(m)) : spot(ma(m))), t = cur < 8 ? "T" + (cur + 1) : ["A", "B", "M"][cur - 8]; t5(73 - w5(t), 0, t); hl(0, 7, e, 0); hl(60, 7, 14, 0);      // (no dots right under its letters)
    } else tiny(1, 1, tag);
    const L = songEnd(v.rows), f = 50 / L, x0 = 77; for (const i of v.rows[cur]) fill(x0 + ((i.a * f) | 0), 2, Math.max(1, ((i.a + i.n) * f | 0) - (i.a * f | 0) - 1), 3); if (!v.rows[cur].length) hl(x0, 3, 50);
    const a = x0 + (VA * f | 0), b = Math.max(a + 3, x0 + Math.min(50, (VA + 16 * S.step) * f | 0)); hl(a - 1, 0, b - a + 2); hl(a - 1, 6, b - a + 2); vl(a - 1, 0, 7); vl(b, 0, 7);
  }
  if (l.n) { const p = Math.max(0, X(l.a)), q = Math.min(128, X(l.a + l.n)); if (q > p) { if (l.on) { fill(p, 7, q - p, 2); vl(p, 7, 3); vl(q - 1, 7, 3); } else { hl(p, 7, q - p, 0); for (let i = p; i < q - 1; i += 4) hl(i, 7, 2); vl(p, 6, 3); vl(q - 1, 6, 3); } } }
  const x = X(S.play); if (x >= 0 && x < 128) { vl(x - 1, 10, 54, 0); vl(x + 1, 10, 54, 0); vl(x, 7, 57); if (S.run) for (let k = 0; k < 4; k++) hl(x - 3 + k, 6 + k, 7 - 2 * k); }
  if (fx) for (let r = 0; r < 4 && S.bank + r < 11; r++) for (const i of v.rows[S.bank + r]) if (fx.flash.has(key(S.bank + r, i))) box(X(i.a), X(i.a + i.n), 11 + r * 13, 12, i.name, KIND[S.bank + r], bl === undefined ? sel.has(key(S.bank + r, i)) : bl);      // (what blinks too: a clip that is one again must not look cut)
  if (m) box(X(ma(m)), X(ma(m) + mn(m)), 11 + (cur - S.bank) * 13, 12, m.it.name, KIND[cur], true);      // NEW: in front of the playhead, whose line would cut it in two
}
function pages() { const L = songEnd(), f = 124 / L; t5(1, 0, fit("BARS " + bar(S.at) + "-" + bar(S.at + 16 * S.step - 1), 62), 1, 2); S.rows.forEach((r, k) => r.forEach((i) => fill(2 + (i.a * f | 0), 20 + k * 4, Math.max(1, (i.n * f | 0) - 1), 3))); const a = 2 + (S.at * f | 0), b = Math.min(126, 2 + ((S.at + 16 * S.step) * f | 0)); rect(a - 1, 18, b - a + 2, 46); }
function list() {
  const n = ROWS.length, s = S.list.i, row = s === 0 ? 0 : s === n - 1 ? 2 : 1;
  for (let k = s - row; k < s - row + 3; k++) { const y = 12 + (k - (s - row)) * 17, r = ROWS[k]; if (r === "TIME") { t5(22, y + 4, r); const v = S.secs ? "SEC" : "BEATS"; t5(127 - w5(v, 2), y, v, 1, 2); } else if (r) t5(22, y, r, 1, 2); }
  fill(0, 0, 128, 8); tiny(2, 1, "ARRANGER", 0);
  const y = 19 + row * 17, r = ROWS[s]; if (r === "LANES" || r === "RENDER") for (let k = 0; k < 7; k++) vl(6 + k, y - 6 + k, 13 - 2 * k); else if (r === "TIME") { rect(3, y - 5, 16, 11); fill(S.secs ? 11 : 5, y - 3, 6, 7); } else for (let d = -6; d < 7; d++) vl(9 + d, y - 6 + Math.abs(d), 13 - 2 * Math.abs(d));
}
function screen() {
  px.fill(0);
  if (S.list) list(); else if (S.pages) pages(); else rest();
  if (S.msg && performance.now() < S.msg.until && !S.pages) two(S.msg.a, S.msg.b, true);
  return px;
}
window.Move = { S, down, press, release, wheel, reset, tick, lights, screen, say: () => said, onSay: (f) => (onSay = f), isDown, bar };
reset();
})();
