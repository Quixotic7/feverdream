// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let W = 640, H = 400, FW = 640;      // H and the full width in dots; W is the width of the part being drawn, which starts OX from the left
let now = 0;
let hits = [], mouse = { x: -1, y: -1 };
let flash = { text: "", until: 0 };
let grips = [];
let bootS = 2;
let keyRep = false;      // the key in hand is a held key's repeat
let drag = null;      // the press in hand: what it is on, where it began, whether it has moved; null when nothing is pressed
function dragLetGo() { drag = null; }
let gridFocus = false;      // the session's slots were what was last pressed, so Delete means the chosen clip
let SY = 24;      // where the tracks begin under the top bar
let nameSpot = null;
let TOPX = 0;      // where the upper part (clips, arrangement, a large view) begins: the browser's edge, or with it folded and the Info box open, the folded browser's (the owner, 7 December 2026)
let BWID = 0;
let altHeld = false, cmdHeld = false, shiftHeld = false;
// ---------------------------------------------------------------- a phone held upright
// Too narrow for the desk's layout, so its own: the transport, a row of the eight tracks, a row of the chosen track's
// clips (not on CLIPS, whose grid launches them all), then one of four pages chosen along the bottom. The tracks'
// names stand over the grid's columns, which leave room at the right for the scenes, on every page. CLIPS is every track's clips with the mixer under them;
// ARRANGE the timeline; SOUND the chosen track's devices, its clip's steps and something to play it with; NOTES the
// clip editor. There is no browser here: a device's swap list and its add list stand in for it.
let PHONE = false;
function phoneNotes() {                                 // the notes a synth's touch pads play: the key's own, upward from its note in octave 3
  const mask = S.state[15] & 4095 || 4095, out = [];
  for (let p = 48 + (S.state[13] | 0); out.length < 24 && p < 120; p++) if (mask >> (p % 12) & 1) out.push(p);
  return out;
}
function drawPhone() {
  const s = S.state, playing = s[0] > 0, rec = (s[8] & 2) > 0, metro = (s[8] & 4) > 0, t = sel.t, T = tr(t), c = tcol(t), cw = Math.floor((W - 34) / 8), ptab = ui.ptab | 0, top = ptab === 0 ? 40 : 58, tabsY = H - STAT - 22, blink = Math.floor(now / 180) % 2;
  // the transport
  button(2, 2, 24, 16, (cc) => tri(12, 8, playing ? cc : ACC.top), playing, { tip: playing ? "Playing. Tap to stop" : "Play", click: () => send("w_play", playing ? 0 : 1) });
  button(28, 2, 24, 16, (cc) => rect(38, 8, 5, 5, cc), false, { tip: stopTip(), click: stopPress });
  button(54, 2, 24, 16, (cc) => { rect(65, 7, 3, 5, rec ? PAPER : REC); rect(64, 8, 5, 3, rec ? PAPER : REC); }, rec || recOn(), { tip: tr(sel.t).type === 3 ? recTip() : rec ? "Recording what the pads play into the playing clip. Tap to stop recording" : "Record what the pads play into the playing clip", click: recPress }, REC);
  const bpm = s[1].toFixed(0);
  button(82, 2, 34, 16, bpm, false, { tip: "Tempo " + bpm + ". Drag up or right for more, down or left for less", start: () => s[1], drag: (d, v0) => send("w_bpm", Math.round(v0 + upOf(d) / 3)) });
  text(122, 7, arrange && inTime() ? clockOf(secOf((s[9] + s[12]) * 16)) : arrange ? (s[9] + 1) + "." + (Math.floor(s[12] * 4) + 1) : playing ? (s[2] + 1) + "." + (s[3] + 1) + "." + (s[4] + 1) : "1.1.1");
  button(W - 26, 2, 24, 16, (cc) => { for (let i = 0; i < 3; i++) rect(W - 20, 6 + i * 4, 12, 1, cc); }, false, { tip: "Menu: file, edit, metronome, MIDI, help",
    click: () => openMenu(W - 132, 20, "MENU", [{ label: "FILE", pick: () => fileMenu(W - 150) }, { label: "EDIT", pick: () => editMenu(W - 150) },
      { label: "METRONOME", on: metro, pick: () => send("w_metro", metro ? 0 : 1) }, { label: "MIDI", on: midiN > 0, pick: () => setTimeout(() => midiMenu(W - 150, 20), 0) },
      ...(engine && engine.host === "move" ? [fm1Item(s), fm1HereItem()] : []),
      { label: "RETURNS AND MASTER", on: showMaster, pick: () => { if (showMaster) select(sel.t, sel.c); else selectStrip(2); ui.ptab = 2; rackToStart(); if (arrange) setArrange(false); } },
      { label: "HELP", pick: () => helpMenu(W - 150) }]) });
  rect(0, 19, W, 1, LINE);
  const bank = showMaster && strip >= 0, LO = bank ? sxT(strip) : t, LC = bank ? sselOf(strip) : sel.c, LT = tr(LO), lc = bank ? SCOL[strip] : c;     // (RETURNS AND MASTER on: every view's columns are A, B, MASTER, then five empty, as the Move's second bank: 279)
  for (let k = 0; k < 8 && bank; k++) {                 // the returns and the master: chosen by a tap, the track's column menu on a right-click
    const x = k * cw;
    if (k > 2) { fillr(x + 1, 21, cw - 2, 16, OFF); continue; }
    const me = k === strip;
    hit(x, 20, cw, 18, { tip: SNAME[k] + (me ? ", chosen" : ". Tap to choose it"), click: () => { selectStrip(k); say(SNAME[k] + ". ITS DEVICES AND ITS CLIPS ARE BELOW."); }, menu: () => trackMenu(sxT(k)) });
    fillr(x + 1, 21, cw - 2, 16, me ? SCOL[k] : fade(SCOL[k], 0.45));
    if (me) box(x, 20, cw, 18, INK);
    ntext(x + 3, 26, k === 2 ? "MASTER" : "AB"[k], PAPER, cw - 4);
  }
  for (let k = 0; k < 8 && !bank; k++) {                // the tracks
    const x = k * cw, K = tr(k), me = k === t && !showMaster, name = names[k] || "";
    hit(x, 20, cw, 18, { tip: "Track " + (k + 1) + " " + name, click: () => select(k, K.clip >= 0 ? K.clip : k === t ? sel.c : 0), dbl: () => rename(k, Math.min(x, W - 88), 21), menu: () => trackMenu(k) });
    fillr(x + 1, 21, cw - 2, 16, me ? tcol(k) : fade(tcol(k), 0.45));
    if (me) box(x, 20, cw, 18, INK);
    ntext(x + 3, 26, (k + 1) + name, PAPER, cw - 4);
  }
  const pick = (k) => (bank ? selectStrip(strip, k) : select(t, k));
  for (let k = 0; k < 8 && ptab !== 0; k++) {           // the chosen track's clips (a return's or the master's, in that bank): tap to choose, tap the chosen one to play or stop it
    const x = k * cw, T = LT, t = LO, c = lc, used = T.used >> k & 1, on = T.clip === k, cue = T.queued === k, me = LC === k, lit = on || (cue && blink);
    hit(x, 38, cw, 18, { tip: (used ? clipName(t, k) : "Empty slot") + (me ? (used ? ", chosen. Tap again to " + (on ? "stop" : "play") + " it" : ", chosen") : ". Tap to choose it"),
      click: () => { if (me && used) pressOf(t, k).click(); else pick(k); }, start: () => { if (me && used) pressOf(t, k).start(); }, end: () => { if (me && used) send("w_press", t, k, 1); }, dbl: () => { pick(k); ui.ptab = 3; if (arrange) setArrange(false); }, menu: () => clipMenu(t, k) });
    if (lit) fillr(x + 1, 39, cw - 2, 16, c); else if (used) box(x + 1, 39, cw - 2, 16, fade(c, 0.6));
    if (me) box(x, 38, cw, 18, INK);
    if (used) { if (on) rect(x + 4, 44, 5, 5, PAPER); else tri(x + 4, 44, lit ? PAPER : c); ntext(x + 12, 44, String(t < 0 ? sclipName(strip, k) : slotName(t, k) || k + 1), lit ? PAPER : INK, cw - 14); }
    else text(x + (cw >> 1) - 2, 44, "+", GREY);
  }
  rect(0, top - 2, W, 1, LINE);
  footAt(tabsY); stepsPads(kit);
  if (ptab === 0) { lowerAt(H); phoneClips(top, tabsY); }
  else if (ptab === 1) { lowerAt(tabsY); drawArrange(); }
  else if (ptab === 2) {
    lowerAt(top - 2, top, top + 170);
    drawBar();
    if (!showMaster) { phoneSteps(STRIPY + 3); const bh = phoneBend(STRIPY + 46, tabsY - STRIPY - 48); phoneKeys(STRIPY + 46 + bh, tabsY - STRIPY - 48 - bh); }
    else if (bank) phoneSteps(STRIPY + 3);              // (a return's steps, by the track's step code on its address; no keys: it plays no notes, 279)
  } else { lowerAt(top - 2, top); inkTo(GREY); drawClip(); inkTo(INK); }
  drawEdit();
  rect(0, tabsY, W, 1, LINE);
  ["CLIPS", "ARRANGE", "SOUND", "NOTES"].forEach((nm, i) => button(i * (W >> 2) + 1, tabsY + 2, (W >> 2) - 2, 18, nm, ptab === i, {
    tip: ["Every track's clips, and the mixer", "The clips along a timeline, which then plays", "The chosen track's devices, steps and pads", "The chosen clip's notes"][i],
    click: () => { ui.ptab = i; if ((i === 1) !== arrange) setArrange(i === 1); } }, [ACC.top, ACC.top, ACC.dev, ACC.clip][i]));
}
function phoneClips(y0, y1) {                           // every track's clips in a grid, the scenes down the right, the mixer under them
  const cw = Math.floor((W - 34) / 8), rh = 20, blink = Math.floor(now / 180) % 2, my = y0 + 8 * rh + 6, mh = y1 - my - 20, bank = showMaster && strip >= 0;
  for (let col = 0; col < 8; col++) {
    if (bank) { if (col < 3) phoneStripCol(col, col * cw, cw, y0, rh, my, mh, y1, blink); continue; }      // (the returns and the master in the first three columns, the rest empty: 279)
    const t = col, T = tr(t), c = tcol(t), x = t * cw;
    for (let k = 0; k < 8; k++) {
      const y = y0 + k * rh, used = T.used >> k & 1, on = T.clip === k, cue = T.queued === k, me = sel.t === t && sel.c === k, lit = on || (cue && blink);
      hit(x, y, cw, rh, { tip: (used ? clipName(t, k) + " of " + (names[t] || "") : "Empty slot") + (me && used ? ", chosen. Tap again to " + (on ? "stop" : "play") + " it" : ". Tap to choose it"),
        click: () => { if (me && used) pressOf(t, k).click(); else select(t, k); }, start: () => { if (me && used) pressOf(t, k).start(); }, end: () => { if (me && used) send("w_press", t, k, 1); }, menu: () => clipMenu(t, k) });
      fillr(x + 1, y + 1, cw - 2, rh - 2, used ? (lit ? c : fade(c, 0.68)) : OFF);       // a clip is a block of its track's colour; an empty slot a dark one
      if (on && used) box(x + 1, y + 1, cw - 2, rh - 2, INK);
      if (me) { box(x, y, cw, rh, INK); box(x + 1, y + 1, cw - 2, rh - 2, INK); }
      if (used) ntext(x + 3, y + 7, String(slotName(t, k) || k + 1), PAPER, cw - 4);
    }
    if (mh < 30) continue;
    meter(x + 2, my, 7, mh, T.meter * 1.4, unheard(t));              // its strip: a meter, a fader, its mute
    const over = hit(x + 10, my, cw - 11, mh, { tip: "Level of " + (names[t] || "") + " " + Math.round(T.level * 100) + ". Drag up or down", start: () => T.level, drag: (d, v0) => send("w_set", t, 3, 0, Math.max(0, Math.min(1, v0 - d.dy / (mh - 5)))) });
    rect(x + 9 + ((cw - 11) >> 1), my, 3, mh, WELL);
    fillr(x + 11, my + mh - 5 - Math.round(T.level * (mh - 5)), cw - 13, 5, over ? c : INK);
    button(x + 1, y1 - 17, cw - 2, 15, String(t + 1), !T.mute, { tip: (names[t] || "") + (T.mute ? " is muted. Tap to unmute" : " is on. Tap to mute"), click: () => send("w_mute", t, T.mute ? 0 : 1) }, c);
  }
  const x = 8 * cw + 1;
  for (let k = 0; k < 8; k++) button(x, y0 + k * rh + 1, W - x - 1, rh - 2, (cc) => { tri(x + 4, y0 + k * rh + 8, cc); ntext(x + 12, y0 + k * rh + 7, String(snames[k] || k + 1).slice(0, 3), cc); }, false, { tip: "Launch scene " + (k + 1) + (snames[k] ? ", " + snames[k] : ""), click: () => send("w_scene", k), menu: () => sceneMenu(k) }, ACC.top);
  if (mh < 30) return;
  meter(x + 2, my, 7, mh, S.state[5] * 1.4);
  const ov = hit(x + 10, my, W - x - 11, mh, { tip: "Volume " + Math.round(S.state[7] * 100) + ". Drag up or down", start: () => S.state[7], drag: (d, v0) => send("w_master", Math.max(0, Math.min(1, v0 - d.dy / (mh - 5)))) });
  rect(x + 9 + ((W - x - 11) >> 1), my, 3, mh, WELL);
  fillr(x + 11, my + mh - 5 - Math.round(S.state[7] * (mh - 5)), W - x - 13, 5, ov ? ACC.top : INK);
  button(x, y1 - 17, W - x - 1, 15, (cc) => rect(x + ((W - x - 6) >> 1), y1 - 12, 5, 5, cc), false, { tip: "Stop every clip", click: () => send("w_stopall") });
}
function phoneStripCol(s, x, cw, y0, rh, my, mh, y1, blink) {     // a return's or the master's column of the CLIPS grid: its clips by the track's press and slot menu, its meter, level and mute (279)
  const t = sxT(s), T = tr(t), c = SCOL[s], st = stripSt(s);
  for (let k = 0; k < 8; k++) {
    const y = y0 + k * rh, used = T.used >> k & 1, on = T.clip === k, cue = T.queued === k, me = strip === s && sselOf(s) === k, lit = on || (cue && blink);
    hit(x, y, cw, rh, { tip: (used ? clipName(t, k) + " of " + SNAME[s].toLowerCase() : "Empty slot") + (me && used ? ", chosen. Tap again to " + (on ? "stop" : "play") + " it" : ". Tap to choose it"),
      click: () => { if (me && used) pressOf(t, k).click(); else selectStrip(s, k); }, start: () => { if (me && used) pressOf(t, k).start(); }, end: () => { if (me && used) send("w_press", t, k, 1); }, menu: () => clipMenu(t, k) });
    fillr(x + 1, y + 1, cw - 2, rh - 2, used ? (lit ? c : fade(c, 0.68)) : OFF);
    if (on && used) box(x + 1, y + 1, cw - 2, rh - 2, INK);
    if (me) { box(x, y, cw, rh, INK); box(x + 1, y + 1, cw - 2, rh - 2, INK); }
    if (used) ntext(x + 3, y + 7, sclipName(s, k), PAPER, cw - 4);
  }
  if (mh < 30) return;
  meter(x + 2, my, 7, mh, st.meter * 1.4);
  const over = hit(x + 10, my, cw - 11, mh, { tip: "Level of " + SNAME[s].toLowerCase() + " " + Math.round(st.level * 100) + ". Drag up or down", start: () => st.level, drag: (d, v0) => send("w_set", sel.t, 52 + s, 0, Math.max(0, Math.min(1, v0 - d.dy / (mh - 5)))) });
  rect(x + 9 + ((cw - 11) >> 1), my, 3, mh, WELL);
  fillr(x + 11, my + mh - 5 - Math.round(st.level * (mh - 5)), cw - 13, 5, over ? c : INK);
  if (s < 2) button(x + 1, y1 - 17, cw - 2, 15, "AB"[s], !st.mute, { tip: SNAME[s] + (st.mute ? " is muted. Tap to unmute" : " is on. Tap to mute"), click: () => send("w_stripfx", s, 4, 0, st.mute ? 0 : 1) }, c);
}
function phoneSteps(y) {                                // the chosen clip's first sixteen steps, in two rows of eight (a return's or the master's too: 279)
  const isx = showMaster && strip >= 0, G = isx ? seqG() : null, V = isx ? sxView(strip) : S, lt = isx ? sxT(strip) : sel.t, lc = isx ? sselOf(strip) : sel.c;
  const T = tr(lt), c = isx ? SCOL[strip] : tcol(sel.t), len = isx ? G.len : S.steps[0] | S.steps[1] << 8, play = isx ? G.play : T.clip === sel.c ? T.step : -1, cw = Math.floor(W / 8), isKit = !isx && T.type === 2, row = Math.max(0, Math.min(NPAD - 1, lastPitch - 36));
  if (!isx && S.seq[sel.t] === 2) { text(4, y + 14, "TUMBLE PLAYS THIS CLIP'S POLYGON. ITS STEPS REST.", DIM); return; }
  for (let st = 0; st < 16; st++) {
    const x = (st % 8) * cw, yy = y + (st >> 3) * 20, o = 4 + st * 4, dead = st >= len, on = !dead && (isKit ? S.rows[row * 16 + st] : V.steps[o]);
    if (dead) { fillr(x + 1, yy, cw - 2, 18, WELL); continue; }
    hit(x, yy, cw, 20, { tip: "Step " + (st + 1) + (on ? ", on" : ", off") + ". Tap to turn it " + (on ? "off, its locks with it" : "on"), click: () => send("w_toggle", lt, lc, st, isx ? 60 : isKit ? 36 + row : S.steps[o] ? S.steps[o + 1] : lastPitch) });
    fillr(x + 1, yy, cw - 2, 18, on ? (st === play ? INK : c) : st === play ? DIM : st % 4 ? OFF : GREY);
    text(x + 4, yy + 6, st + 1, on || st === play ? PAPER : st % 4 ? DIM : INK);
  }
}
function phoneKeys(y, h) {                              // something to play the chosen track with: a kit's pads, or the notes of the key
  const t = sel.t, T = tr(t), c = tcol(t), isKit = T.type === 2, cols = isKit ? 4 : 8, rows = isKit ? 4 : Math.max(1, Math.min(3, Math.floor(h / 26))), cw = Math.floor(W / cols), ch = Math.min(48, Math.floor(h / rows));
  if (h < 26) return;
  const notes = isKit ? null : phoneNotes(), y0 = y + h - rows * ch, on = pbOf(t).strip ? 1 : 0;
  if (on) pbStrip(t, 1, y0 + 1, cw - 2, rows * ch - 2);     // PAD BEND: the left column is the strip, the notes go on in the seven beside it (797)
  for (let r = 0; r < rows; r++) for (let k = on; k < cols; k++) {
    const i = r * (cols - on) + k - on, p = isKit ? 36 + (curPad() & 16) + i : notes[i], x = k * cw, yy = y0 + (rows - 1 - r) * ch;
    if (p === undefined) continue;
    const label = isKit ? padLabel(p - 36) : noteOf(p, t), down = lastPitch === p && now - trig < 120, home = !isKit && (p - (S.state[13] | 0)) % 12 === 0;
    hit(x, yy, cw, ch, { tip: label + ". Press to play it", bendKey: !isKit, start: () => { notePlayed(p); if (isKit) send("w_padsel", t, p - 36); else handDown(t, p); if (S.seq[t] === 2) dropNote(t, p); else send("w_pad", t, p, 100); return 0; },
      drag: () => {}, end: () => { handUp(t, p); if (S.seq[t] !== 2) send("w_pad", t, p, 0); } });
    if (down) fillr(x + 1, yy + 1, cw - 2, ch - 2, c); else { if (home) dith(x + 2, yy + 2, cw - 4, ch - 4, "d25", c); box(x + 1, yy + 1, cw - 2, ch - 2, lastPitch === p ? c : fade(c, 0.6)); }
    text(x + 4, yy + ((ch - 7) >> 1), fitw(label, cw - 6), down ? PAPER : INK);
  }
}

// ---------------------------------------------------------------- the frame, the mouse, the keys
let wasBoot = null;
function frame(ts) {
  draw(ts);
  requestAnimationFrame(frame);
}
// A fault while drawing must not end the picture for good. It did: one throw in the frame and no frame came after it,
// and every press threw again before it was a press, so nothing could be clicked, FILE's SAVE included
// (docs/M0-AUDIT.md 159). Now the frame is left where it broke, the canvas put back as a frame begins it, and the next
// frame is tried. What was drawn before the fault still answers; the fault is told once, to the screen reader's line
// and the page's log, and a line at the foot says how to keep the project (Cmd+S draws nothing).
let drawFault = "";
let drawFaults = [];                                    // the last faults in a frame, each once as it began: for a check
let drawnN = 0;                                         // frames drawn (the self-tests' copy of the picture is made anew for each: pix, 572)
function draw(ts) {
  drawnN++;
  try { drawAll(ts); drawFault = ""; }
  catch (e) {
    const m = String((e && e.message) || e);
    for (let i = 0; i < 16; i++) g.restore();           // (the clip of whatever part broke: with nothing left to restore this does nothing)
    // .. and what a part of the frame had set for itself is put back: the ink, the origin and the width (what a press is measured by, too), the faintness, whose help it is (635)
    clipTo(null); inkTo(INK); originTo(0); W = FW; g.globalAlpha = 1; deviceLeft();
    if (m !== drawFault) { drawFault = m; drawFaults.push(m + " | " + String((e && e.stack) || "").split("\n").slice(1, 4).map((q) => q.trim()).join(" < ")); if (drawFaults.length > 20) drawFaults.shift(); pageLog("ERROR in the frame: " + ((e && e.stack) || m)); tellWords("PART OF THE SCREEN COULD NOT BE DRAWN. CMD+S STILL SAVES THE PROJECT: SAVE IT, THEN LOAD THE PAGE AGAIN."); }
    try {
      g.setTransform(SS, 0, 0, SS, 0, 0);
      rect(0, H - STAT, FW, STAT, REC);
      text(4, H - 10, fitw("PART OF THE SCREEN COULD NOT BE DRAWN. CMD+S STILL SAVES THE PROJECT: SAVE IT, THEN LOAD THE PAGE AGAIN.", FW - 8), PAPER);
    } catch {}
  }
}
function drawAll(ts) {
  now = ts;
  stepsOwner();                                         // a strip's steps and SEQ shown: the track's step code reads its clip (244).
                                                         // (A strip's SEQ row is its own, ui.sxKind; the track's ui.seqKind is never swapped for it, so a save keeps the track's: BETA-18-REVIEW C11, 297)
  holdWatch(); pbWatch();
  hits = []; grips = []; padRectsNone(); layRectsNone();     // (a pad or a layer is a drop target only if it was drawn in this frame: P7, 360)
  const boot = view === "boot" || !S;
  if (boot !== wasBoot) { wasBoot = boot; fit(); mouse = { x: -1, y: -1 }; }      // the screen's dots change size: where the mouse was means nothing now
  W = FW; originTo(0);
  g.setTransform(SS, 0, 0, SS, 0, 0);                   // everything below is drawn in dots
  rect(0, 0, FW, H, PAPER);
  if (boot) inFace(MONO, drawBoot);
  else if (PHONE) { BWID = 0; drawPhone(); drawMenu(); drawStatus(); }
  else {
    drawTop();
    mapGuard();
    const bw0 = BWID = drawBrowser();
    if (infoOn()) BWID = Math.max(BWID, 150);           // the Info box needs its width though the browser is folded
    TOPX = Math.min(bw0, BWID);                         // (the upper part needs no room for the Info box: it is below)
    originTo(BWID); W = FW - BWID;                           // the rest is drawn from the browser's edge
    layout();
    let covered = false;
    { // an expanded panel gets its whole height (the lead's Phase 1 ruling): the lower part gives way, pushed down, and
      // covered where the window is too short for both; CLOSE brings it back. The panel scrolls up and down only when
      // the window is shorter than the panel itself
      const b = !elOn() && bigDev();
      if (b && b.big.tall) {
        const want = SY + 16 + b.big.tall();
        if (want > TABY) { const y = Math.min(want, BOT); lowerAt(y, y + TABH); covered = y > BOT - TABH - 24; if (covered) lowerAt(BOT); }
      }
    }
    g.save(); g.translate(OX, 0);
    const wide = (fn) => {                              // a large view, the browser folded and the Info box open: from the folded browser's edge,
      if (bw0 >= BWID) return fn();                     // over the empty room above the Info box (the owner, 7 December 2026); the lower part stays beside the box
      g.restore(); originTo(bw0); W = FW - bw0; g.save(); g.translate(OX, 0);
      fn();
      g.restore(); originTo(BWID); W = FW - BWID; g.save(); g.translate(OX, 0);
    };
    if (bigOver()) wide(elOn() ? drawElastiBig : drawBig); else if (arrange) wide(drawArrange); else wide(drawSession);
    if (!covered) drawBottom();
    drawKeys();
    drawEdit();                                         // a name being typed lies over whatever it names, the lower part too
    g.restore();
    originTo(0); W = FW;
    drawRes();
    hits.push(...grips);                                // the handles, over all of it; a list that is open, over them
    drawMenu();
    drawStatus();
  }
  if (boot) return;
  fxWatchSend();                                        // the pictures drawn this frame, a phone's too (792): only they are asked for
  feverTick(); lightTick(); zoeTick();                  // (and FEVER DREAM moves one step a frame, however many pictures of it there were)
}
// The screen fills the window. A dot is two points across (three and up on a very tall window, so the screen never
// passes 800 dots high); on a window too small for 640 x 412 dots at that size, the dots shrink until they fit. The
// boot screen is a picture 512 dots across with a frame round it (256 on a small window), so its dots are as large
// as the window allows.
// As a Home Screen app on an iPad (web/index.html sets the class "home") the page keeps off the display's edges, the
// status bar's strip above all: the body is padded by the safe area there, and the room is what is left (701). Anywhere
// else there is no padding, and the window is the room.
function homeEdges() {
  if (!document.documentElement.classList.contains("home")) return [0, 0];
  const q = getComputedStyle(document.body), n = (v) => parseFloat(v) || 0;
  return [n(q.paddingLeft) + n(q.paddingRight), n(q.paddingTop) + n(q.paddingBottom)];
}
let SS = 1;                                             // the canvas's pixels a dot
function fit() {
  const [mw, mh] = homeEdges(), iw = innerWidth - mw, ih = innerHeight - mh, dpr = devicePixelRatio || 1, boot = view === "boot" || !S;
  PHONE = !boot && iw < 600 && ih > iw;                 // a phone held upright: its own layout, 260 dots across
  if ((PHONE || boot) && zoom.z !== 1) setZoom(1, 0, 0);     // (the desk's layout pinched larger: not on these)
  SY = PHONE ? 56 : 24;
  bootS = iw >= 544 && ih >= 352 ? 2 : 1;               // the boot picture's dots: two of the page's across, where the window has room
  let k = boot ? (bootS === 2 ? Math.min(iw / 544, ih / 352) : Math.min(iw / 272, ih / 176)) : PHONE ? Math.max(1, Math.min(2, iw / 260)) : Math.min(Math.max(2, Math.ceil(ih / 800)), iw / 640, ih / 412);
  const snap = Math.floor(k * dpr + 1e-6) / dpr;        // whole dots of the display itself, while that keeps them big
  if (snap >= 1.5) k = snap;
  FW = Math.max(boot ? 272 * bootS : PHONE ? 240 : 640, Math.floor(iw / k + 1e-6));
  H = Math.max(boot ? 176 * bootS : PHONE ? 380 : 412, Math.floor(ih / k + 1e-6));
  if (!boot) H = Math.min(800, H);
  W = FW;
  // A dot that is not a whole number of the display's own pixels would come out uneven, one column wide and the next
  // narrow, and a picture that slides (a view dragged along) shakes as its lines cross the narrow columns. There the
  // screen is drawn with more pixels a dot than it is shown at, and the browser smooths it down: every dot the same.
  const per = k * dpr, whole = Math.abs(per - Math.round(per)) < 1e-3;
  SS = whole ? 1 : Math.ceil(per);
  cv.style.imageRendering = whole ? "pixelated" : "auto";
  if (cv.width !== FW * SS || cv.height !== H * SS) { cv.width = FW * SS; cv.height = H * SS; g.imageSmoothingEnabled = false; }
  cv.style.width = FW * k + "px"; cv.style.height = H * k + "px";
}
function at(e) { const r = cv.getBoundingClientRect(); return { x: Math.floor((e.clientX - r.left) * FW / r.width), y: Math.floor((e.clientY - r.top) * H / r.height) }; }
const under = (p, f) => [...hits].reverse().find((r) => f(r) && p.x >= r.x && p.x < r.x + r.w && p.y >= r.y && p.y < r.y + r.h);
// ---------------------------------------------------------------- fingers
// A finger does what the mouse does, and more where a mouse has a button or a key a finger has not:
// - held still for the hold window on a thing with no hold of its own: the thing's right-click list, its rows taller;
// - drawn up or down a list (the browser's, the Info box): scrolls it. Sideways, what it pressed is carried as before;
// - drawn across steps: chooses each it passes, as Shift+click does;
// - lifted: the Info box keeps the words of what it touched last, as there is no pointer to hover;
// - a small thing answers a finger that lands just beside it.
// A second finger held down while the first works is Cmd (snapping, more layers for a carried pad). Two fingers put
// down together: a tap opens the list of the thing under the first, with Alt's actions in it (REMOVE LOCK); moved,
// they scroll the view under them. Pinched, on the desk's layout, they zoom the time of what the pinch began over, the
// timeline's or the notes' (a hit's own `pinch`), else the whole screen (700): settled where it begins, until both are up.
// Moved while the screen is zoomed they move round it. A second two-finger tap soon after zooms the screen back out.
let lastPtr = "mouse";
const fingers = new Map();                              // the fingers down: pointer id -> where, in the window's points
let two = null, cmdFinger = -1, lastTwoTap = 0;
const zoom = { z: 1, tx: 0, ty: 0 };
const touchCmd = () => cmdFinger >= 0;
function nearby(p, f) {                                 // what a finger means: the thing under it, or the nearest within about 10 points
  const r0 = under(p, f);
  if (r0) return r0;
  const R = Math.max(2, Math.round(10 * FW / cv.getBoundingClientRect().width));
  for (let d = 1; d <= R; d++) for (const [dx, dy] of [[d, 0], [-d, 0], [0, d], [0, -d], [d, d], [-d, d], [d, -d], [-d, -d]]) { const q = under({ x: p.x + dx, y: p.y + dy }, f); if (q) return q; }
  return null;
}
function setZoom(z, tx, ty) {
  const w = cv.offsetWidth, h = cv.offsetHeight;
  if (z <= 1.02) { z = 1; tx = 0; ty = 0; }
  zoom.z = z; zoom.tx = Math.max(w * (1 - z), Math.min(0, tx)); zoom.ty = Math.max(h * (1 - z), Math.min(0, ty));
  cv.style.transformOrigin = "0 0";
  cv.style.transform = z === 1 ? "" : "translate(" + zoom.tx + "px," + zoom.ty + "px) scale(" + z + ")";
}
function twoMid() { const [a, b] = [...fingers.values()]; return { x: (a.x + b.x) / 2, y: (a.y + b.y) / 2, d: Math.max(1, Math.hypot(a.x - b.x, a.y - b.y)) }; }
function dotsAt(m) { const r = cv.getBoundingClientRect(); return [(m.x - r.left) * FW / r.width, (m.y - r.top) * H / r.height]; }      // a place in the window, in the screen's dots and parts of one
function touchDown(e) {                                 // true: this finger is not a press of its own
  if (e.pointerType !== "touch") return false;
  fingers.set(e.pointerId, { x: e.clientX, y: e.clientY });
  if (fingers.size === 1) return false;
  if (bkFinger(e)) return true;                         // a second key of BRACKISH's tanks, held with the first (757)
  if (pbFinger(e)) return true;                       // .. or of the keys beside the bend strip, or the strip itself (797)
  try { cv.setPointerCapture(e.pointerId); } catch {}
  if (two && two.time && fingers.size === 2) { two.m0 = twoMid(); two.tv = two.tz.start(...dotsAt(two.m0)); two.seen = null; }      // (one finger lifted and put back: the same pinch goes on from there, with no jump)
  if (fingers.size > 2 || two || cmdFinger >= 0) return true;      // a third finger is not heard
  if (drag && drag.finger && (drag.moved || performance.now() - drag.t0 > 250)) {     // the first is at work already: this one is Cmd, held
    cmdFinger = e.pointerId; cmdHeld = true; mods.cmd = true;
    return true;
  }
  const first = [...fingers.values()][0], p0 = at({ clientX: first.x, clientY: first.y });
  release(true);                                        // put down together: what the first began is not a press. It is ended as a press broken off is, so a
                                                        // key or pad it had sounded is let go (the note sounded on: docs/M0-AUDIT.md 159)
  const m = twoMid(), p = at({ clientX: m.x, clientY: m.y }), rc = cv.getBoundingClientRect();
  // the views under them that can be carried, the front one first: one that cannot move (it all fits) passes them to the one behind
  const views = [...hits].reverse().filter((q) => q.pan && p.x >= q.x && p.x < q.x + q.w && p.y >= q.y && p.y < q.y + q.h), wheel = views.length ? null : hits.filter((q) => q.wheel && p.x >= q.x && p.x < q.x + q.w && p.y >= q.y && p.y < q.y + q.h).sort((a, b) => a.w * a.h - b.w * b.h)[0];
  const tzHit = PHONE || menu ? null : under(p, (q) => q.pinch);      // what a pinch begun here zooms the time of; none: the whole screen (700)
  two = { t0: performance.now(), m0: m, last: m, moved: false, pinch: false, p0, views, vi: 0, base: m, v0: views.length ? views[0].pan.start() : 0, wheel,
    tz: tzHit ? tzHit.pinch : null, tv: null, bw0: 0, time: false, z0: zoom.z, tx0: zoom.tx, ty0: zoom.ty, ox: rc.left - zoom.tx, oy: rc.top - zoom.ty };
  if (two.tz) { two.tv = two.tz.start(...dotsAt(m)); two.bw0 = two.tv.bw; }
  return true;
}
function touchMove(e) {                                 // true: this move is the gesture's, not a drag's
  if (e.pointerType !== "touch" || !fingers.has(e.pointerId)) return false;
  fingers.set(e.pointerId, { x: e.clientX, y: e.clientY });
  if (bkFingerMove(e) || pbFingerMove(e)) return true;
  if (cmdFinger >= 0) return e.pointerId === cmdFinger;     // the Cmd finger's moves mean nothing
  if (!two) return false;
  if (fingers.size < 2) return true;
  (two.seen ||= new Set()).add(e.pointerId);
  if (two.seen.size < 2) return true;                   // both fingers' moves, as one step: one a little ahead of the other is not a pinch
  two.seen.clear();
  const m = twoMid(), spread = Math.abs(m.d - two.m0.d), went = Math.hypot(m.x - two.m0.x, m.y - two.m0.y);
  if (!two.moved && (spread > 24 || went > 10)) { two.moved = true; two.time = !!two.tz && spread > went; two.pinch = !PHONE && (zoom.z > 1 || spread > went); }
  if (!two.moved) return true;
  if (two.time) two.tz.to(two.tv, m.d / two.m0.d, ...dotsAt(m));      // the timeline's or the notes' time (700)
  else if (two.pinch) {                                 // the screen's point under the fingers stays under them
    const z = Math.max(1, Math.min(4, two.tz ? two.z0 : two.z0 * m.d / two.m0.d)), cx = (two.m0.x - two.ox - two.tx0) / two.z0, cy = (two.m0.y - two.oy - two.ty0) / two.z0;
    setZoom(z, m.x - two.ox - cx * z, m.y - two.oy - cy * z);
  } else {                                              // the view under them is carried along, as the middle button carries it
    const k = FW / cv.getBoundingClientRect().width;
    const v = two.views[two.vi];
    if (v) {
      v.pan.drag({ dx: (m.x - two.base.x) * k, dy: (m.y - two.base.y) * k }, two.v0);
      draw(now);                                        // (a view's scroll is held in bounds as it is drawn)
      const moved = JSON.stringify(v.pan.start()) !== JSON.stringify(two.v0);
      if (!moved && Math.hypot(m.x - two.base.x, m.y - two.base.y) > 16 && two.vi + 1 < two.views.length) { two.vi++; two.base = m; const w = two.views[two.vi]; two.v0 = w.pan.start(); }
    }
    else if (two.wheel) two.wheel.wheel(-(m.x - two.last.x) * k, -(m.y - two.last.y) * k, { shiftKey: false });
  }
  two.last = m;
  return true;
}
function touchUp(e, cancelled) {                        // true: this lift ends no press
  if (e.pointerType !== "touch") return false;
  fingers.delete(e.pointerId);
  if (bkFingerUp(e) || pbFingerUp(e)) return true;
  if (e.pointerId === cmdFinger) { cmdFinger = -1; cmdHeld = false; mods.cmd = false; return true; }
  if (!two) return false;
  if (!fingers.size) {
    const t = performance.now();
    if (two.time) two.tz.end(two.bw0);                  // (kept, and said, as the ruler's drag is at its end)
    if (!two.moved && !cancelled && t - two.t0 < 400) {
      if (zoom.z > 1 && t - lastTwoTap < 450) { setZoom(1, 0, 0); listLetGo(); lastTwoTap = 0; }
      else { lastTwoTap = t; if (S && view === "main" && !edit) { mouse = two.p0; openListAt(two.p0); } }
    }
    two = null;
  }
  return true;
}
function touchEnd(e) { if (e.pointerType === "touch") fingers.delete(e.pointerId); if (!fingers.size) { cmdFinger = -1; two = null; } }
let lastClick = { key: "", t: 0 };
cv.addEventListener("pointerdown", (e) => {
  cv.focus();
  if (!drag) gest.begin();                              // (another pointer while one is held: the same press, S3)
  lastPtr = e.pointerType || "mouse";
  infoAtOnce();                                       // (a press: the Info box takes what is under it at once)
  if (touchDown(e)) return;                             // a second finger: Cmd held, or the start of a two-finger gesture
  const p = at(e);
  mouse = p; shiftHeld = e.shiftKey;                    // (Shift held before this window had the keys: known by the press itself, 586)
  mods = { shift: e.shiftKey, cmd: e.metaKey || (e.ctrlKey && !MAC) };      // (before the picture is drawn for this press: what is under it goes by these, and they were the last press's, 598)
  draw(now);                                            // so the press lands on what is there now, not on the last frame's picture
  halfAt(p);                                            // (any press in a half makes it the one Tab works in: 510)
  if (S && view === "main" && e.button === 0 && p.y >= TABY && p.x >= BWID) send("w_mark", sel.t, sel.c);     // a clip may be about to change: keep it for undo
  if (e.button === 1) {                                 // the middle button drags a view along: the devices, the notes, the browser
    const r = under(p, (r) => r.pan);
    if (!r) return;
    e.preventDefault();
    try { cv.setPointerCapture(e.pointerId); } catch {}
    drag = { r: { cursor: "grabbing", ...r.pan }, p, v0: r.pan.start(), moved: false, cx: e.clientX, cy: e.clientY };     // (the pointer shows the view is held)
    return;
  }
  if (e.button > 0 || (e.ctrlKey && MAC)) return;       // the other button: its list opens on the browser's own event for it, below
  const finger = e.pointerType !== "mouse";
  let r = finger ? nearby(p, (r) => r.click || r.drag || r.dbl) : under(p, (r) => r.click || r.drag || r.dbl);
  const lst = finger ? under(p, (q) => q.list && q.pan) : null;     // a list a finger can scroll: the browser's, the Info box
  if (!r && finger) r = under(p, (q) => q.menu) || (lst && { x: lst.x, y: lst.y, w: lst.w, h: lst.h });     // a finger's press on something with only a list, or on a list's empty part: its hold opens the list, its drag scrolls
  if (!r) return;
  pickIs("");                                        // (a press chooses afresh: a point or an item pressed now, or a list's row that chooses one, sets it again)
  if (!menu) nameSpot = r;                              // (a list's own rows are not what is named: the thing the list was opened on is)
  const onBig = !!S && view === "main" && p.y >= SY && p.y < TABY && bigOver();     // (a large view lies over the session: a press in it is on the device lane, X1)
  if (!menu && S && view === "main" && p.x >= (p.y < TABY ? TOPX : BWID) && p.y >= SY) focusOn(p.y >= TABY || onBig ? (ui.tab === 0 || onBig ? "device" : "clip") : arrange ? "track" : p.y < SY + HEAD ? "track" : p.y < MIXY ? "clip" : "track");      // what Cmd+C means now
  gridFocus = !menu && !!S && view === "main" && p.x >= TOPX && p.y >= SY + HEAD && p.y < MIXY && !arrange && !onBig;
  try { cv.setPointerCapture(e.pointerId); } catch {}
  mods = { shift: e.shiftKey, cmd: e.metaKey || (e.ctrlKey && !MAC) }; cmdHeld = e.metaKey || e.ctrlKey; altHeld = e.altKey;
  laneTouch(r, 1);                                      // a value pressed: held, for knob moves into the lanes by Touch (529)
  drag = { r, p, v0: r.start ? r.start(p) : 0, moved: false, id: r.id, cx: e.clientX, cy: e.clientY, t0: performance.now(), held: false, pid: e.pointerId, finger,
    list: lst && { pan: lst.pan, v0: lst.pan.start() } };
  setTimeout(holdWatch, 310);                           // the hold comes on time though no frame is drawn just then
});
let mods = { shift: false, cmd: false };                // what was held on the keyboard as the press began
function holdWatch() {                                  // a press kept still for the hold window (300 ms, as the Move's): the thing's hold, if it has one, and no click at the release
  if (!drag || drag.held || drag.moved || performance.now() - drag.t0 < 300) return;
  if (drag.r.hold) { drag.held = true; drag.r.hold(drag.p); }
  else if (drag.finger && S && view === "main" && !edit) { drag.held = true; if (openListAt(drag.p)) drag.dead = true; }      // a finger held on a thing with no hold of its own: its right-click list
}
cv.addEventListener("pointermove", (e) => {
  if (touchMove(e)) return;                             // a second finger's, or a two-finger gesture's
  infoPointer(e);
  mouse = at(e); altHeld = e.altKey; cmdHeld = e.metaKey || e.ctrlKey || touchCmd(); shiftHeld = e.shiftKey;
  if (!drag || drag.dead) return;
  const d = { dx: mouse.x - drag.p.x, dy: mouse.y - drag.p.y };
  // a finger never rests still: a touch is a tap until it has gone 8 points, a mouse 2
  if (!drag.moved && Math.abs(e.clientX - drag.cx) + Math.abs(e.clientY - drag.cy) > (e.pointerType === "mouse" ? 2 : 8)) {
    drag.moved = true;
    // a finger on a list: up or down scrolls it, unless what it pressed is carried sideways out of it
    // (own: a thing in it that is itself drawn up and down, a clip in its slot or the bar: 790)
    if (drag.list && !drag.r.own && (!drag.r.drag || Math.abs(e.clientY - drag.cy) > Math.abs(e.clientX - drag.cx))) drag.scroll = true;
    if (drag.finger && drag.r.sweep && (!drag.r.drag || Math.abs(e.clientX - drag.cx) > Math.abs(e.clientY - drag.cy))) { drag.swept = new Set([drag.r]); drag.r.sweep(); }      // a finger drawn across steps chooses each it passes, as Shift+click does
  }
  if (drag.scroll) { drag.list.pan.drag(d, drag.list.v0); return; }
  if (drag.swept) { const q = under(mouse, (q) => q.sweep); if (q && !drag.swept.has(q)) { drag.swept.add(q); q.sweep(); } return; }
  if (drag.r.drag && drag.moved) drag.r.drag(d, drag.v0);
});
function release(cancelled) {                           // a click, a second click soon after on the same thing, or the end of a drag
  const d = drag;
  drag = null; seqLiveNone();
  if (!d) return;
  if (d.busy) { cancelled = true; busyHush(); }         // (a drag that met a clip being recorded into: no drop, no click, and its end says nothing, 474)
  const r = d.r, t = performance.now(), key = r.x + "," + r.y + "," + r.w + "," + r.h;
  if (!cancelled && d.moved) { if (r.drop && !d.scroll && !d.swept) r.drop(dropTrack()); }
  else if (!cancelled && !d.held) {
    if (r.dbl && lastClick.key === key && t - lastClick.t < 400) { lastClick = { key: "", t: 0 }; r.dbl(d.p); }
    else { lastClick = { key, t }; if (r.click) r.click(d.p); }
  }
  if (r.end) r.end(cancelled);
  laneTouch(r, 0);                                      // .. and let go (529)
  if (recTurn) {                                        // values turned while Record was on: their locks are on the steps that played, and each device's own value comes back
    const pc = S ? tr(sel.t).clip : -1;
    recTurnDone(); send("w_lockrecend");
    if (pc >= 0 && pc !== sel.c) select(sel.t, pc);      // the clip that was recorded into is the one shown, so its locks are seen
    say("RECORDED AS LOCKS IN CLIP " + (pc + 1) + " OF " + trackName(sel.t) + ", ON THE STEPS THAT PLAYED: THE DIAMONDS UNDER THE STEPS. UNDO TAKES THEM OFF.");
  }
  recWhyNone();
  keep();
}
const MAC = /Mac|iPhone|iPad/.test(navigator.platform || "");
cv.addEventListener("contextmenu", (e) => {             // a right-click: the list of what can be done with the thing under it, if it has one
  e.preventDefault();
  if (!S || view !== "main" || edit) return;
  mouse = at(e);
  openListAt(mouse);
});
function openListAt(p) {                                // the right-click list of the thing at p, if it has one; a finger's hold and two-finger tap open it too
  draw(now);
  const r = under(p, (r) => r.menu || r.click || r.dbl);     // the thing on top there: something lying over a header keeps its list from opening through it
  if (r && r.menu) { listLetGo(); nameSpot = r; r.menu(p); return true; }
  return false;
}
cv.addEventListener("pointerup", (e) => { if (touchUp(e)) return; altHeld = e.altKey; cmdHeld = e.metaKey || e.ctrlKey || touchCmd(); release(false); touchEnd(e); });     // (what is held as the thing is let go decides: a copy, or more layers)
cv.addEventListener("pointercancel", (e) => { if (touchUp(e, true)) return; release(true); touchEnd(e); });
cv.addEventListener("pointerleave", (e) => { if (!drag && e.pointerType === "mouse") mouse = { x: -1, y: -1 }; });     // (a finger lifted leaves the Info box on what it touched last)
let lastHalf = "lower";                                 // where Tab works: "upper" or "lower"
function halfIs(h) { lastHalf = h; }
// the half a press or a wheel turn at p acts in, made the one Tab works in (510): the browser, the Info box, the top
// bar and a list open change nothing (the top bar's SESSION / ARRANGE / MIX make it the upper half in their own click)
function halfAt(p) {
  if (!S || view !== "main" || menu || PHONE) return;
  if (p.y >= TABY && p.x >= BWID) lastHalf = "lower";
  else if (p.y >= SY && p.y < TABY && p.x >= TOPX) lastHalf = bigOver() ? "lower" : "upper";      // (a large view lies over the session: it is a device's)
}
cv.addEventListener("wheel", (e) => {
  if (drag) { e.preventDefault(); return; }             // a mouse's wheel is also its middle button: rolled a little while it is held, it must not fight the drag
  const pw = at(e);
  halfAt(pw);
  const r = hits.filter((q) => q.wheel && pw.x >= q.x && pw.x < q.x + q.w && pw.y >= q.y && pw.y < q.y + q.h).sort((a, b) => a.w * a.h - b.w * b.h)[0];     // the smallest thing there that takes the wheel: a picture inside a strip that scrolls
  if (!r) return;
  const unit = (e.deltaMode === 1 ? 32 : e.deltaMode === 2 ? 300 : 1) / 2;      // some mice count in lines, not points
  r.wheel(e.deltaX * unit, e.deltaY * unit, e);
  e.preventDefault();
}, { passive: false });
cv.addEventListener("mousedown", (e) => { if (e.button === 1) e.preventDefault(); });
// iOS: a finger held still starts the browser's own text choosing and its magnifier, though nothing here is text. The
// touch's own events are kept from the browser; the pointer events Feverdream reads still come
cv.addEventListener("touchstart", (e) => e.preventDefault(), { passive: false });
addEventListener("selectstart", (e) => { if (e.target === cv || e.target === document.body) e.preventDefault(); });     // no browser auto-scroll on the middle button
cv.addEventListener("auxclick", (e) => e.preventDefault());
// a sound file, from the picker or dropped on the page: decoded here, at most a minute, folded to one channel
const picker = document.createElement("input");
picker.type = "file"; picker.accept = "audio/*,.wav,.aif,.aiff,.mp3,.flac,.ogg"; picker.style.display = "none";
document.body.appendChild(picker);
const sayNow = (text) => { flash = { text, until: now + 4000 }; pageLog(text); };
const say = (text) => { if (!busyNow) sayNow(text); };      // (held back after an edit not sent, its clip being recorded into: 474)
// a sound file's bytes as the engine takes them: one channel or two (ch 2: the left's frames, then the right's; more
// than two are folded to one), at most a minute. n: its frames kept; length: its frames in all
const sndSecs = (T) => (T && T.type === 3 ? 240 : 60);      // the longest sound a track's place holds, in seconds: an audio track's, four minutes (core/core.h FD_SND_SECS_AU, 593)
async function decodeSound(arrayBuffer, own = false, secs = 60) {
  if (own) {                                            // a table for WAVES: its frames as the file has them, at its own rate, so a frame of 2048 is the file's (review E5)
    const pcm = pcmOf(arrayBuffer);
    if (pcm && pcm.rate !== 44100) return { data: pcm, n: pcm.length, ch: 1, length: pcm.length, rate: pcm.rate };
  }
  let buf = null;
  try { buf = await ac.decodeAudioData(arrayBuffer.slice(0)); } catch {}
  if (!buf) {                                           // a kind this browser does not read (an AIFF, in most): read here, and brought to the engine's rate
    const pcm = pcmOf(arrayBuffer);
    if (!pcm) throw new Error("not a sound");
    const k = (pcm.rate || 44100) / 44100, n = Math.min(Math.floor(pcm.length / k), 44100 * secs), data = new Float32Array(n);
    for (let i = 0; i < n; i++) { const x = i * k, a = Math.floor(x), f = x - a; data[i] = pcm[a] + ((a + 1 < pcm.length ? pcm[a + 1] : pcm[a]) - pcm[a]) * f; }
    return { data, n, ch: 1, length: Math.floor(pcm.length / k) };
  }
  const n = Math.min(buf.length, 44100 * secs), two = buf.numberOfChannels === 2, data = new Float32Array(two ? n * 2 : n);
  if (two) { data.set(buf.getChannelData(0).subarray(0, n)); data.set(buf.getChannelData(1).subarray(0, n), n); }
  else for (let c = 0; c < buf.numberOfChannels; c++) { const d = buf.getChannelData(c); for (let i = 0; i < n; i++) data[i] += d[i] / buf.numberOfChannels; }
  return { data, n, ch: two ? 2 : 1, length: buf.length };
}
// a sound into a place: this page keeps its copy, and the engine is sent it. back: the sound the place already names,
// found (a project's own folder, a kit's sounds, a missing one found), which is no step of undo (docs/M0-AUDIT.md 132)
function putSound(t, slot, data, name, ch = 1, back = false) {
  keepFile(t, slot, { t, slot, name, data: data.slice(), ch });      // (the file it had set aside, so an undo finds it: 429, 448)
  keepSamples(); keepSoon();
  (back ? sendBack : send)("w_sample", t, slot, data, name, ch);
}
async function loadFile(file, asNew = false, spot = null) {      // asNew: on a kit, as one more layer of the chosen pad. spot: where on the audio track chosen (audioSpot; none: its chosen clip)
  if (!S || !file) return;
  if (/\.(fizzsnd|fizzlib)$/i.test(file.name)) {         // a sound of FIZZ's, or a library of them: FM TONE presets (docs/M0-AUDIT.md 102)
    if (!(await importLibrary(new Uint8Array(await file.arrayBuffer())))) say("THAT FILE HOLDS NO FIZZ SOUNDS. NOTHING WAS CHANGED.");
    return;
  }
  if (showMaster && strip >= 0) return fileOnStrip(file);     // (the picker answering while a return or the master is shown: X3, 352)
  if (model && isZones(sel.t)) return zonesLoadFiles(sel.t, [file]);
  if (isInstrument(file.name)) return say("AN INSTRUMENT NEEDS ITS RECORDINGS TOO. LOAD ITS WHOLE FOLDER: MULTISAMPLE IN THE BROWSER, LOAD A FOLDER.");
  const forProj = proj, t = sel.t, T = tr(t);      // (the track as the file was let go: reading it takes a moment, and another may be chosen meanwhile, 591)
  if (T.type === 4) { say((names[t] || "") + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST."); return; }
  if (T.type === 0 && !smpLike(T) && !wavesLike(model.tracks[t])) { say("CHOOSE A SAMPLER OR KIT TRACK FIRST: " + (names[t] || "") + " IS A SYNTH."); return; }
  try {
    const buf = await decodeSound(await file.arrayBuffer(), wavesLike(model.tracks[t]), sndSecs(model.tracks[t])), n = buf.n, data = buf.data, ch = buf.ch;
    if (forProj !== proj) return otherSaid();
    if (T.type === 3) {                                // an audio track: into the chosen clip, which is made as long as the sound
      const nm2 = file.name.replace(/\.[^.]+$/, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23);
      audioInto(t, spot || ownSpot(t), nm2 + (buf.length > n ? " (ITS FIRST FOUR MINUTES)" : ""), (at) => {
        keepFile(t, at, { t, slot: at, name: nm2, data: data.slice(), ch });
        keepSamples(); keepSoon();
        send("w_sample", t, at, data, nm2, ch);
      });
      return;                                           // (said as it lands: soundLandWatch. The words here named a clip this function no longer knew, and so said the file could not be read: 591)
    }
    const name = file.name.replace(/\.[^.]+$/, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23);
    if (wavesLike(model.tracks[t])) {             // WAVES: into one of its sixteen, which the oscillator last touched then reads as its table (docs/DEVICES-PLAN.md 5.3)
      const o = wvOsc, place = wvPlace(t, o);
      keepFile(t, place, { t: t, slot: place, name, data: data.slice(), ch, rate: buf.rate || 0 });
      keepSamples(); keepSoon();
      send("w_sample", t, place, data, name, ch, buf.rate || 0);
      wvSetTab(o, WVBUILT + place);
      say("LOADED " + name + " INTO SOUND " + (place + 1) + ": OSCILLATOR " + "AB"[o] + "'S TABLE, CUT INTO " + (par.get(64) && val(par.get(64)) ? "64 CYCLES AT ITS PITCH." : "FRAMES OF 2048 SAMPLES."));
      return;
    }
    const slot = T.type !== 2 ? poolSlot(t) : asNew ? layNew(t, curPad()) : curSlot(t);       // a kit: the chosen pad's chosen layer, or one more layer on that pad
    if (slot < 0) return;
    keepFile(t, slot, { t: t, slot, name, data: data.slice(), ch });
    keepSamples(); keepSoon();
    send("w_sample", t, slot, data, name, ch);
    say("LOADED " + name + (T.type === 2 ? " INTO " + slotWords(t, slot) : "") + (ch === 2 ? ", IN STEREO" : ""));
  } catch (err) { say("COULD NOT READ " + file.name.toUpperCase().slice(0, 40)); }
}
// A sound file let go on the page, or chosen in the picker, while a return or the master is shown: the hidden track is not the one shown,
// and a return holds no sound: nothing changes, and it is said (BETA-18-REVIEW-4 X3, 352). Your samples (the browser's SAMPLES) and FIZZ's
// sounds as always
const fileOnStrip = (file, s = strip) => say(SNAME[s] + " HOLDS EFFECTS AND MODULATORS ONLY: " + String(file.name).toUpperCase().slice(0, 40) + " IS NEITHER.");
let pickNew = false;                                    // the picker was opened for one more layer
function pickSound(more = false) { pickNew = more; picker.click(); }
picker.addEventListener("change", () => { loadFile(picker.files[0], pickNew); pickNew = false; picker.value = ""; });
addEventListener("dragover", (e) => e.preventDefault());
addEventListener("dragover", (e) => { if (S && view === "main") { const p = at(e); if (p.x !== mouse.x || p.y !== mouse.y) mouse = p; } });      // (so the folder a file is held over shows, as it does for a sound carried from a sampler)
addEventListener("drop", (e) => {
  e.preventDefault();
  const files = [...e.dataTransfer.files], upper = (p) => p.y < TABY && !bigOver();
  if (S && view === "main" && files.length) { mouse = at(e); draw(now); if (!PHONE && ui.bopen && mouse.x < BWID && bcat === "SAMPLES") return filesToLib(files); }
  // let go over a track's column or row: that track, whichever is chosen (the owner, 591: a file let go on a kit went into the audio clip chosen elsewhere). What cannot
  // hold it says so, and nothing changes anywhere
  const over = S && model && view === "main" && files[0] && !/\.(fizzsnd|fizzlib)$/i.test(files[0].name) && upper(mouse) ? dropTrack() : -1;
  if (over >= 8) return fileOnStrip(files[0], over - 8);
  if (over >= 0 && (over !== sel.t || showMaster)) {
    const T = tr(over), nm = trackName(over);
    if (!isInstrument(files[0].name)) {
      if (T.type === 4) return say(nm + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
      if (T.type === 0 && !smpLike(T) && !wavesLike(model.tracks[over]) && !isZones(over)) return say(nm + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
    }
    const spot0 = T.type === 3 ? audioSpot(over) : null;
    select(over, Math.max(0, Math.min(15, T.clip)));
    if (T.type === 3) return loadFile(files[0], false, spot0);
  }
  if (S && model && showMaster && strip >= 0 && files[0] && !/\.(fizzsnd|fizzlib)$/i.test(files[0].name)) return fileOnStrip(files[0]);     // (a return or the master shown: X3, 352)
  if (S && model && isZones(sel.t) && !/\.(fizzsnd|fizzlib)$/i.test(files[0] ? files[0].name : "")) return zonesLoadFiles(sel.t, files);
  if (S && model && isWaves(sel.t) && wvDropAt) for (const [dx, dy, dw, dh, o] of wvDropAt) if (mouse.x >= dx && mouse.x < dx + dw && mouse.y >= dy && mouse.y < dy + dh) wvOscTo(o);      // let go on an oscillator: its table
  const t = S && model && view === "main" && files[0] && !/\.(fizzsnd|fizzlib)$/i.test(files[0].name) && !isInstrument(files[0].name) ? dropTrack() : -1, spot = t >= 0 && tr(t).type === 3 ? audioSpot(t) : null;      // let go over an audio track: there, as a sound from the browser is (565)
  if (spot && (t !== sel.t || showMaster)) select(t, Math.max(0, Math.min(15, tr(t).clip)));
  loadFile(files[0], false, spot);
});
// Sound files dropped from this computer on the browser's samples (docs/M0-AUDIT.md 120): copied into MY SAMPLES on
// the engine's host, the Move when that is where it is: into the folder shown, or the folder they are let go on. A
// WAV file goes as it is; any other this browser can read is written out as a WAV first. Nothing is written over.
async function filesToLib(files) {
  if (!LIBS[1].has) return say("THERE IS NO LIBRARY OF YOUR OWN SAMPLES TO COPY TO: THAT IS ON THE MOVE, OR ON A COMPUTER THAT RUNS THE ENGINE. CONNECT TO THE MOVE FIRST.");
  const folder = bplace === 1 ? (bfolderOver != null ? bfolderOver : bpath[1]) : "", sounds = files.filter((f) => /\.(wav|aif|aiff|aifc|mp3|m4a|flac|ogg)$/i.test(f.name));
  if (!sounds.length) return say("NO SOUND FILE AMONG WHAT WAS DROPPED: A WAV, AIFF, MP3, M4A, FLAC OR OGG FILE IS COPIED TO MY SAMPLES.");
  let done = 0, last = "", why = "";
  for (const [i, f] of sounds.entries()) {
    say("COPYING " + (i + 1) + " OF " + sounds.length + " TO MY SAMPLES ON " + libWhere().toUpperCase() + ": " + f.name.toUpperCase() + "...");
    try {
      let bytes = new Uint8Array(await f.arrayBuffer());
      if (!/\.wav$/i.test(f.name)) { const buf = await decodeSound(bytes.buffer); bytes = wavFloat(buf.data, 44100, buf.ch); }
      const base = fileName(f.name.replace(/\.[^.]+$/, "")) || "SOUND";
      let st = 409;
      for (let n = 1; n <= 20 && st === 409; n++) { const file = base + (n > 1 ? " " + n : "") + ".wav"; st = await libPost("put", (folder ? folder + "/" : "") + file, bytes); if (st === 200) last = file; }
      if (st === 200) done++; else why = st === 409 ? "TWENTY OF THAT NAME ARE THERE ALREADY." : libWhy(st);
    } catch { why = "IT COULD NOT BE READ."; }
  }
  libFresh();
  if (done) { ui.bopen = true; browPlace(1); bpath[1] = folder; browSeek("sample" + last.replace(/\.wav$/, "").toUpperCase()); keep(); }
  say((done ? "COPIED " + done + (done > 1 ? " SOUNDS" : " SOUND") + " TO MY SAMPLES ON " + libWhere().toUpperCase() + (folder ? ", IN " + folder.toUpperCase() : "") + "." : "NOTHING WAS COPIED.") + (done < sounds.length ? " " + (sounds.length - done) + " COULD NOT BE: " + why : ""));
}
// Cmd+E (608): the chosen items, one or several (as Delete takes them), split where the playhead is, as SPLIT HERE splits one; several are one step of undo
function keySplit(many, one) {
  const ph = Math.round((S.state[9] + S.state[12]) * 16), inside = (i) => ph > i.at && ph < i.at + i.len;
  if (!many.length && !one) return say("CHOOSE AN ITEM IN THE ARRANGER TO SPLIT IT AT THE PLAYHEAD.");
  if (one) {
    if (!inside(one)) return say("THE PLAYHEAD IS NOT INSIDE THE CHOSEN ITEM.");
    send("w_arredit", one.t, one.at, 3, ph); return say(rowClip(one.t, one.clip) + " IS SPLIT AT " + posWords(ph).toUpperCase() + ".");
  }
  const n = many.filter(inside).length;
  if (!n) return say("THE PLAYHEAD IS NOT INSIDE THE CHOSEN ITEMS.");
  const i = many.find(inside);                          // (several chosen: ARR_GROUP 5, which leaves those it is not inside)
  send("w_arrgroup", 5, 0, ph, many.map((q) => [q.t, q.at])); say((n > 1 ? n + " ITEMS ARE" : rowClip(i.t, i.clip) + " IS") + " SPLIT AT " + posWords(ph).toUpperCase() + ".");
}
// Cmd+D (608): the chosen items as their DUPLICATE; else a slot's clip as the EDIT menu's DUPLICATE THE CLIP; else several notes as their DUPLICATE
function keyDup(many, one) {
  if (many.length) return manyMove(manySpan(many), 0, true);
  if (one) { send("w_arredit", one.t, one.at, 4, 0); arrPick(one.t, one.at + one.len); return say(itemWords(one.t, one) + " IS DUPLICATED AFTER ITSELF."); }
  if (!arrange && gridFocus && focusKind === "clip") return clipDup(shownT(), shownC());
  if (ui.tab === 1 && lastPick === "notes" && !(showMaster && strip >= 0) && manyNotes().length) { if (notesCopy(false)) notesPaste(); return; }
  say("CHOOSE A CLIP OR AN ITEM TO DUPLICATE IT.");
}
const KEYS = "awsedftgyhujk";
function octBy(d) { kbOct = Math.max(-2, Math.min(3, kbOct + d)); }
let kbOct = 0;                                          // how many octaves off C3 the computer's keys play
addEventListener("keydown", (e) => { altHeld = e.altKey; cmdHeld = e.metaKey || e.ctrlKey; shiftHeld = e.shiftKey; keyRep = !!e.repeat; }, true);
addEventListener("pointerdown", () => { keyRep = false; }, true);
addEventListener("keyup", (e) => { altHeld = e.altKey; cmdHeld = e.metaKey || e.ctrlKey; shiftHeld = e.shiftKey; }, true);
addEventListener("keydown", (e) => {
  if (!drag) gest.begin();                              // (a key while a press is held goes on with the press's step of undo: one press to let-go is one step, BETA-18-REVIEW-6 S3)
  if (e.key === "Escape" && drag && carry && carry.clip) { const q = carry.clip; carryLetGo(); drag.dead = true; say(clipName(q.t, q.k) + " OF " + trackName(q.t) + " STAYS WHERE IT WAS."); return; }      // (a clip carried: nothing moved, 369; the press dead, S1; whatever keys are held, an Alt copy-drag's too, 433)
  if (e.key === "Escape" && drag && bendOff()) { drag.dead = true; return; }      // (a line being bent: 741)
  if ((e.metaKey || e.ctrlKey) && S && view === "main") {       // Command or Control: undo, redo, save
    const k = e.key.toLowerCase();
    if (k === "z") { e.preventDefault(); gest.begin(); send("w_undo", e.shiftKey ? 1 : 0); resyncSoon(); say(e.shiftKey ? "REDO" : "UNDO"); }
    else if (k === "s") { e.preventDefault(); saveProject(); }
    else if (k === "c" && !edit) { e.preventDefault(); copyChosen(); }
    else if (k === "x" && !edit) {                     // the chosen steps, or the chosen clip when the slots were what was last pressed (as Delete's rule: 366)
      e.preventDefault();
      if (ui.tab === 1 && lastPick === "notes" && notesCopy(true)) return;
      if (arrange && lastPick === "item" && manyItems().length) return manyCopy(true);
      if (arrange && lastPick === "item" && arrChosen()) return manyCopy(true, [arrChosen()]);      // (one alone, 734)
      if (stepsOn()) copySteps(true);
      else if (!arrange && gridFocus && focusKind === "clip") { if (showMaster && strip >= 0) cutClip(sxT(strip), sselOf(strip)); else cutClip(sel.t, sel.c); }
      else say(CMDKEY.toUpperCase() + "+X CUTS THE CHOSEN STEPS, OR THE CHOSEN CLIP. CHOOSE A STEP, OR PRESS A CLIP'S SLOT, FIRST.");
    }
    else if (k === "v" && !edit) { e.preventDefault(); pasteChosen(); }
    else if (k === "e" || k === "d") {                 // Cmd+E splits the chosen items at the playhead; Cmd+D duplicates the chosen items, clip or notes (608)
      e.preventDefault();                               // (never the browser's own: a bookmark, a find)
      if (edit || document.activeElement === findIn) return;      // (a name or a FIND being typed)
      if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ".");
      const many = arrange && lastPick === "item" ? manyItems() : [], one = arrange && lastPick === "item" && !many.length ? arrChosen() : null;
      if (k === "e") keySplit(many, one); else keyDup(many, one);
    }
    else if (k === "r") {                               // rename, as in Live: the kit or preset of yours chosen in the browser if the pointer is there, else the track
      e.preventDefault();
      const b = mouse.x < BWID && browAt.get(bsel);
      if (b && b.it.rename) b.it.rename(); else if (b) say("ONLY A KIT OR A PRESET OF YOURS IS RENAMED HERE.");
      else if (showMaster && strip >= 0) say(SNAME[strip] + " KEEPS ITS OWN NAME. ITS CLIPS ARE RENAMED FROM THEIR SLOT'S RIGHT-CLICK.");     // (a strip's name is fixed; never the track's behind it: 266)
      else if (arrange) rename(sel.t, 0, ARY[sel.t] + ((ARH - HEAD) >> 1)); else rename(sel.t, Math.min(sel.t * CW, W - 88), SY);
    }
    return;
  }
  if (e.metaKey || e.ctrlKey || e.altKey) return;
  if (view === "boot") { if (e.key === "Enter" || e.key === " ") { e.preventDefault(); run(); } return; }
  if (!S) return;
  const sxOn = showMaster && strip >= 0, sxWho = () => (strip === 2 ? "THE MASTER" : "A RETURN");     // among the strips the keys are the strip's, as a track's; what has no meaning there says so (267)
  if (e.key === " " && e.shiftKey) { e.preventDefault(); if (!e.repeat) playFromTop(); return; }      // (from the top, as the Move's Shift + Play: 567)
  if (e.key === " ") { e.preventDefault(); send("w_play", S.state[0] > 0 ? 0 : 1); return; }
  if ((e.key === "r" || e.key === "R") && !e.repeat && !recOn() && recNotesPress()) { e.preventDefault(); return; }      // notes onto the timeline, begun or ended (742)
  if ((e.key === "r" || e.key === "R") && !e.metaKey && !e.ctrlKey && !e.altKey && sxOn && !recOn()) { e.preventDefault(); say(sxWho() + "'S CLIPS HOLD LOCKS, NOT SOUND: R RECORDS NO SOUND INTO THEM."); return; }      // (a sound being recorded is still stopped by R, below, wherever the page stands: 267)
  if ((e.key === "r" || e.key === "R") && !e.metaKey && !e.ctrlKey && !e.altKey && ((!sxOn && tr(sel.t).type === 3) || recOn())) { e.preventDefault(); audioRec(); return; }      // on an audio track R records sound into the chosen clip
  if (focusKind === "browser" && !menu && ui.bopen && (e.key === "ArrowUp" || e.key === "ArrowDown" || e.key === "Enter")) { e.preventDefault(); browKey(e.key); return; }
  if (e.key === "Escape" && focusKind === "browser" && !menu && (kitHear || hearSrc)) { if (!kitTryCancel()) { hearStop(); say("STOPPED."); } return; }
  if (e.key === "Escape" && !menu && !askBox && rendering) { renderCallOff(); return; }      // an export called off (599)
  if (e.key === "Escape" && !menu && !askBox && !bakeWin && !mapping && (proj.arrMany.length || proj.noteMany)) { itemsLetGo(); notesLetGo(); say("NONE OF THEM IS CHOSEN NOW."); return; }
  if (e.key === "Escape") { if (menu) listLetGo(); else if (askBox) { askLetGo(); say("NOT DONE."); } else if (bakeWin) { bakeLetGo(); say("NOT BAKED."); } else if (mapping) mapEnd(); else if (lockStep >= 0) { lockNone(); send("w_lockstep", sel.c, -1); say("NO STEP IS CHOSEN FOR LOCKS."); } return; }
  if ((e.key === "Delete" || e.key === "Backspace") && !arrange && gridFocus && focusKind === "clip") { e.preventDefault(); if (sxOn) deleteClip(sxT(strip), sselOf(strip)); else deleteClip(sel.t, sel.c); return; }      // the chosen clip, when the slots were what was last pressed: a return's or the master's too (BETA-18-REVIEW-3 U2, 325)
  if ((e.key === "Delete" || e.key === "Backspace") && arrange && lastPick === "points" && proj.selPts && proj.selPts.pos.size) { e.preventDefault(); if (arrWriting()) return say(WRITING_WHY.toUpperCase() + "."); arrPointsDel(); return; }      // the chosen points (530)
  if ((e.key === "Delete" || e.key === "Backspace") && arrange && ((lastPick === "point" && !(proj.selPt && lanePts(proj.selPt.t, proj.selPt.id).some((q) => q[0] === proj.selPt.pos))) || (lastPick === "item" && !arrChosen()))) {      // the timeline last pressed, its chosen thing gone since (an undo): nothing taken, neither on the timeline nor elsewhere (BETA-18-REVIEW-6 S4)
    e.preventDefault(); pointLetGo(); itemLetGo(); say("NOTHING IS CHOSEN ON THE TIMELINE."); return;
  }
  if ((e.key === "Delete" || e.key === "Backspace") && arrange && proj.selPt && lastPick === "point") { e.preventDefault(); if (arrWriting()) return say(WRITING_WHY.toUpperCase() + "."); arrPointDel(proj.selPt.t, proj.selPt.id, proj.selPt.pos); return; }      // a lane's point chosen
  if ((e.key === "Delete" || e.key === "Backspace") && arrange && lastPick === "item" && manyItems().length) { e.preventDefault(); manyDel(); return; }      // several (586)
  if ((e.key === "Delete" || e.key === "Backspace") && ui.tab === 1 && !sxOn && !(arrange && lastPick === "item") && manyNotes().length) { e.preventDefault(); notesDel(); return; }      // several notes (587)
  if ((e.key === "Delete" || e.key === "Backspace") && arrange && proj.selArr && lastPick === "item") { e.preventDefault(); if (arrWriting()) return say(WRITING_WHY.toUpperCase() + "."); send("w_arredit", proj.selArr.t, proj.selArr.at, 5, 0); itemLetGo(); say("THE ITEM IS DELETED."); return; }      // (the timeline's point and item only while the timeline was what was last pressed: a title pressed since is the effect's Delete, BETA-18-REVIEW-4 Z5, 346)
  if ((e.key === "Delete" || e.key === "Backspace") && ui.tab === 1 && proj.selNote && proj.selNote.t === sel.t && proj.selNote.c === sel.c && model && !sxOn) {      // the chosen note
    e.preventDefault();
    if (clipOf(model, sel.t, sel.c).notes.some((q) => q[0] === proj.selNote.s && q[2] === proj.selNote.p)) send("w_toggle", sel.t, sel.c, proj.selNote.s, proj.selNote.p);
    noteLetGo();
    return;
  }
  if ((e.key === "Delete" || e.key === "Backspace") && stepsOn()) { e.preventDefault(); clearSteps(seqChosen(stepTop(loT(), loC()))); return; }      // (a strip's too, on its own clip: 267)      // the chosen steps, when they were what was last chosen
  if ((e.key === "Delete" || e.key === "Backspace") && shownFx() >= 0 && ui.tab === 0) {      // a return's or the master's chosen effect, when the lane was what was last pressed, as a track's below (review 13; U2, 325)
    e.preventDefault();
    const at = shownFx();
    stripFxRemove(strip, at, stripDevName(stripPlaces(strip)[at].dev));
    return;
  }
  if ((e.key === "Delete" || e.key === "Backspace") && seldev && ui.tab === 0 && !showMaster) {      // the chosen device, if it is an effect
    e.preventDefault();
    if (tr(sel.t).type === 2 && seldev === "sound" && laysOf(sel.t, curPad()).length > 1) { layRemove(sel.t, curPad(), curLay()); return; }      // one of a pad's several layers: that layer
    if (tr(sel.t).type === 2 && (seldev === "rack" || seldev === "sound")) { padEmpty(sel.t, curPad()); return; }      // a kit's chosen pad, as in Live's Drum Rack
    if (seldev === "sound" && tr(sel.t).type !== 4) { removeDevice(sel.t); return; }      // a synth, a sampler, the audio player: taken out whole, the track left empty (a Drum Rack: from its menu)
    if (seldev.startsWith("mfx")) { mfxRemove(sel.t, +seldev.slice(3)); return; }
    if (!seldev.startsWith("ins")) { say("ONLY AN INSTRUMENT OR AN EFFECT CAN BE TAKEN OUT. SWAP THIS ONE FOR ANOTHER WITH ITS SWAP BUTTON."); return; }
    fxRemove(sel.t, +seldev.slice(3));
    return;
  }
  // The arrows go by what is in hand (docs/M0-AUDIT.md 111). A step chosen for locks: left and right choose the one
  // before and after, so one step after another is locked without the mouse leaving the knob (Shift adds it to those
  // chosen). Else, in the session: the clip slot chosen moves with them, a track left and right, a slot up and down,
  // and Enter launches it, or stops it if it plays
  if (e.key.startsWith("Arrow") && lockStep >= 0 && (e.key === "ArrowLeft" || e.key === "ArrowRight")) {
    e.preventDefault();
    const len = sxOn ? stepTop(loT(), loC()) : S.steps[0] | S.steps[1] << 8, s2 = lockStep + (e.key === "ArrowRight" ? 1 : -1);     // (a strip's: its own clip's steps, 267)
    if (s2 < 0 || s2 >= len) { say("STEP " + (lockStep + 1) + " IS THE " + (s2 < 0 ? "FIRST" : "LAST") + " OF THE CLIP."); return; }
    if (e.shiftKey) { if (!lockSet.has(s2)) lockPick(s2, true); else lockLast(s2); } else { lockNone(); lockPick(s2, false); }
    pageTo(s2 >> 4);
    send("w_lockstep", sel.c, lockStep);
    const nl = sxOn ? (clipOf(model, loT(), loC()).locks || []).filter((l) => l[0] === s2).length : S.steps[4 + s2 * 4 + 3] | 0;
    say(lockSet.size > 1 ? lockWords() + " CHOSEN: A VALUE TURNED IS LOCKED ON EACH." : "STEP " + (s2 + 1) + " CHOSEN FOR LOCKS" + (nl ? ": IT HAS " + nl + (nl > 1 ? " LOCKS." : " LOCK.") : "."));
    return;
  }
  if (e.key.startsWith("Arrow") && !arrange && !menu && (focusKind === "clip" || focusKind === "track") && sxOn) {      // a return or the master shown: its own slots, and the columns as the session draws them (P8, 360)
    e.preventDefault();
    const s = strip, k = sselOf(s);
    if (e.key === "ArrowLeft" || e.key === "ArrowRight") {
      const right = e.key === "ArrowRight";
      if (!right && s === 0) { select(7, k); focusOn("clip"); gridFocus = true; return arrowSaid(7, k); }
      const s2 = s + (right ? 1 : -1);
      if (s2 < 0 || s2 >= nStrips()) return say(SNAME[s] + " IS THE LAST COLUMN.");
      selectStrip(s2, k); focusOn("clip"); gridFocus = true; return stripArrowSaid(s2, k);
    }
    const k2 = Math.max(0, Math.min(7, k + (e.key === "ArrowDown" ? 1 : -1)));
    if (k2 === k) return;
    selectStrip(s, k2); focusOn("clip"); gridFocus = true;
    return stripArrowSaid(s, k2);
  }
  if (e.key.startsWith("Arrow") && !arrange && !menu && (focusKind === "clip" || focusKind === "track")) {
    e.preventDefault();
    if (e.key === "ArrowRight" && sel.t === 7 && nStrips() > 0) { selectStrip(0, sel.c); focusOn("clip"); gridFocus = true; return stripArrowSaid(0, sel.c); }      // (from track 8 to return A, when the returns are shown: P8)
    const t2 = Math.max(0, Math.min(7, sel.t + (e.key === "ArrowRight" ? 1 : e.key === "ArrowLeft" ? -1 : 0))), c2 = Math.max(0, Math.min(7, sel.c + (e.key === "ArrowDown" ? 1 : e.key === "ArrowUp" ? -1 : 0)));
    if (t2 === sel.t && c2 === sel.c) return;
    select(t2, c2); focusOn("clip"); gridFocus = true;
    return arrowSaid(t2, c2);
  }
  if (e.key === "Enter" && !arrange && !menu && focusKind === "clip" && lockStep < 0 && sxOn) {     // a strip's chosen clip: launched, or stopped if it plays (267)
    e.preventDefault();
    const k = sselOf(strip), on = stripSt(strip).clip === k;
    send("w_sclip", strip, on ? 1 : 0, k);
    say(on ? SNAME[strip] + " STOPS." : SNAME[strip] + ": " + sclipName(strip, k).toUpperCase() + " LAUNCHED.");
    return;
  }
  if (e.key === "Enter" && !arrange && !menu && focusKind === "clip" && lockStep < 0) {
    e.preventDefault();
    const on = tr(sel.t).clip === sel.c;
    send("w_launch", sel.t, on ? -1 : sel.c);
    say(on ? trackName(sel.t) + " STOPS." : trackName(sel.t) + ": " + (slotName(sel.t, sel.c) || "SLOT " + (sel.c + 1)) + " LAUNCHED.");
    return;
  }
  if (e.key === "Tab") { e.preventDefault(); if (lastHalf === "upper" && !PHONE) tabViews(); else { ui.tab = ui.tab ? 0 : 1; keep(); } return; }      // what was last worked in: SESSION and ARRANGE, or the devices and the clip's notes (510)
  if (e.key === "F2" && sxOn) { e.preventDefault(); say(SNAME[strip] + " KEEPS ITS OWN NAME. ITS CLIPS ARE RENAMED FROM THEIR SLOT'S RIGHT-CLICK."); return; }
  if (e.key === "F2") { e.preventDefault(); if (arrange) rename(sel.t, 0, ARY[sel.t] + ((ARH - HEAD) >> 1)); else rename(sel.t, Math.min(sel.t * CW, W - 88), SY); return; }
  if (sxOn && (e.key === "z" || e.key === "x" || KEYS.includes(e.key.toLowerCase()) || (e.key >= "1" && e.key <= "7") || (isBrackish(sel.t) && e.key >= "0" && e.key <= "9"))) {     // the computer's keys play notes: a strip plays none, and never the track behind it (267)
    if (!e.repeat) say(sxWho() + " PLAYS NO NOTES: THE KEYS PLAY A TRACK. CHOOSE ONE TO PLAY IT.");
    return;
  }
  if ((e.key === "z" || e.key === "x") && !e.repeat) {   // Z and X: the computer's keys an octave down or up, as in Live
    octBy(e.key === "x" ? 1 : -1);
    say("THE KEYS A TO K NOW PLAY FROM " + noteSaid(kbBase() + 12 * kbOct).toUpperCase() + ". Z IS AN OCTAVE DOWN, X AN OCTAVE UP.");
    return;
  }
  if (e.key >= "1" && e.key <= "7" && !e.repeat && isStrum(sel.t) && par.get(16)) {      // STRUM: 1 to 7 fret the chord on that degree of the track's scale, as its seven keys and the Move's chord pads do
    const v = stDegChord(+e.key - 1);
    if (v < 0) { say("THE SCALE HAS FEWER NOTES."); return; }
    setInt(2, par.get(16), v); say("CHORD " + stChordName(v) + ".");
    return;
  }
  if (bkKey(e)) return;                                 // BRACKISH: 1 to 8 its tanks, 9 NUDGE, 0 DICE (757)
  const i = KEYS.indexOf(e.key.toLowerCase());
  const code = e.code || e.key;
  if (i < 0 || e.repeat || held.has(code)) return;
  const kit = tr(sel.t).type === 2, pitch = (kit ? 36 + rackBank * 16 : kbBase() + 12 * kbOct) + i;      // a kit: the pads of the bank shown
  noteIs(pitch);
  if (kit) send("w_padsel", sel.t, pitch - 36);
  held.set(code, [sel.t, pitch]);
  handDown(sel.t, pitch);
  if (S.seq[sel.t] === 2) { dropNote(sel.t, pitch); return; }     // into the polygon
  noteFlash();
  send("w_pad", sel.t, pitch, 100);
});
addEventListener("keyup", (e) => { bkUp(e.code || e.key); const h = held.get(e.code || e.key); if (h) { held.delete(e.code || e.key); handUp(h[0], h[1]); send("w_pad", h[0], h[1], 0); } });
addEventListener("resize", fit);
if (document.documentElement.classList.contains("home")) new ResizeObserver(() => fit()).observe(document.body);      // (the safe area may change a moment after the window has: the iPad turned, 701)
fit();
requestAnimationFrame(frame);

// ?selftest&shots: the devices' pictures taken by themselves once the page is in (fdSelfTest.shots)
if (window.fdSelfTest && new URLSearchParams(location.search).has("shots")) {
  const go = setInterval(() => { if (S && view === "main" && CAT) { clearInterval(go); setTimeout(() => window.fdSelfTest.shots().then((r) => { window.fdSelfTest.shotsResult = r; console.log("shots", r); }), 1500); } }, 500);
}
