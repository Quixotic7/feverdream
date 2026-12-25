// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The page's own check of the patching (docs/DEVICES-PLAN.md 9.9), with ?selftest: on track 2 a QUARTET, its back and
// its expanded view in turn, every output dragged to every input that can be seen, through the page's own pointer
// handlers, a frame drawn at each step; each time the cable made must be the pair that was lit, and its rope's ends on
// their points. It answers in the console and in window.fdSelfTest.result.
// ?selftest: which devices paint past their frames (paintBox, below), kept by device
let devCheck = new URLSearchParams(location.search).has("selftest") ? { found: new Map(), seen: new Set(),
  end(title, b, x, y, w, h) { this.seen.add(title.split("  ")[0]); if (!b || b.l > b.r) return;
    const out = { left: Math.max(0, Math.round(x - b.l)), right: Math.max(0, Math.round(b.r - (x + w))), top: Math.max(0, Math.round(y - b.t)), bottom: Math.max(0, Math.round(b.b - (y + h))) };
    if (out.left + out.right + out.top + out.bottom > 0) this.found.set(title.split("  ")[0], out); } } : null;
// ?selftest: what f draws, and of its words those that stand on one line nearer than least dots (a word's space is 6): they read as one word (OCTAVE and SPREAD: 762)
function stTouch(f, least) {
  const seen = [], was = text, out = [];
  text = (x, y, s, c, k = 1, ...a) => { s = String(s); if (s.trim()) seen.push({ x, y, w: tw(s, k), s }); return was(x, y, s, c, k, ...a); };
  try { f(); } finally { text = was; }
  seen.sort((a, b) => a.x - b.x);
  seen.forEach((a, i) => { for (const b of seen.slice(i + 1)) if (Math.abs(a.y - b.y) < 4 && b.x - a.x - a.w < least && a.s !== b.s) out.push(a.s + "|" + b.s + " " + (b.x - a.x - a.w)); });
  return out;
}
// ?selftest: a press where a person presses, through the page's own pointer handlers, a frame drawn at each step; and a return's or the
// master's effect chosen as a person chooses it, by a click on its title bar (BETA-18-REVIEW-3 U2, U3, docs/M0-AUDIT.md 325)
function stPress(x, y) {
  const r = cv.getBoundingClientRect(), ev = (type) => cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true }));
  ev("pointermove"); draw(performance.now()); ev("pointerdown"); draw(performance.now()); ev("pointerup"); draw(performance.now());
}
function stFxHead(s, i) {
  if (!showMaster || strip !== s) selectStrip(s);
  ui.tab = 0; draw(performance.now());
  const d = devRects.find((q) => q.kind === "sfx" && q.slot === i);
  if (!d) return false;
  stPress(d.x + 20, d.y + 3);
  return true;
}
if (new URLSearchParams(location.search).has("selftest")) window.fdSelfTest = {
  cmd: (...a) => send(...a),                            // (a command from the console, as the page sends it)
  peek: () => ({ model, mfxp, state: S && S.state ? [...S.state] : null, faults: drawFaults }),     // (what the page holds, for a check from the console)
  log: (n = 8) => PAGE_LOG.slice(-n),                   // (the page's own log: its last lines)
  // the strips among the page's own (docs/M0-AUDIT.md 269): a step chosen on return A is let go when a track is chosen, and
  // the other way round, as from one track to another; the keys Enter, R, F2 and Cmd+R on a strip, each said, none acting on
  // the track behind; the knob unlock on a strip's chosen step takes its lock off the strip's clip
  // EDIT among the returns (BETA-18-REVIEW-2 R1, docs/M0-AUDIT.md 304): with return A shown every row acts on return A; KIND OF TRACK, BAKE TO
  // STEPS and SAVE THE KIT are not listed; the hidden track's clip is left as it was. -> fdSelfTest.edit304Result
  edit304: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "";
    const rows = () => (menu ? menu.items.filter((q) => !q.sep).map((q) => q.label) : []), pick = (l) => { const q = menu && menu.items.find((r) => r.label === l); menu = null; if (q) q.pick(); return !!q; };
    const t0 = 1, A = sxT(0), hidden = /^(KIND OF TRACK|BAKE TO STEPS|SAVE THE KIT)$/;
    select(t0, 0); const found = JSON.stringify(clipOf(model, t0, 0)), had = (clipOf(model, t0, 0).notes || []).filter((q) => (q[0] === 0 && q[2] === 60) || (q[0] === 4 && q[2] === 62));      // (BASS's clip 1 as found, and any note the test writes over: 460)
    send("w_noteput", t0, 0, 0, 60, 100, 0); send("w_noteput", t0, 0, 4, 62, 100, 0); await wait(400);
    const trk = () => JSON.stringify(clipOf(model, t0, 0)), was = trk(), sa = (k) => sclipOf(0, k).locks || [];
    out.trackHasNotes = (clipOf(model, t0, 0).notes || []).length >= 2;
    editMenu(0); out.trackRows = rows().filter((l) => hidden.test(l)).length === 3; menu = null;
    selectStrip(0); const k0 = sselOf(0);
    send("w_slock", 0, 2, 16, 1, 0.7); await wait(400);
    out.returnLocked = sa(k0).length > 0;
    editMenu(0); const R = rows(); out.returnRows = R.join("|"); out.noHiddenRows = R.length > 0 && !R.some((l) => hidden.test(l));
    pick("DUPLICATE THE CLIP"); await wait(400);
    const k1 = sselOf(0); out.dupOnReturn = k1 !== k0 && sa(k1).length > 0; out.dupWords = heard();
    selectStrip(0, k0); await wait(300);
    editMenu(0); pick("COPY THE CLIP"); out.copied = !!clipboard && clipboard.kind === "clip" && clipboard.t === A && clipboard.c === k0;
    const k2 = 5; selectStrip(0, k2); await wait(300);
    editMenu(0); pick("PASTE INTO THIS SLOT"); await wait(400); out.pastedBack = sa(k2).length > 0; out.pasteWords = heard();
    const len0 = sclipOf(0, k2).len; editMenu(0); pick("DOUBLE THE CLIP"); await wait(400); out.doubled = sclipOf(0, k2).len === 2 * len0; out.trackAfterDouble = trk() === was;
    selectStrip(0, k0); await wait(300);
    editMenu(0); pick("EMPTY THE CLIP"); await wait(400);
    out.emptied = sa(k0).length === 0; out.emptyWords = heard(); out.trackAfterEmpty = trk() === was;
    stFxHead(0, 0); editMenu(0); pick("SAVE AS A PRESET"); const P0 = stripPlaces(0)[0], fp = P0 && presetOfFx(P0.dev, CAT, "");
    out.presetWhat = edit ? String(edit.what) : ""; out.presetIsReturns = !!edit && !!fp && edit.what === fp.device + " PRESET"; renameEnd(false);
    editMenu(0); pick("NAME THE CLIP"); out.nameIsReturns = !!edit && edit.save === "sclip"; renameEnd(false);
    editMenu(0); pick("SAVE AS A RACK"); out.rackWhat = edit ? String(edit.what) : ""; out.rackIsFx = !!edit && edit.what === "EFFECTS RACK"; renameEnd(false);
    out.trackSame = trk() === was;
    send("w_clipop", A, k1, 0); send("w_clipop", A, k2, 0); send("w_clipop", A, k0, 0); select(t0, 0);
    send("w_notedel", t0, 0, 0, 60); send("w_notedel", t0, 0, 4, 62); for (const q of had) send("w_noteput", t0, 0, q[0], q[2], q[3], q[4] || 0); await wait(400);      // (the two notes it put taken out, any it wrote over put back: the clip as found, not emptied, 460)
    out.leftAsFound = JSON.stringify(clipOf(model, t0, 0)) === found;
    out.ok = out.trackHasNotes && out.trackRows && out.returnLocked && out.noHiddenRows && out.dupOnReturn && out.copied && out.emptied && out.trackAfterEmpty && out.pastedBack
      && out.doubled && out.trackAfterDouble && out.presetIsReturns && out.nameIsReturns && out.rackIsFx && out.trackSame && out.leftAsFound;
    window.fdSelfTest.edit304Result = out; console.log("EDIT AMONG THE RETURNS page check", JSON.stringify(out));
    return out;
  },
  // A kit in the browser with a return shown (BETA-18-REVIEW-2 R2, docs/M0-AUDIT.md 305): it is not tried on the hidden kit track, and
  // said as for a track that is not a kit track; a kit tried on the kit track is not kept by a return's fader, and ends when a return is
  // shown. -> fdSelfTest.kit305Result
  kit305: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    out.kitTrack = kt;
    if (kt === undefined) { out.ok = false; return out; }
    const base = kitOf(model, kt, "TESTKIT"), it = { kind: "kit", label: "TESTKIT", kit: async () => ({ name: "TESTKIT", text: base.text, sounds: [] }) };
    const devs = () => JSON.stringify(model.tracks[kt].devices), key = it.kind + it.label, lvA = stripSt(0).level, bWas = { bopen: ui.bopen, bcat: ui.bcat };     // (put back after: W4, 337)
    ui.bopen = true; ui.bcat = "KITS"; bsel = key;
    select(kt, 0); await wait(300);
    const was = devs();
    selectStrip(0); await wait(200);
    await kitTryOn(it); await wait(500);
    out.noTrialOnReturn = !proj.kitTry && !kitHear; out.returnWords = heard(); out.saidNotKit = /CHOOSE A KIT TRACK/.test(out.returnWords); out.trackSame = devs() === was;
    kitTryEnd(false); await wait(400);
    select(kt, 0); bsel = key; await wait(200);
    await kitTryOn(it); await wait(500);
    out.trialOnTrack = !!proj.kitTry && proj.kitTry.t === kt;
    send("w_set", sel.t, 52, 0, 0.5); await wait(300);     // return A's fader, as its column's drag sends it
    out.faderNotKept = !!proj.kitTry && proj.kitTry.t === kt;
    selectStrip(0); frame1(); await wait(500);
    out.endedOnReturn = !proj.kitTry && !kitHear; out.endWords = heard();
    out.trackBack = devs() === was;
    select(kt, 0); kitTryEnd(false); bsel = ""; send("w_play", 0); send("w_set", kt, 52, 0, lvA); ui.bopen = bWas.bopen; ui.bcat = bWas.bcat; await wait(300);
    out.ok = out.noTrialOnReturn && out.saidNotKit && out.trackSame && out.trialOnTrack && out.faderNotKept && out.endedOnReturn && out.trackBack;
    window.fdSelfTest.kit305Result = out; console.log("A KIT WITH A RETURN SHOWN page check", JSON.stringify(out));
    return out;
  },
  // A track's value turned with a return's step chosen (BETA-18-REVIEW-2 R3, docs/M0-AUDIT.md 306): the track's fader, pan and send are set,
  // never locked into the hidden track's clip; a step chosen on the track still locks them there. -> fdSelfTest.lock306Result
  // BETA-18-REVIEW-6, the design session's 474: while a clip is being recorded into, the page sends no edit to it, says once a gesture that it is
  // being recorded, and no words of success; nothing of its own changes. By real presses on a clip recorded by REC_CLIP, one of each kind: a loop
  // mark dragged, a step clicked, a lane drawn, a step tool's knob, LENGTH, a note dragged. The recording goes on and ends with whole bars; the
  // same presses after it has ended change the clip as before. -> fdSelfTest.rec474Result
  rec474: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, seqTab: ui.seqTab, card: !!ui.seqCard, big: bigKey, pg: stepPg, fol: pgFollow, lanes: new Map([...laneAdd].map(([q, v]) => [q, v.slice()])) };
    const t = 1, used = () => tr(t).used | madeOf(t), u0 = used(), k = [...Array(8).keys()].find((q) => q > 0 && !(used() >> q & 1));
    const sent = [], post = node.port.postMessage;
    node.port.postMessage = function (m, x) { if (m && m.name) sent.push(m); return post.call(this, m, x); };
    const body = () => { const q = clipOf(model, t, k); return JSON.stringify([q.notes || [], q.locks || []]); };
    const find = (re) => { frame1(); return hits.find((h) => re.test(h.tip || "")); };
    const mid = (h) => [h.x + (h.w >> 1), h.y + (h.h >> 1)];
    const show = async (tab) => { if (showMaster) { showMaster = false; strip = -1; } ui.tab = tab; select(t, k); stepPg = 0; pgFollow = false; await wait(150); frame1(); };
    const note = () => { const g = loopGeo, n = (clipOf(model, t, k).notes || [])[0];      // (its place found as the pointer finds it: where the grid's words name a note)
      if (!g || !n) return null;
      rollX = Math.max(0, n[0] - 2); frame1(); const g2 = loopGeo; if (!g2) return null;     // (its step in sight)
      const x = g2.ox + g2.gx + Math.round((n[0] + n[1] / 24 - g2.sx + 1) * g2.cw);
      for (let y = TABY; y < H; y += 2) { mouse.x = x; mouse.y = y; frame1(); if (hits.some((h) => /: a note .* Drag it to another step/.test(h.tip || ""))) return [x, y]; }
      return null; };
    // each press: [what, the view, how it is found and moved]
    const presses = [
      ["loop", 1, () => { let h = find(/^The loop's end: step \d+\./); if (!h) { rollX = 1e9; h = find(/^The loop's end: step \d+\./); }     // (a longer clip: its end in sight at the right)
        const e = h ? +/step (\d+)/.exec(h.tip)[1] : 0, dx = (e > 16 ? -16 : 16) * (loopGeo ? loopGeo.cw : 8);      // a page shorter, or one longer
        return h && [mid(h), [mid(h)[0] + Math.sign(dx) * 3, mid(h)[1]], [mid(h)[0] + dx, mid(h)[1]]]; }],
      ["lane", 0, () => { frame1(); const h = hits.find((q) => q.cursor === "crosshair" && q.start && q.y < TABY); return h && [[h.x + 4, h.y + 4], [h.x + 30, h.y + 8], [h.x + 60, h.y + (h.h >> 1)]]; }],     // (in the steps' large view; its words are the pointer's, over it)
      ["tool", 0, () => { const h = find(/^Rotate: every step/); return h && [mid(h), [mid(h)[0], mid(h)[1] - 4], [mid(h)[0], mid(h)[1] - 30]]; }],
      ["length", 1, () => { const h = find(/^Length \d+ steps: the clip's end/); return h && [mid(h), [mid(h)[0], mid(h)[1] - 4], [mid(h)[0], mid(h)[1] - 60]]; }],
      ["note", 1, () => { const p = note(); return p && [p, [p[0] + 3, p[1]], [p[0] + (loopGeo ? loopGeo.cw * 2 : 30), p[1] - 16]]; }],
      ["step", 0, () => { const h = find(/^Step \d+: (?!empty)/); return h && [mid(h)]; }],
    ];
    const press = async ([what, tab, how]) => {
      await show(tab); if (what === "tool") ui.seqTab = 2; if (what === "lane") ui.seqTab = 0; frame1();
      if (what === "lane" && bigKey !== "seq") { bigToggle("seq"); await wait(200); frame1(); }     // (the steps' large view, where the lanes are: opened as its EXPAND does)
      const shut = () => { if (bigKey === "seq") bigToggle("seq"); frame1(); };
      const path = how(); if (!path) { if (what === "lane") shut(); return { what, found: false }; }
      const b0 = body(), l0 = JSON.stringify([...laneAdd]), n0 = PAGE_LOG.length, s0 = sent.length, sn0 = JSON.stringify(proj.selNote);
      ev("pointermove", ...path[0]); ev("pointerdown", ...path[0]);
      for (const p of path.slice(1)) { ev("pointermove", ...p); frame1(); await wait(60); }
      const last = path[path.length - 1]; ev("pointerup", ...last); await wait(450); frame1();
      const said = PAGE_LOG.slice(n0).map((l) => l.slice(20)), edits = sent.slice(s0).filter((m) => m.k.t === t && m.k.c === k && (busyClip(m.name, m.k) === k || (m.name === "PARAM_SET" && m.k.b >= 0))).length;     // (a lock as posted: its step in b)
      const selOk = JSON.stringify(proj.selNote) === sn0 || (!!proj.selNote && (clipOf(model, t, k).notes || []).some((n) => n[0] === proj.selNote.s && n[2] === proj.selNote.p));     // (a note pressed is chosen: still the one that is there)
      if (what === "lane") { shut(); await wait(150); }
      return { what, found: true, edits, said, same: body() === b0 && JSON.stringify([...laneAdd]) === l0 && selOk && !seqLive };
    };
    try {
      if (showMaster) { showMaster = false; strip = -1; }
      setArrange(false); ui.seqCard = true; await show(0);
      recordClip(t, k); await wait(600);
      send("w_pad", t, 60, 100); await wait(300); send("w_pad", t, 60, 0); await wait(400);     // a note played into it
      const ld = laneDevs(t).filter((d) => d.role !== "seq").find((d) => [0, 1, 2, 3].some((q) => laneQ(d, laneType(d), q))), lq = ld ? [0, 1, 2, 3].find((q) => laneQ(ld, laneType(ld), q)) : -1;
      if (ld) laneAdd.set(t + ":" + k, [(ld.id >>> 0) + ":" + lq]);     // a lane of one of its values shown, to draw in
      for (let i = 0; i < 40 && !(clipOf(model, t, k).notes || []).length; i++) await wait(100);
      out.recording = recSlot(t, k) && (clipOf(model, t, k).notes || []).length === 1;
      out.during = [];
      for (const pr of presses) out.during.push(await press(pr));
      out.found = out.during.every((r) => r.found);
      out.nothingSent = out.during.every((r) => r.found && r.edits === 0);
      out.oneSentence = out.during.every((r) => r.found && r.said.length === 1 && / IS BEING RECORDED: IT IS EDITED WHEN THE RECORDING ENDS\.$/.test(r.said[0]));
      out.nothingLocal = out.during.every((r) => r.found && r.same);
      out.goesOn = recSlot(t, k);
      recordStop(t, k);
      for (let i = 0; i < 60 && recSlot(t, k); i++) await wait(100);
      await wait(300);
      out.ended = !recSlot(t, k); out.bars = (clipOf(model, t, k).len | 0) % 16 === 0 && (clipOf(model, t, k).notes || []).length === 1;
      send("w_play", 0); await wait(300);
      out.after = [];
      for (const pr of presses) out.after.push(await press(pr));
      out.worksAfter = out.after.every((r) => r.found && r.edits > 0 && !r.said.some((w) => / IS BEING RECORDED/.test(w)));
    } finally {
      node.port.postMessage = post;
      send("w_rec", 0); send("w_play", 0); await wait(300);
      if (!(u0 >> k & 1)) { send("w_clipop", t, k, 0); await wait(300); }
      laneAdd.clear(); for (const [q, v] of was.lanes) laneAdd.set(q, v);
      if (bigKey !== was.big) bigKey = was.big;
      ui.seqCard = was.card; ui.seqTab = was.seqTab; stepPg = was.pg; pgFollow = was.fol; ui.tab = was.tab; setArrange(was.arr);
      select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    }
    out.leftAsFound = used() === u0;
    out.ok = out.recording && out.found && out.nothingSent && out.oneSentence && out.nothingLocal && out.goesOn && out.ended && out.bars && out.worksAfter && out.leftAsFound;
    window.fdSelfTest.rec474Result = out; console.log("NO EDIT OF A CLIP BEING RECORDED page check", JSON.stringify(out));
    return out;
  },
  lock306: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, t0 = 1, DVM = 3;
    // the page and the track as found, put back whatever happens (476: it left return A shown, its step chosen, and track 1's clip 1 cleared)
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, mix: [tr(t0).level, tr(t0).pan, tr(t0).sends[0]] }, cj = () => JSON.stringify(clipOf(model, t0, 0));
    const c0 = cj(), had = (clipOf(model, t0, 0).notes || []).filter((q) => q[0] === 0 && q[2] === 60), l0 = (clipOf(model, t0, 0).locks || []).map((l) => JSON.stringify(l));
    try {
    select(t0, 0); send("w_noteput", t0, 0, 0, 60, 100, 0); await wait(300);
    const trk = () => JSON.stringify((clipOf(model, t0, 0).locks || [])), was = trk(), ret = () => JSON.stringify(sclipOf(0, sselOf(0)).locks || []);
    selectStrip(0); draw(performance.now()); const rwas = ret(); lockPick(3, false); out.returnStep = lockStep === 3 && SQS === 0;
    send("w_set", t0, DVM, 0, 0.31); send("w_set", t0, DVM, 1, 0.6); send("w_set", t0, DVM, 2, 0.4); await wait(400);     // the track's level, pan and send A, as its column sends them
    out.trackNotLocked = trk() === was; out.returnNotLocked = ret() === rwas;
    out.levelSet = Math.abs(tr(t0).level - 0.31) < 0.02;
    lockNone(); select(t0, 0); draw(performance.now()); lockPick(3, false); send("w_set", t0, DVM, 0, 0.5); await wait(400);
    out.trackStepLocks = (clipOf(model, t0, 0).locks || []).some((l) => l[0] === 3);     // (a track's own step: as before)
    } finally {
      lockNone(); showMaster = false; strip = -1; SQS = -1;
      send("w_notedel", t0, 0, 0, 60); for (const q of had) send("w_noteput", t0, 0, q[0], q[2], q[3], q[4] || 0);       // (its own note and locks taken out, any note it wrote over put back, not the clip cleared: 476)
      for (const l of [...(clipOf(model, t0, 0).locks || [])]) if (!l0.includes(JSON.stringify(l))) send("w_lockdel", t0, 0, l[0], l[1], -1);
      was.mix.forEach((v, id) => send("w_set", t0, DVM, id, v)); await wait(300);
      select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st);
    }
    out.leftAsFound = cj() === c0 && !(showMaster && strip >= 0) === !(was.sm && was.st >= 0) && lockStep < 0 && Math.abs(tr(t0).level - was.mix[0]) < 0.02;
    out.ok = out.returnStep && out.trackNotLocked && out.returnNotLocked && out.levelSet && out.trackStepLocks && out.leftAsFound;
    window.fdSelfTest.lock306Result = out; console.log("A TRACK'S VALUE WITH A RETURN'S STEP CHOSEN page check", JSON.stringify(out));
    return out;
  },
  // A preset dragged onto the shown return's lane (BETA-18-REVIEW-2 R6, docs/M0-AUDIT.md 309): it goes into the chosen effect of its kind, as a
  // double-click does; the chosen effect and the lane's place stay. -> fdSelfTest.drop309Result
  drop309: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "";
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, sx: scrollX, dev: seldev };     // (the page as found: 357)
    selectStrip(0); await wait(200);
    const P0 = stripPlaces(0)[0], f = P0 && presetOfFx(P0.dev, CAT, "MYDRAG");
    out.hasEffect = !!f;
    if (!f) { out.ok = false; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); return out; }
    const n0 = stripPlaces(0).length, it = { label: "MYDRAG", kind: f.device + " preset", pre: { name: "MYDRAG", kind: f.kind, device: f.device, text: f.text } };
    scrollX = 24; stFxHead(0, 0); const chosenKey = seldev;
    browserDrop(it, -1, 0); await wait(500);
    out.words = heard(); out.intoChosen = /INTO THE/.test(out.words); out.noMore = stripPlaces(0).length === n0;
    out.keptChoice = !!chosenKey && seldev === chosenKey; out.keptPlace = scrollX === 24;
    selectStrip(1); out.otherClears = seldev === "" && scrollX === 0;     // (another return chosen: its own, from its start)
    scrollX = 0; selectStrip(0); seldev = "";
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); scrollX = was.sx; seldev = was.dev;
    out.ok = out.hasEffect && out.intoChosen && out.noMore && out.keptChoice && out.keptPlace && out.otherClears;
    window.fdSelfTest.drop309Result = out; console.log("A PRESET DROPPED ON THE SHOWN RETURN page check", JSON.stringify(out));
    return out;
  },
  // A modulator's preset on a return (BETA-18-REVIEW-2 S2, docs/M0-AUDIT.md 313): it loads as on a track, into the chosen modulator of its kind,
  // else as one more; the track behind keeps its own. -> fdSelfTest.smod313Result
  smod313: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const t0 = 1, sm = () => ((model && model.devices) || []).filter((d) => d.role === "smod" && (d.at >> 3) === 0).sort((a, b) => a.at - b.at);
    const tm = () => JSON.stringify((model.tracks[t0].devices || []).filter((d) => d.role === "mod"));
    select(t0, 0); const twas = tm(); selectStrip(0); frame1();
    const n0 = sm().length;
    send("w_mod", 8, 1, -1, 1); await wait(400); frame1();       // return A: one more modulator of the first kind
    const d = sm()[n0], p = d && presetOf({ tracks: [{ type: 0, devices: [{ ...d, role: "mod", at: 0 }] }] }, 0, 96, CAT, "S2P");
    out.made = !!p;
    if (!p) { out.ok = false; return out; }
    const pr = { name: "S2P", kind: p.kind, device: p.device, text: p.text };
    ui.modSel = n0; frame1();
    loadPresetStrip(pr, 0); await wait(400); frame1();
    out.intoWords = heard(); out.into = /INTO MODULATOR/.test(out.intoWords) && sm().length === n0 + 1;
    send("w_mod", 8, 1, -1, 3); await wait(400); ui.modSel = n0 + 1; frame1();     // one of another kind, chosen: the preset goes in as one more
    loadPresetStrip(pr, 0); await wait(400); frame1();
    out.addWords = heard(); out.added = /ADDED/.test(out.addWords) && sm().length === n0 + 3 && sm()[n0 + 2].type === d.type;
    send("w_undo", 0); await wait(300);
    out.undone = sm().length === n0 + 2;
    out.trackSame = tm() === twas;
    send("w_undo", 0); await wait(300); send("w_undo", 0); await wait(300); send("w_undo", 0); await wait(300); select(t0, 0);
    out.ok = out.made && out.into && out.added && out.undone && out.trackSame;
    window.fdSelfTest.smod313Result = out; console.log("A MODULATOR PRESET ON A RETURN page check", JSON.stringify(out));
    return out;
  },
  // T4, T5, T6 of BETA-18-REVIEW-2 (docs/M0-AUDIT.md 318-320): a modulator preset dropped on a track's column with return A shown counts the
  // track's modulators, not return A's eight; a track's chord pasted onto a return's step is one note at its row; an effects rack loaded on
  // the kit track while a kit is heard there keeps that kit. -> fdSelfTest.t456Result
  t456: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const t0 = 1, sm = () => ((model && model.devices) || []).filter((d) => d.role === "smod" && (d.at >> 3) === 0), tmods = () => (model.tracks[t0].devices || []).filter((d) => d.role === "mod").length;
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat }, cj = () => JSON.stringify(clipOf(model, t0, 0)), c0 = cj();     // (the page and BASS's clip 1 as found: 476)
    {   // T4
      select(t0, 0); frame1(); const m0 = tmods();
      selectStrip(0); frame1();
      const added = 8 - sm().length;                    // (undone after: these and no more, W4, 337)
      for (let i = sm().length; i < 8; i++) send("w_mod", 8, 1, -1, 1);
      await wait(600); frame1();
      out.eightOnA = sm().length === 8;
      const d = sm()[0], p = d && presetOf({ tracks: [{ type: 0, devices: [{ ...d, role: "mod", at: 0 }] }] }, 0, 96, CAT, "T4P"), pr = p && { name: "T4P", kind: p.kind, device: p.device, text: p.text };
      if (pr) { browserDrop({ label: "T4P", kind: p.device + " preset", pre: pr, load: (t) => loadPreset(pr, t) }, t0, -1); await wait(500); }
      out.t4Words = heard(); out.t4OnTrack = tmods() === m0 + 1 && /^ADDED .* TO BASS'S MODULATORS/.test(out.t4Words);     // (the track had none: one more, said so)
      if (tmods() > m0) { send("w_undo", 0); await wait(300); }
      selectStrip(0); frame1(); for (let i = 0; i < added; i++) send("w_undo", 0);
      await wait(600); select(t0, 0); frame1();
    }
    {   // T5
      select(t0, 0); frame1(); const had = (clipOf(model, t0, 0).notes || []).filter((q) => q[0] === 0 && [48, 52, 55].includes(q[2]));
      send("w_noteput", t0, 0, 0, 48, 100, 0); send("w_noteput", t0, 0, 0, 52, 100, 0); send("w_noteput", t0, 0, 0, 55, 100, 0); await wait(400);
      copySteps(false, [0]); await wait(100);
      selectStrip(0); frame1(); const k0 = sselOf(0), free = [...Array(16).keys()].find((q) => !(sclipOf(0, k0).notes || []).some((n) => n[0] === q)) ?? 15;
      pasteSteps(free); await wait(500);
      const ns = (sclipOf(0, k0).notes || []).filter((n) => n[0] === free);
      out.t5Notes = JSON.stringify(ns); out.t5One = ns.length === 1 && ns[0][2] === 60;
      send("w_stepclear", sxT(0), k0, free); select(t0, 0); await wait(100);
      for (const p of [48, 52, 55]) send("w_notedel", t0, 0, 0, p);     // (its three notes taken out and any it wrote over put back, not the clip emptied: 476)
      for (const q of had) send("w_noteput", t0, 0, q[0], q[2], q[3], q[4] || 0);
      await wait(300); clipboard = null;
    }
    {   // T6
      const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
      if (kt !== undefined) {
        const base = kitOf(model, kt, "T6KIT"), it = { kind: "kit", label: "T6KIT", kit: async () => ({ name: "T6KIT", text: base.text, sounds: [] }) };
        ui.bopen = true; ui.bcat = "KITS"; bsel = it.kind + it.label; select(kt, 0); frame1(); await kitTryOn(it); await wait(500);
        out.t6Trial = !!proj.kitTry;
        const c = fxChainOf(sxT(0)), r = fxRackText("T6FX", c.fx, [], {});
        loadFxRack({ name: "T6FX", text: r.text }, kt); await wait(500);
        out.t6Kept = !proj.kitTry && !kitHear; out.t6Words = heard();
        kitTryEnd(false); bsel = ""; send("w_play", 0); send("w_undo", 0); await wait(300); send("w_undo", 0); await wait(300);
      }
    }
    ui.bopen = was.bopen; ui.bcat = was.bcat; showMaster = false; strip = -1; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = cj() === c0;
    out.ok = out.eightOnA && out.t4OnTrack && out.t5One && out.t6Trial && out.t6Kept && out.leftAsFound;
    window.fdSelfTest.t456Result = out; console.log("T4 T5 T6 page check", JSON.stringify(out));
    return out;
  },
  // T7, T8, T9 of BETA-18-REVIEW-2 (docs/M0-AUDIT.md 321-323): an effects rack renamed stays the chosen row; FORGET lists and says it as an
  // effects rack; a thing carried over return A's column is marked there in return A's colour; the self-test refuses on a page whose engine
  // is the Move's or the desk host's. -> fdSelfTest.t789Result
  // U2, U3 of BETA-18-REVIEW-3 (docs/M0-AUDIT.md 325), the effect chosen by a click on its title bar: SAVE AS A PRESET saves return A's chosen
  // effect; Delete after a click on one of return A's slots deletes its chosen clip and leaves the effect; Delete after a click on the
  // effect's title takes the effect out, as on a track. -> fdSelfTest.u23Result
  u23: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true })), pick = (l) => { const q = menu && menu.items.find((r) => r.label === l); menu = null; if (q) q.pick(); return !!q; };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, head: stripSt(0).clip };     // (the page as found, and return A's play head: Z7, 348)
    select(1, 0); frame1(); selectStrip(0); frame1();
    const k0 = sselOf(0), n0 = stripPlaces(0).length, locks0 = JSON.stringify(sclipOf(0, k0).locks || []);
    send("w_slock", 0, 2, 16, 1, 0.7); await wait(400); frame1();      // return A's chosen clip holds a lock: a clip there to delete
    out.clipUsed = (sclipOf(0, k0).locks || []).length > 0;
    out.headClicked = stFxHead(0, 0); out.chosen = seldev; out.shownFx = typeof shownFx === "function" && shownFx() === 0;
    // U3: SAVE AS A PRESET
    const P0 = stripPlaces(0)[0], fp = P0 && presetOfFx(P0.dev, CAT, "");
    editMenu(0); pick("SAVE AS A PRESET"); out.presetWhat = edit ? String(edit.what) : heard(); out.presetSaves = !!edit && !!fp && edit.what === fp.device + " PRESET"; if (edit) renameEnd(false);
    // U2: a slot of return A clicked, then Delete: its chosen clip goes, the effect stays
    stFxHead(0, 0); frame1();
    const slot = hits.find((h) => h.click && /of return a/.test(h.tip || "") && /chosen/.test(h.tip || ""));
    out.slotFound = !!slot; if (slot) stPress(slot.x + (slot.w >> 1), slot.y + (slot.h >> 1));
    out.slotFocus = gridFocus && focusKind === "clip";
    key("Delete"); await wait(500); frame1();
    out.slotWords = heard(); out.effectStays = stripPlaces(0).length === n0; out.clipGone = (sclipOf(0, k0).locks || []).length === 0;
    if (!out.effectStays) { send("w_undo", 0); await wait(400); frame1(); }
    // the effect's title clicked, then Delete: the effect goes
    stFxHead(0, 0); key("Delete"); await wait(500); frame1();
    out.fxWords = heard(); out.effectGone = stripPlaces(0).length === n0 - 1;
    if (out.effectGone) { send("w_undo", 0); await wait(400); }
    if (out.clipGone) { send("w_undo", 0); await wait(400); }
    send("w_undo", 0); await wait(400);                                // (the lock it put, undone: the clip as found, never emptied whole: Z7, 348)
    if (was.head >= 0 && stripSt(0).clip !== was.head) { send("w_launch", sxT(0), was.head); await wait(300); }     // (return A's play head as found)
    seldev = ""; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = JSON.stringify(sclipOf(0, k0).locks || []) === locks0 && stripSt(0).clip === was.head;
    out.ok = out.clipUsed && out.headClicked && out.shownFx && out.presetSaves && out.slotFound && out.slotFocus && out.effectStays && out.clipGone && out.effectGone && out.leftAsFound;
    window.fdSelfTest.u23Result = out; console.log("A RETURN'S EFFECT CHOSEN BY ITS TITLE page check", JSON.stringify(out));
    return out;
  },
  // Z4 of BETA-18-REVIEW-4 (docs/M0-AUDIT.md 345): return A's effect carried along its own lane: its tag in return A's colour and no frame
  // of the hidden track; a track's device carried along the track's lane: the track's colour, as before. -> fdSelfTest.z4Result
  z4: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, m: { ...mouse }, tab: ui.tab, sx: scrollX };
    const hex = (c) => parseInt(String(c).slice(1), 16) | 0, col = (x, y) => { const d = pix(x * SS, y * SS, 1, 1).data; return (d[0] << 16) | (d[1] << 8) | d[2]; };
    const added = stripPlaces(0).length < 1;
    if (added) { send("w_stripfx", 0, 0, 1); await wait(400); }
    select(1, 0); frame1();
    const T = hex(tcol(sel.t)), A = hex(SCOL[0]);
    out.headPressed = stFxHead(0, 0); frame1();                       // return A's lane shown, its first effect chosen by its title
    carry = { label: "Z4", smove: 0 }; drag = { moved: true, r: {} }; mouse = { x: BWID + 120, y: TABY + 60 }; frame1();
    out.tagA = col(mouse.x + 10, mouse.y + 8) === A;
    out.noFrameT = col(BWID, TABY + 100) !== T && col(BWID + 1, TABY + 100) !== T;
    carry = null; drag = null;
    select(1, 0); ui.tab = 0; frame1();                                // a track: its first device carried along its lane
    const d0 = devRects.find((q) => q.x >= BWID && q.y >= TABY);
    if (d0) { carry = { label: "Z4", move: 0 }; drag = { moved: true, r: {} }; mouse = { x: d0.x + 4, y: d0.y + 30 }; frame1(); out.trackIns = insertAt(); out.tagT = col(mouse.x + 10, mouse.y + 8) === T || insertAt() < 0; carry = null; drag = null; }
    mouse = was.m; ui.tab = was.tab; scrollX = was.sx;
    if (added) { send("w_undo", 0); await wait(300); }
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = out.headPressed && out.tagA && out.noFrameT && !!d0 && out.tagT;
    window.fdSelfTest.z4Result = out; console.log("A RETURN'S EFFECT CARRIED ALONG ITS LANE page check", JSON.stringify(out));
    return out;
  },
  // Z5 of BETA-18-REVIEW-4 (docs/M0-AUDIT.md 346): in the arrangement, a lane's point chosen, then return A's effect's title pressed: Delete
  // takes the effect, the point kept; the point chosen again by a press on it: Delete takes the point, as before. -> fdSelfTest.z5Result
  z5: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange };
    const added = stripPlaces(0).length < 1;
    if (added) { send("w_stripfx", 0, 0, 1); await wait(400); }
    select(1, 0); setArrange(true); await wait(300); frame1();
    const t = 1, id = 0, at = 8, ln = () => laneOf(t, 0, id), pts = () => lanePts(t, ln()).length;      // (id: the mixer's LEVEL; its lane by number, 525)
    const fold0 = rowFold(t), lane0 = ln() >= 0 && alaneAt(t, ln()).show && !fold0;     // (its LEVEL lane hidden, as on a fresh page, its point is not drawn to be pressed: shown for the test, hidden again after, 476)
    if (!lane0) { send("w_arrview", t, 1, id, 1); if (fold0) send("w_arrview", t, 0, 0); }
    send("w_arrlane", t, 0, id, at, 0.5); await wait(400); frame1();
    const p0 = pts();
    const ptHit = () => hits.find((q) => q.start && /Drag to move it; double-click or Delete to take it out/.test(q.tip || ""));
    let h = ptHit();
    out.pointShown = !!h;
    if (h) stPress(h.x + 4, h.y + 4); else { (lastPick = "point", proj.selPt = { t, id: ln(), pos: at }); focusKind = "track"; }     // the point chosen (by a press on it where it is drawn)
    out.pointChosen = !!proj.selPt;
    const n0 = stripPlaces(0).length;
    out.headPressed = stFxHead(0, 0); frame1();       // then return A's effect chosen by its title
    key("Delete"); await wait(500); frame1();
    out.words = heard(); out.effectGone = stripPlaces(0).length === n0 - 1; out.pointKept = pts() === p0;
    if (out.effectGone) { send("w_undo", 0); await wait(400); }
    select(t, 0); frame1(); h = ptHit();
    if (h) stPress(h.x + 4, h.y + 4); else { (lastPick = "point", proj.selPt = { t, id: ln(), pos: at }); focusKind = "track"; }
    key("Delete"); await wait(400); frame1();
    out.pointWords = heard(); out.pointGone = pts() === p0 - 1;
    if (!out.pointGone) { send("w_arrlane", t, 1, id, at); await wait(300); }
    if (!lane0) { send("w_arrview", t, 1, id, 0); if (fold0) send("w_arrview", t, 0, 1); }
    proj.selPt = null; setArrange(was.arr); await wait(200);
    if (added) { send("w_undo", 0); await wait(300); }
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = out.pointShown && out.pointChosen && out.headPressed && out.effectGone && out.pointKept && out.pointGone;
    window.fdSelfTest.z5Result = out; console.log("DELETE AFTER A TITLE IN THE ARRANGEMENT page check", JSON.stringify(out));
    return out;
  },
  // P1 and P2 of the design session's list (docs/M0-AUDIT.md 358): Delete takes what was chosen last, wherever it was chosen. Ordinary first: a
  // note put in the CLIP tab, Delete: the note goes. Then a note put in, the timeline's point pressed in the CLIP tab's lane under the chosen
  // item, Delete: the point goes, the note stays. Then a device title pressed, the item right-clicked, DUPLICATE: Delete takes the new item,
  // the device stays. -> fdSelfTest.p12Result
  p12: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const rclick = (h) => { const r = cv.getBoundingClientRect(), x = h.x + (h.w >> 1), y = h.y + (h.h >> 1); cv.dispatchEvent(new MouseEvent("contextmenu", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 2, bubbles: true })); frame1(); };
    const row = (label) => { frame1(); const it = menu && menu.items.find((i) => i.label === label); return it ? hits.filter((q) => q.click && q.tip === (it.tip || it.label)).pop() : null; };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, lanes: [...(ui.lanes || [])], dev: seldev, sx: scrollX };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, shownN = () => clipOf(model, t, sel.c).notes.length, items = () => arrParse()[t].length, pts = () => lanePts(t, laneOf(t, 0, 0)).length, owns = () => model.tracks[t].clips.filter((q) => q.i >= 16).length;
    const itemHit = () => { frame1(); return hits.filter((q) => q.menu && q.y < TABY && /Delete takes it out/.test(q.tip || "") && (q.tip || "").includes(" of " + names[t] + ",") && (q.tip || "").includes(", " + posWords(96) + " for ")).pop(); };
    select(t, 0); setArrange(true); await wait(300);
    const ib = items(), pb = pts(), ob = owns(), cn0 = clipOf(model, t, 0).notes.length;
    send("w_arrlay", t, 96, 16, 0, 0); send("w_arrlane", t, 0, 0, 100, 0.5); await wait(400);     // (bar 7, past the project's own items)
    const item = itemHit();
    out.itemShown = !!item;
    if (item) mid(item);
    out.itemChosen = !!arrChosen();
    ui.tab = 1; await wait(400); frame1();
    const lab = hits.find((q) => /^Lane 1 shows/.test(q.tip || ""));
    if (lab) { mid(lab); const r = row(TLN[0]); out.laneRow = !!r; if (r) mid(r); }
    await wait(300); frame1();
    const gridOf = () => { frame1(); return hits.filter((q) => q.y >= TABY && q.start && "cursor" in q && q.w > 100 && q.h > 30).sort((a, b) => b.w * b.h - a.w * a.h)[0]; };
    let grid = gridOf();
    out.gridShown = !!grid;
    // the ordinary case: a note put in by a press, Delete: it goes (the first edit makes the item's clip its own, as ever)
    if (grid) stPress(grid.x + 5, grid.y + 5);         // (a first note: the item's clip becomes its own, the chosen note left on the clip it was)
    await wait(400); grid = gridOf();
    const n0 = shownN();
    if (grid) stPress(grid.x + 35, grid.y + 5);
    await wait(400);
    out.notePut = shownN() === n0 + 1;
    key("Delete"); await wait(400);
    out.noteDeleted = shownN() === n0;
    // P1: a note put in, then the point pressed in the CLIP tab's lane: Delete takes the point, not the note
    grid = gridOf();
    if (grid) stPress(grid.x + 65, grid.y + 5);
    await wait(400); frame1();
    out.notePut2 = shownN() === n0 + 1;
    const pt = hits.find((q) => q.start && q.y >= TABY && /Drag to move it; double-click or Delete to take it out/.test(q.tip || ""));
    out.pointShown = !!pt;
    if (pt) stPress(pt.x + 4, pt.y + 4);
    key("Delete"); await wait(400); frame1();
    out.p1PointGone = pts() === pb; out.p1NoteKept = shownN() === n0 + 1; out.p1Words = heard().slice(0, 60);
    // P2: a device title pressed, then DUPLICATE from the item's right-click: Delete takes the new item, not the device
    ui.tab = 0; await wait(300); frame1(); frame1();
    let head = devRects.find((q) => q.kind === "sound");
    if (head && head.x + 40 > FW) { scrollX = Math.max(0, head.x - BWID + scrollX - 6); frame1(); frame1(); head = devRects.find((q) => q.kind === "sound"); }     // (the instrument brought into sight, as a person scrolls the lane)
    if (head) stPress(head.x + 20, head.y + 3);
    const dev = seldev; out.deviceChosen = dev === "sound";
    const devs = JSON.stringify((model.tracks[t].devices || []).map((d) => d.id));
    const item2 = itemHit();
    if (item2) { rclick(item2); const r = row("DUPLICATE"); out.dupRow = !!r; if (r) mid(r); }
    await wait(400);
    out.duplicated = items() === ib + 2;
    key("Delete"); await wait(400);
    out.p2ItemGone = items() === ib + 1; out.p2DeviceKept = JSON.stringify((model.tracks[t].devices || []).map((d) => d.id)) === devs && tr(t).type === 0; out.p2Words = heard().slice(0, 60);
    // put back by undo, step by step, until the track's timeline, lane, own clips and clip 0 are as they were
    for (let k = 0; k < 16 && (items() !== ib || pts() !== pb || owns() !== ob || tr(t).type !== 0); k++) { send("w_undo", 0); await wait(300); }
    proj.ownTo = null;      // (the item made its own is undone: its redirect is the page's own memory, let go as the test found it)
    ui.lanes = was.lanes; ui.tab = was.tab; seldev = was.dev; scrollX = was.sx; setArrange(was.arr); await wait(200);
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = items() === ib && pts() === pb && owns() === ob && clipOf(model, t, 0).notes.length === cn0 && tr(t).type === 0;
    out.ok = out.itemChosen && out.notePut && out.noteDeleted && out.notePut2 && out.p1PointGone && out.p1NoteKept && out.deviceChosen && out.duplicated && out.p2ItemGone && out.p2DeviceKept && out.leftAsFound;
    window.fdSelfTest.p12Result = out; console.log("DELETE TAKES WHAT WAS CHOSEN LAST page check", JSON.stringify(out));
    return out;
  },
  // Z6 of BETA-18-REVIEW-4 (docs/M0-AUDIT.md 347): a return's clip past the eight rows asks no rows while MST hides the returns, and does
  // while it shows them, as before; TAKE EMPTY ROWS AWAY with return A's chosen slot empty there: the rows put away, as said. -> fdSelfTest.z6Result
  z6: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, strips: ui.strips, rows: ui.rows, k0: sselOf(0) };
    const used = () => { let u = 0; for (let t = 0; t < 8; t++) u |= tr(t).used; return u; };
    const free = [...Array(16).keys()].find((k) => k >= 11 && !(used() >> k & 1) && !(tr(sxT(0)).used >> k & 1) && !(tr(sxT(1)).used >> k & 1) && !(tr(sxT(2)).used >> k & 1));
    out.row = free;
    if (free !== undefined && !(used() >> NROW)) {
      select(1, 0); frame1();
      send("w_sclip", 0, 2, free); send("w_slock", 0, 2, 16, 1, 0.6); await wait(400); frame1();       // return A: its clip in row free + 1 chosen, a lock on it
      ui.strips = false; frame1();
      out.hiddenRows = rowsWanted(); out.hiddenOk = out.hiddenRows === NROW;
      ui.strips = true; frame1();
      out.shownRows = rowsWanted(); out.shownOk = out.shownRows === free + 1;
      send("w_clipop", sxT(0), free, 0); await wait(300); frame1();         // (its clip emptied again)
      selectStrip(0); await wait(300); frame1();                              // return A shown, its chosen slot that empty one
      out.wantBefore = rowsWanted();
      sceneMenu(0);                                                           // (a scene's right-click list, where the row is)
      const q = menu && menu.items.find((r) => r.label === "TAKE EMPTY ROWS AWAY"); menu = null;
      if (q) q.pick();
      await wait(300); frame1();
      out.picked = !!q; out.words = heard(); out.rowsAfter = rowsWanted(); out.putAway = out.rowsAfter === NROW && /PUT AWAY/.test(out.words);
    }
    ui.strips = was.strips; ui.rows = was.rows; selectStrip(0, was.k0); await wait(200);
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = free !== undefined && out.hiddenOk && out.shownOk && out.picked && out.putAway;
    window.fdSelfTest.z6Result = out; console.log("ROWS AND THE RETURNS page check", JSON.stringify(out));
    return out;
  },
  // Z3 of BETA-18-REVIEW-4 (docs/M0-AUDIT.md 344): the wait for a kit's take-off is its own. The engine out of reach answers it at once,
  // and nothing says "HAS ITS OWN PADS AGAIN" after; another command's refusal arriving meanwhile does not end it, so the take-off's
  // answer is still said. The page is left as found. -> fdSelfTest.z3Result
  z3: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const was = { t: sel.t, c: sel.c, bopen: ui.bopen, bcat: ui.bcat, bsel };
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    out.kitTrack = kt;
    if (kt !== undefined) {
      const pads = () => JSON.stringify(model.tracks[kt].devices.filter((d) => d.role === "pad")), own = pads();
      const base = kitOf(model, kt, "Z3KIT"), it = { kind: "kit", label: "Z3KIT", kit: async () => ({ name: "Z3KIT", text: base.text.replace(/"name":"[^"]*"/, '"name":"Z3KIT"'), sounds: [] }) };
      ui.bopen = true; ui.bcat = "KITS"; select(kt, 0); bsel = it.kind + it.label; frame1();
      await kitTryOn(it); await wait(500);
      out.trial1 = !!proj.kitTry;
      const h = node.port.onmessage;                    // the engine out of reach: every command answered at once, as remote.js does
      node.port.postMessage = (m) => { if (m && m.k) h(fakeNo(m, FD_E_NO_ENGINE, "The engine is not connected. Nothing was changed")); };
      kitTryCancel();
      delete node.port.postMessage;
      out.outWords = heard(); out.outCleared = proj.kitBack === null;
      out.outSaid = /NOT CONNECTED/.test(out.outWords) && !/HAS ITS OWN PADS AGAIN/.test(out.outWords);
      proj.kitBack = null; send("w_play", 0); await wait(200);
      for (let i = 0; i < 3 && pads() !== own; i++) { send("w_undo", 0); await wait(300); }      // (the kit the engine kept, undone)
      out.back1 = pads() === own;
      select(kt, 0); bsel = it.kind + it.label; frame1();
      await kitTryOn(it); await wait(500);
      out.trial2 = !!proj.kitTry;
      send("w_stripfx", 5, 0, 1);                       // another command, refused ("No such strip"), its answer on the way as the take-off is sent
      kitTryCancel(); await wait(900); frame1();
      out.otherWords = heard(); out.otherSaid = /HAS ITS OWN PADS AGAIN/.test(out.otherWords); out.back2 = pads() === own;
      if (!out.back2) for (let i = 0; i < 3 && pads() !== own; i++) { send("w_undo", 0); await wait(300); }
    }
    bsel = was.bsel; ui.bopen = was.bopen; ui.bcat = was.bcat; select(was.t, was.c); frame1();
    out.ok = kt !== undefined && out.trial1 && out.outCleared && out.outSaid && out.back1 && out.trial2 && out.otherSaid && out.back2;
    window.fdSelfTest.z3Result = out; console.log("KIT TAKE-OFF WAIT page check", JSON.stringify(out));
    return out;
  },
  // Cmd+C and Cmd+V go by what was chosen last (the design session's (a) after 358: docs/M0-AUDIT.md 361). Ordinary first, as today: a clip's
  // slot pressed, Cmd+C, an empty slot pressed, Cmd+V; a step chosen by its number, Cmd+C, another chosen, Cmd+V; the instrument's title
  // pressed, Cmd+C, Cmd+V; an item pressed on the timeline, Cmd+C, Cmd+V. Then the instrument's title pressed, the item right-clicked and
  // DUPLICATE (or COPY) chosen: Cmd+C copies the item, Cmd+V pastes the item, the instrument is left alone. -> fdSelfTest.p13Result
  p13: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), cmdK = (k) => key(k, { metaKey: true }), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const rclick = (h) => { const r = cv.getBoundingClientRect(), x = h.x + (h.w >> 1), y = h.y + (h.h >> 1); cv.dispatchEvent(new MouseEvent("contextmenu", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 2, bubbles: true })); frame1(); };
    const row = (label) => { frame1(); const it = menu && menu.items.find((i) => i.label === label); return it ? hits.filter((q) => q.click && q.tip === (it.tip || it.label)).pop() : null; };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, dev: seldev, sx: scrollX, cb: clipboard, ac: proj.arrCopy };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, used = () => tr(t).used | madeOf(t), devs = () => JSON.stringify((model.tracks[t].devices || []).map(({ id, ...d }) => d)), clip0 = () => JSON.stringify(clipOf(model, t, 0));
    const items = () => arrParse()[t].length, empty = [...Array(8).keys()].find((k) => k > 0 && !(used() >> k & 1));
    setArrange(false); ui.tab = 0; select(t, 0); frame1();
    const d0 = devs(), c0 = clip0(), u0 = used();
    // 1. a clip's slot
    { const sl = (k) => ({ x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) });
      let p = sl(0); stPress(p.x, p.y); cmdK("c"); out.slotCopied = !!clipboard && clipboard.kind === "clip";
      p = sl(empty); stPress(p.x, p.y); cmdK("v"); await wait(500); frame1();
      out.slotWords = heard().slice(0, 60); out.slotPasted = (used() >> empty & 1) === 1;
      for (let i = 0; i < 4 && used() !== u0; i++) { send("w_undo", 0); await wait(300); } }
    // 2. steps chosen by their numbers
    { select(t, 0); ui.tab = 0; frame1(); frame1();
      const tab = (s) => { frame1(); return hits.find((q) => new RegExp("^Choose step " + s + " to lock").test(q.tip || "")); };
      let h = tab(1); if (h) mid(h); cmdK("c"); out.stepCopied = /^COPIED STEP 1/.test(heard());
      h = tab(5); if (h) mid(h); cmdK("v"); await wait(400); frame1();
      out.stepWords = heard().slice(0, 50); out.stepPasted = /^PASTED ONE STEP AT STEP 5/.test(out.stepWords);
      lockNone(); for (let i = 0; i < 4 && clip0() !== c0; i++) { send("w_undo", 0); await wait(300); } }
    // 3. the instrument, by its title
    const title = () => { frame1(); let hd = devRects.find((q) => q.kind === "sound"); if (hd && hd.x + 40 > FW) { scrollX = Math.max(0, hd.x - BWID + scrollX - 6); frame1(); frame1(); hd = devRects.find((q) => q.kind === "sound"); } if (hd) stPress(hd.x + 20, hd.y + 3); return seldev === "sound"; };
    out.devChosen = title(); cmdK("c"); await wait(200); out.devCopied = !!clipboard && clipboard.kind === "device";
    cmdK("v"); await wait(500); frame1(); out.devWords = heard().slice(0, 50); out.devPasted = /^PASTED/.test(out.devWords);
    for (let i = 0; i < 4 && devs() !== d0; i++) { send("w_undo", 0); await wait(300); }
    const devCb = clipboard;
    // 4. a timeline item pressed
    setArrange(true); await wait(300);
    const ib = items();
    send("w_arrlay", t, 96, 16, 0, 0); await wait(400);
    const itemHit = () => { frame1(); return hits.filter((q) => q.menu && q.y < TABY && /Delete takes it out/.test(q.tip || "") && (q.tip || "").includes(" of " + names[t] + ",") && (q.tip || "").includes(", " + posWords(96) + " for ")).pop(); };
    let it = itemHit(); if (it) mid(it);
    cmdK("c"); out.itemCopied = !!proj.arrCopy && /IS COPIED/.test(heard());
    cmdK("v"); await wait(500);
    out.itemPasted = items() === ib + 2;
    for (let i = 0; i < 3 && items() > ib + 1; i++) { send("w_undo", 0); await wait(300); }
    // 5. the instrument's title, then the item chosen from its list: the keys take the item
    ui.tab = 0; proj.arrCopy = null; frame1();
    out.devChosen2 = title(); clipboard = devCb;
    it = itemHit(); if (it) { rclick(it); const r = row("DUPLICATE"); out.dupRow = !!r; if (r) mid(r); }
    await wait(400); const ia = items();
    cmdK("c"); await wait(200); out.newWordsC = heard().slice(0, 50);
    out.newCopied = !!proj.arrCopy && /IS COPIED/.test(out.newWordsC) && clipboard === devCb;
    cmdK("v"); await wait(500); frame1(); out.newWordsV = heard().slice(0, 50);
    out.newPasted = items() === ia + 1 && devs() === d0;
    // .. and COPY from the item's list, then Cmd+V
    proj.arrCopy = null; out.devChosen3 = title();
    it = itemHit(); if (it) { rclick(it); const r = row("COPY"); if (r) mid(r); }
    const ib2 = items();
    cmdK("v"); await wait(500); frame1();
    out.copyWordsV = heard().slice(0, 50); out.copyRowPasted = /IS PASTED AT/.test(out.copyWordsV) && devs() === d0 && items() >= ib2;     // (at the playhead, over what the last paste laid there)
    // put back
    for (let i = 0; i < 8 && (items() !== ib || devs() !== d0); i++) { send("w_undo", 0); await wait(300); }
    clipboard = was.cb; proj.arrCopy = was.ac; ui.tab = was.tab; seldev = was.dev; scrollX = was.sx; setArrange(was.arr); await wait(200);
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = items() === ib && devs() === d0 && used() === u0 && clip0() === c0;
    out.ok = out.slotCopied && out.slotPasted && out.stepCopied && out.stepPasted && out.devChosen && out.devCopied && out.devPasted && out.itemCopied && out.itemPasted
      && out.devChosen2 && out.newCopied && out.newPasted && out.copyRowPasted && out.leftAsFound;
    window.fdSelfTest.p13Result = out; console.log("CMD+C AND CMD+V TAKE WHAT WAS CHOSEN LAST page check", JSON.stringify(out));
    return out;
  },
  // The first note put in under a chosen timeline item is the chosen note (the design session's (b), docs/M0-AUDIT.md 362). Ordinary first:
  // in the session, a note put in by a press, Delete: it goes. Then an item chosen on the timeline, its notes shown, one note put in by a press
  // (which makes the item's clip its own), Delete: that note goes. -> fdSelfTest.p14Result
  p14: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, shownN = () => clipOf(model, t, sel.c).notes.length, items = () => arrParse()[t].length, owns = () => model.tracks[t].clips.filter((q) => q.i >= 16).length;
    const gridOf = () => { frame1(); return hits.filter((q) => q.y >= TABY && q.start && "cursor" in q && q.w > 100 && q.h > 30).sort((a, b) => b.w * b.h - a.w * a.h)[0]; };
    setArrange(false); select(t, 0); ui.tab = 1; await wait(500);
    const c0 = JSON.stringify(clipOf(model, t, 0));
    // the ordinary case
    let n0 = shownN(), grid = gridOf();
    if (grid) stPress(grid.x + 35, grid.y + 5);
    await wait(400); out.putS = shownN() === n0 + 1;
    key("Delete"); await wait(400); out.goneS = shownN() === n0;
    // under a chosen item
    setArrange(true); await wait(300);
    const ib = items(), ob = owns();
    send("w_arrlay", t, 96, 16, 0, 0); await wait(400); frame1();
    const it = hits.filter((q) => q.menu && q.y < TABY && /Delete takes it out/.test(q.tip || "") && (q.tip || "").includes(" of " + names[t] + ",") && (q.tip || "").includes(", " + posWords(96) + " for ")).pop();
    if (it) mid(it);
    out.itemChosen = !!arrChosen(); ui.tab = 1; await wait(500);
    n0 = shownN(); grid = gridOf();
    if (grid) stPress(grid.x + 35, grid.y + 5);
    await wait(500); frame1();
    out.ownMade = owns() === ob + 1; out.putI = shownN() === n0 + 1; out.chosenI = !!proj.selNote && proj.selNote.t === t && proj.selNote.c === sel.c;
    key("Delete"); await wait(400); frame1();
    out.goneI = shownN() === n0;
    for (let k = 0; k < 8 && (items() !== ib || owns() !== ob); k++) { send("w_undo", 0); await wait(300); }
    proj.ownTo = null;      // (as p12)
    ui.tab = was.tab; setArrange(was.arr); await wait(200); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = items() === ib && owns() === ob && JSON.stringify(clipOf(model, t, 0)) === c0;
    out.ok = out.putS && out.goneS && out.itemChosen && out.ownMade && out.putI && out.chosenI && out.goneI && out.leftAsFound;
    window.fdSelfTest.p14Result = out; console.log("THE FIRST NOTE UNDER A CHOSEN ITEM page check", JSON.stringify(out));
    return out;
  },
  // An undo or redo that takes away or brings back a timeline item leaves the page's `ownTo` true to the project (docs/M0-AUDIT.md 367, found
  // in 362). Ordinary first: an item laid, chosen, a note put in under it: the item is its own, with the note. Then undone until the item is
  // gone, the same item laid again at the same bar, a note: the item is its own again, the note in its own clip (before: the note went to the
  // emptied own slot and the item stayed linked). Then one undo and one redo, a note: it goes into the item's own clip, no other made.
  // The page's `ownTo` is not reset by the test. -> fdSelfTest.own367Result
  own367: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, AT = 96, items = () => arrParse()[t].length, owns = () => model.tracks[t].clips.filter((q) => q.i >= 16).length, itemAt = () => arrParse()[t].find((i) => i.at === AT);
    const gridOf = () => { frame1(); return hits.filter((q) => q.y >= TABY && q.start && "cursor" in q && q.w > 100 && q.h > 30).sort((a, b) => b.w * b.h - a.w * a.h)[0]; };
    const choose = async () => { ui.tab = 0; frame1(); const h = hits.filter((q) => q.menu && q.y < TABY && /Delete takes it out/.test(q.tip || "") && (q.tip || "").includes(" of " + names[t] + ",") && (q.tip || "").includes(", " + posWords(AT) + " for ")).pop(); if (h) mid(h); ui.tab = 1; await wait(500); return !!arrChosen(); };
    const putAt = async (dx) => { const g = gridOf(); if (g) stPress(g.x + dx, g.y + 5); await wait(500); frame1(); };
    const ownNotes = () => { const it = itemAt(); return it && it.own ? clipOf(model, t, it.clip).notes.length : -1; };
    setArrange(false); select(t, 0); await wait(300);
    const c0 = JSON.stringify(clipOf(model, t, 0)), n0 = clipOf(model, t, 0).notes.length;
    setArrange(true); await wait(300);
    const ib = items(), ob = owns();
    // the ordinary case
    send("w_arrlay", t, AT, 16, 0, 0); await wait(400);
    out.chosen1 = await choose();
    await putAt(35);
    out.own1 = ownNotes() === n0 + 1 && owns() === ob + 1;
    // undone until the item is gone, then laid again at the same bar
    for (let k = 0; k < 8 && (items() !== ib || owns() !== ob); k++) { send("w_undo", 0); await wait(300); }
    out.undone = items() === ib && owns() === ob;
    send("w_arrlay", t, AT, 16, 0, 0); await wait(400);
    out.chosen2 = await choose();
    await putAt(35);
    out.ownAgain = ownNotes() === n0 + 1 && owns() === ob + 1;
    out.sessionSame = JSON.stringify(clipOf(model, t, 0)) === c0;
    // one undo (the note and the item's own clip), one redo (both back): a note goes into the item's own clip
    send("w_undo", 0); await wait(400); out.linkedAgain = !!itemAt() && !itemAt().own;
    send("w_undo", 1); await wait(400); frame1(); out.ownBack = ownNotes() === n0 + 1;
    await choose(); await putAt(60);
    out.redoNote = ownNotes() === n0 + 2 && owns() === ob + 1 && JSON.stringify(clipOf(model, t, 0)) === c0;
    for (let k = 0; k < 10 && (items() !== ib || owns() !== ob); k++) { send("w_undo", 0); await wait(300); }
    ui.tab = was.tab; setArrange(was.arr); await wait(200); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = items() === ib && owns() === ob && JSON.stringify(clipOf(model, t, 0)) === c0;
    out.ok = out.chosen1 && out.own1 && out.undone && out.chosen2 && out.ownAgain && out.sessionSame && out.linkedAgain && out.ownBack && out.redoNote && out.leftAsFound;
    window.fdSelfTest.own367Result = out; console.log("OWNTO AFTER AN UNDO page check", JSON.stringify(out));
    return out;
  },
  // Item 4 of docs/PAGE-CLIPS-SPEC.md, the length (docs/M0-AUDIT.md 363): LENGTH is the clip's end. Ordinary first: a new clip made by a
  // double-click on an empty slot, LENGTH "+" three times: 32, 48, 64. Then "-" from 64: 48, and again: 32 (it stuck at 48 before); one
  // Cmd+Z: 48 again. A loop of page 2 alone, "-" from 4 pages: 3 pages, the loop kept. Page 4 alone, "-": the new last page loops. 40 steps,
  // "-": 24. A loop that does not reach the end: the number dragged moves in whole pages. A return's clip: "+" and "-". The steps on a page
  // taken away come back with it. Each LENGTH press by the pointer; loops set up by command. -> fdSelfTest.len4Result
  len4: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, s0: sselOf(0), strips: ui.strips };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.strips = true; ui.tab = 0;
    const t = 1, used = () => tr(t).used | madeOf(t), k = [...Array(8).keys()].find((q) => q > 0 && !(used() >> q & 1)), u0 = used();
    const Q = () => clipOf(model, t, k), span = () => { const q = Q(); return [q.la | 0, q.len | 0, q.pages | 0]; };
    const btn = (re) => { frame1(); return hits.find((h) => h.y >= TABY && re.test(h.tip || "")); };
    const shown = () => { const h = btn(/^Length \d+ steps/); return h ? +/^Length (\d+)/.exec(h.tip)[1] : -1; };
    const press = async (re) => { const h = btn(re); if (h) mid(h); await wait(350); frame1(); return !!h; };
    const minus = () => press(/^A page shorter/), plus = () => press(/^A page longer/);
    // a new clip, by a double-click on its slot
    const sl = { x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) };
    stPress(sl.x, sl.y); stPress(sl.x, sl.y); await wait(500); frame1();
    out.made = (used() >> k & 1) === 1 && ui.tab === 1 && sel.c === k;
    out.start = shown();
    await plus(); out.p32 = shown() === 32; await plus(); await plus(); out.p64 = shown() === 64 && span().join() === "0,64,4";
    // the stuck case
    await minus(); out.m48 = shown() === 48 && span().join() === "0,48,3";
    await minus(); out.m32 = shown() === 32 && span().join() === "0,32,2"; out.words32 = heard();
    key("z", { metaKey: true }); await wait(500); frame1(); out.undo48 = shown() === 48;
    // steps on a page taken away come back with it
    send("w_clipspan", t, k, 0, 64, 4); await wait(300); send("w_toggle", t, k, 52, 60); await wait(300); frame1();
    const n52 = () => Q().notes.filter((q) => q[0] === 52).length;
    await minus(); out.hidden = n52() === 1 && shown() === 48; await plus(); out.back = n52() === 1 && shown() === 64;
    // a loop of page 2 alone: kept
    send("w_clipspan", t, k, 1, 16, 4); await wait(300);
    await minus(); out.loopKept = span().join() === "1,16,3" && shown() === 48;
    // page 4 alone: the new last page loops, its last page's length kept
    send("w_clipspan", t, k, 3, 16, 4); await wait(300);
    await minus(); out.lastLoops = span().join() === "2,16,3";
    // 40 steps, the loop the whole of it: "-" gives 24
    send("w_clipspan", t, k, 0, 40, 3); await wait(300); frame1(); out.at40 = shown() === 40;
    await minus(); out.m24 = shown() === 24 && span().join() === "0,24,2";
    // the loop not reaching the end: the number dragged moves in whole pages
    send("w_clipspan", t, k, 0, 16, 4); await wait(300); frame1();
    { const h = btn(/^Length \d+ steps/); if (h) { const x = h.x + (h.w >> 1), y = h.y + (h.h >> 1); ev("pointermove", x, y); ev("pointerdown", x, y); ev("pointermove", x, y + 4); ev("pointermove", x, y + 4); ev("pointerup", x, y + 4); }
      await wait(400); frame1(); out.dragPage = shown() === 48 && span().join() === "0,16,3"; out.dragWords = heard(); }
    // a return's clip: its slot pressed, "+" and "-"
    { const rs = { x: 8 * CW + TOPX + (CW >> 1) + 10, y: rowY(5) + (ROW >> 1) }; stPress(rs.x, rs.y); stPress(rs.x, rs.y); await wait(500); frame1();
      const SQ = () => { const q = clipOf(model, -1, 5); return [q.la | 0, q.len | 0, q.pages | 0].join(); };
      out.retShown = showMaster && strip === 0 && ui.tab === 1;
      await plus(); await plus(); out.ret48 = SQ() === "0,48,3"; await minus(); out.ret32 = SQ() === "0,32,2";
      send("w_clipop", -1, 5, 0); await wait(400); }
    // put back
    send("w_clipop", t, k, 0); await wait(400);     // (the test's clip taken out: more steps than the engine's twelve of undo were made)
    send("w_sclip", 0, 2, was.s0); await wait(200);
    ui.tab = was.tab; ui.strips = was.strips; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = used() === u0;
    out.ok = out.made && out.p32 && out.p64 && out.m48 && out.m32 && out.undo48 && out.hidden && out.back && out.loopKept && out.lastLoops && out.at40 && out.m24 && out.dragPage
      && out.retShown && out.ret48 && out.ret32 && out.leftAsFound;
    window.fdSelfTest.len4Result = out; console.log("A CLIP'S LENGTH page check", JSON.stringify(out));
    return out;
  },
  // Item 4 of docs/PAGE-CLIPS-SPEC.md, the loop on the ruler (docs/M0-AUDIT.md 364). Ordinary first: LENGTH "+" still adds a page. Then a
  // clip of 4 pages: the end mark dragged to the page-3 line: the loop pages 1 to 3, the clip still 4 pages, one Cmd+Z puts it back; with
  // Shift, to step 44; the start mark to page 2: steps 17 to 44; the end mark past the last page: the clip 5 pages long. Each mark by the
  // pointer; the words at each let-go. -> fdSelfTest.loop4Result
  loop4: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const ev = (type, x, y, shift = false) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, shiftKey: shift })); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, bopen: ui.bopen };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; ui.bopen = false;     // (the browser shut: the four pages of steps in sight, the end mark with them)
    draw(performance.now()); draw(performance.now());
    const t = 1, used = () => tr(t).used | madeOf(t), k = [...Array(8).keys()].find((q) => q > 0 && !(used() >> q & 1)), u0 = used();
    const span = () => { const q = clipOf(model, t, k); return [q.la | 0, q.len | 0, q.pages | 0].join(); };
    const btn = (re) => { frame1(); return hits.find((h) => h.y >= TABY && re.test(h.tip || "")); };
    const sl = { x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) };
    stPress(sl.x, sl.y); stPress(sl.x, sl.y); await wait(500); frame1();
    const plus = async () => { const h = btn(/^A page longer/); if (h) mid(h); await wait(350); };
    await plus(); out.plus = span() === "0,32,2";
    await plus(); out.three = span() === "0,48,3";     // (three pages: all of them in sight at the page's narrowest, with the browser shut)
    const mark = (re) => btn(re);
    // shift "mid": the press begins without it and Shift goes down part-way, by its key, as a person presses it to fine-step (S3)
    const dragTo = async (h, x, shift = false) => { const mid1 = shift === "mid", s0 = shift === true, x0 = h.x + (h.w >> 1), y = h.y + (h.h >> 1), xm = Math.round((x0 + x) / 2);
      ev("pointermove", x0, y, s0); ev("pointerdown", x0, y, s0); ev("pointermove", x0 + (x > x0 ? 3 : -3), y, s0); if (mid1) { ev("pointermove", xm, y); key("Shift", { shiftKey: true }); ev("pointermove", xm, y, true); }
      ev("pointermove", x, y, !!shift); ev("pointermove", x, y, !!shift); ev("pointerup", x, y, !!shift); if (mid1) dispatchEvent(new KeyboardEvent("keyup", { key: "Shift", bubbles: true })); await wait(400); frame1(); };
    const sm = mark(/^The loop's start: step 1\./), em = mark(/^The loop's end: step 48\./);
    out.marks = !!sm && !!em && sm.w >= 9 && em.w >= 9 && sm.cursor === "ew-resize" && em.cursor === "ew-resize";
    if (sm && em) {
      const xs = (st) => Math.round(sm.x + (sm.w >> 1) + (em.x - sm.x) * st / 48);      // (the two marks 48 steps apart)
      await dragTo(em, xs(32)); out.end32 = span() === "0,32,3"; out.w32 = heard();
      key("z", { metaKey: true }); await wait(500); frame1(); out.undo = span() === "0,48,3";
      await dragTo(mark(/^The loop's end: step 48\./), xs(28), "mid"); out.end28 = span() === "0,28,3"; out.w28 = heard();
      key("z", { metaKey: true }); await wait(500); frame1(); out.shiftOneUndo = span() === "0,48,3";      // (one press to let-go, Shift pressed part-way: one step of undo, S3)
      key("z", { metaKey: true, shiftKey: true }); await wait(500); frame1(); out.shiftRedo = span() === "0,28,3";
      await dragTo(mark(/^The loop's start: step 1\./), xs(16)); out.start2 = span() === "1,12,3"; out.w17 = heard();
      key("z", { metaKey: true }); await wait(400); key("z", { metaKey: true }); await wait(500); frame1();
      out.undo2 = span() === "0,48,3";
      const mh = btn(/^A page shorter/); if (mh) mid(mh); await wait(400); frame1();
      out.two = span() === "0,32,2";
      await wait(300); frame1();
      const em2 = mark(/^The loop's end: step 32\./), sm2 = mark(/^The loop's start: step 1\./);     // (two pages: the steps drawn wider)
      out.marks2 = !!em2 && !!sm2;
      if (em2 && sm2) await dragTo(em2, Math.round(em2.x + (em2.w >> 1) + (em2.x - sm2.x) * 16 / 32));     // (the pointer a page past the last: past the page's right edge when the steps fill its width, which a held pointer can reach only where there is room; asked of the design session, audit 364)
      out.longer = span() === "0,48,3"; out.w48 = heard();
    }
    send("w_clipop", t, k, 0); await wait(400);     // (the test's clip taken out: more steps than the engine's twelve of undo were made)
    ui.tab = was.tab; ui.bopen = was.bopen; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = used() === u0;
    out.ok = out.plus && out.three && out.marks && out.end32 && /^LOOP: PAGES 1 TO 2\./.test(out.w32) && out.undo && out.end28 && /^LOOP: STEPS 1 TO 28\./.test(out.w28) && out.shiftOneUndo && out.shiftRedo
      && out.start2 && /^LOOP: STEPS 17 TO 28\./.test(out.w17) && out.undo2 && out.two && out.longer && /3 PAGES\./.test(out.w48) && out.leftAsFound;
    window.fdSelfTest.loop4Result = out; console.log("THE LOOP ON THE RULER page check", JSON.stringify(out));
    return out;
  },
  // A loop mark held at an edge of the note grid's ruler (docs/M0-AUDIT.md 368, after 364's rule 8, the design session's (b)). Ordinary first:
  // on a 3-page clip the end mark dragged to the page-2 line and held there: nothing added, the loop pages 1 to 2. Then the end mark held past
  // the grid's right edge, the clip's last page in sight: a page every half second, the loop's end with it, the words each time; one Cmd+Z
  // takes the whole let-go back. Held on to sixteen pages: the roll pans right as the last page goes out of sight, nothing past sixteen, the
  // words of sixteen said once; the grid never narrower but where a page was added. The end mark held at the left edge: the roll pans left,
  // the mark with the pointer. The start mark held at each edge: the roll pans, no page added. The page's frames drawn by the test while held.
  // -> fdSelfTest.edge368Result
  edge368: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, bopen: ui.bopen };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; ui.bopen = false;
    draw(performance.now()); draw(performance.now());
    const t = 1, used = () => tr(t).used | madeOf(t), k = [...Array(8).keys()].find((q) => q > 0 && !(used() >> q & 1)), u0 = used();
    const Q = () => clipOf(model, t, k), span = () => { const q = Q(); return [q.la | 0, q.len | 0, q.pages | 0].join(); };
    const btn = (re) => { frame1(); return hits.find((h) => h.y >= TABY && re.test(h.tip || "")); };
    const gridOf = () => { frame1(); return hits.filter((q) => q.y >= TABY && q.start && "cursor" in q && q.w > 100 && q.h > 30).sort((a, b) => b.w * b.h - a.w * a.h)[0]; };
    const geo = () => (typeof loopGeo === "undefined" || !loopGeo ? { sx: -1, cw: -1, vlen: -1 } : { ...loopGeo });
    const sl = { x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) };
    stPress(sl.x, sl.y); stPress(sl.x, sl.y); await wait(500); frame1();
    const plus = async () => { const h = btn(/^A page longer/); if (h) mid(h); await wait(350); };
    await plus(); await plus(); out.three = span() === "0,48,3";
    let narrower = false;
    // press a mark, move it past the drag distance, take it to x and hold it there for ms, the page drawn each 100 ms; let go
    const hold = async (h, x, ms, then) => {
      const x0 = h.x + (h.w >> 1), y = h.y + (h.h >> 1);
      ev("pointermove", x0, y); ev("pointerdown", x0, y); ev("pointermove", x0 + (x > x0 ? 3 : -3), y); ev("pointermove", x, y);
      let g0 = geo();
      for (let i = 0; i < ms / 100; i++) { frame1(); const g = geo(); if (g.vlen === g0.vlen && g.cw < g0.cw) narrower = true; g0 = g; if (then) then(i); await wait(100); }
      ev("pointerup", x, y); await wait(400); frame1();
    };
    const g = gridOf(), right = g ? g.x + g.w + 3 : 0, left = g ? g.x - 3 : 0;
    // the ordinary case: held inside, nothing added
    let em = btn(/^The loop's end: step 48\./), sm = btn(/^The loop's start: step 1\./);
    out.marks = !!em && !!sm && !!g;
    if (out.marks) {
      await hold(em, Math.round(sm.x + (sm.w >> 1) + (em.x - sm.x) * 32 / 48), 1200);
      out.inside = span() === "0,32,3"; out.wInside = heard();
      key("z", { metaKey: true }); await wait(500); frame1();
      // the end mark held past the right edge, the last page in sight: a page each half second, the loop's end with it
      em = btn(/^The loop's end: step 48\./);
      if (em) await hold(em, right, 1250, (i) => { if (i === 8) { const y = em.y + (em.h >> 1); key("Alt", { altKey: true }); ev("pointermove", right - 1, y); ev("pointermove", right, y); } }); dispatchEvent(new KeyboardEvent("keyup", { key: "Alt", bubbles: true }));      // (a key pressed part-way: still one step of undo, S3)
      const q = Q(); out.added = (q.pages | 0) >= 4 && (q.pages | 0) <= 6 && (q.len | 0) === (q.pages | 0) * 16 && (q.la | 0) === 0; out.wAdded = heard(); out.addedSpan = span();
      key("z", { metaKey: true }); await wait(500); frame1(); out.oneUndo = span() === "0,48,3";
      // held on to sixteen pages: the roll pans right when the last page goes out of sight; the words of sixteen once
      // Each time the held mark's drag takes the end to the pointer (a pan, from the page's own frames as well as the test's), the grid it reads
      // and the pointer are kept as they are at that call: the grid is redrawn between the test's reads, and once the end is in, the clip's view
      // ends with it and the roll comes back, so a grid read later is not the one the end was taken by
      em = btn(/^The loop's end: step 48\./); let maxSx = 0, sixteenAt = -1, after = "", took = null;
      const watch = () => { const r = drag && drag.r; if (!r || r.took541 || typeof r.drag !== "function") return; const f = r.drag; r.took541 = true;
        r.drag = (...a) => { const g = { ...loopGeo }, mx = mouse.x, e0 = loopDrag && loopDrag.e, v = f(...a); if (loopDrag && loopDrag.e !== e0) took = { g, mx, a: loopDrag.a, e: loopDrag.e }; return v; }; };
      if (em) await hold(em, right, 18000, (i) => { watch(); maxSx = Math.max(maxSx, geo().sx); if (sixteenAt < 0 && (Q().pages | 0) === 16 && /SIXTEEN PAGES LONG/.test(heard())) { sixteenAt = i; flash.text = ""; } if (sixteenAt >= 0 && i > sixteenAt + 12) after = after || heard() || "-"; });
      // the end where the held pointer is, by the zoom's rule (541): on its step while a step is 8 dots wide or more (sixteen pages fitted: 8),
      // else on the nearest bar line after the start; by the grid and the pointer as they were when the end was last taken to the pointer, and
      // that end the clip's. (The grid's edge moved past the held pointer as pages were added, so it need not be step 256)
      const e16 = Q().len | 0, tg = took ? took.g : { ox: 0, gx: 0, cw: 0, sx: 0 }, st16 = took ? (took.mx - tg.ox - tg.gx) / tg.cw + tg.sx : -1;
      const want16 = !took ? -1 : tg.cw >= 8 ? Math.max(took.a + 1, Math.min(256, Math.round(st16))) : Math.max(Math.floor(took.a / 16) * 16 + 16, Math.min(256, Math.round(st16 / 16) * 16));
      out.cw16 = tg.cw; out.e16 = e16; out.want16 = want16; out.took16 = took ? took.e : -1;
      out.sixteen = (Q().pages | 0) === 16 && (Q().la | 0) === 0 && !!took && tg.cw >= 8 && took.e === want16 && e16 === took.e; out.saidOnce = sixteenAt >= 0 && after === "-"; out.pannedRight = maxSx > 0; out.notNarrower = !narrower;
      // the end mark held at the left edge: the roll pans left, the loop's end with the pointer
      frame1(); const sx0 = geo().sx; em = btn(new RegExp("^The loop's end: step " + e16 + "\\."));
      if (em) await hold(em, left, 1150);
      out.pannedLeft = sx0 > 0 && geo().sx < sx0 && (Q().pages | 0) === 16 && ((Q().len | 0) <= sx0); out.leftSpan = span();
      key("z", { metaKey: true }); await wait(500); frame1(); out.leftUndo = span() === "0," + e16 + ",16";
      // the start mark held at the right edge, then the left: the roll pans each way, no page added
      rollX = 0; frame1(); sm = btn(/^The loop's start: step 1\./); let sxR = 0;
      const g16 = gridOf(), right16 = g16 ? g16.x + g16.w + 3 : 0;     // (the grid of sixteen pages: its own right edge)
      if (sm) await hold(sm, right16, 2400, (i) => { if (i === 11) { sxR = geo().sx; ev("pointermove", left, sm.y + (sm.h >> 1)); } });
      out.startPans = sxR > 0 && geo().sx < sxR && (Q().pages | 0) === 16;
      sm = null; rollX = 0; frame1();
      // the start mark never adds pages: on a 3-page clip, held past the right edge
      send("w_clipspan", t, k, 0, 48, 3); await wait(400); frame1(); sm = btn(/^The loop's start: step 1\./);
      if (sm) await hold(sm, right, 1250);
      out.startNoAdd = (Q().pages | 0) === 3 && (Q().la | 0) <= 2;
    }
    send("w_clipop", t, k, 0); await wait(400);     // (the test's clip taken out: more steps than the engine's twelve of undo were made)
    ui.tab = was.tab; ui.bopen = was.bopen; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = used() === u0;
    out.ok = out.three && out.marks && out.inside && /^LOOP: PAGES 1 TO 2\./.test(out.wInside) && out.added && /PAGES\./.test(out.wAdded) && out.oneUndo && out.sixteen && out.saidOnce
      && out.pannedRight && out.notNarrower && out.pannedLeft && out.leftUndo && out.startPans && out.startNoAdd && out.leftAsFound;
    window.fdSelfTest.edge368Result = out; console.log("A LOOP MARK HELD AT AN EDGE page check", JSON.stringify(out));
    return out;
  },
  // E (docs/M0-AUDIT.md 382, prove first): the sound files this page keeps for pads (`userSamples`) after an undo. Two pads of the kit given
  // sounds of this page's own (as a file loaded from this computer is); ordinary first: each file kept under the pad the project names it on.
  // Then the two pads swapped and the swap undone; one pad cleared and the clear undone: is each file still under the pad the project names it
  // on, so that a reload (the kept list) and EXPORT WITH ITS SOUNDS (`userSamples` by pad) carry it? -> fdSelfTest.smp382Result
  smp382: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, cmdZ = () => dispatchEvent(new KeyboardEvent("keydown", { key: "z", metaKey: true, bubbles: true }));      // (an undo by the page's own route, Cmd+Z: BETA-18-REVIEW-6 tests)
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    if (kt === undefined) { out.ok = false; out.noKit = true; return out; }
    const was = [0, 1].map((s) => userSamples.get(kt + ":" + s));
    const refAt = (s) => { const r = refsOf(model).find((q) => q.t === kt && q.slot === s); return r ? r.ref : ""; };
    const kept = async () => { const l = (await kvGet("samples")) || []; return (s) => (l.find((q) => q.t === kt && q.slot === s) || {}).name || ""; };
    // each pad that names a sound of this page's own: its file kept under it here (export) and in the kept list (reload)
    const where = async () => { const k = await kept(), r = {}; for (const s of [0, 1]) { const ref = refAt(s), own = /^(page|proj):/.test(ref), u = userSamples.get(kt + ":" + s);
      r[s] = { ref: nameOf(ref), own, here: u ? u.name : "", kept: k(s) }; } return r; };
    const right = (w) => [0, 1].every((s) => !w[s].own || (w[s].here === w[s].ref && (!KEEP || w[s].kept === w[s].ref)));      // (with ?fresh nothing is kept for a reload: the kept list is written from the same map)
    const mk = (v) => { const d = new Float32Array(4410); for (let i = 0; i < d.length; i++) d[i] = v * Math.sin(i / (5 + v * 10)); return d; };
    putSound(kt, 0, mk(0.5), "SMPA382"); await wait(400);
    putSound(kt, 1, mk(0.3), "SMPB382"); await wait(600);
    let w = await where(); out.set = w; out.ordinary = w[0].own && w[1].own && right(w) && w[0].ref === "SMPA382" && w[1].ref === "SMPB382";
    // (1) swapped, then undone
    send("w_padswap", kt, 0, 1); await wait(500);
    w = await where(); out.swapped = right(w) && w[0].ref === "SMPB382";
    cmdZ(); await wait(600);
    w = await where(); out.afterSwapUndo = w; out.swapUndo = right(w) && w[0].ref === "SMPA382";
    // (2) pad 1 cleared, then undone
    send("w_padclear", kt, 0); await wait(500);
    cmdZ(); await wait(600);
    w = await where(); out.afterClearUndo = w; out.clearUndo = right(w) && w[0].ref === "SMPA382";
    // put back: the two sounds undone, the page's files as found
    for (let i = 0; i < 2; i++) { cmdZ(); await wait(400); }
    [0, 1].forEach((s, i) => { if (was[i]) userSamples.set(kt + ":" + s, was[i]); else userSamples.delete(kt + ":" + s); }); keepSamples();
    out.leftAsFound = !/SMP[AB]382/.test(refAt(0) + refAt(1));
    out.ok = out.ordinary && out.swapped && out.swapUndo && out.clearUndo && out.leftAsFound;
    window.fdSelfTest.smp382Result = out; console.log("THE PAGE'S SOUND FILES AFTER AN UNDO page check", JSON.stringify(out));
    return out;
  },
  // S7 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 417): CLEAN OUT UNUSED SOUNDS lets go of the sound files set aside too (382). Ordinary first: a pad given a
  // sound of the page's own keeps its file; cleared, the file is set aside; CLEAN: none is set aside any longer, the pad's ordinary sound
  // left as it was. -> fdSelfTest.clean417Result
  clean417: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {};
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    if (kt === undefined) { out.ok = false; out.noKit = true; return out; }
    const pad0 = () => JSON.stringify(model.tracks[kt].devices.filter((d) => (d.role === "pad" || d.role === "layer") && d.at === 0).map(({ id, ...d }) => d)), p0 = pad0(), was = new Map(userSamples), wasAside = new Map(samplesAside);
    const aside = () => asideHas("SMPC417");
    const d = new Float32Array(4410); for (let i = 0; i < d.length; i++) d[i] = 0.4 * Math.sin(i / 7);
    putSound(kt, 0, d, "SMPC417"); await wait(500);
    out.kept = (userSamples.get(kt + ":0") || {}).name === "SMPC417";
    send("w_padclear", kt, 0); await wait(500); samplesFollow();
    out.asideAfterClear = aside();
    // CLEAN's page half alone: its command withheld (SOUNDS_CLEAN empties the engine's whole undo journal, and a host deletes stored files:
    // a self-test never sends it, BETA-18-REVIEW-6 438)
    const pm = node.port.postMessage; let withheld = 0;
    node.port.postMessage = function (m, tr2) { if (m && m.name === "SOUNDS_CLEAN") { withheld++; return; } return pm.call(this, m, tr2); };
    try { cleanSounds(); } finally { node.port.postMessage = pm; }
    await wait(300);
    out.withheld = withheld === 1; out.released = !aside();
    for (let i = 0; i < 2; i++) { send("w_undo", 0); await wait(400); }      // (the clear and the sound undone: the pad as found)
    userSamples.clear(); for (const [k, q] of was) userSamples.set(k, q); samplesAside.clear(); for (const [k, q] of wasAside) samplesAside.set(k, q); keepSamples();
    out.leftAsFound = pad0() === p0;      // (the whole pad, from the project: BETA-18-REVIEW-6 438)
    out.ok = out.kept && out.asideAfterClear && out.withheld && out.released && out.leftAsFound;
    window.fdSelfTest.clean417Result = out; console.log("CLEAN LETS GO OF THE FILES SET ASIDE page check", JSON.stringify(out));
    return out;
  },
  // S2 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 426): a kept sound file goes to a place only when it is that file. Ordinary first: a sound put
  // on a pad is kept under it. (1) The review's case: pad 1 names KICK with no file kept here, a different KICK put on pad 5: pad 1 gets
  // nothing (an export would carry pad 5's sound as pad 1's). (2) Two different KICKs on pads 1 and 2, both cleared, pad 2's clear undone by
  // Cmd+Z: none handed out by guess, the words said once; (2b) the same undone as an undo from the Move arrives: none. (3) The same KICK on pads 1 and 2, both cleared, one undone: it is handed out.
  // -> fdSelfTest.smp426Result
  smp426: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {};
    const cmdZ = () => dispatchEvent(new KeyboardEvent("keydown", { key: "z", metaKey: true, bubbles: true }));
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    if (kt === undefined) { out.ok = false; out.noKit = true; return out; }
    const was = new Map(userSamples), refAt = (s) => { const r = refsOf(model).find((q) => q.t === kt && q.slot === s); return r ? r.ref : ""; }, refs0 = [0, 1, 2, 3, 4].map(refAt).join("|");
    const mk = (v) => { const d = new Float32Array(4410); for (let i = 0; i < d.length; i++) d[i] = v * Math.sin(i / (5 + v * 10)); return d; };
    const A = mk(0.5), B = mk(0.3), here = (s) => userSamples.get(kt + ":" + s), same = (q, d) => !!q && !!q.data && q.data.length === d.length && q.data.every((x, i) => x === d[i]);
    const told = (l0) => PAGE_LOG.slice(l0).filter((l) => /TWO DIFFERENT SOUNDS ARE NAMED KICK426/.test(l)).length;
    // the ordinary case
    putSound(kt, 0, A, "KICK426"); await wait(500); out.ordinary = same(here(0), A);
    // (1) pad 1 names it, no file kept here; a different one put on pad 5
    userSamples.delete(kt + ":0"); keepSamples();
    putSound(kt, 4, B, "KICK426"); await wait(700);
    out.reviewCase = !here(0) && same(here(4), B);
    for (let i = 0; i < 2; i++) { cmdZ(); await wait(400); }
    // (2) two different KICKs, both cleared, one undone
    putSound(kt, 0, A, "KICK426"); await wait(400); putSound(kt, 1, B, "KICK426"); await wait(500);
    send("w_padclear", kt, 0); await wait(400); send("w_padclear", kt, 1); await wait(500);
    let l0 = PAGE_LOG.length; cmdZ(); await wait(900);
    out.twoNamed = refAt(1) !== "" && /KICK426/.test(refAt(1)); out.twoNone = !here(1) || same(here(1), B); await wait(1500); out.twoTold = here(1) ? told(l0) === 0 : told(l0) === 1;      // (the words only if the resync did not bring the file back, 434; by Cmd+Z the page's own engine hands back its true sound, padsResync: never the other)
    for (let i = 0; i < 3; i++) { cmdZ(); await wait(400); }
    // (2b) the same, undone as an undo from the Move arrives (the project changed, nothing fetched): none, the words once
    putSound(kt, 2, A, "KICK426"); await wait(400); putSound(kt, 3, B, "KICK426"); await wait(500);
    send("w_padclear", kt, 2); await wait(400); send("w_padclear", kt, 3); await wait(500);
    l0 = PAGE_LOG.length; send("w_undo", 0); await wait(900);
    out.moveNone = /KICK426/.test(refAt(3)) && !here(3); out.moveTold = told(l0) === 1;
    for (let i = 0; i < 3; i++) { send("w_undo", 0); await wait(400); }
    // (3) the same KICK twice, both cleared, one undone
    putSound(kt, 0, A, "KICK426"); await wait(400); putSound(kt, 1, A, "KICK426"); await wait(500);
    send("w_padclear", kt, 0); await wait(400); send("w_padclear", kt, 1); await wait(500);
    l0 = PAGE_LOG.length; cmdZ(); await wait(700);
    out.sameGiven = same(here(1), A) && told(l0) === 0;
    for (let i = 0; i < 3; i++) { cmdZ(); await wait(400); }
    userSamples.clear(); for (const [k, q] of was) userSamples.set(k, q); asideDrop("KICK426"); keepSamples();
    out.leftAsFound = [0, 1, 2, 3, 4].map(refAt).join("|") === refs0;
    out.ok = out.ordinary && out.reviewCase && out.twoNamed && out.twoNone && out.twoTold && out.moveNone && out.moveTold && out.sameGiven && out.leftAsFound;
    window.fdSelfTest.smp426Result = out; console.log("A KEPT SOUND FILE ONLY WHERE IT IS THAT FILE page check", JSON.stringify(out));
    return out;
  },
  // 429 of docs/M0-AUDIT.md (the reader on BETA-18-REVIEW-6's page work): a kept file under the right name but the wrong sound. The page's own
  // engine names page sounds without a mark, so the project as a host engine has it (proj:KICK429-hhhhhhhh.wav) is put in the page's copy for
  // a moment and the follow run on it. Ordinary first: A kept under pad 1 that names A's mark: kept. Then B kept under pad 1 and A set aside, pad
  // 1 naming A's mark (an undo of B loaded over A, or of a swap): A is under pad 1, B aside. A reference without a mark: the name, as before.
  // And putSound over a kept file sets the old one aside. -> fdSelfTest.smp429Result
  smp429: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {};
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    if (kt === undefined) { out.ok = false; out.noKit = true; return out; }
    const mk = (v) => { const d = new Float32Array(4410); for (let i = 0; i < d.length; i++) d[i] = v * Math.sin(i / (5 + v * 10)); return d; };
    const A = { t: kt, slot: 0, name: "KICK429", data: mk(0.5), ch: 1 }, B = { t: kt, slot: 0, name: "KICK429", data: mk(0.3), ch: 1 }, mA = fileFor("S", A.data).slice(2, 10);
    const was = new Map(userSamples), wasAside = new Map(samplesAside), real = model, key = kt + ":0";
    const withRef = (ref) => { const m = JSON.parse(JSON.stringify(real)); const d = m.tracks[kt].devices.find((q) => q.role === "pad" && q.at === 0); d.type = 21; d.path = ref; m.rev = -429; return m; };      // (21: a pad's sampler, as js/bundle.js reads it)
    const run = (ref) => { const real2 = model; model = withRef(ref); sampRev = -1; try { samplesFollow(); } finally { model = real2; sampRev = -1; sampOf = null; } };
    const isA = (q) => !!q && sampMark(q) === mA, used0 = model.tracks.map((T) => T.clips.filter((c) => c.i < 16 && (c.notes || []).length).map((c) => c.i).join(".")).join("|");
    keepHeld = true;      // (the owner's kept sounds out of the maps until finally: nothing written to the store meanwhile, 451)
    try {
      // the ordinary case
      userSamples.set(key, { ...A }); run("proj:KICK429-" + mA + ".wav"); out.ordinary = isA(userSamples.get(key));
      // B under pad 1, A aside, pad 1 naming A's mark
      userSamples.set(key, { ...B }); samplesAside.set(asideKey(A), A); run("proj:KICK429-" + mA + ".wav");
      out.markRight = isA(userSamples.get(key)) && [...samplesAside.values()].some((q) => sampMark(q) === sampMark(B));
      // no mark: the name, as before
      samplesAside.clear(); userSamples.set(key, { ...B }); samplesAside.set(asideKey(A), A); run("page:KICK429");
      out.nameOnly = sampMark(userSamples.get(key)) === sampMark(B);
    // putSound over a kept file: the old one set aside
    userSamples.clear(); samplesAside.clear();
    gest.begin(); putSound(kt, 0, A.data, "KICK429"); await wait(400); gest.begin(); putSound(kt, 0, B.data, "KICK429"); await wait(500);      // (two loads, each its own step of undo, as two of a person's are: with no key or press between, the second would join the first and the test's second undo reach before it)
    out.overAside = [...samplesAside.values()].some((q) => sampMark(q) === mA);
    for (let i = 0; i < 2; i++) { send("w_undo", 0); await wait(400); }
    } finally {
      sampRev = -1; sampOf = null;      // (the project's copy itself was put back by run(), synchronously: here it may be newer)
      userSamples.clear(); for (const [k, q] of was) userSamples.set(k, q); samplesAside.clear(); for (const [k, q] of wasAside) samplesAside.set(k, q);
      keepHeld = false; keepSamples();
    }
    out.leftAsFound = !/KICK429/.test(JSON.stringify(model.tracks[kt].devices)) && used0 === model.tracks.map((T) => T.clips.filter((c) => c.i < 16 && (c.notes || []).length).map((c) => c.i).join(".")).join("|");
    out.ok = out.ordinary && out.markRight && out.nameOnly && out.overAside && out.leftAsFound;
    window.fdSelfTest.smp429Result = out; console.log("A WRONG FILE UNDER THE RIGHT NAME page check", JSON.stringify(out));
    return out;
  },
  // 446 and 448 of docs/M0-AUDIT.md (the second reader on 429). 446: a two-channel file on an audio track, its reference as a host gives it
  // (`proj:NAME-<the mark of the one channel the host folds it to>.wav`), put in the page's copy for a synchronous run of the follow, twice (a
  // change and an undo): it stays kept. Ordinary first: a one-channel file there with its own mark stays kept. 448: a file loaded onto the
  // kit's chosen pad by the page's own load (`loadFile`, its commands withheld: nothing reaches the project), then another over it: the first
  // set aside; fourteen put over one pad: at most twelve set aside, the oldest gone first. All on the maps with the store withheld, put back
  // in finally. -> fdSelfTest.smp446Result
  smp446: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {};
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2), at = 7;
    if (kt === undefined) { out.ok = false; out.noKit = true; return out; }
    const was = new Map(userSamples), wasAside = new Map(samplesAside), was2 = { t: sel.t, c: sel.c, sm: showMaster, st: strip };
    const mk = (v, n = 4410) => { const d = new Float32Array(n); for (let i = 0; i < n; i++) d[i] = v * Math.sin(i / (5 + v * 10)); return d; };
    const withAudio = (ref) => { const m = JSON.parse(JSON.stringify(model)); const T = m.tracks[at]; T.type = 3; T.sounds = [ref]; T.clips = [{ i: 0, au: [1, 0, 1], notes: [], len: 16 }]; return m; };
    const run = (ref) => { const real2 = model; model = withAudio(ref); try { samplesFollow(); } finally { model = real2; sampRev = -1; sampOf = null; } };
    const pm = node.port.postMessage;
    keepHeld = true;
    try {
      // 446, the ordinary case: one channel, its own mark
      const m1 = mk(0.4), q1 = { t: at, slot: 0, name: "MO446", data: m1, ch: 1 };
      userSamples.clear(); samplesAside.clear(); userSamples.set(at + ":0", q1);
      run("proj:MO446-" + fileFor("S", m1).slice(2, 10) + ".wav"); out.monoKept = userSamples.get(at + ":0") === q1;
      // two channels: the host's mark is of the fold to one
      const L = mk(0.5), R = mk(0.3), st = new Float32Array(L.length * 2); st.set(L); st.set(R, L.length);
      const fold = new Float32Array(L.length); for (let i = 0; i < L.length; i++) fold[i] = (L[i] + R[i]) * 0.5;
      const q2 = { t: at, slot: 0, name: "ST446", data: st, ch: 2 }, ref2 = "proj:ST446-" + fileFor("S", fold).slice(2, 10) + ".wav";
      userSamples.clear(); samplesAside.clear(); userSamples.set(at + ":0", q2);
      run(ref2); run(ref2); out.stereoKept = (userSamples.get(at + ":0") || {}).name === "ST446";
      // 448: the page's own load, twice over one pad
      userSamples.clear(); samplesAside.clear();
      if (showMaster) { showMaster = false; strip = -1; } select(kt, 0);
      node.port.postMessage = function (m, x) { if (m && m.name) return; return pm.call(this, m, x); };      // (its commands withheld)
      const file = (nm, v) => new File([wavFloat(mk(v), 44100, 1)], nm + ".wav", { type: "audio/wav" });
      await loadFile(file("LOADA448", 0.6)); await loadFile(file("LOADB448", 0.2)); await wait(100);
      out.loadAside = asideHas("LOADA448");
      for (let i = 0; i < 14; i++) { putSound(kt, 9, mk(0.1 + i * 0.05, 441), "CAP448N" + i); answered({ id: sentId, ok: true, code: 0, result: 9, rev: 0, words: "" }); }      // (a file is kept once the engine has taken it: 808. Withheld here, its answer is given for it)
      const names = [...samplesAside.values()].map((q) => nameOf(q.name)).filter((n) => /^CAP448/.test(n));
      out.capped = samplesAside.size <= 12 && !names.includes("CAP448N0") && names.includes("CAP448N12");
    } finally {
      node.port.postMessage = pm;
      userSamples.clear(); for (const [k, q] of was) userSamples.set(k, q); samplesAside.clear(); for (const [k, q] of wasAside) samplesAside.set(k, q);
      keepHeld = false; keepSamples(); sampRev = -1; sampOf = null;
      select(was2.t, was2.c); if (was2.sm && was2.st >= 0) selectStrip(was2.st);
    }
    out.leftAsFound = !/LOADA448|LOADB448|CAP448/.test(JSON.stringify(model.tracks[kt].devices));
    out.ok = out.monoKept && out.stereoKept && out.loadAside && out.capped && out.leftAsFound;
    window.fdSelfTest.smp446Result = out; console.log("A TWO-CHANNEL FILE'S MARK; ONE WAY TO KEEP A FILE page check", JSON.stringify(out));
    return out;
  },
  // Item 3 of docs/PAGE-CLIPS-SPEC.md, the recording slot's button (docs/M0-AUDIT.md 365). Ordinary first: a playing clip's button stops it.
  // Then the owner's case: the record button on an empty slot of BASS, three notes played on the computer's keys, the slot's button clicked:
  // Record stays on and the slot waits until the next bar line, where the recording ends, the clip is the whole bars recorded and plays on.
  // Then the same with nothing played: the clip is kept, named, a bar long, playing. Then Record from the transport over BASS's playing clip:
  // the slot shows a recording too, its click ends Record at the bar and the clip keeps its length. Each by presses and keys; the clock's
  // bars waited for. -> fdSelfTest.rec3Result
  rec3: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, type = "keydown") => dispatchEvent(new KeyboardEvent(type, { key: k, bubbles: true })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, play: S.state[0] > 0 };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0;
    const t = 1, T = () => tr(t), used = () => T().used | madeOf(t), u0 = used(), recOnNow = () => (S.state[8] & 2) > 0, Q = (k) => clipOf(model, t, k);
    const btnAt = (k, re) => { frame1(); return hits.find((h) => h.y >= rowY(k) - 1 && h.y <= rowY(k) + 2 && h.x >= t * CW + TOPX && h.x < (t + 1) * CW + TOPX && re.test(h.tip || "")); };
    const barMs = 4 * 60000 / (S.state[1] || 120);       // (a bar at the project's tempo)
    const untilBar = async (k) => { for (let i = 0; i < 40 && !(T().clip === k && T().step >= 0); i++) await wait(100); };
    select(t, 0); frame1();
    // the ordinary case: clip 1 launched by its button, then its button stops it
    { let b = btnAt(0, /./); const pb = hits.find((h) => h.x >= t * CW + TOPX && h.y >= rowY(0) && h.y < rowY(0) + ROW && h.w <= 20 && h.click);
      if (pb) mid(pb); await wait(barMs + 300); frame1();
      out.launched = T().clip === 0;
      const sb = hits.find((h) => h.x >= t * CW + TOPX && h.y >= rowY(0) && h.y < rowY(0) + ROW && h.w <= 20 && h.click); out.playTip = sb ? sb.tip : ""; if (sb) mid(sb);
      await wait(barMs + 300); out.stopped = /^Stop /.test(out.playTip) ? T().clip < 0 : /again from its first step/.test(out.playTip) && T().clip === 0;     // (its button does what its tip says: TOGGLE stops it, TRIGGER starts it again)
      send("w_play", 0); await wait(300); }
    const empties = [...Array(8).keys()].filter((q) => q > 0 && !(used() >> q & 1)), k1 = empties[0], k2 = empties[1];
    // the owner's case: three notes
    { select(t, 0); frame1();
      const rb = btnAt(k1, /^Record a new clip here/); out.recBtn = !!rb; if (rb) mid(rb);
      await untilBar(k1); out.started = T().clip === k1 && recOnNow();
      for (const kk of ["a", "s", "d"]) { key(kk); await wait(120); key(kk, "keyup"); await wait(120); }
      await wait(300); frame1();
      const eb = btnAt(k1, /^Recording into clip/); out.endTip = eb ? eb.tip : "";
      const st0 = T().step;
      if (eb) mid(eb);
      await wait(150); frame1();
      out.clickWords = heard(); out.recStillOn = recOnNow(); out.lenAtClick = Q(k1).len;
      out.atClickPlays = T().clip === k1;
      await wait(barMs + 400); frame1();
      out.recOff = !recOnNow(); out.len = Q(k1).len; out.pages = Q(k1).pages; out.notes = Q(k1).notes.length; out.playsOn = T().clip === k1; out.endWords = heard(); out.step0 = st0;
      out.case1 = out.recStillOn && out.recOff && out.len === 16 * Math.max(1, Math.round(out.len / 16)) && out.len >= 16 && out.notes === 3 && out.playsOn && /THE RECORDING ENDS AT THE COMING BAR, AND ITS CLIP PLAYS ON\./.test(out.clickWords); }
    // nothing played
    { send("w_play", 0); await wait(300); select(t, 0); frame1();
      const rb = btnAt(k2, /^Record a new clip here/); if (rb) mid(rb);
      await untilBar(k2); await wait(barMs / 3);
      const eb = btnAt(k2, /^Recording into clip/); if (eb) mid(eb);
      await wait(barMs + 400); frame1();
      out.k2Used = (used() >> k2 & 1) === 1; out.k2Len = Q(k2).len; out.k2Name = Q(k2).name; out.k2Plays = T().clip === k2; out.k2RecOff = !recOnNow(); out.k2Words = heard();
      out.case2 = out.k2Used && out.k2Len === 16 && out.k2Name === "CLIP " + (k2 + 1) && out.k2Plays && out.k2RecOff; }
    // Record from the transport over clip 1 playing
    { send("w_play", 0); await wait(300); select(t, 0); frame1();
      const len0 = Q(0).len;
      send("w_launch", t, 0); await untilBar(0);
      const tb = hits.find((h) => h.y < SY && /^Record: write what you play/.test(h.tip || "")); out.transportBtn = !!tb; if (tb) mid(tb);
      await wait(200); frame1();
      const eb = btnAt(0, /^Recording into clip/); out.overdubShown = !!eb && recOnNow();
      if (eb) mid(eb);
      await wait(150); out.odStillOn = recOnNow();
      await wait(barMs + 400); frame1();
      out.odOff = !recOnNow(); out.odLen = Q(0).len === len0; out.odPlays = T().clip === 0;
      out.case3 = out.overdubShown && out.odStillOn && out.odOff && out.odLen && out.odPlays; }
    // two tracks at once (BETA-18-REVIEW-6 S6): BASS's empty slot recorded by its button, then another track's while BASS's records: nothing
    // is said ended, both record; BASS's button ends both at the bar (Record's end is one), and both ends are said then, each by its slot
    const k3 = empties[2], t2 = [0, 2, 3, 4, 5, 6, 7].find((q) => tr(q).type === 0 && S.seq[q] !== 2), k4 = t2 === undefined ? -1 : [...Array(8).keys()].find((q) => q > 0 && !((tr(t2).used | madeOf(t2)) >> q & 1));
    if (k3 !== undefined && k4 >= 0) {
      send("w_play", 0); await wait(300); select(t, 0); frame1();
      const rb = btnAt(k3, /^Record a new clip here/); if (rb) mid(rb);
      await untilBar(k3); await wait(barMs / 4);
      const l0 = PAGE_LOG.length;
      recordClip(t2, k4); await wait(barMs + 400); frame1();      // (the other track's slot by the same route its button takes)
      out.twoWords = PAGE_LOG.slice(l0).join(" | "); out.noFalseEnd = !/RECORDED|NEVER BEGAN|NOTHING WAS PLAYED/.test(out.twoWords.replace(/RECORDING A NEW CLIP/g, ""));      // (every word said meanwhile, not only the last)
      const l1 = PAGE_LOG.length;
      out.bothRec = recSlot(t, k3) && recSlot(t2, k4);
      const eb = btnAt(k3, /^Recording into clip/); if (eb) mid(eb);
      await wait(barMs + 600); frame1();
      out.twoEndWords = PAGE_LOG.slice(l1).join(" | "); out.bothEnded = !recSlot(t, k3) && !recSlot(t2, k4);
      out.bothSaid = new RegExp("CLIP " + (k3 + 1) + " OF " + trackName(t)).test(out.twoEndWords) && new RegExp("CLIP " + (k4 + 1) + " OF " + trackName(t2)).test(out.twoEndWords);
      send("w_play", 0); if (recOnNow()) send("w_rec", 0); await wait(400);
      if ((tr(t2).used | madeOf(t2)) >> k4 & 1) { send("w_clipop", t2, k4, 0); await wait(300); }
      out.case4 = out.noFalseEnd && out.bothRec && out.bothEnded && out.bothSaid;
    } else out.case4 = false;
    // put back
    send("w_play", 0); if (recOnNow()) send("w_rec", 0); await wait(400);
    for (const k of [k1, k2, k3]) if (k !== undefined && used() >> k & 1) { send("w_clipop", t, k, 0); await wait(300); }
    ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); if (was.play) send("w_play", 1); frame1();
    out.leftAsFound = used() === u0;
    out.ok = out.launched && out.stopped && out.recBtn && out.started && out.case1 && out.case2 && out.case3 && out.case4 && out.leftAsFound;
    window.fdSelfTest.rec3Result = out; console.log("THE RECORDING SLOT'S BUTTON page check", JSON.stringify(out));
    return out;
  },
  // Item 2 of docs/PAGE-CLIPS-SPEC.md, cut, copy and paste by the keys (docs/M0-AUDIT.md 366). Ordinary first: step 1 chosen by its number,
  // Cmd+X cuts the step. Then the owner's case: a clip's slot pressed, Cmd+C, another slot pressed, Cmd+V. A clip copied, its slot then changed
  // and deleted: Cmd+V pastes it as it was, twice. Cmd+X on a pressed slot: empty at once, one Cmd+Z puts it back, Cmd+V pastes it. CUT in the
  // slot's list and in EDIT. Between the returns: return A's clip copied, pasted on return B; onto a track refused. -> fdSelfTest.cut2Result
  cut2: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), cmdK = (k, o = {}) => key(k, { metaKey: true, ...o }), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const rclick = (x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new MouseEvent("contextmenu", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 2, bubbles: true })); frame1(); };
    const row = (label) => { frame1(); const it = menu && menu.items.find((i) => i.label === label); return it ? hits.filter((q) => q.click && q.tip === (it.tip || it.label)).pop() : null; };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard, strips: ui.strips, s0: sselOf(0), s1: sselOf(1) };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; ui.strips = true; select(1, 0); frame1();
    const t = 1, used = () => tr(t).used | madeOf(t), u0 = used(), Q = (k) => clipOf(model, t, k), notes = (k) => Q(k).notes.length;
    const slot = (col, k) => { frame1(); return { x: col * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) }; };
    const press = (col, k) => { const p = slot(col, k); stPress(p.x, p.y); };
    const empties = [...Array(8).keys()].filter((q) => q > 0 && !(used() >> q & 1)), [e1, e2, e3, e4] = empties;
    // the ordinary case: steps cut by Cmd+X
    { const tab = (s) => { frame1(); return hits.find((q) => new RegExp("^Choose step " + s + " to lock").test(q.tip || "")); }, c0 = JSON.stringify(Q(0));
      const h = tab(1); if (h) mid(h); cmdK("x"); await wait(400); frame1();
      out.stepCut = /^CUT STEP 1/.test(heard()) && JSON.stringify(Q(0)) !== c0;
      cmdK("z"); await wait(400); lockNone(); out.stepBack = JSON.stringify(Q(0)) === c0; }
    // the owner's case, by the keys
    const n0 = notes(0);
    press(t, 0); cmdK("c"); press(t, e1); cmdK("v"); await wait(500); frame1();
    out.keysPasted = notes(e1) === n0 && n0 > 0; out.keysWords = heard();
    // copied, then its slot changed and deleted: pasted as it was, twice
    press(t, e1); cmdK("c");
    send("w_toggle", t, e1, 15, 72); await wait(300);
    press(t, e2); cmdK("v"); await wait(400);
    press(t, e1); key("Delete"); await wait(400);
    press(t, e3); cmdK("v"); await wait(500); frame1();
    out.asItWas = notes(e2) === n0 && notes(e3) === n0 && !(used() >> e1 & 1);
    // Cmd+X: empty at once, one Cmd+Z puts it back, Cmd+V pastes it
    press(t, e2); cmdK("x"); await wait(400); frame1();
    out.cutWords = heard(); out.cutEmpty = !(used() >> e2 & 1);
    cmdK("z"); await wait(500); frame1(); out.cutUndo = notes(e2) === n0;
    press(t, e2); cmdK("x"); await wait(300); press(t, e4); cmdK("v"); await wait(500); frame1();
    out.cutPasted = notes(e4) === n0 && !(used() >> e2 & 1);
    // CUT in the slot's list
    { const p = slot(t, e4); rclick(p.x, p.y); const r = row("CUT"); out.cutRow = !!r; if (r) mid(r); await wait(400); frame1();
      out.cutRowEmpty = !(used() >> e4 & 1); }
    // .. and in EDIT
    { press(t, e3); editMenu(40); const r = row("CUT THE CLIP"); out.editRow = !!r; if (r) mid(r); await wait(400); frame1();
      out.editEmpty = !(used() >> e3 & 1); }
    // onto another track: a lock on BASS's instrument, which the kit has not, did not fit, counted in the words (answer 1)
    { const src = (model.tracks[t].devices || []).find((d) => d.role === "src"), kt = [...Array(8).keys()].find((q) => tr(q).type === 2), ke = kt === undefined ? -1 : [...Array(8).keys()].find((q) => q > 0 && !((tr(kt).used | madeOf(kt)) >> q & 1));
      if (src && ke >= 0) {
        send("w_toggle", t, e1, 0, 60); send("w_lockput", t, e1, 0, src.id, 0, 0.3); await wait(400);
        press(t, e1); cmdK("c"); press(kt, ke); cmdK("v"); await wait(900); frame1();
        out.lockWords = heard(); out.lockCounted = /^PASTED INTO CLIP \d+ OF .*, 1 LOCK DID NOT FIT\./.test(out.lockWords);
        send("w_clipop", kt, ke, 0); send("w_clipop", t, e1, 0); await wait(300);
      } }
    // between the returns, and a return's clip onto a track refused
    { send("w_sclip", 0, 2, 6); await wait(200); selectStrip(0, 6); if (!(stripSt(0).used >> 6 & 1)) send("w_toggle", -1, 6, 0, 60); await wait(400);      // (a step on, so it holds something to copy)
      press(8, 6); await wait(400); cmdK("c"); await wait(200);      // (a return's slot chosen: the engine's answer waited for)
      press(9, 6); await wait(400); cmdK("v"); await wait(600); frame1();
      out.retPasted = !!(stripSt(1).used >> 6 & 1); out.retWords = heard();
      press(t, 7); cmdK("v"); await wait(300); out.refused = /HOLDS LOCKS ONLY/.test(heard()); }
    // put back
    for (const k of [e1, e2, e3, e4, 7]) if ((used() >> k & 1) && !(u0 >> k & 1)) { send("w_clipop", t, k, 0); await wait(200); }
    send("w_clipop", -1, 6, 0); send("w_clipop", -2, 6, 0); send("w_sclip", 0, 2, was.s0); send("w_sclip", 1, 2, was.s1); await wait(400);
    clipboard = was.cb; ui.tab = was.tab; ui.strips = was.strips; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = used() === u0;
    out.ok = out.stepCut && out.stepBack && out.keysPasted && out.asItWas && out.cutEmpty && out.cutUndo && out.cutPasted && out.cutRow && out.cutRowEmpty && out.editRow && out.editEmpty
      && out.lockCounted && out.retPasted && out.refused && out.leftAsFound;
    window.fdSelfTest.cut2Result = out; console.log("CUT, COPY AND PASTE OF A CLIP BY THE KEYS page check", JSON.stringify(out));
    return out;
  },
  // S9 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 427, prove first): the words of a paste across tracks. Ordinary first: BASS's clip with a lock on its
  // instrument pasted by Cmd+V onto the kit: "1 LOCK DID NOT FIT". (a) The same while the project changes all the time elsewhere (a step of
  // KEYS toggled each 15 ms, as notes being written there): still "1 LOCK DID NOT FIT"? (b) Two pastes onto the kit by Cmd+V, one straight
  // after the other: are both said? -> fdSelfTest.land427Result
  land427: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: true, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; select(1, 0); frame1();
    const t = 1, kt = [...Array(8).keys()].find((q) => tr(q).type === 2), t2 = 2, U = (q) => tr(q).used | madeOf(q), u0 = U(t), k0 = U(kt);
    const press = (q, k) => { frame1(); stPress(q * CW + TOPX + (CW >> 1) + 6, rowY(k) + (ROW >> 1)); };
    const src = (model.tracks[t].devices || []).find((d) => d.role === "src"), e1 = [...Array(8).keys()].find((q) => q > 0 && !(U(t) >> q & 1));
    const [ka, kb, kc] = [...Array(8).keys()].filter((q) => q > 0 && !(U(kt) >> q & 1));
    const said = (l0) => PAGE_LOG.slice(l0).flatMap((l) => l.match(/PASTED INTO CLIP \d+ OF [^.]*\./g) || []);      // (each paste's words, two said in one line counted as two)
    send("w_toggle", t, e1, 0, 60); send("w_lockput", t, e1, 0, src.id, 0, 0.3); await wait(400);
    press(t, e1); cmdK("c"); await wait(200);
    // the ordinary case
    let l0 = PAGE_LOG.length; press(kt, ka); cmdK("v"); await wait(1500);
    out.wOrdinary = said(l0).join(" | "); out.ordinary = said(l0).length === 1 && /, 1 LOCK DID NOT FIT\./.test(out.wOrdinary);
    // (a) the project changing elsewhere all the while
    const st = t2 === kt ? 3 : t2, tick = setInterval(() => { send("w_toggle", st, 0, 15, 90); send("w_toggle", st, 0, 15, 90); }, 15);
    await wait(100); l0 = PAGE_LOG.length; press(kt, kb); cmdK("v"); await wait(1500); clearInterval(tick); await wait(300);
    out.wBusy = said(l0).join(" | "); out.busyRight = said(l0).length === 1 && /, 1 LOCK DID NOT FIT\./.test(out.wBusy);
    // (b) two straight after each other
    send("w_clipop", kt, ka, 0); send("w_clipop", kt, kb, 0); await wait(400);
    l0 = PAGE_LOG.length; press(kt, ka); cmdK("v"); press(kt, kc); cmdK("v"); await wait(1500);
    out.wTwo = said(l0).join(" | "); out.bothSaid = said(l0).length === 2 && said(l0).every((l) => /, 1 LOCK DID NOT FIT\./.test(l));
    for (const k of [ka, kb, kc]) if (U(kt) >> k & 1 && !(k0 >> k & 1)) { send("w_clipop", kt, k, 0); await wait(200); }
    send("w_clipop", t, e1, 0); await wait(400);
    clipboard = was.cb && was.cb.kind === "clip" ? null : was.cb; out.leaves = "the engine's held clip is the test's own (CLIP_HOLD keeps one, outside the undo); a clip copied before the test is copied again to paste it";      // (438)
    ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = U(t) === u0 && U(kt) === k0 && ui.tab === was.tab && arrange === was.arr && sel.t === was.t && sel.c === was.c && showMaster === was.sm && (!was.sm || strip === was.st);
    out.ok = out.ordinary && out.busyRight && out.bothSaid && out.leftAsFound;
    window.fdSelfTest.land427Result = out; console.log("THE WORDS OF A PASTE ACROSS TRACKS page check", JSON.stringify(out));
    return out;
  },
  // 431 and 432 of docs/M0-AUDIT.md (the reader on 427 and 421): the words of a paste across tracks. Ordinary first: one paste onto the kit,
  // said with its count. (a) A clip pasted onto a slot that already holds the same clip (nothing differs): said from its answer. (b) A paste
  // the engine refuses (its answer stood in for, by its id), then one that lands: the second said, the first without words of its
  // own. (c) A project opened, made new or replaced (`projectGone`, as the `loaded` handler calls it): a wait and a recording of the project
  // before are forgotten, nothing said of them. -> fdSelfTest.land431Result
  land431: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: true, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; select(1, 0); frame1();
    const t = 1, kt = [...Array(8).keys()].find((q) => tr(q).type === 2), U = (q) => tr(q).used | madeOf(q), u0 = U(t), k0 = U(kt);
    const press = (q, k) => { frame1(); stPress(q * CW + TOPX + (CW >> 1) + 6, rowY(k) + (ROW >> 1)); };
    const [ka, kb] = [...Array(8).keys()].filter((q) => q > 0 && !(U(kt) >> q & 1));
    const said = (l0) => PAGE_LOG.slice(l0).flatMap((l) => l.match(/PASTED INTO CLIP \d+ OF [^.]*\./g) || []);
    press(t, 0); cmdK("c"); await wait(200);
    // the ordinary case
    let l0 = PAGE_LOG.length; press(kt, ka); cmdK("v"); await wait(1300);
    out.ordinary = said(l0).length === 1;
    // (a) the same clip again onto it: nothing differs
    l0 = PAGE_LOG.length; press(kt, ka); cmdK("v"); await wait(1300);
    out.sameSaid = said(l0).length === 1;
    // (b) a paste refused (the engine's refusal stood in for), then one that lands
    const h = node.port.onmessage, pm = node.port.postMessage; let swallowed = 0;
    node.port.postMessage = function (m, x) { if (m && m.name === "CLIP_PUT" && !swallowed) { swallowed++; setTimeout(() => h(fakeNo(m, FD_E_REFUSED, "Nothing is pasted there")), 30); return; } return pm.call(this, m, x); };
    l0 = PAGE_LOG.length; try { press(kt, kb); cmdK("v"); await wait(100); } finally { node.port.postMessage = pm; }      // (451)
    press(kt, kb); cmdK("v"); await wait(1300);
    out.refusedThenSaid = said(l0).length === 1;
    // (c) the project gone: nothing said of what waited
    const l1 = PAGE_LOG.length, realWaits = proj.landWaits, realRecs = proj.recNews;      // (the real ones put back after: 451)
    proj.landWaits = []; proj.recNews = [];
    landSay(nextId(), kt, kb, 3, "LAND431 SHOULD NOT BE SAID"); proj.recNews.push({ t: 2, c: 7, seen: true, step: 4, at: performance.now() - 5000, live: true });
    if (typeof projectGone === "function") projectGone();
    await wait(1500); frame1();
    out.goneQuiet = !PAGE_LOG.slice(l1).some((l) => /LAND431|CLIP 8 OF/.test(l)) && !proj.landWaits.length && !proj.recNews.length;
    proj.landWaits = realWaits; proj.recNews = realRecs;
    for (const k of [ka, kb]) if (U(kt) >> k & 1 && !(k0 >> k & 1)) { send("w_clipop", kt, k, 0); await wait(200); }
    clipboard = was.cb && was.cb.kind === "clip" ? null : was.cb; out.leaves = "the engine's held clip is the test's own (CLIP_HOLD keeps one, outside the undo); a clip copied before the test is copied again to paste it";
    ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = U(t) === u0 && U(kt) === k0;
    out.ok = out.ordinary && out.sameSaid && out.refusedThenSaid && out.goneQuiet && out.leftAsFound;
    window.fdSelfTest.land431Result = out; console.log("THE WORDS OF A PASTE, EACH IN ITS SECOND page check", JSON.stringify(out));
    return out;
  },
  // 435 and 436 of docs/M0-AUDIT.md (the reader on 420 and 423). Ordinary first: a timeline item copied, Cmd+V on BASS's timeline lays it.
  // 435: an item copied, then return A's clip copied by Cmd+C, return B shown: Cmd+V pastes the clip onto return B (what was copied last), not
  // S11's refusal. 436 (a): a note clip copied from BELL, BELL then made an audio track: pasted onto LEAD (the clip as it was copied); an audio
  // clip copied from BELL, BELL made a synth again: refused onto LEAD. (b) Cmd+X on a slot being recorded into: refused, still recording.
  // -> fdSelfTest.keys435Result
  keys435: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: true, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard, ac: proj.arrCopy, s0: sselOf(0), s1: sselOf(1), lp: lastPick, fk: focusKind, bar: S.state[9] | 0, play: S.state[0] > 0 };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, base = 1024, items = () => arrParse()[t], press = (q, k) => { frame1(); stPress(q * CW + TOPX + (CW >> 1) + 6, rowY(k) + (ROW >> 1)); };
    // the ordinary case and 435
    select(t, 0); setArrange(true); await wait(300); frame1();
    const n0 = items().length;
    send("w_arrlay", t, base, 16, 0, 0); await wait(400); frame1();
    arrCopyItem(t, items().find((i) => i.at === base)); lastPick = "item"; focusKind = "track";
    send("w_arrseek", 128); await wait(300); cmdK("v"); await wait(500); frame1();
    out.ordinary = items().length === n0 + 2;
    if (out.ordinary) { cmdK("z"); await wait(500); }
    setArrange(false); frame1();
    send("w_sclip", 0, 2, 6); await wait(200); selectStrip(0, 6); if (!(stripSt(0).used >> 6 & 1)) send("w_toggle", -1, 6, 0, 60); await wait(400);
    press(8, 6); await wait(400); cmdK("c"); await wait(200);
    setArrange(true); await wait(200); selectStrip(1, 6); await wait(400); lastPick = "item"; focusKind = "track"; frame1();      // (return B's chosen slot: the engine's answer waited for)
    cmdK("v"); await wait(600); frame1();
    out.lastWords = heard(); out.clipPasted = !!(stripSt(1).used >> 6 & 1) && !/HAS NO ITEMS ON THE TIMELINE/.test(out.lastWords);
    send("w_clipop", -1, 6, 0); send("w_clipop", -2, 6, 0); send("w_sclip", 0, 2, was.s0); send("w_sclip", 1, 2, was.s1); await wait(300);
    send("w_arredit", t, base, 5, 0); await wait(300); setArrange(false); select(t, 0); frame1();
    // 436 (a): the kind as copied
    { const at = 7, to = 6, tt0 = tr(at).type, toU = () => tr(to).used | madeOf(to), te = [...Array(8).keys()].find((q) => q > 0 && !(toU() >> q & 1)), u6 = toU();
      const had = (tr(at).used >> 0) & 1; if (!had) { send("w_toggle", at, 0, 0, 60); await wait(400); }      // (BELL's first clip, a note in it)
      press(at, 0); cmdK("c"); await wait(200);
      send("w_tracktype", at, 3, 0); await wait(500); frame1();
      press(to, te); cmdK("v"); await wait(600); frame1();
      out.notesWords = heard(); out.notesPasted = !!(toU() >> te & 1);
      if (toU() !== u6) { send("w_clipop", to, te, 0); await wait(300); }
      const d = new Float32Array(22050); for (let i = 0; i < d.length; i++) d[i] = 0.2 * Math.sin(i / 9);
      send("w_sample", at, 0, d, "S436AUDIO", 1); send("w_audioclip", at, 1, 0, 0, 0); send("w_cliplen", at, 1, 16); await wait(600); frame1();
      press(at, 1); cmdK("c"); await wait(200);      // (an audio clip)
      for (let i = 0; i < 8 && tr(at).type !== tt0; i++) { send("w_undo", 0); await wait(300); }
      frame1(); press(to, te); cmdK("v"); await wait(600); frame1();
      out.audioWords = heard(); out.audioRefused = out.audioWords === AU_KIND && toU() === u6;
      if (toU() !== u6) { send("w_clipop", to, te, 0); await wait(300); }
      if (!had) { send("w_toggle", at, 0, 0, 60); await wait(300); }
      out.bellBack = tr(at).type === tt0; }
    // 436 (b): Cmd+X on a slot being recorded into
    { const U2 = () => tr(t).used | madeOf(t), e2 = [...Array(8).keys()].find((q) => q > 0 && !(U2() >> q & 1));
      send("w_recclip", t, e2); await wait(600); frame1();
      press(t, e2); cmdK("x"); await wait(400); frame1();
      out.cutWords = heard(); out.cutRefused = recSlot(t, e2) && /IS BEING RECORDED INTO/.test(out.cutWords);
      send("w_rec", 0); send("w_play", 0); await wait(400); if (U2() >> e2 & 1) { send("w_clipop", t, e2, 0); await wait(300); } }
    send("w_arrseek", was.bar); lastPick = was.lp; focusKind = was.fk; proj.arrCopy = was.ac;
    clipboard = was.cb && was.cb.kind === "clip" ? null : was.cb; out.leaves = "the engine's held clip is the test's own (CLIP_HOLD keeps one, outside the undo); a clip copied before the test is copied again to paste it";
    ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); if (was.play) send("w_play", 1); frame1();
    out.leftAsFound = items().length === n0;
    out.ok = out.ordinary && out.clipPasted && out.notesPasted && out.audioRefused && out.bellBack && out.cutRefused && out.leftAsFound;
    window.fdSelfTest.keys435Result = out; console.log("WHAT WAS COPIED LAST, AND THE CLIP AS COPIED page check", JSON.stringify(out));
    return out;
  },
  // 430, 433 and 437 of docs/M0-AUDIT.md (the reader on 418, 415 and 419). 430: with return A shown and BASS's chosen clip an item's own clip
  // (hidden behind it), an undo (the whole project sent anew): return A stays shown. 433: Escape during an Alt copy-drag (Alt held on the key
  // too): nothing copied. 437: a timeline item chosen before the engine has laid it, the engine slow (the lay sent 800 ms later, the project's
  // states coming meanwhile unchanged): still chosen, and chosen when it lands. Ordinary first: an undo with a track shown keeps its choice; an
  // Alt-drag let go copies. -> fdSelfTest.sel430Result
  sel430: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), cmdZ = () => key("z", { metaKey: true });
    const ev = (type, x, y, alt = false) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, altKey: alt })); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, lp: lastPick, fk: focusKind };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, base = 1024, items = () => arrParse()[t], owns = () => model.tracks[t].clips.filter((q) => q.i >= 16).length, U = () => tr(t).used | madeOf(t), u0 = U();
    const settle = async (n = 8) => { for (let i = 0; i < n; i++) { await wait(100); frame1(); } };
    // 430, the ordinary case: an undo with BASS shown
    select(t, 0); setArrange(true); await settle(3);
    const n0 = items().length, o0 = owns();
    send("w_toggle", 2, 0, 15, 90); await wait(300); cmdZ(); await settle();
    out.ordinary = !showMaster && sel.t === t;
    // BASS's chosen clip an item's own clip, return A shown, an undo
    send("w_arrlay", t, base, 16, 0, 0); await settle(4);
    const it = items().find((i) => i.at === base); select(t, 0); const k = it ? arrMakeOwn(t, it, true) : -1; await settle(5);
    out.ownChosen = k >= 16 && sel.c === k;
    selectStrip(0); await settle(3);
    send("w_toggle", 2, 0, 15, 90); await wait(300); cmdZ(); await settle(10);
    out.returnStays = showMaster && strip === 0; out.hiddenKept = sel.t === t;
    select(t, 0); send("w_arredit", t, base, 5, 0); await settle(4);
    // 437: a mark made before the engine has laid its item
    lastPick = "item"; proj.selArr = { t, at: base + 64 }; focusKind = "track";
    await settle(8);      // (800 ms: the project's states come, unchanged)
    out.stillChosen = !!proj.selArr;
    send("w_arrlay", t, base + 64, 16, 0, 0); await settle(6);
    out.chosenLanded = !!proj.selArr && !!arrChosen();
    send("w_arredit", t, base + 64, 5, 0); await settle(4); proj.selArr = null; setArrange(false); await settle(2);
    // 459: an item's own clip chosen, its notes open; by the real Cmd+Z. A note drawn; an unrelated edit on KEYS undone: the choice, the
    // editor and the next note stay on the own clip. Cmd+Z back past the step that made it its own: the choice is the linked clip, the mark
    // on the item; Cmd+Shift+Z: the own clip again (the mirror); undone again, a note makes the item its own anew (send1). Then the same
    // with return A shown, out of sight
    const own459 = async (withReturn) => {
      const r = {}, key2 = (o) => dispatchEvent(new KeyboardEvent("keydown", { key: "z", metaKey: true, bubbles: true, ...o }));
      const draw1 = async (step) => { send("w_toggle", t, sel.c, step, 64); await settle(4); };      // (a note drawn on the clip the editor shows, as the grid sends it)
      select(t, 0); setArrange(true); await settle(3);
      const nS = () => clipOf(model, t, 0).notes.length, n0 = nS();
      send("w_arrlay", t, base + 128, 16, 0, 0); await settle(4);
      const it = items().find((i) => i.at === base + 128); lastPick = "item"; proj.selArr = { t, at: base + 128 }; focusKind = "track"; select(t, 0);
      const k = it ? arrMakeOwn(t, it, true) : -1; await settle(5); ui.tab = 1; frame1();
      const nK = () => clipOf(model, t, k).notes.length;
      await draw1(2); const nk1 = nK();
      if (withReturn) { selectStrip(0); await settle(3); }
      send("w_toggle", 2, 0, 15, 90); await wait(300); gest.begin(); key2(); await settle(10);
      r.stayOwn = sel.t === t && sel.c === k && (!withReturn || (showMaster && strip === 0));
      if (withReturn) { select(t, sel.c); ui.tab = 1; await settle(3); }
      await draw1(5); r.noteOwn = nK() === nk1 + 1 && nS() === n0;
      for (let i = 0; i < 3; i++) { key2(); await settle(6); }      // (the second note, the first, the making its own)
      const back = arrChosen();
      r.linked = sel.c === 0 && !!proj.selArr && !!back && !back.own;
      key2({ shiftKey: true }); await settle(8);
      const fwd = arrChosen(); r.mirror = !!fwd && fwd.own && sel.c === fwd.clip;
      key2(); await settle(8);
      await draw1(7); const it2 = arrChosen(); r.madeAgain = !!it2 && it2.own && nS() === n0;
      for (let i = 0; i < 6 && items().some((q) => q.at === base + 128); i++) { key2(); await settle(5); }      // (the note, its making, the lay)
      if (items().some((q) => q.at === base + 128)) { send("w_arredit", t, base + 128, 5, 0); await settle(4); }
      proj.selArr = null; proj.ownTo = null; ui.tab = 0;
      return r;
    };
    const a459 = await own459(false), b459 = await own459(true);
    out.own459 = a459; out.ownRet459 = b459;
    out.ownKept = a459.stayOwn && a459.noteOwn && a459.linked && a459.mirror && a459.madeAgain;
    out.ownKeptRet = b459.stayOwn && b459.noteOwn && b459.linked && b459.mirror && b459.madeAgain;
    setArrange(false); await settle(2);
    // 433: Escape during an Alt copy-drag; the ordinary case first, an Alt-drag let go copies
    const slot = (k2) => { frame1(); return { x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k2) + (ROW >> 1) }; };
    const [e1, e2] = [...Array(8).keys()].filter((q) => q > 0 && !(U() >> q & 1));
    const altDrag = async (to, esc) => { const a = slot(0), b = slot(to); ev("pointermove", a.x, a.y, true); ev("pointerdown", a.x, a.y, true); ev("pointermove", a.x + 4, a.y + 1, true); ev("pointermove", b.x, b.y, true); frame1();
      if (esc) { key("Escape", { altKey: true }); ev("pointermove", b.x + 2, b.y, true); } ev("pointerup", b.x, b.y, true); await settle(5); };
    select(t, 0); await altDrag(e1, false); out.altCopied = !!(U() >> e1 & 1);
    await altDrag(e2, true); out.escAlt = !(U() >> e2 & 1) && !carry;
    for (const q of [e1, e2]) if (U() >> q & 1 && !(u0 >> q & 1)) { send("w_clipop", t, q, 0); await wait(200); }
    dispatchEvent(new KeyboardEvent("keyup", { key: "Alt", bubbles: true }));
    lastPick = was.lp; focusKind = was.fk; ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = U() === u0 && items().length === n0 && owns() === o0;
    out.ok = out.ordinary && out.ownChosen && out.returnStays && out.hiddenKept && out.stillChosen && out.chosenLanded && out.ownKept && out.ownKeptRet && out.altCopied && out.escAlt && out.leftAsFound;
    window.fdSelfTest.sel430Result = out; console.log("A RETURN THROUGH AN UNDO, ESCAPE WITH ALT, A MARK BEFORE ITS ITEM page check", JSON.stringify(out));
    return out;
  },
  // 447 and 450 of docs/M0-AUDIT.md (the second reader). 447: two undos in a row, as the Move's arrive (the whole project each time, no
  // fetch): the second brings pad 1's sound back, and its file is kept under it again. 450: on its own track, an audio clip copied from BELL,
  // BELL made a synth, pasted onto BELL: refused; a note clip copied from BELL, BELL made an audio track, pasted onto BELL: refused. Ordinary
  // first: one undo brings the file back; a note clip pasted on its own synth track. -> fdSelfTest.two447Result
  two447: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: true, bubbles: true }));
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    if (kt === undefined) { out.ok = false; out.noKit = true; return out; }
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard }, wasU = new Map(userSamples), wasA = new Map(samplesAside);
    const d = new Float32Array(4410); for (let i = 0; i < d.length; i++) d[i] = 0.45 * Math.sin(i / 6);
    const here = () => (userSamples.get(kt + ":0") || {}).name === "SMP447", uB = tr(1).used | madeOf(1);      // (BASS's slots: no undo of the test's reaches before it)
    // the ordinary case: one undo
    putSound(kt, 0, d, "SMP447"); await wait(400); send("w_padclear", kt, 0); await wait(500);
    send("w_undo", 0); await wait(700); out.oneUndo = here();
    // two undos in a row, each arriving as the whole project (a snapshot, which carries no rev), as from the Move: the page's own deltas
    // turned into asks for the whole project while it runs
    send("w_padclear", kt, 0); await wait(400); send("w_toggle", 2, 0, 15, 90); await wait(500);
    const h = node.port.onmessage;
    node.port.onmessage = (e) => { if (e.data && e.data.delta) { node.port.postMessage({ want: "snapshot" }); return h({ data: { ...e.data, delta: undefined } }); } return h(e); };
    try { send("w_undo", 0); await wait(600); send("w_undo", 0); await wait(700); out.revAfter = String(model.rev); }
    finally { node.port.onmessage = h; }      // (451)
    out.twoUndos = here();
    send("w_undo", 0); await wait(400);      // (the sound: its first clear was undone already, the second clear and KEYS's step by the two undos)
    userSamples.clear(); for (const [k, q] of wasU) userSamples.set(k, q); samplesAside.clear(); for (const [k, q] of wasA) samplesAside.set(k, q); keepSamples();
    // 450: on its own track
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; frame1();
    const at = 7, tt0 = tr(at).type, U = () => tr(at).used | madeOf(at), u0 = U(), press = (q, k) => { frame1(); stPress(q * CW + TOPX + (CW >> 1) + 6, rowY(k) + (ROW >> 1)); };
    const [f1, f2] = [...Array(8).keys()].filter((q) => q > 0 && !(U() >> q & 1));
    send("w_toggle", at, f1, 0, 60); await wait(400); press(at, f1); cmdK("c"); await wait(200);
    press(at, f2); cmdK("v"); await wait(600); out.ordinary = !!(U() >> f2 & 1);
    if (U() >> f2 & 1) { send("w_clipop", at, f2, 0); await wait(300); }
    send("w_tracktype", at, 3, 0); await wait(500); frame1();
    press(at, f2); cmdK("v"); await wait(600); frame1();
    out.notesWords = heard(); out.notesRefused = !(U() >> f2 & 1);
    if (U() >> f2 & 1) { send("w_clipop", at, f2, 0); await wait(300); }
    const a = new Float32Array(22050); for (let i = 0; i < a.length; i++) a[i] = 0.2 * Math.sin(i / 9);
    send("w_sample", at, 0, a, "S450AUDIO", 1); send("w_audioclip", at, f2, 0, 0, 0); send("w_cliplen", at, f2, 16); await wait(600); frame1();
    press(at, f2); cmdK("c"); await wait(200);
    for (let i = 0; i < 8 && tr(at).type !== tt0; i++) { send("w_undo", 0); await wait(300); }
    const f3 = [...Array(8).keys()].find((q) => q > 0 && !(U() >> q & 1) && q !== f1);
    frame1(); press(at, f3); cmdK("v"); await wait(600); frame1();
    out.audioWords = heard(); out.audioRefused = !(U() >> f3 & 1);
    if (U() >> f3 & 1) { send("w_clipop", at, f3, 0); await wait(300); }
    send("w_toggle", at, f1, 0, 60); await wait(300); if (U() >> f1 & 1 && !(u0 >> f1 & 1)) { send("w_clipop", at, f1, 0); await wait(300); }
    clipboard = was.cb && was.cb.kind === "clip" ? null : was.cb; out.leaves = "the engine's held clip is the test's own (CLIP_HOLD keeps one, outside the undo)";
    ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = tr(at).type === tt0 && U() === u0 && sel.t === was.t && sel.c === was.c && showMaster === was.sm && !/SMP447/.test(JSON.stringify(model.tracks[kt].devices)) && uB === (tr(1).used | madeOf(1));
    out.ok = out.oneUndo && out.twoUndos && out.ordinary && out.notesRefused && out.audioRefused && out.leftAsFound;
    window.fdSelfTest.two447Result = out; console.log("TWO UNDOS IN A ROW; A CLIP'S KIND ON ITS OWN TRACK page check", JSON.stringify(out));
    return out;
  },
  // 445 and 449 of docs/M0-AUDIT.md (the second reader). 445: BASS's clip with a lock on its instrument pasted onto the kit. Ordinary first:
  // said with "1 LOCK DID NOT FIT". (a) Refused (its answer stood in for, by its id): nothing said of it. (b) A paste held back (the link
  // slow): nothing said while it has no answer, however long; said with its count once its answer comes (no clock decides, docs/REFACTOR-SPEC.md
  // phase 1). (c) A paste across tracks, then one on its own track refused, in the engine's order: the first said with its count, the second's
  // own entry taken by the refusal.
  // 449: a project made new or the demo (`projectReplaced`, as FILE > NEW PROJECT and THE DEMO call it, its commands withheld): a wait and a
  // recording of the project before are forgotten. And one opened or made new at the Move (a snapshot of another epoch, stood in for): the
  // same. -> fdSelfTest.land445Result
  land445: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: true, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; select(1, 0); frame1();
    const t = 1, kt = [...Array(8).keys()].find((q) => tr(q).type === 2), U = (q) => tr(q).used | madeOf(q), u0 = U(t), k0 = U(kt);
    const press = (q, k) => { frame1(); stPress(q * CW + TOPX + (CW >> 1) + 6, rowY(k) + (ROW >> 1)); };
    const src = (model.tracks[t].devices || []).find((d) => d.role === "src"), [e1, e2] = [...Array(8).keys()].filter((q) => q > 0 && !(U(t) >> q & 1));
    const [ka, kb, kc, kd] = [...Array(8).keys()].filter((q) => q > 0 && !(U(kt) >> q & 1));
    const said = (l0) => PAGE_LOG.slice(l0).flatMap((l) => l.match(/PASTED INTO CLIP \d+ OF [^.]*\./g) || []);
    send("w_toggle", t, e1, 0, 60); send("w_lockput", t, e1, 0, src.id, 0, 0.3); await wait(400);
    press(t, e1); cmdK("c"); await wait(200);
    const h = node.port.onmessage, pm = node.port.postMessage;
    // the ordinary case
    let l0 = PAGE_LOG.length; press(kt, ka); cmdK("v"); await wait(1300);
    out.ordinary = said(l0).length === 1 && /1 LOCK DID NOT FIT/.test(said(l0)[0]);
    // (a) refused
    l0 = PAGE_LOG.length;
    try { node.port.postMessage = function (m, x) { if (m && m.name === "CLIP_PUT") { setTimeout(() => h(fakeNo(m, FD_E_REFUSED, "Nothing is pasted there")), 30); return; } return pm.call(this, m, x); };
      press(kt, kb); cmdK("v"); await wait(200); } finally { node.port.postMessage = pm; }
    await wait(1300); out.refusedQuiet = said(l0).length === 0;
    // (b) held back: nothing said while it waits; said with its count when its answer comes
    l0 = PAGE_LOG.length; let held = null;
    try { node.port.postMessage = function (m, x) { if (m && m.name === "CLIP_PUT" && !held) { held = [m, x]; return; } return pm.call(this, m, x); };
      press(kt, kb); cmdK("v"); await wait(1300); } finally { node.port.postMessage = pm; }
    out.slowWaits = said(l0).length === 0;
    if (held) { pm.call(node.port, held[0], held[1]); await wait(500); }
    out.wSlow = said(l0).join(" | "); out.slowSaid = said(l0).length === 1 && /, 1 LOCK DID NOT FIT\./.test(out.wSlow);
    // (c) a paste across tracks, then a paste on its own track refused, in the order the engine answers them (the first landed before the
    // refusal comes): the first said with its count; the second has an entry of its own, which the refusal takes, nothing said for it
    l0 = PAGE_LOG.length; let n = 0, yEntry = false;
    try { node.port.postMessage = function (m, x) { if (m && m.name === "CLIP_PUT" && ++n === 2) { setTimeout(() => { yEntry = proj.landWaits.some((q) => q.quiet && q.said == null); }, 0); setTimeout(() => h(fakeNo(m, FD_E_REFUSED, "Nothing is pasted there")), 30); return; } return pm.call(this, m, x); };
      press(kt, kc); cmdK("v"); await wait(400); press(t, e2); cmdK("v"); await wait(1500); } finally { node.port.postMessage = pm; }
    out.wFirst = said(l0).join(" | "); out.firstKept = said(l0).some((w) => /OF KIT, 1 LOCK DID NOT FIT/.test(w));
    out.ownEntry = yEntry; out.noneLeft = !proj.landWaits.some((q) => q.said == null);
    // 449: a project made new or the demo
    const realWaits = proj.landWaits, realRecs = proj.recNews, wasU = new Map(userSamples), wasA = new Map(samplesAside), l1 = PAGE_LOG.length;
    proj.landWaits = []; proj.recNews = [];
    landSay(nextId(), kt, kd, 3, "LAND449 SHOULD NOT BE SAID"); proj.recNews.push({ t: 2, c: 7, seen: true, step: 4, at: performance.now() - 5000, live: true });
    keepHeld = true;
    try { node.port.postMessage = function (m, x) { if (m && (m.fresh || m.name === "PROJECT_NEW" || m.name === "PROJECT_DEMO")) return; return pm.call(this, m, x); };
      if (typeof projectReplaced === "function") projectReplaced("w_newempty", "A NEW PROJECT"); }
    finally { node.port.postMessage = pm; userSamples.clear(); for (const [k, q] of wasU) userSamples.set(k, q); samplesAside.clear(); for (const [k, q] of wasA) samplesAside.set(k, q); keepHeld = false; keepSamples(); }
    await wait(1500);
    out.newQuiet = typeof projectReplaced === "function" && !PAGE_LOG.slice(l1).some((l) => /LAND449|CLIP 8 OF/.test(l)) && !proj.landWaits.length && !proj.recNews.length;
    // 449 at the Move: a snapshot of another epoch, as the host sends when a project is opened or made new there; then one of the same epoch
    const l2 = PAGE_LOG.length, ep0 = epochSeen;
    landSay(nextId(), kt, kd, 3, "LAND449M SHOULD NOT BE SAID"); proj.recNews.push({ t: 2, c: 7, seen: true, step: 4, at: performance.now() - 5000, live: true });
    const text = new TextEncoder().encode(JSON.stringify(model)), rv = model.rev;
    h({ data: { snapshot: text.slice(), epoch: (ep0 + 1) >>> 0, rev: rv } });
    out.moveGone = !proj.landWaits.length && !proj.recNews.length;
    landSay(nextId(), kt, kd, 3, "LAND449S"); h({ data: { snapshot: text.slice(), epoch: (ep0 + 1) >>> 0, rev: rv } });
    out.sameKept = proj.landWaits.length === 1; proj.landWaits = [];
    epochSeen = ep0; node.port.postMessage({ want: "snapshot" }); await wait(1300);      // (the page's own copy again, of the engine's epoch)
    out.moveQuiet = !PAGE_LOG.slice(l2).some((l) => /LAND449|CLIP 8 OF/.test(l)) && epochSeen === ep0;
    proj.landWaits = realWaits; proj.recNews = realRecs;
    for (const k of [ka, kb, kc, kd]) if (U(kt) >> k & 1 && !(k0 >> k & 1)) { send("w_clipop", kt, k, 0); await wait(200); }
    for (const k of [e1, e2]) if (U(t) >> k & 1 && !(u0 >> k & 1)) { send("w_clipop", t, k, 0); await wait(200); }
    clipboard = was.cb && was.cb.kind === "clip" ? null : was.cb; out.leaves = "the engine's held clip is the test's own (CLIP_HOLD keeps one, outside the undo)";
    ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = U(t) === u0 && U(kt) === k0 && sel.t === was.t && sel.c === was.c && showMaster === was.sm;
    out.ok = out.ordinary && out.refusedQuiet && out.slowWaits && out.slowSaid && out.firstKept && out.ownEntry && out.noneLeft && out.newQuiet && out.moveGone && out.sameKept && out.moveQuiet && out.leftAsFound;
    window.fdSelfTest.land445Result = out; console.log("A PASTE'S WORDS AND ITS REFUSAL; A PROJECT MADE NEW page check", JSON.stringify(out));
    return out;
  },
  // Every command has its answer, by its id (docs/REFACTOR-SPEC.md, phase 1). Ordinary first: a clip pasted across tracks, said with its
  // count, its id answered and gone from `pending`. Then two pastes onto the kit sent together, the first refused by a faked answer that comes
  // after the second was sent: the second's words still said, nothing said for the first but its refusal, `pending` holding neither.
  // -> fdSelfTest.answer1Result
  answer1: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: true, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; select(1, 0); frame1();
    const t = 1, kt = [...Array(8).keys()].find((q) => tr(q).type === 2), U = (q) => tr(q).used | madeOf(q), u0 = U(t), k0 = U(kt);
    const press = (q, k) => { frame1(); stPress(q * CW + TOPX + (CW >> 1) + 6, rowY(k) + (ROW >> 1)); };
    const src = (model.tracks[t].devices || []).find((d) => d.role === "src"), e1 = [...Array(8).keys()].find((q) => q > 0 && !(U(t) >> q & 1));
    const [ka, kb, kc] = [...Array(8).keys()].filter((q) => q > 0 && !(U(kt) >> q & 1));
    const said = (l0) => PAGE_LOG.slice(l0).flatMap((l) => l.match(/PASTED INTO CLIP \d+ OF [^.]*\./g) || []);
    send("w_toggle", t, e1, 0, 60); send("w_lockput", t, e1, 0, src.id, 0, 0.3); await wait(400);
    press(t, e1); cmdK("c"); await wait(200);
    const h = node.port.onmessage, pm = node.port.postMessage;
    // the ordinary case
    let l0 = PAGE_LOG.length; press(kt, ka); cmdK("v"); const id0 = sentId; await wait(600);
    out.ordinary = said(l0).length === 1 && /, 1 LOCK DID NOT FIT\./.test(said(l0)[0]) && !pending.has(id0);
    // two together, the first refused after the second is sent
    l0 = PAGE_LOG.length; let first = null, ids = [];
    try {
      node.port.postMessage = function (m, x) { if (m && m.name === "CLIP_PUT") { ids.push(m.id); if (!first) { first = m; setTimeout(() => h(fakeNo(m, FD_E_REFUSED, "Nothing is pasted there")), 60); return; } } return pm.call(this, m, x); };
      press(kt, kb); cmdK("v"); press(kt, kc); cmdK("v"); await wait(30);
      out.bothWait = proj.landWaits.filter((q) => ids.includes(q.id)).length === 2;
      await wait(600);
    } finally { node.port.postMessage = pm; }
    const w = said(l0);
    out.wTwo = w.join(" | "); out.secondSaid = w.length === 1 && w[0].startsWith("PASTED INTO CLIP " + (kc + 1) + " OF") && /, 1 LOCK DID NOT FIT\./.test(w[0]);
    out.refusalSaid = PAGE_LOG.slice(l0).some((l) => /NOTHING IS PASTED THERE\./.test(l));
    out.idsDiffer = ids.length === 2 && ids[0] !== ids[1] && ids.every((i) => i > 0);
    out.noneLeft = !ids.some((i) => pending.has(i)) && !proj.landWaits.some((q) => ids.includes(q.id));
    for (const k of [ka, kb, kc]) if (U(kt) >> k & 1 && !(k0 >> k & 1)) { send("w_clipop", kt, k, 0); await wait(200); }
    send("w_clipop", t, e1, 0); await wait(400);
    clipboard = was.cb && was.cb.kind === "clip" ? null : was.cb; out.leaves = "the engine's held clip is the test's own (CLIP_HOLD keeps one, outside the undo)";
    ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = U(t) === u0 && U(kt) === k0 && sel.t === was.t && sel.c === was.c && showMaster === was.sm;
    out.ok = out.ordinary && out.bothWait && out.secondSaid && out.refusalSaid && out.idsDiffer && out.noneLeft && out.leftAsFound;
    window.fdSelfTest.answer1Result = out; console.log("EVERY COMMAND ANSWERED BY ITS ID page check", JSON.stringify(out));
    return out;
  },
  // LINK IT TO ITS CLIP AGAIN (docs/M0-AUDIT.md 503, 504). An item on BASS made its own: the item's menu offers the row, and its words are
  // said only once its answer has come, not when it is picked. Made its own again, then its session clip deleted: the own clip's session clip
  // is gone (src 255, the owner's answer 6), and the menu has no LINK row. -> fdSelfTest.link504Result
  link504: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {};
    const t = 1, U = () => tr(t).used | madeOf(t), u0 = U(), n0 = (model.tracks[t].items || []).length, e = [...Array(16).keys()].find((q) => q > 0 && !(U() >> q & 1));
    const bar = 60, at = bar * 16, item = () => arrParse()[t].find((i) => i.at === at), rows = () => (menu ? menu.items.filter((q) => !q.sep).map((q) => q.label) : []);
    const linked = (l0) => PAGE_LOG.slice(l0).some((l) => /IS LINKED TO ITS SESSION CLIP AGAIN/.test(l));
    try {
      send("w_toggle", t, e, 0, 60); await wait(300);
      send("w_arrput", t, bar, 1, e); await wait(300);
      send("w_arredit", t, at, 6, 0); await wait(400);
      let it = item();
      out.own = !!it && !!it.own && (clipOf(model, t, it.clip).src | 0) === e;
      itemMenu(t, it, at); out.offered = rows().includes("LINK IT TO ITS CLIP AGAIN");
      { const q = menu && menu.items.find((r) => r.label === "LINK IT TO ITS CLIP AGAIN"), l0 = PAGE_LOG.length; menu = null;
        if (q) q.pick(); out.notYet = !linked(l0); await wait(500); out.saidAfter = linked(l0); }
      it = item(); out.linkedAgain = !!it && !it.own && it.clip === e;
      send("w_arredit", t, at, 6, 0); await wait(400);
      send("w_clipop", t, e, 0); await wait(400);
      it = item(); out.src255 = !!it && !!it.own && (clipOf(model, t, it.clip).src | 0) === 255;
      itemMenu(t, it, at); out.hidden = !rows().includes("LINK IT TO ITS CLIP AGAIN") && rows().includes("DELETE"); menu = null;
    } finally {
      menu = null;
      if (item()) { send("w_arredit", t, at, 5, 0); await wait(300); }
      if (U() >> e & 1 && !(u0 >> e & 1)) { send("w_clipop", t, e, 0); await wait(300); }
    }
    out.leftAsFound = U() === u0 && (model.tracks[t].items || []).length === n0;
    out.ok = out.own && out.offered && out.notYet && out.saidAfter && out.linkedAgain && out.src255 && out.hidden && out.leftAsFound;
    window.fdSelfTest.link504Result = out; console.log("LINK IT TO ITS CLIP AGAIN page check", JSON.stringify(out));
    return out;
  },
  // Item 1 of docs/PAGE-CLIPS-SPEC.md, a clip dragged to another slot (docs/M0-AUDIT.md 369). Ordinary first: a press on a clip's slot that does not
  // move chooses it, nothing moved. Then by pointer drags: BASS's clip to an empty slot (moved, one Cmd+Z puts both back), with Alt (copied, the
  // tag "+ "), onto a slot that holds a clip (replaced), onto the kit with a lock that does not fit (counted), onto a return (refused), Escape
  // while carried, let go on itself, let go outside the slots, a recording slot not carried, and among the returns. -> fdSelfTest.drag1Result
  drag1: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), cmdK = (k, o = {}) => key(k, { metaKey: true, ...o });
    const ev = (type, x, y, alt = false) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, altKey: alt })); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, strips: ui.strips, s0: sselOf(0), s1: sselOf(1) };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; ui.strips = true; select(1, 0); frame1();
    const t = 1, used = (q = t) => tr(q).used | madeOf(q), u0 = used(), Q = (k, q = t) => clipOf(model, q, k), notes = (k, q = t) => Q(k, q).notes.length;
    const slot = (col, k) => { frame1(); return { x: col * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) }; };
    // a press on (col, k), moved past the drag distance and over (col2, k2) (or the point p2), then let go; esc: Escape while carried, and the
    // pointer moved again after it (nothing is carried again in that press, S1)
    const dragTo = async (col, k, col2, k2, o = {}) => { const a = slot(col, k), b = o.p2 || slot(col2, k2); ev("pointermove", a.x, a.y); ev("pointerdown", a.x, a.y); ev("pointermove", a.x + 4, a.y + 1, o.alt); ev("pointermove", b.x, b.y, o.alt); frame1(); out.tagSeen = out.tagSeen || !!(carry && carry.clip); if (o.look) o.look(); if (o.esc) { key("Escape"); frame1(); ev("pointermove", b.x + 3, b.y + 1, o.alt); ev("pointermove", b.x, b.y, o.alt); frame1(); out.escCarried = !!(carry && carry.clip); } ev("pointerup", b.x, b.y, o.alt); await wait(o.ms || 500); frame1(); };
    const empties = [...Array(8).keys()].filter((q) => q > 0 && !(used() >> q & 1)), [e1, e2, e3] = empties, n0 = notes(0), c0 = JSON.stringify(Q(0));
    // the ordinary case: a press that does not move chooses the slot
    { const p = slot(t, e1); stPress(p.x, p.y); frame1(); out.chosen = sel.t === t && sel.c === e1 && used() === u0; }
    // moved to an empty slot; one Cmd+Z puts both back
    select(t, 0); frame1();
    let tagCol = null;
    await dragTo(t, 0, t, e1, { look: () => { const to = typeof slotAt === "function" ? slotAt() : null; tagCol = to ? [to.t, to.k] : null; } });
    out.moved = notes(e1) === n0 && n0 > 0 && !(used() >> 0 & 1); out.wMoved = heard(); out.underPointer = !!tagCol && tagCol[0] === t && tagCol[1] === e1;
    out.followed = sel.t === t && sel.c === e1;
    cmdK("z"); await wait(500); frame1(); out.undoBoth = JSON.stringify(Q(0)) === c0 && !(used() >> e1 & 1);
    // with Alt: a copy, the tag "+ "
    let tag = "";
    await dragTo(t, 0, t, e2, { alt: true, look: () => { tag = (altHeld ? "+ " : "") + (carry && carry.label || ""); } });
    out.copied = notes(e2) === n0 && notes(0) === n0; out.wCopied = heard(); out.plusTag = /^\+ \S/.test(tag);
    // onto a slot that holds a clip: it is replaced
    send("w_toggle", t, e3, 3, 72); await wait(300);
    await dragTo(t, e2, t, e3);
    out.replaced = notes(e3) === n0 && !(used() >> e2 & 1);
    // onto the kit: a lock on BASS's instrument, which the kit has not, does not fit, and is counted
    { const src = (model.tracks[t].devices || []).find((d) => d.role === "src"), kt = [...Array(8).keys()].find((q) => tr(q).type === 2), ke = kt === undefined ? -1 : [...Array(8).keys()].find((q) => q > 0 && !(used(kt) >> q & 1));
      if (src && ke >= 0) {
        send("w_lockput", t, e3, 0, src.id, 0, 0.3); await wait(400);
        await dragTo(t, e3, kt, ke, { ms: 1000 });
        out.wLock = heard(); out.lockCounted = new RegExp("^" + clipName(t, e3).replace(/[^A-Z0-9 ]/g, ".") + " OF .* MOVED TO SLOT " + (ke + 1) + " OF .*, 1 LOCK DID NOT FIT\\.").test(out.wLock) || /MOVED TO SLOT \d+ OF .*, 1 LOCK DID NOT FIT\./.test(out.wLock);
        out.kitHas = !!(used(kt) >> ke & 1) && !(used() >> e3 & 1);
        send("w_clipop", kt, ke, 0); await wait(300);
      } }
    // onto a return: refused, nothing changed
    await dragTo(t, 0, 8, e1);
    out.refusedRet = /HOLDS NOTES: IT IS PASTED ONTO A TRACK/.test(heard()) && notes(0) === n0 && !(stripSt(0).used >> e1 & 1);
    // Escape while carried, let go on itself, let go outside the slots: nothing changes
    const before = used() + ":" + JSON.stringify(Q(0));
    const escSel = sel.t + ":" + sel.c, escPlay = tr(t).clip, escMenu = !!menu;
    await dragTo(t, 0, t, e1, { esc: true }); out.escNothing = used() + ":" + JSON.stringify(Q(0)) === before && !carry && !out.escCarried;
    out.escNoClick = sel.t + ":" + sel.c === escSel && tr(t).clip === escPlay && !!menu === escMenu;      // (the dead press's let-go: no click on the slot under it, nothing chosen, launched or opened)
    await dragTo(t, 0, t, 0, { p2: { ...slot(t, 0), x: slot(t, 0).x + 8 } }); out.selfNothing = used() + ":" + JSON.stringify(Q(0)) === before;
    await dragTo(t, 0, 0, 0, { p2: { x: TOPX + 4, y: SY + 4 } }); out.outNothing = used() + ":" + JSON.stringify(Q(0)) === before;
    // a recording slot is not carried
    send("w_recclip", t, e1); await wait(400); frame1();
    let recCarry = true; await dragTo(t, e1, t, e2, { look: () => { recCarry = !!(carry && carry.clip); } });
    out.recNotCarried = !recCarry && !(used() >> e2 & 1);
    send("w_rec", 0); send("w_play", 0); await wait(400); send("w_clipop", t, e1, 0); await wait(300);
    // among the returns: return A's clip to another of its slots
    { send("w_sclip", 0, 2, 6); await wait(200); selectStrip(0, 6); if (!(stripSt(0).used >> 6 & 1)) send("w_toggle", -1, 6, 0, 60); await wait(400);
      await dragTo(8, 6, 8, 7);
      out.retMoved = !!(stripSt(0).used >> 7 & 1) && !(stripSt(0).used >> 6 & 1); out.wRet = heard();
      await dragTo(8, 7, 9, 7); out.retAcross = !!(stripSt(1).used >> 7 & 1) && !(stripSt(0).used >> 7 & 1);
      send("w_clipop", -2, 7, 0); await wait(300); }
    // put back
    for (const k of [e1, e2, e3]) if ((used() >> k & 1) && !(u0 >> k & 1)) { send("w_clipop", t, k, 0); await wait(200); }
    send("w_sclip", 0, 2, was.s0); send("w_sclip", 1, 2, was.s1); await wait(400);
    ui.tab = was.tab; ui.strips = was.strips; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = used() === u0 && JSON.stringify(Q(0)) === c0;
    out.ok = out.chosen && out.moved && /^.* OF .* MOVED TO SLOT \d+\.$/.test(out.wMoved) && out.underPointer && out.undoBoth && out.copied && / COPIED TO SLOT \d+\.$/.test(out.wCopied) && out.plusTag
      && out.replaced && out.lockCounted && out.kitHas && out.refusedRet && out.escNothing && out.escNoClick && out.selfNothing && out.outNothing && out.recNotCarried && out.retMoved && out.retAcross && out.leftAsFound;
    window.fdSelfTest.drag1Result = out; console.log("A CLIP DRAGGED TO ANOTHER SLOT page check", JSON.stringify(out));
    return out;
  },
  // S5 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 418): with a return shown, the hidden track's chosen clip dragged to another slot of its track.
  // Ordinary first: with BASS shown, its chosen clip dragged: chosen where it lands. Then return A shown, BASS's chosen clip dragged: the clip
  // moved, return A still shown, BASS's choice where the clip landed (the engine's, taken up out of sight). -> fdSelfTest.drag418Result
  drag418: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o }));
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, strips: ui.strips };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; ui.strips = true; select(1, 0); frame1();
    const t = 1, used = () => tr(t).used | madeOf(t), u0 = used(), c0 = JSON.stringify(clipOf(model, t, 0));
    const slot = (k) => { frame1(); return { x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) }; };
    const dragTo = async (k, k2) => { const a = slot(k), b = slot(k2); ev("pointermove", a.x, a.y); ev("pointerdown", a.x, a.y); ev("pointermove", a.x + 4, a.y + 1); ev("pointermove", b.x, b.y); frame1(); ev("pointerup", b.x, b.y);
      for (let i = 0; i < 12; i++) { await wait(100); frame1(); } };
    const [e1, e2] = [...Array(8).keys()].filter((q) => q > 0 && !(used() >> q & 1));
    // the ordinary case
    await dragTo(0, e1); out.trackFollowed = !showMaster && sel.t === t && sel.c === e1 && !(used() >> 0 & 1);
    key("z", { metaKey: true }); await wait(600); frame1(); select(t, 0); for (let i = 0; i < 6; i++) { await wait(100); frame1(); }
    out.back = JSON.stringify(clipOf(model, t, 0)) === c0;
    // return A shown, BASS's chosen clip dragged
    selectStrip(0); for (let i = 0; i < 4; i++) { await wait(100); frame1(); }
    out.hiddenChosen = showMaster && strip === 0 && sel.t === t && sel.c === 0;
    await dragTo(0, e2);
    out.moved = !!(used() >> e2 & 1) && !(used() >> 0 & 1);
    out.returnStays = showMaster && strip === 0;
    out.hiddenFollowed = sel.t === t && sel.c === e2;
    key("z", { metaKey: true }); for (let i = 0; i < 8; i++) { await wait(100); frame1(); }
    out.returnStaysUndo = showMaster && strip === 0;
    ui.tab = was.tab; ui.strips = was.strips; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = used() === u0 && JSON.stringify(clipOf(model, t, 0)) === c0;
    out.ok = out.trackFollowed && out.back && out.hiddenChosen && out.moved && out.returnStays && out.hiddenFollowed && out.returnStaysUndo && out.leftAsFound;
    window.fdSelfTest.drag418Result = out; console.log("A HIDDEN TRACK'S CHOSEN CLIP DRAGGED page check", JSON.stringify(out));
    return out;
  },
  // S4 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 419): Delete after an undo takes only what is drawn as chosen. Ordinary first: an item chosen,
  // Delete takes it. Then an item moved from bar 1 to step 17 and chosen there, Cmd+Z puts it back at bar 1 (over step 17, not drawn as
  // chosen): the mark is dropped and Delete takes nothing. A lane's point moved from 8 to 12 and chosen, Cmd+Z: the mark dropped, Delete
  // says nothing deleted. -> fdSelfTest.del419Result
  del419: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, fk: focusKind, lp: lastPick, sh: stepsHeld, sd: seldev, gf: gridFocus };
    if (showMaster) { showMaster = false; strip = -1; }
    select(1, 0); setArrange(true); await wait(300); frame1();
    const t = 1, items = () => arrParse()[t], n0 = items().length, base = 1024;      // (far along the timeline: clear of the demo's items)
    const choose = (at) => { lastPick = "item"; proj.selArr = { t, at }; focusKind = "track"; }, nd0 = model.tracks[t].devices.length;
    // the ordinary case
    send("w_arrlay", t, base, 32, 0, 0); await wait(400); frame1(); choose(base);
    key("Delete"); await wait(400); frame1(); out.ordinary = items().length === n0;
    // moved, chosen where it landed, undone
    send("w_arrlay", t, base, 32, 0, 0); await wait(400);
    send("w_arredit", t, base, 0, base + 16); await wait(400); choose(base + 16); frame1();
    out.movedChosen = !!arrChosen();
    key("z", { metaKey: true }); for (let i = 0; i < 6; i++) { await wait(100); frame1(); }
    out.backAt = items().some((i) => i.at === base);
    out.itemMarkDropped = !proj.selArr;
    key("Delete"); await wait(400); frame1();
    out.itemKept = items().some((i) => i.at === base); out.devsKept = model.tracks[t].devices.length === nd0;
    send("w_arredit", t, base, 5, 0); await wait(400);
    // a lane's point
    const id = 0, ln = () => laneOf(t, 0, id), pts = () => lanePts(t, ln()).map((q) => q[0]).join();      // (id: the mixer's LEVEL, its lane by number: 525)
    const p0 = pts();
    send("w_arrlane", t, 0, id, base + 8, 0.5); await wait(400); gest.begin();
    send("w_arrlane", t, 1, id, base + 8); send("w_arrlane", t, 0, id, base + 12, 0.5); await wait(400);      // (moved: as a point's drag sends it, one gesture)
    lastPick = "point"; proj.selPt = { t, id: ln(), pos: base + 12 }; frame1();
    key("z", { metaKey: true }); for (let i = 0; i < 6; i++) { await wait(100); frame1(); }
    out.ptBack = lanePts(t, ln()).some((q) => q[0] === base + 8);
    out.ptMarkDropped = !proj.selPt;
    flash = { text: "", until: 0 }; key("Delete"); await wait(400); frame1();
    out.ptWords = heard(); out.ptNoFalseWords = !/POINT AT .* IS/.test(out.ptWords) && model.tracks[t].devices.length === nd0;
    send("w_arrlane", t, 1, id, base + 8); await wait(300);
    proj.selArr = null; proj.selPt = null; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st);
    focusKind = was.fk; lastPick = was.lp; stepsHeld = was.sh; seldev = was.sd; gridFocus = was.gf; frame1();
    out.leftAsFound = items().length === n0 && pts() === p0;
    out.ok = out.ordinary && out.movedChosen && out.backAt && out.itemMarkDropped && out.itemKept && out.devsKept && out.ptBack && out.ptMarkDropped && out.ptNoFalseWords && out.leftAsFound;
    window.fdSelfTest.del419Result = out; console.log("DELETE AFTER AN UNDO page check", JSON.stringify(out));
    return out;
  },
  // S11 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 420): Cmd+V after the item list's COPY, with a return shown, lays no item on the hidden track.
  // Ordinary first: an item copied by its list's COPY, Cmd+V with BASS shown lays it at the playhead. Then return A shown: Cmd+V is refused in
  // words, BASS's timeline unchanged. -> fdSelfTest.paste420Result
  paste420: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: true, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, ac: proj.arrCopy, bar: S.state[9] | 0, lp: lastPick, fk: focusKind };
    if (showMaster) { showMaster = false; strip = -1; }
    select(1, 0); setArrange(true); await wait(300); frame1();
    const t = 1, items = () => arrParse()[t], n0 = items().length, base = 1024;
    send("w_arrlay", t, base, 16, 0, 0); await wait(400); frame1();
    const it = items().find((i) => i.at === base);
    arrCopyItem(t, it); lastPick = "item"; proj.selArr = { t, at: base };      // (the item list's COPY row)
    send("w_arrseek", 128); await wait(300); frame1();
    cmdK("v"); await wait(500); frame1();
    out.ordinary = items().length === n0 + 2;
    if (out.ordinary) { cmdK("z"); await wait(500); frame1(); }
    selectStrip(0); frame1(); lastPick = "item"; focusKind = "track";
    const n1 = items().length;
    cmdK("v"); await wait(500); frame1();
    out.words = heard(); out.hiddenUnchanged = items().length === n1; out.refused = /HAS NO ITEMS ON THE TIMELINE/.test(out.words);
    if (!out.hiddenUnchanged) { cmdK("z"); await wait(500); }
    send("w_arredit", t, base, 5, 0); await wait(400);
    send("w_arrseek", was.bar); lastPick = was.lp; focusKind = was.fk;      // (the playhead and what was last pressed, as found: 438)
    proj.arrCopy = was.ac; proj.selArr = null; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = items().length === n0;
    out.ok = out.ordinary && out.hiddenUnchanged && out.refused && out.leftAsFound;
    window.fdSelfTest.paste420Result = out; console.log("AN ITEM PASTED WITH A RETURN SHOWN page check", JSON.stringify(out));
    return out;
  },
  // S8 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 422, prove first): EDIT > CUT THE CLIP with an item's own clip chosen. Ordinary first: a session
  // clip chosen, the row is offered. Then an item made its own and its own clip chosen: is the row offered, and what does it do? -> fdSelfTest.cut422Result
  cut422: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const rows = () => (menu ? menu.items.filter((q) => !q.sep).map((q) => q.label) : []), pick = (l) => { const q = menu && menu.items.find((r) => r.label === l); menu = null; if (q) q.pick(); return !!q; };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, items = () => arrParse()[t], owns = () => model.tracks[t].clips.filter((q) => q.i >= 16).length, base = 1024;
    setArrange(false); select(t, 0); frame1();
    editMenu(40); out.sessionRow = rows().includes("CUT THE CLIP"); menu = null;
    setArrange(true); await wait(300);
    const ib = items().length, ob = owns(), n0 = clipOf(model, t, 0).notes.length;
    send("w_arrlay", t, base, 16, 0, 0); await wait(400); frame1();
    const it = items().find((i) => i.at === base);
    lastPick = "item"; proj.selArr = { t, at: base }; select(t, 0);
    const k = it ? arrMakeOwn(t, it, true) : -1; await wait(500); frame1();
    out.ownChosen = k >= 16 && sel.c === k && owns() === ob + 1;
    const nOwn = () => clipOf(model, t, k).notes.length, nk0 = nOwn();
    editMenu(40); out.ownRow = rows().includes("CUT THE CLIP");
    if (out.ownRow) { pick("CUT THE CLIP"); await wait(500); frame1(); out.ownEmptied = nOwn() !== nk0; out.sessionKept = clipOf(model, t, 0).notes.length === n0; } else menu = null;
    send("w_arredit", t, base, 5, 0); await wait(400);
    clipboard = was.cb && was.cb.kind === "clip" ? null : was.cb; out.leaves = "the engine's held clip is the test's own (CLIP_HOLD keeps one, outside the undo); a clip copied before the test is copied again to paste it";      // (438)
    proj.selArr = null; ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = items().length === ib && owns() === ob && clipOf(model, t, 0).notes.length === n0 && ui.tab === was.tab && arrange === was.arr && sel.t === was.t && sel.c === was.c && showMaster === was.sm && (!was.sm || strip === was.st);
    out.ok = out.sessionRow && out.ownChosen && !out.ownRow && out.leftAsFound;
    window.fdSelfTest.cut422Result = out; console.log("EDIT'S CUT WITH AN OWN CLIP CHOSEN page check", JSON.stringify(out));
    return out;
  },
  // S10 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 423): the clip keys agree with their sibling routes. Ordinary first: a clip with notes copied by
  // Cmd+C. A named empty clip (NEW CLIP) copied by Cmd+C, as Cmd+X cuts it. A paste by Cmd+V onto a slot being recorded into: refused, as a
  // drop is, nothing pasted. An audio track's clip pasted and dragged onto a synth track: refused, the same words. -> fdSelfTest.keys423Result
  keys423: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: true, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, cb: clipboard, play: S.state[0] > 0 };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; select(1, 0); frame1();
    const t = 1, used = () => tr(t).used | madeOf(t), u0 = used(), Q = (k) => clipOf(model, t, k);
    const press = (k) => { frame1(); stPress(t * CW + TOPX + (CW >> 1) + 6, rowY(k) + (ROW >> 1)); };
    const [e1, e2] = [...Array(8).keys()].filter((q) => q > 0 && !(used() >> q & 1));
    // the ordinary case
    clipboard = null; press(0); cmdK("c"); await wait(200); out.ordinary = !!clipboard && clipboard.kind === "clip" && clipboard.c === 0;
    // a named empty clip
    newClip(t, e1); await wait(400); frame1();
    clipboard = null; press(e1); cmdK("c"); await wait(200); out.emptyWords = heard(); out.emptyCopied = !!clipboard && clipboard.kind === "clip" && clipboard.c === e1;
    send("w_clipop", t, e1, 0); await wait(300);
    // a paste onto a slot being recorded into
    press(0); cmdK("c"); await wait(200);
    send("w_recclip", t, e2); await wait(600); frame1();
    out.recording = recSlot(t, e2);
    const before = JSON.stringify(Q(e2));
    press(e2); cmdK("v"); await wait(600); frame1();
    out.recWords = heard(); out.recRefused = /IS BEING RECORDED INTO: NOTHING IS PASTED ONTO IT\./.test(out.recWords) && JSON.stringify(Q(e2)) === before;
    send("w_rec", 0); send("w_play", 0); await wait(400); if (used() >> e2 & 1) { send("w_clipop", t, e2, 0); await wait(300); }
    // an audio track's clip, pasted by Cmd+V and dragged, onto a synth track: refused in the same words, nothing changed (BELL made an audio
    // track for it, a sound put in its first clip; all of it undone after)
    { const at = 7, to = 6, tt0 = tr(at).type, toU = () => tr(to).used | madeOf(to), tu0 = toU(), te = [...Array(8).keys()].find((q) => q > 0 && !(toU() >> q & 1));
      const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
      const sl = (q, k) => { frame1(); return { x: q * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) }; };
      send("w_tracktype", at, 3, 0); await wait(400);
      const d = new Float32Array(22050); for (let i = 0; i < d.length; i++) d[i] = 0.2 * Math.sin(i / 9);
      send("w_sample", at, 0, d, "S10AUDIO", 1); send("w_audioclip", at, 0, 0, 0, 0); send("w_cliplen", at, 0, 16); await wait(600); frame1();
      out.audioMade = tr(at).type === 3 && !!((tr(at).used | madeOf(at)) & 1);
      let p = sl(at, 0); stPress(p.x, p.y); cmdK("c"); await wait(200);
      p = sl(to, te); stPress(p.x, p.y); cmdK("v"); await wait(600); frame1();
      out.auPasteWords = heard(); out.auPasteRefused = out.auPasteWords === AU_KIND && toU() === tu0;
      if (toU() !== tu0) { send("w_clipop", to, te, 0); await wait(300); }
      flash = { text: "", until: 0 };      // (a drag that never began is not taken for the paste's words: 438)
      const a = sl(at, 0), b = sl(to, te); ev("pointermove", a.x, a.y); ev("pointerdown", a.x, a.y); ev("pointermove", a.x + 4, a.y + 1); ev("pointermove", b.x, b.y); frame1(); ev("pointerup", b.x, b.y); await wait(600); frame1();
      out.auDragWords = heard(); out.auDragRefused = out.auDragWords === out.auPasteWords && toU() === tu0 && !!((tr(at).used | madeOf(at)) & 1);
      if (toU() !== tu0) { send("w_clipop", to, te, 0); await wait(300); }
      for (let i = 0; i < 8 && tr(at).type !== tt0; i++) { send("w_undo", 0); await wait(300); }
      out.audioUndone = tr(at).type === tt0; }
    clipboard = was.cb && was.cb.kind === "clip" ? null : was.cb; out.leaves = "the engine's held clip is the test's own (CLIP_HOLD keeps one, outside the undo); a clip copied before the test is copied again to paste it";      // (438)
    ui.tab = was.tab; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); if (was.play) send("w_play", 1); frame1();
    out.leftAsFound = used() === u0 && ui.tab === was.tab && arrange === was.arr && sel.t === was.t && sel.c === was.c && showMaster === was.sm && (!was.sm || strip === was.st);
    out.ok = out.ordinary && out.emptyCopied && out.recording && out.recRefused && out.audioMade && out.auPasteRefused && out.auDragRefused && out.audioUndone && out.leftAsFound;
    window.fdSelfTest.keys423Result = out; console.log("THE CLIP KEYS AND THEIR SIBLINGS page check", JSON.stringify(out));
    return out;
  },
  // S12 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 424, prove first): a loop mark held at the grid's right edge on a linked timeline item's clip. Ordinary
  // first: on a session clip of one page the end mark held there adds pages (368). Then the same clip laid as an item, the item chosen with its
  // notes open, the end mark held there: the first change makes the item its own (362); do pages go on being added? -> fdSelfTest.loop424Result
  loop424: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, arr: arrange, tab: ui.tab, bopen: ui.bopen };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, used = () => tr(t).used | madeOf(t), u0 = used(), items = () => arrParse()[t], owns = () => model.tracks[t].clips.filter((q) => q.i >= 16).length, base = 1024;
    const k = [...Array(8).keys()].find((q) => q > 0 && !(used() >> q & 1));
    const endMark = () => { frame1(); return hits.find((h) => h.y >= TABY && /^The loop's end: step \d+\./.test(h.tip || "")); };
    const gridOf = () => { frame1(); return hits.filter((q) => q.y >= TABY && q.start && "cursor" in q && q.w > 100 && q.h > 30).sort((a, b) => b.w * b.h - a.w * a.h)[0]; };
    const hold = async (ms) => { const em = endMark(), g = gridOf(); if (!em || !g) return false; const x0 = em.x + (em.w >> 1), y = em.y + (em.h >> 1), x = g.x + g.w + 3;
      ev("pointermove", x0, y); ev("pointerdown", x0, y); ev("pointermove", x0 + 3, y); ev("pointermove", x, y);
      for (let i = 0; i < ms / 100; i++) { frame1(); await wait(100); } ev("pointerup", x, y); await wait(400); frame1(); return true; };
    ui.bopen = false; setArrange(false); newClip(t, k); await wait(400); select(t, k); ui.tab = 1; await wait(400); frame1();
    // the ordinary case: a session clip
    out.held = await hold(1700); out.sessionPages = clipOf(model, t, k).pages | 0; out.ordinary = out.sessionPages >= 3;
    send("w_clipspan", t, k, 0, 16, 1); await wait(400);
    // a linked item's clip
    setArrange(true); await wait(300);
    const ib = items().length, ob = owns();
    send("w_arrlay", t, base, 16, k, 0); await wait(400);
    lastPick = "item"; proj.selArr = { t, at: base }; select(t, k); ui.tab = 1; await wait(500); frame1();
    out.linked = !!arrChosen() && !arrChosen().own;
    out.heldItem = await hold(1700); await wait(300); frame1();
    const it = arrChosen() || items().find((i) => i.at === base);
    out.madeOwn = !!it && !!it.own && owns() === ob + 1;
    out.ownPages = it ? clipOf(model, t, it.clip).pages | 0 : 0; out.followed = out.ownPages >= 3;
    out.sessionUntouched = (clipOf(model, t, k).pages | 0) === 1;
    send("w_arredit", t, base, 5, 0); await wait(400); proj.ownTo = null;
    send("w_clipop", t, k, 0); await wait(400);
    proj.selArr = null; ui.tab = was.tab; ui.bopen = was.bopen; setArrange(was.arr); select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = used() === u0 && items().length === ib && owns() === ob;
    out.ok = out.held && out.ordinary && out.linked && out.heldItem && out.madeOwn && out.followed && out.sessionUntouched && out.leftAsFound;
    window.fdSelfTest.loop424Result = out; console.log("A LOOP MARK HELD ON A LINKED ITEM page check", JSON.stringify(out));
    return out;
  },
  // S13 of BETA-18-REVIEW-6 (docs/M0-AUDIT.md 425): hearing a kit. Ordinary first: A heard, Escape: "HAS ITS OWN PADS AGAIN". (a) A heard, Cmd+Z
  // takes it off: the hearing ends with words. (b) A heard, the engine silent (nothing comes from it), Escape: the 3-second wait ends on its own
  // clock, in words. -> fdSelfTest.kit425Result
  kit425: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat, bsel, play: S.state[0] > 0, hear: ui.hear, kp: kplace, bc: bcat, bs: bscroll, fk: focusKind, nk: library.kits.length, kc: null };
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    if (kt === undefined) { out.ok = false; out.noKit = true; return out; }
    was.kc = tr(kt).clip;
    if (showMaster) selectStrip(strip); select(kt, 0); ui.hear = true; frame1();
    const pads = () => JSON.stringify(model.tracks[kt].devices.filter((d) => d.role === "pad").map(({ id, ...d }) => d)), own = pads();
    send("w_padsrc", kt, 0, 1, 3); await wait(300);
    const A = { name: "S13KITA", text: kitOf(model, kt, "S13KITA").text.replace(/"name":"[^"]*"/, '"name":"S13KITA"'), sounds: [] };
    send("w_undo", 0); await wait(300);
    library.kits.push(A); ui.bopen = true; browseTo("KITS"); kplace = 0; bsel = ""; bscroll = 0; frame1(); frame1();
    const hearIt = async () => { frame1(); const h = hits.find((q) => (q.tip || "").startsWith("S13KITA, ")); if (h) stPress(h.x + (h.w >> 1), h.y + (h.h >> 1)); out.rowFound = !!h; };
    const offAll = async () => { if (proj.kitTry || kitHear) { key("Escape"); await wait(900); } for (let i = 0; i < 4 && pads() !== own; i++) { send("w_undo", 0); await wait(300); } };
    // the ordinary case
    await hearIt(); await wait(700); out.heard = !!proj.kitTry && pads() !== own;
    key("Escape"); await wait(800); frame1(); out.escWords = /HAS ITS OWN PADS AGAIN/.test(heard()) && pads() === own;
    // (a) Cmd+Z takes it off
    await hearIt(); await wait(600);
    key("z", { metaKey: true }); await wait(900); frame1();
    out.undoWords = heard(); out.undoSaid = !proj.kitTry && !kitHear && /HAS ITS OWN PADS AGAIN/.test(out.undoWords);
    await offAll();
    // (b) the engine silent: no clock ends the wait; its answer does (the host's "not answering", code 5, stood in for)
    await hearIt(); await wait(600);
    const h = node.port.onmessage; let held = null; node.port.onmessage = () => {}; node.port.postMessage = (m) => { if (m && m.k && !held) held = m; };
    try { key("Escape"); await wait(3500);
      out.silentWaits = proj.kitBack !== null;
      h(fakeNo(held, FD_E_NOT_ANSWERING, "The engine is not answering. Nothing was changed"));
      out.silentEnded = proj.kitBack === null; out.silentWords = heard(); out.silentSaid = /NOT ANSWERING/.test(out.silentWords);
    } finally { delete node.port.postMessage; node.port.onmessage = h; }      // (451)
    await wait(600);
    await offAll();
    for (let i = 0; i < 4 && pads() !== own; i++) { send("w_undo", 0); await wait(300); }
    library.kits.length = was.nk; bsel = was.bsel; ui.bopen = was.bopen; ui.bcat = was.bcat; kplace = was.kp; bcat = was.bc; bscroll = was.bs; ui.hear = was.hear; focusKind = was.fk; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); if (!was.play && S.state[0] > 0) send("w_play", 0); if (tr(kt).clip !== was.kc) send("w_launch", kt, was.kc < 0 ? -1 : was.kc); await wait(300); frame1();      // (a hearing's launched clip let go: nothing left launched, 438)
    out.clipAsFound = tr(kt).clip === was.kc || S.state[0] === 0;
    out.leftAsFound = pads() === own;
    out.ok = out.heard && out.escWords && out.undoSaid && out.silentWaits && out.silentEnded && out.silentSaid && out.clipAsFound && out.leftAsFound;
    window.fdSelfTest.kit425Result = out; console.log("HEARING A KIT page check", JSON.stringify(out));
    return out;
  },
  // P3, P4 and P5 of the design session's list (docs/M0-AUDIT.md 359): the kit hearing's take-off wait. Ordinary first: A heard, B clicked, B
  // heard, Escape the own pads. P3: A heard, Cmd+Z takes it off: the hearing is over at once, and B clicked is an ordinary new hearing. P4:
  // A heard, the engine out of reach (every command answered inside send): B clicked is not put on and nothing says HEARING. P5: A heard,
  // the take-off answered by a refusal the page did not know, or not at all: the wait ends, B is not put on, the words said; a snapshot
  // of another cause is no answer. Each kit chosen by a click on its row. -> fdSelfTest.p345Result
  p345: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat, bsel, nk: library.kits.length, play: S.state[0] > 0, hear: ui.hear, kp: kplace, bc: bcat, bs: bscroll };
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    out.kitTrack = kt;
    if (kt !== undefined) {
      if (showMaster) selectStrip(strip); select(kt, 0); ui.hear = true; frame1();
      const pads = () => JSON.stringify(model.tracks[kt].devices.filter((d) => d.role === "pad").map(({ id, ...d }) => d)), own = pads(), clipWas = tr(kt).clip;
      const made = async (name, pad, pre) => {
        send("w_padsrc", kt, pad, 1, pre); await wait(300);
        const k = kitOf(model, kt, name); send("w_undo", 0); await wait(300);
        return { name, text: k.text.replace(/"name":"[^"]*"/, '"name":"' + name + '"'), sounds: [] };
      };
      const A = await made("P3KITA", 0, 3), B = await made("P3KITB", 1, 4);
      library.kits.push(A, B);
      ui.bopen = true; browseTo("KITS"); kplace = 0; bsel = ""; bscroll = 0; frame1(); frame1();
      const row = (name) => { frame1(); const h = hits.find((q) => (q.tip || "").startsWith(name + ", ")); if (h) stPress(h.x + (h.w >> 1), h.y + (h.h >> 1)); return !!h; };
      const offAll = async () => { if (proj.kitTry || kitHear) { key("Escape"); await wait(900); } for (let i = 0; i < 4 && pads() !== own; i++) { send("w_undo", 0); await wait(300); } };     // (a kit the engine kept, undone)
      // the ordinary case
      row("P3KITA"); await wait(700); const pa = pads();
      out.aHeard = !!proj.kitTry && proj.kitTry.name === "P3KITA" && pa !== own;
      row("P3KITB"); await wait(900);
      out.bHeard = !!proj.kitTry && proj.kitTry.name === "P3KITB" && pads() !== own && pads() !== pa;
      key("Escape"); await wait(800); frame1();
      out.escBack = pads() === own && /HAS ITS OWN PADS AGAIN/.test(heard());
      // P3: A heard, Cmd+Z, B clicked
      row("P3KITA"); await wait(700);
      out.a3Heard = !!proj.kitTry && proj.kitTry.name === "P3KITA";
      key("z", { metaKey: true }); await wait(700); frame1();
      out.undoOff = pads() === own; out.undoEnded = !proj.kitTry && !kitHear;
      row("P3KITB"); await wait(900); frame1();
      out.b3Words = heard();
      out.b3Heard = !!proj.kitTry && proj.kitTry.name === "P3KITB" && pads() !== own && /HEARING/.test(out.b3Words) && !/STAYS ON/.test(out.b3Words);
      await offAll(); out.back3 = pads() === own;
      // P4: A heard, the engine out of reach, B clicked
      row("P3KITA"); await wait(700);
      out.a4Heard = !!proj.kitTry && proj.kitTry.name === "P3KITA";
      const h = node.port.onmessage;
      node.port.postMessage = (m) => { if (m && m.k) h(fakeNo(m, FD_E_NO_ENGINE, "The engine is not connected. Nothing was changed")); };
      row("P3KITB"); await wait(300);
      delete node.port.postMessage;
      out.b4Words = heard(); out.b4NotHearing = !/HEARING/.test(out.b4Words) && /NOT CONNECTED/.test(out.b4Words) && !(proj.kitTry && proj.kitTry.name === "P3KITB") && pads() !== own;
      await offAll(); out.back4 = pads() === own;
      // P5 a: a refusal the page did not know, from the Move's host
      row("P3KITA"); await wait(700);
      out.a5Heard = !!proj.kitTry && proj.kitTry.name === "P3KITA";
      node.port.postMessage = (m) => { if (m && m.k) setTimeout(() => h(fakeNo(m, FD_E_NOT_ANSWERING, "The engine is not answering. Nothing was changed")), 50); };
      row("P3KITB"); await wait(400);
      delete node.port.postMessage;
      out.b5Words = heard(); out.b5Ended = proj.kitBack === null && !/HEARING/.test(out.b5Words) && /NOT ANSWERING/.test(out.b5Words) && pads() !== own;
      await offAll(); out.back5 = pads() === own;
      // P5 b: no answer at all, and a snapshot of another cause meanwhile
      row("P3KITA"); await wait(700);
      out.a6Heard = !!proj.kitTry && proj.kitTry.name === "P3KITA";
      let held6 = null; node.port.postMessage = (m) => { if (m && m.k && !held6) held6 = m; };
      row("P3KITB"); await wait(200);
      delete node.port.postMessage;
      node.port.postMessage({ want: "snapshot" }); await wait(600);
      out.snapNoAnswer = proj.kitBack !== null && !(proj.kitTry && proj.kitTry.name === "P3KITB");
      await wait(3000); frame1(); out.noClock = proj.kitBack !== null;      // (no clock ends it: its answer does, the host's "not answering" stood in for)
      h(fakeNo(held6, FD_E_NOT_ANSWERING, "The engine is not answering. Nothing was changed")); await wait(100); frame1();
      out.b6Words = heard(); out.b6Ended = out.noClock && proj.kitBack === null && /THE ENGINE IS NOT ANSWERING\. NOTHING WAS CHANGED/.test(out.b6Words) && !(proj.kitTry && proj.kitTry.name === "P3KITB") && pads() !== own;
      await offAll(); out.back6 = pads() === own;
      // the page as found
      kitTryEnd(true); send("w_play", was.play ? 1 : 0); if (clipWas < 0) send("w_launch", kt, -1); await wait(200);
      for (let i = 0; i < 6 && pads() !== own; i++) { send("w_undo", 0); await wait(300); }
      out.clean = pads() === own;
      library.kits.splice(was.nk);
    }
    bsel = was.bsel; ui.bopen = was.bopen; ui.bcat = was.bcat; bcat = was.bc; bscroll = was.bs; kplace = was.kp; ui.hear = was.hear; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = kt !== undefined && out.aHeard && out.bHeard && out.escBack && out.a3Heard && out.undoOff && out.undoEnded && out.b3Heard && out.back3 && out.a4Heard && out.b4NotHearing && out.back4
      && out.a5Heard && out.b5Ended && out.back5 && out.a6Heard && out.snapNoAnswer && out.b6Ended && out.back6 && out.clean;
    window.fdSelfTest.p345Result = out; console.log("THE KIT HEARING'S TAKE-OFF WAIT page check", JSON.stringify(out));
    return out;
  },
  // P6, P7 and P8 of the design session's list (docs/M0-AUDIT.md 360). P6: the sampler's large view, open on its track, is drawn and
  // pressable there (the ordinary case); with return A shown it is not drawn and not pressable; the track shown again: it is there again.
  // P7: a sample let go on one of the kit's pads goes to that pad (the ordinary case); the CLIP tab shown, the same sample let go where
  // that pad was drawn goes to no pad. P8: the arrow keys among the slots of a track (the ordinary case); with return A's slot pressed,
  // Up and Down move among its slots, Left goes to track 8, Right comes back and goes on to return B, Enter launches return B's slot and
  // never the hidden track's; TAKE EMPTY ROWS AWAY with return A shown keeps it shown. Each by presses, carries and keys. -> fdSelfTest.p678Result
  p678: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const carryFrom = (x0, y0, x, y) => { ev("pointermove", x0, y0); ev("pointerdown", x0, y0); ev("pointermove", x0 + 12, y0); ev("pointermove", x, y); ev("pointermove", x + 1, y); ev("pointerup", x + 1, y); };
    const find = (re, f = () => true) => { frame1(); return hits.find((h) => re.test(h.tip || "") && f(h)); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat, bc: bcat, bs: bscroll, strips: ui.strips, tab: ui.tab, sx: scrollX, big: bigKey, rows: ui.rows, s0: sselOf(0), s1: sselOf(1), play: S.state[0] > 0 };
    if (showMaster) { showMaster = false; strip = -1; }
    ui.strips = true; ui.tab = 0; bigKey = ""; frame1();
    // P6
    { const t = 5, ei = ENGINES.indexOf("ELASTICAT"), was5 = JSON.stringify(model.tracks[t].devices.map((d) => d.type));
      out.hasElasti = ei >= 0;
      if (ei >= 0) {
        send("w_engine", t, ei, 0); await wait(500); select(t, 0); frame1();
        let head = devRects.find((q) => q.kind === "sound");
        if (head && head.x + head.w > FW) { scrollX = Math.max(0, head.x + head.w - FW + scrollX + 6); frame1(); frame1(); }
        const ex = find(/^Open the large view: /, (h) => h.y >= TABY); if (ex) mid(ex);
        await wait(800); frame1();
        const bigClose = () => find(/^Close the large view: the clips and the mixer come back/, (h) => h.y < TABY);
        out.p6Open = bigOver() && !!bigClose();
        const ra = find(new RegExp("^" + SNAME[0] + ": ")); if (ra) mid(ra); else selectStrip(0);     // (the large view lies over return A's header: shown as the Move or the FM-1 shows it)
        out.p6ReturnShown = showMaster && strip === 0;
        out.p6Hidden = !bigOver() && !bigClose();
        const tb = find(new RegExp("^Track " + (t + 1) + " ")); if (tb) mid(tb); await wait(300);
        out.p6Back = !showMaster && sel.t === t && bigOver() && !!bigClose();
        const cl = bigClose(); if (cl) mid(cl);
        scrollX = 0; send("w_undo", 0); await wait(500);
        out.p6Clean = !bigOver() && JSON.stringify(model.tracks[t].devices.map((d) => d.type)) === was5;
      } }
    // P7
    { const kt = [...Array(8).keys()].find((q) => tr(q).type === 2), padSig = (l) => JSON.stringify(model.tracks[kt].devices.filter((d) => (d.role === "pad" || d.role === "layer") && d.at === l).map(({ id, ...d }) => d));
      select(kt, 0); ui.bopen = true; ui.tab = 0; frame1(); frame1();
      const chosen = model.tracks[kt].pad | 0, pr = padRects.find((q) => q.l !== chosen && q.l === 5) || padRects.find((q) => q.l !== chosen);
      browseTo("SAMPLES"); bfind = ""; findIn.value = ""; bscroll = 0; frame1(); frame1();
      const it = browList.find((q) => q.kind === "sample"), rowH = it && hits.find((q) => q.x < BWID && (q.tip || "").startsWith(it.label + ", "));
      out.p7Ready = !!pr && !!rowH;
      if (pr && rowH) {
        const l = pr.l, px = pr.x + (pr.w >> 1), py = pr.y + (pr.h >> 1), s0 = padSig(l);
        carryFrom(rowH.x + 30, rowH.y + (rowH.h >> 1), px, py); await wait(900); frame1();
        out.p7OnPad = padSig(l) !== s0;
        if (out.p7OnPad) { send("w_undo", 0); await wait(500); }
        out.p7Undone = padSig(l) === s0;
        select(kt, 0); ui.tab = 0; frame1(); frame1();
        const p0 = model.tracks[kt].pad | 0, pr2 = padRects.find((q) => q.l !== p0 && q.l !== l);     // (another pad than the chosen one, drawn now: where it was is pressed below)
        const l2 = pr2 ? pr2.l : -1, qx = pr2 ? pr2.x + (pr2.w >> 1) : px, qy = pr2 ? pr2.y + (pr2.h >> 1) : py, s2 = pr2 ? padSig(l2) : "";
        const ct = find(/^Show the chosen clip|^The chosen clip/, (h) => h.y >= TABY - 20 && h.y < TABY + 20); if (ct) mid(ct); else ui.tab = 1;
        frame1(); frame1();
        out.p7Clip = ui.tab === 1;
        const all0 = JSON.stringify(model.tracks[kt].devices.map(({ id, ...d }) => d));
        const rowH2 = hits.find((q) => q.x < BWID && (q.tip || "").startsWith(it.label + ", "));
        if (rowH2) carryFrom(rowH2.x + 30, rowH2.y + (rowH2.h >> 1), qx, qy);
        await wait(900); frame1();
        out.p7NoPad = !!pr2 && padSig(l2) === s2 && (model.tracks[kt].pad | 0) === p0;
        for (let i = 0; i < 3 && JSON.stringify(model.tracks[kt].devices.map(({ id, ...d }) => d)) !== all0; i++) { send("w_undo", 0); await wait(400); }
        out.p7Clean = padSig(l) === s0 && (!pr2 || padSig(l2) === s2);
      }
      ui.tab = 0; }
    // P8
    { const slot = (col, k) => { frame1(); return { x: col * CW + TOPX + (CW >> 1), y: rowY(k) + (ROW >> 1) }; };
      // the ordinary case: a track's slot pressed, Down, Right
      let p = slot(1, 0); stPress(p.x - 4, p.y);
      key("ArrowDown"); key("ArrowRight"); frame1();
      out.p8Track = !showMaster && sel.t === 2 && sel.c === 1;
      // return A's slot 1 pressed
      p = slot(8, 1); stPress(p.x + 10, p.y); await wait(300); frame1();
      out.p8OnA = showMaster && strip === 0 && sselOf(0) === 1;
      const behind = { ...sel };
      key("ArrowDown"); await wait(300); frame1();
      out.p8Down = showMaster && strip === 0 && sselOf(0) === 2 && sel.t === behind.t && sel.c === behind.c;
      key("ArrowUp"); await wait(300); frame1();
      out.p8Up = showMaster && strip === 0 && sselOf(0) === 1;
      key("ArrowLeft"); frame1();
      out.p8Left = !showMaster && sel.t === 7 && sel.c === 1;
      key("ArrowRight"); await wait(300); frame1();
      out.p8RightA = showMaster && strip === 0 && sselOf(0) === 1;
      key("ArrowRight"); await wait(300); frame1();
      out.p8RightB = showMaster && strip === 1 && sselOf(1) === 1;
      const tc = [...Array(8).keys()].map((q) => tr(q).clip + "/" + tr(q).queued).join(",");
      key("Enter"); await wait(400); frame1();
      out.p8Enter = (stripSt(1).clip === 1 || stripSt(1).queued === 1) && [...Array(8).keys()].map((q) => tr(q).clip + "/" + tr(q).queued).join(",") === tc;
      send("w_sclip", 1, 1, 1); send("w_play", was.play ? 1 : 0); await wait(300);
      // TAKE EMPTY ROWS AWAY with return A shown and the hidden track's clip past row 8
      ui.rows = 12; ui.strips = false; select(1, 9); selectStrip(0); frame1();     // (the returns' columns put away, so the scenes' column is in sight; return A shown below)
      const sc = hits.filter((h) => /^Launch scene 1\b/.test(h.tip || "") && h.menu).pop();
      if (sc) { const r = cv.getBoundingClientRect(), x = sc.x + (sc.w >> 1), y = sc.y + (sc.h >> 1); cv.dispatchEvent(new MouseEvent("contextmenu", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 2, bubbles: true })); frame1(); }
      const it = menu && menu.items.find((q) => q.label === "TAKE EMPTY ROWS AWAY"), rh = it && hits.filter((q) => q.click && q.tip === it.tip).pop();
      if (rh) mid(rh); else menu = null;
      out.p8Rows = !!rh && showMaster && strip === 0 && sel.c === 0;
      send("w_sclip", 0, 2, was.s0); send("w_sclip", 1, 2, was.s1); await wait(300); }
    ui.bopen = was.bopen; ui.bcat = was.bcat; bcat = was.bc; bscroll = was.bs; ui.strips = was.strips; ui.tab = was.tab; scrollX = was.sx; bigKey = was.big; ui.rows = was.rows;
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = (!out.hasElasti || (out.p6Open && out.p6ReturnShown && out.p6Hidden && out.p6Back && out.p6Clean)) && out.p7Ready && out.p7OnPad && out.p7Undone && out.p7Clip && out.p7NoPad && out.p7Clean
      && out.p8Track && out.p8OnA && out.p8Down && out.p8Up && out.p8Left && out.p8RightA && out.p8RightB && out.p8Enter && out.p8Rows;
    window.fdSelfTest.p678Result = out; console.log("A RETURN SHOWN: THE LARGE VIEW, THE PADS, THE ARROWS page check", JSON.stringify(out));
    return out;
  },
  // Z2 of BETA-18-REVIEW-4 (docs/M0-AUDIT.md 349): a second kit clicked while one is heard waits for the first one's take-off. Nothing
  // between: the first off, the second heard, Escape gives the own pads back. A pad changed from the Move between (the engine's change the
  // page did not send): the take-off refused, its words said, the second not put on, still chosen, Escape takes nothing back; clicked
  // again: heard over the first, which Escape gives back. Each kit chosen by a click on its row. -> fdSelfTest.z2Result
  z2: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat, bsel, nk: library.kits.length, play: S.state[0] > 0, hear: ui.hear, kp: kplace, bc: bcat, bs: bscroll };
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    out.kitTrack = kt;
    if (kt !== undefined) {
      if (showMaster) selectStrip(strip); select(kt, 0); ui.hear = true; frame1();
      const pads = () => JSON.stringify(model.tracks[kt].devices.filter((d) => d.role === "pad").map(({ id, ...d }) => d)), own = pads(), clipWas = tr(kt).clip;     // (a kit put on again gives its pads new ids)
      const made = async (name, pad, pre) => {          // a kit unlike the track's pads: one pad's source changed, kept as a kit, the change undone
        send("w_padsrc", kt, pad, 1, pre); await wait(300);
        const k = kitOf(model, kt, name); send("w_undo", 0); await wait(300);
        return { name, text: k.text.replace(/"name":"[^"]*"/, '"name":"' + name + '"'), sounds: [] };
      };
      const A = await made("Z2KITA", 0, 3), B = await made("Z2KITB", 1, 4);
      out.ownBack = pads() === own;
      library.kits.push(A, B);
      ui.bopen = true; browseTo("KITS"); kplace = 0; bsel = ""; bscroll = 0; frame1(); frame1();
      const row = (name) => { frame1(); const h = hits.find((q) => (q.tip || "").startsWith(name + ", ")); if (h) stPress(h.x + (h.w >> 1), h.y + (h.h >> 1)); return !!h; };
      // 1. nothing between: A off, B heard, Escape the own pads
      out.a1 = row("Z2KITA"); await wait(700); const pa = pads();
      out.aHeard = !!proj.kitTry && proj.kitTry.name === "Z2KITA" && pa !== own;
      out.b1 = row("Z2KITB"); await wait(900); const pb = pads();
      out.bHeard = !!proj.kitTry && proj.kitTry.name === "Z2KITB" && pb !== own && pb !== pa;
      key("Escape"); await wait(800); frame1();
      out.esc1Words = heard(); out.esc1Back = pads() === own && /HAS ITS OWN PADS AGAIN/.test(out.esc1Words);
      // 2. A heard, a pad changed from the Move, B clicked: A kept, the engine's words, B not on, Escape changes nothing
      out.a2 = row("Z2KITA"); await wait(700);
      out.a2Heard = !!proj.kitTry && proj.kitTry.name === "Z2KITA" && pads() === pa;
      const m = command("w_padsrc", [kt, 2, 1, 5], { lock: { t: loT(), c: loC(), step: -1 }, sel, inst: instOf, arm: false });
      node.port.postMessage({ name: m.name, k: m.k, flags: gest.flags(m.name, m.k) }); await wait(400);     // (the engine's own change, as the Move's controls make it: the page sends nothing)
      const pm = pads();
      out.moveChanged = pm !== pa;
      out.b2 = row("Z2KITB"); await wait(900); frame1();
      out.b2Words = heard();
      out.b2Refused = /THE KIT STAYS ON/.test(out.b2Words) && !/HEARING/.test(out.b2Words);
      out.b2NotOn = pads() === pm && !proj.kitTry && !kitHear;
      out.b2Chosen = bsel === "kit" + "Z2KITB" || /Z2KITB$/.test(bsel);
      key("Escape"); await wait(700); frame1();
      out.esc2Same = pads() === pm && !/HAS ITS OWN PADS AGAIN/.test(heard());
      // 3. B clicked again: a new hearing over A, which Escape gives back
      out.b3 = row("Z2KITB"); await wait(900);      // (a click that starts a hearing opens no name: 355)
      out.b3Heard = !!proj.kitTry && proj.kitTry.name === "Z2KITB" && pads() !== pm;
      key("Escape"); await wait(800); frame1();
      out.esc3Words = heard(); out.esc3Back = pads() === pm && /HAS ITS OWN PADS AGAIN/.test(out.esc3Words);
      // the page as found: the kit kept and the Move's change undone, the kits taken out of the list, the clock and the clip as they were
      kitTryEnd(true); send("w_play", was.play ? 1 : 0); if (clipWas < 0) send("w_launch", kt, -1); await wait(200);
      for (let i = 0; i < 6 && pads() !== own; i++) { send("w_undo", 0); await wait(300); }
      out.clean = pads() === own;
      library.kits.splice(was.nk);
    }
    bsel = was.bsel; ui.bopen = was.bopen; ui.bcat = was.bcat; bcat = was.bc; bscroll = was.bs; kplace = was.kp; ui.hear = was.hear; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = kt !== undefined && out.ownBack && out.aHeard && out.bHeard && out.esc1Back && out.a2Heard && out.moveChanged && out.b2Refused && out.b2NotOn
      && out.b2Chosen && out.esc2Same && out.b3Heard && out.esc3Back && out.clean;
    window.fdSelfTest.z2Result = out; console.log("A SECOND KIT AFTER A REFUSED TAKE-OFF page check", JSON.stringify(out));
    return out;
  },
  // X2 and E of BETA-18-REVIEW-4 (docs/M0-AUDIT.md 351): a browser row let go inside a large view goes to the device lane's owner, the
  // return shown or the chosen track, never to the column, slot or row under the large view; the frame while it is carried is round the
  // large view, in the owner's colour. A track's MIDI effect moved along its own lane has no frame, as a device moved. The ordinary cases:
  // a row let go on a track's column, on return B's column; a row carried over a track's lane is framed. Every row carried by the pointer,
  // from the browser's list. -> fdSelfTest.x2Result
  x2: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const col = (x, y) => { const d = pix(x * SS, y * SS, 1, 1).data; return (d[0] << 16) | (d[1] << 8) | d[2]; }, hx = (c) => parseInt(String(c).slice(1), 16) | 0;
    const find = (re) => hits.find((h) => re.test(h.tip || ""));
    const mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); frame1(); };
    const carryFrom = (x0, y0, x, y, look) => { ev("pointermove", x0, y0); ev("pointerdown", x0, y0); ev("pointermove", x0 + 12, y0); ev("pointermove", x, y); ev("pointermove", x + 1, y); const l = look ? look() : null; ev("pointerup", x + 1, y); return l; };
    const row = (cat, label) => { browseTo(cat); bfind = ""; findIn.value = ""; bscroll = 0; frame1(); frame1(); for (let i = 0; i < 60; i++) { const h = hits.find((q) => (q.tip || "").startsWith(label + ", ") && q.x < BWID); if (h) return h; bscroll += 40; frame1(); } return null; };
    const carryRow = (cat, label, x, y, look) => { const h = row(cat, label); if (!h) return "no row " + label; return carryFrom(h.x + 30, h.y + (h.h >> 1), x, y, look); };
    const nIns = (t) => tr(t).ins.filter((k) => k).length, nFx = (s) => stripPlaces(s).length;
    const all = () => JSON.stringify([...Array(8).keys()].map((t) => [tr(t).ins, model.tracks[t].devices.filter((d) => d.role === "midi").length])) + "/" + [0, 1, 2].map(nFx).join(",");
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat, bc: bcat, bs: bscroll, strips: ui.strips, tab: ui.tab, sx: scrollX, big: bigKey };
    const start = all();
    ui.bopen = true; ui.strips = true; ui.tab = 0; bigKey = ""; select(1, 0); frame1();     // (set-ups: the browser open, MST on, track 2 chosen)
    const colX = (k) => TOPX + k * CW + (CW >> 1), gy = SY + HEAD + 2 * ROW + 4;
    // 1. the session shown: a row on track 4's column loads on track 4; on return B's column on return B (as before)
    { const n3 = nIns(3), n1 = nIns(1);
      const f = carryRow("AUDIO FX", "DELAY", colX(3), gy, () => [col(TOPX + 3 * CW, gy), hx(tcol(3))]); await wait(500); frame1();
      out.colFrame = !!f && f[0] === f[1]; out.onT4 = nIns(3) === n3 + 1 && nIns(1) === n1; }
    { const nB = nFx(1), n1 = nIns(1);
      carryRow("AUDIO FX", "DELAY", colX(9), gy); await wait(500); frame1();
      out.onRB = nFx(1) === nB + 1 && nIns(1) === n1; out.rbWords = heard(); }
    select(1, 0); frame1();
    // E, the ordinary case: a browser row carried over the chosen track's lane is framed in its colour (let go over the browser: nothing loads)
    { const a0 = all(); const h = row("AUDIO FX", "DELAY"), f = h ? (() => { ev("pointermove", h.x + 30, h.y + 5); ev("pointerdown", h.x + 30, h.y + 5); ev("pointermove", h.x + 42, h.y + 5); ev("pointermove", BWID + 200, TABY + 40); ev("pointermove", BWID + 201, TABY + 40); const l = [col(BWID, TABY + 30), hx(tcol(1))]; ev("pointermove", 30, SY + 60); ev("pointerup", 30, SY + 60); return l; })() : null; await wait(300); frame1();
      out.laneFramed = !!f && f[0] === f[1]; out.laneNothing = all() === a0; }
    // 2. a track's large view: a row let go over track 6's column lands on the chosen track (track 2), track 6 untouched; framed round the large view
    { select(1, 0); frame1();
      const b = find(/^Open the large view: every row of the steps/); if (b) mid(b); frame1();
      out.tBig = bigOver() && bigKey === "seq";
      const n1 = nIns(1), n5 = nIns(5);
      const f = carryRow("AUDIO FX", "DELAY", colX(5), gy, () => [col(W - 1, gy), col(TOPX + 5 * CW, gy), hx(tcol(1)), hx(tcol(5))]); await wait(500); frame1();
      out.tBigFrame = !!f && f[0] === f[2] && f[1] !== f[3]; out.tFrame = JSON.stringify(f);
      out.tOnOwner = nIns(1) === n1 + 1 && nIns(5) === n5; out.tWords = heard();
      bigKey = ""; frame1(); }
    // 3. return A's effect's large view: an effect let go over a track's column lands on return A; an instrument there is refused, nothing changed
    { selectStrip(0); ui.tab = 0; frame1();
      const e8 = effectKinds().find(([nm]) => nm === "EQ 8");
      if (e8 && nFx(0) < 3) { send("w_stripfx", 0, 0, e8[1]); await wait(500); frame1(); }
      const at = stripPlaces(0).findIndex((q) => CAT.byType.get(q.dev.type).panel === "eq8");
      if (at >= 0) { const r = devRects.find((d) => d.kind === "sfx" && d.slot === at); if (r && (r.x < BWID || r.x + r.w > FW)) { scrollX = Math.max(0, r.x - BWID + scrollX - 6); frame1(); frame1(); } }
      const b = find(/^Open the large view: the graph/); if (b) mid(b); frame1();
      out.aBig = at >= 0 && bigKey === "sfx0:" + at && bigOver();
      const nA = nFx(0), t4 = JSON.stringify(tr(3).ins);
      const f = carryRow("AUDIO FX", "DELAY", colX(3), gy, () => [col(W - 1, gy), hx(SCOL[0])]); await wait(500); frame1();
      out.aBigFrame = !!f && f[0] === f[1]; out.aOnReturn = nFx(0) === nA + 1 && JSON.stringify(tr(3).ins) === t4; out.aWords = heard();
      const a1 = all();
      carryRow("INSTRUMENTS", "SAMPLER", colX(3), gy); await wait(500); frame1();
      out.instWords = heard(); out.instRefused = /HOLDS EFFECTS AND MODULATORS ONLY/.test(out.instWords) && all() === a1;
      bigKey = ""; frame1(); }
    // E: a track's MIDI effect moved along its own lane: no frame, as a device moved
    { select(1, 0); ui.tab = 0; frame1();
      await window.fdSelfTest.mfx(mfxKinds()[0].name, false, 1); frame1();
      const r = devRects.find((d) => d.kind === "mfx" && d.slot === 0);
      let f = null;
      const mx = Math.max(r ? r.x : 0, BWID + 4) + 30;     // (its title where the lane shows it, past the browser)
      if (r) f = carryFrom(mx, r.y + 3, mx + 40, r.y + 20, () => [col(BWID, TABY + 30), hx(tcol(1)), !!carry && carry.mmove === 0]);
      await wait(300); frame1();
      out.mfxCarried = !!f && f[2]; out.mfxNoFrame = !!f && f[0] !== f[1]; out.mfxFrame = JSON.stringify(f); }
    // the page as found: every load undone, the browser, the view
    for (let i = 0; i < 12 && all() !== start; i++) { send("w_undo", 0); await wait(300); }
    out.clean = all() === start;
    bigKey = was.big; ui.tab = was.tab; ui.strips = was.strips; scrollX = was.sx; ui.bopen = was.bopen; ui.bcat = was.bcat; bcat = was.bc; bscroll = was.bs;
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = out.colFrame && out.onT4 && out.onRB && out.laneFramed && out.laneNothing && out.tBig && out.tBigFrame && out.tOnOwner && out.aBig && out.aBigFrame && out.aOnReturn
      && out.instRefused && out.mfxCarried && out.mfxNoFrame && out.clean;
    window.fdSelfTest.x2Result = out; console.log("X2 A DROP INSIDE A LARGE VIEW page check", JSON.stringify(out));
    return out;
  },
  // X3 of BETA-18-REVIEW-4 (docs/M0-AUDIT.md 352): a sound file let go on the page loads into the shown track's sampler, as before; with a
  // return shown it changes nothing and says so; the picker answering then the same. The file is let go through the page's own drop, and
  // chosen through the picker's own change. -> fdSelfTest.x3Result
  x3: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const until = async (f, ms = 10000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) await wait(50); frame1(); };      // (what it waits for itself, not a fixed time: a busy machine takes longer to read a file, 562)
    const wav = (name) => { const n = 4410, b = new ArrayBuffer(44 + n * 2), v = new DataView(b), w = (o, s) => [...s].forEach((ch, i) => v.setUint8(o + i, ch.charCodeAt(0)));
      w(0, "RIFF"); v.setUint32(4, 36 + n * 2, true); w(8, "WAVE"); w(12, "fmt "); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 1, true);
      v.setUint32(24, 44100, true); v.setUint32(28, 88200, true); v.setUint16(32, 2, true); v.setUint16(34, 16, true); w(36, "data"); v.setUint32(40, n * 2, true);
      for (let i = 0; i < n; i++) v.setInt16(44 + i * 2, Math.round(8000 * Math.sin(i * 0.06)), true);
      return new File([b], name, { type: "audio/wav" }); };
    const files = (f) => { const dt = new DataTransfer(); dt.items.add(f); return dt; };
    const dropAt = (f, x, y) => { const r = cv.getBoundingClientRect(); dispatchEvent(new DragEvent("drop", { dataTransfer: files(f), clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, bubbles: true, cancelable: true })); };
    const pick = (f) => { picker.files = files(f).files; picker.dispatchEvent(new Event("change")); };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen };
    const st = [...Array(8).keys()].find((q) => tr(q).type === 1);     // a sampler track
    out.samplerTrack = st;
    if (st !== undefined) {
      const kept = () => JSON.stringify([...userSamples.keys()].sort()), devs = () => JSON.stringify(model.tracks[st].devices), k0 = kept(), d0 = devs();
      ui.bopen = false; select(st, 0); frame1();                        // (set-ups: the browser folded, the sampler track chosen)
      const mx = TOPX + 3 * CW, my = SY + HEAD + 20;
      // 1. a track shown: the file loads into its sampler, as before
      dropAt(wav("x3beep.wav"), mx, my); await until(() => /^LOADED X3BEEP/.test(heard()) && kept() !== k0 && devs() !== d0);
      out.tWords = heard(); out.tLoaded = /^LOADED X3BEEP/.test(out.tWords) && kept() !== k0;
      for (let i = 0; i < 3 && devs() !== d0; i++) { const d = devs(); send("w_undo", 0); await until(() => devs() !== d); }
      for (const k of [...userSamples.keys()]) if (!JSON.parse(k0).includes(k)) userSamples.delete(k);
      keepSamples();
      const k1 = kept(), d1 = devs();
      // 2. return A shown: a file let go on its own panel changes nothing, and the words are said (on a track's column it goes to that track, 591: last)
      selectStrip(0); frame1();                                         // (set-up: return A shown, the sampler track behind it)
      say(""); dropAt(wav("x3beep.wav"), mx, TABY + 60); await until(() => heard() !== ""); await wait(800); frame1();      // (then long enough for a load it should not make)
      out.rWords = heard(); out.rRefused = out.rWords === "RETURN A HOLDS EFFECTS AND MODULATORS ONLY: X3BEEP.WAV IS NEITHER." && kept() === k1 && devs() === d1 && sel.t === st && showMaster;
      // 3. the picker answering while return A is shown: the same
      say(""); pick(wav("x3pick.wav")); await until(() => heard() !== ""); await wait(800); frame1();
      out.pWords = heard(); out.pRefused = out.pWords === "RETURN A HOLDS EFFECTS AND MODULATORS ONLY: X3PICK.WAV IS NEITHER." && kept() === k1 && devs() === d1;
      out.clean = kept() === k0 && devs() === d0;
      // 4. still shown, let go on the sampler's column: that track is chosen, and it loads there
      say(""); dropAt(wav("x3col.wav"), TOPX + st * CW + 20, my); await until(() => /^LOADED X3COL/.test(heard())); out.column = /^LOADED X3COL/.test(heard()) && !showMaster && sel.t === st && kept() !== k0;
      for (let i = 0; i < 3 && devs() !== d0; i++) { const d = devs(); send("w_undo", 0); await until(() => devs() !== d, 2000); }
      for (const k of [...userSamples.keys()]) if (!JSON.parse(k0).includes(k)) userSamples.delete(k);
      keepSamples();
    }
    ui.bopen = was.bopen; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = st !== undefined && out.tLoaded && out.rRefused && out.pRefused && out.clean && out.column;
    window.fdSelfTest.x3Result = out; console.log("X3 A SOUND FILE WITH A RETURN SHOWN page check", JSON.stringify(out));
    return out;
  },
  // 355 (the design session's rule, after Z2): a click on a kit row that starts a hearing does only that; it never also opens the name.
  // PREVIEW off, your kit's chosen row clicked again: the name opens after 430 ms, as before; PREVIEW on, the kit being heard clicked again:
  // taken off, no name; A kept by a refused take-off, B clicked again: B heard, no name; a kit kept by a change, its row clicked again: heard,
  // no name. Each kit chosen by a click on its row. -> fdSelfTest.kitnameResult
  kitname: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true }));
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat, bsel, nk: library.kits.length, play: S.state[0] > 0, hear: ui.hear, kp: kplace, bc: bcat, bs: bscroll };
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
    out.kitTrack = kt;
    if (kt !== undefined) {
      if (showMaster) selectStrip(strip); select(kt, 0); ui.hear = true; frame1();
      const pads = () => JSON.stringify(model.tracks[kt].devices.filter((d) => d.role === "pad").map(({ id, ...d }) => d)), own = pads(), clipWas = tr(kt).clip;
      const made = async (name, pad, pre) => { send("w_padsrc", kt, pad, 1, pre); await wait(300); const k = kitOf(model, kt, name); send("w_undo", 0); await wait(300); return { name, text: k.text.replace(/"name":"[^"]*"/, '"name":"' + name + '"'), sounds: [] }; };
      const A = await made("KNKITA", 0, 3), B = await made("KNKITB", 1, 4);
      library.kits.push(A, B);
      ui.bopen = true; browseTo("KITS"); kplace = 0; bsel = ""; bscroll = 0; frame1(); frame1();
      const row = (name) => { frame1(); const h = hits.find((q) => (q.tip || "").startsWith(name + ", ")); if (h) stPress(h.x + (h.w >> 1), h.y + (h.h >> 1)); return !!h; };
      const named = () => !!edit && String(edit.def) !== "" && /KNKIT/.test(String(edit.def));
      // 1. PREVIEW off: the chosen row clicked again opens its name, as before
      ui.hear = false; frame1();
      row("KNKITA"); await wait(800); row("KNKITA"); await wait(600); frame1();      // (apart: not a double-click, which loads it)
      out.offNamed = named() && !proj.kitTry; if (edit) renameEnd(false); await wait(100);
      ui.hear = true; bsel = ""; frame1();
      // 2. PREVIEW on: the kit being heard clicked again: taken off, no name
      row("KNKITA"); await wait(700); const heardA = !!proj.kitTry && proj.kitTry.name === "KNKITA";
      row("KNKITA"); await wait(900); frame1();
      out.offTaken = heardA && !proj.kitTry && pads() === own && !named();
      if (edit) renameEnd(false);
      // 3. A kept by a refused take-off: B clicked again is heard, no name
      row("KNKITA"); await wait(700);
      const m = command("w_padsrc", [kt, 2, 1, 5], { lock: { t: loT(), c: loC(), step: -1 }, sel, inst: instOf, arm: false });
      node.port.postMessage({ name: m.name, k: m.k, flags: gest.flags(m.name, m.k) }); await wait(400);     // (the engine's own change, as the Move's controls make it)
      row("KNKITB"); await wait(900); frame1();
      out.refused = /THE KIT STAYS ON/.test(heard()) && !kitHear;
      row("KNKITB"); await wait(900); frame1();
      out.bHeardNoName = !!proj.kitTry && proj.kitTry.name === "KNKITB" && !named();
      if (edit) renameEnd(false);
      key("Escape"); await wait(800); frame1();
      // 4. a kit kept by a change: its row clicked again is heard, no name
      row("KNKITA"); await wait(700);
      send("w_padsrc", kt, 3, 1, 6); await wait(400); frame1();     // (a change on the kit track: A kept)
      out.keptByChange = !proj.kitTry && /KEPT ON/.test(heard());
      row("KNKITA"); await wait(900); frame1();
      out.keptHeardNoName = !!proj.kitTry && proj.kitTry.name === "KNKITA" && !named();
      if (edit) renameEnd(false);
      key("Escape"); await wait(800);
      kitTryEnd(true); send("w_play", was.play ? 1 : 0); if (clipWas < 0) send("w_launch", kt, -1); await wait(200);
      for (let i = 0; i < 8 && pads() !== own; i++) { send("w_undo", 0); await wait(300); }
      out.clean = pads() === own;
      library.kits.splice(was.nk);
    }
    bsel = was.bsel; ui.bopen = was.bopen; ui.bcat = was.bcat; bcat = was.bc; bscroll = was.bs; kplace = was.kp; ui.hear = was.hear; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = kt !== undefined && out.offNamed && out.offTaken && out.refused && out.bHeardNoName && out.keptByChange && out.keptHeardNoName && out.clean;
    window.fdSelfTest.kitnameResult = out; console.log("A KIT ROW'S CLICK THAT HEARS OPENS NO NAME page check", JSON.stringify(out));
    return out;
  },
  // 356 (found with X3; the design session's words): an instrument's folder from this computer with a return or the master shown. A track
  // shown: MULTISAMPLE's LOAD A FOLDER opens the folder picker, its tip names the track, its answer loads on that track, as before. Return A
  // shown: the tip names no track, the click opens nothing and says so, the hidden track unchanged; an answer arriving then loads nothing.
  // The row clicked by the pointer; the picker's opening is watched (its native dialog cannot be), its answer given by its change event.
  // -> fdSelfTest.inst356Result
  inst356: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat, bc: bcat, bs: bscroll };
    const st = [...Array(8).keys()].find((q) => tr(q).type === 0 && !isMulti(q));
    out.synthTrack = st;
    if (st !== undefined) {
      const devs = () => JSON.stringify(model.tracks[st].devices), d0 = devs();
      const wav = () => { const n = 4410, buf = new ArrayBuffer(44 + n * 2), v = new DataView(buf), w = (o, s) => [...s].forEach((ch, i) => v.setUint8(o + i, ch.charCodeAt(0)));
        w(0, "RIFF"); v.setUint32(4, 36 + n * 2, true); w(8, "WAVE"); w(12, "fmt "); v.setUint32(16, 16, true); v.setUint16(20, 1, true); v.setUint16(22, 1, true);
        v.setUint32(24, 44100, true); v.setUint32(28, 88200, true); v.setUint16(32, 2, true); v.setUint16(34, 16, true); w(36, "data"); v.setUint32(40, n * 2, true);
        for (let i = 0; i < n; i++) v.setInt16(44 + i * 2, Math.round(8000 * Math.sin(i * 0.06)), true);
        return new File([buf], "x356.wav", { type: "audio/wav" }); };
      const folder = () => { const dt = new DataTransfer(); dt.items.add(new File(["<region> sample=x356.wav\n"], "x356.sfz")); dt.items.add(wav()); return dt.files; };
      const answer = () => { instPicker.files = folder(); instPicker.dispatchEvent(new Event("change")); };
      let opened = 0; const click0 = instPicker.click; instPicker.click = () => { opened++; };     // (the dialog watched, not opened)
      const row = () => { frame1(); return hits.find((q) => (q.tip || "").startsWith("Choose the folder an instrument lies in: ") && q.x < BWID); };
      ui.bopen = true; browseTo("MULTISAMPLE"); bscroll = 0; select(st, 0); frame1(); frame1();     // (set-ups: the browser at MULTISAMPLE, a synth track chosen)
      let h = row();
      out.tTip = !!h && h.tip.includes("It is loaded on " + trackName(st));
      if (h) stPress(h.x + 20, h.y + (h.h >> 1));
      out.tOpened = opened === 1;
      answer(); await wait(800); frame1();
      out.tWords = heard(); out.tLoads = /X356/.test(out.tWords) && !/COULD NOT/.test(out.tWords) && devs() !== d0;
      for (let i = 0; i < 4 && devs() !== d0; i++) { send("w_undo", 0); await wait(300); }
      const d1 = devs();
      selectStrip(0); frame1(); frame1();                             // (set-up: return A shown, the synth track behind it)
      h = row();
      out.rTip = !!h && h.tip.endsWith("A return holds no instrument: choose a track first.") && !h.tip.includes(trackName(st));
      say(""); if (h) stPress(h.x + 20, h.y + (h.h >> 1)); await wait(300);
      out.rWords = heard(); out.rRefused = opened === 1 && out.rWords === "RETURN A HOLDS EFFECTS AND MODULATORS ONLY: AN INSTRUMENT IS NEITHER." && devs() === d1;
      say(""); answer(); await wait(800); frame1();
      out.aWords = heard(); out.aNothing = out.aWords === "RETURN A HOLDS EFFECTS AND MODULATORS ONLY: X356.SFZ IS NEITHER." && devs() === d1;
      instPicker.click = click0;
      out.clean = devs() === d0;
    }
    ui.bopen = was.bopen; ui.bcat = was.bcat; bcat = was.bc; bscroll = was.bs; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = st !== undefined && out.tTip && out.tOpened && out.tLoads && out.rTip && out.rRefused && out.aNothing && out.clean;
    window.fdSelfTest.inst356Result = out; console.log("AN INSTRUMENT'S FOLDER WITH A RETURN SHOWN page check", JSON.stringify(out));
    return out;
  },
  // V4, V5, V6 of BETA-18-REVIEW-3 (docs/M0-AUDIT.md 332-334): a kit heard, an effects rack loaded on return A meanwhile, the kit clicked off:
  // the page says what the engine answered (the kit stays), never "HAS ITS OWN PADS AGAIN"; DUPLICATE THE CLIP on a return past the rows the
  // tracks use: the grid shows the row it lands in; a return's slot menu > RENAME names the slot right-clicked. -> fdSelfTest.v456Result
  v456: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const pick = (l) => { const q = menu && menu.items.find((r) => r.label === l); menu = null; if (q) q.pick(); return !!q; };
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, bopen: ui.bopen, bcat: ui.bcat };     // (the page as found: Z7, 348)
    {   // V4
      const kt = [...Array(8).keys()].find((q) => tr(q).type === 2);
      if (kt !== undefined) {
        const pads = () => JSON.stringify(model.tracks[kt].devices.filter((d) => d.role === "pad")), was = pads();
        const base = kitOf(model, kt, "V4KIT"), it = { kind: "kit", label: "V4KIT", kit: async () => ({ name: "V4KIT", text: base.text.replace(/"name":"[^"]*"/, '"name":"V4KIT"'), sounds: [] }) };
        ui.bopen = true; ui.bcat = "KITS"; bsel = it.kind + it.label; select(kt, 0); frame1();
        send("w_padsrc", kt, 0, 1, 3); await wait(300);                 // (the kit track's pads made unlike the kit tried)
        const own = pads();
        await kitTryOn(it); await wait(500);
        out.v4Trial = !!proj.kitTry && pads() !== own;
        const c = fxChainOf(sxT(0)), r = fxRackText("V4FX", c.fx, [], {});
        loadFxRack({ name: "V4FX", text: r.text }, sxT(0)); await wait(500);     // on return A's column, the trial running
        out.v4StillHeard = !!kitHear;
        kitTryCancel(); await wait(700); frame1();
        out.v4Words = heard(); out.v4KitStays = pads() !== own;
        out.v4Said = out.v4KitStays ? /THE KIT STAYS ON/.test(out.v4Words) : /HAS ITS OWN PADS AGAIN/.test(out.v4Words);     // (the engine's words said, not only the wrong ones unsaid: Z7, 348)
        bsel = ""; send("w_play", 0); for (let i = 0; i < 6 && pads() !== own; i++) { send("w_undo", 0); await wait(250); }     // (the rack and the kit undone)
        out.v4Back = pads() === own;
        select(kt, 0); bsel = it.kind + it.label; await kitTryOn(it); await wait(500); kitTryCancel(); await wait(700);     // nothing changed meanwhile: taken off, said so
        out.v4OffWords = heard(); out.v4Off = pads() === own && /HAS ITS OWN PADS AGAIN/.test(out.v4OffWords); bsel = "";
        for (let i = 0; i < 3 && pads() !== was; i++) { send("w_undo", 0); await wait(300); }
        out.v4Clean = pads() === was;                                   // (the pads' own change undone)
      }
    }
    {   // V5
      select(1, 0); frame1(); selectStrip(0); frame1();
      const used = () => { let u = 0; for (let t = 0; t < 8; t++) u |= tr(t).used; return u; }, top = 31 - Math.clz32(used() | 1);
      const k0 = Math.min(15, Math.max(NROW, top + 1));                 // past every row the tracks use, and past the eight always shown
      send("w_sclip", 0, 2, k0 - 1); await wait(300);
      send("w_slock", 0, 2, 16, 1, 0.6); await wait(400); frame1();
      editMenu(0); pick("DUPLICATE THE CLIP"); await wait(500); frame1();
      const k1 = sselOf(0);
      out.v5Landed = k1; out.v5Rows = ROWS; out.v5Shown = k1 > k0 - 1 && ROWS > k1 && rowShown(k1);
      send("w_clipop", sxT(0), k1, 0); send("w_clipop", sxT(0), k0 - 1, 0); await wait(300); send("w_sclip", 0, 2, 0); await wait(300); frame1();
    }
    {   // V6
      selectStrip(0, 0); await wait(300); send("w_clipname", sxT(0), 0, "V6ZERO"); await wait(300); frame1();
      clipMenu(sxT(0), 3); pick("RENAME");                            // picked at once, before the engine's answer to the slot's choice
      out.v6NamesSlot = !!edit && edit.save === "sclip" && String(edit.def) !== "V6ZERO";
      out.v6Edit = edit ? JSON.stringify({ save: edit.save, c: edit.c, def: edit.def }) : "none";
      if (edit) { nameIn.value = "V6NAME"; renameEnd(true); } await wait(400); frame1();     // a name entered: it lands on the slot right-clicked (Z7, 348)
      out.v6Named = sclipOf(0, 3).name === "V6NAME" && sclipOf(0, 0).name === "V6ZERO";
      send("w_clipname", sxT(0), 3, ""); selectStrip(0, 0); await wait(300); send("w_clipname", sxT(0), 0, ""); await wait(200);
    }
    ui.bopen = was.bopen; ui.bcat = was.bcat; select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.leftAsFound = ui.bopen === was.bopen && ui.bcat === was.bcat;
    out.ok = !!out.v4Trial && !!out.v4Said && out.v4Off !== false && out.v5Shown && out.v6NamesSlot && out.v6Named && out.leftAsFound;
    window.fdSelfTest.v456Result = out; console.log("V4 V5 V6 page check", JSON.stringify(out));
    return out;
  },
  // W3, W4 of BETA-18-REVIEW-3 (docs/M0-AUDIT.md 336, 337): W3 a thing carried over return A's column that cannot be dropped there (a
  // return's effect being moved, a MIDI effect, a device carried to the browser, a track's rack, a pad's sound) draws no mark of return A;
  // a thing from the browser still does. W4 the tests leave what they found: kit305 return A's level and the browser's tab, t456 the
  // steps of undo from before it; and the committed row for 306's other half: return B's own REVERB, level and pan lock on its chosen
  // step 5, the tracks' clips unchanged. -> fdSelfTest.w34Result
  w34: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip };     // (the page as found: 357)
    {   // W3
      select(1, 0); frame1();
      const mx = TOPX + 8 * CW + 10, my = SY + 30, was = { ...mouse }, A = parseInt(String(SCOL[0]).slice(1), 16) | 0;
      const col = (x, y) => { const d = pix(x * SS, y * SS, 1, 1).data; return (d[0] << 16) | (d[1] << 8) | d[2]; };
      const markOf = (c) => { carry = c; drag = { moved: true, r: {} }; mouse = { x: mx, y: my }; frame1(); const m = col(mouse.x + 10, mouse.y + 8) === A; carry = null; drag = null; return m; };
      out.w3Browser = markOf({ label: "W3", kind: "DELAY preset" });
      out.w3NotMarked = [{ label: "W3", smove: 1 }, { label: "W3", mmove: 0 }, { label: "W3", save: true }, { label: "W3", rack: 1 }, { label: "W3", sound: { name: "W3" } }].map((c) => !markOf(c));
      mouse = was; frame1();
    }
    {   // W4: the tests leave what they found
      select(1, 0); frame1();
      const lvl = () => stripSt(0).level, l0 = lvl(), b0 = [ui.bopen, ui.bcat].join("/");
      await window.fdSelfTest.kit305(); await wait(300);
      out.w4Level = Math.abs(lvl() - l0) < 1e-3; out.w4Browser = [ui.bopen, ui.bcat].join("/") === b0;
      const bpm0 = S.state[1], nA = () => ((model && model.devices) || []).filter((d) => d.role === "smod" && (d.at >> 3) === 0).length;
      selectStrip(0); frame1(); send("w_mod", 8, 1, -1, 1); send("w_mod", 8, 1, -1, 1); await wait(400); select(1, 0); frame1();     // return A holds two modulators already
      send("w_bpmtap", 123); await wait(400);                    // a step of undo from before t456 (a tempo kept for undo)
      const m0 = nA();
      await window.fdSelfTest.t456(); await wait(500);
      out.w4UndoKept = Math.abs(S.state[1] - 123) < 0.01 && nA() === m0; out.w4Bpm = S.state[1]; out.w4Mods = nA() + "/" + m0;
      send("w_bpmtap", bpm0); send("w_mod", 8, 0, m0 - 1, 0); send("w_mod", 8, 0, m0 - 2, 0); await wait(400);     // (the tempo and the two modulators put back)
      out.w4Clean = Math.abs(S.state[1] - bpm0) < 0.01 && nA() === m0 - 2;
    }
    {   // W4: 306's other half, committed
      select(1, 0); frame1(); selectStrip(1); frame1();
      const k = sselOf(1), rB = () => sclipOf(1, k).locks || [], trk = () => JSON.stringify([...Array(8).keys()].map((t) => clipOf(model, t, 0)));
      const twas = trk(), n0 = rB().length;
      lockPick(4, false); frame1();
      send("w_set", sel.t, 17, 1, 0.61); send("w_set", sel.t, 53, 0, 0.42); send("w_set", sel.t, 53, 1, 0.66); await wait(500);     // its REVERB, level and pan, as its knobs send them
      const on5 = rB().filter((l) => l[0] === 4);
      out.w4Locks = on5.length >= 3 && [0.61, 0.42, 0.66].every((v) => on5.some((l) => Math.abs(l[3] - v) < 1e-3)); out.w4Tracks = trk() === twas;
      lockNone(); if (n0 === 0) send("w_clipop", sxT(1), k, 0); await wait(300); select(1, 0); frame1();
    }
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st); frame1();
    out.ok = out.w3Browser && out.w3NotMarked.every(Boolean) && out.w4Level && out.w4Browser && out.w4UndoKept && out.w4Locks && out.w4Tracks;
    window.fdSelfTest.w34Result = out; console.log("W3 W4 page check", JSON.stringify(out));
    return out;
  },
  // X1 of BETA-18-REVIEW-4 (docs/M0-AUDIT.md 339): a press inside a large view is a press on the device lane, for a return and a track.
  // Return A's SEQ opened large by its EXPAND, a step chosen by its number in the large view, Delete: that step is cleared, the clip
  // stays; the same on track 1's SEQ; an effect of return A opened large and pressed inside, Delete: the clip stays. The ordinary
  // cases: steps chosen on the lane, Delete clears them; the effect's title pressed, Delete takes it out; a slot pressed, Delete
  // deletes its clip (a return's and a track's). Everything is chosen by a press; what was chosen before is chosen again. -> fdSelfTest.x1Result
  x1: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const find = (re, inBig) => hits.find((h) => re.test(h.tip || "") && (inBig === undefined || (h.y < TABY) === inBig));
    const num = (s, inBig) => { const h = find(/^The steps' numbers/, inBig); if (!h) return false; const cw = h.w / 16; stPress(h.x + Math.floor(s * cw + cw / 2), h.y + 5); return true; };
    const bigOpen = () => { const h = find(/^Open the large view: every row of the steps/); if (h) mid(h); frame1(); return bigKey !== ""; };
    const bigClose = () => { const h = find(/^Close the large view/); if (h) mid(h); frame1(); return bigKey === ""; };
    const inView = (i) => { frame1(); const r = devRects.find((d) => d.kind === "sfx" && d.slot === i); if (r && (r.x < BWID || r.x + r.w > FW)) { scrollX = Math.max(0, r.x - BWID + scrollX - 6); frame1(); frame1(); } };     // (the lane scrolled to it, as the owner scrolls it)
    const was = { t: sel.t, c: sel.c, sm: showMaster, st: strip, k0: sselOf(0), tab: ui.tab, sx: scrollX };
    const freeA = [...Array(8).keys()].find((k) => !((tr(sxT(0)).used | madeOf(sxT(0))) >> k & 1)), freeT = [...Array(8).keys()].find((k) => !((tr(1).used | madeOf(1)) >> k & 1));
    out.free = freeA !== undefined && freeT !== undefined;
    if (!out.free) { window.fdSelfTest.x1Result = out; return out; }
    lockNone(); bigKey = "";
    {   // a return: its SEQ's large view
      selectStrip(0, freeA); ui.tab = 0; await wait(300); frame1();
      for (const s of [2, 5, 9]) send("w_slock", 0, s, 16, 1, 0.7);
      await wait(400); frame1();
      const lk = () => (sclipOf(0, freeA).locks || []).map((l) => l[0]);
      out.aLocks = lk().length === 3;
      out.aBig = bigOpen() && bigKey === "sseq";
      out.aChose = num(2, true) && lockSet.has(2) && lockSet.size === 1;
      key("Delete"); await wait(500); frame1();
      out.aWords = heard(); out.aStep = !lk().includes(2) && lk().includes(5) && lk().includes(9);
      out.aClip = !!((tr(sxT(0)).used | madeOf(sxT(0))) >> freeA & 1) && !/DELETED/.test(out.aWords);
      out.aClosed = bigClose();
      // the ordinary case: a step chosen on the lane, Delete clears it
      lockNone(); frame1();
      out.aLane = num(9, false) && lockSet.has(9);
      key("Delete"); await wait(500); frame1();
      out.aLaneWords = heard(); out.aLaneCleared = !lk().includes(9) && lk().includes(5);
      lockNone(); frame1();
      // an effect's large view: EQ 8 put on return A, EXPAND, a press inside, Delete: the clip stays
      const e8 = effectKinds().find(([nm]) => nm === "EQ 8"), n0 = stripPlaces(0).length;
      if (e8) { send("w_stripfx", 0, 0, e8[1]); await wait(500); frame1(); }
      const at = stripPlaces(0).findIndex((q) => CAT.byType.get(q.dev.type).panel === "eq8");
      if (at >= 0) inView(at);
      const btn = find(/^Open the large view: the graph/); if (btn) mid(btn); else if (at >= 0) bigToggle("sfx0:" + at);
      frame1(); out.fxBigByPress = !!btn; out.fxBig = at >= 0 && bigKey === "sfx0:" + at;
      const inside = hits.find((h) => h.drag && !h.click && !h.dbl && h.y >= SY + 16 && h.y + h.h <= TABY && h.x >= TOPX);
      out.fxInside = !!inside; if (inside) mid(inside);
      key("Delete"); await wait(500); frame1();
      out.fxWords = heard(); out.fxClip = lk().includes(5) && !/DELETED/.test(out.fxWords);
      bigKey = ""; frame1();
      // the ordinary case: the effect's title pressed, Delete takes it out
      const at2 = stripPlaces(0).findIndex((q) => CAT.byType.get(q.dev.type).panel === "eq8");
      if (at2 >= 0) { inView(at2); stFxHead(0, at2); key("Delete"); await wait(500); frame1(); out.titleWords = heard(); }
      out.titleOut = stripPlaces(0).length === n0 && lk().includes(5);
      // the ordinary case: return A's chosen slot pressed, Delete deletes its clip
      const slot = hits.find((h) => h.click && /of return a/.test(h.tip || "") && /chosen/.test(h.tip || ""));
      if (slot) mid(slot);
      out.aSlotFocus = gridFocus && focusKind === "clip";
      if (out.aSlotFocus) { key("Delete"); await wait(500); frame1(); }
      out.aSlotWords = heard(); out.aSlotGone = lk().length === 0 && /DELETED/.test(out.aSlotWords);
      if (!out.aSlotGone) send("w_clipop", sxT(0), freeA, 0);
      selectStrip(0, was.k0); scrollX = was.sx; await wait(300);
    }
    {   // a track: its SEQ's large view
      select(1, freeT); ui.tab = 0; await wait(300); frame1();
      for (const s of [2, 5, 9]) send("w_toggle", 1, freeT, s, 60);
      await wait(400); frame1();
      const st = () => clipOf(model, 1, freeT).notes.map((q) => q[0]);
      out.tNotes = st().length === 3;
      out.tBig = bigOpen() && bigKey === "seq";
      out.tChose = num(2, true) && lockSet.has(2) && lockSet.size === 1;
      key("Delete"); await wait(500); frame1();
      out.tWords = heard(); out.tStep = !st().includes(2) && st().includes(5) && st().includes(9);
      out.tClip = !!((tr(1).used | madeOf(1)) >> freeT & 1) && !/DELETED/.test(out.tWords);
      out.tClosed = bigClose();
      lockNone(); frame1();
      out.tLane = num(9, false) && lockSet.has(9);
      key("Delete"); await wait(500); frame1();
      out.tLaneCleared = !st().includes(9) && st().includes(5);
      lockNone(); frame1();
      // the ordinary case: the track's chosen slot pressed, Delete deletes its clip
      const slot = hits.find((h) => h.click && h.tip && h.tip.startsWith("Clip " + (freeT + 1) + " of ") && /chosen/.test(h.tip) && h.y < TABY && h.x >= TOPX);
      if (slot) stPress(slot.x + slot.w - 4, slot.y + (slot.h >> 1));
      out.tSlotFocus = gridFocus && focusKind === "clip";
      if (out.tSlotFocus) { key("Delete"); await wait(500); frame1(); }
      out.tSlotWords = heard(); out.tSlotGone = st().length === 0 && /DELETED/.test(out.tSlotWords);
      if (!out.tSlotGone) send("w_clipop", 1, freeT, 0);
    }
    lockNone(); bigKey = ""; ui.tab = was.tab; await wait(300);
    select(was.t, was.c); if (was.sm && was.st >= 0) selectStrip(was.st);
    scrollX = was.sx; frame1();
    out.ok = out.aLocks && out.aBig && out.aChose && out.aStep && out.aClip && out.aLane && out.aLaneCleared && out.fxBig && out.fxInside && out.fxClip && out.titleOut
      && out.aSlotFocus && out.aSlotGone && out.tNotes && out.tBig && out.tChose && out.tStep && out.tClip && out.tLane && out.tLaneCleared && out.tSlotFocus && out.tSlotGone;
    window.fdSelfTest.x1Result = out; console.log("X1 Delete in a large view page check", JSON.stringify(out));
    return out;
  },
  t789: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    {   // T7
      const c = fxChainOf(sxT(0)), r = fxRackText("T7FX", c.fx, [], {}), k = { name: "T7FX", text: r.text, sounds: [] };
      merge(library, { presets: [], kits: [k] }); ui.bopen = true; ui.bcat = "RACKS"; frame1();
      const one = library.kits.find((q) => q.name === "T7FX");
      keptRename("kit", one); nameIn.value = "T7FY"; renameEnd(true); frame1();
      out.t7Row = bsel; out.t7Chosen = bsel === "your effects rack" + "T7FY";     // (the key the RACKS list gives that row: its kind and its name)
      forgetMenu(0); const row = menu && menu.items.find((q) => /^T7FY/.test(q.label)); out.t7Label = row ? row.label : ""; menu = null;
      if (row) { row.pick(); const yes = menu && menu.items.find((q) => /^YES/.test(q.label)); menu = null; if (yes) yes.pick(); }
      out.t7Words = heard(); out.t7Forget = /EFFECTS RACK/.test(out.t7Label) && /FORGOT YOUR EFFECTS RACK T7FY/.test(out.t7Words);
    }
    {   // T8
      select(1, 0); frame1();
      const mx = TOPX + 8 * CW + 10, my = SY + 30, was = { ...mouse };
      carry = { label: "T8", kind: "DELAY preset" }; drag = { moved: true, r: {} }; mouse = { x: mx, y: my };     // (a row of the browser, as a person carries one: W3, 336)
      const col = (x, y) => { const d = pix(x * SS, y * SS, 1, 1).data; return (d[0] << 16) | (d[1] << 8) | d[2]; };
      frame1(); out.t8Mark = col(mouse.x + 10, mouse.y + 8) === (parseInt(String(SCOL[0]).slice(1), 16) | 0);
      carry = null; drag = null; mouse = was; frame1();
    }
    {   // T9
      const was = engine; let r = null;
      engine = { host: "move" };
      try { r = await window.fdSelfTest.edit304(); } finally { engine = was; }
      out.t9Words = r && r.refused ? r.refused : ""; out.t9Refused = /THE MOVE'S PROJECT/.test(out.t9Words);
    }
    out.ok = out.t7Chosen && out.t7Forget && out.t8Mark && out.t9Refused;
    window.fdSelfTest.t789Result = out; console.log("T7 T8 T9 page check", JSON.stringify(out));
    return out;
  },
  // Tab switches what was last worked in (docs/M0-AUDIT.md 510): in the lower half DEVICES and CLIP swap; a wheel turn
  // over the session, a press there, or the top bar's SESSION makes it the upper half, where SESSION and ARRANGE swap;
  // from MIX Tab goes to ARRANGE and back to MIX; the browser changes nothing. -> fdSelfTest.tab510Result
  tab510: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const tab = async () => { dispatchEvent(new KeyboardEvent("keydown", { key: "Tab", bubbles: true })); await wait(150); frame1(); };
    const wheelAt = (x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new WheelEvent("wheel", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, deltaY: 0, bubbles: true, cancelable: true })); };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); mixView = false; ui.tab = 0; lastHalf = "lower"; frame1();
    await tab(); out.lowerToClip = ui.tab === 1 && !arrange; await tab(); out.lowerToDevices = ui.tab === 0 && !arrange;
    wheelAt(BWID >> 1, TABY - 40); out.browserNothing = lastHalf === "lower";
    wheelAt(TOPX + 20, SY + HEAD + 4); out.wheelUpper = lastHalf === "upper";
    await tab(); out.sessToArr = arrange && !mixView && ui.tab === 0; await tab(); out.arrToSess = !arrange && !mixView;
    wheelAt(W - 40, BOT - 20); out.wheelLower = lastHalf === "lower";
    const p0 = hits.find((q) => q.y > TABY + 30 && q.x > BWID + 200 && q.click) || { x: W - 60, y: BOT - 30, w: 1, h: 1 };
    lastHalf = "upper"; window.fdSelfTest.press(p0.x + 1, p0.y + 1); await wait(150); out.pressLower = lastHalf === "lower";
    lastHalf = "lower"; window.fdSelfTest.press(TOPX + 30, SY + HEAD + 3); await wait(150); out.pressUpper = lastHalf === "upper";
    lastHalf = "upper"; window.fdSelfTest.press(BWID + 30, TABY + 2); await wait(150); out.pressTabRow = lastHalf === "lower";
    frame1(); const sb = hits.find((q) => q.y < SY && /^(The session view|SESSION view)/.test(q.tip || ""));
    lastHalf = "lower"; if (sb) window.fdSelfTest.press(sb.x + 2, sb.y + 2); await wait(150); out.topBarUpper = !!sb && lastHalf === "upper";
    ui.tab = 0; setMix(); frame1(); lastHalf = "upper";
    await tab(); out.mixToArr = arrange && !mixView;
    await tab(); out.arrToMix = mixView && !arrange && heard() === "THE MIXER IS SHOWN IN PLACE OF THE CLIPS.";
    await tab(); await tab(); out.again = mixView && !arrange && ui.tab === 0;
    setArrange(false); frame1(); await tab(); await tab(); out.backToSession = !arrange && !mixView;
    out.ok = out.lowerToClip && out.lowerToDevices && out.browserNothing && out.wheelUpper && out.sessToArr && out.arrToSess && out.wheelLower && out.pressLower && out.pressUpper && out.pressTabRow && out.topBarUpper && out.mixToArr && out.arrToMix && out.again && out.backToSession;
    window.fdSelfTest.tab510Result = out; console.log("TAB page check", JSON.stringify(out));
    return out;
  },
  // The keys line is gone from the top bar (docs/M0-AUDIT.md 511): nothing the top bar writes says SPACE PLAY, at any width, and the
  // keys still do what they did (Space plays and stops). -> fdSelfTest.keys511Result
  keys511: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, seen = [], was = text;
    text = (x, y, s, ...a) => { if (y < SY) seen.push(String(s)); return was(x, y, s, ...a); };
    try { draw(performance.now()); } finally { text = was; }
    out.drawn = seen.length > 0; out.gone = !seen.some((q) => /SPACE PLAY|A TO K KEYS|NOTES OR DEVICES/.test(q));
    out.notWritten = !/SPACE PLAY|A TO K KEYS/.test(String(drawTop));      // (in a window too narrow for it the line was not drawn either: the top bar no longer writes it at any width)
    const p0 = S.state[0] > 0;
    dispatchEvent(new KeyboardEvent("keydown", { key: " ", bubbles: true })); await wait(400); out.spacePlays = (S.state[0] > 0) !== p0;
    dispatchEvent(new KeyboardEvent("keydown", { key: " ", bubbles: true })); await wait(400); out.spaceBack = (S.state[0] > 0) === p0;
    out.ok = out.drawn && out.gone && out.notWritten && out.spacePlays && out.spaceBack;
    window.fdSelfTest.keys511Result = out; console.log("THE KEYS LINE page check", JSON.stringify(out));
    return out;
  },
  // The arranger's loop as the page reads it (docs/M0-AUDIT.md 514): after w_arrloop16 the page's S.state[10] and [11]
  // are the engine's loop, as the project's text has it ("loop": [first sixteenth, sixteenths]), on and off. Before,
  // the page read loopa and loopn, which the text no longer has: NaN, and the arranger drew no loop. -> fdSelfTest.loop514Result
  loop514: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {};
    const engineLoop = async () => { const t = await stProject(); const m = t && /"loop":\[(\d+),(\d+)\]/.exec(new TextDecoder().decode(t)); return m ? [+m[1], +m[2]] : null; };
    const page = () => [S.state[10], S.state[11]];
    send("w_arrloop16", 32, 48); await wait(600);
    const e1 = await engineLoop(); out.engineOn = !!e1 && e1[0] === 32 && e1[1] === 48; out.pageOn = String(page()) === String(e1);
    send("w_arrloop16", 32, 0); await wait(600);
    const e2 = await engineLoop(); out.engineOff = !!e2 && e2[1] === 0; out.pageOff = String(page()) === String(e2);
    out.ok = out.engineOn && out.pageOn && out.engineOff && out.pageOff;
    window.fdSelfTest.loop514Result = out; console.log("THE LOOP READ page check", JSON.stringify(out));
    return out;
  },
  // The arranger's loop strip (docs/M0-AUDIT.md 512): over the ruler, 6 dots tall, the tracks 6 dots lower. A drag where
  // there is no loop draws one, on, in the loop's colour; its right end, its left end and its middle are dragged; a click
  // on it turns it off (grey, where it was) and on; off, a drag moves it and it stays off, unsaid; the LOOP switch does the same; each is said (the loop's change is no step of undo, as before: answer 10);
  // the ruler's drag and double-click leave the loop alone. -> fdSelfTest.loop512Result
  loop512: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const dragX = async (x0, x1, y) => { ev("pointermove", x0, y); ev("pointerdown", x0, y); for (let i = 1; i <= 6; i++) { ev("pointermove", x0 + Math.round((x1 - x0) * i / 6), y); frame1(); } ev("pointerup", x1, y); await wait(400); frame1(); };
    const click = async (x, y) => { ev("pointermove", x, y); ev("pointerdown", x, y); ev("pointerup", x, y); await wait(500); frame1(); };
    const loop = () => [S.state[10] | 0, S.state[11] | 0], is = (a, n) => loop()[0] === a && loop()[1] === n;
    const hex = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), near = (d, c) => { const e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    if (showMaster) { showMaster = false; strip = -1; }
    ui.bopen = false; setArrange(true); send("w_arrgrid", 0, -1); send("w_arrloop16", 0, 0); lastLoop = [0, 64]; await wait(500); arrX = 0; frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, bx = (p) => gx + Math.round(p * BWD / 16) - Math.round(arrX), sy = SY + 3, mid = (a, n) => bx(a + n / 2);
    out.tracksLower = ARY[0] === SY + LSH + HEAD;
    out.tipEmpty = (hits.find((q) => q.y === SY && q.h === LSH && q.x === gx) || {}).tip === "The loop. Drag along here to draw it";
    out.offGrey = near(window.fdSelfTest.dot(mid(0, 64), sy), GREY) && near(window.fdSelfTest.dot(bx(100), sy), WELL);
    await dragX(bx(128) + 2, bx(192) + 2, sy); out.drawn = is(128, 64) && heard() === "THE LOOP IS ON, FROM BAR 9 TO THE END OF BAR 12.";
    out.onColour = near(window.fdSelfTest.dot(mid(128, 64), sy), HEADC);
    const bt = hits.filter((q) => q.y === SY && q.h === LSH && q.x === bx(128)).pop();
    out.tipLoop = !!bt && bt.tip === "The loop, from bar 9 to the end of bar 12. Drag its ends or its middle to change it; click to turn it off";
    await dragX(bx(192) - 2, bx(224) - 2, sy); out.rightEnd = is(128, 96);
    await dragX(bx(128) + 1, bx(144) + 1, sy); out.leftEnd = is(144, 80) && heard() === "THE LOOP IS ON, FROM BAR 10 TO THE END OF BAR 14.";
    await dragX(mid(144, 80), mid(144, 80) - 2 * BWD, sy); out.middle = is(112, 80);
    await click(mid(112, 80), sy); out.clickOff = loop()[1] === 0 && heard() === "THE LOOP IS OFF." && near(window.fdSelfTest.dot(mid(112, 80), sy), GREY);
    const h0 = heard(); await dragX(mid(112, 80), mid(112, 80) + 3 * BWD, sy);
    out.offMoved = loop()[1] === 0 && lastLoop[0] === 160 && lastLoop[1] === 80 && heard() === h0 && near(window.fdSelfTest.dot(mid(160, 80), sy), GREY);
    await click(mid(160, 80), sy); out.clickOn = is(160, 80) && heard() === "THE LOOP IS ON, FROM BAR 11 TO THE END OF BAR 15.";
    const sw = () => hits.find((q) => q.x === ox0 && q.y === SY + LSH && /^The loop is (on|off)\. Click to turn it (off|on)$/.test(q.tip || ""));
    const s1 = sw(); out.switchTipOn = !!s1 && s1.tip === "The loop is on. Click to turn it off" && near(window.fdSelfTest.dot(ox0 + 10, SY + LSH + 2), HEADC);
    if (s1) await click(s1.x + 5, s1.y + 5); const s2 = sw();
    out.switchOff = loop()[1] === 0 && heard() === "THE LOOP IS OFF." && !!s2 && s2.tip === "The loop is off. Click to turn it on" && near(window.fdSelfTest.dot(ox0 + 10, SY + LSH + 2), OFF);
    if (s2) await click(s2.x + 5, s2.y + 5); out.switchOn = is(160, 80);
    const ry = SY + LSH + 5;
    await dragX(bx(40), bx(80), ry); out.rulerNoLoop = is(160, 80);
    await click(bx(40), ry); await click(bx(40), ry); out.rulerDblNoLoop = is(160, 80);
    out.ok = out.tracksLower && out.tipEmpty && out.offGrey && out.drawn && out.onColour && out.tipLoop && out.rightEnd && out.leftEnd && out.middle && out.clickOff && out.offMoved && out.clickOn
      && out.switchTipOn && out.switchOff && out.switchOn && out.rulerNoLoop && out.rulerDblNoLoop;
    window.fdSelfTest.loop512Result = out; console.log("THE LOOP STRIP page check", JSON.stringify(out));
    return out;
  },
  // Zoom in the arranger and the clip editor (docs/M0-AUDIT.md 513): a drag up or down on a ruler with the left or the
  // middle button, the wheel over a ruler, Cmd/Ctrl with the wheel over the grid; the time under the pointer kept; the
  // limits (12 to 96 dots a bar, 2 to 48 a step); the arranger's - and + to the next of its four steps, and the project
  // keeping the nearest; the clip editor's double-click to fit; each zoom said when it ends. -> fdSelfTest.zoom513Result
  zoom513: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const dragBy = async (x, y, dx, dy, mid = false) => { const o = mid ? { button: 1, buttons: 4 } : {}; ev("pointermove", x, y, o); ev("pointerdown", x, y, o); for (let i = 1; i <= 8; i++) { ev("pointermove", x + Math.round(dx * i / 8), y + Math.round(dy * i / 8), o); frame1(); } ev("pointerup", x + dx, y + dy, { ...o, buttons: 0 }); await wait(250); frame1(); };
    const wheel = async (x, y, dy, o = {}) => { const r = cv.getBoundingClientRect(); ev("pointermove", x, y); cv.dispatchEvent(new WheelEvent("wheel", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, deltaY: dy, bubbles: true, cancelable: true, ...o })); frame1(); };
    const click = async (x, y) => { ev("pointermove", x, y); ev("pointerdown", x, y); ev("pointerup", x, y); await wait(300); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    // the arranger
    ui.bopen = false; delete ui.abwd; setArrange(true); send("w_arrgrid", 0, 1); await wait(500); frame1(); arrX = 240; frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, ry = SY + LSH + 5, px = gx + 300, atA = (x) => (x - gx + Math.round(arrX)) / BWD;
    out.start24 = BWD === 24;
    ev("pointermove", px, ry); frame1(); const ruler = hits.find((q) => q.y === SY + LSH && q.x === gx && q.click && q.drag);
    out.rulerTip = !!ruler && /^Bar \d+(, sixteenth \d+)?\. Click to move the playhead here\. Drag up or down to zoom, sideways to move along$/.test(ruler.tip);
    let t0 = atA(px); await dragBy(px, ry, 0, -40); out.upIn = BWD > 24 && ui.abwd === BWD && Math.abs(atA(px) - t0) < 2 / BWD && heard() === "A BAR IS " + BWD + " DOTS WIDE.";
    out.projectStep = zoomI() === AZOOM.reduce((b, z, i) => (Math.abs(z - BWD) < Math.abs(AZOOM[b] - BWD) ? i : b), 0);
    t0 = atA(px); const bwUp = BWD; await dragBy(px, ry, 0, 30); out.downOut = BWD < bwUp && Math.abs(atA(px) - t0) < 2 / BWD;
    await dragBy(px, ry, 0, 300); out.min12 = BWD === 12 && heard() === "A BAR IS 12 DOTS WIDE.";
    await dragBy(px, ry, 0, -10, true); out.middleIn = BWD > 12;
    ui.abwd = 48; frame1(); arrX = 400; frame1(); t0 = atA(px); await dragBy(px, ry, 0, -20, true); out.middleKept = BWD > 48 && Math.abs(atA(px) - t0) < 2 / BWD;      // (where the timeline is wider than the room: at 12 dots a bar all of it shows, and nothing moves along)
    await dragBy(px, ry, 0, -300, true); out.maxFull = BWD === arrGW && arrGW === ruler.w + 132 && BWD > 96 && zoomI() === 3;      // (in until one bar fills the timeline: 556)
    ui.abwd = 96; frame1(); arrX = 400; frame1();
    const x0 = Math.round(arrX); t0 = atA(px); await dragBy(px, ry, -60, 0); out.sideways = BWD === 96 && Math.round(arrX) === x0 + 60;
    const h0 = heard(), bw0 = BWD; await dragBy(px, ry, -30, 0); out.sidewaysQuiet = heard() === h0 && BWD === bw0;
    t0 = atA(px); await wheel(px, ry, 100); out.wheelOut = BWD < 96 && Math.abs(atA(px) - t0) < 2 / BWD; await wait(450); out.wheelSaid = heard() === "A BAR IS " + BWD + " DOTS WIDE.";
    const gy = ARY[0] + 3, bw1 = BWD, ax1 = arrX; await wheel(px, gy, 100); out.gridRows = BWD === bw1 && arrX === ax1; await wheel(px, gy, 100, { shiftKey: true }); out.gridScrolls = BWD === bw1 && arrX === ax1 + 50;      // (the plain wheel scrolls the rows, with Shift time: 557)
    t0 = atA(px); await wheel(px, gy, -100, MAC ? { metaKey: true } : { ctrlKey: true }); out.cmdZoom = BWD > bw1 && Math.abs(atA(px) - t0) < 2 / BWD; await wait(450);
    ui.abwd = 30; frame1(); const zb = (w) => hits.find((q) => (q.tip || "").startsWith(w));
    let b = zb("Zoom in: a bar"); out.plusTip = !!b && b.tip === "Zoom in: a bar 48 dots wide (now 30)"; if (b) await click(b.x + 3, b.y + 3); out.plus = BWD === 48 && zoomI() === 2;
    ui.abwd = 30; frame1(); b = zb("Zoom out: a bar"); if (b) await click(b.x + 3, b.y + 3); out.minus = BWD === 24 && zoomI() === 1 && heard() === "A BAR IS 24 DOTS WIDE.";
    arrX = 0; frame1(); await click(bx16(64), ry); await wait(300); out.clickSeeks = (S.state[9] | 0) === 4;
    function bx16(p) { return gx + Math.round(p * BWD / 16) - Math.round(arrX); }
    // the clip editor's notes
    setArrange(false); ui.cw = null;
    const t = 1, used = () => tr(t).used | madeOf(t), k = [...Array(8).keys()].find((q) => q > 0 && !(used() >> q & 1));
    newClip(t, k); await wait(400); select(t, k); ui.tab = 1; await wait(500); clipEnd(t, k, 64); await wait(500); frame1(); frame1();
    const nr = () => hits.find((q) => q.tip === "Drag up or down to zoom, sideways to move along; double-click to fit the clip");
    const r0 = nr(); out.noteRuler = !!r0;
    if (r0) {
      const cw0 = loopGeo.cw, nx = r0.x + Math.round(r0.w * 0.45), ny = r0.y + 4, atN = (x) => (x - loopGeo.ox - loopGeo.gx) / loopGeo.cw + loopGeo.sx;
      let s0 = atN(nx); await dragBy(nx, ny, 0, -30); out.noteIn = loopGeo.cw > cw0 && ui.cw === loopGeo.cw && Math.abs(atN(nx) - s0) < 1 && heard() === "A STEP IS " + loopGeo.cw + " DOTS WIDE.";
      await dragBy(nx, ny, 0, -400); out.note48 = loopGeo.cw === 48;
      s0 = atN(nx); await dragBy(nx, ny, 0, 20, true); out.noteMiddleOut = loopGeo.cw < 48 && Math.abs(atN(nx) - s0) < 1;
      await dragBy(nx, ny, 0, 400); out.note2 = loopGeo.cw === 2 && heard() === "A STEP IS 2 DOTS WIDE.";
      const r1 = nr(); const wx = r1.x + 4; await wheel(wx, ny, -150); out.noteWheel = loopGeo.cw > 2; await wait(450); out.noteWheelSaid = heard() === "A STEP IS " + loopGeo.cw + " DOTS WIDE.";
      const c1 = loopGeo.cw; await wheel(wx, ny + 30, -150, MAC ? { metaKey: true } : { ctrlKey: true }); out.noteCmd = loopGeo.cw > c1; await wait(450);
      const c2 = loopGeo.cw; await wheel(wx, ny + 30, 60); await wait(450); out.noteScrolls = loopGeo.cw === c2;
      const r2 = nr(); await click(r2.x + 6, r2.y + 4); await click(r2.x + 6, r2.y + 4); out.dblFit = ui.cw === null && loopGeo.cw === cw0;
      out.marksStay = hits.some((q) => /^The loop's end: step \d+\./.test(q.tip || ""));
    }
    send("w_clipop", t, k, 0); await wait(400);
    out.ok = out.start24 && out.rulerTip && out.upIn && out.projectStep && out.downOut && out.min12 && out.middleIn && out.middleKept && out.maxFull && out.sideways && out.sidewaysQuiet && out.wheelOut && out.wheelSaid
      && out.gridRows && out.gridScrolls && out.cmdZoom && out.plusTip && out.plus && out.minus && out.clickSeeks && out.noteRuler && out.noteIn && out.note48 && out.noteMiddleOut && out.note2 && out.noteWheel
      && out.noteWheelSaid && out.noteCmd && out.noteScrolls && out.dblFit && out.marksStay;
    window.fdSelfTest.zoom513Result = out; console.log("ZOOM page check", JSON.stringify(out));
    return out;
  },
  // The loop bar (docs/M0-AUDIT.md 523): 10 dots tall, the tracks under it; each end a handle 3 dots wide and the strip's
  // full height, white while the loop is on and dim while it is off, the loop's colour between; each handle's grab zone 4
  // dots from its outer edge inward, the sideways arrow over it; a loop under 10 dots wide has no handles, all middle. -> fdSelfTest.loop523Result
  loop523: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const hex = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), near = (d, c) => { const e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const dot = (x, y) => window.fdSelfTest.dot(x, y);
    if (showMaster) { showMaster = false; strip = -1; }
    ui.bopen = false; ui.abwd = 24; setArrange(true); send("w_arrgrid", 4, -1); send("w_arrloop16", 32, 64); await wait(500); arrX = 0; frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, bx = (p) => gx + Math.round(p * BWD / 16) - Math.round(arrX);
    out.tall10 = LSH === 10 && ARY[0] === SY + 10 + HEAD;
    const lx = bx(32), rx = bx(96), ys = [SY, SY + 4, SY + 9];
    const handles = (c) => ys.every((y) => [0, 1, 2].every((i) => near(dot(lx + i, y), c) && near(dot(rx - 1 - i, y), c)));
    out.onWhite = handles(INK) && near(dot(lx + 3, SY + 4), HEADC) && near(dot(rx - 4, SY + 4), HEADC) && near(dot(bx(64), SY + 4), HEADC);
    const zone = (x) => hits.filter((q) => q.y === SY && q.h === LSH && q.x === x && q.cursor === "ew-resize");
    out.grab4 = zone(lx).some((q) => q.w === 4) && zone(rx - 4).some((q) => q.w === 4);
    const loop = () => [S.state[10] | 0, S.state[11] | 0];
    send("w_arrloop16", 32, 0); lastLoop = [32, 64]; await wait(400); frame1();
    out.offDim = loop()[1] === 0 && handles(DIM) && near(dot(bx(64), SY + 4), GREY);
    send("w_arrloop16", 32, 6); await wait(400); frame1();       // 6 sixteenths at 24 dots a bar: 9 dots wide
    const nl = bx(32), nr = bx(38);
    out.narrow = nr - nl < 10 && !hits.some((q) => q.y === SY && q.h === LSH && q.cursor === "ew-resize") && near(dot(nl, SY + 4), HEADC) && near(dot(nr - 1, SY + 4), HEADC)
      && hits.some((q) => q.y === SY && q.h === LSH && q.x === nl && q.cursor === "move");
    out.ok = out.tall10 && out.onWhite && out.grab4 && out.offDim && out.narrow;
    window.fdSelfTest.loop523Result = out; console.log("THE LOOP BAR page check", JSON.stringify(out));
    return out;
  },
  // More for the arranger's items (docs/M0-AUDIT.md 524): RENAME first in an item's list, naming the clip it plays (a linked
  // item's session clip, its slot with it; an own item's clip alone), its tip saying which; Alt and a drag lays a copy where it is
  // let go (the ghost a copy's, "+ "), the original staying, said; onto another track's row a copy of that track's own, one step
  // of undo; an audio track's row refuses it in today's words. -> fdSelfTest.items524Result
  items524: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: MAC, ctrlKey: !MAC, bubbles: true }));
    let mid = null;                                     // what the drag showed half-way
    const dragTo = async (x0, y0, x1, y1, o = {}) => { ev("pointermove", x0, y0, o); ev("pointerdown", x0, y0, o); for (let i = 1; i <= 6; i++) { ev("pointermove", x0 + Math.round((x1 - x0) * i / 6), y0 + Math.round((y1 - y0) * i / 6), o); frame1(); if (i === 5) mid = ghost && { ...ghost }; } ev("pointerup", x1, y1, o); await wait(500); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    const arrX0 = arrX, kinds = [0, 1, 2, 3, 4, 5, 6, 7].filter((q) => tr(q).type !== 3), t = kinds[0], t2 = kinds[1], items = (q) => arrParse()[q], base = 512;
    ui.bopen = false; ui.abwd = 24; setArrange(true); send("w_arrgrid", 0, -1); await wait(300);
    send("w_arrlay", t, base, 16, 0, 0); await wait(400); arrX = base * 24 / 16 - 120; frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, bx = (p) => gx + Math.round(p * BWD / 16) - Math.round(arrX), ry = (q) => ARY[q] + (ARH >> 1);
    const at = (q, p) => items(q).find((i) => i.at === p);
    // RENAME: a linked item
    let it = at(t, base); itemMenu(t, it, base);
    const r1 = menu && menu.items[0]; out.renameFirst = !!r1 && r1.label === "RENAME";
    out.tipLinked = !!r1 && r1.tip === "Give " + clipName(t, 0) + " a name of up to eleven letters. It is the session's clip: its slot takes the name too";
    menu = null; if (r1) r1.pick(); out.boxOpen = !!edit && edit.clip === 0 && edit.t === t;
    nameIn.value = "RN524"; renameEnd(true); await wait(500); frame1();
    out.linkedNamed = clipName(t, 0) === "RN524" && (clipOf(model, t, 0).name || "") === "RN524";
    // RENAME: an own item
    it = at(t, base); const k = arrMakeOwn(t, it, true); await wait(500); frame1(); it = at(t, base);
    itemMenu(t, it, base); const r2 = menu && menu.items[0];
    out.tipOwn = !!r2 && r2.label === "RENAME" && r2.tip === "Give " + clipName(t, k) + " a name of up to eleven letters";
    menu = null; if (r2) r2.pick(); nameIn.value = "OWN524"; renameEnd(true); await wait(500); frame1();
    out.ownNamed = it.clip === k && clipName(t, k) === "OWN524" && clipName(t, 0) === "RN524";
    // Alt and a drag, along its own row: a copy
    send("w_arrlay", t, base + 64, 16, 0, 0); await wait(400); frame1();
    const n0 = items(t).length, w0 = itemWords(t, at(t, base + 64));
    await dragTo(bx(base + 64) + 8, ry(t), bx(base + 96) + 8, ry(t), { altKey: true });
    out.ghostCopy = !!mid && mid.copy === true && mid.t === t;
    out.altShown = sel.t === t && sel.c === at(t, base + 96).clip;
    out.altCopy = items(t).length === n0 + 1 && !!at(t, base + 64) && !!at(t, base + 96) && heard() === w0 + " IS COPIED TO BAR " + ((base + 96) / 16 + 1) + ".";
    // Alt and a drag onto another track's row: an own copy there
    const m0 = items(t2).length;
    await dragTo(bx(base + 64) + 8, ry(t), bx(base + 128) + 8, ry(t2), { altKey: true });
    const c2 = at(t2, base + 128);
    out.ghostOnRow = !!mid && mid.t === t2 && mid.copy === true;
    out.altOther = items(t2).length === m0 + 1 && !!c2 && c2.own && !!at(t, base + 64) && heard() === w0 + " IS COPIED TO " + trackName(t2) + ", BAR " + ((base + 128) / 16 + 1) + ".";
    cmdK("z"); await wait(600); frame1(); out.copyUndo = items(t2).length === m0 && !at(t2, base + 128);
    // an audio track's row refuses it, in today's words, and nothing moves
    let au = [0, 1, 2, 3, 4, 5, 6, 7].find((q) => tr(q).type === 3);
    if (au === undefined) { au = 7; send("w_tracktype", au, 3, 0); await wait(600); frame1(); }      // (an audio track for the check; put back with the project)
    if (tr(au).type !== 3) out.audioRefused = "no audio track";
    else {
      const a0 = items(au).length, n2 = items(t).length;
      await dragTo(bx(base + 64) + 8, ry(t), bx(base + 256) + 8, ry(au), { altKey: true });
      out.audioRefused = items(au).length === a0 && items(t).length === n2 && heard() === AU_KIND;
    }
    out.ok = out.renameFirst && out.tipLinked && out.boxOpen && out.linkedNamed && out.tipOwn && out.ownNamed && out.ghostCopy && out.altCopy && out.altShown && out.ghostOnRow && out.altOther
      && out.copyUndo && out.audioRefused === true;
    arrX = arrX0;                                       // (the arranger scrolled back as found: the view is the page's, not the project's)
    window.fdSelfTest.items524Result = out; console.log("THE ARRANGER'S ITEMS page check", JSON.stringify(out));
    return out;
  },
  // An item dragged onto another track's row (docs/M0-AUDIT.md 525): the ghost on that row, a copy's look only with Alt; let go,
  // it is that track's (a clip of its own, notes and all) and gone from its own row, said; one undo puts both back; an audio
  // track's row refuses it in today's words, nothing moving. And the lanes as the engine now keeps them: a click in a shown
  // lane puts a point in it, by its number; its height dragged; the lanes list shows and hides one. -> fdSelfTest.move525Result
  move525: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: MAC, ctrlKey: !MAC, bubbles: true }));
    let mid = null;
    const dragTo = async (x0, y0, x1, y1, o = {}) => { ev("pointermove", x0, y0, o); ev("pointerdown", x0, y0, o); for (let i = 1; i <= 6; i++) { ev("pointermove", x0 + Math.round((x1 - x0) * i / 6), y0 + Math.round((y1 - y0) * i / 6), o); frame1(); if (i === 5) mid = ghost && { ...ghost }; } ev("pointerup", x1, y1, o); await wait(500); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    const arrX0 = arrX, kinds = [0, 1, 2, 3, 4, 5, 6, 7].filter((q) => tr(q).type !== 3), t = kinds[0], t2 = kinds[1], items = (q) => arrParse()[q], base = 512;
    ui.bopen = false; ui.abwd = 24; setArrange(true); send("w_arrgrid", 0, -1); await wait(300);
    send("w_arrlay", t, base, 16, 0, 0); await wait(400); arrX = base * 24 / 16 - 120; frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, bx = (p) => gx + Math.round(p * BWD / 16) - Math.round(arrX), ry = (q) => ARY[q] + (ARH >> 1);
    const at = (q, p) => items(q).find((i) => i.at === p);
    const n0 = items(t).length, m0 = items(t2).length, w0 = itemWords(t, at(t, base));
    await dragTo(bx(base) + 8, ry(t), bx(base + 64) + 8, ry(t2));
    out.ghostOnRow = !!mid && mid.t === t2 && !mid.copy;
    const mv = at(t2, base + 64);
    out.moved = items(t).length === n0 - 1 && !at(t, base) && items(t2).length === m0 + 1 && !!mv && mv.own && heard() === w0 + " IS MOVED TO " + trackName(t2) + ", BAR " + ((base + 64) / 16 + 1) + ".";
    cmdK("z"); await wait(700); frame1();
    out.oneUndo = items(t).length === n0 && !!at(t, base) && items(t2).length === m0 && !at(t2, base + 64);
    let au = [0, 1, 2, 3, 4, 5, 6, 7].find((q) => tr(q).type === 3);
    if (au === undefined) { au = 7; send("w_tracktype", au, 3, 0); await wait(600); frame1(); }
    const a0 = items(au).length, n1 = items(t).length;
    await dragTo(bx(base) + 8, ry(t), bx(base + 128) + 8, ry(au));
    out.audioRefused = tr(au).type === 3 && items(au).length === a0 && items(t).length === n1 && !!at(t, base) && heard() === AU_KIND;
    // the lanes by number
    send("w_arrview", t, 1, 1, 1); await wait(400); frame1();      // PAN shown: its lane made
    const pn = laneOf(t, 0, 1); out.panLane = pn >= 0 && alaneAt(t, pn).show && arrLanes(t).some((l) => l.id === pn);
    const lh = hits.find((q) => q.click && q.menu && (q.tip || "").startsWith("PAN of " + names[t] + " on the timeline:"));
    if (lh) { const lx = bx(base + 32) + 1; ev("pointermove", lx, lh.y + 4); ev("pointerdown", lx, lh.y + 4); ev("pointerup", lx, lh.y + 4); await wait(500); frame1(); }
    out.pointPut = !!lh && lanePts(t, pn).some((q) => q[0] === base + 32) && heard().startsWith("PAN ");
    const g = hits.find((q) => q.cursor === "ns-resize" && (q.tip || "").startsWith("PAN of " + names[t] + " is "));
    if (g) { const gy = g.y + 2; ev("pointermove", g.x + 300, gy); ev("pointerdown", g.x + 300, gy); for (let i = 1; i <= 4; i++) { ev("pointermove", g.x + 300, gy + 5 * i); frame1(); } ev("pointerup", g.x + 300, gy + 20); await wait(500); frame1(); }
    out.taller = !!g && alaneAt(t, pn).h === 38;
    arrLanesList(t, 100, 100); const row = menu && menu.items.find((r) => r.label === "PAN"); out.listOn = !!row && row.on === true; menu = null; if (row) row.pick(); await wait(400); frame1();
    out.hidden = !alaneAt(t, pn).show && lanePts(t, pn).length === 1 && heard() === "PAN OF " + (names[t] || "").toUpperCase() + " IS HIDDEN. IT STILL PLAYS.";
    arrX = arrX0;
    out.ok = out.ghostOnRow && out.moved && out.oneUndo && out.audioRefused && out.panLane && out.pointPut && out.taller && out.listOn && out.hidden;
    window.fdSelfTest.move525Result = out; console.log("AN ITEM MOVED TO ANOTHER TRACK, AND THE LANES BY NUMBER page check", JSON.stringify(out));
    return out;
  },
  // The returns and the master on the arranger (docs/M0-AUDIT.md 526): three rows under the tracks, each headed as the session's
  // column is (its name, its words as the tip, no number box); a return's mute, no solo or arm on any; a clip of return A laid by a drag
  // along its row, drawn in its colour, said in its name; clicked, it is the chosen clip of return A shown below; RENAME first; Alt and a
  // drag onto return B's row a copy of return B's own, opened below by a double-click (528); onto a track's row refused in today's words; a drag onto the master's row moves
  // it, one undo back; its lanes list return A's three values and the master's one; a point in return A's pan lane. -> fdSelfTest.strips526Result
  strips526: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: MAC, ctrlKey: !MAC, bubbles: true }));
    let mid = null;
    const dragTo = async (x0, y0, x1, y1, o = {}) => { ev("pointermove", x0, y0, o); ev("pointerdown", x0, y0, o); for (let i = 1; i <= 6; i++) { ev("pointermove", x0 + Math.round((x1 - x0) * i / 6), y0 + Math.round((y1 - y0) * i / 6), o); frame1(); if (i === 5) mid = ghost && { ...ghost }; } ev("pointerup", x1, y1, o); await wait(500); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    const arrX0 = arrX, items = (q) => arrParse()[q], base = 64, A = 8, B = 9, M = 10;      // (near the start: an empty timeline is not scrolled far)
    newClip(sxT(0), 0); send("w_cliplen", sxT(0), 0, 32); await wait(500);      // return A's clip 1, two bars
    ui.bopen = false; ui.abwd = 24; setArrange(true); send("w_arrgrid", 0, -1); await wait(300); arrX = 0; frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, bx = (p) => gx + Math.round(p * BWD / 16) - Math.round(arrX), ry = (q) => ARY[q] + (ARH >> 1);
    const at = (q, p) => items(q).find((i) => i.at === p), inRow = (q, r) => q.y >= ARY[r] && q.y < ARY[r] + ARH;
    out.rows = ARY.length === 11 && ARY[8] > ARY[7] && ARY[10] > ARY[9];
    const hd = (r) => hits.find((q) => q.x === ox0 && q.y === ARY[r] && q.w === TLW - 1);
    out.headA = !!hd(A) && hd(A).tip === "RETURN A: " + stripName(0) + ". Click for its devices and its clips below. What the tracks send to A comes here" && !hd(A).dbl;
    out.headM = !!hd(M) && hd(M).tip === "MASTER: MASTER. Click for its devices and its clips below: every track and both returns come here";
    const rowHits = (r) => hits.filter((q) => inRow(q, r) && q.x < ox0 + TLW);
    out.muteA = rowHits(A).some((q) => /^RETURN A(\. Click to mute| is muted\. Click to unmute)$/.test(q.tip || ""));
    out.noMuteM = !rowHits(M).some((q) => /Click to (un)?mute/.test(q.tip || ""));
    out.noSoloArm = ![A, B, M].some((r) => rowHits(r).some((q) => /hear it alone|let the others back in|[Aa]rm/.test(q.tip || "")));
    // laid by a drag along its row
    proj.arrClip[A] = 0; frame1();
    await dragTo(bx(base) + 2, ry(A), bx(base + 24) + 2, ry(A));
    const it = at(A, base);
    out.laid = !!it && it.clip === 0 && !it.own;
    frame1(); const ih = hits.find((q) => q.menu && inRow(q, A) && /Delete takes it out/.test(q.tip || "") && (q.tip || "").startsWith(sclipName(0, 0) + " of RETURN A, linked to its session clip, bar " + (base / 16 + 1)));
    out.itemTip = !!ih;
    if (ih) { ev("pointermove", ih.x + 8, ih.y + 4); ev("pointerdown", ih.x + 8, ih.y + 4); ev("pointerup", ih.x + 8, ih.y + 4); await wait(500); frame1(); }
    out.colour = !!ih && (() => { const d = window.fdSelfTest.dot(ih.x, ih.y + 4), e = [1, 3, 5].map((i) => parseInt(SCOL[0].slice(i, i + 2), 16)); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; })();      // (chosen: its frame in return A's colour)
    out.chosen = showMaster && strip === 0 && sselOf(0) === 0 && !!proj.selArr && proj.selArr.t === A;
    itemMenu(A, at(A, base), base); const r1 = menu && menu.items[0]; menu = null;
    out.rename = !!r1 && r1.label === "RENAME" && r1.tip === "Give " + sclipName(0, 0) + " a name of up to eleven letters. It is the session's clip: its slot takes the name too";
    // Alt and a drag onto return B's row: a copy of its own there
    const w0 = itemWords(A, at(A, base));
    await dragTo(bx(base) + 8, ry(A), bx(base + 64) + 8, ry(B), { altKey: true });
    const cb = at(B, base + 64);
    out.copyB = !!mid && mid.t === B && !!cb && cb.own && !!at(A, base) && heard() === w0 + " IS COPIED TO RETURN B, BAR " + ((base + 64) / 16 + 1) + ".";
    frame1(); const hb = hits.find((q) => q.dbl && inRow(q, B) && /Delete takes it out/.test(q.tip || "") && (q.tip || "").includes(" of RETURN B, its own clip,"));
    if (hb) { hb.dbl(); await wait(500); frame1(); }
    out.editorOwn = !!hb && !!cb && showMaster && strip === 1 && sselOf(1) === cb.clip && cb.clip >= 16 && ui.tab === 1;      // (its timeline-only clip opened below, as a strip's session clip is: answer 17, 528)
    ui.tab = 0;
    // onto a track's row: refused
    const n1 = items(1).length;
    await dragTo(bx(base) + 8, ry(A), bx(base + 128) + 8, ry(1));
    out.refusedMove = items(1).length === n1 && !!at(A, base) && heard() === "CLIPS MOVE BETWEEN TRACKS, OR BETWEEN RETURNS AND MASTER.";
    await dragTo(bx(base) + 8, ry(A), bx(base + 128) + 8, ry(1), { altKey: true });
    out.refusedCopy = items(1).length === n1 && heard() === "CLIPS PASTE BETWEEN TRACKS, OR BETWEEN RETURNS AND MASTER.";
    // moved onto the master's row, one undo back
    const m0 = items(M).length;
    await dragTo(bx(base) + 8, ry(A), bx(base + 96) + 8, ry(M));
    out.movedM = !at(A, base) && items(M).length === m0 + 1 && !!at(M, base + 96) && heard() === w0 + " IS MOVED TO MASTER, BAR " + ((base + 96) / 16 + 1) + ".";
    cmdK("z"); await wait(700); frame1();
    out.undoM = !!at(A, base) && items(M).length === m0;
    // lanes
    const own = () => menu.items.filter((r) => !r.sep && r.label !== "ADD A LANE").map((r) => r.label).join();      // (ADD A LANE first while none shows: 528)
    arrLanesList(A, 100, 100); out.listA = !!menu && own() === "LEVEL,PAN,MUTE";
    const pan = menu && menu.items.find((r) => r.label === "PAN"); menu = null; if (pan) pan.pick(); await wait(500); frame1();
    arrLanesList(M, 100, 100); out.listM = !!menu && own() === "LEVEL"; menu = null;
    const pn = laneOf(A, 0, 1), lh = hits.find((q) => q.click && q.menu && (q.tip || "").startsWith("PAN of RETURN A on the timeline:"));
    if (lh) { const lx = bx(base + 32) + 1; ev("pointermove", lx, lh.y + 4); ev("pointerdown", lx, lh.y + 4); ev("pointerup", lx, lh.y + 4); await wait(500); frame1(); }
    out.panPoint = pn >= 0 && !!lh && lanePts(A, pn).some((q) => q[0] === base + 32);
    arrX = arrX0;
    out.ok = out.rows && out.headA && out.headM && out.muteA && out.noMuteM && out.noSoloArm && out.laid && out.itemTip && out.colour && out.chosen && out.rename && out.copyB && out.editorOwn && out.refusedMove
      && out.refusedCopy && out.movedM && out.undoM && out.listA && out.listM && out.panPoint;
    window.fdSelfTest.strips526Result = out; console.log("THE RETURNS AND THE MASTER ON THE ARRANGER page check", JSON.stringify(out));
    return out;
  },
  // The owner's list on audio tracks (docs/M0-AUDIT.md 573 to 578): LOOP's values the clip's alone, from the device too, a linked item made its own by
  // them; a drag along an audio row lays the sound last used; the sound found in the browser from its picture; the loop's ends brought
  // to the playhead. -> fdSelfTest.audio574Result
  audio574: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f) => { for (let i = 0; i < 60 && !f(); i++) await wait(100); frame1(); return !!f(); };
    const t = 6, cl = (c) => clipOf(model, t, c), it = () => arrParse()[t], at = (p) => it().find((q) => q.at === p), heard = () => (flash && flash.text) || "", lp = (c, i) => (cl(c).lp ? cl(c).lp[i] : null);
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const arrX0 = arrX, arrY0 = proj.arrY, bop = ui.bopen; ui.bopen = false;
    setArrange(true); send("w_tracktype", t, 3); send("w_arrback"); await wait(500); select(t, 0);
    audioInto(t, { c: 0, why: "slot", fresh: true }, "KICK", (p) => send("w_builtin", t, p, 0), "builtin:0"); await till(() => cl(0).au && !proj.layWaits.length);
    audioInto(t, { c: -1, why: "line", at: 64 }, "SNARE", (p) => send("w_builtin", t, p, 1), "builtin:1"); await till(() => at(64) && !proj.layWaits.length);
    arrX = 0; proj.arrY = 0; ui.abwd = 24; send("w_arrgrid", 0, 1); await wait(400); frame1(); frame1();
    // a linked item, duplicated; the second's PITCH turned in the device, the DEVICES tab shown: it alone changes, and is its own
    send("w_arrlay", t, 0, 16, 0); await till(() => at(0)); send("w_arredit", t, 0, 4, 0); await till(() => at(16)); out.linked = !at(0).own && !at(16).own;
    ui.tab = 0; select(t, 0); lastPick = "item"; proj.selArr = { t, at: 16 }; frame1(); send("w_set", t, 2, 2, 7); await till(() => at(16).own && lp(at(16).clip, 2) === 7);
    out.alone = at(16).own && !at(0).own && lp(at(16).clip, 2) === 7 && lp(0, 2) !== 7;
    select(t, at(16).clip); await wait(100); frame1(); out.shown = val(par.get(2)) === 7; select(t, 0); await wait(100); frame1(); out.shownOther = val(par.get(2)) !== 7;
    // the sound last used: the snare, chosen on the timeline, is what a drag along the row lays; then the kick, its clip chosen
    const ox = TOPX, gx = ox + TLW, X = (p) => gx + Math.round(p * BWD / 16) - Math.round(arrX), ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const pull = async (a, b) => { const y = ARY[t] + 5; ev("pointermove", X(a) + 2, y); frame1(); ev("pointerdown", X(a) + 2, y); for (let i = 1; i <= 4; i++) { ev("pointermove", X(a) + 2 + (X(b) - X(a) - 4) * i / 4, y); frame1(); } ev("pointerup", X(b) - 2, y); await till(() => at(a)); };
    const place = (q) => cl(q.clip).au[0]; select(t, at(64).clip); await wait(100); frame1(); await pull(128, 160); out.snare = !!at(128) && place(at(128)) === place(at(64)) && at(128).len === 32 && at(128).clip !== at(64).clip;
    proj.selArr = null; select(t, 0); await wait(100); frame1(); await pull(192, 224); out.kick = !!at(192) && place(at(192)) === cl(0).au[0];
    // the picture's list: the sound in the browser
    select(t, 0); frame1(); menu = null; audioMenu(t, 0); out.find = !!menu && menu.items[0].label === "FIND IN BROWSER"; if (out.find) { const g0 = menu.items[0]; menu = null; g0.pick(); frame1(); out.found = ui.bopen && bcat === "SAMPLES" && bsel === "sampleKICK"; } ui.bopen = false;
    // the loop from the playhead, by the ruler's list
    send("w_arrloop16", 32, 64); send("w_arrseek16", 48); await wait(400); mouse = { x: gx + 40, y: SY + LSH + 4 }; frame1();
    const ruler = () => hits.find((h) => /Click to move the playhead here/.test(h.tip || "")), pick = async (w) => { mouse = { x: gx + 40, y: SY + LSH + 4 }; frame1(); const r = ruler(); menu = null; if (r && r.menu) r.menu(); const m = menu && menu.items.find((q) => q.label === w); menu = null; if (m) m.pick(); await wait(400); frame1(); return [S.state[10] | 0, S.state[11] | 0].join(); };
    out.start = (await pick("LOOP STARTS AT THE PLAYHEAD")) === "48,48" && heard() === "THE LOOP IS ON, BAR 4 TO BAR 7."; send("w_arrseek16", 60); await wait(300); out.end = (await pick("LOOP ENDS AT THE PLAYHEAD")) === "48,12";
    send("w_arrseek16", 20); await wait(300); out.endBefore = (await pick("LOOP ENDS AT THE PLAYHEAD")) === "8,12"; out.strip = hits.some((h) => h.y === SY && h.h === LSH && h.menu);
    send("w_arrloop16", 8, 12); send("w_arrseek16", 96); await wait(300); out.moved = (await pick("MOVE LOOP TO PLAYHEAD")) === "96,12" && heard() === "THE LOOP IS ON, " + posWords(96).toUpperCase() + " TO " + posWords(108).toUpperCase() + ".";
    // an audio clip of the timeline's own copied by Alt and a drag: the copy is chosen, and it is what the clip view and the device show and change (582)
    { const y = ARY[t] + 5, a = 128, b = 256, alt = { altKey: true }, ev2 = (type, x) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...alt })); };
      arrX = 0; await wait(100); frame1(); select(t, 0); await wait(100); frame1(); const src = at(a).clip, p0 = lp(src, 2);
      ev2("pointermove", X(a) + 12); frame1(); ev2("pointerdown", X(a) + 12); for (let i = 1; i <= 6; i++) { ev2("pointermove", X(a) + 12 + (X(b) - X(a)) * i / 6); frame1(); } ev2("pointerup", X(b) + 12); await till(() => at(b)); await wait(200); frame1();
      const now2 = at(b); out.copyShown = !!now2 && now2.clip !== src && sel.t === t && sel.c === now2.clip && !!proj.selArr && proj.selArr.at === b;
      send("w_set", t, 2, 2, -3); await till(() => now2 && lp(now2.clip, 2) === -3); out.copyEdited = !!now2 && lp(now2.clip, 2) === -3 && lp(src, 2) === p0;
      itemMenu(t, at(b), b); const dup = menu && menu.items.find((q) => q.label === "DUPLICATE"), e = now2 ? b + now2.len : b; menu = null; if (dup) dup.pick(); await till(() => at(e)); await wait(200); frame1(); out.dupShown = !!at(e) && sel.c === at(e).clip && sel.c !== now2.clip; }
    send("w_arrloop", 0, 0); send("w_arrseek", 0); arrX = arrX0; proj.arrY = arrY0; ui.bopen = bop; delete proj.auLast[t]; await wait(200);
    out.ok = ["linked", "alone", "shown", "shownOther", "snare", "kick", "find", "found", "start", "end", "endBefore", "strip", "moved", "copyShown", "copyEdited", "dupShown"].every((q) => out[q]);
    window.fdSelfTest.audio574Result = out; console.log("AUDIO TRACKS, THE OWNER'S LIST page check", JSON.stringify(out));
    return out;
  },
  // A render (docs/M0-AUDIT.md 579, 580): the arranger's items are in the WAV where they lie, their sounds the engine's own files too when it is elsewhere (the Move's);
  // the stems are a file each, all as long, solo or not. Nothing is saved to this computer: the file is caught. -> fdSelfTest.render579Result
  render579: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, n = 80) => { for (let i = 0; i < n && !f(); i++) await wait(100); return !!f(); };
    const t = 6, it = () => arrParse()[t], at = (p) => it().find((q) => q.at === p), heard = () => (flash && flash.text) || "", mk = URL.createObjectURL, ck = HTMLAnchorElement.prototype.click; let got = null;
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const bpm = S.state[1], metro = model.metro | 0, vol = model.master; send("w_master", 0.3); setArrange(true); send("w_tracktype", t, 3); send("w_arrback"); send("w_metro", 1); await wait(500); select(t, 0);
    for (let q = 0; q < 8; q++) for (const i of arrParse()[q].slice()) send("w_arredit", q, i.at, 5, 0);      // (the timelines emptied)
    await till(() => arrParse().every((q) => !q.length));
    const root = engine ? (libCache.get("1:") || {}).dir : "", tone = Float32Array.from({ length: 22050 }, (_, i) => 0.5 * Math.sin(i * 0.05));
    const put = async (p, rel) => { if (engine) audioInto(t, { c: -1, why: "line", at: p }, "S", (pl) => send("w_padfile", t, pl, root + "/" + rel), root + "/" + rel); else audioInto(t, { c: -1, why: "line", at: p }, "S" + p, (pl) => putSound(t, pl, tone, "S" + p), "page:S" + p); return till(() => at(p) && !proj.layWaits.length); };
    out.laid = await put(16, "Drums/Kick/Kick Round.wav") && await put(64, "Drums/Snare/Snare Tight.aif");
    send("w_arrlay", 0, 32, 16, 0); send("w_solo", t, 1); await wait(500);
    URL.createObjectURL = (b) => { got = b; return "blob:caught"; }; HTMLAnchorElement.prototype.click = function () { if (!/^blob:caught/.test(this.href)) ck.call(this); };
    try {
      const render = async (w) => { got = null; node.port.postMessage({ save: w }); await till(() => got, 600); const b = got ? new Uint8Array(await got.arrayBuffer()) : null; await wait(100); return b; };
      const s16 = 15 / bpm * 44100, peak = (w, a, b) => { let m = 0; const n = w.data.length / w.ch; for (let i = Math.max(0, Math.round(a * s16)); i < Math.min(n, Math.round(b * s16)); i++) m = Math.max(m, Math.abs(w.data[i])); return m; };
      const song = wavRead((await render("export")) || new Uint8Array(0)), words = heard(); out.song = !!song;
      if (song) { const pk = [[0, 15.5], [16, 17], [33, 47], [64, 65]].map(([a, b]) => peak(song, a, b)); out.peaks = pk.map((q) => q.toFixed(3)).join(); out.level = pk[1] > 0.2; out.where = pk[0] < 1e-3 && pk[1] > 1e-3 && pk[3] > 1e-3 && pk[2] < pk[1] * 0.5; }      // (soloed: the kit's item is not in it, nor the metronome)
      out.words = /BARS OF THE ARRANGEMENT, THE SOLOED TRACK ALONE, PEAK/.test(words) && !/COULD NOT/.test(words); out.said = words;
      const z = await render("stems"), files = z ? await unzip(z) : new Map(), w = [...files].map(([n, b]) => [n.replace(/^.*\//, ""), wavRead(b)]); out.files = w.map(([n]) => n).join();
      const mine = w.find(([n]) => n.startsWith("7 ")), kit = w.find(([n]) => n.startsWith("1 ")); out.stems = !!mine && !!kit && new Set(w.map(([, q]) => q.data.length)).size === 1 && w.every(([, q]) => q.ch === 2 && q.rate === 44100);
      if (out.stems) out.apart = peak(mine[1], 0, 15.5) === 0 && peak(mine[1], 16, 17) > 0.01 && peak(mine[1], 64, 65) > 0.01 && peak(mine[1], 34, 47) < 0.01 && peak(kit[1], 32, 48) > 0.01 && peak(kit[1], 0, 31) === 0;
      out.stemWords = /^EXPORTED \d+ STEMS? AS .*-STEMS\.ZIP, .* SECONDS EACH: \d+ BARS OF THE ARRANGEMENT\.$/.test(heard()); out.said2 = heard();
      // called off part way: nothing saved, and the next one is made as ever (599)
      got = null; node.port.postMessage({ save: "stems" }); await till(() => rendering && /^RENDERING THE SONG\.\.\. \d+ PERCENT$/.test(heard()), 200); renderStop = true; await till(() => !rendering, 100); await wait(150); out.off = !got && heard() === "THE EXPORT IS CALLED OFF. NOTHING WAS SAVED."; out.again = !!(await render("stems"));
      // another project: nothing chosen, copied or waiting is of the one before
      proj.layWaits = [{}]; proj.doneWaits = [{}]; proj.arrMany = [{ t: 0, at: 0 }, { t: 1, at: 0 }]; proj.arrCopy = { many: 2 }; proj.noteCopy = {}; proj.noteMany = { t: 0, c: 0, set: new Set(["0:1", "0:2"]) }; proj.recLand = {}; projectGone(); out.gone = !proj.layWaits.length && !proj.doneWaits.length && !proj.arrMany.length && !proj.arrCopy && !proj.noteCopy && !proj.noteMany && !proj.recLand;
    } finally { URL.createObjectURL = mk; HTMLAnchorElement.prototype.click = ck; }
    send("w_solo", t, 0); send("w_metro", metro); send("w_master", vol); await wait(200);
    out.ok = ["off", "again", "gone", "laid", "song", "level", "where", "words", "stems", "apart", "stemWords"].every((q) => out[q]);
    window.fdSelfTest.render579Result = out; console.log("A RENDER page check", JSON.stringify(out));
    return out;
  },
  // Several clips of the arranger, several notes of a clip, chosen by a box and moved, copied, cut and pasted together (docs/M0-AUDIT.md 586, 587): by the mouse with
  // Shift and by a finger with SELECT. -> fdSelfTest.many586Result
  many586: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f) => { for (let i = 0; i < 40 && !f(); i++) await wait(50); await wait(60); frame1(); return !!f(); };
    const heard = () => (flash && flash.text) || "", touch0 = lastPtr;
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: o.pointerType === "touch" ? 7 : 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const pull = async (x0, y0, x1, y1, o = {}) => { ev("pointermove", x0, y0, o); frame1(); ev("pointerdown", x0, y0, o); for (let i = 1; i <= 8; i++) { ev("pointermove", x0 + Math.round((x1 - x0) * i / 8), y0 + Math.round((y1 - y0) * i / 8), o); frame1(); } ev("pointerup", x1, y1, o); frame1(); await wait(60); frame1(); };
    const press = async (x, y, o = {}) => { ev("pointermove", x, y, o); frame1(); ev("pointerdown", x, y, o); ev("pointerup", x, y, o); await wait(60); frame1(); };
    const key = (k, cmd) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: !!cmd && MAC, ctrlKey: !!cmd && !MAC, bubbles: true })), finger = { pointerType: "touch" }, shift = { shiftKey: true };
    if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const bop = ui.bopen, arrX0 = arrX, arrY0 = proj.arrY; ui.bopen = false; setArrange(true); send("w_arrback"); send("w_arrgrid", 0, -1); ui.abwd = 24; selMode = false; proj.arrMany = []; proj.selArr = null; await wait(300);
    for (let q = 0; q < 11; q++) for (const i of arrParse()[q].slice()) send("w_arredit", q, i.at, 5, 0); await till(() => arrParse().every((q) => !q.length)); for (let q = 1; q < 4; q++) if (tr(q).type !== 0) { send("w_tracktype", q, 0); await wait(200); }
    for (const [t, at] of [[1, 16], [1, 48], [2, 32]]) send("w_arrlay", t, at, 16, 0, 0); await till(() => arrParse()[1].length === 2 && arrParse()[2].length === 1); arrX = 0; proj.arrY = 0; frame1(); frame1();
    const gx = TOPX + TLW, X = (p) => gx + Math.round(p * BWD / 16) - Math.round(arrX), Y = (t) => ARY[t] + 6, where = () => [1, 2, 3].map((t) => arrParse()[t].map((i) => i.at).sort((a, b) => a - b).join("/")).join(" ");
    // the mouse: Shift and a drag over the three; one dragged moves them all, one undo puts them back
    await pull(X(4), Y(1) - 4, X(80), Y(2) + 6, shift); out.box = proj.arrMany.length === 3 && heard() === "3 CLIPS ARE CHOSEN. DRAG ONE: THEY ALL MOVE." && sel.t === 1;
    await pull(X(52), Y(1), X(52 + 32), Y(1)); out.moved = await till(() => where() === "48/80 64 "); out.follow = proj.arrMany.length === 3 && manyAt(1, 48) && manyAt(2, 64);
    await pull(X(52), Y(1), X(52), Y(2)); out.down = await till(() => where() === " 48/80 64"); send("w_undo", 0); out.undo = await till(() => where() === "48/80 64 "); send("w_undo", 0); await till(() => where() === "16/48 32 ");
    // never before bar 1: held at the first of them
    await pull(X(4), Y(1) - 4, X(80), Y(2) + 6, shift); await pull(X(52), Y(1), X(52) - 200, Y(1)); out.edge = await till(() => where() === "0/32 16 "); send("w_undo", 0); await till(() => where() === "16/48 32 ");
    // Shift and a click: one less, one more; Alt and a drag: copies
    proj.arrMany = []; proj.selArr = null; await press(X(52), Y(1), shift); await press(X(36), Y(2), shift); out.clicks = proj.arrMany.length === 2; await press(X(36), Y(2), shift); out.less = !proj.arrMany.length && !!proj.selArr && proj.selArr.at === 48; await press(X(36), Y(2), shift);
    await pull(X(52), Y(1), X(52 + 64), Y(1), { altKey: true }); out.alt = await till(() => where() === "16/48/112 32/96 "); out.altChosen = proj.arrMany.length === 2 && manyAt(1, 112);
    // keys: cut, then pasted at the playhead though they are gone; Delete
    lastPick = "item"; key("x", 1); out.cut = await till(() => where() === "16/48 32 "); send("w_arrseek16", 160); await wait(250); focusKind = "track"; key("v", 1); out.paste = await till(() => where() === "16/48/176 32/160 "); out.pasted = proj.arrMany.length === 2 && manyAt(2, 160);
    lastPick = "item"; key("Delete"); out.del = await till(() => where() === "16/48 32 ");
    // a Shift press, then at once a plain one: the plain one is plain (598): the clip pressed is chosen alone, and a drag from an empty place lays a clip
    proj.arrMany = []; proj.selArr = null; frame1(); await press(X(52), Y(1), shift); ev("pointerdown", X(36), Y(2)); ev("pointerup", X(36), Y(2)); await wait(80); frame1(); out.plain = !proj.arrMany.length && !!proj.selArr && proj.selArr.t === 2 && proj.selArr.at === 32;
    // ninety of them cannot be held: a cut takes nothing away, and says so in the engine's words
    { for (let q = 4; q < 7; q++) for (let i = 0; i < 30; i++) { send("w_arrlay", q, 320 + i * 4, 4, 0, 0); send("w_arredit", q, 320 + i * 4, 6, 0); } const big = () => [4, 5, 6].reduce((n, q) => n + arrParse()[q].filter((i) => i.at >= 320 && i.own).length, 0); await till(() => big() === 90);
      out.ninety = big() === 90; manySet([4, 5, 6].flatMap((q) => arrParse()[q].filter((i) => i.at >= 320).map((i) => ({ t: q, at: i.at })))); lastPick = "item"; key("x", 1); await till(() => /64 DIFFERENT CLIPS/.test(heard())); await wait(300); out.cutRefused = big() === 90 && /64 DIFFERENT CLIPS/.test(heard());
      send("w_arrgroup", 2, 0, 0, [4, 5, 6].flatMap((q) => arrParse()[q].filter((i) => i.at >= 320).map((i) => [q, i.at]))); proj.arrMany = []; proj.selArr = null; await till(() => !big()); }
    // an empty place pressed: none chosen; a plain drag there lays a clip as ever
    await pull(X(4), Y(1) - 4, X(80), Y(2) + 6, shift); await press(X(130), Y(3)); out.letGo = !proj.arrMany.length; await pull(X(96) + 2, Y(3), X(112) - 2, Y(3)); out.lays = await till(() => where() === "16/48 32 96"); send("w_arredit", 3, 96, 5, 0); await till(() => where() === "16/48 32 ");
    // a finger: SELECT, the box, then the drag; a tap takes one; a hold opens their list
    frame1(); const sb = hits.find((h) => /^Select: off/.test(h.tip || "")); out.button = !!sb; if (sb) await press(sb.x + 8, sb.y + 4, finger); out.on = selMode; frame1();
    await pull(X(4), Y(1) - 4, X(80), Y(2) + 6, finger); out.fbox = proj.arrMany.length === 3; await pull(X(52), Y(1), X(52 + 16), Y(1), finger); out.fmove = await till(() => where() === "32/64 48 ");
    await press(X(52), Y(2), finger); out.ftap = proj.arrMany.length === 2 && !manyAt(2, 48); ev("pointermove", X(36), Y(1), finger); frame1(); ev("pointerdown", X(36), Y(1), finger); await wait(700); out.fhold = !!menu && menu.items.map((q) => q.label || "-").join() === "COPY,CUT,DUPLICATE,DELETE,CHOOSE NONE,-,PASTE HERE,PASTE AND SHIFT TRACKS,PASTE AND SHIFT ALL"; ev("pointerup", X(36), Y(1), finger); menu = null; frame1();
    await pull(X(36), Y(1), X(100), Y(1), finger); out.group2 = await till(() => where() === "96/128 48 "); selMode = false; proj.arrMany = []; proj.selArr = null;
    // the notes of a clip: four notes, a box from an empty place, dragged a step later and two rows up; undone; copied, cut, pasted
    setArrange(false); ui.tab = 1; const t = 1, c = 7, N = () => clipOf(model, t, c).notes.map((q) => q[0] + ":" + q[2]).sort().join(" "); select(t, c); ui.grid = 0; send("w_set", t, 0, 4, 1); await wait(200); ui.scRows = ui.scRows || []; ui.scRows[t] = 0;
    for (const [s, p] of [[2, 60], [3, 62], [4, 64], [12, 60]]) send("w_noteput", t, c, s, p, 90, 24); await till(() => clipOf(model, t, c).notes.length === 4); proj.rollKey = -1; frame1(); frame1();
    const grid = () => hits.find((h) => /Click to put a note here|a note .* long, velocity|^$/.test(h.tip || "") && h.dbl && h.menu && h.y > TABY && h.w > 200); out.grid = !!grid();
    const spot = (s, p) => { const G = grid(); for (let y = G.y + 2; y < G.y + G.h; y += 2) for (let x = G.x + 2; x < G.x + G.w; x += 3) { mouse = { x, y }; frame1(); const h = grid(), m = /^(\S+), step (\d+)/.exec((h && h.tip) || ""); if (m && +m[2] === s + 1 && m[1] === noteName(p)) return { x: x + 3, y: y + 1 }; } return null; };
    const a = spot(2, 60), b = spot(4, 64), far = spot(7, 60); out.spots = !!a && !!b && !!far;
    if (out.spots) {
      const cw = (far.x - a.x) / 5, rh = (a.y - b.y) / 4, o = { x: Math.round(a.x - cw), y: Math.round(a.y + rh) }, e = { x: Math.round(b.x + cw), y: Math.round(b.y - rh) };
      await pull(o.x, o.y, e.x, e.y); out.nbox = manyNotes().length === 3 && N() === "12:60 2:60 3:62 4:64";
      await pull(a.x, a.y, Math.round(a.x + cw), Math.round(a.y - 2 * rh)); out.nmove = await till(() => N() === "12:60 3:62 4:64 5:66"); out.nfollow = manyNotes().length === 3; send("w_undo", 0); out.nundo = await till(() => N() === "12:60 2:60 3:62 4:64");
      proj.noteMany = null; await pull(o.x, o.y, e.x, e.y, finger); out.nfinger = manyNotes().length === 3; await pull(a.x, a.y, Math.round(a.x + cw * 4), a.y, { ...finger }); out.nfmove = await till(() => N() === "12:60 6:60 7:62 8:64"); send("w_undo", 0); await till(() => N() === "12:60 2:60 3:62 4:64");
      await pull(o.x, o.y, e.x, e.y); await press(far.x, far.y); out.nlet = !manyNotes().length && N() === "12:60 2:60 3:62 4:64";      // (let go, and no note put there)
      await pull(o.x, o.y, e.x, e.y); key("c", 1); key("v", 1); out.npaste = await till(() => N() === "12:60 2:60 3:62 4:64 6:60 7:62 8:64"); key("Delete"); out.ndel = await till(() => N() === "12:60 2:60 3:62 4:64");
      await pull(o.x, o.y, e.x, e.y); key("x", 1); out.ncut = await till(() => N() === "12:60"); key("v", 1); out.ncutPaste = await till(() => N() === "12:60 2:60 3:62 4:64");
      await pull(o.x, o.y, e.x, e.y); await press(far.x, far.y, shift); await pull(Math.round(a.x + cw * 9), o.y, Math.round(a.x + cw * 11), Math.round(a.y - rh), shift); out.nmore = manyNotes().length === 4;
      mouse = { x: a.x, y: a.y }; menu = null; openListAt(mouse); out.nmenu = !!menu && menu.items.map((q) => q.label || "-").join() === "COPY,CUT,DUPLICATE,DELETE,CHOOSE NONE"; menu = null;
    }
    // notes past the clip's end are not chosen by CHOOSE ALL; with a return shown nothing is pasted into the track behind it; a clip pressed on the timeline is what Delete takes, not notes chosen before
    if (out.spots) {
      proj.noteMany = null; proj.selNote = null; send("w_noteput", t, c, 40, 60, 90, 24); await till(() => / 40:60|^40:60/.test(N())); mouse = { x: far.x, y: far.y }; menu = null; openListAt(mouse); const all = menu && menu.items.find((q) => q.label === "CHOOSE ALL"); menu = null; if (all) all.pick(); out.all = !!all && manyNotes().length === 4; send("w_toggle", t, c, 40, 60); await till(() => !/40:60/.test(N()));
      notesCopy(false); const n0 = N(); selectStrip(0); notesPaste(8); await wait(250); out.strip = / HOLD LOCKS, NOT NOTES/.test(heard()) && N() === n0; showMaster = false; strip = -1; select(t, c); await wait(60);
      setArrange(true); send("w_arrlay", t, 400, 16, c, 0); await till(() => arrParse()[t].some((i) => i.at === 400)); ui.tab = 1; select(t, c); const ks = clipOf(model, t, c).notes.map((q) => nKey(q[0], q[2])); notesSet(t, c, ks); arrShow(t, arrParse()[t].find((i) => i.at === 400)); lastPick = "item"; key("Delete");
      out.itemFirst = await till(() => !arrParse()[t].some((i) => i.at === 400)) && N() === n0; setArrange(false);
    }
    proj.noteMany = null; proj.selNote = null; proj.noteCopy = null; proj.arrCopy = null; ui.bopen = bop; arrX = arrX0; proj.arrY = arrY0; lastPtr = touch0; fingers.clear(); two = null; send("w_arrseek", 0); await wait(200);
    out.at = where(); const want = ["box", "moved", "follow", "down", "undo", "edge", "clicks", "less", "alt", "altChosen", "cut", "paste", "pasted", "del", "plain", "ninety", "cutRefused", "all", "strip", "itemFirst", "letGo", "lays", "button", "on", "fbox", "fmove", "ftap", "fhold", "group2", "grid", "spots", "nbox", "nmove", "nfollow", "nundo", "nfinger", "nfmove", "nlet", "npaste", "ndel", "ncut", "ncutPaste", "nmore", "nmenu"];
    out.ok = want.every((q) => out[q]); out.not = want.filter((q) => !out[q]).join();
    window.fdSelfTest.many586Result = out; console.log("SEVERAL AT ONCE page check", JSON.stringify(out));
    return out;
  },
  // Beta 22's four (docs/M0-AUDIT.md 589 to 591): LOOP's values undone by themselves; a sound file let go on a track's column goes to that track; the stretch's
  // marks trim, and with Cmd stretch. -> fdSelfTest.four588Result
  four588: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f) => { for (let i = 0; i < 60 && !f(); i++) await wait(50); await wait(60); frame1(); return !!f(); };
    const heard = () => (flash && flash.text) || "", t = 6, cl = () => clipOf(model, t, 0), lp = (i) => (cl().lp ? cl().lp[i] : null);
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const pull = async (x0, y0, x1, o = {}) => { ev("pointermove", x0, y0, o); frame1(); ev("pointerdown", x0, y0, o); for (let i = 1; i <= 6; i++) { ev("pointermove", x0 + Math.round((x1 - x0) * i / 6), y0, o); frame1(); await wait(20); } ev("pointerup", x1, y0, o); await wait(250); frame1(); };
    const file = (name, secs, hz) => new File([wavFloat(Float32Array.from({ length: Math.round(44100 * secs) }, (_, i) => 0.5 * Math.sin(i * hz)), 44100, 1)], name, { type: "audio/wav" });
    const letGo = async (f, x, y) => { const dt = new DataTransfer(), r = cv.getBoundingClientRect(); dt.items.add(f); window.dispatchEvent(new DragEvent("drop", { dataTransfer: dt, clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, bubbles: true, cancelable: true })); await wait(500); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const bop = ui.bopen, tab0 = ui.tab; ui.bopen = false; setArrange(false); send("w_tracktype", t, 3); send("w_arrback"); await wait(500); select(t, 0); frame1(); frame1();
    // a file onto the audio track's slot: its clip, as long as itself, a bar, and the words say so
    const X = (q) => TOPX + q * CW + 20, Y = rowY(0) + 3, bpm = S.state[1]; await letGo(file("TWO.WAV", 240 / bpm, 0.05), X(t), Y); out.audio = await till(() => !!cl().au && !proj.layWaits.length); out.len = cl().len === 16; out.words = !/COULD NOT/.test(heard()) && /TWO/.test(heard());
    const snd = JSON.stringify([cl().au, model.tracks[t].sounds]);
    // onto a kit's column with the audio clip chosen: the kit's pad, and the audio track as it was
    const kit = [0, 1, 2, 3, 4, 5].find((q) => tr(q).type === 2), syn = [0, 1, 2, 3, 4, 5].find((q) => tr(q).type === 0 && !smpLike(tr(q)) && !wavesLike(model.tracks[q])); out.have = kit >= 0 && syn >= 0;
    select(t, 0); frame1(); await letGo(file("HITX.WAV", 0.2, 0.3), X(kit), Y); out.kit = await till(() => [...userSamples.values()].some((q) => q.t === kit && q.name === "HITX")); out.kitShown = sel.t === kit; out.kitLeft = JSON.stringify([cl().au, model.tracks[t].sounds]) === snd;
    // onto a synth's: refused in words, nothing changed, the track chosen stays
    select(t, 0); frame1(); await letGo(file("NOPE.WAV", 0.2, 0.3), X(syn), Y); out.synth = / IS A SYNTH\. A SAMPLE GOES ON /.test(heard()) && sel.t === t && JSON.stringify([cl().au, model.tracks[t].sounds]) === snd;
    // MODE turned, undone: the clip stays
    gest.begin(); send("w_set", t, 2, 0, 3); await till(() => lp(0) === 3); gest.begin(); send("w_undo", 0); out.undo = await till(() => lp(0) === 0) && !!cl().au && cl().len === 16;
    // the marks: a quarter off the front, then off the end, at the same pitch; with Cmd the length stays
    ui.tab = 1; frame1(); frame1(); const pic = (w) => hits.find((h) => new RegExp("^The stretch " + w).test(h.tip || "") && h.drag), unit = () => (cl().au[2] - cl().au[1]) / cl().len, u0 = unit();
    let a = pic("starts"), b = pic("ends"); out.pic = !!a && !!b; if (out.pic) {
      const w = a.w + b.w, y = a.y + 12; await pull(a.x + 6, y, a.x + 6 + Math.round(w / 4)); out.start = cl().len === 12 && Math.abs(cl().au[1] - 0.25) < 0.01 && Math.abs(unit() - u0) < 1e-4; out.said = /^IT STARTS 25 PERCENT IN: 12 STEPS, AT THE SAME PITCH\.$/.test(heard());
      b = pic("ends"); await pull(b.x + b.w - 8, y, b.x + b.w - 8 - Math.round(w / 4)); out.end = cl().len === 8 && Math.abs(cl().au[2] - 0.75) < 0.01 && Math.abs(unit() - u0) < 1e-4;
      gest.begin(); send("w_undo", 0); out.undoEnd = await till(() => cl().len === 12); send("w_undo", 0); out.undoStart = await till(() => cl().len === 16 && cl().au[1] === 0);
      const cmd = MAC ? { metaKey: true } : { ctrlKey: true }; frame1(); a = pic("starts"); await pull(a.x + 6, y, a.x + 6 + Math.round(w / 4), cmd); out.stretch = cl().len === 16 && Math.abs(cl().au[1] - 0.25) < 0.01;
    }
    ui.tab = tab0; ui.bopen = bop; altHeld = cmdHeld = false; await wait(100);
    const want = ["audio", "len", "words", "have", "kit", "kitShown", "kitLeft", "synth", "undo", "pic", "start", "said", "end", "undoEnd", "undoStart", "stretch"]; out.ok = want.every((q) => out[q]); out.not = want.filter((q) => !out[q]).join(); out.heard = heard(); out.clip = JSON.stringify([cl().au, cl().len]);
    window.fdSelfTest.four588Result = out; console.log("BETA 22'S FOUR page check", JSON.stringify(out));
    return out;
  },
  // Every track tall by one button, and a track's height by a finger on its name (docs/M0-AUDIT.md 592). -> fdSelfTest.rows592Result
  rows592: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f) => { for (let i = 0; i < 40 && !f(); i++) await wait(50); await wait(60); frame1(); return !!f(); };
    const ah = (t) => (rowTl(t) && rowTl(t).ah) | 0, heard = () => (flash && flash.text) || "", ptr0 = lastPtr, finger = { pointerType: "touch" };
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: o.pointerType === "touch" ? 7 : 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const press = async (x, y, o = {}) => { ev("pointermove", x, y, o); frame1(); ev("pointerdown", x, y, o); ev("pointerup", x, y, o); await wait(60); frame1(); };
    const pull = async (x, y0, y1, o = {}) => { ev("pointermove", x, y0, o); frame1(); ev("pointerdown", x, y0, o); for (let i = 1; i <= 8; i++) { ev("pointermove", x, y0 + Math.round((y1 - y0) * i / 8), o); frame1(); await wait(15); } ev("pointerup", x, y1, o); await wait(200); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const was = [...Array(ANR).keys()].map(ah), y0 = proj.arrY; setArrange(true); for (let t = 0; t < ANR; t++) if (ah(t)) send("w_arrview", t, 3, 0, 0); await till(() => [...Array(ANR).keys()].every((t) => !ah(t))); proj.arrY = 0; lastPtr = "mouse"; select(5, 0); frame1(); frame1();
    const btn = (w) => hits.find((h) => new RegExp(w).test(h.tip || "") && h.h === 11), top = SY + LSH + HEAD, b = btn("^Make every track tall enough"); out.button = !!b;
    const at5 = ARY[5] - top; if (b) await press(b.x + 8, b.y + 5); out.tall = await till(() => [0, 1, 2, 3, 4, 5, 6, 7].every((t) => ah(t) === ARSHOW)); out.strips = !ah(8) && !ah(10); frame1(); frame1(); out.stays = Math.abs(ARY[5] - top - at5) <= 1; out.shows = arrRowH(0) >= ARTALL;
    const b2 = btn("^Every track is tall\\. Click"); out.lit = !!b2; if (b2) await press(b2.x + 8, b2.y + 5, finger); out.small = await till(() => [...Array(ANR).keys()].every((t) => !ah(t))); proj.arrY = 0; frame1(); frame1();
    // a finger on a track's name, drawn down and up; a tap there chooses it still; a mouse on the name does not change its height
    const x = OX + 20, hd = (t) => { const h = hits.find((q) => new RegExp("^Track " + (t + 1) + " ").test(q.tip || "") && q.click); return h ? { x: h.x + 20, y: h.y + (ARH >> 1) } : null; };
    lastPtr = "touch"; frame1(); let p = hd(1); out.head = !!p && !!x; if (p) { await pull(p.x, p.y, p.y + 60, finger); out.down = ah(1) === ARH + 60; p = hd(1); await pull(p.x, p.y + 30, p.y + 10, finger); out.up = ah(1) === ARH + 40; await press(p.x, p.y, finger); out.tap = sel.t === 1 && ah(1) === ARH + 40; await pull(p.x, p.y + 30, p.y - 200, finger); out.least = ah(1) === 0; }
    lastPtr = "mouse"; frame1(); p = hd(2); if (p) { await pull(p.x, p.y, p.y + 50); out.mouse = ah(2) === 0; }
    for (let t = 0; t < ANR; t++) if (ah(t) !== was[t]) send("w_arrview", t, 3, 0, was[t]); proj.arrY = y0; lastPtr = ptr0; fingers.clear(); two = null; await wait(200);
    const want = ["button", "tall", "strips", "stays", "shows", "lit", "small", "head", "down", "up", "tap", "least", "mouse"]; out.ok = want.every((q) => out[q]); out.not = want.filter((q) => !out[q]).join(); out.heard = heard();
    window.fdSelfTest.rows592Result = out; console.log("ROWS' HEIGHTS page check", JSON.stringify(out));
    return out;
  },
  // A new empty clip on the timeline (docs/M0-AUDIT.md 740): NEW CLIP HERE in an empty place's list, by the mouse and by a finger; NEW CLIP picked in LAY DOWN, then a drag and a
  // double-click; the row's button; not on an audio track; a return's row; refused in the engine's words. -> fdSelfTest.new740Result
  new740: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f) => { for (let i = 0; i < 60 && !f(); i++) await wait(40); await wait(60); frame1(); return !!f(); }, heard = () => (flash && flash.text) || "", touch0 = lastPtr;
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: o.pointerType === "touch" ? 7 : 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const pull = async (x0, y0, x1, y1, mid) => { ev("pointermove", x0, y0); frame1(); ev("pointerdown", x0, y0); for (let i = 1; i <= 8; i++) { ev("pointermove", x0 + Math.round((x1 - x0) * i / 8), y0 + Math.round((y1 - y0) * i / 8)); frame1(); } if (mid) mid(); ev("pointerup", x1, y1); frame1(); await wait(40); };
    if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const t = 5, bop = ui.bopen, tab0 = ui.tab, arrX0 = arrX; ui.bopen = false; ui.tab = 0; ui.abwd = 24; selMode = false; setArrange(true); send("w_arrgrid", 0, -1); if (rowAudio(t)) send("w_tracktype", t, 0);
    for (let q = 0; q < 11; q++) for (const i of arrParse()[q].slice()) send("w_arredit", q, i.at, 5, 0); await till(() => arrParse().every((q) => !q.length)); arrX = 0; proj.arrY = 0; select(t, 0); frame1(); frame1();
    const X = (p) => TOPX + TLW + Math.round(p * BWD / 16) - Math.round(arrX), Y = (r) => ARY[r] + 6, its = (r = t) => arrParse()[r].slice().sort((a, b) => a.at - b.at), list = (x, y) => { menu = null; mouse = { x, y }; frame1(); openListAt(mouse); return menu; }, labels = () => (menu ? menu.items.filter((q) => !q.sep).map((q) => q.label) : []);
    const btn = () => hits.find((h) => h.x === OX + TOPX + 56 && h.y > ARY[t] && h.y < ARY[t] + ARH && / lays down /.test(h.tip || "")) || hits.find((h) => new RegExp("^" + names[t] + " lays down ").test(h.tip || ""));
    // the list of an empty place
    list(X(84), Y(t)); out.first = labels()[0] === "NEW CLIP HERE" && labels()[1] === "PASTE HERE"; const row = menu && menu.items[0]; menu = null; if (row) row.pick();
    out.laid = await till(() => its().length === 1); const a = its()[0]; out.bar = !!a && a.at === 80 && a.len === 16 && a.own && a.clip >= 16; await till(() => ui.tab === 1);
    out.shown = !!a && sel.t === t && sel.c === a.clip && ui.tab === 1 && !!proj.selArr && proj.selArr.at === 80; out.said = /^CLIP 17 IS NEW ON .*, AT BAR 6: 1 BAR, EMPTY\.$/.test(heard()); out.empty = !!a && !clipOf(model, t, a.clip).notes.length && (tr(t).used | 0) === (tr(t).used & 65535);
    send("w_undo", 0); out.undo = await till(() => !its().length);
    // a finger's hold opens the same list
    ev("pointermove", X(84), Y(t), { pointerType: "touch" }); frame1(); ev("pointerdown", X(84), Y(t), { pointerType: "touch" }); await wait(450); out.finger = labels()[0] === "NEW CLIP HERE"; ev("pointerup", X(84), Y(t), { pointerType: "touch" }); menu = null; lastPtr = "mouse"; frame1();
    // LAY DOWN
    ui.tab = 0; frame1(); const b0 = btn(); out.button = !!b0; if (b0) b0.click(); out.lay = labels()[0] === "NEW CLIP" && menu.items[1].sep && labels()[1].startsWith("CLIP 1") && !menu.items[0].on; const n0 = menu && menu.items[0]; menu = null; if (n0) n0.pick(); frame1();
    out.tip = / lays down a new empty clip when you drag/.test((btn() || {}).tip || ""); let mid = null; await pull(X(64) + 2, Y(t), X(128) - 2, Y(t), () => { mid = ghost && { ...ghost }; });
    out.ghost = !!mid && mid.fresh && mid.at === 64 && mid.len === 64; out.drag = await till(() => its().length === 1) && its()[0].at === 64 && its()[0].len === 64 && its()[0].own && clipOf(model, t, its()[0].clip).len === 64; out.notes = await till(() => ui.tab === 1 && sel.c === (its()[0] || {}).clip);
    out.stays = newPicked(t); await pull(X(160) + 2, Y(t), X(176) - 2, Y(t)); out.again = await till(() => its().length === 2) && its()[1].clip !== its()[0].clip;
    // a double-click: one bar, or up to the next one
    ev("pointermove", X(136), Y(t)); frame1(); for (let i = 0; i < 2; i++) { ev("pointerdown", X(136), Y(t)); ev("pointerup", X(136), Y(t)); frame1(); } out.dbl = await till(() => its().length === 3) && its()[1].at === 128 && its()[1].len === 16; send("w_arredit", t, 128, 5, 0); await till(() => its().length === 2); send("w_arrgrid", 2, -1); await till(() => agrid() === 4);
    ev("pointermove", X(153), Y(t)); frame1(); out.oneTip = / double-click for one bar/.test((hits.find((h) => (h.tip || "").startsWith(names[t] + ", bar") && h.dbl) || {}).tip || ""); for (let i = 0; i < 2; i++) { ev("pointerdown", X(153), Y(t)); ev("pointerup", X(153), Y(t)); frame1(); } out.dblNear = await till(() => its().length === 3) && its()[1].at === 152 && its()[1].len === 8; send("w_arrgrid", 0, -1); await till(() => agrid() === 16);
    const b1 = btn(); if (b1) b1.click(); out.on = !!menu && !!menu.items[0].on && !menu.items.slice(1).some((q) => q.on); const c1 = menu && menu.items.find((q) => /^CLIP 1/.test(q.label || "")); menu = null; if (c1) c1.pick(); frame1(); out.back = !newPicked(t) && !/new empty clip/.test((btn() || {}).tip || "");
    // a return's row has it; an audio track's does not
    list(X(84), Y(8)); const r1 = menu && menu.items[0]; out.strip = !!r1 && r1.label === "NEW CLIP HERE"; menu = null; if (r1) r1.pick(); out.strip = await till(() => its(8).length === 1) && out.strip; showMaster = false; strip = -1;
    newPick(t, true); send("w_tracktype", t, 3); await till(() => rowAudio(t)); list(X(20), Y(t)); out.audio = !labels().includes("NEW CLIP HERE") && !newPicked(t); menu = null; const b2 = btn(); if (b2) b2.click(); out.audioLay = !!menu && !labels().includes("NEW CLIP"); menu = null; newPick(t, false);
    // refused: the engine's words, nothing marked for long
    send("w_arrnew", t, 0, 16); await till(() => /RECORDED AS SOUND/.test(heard())); out.refused = heard() === "AN AUDIO TRACK'S CLIPS ARE RECORDED AS SOUND.";
    ui.bopen = bop; ui.tab = tab0; arrX = arrX0; lastPtr = touch0; fingers.clear(); two = null;
    const want = ["first", "laid", "bar", "shown", "said", "empty", "undo", "finger", "button", "lay", "tip", "ghost", "drag", "notes", "stays", "again", "dbl", "oneTip", "dblNear", "on", "back", "strip", "audio", "audioLay", "refused"]; out.ok = want.every((q) => out[q]); out.not = want.filter((q) => !out[q]).join(); out.heard = heard();
    window.fdSelfTest.new740Result = out; console.log("NEW CLIPS page check", JSON.stringify(out));
    return out;
  },
  // Lines of a lane bent (docs/M0-AUDIT.md 741): white under the pointer with Alt; a drag, its dashes and its label, one step of undo; it goes with the pointer, on a line that
  // rises and on one that falls; Escape; a finger's list; what does not bend; the points of a bend without their marks. -> fdSelfTest.bend741Result
  bend741: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f) => { for (let i = 0; i < 60 && !f(); i++) await wait(40); await wait(60); frame1(); return !!f(); }, heard = () => (flash && flash.text) || "", touch0 = lastPtr;
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: o.pointerType === "touch" ? 7 : 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); }, alt = { altKey: true };
    if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const t = 1, bop = ui.bopen, arrX0 = arrX; ui.bopen = false; ui.abwd = 48; setArrange(true); send("w_arrgrid", 0, -1); send("w_arrlane", t, 2, -1); if (rowFold(t)) send("w_arrview", t, 0, 0); send("w_arrview", t, 1, 0, 1); await till(() => laneOf(t, 0, 0) >= 0); const id = laneOf(t, 0, 0);
    send("w_arrview", t, 2, 0, 60, id); for (const [p, v] of [[32, 0.1], [96, 0.9], [128, 0.5]]) send("w_arrlane", t, 0, 0, p, v, id); await till(() => lanePts(t, id).length === 3 && alaneAt(t, id).h === 60); arrX = 0; proj.arrY = 0; frame1(); frame1();
    const pw = BWD / 16, X = (p) => TOPX + TLW + Math.round(p * pw), top = () => ARY[t] + arrRowH(t), yv = (v) => top() + 58 - 2 - Math.round(v * 54), at = (p) => { const q = lanePts(t, id), k = q.findIndex((z, i) => z[0] <= p && q[i + 1] && q[i + 1][0] > p), [a, b] = [q[k], q[k + 1]]; return a[1] + (b[1] - a[1]) * (p - a[0]) / (b[0] - a[0]); };
    const dot = (x, y) => { frame1(); const z = pix(Math.floor((x + 0.5) * cv.width / FW), Math.floor((y + 0.5) * cv.height / H), 1, 1).data; return z[0] > 220 && z[1] > 215 && z[2] > 190; }, n = () => lanePts(t, id).length;
    // Alt over it: white from point to point, and that line alone; without Alt, or away from the line, not
    const m = { x: X(64), y: yv(0.5) }; ev("pointermove", m.x, m.y, alt); out.white = dot(X(48), yv(0.3)) && dot(X(80), yv(0.7)) && !dot(X(112), yv(0.7)); ev("pointermove", m.x, m.y - 14, alt); out.near = !dot(X(48), yv(0.3)); ev("pointermove", m.x, m.y); out.noAlt = !dot(X(48), yv(0.3));
    // dragged down 10 dots: drawn only, the engine told nothing; where it was taken it goes with the pointer
    ev("pointermove", m.x, m.y, alt); frame1(); ev("pointerdown", m.x, m.y, alt); for (let i = 1; i <= 10; i++) { ev("pointermove", m.x, m.y + i, alt); frame1(); }
    const b = arrBend && arrBend.b; out.follows = b < -40 && b > -90 && Math.abs(yv(0.1 + 0.8 * bendGone(0.5, b)) - (m.y + 10)) <= 1; out.quiet = n() === 3; out.curve = dot(m.x, m.y + 10);
    ev("pointerup", m.x, m.y + 10, alt); out.bent = await till(() => n() === 66); out.late = Math.abs(at(64) - (0.1 + 0.8 * bendGone(0.5, b))) < 0.01 && Math.abs(at(32) - 0.1) < 1e-4 && Math.abs(at(95.99) - 0.9) < 0.05; out.said = heard() === "LEVEL OF " + names[t].toUpperCase() + " BENDS BY " + b + ", FROM BAR 3 TO BAR 7.";
    // its points have no marks but the ends', until the pointer is on one; its own little lines do not bend
    { const P = lanePts(t, id), hid = P.map((q, i) => ptHidden(P, i, pw)); out.marks = hid.filter((q) => q).length === 63 && !hid[0] && !hid[64] && !hid[65] && !ptHidden(P, 20, 8); } ev("pointermove", X(64), yv(at(64)), alt); frame1(); out.small = !bendSeg({ t, id, pts: lanePts(t, id), x0: X(0), pw, yv, jump: false }, X(63) + 1, yv(at(63)), 6);
    send("w_undo", 0); out.undo = await till(() => n() === 3); send("w_undo", 1); await till(() => n() === 66); send("w_undo", 0); await till(() => n() === 3);
    // the falling line taken up: it goes up, as the pointer
    { const f = { x: X(112), y: yv(0.7) }; ev("pointermove", f.x, f.y, alt); frame1(); ev("pointerdown", f.x, f.y, alt); for (let i = 1; i <= 6; i++) { ev("pointermove", f.x, f.y - i, alt); frame1(); } out.falls = !!arrBend && arrBend.b < 0; ev("pointerup", f.x, f.y - 6, alt); out.up = await till(() => n() === 34) && at(112) > 0.74; send("w_undo", 0); await till(() => n() === 3); }
    // Escape calls it off; Alt and a click does nothing; back to straight sends nothing
    const rev = () => model.rev; { const r0 = rev(); ev("pointermove", m.x, m.y, alt); frame1(); ev("pointerdown", m.x, m.y, alt); for (let i = 1; i <= 8; i++) { ev("pointermove", m.x, m.y + i, alt); frame1(); } dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", altKey: true, bubbles: true })); frame1(); out.esc = heard() === "NOT BENT." && !dot(m.x, m.y + 8);
      ev("pointermove", m.x, m.y + 12, alt); ev("pointerup", m.x, m.y + 12, alt); await wait(250); ev("pointerdown", m.x, m.y, alt); ev("pointerup", m.x, m.y, alt); await wait(250); ev("pointerdown", m.x, m.y, alt); for (const i of [4, 9, 3, 0]) ev("pointermove", m.x, m.y + i, alt); ev("pointerup", m.x, m.y, alt); await wait(250); out.none = n() === 3 && rev() === r0 && !arrBend; }
    // changed under the hand (an undo at the Move): not bent
    ev("pointermove", m.x, m.y, alt); frame1(); ev("pointerdown", m.x, m.y, alt); ev("pointermove", m.x, m.y + 8, alt); send("w_arrlane", t, 0, 0, 64, 0.2, id); await till(() => n() === 4); ev("pointerup", m.x, m.y + 8, alt); await wait(250); out.changed = heard() === "THE LINE IS NOT WHAT IT WAS: IT IS NOT BENT." && n() === 4; send("w_arrlane", t, 1, 0, 64, 0, id); await till(() => n() === 3);
    // a finger holds on the line: EARLY, STRAIGHT and LATE, one tried after the other; away from it, the lane's own list alone
    const F = { pointerType: "touch" }; ev("pointermove", m.x, m.y + 6, F); frame1(); ev("pointerdown", m.x, m.y + 6, F); await wait(450); ev("pointerup", m.x, m.y + 6, F); frame1(); const q = menu && menu.items[0]; out.list = !!q && q.seg && q.seg.join() === "EARLY,STRAIGHT,LATE" && q.cur === 1 && menu.items[1].sep && menu.items[2].label === "CLEAR THE LANE" && menu.title === "LEVEL OF " + names[t].toUpperCase();
    if (out.list) { q.pick(0); out.early = await till(() => n() === 66) && Math.abs(at(64) - (0.1 + 0.8 * bendGone(0.5, 70))) < 0.01 && q.cur === 0 && !!menu && / BENDS EARLY, /.test(heard()); q.pick(2); out.late2 = await till(() => at(64) < 0.5) && Math.abs(at(64) - (0.1 + 0.8 * bendGone(0.5, -70))) < 0.01 && q.cur === 2; q.pick(1); out.straight = await till(() => n() === 3) && q.cur === 1 && / IS STRAIGHT, /.test(heard()); }
    menu = null; lastPtr = "mouse"; mouse = { x: m.x, y: m.y - 20 }; frame1(); openListAt(mouse); out.plain = !!menu && menu.items[0].label === "CLEAR THE LANE"; menu = null;
    // a level line and a lane in steps do not bend
    send("w_arrlane", t, 0, 0, 96, 0.1, id); await till(() => Math.abs(lanePts(t, id)[1][1] - 0.1) < 1e-4); ev("pointermove", X(64), yv(0.1), alt); out.level = !dot(X(48), yv(0.1)); { const tipAt = () => (hits.find((h) => h.menu && h.w > 200 && h.y <= yv(0.1) && h.y + h.h > yv(0.1) && (h.tip === BEND_FLAT || /^LEVEL of /.test(h.tip || ""))) || {}).tip; out.levelSays = tipAt() === BEND_FLAT; ev("pointermove", X(64), yv(0.1)); frame1(); out.levelSays = out.levelSays && tipAt() !== BEND_FLAT; } out.steps = !bendSeg({ t, id, pts: [[0, 0], [64, 1]], x0: 0, pw: 3, yv: (v) => 50 - v * 50, jump: true }, 96, 25, 6);
    ui.bopen = bop; arrX = arrX0; lastPtr = touch0; fingers.clear(); two = null; altHeld = false;
    const want = ["white", "near", "noAlt", "follows", "quiet", "curve", "bent", "late", "said", "marks", "small", "undo", "falls", "up", "esc", "none", "changed", "list", "early", "late2", "straight", "plain", "level", "levelSays", "steps"]; out.ok = want.every((z) => out[z]); out.not = want.filter((z) => !out[z]).join(); out.heard = heard(); out.b = b;
    window.fdSelfTest.bend741Result = out; console.log("BENT LINES page check", JSON.stringify(out));
    return out;
  },
  // Notes recorded onto the timeline (docs/M0-AUDIT.md 742): Record in the arranger with nothing under the playhead, the clock standing and running; drawn as sound is; ended by
  // Record, by Stop and by the loop's end; called off; R; chosen, its notes open; what it does elsewhere is as it was. -> fdSelfTest.rec742Result
  rec742: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) await wait(20); await wait(30); frame1(); return !!f(); }, heard = () => (flash && flash.text) || "";
    const t = 6, its = () => arrParse()[t].slice().sort((a, b) => a.at - b.at), rec = () => { frame1(); const h = hits.find((q) => q.y === 5 && q.x > 205 && q.x < 215 && q.w === 18 && q.click); if (h) h.click(); return h ? h.tip : ""; }, on = () => (S.state[8] & 2) > 0, key = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true }));
    if (showMaster) { showMaster = false; strip = -1; } if (on()) send("w_rec", 0); if (S.state[0] > 0) send("w_play", 0); await wait(300);
    const bop = ui.bopen, tab0 = ui.tab, bpm0 = S.state[1], arrX0 = arrX, nm = trackName(t); ui.bopen = false; ui.tab = 0; ui.abwd = 24; setArrange(true); send("w_arrback"); send("w_bpm", 200); send("w_arrloop", 0, 0); send("w_arrgrid", 0, -1); if (tr(t).type !== 0) send("w_tracktype", t, 0); await wait(300);
    for (let q = 0; q < 8; q++) for (const i of arrParse()[q].slice()) send("w_arredit", q, i.at, 5, 0); await till(() => !its().length); select(t, 0); arrX = 0; proj.arrY = 0; frame1();
    const red = (p, dy) => { const x = pix(Math.floor((TOPX + TLW + Math.round(p * BWD / 16) - Math.round(arrX) + 0.5) * cv.width / FW), Math.floor((ARY[t] + dy + 0.5) * cv.height / H), 1, 1).data; return x[0] > 180 && x[1] < 130; };
    // the clock standing, the playhead at bar 3: it starts, and the clip grows from there, a bar at a time
    send("w_arrseek16", 32); await wait(250); out.tip = rec() === "Record what you play on the keys onto the timeline of " + nm + ", in a new clip, from the playhead: it starts playing. R"; out.says = heard() === "RECORDING NOTES ONTO THE TIMELINE OF " + nm + " FROM THE PLAYHEAD. PRESS RECORD AGAIN TO END AT A BAR.";
    out.on = await till(() => recNotes() && recNotes().st === 2) && recNotes().t === t && recNotes().at === 32 && S.state[0] > 0 && on(); send("w_pad", t, 60, 100); await wait(80); send("w_pad", t, 60, 0); frame1(); out.red = red(37, ARH - 5);
    out.grows = await till(() => recNotes() && recNotes().len === 32); send("w_pad", t, 64, 100); await wait(80); send("w_pad", t, 64, 0); out.endTip = rec() === "Recording notes onto the timeline of " + nm + ". Click to end it at the coming bar"; out.ends = heard() === "THE RECORDING ENDS AT THE COMING BAR. STOP ENDS IT AT ONCE."; await wait(60); rec(); out.twice = heard() === "THE RECORDING ENDS AT THE COMING BAR.";
    await till(() => !recNotes()); out.landed = await till(() => /^RECORDED /.test(heard())); const a = its()[0]; out.shape = its().length === 1 && a.at === 32 && a.len === 32 && a.own; out.said = heard() === "RECORDED 2 BARS, 2 NOTES, ONTO THE TIMELINE OF " + nm + ", AT BAR 3. UNDO TAKES IT OUT AGAIN."; out.playsOn = S.state[0] > 0 && !on();
    out.shown = !!a && sel.t === t && sel.c === a.clip && ui.tab === 1 && !!proj.selArr && proj.selArr.at === 32; send("w_play", 0); await wait(200); send("w_undo", 0); out.undo = await till(() => !its().length); send("w_undo", 1); await till(() => its().length === 1);
    // over a clip, on a track that plays its session, and with the session shown: as ever, into the playing clip
    send("w_arrseek16", 40); await wait(250); out.over = !recOnto() && /^Record: write what you play/.test(rec()); await till(on); out.over = out.over && on() && !recNotes() && S.state[0] === 0; rec(); await till(() => !on());
    send("w_arrseek16", 96); await wait(200); out.free = recOnto(); send("w_launch", t, 0); await till(() => !follows(t)); out.session = !follows(t) && !recOnto(); send("w_play", 0); send("w_arrback"); await till(() => follows(t)); setArrange(false); out.away = !recOnto(); setArrange(true);
    // while it plays: it waits for the next bar, in a box that blinks; called off; then R, and Stop ends it at once
    send("w_bpm", 90); send("w_arrseek16", 98); send("w_play", 1); await wait(150); rec(); out.waitSays = / FROM THE NEXT BAR\. /.test(heard()); out.waits = await till(() => recNotes() && recNotes().st === 1, 1200) && recNotes().at === 112;
    { let lit = 0, dark = 0; for (let i = 0; i < 8 && recNotes() && recNotes().st === 1; i++) { frame1(); if (red(118, 1)) lit++; else dark++; await wait(110); } out.blinks = lit > 0 && dark > 0; }
    rec(); out.off = heard() === "NOT RECORDING AFTER ALL." && await till(() => !recNotes() && !on()) && its().length === 1;
    send("w_bpm", 200); send("w_play", 0); await wait(200); send("w_arrseek16", 160); await wait(250); ui.tab = 0; key("r"); out.key = await till(() => recNotes() && recNotes().st === 2 && recNotes().at === 160); send("w_play", 0);
    out.stop = await till(() => heard() === "NOTHING WAS PLAYED: 1 BAR OF SILENCE IS ON THE TIMELINE OF " + nm + ", AT BAR 11. UNDO TAKES IT OUT AGAIN.") && its().some((i) => i.at === 160 && i.len === 16) && ui.tab === 1; out.stopHeard = heard();
    // the loop's end ends it
    const quiet = async () => { send("w_play", 0); await wait(150); if (on()) { send("w_rec", 0); await till(() => !on()); } };
    await quiet(); send("w_arrloop16", 192, 32); send("w_arrseek16", 192); await wait(250); rec(); out.loopSays = / TO END AT A BAR, OR THE LOOP'S END ENDS IT\.$/.test(heard()); out.loop = await till(() => its().some((i) => i.at === 192 && i.len === 32), 8000); out.loop = await till(() => !recNotes()) && out.loop && its().find((i) => i.at === 192).len === 32;
    // refused, in the engine's words: TUMBLE has no steps
    await quiet(); send("w_arrloop", 0, 0); send("w_arrseek16", 320); send("w_seqtype", t, 2); await till(() => S.seq[t] === 2); rec(); out.refused = await till(() => heard() === "TUMBLE HAS NO STEPS TO RECORD INTO."); await wait(200); out.onto = proj.tlRec === null; sayNow(""); rec(); out.onto = await till(() => heard() === "TUMBLE HAS NO STEPS TO RECORD INTO.") && out.onto; send("w_seqtype", t, 0);
    await quiet(); send("w_bpm", bpm0); ui.bopen = bop; ui.tab = tab0; arrX = arrX0; proj.tlRec = null; await wait(200);
    const want = ["tip", "says", "on", "red", "grows", "endTip", "ends", "twice", "landed", "shape", "said", "playsOn", "shown", "undo", "over", "free", "session", "away", "waitSays", "waits", "blinks", "off", "key", "stop", "loopSays", "loop", "refused", "onto"]; out.ok = want.every((q) => out[q]); out.not = want.filter((q) => !out[q]).join(); out.heard = heard(); out.items = its().map((i) => i.at + "+" + i.len).join(" ");
    window.fdSelfTest.rec742Result = out; console.log("RECORDING NOTES ONTO THE TIMELINE page check", JSON.stringify(out));
    return out;
  },
  // Sound recorded onto the timeline (docs/M0-AUDIT.md 593), from what Feverdream itself plays: the Record button with the arranger shown; from the playhead while the
  // clock stands and from the next bar while it runs; the clip growing on its row; ended at a bar, by the loop's end and by Stop; what was there replaced; undone; with the
  // session shown, into a slot as ever. -> fdSelfTest.record593Result
  record593: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) await wait(30); await wait(40); frame1(); return !!f(); };
    const heard = () => (flash && flash.text) || "", t = 6, items = () => arrParse()[t].slice().sort((a, b) => a.at - b.at), shape = () => items().map((i) => i.at + "+" + i.len).join(" "), au = (i) => clipOf(model, t, i.clip).au;
    if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const bop = ui.bopen, tab0 = ui.tab, bpm0 = S.state[1], arrX0 = arrX, arrY0 = proj.arrY; ui.bopen = false; arrX = 0; proj.arrY = 0; ui.abwd = 24; setArrange(true); send("w_arrback"); send("w_bpm", 240); send("w_arrloop", 0, 0); send("w_arrgrid", 0, -1); send("w_tracktype", t, 3); await wait(500);
    for (let q = 0; q < 8; q++) for (const i of arrParse()[q].slice()) send("w_arredit", q, i.at, 5, 0);
    send("w_arrlay", 0, 0, 256, 0, 0); send("w_audiofrom", t, 3, 0); await till(() => !items().length && (model.tracks[t].afrom | 0) === 3); select(t, 0); frame1(); frame1();
    const rec = () => { frame1(); const h = hits.find((q) => q.y === 5 && q.x < 400 && q.click && (q.tip === recTip() || /^Record .* onto the timeline of /.test(q.tip || ""))); if (h) h.click(); return !!h; };
    // the clock standing, the playhead at bar 3: it starts, and records from there
    send("w_arrseek16", 32); await wait(250); out.tip = /^Record the mix onto the timeline of .*, from the playhead: it starts playing\. R$/.test(recTip()); out.button = rec(); out.says = /^RECORDING THE MIX ONTO THE TIMELINE OF .* FROM THE PLAYHEAD\. PRESS RECORD AGAIN TO END AT A BAR\.$/.test(heard());
    out.on = await till(() => recTl() && recTl().st === 2) && recTl().at === 32 && recTl().t === t && S.state[0] > 0; await till(() => recTl() && recTl().len > 10); const l1 = recTl() ? recTl().len : 0; frame1(); frame1();
    const gx = TOPX + TLW, red = () => { const px = cv.getContext("2d").getImageData(Math.round((gx + Math.round(34 * BWD / 16) - Math.round(arrX)) * cv.width / FW), Math.round((ARY[t] + 12) * cv.height / H), 1, 1).data; return px[0] > 180 && px[1] < 120; }; out.red = red();
    await wait(200); out.grows = !!recTl() && recTl().len > l1; rec(); out.ends = /^THE RECORDING ENDS AT THE COMING BAR/.test(heard()); await till(() => recState() === 0); out.landed = await till(() => items().length === 1);
    const a = items()[0]; out.shape = !!a && a.at === 32 && a.len % 16 === 0 && a.len >= 16 && a.own && !!au(a); out.said = await till(() => /^RECORDED \d+ BARS? ONTO THE TIMELINE OF .*, AT BAR 3\. UNDO TAKES IT OUT AGAIN\.$/.test(heard()));
    out.shown = sel.t === t && !!a && sel.c === a.clip; out.sound = await till(() => { const q = a && userSamples.get(t + ":" + (au(a)[0] - 1)); return !!q && q.data.length > 20000 && q.data.some((v) => Math.abs(v) > 0.01); });
    send("w_undo", 0); out.undo = await till(() => !items().length); send("w_undo", 1); await till(() => items().length === 1);
    // while it plays: from the next bar; Stop ends it at once. Over the one there, which gives way
    send("w_arrseek16", 24); send("w_play", 1); await wait(120); rec(); out.waits = await till(() => recTl() && recTl().st === 1 && recTl().at === 32, 1500); await till(() => recTl() && recTl().st === 2 && recTl().len > 5); send("w_play", 0); await till(() => recState() === 0); await wait(400);
    const b = items()[0]; out.stop = !!b && b.at === 32 && b.len >= 5 && b.len < 16 && !!au(b) && au(b)[0] !== au(a)[0]; { const c = items()[1]; out.over = !!c && c.at === 32 + b.len && c.at + c.len === 32 + a.len && au(c)[0] === au(a)[0]; }      // (what it did not reach plays on)
    // the loop's end ends it
    send("w_arrloop16", 64, 16); send("w_arrseek16", 64); await wait(250); rec(); out.loopSays = / OR THE LOOP'S END ENDS IT\./.test(heard()); out.loop = await till(() => items().some((i) => i.at === 64 && i.len === 16)) && S.state[0] > 0; await till(() => recState() === 0); out.hears = await till(() => S.live[2] === (items().find((i) => i.at === 64) || { clip: -5 }).clip, 3000);
    send("w_play", 0); send("w_arrloop", 0, 0); await wait(200);
    // the session shown: into the slot
    setArrange(false); select(t, 3); frame1(); const n0 = items().length; await audioRec(); await till(() => recState() === 2); out.session = !recTl() && (S.live[8] | 0) === 3; await wait(400); await audioRec(); await till(() => recState() === 0); out.slot = await till(() => !!clipOf(model, t, 3).au) && items().length === n0;
    send("w_play", 0); send("w_bpm", bpm0); ui.bopen = bop; ui.tab = tab0; arrX = arrX0; proj.arrY = arrY0; await wait(200);
    const want = ["tip", "button", "says", "on", "red", "grows", "ends", "landed", "shape", "said", "shown", "sound", "undo", "waits", "stop", "over", "loopSays", "loop", "hears", "session", "slot"]; out.ok = want.every((q) => out[q]); out.not = want.filter((q) => !out[q]).join(); out.items = shape(); out.heard = heard();
    window.fdSelfTest.record593Result = out; console.log("RECORDING ONTO THE TIMELINE page check", JSON.stringify(out));
    return out;
  },
  // Another project opened while something for the one before is on its way (docs/M0-AUDIT.md 600): the demo put in by its command alone, as one opened at the
  // Move reaches the page. A sound file being read, a kit's sounds, a microphone asked for: none reaches the new project; what was chosen and what waited is let go;
  // a project this page opens with its own sounds still gets them, though its epoch comes after it. -> fdSelfTest.other600Result
  other600: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) await wait(30); return !!f(); }, heard = () => (flash && flash.text) || "";
    const elsewhere = async () => { const e = epochSeen; send("w_demo"); await till(() => epochSeen !== e); await wait(60); };
    const snd = new Float32Array(4410).map((_, i) => Math.sin(i / 9) * 0.5), wav = wavFloat(snd), file = (name) => ({ name, arrayBuffer: async () => wav.buffer.slice(0) }), holds = (n) => JSON.stringify(model.tracks).includes(n) || [...userSamples.values()].some((q) => q.name === n);
    const own = Object.getOwnPropertyDescriptor(ac, "decodeAudioData"), dec = ac.decodeAudioData.bind(ac), slow = (ms) => { ac.decodeAudioData = async (b) => { await wait(ms); return dec(b); }; }, mic0 = micOpen, put0 = putSound; let puts = 0;
    if (showMaster) { showMaster = false; strip = -1; }
    try {
      projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(500);
      const t = model.tracks.findIndex((q) => q.type === 2); select(t, 0); await wait(200);
      const slot = curSlot(t);
      // a file let go on a pad: in, when nothing else happens; not in the project that came meanwhile
      slow(60); await loadFile(file("STAYS600.wav")); out.lands = await till(() => holds("STAYS600"));
      slow(700); const p1 = loadFile(file("GOES600.wav")); await wait(80); await elsewhere(); out.came = !holds("STAYS600") || "the old project is still there"; await p1; await wait(250);
      out.file = !holds("GOES600"); out.fileSaid = heard() === "ANOTHER PROJECT WAS OPENED MEANWHILE. NOTHING WAS CHANGED IN IT.";
      // a kit's own sound, on its way into the place that names it
      S.state[16 + t * 20 + 19] = 65535; const dv = slotDev(t, slot); dv.path = "page:KIT600"; const p2 = feedSounds({ t, name: "K", what: "KIT", wants: [{ slot, path: "page:KIT600", name: "KIT600", wav: new Uint8Array(wavFloat(snd, 48000)) }] });
      putSound = (...a) => { puts++; return put0(...a); };
      await wait(80); const began = kitBusy; await elsewhere(); await p2; await wait(200); out.kit = began && !puts && !kitBusy; putSound = put0;
      // the microphone asked for, and allowed only after
      send("w_tracktype", 6, 3); await till(() => tr(6).type === 3); select(6, 0); await wait(100);
      micOpen = async () => { await wait(500); mic = { late: 0, stream: null, src: null }; return true; }; const p3 = audioRec(); await wait(60); await elsewhere(); await p3; mic = null; await wait(200); out.mic = /NOTHING IS BEING RECORDED\.$/.test(heard()) && recState() === 0; micOpen = mic0;
      // what was chosen and what waited
      proj.pendingKit = { t, until: now + 4000, rev: -1, seen: 0, wants: [] }; proj.pendingFit = { t, c: 0, until: now + 2000 }; proj.padRecAsk = { t, pad: 0, at: performance.now() }; proj.selPt = { t, id: 0, pos: 0 }; proj.selPts = { t, id: 0, pos: new Set([0]) }; proj.rollKey = 40; proj.arrClip[2] = 5;
      await elsewhere(); out.letGo = !proj.pendingKit && !proj.pendingFit && !proj.padRecAsk && !proj.selPt && !proj.selPts && proj.rollKey < 0 && proj.arrClip[2] < 0;
      // a project opened here with its own sounds, read slower than its epoch comes
      select(t, 0); slow(60); await loadFile(file("STAYS600.wav")); await till(() => holds("STAYS600")); await wait(200);
      const text = new TextDecoder().decode(await stProject()), ref = /"((?:page|proj)[^"]*STAYS600[^"]*)"/.exec(text), next = text.split(ref ? ref[1] : "?").join("proj:OWN600.wav"), data = new TextEncoder().encode(next);
      slow(600); bundlesIn.set("file", { model: fromSnapshot(next), sounds: new Map([["OWN600.wav", new Uint8Array(wav)]]) }); node.port.postMessage({ load: data, name: "OWN600", why: "file" }, [data.buffer]);
      out.ownSounds = !!ref && await till(() => /^OPENED WITH 1 SOUND FROM ITS OWN FOLDER\.$/.test(heard())) && [...userSamples.values()].some((q) => q.name === "OWN600");
    } finally { if (own) Object.defineProperty(ac, "decodeAudioData", own); else delete ac.decodeAudioData; micOpen = mic0; putSound = put0; mic = null; }
    out.ok = ["lands", "came", "file", "fileSaid", "kit", "mic", "letGo", "ownSounds"].every((k) => out[k] === true);
    window.fdSelfTest.other600Result = out; console.log("ANOTHER PROJECT MEANWHILE page check", JSON.stringify(out));
    return out;
  },
  // A list or a name box open when another project is opened (docs/M0-AUDIT.md 605): shut, nothing picked and nothing named, and said; with neither open, nothing is
  // said; one opened by this page shuts them too. -> fdSelfTest.shut605Result
  shut605: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) await wait(30); return !!f(); }, heard = () => (flash && flash.text) || "";
    const elsewhere = async () => { const e = epochSeen; send("w_demo"); await till(() => epochSeen !== e); await wait(60); }, words = "ANOTHER PROJECT WAS OPENED: WHAT WAS OPEN HERE WAS OF THE ONE BEFORE, AND IS SHUT.";
    if (showMaster) { showMaster = false; strip = -1; }
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200); setArrange(false); select(0, 0); draw(performance.now());
    const name0 = model.tracks[0].name;
    clipMenu(0, 0); out.listOpen = !!menu; await elsewhere(); out.list = !menu && heard() === words;
    say("QUIET605."); rename(0, 0, SY, {}); nameIn.value = "WRONG605"; out.boxOpen = !!edit; await elsewhere(); await wait(300); out.box = !edit && heard() === words && model.tracks[0].name === name0 && names[0] !== "WRONG605";
    say("QUIET605."); await elsewhere(); out.quiet = heard() === "QUIET605.";
    clipMenu(0, 0); projectReplaced("w_demo", "THE DEMO PROJECT"); out.mine = !menu && heard() === "THE DEMO PROJECT"; await wait(1200);
    out.ok = ["listOpen", "list", "boxOpen", "box", "quiet", "mine"].every((k) => out[k] === true);
    window.fdSelfTest.shut605Result = out; console.log("WHAT WAS OPEN IS SHUT page check", JSON.stringify(out));
    return out;
  },
  // FILE's NEW PROJECT, THE DEMO PROJECT and OPEN A PROJECT FILE (docs/M0-AUDIT.md 606): on a host that keeps projects each is asked of it as a project of its own, and no command that
  // empties the open one is ever sent; how it went is said with the list not on the screen; in a browser alone, as before: asked first, then the command. -> fdSelfTest.file606Result
  file606: async () => {
    const out = {}, host0 = hostProj, info0 = projInfo, wait0 = projWait, askT0 = projAskT, port = node.port, own = Object.getOwnPropertyDescriptor(port, "postMessage"), pm = port.postMessage, sent = [], heard = () => (flash && flash.text) || "";
    const row = (n) => { fileMenu(100); const it = menu.items.find((q) => q.label === n); menu = null; return it; }, whole = () => sent.filter((m) => /^PROJECT_/.test(m.name || "") || m.fresh).length;
    try {
      port.postMessage = function (m, x) { if (m && (m.projDo || m.projList || m.fresh || /^PROJECT_/.test(m.name || ""))) { sent.push(m); return; } return pm.call(this, m, x); };
      hostProj = true; projInfo = { open: "WEIRD_DROP", seq: 4, list: ["WEIRD_DROP"], busy: 0, msg: "" };
      row("NEW PROJECT").pick(); out.asks = sent.length === 1 && !!sent[0].projDo && sent[0].projDo.what === 2 && !menu; out.says = heard() === "A NEW PROJECT. WEIRD DROP IS SAVED FIRST.";
      projGot({ open: "WEIRD_DROP", seq: 4, busy: 1, took: 1, msg: "", list: [] }); projAskT = -1e9; projDue(); out.polls = sent.length === 2 && !!sent[1].projList;
      projGot({ open: "PROJECT_1", seq: 5, busy: 0, ok: 1, what: 2, msg: "PROJECT_1", list: [] }); out.told = heard() === "NEW PROJECT: PROJECT 1."; projAskT = -1e9; projDue(); out.rests = sent.length === 2;
      sent.length = 0; row("THE DEMO PROJECT").pick(); out.demo = sent.length === 1 && !!sent[0].projDo && sent[0].projDo.what === 9; projGot({ open: "DEMO_1", seq: 6, busy: 0, ok: 1, what: 9, msg: "DEMO_1", list: [] }); out.demoTold = heard() === "THE DEMO, IN A NEW PROJECT: DEMO 1.";
      out.file = /as a project of its own/.test(row("OPEN A PROJECT FILE").tip); out.none = !whole();
      hostProj = false; sent.length = 0; row("NEW PROJECT").pick(); out.alone = !sent.length && !!menu && menu.title === "THROW THIS PROJECT AWAY?"; menu = null;
    } finally { if (own) Object.defineProperty(port, "postMessage", own); else delete port.postMessage; hostProj = host0; projInfo = info0; projWait = wait0; projAskT = askT0; menu = null; }
    const want = ["asks", "says", "polls", "told", "rests", "demo", "demoTold", "file", "none", "alone"]; out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true);
    window.fdSelfTest.file606Result = out; console.log("FILE ON A HOST WITH PROJECTS page check", JSON.stringify(out));
    return out;
  },
  // A project's safety copy and Save Incremental (docs/M0-AUDIT.md 607): the browser's right-click menus and FILE, on a host that keeps projects. OPEN THE SAFETY COPY only for a project that
  // has one, open or not; SAVE INCREMENTAL after SAVE AS... and in FILE after OPEN A PROJECT FILE, never in a browser alone; what each asks and says. -> fdSelfTest.safe607Result
  safe607: async () => {
    const out = {}, host0 = hostProj, info0 = projInfo, wait0 = projWait, askT0 = projAskT, of0 = projSafeOf, eng0 = engine, port = node.port, own = Object.getOwnPropertyDescriptor(port, "postMessage"), pm = port.postMessage, sent = [], heard = () => (flash && flash.text) || "";
    const SAFE_TIP = "The project as it was when it was last opened, as a project of its own. Nothing is replaced", INCR_TIP = "Save it under the next number (NAME 1, NAME 2) and go on in that one. The one before stays as it was";
    const menuOf = (label) => { const list = []; projRows(list); const it = list.find((q) => q.label === label && q.menu); if (!it) return []; it.menu(); const m = menu ? menu.items : []; menu = null; return m; };
    const pickOf = (m, label) => (m.find((q) => q.label === label) || { pick: () => {}, tip: "" });
    const fileRows = () => { fileMenu(100); const m = menu.items; menu = null; return m; }, labels = (m) => m.map((q) => q.label);
    try {
      port.postMessage = function (m, x) { if (m && (m.projDo || m.projList)) { sent.push(m); return; } return pm.call(this, m, x); };
      hostProj = true; engine = { host: "move" }; projAskT = 1e12; projInfo = { open: "WEIRD_DROP", seq: 4, list: ["NO_COPY", "OLD_ONE", "WEIRD_DROP"], safe: ["OLD_ONE", "WEIRD_DROP"], busy: 0, msg: "" };
      const mine = menuOf("WEIRD DROP"), old = menuOf("OLD ONE"), none = menuOf("NO COPY"), ln = labels(mine);
      out.incrRow = ln.indexOf("SAVE INCREMENTAL") === ln.indexOf("SAVE AS...") + 1 && pickOf(mine, "SAVE INCREMENTAL").tip === INCR_TIP;
      out.safeOpen = mine.some((q) => q.label === "OPEN THE SAFETY COPY" && q.tip === SAFE_TIP);
      out.safeOther = old.some((q) => q.label === "OPEN THE SAFETY COPY" && q.tip === SAFE_TIP) && !labels(old).includes("SAVE INCREMENTAL");
      out.noneNoRow = none.length > 0 && !labels(none).includes("OPEN THE SAFETY COPY");
      sent.length = 0; pickOf(mine, "SAVE INCREMENTAL").pick();
      out.incrAsks = sent.length === 1 && sent[0].projDo.what === 6 && heard() === "SAVING WEIRD DROP UNDER THE NEXT NUMBER.";
      projGot({ open: "WEIRD_DROP_1", seq: 5, busy: 0, ok: 1, what: 6, msg: "WEIRD_DROP_1", list: [] }); out.incrTold = heard() === "SAVED AS: WEIRD DROP 1.";
      projInfo = { open: "WEIRD_DROP_1", seq: 5, list: ["OLD_ONE", "WEIRD_DROP_1"], safe: ["OLD_ONE"], busy: 0, msg: "" };
      sent.length = 0; pickOf(menuOf("OLD ONE"), "OPEN THE SAFETY COPY").pick();
      const asked = sent.filter((m) => m.projDo); out.safeAsks = asked.length === 1 && asked[0].projDo.what === 11 && asked[0].projDo.name === "OLD_ONE";
      projGot({ open: "OLD_ONE_SAFE", seq: 6, busy: 0, ok: 1, what: 11, msg: "OLD_ONE_SAFE", list: [] }); out.safeTold = heard() === "THE SAFETY COPY OF OLD ONE IS OPEN AS OLD ONE SAFE.";
      const fl = labels(fileRows()); out.fileRow = fl.indexOf("SAVE INCREMENTAL") === fl.indexOf("OPEN A PROJECT FILE") + 1 && pickOf(fileRows(), "SAVE INCREMENTAL").tip === INCR_TIP;
      sent.length = 0; pickOf(fileRows(), "SAVE INCREMENTAL").pick(); out.fileAsks = sent.length === 1 && sent[0].projDo.what === 6;
      hostProj = false; out.alone = !labels(fileRows()).includes("SAVE INCREMENTAL");
    } finally { if (own) Object.defineProperty(port, "postMessage", own); else delete port.postMessage; hostProj = host0; projInfo = info0; projWait = wait0; projAskT = askT0; projSafeOf = of0; engine = eng0; menu = null; }
    const want = ["incrRow", "safeOpen", "safeOther", "noneNoRow", "incrAsks", "incrTold", "safeAsks", "safeTold", "fileRow", "fileAsks", "alone"]; out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true);
    window.fdSelfTest.safe607Result = out; console.log("SAFETY COPY AND SAVE INCREMENTAL page check", JSON.stringify(out));
    return out;
  },
  // An audio clip between audio tracks (docs/M0-AUDIT.md 604): dragged, dragged with Alt, cut and pasted in the session; dragged, copied and pasted, and two at once
  // on the timeline: its sound goes with it, and so does the file this page keeps for it; one undo; onto a track of notes refused. -> fdSelfTest.audio604Result
  audio604: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(40); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const drag = async (a, b, o = {}) => { ev("pointermove", a.x, a.y, o); frame1(); ev("pointerdown", a.x, a.y, o); ev("pointermove", a.x + 5, a.y + 1, o); frame1(); ev("pointermove", b.x, b.y, o); frame1(); frame1(); ev("pointerup", b.x, b.y, o); await wait(80); };
    const cmdK = (key) => dispatchEvent(new KeyboardEvent("keydown", { key, metaKey: MAC, ctrlKey: !MAC, bubbles: true }));
    const snd = (n) => new Float32Array(22050).map((_, i) => Math.sin(i / n) * 0.4), file = (name, n) => { const w = wavFloat(snd(n)); return { name, arrayBuffer: async () => w.buffer.slice(0) }; };
    // the clip plays the sound of that name there, and this page keeps that sound's file for that place
    const plays = (t, c, n) => { const k = sndOf(t, c), q = k ? userSamples.get(t + ":" + (k - 1)) : null; return k > 0 && ((model.tracks[t].sounds || [])[k - 1] || "").includes(n) && !!q && nameOf(q.name) === n && q.t === t && q.slot === k - 1; };
    const A = 5, B = 6, sl = (t, k) => { frame1(); return { x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) }; }, used = (t, k) => slotUsed(t, k);
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const bop = ui.bopen, arrX0 = arrX, top0 = rowTop, bwd0 = ui.abwd; ui.bopen = false; setArrange(false); rowTop = 0;
    for (const q of [A, B]) { send("w_tracktype", q, 4); send("w_tracktype", q, 3); for (let c = 0; c < 8; c++) send("w_clipop", q, c, 0); } for (let q = 0; q < 8; q++) for (const i of arrParse()[q].slice()) send("w_arredit", q, i.at, 5, 0);
    await till(() => tr(A).type === 3 && tr(B).type === 3 && arrParse().every((q) => !q.length)); await wait(300);
    select(A, 0); await wait(150); await loadFile(file("ONE604.wav", 9)); out.loaded = await till(() => plays(A, 0, "ONE604"));
    select(A, 1); await wait(150); await loadFile(file("TWO604.wav", 14)); out.loaded2 = await till(() => plays(A, 1, "TWO604")); await wait(200);
    await drag(sl(A, 1), sl(B, 2)); out.moved = await till(() => plays(B, 2, "TWO604")) && !sndOf(A, 1) && / MOVED TO SLOT 3 OF /.test(heard());
    cmdK("z"); out.undone = await till(() => plays(A, 1, "TWO604") && !sndOf(B, 2)); await wait(200);
    await drag(sl(A, 1), sl(B, 3), { altKey: true }); out.copied = await till(() => plays(B, 3, "TWO604")) && plays(A, 1, "TWO604");
    { const a = sl(A, 0), b = sl(B, 4); stPress(a.x, a.y); cmdK("x"); await till(() => !sndOf(A, 0)); stPress(b.x, b.y); cmdK("v"); out.cutPaste = await till(() => plays(B, 4, "ONE604")); await wait(500); const a2 = sl(A, 0); stPress(a2.x, a2.y); cmdK("v"); out.pasteBack = await till(() => plays(A, 0, "ONE604")); }
    const N = model.tracks.findIndex((q, i) => q.type === 0 && i < 5), u0 = used(N, 7); await drag(sl(A, 1), sl(N, 7)); await wait(300); frame1(); out.notes = heard() === AU_KIND && used(N, 7) === u0 && plays(A, 1, "TWO604");
    // the timeline
    setArrange(true); arrX = 0; proj.arrY = 0; ui.abwd = 48; send("w_arrgrid", 0, 2); await wait(400); frame1(); frame1();
    const at = (t, p) => arrParse()[t].find((i) => i.at === p), X = (p) => TOPX + TLW + Math.round(p * BWD / 16) - Math.round(arrX) + 12, Y = (t) => ARY[t] + 6, pt = (t, p) => ({ x: X(p), y: Y(t) });
    send("w_arrlay", A, 0, 16, 0, 0); send("w_arrlay", A, 32, 16, 1, 0); await till(() => at(A, 0) && at(A, 32));
    await drag(pt(A, 0), pt(B, 64)); out.itemMoved = await till(() => at(B, 64) && plays(B, at(B, 64).clip, "ONE604")) && !at(A, 0);
    cmdK("z"); out.itemUndone = await till(() => at(A, 0) && !at(B, 64)); await wait(200);
    proj.selArr = { t: A, at: 32 }; lastPick = "item"; arrCopyItem(A, at(A, 32)); arrPaste(B, 96); out.itemPasted = await till(() => at(B, 96) && plays(B, at(B, 96).clip, "TWO604"));
    manySet([{ t: A, at: 0 }, { t: A, at: 32 }]); await wait(60); manyMove(128, 1, false); out.many = await till(() => at(B, 128) && at(B, 160) && plays(B, at(B, 128).clip, "ONE604") && plays(B, at(B, 160).clip, "TWO604")) && !arrParse()[A].length;
    manySet([{ t: B, at: 128 }, { t: B, at: 160 }]); await wait(60); manyCopy(false); await till(() => proj.arrCopy && proj.arrCopy.many === 2); manyPaste(256, -1); out.manyPaste = await till(() => at(A, 256) && at(A, 288) && plays(A, at(A, 256).clip, "ONE604") && plays(A, at(A, 288).clip, "TWO604"));
    { proj.arrMany = []; proj.selArr = null; arrX = 256 * BWD / 16 - 60; frame1(); frame1(); const n = arrParse()[N].length; await drag(pt(A, 256), pt(N, 272)); await wait(300); frame1(); out.itemNotes = heard() === AU_KIND && arrParse()[N].length === n && !!at(A, 256); }
    setArrange(false); proj.arrMany = []; proj.selArr = null; ui.bopen = bop; arrX = arrX0; rowTop = top0; proj.arrY = 0; if (bwd0 === undefined) delete ui.abwd; else ui.abwd = bwd0;
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    out.ok = ["loaded", "loaded2", "moved", "undone", "copied", "cutPaste", "pasteBack", "notes", "itemMoved", "itemUndone", "itemPasted", "many", "manyPaste", "itemNotes"].every((k) => out[k] === true);
    window.fdSelfTest.audio604Result = out; console.log("AN AUDIO CLIP BETWEEN AUDIO TRACKS page check", JSON.stringify(out));
    return out;
  },
  // An audio clip in the session is named by its sound (docs/M0-AUDIT.md 608): its slot's tip, its name everywhere, the arrow keys' words and a dragged clip's label say the
  // sound's name; a name given wins, and cleared the sound's comes back; a clip of notes with no name still reads CLIP n; the lower part's tab bar names the chosen clip the same way. -> fdSelfTest.names608Result
  names608: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(40); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const snd = (n) => new Float32Array(22050).map((_, i) => Math.sin(i / n) * 0.4), file = (name, n) => { const w = wavFloat(snd(n)); return { name, arrayBuffer: async () => w.buffer.slice(0) }; };
    const A = 5, hasTip = (t, w) => { frame1(); return hits.some((q) => (q.tip || "").startsWith(w + " of " + (names[t] || "")) && /Click to choose it|, chosen/.test(q.tip)); };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const top0 = rowTop; setArrange(false); rowTop = 0;
    send("w_tracktype", A, 4); send("w_tracktype", A, 3); for (let c = 0; c < 8; c++) send("w_clipop", A, c, 0);
    await till(() => tr(A).type === 3 && !tr(A).used); await wait(300);
    select(A, 0); await wait(150); await loadFile(file("ONE608.wav", 9)); out.loaded = await till(() => sndOf(A, 0) > 0); await wait(300); frame1();
    const nm = soundName(CAT, (model.tracks[A].sounds || [])[sndOf(A, 0) - 1]), tn = trackName(A);
    out.nm = nm; out.sound = /ONE608/.test(nm) && clipName(A, 0) === nm && slotName(A, 0) === nm;
    out.tip = hasTip(A, nm);
    { const seen = [], was = text; text = (x, y, s, ...a) => { if (y >= TABY && y < TABY + TABH) seen.push(String(s)); return was(x, y, s, ...a); }; try { frame1(); } finally { text = was; } out.tabSeen = seen.join("|"); out.tab = seen.includes((names[A] || "") + "  " + nm); }      // (the lower part's tab bar names the chosen clip as its slot does)
    arrowSaid(A, 0); out.words = heard() === tn + ", " + nm + ". ENTER LAUNCHES IT.";
    clipCarry(A, 0); out.carry = !!carry && carry.label === nm; carry = null;
    send("w_clipname", A, 0, "MINE608"); out.own = await till(() => clipName(A, 0) === "MINE608") && hasTip(A, "MINE608");
    arrowSaid(A, 0); out.ownWords = heard() === tn + ", MINE608. ENTER LAUNCHES IT.";
    send("w_clipname", A, 0, ""); out.back = await till(() => clipName(A, 0) === nm) && hasTip(A, nm) && !(model.tracks[A].clips.find((q) => q.i === 0) || {}).name;
    const N = [0, 1, 2, 3, 4].find((i) => tr(i).type !== 3 && tr(i).type !== 4 && (tr(i).used & 1)) ?? -1; send("w_clipname", N, 0, ""); await till(() => !(cnames[N] && cnames[N][0]));
    out.notes = N >= 0 && clipName(N, 0) === "CLIP 1" && hasTip(N, "Clip 1"); out.notesSeen = N + " " + clipName(N, 0);
    arrowSaid(N, 0); out.notesWords = /^.*, SLOT 1(, PLAYING| ENTER LAUNCHES|\. ENTER LAUNCHES)/.test(heard());
    rowTop = top0;
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["loaded", "sound", "tip", "tab", "words", "carry", "own", "ownWords", "back", "notes", "notesWords"]; out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.names608Result = out; console.log("AN AUDIO CLIP NAMED BY ITS SOUND page check", JSON.stringify(out));
    return out;
  },
  // Notes that found no room for a clip of their track's own (617): the engine's count of such takes goes up, and it is said, once; another engine's count is taken
  // as it is. (The count is moved here by hand, on what the page was last sent: the row full enough for it is seqtest's.) -> fdSelfTest.lost617Result
  lost617: async () => {
    const out = {}, words = "NOT RECORDED: THIS TRACK HAS NO ROOM FOR ANOTHER CLIP OF ITS OWN.", heard = () => (flash && flash.text) || "", st = S.state, was = st[8], up = (n) => { st[8] = (was & ~(7 << 20)) | (((was >> 20) + n) & 7) << 20; };
    recLostWatch(); say("LOST617"); recLostWatch(); out.quiet = heard() === "LOST617";
    up(1); recLostWatch(); out.said = heard() === words;
    say("LOST617"); recLostWatch(); out.once = heard() === "LOST617";
    up(2); recLostWatch(); out.again = heard() === words;
    { const k15 = st[15], why = (w) => { st[15] = (k15 & 4095) | w << 12; }, keyIs = () => S.state[15] & 4095, n0 = keyIs(); out.key = true;      // why it was (691), over the key's notes: they stay as they are
      for (const [w, s] of [[1, "NOT RECORDED: THIS TRACK WENT TO ITS SESSION."], [2, "NOT RECORDED: THE LOOP NO LONGER REACHES THAT BAR."], [3, "NOT RECORDED: A TRACK HAS 64 ITEMS."], [0, words]]) {
        say("LOST617"); why(w); recLostWatch(); out["still" + w] = heard() === "LOST617"; up(w % 2 ? 3 : 4); recLostWatch(); out["why" + w] = heard() === s; out.key = out.key && keyIs() === n0;
      }
      st[15] = 4096; out.alone = keyIs() === 0; st[15] = k15; }
    say("LOST617"); recLostSeen.of = undefined; up(5); recLostWatch(); out.other = heard() === "LOST617";
    out.rest = gridI() === Math.min(4, (was >> 15) & 7) && zoomI() === ((was >> 18) & 3) && projCol() === ((was >> 8) & 15);
    st[8] = was; recLostSeen.of = undefined; recLostWatch();
    out.ok = ["quiet", "said", "once", "again", "other", "rest", "key", "alone", ...[0, 1, 2, 3].flatMap((w) => ["still" + w, "why" + w])].every((q) => out[q]);
    window.fdSelfTest.lost617Result = out; console.log("NOTES THAT FOUND NO ROOM page check", JSON.stringify(out));
    return out;
  },
  // A zip's sounds go into the project they came with and no other (docs/M0-AUDIT.md 634), by the picker itself: two zips asked for before the first has opened
  // and the second refused; a refused zip, then another file and another project; a project made while a zip waits. -> fdSelfTest.zip634Result
  zip634: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) await wait(30); return !!f(); };
    const snd = new Float32Array(4410).map((_, i) => Math.sin(i / 9) * 0.5), wav = new Uint8Array(wavFloat(snd)), holds = (n) => [...userSamples.values()].some((q) => q.name === n), none = () => !bundlesIn.size;
    const pick = (data, name) => { const d = new DataTransfer(); d.items.add(new File([data], name)); projPicker.files = d.files; projPicker.dispatchEvent(new Event("change")); };
    const port = node.port, post = port.postMessage, held = [], got = [], on = (e) => { if (e.data.loaded !== undefined) got.push(e.data.loaded); }; port.addEventListener("message", on);
    const hold = () => { held.length = 0; port.postMessage = (m, x) => (m.load ? held.push([m, x]) : post.call(port, m, x)); }, free = () => { port.postMessage = post; held.splice(0).forEach((q) => post.apply(port, q)); };
    const answered = async (n) => { await till(() => got.length >= n); await wait(500); };
    if (showMaster) { showMaster = false; strip = -1; }
    try {
      projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(500);
      const t = model.tracks.findIndex((q) => q.type === 2); select(t, 0); await wait(200);
      await loadFile({ name: "BASE634.wav", arrayBuffer: async () => wav.buffer.slice(0) }); await till(() => holds("BASE634")); await wait(200);
      const text = new TextDecoder().decode(await stProject()), ref = /"((?:page|proj)[^"]*BASE634[^"]*)"/.exec(text), named = (n) => text.split(ref ? ref[1] : "?").join("proj:" + n + ".wav"), bytes = (s) => new TextEncoder().encode(s);
      const zip = (n, s) => new Blob(zipParts([{ name: "p/project.json", data: bytes(s) }, { name: "p/sounds/" + n + ".wav", data: wav }])), good = zip("OWN634", named("OWN634")), bad = zip("WRONG634", named("WRONG634").replace('"feverdream":', '"nodream":'));
      hold(); pick(good, "own.zip"); await till(() => held.length === 1); pick(bad, "wrong.zip"); await till(() => held.length === 2); await wait(60); free(); await answered(2);
      out.answers = !!ref && JSON.stringify(got) === "[true,false]"; out.own = holds("OWN634"); out.wrong = !holds("WRONG634"); out.none = none();
      pick(bad, "wrong.zip"); await answered(3); out.refused = got[2] === false && none() && !holds("WRONG634");
      pick(bytes(named("PLAIN634")), "plain.json"); await answered(4); out.next = got[3] === true && !holds("WRONG634") && !holds("OWN634");
      pick(bad, "wrong.zip"); await answered(5); projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(700); out.demo = !holds("WRONG634");
      hold(); pick(good, "own.zip"); await till(() => held.length === 1); projectReplaced("w_demo", "THE DEMO PROJECT"); out.made = none(); await wait(1100);
      pick(good, "own.zip"); await till(() => held.length === 2); { const e = epochSeen; send("w_demo"); await till(() => epochSeen !== e); await wait(60); } out.elsewhere = none();
    } finally { port.postMessage = post; port.removeEventListener("message", on); }
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["answers", "own", "wrong", "none", "refused", "next", "demo", "made", "elsewhere"]; out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.zip634Result = out; console.log("A ZIP'S SOUNDS page check", JSON.stringify(out));
    return out;
  },
  // A part of the frame that breaks off leaves nothing of its own behind (docs/M0-AUDIT.md 635): a knob in a device's picture made to throw, faint and in the
  // device's ink; after that frame the ink, the clip, the origin, the width, the faintness and the help are the page's own, and a shape in no colour is drawn so.
  // -> fdSelfTest.fault635Result
  fault635: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, tab0 = ui.tab, knob0 = knobCell, t = model.tracks.findIndex((q) => q.type === 0);
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); select(t, 0); ui.tab = 0; bigKey = ""; await wait(300);
    let was = null; const n0 = drawFaults.length;
    try {
      knobCell = () => { was = { ink: FG, x: OX, w: W, help: helpDev, box: !!paintBox, clip: !!clip }; g.globalAlpha = 0.3; throw new Error("FAULT635"); };
      draw(performance.now());
      out.broke = drawFault === "FAULT635" && !!was; out.inside = !!was && was.ink !== INK && was.x > 0 && was.w < FW && !!was.help && was.box && was.clip;      // (there was something to put back)
      out.ink = FG === INK; out.clip = clip === null; out.origin = OX === 0 && W === FW; out.help = helpDev === "" && paintBox === null; out.alpha = g.globalAlpha === 1;
      rect(0, 0, 4, 4); const d = g.getImageData(1, 1, 1, 1).data; out.shape = "#" + [...d.slice(0, 3)].map((q) => q.toString(16).padStart(2, "0")).join("") === INK.toLowerCase();
    } finally { knobCell = knob0; }
    draw(performance.now()); out.again = drawFault === "" && FG === INK && OX === 0; drawFaults.length = n0; ui.tab = tab0;
    const want = ["broke", "inside", "ink", "clip", "origin", "help", "alpha", "shape", "again"]; out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join(); out.was = was;
    window.fdSelfTest.fault635Result = out; console.log("A PART THAT BREAKS OFF page check", JSON.stringify(out));
    return out;
  },
  // Two fingers pinched (docs/M0-AUDIT.md 700): over the timeline (its rows, ruler and loop strip) the song's time zooms and over a clip's notes and their ruler
  // the notes' time does, what was under the fingers staying under them as they move; over the track lists, and anywhere else, the whole screen. Settled where it
  // begins, until both fingers are up; with the screen zoomed too; two fingers moved without a pinch still scroll; no step of undo. -> fdSelfTest.pinch700Result
  pinch700: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "", ptr0 = lastPtr, bop = ui.bopen, y0 = proj.arrY, x0 = arrX;
    // the fingers are put at places in the window, so a screen zoomed meanwhile does not move them
    const F = (id, type, q) => cv.dispatchEvent(new PointerEvent(type, { clientX: q[0], clientY: q[1], button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: id, pointerType: "touch", isPrimary: id === 71, bubbles: true }));
    const win = (x, y) => { const r = cv.getBoundingClientRect(); return [r.left + x * r.width / FW, r.top + y * r.height / H]; };
    const down = (a, b) => { F(71, "pointerdown", a); F(72, "pointerdown", b); }, up = async () => { F(71, "pointerup", [0, 0]); F(72, "pointerup", [0, 0]); await wait(300); frame1(); };
    const move = (a, b, c, d, n = 10) => { for (let i = 1; i <= n; i++) { const at = (p, q) => [p[0] + (q[0] - p[0]) * i / n, p[1] + (q[1] - p[1]) * i / n]; F(71, "pointermove", at(a, c)); F(72, "pointermove", at(b, d)); frame1(); } };
    // a pinch about m, from g to h points between the fingers, its middle carried by (dx, dy): a long way, once they are apart
    const pinch = async (m, g, h, dx = 0, dy = 0, mid = null) => { const a = [m[0] - g / 2, m[1]], b = [m[0] + g / 2, m[1]]; down(a, b); if (Math.abs(dx) > 70) move(a, b, [m[0] - h / 2, m[1]], [m[0] + h / 2, m[1]]); move(Math.abs(dx) > 70 ? [m[0] - h / 2, m[1]] : a, Math.abs(dx) > 70 ? [m[0] + h / 2, m[1]] : b, [m[0] + dx - h / 2, m[1] + dy], [m[0] + dx + h / 2, m[1] + dy]); if (mid) mid(); await up(); };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    setZoom(1, 0, 0); ui.bopen = false; ui.abwd = 40; setArrange(true); send("w_arrgrid", 0, 1); await wait(500); frame1(); frame1();
    const k = () => cv.getBoundingClientRect().width / FW, gx = () => TOPX + TLW, atA = (wx) => (dotsAt({ x: wx, y: 0 })[0] - gx() + arrX) / BWD, from = () => { ui.abwd = 40; arrX = 400; frame1(); }, px = gx() + 260;
    // the rows, the ruler, the loop strip: the bar under the fingers stays, carried along too
    for (const [n, y] of [["rows", SY + LSH + HEAD + 20], ["ruler", SY + LSH + 5], ["strip", SY + 4]]) {
      from(); const m = win(px, y), t0 = atA(m[0]); let held = 0;
      await pinch(m, 100, 220, 60, 0, () => { held = atA(m[0] + 60); });
      out[n] = BWD > 70 && ui.abwd === BWD && Math.abs(held - t0) < 2 / BWD && Math.abs(atA(m[0] + 60) - t0) < 2 / BWD && zoom.z === 1;
      out[n + "Said"] = heard() === "A BAR IS " + BWD + " DOTS WIDE." && zoomI() === arrZStep();
    }
    { from(); ui.abwd = 80; frame1(); const m = win(px, SY + LSH + HEAD + 20), t0 = atA(m[0]); await pinch(m, 240, 130); out.rowsOut = BWD < 50 && BWD > 40 && Math.abs(atA(m[0]) - t0) < 2 / BWD; }
    { from(); const m = win(px, SY + LSH + HEAD + 20); await pinch(m, 60, 3000); out.most = BWD === arrZMax(); from(); await pinch(m, 300, 6); out.least = BWD === 12; }
    // two fingers moved without a pinch: the view is carried, nothing zooms
    { from(); const m = win(px, SY + LSH + HEAD + 20); await pinch(m, 100, 100, -80, 0); out.scrolls = BWD === 40 && Math.abs(arrX - 400 - 80 / k()) < 3 && zoom.z === 1; }
    // settled where it begins: carried out over the track list it is the time still; begun over the track list, the screen
    { from(); const m = win(gx() + 90, SY + LSH + HEAD + 20), out0 = win(gx() - 60, 0)[0] - m[0]; await pinch(m, 100, 200, out0, 0); out.settledTime = BWD > 60 && zoom.z === 1; }
    { from(); const m = win(gx() - 70, SY + LSH + HEAD + 20), t = win(px, 0)[0] - m[0]; await pinch(m, 90, 190, t, 0); out.settledScreen = zoom.z > 1.5 && BWD === 40; }
    // the screen zoomed: over the timeline the time zooms still, and moved without a pinch the screen moves round, as large as it was
    { const z = zoom.z; setZoom(z, -200, 0); from(); const r = cv.getBoundingClientRect(), m = [Math.max(r.left + 400, win(px, 0)[0]), win(0, SY + LSH + HEAD + 20)[1]], t0 = atA(m[0]); await pinch(m, 100, 200); out.zoomedTime = BWD > 60 && zoom.z === z && Math.abs(atA(m[0]) - t0) < 2 / BWD;
      const tx = zoom.tx, b = BWD; await pinch(m, 100, 100, -50, 0); out.zoomedMoves = zoom.z === z && BWD === b && Math.abs(zoom.tx - tx + 50) < 2;
      for (let i = 0; i < 2; i++) { down([m[0] - 50, m[1]], [m[0] + 50, m[1]]); F(71, "pointerup", m); F(72, "pointerup", m); } await wait(100); listLetGo(); out.tapsBack = zoom.z === 1; }
    // one finger lifted and put back goes on with no jump; a finger left alone does nothing
    { from(); const m = win(px, SY + LSH + HEAD + 20), a = [m[0] - 50, m[1]], b = [m[0] + 50, m[1]], c = [m[0] + 100, m[1]]; down(a, b); move(a, b, a, c); const bw = BWD; F(72, "pointerup", c); F(71, "pointermove", [a[0] - 90, a[1]]); frame1(); out.oneWaits = BWD === bw && bw > 40;
      F(72, "pointerdown", [m[0] + 300, m[1]]); F(71, "pointermove", [a[0] - 91, a[1]]); F(72, "pointermove", [m[0] + 301, m[1]]); frame1(); out.noJump = Math.abs(BWD - bw) < 3; await up(); }
    // the pointer is a finger's: the ruler says so in the Info box
    { from(); mouse = { x: px, y: SY + LSH + 5 }; frame1(); lastPtr = "touch"; frame1(); const r = hits.find((q) => q.y === SY + LSH && q.x === gx() && q.click && q.drag); out.told = !!r && r.tip.endsWith("sideways to move along. Pinch two fingers anywhere over the timeline to zoom too"); }
    // the clip editor's notes and their ruler; its keys at the left: the screen
    setArrange(false); ui.cw = null;
    const t = 1, k2 = [...Array(8).keys()].find((q) => q > 0 && !((tr(t).used | madeOf(t)) >> q & 1));
    newClip(t, k2); await wait(400); select(t, k2); ui.tab = 1; await wait(500); clipEnd(t, k2, 128); await wait(500); ui.cw = 16; frame1(); frame1();
    const area = () => hits.find((q) => q.pinch), A = area(), atN = (wx) => (dotsAt({ x: wx, y: 0 })[0] - loopGeo.ox - loopGeo.gx) / loopGeo.cw + loopGeo.sx; out.area = !!A;
    if (A) for (const [n, y] of [["notes", A.y + 40], ["noteRuler", A.y + 4]]) {
      ui.cw = 16; rollX = 20; frame1(); const m = win(A.x + A.w * 0.5, y), s0 = atN(m[0]); await pinch(m, 100, 200, 40, 0);
      out[n] = loopGeo.cw > 24 && Math.abs(atN(m[0] + 40) - s0) <= 1 && zoom.z === 1; out[n + "Said"] = heard() === "A STEP IS " + loopGeo.cw + " DOTS WIDE.";
    }
    if (A) { ui.cw = 16; rollX = 20; frame1(); const m = win(A.x - 12, A.y + 40), c = loopGeo.cw; await pinch(m, 60, 150); out.keys = zoom.z > 1.5 && loopGeo.cw === c; setZoom(1, 0, 0); }
    { const m = win(FW / 2, 10); await pinch(m, 80, 200); out.elsewhere = zoom.z > 2; setZoom(1, 0, 0); }
    // no step of undo: a clip's end was changed last, and one undo takes that back
    send("w_undo"); await wait(500); frame1(); out.noUndo = Math.max(1, clipOf(model, t, k2).pages | 0) < 8; out.pagesAfter = clipOf(model, t, k2).pages;
    send("w_clipop", t, k2, 0); await wait(300);
    ui.cw = null; ui.bopen = bop; lastPtr = ptr0; fingers.clear(); two = null; proj.arrY = y0; arrX = x0; delete ui.abwd; frame1();
    const want = ["rows", "rowsSaid", "ruler", "rulerSaid", "strip", "stripSaid", "rowsOut", "most", "least", "scrolls", "settledTime", "settledScreen", "zoomedTime", "zoomedMoves", "tapsBack", "oneWaits", "noJump", "told", "area", "notes", "notesSaid", "noteRuler", "noteRulerSaid", "keys", "elsewhere", "noUndo"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.pinch700Result = out; console.log("THE PINCH page check", JSON.stringify(out));
    return out;
  },
  // The lower part's edge (docs/M0-AUDIT.md 714), by a pointer that is a mouse's, as an iPad's trackpad is: its handle seen at rest, lit under the pointer, held while
  // it is dragged up and down, let go; the strip along the edge too; the tabs beside it still tabs; the mixer's edge and the browser's lit by their own drags alone. -> fdSelfTest.edge714Result
  edge714: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), hx = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), is = (x, y, c) => { const d = window.fdSelfTest.dot(x, y), e = hx(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const F = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", isPrimary: true, bubbles: true })); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    ui.bopen = false; ui.tab = 0; ui.mixH = null; ui.botH = 212; setArrange(true); mouse = { x: -1, y: -1 }; frame1(); await wait(200); frame1();
    const handle = () => hits.filter((q) => q.id === "lowerEdge").sort((a, b) => b.h - a.h)[0], col = tcol(sel.t), far = () => BWID + W0() - 3, W0 = () => FW - BWID;
    const q0 = handle(), mid = q0 && q0.x + (q0.w >> 1), t0 = TABY; out.big = !!q0 && q0.w >= 24 && q0.h >= 14; if (!q0) { out.ok = false; out.not = "big"; return out; }
    out.rest = is(mid, TABY + 6, DIM) && !is(far(), TABY - 1, col);
    F("pointermove", mid, TABY + 6); out.lit = is(mid, TABY + 6, INK) && is(far(), TABY - 1, col) && is(far(), TABY + 1, col);
    F("pointermove", far(), TABY - 4); out.strip = is(far() - 40, TABY - 1, col);
    F("pointermove", mid, TABY + 6); F("pointerdown", mid, TABY + 6); F("pointermove", mid, t0 - 14); F("pointermove", mid, t0 - 34);
    out.up = Math.abs(t0 - 40 - TABY) <= 1; out.heldUp = is(far(), TABY - 1, col) && is(mid, TABY + 6, PAPER) && is(mid, TABY + 5, col);
    F("pointermove", mid, t0 + 46); out.down = Math.abs(t0 + 40 - TABY) <= 1; out.heldDown = is(far(), TABY - 1, col);
    F("pointerup", mid, t0 + 46); F("pointermove", mid, TABY + 60); out.off = is(mid, TABY + 6, DIM) && !is(far(), TABY - 1, col);
    { const q = handle(); q.dbl(); frame1(); out.usual = TABY === t0; }
    const tabs = hits.filter((q) => q.y === TABY + 1 && /^(The chosen track's devices are|Show the chosen clip|Show where each)/.test(q.tip || "")); out.tabs = tabs.length === 3 && tabs.every((q) => under({ x: q.x + (q.w >> 1), y: q.y + 5 }, (r) => r.click || r.drag) === q);
    // a loop's end, or anything else with the same pointer, dragged: no edge of the page is lit by it
    drag = { r: { cursor: "ew-resize" }, p: { x: 0, y: 0 }, v0: 0 }; ui.bopen = true; frame1(); out.others = !edgeOn(false, "sideEdge") && !edgeOn(true, "lowerEdge"); drag = null; ui.bopen = false;
    setArrange(false); frame1(); const m = hits.find((q) => q.id === "mixEdge"); if (m) F("pointermove", m.x + 60, m.y + 3); out.mixer = !!m && is(far(), MIXY - 1, col);
    mouse = { x: -1, y: -1 }; frame1();
    const want = ["big", "rest", "lit", "strip", "up", "heldUp", "down", "heldDown", "off", "usual", "tabs", "others", "mixer"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.edge714Result = out; console.log("THE LOWER PART'S EDGE page check", JSON.stringify(out));
    return out;
  },
  // The arranger's lists (docs/M0-AUDIT.md 730, 731): THE LOOP and THE RULER, their rows and the loop off; what a row would do, drawn while a mouse is on it and not for a finger; bars added over the
  // loop, cut, and added at the playhead, by the rows themselves; the loop, on and off, and the playhead after; one undo each. -> fdSelfTest.lists730Result
  lists730: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, n = 40) => { for (let i = 0; i < n && !f(); i++) await wait(100); return !!f(); }, heard = () => (flash && flash.text) || "", ptr0 = lastPtr;
    const names1 = () => menu ? menu.items.map((i) => i.label || (i.sep ? "-" : i.seg.join("/"))).join("|") : "", items = (t) => arrParse()[t].sort((a, b) => a.at - b.at).map((i) => i.at + "+" + i.len).join(), loop = () => [S.state[10] | 0, S.state[11] | 0].join(), F1 = () => { draw(performance.now()); draw(performance.now()); };
    const X = (q) => TOPX + TLW + Math.round(q * BWD / 16) - Math.round(arrX), hx = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), is = (x, y, c) => { const d = window.fdSelfTest.dot(x, y), e = hx(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const ev = (type, x, y, b = 0) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: b, buttons: type === "pointerup" ? 0 : b === 2 ? 2 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const list = (q, y) => { listLetGo(); mouse = { x: X(q), y }; F1(); const h = hits.filter((r) => r.menu && mouse.x >= r.x && mouse.x < r.x + r.w && y >= r.y && y < r.y + r.h).pop(); if (h) h.menu(); F1(); };
    const strip = (q) => list(q, SY + 4), ruler = (q) => list(q, SY + LSH + 5), row = (w) => menu && menu.items.find((i) => i.label === w), at = (w) => { const i = row(w), h = i && hits.filter((r) => r.click && r.tip === (i.tip || i.label)).pop(); return h ? { x: h.x + (h.w >> 1), y: h.y + (h.h >> 1) } : null; };
    const over = (w) => { const p = at(w); if (!p) return false; mouse = p; F1(); return menu && menu.over === row(w); }, press = async (w) => { const p = at(w); if (!p) return; mouse = p; F1(); const h = hits.filter((r) => r.click && r.tip === (row(w).tip || w)).pop(); h.click(); F1(); await wait(350); F1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 24; proj.arrY = 0; setArrange(true); lastPtr = "mouse"; send("w_timeshow", 0); send("w_arrgrid", 0, 1);
    for (let t = 0; t < ANR; t++) for (const i of arrParse()[t].slice()) send("w_arredit", t, i.at, 5, 0);
    await till(() => arrParse().every((q) => !q.length));
    newClip(sxT(1), 0); await wait(300); setArrange(true); for (const [t, a, n] of [[0, 0, 64], [0, 64, 128], [1, 64, 64], [1, 128, 64], [9, 0, 128]]) send("w_arrlay", t, a, n, 0);
    send("w_arrloop16", 64, 64); send("w_arrseek16", 160); await wait(500); arrX = 0; F1();
    const r0 = [items(0), items(1), items(9)].join(";"), LOOPS = "MOVE LOOP TO PLAYHEAD|LOOP STARTS AT THE PLAYHEAD|LOOP ENDS AT THE PLAYHEAD";
    strip(80); out.strip = menu && menu.title === "THE LOOP" && names1() === "ADD 4 BARS HERE|CUT THESE 4 BARS|-|RENDER TO AN AUDIO TRACK|RENDER TO A WAV FILE|-|" + LOOPS; out.stripRows = names1();
    // the pictures, by a mouse; each goes with the pointer
    const yy = ARY[7] + 5, low = ARY[10] + 5;
    out.showAdd = over("ADD 4 BARS HERE") && is(X(64) - 1, yy, INK) && is(X(64), low, INK); out.showGoes = over("CUT THESE 4 BARS") && !is(X(64) - 1, yy, INK) && is(X(64), yy, REC) && is(X(128) - 1, low, REC) && window.fdSelfTest.dot(X(96), yy)[0] > 70;
    out.showFrame = over("RENDER TO A WAV FILE") && is(X(64), yy, INK) && is(X(128) - 1, yy, INK) && window.fdSelfTest.dot(X(96), yy)[0] < 50; mouse = { x: X(200), y: low }; F1(); out.showNone = !is(X(64), yy, INK) && !!menu;
    lastPtr = "touch"; strip(80); out.finger = over("CUT THESE 4 BARS") && !is(X(64), yy, REC); lastPtr = "mouse";
    // added over the loop, then cut
    strip(80); await press("ADD 4 BARS HERE"); await till(() => items(0) === "0+64,128+128"); out.add = items(0) === "0+64,128+128" && items(1) === "128+64,192+64" && items(9) === "0+64,128+64" && loop() === "64,64"; out.addSaid = heard() === "4 BARS ARE ADDED AT BAR 5, ON EVERY TRACK. UNDO TAKES THEM OUT."; out.said1 = heard();
    strip(80); await press("CUT THESE 4 BARS"); await till(() => items(0) !== "0+64,128+128"); out.cut = [items(0), items(1), items(9)].join(";") === "0+64,64+128;64+64,128+64;0+128" && !(S.state[11] > 0); out.cutSaid = heard() === "BARS 5 TO 8 ARE CUT FROM EVERY TRACK. UNDO BRINGS THEM BACK."; out.said2 = heard();
    gest.begin(); send("w_undo", 0); await till(() => items(0) === "0+64,128+128"); out.undoCut = items(1) === "128+64,192+64" && items(9) === "0+64,128+64" && await till(() => loop() === "64,64"); gest.begin(); send("w_undo", 0); out.undoAdd = await till(() => [items(0), items(1), items(9)].join(";") === r0);
    // the loop off: its rows dim, and a press says why; the list stays
    send("w_arrloop16", 64, 0); await till(() => !(S.state[11] > 0)); F1(); strip(80); out.off = ["ADD 4 BARS HERE", "CUT THESE 4 BARS", "RENDER TO AN AUDIO TRACK", "RENDER TO A WAV FILE"].every((w) => row(w) && row(w).off && /^Set the loop over the bars first/.test(row(w).tip));
    { mouse = { x: at("CUT THESE 4 BARS") ? at("CUT THESE 4 BARS").x : 0, y: 0 }; const h = hits.filter((r) => r.click && /^Set the loop/.test(r.tip || "")); const n0 = sentId; if (h[1]) h[1].click(); out.offSays = !!menu && sentId === n0 && /^SET THE LOOP OVER THE BARS FIRST/.test(heard()); }
    // the ruler: bars at the playhead, the loop off in the way of it; then on, before, across, after
    ruler(200); out.ruler = menu && menu.title === "THE RULER" && names1() === "BARS/MIN:SEC|-|ADD BARS AT THE PLAYHEAD|PASTE AND SHIFT TRACK|PASTE AND SHIFT ALL|-|" + LOOPS; out.rulerRows = names1();
    out.showHead = over("ADD BARS AT THE PLAYHEAD") && is(X(160) - 1, yy, INK); await press("ADD BARS AT THE PLAYHEAD"); out.many = menu && menu.title === "ADD AT BAR 11" && names1() === "1 BAR|2 BARS|4 BARS|8 BARS|16 BARS"; out.showMany = over("2 BARS") && is(X(160) - 1, yy, INK);
    const L0 = lastLoop.join(); await press("2 BARS"); await till(() => items(1) === "64+64,128+32,192+32"); out.head = items(0) === "0+64,64+96,192+32" && items(1) === "64+64,128+32,192+32" && lastLoop.join() === L0 && Math.round((S.state[9] + S.state[12]) * 16) === 160; out.headSaid = heard() === "2 BARS ARE ADDED AT BAR 11, ON EVERY TRACK. UNDO TAKES THEM OUT."; out.heads = [items(0), items(1), heard()].join(" ");
    gest.begin(); send("w_undo", 0); out.undoHead = await till(() => [items(0), items(1), items(9)].join(";") === r0);
    for (const [n, on, lp, want] of [["across", 1, [96, 128], "96,160"], ["later", 1, [192, 64], "224,64"], ["before", 1, [0, 64], "0,64"], ["offAcross", 0, [96, 128], "96,160"], ["offLater", 0, [176, 64], "208,64"]]) {
      send("w_arrloop16", ...lp); await till(() => loop() === lp.join()); if (!on) { loopTurn(...lp); await till(() => !(S.state[11] > 0)); } F1(); ruler(200); await press("ADD BARS AT THE PLAYHEAD"); await press("2 BARS"); await wait(300);
      out[n] = on ? loop() === want : lastLoop.join() === want && !(S.state[11] > 0); if (!out[n]) out[n + "Was"] = loop() + "/" + lastLoop.join(); gest.begin(); send("w_undo", 0); await wait(300); }
    // a loop that is not whole bars, and one bar
    send("w_arrloop16", 64, 24); await wait(300); strip(66); out.odd = names1().startsWith("ADD THE LOOP'S LENGTH HERE|CUT WHAT IS IN THE LOOP|"); send("w_arrloop16", 64, 16); await wait(300); strip(66); out.oneBar = names1().startsWith("ADD 1 BAR HERE|CUT THIS BAR|");
    // a list left open while the loop moves does not cut elsewhere
    { const cut = row("CUT THIS BAR"); send("w_arrloop16", 0, 32); await wait(300); listLetGo(); const n0 = sentId; cut.pick(); out.stale = sentId === n0 && /^THE LOOP HAS MOVED/.test(heard()); }
    list(200, ARY[3] + 5); out.place = names1() === "NEW CLIP HERE|PASTE HERE|PASTE AND SHIFT TRACK|PASTE AND SHIFT ALL|-|" + LOOPS && ["PASTE HERE", "PASTE AND SHIFT TRACK", "PASTE AND SHIFT ALL"].every((w) => row(w).off === !proj.arrCopy);
    listLetGo(); send("w_arrloop16", 0, 0); send("w_arrseek", 0); lastPtr = ptr0; mouse = { x: -1, y: -1 }; await wait(200);
    const want = ["strip", "showAdd", "showGoes", "showFrame", "showNone", "finger", "add", "addSaid", "cut", "cutSaid", "undoCut", "undoAdd", "off", "offSays", "ruler", "showHead", "many", "showMany", "head", "headSaid", "undoHead", "across", "later", "before", "offAcross", "offLater", "odd", "oneBar", "stale", "place"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.lists730Result = out; console.log("THE ARRANGER'S LISTS page check", JSON.stringify(out));
    return out;
  },
  // The song's places in minutes and seconds (docs/M0-AUDIT.md 733): the switch in the ruler's list, there and back in this page's copy; the ruler's numbers and lines at four zooms; the position; the
  // words of a place, a clip and the loop; a tempo changed; the rows' lines where they were. -> fdSelfTest.time733Result
  time733: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, n = 40) => { for (let i = 0; i < n && !f(); i++) await wait(100); return !!f(); }, F1 = () => { draw(performance.now()); draw(performance.now()); }, bpm = S.state[1], heard = () => (flash && flash.text) || "";
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 24; setArrange(true); send("w_timeshow", 0); send("w_bpm", 120); send("w_arrlay", 0, 64, 64, 0); send("w_arrloop16", 64, 64); send("w_arrseek16", 100); await wait(500); arrX = 0;
    const INKN = [1, 3, 5].map((i) => parseInt(INK.slice(i, i + 2), 16)), lit = (x, y) => { const d = window.fdSelfTest.dot(x, y); return Math.abs(d[0] - INKN[0]) + Math.abs(d[1] - INKN[1]) + Math.abs(d[2] - INKN[2]) < 12; };
    const lines = () => { F1(); const l = [], x0 = TOPX + TLW; for (let x = x0; x < FW - 140; x++) if (lit(x, SY + LSH + HEAD - 3) && lit(x, SY + LSH + 1) && lit(x, SY + LSH + 6)) l.push(x - x0); return l; };
    out.words0 = posWords(100) === "bar 7, sixteenth 5";
    const it = arrParse()[0].find((i) => i.at === 64); mouse = { x: TOPX + TLW + 300, y: SY + LSH + 5 }; F1(); const h = hits.filter((q) => q.menu && q.y === SY + LSH && mouse.x >= q.x && mouse.x < q.x + q.w).pop(); h.menu(); F1();
    const seg = menu.items[0]; out.sw = seg.seg.join() === "BARS,MIN:SEC" && seg.cur === 0; seg.pick(1); out.stays = !!menu && seg.cur === 1; out.on = await till(() => model.tsec === 1); listLetGo(); out.said = heard() === "THE SONG'S PLACES READ IN MINUTES AND SECONDS.";
    out.words = posWords(100) === "0:12.5" && itemWords(0, it) === rowClip(0, it.clip) + " FROM 0:08.0 TO 0:16.0" && arrLoopWords(64, 64) === "THE LOOP IS ON, FROM 0:08.0 TO 0:16.0." && tlLen(64) === "8.0 seconds" && clockOf(3599.96) === "59:59.9";
    // 120 beats a minute: a bar is two seconds. The numbered lines stand every 5 seconds at 24 dots a bar, every 1 at 100, every 5 at 12
    mouse = { x: -1, y: -1 }; for (const [bw, sec] of [[24, 5], [12, 5], [100, 1], [400, 1]]) { ui.abwd = bw; const l = lines().filter((x) => x > 0), px = bw / 2 * sec; out["z" + bw] = l.length > 1 && l.slice(0, 3).every((x, i) => Math.abs(x - px * (i + 1)) <= 1); if (!out["z" + bw]) out["w" + bw] = l.slice(0, 6).join(); }
    ui.abwd = 24; send("w_bpm", 60); await till(() => S.state[1] === 60); out.tempo = posWords(100) === "0:25.0" && lines().filter((x) => x > 0).slice(0, 2).every((x, i) => Math.abs(x - 30 * (i + 1)) <= 1); out.tempoAt = lines().slice(0, 4).join();
    send("w_bpm", 120); await wait(200); send("w_timeshow", 0); out.off = await till(() => !model.tsec); out.back = posWords(100) === "bar 7, sixteenth 5";
    send("w_bpm", bpm); send("w_arrloop16", 0, 0); send("w_arrseek", 0); await wait(200);
    const want = ["words0", "sw", "stays", "on", "said", "words", "z24", "z12", "z100", "z400", "tempo", "off", "back"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.time733Result = out; console.log("MINUTES AND SECONDS page check", JSON.stringify(out));
    return out;
  },
  // Out until the whole song shows (docs/M0-AUDIT.md 743): - past 12 dots a bar, a drag on the ruler and the wheel all end where the last clip is in view, from the song's start; + from there to 12; the ruler's numbers and the lines
  // down the rows further apart; a clip under 10 dots wide all middle, moved by a drag; refitted when the browser opens; a song made shorter leaves the zoom alone; a very long one stops at 1 dot a bar; a short one at 12, as before. -> fdSelfTest.whole743Result
  whole743: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, F1 = () => { draw(performance.now()); draw(performance.now()); }, till = async (f, n = 40) => { for (let i = 0; i < n && !f(); i++) { await wait(100); F1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const drag = async (x, y, dx, dy) => { ev("pointermove", x, y); ev("pointerdown", x, y); for (let i = 1; i <= 8; i++) { ev("pointermove", x + Math.round(dx * i / 8), y + Math.round(dy * i / 8)); F1(); } ev("pointerup", x + dx, y + dy); await wait(300); F1(); };
    const wheel = (x, y, dy) => { const r = cv.getBoundingClientRect(); ev("pointermove", x, y); cv.dispatchEvent(new WheelEvent("wheel", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, deltaY: dy, bubbles: true, cancelable: true })); F1(); };
    const btn = async (w) => { mouse = { x: -1, y: -1 }; F1(); const b = hits.find((q) => (q.tip || "").startsWith(w)), tip = b ? b.tip : ""; if (b) { ev("pointermove", b.x + 3, b.y + 3); ev("pointerdown", b.x + 3, b.y + 3); ev("pointerup", b.x + 3, b.y + 3); await wait(300); F1(); } return tip; };
    const hex = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), is = (x, y, c) => { const d = window.fdSelfTest.dot(x, y), e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const clear = async () => { for (let t = 0; t < ANR; t++) for (const i of arrParse()[t].slice()) send("w_arredit", t, i.at, 5, 0); await till(() => !arrParse().flat().length); }, t = 1, X = (b) => TOPX + TLW + Math.round(b * BWD) - Math.round(arrX), ry = SY + LSH + 5, fit = (n) => Math.max(1, Math.min(12, Math.floor((arrGW - 4) / n)));
    const bop = ui.bopen; if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); } selMode = false;
    ui.bopen = false; delete ui.abwd; setArrange(true); send("w_timeshow", 0); send("w_arrgrid", 0, 0); send("w_arrloop16", 0, 0); await wait(400); F1(); await clear(); proj.arrY = 0; proj.arrMany = []; proj.selArr = null; const gx = TOPX + TLW;
    for (let q = 0; q < ANR; q++) if (arrLanes(q).length) send("w_arrview", q, 0, 0); await wait(200); F1();
    // a short song: 12, as before
    ui.abwd = 24; F1(); await drag(gx + 200, ry, 0, 300); out.short = BWD === 12 && heard() === "A BAR IS 12 DOTS WIDE." && /^Zoom out: a bar 12 dots wide \(now 12\)$/.test((hits.find((q) => (q.tip || "").startsWith("Zoom out")) || {}).tip || "");
    // 118 bars
    send("w_arrlay", t, 0, 128, 0); send("w_arrlay", t, 117 * 16, 16, 0); await till(() => arrParse()[t].length === 2); const n = arrSong, z = fit(n); out.bars = n >= 118 && n < 140 && z < 12;
    ui.abwd = 12; F1(); arrX = 200; out.tip = await btn("Zoom out") === "Zoom out: the whole song in view, a bar " + z + " dots wide (now 12)"; out.minus = BWD === z && arrX === 0 && X(n) <= W && zoomI() === 0 && heard() === "THE WHOLE SONG IS IN VIEW: A BAR IS " + z + " DOTS WIDE.";
    const h0 = flash; out.end = await btn("All the way out") === "All the way out: the whole song is in view, a bar " + z + " dots wide" && BWD === z && flash === h0;
    out.plus = await btn("Zoom in") === "Zoom in: a bar 12 dots wide (now " + z + ")" && BWD === 12 && heard() === "A BAR IS 12 DOTS WIDE.";
    ui.abwd = 24; F1(); arrX = 300; await drag(gx + 200, ry, 0, 300); out.drag = BWD === z && arrX === 0 && /^THE WHOLE SONG IS IN VIEW/.test(heard());
    ui.abwd = 24; F1(); arrX = 300; for (let i = 0; i < 12; i++) wheel(gx + 200, ry, 100); await wait(450); out.wheel = BWD === z && arrX === 0 && /^THE WHOLE SONG IS IN VIEW/.test(heard());
    // the lines: 24 dots apart or more, on every 4th, 8th, 16th or 32nd bar
    { const row = 5, y = ARY[row] + 3; mouse = { x: -1, y: -1 }; for (const [bw, num] of [[12, 4], [6, 4], [5, 8], [3, 8], [2, 16], [1, 32]]) { ui.abwd = bw; arrX = 0; F1(); out["line" + bw] = is(gx + num * bw, y, GREY) && is(gx + 2 * num * bw, y, GREY) && is(gx + num * bw * 3 / 2, y, PAPER) && is(gx + num * bw, SY + LSH + 1, INK); } }
    // a clip under 10 dots wide is all middle: chosen by a click, moved by a drag; a wide one has its edges
    ui.abwd = z; F1(); const at = () => arrParse()[t].map((i) => i.at).sort((a, b) => a - b).join(), y1 = ARY[t] + 5; out.middle = hits.filter((q) => /^The (start|end) of /.test(q.tip || "") && q.y === ARY[t]).length === 2; ui.abwd = 12; F1(); out.edges = hits.filter((q) => /^The (start|end) of /.test(q.tip || "") && q.y === ARY[t]).length >= 2; ui.abwd = z; F1();
    await drag(X(117) + 1, y1, -10 * z, 0); out.moved = await till(() => at() === "0," + 107 * 16); send("w_undo", 0); await till(() => at() === "0," + 117 * 16);
    // the room changes: refitted. The song made shorter: left alone
    ui.bopen = true; F1(); out.browser = BWD === fit(n) && X(n) <= W && arrWhole(); ui.bopen = false; F1(); out.browserShut = BWD === z;
    send("w_arredit", t, 117 * 16, 5, 0); await till(() => arrParse()[t].length === 1); out.shorter = arrSong < n && BWD === z;
    // far too long for the view: one dot a bar, and it does not say that all of it shows
    send("w_arrlay", t, 990 * 16, 16, 0); out.long = !(await till(() => arrParse()[t].length === 2)) || (ui.abwd = 12, F1(), arrX = 0, await btn("Zoom out") === "Zoom out: a bar 1 dot wide (now 12)" && BWD === 1 && heard() === "A BAR IS 1 DOT WIDE." && !arrWhole()); out.longBars = arrSong;
    await clear(); ui.abwd = 24; ui.bopen = bop; arrX = 0; F1();
    const want = ["short", "bars", "tip", "minus", "end", "plus", "drag", "wheel", "line12", "line6", "line5", "line3", "line2", "line1", "middle", "edges", "moved", "browser", "browserShut", "shorter", "long"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join(); out.z = z; out.n = n;
    window.fdSelfTest.whole743Result = out; console.log("THE WHOLE SONG IN VIEW page check", JSON.stringify(out));
    return out;
  },
  // Bars a finger can take, and the tracks as numbers only (docs/M0-AUDIT.md 790, 791): the session's rows by their bar, by a press beside its grip, and by a finger drawn over an empty slot and a scene, which launches nothing; a clip in
  // its slot is still carried; the notes' bars both ways; the returns give way where the scenes would not fit; the heads as numbers by the arrow and back, LOOP beside SELECT, a track chosen and muted by its number. -> fdSelfTest.fingers790Result
  fingers790: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, F1 = () => { draw(performance.now()); draw(performance.now()); }, till = async (f, n = 40) => { for (let i = 0; i < n && !f(); i++) { await wait(100); F1(); } return !!f(); }, heard = () => (flash ? flash.text : "");
    const was = { big: bigBars, rows: ui.rows, bopen: ui.bopen, tab: ui.tab, mixH: ui.mixH, botH: ui.botH, cw: ui.cw, nums: ui.arrNums, bw: ui.bw, strips: ui.strips, ptr: lastPtr, arrange, sel: { ...sel }, x: arrX };
    const ev = (type, x, y, kind = "touch") => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 790, pointerType: kind, bubbles: true, cancelable: true })); };
    const drag = async (x, y, dx, dy, kind) => { ev("pointerdown", x, y, kind); for (let i = 1; i <= 8; i++) { ev("pointermove", x + Math.round(dx * i / 8), y + Math.round(dy * i / 8), kind); F1(); } ev("pointerup", x + dx, y + dy, kind); await wait(60); F1(); };
    const find = (w) => hits.find((q) => (q.tip || "").startsWith(w)), press = async (q, kind) => { ev("pointerdown", q.x + (q.w >> 1), q.y + (q.h >> 1), kind); ev("pointerup", q.x + (q.w >> 1), q.y + (q.h >> 1), kind); await wait(60); F1(); };
    if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    bigBars = true; ui.bopen = false; ui.tab = 0; ui.rows = 16; ui.botH = 300; delete ui.arrNums; ui.strips = true; setArrange(false); F1(); rowTop = 0; F1();
    const bar = () => find("Scroll the clips up and down"), most = ROWS - VIS, tops = [0, 1, 2, 3, 4, 5, 6, 7].map((t) => tr(t).queued).join();
    out.wide = !!bar() && bar().w === 18 && bar().x + bar().w === FW && most > 1 && !!find("Launch scene 1") && find("Launch scene 1").x + find("Launch scene 1").w <= bar().x;
    await drag(bar().x + 8, bar().y + 6, 0, bar().h); out.down = rowTop === most; await drag(bar().x + 8, bar().y + bar().h - 6, 0, -bar().h); out.up = rowTop === 0;
    ev("pointerdown", bar().x + 8, bar().y + bar().h - 4); out.jump = rowTop === most; ev("pointerup", bar().x + 8, bar().y + bar().h - 4); await wait(60); rowTop = 0; F1();
    const free = [4, 5, 6, 7].find((t) => !(tr(t).used >> 3 & 1)), ex = TOPX + free * CW + (CW >> 1); await drag(ex, rowY(3) + 5, 0, -ROW * 2); out.slot = rowTop === Math.min(most, 2); rowTop = 0; F1();
    const sc = find("Launch scene 4"); await drag(sc.x + 20, sc.y + 5, 0, -ROW * 2); out.scene = rowTop === Math.min(most, 2) && [0, 1, 2, 3, 4, 5, 6, 7].map((t) => tr(t).queued).join() === tops; rowTop = 0; F1();
    { const has = (k) => tr(0).used >> k & 1, from = [0, 1, 2].find(has), to = [1, 2, 3, 4, 5, 6, 7].find((k) => k > from && !has(k) && k < VIS); await drag(TOPX + CW - 8, rowY(from) + 5, 0, (to - from) * ROW); out.carried = rowTop === 0 && await till(() => has(to)); send("w_undo", 0); out.undone = await till(() => !has(to) && has(from)); }
    bigBars = false; F1(); out.thin = !!bar() && bar().w === 7; await drag(bar().x + 4, bar().y + 4, 0, bar().h, "mouse"); out.mouse = rowTop === most; bigBars = true; rowTop = 0;
    // the returns give way beside a browser so wide that the scenes would be off the screen; not in MIX
    { ui.bopen = true; ui.bw = 400; F1(); const x = find("Launch scene 1"); out.room = FW - TOPX - SCW >= 11 * 44 ? nStrips() === 3 : nStrips() === 0 && !!x && x.x + x.w <= FW && heard() !== null; const b = find("There is no room for return A"); if (nStrips() === 0) { await press(b, "mouse"); out.why = /^NO ROOM FOR THE RETURNS/.test(heard()) && ui.strips !== false; } else out.why = true; ui.bopen = false; ui.bw = was.bw; F1(); out.again = nStrips() === 3; }
    // the notes
    const mel = [1, 2, 3, 4, 5, 6, 7].find((t) => tr(t).type !== 2 && tr(t).type !== 3 && tr(t).used & 1); select(mel, 0); ui.tab = 1; ui.cw = 48; await till(() => !!find("Scroll the notes up and down")); F1();
    const v = find("Scroll the notes up and down"); rollTop = 0; F1(); await drag(v.x + 8, v.y + 3, 0, v.h); out.notesDown = rollTop > 60;
    const l0 = find("Scroll the notes along"); out.notesBar = !!l0 && l0.h === 18 && l0.y + l0.h <= BOT; if (l0) { await drag(l0.x + 4, l0.y + 8, l0.w, 0); out.notesAlong = rollX > 0; }
    // the tracks as numbers only
    ui.tab = 0; setArrange(true); send("w_timeshow", 0); await wait(200); F1(); const gw0 = FW - TOPX - TLW, arrow = () => find("Make the tracks their numbers only"); out.whole = TLW === 135 && !!arrow() && !!find("Show the master's devices below");
    await press(arrow()); out.nums = TLW === 18 && ui.arrNums === true && /^THE TRACKS ARE THEIR NUMBERS ONLY/.test(heard()) && FW - TOPX - TLW === gw0 + 117 && !find("Show the master's devices below") && !hits.some((q) => q.y >= ARY[0] && q.x < TOPX + TLW && /mute|solo|lays down/i.test(q.tip || ""));
    const lp = find("The loop is "), se = find("Select: "); out.loop = !!lp && !!se && lp.x > TOPX + TLW && lp.x + lp.w < se.x;
    const hd = (t) => hits.find((q) => (q.tip || "").startsWith("Track " + (t + 1) + " ") && q.x === TOPX && q.y === ARY[t]); await press(hd(2)); out.choose = sel.t === 2 && !showMaster;
    { const hex = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), at = (c) => { mouse = { x: -1, y: -1 }; F1(); const d = window.fdSelfTest.dot(TOPX + 5, ARY[4] + ((ARH - 8) >> 1) + 6), e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 40; };
      const lit = at(tcol(4)); send("w_mute", 4, 1); await till(() => !!tr(4).mute); out.muted = lit && !at(tcol(4)); send("w_mute", 4, 0); await till(() => !tr(4).mute); }
    out.clip = !!hits.find((q) => q.x >= TOPX + TLW && q.y === ARY[0]);
    await press(find("The tracks are their numbers only")); out.back = TLW === 135 && !ui.arrNums && heard() === "THE TRACKS HAVE THEIR NAMES AND BUTTONS AGAIN.";
    bigBars = was.big; for (const [k, q] of [["rows", was.rows], ["bopen", was.bopen], ["tab", was.tab], ["mixH", was.mixH], ["botH", was.botH], ["cw", was.cw], ["arrNums", was.nums], ["bw", was.bw], ["strips", was.strips]]) { if (q === undefined) delete ui[k]; else ui[k] = q; }
    lastPtr = was.ptr; fingers.clear(); two = null; mouse = { x: -1, y: -1 }; rowTop = 0; arrX = was.x; setArrange(was.arrange); select(was.sel.t, was.sel.c); F1();
    const want = ["wide", "down", "up", "jump", "slot", "scene", "carried", "undone", "thin", "mouse", "room", "why", "again", "notesDown", "notesBar", "notesAlong", "whole", "nums", "loop", "choose", "muted", "clip", "back"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.fingers790Result = out; console.log("BARS FOR FINGERS page check", JSON.stringify(out));
    return out;
  },
  // MIDI that is let in already is on as the page starts, without a word: the Fever Dreamer app, or a browser that was asked before. One that would ask first, one that refuses the question and one that has no such question
  // are not asked for MIDI, and nothing is said. Each is a page of its own in a frame of this one, started by a key as by a person, with a browser's answers made here; this page is not touched. -> fdSelfTest.midiLetResult
  midiLet: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, n = 150) => { for (let i = 0; i < n && !f(); i++) await wait(100); return !!f(); };
    const page = async (query) => {
      const f = document.createElement("iframe"), input = { name: "KEYS", onmidimessage: null }, access = { inputs: new Map([["1", input]]), outputs: new Map(), onstatechange: null }, r = { asked: 0 };
      f.style.cssText = "position:fixed;left:0;top:0;width:800px;height:500px;opacity:0;pointer-events:none"; f.src = "./?fresh&vol=0&selftest&local"; document.body.appendChild(f);
      try {
        await new Promise((go) => { f.onload = go; });
        const w = f.contentWindow, has = (k, value) => Object.defineProperty(w.navigator, k, { configurable: true, value });
        has("requestMIDIAccess", async () => { r.asked++; return access; }); has("permissions", query ? { query } : undefined);
        await till(() => w.fdSelfTest); await wait(300);      // (a frame says it has loaded before the page's program has run)
        for (const type of ["keydown", "keyup"]) w.dispatchEvent(new w.KeyboardEvent(type, { key: "Enter", bubbles: true }));
        r.runs = await till(() => { const q = w.fdSelfTest && w.fdSelfTest.peek(); return q && q.model && q.state; }); await wait(1000);
        r.on = typeof input.onmidimessage === "function" && typeof access.onstatechange === "function"; r.said = w.fdSelfTest.log(50).some((l) => /MIDI|ERROR|COULD NOT/.test(l));
      } finally { f.remove(); }
      return r;
    };
    const is = (state) => async (d) => ({ state: d.name === "midi" && !d.sysex ? state : "denied" });
    const [yes, ask, no, none] = [await page(is("granted")), await page(is("prompt")), await page(async () => { throw new TypeError("not known here"); }), await page(null)];
    out.granted = yes.runs && yes.asked === 1 && yes.on; out.quiet = !yes.said;
    for (const [k, r] of [["prompt", ask], ["refused", no], ["without", none]]) out[k] = r.runs && r.asked === 0 && !r.on && !r.said;
    const want = ["granted", "quiet", "prompt", "refused", "without"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.midiLetResult = out; console.log("MIDI THAT IS LET IN page check", JSON.stringify(out));
    return out;
  },
  // REVERB's rooms on the page (docs/M0-AUDIT.md 780): a new one is HALL at 2.2 seconds; a room brings its own length, and leaves one set by hand alone; the picture's square drags PREDELAY and EARLY; RELEASE says
  // why it does nothing; CLASSIC has the old one's seven values, a percent for DECAY and a narrower device. The effect is taken out again. -> fdSelfTest.verb780Result
  verb780: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, F1 = () => draw(performance.now()), till = async (f) => { for (let i = 0; i < 60 && !f(); i++) await wait(40); await wait(60); F1(); return !!f(); };
    const t = 2, k = effectKinds().find(([n]) => n === "REVERB")[1]; select(t, 0); await wait(200); const was = tr(t).ins.slice(); send("w_insadd", t, -1, k);
    out.added = await till(() => tr(t).ins.some((q, i) => q === k && was[i] !== k)); const slot = tr(t).ins.findIndex((q, i) => q === k && was[i] !== k), dv = slot < 2 ? 4 + slot : 8 + slot, P = (i) => ins[slot] && ins[slot].get(i);
    out.hall = await till(() => P(7) && val(P(7)) === 0 && P(1).text === "2.20 S" && P(4).text === "14 %");
    out.rooms = CAT.rooms.length === 6 && CAT.rooms.every((r) => r.length === 8 && r.every(([ms, lv]) => ms > 1 && ms < 80 && lv >= 0 && lv <= 1));
    const wide = () => PANELS.reverbfx.w(dv, ins[slot]); out.wide = wide() === 270;
    setInt(dv, P(7), 1); out.room = await till(() => val(P(7)) === 1 && P(1).text === "650 MS");
    setPar(dv, P(1), 0.5); await till(() => Math.abs(P(1).v - 0.5) < 0.001); setInt(dv, P(7), 5); out.kept = await till(() => val(P(7)) === 5) && Math.abs(P(1).v - 0.5) < 0.001;
    window.fdSelfTest.wellLook(slot); F1(); const sq = hits.find((q) => String(q.tip || "").startsWith("Predelay ")); out.square = !!sq && sq.w === 11;
    out.release = hits.some((q) => q.par && q.par.id === 14 && /DUCK is at 0/.test(q.tip)); setPar(dv, P(13), 0.5); await till(() => P(13).v > 0.4); out.ducks = hits.some((q) => q.par && q.par.id === 14 && !/does nothing/.test(q.tip));
    setInt(dv, P(7), 6); await till(() => val(P(7)) === 6); window.fdSelfTest.wellLook(slot); F1(); const has = (i) => hits.find((q) => q.par && q.pdv === dv && q.par.id === i);
    out.classic = wide() === 198 && [0, 1, 2, 3, 4, 5, 6].every(has) && ![8, 9, 10, 11, 12, 13, 14].some(has) && /50 %/.test(has(1).tip);
    send("w_insert", t, slot, 0); out.gone = await till(() => tr(t).ins.filter((q) => q === k).length === was.filter((q) => q === k).length); select(1, 0);
    const want = ["added", "hall", "rooms", "wide", "room", "kept", "square", "release", "ducks", "classic", "gone"]; out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.verb780Result = out; console.log("REVERB'S ROOMS page check", JSON.stringify(out));
    return out;
  },
  // The loop as sound (docs/M0-AUDIT.md 732): a WAV file of its frames alone, the same ones a song played from bar 1 has there; echoes of the bars before in it; a muted track not; on an audio track it is laid at the
  // loop's start, chosen, as loud as what it was made from though one side was louder and it goes over full scale, in one undo, on a new track too; called off; the loop moved, the tempo changed and
  // another project opened while it is made; too long; silence. Nothing is saved to this computer: the file is caught. -> fdSelfTest.render732Result
  render732: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, n = 100) => { for (let i = 0; i < n && !f(); i++) await wait(100); return !!f(); }, heard = () => (flash && flash.text) || "", items = (t) => arrParse()[t], mk = URL.createObjectURL, ck = HTMLAnchorElement.prototype.click, bpm0 = S.state[1], vol = model.master;
    const song = () => songEngine(new TextEncoder().encode(JSON.stringify(model))), frames = async (q) => renderFrames(await song(), q, ""), db = (a, b) => 10 * Math.log10(a / b), done = () => till(() => !rendering && !renderQ && !proj.layWaits.length && !proj.doneWaits.length); let got = null, file = "";
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 24; setArrange(true); send("w_timeshow", 0); send("w_master", 0.3); send("w_metro", 0); send("w_bpm", 97); send("w_arrback");
    for (let t = 0; t < ANR; t++) for (const i of items(t).slice()) send("w_arredit", t, i.at, 5, 0);
    for (let t = 0; t < 8; t++) { if (S.state[16 + t * 20 + 15] & 1) send("w_solo", t, 0); if (tr(t).mute) send("w_mute", t, 0); }
    send("w_tracktype", 5, 4); send("w_tracktype", 6, 3); for (const [id, v] of [[0, 0.8], [1, 0.5], [2, 0], [3, 0]]) for (const t of [0, 1, 5, 6]) send("w_set", t, 3, id, v); await till(() => arrParse().every((q) => !q.length) && tr(6).type === 3 && tr(5).type === 4);
    send("w_arrlay", 0, 0, 32, 0); send("w_arrlay", 1, 32, 32, 0); await wait(400);
    const mixTo = (t, id, v) => send("w_set", t, 3, id, v), sent = (v) => mixTo(0, 2, v);      // (0 level, 1 pan, 2 to return A)
    URL.createObjectURL = (b) => { got = b; return "blob:caught"; }; HTMLAnchorElement.prototype.click = function () { file = this.download; if (!/^blob:caught/.test(this.href)) ck.call(this); };
    try {
      const s16 = 15 / S.state[1] * 44100, wav = async (a, n) => { got = null; renderAsk({ to: "wav", a, n }); await till(() => rendering, 30); await done(); return got ? wavRead(new Uint8Array(await got.arrayBuffer())) : null; };
      const w = await wav(16, 48), n = Math.round(48 * s16); out.wav = !!w && w.ch === 2 && w.rate === 44100 && w.data.length === n * 2; out.file = /-bars-2-4\.wav$/.test(file) && /^SAVED BARS 2-4 AS /.test(heard()); out.said = heard() + " " + file;
      { const all = await frames({ to: "wav", a: 0, n: 64 }), o = Math.round(16 * s16); let far = 0; for (let i = 0; i < n; i++) far = Math.max(far, Math.abs(w.data[i] - all.L[o + i])); out.same = far < 2e-4; out.far = far; }
      // the kit struck hard at a bar's start is at the file's first frames: nothing late
      { const q = await wav(0, 16); let i = 0; while (q && i < q.data.length / 2 && Math.abs(q.data[i]) < 0.003) i++; out.first = i; out.begins = i < 90; }
      // an empty bar after the kit has its echo in it, and is silent with the send at nothing: that is refused in words
      send("w_arredit", 1, 32, 5, 0); await till(() => !items(1).length); sent(1); await wait(300); const e1 = await frames({ to: "track", a: 32, n: 16 }); out.rings = e1.peak > 1e-3; out.ringAt = e1.peak;
      send("w_arrlay", 1, 32, 32, 0); await till(() => items(1).length);
      // muted: not in it
      { const a = await frames({ to: "track", a: 32, n: 32 }); send("w_mute", 1, 1); await till(() => tr(1).mute); const b = await frames({ to: "track", a: 32, n: 32 }); out.mute = b.all < a.all * 0.5; send("w_mute", 1, 0); await till(() => !tr(1).mute); }
      // onto an audio track, one side and too loud
      mixTo(0, 0, 1); mixTo(1, 0, 1); mixTo(0, 1, 0); mixTo(1, 1, 0); await wait(300); const src = await frames({ to: "track", a: 0, n: 64 }); out.over = src.peak > 1; out.peak = src.peak;
      const shape = () => JSON.stringify([arrParse(), model.tracks.map((k) => k.type)]), sh = shape(), land = async (q) => { renderAsk({ to: "track", ...q }); await till(() => rendering, 30); await done(); await wait(300); };
      send("w_arrloop16", 0, 64); await wait(200); renderAsk({ to: "track", a: 0, n: 64, t: 6 }); await till(() => rendering, 30); send("w_arrloop16", 128, 16); await done(); await wait(400);
      { const it = items(6)[0]; out.laid = items(6).length === 1 && it.at === 0 && it.len === 64 && it.own && rowClip(6, it.clip) === "BARS 1-4" && sel.t === 6 && sel.c === it.clip && ui.tab === 1 && !!proj.selArr && proj.selArr.t === 6; out.words = heard() === "BARS 1-4 ARE ONE SOUND ON " + trackName(6) + ", IN ONE CHANNEL. MUTE OR CUT THE CLIPS IT WAS MADE FROM, OR YOU HEAR THEM TWICE."; out.laidSaid = heard(); }
      send("w_mute", 0, 1); send("w_mute", 1, 1); await wait(300); { const b = await frames({ to: "track", a: 0, n: 64 }); out.db = db(b.all, src.all); out.loud = Math.abs(out.db) < 0.5; out.uncut = b.peak > 1; out.peak2 = b.peak; } send("w_mute", 0, 0); send("w_mute", 1, 0); await wait(200);
      gest.begin(); send("w_undo", 0); out.undo = await till(() => shape() === sh, 30);
      // wide: a kit at the left with a bass at the right, then a WIDE kit: made one channel they are as loud, low, middle and high alike
      { const bands = (L, R) => { const e = [0, 0, 0]; for (const x of R ? [L, R] : [L, L]) { let a = 0, b = 0; for (let i = 0; i < x.length; i++) { a += (x[i] - a) * 0.035; b += (x[i] - b) * 0.35; e[0] += a * a; e[1] += (b - a) ** 2; e[2] += (x[i] - b) ** 2; } } return e; };
        const fold = async (w) => { const f = await frames({ to: "track", a: 0, n: 64 }), M = oneChannel(f), a = bands(f.L, f.R), b = bands(M); let one = 0, x = 0; for (let i = 0; i < M.length; i++) { one += 2 * M[i] * M[i]; x += f.L[i] * f.R[i]; } out[w + "Bands"] = a.map((q, i) => db(b[i], q).toFixed(2)).join(); out[w + "Alike"] = (2 * x / f.all).toFixed(2); out[w + "Db"] = db(one, f.all); return Math.abs(out[w + "Db"]) < 0.5 && a.every((q, i) => q < f.all / 1000 || db(b[i], q) > -3); };
        mixTo(1, 1, 1); await wait(200); out.apart = await fold("apart"); mixTo(0, 1, 0.5); mixTo(1, 1, 0.5); send("w_insadd", 0, -1, INSERTS.indexOf("WIDTH")); await wait(400); { const d = model.tracks[0].devices.find((q) => q.role === "ins"); send("w_setinst", 0, d.id, 0, 1); send("w_setinst", 0, d.id, 2, 1); await wait(200); } out.wideOn = model.tracks[0].devices.filter((d) => d.role === "ins").map((d) => d.type).join(); out.wide = await fold("wide"); }
      await land({ a: 16, n: 32, t: 5, fresh: true }); out.fresh = tr(5).type === 3 && items(5).length === 1 && items(5)[0].at === 16 && rowClip(5, items(5)[0].clip) === "BARS 2-3"; gest.begin(); send("w_undo", 0); out.undoFresh = await till(() => shape() === sh, 30); if (!out.undoFresh) { gest.begin(); send("w_undo", 0); await till(() => shape() === sh, 30); }
      // over sixteen bars: end to end, and off the bar
      await land({ a: 8, n: 264, t: 6 }); out.long = items(6).length === 2 && items(6)[0].at === 8 && items(6)[0].len === 256 && items(6)[1].len === 8 && / IN 2 CLIPS, IN ONE CHANNEL\./.test(heard()) && manyItems().length === 2; out.longSaid = heard(); gest.begin(); send("w_undo", 0); await till(() => shape() === sh, 30);
      // called off; asked twice; silence; the tempo changed; too long
      renderAsk({ to: "track", a: 0, n: 1600, t: 6 }); await till(() => rendering && /PERCENT$/.test(heard()), 100); renderAsk({ to: "wav", a: 0, n: 16 }); out.twice = /^A RENDER IS ALREADY/.test(heard()); renderCallOff(); await done(); out.off = heard() === "THE RENDER IS CALLED OFF. NOTHING WAS PUT ON A TRACK." && shape() === sh;
      sent(0); await wait(200); await land({ a: 1024, n: 16, t: 6 }); out.silent = heard() === "NOTHING SOUNDS IN BAR 65: NOTHING WAS RENDERED." && shape() === sh; out.silentSaid = heard();
      renderAsk({ to: "track", a: 0, n: 64, t: 6 }); await till(() => rendering, 30); send("w_bpm", 140); await done(); await wait(200); out.tempoSaid = heard() + S.state[1] + arrParse()[6].length; out.tempo = /^THE TEMPO WAS CHANGED WHILE BARS 1-4 WERE RENDERED/.test(heard()) && shape() === sh; send("w_bpm", 97); await wait(300);
      { const most = Math.floor(HOST_TAKES / 176400 / secOf(1)); out.host = tooMuch(most + 1, {}) && !tooMuch(most, {}) && !tooMuch(most + 1, null); }
      menu = null; renderToList(0, 16 * 100, { x: 10, y: 30 }); out.tooLong = !menu && /HOLDS FOUR MINUTES/.test(heard()); renderToList(0, 64, { x: 10, y: 30 }); out.list = !!menu && menu.title === "RENDER 4 BARS TO" && menu.items.map((i) => i.label).join() === [...Array(8).keys()].filter((t) => tr(t).type === 3).map((t) => (t + 1) + " " + trackName(t)).join() + ",NEW AUDIO TRACK"; menu = null;
      // another project meanwhile: nothing lands in it, and a file is still saved
      renderAsk({ to: "track", a: 0, n: 1600, t: 6 }); await till(() => rendering && /PERCENT$/.test(heard()), 100); projectGone(); await till(() => !rendering, 300); out.other = /^ANOTHER PROJECT WAS OPENED MEANWHILE\. NOTHING WAS PUT IN IT/.test(heard()) && shape() === sh; out.otherSaid = heard();
      got = null; renderAsk({ to: "wav", a: 0, n: 1600 }); await till(() => rendering && /PERCENT$/.test(heard()), 100); projectGone(); await till(() => !rendering, 300); out.otherFile = !!got;
    } finally { URL.createObjectURL = mk; HTMLAnchorElement.prototype.click = ck; }
    for (const t of [0, 1]) { mixTo(t, 0, 0.8); mixTo(t, 1, 0.5); } send("w_arrloop16", 0, 0); send("w_bpm", bpm0); send("w_master", vol); ui.tab = 0; await wait(200);
    const want = ["wav", "file", "same", "begins", "rings", "mute", "over", "laid", "words", "loud", "uncut", "undo", "apart", "wide", "fresh", "undoFresh", "long", "twice", "off", "silent", "tempo", "host", "tooLong", "list", "other", "otherFile"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.render732Result = out; console.log("THE LOOP AS SOUND page check", JSON.stringify(out));
    return out;
  },
  // Paste and shift (docs/M0-AUDIT.md 734): one clip, copied or cut, its original changed or gone; several; the tracks they land on shifted, or all, with the strips; from an empty place, a clip and the ruler;
  // the names of the rows, what they show, one undo, the loop off going along. -> fdSelfTest.paste734Result
  paste734: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, till = async (f, n = 40) => { for (let i = 0; i < n && !f(); i++) await wait(100); return !!f(); }, heard = () => (flash && flash.text) || "", items = (t) => arrParse()[t].sort((a, b) => a.at - b.at).map((i) => i.at + "+" + i.len).join(), all = () => [0, 1, 2, 9].map(items).join(";"), F1 = () => { draw(performance.now()); draw(performance.now()); };
    const X = (q) => TOPX + TLW + Math.round(q * BWD / 16) - Math.round(arrX), list = (q, y) => { listLetGo(); mouse = { x: X(q) + 2, y }; F1(); const h = hits.filter((r) => r.menu && mouse.x >= r.x && mouse.x < r.x + r.w && y >= r.y && y < r.y + r.h).pop(); if (h) h.menu(); F1(); }, row = (w) => menu && menu.items.find((i) => i.label === w), pick = async (w) => { const r = row(w); listLetGo(); if (r && !r.off) { gest.begin(); r.pick(); } await wait(500); F1(); }, undo = async (w) => { gest.begin(); send("w_undo", 0); return till(() => all() === w); };
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 24; proj.arrY = 0; setArrange(true); lastPtr = "mouse"; send("w_timeshow", 0); send("w_arrgrid", 0, 1); proj.arrCopy = null; proj.arrMany = [];
    for (let t = 0; t < ANR; t++) for (const i of arrParse()[t].slice()) send("w_arredit", t, i.at, 5, 0);
    await till(() => arrParse().every((q) => !q.length)); newClip(sxT(1), 0); await wait(300); setArrange(true); for (const [t, a, n] of [[0, 0, 128], [1, 0, 24], [1, 64, 64], [2, 0, 16], [2, 64, 64], [9, 0, 128]]) send("w_arrlay", t, a, n, 0); send("w_arrloop16", 0, 0); send("w_arrseek16", 70); await wait(500); arrX = 0; F1(); const r0 = all();
    list(200, ARY[1] + 5); out.dim = row("PASTE HERE").off && row("PASTE AND SHIFT TRACK").off && row("PASTE AND SHIFT ALL").off && row("PASTE HERE").tip === "No clip is copied yet";
    // one, copied; the clip it was made longer and taken away since
    itemMenu(1, arrParse()[1][0], 0); await pick("COPY"); await till(() => proj.arrCopy && proj.arrCopy.held); send("w_arredit", 1, 0, 1, 48); await wait(300); send("w_arredit", 1, 0, 5, 0); await till(() => items(1) === "64+64"); const r1 = all();
    list(66, ARY[1] + 5); out.clip = menu.items.map((i) => i.label || "-").join("|").endsWith("DELETE|-|PASTE HERE|PASTE AND SHIFT TRACK|PASTE AND SHIFT ALL"); { const s = row("PASTE AND SHIFT TRACK").show; out.show = s.kind === "line" && s.at === 64 && s.rows.join() === "1" && !row("PASTE AND SHIFT ALL").show.rows; }
    await pick("PASTE AND SHIFT TRACK"); out.one = await till(() => items(1) === "64+24,96+64") && items(0) === "0+128" && items(9) === "0+128"; out.oneAt = all(); out.oneSaid = heard(); out.words = / IS PASTED AT BAR 5\. .* IS 2 BARS LATER FROM THERE\.$/.test(heard()); out.chosen = !!proj.selArr && proj.selArr.t === 1 && proj.selArr.at === 64; out.oneUndo = await undo(r1);
    // cut, onto another track, all
    lastLoop = [64, 64]; proj.selArr = { t: 2, at: 0 }; lastPick = "item"; F1(); manyCopy(true, [arrChosen()]); await till(() => items(2) === "64+64"); out.cut = /CUT\.$/.test(heard()); const r2 = all(); list(66, ARY[1] + 5); await pick("PASTE AND SHIFT ALL");
    out.all = await till(() => items(1) === "64+16,80+64") && items(0) === "0+64,80+64" && items(9) === "0+64,80+64" && items(2) === "80+64"; out.allAt = all(); out.loopGoes = lastLoop.join() === "80,64"; out.allSaid = / EVERY TRACK IS 1 BAR LATER FROM THERE\.$/.test(heard()); out.allUndo = await undo(r2);
    // the same cut clip put back by PASTE HERE, its original gone
    list(2, ARY[2] + 5); await pick("PASTE HERE"); out.here = await till(() => items(2) === "0+16,64+64");
    // several, from the ruler: on the rows they came from, at the playhead's bar
    send("w_arrlay", 1, 0, 24, 0); await till(() => items(1) === "0+24,64+64"); const r3 = all(); manySet([{ t: 1, at: 0 }, { t: 2, at: 0 }]); manyCopy(false); await till(() => proj.arrCopy && proj.arrCopy.many === 2); list(200, SY + LSH + 5); out.names = !!row("PASTE AND SHIFT TRACKS") && !row("PASTE AND SHIFT TRACK") && row("PASTE AND SHIFT TRACKS").show.rows.join() === "1,2";
    await pick("PASTE AND SHIFT TRACKS"); out.many = await till(() => items(1) === "0+24,64+24,96+64") && items(2) === "0+16,64+16,96+64" && items(0) === "0+128"; out.manySaid = /^2 CLIPS ARE PASTED AT BAR 5\. .* AND .* ARE 2 BARS LATER FROM THERE\.$/.test(heard()); out.manyChosen = manyItems().length === 2; out.manyAt = all() + heard();
    list(66, ARY[1] + 5); out.onChosen = /CLIPS$/.test(menu.title) && !!row("PASTE AND SHIFT ALL"); listLetGo(); out.manyUndo = await undo(r3);
    // a clip of the timeline's own, copied, is laid as it was copied by PASTE HERE and Cmd+V too: after its notes changed, on its own row and on another; and after it is gone and its slot is
    // another clip's (the engine gives a new one the first free slot)
    { const it = (t, a) => arrParse()[t].find((i) => i.at === a), nn = (t, a) => (it(t, a) ? clipOf(model, t, it(t, a).clip).notes.length : -1), wipe = async (t) => { for (const i of arrParse()[t].slice()) send("w_arredit", t, i.at, 5, 0); await till(() => !arrParse()[t].length); };
      await wipe(1); await wipe(2); send("w_arrlay", 1, 0, 16, 0); await till(() => it(1, 0)); send("w_arredit", 1, 0, 6, 0); await till(() => it(1, 0) && it(1, 0).own);
      const k1 = it(1, 0).clip, n0 = nn(1, 0); itemMenu(1, it(1, 0), 0); await pick("COPY"); await till(() => proj.arrCopy && proj.arrCopy.held);
      send("w_noteput", 1, k1, 3, 40, 100, 24); send("w_noteput", 1, k1, 5, 41, 100, 24); await till(() => nn(1, 0) === n0 + 2); const nm = proj.arrCopy.name;
      list(64, ARY[1] + 5); await pick("PASTE HERE"); out.ownChanged = await till(() => nn(1, 64) === n0) && heard() === nm + " IS PASTED AT BAR 5."; out.ownChangedAt = nn(1, 64) + " " + heard();
      list(64, ARY[2] + 5); await pick("PASTE HERE"); out.ownOther = await till(() => nn(2, 64) === n0) && heard() === nm + " OF " + trackName(1) + " IS PASTED AT BAR 5, ITS OWN COPY ON " + trackName(2) + "."; out.ownOtherAt = nn(2, 64) + " " + heard();
      select(1, 0); lastPick = "item"; proj.selArr = { t: 1, at: 64 }; send("w_arrseek16", 128); await wait(300); gest.begin(); pasteChosen(); out.ownKey = await till(() => nn(1, 128) === n0); out.ownKeyAt = nn(1, 128) + " " + heard();
      await wipe(1); send("w_arrlay", 1, 0, 16, 0); await till(() => it(1, 0)); send("w_arredit", 1, 0, 6, 0); await till(() => it(1, 0) && it(1, 0).own); send("w_noteput", 1, it(1, 0).clip, 7, 42, 100, 24); await till(() => nn(1, 0) === n0 + 1);
      out.slotTaken = it(1, 0).clip === k1; list(64, ARY[1] + 5); await pick("PASTE HERE"); out.ownGone = await till(() => nn(1, 64) === n0) && nn(1, 0) === n0 + 1; out.ownGoneAt = out.slotTaken + " " + nn(1, 64) + " " + heard();
      await wipe(1); await wipe(2); }
    proj.arrCopy = null; proj.arrMany = []; proj.selArr = null; send("w_arrseek", 0); await wait(200);
    const want = ["dim", "clip", "show", "one", "words", "chosen", "oneUndo", "cut", "all", "loopGoes", "allSaid", "allUndo", "here", "names", "many", "manySaid", "manyChosen", "onChosen", "manyUndo", "ownChanged", "ownOther", "ownKey", "ownGone"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.paste734Result = out; console.log("PASTE AND SHIFT page check", JSON.stringify(out));
    return out;
  },
  // Stop pressed twice (docs/M0-AUDIT.md 715): the first stops where it is; the next goes back, the view too, to the loop's start or to bar 1; at once after the first, before the
  // engine has said it stopped, as well; Play in between and Stop only stops; in SESSION the playhead alone. -> fdSelfTest.stop715Result
  stop715: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", at = () => S.state[9] * 16 + S.state[12] * 16, frame1 = () => draw(performance.now()), x0 = arrX;
    const stop = () => { frame1(); return hits.find((h) => /^(Stop\. Space\. Press again|Back to )/.test(h.tip || "") && h.y < SY); }, going = () => S.state[0] > 0;
    if (going()) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 96; setArrange(true); mouse = { x: -1, y: -1 };
    for (const a of [0, 640, 1200]) send("w_arrlay", 0, a, 64, 0);
    send("w_arrloop16", 0, 0); send("w_arrseek", 60); await wait(400); send("w_play", 1); await wait(500); frame1(); frame1(); out.far = going() && at() > 959 && arrX > 4000;
    out.tipPlays = stop().tip === "Stop. Space. Press again to go back to the start"; stop().click(); await wait(400); out.first = !going() && at() > 959; frame1(); out.stays = arrX > 4000; out.tipBack = stop().tip === "Back to the start";
    stop().click(); await wait(300); frame1(); out.second = !going() && at() === 0 && arrX === 0 && heard() === "THE PLAYHEAD IS AT THE START.";
    // two presses with nothing heard from the engine between them
    send("w_arrseek", 60); await wait(300); send("w_play", 1); await wait(400); { const b = stop(); b.click(); b.click(); } await wait(400); frame1(); out.fast = !going() && at() === 0 && arrX === 0;
    // the loop
    send("w_arrloop16", 648, 64); send("w_arrseek", 60); await wait(300); frame1(); out.tipLoop = stop().tip === "Back to the loop's start, " + posWords(648);
    arrX = 0; stop().click(); await wait(300); frame1(); const px = 648 * BWD / 16 - arrX; out.loop = at() === 648 && px >= 0 && px < arrGW / 2 && heard() === "THE PLAYHEAD IS AT THE LOOP'S START, " + posWords(648).toUpperCase() + ".";
    // stopped, played again at once, and stopped: that is a first press
    send("w_play", 1); await wait(400); stop().click(); await wait(200); frame1(); send("w_play", 1); await wait(400); stop().click(); await wait(300); out.again = !going() && at() > 648;
    // in SESSION: the playhead goes back; the view shown stays
    setArrange(false); frame1(); stop().click(); await wait(300); out.session = at() === 648 && !arrange;
    send("w_arrloop16", 0, 0); send("w_arrseek", 0); await wait(200); arrX = x0;
    const want = ["far", "tipPlays", "first", "stays", "tipBack", "second", "fast", "tipLoop", "loop", "again", "session"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.stop715Result = out; console.log("STOP TWICE page check", JSON.stringify(out));
    return out;
  },
  // The page as a Home Screen app on an iPad (docs/M0-AUDIT.md 701): in a tab nothing is set aside, by a dot; with the class and a status bar of 24 points the page
  // begins under it, a strip of the page's own colour lies behind it, and a finger still finds its dot; taken away, all is as it was. -> fdSelfTest.home701Result
  home701: async () => {
    const out = {}, root = document.documentElement, edge = document.getElementById("edge"), pads = () => { const c = getComputedStyle(document.body); return [c.paddingTop, c.paddingRight, c.paddingBottom, c.paddingLeft].join(" "); };
    const rect0 = () => { const r = cv.getBoundingClientRect(); return [r.left, r.top, r.width, r.height, FW, H, SS].join(); };
    setZoom(1, 0, 0); fit(); const a = rect0(), r = cv.getBoundingClientRect();
    out.tab = !root.classList.contains("home") && pads() === "0px 0px 0px 0px" && homeEdges().join() === "0,0" && getComputedStyle(edge).display === "none" && !/viewport-fit/.test(document.querySelector("meta[name=viewport]").content);
    out.middle = Math.abs(r.left * 2 + r.width - innerWidth) < 1.1 && Math.abs(r.top * 2 + r.height - innerHeight) < 1.1;      // (in the middle of the whole window, as before)
    root.classList.add("home"); root.style.setProperty("--top", "24px");
    try {
      fit(); const q = cv.getBoundingClientRect(), e = edge.getBoundingClientRect(), c = getComputedStyle(edge);
      out.below = q.top >= 24 && q.bottom <= innerHeight + 0.5 && q.left >= -0.5 && q.right <= innerWidth + 0.5 && homeEdges().join() === "0,24"; out.home = [q.top, q.height, FW, H].join();
      out.strip = e.top === 0 && e.left === 0 && e.width === innerWidth && e.height === 24 && c.position === "fixed" && c.backgroundColor === "rgb(15, 18, 25)" && c.pointerEvents !== "none" && document.elementFromPoint(innerWidth / 2, 12) === edge;
      out.dots = [[0, 0], [FW >> 1, H >> 1], [FW - 1, H - 1]].every(([x, y]) => { const p = at({ clientX: q.left + (x + 0.5) * q.width / FW, clientY: q.top + (y + 0.5) * q.height / H }); return p.x === x && p.y === y; });
    } finally { root.classList.remove("home"); root.style.removeProperty("--top"); fit(); }
    out.back = rect0() === a;
    const want = ["tab", "middle", "below", "strip", "dots", "back"]; out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.home701Result = out; console.log("THE HOME SCREEN APP page check", JSON.stringify(out));
    return out;
  },
  // Cmd+E and Cmd+D (docs/M0-AUDIT.md 608): Cmd+E splits the chosen item at the playhead, only inside it; several at once in one step of undo, those it is not inside left;
  // Cmd+D duplicates the chosen item, several items, the pressed slot's clip; both refused while the arranger is written, and nothing while a name is typed. -> fdSelfTest.keys608Result
  keys608: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(40); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const cmdK = (key) => { const e = new KeyboardEvent("keydown", { key, metaKey: MAC, ctrlKey: !MAC, bubbles: true, cancelable: true }); dispatchEvent(e); return e.defaultPrevented; };
    const at = (t, p) => arrParse()[t].find((i) => i.at === p), len = (t, p) => (at(t, p) || {}).len | 0, shape = () => JSON.stringify(arrParse());
    const seek = async (p) => { send("w_arrseek16", p); return till(() => Math.round((S.state[9] + S.state[12]) * 16) === p); };
    const one = (t, p) => { proj.arrMany = []; proj.selArr = { t, at: p }; lastPick = "item"; }, many = (l) => { manySet(l); lastPick = "item"; };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const nt = [0, 1, 2, 3, 4, 5, 6, 7].filter((i) => tr(i).type !== 3 && tr(i).type !== 4 && tr(i).used), N = nt[0], M = nt[1], c0 = (t) => Math.max(0, Math.log2(tr(t).used & -tr(t).used) | 0); out.tracks = nt.join();
    for (let q = 0; q < 8; q++) for (const i of arrParse()[q].slice()) send("w_arredit", q, i.at, 5, 0);
    await till(() => arrParse().every((q) => !q.length));
    setArrange(true); send("w_arrgrid", 0, 2); await wait(300);
    send("w_arrlay", N, 0, 32, c0(N), 0); send("w_arrlay", M, 16, 32, c0(M), 0); send("w_arrlay", N, 64, 16, c0(N), 0); out.laid = await till(() => len(N, 0) === 32 && len(M, 16) === 32 && len(N, 64) === 16);
    proj.arrMany = []; proj.selArr = null; out.noneE = cmdK("e") && heard() === "CHOOSE AN ITEM IN THE ARRANGER TO SPLIT IT AT THE PLAYHEAD.";
    one(N, 0); await seek(0); let sh = shape(); cmdK("e"); await wait(200); out.edge = heard() === "THE PLAYHEAD IS NOT INSIDE THE CHOSEN ITEM." && shape() === sh;
    await seek(48); cmdK("e"); await wait(200); out.outside = heard() === "THE PLAYHEAD IS NOT INSIDE THE CHOSEN ITEM." && shape() === sh;
    await seek(8); const w1 = rowClip(N, at(N, 0).clip) + " IS SPLIT AT " + posWords(8).toUpperCase() + "."; cmdK("e"); out.one = await till(() => len(N, 0) === 8 && len(N, 8) === 24) && heard() === w1;
    gest.begin(); cmdK("z"); out.oneUndo = await till(() => shape() === sh);
    many([{ t: N, at: 0 }, { t: M, at: 16 }, { t: N, at: 64 }]); await seek(24); cmdK("e");
    out.many = await till(() => len(N, 0) === 24 && len(N, 24) === 8 && len(M, 16) === 8 && len(M, 24) === 24) && len(N, 64) === 16 && heard() === "2 ITEMS ARE SPLIT AT " + posWords(24).toUpperCase() + ".";
    gest.begin(); cmdK("z"); out.manyUndo = await till(() => shape() === sh);
    many([{ t: N, at: 0 }, { t: M, at: 16 }, { t: N, at: 64 }]); await seek(56); cmdK("e"); await wait(200); out.manyNone = heard() === "THE PLAYHEAD IS NOT INSIDE THE CHOSEN ITEMS." && shape() === sh;
    one(N, 64); const w2 = itemWords(N, at(N, 64)) + " IS DUPLICATED AFTER ITSELF."; out.dPrevented = cmdK("d"); out.dupItem = await till(() => len(N, 80) === 16) && heard() === w2;
    gest.begin(); cmdK("z"); await till(() => shape() === sh);
    many([{ t: N, at: 0 }, { t: M, at: 16 }]); const sp = manySpan(manyItems()); cmdK("d"); out.dupMany = await till(() => len(N, sp) === 32 && len(M, 16 + sp) === 32) && heard() === "2 CLIPS ARE COPIED.";
    gest.begin(); cmdK("z"); await till(() => shape() === sh);
    one(N, 0); await seek(8); send("w_arrrec", 1); await till(() => arrWriting()); cmdK("e"); await wait(200); const ww = WRITING_WHY.toUpperCase() + ".";
    out.writingE = heard() === ww && shape() === sh; if (flash) flash.text = ""; cmdK("d"); await wait(200); out.writingD = heard() === ww && shape() === sh;
    send("w_arrrec", 0); await till(() => !arrWriting());
    // the session: Cmd+E has nothing to split there; Cmd+D copies the pressed slot's clip to the track's next empty slot
    setArrange(false); proj.selArr = null; proj.arrMany = []; select(N, c0(N)); focusKind = "clip"; gridFocus = true; lastPick = "";
    cmdK("e"); out.sessE = heard() === "CHOOSE AN ITEM IN THE ARRANGER TO SPLIT IT AT THE PLAYHEAD.";
    let k = -1; for (let i = 1; i < 16 && k < 0; i++) if (!(tr(N).used >> ((c0(N) + i) % 16) & 1)) k = (c0(N) + i) % 16;
    const u0 = tr(N).used; cmdK("d"); out.dupSlot = k > 0 && await till(() => (tr(N).used >> k & 1) === 1) && heard() === "COPIED TO CLIP " + (k + 1);
    gest.begin(); cmdK("z"); await till(() => tr(N).used === u0);
    // a name being typed: neither does anything, nor is the browser's own kept from the field
    select(N, 0); focusKind = "clip"; gridFocus = true; nameClip(N, 0); await wait(100); if (flash) flash.text = ""; const u1 = tr(N).used;
    cmdK("d"); cmdK("e"); await wait(300); out.nameBox = !!edit && !heard() && tr(N).used === u1; renameEnd(false); await wait(100);
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["laid", "noneE", "edge", "outside", "one", "oneUndo", "many", "manyUndo", "manyNone", "dPrevented", "dupItem", "dupMany", "writingE", "writingD", "sessE", "dupSlot", "nameBox"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join(); out.heard = heard();
    window.fdSelfTest.keys608Result = out; console.log("CMD+E AND CMD+D page check", JSON.stringify(out));
    return out;
  },
  // Sixteen names, the box, the arrows, and no word of what was refused (docs/M0-AUDIT.md 813): the names of slots 9 to 16 and of scenes 9 to 16 are shown; the box
  // opens on a clip's own name, a timeline's own clip's too, and shut as it was opened it sends nothing: an undo takes back what was done before, an empty slot stays
  // empty; the arrows go to row 16; a split, a copy, a paste and a fifth effect that are refused say why, and never that they are done. -> fdSelfTest.names813Result
  names813: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 6000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(40); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const key = (k, cmdOn) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: !!cmdOn && MAC, ctrlKey: !!cmdOn && !MAC, bubbles: true, cancelable: true })), nk = (k) => nameIn.dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true }));
    const nm = (c) => clipOf(model, 0, c).name, notes = (c) => clipOf(model, 0, c).notes.length, there = (c) => (tr(0).used >> c & 1) === 1, items = (t) => arrParse()[t].length, at = (t, p) => arrParse()[t].find((i) => i.at === p), rows0 = ui.rows;
    const refused = async (what, words) => { const n = PAGE_LOG.length; if (flash) flash.text = ""; what(); await till(() => heard()); const first = heard(); await wait(400); return first === words && heard() === words && !PAGE_LOG.slice(n).some((l) => / IS SPLIT| IS DUPLICATED| IS PASTED| ARE COPIED| IS MOVED| IS COPIED|ADDED /.test(l)) ? true : first + " / " + heard(); };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    projectReplaced("w_newempty", "A NEW PROJECT"); await wait(900); setArrange(false); send("w_tracktype", 0, 0, 1); send("w_tracktype", 1, 0, 1);
    for (const c of [0, 2, 8, 11, 15]) { send("w_noteput", 0, c, 0, 60, 100, 24); send("w_clipname", 0, c, "NAME " + (c + 1)); }
    send("w_noteput", 1, 0, 0, 60, 100, 24); send("w_scenename", 8, "NINE"); send("w_scenename", 15, "LAST");
    out.named = await till(() => clipName(0, 8) === "NAME 9" && clipName(0, 11) === "NAME 12" && clipName(0, 15) === "NAME 16" && snames[8] === "NINE" && snames[15] === "LAST" && nm(15) === "NAME 16");
    if (!out.named) out.namedSaw = [8, 11, 15].map((c) => clipName(0, c)).join() + " " + snames.join();
    // the box: open, shut as it was, and an undo after it
    gest.begin(); send("w_noteput", 0, 8, 4, 64, 100, 24); await till(() => notes(8) === 2); select(0, 8); await wait(150);
    nameClip(0, 8); out.box9 = !!edit && nameIn.value === "NAME 9"; nameIn.blur(); await wait(300); if (edit) renameEnd(true); out.kept9 = nm(8) === "NAME 9";
    gest.begin(); key("z", true); out.undo9 = await till(() => notes(8) === 1, 1500) && nm(8) === "NAME 9";
    nameClip(0, 4); out.boxEmpty = nameIn.value === ""; nk("Enter"); await wait(400); out.stillEmpty = !there(4) && !model.tracks[0].clips.some((q) => q.i === 4);
    nameClip(0, 8); nameIn.value = "HELLO"; nk("Enter"); out.new9 = await till(() => nm(8) === "HELLO" && clipName(0, 8) === "HELLO") && heard() === "CLIP 9 OF " + names[0] + " IS NOW HELLO";
    nameClip(0, 8); nameIn.value = ""; nk("Enter"); out.cleared = await till(() => nm(8) === "") && there(8);
    // the arrows, sixteen rows
    ui.rows = 16; select(0, 11); focusOn("clip"); gridFocus = true; frame1(); key("ArrowUp"); const up = sel.c; select(0, 11); key("ArrowRight"); const right = sel.t * 100 + sel.c; select(0, 6); for (let i = 0; i < 12; i++) key("ArrowDown"); out.arrows = up === 10 && right === 111 && sel.c === 15; if (!out.arrows) out.arrowsSaw = [up, right, sel.c].join();
    // a scene put in while scene 16 holds a clip and a name: refused, and not said to be in
    { const n = PAGE_LOG.length; if (flash) flash.text = ""; sceneOp(2, 2, "AN EMPTY SCENE IS PUT IN"); await till(() => heard()); await wait(300); out.scene = /SCENE 16/.test(heard()) && !PAGE_LOG.slice(n).some((l) => /AN EMPTY SCENE IS PUT IN/.test(l)); if (!out.scene) out.sceneSaid = heard(); }
    // the timeline's own clip
    select(0, 0); setArrange(true); send("w_arrlay", 0, 0, 64, 0, 0); await till(() => items(0) === 1); send("w_arredit", 0, 0, 6, 0); await till(() => at(0, 0) && at(0, 0).own); const own = at(0, 0).clip; send("w_clipname", 0, own, "MINE"); await till(() => nm(own) === "MINE");
    nameClip(0, own); out.boxOwn = nameIn.value === "MINE"; nk("Enter"); await wait(300); out.keptOwn = nm(own) === "MINE"; nameClip(0, own); nameIn.value = "YOURS"; nk("Enter"); out.newOwn = await till(() => nm(own) === "YOURS") && heard() === "OWN CLIP OF " + names[0] + " IS NOW YOURS";
    // .. and its words: its own name, or OWN CLIP, wherever a clip is said by its number, never CLIP 17; LAY DOWN's list by the clips' names; a return's clip, named, says so
    select(0, own); frame1(); bakeMenu(10, 40); out.bakeOwn = !!menu && menu.title === "BAKE YOURS OF " + names[0] && menu.items.some((q) => /plays of YOURS over 1 bar /.test(q.tip || "")); if (!out.bakeOwn) out.bakeSaw = menu && menu.title; menu = null;
    send("w_clipname", 0, own, ""); await till(() => nm(own) === ""); out.wordOwn = clipWord(0, own) === "OWN CLIP" && clipWord(0, 11) === "CLIP 12" && sclipName(0, 16) === "OWN CLIP"; send("w_clipname", 0, own, "YOURS");
    { frame1(); const b = hits.find((h) => new RegExp("^" + names[0] + " lays down ").test(h.tip || "")); if (b) b.click(); const l = menu ? menu.items.map((q) => q.label) : []; out.layNames = l.includes("NAME 12") && l.includes("CLIP 9") && l.some((q) => /^CLIP 2 +EMPTY$/.test(q)); if (!out.layNames) out.laySaw = l.join("|"); menu = null; }
    send("w_cliplen", -1, 0, 16); if (flash) flash.text = ""; nameClip(-1, 0); nameIn.value = "SWELL"; nk("Enter"); out.retNamed = heard() === "CLIP 1 OF " + SNAME[0] + " IS NOW SWELL" && await till(() => sclipName(0, 0) === "SWELL"); if (!out.retNamed) out.retSaid = heard() + " / " + sclipName(0, 0); nameClip(-1, 0); nameIn.value = ""; nk("Enter"); await wait(200);
    // a full row: 64 items, the first four bars long, then one a bar with a bar between
    for (let i = 1; i < 64; i++) send("w_arrlay", 0, 64 + i * 32, 16, 0, 0); send("w_arrlay", 1, 80, 16, 0, 0); out.full = await till(() => items(0) === 64 && items(1) === 1);
    const FULL = "NO ROOM ON THE TIMELINE: A TRACK HAS 64 ITEMS.", one = (t, p) => { proj.arrMany = []; proj.selArr = { t, at: p }; lastPick = "item"; }, sh = JSON.stringify(arrParse()), same = () => JSON.stringify(arrParse()) === sh;
    one(0, 0); send("w_arrseek16", 32); await till(() => Math.round((S.state[9] + S.state[12]) * 16) === 32); out.split = await refused(() => key("e", true), FULL); one(0, 96); out.dup = await refused(() => key("d", true), FULL); out.still = !!proj.selArr && proj.selArr.t === 0 && proj.selArr.at === 96;
    out.drag = await refused(() => arrDragMove(1, at(1, 80), 0, 112), FULL); out.dragCopy = await refused(() => arrDragCopy(1, at(1, 80), 0, 112), FULL); out.same = same();
    // the engine's word over the page's own count: five effects asked for at once, the fifth refused
    { const fx = effectKinds()[0]; out.fifth = await (async () => { const n = PAGE_LOG.length, it = browserItems("AUDIO FX").find((q) => q.fxk === fx[1]); if (flash) flash.text = ""; for (let i = 0; i < 5; i++) it.load(0); await till(() => /FOUR EFFECTS/.test(heard())); await wait(400); const l = PAGE_LOG.slice(n).join("\n"); return tr(0).ins.every((q) => q) && (l.match(/ADDED /g) || []).length === 4 && / THAT TRACK HAS FOUR EFFECTS, WHICH IS ALL IT HOLDS\./.test(l) ? true : l; })(); }
    ui.rows = rows0; setArrange(false); projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["named", "box9", "kept9", "undo9", "boxEmpty", "stillEmpty", "new9", "cleared", "arrows", "scene", "boxOwn", "keptOwn", "newOwn", "bakeOwn", "wordOwn", "layNames", "retNamed", "full", "split", "dup", "still", "drag", "dragCopy", "same", "fifth"];
    out.ok = want.every((q) => out[q] === true); out.not = want.filter((q) => out[q] !== true).join();
    window.fdSelfTest.names813Result = out; console.log("SIXTEEN NAMES, AND NO WORD OF WHAT WAS REFUSED page check", JSON.stringify(out));
    return out;
  },
  // Play from the top (docs/M0-AUDIT.md 567): Shift and Space, or Shift and a click on Play: bar 1 with no loop, the loop's start with one, from a
  // stop and while it plays; a plain Space goes on from where it stopped. -> fdSelfTest.top567Result
  top567: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", at = () => S.state[9] * 16 + S.state[12] * 16;
    const key = (shiftKey) => dispatchEvent(new KeyboardEvent("keydown", { key: " ", shiftKey, bubbles: true })), near = (a) => at() >= a && at() < a + 12;
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    send("w_arrloop", 0, 0); send("w_arrseek", 6); await wait(300);
    key(true); await wait(500); out.start = S.state[0] > 0 && near(0) && heard() === "PLAYING FROM THE START.";
    send("w_arrseek", 6); await wait(300); out.moved = near(96); key(true); await wait(400); out.startPlaying = S.state[0] > 0 && near(0);
    send("w_arrloop", 3, 2); await wait(200); key(true); await wait(400); out.loop = near(48) && heard() === "PLAYING FROM THE LOOP'S START, BAR 4.";
    key(false); await wait(400); out.stops = !(S.state[0] > 0); send("w_arrseek", 4); await wait(300); key(false); await wait(400); out.goesOn = S.state[0] > 0 && near(64);
    send("w_play", 0); await wait(300); mouse = { x: -1, y: -1 }; draw(performance.now()); const b = hits.find((h) => (h.tip || "").startsWith("Play. Space. With Shift"));
    if (b) { const was = mods.shift; mods.shift = true; b.click(); mods.shift = was; await wait(400); } out.button = !!b && S.state[0] > 0 && near(48);
    // the playhead with the clock stopped: where it was stopped or put, to the sixteenth, not at its bar's start (568): a click on the ruler at GRID 1/16, then at BAR
    send("w_play", 0); send("w_arrloop", 0, 0); await wait(300); const bop = ui.bopen; ui.bopen = false; setArrange(true); arrX = 0; ui.abwd = 96; send("w_arrgrid", 4, 3); await wait(400);
    const frame1 = () => { draw(performance.now()); }, ruler = () => hits.find((h) => /Click to move the playhead here/.test(h.tip || "")); mouse = { x: TOPX + TLW + 30, y: SY + LSH + 4 }; frame1();
    const clickAt = async (p) => { const r = ruler(); if (r) r.click({ x: TOPX + TLW + Math.round(p * BWD / 16) + 1, y: r.y + 2 }); await wait(400); mouse = { x: -1, y: -1 }; frame1(); const g = Math.round(at()); mouse = { x: TOPX + TLW + 30, y: SY + LSH + 4 }; frame1(); return g; };
    const lineAt = (p) => { mouse = { x: -1, y: -1 }; frame1(); const d = window.fdSelfTest.dot(TOPX + TLW + Math.round(p * BWD / 16), ARY[7] + 4), e = [1, 3, 5].map((i) => parseInt(HEADC.slice(i, i + 2), 16)); const ok = Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; mouse = { x: TOPX + TLW + 30, y: SY + LSH + 4 }; frame1(); return ok; };
    out.grid16 = (await clickAt(22)) === 22 && lineAt(22) && !lineAt(16); send("w_arrgrid", 0, 3); await wait(300); out.gridBar = (await clickAt(22)) === 16 && lineAt(16);
    send("w_arrseek16", 5); await wait(300); key(false); await wait(600); key(false); await wait(400); out.stopsWhere = !(S.state[0] > 0) && Math.round(at()) > 5 && Math.round(at()) < 16;
    ui.bopen = bop;
    send("w_play", 0); send("w_arrloop", 0, 0); send("w_arrseek", 0); await wait(300);
    out.ok = ["start", "moved", "startPlaying", "loop", "stops", "goesOn", "button", "grid16", "gridBar", "stopsWhere"].every((q) => out[q]);
    window.fdSelfTest.top567Result = out; console.log("PLAY FROM THE TOP page check", JSON.stringify(out));
    return out;
  },
  // A sound let go on an audio track lands where it is let go (docs/M0-AUDIT.md 565): an empty slot a new clip, a clip its sound changed and the
  // chosen one left alone; on the timeline a clip as long as the sound, from the grid's line, one undo; on an item the sound its clip
  // plays; the same sound again takes no second place; a file from this computer the same. -> fdSelfTest.drop565Result
  drop565: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const ev = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const t = 6, cl = (c) => clipOf(model, t, c), it = () => arrParse()[t], snd = () => model.tracks[t].sounds || [], landed = async () => { for (let i = 0; i < 60 && proj.layWaits.length; i++) await wait(100); await wait(150); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    const arrX0 = arrX, arrY0 = proj.arrY, hear0 = ui.hear; ui.hear = false;
    setArrange(false); mixView = false; rowTop = 0; ui.bopen = true; bcat = "SAMPLES"; bplace = 0; bscroll = 0; send("w_tracktype", t, 3); send("w_arrback"); await wait(500); select(t, 0); await wait(200); frame1();
    const row = (n) => hits.filter((h) => h.drag && h.x < BWID && /, sample[,. ]/.test(h.tip || ""))[n];      // (the starter sounds' rows)
    const pull = async (n, x, y, look) => { mouse = { x: -1, y: -1 }; frame1(); const r = row(n); if (!r) return ""; const rx = r.x + 30, ry = r.y + 4; ev("pointermove", rx, ry); ev("pointerdown", rx, ry); for (let i = 1; i <= 4; i++) { ev("pointermove", rx + (x - rx) * i / 4, ry + (y - ry) * i / 4); frame1(); } const nm = (carry && carry.label) || ""; if (look) look(); ev("pointerup", x, y); await landed(); return nm; };
    const till = async (f) => { for (let i = 0; i < 60 && !f(); i++) await wait(100); frame1(); return !!f(); };      // (as long as the engine takes, up to 6 s)
    const sx = TOPX + t * CW + 40, sy = (k) => rowY(k) + 5;
    // the session: an empty slot, though the first is chosen; then a clip that has a sound, another chosen
    const a = await pull(0, sx, sy(2));
    out.newClip = !!a && !!cl(2).au && !cl(0).au && sel.t === t && sel.c === 2 && heard().startsWith(a + " IS A NEW CLIP IN SLOT 3 OF "); const len2 = cl(2).len;
    select(t, 5); await wait(100); const b = await pull(1, sx, sy(2));
    out.changed = !!b && b !== a && !!cl(2).au && !cl(5).au && sel.c === 2 && heard().startsWith("LOADED " + b + " INTO CLIP 3 OF "); out.ownLength = cl(2).au[2] >= 1 && cl(2).au[2] * (cl(2).len - 1) < cl(2).len * 1.02;      // (the sound's own length, not fitted to bars: 571)
    const au2 = cl(2).au && cl(2).au[0]; send("w_undo", 0); await till(() => cl(2).au && snd()[cl(2).au[0] - 1] === "builtin:0"); out.undoSlot = !!au2 && !!cl(2).au && cl(2).len === len2;
    // the timeline: from the grid's line, as long as the sound, its speed its own; one undo
    setArrange(true); arrX = 0; proj.arrY = 0; send("w_arrgrid", 0, 2); await wait(400); frame1(); frame1();
    const n0 = snd().filter(Boolean).length, gx = TOPX + TLW, ax = (p) => gx + Math.round(p * BWD / 16), ay = () => ARY[t] + 6, grid = agrid();
    let mark = false; const c1 = await pull(0, ax(grid * 2) + 3, ay(), () => { const d = window.fdSelfTest.dot(ax(grid * 2), ARY[t] + 4); mark = d[0] > 200 && d[1] > 200; });
    const i1 = it().find((q) => q.at === grid * 2), secs = i1 && i1.len * 15 / S.state[1];
    out.mark = mark; out.laid = c1 === a && it().length === 1 && !!i1 && i1.own && cl(i1.clip).au && cl(i1.clip).len === i1.len && cl(i1.clip).au[2] >= 1 && cl(i1.clip).au[2] * (i1.len - 1) < i1.len + 0.02 * i1.len; out.saidLine = heard().startsWith(a + " IS ON THE TIMELINE OF ") && heard().includes(" AT BAR ");
    out.itemChosen = !!proj.selArr && proj.selArr.t === t && proj.selArr.at === grid * 2 && secs > 0;
    send("w_undo", 0); out.undoLine = await till(() => it().length === 0); send("w_undo", 1); out.redoLine = await till(() => it().length === 1);
    const c2 = await pull(0, ax(grid * 6) + 3, ay()); out.samePlace = c2 === a && it().length === 2 && snd().filter(Boolean).length === n0;
    // on an item: the sound its clip plays changes, the item stays
    const len1 = i1 && i1.len, c3 = i1 ? await pull(1, ax(grid * 2) + 2, ay()) : ""; const i2 = it().find((q) => q.at === grid * 2);
    out.onItem = c3 === b && it().length === 2 && !!i2 && i2.len === len1 && i2.clip === i1.clip && heard().includes(" IS WHAT ") && cl(i2.clip).au[0] !== cl(it().find((q) => q.at === grid * 6).clip).au[0];
    // a file from this computer, let go on the timeline: 1.1 seconds at its own speed
    const N = Math.round(44100 * 1.1), w = new DataView(new ArrayBuffer(44 + N * 2)), str = (o, q) => [...q].forEach((ch, i) => w.setUint8(o + i, ch.charCodeAt(0)));
    str(0, "RIFF"); w.setUint32(4, 36 + N * 2, true); str(8, "WAVEfmt "); w.setUint32(16, 16, true); w.setUint16(20, 1, true); w.setUint16(22, 1, true); w.setUint32(24, 44100, true); w.setUint32(28, 88200, true); w.setUint16(32, 2, true); w.setUint16(34, 16, true); str(36, "data"); w.setUint32(40, N * 2, true);
    for (let i = 0; i < N; i++) w.setInt16(44 + i * 2, 9000 * Math.sin(i / 20), true);
    const dt = new DataTransfer(); dt.items.add(new File([w.buffer], "drop565.wav", { type: "audio/wav" }));
    { const r = cv.getBoundingClientRect(), x = ax(grid * 9) + 3, y = ay(), de = new DragEvent("drop", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, bubbles: true, cancelable: true, dataTransfer: dt }); cv.dispatchEvent(de); }
    await till(() => it().some((q) => q.at === grid * 9)); await landed(); const i3 = it().find((q) => q.at === grid * 9), n16 = 1.1 * S.state[1] / 15;
    out.file = !!i3 && i3.len === Math.ceil(n16 - 0.02) && Math.abs(cl(i3.clip).au[2] - i3.len / n16) < 0.01 && cl(i3.clip).name === "DROP565";
    arrX = arrX0; proj.arrY = arrY0; ui.hear = hear0;
    out.ok = ["newClip", "changed", "ownLength", "undoSlot", "mark", "laid", "saidLine", "itemChosen", "undoLine", "redoLine", "samePlace", "onItem", "file"].every((k) => out[k]);
    if (!out.ok) out.seen = { a, b, c1, c2, c3, len2, items: it(), sounds: snd().filter(Boolean).length, said: heard(), waits: proj.layWaits.length };
    window.fdSelfTest.drop565Result = out; console.log("A SOUND LET GO ON AN AUDIO TRACK page check", JSON.stringify(out));
    return out;
  },
  // What the session view shows of who plays (docs/M0-AUDIT.md 564): a clip its session plays has a white edge, with the clock stopped
  // too, a return's as a track's; one the arranger plays has a blue one, its block as at rest; a column that follows its arrangement has
  // a grey name, whole grey when it is the chosen one, in the session and not in MIX. -> fdSelfTest.sess564Result
  sess564: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => { mouse = { x: -1, y: -1 }; draw(performance.now()); };
    const hex = (c) => (c[0] === "#" ? [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)) : c.match(/\d+/g).map(Number)), is = (x, y, c) => { const d = window.fdSelfTest.dot(x, y), e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const t = 1, o = 4;                                 // a track, and one not looked at that stays chosen
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.strips = true; setArrange(false); mixView = false; rowTop = 0; await wait(200);
    newClip(t, 0); send("w_toggle", t, 0, 0, 60); selectStrip(0, 0); await wait(300); send("w_slock", 0, 2, 16, 1, 0.7); await wait(300);
    select(o, 3); send("w_arrback"); await wait(500); frame1();
    // the slot's edge at its upper side, and its block just under the edge; the column's name, any dot of it; its header's block
    const X = (c) => TOPX + c * CW, edge = (c, col) => is(X(c) + 30, rowY(0) + 1, col), block = (c, col) => is(X(c) + CW - 7, rowY(0) + ROW - 4, col);
    const name = (c, col) => { for (let x = X(c) + 4; x < X(c) + 50; x++) for (let y = SY + 3; y < SY + 11; y++) if (is(x, y, col)) return true; return false; }, head = (c, col) => is(X(c) + 2, SY + 2, col);
    const A = 8, cA = SCOL[0], ct = tcol(t), slot = (re) => hits.find((q) => re.test(q.tip || "")), hd = (nm) => hits.find((q) => (q.tip || "").startsWith(nm));
    const tipT = () => slot(new RegExp("^" + (slotName(t, 0) || "Clip 1").replace(/[^A-Za-z0-9 ]/g, ".") + " of " + trackName(t) + "\\. The arranger is playing it\\. Click to choose it")), tipA = () => slot(/, its locks\. The arranger is playing it\. Click to choose it/);
    // every row follows its arrangement: grey names, and nothing shown as about to play
    out.grey = name(t, DIM) && !name(t, ct) && name(A, DIM) && !name(A, cA) && head(o, DIM) && head(t, OFF);
    out.headTip = /^Track 2 .*\. It plays the arrangement: launch a clip or a scene and it plays its session\. Double-click/.test((hd("Track 2 ") || {}).tip || "") && (hd(SNAME[0] + ": ") || { tip: "" }).tip.includes(". It plays the arrangement: launch a clip");
    out.restArr = !edge(t, INK) && !edge(t, ARRC) && !edge(A, INK) && !edge(A, ARRC);
    // the arranger plays both: blue, the block as at rest, the button still a way to launch it
    for (let q = 0; q < 9; q++) if (q === 8 || (tr(q).used & 1)) send("w_arrlay", q, 0, 64, 0); send("w_arrseek", 0); await wait(300); send("w_play", 1); await wait(600); frame1();
    out.blue = edge(t, ARRC) && edge(A, ARRC) && follows(t) && follows(8) && tr(t).clip === 0 && stripSt(0).clip === 0;
    out.blueRest = !block(t, ct) && !block(A, cA); out.blueTip = !!tipT() && !!tipA();
    const scene = () => { const h = hits.find((q) => (q.tip || "").startsWith("Launch scene 1")); return !!h && is(h.x + 3, h.y + 4, ACC.ok); };
    out.noScene = [0, 1, 2, 3, 4, 5, 6, 7].every((q) => !(tr(q).used & 1) || tr(q).clip === 0) && !scene();      // (every clip of scene 1 played by the arranger: no scene was launched)
    select(t, 0); await wait(100); frame1(); out.blueChosen = is(X(t) + 30, rowY(0), INK) && edge(t, ARRC) && head(t, DIM); select(o, 3);
    mixView = true; await wait(100); frame1(); out.mixOwn = name(t, ct) && !name(t, DIM); mixView = false; await wait(100);
    send("w_play", 0); await wait(400); frame1(); out.stopArr = !edge(t, ARRC) && !edge(t, INK) && !edge(A, ARRC) && !edge(A, INK);
    // launched in the session: white, the names in their colours; with the clock stopped the same, the return's as the track's
    send("w_play", 1); await wait(300); send("w_launch", t, 0); send("w_sclip", 0, 0, 0, 0); await wait(600); frame1();
    const white = () => edge(t, INK) && edge(A, INK) && block(t, ct) && block(A, cA) && name(t, ct) && name(A, cA) && !tipT() && !tipA();
    for (let i = 0; i < 20 && !(tr(t).clip === 0 && tr(t).queued < 0 && stripSt(0).queued < 0); i++) { await wait(200); } frame1();
    out.white = !follows(t) && !follows(8) && white();
    send("w_play", 0); await wait(400); frame1(); out.whiteStopped = !(S.state[0] > 0) && white();
    // .. and the return's own stop, with the clock stopped: it will not start with the others, as a track's
    const sb = slot(/^Stop .*'s clip: it will not start with the others$/); out.stopTip = !!sb; if (sb) { sb.click(); await wait(400); frame1(); } out.stopped = !edge(A, INK) && stripSt(0).clip < 0 && edge(t, INK);
    send("w_scene", 0); await wait(500); frame1(); out.scene = scene();      // (launched: lit)
    out.ok = ["grey", "headTip", "restArr", "blue", "blueRest", "blueTip", "noScene", "scene", "blueChosen", "mixOwn", "stopArr", "white", "whiteStopped", "stopTip", "stopped"].every((k) => out[k]);
    window.fdSelfTest.sess564Result = out; console.log("WHO PLAYS, IN THE SESSION page check", JSON.stringify(out));
    return out;
  },
  // What plays, Live's way (docs/M0-AUDIT.md 527): switching between SESSION, ARRANGE and MIX sends no ARR_MODE and changes
  // nothing heard; a stop launched on a track takes it to its session, its name DIM in the arranger, said once while the arranger
  // is shown; BACK TO ARRANGEMENT lit with its count in its tip; clicked, every track back, said, dark again. -> fdSelfTest.back527Result
  back527: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const hex = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), near = (d, c) => { const e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const ox0 = () => (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x;      // (the arranger is drawn right of the browser)
    const dimIn = (t) => { mouse = { x: W - 2, y: H - 2 }; frame1(); const y = ARY[t] + ((ARH - 8) >> 1), o = ox0(); for (let x = o + 16; x < o + 52; x++) for (let yy = y; yy < y + 7; yy++) if (near(window.fdSelfTest.dot(x, yy), DIM)) return true; return false; };
    if (showMaster) { showMaster = false; strip = -1; }
    const [p, q] = [0, 1, 2, 3, 4, 5, 6, 7].filter((t) => t !== sel.t && !rowLanes(t).some((l) => l.show));      // (two tracks not chosen: a chosen one's row is filled with its colour)
    send("w_arrback"); setArrange(false); await wait(500); frame1();
    out.allStart = afol() === AFOL_ALL;
    const sw = () => hits.find((q) => /^(Every track plays the arrangement|\d+ TRACKS PLAY THEIR SESSION\. Click: every track plays the arrangement again)$/.test(q.tip || ""));
    send("w_launch", p, -1); await wait(500);      // a stop launched on track 2, in the session view
    out.trackOff = !follows(p) && follows(q);
    setArrange(true); await wait(400); frame1(); setArrange(false); mixView = true; await wait(300); setArrange(true); await wait(400); frame1();
    out.viewsNoMode = !follows(p) && follows(q) && afol() === (AFOL_ALL & ~(1 << p));      // (no ARR_MODE sent: an old page's would have put it back)
    out.dim = dimIn(p) && !dimIn(q);
    const s1 = sw(); out.lit = !!s1 && s1.tip === "1 TRACKS PLAY THEIR SESSION. Click: every track plays the arrangement again" && near(window.fdSelfTest.dot(s1.x + 1, s1.y + 1), HEADC);
    flash = { text: "", until: 0 }; send("w_launch", q, -1); await wait(600); frame1();
    out.said = heard() === trackName(q) + " PLAYS ITS SESSION. BACK TO ARRANGEMENT TAKES IT BACK.";
    const s2 = sw(); out.count2 = !!s2 && s2.tip.startsWith("2 TRACKS PLAY THEIR SESSION.");
    if (s2) { s2.click(); await wait(500); frame1(); }
    const s3 = sw(); out.back = afol() === AFOL_ALL && heard() === "EVERY TRACK PLAYS THE ARRANGEMENT AGAIN." && !!s3 && s3.tip === "Every track plays the arrangement" && near(window.fdSelfTest.dot(s3.x + 1, s3.y + 1), OFF) && !dimIn(p);
    out.ok = out.allStart && out.trackOff && out.viewsNoMode && out.dim && out.lit && out.said && out.count2 && out.back;
    window.fdSelfTest.back527Result = out; console.log("WHAT PLAYS page check", JSON.stringify(out));
    return out;
  },
  // Lanes of any value, added and taken away by hand (docs/M0-AUDIT.md 528): with none shown, the lanes list begins with ADD A LANE;
  // its list has the mixer's values and the devices' lockable ones under each device's name; one chosen is a lane, shown, named by
  // device and value, said; the first lane's + opens the list, its tip; a click in the lane puts a point in the value's own units;
  // DELETE THE LANE takes it out, said, one undo back; a value's right-click begins with ADD AN AUTOMATION LANE (SHOW ITS ..
  // when it has one), which shows it in ARRANGE; a lane 300 dots tall; the wheel over the track list scrolls the rows. -> fdSelfTest.lanes528Result
  lanes528: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const cmdK = (k) => dispatchEvent(new KeyboardEvent("keydown", { key: k, metaKey: MAC, ctrlKey: !MAC, bubbles: true }));
    const nextMenu = async () => { await wait(20); frame1(); return menu; };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, arrX0 = arrX, arrY0 = proj.arrY; select(t, 0); ui.bopen = false; ui.abwd = 24; setArrange(true); send("w_arrgrid", 4, -1); await wait(400); arrX = 0; proj.arrY = 0; frame1();
    for (const L of rowLanes(t)) if (L.show) send("w_arrview", t, 1, L.param, 0, L.n);
    await wait(400); frame1();
    arrLanesList(t, 200, 200); const first = menu && menu.items[0]; out.addFirst = !!first && first.label === "ADD A LANE" && first.tip === "Add an automation lane to " + names[t];
    menu = null; if (first) first.pick(); const m1 = await nextMenu();
    const labels = m1 ? m1.items.filter((r) => !r.sep).map((r) => r.label) : [];
    const devs = arrLaneDevs(t).map((d) => laneDev({ dev: d, type: laneType(d) }).toUpperCase());
    out.list = !!m1 && m1.title === "ADD A LANE" && labels.includes("PAN") && devs.length > 0 && labels.includes(devs[0]);
    const dr = m1 && m1.items.find((r) => r.label === devs[0]); menu = null; if (dr) dr.pick(); const m2 = await nextMenu();
    const vr = m2 && m2.items[0], d0 = arrLaneDevs(t)[0], y0 = laneType(d0), q0 = y0 && y0.params.find((q) => q.lock && String(q.name || q.label).toUpperCase() === (vr && vr.label));
    menu = null; if (vr) vr.pick(); await wait(500); frame1();
    const vname = devs[0] + " " + (vr && vr.label), n0 = q0 ? laneOf(t, d0.id >>> 0, q0.id) : -1;
    out.added = n0 >= 0 && alaneAt(t, n0).show && laneName(t, n0) === vname && heard() === vname + " OF " + names[t].toUpperCase() + " HAS A LANE ON THE TIMELINE.";
    const plus = hits.find((q) => q.tip === "Add an automation lane to " + names[t] && q.click);
    out.plus = !!plus; if (plus) { plus.click(); const m3 = await nextMenu(); out.plusOpens = !!m3 && m3.title === "ADD A LANE"; menu = null; }
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0;
    const lh = hits.find((q) => q.click && q.menu && (q.tip || "").startsWith(vname + " of " + names[t] + " on the timeline:"));
    if (lh) { const lx = gx + Math.round(32 * BWD / 16); ev("pointermove", lx, lh.y + 3); ev("pointerdown", lx, lh.y + 3); ev("pointerup", lx, lh.y + 3); await wait(500); frame1(); }
    const pt = lanePts(t, n0).find((p) => p[0] === 32);
    out.point = !!pt && !!q0 && (q0.kind === 0 ? pt[1] >= 0 && pt[1] <= 1 : pt[1] >= q0.min && pt[1] <= q0.max) && heard() === vname + " " + laneWords(q0, pt[1]) + " AT BAR 3.";
    // its height, and the scroll
    send("w_arrview", t, 2, 0, 300, n0); await wait(400); frame1();
    out.tall = alaneAt(t, n0).h === 300 && arrLanes(t).some((l) => l.id === n0 && l.h === 300);
    const top = SY + LSH + HEAD, r0 = ARY[0], wr = cv.getBoundingClientRect();
    ev("pointermove", ox0 + 40, top + 30); cv.dispatchEvent(new WheelEvent("wheel", { clientX: wr.left + (ox0 + 40.5) * wr.width / FW, clientY: wr.top + (top + 30.5) * wr.height / H, deltaY: 120, bubbles: true, cancelable: true })); frame1();
    out.scrolled = proj.arrY > 0 && ARY[0] < r0;
    proj.arrY = 0; frame1();
    // DELETE THE LANE, and undo
    const del = arrLaneRows(t, n0).find((r) => r.label === "DELETE THE LANE");
    out.delTip = !!del && del.tip === "Take out this lane and every point in it";
    const nl = rowLanes(t).length; if (del) del.pick(); await wait(500); frame1();
    out.deleted = rowLanes(t).length === nl - 1 && laneOf(t, d0.id >>> 0, q0 ? q0.id : -1) < 0 && heard() === "THE " + vname + " LANE OF " + names[t].toUpperCase() + " IS TAKEN OUT.";
    cmdK("z"); await wait(600); frame1();
    out.undone = !!q0 && laneOf(t, d0.id >>> 0, q0.id) >= 0 && lanePts(t, laneOf(t, d0.id >>> 0, q0.id)).length === 1;
    // a value's right-click
    setArrange(false); select(t, 0); ui.tab = 0; await wait(300); frame1();
    const kd = devAt(t, 2), ky = laneType(kd), kq = ky && ky.params.find((q) => q.lock && laneOf(t, kd.id >>> 0, q.id) < 0), kp = kq && { ...kq, v: 0.5 };      // (the instrument's first lockable value with no lane: its knob's right-click, as pmenu opens it)
    if (kp) modWithMenu(2, kp, { x: 300, y: 300 });
    const r1 = menu && menu.items[0]; out.rightAdd = !!r1 && r1.label === "ADD AN AUTOMATION LANE";
    menu = null; if (r1) r1.pick(); await wait(500); frame1();
    out.rightShown = !!kp && arrange && laneOf(t, kd.id >>> 0, kp.id) >= 0;
    if (kp) { setArrange(false); await wait(200); modWithMenu(2, kp, { x: 300, y: 300 }); }
    out.rightShow = !!menu && menu.items[0].label === "SHOW ITS AUTOMATION LANE"; menu = null;
    arrX = arrX0; proj.arrY = arrY0;
    out.ok = out.addFirst && out.list && out.added && out.plus && out.plusOpens && out.point && out.tall && out.scrolled && out.delTip && out.deleted && out.undone && out.rightAdd && out.rightShown && out.rightShow;
    window.fdSelfTest.lanes528Result = out; console.log("LANES OF ANY VALUE page check", JSON.stringify(out));
    return out;
  },
  // Knob moves into the lanes, by Touch (docs/M0-AUDIT.md 529): the switch beside KNOB MOVES, into the clips at first, its tip; clicked,
  // into the lanes, said, the project's; with Record on and the clock running, a knob of a track that follows its arrangement pressed,
  // turned and let go writes points into that value's lane (made for it), and no lock into the clip; clicked again, into the clips, said. -> fdSelfTest.rec529Result
  rec529: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const sw = () => hits.find((q) => q.tip === "Knob moves go into the playing clip as locks" || q.tip === "Knob moves go into the timeline's lanes");
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1; select(t, 0); setArrange(false); ui.tab = 0; ui.arm = true; send("w_arrback"); await wait(400); frame1();
    const s0 = sw(); out.startClips = !model.rlanes && !!s0 && s0.tip === "Knob moves go into the playing clip as locks";
    if (s0) s0.click(); await wait(400); frame1();
    const s1 = sw(); out.intoLanes = !!model.rlanes && heard() === "KNOB MOVES ARE WRITTEN INTO THE LANES." && !!s1 && s1.tip === "Knob moves go into the timeline's lanes";
    const kh = hits.find((q) => q.par && q.pdv === 2 && q.drag && q.par.lock && q.par.kind === 0);
    const inst = instOf(t, 2) >>> 0, id = kh ? kh.par.id : -1, locks0 = (clipOf(model, t, sel.c).locks || []).length, n0 = laneOf(t, inst, id);
    out.knob = !!kh && n0 < 0;
    send("w_rec", 1); send("w_play", 1); await wait(600);
    if (kh) { const x = kh.x + (kh.w >> 1), y = kh.y + (kh.h >> 1); ev("pointermove", x, y); ev("pointerdown", x, y); for (let i = 1; i <= 12; i++) { await wait(80); ev("pointermove", x, y - i * 2); } await wait(300); ev("pointerup", x, y - 24); }
    await wait(400); send("w_play", 0); send("w_rec", 0); await wait(500); frame1();
    const n1 = laneOf(t, inst, id);
    out.written = n1 >= 0 && lanePts(t, n1).length > 0 && (clipOf(model, t, sel.c).locks || []).length === locks0;
    const s2 = sw(); if (s2) s2.click(); await wait(400); frame1();
    out.intoClips = !model.rlanes && heard() === "KNOB MOVES ARE WRITTEN INTO THE CLIPS.";
    out.ok = out.startClips && out.intoLanes && out.knob && out.written && out.intoClips;
    window.fdSelfTest.rec529Result = out; console.log("KNOB MOVES INTO THE LANES page check", JSON.stringify(out));
    return out;
  },
  // The pencil, the box and Delete (docs/M0-AUDIT.md 530): over a lane the pointer is a pencil while Cmd or Ctrl is held; such a drag puts a
  // point at the start of each grid step passed and takes out the points already in them, one undo for the stroke; a drag on an empty place
  // chooses the points in its box, Shift adding; Delete takes the chosen out, said, one undo back; a chosen point's right-click has DELETE
  // THE POINTS; the lane's tip says how. -> fdSelfTest.pen530Result
  pen530: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), up = (k, o = {}) => dispatchEvent(new KeyboardEvent("keyup", { key: k, bubbles: true, ...o }));
    const cm = MAC ? { metaKey: true } : { ctrlKey: true }, cmdK = (k) => key(k, cm);
    const drag = async (x0, y0, x1, y1, o = {}) => { ev("pointermove", x0, y0, o); ev("pointerdown", x0, y0, o); for (let i = 1; i <= 8; i++) { ev("pointermove", x0 + Math.round((x1 - x0) * i / 8), y0 + Math.round((y1 - y0) * i / 8), o); frame1(); } ev("pointerup", x1, y1, o); await wait(500); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    const t = 1, arrX0 = arrX; select(t, 0); ui.bopen = false; ui.abwd = 48; setArrange(true); send("w_arrgrid", 2, -1); await wait(300);
    send("w_arrview", t, 1, 0, 1); await wait(300); const n = laneOf(t, 0, 0);
    send("w_arrview", t, 2, 0, 60, n); send("w_arrlane", t, 0, 0, 17, 0.2, n); send("w_arrlane", t, 0, 0, 18, 0.3, n); await wait(500); arrX = 0; frame1(); frame1();
    const pos = () => lanePts(t, n).map((q) => q[0]).join();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, bx = (p) => gx + Math.round(p * BWD / 16) - Math.round(arrX);
    const lh = () => hits.find((q) => q.click && q.menu && (q.tip || "").startsWith("LEVEL of " + names[t] + " on the timeline:"));
    const L0 = lh(); out.tip = !!L0 && L0.tip.endsWith(". " + (MAC ? "Cmd or Ctrl" : "Ctrl") + " and a drag draws; a drag on an empty place chooses points; Delete takes out the chosen");
    const ly = L0 ? L0.y + (L0.h >> 1) : 0;
    key(MAC ? "Meta" : "Control", cm); frame1(); out.pencil = !!lh() && lh().cursor === PENCIL; up(MAC ? "Meta" : "Control");
    // a stroke over bar 2's four beats
    await drag(bx(16) + 2, ly, bx(31) + 2, ly, cm);
    out.drawn = pos() === "16,20,24,28";
    cmdK("z"); await wait(700); frame1();
    out.strokeUndo = pos() === "17,18";
    // the box, and Shift
    for (const p of [40, 44, 48]) send("w_arrlane", t, 0, 0, p, 0.5, n); await wait(500); frame1();
    const y0 = lh().y + 1, y1 = lh().y + lh().h - 2;
    await drag(bx(38), y0, bx(46), y1);
    out.box = !!proj.selPts && proj.selPts.pos.size === 2 && proj.selPts.pos.has(40) && proj.selPts.pos.has(44) && lastPick === "points";
    await drag(bx(46), y0, bx(50), y1, { shiftKey: true });
    out.shiftAdds = !!proj.selPts && proj.selPts.pos.size === 3 && proj.selPts.pos.has(48);
    arrPointMenu(t, n, 44); out.menuRow = !!menu && menu.items[0].label === "DELETE THE POINTS"; menu = null;
    key("Delete"); await wait(500); frame1();
    out.deleted = pos() === "17,18" && heard() === "3 POINTS OF LEVEL ARE TAKEN OUT." && !proj.selPts;
    cmdK("z"); await wait(700); frame1();
    out.deleteUndo = pos() === "17,18,40,44,48";
    arrX = arrX0;
    out.ok = out.tip && out.pencil && out.drawn && out.strokeUndo && out.box && out.shiftAdds && out.menuRow && out.deleted && out.deleteUndo;
    window.fdSelfTest.pen530Result = out; console.log("THE PENCIL AND THE BOX page check", JSON.stringify(out));
    return out;
  },
  // The loop's marks by step or by bar, following the clip editor's zoom (docs/BETA19-SPEC.md 4, answer 2; docs/M0-AUDIT.md 541): on a clip of
  // three pages, a step drawn 8 dots wide or wider: the start dragged to step 5 is sent as CLIP_LOOP (the loop from step 5, its end kept), its
  // tip and words in steps; one Cmd+Z takes it back. A step under 8 dots wide: the start lands on the bar line nearest, the end too; with
  // Shift, by step. A loop that starts mid-page (lo) is drawn and read where it starts: the end dragged by bar keeps it, and lands on a bar
  // line after it. -> fdSelfTest.loop541Result
  loop541: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), mid = (h) => stPress(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const ev = (type, x, y, shift = false) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, shiftKey: shift })); };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; ui.bopen = false; ui.cw = null;
    draw(performance.now()); draw(performance.now());
    const t = 1, used = () => tr(t).used | madeOf(t), k = [...Array(8).keys()].find((q) => q > 0 && !(used() >> q & 1));
    const span = () => { const q = clipOf(model, t, k); return [q.la | 0, q.lo | 0, q.len | 0, q.pages | 0].join(); };
    const btn = (re) => { frame1(); return hits.find((h) => h.y >= TABY && re.test(h.tip || "")); };
    const sl = { x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) };
    stPress(sl.x, sl.y); stPress(sl.x, sl.y); await wait(500); frame1();
    const plus = async () => { const h = btn(/^A page longer/); if (h) mid(h); await wait(350); };
    await plus(); await plus(); out.three = span() === "0,0,48,3";
    const xOf = (st) => { frame1(); return loopGeo.ox + loopGeo.gx + Math.round((st - loopGeo.sx + 0.3) * loopGeo.cw); };      // (a point a third of a step past step st's line)
    const dragTo = async (h, x, shift = false) => { const x0 = h.x + (h.w >> 1), y = h.y + (h.h >> 1);
      ev("pointermove", x0, y, shift); ev("pointerdown", x0, y, shift); ev("pointermove", x0 + (x > x0 ? 3 : -3), y, shift); ev("pointermove", x, y, shift); ev("pointermove", x, y, shift); ev("pointerup", x, y, shift); await wait(400); frame1(); };
    const zoom = (c) => { ui.cw = c; rollX = 0; frame1(); return loopGeo.cw === c; };
    // zoomed in: a step 8 dots wide, the marks by step
    out.zoomIn = zoom(8);
    let sm = btn(/^The loop's start: step 1\. Drag it; with Shift, by single steps at any zoom$/);
    out.startTip = !!sm;
    if (sm) { await dragTo(sm, xOf(4)); out.step5 = span() === "0,4,44,3"; out.w5 = heard(); }
    out.tip5 = !!btn(/^The loop's start: step 5\. Drag it; with Shift, by single steps at any zoom$/) && !!btn(/^The loop's end: step 48\./);
    key("z", { metaKey: true }); await wait(500); frame1(); out.undo5 = span() === "0,0,48,3";
    let em = btn(/^The loop's end: step 48\./);
    if (em) { await dragTo(em, xOf(29)); out.end29 = span() === "0,0,29,3"; }
    key("z", { metaKey: true }); await wait(500); frame1();
    // zoomed out: a step 7 dots wide, the marks by bar; with Shift by step
    out.zoomOut = zoom(7);
    sm = btn(/^The loop's start: step 1\./);
    if (sm) { await dragTo(sm, xOf(18)); out.bar2 = span() === "1,0,32,3"; out.wBar = heard(); }
    em = btn(/^The loop's end: step 48\./);
    if (em) { await dragTo(em, xOf(29)); out.barEnd = span() === "1,0,16,3"; }
    key("z", { metaKey: true }); await wait(400); key("z", { metaKey: true }); await wait(500); frame1(); out.undoBars = span() === "0,0,48,3";
    sm = btn(/^The loop's start: step 1\./);
    if (sm) { await dragTo(sm, xOf(18), true); out.shiftStep = span() === "1,2,30,3"; }
    key("z", { metaKey: true }); await wait(500); frame1();
    // a loop from a step mid-page: drawn where it starts; its end by bar lands on a bar line after it, the start kept
    send("w_cliploop", t, k, 20, 8); await wait(400); frame1();
    out.midRead = span() === "1,4,8,3" && !!btn(/^The loop's start: step 21\./) && !!btn(/^The loop's end: step 28\./);
    em = btn(/^The loop's end: step 28\./);
    if (em) { await dragTo(em, xOf(22)); out.midEnd = span() === "1,4,12,3"; out.wMid = heard(); }
    send("w_clipop", t, k, 0); await wait(400);     // (the test's clip emptied; the run puts the project back)
    out.ok = out.three && out.zoomIn && out.startTip && out.step5 && /^LOOP: STEPS 5 TO 48\./.test(out.w5) && out.tip5 && out.undo5 && out.end29
      && out.zoomOut && out.bar2 && /^LOOP: PAGES 2 TO 3\./.test(out.wBar) && out.barEnd && out.undoBars && out.shiftStep && out.midRead && out.midEnd && /^LOOP: STEPS 21 TO 32\./.test(out.wMid);
    window.fdSelfTest.loop541Result = out; console.log("THE LOOP BY STEP OR BAR page check", JSON.stringify(out));
    return out;
  },
  // The right-click list between the loop's marks on the clip editor's ruler (docs/BETA19-SPEC.md 5, answer 3; docs/M0-AUDIT.md 542): on a clip of
  // three pages with notes on steps 3, 21 and 41 and its loop steps 17 to 32, a right-click on the ruler outside the loop opens nothing; inside it,
  // the list titled with the clip and the track, its two rows and their tips. THE LOOP INTO A NEW CLIP: the next empty slot after the clip's
  // holds the loop (its note on step 5, a page long), is chosen and not played, said; the source as it was. CROP TO THE LOOP: the clip is its
  // loop, said; again, the engine's refusal said; one undo brings the rest back. Every slot of the track used: the row says so and sends
  // nothing. -> fdSelfTest.menu542Result
  menu542: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, heard = () => (flash && flash.text) || "", frame1 = () => draw(performance.now());
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o }));
    const rclick = (x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new MouseEvent("contextmenu", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 2, bubbles: true })); frame1(); };
    const pick = (l) => { const q = menu && menu.items.find((r) => r.label === l); menu = null; if (q) q.pick(); return !!q; };
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); ui.tab = 0; ui.bopen = false; ui.cw = 8;
    frame1(); frame1();
    const t = 1, used = () => tr(t).used | madeOf(t), k = [...Array(8).keys()].find((q) => q > 0 && !(used() >> q & 1));
    const shape = (c) => { const q = clipOf(model, t, c); return [q.la | 0, q.lo | 0, q.len | 0, q.pages | 0].join() + ":" + (q.notes || []).map((n) => n[0]).join(); };
    const sl = { x: t * CW + TOPX + (CW >> 1) + 6, y: rowY(k) + (ROW >> 1) };
    stPress(sl.x, sl.y); stPress(sl.x, sl.y); await wait(500);
    send("w_clipspan", t, k, 0, 48, 3); await wait(300);
    for (const s of [2, 20, 40]) send("w_toggle", t, k, s, 60);
    send("w_cliploop", t, k, 16, 16); await wait(500); frame1(); rollX = 0; frame1();
    out.made = shape(k) === "1,0,16,3:2,20,40";
    const ruler = hits.find((h) => h.y >= TABY && /^Drag up or down to zoom, sideways to move along/.test(h.tip || "") && h.menu);
    const xAt = (st) => loopGeo.ox + loopGeo.gx + Math.round((st - loopGeo.sx + 0.5) * loopGeo.cw), ry = ruler ? ruler.y + (ruler.h >> 1) : 0;
    out.ruler = !!ruler;
    if (ruler) {
      rclick(xAt(5), ry); out.outsideNone = !menu; menu = null;
      rclick(xAt(20), ry);
      const cn = clipName(t, k).toUpperCase(), tn = trackName(t).toUpperCase();
      out.title = !!menu && menu.title === cn + " OF " + tn;
      out.rows = !!menu && menu.items.map((q) => q.label).join("|") === "CROP TO THE LOOP|THE LOOP INTO A NEW CLIP";
      out.tips = !!menu && menu.items[0].tip === "Keep only what is in the loop, the loop now the whole clip. Undo brings back the rest"
        && menu.items[1].tip === "A new clip in the next empty slot of this track, holding what is in the loop. This clip stays as it is";
      // the loop into a new clip: the next empty slot after this clip's
      let k2 = -1; for (let i = 1; i < 16 && k2 < 0; i++) if (!(tr(t).used >> ((k + i) % 16) & 1)) k2 = (k + i) % 16;
      pick("THE LOOP INTO A NEW CLIP"); await wait(700); frame1();
      out.newClip = k2 >= 0 && (tr(t).used >> k2 & 1) === 1 && shape(k2) === "0,0,16,1:4";
      out.newChosen = sel.t === t && sel.c === k2 && tr(t).clip !== k2;
      out.wNew = heard(); out.newSaid = out.wNew === "THE LOOP OF " + cn + " IS NOW CLIP " + (k2 + 1) + " OF " + tn + ".";
      out.sourceKept = shape(k) === "1,0,16,3:2,20,40";
      // crop: from the source's list
      select(t, k); await wait(300); frame1(); rollX = 0; frame1();
      rclick(xAt(20), ry); pick("CROP TO THE LOOP"); await wait(700); frame1();
      out.cropped = shape(k) === "0,0,16,1:4"; out.wCrop = heard(); out.cropSaid = out.wCrop === cn + " OF " + tn + " CROPPED TO ITS LOOP.";
      flash = { text: "", until: 0 }; frame1(); rclick(xAt(5), ry); pick("CROP TO THE LOOP"); await wait(700); frame1();
      out.wAgain = heard(); out.again = out.wAgain === "THAT CLIP IS ITS LOOP ALREADY: THERE IS NOTHING TO CROP." && shape(k) === "0,0,16,1:4";
      key("z", { metaKey: true }); await wait(700); frame1(); out.undo = shape(k) === "1,0,16,3:2,20,40";
      // every slot used: the row says so and sends nothing
      rclick(xAt(20), ry); const o = 16 + t * 20 + 5, u0 = S.state[o], s0 = sentId, sel0 = { ...sel };
      S.state[o] = 0xffff; pick("THE LOOP INTO A NEW CLIP"); S.state[o] = u0;
      out.full = sentId === s0 && heard() === "NO EMPTY SLOT ON " + tn + ": DELETE A CLIP FIRST" && sel.c === sel0.c;
    }
    out.ok = out.made && out.ruler && out.outsideNone && out.title && out.rows && out.tips && out.newClip && out.newChosen && out.newSaid && out.sourceKept
      && out.cropped && out.cropSaid && out.again && out.undo && out.full;
    window.fdSelfTest.menu542Result = out; console.log("THE LOOP'S LIST page check", JSON.stringify(out));
    return out;
  },
  // Zoomed in until one bar fills the timeline (docs/M0-AUDIT.md 556): past 96, + goes there and - back to 96, the project keeping
  // its step 3; down the rows a line at every 4th bar, from 48 dots a bar at every bar, from 96 at every beat, from 192 at every
  // sixteenth; from 128 the ruler's beats numbered; and with a bar the width of the view, the playhead out of sight turns the page to
  // put it at the view's left eighth, the view then still until it leaves again. -> fdSelfTest.zoom556Result
  zoom556: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const click = async (x, y) => { ev("pointermove", x, y); ev("pointerdown", x, y); ev("pointerup", x, y); await wait(300); frame1(); };
    const hex = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), is = (x, y, c) => { const d = window.fdSelfTest.dot(x, y), e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const arrX0 = arrX;
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 96; setArrange(true); send("w_arrgrid", 0, 3); send("w_arrloop16", 0, 0); await wait(500); arrX = 0; frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, gw = arrGW, zb = (w) => hits.find((q) => (q.tip || "").startsWith(w));
    // the buttons past 96
    let b = zb("Zoom in: a bar"); out.plusTip = !!b && b.tip === "Zoom in: a bar " + gw + " dots wide (now 96)"; if (b) await click(b.x + 3, b.y + 3);
    out.plusFull = gw > 96 && BWD === gw && ui.abwd === gw && zoomI() === 3 && heard() === "A BAR IS " + gw + " DOTS WIDE.";
    b = zb("Zoom in: a bar"); const h0 = flash; if (b) await click(b.x + 3, b.y + 3); out.plusEnd = BWD === gw && flash === h0;
    b = zb("Zoom out: a bar"); out.minusTip = !!b && b.tip === "Zoom out: a bar 96 dots wide (now " + gw + ")"; if (b) await click(b.x + 3, b.y + 3); out.minus96 = BWD === 96 && zoomI() === 3;
    // the lines down the rows, read on a row with nothing on it
    const row = [...Array(ANR).keys()].find((t) => !arrParse()[t].length && ARY[t] + ARH < TABY), y = ARY[row] + 3;
    const line = (bw, p, c) => { ui.abwd = bw; arrX = 0; mouse = { x: W + ox0 - 2, y: H - 2 }; frame1(); return is(gx + Math.round(p * bw / 16), y, c); };
    const B = fade(GREY, 0.5), X = fade(GREY, 0.25);      // (a beat's line, a sixteenth's)
    out.at47 = line(47, 64, GREY) && line(47, 16, PAPER); out.at48 = line(48, 16, GREY) && line(48, 4, PAPER);
    out.at95 = line(95, 4, PAPER); out.at96 = line(96, 4, B) && line(96, 16, GREY) && line(96, 1, PAPER);
    out.at191 = line(191, 1, PAPER) && line(191, 4, B); out.at192 = line(192, 1, X) && line(192, 15, X) && line(192, 4, B) && line(192, 16, GREY);
    const label = (bw) => { ui.abwd = bw; arrX = 0; frame1(); const x = gx + Math.round(4 * bw / 16) + 3; for (let i = 0; i < 12; i++) for (let j = 2; j < 10; j++) if (is(x + i, SY + LSH + j, DIM)) return true; return false; };
    out.beatWords = label(128) && !label(127);
    // the follow: one bar fills the view
    ui.abwd = gw; arrX = 0; frame1(); send("w_arrseek16", 64); await wait(200); send("w_play", 1); await wait(400); arrX = 0; frame1();
    const px = () => (S.state[9] + S.state[12]) * BWD - arrX;
    out.turned = Math.abs(px() - gw / 8) < 2; const x1 = arrX, p1 = px(); await wait(300); frame1();
    out.still = arrX === x1 && px() > p1 + 8;
    let turns = 0, last = arrX, seen = true; const t1 = performance.now();
    while (performance.now() - t1 < 4000) { await wait(40); frame1(); if (arrX !== last) { turns++; last = arrX; } const q = px(); if (q < 0 || q >= gw) seen = false; }
    out.turns = turns; out.pages = turns >= 1 && turns <= 4 && seen;
    send("w_play", 0); await wait(300); arrX = arrX0;
    out.ok = out.plusTip && out.plusFull && out.plusEnd && out.minusTip && out.minus96 && out.at47 && out.at48 && out.at95 && out.at96 && out.at191 && out.at192 && out.beatWords && out.turned && out.still && out.pages;
    window.fdSelfTest.zoom556Result = out; console.log("A BAR THE WIDTH OF THE VIEW page check", JSON.stringify(out));
    return out;
  },
  // The arranger panned both ways, and its wheel (docs/M0-AUDIT.md 557): the middle button dragged over the timeline and over the
  // track list, and two fingers over each, move time and the rows together; over the ruler the middle button still zooms; a plain
  // wheel over the timeline scrolls the rows, by fractions too, with Shift or sideways time, with Cmd or Ctrl it zooms; the
  // playhead's follow waits while two fingers or the middle button hold the view; another project begins at the top of the rows.
  // -> fdSelfTest.pan557Result
  pan557: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const mid = { button: 1, buttons: 4 }, wheel = (x, y, dx, dy, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new WheelEvent("wheel", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, deltaX: dx, deltaY: dy, bubbles: true, cancelable: true, ...o })); frame1(); };
    const fin = (id, type, x, y) => ev(type, x, y, { pointerId: id, pointerType: "touch", isPrimary: id === 11 });
    const arrX0 = arrX, arrY0 = proj.arrY, t = 1, from = (x = 300, y = 120) => { arrX = x; proj.arrY = y; frame1(); };
    const moved = (dx, dy) => Math.round(arrX) === 300 + dx && Math.round(proj.arrY) === 120 + dy;
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 96; setArrange(true); send("w_arrview", t, 0, 0); send("w_arrview", t, 1, 0, 1); await wait(400);
    send("w_arrview", t, 2, 0, 432, laneOf(t, 0, 0)); await wait(400); frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, X = gx + 200, Y = SY + LSH + HEAD + 100, TX = ox0 + 30, ry = SY + LSH + 5;
    from(); out.tall = moved(0, 0);
    // the middle button
    const drag2 = (x, y, dx, dy) => { ev("pointermove", x, y, mid); ev("pointerdown", x, y, mid); for (let i = 1; i <= 4; i++) { ev("pointermove", x + dx * i / 4, y + dy * i / 4, mid); frame1(); } };
    const up = (x, y) => { ev("pointerup", x, y, { button: 1, buttons: 0 }); frame1(); };
    drag2(X, Y, -40, -24); out.midTimeline = moved(40, 24); up(X - 40, Y - 24);
    from(); drag2(TX, Y, 40, 24); out.midList = moved(-40, -24); up(TX + 40, Y + 24);
    from(); drag2(X, ry, 0, -20); out.midRuler = BWD > 96 && Math.round(proj.arrY) === 120; up(X, ry - 20); await wait(300); ui.abwd = 96; send("w_arrgrid", -1, 3); await wait(200);
    // two fingers
    const two2 = (x, y, dx, dy) => { fin(11, "pointerdown", x - 10, y); fin(12, "pointerdown", x + 10, y); for (let i = 1; i <= 4; i++) { fin(11, "pointermove", x - 10 + dx * i / 4, y + dy * i / 4); fin(12, "pointermove", x + 10 + dx * i / 4, y + dy * i / 4); frame1(); } };
    const lift = (x, y) => { fin(11, "pointerup", x - 10, y); fin(12, "pointerup", x + 10, y); frame1(); };
    from(); two2(X, Y, -40, -24); out.twoTimeline = moved(40, 24); lift(X - 40, Y - 24);
    from(); two2(TX, Y, 40, -24); out.twoList = moved(-40, 24); lift(TX + 40, Y - 24); out.twoDone = two === null && zoom.z === 1;
    // the wheel
    from(); wheel(X, Y, 0, 60); out.wheelRows = moved(0, 30);
    from(); for (let i = 0; i < 8; i++) wheel(X, Y, 0, 1); out.wheelSmall = moved(0, 4);
    from(); wheel(X, Y, 0, 60, { shiftKey: true }); out.wheelShift = moved(30, 0);
    from(); wheel(X, Y, 60, 2); out.wheelSide = moved(30, 0);
    from(); wheel(TX, Y, 0, 60); out.wheelList = moved(0, 30);
    from(); wheel(X, Y, 0, -60, MAC ? { metaKey: true } : { ctrlKey: true }); out.wheelZoom = BWD > 96 && Math.round(proj.arrY) === 120; await wait(450); ui.abwd = 96;
    // the follow waits: the playhead out of sight to the left, the view held
    send("w_arrloop16", 0, 0); send("w_arrseek16", 0); await wait(200); send("w_play", 1); await wait(300);
    from(600); const px = () => (S.state[9] + S.state[12]) * BWD - arrX; out.follows = px() >= 0;
    two2(X, Y, -600, 0); await wait(200); frame1(); out.twoHolds = px() < 0; lift(X - 600, Y); frame1(); out.twoBack = px() >= 0;
    drag2(X, Y, -600, 0); await wait(200); frame1(); out.midHolds = px() < 0; up(X - 600, Y); out.midBack = px() >= 0;
    send("w_play", 0); await wait(300);
    from(); projectGone(); out.topAgain = proj.arrY === 0;
    arrX = arrX0; proj.arrY = arrY0;
    out.ok = ["tall", "midTimeline", "midList", "midRuler", "twoTimeline", "twoList", "twoDone", "wheelRows", "wheelSmall", "wheelShift", "wheelSide", "wheelList", "wheelZoom", "follows", "twoHolds", "twoBack", "midHolds", "midBack", "topAgain"].every((k) => out[k]);
    window.fdSelfTest.pan557Result = out; console.log("THE ARRANGER PANNED BOTH WAYS page check", JSON.stringify(out));
    return out;
  },
  // The tracks' colours, the Move's eight (docs/M0-AUDIT.md 558): each track's row in the arranger numbered in its colour, the chosen
  // one's filled with it; the chosen track's header in the session filled with it. -> fdSelfTest.colour558Result
  colour558: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), hex = (d) => "#" + d.map((v) => v.toString(16).padStart(2, "0")).join("");
    const want = ["#ff6e14", "#ffaa00", "#ffe61e", "#96eb28", "#1edcbe", "#3caaff", "#8282ff", "#b45aff"], arrY0 = proj.arrY, dot = (x, y) => hex(window.fdSelfTest.dot(x, y));
    if (showMaster) { showMaster = false; strip = -1; }
    ui.bopen = false; setArrange(true); proj.arrY = 0; await wait(300); frame1();
    const ox = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x;
    out.rows = []; out.heads = [];
    for (let t = 0; t < 8; t++) {
      select((t + 1) % 8, 0); mouse = { x: -1, y: -1 }; frame1(); const a = dot(ox + 3, ARY[t] + ((ARH - 8) >> 1));
      select(t, 0); frame1(); out.rows.push(a === want[t] && dot(ox + 1, ARY[t] + 1) === want[t]);
    }
    setArrange(false); for (let t = 0; t < 8; t++) send("w_launch", t, -1); await wait(500);      // (on their sessions: grey while they follow the arrangement, 564)
    for (let t = 0; t < 8; t++) { select(t, 0); mouse = { x: -1, y: -1 }; frame1(); out.heads.push(dot(ox + t * CW + 8, SY + 2) === want[t]); }
    send("w_arrback"); await wait(300);
    proj.arrY = arrY0;
    out.ok = out.rows.every((v) => v) && out.heads.every((v) => v);
    window.fdSelfTest.colour558Result = out; console.log("THE TRACKS' COLOURS page check", JSON.stringify(out));
    return out;
  },
  // A track's own colour (docs/M0-AUDIT.md 559): the list on its name, in the session and in the arranger, has COLOUR after RENAME; its
  // swatches DEFAULT, then the eight, four a row, each named on hover, the one in use marked; one chosen colours the track
  // everywhere, said, a step of undo each; DEFAULT gives its own back. -> fdSelfTest.colour559Result
  colour559: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const hex = (d) => "#" + d.map((v) => v.toString(16).padStart(2, "0")).join(""), dot = (x, y) => hex(window.fdSelfTest.dot(x, y)), t = 1, arrY0 = proj.arrY;
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const click = async (x, y) => { ev("pointermove", x, y); ev("pointerdown", x, y); ev("pointerup", x, y); await wait(500); frame1(); };
    const rclick = (x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new MouseEvent("contextmenu", { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 2, bubbles: true, cancelable: true })); frame1(); };
    const names9 = ["DEFAULT", "ORANGE", "AMBER", "YELLOW", "CHARTREUSE", "TURQUOISE", "SKY", "PERIWINKLE", "PURPLE"], nm = () => trackName(t);
    const sws = () => hits.filter((q) => names9.includes(q.tip) && q.click);      // (the list is drawn over all: its hits)
    const open = async (x, y) => { rclick(x, y); const i = menu ? menu.items.findIndex((q) => q.label === "COLOUR") : -1, it = i >= 0 ? menu.items[i] : null; out.row = i === 1 && it.tip === "Give this track another colour"; if (it) { menu = null; it.pick(); await wait(50); frame1(); } return sws(); };
    const marks = () => menu.items.flatMap((q) => q.sw).filter((q) => q.on).map((q) => q.name).join();
    if (showMaster) { showMaster = false; strip = -1; }
    ui.bopen = false; setArrange(false); mixView = false; select(t, 0); await wait(300); frame1();
    const ox = OX, hx = TOPX + t * CW + 30, hy = SY + 5;
    let s = await open(hx, hy);
    out.nine = s.map((q) => q.tip).join() === names9.join(); out.fours = s.length === 9 && new Set(s.map((q) => q.y)).size === 3 && s[0].y === s[3].y && s[4].y === s[7].y;
    out.shown = s.length === 9 && dot(s[6].x + 3, s[6].y + 3) === PAL[5] && dot(s[0].x + 3, s[0].y + 3) === PAL[t]; out.markDefault = marks() === "DEFAULT";
    if (s[6]) await click(s[6].x + 6, s[6].y + 6);
    out.sky = !menu && model.tracks[t].col === 5 && tcol(t) === PAL[5] && heard() === nm() + " IS NOW SKY.";
    send("w_launch", t, -1); await wait(400); mouse = { x: -1, y: -1 }; frame1(); out.header = dot(TOPX + t * CW + 8, SY + 2) === PAL[5]; send("w_arrback"); await wait(400);      // (on its session: grey while it follows its arrangement, 564)
    // the arranger's row: the same list
    setArrange(true); proj.arrY = 0; await wait(300); frame1(); const ax = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x;
    mouse = { x: -1, y: -1 }; frame1(); out.arrRow = dot(ax + 1, ARY[t] + 1) === PAL[5];
    s = await open(ax + 25, ARY[t] + 6); out.markOne = s.length === 9 && marks() === "SKY"; if (s[8]) await click(s[8].x + 6, s[8].y + 6);
    out.purple = model.tracks[t].col === 7 && heard() === nm() + " IS NOW PURPLE.";
    const undo = async () => { send("w_undo", 0); await wait(500); frame1(); };
    await undo(); out.undoOne = model.tracks[t].col === 5; await undo(); out.undoTwo = model.tracks[t].col === undefined && tcol(t) === PAL[t];
    send("w_trackcol", t, 5); await wait(400); s = await open(ax + 25, ARY[t] + 6); if (s[0]) await click(s[0].x + 6, s[0].y + 6);
    out.back = model.tracks[t].col === undefined && heard() === nm() + " IS NOW AMBER.";
    proj.arrY = arrY0;
    out.ok = ["row", "nine", "fours", "shown", "markDefault", "sky", "header", "arrRow", "markOne", "purple", "undoOne", "undoTwo", "back"].every((k) => out[k]);
    window.fdSelfTest.colour559Result = out; console.log("A TRACK'S OWN COLOUR page check", JSON.stringify(out));
    return out;
  },
  // Taller rows that show their clips' notes (docs/M0-AUDIT.md 560): a row's lower edge dragged makes it that tall, the others as they
  // were, kept with the project; a double click makes it small again, said; the same on a return's row. From 40 dots an item has its
  // notes under its name: the clip's loop repeated from the item's offset, pitch up, its lowest note at the foot and its highest at
  // the top, an octave at least; a kit's, a row a pad that has notes. Below 40, and for a strip's clip, the tint as before. A handle
  // scrolled out of the room is not over the ruler. -> fdSelfTest.tall560Result
  tall560: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), heard = () => (flash && flash.text) || "";
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true, ...o })); };
    const hex = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), is = (x, y, c) => { const d = window.fdSelfTest.dot(x, y), e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const arrX0 = arrX, arrY0 = proj.arrY, t = 1, base = 512, ah = (q) => (rowTl(q) && rowTl(q).ah) | 0;
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 96; setArrange(true); proj.arrY = 0; send("w_arrgrid", 0, 3); await wait(400); frame1(); frame1();
    const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0, small = ARH, off0 = () => { mouse = { x: -1, y: -1 }; frame1(); };
    const edgeOf = (q) => hits.filter((h) => (h.tip || "").startsWith(rowName(q) + " is ") && h.cursor === "ns-resize").pop();
    const pull = async (q, to) => { off0(); const h = edgeOf(q), dy = to - arrRowH(q), y = h.y + 1; ev("pointermove", ox0 + 40, y); ev("pointerdown", ox0 + 40, y); for (let i = 1; i <= 4; i++) { ev("pointermove", ox0 + 40, y + Math.round(dy * i / 4)); frame1(); } ev("pointerup", ox0 + 40, y + dy); await wait(400); off0(); };
    // the handle
    off0(); const e0 = edgeOf(t); out.tip = !!e0 && e0.tip === rowName(t) + " is " + small + " dots tall. Drag its lower edge for its height, up to 432; double-click for small";
    const y3 = ARY[3]; await pull(t, 80); out.tall = ah(t) === 80 && arrRowH(t) === 80 && ARH === small && ARY[3] - y3 === 80 - small && arrRowH(2) === small;
    // a clip of three notes over two bars, laid from its ninth step for three bars
    const k = [...Array(16).keys()].find((q) => q > 0 && !((tr(t).used | madeOf(t)) >> q & 1));
    newClip(t, k); await wait(300); send("w_clipspan", t, k, 0, 32, 2); await wait(200);
    for (const [s, p] of [[0, 48], [4, 60], [16, 72]]) send("w_toggle", t, k, s, p);
    send("w_arrlay", t, base, 48, k, 8); await wait(500); frame1(); arrX = base * 6 - 60; off0();
    const X = (p) => gx + Math.round(p * 6) - Math.round(arrX) + 2, Y = (d) => ARY[t] + 13 + d, c = tcol(t), ph = 80 - 17, col = (p) => { const l = []; for (let d = 0; d < ph; d++) if (is(X(p), Y(d), c)) l.push(d); return l.join(); };
    out.high = col(520) === "0,1" && col(552) === "0,1"; out.low = col(536) === (ph - 2) + "," + (ph - 1); out.mid = col(540) === "30,31"; out.none = col(508) === "" && col(512) === "" && col(528) === "";
    send("w_cliploop", t, k, 16, 16); await wait(500); off0(); out.loop = col(520) === "30,31,32" && col(536) === col(520) && col(552) === col(520) && col(540) === "";      // (its second bar alone; one pitch: an octave, the note in the middle)
    send("w_cliploop", t, k, 0, 32); await wait(300);
    await pull(t, 39); out.under40 = arrRowH(t) === 39 && !is(X(536), Y(39 - 17 - 2), c) && !is(X(536), Y(39 - 17 - 1), c);
    { off0(); const h = edgeOf(t); for (let i = 0; i < 2; i++) { ev("pointermove", ox0 + 40, h.y + 1); ev("pointerdown", ox0 + 40, h.y + 1); ev("pointerup", ox0 + 40, h.y + 1); } await wait(400); off0(); out.small = ah(t) === 0 && arrRowH(t) === small && heard() === rowName(t).toUpperCase() + " IS SMALL AGAIN."; }
    // a kit's: a row a pad that has notes
    const kt = [...Array(8).keys()].find((q) => tr(q).type === 2), kc = kt === undefined ? -1 : [...Array(16).keys()].find((q) => new Set(clipOf(model, kt, q).notes.map((n) => n[2])).size > 1);
    if (kc >= 0) {
      send("w_arrlay", kt, base, 16, kc, 0); send("w_arrview", kt, 3, 0, 100); await wait(500); off0();
      const pads = new Set(clipOf(model, kt, kc).notes.filter((n) => n[0] < 16).map((n) => n[2])).size, kn = new Set(clipOf(model, kt, kc).notes.map((n) => n[2])).size; let runs = 0, was = false;
      for (let d = 0; d < 83; d++) { let any = false; for (let x = X(base) + 1; x < X(base + 16) - 6; x++) if (is(x, ARY[kt] + 13 + d, tcol(kt))) { any = true; break; } if (any && !was) runs++; was = any; }
      out.kit = pads === kn ? runs === kn : runs > 0 && runs <= kn; send("w_arrview", kt, 3, 0, 0); await wait(300);
    }
    // a return's row: its height, its tint
    const r0 = ah(8); send("w_arrview", 8, 3, 0, 60); await wait(400); off0(); out.strip = r0 === 0 && arrRowH(8) === 60 && arrMini(8, { clip: 0 }) === false; send("w_arrview", 8, 3, 0, 0); await wait(300);
    // scrolled away: no handle over the ruler
    send("w_arrview", 0, 3, 0, 432); await wait(400); proj.arrY = 425; off0(); const top = SY + LSH + HEAD; out.clear = hits.filter((h) => h.cursor === "ns-resize" && h.x < gx && / dots tall\. Drag its lower edge/.test(h.tip || "")).every((h) => h.y >= top && h.y + h.h <= TABY);
    arrX = arrX0; proj.arrY = arrY0;
    out.ok = ["tip", "tall", "high", "low", "mid", "none", "loop", "under40", "small", "kit", "strip", "clear"].every((q) => out[q]);
    window.fdSelfTest.tall560Result = out; console.log("TALL ROWS AND THEIR NOTES page check", JSON.stringify(out));
    return out;
  },
  // An audio clip's sound in a tall row (docs/M0-AUDIT.md 561): its peaks, asked for once and kept; the stretch it plays over the
  // clip's length, again each round, from the item's offset; a part of the sound alone; backwards with REV; in FREE at its own
  // speed, then nothing; another sound in its place, asked for again. -> fdSelfTest.sound561Result
  sound561: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now());
    const hex = (c) => [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)), is = (x, y, c) => { const d = window.fdSelfTest.dot(x, y), e = hex(c); return Math.abs(d[0] - e[0]) + Math.abs(d[1] - e[1]) + Math.abs(d[2] - e[2]) < 12; };
    const arrX0 = arrX, arrY0 = proj.arrY, t = 7, base = 512, AH = 100, ph = AH - 17;
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    ui.bopen = false; ui.abwd = 96; setArrange(true); send("w_arrgrid", 0, 3); send("w_tracktype", t, 3, 0); await wait(500);
    const sound = (lv) => { const d = new Float32Array(44100); for (let i = 0; i < d.length; i++) d[i] = lv[Math.floor(i * 4 / d.length)] * (i % 8 < 4 ? 1 : -1); return d; };      // a second in four steps of loudness
    send("w_sample", t, 0, sound([0.8, 0.4, 0.2, 0]), "S561A", 1); send("w_audioclip", t, 0, 0, 0, 0); send("w_cliplen", t, 0, 16); await wait(500);
    send("w_arrlay", t, base, 32, 0, 0); send("w_arrview", t, 3, 0, AH); await wait(500); arrX = base * 6 - 60; proj.arrY = 1e6; mouse = { x: -1, y: -1 };
    const pm = node.port.postMessage; let asks = 0; node.port.postMessage = function (m, ...a) { if (m && m.peaks) asks++; return pm.call(this, m, ...a); };
    try {
      frame1(); await wait(400); frame1(); frame1();
      const ox0 = (hits.find((q) => /^The loop is (on|off)\./.test(q.tip || "")) || { x: OX }).x, gx = TLW + ox0;
      const tall = (p) => { const x = gx + Math.round((base + p) * 6) - Math.round(arrX); let n = 0; for (let d = 0; d < ph; d++) if (is(x, ARY[t] + 13 + d, tcol(t))) n++; return n; };
      const near = (p, lv) => Math.abs(tall(p) - Math.max(1, lv * ph)) <= 3, all = (l) => l.every(([p, lv]) => (lv === null ? tall(p) === 0 : near(p, lv)));
      out.seen = [2, 6, 10, 14].map(tall).join(); out.stretched = all([[2, 0.8], [6, 0.4], [10, 0.2], [14, 0], [18, 0.8], [22, 0.4], [30, 0]]);
      out.once = asks <= 1 && peaksKept.has(t + ":0"); const a0 = asks; for (let i = 0; i < 5; i++) frame1(); await wait(200); out.kept = asks === a0;
      send("w_audioclip", t, 0, 1, 0, 0.25); send("w_audioclip", t, 0, 2, 0, 0.75); await wait(400); frame1(); out.part = all([[4, 0.4], [12, 0.2], [20, 0.4]]);
      send("w_audioclip", t, 0, 1, 0, 0); send("w_audioclip", t, 0, 2, 0, 1); send("w_set", t, 2, 4, 1); await wait(400); frame1(); out.rev = all([[2, 0], [6, 0.2], [10, 0.4], [14, 0.8]]);
      send("w_set", t, 2, 4, 0); send("w_set", t, 2, 0, 2); await wait(400); frame1();
      const sec = 44100 / 44100 / (15 / S.state[1]); out.free = all([[sec * 0.125, 0.8], [sec * 0.375, 0.4], [sec * 0.625, 0.2], [sec + 1, sec + 1 < 16 ? null : 0.8]]);
      send("w_set", t, 2, 0, 0); send("w_arredit", t, base, 2, base + 8); await wait(400); frame1(); out.offset = all([[10, 0.2], [14, 0], [18, 0.8]]);      // (its start dragged in: what is heard at every bar stays)
      const a1 = asks; send("w_sample", t, 0, sound([0.2, 0.2, 0.8, 0.8]), "S561B", 1); await wait(500); frame1(); await wait(400); frame1(); out.again = asks > a1 && all([[18, 0.2], [26, 0.8]]);
      send("w_arrview", t, 3, 0, 30); await wait(300); frame1(); out.low = arrRowH(t) === Math.max(30, ARH) && tall(18) === 0;
    } finally { delete node.port.postMessage; }
    arrX = arrX0; proj.arrY = arrY0;
    out.ok = ["stretched", "once", "kept", "part", "rev", "free", "offset", "again", "low"].every((q) => out[q]);
    window.fdSelfTest.sound561Result = out; console.log("THE SOUND IN A TALL ROW page check", JSON.stringify(out));
    return out;
  },
  strips: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, ...o })), heard = () => (flash && flash.text) || "";
    const sc = () => ((model.sclips || [])[0] || []).find((q) => q.i === sselOf(0)) || { notes: [], locks: [] }, t0 = sel.t, tName = trackName(t0);
    selectStrip(0); lockPick(4, false); out.chosenOnStrip = lockStep === 4;
    select(t0, sel.c); out.letGoToTrack = lockStep < 0 && lockSet.size === 0;
    lockPick(6, false); selectStrip(0); out.letGoToStrip = lockStep < 0 && lockSet.size === 0;
    focusKind = "clip"; key("Enter"); await wait(300); out.enter = heard(); key("Enter"); await wait(300);
    key("F2"); out.f2 = heard();
    key("r"); out.r = heard();
    key("r", { metaKey: true }); out.cmdR = heard(); out.trackName = trackName(t0) === tName;
    send("w_stepclear", -1, sselOf(0), 2); send("w_slock", 0, 2, 16, 1, 0.7); await wait(300);
    out.locked = sc().locks.some((l) => l[0] === 2);
    lockPick(2, false); unlockPar(16, { id: 1, label: "FEEDBACK", lock: 2 }); await wait(300);
    out.unlocked = !sc().locks.some((l) => l[0] === 2); lockNone();
    const rows = (m) => JSON.stringify(m ? m.items : []);
    select(1, 0); laneMenuAdd(0, 0, 1, 0); out.trackLanesNoMute = !!menu && !/"MUTE"|MIXER: MUTE|"label":"MUTE/.test(rows(menu)); out.trackLanesMixer = /MIXER/.test(rows(menu)); menu = null;
    { const mx = find(model.tracks[1].devices, "mix"), y2 = mx && CAT.byType.get(mx.type), L = y2 ? y2.params.filter((q) => q.lock).map((q) => q.label) : []; out.mixerLanes = L.join("|"); out.mixerNoMute = L.length > 0 && !L.some((l) => /MUTE/.test(l)); }
    { const L = laneDevs(-1), V = L.flatMap((d) => { const y2 = laneType(d); return y2 ? y2.params.filter((q) => q.lock).map((q) => y2.name + ": " + q.label) : []; });     // a return's lanes: by the track's own lane code (272)
      out.returnLanesNoMute = V.length > 0 && !V.some((v) => /MUTE/.test(v)); out.returnLanes = V.join("|").slice(0, 80); }
    {   // return A's CLIP tab (272): the track's drawClip on it, no note grid; its rate, length, direction, a lock in a lane and the lane's GLIDE, each by the
        // track's own calls, reach return A's clip and leave the track behind it as it was
      const frame1 = () => draw(performance.now()), A = sxT(0), MX = (0xFFFFFF00 >>> 0), was = JSON.stringify(model.tracks[t0].clips);
      select(t0, sel.c); selectStrip(0); ui.tab = 1; frame1();
      const k0 = sselOf(0);
      send("w_set", A, 1, 8, 3); send("w_cliplen", A, k0, 32); send("w_set", A, 1, 11, 2); send("w_mark", A, k0); send("w_lockput", A, k0, 0, MX, 0, 0.3); send("w_lanemode", A, k0, MX, 0, 3);
      await wait(500); frame1();
      const q = sclipOf(0, k0), ls = seqLanes(A, k0);
      out.clipRate = q.speed === 3; out.clipLen = q.len === 32; out.clipDir = q.dir === 2; out.clipLanes = ls.map((L) => L.type.name + ":" + L.q.label + ":" + L.mode).join("|");
      out.clipGlide = ls.some((L) => L.dev.role === "smix" && L.param === 0 && L.mode === 3);
      laneMenuAdd(0, 0, A, k0); out.clipAddMix = !!menu && /"MIX"/.test(rows(menu)); menu = null;
      // TOOLS (the rest of 272): ROT > moves return A's steps and their locks one step on; BAKE is refused in words; the
      // lower lanes offer only what a return's step has
      const lk0 = (sclipOf(0, k0).locks || []).filter((l) => l[0] === 0).length;
      send("w_tool", A, k0, 1, 60, 1); await wait(500); frame1();
      out.toolRot = lk0 > 0 && (sclipOf(0, k0).locks || []).filter((l) => l[0] === 1).length === lk0 && !(sclipOf(0, k0).locks || []).some((l) => l[0] === 0);
      ui.ctab = 1; frame1();
      bakeNo(A); out.bake = heard();                     // (BAKE's button is under the tools where the page is tall enough; its words)
      const l1 = hits.find((h) => /^Lane 1 shows/.test(h.tip || "")); menu = null; if (l1) l1.click();
      out.lowerLanes = menu ? menu.items.map((r) => r.label).join("|") : "";
      menu = null; ui.ctab = 0;
      // the slot menu and the launch settings (274): return A's slot has the track's rows; its clip copied onto return B's slot 4;
      // a return's clip is not pasted onto a track; MODE TOGGLE set by the track's call on its address
      clipMenu(A, k0); out.slotRows = menu ? menu.items.map((r) => r.label).join("|") : ""; menu = null;
      copyClip(A, k0); clipMenu(sxT(1), 3); const paste = menu && menu.items.find((r) => r.label === "PASTE HERE"); if (paste) paste.pick(); menu = null;
      await wait(500); out.pastedOnB = ((model.sclips || [])[1] || []).some((q) => q.i === 3 && (q.locks || []).length > 0);
      clipMenu(t0, 7); const p2 = menu && menu.items.find((r) => r.label === "PASTE HERE"); if (p2) p2.pick(); menu = null; out.noTrackPaste = heard();
      selectStrip(0); send("w_cliplaunch", A, k0, 0, 2); await wait(400); out.modeToggle = (sclipOf(0, k0).mode | 0) === 2; send("w_cliplaunch", A, k0, 0, 0);
      out.trackUnchanged = JSON.stringify(model.tracks[t0].clips) === was;
      // the column's menu (276): a return's rows, the master's; return A copied whole and pasted over return B by the track's rows;
      // a copied return is not offered on a track's menu; one undo brings B back
      const colRows = () => { const r = menu ? menu.items.map((q) => q.label).join("|") : ""; menu = null; return r; }, sxKinds = (s) => stripPlaces(s).map((q) => q.dev.type).join(",");
      trackMenu(A); out.colRowsA = colRows(); trackMenu(sxT(2)); out.colRowsM = colRows();
      const bWas = sxKinds(1); copyTrack(A); trackMenu(t0); out.colTrackNoPaste = !/PASTE OVER IT/.test(colRows());
      trackMenu(sxT(1)); const pb = menu && menu.items.find((q) => q.label === "PASTE OVER IT"); if (pb) pb.pick(); menu = null;
      await wait(500); out.colPasted = sxKinds(1) === sxKinds(0) && /IS NOW A COPY OF RETURN A/.test(heard());
      send("w_undo", 0); await wait(500); out.colUndone = sxKinds(1) === bWas; clipboard = null;
      // an effects rack (281): return A's saved by the page's own writer and loaded on return B by its LOAD A RACK row; undo; a track's LOAD A
      // RACK lists it, marked; a track with an effect has SAVE EFFECTS AS A RACK; the entry taken out of the library again
      { saveFxRack(A, "ST FX"); const k = library.kits.find((q) => fxRack(q) && q.name === "ST FX"); out.fxSaved = !!k && /SAVED YOUR EFFECTS RACK ST FX: 1 EFFECT/.test(heard());
        rackMenu(sxT(1), 0, 0); const row = menu && menu.items.find((r) => r.label === "ST FX  EFFECTS"); menu = null; if (row) { row.pick(); await wait(600); }
        out.fxOnB = !!row && sxKinds(1) === sxKinds(0) && /LOADED YOUR EFFECTS RACK ST FX ON RETURN B/.test(heard());
        send("w_undo", 0); await wait(500); out.fxUndone = sxKinds(1) === bWas;
        const t1 = [...Array(8).keys()].find((q) => fxCount(q) > 0);
        trackMenu(t0); out.fxTrackRows = colRows(); if (t1 !== undefined) { trackMenu(t1); out.fxTrackSave = /SAVE EFFECTS AS A RACK/.test(colRows()); } else out.fxTrackSave = "no track with an effect";
        rackMenu(t0, 0, 0); out.fxTrackList = !!menu && menu.items.some((r) => r.label === "ST FX  EFFECTS"); menu = null;
        library.kits = library.kits.filter((q) => q !== k); keepLibrary(); }
      // an effects rack is never a kit (BETA-18-REVIEW A3, A4; 286): a click with PREVIEW on is not heard on a kit track and leaves its
      // kept pad sounds; LOAD ON loads it on the return shown, or on the track shown, as an effects rack; no CONVERT asked; undo each
      { saveFxRack(A, "ST FXK"); const k = library.kits.find((q) => fxRack(q) && q.name === "ST FXK"), aKinds = sxKinds(0), hearWas = ui.hear;
        const tK = (q) => (model.tracks[q].devices || []).filter((d) => d.role === "ins").map((d) => d.type).join(",");
        const kt = [...Array(8).keys()].find((q) => tr(q).type === 2), st = [...Array(8).keys()].find((q) => tr(q).type === 0);
        if (k && kt !== undefined && st !== undefined) {
          const ktWas = tK(kt), stWas = tK(st), aWas = sxKinds(0), kept = () => [kt, st].every((q) => userSamples.has(q + ":0") || asideHas("ST KEPT"));     // (kept: under its pad, or set aside where no pad names it, 382)
          userSamples.set(kt + ":0", { t: kt, slot: 0, name: "ST KEPT", data: null }); userSamples.set(st + ":0", { t: st, slot: 0, name: "ST KEPT", data: null });
          select(kt, sel.c); const row = browserItems("RACKS").find((r) => r.fxr === k); out.fxrRowNoKit = !!row && !row.kit;
          keptMenu("kit", k); out.fxrMenuTitle = menu ? menu.title : ""; menu = null;
          ui.hear = true; if (row) { bsel = row.kind + row.label; await hearChoose(row, true); await wait(600); }
          out.fxrClick = !!row && !proj.kitTry && !kitHear && tK(kt) === ktWas && kept() && /DOUBLE-CLICK OR DRAG TO LOAD IT/.test(heard()); out.fxrClickSaid = heard().slice(0, 90);
          kitTryEnd(false);
          const loadOnRow = async () => { keptMenu("kit", k); const lo = menu && menu.items.find((r) => /^LOAD ON/.test(r.label)), l = lo ? lo.label : ""; menu = null; askBox = null; if (lo) { lo.pick(); await wait(700); } return l; };
          const bWas2 = sxKinds(1); selectStrip(1);
          out.fxrLoadOnB = await loadOnRow(); out.fxrOnReturn = sxKinds(1) === aKinds && bWas2 !== aKinds && sxKinds(0) === aWas && tK(kt) === ktWas && kept() && !askBox && /ON RETURN B/.test(heard());
          send("w_undo", 0); await wait(500); out.fxrReturnBack = sxKinds(1) === bWas2;
          select(st, sel.c); out.fxrLoadOnSynth = await loadOnRow(); out.fxrOnSynth = tK(st) !== stWas && tr(st).type === 0 && kept() && !askBox && /EFFECTS RACK ST FXK ON/.test(heard());
          send("w_undo", 0); await wait(500); out.fxrSynthBack = tK(st) === stWas;
          select(kt, sel.c); out.fxrLoadOnKit = await loadOnRow(); out.fxrOnKit = tK(kt) !== ktWas && tr(kt).type === 2 && kept() && !askBox && /EFFECTS RACK ST FXK ON/.test(heard());
          send("w_undo", 0); await wait(500); out.fxrKitBack = tK(kt) === ktWas;
          userSamples.delete(kt + ":0"); userSamples.delete(st + ":0"); asideDrop("ST KEPT"); ui.hear = hearWas; askBox = null;
        } else out.fxrClick = "no effects rack, kit track or synth track to test with";
        library.kits = library.kits.filter((q) => q !== k); keepLibrary(); }
      // Cmd+C and Cmd+V with a return shown act on the return, as its menus' COPY and PASTE rows do (BETA-18-REVIEW A5, 287); the track behind
      // it is never copied nor pasted over; a track's clip pasted on a return, and a return's on a track, refused in the slot menu's words
      { const cmdK = (k) => key(k, { metaKey: true }), clipsWas = () => JSON.stringify(model.tracks[t0].clips) + "/" + tr(t0).used, behind = clipsWas(), bWas = sxKinds(1);
        select(t0, sel.c); selectStrip(0); focusKind = "track"; clipboard = null; cmdK("c"); await wait(100);
        out.ccReturn = !!clipboard && clipboard.kind === "track" && clipboard.t === A; out.ccReturnSaid = heard().slice(0, 60);
        selectStrip(1); focusKind = "track"; cmdK("v"); await wait(600);
        out.cvReturn = sxKinds(1) === sxKinds(0) && /RETURN B IS NOW A COPY OF RETURN A/.test(heard()) && clipsWas() === behind; out.cvReturnSaid = heard().slice(0, 60);
        send("w_undo", 0); await wait(500); out.cvReturnBack = sxKinds(1) === bWas;
        send("w_slock", 0, 3, 16, 1, 0.4); await wait(300); const ka = sselOf(0);
        selectStrip(0); focusKind = "clip"; clipboard = null; cmdK("c"); await wait(100);
        out.ccClip = !!clipboard && clipboard.kind === "clip" && clipboard.t === A && clipboard.c === ka; out.ccClipSaid = heard().slice(0, 60);
        selectStrip(1, 5); await wait(300); focusKind = "clip"; cmdK("v"); await wait(500);
        out.cvClip = ((model.sclips || [])[1] || []).some((q) => q.i === 5 && q.locks.length > 0) && clipsWas() === behind; out.cvClipSaid = heard().slice(0, 60);
        send("w_undo", 0); await wait(400);
        select(t0, 6); focusKind = "clip"; cmdK("v"); await wait(300); out.cvClipOnTrack = heard().slice(0, 70); out.cvClipOnTrackNot = clipsWas() === behind;
        select(t0, 0); focusKind = "clip"; clipboard = null; cmdK("c"); await wait(100); selectStrip(0, 6); await wait(300); focusKind = "clip"; cmdK("v"); await wait(300);
        out.cvTrackClipOnReturn = heard().slice(0, 70); out.cvTrackClipOnReturnNot = clipsWas() === behind && !((model.sclips || [])[0] || []).some((q) => q.i === 6 && (q.notes.length || q.locks.length));
        selectStrip(2); focusKind = "track"; clipboard = null; cmdK("c"); await wait(100); out.ccMaster = !clipboard && /THE MASTER IS NOT COPIED WHOLE/.test(heard());
        selectStrip(0, ka); await wait(200); clipboard = null; select(t0, sel.c); }
      // a MIDI note in with a return shown and its step chosen writes into no clip (a return holds no notes); on a track it still goes in (BETA-18-REVIEW A6, 288)
      { const st = [...Array(8).keys()].find((q) => tr(q).type === 0) ?? t0, midiKey = (p) => { onMidi({ data: [0x90, p, 100], target: null }); onMidi({ data: [0x80, p, 0], target: null }); };
        const tc = () => JSON.stringify(model.tracks[st].clips), rc = () => JSON.stringify(((model.sclips || [])[0] || []).find((q) => q.i === sselOf(0)) || null);
        select(st, 0); const trWas = tc(), rWas = rc(); selectStrip(0); lockPick(4, false); midiKey(67); await wait(400);
        out.midiOnReturn = tc() === trWas && rc() === rWas; lockNone();
        select(st, 0); lockPick(4, false); midiKey(67); await wait(400); out.midiOnTrack = tc() !== trWas; lockNone();
        send("w_undo", 0); await wait(400); out.midiOnTrackBack = tc() === trWas; select(t0, sel.c); }
      // a return's state never outlives its view, and an action on a track's column goes to that track (BETA-18-REVIEW B11, B12, C9, C11, C12; 297)
      { const frame2 = () => draw(performance.now()), stp = (q) => JSON.stringify(model.tracks[q].clips), st = t0, trWas = stp(st), aWas = sxKinds(0);
        // B11: View > DEVICES with return A's step 5 chosen: a knob turned writes no lock on the track's step 5
        select(st, 0); selectStrip(0); frame2(); lockPick(4, false); stFxHead(0, 0);
        viewMenu(0); const dv = menu && menu.items.find((r) => r.label === "DEVICES"); menu = null; if (dv) dv.pick(); frame2();
        out.viewLeaves = !!dv && !showMaster && lockStep < 0 && lockSet.size === 0 && seldev === "";
        // C9: another clip of the same return chosen: the steps chosen in the first are let go
        selectStrip(0); frame2(); lockPick(3, false); selectStrip(0, (sselOf(0) + 1) % 8); await wait(300); out.clipLetGo = lockSet.size === 0 && lockStep < 0; selectStrip(0, 0); await wait(200);
        // C11: the SEQ row: the track's kept apart from the returns'
        select(st, 0); frame2(); ui.seqKind = 6; selectStrip(0); frame2(); const sxRow = seqKindOf(); select(st, 0); frame2();
        out.seqRowKept = ui.seqKind === 6 && SXK.includes(sxRow); selectStrip(0); frame2(); out.seqRowStore = ui.seqKind === 6; select(st, 0); frame2(); ui.seqKind = 0;
        // B12: with return A shown, PASTE OVER IT on the hidden track's own column, a copied effect: onto that track, not return A
        const fxWas = fxCount(st); selectStrip(0); stFxHead(0, 0); await copyDevice(); selectStrip(0); frame2();
        trackMenu(st); const po = menu && menu.items.find((r) => r.label === "PASTE OVER IT"); menu = null; if (po) po.pick(); await wait(500);
        out.pasteOnTrack = !!po && fxCount(st) === fxWas + 1 && sxKinds(0) === aWas; send("w_undo", 0); await wait(400); clipboard = null;
        // B12, C12: a browser drop: on the hidden track's own column, onto that track; on return B's column or the lane shown, onto that return;
        // anything not an audio effect on a return's column refused in words
        const fxRow = browserItems("AUDIO FX").find((r) => r.fxk), synRow = browserItems("INSTRUMENTS").find((r) => !r.head && !r.fxk && r.load);
        out.dropRows = !!fxRow + "/" + !!synRow;
        if (fxRow) { const bWas = sxKinds(1), d0 = fxCount(st);
          selectStrip(0); frame2(); browserDrop(fxRow, -1, 1); await wait(500); out.dropOnB = sxKinds(1) !== bWas && fxCount(st) === d0; send("w_undo", 0); await wait(400);
          selectStrip(0); frame2(); browserDrop(fxRow, st, -1); await wait(500); out.dropOnTrack = fxCount(st) === d0 + 1 && sxKinds(0) === aWas; send("w_undo", 0); await wait(400); }
        if (synRow) { const bWas = sxKinds(1); selectStrip(0); frame2(); browserDrop(synRow, -1, 1); await wait(300); out.dropRefused = sxKinds(1) === bWas && /HOLDS EFFECTS AND MODULATORS ONLY/.test(heard()); }
        out.trackSame = stp(st) === trWas; select(st, 0); }
      // a return's modulator saved as a preset: the return's, not the hidden track's (BETA-18-REVIEW B13, 298)
      { const st = t0; select(st, 0); const rd0 = (model.devices || []).find((x) => x.role === "smod" && x.at === 0), lfoT = (CAT.byType && [...CAT.byType.values()].find((y) => y.name === "LFO") || {}).type;
        send("w_mod", st, 1, -1, rd0 && rd0.type === lfoT ? 3 : 1); await wait(300);      // the track behind: a modulator of another kind than return A's first
        if (!rd0) { send("w_mod", 8, 1, -1, 3); await wait(300); }                        // return A: one, if it has none
        selectStrip(0); draw(performance.now()); savePresetAsk(96);
        nameIn.value = "ST MOD"; renameEnd(true); await wait(200);
        const pr = library.presets.find((q) => q.name === "ST MOD"); out.modPreset = pr ? pr.device : "none"; out.modPresetSaid = heard().slice(0, 60);
        const rd = (model.devices || []).find((x) => x.role === "smod" && x.at === 0), ry = rd && CAT.byType.get(rd.type);
        out.modPresetIsReturns = !!pr && !!ry && pr.device === ry.name && JSON.parse(pr.text).device.type === rd.type;
        const tm = (model.tracks[st].devices || []).find((x) => x.role === "mod" && x.at === 0); out.modDistinct = !tm || !rd || tm.type !== rd.type; out.modKinds = (tm ? tm.type : "-") + "/" + (rd ? rd.type : "-");
        library.presets = library.presets.filter((q) => q !== pr); keepLibrary(); send("w_undo", 0); await wait(300); send("w_undo", 0); await wait(300); select(st, 0); }
      // MODULATORS open while the lane owner changes, both ways, each with and without modulators: no frame faults (BETA-18-REVIEW C10, 302)
      { const sideWas = ui.side, fr = () => { draw(performance.now()); return drawFault; }; let f = "";
        ui.side = "mod"; select(t0, 0); send("w_mod", t0, 1, -1, 1); await wait(300); f = f || fr();
        selectStrip(1); f = f || fr(); f = f || fr(); select(t0, 0); f = f || fr(); f = f || fr();
        selectStrip(0); f = f || fr(); selectStrip(1); f = f || fr(); select(1, 0); f = f || fr(); selectStrip(0); f = f || fr(); select(t0, 0); f = f || fr();
        out.modsFrame = f === "" ? true : f.slice(0, 80); ui.side = sideWas; send("w_undo", 0); await wait(300); }
      // a name asked for near the right edge (282): the hidden field stays inside the window and the page does not scroll sideways
      { saveFxRackAsk(A); await wait(100); const rb = nameIn.getBoundingClientRect(); out.nameInWindow = rb.right <= innerWidth && scrollX === 0 && document.documentElement.scrollWidth <= innerWidth; renameEnd(false); }
      // the left bar's tabs, right-clicked (283, the owner): a track's opens the bar's rack list; a return's its effects-rack list
      { const t1 = [...Array(8).keys()].find((q) => fxCount(q) > 0) ?? t0, tabRows = (re) => { const h = hits.find((q) => re.test(q.tip || "") && q.menu); menu = null; if (h) h.menu(); const r = menu ? menu.title + ": " + menu.items.map((q) => q.label).join("|") : ""; menu = null; return r; };
        select(t1, sel.c); ui.tab = 0; frame1(); out.barTrack = tabRows(/^The track's (macros|modulators)/);
        selectStrip(0); ui.tab = 0; frame1(); out.barReturn = tabRows(/^RETURN A's modulators/); out.barReturnBack = tabRows(/^RETURN A's bar/); }
      // a return's effect's right-click (282): no SWAP FOR rows (the owner: the device's swap button does that); a factory preset
      // applied by its row (it threw before: the values are an object by id)
      { const ek = effectKinds().find(([nm]) => nm === "ECHO"), wasK = stripPlaces(0)[0] && stripPlaces(0)[0].dev.type;
        if (ek) { send("w_stripfx", 0, 5, 0, ek[1]); await wait(500); }
        selectStrip(0); deviceMenu("sfx0:0", "ECHO"); const rowsE = menu ? menu.items.map((r) => r.label) : []; out.fxMenuNoSwap = rowsE.length > 0 && !rowsE.some((l) => /^SWAP/.test(l));
        const cat = menu && menu.items.find((r) => r.label === "CAT DELAY"), p0 = JSON.stringify(stripPlaces(0)[0].dev.p); menu = null;
        let threw = false; try { if (cat) cat.pick(); } catch (e) { threw = true; } await wait(500);
        out.fxFactory = !!cat && !threw && JSON.stringify(stripPlaces(0)[0].dev.p) !== p0 && /CAT DELAY LOADED ON RETURN A/.test(heard());
        send("w_undo", 0); send("w_undo", 0); await wait(500); out.fxFactoryUndone = stripPlaces(0)[0] && stripPlaces(0)[0].dev.type === wasK; }
      // EXPAND on the master's effect (277): an EQ 8 put on the master opens large, drawn from the master's own place (its dv and data
      // slot, the panel's), and closes; the chosen track's devices have no large view open meanwhile
      { const e8 = effectKinds().find(([nm]) => nm === "EQ 8"); if (e8) { send("w_stripfx", 2, 0, e8[1]); await wait(500); }
        selectStrip(2); ui.tab = 0; frame1(); const at = stripPlaces(2).findIndex((q) => CAT.byType.get(q.dev.type).panel === "eq8");
        const btn = hits.find((h) => h.tip && /^Open the large view: the graph/.test(h.tip));
        out.bigBtn = !!btn; if (btn) btn.click(); else if (at >= 0) bigToggle("sfx2:" + at); frame1();
        const F = bigFx(); out.bigEq = at >= 0 && bigKey === "sfx2:" + at && !!bigDev() && !!F && F.slot >= 1000 && hits.some((h) => /^EQ 8's graph/.test(h.tip || ""));
        bigToggle(bigKey); frame1(); out.bigClosed = bigKey === "" && !bigDev();
        if (at >= 0) send("w_stripfx", 2, 1, at); await wait(300); }
      // the phone's steps on a return (279): a tap on step 11 of return A's row puts it on return A's clip, by the track's toggle
      { selectStrip(0); const was0 = JSON.stringify(model.tracks[t0].clips), n0 = ((sclipOf(0, sselOf(0)).notes) || []).length;
        hits.length = 0; phoneSteps(40); const h11 = hits.find((h) => /^Step 11, off/.test(h.tip || "")); if (h11) h11.click(); await wait(500);
        const q = sclipOf(0, sselOf(0)); out.phoneStep = !!h11 && (q.notes || []).some((n) => n[0] === 10) && (q.notes || []).length === n0 + 1 && JSON.stringify(model.tracks[t0].clips) === was0;
        send("w_toggle", A, sselOf(0), 10, 60); await wait(300); }
      out.folNamesReturn = folT(3, A) === "the next clip down on Return A starts; after the last, the first" && folT(5, sxT(2)) === "the master's first clip starts" && folT(5, t0) === FOLT[5];     // (FOLLOW's tips name the return: 275)
      // FUNCTIONS on return A's CLIP tab (280): the add-list holds the four that move a step and its hold; SWING added by it reaches return A's
      // clip by the track's FN on its address; its row's list offers the same four; taken out again; the track behind unchanged
      { selectStrip(0); ui.tab = 1; ui.ctab = 0; frame1(); const k1 = sselOf(0), was1 = JSON.stringify(model.tracks[t0].clips);
        const add = hits.find((h) => /^Add a live function\. It moves the steps/.test(h.tip || "")); menu = null; if (add) add.click();
        out.fnAdd = menu ? menu.items.map((r) => r.label).join("|") : ""; const sw = menu && menu.items.find((r) => r.label === "SWING"); if (sw) sw.pick(); menu = null;
        await wait(500); frame1(); out.fnSwing = JSON.stringify(sclipOf(0, k1).fns || []);
        const row = hits.find((h) => /^SWING \d+, function 1 of 1/.test(h.tip || "")); if (row) row.click();
        out.fnRow = menu ? menu.items.map((r) => r.label).join("|") : ""; const out1 = menu && menu.items.find((r) => r.label === "TAKE IT OUT"); if (out1) out1.pick(); menu = null;
        await wait(500); out.fnGone = !(sclipOf(0, k1).fns || []).length && JSON.stringify(model.tracks[t0].clips) === was1; }
      ui.tab = 0;
    }
    out.pass = out.trackLanesNoMute && out.trackLanesMixer && out.mixerNoMute && out.returnLanesNoMute && out.chosenOnStrip && out.letGoToTrack && out.letGoToStrip && /RETURN A: .* LAUNCHED|RETURN A STOPS/.test(out.enter) && /KEEPS ITS OWN NAME/.test(out.f2) && /HOLD LOCKS, NOT SOUND/.test(out.r)
      && /KEEPS ITS OWN NAME/.test(out.cmdR) && out.trackName && out.locked && out.unlocked
      && out.clipRate && out.clipLen && out.clipDir && out.clipGlide && out.clipAddMix && out.trackUnchanged
      && out.toolRot && /BAKE WRITES NOTES/.test(out.bake) && out.lowerLanes === "CHANCE|CONDITION|FUNCTION|FN AMOUNT"
      && /^RENAME\|(PLAY|STOP)\|COPY\|CUT\|PASTE HERE\|(DELETE|NEW CLIP)$/.test(out.slotRows) && out.pastedOnB && /HOLDS LOCKS ONLY/.test(out.noTrackPaste) && out.modeToggle && out.folNamesReturn
      && out.colRowsA === "MUTE|STOP ITS CLIP|COPY THE TRACK|PASTE OVER IT|SAVE AS A RACK|LOAD A RACK" && out.colRowsM === "STOP ITS CLIP|LOAD A RACK"
      && out.fxSaved && out.fxOnB && out.fxUndone && out.fxTrackSave === true && out.fxTrackList && /LOAD A RACK/.test(out.fxTrackRows)
      && out.fxrRowNoKit && out.fxrMenuTitle === "YOUR EFFECTS RACK ST FXK" && out.fxrClick === true && out.fxrOnReturn && out.fxrReturnBack && out.fxrOnSynth && out.fxrSynthBack && out.fxrOnKit && out.fxrKitBack
      && out.ccReturn && out.cvReturn && out.cvReturnBack && out.ccClip && out.cvClip && /HOLDS LOCKS ONLY/.test(out.cvClipOnTrack) && out.cvClipOnTrackNot && /HOLDS NOTES/.test(out.cvTrackClipOnReturn) && out.cvTrackClipOnReturnNot
      && out.midiOnReturn && out.midiOnTrack && out.midiOnTrackBack && out.ccMaster
      && out.viewLeaves && out.clipLetGo && out.seqRowKept && out.seqRowStore && out.pasteOnTrack && out.dropOnB && out.dropOnTrack && out.dropRefused && out.trackSame
      && out.modPresetIsReturns && out.modDistinct
      && out.modsFrame === true
      && out.fxMenuNoSwap && out.fxFactory && out.fxFactoryUndone && out.nameInWindow
      && /> RACK: SAVE RACK\|SAVE EFFECTS AS A RACK\|LOAD RACK\.\.\./.test(out.barTrack) && out.barReturn === "RETURN A > RACK: SAVE AS A RACK|LOAD A RACK" && out.barReturnBack === out.barReturn && out.colTrackNoPaste && out.colPasted && out.colUndone && out.bigEq && out.bigClosed && out.phoneStep
      && out.fnAdd === "QUANTIZE|HUMANIZE|SWING|LENGTH" && /^\[4,0,\d+\]$/.test(out.fnSwing) && out.fnRow === "TAKE IT OUT|MAKE IT QUANTIZE|MAKE IT HUMANIZE|MAKE IT SWING|MAKE IT LENGTH" && out.fnGone;
    console.log("STRIPS page check", JSON.stringify(out));
    return out;
  },
  // every device in turn on track 2, each one's picture posted to to (a local receiver: name, then a PNG data URL), for a
  // person to look over
  shots: async (to = "http://127.0.0.1:7799/") => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), frame1 = () => draw(performance.now());
    select(1, 0); bigKey = "";
    const shoot = async (kind, slot, name) => {
      await wait(300); scrollX = 0; frame1();
      let r = devRects.find((d) => d.kind === kind && d.slot === slot);
      if (!r) return;
      if (r.x < OX || r.x + r.w > FW) {                 // (devRects' places are the screen's, from its left edge) not all of it in sight: brought in
        scrollX = Math.max(0, r.x - OX + scrollX - 6); frame1(); frame1();
        r = devRects.find((d) => d.kind === kind && d.slot === slot);
      }
      const X = Math.max(0, r.x - 3) * SS, Y = (r.y - 3) * SS, Wd = Math.min(FW * SS - X, (r.w + 6) * SS), Hd = (r.h + 6) * SS, c = document.createElement("canvas");
      c.width = Wd; c.height = Hd; c.getContext("2d").drawImage(cv, X, Y, Wd, Hd, 0, 0, Wd, Hd);
      await fetch(to + name.replace(/[^A-Z0-9]+/gi, "_") + ".png", { method: "POST", body: c.toDataURL("image/png") }).catch(() => {});
    };
    send("w_tracktype", 1, 0, 1); await wait(400);
    for (let ei = 0; ei < 14; ei++) { send("w_engine", 1, ei, 0); await shoot("sound", 0, "inst_" + ei + "_" + (ENGINES[ei] || ei)); }
    send("w_tracktype", 1, 2); await wait(400); await shoot("sound", 0, "kit_rack"); await shoot("sound", 1, "kit_pad");
    send("w_tracktype", 1, 1); await shoot("sound", 0, "sampler");
    send("w_tracktype", 1, 0, 1); await wait(400);
    for (const [nm, k] of effectKinds()) { send("w_insert", 1, 0, k); await shoot("ins", 0, "fx_" + nm); }
    send("w_insert", 1, 0, 0);
    send("w_mfx", 1, 1, 0, mfxKinds()[0].kind); await wait(300);
    for (const k of mfxKinds()) { send("w_mfx", 1, 0, 0, k.kind); await shoot("mfx", 0, "mfx_" + k.name); }
    await shoot("seq", 0, "seq"); await shoot("mix", 0, "mix");
    return "done";
  },
  // the effects named (all, with none) on track 2, each one's picture posted as shots does: for setting them beside the
  // review's mock-ups (docs/mockups/fx)
  fxshots: async (names = null, to = "http://127.0.0.1:7799/") => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms));
    select(1, 0); bigKey = ""; send("w_tracktype", 1, 0, 1); await wait(400);
    for (const [nm, k] of effectKinds()) {
      if (names && !names.includes(nm)) continue;
      send("w_insert", 1, 0, k); await wait(500); scrollX = 0; draw(performance.now());
      let r = devRects.find((d) => d.kind === "ins" && d.slot === 0);
      if (!r) continue;
      if (r.x < OX || r.x + r.w > FW) { scrollX = Math.max(0, r.x - OX + scrollX - 6); draw(performance.now()); draw(performance.now()); r = devRects.find((d) => d.kind === "ins" && d.slot === 0); }
      const X = Math.max(0, r.x - 3) * SS, Y = (r.y - 3) * SS, Wd = Math.min(FW * SS - X, (r.w + 6) * SS), Hd = (r.h + 6) * SS, c = document.createElement("canvas");
      c.width = Wd; c.height = Hd; c.getContext("2d").drawImage(cv, X, Y, Wd, Hd, 0, 0, Wd, Hd);
      await fetch(to + "fx_" + nm.replace(/[^A-Z0-9]+/gi, "_") + ".png", { method: "POST", body: c.toDataURL("image/png") }).catch(() => {});
    }
    return "done";
  },
  // every device in turn on track 2, drawn: which paint past their frames (devCheck)
  overflow: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), frame1 = () => draw(performance.now());
    devCheck.found.clear(); devCheck.seen.clear(); select(1, 0); bigKey = "";
    const show = async () => { await wait(250); for (let i = 0; i < 6; i++) { scrollX = i * 200; frame1(); } scrollX = 0; frame1(); };
    send("w_tracktype", 1, 0, 1); await show();
    for (let ei = 0; ei < 16; ei++) { send("w_engine", 1, ei, 0); await show(); }
    send("w_tracktype", 1, 2); await show();            // a kit: the rack, a pad's sampler and its drum synth
    send("w_tracktype", 1, 1); await show();            // a sampler
    send("w_tracktype", 1, 0, 1);
    for (const [, k] of effectKinds()) { send("w_insert", 1, 0, k); await show(); }
    send("w_insert", 1, 0, 0);
    for (const k of mfxKinds()) { send("w_mfx", 1, 0, 0, k.kind); await show(); send("w_mfx", 1, 1, 0, k.kind); await show(); }
    const r = { over: Object.fromEntries(devCheck.found), seen: [...devCheck.seen] };
    window.fdSelfTest.overflowResult = r; console.log("overflow", JSON.stringify(r)); return r;
  },
  // every help in web/js/help.js as a device's title bar shows it (the help and the bar's own lines), laid out at the
  // Info box's size now: which would need the wheel. Run it at the smallest window to find what is too long
  helpFit() {
    const y = infoTop(), h = H - STAT - y, cols = Math.max(48, BWID - 13), view = h - 22, bar = "\n# THE TITLE BAR\n- Click to choose; right-click: menu\n- Drag to move it or save it";
    const over = Object.entries(HELP.devices || {}).map(([k, v]) => [k, infoRows(("NAME\n" + v + bar).toUpperCase(), cols).reduce((a, r) => a + r[2], 0)]).filter(([, t]) => t > view).map(([k, t]) => k + " +" + (t - view));
    const r = { box: BWID + " x " + h + " dots", view, helps: Object.keys(HELP.devices || {}).length, over };
    window.fdSelfTest.helpFitResult = r; console.log("help fit", JSON.stringify(r)); return r;
  },
  // BAD RECEPTION on the page (docs/M0-AUDIT.md 808; docs/BAD-RECEPTION-SPEC.md 9), by mouse and by finger, in its rack and its large view: the picture and the dial dragged; a
  // station held leans in, and slid up is heard clearer; the beat and the bits of another; a kept moment kept, gone back to and put in another's place by how long its pad is
  // held; DICE, NUDGE, UNDO and KEEP pressed, and locked on a step and taken off; what a step throws shown and kept; the keys 1 to 0; two pads by two fingers; every
  // choice; what does nothing grey, with the engine's reason; three pages where it is narrow; less movement; no word cut; nothing asked for out of sight. -> fdSelfTest.rad808Result
  rad808: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 5000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(30); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const T = 6, C = 5, src = () => find(model.tracks[T].devices, "src"), mine = () => JSON.stringify(src().p || {}), B = () => src().blob || [], sound = () => (B()[0] | 0) + "," + (B()[1] | 0), own = (id) => { const d = src(), v = (d.p || {})[id]; return v === undefined ? CAT.byType.get(d.type).par.get(id).def : v; };
    const ev = (type, x, y, id = 1) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: id, pointerType: id > 1 ? "touch" : "mouse", isPrimary: id < 3, bubbles: true })); };
    const mid = (h) => [h.x + (h.w >> 1), h.y + (h.h >> 1)], press = (h, id) => { if (!h) return false; const [x, y] = mid(h); ev("pointermove", x, y, id); frame1(); ev("pointerdown", x, y, id); frame1(); ev("pointerup", x, y, id); frame1(); return true; }, off = () => { mouse = { x: 2, y: H - 2 }; frame1(); };
    const key = (k, up) => dispatchEvent(new KeyboardEvent(up ? "keyup" : "keydown", { key: k, bubbles: true })), inBig = (h) => bigKey === "src" && h.y >= SY && h.y < TABY, first = (h) => (h.tip || "").split("\n")[0], big = () => bigKey === "src", hs = (f) => hits.filter((h) => inBig(h) === big() && f(h));
    const named = (w) => hs((h) => first(h) === w)[0], starts = (w) => hs((h) => first(h).startsWith(w))[0], pad = (kind, k) => hs((h) => h.rxPad && h.rxPad[0] === kind && h.rxPad[1] === k)[0], pic = () => hs((h) => h.rxPic)[0], dial = () => hs((h) => h.rxDial)[0], stepHit = (n) => hits.find((h) => (h.tip || "").startsWith("Step " + n + ": "));
    const locks = () => (clipOf(model, T, C).locks || []).filter((l) => l[2] === RXP.ONHIT).map((l) => l[0] + ":" + l[3]).join(), see = (end) => { const r = devRects.find((d) => d.kind === "sound"); if (r) scrollX = Math.max(0, r.x + scrollX - BWID - 26 + (end ? Math.max(0, r.w - (W - BWID) + 40) : 0)); frame1(); };
    const dots = (h) => { const k = cv.width / FW; return [...pix(Math.round(h.x * k), Math.round(h.y * k), Math.round(h.w * k), Math.round(h.h * k)).data].reduce((a, v, i) => (a * 31 + v * (i % 4 !== 3)) | 0, 7); };
    const sent = [], post = node.port.postMessage; node.port.postMessage = function (m, x) { if (m && m.name === "EXPR") sent.push(+m.k.v.toFixed(2)); return post.call(this, m, x); };
    try {
      if (showMaster) { showMaster = false; strip = -1; }
      if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
      setArrange(false); ui.tab = 0; ui.keys = false; bigKey = ""; menu = null; lockStep = -1; lockSet.clear(); select(T, C); mouse = { x: 2, y: H - 2 };
      send("w_tracktype", T, 0, 1); send("w_engine", T, 13, 0); await till(() => isRadio(T) && par.get(RXP.LEVEL)); send("w_toggle", T, C, 8, 62); await till(() => clipOf(model, T, C).notes && clipOf(model, T, C).notes.length === 1); select(T, C); await wait(300); frame1(); see();
      out.shown = await till(() => !!pic() && !!rx.V && dial()); if (!out.shown) { out.ok = false; out.not = "shown"; return window.fdSelfTest.rad808Result = out; }
      out.asked = fxSent.includes("[" + RX_SLOT + ",0]"); out.stations = [0, 1, 2].every((k) => rx.V.st[k] === RXS.LIVE) && rx.V.st[T] === RXS.SELF && rx.V.st[3] === RXS.EMPTY; out.layout = (model.tracks[T].layout | 0) === 6;
      out.notes = noteOf(62, T) === "TUNE 3" && noteOf(9, T) === "BEAT 2" && noteOf(0, T) === "BITS 1" && noteSaid(67, T) === "Tune in 8" && noteOf(50, T) === "TUNE 7" && noteOf(75, T) === "TUNE 8" && noteOf(62, 1) === noteName(62);
      const p00 = mine(), again = async (n = 0) => { send("w_engine", T, 13, n); await wait(150); if (!n) await till(() => mine() === p00 && sound() === "0,0"); frame1(); };
      // ---- the picture and the dial, by mouse and by finger, in the rack and in the large view
      for (const [nm, id, large] of [["mouse", 1, false], ["finger", 7, false], ["mouseBig", 1, true], ["fingerBig", 7, true]]) {
        if (large !== big()) bigToggle("src"); await again(); if (!large) see(); frame1(); const v0 = own(RXP.TUNE), h = pic(), x = h.x + 40, y = h.y + 20;
        ev("pointermove", x, y, id); frame1(); ev("pointerdown", x, y, id); frame1(); for (let k = 1; k <= 4; k++) { ev("pointermove", x + k * 10, y, id); frame1(); } ev("pointerup", x + 40, y, id); frame1();
        out[nm + "Pic"] = await till(() => Math.abs(own(RXP.TUNE) - v0 - 40 / h.w * 0.6) < 0.004); off();
        const q = dial(), at = Math.round(q.w * 0.7); ev("pointermove", q.x + at, q.y + 9, id); frame1(); ev("pointerdown", q.x + at, q.y + 9, id); frame1(); const was0 = own(RXP.TUNE), jumped = id === 1 ? await till(() => Math.abs(own(RXP.TUNE) - at / q.w) < 0.006, 1500) : (await wait(120), frame1(), own(RXP.TUNE) === was0);      /* (a finger's press may still be a scroll: it sets nothing yet) */ ev("pointermove", q.x + at - 50, q.y + 9, id); frame1(); ev("pointerup", q.x + at - 50, q.y + 9, id); frame1();
        out[nm + "Dial"] = jumped && await till(() => Math.abs(own(RXP.TUNE) - (at - 50) / q.w) < 0.006); if (!out[nm + "Dial"]) out[nm + "Saw"] = [jumped, own(RXP.TUNE), at / q.w]; off();
      }
      // ---- the pads of the large view: a station held leans in, slid up it is heard clearer; let go, all of it is over
      await again(); sent.length = 0; { const [x, y] = mid(pad("in", 1)); ev("pointermove", x, y); frame1(); ev("pointerdown", x, y); out.tuned = await till(() => rx.V.held === 2 && rx.V.m === 1); await till(() => sent.length > 4 && sent[sent.length - 1] >= 0.77, 4000); out.leans = sent[0] < 0.55 && sent[sent.length - 1] >= 0.77 && sent.every((v, i) => !i || v >= sent[i - 1]) && rx.V.q > 0.7;
        ev("pointermove", x, y - 25); await wait(80); frame1(); out.harder = await till(() => sent[sent.length - 1] > 0.99, 1000); ev("pointermove", x, y + 9); await wait(80); frame1(); out.softer = await till(() => sent[sent.length - 1] < 0.3, 1000); ev("pointerup", x, y + 9); frame1(); out.lets = await till(() => rx.V.held === 0) && sent[sent.length - 1] === 0 && rx.down.size === 0; if (!out.leans) out.leansSaw = [sent.join(), rx.V.q]; off(); }
      for (const [kind, f] of [["beat", () => rx.V.beat === 2], ["bits", () => rx.V.bits === 2]]) { const [x, y] = mid(pad(kind, 2)); ev("pointermove", x, y); frame1(); ev("pointerdown", x, y); out[kind] = await till(f); ev("pointerup", x, y); frame1(); out[kind + "Off"] = await till(() => !f()); off(); }
      { const a = mid(pad("in", 0)), b = mid(pad("beat", 2)); ev("pointermove", ...a, 71); frame1(); ev("pointerdown", ...a, 71); await till(() => rx.V.held === 1); ev("pointerdown", ...b, 72); out.two = await till(() => rx.V.held === 1 && rx.V.beat === 2) && cmdFinger < 0 && !two && rx.V.m === 0 && rx.V.r === 2; ev("pointerup", ...b, 72); out.one = await till(() => rx.V.held === 1 && rx.V.beat < 0); ev("pointerup", ...a, 71); out.none = await till(() => rx.V.held === 0) && fingers.size === 0 && rx.fingers.size === 0 && rx.down.size === 0; lastPtr = "mouse"; off(); }
      // ---- the kept moments: a tap on an empty one says how; held, it keeps; a tap goes back; held long, it is put in the other's place
      { const hold = async (k, ms, until1) => { const [x, y] = mid(pad("kept", k)); ev("pointermove", x, y); frame1(); ev("pointerdown", x, y); frame1(); const t0 = performance.now(); while (performance.now() - t0 < ms) { await wait(20); frame1(); } const r = until1 ? await until1() : true; ev("pointerup", x, y); frame1(); off(); return r; }, at = (k) => B()[RXB.MOM + k * RXB.VMOM] | 0;
        await hold(3, 60); out.keptEmpty = /Hold it to keep/.test(heard()) && !at(3); send("w_instact", T, 2, 417); await till(() => sound() === "417,0"); const p1 = mine(); await hold(3, 450); out.kept = await till(() => at(3) === 418) && await till(() => /^Kept on pad 4, \d+\.\d$/.test(heard())); out.keptSaid = heard();
        send("w_instact", T, 2, 88); await till(() => sound() === "88,0"); await hold(3, 60); const near = () => { const a = JSON.parse(p1), b = src().p || {}; return Object.keys(a).every((i) => Math.abs(a[i] - b[i]) < 2e-4); }; out.recalled = await till(() => sound() === "417,0" && near()) && await till(() => /^Kept 4, \d+\.\d$/.test(heard()));
        send("w_instact", T, 2, 99); await till(() => sound() === "99,0"); await hold(3, 900); await wait(200); out.notYet = at(3) === 418 && sound() === "99,0"; await hold(3, 1620); out.replaced = await till(() => at(3) === 100); out.padSays = /^Kept 4, \d+\.\d, dice 99$/.test(first(pad("kept", 3))); }
      // ---- the four blocks, in the large view and in the rack
      for (const large of [true, false]) { const n = large ? "Big" : ""; if (large !== big()) bigToggle("src"); await again(); see(); off(); const b0 = sound(); press(named("DICE")); out["dice" + n] = await till(() => sound() !== b0 && /^[1-9]\d*,0$/.test(sound())) && await till(() => heard() === "Dice " + B()[0]); out["name" + n] = rxName(T) === "DICE " + B()[0]; const p1 = mine();
        press(named("NUDGE")); out["nudge" + n] = await till(() => /,1$/.test(sound()) && mine() !== p1) && await till(() => /^\d values? moved a little$/.test(heard())) && / \+1$/.test(rxName(T)); press(named("UNDO")); out["undo" + n] = await till(() => /,0$/.test(sound()) && mine() === p1) && await till(() => heard() === "Undone"); const free = [0, 1, 2, 3, 4, 5, 6, 7].find((k) => !rxMoment(T, k)); press(named("KEEP")); out["keep" + n] = await till(() => !!rxMoment(T, free)) && await till(() => heard().startsWith("Kept on pad " + (free + 1))); off(); }
      // ---- with step 5 chosen: what it does when it plays, on and off; its sign and its words
      lockStep = 4; lockSet.clear(); lockSet.add(4); off(); { const b1 = sound(), blank = dots(stepHit(5)); for (const [k, , , n] of BK_ACTS.slice(0, 3)) { const W1 = k.toUpperCase(); press(named(W1)); out[k + "Lock"] = await till(() => locks() === "4:" + n) && heard() === "Step 5 now does " + k; off(); frame1(); out[k + "Sign"] = dots(stepHit(5)) !== blank && first(stepHit(5)) === "Step 5: empty, " + BK_DOES[n]; press(named(W1)); out[k + "Off"] = await till(() => locks() === "") && heard() === W1[0] + k.slice(1) + " taken off step 5"; off(); frame1(); out[k + "Gone"] = dots(stepHit(5)) === blank; }
        out.noKeep = !rxCan("keep"); press(named("KEEP")); await wait(150); out.untouched = sound() === b1; }
      send("w_lockdel", T, C, 4, 0, -1); lockStep = -1; lockSet.clear(); await wait(200); off();
      // ---- a step that throws the dice: the knobs and the name show what is heard, the project keeps what it had
      { await again(); const d = src(), b2 = sound(), p2 = mine(); send("w_toggle", T, C, 0, 62); send("w_lockput", T, C, 0, d.id, RXP.ONHIT, 2); await till(() => locks() === "0:2"); send("w_launch", T, C); send("w_play", 1); out.thrown = await till(() => S.state[0] > 0 && rx.V && rx.V.thrown === 2); off(); const V = rx.V; out.thrownShows = [0, 5, 13, 16].every((i) => Math.abs(par.get(i).v - V.val[i]) < 1e-3 && par.get(i).text === wordsOf(CAT, par.get(i).q, V.val[i])) && [0, 5, 13, 16].some((i) => Math.abs(V.val[i] - own(i)) > 0.01) && sound() === b2 && mine() === p2; out.thrownName = rxName(T) === "DICE " + rx.V.uni; out.moves = !!rx.act && rx.act.k === "dice";
        send("w_play", 0); await till(() => !(S.state[0] > 0)); send("w_lockdel", T, C, 0, 0, -1); send("w_toggle", T, C, 0, 62); await wait(300); out.back0 = await till(() => rx.V.thrown === 0 && rxName(T) === "BAD RECEPTION"); }
      // ---- the computer's keys
      { await again(); const seen = []; for (let i = 0; i < 8; i++) { key(String(i + 1)); await till(() => rx.V.held === 1 << i, 2000); seen.push(rx.V.held); key(String(i + 1), true); await till(() => rx.V.held === 0, 2000); } out.digits = seen.join() === "1,2,4,8,16,32,64,128" && rx.down.size === 0; const b3 = sound(); key("9"); key("9", true); out.nine = await till(() => sound() !== b3); const b4 = sound(); key("0"); key("0", true); out.zero = await till(() => sound() !== b4 && !/^0,/.test(sound())); key("3"); await till(() => rx.V.held === 4); dispatchEvent(new Event("blur")); out.blur = await till(() => rx.V.held === 0) && rx.down.size === 0; }
      // ---- every choice, each by a press; and what does nothing, grey, with the engine's words
      for (const large of [true, false]) { if (large !== big()) bigToggle("src"); await again(); let bad = ""; for (const id of [RXP.HOW, RXP.GRID, RXP.PAT, RXP.ONHIT, RXP.SET]) { const L = par.get(id).q.choices; for (let i = L.length - 1; i >= 0; i--) { see(!large && id !== RXP.TUNE); const h = starts(par.get(id).label + ": " + L[i]); if (!press(h) || !await till(() => own(id) === i, 1500)) bad += par.get(id).label + " " + L[i] + "; "; off(); } } out["choices" + (large ? "Big" : "")] = !bad || bad; }
      { const says = (i) => { const h = hs((q) => q.par && q.par.id === i && typeof q.tip === "string")[0]; return h ? ((h.tip.match(/It does nothing now: ([^\n]*)/) || [])[1] || "") : "?"; }, set = async (o) => { await again(); for (const [i, v] of Object.entries(o)) send("w_set", T, 2, +i, v, 0); await till(() => Object.entries(o).every(([i, v]) => Math.abs(own(+i) - v) < 1e-3)); frame1(); }; if (!big()) bigToggle("src"); let bad = "";
        for (const [o, ids, why] of [[{ 4: 0, 5: 0 }, [6], "Drift and Fade are off"], [{ 4: 0 }, [], ""], [{ 5: 0 }, [], ""], [{ 13: 0 }, [14], "Bleed is off"], [{ 16: 0 }, [17], "Static is off"], [{ 18: 0 }, [19, 20], "Whistle is off"], [{ 1: 1 }, [8, 16, 17, 18, 19, 20], "Reception is full"]]) { await set(o); await till(() => says(ids[0] ?? 6) === why, 1500); for (const i of [0, 1, 2, 3, 4, 5, 6, 7, 8, 12, 13, 14, 16, 17, 18, 19, 20, 21, 23]) { const w = says(i), want = ids.includes(i) ? why : ""; if (w !== want) bad += par.get(i).label + " says '" + w + "' not '" + want + "'; "; } } out.idle = !bad || bad; await again(); frame1(); out.deal = /No station is a kept sound/.test((starts("HOW: DEAL") || {}).tip || "") && /NOTES needs track \d muted/.test((starts("HOW: OPEN") || {}).tip || "");
        // (each reason NOTES is not at work, by its number, on the way chosen and on the one at work, in the rack and in the large view)
        send("w_set", T, 2, RXP.HOW, 2, 0); await till(() => own(RXP.HOW) === 2); let whys = ""; for (const large of [true, false]) { if (large !== big()) bigToggle("src"); see(!large); [["", "NOTES needs track 4 muted", "Track 4's notes go elsewhere", "Track 4 plays no clip", "Track 4 is audio: its hits have no pitch", "Track 4 has a device that plays by itself", "Another radio moves track 4's notes", "Track 4's sequencer is off"]][0].forEach((w, why) => { const V0 = rx.V; if (!why) return; rx.old = bkWatch(RX_SLOT); rx.V = { ...V0, way: 0, m: 3, why }; frame1(); for (const n of ["HOW: NOTES", "HOW: OPEN"]) if (!((starts(n) || {}).tip || "").includes("At work now: OPEN. " + w)) whys += (large ? "large " : "rack ") + n + " " + why + "; "; rx.old = null; rx.V = V0; }); } out.whys = !whys || whys; if (!big()) bigToggle("src"); await again(); frame1(); }
      // ---- one page at a time where it is narrow; no word cut and no two run into one, wide and narrow, in its 8 presets and 24 throws
      { const w0 = W, look = (cut, n, d) => { const f0 = fitCut; fitCut = []; try { for (const c of inFace(SILKF, () => stTouch(d, n === "rack" ? 3 : 4))) cut.add(n + " " + c); for (const c of fitCut) cut.add(n + " " + c); } finally { fitCut = f0; } }, cut = new Set(), views = () => { look(cut, "rack", () => drawRadio(BWID + 30, SY)); inFace(SILKF, () => { for (const id of RX_KNOBS.flat()) { const s = rxShort(par.get(id).text), v = fitv(s, 36); if (v.replace(" ", "") !== s.replace(" ", "")) cut.add(par.get(id).label + " " + s + ">" + v); } }); for (const [w, n] of [[FW - BWID - 16, "wide"], [377, "narrow"]]) for (let p = 0; p < (n === "narrow" ? 3 : 1); p++) { rx.part = p; look(cut, n + p, () => drawRadioBig(BWID + 8, SY + 14, w, n === "narrow" ? 344 : 329)); } };
        for (let i = 0; i < 8; i++) { send("w_engine", T, 13, i); await wait(70); frame1(); views(); } for (let i = 1; i <= 24; i++) { send("w_instact", T, 2, i * 41); await wait(50); frame1(); views(); } for (const v of [0, 0.05, 0.3, 0.7, 1]) { for (const id of RX_KNOBS.flat()) send("w_set", T, 2, id, v, 0); await wait(150); frame1(); views(); } rx.part = 0; frame1(); out.cut = [...cut].slice(0, 12).join(" | "); out.labels = !out.cut; }
      // ---- the four blocks at every height they can have: at rest or moving, nothing of one is outside it
      { const x = BWID + 40, y = SY + 30, part = (yy, h) => { pixAt = -1; return dots({ x: x - 2, y: yy, w: 48, h }); }, poke = new Set(), n0 = rx.count; for (let h = 12; h <= 40; h++) for (const [k] of BK_ACTS) for (const age of [0.05, 0.2, 0.4, 0.7, 9]) { rx.act = { k, at: now - age * 1000 }; rect(x - 2, y - 20, 48, 84, WELL); const a = part(y - 20, 20), b = part(y + h, 20); rxBlock(k, x, y, 44, h); if (part(y - 20, 20) !== a || part(y + h, 20) !== b) poke.add(k + " at " + h); } rx.act = null; rx.count = n0; frame1(); out.inside = !poke.size; out.poke = [...poke].slice(0, 6).join(); }
      // ---- less movement: the same moment, a second later, is the same picture; and without it, not
      { await again(); const c = document.createElement("canvas"); c.width = 208; c.height = 90; const q = c.getContext("2d"), two1 = (calm) => { const a = []; for (const s of [5, 6.17]) { rxPicture(q, 208, 90, rx.V, rx.A, s, rxCols(), { calm, still: false }); a.push([...q.getImageData(0, 0, 208, 90).data].reduce((x, v) => (x * 31 + v) | 0, 7)); } return a[0] === a[1]; }; out.calm = two1(true); out.lively = !two1(false); }
      // ---- the large view shut, the rack scrolled out of sight: its picture is not asked for
      { if (big()) bigToggle("src"); for (let i = 0; i < 4; i++) send("w_insert", T, i, 1 + i); await wait(400); frame1(); const s0 = scrollX, r = devRects.find((d) => d.kind === "sound"); scrollX = r.x + r.w + scrollX - BWID; frame1(); frame1(); const at1 = rx.at; await wait(120); frame1(); const r2 = devRects.find((d) => d.kind === "sound"); out.away = r2.x + r2.w <= BWID + 1 ? !pic() && rx.at === at1 && !fxSent.includes("[" + RX_SLOT + ",") : "not scrolled"; scrollX = s0; frame1(); for (let i = 3; i >= 0; i--) send("w_insert", T, i, 0); await wait(200); out.back = await till(() => fxSent.includes("[" + RX_SLOT + ",")); }
      // ---- another instrument: its pads and its names go with it
      send("w_engine", T, 0, 0); await till(() => !isRadio(T)); out.gone = noteOf(62, T) === noteName(62) && !rxKey({ key: "3", code: "" });
    } finally { node.port.postMessage = post; }
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["shown", "asked", "stations", "layout", "notes", ...["mouse", "finger", "mouseBig", "fingerBig"].flatMap((q) => [q + "Pic", q + "Dial"]), "tuned", "leans", "harder", "softer", "lets", "beat", "beatOff", "bits", "bitsOff", "two", "one", "none", "keptEmpty", "kept", "recalled", "notYet", "replaced", "padSays",
      ...["dice", "name", "nudge", "undo", "keep"].flatMap((q) => [q, q + "Big"]), ...["dice", "nudge", "undo"].flatMap((q) => ["Lock", "Sign", "Off", "Gone"].map((w) => q + w)), "noKeep", "untouched", "thrown", "thrownShows", "thrownName", "moves", "back0", "digits", "nine", "zero", "blur", "choices", "choicesBig", "idle", "deal", "whys", "labels", "inside", "calm", "lively", "away", "back", "gone"];
    out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.rad808Result = out; console.log("BAD RECEPTION page check", JSON.stringify(out));
    return out;
  },
  // BAD RECEPTION's kept sounds (docs/M0-AUDIT.md 808; docs/BAD-RECEPTION-SPEC.md 6): a station's list from its pads, its button in the rack and its number on
  // the dial; the last bars, a starter sound, a file of two channels and a scene kept by it, its name and length on the page; a sound with no station chosen
  // refused in words; one let go on a pad or a number; the track again, and undo; more than it holds refused; saved and opened, its files with it; a file that
  // is gone named, and found again; the project's second engine, clean, and a preset of it with its universe. -> fdSelfTest.rad808keptResult
  rad808kept: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 5000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(30); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const T = 6, src = () => find(model.tracks[T].devices, "src"), long = (k) => ((src().blob || [])[2 + k]) | 0, path = (k) => (model.tracks[T].sounds || [])[k] || "", first = (h) => (h.tip || "").split("\n")[0], inBig = (h) => h.y >= SY && h.y < TABY, big = () => bigKey === "src";
    const pad = (kind, k) => hits.filter((h) => inBig(h) === big() && h.rxPad && h.rxPad[0] === kind && h.rxPad[1] === k)[0], dial = () => hits.filter((h) => inBig(h) === big() && h.rxDial)[0], see = () => { const r = devRects.find((d) => d.kind === "sound"); if (r) scrollX = Math.max(0, r.x + scrollX - BWID - 26); frame1(); };
    const rclick = (x, y) => { const r = cv.getBoundingClientRect(), o = { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, bubbles: true }; menu = null; cv.dispatchEvent(new PointerEvent("pointermove", { ...o, pointerId: 1, pointerType: "mouse", isPrimary: true })); frame1(); cv.dispatchEvent(new MouseEvent("contextmenu", { ...o, button: 2 })); frame1(); }, on = (h) => rclick(h.x + (h.w >> 1), h.y + (h.h >> 1));
    const rows = () => (menu ? menu.items.filter((q) => !q.sep).map((q) => q.label) : []), pick = async (w) => { const q = menu && menu.items.find((i) => i.label === w); menu = null; if (!q) return false; q.pick(); await wait(60); frame1(); return true; }, WHOLE = "KEEP THE LAST 1 BAR,KEEP THE LAST 2 BARS,KEEP THE LAST 4 BARS,KEEP THE LAST 8 BARS,A SOUND...,A SCENE...,THE TRACK ITSELF";
    const number = (k) => { const d = dial(); return [d.x + Math.round(rx.V.place[k] / 8 * d.w), d.y + d.h - 13]; }, sine = (n, ch, hz = 220) => { const f = new Float32Array(n * ch); for (let c = 0; c < ch; c++) for (let i = 0; i < n; i++) f[c * n + i] = 0.4 * Math.sin(i * hz * (c + 1) * 2 * Math.PI / 44100) * Math.exp(-(i % 11025) / 3000); return f; }, file = (nm, n, ch) => new File([wavFloat(sine(n, ch), 44100, ch)], nm + ".wav", { type: "audio/wav" });
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    setArrange(false); ui.tab = 0; ui.keys = false; bigKey = ""; menu = null; lockStep = -1; lockSet.clear(); select(T, 5); mouse = { x: 2, y: H - 2 };
    send("w_tracktype", T, 0, 1); send("w_engine", T, 13, 0); send("w_bpm", 240); await till(() => isRadio(T) && par.get(RXP.LEVEL) && Math.abs(S.state[1] - 240) < 0.1); frame1(); see();
    out.shown = await till(() => !!rx.V && !!dial()); if (!out.shown) { out.ok = false; out.not = "shown"; return window.fdSelfTest.rad808keptResult = out; }
    // ---- its list, from the rack's button, the dial's number and the large view's three rows; a KEPT pad has none, and between two numbers it is TUNE's own
    on(pad("in", 1)); out.rackList = rows().join() === WHOLE && menu.title === "STATION 2: " + names[1]; rclick(...number(2)); out.dialList = rows().join() === WHOLE && menu.title === "STATION 3: " + names[2]; { const d = dial(); rclick(d.x + 40, d.y + 5); out.dialOwn = !!menu && rows().join() !== WHOLE; }
    bigToggle("src"); await wait(120); frame1(); out.bigList = ["in", "beat", "bits"].every((kind) => { on(pad(kind, 4)); return rows().join() === WHOLE && menu.title === "STATION 5: " + names[4] && menu.items[menu.items.length - 1].on === true; }); on(pad("kept", 4)); out.keptNone = !menu; menu = null;
    out.deal0 = !rx.V.st.includes(RXS.KEPT) && hits.some((h) => (h.tip || "").includes("No station is a kept sound"));
    // ---- the last bars: a second each at 240 to the minute
    send("w_scene", 0); await till(() => S.state[0] > 0); await wait(3400); frame1(); on(pad("in", 3)); await pick("KEEP THE LAST 2 BARS"); out.grab = await till(() => long(3) === 32 && userSamples.has(T + ":3"), 8000); send("w_play", 0); await till(() => !(S.state[0] > 0)); await till(() => rx.V.st[3] === RXS.KEPT);
    out.grabSaid = heard(); out.grabWords = /^STATION 4 OF .* KEEPS WHAT WAS JUST HEARD: 2 BARS\./.test(heard()); const q3 = userSamples.get(T + ":3"); out.grabLong = !!q3 && q3.ch === 2 && Math.abs(q3.data.byteLength / 8 - 88200) < 400; const nm3 = rxStation(3); out.name = nm3 !== names[3] && nm3.length > 1 && soundName(CAT, path(3)) === nm3;
    frame1(); out.padSays = first(pad("in", 3)) === "Tune in 4, " + nm3 + ", a kept sound, 2 bars"; on(pad("in", 3)); out.listSays = menu.title === "STATION 4: " + nm3 + ", 2 BARS" && !menu.items[menu.items.length - 1].on; menu = null; out.deal1 = !hits.some((h) => (h.tip || "").includes("No station is a kept sound"));
    // ---- the track again, and the sound had back
    on(pad("beat", 3)); await pick("THE TRACK ITSELF"); out.live = await till(() => long(3) === 0) && rxStation(3) === names[3] && await till(() => /^STATION 4 PLAYS .* AGAIN\./.test(heard())); send("w_undo", 0); out.back = await till(() => long(3) === 32 && rx.V.st[3] === RXS.KEPT) && rxStation(3) === nm3; await wait(1500); out.fileBack = userSamples.has(T + ":3");
    // ---- a sound: with no station chosen it is not guessed; chosen, the browser's next one goes there; let go on a pad or a number, that one
    const kick = () => sampleItem("KICK", { builtin: 0 }, ""), was = JSON.stringify([src().blob, model.tracks[T].sounds]); proj.rxPlace = null; loadOn(kick(), T); await loadFile(file("NOWHERE", 22050, 1)); await wait(200); out.noGuess = JSON.stringify([src().blob, model.tracks[T].sounds]) === was && /WHICH STATION\?/.test(heard());
    ui.bopen = false; browseTo("SOUNDS"); frame1(); frame1(); on(pad("bits", 5)); await pick("A SOUND..."); out.browser = ui.bopen && bcat === "SAMPLES" && rxPlaced(T) === 5; frame1(); loadOn(kick(), T); out.starter = await till(() => long(5) > 0 && path(5) === "builtin:0") && rxStation(5) === soundName(CAT, "builtin:0") && await till(() => /^STATION 6 OF .* KEEPS KICK: \d+ SIXTEENTHS?\.$/.test(heard())); out.starterSaid = heard();
    { const h = pad("in", 6); mouse = { x: h.x + 5, y: h.y + 5 }; browserDrop(kick(), T, -1); out.padDrop = await till(() => long(6) > 0 && path(6) === "builtin:0"); const [x, y] = number(7); mouse = { x, y }; browserDrop(kick(), T, -1); out.dialDrop = await till(() => long(7) > 0 && path(7) === "builtin:0"); mouse = { x: 2, y: H - 2 }; }
    // ---- a file: two channels, a bar and a half at this tempo; a longer one gives its first eight bars
    proj.rxPlace = { t: T, k: 4 }; await loadFile(file("TWOSIDES", 66150, 2)); out.file = await till(() => long(4) === 24 && /^page:TWOSIDES/.test(path(4))) && (userSamples.get(T + ":4") || {}).ch === 2 && await till(() => / KEEPS TWOSIDES: 24 SIXTEENTHS\.$/.test(heard())); proj.rxPlace = { t: T, k: 4 }; await loadFile(file("LONGER", 44100 * 10, 1)); out.eight = await till(() => long(4) === 128 + 2400) && rxLongW(T, 4) === "THE FIRST 8 BARS OF IT";
    // ---- more than it holds: refused, in words, and the station keeps what it had
    { const had = path(4); for (const k of [0, 1]) { proj.rxPlace = { t: T, k }; putSound(T, k, sine(44100 * 40, 2, 100 + k), "BIG" + k, 2); await till(() => long(k) > 0); } putSound(T, 2, sine(44100 * 30, 2), "BIG2", 2); out.full = await till(() => /The radio holds 95 seconds of kept sound\. This needs \d+ more/i.test(heard())) && long(2) === 0; out.fullSaid = heard(); for (const k of [0, 1]) { send("w_builtin", T, k, 16); await till(() => long(k) === 0); } out.stays = path(4) === had; }
    // ---- a scene: every track but the radio, as long as its longest clip, and what rings over its end at its beginning
    on(pad("in", 2)); await pick("A SCENE..."); out.scenes = rows().length > 0 && /^A SCENE FOR STATION 3$/.test(menu.title); { const n = rxSceneBars(T, 0) * 16; await pick(rows()[0]); out.scene = await till(() => long(2) === n && userSamples.has(T + ":2"), 60000); const q = userSamples.get(T + ":2"), d = q ? new Float32Array(q.data) : []; out.sceneLong = !!q && q.ch === 2 && d.length === Math.round(n * 15 / 240 * 44100) * 2; out.scenePeak = +d.reduce((m, v) => Math.max(m, Math.abs(v)), 0).toFixed(3); out.sceneSounds = out.scenePeak > 0.02; out.sceneSaid = await till(() => /^STATION 3 OF .* KEEPS .*: \d+ BARS?\.$/.test(heard())); out.sceneIdle = await till(() => !rendering);
      // (how long a scene is, by the numbers tools/badrectest.c has the engine count: steps, rate, feel; and a clip made by hand, with nothing in it, is none)
      { const q = clipOf(model, 0, 0), k = [...Array(16).keys()].find((c) => !model.tracks.some((w, i) => tr(i).used >> c & 1 || w.clips.some((r) => r.i === c))), was = [q.len, q.speed, q.feel], L0 = model.tracks[0].clips;
        out.sceneCount = [[16, 5, 0, 1], [17, 5, 0, 2], [16, 5, 1, 2], [12, 5, 1, 1], [16, 3, 0, 2], [24, 4, 0, 2], [32, 7, 0, 1], [48, 6, 1, 3], [256, 5, 0, 8], [48, 2, 0, 8]].map(([len, speed, feel, bars]) => { Object.assign(q, { len, speed, feel }); return rxSceneBars(T, 0) === bars ? "" : [len, speed, feel, rxSceneBars(T, 0)].join("/"); }).filter(Boolean).join(" "); [q.len, q.speed, q.feel] = was;
        model.tracks[0].clips = [...L0, { ...q, i: k, name: "MADE", notes: [], locks: [], trigs: [] }]; out.sceneMade = k !== undefined && slotUsed(0, k) && rxSceneBars(T, k) === 0; model.tracks[0].clips = L0; }
      out.sceneBars = n === 16 && !out.sceneCount; out.sceneStart = +(d.slice(0, 8).reduce((m, v) => m + Math.abs(v), 0) / 8).toFixed(4); out.sceneRings = out.sceneStart > 0.06;      // (what rings over its end is there from its first frame: 0.18; a first time round has only its sounds coming up, 0.016)
      const loud1 = model.tracks.map((q, i) => i).filter((i) => i !== T && !model.tracks[i].mute); for (const i of loud1) send("w_mute", i, 1); await till(() => loud1.every((i) => model.tracks[i].mute)); on(pad("in", 2)); await pick("A SCENE..."); await pick(rows()[0]); out.sceneAlone = await till(() => /^NOTHING SOUNDS IN /.test(heard()), 60000) && long(2) === n; await till(() => !rendering); for (const i of loud1) send("w_mute", i, 0); await till(() => loud1.every((i) => !model.tracks[i].mute));
      // not kept after all: why is said, and the station has what it had. No memory for it in the engine, which refuses without a word (js/worklet.js); a refusal in words; and longer than a place holds
      { const port = node.port, post = port.postMessage, had = path(2), file = userSamples.get(T + ":2"), lost = async (words) => { port.postMessage = function (m, ...r) { if (m && m.name === "PAD_SAMPLE") return void setTimeout(() => answered({ id: m.id, ok: false, code: 1, result: -1, rev: 0, words }), 0); return post.call(this, m, ...r); };
          try { on(pad("in", 2)); await pick("A SCENE..."); await pick(rows()[0]); const ok = await till(() => /NOTHING WAS KEPT\.$/.test(heard()), 60000); await wait(100); return ok && long(2) === n && path(2) === had && userSamples.get(T + ":2") === file && (await till(() => !rendering)) ? heard() : "NOT SO: " + heard(); } finally { delete port.postMessage; } };
        out.sceneNoMem = await lost(""); say("."); out.sceneRefused = await lost("The radio holds 95 seconds of kept sound. This needs 3 more"); say("."); await rxScene({ x: {}, run() {}, song: { bpm: 20 }, lost: [] }, { n: 128, t: T, st: 2, k: 0, name: "LONG ONE", proj }, ""); out.sceneTooLong = heard();
        out.sceneLost = /^THERE WAS NO MEMORY FOR .+\. NOTHING WAS KEPT\.$/.test(out.sceneNoMem) && out.sceneRefused === "THE RADIO HOLDS 95 SECONDS OF KEPT SOUND. THIS NEEDS 3 MORE. NOTHING WAS KEPT." && out.sceneTooLong === "LONG ONE IS 96 SECONDS LONG AT THIS TEMPO, AND A STATION KEEPS 60 AT MOST. NOTHING WAS KEPT." && long(2) === n; } }
    // ---- another instrument over it, and undone: every station has its sound again, and its file; none is offered to the clean-up
    { const at = [2, 3, 4], was = at.map((k) => path(k) + long(k)).join(), files = at.map((k) => (userSamples.get(T + ":" + k) || {}).name).join(); out.others = "";
      for (const eng of [6, 5]) { send("w_engine", T, eng, 0); const off = await till(() => !isRadio(T)); await wait(300); send("w_undo"); const on2 = await till(() => isRadio(T) && at.map((k) => path(k) + long(k)).join() === was); await wait(300); frame1();
        const back = at.map((k) => (userSamples.get(T + ":" + k) || {}).name).join() === files && await till(() => rx.V && at.every((k) => rx.V.st[k] === RXS.KEPT)); if (!off || !on2 || !back) out.others += " " + eng + ": " + [off, on2, back].join(); }
      cleanSounds(); await wait(300); out.otherUndone = !out.others && at.every((k) => userSamples.has(T + ":" + k) && path(k)); }
    // ---- saved, opened, its files with it, at another tempo; the second engine has them all, as long as they were; clean leaves them
    send("w_bpm", 200); await till(() => Math.abs(S.state[1] - 200) < 0.1);
    { const bytes = await stProject(), refs = refsOf(model).filter((r) => r.t === T), L = JSON.stringify((src().blob || []).slice(0, 10)); out.refs = refs.map((r) => r.slot).join() === "2,3,4"; const e = await songEngine(bytes); out.second = e.lost.length === 0; const at = e.x.w_save(), J = fromSnapshot(utf8.decode(new Uint8Array(e.x.memory.buffer, at, e.x.w_savelen()))); out.secondLong = JSON.stringify(find(J.tracks[T].devices, "src").blob.slice(0, 10)) === L;
      const got = new Map(); for (const r of refs) { const q = userSamples.get(r.t + ":" + r.slot); got.set(r.t + ":" + r.slot, { file: fileFor(q.name, new Float32Array(q.data)), bytes: wavFloat(new Float32Array(q.data), 44100, q.ch) }); } const b = bundle(bytes, got, "x"); out.bundled = b.lost.filter((r) => r.t === T).length === 0 && b.kept >= 3;
      cleanSounds(); await wait(300); out.clean = [2, 3, 4].every((k) => userSamples.has(T + ":" + k) && long(k) > 0); }
    // ---- a file that is gone: a gap that says which; found again, it is as long as it was
    { const bytes = await stProject(), had = userSamples.get(T + ":4"), n4 = long(4), nm = nameOf(path(4)); userSamples.delete(T + ":4"); samplesAside.clear(); await stPort({ load: bytes.slice(), name: "", why: "restore" }, (d) => (d.loaded !== undefined && d.why === "restore" ? d.loaded : undefined), 8000); await wait(400); select(T, 5); await wait(300); if (!big()) bigToggle("src"); frame1(); out.missing = await till(() => rx.V && rx.V.st[4] === RXS.MISSING) && long(4) === n4; frame1(); const h = pad("in", 4); out.missingSays = !!h && h.tip.includes("Its sound is missing: " + nm) && rxStation(4) === nm;
      out.listed = missingList().some((r) => r.t === T && r.slot === 4); await findSounds([new File([wavFloat(new Float32Array(had.data), 44100, had.ch)], nm + ".wav")]); out.found = await till(() => rx.V.st[4] === RXS.KEPT) && long(4) === n4; }
    // ---- a preset of the radio has its universe, and leaves the stations' sounds alone
    { send("w_instact", T, 2, 417); await till(() => src().blob[0] === 417); const p = presetOf(model, T, -1, CAT, "MINE"); send("w_instact", T, 2, 88); await till(() => src().blob[0] === 88); const n = [2, 3, 4].map(long).join(); loadPreset(p, T); out.preset = await till(() => src().blob[0] === 417) && [2, 3, 4].map(long).join() === n; }
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["shown", "rackList", "dialList", "dialOwn", "bigList", "keptNone", "deal0", "grab", "grabWords", "grabLong", "name", "padSays", "listSays", "deal1", "live", "back", "fileBack", "noGuess", "browser", "starter", "padDrop", "dialDrop", "file", "eight", "full", "stays", "scenes", "scene", "sceneLong", "sceneSounds", "sceneSaid", "sceneIdle", "sceneBars", "sceneMade", "sceneRings", "sceneAlone", "sceneLost", "otherUndone", "refs", "second", "secondLong", "bundled", "clean", "missing", "missingSays", "listed", "found", "preset"];
    out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.rad808keptResult = out; console.log("BAD RECEPTION'S KEPT SOUNDS page check", JSON.stringify(out));
    return out;
  },
  // BAD RECEPTION by a hand that does not finish (docs/M0-AUDIT.md 808): two fingers put down on the dial or the picture, a drag broken off and a hold leave TUNE as it was, a tap
  // sets it; a station's number held opens its list, a held pad does not; a KEPT pad broken off, joined by a second finger or slid off does nothing; a drag goes on in no other
  // track; the station chosen for a sound is let go once the sound is there, or the browser shut; a sound that is refused leaves the station the file it had, in an export too;
  // the layout's name on a track without the instrument; the words, for a mouse and for a finger. -> fdSelfTest.rad808handsResult
  rad808hands: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 5000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(20); frame1(); } return !!f(); }, rest = async (ms) => { const t0 = performance.now(); while (performance.now() - t0 < ms) { await wait(20); frame1(); } }, heard = () => (flash && flash.text) || "";
    const T = 6, src = (t = T) => find(model.tracks[t].devices, "src"), own = (id) => { const d = src(), v = (d.p || {})[id]; return v === undefined ? CAT.byType.get(d.type).par.get(id).def : v; }, tune = () => own(RXP.TUNE), long = (k) => ((src().blob || [])[2 + k]) | 0, path = (k) => (model.tracks[T].sounds || [])[k] || "";
    const ev = (type, x, y, id = 1) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" || type === "pointercancel" ? 0 : 1, pointerId: id, pointerType: id > 1 ? "touch" : "mouse", isPrimary: id < 100, bubbles: true })); frame1(); };
    const big = () => bigKey === "src", inBig = (h) => h.y >= SY && h.y < TABY, top = (f) => hits.filter((h) => inBig(h) === big() && f(h)).pop(), dial = () => top((h) => h.rxDial), pic = () => top((h) => h.rxPic), pad = (kind, k) => top((h) => h.rxPad && h.rxPad[0] === kind && h.rxPad[1] === k), mid = (h) => [h.x + (h.w >> 1), h.y + (h.h >> 1)];
    const see = () => { const r = devRects.find((d) => d.kind === "sound"); if (r) scrollX = Math.max(0, r.x + scrollX - BWID - 26); frame1(); }, number = (k) => { const d = dial(); return [d.x + Math.round(rx.V.place[k] / 8 * d.w), d.y + d.h - 13]; }, off = () => { menu = null; lastPtr = "mouse"; mouse = { x: 2, y: H - 2 }; frame1(); }, is = (v) => Math.abs(tune() - v) < 1e-3, stays = async (v, ms = 250) => { let ok = is(v); const t0 = performance.now(); while (performance.now() - t0 < ms) { await wait(20); frame1(); ok = ok && is(v) && Math.abs(par.get(RXP.TUNE).v - v) < 1e-3; } return ok; };
    const post = node.port.postMessage; let tunes = 0; node.port.postMessage = function (m, x) { if (m && m.name === "PARAM_SET" && m.k && m.k.id === RXP.TUNE) tunes++; return post.call(this, m, x); };
    try {
      if (showMaster) { showMaster = false; strip = -1; }
      if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
      setArrange(false); ui.tab = 0; ui.keys = false; bigKey = ""; menu = null; lockStep = -1; lockSet.clear(); select(T, 5); off();
      send("w_tracktype", T, 0, 1); send("w_engine", T, 13, 0); await till(() => isRadio(T) && par.get(RXP.LEVEL)); await wait(200); frame1(); see();
      out.shown = await till(() => !!rx.V && !!dial() && !!pic()); if (!out.shown) { out.ok = false; out.not = "shown"; return window.fdSelfTest.rad808handsResult = out; }
      const put = async (v) => { send("w_set", T, 2, RXP.TUNE, v, 0); await till(() => is(v)); await wait(60); frame1(); };
      // ---- a finger on the dial and on the picture, in the rack and in the large view
      for (const large of [false, true]) {
        const n = large ? "Big" : ""; if (large !== big()) bigToggle("src"); await wait(200); if (!large) see(); off();
        await put(0.2); { const d = dial(), x = d.x + Math.round(d.w * 0.6), y = d.y + 6; ev("pointerdown", x, y, 7); const held = await stays(0.2, 120); ev("pointerup", x, y, 7); out["tap" + n] = held && await till(() => Math.abs(tune() - (x - d.x) / d.w) < 0.006, 1500); off(); }
        await put(0.2); tunes = 0; { const [x, y] = number(2); ev("pointerdown", x, y, 7); const same = await stays(0.2, 500); out["number" + n] = same && !!menu && menu.title === "STATION 3: " + names[2]; ev("pointerup", x, y, 7); out["numberStays" + n] = await stays(0.2) && !!menu && tunes === 0; off(); }
        for (const [nm, h] of [["two", dial], ["twoPic", pic]]) { await put(0.2); tunes = 0; const q = h(), x = q.x + (q.w >> 1), y = q.y + 8, s0 = scrollX; ev("pointerdown", x, y, 7); await wait(15); ev("pointerdown", x + 30, y, 108); for (let i = 1; i <= 8; i++) { ev("pointermove", x - 6 * i, y, 7); ev("pointermove", x + 30 - 6 * i, y, 108); await wait(10); } ev("pointerup", x - 48, y, 7); ev("pointerup", x - 18, y, 108); out[nm + n] = await stays(0.2) && tunes === 0 && !rx.tune; scrollX = s0; two = null; off(); }
        for (const [nm, h] of [["broken", dial], ["brokenPic", pic]]) { await put(0.2); const q = h(), x = q.x + (q.w >> 1), y = q.y + 8; ev("pointerdown", x, y, 7); for (let i = 1; i <= 5; i++) { ev("pointermove", x + 12 * i, y, 7); await wait(20); } const went = await till(() => tune() > 0.25, 1500); ev("pointercancel", x + 60, y, 7); out[nm + n] = went && await till(() => is(0.2), 1500) && await stays(0.2) && !drag && !rx.tune; off(); }
      }
      // (the same with a step chosen: no lock is left on it; one it had is as it was)
      { await put(0.2); const locks = () => (clipOf(model, T, 5).locks || []).filter((l) => l[2] === RXP.TUNE).map((l) => l[0] + ":" + (+l[3]).toFixed(2)).join(), go = async () => { const q = dial(), x = q.x + (q.w >> 1), y = q.y + 8; ev("pointerdown", x, y, 7); for (let i = 1; i <= 5; i++) { ev("pointermove", x + 12 * i, y, 7); await wait(20); } const went = await till(() => locks() !== was, 1500); ev("pointercancel", x + 60, y, 7); const r = went && await till(() => locks() === was, 1500); off(); return r; };
        send("w_toggle", T, 5, 4, 62); await wait(200); lockStep = 4; lockSet.clear(); lockSet.add(4); frame1(); let was = ""; out.brokenStep = await go(); send("w_lockput", T, 5, 4, src().id, RXP.TUNE, 0.4); await till(() => locks() === "4:0.40"); was = locks(); await wait(100); frame1(); out.brokenLock = was === "4:0.40" && await go(); send("w_lockdel", T, 5, 4, 0, -1); lockStep = -1; lockSet.clear(); send("w_toggle", T, 5, 4, 62); await wait(200); off(); }
      // ---- a pad held by a finger is a pad: no list, however long
      { const [x, y] = mid(pad("in", 1)); ev("pointerdown", x, y, 7); await rest(700); out.padHeld = !menu && rx.V.held === 2; ev("pointerup", x, y, 7); await rest(200); out.padHeld = out.padHeld && !menu && rx.down.size === 0; off(); }
      // ---- a KEPT pad that holds something, and a hand that does not finish
      { const [x, y] = mid(pad("kept", 0)), mom = () => { const m = rxMoment(T, 0); return m ? m.tune.toFixed(2) : ""; }; await put(0.3); ev("pointermove", x, y); ev("pointerdown", x, y); await rest(420); ev("pointerup", x, y); out.kept = await till(() => mom() === "0.30"); off(); await put(0.8);
        ev("pointerdown", x, y, 7); await wait(80); ev("pointercancel", x, y, 7); out.keptBroken = await stays(0.8, 400); off(); await put(0.8);
        ev("pointerdown", x, y, 7); await wait(40); ev("pointerdown", BWID + 12, SY + 6, 108); await wait(40); ev("pointerup", x, y, 7); ev("pointerup", BWID + 12, SY + 6, 108); out.keptTwo = await stays(0.8, 400); two = null; off(); await put(0.8);
        { const [a, b] = mid(pad("in", 3)); ev("pointerdown", x, y, 7); await wait(40); ev("pointerdown", a, b, 108); await wait(40); ev("pointerup", x, y, 7); ev("pointerup", a, b, 108); out.keptPad = await stays(0.8, 400) && rx.down.size === 0 && rx.fingers.size === 0; off(); await put(0.8); }
        for (const [nm, id] of [["keptOff", 1], ["keptOffFinger", 7]]) { ev("pointermove", x, y, id); ev("pointerdown", x, y, id); await wait(40); ev("pointermove", x + 6, y - 50, id); ev("pointermove", x + 40, y - 90, id); await wait(40); ev("pointerup", x + 40, y - 90, id); out[nm] = await stays(0.8, 400); off(); await put(0.8); }
        ev("pointermove", x, y); ev("pointerdown", x, y); await wait(40); ev("pointermove", x + 40, y - 90); await rest(1650); out.keptLong = mom() === "0.30"; ev("pointerup", x + 40, y - 90); await wait(150); out.keptLong = out.keptLong && mom() === "0.30"; off();
        ev("pointerdown", x, y, 7); await wait(60); ev("pointermove", x + 3, y + 2, 7); ev("pointerup", x + 3, y + 2, 7); out.keptTap = await till(() => is(0.3), 1500); off(); }
      // ---- another track chosen while the dial or the picture is held: nothing of it changes, whatever its instrument (a second radio too)
      { send("w_tracktype", 7, 0, 1); send("w_engine", 7, 13, 0); await till(() => isRadio(7)); const vals = (t) => JSON.stringify(src(t).p || {}); for (const [nm, h, to] of [["other", dial, 1], ["otherPic", pic, 1], ["otherRadio", dial, 7]]) { select(T, 5); await wait(150); frame1(); if (!big()) bigToggle("src"); await put(0.2); const q = h(), x = q.x + 60, y = q.y + 8, was = vals(to); ev("pointermove", x, y); ev("pointerdown", x, y); ev("pointermove", x + 20, y); await wait(60); select(to, 0); await wait(150); frame1(); const mine = tune(); for (let i = 3; i < 9; i++) { ev("pointermove", x + 20 * i, y); await wait(20); } await wait(150); ev("pointerup", x + 180, y); await wait(200); frame1(); out[nm] = vals(to) === was && tune() === mine && !rx.tune; off(); }
        select(T, 5); send("w_tracktype", 7, 4, 0); await wait(200); frame1(); if (!big()) bigToggle("src"); await wait(100); off(); }
      // ---- the station chosen for a sound: let go once it is there, or the browser shut; a sound let go nowhere is not guessed a place
      { const item = (w, i) => sampleItem(w, { builtin: i }, ""), choose = async (k) => { ui.bopen = false; browseTo("SOUNDS"); frame1(); rxStationMenu({ x: 200, y: 200 }, k); const q = menu.items.find((i) => i.label === "A SOUND..."); menu = null; q.pick(); await rest(80); return rxPlaced(T) === k && ui.bopen; };
        out.chosen = await choose(2); loadOn(item("KICK", 0), T); out.placed = await till(() => path(2) === "builtin:0") && await till(() => !proj.rxPlace, 1500); const h = pic(); mouse = { x: h.x + 40, y: h.y + 20 }; browserDrop(item("SNARE", 1), T, -1); await wait(250); out.once = path(2) === "builtin:0" && /WHICH STATION\?/.test(heard()); off();
        await choose(3); await rest(120); const still = rxPlaced(T) === 3; ui.bopen = false; frame1(); await till(() => !proj.rxPlace, 800); out.shut = still && !proj.rxPlace; loadOn(item("SNARE", 1), T); await wait(250); out.shut = out.shut && long(3) === 0;
        { const q = pad("in", 4); mouse = { x: q.x + 5, y: q.y + 5 }; rxDropAt(T); const at1 = rxPlaced(T); await loadFile(new File(["no sound"], "BAD.wav")); out.unread = at1 === 4 && !proj.rxPlace && /COULD NOT READ/.test(heard()); rxDropAt(T); loadHostFile(T, "x".repeat(170), "LONG"); out.unread = out.unread && !proj.rxPlace; off(); } }
      // ---- a sound that is refused: the station's own file stays the page's, and an export has it. The next one the engine takes is kept
      { const sine = (n, ch, hz) => { const f = new Float32Array(n * ch); for (let c = 0; c < ch; c++) for (let i = 0; i < n; i++) f[c * n + i] = 0.4 * Math.sin(i * hz * 2 * Math.PI / 44100) * Math.exp(-(i % 11025) / 3000); return f; }, file = (nm, secs, ch) => new File([wavFloat(sine(44100 * secs, ch, 220), 44100, ch)], nm + ".wav", { type: "audio/wav" }), mine = (k) => { const q = userSamples.get(T + ":" + k); return q ? q.name + " " + Math.round(q.data.byteLength / 4 / 44100 / q.ch) : ""; }, load = async (k, nm, secs) => { proj.rxPlace = { t: T, k, drop: true }; await loadFile(file(nm, secs, secs > 9 ? 2 : 1)); };
        await load(0, "SMALL", 1); await till(() => mine(0) === "SMALL 1", 3000); await load(1, "BIGA", 55); await till(() => long(1) > 0); await till(() => mine(1) === "BIGA 55", 3000); out.taken = mine(0) === "SMALL 1" && mine(1) === "BIGA 55"; await load(0, "BIGB", 55); out.refused = await till(() => /The radio holds 95 seconds/i.test(heard()), 4000); await wait(200); out.refusedKept = mine(0) === "SMALL 1" && path(0).startsWith("page:SMALL") && !proj.fileWaits.length; if (!out.refusedKept) out.refusedSaw = [mine(0), path(0)];
        const bytes = await stProject(), got = new Map(); for (const r of refsOf(model).filter((q) => q.t === T)) { const q = userSamples.get(r.t + ":" + r.slot); if (q) got.set(r.t + ":" + r.slot, { file: fileFor(q.name, new Float32Array(q.data)), bytes: wavFloat(new Float32Array(q.data), 44100, q.ch) }); } const b = bundle(bytes, got, "x"); out.export = [...got.values()].some((q) => /SMALL/.test(q.file)) && ![...got.values()].some((q) => /BIGB/.test(q.file)) && b.lost.filter((r) => r.t === T).length === 0;
        await load(0, "OTHER", 2); out.next = await till(() => mine(0) === "OTHER 2" && path(0).startsWith("page:OTHER"), 3000); send("w_undo", 0); out.nextUndone = await till(() => path(0).startsWith("page:SMALL") && mine(0) === "SMALL 1", 4000); }
      // ---- the words: how a station gets a sound, for a mouse and for a finger; a project whose scenes hold no clip of another track
      { const tips = () => { frame1(); return [(pad("in", 1) || {}).tip || "", (pad("bits", 1) || {}).tip || ""]; }, RC = "Right-click for a sound of its own", HO = "Hold its number on the dial for a sound of its own"; lastPtr = "mouse"; const a = tips(); lastPtr = "touch"; const b = tips(); out.words = a.every((w) => w.includes(RC) && !w.includes(HO)) && b.every((w) => w.includes(HO) && !w.includes(RC)); proj.rxPlace = null; rxTakes(T); const c = heard(); lastPtr = "mouse"; rxTakes(T); out.which = /HOLD ITS NUMBER ON THE DIAL/.test(c) && /RIGHT-CLICK THE PAD/.test(heard()); off(); }
      // ---- the pads' layout by its name: an instrument's own only with that instrument
      { if (big()) bigToggle("src"); ui.keys = true; const nm = () => { frame1(); const h = hits.find((q) => typeof q.tip === "string" && q.tip.startsWith("Layout: ")); return h ? h.tip.slice(8).split(",")[0] : "?"; }, seen = []; for (const [en, lay] of [[13, 6], [12, 5], [10, 4]]) { send("w_tracktype", T, 0, 1); send("w_engine", T, en, 0); await till(() => model.tracks[T].layout === lay, 2000); const a = keyLayOf(T); send("w_tracktype", T, 1, 0); await till(() => model.tracks[T].type === 1, 2000); await wait(150); frame1(); seen.push(a === lay && model.tracks[T].layout === lay && keyLayOf(T) === 0 && nm() === "iso key" ? "" : [en, a, model.tracks[T].layout, keyLayOf(T), nm()].join("/")); } out.layouts = seen.join("") === "" || seen.join(" "); ui.keys = false; }
    } finally { node.port.postMessage = post; }
    projectReplaced("w_newempty", "AN EMPTY PROJECT"); await wait(600); send("w_tracktype", T, 0, 1); send("w_engine", T, 13, 0); await till(() => isRadio(T)); select(T, 0); rxSceneMenu({ x: 100, y: 100 }, T, 0); out.noScene = heard() === "NO SCENE HOLDS A CLIP OF ANOTHER TRACK YET." && !menu;
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["shown", ...["", "Big"].flatMap((n) => ["tap", "number", "numberStays", "two", "twoPic", "broken", "brokenPic"].map((q) => q + n)), "brokenStep", "brokenLock", "padHeld", "kept", "keptBroken", "keptTwo", "keptPad", "keptOff", "keptOffFinger", "keptLong", "keptTap", "other", "otherPic", "otherRadio", "chosen", "placed", "once", "shut", "unread", "taken", "refused", "refusedKept", "export", "next", "nextUndone", "words", "which", "layouts", "noScene"];
    out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.rad808handsResult = out; console.log("BAD RECEPTION'S HANDS page check", JSON.stringify(out));
    return out;
  },
  // BAD RECEPTION put in view on track t (docs/M0-AUDIT.md 808): its rack, or its large view, on the project that is open. For a look from the console. -> what is drawn of it
  rad808look: async (t = 6, big = false, preset = 0) => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), frame1 = () => draw(performance.now());
    setArrange(false); ui.tab = 0; ui.keys = false; bigKey = ""; menu = null; select(t, Math.max(0, tr(t).clip));
    if (!isRadio(t)) { send("w_tracktype", t, 0, 1); await wait(200); send("w_engine", t, 13, preset); await wait(500); }
    frame1(); const r = devRects.find((d) => d.kind === "sound"); if (r) scrollX = Math.max(0, r.x + scrollX - BWID - 26); if (big) bigToggle("src");
    await wait(400); frame1();
    const o = devRects.find((d) => d.kind === "sound"); return { radio: isRadio(t), drawn: !!rx.V, box: o ? [o.x, o.y, o.w, o.h] : null, W, H, FW, faults: drawFaults, V: rx.V ? { a: rx.V.a, m: rx.V.m, r: rx.V.r, q: rx.V.q, st: [...rx.V.st] } : null };
  },
  // The roll's BEND (docs/M0-AUDIT.md 809; docs/mockups/note-bends/): each note's own bend and pressure. The bar and where it is not; both ends, by mouse and
  // by finger, by semitones and with Shift by tenths, one step of undo a drag; IN and OUT; the right end caught by the next chord, round the loop, and pulled
  // back; several notes as one; a click, a second click, a double click, Shift and a box; the eight numbers, and the track's for new notes; the lane's two
  // halves; the first pressure's mapping, and one where notes have some or a hand took it away; the first drag on a linked item of the timeline; a note a few dots long; what does not bend; drags broken off; a change from elsewhere; the keys; NOTES; a phone. part: some of them alone, by
  // its name in `parts`. -> fdSelfTest.shape809Result
  shape809: async (part = "") => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 3000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(20); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const T = 1, C = 5, D = SHAPE, notes = () => clipOf(model, T, C).notes || [], text1 = () => JSON.stringify([...notes()].sort((a, b) => a[0] - b[0] || a[2] - b[2])), val = (s, p) => shapeOf(nbIn(notes(), s, p) || []), is = (s, p, d, v) => Math.abs(val(s, p)[d] - v) < 0.001;
    const ev = (type, x, y, o = {}) => { const r = cv.getBoundingClientRect(), id = o.id || 1; cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, shiftKey: !!o.shift, pointerId: id, pointerType: id > 1 ? "touch" : "mouse", isPrimary: id < 3, bubbles: true })); };
    const roll = () => { frame1(); return hits.find((h) => h.nbRoll); }, G = () => (roll() || {}).nbRoll, num = (d) => { frame1(); return hits.find((h) => h.nbNum === d); }, lane = () => { frame1(); return hits.find((h) => h.nbLane); }, hitOf = (w) => { frame1(); return hits.find((h) => (h.tip || "").startsWith(w)); };
    const away = () => { mouse = { x: 2, y: H - 2 }; frame1(); }, mid = (h) => [h.x + (h.w >> 1), h.y + (h.h >> 1)];
    const end = (s, p, d) => { const g1 = G(), n = g1.notes.find((q) => q.s === s && q.p === p), e = nbEnds(g1, n, g1.on(n)).find((q) => q.d === d); return e ? [Math.round(e.x) + g1.ox, Math.floor(e.y)] : null; }, body = (s, p) => { const g1 = G(), n = g1.notes.find((q) => q.s === s && q.p === p), o = nbGeo(g1, n); return [o.x0 + Math.round(Math.min(o.w, o.own) * 0.5) + g1.ox, Math.floor(nbY(g1, p))]; };
    // a press at a, on to each place of b, and let go there. hold: not let go
    const pull = async (a, b, o = {}) => { let [x, y] = a; ev("pointermove", x, y, o); frame1(); ev("pointerdown", x, y, o); frame1(); for (const [x1, y1] of Array.isArray(b[0]) ? b : [b]) { const n = o.steps || 6; for (let i = 1; i <= n; i++) { ev("pointermove", x + (x1 - x) * i / n, y + (y1 - y) * i / n, o); frame1(); } x = x1; y = y1; await wait(20); } if (!o.hold) { ev("pointerup", x, y, o); frame1(); } return [x, y]; };
    const click = (a, o) => { ev("pointermove", a[0], a[1], o); frame1(); ev("pointerdown", a[0], a[1], o); frame1(); ev("pointerup", a[0], a[1], o); frame1(); }, apart = () => { lastClick = { key: "", t: 0 }; };
    const key = (k, o = {}) => dispatchEvent(new KeyboardEvent("keydown", { key: k, bubbles: true, cancelable: true, ...o })), CMD1 = MAC ? { metaKey: true } : { ctrlKey: true };
    const chosen = () => nbChosen(T, C).map((n) => n[0] + ":" + n[2]).sort().join(" "), RH = () => G().RH;
    const undo = async (was) => { gest.begin(); send("w_undo", 0); return till(() => text1() === was); }, redo = async (is1) => { send("w_undo", 1); return till(() => text1() === is1); };
    const scene = async (what, pick = [], bend = true) => { ui.botH = 400; await window.fdSelfTest.shape809look(what, pick, bend, T); apart(); frame1(); };
    let count = 0, group = -1, gap = null; const post = node.port.postMessage; node.port.postMessage = function (m, x) { if (gap) { gap.push([m, x]); if (m && m.name === "NOTE_SHAPE") count++; return; } if (m && /^(NOTE_SHAPE|SHAPE_DEF)$/.test(m.name)) count++; if (m && m.name === "NOTE_GROUP") group = m.k.a; return post.call(this, m, x); };
    const put = (...a) => { gest.begin(); send(...a); gest.begin(); };      // (a step of undo of its own, as another page's or the Move's is)
    const newInst = async () => { send("w_engine", T, 2, 0); await till(() => tr(T).engine === 2); send("w_engine", T, 0, 0); return till(() => tr(T).engine === 0 && nbDoes().heard === 3); };      // another instrument, that nothing is mapped on yet, nor taken away by hand
    const arrives = () => { const l = gap || []; gap = null; for (const q of l) node.port.postMessage(...q); };      // gap: what is sent to the engine waits there, as on one far away, until this
    const parts = {
      bar: async () => {
        await scene("plain", [], false); out.barNotes = !!hitOf("Notes: ") && !!hitOf("BEND\n") && !roll(); click(mid(hitOf("BEND\n"))); await wait(30); out.barOn = nbOn(T) && !!roll() && /^BEND: DRAG A NOTE'S ENDS/.test(heard());
        click(mid(hitOf("Notes: "))); out.barOff = !nbOn(T) && !roll() && /^NOTES: /.test(heard()); ui.rbend = 1; select(0, 0); await wait(120); out.barKit = tr(0).type === 2 && !hitOf("BEND\n") && !roll() && !lane();
        selectStrip(0); await wait(120); out.barStrip = showMaster && !hitOf("BEND\n") && !roll() && !lane(); showMaster = false; strip = -1; select(T, C); await wait(120); out.barBack = !!roll() && !!lane() && !!num(0);
      },
      mapping: async () => {                             // a pressure set where nothing hears it: what is said of its mapping is what the command answers, whatever pressures the notes had
        await scene("plain", []); await newInst(); const maps = () => (model.tracks[T].maps || []).filter((m) => m[2] === ML_EXP && m[3] === 3), told = () => (/^PRESSURE NOW MOVES /.test(heard()) ? "moves" : /NOTHING IS MAPPED TO PRESSURE\.$/.test(heard()) ? "none" : "?" + heard()), px = 9 * FW / cv.getBoundingClientRect().width;
        const more = async (n) => { away(); const v = val(0, 67)[D.PRESS1], [x, y] = mid(num(D.PRESS1)); await pull([x, y], [x, y - Math.round(n * px + Math.sign(n))], { steps: 8 }); await till(() => val(0, 67)[D.PRESS1] !== v); await wait(250); frame1(); return told(); };
        notesSet(T, C, [nKey(0, 67)]); out.hadSome = nbDoes().heard === 3 && !maps().length && val(4, 60)[D.PRESS1] === 50; const w = await more(4); out.hadSome = out.hadSome && w === (maps().length ? "moves" : "none"); out.hadSaid = w;
        if (!maps().length) { for (const s of [0, 4, 8, 12]) for (const d of [D.PRESS0, D.PRESS1]) send("w_noteshape", T, C, s, -1, d, 0); await till(() => is(12, 70, D.PRESS1, 0) && is(0, 67, D.PRESS1, 0)); out.firstSaid = await more(4) === "moves"; } out.hasOne = maps().length === 1 && nbDoes().heard === 2;
        for (const m of maps()) send("w_map", T, m[0], m[1], m[2], m[3], 4, 0); await till(() => !maps().length && nbDoes().heard === 3); const w2 = await more(4); out.handTook = w2 === "none" && !maps().length; if (!out.handTook || !out.hadSome) out.tookSaw = [w, w2, maps().length].join(" | ");      // (a hand took it away: none is made again, and it is said)
      },
      ends: async () => {
        await scene("plain", [[0, 67]]);
        for (const [nm, id] of [["mouse", 1], ["finger", 7]]) {
          const was = text1(), a = end(0, 67, D.START); await pull(a, [a[0], a[1] - 2 * RH()], { id }); out[nm + "Start"] = await till(() => is(0, 67, D.START, 2)) && heard() === "START +2, G4 OF STEP 1."; const now1 = text1(); out[nm + "Undo"] = await undo(was) && await redo(now1) && await undo(was);
          const b = end(0, 67, D.END); await pull(b, [b[0], b[1] + 3 * RH()], { id }); out[nm + "End"] = await till(() => is(0, 67, D.END, -3)) && is(0, 67, D.START, 0) && val(0, 67)[D.NEXT] === 0; if (!out[nm + "End"]) out[nm + "Saw"] = val(0, 67).join(); await undo(was); away();
        }
        { const a = end(0, 67, D.START), was = text1(); await pull(a, [a[0], a[1] - RH() - 3], { shift: true }); out.tenths = await till(() => { const v = val(0, 67)[D.START]; return v > 1 && v < 2 && v % 1 !== 0; }); out.tenthsV = val(0, 67)[D.START]; await undo(was); }
        { const a = end(0, 67, D.START), was = text1(); put("w_noteshape", T, C, 12, 62, D.CURVE, 40); await till(() => is(12, 62, D.CURVE, 40)); await pull(a, [[a[0], a[1] - RH()], a]); await wait(80); gest.begin(); send("w_undo", 0); await wait(80); send("w_undo", 0); out.backAgain = await till(() => text1() === was); }      // (there and back: its own step, nothing else)
        { const was = text1(), a = end(0, 67, D.START), p0 = count; await pull(a, [a[0] + 9, a[1]]); await wait(60); out.nothing = text1() === was && count === p0; }      // (moved along, not up: nothing is sent)
        { const g1 = G(), n = g1.notes.find((q) => q.s === 4 && q.p === 60), e = nbEnds(g1, n, false).find((q) => q.d === D.END), a = [Math.round(e.x) + g1.ox, Math.floor(e.y)], was = text1(); await pull(a, [a[0], a[1] - RH()]); out.unchosen = await till(() => is(4, 60, D.END, 1)) && chosen() === "4:60" && is(0, 67, D.END, 0); await undo(was); }
        { const was = text1(), a = end(4, 60, D.END); await pull(a, [a[0], a[1] - 60 * RH()]); out.most = await till(() => is(4, 60, D.END, 24)); await undo(was); }
      },
      inout: async () => {
        await scene("plain", [[0, 63]]); out.noKnees = !end(0, 63, D.IN) && !end(0, 63, D.OUT); send("w_noteshape", T, C, 0, 63, D.START, 2); send("w_noteshape", T, C, 0, 63, D.END, -2); await till(() => is(0, 63, D.END, -2)); const o = nbGeo(G(), G().notes.find((q) => q.s === 0 && q.p === 63));
        { const a = end(0, 63, D.IN); await pull(a, [a[0] + Math.round(o.w * 0.15), a[1]]); out.in = await till(() => is(0, 63, D.IN, 40)) && /^IN 40% OF THE NOTE, D#4 OF STEP 1\.$/.test(heard()); if (!out.in) out.inSaw = [val(0, 63).join(), heard()]; }
        { const a = end(0, 63, D.OUT); await pull(a, [a[0] + Math.round(o.w * 0.3), a[1]]); out.out = await till(() => is(0, 63, D.OUT, 10)) && /^OUT 10%/.test(heard()); if (!out.out) out.outSaw = [val(0, 63).join(), heard()]; }
        { const a = end(0, 63, D.OUT); await pull(a, [a[0] + o.w, a[1]]); out.least = await till(() => is(0, 63, D.OUT, 5)); }
      },
      next: async () => {
        await scene("plain", [[0, 67]]); const was = text1(), a = end(0, 67, D.END), g1 = G(), x4 = Math.round(g1.xOf(4 * 24)) + g1.ox;
        await pull(a, [x4 + 5, a[1]], { hold: true }); out.catch = await till(() => val(0, 67)[D.NEXT] === 1) && /^END: GLIDES TO F4, G4 OF STEP 1\.$/.test(heard()); if (!out.catch) out.catchSaw = [val(0, 67).join(), heard()]; ev("pointermove", a[0], a[1] - RH()); frame1(); out.letBack = await till(() => val(0, 67)[D.NEXT] === 0 && is(0, 67, D.END, 1)); ev("pointermove", x4 + 6, a[1]); frame1(); ev("pointerup", x4 + 6, a[1]); frame1(); out.again = await till(() => val(0, 67)[D.NEXT] === 1); out.nextUndo = await undo(was);
        notesSet(T, C, [nKey(12, 70)]); const b = end(12, 70, D.END), g2 = G(); await pull(b, [g2.gx + g2.gwid + g2.ox + 6, b[1]]); out.round = await till(() => val(12, 70)[D.NEXT] === 1) && /^END: GLIDES TO G4, A#4 OF STEP 13\.$/.test(heard()); if (!out.round) out.roundSaw = [val(12, 70).join(), heard()];
        { send("w_stepclear", T, C, 0); send("w_noteshape", T, C, 12, 62, D.END, 0); notesSet(T, C, [nKey(12, 62)]); await till(() => !nbIn(notes(), 0, 67)); const f = end(12, 62, D.END), g3 = G(); await pull(f, [g3.gx + g3.gwid + g3.ox + 6, f[1]]); out.roundFar = await till(() => val(12, 62)[D.NEXT] === 1) && /^END: GLIDES TO G#3, D4 OF STEP 13\.$/.test(heard()); if (!out.roundFar) out.farSaw = [val(12, 62).join(), heard()]; send("w_noteput", T, C, 0, 67, 100, 96); await till(() => nbIn(notes(), 0, 67)); notesSet(T, C, [nKey(12, 70)]); }      // (the next chord lies past the loop's end: the edge catches)
        { const n = G().notes.find((q) => q.s === 12 && q.p === 70), e = nbEnds(G(), n, true).find((q) => q.d === D.END); out.blue = e.c === NBBLUE && e.o.end === -3; const c1 = end(12, 70, D.END); await pull(c1, [c1[0], c1[1] - 2 * RH()]); out.offIt = await till(() => val(12, 70)[D.NEXT] === 0 && is(12, 70, D.END, -1)); if (!out.offIt) out.offSaw = val(12, 70).join(); }
      },
      several: async () => {
        await scene("plain", [[0, 60], [0, 63], [0, 67]]); put("w_noteshape", T, C, 0, 60, D.END, -4); await till(() => is(0, 60, D.END, -4)); const was = text1(), a = end(0, 67, D.END); await pull(a, [a[0], a[1] - 2 * RH()]); out.relative = await till(() => is(0, 67, D.END, 2) && is(0, 63, D.END, 2) && is(0, 60, D.END, -2)) && heard() === "END +2, 3 NOTES."; out.relUndo = await undo(was);
        const b = end(0, 67, D.END), g1 = G(); await pull(b, [Math.round(g1.xOf(96)) + g1.ox + 5, b[1]]); out.allNext = await till(() => [60, 63, 67].every((p) => val(0, p)[D.NEXT] === 1)); out.allUndo = await undo(was);
      },
      choose: async () => {
        await scene("plain"); const was = text1(); click(body(0, 63)); out.click = chosen() === "0:63" && heard() === "D#4 OF STEP 1 IS CHOSEN."; apart(); click(body(0, 63)); out.clickOff = chosen() === "" && heard() === "NO NOTE IS CHOSEN."; apart(); click(body(4, 60)); click(body(4, 60)); out.dbl = chosen() === "4:56 4:60 4:65" && heard() === "3 NOTES ARE CHOSEN.";
        apart(); click(body(0, 60), { shift: true }); out.shift = chosen() === "0:60 4:56 4:60 4:65"; apart(); click(body(4, 60), { shift: true }); out.shiftOff = chosen() === "0:60 4:56 4:65"; apart(); mods = { shift: false, cmd: false }; shiftHeld = false;
        { const g1 = G(), y = Math.floor(nbY(g1, 72)), x = Math.round(g1.xOf(180)) + g1.ox; click([x, y]); out.empty = chosen() === "" && text1() === was; apart(); await pull([Math.round(g1.xOf(196)) + g1.ox, Math.floor(nbY(g1, 71))], [Math.round(g1.xOf(250)) + g1.ox, Math.floor(nbY(g1, 64))]); out.box = chosen() === "8:65 8:70" && !proj.noteBox; if (!out.box) out.boxSaw = chosen(); }
        { const a = body(8, 65); await pull(a, [a[0] + 20, a[1] - 20]); await wait(60); out.bodyStays = text1() === was; } notesSet(T, C, [nKey(4, 65)]); ui.rbend = 0; frame1(); out.shared = !!proj.selNote && proj.selNote.s === 4 && proj.selNote.p === 65; ui.rbend = 1;
      },
      numbers: async () => {
        const px = () => 9 * FW / cv.getBoundingClientRect().width, drag1 = async (d, n, o) => { const [x, y] = mid(num(d)); await pull([x, y], [x, y - Math.round(n * px() + Math.sign(n))], { steps: 12, ...o }); };
        await scene("one", [[0, 67]]); out.shown = NBNAME.every((q, d) => !!num(d)); const was = text1();
        await drag1(D.START, 3); out.numStart = await till(() => is(0, 67, D.START, 3)) && heard() === "START +3, G4 OF STEP 1."; out.numUndo = await undo(was); await drag1(D.IN, 2); out.numIn = await till(() => is(0, 67, D.IN, 35)); await undo(was); await drag1(D.CURVE, -4); out.numCurve = await till(() => is(0, 67, D.CURVE, -40)); await undo(was);
        await drag1(D.END, 5, { shift: true }); out.numTenths = await till(() => is(0, 67, D.END, 2.5)); if (!out.numTenths) out.numSaw = val(0, 67).join(); await undo(was); mods = { shift: false, cmd: false }; shiftHeld = false; apart(); click(mid(num(D.NEXT))); out.numNext = await till(() => val(0, 67)[D.NEXT] === 1); apart(); click(mid(num(D.NEXT))); out.numNextOff = await till(() => val(0, 67)[D.NEXT] === 0); await undo(text1());
        apart(); click(mid(num(D.OUT))); click(mid(num(D.OUT))); out.numPlain = await till(() => is(0, 67, D.OUT, 40)); apart(); { const [x, y] = mid(num(D.PRESS0)); await pull([x, y], [x, y - 200], { steps: 12 }); out.numMost = await till(() => is(0, 67, D.PRESS0, 100)); }
        notesSet(T, C, [nKey(0, 67), nKey(4, 65), nKey(0, 60)]); frame1(); out.numDiffer = /^Start: .* Of 3 notes: VARIES/.test(num(D.START).tip); await drag1(D.START, 1); out.numEach = await till(() => is(0, 67, D.START, 1) && is(4, 65, D.START, -1) && is(0, 60, D.START, 1)) && heard() === "START VARIES, 3 NOTES.";
        notesSet(T, C, []); const w2 = text1(), def = () => defShapeOf(model.tracks[T]); out.numNew = / For new notes: 0/.test(num(D.START).tip); await drag1(D.START, -2); out.newStart = await till(() => def()[D.START] === -2) && heard() === "START -2, FOR NEW NOTES." && text1() === w2;
        send("w_toggle", T, C, 14, 72); out.newNote = await till(() => is(14, 72, D.START, -2)); send("w_toggle", T, C, 14, 72); apart(); click(mid(num(D.START))); click(mid(num(D.START))); out.newPlain = await till(() => def()[D.START] === 0); send("w_shapedef", T, -1); await wait(60);
        out.lowSaw = []; for (const b of [400, 340, 300, 260, 220, 180, 140]) {      // a low lower half: what is over them gives way, then their own last rows; none lies on another thing
          ui.botH = b; frame1(); const N = hits.filter((h) => h.nbNum !== undefined), under = lane() ? lane().y : H, on = hits.filter((h) => h.nbNum === undefined && h.w < 90 && N.some((q) => h.x < q.x + q.w && q.x < h.x + h.w && h.y < q.y + q.h && q.y < h.y + h.h));
          out.lowSaw.push(b + ":" + N.length); if (on.length || N.length % 2 || N.some((q) => q.y + q.h > under)) out.low = false; }
        out.low = out.low !== false && out.lowSaw[0] === "400:8"; ui.botH = 400; frame1();
      },
      lane: async () => {
        await scene("plain", []); await newInst(); for (const s of [0, 4, 8, 12]) for (const d of [D.PRESS0, D.PRESS1]) send("w_noteshape", T, C, s, -1, d, 0); await till(() => is(12, 70, D.PRESS1, 0)); const L = () => lane(), at = (s) => L().nbLane.find((q) => q.s === s), y = (v) => L().y + L().h - 2 - Math.round(v * (L().h - 6)), X = (s, f) => Math.round(at(s).x + at(s).w * f) + G().ox;
        out.laneName = ((h) => !!h && h.y >= L().y && h.y + h.h <= L().y + L().h)(hitOf("The first lane is the notes' pressure")); const m0 = (model.tracks[T].maps || []).length, was = text1();
        await pull([X(4, 0.75), y(0)], [X(4, 0.75), y(1)], { hold: true }); out.right = await till(() => [56, 60, 65].every((p) => is(4, p, D.PRESS1, 100) && is(4, p, D.PRESS0, 0))) && /^PRESS END 100%, 3 NOTES\.$/.test(heard()); if (!out.right) out.rightSaw = [val(4, 60).join(), heard()]; ev("pointerup", X(4, 0.75), y(1)); frame1();
        out.mapped = await till(() => (model.tracks[T].maps || []).length === m0 + 1) && await till(() => /^PRESSURE NOW MOVES [A-Z ]+: AN ORDINARY MAPPING/.test(heard())) && nbDoes().heard === 2; if (!out.mapped) out.mappedSaw = [heard(), JSON.stringify(model.tracks[T].maps)];
        out.laneUndo = await undo(was) && (model.tracks[T].maps || []).length === m0; notesSet(T, C, [nKey(8, 65)]); await pull([X(8, 0.2), y(0)], [X(8, 0.2), y(0.4)]); out.left = await till(() => is(8, 65, D.PRESS0, 40)) && is(8, 70, D.PRESS0, 0) && is(8, 65, D.PRESS1, 0); if (!out.left) out.leftSaw = [val(8, 65).join(), val(8, 70).join()];
        { const w2 = text1(), sent = count; click([X(0, 0.2), y(1)]); await wait(60); out.laneClick = text1() === w2 && count === sent; } ui.rbend = 0; frame1(); out.laneBack = !lane() && !!hitOf("Lane "); ui.rbend = 1;
        const kept = ui.llh, tall = () => lane().h + 1, edge = (n) => hitOf("Lane " + n + " is "); ui.llh = [0, 30]; out.tall = tall() === NBTALL && edge(2).y - edge(1).y === NBTALL && / 34 to 72/.test(edge(1).tip) && ui.llh.join() === "0,30"; if (!out.tall) out.tallSaw = [tall(), edge(1).tip, edge(2).y - edge(1).y];
        { notesSet(T, C, [nKey(8, 65)]); const got = new Set(), x = X(8, 0.2), y0 = L().y + L().h + 3; ev("pointermove", x, y0 - 8); frame1(); ev("pointerdown", x, y0 - 8); frame1(); for (let q = y0; q >= L().y - 3; q--) { ev("pointermove", x, q); frame1(); const m = /^PRESS START (\d+)%/.exec(heard()); if (m) got.add(+m[1]); } ev("pointerup", x, L().y); frame1(); out.everyFive = [...got].sort((a, b) => a - b).join() === Array.from({ length: 21 }, (_, i) => i * 5).join(); if (!out.everyFive) out.fiveSaw = [...got].join(); }
        { const a = () => [G().gx + 40 + G().ox, edge(1).y + 1]; await pull(a(), [a()[0], a()[1] + 9]); out.edgeDown = ui.llh[0] === 0 && tall() === NBTALL; await pull(a(), [a()[0], a()[1] - 10]); out.edgeUp = ui.llh[0] === NBTALL + 10 && tall() === NBTALL + 10; ui.llh = [0, 30]; }
        ui.rbend = 0; frame1(); out.notesLane = edge(2).y - edge(1).y === 22; ui.rbend = 1; ui.llh = [];
        { let few = 0, many = 0; for (let b = 400; b >= 150; b -= 10) { ui.botH = b; frame1(); if (!lane()) continue; const rows = Math.round(G().ghei / RH()); if (tall() === NBTALL) { many++; if (rows < 10) out.tenRows = false; } else { few++; if (tall() !== 22 || rows >= 12) out.tenRows = false; } } out.tenRows = out.tenRows !== false && few > 0 && many > 0; out.tenSaw = [few, many]; ui.botH = 400; }
        ui.llh = kept; frame1();
      },
      others: async () => {
        await scene("plain", [[0, 67]]); put("w_noteshape", T, C, 0, 67, D.NEXT, 1); await till(() => val(0, 67)[D.NEXT] === 1); away(); const lost = end(0, 67, D.END), inks = (c) => { away(); const h = roll(), k = cv.width / FW, d = pix(Math.round(h.x * k), Math.round(h.y * k), Math.round(h.w * k), Math.round(h.h * k)).data, w = [1, 3, 5].map((i) => parseInt(c.slice(i, i + 2), 16)); let n = 0; for (let i = 0; i < d.length; i += 4) if (d[i] === w[0] && d[i + 1] === w[1] && d[i + 2] === w[2]) n++; return n; }; out.inks = inks(NBBLUE) > 0 && inks(NBGREEN) > 0; out.carries = nbDoes().bends && nbDoes().next === 0 && nbStrikes(T, C, [{ s: 0, p: 67 }]) === "";
        for (const [nm, n, want] of [["PLUCK", 2, 4], ["ELASTICAT", 5, 5]]) { send("w_engine", T, n, 0); out[nm.toLowerCase()] = await till(() => tr(T).engine === n && nbDoes().next === want && nbDoes().bends) && /, but it strikes the next chord: /.test(num(D.NEXT).tip); if (!out[nm.toLowerCase()]) out[nm + "Saw"] = [tr(T).engine, JSON.stringify(nbDoes())]; }
        send("w_engine", T, 13, 0); out.radio = await till(() => tr(T).engine === 13 && !nbDoes().bends && nbDoes().heard === 1); out.radioSays = / This instrument does not bend/.test(num(D.START).tip) && /^To next: the note glides on to a note of the next chord\. Of [^:]*: ON\. Click for on or off\. This instrument does not bend$/.test(num(D.NEXT).tip) && /# HERE\n- This instrument does not bend/.test(hitOf("BEND\n").tip);
        { const n = G().notes.find((q) => q.s === 0 && q.p === 67), g1 = G(), at = [lost[0], lost[1]], was = text1(), sent = count; out.radioLevel = n.sh.slice(0, 6).join() === SHAPE_PLAIN.slice(0, 6).join() && n.sh[D.PRESS0] === 50 && !G().notes.some((q) => nbEnds(g1, q, true).length) && !inks(NBBLUE) && !inks(NBGREEN) && val(0, 67)[D.NEXT] === 1;
          const ends = nbEnds({ ...g1, bends: true }, n, true).filter((e) => e.d === D.START || e.d === D.END).map((e) => [Math.round(e.x) + g1.ox, Math.floor(e.y)]); for (const w of [at, ...ends]) { await pull(w, [w[0], w[1] - 2 * RH()]); await wait(60); } out.radioStill = ends.length === 2 && text1() === was && count === sent; } send("w_engine", T, 0, 0); await till(() => tr(T).engine === 0 && nbDoes().next === 0);
        const kind = (p) => mfxKinds().find((y) => y.panel === p).kind; send("w_mfx", T, 1, 0, kind("monitor")); await till(() => mfxOf(T).length === 1); await wait(100); out.monitor = nbDoes().next === 0; send("w_mfx", T, 0, 0, kind("transpose")); out.midifx = await till(() => nbDoes().next === 1) && nbStrikes(T, C, []) === "a MIDI effect needs the note"; send("w_mfx", T, 0, 0, 0); await till(() => nbDoes().next === 0);
        put("w_notegroup", T, C, 4, 0, [[14, 0, 20, 100, 24, 0, 0, 0, 0, 25, 40, 0, 1, 0, 0, 0]]); await till(() => nbIn(notes(), 14, 20)); out.near = nbStrikes(T, C, [{ s: 14, p: 20 }]) === ""; put("w_noteput", T, C, 13, 20, 100, 24); put("w_noteput", T, C, 14, 126, 100, 24); put("w_notedel", T, C, 14, 20); await till(() => nbIn(notes(), 14, 126) && !nbIn(notes(), 14, 20));
        out.far = nbStrikes(T, C, [{ s: 13, p: 20 }]) === "it is more than 48 semitones away" && nbStrikes(T, C, [{ s: 0, p: 67 }, { s: 13, p: 20 }]) === "it is more than 48 semitones away" && nbStrikes(T, C, [{ s: 0, p: 67 }]) === "";
        { const w = NBWHY.map((q) => q.join(":")).join("|"); nbWhyIs(undefined); out.oldHost = !hitOf("BEND\n") && !roll() && !lane() && !!hitOf("All: every semitone"); nbWhyIs(w); out.oldBack = !!roll(); }
      },
      broken: async () => {
        const start = async (o = {}) => { await scene("plain", [[0, 67]]); put("w_noteshape", T, C, 12, 62, D.CURVE, 50); await till(() => is(12, 62, D.CURVE, 50)); const a = end(0, 67, D.START); return pull(a, [a[0], a[1] - 2 * RH()], { hold: true, ...o }); };
        const rest = async (nm) => { await wait(60); const one = is(0, 67, D.START, 2), told = !nbend.told, box1 = !proj.noteBox; gest.begin(); send("w_undo", 0); const u = await till(() => is(0, 67, D.START, 0)); const stray = is(12, 62, D.CURVE, 50); send("w_undo", 0); const u2 = await till(() => is(12, 62, D.CURVE, 0)); out[nm] = !drag && one && told && box1 && u && stray && u2; if (!out[nm]) out[nm + "Saw"] = [!drag, one, told, box1, u, stray, u2].map(Number).join(""); };
        { const [x, y] = await start({ id: 7 }); await till(() => is(0, 67, D.START, 2)); ev("pointercancel", x, y, { id: 7 }); frame1(); await rest("cancel"); }
        { const [x, y] = await start({ id: 7 }); await till(() => is(0, 67, D.START, 2)); ev("pointerdown", x + 60, y + 30, { id: 8 }); frame1(); ev("pointerup", x + 60, y + 30, { id: 8 }); frame1(); ev("pointerup", x, y, { id: 7 }); frame1(); await rest("second"); }
        { const a = await (async () => { await scene("plain", [[0, 67]]); put("w_noteshape", T, C, 12, 62, D.CURVE, 50); await till(() => is(12, 62, D.CURVE, 50)); return end(0, 67, D.START); })(); ev("pointerdown", a[0], a[1], { id: 7 }); frame1(); ev("pointerdown", a[0] + 60, a[1] + 30, { id: 8 }); frame1(); ev("pointermove", a[0], a[1] - 30, { id: 7 }); ev("pointerup", a[0], a[1] - 30, { id: 7 }); ev("pointerup", a[0] + 60, a[1] + 30, { id: 8 }); frame1(); await wait(80); out.secondFirst = is(0, 67, D.START, 0) && !drag; }
        { const [x, y] = await start(); await till(() => is(0, 67, D.START, 2)); const w = body(4, 60); ev("pointerdown", w[0], w[1]); frame1(); ev("pointerup", w[0], w[1]); frame1(); out.lostUp = !drag && chosen() === "4:60"; notesSet(T, C, [nKey(0, 67)]); await rest("lost"); }
        for (const [nm, go, back] of [["clip", () => select(T, 0), () => select(T, C)], ["track", () => select(2, 0), () => select(T, C)], ["mode", () => { ui.rbend = 0; }, () => { ui.rbend = 1; }], ["view", () => { ui.tab = 0; }, () => { ui.tab = 1; }]]) {
          const [x, y] = await start(); await till(() => is(0, 67, D.START, 2)); go(); await wait(60); frame1(); const other = JSON.stringify(model.tracks.map((q) => q.clips)); ev("pointermove", x, y - 30); frame1(); ev("pointermove", x, y - 40); frame1(); await wait(60); const same = JSON.stringify(model.tracks.map((q) => q.clips)) === other; back(); frame1(); ev("pointermove", x, y - 50); frame1(); ev("pointerup", x, y - 50); frame1(); await rest("mid" + nm); out["mid" + nm] = out["mid" + nm] && same;
        }
        { const [x, y] = await start(); await till(() => is(0, 67, D.START, 2)); send("w_engine", T, 13, 0); await till(() => tr(T).engine === 13 && !nbDoes().bends); frame1(); const sent = count; ev("pointermove", x, y - 30); frame1(); ev("pointerup", x, y - 30); await wait(60); out.midSound = is(0, 67, D.START, 2) && count === sent && !drag; send("w_engine", T, 0, 0); await till(() => tr(T).engine === 0 && nbDoes().bends); }
        { const [x, y] = await start(); await till(() => is(0, 67, D.START, 2)); send("w_notedel", T, C, 0, 67); await till(() => !nbIn(notes(), 0, 67)); const now1 = text1(), sent = count; ev("pointermove", x, y - 30); frame1(); ev("pointerup", x, y - 30); await wait(60); out.midGone = text1() === now1 && !drag && count === sent; }
        { const [x, y] = await start(); await till(() => is(0, 67, D.START, 2)); const p0 = proj; projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(900); const now1 = JSON.stringify(model.tracks.map((q) => q.clips)), sent = count; select(T, C); await wait(200); ev("pointermove", x, y - 30); frame1(); ev("pointerup", x, y - 30); await wait(80); out.midProject = count === sent && JSON.stringify(model.tracks.map((q) => q.clips)) === now1 && !drag && proj !== p0; if (!out.midProject) out.midProjectSaw = [proj !== p0, !drag]; }
      },
      item: async () => {                                // a linked item of the timeline: the first change gives it a clip of its own, and the drag goes on while the page has not got it yet. The engine is as far away as the check says
        const AT = 96, it = () => arrParse()[T].find((i) => i.at === AT), own = () => { const i = it(); return i && i.own ? i.clip : -1; }, of = (s, p) => shapeOf(nbIn(clipOf(model, T, own()).notes, s, p) || []), px = 9 * FW / cv.getBoundingClientRect().width;
        const laid = async (pick, more = 0) => { away(); setArrange(false); await scene("plain", []); if (more) { send("w_noteput", T, C, 13, 60, 100, 24); send("w_noteput", T, C, 14, 110, 100, 24); } send("w_noteshape", T, C, 4, 60, D.START, 2); send("w_noteshape", T, C, 4, 60, D.END, -2); if (!it()) send("w_arrlay", T, AT, 16, C, 0); await till(() => is(4, 60, D.END, -2) && !!it() && own() < 0); setArrange(true); arrShow(T, { clip: C, at: AT }); ui.tab = 1; ui.rbend = 1; await till(() => !!arrChosen() && !!roll() && G().notes.length === 12 + more); notesSet(T, C, pick.map(([s, p]) => nKey(s, p))); away(); gest.begin(); return text1(); };
        const lx = (s, u) => { const l = lane(), q = l.nbLane.find((k) => k.s === s); return Math.round(q.x + q.w * u) + G().ox; }, ly = (v) => { const l = lane(); return Math.round(l.y - 1 + l.h + 1 - 2 - v * (l.h + 1 - 7)); }, up = (n) => (a) => [a[0], a[1] - n * RH()], wide = () => nbGeo(G(), G().notes.find((q) => q.s === 4 && q.p === 60)).w;
        const all = [["Start", [[0, 67]], () => end(0, 67, D.START), up(5), [[0, 67, D.START, 5]]], ["End", [[0, 67]], () => end(0, 67, D.END), up(-3), [[0, 67, D.END, -3]]], ["In", [[4, 60]], () => end(4, 60, D.IN), (a) => [a[0] + Math.round(wide() * 0.25), a[1]], [[4, 60, D.IN, 50]]], ["Out", [[4, 60]], () => end(4, 60, D.OUT), (a) => [a[0] + Math.round(wide() * 0.25), a[1]], [[4, 60, D.OUT, 15]]],
          ["Next", [[0, 67]], () => end(0, 67, D.END), (a) => [Math.round(G().xOf(96)) + G().ox + 5, a[1]], [[0, 67, D.NEXT, 1]], up(1)], ["Two", [[0, 67], [4, 65]], () => end(0, 67, D.START), up(4), [[0, 67, D.START, 4], [4, 65, D.START, 4]]], ["Number", [[0, 67]], () => mid(num(D.START)), (a) => [a[0], a[1] - Math.round(12 * px + 1)], [[0, 67, D.START, 12]]], ["Lane", [], () => [lx(0, 0.2), ly(0.5)], () => [lx(0, 0.2), ly(1)], [60, 63, 67].map((p) => [0, p, D.PRESS0, 100])]];
        for (const [nm, pick, from, to, want, part1] of all) for (const late of [false, true]) {      // let go before the clip is there; or held on until it is, and then half the way more
          const was = await laid(pick), a = from(), b = to(a), half = part1 ? part1(a) : [Math.round((a[0] + b[0]) / 2), Math.round((a[1] + b[1]) / 2)], key1 = "item" + nm + (late ? "Late" : ""); gap = [];
          await pull(a, late ? half : b, { steps: 12, hold: true }); for (let i = 0; i < 5; i++) { frame1(); await wait(5); } const none = own() < 0 && gap.some(([m]) => m && m.name === "NOTE_SHAPE");
          if (late) { arrives(); await till(() => own() >= 0 && !!roll()); await wait(60); frame1(); ev("pointermove", b[0], b[1]); frame1(); } ev("pointerup", b[0], b[1]); frame1(); if (!late) arrives();
          const good = () => own() >= 16 && want.every(([s, p, d, v]) => Math.abs(of(s, p)[d] - v) < 0.001), came = await till(good); await wait(60); frame1(); const got = came && good(), saw = own() < 0 ? "no clip" : want.map(([s, p, d]) => of(s, p)[d]).join();
          const kept = text1() === was, there = sel.c === own() && !!roll() && !drag; gest.begin(); send("w_undo", 0); const back = await till(() => own() < 0) && !!it() && text1() === was; out[key1] = none && got && kept && there && back; if (!out[key1]) out[key1 + "Saw"] = [none, got, saw, kept, there, back].join(" ");
        }
        for (const [nm, go] of [["Track", () => select(2, 0)], ["Tab", () => { ui.tab = 0; }], ["Mode", () => { ui.rbend = 0; }]]) {      // something else shown before the clip is there: over, as ever
          await laid([[0, 67]]); const a = end(0, 67, D.START); gap = []; await pull(a, up(2)(a), { hold: true }); go(); for (let i = 0; i < 4; i++) { frame1(); await wait(5); } const sent = count; ev("pointermove", a[0], a[1] - 50); frame1(); ev("pointerup", a[0], a[1] - 50); frame1(); out["item" + nm] = count === sent && !drag; arrives(); await till(() => own() >= 0); ui.tab = 1; ui.rbend = 1; select(T, C); gest.begin(); send("w_undo", 0); await till(() => own() < 0);
        }
        { await laid([[13, 60]], 2); const a = end(13, 60, D.END); gap = []; await pull(a, [[a[0], a[1] - RH()], [Math.round(G().xOf(14 * 24)) + G().ox + 5, a[1]]], { hold: true }); out.itemWords = own() < 0 && /^END: GLIDES TO .*STRIKES THE NEXT CHORD: IT IS MORE THAN 48 SEMITONES AWAY\.$/.test(heard()); if (!out.itemWords) out.itemWordsSaw = heard(); ev("pointerup", a[0], a[1]); arrives(); await till(() => own() >= 0); send("w_undo", 0); await till(() => own() < 0); }
        setArrange(false); select(T, C); send("w_stepclear", T, C, 13); send("w_stepclear", T, C, 14); await till(() => !nbIn(notes(), 13, 60)); out.itemLeft = own() < 0 && !(proj.ownTo && proj.ownTo.to === own());
      },
      short: async () => {                               // a line a few dots wide: its two ends stand on its edges, and the half that was pressed says which is meant
        await scene("plain"); gest.begin(); send("w_clipspan", T, C, -1, -1, 4); send("w_cliploop", T, C, 0, 64); const L = [3, 6, 9, 12, 15, 18, 24, 30, 36]; send("w_notegroup", T, C, 4, 0, [...L.map((l, i) => [17 + i * 3, 0, 68, 100, l, 0, 0, 0, ...SHAPE_PLAIN]), [45, 0, 64, 100, 18, 0, 0, 0, ...SHAPE_PLAIN], [46, 0, 64, 100, 24, 0, 0, 0, ...SHAPE_PLAIN]]); await till(() => !!nbIn(notes(), 46, 64) && G().len === 64); ui.cw = 0; rollX = 0; away();
        const at = (s, p) => { const g1 = G(), n = g1.notes.find((q) => q.s === s && q.p === p), o = nbGeo(g1, n); return { n, x0: o.x0 + g1.ox, x1: o.x0 + o.w + g1.ox, w: o.w, y: Math.floor(nbY(g1, p)) }; }, ws = []; out.shortSaw = [];
        for (const on of [false, true]) L.forEach((l, i) => { const s = 17 + i * 3; notesSet(T, C, on ? [nKey(s, 68)] : []); const o = at(s, 68); if (!on) ws.push(o.w); for (let x = o.x0; x <= o.x1; x++) { const e = nbNear(G(), { x, y: o.y }), want = 2 * x <= o.x0 + o.x1 ? D.START : D.END; if (!e || e.n.s !== s || e.d !== want) out.shortSaw.push(o.w + ":" + (x - o.x0) + ":" + (e ? e.d : "-")); } });
        out.shortHalves = !out.shortSaw.length; out.shortWidths = ws.some((w) => w <= 3) && ws.some((w) => w === 4 || w === 5) && ws.some((w) => w > 6); out.shortWs = ws.join();
        for (const [nm, s, p, id, off] of [["Mouse", 17, 68, 1, 0], ["Finger", 23, 68, 7, 8]]) { notesSet(T, C, []); const was = text1(), o = at(s, p), a = [o.x1 + Math.round(off * FW / cv.getBoundingClientRect().width), o.y], b = [o.x0 - (a[0] - o.x1), o.y];
          await pull(a, [a[0], a[1] - 2 * RH()], { id }); out["shortEnd" + nm] = await till(() => is(s, p, D.END, 2)) && is(s, p, D.START, 0); await undo(was); notesSet(T, C, []); await pull(b, [b[0], b[1] - 2 * RH()], { id }); out["shortStart" + nm] = await till(() => is(s, p, D.START, 2)) && is(s, p, D.END, 0); await undo(was); }
        { notesSet(T, C, []); const was = text1(), o = at(45, 64), a = [o.x1, o.y], far = Math.max(0, at(46, 64).x0 - 1 - o.x1) + 4;      // (the next chord catches it no sooner than a longer note's)
          await pull(a, [a[0] + far, a[1] - RH()]); out.shortStraight = o.w < 6 && await till(() => is(45, 64, D.END, 1)) && val(45, 64)[D.NEXT] === 0; await undo(was); notesSet(T, C, []); await pull(a, [a[0] + far + 1, a[1]]); out.shortNext = await till(() => val(45, 64)[D.NEXT] === 1); }
      },
      live: async () => {                                // another page, or the Move, while this one has the clip open: what it does is seen at once, in the roll and in the numbers, also in the middle of a drag here
        await scene("plain", [[0, 67]]); const a = end(0, 67, D.END); await pull(a, [a[0], a[1] - RH()], { hold: true }); await till(() => is(0, 67, D.END, 1));
        send("w_noteshape", T, C, 4, 65, D.END, 5); out.seen = await till(() => { const e = nbEnds(G(), G().notes.find((q) => q.s === 4 && q.p === 65), false).find((q) => q.d === D.END); return e.show && e.o.end === 5; }); ev("pointermove", a[0], a[1] - 2 * RH()); frame1(); out.goesOn = await till(() => is(0, 67, D.END, 2)) && is(4, 65, D.END, 5); ev("pointerup", a[0], a[1] - 2 * RH()); frame1();
        put("w_noteshape", T, C, 0, 67, D.PRESS0, 80); out.numbers = await till(() => / 80%\. /.test(num(D.PRESS0).tip));
      },
      keys: async () => {
        await scene("one", [[0, 67], [0, 63]]); focusOn("clip"); gridFocus = false; lastPick = "notes"; const s67 = val(0, 67).join(), was = text1(), n0 = notes().length; key("c", CMD1); key("v", CMD1); out.paste = await till(() => notes().length === n0 + 2 && nbChosen(T, C).some((n) => n[2] === 67 && n[0] !== 0 && shapeOf(n).join() === s67)); if (!out.paste) out.pasteSaw = [heard(), notes().length, n0, chosen()]; await undo(was);
        notesSet(T, C, [nKey(0, 67), nKey(0, 63)]); lastPick = "notes"; notesMove(T, C, 24, (p) => p + 1, false); out.move = await till(() => shapeOf(nbIn(notes(), 1, 68) || []).join() === s67); await undo(was); notesSet(T, C, [nKey(0, 67), nKey(0, 63)]); lastPick = "notes"; key("Delete"); out.del = await till(() => notes().length === n0 - 2); key("z", CMD1); out.undo = await till(() => text1() === was);
        const q = clipOf(model, T, C); for (const m of stepsPut(stepsTake(q, [0]), T, C, 2, 16, true)) send(...m); out.steps = await till(() => shapeOf(nbIn(notes(), 2, 67) || []).join() === s67);
        { const w = NBWHY.map((v) => v.join(":")).join("|"), n1 = notes().length; nbWhyIs(undefined); notesPaste(10); out.oldPaste = await till(() => notes().length === n1 + 2 && !!nbIn(notes(), 10, 67)) && group === 3; if (!out.oldPaste) out.oldPasteSaw = [heard(), group, notes().length, n1]; nbWhyIs(w); }
      },
      notes: async () => {                               // NOTES: a shaped note has its line in its bar, in the paper's colour; one without has none
        await scene("one", [], false); const k = cv.width / FW, g1 = () => { frame1(); return hits.find((h) => (h.tip || "").includes("Click to put a note here") || h.w > 200 && h.menu && h.dbl && h.y > TABY); };
        const inBar = async (s, p) => { away(); ui.rbend = 1; const [x, y] = body(s, p); ui.rbend = 0; frame1(); const d = pix(Math.round((x - 8) * k), Math.round(y * k), 1, 1).data; return [d[0], d[1], d[2]].join(); }, paper = "13,16,23";
        const bent = await inBar(0, 67); for (const d of [D.PRESS0, D.PRESS1]) send("w_noteshape", T, C, 0, 63, d, 0); await till(() => is(0, 63, D.PRESS1, 0)); const plain = await inBar(0, 63); out.line = bent !== plain && !heardShape(val(0, 63)) && heardShape(val(0, 67)); out.lineSaw = [bent, plain];
      },
      phone: async () => {
        const own = ["innerWidth", "innerHeight"].map((k) => [k, Object.getOwnPropertyDescriptor(window, k)]);
        try {
          for (const [k, v] of [["innerWidth", 393], ["innerHeight", 700]]) Object.defineProperty(window, k, { value: v, configurable: true, writable: true });
          fit(); ui.ptab = 3; await scene("glide", [[0, 67]]); out.phoneOn = PHONE && !!roll(); const N = NBNAME.map((q, d) => num(d)), r = roll(); out.phoneNums = N.every((h) => h && h.x >= 0 && h.x + h.w <= W) && N.slice(0, 4).every((h) => h.y === N[0].y) && N.slice(4).every((h) => h.y === N[4].y && h.y > N[0].y) && N[4].y + N[4].h < r.y;
          out.phoneBar = !!hitOf("BEND\n") && !!hitOf("All: every semitone") && hitOf("All: every semitone").x + 10 < W; const fine = 22 * FW / cv.getBoundingClientRect().width; out.reach = Math.abs(nbReach() - fine) < 0.01 && fine > 12; const was = text1(), a = end(0, 67, D.END), at1 = [a[0] + 5, a[1] + 9], e = nbNear(G(), { x: at1[0], y: at1[1] }); out.caught = !!e && e.n.s === 0 && e.n.p === 67 && e.d === D.END; if (!out.caught) out.caughtSaw = e && [e.n.s, e.n.p, e.d];
          await pull(at1, [at1[0], at1[1] - 3 * RH()], { id: 7 }); out.phoneEnd = await till(() => val(0, 67)[D.NEXT] === 0 && is(0, 67, D.END, 1)); if (!out.phoneEnd) out.phoneSaw = val(0, 67).join(); out.phoneUndo = await undo(was); const w2 = num(D.IN), [x, y] = mid(w2); await pull([x, y], [x, y - Math.round(18 * FW / cv.getBoundingClientRect().width) - 1], { id: 7, steps: 12 }); out.phoneNum = await till(() => is(0, 67, D.IN, 35)); if (!out.phoneNum) out.phoneNumSaw = val(0, 67).join();
          select(0, 0); await wait(150); out.phoneKit = tr(0).type === 2 && !hitOf("BEND\n") && !roll() && !lane() && !num(0) && hits.some((h) => h.y > TABY && h.w > 60 && h.h > 100);
        } finally { for (const [k, d] of own) if (d) Object.defineProperty(window, k, d); else delete window[k]; fit(); frame1(); }
      } };
    out.did = []; for (const [nm, f] of Object.entries(parts)) if (!part || part.split(",").includes(nm)) { try { await f(); out.did.push(nm); } catch (e) { out["threw_" + nm] = false; out.why = String(e.stack || e).slice(0, 400); } }
    arrives(); node.port.postMessage = post; out.faults = drawFaults.length === 0; out.not = Object.keys(out).filter((k) => out[k] === false).join(); out.ok = !out.not; if (!out.faults) out.faultsSaw = JSON.stringify(drawFaults).slice(0, 400);
    window.fdSelfTest.shape809Result = out; console.log("NOTE BENDS page check", JSON.stringify(out));
    return out;
  },
  // For looking at the roll's BEND beside its mock-up (docs/mockups/note-bends/): the mock-up's four chords with the shapes of its examples, "glide", "one",
  // "swell", "plain" or "radio" (glides on BAD RECEPTION, which does not bend), on clip 5 of track 1 ("kit": the first clip of track 0); notes chosen by [step, pitch]; then a frame drawn, and what stands where
  shape809look: async (what = "one", chosen = [], bend = true, t = 1) => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), c = 5, CH = [[0, [60, 63, 67]], [4, [56, 60, 65]], [8, [58, 65, 70]], [12, [62, 67, 70]]], pl = [0, 25, 40, 0, 0, 0, 50, 50], sh = (o) => pl.map((v, d) => (o && o[d] !== undefined ? o[d] : v));
    const G4 = { 4: 1, 2: 45, 5: -15 }, UP = { 6: 5, 7: 100 }, FADE = { 6: 70, 7: 10 }, SET = { plain: {}, glide: [G4, G4, G4, G4].map((q) => [q, q, q]), one: [[0, 0, { 3: 2, 2: 35 }], [0, 0, { 0: -2, 1: 30 }], [0, 0, { 3: -5, 2: 50, 5: -50 }], [0, { 0: 1, 1: 25 }, 0]], swell: [[FADE, FADE, UP], [UP, FADE, FADE], [FADE, UP, FADE], [{ 6: 20, 7: 80 }, { 6: 20, 7: 80 }, UP]], radio: [UP, FADE, UP, FADE].map((q) => [q, q, q].map((v) => ({ ...G4, 0: -2, ...v }))) }[what], eng = what === "radio" ? 13 : 0;
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(200); }
    setArrange(false); bigKey = ""; menu = null; ui.tab = 1; ui.ptab = 3; ui.ctab = 0; ui.keys = false; ui.rbend = bend ? 1 : 0;
    if (what === "kit") { select(0, 0); mouse = { x: 2, y: H - 2 }; await wait(400); draw(performance.now()); return { W, H, FW, faults: drawFaults, kit: tr(0).type === 2 }; }
    if (tr(t).type !== 0) { send("w_tracktype", t, 0, 1); await wait(200); }
    if (tr(t).engine !== eng) { send("w_engine", t, eng, 0); await wait(200); }
    { for (const s of new Set([...clipOf(model, t, c).notes.map((n) => n[0]), ...CH.map((q) => q[0])])) send("w_stepclear", t, c, s); send("w_notegroup", t, c, 4, 0, CH.flatMap(([s, ps], i) => ps.map((p, k) => [s, 0, p, 100, 96, 0, 0, 0, ...sh((SET[i] || [])[k])]))); }
    await wait(300); select(t, c); notesSet(t, c, chosen.map(([s, p]) => nKey(s, p))); mouse = { x: 2, y: H - 2 }; await wait(400); draw(performance.now());
    return { W, H, FW, faults: drawFaults, notes: (clipOf(model, t, c).notes || []).length, chosen: nbChosen(t, c).length };
  },
  // BRACKISH's rack (docs/M0-AUDIT.md 757; docs/BRACKISH-SPEC.md 6.7): the ear, the tank's corner, its water and the whole tank dragged, by mouse and by
  // finger, and a tilt that springs back; DICE, NUDGE, UNDO and KEEP pressed, and with a step chosen DICE, NUDGE and UNDO locked on it and taken off; the
  // step's sign and its words; what a step throws shown on the knobs, and kept; the keys 1 to 0; two tanks held by two fingers, and one slid up on;
  // less movement; and nothing drawn or asked of the engine once it is scrolled out of sight. -> fdSelfTest.brack757Result
  brack757: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 5000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(30); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const T = 1, C = 5, ev = (type, x, y, id = 1) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: id, pointerType: id > 1 ? "touch" : "mouse", isPrimary: id < 3, bubbles: true })); };
    const press = (h, id) => { const x = h.x + (h.w >> 1), y = h.y + (h.h >> 1); ev("pointermove", x, y, id); frame1(); ev("pointerdown", x, y, id); frame1(); ev("pointerup", x, y, id); frame1(); };
    const key = (k, up) => dispatchEvent(new KeyboardEvent(up ? "keyup" : "keydown", { key: k, bubbles: true }));
    const own = (id) => { const d = find(model.tracks[T].devices, "src"), v = d.p[id]; return v === undefined ? CAT.byType.get(d.type).par.get(id).def : v; }, blob = () => { const b = find(model.tracks[T].devices, "src").blob || []; return (b[0] | 0) + "," + (b[1] | 0); };
    const hitOf = (w) => hits.find((h) => (h.tip || "").split("\n")[0] === w), stepHit = (n) => hits.find((h) => (h.tip || "").startsWith("Step " + n + ": ")), tank = () => hits.find((h) => h.bkTank), tkey = (i) => hits.find((h) => h.bk8 === i);
    const locks = () => (clipOf(model, T, C).locks || []).filter((l) => l[2] === BKP.ONHIT).map((l) => l[0] + ":" + l[3]).join(), sees = () => { const r = devRects.find((d) => d.kind === "sound"); scrollX = Math.max(0, r.x + scrollX - BWID - 26); frame1(); };
    const dots = (h) => { const k = cv.width / FW; return [...pix(Math.round(h.x * k), Math.round(h.y * k), Math.round(h.w * k), Math.round(h.h * k)).data].reduce((a, v, i) => (a * 31 + v * (i % 4 !== 3)) | 0, 7); };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    setArrange(false); ui.tab = 0; ui.keys = false; bigKey = ""; menu = null; select(T, C); mouse = { x: 2, y: H - 2 };
    send("w_tracktype", T, 0, 1); send("w_engine", T, 12, 0); await till(() => isBrackish(T) && par.get(BKP.ONHIT)); send("w_toggle", T, C, 8, 60); await till(() => clipOf(model, T, C).notes && clipOf(model, T, C).notes.length === 1); select(T, C); await wait(300); frame1(); sees();      // (a clip of its own, with a note on step 9: one with nothing in it does not stay chosen)
    out.shown = await till(() => !!tank() && !!bk.V); if (!out.shown) { out.ok = false; out.not = "shown"; return window.fdSelfTest.brack757Result = out; }
    out.asked = fxSent.includes("[" + BK_SLOT + ",0]");
    // (nothing below reads an answer after a time that is only usually enough: it waits for the answer)
    const mine = () => JSON.stringify(find(model.tracks[T].devices, "src").p || {}), p00 = mine(), again = async (ms = 200) => { send("w_engine", T, 12, 0); await wait(ms); await till(() => mine() === p00 && blob() === "0,0"); frame1(); }, held1 = () => (bk.V ? bk.V.views : []).map((v, j) => (v.held ? j + 1 : "")).join("");
    // ---- a hand on the tank. Each drag from where the handle is drawn; dx, dy in dots
    const drag1 = async (what, dx, dy, id) => {
      frame1(); const p1 = mine(), h = tank(), G = bkRackAt.trail[bkRackAt.trail.length - 1], q = what === "ear" ? G.ear : what === "corner" ? G.corner : what === "surf" ? G.surf : [G.ear[0] > 90 ? 40 : 110, 100], x = h.x + q[0], y = h.y + q[1];
      ev("pointermove", x, y, id); frame1(); ev("pointerdown", x, y, id); const kind = bk.hand && bk.hand.kind; frame1(); await wait(90); const down = bk.down.size;
      for (let k = 1; k <= 6; k++) { ev("pointermove", x + dx * k / 6, y + dy * k / 6, id); frame1(); }
      await till(() => mine() !== p1, 2000); await wait(60); const mid = [BKP.EARX, BKP.EARY, BKP.SHAPE, BKP.WATER, BKP.TILT].map((i) => own(i)); ev("pointerup", x + dx, y + dy, id); frame1(); await wait(260); frame1();
      return { kind, down, up: bk.down.size, mid };
    };
    for (const [nm, id] of [["mouse", 1], ["finger", 7]]) {
      await again();
      const at0 = [BKP.EARX, BKP.EARY, BKP.SHAPE, BKP.WATER, BKP.TILT].map((i) => own(i)), rel = (a, i) => Math.sign(Math.round((a.mid[i] - at0[i]) * 200));
      const e = await drag1("ear", -24, 14, id); out[nm + "Ear"] = e.kind === "ear" && rel(e, 0) < 0 && rel(e, 1) < 0 && e.down === 1 && e.up === 0;
      await again(); const c = await drag1("corner", 22, 0, id); out[nm + "Shape"] = c.kind === "shape" && rel(c, 2) > 0 && e.up === 0;
      await again(); const w = await drag1("surf", 0, -14, id); out[nm + "Water"] = w.kind === "water" && rel(w, 3) > 0 && Math.abs(w.mid[4] - at0[4]) < 1e-6;
      await again(); const t = await drag1("tank", 34, 3, id); out[nm + "Tilt"] = t.kind === "tap" && rel(t, 4) > 0; out[nm + "Springs"] = await till(() => Math.abs(own(BKP.TILT) - at0[4]) < 1e-6);
      if (!out[nm + "Ear"] || !out[nm + "Shape"] || !out[nm + "Water"] || !out[nm + "Tilt"]) out[nm + "Saw"] = { at0, e, c, w, t };
    }
    { send("w_engine", T, 12, 0); await wait(900); frame1(); const p0 = JSON.stringify(find(model.tracks[T].devices, "src").p || {}), h = tank(); ev("pointermove", h.x + 40, h.y + 100); frame1(); ev("pointerdown", h.x + 40, h.y + 100); frame1(); out.taps = await till(() => bk.V.views[bk.V.front].held && bk.V.views[bk.V.front].loud > 0.02); ev("pointerup", h.x + 40, h.y + 100); frame1(); out.lets = await till(() => held1() === "") && JSON.stringify(find(model.tracks[T].devices, "src").p || {}) === p0;
      out.told = /^Tank [1-8], [A-G]#?-?\d\. Swing, goldfish$/.test(tank().tip); }
    // ---- the four blocks, with no step chosen
    { const b0 = blob(); press(hitOf("KEEP")); await wait(200); out.keepDark = blob() === b0 && !bkCan("keep");
      press(hitOf("DICE")); out.dice = await till(() => blob() !== b0 && /^\d+,0$/.test(blob())); out.diceSaid = await till(() => new RegExp("^Dice, " + (parseInt(blob(), 10) - 1) + "\\. [A-Z][a-z ]+(, [a-z]+)?$").test(heard())); out.name = bkName(T) === "DICE " + (parseInt(blob(), 10) - 1); out.strikes = await till(() => bk.V.views.some((v) => v.loud > 0.005), 1500);
      const v1 = JSON.stringify(find(model.tracks[T].devices, "src").p); press(hitOf("NUDGE")); out.nudge = await till(() => /,1$/.test(blob())) && JSON.stringify(find(model.tracks[T].devices, "src").p) !== v1; out.nudgeSaid = await till(() => /^\d+ values? moved a little$/.test(heard())); out.plus = / \+1$/.test(bkName(T));
      press(hitOf("UNDO")); out.undo = await till(() => /,0$/.test(blob())) && JSON.stringify(find(model.tracks[T].devices, "src").p) === v1; out.undoSaid = await till(() => heard() === "Undone"); }
    // ---- with step 5 chosen: what it does when it plays, on and off; its sign, dark on a step with a note; its words; and a tank dragged makes no sound
    lockStep = 4; lockSet.clear(); lockSet.add(4); frame1(); { const b1 = blob(), blank = dots(stepHit(5));
      for (const [k, , , n] of BK_ACTS.slice(0, 3)) { const W1 = k.toUpperCase(); press(hitOf(W1)); out[k + "Lock"] = await till(() => locks() === "4:" + n) && heard() === "Step 5 now does " + k; mouse = { x: 2, y: H - 2 }; frame1(); frame1();
        out[k + "Sign"] = dots(stepHit(5)) !== blank && stepHit(5).tip.split("\n")[0] === "Step 5: empty, " + BK_DOES[n]; par.get(BKP.ONHIT).lock = 1; press(hitOf(W1)); out[k + "Off"] = await till(() => locks() === "") && heard() === W1[0] + k.slice(1) + " taken off step 5"; mouse = { x: 2, y: H - 2 }; frame1(); frame1(); out[k + "Gone"] = dots(stepHit(5)) === blank && stepHit(5).tip.startsWith("Step 5: empty\n"); }
      out.noKeep = !bkCan("keep"); press(hitOf("KEEP")); await wait(150); out.untouched = blob() === b1;
      const w = await drag1("surf", 0, -12, 1); out.lockQuiet = w.down === 0 && (clipOf(model, T, C).locks || []).some((l) => l[0] === 4 && l[2] === BKP.WATER) && stepHit(5).tip.includes(", locks Water"); }
    send("w_lockdel", T, C, 4, 0, -1); lockStep = -1; lockSet.clear(); await wait(200); frame1();
    // ---- a step that throws the dice: the knobs, the name and KEEP show what is heard, the project keeps what it had until KEEP
    { await again(300); const d = find(model.tracks[T].devices, "src"), b2 = blob(), p2 = JSON.stringify(d.p || {}); send("w_toggle", T, C, 0, 60); send("w_lockput", T, C, 0, d.id, BKP.ONHIT, 2); await till(() => locks() === "0:2"); send("w_launch", T, C); send("w_play", 1);
      // (904: what the first place of a song throws on track 2, every time. The step's note is heard as it is put there, and throws too, stopped)
      out.thrown = await till(() => S.state[0] > 0 && bk.V && bk.V.thrown && bk.V.side === 905); if (!out.thrown) out.thrownSaw = [S.state[0], bk.V && bk.V.thrown, bk.V && bk.V.side]; frame1(); const same = () => [0, 5, 8, 17].every((i) => { const p = par.get(i); return Math.abs(p.v * (p.kind === 0 ? 1 : p.max - p.min) + (p.kind === 0 ? 0 : p.min) - bk.V.val[i]) < 1e-3 && p.text === wordsOf(CAT, p.q, bk.V.val[i]); });
      out.shows = same() && [0, 5, 8, 17].some((i) => Math.abs(bk.V.val[i] - own(i)) > 0.01) && blob() === b2 && JSON.stringify(find(model.tracks[T].devices, "src").p || {}) === p2; out.thrownName = bkName(T) === "DICE " + (bk.V.side - 1); out.moves = !!bk.act && bk.act.k === "dice";
      send("w_clipop", T, C, 0); await wait(80); frame1(); const side = bk.V.side; out.canKeep = bkCan("keep"); press(hitOf("KEEP")); out.keep = await till(() => (parseInt(blob(), 10) === side)) && await till(() => heard() === "Dice " + (side - 1) + " kept"); out.keepSaid = heard();
      send("w_play", 0); await till(() => !(S.state[0] > 0)); await wait(300); }
    // ---- the computer's keys: 1 to 8 strike the tanks, 9 nudges, 0 throws
    { send("w_engine", T, 12, 0); await wait(1500); frame1(); const seen = []; for (let i = 0; i < 8; i++) { key(String(i + 1)); await till(() => held1() === String(i + 1), 2000); seen.push(held1()); key(String(i + 1), true); await till(() => held1() === "", 2000); }
      out.digits = seen.join() === "1,2,3,4,5,6,7,8" && !bk.V.views.some((v) => v.held) && bk.down.size === 0; if (!out.digits) out.digitsSaw = seen.join(); const b3 = blob(); key("9"); key("9", true); out.nine = await till(() => blob() !== b3); const b4 = blob(); key("0"); key("0", true); out.zero = await till(() => blob() !== b4 && !/^0,/.test(blob()));
      const b5 = blob(); selectStrip(0); await wait(150); frame1(); out.strip = true; for (const k of ["3", "8", "9", "0"]) { say("STRIP757"); key(k); await wait(60); key(k, true); out.strip = out.strip && /PLAYS NO NOTES/.test(heard()) && bk.down.size === 0; } await wait(200); out.strip = out.strip && blob() === b5; showMaster = false; strip = -1; select(T, C); frame1(); sees(); }     // (a return shown: the track behind it is not played)
    // ---- two tanks held by two fingers, let go one by one; and a finger slid up presses harder
    { send("w_engine", T, 12, 0); await wait(900); frame1(); const a = tkey(1), b = tkey(4), ax = a.x + 8, ay = a.y + 12, bx = b.x + 8, sent = [], post = node.port.postMessage; node.port.postMessage = function (m, x) { if (m && m.name === "EXPR") sent.push(m.k.a + ":" + +m.k.v.toFixed(2)); return post.call(this, m, x); };
      try { ev("pointermove", ax, ay, 71); frame1(); ev("pointerdown", ax, ay, 71); await till(() => held1() === "2", 2000); ev("pointerdown", bx, ay, 72); out.two = await till(() => held1() === "25", 2000) && cmdFinger < 0 && !two;
        ev("pointermove", bx, ay - 43, 72); out.slides = sent[sent.length - 1] === "3:0.5"; ev("pointerup", bx, ay - 43, 72); out.one = await till(() => held1() === "2", 2000); ev("pointerup", ax, ay, 71); out.none = await till(() => held1() === "", 2000) && sent[sent.length - 1] === "3:0" && fingers.size === 0 && bk.fingers.size === 0; out.slid = sent.join();
      } finally { node.port.postMessage = post; } lastPtr = "mouse"; }
    // ---- less movement: the same moment of the engine, a second later, is the same picture; and without it, not
    { const r = tank(), V = bk.V, was = bkCalm, at0 = now, two1 = () => { const a = []; for (const s of [5000, 6170]) { now = s; bkPicture(r.x, r.y, r.w, r.h, 46, 7, V, "#2cc6d2"); a.push([...bkRackAt.cv.getContext("2d").getImageData(0, 0, r.w, r.h).data].reduce((x, v) => (x * 31 + v) | 0, 7)); } return a[0] === a[1]; };
      try { bkCalm = true; out.calm = two1(); bkCalm = false; out.lively = !two1(); } finally { bkCalm = was; now = at0; bkRackAt.trail = []; } frame1(); }
    // ---- scrolled out of sight: not drawn, and its picture not asked for
    { for (let i = 0; i < 4; i++) send("w_insert", T, i, 1 + i); await wait(400); frame1(); const s0 = scrollX, r = devRects.find((d) => d.kind === "sound"); scrollX = r.x + r.w + scrollX - BWID; frame1(); frame1(); const at1 = bk.at; await wait(120); frame1(); const r2 = devRects.find((d) => d.kind === "sound"); out.away = r2.x + r2.w <= BWID + 1 ? !tank() && bk.at === at1 && !fxSent.includes("[" + BK_SLOT + ",") : "not scrolled: " + (r2.x + r2.w) + " of " + BWID; scrollX = s0; frame1(); for (let i = 3; i >= 0; i--) send("w_insert", T, i, 0); await wait(200); out.back = await till(() => !!tank() && fxSent.includes("[" + BK_SLOT + ",")); }
    // ---- the values that do nothing now: the same six as in the large view and on the Move, greyed, and why in the Move's words; each can still be set (762)
    { const WHY = { FORCE: "Motion is still", SPEED: "Motion is still", STONES: "How many is 0", "R TIME": "Ripple is off", COUNT: "Nobody lives here", NERVES: "Nobody lives here" }, SIX = Object.keys(WHY).sort().join(), all = Array.from({ length: BKP.N }, (_, i) => par.get(i).label);
      const greyed = () => { const seen = new Map(), tips = [], tx = text, ht = hit; text = (x, y, s, c, ...a) => { if (all.includes(String(s))) seen.set(String(s), c === GREY || g.globalAlpha < 0.5); return tx(x, y, s, c, ...a); }; hit = (x, y, w, h, o) => { tips.push(o.tip || ""); return ht(x, y, w, h, o); };
        try { drawBrackish(BWID + 30, SY); } finally { text = tx; hit = ht; } out.idleWhole = g.globalAlpha === 1; return { on: [...seen].filter((q) => q[1]).map((q) => q[0]).sort().join(), why: Object.keys(WHY).every((k) => tips.some((q) => q.startsWith(k) && q.includes("It does nothing now: " + WHY[k]))), n: tips.filter((q) => /It does nothing now/.test(q)).length }; };
      await again(); for (const [i, v] of [[BKP.MOTION, 1], [21, 3], [BKP.RIPPLE, 1], [BKP.CREATURE, 1]]) send("w_set", T, 2, i, v, 0); await till(() => own(BKP.CREATURE) === 1 && greyed().on === ""); const q0 = greyed(); out.awake = q0.on === "" && q0.n === 0; if (!out.awake) out.awakeSaw = q0;
      for (const i of [BKP.MOTION, 21, BKP.RIPPLE, BKP.CREATURE]) send("w_set", T, 2, i, 0, 0); out.idle = await till(() => greyed().on === SIX); const q1 = greyed(); out.idleWhy = q1.why && q1.n === 6; if (!out.idle || !out.idleWhy) out.idleSaw = q1;
      const r = devRects.find((d) => d.kind === "sound"); scrollX = Math.max(0, r.x + r.w + scrollX - W + 8); frame1(); const F = hits.find((h) => (h.tip || "").startsWith("FORCE  ")), f0 = own(17), x = F ? F.x + (F.w >> 1) : 0, y = F ? F.y + (F.h >> 1) : 0; if (F) { ev("pointermove", x, y); frame1(); ev("pointerdown", x, y); frame1(); ev("pointermove", x, y - 25); frame1(); ev("pointerup", x, y - 25); frame1(); }
      out.idleTurns = !!F && await till(() => own(17) !== f0); const L = hits.find((h) => (h.tip || "").startsWith("R TIME: ")), t0 = own(23), k = cv.width / FW, dot = (x, y) => [...pix(Math.round(x * k), Math.round(y * k), 1, 1).data].join(); out.idleFlat = !!L && dot(L.x + 1, L.y + 16) === dot(L.x + L.w - 6, L.y + 16) && dot(L.x + 1, L.y + 16) !== dot(L.x + 1, L.y + 6); if (L) { press(L); const m = menu && (menu.items || []).find((q) => q.pick && !q.on); if (m) m.pick(); menu = null; } out.idleList = !!L && await till(() => own(23) !== t0) && await till(() => greyed().on === SIX); mouse = { x: 2, y: H - 2 }; await again(); frame1(); sees(); }
    // ---- no word cut: its 17 sounds and 40 throws, each drawn
    { const cut = new Set(), wide = new Set(), full = fitv, look = () => { const n0 = fitCut; fitCut = []; try { for (const c of stTouch(() => drawBrackish(BWID + 30, SY), 4)) cut.add(c); for (const c of fitCut) cut.add(c); } finally { fitCut = n0; } };
      for (let i = 0; i < 17; i++) { send("w_engine", T, 12, i); await wait(60); frame1(); look(); } for (let i = 0; i < 40; i++) { send("w_instact", T, 2, i * 25); await wait(50); frame1(); look(); } frame1(); out.cut = [...cut].join(" "); out.labels = !out.cut; }
    send("w_engine", T, 0, 0); await wait(300);
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["shown", "asked", ...["mouse", "finger"].flatMap((q) => ["Ear", "Shape", "Water", "Tilt", "Springs"].map((w) => q + w)), "taps", "lets", "told", "keepDark", "dice", "diceSaid", "name", "strikes", "nudge", "nudgeSaid", "plus", "undo", "undoSaid",
      ...["dice", "nudge", "undo"].flatMap((q) => ["Lock", "Sign", "Off", "Gone"].map((w) => q + w)), "noKeep", "untouched", "lockQuiet", "thrown", "shows", "thrownName", "moves", "canKeep", "keep", "digits", "nine", "zero", "strip", "two", "slides", "one", "none", "calm", "lively", "away", "back", "awake", "idle", "idleWhy", "idleWhole", "idleFlat", "idleTurns", "idleList", "labels"];
    out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.brack757Result = out; console.log("BRACKISH'S RACK page check", JSON.stringify(out));
    return out;
  },
  // BRACKISH's large view (docs/M0-AUDIT.md 758; docs/BRACKISH-SPEC.md 6.5, 6.7): EXPAND opens it and CLOSE, EXPAND again or another instrument closes it,
  // Escape does not; the eight tanks are asked for only while it is open. Its picture dragged, its keys held, by mouse and by finger; its four blocks; a
  // choice of each kind of row; a motion chosen with nothing playing strikes the tank, with a step chosen locks it, silent; the value under the hand
  // shown; why a dim one does nothing, said; four tabs where it is narrow; and no word cut, wide or narrow, in its 17 sounds and 40 throws. -> fdSelfTest.big758Result
  big758: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 5000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(30); frame1(); } return !!f(); };
    const T = 1, C = 5, src = () => find(model.tracks[T].devices, "src"), mine = () => JSON.stringify(src().p || {}), blob = () => { const b = src().blob || []; return (b[0] | 0) + "," + (b[1] | 0); }, own = (id) => { const d = src(), v = (d.p || {})[id]; return v === undefined ? CAT.byType.get(d.type).par.get(id).def : v; };
    const ev = (type, x, y, id = 1) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: id, pointerType: id > 1 ? "touch" : "mouse", isPrimary: id < 3, bubbles: true })); };
    const inBig = (h) => h.y >= SY + 12 && h.y < TABY, big1 = (w) => hits.find((h) => inBig(h) && (h.tip || "").split("\n")[0].startsWith(w)), tank = () => hits.find((h) => inBig(h) && h.bkTank), tkey = (i) => hits.find((h) => inBig(h) && h.bk8 === i), expand = () => sees() || hits.find((h) => /^(Open|Close) the large view: the (tank|clips)/.test(h.tip || "") && !inBig(h));
    const press = (h, id) => { if (!h) return false; const x = h.x + (h.w >> 1), y = h.y + (h.h >> 1); ev("pointermove", x, y, id); frame1(); ev("pointerdown", x, y, id); frame1(); ev("pointerup", x, y, id); frame1(); return true; }, off = () => { mouse = { x: 2, y: H - 2 }; frame1(); };
    const held1 = () => (bk.V ? bk.V.views : []).map((v, j) => (v.held ? j + 1 : "")).join(""), asks = (n) => fxSent.includes("[" + n + ","), sees = () => { const r = devRects.find((d) => d.kind === "sound"); scrollX = Math.max(0, r.x + r.w + scrollX - W + 8); frame1(); };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await till(() => !(S.state[0] > 0)); await wait(200); }
    setArrange(false); ui.tab = 0; ui.keys = false; bigKey = ""; menu = null; lockStep = -1; lockSet.clear(); select(T, C); off();
    send("w_tracktype", T, 0, 1); send("w_engine", T, 12, 0); await till(() => isBrackish(T) && par.get(BKP.ONHIT)); send("w_toggle", T, C, 8, 60); await till(() => (clipOf(model, T, C).notes || []).length === 1); select(T, C); await wait(300); frame1();
    const p00 = mine(), again = async () => { send("w_engine", T, 12, 0); await wait(200); await till(() => mine() === p00 && blob() === "0,0"); await till(() => held1() === ""); frame1(); };
    // ---- opened from the rack; Escape leaves it; closed three ways. (What is asked of the engine, with it)
    out.shut = !asks(BK_SLOT_ALL); press(expand()); off(); out.opens = bigKey === "src" && await till(() => !!tank()) && await till(() => asks(BK_SLOT_ALL)); dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); frame1(); out.escape = bigKey === "src";
    press(hits.find((h) => (h.tip || "").startsWith("Close the large view") && h.y < SY + 16)); off(); out.closes = bigKey === "" && await till(() => !asks(BK_SLOT_ALL) && asks(BK_SLOT)); press(expand()); out.opens2 = bigKey === "src"; press(expand()); out.closes2 = bigKey === ""; press(expand()); off();
    { const r = devRects.find((d) => d.kind === "sound"); scrollX = Math.max(0, r.x + scrollX - BWID); out.rack = await till(() => hits.filter((h) => h.bkTank).length === 2); }      // (the rack goes on under it)
    // ---- a hand on the large tank, and the value it turns written there
    for (const [nm, id] of [["mouse", 1], ["finger", 7]]) for (const [what, dx, dy, k, up] of [["ear", -30, 0, BKP.EARX, -1], ["corner", 26, 0, BKP.SHAPE, 1], ["surf", 0, -18, BKP.WATER, 1], ["tank", 40, 2, BKP.TILT, 1]]) {
      await again(); if (!await till(() => !!tank() && bkBigAt.trail.length > 0, 2000)) { out.ok = false; out.not = "open, for " + nm + what; out.big = bigKey; return window.fdSelfTest.big758Result = out; } const h = tank(), G = bkBigAt.trail[bkBigAt.trail.length - 1], q = what === "tank" ? [G.ear[0] > h.w / 2 ? h.w / 2 - 70 : h.w / 2 + 70, h.h - 8] : G[what], v0 = own(k), x = h.x + q[0], y = h.y + q[1];
      ev("pointermove", x, y, id); frame1(); ev("pointerdown", x, y, id); frame1(); const kind = bk.hand && bk.hand.kind; for (let j = 1; j <= 6; j++) { ev("pointermove", x + dx * j / 6, y + dy * j / 6, id); frame1(); }
      const moved = await till(() => Math.sign(Math.round((own(k) - v0) * 200)) === up, 2000), written = !!bk.turned && bk.turned.id === (what === "ear" ? BKP.EARY : k);      // (the ear has two values, and the second is the one written, as in the mockup)
      ev("pointerup", x + dx, y + dy, id); frame1(); out[nm + what] = kind === ({ ear: "ear", corner: "shape", surf: "water", tank: "tap" })[what] && moved && written; if (!out[nm + what]) out[nm + what + "Saw"] = [kind, moved, written, v0, own(k)];
      if (what === "tank") out[nm + "springs"] = await till(() => Math.abs(own(k) - v0) < 1e-6);
    }
    // ---- its keys: by the mouse, then two fingers; and slid up, pressed harder
    await again(); { const a = tkey(2); ev("pointermove", a.x + 9, a.y + 20); frame1(); ev("pointerdown", a.x + 9, a.y + 20); out.key = await till(() => held1() === "3", 2000); ev("pointerup", a.x + 9, a.y + 20); out.keyUp = await till(() => held1() === "", 2000);
      const b = tkey(6); ev("pointermove", a.x + 9, a.y + 20, 71); frame1(); ev("pointerdown", a.x + 9, a.y + 20, 71); await till(() => held1() === "3", 2000); ev("pointerdown", b.x + 9, b.y + 20, 72); out.two = await till(() => held1() === "37", 2000); ev("pointerup", b.x + 9, b.y + 20, 72); ev("pointerup", a.x + 9, a.y + 20, 71); out.none = await till(() => held1() === "", 2000); lastPtr = "mouse"; }
    // ---- the four blocks, there too
    { await again(); const b0 = blob(); press(big1("DICE")); out.dice = await till(() => blob() !== b0); const b1 = mine(); press(big1("NUDGE")); out.nudge = await till(() => mine() !== b1); press(big1("UNDO")); out.undo = await till(() => mine() === b1); }
    // ---- the rows. Narrow or not, each part's; a motion with nothing playing strikes the tank in front and lets it go
    const part = (i) => { if (tank().w + 46 < 540) press(big1(["TANK", "WATER", "MOTION", "LIFE"][i])); }, strikes = []; const post = node.port.postMessage; node.port.postMessage = function (m, x) { if (m && m.name === "PAD") strikes.push(m.k.v || m.k.b ? 1 : 0); return post.call(this, m, x); };
    try { await again(); part(0); press(big1("MATERIAL: STEEL")); out.material = await till(() => own(1) === 1); part(1); press(big1("LIQUID: HONEY")); out.liquid = await till(() => own(9) === 1); out.still = strikes.length === 0;
      part(2); press(big1("MOTION: BOUNCE")); out.motion = await till(() => own(BKP.MOTION) === 3) && bk.turned && bk.turned.id === BKP.MOTION; out.strikes = strikes.length >= 1 && await till(() => bk.down.size === 0, 2000);
      press(big1("MOTION: STILL")); await till(() => own(BKP.MOTION) === 0); off(); out.idle = ["FORCE", "SPEED"].every((w) => hits.some((h) => inBig(h) && (h.tip || "").startsWith(w) && /MOTION is STILL/i.test(h.tip))); if (!out.idle) out.idleSaw = hits.filter((h) => inBig(h) && /^(FORCE|SPEED)/.test(h.tip || "")).map((h) => h.tip);
      for (const i of [BKP.CREATURE, 21, BKP.RIPPLE]) send("w_set", T, 2, i, 0); out.idles = await till(() => Array.from({ length: BKP.N }, (_, i) => i).filter((i) => bkIdle(i)).join() === "17,18,20,23,25,26");      // (exactly these six, as on the Move: c_bk_idle, tests/brackish762.txt)
      { const alpha = () => { const a = [], tx = text; text = (x, y, s, ...q) => { if (/^(PEBBLES|MARBLES|COINS|BELLS)$/.test(s)) a.push(g.globalAlpha); return tx(x, y, s, ...q); }; try { drawBrackishBig(BWID + 10, SY + 16, W - BWID - 14, TABY - SY - 20); } finally { text = tx; } return a; }, inst = find(model.tracks[T].devices, "src").id; send("w_set", T, 2, 20, 0, 0); send("w_lockput", T, C, 8, inst, 20, 1); const held = () => ((par.get(20) || {}).at || []).length > 0, has = await till(() => own(20) === 0 && held()); part(2); const a = alpha(); out.rowGrey = has && a.length >= 4 && a.every((q) => q < 0.5); if (!out.rowGrey) out.rowSaw = a; send("w_lockdel", T, C, 8, inst, 20); await till(() => !held()); }      // (a lock's sign on its first word leaves the whole row greyed)
      part(3); press(big1("ANGLERFISH") || big1("CREATURE: ANGLERFISH")); out.creature = await till(() => own(BKP.CREATURE) === 7); press(big1("ON HIT: DICE")); out.onhit = await till(() => own(BKP.ONHIT) === 2);
      await till(() => bk.down.size === 0); strikes.length = 0; lockStep = 4; lockSet.clear(); lockSet.add(4); frame1(); part(2); press(big1("MOTION: ROLL")); out.lock = await till(() => (clipOf(model, T, C).locks || []).some((l) => l[0] === 4 && l[2] === BKP.MOTION && l[3] === 6)) && own(BKP.MOTION) === 0; await wait(200); out.lockQuiet = strikes.length === 0;
    } finally { node.port.postMessage = post; } send("w_lockdel", T, C, 4, 0, -1); lockStep = -1; lockSet.clear();
    // ---- no word cut, as wide as it is and as narrow as it gets
    { const cut = new Set(), at = [BWID + 8, W - 16], look = () => { const n0 = fitCut, p0 = bk.part, z = bkBigAt.zoom, cw = [bkBigAt.cv.width, bkBigAt.cv.height]; fitCut = []; try { for (const w of [W - 16, 540, 539, 360]) for (let i = 0; i < (w < 540 ? 4 : 1); i++) { bk.part = i; for (const c of stTouch(() => drawBrackishBig(at[0], SY + 16, w, 329), 6)) cut.add(c); } for (const c of fitCut) cut.add(c); } finally { fitCut = n0; bk.part = p0; bkBigAt.zoom = z; } frame1(); for (const c of bigCut) cut.add(c); };
      for (let i = 0; i < 17; i++) { send("w_engine", T, 12, i); await wait(60); frame1(); look(); } for (let i = 0; i < 40; i++) { send("w_instact", T, 2, i * 25); await wait(50); frame1(); look(); } out.cut = [...cut].join(" "); out.labels = !out.cut; }
    // ---- another instrument on the track: it is not there any more
    send("w_engine", T, 0, 0); await till(() => !isBrackish(T)); frame1(); out.gone = !tank() && await till(() => !asks(BK_SLOT_ALL) && !asks(BK_SLOT)); bigKey = ""; bk.part = 0;
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["shut", "opens", "escape", "closes", "opens2", "closes2", "rack", ...["mouse", "finger"].flatMap((q) => ["ear", "corner", "surf", "tank", "springs"].map((w) => q + w)), "key", "keyUp", "two", "none", "dice", "nudge", "undo", "material", "liquid", "still", "motion", "strikes", "idle", "idles", "rowGrey", "creature", "onhit", "lock", "lockQuiet", "labels", "gone"];
    out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.big758Result = out; console.log("BRACKISH'S LARGE VIEW page check", JSON.stringify(out));
    return out;
  },
  // BRACKISH's notes under 24 are no pitches but what is done to a tank (docs/M0-AUDIT.md 762): named so wherever a note is named, on its track alone:
  // the steps' row and its tips, the notes in hand, the roll's rows, its tips and its menu, the note row's generator, MONITOR, and what is said. The
  // notes stay as they are, and with another instrument on the track they have their names again. -> fdSelfTest.names762Result
  names762: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 5000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(30); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const T = 1, C = 5, tips = (re) => hits.some((h) => re.test(h.tip || "")), drawn = () => { const seen = [], was = text; text = (x, y, s, ...a) => { seen.push(String(s)); return was(x, y, s, ...a); }; try { frame1(); } finally { text = was; } return seen; }, notes = () => (clipOf(model, T, C).notes || []).filter((n) => n[0] === 4).map((n) => n[2]).sort((a, b) => a - b).join();
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await till(() => !(S.state[0] > 0)); }
    setArrange(false); ui.tab = 0; ui.keys = false; bigKey = ""; menu = null; lockStep = -1; lockSet.clear(); select(T, C); mouse = { x: 2, y: H - 2 };
    send("w_tracktype", T, 0, 1); send("w_engine", T, 12, 0); await till(() => isBrackish(T)); for (const p of [1, 10, 23, 60]) send("w_noteput", T, C, 4, p, 100, 0); await till(() => notes() === "1,10,23,60"); select(T, C); await wait(300); frame1();
    const step = () => (hits.find((h) => (h.tip || "").startsWith("Step 5: ")) || { tip: "" }).tip.split("\n")[0];
    { const all = hits.map((h) => h.tip || "").filter((q) => q.startsWith("Step 5: ")); out.step = all.length > 1 && all.every((q) => q.startsWith("Step 5: Shake tank 2, Feed tank 3, Drop tank 8, C4")); } if (!out.step) out.stepSaw = step();
    handDown(T, 1); noteIs(1); handUp(T, 1); out.hand = drawn().filter((w) => w === "SHAKE 2").length > 1; for (const p of [0, 4, 7]) handDown(T, p); noteIs(7); for (const p of [0, 4, 7]) handUp(T, p); out.hands = chordOf(handOf(T).map((q) => q[0])) === "3 NOTES" && chordOf([60, 64, 67]) !== "3 NOTES";
    lockStep = 6; lockSet.add(6); stepKey(T, 17, 100); out.into = heard() === "DROP TANK 2 INTO STEP 7."; if (!out.into) out.intoSaw = heard(); lockStep = -1; lockSet.clear();
    ui.tab = 1; await till(() => S.at === T * 128 + C && S.roll); frame1(); rollTop = 104; { const lines = [], rw = rect; rect = (x, y, w, q, ...a) => { if (q === 1 && w > 60) lines.push([x, y, w]); return rw(x, y, w, q, ...a); }; let d0; try { d0 = drawn(); } finally { rect = rw; }
      const K = hits.find((q) => /^Drop tank 1\. Press to hear it/.test(q.tip || "")), GR = hits.find((q) => q.dbl && q.menu && q.y > TABY && q.w > 200), at = K ? lines.filter((q) => q[1] >= K.y && q[1] < K.y + K.h) : []; out.whole = !!GR && at.length === 1 && at[0][1] === K.y + K.h - 1 && at[0][2] <= GR.w; if (!out.whole) out.wholeSaw = [at, GR && GR.w];      // (the line under DROP 1: over the grid, not through the name)
      window.fdSelfTest.names762Mid && await window.fdSelfTest.names762Mid(); rollTop = 120; const d = d0.concat(drawn()), G = tips(/^Shake tank 2\. Press to hear it/) && !tips(/^Shake tank \d, /); out.roll = ["SHAKE 1", "SHAKE 2", "FEED 3", "DROP 1"].every((w) => d.includes(w)); out.rows = G; if (!out.roll) out.rollSaw = d.filter((w) => /\d$/.test(w)).join(); }
    { const G = hits.find((h) => h.dbl && h.menu && h.y > TABY && h.w > 200), row = hits.find((h) => (h.tip || "").startsWith("Shake tank 2. Press")); if (G && row) { mouse = { x: G.x + Math.round(4.5 * G.w / 16), y: row.y + 3 }; frame1(); out.tip = tips(/^Shake tank 2, step 5: a note /); if (!out.tip) out.tipSaw = hits.map((h) => h.tip || "").filter((q) => /, step \d+/.test(q)).join("; ").slice(0, 200); } mouse = { x: 2, y: H - 2 }; }
    ui.tab = 0; ui.keys = true; { const k0 = kbOct; kbOct = -2; frame1(); await wait(100); frame1(); out.keys = tips(/^(Feed|Drop) tank \d\. Press to play it/) && tips(/^The lowest key: (Feed|Drop) tank \d\./) && !tips(/^[A-G]#?(-1|0)[,.] /); window.fdSelfTest.names762Mid && await window.fdSelfTest.names762Mid(); kbOct = k0; ui.keys = false; frame1(); }
    { send("w_mfx", T, 0, 0, mfxKinds().find((k) => k.name === "MONITOR").kind); await till(() => (model.tracks[T].devices || []).some((d) => d.slot === "mfx0" || /mfx|midi/i.test(d.slot || ""))); await wait(400); const r = devRects[0]; scrollX = 0; for (const p of [1, 10]) { send("w_pad", T, p, 100); await wait(150); send("w_pad", T, p, 0); await wait(100); } await till(() => tips(/^MONITOR: the last note: feed tank 3/), 3000); const d = drawn(); out.monitor = tips(/^MONITOR: the last note: feed tank 3, velocity 100/) && d.includes("FEED 3") && d.includes("SHAKE 2"); if (!out.monitor) out.monitorSaw = hits.map((h) => h.tip || "").filter((q) => /^MONITOR/.test(q)).join(); send("w_mfx", T, 0, 0, 0); await wait(200); }
    { send("w_mfx", T, 0, 0, mfxKinds().find((k) => k.name === "GRIII").kind); await wait(700); let E = null; for (scrollX = 0; !E && scrollX < 900; scrollX += 90) { frame1(); E = hits.find((h) => (h.tip || "").startsWith("Open the large view: the four rings")); } if (E) E.click(); await wait(400); [1, 10, 23, 60].forEach((p, v) => blobSet(0, 8 * v + 3, p)); await wait(300); const d = drawn(); out.short = ["SHK2", "FED3", "DRP8", "C4"].every((w) => d.includes(w)) && !d.some((w) => /^(SHAK|FEED)$/.test(w)) && ["SHAKE 2", "FEED 3", "DROP 8", "C4"].every((w) => hits.some((h) => (h.tip || "").startsWith("NOTE " + w + ". "))); if (!out.short) out.shortSaw = [!!E, d.filter((w) => /^(SH|FE|DR|C\d)/.test(w)).join(), hits.map((h) => h.tip || "").filter((q) => /^NOTE /.test(q)).map((q) => q.slice(0, 16))];
      window.fdSelfTest.names762Mid && await window.fdSelfTest.names762Mid(); bigKey = ""; scrollX = 0; send("w_mfx", T, 0, 0, 0); await wait(200); }      // (GRIII's NOTE is too narrow for the word: short, its number whole)
    frame1();
    out.gen = genWord(0, 9) === "FEED 2" && genWord(0, 60) === "C4"; out.said = namesSaid([60, 64], T) === "C4 E4" && noteSaid(23, T) === "Drop tank 8" && noteSaid(24, T) === noteName(24) && noteSaid(1, 0) === noteName(1);
    send("w_engine", T, 0, 0); await till(() => !isBrackish(T)); await wait(200); frame1(); out.other = step() === "Step 5: " + [1, 10, 23, 60].map(noteName).join(" "); if (!out.other) out.otherSaw = step(); out.same = notes() === "1,10,23,60"; out.quiet = !drawn().some((w) => /^(SHAKE|FEED|DROP) \d$/.test(w));
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["step", "hand", "hands", "into", "roll", "whole", "rows", "tip", "keys", "monitor", "short", "gen", "said", "other", "same", "quiet"]; out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.names762Result = out; console.log("BRACKISH'S NOTES BY NAME page check", JSON.stringify(out));
    return out;
  },
  // A phone held upright (docs/M0-AUDIT.md 799): its parts fold and give their room to the others; the timeline's heads narrow and whole, its tools, the song's map and the chosen row's
  // buttons; the devices' map; steps by the bar; two keyboards, in key or chromatic, played by several fingers, one drawn along them, and the bend strip beside them; the desk as it was after. -> fdSelfTest.phone799Result
  phone799: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, F1 = () => { draw(performance.now()); draw(performance.now()); }, till = async (f, ms = 3000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(20); F1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const own = ["innerWidth", "innerHeight"].map((k) => [k, Object.getOwnPropertyDescriptor(window, k)]), was = { ptab: ui.ptab, fold: ui.fold, heads: ui.phHeads, key: ui.phKey, bw: ui.abwd, arrange, oct: kbOct }, T = 1;
    const ev = (type, x, y, id = 21) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: id, pointerType: "touch", isPrimary: id === 21, bubbles: true, cancelable: true })); };
    const find = (w) => { F1(); return hits.find((q) => (q.tip || "").startsWith(w)); }, mid = (q) => [q.x + (q.w >> 1), q.y + (q.h >> 1)], tap = async (q) => { if (!q) return; const [x, y] = mid(q); ev("pointerdown", x, y); F1(); ev("pointerup", x, y); await wait(30); F1(); };
    const keys = () => { F1(); return hits.filter((q) => q.bendKey); }, rows = () => new Set(keys().map((q) => q.y)).size, down = () => (hands.get(T) ? [...hands.get(T).down].sort((a, b) => a - b) : []);
    if (showMaster) { showMaster = false; strip = -1; } if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    setArrange(false); bigKey = ""; menu = null; lockStep = -1; lockSet.clear(); keysLet(); select(T, 0); mouse = { x: -1, y: -1 };
    send("w_tracktype", T, 0, 1); send("w_engine", T, 0, 0); send("w_set", T, 0, 0, 0); send("w_set", T, 0, 5, 0); await till(() => tr(T).type === 0 && (model.tracks[T].layout | 0) === 0 && !pbOf(T).on);
    try {
      for (const [k, v] of [["innerWidth", 393], ["innerHeight", 700]]) Object.defineProperty(window, k, { value: v, configurable: true, writable: true });
      ui.fold = {}; ui.phHeads = false; ui.phKey = false; ui.ptab = 0; fit(); F1(); out.phone = PHONE;
      // ---- CLIPS: the grid and the mixer fold
      { const lv = () => find("Level of "), h0 = lv().h; await tap(find("CLIPS. Tap to fold")); out.foldClips = folded("clips") && /^CLIPS FOLDED AWAY/.test(heard()) && lv().h > h0 + 60 && !find("Launch scene 1"); await tap(find("CLIPS. Tap to bring")); await tap(find("MIXER. Tap to fold")); out.foldMix = !folded("clips") && folded("mix") && !lv() && !!find("Launch scene 8"); await tap(find("MIXER. Tap to bring")); out.unfold = !folded("mix") && lv().h === h0; }
      // ---- ARRANGE: the heads, the tools, the map, the chosen row's buttons
      ui.ptab = 1; F1(); out.narrow = TLW === 42 && !!find("Track 2 ") && !!find("Open the tracks' heads"); await tap(find("Open the tracks' heads")); out.heads = TLW === 135 && /ARE OPEN\.$/.test(heard()); await tap(find("Make the tracks' heads narrow")); out.narrowAgain = TLW === 42;
      { const y = (w) => (find(w) || {}).y, row = y("The loop is "); out.tools = row === 21 && !hits.some((q) => q.y === 20 && /^Track \d/.test(q.tip || "")) && ["Every track plays the arr", "Select: ", "Grid: ", "Zoom out", "Zoom in"].every((w) => y(w) === row); const z = BWD; await tap(find("Zoom in")); const up = BWD > z; await tap(find("Zoom out")); out.zoom = up && BWD === z; await tap(find("Select: ")); const on = selMode; await tap(find("Select: ")); out.select = on && !selMode; }
      { const m = find("The whole song."); ui.abwd = 96; arrX = 0; F1(); ev("pointerdown", m.x + m.w - 6, m.y + 6); F1(); const x1 = arrX; ev("pointermove", m.x + m.w - 90, m.y + 6); F1(); const x2 = arrX; ev("pointerup", m.x + m.w - 90, m.y + 6); out.songMap = x1 > 0 && x2 < x1; if (was.bw === undefined) delete ui.abwd; else ui.abwd = was.bw; arrX = 0; }
      await tap(find("Track 3 ")); out.row = sel.t === 2; { const q = find(rowName(2) + ". Tap to mute"); await tap(q); out.mute = await till(() => !!tr(2).mute) && !!find("Track 3 " + rowName(2) + ", muted"); send("w_mute", 2, 0); await till(() => !tr(2).mute); }
      // ---- SOUND: the devices' map, and folding them for more keys
      select(T, 0); ui.ptab = 2; scrollX = 0; F1(); await wait(250); F1(); { const m = find("The track's devices, small."), n = rows(); await tap({ x: m.x + Math.round(m.w * 0.6), y: m.y, w: 2, h: m.h }); out.map = scrollX > 40; scrollX = 0; await tap(find("The devices. Tap the arrow")); const n2 = rows(); out.foldDev = folded("dev") && n2 > n; await tap(find("The devices. Tap the arrow")); out.devBack = !folded("dev") && rows() === n; }
      { send("w_cliplen", T, 0, 32); await till(() => S.steps[0] === 32); const a = !!find("Step 1,") && !find("Step 17,"); await tap(find("The next bar")); out.bars = a && !!find("Step 17,") && !find("Step 1,"); await tap(find("The bar before")); out.barBack = !!find("Step 1,"); send("w_cliplen", T, 0, 16); await till(() => S.steps[0] === 16); }
      // ---- the keys: ISO or PIANO, IN KEY or every note
      { const ps = () => keys().map((q) => q.key), ins = (a) => a.every((p) => trackScale(T).mask >> (p % 12) & 1), can = !!trackScale(T).ivs, a = ps(); out.isoKey = a.length === 8 * rows() && ins(a);
        await tap(find("Chromatic: ")); await till(() => (model.tracks[T].layout | 0) === 1); const b = ps(); out.isoAll = b.length === a.length && Math.max(...b) - Math.min(...b) === 7 + 5 * (rows() - 1); await tap(find("A piano's keys")); await till(() => (model.tracks[T].layout | 0) === 2); const c = ps(); out.piano = new Set(c).size === 12 * rows() + 1 && Math.max(...c) - Math.min(...c) === 12 * rows();
        await tap(find("Only the notes of ")); const d = ps(); out.pianoKey = !can || (ui.phKey === true && d.length < c.length && ins(d) && (model.tracks[T].layout | 0) === 2); await tap(find("Isomorphic: ")); await till(() => (model.tracks[T].layout | 0) === 0); out.isoAgain = ps().join() === a.join(); await tap(find("The keys an octave up")); out.up = ps()[0] === a[0] + 12; await tap(find("The keys an octave down")); out.down = ps().join() === a.join(); }
      // ---- fingers: two at once, one drawn along, each let go alone; the page left; with the bend strip
      { const k = keys(), [ax, ay] = mid(k[1]), [bx, by] = mid(k[3]), [cx, cy] = mid(k[4]); ev("pointerdown", ax, ay, 21); ev("pointerdown", bx, by, 22); F1(); out.two = down().join() === [k[1].key, k[3].key].sort((p, q) => p - q).join() && !two; ev("pointermove", cx, cy, 22); F1(); out.slide = down().includes(k[4].key) && !down().includes(k[3].key); ev("pointerup", ax, ay, 21); F1(); out.one = down().join() === String(k[4].key); ev("pointerup", cx, cy, 22); F1(); out.none = down().length === 0;
        ev("pointerdown", ax, ay, 21); F1(); dispatchEvent(new Event("blur")); F1(); out.left = down().length === 0 && keyFinger.size === 0; ev("pointerup", ax, ay, 21); }
      { send("w_set", T, 0, 5, 1); await till(() => pbOf(T).on && hits.some((q) => q.bendStrip)); const s1 = hits.find((q) => q.bendStrip), k = keys(), [ax, ay] = mid(k[2]), [sx, sy] = mid(s1), live = () => srcNow(ML_EXP, 1, false); out.strip = k.length === 7 * rows() && s1.x + s1.w <= Math.min(...k.map((q) => q.x)); ev("pointerdown", ax, ay, 21); ev("pointerdown", sx, sy, 22); for (let i = 1; i <= 6; i++) { ev("pointermove", sx, sy - i * 4, 22); F1(); } const bent = await till(() => live() > 0.6) && down().length === 1; ev("pointerup", sx, sy - 24, 22); const rest = await till(() => Math.abs(live() - 0.5) < 0.004) && down().length === 1; ev("pointerup", ax, ay, 21); F1(); out.bend = bent && rest && down().length === 0;
        await tap(find("A piano's keys")); await till(() => (model.tracks[T].layout | 0) === 2); F1(); out.pianoBend = !hits.some((q) => q.bendStrip) && !!find("Pad bend: on"); send("w_set", T, 0, 5, 0); send("w_set", T, 0, 0, 0); await till(() => !pbOf(T).on && (model.tracks[T].layout | 0) === 0); }
      // ---- a kit's pads: sixteen, or all where there is room
      select(0, 0); F1(); { const n = () => { F1(); return hits.filter((q) => q.key !== undefined).length; }, a = n(); await tap(find("The kit's second sixteen")); const hi = await till(() => curPad() >= 16) && hits.filter((q) => q.key !== undefined)[0].key === 52; await tap(find("The kit's first sixteen")); await till(() => curPad() < 16); ui.fold = { dev: true, steps: true }; const b = n(); ui.fold = {}; out.pads = a === 16 && hi && b === 32; }
      // ---- the session's clips are not hidden by a clip of the timeline's own past the thirty-second
      { const k = model.tracks[T], n = k.clips.length, tele = () => (stateOf(S.state, model, CAT)[16 + T * 20 + 5] | 0) & 0xffff, a = tele(); k.clips.push({ i: 47, notes: [[0, 0, 60, 100, 24]], locks: [] }); out.used = a !== 0 && tele() === a; k.clips.length = n; }
    } finally { for (const [k, d] of own) if (d) Object.defineProperty(window, k, d); else delete window[k]; for (const [k, v] of [["ptab", was.ptab], ["fold", was.fold], ["phHeads", was.heads], ["phKey", was.key], ["abwd", was.bw]]) if (v === undefined) delete ui[k]; else ui[k] = v; scrollX = 0; arrX = 0; fit(); F1(); }
    setArrange(true); F1(); out.desk = !PHONE && TLW === (ui.arrNums ? 18 : 135) && !find("The whole song."); setArrange(was.arrange); F1();
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["phone", "foldClips", "foldMix", "unfold", "narrow", "heads", "narrowAgain", "tools", "zoom", "select", "songMap", "row", "mute", "map", "foldDev", "devBack", "bars", "barBack", "isoKey", "isoAll", "piano", "pianoKey", "isoAgain", "up", "down", "two", "slide", "one", "none", "left", "strip", "bend", "pianoBend", "pads", "used", "desk"];
    out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.phone799Result = out; console.log("A PHONE HELD UPRIGHT page check", JSON.stringify(out));
    return out;
  },
  // An iPhone in Silent Mode hears the page (docs/M0-AUDIT.md 789): the page says that it plays; that it plays and records while the input is open or
  // asked for; and that it plays again once the input is refused or let go. A sound the browser paused goes on at the next touch. -> fdSelfTest.sound789Result
  sound789: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, set = (o, k, v) => { const d = Object.getOwnPropertyDescriptor(o, k); Object.defineProperty(o, k, { value: v, configurable: true, writable: true }); return () => { if (d) Object.defineProperty(o, k, d); else delete o[k]; }; };
    const ses = { type: "auto" }, asked = [], back = [set(navigator, "audioSession", ses)], M = navigator.mediaDevices;
    try {
      if (mic) micClose();
      soundIs("playback"); out.plays = ses.type === "playback";
      let give = null; if (M) back.push(set(M, "getUserMedia", async () => { asked.push(ses.type); if (!give) throw new Error("refused"); return give; }));
      out.refused = await micOpen() === false && asked[0] === "play-and-record" && ses.type === "playback";
      give = ac.createMediaStreamDestination().stream; out.open = await micOpen() === true && asked[1] === "play-and-record" && ses.type === "play-and-record";
      micClose(); out.shut = !mic && ses.type === "playback";
      await ac.suspend(); const was = ac.state; dispatchEvent(new PointerEvent("pointerup")); for (let i = 0; i < 40 && ac.state !== "running"; i++) await wait(25); out.wakes = was === "suspended" && ac.state === "running";
      await ac.suspend(); dispatchEvent(new Event("touchend")); for (let i = 0; i < 40 && ac.state !== "running"; i++) await wait(25); out.finger = ac.state === "running";
      back.push(set(navigator, "audioSession", undefined)); soundIs("playback"); out.without = true;
    } finally { if (mic) micClose(); back.reverse().forEach((f) => f()); if (ac.state !== "running") await ac.resume(); }
    const want = ["plays", "refused", "open", "shut", "wakes", "finger", "without"]; out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.sound789Result = out; console.log("AN IPHONE'S SOUND page check", JSON.stringify(out));
    return out;
  },
  // A phone held upright asks the engine for the pictures its rack draws, as the desk does (docs/M0-AUDIT.md 792): the window said to be 393 x 700,
  // BRACKISH's tank and an effect's picture arrive, what was asked is forgotten each frame, and nothing in sight asks for nothing. -> fdSelfTest.phone792Result
  phone792: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 4000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(30); frame1(); } return !!f(); };
    const T = 1, own = ["innerWidth", "innerHeight"].map((k) => [k, Object.getOwnPropertyDescriptor(window, k)]), tab = ui.ptab, got = (n) => !!(S.fxv && S.fxv[n] && S.fxv[n].length > 4);
    if (showMaster) { showMaster = false; strip = -1; }
    setArrange(false); bigKey = ""; menu = null; lockStep = -1; lockSet.clear(); select(T, 0); mouse = { x: -1, y: -1 };
    send("w_tracktype", T, 0, 1); send("w_engine", T, 12, 0); send("w_insert", T, 0, effectKinds().find((q) => q[0] === "WIDTH")[1]); await till(() => isBrackish(T) && par.get(BKP.ONHIT));
    const low = ui.tab; ui.tab = 1; frame1(); await till(() => fxSent.startsWith("[]") && !got(BK_SLOT)); ui.tab = low;      // (the desk's own asking over first: what arrives below is the phone's)
    try {
      for (const [k, v] of [["innerWidth", 393], ["innerHeight", 700]]) Object.defineProperty(window, k, { value: v, configurable: true, writable: true });
      fit(); ui.ptab = 2; scrollX = 0; frame1(); out.phone = PHONE;
      const r = devRects.find((d) => d.kind === "sound"); scrollX = r.x; Object.assign(bk, { V: null, t: -1, at: -1e9 }); frame1();
      out.tank = await till(() => bk.V && now - bk.at < 100 && got(BK_SLOT)); out.asked = fxSent.includes("[" + BK_SLOT + ",0]"); out.forgot = fxSeen.length === 0;
      { const e = devRects.find((d) => d.kind !== "sound" && d.x > r.x), n = () => Object.keys(S.fxv || {}).filter((k) => +k < BK_SLOT).length; if (e) scrollX += e.x + 20; await till(() => !got(BK_SLOT) && n() > 0); out.effect = n() > 0; out.gone = !got(BK_SLOT) && !fxSent.includes("[" + BK_SLOT + ","); if (!out.effect || !out.gone) out.effectSaw = [e && e.kind, fxSent, Object.keys(S.fxv || {})]; }
      ui.ptab = 0; frame1(); out.none = await till(() => fxSent.startsWith("[]") && Object.keys(S.fxv || {}).length === 0);
    } finally { for (const [k, d] of own) if (d) Object.defineProperty(window, k, d); else delete window[k]; ui.ptab = tab; scrollX = 0; fit(); frame1(); }
    out.back = !PHONE;
    projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["phone", "tank", "asked", "forgot", "effect", "gone", "none", "back"]; out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.phone792Result = out; console.log("A PHONE'S PICTURES page check", JSON.stringify(out));
    return out;
  },
  // PAD BEND on the page (797): the two values in the keys' LAYOUT list and on the phone's SOUND page, saved as steps of undo and said; the keys one to
  // the right on ISO KEY and ISO CHROM with the strip in their place, none on PIANO; the strip dragged goes where the finger goes, let go it springs
  // back, and it is never left bent: a list, another track, the keys shut. Two fingers: one bends what the other plays. JUNE's 0 to 12, what has none
  // and why, and the clip's lane BEND (796) drawn, painted and cleared. -> fdSelfTest.bend797Result
  bend797: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, frame1 = () => draw(performance.now()), till = async (f, ms = 3000) => { const t0 = performance.now(); while (!f() && performance.now() - t0 < ms) { await wait(20); frame1(); } return !!f(); }, heard = () => (flash && flash.text) || "";
    const T = 1, C = 5, sm = () => model.tracks[T], live = () => srcNow(ML_EXP, 1, false), rest = () => Math.abs(live() - 0.5) < 0.003, own = ["innerWidth", "innerHeight"].map((k) => [k, Object.getOwnPropertyDescriptor(window, k)]), tab = ui.ptab;
    const ev = (type, x, y, id = 1) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: id, pointerType: id > 1 ? "touch" : "mouse", isPrimary: id < 8, bubbles: true })); };
    const press = (h) => { const x = h.x + (h.w >> 1), y = h.y + (h.h >> 1); ev("pointermove", x, y); frame1(); ev("pointerdown", x, y); frame1(); ev("pointerup", x, y); frame1(); };
    const hitOf = (w) => { frame1(); return hits.find((h) => (h.tip || "").startsWith(w)); }, strip1 = () => { frame1(); return hits.find((h) => h.bendStrip); }, keys = () => { frame1(); return hits.filter((h) => h.bendKey); };
    const row = async (w) => { await wait(20); frame1(); return menu && menu.items.find((i) => (i.label || "").startsWith(w)); }, list = async () => { press(hitOf("Layout: ")); await wait(20); frame1(); return menu && menu.title === "LAYOUT"; };
    const names1 = () => keys().map((h) => h.tip.split(/[.,]/)[0]), rowsOf = () => { const m = new Map(); for (const h of keys()) (m.get(h.y) || m.set(h.y, []).get(h.y)).push([h.x, h.tip.split(/[.,]/)[0]]); return [...m.values()].map((r) => r.sort((a, b) => a[0] - b[0]).map((q) => q[1])); };
    const down = (h, dy, id = 1) => { const x = h.x + (h.w >> 1), y = h.y + (h.h >> 1); ev("pointermove", x, y, id); frame1(); ev("pointerdown", x, y, id); frame1(); for (let k = 1; k <= 8; k++) { ev("pointermove", x, y + dy * k / 8, id); frame1(); } return [x, y + dy]; };
    if (showMaster) { showMaster = false; strip = -1; }
    if (S.state[0] > 0) { send("w_play", 0); await wait(300); }
    setArrange(false); ui.tab = 0; ui.keys = true; ui.keyHold = false; bigKey = ""; menu = null; lockStep = -1; lockSet.clear(); select(T, C); mouse = { x: 2, y: H - 2 };
    send("w_tracktype", T, 0, 1); send("w_engine", T, 0, 0); send("w_set", T, 0, 0, 0); await till(() => sm().type === 0 && (sm().layout | 0) === 0 && tr(T).engine === 0); send("w_toggle", T, C, 8, 60); await till(() => (clipOf(model, T, C).notes || []).length === 1); select(T, C); await wait(200);
    // ---- the values
    out.fresh = !pbOf(T).on && pbOf(T).range === 2 && !strip1() && !("bend" in sm()) && !("brange" in sm());
    const n0 = rowsOf();
    out.list = await list() && menu.items.map((i) => i.label).filter(Boolean).join() === "ISO KEY,ISO CHROM,PIANO,PAD BEND,BEND RANGE: 2 ST";
    { const r = await row("PAD BEND"); menu = null; r.pick(); out.on = await till(() => pbOf(T).on) && heard() === "PAD BEND: ON. THE LEFT COLUMN BENDS." && !!strip1(); }
    { await list(); const r = await row("BEND RANGE"); menu = null; r.pick(); await wait(30); frame1(); out.ranges = !!menu && menu.title === "BEND RANGE" && menu.items.map((i) => i.label).join() === "1 ST,2 ST,3 ST,4 ST,5 ST,6 ST,7 ST,8 ST,9 ST,10 ST,11 ST,12 ST,24 ST" && menu.items.findIndex((i) => i.on) === 1;
      const q = menu.items.find((i) => i.label === "24 ST"); menu = null; q.pick(); out.range = await till(() => pbOf(T).range === 24) && heard() === "BEND RANGE: 24 SEMITONES."; }
    send("w_undo", 0); out.undoRange = await till(() => pbOf(T).range === 2) && pbOf(T).on; send("w_undo", 0); out.undoOn = await till(() => !pbOf(T).on) && !strip1(); send("w_undo", 1); send("w_undo", 1); out.redo = await till(() => pbOf(T).on && pbOf(T).range === 24);
    // ---- the keys one to the right, on both; none on the piano
    { const n1 = rowsOf(), s = strip1(), first = Math.min(...keys().map((h) => h.x)); out.shift = n0.length === 3 && n1.length === 3 && n1.every((r, i) => r.length === n0[i].length - 1 && r.every((n, k) => n === n0[i][k])); out.place = s.x < first && s.x + s.w <= first && s.h >= 3 * keyRH() - 4; }
    send("w_set", T, 0, 5, 0); send("w_set", T, 0, 0, 1); await till(() => (sm().layout | 0) === 1 && !pbOf(T).on); { const a = rowsOf(); send("w_set", T, 0, 5, 1); await till(() => pbOf(T).on); const b = rowsOf(); out.chrom = !!strip1() && b.length === 3 && b.every((r, i) => r.length === a[i].length - 1 && r.every((n, k) => n === a[i][k])); }
    { await list(); let r = await row("PIANO"); menu = null; r.pick(); await till(() => (sm().layout | 0) === 2); const a = heard(); await list(); r = await row("ISO KEY"); menu = null; r.pick(); await till(() => (sm().layout | 0) === 0); out.laySaid = !/BENDS/.test(a) && a.startsWith("LAYOUT PIANO: ") && /^LAYOUT ISO KEY: .*\. THE LEFT COLUMN BENDS\.$/.test(heard()); }
    send("w_set", T, 0, 0, 2); await till(() => (sm().layout | 0) === 2); out.piano = !strip1() && pbOf(T).on; { await list(); const r = await row("PAD BEND"); out.pianoSaid = r.on && / The piano here has none$/.test(r.tip); menu = null; }
    send("w_set", T, 0, 0, 0); await till(() => (sm().layout | 0) === 0 && !!strip1());
    // ---- the strip: a quarter of its height is half the way; let go, it springs back. A mouse, then a finger
    say("QUIET797");
    for (const [nm, id] of [["mouse", 1], ["finger", 7]]) for (const [w, dir] of [["Up", -1], ["Down", 1]]) {
      const s = strip1(), at = down(s, dir * s.h / 4, id), want = 0.5 - dir * 0.25; const got = await till(() => Math.abs(live() - want) < (id > 1 ? 0.13 : 0.07) && Math.abs(live() - 0.5) > 0.1), tip = strip1().tip, v = live(); ev("pointerup", at[0], at[1], id); frame1(); const back = await till(rest, 600);
      out[nm + w] = got && back && new RegExp("^Pitch bend: \\" + (dir < 0 ? "+" : "-") + "(1[0-4]|[5-9])\\.\\d\\d semitones\\.").test(tip) && pb.by === null; if (!out[nm + w]) out[nm + w + "Saw"] = [got, back, tip, v];
    }
    out.quiet = heard() === "QUIET797";                // (playing is not said)
    { const s = strip1(), at = down(s, -s.h, 7); out.end = await till(() => live() > 0.995); ev("pointerup", at[0], at[1], 7); await till(rest, 600); }
    // ---- never left hanging
    const hang = async (nm, away, back) => { const s = strip1(), at = down(s, -s.h / 3, 7), up = await till(() => live() > 0.7); away(); frame1(); frame1(); frame1(); await wait(30); const let1 = await (async () => { const t0 = performance.now(); while (pb.by !== null && performance.now() - t0 < 500) { await wait(20); frame1(); } return pb.by === null; })(); await wait(300); back(); await till(() => sel.t === T && !!strip1()); await wait(120); frame1(); out[nm] = up && let1 && rest(); ev("pointerup", at[0], at[1], 7); frame1(); };
    await hang("hangList", () => openMenu(60, 60, "A LIST", [{ label: "ONE", pick: () => {} }]), () => { menu = null; });
    await hang("hangTrack", () => select(2, 0), () => select(T, C));
    await hang("hangKeys", () => { ui.keys = false; }, () => { ui.keys = true; });
    await hang("hangOff", () => send("w_set", T, 0, 5, 0), () => send("w_set", T, 0, 5, 1));
    await hang("hangBlur", () => dispatchEvent(new Event("blur")), () => {});
    // ---- two fingers: the first bends, the second plays, and the other way round; each let go alone
    { const s = strip1(), at = down(s, -s.h / 3, 7), k = keys()[4], kx = k.x + (k.w >> 1), ky = k.y + (k.h >> 1), h = () => (hands.get(T) ? hands.get(T).down.size : 0); await till(() => live() > 0.7); ev("pointerdown", kx, ky, 8); frame1(); const held1 = h() === 1 && !two && pb.by === "drag"; await wait(80); const bent = live() > 0.7; ev("pointerup", kx, ky, 8); frame1(); const upk = h() === 0 && pb.by !== null; ev("pointerup", at[0], at[1], 7); out.bendPlay = held1 && bent && upk && await till(rest, 600);
      ev("pointerdown", kx, ky, 7); frame1(); const at2 = down(strip1(), s.h / 3, 8), dn = await till(() => live() < 0.3), both = h() === 1; ev("pointerup", at2[0], at2[1], 8); const sprung = await till(rest, 600) && h() === 1; ev("pointerup", kx, ky, 7); frame1(); out.playBend = dn && both && sprung && h() === 0 && pb.fingers.size === 0; }
    // ---- the lane BEND
    { menu = null; laneMenuAdd(100, 100, T, C); const r = await row("BEND"); menu = null; if (r) r.pick(); const L = () => seqLanes(T, C).find((l) => l.q.bend), id = find(sm().devices, "mix").id; out.lane = !!r && !!L() && heard() === "A LANE FOR BEND. A CLICK IN IT PUTS A LOCK.";
      if (out.lane) { const l = L(); send("w_lockput", T, C, 3, id, MXBEND, laneV(l.q, 0.75)); await till(() => L().locks.size === 1); out.lock = (clipOf(model, T, C).locks || []).some((q) => q[0] === 3 && q[1] === id && q[2] === 5 && Math.abs(q[3] - 0.75) < 1e-6); out.laneSaid = laneDev(L()) === "PITCH" && laneWords(L().q, 0.75) === "+12 ST" && laneWords(L().q, 0.5) === "0 ST" && laneWords(L().q, 0.24) === "-12.48 ST"; if (!out.laneSaid) out.laneSaw = [laneWords(L().q, 0.75), laneWords(L().q, 0.5), laneWords(L().q, 0.24)];
        bigKey = "seq"; frame1(); frame1(); out.laneDrawn = hits.some((h) => (h.tip || "").startsWith("BEND of PITCH: 1 lock in this clip.")); bigKey = ""; locksOff(T, C, L()); out.cleared = await till(() => (clipOf(model, T, C).locks || []).length === 0); } laneAdd.delete(T + ":" + C); }
    // ---- JUNE's own BEND; and what has none, and why
    const june = ENGINES.indexOf("JUNE"), strum = ENGINES.indexOf("STRUM"), brack = ENGINES.indexOf("BRACKISH");
    send("w_engine", T, june, 0); await till(() => isJune(T)); { pbRangeMenu(T, 60, 60); out.juneList = menu.items.length === 13 && menu.items[0].label === "0 ST" && menu.items[12].label === "12 ST"; const q = menu.items[7]; menu = null; q.pick(); const d = () => find(sm().devices, "src"), y = CAT.byType.get(d().type), id = y.params.find((p) => p.label === "BEND").id; out.june = await till(() => pbOf(T).range === 7 && Math.round(d().p[id]) === 7); }
    const why = async (eng, lay, w) => { send("w_engine", T, eng, 0); await till(() => tr(T).engine === eng); send("w_set", T, 0, 0, lay); await till(() => (sm().layout | 0) === lay); await list(); const a = await row("PAD BEND"), b = await row("BEND RANGE"), ok1 = a.off && a.tip === w && !b.off && !strip1(); menu = null; send("w_set", T, 0, 0, 0); await till(() => (sm().layout | 0) === 0); return ok1 && !!strip1(); };
    out.strum = await why(strum, 4, "Not on STRUM"); out.tanks = await why(brack, 5, "Not on TANKS");
    send("w_tracktype", T, 1, 0); out.sampler = await till(() => sm().type === 1 && !!strip1()) && pbOf(T).why === "";
    send("w_tracktype", T, 2, 0); out.kit = await till(() => sm().type === 2) && pbOf(T).why === "Not on a kit" && !strip1(); send("w_tracktype", T, 3, 0); out.audio = await till(() => sm().type === 3) && pbOf(T).why === "Not on audio" && !strip1();
    // ---- the phone's SOUND page
    send("w_tracktype", T, 0, 1); send("w_set", T, 0, 5, 0); await till(() => sm().type === 0 && tr(T).type === 0 && !pbOf(T).on); select(T, C);      // (the model and the lights each say the type, a moment apart: both)
    keysLet(); const foldWas = ui.fold;
    try {
      for (const [k, v] of [["innerWidth", 393], ["innerHeight", 700]]) Object.defineProperty(window, k, { value: v, configurable: true, writable: true });
      fit(); ui.ptab = 2; ui.fold = {}; frame1(); frame1(); const a = rowsOf(); out.phone = PHONE && !strip1() && a.length >= 1 && a.every((r) => r.length === 8);
      press(hitOf("Pad bend: off")); out.phoneOn = await till(() => pbOf(T).on && !!strip1()) && heard() === "PAD BEND: ON. THE LEFT COLUMN BENDS."; const b = rowsOf(), s = strip1(); out.phoneKeys = b.length === a.length && b.every((r, i) => r.length === 7 && r.every((n, k) => n === a[i][k])) && s.x < 3 && s.h > 30;
      { const at = down(strip1(), -s.h / 4, 7), up = await till(() => Math.abs(live() - 0.75) < 0.07); ev("pointerup", at[0], at[1], 7); out.phoneBend = up && await till(rest, 600); }
      press(hitOf("Bend range: ")); await wait(30); frame1(); out.phoneRange = !!menu && menu.title === "BEND RANGE"; menu = null;
      send("w_tracktype", T, 2, 0); await till(() => sm().type === 2); out.phoneKit = !hitOf("Pad bend") && !strip1();
    } finally { for (const [k, d] of own) if (d) Object.defineProperty(window, k, d); else delete window[k]; ui.ptab = tab; ui.fold = foldWas; fit(); frame1(); }
    ui.keys = false; projectReplaced("w_demo", "THE DEMO PROJECT"); await wait(1200);
    const want = ["fresh", "list", "on", "ranges", "range", "undoRange", "undoOn", "redo", "shift", "place", "chrom", "piano", "pianoSaid", "laySaid", "mouseUp", "mouseDown", "fingerUp", "fingerDown", "quiet", "end", "hangList", "hangTrack", "hangKeys", "hangOff", "hangBlur", "bendPlay", "playBend", "lane", "lock", "laneSaid", "laneDrawn", "cleared", "juneList", "june", "strum", "tanks", "sampler", "kit", "audio", "phone", "phoneOn", "phoneKeys", "phoneBend", "phoneRange", "phoneKit"];
    out.ok = want.every((k) => out[k] === true); out.not = want.filter((k) => out[k] !== true).join();
    window.fdSelfTest.bend797Result = out; console.log("PAD BEND page check", JSON.stringify(out));
    return out;
  },
  // STRUM (docs/DEVICES-PLAN.md 11.4; what mock-ups 14 and 15 promise): a chord key frets its chord; keys 1 to 7 too;
  // a drag across the strings strums them and a click plucks one; in the large view a finger dragged along the neck
  // moves to that fret and the shape is kept as the person's own
  strum: async () => {
    const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const frame1 = () => draw(performance.now()), wait = (ms) => new Promise((r) => setTimeout(r, ms));
    const find = (pre) => hits.find((h) => h.tip && h.tip.startsWith(pre)), mid = (h) => [h.x + (h.w >> 1), h.y + (h.h >> 1)];
    const press = (h) => { const [x, y] = mid(h); fire("pointermove", x, y); frame1(); fire("pointerdown", x, y); frame1(); fire("pointerup", x, y); frame1(); };
    const out = {};
    select(1, 0); send("w_engine", 1, 10, 0); bigKey = ""; await wait(900); frame1(); frame1();
    const P = (i) => par.get(i), ringing = () => S.sview ? [0, 1, 2, 3, 4, 5].filter((s) => S.sview[stOff(s) + 2] > 0.002).length : -1;
    { const h = find("Degree 3 of the scale"); if (h) { press(h); await wait(300); frame1(); } out.chordKey = !!h && val(P(16)) === stDegChord(2); }
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "5", bubbles: true })); await wait(300); out.key5 = val(P(16)) === stDegChord(4);
    { const h = find("The strings. Click one"); if (h) { fire("pointermove", h.x + 40, h.y + 2); frame1(); fire("pointerdown", h.x + 40, h.y + 2); frame1(); for (let k = 1; k <= 8; k++) { fire("pointermove", h.x + 40, h.y + 2 + k * (h.h - 4) / 8); frame1(); } fire("pointerup", h.x + 40, h.y + h.h - 2); frame1(); }
      await wait(150); out.strummedRinging = ringing(); }
    await wait(2500);
    { const h = find("The strings. Click one"); if (h) { fire("pointermove", h.x + h.w - 10, h.y + 6); fire("pointerdown", h.x + h.w - 10, h.y + 6); frame1(); fire("pointerup", h.x + h.w - 10, h.y + 6); frame1(); } await wait(150); out.pluckedRinging = ringing(); }
    bigKey = "src"; await wait(300); frame1(); frame1();
    { const ch = val(P(16)), f = find("Finger"); out.edited0 = S.sshapes ? S.sshapes[121 * 6 + ch] > 0 : null;
      if (f) { const [x, y] = mid(f); fire("pointermove", x, y); frame1(); fire("pointerdown", x, y); frame1(); for (let k = 1; k <= 6; k++) { fire("pointermove", x + k * 12, y); frame1(); } fire("pointerup", x + 72, y); frame1(); }
      await wait(400); frame1(); out.fingerFound = !!f; out.edited = S.sshapes ? S.sshapes[121 * 6 + ch] > 0 : null;
      const fg = hits.find((h) => h.tip && h.tip.startsWith("Put back the shape found")); if (fg) { press(fg); await wait(400); } out.forgot = S.sshapes ? !(S.sshapes[121 * 6 + ch] > 0) : null; }
    bigKey = "";
    out.pass = out.chordKey && out.key5 && out.strummedRinging >= 4 && out.pluckedRinging >= 1 && out.fingerFound && !out.edited0 && out.edited && out.forgot;
    window.fdSelfTest.strumResult = out; console.log("STRUM page check", JSON.stringify(out));
    return out;
  },
  // ZONES (11.5; what mock-ups 16 and 17 promise): sounds dropped on the map become zones on the key they land on; a
  // block's edge dragged in the large view moves that end of its range; a group key shows that group
  zones: async () => {
    const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const frame1 = () => draw(performance.now()), wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {};
    select(1, 0); send("w_engine", 1, 6, 0); bigKey = ""; await wait(900); frame1(); frame1();
    { const g = zGeom; mouse.x = g.ox + g.x + Math.round((50 - g.lo + 0.5) * g.kw); mouse.y = g.y + 10; out.dropKey = zDropKey();      // where a file let go on the map lands
      zonesAdd(1, [{ path: "builtin:1", name: "ONE" }], out.dropKey); zonesAdd(1, [{ path: "builtin:2", name: "TWO" }, { path: "builtin:3", name: "THREE" }], 62); }
    await wait(500); frame1();
    const Z = zonesOf(1); out.zones = Z.zones.length; out.firstOnKey = Z.zones[0] && (Z.zones[0].z[ZF.LO] | 0) === out.dropKey;
    send("w_zone", 1, 0, 1, ZF.GRP, 1); await wait(300); frame1();
    { const h = hits.find((q) => q.tip && q.tip.startsWith("Group 2")); if (h) { fire("pointermove", h.x + 2, h.y + 2); fire("pointerdown", h.x + 2, h.y + 2); frame1(); fire("pointerup", h.x + 2, h.y + 2); frame1(); } out.groupKey = !!h && zTab === 1; zTab = -1; }
    bigKey = "src"; send("w_zone", 1, 5, 0); await wait(300); frame1(); frame1();
    { const hs = hits.filter((q) => q.tip && q.tip.startsWith("Zone 1:") && q.start), h = hs[hs.length - 1], z0 = zonesOf(1).zones[0].z, lo0 = z0[ZF.LO] | 0, kw = h ? h.w / ((z0[ZF.HI] | 0) - lo0 + 1) : 1;      // (the large map's block: it alone is dragged)
      if (h) { const x0 = h.x + 1, y0 = h.y + (h.h >> 1); fire("pointermove", x0, y0); frame1(); fire("pointerdown", x0, y0); frame1(); for (let k = 1; k <= 4; k++) { fire("pointermove", x0 - k * kw, y0); frame1(); } fire("pointerup", x0 - 4 * kw, y0); frame1(); }
      await wait(400); out.edge = !!h && (zonesOf(1).zones[0].z[ZF.LO] | 0) === lo0 - 4; out.lo = [lo0, zonesOf(1).zones[0].z[ZF.LO] | 0]; }
    bigKey = "";
    out.pass = out.zones === 3 && out.firstOnKey && out.groupKey && out.edge;
    window.fdSelfTest.zonesResult = out; console.log("ZONES page check", JSON.stringify(out));
    return out;
  },
  // GRIII (11.6; what mock-ups 05 and 07 promise): the map's dot dragged moves MAP X and Y; FILL (HOLD) is on only
  // while held; a ring double-clicked is muted (11.14). Run after mfx("GRIII")
  griii: async () => {
    const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const frame1 = () => draw(performance.now()), wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, P = (i) => mfxp[0].get(i);
    bigKey = "mfx0"; await wait(200); frame1(); frame1();
    { const hs = hits.filter((q) => q.tip && q.tip.startsWith("MAP:")), h = hs[hs.length - 1], x0 = val(P(11)), y0 = val(P(12));
      if (h) { fire("pointermove", h.x + 10, h.y + h.h - 10); frame1(); fire("pointerdown", h.x + 10, h.y + h.h - 10); frame1(); for (let k = 1; k <= 5; k++) { fire("pointermove", h.x + 10 + k * 20, h.y + h.h - 10 - k * 20); frame1(); } fire("pointerup", h.x + 110, h.y + h.h - 110); frame1(); }
      await wait(300); out.map = [x0, y0, val(P(11)), val(P(12))]; out.mapMoved = !!h && val(P(11)) > 128 && val(P(12)) > 128; }
    { const h = hits.find((q) => q.tip && q.tip.startsWith("FILL (HOLD)"));
      if (h) { fire("pointermove", h.x + 4, h.y + 4); frame1(); fire("pointerdown", h.x + 4, h.y + 4); frame1(); await wait(200); out.fillHeld = val(P(7)); fire("pointerup", h.x + 4, h.y + 4); frame1(); await wait(200); out.fillAfter = val(P(7)); } }
    { const h = hits.filter((q) => q.tip && q.tip.startsWith("DROP (HOLD)")).pop(), was = val(P(8));        // DROP held: 80 while down, back to the knob's (the lead's ruling)
      if (h) { fire("pointermove", h.x + 4, h.y + 4); frame1(); fire("pointerdown", h.x + 4, h.y + 4); frame1(); await wait(200); out.dropHeld = val(P(8)); fire("pointerup", h.x + 4, h.y + 4); frame1(); await wait(200); out.dropAfter = val(P(8)); out.dropWas = was; } }
    { const B = blobOf(0), hs = hits.filter((q) => q.tip && q.tip.startsWith("SNARE:")), h = hs[hs.length - 1], was = B(15);
      if (h && h.dbl) { h.dbl(); await wait(300); } out.muted = !was && B(15) === 1; if (h && h.dbl && B(15)) { h.dbl(); await wait(300); } }
    bigKey = "";
    out.pass = out.mapMoved && out.fillHeld === 1 && out.fillAfter === 0 && out.dropHeld === 80 && out.dropAfter === out.dropWas && out.muted;
    window.fdSelfTest.griiiResult = out; console.log("GRIII page check", JSON.stringify(out));
    return out;
  },
  // CHORALROOT (11.8; what mock-up 05 promises): a type and an extension locked, a note played is that chord on its
  // root; with KEY on and no key down, a note alone plays the chord that belongs on it. Run after mfx("CHORALROOT")
  choral: async () => {
    const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const frame1 = () => draw(performance.now()), wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, P = (i) => mfxp[0].get(i), B = blobOf(0);
    const press = (pre) => { const h = hits.filter((q) => q.tip && q.tip.startsWith(pre)).pop(); if (h) { fire("pointermove", h.x + 3, h.y + 3); frame1(); fire("pointerdown", h.x + 3, h.y + 3); frame1(); fire("pointerup", h.x + 3, h.y + 3); frame1(); } return !!h; };
    const notes = () => { const z = zView(0); return z && z[0] ? Array.from({ length: z[0] }, (_, i) => z[1 + i]) : []; };
    bigKey = ""; frame1(); frame1();
    out.maj = press("MAJ. Click to put it down") || !!(B(0) >> 2 & 1); await wait(200);      // (MAJ may be down already: a new one's is)
    out.m7 = press("MAJ7. Click to put it down"); await wait(300);
    send("w_midiin", sel.t, 0x90, 60, 100); await wait(300); out.chord = notes(); send("w_midiin", sel.t, 0x80, 60, 0); await wait(200);
    blobSet(0, 0, 0); await wait(200);
    out.keyOn = press("KEY is off"); await wait(300);
    send("w_midiin", sel.t, 0x90, 62, 100); await wait(300); out.keyChord = notes(); send("w_midiin", sel.t, 0x80, 62, 0); await wait(200);
    const has = (a, want) => want.every((p) => a.includes(p));
    out.pass = out.maj && out.m7 && has(out.chord, [60, 64, 67, 71]) && out.keyOn && has(out.keyChord, [62, 65, 69]);
    window.fdSelfTest.choralResult = out; console.log("CHORALROOT page check", JSON.stringify(out));
    return out;
  },
  // EVIL GENIUS (11.11; what mock-ups 18 and 19 promise): the stairs dragged across change SPEED; in the large view an
  // OWN step dragged up changes its value, and the LOOP flag dragged moves where it loops from. Run after open(t, 11)
  evil: async () => {
    const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const frame1 = () => draw(performance.now()), wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, P = (i) => par.get(i);
    const dragH = (h, dx, dy, ax = 4, ay = 4) => { const x0 = h.x + ax, y0 = h.y + ay; fire("pointermove", x0, y0); frame1(); fire("pointerdown", x0, y0); frame1(); for (let k = 1; k <= 5; k++) { fire("pointermove", x0 + dx * k / 5, y0 + dy * k / 5); frame1(); } fire("pointerup", x0 + dx, y0 + dy); frame1(); };
    bigKey = ""; evMod = 0; setInt(2, P(EV.PAL(0, 0)), 0); await wait(300); frame1(); frame1();
    { const sp0 = P(EV.PAL(0, 2)).v, h = hits.find((q) => q.tip && q.tip.startsWith("PAL 1's frames as steps")); if (h) dragH(h, 60, 0); await wait(300); out.speed = !!h && P(EV.PAL(0, 2)).v !== sp0; }
    setInt(2, P(EV.PAL(1, 0)), 7); evBlobSet(1 * EV.OWNN + EV.OLOOP, 3); await wait(300);
    bigKey = "src"; await wait(200); frame1(); frame1();
    { const B = evBlob(), v0 = B[EV.OWNN + 0] | 0, h = hits.filter((q) => q.tip && q.tip.startsWith("Step 1:")).pop(); if (h) dragH(h, 0, -12, 4, 4); await wait(300); out.step = !!h && (evBlob()[EV.OWNN + 0] | 0) > v0; out.stepV = [v0, evBlob()[EV.OWNN + 0] | 0]; }
    frame1(); frame1();
    { const h = hits.filter((q) => q.tip && q.tip.startsWith("LOOP: from step 3")).pop(), l0 = evBlob()[EV.OWNN + EV.OLOOP] | 0; if (h) dragH(h, 40, 0, 2, 2); await wait(300); out.loop = !!h && (evBlob()[EV.OWNN + EV.OLOOP] | 0) !== l0; out.loopV = [l0, evBlob()[EV.OWNN + EV.OLOOP] | 0]; }
    bigKey = "";
    out.pass = out.speed && out.step && out.loop;
    window.fdSelfTest.evilResult = out; console.log("EVIL GENIUS page check", JSON.stringify(out));
    return out;
  },
  // the smaller MIDI effects (11.9; what mock-ups 01 and 04 promise): ARP's pattern picture dragged changes PATTERN, a
  // mod step clicked opens its kinds, a transpose bar dragged moves it; a MORE knob (RANDOM NOTE's NOTE -) turns.
  // Run after mfx("ARP") and mfx("RANDOM NOTE") (slots 0 and 1: both in sight)
  small: async () => {
    const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const rs = mfxOf(sel.t).find((d) => CAT.byType.get(d.type) && CAT.byType.get(d.type).panel === "randomnote");
    const frame1 = () => draw(performance.now()), wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, A = (i) => mfxp[0].get(i), R = (i) => mfxp[rs ? rs.at : 1].get(i);
    const dragH = (h, dx, dy) => { const x0 = h.x + 4, y0 = h.y + (h.h >> 1); fire("pointermove", x0, y0); frame1(); fire("pointerdown", x0, y0); frame1(); for (let k = 1; k <= 5; k++) { fire("pointermove", x0 + dx * k / 5, y0 + dy * k / 5); frame1(); } fire("pointerup", x0 + dx, y0 + dy); frame1(); };
    bigKey = ""; frame1(); frame1();
    { const p0 = val(A(1)), h = hits.find((q) => q.tip && q.tip.startsWith("PATTERN ") && q.tip.includes("Drag across")); if (h) dragH(h, 40, 0); await wait(300); out.pattern = !!h && val(A(1)) !== p0; }
    { const h = hits.find((q) => q.tip && q.tip.startsWith("MOD STEP 2:")); menu = null; if (h) { fire("pointermove", h.x + 2, h.y + 2); frame1(); fire("pointerdown", h.x + 2, h.y + 2); frame1(); fire("pointerup", h.x + 2, h.y + 2); frame1(); } out.modMenu = !!h && !!menu; menu = null; }
    { const B = blobOf(0), v0 = B(16 + 3), h = hits.find((q) => q.tip && q.tip.startsWith("TRANSPOSE STEP 4:")); if (h) dragH(h, 0, -16); await wait(300); out.transpose = !!h && blobOf(0)(16 + 3) !== v0; }
    { const v0 = R(0).v, h = hits.filter((q) => q.tip && /NOTE -|Note Down|Notes? Below/i.test(q.tip)).pop() || hits.find((q) => q.tip && q.tip.toUpperCase().includes(R(0).label.toUpperCase())); if (h) dragH(h, 0, -30); await wait(300); out.more = !!h && R(0).v !== v0; out.moreTip = h ? h.tip.slice(0, 40) : ""; }
    out.pass = out.pattern && out.modMenu && out.transpose && out.more;
    window.fdSelfTest.smallResult = out; console.log("MIDI effects page check", JSON.stringify(out));
    return out;
  },
  // WAVES (11.3; what picture 22 promises): the table's picture dragged up and down moves POSITION; the table's name
  // opens the tables (the large view); a filter's curve dragged across moves its cutoff. Run after open(t, 9, false)
  waves: async () => {
    const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const frame1 = () => draw(performance.now()), wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, P = (i) => par.get(i);
    const dragH = (h, dx, dy) => { const x0 = h.x + (h.w >> 1), y0 = h.y + (h.h >> 1); fire("pointermove", x0, y0); frame1(); fire("pointerdown", x0, y0); frame1(); for (let k = 1; k <= 5; k++) { fire("pointermove", x0 + dx * k / 5, y0 + dy * k / 5); frame1(); } fire("pointerup", x0 + dx, y0 + dy); frame1(); };
    bigKey = ""; frame1(); frame1();
    { const v0 = P(1).v, h = hits.find((q) => q.tip && /^Oscillator A/.test(q.tip) && q.drag && /POSITION|position/.test(q.tip)); if (h) dragH(h, 0, -20); await wait(300); out.position = !!h && P(1).v !== v0; out.posTip = h ? h.tip.slice(0, 50) : ""; }
    { const h = hits.find((q) => q.tip && q.tip.startsWith("Filter 1. Drag across")), v0 = P(29).v; if (h) dragH(h, 30, 0); await wait(300); out.cutoff = !!h && P(29).v !== v0; }
    { const h = hits.find((q) => q.tip && q.tip.startsWith("Oscillator A's table,")); if (h) { fire("pointermove", h.x + 4, h.y + 4); frame1(); fire("pointerdown", h.x + 4, h.y + 4); frame1(); fire("pointerup", h.x + 4, h.y + 4); frame1(); } out.tables = !!h && bigKey === "src"; bigKey = ""; }
    out.pass = out.position && out.cutoff && out.tables;
    window.fdSelfTest.wavesResult = out; console.log("WAVES page check", JSON.stringify(out));
    return out;
  },
  // modulator presets (9.3): an LFO's preset made, its RATE turned, the preset loaded back into its slot gives the
  // RATE it had; another loaded where no LFO is shown is added as a modulator more
  modPreset: async () => {
    const wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, t = sel.t;
    send("w_mod", t, 0, 0, 0); await wait(300); send("w_mod", t, 1, -1, 1); await wait(400); ui.modSel = 0;
    const p = presetOf(model, t, 96, CAT, "TEST LFO"); out.made = !!p && p.kind === "mod";
    const r0 = modp[0].get(2).v; setPar(DV_MOD1, modp[0].get(2), clamp(r0 + 0.3)); await wait(400);
    out.turned = Math.abs(modp[0].get(2).v - r0) > 0.1;
    loadPreset({ name: "TEST LFO", text: p.text }, t); await wait(500);
    out.back = Math.abs(modp[0].get(2).v - r0) < 0.01;
    send("w_mod", t, 1, -1, 2); await wait(400); const n0 = modN(); ui.modSel = n0 - 1;      // (a RANDOM shown: an LFO's preset goes in as one more)
    loadPreset({ name: "TEST LFO", text: p.text }, t); await wait(500); out.added = modN() === n0 + 1 && modKind(n0) === 1;
    out.pass = out.made && out.turned && out.back && out.added;
    window.fdSelfTest.modPresetResult = out; console.log("modulator presets check", JSON.stringify(out));
    return out;
  },
  big: (k) => { bigKey = k; },
  // where the devices are, the rack scrolled, and a part of the screen shown alone at the window's size to be looked at
  rects: () => devRects.map((d) => ({ ...d })), scroll: (v) => { scrollX = v; }, send: (...a) => send(...a), fxv: () => S && S.fxv,
  view: (x, y, w, h) => {
    let o = document.getElementById("fdView");
    if (!w) { if (o) o.remove(); return; }
    if (!o) { o = document.createElement("canvas"); o.id = "fdView"; o.style.cssText = "position:fixed;left:0;top:0;z-index:99;background:#000;image-rendering:pixelated"; document.body.appendChild(o); }
    const k = cv.width / FW; o.width = Math.round(w * k); o.height = Math.round(h * k);
    o.getContext("2d").drawImage(cv, x * k, y * k, w * k, h * k, 0, 0, o.width, o.height);
    const sc = Math.min(innerWidth / o.width, innerHeight / o.height); o.style.width = o.width * sc + "px"; o.style.height = o.height * sc + "px";
  },
  // EQ 8 (10.5): band 3's square dragged up raises its gain, the wheel over it narrows it, a double click resets it.
  // Run after ins(["EQ 8"]) with the rack showing it
  eq8: async () => {
    const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
    const frame1 = () => draw(performance.now()), wait = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, slot = 0, P = (i) => ins[slot].get(i), B = (i) => iblobOf(slot)(i);      // (read afresh: the project comes back after each change)
    frame1(); frame1();
    const h = hits.filter((q) => q.tip && q.tip.startsWith("Band 3:")).pop();
    out.found = !!h;
    if (h) {
      const g0 = P(10).v, cx = h.x + 5, cy = h.y + 5;
      fire("pointermove", cx, cy); frame1(); fire("pointerdown", cx, cy); frame1();
      for (let k = 1; k <= 4; k++) { fire("pointermove", cx, cy - k * 5); frame1(); }
      fire("pointerup", cx, cy - 20); frame1(); await wait(300);
      out.gainUp = P(10).v > g0 + 0.05; out.chosen = B(87);
      frame1(); const hw = hits.filter((q) => q.tip && q.tip.startsWith("Band 3:")).pop(), q0 = B(E8.B(2, E8.Q)); out.q0 = q0; hw && hw.wheel && hw.wheel(0, -200); out.qNow = B(E8.B(2, E8.Q)); await wait(300); out.qLater = B(E8.B(2, E8.Q)); out.narrower = B(E8.B(2, E8.Q)) > q0;
      const h2 = hits.filter((q) => q.tip && q.tip.startsWith("Band 3:")).pop(); h2 && h2.dbl && h2.dbl(); await wait(300);
      out.reset = Math.abs(P(10).v - 0.5) < 0.01 && B(E8.B(2, E8.Q)) === 71;
    }
    out.pass = out.found && out.gainUp && out.chosen === 2 && out.narrower && out.reset;
    window.fdSelfTest.eq8Result = out; console.log("EQ 8 page check", JSON.stringify(out));
    return out;
  },
  // SCOPE (10.11): each KIND draws something in its picture, and what is drawn changes when a note sounds; OPTIONS opens
  // the column, the device grows to 393 and the engine keeps it open. Run on a fresh page: it puts SCOPE on track 2
  scope: async () => {
    const T = window.fdSelfTest, W2 = (ms) => new Promise((r) => setTimeout(r, ms)), frame1 = () => draw(performance.now()), out = { kinds: {} }, t = 1;
    T.ins(["SCOPE"], t); await W2(1200);
    const slot = 0, dv = 4, P = (i) => ins[slot].get(i), at = () => devRects.find((d) => d.kind === "ins" && d.slot === slot);
    const lit = () => {                                  // the well's dots that are not its ground: how many, and a print of them
      frame1(); const r = at(); if (!r) return [0, ""];
      const k = cv.width / FW, px = pix(Math.round((r.x + 5) * k), Math.round((r.y + DH + 5) * k), Math.round(298 * k), Math.round(120 * k)).data;
      let n = 0, h = 0;
      for (let i = 0; i < px.length; i += 4 * 3) { const on = px[i] + px[i + 1] + px[i + 2] > 120; if (on) { n++; h = (h * 31 + i) >>> 0; } }
      return [n, h];
    };
    scrollX = Math.max(0, at().x + scrollX - 40); frame1();
    setPar(dv, P(8), 0);                                 // SPEED nothing: what moves is the sound
    for (let kind = 0; kind < 7; kind++) {
      setInt(dv, P(7), kind); await W2(500);
      send("w_pad", t, 60, 0); await W2(900); const quiet = lit(), vq = S.fxv && S.fxv[slot] ? [...S.fxv[slot].slice(0, 4)] : [];
      send("w_pad", t, 60, 110); await W2(900); const loud = lit(), vl = S.fxv && S.fxv[slot] ? [...S.fxv[slot].slice(0, 4)] : [];
      send("w_pad", t, 60, 0);
      out.kinds[SC_KINDS[kind]] = { quiet: quiet[0], loud: loud[0], changed: quiet[1] !== loud[1], heard: kind >= 2 ? +(vl[3] || 0).toFixed(2) : +(vl[1] || -120).toFixed(1) };
    }
    out.allDraw = Object.values(out.kinds).every((k) => k.loud > 20);
    out.allChange = Object.values(out.kinds).every((k) => k.changed);
    setInt(dv, P(7), 0); await W2(300); frame1();
    const w0 = at().w, tab = hits.filter((q) => q.tip && q.tip.startsWith("OPTIONS: click to open")).pop();
    out.tabFound = !!tab; tab && tab.click && tab.click(); await W2(900); frame1();
    out.wOpen = at().w; out.kept = (iblobDev(slot) || {}).blob ? iblobDev(slot).blob[0] : 0; out.wFolded = w0;
    out.pass = out.allDraw && out.allChange && w0 === 315 && out.wOpen === 393 && out.kept === 1;
    window.fdSelfTest.scopeResult = out; console.log("SCOPE page check", JSON.stringify(out));
    return out;
  },
  // FEVER DREAM in SCOPE (docs/M0-AUDIT.md 165), on a fresh page: the owner's file loads and draws, it moves by itself,
  // the sound and the notes reach it, each ART and PALETTE draws its own, FREEZE holds it, the device widens
  // LIGHTHOUSE in SCOPE (docs/M0-AUDIT.md 169), on a fresh page: the film loads and is drawn in two tones and no more,
  // it goes forward by itself and stands under FREEZE, a note sends it on, each LIGHT draws, PALETTE's pairs are its
  // two tones and it glides from one to the next, the FADEs are there and fade, the lists hold what they should. -> fdSelfTest.lightResult
  lighthouse: async () => {
    const W2 = (ms) => new Promise((r) => { const ch = new MessageChannel(), t0 = performance.now(); ch.port1.onmessage = () => (performance.now() - t0 >= ms ? r() : ch.port2.postMessage(0)); ch.port2.postMessage(0); });
    const T = window.fdSelfTest, out = { lights: {}, pals: {} }, t = 1, dv = 4;
    T.lightResult = null;
    T.ins(["SCOPE"], t); await W2(1200); T.insSet(0, 7, 8); await W2(500);
    T.wellLook(0);
    const one = (word) => T.hitsOf(word)[0], tap = async (q, dx = 5, dy = 4) => { T.press(q.x + dx, q.y + dy); await W2(280); };
    const P = (i) => ins[0].get(i), frame1 = () => draw(performance.now()), run = async (n, ms = 50) => { for (let i = 0; i < n; i++) { frame1(); await W2(ms); } };
    if (!one("LIGHT: ")) await tap(one("OPTIONS: click to open"), 3, 40);
    T.wellLook(0);
    out.kind = one("KIND: ") ? one("KIND: ").tip.split(".")[0] : "";
    const t0 = performance.now();
    while (lightState().state !== "ready" && lightState().state !== "failed" && performance.now() - t0 < 40000) { frame1(); await W2(200); }
    out.state = lightState().state; out.why = lightState().why; out.frames = lightState().frames; out.loadMs = Math.round(performance.now() - t0);
    await run(30); out.wOpen = devRects.find((d) => d.kind === "ins" && d.slot === 0).w;
    // two tones and no more: every dot of the picture is the ink or the paper
    const tones = () => { frame1(); const wl = hits.filter((q) => String(q.tip || "").startsWith("LIGHTHOUSE, the film")).pop(), k = cv.width / FW, d = pix(Math.round((wl.x + 40) * k), Math.round((wl.y + 6) * k), Math.round(180 * k), Math.round(100 * k)).data, m = new Map();
      for (let i = 0; i < d.length; i += 4) { const key = d[i] + "," + d[i + 1] + "," + d[i + 2]; m.set(key, (m.get(key) || 0) + 1); } return [...m].sort((a, b) => b[1] - a[1]); };
    send("w_set", t, dv, 13, 1); await W2(200); setInt(dv, P(15), 1); await run(60);        // MONO, the film's own, EVOLVE at its top: there in a moment
    const tn = tones(); out.tones = tn.length; out.mono = tn.slice(0, 2).map((x) => x[0]).sort().join(" ");
    const a = lightLook().pos; await run(20); const b = lightLook().pos; out.moves = b !== a; out.seeks = lightState().frame >= 0;
    setInt(dv, P(6), 1); await W2(300); await run(4); const f1 = lightLook().pos, h1 = T.wellLook(0).h; await run(10); out.frozenHolds = lightLook().pos === f1 && T.wellLook(0).h === h1;
    setInt(dv, P(6), 0); await W2(200);
    // a note sends it on: FOLLOWS NOTE, its hits counted and the journey further than by itself in the same time
    setInt(dv, P(10), 3); await W2(300); await run(10);
    const q0 = lightLook().pos, hits0 = lightLook().hits; await run(20); const alone = (lightLook().pos - q0 + out.frames) % out.frames;
    const q1 = lightLook().pos;
    for (let i = 0; i < 4; i++) { send("w_pad", t, 60 + i, 120); await run(3); send("w_pad", t, 60 + i, 0); await run(2); }
    const pushed = (lightLook().pos - q1 + out.frames) % out.frames; out.alone = +alone.toFixed(1); out.pushed = +pushed.toFixed(1); out.noteHits = lightLook().hits - hits0;
    setInt(dv, P(10), 0); await W2(200);
    for (let k = 0; k < 3; k++) { setInt(dv, P(11), k); await W2(250); await run(12); const x1 = T.wellLook(0); await run(8); out.lights[SC_SHAPE[SC_LIGHT][k]] = { drawn: x1.n, moves: x1.h !== T.wellLook(0).h }; }
    setInt(dv, P(11), 0); await W2(200);
    // PALETTE: each pair is its two tones; from one to the next it glides (EVOLVE low: seen on the way)
    for (let k = 0; k < 6; k++) { setInt(dv, P(15), k); await run(40); out.pals[SC_PALW[k]] = lightLook().ink.join(","); }
    send("w_set", t, dv, 13, 0.02); await W2(200); setInt(dv, P(15), 1); await run(6); const mid = lightLook().ink; await run(6); const mid2 = lightLook().ink;
    out.glides = mid.join(",") !== out.pals.RED && mid.join(",") !== out.pals.MONO && mid2.join(",") !== mid.join(",");
    send("w_set", t, dv, 13, 0.5); await W2(200);
    // FADE 1 BAR: by itself, from pair to pair (the song stands: a bar at its tempo, two seconds at 120)
    setInt(dv, P(15), 6); await W2(300); await run(8); const fa = lightLook().ink.join(","); await run(12); const fb = lightLook().ink.join(","); await run(12); const fc = lightLook().ink.join(",");
    out.fades = new Set([fa, fb, fc]).size === 3 && [fa, fb, fc].filter((x) => Object.values(out.pals).includes(x)).length <= 1; out.fadeInks = [fa, fb, fc];
    out.fadeTones = tones().length;
    setInt(dv, P(15), 10); await W2(300); frame1(); out.cycle = one("PALETTE: ").tip.split(".")[0];
    await tap(one("PALETTE: ")); out.palMenu = T.menuOf().length; window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(200);
    await tap(one("KIND: ")); out.kindMenu = T.menuOf().length; window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(200);
    await tap(one("FILM: ")); out.filmMenu = T.menuOf().join(","); window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(200);
    await tap(one("LIGHT: ")); out.lightMenu = T.menuOf().join(","); window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(200);
    setInt(dv, P(15), 0); await W2(200);
    out.pass = out.kind === "KIND: LIGHTHOUSE" && out.wOpen === 479 && out.state === "ready" && out.frames === 768 && out.tones === 2 && out.mono === "12,15,21 230,233,236" && out.moves && out.seeks && out.frozenHolds
      && out.noteHits >= 3 && out.pushed > out.alone * 1.3 && Object.values(out.lights).every((x) => x.drawn > 200 && x.moves) && new Set(Object.values(out.pals)).size === 6 && out.glides
      && out.fades && out.fadeTones === 2 && out.cycle === "PALETTE: FADE 16 BARS" && out.palMenu === 11 && out.kindMenu === 10 && out.filmMenu === "TUNNEL WHITE" && out.lightMenu === "BEAM,RINGS,STORM";
    T.lightResult = out; console.log("LIGHTHOUSE page check", JSON.stringify(out));
    return out;
  },
  // ZOETROPE (docs/M0-AUDIT.md 170): the loops load and one plays, in the eight levels a channel of his look; a loop
  // named stays under hits, AUTO changes with them (REACT at full) and not at all (REACT at nothing), NEXT goes to the
  // one after, EVOLVE changes it by itself; SPEED's rates, FREEZE, a CUT that takes time, the twelve palettes, the
  // lists and the knobs' words. -> fdSelfTest.zoeResult
  zoetrope: async () => {
    const W2 = (ms) => new Promise((r) => { const ch = new MessageChannel(), t0 = performance.now(); ch.port1.onmessage = () => (performance.now() - t0 >= ms ? r() : ch.port2.postMessage(0)); ch.port2.postMessage(0); });
    const T = window.fdSelfTest, out = { pals: {} }, t = 1, dv = 4;
    T.zoeResult = null;
    T.ins(["SCOPE"], t); await W2(1200); T.insSet(0, 7, 9); await W2(500);
    T.wellLook(0);
    const one = (word) => { const h = T.hitsOf(word); return h.find((q) => q.tip.startsWith(word)) || (/: $/.test(word) ? undefined : h[0]); }, tap = async (q, dx = 5, dy = 4) => { T.press(q.x + dx, q.y + dy); await W2(280); };      // (a control by the start of its words: the picture's own words name the controls too)
    const P = (i) => ins[0].get(i), frame1 = () => draw(performance.now()), run = async (n, ms = 50) => { for (let i = 0; i < n; i++) { frame1(); await W2(ms); } };
    const esc = async () => { window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(200); };
    if (!one("LOOP: ")) await tap(one("OPTIONS: click to open"), 3, 40);
    T.wellLook(0);
    out.kind = one("KIND: ") ? one("KIND: ").tip.split(".")[0] : "";
    const t0 = performance.now();
    while ((zoeState().state !== "ready" || zoeState().frame < 0) && zoeState().state !== "failed" && performance.now() - t0 < 40000) { frame1(); await W2(200); }
    out.state = zoeState().state; out.why = zoeState().why; out.frames = zoeState().frames; out.loadMs = Math.round(performance.now() - t0);
    await run(20); out.wOpen = devRects.find((d) => d.kind === "ins" && d.slot === 0).w;
    const tones = () => { frame1(); const wl = hits.filter((q) => String(q.tip || "").startsWith("ZOETROPE")).pop(), k = cv.width / FW, d = pix(Math.round((wl.x + 40) * k), Math.round((wl.y + 6) * k), Math.round(180 * k), Math.round(100 * k)).data, m = new Map();
      let sum = 0, lv = true; const L8 = new Set([0, 36, 73, 109, 146, 182, 219, 255]);
      for (let i = 0; i < d.length; i += 4) { const key = d[i] + "," + d[i + 1] + "," + d[i + 2]; m.set(key, (m.get(key) || 0) + 1); sum += d[i] + d[i + 1] + d[i + 2]; if (!L8.has(d[i]) || !L8.has(d[i + 1]) || !L8.has(d[i + 2])) lv = false; }
      return { n: m.size, top: [...m].sort((a, b) => b[1] - a[1]).slice(0, 2).map((x) => x[0]).sort().join(" "), mean: sum / (d.length / 4 * 3), levels8: lv }; };
    const pads = async (n) => { for (let i = 0; i < n; i++) { send("w_pad", t, 60 + i, 120); await run(4); send("w_pad", t, 60 + i, 0); await run(4); } };
    send("w_set", t, dv, 13, 0); send("w_set", t, dv, 12, 0); await W2(200);       // EVOLVE off, MADNESS at nothing: nothing changes it but what is asked
    // a loop named: it is the one, it plays, FREEZE holds it, and hits do not change it
    setInt(dv, P(11), SC_ZFREE + 4); setInt(dv, P(10), 3); await run(30);
    out.named = zoeLook().name; out.live = zoeLook().live;
    const own = tones(); out.own = { n: own.n, levels8: own.levels8 };
    const a = zoeLook().pos; await run(10); const b = zoeLook().pos; out.moves = a !== b;
    const adv = async (ms) => { const n = ZOE_LOOPS[zoeLook().loop][2], p0 = zoeLook().pos, w0 = performance.now(); await run(10, 50); return ((zoeLook().pos - p0 + n) % n) / ((performance.now() - w0) / 1000); };
    out.fps1 = +(await adv()).toFixed(1);
    send("w_set", t, dv, 8, 1); await W2(200); await run(3); out.fps4 = +(await adv()).toFixed(1); out.speedWord4 = one("SPEED  ") ? one("SPEED  ").tip.split("\n")[0] : "";
    send("w_set", t, dv, 8, 0); await W2(200); await run(3); out.fpsQ = +(await adv()).toFixed(1);
    send("w_set", t, dv, 8, 0.4); await W2(200); await run(3); out.speedWord1 = one("SPEED  ") ? one("SPEED  ").tip.split("\n")[0] : "";
    setInt(dv, P(6), 1); await W2(300); await run(4); const f1 = zoeLook().pos, h1 = T.wellLook(0).h; await run(8); out.frozenHolds = zoeLook().pos === f1 && T.wellLook(0).h === h1;
    // the twelve palettes, on the held picture: OWN and the runs in the eight levels, the six in two tones, NEGATIVE the other way about
    for (let k = 0; k < 14; k++) { setInt(dv, P(15), k); await W2(150); await run(8); const x = tones(); out.pals[SC_PALWZ[k]] = { n: x.n, levels8: x.levels8, mean: Math.round(x.mean), top: k >= 1 && k <= 6 ? x.top : "" }; }
    setInt(dv, P(15), 0); setInt(dv, P(6), 0); await W2(200);
    const c0 = zoeLook().changes, h0 = zoeLook().hits; await pads(4); out.namedStays = zoeLook().name === out.named && zoeLook().changes === c0; out.noteHits = zoeLook().hits - h0;
    // AUTO: REACT at full, each note changes it; at nothing, none does
    setInt(dv, P(11), 0); send("w_set", t, dv, 9, 1); await W2(200); await run(4);
    const c1 = zoeLook().changes, seen = new Set([zoeLook().name]); for (let i = 0; i < 4; i++) { await pads(1); await run(6); seen.add(zoeLook().name); }
    out.autoChanges = zoeLook().changes - c1; out.autoLoops = seen.size;
    send("w_set", t, dv, 9, 0); await W2(200); const c2 = zoeLook().changes; await pads(3); out.deafChanges = zoeLook().changes - c2;
    // NEXT: the one after
    const l0 = zoeLook().loop; await tap(one("NEXT: goes")); await run(8); out.next = zoeLook().loop === (l0 + 1) % ZOE_LOOPS.length; out.loopWord = one("LOOP: ") ? one("LOOP: ").tip.split(".")[0] : "";
    // a CUT that takes time: DISSOLVE, the old still in part of the picture for a moment
    setInt(dv, P(14), 1); await W2(200); setInt(dv, P(11), SC_ZFREE + 9); let low = 1; for (let i = 0; i < 16; i++) { frame1(); await W2(40); low = Math.min(low, zoeLook().trans); }
    await run(10); out.dissolves = low < 1 && zoeLook().trans >= 1 && zoeLook().live === 9; out.transLow = +low.toFixed(2);
    setInt(dv, P(14), 0); setInt(dv, P(11), 0); await W2(200);
    // EVOLVE: by itself, every bar (the song stands: a bar at its tempo, two seconds at 120)
    send("w_set", t, dv, 13, 1); await W2(200); await run(4); const c3 = zoeLook().changes; await run(50); out.evolves = zoeLook().changes - c3; out.evolveWord = one("EVOLVE  ") ? one("EVOLVE  ").tip.split("\n")[0] : "";
    send("w_set", t, dv, 13, 0.5); send("w_set", t, dv, 9, 0.7); send("w_set", t, dv, 12, 0.45); await W2(200);
    await tap(one("SYNC is off")); await run(6); out.sync = !!one("SYNC is on") && val(P(1)) === 1; const s0 = zoeLook().pos; await run(8); out.syncMoves = zoeLook().pos !== s0; await tap(one("SYNC is on")); await run(2);
    // HITS: COLOUR, each note a change of colour and the loop left; CHORD, one note the colour and two together the loop
    send("w_set", t, dv, 13, 0); send("w_set", t, dv, 9, 1); setInt(dv, P(11), 0); setInt(dv, P(4), 0); await W2(200); await run(4);
    { const c5 = zoeLook().changes, k5 = zoeLook().colours; await pads(3); out.hitColour = { changes: zoeLook().changes - c5, colours: zoeLook().colours - k5 }; }
    setInt(dv, P(4), 3); await W2(200); await run(4);
    { const c6 = zoeLook().changes, k6 = zoeLook().colours, ch6 = zoeLook().chords; await pads(1); await run(4); const oneNote = { changes: zoeLook().changes - c6, colours: zoeLook().colours - k6 };
      const c7 = zoeLook().changes, k7 = zoeLook().colours; send("w_pad", t, 60, 120); send("w_pad", t, 64, 120); send("w_pad", t, 67, 120); await run(6); send("w_pad", t, 60, 0); send("w_pad", t, 64, 0); send("w_pad", t, 67, 0); await run(4);
      out.hitChord = { oneNote, chord: { changes: zoeLook().changes - c7, colours: zoeLook().colours - k7, chords: zoeLook().chords - ch6 } }; }
    setInt(dv, P(4), 1); await W2(200);
    // FOLLOWS ALL: the fifth; notes are still hits in it
    setInt(dv, P(10), 4); await W2(200); await run(3); out.followsWord = one("FOLLOWS: ") ? one("FOLLOWS: ").tip.split(".")[0] : ""; { const h8 = zoeLook().hits; await pads(2); out.allHits = zoeLook().hits - h8; }
    await tap(one("FOLLOWS: ")); out.followsMenu = T.menuOf().join(","); await esc(); setInt(dv, P(10), 3); await W2(200);
    // LOOP RANDOM: each time it comes round, another (REACT at nothing, EVOLVE off, 4X: the longest loop is round in four seconds)
    send("w_set", t, dv, 9, 0); send("w_set", t, dv, 8, 1); send("w_set", t, dv, 12, 1); await pads(3); setInt(dv, P(11), 2); await W2(200); await run(4); { const c9 = zoeLook().changes; await run(100); out.randomRounds = zoeLook().changes - c9; } send("w_set", t, dv, 12, 0.45);
    send("w_set", t, dv, 8, 0.4); setInt(dv, P(11), 0); await W2(200);
    // CUT RANDOM: one of the four each time
    setInt(dv, P(14), 4); await W2(200); { const ways = new Set(); for (let i = 0; i < 6; i++) { setInt(dv, P(11), SC_ZFREE + i); await run(8); ways.add(zoeLook().way); } out.cutWays = [...ways].sort().join(""); out.cutWord = one("CUT: ") ? one("CUT: ").tip.split(".")[0] : ""; }
    setInt(dv, P(14), 0); setInt(dv, P(11), SC_ZFREE + 11); await W2(200); await run(10);
    // the morphs, a bar each (the song stands: two seconds at 120): MORPH 1 BIT is two tones on their way between pairs; MORPH HUE in the eight levels, part one colouring and part the next
    setInt(dv, P(3), 0); setInt(dv, P(15), 12); await W2(200); await run(12); { const i1 = zoeLook().ink.join(","); await run(10); const i2 = zoeLook().ink.join(","); const x = tones(); out.morph1 = { moves: i1 !== i2, n: x.n, i1, i2 }; }
    setInt(dv, P(15), 13); await W2(200); await run(6); { const p1 = zoeLook().part; await run(8); const p2 = zoeLook().part; const x = tones(); out.morphHue = { moves: p1 !== p2 && p2 > 0 && p2 < 1, levels8: x.levels8, n: x.n }; }
    out.morphWord = one("MORPH: ") ? one("MORPH: ").tip.split(".")[0] : ""; setInt(dv, P(3), 2); setInt(dv, P(15), 0); await W2(200);
    // PIXEL: at 8X the picture is of few, large pixels: far fewer changes of colour along a row than at 1X; and a pixel is whole dots, hard-edged
    const edges = () => { frame1(); const wl = hits.filter((q) => String(q.tip || "").startsWith("ZOETROPE")).pop(), k = cv.width / FW, d = pix(Math.round((wl.x + 20) * k), Math.round((wl.y + 60) * k), Math.round(256 * k), 1).data; let n = 0, runs = [], len = 1;
      for (let i = 4; i < d.length; i += 4) { if (d[i] !== d[i - 4] || d[i + 1] !== d[i - 3] || d[i + 2] !== d[i - 2]) { n++; runs.push(len); len = 1; } else len++; } return { n, k, least: runs.length > 2 ? Math.min(...runs.slice(1)) : 0 }; };
    setInt(dv, P(6), 1); await W2(200); await run(3); const e1 = edges(); send("w_set", t, dv, 2, 1); await W2(200); await run(3); const e8 = edges(); out.pixel = { edges1: e1.n, edges8: e8.n, least8: e8.least / e8.k, word: one("PIXEL  ") ? one("PIXEL  ").tip.split("\n")[0] : "" };
    send("w_set", t, dv, 2, 0); setInt(dv, P(6), 0); send("w_set", t, dv, 13, 0.5); send("w_set", t, dv, 9, 0.7); await W2(200); await run(3);
    await tap(one("HITS: ")); out.hitsMenu = T.menuOf().join(","); await esc();
    await tap(one("MORPH: ")); out.morphMenu = T.menuOf().length; await esc();
    out.swatch = !!one("The colours now");
    await tap(one("LOOP: ")); out.loopMenu = T.menuOf().length; out.loopMenu3 = T.menuOf().slice(0, 3).join(","); await esc();
    await tap(one("PALETTE: ")); out.palMenu = T.menuOf().join(","); await esc();
    await tap(one("CUT: ")); out.cutMenu = T.menuOf().join(","); await esc();
    await tap(one("KIND: ")); out.kindMenu = T.menuOf().length; await esc();
    setInt(dv, P(10), 0); await W2(200);
    const two = ["AMBER", "MONO", "GOLD", "GREEN", "BONE", "RED"], full = ["OWN", "HEAT", "ICE", "NEON", "NEGATIVE", "HUE SPIN", "MORPH HUE"];
    out.more = out.hitColour.changes === 0 && out.hitColour.colours === 3 && out.hitChord.oneNote.changes === 0 && out.hitChord.oneNote.colours === 1 && out.hitChord.chord.changes === 1 && out.hitChord.chord.colours === 0 && out.hitChord.chord.chords === 1
      && out.followsWord === "FOLLOWS: ALL" && out.allHits >= 2 && out.followsMenu === SC_FOLZ.join(",") && out.randomRounds >= 1 && out.randomRounds <= 12 && /^[0-3]{2,4}$/.test(out.cutWays) && out.cutWord === "CUT: RANDOM" && out.morph1.moves && out.morph1.n === 2 && out.pals["MORPH 1 BIT"].n === 2
      && out.morphHue.moves && out.morphHue.levels8 && out.morphWord === "MORPH: 1 BAR" && out.pixel.edges8 * 3 < out.pixel.edges1 && out.pixel.least8 >= 8 && out.pixel.word === "PIXEL  8X" && out.hitsMenu === SC_HITW.join(",") && out.morphMenu === 6 && out.swatch;
    out.pass = out.more && out.kind === "KIND: ZOETROPE" && out.wOpen === 543 && out.state === "ready" && out.frames === 2016 && out.named === "VINYL" && out.live === 4 && out.own.levels8 && out.own.n > 12 && out.moves
      && out.fps1 > 9 && out.fps1 < 15 && out.fps4 > out.fps1 * 2.5 && out.fpsQ < out.fps1 * 0.45 && out.speedWord4 === "SPEED  4X" && out.speedWord1 === "SPEED  1X" && out.frozenHolds
      && two.every((k) => out.pals[k].n === 2) && new Set(two.map((k) => out.pals[k].top)).size === 6 && full.every((k) => out.pals[k].levels8 && out.pals[k].n > 4) && Math.abs(out.pals.OWN.mean + out.pals.NEGATIVE.mean - 255) < 16
      && out.namedStays && out.noteHits >= 3 && out.autoChanges >= 3 && out.autoLoops >= 3 && out.deafChanges === 0 && out.next && out.loopWord === "LOOP: NEXT" && out.dissolves && out.evolves >= 1 && out.evolveWord === "EVOLVE  1 BAR"
      && out.sync && out.syncMoves && out.loopMenu === SC_ZFREE + ZOE_LOOPS.length && out.loopMenu3 === "AUTO,NEXT,RANDOM" && out.palMenu === SC_PALWZ.join(",") && out.cutMenu === SC_CUTW.join(",") && out.kindMenu === 10;
    T.zoeResult = out; console.log("ZOETROPE page check", JSON.stringify(out));
    return out;
  },
  // The lock signs (docs/M0-AUDIT.md 167): a list, a key and a knob locked on a step show FILLED with that step chosen,
  // HOLLOW with another step or none chosen, and say where; Alt-click takes a list's lock off. -> fdSelfTest.lockSignResult
  lockSigns: async () => {
    const W2 = (ms) => new Promise((r) => { const ch = new MessageChannel(), t0 = performance.now(); ch.port1.onmessage = () => (performance.now() - t0 >= ms ? r() : ch.port2.postMessage(0)); ch.port2.postMessage(0); });
    const T = window.fdSelfTest, out = {}, t = 1;
    T.lockSignResult = null;
    T.ins(["SCOPE"], t); await W2(1200); T.insSet(0, 7, 7); await W2(500);
    T.wellLook(0);
    const one = (word) => T.hitsOf(word)[0], tap = async (q, dx = 5, dy = 4, o) => { T.press(q.x + dx, q.y + dy, o); await W2(280); };
    if (!one("SCENE: ")) await tap(one("OPTIONS: click to open"), 3, 40);
    T.wellLook(0);
    const signs = () => { draw(performance.now()); const pal = one("PALETTE: "), fr = one("FREEZE is"), mad = one("MADNESS  "), kd = one("KIND: ");
      return [T.signAt(pal.x + pal.w - 4, pal.y), T.signAt(fr.x + fr.w - 4, fr.y), T.signAt(mad.x + 31, mad.y + 10), T.signAt(kd.x + kd.w - 4, kd.y)].join(" "); };
    const tipOf = (word) => { draw(performance.now()); const q = hits.find((h) => String(h.tip || "").startsWith(word)); return q ? String(q.tip) : ""; };
    const step = async (n) => { const q = one("Choose step " + n + " to lock"); if (q) await tap(q, 5, 3); };
    out.none = signs();
    await step(3);
    await tap(one("PALETTE: ")); await tap(T.hitsOf("").find((q) => q.tip === "RED"), 4, 4);
    await tap(one("FREEZE is"));
    send("w_set", t, 4, 12, 0.9); await W2(300);      // MADNESS turned, step 3 chosen: a lock
    out.locks = clipOf(model, t, 0).locks.length;
    const lum = () => { draw(performance.now()); const q = one("PALETTE: "), d = T.dot(q.x + q.w - 4, q.y); return d[0] + d[1] + d[2]; };
    out.onStep = signs(); out.lumOn = lum(); out.tipOn = /Locked on step 3/.test(tipOf("PALETTE: "));
    await step(5);
    out.otherStep = signs(); out.lumOther = lum(); out.tipOther = /Set it to lock it on step 5[\s\S]*Locked in this clip on step 3/.test(tipOf("PALETTE: "));
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(300);
    out.noStep = signs(); out.lumNone = lum();
    out.faint = out.lumNone < 0.7 * out.lumOn && out.lumOther < 0.7 * out.lumOn;       // full colour only for a lock on the chosen step (168)
    out.tipNone = /Locked on step 3 of this clip/.test(tipOf("PALETTE: ")) && /Locked on step 3 of this clip/.test(tipOf("FREEZE is")) && /Locked on step 3 of this clip/.test(tipOf("MADNESS  "));
    await step(3); await tap(one("PALETTE: "), 5, 4, { altKey: true }); await W2(300);       // Alt-click: the lock off the chosen step
    out.afterAlt = signs(); out.locksAfter = clipOf(model, t, 0).locks.length; out.menuShut = !menu;
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(250);
    out.pass = out.none === "none none none none" && out.locks === 3 && out.onStep === "filled filled filled none" && out.tipOn && out.otherStep === "hollow hollow hollow none" && out.tipOther
      && out.noStep === "hollow hollow hollow none" && out.faint && out.tipNone && out.afterAlt === "none filled filled none" && out.locksAfter === 2 && out.menuShut;
    T.lockSignResult = out; return out;
  },
  // SCOPE's locks and FEVER DREAM's SCENE (docs/M0-AUDIT.md 166), made as a person makes them: a step chosen, a list
  // or key pressed, the song played with the step still chosen. -> fdSelfTest.scopeLockResult when done
  scopeLocks: async () => {
    const W2 = (ms) => new Promise((r) => { const ch = new MessageChannel(), t0 = performance.now(); ch.port1.onmessage = () => (performance.now() - t0 >= ms ? r() : ch.port2.postMessage(0)); ch.port2.postMessage(0); });
    const T = window.fdSelfTest, out = {}, t = 1, dev = () => model.tracks[t].devices.find((d) => d.role === "ins" && d.at === 0);
    T.scopeLockResult = null;
    T.ins(["SCOPE"], t); await W2(1200); T.insSet(0, 7, 7); await W2(400);
    const t0 = performance.now();
    while (!feverScene() && feverState().state !== "failed" && performance.now() - t0 < 40000) { draw(performance.now()); await W2(200); }
    T.wellLook(0);
    const one = (word) => T.hitsOf(word)[0], tap = async (q, dx = 5, dy = 4) => { T.press(q.x + dx, q.y + dy); await W2(250); };
    if (!one("SCENE: ")) await tap(one("OPTIONS: click to open"), 3, 40);
    T.wellLook(0);
    const step = async (n) => { const q = one("Choose step " + n + " to lock"); if (q) await tap(q, 5, 3); };
    const list = async (name, word) => { await tap(one(name + ": ")); const it = T.hitsOf("").find((q) => q.tip === word || q.tip === word + ", in use now"); if (!it) return false; await tap(it, 4, 4); return true; };
    const colours = async (ms) => { const seen = new Set(), a = performance.now(); while (performance.now() - a < ms) { await W2(50); seen.add(T.wellLook(0).rgb.map((x) => Math.round(x / 60) * 60).join(",")); } return [...seen]; };
    const scenesIn = async (ms) => { const seen = [], a = performance.now(); while (performance.now() - a < ms) { draw(performance.now()); await W2(40); const n = feverScene(); if (seen[seen.length - 1] !== n) seen.push(n); } return seen; };
    // 1: PALETTE locked on three steps, the last still chosen while it plays (the fault: one colour for as long as it played)
    out.made = [await (async () => { await step(2); return list("PALETTE", "RED"); })(), await (async () => { await step(6); return list("PALETTE", "GREEN"); })(), await (async () => { await step(11); return list("PALETTE", "BONE"); })()];
    out.chosen = [...lockSet]; out.stored = dev().p[15]; out.locks = clipOf(model, t, 0).locks.length;
    send("w_launch", t, 0); send("w_play", 1); out.colours = await colours(4200); send("w_play", 0); await W2(300);
    // 2: the song stopped, the step chosen: the picture is that step's (BONE)
    out.preview = T.wellLook(0).rgb;
    // 3: SCENE by hand: a scene by name, then NEXT twice
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(250);
    for (const l of [...clipOf(model, t, 0).locks]) send("w_lockdel", t, 0, l[0], l[1], -1);
    await W2(300);
    out.menu = (await (async () => { await tap(one("SCENE: ")); const m = T.menuOf(); const it = T.hitsOf("").find((q) => q.tip === "THE HUNGER"); await tap(it, 4, 4); return m; })()).length;
    for (let i = 0; i < 6; i++) { draw(performance.now()); await W2(60); }
    out.named = feverScene();
    const nx = () => one("NEXT: sends the dream");
    await tap(nx()); for (let i = 0; i < 5; i++) { draw(performance.now()); await W2(60); } out.next1 = feverScene();
    await tap(nx()); for (let i = 0; i < 5; i++) { draw(performance.now()); await W2(60); } out.next2 = feverScene();
    // 4: NEXT locked on steps 1 and 9: a new scene twice a bar
    await list("SCENE", "AUTO");
    await step(1); await tap(nx()); await step(9); await tap(nx());
    out.nextLocks = clipOf(model, t, 0).locks.filter((l) => l[2] === 11 && l[3] === 1).length; out.storedScene = dev().p[11];
    send("w_play", 1); out.byNext = (await scenesIn(4200)).length; send("w_play", 0); await W2(300);
    // 5: scenes by name locked on two steps
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(250);
    for (const l of [...clipOf(model, t, 0).locks]) send("w_lockdel", t, 0, l[0], l[1], -1);
    await W2(300);
    await step(3); await list("SCENE", "THOUSAND EYES"); await step(11); await list("SCENE", "THE BLACK CATHEDRAL");
    send("w_play", 1); out.byName = [...new Set(await scenesIn(4200))].sort(); send("w_play", 0); await W2(300);
    window.dispatchEvent(new KeyboardEvent("keydown", { key: "Escape", bubbles: true })); await W2(250);
    const bone = out.preview[0] > 150 && out.preview[2] > 100;
    out.pass = out.made.every(Boolean) && out.chosen.length === 1 && out.stored === 0 && out.locks === 3 && out.colours.length >= 3 && bone && out.menu === 31 && out.named === "The Hunger"
      && out.next1 !== out.named && out.next2 !== out.next1 && out.nextLocks === 2 && out.storedScene === 0 && out.byNext >= 4 && out.byName.includes("Thousand Eyes") && out.byName.includes("The Black Cathedral");
    T.scopeLockResult = out; return out;
  },
  fever: async () => {
    // (the wait is not a timer: a page out of sight has its timers slowed to one a second or worse, and this runs there too)
    const W2 = (ms) => new Promise((r) => { const ch = new MessageChannel(), t0 = performance.now(); ch.port1.onmessage = () => (performance.now() - t0 >= ms ? r() : ch.port2.postMessage(0)); ch.port2.postMessage(0); });
    const T = window.fdSelfTest, frame1 = () => draw(performance.now()), out = { arts: {}, pals: {} }, t = 1;
    T.ins(["SCOPE"], t); await W2(1200);
    const slot = 0, dv = 4, P = (i) => ins[slot].get(i), at = () => devRects.find((d) => d.kind === "ins" && d.slot === slot);
    const look = () => {                                 // the well: how many dots are lit, a print of them, and their mean colour
      frame1(); const r = at(); if (!r) return { n: 0, h: 0, rgb: [0, 0, 0] };
      const k = cv.width / FW, px = pix(Math.round((r.x + 5) * k), Math.round((r.y + DH + 5) * k), Math.round(298 * k), Math.round(120 * k)).data;
      let n = 0, h = 0, R = 0, G = 0, B = 0;
      for (let i = 0; i < px.length; i += 4 * 3) { const on = px[i] + px[i + 1] + px[i + 2] > 150; if (on) { n++; h = (h * 31 + i) >>> 0; R += px[i]; G += px[i + 1]; B += px[i + 2]; } }
      return { n, h, rgb: n ? [Math.round(R / n), Math.round(G / n), Math.round(B / n)] : [0, 0, 0] };
    };
    const tele = () => (S.fxv && S.fxv[slot] ? [...S.fxv[slot].slice(0, 20)] : []);
    scrollX = Math.max(0, at().x + scrollX - 40); frame1();
    out.hasParams = !!P(15) && P(7).max === 9;
    setInt(dv, P(7), 7); await W2(400); frame1();
    const t0 = performance.now();
    while (!feverReady() && feverState().state !== "failed" && performance.now() - t0 < 40000) { frame1(); await W2(250); }
    out.state = feverState().state; out.why = feverState().why; out.loadMs = Math.round(performance.now() - t0);
    for (let i = 0; i < 8; i++) { frame1(); await W2(60); }
    const a = look(); for (let i = 0; i < 20; i++) { frame1(); await W2(50); } const b = look();
    out.drawn = a.n; out.moves = a.h !== b.h; out.tele = tele().map((x) => +x.toFixed(2));
    // the sound reaches it: the level it is told, quiet and loud
    send("w_pad", t, 60, 0); await W2(700); frame1(); const q = tele();
    send("w_pad", t, 60, 110); await W2(500); frame1(); const l = tele(); out.heardQuiet = +(q[8] || 0).toFixed(2); out.heardLoud = +(l[8] || 0).toFixed(2);
    out.noteCount = [q[12], l[12]]; out.notePitch = l[13]; out.noteHeld = l[15];
    send("w_pad", t, 60, 0); await W2(300); frame1(); out.noteLetGo = tele()[15];
    // FOLLOWS NOTE: the notes come as its MIDI
    setInt(dv, P(10), 3); await W2(300);
    for (let i = 0; i < 3; i++) { send("w_pad", t, 64 + i, 120); await W2(200); frame1(); send("w_pad", t, 64 + i, 0); await W2(150); frame1(); }
    out.afterNotes = look().n > 20;
    setInt(dv, P(10), 0); await W2(200);
    for (let k = 0; k < 4; k++) {                        // each way of drawing
      setInt(dv, P(14), k); await W2(300); for (let i = 0; i < 14; i++) { frame1(); await W2(60); }
      const x1 = look(); for (let i = 0; i < 10; i++) { frame1(); await W2(60); } const x2 = look();
      out.arts[SC_ARTW[k]] = { drawn: x1.n, moves: x1.h !== x2.h, state: feverState().state };
    }
    setInt(dv, P(14), 0); await W2(300);
    for (let k = 0; k < 6; k++) { setInt(dv, P(15), k); await W2(200); for (let i = 0; i < 6; i++) { frame1(); await W2(50); } out.pals[SC_PALW[k]] = look().rgb.join(","); }
    setInt(dv, P(15), 0); await W2(200);
    setInt(dv, P(6), 1); await W2(300); for (let i = 0; i < 4; i++) { frame1(); await W2(60); } const f1 = look(); for (let i = 0; i < 8; i++) { frame1(); await W2(60); } const f2 = look();
    out.frozenHolds = f1.h === f2.h && f1.n > 20; setInt(dv, P(6), 0); await W2(200);
    const w0 = at().w, tab = hits.filter((q2) => q2.tip && q2.tip.startsWith("OPTIONS: click to open")).pop();
    tab && tab.click && tab.click(); await W2(900); frame1(); out.wFolded = w0; out.wOpen = at().w;
    out.cells = ["MADNESS", "EVOLVE", "ART", "PALETTE"].map((nm) => hits.some((q2) => q2.tip && q2.tip.toUpperCase().startsWith(nm)));
    out.pass = out.hasParams && out.state === "ready" && out.drawn > 200 && out.moves && out.heardLoud > out.heardQuiet + 0.02 && out.noteCount[1] > out.noteCount[0] && out.noteLetGo === 0
      && Object.values(out.arts).every((x) => x.drawn > 200 && x.state === "ready") && new Set(Object.values(out.pals)).size >= 5 && out.frozenHolds && w0 === 315 && out.wOpen === 479 && out.cells.every(Boolean);
    window.fdSelfTest.feverResult = out; console.log("FEVER DREAM page check", JSON.stringify(out));
    return out;
  },
  // the picture of the chosen track's effect in a slot, as last drawn: how many dots are lit, a print of them, their mean colour
  wellLook: (slot = 0) => {
    const at = () => devRects.find((d) => d.kind === "ins" && d.slot === slot);
    draw(performance.now()); let r = at(); if (!r) return { n: 0, h: 0, rgb: [0, 0, 0] };
    if (r.x < OX + 4 || r.x + 310 > FW) { scrollX = Math.max(0, r.x + scrollX - 40 - OX); draw(performance.now()); draw(performance.now()); r = at(); if (!r) return { n: 0, h: 0, rgb: [0, 0, 0] }; }     // (not all in sight: brought in)
    const k = cv.width / FW, px = pix(Math.round((r.x + 5) * k), Math.round((r.y + DH + 5) * k), Math.round(298 * k), Math.round(120 * k)).data;
    let n = 0, h = 0, R = 0, G = 0, B = 0;
    for (let i = 0; i < px.length; i += 4 * 3) { const on = px[i] + px[i + 1] + px[i + 2] > 150; if (on) { n++; h = (h * 31 + i) >>> 0; R += px[i]; G += px[i + 1]; B += px[i + 2]; } }
    return { n, h, rgb: n ? [Math.round(R / n), Math.round(G / n), Math.round(B / n)] : [0, 0, 0], x: r.x };
  },
  // one whole-number value of the chosen track's effect in a slot, set as the page sets it (for a check from the console)
  insSet: (slot, id, v) => { const p = ins[slot] && ins[slot].get(id); if (p) setInt(slot < 2 ? 4 + slot : 8 + slot, p, v); return !!p; },
  // effects into a track's chain by their names, in order (the basics: 10.7)
  ins: (names, t = 1) => { select(t, 0); names.forEach((nm) => { const k = effectKinds().find(([n]) => n === nm); if (k) send("w_insadd", t, -1, k[1]); }); },
  // the labels a large view had to cut, last drawn (the lead: no label may be cut). [] when none was
  bigLabels: () => bigCut.slice(),
  // every large view opened in turn: no label in any may be cut (the lead, after section 11). Run on a fresh page
  labels: async () => {
    const T = window.fdSelfTest, W2 = (ms) => new Promise((r) => setTimeout(r, ms)), out = {}, look = async (k) => { await W2(400); draw(performance.now()); await W2(100); draw(performance.now()); out[k] = bigCut.slice(); };
    T.open(1, 0, false); await W2(800);
    for (const nm of ["GRIII", "CHORALROOT", "RAKE", "ARP", "MONITOR"]) { T.mfx(nm, true); await W2(800); await look(nm); }
    for (const [e, k] of [[7, "JUNE"], [8, "QUARTET"], [9, "WAVES"], [10, "STRUM"], [11, "EVIL GENIUS"], [6, "ZONES"]]) { T.open(2, e, true); await W2(1100); await look(k); }
    bigKey = ""; T.open(3, 0, false); await W2(800); T.ins(["SCOPE", "SPECTRUM"]); await W2(1000);
    for (const [k, nm] of [["ins0", "SCOPE"], ["ins1", "SPECTRUM"]]) { bigKey = k; await look(nm); }
    iblobSet(0, 0, 1); bigKey = "ins0"; await look("SCOPE OPTIONS, WAVE");      // SCOPE's column open (10.11): as WAVE, then as a kind for looks
    setInt(4, ins[0].get(7), 2); await look("SCOPE OPTIONS, FRACTAL");
    bigKey = "";
    const cut = Object.entries(out).filter(([, v]) => v.length);
    window.fdSelfTest.labelsResult = { out, pass: !cut.length }; console.log("large views' labels", JSON.stringify(out));
    return window.fdSelfTest.labelsResult;
  },
  flip: (t = 1, on = true) => { if (on) qtFlip.add(t); else qtFlip.delete(t); draw(performance.now()); },
  draw: () => draw(performance.now()),
  // what can be pressed, as last drawn, whose help says a word: where (for a press made as a person makes it), and the lock steps chosen
  hitsOf: (word) => { draw(performance.now()); return hits.filter((q) => String(q.tip || "").includes(word)).map((q) => ({ x: q.x, y: q.y, w: q.w, h: q.h, tip: String(q.tip).slice(0, 60) })); },
  menuOf: () => (menu && menu.items ? menu.items.map((q) => q.label) : null), lockSteps: () => [...lockSet], feverScene: () => feverScene(),
  // the colour of one dot of the page as last drawn, and a lock sign read at its place: "filled", "hollow" or "none" (167)
  dot: (x, y) => { const k = cv.width / FW, d = pix(Math.floor((x + 0.5) * k), Math.floor((y + 0.5) * k), 1, 1).data; return [d[0], d[1], d[2]]; },
  lockFaint: (v) => { if (v > 0) LOCK_FAINT = v; return LOCK_FAINT; },
  signAt: (x, y) => { const T = window.fdSelfTest, e = T.dot(x, y), m = T.dot(x + 1, y + 1), o = T.dot(x - 1, y), same = (a, b) => Math.abs(a[0] - b[0]) + Math.abs(a[1] - b[1]) + Math.abs(a[2] - b[2]) < 24;
    return same(e, o) ? "none" : same(e, m) ? "filled" : "hollow"; },
  press: (x, y, o = {}) => { const r = cv.getBoundingClientRect(), e = { bubbles: true, clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, pointerId: 1, pointerType: "mouse", button: 0, buttons: 1, ...o };
    cv.dispatchEvent(new PointerEvent("pointermove", e)); cv.dispatchEvent(new PointerEvent("pointerdown", e)); cv.dispatchEvent(new PointerEvent("pointerup", { ...e, buttons: 0 })); },
  ui: () => ui, mapSrc: (layer, i) => mapSrc(layer, i), modAdd: (kind) => send("w_mod", sel.t, 1, -1, kind),                          // a large view open by its key ("src", "mfx0".."mfx3"), "" none
  mfx: async (name, big = false, t = 1) => {             // a MIDI effect onto track t (the first slot), its large view open or not
    select(t, 0); const k = mfxKinds().find((q) => q.name === name); if (!k) return "no " + name;
    mfxAdd(t, k.kind, k.name); await new Promise((r) => setTimeout(r, 700)); bigKey = big ? "mfx0" : ""; return "ok";
  },
  open: (t = 1, eng = 8, big = true) => { select(t, 0); send("w_engine", t, eng, 0); setTimeout(() => { bigKey = big ? "src" : ""; }, 600); }, quartet: async () => {
  const fire = (type, x, y) => { const r = cv.getBoundingClientRect(); cv.dispatchEvent(new PointerEvent(type, { clientX: r.left + (x + 0.5) * r.width / FW, clientY: r.top + (y + 0.5) * r.height / H, button: 0, buttons: type === "pointerup" ? 0 : 1, pointerId: 1, pointerType: "mouse", bubbles: true, isPrimary: true })); };
  const frame1 = () => draw(performance.now()), pause = () => new Promise((r) => setTimeout(r, 0));
  const dragTo = (a, b) => { fire("pointermove", a[0], a[1]); frame1(); fire("pointerdown", a[0], a[1]); frame1(); for (let s = 1; s <= 6; s++) { fire("pointermove", a[0] + (b[0] - a[0]) * s / 6, a[1] + (b[1] - a[1]) * s / 6); frame1(); } fire("pointerup", b[0], b[1]); frame1(); };
  select(1, 0); send("w_engine", 1, 8, 0);       // (8: QUARTET, core.h EN_QUARTET)
  await new Promise((r) => setTimeout(r, 800));
  const out = {};
  for (const view of ["back", "big"]) {
    if (view === "back") { bigKey = ""; qtFlip.add(1); } else { qtFlip.delete(1); bigKey = "src"; }
    const o = { pairs: 0, made: 0, wrong: [], ends: 0 }, done = new Set(), every = new Set();
    for (let si = 0; si <= (view === "big" ? 14 : 0); si++) {       // the panel scrolled along and down in steps, so each point is reached where it can be seen
    panelX.quartet = (si >> 1) * 240, panelY.quartet = si & 1 ? 400 : 0;
    frame1(); frame1();
    const seen = qtSeen[view], pts = seen ? seen.pts.filter((p) => p.vis) : [];
    seen && seen.pts.forEach((p) => every.add(p.key));
    for (const a of pts.filter((p) => p.out)) {
      for (const b of pts.filter((p) => !p.out)) {
        if (done.has(a.key + ">" + b.key)) continue;
        done.add(a.key + ">" + b.key);
        const before = qtCables().length, A = qtSeen[view].pts.find((p) => p.key === a.key), B = qtSeen[view].pts.find((p) => p.key === b.key);
        dragTo([A.x + seen.ox, A.y], [B.x + seen.ox, B.y]);
        o.pairs++;
        if (qtSelfFeed(a.id, b.id)) { if (qtCables().length === before) o.refused = (o.refused || 0) + 1; else o.wrong.push(a.key + ">" + b.key + " made: a MULT fed itself"); for (const q of qtCables()) { const P2 = qtSeen[view].pts.find((p) => p.key === "i" + q.dst); if (P2) dragTo([P2.x + seen.ox, P2.y], [2, 2]); } continue; }
        const cs = qtCables(), got = cs.find((q) => "o" + q.src === a.key && "i" + q.dst === b.key);
        if (cs.length === before + 1 && got && qtLastLit === b.key) {
          o.made++;
          frame1();
          const r = qtRopes.get(view + ":" + got.k);
          if (r && Math.hypot(r.p[0][0] - A.x, r.p[0][1] - A.y) < 0.5 && Math.hypot(r.p[r.n - 1][0] - B.x, r.p[r.n - 1][1] - B.y) < 0.5) o.ends++;
        } else o.wrong.push(a.key + ">" + b.key + " lit " + qtLastLit + ", made " + cs.map((q) => "o" + q.src + ">i" + q.dst).join(","));
        for (const q of qtCables()) { const P2 = qtSeen[view].pts.find((p) => p.key === "i" + q.dst); if (P2) dragTo([P2.x + seen.ox, P2.y], [2, 2]); }
      }
      await pause();
    }
    }
    panelX.quartet = 0, panelY.quartet = 0;
    o.points = every.size;
    out[view] = { points: o.points, pairs: o.pairs, made: o.made, refused: o.refused || 0, ropeEndsOnPoints: o.ends, wrong: o.wrong.slice(0, 20), nwrong: o.wrong.length };
  }
  bigKey = "";
  window.fdSelfTest.result = out;
  console.log("QUARTET patching check", JSON.stringify(out));
  return out;
} };
// The picture's dots for a test: read from a copy of it, made once a frame. Read back from the picture itself, some four thousand times, Chrome draws
// the page without its graphics processor from then on, four frames a second, and the later tests fail for it (572). The page itself never reads it
let pixCv = null, pixG = null, pixAt = -1;
function pix(x, y, w, h) {
  if (!pixCv || pixCv.width !== cv.width || pixCv.height !== cv.height) { pixCv = document.createElement("canvas"); pixCv.width = cv.width; pixCv.height = cv.height; pixG = pixCv.getContext("2d", { willReadFrequently: true }); pixAt = -1; }
  if (pixAt !== drawnN) { pixAt = drawnN; pixG.clearRect(0, 0, pixCv.width, pixCv.height); pixG.drawImage(cv, 0, 0); }
  return pixG.getImageData(x, y, w, h);
}
// Each self-test of the ordered run (the 52, edit304 to x1, and strips) puts back what it changed (refactor phase 3, step 2),
// also when it fails or throws: before it, the project's text as the engine has it, and what the page has chosen,
// shows, holds and keeps; after it, the project loaded back by the page's own restore (which empties the undo journal,
// as it is on a page just opened), then the rest set back as it was. Its result says whether that succeeded:
// restored.ok, and what was not put back. A test that throws answers { ok: false, threw } with its restored
const stKeepNames = ["edit304", "kit305", "rec474", "lock306", "drop309", "smod313", "t456", "u23", "z4", "z5", "p12", "z6", "z3", "p13", "p14",
  "own367", "len4", "loop4", "edge368", "smp382", "clean417", "smp426", "smp429", "smp446", "rec3", "cut2", "land427", "land431", "keys435", "sel430",
  "two447", "land445", "answer1", "link504", "drag1", "drag418", "del419", "paste420", "cut422", "keys423", "loop424", "kit425", "p345", "p678", "z2",
  "x2", "x3", "kitname", "inst356", "v456", "w34", "x1", "tab510", "keys511", "loop514", "loop512", "zoom513", "loop523", "items524", "move525", "strips526", "back527", "lanes528", "rec529", "pen530", "loop541", "menu542", "zoom556", "pan557", "colour558", "colour559", "tall560", "sound561", "sess564", "drop565", "top567", "audio574", "render579", "many586", "four588", "rows592", "record593", "other600", "shut605", "audio604", "file606", "safe607", "names608", "keys608", "lost617", "zip634", "fault635", "pinch700", "home701", "edge714", "stop715", "lists730", "render732", "time733", "paste734", "new740", "bend741", "rec742", "whole743", "brack757", "big758", "names762", "strips", "phone792", "sound789", "bend797", "fingers790", "midiLet", "verb780", "phone799", "rad808", "rad808kept", "rad808hands", "shape809", "names813"];
const stPort = (ask, take, ms = 4000) => new Promise((done) => {      // a message to the engine's thread, and the first answer that take() accepts
  const on = (e) => { const v = take(e.data); if (v !== undefined) { node.port.removeEventListener("message", on); clearTimeout(late); done(v); } };
  const late = setTimeout(() => { node.port.removeEventListener("message", on); done(undefined); }, ms);
  node.port.addEventListener("message", on); node.port.postMessage(ask);
});
// (the project's text as the page's own keeping asks for it: with ?fresh, the one page a self-test runs in, the page keeps
// nothing of it, and its own copy of the project is not touched, as a snapshot asked for would replace it)
const stProject = () => KEEP ? Promise.resolve(undefined) : stPort({ save: "auto" }, (d) => (d.project && d.why === "auto" ? new Uint8Array(d.project) : undefined));
const stSame = (a, b) => !!a && !!b && a.length === b.length && a.every((v, i) => v === b[i]);
function stLook() {                                     // what the page has chosen, shows, holds and keeps, outside the project
  return { t: sel.t, c: sel.c, seldev, showMaster, strip, arrange, mixView, lastHalf, lastFlat, bigKey, focusKind, lastPick, ui: JSON.parse(JSON.stringify(ui)),
    bc: bcat, bsel, bscroll, kplace, scrollX, clipboard, arrClip: proj.arrClip.slice(), presets: library.presets.slice(), kits: library.kits.slice(),
    samples: new Map(userSamples), play: !!S && S.state[0] > 0, rec: !!S && (S.state[8] & 2) > 0 };
}
function stLookBack(w) {                                // menus shut, keys and gestures let go, kits no longer heard; then all of w set back
  menu = null; askBox = null; bakeWin = null; nameSpot = null; proj.arrY = 0; if (edit) renameEnd(false);
  carry = null; drag = null; loopDrag = null; proj.selArr = null; proj.selPt = null; proj.selPts = null; arrBox = null; arrPen = null; proj.ownTo = null; stepsHeld = false; lockStep = -1; lockSet.clear();
  for (const [k, h] of held) { held.delete(k); send("w_pad", h[0], h[1], 0); }
  altHeld = cmdHeld = shiftHeld = false; mods = { shift: false, cmd: false }; gest.begin();
  if (kitHear || proj.kitTry) kitTryEnd(true);
  library.presets = w.presets.slice(); library.kits = w.kits.slice();
  for (const k of [...userSamples.keys()]) if (!w.samples.has(k)) userSamples.delete(k);
  for (const [k, v] of w.samples) userSamples.set(k, v);
  if (S && (S.state[8] & 2) > 0 !== w.rec) send("w_rec", w.rec ? 1 : 0);
  if (S && S.state[0] > 0 !== w.play) send("w_play", w.play ? 1 : 0);
  if (arrange !== w.arrange) setArrange(w.arrange);
  for (const k of Object.keys(ui)) if (!(k in w.ui)) delete ui[k];
  Object.assign(ui, JSON.parse(JSON.stringify(w.ui)));
  mixView = w.mixView; lastHalf = w.lastHalf; lastFlat = w.lastFlat; bigKey = w.bigKey; bcat = w.bc; bsel = w.bsel; bscroll = w.bscroll;
  kplace = w.kplace; scrollX = w.scrollX; clipboard = w.clipboard; proj.arrClip.splice(0, proj.arrClip.length, ...w.arrClip);
  select(w.t, w.c); showMaster = false; strip = -1; if (w.showMaster && w.strip >= 0) selectStrip(w.strip);
  seldev = w.seldev; focusKind = w.focusKind; lastPick = w.lastPick;
  draw(performance.now());
}
const stLookDiff = (a, b) => Object.keys(a).filter((k) => k !== "play" && k !== "rec" && k !== "samples" ? JSON.stringify(a[k]) !== JSON.stringify(b[k])
  : k === "samples" ? a[k].size !== b[k].size || [...a[k]].some(([q, v]) => b[k].get(q) !== v) : a[k] !== b[k]);
if (window.fdSelfTest)
  for (const k of stKeepNames) {
    const run = window.fdSelfTest[k];
    window.fdSelfTest[k] = async (...a) => {
      const look = stLook(), text = await stProject();
      if (PAGE_LOG.length > 500) PAGE_LOG.splice(0, PAGE_LOG.length - 500);      // (room for what the test says: at its 2,000 lines the log grows no more, and a test that reads on from its end reads nothing)
      let r;
      try { r = await run(...a); } catch (e) { r = { ok: false, threw: String(e && e.stack || e).slice(0, 600) }; }
      finally {
        const restored = { ok: false, project: false, look: [] };
        try {
          if (text) {
            const fl = flash;
            restored.loaded = !!(await stPort({ load: text.slice(), name: "", why: "restore" }, (d) => (d.loaded !== undefined && d.why === "restore" ? d.loaded : undefined), 8000));
            flash = fl;                                 // (the restore's own words are not the test's)
            await new Promise((z) => setTimeout(z, 300));
          }
          stLookBack(look); selMode = false; proj.arrMany = []; proj.itemBox = null; proj.manyGhost = null; proj.noteMany = null; proj.noteBox = null; proj.noteCopy = null; proj.arrCopy = null;
          for (let i = 0; i < 20 && S && (S.state[0] > 0 !== look.play || (S.state[8] & 2) > 0 !== look.rec); i++) await new Promise((z) => setTimeout(z, 100));
          restored.project = stSame(await stProject(), text);
          restored.look = stLookDiff(look, stLook());
          restored.ok = restored.project && restored.look.length === 0;
        } catch (e) { restored.threw = String(e && e.stack || e).slice(0, 300); }
        if (r && typeof r === "object") { r.restored = restored; if (r.ok === true && !restored.ok) { r.ok = false; r.not = (r.not ? r.not + "," : "") + "restored"; } } else r = { ok: false, value: r, restored };
      }
      return r;
    };
  }
// The self-tests change the project and the library of this browser as they go: in a page opened with ?fresh nothing of
// them is kept; without it each refuses, in words, before it touches anything (BETA-18-REVIEW C14, 300)
const selfTestRefusal = "THE SELF-TEST CHANGES THE PROJECT AND YOUR LIBRARY: OPEN THE PAGE WITH ?fresh TO RUN IT. NOTHING WAS CHANGED.";
const selfTestHost = () => "THE SELF-TEST CHANGES THE PROJECT: THIS PAGE PLAYS " + engineName() + "'S PROJECT, WHICH ?fresh DOES NOT KEEP APART. RUN IT IN A PAGE WITH ITS OWN ENGINE. NOTHING WAS CHANGED.";
if (window.fdSelfTest)                                  // (asked when it is called: the page knows its engine only once it has reached it; BETA-18-REVIEW-2 T9, 323)
  for (const k of Object.keys(window.fdSelfTest)) if (typeof window.fdSelfTest[k] === "function") {
    const run = window.fdSelfTest[k];
    window.fdSelfTest[k] = (...a) => { const why = !FRESH ? selfTestRefusal : engine ? selfTestHost() : ""; if (why) { say(why); return Promise.resolve({ pass: false, refused: why }); } return run(...a); };
  }
