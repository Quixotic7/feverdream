// SPDX-License-Identifier: MPL-2.0
// The home page: the small sequencer to try, the counts and the belt of devices (from data/devices.json, which
// tools/site_data.mjs writes from the product), and the newest beta's number.
import { el, getJSON, newest } from "./site.js";

// ---- the sequencer to try: four lanes of sixteen steps, in the look of LANES. Silent until SOUND is pressed.
const LANES = [
  ["KICK", "c1", [1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0]],
  ["SNARE", "c2", [0, 0, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0, 1, 0, 0, 1]],
  ["HAT", "c4", [0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 0, 0, 0, 1, 1]],
  ["BASS", "c3", [1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 0, 1, 0, 1, 0]],
];
const host = document.getElementById("toyLanes"), cells = [];
LANES.forEach(([name, colour, pat], l) => {
  const row = el("div", { class: "lane " + colour }, el("span", { class: "silk" }, name)), grid = el("div", { class: "steps16", role: "group", "aria-label": name + " steps" });
  cells.push(pat.map((on, i) => {
    const b = el("button", { class: "step" + (i % 4 === 0 ? " q" : "") + (on ? " on" : ""), "aria-pressed": on ? "true" : "false", "aria-label": name + " step " + (i + 1) });
    b.addEventListener("click", () => { pat[i] = pat[i] ? 0 : 1; b.classList.toggle("on", !!pat[i]); b.setAttribute("aria-pressed", pat[i] ? "true" : "false"); if (pat[i]) hit(l, 0); });
    grid.append(b);
    return b;
  }));
  row.append(grid); host.append(row);
});
let ac = null, sound = false, playing = !matchMedia("(prefers-reduced-motion: reduce)").matches, at = -1, timer = 0;
const BASS = [41.2, 41.2, 41.2, 49, 41.2, 41.2, 55, 41.2, 41.2, 49, 41.2, 41.2, 61.7, 41.2, 55, 41.2];
// one hit of lane l, t seconds from now: a kick a falling sine, a snare and a hat noise through a filter, a bass a square
function hit(l, t) {
  if (!sound || !ac) return;
  const now = ac.currentTime + t, g = ac.createGain(); g.connect(ac.destination);
  if (l === 0 || l === 3) {
    const o = ac.createOscillator(); o.type = l ? "square" : "sine";
    if (l) { o.frequency.setValueAtTime(BASS[Math.max(0, at)] * 2, now); const f = ac.createBiquadFilter(); f.type = "lowpass"; f.frequency.value = 500; o.connect(f); f.connect(g); }
    else { o.frequency.setValueAtTime(150, now); o.frequency.exponentialRampToValueAtTime(42, now + 0.12); o.connect(g); }
    g.gain.setValueAtTime(l ? 0.16 : 0.5, now); g.gain.exponentialRampToValueAtTime(0.001, now + (l ? 0.16 : 0.28));
    o.start(now); o.stop(now + 0.3);
  } else {
    const n = ac.createBufferSource(), buf = ac.createBuffer(1, 4410, 44100), d = buf.getChannelData(0), f = ac.createBiquadFilter();
    for (let i = 0; i < d.length; i++) d[i] = Math.random() * 2 - 1;
    n.buffer = buf; f.type = l === 1 ? "bandpass" : "highpass"; f.frequency.value = l === 1 ? 1800 : 7000; n.connect(f); f.connect(g);
    g.gain.setValueAtTime(l === 1 ? 0.3 : 0.12, now); g.gain.exponentialRampToValueAtTime(0.001, now + (l === 1 ? 0.14 : 0.04));
    n.start(now);
  }
}
function tick() {
  if (at >= 0) cells.forEach((row) => row[at].classList.remove("now"));
  at = (at + 1) % 16;
  cells.forEach((row, l) => { row[at].classList.add("now"); if (LANES[l][2][at]) hit(l, 0); });
}
const run = () => { clearInterval(timer); if (playing) timer = setInterval(tick, 125); else { if (at >= 0) cells.forEach((row) => row[at].classList.remove("now")); at = -1; } };
const play = document.getElementById("toyPlay"), snd = document.getElementById("toySound");
play.setAttribute("aria-pressed", playing ? "true" : "false");
play.addEventListener("click", () => { playing = !playing; play.setAttribute("aria-pressed", playing ? "true" : "false"); run(); });
snd.addEventListener("click", () => {
  sound = !sound; snd.setAttribute("aria-pressed", sound ? "true" : "false");
  if (sound && !ac) ac = new (window.AudioContext || window.webkitAudioContext)();
  if (ac) (sound ? ac.resume() : ac.suspend());
  if (sound && !playing) { playing = true; play.setAttribute("aria-pressed", "true"); run(); }
});
run();

// ---- what the product says of itself
getJSON("data/devices.json").then((d) => {
  if (!d) return;
  for (const n of document.querySelectorAll("[data-count]")) if (d.counts[n.dataset.count]) n.textContent = d.counts[n.dataset.count];
  const belt = document.getElementById("belt");
  for (const g of d.groups) for (const v of g.devices) {
    if (!v.pic || v.pic.w > 520) continue;              // the belt takes the narrower ones: it is a strip to run the eye along
    belt.append(el("a", { href: "manual.html#dev-" + g.id + "-" + v.name.toLowerCase().replace(/[^a-z0-9]+/g, "-"), title: v.name + ": " + v.summary },
      el("img", { src: v.pic.src, width: v.pic.w * 2, height: v.pic.h * 2, alt: v.name + ", " + v.summary, loading: "lazy" })));
  }
});
newest().then((b) => { if (b) document.getElementById("latest").textContent = "beta " + b.n; });
