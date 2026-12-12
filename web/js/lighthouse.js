// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// LIGHTHOUSE, SCOPE's ninth kind (docs/M0-AUDIT.md 169). A film of the owner's, made with his Dreamloop: a journey
// down a tunnel of pictures that become one another, in two tones, 512 by 272. It is not played back: it is travelled
// and lit, and it stays two tones whatever is done to it, because the film is kept grey (web/film/NAME.mp4, by
// tools/film_bake.py, with the look he chose baked in) and dithered here, last, as his own export dithers it.
//   - the journey: forward by itself at SPEED; what FOLLOWS hears pushes it faster, by REACT, and a hit sends it
//     forward in a rush. The film's last frame is joined to its first
//   - the lamp (LIGHT, SCOPE's SHAPE): BEAM, two beams turning about the middle, once every two bars; RINGS, a ring
//     of light sent out by each hit; STORM, dark, each hit lightning, a hard one turning ink and paper about
//   - MADNESS bends it: a hit pulls the picture nearer, it breathes, it ripples outward, and past two thirds it
//     folds into its own mirror every other two bars
//   - its two tones are a PALETTE's pair, and it glides from one pair to the next (EVOLVE: how fast) when PALETTE is
//     changed, by hand or by a step's lock; FADE goes through them all by itself, from each pair to the next in 1, 2, 4, 8
//     or 16 bars
// The Move draws the same from its own small copy of the film (core/lhouse.c). The film is fetched when a LIGHTHOUSE
// is first shown, and let go a minute after the last one was. It is shown by seeking, never played: where it is in
// the film is this file's to say, frame by frame.
export const LIGHT_FILMS = ["tunnel-white"];
// the pairs: ink, paper. MONO is the film's own, from his look
const PAIRS = [[[255, 168, 40], [20, 12, 5]], [[230, 233, 236], [12, 15, 21]], [[244, 208, 96], [22, 17, 6]], [[112, 236, 124], [6, 19, 10]], [[226, 214, 186], [25, 21, 18]], [[242, 72, 60], [22, 6, 8]]];
const FPS = 12, BAY = [0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5], RINGS = 4;
let vid = null, url = "", state = "off", why = "", used = 0, timer = 0, film = -1, frames = 0, shown = -1;
let L = null;

function drop() {
  if (vid) { vid.removeAttribute("src"); try { vid.load(); } catch { /* it is going anyway */ } }
  if (url) URL.revokeObjectURL(url);
  vid = null; url = ""; state = "off"; film = -1; frames = 0; shown = -1; owner = ""; faces.clear(); clearInterval(timer); timer = 0;
}
function load(i) {
  drop();
  state = "loading"; why = ""; film = i;
  const el = document.createElement("video");
  el.muted = true; el.playsInline = true; el.preload = "auto"; el.setAttribute("playsinline", ""); el.setAttribute("muted", "");
  // (the whole file first, as one piece: a server that cannot give a part of a file, as the Move's, is no trouble then)
  fetch("film/" + LIGHT_FILMS[i] + ".mp4").then((r) => { if (!r.ok) throw Error("THE FILM IS NOT THERE"); return r.blob(); }).then((b) => {
    if (film !== i || state !== "loading") return;
    url = URL.createObjectURL(new Blob([b], { type: "video/mp4" }));     // (named a film whatever the server called it)
    el.onloadeddata = () => { if (vid !== el) return; frames = Math.max(2, Math.round(el.duration * FPS)); state = "ready"; };
    // (an iPhone or iPad gives a film's frames to a picture only once it has been started: started and stopped at once, silent)
    if (/iP(hone|ad|od)/.test(navigator.userAgent) || (navigator.maxTouchPoints > 1 && /Mac/.test(navigator.platform || ""))) el.onloadedmetadata = () => { const p = el.play(); if (p && p.then) p.then(() => el.pause()).catch(() => {}); };
    el.onerror = () => { if (vid !== el) return; state = "failed"; why = "THE FILM CANNOT BE SHOWN HERE"; };
    vid = el; el.src = url; el.load();
  }).catch((e) => { if (film !== i) return; state = "failed"; why = String(e.message || e).toUpperCase().slice(0, 60); console.warn("LIGHTHOUSE", e); });
  timer = setInterval(() => { if (performance.now() - used > 60000) drop(); }, 10000);
}
export const lightState = () => ({ state, why, frame: shown, frames });

const clamp01 = (x) => (x < 0 ? 0 : x > 1 ? 1 : x), smooth = (x) => { x = clamp01(x); return x * x * (3 - 2 * x); };
function begin(key, f) {
  L = { key, pos: 0, t: 0, avg: 0, last: 0, env: 0, quiet: 0, bars: 0, punch: 0, flash: 0, turn: 0, inv: 0, ring: new Float32Array(RINGS).fill(-1), rings: new Float32Array(RINGS), own: 1.5, notes: f.count, at: performance.now(),
    rng: (0x11687 + key.length * 2654435761) >>> 0, ink: null, paper: null, hits: 0 };
}
const rnd = () => { L.rng = (Math.imul(L.rng, 1664525) + 1013904223) >>> 0; return (L.rng >>> 8) / 16777216; };
function hit(s, light) {
  L.punch = Math.max(L.punch, s); L.quiet = 0; L.hits++;
  if (light === 2) { L.flash = Math.max(L.flash, s); if (s > 0.8) L.inv = 0.07; }
  let at = 0;
  for (let i = 1; i < RINGS; i++) if (L.ring[i] < 0 || (L.ring[at] >= 0 && L.ring[i] > L.ring[at])) at = i;
  L.ring[at] = 0; L.rings[at] = 0.45 + 0.55 * s;
}
// It is moved on once a page frame (as core/lhouse.c's is, with the colours the Move's screen has not). f: what moves it
function advance(key, f) {
  const now = performance.now();
  if (!L || L.key !== key) begin(key, f);
  let dt = Math.max(0, Math.min(0.1, (now - L.at) / 1000));
  L.at = now;
  if (f.frozen) dt = 0;
  const light = Math.max(0, Math.min(2, f.light | 0)), speed = clamp01(f.speed), react = clamp01(f.react), mad = clamp01(f.mad), fol = f.follows | 0;
  if (f.count !== L.notes) { L.notes = f.count; if (fol === 3 && dt > 0) { L.env = clamp01(f.vel / 127); hit(0.4 + 0.6 * L.env, light); } }
  L.env = f.held && L.env > 0.35 ? L.env + (0.35 - L.env) * (1 - Math.exp(-dt * 4)) : L.env * Math.exp(-dt * 4);
  const drive = fol === 3 ? L.env : fol === 1 ? clamp01((f.bass - 0.25) * 1.6) : fol === 2 ? clamp01((f.high - 0.2) * 1.8) : clamp01(f.level);
  if (dt > 0) {
    if (fol !== 3 && drive - L.avg > 0.1 && drive > L.last + 0.03 && L.quiet > 0.09) hit(clamp01((drive - L.avg) * 3), light);
    L.avg += (drive - L.avg) * (1 - Math.exp(-dt * 1.5)); L.last = drive; L.quiet += dt;
    L.own -= dt;
    if (L.quiet > 2.5 && L.own <= 0) { const q = L.quiet; hit(0.35 + 0.3 * rnd(), light); L.punch *= 0.3; L.quiet = q; L.own = light === 2 ? 2 + 3.5 * rnd() : 2.4; }
    L.t += dt;
    L.pos += dt * FPS * (speed * 2.5 + react * (drive * 2.5 + L.punch * 4));
    L.pos -= Math.floor(L.pos / frames) * frames;
    L.punch *= Math.exp(-dt * 5); L.flash *= Math.exp(-dt * 7) * (0.8 + 0.2 * rnd()); L.inv -= dt;
    L.turn += dt * (0.25 + 0.9 * speed);
    for (let i = 0; i < RINGS; i++) if (L.ring[i] >= 0 && (L.ring[i] += dt * (0.45 + 0.9 * speed)) > 1.25) L.ring[i] = -1;
  }
  // the film's frame: asked for by seeking; what is drawn is the newest one it has come to
  const want = Math.floor(L.pos) % frames;
  if (!vid.seeking && want !== shown) { shown = want; try { vid.currentTime = (want + 0.5) / FPS; } catch { /* the next frame asks again */ } }
  // the two tones: PALETTE's pair, glided to
  // (FADE: by itself, from each pair to the next in f.fadeBars bars, evenly, by the song's place while it plays and at
  // its tempo while it stands)
  const beat = f.beats;
  let pair;
  if (f.fadeBars > 0) {
    if (beat < 0 && dt > 0) L.bars += dt * Math.max(20, f.bpm || 120) / 240;
    const ph = (beat >= 0 ? beat / 4 : L.bars) / f.fadeBars, at = Math.floor(ph), fr = ph - at, a = PAIRS[((at % 6) + 6) % 6], b = PAIRS[(((at + 1) % 6) + 6) % 6];
    pair = [a[0].map((x, i) => x + (b[0][i] - x) * fr), a[1].map((x, i) => x + (b[1][i] - x) * fr)];
  } else pair = PAIRS[Math.max(0, Math.min(5, f.pal | 0))];
  if (!L.ink) { L.ink = pair[0].slice(); L.paper = pair[1].slice(); }
  const kc = 1 - Math.exp(-dt * (f.fadeBars > 0 ? 3.5 : 0.5 + 3 * clamp01(f.evolve / 2)));     // (to a pair chosen: at EVOLVE's speed. Into a fade: soon)
  for (let i = 0; i < 3; i++) { L.ink[i] += (pair[0][i] - L.ink[i]) * kc; L.paper[i] += (pair[1][i] - L.paper[i]) * kc; }
  // what a picture of it is drawn from, at whatever size
  L.d = { light, an: beat >= 0 ? beat * (Math.PI * 2 / 8) : L.turn, wide: 0.22 + 0.5 * react * drive + 0.25 * L.punch,
    zoom: 1 + L.punch * 0.3 * (0.3 + mad) + mad * 0.05 * (1 + Math.sin(L.t * 0.9)), fold: mad > 0.66 && ((beat >= 0 ? Math.floor(beat / 8) : Math.floor(L.t / 6)) & 1),
    rip: mad > 0.2 ? (mad - 0.2) * 0.09 : 0, beamLit: 0.95 + 0.5 * drive * react + 0.6 * L.punch, storm: 0.5 + 0.12 * drive * react + 1.9 * L.flash };
}
// A picture of it, w by h: its own at each size it is shown at, dithered at that size (a dithered picture made
// smaller or larger is no longer one). The film covers it: of another shape than the film's, as the large view is,
// the film's middle is kept and what is over at the top and bottom, or the sides, is left out
const faces = new Map();
function render(w, h) {
  const fk = w + "," + h;
  let F = faces.get(fk);
  if (!F) {
    F = { tick: -1, used: 0 };
    F.src = document.createElement("canvas"); F.src.width = w; F.src.height = h; F.sg = F.src.getContext("2d", { willReadFrequently: true }); F.sg.imageSmoothingEnabled = true; F.sg.imageSmoothingQuality = "high";
    F.out = document.createElement("canvas"); F.out.width = w; F.out.height = h; F.og = F.out.getContext("2d"); F.img = F.og.createImageData(w, h);
    F.ang = new Float32Array(w * h); F.rad = new Float32Array(w * h);
    const hx = (w - 1) / 2, hy = (h - 1) / 2, hd = Math.hypot(hx, hy);
    for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) { F.ang[j * w + i] = Math.atan2(j - hy, i - hx); F.rad[j * w + i] = Math.hypot(i - hx, j - hy) / hd; }
    faces.set(fk, F);
  }
  F.used = performance.now();
  if (F.tick === tick) return F.out;
  F.tick = tick;
  const sg = F.sg, ang = F.ang, rad = F.rad, D = L.d;
  { const vw = vid.videoWidth || 512, vh = vid.videoHeight || 272, a = w / h;
    if (a > vw / vh) { const sh = vw / a; sg.drawImage(vid, 0, (vh - sh) / 2, vw, sh, 0, 0, w, h); } else { const sw = vh * a; sg.drawImage(vid, (vw - sw) / 2, 0, sw, vh, 0, 0, w, h); } }
  const px = sg.getImageData(0, 0, w, h).data, o = F.img.data;
  const flip = L.inv > 0, A = flip ? L.paper : L.ink, B = flip ? L.ink : L.paper;
  const ir = Math.round(A[0]), ig = Math.round(A[1]), ib = Math.round(A[2]), pr = Math.round(B[0]), pg = Math.round(B[1]), pb = Math.round(B[2]);
  const light = D.light, an = D.an, wide = D.wide, zoom = D.zoom, fold = D.fold, rip = D.rip, beamLit = D.beamLit, storm = D.storm;
  const cx = (w - 1) / 2, cy = (h - 1) / 2, PI = Math.PI, still = Math.abs(zoom - 1) < 0.002 && !rip && !fold;
  for (let j = 0, n = 0; j < h; j++) {
    for (let i = 0; i < w; i++, n++) {
      const r = rad[n];
      let g;
      if (still) g = px[n * 4];
      else {
        let q = 1 / zoom, x = i - cx;
        if (rip) q *= 1 + rip * Math.sin(r * 14 - L.t * 3);
        if (fold && x < 0) x = -x;
        let sx = Math.round(x * q + cx), sy = Math.round((j - cy) * q + cy);
        sx = sx < 0 ? 0 : sx >= w ? w - 1 : sx; sy = sy < 0 ? 0 : sy >= h ? h - 1 : sy;
        g = px[(sy * w + sx) * 4];
      }
      let m;
      if (light === 0) {
        let d = (ang[n] - an) % PI; if (d < 0) d += PI; if (d > PI / 2) d = PI - d;
        let inn = 1 - smooth((d - wide * 0.45) / (wide * 0.55));
        const lamp = 1 - smooth(r / 0.16);
        if (lamp > inn) inn = lamp;
        m = 0.55 + beamLit * inn;
      } else if (light === 1) {
        m = 0.6;
        for (let k = 0; k < RINGS; k++) if (L.ring[k] >= 0) m += L.rings[k] * 1.5 * (1 - L.ring[k] * 0.5) * (1 - smooth(Math.abs(r - L.ring[k]) / 0.11));
      } else m = storm;
      const lit = g * m > (BAY[(j & 3) * 4 + (i & 3)] + 0.5) * 15.9375;
      const k4 = n * 4;
      if (lit) { o[k4] = ir; o[k4 + 1] = ig; o[k4 + 2] = ib; } else { o[k4] = pr; o[k4 + 1] = pg; o[k4 + 2] = pb; }
      o[k4 + 3] = 255;
    }
  }
  F.og.putImageData(F.img, 0, 0);
  return F.out;
}

// There is one of it, as there is one FEVER DREAM (fever.js): it moves one step a page frame, moved by the first
// device that asks; every LIGHTHOUSE picture in sight is of that one journey, each drawn at its own size
let tick = 0, stepped = -1, owner = "", ownerAt = 0;
export function lightTick() { tick++; }
// One frame of it for the picture of device key, w by h, from what moves it. -> its canvas, w by h, or null while
// the film is not here yet
export function lightFrame(key, w, h, f) {
  const now = performance.now();
  used = now;
  const want = Math.max(0, Math.min(LIGHT_FILMS.length - 1, f.film | 0));
  if (state === "off" || (film !== want && state !== "loading")) load(want);
  if (state !== "ready") return null;
  try {
    if (key === owner || now - ownerAt >= 400) {
      owner = key; ownerAt = now;
      if (stepped !== tick) { stepped = tick; advance(key, f); }
    }
    if (!L || !L.d) return null;
    if (faces.size > 4) for (const [k, F] of faces) if (now - F.used > 2000) faces.delete(k);
    return render(w, h);
  } catch (e) { why = String(e.message || e).toUpperCase().slice(0, 60); state = "failed"; console.warn("LIGHTHOUSE", e); return null; }
}
// for the checks: where it is in the film, how many hits it has taken, its two tones now
export const lightLook = () => (L ? { pos: L.pos, hits: L.hits, ink: L.ink ? L.ink.map(Math.round) : null, paper: L.paper ? L.paper.map(Math.round) : null, frame: shown, frames } : null);
