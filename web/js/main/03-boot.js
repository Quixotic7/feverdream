// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let view = "boot", ac = null, node = null, starting = false, failed = "";
let S = null, names = [];
let FUNCS = [], CONDS = [];
let epochSeen = null;      // the project's epoch last seen on a snapshot (docs/REFACTOR-SPEC.md, phase 1)
let link = "";      // the link to the engine: "up" or "lost"
let model = null;      // the page's own copy of the project (js/model.js)
let extDevices = [];
let devWarn = "";
let library = { presets: [], kits: [] };
let runSeen = null;      // which launch of the engine's host this page last met (599)
let NOTEN = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"], SCALEN = ["MAJOR", "MINOR"];
let cnames = [], snames = [];      // what the clips and the scenes are called
let hostProj = false;
let lastStep = -2;
let muReady = false;
let FNINFO = [];
// ---------------------------------------------------------------- boot
// The screen before the sound starts (docs/M0-AUDIT.md 66), after the owner's mockup of it: a grey frame round a dark
// screen, on which a one-bit picture moves (js/boot.js: tentacles lift monitors, a creature, its third eye, a spiral)
// under the words of a home computer starting up. The words come line by line, the name falls into place a word at a
// time and shakes the screen as it lands, and then RUN is there. A click anywhere, or Return, starts it at any moment.
// The picture's dots are bootS of the page's dots across (2, or 1 on a window too small for that); the words are in
// the page's own letters. A frame is a thirtieth of a second.
const BOOTC = { bezel: "#6b6b6b", main: "#e8e4d5", gold: "#9e8f38", orange: "#e86f24", dark: "#0c0e13", shade: "#05060a", off: [12, 14, 19], on: [105, 105, 100] };
const scene = bootScene(), bootWords = new Map();
let bootSkip = 0, bootRunAt = -1;
const BOOTHOLD = new URLSearchParams(location.search).get("bootframe");      // ?bootframe=N: the boot screen held at that frame, for a look at it
const bootFrame = () => (BOOTHOLD !== null && !starting ? +BOOTHOLD || 0 : Math.floor((now - t0) * 0.03) + bootSkip);
// The words, which are the owner's own (docs/M0-AUDIT.md 67): the frame a line is printed at, the line, and for a line
// that waits on something the frame its answer comes at and the answer; then how it is set (warn: in orange; mid: in
// the middle, the heading). They are timed to the picture behind them: the tentacles are checked as they rise, the
// warning comes as the creature takes shape, the signal as its third eye opens, the heading as that eye fills the
// screen and the name lands under it.
const BOOT_TEXT = [
  [4, "DISK IMAGE DETECTED....", 9, " OK"], [12, "READ ENABLED...........", 17, " OK"], [20, ""],
  [22, "ESTABLISHING LINK WITH MOVE CORE....", 30, " LINKED"], [32, "CHECKING TENTACLE ARRAY.............", 40, " OK"], [42, "PRIMING SONIC ABYSS.................", 50, " DONE"], [52, ""],
  [56, "WARNING:", 0, "", "warn"], [62, "THE MOVE CORE HAS BECOME SELF-AWARE", 0, "", "warn"], [80, "... PROCEEDING", 0, "", "warn"], [88, ""],
  [96, "SIGNAL ACQUIRED."], [104, ""],
  [108, "**** FEVER DREAM RESEARCH TERMINAL V0.1 ****", 0, "", "mid"], [111, "PSYCHOACOUSTIC DIVISION / NODE 08", 0, "", "mid"], [114, "8 TRACKS / 44100 HZ / LOCAL ENGINE LINKED", 0, "", "mid"], [118, ""],
  [122, "INITIALIZING:"], [128, "SEQ. CLIPS. SAMPLER. KIT. GRIDS. CHORDS."], [134, "SYNTH ENGINES. SENDS. ROUTES. CONDITIONS. CHANCE."], [140, ""],
  [144, "GROOVE CONTAINMENT...............", 150, " STABLE"], [152, "DREAM PRESSURE...................", 158, " RISING"], [160, "NORMALITY FILTER.................", 168, " DEACTIVATED"], [172, ""],
  [178, "THE MACHINE IS DREAMING."], [188, "YOU MAY BEGIN."]];
const BOOT_END = 210;                                   // the frame by which it is all there: RUN from fourteen before, the last line from ten before
// a line made to fit a screen `cols` letters across: a row of dots loses what is too many (as many whether its answer
// is there yet or not), a heading its stars, and anything else goes on to a second line at a space
function bootFit(str, tail, cols, answered) {
  const over = str.length + tail.length - cols;
  if (over <= 0) return [str + (answered ? tail : "")];
  const dots = /\.{4,}$/.exec(str);
  if (dots) return [str.slice(0, str.length - Math.min(over, dots[0].length - 3)) + (answered ? tail : "")];
  if (str.startsWith("**** ") && str.endsWith(" ****")) return bootFit(str.slice(5, -5), tail, cols, answered);
  const cut = str.lastIndexOf(" ", cols);
  return cut > 0 ? [str.slice(0, cut), ...bootFit(str.slice(cut + 1), tail, cols, answered)] : [str + (answered ? tail : "")];
}
function bootText(x, y, str, c = BOOTC.main) {          // words that stay readable over a picture that moves: a dark edge all round them
  for (const [dx, dy] of [[-1, 0], [1, 0], [0, -1], [0, 1], [-1, -1], [1, -1], [-1, 1], [1, 1], [0, 2]]) text(x + dx, y + dy, str, BOOTC.shade);
  text(x, y, str, c);
}
function bootWord(word, c) {                            // a word of the name in its own square letters, 18 x 20 each, drawn once
  let w = bootWords.get(word + c);
  if (!w) {
    w = document.createElement("canvas"); w.width = word.length * 20 - 2; w.height = 20;
    const x = w.getContext("2d"); x.fillStyle = c;
    [...word].forEach((ch, i) => scene.FONT[ch].forEach((row, r) => { for (let k = 0; k < 18; k++) if (row[k] === "1") x.fillRect(i * 20 + k, r, 1, 1); }));
    bootWords.set(word + c, w);
  }
  return w;
}
// the name: each word falls from above the logo's own strip, a dithered trail over it, lands with a line of dust and
// sparks thrown either way, and bounces twice
function bootLogo(lx, ly, k, f) {
  const dot = (x, y, c) => { if (x >= 0 && x < 210 && y >= 0 && y < 46) rect(lx + x * k, ly + y * k, k, k, c); };
  g.save(); g.beginPath(); g.rect(lx, ly, 210 * k, 46 * k); g.clip();
  for (const [word, x0, start, land, c, seed] of [["FEVER", 3, 114, 123, BOOTC.main, 901], ["DREAM", 109, 122, 131, BOOTC.gold, 907]]) {
    if (f < start) continue;
    const y = Math.round(scene.cargoY(f, start, land, -26, 20)), dt = f - land;
    if (f < land) [...word].forEach((ch, i) => { for (let trail = 1; trail < 8; trail++) for (let c2 = 0; c2 < 18; c2++) if (scene.FONT[ch][0][c2] === "1" && ((x0 + i * 20 + c2 + y - trail) & 1) === 0) dot(x0 + i * 20 + c2, y - trail, c); });
    g.drawImage(bootWord(word, c), lx + x0 * k, ly + y * k, 98 * k, 20 * k);
    if (dt < 0 || dt > 16) continue;
    if (dt <= 2) for (let x = x0 - 2; x < x0 + 100; x += 2) dot(x, 41, c);
    for (let i = 0; i < 28; i++) {
      const side = i & 1 ? 1 : -1, ox = x0 + scene.hash(i, 1, seed) * 98, vx = side * (1.2 + scene.hash(i, 2, seed) * 3.8), vy = -0.5 - scene.hash(i, 3, seed) * 1.6;
      if (scene.hash(i, dt, seed) < 1 - dt / 16 + 0.25) dot(Math.round(ox + vx * dt), Math.round(40 + vy * dt + 0.19 * dt * dt), c);
    }
  }
  g.restore();
}
function drawBoot() {
  const k = bootS, big = k === 2, f = bootFrame(), bz = 8 * k, gone = starting;
  const PW = scene.BW * k, BH = Math.max(big ? 150 : 160, Math.min(180, Math.floor((H - 2 * bz) / k))), PH = BH * k;
  let px = (FW - PW) >> 1, py = (H - PH) >> 1;
  rect(0, 0, FW, H, BOOTC.bezel); rect(0, 0, FW, 1, "#8a8a8a"); rect(0, H - 1, FW, 1, "#474747");
  hit(0, 0, FW, H, { tip: "Run Feverdream. Sound starts here", click: run });      // anywhere starts it, not only the button
  for (const [land, dir] of [[123, 1], [131, -1]]) {    // the screen shudders as each word of the name lands
    const dt = f - land;
    if (dt >= 0 && dt < 7) { py += (dt % 2 ? -1 : 1) * (dt < 3 ? (big ? 3 : 2) : 1); px += dir * (dt % 2 ? -1 : 1); }
  }
  const boost = bootRunAt >= 0 ? Math.max(0.25, Math.min(1, 1 - (f - bootRunAt) / 90)) : 0;      // once run, the spiral turns faster for a while
  g.drawImage(scene.background(f, boost, BH, BOOTC.off, BOOTC.on), px, py, PW, PH);
  g.save(); g.beginPath(); g.rect(px, py, PW, PH); g.clip(); g.translate(px + PW / 2, py + PH / 2); g.scale(PW / 2, PH / 2);      // darker towards the edges, so the words read
  const vg = g.createRadialGradient(0, 0, 0, 0, 0, 1.4143);
  vg.addColorStop(0, "rgba(12,14,19,0.12)"); vg.addColorStop(0.72, "rgba(12,14,19,0.48)"); vg.addColorStop(1, "rgba(8,10,14,0.82)");
  g.fillStyle = vg; g.fillRect(-1, -1, 2, 2); g.restore();
  // the words: a terminal that prints a line at a time and scrolls. Fourteen lines show where there is room, which
  // leaves the heading at the top once the last line is out
  const padX = big ? 18 : 6, top = big ? 14 : 4, PP = big ? 13 : 8;
  const footY = py + PH - (big ? 14 : 5) - 8, bh = big ? 22 : 13, bw = big ? 62 : 34, actY = footY - (big ? 12 : 3) - bh, logoY = actY - (big ? 8 : 3) - 46 * k;
  const area = logoY - (py + top) - (big ? 6 : 2), LP = Math.max(8, Math.min(13, Math.floor(area / 14))), cols = Math.floor((PW - 2 * padX) / 6), lines = [];
  for (const [at, str, tat, tail, kind] of BOOT_TEXT) {
    if (!gone && f < at) break;
    const here = engine ? str.replace("LOCAL ENGINE", engine.host === "move" ? "MOVE ENGINE" : "DESK ENGINE") : str;      // where the engine is, said as it is
    bootFit(here, tail || "", cols, !tail || gone || f >= tat).forEach((part) => lines.push([part, kind]));
  }
  if (gone) lines.push(["SYS 49152 // " + (engine ? "LINKING TO " + engineName() + "." : "STARTING THE ENGINE."), "warn"]);
  const shown = lines.slice(-Math.max(1, Math.floor(area / LP)));
  shown.forEach(([str, kind], i) => bootText(kind === "mid" ? px + ((PW - tw(str)) >> 1) : px + padX, py + top + i * LP, str, kind === "warn" ? BOOTC.orange : BOOTC.main));
  if (!gone && f < BOOT_END - 14 && shown.length && (now % 500) < 300) {      // the mark where the next letter will be
    const [str, kind] = shown[shown.length - 1];
    rect((kind === "mid" ? px + ((PW - tw(str)) >> 1) : px + padX) + (str ? tw(str) + 3 : 0), py + top + (shown.length - 1) * LP, 5, 7, BOOTC.main);
  }
  bootLogo(px + ((PW - 210 * k) >> 1), logoY, k, f);
  // RUN, and what to do
  const show = Math.max(0, Math.min(1, (f - (BOOT_END - 14)) / 8));
  if (show > 0) {
    g.globalAlpha = show;
    const bx = px + padX, over = hit(bx, actY, bw, bh, { tip: "Run Feverdream. Sound starts here", click: run }), label = gone ? "ONLINE" : "RUN";
    fillr(bx, actY + (big ? 2 : 1), bw, bh, "rgba(0,0,0,0.72)");
    fillr(bx, actY, bw, bh, gone ? BOOTC.main : over ? "#f58a45" : BOOTC.orange);
    text(bx + ((bw - tw(label)) >> 1), actY + ((bh - 7) >> 1), label, BOOTC.dark);
    const tx = bx + bw + (big ? 12 : 6), ty = actY + ((bh - PP - 8) >> 1);
    const words = failed ? [failed.slice(0, 40), failed.slice(40, 80)] : gone ? (engine ? ["THE ENGINE IS ON " + engineName() + ".", "WAITING FOR IT."] : ["AUDIO ENGINE ARMED (44100 HZ).", "LOADING."])
      : ["PRESS RETURN OR CLICK.", "SOUND STARTS HERE."];
    bootText(tx, ty, words[0], failed ? BOOTC.orange : BOOTC.main); bootText(tx, ty + PP, words[1], failed ? BOOTC.orange : BOOTC.main);
    if (!failed && (now % 850) < 425) rect(tx + tw(words[1]) + 4, ty + PP, 5, 7, BOOTC.main);
    g.globalAlpha = 1;
  }
  const foot = Math.max(0, Math.min(1, (f - (BOOT_END - 10)) / 10));
  if (foot > 0) { g.globalAlpha = foot; bootText(px + padX, footY, engine ? "THE ENGINE IS ON " + engineName() + "." + (big ? " THIS PAGE CONTROLS IT." : "") : (big ? "NOTHING IS INSTALLED. " : "") + "IT RUNS ON THIS COMPUTER."); g.globalAlpha = 1; }
  for (let y = py + 1; y < py + PH; y += 2) rect(px, y, PW, 1, "rgba(0,0,0,0.22)");      // the tube's lines
}
// The sound of it starting, as the mockup has it: a low note falling and six square notes running up. Only where the
// engine is in this page (elsewhere this page makes no sound), and as loud as the page was asked to be (?vol).
function bootSound(ctx) {
  const asked = new URLSearchParams(location.search).get("vol"), level = asked === null ? 1 : Math.max(0, Math.min(100, +asked || 0)) / 100;
  if (level <= 0) return;
  try {
    const t = ctx.currentTime, sub = ctx.createOscillator(), sg = ctx.createGain();
    sub.type = "triangle"; sub.frequency.setValueAtTime(55, t); sub.frequency.exponentialRampToValueAtTime(36.71, t + 0.9);
    sg.gain.setValueAtTime(0.001, t); sg.gain.linearRampToValueAtTime(0.24 * level, t + 0.06); sg.gain.exponentialRampToValueAtTime(0.001, t + 1.25);
    sub.connect(sg).connect(ctx.destination); sub.start(t); sub.stop(t + 1.3);
    [220, 261.63, 329.63, 440, 523.25, 659.25].forEach((hz, i) => {
      const o = ctx.createOscillator(), og = ctx.createGain(), at = t + i * 0.055;
      o.type = "square"; o.frequency.setValueAtTime(hz, at);
      og.gain.setValueAtTime(0.001, at); og.gain.linearRampToValueAtTime(0.075 * level, at + 0.01); og.gain.exponentialRampToValueAtTime(0.001, at + 0.22);
      o.connect(og).connect(ctx.destination); o.start(at); o.stop(at + 0.24);
    });
  } catch {}
}
// An iPhone in Silent Mode mutes what a page makes itself, unless the page says that it plays, as a music player does; while the
// input is open it must say that it plays and records, or the input is ended (the Audio Session API: Safari alone has it; docs/M0-AUDIT.md 789)
function soundIs(kind) { try { if (navigator.audioSession) navigator.audioSession.type = kind; } catch {} }
// The browser pauses a page's sound for a call, or while it is away. A touch lets it begin again: a finger lifted counts as one there, a finger put down does not
function soundWake() { for (const c of [ac, lis.want ? lis.ctx : null]) if (c && c.state !== "running" && c.state !== "closed") c.resume().catch(() => {}); }
for (const k of ["pointerup", "touchend"]) addEventListener(k, soundWake, { capture: true, passive: true });
document.addEventListener("visibilitychange", () => { if (!document.hidden) soundWake(); });
async function run() {
  if (starting) return;
  starting = true; failed = "";
  if (bootFrame() < BOOT_END) bootSkip += BOOT_END - bootFrame();   // run before the screen had finished: it is finished
  bootRunAt = bootFrame();
  try {
    if (engine) {                                       // the engine is elsewhere: no sound is made here, and its project is not this browser's to keep
      KEEP = false;
      node = { port: new RemotePort((location.protocol === "https:" ? "wss://" : "ws://") + location.host + "/ws") };
    } else {
      soundIs("playback");
      ac = new AudioContext({ sampleRate: 44100, latencyHint: "interactive" });
      bootSound(ac);
      await ac.audioWorklet.addModule("./js/worklet.js");
      const wasm = await (await fetch("./fd.wasm")).arrayBuffer();
      extDevices = await findDevices();                 // devices from outside, as WebAssembly modules: loaded beside the engine (js/extdev.js)
      node = new AudioWorkletNode(ac, "feverdream", { numberOfInputs: 1, outputChannelCount: [2], processorOptions: { wasm, devices: extDevices } });
    }
    node.port.onmessage = (e) => {
      if (e.data.sound && e.data.seq != null) return listenGot(e.data);
      if (e.data.listenEnd) { if (lis.want) { listenStop("quiet"); say("THE MOVE HAS ITS SOUND BACK: SOUND OUT, MOVE. CLICK LISTEN TO HEAR IT HERE."); } return; }       // the host's sound, for a page that listens (a piece has its number; a place's sound, below, has none)
      if (e.data.peaks) return peaksGot(e.data.peaks);
      if (!e.data.state) {
        if (e.data.hostProjects !== undefined) hostProj = e.data.hostProjects;
        if (e.data.projects) projGot(e.data.projects);
        if (e.data.link === "old") { link = "old"; say("THIS PAGE IS OLDER THAN THE ENGINE IT FOUND. RELOAD THE PAGE."); }      // a host of another protocol: nothing is sent to it (js/remote.js)
        else if (e.data.link) {                         // the engine over the socket: found, or out of reach (it plays on by itself)
          link = e.data.link;
          if (link === "up") { epochOwn = 0; if (runSeen && e.data.run !== runSeen) { bundlesLetGo(); projectGone(); epochSeen = null; } runSeen = e.data.run; }      // (launched again since: its projects are numbered from one again, so the number says nothing, 599)
          let anew = false;                             // found again: it is told again that this page listens, unless it was launched again since: then it has its own sound, until LISTEN is clicked (docs/M0-AUDIT.md 213)
          if (link === "up") { anew = lis.want && lis.run !== e.data.run; lis.host = e.data.run; if (anew) listenStop("quiet"); else if (lis.want) listenTell(); }
          say(link === "up" ? "CONNECTED TO THE ENGINE ON " + engineName() + ". THIS PAGE CONTROLS IT." + (anew ? " IT WAS STARTED AGAIN AND HAS ITS OWN SOUND. CLICK LISTEN TO HEAR IT HERE." : "") : "LOST THE ENGINE ON " + engineName() + ". IT PLAYS ON BY ITSELF. LOOKING FOR IT.");
        }
        // the project: whole, as its file's text, then the pieces that change. The page changes it only by sending commands
        if (e.data.snapshot) {                          // the project whole; another epoch is another project (opened, made new, the demo, a file loaded, wherever): what waited on the one before is forgotten (449)
          if (e.data.epoch !== undefined) { if (e.data.epoch !== epochSeen) { if (epochSeen != null && performance.now() >= epochOwn) { bundlesLetGo(); if (projectGone()) say("ANOTHER PROJECT WAS OPENED: WHAT WAS OPEN HERE WAS OF THE ONE BEFORE, AND IS SHUT."); } epochOwn = 0; } epochSeen = e.data.epoch; }      // (one this page opened or made: forgotten as it did, 600)
          model = fromSnapshot(utf8.decode(e.data.snapshot));
          if (e.data.rev !== undefined) model.rev = e.data.rev;     // (the revision it stands at: a command's answer is shown once the copy reaches its own)
        }
        if (e.data.delta && model && !applyDelta(model, JSON.parse(utf8.decode(e.data.delta)))) node.port.postMessage({ want: "snapshot" });
        if (e.data.catalog) gotCatalog(e.data.catalog);     // every kind of device there is: once, and again when a device from outside is added
        if (e.data.devices) {                               // devices from outside: what was loaded beside the engine, and what was refused and why
          const dv = e.data.devices, refused = [...preRefused.splice(0), ...dv.refused];     // (a prebuilt one refused before the engine started: said with the first report)
          if (refused.length) { devWarn = String(refused[0]).toUpperCase().slice(0, 150) + "." + (refused.length > 1 ? " AND " + (refused.length - 1) + " MORE." : ""); say(devWarn); refused.slice(1).forEach((w) => pageLog(w)); }
          else if (dv.added) say("LOADED " + dv.loaded.map((q) => q.name).join(", ") + ". " + (dv.added === 1 ? "IT IS" : "THEY ARE") + " IN THE LIST OF EFFECTS.");
        }
        if (e.data.multi) { const f = muAsks.get(e.data.multi.ask); muAsks.delete(e.data.multi.ask); if (f) f(e.data.multi); }     // the engine's answer about an instrument handed to it
        if (e.data.midi) midiSend(e.data.midi, e.data.at);  // notes on their way out as MIDI
        if (e.data.midiPage) midiPage(e.data.midiPage);   // notes the Move's engine sends to a device of this computer
        if (e.data.fm1 && fm1here) fm1here.fromMove(e.data.fm1);       // for the FM-1 on this computer
        if (e.data.link === "up" && engine && engine.host === "move") fm1Auto();
        if (e.data.sound && e.data.sound.ask) { const f = soundAsks.get(e.data.sound.ask); soundAsks.delete(e.data.sound.ask); if (f) f(e.data.sound); }
        else if (e.data.sound) gotSound(e.data.sound);           // a place's sound out of the engine: what was just recorded, for this page to keep
        if (e.data.names) names = e.data.names;
        if (e.data.answer) answered(e.data.answer);
        if (e.data.project) gotProject(e.data.project, e.data.why);
        if (e.data.loaded !== undefined) {
          clipForgotten();      // (the engine forgets the clip it held with the project: 366)
          const back = e.data.why === "restore", b = bundleTake(e.data.why);      // (its own sounds, if it came with any: refused, they are let go, 634)
          if (e.data.loaded) {
            projectGone(); openedHere(Infinity);
            trackOneFirst();
            if (!back) dropSamples();                   // another project: the sound files loaded into the last one do not belong to it
            if (b) feedBundle(b);       // one opened with its sounds: they go in now
            const nb = e.data.notes | 0;                // what could not be brought across as it was
            say(nb & 16 ? "OPENED. IT IS MORE THAN " + (engine ? engineName() : "THIS ENGINE") + " CAN PLAY AT ONCE, SO SOME OF ITS EFFECTS ARE SWITCHED OFF. THEY ARE STILL IN IT: TAKE SOMETHING OUT AND SWITCH THEM ON AGAIN."
              : nb & 2 ? "OPENED, BUT IT HOLDS DEVICES THIS VERSION DOES NOT KNOW, AND NOT ALL COULD BE KEPT. SAVE IT UNDER ANOTHER NAME."
              : nb & 8 ? "OPENED. ITS THIRD RETURN, THE CHORUS, IS GONE: TRACKS THAT SENT TO IT HAVE A CHORUS OF THEIR OWN NOW, BUT NOT EVERY ONE HAD ROOM."
              : nb & 4 ? "OPENED. ITS THIRD RETURN, THE CHORUS, IS NOW A CHORUS ON EACH TRACK THAT SENT TO IT. IT SOUNDS THE SAME."
              : devWarn ? devWarn                         // (a device refused at start is said over the project's greeting, which would hide it)
              : back ? "YOUR PROJECT IS BACK AS YOU LEFT IT. FILE HAS THE DEMO AND A NEW ONE." : "OPENED " + String(e.data.name || "").toUpperCase().slice(0, 40));
            devWarn = "";
          } else if (!back) say("THAT FILE IS NOT A FEVERDREAM PROJECT. NOTHING WAS CHANGED.");
        }
        if (e.data.keynames) { const [a, b] = e.data.keynames.split("\n"); NOTEN = a.split("|"); SCALEN = (b || "").split("|"); }
        if (e.data.fninfo) FNINFO = e.data.fninfo.trim().split("\n").map((l) => { const q = l.split("|"); return { name: q[0], label: q[1], min: +q[2], max: +q[3] }; });
        if (e.data.trignames) { const [f, c, x] = e.data.trignames.split("\n"); FUNCS = f.split("|"); CONDS = (c || "").split("|"); nbWhyIs(x); }
        return;
      }      // the first message: only the names
      if (!model || !CAT) return;                         // the project itself, or the catalog of devices, has not arrived yet
      S = Object.assign(e.data, derive(model, sel.t, sel.c, e.data.lanes));      // the chosen clip, the session and the arrangement: from the page's own copy
      ownFollow(); samplesFollow(); pickFollow(); afolWatch();
      S.state = stateOf(e.data.state, model, CAT);
      S.seq = Uint8Array.from(model.tracks, (k) => { const d = find(k.devices, "seq"), y = d && CAT.byType.get(d.type); return y ? y.kind : 0; });     // which sequencer plays each track: the project's
      if (fixPitch) { fixPitch = false; noteIs(tr(sel.t).type === 2 ? 36 + (model.tracks[sel.t].pad | 0) : 48); }     // a project just arrived: the note a new step gets
      if (S.cnames && !edit) { const q = S.cnames.split("\n").map((l) => l.split("|")); cnames = q.slice(0, 8); snames = q[8] || []; }
      const nm = (S.names || "").split("\n");
      if (nm.length >= 8 && !edit) names = nm.slice(0, 8);
      multiFollow(); zonesFollow(); strumMissed();
      selSync();                                          // what is chosen, in step with the engine's other clients and the Move's own controls
      fromModel();                                        // the devices' values, worded here from the page's copy of the project
      if (!drag) { inHand.clear(); layHand.clear(); }
      for (const h of inHand.values()) { const m = mapOfDv(h.dv), q = m && m.get(h.id); if (q) q.v = h.v; }     // a knob being dragged stands where the hand put it
      for (const [k, h] of clickHand) {                   // .. and a value a click set, until the project says so too
        const m = mapOfDv(h.dv), q = m && m.get(h.id);
        if (!q || performance.now() > h.until || Math.abs(q.v - h.v) < 1e-4) clickHand.delete(k);
        else q.v = h.v;
      }
      if (drag && recTurn === "lock" && recArmed() && tr(sel.t).step !== recStep) {      // held still while Record is on: its lock goes on each step that plays (docs/M0-AUDIT.md 111)
        recStepNow();
        for (const h of inHand.values()) { const m = mapOfDv(h.dv), q = m && m.get(h.id); if (q && q.lock && LOCKDV.has(h.dv)) send("w_set", sel.t, h.dv, h.id, q.kind === 0 ? h.v : Math.round(q.min + h.v * (q.max - q.min))); }
      }
      if (now > 3000 && !drag) {                        // sounds the engine could not find: said once each time their number changes
        const ms = missingList(), n = ms.length;
        if (n !== proj.missTold && !proj.pendingKit && !kitBusy) { if (n && (proj.missTold < 0 || n > proj.missTold)) say(n + (n === 1 ? " SOUND IS MISSING: " : " SOUNDS ARE MISSING: ") + [...new Set(ms.map((r) => nameOf(r.ref)))].join(", ").slice(0, 60) + ". FILE > FIND MISSING SOUNDS."); proj.missTold = n; }
      }
      inputWatch();                                     // the input is let go once no track hears it
      padWatch();                                       // a kit's pads struck since the last look, whatever struck them
      newWatch();                                       // a new clip being recorded: a bar more, or its end
      recLostWatch();                                   // notes that could not be recorded, their track full (617)
      kitWatch();                                       // a kit heard: its take-off answered, or taken off by an undo (359)
      landWatch();                                      // a clip pasted or moved onto another track: its words, with what did not fit (366)
      bkSay();                                          // a BRACKISH's dice, a nudge, one taken back or kept (757)
      rxTick();                                         // .. a BAD RECEPTION's, and its pads that are held (808)
      doneWatch(); arrPickWatch();                                   // an item just laid or copied: its clip shown below (582)
      soundLandWatch();                                 // a sound let go on an audio track: its clip made, or asked for again (565)
      bakeWatch(); padBakeWatch(); grabWatch(); kitTryWatch();
      recNotesWatch();                                  // notes recorded onto the timeline (742)
      recWatch();                                       // a recording that began or ended since the last look
      kitSoundsDue(); projDue();
      if (proj.pendingFit) {                                 // a built-in sound just put in an audio clip: now that its length is known, the clip is made to fit it
        const f = proj.pendingFit;
        if (now > f.until) proj.pendingFit = null;
        else if (sel.t === f.t && sel.c === f.c && S.live[1] > 0 && clipOf(model, f.t, f.c).au) { proj.pendingFit = null; send("w_cliplen", f.t, f.c, fitSteps(S.live[1])); }
      }
      const T0 = tr(sel.t);                             // a step of the chosen clip that sounds: the pictures' playheads start
      if (T0.clip === sel.c && T0.step !== lastStep) {
        lastStep = T0.step;
        const row = Math.max(0, Math.min(NPAD - 1, lastPitch - 36));
        if (T0.step >= 0 && (T0.type === 2 ? padAt16(row, T0.step) : S.steps[4 + T0.step * 4])) noteFlash(performance.now());
      }
    };
    if (ac) { node.connect(ac.destination); await ac.resume(); }
    if (KEEP) {                                         // the project this browser kept, and the sound files that were loaded into it
      const saved = await kvGet("project"), smp = await kvGet("samples");
      if (saved && saved.length > 2) {
        const copy = new Uint8Array(saved);
        node.port.postMessage({ load: copy, name: "", why: "restore" }, [copy.buffer]);
        for (const q of smp || []) {
          userSamples.set(q.t + ":" + q.slot, q);
          const data = new Float32Array(q.data);
          sendBack("w_sample", q.t, q.slot, data, q.name, q.ch, q.rate || 0);
        }
      }
    }
    if (KEEP && !engine) for (const k of (await kvGet("insts")) || []) { const q = await kvGet("inst:" + k); if (q && q.files) muKept.set(k, q); }     // the instruments MULTI was given in this browser
    muReady = true;
    if (!FRESH) {                                       // your presets and kits: this browser's, whichever project is open and wherever the engine is
      const lib = await kvGet("library");
      if (lib && Array.isArray(lib.presets) && Array.isArray(lib.kits)) { library = lib; marks(); userTags(); bopen["YOUR PRESETS"] = lib.presets.length > 0; bopen["YOUR KITS"] = lib.kits.length > 0; }
    }
    const vol = new URLSearchParams(location.search).get("vol");     // ?vol=0: start silent, for a quiet look
    if (vol !== null && !engine) send("w_master", Math.max(0, Math.min(100, +vol || 0)) / 100);
    select(0, 0);
    noteIs(36);                                     // track 1 is a kit
    view = "main";
    navigator.permissions?.query({ name: "midi" }).then((q) => { if (q.state === "granted") midiOn(true); }, () => {});      // MIDI is let in already (the Fever Dreamer app, or a browser that was asked before): it is used at once
  } catch (err) {
    failed = "COULD NOT START: " + String(err.message || err).slice(0, 60);
    starting = false; bootRunAt = -1;
  }
}

// ---------------------------------------------------------------- the top bar
const tr = (t) => { if (t < 0) { const q = stripSt(-1 - t); return { type: 0, clip: q.clip, queued: q.queued, step: q.step, meter: q.meter, used: q.used, mute: q.mute ? 1 : 0, arm: 0, level: q.level, engine: 0, preset: 0, ins: [0, 0, 0, 0], off: 0, solo: 0, pan: q.pan, sends: [0, 0], miss: 0 }; }     // a strip's address (244)
  const o = 16 + t * 20, s = S.state; return { type: s[o], clip: s[o + 1], queued: s[o + 2], step: s[o + 3], meter: s[o + 4], used: s[o + 5], mute: s[o + 6] & 1, arm: (s[o + 6] >> 1) & 1, level: s[o + 7], engine: s[o + 8], preset: s[o + 9],
  ins: [s[o + 10], s[o + 11], s[o + 12], s[o + 13]], off: s[o + 14], solo: s[o + 15] & 1, pan: s[o + 16], sends: [s[o + 17], s[o + 18]], miss: ((s[o + 19] | 0) | ((s[o + 15] >> 1) << 16)) >>> 0 }; };     // (a missing sound: a bit a place, the second sixteen above the solo flag)
// ---------------------------------------------------------------- the project's sounds (docs/M0-AUDIT.md 21)
// A project points at its sounds. The engine says which it could not find (a bit a place); a starter sound plays
// there meanwhile, and the project goes on naming the one that is missing, so it can be found again.
const missing = (t, slot) => { const pad = slot < NPAD ? slot : slotPad(t, slot); return pad >= 0 && (tr(t).miss >>> pad & 1) === 1; };      // (a further layer's missing sound is told by its pad's bit)
function missingList() { return model ? refsOf(model).filter((r) => missing(r.t, r.slot)) : []; }
// ---------------------------------------------------------------- what this browser keeps, and what it hands out
// The project is kept here a moment after every change, with the sound files loaded into it, so a reload carries on
// where it was. ?fresh in the address starts from the demo and keeps nothing.
let KEEP = !new URLSearchParams(location.search).has("fresh");
let dbp = null, dirty = false, fixPitch = false;
let epochOwn = 0;                                       // (04-library.js, over projectGone)
function openedHere(until) { epochOwn = until; }
function trackOneFirst() { select(0, 0); fixPitch = true; }      // only where this page opens or makes a project: one opened at the Move leaves the page where it is
function keepSoon() { dirty = true; }                   // something that is kept here has changed: written a moment later
function db() {
  return dbp || (dbp = new Promise((ok, no) => {
    try { const r = indexedDB.open("feverdream", 1); r.onupgradeneeded = () => r.result.createObjectStore("kv"); r.onsuccess = () => ok(r.result); r.onerror = () => no(r.error); } catch (e) { no(e); }
  }));
}
async function kvGet(k) { try { const d = await db(); return await new Promise((ok) => { const r = d.transaction("kv").objectStore("kv").get(k); r.onsuccess = () => ok(r.result); r.onerror = () => ok(undefined); }); } catch { return undefined; } }
async function kvPut(k, v) { try { const d = await db(); d.transaction("kv", "readwrite").objectStore("kv").put(v, k); } catch {} }
async function kvSet(k, v) { if (KEEP) await kvPut(k, v); }
// a track that reads one sound from its first place: a sampler, or a synth track whose instrument is ELASTICAT (docs/M0-AUDIT.md 103)
const smpLike = (T) => !!T && (T.type === 1 || (T.type === 0 && (T.devices ? T.devices.some((d) => d.role === "src" && d.type === 27) : T.engine === 5)));     // a sampler, or an ELASTICAT (device type 27, instrument 5): of the project's track, or of the engine's word on it
// the place of its sixteen an ELASTICAT's SAMPLE value names (docs/M0-AUDIT.md 110): what is shown, and what a load fills. 0 for any other track
const radioT = (T) => !!T && T.type === 0 && !!T.devices && T.devices.some((d) => d.role === "src" && d.type === 46);      // a BAD RECEPTION (device type 46): its stations may keep sounds, in its first eight places
const poolSlot = (t) => { const d = model && model.tracks[t] && model.tracks[t].type === 0 && find(model.tracks[t].devices, "src"); if (!d || d.type !== 27) return 0; const v = (d.p || {})[115]; return Math.max(0, Math.min(15, Math.round(v === undefined ? 1 : v) - 1)); };
const userSamples = new Map();                          // "track:slot" -> { t, slot, name, data }: the sound files loaded into pads and samplers
let keepHeld = false;                                   // (a self-test with the owner's kept sounds out of the maps: the store is not written meanwhile, 451)
const keepSamples = () => { if (!keepHeld) kvSet("samples", [...userSamples.values()]); };
const samplesAside = new Map();                         // sound files let go from a place, each by its name and the mark of what it holds: an undo that brings the place's sound back keeps its file again (E, docs/M0-AUDIT.md 382; BETA-18-REVIEW-6 S2, 426)
// what a kept file holds, as the mark core/sounds.c gives a stored sound (fd_host_keep2: FNV-1a over its frames' bytes, the left's then the right's,
// which is how the page holds a sound of two channels; fileFor computes the same): its 8 digits, or "" when this page holds no frames for it
const sampMark = (q) => { if (!q || !q.data) return ""; if (q.mark == null) { const d = q.data instanceof Float32Array ? q.data : new Float32Array(q.data); q.mark = fileFor("S", d).slice(2, 10); } return q.mark; };
let sampOne = 0;
const asideKey = (q) => nameOf(q.name) + "|" + (sampMark(q) || "#" + (q.one || (q.one = ++sampOne)));
const asideHas = (n) => [...samplesAside.values()].some((q) => nameOf(q.name) === n);      // (set aside, by the name it shows)
const asideDrop = (n) => { for (const [k, q] of [...samplesAside]) if (nameOf(q.name) === n) samplesAside.delete(k); };
// set aside: at most twelve (the undo history's length), the oldest leaving first, so hearing sound after sound does not grow without end (448)
function asideSet(q) { const k = asideKey(q); samplesAside.delete(k); samplesAside.set(k, q); while (samplesAside.size > 12) samplesAside.delete(samplesAside.keys().next().value); }
// a file kept under a place: every load comes here; the file it replaces is set aside, its mark made now and kept with it (448, 429)
function keepFile(t, slot, q) {
  const old = userSamples.get(t + ":" + slot);
  if (old && old !== q && asideKey(old) !== asideKey(q)) asideSet(old);
  sampMark(q); userSamples.set(t + ":" + slot, q);
}
// A file loaded by hand is kept once the engine has taken it, by its answer to the command just sent (sent: the newest id before it). Refused, as a radio that is full
// does (808), the place has the file it had: that is what a save or an export finds
function keepWhenTaken(q, sent) { if (sentId !== sent) proj.fileWaits.push({ id: sentId, q }); }
function fileAnswer(a) {
  const i = proj.fileWaits.findIndex((w) => w.id === a.id);
  if (i < 0) return;
  const { q } = proj.fileWaits.splice(i, 1)[0];
  if (a.ok) { keepFile(q.t, q.slot, q); keepSamples(); keepSoon(); }
}
function dropSample(t, slot) { const q = userSamples.get(t + ":" + slot); if (q) { asideSet(q); userSamples.delete(t + ":" + slot); keepSamples(); } }
function dropSamples() { userSamples.clear(); samplesAside.clear(); sampTold.clear(); keepSamples(); dirty = true; }
// After any change of the page's copy of the project (an undo or redo by the page or the Move among them), the sound files this page keeps are
// under the places the project names them at (E, docs/M0-AUDIT.md 382), and a place gets a file only when it is that file (BETA-18-REVIEW-6 S2,
// 426). A place whose kept file has the name its reference asks for keeps it. A place with none may be given one only from the FREE files: set
// aside, or kept under a place that no longer names them; never one a place still names. Among the free files of its name: one sound (one file,
// or several holding the same frames) is given; different sounds of one name, none, said once; a reference with a mark (proj:NAME-hhhhhhhh.wav)
// only that mark. A file no place names any longer is set aside, not forgotten
let sampRev = -1, sampOf = null;
const sampTold = new Set();                             // "t:slot:name": said once that it could not be told which sound it is
const placeWords = (t, slot) => tr(t).type === 2 ? (slot < 16 ? "PAD " + (slot + 1) : "A LAYER") + " OF " + trackName(t) : tr(t).type === 1 ? trackName(t) : (radioT(model.tracks[t]) ? "STATION " : "SOUND ") + (slot + 1) + " OF " + trackName(t);
function samplesFollow() {
  if (!model || (model === sampOf && model.rev === sampRev) || (!userSamples.size && !samplesAside.size)) return;      // (a whole project carries no rev: it runs after every one that arrives, 447)
  sampOf = model; sampRev = model.rev;
  const refs = refsOf(model), zones = new Set(refs.filter((r) => r.zone).map((r) => r.t + ":" + r.slot)), want = new Map();     // (a ZONES' sounds are kept by their zone, not here)
  for (const r of refs) if (!r.zone && /^(page|proj):/.test(r.ref)) want.set(r.t + ":" + r.slot, r.ref);
  const markOf = (ref) => { const m = /-([0-9a-f]{8})\.[A-Za-z0-9]+$/.exec(ref); return m ? m[1] : ""; };
  // a place's own file: the name its reference asks for and, where the reference carries a mark, that mark (429)
  // the mark decides only where the page makes the same mark as the host: a file of two channels on an audio track the host folds to one before
  // it marks it (core/cmd.c, PAD_SAMPLE), so there the name alone decides, as before 429 (446)
  const markable = (k, q) => { const T = model.tracks[+k.split(":")[0]]; return !(q.ch === 2 && T && T.type === 3); };
  const named = (k, q) => want.has(k) && nameOf(want.get(k)) === nameOf(q.name) && (!markOf(want.get(k)) || !markable(k, q) || sampMark(q) === markOf(want.get(k)));
  for (const key of [...sampTold]) { const [t0, s0, ...nm] = key.split(":"), k0 = t0 + ":" + s0; if (userSamples.has(k0) || !want.has(k0) || nameOf(want.get(k0)) !== nm.join(":")) sampTold.delete(key); }      // (a place given its file, or named otherwise: a new case is said again, 434)
  // (a sound set aside from a place and still kept under another that names it, as an audio clip's is once the clip has gone to another track and back, is free for
  // the place it was set aside from, and for no other: 604)
  const keptBy = new Set([...userSamples].filter(([k, u]) => zones.has(k) || named(k, u)).map(([, u]) => asideKey(u))), elsewhere = new Set([...samplesAside].filter(([k]) => keptBy.has(k)).map(([, q]) => q));
  const free = [...samplesAside.values()];
  for (const [k, u] of userSamples) if (!zones.has(k) && !named(k, u)) free.push(u);
  let changed = false;
  for (const [k, ref] of want) {
    const u = userSamples.get(k), n = nameOf(ref);
    if (u && named(k, u)) continue;                     // its own file
    const mk = markOf(ref), hits = free.filter((q) => (!elsewhere.has(q) || q.t + ":" + q.slot === k) && nameOf(q.name) === n && (!mk || !markable(k, q) || sampMark(q) === mk));
    if (!hits.length) continue;
    const sounds = new Set(hits.map((q) => sampMark(q) || q));
    const [t, slot] = k.split(":").map(Number);
    if (sounds.size > 1) {                              // different sounds of one name: none by guess
      const key = k + ":" + n;
      if (!sampTold.has(key)) {
        sampTold.add(key);
        const words = "TWO DIFFERENT SOUNDS ARE NAMED " + n + ": " + placeWords(t, slot) + " HAS NO FILE KEPT HERE. LOAD IT AGAIN.";
        // a resync due (the page's own Cmd+Z in its own engine, padsResync): the words wait for it, said only if the place still has no file (434)
        if (!engine && resyncAt) setTimeout(() => { if (!userSamples.has(k) && sampTold.has(key)) say(words); }, Math.max(0, resyncAt - performance.now()) + 1200);
        else say(words);
      }
      if (u) { asideSet(u); userSamples.delete(k); changed = true; }      // (the wrong sound under it: set aside, 429)
      continue;
    }
    if (u) { asideSet(u); free.push(u); }      // (another name's file under it: set aside)
    userSamples.set(k, { ...hits[0], t, slot }); changed = true;
  }
  for (const [k, u] of [...userSamples]) if (!zones.has(k) && !named(k, u)) { asideSet(u); userSamples.delete(k); changed = true; }     // (named nowhere here: aside)
  for (const [k, q] of [...samplesAside]) { const u = userSamples.get(q.t + ":" + q.slot); if (u && asideKey(u) === k) samplesAside.delete(k); }      // (kept again under its place: no longer aside)
  if (changed) keepSamples();
}
setInterval(() => { if (KEEP && dirty && node && S && !drag) { dirty = false; node.port.postMessage({ save: "auto" }); } }, 2500);
function gotProject(bytes, why) {
  if (why === "auto") { kvSet("project", bytes); return; }
  if (why === "export" || why === "stems") { exportWav(bytes, why === "stems"); return; }
  if (why === "render") { renderLoop(bytes); return; }
  if (why === "bundle") { exportBundle(bytes); return; }
  if (why === "report") { saveReport(bytes); return; }
  hand(new Blob([bytes], { type: "application/json" }), "feverdream-project.json");
  say("SAVED AS FEVERDREAM-PROJECT.JSON, " + Math.round(bytes.length / 1024) + " KB. IT POINTS AT ITS SOUNDS. FILE > EXPORT WITH ITS SOUNDS PUTS THEM IN.");
}
// The project as one folder with every sound it plays inside it, zipped: something to give to another computer or
// to keep. A sound this page holds is written out; one the engine's host holds as a file is asked of the host.
async function exportBundle(bytes) {
  try {
    say("GATHERING THE PROJECT'S SOUNDS...");
    const song = fromSnapshot(utf8.decode(bytes)), got = new Map(), forProj = proj;
    for (const r of refsOf(song)) {
      const key = r.t + ":" + r.slot, mine = r.zone ? null : userSamples.get(key);
      if (r.zone && !engine) {                         // a ZONES' sound kept in this browser, under the name its zone gives it
        const z = await zoneData(r.ref);
        if (z) { const ch = z.ch === 2 ? 2 : 1, data = z.data.slice(0, z.n * ch); got.set(key, { file: fileFor(zName(r.ref), data), bytes: wavFloat(data, z.rate || 44100, ch) }); }
        continue;
      }
      if (mine && !missing(r.t, r.slot)) { const data = new Float32Array(mine.data); got.set(key, { file: fileFor(mine.name, data), bytes: wavFloat(data, 44100, mine.ch) }); continue; }
      if (!engine || (!r.zone && missing(r.t, r.slot))) continue;
      const res = await fetch("./sound/" + r.t + "/" + r.slot, { cache: "no-store" });
      if (res.ok) got.set(key, { file: r.ref.startsWith("proj:") ? r.ref.slice(5) : r.ref.replace(/^.*[\/\\]/, ""), bytes: new Uint8Array(await res.arrayBuffer()) });
    }
    if (forProj !== proj) return otherSaid("NOTHING WAS EXPORTED");      // (the sounds gathered last could be the other's)
    const name = (song.name || "feverdream-project").toLowerCase().replace(/[^a-z0-9-]+/g, "-").replace(/^-+|-+$/g, "") || "feverdream-project", b = bundle(bytes, got, name);
    hand(new Blob([b.zip], { type: "application/zip" }), name + ".zip");
    say("EXPORTED " + name.toUpperCase() + ".ZIP WITH " + b.kept + (b.kept === 1 ? " SOUND" : " SOUNDS") + " INSIDE, " + Math.round(b.zip.length / 1024) + " KB."
      + (b.lost.length ? " " + b.lost.length + " COULD NOT BE HAD AND " + (b.lost.length === 1 ? "IS" : "ARE") + " STILL ONLY POINTED AT: " + b.lost.map((r) => nameOf(r.ref)).join(", ").slice(0, 60) + "." : ""));
  } catch (err) { say("COULD NOT EXPORT: " + String(err.message || err).toUpperCase().slice(0, 60)); }
}
// the sounds of a bundle just opened, each into the places the project names it at
async function feedBundle(b) {
  const forProj = proj;
  let n = 0, bad = 0;
  for (const r of refsOf(b.model)) {
    const bytes = r.ref.startsWith("proj:") ? b.sounds.get(r.ref.slice(5)) : null;
    if (!bytes) continue;
    try {
      const s = await decodeSound(bytes.buffer.slice(bytes.byteOffset, bytes.byteOffset + bytes.byteLength), false, sndSecs(b.model.tracks[r.t]));
      if (forProj !== proj) return;                        // (another project was opened before its sounds were in)
      if (r.zone) { const q = { data: s.data, n: s.n, ch: s.ch }; zoneSnd.set(r.ref, q); if (KEEP) kvPut("zsnd:" + r.ref, q); }       // a ZONES' sound: kept by its name, as a zone's own is
      else putSound(r.t, r.slot, s.data, nameOf(r.ref), s.ch, true);
      n++;
    } catch { bad++; }
  }
  say("OPENED WITH " + n + (n === 1 ? " SOUND" : " SOUNDS") + " FROM ITS OWN FOLDER." + (bad ? " " + bad + " COULD NOT BE READ." : ""));
}
// Unused sounds, let go. The engine empties the places nothing plays and its host deletes the stored files nothing
// names; this page lets go of its own copies of them. A file the project only points at is never touched.
function cleanSounds() {
  const gone = unusedOf(model), stale = [...userSamples.values()].filter((q) => { const T = model.tracks[q.t]; return (T.type === 0 && !smpLike(T) && !wavesLike(T) && !(radioT(T) && poolOf(T)[q.slot])) || (T.type === 1 && q.slot > 0) || gone.some((r) => r.t === q.t && r.slot === q.slot); });
  send("w_clean");
  for (const q of stale) userSamples.delete(q.t + ":" + q.slot);
  samplesAside.clear();                                 // (the files set aside, which no place names: let go too, BETA-18-REVIEW-6 S7)
  keepSamples(); dirty = true;
  const n = Math.max(gone.length, stale.length);
  say(n ? n + (n === 1 ? " SOUND THAT NOTHING PLAYED WAS LET GO." : " SOUNDS THAT NOTHING PLAYED WERE LET GO.") + (engine ? " THEIR STORED FILES ARE DELETED FROM THE PROJECT'S FOLDER ON " + engineName() + "." : "")
    : "NOTHING TO CLEAN: EVERY SOUND THE PROJECT HOLDS IS PLAYED BY SOMETHING." + (engine ? " STORED FILES NOTHING NAMES WERE DELETED." : ""));
}
// Missing sounds, found again: sound files are chosen, and each goes into every place that misses a sound of its name.
async function findSounds(files) {
  const want = missingList(), forProj = proj;
  let n = 0;
  const left = new Set(want.map((r) => nameOf(r.ref)));
  for (const f of files) {
    const key = nameOf(f.name), places = want.filter((r) => nameOf(r.ref) === key);
    if (!places.length) continue;
    try { const s = await decodeSound(await f.arrayBuffer(), false, Math.max(...places.map((r) => sndSecs(model.tracks[r.t])))); if (forProj !== proj) return otherSaid(); for (const r of places) { putSound(r.t, r.slot, s.data, key, s.ch, true); n++; } left.delete(key); } catch {}
  }
  say(n ? "FOUND " + n + (n === 1 ? " SOUND." : " SOUNDS.") + (left.size ? " STILL MISSING: " + [...left].join(", ").slice(0, 70) + "." : " NOTHING IS MISSING NOW.")
    : want.length ? "NONE OF THOSE FILES HAS THE NAME OF A MISSING SOUND. MISSING: " + [...left].join(", ").slice(0, 70) + "." : "NOTHING IS MISSING.");
}
// ---------------------------------------------------------------- recording sound (docs/M0-AUDIT.md 29)
// Into the chosen clip of an audio track: the input, or what Feverdream itself plays. The engine does the recording
// (core/rec.c) and says how it stands thirty times a second (S.live[6..11]); this page asks it to begin and end,
// opens this computer's input when that is what is recorded, and keeps its own copy of the result.
let mic = null;
const recState = () => (S && S.live && S.live.length > 6 ? S.live[6] | 0 : 0);      // 0 nothing, 1 waiting for its bar, 2 recording, 3 ending at the bar, 4 and 5 being put away
const recOn = () => recState() >= 1 && recState() <= 3;
const recHere = (t, c) => recState() > 0 && (S.live[7] | 0) === t && (S.live[8] | 0) === c;
// onto an audio track's timeline (593): { t, at: the sixteenth it begins at, len: sixteenths so far, st }, or null
const recTl = () => (recState() > 0 && (S.live[8] | 0) < 0 ? { t: S.live[7] | 0, at: -1 - (S.live[8] | 0), len: S.live[9] * S.state[1] / 15, st: recState() } : null);
// Where a track's input comes from and when it is heard, as Live's Audio From and Monitor (docs/M0-AUDIT.md 126).
// An audio track records that input, with whatever other tracks are sent into it
const AF_WORD = ["EXT. IN", "EXT. IN L", "EXT. IN R", "RESAMPLING"], AF_SAY = ["THE INPUT", "THE INPUT'S LEFT", "THE INPUT'S RIGHT", "THE MIX"], MON_WORD = ["OFF", "IN", "AUTO"];
const afOf = (t) => (model && model.tracks[t] ? model.tracks[t].afrom | 0 : 0), monOf = (t) => (model && model.tracks[t] ? model.tracks[t].mon | 0 : 0);
const AF_NONE = 12;
const afWord = (t) => { const a = afOf(t); return a === AF_NONE ? "NO INPUT" : a < 4 ? AF_WORD[a] : (a - 3) + " " + trackName(a - 4); };
// where a track's sound and notes go: a bit a track, and the master unless it is taken away (docs/M0-AUDIT.md 136); a file from before names one track each
const outsOf = (k) => (k.outs !== undefined ? k.outs | 0 : (k.out | 0) ? 1 << ((k.out | 0) - 1) : 0);
const toMaster = (k) => (k.outs !== undefined ? !(k.nomst | 0) || !(k.outs | 0) : !(k.out | 0));
const evsOf = (k) => (k.evs !== undefined ? k.evs | 0 : (k.evto | 0) ? 1 << ((k.evto | 0) - 1) : 0);
const bitsOf = (m) => [0, 1, 2, 3, 4, 5, 6, 7].filter((i) => (m >> i) & 1);
const sentTo = (t) => (model ? model.tracks.map((k, i) => (i !== t && (outsOf(k) >> t) & 1 ? i : -1)).filter((i) => i >= 0) : []);
const recWords = (t) => {                               // what a recording into that track is made from, in words
  const a = afOf(t), s = sentTo(t).map((i) => trackName(i)).join(" AND "), own = a === AF_NONE ? "" : a >= 4 ? trackName(a - 4) : AF_SAY[a];
  return !s ? own || "NOTHING" : !own || (a <= 2 && monOf(t) === 0) ? s : own + " AND " + s;
};
const recNeedsMic = (t) => afOf(t) <= 2 && !(sentTo(t).length && monOf(t) === 0);
const recTip = () => recState() === 1 ? "Waiting for the next bar to record. Click to call it off" : recOn() ? "Recording sound " + (recTl() ? "onto the timeline of " : "into " + clipWord(S.live[7] | 0, S.live[8] | 0, "clip ") + " of ") + trackName(S.live[7] | 0) + ". Click to end it" + (S.state[0] > 0 ? " at the coming bar" : "")
  : "Record " + recWords(sel.t).toLowerCase() + (arrange ? " onto the timeline of " : " into clip " + (recSlotFor(sel.t) + 1) + " of ") + trackName(sel.t) + (S.state[0] > 0 ? ", from the next bar" : arrange ? ", from the playhead: it starts playing" : ", from now") + ". R";
// the session slot sound goes into: the chosen one; with a clip of the timeline's own chosen, the first that is empty
const recSlotFor = (t) => { if (sel.c < 16) return sel.c; for (let k = 0; k < 16; k++) if (!slotUsed(t, k)) return k; return 0; };
// Record arm for each track (docs/mockups/arm/NOTES.md). The chosen track is always armed; Shift and a click on another
// track's arm button arms it as well, or takes the arm off again, without choosing it. While Record is on every armed
// track writes into its own playing clip what is played on it and what reaches it from another track (ROUTES). The
// keys still play the chosen track only. An audio track is not armed as well yet. Kept with the project
const isArmed = (t) => t === sel.t || (tr(t).arm > 0 && tr(t).type !== 3);
const armTip = (t, name) => (isArmed(t) ? name + (t === sel.t ? " is chosen, so it is armed" : " is armed as well") + ": record writes to it" : name + " is not armed: record does not write to it")
  + (t === sel.t ? ". The chosen track is always armed" : ". Click to choose and arm it; Shift and click to arm it as well" + (tr(t).arm ? ", or take that off" : "") + (tr(t).type === 3 ? ". An audio track is not armed as well yet" : ""));
function armAsWell(t) {
  const T = tr(t), name = trackName(t);
  if (t === sel.t) return say(name + " IS THE CHOSEN TRACK, SO IT IS ALWAYS ARMED.");
  if (T.type === 3) return say(name + " IS AN AUDIO TRACK: IT IS NOT ARMED AS WELL YET. IT RECORDS SOUND WHILE IT IS THE CHOSEN TRACK.");
  const on = !T.arm;
  send("w_arm", t, on ? 1 : 0);
  say(on ? name + " IS ARMED AS WELL: RECORD WRITES TO IT." : name + " IS NO LONGER ARMED.");
}
// the armed tracks that play no clip: Record writes nothing into them, said once as Record goes on
function recNoClip() {
  const none = [0, 1, 2, 3, 4, 5, 6, 7].filter((t) => isArmed(t) && tr(t).type !== 3 && tr(t).clip < 0 && tr(t).queued < 0).map(trackName);
  if (!none.length) return "";
  const list = none.length === 1 ? none[0] : none.slice(0, -1).join(", ") + " AND " + none[none.length - 1];
  return "RECORD IS ON. " + list + (none.length === 1 ? " PLAYS NO CLIP, SO IT WRITES NOTHING." : " PLAY NO CLIP, SO THEY WRITE NOTHING.");
}
function recPress() {                                   // the record button: sound on an audio track, the keys' notes on any other
  if (S && !recOn() && recNotesPress()) return;        // notes onto the timeline, in the arranger (742)
  if (S && tr(sel.t).type === 3 || recOn()) audioRec();
  else {
    const on = !((S.state[8] & 2) > 0);
    send("w_rec", on ? 1 : 0);
    const w = on ? recNoClip() : "";
    if (w) say(w);
  }
}
// this computer's input, opened when a recording of it begins and let go when it ends: the browser asks the first time
async function micOpen() {
  if (mic) return true;
  if (!ac || !navigator.mediaDevices || !navigator.mediaDevices.getUserMedia) { say("THIS BROWSER GIVES A PAGE NO INPUT. THE MIX CAN STILL BE RECORDED."); return false; }
  try {
    say("THE BROWSER IS ASKING WHETHER THIS PAGE MAY HEAR THE INPUT.");
    soundIs("play-and-record");
    const stream = await navigator.mediaDevices.getUserMedia({ audio: { echoCancellation: false, noiseSuppression: false, autoGainControl: false } });
    const src = ac.createMediaStreamSource(stream), set = stream.getAudioTracks()[0] && stream.getAudioTracks()[0].getSettings ? stream.getAudioTracks()[0].getSettings() : {};
    src.connect(node);                                  // into the engine only: it is not played back out
    // how late the input is against what is heard: the way out, the way in, and the block being made. The browser's own figures; nobody has measured them here
    mic = { stream, src, late: Math.max(0, Math.min(22050, Math.round(((ac.outputLatency || 0) + (ac.baseLatency || 0) + (set.latency || 0)) * 44100))) };
    return true;
  } catch { soundIs("playback"); say("THE INPUT WAS NOT ALLOWED, OR THERE IS NONE. NOTHING IS RECORDED."); return false; }
}
function micClose() {
  if (!mic) return;
  try { mic.src.disconnect(); for (const k of mic.stream.getTracks()) k.stop(); } catch {}
  mic = null; soundIs("playback");
}
async function audioRec() {
  const st = recState(), t = sel.t, tl = arrange && !(showMaster && strip >= 0), c = tl ? -1 : recSlotFor(sel.t), playing = S.state[0] > 0;      // (the arranger shown: onto the timeline, 593)
  if (st >= 1 && st <= 3) {
    const on = recTl();
    send("w_audiorec", S.live[7] | 0, on ? -1 : S.live[8] | 0, 0);
    if (on && st !== 1) return say(st === 3 ? "THE RECORDING ENDS AT THE COMING BAR." : playing ? "THE RECORDING ENDS AT THE COMING BAR. STOP ENDS IT AT ONCE." : "THE RECORDING HAS ENDED.");
    return say(st === 1 ? "NOT RECORDING AFTER ALL." : proj.recSeen && proj.recSeen.pad >= 0 ? "THE RECORDING HAS ENDED." : playing ? "THE RECORDING ENDS AT THE COMING BAR, AND ITS CLIP PLAYS ON." : "THE RECORDING HAS ENDED.");
  }
  if (st >= 4) return say("THE LAST RECORDING IS STILL BEING PUT AWAY. TRY AGAIN IN A MOMENT.");
  if (tr(t).type !== 3) return say(trackName(t) + " IS NOT AN AUDIO TRACK. SOUND IS RECORDED INTO AN AUDIO TRACK'S CLIP.");
  const forProj = proj, from = 4, needs = recNeedsMic(t);            // what comes into the track: its Audio From, and what is sent to it
  let late = 0;
  if (needs && !engine) {                            // the input is this computer's
    if (!(await micOpen())) return;
    if (forProj !== proj) return otherSaid("NOTHING IS BEING RECORDED");
    late = mic.late;
  }
  send("w_audiorec", t, c, 1, from, late);
  if (tl) return say("RECORDING " + recWords(t) + " ONTO THE TIMELINE OF " + trackName(t) + (playing ? " FROM THE NEXT BAR" : " FROM THE PLAYHEAD") + ". PRESS RECORD AGAIN TO END AT A BAR" + (S.state[11] > 0 ? ", OR THE LOOP'S END ENDS IT." : ".")
    + (needs && engine ? " THE INPUT IS " + engineName() + "'S OWN." : ""));
  say("RECORDING " + recWords(t) + " INTO CLIP " + (c + 1) + " OF " + trackName(t) + (playing ? " FROM THE NEXT BAR. PRESS RECORD AGAIN TO END AT A BAR." : ". PRESS RECORD AGAIN TO END.")
    + (needs && engine ? " THE INPUT IS " + engineName() + "'S OWN." : ""));
}
// A new clip, recorded (docs/M0-AUDIT.md 51; the engine's since docs/PAGE-CLIPS-SPEC.md 3, docs/M0-AUDIT.md 365). An armed track's empty slots
// carry a record button, as Live's do. On an audio track it begins the recording of sound that the record button begins, into that slot. On any
// other the engine makes the clip (REC_CLIP): named as a new clip is, launched, Record on; what is played is written into it, and it grows a
// bar at a time, one bar always ready ahead of the playhead. Its button then ends the recording at the coming bar line (RECORD 2), the clip the
// whole bars recorded, playing on. Whether a slot is being recorded into is the engine's (recSlot), whoever began it: the transport's Record,
// the Move's, a page loaded again. recNews is only this page's memory of the ones it began, for its words at the end of each: each end is said
// when the engine shows it, by what the engine shows of that slot, never by the page's own guess (BETA-18-REVIEW-6 S6)
const recBits = (t) => (t >= 0 && S && S.state ? S.state[16 + t * 20 + 6] | 0 : 0);
const recSlot = (t, k) => { const b = recBits(t); return (b >> 2 & 1 && (b >> 4) - 1 === k) || (t >= 0 && tr(t).type === 3 && recHere(t, k) && recOn()); };
// An edit of a clip being recorded into (REC_CLIP's, or an audio track's sound: recSlot) is not sent: the engine would refuse it (docs/M0-AUDIT.md 461).
// One guard where every command passes (send1, by the command's kind and its clip, js/cmds.js busyClip): the press, the key or the drag in hand
// ends there, said once a gesture in the page's own words; the words its caller would say after are held back for the rest of that task, and a
// drag's at its release, so no success is said (BETA-18-REVIEW-6, the design session's rule, 474)
let busyNow = false, busyGest = -1, busyAt = { t: -1, c: -1, ms: 0 };
function busyHush() { if (!busyNow) { busyNow = true; queueMicrotask(() => { busyNow = false; }); } }
function recBusy(t, c) {
  busyHush();
  if (drag) { drag.busy = true; drag.dead = true; }     // (no move of it goes on; let go, it is no click and no drop)
  const ms = performance.now();
  if (gest.id() === busyGest || (keyRep && busyAt.t === t && busyAt.c === c && ms - busyAt.ms < 1000)) return;      // (a key held: its repeats are gestures of their own, said at most once a second)
  busyGest = gest.id(); busyAt = { t, c, ms };
  sayNow(clipName(t, c).toUpperCase() + " OF " + trackName(t) + " IS BEING RECORDED: IT IS EDITED WHEN THE RECORDING ENDS.");
}
const recWaits = (t, k) => (t >= 0 && tr(t).type === 3 ? recHere(t, k) && recState() === 3 : !!(recBits(t) >> 3 & 1));      // its end waits for the bar line
function recordClip(t, k) {
  const T = tr(t);
  select(t, k);
  if (T.type === 3) return audioRec();
  if (S.seq[t] === 2) return say(trackName(t) + " IS PLAYED BY TUMBLE, WHICH HAS NO STEPS TO RECORD INTO. SWAP ITS SEQUENCER FOR STEP" + (T.type === 2 ? " OR LANES" : "") + " FIRST.");
  proj.recNews = proj.recNews.filter((q) => q.t !== t || q.c !== k).concat([{ t, c: k, seen: false, step: -1, at: performance.now(), live: false }]);     // (one already recording, on this track or another, ends when the engine ends it, and is said then)
  send("w_recclip", t, k);
  say("RECORDING A NEW CLIP IN SLOT " + (k + 1) + " OF " + trackName(t) + (S.state[0] > 0 ? ", FROM THE NEXT BAR" : "") + ". PLAY: IT GROWS A BAR AT A TIME. CLICK ITS BUTTON, OR RECORD, TO END.");
}
// a recording slot's button: a note clip's ends at the coming bar line (the engine's), an audio clip's as the record button ends it
function recordStop(t, k) {
  if (tr(t).type === 3) return audioRec();
  if (recWaits(t, k)) return say("THE RECORDING ALREADY ENDS AT THE COMING BAR.");
  send("w_rec", 2);
  say(S.state[0] > 0 ? "THE RECORDING ENDS AT THE COMING BAR, AND ITS CLIP PLAYS ON." : "THE RECORDING HAS ENDED.");
}
function recordEnd(q, why) {                            // one this page began has ended, by whatever ended it: what it came to, in words
  const cl = clipOf(model, q.t, q.c), bars = Math.max(1, Math.floor(Math.max(0, q.step) / 16) + 1), n = cl.notes.length;
  return (!q.seen ? "THE RECORDING IN SLOT " + (q.c + 1) + " OF " + trackName(q.t) + " NEVER BEGAN." : n ? "RECORDED " + bars + (bars === 1 ? " BAR" : " BARS") + ", " + n + (n === 1 ? " NOTE" : " NOTES") + ", INTO CLIP " + (q.c + 1) + " OF " + trackName(q.t) + (why ? ". " + why : ". IT PLAYS ON.")
    : "NOTHING WAS PLAYED: CLIP " + (q.c + 1) + " OF " + trackName(q.t) + " IS KEPT, " + bars + (bars === 1 ? " BAR" : " BARS") + " OF SILENCE" + (why ? ". " + why : ". IT PLAYS ON. DELETE IT IF IT IS NOT WANTED."));
}
// notes played while Record was on that found no room for a clip of their track's own (S.state 8's bits 20 to 22 count such takes; 617): said once each. (Another
// engine's count is its own: taken as it is.) Why the last one was is on number 15, bits 12 and 13, over the key's notes, of the same message (691): 0 no room, or an
// older engine that does not say; two lost between two looks, the last one's; 3 the session written into a row of the timeline that is full (813)
const REC_LOST = ["THIS TRACK HAS NO ROOM FOR ANOTHER CLIP OF ITS OWN.", "THIS TRACK WENT TO ITS SESSION.", "THE LOOP NO LONGER REACHES THAT BAR.", "A TRACK HAS 64 ITEMS."];
const recLostSeen = { of: undefined, n: 0 };
function recLostWatch() {
  const n = (S.state[8] >> 20) & 7, told = recLostSeen.of === engine && recLostSeen.n === n, same = recLostSeen.of === engine;
  if (told) return;
  recLostSeen.of = engine; recLostSeen.n = n;
  if (same) say("NOT RECORDED: " + (REC_LOST[(S.state[15] >> 12) & 3] || REC_LOST[0]));
}
function newWatch() {                                   // each look at what the engine is doing: the bars reached, and the end of each this page began
  if (!proj.recNews.length || !model) return;
  const playing = S.state[0] > 0, ended = [];
  proj.recNews = proj.recNews.filter((q) => {
    const T = tr(q.t), on = T.clip === q.c;
    if (on && playing && T.step >= 0) { q.seen = true; q.step = Math.max(q.step, T.step); }
    if (recSlot(q.t, q.c)) { q.live = true; return true; }
    if (!q.live && performance.now() - q.at < 1500) return true;      // (the engine has not answered yet)
    ended.push(recordEnd(q, !playing ? "THE CLOCK STOPPED." : !on ? "ANOTHER CLIP PLAYS NOW." : ""));
    return false;
  });
  if (ended.length) say(ended.join(" "));               // (two ended in one look: both said)
}
// What the engine says of its recorder, looked at each time it says it: a recording that has ended is told, the input
// let go, and with the engine in this page its sound fetched, since nothing else holds it
// one onto the timeline has ended: its clips are looked for where it began, as soon as this page's copy has them
function recLanded() {
  const q = proj.recLand; if (!q) return;
  const its = arrParse()[q.t].filter((i) => i.own && i.at >= q.at).sort((a, b) => a.at - b.at), it = its[0], au = it && it.at === q.at ? clipOf(model, q.t, it.clip).au : null;
  if (!au || q.had.has(it.clip + ":" + au[0])) { if (performance.now() > q.until) { proj.recLand = null; say("NOTHING WAS RECORDED."); } return; }
  proj.recLand = null;
  let end = it.at; for (const i of its) { const a = clipOf(model, q.t, i.clip).au; if (i.at === end && a && a[0] === au[0]) end += i.len; }      // (a long one is several clips, one after another)
  if (arrange && sel.t === q.t) arrShow(q.t, it);
  auUsed(q.t, it.clip);
  const n = end - it.at;
  say("RECORDED " + (n % 16 ? n + (n === 1 ? " SIXTEENTH" : " SIXTEENTHS") : n / 16 + (n === 16 ? " BAR" : " BARS")) + " ONTO THE TIMELINE OF " + trackName(q.t) + ", AT " + posWords(it.at).toUpperCase() + (engine ? ". IT IS STORED IN THE PROJECT'S FOLDER ON " + engineName() + "." : ". UNDO TAKES IT OUT AGAIN."));
  dirty = true;
  if (!engine) node.port.postMessage({ sound: { t: q.t, slot: au[0] - 1 } });
}
const fitWhenKnown = (t, c) => { proj.pendingFit = { t, c, until: now + 2000 }; };      // the clip made as long as its sound, once the engine has said how long that is
function recWatch() {
  const st = recState(), tl = recTl();
  if (tl && st <= 3) proj.recSeen = { tl: true, t: tl.t, at: tl.at, had: proj.recSeen && proj.recSeen.tl ? proj.recSeen.had : new Set((arrParse()[tl.t] || []).filter((i) => i.own).map((i) => i.clip + ":" + ((clipOf(model, tl.t, i.clip).au || [0])[0]))) };
  if (st === 0 && proj.recSeen && proj.recSeen.tl) { proj.recLand = { t: proj.recSeen.t, at: proj.recSeen.at, had: proj.recSeen.had, until: performance.now() + 2500 }; proj.recSeen = null; if (mic && !(model && model.tracks.some((k) => k.ain))) micClose(); }
  if (proj.recLand) recLanded();
  if (tl || (proj.recSeen && proj.recSeen.tl)) return;
  if (st >= 1 && st <= 3 && !proj.recSeen) { const t = S.live[7] | 0, c = S.live[8] | 0; proj.recSeen = { t, c, was: JSON.stringify(clipOf(model, t, c).au || null), pad: padRecTake(t) }; }
  if (st === 0 && mic && !(model && model.tracks.some((k) => k.ain))) micClose();     // unless a track is hearing it
  if (st !== 0 || !proj.recSeen) return;
  const { t, c, was } = proj.recSeen, q = clipOf(model, t, c), au = q.au, rpad = proj.recSeen.pad;
  proj.recSeen = null;
  if (rpad >= 0) {                                      // into a kit's pad: the pad holds it now, and with the engine in this page its sound is fetched
    say("RECORDED INTO PAD " + (rpad + 1) + " OF " + trackName(t) + (engine ? ". IT IS STORED IN THE PROJECT'S FOLDER ON " + engineName() + "." : ". EDIT > UNDO BRINGS BACK WHAT THE PAD HELD."));
    dirty = true; resyncSoon();
    if (!engine) node.port.postMessage({ sound: { t, slot: rpad } });
    return;
  }
  if (!au || JSON.stringify(au) === was) return say("NOTHING WAS RECORDED.");
  const bars = q.len / 16;
  say("RECORDED " + (bars >= 1 && Number.isInteger(bars) ? bars + (bars === 1 ? " BAR" : " BARS") : q.len + (q.len === 1 ? " STEP" : " STEPS")) + " INTO " + clipWord(t, c) + " OF " + trackName(t)
    + (engine ? ". IT IS STORED IN THE PROJECT'S FOLDER ON " + engineName() + "." : ". EDIT > UNDO TAKES IT OUT AGAIN."));
  dirty = true;
  if (!engine) node.port.postMessage({ sound: { t, slot: au[0] - 1 } });
}
function gotSound(q) {
  if (!q.data || q.data.length < 2 || !model) return;
  const kd = !model.tracks[q.t].devices ? null : smpLike(model.tracks[q.t]) ? find(model.tracks[q.t].devices, "src") : model.tracks[q.t].devices.find((d) => (d.role === "pad" || d.role === "layer") && d.at === q.slot), ref = (model.tracks[q.t].sounds || [])[q.slot] || (kd && kd.path) || "";      // (a kit's pad, baked: its device names the sound)
  keepFile(q.t, q.slot, { t: q.t, slot: q.slot, name: nameOf(ref) || "REC", data: q.data, ch: q.ch === 2 ? 2 : 1 });
  keepSamples(); dirty = true;
}
