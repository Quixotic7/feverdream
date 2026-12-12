// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// FEVER DREAM, SCOPE's eighth kind (docs/M0-AUDIT.md 165): the owner's visualizer. It is his file as he made it
// (web/fever/dream.html: its four ways of drawing, its scenes, its paintings), run out of sight in a frame of its own
// and driven from here, so a newer file of his goes in by replacing that one. Nothing of it is rewritten. What this
// does to it, once it has loaded:
//   - its own loop is stopped; a frame is asked for each time SCOPE draws
//   - its own inputs (demo, microphone, file, MIDI port) are left alone; its analyser is one of ours, so its own code
//     reads the track's sound in three bands and the wave itself, and the track's notes come as its MIDI
//   - its controls are set from SCOPE's: SPEED, REACT (its SENSITIVITY), MADNESS, EVOLVE, ART (its STYLE), PALETTE
//   - its scenes are chosen by SCOPE's SCENE (docs/M0-AUDIT.md 166), through its own three functions: AUTO is its
//     AUTO, a scene by name is a click on that scene in its bank (which, as there, ends AUTO), NEXT is its own next
//   - its picture is made at the size it is shown at, and copied from its canvas
// It is loaded when a FEVER DREAM is first shown and let go a minute after the last one was.
const SRC = "fever/dream.html", NEED = ["frame", "getLevels", "pulse", "readControls", "midiMessage"];
export const FEVER_ARTS = ["oneiric", "hybrid", "cinema", "procedural"], FEVER_PALS = ["amber", "mono", "gold", "green", "bone", "red"];
let el = null, api = null, state = "off", why = "", used = 0, timer = 0;

// Run inside the frame, at its top level, so it sees the file's own names. -> what the page calls
function adapter() {
  /* eslint-disable no-undef */
  window.requestAnimationFrame = () => 0;                // its own loop ends here; step() below is the only clock
  const fd = { b: 0, m: 0, h: 0, w: null }, st = 44100 / 2048;
  mode = "feverdream";                                   // (not "demo": getLevels reads the analyser)
  ctxA = { sampleRate: 44100, state: "running", resume() {} };
  freq = new Uint8Array(1024); wave = new Float32Array(2048);
  analyser = { fftSize: 2048, frequencyBinCount: 1024,
    getByteFrequencyData(a) { for (let i = 0; i < a.length; i++) { const f = i * st; a[i] = 255 * (f <= 180 ? fd.b : f <= 2400 ? fd.m : fd.h); } },
    getFloatTimeDomainData(a) { if (!fd.w) { a.fill(0); return; } const n = fd.w.length; for (let i = 0; i < a.length; i++) a[i] = fd.w[Math.min(n - 1, (i * n / a.length) | 0)]; } };
  const set = (id, v) => { const e = document.getElementById(id); if (!e || String(e.value) === String(v)) return false; e.value = v; return true; };
  let count = -1, held = -1, sc = -1, nx = -1;
  const scenic = typeof nextScene === "function" && typeof manual === "function" && typeof toggleAuto === "function";
  return {
    canvas: screen,
    scene: () => (typeof current === "number" && typeof scenes !== "undefined" && scenes[current] ? String(scenes[current][0]) : ""),
    ready: () => typeof oneiric === "undefined" || !oneiric || !!oneiric.ready,
    step(f) {
      if (displayW !== f.w || displayH !== f.h) {        // (as its own setResolution, at any size)
        displayW = f.w; displayH = f.h; screen.width = f.w; screen.height = f.h; displayImage = ctx.createImageData(f.w, f.h);
        renderBuf = new Float32Array(f.w * f.h); previousBuf = null; sceneCache = null;
      }
      let ch = set("sens", f.sens);
      ch = set("chaos", f.chaos) || ch; ch = set("speed", f.speed) || ch; ch = set("evolve", f.evolve) || ch; ch = set("palette", f.palette) || ch;
      if (set("style", f.style)) activeEngine = "";
      if (ch) readControls();
      bpm = f.bpm;
      if (f.beats >= 0) { if (f.beats < beatPos - 1) { lastShiftBeat = f.beats; lastBeat = -1; } beatPos = f.beats; }     // the song's own place while it plays
      paused = !!f.frozen;
      if (scenic) {                                      // SCENE: 0 AUTO, 1 NEXT, 2.. a scene of its bank; next: how often NEXT has been told (-1 not known)
        if (f.next >= 0) { if (nx >= 0 && f.next !== nx) nextScene(); nx = f.next; }
        if (f.scene !== sc) { if (f.scene >= 2) manual(f.scene - 2); else if (!auto) toggleAuto(true); sc = f.scene; }
      }
      fd.b = f.bass; fd.m = f.mid; fd.h = f.high; fd.w = f.wave;
      if (f.notes) {                                     // the track's notes, as MIDI: the newest one, and its letting go
        if (count >= 0 && f.count !== count) { if (held >= 0) midiMessage({ data: [0x80, held, 0] }); midiMessage({ data: [0x90, f.pitch, f.vel] }); held = f.pitch; }
        else if (held >= 0 && !f.held) { midiMessage({ data: [0x80, held, 0] }); held = -1; }
        count = f.count;
      } else { if (held >= 0) midiMessage({ data: [0x80, held, 0] }); held = -1; count = f.count; }
      frame(performance.now());
      return screen;
    },
  };
}

function drop() { if (el) el.remove(); el = null; api = null; last = null; owner = ""; state = "off"; clearInterval(timer); timer = 0; }
function load() {
  state = "loading"; why = "";
  el = document.createElement("iframe");
  el.setAttribute("aria-hidden", "true"); el.tabIndex = -1;
  el.style.cssText = "position:fixed;left:-4000px;top:0;width:900px;height:600px;border:0;visibility:hidden;pointer-events:none";
  el.onload = () => {
    try {
      const w = el.contentWindow;
      for (const n of NEED) if (typeof w[n] !== "function") throw Error("THE FILE HAS NO " + n.toUpperCase());
      api = w.eval("(" + adapter.toString() + ")()");
      state = "ready";
    } catch (e) { why = String(e.message || e).toUpperCase().slice(0, 60); state = "failed"; console.warn("FEVER DREAM", e); }
  };
  el.onerror = () => { state = "failed"; why = "THE FILE DID NOT LOAD"; };
  el.src = SRC;
  document.body.appendChild(el);
  timer = setInterval(() => { if (performance.now() - used > 60000) drop(); }, 10000);
}

// what it is doing, for the picture's own words: "off", "loading", "ready", "failed" (and why)
export const feverState = () => ({ state, why });
// There is one of it. It is asked for once for every FEVER DREAM picture in view, each page frame (feverTick marks the
// frames): the same device's picture twice when its large view is open, or two devices' at once. So it moves one step
// a frame, for one device (the first that asked, for as long as it keeps asking), at the largest size that device is
// shown at; every other picture in that frame is that one, drawn at its own size. Two FEVER DREAMs in view are one dream
let tick = 0, stepped = -1, owner = "", ownerAt = 0, last = null;
const sizes = new Map();                                // the owner's sizes in view: "w,h" -> when last asked for
export function feverTick() { tick++; }
// One frame of it for the picture of device key, w by h, from what moves it (f, see step above). -> its canvas (which
// may be of another size than asked: it is drawn to fit), or null while there is none yet
export function feverFrame(key, w, h, f) {
  const now = performance.now();
  used = now;
  if (state === "off") load();
  if (state !== "ready") return null;
  if (key !== owner && now - ownerAt < 400) return last;
  if (key !== owner) sizes.clear();
  owner = key; ownerAt = now; sizes.set(w + "," + h, now);
  if (stepped === tick) return last;
  stepped = tick;
  let bw = w, bh = h;
  for (const [k, at] of sizes) { if (now - at > 400) { sizes.delete(k); continue; } const [sw, sh] = k.split(",").map(Number); if (sw * sh > bw * bh) { bw = sw; bh = sh; } }
  try { last = api.step({ ...f, w: bw, h: bh }); } catch (e) { why = String(e.message || e).toUpperCase().slice(0, 60); state = "failed"; last = null; console.warn("FEVER DREAM", e); }
  return last;
}
export const feverReady = () => state === "ready" && api.ready();
// the scene it is in now, by the file's own name ("" while there is none)
export const feverScene = () => { try { return state === "ready" ? api.scene() : ""; } catch { return ""; } };
