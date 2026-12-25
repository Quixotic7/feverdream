// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let helpDev = "";
function deviceLeft() { helpDev = ""; paintBox = null; }      // a device whose picture broke off: what is drawn next is not its own
let devHeadAt = null;      // where the chosen device's header was drawn last: a name asked for from a menu at the top is typed there
// ---------------------------------------------------------------- the device bar: the chosen track's chain
const DH = 12, DEVH = 156;                              // a device's header; the height every device is made for
function hbtn(x, y, w, label, o) {                  // a button on a device's header
  const over = hit(x, y, w, 9, o);                      // (nine high from the header's second line: clear of the edge a chosen device is given)
  rect(x, y, w, 9, PAPER); box(x, y, w, 9, over ? tcol(sel.t) : GREY);
  text(x + ((w - tw(label)) >> 1), y + 1, label, over ? tcol(sel.t) : INK);
}
// A device is one thing in the track's chain, with its own box. Its header: fold it away (left corner), its name,
// then on the right what is its own (presets, load), a swap button that lists what could stand in its place, and its
// power. Clicking the header chooses the device; an effect's header can be dragged to another place in the chain.
let seldev = "", menu = null;
function chooseDevice(key) { seldev = key; }            // a device, a layer of the rack or the rack whole; what is chosen beside it is let go by who asks
function deviceLetGo() { seldev = ""; }
function powerIcon(x, y, c) { box(x, y + 2, 6, 6, c); rect(x + 2, y + 2, 2, 1, PAPER); rect(x + 2, y, 2, 5, c); }
function swapIcon(x, y, c) { rect(x, y + 1, 7, 1, c); rect(x + 5, y, 1, 3, c); rect(x + 1, y + 5, 7, 1, c); rect(x + 2, y + 4, 1, 3, c); }
// the effects there are, each with its number. The numbers have gaps where an outside device that is not an effect
// has one, and a list made straight from INSERTS had an empty place in it there: a list with one could not be measured,
// and was not drawn
const byName = (a, b) => String(a).localeCompare(String(b), "en", { numeric: true });      // devices and effects are listed by name (the owner's)
const byLabel = (a, b) => byName(a.label, b.label);
const effectKinds = () => INSERTS.map((nm, k) => [nm, k]).filter(([nm, k]) => k && nm).sort((a, b) => byName(a[0], b[0]));
function listLetGo() { const had = !!menu; menu = null; return had; }      // the open list shut, nothing picked
function openMenu(x, y, title, items) { menu = { x, y, title, items, finger: lastPtr !== "mouse" }; }     // (opened by a finger: its rows are spaced for one)
function drawMenu(again) {                              // a list to choose from, over everything; a click elsewhere shuts it. again: painted once more, over the Info box, which is drawn after it
  if (again && !menu) return;
  const hitm = again ? (x, y, w, h) => mouse.x >= x && mouse.x < x + w && mouse.y >= y && mouse.y < y + h : hit;
  if (!menu && bakeWin) return drawBakeWin();
  if (!menu && askBox) return drawAskBox();
  if (!menu) return;
  if (!again) menu.over = null;                         // the row under the pointer: what it would do is drawn in the arranger (its `show`, 731)
  // A divider ({ sep: true }) is a thin line between groups, 5 dots high, and is not a choice
  // Opened by a finger, a row is up to twice as tall, as much as the screen's height allows
  const SEPH = 5, rows = menu.items, c = tcol(sel.t), w = Math.max(tw(menu.title) + 8, ...rows.filter((i) => !i.sep && !i.seg && !i.sw).map((i) => tw(i.label) + 20), ...rows.filter((i) => i.seg).map((i) => i.seg.reduce((a, l) => a + tw(l) + 16, 6)), ...rows.filter((i) => i.sw).map(() => 4 * 20 + 4)), nr = rows.filter((i) => !i.sep).length, ns = rows.length - nr;
  const RH = menu.finger ? Math.max(11, Math.min(22, Math.floor((H - STAT - SY - 18 - ns * SEPH) / Math.max(1, nr)))) : 11, TY = (RH - 7) >> 1, SWH = menu.finger ? 22 : 15, h = 14 + rows.reduce((a, i) => a + (i.sep ? SEPH : i.sw ? SWH : RH), 0);
  const x = Math.max(2, Math.min(FW - w - 2, menu.x)), y = Math.max(SY, Math.min(H - STAT - h - 1, menu.y));
  hitm(0, 0, FW, H, { tip: "Click away to shut the list", click: () => { menu = null; } });
  panel(x - 2, y - 2, w + 4, h + 4, c); fillr(x, y, w, 11, c); text(x + 4, y + 2, menu.title, PAPER);
  let ry = y + 12;
  rows.forEach((it) => {
    if (it.sep) { rect(x + 6, ry + 2, w - 12, 1, LINE); ry += SEPH; return; }
    if (it.sw) {                                        // swatches, four a row, each with its name on hover, the one in use marked (a track's colours: 559)
      const ww = Math.floor((w - 4) / 4);
      it.sw.forEach((q, i) => {
        const px = x + 2 + i * ww, ov = hitm(px, ry, ww, SWH, { tip: q.name, click: () => { menu = null; q.pick(); } });
        fillr(px + 2, ry + 2, ww - 4, SWH - 4, q.c); if (ov) box(px + 1, ry + 1, ww - 2, SWH - 2, INK);
        if (q.on) rect(px + ((ww - 5) >> 1), ry + ((SWH - 5) >> 1), 5, 5, PAPER);
      });
      ry += SWH; return;
    }
    if (it.seg) {                                       // one bar of parts (a mode group, round at its outer ends only): a click on a part chooses it, and the list stays
      const iy = ry + 1, n = it.seg.length, need = it.seg.map((l) => tw(l) + 16), sum = need.reduce((a, b) => a + b, 0);
      let px = x + 3;
      it.seg.forEach((l, i) => {
        const ww = i === n - 1 ? x + w - 3 - px : Math.floor(need[i] * (w - 6) / sum), on = it.cur === i;      // (each part as wide as its words want, the room shared out)
        const ov = hitm(px, iy, ww, RH - 1, { tip: (it.tips && it.tips[i]) || l, click: () => it.pick(i) });
        rect(px, iy, ww, RH - 1, on ? c : ov ? GREY : OFF); if (i) rect(px, iy, 1, RH - 1, PANEL);
        text(px + ((ww - tw(l)) >> 1), iy + TY, l, on ? PAPER : INK);
        px += ww;
      });
      for (const [cx, cy] of [[x + 3, iy], [x + 3, iy + RH - 2], [x + w - 4, iy], [x + w - 4, iy + RH - 2]]) rect(cx, cy, 1, 1, PANEL);
      ry += RH + 2; return;
    }
    const iy = ry; ry += RH;
    const over = hitm(x + 1, iy, w - 2, RH, { tip: it.tip || it.label + (it.on ? ", in use now" : ""), click: () => { if (it.off) return say(it.tip.toUpperCase() + "."); menu = null; it.pick(); } });
    if (over) menu.over = it;
    if (over && !it.off) fillr(x + 1, iy, w - 2, RH, OFF);
    if (RH > 11 && ry < y + h - 2) rect(x + 6, ry - 1, w - 12, 1, fade(LINE, 0.6));     // spaced for a finger: a faint line between rows
    if (it.on) rect(x + 5, iy + TY + 1, 5, 5, c);
    text(x + 14, iy + TY, it.label, it.off ? fade(DIM, 0.45) : over || it.on ? INK : DIM);      // (off: it cannot be done now, and a click says why)
  });
}
// a device's fold is its track's: the chosen track's devices fold apart from another's at the same place (the master's, its own)
function fkey(key) { return (showMaster ? "S" + strip + ":" : sel.t + ":") + key; }
// What a device paints is measured while its body is drawn (the canvas's own calls are watched): a device whose picture
// or controls reach past its frame is made that much wider, so nothing of it is drawn over its edge (devWiden, by name)
const devWiden = new Map();
let paintBox = null;
{
  const fr = g.fillRect.bind(g), di = g.drawImage.bind(g);
  const note = (x, y, w, h) => { const b = paintBox; if (!b) return; const t = g.getTransform(), X0 = (t.a * x + t.e) / SS, Y0 = (t.d * y + t.f) / SS, X1 = X0 + (t.a * w) / SS, Y1 = Y0 + (t.d * h) / SS;
    if (X0 < b.l) b.l = X0; if (X1 > b.r) b.r = X1; if (Y0 < b.t) b.t = Y0; if (Y1 > b.b) b.b = Y1; };
  g.fillRect = (x, y, w, h) => { note(x, y, w, h); fr(x, y, w, h); };
  g.drawImage = (...a) => { if (paintBox) { if (a.length >= 5) note(a[a.length - 4], a[a.length - 3], a[a.length - 2], a[a.length - 1]); else note(a[1], a[2], a[0].width, a[0].height); } di(...a); };
}
function device(x, y, w, h, key, title, body, o = {}) {     // returns its width
  const wk = title.split("  ")[0];
  w += devWiden.get(wk) || 0;
  const c = tcol(sel.t), acc = o.acc || ACC.dev, closed = shut[fkey(key)], on = !o.power || o.power.on, me = (seldev === key || seldev === "track") && (!showMaster || key.startsWith("s")), edge = me ? acc : fade(acc, 0.5);
  if (me) devHeadAt = { x: x + OX + 10, y: y + 1 };
  if (closed) {
    panel(x, y, 16, h, me ? acc : GREY);
    button(x + 2, y + 2, 12, 10, "+", false, { tip: "Open " + title, click: () => { shut[fkey(key)] = false; } }, acc);
    [...title].forEach((ch, i) => text(x + 5, y + 18 + i * 9, ch, on ? INK : DIM));
    return 16;
  }
  if (o.glue) gluedPanel(x, y, w, h, me ? acc : GREY, o.glue); else panel(x, y, w, h, me ? acc : GREY);      // every device is a panel; the chosen one's edge is its colour, twice
  if (me) { if (o.glue) box(x + 1, y + 1, w - 2, h - 2, acc); else rim(x + 1, y + 1, w - 2, h - 2, acc); }
  if (o.preview) box(x + 1, y + 1, w - 2, h - 2, Math.floor(now / 400) % 2 ? ACC.top : fade(ACC.top, 0.45));     // a kit being heard, not yet kept: its edge pulses (docs/M0-AUDIT.md 134)
  // Dragged by its title bar: along the chain it moves (an effect, a MIDI effect); let go over the browser it is saved
  // there as a preset of yours, a name asked (docs/DEVICES-PLAN.md 9.3): an instrument, a pad's or a sampler's sound,
  // the kit, an effect, a MIDI effect
  const savePlace = o.slot != null ? o.slot : o.mslot != null ? 64 + o.mslot : key === "sound" && tr(sel.t).type !== 3 && tr(sel.t).type !== 4 ? -1 : key === "rack" ? "kit" : null;
  const toBrowser = () => { if (savePlace === "kit") saveKitAsk(); else savePresetAsk(savePlace); };
  const grab = o.sslot != null ? { drag: () => { seldev = key; carryUp({ label: title, smove: o.sslot }); }, end: () => { carryLetGo(); }, drop: () => stripMove(o.sslot) }
    : o.slot != null ? { drag: () => { seldev = key; carryUp({ label: title, move: o.slot }); }, end: () => { carryLetGo(); }, drop: () => mouse.x < BWID ? toBrowser() : moveDevice(o.slot) }
    : o.mslot != null ? { drag: () => { seldev = key; carryUp({ label: title, mmove: o.mslot }); }, end: () => { carryLetGo(); }, drop: () => mouse.x < BWID ? toBrowser() : mfxMove(o.mslot) }      // a MIDI effect: along the MIDI effects
    : savePlace !== null ? { drag: () => { seldev = key; carryUp({ label: title, save: true }); }, end: () => { carryLetGo(); }, drop: () => mouse.x < BWID ? toBrowser() : say("LET " + title.split("  ")[0] + " GO OVER THE BROWSER TO SAVE IT AS A PRESET OF YOURS.") } : {};
  const saves = key === "rack" || o.slot != null || o.mslot != null || o.sslot != null || (key === "sound" && tr(sel.t).type !== 3);      // (a strip's effect: its list, review 13)       // it can be saved as yours: a right-click says how
  // One help a device: its title bar and its panel's empty ground show the same words (web/js/help.js), and the
  // title bar adds what a press, a drag and a right-click on the bar itself do
  const name = title.replace("  ", " > "), dhelp = o.help ? (String(o.help).includes("\n") ? o.help : "- " + o.help) + "\n" : "";
  const barTip = (o.preview ? o.preview + ". " : "") + name + (on ? "" : ", switched off") + "\n" + dhelp + "# THE TITLE BAR\n- Click to choose" + (saves ? "; right-click: menu" : "")
    + (o.slot != null || o.mslot != null ? "\n- Drag to move it or save it" : savePlace !== null ? "\n- Drag to the browser to save it" : "");
  hit(x + 14, y, w - 14, DH, { tip: barTip,
    click: () => { seldev = key; itemLetGo(); stepsLetGo(); }, ...(saves ? { menu: () => deviceMenu(key, title) } : {}), ...grab });
  const of = hit(x + 2, y + 1, 11, 10, { tip: "Fold " + title + " away", click: () => { shut[fkey(key)] = true; } });
  fillr(x + 3, y + 2, 10, 9, of ? GREY : OFF); rect(x + 5, y + 6, 6, 1, INK);
  icon(x + 17, y + 3, o.mslot != null ? "note" : key === "seq" ? "steps" : key === "rack" ? "grid" : key === "mix" ? "bars" : key === "sound" ? (title.startsWith("PAD") || title.startsWith("LAYER") ? "drum" : title.startsWith("SAMPLER") ? "bars" : title.startsWith("FM") ? "keys" : "wave") : "fx", on ? acc : GREY);
  text(x + 28, y + 3, title.replace("  ", " > ") + (on ? "" : "  OFF"), o.preview ? ACC.top : on ? INK : DIM);
  let xr = x + w - 3;
  if (o.power) {                                        // at the far right, the same place on every device: its power
    xr -= 12;
    const ov = hit(xr, y + 1, 12, 10, { tip: title + (on ? " is on. Click to switch it off" : " is off. Click to switch it on"), click: () => o.power.set(!on) });
    powerIcon(xr + 3, y + 2, ov ? INK : on ? ACC.ok : DIM);
    xr -= 2;
  }
  if (w >= 112 + tw(title)) { xr -= 21; chip(xr, y + 2, on ? (showMaster ? stripSt(strip).meter * 1.4 : level()) : 0); xr -= 3; }     // beside it the sound passing, when there is room beside the name
  if (o.swap) {
    xr -= 12;
    const oxd = OX; const sx = xr, ov = hit(xr, y + 1, 12, 10, { tip: "Swap " + title + " for something else", click: () => openMenu(oxd + sx - 40, y + DH + 1, "SWAP FOR", [...o.swap(), ...presetsFor(key)]) });
    swapIcon(xr + 2, y + 3, ov ? acc : INK);
    xr -= 2;
  }
  if (o.big) {                                          // its large view (docs/DEVICES-PLAN.md 1.4): the frame's button, the same on every device that has one
    xr -= 46;
    hbtn(xr, y + 2, 44, o.big.open ? "CLOSE" : "EXPAND", { tip: o.big.open ? "Close the large view: the clips and the mixer come back" : "Open the large view: " + o.big.what + ", in place of the clips and the mixer", click: o.big.toggle });
    xr -= 2;
  }
  if (o.tools) o.tools(xr, y + 2);
  // (its help is its title bar's alone: the panel's empty ground between its controls says nothing, so the Info box is not
  // changed by the pointer crossing it on the way from one control to the next)
  inkTo(DACC = acc);                                      // its picture is drawn in its own colour
  paintBox = { l: 1e9, r: -1e9, t: 1e9, b: -1e9 };
  hit(x + 1, y + DH, w - 2, h - DH - 1, { click: () => { if (seldev !== key) { seldev = key; itemLetGo(); stepsLetGo(); } } });      // a click on its body chooses it, as in Live (so Delete takes it out); its controls, drawn over, keep their own
  helpDev = title.split("  ")[0].replace(/\s+\d+$/, ""); body(x + 4, y + DH + 4); helpDev = "";      // (helpDev: whose controls these are, for their words in web/js/help.js)
  { // what it painted reaches past its frame (a picture, a row of buttons): it is made that much wider from the next frame on
    const b = paintBox; paintBox = null;
    const over = b.l <= b.r ? Math.ceil(b.r - (x + OX + w - 3)) : 0;
    if (over > 0) devWiden.set(wk, Math.min(24, (devWiden.get(wk) || 0) + over));
    if (devCheck) devCheck.end(title, b, x + OX, y, w - 3, h);
  }
  inkTo(INK);
  if (!on) dith(x + 1, y + DH + 1, w - 2, h - DH - 2, "d75", PAPER);      // switched off: its picture fades
  return w;
}
// the corner of the browser when it has room to spare: a low sun over a ridge and a plain
function sunset(x, y, w, h) {
  const cx = x + (w >> 1), r = Math.min(26, (w >> 1) - 6), hy = y + h - 22, cols = ["#f2d22e", "#f2b82c", "#f19a2a", "#f07a28", "#ef6233", "#ef4b3f"];
  for (let j = -r; j <= 0; j++) {                       // the sun: bands of colour, cut by the sky lower down
    const half = Math.round(Math.sqrt(r * r - j * j)), k = (j + r) / r;
    if (k > 0.45 && Math.floor((j + r) / 3) % 2 === 1 && k > 0.6) continue;
    rect(cx - half, hy + j, half * 2, 1, cols[Math.min(5, Math.floor(k * 6))]);
  }
  for (let i = 0; i < w; i++) {                         // the ridge
    const u = i / w, m = Math.round(9 * Math.abs(Math.sin(u * 9)) * (0.4 + 0.6 * Math.abs(Math.sin(u * 3.1 + 1))) + 2);
    rect(x + i, hy - m, 1, m, OFF);
    rect(x + i, hy - m, 1, 1, GREY);
  }
  rect(x, hy, w, 1, ACC.browser);
  for (let k = 1; k < 5; k++) rect(x, hy + k * k + 1, w, 1, fade(ACC.browser, 0.75 - k * 0.12));      // the plain: lines closing on the horizon
  for (let k = -5; k <= 5; k++) line(cx + k * 3, hy + 1, cx + k * (w / 9), y + h - 1, fade(ACC.browser, 0.45));
}
// where in the chain of effects a carried one would land: 0 is first; -1 when the mouse is not over the devices
function insertAt() {
  if (ui.tab !== 0 || showMaster || mouse.y < BARY || mouse.y >= STRIPY || mouse.x < BWID) return -1;
  let at = 0;
  for (const d of devRects) if (d.kind === "ins" && (mouse.y >= d.y + d.h + 2 || (mouse.y >= d.y - 2 && mouse.x > d.x + d.w / 2))) at = d.slot + 1;     // (rows: a device on a row above the pointer is before it)
  return at;
}
function moveDevice(from) {
  const at = insertAt(), to = at > from ? at - 1 : at, T = tr(sel.t);
  if (at < 0 || to === from) return;
  const k = (i) => fkey("ins" + i), was = shut[k(from)];      // its fold goes with it
  if (from < to) for (let i = from; i < to; i++) shut[k(i)] = shut[k(i + 1)]; else for (let i = from; i > to; i--) shut[k(i)] = shut[k(i - 1)];
  shut[k(to)] = was;
  send("w_insmove", sel.t, from, to);
  seldev = "ins" + to;
  say(INSERTS[T.ins[from]] + " IS NOW EFFECT " + (to + 1) + " OF " + (names[sel.t] || ""));
}
// where among the MIDI effects a carried one would land, and moving it there; adding and taking out (docs/DEVICES-PLAN.md 1.1)
function mfxAt() {
  if (ui.tab !== 0 || showMaster || mouse.y < BARY || mouse.y >= STRIPY || mouse.x < BWID) return -1;
  let at = 0;
  for (const d of devRects) if (d.kind === "mfx" && (mouse.y >= d.y + d.h + 2 || (mouse.y >= d.y - 2 && mouse.x > d.x + d.w / 2))) at = d.slot + 1;
  return at;
}
function mfxMove(from) {
  const at = mfxAt(), to = at > from ? at - 1 : at, d = find(model.tracks[sel.t].devices, "midi", from), y = d && CAT.byType.get(d.type);
  if (at < 0 || to === from || !y) return;
  const k = (i) => fkey("mfx" + i), was = shut[k(from)];
  if (from < to) for (let i = from; i < to; i++) shut[k(i)] = shut[k(i + 1)]; else for (let i = from; i > to; i--) shut[k(i)] = shut[k(i - 1)];
  shut[k(to)] = was;
  send("w_mfx", sel.t, 2, from, to);
  seldev = "mfx" + to; if (bigKey === "mfx" + from) bigMoved("mfx" + to);
  say(y.name + " IS NOW MIDI EFFECT " + (to + 1) + " OF " + trackName(sel.t) + ".");
}
let mfxGuess = { t: -1, rev: -1, n: 0 };                // adds sent that the page's copy of the project has not caught up with yet: two quick ones count as two
function mfxAdd(t, kind, name, at = -1) {
  if (tr(t).type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: IT HAS NO NOTES FOR A MIDI EFFECT.");
  const n0 = mfxOf(t).length, n = mfxGuess.t === t && mfxGuess.rev === model.rev ? Math.max(n0, mfxGuess.n) : n0;
  if (n >= 4) return say(trackName(t) + " HAS FOUR MIDI EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST.");
  send("w_mfx", t, 1, at, kind);
  mfxGuess = { t, rev: model.rev, n: n + 1 };
  if (t === sel.t) seldev = "mfx" + (at < 0 || at > n ? n : at);
  sayDone("ADDED " + name + " TO " + trackName(t) + ": MIDI EFFECT " + ((at < 0 || at > n ? n : at) + 1) + " OF " + (n + 1) + ".");
}
function fxRemove(t, at, title) {                      // an effect taken out of the chain; the sound passes on without it (undo brings it back)
  send("w_insert", t, at, 0);
  if (t === sel.t) { if (seldev === "ins" + at) seldev = ""; if (bigKey === "ins" + at) bigShut(); }
  say((title || "THE EFFECT") + " TAKEN OUT. UNDO BRINGS IT BACK.");
}
function mfxRemove(t, at) {
  const d = find(model.tracks[t].devices, "midi", at), y = d && CAT.byType.get(d.type);
  if (!y) return;
  send("w_mfx", t, 0, at, 0);
  if (t === sel.t) { if (seldev === "mfx" + at) seldev = ""; if (bigKey.startsWith("mfx")) bigShut(); }
  say("TOOK " + y.name + " OUT OF " + trackName(t) + ". UNDO BRINGS IT BACK.");
}
const mfxAddMenu = (t, x, y) => openMenu(x, y, "ADD A MIDI EFFECT", mfxKinds().map((k) => ({ label: k.name, tip: helpSummary("mfx:" + k.panel) || MFX_OUTSIDE, pick: () => mfxAdd(t, k.kind, k.name) })));
const setSeq = (t, type) => {
  const T = model && model.tracks[t], was = T ? T.seq | 0 : -1;
  send("w_seqtype", t, type);
  if (tr(t).type === 2 && T && (was === 1) !== (type === 1))       // a kit between STEP and LANES (docs/mockups/lanes/NOTES.md)
    say(type === 1 ? "LANES: EVERY PAD ON A STEP TAKES THE STEP'S RATCHET, CHANCE AND CONDITION AS ITS OWN." : "STEP: EACH STEP KEEPS THE RATCHET, CHANCE AND CONDITION OF THE LOWEST PAD WITH A NOTE THERE.");
};
const GW = 46;                                         // a knob's cell in a plain grid: seven letters and a gap
// A knob's cell (docs/M0-AUDIT.md 74): its label above it, in the quiet ink of a label, then the knob, then its value.
// n: the knob's size, 13, or 19 (large) or 27 (big). idle: why it does nothing as things stand (it is drawn grey, and can still be turned)
function fitv(s, w) {                                  // a value in the room it has: whole; or closed up to its unit; a time in seconds, fewer places; or with the unit's first letter; or the number alone
  if (tw(s) < w) return s;
  const sp = s.lastIndexOf(" "), num = sp > 0 ? s.slice(0, sp) : s, unit = sp > 0 ? s.slice(sp + 1) : "";
  if (tw(num + unit) < w) return num + unit;
  const u = unit.toUpperCase();
  if ((u === "MS" || u === "S") && /^\d*\.?\d+$/.test(num)) {       // "300 MS" is "0.3S", not "300M"; "1000 MS" is "1.0S", not "1000" (review H)
    const sec = +num / (u === "MS" ? 1000 : 1);
    for (let d = 2; d >= 0; d--) { const q = sec.toFixed(d) + "S"; if ((d < 2 || sec < 10) && +sec.toFixed(d) > 0 && tw(q) < w) return q; }
  }
  if (unit && tw(num + unit[0]) < w) return num + unit[0];
  let n2 = num; while (n2 && tw(n2) >= w) n2 = n2.slice(0, -1);       // (cut here, not by fitw: a value shortened on purpose is not a label cut, which the large views' check counts)
  return n2;
}
const chOpen = new Set();                               // the MIDI effects whose CHANCE strip is pulled out, "track:id"
function knobCell(dv, p, x, y, label, cw = 38, idle = "", n = 13, what = "", tight = false) {      // what: its name in the Info box, where that is not the engine's; tight: the knob a dot closer to its label, and its words two to it (808)
  if (!p || (noChance && p.label === "CHANCE")) return;
  const over = turn(dv, p, x, y, cw, n + 21, what || (label === p.label ? "" : p.label), idle), kx = x + ((cw - n) >> 1), ky = y + (tight ? 9 : 10);
  const hb = heldBy(dv, p), bd = bandOf(dv, p), mine = bd && bd.mine;      // held by a macro; and its reach under the source in view
  const l = fitw(label || p.label, cw - 2), v = mine ? fitv(bd.words, cw - 2) : fitv(cw < 36 ? p.text.replace(" DB", "") : p.text, cw - 2);
  text(x + ((cw - tw(l)) >> 1), y, l, mine ? bd.c : idle ? GREY : over ? INK : DIM);
  knob(kx, ky, p.v, hb >= 0 ? MACC : idle ? GREY : over || (drag && drag.id === dv + ":" + p.id) ? tcol(sel.t) : INK, n);
  if (mapCan(dv, p)) box(kx - 3, y + 8, n + 6, n + 5, INK);      // a source being mapped can reach it: a white box round the knob (11.12)
  if (bd) band(kx, ky, n, bd);
  text(x + ((cw - tw(v)) >> 1), y + n + (tight ? 10 : 13), v, mine ? bd.c : idle ? GREY : p.lock === 2 ? tcol(sel.t) : INK);
  if (hb >= 0) { const s = String(hb + 1); text(Math.min(kx + n + (bd ? 5 : 2), x + cw - tw(s)), y + 10, s, MACC); }      // a macro's: its colour and its number, whether the macros are open or not
  else lockSign(p, kx + n + 2, y + 10);                  // locked on the chosen step, or somewhere in the clip
}
function fader(dv, p, x, y, label) {
  if (!p) return;
  const over = turn(dv, p, x, y, 28, 58, p.label);
  rect(x + 12, y, 3, 36, WELL);
  fillr(x + 9, y + 32 - Math.round(p.v * 32), 9, 4, over ? tcol(sel.t) : INK);
  text(x + 12, y + 40, label);
  const v = fitw(p.text.split(" ")[0], 24);
  text(x + ((28 - tw(v)) >> 1), y + 49, v);
  lockSign(p, x + 20, y);
}
// ---------------------------------------------------------------- panels: each device as a picture of what it does
// A panel's main values are set by dragging on its picture, which moves as the sound does; a choice is a row of
// words; what is left is a few knobs or faders beside it. The pictures read the track's own signal (S.scope), the
// sub synth's newest voice (S.live) and a sample's outline (S.wave).
const WV = ["SAW", "SQR", "TRI", "SIN"], RATIOS = [0.5, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 12, 14], TAU = Math.PI * 2;   // grey for lines; a lighter one for words
const fr = (t) => t - Math.floor(t), val = (p) => Math.round(p.min + p.v * (p.max - p.min));
const OSC = (w, t, pw) => w === 0 ? 2 * t - 1 : w === 1 ? (t < pw ? 1 : -1) : w === 2 ? 4 * Math.abs(t - 0.5) - 1 : Math.sin(2 * Math.PI * t);
const level = () => Math.min(1, tr(sel.t).meter * 2.5);         // how loud the chosen track is now, 0..1
function plot(x, y, w, h, fn, c = FG) {                        // a line, one dot wide, joined up
  let py = null;
  for (let i = 0; i < w; i++) {
    const v = Math.max(-1, Math.min(1, fn(i / (w - 1)))), yy = Math.round(y + (h - 1) * (0.5 - v * 0.5));
    if (py === null) py = yy;
    rect(x + i, Math.min(py, yy), 1, Math.abs(py - yy) + 1, c);
    py = yy;
  }
}
function scope(x, y, w, h, buf, c = FG, gain = 0) {            // the signal itself, held still on a rising crossing
  let z = 0, pk = 0.02;
  for (let i = 1; i < 256; i++) if (buf[i - 1] < 0 && buf[i] >= 0) { z = i; break; }
  for (let i = 0; i < 256; i++) pk = Math.max(pk, Math.abs(buf[z + i]));
  plot(x, y, w, h, (u) => buf[z + Math.floor(u * 255)] * (gain || 0.9 / pk), c);
  return pk > 0.021;
}
function pad2(x, y, w, h, dv, px, py, tip) {                    // a picture dragged on: across for one value, up and down for another
  const bx = px && bandOf(dv, px), by = py && bandOf(dv, py);
  if (bx) rect(x + w - 4, y + 1, 3, 3, bx.c);                   // something moves one of its values: a dot of that source's colour, in its corner
  if (by) rect(x + w - (bx ? 8 : 4), y + 1, 3, 3, by.c);
  if (mapping && lockStep < 0) return mapPic(x, y, w, h, dv, px, py, w, h, String(tip).split(". ")[0]);
  return hit(x, y, w, h, { tip, start: () => [px ? px.v : 0, py ? py.v : 0],
    drag: (d, v0) => { if (px) setPar(dv, px, v0[0] + d.dx / w); if (py) setPar(dv, py, v0[1] - d.dy / h); } });
}
function grab(hx, hy, dv, px, py, w, h, tip, quiet = false) {      // quiet: no square drawn (a cable's depth: only its rope shows)                  // a handle on a picture: a hollow square, dragged across for px and up and down for py (either may be missing)
  const bx = px && bandOf(dv, px), by = py && bandOf(dv, py), held = (px && heldBy(dv, px) >= 0) || (py && heldBy(dv, py) >= 0);
  if (bx) rect(hx + Math.round((clamp(bx.lo) - px.v) * w), hy, Math.round((clamp(bx.hi) - clamp(bx.lo)) * w) + 1, 1, bx.c);      // how far a source moves it: a line through the handle, along the way it goes
  if (by) rect(hx, hy - Math.round((clamp(by.hi) - py.v) * h), 1, Math.round((clamp(by.hi) - clamp(by.lo)) * h) + 1, by.c);
  const over = mapping && lockStep < 0 ? mapPic(hx - 5, hy - 5, 11, 11, dv, px, py, w, h, String(tip).split(". ")[0])
    : hit(hx - 5, hy - 5, 11, 11, { tip, start: () => [px ? px.v : 0, py ? py.v : 0], drag: (d, v0) => { if (px) setPar(dv, px, v0[0] + d.dx / w); if (py) setPar(dv, py, v0[1] - d.dy / h); } });
  if (!quiet) mark(hx, hy, over ? tcol(sel.t) : held ? MACC : (bx && bx.mine) || (by && by.mine) ? (bx && bx.mine ? bx : by).c : INK);
}
function mark(hx, hy, c = INK) { rect(hx - 2, hy - 2, 5, 5, c); rect(hx - 1, hy - 1, 3, 3, PAPER); }      // a breakpoint on a picture
function area(x, y, w, h, fn, c = FG) {                         // a shape standing on its base: filled faintly, its top edge bright. fn(u) is its height, 0..1
  let py = null;
  g.globalAlpha = 0.22; g.fillStyle = c;
  const tops = [];
  for (let i = 0; i < w; i++) { const top = y + h - 1 - Math.round(Math.max(0, Math.min(1, fn(i / (w - 1)))) * (h - 1)); tops.push(top); g.fillRect(x + i, top, 1, y + h - top); }
  g.globalAlpha = 1;
  for (let i = 0; i < w; i++) { const top = tops[i]; if (py === null) py = top; rect(x + i, Math.min(py, top), 1, Math.abs(py - top) + 1, c); py = top; }
}
function choice(x, y, w, dv, p, words, col = tcol(sel.t)) {      // a choice as a row of words; col: what the chosen one is lit in (a MIDI effect's own colour)
  if (!p) return;
  const cw = Math.floor(w / words.length), cur = val(p) - p.min, cl = claimed(dv, p, x, y, w, 11, p.label, undefined, false);      // (being mapped, or a macro's: the row is one value to give or to leave)
  words.forEach((wd, i) => cl ? (fillr(x + i * cw, y, cw - 1, 11, i === cur ? fade(col, 0.6) : OFF), text(x + i * cw + ((cw - 1 - tw(wd)) >> 1), y + 2, wd, i === cur ? PAPER : DIM))
    : button(x + i * cw, y, cw - 1, 11, wd, i === cur, { tip: p.label + ": " + wd, click: () => setPar(dv, p, i / (p.max - p.min || 1)), menu: pmenu(dv, p) }, col));
  if (cl && mapping && mapCan(dv, p)) box(x - 1, y - 1, w + 1, 13, srcHue(mapping.layer, mapping.src));
}
const NOTE = {};                                       // envPic's lv: follow the track's newest note by its times
// an instrument's LFO k as the engine has it now, 0..1 of a turn (S.live 34, 35: docs/DEVICES-PLAN.md 9.6); else the
// page's own clock at the rate its knob says, for a host too old to say
const lfoPh = (k, hz) => S && S.live && S.live.length > 35 && S.live[34 + k] >= 0 ? S.live[34 + k] : fr(now / 1000 * hz);
const envSeen = new Map();                             // each envelope picture's last stage and level, and the level its release began from (docs/DEVICES-PLAN.md 9.5)
// a time as a knob words it ("36 MS", "1.20 S"), in seconds; -1: it does not read as a time
function secsOf(p) { const m = p && /(-?[\d.]+)\s*(MS|S)\b/.exec(String(p.text).toUpperCase()); return m ? +m[1] * (m[2] === "MS" ? 0.001 : 1) : -1; }
function envPic(x, y, w, h, a, d, s, r, lv, dv, ps, secs) {      // secs: its four times in seconds, where its knobs do not word them as times           // an envelope; lv: where the newest voice is on it; ps: its four parameters, for the handles
  const seg = (w - 20) / 3, xs = [a * seg + 2, d * seg + 2, 16, r * seg + 2], c = tcol(sel.t);
  const at = (k) => k < xs[0] ? k / xs[0] : k < xs[0] + xs[1] ? 1 - (1 - s) * (k - xs[0]) / xs[1] : k < xs[0] + xs[1] + xs[2] ? s : Math.max(0, s * (1 - (k - xs[0] - xs[1] - xs[2]) / xs[3]));
  area(x, y, w, h, (u) => at(u * (w - 1)));
  rect(x, y + h - 1, w, 1, fade(FG, 0.5));
  // Where the newest note is on it: a line down the picture that goes along it, and a dot where it meets the curve
  // (docs/M0-AUDIT.md 115). lv is [stage, level] where the engine says how the envelope itself stands (SUB, MULTI);
  // else NOTE: how long ago the note began and was let go, laid along the picture by the times its knobs read
  let dx = -1, lvl = -1;
  if (lv === NOTE) lv = S && S.live && S.live.length >= 32 && S.live[30] > 0 ? { age: S.live[30] - 1, rel: S.live[31] > 0 ? S.live[31] - 1 : -1 } : null;
  if (Array.isArray(lv) && lv[0] >= 0) {
    // In the release the mark goes from where the key was let go to the end, by how far the level has fallen from
    // where the release began: so it moves the moment the key is let go, whatever the sustain (it stood still before)
    const l = lvl = Math.max(0, Math.min(1, lv[1])), key = x + ":" + y, e = envSeen.get(key) || envSeen.set(key, { st: -1, l: 0, l0: 1 }).get(key);
    if (lv[0] >= 2 && e.st >= 0 && e.st < 2) e.l0 = Math.max(e.l, l, 1e-3);
    else if (lv[0] >= 2 && e.st < 0) e.l0 = Math.max(s, l, 1e-3);      // (first seen already let go)
    e.st = lv[0]; e.l = l;
    dx = lv[0] === 0 ? xs[0] * l : lv[0] === 1 ? xs[0] + xs[1] * (s >= 0.999 ? 1 : Math.min(1, (1 - l) / (1 - s))) + (l <= s + 0.01 ? xs[2] / 2 : 0)
      : xs[0] + xs[1] + xs[2] + xs[3] * Math.max(0, Math.min(1, 1 - l / e.l0));
  } else if (Array.isArray(lv)) {
    const e = envSeen.get(x + ":" + y); if (e) e.st = -1;
  } else if (lv && !Array.isArray(lv) && ps) {
    const T = secs || ps.map(secsOf), ta = Math.max(T[0], 1e-4), td = Math.max(T[1], 1e-4), trl = Math.max(T[3], 1e-4);
    if (T[0] >= 0 && T[1] >= 0 && T[3] >= 0) {
      const hold = lv.rel < 0 ? lv.age : lv.age - lv.rel;      // how long it was, or has been, held
      const held = hold < ta ? xs[0] * hold / ta : hold < ta + td ? xs[0] + xs[1] * (hold - ta) / td : xs[0] + xs[1] + xs[2] / 2;
      if (lv.rel < 0) dx = held;
      else if (lv.rel <= trl) dx = xs[0] + xs[1] + xs[2] + xs[3] * lv.rel / trl;
      if (dx >= 0) lvl = lv.rel < 0 ? at(dx) : at(Math.min(held, xs[0] + xs[1])) * (1 - lv.rel / trl);
    }
  }
  if (dx >= 0) {
    const px = x + Math.round(Math.min(w - 2, dx));
    rect(px, y, 1, h, INK);
    rect(px - 1, y + h - 2 - Math.round(lvl * (h - 1)) - 1, 3, 3, INK);
  }
  const X = (k) => x + Math.round(Math.min(w - 3, k)), Y = (v) => y + h - 1 - Math.round(v * (h - 1));
  if (!ps) { mark(X(xs[0]), Y(1)); mark(X(xs[0] + xs[1]), Y(s)); mark(X(xs[0] + xs[1] + xs[2]), Y(s)); mark(X(xs[0] + xs[1] + xs[2] + xs[3]), Y(0)); return; }
  mark(X(xs[0] + xs[1] + xs[2]), Y(s));                 // where the note is let go
  grab(X(xs[0]), Y(1), dv, ps[0], null, seg, h, "Attack " + ps[0].text + ". Drag across");
  grab(X(xs[0] + xs[1]), Y(s), dv, ps[1], ps[2], seg, h, "Decay " + ps[1].text + " and sustain " + ps[2].text + ". Drag across for the decay, up and down for the sustain");
  grab(X(xs[0] + xs[1] + xs[2] + xs[3]), Y(0), dv, ps[3], null, seg, h, "Release " + ps[3].text + ". Drag across");
}
// A part of a device: its own box, name and colour. What is drawn after it takes that colour, until the next part.
let DACC = INK;
function section(x, y, w, title, col, h = 132) {
  inkTo(col || DACC);
  fillr(x - 3, y - 3, w + 6, h + 4, fade(PAPER, 0.55)); box(x - 3, y - 3, w + 6, h + 4, fade(FG, 0.45));
  text(x, y, title, FG);
}
// a filter's response at u (0..1 across ten octaves) as a height 0..1
function resp(u, cut, res, type) {
  const q = 0.7 + res * 9, r = Math.pow(2, (u - cut) * 10), den = Math.sqrt((1 - r * r) ** 2 + (r / q) ** 2);
  const m = type === 2 ? r * r / den : type === 1 ? (r / q) / den * (1 + res * 2) : 1 / den;
  return (Math.max(-30, Math.min(18, 20 * Math.log10(Math.max(m, 1e-4)))) + 30) / 48;
}
function filterPic(x, y, w, h, dv, cut, res, type, liveCut) {
  const c = tcol(sel.t);
  const cv = liveCut >= 0 ? Math.max(0, Math.min(1, liveCut)) : cut.v;      // where a sounding note's envelope, key and LFO have the cutoff now: the curve itself goes there, as ELASTICAT's does
  area(x, y, w, h, (u) => resp(u, cv, res.v, type));
  rect(x, y + h, w, 1, fade(FG, 0.5));
  rect(x, y, tw(cut.text) + 2, 9, PAPER); text(x + 1, y, cut.text);
  const over = pad2(x, y, w, h, dv, cut, res, "Filter. Drag across for cutoff " + cut.text + ", up and down for resonance " + res.text);
  mark(x + Math.round(cut.v * (w - 1)), y + h - 1 - Math.round(resp(cut.v, cut.v, res.v, type) * (h - 1)), over ? c : INK);
}

function drawSub(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t), L = S.live;
  if (!P(26)) return;
  section(x, y, 190, "OSC", ACC.dev);                 // the two oscillators and the sub as one wave, beating as they detune
  const w1 = val(P(0)), w2 = val(P(1)), oct = Math.pow(2, val(P(2))), mixv = P(4).v, sub = P(5).v, pw = 0.05 + 0.9 * P(26).v, drift = now / 1000 * (0.15 + P(3).v * 3);
  plot(x, y + 11, 190, 25, (u) => (OSC(w1, fr(u * 2), pw) * (1 - mixv) + OSC(w2, fr(u * 2 * oct + drift), pw) * mixv + (fr(u) < 0.5 ? sub : -sub)) / (1 + sub * 0.8) * 0.85);
  choice(x, y + 40, 92, 2, P(0), WV);
  choice(x + 98, y + 40, 92, 2, P(1), WV);
  [2, 3, 4, 5, 6].forEach((id, i) => knobCell(2, P(id), x + i * 38, y + 56, SHORT[id]));
  [7, 26, 20, 21, 27].forEach((id, i) => { if (P(id)) knobCell(2, P(id), x + i * 38, y + 94, SHORT[id] || P(id).label); });      // (27: SPREAD, the two oscillators apart across the sides)
  x += 198;
  section(x, y, 114, "FILTER", ACC.fx);
  filterPic(x, y + 12, 114, 60, 2, P(8), P(9), 0, L.length > 32 ? L[32] : -1);
  [9, 10, 11].forEach((id, i) => knobCell(2, P(id), x + i * 38, y + 80, SHORT[id]));
  band(x + 12, y + 90, 13, { lo: 0.9, hi: 1.0, c: REC });      // RESO's last tenth, in red: there the filter rings by itself
  x += 122;
  [["FILTER ENV", 12, 1, ACC.mix], ["AMP ENV", 16, 3, ACC.clip]].forEach(([title, b, li, col]) => {
    section(x, y, 124, title, col);
    const [a, d, s, r] = [0, 1, 2, 3].map((i) => P(b + i));
    envPic(x, y + 12, 124, 60, a.v, d.v, s.v, r.v, [L[li], L[li + 1]], 2, [a, d, s, r]);
    [a, d, s, r].forEach((p, i) => knobCell(2, p, x + i * 31, y + 82, "ADSR"[i], 31));
    x += 132;
  });
  section(x, y, 114, "LFO", ACC.ok);                          // the LFO's wave, a dot riding it at its own rate
  const lw = val(P(23)), hz = 0.05 * Math.pow(600, P(22).v), ph = lfoPh(0, hz) / 2;      // (two turns are drawn: the dot rides the first, and comes back to it with each turn and each restart)
  const lf = (u) => { const t = fr(u * 2); return lw === 0 ? Math.sin(2 * Math.PI * t) : lw === 1 ? 4 * Math.abs(t - 0.5) - 1 : lw === 2 ? (t < 0.5 ? 1 : -1) : Math.sin(Math.floor(u * 8) * 91.7) * 0.9; };
  plot(x, y + 12, 114, 38, (u) => lf(u) * 0.85);
  rect(x + Math.round(ph * 113) - 1, y + 12 + Math.round(37 * (0.5 - lf(ph) * 0.425)) - 1, 3, 3, c);
  choice(x, y + 56, 114, 2, P(23), ["SIN", "TRI", "SQR", "RND"]);
  [22, 24, 25].forEach((id, i) => knobCell(2, P(id), x + i * 38, y + 74, SHORT[id]));
  if (P(28)) {                                          // EACH KEY: an LFO a key, begun when it goes down (on), or one for all (off)
    const on = val(P(28)) === 1;
    button(x + 5, y + 116, 62, 11, "EACH KEY", on, { tip: on ? "EACH KEY is on: every key has its own LFO, begun when the key goes down. Click for one LFO for all" : "One LFO for all the keys. Click for EACH KEY: every key its own, begun when it goes down",
      click: () => { setInt(2, P(28), on ? 0 : 1); say(on ? "ONE LFO FOR ALL THE KEYS." : "EACH KEY HAS ITS OWN LFO, BEGUN WHEN IT GOES DOWN."); }, menu: pmenu(2, P(28)) }, ACC.ok);
  }
}

// ---- JUNE, the six-voice DCO synth (docs/DEVICES-PLAN.md 5.1), as its picture 09-june-lfo has it: the wave being
// made (saw, pulse and sub added, the pulse's width moving with what moves it), the filter's curve, the envelope with
// its handles, the LFO, the chorus as its two buttons, and PLAY. Ids are core/june.h's JU_*.
function drawJune(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t), L = S.live;
  if (!P(29)) return;
  section(x, y, 154, "DCO", ACC.dev);
  const by = val(P(5)), hz = 0.1 * Math.pow(300, P(0).v), lfo = 4 * Math.abs(lfoPh(0, hz) - 0.5) - 1;      // (a triangle, as the engine's)
  const env = L && L[3] >= 0 ? Math.max(0, Math.min(1, L[4])) : 0, pw = 0.5 - 0.45 * P(4).v * (by === 2 ? 1 : by === 1 ? env : 0.5 + 0.5 * lfo);
  const pu = val(P(6)), sa = val(P(7)), sub = P(8).v, nz = P(9).v;
  plot(x, y + 11, 154, 30, (u) => {
    const t = fr(u * 2), n = nz ? (fr(Math.sin(u * 977.3 + now * 0.01) * 43758.5) * 2 - 1) * nz * 0.5 : 0;
    return Math.max(-1, Math.min(1, ((pu ? (t < pw ? 1 : -1) : 0) + (sa ? 1 - 2 * t : 0)) * 0.42 + (fr(u) < 0.5 ? 1 : -1) * sub * 0.38 + n));
  });
  [[6, "PULSE"], [7, "SAW"]].forEach(([id, l], i) => button(x + i * 33, y + 45, 32, 11, l, !!val(P(id)), { tip: P(id).name + ": " + (val(P(id)) ? "on" : "off") + ". Click to turn it " + (val(P(id)) ? "off" : "on"), click: () => setPar(2, P(id), val(P(id)) ? 0 : 1) }, c));
  choice(x + 82, y + 45, 72, 2, P(2), ["16'", "8'", "4'"]);
  [[4, "PWM"], [8, "SUB"], [9, "NOISE"], [3, "LFO"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * 38, y + 62, l));
  text(x, y + 109, "PWM BY", DIM);
  choice(x + 40, y + 107, 114, 2, P(5), ["LFO", "ENV", "MAN"]);
  x += 162;
  section(x, y, 132, "VCF", ACC.fx);
  filterPic(x, y + 12, 132, 36, 2, P(11), P(12), 0, L && L.length > 32 ? L[32] : -1);
  [[11, "FREQ"], [12, "RES"], [13, "ENV"]].forEach(([id, l], i) => knobCell(2, P(id), x + 2 + i * 44, y + 54, l, 40));
  [[14, "LFO"], [15, "KEY"]].forEach(([id, l], i) => knobCell(2, P(id), x + 2 + i * 44, y + 92, l, 40));
  text(x + 92, y + 94, "HPF", DIM);
  choice(x + 90, y + 106, 42, 2, P(10), ["0", "1", "2", "3"]);
  if (P(30)) {                                          // FILTER STEPS (docs/DEVICES-PLAN.md 9.11): the cutoff and resonance in 128 places, heard as steps
    const st = !!val(P(30));
    button(x + 92, y - 2, 40, 11, "STEPS", st, { tip: "Filter steps " + (st ? "on: the cutoff and the resonance move in 128 places, and a sweep is heard as steps, as some old machines of this family do. Click for smooth" : "off: the cutoff and the resonance glide as they are turned. Click to have them move in 128 audible steps, as some old machines of this family do"),
      click: () => { setPar(2, P(30), st ? 0 : 1); say(st ? "FILTER STEPS OFF: THE CUTOFF GLIDES AS IT IS TURNED." : "FILTER STEPS ON: THE CUTOFF MOVES IN 128 STEPS, HEARD AS IT IS TURNED."); }, menu: pmenu(2, P(30)) }, c);
  }
  x += 140;
  section(x, y, 112, "ENV", ACC.clip);
  const [a, d, s, r] = [18, 19, 20, 21].map(P);
  envPic(x, y + 12, 112, 48, a.v, d.v, s.v, r.v, L ? [L[3], L[4]] : null, 2, [a, d, s, r]);
  [a, d, s, r].forEach((q, i) => knobCell(2, q, x + i * 28, y + 66, "ADSR"[i], 28));
  text(x, y + 109, "VCA", DIM);
  choice(x + 26, y + 107, 86, 2, P(16), ["ENV", "GATE"]);
  x += 120;
  section(x, y, 46, "LFO", ACC.ok);
  knobCell(2, P(0), x + 1, y + 14, "RATE", 44);
  knobCell(2, P(1), x + 1, y + 54, "DELAY", 44);
  rect(x + 3 + Math.round((lfo * 0.5 + 0.5) * 38), y + 104, 3, 3, c);         // the LFO itself, a dot going to and fro at its rate
  rect(x + 4, y + 105, 40, 1, fade(FG, 0.4));
  x += 54;
  section(x, y, 52, "CHORUS", "#ef5fa7");
  const ch = val(P(22));
  [["I", 1], ["II", 2]].forEach(([l, bit], i) => {
    const on = !!(ch & bit), over = hit(x + i * 27, y + 14, 25, 30, { tip: "Chorus " + l + ": " + (on ? "on" : "off") + ". Both on is I+II, both off is no chorus", click: () => setPar(2, P(22), (ch ^ bit) / 3) });
    fillr(x + i * 27, y + 14, 25, 30, on ? c : over ? OFF : PANEL); box(x + i * 27, y + 14, 25, 30, on ? c : GREY);
    text(x + i * 27 + ((25 - tw(l)) >> 1), y + 25, l, on ? PAPER : DIM);
  });
  knobCell(2, P(23), x + 4, y + 56, "HISS", 44);
  x += 60;
  section(x, y, 158, "PLAY", "#9b7cf2");
  text(x, y + 12, "ASSIGN", DIM);
  choice(x, y + 22, 158, 2, P(24), ["POLY 1", "POLY 2", "UNISON"]);
  [[25, "PORTA"], [26, "BEND"], [27, "BEND VCF"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * 53, y + 40, l, 52));
  [[28, "MOD LFO"], [29, "VEL"], [17, "LEVEL"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * 53, y + 80, l, 52));
}

// ---- JUNE expanded (docs/DEVICES-PLAN.md 9.14; picture docs/mockups/21-june-panel.png): the whole instrument on one
// face in the order of the instrument it is modelled on, PLAY, LFO, DCO, HPF, VCF, VCA, ENV, CHORUS; sliders for the
// smooth values, keys with a light over them, slide switches; the pictures above, moving as the folded device's do.
// A slider is a knob laid out straight: the same press (turn), right-click, locks, macro and source bands, Info box.
function vslider(dv, p, x, y, h, label, show, set, get) {     // show: the words under it (p.text); set/get: a value it stands for another way (ENV's size)
  if (!p) return;
  const c = tcol(sel.t), th = h - 22, ty = y + 11, v = get ? get(p.v) : p.v, cl = claimed(dv, p, x, y, 26, h, p.label);
  const over = cl ? cl.over : hit(x, y, 26, h, { tip: p.label + " " + (show || p.text) + ". Drag up or down along it. Double-click for its first value", start: () => v,
    drag: (d, v0) => { const nv = clamp(v0 - d.dy / th); if (set) set(nv); else setPar(dv, p, nv); }, dbl: () => resetPar(dv, p), menu: pmenu(dv, p),
    click: () => { if (altHeld && lockStep >= 0 && p.lock) unlockPar(dv, p); } });
  const hb = heldBy(dv, p), bd = bandOf(dv, p);
  text(x + ((26 - tw(label)) >> 1), y, label, bd && bd.mine ? bd.c : over ? INK : DIM);
  if (vsScale) { const [ns, nl] = vsScale, n = ns * nl;      // sections, each begun by a long line, with short ones between
    for (let k = 0; k <= n; k++) rect(k % nl ? x + 8 : x + 5, ty + Math.round(k * th / n), k % nl ? 2 : 5, 1, k % nl ? GREY : DIM); }
  else for (let k = 0; k <= 8; k++) rect(x + 7, ty + Math.round(k * th / 8), 3, 1, GREY);       // the scale's ticks
  rect(x + 12, ty, 2, th, WELL);
  if (bd) { const a = get ? get(bd.lo) : bd.lo, b = get ? get(bd.hi) : bd.hi, lo = Math.min(a, b), hi = Math.max(a, b); rect(x + 16, ty + Math.round((1 - clamp(hi)) * th), 2, Math.max(1, Math.round((clamp(hi) - clamp(lo)) * th)), bd.c); if (bd.now !== null && bd.now !== undefined) rect(x + 15, ty + Math.round((1 - clamp(get ? get(bd.now) : bd.now)) * th), 4, 1, INK); }
  const cy = ty + Math.round((1 - v) * th);
  fillr(x + 6, cy - 2, 14, 5, hb >= 0 ? MACC : over ? c : INK); rect(x + 7, cy, 12, 1, PAPER);
  const w = fitv(show || p.text, 34);                   // (closed up to its unit before anything is cut: "4.00HZ")
  text(x + ((26 - tw(w)) >> 1), y + h - 8, w, p.lock === 2 ? c : INK);
  if (hb < 0) lockSign(p, x + 21, ty);
}
function litKeys(dv, p, x, y, w, words, cur, pick) {       // keys with a light over them: the one in use lit
  const c = tcol(sel.t), kw = Math.floor((w - (words.length - 1) * 2) / words.length);
  words.forEach((wd, i) => {
    const on = cur(i);
    rect(x + i * (kw + 2) + (kw >> 1) - 1, y, 3, 3, on ? c : GREY);
    button(x + i * (kw + 2), y + 6, kw, 11, wd, on, { tip: p.label + ": " + wd + (on ? ", lit" : ". Click for it"), click: () => pick(i), menu: pmenu(dv, p) }, c);
  });
}
function slideSwitch(dv, p, x, y, w, words, label) {     // a switch of places one over another, the one in use lit
  const c = tcol(sel.t), cur = val(p) - p.min;
  if (label) text(x, y, label, DIM);
  words.forEach((wd, i) => button(x, y + (label ? 10 : 0) + i * 12, w, 11, wd, i === cur, { tip: p.label + ": " + wd + (i === cur ? ", as it is" : ". Click for it"), click: () => setPar(dv, p, i / Math.max(1, p.max - p.min)), menu: pmenu(dv, p) }, c));
}
function juneModules() {
  const P = (i) => par.get(i), c = tcol(sel.t), L = S.live, SH = 108;
  const hz = 0.1 * Math.pow(300, P(0).v), lfo = 4 * Math.abs(lfoPh(0, hz) - 0.5) - 1;
  const by = val(P(5)), env = L && L[3] >= 0 ? clamp(L[4]) : 0, pw = 0.5 - 0.45 * P(4).v * (by === 2 ? 1 : by === 1 ? env : 0.5 + 0.5 * lfo);
  const S_ = (id, x, y, l, show) => vslider(2, P(id), x, y, SH, l, show);
  return [
    ["PLAY", "#9b7cf2", 112, (x, y) => {
      knobCell(2, P(25), x, y, "PORTA", 50); knobCell(2, P(29), x + 56, y, "VEL", 50);
      text(x + 56 - (tw("BENDER") >> 1), y + 40, "BENDER", DIM);
      S_(26, x + 4, y + 50, "DCO"); S_(27, x + 42, y + 50, "VCF"); S_(28, x + 80, y + 50, "LFO");
      text(x + 56 - (tw("ASSIGN") >> 1), y + 164, "ASSIGN", DIM);
      litKeys(2, P(24), x, y + 174, 112, ["POLY 1", "POLY 2", "UNISON"], (i) => val(P(24)) === i, (i) => setPar(2, P(24), i / 2));
    }],
    ["LFO", ACC.ok, 70, (x, y) => {
      well(x, y, 70, 28, ACC.ok); plot(x + 2, y + 2, 66, 24, (u) => 4 * Math.abs(fr(u * 4) - 0.5) - 1, ACC.ok);
      { const ph = lfoPh(0, hz), px = x + 2 + Math.round(fr(ph) / 4 * 65); rect(px - 1, y + 2 + Math.round(23 * (0.5 - (4 * Math.abs(fr(ph) - 0.5) - 1) * 0.5)) - 1, 3, 3, INK); }
      S_(0, x + 4, y + 34, "RATE"); S_(1, x + 38, y + 34, "DELAY");
    }],
    ["DCO", ACC.dev, 292, (x, y) => {
      const pu = val(P(6)), sa = val(P(7)), sub = P(8).v, nz = P(9).v;
      well(x, y, 292, 28, ACC.dev);
      plot(x + 2, y + 2, 288, 24, (u) => { const t = fr(u * 4), n = nz ? (fr(Math.sin(u * 977.3 + now * 0.01) * 43758.5) * 2 - 1) * nz * 0.5 : 0; return Math.max(-1, Math.min(1, ((pu ? (t < pw ? 1 : -1) : 0) + (sa ? 1 - 2 * t : 0)) * 0.42 + (fr(u * 2) < 0.5 ? 1 : -1) * sub * 0.38 + n)); }, ACC.dev);
      text(x + 34 - (tw("RANGE") >> 1), y + 34, "RANGE", DIM);
      litKeys(2, P(2), x, y + 76, 68, ["16'", "8'", "4'"], (i) => val(P(2)) === i, (i) => setPar(2, P(2), i / 2));
      S_(3, x + 74, y + 34, "LFO"); S_(4, x + 104, y + 34, "PWM");
      slideSwitch(2, P(5), x + 134, y + 60, 34, ["LFO", "ENV", "MAN"], "PWM BY");
      text(x + 202 - (tw("WAVE") >> 1), y + 34, "WAVE", DIM);
      [[6, "PULSE"], [7, "SAW"]].forEach(([id, l], i) => { const on = !!val(P(id)); rect(x + 174 + i * 30 + 13, y + 66, 3, 3, on ? c : GREY); button(x + 174 + i * 30, y + 72, 28, 11, l, on, { tip: P(id).label + ": " + (on ? "on" : "off") + ". Click to turn it " + (on ? "off" : "on"), click: () => setPar(2, P(id), on ? 0 : 1), menu: pmenu(2, P(id)) }, c); });
      S_(8, x + 236, y + 34, "SUB"); S_(9, x + 264, y + 34, "NOISE");
    }],
    ["HPF", ACC.fx, 34, (x, y) => {
      const p = P(10), v = val(p);
      vslider(2, p, x + 4, y + 34, SH, "FREQ", String(v), (nv) => setPar(2, p, Math.round(nv * 3) / 3), (pv) => Math.round(pv * 3) / 3);
    }],
    ["VCF", ACC.fx, 196, (x, y) => {
      filterPic(x, y, 196, 28, 2, P(11), P(12), 0, L && L.length > 32 ? L[32] : -1);
      S_(11, x + 2, y + 34, "FREQ"); S_(12, x + 32, y + 34, "RES");
      const fe = P(13), up = fe.v >= 0.5, size = (v) => Math.abs(v * 2 - 1);
      text(x + 64, y + 56, "ENV IS", DIM);
      ["UP", "DOWN"].forEach((wd, i) => button(x + 64, y + 66 + i * 12, 40, 11, wd, (i === 0) === up, { tip: "The filter envelope's direction: " + wd + ((i === 0) === up ? ", as it is" : ". Click for it") + ". ENV is its size", click: () => { if ((i === 0) !== up) setPar(2, fe, 1 - fe.v); }, menu: pmenu(2, fe) }, c));
      const st = !!val(P(30));
      button(x + 64, y + 108, 40, 11, "STEPS", st, { tip: "Filter steps " + (st ? "on: the cutoff and the resonance move in 128 places, heard as steps. Click for smooth" : "off: the cutoff and the resonance glide. Click to have them move in 128 audible steps"), click: () => { setPar(2, P(30), st ? 0 : 1); say(st ? "FILTER STEPS OFF: THE CUTOFF GLIDES AS IT IS TURNED." : "FILTER STEPS ON: THE CUTOFF MOVES IN 128 STEPS, HEARD AS IT IS TURNED."); }, menu: pmenu(2, P(30)) }, c);
      vslider(2, fe, x + 110, y + 34, SH, "ENV", Math.round(size(fe.v) * 100) + " %", (nv) => setPar(2, fe, up ? 0.5 + nv / 2 : 0.5 - nv / 2), size);
      S_(14, x + 140, y + 34, "LFO"); S_(15, x + 170, y + 34, "KYBD");
    }],
    ["VCA", ACC.mix, 84, (x, y) => {
      slideSwitch(2, P(16), x, y + 56, 40, ["ENV", "GATE"], "BY");
      S_(17, x + 52, y + 34, "LEVEL");
    }],
    ["ENV", ACC.clip, 124, (x, y) => {
      const ps = [18, 19, 20, 21].map(P);
      well(x, y, 124, 28, ACC.clip); envPic(x + 1, y + 1, 122, 26, ps[0].v, ps[1].v, ps[2].v, ps[3].v, L ? [L[3], L[4]] : null, 2, ps);
      ["A", "D", "S", "R"].forEach((l, i) => S_(18 + i, x + 2 + i * 31, y + 34, l));
    }],
    ["CHORUS", "#ef5fa7", 84, (x, y) => {
      const ch = val(P(22)), cc = "#ef5fa7";
      well(x, y, 84, 28, cc); plot(x + 2, y + 2, 80, 24, (u) => Math.sin(TAU * (u * 6 + now / 1000 * (ch === 3 ? 7.85 : 0.5))) * (ch ? 0.4 + 0.3 * Math.sin(TAU * u * 2) : 0.1), cc);
      [["OFF", 0], ["I", 1], ["II", 2]].forEach(([l, bit], i) => {
        const on = bit ? !!(ch & bit) : ch === 0;
        rect(x + i * 28 + 12, y + 36, 3, 3, on ? cc : GREY);
        button(x + i * 28, y + 42, 26, 11, l, on, { tip: bit ? "Chorus " + l + ": " + (on ? "on. Click to put it out" : "off. Click to light it") + ". I and II lit together is I+II" : "No chorus" + (on ? ", as it is" : ". Click to put I and II out"),
          click: () => setPar(2, P(22), (bit ? ch ^ bit : 0) / 3), menu: pmenu(2, P(22)) }, cc);      // (I and II each on and off by a click; OFF puts both out: the lead, 9.14)
      });
      knobCell(2, P(23), x + 20, y + 76, "HISS", 44);
    }],
  ];
}
// An expanded panel is one row that scrolls sideways when the page is narrower (the wheel, or a drag on its empty
// ground), as the device rack does; it never wraps (the lead, 9.14 and 9.10)
// (a panel taller than the room it has also scrolls up and down: the wheel's up and down, or a drag on its ground;
// sideways is then the wheel's sideways or Shift and the wheel)
const panelX = { june: 0, quartet: 0 }, panelY = { june: 0, quartet: 0 };
function panelScroll(key, x, top, Wd, h, need, needH = 0, tip = "") {
  const mx = Math.max(0, need - Wd), my = Math.max(0, needH - h);
  panelX[key] = Math.max(0, Math.min(mx, panelX[key])), panelY[key] = Math.max(0, Math.min(my, panelY[key]));
  hit(x, top, Wd, h, { tip: tip || undefined, wheel: (dx, dy, e) => {
      if (my > 0 && Math.abs(dy) > Math.abs(dx) && !(e && e.shiftKey)) panelY[key] = Math.max(0, Math.min(my, panelY[key] + dy));
      else panelX[key] = Math.max(0, Math.min(mx, panelX[key] + (Math.abs(dx) > Math.abs(dy) ? dx : dy)));
    },
    start: () => [panelX[key], panelY[key]], drag: (d, v0) => { panelX[key] = Math.max(0, Math.min(mx, v0[0] - d.dx)); panelY[key] = Math.max(0, Math.min(my, v0[1] - d.dy)); },
    pan: { start: () => [panelX[key], panelY[key]], drag: (d, v0) => { panelX[key] = Math.max(0, Math.min(mx, v0[0] - d.dx)); panelY[key] = Math.max(0, Math.min(my, v0[1] - d.dy)); } } });      // (the middle button drags it anywhere on it, over its controls too, as the rack's does)
  return x - panelX[key];
}
function drawJuneBig(x, top, Wd, h) {
  const P = (i) => par.get(i);
  if (!P(30)) return;
  const mods = juneModules(), gap = 6, MH = 210, need = mods.reduce((a, m) => a + m[2] + gap, -gap);
  const was = clipTo({ x, y: top, w: Wd, h });
  g.save(); g.beginPath(); g.rect(x, top, Wd, h); g.clip();
  let mx = panelScroll("june", x, top, Wd, h, need);
  mods.forEach(([name, col, w, draw]) => {
    section(mx, top + 6, w, name, col, MH);
    draw(mx, top + 18);
    mx += w + gap;
  });
  g.restore(); clipTo(was);
}
function drawFM(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t);
  if (!P(17)) return;
  section(x, y, 100, "OPERATORS", ACC.dev);                    // the stack: each modulator pours into the one below it
  const bx = x + 14, o2 = y + 12, o1 = y + 56, oc = y + 100;
  [[P(7), "MOD 2", o2], [P(0), "MOD 1", o1], [null, "CARRIER", oc]].forEach(([p, nm, oy]) => {
    const over = p && turn(2, p, bx, oy, 40, 22, nm + " ratio");
    box(bx, oy, 40, 22, over ? c : FG);
    const n = p ? p.text : "1";
    text(bx + ((40 - tw(n, 2)) >> 1), oy + 4, n, INK, 2);
    text(bx + 44, oy + 3, nm);
    text(bx + 44, oy + 12, p ? "RATIO" : "OUT", DIM);
  });
  [[P(8), o2 + 22, "Index 2: how much modulator 2 pours into modulator 1"], [P(2), o1 + 22, "Index: how much modulator 1 pours into the carrier"]].forEach(([p, py, tip]) => {
    const wd = 2 + Math.round(p.v * 14), px = bx + 20 - (wd >> 1), over = turn(2, p, bx + 2, py, 36, 22, tip);
    rect(px - 1, py, 1, 22, over ? c : GREY); rect(px + wd, py, 1, 22, over ? c : GREY);
    if (p.v > 0.01) for (let k = 0; k < 4; k++) rect(px, py + Math.floor((now / 28 + k * 5.5) % 21), wd, 2, c);
    text(bx + 44, py + 7, p.text, DIM);
  });
  const fb = P(3), fo = turn(2, fb, x, o1, 13, 22, "Feedback: modulator 1 into itself"), fc = fb.v > 0.01 ? c : GREY;
  rect(x + 3, o1 + 5, 11, 1, fo ? INK : fc); rect(x + 3, o1 + 5, 1, 12, fo ? INK : fc); rect(x + 3, o1 + 16, 11, 1, fo ? INK : fc);
  if (fb.v > 0.01) { const q = Math.floor(now / (160 - fb.v * 120)) % 3; rect(x + 2 + (q === 1 ? 0 : 6), o1 + (q === 0 ? 4 : q === 1 ? 10 : 15), 3, 3, INK); }
  x += 108;
  section(x, y, 112, "TONE", ACC.ok, 54);             // the sound itself while it plays; the wave it would make while it rests
  const r1 = RATIOS[val(P(0))] || 1, idx = P(2).v * P(2).v * 9 * (1 - P(4).v + P(4).v * (P(6).v + (1 - P(6).v) * 0.5));
  if (level() < 0.03 || !scope(x, y + 12, 112, 42, S.scope)) plot(x, y + 12, 112, 42, (u) => Math.sin(4 * Math.PI * u + idx * Math.sin(4 * Math.PI * u * r1)) * 0.85);
  section(x, y + 62, 112, "INDEX ENV", ACC.fx, 70);
  const ia = P(4).v, is = P(6).v, td = 0.03 + P(5).v * 0.5;
  area(x, y + 71, 112, 44, (u) => 1 - ia + ia * (is + (1 - is) * Math.exp(-u / td)));
  rect(x, y + 114, 112, 1, fade(FG, 0.5));
  {   // where the newest voice is on it (9.5): the engine's level (S.live 1, 2), laid on the curve; let go, it falls at the right
    const L = S.live, st = L ? L[1] : -1, e = L ? Math.max(0, Math.min(1, L[2])) : 0;
    if (st >= 0) {
      const u = st >= 2 ? 1 : e >= 0.999 ? 0 : Math.max(0, Math.min(1, -td * Math.log(Math.max(1e-4, (e - is) / Math.max(1e-4, 1 - is))))), px = x + Math.round(u * 110);
      rect(px, y + 71, 1, 44, INK); rect(px - 1, y + 113 - Math.round((1 - ia + ia * e) * 43) - 1, 3, 3, INK);
    }
  }
  grab(x + Math.round(P(5).v * 108) + 2, y + 114 - Math.round((1 - ia + ia * is) * 43), 2, P(5), P(6), 112, 44, "Index envelope. Drag across for its decay, up and down for where it settles");
  x += 120;
  section(x, y, 124, "AMP ENV", ACC.clip);
  const [a, d, s, r] = [10, 11, 12, 13].map(P);
  envPic(x, y + 12, 124, 60, a.v, d.v, s.v, r.v, NOTE, 2, [a, d, s, r]);
  [a, d, s, r].forEach((p, i) => knobCell(2, p, x + i * 31, y + 82, "ADSR"[i], 31));
  x += 132;
  section(x, y, 114, "TOUCH", ACC.mix);
  [[1, "FINE"], [4, "I ENV"], [9, "VEL>I"], [16, "V RATE"], [17, "VIB"], [14, "VEL"], [15, "LEVEL"]].forEach(([id, l], i) => knobCell(2, P(id), x + (i % 3) * 38, y + 12 + Math.floor(i / 3) * 40, l));
}

function drawPluck(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t);
  if (!P(9)) return;
  const SW = 272;                                       // (the string's picture: 92 dots wider than it was, the panel with it)
  section(x, y, SW, "STRING", ACC.dev, 74);                       // the string, moving as loud as the track is; the mark is where it is picked
  const pos = 0.04 + 0.46 * P(3).v, A = level(), tone = P(0).v, uni = P(4).v, sy = y + 14;
  const shape = (ph, amp) => (u) => { let v = 0; for (let k = 1; k <= 5; k++) v += Math.sin(k * Math.PI * u) * Math.sin(k * Math.PI * pos) / k * Math.cos(now / 45 * k + ph * k); return v * amp; };
  rect(x, sy + 14, 2, 26); rect(x + SW - 2, sy + 14, 2, 26);
  if (uni > 0.01) plot(x + 2, sy + 4, SW - 4, 52, shape(now / 700 * (0.3 + P(5).v * 3), A * uni * 0.8), GREY);
  plot(x + 2, sy, SW - 4, 52, shape(0, A * 0.95));
  const mx = x + 2 + Math.round(pos * (SW - 4)), ms = 2 + Math.round(tone * 4);
  for (let i = 0; i <= ms; i++) rect(mx - (ms - i), sy - 2 + i, 2 * (ms - i) + 1, 1, c);
  pad2(x, sy - 2, SW, 58, 2, P(3), P(0), "String. Drag across for where it is picked, up and down for how bright the pick is");
  x += SW + 8;
  section(x, y, 100, "DECAY", ACC.clip, 74);          // how long it rings; brighter, its line is whiter
  const td = 0.05 + P(2).v * 0.6, br = P(1).v, tr2 = 0.02 + P(6).v * 0.3;
  area(x, y + 14, 100, 55, (u) => Math.exp(-u / td), br > 0.66 ? INK : br > 0.33 ? FG : fade(FG, 0.6));
  plot(x, y + 14, 100, 109, (u) => Math.exp(-u / tr2), c);
  rect(x, y + 68, 100, 1, fade(FG, 0.5));
  pad2(x, y + 12, 100, 56, 2, P(2), P(1), "Decay. Drag across for how long it rings, up and down for how bright it stays. The line is the release");
  x -= SW + 8; inkTo(DACC);
  [[4, "UNISON"], [5, "DETUNE"], [10, "WIDTH"], [6, "RELEASE"], [7, "DRIVE"], [8, "VEL"], [11, "V>TONE"], [9, "LEVEL"]].forEach(([id, l], i) => {
    if (P(id)) knobCell(2, P(id), x + i * 46, y + 80, l, 46, id === 10 && uni <= 0.01 ? "WIDTH does nothing while UNISON is 0" : "");      // (WIDTH dim while there is no second string)
  });
}

function drawDrum(x, y) {
  const D = (i) => par.get(i), c = tcol(sel.t);
  if (!D(10) || D(13)) return;                          // (a sampler's values, still there for a moment after the pad is given a drum synth: it has more than DRUM's thirteen)
  section(x, y, 170, "SHAPE", ACC.dev, 92);           // the hit over time: the tone's body, the noise over it, the pitch's fall above
  const w = 170, h = 76, py = y + 12, hh = h - 22, ta = 0.03 + D(4).v * 0.6, tn = 0.02 + D(6).v * 0.6, ts = 0.01 + D(3).v * 0.4, lvl = D(10).v, nz = D(5).v, sw = D(2).v;
  area(x, py + h - hh, w, hh, (u) => Math.exp(-u / ta) * lvl);
  area(x, py + h - hh, w, hh, (u) => Math.exp(-u / tn) * nz, c);
  const up = D(11) && val(D(11)) === 1, ck = D(12) ? D(12).v : 0;
  plot(x, py, w, 20, (u) => (up ? 1 - sw * Math.exp(-u / ts) : sw * Math.exp(-u / ts)) * 2 - 1, ACC.warn);      // the pitch: falling to the note, or UP rising to it
  if (ck > 0.005) rect(x, py + h - Math.min(h, Math.round(ck * 100)), 2, Math.min(h, Math.round(ck * 100)), INK);      // CLICK: a thin white bar at the hit's start, as tall as it is loud
  rect(x, py + h, w, 1, fade(FG, 0.5));
  const age = (now - trig) / (250 + D(4).v * 1200);
  if (age >= 0 && age < 1) rect(x + Math.round(age * (w - 1)), py, 1, h, INK);
  grab(x + Math.round(D(4).v * (w - 6)) + 3, py + h - Math.round(lvl * hh), 2, D(4), D(10), w, hh, "Tone. Drag across for its decay " + D(4).text + ", up and down for its level");
  grab(x + Math.round(D(6).v * (w - 6)) + 3, py + h - Math.round(nz * hh), 2, D(6), D(5), w, hh, "Noise. Drag across for its decay " + D(6).text + ", up and down for how much");
  grab(x + Math.round(D(3).v * (w - 6)) + 3, py + 19 - Math.round(sw * 19), 2, D(3), D(2), w, 20, "Pitch sweep. Drag across for how long it " + (up ? "rises" : "falls") + ", up and down for how far");
  const rx = x + 178, p = D(1);
  p.text = noteName(val(p));
  const over = turn(2, p, rx, y + 12, 76, 24, "Pitch " + p.text + ": the note this drum plays, whatever pad it is on");
  text(rx, y, "PITCH");
  box(rx, y + 12, 76, 24, over ? c : FG);
  text(rx + ((76 - tw(p.text, 2)) >> 1), y + 17, p.text, INK, 2);
  text(rx, y + 44, "WAVE");
  choice(rx, y + 54, 76, 2, D(0), ["SIN", "TRI", "SQR", "MTL"]);
  if (D(11)) { text(rx, y + 70, "SWEEP"); choice(rx, y + 80, 76, 2, D(11), ["DOWN", "UP"]); }      // the sweep: falling to the note, or rising to it
  [[7, "N TONE"], [8, "DRIVE"], [9, "PAN"], [12, "CLICK"]].forEach(([id, l], i) => knobCell(2, D(id), x + i * 44, y + 98, l));
}

// The sampler (docs/M0-AUDIT.md 69). Its picture is the sound's outline: the part that plays is lit, from its start
// to its end; where it loops, the loop's two ends stand over it. The picture can be drawn in close: dragged up it
// shows less of the sound, larger, and down more of it; dragged sideways it moves along the sound. The two ends, and
// the loop's two, are each dragged where they stand. Under it: how it plays (out, or while held), which way, whether
// it loops, its filter; then its knobs.
const wz = { key: "", a: 0, b: 1 };                     // the stretch of the sound the picture shows, each end 0..1 of it
function waveWin(a, b) {                                // .. set, and the engine told, which sends the outline of that stretch
  const wd = Math.max(0.002, Math.min(1, b - a));
  a = Math.max(0, Math.min(1 - wd, a));
  if (Math.abs(a - wz.a) < 1e-6 && Math.abs(a + wd - wz.b) < 1e-6) return;
  wz.a = a; wz.b = a + wd;
  node && node.port.postMessage({ sel: { ...sel, wa: wz.a, wb: wz.b > wz.a && (wz.a > 0 || wz.b < 1) ? wz.b : 0, wp: wz.wp | 0 } });
}
// The sampler's second face and its effect (docs/M0-AUDIT.md 79). CONTROLS, where SAMPLE shows the sound: the filter's
// shape, the LFO, and the pitch envelope, each a picture with its values as numbers under it. The effect has a box of
// its own at the right: its kind, a picture of what that kind does to a sound, and its two knobs, named by the kind.
let smpTab = 0;                                         // 0 SAMPLE, 1 CONTROLS: the page's own, the same for every sampler
const SFX = [["OFF", "A", "B", "No effect"],
  ["STRETCH", "FACTOR", "GRAIN", "Stretch: the sound made up to eight times as long at the same pitch, out of grains. FACTOR is how many times as long; GRAIN is a grain's length, 5 to 200 milliseconds"],
  ["LOOP", "OFFSET", "LENGTH", "Loop: a short stretch of the sound goes round and round for as long as the sound would have lasted. OFFSET is where along the sound it begins; LENGTH is how long it is, 4 to 500 milliseconds"],
  ["PITCH ENV", "AMOUNT", "DECAY", "Pitch envelope: the note begins off its pitch and comes home. AMOUNT is from two octaves under to two over, nothing in the middle; DECAY is how long it takes, 5 milliseconds to 2 seconds"],
  ["PUNCH", "AMOUNT", "TIME", "Punch: the front of the sound made louder. AMOUNT is how much, to four times; TIME is how long that takes to fall away, 5 to 300 milliseconds"],
  ["8-BIT", "RATE", "BITS", "8-Bit: the sound read at fewer frames a second and kept in fewer levels. RATE turned up reads fewer frames, down to 400 a second; BITS turned up keeps fewer levels, from eight bits down to two"],
  ["FM", "AMOUNT", "FREQ", "FM: a sine bends the pitch the sound is read at. AMOUNT is how far; FREQ is the sine's frequency, 1 Hz to 4 kHz"],
  ["RING MOD", "AMOUNT", "FREQ", "Ring mod: the sound times a sine, which moves it to either side of the sine's frequency. AMOUNT is how much of it; FREQ is 20 Hz to 5 kHz"],
  ["SUB OSC", "AMOUNT", "FREQ", "Sub osc: a low sine under the sound, as loud as the sound is at each moment. AMOUNT is how much; FREQ is 30 to 200 Hz"],
  ["NOISE", "AMOUNT", "COLOR", "Noise: noise with the sound, as loud as the sound is at each moment. AMOUNT is how much; COLOR is how bright the noise is"]];
const LFOW = ["SINE", "TRIANGLE", "SAW", "SQUARE", "RANDOM"];
function curve(x, y, w, h, fn, c = FG) {                // a line: fn(u) is -1..1 about the middle
  let py = null;
  for (let i = 0; i < w; i++) { const q = y + Math.round((1 - Math.max(-1, Math.min(1, fn(i / (w - 1))))) / 2 * (h - 1)); if (py === null) py = q; rect(x + i, Math.min(py, q), 1, Math.abs(py - q) + 1, c); py = q; }
}
function numCell(dv, p, x, y, w, label, col, idle = "", what = "") {      // a value as a number under its name, dragged up and down
  if (!p || (noChance && p.label === "CHANCE")) return;
  const over = turn(dv, p, x, y, w, 17, what || (label === p.label ? "" : p.label), idle);
  const hb = heldBy(dv, p), bd = bandOf(dv, p), v = fitv(bd && bd.mine ? bd.words : p.text, w - 1);
  text(x, y, fitw(label, w - 1), bd && bd.mine ? bd.c : idle ? GREY : over ? INK : DIM); text(x, y + 9, v, hb >= 0 ? MACC : bd && bd.mine ? bd.c : idle ? GREY : p.lock === 2 ? INK : col);
  if (bd) rect(x, y + 17, tw(v), 1, bd.c);              // something moves it: a line of that source's colour
  else if (over) rect(x, y + 17, tw(v), 1, INK);
}
function drawSmpControls(M, x, y, w) {
  const c = tcol(sel.t), top = y + 13, py = y + 23, ph = 34, ny = y + 60, filt = val(M(15)), noF = filt ? "" : "the filter is off", ox = OX;      // (ox: where the rack stands now, for a list opened later)
  // the filter: its shape, as its kind, frequency and resonance make it
  text(x, top, "FILTER", filt ? INK : DIM);
  fillr(x, py, 80, ph, WELL);
  if (filt) area(x, py, 80, ph, (u) => resp(u, M(5).v, M(16).v, filt === 2 ? 2 : filt === 3 ? 1 : 0), c); else rect(x, py + (ph >> 1), 80, 1, GREY);
  hit(x, py, 80, ph, { tip: filt ? "The filter's shape: " + M(15).text + " at " + M(5).text + ", resonance " + M(16).text + ". Its kind is chosen under this box" : "The filter is off: choose a kind under this box" });
  numCell(2, M(5), x, ny, 46, "FREQ", c, noF, "FILTER FREQ"); numCell(2, M(16), x + 50, ny, 30, "RES", c, noF, "FILTER RES");
  // the LFO: its wave, its rate, and how far it moves each of four things
  const lx = x + 86, wave = val(M(24)), moving = [25, 26, 27, 28].some((id) => M(id).v > 0.001), noL = moving ? "" : "the LFO moves nothing yet: turn up one of its four amounts";
  const shape = (u) => { const ph2 = (u * 2) % 1; return wave === 1 ? (ph2 < 0.5 ? ph2 * 4 - 1 : 3 - ph2 * 4) : wave === 2 ? 1 - ph2 * 2 : wave === 3 ? (ph2 < 0.5 ? 1 : -1) : wave === 4 ? [0.3, -0.7, 0.8, -0.2, 0.5, -0.9, 0.1, 0.6][Math.floor(u * 8) % 8] : Math.sin(ph2 * 2 * Math.PI); };
  text(lx, top, "LFO", moving ? INK : DIM);
  fillr(lx, py, 46, ph, WELL); curve(lx + 2, py + 4, 42, ph - 8, (u) => shape(u) * 0.9, moving ? c : GREY);
  hit(lx, py, 46, ph, { tip: "The LFO's wave, " + LFOW[wave] + ", at " + M(23).text + ". It begins afresh with each note" + (moving ? "" : ". It moves nothing yet: turn up one of its four amounts") });
  button(lx + 50, py, 78, 11, LFOW[wave], false, { tip: "The LFO's wave: " + LFOW[wave] + ". Click to choose another",
    click: () => openMenu(lx + 50 + ox, py + 12, "LFO WAVE", LFOW.map((nm, i) => ({ label: nm, on: i === wave, pick: () => { setPar(2, M(24), i / 4); say("LFO WAVE " + nm + "."); } }))) }, c);
  numCell(2, M(23), lx + 50, py + 16, 78, "RATE", c, noL);
  [[25, "LEVEL"], [26, "PITCH"], [27, "PAN"], [28, "FILTER"]].forEach(([id, l], i) => numCell(2, M(id), lx + i * 32, ny, 31, l, c, id === 28 && !filt ? "the filter is off" : ""));
  // the pitch envelope: where the note's pitch begins, and how long it takes to come home
  const px = x + 218, amt = M(29).v * 2 - 1, tau = 0.005 * Math.pow(1000, M(30).v), noP = Math.abs(amt) < 0.002 ? "the pitch envelope's amount is at nothing" : "";
  text(px, top, "PITCH ENV", noP ? DIM : INK);
  fillr(px, py, 80, ph, WELL); rect(px, py + (ph >> 1), 80, 1, GREY);
  if (!noP) curve(px, py + 2, 80, ph - 4, (u) => amt * Math.exp(-u / tau), c);
  hit(px, py, 80, ph, { tip: noP ? "The pitch envelope is at nothing: the note begins at its own pitch. Turn AMOUNT to begin it above or below" : "The pitch envelope: the note begins " + M(29).text + " off its pitch and comes home over " + M(30).text + ". The picture is the first second" });
  numCell(2, M(29), px, ny, 40, "AMOUNT", c, "", "PITCH ENV AMOUNT"); numCell(2, M(30), px + 42, ny, 38, "DECAY", c, noP, "PITCH ENV DECAY");
}
// ---------------------------------------------------------------- a sampler's sound, as a thing of its own (docs/M0-AUDIT.md 88)
// The sound the chosen sampler holds can be found in the browser, trimmed to its start and end, made as loud as can
// be, carried onto an audio track's clip, and carried into a folder of your own samples to be kept there as a file.
// A sound changed is the project's own from then on: the file it came from is never touched.
const soundAsks = new Map();                            // answers awaited from the engine in this page: a number -> what to do with the sound
let soundAskN = 0;
function curSound(t = sel.t) {                          // { t, slot, path, name } of the chosen sampler's sound, or null
  const T = model && model.tracks[t];
  if (!T || !T.devices || (!smpLike(T) && T.type !== 2)) return null;
  if (T.type === 0) { const slot = poolSlot(t), path = poolOf(T)[slot]; return path ? { t, slot, path, name: soundName(CAT, path) } : null; }      // an ELASTICAT: the one of its sixteen its SAMPLE value names
  const slot = T.type === 2 ? curSlot(t) : 0, d = T.type === 2 ? T.devices.find((q) => (q.role === "pad" || q.role === "layer") && q.at === slot) : find(T.devices, "src");
  return d && d.path && d.type !== 22 ? { t, slot, path: d.path, name: soundName(CAT, d.path) } : null;
}
async function soundWav(q) {                            // the sound as a WAV file's bytes, or null where it cannot be had
  if (q.zone && !engine) { const z = await zoneData(q.path), ch = z && z.ch === 2 ? 2 : 1; return z ? wavFloat(z.data.slice(0, z.n * ch), z.rate || 44100, ch) : null; }    // a ZONES' sound, kept here by its name
  const mine = q.zone ? null : userSamples.get(q.t + ":" + q.slot);
  if (mine) return wavFloat(new Float32Array(mine.data), 44100, mine.ch);
  if (engine) { try { const res = await fetch("./sound/" + q.t + "/" + q.slot, { cache: "no-store" }); return res.ok ? new Uint8Array(await res.arrayBuffer()) : null; } catch { return null; } }
  const got = await new Promise((done) => { const ask = ++soundAskN; soundAsks.set(ask, done); node.port.postMessage({ sound: { t: q.t, slot: q.slot, ask } }); setTimeout(() => { if (soundAsks.delete(ask)) done(null); }, 4000); });
  return got && got.data && got.data.length >= 2 ? wavFloat(got.data, 44100, got.ch) : null;
}
const ownSounds = () => { const seen = new Set(), out = []; if (model) for (const r of refsOf(model)) if (/^(page|proj):/.test(r.ref) && !seen.has(r.ref)) { seen.add(r.ref); out.push(r); } return out; };      // the sounds the open project keeps itself, each once
function soundFind(q) {                                 // the browser opened where the sound lies, with it chosen
  const show = (place, folder, label) => { ui.bopen = true; browseTo("SAMPLES"); browPlace(place); if (place) bpath[place] = folder; browFindNone(); bfilt.SAMPLES = { dev: "", tag: "", stars: 0 }; browSeek("sample" + label); keep();
    say(label + " IS IN " + LIBS[place].name + (folder ? ", IN " + folder.toUpperCase() : "") + "."); };
  if (q.path.startsWith("builtin:")) return show(0, "", q.name);
  for (const p of [0, 1]) {
    const root = (libCache.get(p + ":") || {}).dir;
    if (root && q.path.startsWith(root + "/")) { const rel = q.path.slice(root.length + 1), cut = rel.lastIndexOf("/"); return show(p + 1, cut < 0 ? "" : rel.slice(0, cut), rel.slice(cut + 1).replace(/\.[^.]+$/, "").toUpperCase()); }
  }
  if (/^(page|proj):/.test(q.path)) { show(3, "@", q.name); return say(q.name + " IS KEPT WITH THIS PROJECT: A FILE LOADED FROM THIS COMPUTER, A RECORDING, OR A SOUND THAT WAS CHANGED. SHOWN IN SAMPLES, PROJECTS, THIS PROJECT."); }
  say(q.name + " IS NOT IN A LIBRARY THE BROWSER SHOWS.");
}
function soundEdit(q, what) {
  send("w_sedit", q.t, q.slot, what); resyncSoon();
  say(what ? "MAKING " + q.name + " AS LOUD AS IT CAN BE. THE NEW SOUND IS THE PROJECT'S OWN; UNDO BRINGS BACK THE OLD." : "TRIMMING " + q.name + (tr(q.t).type === 0 ? " TO ITS RANGE" : " TO ITS START AND END") + ". THE NEW SOUND IS THE PROJECT'S OWN; UNDO BRINGS BACK THE OLD.");
}
function soundMenu(q) {
  openMenu(mouse.x, mouse.y, q.name, [
    { label: "FIND IN BROWSER", tip: "Open the browser at the folder this sound's file lies in, with it chosen", pick: () => soundFind(q) },
    { label: tr(q.t).type === 0 ? "TRIM TO RANGE" : "TRIM TO START AND END", tip: (tr(q.t).type === 0 ? "Cut away what lies outside the range, the box in the picture: the sound is then just the range, and the loop stays where it was in it." : "Cut away what lies before its start and after its end: the sound is then just the part that plays.") + " The new sound is kept with the project; the file it came from is not touched. Undo brings back the old", pick: () => soundEdit(q, 0) },
    { label: "NORMALIZE", tip: "Make it as loud as it can be without clipping: its loudest moment at full level. The new sound is kept with the project; the file it came from is not touched. Undo brings back the old", pick: () => soundEdit(q, 1) }]);
}
// The sound carried out of its sampler and let go: over an audio track, into the clip under the pointer (or its
// chosen clip); over the browser showing your own samples, into the folder shown, or the folder under the pointer.
async function soundDrop(q, t) {
  if (mouse.x < BWID) {
    if (!LIBS[1].has) return say("THERE IS NO LIBRARY OF YOUR OWN SAMPLES TO KEEP IT IN: THAT IS ON THE MOVE, OR ON A COMPUTER THAT RUNS THE ENGINE.");
    if (bcat !== "SAMPLES" || bplace !== 1) return say("OPEN SAMPLES > MY SAMPLES IN THE BROWSER, AT THE FOLDER IT SHOULD GO IN, AND CARRY IT THERE. ONLY YOUR OWN SAMPLES CAN BE WRITTEN TO.");
    return libSave(q, bfolderOver != null ? bfolderOver : bpath[1]);
  }
  if (t < 0 || tr(t).type !== 3) return say("LET " + q.name + " GO ON AN AUDIO TRACK'S CLIP, OR IN MY SAMPLES IN THE BROWSER.");
  const spot = audioSpot(t);                             // (a slot, an item, a place on the timeline: 565)
  if (!spot) return say(arrange ? WRITING_WHY.toUpperCase() + "." : "THAT SLOT OF " + trackName(t) + " IS BEING RECORDED INTO: NOTHING IS PUT IN IT.");
  if (engine && !/^(page|proj|builtin):/.test(q.path)) return void audioInto(t, spot, q.name, (at) => send("w_padfile", t, at, q.path), q.path);      // a file on the engine's own computer: the clip points at it where it is
  const forProj = proj, wav = await soundWav(q);
  if (forProj !== proj) return otherSaid();
  if (!wav) return say("COULD NOT GET " + q.name + " OUT OF ITS SAMPLER.");
  try {
    const buf = await decodeSound(wav.buffer.slice(wav.byteOffset, wav.byteOffset + wav.byteLength));
    if (forProj !== proj) return otherSaid();
    audioInto(t, spot, q.name, (at) => {
      keepFile(t, at, { t, slot: at, name: q.name, data: buf.data.slice(), ch: buf.ch });
      keepSamples(); keepSoon();
      send("w_sample", t, at, buf.data, q.name, buf.ch);
    });
  } catch { say("COULD NOT READ " + q.name + "."); }
}
// ---- your own samples on the engine's host, written to: a sound kept as a file, a folder made, a name changed.
// The host does these (POST), only inside that library, and never writes over or takes away anything.
async function libPost(what, rel, body) {
  try { const r = await fetch(libBase + "/lib" + what + "/0/" + enc(rel), { method: "POST", body: new Blob([body || ""], { type: "text/plain" }), signal: AbortSignal.timeout(20000) }); return r.status; } catch { return 0; }
}
const libFresh = () => { for (const k of [...libCache.keys()]) if (k.startsWith("0:")) libCache.delete(k); };
const libWhy = (st) => (st === 409 ? "THERE IS ONE OF THAT NAME ALREADY." : st === 0 || st === 404 || st === 405 ? libWhere().toUpperCase() + " DID NOT ANSWER, OR ITS ENGINE IS AN OLDER ONE THAT CANNOT WRITE." : "THAT NAME CANNOT BE USED THERE.");
const fileName = (s) => String(s).replace(/[\/\\:*?"<>|]/g, " ").replace(/[^ -~]/g, "").replace(/\s+/g, " ").trim().replace(/^\.+|\.+$/g, "").slice(0, 60);
async function libSave(q, folder) {
  say("KEEPING " + q.name + " IN MY SAMPLES...");
  const forProj = proj, wav = await soundWav(q), base = fileName(q.name) || "SOUND";
  if (forProj !== proj) return otherSaid("NOTHING WAS KEPT");
  if (!wav) return say("COULD NOT GET " + q.name + " OUT OF ITS SAMPLER" + (engine ? ": ONLY A WAV FILE CAN BE COPIED FROM THERE." : "."));
  for (let n = 1; n <= 20; n++) {
    const file = base + (n > 1 ? " " + n : "") + ".wav", st = await libPost("put", (folder ? folder + "/" : "") + file, wav);
    if (st === 409) continue;
    if (st !== 200) return say("COULD NOT KEEP " + q.name + ": " + libWhy(st));
    libFresh(); ui.bopen = true; bpath[1] = folder; browSeek("sample" + file.replace(/\.wav$/, "").toUpperCase());
    return say("KEPT AS " + file.toUpperCase() + " IN MY SAMPLES" + (folder ? ", IN " + folder.toUpperCase() : "") + ". THE SAMPLER STILL PLAYS ITS OWN COPY.");
  }
  say("COULD NOT KEEP " + q.name + ": TWENTY OF THAT NAME ARE THERE ALREADY.");
}
function libFolderAsk(folder) {
  rename(sel.t, ...spotAt(), { save: "lib", what: "NEW FOLDER", def: "New Folder", raw: true, max: 40, ask: async (name) => {
    name = fileName(name);
    if (!name) return say("A FOLDER NEEDS A NAME.");
    const st = await libPost("mk", (folder ? folder + "/" : "") + name);
    if (st !== 200) return say("COULD NOT MAKE THE FOLDER " + name.toUpperCase() + ": " + libWhy(st));
    libFresh(); say("MADE THE FOLDER " + name.toUpperCase() + " IN MY SAMPLES" + (folder ? ", IN " + folder.toUpperCase() : "") + ".");
  } });
}
function libRenameAsk(rel, isFolder) {
  const cut = rel.lastIndexOf("/"), old = rel.slice(cut + 1), ext = isFolder ? "" : (old.match(/\.[^.]+$/) || [""])[0], stem = old.slice(0, old.length - ext.length);
  rename(sel.t, ...spotAt(), { save: "lib", what: isFolder ? "FOLDER" : "SAMPLE", def: stem, raw: true, max: 40, ask: async (name) => {
    name = fileName(name);
    if (!name || name === stem) return;
    const st = await libPost("mv", rel, name + ext);
    if (st !== 200) return say("COULD NOT RENAME " + stem.toUpperCase() + ": " + libWhy(st));
    libFresh();
    if (!isFolder) { const from = "lib:0:" + rel, to = "lib:0:" + rel.slice(0, cut + 1) + name + ext, M = marks(); if (M[from]) { M[to] = M[from]; delete M[from]; keepLibrary(); } browSeek("sample" + name.toUpperCase()); }
    say((isFolder ? "THE FOLDER " : "") + stem.toUpperCase() + " IS NOW " + name.toUpperCase() + ". A PROJECT THAT PLAYED IT UNDER ITS OLD NAME WILL NOT FIND IT.");
  } });
}
function libMenu(rel, isFolder, label) {                  // a right-click in your own samples: on a folder, on a sample (after its own list), or on the list itself
  const here = bpath[1];
  return [...(rel ? [{ label: "RENAME...", tip: "Give " + label + " another name where it lies. A project that plays it under its old name will not find it afterwards", pick: () => setTimeout(() => libRenameAsk(rel, isFolder), 0) }] : []),
    { label: "NEW FOLDER HERE...", tip: "Make a folder in " + (here ? here.toUpperCase() : "MY SAMPLES") + ", the folder shown", pick: () => setTimeout(() => libFolderAsk(here), 0) }];
}
function drawSmpFx(M, x, y) {
  const c = tcol(sel.t), kind = Math.max(0, Math.min(SFX.length - 1, val(M(20)))), K = SFX[kind], a = M(21).v, b = M(22).v, w = 82, py = y + 30, ph = 62, TAU = 2 * Math.PI, ox = OX;
  section(x, y, w, "FX", ACC.dev);
  const over = button(x, y + 12, w, 13, K[0], kind > 0, { tip: (kind ? K[3] : "The sampler's own effect: none chosen") + ". Click to choose" + (lockStep >= 0 ? ": with step " + (lockStep + 1) + " chosen, the kind is locked on that step" : " another. A step can lock which effect its note has"),
    click: () => openMenu(x + ox, y + 26, "FX", SFX.map((q, i) => ({ label: q[0], on: i === kind, tip: q[3], pick: () => { setPar(2, M(20), i / (SFX.length - 1)); say("FX " + q[0] + (lockStep >= 0 ? " ON STEP " + (lockStep + 1) + "." : ".")); } }))) }, c);
  if (M(20).lock === 2) rect(x + w - 6, y + 14, 4, 4, over ? INK : PAPER);      // locked on the chosen step
  fillr(x, py, w, ph, WELL);
  const noise = (u) => { const s = Math.sin(u * 9173.13) * 43758.5453; return (s - Math.floor(s)) * 2 - 1; };
  const pic = [(u) => 0,
    (u) => Math.sin(TAU * 9 * u) * Math.exp(-u * 7 / (1 + a * a * 7)),
    (u) => { const L = 0.06 + b * 0.3, q = a * 0.6 + (u % L); return Math.sin(TAU * 7 * q) * (0.25 + q * 0.9); },
    (u) => { const t2 = 0.03 + b * 0.5; return Math.sin(TAU * (5 * u + (a * 2 - 1) * 9 * t2 * (1 - Math.exp(-u / t2)))) * 0.85; },
    (u) => Math.sin(TAU * 9 * u) * (0.3 + a * 0.7 * Math.exp(-u / (0.02 + b * 0.3))),
    (u) => { const n = 64 - a * 56, lv = 1 + (1 - b) * 7; return Math.round(Math.sin(TAU * 3 * Math.floor(u * n) / n) * lv) / lv * 0.85; },
    (u) => Math.sin(TAU * (5 * u + a * 1.2 * Math.sin(TAU * u * (2 + b * 12)))) * 0.85,
    (u) => Math.sin(TAU * 5 * u) * (1 - a + a * Math.sin(TAU * u * (3 + b * 22))) * 0.85,
    (u) => 0.35 * Math.sin(TAU * 12 * u) + a * 0.6 * Math.sin(TAU * u * (1 + b * 3)),
    (u) => 0.45 * Math.sin(TAU * 6 * u) + a * 0.5 * noise(Math.floor(u * (16 + b * 66)))][kind];
  if (kind) curve(x + 2, py + 4, w - 4, ph - 8, pic, c); else rect(x + 2, py + (ph >> 1), w - 4, 1, GREY);
  hit(x, py, w, ph, { tip: kind ? K[3] : "No effect is chosen. Click the name over this picture to choose one" });
  const idle = kind ? "" : "no effect is chosen";
  knobCell(2, M(21), x, y + 98, K[1], 40, idle, 13, kind ? K[0] + " " + K[1] : ""); knobCell(2, M(22), x + 42, y + 98, K[2], 40, idle, 13, kind ? K[0] + " " + K[2] : "");
}
function drawSampler(x, y) {
  const M = (i) => par.get(i), c = tcol(sel.t), CW = 58, wx = x + CW + 6, w = 362 - CW - 6, h = 44, py = y + 12, wv = S.wave, ax = wx + OX, LC = ACC.clip;
  if (!M(18)) return;
  const key = sel.t + ":" + (tr(sel.t).type === 2 ? curSlot(sel.t) : 0);
  if (wz.key !== key) { wz.key = key; waveWin(0, 1); }  // another sound: the whole of it
  const classic = val(M(8)) === 1, loopOn = val(M(12)) === 1, loop = classic && loopOn, rev = val(M(9)) === 1, filt = val(M(15));
  // the column at the left: how it plays, and under that which way, and whether it goes round
  text(x, y, "MODE", ACC.dev);
  [["1-SHOT", "1-Shot: the sound plays out once, whatever the hand does. Its own knobs are a fade in and a fade out"], ["CLASSIC", "Classic: the sound lasts while the note is held. Its own knobs are an envelope: attack, decay, sustain, release. It can loop"]]
    .forEach(([wd, tip], i) => button(x, y + 12 + i * 15, CW, 13, wd, val(M(8)) === i, { tip: tip + (val(M(8)) === i ? ". Chosen" : ". Click to choose it"), click: () => setPar(2, M(8), i) }, c));
  button(x, y + 46, CW, 13, "REVERSE", rev, { tip: rev ? "It plays backwards, from its end to its start. Click for forwards" : "Reverse: play the sound backwards, from its end to its start", click: () => setPar(2, M(9), rev ? 0 : 1) }, c);
  button(x, y + 61, CW, 13, "LOOP", loopOn, { tip: classic ? (loopOn ? "The loop is on: while a note is held the sound goes round between the loop's two ends, which stand over the picture. Click to switch it off"
    : "Loop: while a note is held, the sound goes round between two places you set. Click to switch it on") : "Loop is for CLASSIC, where the sound lasts as long as the note is held. In 1-SHOT the sound plays out once" + (loopOn ? ": it is switched on, and waits" : ""),
    click: () => setPar(2, M(12), loopOn ? 0 : 1) }, classic ? LC : GREY);
  if (M(19)) { const snap = val(M(19)) === 1; button(x, y + 76, CW, 13, "SNAP", snap, { tip: snap ? "Snap is on: the start, the end and the loop's ends are each played from the nearest place where the sound comes up through nothing, so none of them clicks. Click to switch it off"
    : "Snap: play the start, the end and the loop's ends from the nearest place where the sound crosses nothing (within 23 milliseconds), so that none of them clicks. Click to switch it on", click: () => setPar(2, M(19), snap ? 0 : 1) }, c); }
  const more = !!M(30), ctl = more && smpTab === 1;      // (an engine from before the effect has neither the second face nor the effect's box)
  section(wx, y, w, more ? "" : "SAMPLE", ACC.dev, 78);
  if (more) {
    [["SAMPLE", "The sound itself: its start, its end and its loop"], ["CONTROLS", "The filter's shape, the LFO and the pitch envelope"]].forEach(([wd, tip], i) =>
      button(wx + i * 64, y - 1, 62, 11, wd, smpTab === i, { tip: tip + (smpTab === i ? ". Shown" : ". Click to show it"), click: () => { smpTab = i; say("SAMPLER " + wd + "."); } }, ACC.dev));
    drawSmpFx(M, x + 376, y);
    inkTo(ACC.dev);
  }
  const snd = curSound();
  if (snd) {                                            // the sound itself, by name: carried from here, and its list on a right-click
    const cx0 = wx + (more ? 132 : 50), nm = fitw(snd.name, w - (more ? 132 : 50) - 14), cw2 = tw(nm) + 14;
    const ov = hit(cx0, y - 1, cw2, 11, { tip: "The sound, " + snd.name + ". Drag it onto an audio track's clip to play it there, or into MY SAMPLES in the browser to keep it as a file in the folder shown. Right-click to find it in the browser, trim it to its start and end, or normalize it",
      cursor: "grab", drag: () => { carryUp({ label: snd.name, sound: snd }); }, end: () => { carryLetGo(); }, drop: (t) => soundDrop(snd, t), menu: () => soundMenu(snd) });
    fillr(cx0, y - 1, cw2, 11, ov ? GREY : OFF); icon(cx0 + 2, y + 1, "bars", ov ? INK : c); text(cx0 + 12, y + 1, nm, ov ? INK : DIM);
  }
  if (ctl) drawSmpControls(M, wx, y, w);
  else {
  const zw = wz.b - wz.a, X = (v) => Math.round((v - wz.a) / zw * (w - 1)), near = (v) => v >= wz.a - 1e-6 && v <= wz.b + 1e-6;
  const st = M(0).v, en = Math.max(st, M(1).v), ls = st + M(13).v * (en - st), le = st + M(14).v * (en - st);
  for (let i = 0; i < w; i++) {
    const u = wz.a + i / (w - 1) * zw, bh = Math.max(1, Math.round(wv[4 + Math.min(127, Math.floor(i * 128 / w))] / 255 * (h - 2)));
    rect(wx + i, py + ((h - bh) >> 1), 1, bh, u >= st && u <= en ? FG : GREY);
  }
  if (zw < 0.999) {                                     // drawn in close: where the stretch shown lies in the whole sound, along the bottom
    rect(wx, py + h + 2, w, 1, GREY); rect(wx + Math.round(wz.a * (w - 1)), py + h + 1, Math.max(2, Math.round(zw * (w - 1))), 3, c);
  }
  if (near(st)) { rect(wx + X(st), py, 1, h, c); rect(wx + X(st), py + h - 4, 5, 4, c); }
  if (near(en)) { rect(wx + X(en), py, 1, h, c); rect(wx + X(en) - 4, py + h - 4, 5, 4, c); }
  if (loop) {                                           // the loop: a bar over the part that goes round, a flag at each of its ends
    const a2 = Math.max(0, X(ls)), b2 = Math.min(w - 1, X(le));
    if (b2 > a2) rect(wx + a2, py - 2, b2 - a2 + 1, 2, LC);
    if (near(ls)) { rect(wx + X(ls), py - 2, 1, h + 2, LC); rect(wx + X(ls), py - 2, 5, 5, LC); }
    if (near(le)) { rect(wx + X(le), py - 2, 1, h + 2, LC); rect(wx + X(le) - 4, py - 2, 5, 5, LC); }
  }
  const frames = wv[0] | wv[1] << 8 | wv[2] << 16 | wv[3] << 24, secs = frames / 44100 * (en - st) / Math.pow(2, (M(2).v * 48 - 24) / 12);
  if (!classic && secs > 0) {                           // played out: the slopes it comes in and goes out by, as far along as each lasts
    const ms = (p) => p.v < 0.001 ? 0 : Math.pow(4000, p.v) / 1000, fi = Math.min(1, ms(M(17)) / secs) * (en - st), fo = Math.min(en - st - fi, ms(M(18)) / secs * (en - st));      // they do not cross: the fade in comes first, the fade out has what is left
    const slope = (u0, u1, up) => { const x0 = Math.max(0, X(u0)), x1 = Math.min(w - 1, X(u1)); for (let k = x0; k <= x1; k++) { const f = x1 > x0 ? (k - X(u0)) / (X(u1) - X(u0)) : 1; rect(wx + k, py + Math.round((up ? 1 - f : f) * (h - 1)), 1, 1, INK); } };
    if (fi > 0) slope(rev ? en - fi : st, rev ? en : st + fi, !rev);
    if (fo > 0) slope(rev ? st : en - fo, rev ? st + fo : en, rev);
  }
  const at = S.live ? S.live[0] : -1;                  // where its newest note is reading the sound, as the engine says: in every mode, round the loop, backwards
  if (at >= 0 && near(at)) rect(wx + X(at), py, 1, h, INK);
  // the picture itself: up and down for how close, sideways to move along
  hit(wx, py - 2, w, h + 2, { tip: "The sound, " + (zw < 0.999 ? "drawn in close: " + Math.round(zw * 100) + " percent of it shows" : "whole") + ". Drag up to look closer and down to draw back; drag sideways to move along it. Double-click for the whole of it again. The lit part is what plays. Right-click to find the sound in the browser, trim it or normalize it",
    cursor: "move", start: (p0) => ({ a: wz.a, wd: wz.b - wz.a, u: Math.max(0, Math.min(1, (p0.x - ax) / w)) }),
    drag: (d, s0) => { const wd = Math.max(0.002, Math.min(1, s0.wd * Math.exp(d.dy * 0.02))), a0 = s0.a + s0.u * s0.wd - s0.u * wd - d.dx / w * wd; waveWin(a0, a0 + wd); },
    dbl: () => waveWin(0, 1), ...(snd ? { menu: () => soundMenu(snd) } : {}) });
  // its two ends, and the loop's: each dragged where it stands (with a step chosen for locks, the lock is that step's)
  const lockTip = (p) => lockStep >= 0 ? (p.lock === 2 ? ". Locked on step " : ". Drag to lock it on step ") + (lockStep + 1) : ". Drag it";
  // (while a source is being mapped the drag gives the point to the source, as far as it is dragged; one a macro holds is the macro's)
  const grab1 = (v, y0, hh, tip, get, put, p, nm, k = 1) => {
    if (!near(v)) return;
    const cl = claimed(2, p, wx + X(v) - 3, y0, 7, hh, nm, (d) => d.dx / (w - 1) * zw * k);
    if (!cl) hit(wx + X(v) - 3, y0, 7, hh, { tip, cursor: "ew-resize", start: get, drag: (d, v0) => put(v0 + d.dx / (w - 1) * zw) });
  };
  const reach = (p, y0, at) => { const bd = bandOf(2, p); if (!bd) return; const a = Math.max(0, Math.min(w - 1, X(at(clamp(bd.lo))))), b = Math.max(0, Math.min(w - 1, X(at(clamp(bd.hi))))); rect(wx + a, y0, b - a + 1, 2, bd.c); };
  reach(M(0), py + h - 2, (u) => u); reach(M(1), py + h - 2, (u) => u);      // how far a source moves a point: a line along the picture's foot, the loop's along its head
  if (loop) { reach(M(13), py - 5, (u) => st + u * (en - st)); reach(M(14), py - 5, (u) => st + u * (en - st)); }
  grab1(st, py + 12, h - 12, "Start " + M(0).text + ": where in the sound it begins" + lockTip(M(0)), () => M(0).v, (v) => setPar(2, M(0), Math.min(v, M(1).v - 0.002)), M(0), "START");
  grab1(en, py + 12, h - 12, "End " + M(1).text + ": where in the sound it stops" + lockTip(M(1)), () => M(1).v, (v) => setPar(2, M(1), Math.max(v, M(0).v + 0.002)), M(1), "END");
  if (loop && en - st > 0.001) {
    grab1(ls, py - 2, 14, "Loop start " + M(13).text + ", a place between the start and the end" + lockTip(M(13)), () => st + M(13).v * (en - st), (v) => setPar(2, M(13), Math.min((v - st) / (en - st), M(14).v - 0.005)), M(13), "LOOP START", 1 / (en - st));
    grab1(le, py - 2, 14, "Loop end " + M(14).text + ", a place between the start and the end" + lockTip(M(14)), () => st + M(14).v * (en - st), (v) => setPar(2, M(14), Math.max((v - st) / (en - st), M(13).v + 0.005)), M(14), "LOOP END", 1 / (en - st));
  }
  // .. and each as a number under the picture, in its marker's colour: dragged up and down (docs/M0-AUDIT.md 74)
  const num = (i, p, label, col, tip, put) => {
    const fx = wx + i * 76, cl = claimed(2, p, fx, y + 61, 70, 17, label), hb = heldBy(2, p), bd = bandOf(2, p), vt = bd && bd.mine ? bd.words : p.text;
    const over = cl ? cl.over : hit(fx, y + 61, 70, 17, { tip: tip + lockTip(p).replace("Drag it", "Drag up or right for more, down or left for less"), cursor: "ns-resize", start: () => p.v, drag: (d, v0) => put(v0 + upOf(d) / 300) });
    text(fx, y + 61, label, bd && bd.mine ? bd.c : over ? INK : DIM); text(fx, y + 70, vt, hb >= 0 ? MACC : bd && bd.mine ? bd.c : p.lock === 2 ? INK : col);
    if (hb >= 0) text(fx + tw(vt) + 4, y + 70, String(hb + 1), MACC);       // a macro's: its colour and its number
    if (bd) rect(fx, y + 78, tw(vt), 1, bd.c);          // something moves it: a line of that source's colour
    else if (over) rect(fx, y + 78, tw(p.text), 1, INK);
  };
  num(0, M(0), "START", c, "Start " + M(0).text + ": where in the sound it begins", (v) => setPar(2, M(0), Math.min(v, M(1).v - 0.002)));
  num(1, M(1), "END", c, "End " + M(1).text + ": where in the sound it stops", (v) => setPar(2, M(1), Math.max(v, M(0).v + 0.002)));
  num(2, M(13), "LOOP START", loop ? LC : GREY, "Loop start " + M(13).text + ", a place between the start and the end" + (loop ? "" : ". The loop is off"), (v) => setPar(2, M(13), Math.min(v, M(14).v - 0.005)));
  num(3, M(14), "LOOP END", loop ? LC : GREY, "Loop end " + M(14).text + ", a place between the start and the end" + (loop ? "" : ". The loop is off"), (v) => setPar(2, M(14), Math.max(v, M(13).v + 0.005)));
  }
  text(wx, y + 85, "FILTER", filt ? INK : DIM);
  choice(wx + 40, y + 83, 124, 2, M(15), ["OFF", "LOW", "HIGH", "BAND"]);
  // the knobs: the tuning, then the mode's own, then the filter's (grey while there is none), then where and how loud
  const noF = filt ? "" : "the filter is off";
  knobCell(2, M(2), x, y + 98, "TUNE");
  if (classic) [[3, "ATTACK"], [4, "DECAY"], [10, "SUS"], [11, "REL"]].forEach(([id, l], i) => knobCell(2, M(id), x + 40 + i * 40, y + 98, l));
  else [[17, "FADE IN"], [18, "FADE OUT"]].forEach(([id, l], i) => knobCell(2, M(id), x + 42 + i * 54, y + 98, l, 52));
  [[5, "CUTOFF", noF], [16, "RES", noF], [6, "PAN", ""], [7, "LEVEL", ""]].forEach(([id, l, idle], i) => knobCell(2, M(id), x + 200 + i * 40, y + 98, l, 38, idle));
}

// ---- a device with no picture of its own yet
// The engine can hold a kind of device this page has never heard of: the catalog names it and lists its values, and
// this panel is made from that list, a knob each. It is a stand-in, and says so, until a picture of the device is drawn.
const plainW = (m) => Math.max(2, Math.ceil(m.size / 3)) * GW + 8;
function drawPlain(x, y, dv, m) {
  const list = [...m.values()], cols = Math.max(2, Math.ceil(list.length / 3));
  list.forEach((p, i) => knobCell(dv, p, x + (i % cols) * GW, y + Math.floor(i / cols) * 38, p.label, GW));
  // (no "plain panel" words on it: what it is, is its title bar's help)
}
// A kit pad's routing (docs/M0-AUDIT.md 16). The picture is the track's chain of effects, left to right, with a
// node before each effect and one past the last: the pad's sound comes in at the bright node and passes what lies to
// the right of it. Under it, the pad's choke group, and what the pad sends to the returns by itself.
function drawPadStrip(x, y, dv, m) {
  const P = (i) => m.get(i), c = tcol(sel.t), t = sel.t;
  if (!P(3)) return;
  const fxn = [4, 5, 10, 11].map((d) => devAt(t, d)).filter(Boolean).map((d) => (CAT.byType.get(d.type) || { name: "?" }).name), n = fxn.length;
  const entry = Math.min(val(P(1)), n), setTo = (p, k) => setPar(dv, p, (k - p.min) / (p.max - p.min)), gw = Math.min(38, Math.floor(132 / (n + 0.6)));
  text(x, y, "ENTERS THE EFFECTS", DIM);
  for (let e = 0; e <= n; e++) {
    const nx = x + e * gw, ny = y + 20, me = e === entry;
    const where = n === 0 ? "nothing: the track has no effects, so the pad goes straight to the mix" : e === n ? "past " + fxn[n - 1] + ": it passes no effect and stays dry, whatever is added later" : "before " + fxn[e];
    const over = hit(nx - 5, ny - 10, Math.min(gw - 2, 20), 22, { tip: "Pad " + (curPad() + 1) + " enters " + where + (me ? ". It does now" : ". Click to send it in here"), click: () => { setTo(P(1), e === n ? P(1).max : e); say("PAD " + (curPad() + 1) + " NOW ENTERS " + where.toUpperCase().split(":")[0] + "."); } });
    if (e < n) { rect(nx + 7, ny + 3, gw - 7, 1, e >= entry ? c : GREY); text(nx + 9, ny - 8, fitw(fxn[e], gw - 9), e >= entry ? INK : GREY); }
    else { rect(nx + 7, ny + 3, 8, 1, c); tri(nx + 15, ny + 1, c); text(nx + 21, ny, "MIX", INK); }
    if (me) fillr(nx, ny, 7, 7, c); else box(nx, ny, 7, 7, over ? c : GREY);
  }
  text(x, y + 32, n === 0 ? "NO EFFECTS YET" : entry === n ? "DRY: PAST THEM ALL" : "BEFORE " + fxn[entry], c);
  text(x, y + 48, "CHOKE", DIM);
  for (let g = 0; g <= 8; g++)
    button(x + g * 13, y + 57, 12, 11, g ? String(g) : "-", val(P(0)) === g, { tip: g ? "Choke group " + g + (val(P(0)) === g ? ": this pad is in it" : "") + ". When a pad of a group sounds, the group's other pads fall silent" : "No choke group: nothing silences this pad",
      click: () => { setTo(P(0), g); say(g ? "PAD " + (curPad() + 1) + " IS IN CHOKE GROUP " + g + "." : "PAD " + (curPad() + 1) + " IS IN NO CHOKE GROUP."); } }, c);
  [2, 3].forEach((id, i) => knobCell(dv, P(id), x + i * 40, y + 76, sendName(P(id).label), 40));
  if (P(4)) knobCell(dv, P(4), x + 84, y + 76, "FX SEND", 46, n === 0 ? "the track has no effects" : entry === n ? "the pad goes past the effects" : "");      // how much of it goes into the effects where it enters; the rest goes past them
}
// The panel registry: a device's picture and width, by the name its type gives in the catalog ("panel"). A type with
// none, or with one this page does not have, gets the plain panel.
const ECF = ["ecdelay", "ecverb", "eclofi", "eccomp", "ecdestroy", "ececho", "ecbhole", "ecchorus", "ecflanger", "ecphaser", "ecdjeq", "ecduck", "ectape", "eccass", "ecmotion", "ecrings", "eclimit"];
const ECF_LAB = [["TIME", "FDBK", "TONE", "MIX"], ["SIZE", "DAMP", "MIX"], ["BITS", "RATE", "MIX"], ["THRSH", "RATIO", "ATK", "REL", "MAKE", "MIX"],
  ["CRUSH", "SRR", "WARB", "DRIVE", "FOLD", "SAT", "TONE", "LEVEL", "MIX"], ["TIME", "OFFS", "FDBK", "MODE", "TONE", "WOBL", "MIX"],
  ["SIZE", "GRAV", "MOD", "LOW", "HIGH", "PRE", "MIX"], ["RATE", "DEPTH", "WIDTH", "TONE", "MIX"], ["RATE", "DEPTH", "FDBK", "TONE", "MIX"],
  ["RATE", "DEPTH", "CNTR", "STAGE", "FDBK", "MIX"], ["LOW", "MID", "HIGH", "X LOW", "X HI", "MIX"], ["AMT", "SENS", "ATK", "REL", "MIX"],
  ["TIME", "FDBK", "WOW", "FLUT", "SAT", "TONE", "MIX"], ["WOW", "FLUT", "NOISE", "CRKL", "DROP", "TONE", "MIX"], ["WIDTH", "RATE", "TREM", "PAN", "SHAPE", "MIX"],
  ["MODE", "FREQ", "FINE", "FDBK", "TONE", "MIX"], ["GAIN", "CEIL", "REL", "MIX"]];
const ECF_BEATS = [0.125, 1 / 6, 0.25, 1 / 3, 0.375, 0.5, 2 / 3, 0.75, 1, 4 / 3, 1.5, 2, 3, 4, 8, 16];
const ECF_WORD = { 0: [0], 5: [0, 3], 9: [3], 12: [0], 14: [1, 4], 15: [0] };      // which of a machine's values are words: those get a wider place
// the machines laid out as the review's mock-ups have them (docs/mockups/fx): the panel's width, a meter beside the picture,
// a column of settings beside it (its width), and the rows of controls under it
const ECF_LAY = {
  1: { pw: 157, rows: (P) => [[FXK(P(0), "DECAY"), FXK(P(1), "DAMP"), FXK(P(3), "PRE")], [FXK(P(4), "LOCUT"), FXK(P(2), "MIX")]] },
  6: { pw: 214, rows: (P) => [[FXK(P(0), "SIZE"), FXK(P(1), "GRAV"), FXK(P(2), "MOD"), FXK(P(3), "LOW")], [FXK(P(4), "HIGH"), FXK(P(5), "PRE"), FXK(P(7), "CROSS"), FXK(P(6), "MIX")]] },
  8: { pw: 171, rows: (P) => [[P(7) && val(P(7)) && P(8) ? FXV(P(8), "RATE") : FXK(P(0), "RATE"), P(7) ? FXB(P(7), "SYNC", "") : null, FXK(P(1), "DEPTH"), FXK(P(2), "FDBK")], [FXK(P(3), "TONE"), FXK(P(5), "CNTR"), FXK(P(6), "SPREAD"), FXK(P(4), "MIX")]] },
  9: { pw: 214, rows: (P) => [[FXK(P(0), "RATE"), FXK(P(1), "DEPTH"), FXK(P(2), "CNTR"), FXK(P(4), "FDBK")], [P(3) && P(3).max === 3 ? FXBAR(P(3), "STAGES", ["2", "4", "6", "8"], 11) : FXK(P(3), "STAGES"), FXK(P(6), "SPREAD"), FXK(P(5), "MIX")]] },
  11: { pw: 184, meter: 1, rows: (P) => [[FXK(P(0), "AMT"), FXK(P(1), "SENS"), FXK(P(2), "ATK"), FXK(P(3), "REL")], [FXK(P(4), "MIX"), P(5) ? FXL(P(5), "KEY") : null, P(6) ? FXB(P(6), "HEAR", "", ACC.top) : null]] },
  13: { pw: 242, rows: (P) => [[FXK(P(0), "WOW", 29), FXK(P(1), "FLUT", 29), FXK(P(2), "NOISE", 29), P(7) ? FXV(P(7), "HISS", null, 34) : { fw: 34 }, FXK(P(3), "CRKL", 29), FXK(P(4), "DROP", 29), FXK(P(5), "TONE", 29), FXK(P(6), "MIX", 28)]] },
  14: { pw: 232, side: 76, items: (P) => [P(7) && val(P(7)) && P(8) ? ["num", P(8), "RATE"] : ["list", P(1), "RATE"], ["btn", P(7), "FREE"], ["list", P(4), "SHAPE"]],
    rows: (P) => [[FXK(P(0), "WIDTH"), FXK(P(2), "TREM"), FXK(P(3), "PAN"), FXK(P(6), "SPREAD"), FXK(P(5), "MIX")]] },
  15: { pw: 217, side: 64, items: (P) => [["list", P(0), "MODE"], ["btn", P(6), "KEYS"]], rows: (P) => [[FXK(P(1), "FREQ"), FXK(P(2), "FINE"), FXK(P(3), "FDBK"), FXK(P(4), "TONE"), FXK(P(5), "MIX")]] },
  4: { pw: 258, body: (x, y, dv, P, c, t) => ecfDestroy(x, y, dv, P, c, t), rows: () => [] },
  5: { pw: 263, body: (x, y, dv, P, c, t) => ecfEcho(x, y, dv, P, c, t),
    rows: (P) => [[FXV(P(0), "TIME", FX_SKY, 30, false), FXK(P(1), "OFFS", 30), FXK(P(2), "FDBK", 30), FXV(P(3), "MODE", null, 36), FXK(P(4), "TONE", 30), FXK(P(5), "WOBL", 30), FXK(P(6), "MIX", 30),
      P(7) ? FXB(P(7), "FREEZE", "", null, 41) : { fw: 41 }]] },
  12: { pw: 251, body: (x, y, dv, P, c, t) => ecfTape(x, y, dv, P, c, t),
    rows: (P) => [[FXK(P(1), "FDBK", 0, ecfTapeRed(P)), FXK(P(2), "WOW"), FXK(P(3), "FLUT"), FXK(P(4), "SAT"), FXK(P(5), "TONE"), FXK(P(6), "MIX")]] },
  10: { pw: 208, rows: (P) => [[FXK(P(0), "LOW"), FXK(P(1), "MID"), FXK(P(2), "HIGH"), FXK(P(3), "X LOW"), FXK(P(4), "X HI"), FXK(P(5), "MIX")]] },
  16: { pw: 169, meter: 1, rows: (P) => [[FXK(P(0), "GAIN"), FXK(P(1), "CEIL"), FXK(P(2), "REL"), FXK(P(3), "MIX")]] },
};
const ecfCell = (k, i) => (ECF_WORD[k] || []).includes(i) ? 46 : 34, ecfW = (k) => Math.max(150, ECF_LAB[k].reduce((w, _, i) => w + ecfCell(k, i), 0));
