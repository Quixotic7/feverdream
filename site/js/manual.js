// SPDX-License-Identifier: MPL-2.0
// The manual's moving parts: a track's chain, the kinds of track, the parts of the page marked on its picture, the
// Shift map, and every device with its picture, its help and its controls (data/devices.json, which
// tools/site_data.mjs writes from the page's own help, so the manual says what the product says).
import { el, getJSON, slug } from "./site.js";

const $ = (id) => document.getElementById(id);
// a row of buttons of which one is chosen: tabs(host, items, label, colour, show). Arrow keys walk it.
function tabs(host, items, label, colour, show, big) {
  let at = 0;
  const pick = (i, focus) => {
    at = (i + items.length) % items.length;
    [...host.querySelectorAll("[role=tab]")].forEach((b, k) => { b.setAttribute("aria-selected", k === at ? "true" : "false"); b.tabIndex = k === at ? 0 : -1; if (k === at && focus) b.focus(); });
    show(items[at], at);
  };
  items.forEach((it, i) => {
    const b = el("button", { class: ("btn " + (colour(it, i) || "")).trim(), role: "tab", "aria-selected": "false" }, label(it, i));
    b.addEventListener("click", () => pick(i));
    host.append(b);
    if (big && i < items.length - 1) host.append(el("span", { class: "arrow", "aria-hidden": "true" }, ">"));
  });
  host.addEventListener("keydown", (e) => { const d = e.key === "ArrowRight" || e.key === "ArrowDown" ? 1 : e.key === "ArrowLeft" || e.key === "ArrowUp" ? -1 : 0; if (d) { e.preventDefault(); pick(at + d, true); } });
  pick(0);
  return pick;
}

// ---- a track's chain
const CHAIN = [
  { name: "SEQUENCER", c: "c2", group: "sequencer", text: "What plays the track's clip. STEP plays notes on steps. LANES gives every pad of a kit a lane with a length and a speed of its own. TUMBLE bounces notes inside a turning shape. A track has one, and it can be swapped for another without losing the clip." },
  { name: "MIDI EFFECTS", c: "c7", group: "midi", text: "They work on the notes, before any sound is made: an arpeggio, a chord from one note, a scale to hold notes to, chance, repeats, a strum. They take the notes from the sequencer and from your hands alike." },
  { name: "INSTRUMENT", c: "c4", group: "instrument", text: "What makes the sound. A synth, a sampler, a Drum Rack of pads, or LOOP on an audio track. The kind of track says which it can be. On a kit, each pad holds a sound of its own with its own controls." },
  { name: "EFFECTS", c: "c1", group: "effect", text: "The track's own effects, one after another. Drag one's header to move it along the chain. SCOPE sits here too: it changes nothing you hear, and draws the sound." },
  { name: "MIX", c: "c3", group: "mix", text: "The track's level, its pan, and how much of it is sent to returns A and B. The sends are after the fader, so the fader moves them too. The MIX view shows every track's mix side by side." },
  { name: "RETURNS", c: "c5", group: "return", text: "Two effects shared by every track, A and B. Each track sends as much as it wants to each. One reverb for the whole song costs far less than one a track." },
  { name: "MASTER", c: "c5", group: "return", text: "The way out: every track and both returns end here. DRIVE pushes the sum harder, GLUE holds its peaks together, and last a limiter lets no peak past 0 dB." },
];
// ---- the kinds of track
const KINDS = [
  { name: "SYNTH", text: "One instrument from the list: subtractive, FM, wavetable, plucked and strummed strings and more. Its pads play notes in the song's scale, laid out as you choose (Shift + Step 8)." },
  { name: "SAMPLER", text: "The SAMPLER plays one sound across the pads, from its start to its end, with a filter, an LFO and effects of its own. 1-SHOT plays the sound out; CLASSIC sounds while the pad is held, and loops." },
  { name: "KIT", text: "A DRUM RACK: 32 pads in two banks of sixteen, each one a drum sampler or a drum synth with its own controls. A pad can hold layers. A kit usually plays under LANES, a lane a pad." },
  { name: "AUDIO", text: "Its clips hold sound instead of notes, and LOOP plays them in time. MODE says how a sound follows the tempo: REPITCH (its pitch moves), SLICE (cut on a grid, each piece on its beat), FREE (its own speed) or WARP." },
  { name: "EMPTY", text: "A track with no instrument. Its notes can still play other tracks, or go out as MIDI: see ROUTES." },
];
// ---- the parts of the page, on its picture (img/page.png, 1100 by 550): x, y, w, h in its pixels
const SPOTS = [
  { name: "TOP BAR", box: [0, 0, 1100, 23], text: ["FILE, EDIT and VIEW are the menus. Then the transport with record, the tempo, where the music is, and the song's key and scale.", "On the right: the three views (SESSION, ARRANGE, MIX), how hard the audio is working, and MOVE, for the Move and for MIDI keyboards."] },
  { name: "BROWSER", box: [0, 24, 244, 299], text: ["Everything that can be loaded: projects, presets, kits, sounds, instruments, drum synths, samples, MIDI effects, audio effects and sequencers. FIND searches by name; the tags narrow a list.", "Double-click a thing, or drag it to a track or onto a device to swap that device. PREVIEW plays a sound as you choose it."] },
  { name: "CLIPS", box: [245, 24, 758, 188], text: ["The Session view. Each column is a track, with its name and colour at the top. Each block is a clip: its triangle launches it, and a click on its name chooses it.", "At the foot of each column is the track's stop button. A right-click on a clip, a scene or a track's name opens a list that begins with RENAME."] },
  { name: "SCENES", box: [1004, 24, 96, 200], text: ["A scene is a row of clips. A scene's triangle launches its whole row. ADD shows one more row, up to sixteen. STOP ALL stops every clip."] },
  { name: "MIXER", box: [245, 228, 855, 96], text: ["A strip a track: its fader and meter, its sends A and B, its pan, and under them the track's number and its solo. The last strip is the master.", "The MIX view at the top right gives the mixer the whole window."] },
  { name: "INFO", box: [0, 325, 244, 212], text: ["Point at anything, and this box says what it is and what it does. Choose a device, and it shows that device's help: what its picture does under the pointer, its modes, and tips.", "It shuts with the ? at the lower left."] },
  { name: "DEVICES", box: [245, 325, 855, 172], text: ["The chosen track's chain, left to right: its sequencer, MIDI effects, its instrument, effects and mix. The tabs above change this part to the CLIP (its notes, or its sound) or to ROUTES.", "The rack scrolls sideways when the chain is longer than the window."] },
  { name: "STEPS", box: [245, 503, 855, 28], text: ["The sixteen steps of the chosen clip's page, under the devices. Lit steps hold notes.", "Choose a step here, and every control above that can lock writes its value on that step alone."] },
];
// ---- Shift and a step, as built
const SHIFT = [
  ["PROJECT", "list", "The project's name, then SAVE, SAVE INCREMENTAL, SAVE AS, RENAME, NEW and LOAD. A name is written with the wheel: turn for the letter, press to add it, Back takes one away."],
  ["GLOBAL SETTINGS", "list", "Speech (Off, On, or Jog Wheel) and Exit to Move, which closes Fever Dream and brings Move's own software back."],
  ["TRACK SETTINGS", "page", "The chosen track's output, input, MIDI out and in, which track its notes go to, its level and its pan, on the knobs."],
  ["TRACK TYPE", "list", "What the track is: SYNTH, SAMPLER, KIT, AUDIO or EMPTY (no instrument). It is one step of undo, so nothing is asked."],
  ["TEMPO", "page", "The wheel sets the tempo; with Shift, in tenths. Further presses of the step tap it."],
  ["METRONOME", "at once", "The metronome on or off."],
  ["CHANGE DEVICE", "list", "The chosen device changed for another of its kind: an effect's kinds, a synth's instruments, a pad's sources, the sequencers. On an empty track's plus: the instruments it can be given."],
  ["PAD LAYOUT", "list", "What the pads play. A kit: PITCHES, VELOCITY, LAYERS or 32 PADS. A synth or sampler: ISO KEY, ISO CHROM, 2 OCTAVES or 4 OCTAVES. The pads change as the wheel turns; a press keeps it, Back puts the old one back."],
  ["SCALE", "page", "Root, scale and octave, and where the track's scale is from: GLOBAL, NONE (every semitone) or TRACK (its own). The pad layouts follow it."],
  ["PAD FUNCTIONS", "list", "Velocity as played or fixed, the fixed level, the curve and the sensitivity. The step twice, quickly: fixed and played change places."],
  ["POWER", "at once", "The chosen device on or off."],
  ["MIXER", "page", "The mixer and routing pages, over Note Mode."],
  ["TOOLS", "list", "For the chosen pad or sound: BAKE, BAKE TO NEW, TRIM and NORMALIZE."],
  ["NEW CLIP", "at once", "A new clip in the track's next empty slot. In the arranger: a new clip one bar long, where the song is now."],
  ["DOUBLE LOOP", "at once", "The clip's loop made twice as long. In the arranger: the chosen clip once more, right after itself."],
  ["CLIP TOOLS", "list", "EUCLID, ROTATE, SHIFT, REVERSE, INVERT, DENSITY and QUANTIZE. Knob 1 sets how much, and a press does it."],
];
const KINDW = { list: "A LIST", page: "A PAGE ON THE KNOBS", "at once": "DONE AT ONCE" };

let counts = {};
const chainShow = (it) => {
  const card = $("chainCard"); card.className = "panel lit " + it.c;
  $("chainName").textContent = it.name; $("chainText").textContent = it.text;
  const n = counts[it.group]; $("chainCount").textContent = n && it.name !== "MASTER" && it.name !== "MIX" ? n + " to choose from" : "";
  const a = $("chainLink"); a.textContent = "See " + (it.name === "MIX" ? "MIX" : it.name === "MASTER" ? "MASTER" : "them") + " under Devices";
  a.onclick = (e) => { e.preventDefault(); openGroup(it.group, it.name === "MASTER" ? "MASTER" : ""); $("devices").scrollIntoView(); };
};
tabs($("chain"), CHAIN, (it) => it.name, (it) => "kind " + it.c, chainShow, true);
tabs($("kinds"), KINDS, (it) => it.name, () => "", (it) => { $("kindName").textContent = it.name + " TRACK"; $("kindText").textContent = it.text; });
tabs($("shift"), SHIFT, (it, i) => String(i + 1), () => "", (it, i) => { $("shiftName").textContent = "SHIFT + STEP " + (i + 1) + ": " + it[0]; $("shiftKind").textContent = KINDW[it[1]]; $("shiftText").textContent = it[2]; });

// the page's parts: a spot on the picture and a name under it choose the same thing
const shot = $("shot"), marks = [];
const spotPick = tabs($("spots"), SPOTS, (it) => it.name, () => "", (it, i) => {
  $("spotName").textContent = it.name; $("spotText").replaceChildren(...it.text.map((t) => el("p", {}, t)));
  marks.forEach((m, k) => m.setAttribute("aria-pressed", k === i ? "true" : "false"));
});
SPOTS.forEach((it, i) => {
  const [x, y, w, h] = it.box, m = el("button", { class: "spot", "aria-pressed": i === 0 ? "true" : "false", "aria-label": it.name, title: it.name, tabindex: "-1", style: "left:" + x + "px;top:" + y + "px;width:" + w + "px;height:" + h + "px" });
  m.addEventListener("click", () => spotPick(i));
  shot.append(m); marks.push(m);
});
// the side list shows where the reader is
const side = [...$("side").querySelectorAll("a")], secs = side.map((a) => document.querySelector(a.getAttribute("href")));
if ("IntersectionObserver" in window) {
  const seen = new Set();
  const io = new IntersectionObserver((es) => {
    for (const e of es) (e.isIntersecting ? seen.add(e.target) : seen.delete(e.target));
    const top = secs.find((s) => seen.has(s));
    side.forEach((a, i) => { if (secs[i] === top) a.setAttribute("aria-current", "true"); else a.removeAttribute("aria-current"); });
  }, { rootMargin: "-64px 0px -50% 0px" });
  secs.forEach((s) => s && io.observe(s));
}

// ---- the devices
// a kind of device has a colour, the app's own where it has one: an effect orange, a MIDI effect pink, a sequencer yellow, the mix green
const COL = { instrument: "c4", pad: "c4", effect: "c1", midi: "c7", sequencer: "c2", modulator: "c6", return: "c5", mix: "c3" };
let groups = [], g = 0, d = 0, shown = [], openGroup = () => {};
const devId = (grp, v) => "dev-" + grp.id + "-" + slug(v.name);
function showDev(i, quiet) {
  const grp = groups[g];
  if (!shown.length) { $("devCard").classList.add("hide"); return; }
  $("devCard").classList.remove("hide");
  d = (i + shown.length) % shown.length;
  const v = shown[d], q = $("find").value.trim().toLowerCase();
  [...$("devlist").children].forEach((b, k) => b.setAttribute("aria-pressed", k === d ? "true" : "false"));
  $("devCard").className = "panel lit " + COL[v.grp.id];
  $("devName").textContent = v.name; $("devGroup").textContent = v.grp.title; $("devSummary").textContent = v.summary || "";
  const well = $("devPicWell"), pic = $("devPic");
  well.classList.toggle("hide", !v.pic);
  if (v.pic) { pic.src = v.pic.src; pic.width = v.pic.w * 2; pic.height = v.pic.h * 2; pic.alt = v.name + " as the page draws it."; well.scrollLeft = 0; }
  $("devSections").replaceChildren(...v.sections.filter((s) => s.points.length).map((s) => el("div", {}, el("h3", {}, s.title === "WIDGET" ? "ITS PICTURE" : s.title === "PARAMS" ? "ITS VALUES" : s.title || "ABOUT"), el("ul", {}, s.points.map((p) => el("li", {}, p))))));
  // its controls: all of them, or with a search only those whose name or words hold it (the device's own name found: all)
  const all = v.controls.filter((c) => c.text), hit = q && !v.name.toLowerCase().includes(q) ? all.filter((c) => (c.label + " " + c.text).toLowerCase().includes(q)) : all, list = hit.length ? hit : all;
  $("ctlHead").textContent = list.length ? (list.length === all.length ? list.length + " controls" : list.length + " of " + all.length + " controls, with \"" + q + "\"") : "";
  $("devCtl").replaceChildren(...list.flatMap((c) => [el("dt", {}, c.label), el("dd", {}, c.text)]));
  if (!quiet) history.replaceState(null, "", "#" + devId(v.grp, v));
}
function listDevs(keep) {
  const q = $("find").value.trim().toLowerCase(), grp = groups[g];
  // no search: the chosen kind's devices. A search: every kind's, where the device or one of its controls holds the words.
  shown = q ? groups.flatMap((x) => x.devices.filter((v) => (v.name + " " + v.summary).toLowerCase().includes(q) || v.controls.some((c) => (c.label + " " + c.text).toLowerCase().includes(q))).map((v) => ({ ...v, grp: x })))
    : grp.devices.map((v) => ({ ...v, grp }));
  $("groupBlurb").textContent = q ? shown.length + (shown.length === 1 ? " device" : " devices") + " with \"" + q + "\", from every kind." : grp.blurb;
  [...$("groups").children].forEach((b, k) => b.setAttribute("aria-selected", !q && k === g ? "true" : "false"));
  $("noDev").classList.toggle("hide", shown.length > 0);
  $("devlist").replaceChildren(...shown.map((v, i) => { const b = el("button", { class: "btn kind " + COL[v.grp.id], "aria-pressed": "false" }, v.name); b.addEventListener("click", () => showDev(i)); return b; }));
  showDev(keep ? d : 0, true);
}
getJSON("data/devices.json").then((data) => {
  if (!data) { $("devCard").replaceChildren(el("p", {}, "The devices could not be read. Load the page again.")); return; }
  groups = data.groups; counts = data.counts; chainShow(CHAIN[0]);
  const total = groups.reduce((n, x) => n + x.devices.length, 0), ctl = groups.reduce((n, x) => n + x.devices.reduce((m, v) => m + v.controls.filter((c) => c.text).length, 0), 0);
  $("devTotal").textContent = total + " devices and " + ctl + " controls.";
  groups.forEach((x, i) => {
    const b = el("button", { class: "btn kind " + COL[x.id], role: "tab", "aria-selected": "false" }, x.title + " " + x.devices.length);
    b.addEventListener("click", () => { $("find").value = ""; g = i; listDevs(); showDev(0); });
    $("groups").append(b);
  });
  openGroup = (id, name) => { const i = groups.findIndex((x) => x.id === id); if (i < 0) return; $("find").value = ""; g = i; listDevs(); showDev(Math.max(0, shown.findIndex((v) => v.name === name)), true); };
  $("find").addEventListener("input", () => listDevs());
  $("devPrev").addEventListener("click", () => showDev(d - 1)); $("devNext").addEventListener("click", () => showDev(d + 1));
  $("devLink").addEventListener("click", async () => {
    const b = $("devLink");
    try { await navigator.clipboard.writeText(location.href); b.textContent = "Copied"; } catch (e) { b.textContent = "It is in the address bar"; }
    setTimeout(() => { b.textContent = "Copy a link to this"; }, 1600);
  });
  // an address that names a device opens on it: manual.html#dev-effect-scope
  const open = () => {
    const m = /^#dev-([a-z]+)-(.+)$/.exec(location.hash);
    if (!m) return false;
    const i = groups.findIndex((x) => x.id === m[1]), k = i < 0 ? -1 : groups[i].devices.findIndex((v) => slug(v.name) === m[2]);
    if (k < 0) return false;
    $("find").value = ""; g = i; listDevs(); showDev(k, true); $("devCard").scrollIntoView();
    return true;
  };
  listDevs();
  open(); addEventListener("hashchange", open);
});
