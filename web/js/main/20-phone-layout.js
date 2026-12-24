// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---------------------------------------------------------------- a phone held upright: what folds, the maps, the keys
// Every part of a phone's page has the same head, FHH dots high: an arrow and its name. A tap on it folds the part away or brings it back, and what is
// left takes the room. A folded part's head shows a little of what is in it. What is folded is kept with the page's layout (ui.fold)
const FHH = 17, MAPH = 30;
const folded = (k) => !!(ui.fold && ui.fold[k]);
function foldTurn(k, name) {
  const f = { ...(ui.fold || {}) }; f[k] = !f[k]; ui.fold = f; keep();
  say(name + (f[k] ? " FOLDED AWAY. TAP ITS NAME TO BRING IT BACK." : " IS OPEN."));
}
function foldArrow(x, y, open, c) { for (let i = 0; i < 4; i++) { if (open) rect(x + i, y + 1 + i, 7 - 2 * i, 1, c); else rect(x + 1 + i, y + i, 1, 7 - 2 * i, c); } }
function foldHead(y, k, name, wide) {                   // wide: how much of the head is the fold's own; the rest is for what the part has there
  const open = !folded(k), over = hit(0, y, open ? wide : W, FHH, { tip: name + ". Tap to " + (open ? "fold it away" : "bring it back"), click: () => foldTurn(k, name) });
  rect(0, y, W, FHH, PANEL); rect(0, y, W, 1, LINE);
  foldArrow(5, y + 6, open, over ? INK : DIM); text(16, y + 6, name, over ? INK : DIM);
}
// ---- CLIPS
function phoneClipsPage(y0, y1) {
  const bank = showMaster && strip >= 0, cOpen = !folded("clips"), mOpen = !folded("mix"), cw = Math.floor((W - 34) / 8);
  foldHead(y0, "clips", "CLIPS", 90);
  let y = y0 + FHH + 1;
  if (cOpen) {
    const room = (mOpen ? 8 * 20 : y1 - y - FHH - 3), most = Math.max(8, ...Array.from({ length: 8 }, (_, t) => 32 - Math.clz32(tr(t).used & 0xffff))), n = mOpen ? 8 : Math.min(16, Math.max(8, Math.min(most, Math.floor(room / 20)))), rh = Math.min(48, Math.floor(room / n));
    phoneGrid(y, cw, rh, n, bank);
    y += mOpen ? n * rh + 2 : room + 1;
  }
  foldHead(y, "mix", "MIXER", 90);
  if (!mOpen) for (let t = 0; t < 8 && !bank; t++) { const T = tr(t); rect(70 + t * 22, y + 7, 18, 4, WELL); rect(70 + t * 22, y + 7, Math.round(18 * T.level), 4, T.mute ? GREY : fade(tcol(t), 0.8)); }      // (folded: the eight levels, small)
  y += FHH + 3;
  if (mOpen) phoneMixer(y, y1, cw, bank);
}
function phoneGrid(y0, cw, rh, n, bank) {               // every track's clips, the scenes down the right
  const blink = Math.floor(now / 180) % 2, big = rh >= 30;
  for (let col = 0; col < 8; col++) {
    if (bank && col > 2) continue;
    const s = col, t = bank ? sxT(s) : col, T = tr(t), c = bank ? SCOL[s] : tcol(t), x = col * cw, choose = (k) => (bank ? selectStrip(s, k) : select(t, k)), chosen = (k) => (bank ? strip === s && sselOf(s) === k : sel.t === t && sel.c === k), nm = (k) => String((bank ? sclipName(s, k) : slotName(t, k)) || k + 1);
    for (let k = 0; k < n; k++) {
      const y = y0 + k * rh, used = T.used >> k & 1, on = T.clip === k, cue = T.queued === k, me = chosen(k), lit = on || (cue && blink);
      hit(x, y, cw, rh, { tip: (used ? clipName(t, k) + " of " + (bank ? SNAME[s].toLowerCase() : names[t] || "") : "Empty slot") + (me && used ? ", chosen. Tap again to " + (on ? "stop" : "play") + " it" : ". Tap to choose it"),
        click: () => { if (me && used) pressOf(t, k).click(); else choose(k); }, start: () => { if (me && used) pressOf(t, k).start(); }, end: () => { if (me && used) send("w_press", t, k, 1); }, menu: () => clipMenu(t, k) });
      fillr(x + 1, y + 1, cw - 2, rh - 2, used ? (lit ? c : fade(c, 0.68)) : OFF);
      if (on && used) box(x + 1, y + 1, cw - 2, rh - 2, INK);
      if (me) { box(x, y, cw, rh, INK); box(x + 1, y + 1, cw - 2, rh - 2, INK); }
      if (!used) continue;
      const word = nm(k), a = fitw(word, cw - 4), b = big ? fitw(word.slice(a.length).trim(), cw - 4) : "";      // (tall: a long name goes on under itself)
      ntext(x + 3, y + (b ? (rh >> 1) - 8 : (rh - 7) >> 1), a, PAPER, cw - 4); if (b) ntext(x + 3, y + (rh >> 1) + 2, b, PAPER, cw - 4);
    }
  }
  const x = 8 * cw + 1;
  for (let k = 0; k < n; k++) button(x, y0 + k * rh + 1, W - x - 1, rh - 2, (cc) => { const m = y0 + k * rh + ((rh - 5) >> 1); tri(x + 4, m, cc); ntext(x + 12, m - 1, String(snames[k] || k + 1).slice(0, 3), cc); }, false, { tip: "Launch scene " + (k + 1) + (snames[k] ? ", " + snames[k] : ""), click: () => send("w_scene", k), menu: () => sceneMenu(k) }, ACC.top);
}
function phoneMixer(my, y1, cw, bank) {
  const x = 8 * cw + 1, solo = !bank && y1 - my > 200, mh = y1 - my - (solo ? 38 : 20);
  if (mh < 30) return;
  for (let col = 0; col < 8; col++) {
    if (bank) { if (col < 3) phoneStripCol(col, col * cw, cw, 0, 0, my, mh, y1, 0, true); continue; }
    const t = col, T = tr(t), c = tcol(t), x = t * cw;
    meter(x + 2, my, 7, mh, T.meter * 1.4, unheard(t));
    const over = hit(x + 10, my, cw - 11, mh, { tip: "Level of " + (names[t] || "") + " " + Math.round(T.level * 100) + ". Drag up or down", start: () => T.level, drag: (d, v0) => send("w_set", t, 3, 0, Math.max(0, Math.min(1, v0 - d.dy / (mh - 5)))) });
    rect(x + 9 + ((cw - 11) >> 1), my, 3, mh, WELL);
    fillr(x + 11, my + mh - 5 - Math.round(T.level * (mh - 5)), cw - 13, 5, over ? c : INK);
    if (solo) button(x + 1, y1 - 35, cw - 2, 16, "S", !!T.solo, { tip: (names[t] || "") + (T.solo ? " is soloed. Tap to let the others back in" : ". Tap to hear it alone"), click: () => send("w_solo", t, T.solo ? 0 : 1) }, c);
    button(x + 1, y1 - 17, cw - 2, 15, String(t + 1), !T.mute, { tip: (names[t] || "") + (T.mute ? " is muted. Tap to unmute" : " is on. Tap to mute"), click: () => send("w_mute", t, T.mute ? 0 : 1) }, c);
  }
  meter(x + 2, my, 7, mh, S.state[5] * 1.4);
  const ov = hit(x + 10, my, W - x - 11, mh, { tip: "Volume " + Math.round(S.state[7] * 100) + ". Drag up or down", start: () => S.state[7], drag: (d, v0) => send("w_master", Math.max(0, Math.min(1, v0 - d.dy / (mh - 5)))) });
  rect(x + 9 + ((W - x - 11) >> 1), my, 3, mh, WELL);
  fillr(x + 11, my + mh - 5 - Math.round(S.state[7] * (mh - 5)), W - x - 13, 5, ov ? ACC.top : INK);
  button(x, y1 - 17, W - x - 1, 15, (cc) => rect(x + ((W - x - 6) >> 1), y1 - 12, 5, 5, cc), false, { tip: "Stop every clip", click: () => send("w_stopall") });
}
// ---- ARRANGE: the tools in a row of their own, the whole song as a map, the tracks' heads narrow (or whole, by the arrow over them), and the chosen track's buttons
// in one strip over the pages' tabs
const TLSLIM = 42;
function arrSlim() { return PHONE && !ui.phHeads; }
function phoneArrTools(y) {
  const s = S.state, la = s[10], ln = s[11], h = 16, writing = arrWriting(), n = onSession(), tall = rowsTall(), gi = gridI(), zi = zoomI(), gw = W - TLW;
  button(1, y, 40, h, "LOOP", ln > 0, { tip: "The loop is " + (ln ? "on" : "off") + ". Tap to turn it " + (ln ? "off" : "on"), click: () => { if (!writing) loopTurn(la, ln); } }, HEADC);
  button(43, y, 23, h, (cc) => backSign(51, y + 5, cc), n > 0, { tip: n ? n + " tracks play their session. Tap: every track plays the arrangement again" : "Every track plays the arrangement", click: () => { if (!onSession()) return; send("w_arrback"); say("EVERY TRACK PLAYS THE ARRANGEMENT AGAIN."); } }, HEADC);
  button(68, y, 23, h, (cc) => rowsSign(76, y + 5, cc, !tall), tall, { tip: tall ? "Every track is tall. Tap: all of them small again" : "Make every track tall enough to show its notes or its sound", click: rowsAll });
  button(93, y, 46, h, "SELECT", selMode, { tip: "Select: " + (selMode ? "on. A drag draws a box and the clips it covers are chosen" : "off. Tap, and a drag draws a box to choose clips"), click: () => { selectTurn(); say(selMode ? "SELECT IS ON: DRAW A BOX OVER CLIPS, THEN DRAG ONE OF THEM." : "SELECT IS OFF: A DRAG LAYS A CLIP DOWN."); } });
  const go = hit(141, y, 64, h, { tip: "Grid: " + AGRIDW[gi].toLowerCase() + ". Tap to choose", click: () => openMenu(120, y + h, "GRID", AGRIDW.map((w, i) => ({ label: w, on: i === gi, pick: () => { send("w_arrgrid", i, -1); say("THE TIMELINE'S GRID: " + w + "."); } }))) });
  fillr(141, y, 64, h, OFF); if (go) box(141, y, 64, h, INK); text(146, y + 5, "GRID", DIM); text(173, y + 5, fitw(AGRIDW[gi], 31), INK);
  const zFar = arrZMin(), zOut = [...AZOOM].reverse().find((z) => z < BWD) || Math.min(BWD, zFar), zIn = AZOOM.find((z) => z > BWD) || arrZMax();
  const zoom = (z) => { if (z === BWD) return; arrZoomAt(z, (arrX + gw / 2) / BWD, gw / 2); keep(); if (arrZStep() !== zi) send("w_arrgrid", -1, arrZStep()); arrZSaid(); };
  button(207, y, 25, h, "-", false, { tip: "Zoom out. Or pinch two fingers", click: () => zoom(zOut) });
  button(234, y, 25, h, "+", false, { tip: "Zoom in. Or spread two fingers", click: () => zoom(zIn) });
}
function phoneSongMap(y, h) {                           // the whole song, small: each track's clips a line of its colour, a frame round what is shown below. A drag moves the frame
  const items = arrParse(), gw = W - TLW, pw = BWD / 16, end = Math.max(16, arrSong * 16, (arrX + gw) / pw), k = (W - 2) / end, X = (p) => 1 + Math.round(p * k), fx = X(arrX / pw), fw = Math.max(9, Math.round(gw / pw * k)), rh = Math.floor((h - 2) / 8);
  rect(0, y, W, h, WELL);
  for (let t = 0; t < 8; t++) for (const it of items[t]) { const x = X(it.at), w = Math.max(1, X(it.at + it.len) - x - (it.len * k > 3 ? 1 : 0)); rect(x, y + 1 + t * rh, w, Math.max(1, rh - (rh > 2 ? 1 : 0)), rowCol(t)); }
  g.globalAlpha = 0.55; rect(0, y, fx, h, PAPER); rect(fx + fw, y, W - fx - fw, h, PAPER); g.globalAlpha = 1;
  const over = hit(0, y - 1, W, h + 2, { tip: "The whole song. Drag the frame to move along it, or tap a place to go there", start: (p) => (p.x < fx || p.x > fx + fw ? arrAlong(((p.x - fw / 2) / k) * pw) : arrX), drag: (d, v0) => { arrAlong(v0 + d.dx / k * pw); } });
  box(fx, y, fw, h, over ? INK : DIM); box(fx + 1, y + 1, fw - 2, h - 2, over ? INK : DIM);
  rect(X((S.state[9] + S.state[12]) * 16), y, 1, h, HEADC);
}
function phoneArrStrip(y, h) {                          // the chosen row's buttons, large enough for a thumb
  const isS = showMaster && strip >= 0, t = isS ? 8 + strip : sel.t, T = isS ? null : tr(t), st = isS ? stripSt(strip) : null, c = rowCol(t), name = rowName(t), bc = brush(t), isNew = newPicked(t), shown = arrLanes(t).length > 0, pts = aPoints(t), used3 = isS ? st.used : T.used;
  rect(0, y, W, h, PANEL); rect(0, y, W, 1, LINE);
  fillr(3, y + 4, 13, h - 7, c); text(7, y + ((h - 6) >> 1), isS ? "AB*"[strip] : t + 1, PAPER);
  hit(0, y, 76, h, { tip: name + ", chosen. Hold for its list", click: () => {}, dbl: () => { if (!isS) rename(t, 0, y); }, menu: () => trackMenu(isS ? sxT(strip) : t) });
  ntext(20, y + ((h - 6) >> 1), name, INK, 54);
  const by = y + 3, bh = h - 5, b = (x, w, label, on, o, cc = c) => button(x, by, w, bh, label, on, o, cc);
  b(78, 36, isNew ? "NEW" : bc < 16 ? "C" + (bc + 1) : (cc) => icon(92, by + ((bh - 7) >> 1), "audio", cc), false, { tip: name + " lays down " + (isNew ? "a new empty clip" : bc < 16 ? "clip " + (bc + 1) : rowClip(t, bc)) + " when you drag along its row. Tap to choose another",
    click: () => openMenu(78, y - 60, "LAY DOWN", layDownRows(t).concat(Array.from({ length: ROWS }, (_, k) => ({ label: "CLIP " + (k + 1) + (used3 >> k & 1 ? "" : "  EMPTY"), on: k === bc && !isNew, pick: () => { newPick(t, false); if (!isS && T.type === 3 && clipOf(model, t, k).au) auUsed(t, k); else { proj.arrClip[t] = k; delete proj.auLast[t]; } } })))) });
  if (!isS || strip < 2) b(116, 28, "M", isS ? st.mute : !!T.mute, { tip: name + ((isS ? st.mute : T.mute) ? " is muted. Tap to unmute" : ". Tap to mute"), click: () => (isS ? send("w_stripfx", strip, 4, 0, st.mute ? 0 : 1) : send("w_mute", t, T.mute ? 0 : 1)) });
  if (!isS) {
    b(146, 28, "S", !!T.solo, { tip: name + (T.solo ? " is soloed. Tap to let the others back in" : ". Tap to hear it alone"), click: () => send("w_solo", t, T.solo ? 0 : 1) });
    b(176, 28, (cc) => { const m = by + (bh >> 1); rect(188, m - 2, 3, 5, cc); rect(187, m - 1, 5, 3, cc); }, isArmed(t), { tip: armTip(t, name), click: () => armAsWell(t) }, (S.state[8] & 2) > 0 ? REC : c);
  }
  b(206, 53, (cc) => { laneSign(210, by + ((bh - 7) >> 1), cc, shown); text(221, by + ((bh - 7) >> 1), "LANES", cc); }, pts > 0, { tip: (shown ? name + "'s lanes show" : name + "'s lanes are folded away") + ". Tap to " + (shown ? "fold them away: they still play" : "show them") + ". Hold: which lanes show",
    click: () => { send("w_arrview", t, 0, shown ? 1 : 0); say(name.toUpperCase() + (shown ? "'S LANES ARE FOLDED AWAY. THEY STILL PLAY." : "'S LANES ARE SHOWN.")); }, menu: () => arrLanesList(t, 130, y - 70) });
}
function arrSlimHead(t, y, AR, o) {                     // one row's head, narrow: its number, four letters of its name, and what is worth knowing at a glance
  const isS = t >= 8, sx3 = t - 8, T = isS ? null : tr(t), st = isS ? stripSt(sx3) : null, c = rowCol(t), me = isS ? showMaster && strip === sx3 : t === sel.t && !showMaster, name = isS ? ["A", "B", "MASTER"][sx3] : rowName(t), mute = isS ? sx3 < 2 && st.mute : T.mute, ty = Math.min((AR - 8) >> 1, 12);
  hit(0, y, TLW - 1, AR, { tip: (isS ? SNAME[sx3] : "Track " + (t + 1)) + " " + rowName(t) + (mute ? ", muted" : "") + ". Its buttons are in the strip below. Hold for its list. Drag up or down for its height", ...o,
    click: () => { itemLet(); if (isS) selectStrip(sx3); else select(t, t === sel.t ? sel.c : Math.max(0, Math.min(15, brush(t)))); }, menu: () => trackMenu(isS ? sxT(sx3) : t) });      // hidden-track: meant (the row's own track is chosen, on the clip it had, as the desk's head does)
  if (me) rect(0, y, TLW - 1, AR - 1, c);
  if (!isS) { if (mute) box(2, y + ty - 1, 11, 9, me ? PAPER : c); else rect(2, y + ty - 1, 11, 9, me ? PAPER : c); text(5, y + ty, t + 1, mute ? (me ? PAPER : c) : me ? c : PAPER); }
  ntext(isS ? 3 : 15, y + ty, name, !follows(t) || mute ? (me ? PAPER : DIM) : me ? PAPER : isS ? c : INK, TLW - (isS ? 5 : 17));
  if (!isS && T.solo) { rect(TLW - 7, y + 2, 4, 4, me ? PAPER : HEADC); }
  if (AR >= 30) { const gc = me ? PAPER : GREY; rect(14, y + AR - 6, 14, 1, gc); rect(14, y + AR - 4, 14, 1, gc); }
}
// ---- SOUND: the map of the track's devices. Each is the device's own picture made small: of each patch of its dots the one colour that stands out most. A device
// is looked at as it is drawn; the ones out of sight are drawn once, a screen at a time, when the chain changes
const mapV = document.createElement("canvas"), mapVg = mapV.getContext("2d", { willReadFrequently: true }), mapPics = new Map();
let mapSig = "", mapWant = 0, mapAt = 0, mapFx = 6, mapHeld = false;
const mapFy = 6, mapLum = (r, gg, b) => r * 0.3 + gg * 0.59 + b * 0.11;
function mapName(q, i) { return sel.t + ":" + (showMaster ? strip : -1) + ":" + q.kind + ":" + q.slot + ":" + q.w + ":" + i; }
function mapGrab() {                                    // what is in sight of the rack just drawn goes into the devices' small pictures
  const y = BARY + 3, h = Math.min(DEVH, STRIPY - BARY - 6); if (h < DEVH) return;
  if (mapV.width !== W || mapV.height !== h) { mapV.width = W; mapV.height = h; mapVg.imageSmoothingEnabled = false; }
  mapVg.drawImage(cv, 0, y * SS, W * SS, h * SS, 0, 0, W, h);
  const px = mapVg.getImageData(0, 0, W, h).data;
  devRects.forEach((q, i) => {
    if (q.y !== y) return;
    const cols = Math.max(2, Math.round(q.w / mapFx)), rows = Math.floor(h / mapFy), key = mapName(q, i);
    let m = mapPics.get(key);
    if (!m || m.cols !== cols) { const c = document.createElement("canvas"); c.width = cols; c.height = rows; m = { cols, rows, c, g: c.getContext("2d"), seen: 0 }; m.im = m.g.createImageData(cols, rows); mapPics.set(key, m); }
    const d = m.im.data, fx = q.w / cols, x0 = q.x - OX;
    for (let j = 0; j < cols; j++) {
      const a = Math.round(x0 + j * fx), b = Math.round(x0 + (j + 1) * fx); if (a < 0 || b > W) continue;
      m.seen |= 1;
      for (let r = 0; r < rows; r++) {
        const n = new Map(); let lit = 0, all = 0;
        for (let yy = r * mapFy; yy < (r + 1) * mapFy; yy++) for (let xx = a; xx < b; xx++) { const o = (yy * W + xx) * 4, v = px[o] << 16 | px[o + 1] << 8 | px[o + 2]; all++; if (mapLum(px[o], px[o + 1], px[o + 2]) > 56) lit++; n.set(v, (n.get(v) || 0) + 1); }
        let best = 0x1a1e2a, most = -1;
        const want = lit > all * 0.12;
        for (const [v, k] of n) { const R = v >> 16, G = v >> 8 & 255, B = v & 255, l = mapLum(R, G, B); if (want !== l > 56) continue; const s = k * (want ? 1 + (Math.max(R, G, B) - Math.min(R, G, B)) / 64 : 1); if (s > most) { most = s; best = v; } }
        const o = (r * cols + j) * 4; d[o] = best >> 16; d[o + 1] = best >> 8 & 255; d[o + 2] = best & 255; d[o + 3] = 255;
      }
    }
    m.g.putImageData(m.im, 0, 0);
  });
}
function phoneDevices(y) {                              // the map, then the devices. Returns nothing: where they stand is BARY and STRIPY, set before
  const open = !folded("dev");
  if (open) {
    if (mapWant === 1 && barW > 0) {                    // the devices out of sight, looked at once: drawn over by the true picture in this same frame
      mapWant = 0; mapPics.clear(); const x = scrollX, hs = hits, gr = grips, fs = fxSeenAs([]); mapFx = Math.max(3, barW / (W - 22));
      for (let at = 0; at < barW; at += W - 12) { rackTo(at); hitsAs([], []); drawBar(); mapGrab(); if (at + W >= barW) break; }
      rackTo(x); hitsAs(hs, gr); fxSeenAs(fs);
    }
    drawBar();
    const nowSig = sel.t + ":" + (showMaster ? strip : -1) + ":" + devRects.map((q) => q.kind + q.slot + "," + q.w).join(";");
    if (nowSig !== mapSig) { mapSig = nowSig; mapWant = 2; }
    else if (mapWant === 2) mapWant = 1;
    else if (now - mapAt > 220 && !mapWant) { mapAt = now; mapGrab(); }
  }
  // the map
  rect(0, y, W, MAPH, PANEL); rect(0, y, W, 1, LINE);
  const fo = hit(0, y, 20, MAPH, { tip: "The devices. Tap the arrow to " + (open ? "fold them away" : "bring them back"), click: () => foldTurn("dev", "THE DEVICES") });
  foldArrow(6, y + 12, open, fo ? INK : DIM);
  const mx = 20, mw = W - mx - 2, k = barW > 0 ? mw / barW : 1, my = y + 2, mh = MAPH - 4;
  rect(mx, my, mw, mh, WELL);
  devRects.forEach((q, i) => {
    const m = mapPics.get(mapName(q, i)), x = mx + Math.round((q.x - OX + (open ? scrollX : mapHad)) * k), w = Math.max(2, Math.round(q.w * k)), empty = q.kind === "madd" || q.kind === "add";
    if (empty) { const c = q.kind === "madd" ? MIDIC : GREY; for (let i2 = 0; i2 < mh; i2 += 3) { rect(x, my + i2, 1, 1, c); rect(x + w - 1, my + i2, 1, 1, c); } text(x + ((w - 5) >> 1), my + 9, "+", c); return; }
    if (m) g.drawImage(m.c, 0, 0, m.cols, m.rows, x, my, w, mh); else rect(x, my, w, mh, OFF);
  });
  if (open) mapHad = scrollX;
  const max = Math.max(0, barW - W), fx = mx + Math.round((open ? scrollX : mapHad) * k), fw = Math.min(mw, Math.max(12, Math.round(W * k)));
  if (open && max > 0) { g.globalAlpha = 0.5; rect(mx, my, fx - mx, mh, PAPER); rect(fx + fw, my, mx + mw - fx - fw, mh, PAPER); g.globalAlpha = 1; }
  const over = hit(mx, y, mw + 2, MAPH, { tip: "The track's devices, small. Drag the frame along them, or tap one to go to it",
    start: (p) => { const at = p.x, inside = at >= fx && at <= fx + fw; if (!open) return -1; if (!inside) rackTo(Math.max(0, Math.min(max, (at - fw / 2 - mx) / k))); return scrollX; },
    drag: (d, v0) => { if (v0 >= 0) rackTo(Math.max(0, Math.min(max, v0 + d.dx / k))); },
    click: (p) => { const at = (p.x - mx) / k, q = devRects.find((r) => { const a = r.x - OX + (open ? mapGone : mapHad); return at >= a && at <= a + r.w + 4; }); if (!open) foldTurn("dev", "THE DEVICES"); if (q) rackTo(Math.max(0, Math.min(max, q.x - OX + (open ? mapGone : mapHad) - 4))); } });
  mapGone = open ? scrollX : mapHad;
  if (open && max > 0) { box(fx, y + 1, fw, MAPH - 2, over ? INK : DIM); box(fx + 1, y + 2, fw - 2, MAPH - 4, over ? INK : DIM); }
}
let mapHad = 0, mapGone = 0;                            // where the rack was drawn from when it was last seen, and in the frame before
// ---- the steps: sixteen in two rows, thirty-two in four where there is room for them
function phoneStepsPage(y, room) {
  const isx = showMaster && strip >= 0, T = tr(isx ? sxT(strip) : sel.t), c = isx ? SCOL[strip] : tcol(sel.t), len = isx ? seqG().len : S.steps[0] | S.steps[1] << 8, isKit = !isx && T.type === 2, row = Math.max(0, Math.min(NPAD - 1, lastPitch - 36));
  foldHead(y, "steps", "STEPS", 66);
  if (folded("steps")) { for (let s = 0; s < 16; s++) { const on = s < len && (isKit ? padAt16(row, s) : (isx ? sxView(strip) : S).steps[4 + s * 4]); rect(70 + s * 11 + (s >> 2) * 2, y + 6, 8, 5, s >= len ? WELL : on ? c : s % 4 ? OFF : GREY); } return; }
  const pages = isx ? 1 : Math.max(1, Math.ceil(len / 16)), rows4 = room >= 120 && pages > 1, sz = Math.max(18, Math.min(40, Math.floor(room / (rows4 ? 4 : 2)) - 2));
  if (pages > 1) {                                      // a clip of more than a bar: which bar, and a step back and on
    const go = (d) => { const pg = Math.max(0, Math.min(pages - 1, stepPg + d)); pageTo(pg); say("BAR " + (pg + 1) + " OF " + pages + "."); };
    button(188, y + 2, 20, 13, (cc) => { for (let i = 0; i < 4; i++) rect(196 + i, y + 8 - i, 1, 1 + 2 * i, cc); }, false, { tip: "The bar before", click: () => go(-1) });
    { const w = stepPg + 1 + "/" + pages; text(224 - (tw(w) >> 1), y + 6, w, INK); }
    button(238, y + 2, 20, 13, (cc) => { for (let i = 0; i < 4; i++) rect(246 + i, y + 5 + i, 1, 7 - 2 * i, cc); }, false, { tip: "The next bar", click: () => go(1) });
  }
  ntext(70, y + 6, isKit ? padLabel(row) : String((isx ? sclipName(strip, sselOf(strip)) : slotName(sel.t, sel.c)) || "CLIP " + (sel.c + 1)), DIM, pages > 1 ? 112 : 180);
  phoneSteps(y + FHH + 2, sz, rows4 ? 32 : 16);
}
// ---- the keys: ISO or PIANO, IN KEY or CHROMATIC. Four layouts; three of them are the track's own pad layout, the one the Move's pads have, so the two agree.
// The fourth, the piano's keys with only the scale's notes, is the page's (ui.phKey)
const PKIN = "IN KEY", PKALL = "CHROM";
function phoneKeyLay(t) {
  const lay = ((model && model.tracks[t] && model.tracks[t].layout) | 0), piano = lay >= 2, scale = trackScale(t).ivs;
  return { piano, key: !!scale && (piano ? !!ui.phKey : lay === 0), can: !!scale };
}
function phoneKeyLaySet(t, piano, key) {
  ui.phKey = piano && key; keep();
  send("w_set", t, 0, 0, piano ? 2 : key ? 0 : 1);
  say((piano ? "A PIANO" : "ISOMORPHIC") + (key ? ", ONLY THE NOTES OF " + trackScale(t).name : ", EVERY NOTE") + ".");
}
const pads2 = (x, y, w, a, b, isB, pickA, pickB, tips, c) => {      // a pick-one of two: one bar, round only at its outer ends
  const hw = w >> 1;
  fillr(x, y, w, 13, OFF);
  [[x, a, !isB, pickA, tips[0]], [x + hw, b, isB, pickB, tips[1]]].forEach(([bx, l, on, f, tip], i) => { const o = hit(bx, y - 2, hw, 17, { tip, click: f }); if (on) { fillr(bx, y, hw, 13, c); rect(i ? bx : bx + hw - 1, y, 1, 13, c); } if (o) box(bx, y, hw, 13, INK); text(bx + ((hw - tw(l)) >> 1), y + 3, l, on ? PAPER : c); });
};
function phoneKeysPage(y, y1) {
  const t = sel.t, T = tr(t), c = tcol(t), kit = T.type === 2, open = !folded("keys"), name = kit || isRadio(t) ? "PADS" : "KEYS";
  foldHead(y, "keys", name, 48);
  if (T.type === 3 || T.type === 4) { text(60, y + 6, T.type === 3 ? "AN AUDIO TRACK HAS NO KEYS" : "NO INSTRUMENT YET", DIM); return; }
  if (isRadio(t)) { if (open) radioPads(0, y + FHH + 2, W, Math.min(4 * 44, y1 - y - FHH - 2)); else text(60, y + 6, "TUNE IN, BEAT, BITS, KEPT", DIM); return; }      // (a radio's keys play no notes: its four rows are here instead, 808)
  const L = phoneKeyLay(t), sc = trackScale(t);
  if (!open) { text(60, y + 6, kit ? "FOR " + (names[t] || "") : (L.piano ? "PIANO" : "ISO") + ", " + (L.key ? sc.name : "EVERY NOTE"), GREY === DIM ? INK : DIM); return; }
  const top = y + FHH + 2; let h = y1 - top;
  if (kit) {
    if (h < 8 * 34) pads2(56, y + 2, 92, "1-16", "17-32", curPad() >= 16, () => send("w_padsel", t, curPad() & 15), () => send("w_padsel", t, (curPad() & 15) + 16), ["The kit's first sixteen pads", "The kit's second sixteen pads"], c);
    if (h >= 40) phoneKitPads(top, h, t, c);
    return;
  }
  pads2(48, y + 2, 72, "ISO", "PIANO", L.piano, () => phoneKeyLaySet(t, false, L.key), () => phoneKeyLaySet(t, true, L.key), ["Isomorphic: the same shape is the same chord anywhere", "A piano's keys"], c);
  pads2(123, y + 2, 86, PKIN, PKALL, !L.key, () => (L.can ? phoneKeyLaySet(t, L.piano, true) : say("THIS TRACK FOLLOWS NO SCALE: EVERY NOTE IS SHOWN.")), () => phoneKeyLaySet(t, L.piano, false), ["Only the notes of " + (sc.name || "the scale") + ": no wrong note to hit", "Chromatic: every note, the scale's lighter"], c);
  const oct = (d) => { octBy(d); say("THE KEYS MOVED AN OCTAVE " + (d < 0 ? "DOWN." : "UP.")); };
  button(212, y + 2, 22, 13, "-", false, { tip: "The keys an octave down", click: () => oct(-1) }); button(236, y + 2, 22, 13, "+", false, { tip: "The keys an octave up", click: () => oct(1) });
  const bendH = phoneBend(top, h, L.piano), y2 = top + bendH; h -= bendH;      // PAD BEND and BEND RANGE, over the keys where there is room (797)
  if (h < 26) return;
  const now2 = new Set([...keyFinger.values()].map((q) => q.p)); { const hd = hands.get(t); if (hd) for (const p of hd.down) now2.add(p); }
  { const play = T.clip === sel.c && S.state[0] > 0 ? T.step : -1; if (play >= 0) for (const n of clipOf(model, t, sel.c).notes) if (n[0] <= play && play < n[0] + Math.max(1, Math.ceil(n[4] / 24))) now2.add(n[2]); }
  const cell = (x, yy, w, hh, p, black) => {
    if (p < 0 || p > 127) return;
    const pc = p % 12, ins = !sc.ivs || (sc.mask >> pc & 1) > 0, root = sc.ivs ? pc === sc.root : pc === 0, on = now2.has(p), flat = L.piano && !L.key;
    hit(x, yy, w, hh, { tip: noteName(p) + (sc.ivs ? (root ? ", the root of " : ins ? ", in " : ", outside ") + sc.name : "") + ". Press to play it, slide to the next", key: p, bendKey: true, start: () => { keyDown(t, p); return 0; }, drag: () => {}, end: () => keyUp(t, p) });
    if (black) rect(x - 1, yy, w + 2, hh + 1, PAPER);
    fillr(x, yy, w, hh, on ? INK : flat ? (black ? PANEL : ins ? OFF : fade(OFF, 0.6)) : root ? GREY : ins ? OFF : PANEL);
    if (root && !on) rect(x + 2, yy + (black ? 2 : hh - 4), w - 4, 2, c); else if (black && ins && !on) rect(x + 4, yy + hh - 5, w - 8, 2, GREY);
    if (!black && (ins || on)) text(x + 4, yy + hh - 14, NOTEN[pc] + (root ? Math.floor(p / 12) - 1 : ""), on ? PAPER : root ? INK : DIM);
  };
  const m = sc.ivs ? sc.ivs.length : 12;
  if (!L.piano) {                                       // rows of eight: a row three of the scale's steps above the one below, or a fourth
    const n = Math.max(2, Math.min(6, Math.floor(h / 36))), ch = Math.min(56, Math.floor(h / n)), cw = W / 8, base = (n > 3 ? 36 : 48) + 12 * kbOct + (L.key ? sc.root : 0);
    const on = pbOf(t).strip ? 1 : 0; if (on) pbStrip(t, 1, y1 - n * ch, Math.round(cw) - 2, n * ch - 2);      // PAD BEND: the left column is the strip, the notes one to the right (797)
    for (let r = 0; r < n; r++) for (let k = on; k < 8; k++) { const d = r * 3 + k - on, x = Math.round(k * cw); cell(x + 1, y1 - (r + 1) * ch, Math.round((k + 1) * cw) - x - 2, ch - 2, L.key ? base + 12 * Math.floor(d / m) + sc.ivs[d % m] : base + r * 5 + k - on); }
    return;
  }
  // a piano: one octave a row, the higher above, as many rows as stay tall enough to play
  const n = Math.max(1, Math.min(3, Math.floor(h / 52))), ch = Math.min(118, Math.floor(h / n)), base = (n > 2 ? 36 : 48) + 12 * kbOct;
  for (let r = 0; r < n; r++) {
    const yy = y1 - (r + 1) * ch, hh = ch - 3;
    if (L.key) { const nk = m + 1, cw = W / nk; for (let k = 0; k < nk; k++) { const x = Math.round(k * cw); cell(x + 1, yy, Math.round((k + 1) * cw) - x - 2, hh, base + sc.root + 12 * (r + Math.floor(k / m)) + sc.ivs[k % m]); } continue; }
    const nat = [0, 2, 4, 5, 7, 9, 11, 12], cw = W / 8, bh = Math.round(hh * 0.58);
    nat.forEach((v, k) => { const x = Math.round(k * cw); cell(x + 1, yy, Math.round((k + 1) * cw) - x - 2, hh, base + 12 * r + v); });
    [1, 3, 6, 8, 10].forEach((v) => { const k = nat.filter((q) => q < v).length; cell(Math.round(k * cw) - 11, yy, 22, bh, base + 12 * r + v, true); });
  }
}
function phoneKitPads(y, h, t, c) {
  const all = h >= 8 * 34, rows = all ? 8 : 4, cw = W / 4, ch = Math.min(60, Math.floor(h / rows)), y0 = y + h - rows * ch;      // (room enough: all thirty-two at once)
  for (let i = 0; i < rows * 4; i++) {
    const p = 36 + (all ? 0 : curPad() & 16) + i, k = i % 4, x = Math.round(k * cw), w = Math.round((k + 1) * cw) - x - 2, yy = y0 + (rows - 1 - (i >> 2)) * ch, down = [...keyFinger.values()].some((q) => q.p === p) || (lastPitch === p && now - trig < 120), nm = padLabel(p - 36);
    hit(x, yy, w + 2, ch, { tip: nm + ". Press to play it", key: p, start: () => { keyDown(t, p); return 0; }, drag: () => {}, end: () => keyUp(t, p) });
    fillr(x + 1, yy, w, ch - 2, down ? c : lastPitch === p ? fade(c, 0.45) : OFF);
    if (lastPitch === p) box(x + 1, yy, w, ch - 2, c);
    text(x + 5, yy + 4, p - 35, down ? PAPER : DIM); text(x + 5, yy + ch - 13, fitw(nm, w - 6), down ? PAPER : INK);
  }
}
// ---- fingers on keys: each is a press of its own, as many as are put down, and one drawn along plays each key it comes to
const keyFinger = new Map();                            // pointer id -> the key it holds { t, p }
function keyDown(t, p) {
  notePlayed(p);
  if (tr(t).type === 2) send("w_padsel", t, p - 36); else handDown(t, p);
  if (S.seq[t] === 2) dropNote(t, p); else send("w_pad", t, p, 100);
}
function keyUp(t, p) { if ([...keyFinger.values()].some((q) => q.t === t && q.p === p)) return; if (tr(t).type !== 2) handUp(t, p); if (S.seq[t] !== 2) send("w_pad", t, p, 0); }      // (two fingers on one note: it sounds until the last is lifted)
const keyUnder = (e) => { const p = at(e), q = under(p, () => true); return q && (q.key !== undefined || q.bendStrip) ? q : null; };
let keyBend = null;                                    // the finger on the bend strip beside them: { id, y, h }
function keyTouchDown(e) {
  if (!PHONE || menu || !S || view !== "main") return false;
  const q = keyUnder(e); if (!q || (fingers.size && !keyFinger.size && !keyBend)) return false;
  try { cv.setPointerCapture(e.pointerId); } catch {}
  if (q.bendStrip) { if (!keyBend && pb.by === null) { keyBend = { id: e.pointerId, y: at(e).y, h: q.h }; pbDown(e.pointerId, sel.t); } return true; }
  keyFinger.set(e.pointerId, { t: sel.t, p: q.key }); keyDown(sel.t, q.key);
  return true;
}
function keyTouchMove(e) {
  if (keyBend && keyBend.id === e.pointerId) { pbTo(e.pointerId, at(e).y - keyBend.y, keyBend.h); return true; }
  const had = keyFinger.get(e.pointerId); if (!had) return false;
  const q = keyUnder(e); if (!q || q.bendStrip || q.key === had.p || tr(had.t).type === 2) return true;      // (a kit's pads: no sliding from one to the next)
  keyFinger.set(e.pointerId, { t: had.t, p: q.key }); keyUp(had.t, had.p); keyDown(had.t, q.key);
  return true;
}
function keyTouchUp(e) {
  if (keyBend && keyBend.id === e.pointerId) { keyBend = null; pbUp(e.pointerId); return true; }
  const had = keyFinger.get(e.pointerId); if (!had) return false; keyFinger.delete(e.pointerId); keyUp(had.t, had.p); return true;
}
addEventListener("blur", () => { keyBend = null; for (const [id, q] of [...keyFinger]) { keyFinger.delete(id); keyUp(q.t, q.p); } });      // (the page left with a finger down: no note is left sounding)
