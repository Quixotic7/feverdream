// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let status = "";
// ---------------------------------------------------------------- routes: where each track's sound and notes go
// A grid, a row a track. On the left, where its sound goes: the master, or into another track before that track's
// effects; one place, so a click moves it. On the right, which other track's instrument its notes play as well.
// The engine checks every change (core/model.c, m_route_why) and refuses, in words, one that would make a loop.
// The routes (docs/M0-AUDIT.md 17, 31). A row a track. Where its sound goes and which tracks its notes also play,
// as before; then the three ends outside the engine: its notes out as MIDI, which keys from outside it plays, and
// whether it hears the sound coming in.
const notesFrom = (t) => (model ? model.tracks.map((k, i) => (i !== t && (evsOf(k) >> t) & 1 && k.type !== 3 && k.type !== 4 ? i : -1)).filter((i) => i >= 0) : []);      // the tracks whose notes also play this one
// The In/Out section of a track (docs/M0-AUDIT.md 126), laid out as Live's: where its input comes from, whether that
// is heard, and where its sound goes. An instrument's shows its notes' two ends instead of the first two
function audioFromMenu(t, x, y) {
  const name = trackName(t), a = afOf(t);
  const pick = (v, words) => async () => {
    const forProj = proj;
    if (v <= 2 && !engine && monOf(t) === 1 && !(await micOpen())) return;
    if (forProj !== proj) return otherSaid();
    send("w_audiofrom", t, v, -1);
    say(name + (tr(t).type === 3 ? " NOW RECORDS " : " NOW TAKES IN ") + words + (monOf(t) === 0 && v !== 3 ? ". IT IS NOT HEARD THROUGH " + name + ": MONITOR IS OFF." : "."));
  };
  openMenu(x, y, "AUDIO FROM", [
    { label: "EXT. IN", on: a === 0, tip: "The sound coming in from outside, both sides as one: a microphone or a line", pick: pick(0, "THE INPUT") },
    { label: "EXT. IN LEFT", on: a === 1, tip: "The input's left side alone: a guitar or a microphone plugged into one side", pick: pick(1, "THE INPUT'S LEFT SIDE") },
    { label: "EXT. IN RIGHT", on: a === 2, tip: "The input's right side alone", pick: pick(2, "THE INPUT'S RIGHT SIDE") },
    { label: "RESAMPLING", on: a === 3, tip: "What Feverdream itself plays, every track together, before the master's level. It is recorded and never heard through the track", pick: pick(3, "THE MIX") },
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((i) => i !== t && tr(i).type !== 4).map((i) => ({ label: (i + 1) + " " + trackName(i), on: a === 4 + i,
      tip: trackName(i) + " as it leaves its fader. It goes on playing where it does; " + name + " takes a copy", pick: pick(4 + i, trackName(i)) })),
    { label: "NO INPUT", on: a === AF_NONE, tip: name + " has no input of its own. A track sent into it with Audio To is still heard through it" + (tr(t).type === 3 ? ", and recorded" : ""), pick: () => { send("w_audiofrom", t, AF_NONE, -1); say(name + " HAS NO INPUT OF ITS OWN NOW."); } }]);
}
function monitorSet(t, m) {
  const name = trackName(t), audio = tr(t).type === 3, ext = afOf(t) <= 2 && (audio ? m > 0 : m === 1);     // (on a track with notes, only IN lets its audio input in)
  const go = async () => {
    const forProj = proj;
    if (ext && !engine && !(await micOpen())) return;
    if (forProj !== proj) return otherSaid();
    send("w_audiofrom", t, -1, m);
    const j = S.state[8] | 0, howl = ext && engine && (j & 32) > 0 && ((j & 128) > 0 || !(j & 64));
    say(name + ": MONITOR " + MON_WORD[m] + (!audio ? (m === 0 ? ". IT HEARS NO MIDI FROM; THE CONTROL CHANNEL STILL PLAYS IT WHILE IT IS CHOSEN." : m === 1 ? ". IT ALWAYS HEARS ITS MIDI FROM" + (afOf(t) !== AF_NONE ? ", AND ITS AUDIO INPUT." : ".") : ". IT HEARS ITS MIDI FROM WHILE IT IS THE CHOSEN TRACK.")
      : m === 0 ? ". ITS INPUT IS NOT HEARD THROUGH IT, AND IS STILL RECORDED." : m === 1 ? ". ITS INPUT IS ALWAYS HEARD THROUGH IT." : ". ITS INPUT IS HEARD WHILE IT RECORDS.")
      + (howl ? " " + engineName() + " IS ON ITS OWN SPEAKER BESIDE ITS MICROPHONE: IT WILL HOWL UNLESS ITS VOLUME IS LOW." : ext ? " USE HEADPHONES: A SPEAKER NEAR A MICROPHONE HOWLS." : ""));
  };
  go();
}
function audioToMenu(t, x, y) {
  const name = trackName(t), k = model.tracks[t], outs = outsOf(k), mst = toMaster(k);
  openMenu(x, y, "AUDIO TO", [                          // each a place of its own: as many as wanted, the master among them (docs/M0-AUDIT.md 136)
    { label: "MASTER", on: mst, tip: mst ? name + "'s sound goes to the master" + (outs ? ". Click to take it away, so it is heard only through the tracks it goes into" : "") : "Send " + name + "'s sound to the master as well",
      pick: () => routeSound(t, -1, mst) },
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((i) => i !== t && tr(i).type !== 4).map((i) => ({ label: (i + 1) + " " + trackName(i), on: ((outs >> i) & 1) > 0,
      tip: (outs >> i) & 1 ? name + "'s sound goes into " + trackName(i) + ". Click to stop that" : "Send " + name + "'s sound into " + trackName(i) + " as well, before its effects: heard through it, and recorded by it if it is an audio track",
      pick: () => routeSound(t, i, ((outs >> i) & 1) > 0) }))]);
}
function routeSound(t, d, on) {                         // one place a track's sound goes, made or taken away: d -1 the master
  const name = trackName(t), k = model.tracks[t], far = d >= 0 ? trackName(d) : "";
  if (d < 0 && on && !outsOf(k)) { say(name + "'S SOUND GOES NOWHERE ELSE: SEND IT INTO A TRACK FIRST, THEN TAKE THE MASTER AWAY."); return; }
  send("w_route", t * 4 + 3, d >= 0 ? d * 4 + 2 : 32, on ? 0 : 2);     // (a loop is refused by the engine, in words)
  const outs = outsOf(k) & ~(d >= 0 && on ? 1 << d : 0), left = bitsOf(outs).map((i) => trackName(i));
  say(d < 0 ? (on ? name + " NO LONGER GOES TO THE MASTER: IT IS HEARD THROUGH " + left.join(" AND ") + "." : name + " GOES TO THE MASTER AS WELL.")
    : on ? name + " NO LONGER GOES INTO " + far + (outs || !toMaster(k) ? "." : ": IT GOES TO THE MASTER.") : name + " ALSO GOES INTO " + far + (tr(d).type === 3 ? ", WHICH RECORDS IT." : "."));
}
function drawIO(t, x, y0) {
  const T = tr(t), k = model && model.tracks[t], c = tcol(t), name = trackName(t), audio = T.type === 3, w = CW - 5, mx = Math.min(x, W - 130) + OX;
  rect(x, y0, CW, 1, LINE);
  if (!k || T.type === 4) return;
  // a field that opens a list. ch: the channel under it, as Live stacks them (a field of its own); light: MIDI From's light at its left
  const at = (i) => y0 + 4 + i * 22 + (i > 0 ? 13 : 0);
  const arrow = (ax, ay, ov) => { rect(ax - 6, ay + 4, 5, 1, ov ? INK : DIM); rect(ax - 5, ay + 5, 3, 1, ov ? INK : DIM); rect(ax - 4, ay + 6, 1, 1, ov ? INK : DIM); };
  const field = (fx, fy, fw, value, lit, tip, click) => {
    const ov = hit(fx, fy, fw, 11, { tip: tip + ". Click to choose", click: () => click(mx, fy + 12) });
    fillr(fx, fy, fw, 11, ov ? GREY : OFF);
    text(fx + 3, fy + 2, dots(value, fw - 12), lit ? c : INK);
    arrow(fx + fw, fy, ov);
  };
  const cell = (i, label, value, lit, tip, click, ch, light) => {
    const yy = at(i), lx = light === undefined ? 0 : 6;
    text(x + 3, yy, fitw(label, w), DIM);
    if (light !== undefined) fillr(x + 2, yy + 12, 4, 4, light ? c : OFF);
    field(x + 2 + lx, yy + 8, w - lx, value, lit, tip, click);
    if (ch) field(x + 2 + lx, yy + 21, w - lx, ch.value, ch.lit, ch.tip, ch.click);
  };
  const chWord = (n, none) => !n ? none : n === MPE ? "MPE" : tw("CHANNEL " + n) <= w - 18 ? "CHANNEL " + n : "CH " + n;
  // five rows at the same height on every track: an audio track has no notes, so its first and last are bare
  const outs = bitsOf(outsOf(k)), mst = toMaster(k), sent = sentTo(t), a = afOf(t), m = monOf(t), mi = k.mi | 0, mo = k.mo | 0, from = notesFrom(t), src = k.mfrom || "", dst = k.mto || "";
  if (!audio)
    cell(0, "MIDI FROM", src ? devWord(src) : "ALL INS", !!src, name + " hears MIDI from " + (src ? devWord(src).toLowerCase() : "every device") + (mi ? " on channel " + mi : "") + ", " + ["never (Monitor OFF)", "always (Monitor IN)", "while it is the chosen track (Monitor AUTO)"][m] + (from.length ? ", and the notes of " + from.map((i) => trackName(i)).join(" and ") : ""),
      (px, py) => midiDevMenu(t, 0, px, py), { value: chWord(mi, tw("ALL CHANNELS") <= w - 18 ? "ALL CHANNELS" : "ALL CH"), lit: mi > 0, tip: "The channel " + name + " hears", click: (px, py) => midiChMenu(t, 0, px, py) }, heardLit(t));
  cell(1, "AUDIO FROM", afWord(t), a > 0 && a !== AF_NONE, audio ? name + " takes its input from " + recWords(t).toLowerCase() + (sent.length ? " (" + sent.map((i) => trackName(i)).join(" and ") + " sent into it)" : "") + ": that is what it records"
    : name + " can take in " + (a === AF_NONE ? "nothing of its own" : a >= 4 ? trackName(a - 4) : AF_SAY[Math.min(a, 3)].toLowerCase()) + ", heard through its effects when Monitor is IN", (px, py) => audioFromMenu(t, px, py));
  {
    // three buttons as wide as their words, sharing what is left over; on a narrow column, their first letters
    const yy = at(2), words = ["IN", "AUTO", "OFF"], need = words.reduce((n, wd) => n + tw(wd) + 2, 0), spare = w - 4 - need, short = spare < 0;
    const bws = words.map((wd) => short ? Math.floor((w - 4) / 3) : tw(wd) + 2 + Math.floor(spare / 3));
    text(x + 3, yy, "MONITOR", DIM);
    [[1, "IN", audio ? "its input always heard through " + name : "its MIDI From always heard, and its audio input"], [2, "AUTO", audio ? "its input heard through " + name + " while it records" : "its MIDI From heard while it is the chosen track"],
     [0, "OFF", audio ? "its input not heard through " + name + ", and still recorded" : "its MIDI From not heard; the control channel still plays it while it is chosen"]]
      .forEach(([v, label, tip], i) => button(x + 2 + bws.slice(0, i).reduce((n, b) => n + b + 2, 0), yy + 8, bws[i], 11, short ? label[0] : label, m === v, { tip: "Monitor " + label + ": " + tip, click: () => monitorSet(t, v) }, c));
  }
  cell(3, "AUDIO TO", !outs.length ? "MASTER" : outs.length === 1 && !mst ? outs[0] + 1 + " " + trackName(outs[0]) : (mst ? ["M"] : []).concat(outs.map((i) => i + 1)).join("+"), outs.length > 0,
    name + "'s sound goes to " + (mst ? ["the master"] : []).concat(outs.map((i) => trackName(i))).join(" and "), (px, py) => audioToMenu(t, px, py));
  if (!audio)
    cell(4, "MIDI TO", dst ? devWord(dst) : mo ? "EVERY OUTPUT" : "NONE", mo > 0, name + "'s notes " + (mo ? "go out to " + (dst ? devWord(dst).toLowerCase() : "every MIDI output") + " " + moSay(mo) : "stay inside Feverdream"),
      (px, py) => midiDevMenu(t, 1, px, py), { value: chWord(mo, "NONE"), lit: mo > 0, tip: "The channel " + name + "'s notes go out on", click: (px, py) => midiChMenu(t, 1, px, py) });
}
// the input stays open while a track hears it; with nothing hearing it and nothing recording it, it is let go
function inputWatch() {
  if (engine || !model) return;
  const hears = model.tracks.some((k) => k.ain);
  if (!hears && mic && recState() === 0) micClose();
}
function drawRoutes() {
  // MIDI From (a light, its source, its channel) comes before MIDI To (its device, its channel), as Live's In/Out
  const y0 = TABY + TABH + 5, rh = Math.max(11, Math.min(16, Math.floor((BOT - y0 - 34) / 8))), sw = 50, chw = 22, lw = 7, fw = 58, mw = 30, cw = Math.max(14, Math.min(28, Math.floor((W - 96 - 44 - lw - 2 * (sw + chw) - 12 - fw - mw - 4) / 17)));
  const lx = 92, nx = lx + 9 * cw + 12, lgx = nx + 8 * cw + 2, kx = lgx + lw, kcx = kx + sw, ox2 = kcx + chw + 10, ocx = ox2 + sw, ix = ocx + chw + 10, mx2 = ix + fw + 2, ty = (rh - 9) >> 1, port = (t, k2) => t * 4 + k2;
  const RX = OX;                                        // (where this is drawn: a list opened from it opens under the cell, wherever the browser's edge is)
  text(lx, y0, "ITS SOUND GOES TO", DIM); text(nx, y0, "ITS NOTES ALSO PLAY", DIM); text(lgx, y0, "MIDI FROM", DIM); text(ox2, y0, "MIDI TO", DIM);
  for (let d = 0; d <= 8; d++) text(lx + d * cw + (d ? ((cw - 8) >> 1) : 1), y0 + 10, d ? d : cw >= 22 ? "MST" : "M", d ? tcol(d - 1) : INK);
  for (let d = 1; d <= 8; d++) text(nx + (d - 1) * cw + ((cw - 8) >> 1), y0 + 10, d, tcol(d - 1));
  text(kx + 2, y0 + 10, "SOURCE", INK); text(kcx + 2, y0 + 10, "CH", INK); text(ox2 + 2, y0 + 10, "DEVICE", INK); text(ocx + 2, y0 + 10, "CH", INK); text(ix, y0, "ITS INPUT", DIM); text(ix + 2, y0 + 10, "AUDIO FROM", INK); text(mx2 + 2, y0 + 10, "MON", INK);
  const cell = (cx, y, w, label, lit, c, o) => {
    const over = hit(cx, y, w - 2, rh - 2, o);
    fillr(cx, y, w - 2, rh - 2, lit ? c : over ? GREY : OFF);
    if (over) box(cx, y, w - 2, rh - 2, INK);
    if (label) text(cx + 3, y + ty, fitw(label, w - 6), lit ? PAPER : over ? INK : DIM);
  };
  for (let t = 0; t < 8; t++) {
    const y = y0 + 21 + t * rh, k = model.tracks[t], name = names[t] || "TRACK " + (t + 1), c = tcol(t), outs = outsOf(k), mst = toMaster(k), evs = evsOf(k), audio = k.type === 3, mo = k.mo | 0, mi = k.mi | 0;
    ntext(4, y + ty, (t + 1) + " " + name.slice(0, 11), t === sel.t ? INK : c);
    for (let d = 0; d <= 8; d++) {
      const cx = lx + d * cw, me = d ? ((outs >> (d - 1)) & 1) > 0 : mst, far = d ? names[d - 1] || "TRACK " + d : "";
      if (d === t + 1) { fillr(cx, y, cw - 2, rh - 2, WELL); continue; }      // a track cannot feed itself
      // each cell a place of its own: the master and any of the others at once (docs/M0-AUDIT.md 136)
      cell(cx, y, cw, "", me, c, { tip: me ? (d ? name + "'s sound goes into " + far + ", before " + far + "'s effects. Click to stop that" : name + "'s sound goes to the master" + (outs ? ". Click to take it away: heard only through the tracks it goes into" : ""))
        : d ? "Send " + name + "'s sound into " + far + " as well, before " + far + "'s effects" : "Send " + name + "'s sound to the master as well",
        click: () => routeSound(t, d - 1, me) });
    }
    for (let d = 1; d <= 8; d++) {
      const cx = nx + (d - 1) * cw, me = ((evs >> (d - 1)) & 1) > 0, far = names[d - 1] || "TRACK " + d;
      if (d === t + 1 || audio) { fillr(cx, y, cw - 2, rh - 2, WELL); continue; }      // itself; or an audio track, which has no notes
      cell(cx, y, cw, "", me, c, { tip: me ? name + "'s notes also play " + far + "'s instrument. Click to stop that" : "Let " + name + "'s notes play " + far + "'s instrument as well as its own",
        click: () => { send("w_route", port(t, 1), port(d - 1, 0), me ? 0 : 2); say(me ? name + "'S NOTES NO LONGER PLAY " + far + "." : name + "'S NOTES NOW ALSO PLAY " + far + "."); } });
    }
    if (audio) fillr(lgx, y, ix - lgx - 10, rh - 2, WELL);      // an audio track has no notes to take in or send out
    else {
      const src = k.mfrom || "", dst = k.mto || "";
      const pcell = (cx, w, label, lit, o) => { cell(cx, y, w, "", lit, c, o); text(cx + 3, y + ty, dots(label, w - 5), lit ? PAPER : DIM); };
      fillr(lgx, y + ((rh - 2) >> 1) - 2, 4, 4, heardLit(t) ? c : OFF);       // MIDI from outside came in for it just now
      pcell(kx, sw, src ? devWord(src) : "ALL INS", !!src, { tip: name + " hears MIDI from " + (src ? devWord(src).toLowerCase() : "every device") + ", " + ["never (Monitor OFF)", "always (Monitor IN)", "while it is the chosen track (Monitor AUTO)"][monOf(t)] + ". Click to choose the device", click: () => midiDevMenu(t, 0, RX + kx, y + rh) });
      pcell(kcx, chw, mi ? String(mi) : "ALL", mi > 0, { tip: mi ? name + " hears channel " + mi : name + " hears every channel", click: () => midiChMenu(t, 0, RX + kcx, y + rh) });
      pcell(ox2, sw, dst ? devWord(dst) : mo ? "EVERY OUTPUT" : "NONE", mo > 0, { tip: mo ? name + "'s notes go out to " + (dst ? devWord(dst).toLowerCase() : "every MIDI output") + " " + moSay(mo) : name + "'s notes stay inside Feverdream. Click to choose a device", click: () => midiDevMenu(t, 1, RX + ox2, y + rh) });
      pcell(ocx, chw, mo ? (mo === MPE ? "MPE" : String(mo)) : "-", mo > 0, { tip: mo ? (mo === MPE ? "MPE: each note on a channel of its own" : "Channel " + mo) : "No channel: nothing goes out", click: () => midiChMenu(t, 1, RX + ocx, y + rh) });
    }
    if (k.type === 4) { fillr(ix, y, fw - 2, rh - 2, WELL); fillr(mx2, y, mw - 2, rh - 2, WELL); }
    else {                                              // its own input and when it is heard: the In/Out section's two, here as well (docs/M0-AUDIT.md 127)
      const af = afOf(t), mon = monOf(t);
      cell(ix, y, fw, afWord(t), af > 0 && af !== AF_NONE, c, { tip: name + "'s input is " + (af === AF_NONE ? "nothing of its own" : af >= 4 ? trackName(af - 4) : AF_SAY[af].toLowerCase()) + (audio ? ": what it records" : ", heard through its effects when its monitor is IN") + ". Click to choose",
        click: () => audioFromMenu(t, RX + ix - 20, y + rh) });
      cell(mx2, y, mw, MON_WORD[mon], mon > 0, c, { tip: "Monitor " + MON_WORD[mon] + ": " + (audio ? (mon === 1 ? "its input always heard" : mon === 2 ? "its input heard while it records" : "its input not heard") : mon === 1 ? "its MIDI From always heard, and its audio input" : mon === 2 ? "its MIDI From heard while it is the chosen track" : "its MIDI From not heard") + ". Click to choose",
        click: () => openMenu(RX + mx2 - 30, y + rh, "MONITOR", [[1, "IN", audio ? "Always heard through " + name + ". Use headphones: a speaker near a microphone howls" : "Its MIDI From always heard, chosen or not, and its audio input"], [2, "AUTO", audio ? "Heard through " + name + " while it records" : "Its MIDI From heard while it is the chosen track"], [0, "OFF", audio ? "Not heard through " + name + ", and still recorded" : "Its MIDI From not heard; the control channel still plays it while it is chosen"]]
          .map(([v, label, tip]) => ({ label, on: mon === v, tip, pick: () => monitorSet(t, v) }))) });
    }
  }
  const hint = !engine && model.tracks.some((k) => k.ain) && !mic ? "A TRACK IS SET TO HEAR THE INPUT, BUT THIS PAGE HAS NOT BEEN LET TO HEAR IT YET: CLICK ITS INPUT AND CHOOSE AGAIN."
    : "SOUND AND NOTES CAN GO TO SEVERAL PLACES AT ONCE. A ROUTE THAT WOULD MAKE A LOOP IS REFUSED.";
  text(4, y0 + 23 + 8 * rh, fitw(hint, W - 8), DIM);
}
// ---------------------------------------------------------------- the lower part: the devices, or the clip's notes
// Its top row holds the two tabs and is the handle that sizes it.
function drawBottom() {
  const c = showMaster ? SCOL[strip] : tcol(sel.t), what = showMaster ? SNAME[strip] + "  " + sclipName(strip, sselOf(strip)) : (names[sel.t] || "") + "  " + clipName(sel.t, sel.c);
  stepsPads(kit);
  rect(0, TABY, W, 1, LINE);
  dith(0, TABY + 1, W, TABH - 1, "d25");
  // Its handle is the line along its top, four dots tall, and no more (docs/M0-AUDIT.md 60): it was the whole row of
  // tabs, so the pointer became a resizing one in every gap between and beside the tabs, and flashed as it crossed them.
  // It is six dots tall since 714, and a handle is drawn in the free middle of the tab row, as tall as the row: an iPad's
  // pointer never changes its shape, so what can be dragged has to be seen, and be large enough to be hit.
  const itc = arrChosen(), itw = itc && itc.t === sel.t && itc.clip === sel.c ? itemWords(itc.t, itc) + "  " + (itc.own ? "OWN" : "LINKED") : "";      // an item chosen on the timeline: its name and whether it is linked (the arranger's notes 1)
  const sized = { id: "lowerEdge", tip: "Drag to resize this part. Double-click for its usual height", cursor: "ns-resize", start: () => BOT - TABY, drag: (d, v0) => { ui.botH = Math.max(60, v0 - d.dy); }, dbl: () => { ui.botH = 212; } };
  const hx0 = 2 + 3 * 58 + 6, hroom = W - cased(() => tw(itw || what)) - 16 - hx0, hw = Math.min(64, hroom), hx = hx0 + ((hroom - hw) >> 1);      // the handle, between the tabs and the name; no room for one as wide as a finger: none
  const over = grip(0, TABY - 4, W, 6, sized), overH = hw >= 24 && grip(hx, TABY - 4, hw, TABH + 4, sized), lit = edgeOn(over || overH, "lowerEdge"), held = lit && !!drag;
  ["DEVICES", "CLIP", "ROUTES"].forEach((nm, i) => {
    rect(2 + i * 58, TABY + 1, 56, TABH - 1, PAPER);
    button(2 + i * 58, TABY + 1, 56, TABH - 1, nm, ui.tab === i, { tip: [ui.tab === 0 ? "The chosen track's devices are shown" : "Show the chosen track's devices. Tab", ui.tab === 1 ? (showMaster ? "The chosen clip is shown: its lanes of locks" : "The chosen clip is shown: its notes, or on an audio track its sound") : showMaster ? "Show the chosen clip: its lanes of locks. Tab" : "Show the chosen clip: its notes, or on an audio track its sound. Tab",     // (a return's or the master's: the design session's words, 282)
      ui.tab === 2 ? "Where each track's sound and notes go is shown" : "Show where each track's sound and notes go"][i], click: () => { ui.tab = i; } }, [ACC.dev, ACC.clip, ACC.mix][i]);
  });
  box(0, TABY, W, BOT - TABY + 1, fade([ACC.dev, ACC.clip, ACC.mix][ui.tab] || ACC.dev, 0.45));      // the part's own colour round it
  if (itw) cased(() => { rect(W - tw(itw) - 10, TABY + 1, tw(itw) + 8, TABH - 1, c); text(W - tw(itw) - 6, TABY + 3, itw, PAPER); });
  else cased(() => { rect(W - tw(what) - 10, TABY + 1, tw(what) + 8, TABH - 1, PAPER); text(W - tw(what) - 6, TABY + 3, what, c); });
  if (hw >= 24) {                                       // the handle: three lines to hold it by; under the pointer framed, held filled with the track's colour
    fillr(hx, TABY + 1, hw, TABH - 1, held ? c : lit ? OFF : PAPER);
    if (lit && !held) box(hx, TABY + 1, hw, TABH - 1, INK);
    for (let i = 0; i < 3; i++) rect(hx + (hw >> 1) - 9, TABY + 3 + i * 3, 18, 1, held ? PAPER : lit ? INK : DIM);
  }
  if (lit) rect(0, TABY - 1, W, 3, c);                  // the whole edge, over the part's own frame, which had covered it (714)
  if (ui.tab === 0) { drawBar(); drawStrip(); } else if (ui.tab === 2) { if (showMaster) text(6, BARY + 8, "A RETURN AND THE MASTER HAVE NO ROUTES OF THEIR OWN: THE TRACKS' SENDS COME TO THE RETURNS, AND EVERYTHING TO THE MASTER.", DIM); else drawRoutes(); }
  else { inkTo(GREY); drawClip(); inkTo(INK); }      // the editor's own lines are quiet; its notes carry the colour
}
// A clip's live functions, in the clip editor's left column: a chain that changes the notes as they play, top to
// bottom, while the notes stay as written. A row is a function: its power, its name (click for a list: move it, swap
// it, take it out) and its amount (drag). The dashed row adds one.
const SXFN = new Set(["QUANTIZE", "HUMANIZE", "SWING", "LENGTH"]);     // the functions a return's clip has: those that move a step and its hold (the design session's Q3; 280)
function drawFns(t, c, y, bottom, col, ox) {
  const isx = t < 0, F = (isx ? sxView(-1 - t).fns : S.fns) || [0], n = F[0], RH = 12, kinds = FNINFO.map((k, j) => [k, j]).slice(1).filter(([k]) => !isx || SXFN.has(k.name));
  if (bottom - y < 22 || !FNINFO.length) return;
  text(3, y, "FUNCTIONS", DIM);
  let ry = y + 10;
  for (let i = 0; i < n; i++, ry += RH) {
    if (ry + RH > bottom) { text(60, y, "+" + (n - i), DIM); return; }      // no room for the rest: make this part taller
    const o = 1 + i * 4, kind = F[o], on = !F[o + 1], amt = (F[o + 2] | F[o + 3] << 8) << 16 >> 16, q = FNINFO[kind] || FNINFO[0];
    const val = q.min < 0 && amt > 0 ? "+" + amt : String(amt), ink = on ? PAPER : INK;
    if (on) rect(3, ry, 80, RH - 1); else box(3, ry, 80, RH - 1);
    const op = hit(3, ry, 13, RH - 1, { tip: q.name + (on ? " is on. Click to switch it off" : " is off. Click to switch it on"), click: () => send("w_fn", t, c, 4, i, on ? 0 : 1) });
    const onm = hit(16, ry, 41, RH - 1, { tip: q.name + " " + val + ", function " + (i + 1) + " of " + n + ". Click to move it, swap it or take it out",
      click: () => openMenu(ox + 16, ry + RH, q.name, [
        ...(i > 0 ? [{ label: "MOVE IT UP", pick: () => send("w_fn", t, c, 2, i, i - 1) }] : []), ...(i < n - 1 ? [{ label: "MOVE IT DOWN", pick: () => send("w_fn", t, c, 2, i, i + 1) }] : []),
        { label: "TAKE IT OUT", pick: () => send("w_fn", t, c, 1, i, 0) },
        ...kinds.map(([k, j]) => ({ label: "MAKE IT " + k.name, on: j === kind, pick: () => send("w_fn", t, c, 5, i, j) }))]) });
    const ov = hit(57, ry, 26, RH - 1, { tip: q.name + " " + val + ". Drag up or right for more, down or left for less", start: () => amt, drag: (d, v0) => send("w_fn", t, c, 3, i, v0 + Math.round(upOf(d) / 2)) });
    if (op) rect(3, ry, 13, RH - 1, col); if (onm) rect(16, ry, 41, RH - 1, col); if (ov) rect(57, ry, 26, RH - 1, col);
    box(6, ry + 4, 6, 5, op ? PAPER : ink); rect(8, ry + 4, 2, 1, op ? col : on ? INK : PAPER); rect(8, ry + 2, 2, 4, op ? PAPER : ink);
    text(18, ry + 2, q.label, onm ? PAPER : ink);
    text(81 - tw(val), ry + 2, val, ov ? PAPER : ink);
  }
  if (n < 6 && ry + RH <= bottom) {
    const oa = hit(3, ry, 80, RH - 1, { tip: isx ? "Add a live function. It moves the steps and how long their locks hold as they play; the steps stay as written" : "Add a live function. It changes the notes as they play; the notes stay as written",
      click: () => openMenu(ox + 3, ry + RH, "ADD A FUNCTION", kinds.map(([k, j]) => ({ label: k.name, pick: () => send("w_fn", t, c, 0, 0, j) }))) });
    for (let x = 3; x < 83; x += 4) { rect(x, ry, 2, 1, oa ? col : GREY); rect(x, ry + RH - 2, 2, 1, oa ? col : GREY); }
    rect(3, ry, 1, RH - 1, oa ? col : GREY); rect(82, ry, 1, RH - 1, oa ? col : GREY);
    text(40, ry + 2, "+", oa ? col : INK);
  }
}
// The clip editor. Notes sit on steps: across is the clip's steps, up and down is pitch (a kit: its pads). Click an
// empty place for a note and a note to take it out; drag a note sideways for its length. The lane underneath is each
// step's velocity. The wheel or the middle button moves the view.
let rollTop = 0, rollX = 0, rollWide = false;            // (rollWide: the notes run on past the right edge, so on a screen for fingers a bar lies under them, 790)
const ORDW = ["root", "2nd", "3rd", "4th", "5th", "6th", "7th", "8th", "9th", "10th", "11th", "12th"];
// An audio track's clip: its sound large, the stretch of it that plays, and how long that stretch lasts.
// What can be done to an audio clip's sound (docs/M0-AUDIT.md 121): the list a right-click on its picture opens, and SOUND at the left
function audioSoundEdit(t, c, what) {
  send("w_aedit", t, c, what); resyncSoon();
  say(what ? "MAKING CLIP " + (c + 1) + "'S SOUND AS LOUD AS IT CAN BE. THE NEW SOUND IS THE PROJECT'S OWN; THE OLD ONE IS NOT TOUCHED, AND UNDO GOES BACK TO IT." : "TRIMMING CLIP " + (c + 1) + "'S SOUND TO THE STRETCH IT PLAYS. THE NEW SOUND IS THE PROJECT'S OWN; THE OLD ONE IS NOT TOUCHED, AND UNDO GOES BACK TO IT.");
}
function audioMenu(t, c) {
  const q = clipOf(model, t, c);
  if (!q.au) return;
  const path = (model.tracks[t].sounds || [])[q.au[0] - 1] || "";
  openMenu(mouse.x, mouse.y, clipName(t, c), [
    ...(path ? [{ label: "FIND IN BROWSER", tip: "Open the browser at the folder this sound's file lies in, with it chosen", pick: () => soundFind({ path, name: soundName(CAT, path) }) }] : []),
    { label: "TRIM TO THE STRETCH", tip: "Cut away what lies before the stretch's start and after its end: the clip's sound is then just what it plays. The new sound is kept with the project in a place of its own; other clips that play the old one are left alone. Undo goes back", pick: () => audioSoundEdit(t, c, 0) },
    { label: "NORMALIZE", tip: "Make the clip's sound as loud as it can be without clipping. The new sound is kept with the project in a place of its own; the file it came from is not touched. Undo goes back", pick: () => audioSoundEdit(t, c, 1) },
    { label: "SLICE TO KIT...", tip: "Cut the stretch into equal slices, a pad of a kit each, with a clip of notes on the kit's track that plays them in order: the same sound, now in pieces to play and rearrange", pick: () => setTimeout(() => sliceAsk(t, c), 0) }]);
}
// An audio clip's stretch sliced onto a kit (docs/M0-AUDIT.md 122): how many slices, then which track. The slices
// are equal and fall on steps, so only counts that divide the clip's length are offered. The track is a kit already
// (its first pads are given the slices) or one with no instrument (it becomes a kit). The notes go in the first of
// the kit's clips that holds nothing, the row of the audio clip if that one is free.
function sliceAsk(t, c) {
  const q = clipOf(model, t, c), ns = [2, 4, 8, 16, 32].filter((n) => q.len % n === 0);
  if (!q.au) return;
  if (!ns.length) return say("CLIP " + (c + 1) + " LASTS " + q.len + " STEPS, WHICH NO COUNT OF SLICES DIVIDES EVENLY. GIVE IT A LENGTH OF WHOLE BEATS FIRST.");
  openMenu(mouse.x, mouse.y, "HOW MANY SLICES", ns.map((n) => ({ label: n + " SLICES", tip: n + " slices, each " + (q.len / n) + (q.len / n === 1 ? " step" : " steps") + " long", pick: () => setTimeout(() => sliceTrackAsk(t, c, n), 0) })));
}
function sliceTrackAsk(t, c, n) {
  const rows = [];
  for (let to = 0; to < 8; to++) { const ty = tr(to).type; if (to !== t && (ty === 2 || ty === 4)) rows.push({ label: trackName(to) + (ty === 2 ? "  KIT" : "  EMPTY"), tip: ty === 2 ? "This kit's first " + n + " pads are given the slices: what they held is replaced" : "This track has no instrument: it becomes a kit, and its first " + n + " pads are the slices", pick: () => sliceToKit(t, c, n, to) }); }
  if (!rows.length) return say("THE SLICES GO ONTO A KIT, OR A TRACK WITH NO INSTRUMENT, AND THERE IS NEITHER. MAKE A TRACK A KIT, OR TAKE A TRACK'S INSTRUMENT OUT, FIRST.");
  openMenu(mouse.x, mouse.y, "ONTO WHICH TRACK", rows);
}
function sliceToKit(t, c, n, to) {
  const q = clipOf(model, t, c), free = (cc) => { const k = clipOf(model, to, cc); return !k.au && !(k.notes && k.notes.length); };
  let c2 = free(c) ? c : -1;
  for (let i = 0; c2 < 0 && i < MAXROW; i++) if (free(i)) c2 = i;
  if (c2 < 0) return say(trackName(to) + " HAS NO EMPTY CLIP FOR THE NOTES. EMPTY ONE FIRST.");
  if (tr(to).type === 4) send("w_tracktype", to, 2);
  for (let i = 0; i < n; i++) send("w_aslice", t, c, to, i, i, n);
  send("w_mark", to, c2); send("w_cliplen", to, c2, q.len);
  for (let i = 0; i < n; i++) { send("w_toggle", to, c2, i * q.len / n, 36 + i); send("w_note", to, c2, i * q.len / n, 36 + i, 100, q.len / n); }      // (a note made, then given its slice's length)
  resyncSoon(400);
  say("CLIP " + (c + 1) + " OF " + trackName(t) + " IS " + n + " SLICES ON THE FIRST " + n + " PADS OF " + trackName(to) + ", AND CLIP " + (c2 + 1) + " THERE PLAYS THEM IN ORDER.");
}
function drawAudioClip() {
  const t = sel.t, c = sel.c, T = tr(t), col = tcol(t), y0 = BARY, y1 = BOT, name = names[t] || "", q = clipOf(model, t, c), len = q.len, on = T.clip === c, IW = 88;
  inkTo(INK);
  rect(IW - 1, y0, 1, y1 - y0, LINE);
  rect(3, y0 + 4, IW - 8, 11, col); ntext(6, y0 + 6, clipName(t, c) + " " + name, PAPER, IW - 13);
  hit(3, y0 + 4, IW - 8, 11, { tip: clipName(t, c) + " of " + name + ". Double-click to name it", dbl: () => rename(t, 0, y0 + 3, { clip: c }) });
  button(3, y0 + 19, 44, 13, (cc) => { if (on) rect(8, y0 + 23, 5, 5, cc); else tri(8, y0 + 23, cc); text(17, y0 + 22, on ? "STOP" : "PLAY", cc); }, on,
    { tip: on ? "Stop " + name : "Play this clip", click: () => send("w_launch", t, on ? -1 : c) }, col);
  const here = recHere(t, c), rst = here ? recState() : 0, rlit = rst === 2 ? Math.floor(now / 300) % 2 === 0 : rst === 1 || rst === 3;
  button(49, y0 + 19, 31, 13, (cc) => { rect(54, y0 + 23, 3, 5, rlit ? PAPER : REC); rect(53, y0 + 24, 5, 3, rlit ? PAPER : REC); text(61, y0 + 22, "REC", cc); }, rlit, { tip: recTip(), click: audioRec }, REC);
  const bars = len / 16, bt = (bars >= 1 ? (Number.isInteger(bars) ? bars : bars.toFixed(2)) + (bars === 1 ? " BAR" : " BARS") : len + " STEPS");
  text(3, y0 + 38, "LASTS");
  button(3, y0 + 48, 16, 13, "/2", false, { tip: "Half as long: " + Math.max(1, len >> 1) + " steps. In REPITCH the sound plays twice as fast, and higher; in WARP twice as fast at the same pitch", click: () => { send("w_cliplen", t, c, Math.max(1, len >> 1)); say("CLIP " + (c + 1) + " NOW LASTS " + Math.max(1, len >> 1) + " STEPS."); } });
  button(21, y0 + 48, 30, 13, String(len), false, { tip: "The stretch lasts " + len + " steps, " + bt.toLowerCase() + ". Drag up or right for more, down or left for less", start: () => len, drag: (d, v0) => send("w_cliplen", t, c, Math.max(1, Math.min(256, v0 + Math.round(upOf(d) / 3)))) });
  button(53, y0 + 48, 16, 13, "X2", false, { tip: "Twice as long: " + Math.min(256, len * 2) + " steps. In REPITCH the sound plays half as fast, and lower; in WARP half as fast at the same pitch", click: () => { send("w_cliplen", t, c, Math.min(256, len * 2)); say("CLIP " + (c + 1) + " NOW LASTS " + Math.min(256, len * 2) + " STEPS."); } });
  text(3, y0 + 65, bt, DIM);
  if (y1 - y0 >= 96) {
    const secs = S.live[1], fit = q.au && secs > 0 ? fitSteps(secs * (Math.min(1, q.au[2]) - q.au[1])) : 0;
    button(3, y0 + 77, 66, 13, "FIT", false, { tip: fit ? "Set the length to the whole bars nearest the stretch's own length at this tempo: " + fit + " steps" : "Nothing to fit yet: the clip holds no sound",
      click: () => { if (!fit) return say("NOTHING TO FIT: CLIP " + (c + 1) + " HOLDS NO SOUND."); if (q.au[2] > 1) send("w_audioclip", t, c, 2, 0, 1); send("w_cliplen", t, c, fit);      // (the silence past the sound's end taken off: 565)
        say("CLIP " + (c + 1) + " NOW LASTS " + fit + " STEPS, THE NEAREST TO ITS SOUND'S OWN LENGTH."); } });
  }
  if (y1 - y0 >= 114 && q.au) button(3, y0 + 94, 66, 13, "NO SOUND", false, { tip: "Take the sound out of this clip. The sound itself stays in the track", click: () => { send("w_audioclip", t, c, 0, -1, 0); say("CLIP " + (c + 1) + " OF " + name + " HOLDS NO SOUND NOW."); } });
  if (y1 - y0 >= 131 && q.au) button(3, y0 + 111, 66, 13, "SOUND...", false, { tip: "What can be done to this clip's sound: trim it to the stretch, normalize it, slice it onto a kit. A right-click on the picture opens the same list", click: () => audioMenu(t, c) }, col);
  const gx = IW + 8, gw = W - gx - 8, gy = y0 + 16, gh = y1 - gy - 16, sh = loopShift(), mode = par.get(0) ? val(par.get(0)) : 0;
  if (gw < 40 || gh < 20) return;
  if (here && rst >= 1 && rst <= 3) {                   // while it records: how it stands, and the input's level when that is what is heard
    const m = rst === 1 ? "WAITING FOR THE BAR" : "RECORDING " + S.live[9].toFixed(1) + " S" + (rst === 3 ? ", TO THE BAR" : "");
    text(gx, y0 + 5, m, REC);
    if ((S.live[11] | 0) < 3) { const lx = gx + tw(m) + 8, lw = Math.min(60, gw - tw(m) - 100), lv = Math.min(1, Math.sqrt(Math.max(0, S.live[10]))); if (lw > 12) { rect(lx, y0 + 6, lw, 5, OFF); rect(lx, y0 + 6, Math.round(lv * lw), 5, lv > 0.97 ? REC : ACC.ok); } }
  } else text(gx, y0 + 5, (sound[1] || "").slice(0, 24), col);
  if (q.au && S.live[1] > 0 && !(here && rst)) { const s = (S.live[1] * (Math.min(1, q.au[2]) - q.au[1])).toFixed(2) + " S OF " + S.live[1].toFixed(2); text(gx + gw - tw(s), y0 + 5, s, DIM); }
  else if (!q.au || (here && rst)) {                    // nothing here yet, or being recorded: what a recording is made from
    const fl = "FROM " + afWord(t), fw = tw(fl) + 8;
    if (gw > fw + 150) button(gx + gw - fw, y0 + 2, fw, 11, fl, false, { tip: "What REC records: " + recWords(t).toLowerCase() + ". Click to choose where this track's input comes from", click: () => audioFromMenu(t, BWID + gx + gw - fw, y0 + 14) }, col);
  }
  soundPic(gx, gy, gw, gh, true);
  if (q.au) {                                           // under the picture: the clip's beats along the stretch, and what the mode does with it
    const xs = Math.round(q.au[1] * (gw - 1)), xe = Math.round(q.au[2] * (gw - 1)) + 1;      // (past the picture's end where the clip outlasts its sound: 565)
    if ((xe - xs) / (len / 4) >= 3) for (let s = 0; s <= len && Math.round(s / len * (xe - xs)) <= gw; s += 4) rect(gx + xs + Math.min(xe - xs - 1, Math.round(s / len * (xe - xs))), gy + gh + 2, 1, s % 16 === 0 ? 5 : 2, s % 16 === 0 ? INK : DIM);
    const m = mode === 0 ? (sh == null ? "REPITCH" : Math.abs(sh) < 0.05 ? "REPITCH: AT ITS OWN SPEED AND PITCH" : "REPITCH: " + Math.abs(sh).toFixed(1) + " SEMITONES " + (sh > 0 ? "UP" : "DOWN") + " TO LAST " + bt)
      : mode === 1 ? "SLICE: ITS OWN PITCH, EACH PIECE ON ITS BEAT" : mode === 3 ? "WARP: STRETCHED TO LAST " + bt + ", AT ITS OWN PITCH" + (par.get(2) && val(par.get(2)) ? " MOVED " + par.get(2).text : "") : "FREE: ITS OWN SPEED, FROM THE CLIP'S START";
    text(gx, gy + gh + 8, fitw(m, gw), DIM);
  }
}
const SPEEDS = ["1/16X", "1/8X", "1/4X", "1/2X", "3/4X", "1X", "3/2X", "2X"], STEPLEN = ["a whole note", "a half note", "a quarter note", "an eighth note", "an eighth-note triplet", "a sixteenth note", "a sixteenth-note triplet", "a thirty-second note"];
// ---- several notes chosen at once (the owner, 19 December; 587): a box drawn from an empty place of the note grid, by the mouse or a finger; Shift and a click
// one more or one less. noteMany: { t, c, set } of "step:pitch"; null: none, or one, which is selNote
const nKey = (s, p) => s + ":" + p;
function manyNotes(t = sel.t, c = sel.c) {              // the chosen notes of the clip shown, as the project has them now; none unless there are two
  if (!proj.noteMany || proj.noteMany.t !== t || proj.noteMany.c !== c || proj.noteMany.set.size < 2 || !model) return [];
  return clipOf(model, t, c).notes.filter((n) => proj.noteMany.set.has(nKey(n[0], n[2])));
}
function notesSet(t, c, keys) {
  proj.noteMany = keys.length > 1 ? { t, c, set: new Set(keys) } : null;
  if (keys.length) { const [s, p] = keys[0].split(":").map(Number); proj.selNote = { t, c, s, p }; } else proj.selNote = null;
  pickIs("notes");
}
const notesSay = () => say(proj.noteMany ? proj.noteMany.set.size + " NOTES ARE CHOSEN. DRAG ONE: THEY ALL MOVE." : proj.selNote ? "ONE NOTE IS CHOSEN." : "NO NOTE IS CHOSEN.");
const noteClipNo = (t, c) => (proj.ownTo && proj.ownTo.t === t && proj.ownTo.from === c ? proj.ownTo.to : c);      // (the first change under a linked item makes the item's clip its own, 362)
function notesMove(t, c, du, to, copy) {                // to: the pitch each goes to, by its pitch
  const ns = manyNotes(t, c); if (!ns.length) return;
  if (send("w_notegroup", t, c, copy ? 1 : 0, du, ns.map((n) => [n[0], n[2], to(n[2])])) === false) return;
  const c2 = noteClipNo(t, c), keys = ns.map((n) => nKey(du % 24 ? Math.floor((n[0] * 24 + n[1] + du + 6) / 24) : n[0] + du / 24, to(n[2])));
  whenDone(() => { if (sel.t === t && sel.c === c2) { notesSet(t, c2, keys); } });
  say(ns.length + " NOTES ARE " + (copy ? "COPIED." : "MOVED."));
}
function notesDel() {
  const ns = manyNotes(); if (!ns.length) return false;
  if (send("w_notegroup", sel.t, sel.c, 2, 0, ns.map((n) => [n[0], n[2], n[2]])) === false) return true;
  proj.noteMany = null; proj.selNote = null; say(ns.length + " NOTES ARE DELETED. UNDO BRINGS THEM BACK."); return true;
}
function notesCopy(cut) {                               // true: there were several to copy
  const ns = manyNotes(); if (!ns.length) return false;
  const a = Math.min(...ns.map((n) => n[0])), b = Math.max(...ns.map((n) => n[0] + Math.max(1, Math.ceil((n[1] + n[4]) / 24))));
  proj.noteCopy = { notes: ns.map((n) => [...n]), t: sel.t, c: sel.c, at: a, span: Math.ceil((b - a) / 4) * 4, next: a + (cut ? 0 : Math.ceil((b - a) / 4) * 4), cb: clipboard, ac: proj.arrCopy };
  if (cut) notesDel();
  say(ns.length + " NOTES ARE " + (cut ? "CUT. " : "COPIED. ") + CMDKEY.toUpperCase() + "+V PASTES THEM" + (cut ? "." : " AFTER THEMSELVES, OR AT THE SAME STEPS OF ANOTHER CLIP.")); return true;
}
function notesPaste(at = -1) {                          // at: the step the first goes to; else after themselves, or in another clip at the steps they had
  const q = proj.noteCopy, t = sel.t, c = sel.c; if (!q) return say("NO NOTES ARE COPIED YET.");
  if (showMaster && strip >= 0) return say(SNAME[strip] + "'S CLIPS HOLD LOCKS, NOT NOTES: NOTHING IS PASTED THERE.");      // (never into the track hidden behind it, 598)
  if (tr(t).type === 3 || !clipOf(model, t, c)) return say("NOTES ARE PASTED INTO A CLIP OF NOTES.");
  if ((tr(t).type === 2) !== (tr(q.t).type === 2)) return say("A KIT'S NOTES ARE ITS PADS: THEY PASTE INTO A KIT'S CLIP, AND OTHER NOTES INTO OTHERS.");
  const Q = clipOf(model, t, c), room = Math.max(1, Q.pages | 0) * 16, same = t === q.t && c === q.c, s0 = at >= 0 ? at : same ? q.next : q.at, by = s0 - q.at;
  if (q.notes.some((n) => n[0] + by >= room || n[0] + by < 0)) return say("THEY DO NOT FIT THERE: THE CLIP HAS " + room + " STEPS. MAKE IT LONGER, OR PASTE THEM EARLIER.");
  if (send("w_notegroup", t, c, nbend.old ? 3 : 4, 0, q.notes.map((n) => [n[0] + by, n[1], n[2], n[3], Math.max(1, n[4]), ...(n.length > 7 ? [100 - n[5], n[6], n[7] - 1] : [0, 0, 0]), ...shapeOf(n)])) === false) return;      // (each with its own shape, a plain one plain: 809; a host from before it knows 3 alone)
  const c2 = noteClipNo(t, c), keys = q.notes.map((n) => nKey(n[0] + by, n[2]));
  if (same) { q.next = s0 + q.span; q.c = c2; }
  whenDone(() => { if (sel.t === t && sel.c === c2) notesSet(t, c2, keys); });
  say(q.notes.length + " NOTES ARE PASTED AT STEP " + (s0 + 1) + ".");
}
function notesOwn() {                                   // an item's clip became its own as its notes were changed (362): the notes chosen in it stay chosen there (809)
  const o = proj.ownTo; if (!o || sel.t !== o.t || sel.c !== o.to) return;
  if (proj.noteMany && proj.noteMany.t === o.t && proj.noteMany.c === o.from) proj.noteMany = { ...proj.noteMany, c: o.to };
  if (proj.selNote && proj.selNote.t === o.t && proj.selNote.c === o.from) proj.selNote = { ...proj.selNote, c: o.to };
}
const noteLetGo = () => { proj.selNote = null; }, notesLetGo = () => { proj.noteMany = null; };      // none chosen in the clip: the note, several
let noteHand = null;      // a note being moved or stretched, drawn where it would land
// A list's button, as the lanes' VELOCITY: its value and a caret; a click opens its list
function dropBtn(x, y, w, label, col, o) {
  const over = hit(x, y, w, 13, o), ink = over ? col : INK;
  box(x, y, w, 13, ink); text(x + 4, y + 3, fitw(label, w - 16), ink);
  rect(x + w - 10, y + 5, 5, 1, ink); rect(x + w - 9, y + 6, 3, 1, ink); rect(x + w - 8, y + 7, 1, 1, ink);
  return over;
}
// A clip's launch settings (docs/mockups/session/NOTES.md 2): MODE, LAUNCH AT, FOLLOW, and AFTER while FOLLOW does something
const CMODEW = ["TRIGGER", "GATE", "TOGGLE"], CMODET = ["a press starts it; a press while it plays starts it again from its first step", "it plays while its button or pad is held, and stops when let go", "a press starts it; a press while it plays stops it"];
const FOLW = ["NOTHING", "STOP", "PLAY AGAIN", "NEXT CLIP", "CLIP BEFORE", "FIRST CLIP", "LAST CLIP", "ANY CLIP", "ANY OTHER CLIP"];
const FOLT = ["nothing follows it: it plays on", "it stops", "it starts again from its first step", "the next clip down on its track starts; after the last, the first", "the clip above it starts; before the first, the last",
  "its track's first clip starts", "its track's last clip starts", "any of its track's clips starts, itself among them", "any of its track's other clips starts"];
// (b) FOLLOW's words on a return or the master name it, where a track's say "its track" (275)
const folT = (k, t) => t >= 0 ? FOLT[k] : FOLT[k].replace("on its track", "on " + (t === -3 ? "the master" : t === -1 ? "Return A" : "Return B")).replace("its track's", t === -3 ? "the master's" : t === -1 ? "Return A's" : "Return B's");
const clipMode = (t, c) => { const q = model && clipOf(model, t, c); return q ? (q.mode ?? 2) | 0 : 0; };
// A press of a clip's play button (its MODE decides what it does: core/cmd.def LAUNCH). A GATE's plays while held
const pressOf = (t, c, extra) => ({ start: () => { if (clipMode(t, c) === 1) { if (extra) extra(); send("w_press", t, c); } }, end: () => send("w_press", t, c, 1),
  click: () => { if (clipMode(t, c) !== 1) { if (extra) extra(); send("w_press", t, c); } } });
const pressTip = (t, c, on, name) => { const m = clipMode(t, c); return m === 1 ? "Hold to play clip " + (c + 1) + " of " + name + "; it stops when let go (GATE)" : on && m === 2 ? "Stop " + name + ": clip " + (c + 1) + " is playing (TOGGLE)" : on ? "Start clip " + (c + 1) + " of " + name + " again from its first step (TRIGGER)" : "Play clip " + (c + 1) + " of " + name; };
function drawLaunch(t, c, y0, bottom, col, ox, name) {
  const q = clipOf(model, t, c) || {}, mode = (q.mode ?? 2) | 0, lat = (q.lat | 0) % 4, fol = (q.fol | 0) % 9, after = Math.max(1, q.after | 0 || 1), plat = (S.state[8] >> 13) & 3, cn = clipName(t, c);
  const latWord = (k) => k ? LATL[k - 1] : "PROJECT: " + LATW[plat];
  const row = (y, h, f) => { if (y0 + y + h <= bottom + 4) f(); };      // (as drawn, TIMES ROUND reaches the lanes' top line)
  row(35, 22, () => {
    text(3, y0 + 35, "MODE", DIM);
    dropBtn(3, y0 + 44, 82, CMODEW[mode], col, { tip: "Mode " + CMODEW[mode].toLowerCase() + ": " + CMODET[mode] + ". Click to choose",
      click: () => openMenu(ox + 3, y0 + 58, "MODE", CMODEW.map((w, k) => ({ label: w, on: k === mode, tip: CMODET[k], pick: () => { send("w_cliplaunch", t, c, 0, k); say(cn + " OF " + name + ": MODE " + w + ". " + CMODET[k].toUpperCase() + "."); } }))) });
  });
  row(61, 22, () => {
    text(3, y0 + 61, "LAUNCH AT", DIM);
    dropBtn(3, y0 + 70, 82, latWord(lat), col, { tip: "Launch at: " + (lat ? LATL[lat - 1].toLowerCase() : "as the project, " + LATL[plat].toLowerCase()) + ", when this clip is launched alone. A scene starts its row at the project's. Click to choose",
      click: () => openMenu(ox + 3, y0 + 84, "LAUNCH AT", [0, 1, 2, 3].map((k) => ({ label: k ? LATL[k - 1] : "AS THE PROJECT: " + LATW[plat], on: k === lat, pick: () => { send("w_cliplaunch", t, c, 1, k); say(cn + " OF " + name + " LAUNCHES " + (k ? LATL[k - 1] : "AS THE PROJECT, " + LATL[plat]) + "."); } }))) });
  });
  row(87, 22, () => {
    text(3, y0 + 87, "FOLLOW", DIM);
    dropBtn(3, y0 + 96, 82, FOLW[fol], col, { tip: "Follow: " + (fol ? "after it has gone round " + after + (after === 1 ? " time" : " times") + ", " + folT(fol, t) : folT(0, t)) + ". In the session only: while the arrangement plays the clip, FOLLOW does nothing. Click to choose",
      click: () => openMenu(ox + 3, y0 + 110, "FOLLOW", FOLW.map((w, k) => ({ label: w, on: k === fol, tip: folT(k, t), pick: () => { send("w_cliplaunch", t, c, 2, k); say(cn + " OF " + name + ": FOLLOW " + w + (k ? ", AFTER " + after + (after === 1 ? " TIME" : " TIMES") + " ROUND" : "") + "."); } }))) });
  });
  if (fol) row(112, 19, () => {                         // AFTER and its two buttons, only while FOLLOW does something
    const setA = (v) => { v = Math.max(1, Math.min(64, v)); if (v !== after) { send("w_cliplaunch", t, c, 3, v); say("AFTER " + v + (v === 1 ? " TIME" : " TIMES") + " ROUND."); } };
    text(3, y0 + 115, "AFTER", DIM);
    button(33, y0 + 112, 13, 13, "-", false, { tip: "One time round fewer", click: () => setA(after - 1) });
    button(48, y0 + 112, 22, 13, String(after), false, { tip: "After " + after + (after === 1 ? " time" : " times") + " round, " + folT(fol, t) + ". Drag up or right for more, down or left for fewer: 1 to 64", start: () => after, drag: (d, v0) => setA(v0 + Math.round(upOf(d) / 4)) });
    button(72, y0 + 112, 13, 13, "+", false, { tip: "One time round more", click: () => setA(after + 1) });
    text(3, y0 + 128, "TIMES ROUND", DIM);
  });
}
// On a return or the master (the lane owner t below 0) it is the same code without the note grid: its clip holds locks
// only, and the lanes of locks take the grid's room (part 36; docs/M0-AUDIT.md 272)
// A clip's end and its loop (docs/PAGE-CLIPS-SPEC.md 4, docs/M0-AUDIT.md 361). The end shown is the loop's end where that lies on the clip's
// last page, else its whole pages (js/view.js derive). clipLoopsToEnd: the loop reaches the end; clipEnd: the end made E steps, by
// CLIP_SPAN: the pages it has, down as well as up; a loop that reached the end goes with it; one that did not is kept, and cut back only
// where the new end falls inside it, or moved onto the new last page with its last page's length when it lies wholly past it. Steps past
// the end are kept. A loop that does not reach the end leaves the end on a page line. Gives the end it set
// The note editor's zoom (513): a step any whole number of dots wide, 2 to 48, one width for every clip (ui.cw; null:
// the clip's steps fitted into the room, 8 to 28, as before). Dragged up or down on its ruler (left or middle button),
// the wheel over the ruler, or Cmd or Ctrl with the wheel over the notes; the step under the pointer stays under it.
// A double-click on the ruler fits the clip again
let noteZ0 = null, noteWheel = null;
function noteZoomAt(c, at, ax) { const nc = Math.max(2, Math.min(48, Math.round(c))); ui.cw = nc; rollX = at - ax / nc; return nc; }
function noteZoomEnd(c0, c1) { keep(); if (c1 !== c0) say("A STEP IS " + c1 + " DOTS WIDE."); }
function loopLetGo() { loopDrag = null; }
let lenSaid = 0, loopDrag = null, loopGeo = null;     // loopGeo: the note grid as last drawn, which a held loop mark reads (368)     // (what a drag of LENGTH or of a loop's mark has reached, for the words at its let-go)
const clipStart = (Q) => (Q.la | 0) * 16 + (Q.lo | 0);     // the loop's first step: la pages and lo steps in (beta 19, 541)
const clipLoopsToEnd = (Q, end) => clipStart(Q) + Math.max(1, Q.len | 0) >= end;
function clipEnd(t, c, E) {
  const Q = clipOf(model, t, c), pages = Math.max(1, Q.pages | 0), A = clipStart(Q), L = Math.max(1, Q.len | 0), le = A + L, end = Math.min(256, le > (pages - 1) * 16 ? le : pages * 16);
  const whole = le >= end, tail = ((le - 1) & 15) + 1;      // (the loop's last page's length, as the engine's m_clip_tail: from its first step, 541)
  E = Math.max(1, Math.min(256, whole ? E : Math.ceil(E / 16) * 16));
  const np = Math.ceil(E / 16);
  let A2 = A, L2 = L;
  if (whole) { if (A >= E) A2 = (np - 1) * 16; L2 = E - A2; }
  else if (A >= E) { A2 = (np - 1) * 16; L2 = Math.min(tail, E - A2); }
  else if (le > E) L2 = E - A;
  if (A2 === A) send("w_clipspan", t, c, -1, L2, np);
  else { send("w_cliploop", t, c, A2, L2); send("w_clipspan", t, c, -1, -1, np); }      // (a loop from a step mid-page moved back: from the first step of the clip's new last page, 541)
  return E;
}
// The right-click list between the loop's marks on the clip editor's ruler (docs/BETA19-SPEC.md 5, docs/M0-AUDIT.md 542): the clip cropped to its
// loop (CLIP_OP 4), or the loop copied into the next empty slot of the track (CLIP_OP 5), which is then chosen and shown, not played (answer 3).
// The words are said once the engine has done it; a refusal says the engine's own
function loopMenu(t, c) {
  const cn = clipName(t, c).toUpperCase(), tn = trackName(t).toUpperCase();
  openMenu(mouse.x, mouse.y, cn + " OF " + tn, [
    { label: "CROP TO THE LOOP", tip: "Keep only what is in the loop, the loop now the whole clip. Undo brings back the rest", pick: () => {
      const s0 = sentId; send("w_clipop", t, c, 4); landSay(sentId !== s0 ? sentId : 0, t, c, 0, cn + " OF " + tn + " CROPPED TO ITS LOOP"); } },
    { label: "THE LOOP INTO A NEW CLIP", tip: "A new clip in the next empty slot of this track, holding what is in the loop. This clip stays as it is", pick: () => {
      const T = tr(t); let k = -1;      // (the next empty slot after this clip's, wrapping, by the used bit, as DUPLICATE THE CLIP; a timeline's own clip: the first empty)
      for (let i = c < 16 ? 1 : 0; i < 16 && k < 0; i++) { const q = c < 16 ? (c + i) % 16 : i; if (!(T.used >> q & 1)) k = q; }
      if (k < 0) return say("NO EMPTY SLOT ON " + tn + ": DELETE A CLIP FIRST");
      const s0 = sentId; send("w_clipop", t, c, 5, k);
      landSay(sentId !== s0 ? sentId : 0, t, k, 0, "THE LOOP OF " + cn + " IS NOW CLIP " + (k + 1) + " OF " + tn, false, () => select(t, k)); } }]);
}
function drawClip() {
  const isx = showMaster && strip >= 0 && !!model;
  if (!isx && tr(sel.t).type === 3 && model) return drawAudioClip();
  const t = isx ? sxT(strip) : sel.t, c = isx ? sselOf(strip) : sel.c, T = tr(t), col = isx ? SCOL[strip] : tcol(t), isKit = T.type === 2, y0 = BARY, y1 = BOT - (bigBars && rollWide && !isx ? BARW() : 0), R = S.roll, name = isx ? SNAME[strip] : names[t] || "", ox = OX;
  if (!isx && (!R || S.at !== t * 128 + c)) { if (nbOn(t)) nbend.drawn = drawnN; return; }      // the audio thread has not answered for this clip yet (BEND is what is shown all the same: a drag in it goes on, 809)
  const V = isx ? sxView(strip) : null, len = Math.max(1, isx ? V.steps[0] | V.steps[1] << 8 : R[0] | R[1] << 8), notes = [], play = T.clip === c ? T.step : -1, on = T.clip === c;
  const cnm = isx ? sclipName(strip, c) : clipName(t, c);
  // each note as the project has it: its step, how far off the step it starts (m, in 24ths of a step), its length in
  // 24ths (lu) and, for what counts in whole steps, in steps (l)
  const bends = nbDoes().bends;
  if (!isx) for (const q of clipOf(model, t, c).notes) notes.push({ s: q[0], m: q[1], p: q[2], v: q[3], lu: q[4], l: Math.max(1, Math.min(255, Math.floor((q[4] + 23) / 24))), ch: q.length > 7 ? q[5] : 100, cd: q.length > 7 ? q[6] : 0, rt: q.length > 7 ? q[7] : 1, sh: shaped(q) ? nbHeard(shapeOf(q), bends) : SHAPE_PLAIN });      // (sh: what is heard of its shape, 809)
  const bend = nbOn(t); if (bend) nbend.drawn = drawnN;   // BEND in place of NOTES (24-note-bends.js)
  notesOwn();
  const IW = 88, pages = Math.ceil(len / 16);
  // The scale in the roll (docs/mockups/29-seq-scale-roll.png): a bar over it says whose scale the track follows, which
  // scale, and which rows are shown. The scale is the track's one value (core: ssrc, sroot, sscale), the one the Move's
  // track settings change; ROWS is the page's, a track at a time. A kit has pads, not a scale.
  const Tm = (model.tracks && model.tracks[t]) || {}, ssrc = isKit ? 1 : (Tm.ssrc | 0) % 3, sroot = (ssrc === 2 ? Tm.sroot | 0 : S.state[13] | 0) % 12, ssc = ssrc === 2 ? Tm.sscale | 0 : S.state[14] | 0;
  const sivs = ssrc === 1 ? null : SCALE_IV[ssc] || SCALE_IV[0], scName = sivs ? NOTEN[sroot] + " " + (SCALEN[ssc] || "") : "";
  let smask = 0xfff;
  if (sivs) { smask = 0; for (const iv of sivs) smask |= 1 << (sroot + iv) % 12; }
  const only = !isKit && sivs && ui.scRows && ui.scRows[t] ? 1 : 0;
  // what stands over the roll: SCALE, its three choices and the scale; NOTES and BEND; ROWS and its two. Where that is too wide the word ROWS goes first, then the word SCALE;
  // where it still is (a phone held upright), NOTES, BEND and ROWS have a row of their own under it, with the words back (809)
  const SL = ["GLOBAL", "TRACK", "OFF"], NL = ["NOTES", "BEND"], RL = ["ALL", "SCALE"], ofW = (l) => l.map((q) => tw(q) + 9), all = (l) => l.reduce((a, b) => a + b, 0), sw = ofW(SL), nw = ofW(NL), rws = ofW(RL), wS = tw("SCALE") + 5, wR = tw("ROWS") + 5;
  const can = nbCan(t), wSc = all(sw) + 4 + (ssrc === 2 ? tw(NOTEN[sroot]) + 9 + 1 + tw(SCALEN[ssc] || "") + 9 + 4 : ssrc === 0 ? tw(scName) + 6 : 0), wTop = wSc + all(nw) + 12 + all(rws), rTop = W - 2 - IW - 3;
  const two2 = can && wTop > rTop, scaleW = !can || (two2 ? wSc : wTop) + wS <= rTop, rowsW = !can || (two2 ? all(nw) + 6 + all(rws) : wTop + wS) + wR <= rTop, nbUp = bend && PHONE ? NBPHONE : 0, yg = isKit ? y0 : y0 + 19 + (two2 ? 14 : 0) + nbUp;
  // the lanes under it. In BEND the first one, the PRESSURE, is NBTALL dots high where the roll keeps ten rows, so a drag reaches every 5 %; the user's own height is not changed (809)
  const RH = isKit || only ? 10 : 8, RUL = 9, LH = 22, nl = Math.max(1, Math.min(3, Math.floor((y1 - yg - RUL - 56) / LH))), LHs = Array.from({ length: nl }, (_, i) => laneH(i)), VH = (l) => Math.min(y1 - yg - RUL - 40, l.reduce((a, b) => a + b, 0));
  const lane0 = bend && Math.floor((y1 - VH([NBTALL, ...LHs.slice(1)]) - yg - RUL - 1) / RH) >= 10 ? NBTALL : LH; LHs[0] = Math.max(lane0, LHs[0]);
  // what the clip is, on the left
  rect(IW - 1, y0, 1, y1 - y0, LINE);
  rect(3, y0 + 4, IW - 8, 11, col); ntext(6, y0 + 6, cnm + " " + name, PAPER, IW - 13);
  hit(3, y0 + 4, IW - 8, 11, isx ? { tip: cnm + " of " + name.toLowerCase() + ": locks only, no notes. Double-click to name it", dbl: () => rename(0, 0, y0 + 3, { save: "sclip", def: sclipOf(strip, c).name, ask: (n2) => send("w_sclip", strip, 11, 0, -1, n2) }) }
    : { tip: clipName(t, c) + " of " + name + ". Double-click to name it", dbl: () => rename(t, 0, y0 + 3, { clip: c }) });
  // one bar of two parts under its name (docs/mockups/session/NOTES.md 2): CLIP, what the column shows, or LAUNCH,
  // how the clip launches. The lanes' lists under it stay in both
  const nlc = Math.max(1, Math.min(3, Math.floor((y1 - y0 - 65) / 22))), cside = ui.cside === 1 ? 1 : 0, room = y1 - Math.min(y1 - y0 - 60, Array.from({ length: nlc }, (_, i) => (i ? laneH(i) : LHs[0])).reduce((a, b) => a + b, 0)) - y0;      // (room: what the lanes leave of this column)
  segBar(3, y0 + 18, [41, 41], ["CLIP", "LAUNCH"], cside, ["The clip: play it, its rate, its direction, its length, its tools and functions", "How the clip launches: its mode, when it starts, and what follows it"],
    (i) => { ui.cside = i; keep(); say(i ? "HOW " + clipName(t, c) + " LAUNCHES: ITS MODE, LAUNCH AT AND FOLLOW." : "THE CLIP: PLAY, RATE, DIRECTION, LENGTH, TOOLS AND FUNCTIONS."); }, col);
  if (cside === 1) drawLaunch(t, c, y0, y0 + room - 2, col, ox, name);
  else {
  const nbAt = bend && !PHONE ? [95, 65, 49, 34].find((q) => room - 2 - q >= nbTall(2, 16)) || 34 : 999;      // (BEND's numbers stand where FUNCTIONS is, all eight; where the column is too low for them what is over them gives way, from the bottom, and then their own last rows: 809)
  if (nbAt > 34) button(3, y0 + 34, 44, 13, (cc) => { if (on) rect(8, y0 + 38, 5, 5, cc); else tri(8, y0 + 38, cc); text(17, y0 + 37, on ? "STOP" : "PLAY", cc); }, on,
    { tip: on ? "Stop " + name : "Play this clip", click: () => send("w_launch", t, on ? -1 : c) }, col);
  if (nbAt > 34) {   // the clip's rate: how long a step lasts, against a sixteenth (docs/M0-AUDIT.md 56)
    const sp = isx ? (sclipOf(strip, c).speed ?? 5) & 7 : S.steps[2] & 7, nm = SPEEDS[sp];
    button(49, y0 + 34, 36, 13, nm, sp !== 5, { tip: "Rate " + nm.toLowerCase() + ": a step of this clip lasts " + STEPLEN[sp] + ". Sixteen steps are still a page. Click to choose",
      click: () => openMenu(ox + 49, y0 + 48, "RATE", SPEEDS.map((w, k) => ({ label: w, on: k === sp, tip: "A step lasts " + STEPLEN[k], pick: () => { send("w_set", t, 1, 8, k); say(cnm + " OF " + name + " PLAYS AT " + w + ": A STEP LASTS " + STEPLEN[k].toUpperCase() + "."); } }))) }, col);
    const gr = Math.max(0, Math.min(2, ui.grid | 0));
    if (!isx && nbAt > 65) button(71, y0 + 77, 15, 13, ["16", "32", "--"][gr], gr > 0, { tip: "Grid: " + ["sixteenths. Notes are put in, moved and made longer a step at a time", "thirty-seconds. Notes are put in, moved and made longer half a step at a time", "off. Notes are moved and made longer freely, a twenty-fourth of a step at a time"][gr] + ". Click for the next",
      click: () => { ui.grid = (gr + 1) % 3; keep(); say("GRID: " + ["SIXTEENTHS", "THIRTY-SECONDS", "OFF"][ui.grid] + "."); } }, col);
  }
  if (nbAt > 49) {   // which way its steps run (docs/M0-AUDIT.md 96): here beside its rate, as well as on the sequencer device's head
    const dir = (clipOf(model, t, c).dir | 0) % 4;
    button(3, y0 + 49, 82, 13, DIRN[dir], dir !== 0, { tip: "Direction: this clip's steps play " + DIRWORD[dir] + ". Click to choose",
      click: () => openMenu(ox + 3, y0 + 63, "DIRECTION", DIRN.map((w, k) => ({ label: w, on: k === dir, tip: "Its steps play " + DIRWORD[k], pick: () => { send("w_set", t, 1, 11, k); say(cnm + " OF " + name + " PLAYS " + DIRWORD[k].toUpperCase() + "."); } }))) }, col);
  }
  if (nbAt > 65) text(3, y0 + 67, "LENGTH");
  if (nbAt > 65) {   // the clip's end (docs/PAGE-CLIPS-SPEC.md 4, docs/M0-AUDIT.md 361): how many pages it has, down as well as up; its loop goes with it when it reached it
    const Q = clipOf(model, t, c), byPage = !clipLoopsToEnd(Q, len), words = (E) => say(cnm + " OF " + name + ": " + (E % 16 ? E + " STEPS." : E / 16 + (E === 16 ? " PAGE." : " PAGES.")));
    button(3, y0 + 77, 13, 13, "-", false, { tip: "A page shorter: 16 steps. Steps on the page taken away are kept, and come back with it", click: () => { if (len <= 16) return say(cnm + " OF " + name + " IS ONE PAGE OR LESS: DRAG ITS LENGTH FOR FEWER STEPS."); words(clipEnd(t, c, len - 16)); } });
    button(18, y0 + 77, 36, 13, String(len), false, { tip: "Length " + len + " steps: the clip's end. Drag up or right for more, down or left for less" + (byPage ? ", a page at a time: its loop does not reach its end" : ""), start: () => len,
      drag: (d, v0) => { const E = Math.max(1, Math.min(256, v0 + Math.round(upOf(d) / 3) * (byPage ? 16 : 1))); if (E !== lenSaid) { lenSaid = E; clipEnd(t, c, E); } },
      end: () => { if (lenSaid > 0) words(lenSaid); lenSaid = 0; } });
    button(56, y0 + 77, 13, 13, "+", false, { tip: "A page longer: 16 steps", click: () => { if (len + 16 > 256) return say(cnm + " OF " + name + " IS SIXTEEN PAGES LONG: THE MOST A CLIP HAS."); words(clipEnd(t, c, len + 16)); } });
  }
  if (nbAt > 65) button(47, y0 + 65, 38, 11, "TOOLS", ui.ctab === 1, { tip: ui.ctab === 1 ? "The step tools are shown. Click for the clip's live functions again" : "Show the step tools here: rotate, shift, reverse, invert, thin out, fill in, spread, and bake to steps",
    click: () => { ui.ctab = ui.ctab === 1 ? 0 : 1; keep(); } }, col);
  if (nbAt < 999) { const h = room - 2 - nbAt - 9, n = Math.min(4, Math.floor(h / 14)); nbNumbers(t, c, col, 3, y0 + nbAt, 80, 2, Math.min(18, Math.floor(h / Math.max(1, n))), n); }
  else if (ui.ctab === 1) drawTools(t, c, y0 + 95, y0 + room - 2); else drawFns(t, c, y0 + 95, y0 + room - 2, col, ox);     // (a return's too: 280)
  }
  if (isx) return drawClipLanes(t, c, y0, y1, IW, col);  // a return's or the master's: its lanes of locks where the notes would be
  if (isKit && S.seq[t] === 1 && S.lanes && W >= 400) return drawLaneEd(t, c, y0, y1, IW, notes, col, ox);      // a kit under LANES: each lane its own
  // the grid
  let rowList = null;                                   // ROWS: SCALE. The scale's notes, and a row of its own for each pitch a note outside it already has
  if (only) { const out = new Set(); for (const n of notes) if (!(smask >> n.p % 12 & 1)) out.add(n.p); rowList = []; for (let p = 127; p >= 0; p--) if (smask >> p % 12 & 1 || out.has(p)) rowList.push(p); }
  const KW = isKit ? 58 : isBrackish(t) || isRadio(t) ? 46 : 30, gx = IW + KW, gy = yg + RUL, vy = y1 - VH(LHs);
  // an item chosen on the timeline (answer 6): the notes over its whole length, the clip's first round as ever and
  // its later rounds dim, so they line up bar for bar with the timeline's lanes under them
  const itemC = (() => { const it = arrChosen(); return it && it.t === t && it.clip === c ? it : null; })(), vlen = itemC ? Math.max(len, Math.round(itemC.len / stepLen16(S.steps[2] & 7))) : len;
  const rows = isKit ? NPAD : rowList ? rowList.length : 128, pitchOf = (r) => isKit ? 36 + r : rowList ? rowList[r] : 127 - r;
  const rowOf = (p) => { if (isKit) return p - 36; if (!rowList) return 127 - p; let i = 0; while (i < rowList.length - 1 && rowList[i] > p) i++; return i; };
  const vis = Math.max(1, Math.min(rows, Math.floor((vy - gy - 1) / RH))), EB = bigBars ? BARW() + 2 : 8, cwFit = Math.max(8, Math.min(28, Math.floor((W - gx - EB) / vlen))), cw = ui.cw >= 2 && ui.cw <= 48 ? ui.cw | 0 : cwFit, cols = Math.max(1, Math.min(vlen, Math.floor((W - gx - EB) / cw)));
  rollWide = cols < vlen;
  if (proj.rollKey !== S.at + only * 4096) {                 // a clip just chosen, or its rows: its notes in the middle
    if ((proj.rollKey & 4095) !== S.at) rollX = 0;
    proj.rollKey = S.at + only * 4096;
    const ps = notes.map((n) => n.p), mid = ps.length ? (Math.min(...ps) + Math.max(...ps)) / 2 : 60;
    rollTop = isKit ? 0 : rowOf(Math.round(mid)) - vis / 2;
  }
  if (play >= 0 && cols < vlen && !drag && !(two && two.time) && (play < Math.round(rollX) || play >= Math.round(rollX) + cols)) rollX = Math.floor(play / cols) * cols;    // follow the playing step
  rollTop = Math.max(0, Math.min(rows - vis, rollTop)); rollX = Math.max(0, Math.min(vlen - cols, rollX));
  const top = Math.round(rollTop), sx = Math.round(rollX), gwid = cols * cw, ghei = vis * RH;
  for (let i = 0; i < vis; i++) {                       // the rows: keys, or a kit's pads
    const r = top + i, p = pitchOf(r), y = gy + i * RH, pc = p % 12, black = pc === 1 || pc === 3 || pc === 6 || pc === 8 || pc === 10;
    const label = isKit ? padLabel(r) : noteOf(p, t), does = !isKit && bkDoes(p, t);      // (what is done to a tank is no key: its row is named, as a kit's is: 762)
    const dg = sivs ? sivs.indexOf((pc - sroot + 12) % 12) : -1;
    const overK = hit(IW, y, KW, RH, { tip: (does ? noteSaid(p, t) : label) + (isKit || does || !sivs ? "" : dg === 0 ? ", the root of " + scName : dg > 0 ? ", the " + ORDW[dg] + " of " + scName : ", outside " + scName) + ". Press to hear it", start: () => { notePlayed(p); if (isKit) send("w_padsel", t, r); else handDown(t, p); send("w_pad", t, p, 100); return 0; }, drag: () => {}, end: () => { handUp(t, p); send("w_pad", t, p, 0); } });
    if (isKit) {
      text(IW + 3, y + 1, label.slice(0, 9), overK || lastPitch === p ? col : INK);
      if (r % 4 === 0 && i) rect(gx, y, gwid, 1, GREY);
    } else if (does) {
      rect(gx + 1, y, gwid - 1, RH - 1, PANEL);
      text(IW + 3, y + (RH > 8 ? 1 : 0), label, overK || lastPitch === p ? col : INK);
      if ((p & 7) === 7 && i) rect(gx, y - 1, gwid, 1, GREY);      // (over the grid alone, as a kit's: the name above it stays whole)
    } else {
      const ins = smask >> pc & 1, root = sivs && pc === sroot;
      if (only) {                                       // only the scale's notes, each named; a note outside it on a red row of its own
        rect(gx + 1, y, gwid - 1, RH - 1, root ? OFF : ins ? PANEL : WELL);
        if (!ins) dith(gx + 1, y, gwid - 1, RH - 1, "d25", REC);
        text(IW + 3, y + 1, label, !ins ? REC : root || overK || lastPitch === p ? col : INK);
        if (root && i) rect(IW, y + RH - 1, KW + gwid, 1, GREY);
      } else if (!sivs) {                               // no scale: every row is a lane
        rect(gx + 1, y, gwid - 1, RH - 1, black ? WELL : PANEL);
        if (black) rect(IW, y, 17, RH - 1, overK ? col : GREY); else rect(IW, y, KW - 2, RH - 1, overK || lastPitch === p ? col : INK);
        if (pc === 0) text(IW + KW - 3 - tw(label), y, label, PAPER);
      } else {                                          // a lane for each note of the scale, its root's a shade lighter; outside it: dark
        rect(gx + 1, y, gwid - 1, RH - 1, root ? OFF : ins ? PANEL : WELL);
        if (black && !root) rect(IW, y, 17, RH - 1, overK ? col : ins ? GREY : OFF);
        else rect(IW, y, KW - 2, RH - 1, root || overK || lastPitch === p ? col : ins ? INK : fade(INK, 0.4));
        if (ins && !root) rect(IW + KW - 2, y, 2, RH - 1, col);      // a key of the scale: marked where it meets its lane
        if (root) text(IW + KW - 3 - tw(label), y, label, PAPER);    // the root's key is the track's colour, named (a black one drawn whole, for its name)
      }
    }
  }
  const Ql = clipOf(model, t, c), lpA = clipStart(Ql), lpB = Math.min(len, lpA + Math.max(1, Ql.len | 0)), sxOf = (st) => gx + (st - sx) * cw;      // the loop: its first step and the step after its last (docs/PAGE-CLIPS-SPEC.md 4, docs/M0-AUDIT.md 362)
  { const u0 = Math.max(lpA, sx), u1 = Math.min(lpB, sx + cols); if (u1 > u0) rect(sxOf(u0) + 1, yg, (u1 - u0) * cw - 1, RUL, fade(col, 0.35)); }      // (under the ruler's numbers and lines: they are drawn over it)
  for (let i = 0; i <= cols; i++) {                     // the ruler and the upright lines: a page, a beat
    const s = sx + i, x = gx + i * cw;
    if (s % 16 === 0) { rect(x, yg, 1, RUL + ghei); if (i < cols) text(x + 3, yg + 1, s / 16 + 1); }
    else if (s % 4 === 0) { rect(x, yg + 5, 1, 4, GREY); rect(x, gy, 1, ghei, GREY); }
  }
  rect(gx, gy - 1, gwid + 1, 1); rect(gx, gy + ghei, gwid + 1, 1); rect(gx + gwid, yg, 1, RUL + ghei);
  if (play >= sx && play < sx + cols) rect(gx + (play - sx) * cw + 1, yg + RUL - 3, cw - 1, 2, col);
  // the ruler (513): a drag up or down zooms, sideways moves along; a double-click fits the clip. Under the loop's marks,
  // which are still dragged sideways where they stand
  const nAt = (x) => (x - ox - gx) / cw + sx, nStart = (p) => (noteZ0 = { cw, at: nAt(p.x) }), nDrag = (d, z0) => { z0.now = noteZoomAt(z0.cw * Math.exp(-d.dy * 0.02), z0.at, mouse.x - ox - gx); };
  const nEnd = () => { const z0 = noteZ0; noteZ0 = null; if (z0 && z0.now) noteZoomEnd(z0.cw, z0.now); };
  const nWheel = (dy) => {
    if (!noteWheel) noteWheel = { f: cw, c0: cw, t: 0 };
    noteWheel.f = Math.max(2, Math.min(48, noteWheel.f * Math.exp(-dy * 0.004))); noteWheel.now = noteZoomAt(noteWheel.f, nAt(mouse.x), mouse.x - ox - gx);
    clearTimeout(noteWheel.t); noteWheel.t = setTimeout(() => { const w = noteWheel; noteWheel = null; if (w) noteZoomEnd(w.c0, w.now); }, 300);
  };
  hit(gx, yg, gwid, RUL, { tip: "Drag up or down to zoom, sideways to move along; double-click to fit the clip" + pinchTip("the notes"), cursor: "move",
    start: nStart, drag: nDrag, end: nEnd, dbl: () => { const c0 = cw; ui.cw = null; noteZoomEnd(c0, cwFit); },
    menu: () => { const st = Math.floor(nAt(mouse.x)); if (st >= lpA && st < lpB) loopMenu(t, c); } });     // (between the loop's marks: its list, 542)
  {   // the loop's two marks, dragged along the ruler, each by bar or by step as the editor's zoom has it (a step under 8 dots wide: by bar; 8 or
      // wider, or with Shift: by step, 541). The start keeps the end, the end the start; both are sent as CLIP_LOOP, the loop's first step and length. The end past
      // the clip's last page makes the clip longer, to sixteen pages. One step of undo a let-go; while one is dragged, where it would land is said
    const pagesNow = Math.max(1, Ql.pages | 0), stepAt = () => (mouse.x - loopGeo.ox - loopGeo.gx) / loopGeo.cw + loopGeo.sx;     // (the grid as drawn now: the roll may have panned under a held mark, 368)
    loopGeo = { ox, gx, cw, sx, cols, vlen, gwid };
    const loopFine = () => mods.shift || shiftHeld || loopGeo.cw >= 8;     // by step: Shift, or a step drawn 8 dots wide or wider; else by bar (beta 19 answer 2, 541)
    const loopWords = (A, B, np) => say("LOOP: " + (A % 16 === 0 && B % 16 === 0 ? (B - A === 16 ? "PAGE " + (A / 16 + 1) : "PAGES " + (A / 16 + 1) + " TO " + B / 16) : "STEPS " + (A + 1) + " TO " + B) + "."
      + (np !== pagesNow ? " " + cnm + " OF " + name + ": " + np + (np === 1 ? " PAGE." : " PAGES.") : ""));
    if (lpA >= sx && lpA <= sx + cols) {
      const x = sxOf(lpA), om = hit(x - 4, yg, 9, RUL, { cursor: "ew-resize", tip: "The loop's start: step " + (lpA + 1) + ". Drag it; with Shift, by single steps at any zoom",
        start: () => (loopDrag = { t, c, a: lpA, le: lpB, moved: false }), loopMark: 1,
        drag: (d, k) => { const st = stepAt(), a2 = loopFine() ? Math.max(0, Math.min(k.le - 1, Math.round(st))) : Math.max(0, Math.min(Math.floor((k.le - 1) / 16) * 16, Math.round(st / 16) * 16));
          if (a2 === k.a) return; k.a = a2; k.moved = true; send("w_cliploop", t, c, a2, k.le - a2); say("THE LOOP'S START: STEP " + (a2 + 1) + "."); },
        end: () => { const k = loopDrag; loopDrag = null; if (k && k.moved) loopWords(k.a, k.le, pagesNow); } });
      rect(x, yg, 2, RUL, om ? INK : col);
    }
    if (lpB >= sx && lpB <= sx + cols) {
      const x = sxOf(lpB), om = hit(x - 4, yg, 9, RUL, { cursor: "ew-resize", tip: "The loop's end: step " + lpB + ". Drag it; with Shift, by single steps at any zoom",
        start: () => (loopDrag = { t, c, e: lpB, a: lpA, p0: pagesNow, np: pagesNow, moved: false }), loopMark: 1,
        drag: (d, k) => { const fine = loopFine(), st = stepAt(), e2 = fine ? Math.max(k.a + 1, Math.min(256, Math.round(st))) : Math.max(Math.floor(k.a / 16) * 16 + 16, Math.min(256, Math.round(st / 16) * 16));
          if (e2 === k.e) return; k.e = e2; k.moved = true; k.np = Math.max(k.p0, Math.ceil(e2 / 16)); send("w_cliploop", t, c, k.a, e2 - k.a); say("THE LOOP'S END: STEP " + e2 + "."); },
        end: () => { const k = loopDrag; loopDrag = null; if (k && k.moved) loopWords(k.a, k.e, k.np); } });
      rect(x - 1, yg, 2, RUL, om ? INK : col);
    }
    // A mark held at an edge of the grid (368, the design session's (b) to 364's rule 8): while more of the clip lies off screen that way the roll
    // pans a page every half second, the mark following the pointer; the end mark at the right edge with the clip's last page in sight adds a
    // page every half second, the loop's end with it, to sixteen. Drawn each frame, so it goes on while the pointer is still
    const k = loopDrag;
    if (k && k.t === t && k.c === c && drag && drag.moved && !drag.dead && drag.r.loopMark) {
      const mx = mouse.x - ox, tNow = performance.now();
      let side = mx >= gx + gwid - 3 ? 1 : mx <= gx + 3 ? -1 : 0;
      if (!side && k.side && (k.side > 0 ? mouse.x >= k.sideX : mouse.x <= k.sideX)) side = k.side;     // (the grid redrawn under a pointer held still, a page added: still at that edge)
      if (side !== k.side) k.side = side, k.edgeT = tNow, k.sideX = mouse.x;
      else if (side && tNow - k.edgeT >= 500) {
        k.edgeT = tNow;
        if (side < 0 ? sx > 0 : sx + cols < vlen) { rollX = Math.max(0, Math.min(vlen - cols, sx + side * 16)); loopGeo.sx = Math.round(rollX); drag.r.drag({ dx: mouse.x - drag.p.x, dy: mouse.y - drag.p.y }, drag.v0); }
        else if (side > 0 && k.e != null) {
          if (k.np >= 16) { if (!k.full) { k.full = true; say(cnm + " OF " + name + " IS SIXTEEN PAGES LONG: THE MOST A CLIP HAS."); } }
          else { k.np++; k.e = k.np * 16; k.moved = true; send("w_cliploop", t, c, k.a, k.e - k.a); say(cnm + " OF " + name + ": " + k.np + " PAGES."); }
        }
      }
    }
  }
  if (!isKit) {                                         // the bar over the roll
    const by = y0 + 4, SRC = [0, 2, 1], cur = SRC.indexOf(ssrc), pj = NOTEN[S.state[13] % 12] + " " + (SCALEN[S.state[14]] || "");
    const corners = (x, w, y = by) => { for (const [cx, cy] of [[x, y], [x, y + 10], [x + w - 1, y], [x + w - 1, y + 10]]) rect(cx, cy, 1, 1, PAPER); };
    let bx = IW + 3;
    if (scaleW) { text(bx, by + 2, "SCALE"); bx += wS; }
    segBar(bx, by, sw, SL, cur, ["Global: this track follows the project's scale, " + pj + ", set at the top of the page", "Track: this track has a scale of its own, over the project's. It begins as the project's", "Off: this track has no scale. Every row is a lane, and its pads on the Move play every semitone"],
      (i) => { if (i === cur) return; send("w_set", t, 0, 4, SRC[i]); proj.rollKey = -1; say(i === 0 ? name + " FOLLOWS THE PROJECT'S SCALE: " + pj + "." : i === 1 ? name + " HAS A SCALE OF ITS OWN: " + (ssrc === 2 ? scName : pj) + "." : name + " HAS NO SCALE: EVERY ROW IS A LANE."); }, col);
    corners(bx, sw[0] + sw[1] + sw[2]); bx += sw[0] + sw[1] + sw[2] + 4;
    if (ssrc === 2) {                                   // its own: the root and the scale are buttons, with the lists the top of the page has
      const rn = NOTEN[sroot], sn = SCALEN[ssc] || "", rw = tw(rn) + 9, snw = tw(sn) + 9, rx0 = bx, sx0 = bx + rw + 1;
      button(rx0, by - 1, rw, 13, rn, false, { tip: "This track's root: " + rn + ". Click to choose",
        click: () => openMenu(ox + rx0, by + 13, "THE TRACK'S ROOT", NOTEN.map((nm, i) => ({ label: nm, on: i === sroot, pick: () => { send("w_set", t, 0, 1, i); say(name + "'S SCALE: " + nm + " " + sn + "."); } }))) }, col);
      button(sx0, by - 1, snw, 13, sn, false, { tip: "This track's scale: " + sn + ". Click to choose",
        click: () => openMenu(ox + sx0, by + 13, "THE TRACK'S SCALE", SCALEN.map((nm, i) => ({ label: nm, on: i === ssc, pick: () => { send("w_set", t, 0, 2, i); say(name + "'S SCALE: " + rn + " " + nm + "."); } }))) }, col);
      bx = sx0 + snw + 4;
    } else if (ssrc === 0) { text(bx + 2, by + 2, scName, DIM); bx += tw(scName) + 6; }
    const rwid = all(rws), nwid = can ? all(nw) + 6 : 0, lw = rowsW ? wR : 0, b2 = two2 ? by + 14 : by, nx0 = two2 ? IW + 3 : bx + (can ? 6 : 0);
    const rx = Math.max(nx0 + nwid + lw, Math.min(gx + gwid + 1, W - 8) - rwid), nx = two2 ? nx0 : rx - lw - nwid;
    if (can) { segBar(nx, b2, nw, NL, bend ? 1 : 0, ["Notes: a drag moves a note, its ends change its length, and a click on an empty place puts one there", "BEND\n" + helpText("roll:bend") + (nbDoes().bends ? "" : "\n# HERE\n- This instrument does not bend")], (i) => { if (!!i !== bend) nbMode(t, !!i); }, col); corners(nx, all(nw), b2); }
    if (nbUp) nbNumbers(t, c, col, IW + 3, yg - nbUp, W - IW - 8, 4, 17);      // (a phone: the numbers over the roll, four a row)
    if (rx + rwid <= W - 2) {
      if (lw) text(rx - lw, b2 + 2, "ROWS");
      segBar(rx, b2, rws, RL, only, ["All: every semitone has a row", sivs ? "Scale: only the notes of " + scName + " have rows, each named. More range in the same height, and a note drawn or moved lands on the scale. A note already outside it keeps a red row of its own until it is moved or taken out" : "Scale: with no scale, every row is shown. Choose GLOBAL or TRACK first"],
        (i) => { if (i && !sivs) return say("WITH NO SCALE, EVERY ROW IS SHOWN."); if (i === only) return; ui.scRows = ui.scRows || []; ui.scRows[t] = i; keep(); say(i ? "ROWS: ONLY THE NOTES OF " + scName + "." : "ROWS: EVERY SEMITONE."); }, col);
      corners(rx, rwid, b2);
    }
  }
  // The notes, each where it starts and as long as it is, to a twenty-fourth of a step (docs/M0-AUDIT.md 56). A note
  // is taken hold of: by its body, to move it along the steps and up and down the pitches; by either end, to make it
  // longer or shorter. It is drawn where it would land, and lands when it is let go. A press and release chooses it;
  // a double-click or Delete takes it out. A click on nothing puts a note there.
  const SNAP = [24, 12, 1][Math.max(0, Math.min(2, ui.grid | 0))], posOf = (n) => n.s * 24 + n.m, xOf = (u) => gx + (u / 24 - sx) * cw;
  const hand = noteHand && noteHand.t === t && noteHand.c === c ? noteHand : null, chosen = proj.selNote && proj.selNote.t === t && proj.selNote.c === c ? proj.selNote : null;
  g.save(); g.beginPath(); g.rect(gx, gy - 1, gwid + 1, ghei + 2); g.clip();
  const many = proj.noteMany && proj.noteMany.t === t && proj.noteMany.c === c && proj.noteMany.set.size > 1 ? proj.noteMany.set : null, isMany = (n) => !!many && many.has(nKey(n.s, n.p)), handAll = hand && hand.many ? hand : null;
  if (handAll && handAll.copy) for (const n of notes) if (isMany(n)) {      // (several being copied: they stay, dimmer, and their copies are drawn where they would land)
    const r = rowOf(n.p) - top, xa = Math.round(xOf(posOf(n))), xb = Math.max(xa + 3, Math.round(xOf(posOf(n) + n.lu))); if (r >= 0 && r < vis) rect(xa + 1, gy + r * RH, xb - xa - 1, RH - 1, fade(col, 0.5));
  }
  const drawn = [];                                     // (each note where its bar is, for the lines of its shape: 809)
  for (const n of notes) {
    const all = handAll && isMany(n), held = all || (hand && !hand.many && hand.s === n.s && hand.p === n.p), u = all ? posOf(n) + hand.du : held ? hand.u : posOf(n), lu = held && !all ? hand.lu : n.lu, r = rowOf(all ? pitchOf(rowOf(n.p) + hand.dr) : held ? hand.pitch : n.p) - top;
    const xa = Math.round(xOf(u)), xb = Math.max(xa + 3, Math.round(xOf(u + lu)));
    drawn.push({ n, u, p: all ? pitchOf(rowOf(n.p) + hand.dr) : held ? hand.pitch : n.p });
    if (r < 0 || r >= vis || xb <= gx || xa >= gx + gwid) continue;
    const y = gy + r * RH, w = xb - xa;
    if (bend) { rect(xa + 1, y, w - 1, RH - 1, fade(col, 0.36)); continue; }      // (dim: the lines over them carry the colour)
    rect(xa + 1, y, w - 1, RH - 1, held ? INK : play >= n.s && play < n.s + n.l ? INK : col);
    if (n.v < 80 && w > 5 && !held) dith(xa + 2, y + 1, w - 3, RH - 3, "d50", PAPER);      // a soft note is lighter
    if ((isMany(n) || (chosen && chosen.s === n.s && chosen.p === n.p)) && !held) box(xa, y - 1, w + 1, RH + 1, INK);      // the chosen one
  }
  // the item's later rounds: dim, for looking, drawn where they are heard. An item that starts part way into its
  // clip (off steps in) comes round again off steps sooner, so each later round sits off steps to the left of a
  // whole round; what would fall over the first round is not drawn (the owner, audit 183)
  const offS = itemC ? Math.round((itemC.off | 0) / stepLen16(S.steps[2] & 7)) % len : 0;
  for (let k = 1; k * len - offS < vlen; k++) {
    const sh = k * len - offS;
    if (sh >= len) rect(gx + (sh - sx) * cw, gy, 1, ghei, fade(col, 0.5));
    for (const n of notes) {
      const r = rowOf(n.p) - top, xa = Math.round(xOf(posOf(n) + sh * 24)), xb = Math.min(Math.round(xOf(vlen * 24)), Math.max(xa + 3, Math.round(xOf(posOf(n) + n.lu + sh * 24))));
      if (r < 0 || r >= vis || xb <= gx || xa >= gx + gwid || n.s + sh >= vlen || n.s + sh < len) continue;
      rect(xa + 1, gy + r * RH, xb - xa - 1, RH - 1, fade(col, 0.35));
    }
  }
  { const dim = (s0, s1) => { const u0 = Math.max(s0, sx), u1 = Math.min(s1, sx + cols); if (u1 > u0) dith(sxOf(u0) + 1, gy, (u1 - u0) * cw - 1, ghei, "d50", WELL); }; dim(0, lpA); dim(lpB, len); }     // outside the loop: dimmer, as hollow pages in the page strip
  const dur = 15000 / Math.max(1, S.state[1]) * stepLen16(S.steps[2] & 7), Gb = { t, c, q: Ql, col, notes, len, lpB, gx, gy, gwid, ghei, RH, top, rowList, ox, xOf, posOf, bend, bends, lane0, dur: S.state[0] > 0 && play >= 0 ? dur : 0,
    on: (n) => isMany(n) || (!many && !!chosen && chosen.s === n.s && chosen.p === n.p) };
  nbClock(Gb, S.state[0] > 0 ? play : -1, dur); nbDraw(Gb, drawn);      // the notes' lines, and in BEND what is taken hold of (24-note-bends.js)
  g.restore();
  const noteAt = (px, py) => {                          // the note under a point, and its ends
    const lx = px - ox, pitch = pitchOf(top + Math.floor((py - gy) / RH));
    let best = null;
    for (const n of notes) { if (n.p !== pitch) continue; const xa = Math.round(xOf(posOf(n))), xb = Math.max(xa + 3, Math.round(xOf(posOf(n) + n.lu))); if (lx >= xa && lx < xb + 1) best = { n, xa, xb }; }
    return best;
  };
  const zoneOf = (h, lx) => { const w = h.xb - h.xa; return lx >= h.xb - (w >= 6 ? 3 : 1) ? 2 : w >= 9 && lx < h.xa + 3 ? 1 : 0; };      // 2: its end; 1: its start; 0: its body
  const unitAt = (px) => Math.max(0, Math.floor(((px - ox - gx) / cw + sx) * 24)), pitchAt = (py) => pitchOf(Math.max(0, Math.min(rows - 1, top + Math.floor((py - gy) / RH))));
  const putAt = (p) => {                                // a note where there is none
    const u = Math.floor(unitAt(p.x) / SNAP) * SNAP, st = Math.floor(u / 24), m = u - st * 24, pitch = pitchAt(p.y), there = notes.find((n) => n.s === st && n.p === pitch);
    if (st >= len) return;
    proj.noteMany = null;
    noteIs(pitch); if (isKit) send("w_padsel", t, pitch - 36);
    if (there) { proj.selNote = { t, c, s: st, p: pitch }; return say("THAT STEP HAS A NOTE OF THAT PITCH ALREADY: IT IS CHOSEN."); }
    if (SNAP === 24) send("w_toggle", t, c, st, pitch);
    else { send("w_noteput", t, c, st, pitch, 100, SNAP === 12 ? 12 : 0); if (m) send("w_noteedit", t, c, st, pitch, 3, m); }
    proj.selNote = { t, c: proj.ownTo && proj.ownTo.t === t && proj.ownTo.from === c ? proj.ownTo.to : c, s: st, p: pitch };      // (chosen where it landed: the first note under a linked item made the item's clip its own, the design session's (b), docs/M0-AUDIT.md 362)
  };
  const noteU = (px) => Math.max(0, ((Math.max(gx, Math.min(gx + gwid, px - ox)) - gx) / cw + sx) * 24), noteR = (py) => top + (Math.max(gy, Math.min(gy + ghei, py)) - gy) / RH;      // a place in the grid, off its lines
  const noteBoxTake = (b) => {
    proj.noteBox = { u0: b.u0, r0: b.r0, u1: noteU(mouse.x), r1: noteR(mouse.y) };
    const a = Math.min(proj.noteBox.u0, proj.noteBox.u1), z = Math.max(proj.noteBox.u0, proj.noteBox.u1), ra = Math.floor(Math.min(proj.noteBox.r0, proj.noteBox.r1)), rz = Math.ceil(Math.max(proj.noteBox.r0, proj.noteBox.r1)), got = new Set(b.base);
    for (const n of notes) { const r = rowOf(n.p), u = posOf(n); if (n.s < len && r >= ra && r < rz && u < z && u + Math.max(1, n.lu) > a) got.add(nKey(n.s, n.p)); }
    notesSet(t, c, [...got]);
  };
  const notesMenu = (p) => {                            // the right-click, or a finger held
    if (isx) return;                                    // (a return's or the master's clip holds no notes)
    const here = notes.filter((q) => q.s < len);        // (what lies past the clip's end is not seen, and is not chosen: 598)
    const h = noteAt(p.x, p.y), st = Math.floor(unitAt(p.x) / 24), n = many ? many.size : 0;
    if (h && !isMany(h.n)) { proj.noteMany = null; proj.selNote = { t, c, s: h.n.s, p: h.n.p }; return openMenu(mouse.x, mouse.y, (isKit ? padLabel(h.n.p - 36) : noteOf(h.n.p, t)) + ", STEP " + (h.n.s + 1), [{ label: "DELETE", tip: "Take this note out", pick: () => { send("w_toggle", t, c, h.n.s, h.n.p); proj.selNote = null; } }]); }
    openMenu(mouse.x, mouse.y, n ? n + " NOTES" : "STEP " + (st + 1), [
      ...(n ? [{ label: "COPY", tip: "Remember them all, to paste with PASTE HERE or " + CMDKEY + "+V", pick: () => notesCopy(false) }, { label: "CUT", tip: "Remember them all and take them out", pick: () => notesCopy(true) },
        { label: "DUPLICATE", tip: "Put a copy of them all straight after them, from the next beat on", pick: () => { if (notesCopy(false)) notesPaste(); } }, { label: "DELETE", tip: "Take them all out. Undo brings them back", pick: () => notesDel() },
        { label: "CHOOSE NONE", tip: "Let them go", pick: () => { proj.noteMany = null; proj.selNote = null; } }] : []),
      ...(h || isx ? [] : [{ label: "PASTE HERE", tip: proj.noteCopy ? "Put the copied notes in, the first at step " + (st + 1) : "No notes are copied yet", pick: () => notesPaste(st) }]),
      ...(here.length > 1 && !n && !isx ? [{ label: "CHOOSE ALL", tip: "Every note of the clip", pick: () => { notesSet(t, c, here.map((q) => nKey(q.s, q.p))); notesSay(); } }] : [])]);
  };
  const mx = mouse.x - ox, inG = mx >= gx && mx < gx + gwid && mouse.y >= gy && mouse.y < gy + ghei, hov = inG && !drag ? noteAt(mouse.x, mouse.y) : null, hz = hov ? zoneOf(hov, mx) : 0;
  const qp = inG ? pitchAt(mouse.y) : 0, qn = inG ? (isKit ? padLabel(qp - 36) : noteSaid(qp, t)) : "", qs = inG ? Math.floor(unitAt(mouse.x) / 24) : 0;
  const parts = (v) => (v % 24 ? (v / 24).toFixed(2).replace(/0$/, "") : String(v / 24)) + (v === 24 ? " step" : " steps");
  if (bend) nbRollHit(Object.assign(Gb, { inG, noteAt, box: (p, more) => ({ u0: noteU(p.x), r0: noteR(p.y), base: more ? nbChosen(t, c).map((n) => nKey(n[0], n[2])) : [] }), boxTo: noteBoxTake, boxNone: () => { noteHand = null; proj.noteBox = null; }, menu: () => notesMenu(mouse) }));
  else hit(gx, gy, gwid, ghei, { cursor: hov ? (hz ? "ew-resize" : "move") : "default",
    tip: !inG ? "" : hov ? qn + ", step " + (hov.n.s + 1) + ": a note " + parts(hov.n.lu) + " long, velocity " + hov.n.v + (hov.n.m ? ", " + Math.abs(hov.n.m) + " twenty-fourths of a step " + (hov.n.m < 0 ? "early" : "late") : "")
        + (hz === 2 ? ". Drag its end to make it longer or shorter" : hz === 1 ? ". Drag its start: its end stays" : ". Drag it to another step or pitch; drag an end for its length; double-click or Delete takes it out")
      : qn + ", step " + (qs + 1) + ", empty. Click to put a note here; drag to draw a box and choose the notes it covers",
    start: (p) => {
      const h = noteAt(p.x, p.y), more = mods.shift || shiftHeld;
      pickIs("notes");
      if (!h || more) return { box: { u0: noteU(p.x), r0: noteR(p.y), base: more ? (many ? [...many] : chosen ? [nKey(chosen.s, chosen.p)] : []) : [] } };      // an empty place, or Shift: a box if it is dragged (587)
      if (isMany(h.n) && !zoneOf(h, p.x - ox)) return { many: manyNotes(t, c), n: h.n, alt: altHeld };
      proj.noteMany = null;
      proj.selNote = { t, c, s: h.n.s, p: h.n.p }; noteIs(h.n.p); if (isKit) send("w_padsel", t, h.n.p - 36);
      return { n: h.n, zone: zoneOf(h, p.x - ox), u0: posOf(h.n), row0: rowOf(h.n.p) };
    },
    drag: (d, k) => {
      if (k.box) return noteBoxTake(k.box);
      if (k.many) {                                     // all of them, as far as the first and the last can go
        const s0 = Math.min(...k.many.map((n) => n[0])), s1 = Math.max(...k.many.map((n) => n[0])), rs = k.many.map((n) => rowOf(n[2]));
        const du = Math.max(-s0 * 24, Math.min((len - 1 - s1) * 24, Math.round(d.dx / cw * 24 / SNAP) * SNAP)), dr = Math.max(-Math.min(...rs), Math.min(rows - 1 - Math.max(...rs), Math.round(d.dy / RH)));
        noteHand = { t, c, many: true, du, dr, copy: k.alt }; return;
      }
      if (!k.n) return;
      const raw = d.dx / cw * 24, end0 = k.u0 + k.n.lu, lim = len * 24;
      let u = k.u0, lu = k.n.lu, pitch = k.n.p;
      if (k.zone === 2) lu = Math.max(SNAP === 1 ? 1 : 3, Math.min(lim, Math.round((end0 + raw) / SNAP) * SNAP) - k.u0);       // its end, to the grid
      else if (k.zone === 1) { u = Math.max(0, Math.min(end0 - (SNAP === 1 ? 1 : 3), Math.round((k.u0 + raw) / SNAP) * SNAP)); lu = end0 - u; }      // its start; the end stays
      else { u = Math.max(0, Math.min(lim - 1, k.u0 + Math.round(raw / SNAP) * SNAP)); pitch = pitchOf(Math.max(0, Math.min(rows - 1, k.row0 + Math.round(d.dy / RH)))); }     // the whole note, keeping how far off the grid it is
      noteHand = { t, c, s: k.n.s, p: k.n.p, u, lu, pitch, zone: k.zone, u0: k.u0, lu0: k.n.lu };
    },
    drop: () => {                                       // let go: it lands
      const h = noteHand;
      if (proj.noteBox) { proj.noteBox = null; return notesSay(); }
      if (h && h.many) { if (h.du || h.dr) notesMove(t, c, h.du, (p) => pitchOf(rowOf(p) + h.dr), h.copy); return; }
      if (!h || h.t !== t || h.c !== c) return;
      if (h.zone === 2) { if (h.lu !== h.lu0) send("w_noteedit", t, c, h.s, h.p, 1, h.lu); }
      else if (h.zone === 1) { if (h.u !== h.u0 && send("w_noteedit", t, c, h.s, h.p, 4, h.u) !== false) proj.selNote = { t, c, s: Math.floor((h.u + 6) / 24), p: h.p }; }      // (not sent: the note chosen stays the one there, 474)
      else if ((h.u !== h.u0 || h.pitch !== h.p) && send("w_notemove", t, c, h.s, h.p, h.u, h.pitch) !== false) { proj.selNote = { t, c, s: Math.floor((h.u + 6) / 24), p: h.pitch }; noteIs(h.pitch); if (isKit) send("w_padsel", t, h.pitch - 36); }
    },
    end: () => { noteHand = null; proj.noteBox = null; },
    menu: () => notesMenu(mouse),
    click: (p) => {
      const h = noteAt(p.x, p.y), more = mods.shift || shiftHeld;
      if (more) { if (!h) return; const key = nKey(h.n.s, h.n.p), had = many ? [...many] : chosen ? [nKey(chosen.s, chosen.p)] : []; notesSet(t, c, had.includes(key) ? had.filter((q) => q !== key) : [...had, key]); return notesSay(); }
      if (h) { proj.noteMany = null; proj.selNote = { t, c, s: h.n.s, p: h.n.p }; return; }
      if (many) { proj.noteMany = null; proj.selNote = null; return say("NO NOTE IS CHOSEN."); }      // (an empty place with several chosen: they are let go, and nothing is put there)
      putAt(p); },  // a note pressed and let go is chosen, not taken out
    dbl: (p) => { const h = noteAt(p.x, p.y); if (h) { send("w_toggle", t, c, h.n.s, h.n.p); proj.selNote = null; } else putAt(p); } });
  if (proj.noteBox) {
    const xa = Math.round(xOf(Math.min(proj.noteBox.u0, proj.noteBox.u1))), xb = Math.round(xOf(Math.max(proj.noteBox.u0, proj.noteBox.u1))), ya = gy + Math.round((Math.min(proj.noteBox.r0, proj.noteBox.r1) - top) * RH), yb = gy + Math.round((Math.max(proj.noteBox.r0, proj.noteBox.r1) - top) * RH);
    const x0 = Math.max(gx, xa), x1 = Math.min(gx + gwid, xb), y1 = Math.max(gy, ya), y2 = Math.min(gy + ghei, yb); if (x1 > x0 && y2 > y1) { dith(x0, y1, x1 - x0, y2 - y1, "d12", INK); box(x0, y1, x1 - x0, y2 - y1, INK); }
  }
  if (inG && !hov && !drag && !many && !bend && !(mods.shift || shiftHeld)) { const u = Math.floor(unitAt(mouse.x) / SNAP) * SNAP; box(Math.round(xOf(u)), gy + (rowOf(qp) - top) * RH - 1, Math.max(4, Math.round(cw * (SNAP === 1 ? 24 : SNAP) / 24)) + 1, RH + 1, col); }
  const has = new Array(cols).fill(0), hv0 = new Array(len).fill(0);
  for (const n of notes) if (n.s < len) hv0[n.s] = Math.max(hv0[n.s], n.v);
  for (let i = 0; i < cols; i++) has[i] = hv0[(sx + i) % len];
  drawStepLanes({ t, c, col, IW, vy, nl, LH, LHs, ox, n: cols, cw, x0: gx, left: gx, play: play - sx, step: (i) => (sx + i) % len, vel: (i) => has[i], pitch: -1, press: bend ? Gb : null });
  // where the view is, and moving it
  if (vis < rows) scrollBar(W - BARW(), gy, ghei, true, rollTop, vis, rows, (v) => { rollTop = v; }, GREY, "Scroll the notes up and down");
  if (bigBars) { if (cols < vlen) scrollBar(gx, y1, gwid, false, rollX, cols, vlen, (v) => { rollX = v; }, col, "Scroll the notes along: steps " + (sx + 1) + " to " + (sx + cols) + " of " + vlen + " show"); }
  else if (cols < len) { const tw2 = Math.max(6, Math.round(gwid * cols / len)); rect(gx + Math.round(sx / (len - cols) * (gwid - tw2)), y1 - 1, tw2, 1, col); }
  hits.push({ x: ox + IW, y: yg, w: W - IW, h: y1 - yg, wheel: (dx, dy, e) => {
      const mx2 = mouse.x - ox;
      if ((e.metaKey || e.ctrlKey) && mx2 >= gx && mx2 < gx + gwid && mouse.y >= yg && mouse.y < gy + ghei) return nWheel(dy || dx);      // Cmd or Ctrl over the notes: the zoom (513)
      if (e.shiftKey || Math.abs(dx) > Math.abs(dy)) rollX += (dx || dy) / cw; else rollTop += dy / RH; },
    pan: { start: () => [rollX, rollTop], drag: (d, v0) => { rollX = v0[0] - d.dx / cw; rollTop = v0[1] - d.dy / RH; } } });
  hits.push({ x: ox + gx, y: yg, w: gwid, h: RUL, wheel: (dx, dy) => { if (Math.abs(dx) > Math.abs(dy)) rollX += dx / cw; else nWheel(dy); },      // the ruler: the wheel zooms; the middle button zooms and moves along as the left does
    pan: { cursor: "move", start: () => nStart(mouse), drag: nDrag, end: nEnd } });
  // two fingers pinched over the notes or their ruler (700): the notes' time zooms, and the step and the row that were under the fingers stay under them
  hits.push({ x: ox + gx, y: yg, w: gwid, h: RUL + ghei, pinch: { start: (x, y) => ({ bw: cw, at: (x - ox - gx) / cw + sx, row: top + y / RH }), to: (v, k, x, y) => { noteZoomAt(v.bw * k, v.at, x - ox - gx); rollTop = v.row - y / RH; }, end: (c0) => noteZoomEnd(c0, ui.cw || c0) } });
}
// The lanes under a clip's notes: each shows one thing about every step, and its button chooses which. G says where
// the steps are: n of them, each cw wide from x0 (nothing is drawn left of G.left), the i-th being the clip's step
// G.step(i). G.vel(i) is the velocity of what sounds there (0: nothing) and G.pitch the pitch a velocity is written
// to (-1: every note of the step).
// A lower lane's height (the arranger's notes, answer 7): its upper edge is a handle (audit 183), 22 dots to 72; the page's own
const laneH = (li) => Math.max(22, Math.min(72, (ui.llh && ui.llh[li]) | 0 || 22));
// With an item chosen on the timeline and the CLIP tab open, a lane can show one of the track's timeline lanes (TL
// LEVEL ..): the same lane as in the arrange view, over the item's bars (docs/mockups/arranger/NOTES.md 5)
const TLN = ALN.map((n) => "TL " + n);
const stepLen16 = (sp) => [16, 8, 4, 2, 4 / 3, 1, 2 / 3, 0.5][sp & 7];     // a step of each rate, in sixteenths
function drawStepLanes(G) {
  const { t, c, col, IW, vy, nl, ox, n, cw, x0, left, play } = G, tg = G.trigs || S.trigs || [], mx = mouse.x - ox, right = W - 6, LHs = G.LHs || Array(nl).fill(G.LH);
  const KS = G.kinds || null;                            // (a return's: CHANCE, CONDITION, FUNCTION and FN AMOUNT, 272)
  const kOf = []; if (KS) {                             // .. a lane set to what a return's step has not shows the first of its kinds no other lane shows
    for (let li = 0; li < nl; li++) { const r = (ui.lanes[li] | 0) % LANES.length; kOf[li] = KS.includes(r) ? r : -1; }
    for (let li = 0; li < nl; li++) if (kOf[li] < 0) kOf[li] = KS.find((k) => !kOf.includes(k)) ?? KS[0]; }
  const it = arrChosen(), item = it && it.t === t && it.clip === c ? it : null;
  rect(IW, vy, W - IW, 1, LINE);
  for (let li = 0, ly = vy; li < nl; ly += LHs[li], li++) {
    const LH = LHs[li], raw0 = ui.lanes[li] | 0, raw = KS ? kOf[li] : raw0, tl = !KS && raw >= LANES.length && item ? raw - LANES.length : -1, kind = tl >= 0 ? 0 : raw % LANES.length, lb = ly + LH - 2, lh = LH - 5, name2 = tl >= 0 ? TLN[tl] : LANES[kind];
    if (li) rect(IW, ly, W - IW, 1, GREY);
    const press = !li && G.press;                        // BEND: the first lane is the notes' pressure, whatever it shows with NOTES (809)
    if (press) { hit(3, ly + 5, IW - 8, 13, { tip: "The first lane is the notes' pressure while BEND is chosen. With NOTES it shows " + name2 + " again" }); box(3, ly + 5, IW - 8, 13, INK); text(6, ly + 8, "PRESSURE", INK); }
    const ob = !press && hit(3, ly + 5, IW - 8, 13, { tip: "Lane " + (li + 1) + " shows " + name2 + ". Click to choose what it shows" + (item ? ": the clip's own, or the timeline's under this item" : ""),
      click: () => openMenu(ox + 3, ly - 60, "LANE " + (li + 1) + " SHOWS", [...LANES, ...(item && !KS ? TLN : [])].map((nm, k) => ({ label: nm, k, on: k === (tl >= 0 ? raw : kind), pick: () => { ui.lanes[li] = k; keep(); say("LANE " + (li + 1) + " SHOWS " + nm + "."); } })).filter((r) => !KS || KS.includes(r.k))) });
    if (!press) { box(3, ly + 5, IW - 8, 13, ob ? col : INK); text(6, ly + 8, name2.slice(0, 10), ob ? col : INK);
    rect(IW - 14, ly + 10, 5, 1, ob ? col : INK); rect(IW - 13, ly + 11, 3, 1, ob ? col : INK); rect(IW - 12, ly + 12, 1, 1, ob ? col : INK); }
    {                                                   // its upper edge: the lane's height. The lanes stand on the panel's foot and grow upward, so the edge dragged is the edge that moves (the owner, audit 183)
      const hy = ly, lo = press ? press.lane0 : 22, hov = grip(IW, hy - 1, W - IW, 3, { tip: "Lane " + (li + 1) + " is " + LH + " dots tall. Drag its upper edge up for more height, down for less, " + lo + " to 72; double-click for " + lo, cursor: "ns-resize",
        start: () => LH, drag: (d, h0) => { const h = Math.max(lo, Math.min(72, Math.round(h0 - d.dy))); if (h !== Math.max(lo, laneH(li))) { ui.llh = ui.llh || []; ui.llh[li] = h; } }, end: () => keep(), dbl: () => { ui.llh = ui.llh || []; ui.llh[li] = 22; keep(); } });
      if (hov) rect(IW, hy, W - IW, 1, INK);
    }
    if (press) { nbLane(press, ly, LH, left, right); continue; }
    if (tl >= 0) {                                      // the timeline's lane over the item's bars: bar numbers along its top, worked on as in the arrange view
      const pw = cw / stepLen16(S.steps[2] & 7), xs = x0 - item.at * pw;
      if (LH >= 40) text(3, ly + 23, "THE TIMELINE'S", DIM), text(3, ly + 32, fitw("BARS " + (Math.floor(item.at / 16) + 1) + " TO " + Math.ceil((item.at + item.len) / 16), IW - 6), DIM);
      clipTo({ x: left, y: ly, w: right - left, h: LH });
      g.save(); g.beginPath(); g.rect(left, ly, right - left, LH); g.clip();
      for (let b = Math.ceil(item.at / 16); b * 16 < item.at + item.len; b++) { const bx2 = Math.round(xs + b * 16 * pw); rect(bx2, ly + 1, 1, LH - 2, OFF); text(bx2 + 3, ly + 3, b + 1, DIM); }
      const ln = laneOf(t, 0, tl);                     // (the mixer's value tl: its lane by number, or none yet, 525)
      arrLane(t, ln >= 0 ? ln : -1 - tl, ly + 10, LH - 10, left, right - left, xs, pw, item.at, item.at + item.len, arrWriting() ? WRITING_WHY : null);
      g.restore(); clipTo(null);
      continue;
    }
    const own = G.padv && kind >= 1 && kind <= 3, pv = (i) => G.padv(i);      // a kit under LANES: the chosen pad's own on its note there
    const val = (i) => { const o = G.step(i) * 6; if (own && pv(i)) { const n = pv(i); return kind === 1 ? n.ch : kind === 2 ? n.cd : n.rt; } return kind === 0 ? G.vel(i) : kind === 1 ? tg[o] : kind === 2 ? tg[o + 1] : kind === 3 ? tg[o + 2] : kind === 4 ? tg[o + 3] : tg[o + 4] - 128; };
    if (own && G.padName) text(IW + 3, ly + 8, fitw("OF " + G.padName, Math.max(8, left - IW - 6)), DIM);
    const word = (v) => kind === 2 ? (v ? CONDS[v] || String(v) : "") : kind === 3 ? (v > 1 ? "X" + v : "") : kind === 4 ? (v ? (FUNCS[v] || String(v)).slice(0, 6) : "") : String(v);
    clipTo({ x: left, y: ly, w: right - left, h: LH });
    g.save(); g.beginPath(); g.rect(left, ly, right - left, LH); g.clip();
    for (let i = 0; i < n; i++) {
      const x = x0 + i * cw, v = val(i), lit = i === play, hv = G.vel(i);
      if (x + cw < left || x > right) continue;
      if (kind === 0) { if (v) rect(x + 1, lb - Math.max(1, Math.round(v / 127 * lh)), cw - 2, Math.max(1, Math.round(v / 127 * lh)), lit ? INK : col); else rect(x + (cw >> 1), lb - 1, 1, 1, GREY); }
      else if (kind === 1) { const bh = Math.max(1, Math.round((v || 100) / 100 * lh)); if (hv || v < 100) { dith(x + 1, lb - bh, cw - 2, bh, "d50", hv ? col : GREY); rect(x + 1, lb - bh, cw - 2, 1, hv ? col : GREY); } else rect(x + (cw >> 1), lb - 1, 1, 1, GREY); }
      else {
        const w5 = word(v), shown = kind === 5 ? tg[G.step(i) * 6 + 3] > 0 : w5 !== "";
        if (shown) { rect(x + 1, ly + 5, tw(w5) + 5, 12, PAPER); box(x + 1, ly + 5, tw(w5) + 5, 12, col); text(x + 4, ly + 8, w5, lit ? col : INK); } else rect(x + (cw >> 1), lb - 1, 1, 1, GREY);
      }
    }
    const hi = Math.floor((mx - x0) / cw), hov = hi >= 0 && hi < n && mx >= left && mouse.y >= ly && mouse.y < ly + LH ? hi : -1;
    const tip = hov < 0 ? "" : name2 + " of step " + (G.step(hov) + 1) + ": " + (kind === 0 ? (G.vel(hov) || "no note") : kind === 1 ? val(hov) + " %" : word(val(hov)) || "none") + (kind < 2 ? ". Drag up or down, and across for more steps" : ". Drag up or down; click to set or clear it");
    if (kind < 2) {                                     // bars: painted with the mouse
      const paint = () => {
        const i = Math.floor((mouse.x - ox - x0) / cw), v = Math.max(0, Math.min(1, (lb - mouse.y) / lh));
        if (i < 0 || i >= n) return 0;
        if (kind === 0) send("w_note", t, c, G.step(i), G.pitch, Math.max(1, Math.round(v * 127)), -1); else send("w_trig", t, c, G.step(i), 0, Math.max(1, Math.round(v * 100)));
        return 0;
      };
      hit(x0, ly + 1, n * cw, LH - 1, { tip, start: paint, drag: paint });
    } else {                                            // words: a step's own value, dragged up and down
      const field = kind - 1, at = (p) => Math.max(0, Math.min(n - 1, Math.floor((p.x - ox - x0) / cw))), rest = kind === 3 ? 1 : kind === 5 ? 1 : 0;
      hit(x0, ly + 1, n * cw, LH - 1, { tip, start: (p) => ({ s: G.step(at(p)), v: val(at(p)) }),
        drag: (d, k) => send("w_trig", t, c, k.s, field, k.v + Math.round(upOf(d) / 4)),
        click: (p) => { const i = at(p), v = val(i); send("w_trig", t, c, G.step(i), field, v === rest ? rest + 1 : rest); } });
    }
    g.restore(); clipTo(null);
  }
}
// The lane editor: a kit's clip under the LANES sequencer. Each pad is a lane with its own row of steps, and beside
// its name what its pad holds, the pitch it plays, and its own length, rate, direction and hits (spread evenly over
// its length). Time runs across: a lane at a slower rate has wider steps. Solid cells are the lane's own steps; the
// dithered ones after them are the same steps coming round again.
const RATES = ["1/1", "1/2", "1/4", "1/8", "1/8T", "1/16", "1/16T", "1/32"], RT16 = [16, 8, 4, 2, 4 / 3, 1, 2 / 3, 0.5];
const DIRS = [">", "<", "<>", "?"], DIRN = ["FORWARD", "REVERSE", "THERE AND BACK", "RANDOM"];
let laneX = 0;                                          // how far along the view starts, in sixteenths
// A lane's right-click list (docs/M0-AUDIT.md 55): its notes out, or its length, rate and direction the clip's again.
function laneMenu(t, c, l) {
  const label = padLabel(l), q = S.lanes ? S.lanes[l * 8 + 3] : 0, n = clipOf(model, t, c).notes.filter((k) => k[2] === 36 + l).length;
  noteIs(36 + l); send("w_padsel", t, l);
  openMenu(mouse.x, mouse.y, "LANE " + (l + 1) + "  " + label, [
    { label: "CLEAR THE LANE", tip: n ? "Take " + label + "'s " + n + (n === 1 ? " note" : " notes") + " out of this clip. Its length, rate and direction stay" : label + " has no notes in this clip",
      pick: () => { if (!n) return say(label + " HAS NO NOTES IN THIS CLIP."); send("w_notedel", t, c, -1, 36 + l); say("CLEARED " + label + ": " + n + (n === 1 ? " NOTE" : " NOTES") + " OUT OF CLIP " + (c + 1) + "."); } },
    { label: "RESET TO DEFAULTS", tip: q ? label + "'s length, rate and direction become the clip's again. Its notes stay" : label + " already follows the clip",
      pick: () => { if (!q) return say(label + " ALREADY FOLLOWS THE CLIP."); send("w_lane", t, c, l, 0, 0); send("w_lane", t, c, l, 1, -1); send("w_lane", t, c, l, 2, -1); say(label + " FOLLOWS THE CLIP AGAIN: ITS LENGTH, RATE AND DIRECTION."); } },
    { label: "CLEAR AND RESET", tip: "Both: " + label + "'s notes out, and its length, rate and direction the clip's again",
      pick: () => { send("w_notedel", t, c, -1, 36 + l); send("w_lane", t, c, l, 0, 0); send("w_lane", t, c, l, 1, -1); send("w_lane", t, c, l, 2, -1); say(label + " IS CLEARED AND FOLLOWS THE CLIP AGAIN."); } }]);
}
function drawLaneEd(t, c, y0, y1, IW, notes, col, ox) {
  const L = S.lanes, KW = 150, RH = 12, RUL = 9, LH = 22, nl = Math.max(1, Math.min(3, Math.floor((y1 - y0 - RUL - 56) / LH))), vy = y1 - nl * LH, gx = IW + KW, gy = y0 + RUL, gw = W - gx - (bigBars ? BARW() + 2 : 8);
  const vis = Math.max(1, Math.min(16, Math.floor((vy - gy - 1) / RH))), W16 = Math.max(6, Math.min(14, Math.floor(gw / 32))), cur = Math.max(0, Math.min(NPAD - 1, lastPitch - 36));
  const lane = (l) => ({ len: Math.max(1, L[l * 8]), sp: L[l * 8 + 1] & 7, dir: L[l * 8 + 2] & 3, own: L[l * 8 + 3], pos: L[l * 8 + 4] - 1, src: L[l * 8 + 5], plays: L[l * 8 + 6] });
  const cwOf = (q) => Math.max(2, Math.round(W16 * RT16[q.sp])), has = (l, st) => notes.find((n) => n.p === 36 + l && n.s === st);
  if ((proj.rollKey & 4095) !== S.at) { proj.rollKey = S.at; rollTop = 0; laneX = 0; }
  let maxT = 16;
  for (let l = 0; l < NPAD; l++) { const q = lane(l); maxT = Math.max(maxT, q.len * RT16[q.sp] * 2); }
  rollTop = Math.max(0, Math.min(NPAD - vis, rollTop)); laneX = Math.max(0, Math.min(Math.max(0, maxT - gw / W16), laneX));
  rollWide = maxT > gw / W16;
  const top = Math.round(rollTop), sx = Math.round(laneX * W16), mx = mouse.x - ox;
  [["LANE", 3], ["LEN", 54], ["RATE", 78], ["DIR", 108], ["HITS", 127]].forEach(([w, x]) => text(IW + x, y0 + 1, w, DIM));
  rect(gx - 1, y0, 1, vy - y0, LINE);
  for (let i = 0; i < vis; i++) {                       // each lane's own things, beside its name
    const l = top + i, q = lane(l), y = gy + i * RH, label = padLabel(l), me = l === cur, cnt = notes.filter((n) => n.p === 36 + l && n.s < q.len).length;
    const overN = hit(IW, y, 50, RH, { tip: label + ", pad " + noteName(36 + l) + ". Press to hear it and choose its lane", start: () => { notePlayed(36 + l); send("w_padsel", t, l); send("w_pad", t, 36 + l, 100); return 0; }, drag: () => {}, end: () => send("w_pad", t, 36 + l, 0), menu: () => laneMenu(t, c, l) });
    if (me) rect(IW, y, 2, RH - 1, col);
    text(IW + 4, y + 2, label.slice(0, 7), overN || me ? col : INK);
    const cell = (x, w, word, on, o) => button(IW + x, y, w, RH - 1, word, on, { ...o, menu: () => laneMenu(t, c, l) }, col);
    cell(52, 22, String(q.len), !!(q.own & 1), { tip: label + " is " + q.len + " steps long" + (q.own & 1 ? ", its own length" : ", the clip's") + ". Drag up or down; double-click for the clip's length",
      start: () => q.len, drag: (d, v0) => send("w_lane", t, c, l, 0, Math.max(1, Math.min(64, v0 + Math.round(upOf(d) / 4)))), dbl: () => send("w_lane", t, c, l, 0, 0) });
    const ry = y, rateList = () => [...RATES.map((nm, k) => ({ label: nm, on: !!(q.own & 2) && q.sp === k, tip: "A step of " + label + " lasts " + nm, pick: () => send("w_lane", t, c, l, 1, k) })),
      { label: "THE CLIP'S RATE", on: !(q.own & 2), pick: () => send("w_lane", t, c, l, 1, -1) }];
    cell(76, 32, RATES[q.sp], !!(q.own & 2), { tip: "A step of " + label + " lasts " + RATES[q.sp] + (q.own & 2 ? ", its own rate" : ", the clip's") + ". Click to choose", click: () => openMenu(ox + IW + 76, ry + RH, "A STEP LASTS", rateList()) });
    cell(110, 14, DIRS[q.dir], !!(q.own & 4), { tip: label + " runs " + DIRN[q.dir] + ". Click for " + DIRN[(q.dir + 1) % 4], click: () => send("w_lane", t, c, l, 2, (q.dir + 1) % 4) });
    cell(126, 20, String(cnt), false, { tip: label + " has " + cnt + (cnt === 1 ? " hit" : " hits") + " in its " + q.len + " steps. Drag up or down to spread that many evenly",
      start: () => cnt, drag: (d, v0) => send("w_lane", t, c, l, 3, Math.max(0, Math.min(q.len, v0 + Math.round(upOf(d) / 4)))) });
  }
  // the steps: clipped to their part of the screen
  clipTo({ x: gx, y: y0, w: gw + 2, h: vy - y0 });
  g.save(); g.beginPath(); g.rect(gx, y0, gw + 2, vy - y0); g.clip();
  for (let b = Math.floor(laneX / 4); gx + b * 4 * W16 - sx < gx + gw; b++) {      // the ruler: bars and beats
    const x = gx + b * 4 * W16 - sx;
    if (b % 4 === 0) { rect(x, y0, 1, RUL + vis * RH); text(x + 3, y0 + 1, b / 4 + 1); } else rect(x, y0 + 5, 1, 4, GREY);
  }
  for (let i = 0; i < vis; i++) {
    const l = top + i, q = lane(l), y = gy + i * RH, cw = cwOf(q), label = padLabel(l);
    const kAt = (px) => Math.floor((px - ox - gx + sx) / cw), hk = mx >= gx && mouse.y >= y && mouse.y < y + RH ? kAt(mouse.x) : -1;
    for (let k = Math.max(0, Math.floor(sx / cw)); gx + k * cw - sx < gx + gw; k++) {
      const x = gx + k * cw - sx, st = k % q.len, on = has(l, st), rep = k >= q.len, lit = !rep && st === q.pos;
      if (rep) { if (on) dith(x + 1, y + 1, cw - 1, RH - 3, "d50", col); else if (cw > 3) rect(x + (cw >> 1), y + (RH >> 1) - 1, 1, 1, GREY); }
      else if (on) {                                    // a pad's step and what is its own (docs/mockups/lanes/NOTES.md): dithered, sliced, notched
        const ink = lit ? INK : col, w = cw - 1, h = RH - 3, sl = Math.min(4, on.rt | 0);
        if (on.ch < 100) { dith(x + 1, y + 1, w, h, "d50", ink); box(x + 1, y + 1, w, h, ink); }
        else if (sl > 1 && w >= sl * 2) { const sw = Math.floor((w - (sl - 1)) / sl); for (let k2 = 0; k2 < sl; k2++) rect(x + 1 + k2 * (sw + 1), y + 1, k2 === sl - 1 ? w - k2 * (sw + 1) : sw, h, ink); }
        else fillr(x + 1, y + 1, w, h, ink);
        if (on.ch < 100 && sl > 1 && w >= sl * 2) { const sw = Math.floor((w - (sl - 1)) / sl); for (let k2 = 1; k2 < sl; k2++) rect(x + k2 * (sw + 1), y + 1, 1, h, PANEL); }
        if (on.cd) rect(x + w - 2, y + 1, 3, 3, PANEL);   // a condition: a notch from its upper right corner
      }
      else box(x + 1, y + 1, cw - 1, RH - 3, k === hk ? col : lit ? INK : st % 4 ? LINE : GREY);
    }
    hit(gx, y, gw, RH, { menu: () => laneMenu(t, c, l), tip: hk < 0 ? "" : label + ", step " + (hk % q.len + 1) + " of " + q.len + (has(l, hk % q.len) ? ", on" : ", off") + (hk >= q.len ? ". This is the lane coming round again" : "") + ". Click to turn it " + (has(l, hk % q.len) ? "off, its locks with it" : "on"),
      click: (p) => { const k = kAt(p.x); if (k < 0) return; noteIs(36 + l); send("w_padsel", t, l); send("w_toggle", t, c, k % q.len, 36 + l); } });
    {   // where the lane's own steps end: a handle, dragged along to make the lane longer or shorter
      const ex = gx + q.len * cw - sx, grab = drag && drag.r.lane === l;
      const oe = ex >= gx - 3 && hit(ex - 3, y, 7, RH, { lane: l, cursor: "ew-resize", menu: () => laneMenu(t, c, l),
        tip: label + " is " + q.len + (q.len === 1 ? " step" : " steps") + " long" + (q.own & 1 ? ", its own length" : ", the clip's") + ". Drag its end along to make it longer or shorter, to 64 steps. Double-click for the clip's length",
        start: () => q.len, drag: (d, v0) => send("w_lane", t, c, l, 0, Math.max(1, Math.min(64, v0 + Math.round(d.dx / cw)))), dbl: () => send("w_lane", t, c, l, 0, 0) });
      rect(ex, y, 1, RH - 1, q.own ? col : GREY);
      if (oe || grab) rect(ex - 1, y, 3, RH - 1, INK);
    }
  }
  g.restore(); clipTo(null);
  if (vis < NPAD) scrollBar(W - BARW(), gy, vis * RH, true, rollTop, vis, NPAD, (v) => { rollTop = v; }, GREY, "Scroll the lanes up and down");
  if (bigBars && rollWide) scrollBar(gx, y1, gw, false, laneX, gw / W16, maxT, (v) => { laneX = v; }, col, "Scroll the lanes along");
  // under them, the chosen lane's steps one by one
  const q = lane(cur), cw = cwOf(q);
  drawStepLanes({ t, c, col, IW, vy, nl, LH, ox, n: q.len, cw, x0: gx - sx, left: gx, play: q.pos, step: (i) => i, vel: (i) => { const n = has(cur, i); return n ? n.v : 0; }, pitch: 36 + cur,
    padv: (i) => has(cur, i) || null, padName: padLabel(cur) });      // RATCHET, CHANCE and CONDITION are the chosen pad's: "OF SNARE"
  hits.push({ x: ox + gx, y: y0, w: W - gx, h: y1 - y0, wheel: (dx, dy, e) => { if (e.shiftKey || Math.abs(dx) > Math.abs(dy)) laneX += (dx || dy) / W16; else rollTop += dy / RH; },
    pan: { start: () => [laneX, rollTop], drag: (d, v0) => { laneX = v0[0] - d.dx / W16; rollTop = v0[1] - d.dy / RH; } } });
}
// The Info box (docs/M0-AUDIT.md 53): as Live's Info View, a frame at the lower left, as tall as the devices, that
// says in full what the thing under the pointer is and does. The ? at the left of the status line opens and shuts it.
// What a device has to explain is said here (its `help`), not written on the device.
const infoOn = () => ui.info !== false && !PHONE;
const infoTop = () => (TABY > SY + 40 && TABY < H - STAT - 40 ? TABY : H - STAT - 212);
let infoText = "";
function wrapWords(str, wide) {                         // wide: the room, in dots
  const out = [];
  for (const para of String(str).split("\n")) {
    let ln = "";
    for (const w of para.split(" ")) {
      if (ln && tw(ln + " " + w) > wide) { out.push(ln); ln = w; } else ln = ln ? ln + " " + w : w;
      while (ln.length > 1 && tw(ln) > wide) { const head = fitw(ln, wide + 1) || ln[0]; out.push(head); ln = ln.slice(head.length); }
    }
    out.push(ln);
  }
  return out;
}
// The Info box's text laid out: [line, colour, height, indent] rows (a line "-" is a rule), cols the dots a line has
function infoRows(words, cols, c = ACC.browser) {
  const cut = words.search(/[.:] /), head = cut > 0 && cut < 60 ? words.slice(0, cut + 1) : "", rest = head ? words.slice(cut + 2) : words;
  // Not one block: every sentence (and every line the text breaks itself) is a short paragraph of its own, with a gap
  // between, so a long help reads as steps. What does not fit scrolls with the wheel while the pointer is in the box.
  const rows = [];                                      // [line, colour, height, indent; a line "-" is a rule]
  const lines = words.split("\n"), shaped = lines.length > 1 && lines.slice(1).some((l) => /^(# |- )/.test(l));
  if (shaped) {                                         // a help in the help file's shape: the name, a summary, headings, points
    lines.forEach((l, k) => {
      l = l.trim();
      if (!l) return;
      if (k === 0) { wrapWords(l, cols).forEach((q) => rows.push([q, INK, 9, 6])); rows.push(["-", c, 6, 6]); return; }
      if (l.startsWith("# ")) { rows.push(["", DIM, 4, 6]); wrapWords(l.slice(2), cols).forEach((q) => rows.push([q, c, 10, 6])); return; }
      if (l.startsWith("- ")) { wrapWords(l.slice(2), cols - 8).forEach((q, i) => rows.push([(i ? "" : "\u2022") + "\t" + q, DIM, 9, 6])); return; }
      wrapWords(l, cols).forEach((q) => rows.push([q, k === 1 ? INK : DIM, 9, 6])); rows.push(["", DIM, 3, 6]);
    });
  } else {
    const paras = rest.split("\n").flatMap((p) => p.split(/(?<=[^ ][.!?;])\s+(?=[A-Z0-9"(])/)).map((p) => p.trim()).filter(Boolean);
    if (head) { wrapWords(head, cols).forEach((l) => rows.push([l, INK, 9, 6])); rows.push(["", INK, 5, 6]); }
    paras.forEach((p, k) => { if (k) rows.push(["", DIM, 4, 6]); wrapWords(p, cols).forEach((l) => rows.push([l, DIM, 9, 6])); });
  }
  return rows;
}
// The Info box takes what the pointer is on only once it rests there: on the same thing for INFO_REST ms, the pointer
// moving slowly the while; crossing other things on the way does not change it. A press, a drag and a finger change it
// at once, and once it has settled on a thing it follows that thing's words as they change (a value turned)
const INFO_REST = 150, INFO_FAST = 0.25;                // ms; points a millisecond: faster than this is passing over
let said = "";                                          // the words last handed to a screen reader
function tellWords(w) { said = w; words.textContent = w; }
function infoAtOnce() { infoNow = true; }               // a press: what is under it is shown without waiting for the pointer to rest
let infoWho = "", infoWhoAt = 0, infoSettled = "", infoNow = false, infoFastAt = 0, infoLast = null;
function infoPointer(e) {                               // a pointer's move: how fast it goes
  const t = performance.now(), l = infoLast;
  infoLast = { x: e.clientX, y: e.clientY, t };
  if (l && t > l.t && Math.hypot(e.clientX - l.x, e.clientY - l.y) / (t - l.t) > INFO_FAST) infoFastAt = t;
}
function drawInfo(tip, who = "") {
  if (!infoOn()) return;
  const y = infoTop(), h = H - STAT - y, w = BWID, c = ACC.browser, inside = mouse.x >= 0 && mouse.x < w && mouse.y >= y && mouse.y < y + h;
  panel(0, y + 1, w - 2, h - 2, GREY);
  const oc = hit(1, y + 1, 12, 10, { tip: "Shut the Info box. The ? at the lower left opens it again", click: () => { ui.info = false; keep(); } });
  fillr(3, y + 3, 10, 9, oc ? GREY : OFF); rect(5, y + 7, 6, 1, INK);
  text(17, y + 4, "?", c); text(28, y + 4, "INFO", INK);
  if (tip && !inside) {
    if (who !== infoWho) { infoWho = who; infoWhoAt = performance.now(); }
    const t = performance.now(), rested = t - infoWhoAt >= INFO_REST && t - infoFastAt >= INFO_REST;
    const held = drag && drag.r && who === drag.r.x + "," + drag.r.y + "," + drag.r.w + "," + drag.r.h;      // (what is being dragged, not what the pointer crosses meanwhile)
    if (infoNow || held || who === infoSettled || who.startsWith("!") || (rested && !drag)) { infoText = tip; infoSettled = who; }
  }
  infoNow = false;
  const words = (infoText || "Point at anything to read what it is and what it does.\nThis box shuts with the ? at the lower left.").toUpperCase();
  const rows = infoRows(words, Math.max(48, w - 13), c);
  const total = rows.reduce((a, r) => a + r[2], 0), view = total > h - 22 ? h - 32 : h - 22, over = Math.max(0, total - view);     // (the last row kept for MORE when it does not all fit)
  if (infoText !== infoSeen) { infoSeen = infoText; infoScroll = 0; }
  infoScroll = Math.max(0, Math.min(over, infoScroll));
  if (over > 0) hits.push({ x: 0, y, w, h, list: true, wheel: (dx, dy) => { infoScroll = Math.max(0, Math.min(over, infoScroll + dy)); }, pan: { start: () => infoScroll, drag: (d, v0) => { infoScroll = Math.max(0, Math.min(over, v0 - d.dy)); } } });
  g.save(); g.beginPath(); g.rect(0, y + 16, w, view + 2); g.clip();
  let ly = y + 18 - infoScroll;
  rows.forEach(([l, col, rh, ix]) => {
    if (l && ly >= y + 16 && ly + 7 <= y + 18 + view) {
      if (l === "-") rect(ix, ly + 1, w - 18, 1, fade(col, 0.6));
      else if (l.includes("\t")) { const [mk, q] = l.split("\t"); if (mk) rect(ix + 1, ly + 2, 3, 3, c); text(ix + 8, ly, q, col); }
      else text(ix, ly, l, col);
    }
    ly += rh;
  });
  g.restore();
  if (over > 0) {                                       // more above or below: a small mark at the right edge, and the scroll's place
    const bh = Math.max(8, Math.round(view * view / total)), by = y + 16 + Math.round(infoScroll / over * (view - bh));
    rect(w - 6, y + 16, 2, view, WELL); rect(w - 6, by, 2, bh, c);
    text(6, H - STAT - 11, infoScroll < over ? "MORE: THE WHEEL, HERE" : "THE END", fade(c, 0.8));
  }
}
let infoSeen = null, infoScroll = 0;                    // the Info box's text last drawn, and how far down it is scrolled
// The keyboard on the screen (docs/mockups/30-seq-keys.png): a band under the steps, opened by a switch at the foot,
// for a mouse or fingers in place of the computer's keys. It is the Move's own pad layouts drawn as wide as the page,
// and the layout is the track's pad layout, the value the Move has, so the page's keys and the Move's pads agree.
// The track's colour: the notes in hand, or with a step chosen that step's notes (a key pressed then goes in, or comes
// out if it is lit). White: sounding now. A note of the scale is a lighter block with its name; the root has its
// octave and a mark in the track's colour. HOLD keeps keys down, so that a mouse can build a chord.
const keyRH = () => (H >= 560 ? 30 : 22), keysH = () => (!PHONE && ui.keys ? 3 * keyRH() + 4 : 0);
const keyHeld = new Map(), keyNow = new Set();           // HOLD: the keys kept down (pitch -> track); the keys under the pointer now
function keysLet() { for (const [p, t] of keyHeld) { handUp(t, p); send("w_pad", t, p, 0); } keyHeld.clear(); }
function trackScale(t) {                                 // the scale a track follows: the project's, its own, or none (ivs null)
  const Tm = (model && model.tracks && model.tracks[t]) || {}, src = (Tm.ssrc | 0) % 3, root = (src === 2 ? Tm.sroot | 0 : S.state[13] | 0) % 12, sc = src === 2 ? Tm.sscale | 0 : S.state[14] | 0;
  const ivs = src === 1 ? null : SCALE_IV[sc] || SCALE_IV[0];
  let mask = 0xfff;
  if (ivs) { mask = 0; for (const iv of ivs) mask |= 1 << (root + iv) % 12; }
  return { src, root, sc, ivs, mask, name: ivs ? NOTEN[root] + " " + (SCALEN[sc] || "") : "" };
}
const KEYLAY = ["ISO KEY", "ISO CHROM", "PIANO"];
const KEYLAYW = ["only the scale's notes, a row three of its steps above the row below, as the Move's pads in key: no wrong note to hit", "every semitone, a row a fourth above the row below", "a piano, as the Move's two and four octave layouts, in dark blocks so that white can still mean now"];
// the layout the Move's pads really have on track t: an instrument's own (STRUM, TANKS, RADIO), on a track without that instrument, is the one in key (core/model.c, m_layout)
function keyLayOf(t) {
  const lay = ((model && model.tracks[t] && model.tracks[t].layout) | 0);
  return lay > 3 && !(lay === 4 ? isStrum(t) : lay === 5 ? isBrackish(t) : isRadio(t)) ? 0 : lay;
}
function drawKeys() {
  const KH = keysH();
  if (!KH) return;
  const t = sel.t, T = tr(t), c = tcol(t), y = BOT + 3, rh = keyRH(), x0 = 62, scw = Math.max(24, Math.min(64, Math.floor((W - x0 - 2) / 16))), wid = scw * 16, kit = T.type === 2, hgt = 3 * rh - 2, ox = OX;
  rect(0, BOT, W, KH, PAPER); rect(0, BOT, W, 1, LINE);
  hit(0, BOT, W, KH, {});
  for (const kt of keyHeld.values()) if (kt !== t) { keysLet(); break; }      // another track chosen: its held keys are let go
  text(4, y + 2, "KEYS");
  if (showMaster || T.type === 3 || !model) { text(x0, y + 2, showMaster ? "THE RETURNS AND THE MASTER HAVE NO KEYS." : "AN AUDIO TRACK HAS NO KEYS.", DIM); return; }
  const Tm = model.tracks[t] || {}, lay = keyLayOf(t), li = lay <= 0 ? 0 : lay === 1 ? 1 : 2, bd = pbOf(t), sc = kit ? { ivs: null, mask: 0xfff, root: 0, name: "" } : trackScale(t), sy = rh >= 30 ? [13, 29, 45] : [11, 25, 39];
  const chosen = lockSet.size > 0 && lockStep >= 0, hold = !!ui.keyHold, tum = S.seq[t] === 2, all = clipOf(model, t, sel.c).notes, play = T.clip === sel.c && S.state[0] > 0 ? T.step : -1;
  // what is lit
  const handSet = new Set(chosen ? all.filter((n) => lockSet.has(n[0])).map((n) => n[2]) : kit ? [lastPitch] : handOf(t).map((h) => h[0])), nowSet = new Set([...keyNow, ...keyHeld.keys()]);
  if (play >= 0) for (const n of all) if (n[0] <= play && play < n[0] + Math.max(1, Math.ceil(n[4] / 24))) nowSet.add(n[2]);
  { const h = hands.get(t); if (h) for (const p of h.down) nowSet.add(p); }
  for (const h of held.values()) if (h[0] === t) nowSet.add(h[1]);
  // its own few controls, in the steps' label column
  if (kit) button(4, y + sy[0], 54, 13, "PADS", false, { tip: "A kit's keys are its pads: the sixteen of the bank shown, named. The chosen pad is lit" }, c);
  else {
    button(4, y + sy[0], 54, 13, lay === 4 ? "STRUM" : lay === 5 ? "TANKS" : lay === 6 ? "RADIO" : KEYLAY[li], false, { tip: "Layout: " + KEYLAY[li].toLowerCase() + ", " + KEYLAYW[li] + ". It is the track's pad layout, the one the Move's pads have. Click to choose",
      click: () => openMenu(ox + 4, y - 30, "LAYOUT", [...KEYLAY.map((nm, i) => ({ label: nm, on: i === li, tip: nm + ": " + KEYLAYW[i], pick: () => { send("w_set", t, 0, 0, i); say("LAYOUT " + nm + ": " + KEYLAYW[i].toUpperCase() + (bd.on && !bd.never && i < 2 ? ". THE LEFT COLUMN BENDS." : ".")); } })), ...pbRows(t, ox + 4, y - 60, li === 2)]) }, c);
    const low = (li === 2 ? 36 : li === 1 || !sc.ivs ? 43 : 36 + sc.root) + 12 * kbOct, oct = (d) => { octBy(d); say("THE KEYS NOW START AT " + noteSaid((li === 2 ? 36 : li === 1 || !sc.ivs ? 43 : 36 + sc.root) + 12 * kbOct, t).toUpperCase() + "."); };
    button(4, y + sy[1], 13, 13, "-", false, { tip: "The keys an octave down. Z does the same", click: () => oct(-1) });
    button(19, y + sy[1], 24, 13, NOTEN[low % 12] + (Math.floor(low / 12) - 1), false, { tip: "The lowest key: " + noteSaid(low, t) + ". - and + move the keys an octave, as Z and X do" });
    button(45, y + sy[1], 13, 13, "+", false, { tip: "The keys an octave up. X does the same", click: () => oct(1) });
  }
  button(4, y + sy[kit ? 1 : 2], 54, 13, "HOLD", hold, { tip: hold ? "Hold is on: a key pressed stays down until it is pressed again, so that a mouse can build a chord. Click: off, and every held key is let go" : "Hold: a key pressed stays down until it is pressed again, so that a mouse can build a chord",
    click: () => { ui.keyHold = !hold; if (hold) keysLet(); keep(); say(hold ? "HOLD OFF: THE HELD KEYS ARE LET GO." : "HOLD ON: A KEY PRESSED STAYS DOWN UNTIL IT IS PRESSED AGAIN."); } }, c);
  // a key: what a press does, and how it is drawn
  const press = (p) => ({
    start: () => {
      notePlayed(p);
      if (kit) { send("w_padsel", t, p - 36); if (chosen) stepKey(t, p, 100); }
      if (hold && !chosen && !tum) {
        if (keyHeld.has(p)) { keyHeld.delete(p); if (!kit) handUp(t, p); send("w_pad", t, p, 0); return 0; }
        keyHeld.set(p, t);
      }
      keyNow.add(p);
      if (!kit) handDown(t, p);
      if (tum) dropNote(t, p); else send("w_pad", t, p, 100);
      return 0;
    },
    drag: () => {},
    end: () => { if (!keyNow.delete(p) || keyHeld.has(p)) return; if (!kit) handUp(t, p); if (!tum) send("w_pad", t, p, 0); } });
  const words = (p) => {
    const pc = p % 12, dg = sc.ivs ? sc.ivs.indexOf((pc - sc.root + 12) % 12) : -1;
    return noteSaid(p, t) + (!sc.ivs || bkDoes(p, t) ? "" : dg === 0 ? ", the root of " + sc.name : dg > 0 ? ", the " + ORDW[dg] + " of " + sc.name : ", outside " + sc.name)
      + (chosen ? ". Press: it goes into " + lockWords().toLowerCase() + ", or comes out if it is lit" : tum ? ". Press: it drops into the polygon" : ". Press to play it" + (hold ? ". It stays down until it is pressed again" : ""));
  };
  const cell = (x, yy, w, h, p, black) => {
    if (p < 0 || p > 127 || x + w > W) return;
    const pc = p % 12, ins = !sc.ivs || (sc.mask >> pc & 1) > 0, root = sc.ivs ? pc === sc.root : false, st = nowSet.has(p) ? 2 : handSet.has(p) ? 1 : 0;
    const over = hit(x, yy, w, h, { tip: words(p), bendKey: true, ...press(p) });
    fillr(x, yy, w, h, st === 2 ? INK : st === 1 ? c : root ? GREY : ins && !(black && !sc.ivs) ? OFF : PANEL);
    if (over && !st) box(x, yy, w, h, INK);
    if (bkDoes(p, t)) { const nm = noteOf(p, t); if (tw(nm) <= w - 6) text(x + 4, yy + h - 10, nm, st ? PAPER : DIM); }      // (no key of a scale: its tip says it where it is too narrow: 762)
    else if (ins || st) text(x + (black ? 3 : 4), yy + h - 10, NOTEN[pc] + (root || (!sc.ivs && pc === 0) ? Math.floor(p / 12) - 1 : ""), st ? PAPER : root ? INK : DIM);
    if (root && !st) rect(x + 2, yy + 2, w - 4, 2, c);                // the root: marked in the track's colour
  };
  if (kit) {                                            // the sixteen pads of the bank shown, the first eight below
    const pw = Math.floor(wid / 8), ph = hgt >> 1;
    for (let i = 0; i < 16; i++) {
      const l = (rackBank | 0) * 16 + i, p = 36 + l, px = x0 + (i % 8) * pw, py = y + (1 - (i >> 3)) * ph, st = nowSet.has(p) ? 2 : handSet.has(p) ? 1 : 0, nm = padLabel(l);
      if (l >= NPAD) continue;
      const over = hit(px, py, pw - 2, ph - 2, { tip: "Pad " + (l + 1) + " " + nm + (chosen ? ". Press: it goes on " + lockWords().toLowerCase() + ", or comes off if it is there" : ". Press to play it and choose it"), ...press(p) });
      fillr(px, py, pw - 2, ph - 2, st === 2 ? INK : st === 1 ? c : i % 4 ? OFF : GREY);
      if (over && !st) box(px, py, pw - 2, ph - 2, INK);
      text(px + 4, py + 3, String(l + 1), st ? PAPER : DIM);
      text(px + 4, py + ph - 12, fitw(nm, pw - 9), st ? PAPER : INK);
    }
  } else if (li === 2) {                                // a piano: the naturals, and over them the five others
    const ww = 32, n = Math.floor(wid / ww), nat = [0, 2, 4, 5, 7, 9, 11], low = 36 + 12 * kbOct, bh = Math.round(hgt * 0.6);
    for (let k = 0; k < n; k++) cell(x0 + k * ww, y, ww - 2, hgt, low + 12 * Math.floor(k / 7) + nat[k % 7]);
    for (let k = 0; k < n - 1; k++) {
      const pc = nat[k % 7], bx = x0 + k * ww + ww - 10;
      if (pc === 4 || pc === 11) continue;
      rect(bx - 1, y, 20, bh + 1, PAPER);
      cell(bx, y, 18, bh, low + 12 * Math.floor(k / 7) + pc + 1, true);
    }
  } else {                                              // rows: every semitone a fourth apart, or only the scale's notes three of its steps apart
    const inkey = li === 0 && sc.ivs, cw = inkey ? scw : 30, n = Math.floor(wid / cw), low = (inkey ? 36 + sc.root : 43) + 12 * kbOct, m = inkey ? sc.ivs.length : 0, on = bd.strip ? 1 : 0;
    if (on) pbStrip(t, x0, y, cw - 2, hgt);            // PAD BEND: the left column is the strip, and the notes one to the right (797)
    for (let r = 0; r < 3; r++) for (let k = 0; k < n - on; k++) {
      const d = r * 3 + k;
      cell(x0 + (k + on) * cw, y + (2 - r) * rh, cw - 2, rh - 2, inkey ? low + 12 * Math.floor(d / m) + sc.ivs[d % m] : low + r * 5 + k);
    }
  }
}
function drawStatus() {
  rect(0, H - STAT, W, 1, LINE);
  const inside = (r) => mouse.x >= r.x && mouse.x < r.x + r.w && mouse.y >= r.y && mouse.y < r.y + r.h;
  const over = [...hits].reverse().find((r) => r.tip && inside(r)), topHit = [...hits].reverse().find((r) => (r.click || r.drag || r.dbl) && inside(r));
  // The footer says what was just done (a timed message: UNDO, CLIP DELETED) and nothing else; what the pointer is
  // over, and what a press or a carry in hand asks for, are the Info box's. A phone has no Info box: there the footer
  // still says it. The screen reader's line always gets the words, whichever of the two shows them.
  const prompt = edit && edit.save !== undefined ? "NAME YOUR " + edit.what + ". RETURN SAVES IT, ESCAPE DOES NOT." : edit ? "RENAMING TRACK " + (edit.t + 1) + ". RETURN KEEPS THE NAME, ESCAPE LEAVES IT AS IT WAS."
    : drag && carry && carry.pad != null ? "CARRYING PAD " + (carry.pad + 1) + " " + carry.label + ". LET GO ON ANOTHER PAD TO MOVE IT THERE; THE TWO CHANGE PLACES IF THAT ONE HOLDS A SOUND. HOLD ALT TO COPY IT."
    : drag && carry && carry.clip ? "CARRYING " + carry.label + " OF " + trackName(carry.clip.t) + ". LET GO ON ANOTHER SLOT TO MOVE IT THERE, REPLACING WHAT IS THERE; HOLD ALT TO COPY IT. ESCAPE LEAVES IT WHERE IT WAS."
    : drag && carry && carry.sound ? "CARRYING " + carry.label + ". LET GO ON AN AUDIO TRACK'S CLIP, OR IN MY SAMPLES IN THE BROWSER TO KEEP IT AS A FILE THERE."
    : drag && carry ? (carry.move != null ? "MOVING " + carry.label + ". LET GO WHERE IT SHOULD SIT IN THE CHAIN." : "CARRYING " + carry.label + ". LET GO OVER A TRACK" + (carry.kind === "effect" || carry.kind === "midi effect" ? ", OR IN THE CHAIN OF DEVICES." : carry.kind === "sample" ? ". ON AN AUDIO TRACK: ON AN EMPTY SLOT OR THE TIMELINE FOR A NEW CLIP, ON A CLIP TO CHANGE ITS SOUND." : ".")) : "";
  const flashing = now < flash.until, pointed = prompt || (over ? over.tip : "");
  status = flashing ? flash.text : PHONE || !infoOn() ? helpFlat(pointed) || "READY." : "";
  {                                                     // at the lower left: the Info box's switch
    const on = infoOn(), ov = !PHONE && hit(1, H - STAT + 1, 13, STAT - 2, { tip: on ? "Shut the Info box" : "Open the Info box: what the thing under the pointer is and does, in full", click: () => { ui.info = !on; keep(); } });
    if (!PHONE) { fillr(2, H - STAT + 2, 12, STAT - 3, on ? ACC.browser : ov ? GREY : OFF); text(5, H - 10, "?", on ? PAPER : INK); }
  }
  if (!PHONE) {                                         // beside it: the switch of the keyboard on the screen, a small keyboard
    const kon = !!ui.keys, kc = tcol(sel.t), kov = hit(15, H - STAT + 1, 18, STAT - 2, { tip: kon ? "Shut the keyboard on the screen" : "Open the keyboard on the screen, under the steps: the Move's pad layouts drawn as wide as the page, for a mouse or fingers in place of the computer's keys",
      click: () => { ui.keys = !kon; if (kon) keysLet(); keep(); say(kon ? "THE KEYBOARD IS SHUT." : "THE KEYBOARD IS OPEN, UNDER THE STEPS."); } });
    fillr(16, H - STAT + 2, 16, STAT - 3, kon ? kc : kov ? GREY : OFF);
    for (let i = 0; i < 4; i++) rect(18 + i * 3, H - STAT + 4, 2, 7, kon ? PAPER : INK);
  }
  text(PHONE ? 4 : 36, H - 10, fitw(status, W - (PHONE ? 8 : 40)));
  const heard = flashing ? flash.text : helpFlat(pointed) || "READY.";
  if (heard !== said) tellWords(heard);
  drawInfo(prompt || (over && !(drag && carry) ? over.tip : null), prompt ? "!" + prompt.slice(0, 24) : over ? over.x + "," + over.y + "," + over.w + "," + over.h : "");
  if (menu && infoOn()) drawMenu(true);                 // a list that reaches down over the Info box stays whole
  const cur = drag && drag.r.cursor ? drag.r.cursor : !drag && topHit && topHit.cursor ? topHit.cursor : "default";
  if (cv.style.cursor !== cur) cv.style.cursor = cur;
  if (carry && drag && drag.moved) {                    // a thing from the browser on its way to a track
    const overPad = carry.pad != null && padRects.some((q) => q.l !== carry.pad && mouse.x >= q.x && mouse.x < q.x + q.w && mouse.y >= q.y && mouse.y < q.y + q.h);
    const sd = carryBrowsed() ? dropStrip() : -1;     // (a return's or the master's column, or its lane shown: where browserDrop puts it, 322; only for what it takes, a thing from the browser: BETA-18-REVIEW-3 W3, 336)
    const along = carry.smove != null ? (showMaster && strip >= 0 ? strip : -1) : -2;     // a return's effect moved along its own lane: the lane's colour and no frame, as a track's device moved along the track's (BETA-18-REVIEW-4 Z4, 345)
    const t = carry.clip || sd >= 0 || along > -2 ? -1 : carry.pad != null ? (overPad ? sel.t : -1) : carry.move != null ? (insertAt() >= 0 ? sel.t : -1) : carry.mmove != null ? (mfxAt() >= 0 ? sel.t : -1) : dropTrack();     // (a MIDI effect moved along its lane: as a device moved, no frame: E, 351)
    const big = carryBrowsed() && inBig();               // (inside a large view: round the large view, in the lane owner's colour: X2, 351)
    if (big && (sd >= 0 || t >= 0)) box(TOPX, SY, W - TOPX, TABY - SY, sd >= 0 ? SCOL[sd] : tcol(t));
    else if (sd >= 0) { if (mouse.y < TABY) box(TOPX + (8 + sd) * CW, SY, CW - 1, TABY - SY, SCOL[sd]); else box(BWID, TABY, W - BWID, H - STAT - TABY, SCOL[sd]); }
    if (t >= 0 && !big && mouse.y < TABY && (carry.kind === "sample" || carry.sound) && tr(t).type === 3 && audioMark(t)) ;      // (a sound over an audio track: the slot, the item or the sixteenth it would land on, 565)
    else if (t >= 0 && !big && carry.move == null && carry.mmove == null && carry.pad == null) { if (mouse.y < TABY && arrange) box(TOPX, ARY[t], W - TOPX, arrRowH(t) - 1, tcol(t)); else if (mouse.y < TABY) box(TOPX + t * CW, SY, CW - 1, TABY - SY, tcol(t)); else box(BWID, TABY, W - BWID, H - STAT - TABY, tcol(t)); }
    const cc = carry.clip ? (carry.clip.t < 0 ? SCOL[-1 - carry.clip.t] : tcol(carry.clip.t)) : null;     // a clip carried: the slot under the pointer framed in its colour, and only that (369)
    if (cc) { const to = slotAt(); if (to && !(to.t === carry.clip.t && to.k === carry.clip.k)) box(TOPX + (to.t < 0 ? 7 - to.t : to.t) * CW + 1, rowY(to.k), CW - 3, ROW - 1, cc); }
    const tag = ((carry.pad != null || carry.clip) && cmdHeld && !carry.clip ? "+ LAYER " : (carry.pad != null || carry.clip) && altHeld ? "+ " : "") + carry.label;      // (a copy, while Alt is held; more layers for the pad under it, while Cmd or Ctrl is)
    rect(mouse.x + 8, mouse.y + 6, tw(tag) + 8, 11, cc || (sd >= 0 ? SCOL[sd] : along >= 0 ? SCOL[along] : t >= 0 ? tcol(t) : INK));
    text(mouse.x + 12, mouse.y + 8, tag, PAPER);
  }
}

