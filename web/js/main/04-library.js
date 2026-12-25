// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
// ---------------------------------------------------------------- your presets and kits (js/library.js, docs/M0-AUDIT.md 28)
// A preset is one synth's or one effect's settings under a name; a kit is a Drum Rack whole. They are a person's own,
// not a project's: this browser keeps them whichever project is open and wherever the engine runs, and they go into
// a project by a command. EDIT saves one, the browser lists them, FILE hands the whole library out as one file.
let kitBusy = false;
const keepLibrary = () => { if (!FRESH) kvPut("library", library); };
const trackName = (t) => (t < 0 ? SNAME[-1 - t] : names[t] || "TRACK " + (t + 1));      // (a return's or the master's, the lane owner below 0: 274)
const chosenEffect = () => seldev.startsWith("ins") && !showMaster ? +seldev.slice(3) : -1;
// A preset's or a kit's sound. A sound only this page or the project's own folder holds would be lost with the
// project, so a copy travels with the preset; a file somewhere else on the engine's computer is pointed at.
// Gives { name, wav }, or "points" for a file that is pointed at, or null when the sound is missing or cannot be had.
async function gatherSound(t, slot, ref) {
  const mine = userSamples.get(t + ":" + slot);
  if (missing(t, slot)) return null;
  if (mine) return { name: mine.name, wav: wavFloat(new Float32Array(mine.data), 44100, mine.ch) };
  if (!/^(page|proj):/.test(ref)) return "points";
  try {
    const res = engine ? await fetch("./sound/" + t + "/" + slot, { cache: "no-store" }) : null;
    return res && res.ok ? { name: nameOf(ref), wav: new Uint8Array(await res.arrayBuffer()) } : null;
  } catch { return null; }
}
// The chosen effect's preset, else the track's instrument's: its synth, its sampler, or on a kit the chosen pad's
// device. Its name is asked first. place: an effect's place, or -1 for the instrument
function stripPresetAsk(s, at) {                         // a strip's effect saved as yours: the same preset as a track's effect makes (268)
  const P0 = stripPlaces(s)[at];
  stripKeepAsk((name) => P0 && presetOfFx(P0.dev, CAT, name));
}
// a return's or the master's modulator saved as yours: the preset a track's modulator makes, by the track's own code on the return's
// device (BETA-18-REVIEW B13, 298)
function stripModPresetAsk(s, i) {
  stripKeepAsk((name) => { const d = model && (model.devices || []).find((x) => x.role === "smod" && x.at === 8 * s + i); return d ? presetOf({ tracks: [{ type: 0, devices: [{ ...d, role: "mod", at: i }] }] }, 0, 96 + i, CAT, name) : null; });
}
function stripKeepAsk(mk) {                              // a strip's device, named and kept among your presets
  const p = mk("");
  if (!p) return say("THERE IS NOTHING THERE TO SAVE.");
  rename(sel.t, ...devNameAt(), { save: "ask", def: freeName(p.device, library.presets.filter((q) => q.device === p.device).map((q) => q.name)), what: p.device + " PRESET",
    ask: (name) => { const q = mk(name); if (!q) return say("THERE IS NOTHING THERE TO SAVE NOW."); const had = library.presets.some((z) => sameName(z.name, q.name) && z.device === q.device);
      merge(library, { presets: [{ name: q.name, kind: q.kind, device: q.device, text: q.text }], kits: [] }); keepLibrary(); browseTo("PRESETS"); browChoose(q.device + " preset" + q.name);
      say((had ? "REPLACED YOUR " : "SAVED YOUR ") + q.device + " PRESET " + q.name + ". IT IS IN THE BROWSER, UNDER YOUR PRESETS" + (FRESH ? ", UNTIL THIS PAGE IS CLOSED." : ".")); } });
}
function savePresetAsk(place = chosenEffect()) {
  if (showMaster && strip >= 0 && place >= 96) return stripModPresetAsk(strip, place - 96);     // (a return's modulator: its own, never the hidden track's: 298)
  if (showMaster && strip >= 0) return shownFx() >= 0 ? stripPresetAsk(strip, shownFx()) : say("CHOOSE ONE OF " + SNAME[strip] + "'S EFFECTS FIRST. ITS MIX IS NOT SAVED BY ITSELF.");     // (its chosen effect: BETA-18-REVIEW-2 R1, 304)
  const t = sel.t, pad = curSlot(t), p = model && presetOf(model, t, place, CAT, "", pad);      // (pad: the place of the chosen pad's chosen layer)
  if (!p) return say(tr(t).type === 3 ? "AN AUDIO TRACK'S PLAYER HAS NO PRESET TO SAVE. CHOOSE ONE OF ITS EFFECTS." : "THERE IS NOTHING THERE TO SAVE.");
  const base = p.kind === "effect" || p.kind === "midi" || p.kind === "mod" ? p.device : p.kind === "pad" ? soundName(CAT, (slotDev(t, pad) || {}).path) || p.device : devName(t) || trackName(t);
  rename(t, ...devNameAt(), { save: place, pad, def: freeName(base, library.presets.filter((q) => q.device === p.device).map((q) => q.name)), what: p.device + " PRESET" });
}
function saveKitAsk(chain = false) {                   // a kit: the drum rack alone; a chain: the rack and the track's effects (docs/M0-AUDIT.md 138)
  if (showMaster && strip >= 0) return chain ? saveFxRackAsk(sxT(strip)) : say(SNAME[strip] + " HOLDS EFFECTS AND MODULATORS ONLY: IT HAS NO KIT TO SAVE.");     // (a return shown: its rack is its effects, as its bar's SAVE AS A RACK, 283; BETA-18-REVIEW-2 R1, 304)
  const t = sel.t;
  if (chain && tr(t).type === 0) return saveChainAsk(t);       // a synth's chain: its instrument with the track's effects (139)
  if (tr(t).type !== 2) return say(trackName(t) + " IS NOT A KIT. A KIT IS A DRUM RACK: ITS PADS" + (chain ? "; A RACK IS A KIT WITH THE TRACK'S EFFECTS, MIDI EFFECTS, MODULATORS AND MACROS." : "."));
  rename(t, ...devNameAt(), { save: chain ? "chain" : "kit", def: freeName(devName(t) || trackName(t), library.kits.filter((q) => kitKind(q.text).chain === chain).map((q) => q.name)), what: chain ? "RACK" : "KIT" });
}
// A synth's chain (docs/M0-AUDIT.md 139): the instrument and the track's effects, kept as one, among your chains
const isChain = (p) => kitKind(p.text).chain;
function saveChainAsk(t) {
  const p = model && chainOf(model, t, CAT, "");
  if (!p) return say("THERE IS NOTHING THERE TO SAVE.");
  rename(t, ...devNameAt(), { save: "synthchain", def: freeName(devName(t) || trackName(t), library.presets.filter((q) => isChain(q) && q.device === p.device).map((q) => q.name)), what: p.device + " RACK" });
}
async function saveChain(t, name) {
  const p = model && chainOf(model, t, CAT, name), forProj = proj;
  if (!p) return say(trackName(t) + " IS NOT A SYNTH TRACK NOW.");
  const entry = { name: p.name, kind: "chain", device: p.device, text: p.text }, got = p.ref ? await gatherSound(t, p.slot, p.ref) : "points";
  if (got && got.wav) entry.sound = got;
  for (const r of p.refs || []) { const g2 = await gatherSound(t, r.slot, r.ref); if (g2 && g2.wav) (entry.sounds = entry.sounds || []).push({ slot: r.slot, ...g2 }); }      // an ELASTICAT's other sounds
  if (forProj !== proj) return otherSaid(entry.name + " WAS NOT SAVED");
  const had = library.presets.some((q) => sameName(q.name, entry.name) && q.device === entry.device && isChain(q)), n = tr(t).ins.filter((q) => q).length;
  merge(library, { presets: [entry], kits: [] }); keepLibrary();
  send("w_devname", t, entry.name);                     // the instrument is called what it was saved as
  browseTo("RACKS"); browChoose(entry.device + " chain" + entry.name);
  say((had ? "REPLACED YOUR RACK " : "SAVED YOUR RACK ") + entry.name + ": " + entry.device + " WITH " + (n || "NO") + (n === 1 ? " EFFECT" : " EFFECTS") + (got === null ? ". ITS SOUND IS MISSING AND IS NOT IN IT." : ". IT IS IN THE BROWSER, UNDER YOUR RACKS" + (FRESH ? ", UNTIL THIS PAGE IS CLOSED." : ".")));
}
async function savePreset(t, place, name, pad = 0) {
  const p = presetOf(model, t, place, CAT, name, pad), forProj = proj;
  if (!p) return say("THERE IS NOTHING THERE TO SAVE NOW.");
  const entry = { name: p.name, kind: p.kind, device: p.device, text: p.text }, got = p.ref ? await gatherSound(t, p.slot, p.ref) : "points";
  if (got && got.wav) entry.sound = got;
  for (const r of p.refs || []) { const g2 = await gatherSound(t, r.slot, r.ref); if (g2 && g2.wav) (entry.sounds = entry.sounds || []).push({ slot: r.slot, ...g2 }); }      // an ELASTICAT's other sounds
  if (forProj !== proj) return otherSaid(entry.name + " WAS NOT SAVED");
  const had = library.presets.some((q) => sameName(q.name, entry.name) && q.device === entry.device);
  merge(library, { presets: [entry], kits: [] }); keepLibrary();
  if (p.kind === "instrument" || p.kind === "sampler") send("w_devname", t, entry.name);      // the instrument is called what it was saved as
  browseTo("PRESETS"); browChoose(entry.device + " preset" + entry.name);
  say((had ? "REPLACED YOUR " : "SAVED YOUR ") + entry.device + " PRESET " + entry.name + (entry.sound ? " WITH ITS SOUND" : "") + (got === null ? ". ITS SOUND IS MISSING AND IS NOT IN IT." : ". IT IS IN THE BROWSER, UNDER YOUR PRESETS" + (FRESH ? ", UNTIL THIS PAGE IS CLOSED." : ".")));
}
async function saveKit(t, name, chain = false) {
  const k = kitOf(model, t, name, chain), sounds = [], what = chain ? "RACK" : "KIT";
  if (!k) return say(trackName(t) + " IS NOT A KIT.");
  let lost = 0;
  const forProj = proj;
  for (const r of k.refs) { const got = await gatherSound(t, r.slot, r.ref); if (got && got.wav) sounds.push({ slot: r.slot, ...got }); else if (got === null) lost++; }
  if (forProj !== proj) return otherSaid(k.name + " WAS NOT SAVED");
  const one = { name: k.name, text: k.text, sounds }, had = library.kits.some((q) => sameName(q.name, one.name) && kitKind(q.text).chain === chain);
  merge(library, { presets: [], kits: [one] }); keepLibrary();
  send("w_devname", t, one.name);                       // the rack is called what it was saved as
  browseTo(chain ? "RACKS" : "KITS"); browChoose((chain ? "your rack" : "your kit") + one.name);
  say((had ? "REPLACED YOUR " : "SAVED YOUR ") + what + " " + one.name + (chain ? ((n) => ", WITH " + (n || "NO") + (n === 1 ? " EFFECT" : " EFFECTS"))(tr(t).ins.filter((q) => q).length) : "") + (sounds.length ? " WITH " + sounds.length + (sounds.length === 1 ? " SOUND" : " SOUNDS") + " OF ITS OWN" : "")
    + (lost ? ". " + lost + (lost === 1 ? " OF ITS SOUNDS IS MISSING AND IS NOT IN IT." : " OF ITS SOUNDS ARE MISSING AND ARE NOT IN IT.") : ". IT IS IN THE BROWSER, UNDER YOUR " + what + "S" + (FRESH ? ", UNTIL THIS PAGE IS CLOSED." : ".")));
}
// What a preset is for, as this engine knows it: the device installed here by that name, else what the preset said
// when it was saved. kind: "instrument" (a synth), "sampler", "pad" (a kit pad's sampler or drum synth) or "effect"
function presetFor(p) {
  const info = presetInfo(p.text), y = info && ((info.uid && CAT.types.find((q) => q.uid === info.uid)) || (!info.uid && CAT.byType.get(info.type)));
  return y ? { device: y.name, kind: isChain(p) ? "chain" : y.cat === "pad" ? "pad" : y.cat === "midi" ? "midi" : y.cat === "modulator" ? "mod" : y.cat !== "instrument" ? "effect" : y.type === 19 ? "sampler" : "instrument", here: true, path: info.path }
    : { device: String(p.device || (info && info.uid) || "DEVICE"), kind: typeof p.kind === "string" && p.kind ? p.kind : "effect", here: false, path: "" };      // (a library kept before kind and device were checked may hold other than words)
}
// the sound a preset carries, to be handed to the place it went to once the engine has said it could not find it
const carried = (p, f, slot) => p.sound && f.path ? [{ slot, path: f.path, name: p.sound.name, wav: p.sound.wav }] : [];
const presetPool = (p) => { try { const j = JSON.parse(p.text); return Array.isArray(j.pool) ? j.pool : null; } catch { return null; } };      // an ELASTICAT's preset: its sixteen sounds by place, or null
// An effect's preset onto a return or the master (264, 266): into its chosen effect when that is the kind, else one more at the end
// of its chain; anything else is refused in the Move's words. pasted: said as a paste
function loadPresetStrip(p, s, pasted = false) {
  const f = presetFor(p), L = stripPlaces(s);
  if (!f.here) return say("YOUR PRESET " + p.name + " IS FOR " + String(f.device).toUpperCase() + ", A DEVICE THAT IS NOT INSTALLED HERE.");
  if (f.kind === "mod") return loadModPreset(p, f, sxT(s));     // (a modulator's: as on a track, S2, 313)
  if (f.kind !== "effect") return say(SNAME[s] + " HOLDS EFFECTS AND MODULATORS ONLY: " + String(f.device).toUpperCase() + " IS NEITHER.");
  let at = -1;
  if (strip === s && shownFx() >= 0) { const P0 = L[shownFx()], y = P0 && CAT.byType.get(P0.dev.type); if (y && y.name === f.device) at = shownFx(); }     // (U3, 325)
  if (at < 0 && L.length >= 4) return say(SNAME[s] + " HAS FOUR EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST, OR CHOOSE ITS " + f.device + ".");
  send("w_presetload", 8 + s, at, p.text);
  sayDone((pasted ? "PASTED " + f.device : "LOADED YOUR PRESET " + p.name) + (at >= 0 ? " INTO THE " + f.device + " OF " : " ONTO THE END OF ") + SNAME[s] + ".");
}
// What the browser loads while a return or the master is shown goes onto it (266): an effect added, an effect's preset loaded; anything
// else is refused in the Move's words. Else, onto the track it was meant for
const shownT = () => (showMaster && strip >= 0 ? sxT(strip) : sel.t);     // what a double-click, Enter or LOAD ON loads onto: the return shown, or the chosen track (297)
const shownC = () => (showMaster && strip >= 0 ? sselOf(strip) : sel.c);     // .. and its chosen clip: what the EDIT menu, Cmd+C and Cmd+V act on (287; BETA-18-REVIEW-2 R1, 304)
function loadOn(it, t, at) {                            // t a track, or a return or the master (below 0, sxT): never the one shown in place of the one named (BETA-18-REVIEW B12, 297)
  if (t >= 0) return it.load(t, at);
  const strip = -1 - t;
  if (it.fxk) {
    if (stripPlaces(strip).length >= 4) return say(SNAME[strip] + " HAS FOUR EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST.");
    send("w_stripfx", strip, 0, it.fxk); return sayDone("ADDED " + it.label + " TO " + SNAME[strip] + ".");
  }
  if (it.pre) return loadPresetStrip(it.pre, strip);
  if (it.fxr) return loadFxRack(it.fxr, sxT(strip));      // an effects rack (281)
  if (it.chain || it.dev && /chain$/.test(it.kind || "")) return say(SNAME[strip] + " HOLDS EFFECTS AND MODULATORS ONLY: YOUR RACK " + String(it.label).toUpperCase() + " HAS AN INSTRUMENT. AN EFFECTS RACK LOADS HERE.");
  say(SNAME[strip] + " HOLDS EFFECTS AND MODULATORS ONLY: " + String(it.label).toUpperCase() + " IS NEITHER.");
}
const loName = () => (showMaster && strip >= 0 ? SNAME[strip] : trackName(sel.t));
// A modulator's preset (9.3) onto t, a track or a return or the master (below 0): into the chosen modulator if it is that kind, else one more at
// the end; a return's and the master's as a track's (BETA-18-REVIEW-2 S2, docs/M0-AUDIT.md 313)
function loadModPreset(p, f, t) {
  if (t >= 0 && tr(t).type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: IT HAS NO MODULATORS.");
  const shown = t === shownT(), n = t < 0 ? ((model && model.devices) || []).filter((d) => d.role === "smod" && (d.at >> 3) === -1 - t).length : modN(t);
  const i = shown ? modSel() : -1, at = i >= 0 && i < n && MOK[modKind(i)] && f.device.toUpperCase().includes(MOK[modKind(i)]) ? i : -1;     // (modSel, modKind: the shown owner's, 248)
  if (at < 0 && n >= NMOD) return say(trackName(t) + " HAS EIGHT MODULATORS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST.");
  send("w_presetload", engT(t), at < 0 ? -1 : 96 + at, p.text);
  return sayDone(at >= 0 ? "LOADED YOUR PRESET " + p.name + " INTO MODULATOR " + (at + 1) + " OF " + trackName(t) + "." : "ADDED " + f.device + " TO " + trackName(t) + "'S MODULATORS WITH YOUR PRESET " + p.name + ".");
}
function loadPreset(p, t) {
  const T = tr(t), f = presetFor(p);
  if (!f.here) return say("YOUR " + (isChain(p) ? "RACK " : "PRESET ") + p.name + " IS FOR " + String(f.device).toUpperCase() + ", A DEVICE THAT IS NOT INSTALLED HERE.");
  if (f.kind === "chain") return loadChain(p, t, f);
  if (f.kind === "mod") return loadModPreset(p, f, t);
  if (f.kind === "midi") {                              // a MIDI effect's: into the chosen one if it is that kind; else one more at the end of the zone
    if (T.type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: IT HAS NO NOTES FOR A MIDI EFFECT.");
    let at = -1;
    if (t === sel.t && chosenMfx() >= 0) { const d = find(model.tracks[t].devices, "midi", chosenMfx()), y = d && CAT.byType.get(d.type); if (y && y.name === f.device) at = d.at; }
    if (at < 0 && mfxOf(t).length >= 4) return say(trackName(t) + " HAS FOUR MIDI EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST, OR CHOOSE ITS " + f.device + ".");
    send("w_presetload", t, at < 0 ? -1 : 64 + at, p.text);
    return sayDone(at >= 0 ? "LOADED YOUR PRESET " + p.name + " INTO THE " + f.device + " OF " + trackName(t) + "." : "ADDED " + f.device + " TO " + trackName(t) + " WITH YOUR PRESET " + p.name + ".");
  }
  if (f.kind === "pad" || f.kind === "sampler") {       // a kit's pad, or a sampler: the device, its values and its sound
    const isPad = f.kind === "pad", slot = isPad ? (t === sel.t ? curSlot(t) : 0) : 0;
    if (!isPad && T.type === 4) { send("w_tracktype", t, 1, 0); deviceLetGo(); }      // a sampler's preset on a track with no instrument: the sampler first
    else if (T.type !== (isPad ? 2 : 1)) return say(trackName(t) + (isPad ? " IS NOT A KIT. A PAD'S PRESET GOES ON A KIT'S PAD." : " IS NOT A SAMPLER TRACK. A SAMPLER'S PRESET GOES ON ONE."));
    userSamples.delete(t + ":" + slot); keepSamples();  // the sound that place had is not this preset's
    send("w_presetload", t, isPad ? slot : -1, p.text);
    proj.pendingKit = { t, name: p.name, what: "PRESET", wants: carried(p, f, slot), rev: model.rev, seen: 0, until: now + 4000 };
    return say("LOADED YOUR PRESET " + p.name + (isPad ? " ON " + slotWords(t, slot) + " OF " : " ON ") + trackName(t) + ".");
  }
  if (f.kind === "instrument") {
    if (T.type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: ITS CLIPS ARE SOUND, AND IT HAS NO INSTRUMENT TO REPLACE.");
    if (T.type !== 0) {                                 // no instrument yet, a sampler or a kit: it becomes that instrument first, as an instrument dropped there does
      const ei = ENGINES.indexOf(f.device);
      if (ei < 0) return say(f.device + " IS NOT AN INSTRUMENT THAT CAN BE PUT ON " + trackName(t) + ".");
      send("w_tracktype", t, 0, ei + 1); deviceLetGo();
    }
    const pool = f.device === "ELASTICAT" ? presetPool(p) : null;
    if (f.device === "ELASTICAT" && (f.path || pool)) { for (let k = pool ? 15 : 0; k >= 0; k--) userSamples.delete(t + ":" + k); keepSamples(); }      // it names the sounds it reads: the ones those places had are not this preset's
    send("w_presetload", t, -1, p.text);
    if (f.device === "ELASTICAT" && (f.path || pool)) proj.pendingKit = { t, name: p.name, what: "PRESET", wants: [...carried(p, f, 0), ...(pool ? (p.sounds || []).map((q) => ({ slot: q.slot, path: pool[q.slot], name: q.name, wav: q.wav })).filter((q) => q.path) : [])], rev: model.rev, seen: 0, until: now + 4000 };
    return say("LOADED YOUR PRESET " + p.name + " ON " + trackName(t) + ": " + f.device + ".");
  }
  let at = -1;                                          // into the chosen effect if it is that kind of effect; else one more at the end of the chain
  if (t === sel.t && chosenEffect() >= 0) { const d = find(model.tracks[t].devices, "ins", chosenEffect()), y = d && CAT.byType.get(d.type); if (y && y.name === f.device) at = d.at; }
  if (at < 0 && T.ins.indexOf(0) < 0) return say(trackName(t) + " HAS FOUR EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST, OR CHOOSE ITS " + f.device + ".");
  send("w_presetload", t, at, p.text);
  sayDone(at >= 0 ? "LOADED YOUR PRESET " + p.name + " INTO THE " + f.device + " OF " + trackName(t) + "." : "ADDED " + f.device + " TO " + trackName(t) + " WITH YOUR PRESET " + p.name + ".");
}
// A synth's chain onto a synth track (docs/M0-AUDIT.md 139): its instrument, and its effects in place of the track's,
// as one step of undo. A track with no instrument becomes a synth first, as one with an instrument's preset does
function loadChain(p, t, f = presetFor(p)) {
  const T = tr(t);
  if (T.type !== 0 && !f.convert) {                    // another kind of track: asked first (7.4); an empty one is simply made a synth track
    if (T.type === 4) return loadChain(p, t, { ...f, convert: true });
    return ask("LOAD RACK " + p.name, rackWords(t, T.type, p.name, "A SYNTH", "A KIT'S NOTES PLAY THE SYNTH'S KEYS."), "CONVERT", () => loadChain(p, t, { ...f, convert: true }));
  }
  const pool = f.device === "ELASTICAT" ? presetPool(p) : null;
  if (f.device === "ELASTICAT" && (f.path || pool)) { for (let k = pool ? 15 : 0; k >= 0; k--) userSamples.delete(t + ":" + k); keepSamples(); }
  send("w_presetload", t, -1, p.text, true, T.type !== 0);
  if (f.device === "ELASTICAT" && (f.path || pool)) proj.pendingKit = { t, name: p.name, what: "RACK", wants: [...carried(p, f, 0), ...(pool ? (p.sounds || []).map((q) => ({ slot: q.slot, path: pool[q.slot], name: q.name, wav: q.wav })).filter((q) => q.path) : [])], rev: model.rev, seen: 0, until: now + 4000 };
  say("LOADED YOUR RACK " + p.name + " ON " + trackName(t) + ": " + f.device + ", WITH ITS DEVICES AND MACROS. UNDO BRINGS BACK WHAT IT HAD.");
}
// A kit onto a kit track: its pads and effects in place of the track's, its clips, sequencer and mix kept. The engine
// keeps the track as it was, its sounds too, as one step of undo (docs/M0-AUDIT.md 99), so nothing is asked first
// (docs/M0-AUDIT.md 133); undo brings back the pads it had, and this page fetches their sounds again (padsResync)
// the question a rack asks of a track of another kind (7.4)
function rackWords(t, type, name, is, notes) {
  const was = ["A SYNTH", "A SAMPLER", "A KIT", "AN AUDIO TRACK"][type] || "EMPTY";
  return "TRACK " + (t + 1) + " IS " + was + ". YOUR RACK " + name + " IS " + is + ". CONVERT THE TRACK? ITS CLIPS STAY; " + (type === 3 ? "ITS RECORDINGS STAY IN THE PROJECT BUT ARE NOT PLAYED. " : notes) + " UNDO BRINGS IT ALL BACK.";
}
function kitPut(k, t, chain = false) {                  // chain: with its effects, in place of the track's; else they stay (docs/M0-AUDIT.md 138)
  const pads = JSON.parse(k.text).devices.filter((d) => d.role === "pad" || d.role === "layer");
  for (let s = 0; s < NSLOT; s++) userSamples.delete(t + ":" + s);     // the sounds loaded into the pads it had are not this kit's
  keepSamples();
  send("w_kitload", t, k.text, chain, tr(t).type !== 2);
  proj.pendingKit = { t, name: k.name, what: "KIT", whose: k.move ? "THE MOVE'S" : "YOUR", wants: (k.sounds || []).map((q) => ({ slot: q.slot, path: (pads.find((d) => d.at === q.slot) || {}).path, name: q.name, wav: q.wav })).filter((q) => q.path),
    rev: model.rev, seen: 0, until: now + 4000 };
}
function loadKit(k, t, chain = false, convert = false) {
  if (fxRack(k)) return loadFxRack(k, t);             // an effects rack is never a kit: no CONVERT, the track's kept pad sounds stay (BETA-18-REVIEW A4, 286)
  if (tr(t).type !== 2 && !(chain && convert)) {       // a kit's rack on another kind of track: asked first, an empty one simply made a kit track (7.4)
    if (!chain) return say(trackName(t) + " IS NOT A KIT. A KIT GOES ON A KIT TRACK.");
    if (tr(t).type === 4) return loadKit(k, t, chain, true);
    return ask("LOAD RACK " + k.name, rackWords(t, tr(t).type, k.name, "A KIT", "ITS NOTES PLAY THE PADS THEY FALL ON."), "CONVERT", () => loadKit(k, t, chain, true));
  }
  kitSeq++;
  const words = "LOADED " + (k.move ? "THE MOVE'S" : "YOUR") + (chain ? " RACK " : " KIT ") + k.name + " ON " + trackName(t) + (chain ? ", WITH ITS DEVICES AND MACROS. UNDO BRINGS BACK THE PADS AND DEVICES IT HAD." : ": ITS EFFECTS STAYED. UNDO BRINGS BACK THE PADS IT HAD.");
  if (proj.kitTry && proj.kitTry.t === t && proj.kitTry.name === k.name && proj.kitTry.chain === chain) { kitTryEnd(true); return say(words); }      // the one being heard: kept as it is
  kitTryEnd(true, true);                                // another being heard: taken off, and what plays goes on playing
  kitPut(k, t, chain);
  say(words);
}
// A kit heard before it is kept (docs/M0-AUDIT.md 133, 134), as the Move's list of kits does it (docs/M0-AUDIT.md
// 99): a kit chosen in the browser, by a click or the arrow keys, is put on the chosen kit track and heard there, with
// the track's own clip, its sequencer and the song around it. The clip is launched if the track plays none, and the
// clock started if it is stopped, once for as long as kits are being heard (kitHear), so one kit after another plays
// on. Kept: a double-click, Enter, LOAD, a drag, or a value of the track changed. Put back as it was: the same kit
// clicked again, Escape, anything else chosen in the browser, the browser shut or another track chosen; then the clock
// stops again if it was started for it. Taking a kit off is an undo the engine does only while it is still its newest
// step (UNDO, b 1), so an edit made meanwhile keeps it on. The rack says PREVIEW while one is heard
function kitSeqNext() { return ++kitSeq; }              // one more kit asked for: what an earlier one was fetched for is no longer wanted
let kitHear = null, kitSeq = 0;      // kitHear: { t, key, started, launched, go }, kits being heard
const kitHearing = (t) => !!proj.kitTry && proj.kitTry.t === t;
function kitTryUndo(words = false) {                     // the kit on the track taken off, if it is still the newest step; its answer waited for (kitOff: Z2, 349)
  const k = proj.kitTry;
  proj.kitTry = null;
  if (!k) return;
  const off = proj.kitOff = new Promise((res) => { proj.kitBack = { t: k.t, next: res, words, rev: model ? model.rev : -1, at: performance.now(), own: kitHear && kitHear.t === k.t ? kitHear.own : null }; });     // (marked before it is sent: Z3, 344)
  const kb = proj.kitBack; send("w_kittryback", k.t); if (proj.kitBack === kb && kb) kb.id = sentId; resyncSoon();      // (its id: only its own answer is the take-off's; one given inside send is known by its command)
  return off;                                           // (the wait itself, answered at once or later: an answer given inside send has already cleared kitOff, P4)
}
function kitTryEnd(keep, playOn = false) {               // kits are no longer being heard: kept, or the track put back as it was
  const h = kitHear;
  if (keep) proj.kitTry = null; else kitTryUndo();
  kitHear = null;
  if (!h || keep || playOn || !h.go) return;
  if (h.started) send("w_play", 0); else if (h.launched) send("w_launch", h.t, -1);
}
const fxRackNotHeard = (name) => say(String(name).toUpperCase() + ", YOUR EFFECTS RACK: IT IS NOT HEARD BEFORE IT LOADS. DOUBLE-CLICK OR DRAG TO LOAD IT.");     // (286)
async function kitTryOn(it) {
  const t = shownT(), key = it.kind + it.label, seq = ++kitSeq;     // (what is shown: a return shown is no kit track, BETA-18-REVIEW-2 R2, 305)
  if (t < 0 || tr(t).type !== 2) { kitTryEnd(false); return say(it.label + ": CHOOSE A KIT TRACK TO HEAR IT THERE. DOUBLE-CLICK OR DRAG TO LOAD IT."); }
  if (kitHear && kitHear.t !== t) kitTryEnd(false);
  if (!kitHear) kitHear = { t, started: !(S.state[0] > 0), launched: tr(t).clip < 0, go: false, own: kitSig(t) };     // (own: the track's pads as the hearing found them)
  kitHear.key = key;
  const off = kitTryUndo();                             // the one heard before: off, while what plays goes on
  if (off && !(await off)) { if (kitHear && kitHear.key === key) kitHear = null; return; }      // and its answer waited for: refused, the hearing ends with it kept, the engine's words said and nothing over them; this one chosen, not heard (Z2, 349)
  const k = await it.kit();
  if (k && fxRack(k)) { kitTryEnd(false); return fxRackNotHeard(k.name); }      // an effects rack is never put on the pads to be heard (286)
  if (!k || seq !== kitSeq || !kitHear || bsel !== key || shownT() !== t || tr(t).type !== 2) return;     // something else chosen meanwhile
  kitPut(k, t, !!it.chain);
  proj.kitTry = { key, t, name: k.name, chain: !!it.chain };
  if (!kitHear.go) {                                    // the first heard: the clip, and the clock if it was stopped
    kitHear.go = true;
    if (kitHear.launched) send("w_launch", t, sel.c); else if (kitHear.started) send("w_play", 1);
  }
  say("HEARING " + (k.move ? "THE MOVE'S" : "YOUR") + (it.chain ? " RACK " : " KIT ") + k.name + " ON " + trackName(t) + ".");
}
// The kit taken off by Escape or a click again: what is said is the engine's answer (BETA-18-REVIEW-3 V4, 332). Taken off, the project
// comes back whole (a snapshot): "HAS ITS OWN PADS AGAIN"; refused (something was kept since, the engine's rule), its words are said
// The wait for that answer is marked before the take-off is sent, so an answer given at once (the engine out of reach) ends it; and only the
// take-off's own answer ends it: its refusal ("The kit stays on"), or the page's own when nothing could be sent (BETA-18-REVIEW-4 Z3, 344)
// Another kit clicked while one is heard waits for that answer too (kitOff, true when taken off): refused, the second is not put on over the
// one the engine kept (BETA-18-REVIEW-4 Z2, 349)
// The track's pads and their sounds as the project has them, ids left out (a kit put on again gives its pads new ids): what tells the track's own
// pads from a kit on them (the design session's P3, P5: docs/M0-AUDIT.md 359)
const kitSig = (t) => (model && model.tracks[t] ? JSON.stringify([model.tracks[t].type, (model.tracks[t].devices || []).filter((d) => d.role === "pad" || d.role === "layer").map(({ id, ...d }) => d), model.tracks[t].sounds || []]) : "");
const kitGone = (b) => b.own != null && kitSig(b.t) === b.own;      // the heard kit is off: the track holds its own pads again
// Each look at the engine: the take-off is decided by its own answer (answered), never by a clock (docs/REFACTOR-SPEC.md, phase 1). Done, it
// ends once the page's copy has reached the answer's revision: taken off when the track holds its own pads again (a snapshot or a change of
// another cause is no answer); refused, in answered: code 3 the kit stays on, any other its words said. With no take-off waiting, a kit heard
// that the project showed on the track and now shows off (an undo took it off) ends the hearing: the clock and the clip as they were (P3)
function kitWatch() {
  if (!model) return;
  const b = proj.kitBack;
  if (b) {
    if (b.ans && revAt(b.ans.rev)) kitBackEnd(kitGone(b));
    return;
  }
  const k = proj.kitTry, h = kitHear;
  if (!k || !h || h.own == null || h.t !== k.t) return;
  if (kitSig(k.t) !== h.own) k.seen = true;
  else if (k.seen) { proj.kitTry = null; kitTryEnd(false); say(trackName(k.t) + " HAS ITS OWN PADS AGAIN: THE KIT HEARD WAS TAKEN OFF."); }      // (every end of a hearing has words: S13)
}
function kitBackEnd(off) {                               // the take-off's own answer: taken off (a snapshot) or refused
  const b = proj.kitBack;
  proj.kitBack = null; proj.kitOff = null;
  if (b && b.next) b.next(off);
  if (off && b && b.words) say(trackName(b.t) + " HAS ITS OWN PADS AGAIN.");
}
function kitTryCancel(unchoose = true) {                 // the same kit clicked again, or Escape: the track as it was
  const h = kitHear, on = !!proj.kitTry;
  if (!h) return false;
  if (unchoose) browChoose("");
  if (on) kitTryUndo(true);                             // (its answer said: taken off, or the engine's refusal)
  else if (proj.kitBack) proj.kitBack.words = true;               // (a take-off already on its way, for a second kit: its answer is said)
  kitTryEnd(false);
  if (!on && !proj.kitBack) say(trackName(h.t) + " HAS ITS OWN PADS AGAIN.");     // (none put on yet: nothing to take off)
  return true;
}
// The arrow keys in the browser's list (docs/M0-AUDIT.md 134), as in Live's: up and down choose the row before and
// after, which is heard as a click would make it heard (a kit on the kit track); Enter loads it, as a double-click
function browKey(key) {
  const rows = browList.filter((it) => !it.head && it.enter === undefined && !it.act);
  if (!rows.length) return;
  const i = rows.findIndex((it) => it.kind + it.label === bsel);
  if (key === "Enter") { if (i >= 0) loadOn(rows[i], shownT()); return; }
  const j = i < 0 ? 0 : Math.max(0, Math.min(rows.length - 1, i + (key === "ArrowDown" ? 1 : -1)));
  if (j === i) return say(rows[i].label + " IS THE " + (key === "ArrowDown" ? "LAST" : "FIRST") + " IN THE LIST.");
  const it = rows[j];
  browStep(it.kind + it.label);
  if (!(it.kit && ui.hear !== false)) say(it.label + ", " + it.kind + (it.tag ? ", " + it.tag : "") + ".");
  hearChoose(it, ui.hear !== false);
}
function kitTryWatch() {                                 // anything else chosen, the browser shut or another track chosen: the track as it was
  if (kitHear && (bsel !== kitHear.key || !ui.bopen || (ui.bcat !== "KITS" && ui.bcat !== "RACKS") || shownT() !== kitHear.t)) kitTryCancel(false);     // (a return shown too: 305)
}
// A kit's or a preset's own sounds, each into the place that names it and that the engine could not find a sound for
async function feedSounds(f) {
  const forProj = proj, t = f.t, L = model.tracks[t].devices, at = (slot) => model.tracks[t].type === 0 ? { path: poolOf(model.tracks[t])[slot] } : smpLike(model.tracks[t]) ? find(L, "src") : slotDev(t, slot);      // (an ELASTICAT: the place of its sixteen)
  let n = 0, bad = 0;
  kitBusy = true;
  try {
    for (const s of f.wants) {
      const have = at(s.slot);
      if (!have || have.path !== s.path || !missing(t, s.slot)) continue;
      try {
        const raw = wavRead(s.wav), w = raw && raw.rate === 44100 ? raw : ac ? await decodeSound(s.wav.buffer.slice(s.wav.byteOffset, s.wav.byteOffset + s.wav.byteLength)) : raw;
        if (forProj !== proj) return;                      // (the kit was the project before's)
        if (w) { putSound(t, s.slot, w.data, s.name, w.ch, true); n++; } else bad++;
      } catch { bad++; }
    }
  } finally { kitBusy = false; }
  if (n || bad) say("LOADED " + (f.whose || "YOUR") + " " + f.what + " " + f.name + " ON " + trackName(t) + " WITH " + (n === 1 && f.what === "PRESET" ? "ITS SOUND." : n + (n === 1 ? " SOUND" : " SOUNDS") + " OF ITS OWN.") + (bad ? " " + bad + " COULD NOT BE READ." : ""));
}
// Your presets and kits that could stand in a device's place: a list's rows. key: the device's place in the chain
// an effect's factory presets (the catalog's "fxpresets", core/devices.c FXPRE: ECHO's CAT DELAY), each value set as kept
function fxFactory(t, slot) {
  const T = tr(t), kind = T.ins ? T.ins[slot] : 0, dv = slot < 2 ? 4 + slot : 8 + slot, list = (CAT && CAT.fxpresets) || [];
  return list.filter((q) => q.kind === kind).map((q) => ({ label: q.name, tip: q.name + ": the effect set as it comes. Undo puts it back", pick: () => {
    const m = ins[slot] || new Map();
    for (const [id, v] of Object.entries(q.p)) { const p = m.get(+id); if (p) { if (p.kind === 0) setPar(dv, p, v); else setInt(dv, p, v); } }
    say(q.name + " LOADED.");
  } }));
}
function presetsFor(key) {
  const t = sel.t, T = tr(t);
  if (!model || !CAT) return [];
  if (key === "rack") return [...library.kits.filter((k) => !kitKind(k.text).chain).map((k) => ({ label: "YOUR KIT  " + k.name, tip: "Your kit " + k.name + ": its pads in place of these; the track's effects stay. Undo brings these back", pick: () => setTimeout(() => loadKit(k, t), 0) })),
    ...library.kits.filter(kitRack).map((k) => ({ label: "YOUR RACK  " + k.name, tip: "Your rack " + k.name + ": its pads, effects, MIDI effects, modulators and macros in place of these and the track's. Undo brings these back", pick: () => setTimeout(() => loadKit(k, t, true), 0) }))];
  const want = key.startsWith("ins") ? "effect" : key.startsWith("mfx") ? "midi" : key !== "sound" ? "" : T.type === 2 ? "pad" : T.type === 1 ? "sampler" : T.type === 0 ? "instrument" : "";
  if (!want) return [];
  const fact = want === "effect" ? fxFactory(t, +key.slice(3)) : [];      // the effect's own factory presets (core/devices.c FXPRE), first
  const here = want === "effect" ? find(model.tracks[t].devices, "ins", +key.slice(3)) : want === "midi" ? find(model.tracks[t].devices, "midi", +key.slice(3)) : null, dev = here && CAT.byType.get(here.type) ? CAT.byType.get(here.type).name : "";
  return [...fact, ...library.presets.map((p) => [p, presetFor(p)]).filter(([, f]) => f.here && f.kind === want && ((want !== "effect" && want !== "midi") || f.device === dev))
    .map(([p, f]) => ({ label: "YOURS  " + p.name, tip: "Your preset " + p.name + ", for " + f.device + (want === "pad" ? ": onto " + slotWords(t, curSlot(t)).toLowerCase() : want === "effect" || want === "midi" ? ": into this one" : ""), pick: () => { chooseDevice(key); loadPreset(p, t); } })),
    ...(want === "instrument" ? library.presets.map((p) => [p, presetFor(p)]).filter(([, f]) => f.here && f.kind === "chain")      // a synth's chains (docs/M0-AUDIT.md 139)
      .map(([p, f]) => ({ label: "YOUR RACK  " + p.name, tip: "Your rack " + p.name + ": " + f.device + " and its devices and macros in place of this instrument and the track's. Undo brings these back", pick: () => { chooseDevice(key); loadChain(p, t, f); } })) : [])];
}
// What a right-click on a device's header opens: save what it holds as yours, and your own that could take its place
// what a track's instrument holds is called, where it has a name of its own: a kit's, or a preset's
const devName = (t) => (model && model.tracks[t] && model.tracks[t].dname) || "";
function devMenuHere() { devMenuAt = { x: mouse.x, y: mouse.y }; }
let devMenuAt = null;                                   // where a device's menu was opened: its name is written there, on the device, not at the row's left end
const devNameAt = () => { const at = devMenuAt; devMenuAt = null; return at ? [Math.max(0, Math.min(at.x - BWID - 30, W - 88)), at.y - 5] : devHeadAt ? [Math.min(devHeadAt.x - BWID, W - 88), devHeadAt.y] : [0, TABY + TABH + 2]; };      // (used once: a save asked for from the EDIT menu has no device under the pointer)
function devRename(t, what) {
  rename(t, ...devNameAt(), { save: "ask", def: devName(t) || trackName(t), what, ask: (name) => { send("w_devname", t, name); say(name ? "IT IS CALLED " + name + " NOW." : "IT HAS NO NAME OF ITS OWN NOW."); } });
}
function deviceMenu(key, title) {
  if (key.startsWith("sfx") && showMaster && strip >= 0) {     // a strip's effect (part 36; review 13): swapped in its place, switched, taken out
    const s = strip, at = +key.split(":")[1], L = stripPlaces(s), P0 = L[at], who = SNAME[s], nm = title.replace("  ", " ");
    if (!P0) return;
    const y3 = CAT.byType.get(P0.dev.type), kind = y3 ? y3.kind : 0, on = P0.dev.on !== false && P0.dev.on !== 0;
    chooseDevice(key);
    const facts = ((CAT && CAT.fxpresets) || []).filter((q) => q.kind === kind), mineP = library.presets.map((p) => [p, presetFor(p)]).filter(([, f]) => f.here && f.kind === "effect" && y3 && f.device === y3.name);
    return openMenu(mouse.x, mouse.y, title.replace("  ", " > "), [     // (the same rows a track's effect has, 268: save, copy, paste, its factory presets and yours)
      { label: "SAVE AS A PRESET", tip: "The settings of " + nm + " kept under a name as yours: in the browser for any project, on a track or a return", pick: () => stripPresetAsk(s, at) },
      { label: "COPY", tip: "Remember " + nm + " as it stands, to paste it on a track, a return or the master. " + CMDKEY + "+C does the same", pick: () => copyDevice() },
      { label: "PASTE", tip: clipboard && clipboard.kind === "device" ? "Put the copied " + clipboard.entry.device + " on " + who : "No device is copied yet", pick: () => { if (!clipboard || clipboard.kind !== "device") return say("NO DEVICE IS COPIED YET."); pasteChosen(); } },
      ...facts.map((q) => ({ label: q.name, tip: q.name + ": the effect set as it comes. Undo puts it back", pick: () => { const pre = JSON.stringify({ "feverdream-preset": 1, dw: 1, name: q.name, device: { type: P0.dev.type, ver: P0.dev.ver || 1, p: Object.assign({}, P0.dev.p || {}, q.p) } }); send("w_presetload", 8 + s, at, pre); say(q.name + " LOADED ON " + who + "."); } })),
      ...mineP.map(([p]) => ({ label: "YOURS  " + p.name, tip: "Your preset " + p.name + ": into this one", pick: () => loadPresetStrip(p, s) })),
      { label: on ? "SWITCH OFF" : "SWITCH ON", tip: on ? nm + " off: the sound passes it as it is" : nm + " on again", pick: () => { send("w_stripfx", s, 3, at, on ? 0 : 1); say(nm + " OF " + who + (on ? " OFF." : " ON.")); } },
      { label: "DELETE", tip: "Take " + nm + " out of " + who.toLowerCase() + ": the sound passes on without it. Undo brings it back. The Delete key does the same", pick: () => stripFxRemove(s, at, nm) }]);
  }
  const rack = key === "rack", ty = tr(sel.t).type, inst = rack || (key === "sound" && ty !== 2 && ty !== 4), can = rack || key.startsWith("ins") || key.startsWith("mfx") || key === "sound";      // (inst: the track's instrument, whole)
  if (!can) return;
  chooseDevice(key);
  if (key.startsWith("mfx")) {                          // a MIDI effect: saved, copied, taken out (docs/DEVICES-PLAN.md 1.1)
    const at = +key.slice(3);
    return openMenu(mouse.x, mouse.y, title.replace("  ", " > "), [
      { label: "SAVE AS A PRESET", tip: "The settings of " + title + " kept under a name as yours: in the browser for any project", pick: () => savePresetAsk(64 + at) },
      { label: "COPY", tip: "Remember " + title + " as it stands, to paste it on another track. " + CMDKEY + "+C does the same", pick: () => copyDevice(64 + at) },
      { label: "PASTE", tip: clipboard && clipboard.kind === "device" ? "Put the copied " + clipboard.entry.device + " on " + trackName(sel.t) : "No device is copied yet", pick: () => { if (!clipboard || clipboard.kind !== "device") return say("NO DEVICE IS COPIED YET."); pasteChosen(); } },
      ...presetsFor(key),
      { label: "DELETE", tip: "Take " + title + " out: notes pass on without it. Undo brings it back", pick: () => mfxRemove(sel.t, at) }]);
  }
  if (key === "sound" && ty === 4) return addDeviceMenu(sel.t, mouse.x, mouse.y);
  devMenuHere();
  if (key === "sound" && ty === 3) return openMenu(mouse.x, mouse.y, title.replace("  ", " > "), [{ label: "DELETE", tip: "Take the audio player out: the track is left empty, for another device. Undo brings it back", pick: () => removeDevice(sel.t) }]);
  const named = rack || (key === "sound" && tr(sel.t).type !== 2);       // the rack, a synth, a sampler: what it holds has a name
  openMenu(mouse.x, mouse.y, title.replace("  ", " > "), [
    ...(named ? [{ label: "RENAME", tip: rack ? "Give this Drum Rack a name of its own: it is kept with the project, and is the name it is saved as a kit under" : "Give what " + trackName(sel.t) + "'s instrument holds a name of its own, kept with the project", pick: () => setTimeout(() => devRename(sel.t, rack ? "DRUM RACK" : "INSTRUMENT"), 0) }] : []),
    ...(rack ? [{ label: "SAVE THE KIT", tip: "The sixteen pads and each pad's routing, kept under a name as yours: in the browser for any project. Loaded, it leaves a track's effects as they are", pick: () => saveKitAsk() },
      { label: "SAVE AS A RACK", tip: "The kit with the track's effects, MIDI effects, modulators and macros, kept under a name as yours: loaded, they all come too", pick: () => saveKitAsk(true) },
      ...(fxCount(sel.t) ? [{ label: "SAVE EFFECTS AS A RACK", tip: "The track's audio effects alone, in order, with its macros and modulators, kept under a name as yours: an effects rack, for any track, return or the master", pick: () => saveFxRackAsk(sel.t) }] : [])]
      : [{ label: "SAVE AS A PRESET", tip: "The settings of " + title.replace("  ", " ") + (tr(sel.t).type === 2 && key === "sound" ? ", with the sound it plays," : "") + " kept under a name as yours: in the browser for any project", pick: () => savePresetAsk(key.startsWith("ins") ? +key.slice(3) : -1) },
        ...(key === "sound" && ty === 0 ? [{ label: "SAVE AS A RACK", tip: "This instrument with the track's effects, MIDI effects, modulators and macros, kept under a name as yours: loaded, they all come too", pick: () => saveChainAsk(sel.t) },
          ...(fxCount(sel.t) ? [{ label: "SAVE EFFECTS AS A RACK", tip: "The track's audio effects alone, in order, with its macros and modulators, kept under a name as yours: an effects rack, for any track, return or the master", pick: () => saveFxRackAsk(sel.t) }] : [])] : [])]),
    ...(key === "sound" && ty === 1 ? [{ label: "GRAB...", tip: "The last bars of what was just heard become the sampler's sound: resampling after the fact. A list asks how many bars", pick: () => { const pt = { x: mouse.x, y: mouse.y }; setTimeout(() => grabMenu(pt, sel.t, 0), 0); } }] : []),
    { label: "COPY", tip: "Remember " + title.replace("  ", " ") + " as it stands, to paste it on another track. " + CMDKEY + "+C does the same", pick: () => copyDevice(rack ? "kit" : key.startsWith("ins") ? +key.slice(3) : -1) },
    { label: "PASTE", tip: clipboard && (clipboard.kind === "device" || clipboard.kind === "kit") ? "Put the copied " + (clipboard.kind === "kit" ? "kit" : clipboard.entry.device) + " on " + trackName(sel.t) : "No device is copied yet", pick: () => { if (!clipboard || (clipboard.kind !== "device" && clipboard.kind !== "kit")) return say("NO DEVICE IS COPIED YET."); pasteChosen(); } },
    ...presetsFor(key),
    ...(inst ? [{ label: "DELETE", tip: (rack ? "Take the Drum Rack out whole" : "Take the instrument out") + ": the track is left empty, for another device. Its clips, effects and mix are kept. Undo brings it back", pick: () => removeDevice(sel.t) }]
      : key.startsWith("ins") ? [{ label: "DELETE", tip: "Take " + title.replace("  ", " ") + " out: the sound passes on without it. Undo brings it back. The Delete key does the same", pick: () => fxRemove(sel.t, +key.slice(3), title.split("  ")[0]) }]
      : key === "sound" && ty === 2 ? [{ label: "DELETE", tip: laysOf(sel.t, curPad()).length > 1 ? "Take this layer off pad " + (curPad() + 1) + ": its other layers stay. Undo brings it back" : "Empty pad " + (curPad() + 1) + ": its sound and settings go. Undo brings them back. The Delete key does the same",
          pick: () => { if (laysOf(sel.t, curPad()).length > 1) layRemove(sel.t, curPad(), curLay()); else padEmpty(sel.t, curPad()); } }] : [])]);
}
// ---------------------------------------------------------------- copy and paste (docs/M0-AUDIT.md 110)
// One thing is remembered at a time: a clip, a track, a device as it stands (with the sound it plays) or a kit. Cmd or
// Ctrl with C copies what was last pressed: a track's header is the track, a clip's slot the clip, a device the device.
// V pastes onto what is chosen now. A paste is the engine's own command, so undo takes it back (a kit asks first).
let focusKind = "clip";
let clipboard = null;                                   // the one thing: its kind, and what of it
function clipForgotten() { if (clipboard && clipboard.kind === "clip") clipboard = null; }
function focusOn(kind) { focusKind = kind; }            // "track", "clip", "device" or "browser": what the next copy, cut or paste means
// A clip copied or cut is the clip as it was then (docs/PAGE-CLIPS-SPEC.md 2, docs/M0-AUDIT.md 366): the engine holds a copy of it (CLIP_HOLD),
// outside the project and its undo, which pastes as often as wanted whatever happens to its slot after; forgotten with the project
function copyClip(t, c) {
  if (noSlot(t, c)) return;
  if (!((tr(t).used | (t >= 0 ? madeOf(t) : 0)) >> c & 1)) return say("SLOT " + (c + 1) + " OF " + trackName(t) + " HOLDS NO CLIP TO COPY.");
  send("w_cliphold", t, c);
  clipboard = { kind: "clip", t, c, nl: (clipOf(model, t, c).locks || []).length, au: t >= 0 && tr(t).type === 3, snd: t >= 0 ? sndOf(t, c) : 0 };
  say("COPIED " + clipName(t, c) + " OF " + trackName(t) + ". CHOOSE A SLOT, THEN PASTE.");
}
function cutClip(t, c) {                                // held, then the slot emptied: one step of undo, as DELETE's
  if (noSlot(t, c)) return;
  if (!((tr(t).used | (t >= 0 ? madeOf(t) : 0)) >> c & 1)) return say("SLOT " + (c + 1) + " OF " + trackName(t) + " HOLDS NO CLIP TO CUT.");
  if (t >= 0 && recSlot(t, c)) return say("SLOT " + (c + 1) + " OF " + trackName(t) + " IS BEING RECORDED INTO: IT IS NOT CUT.");      // (as it is not carried by a drag: 436)
  const nm = clipName(t, c);
  send("w_cliphold", t, c);
  clipboard = { kind: "clip", t, c, nl: (clipOf(model, t, c).locks || []).length, au: t >= 0 && tr(t).type === 3, snd: t >= 0 ? sndOf(t, c) : 0 };
  if (tr(t).clip === c) send("w_launch", t, -1);
  send("w_clipop", t, c, 0);
  say(nm + " OF " + trackName(t) + " CUT. CHOOSE A SLOT, THEN PASTE. UNDO PUTS IT BACK.");
}
// the words of a paste or a move onto another track: how many of its locks did not fit there, counted from its own destination slot (366;
// BETA-18-REVIEW-6 S9, 427; the readers' 431, 445). Every CLIP_PUT, CLIP_COPY and CLIP_MOVE the page sends has its entry, by the command's id, in
// the order sent, one on its own track too (said at once, with nothing later: `quiet`). An entry is said when its answer has come, done, and the
// page's copy has reached the answer's revision: with its count from the slot as it is then. A refused answer takes away its own entry, and nothing
// more is said for it; a project opened, made new or replaced forgets them all (projectGone). No clock decides (docs/REFACTOR-SPEC.md, phase 1)
const revAt = (rev) => !!model && model.rev != null && ((model.rev >>> 0) - (rev >>> 0) | 0) >= 0;     // the page's copy has reached this revision
function landSay(id, t, k, nl, words, quiet = false, then = null) { if (id) proj.landWaits.push({ id, t, k, nl, words, quiet, then, ans: null, said: null }); }      // (id 0: nothing was sent; then: what follows it done, 542)
function landWatch() {
  if (!proj.landWaits.length || !model) return;
  const out = [];
  for (const q of proj.landWaits) if (q.said == null && q.ans && revAt(q.ans.rev)) {
    const lost = Math.max(0, q.nl - (clipOf(model, q.t, q.k).locks || []).length);
    q.said = q.quiet ? "" : q.words + (lost ? ", " + lost + (lost > 1 ? " LOCKS DID NOT FIT" : " LOCK DID NOT FIT") : "") + ".";
    if (q.then) q.then();
  }
  while (proj.landWaits.length && proj.landWaits[0].said != null) { const w = proj.landWaits.shift().said; if (w) out.push(w); }
  if (out.length) say(out.join(" "));
}
// A command's answer (js/worklet.js, js/remote.js): done, a paste's or a move's entry has it; refused, its words are said (upper case, a full
// stop), its own entry taken away. REC_BUSY is code 2 and the kit kept on is code 3, never their words. While a kit's take-off waits, the
// take-off's own refusal is its answer: not taken off, unless the kit is in fact off the track already (an undo took it off: P3), when nothing is
// said of it (the design session's P3, P5: docs/M0-AUDIT.md 359). An answer whose id is 0 or matches no command waiting is no command's
// answer (the host's own, as message 4's "The engine is not answering. The project could not be read"): refused, its words are said as
// any refusal's, and nothing waiting is touched
function answered(a) {
  const p = a.id ? pending.get(a.id) : undefined;
  if (!p) { if (!a.ok && a.words) say(String(a.words).toUpperCase() + "."); return; }
  const i = proj.landWaits.findIndex((q) => q.id === a.id);
  if (p.f === "w_audiolay") layAnswer(a);
  if (p.f === "w_arrlay" || p.f === "w_arredit" || p.f === "w_arrnew") arrPickAnswer(a);
  fileAnswer(a); bkAnswer(a); rxAnswer(a); const told = doneAnswer(a);
  pending.delete(a.id);
  const bk = baked && p.f === "w_bake" && (baked.id == null || baked.id === a.id) ? baked : null;      // (a bake's own answer)
  if (bk) { if (a.ok) bk.ans = a; else baked = null; }
  if (a.ok) { if (i >= 0) proj.landWaits[i].ans = a; if (bk) bakeWatch(); if (proj.kitBack && p.f === "w_kittryback" && (proj.kitBack.id == null || proj.kitBack.id === a.id)) { proj.kitBack.ans = a; kitWatch(); } landWatch(); return; }
  if (i >= 0) proj.landWaits.splice(i, 1);
  const b = proj.kitBack && a.code !== FD_E_REC_BUSY && p && p.f === "w_kittryback" && (proj.kitBack.id == null || proj.kitBack.id === a.id) ? proj.kitBack : null;
  const gone = !!b && kitGone(b) && a.code === FD_E_KIT_STAYS;
  if (b) kitBackEnd(gone);
  if (!gone && !told && a.words && !(link === "old" && a.code === FD_E_NO_ENGINE)) say(String(a.words).toUpperCase() + ".");      // (a host of another protocol: its words were said once, with the link)
  landWatch();
}
// FILE > NEW PROJECT and THE DEMO: the project replaced, and everything this page kept of the one before forgotten (449)
function projectReplaced(cmd, words) { send(cmd); node.port.postMessage({ fresh: true }); bundlesLetGo(); projectGone(); openedHere(performance.now() + 1000); dropSamples(); trackOneFirst(); say(words); }
// a refusal as an engine answers it, for the self-tests that stand in for one: the command posted, its code, its words
const fakeNo = (m, code, words) => ({ data: { answer: { id: (m && m.id) >>> 0, ok: false, code, result: -1, rev: 0, words } } });
// What this page keeps of the open project, beside the project itself: what is chosen in it, what waits for it, what is copied of it. Another project gets
// a fresh one, whole, so nothing of the one before can be left in it: a thing of this kind is a field here, never a variable (docs/M0-AUDIT.md 603). Each
// is changed by its own part alone, named over it here and in web/partcheck.mjs, which holds the parts to it
const ANR = 11;                                         // the timeline's rows: eight tracks, two returns and the master
const freshProj = () => ({
  // 01: the edits
  ownTo: null,                                          // an item just made its own: the edits still aimed at its session clip go to its own (until the page's copy shows it)
  // 03: recording, and what the engine is waited for
  recSeen: null, recNews: [],                           // the recording under way; [{ t, c, seen, step, at, live }]: the clips of notes this page began recording; live: the engine has shown it recording
  recLand: null,                                        // { t, at, until }: a recording on its way onto the timeline
  pendingFit: null,                                     // { t, c, until }: a clip whose length waits to be fitted to its sound, once the engine has said how long that is
  missTold: -1,                                         // how many missing sounds have been told of
  fileWaits: [],                                        // [{ id, q }]: a sound file sent to the engine, kept under its place once it is taken
  // 04: pastes on their way, and the kit being heard
  landWaits: [],                                        // [{ id, t, k, nl, words, quiet, ans, said }]: pastes
  rxPlace: null,                                        // { t, k, drop }: the station of a BAD RECEPTION the next sound goes to; drop: a sound was let go on it (23-badrec.js, rxTakes)
  pendingKit: null,                                     // { t, name, what, whose, wants, rev, seen, until }: a kit or a preset just loaded, its own sounds still to go in
  kitTry: null,                                         // { key, t, name }: the kit on the track now, to be heard
  kitBack: null, kitOff: null,                          // kitBack: { t, next, words }: next ends kitOff's wait; words, "HAS ITS OWN PADS AGAIN" owed when it is taken off
  // 05: sounds on their way, and the timeline
  layWaits: [],                                         // [{ id, t, spot, place, name, until, again, ans }]: sounds being laid in audio clips
  doneWaits: [],                                        // what follows a command done
  selArr: null, arrMany: [],                            // the chosen item { t, at }; several of them
  selPt: null, selPts: null,                            // the chosen point of a lane { t, id, pos }; several { t, id, pos: Set }
  itemBox: null, manyGhost: null,                       // the box being drawn { p0, p1, y0, y1, base }, in sixteenths and dots down the rows; where several would land { dt, dr, copy }
  arrWait: null,                                        // { id, t, at, ans }: an item on its way
  arrCopy: null,                                        // what is copied of the timeline
  arrY: 0,                                              // how far the arranger's rows are scrolled down, in dots (528)
  arrClip: new Array(ANR).fill(-1),                     // each row's clip chosen for laying down
  arrNew: {},                                           // the rows NEW CLIP is picked on for laying down (740)
  tlRec: null,                                          // notes being recorded onto the timeline { t, at, len, seen, begun, ending, since, over } (742)
  auLast: {},                                           // an audio track's last clip that held a sound { clip, place }
  // 16: a kit's pad
  padRecAsk: null,                                      // { t, pad, at }: the recording asked for, until the engine says it has begun
  // 17: the clip view
  selNote: null, noteMany: null,                        // the chosen note { t, c, s, p }; several { t, c, set }
  noteBox: null, noteCopy: null,                        // the box being drawn { u0, u1, r0, r1, base }, in parts of a step and rows; { notes, t, c, next, cb, ac }
  rollKey: -1,                                          // the key pressed on the piano roll
});
let proj = freshProj();
// Work that waits (a file read, a sound fetched, the browser asked for the microphone) keeps proj as it began, and asks when it goes on whether it is
// still the one: if not, nothing is put into the project that is open now (600). epochOwn (03): until when the next new
// epoch is of a project this page opened or made itself, which projectGone was called for already: what was begun for it since is kept. One opened here
// is always followed by its epoch, however slow the way; one asked to be made may never be, so it is waited for a second at the most
const otherSaid = (words = "NOTHING WAS CHANGED IN IT") => say("ANOTHER PROJECT WAS OPENED MEANWHILE. " + words + ".");
// a project opened, made new or replaced: what waited on the one before is forgotten, nothing said of it (431, 432)
// (and, as one opened at the Move reaches the page by its epoch: the commands waiting for answers, a kit's take-off and the kit heard,
// silently, and a drag in progress, dropped with its end not sent; the next edit is a step of undo of its own. Notes held on keys stay)
// A list or a name box left open was of the project before: it is shut, so a row picked or a name typed cannot act on this one (605). Answers whether one was
function projectGone() {
  const back = proj.kitBack, named = nameLetGo(), listed = listLetGo();
  proj = freshProj();
  kitSeq++;                                             // (a kit being fetched to be heard or loaded is neither)
  peaksKept.clear(); delete ui.abwd;                    // (the arranger's zoom is its own step again, 513)
  pending.clear();
  if (back && back.next) back.next(false);              // (its waiter told: not taken off, nothing said)
  dragLetGo(); loopLetGo();
  gest.begin();
  return named || listed;
}
// A kit just loaded: once the engine has said which of its sounds it could not find, the kit's own copies go in
function kitSoundsDue() {
  const k = proj.pendingKit;
  if (!k) return;
  if (now > k.until) proj.pendingKit = null;
  else if (model.rev !== k.rev && ++k.seen >= 2) { proj.pendingKit = null; feedSounds(k); }
}
function copyTrack(t) {
  if (t === -3) return say("THE MASTER IS NOT COPIED WHOLE. COPY ITS CLIP FROM ITS SLOT, OR ONE OF ITS EFFECTS.");     // (287's words, from every row that copies a track: 304)
  if (t < 0) { clipboard = { kind: "track", t }; return say("COPIED " + trackName(t) + ". CHOOSE THE OTHER RETURN, THEN PASTE: IT BECOMES A COPY."); }     // (a return whole: 276)
  if (tr(t).type === 4) return say(trackName(t) + " IS EMPTY: THERE IS NOTHING ON IT TO COPY.");
  clipboard = { kind: "track", t }; say("COPIED TRACK " + trackName(t) + ". CHOOSE ANOTHER TRACK, THEN PASTE: IT BECOMES A COPY.");
}
function pasteTrack(to) {
  const from = clipboard.t;
  if (from === to) return say("THAT IS THE TRACK THAT WAS COPIED. CHOOSE ANOTHER TRACK TO PASTE IT OVER.");
  if ((from < 0) !== (to < 0) || from === -3 || to === -3) return say(from < 0 ? "A RETURN IS COPIED OVER THE OTHER RETURN ONLY." : "A TRACK IS COPIED OVER ANOTHER TRACK ONLY.");     // (276)
  if (from >= 0 && tr(from).type === 4) return say("THE TRACK THAT WAS COPIED IS EMPTY NOW.");
  const was = trackName(to), nm = trackName(from);
  send("w_trackcopy", to, from); deviceLetGo(); lockNone();
  say(was + " IS NOW A COPY OF " + nm + (to < 0 ? ": ITS EFFECTS, MIX, MACROS, MODULATORS AND CLIPS." : ": ITS INSTRUMENT, SOUNDS, EFFECTS, MIX AND CLIPS.") + " UNDO BRINGS BACK WHAT IT WAS.");
}
async function copyDevice(place = seldev === "rack" ? "kit" : chosenMfx() >= 0 ? 64 + chosenMfx() : chosenEffect()) {
  const t = sel.t, T = tr(t), forProj = proj;
  if (!model) return;
  if (showMaster && strip >= 0) {                       // a return's or the master's chosen effect: copied as a track's effect is (264, 266)
    const P0 = shownFx() >= 0 ? stripPlaces(strip)[shownFx()] : null, p = P0 && presetOfFx(P0.dev, CAT, "");
    if (!p) return say("CHOOSE ONE OF " + SNAME[strip] + "'S EFFECTS FIRST. ITS MIX IS NOT COPIED BY ITSELF.");
    clipboard = { kind: "device", entry: { name: p.name, kind: p.kind, device: p.device, text: p.text } };
    return say("COPIED " + p.device + " OF " + SNAME[strip] + ". CHOOSE A TRACK, A RETURN OR THE MASTER, THEN PASTE.");
  }
  if (place === "kit") {                                // a Drum Rack whole: its pads, their routing, its effects and its own sounds
    const k = kitOf(model, t, devName(t) || trackName(t)), sounds = [];
    if (!k) return say(trackName(t) + " IS NOT A KIT.");
    for (const r of k.refs) { const got = await gatherSound(t, r.slot, r.ref); if (got && got.wav) sounds.push({ slot: r.slot, ...got }); }
    if (forProj !== proj) return otherSaid("NOTHING WAS COPIED");
    clipboard = { kind: "kit", kit: { name: k.name, text: k.text, sounds } };
    return say("COPIED THE KIT " + k.name + ". CHOOSE A KIT TRACK, THEN PASTE.");
  }
  if (place < 0 && (seldev === "seq" || seldev === "mix" || seldev === "strip")) return say("A SEQUENCER, A MIXER OR A PAD'S ROUTING IS NOT COPIED BY ITSELF. COPY THE TRACK, OR AN INSTRUMENT OR EFFECT.");
  const pad = curSlot(t), p = presetOf(model, t, place, CAT, "", pad);
  if (!p) return say(T.type === 3 ? "AN AUDIO TRACK'S PLAYER IS NOT COPIED BY ITSELF. COPY THE TRACK, OR ONE OF ITS EFFECTS." : "THERE IS NO DEVICE THERE TO COPY.");
  const entry = { name: (place < 0 && devName(t)) || p.name, kind: p.kind, device: p.device, text: p.text }, got = p.ref ? await gatherSound(t, p.slot, p.ref) : "points";
  if (got && got.wav) entry.sound = got;
  for (const r of p.refs || []) { const g2 = await gatherSound(t, r.slot, r.ref); if (g2 && g2.wav) (entry.sounds = entry.sounds || []).push({ slot: r.slot, ...g2 }); }      // an ELASTICAT's other sounds
  if (forProj !== proj) return otherSaid("NOTHING WAS COPIED");
  clipboard = { kind: "device", entry };
  say("COPIED " + p.device + (p.kind === "pad" ? " OF " + slotWords(t, pad) : "") + (entry.sound ? " WITH ITS SOUND" : "") + ". CHOOSE A TRACK" + (p.kind === "pad" ? " AND A PAD" : "") + ", THEN PASTE.");
}
// Steps cut, copied, pasted and cleared in the page (the owner's, docs/M0-AUDIT.md 164): a step whole, as the Move's
// own step clipboard has it. Several steps keep their places from the first; they are pasted from the first chosen step on
const stepTop = (t, c) => Math.max(1, clipOf(model, t, c).pages | 0) * 16;
function stepsWords(ss) { const a = ss.map((q) => q + 1); return a.length > 1 ? "STEPS " + a.slice(0, -1).join(", ") + " AND " + a[a.length - 1] : "STEP " + a[0]; }
// A kit: all of it is for the chosen pad alone (the owner's: "it should take only the pad"). padCtx: that pad's note and
// the ids of its own devices (what it holds, its layers, its routing), by which its locks are known (js/view.js)
function padCtx(t) {
  if (!model || tr(t).type !== 2) return null;
  const pad = curPad(), L = model.tracks[t].devices;
  return { pitch: 36 + pad, ids: [...laysOf(t, pad), find(L, "strip", pad)].filter(Boolean).map((d) => d.id).filter((id) => id > 0) };
}
const padOfWords = (pad) => (pad ? " OF " + padLabel(pad.pitch - 36).toUpperCase() : "");
const loT = () => (SQS >= 0 ? -1 - SQS : sel.t), loC = () => (SQS >= 0 ? sselOf(SQS) : sel.c);     // the lane owner in the page: the chosen track's clip, or a strip's while its steps are shown (266)
const engT = (t) => (t < 0 ? 8 + (-1 - t) : t);       // .. as the engine names it
function clearSteps(ss) {
  const t = loT(), c = loC(), pad = padCtx(t);
  if (!ss.length) return say("CHOOSE A STEP FIRST: HOLD IT, OR CLICK ITS NUMBER.");
  send("w_mark", t, c); for (const m of stepsCut(clipOf(model, t, c), t, c, ss, pad)) send(...m);
  say(stepsWords(ss) + padOfWords(pad) + " CLEARED: " + (pad ? "THE PAD'S NOTE AND ITS LOCKS. THE OTHER PADS KEEP THEIRS" : t < 0 ? "ITS VALUES AND LOCKS" : "NOTES, VALUES AND LOCKS") + ". UNDO PUTS " + (ss.length > 1 ? "THEM" : "IT") + " BACK.");
}
function copySteps(cut, only) {
  if (!S || !model) return;
  const t = loT(), c = loC(), top = stepTop(t, c), ss = (only || [...lockSet]).filter((q) => q < top).sort((a, b) => a - b), pad = padCtx(t), q = clipOf(model, t, c);
  if (!ss.length) return say("CHOOSE A STEP FIRST: HOLD IT, OR CLICK ITS NUMBER. " + CMDKEY.toUpperCase() + (cut ? "+X CUTS" : "+C COPIES") + " THE CHOSEN STEPS.");
  clipboard = { kind: "steps", t, steps: stepsTake(q, ss, pad) };
  if (cut) { send("w_mark", t, c); for (const m of stepsCut(q, t, c, ss, pad)) send(...m); }
  say((cut ? "CUT " : "COPIED ") + stepsWords(ss) + padOfWords(pad) + ". CHOOSE A STEP, THEN " + CMDKEY.toUpperCase() + "+V PASTES " + (ss.length > 1 ? "THEM FROM THERE ON." : "IT THERE."));
}
function pasteSteps(to) {
  if (!S || !model) return;
  const cb = clipboard, t = loT(), c = loC();
  if (!cb || cb.kind !== "steps") return say("NO STEP IS COPIED YET. CHOOSE A STEP, THEN " + CMDKEY.toUpperCase() + "+C.");
  if (t >= 0 && tr(t).type === 3) return say("AN AUDIO TRACK HAS NO STEPS TO PASTE ONTO.");
  if (to == null && !lockSet.size) return say("CHOOSE THE STEP TO PASTE AT: HOLD IT, OR CLICK ITS NUMBER.");
  const at = to != null ? to : Math.min(...lockSet), top = stepTop(t, c), n = cb.steps.filter((o) => at + o.off < top).length, own = cb.t === t, pad = padCtx(t), byPad = !!pad && cb.steps.some((o) => o.pad !== undefined);
  const lost = cb.steps.reduce((a, o) => a + (at + o.off < top && own && byPad && o.pad !== pad.pitch ? o.locks.length : 0), 0);     // (another pad's own locks on a kit: they stay behind)
  const moved = own ? 0 : cb.steps.reduce((a, o) => a + (at + o.off < top ? o.locks.length : 0), 0);     // (from another track or strip: each carried to the same kind of device here, or dropped: 261, 266)
  send("w_mark", t, c); for (const m of stepsPut(cb.steps, t, c, at, top, own, pad ? { ...pad, q: clipOf(model, t, c), lanes: (model.tracks[t].seq | 0) === 1 } : null, own ? -1 : engT(cb.t), !nbend.old)) send(...m);      // (lanes: a kit under LANES, whose pads keep their own values)
  say("PASTED " + (n > 1 ? n + " STEPS FROM STEP " : "ONE STEP AT STEP ") + (at + 1) + (byPad ? padOfWords(pad) + " IN " : " OF ") + clipName(t, c).toUpperCase() + (n < cb.steps.length ? ". " + (cb.steps.length - n) + " PAST THE CLIP'S END " + (cb.steps.length - n > 1 ? "WERE" : "WAS") + " LEFT" : "")
    + (lost ? ". " + lost + (lost > 1 ? " LOCKS" : " LOCK") + " STAYED BEHIND: THEY NAME ANOTHER PAD'S DEVICES" : "") + (moved ? ". " + (moved > 1 ? "ITS LOCKS GO" : "ITS LOCK GOES") + " ONTO THE SAME KIND OF DEVICE HERE; ONE WHOSE KIND IS NOT HERE IS DROPPED" : "") + ". UNDO PUTS IT BACK.");
}
function copyChosen() {
  if (!S || !model) return;
  if (ui.tab === 1 && lastPick === "notes" && notesCopy(false)) return;      // several notes chosen (587)
  if (arrange && (lastPick === "item" || focusKind === "track") && manyItems().length) return manyCopy(false);
  if (arrange && (lastPick === "item" || focusKind === "track") && arrChosen()) { const it = arrChosen(); return arrCopyItem(it.t, it); }      // an item chosen on the timeline, by a press or a list's row, and nothing pressed since: it is what is copied (361)
  if (stepsOn()) return copySteps(false);
  const ot = shownT(), oc = shownC();                  // a return shown: its own, as its menus' COPY rows (BETA-18-REVIEW A5, 287)
  if (focusKind === "track") return copyTrack(ot);
  if (focusKind === "device" && seldev) return copyDevice();
  if (focusKind === "device") return say("CHOOSE A DEVICE FIRST: PRESS ITS HEADER.");
  copyClip(ot, oc);                                     // (its own words for an empty slot; a named empty clip is copied, as Cmd+X cuts it: BETA-18-REVIEW-6 S10)
}
function pasteChosen() {
  if (!S || !model) return;
  if (proj.noteCopy && proj.noteCopy.cb === clipboard && proj.noteCopy.ac === proj.arrCopy && ui.tab === 1 && !(showMaster && strip >= 0) && (lastPick === "notes" || focusKind === "clip")) return notesPaste();      // notes, copied last (587)
  const itemLast = !!proj.arrCopy && (!clipboard || proj.arrCopy.cb === clipboard);      // (an item copied after anything else: Cmd+V pastes what was copied last, 435)
  if (arrange && (lastPick === "item" || focusKind === "track") && itemLast && showMaster && strip >= 0) return say(SNAME[strip] + " HAS NO ITEMS ON THE TIMELINE: CHOOSE A TRACK, THEN PASTE THE ITEM.");      // (never onto the hidden track: BETA-18-REVIEW-6 S11)
  if (arrange && (lastPick === "item" || focusKind === "track") && itemLast && proj.arrCopy.many) { if (arrWriting()) return say(WRITING_WHY.toUpperCase() + "."); return manyPaste(asnap(Math.round((S.state[9] + S.state[12]) * 16)), 0); }      // several: on the rows they came from
  if (arrange && (lastPick === "item" || focusKind === "track") && itemLast) return arrPaste(sel.t, asnap(Math.round((S.state[9] + S.state[12]) * 16)));      // an item: at the playhead, on the chosen track
  const cb = clipboard;
  if (!cb) return say("NOTHING IS COPIED YET. " + CMDKEY.toUpperCase() + "+C COPIES THE CHOSEN CLIP, TRACK OR DEVICE.");
  if (cb.kind === "steps") return pasteSteps();
  const ot = shownT(), oc = shownC();                  // a return shown: onto it, as its menus' PASTE rows (A5, 287)
  if (cb.kind === "clip") return pasteClip(ot, oc);
  if (cb.kind === "track") return pasteTrack(ot);
  if (showMaster && strip >= 0) return cb.kind === "device" ? loadPresetStrip(cb.entry, strip, true) : say(SNAME[strip] + " HOLDS EFFECTS AND MODULATORS ONLY: WHAT IS COPIED IS NOT ONE.");      // (266)
  if (cb.kind === "kit") return loadKit(cb.kit, sel.t);
  const was = flash && flash.text;
  loadPreset(cb.entry, sel.t);
  if (flash && flash.text !== was) flash.text = flash.text.replace("LOADED YOUR PRESET " + cb.entry.name, "PASTED " + cb.entry.device).replace("WITH YOUR PRESET " + cb.entry.name, "AS IT WAS COPIED").replace("YOUR PRESET " + cb.entry.name, "WHAT WAS COPIED");
}
function forgetMenu(x) {
  const ask = (what, name, go) => () => openMenu(x, 22, "FORGET " + name + "?", [{ label: "YES. THIS CANNOT BE UNDONE", tip: "Your " + what + " " + name + " is deleted from this browser. Projects that used it keep what they took from it",
    pick: () => { go(); keepLibrary(); say("FORGOT YOUR " + what.toUpperCase() + " " + name + "."); } }, { label: "NO, KEEP IT", pick: () => {} }]);
  const items = [...library.presets.map((p) => ({ label: p.name + "  " + (p.device || "PRESET"), tip: "Your preset " + p.name + ", for " + (p.device || "a device"), pick: ask("preset", p.name, () => { library.presets = library.presets.filter((q) => q !== p); }) })),
    ...library.kits.map((k) => ({ label: k.name + "  " + kitWord(k), tip: "Your " + kitWord(k).toLowerCase() + " " + k.name, pick: ask(kitWord(k).toLowerCase(), k.name, () => { library.kits = library.kits.filter((q) => q !== k); }) }))];     // (its own kind, 321)
  if (!items.length) return say("YOU HAVE NO PRESETS OR KITS YET. EDIT > SAVE AS A PRESET MAKES ONE.");
  openMenu(x, 22, "FORGET WHICH?", items.slice(0, 24));
}
function exportLibrary() {
  const np = library.presets.length, nk = library.kits.length;
  if (!np && !nk) return say("YOU HAVE NO PRESETS OR KITS YET. EDIT > SAVE AS A PRESET MAKES ONE.");
  const zip = libraryZip(library);
  hand(new Blob([zip], { type: "application/zip" }), "feverdream-library.zip");
  say("EXPORTED FEVERDREAM-LIBRARY.ZIP: " + np + (np === 1 ? " PRESET AND " : " PRESETS AND ") + nk + (nk === 1 ? " KIT, " : " KITS, ") + Math.max(1, Math.round(zip.length / 1024)) + " KB.");
}
// a library file, or one preset's own text, into the library. false: the bytes are neither
async function importLibrary(bytes) {
  const more = await libraryFrom(bytes);
  if (!more) return false;
  for (const p of more.presets) { const f = presetFor(p); if (f.here || !p.device) { p.device = f.device; p.kind = f.kind; } }
  const np = more.presets.length, nk = more.kits.length;
  merge(library, more); keepLibrary();
  if (np) bopen["YOUR PRESETS"] = true;
  if (nk) bopen["YOUR KITS"] = true;
  say("TOOK IN " + np + (np === 1 ? " PRESET AND " : " PRESETS AND ") + nk + (nk === 1 ? " KIT." : " KITS.") + " THEY ARE IN THE BROWSER. ONE OF THE SAME NAME WAS REPLACED.");
  return true;
}
const libPicker = document.createElement("input");
libPicker.type = "file"; libPicker.accept = ".zip,.json,.fizzsnd,.fizzlib,application/zip,application/json"; libPicker.style.display = "none";
document.body.appendChild(libPicker);
libPicker.addEventListener("change", async () => {
  const f = libPicker.files[0];
  libPicker.value = "";
  if (f && !(await importLibrary(new Uint8Array(await f.arrayBuffer())))) say("THAT FILE HOLDS NO FEVERDREAM PRESETS OR KITS. NOTHING WAS CHANGED.");
});
function hand(blob, name) {                             // a file for the person to keep
  const a = document.createElement("a"), url = URL.createObjectURL(blob);
  a.href = url; a.download = name;
  document.body.appendChild(a); a.click(); a.remove();
  setTimeout(() => URL.revokeObjectURL(url), 10000);
}
// The song as a sound file. A second copy of the engine plays the project as fast as it can, away from the speakers:
// the arrangement from its first bar to its last if it holds anything, else eight bars of what each track is playing.
// stems: a file for each track and return instead, all as long, from what each gives the master (docs/M0-AUDIT.md 579, 580)
function renderCallOff() { renderStop = true; }
let rendering = false, renderStop = false;              // renderStop: called off, by Esc or the FILE menu
// A stem's WAV file made as it is rendered (docs/M0-AUDIT.md 599): its frames go into pieces of two megabytes, each handed to the browser as a Blob, which need not keep it in
// memory, so a long song's ten stems are never all held here. Its length is known beforehand
class StemFile {
  constructor(frames) { this.frames = frames; this.parts = []; this.size = 0; this.crc = 0; this.buf = new Float32Array(1 << 19); this.at = 0; this.done = 0; this.put8(wavHead(frames * 2, 44100, 2)); }
  put8(u8) { this.crc = crc32(u8, this.crc); this.parts.push(new Blob([u8])); this.size += u8.length; }
  flush() { if (this.at) { this.put8(new Uint8Array(this.buf.buffer.slice(0, this.at * 4))); this.at = 0; } }
  block(f, o) { for (let i = 0; i < 128 && this.done < this.frames; i++, this.done++) { this.buf[this.at++] = f ? f[o + i] : 0; this.buf[this.at++] = f ? f[o + 128 + i] : 0; if (this.at === this.buf.length) this.flush(); } }
  end() { while (this.done < this.frames) this.block(null, 0); this.flush(); return this; }
}
async function songEngine(bytes) {                      // a second engine with the project in it, its sounds too: { x, run, song, lost }
  const x = startEngine(new WebAssembly.Module(await (await fetch("./fd.wasm")).arrayBuffer()), extDevices).x;      // with the same devices from outside as the engine that plays
  const tx = sender(x), run = (f, ...a) => { const m = command(f, a); return tx(m.name, m.k, m.blob); };       // given the same commands
  run.back = (f, ...a) => { const m = command(f, a); return tx(m.name, m.k, m.blob, FLAG_CONT | FLAG_BACK); };      // (a sound given back to where it was: sendBack)
  if (!run("w_load", bytes).ok) throw new Error("THE PROJECT WOULD NOT LOAD");
  const song = fromSnapshot(utf8.decode(bytes)), lost = await renderSounds(x, run, song);
  return { x, run, song, lost };
}
const lackWords = (lost) => lost.length ? " " + lost.length + (lost.length === 1 ? " SOUND" : " SOUNDS") + " COULD NOT BE HAD AND " + (lost.length === 1 ? "IS" : "ARE") + " NOT IN IT: " + lost.join(", ").slice(0, 60) + "." : "";
// The loop's bars as sound (docs/M0-AUDIT.md 732): played from bar 1 by a second engine, so what rings into them is in them, and only their own frames kept: no tail. To a file:
// the way out, stereo, at full level. To an audio track: what every track and return gives the master, before the master's effects, in the one channel such a track plays, as loud as
// the two were. What was asked for is held here as it was asked (q), so a loop moved or another project opened meanwhile changes nothing of it
const OUTLATE = 64, HOST_TAKES = 81 * 1048576 - 4096;    // the way out is that many frames late (core/core.h FD_OUT_LATE); the longest message a host takes (plat/net/net.h NET_MSG_MAX, 725), less what goes before the sound: the one place this page holds it
let renderQ = null;                                     // asked for, its project's text not here yet: { to, a, n, t, fresh, proj, name, since }
const tooMuch = (n, host = engine) => !!host && Math.round(secOf(n) * 44100) * 4 > HOST_TAKES;      // n sixteenths of one channel: more than the engine's host takes at once
function renderAsk(q) {
  if (rendering || (renderQ && performance.now() - renderQ.since < 10000)) return say("A RENDER IS ALREADY BEING MADE. ESC, OR THE FILE MENU, CALLS IT OFF.");
  if (q.to === "track" && tooMuch(q.n)) return say("THAT IS MORE SOUND THAN " + engineName() + " TAKES IN ONE PIECE: UP TO " + Math.floor(HOST_TAKES / 176400) + " SECONDS. MAKE THE LOOP SHORTER, OR RENDER IT TO A WAV FILE.");
  renderQ = { ...q, proj, name: q.name || stretchName(q.a, q.n), since: performance.now() };
  say("RENDERING " + renderQ.name + "...");
  node.port.postMessage({ save: "render" });
}
// q's frames from an engine with the song in it. Gives { L, R, peak, all: how loud in the two channels }, or null: called off. sink: takes each piece in place of L and R
async function renderFrames({ x, run, song }, q, words, sink = null) {
  const file = q.to === "wav", s16 = 15 / (song.bpm || 120) * 44100, n = Math.round(q.n * s16), from = Math.round(q.a * s16) + (file ? OUTLATE : 0), end = from + n, stems = file ? 0 : x.w_stems(1);
  run("w_metro", 0); run("w_master", 0.8);
  run("w_arrloop", 0, 0); run("w_arrseek", 0); run("w_arrmode", 1); run("w_play", 1);
  const L = sink ? null : new Float32Array(n), R = sink ? null : new Float32Array(n), l = new Float32Array(128), r = new Float32Array(128);
  let peak = 0, all = 0;
  for (let i = 0, at = 0; at < end; i++, at += 128) {
    if (renderStop) return null;
    const p = x.w_render(128);
    if (at + 128 > from) {
      const f = new Float32Array(x.memory.buffer, file ? p : stems, file ? 256 : 2560);
      l.fill(0); r.fill(0);
      for (let k = 0; k < f.length; k += 256) for (let j = 0; j < 128; j++) l[j] += f[k + j], r[j] += f[k + 128 + j];
      const j0 = Math.max(0, from - at), j1 = Math.min(128, end - at);
      for (let j = j0; j < j1; j++) { peak = Math.max(peak, Math.abs(l[j]), Math.abs(r[j])); all += l[j] * l[j] + r[j] * r[j]; }
      if (sink) sink(l, r, j0, j1); else { L.set(l.subarray(j0, j1), at + j0 - from); R.set(r.subarray(j0, j1), at + j0 - from); }
    }
    if (i % 500 === 499) { say(words + " " + Math.round(at / end * 100) + " PERCENT"); await new Promise((d) => setTimeout(d, 0)); }
  }
  return { L, R, peak, all, n };
}
function oneChannel({ L, R, all }) {                    // the two as one, as loud as they were: a sound far to one side loses half its loudness in the sum, and gets it back; at most four times as high, so what all but cancels is not blown up
  const M = new Float32Array(L.length); let one = 0;
  for (let i = 0; i < M.length; i++) { M[i] = (L[i] + R[i]) / 2; one += 2 * M[i] * M[i]; }
  const g = one > 0 ? Math.min(4, Math.sqrt(all / one)) : 1;
  for (let i = 0; i < M.length; i++) M[i] *= g;
  return M;
}
async function renderLoop(bytes) {
  const q = renderQ; renderQ = null;
  if (!q) return;
  if (q.proj !== proj) return otherSaid("NOTHING WAS RENDERED");
  rendering = true; renderStop = false;
  try {
    const e = await songEngine(bytes), w = "RENDERING " + q.name + "...", many = q.name.startsWith("BARS");
    if (q.proj !== proj) return otherSaid("NOTHING WAS RENDERED");       // (its sounds are asked of the engine, which holds another's by now)
    if (q.to === "station") return await rxScene(e, q, w);      // a scene, for a station of a BAD RECEPTION (23-badrec.js)
    const parts = []; let buf = new Int16Array(1 << 19), o = 0;
    const flush = () => { if (o) { parts.push(new Blob([buf.slice(0, o)])); o = 0; } }, c16 = (v) => Math.round(Math.max(-1, Math.min(1, v)) * 32767);
    const got = await renderFrames(e, q, w, q.to === "wav" ? (l, r, a, b) => { for (let j = a; j < b; j++) { buf[o++] = c16(l[j]); buf[o++] = c16(r[j]); if (o === buf.length) flush(); } } : null);
    if (!got) return say("THE RENDER IS CALLED OFF. NOTHING WAS " + (q.to === "wav" ? "SAVED." : "PUT ON A TRACK."));
    if (got.peak < 1e-4) return say("NOTHING SOUNDS IN " + q.name + ": NOTHING WAS RENDERED." + lackWords(e.lost));
    if (q.to === "wav") {
      flush();
      const h = new DataView(new ArrayBuffer(44)), str = (at, t) => { for (let i = 0; i < t.length; i++) h.setUint8(at + i, t.charCodeAt(i)); }, size = got.n * 4;
      str(0, "RIFF"); h.setUint32(4, 36 + size, true); str(8, "WAVEfmt "); h.setUint32(16, 16, true); h.setUint16(20, 1, true); h.setUint16(22, 2, true);
      h.setUint32(24, 44100, true); h.setUint32(28, 176400, true); h.setUint16(32, 4, true); h.setUint16(34, 16, true); str(36, "data"); h.setUint32(40, size, true);
      const base = (e.song.name || "feverdream").toLowerCase().replace(/[^a-z0-9-]+/g, "-").replace(/^-+|-+$/g, "") || "feverdream", name = base + "-" + q.name.toLowerCase().replace(" ", "-") + ".wav";
      hand(new Blob([h.buffer, ...parts], { type: "audio/wav" }), name);
      return say("SAVED " + q.name + " AS " + name.toUpperCase() + ": " + (got.n / 44100).toFixed(1) + " SECONDS." + lackWords(e.lost));
    }
    const M = oneChannel(got);
    await new Promise((d) => setTimeout(d, 250));       // (what the engine said while this was busy is heard first: a tempo changed, another project opened)
    if (q.proj !== proj) return otherSaid("NOTHING WAS PUT IN IT");
    renderLand(q, M, e.song.bpm || 120, many, lackWords(e.lost));
  } catch (err) { say("COULD NOT RENDER: " + String(err.message || err).toUpperCase().slice(0, 60)); } finally { rendering = false; }
}
function renderLand(q, M, bpm, many, lack) {            // the sound onto its track, at the loop's start as it was asked
  const t = q.t, no = (w) => say(w + " NOTHING WAS PUT ON IT.");
  if (arrWriting()) return say(WRITING_WHY.toUpperCase() + ". NOTHING WAS PUT ON THE TRACK.");
  if (Math.abs(S.state[1] - bpm) > 0.01) return say("THE TEMPO WAS CHANGED WHILE " + q.name + (many ? " WERE" : " WAS") + " RENDERED: THE SOUND NO LONGER FITS. RENDER AGAIN.");
  if (q.fresh ? tr(t).type !== 4 : tr(t).type !== 3) return no(q.fresh ? "TRACK " + (t + 1) + " IS NOT EMPTY ANY MORE." : trackName(t) + " IS NOT AN AUDIO TRACK ANY MORE.");
  const lay = () => audioInto(t, { c: -1, why: "line", at: q.a, join: q.fresh ? 1 : 0 }, q.name, (place) => putSound(t, place, M, q.name), "") && Object.assign(proj.layWaits[proj.layWaits.length - 1], { then: (w) => {
    const k = arrParse()[t].filter((i) => i.at >= q.a && i.own).sort((a, b) => a.at - b.at).slice(0, w.ans.result);
    manySet(k.map((i) => ({ t, at: i.at }))); if (k[0]) { auUsed(t, k[0].clip); ui.tab = 1; }
    say(q.name + (many ? " ARE" : " IS") + " ONE SOUND ON " + trackName(t) + (k.length > 1 ? ", IN " + k.length + " CLIPS" : "") + ", IN ONE CHANNEL. MUTE OR CUT THE CLIPS IT WAS MADE FROM, OR YOU HEAR THEM TWICE." + lack);
  } });
  gest.begin();
  if (!q.fresh) return void lay();
  send("w_tracktype", t, 3); whenDone(lay);
}
async function exportWav(bytes, stems = false) {
  if (rendering) return say("A RENDER IS ALREADY BEING MADE. ESC, OR THE FILE MENU, CALLS IT OFF.");
  rendering = true; renderStop = false;
  try {
    say("GATHERING THE SONG'S SOUNDS...");
    const forProj = proj, { x, run, song, lost } = await songEngine(bytes);
    if (forProj !== proj) return otherSaid("NOTHING WAS EXPORTED");       // (its sounds are asked of the engine, which holds another's by now)
    let end = 0;
    for (const k of song.tracks) { const it = k.items || [], ar = k.arr || []; for (let i = 0; i + 3 < it.length; i += 4) end = Math.max(end, Math.ceil((it[i] + it[i + 1]) / 16)); for (let i = 0; i + 2 < ar.length; i += 3) end = Math.max(end, ar[i] + ar[i + 1]); }
    const bpm = song.bpm || 120, bars = end || 8, solo = song.tracks.some((k) => k.solo);
    run("w_metro", 0);                                    // (the metronome is for playing along, not for the file)
    if (stems) for (let t = 0; t < 8; t++) if (song.tracks[t].solo) run("w_solo", t, 0);
    run("w_master", 0.8);                                  // at full level, 0 dB, always: the master's level is the volume one listens at, and is not the file's (the owner, 581)
    if (end) { run("w_arrloop", 0, 0); run("w_arrseek", 0); run("w_arrmode", 1); run("w_play", 1); }
    else { let any = false; for (let t = 0; t < 8; t++) { const c = tr(t).clip; if (c >= 0) { run("w_launch", t, c); any = true; } } if (!any) run("w_play", 1); }
    const main = Math.ceil(bars * 240 / bpm * 44100 / 128), total = main + Math.ceil(44100 * 3 / 128), NS = stems ? 10 : 1;
    const snd = new Array(NS).fill(null), files10 = new Array(NS).fill(null), top = new Float32Array(NS), from = stems ? x.w_stems(1) : 0;       // each a left and a right as one piece, kept from the first block that sounds
    let last = 0;                                         // the last frame that sounds, in any of them
    for (let i = 0; i < total; i++) {
      if (renderStop) return say("THE EXPORT IS CALLED OFF. NOTHING WAS SAVED.");
      if (i === main) run("w_play", 0);                 // the last notes and the echoes ring out
      const at = x.w_render(128), f = new Float32Array(x.memory.buffer, stems ? from : at, NS * 256);
      for (let k = 0; k < NS; k++) {
        let pk = 0;
        for (let j = k * 256; j < k * 256 + 256; j++) { const a = f[j] < 0 ? -f[j] : f[j]; if (a > pk) pk = a; }
        if (pk > top[k]) top[k] = pk;
        if (pk >= 1e-4) last = i + 1;
        if (stems) {                                    // written as it is made, from the first block that sounds, with the silence before it
          if (!pk && !files10[k]) continue;
          if (!files10[k]) { files10[k] = new StemFile(total * 128); for (let z = 0; z < i; z++) files10[k].block(null, 0); }
          files10[k].block(f, k * 256); continue;
        }
        if (!pk) continue;
        if (!snd[k]) snd[k] = new Float32Array(total * 256);
        snd[k].set(f.subarray(k * 256, k * 256 + 128), i * 128); snd[k].set(f.subarray(k * 256 + 128, k * 256 + 256), (total + i) * 128);
      }
      if (i % 500 === 499) { say("RENDERING THE SONG... " + Math.round(i / total * 100) + " PERCENT"); await new Promise((r) => setTimeout(r, 0)); }
    }
    const n = Math.max(main, last) * 128, secs = (n / 44100).toFixed(1), what = end ? end + (end === 1 ? " BAR" : " BARS") + " OF THE ARRANGEMENT" : "8 BARS OF THE SESSION";       // no need to keep the silence after the tail
    const lack = lackWords(lost);
    if (stems) {
      const name = (song.name || "feverdream").toLowerCase().replace(/[^a-z0-9-]+/g, "-").replace(/^-+|-+$/g, "") || "feverdream", files = [];
      for (let k = 0; k < NS; k++) {
        if (!files10[k] || top[k] < 1e-4) continue;
        const label = k < 8 ? (k + 1) + " " + trackName(k) : trackName(7 - k), q = files10[k].end();
        files.push({ name: name + "-stems/" + label.replace(/[^A-Za-z0-9 _-]+/g, "_").trim() + ".wav", parts: q.parts, size: q.size, crc: q.crc });
      }
      if (!files.length) return say("NOTHING TO EXPORT: NO TRACK MAKES A SOUND." + lack);
      hand(new Blob(zipParts(files), { type: "application/zip" }), name + "-stems.zip");
      return say("EXPORTED " + files.length + (files.length === 1 ? " STEM" : " STEMS") + " AS " + name.toUpperCase() + "-STEMS.ZIP, " + (total * 128 / 44100).toFixed(1) + " SECONDS EACH: " + what + "." + lack);
    }
    const L = snd[0] ? snd[0].subarray(0, n) : new Float32Array(n), R = snd[0] ? snd[0].subarray(total * 128, total * 128 + n) : L;
    const wav = new DataView(new ArrayBuffer(44 + n * 4)), str = (at, t) => { for (let i = 0; i < t.length; i++) wav.setUint8(at + i, t.charCodeAt(i)); };
    str(0, "RIFF"); wav.setUint32(4, 36 + n * 4, true); str(8, "WAVEfmt "); wav.setUint32(16, 16, true); wav.setUint16(20, 1, true); wav.setUint16(22, 2, true);
    wav.setUint32(24, 44100, true); wav.setUint32(28, 44100 * 4, true); wav.setUint16(32, 4, true); wav.setUint16(34, 16, true); str(36, "data"); wav.setUint32(40, n * 4, true);
    let peak = 0;
    for (let i = 0; i < n; i++) {
      const l = Math.max(-1, Math.min(1, L[i])), r = Math.max(-1, Math.min(1, R[i]));
      peak = Math.max(peak, Math.abs(l), Math.abs(r));
      wav.setInt16(44 + i * 4, Math.round(l * 32767), true); wav.setInt16(46 + i * 4, Math.round(r * 32767), true);
    }
    hand(new Blob([wav.buffer], { type: "audio/wav" }), "feverdream.wav");
    say("EXPORTED " + secs + " SECONDS AS FEVERDREAM.WAV: " + what + (solo ? ", THE SOLOED TRACK ALONE" : "") + ", PEAK " + Math.round(peak * 100) + " PERCENT." + lack);
  } catch (err) { say("COULD NOT EXPORT: " + String(err.message || err).toUpperCase().slice(0, 60)); } finally { rendering = false; }
}
// Every sound a project plays, into a second engine that has none of them: what this page holds, and where the engine is
// the Move's, the files there, asked of it as the zip export asks. Gives the names of those that could not be had
async function renderSounds(x, run, song) {
  const lost = [], zones = new Map(), was = new Map();
  const far = async (t, slot) => { try { const r = await fetch("./sound/" + t + "/" + slot, { cache: "no-store" }); return r.ok ? await r.arrayBuffer() : null; } catch { return null; } };
  const blob = (b) => { const u = new Uint8Array(b.buffer, b.byteOffset, b.byteLength), p = x.w_blob(u.length); if (p) new Uint8Array(x.memory.buffer, p, u.length).set(u); return p; };
  const str = (p) => { const m = new Uint8Array(x.memory.buffer); let e = p; while (m[e]) e++; return utf8.decode(m.subarray(p, e)); };
  const multi = async (t, kind, txt, get) => {            // an instrument of many recordings, as the page hands one to its own engine (multiHand, zonesHand)
    const text = new TextEncoder().encode(txt), k = blob(text) ? x.w_multi_begin(t, kind, text.length) : -1, want = [];
    for (let i = 0; i < k; i++) want.push(str(x.w_multi_want(t, i)));
    for (let i = 0; i < k; i++) { const d = await get(want[i]); if (!d || !blob(d.data) || !x.w_multi_put(t, i, d.frames, d.ch, d.rate || 44100)) lost.push(nameOf(want[i])); }
    if (k >= 0) x.w_multi_commit(t);
    return k >= 0;
  };
  for (const r of refsOf(song)) {
    if (r.zone) { if (!zones.has(r.t)) zones.set(r.t, []); zones.get(r.t).push(r); continue; }
    const src = song.tracks[r.t].devices.find((d) => d.role === "src"), mine = userSamples.get(r.t + ":" + r.slot), key = r.t + ":" + r.slot;
    if (song.tracks[r.t].type === 0 && isInstrument(r.ref)) continue;
    let q = null;
    if (engine) {
      const again = song.tracks[r.t].type + " " + r.ref;  // (a file played at several places is fetched once)
      if (!was.has(again)) { const ab = await far(r.t, r.slot); let d = null; try { d = ab && await decodeSound(ab, !!src && src.type === 31, sndSecs(song.tracks[r.t])); } catch {} was.set(again, d && { data: d.data, name: nameOf(r.ref), ch: d.ch, rate: d.rate || 0 }); }
      q = was.get(again);
    }
    if (!q && mine) q = { data: new Float32Array(mine.data), name: mine.name, ch: mine.ch, rate: mine.rate || 0 };
    if (radioT(song.tracks[r.t])) { if (!q || !run.back("w_sample", r.t, r.slot, q.data, q.name, q.ch).ok) lost.push(nameOf(r.ref) || key); continue; }      // (a station's: as long as the project says it is. One that is missing is a gap)
    if (!q || !run("w_sample", r.t, r.slot, q.data, q.name, q.ch, q.rate).ok) { lost.push(nameOf(r.ref) || key); run("w_sample", r.t, r.slot, new Float32Array(64), ""); }      // (silent, and named: an engine plays one of its own sounds where a file is missing)
  }
  for (const [t, l] of zones) {                           // ZONES: each zone's sound by its name
    const by = new Map(l.map((r) => [r.ref, r]));
    await multi(t, 0, l.map((r) => "<region> fd_zone=" + r.slot + " fd_sample=" + r.ref + "\n").join(""), async (ref) => {
      if (!engine) { const z = await zoneData(ref); return z && { data: z.data.slice(0, z.n * z.ch), frames: z.n, ch: z.ch, rate: z.rate }; }
      const r = by.get(ref), ab = r ? await far(t, r.slot) : null; return ab ? instDecode(ab, pcmOf, 2880000) : null;
    });
  }
  for (let t = 0; t < 8; t++) {                           // MULTI: its instrument's file and the recordings that names
    const d = song.tracks[t].type === 0 && song.tracks[t].devices.find((q) => q.role === "src"), y = d && CAT.byType.get(d.type), path = d && d.path;
    if (!y || y.panel !== "multi" || !path || !isInstrument(path)) continue;
    let src = muSrc.get(path) || keptSrc(path);
    if (!src && engine) for (const p of [0, 3]) { const root = (libCache.get("i" + p + ":") || {}).dir; if (root && path.startsWith(root + "/")) src = farSrc(p, path.slice(root.length + 1)); }
    const txt = src ? await instText(src.main, src.get) : null, dir = src && src.main.includes("/") ? src.main.slice(0, src.main.lastIndexOf("/")) : "";
    if (!txt || !(await multi(t, instKind(src.main), txt, async (w) => { const ab = await src.get(instResolve(dir, w)); return ab ? instDecode(ab, pcmOf, 2880000) : null; }))) lost.push(instLabel(path));
  }
  return [...new Set(lost)];
}
// MIDI devices of this computer, where the browser has Web MIDI. What comes in goes to the engine named by the device
// it came from: the engine plays it on every track that hears it (a track's MIDI From and Monitor, and the control
// channel, which plays the chosen track). What a track sends out (its MIDI To) goes to its device, or to every one
let midi = null, midiN = 0;
const MIDI_MOVE = "MOVE";                               // (core/core.h FD_MIDI_MOVE: the Move's own USB socket)
const MIDI_FM1 = "FM-1 MIDI IN";                        // (core/core.h FD_MIDI_FM1: the FM-1 control surface's MIDI jack, heard only by a track that chose it)
const portName = (p) => String((p && p.name) || "MIDI").replace(/[^ -~]/g, "").trim().slice(0, 23) || "MIDI";     // a device as a track keeps it: 23 plain letters at most
const midiIns = () => (midi ? [...midi.inputs.values()].map(portName) : []);
const midiOutNames = () => (midi ? [...midi.outputs.values()].map(portName) : []);
const devWord = (name) => name === MIDI_MOVE ? "MOVE'S USB PORT" : String(name).toUpperCase();
function onMidi(e) {
  if (fm1here && fm1here.owns(e.target)) return;       // the FM-1 that plays the Move from this computer: its panel is not notes
  const st = e.data[0] & 0xf0, d1 = e.data[1], d2 = e.data[2], src = portName(e.target);
  if (!S || ((view !== "main" || edit) && st !== 0x80 && !(st === 0x90 && !d2))) return;      // (a key let go is let go whatever is open by then: it would stay down, 815)
  // The engine decides which tracks play it. Under TUMBLE the chosen track takes a key as a note thrown in, not
  // played: it is left out of the count
  const chosen = S.seq[sel.t] === 2 ? -1 : sel.t;
  if (st === 0x90 && d2 > 0) {
    notePlayed(d1); handDown(sel.t, d1, d2);
    if (tr(sel.t).type === 2 && d1 >= 36 && d1 < 52) send("w_padsel", sel.t, d1 - 36);
    if (S.seq[sel.t] === 2) dropNote(sel.t, d1);
    send("w_midiin", chosen, e.data[0], d1, d2, src);
  } else if (st === 0x80 || (st === 0x90 && d2 === 0)) { handUp(sel.t, d1); send("w_midiin", chosen, 0x80 | (e.data[0] & 15), d1, 0, src); }
  else if (st === 0xe0 || st === 0xd0 || st === 0xa0 || (st === 0xb0 && (d1 === 1 || d1 === 11 || (d1 < 120 && ccHeard())))) send("w_midiin", chosen, e.data[0], d1, d2 || 0, src);     // the pitch wheel, pressure, the mod wheel, expression: what the expression mapper follows. Any other controller only where a MIDI effect from outside may ask for it (806)
}
const ccHeard = () => !!model && model.tracks.some((T) => T.devices.some((d) => d.role === "midi" && d.uid));
// a message as a port takes it: only as many bytes as its kind has (pressure has two, a clock one), or the port refuses it
const midiBytes = (st, d1, d2) => st >= 0xf0 ? [st] : (st & 0xe0) === 0xc0 ? [st, d1] : [st, d1, d2];
// the outputs a track's notes go to: its MIDI To's device, or every one ("" or the clock); the Move's own socket is none of this page's
function outsFor(t) {
  if (!midi) return [];
  const to = t >= 0 && t < 8 && model && model.tracks[t] ? model.tracks[t].mto || "" : "";
  if (to === MIDI_MOVE) return [];
  return [...midi.outputs.values()].filter((o) => !to || portName(o) === to);
}
// Notes on their way out of this page's own engine, five numbers each: the frame of its block, three bytes, the
// track. It is sent to sound when that frame is heard, not when the message happened to arrive here.
function midiSend(q, at) {
  if (!midi || !ac) return;
  let base = performance.now();
  try { const ts = ac.getOutputTimestamp(); base = ts.performanceTime + (at - ts.contextTime) * 1000; } catch { base += (at - ac.currentTime) * 1000 + (ac.outputLatency || 0) * 1000; }
  for (let i = 0; i + 4 < q.length + 1; i += 5) for (const out of outsFor(q[i + 4] === 255 ? -1 : q[i + 4])) { try { out.send(midiBytes(q[i + 1], q[i + 2], q[i + 3]), Math.max(performance.now(), base + q[i] / 44.1)); } catch {} }
}
// Notes the Move's engine sends to a device of this computer: each held a fixed 30 ms, so the network's wobble does not
// show as uneven timing (the synth sounds that much after the Move)
const MIDI_HOLD = 30;
function midiPage(b) {
  if (!midi) return;
  const at = performance.now() + MIDI_HOLD;
  for (let i = 0; i + 3 < b.length; i += 4) for (const out of outsFor(b[i])) { try { out.send(midiBytes(b[i + 1], b[i + 2], b[i + 3]), at); } catch {} }
}
const midiOuts = () => (midi ? [...midi.outputs.values()].length : 0);
async function midiOn(quiet = false) {
  // a browser lets a page use MIDI only over a secure connection (HTTPS, or this computer itself): the Move serves plain HTTP
  if (!navigator.requestMIDIAccess) { say(!window.isSecureContext ? "THE BROWSER KEEPS MIDI FROM A PAGE THAT IS NOT ON HTTPS. IN CHROME OR BRAVE, LET " + location.origin.toUpperCase() + " IN AT CHROME://FLAGS, \"INSECURE ORIGINS TREATED AS SECURE\"." : "THIS BROWSER HAS NO WEB MIDI. CHROME AND EDGE DO, AND ON AN IPHONE OR IPAD A WEB MIDI BROWSER APP."); return false; }
  if (midi) return true;
  try {
    midi = await navigator.requestMIDIAccess();
    const hook = () => { midiN = 0; for (const inp of midi.inputs.values()) { midiN++; inp.onmidimessage = onMidi; } };
    hook(); midi.onstatechange = hook;
    if (!quiet) say(midiN ? "LISTENING TO " + midiN + " MIDI INPUT" + (midiN > 1 ? "S" : "") + ". EACH TRACK'S MIDI FROM SAYS WHICH IT HEARS." : "NO MIDI INPUT IS PLUGGED IN YET. PLUG ONE IN AND IT WILL BE HEARD.");
    return true;
  } catch { if (!quiet) say("MIDI WAS NOT ALLOWED."); return false; }
}
// a track's light: MIDI from outside came in for it in the last 150 ms (the engine counts what each track hears)
const heardSeen = new Array(8).fill(-1), heardAt = new Array(8).fill(-1e9);
function heardLit(t) {
  const n = S && S.state.length > 180 + t ? S.state[180 + t] : 0;
  if (n !== heardSeen[t]) { if (heardSeen[t] >= 0) heardAt[t] = now; heardSeen[t] = n; }
  return now - heardAt[t] < 150;
}
// a name too long for its place ends in "..."
const dots = (s, w) => { s = String(s); if (tw(s) <= w) return s; let t = s; while (t.length > 1 && tw(t + "...") > w) t = t.slice(0, -1); return t.trimEnd() + "..."; };
// MIDI From's source and MIDI To's device: the devices there are, in a list. Picking one opens the channel list after it
async function midiDevMenu(t, which, x, y) {
  await midiOn(true);                                  // (the browser asks once whether the page may use MIDI)
  const name = trackName(t), k = model.tracks[t], cur = (which ? k.mto : k.mfrom) || "";
  const here = which ? midiOutNames() : midiIns(), seen = new Set(here);
  const pick = (dev, words) => () => { send("w_mididev", t, which, dev); say(name + (which ? "'S NOTES GO TO " : " HEARS ") + words + "."); setTimeout(() => midiChMenu(t, which, x, y), 0); };
  const items = [{ label: which ? "EVERY OUTPUT" : "ALL INS", on: !cur, tip: which ? "Every MIDI output there is: the Move's socket and this computer's devices" : "Every device: the Move's socket and this computer's", pick: pick("", which ? "EVERY OUTPUT" : "EVERY DEVICE") }, { sep: true }];
  if (engine && engine.host === "move" && !which) items.push({ label: "FM-1 MIDI IN", on: cur === MIDI_FM1, tip: "The MIDI jack of the FM-1 that plays Feverdream (MENU, FM-1). Only a track that chooses it hears it", pick: pick(MIDI_FM1, "THE FM-1'S MIDI IN") });
  if (engine) items.push({ label: "MOVE'S USB PORT", on: cur === MIDI_MOVE, tip: which ? "The USB socket on the Move: a synth plugged in there. Exact timing" : "A keyboard plugged into the Move itself", pick: pick(MIDI_MOVE, "THE MOVE'S USB PORT") });
  for (const d of here) items.push({ label: dots(d.toUpperCase(), 150), on: cur === d, tip: d + (engine ? ", plugged into this computer" + (which ? ". Its notes arrive about 30 ms after the Move sounds" : "") : ""), pick: pick(d, d.toUpperCase()) });
  if (cur && cur !== MIDI_MOVE && !seen.has(cur)) items.push({ label: dots(cur.toUpperCase(), 110) + "  NOT HERE", on: true, tip: cur + " was chosen and is not connected now. It is kept: the track carries on when it comes back", pick: () => {} });
  if (!midi) items.push({ label: "LET THIS PAGE USE MIDI", tip: "The browser asks once", pick: () => midiOn() });
  if (!which) {                                          // and other tracks' notes, which play this one as well (each on or off; ROUTES' ITS NOTES ALSO PLAY)
    const from = notesFrom(t), others = [0, 1, 2, 3, 4, 5, 6, 7].filter((i) => i !== t && tr(i).type !== 4 && tr(i).type !== 3);
    if (others.length) items.push({ sep: true });
    for (const i of others) {
      const on = from.includes(i), far = trackName(i);
      items.push({ label: "NOTES OF " + (i + 1) + " " + far, on, tip: on ? far + "'s notes also play " + name + ". Click to stop that" : "Let " + far + "'s clips and pads play " + name + " as well",
        pick: () => { send("w_route", i * 4 + 1, t * 4, on ? 0 : 2); say(on ? far + "'S NOTES NO LONGER PLAY " + name + "." : far + "'S NOTES NOW ALSO PLAY " + name + "."); } });
    }
  }
  openMenu(x, y, name + (which ? "'S MIDI TO" : "'S MIDI FROM"), items);
}
// The FM-1 control surface (core/fm1.h): an FM-1 running RemoteFM1's Wi-Fi build plays Feverdream on the Move, and the
// Move draws on its screen. The menu's row is the Move's Setup row FM-1; its word is the link as the Move has it
function fm1Item(s) {
  const v = s[16 + 8 * 20 + 1] | 0, on = (v & 1) > 0, st = v >> 1, word = !on ? "OFF" : st === 3 ? "ON" : st === 2 ? "CONNECTING" : "LOOKING";
  return { label: "FM-1 " + word, on, tip: !on ? "FM-1: off. Click to have the Move look for an FM-1 running RemoteFM1's Wi-Fi build, on the same network, and play Feverdream from it"
    : st === 3 ? "FM-1: connected. Its keys, buttons and knobs play Feverdream, and its screen shows Feverdream's views. Click to let it go" : "FM-1: on, looking for one on Wi-Fi, or one a page's computer has (FM-1 ON THIS COMPUTER). Click to stop looking",
    pick: () => { send("w_fm1", on ? 0 : 1); say(on ? "FM-1 OFF." : "FM-1 ON. THE MOVE LOOKS FOR AN FM-1 ON WI-FI."); } };
}
// An FM-1 on this computer (js/fm1relay.js): RemoteFM1's own USB or Bluetooth build, plugged into or paired with this
// computer, plays Feverdream on the Move through this page, as one on Wi-Fi does. On by itself where the browser already
// lets the page use MIDI with SysEx, unless it was switched off here; the row asks the browser once
let fm1here = null;
const FM1_HERE_KEY = "fd-fm1-here";
async function fm1Auto() {
  if (fm1here || localStorage.getItem(FM1_HERE_KEY) === "0" || !(await Fm1Relay.allowed())) return;
  fm1Start(false);
}
async function fm1Start(ask) {
  if (!fm1here) {
    fm1here = new Fm1Relay((b) => node && node.port.postMessage({ fm1: Uint8Array.from(b) }), say);
    addEventListener("pagehide", () => { if (fm1here) fm1here.stop(); });        // the page closing: the FM-1's own screens back at once
  }
  const ok = await fm1here.start(ask);
  if (!ok) {
    fm1here = null;
    if (ask) say(!navigator.requestMIDIAccess ? (!window.isSecureContext ? "THE BROWSER KEEPS MIDI FROM A PAGE THAT IS NOT ON HTTPS. IN CHROME OR BRAVE, LET " + location.origin.toUpperCase() + " IN AT CHROME://FLAGS, \"INSECURE ORIGINS TREATED AS SECURE\", THEN RELOAD." : "THIS BROWSER HAS NO WEB MIDI. CHROME AND EDGE DO.")
      : "THE BROWSER DID NOT LET THIS PAGE USE MIDI WITH SYSEX, SO IT CANNOT TALK TO AN FM-1.");
    return false;
  }
  localStorage.setItem(FM1_HERE_KEY, "1");
  if (S && !(S.state[16 + 8 * 20 + 1] & 1)) send("w_fm1", 1);      // the Move's own FM-1 row on, or it takes no FM-1 at all
  return true;
}
function fm1HereItem() {
  const on = !!fm1here, name = on && fm1here.name;
  return { label: "FM-1 ON THIS COMPUTER" + (on ? (name ? ": " + dots(name.toUpperCase(), 80) : ": LOOKING") : ""), on,
    tip: !on ? "Off. Click to let an FM-1 plugged into this computer by USB, or paired over Bluetooth MIDI, play Feverdream on the Move through this page. It runs RemoteFM1's own build, not the Wi-Fi one. The browser asks once to let the page use MIDI with SysEx"
      : name ? "Connected: " + name + " plays Feverdream on the Move through this page. Keep this page open. Click to let it go" : "On: looking for an FM-1 running RemoteFM1 on this computer's MIDI ports. Click to stop looking",
    pick: async () => {
      if (on) { fm1here.stop(); fm1here = null; localStorage.setItem(FM1_HERE_KEY, "0"); say("FM-1 ON THIS COMPUTER: OFF."); }
      else if (await fm1Start(true)) say("FM-1 ON THIS COMPUTER: ON. LOOKING FOR ONE ON USB OR BLUETOOTH MIDI.");
    } };
}
// a track's notes out as MPE (core/core.h, FD_MPE): each on a channel of its own, 2 to 16, with its own bend and pressure
const MPE = 17, moSay = (n) => n === MPE ? "as MPE, each on a channel of its own" : "on channel " + n;
function midiChMenu(t, which, x, y) {
  const name = trackName(t), k = model.tracks[t], cur = which ? k.mo | 0 : k.mi | 0;
  const set = (n) => () => {
    if (which) { send("w_route", t * 4 + 1, 35, n ? 1 : 0, n); say(n ? name + "'S NOTES GO OUT " + moSay(n).toUpperCase() + "." : name + "'S NOTES NO LONGER GO OUT AS MIDI."); }
    else { send("w_route", 36, t * 4, n ? 1 : 0, n); say(name + " HEARS " + (n ? "CHANNEL " + n : "EVERY CHANNEL") + "."); }
  };
  openMenu(x, y, name + (which ? "'S CHANNEL OUT" : "'S CHANNEL IN"), [
    which ? { label: "NONE", on: !cur, tip: "Its notes stay inside Feverdream", pick: set(0) } : { label: "ALL CHANNELS", on: !cur, tip: "Every channel the source sends", pick: set(0) }, { sep: true },
    ...Array.from({ length: 16 }, (_, i) => ({ label: "CHANNEL " + (i + 1), on: cur === i + 1, pick: set(i + 1) })),
    ...(which ? [{ sep: true }, { label: "MPE", on: cur === MPE, tip: "Each note on a channel of its own, 2 to 16, with its own bend and pressure. For a synth that takes MPE", pick: set(MPE) }] : [])]);
}
// MIDI from outside, for the whole project: this computer's devices let in, and the control channel
function midiMenu(x, y) {
  const ch = (model && model.ctlch) || 16;
  openMenu(x, y, "MIDI", [{ label: "USE THIS COMPUTER'S MIDI", on: !!midi, tip: "Let MIDI devices plugged into this computer play and be played. Each track's MIDI From and MIDI To (ROUTES) say which", pick: () => midiOn() },
    { label: "CONTROL CHANNEL " + ch, tip: "MIDI on channel " + ch + " plays the chosen track, from any device. Click to choose another", pick: () => setTimeout(() => ctlChMenu(x, y), 0) },
    ...(engine && engine.host === "move" && S ? [{ sep: true }, fm1Item(S.state), fm1HereItem()] : [])]);
}
function ctlChMenu(x, y) {
  const cur = (model && model.ctlch) || 16;
  openMenu(x, y, "CONTROL CHANNEL", Array.from({ length: 16 }, (_, i) => ({ label: "CHANNEL " + (i + 1), on: cur === i + 1, tip: "MIDI on channel " + (i + 1) + " plays the chosen track, from any device", pick: () => { send("w_midictl", i + 1); say("CONTROL CHANNEL " + (i + 1) + ": IT PLAYS THE CHOSEN TRACK."); } })));
}

// The meter (docs/M0-AUDIT.md 32): what the engine costs, measured where the engine can time its blocks, and what the
// project is reckoned at against what a Move can play. It opens under CPU and shuts on a click anywhere.
let showRes = false;
function drawRes() {
  if (!showRes || !S) return;
  const r = S.res || new Float32Array(12), cpu = Math.max(0, Math.min(1, S.cpu || 0)), timed = r[2] > 0, pc = (v) => Math.round(v * 100) + " %", cost = r[10] / 10, budget = r[11] / 10;
  const rows = [
    ["BUSY", pc(timed ? r[0] : cpu), "The share of each block's time the sound takes, on average"],
    ["99 OF 100 BLOCKS", timed ? "UNDER " + pc(r[2]) : "NOT TIMED HERE", timed ? "Ninety-nine blocks of a hundred took less than this share of their time, over the last ten seconds. The aim is under 70 percent" : "A browser's own engine cannot time its blocks finely. A Move or a desk host can"],
    ["LONGEST BLOCK", timed ? pc(r[3]) + ", EVER " + pc(r[4]) : "NOT TIMED HERE", "The longest block of the last ten seconds, and the longest since the engine began"],
    ["BLOCKS TOO LONG", timed ? String(r[6] | 0) : String(S.late | 0), timed ? "Blocks that took longer than they last, since the engine began: each is a click or a gap" : "Blocks the browser's sound thread took longer than they last (on its millisecond clock), since the page began: each is a click or a gap"],
    ["PAGE TO SOUND", Math.round(S.gps || 0) + " A SECOND", "How many messages the page sends the sound thread a second: a turn, a note, what is chosen. Each is a little of the thread's time"],
    ["VOICES", (S.state[6] | 0) + (r[7] > 0 ? ", MOST " + (r[7] | 0) : ""), "The notes sounding now, and the most that sounded at once lately"],
    ["SOUND HELD", r[8].toFixed(1) + " MB", "The sound files and recordings the tracks hold in memory"],
    ["NOTES DROPPED", String(r[9] | 0), "Notes that were not started because a track's cap or a queue was full"],
    ["THE PROJECT", cost.toFixed(0) + " % OF A MOVE", "What this project's devices are reckoned to cost on a Move, at their dearest: a Move plays up to 70 percent"]];
  const w = 214, h = 16 + rows.length * 11 + 13, x = Math.max(2, Math.min(FW - w - 2, FW - 250)), y = 22, over70 = cost > 70;
  hit(0, 0, FW, H, { tip: "Click to shut the meter", click: () => { showRes = false; } });
  panel(x - 2, y - 2, w + 4, h + 4, ACC.mix); fillr(x, y, w, 11, ACC.mix); text(x + 4, y + 2, "WHAT IT COSTS" + (engine ? " ON " + engineName() : " IN THIS BROWSER"), PAPER);
  rows.forEach((q, i) => {
    const ry = y + 13 + i * 11, ov = hit(x + 1, ry, w - 2, 11, { tip: q[2], click: () => { showRes = false; } });
    if (ov) fillr(x + 1, ry, w - 2, 11, OFF);
    text(x + 4, ry + 2, q[0], DIM); text(x + w - 4 - tw(q[1]), ry + 2, q[1], i === 8 && over70 ? ACC.warn : i === 3 && (timed ? r[6] : S.late) > 0 ? REC : INK);
  });
  const note = over70 ? "MORE THAN A MOVE CAN PLAY AT ONCE" : budget > 0 ? "A DEVICE PAST 70 % IS REFUSED HERE" : "NOTHING IS REFUSED HERE";
  text(x + 4, y + 15 + rows.length * 11, note, over70 ? ACC.warn : DIM);
}
// The top bar: the menus, the transport with record, the tempo, where the music is, the key, then the two views,
// how hard the audio thread is working, and the Move.
function fileMenu(x) {
  // Where the engine keeps its projects (the Move), a new one, the demo and a file's are each a project of its own there, the open one saved first: in the open one's place, the Move would
  // save them over its file (docs/M0-AUDIT.md 606)
  openMenu(x, 22, "FILE", [
    ...(hostProj ? [
      { label: "NEW PROJECT", tip: "An empty project on the Move. The open one is saved first", pick: () => projDo(PJ.NEW, "", "A NEW PROJECT. " + projOpen() + " IS SAVED FIRST.") },
      { label: "THE DEMO PROJECT", tip: "The demo, as a project of its own on the Move. The open one is saved first", pick: () => projDo(PJ.DEMO, "", "THE DEMO PROJECT. " + projOpen() + " IS SAVED FIRST.") },
      { label: "OPEN A PROJECT FILE", tip: "Open a project saved from here, or one exported with its sounds (a zip), as a project of its own on the Move. The open one is saved first", pick: () => projPicker.click() },
      { label: "SAVE INCREMENTAL", tip: PJ_INCR_TIP, pick: projIncr }] : [
    { label: "NEW PROJECT", tip: "An empty project. This one is thrown away unless you saved it", pick: () => openMenu(x, 22, "THROW THIS PROJECT AWAY?", [
      { label: "YES, START A NEW ONE", pick: () => projectReplaced("w_newempty", "A NEW PROJECT") }, { label: "NO, KEEP IT", pick: () => {} }]) },
    { label: "THE DEMO PROJECT", tip: "The project this started with. This one is thrown away unless you saved it", pick: () => openMenu(x, 22, "THROW THIS PROJECT AWAY?", [
      { label: "YES, THE DEMO", pick: () => projectReplaced("w_demo", "THE DEMO PROJECT") }, { label: "NO, KEEP IT", pick: () => {} }]) },
    { label: "OPEN A PROJECT FILE", tip: "Open a project saved from here, or one exported with its sounds (a zip). It replaces this one", pick: () => projPicker.click() }]),
    { sep: true },
    { label: "SAVE AS A FILE", tip: "Save the project as a file on this computer. It points at its sounds where they are; they are not in it. Command S", pick: saveProject },
    { label: "EXPORT WITH ITS SOUNDS", tip: "The project as one folder, zipped, with every sound it plays copied inside: for another computer, or to keep", pick: () => node.port.postMessage({ save: "bundle" }) },
    { label: "EXPORT AS A WAV FILE", tip: "The song as a sound file: the arrangement, or eight bars of the session if the arrangement is empty. At full level, whatever the master's volume is. A soloed track is heard alone, as it is here", pick: () => node.port.postMessage({ save: "export" }) },
    ...(rendering ? [{ label: "CALL OFF THE EXPORT", tip: "Stop rendering. Nothing is saved", pick: () => { renderCallOff(); } }] : []),
    { label: "EXPORT STEMS", tip: "The arrangement as a WAV file for each track and return, zipped. Each begins at bar 1 and all are as long, so they line up in another program. With their levels, pans and effects, without the master's. Solo is ignored; a muted or silent track is left out", pick: () => node.port.postMessage({ save: "stems" }) },
    { sep: true },
    { label: "FIND MISSING SOUNDS" + (missingList().length ? "  " + missingList().length : ""), tip: missingList().length ? "Missing: " + [...new Set(missingList().map((r) => nameOf(r.ref)))].join(", ").slice(0, 90) + ". Choose their files, and each goes where a sound of its name is missing"
      : "No sound is missing", pick: () => { if (missingList().length) findPicker.click(); else say("NOTHING IS MISSING."); } },
    { label: "CLEAN OUT UNUSED SOUNDS", tip: "Let go of every sound the project holds that nothing plays. Sounds it only points at are not touched", pick: () => setTimeout(() => openMenu(x, 22, "LET GO OF UNUSED SOUNDS?", [
      { label: "YES. THIS CANNOT BE UNDONE", tip: "Sounds stored with the project that nothing plays are deleted, and undo is emptied", pick: cleanSounds }, { label: "NO, KEEP THEM", pick: () => {} }]), 0) },
    { label: "LOAD A SOUND FILE", tip: "A sound file into the chosen sampler or pad", pick: () => picker.click() },
    { sep: true },
    { label: "EXPORT YOUR PRESETS AND KITS" + (library.presets.length + library.kits.length ? "  " + (library.presets.length + library.kits.length) : ""), tip: "Every preset and kit you saved, as one zip file: for another browser or computer, or to keep", pick: exportLibrary },
    { label: "TAKE IN PRESETS AND KITS", tip: "A file exported from here, or one preset's own file; also a FIZZ sound (.fizzsnd) or a FIZZ library (.fizzlib), whose sounds become FM TONE presets. What it holds joins your presets and kits", pick: () => libPicker.click() },
    { label: "LOAD A DEVICE", tip: "A device made outside Feverdream, as a .wasm file from this computer. It joins its list (the instruments, the effects or the MIDI effects) until the page is closed. Load only what you trust", pick: () => devPicker.click() },
    { sep: true },
    { label: "PROJECT COLOUR  " + PROJ_COL[projCol()], tip: "A colour for this project, kept with it. The Move lights its pads in it while its list of projects is on the one", pick: () => setTimeout(() => colourMenu(x), 0) },
    { sep: true },
    ...(engine && engine.host === "move" ? [{ label: "EXIT TO MOVE", tip: "Close Feverdream on the Move and bring Move's own software back, as EXIT in the Move's settings does. The project is kept as it is there. This page waits until Feverdream is started again",
      pick: () => openMenu(x, 22, "LEAVE FEVERDREAM ON THE MOVE?", [{ label: "YES, EXIT TO MOVE", tip: "Feverdream closes and Move comes back", pick: () => { node.port.postMessage({ leave: true }); say("FEVERDREAM IS CLOSING ON THE MOVE. MOVE COMES BACK."); } },
        { label: "NO, STAY", pick: () => {} }]) }]
      : [{ label: "EXIT", tip: "Leave Feverdream: close this tab. The project is kept in this browser and is here again when the page is opened", pick: () => { say("CLOSE THIS TAB TO LEAVE. THE PROJECT IS KEPT IN THIS BROWSER."); try { window.close(); } catch {} } }])]);
}
// What this is and a report of a fault (docs/DEVICES-PLAN.md 8), under HELP as Live has them. The about box says the
// version and the commit this page was built from, and the engine's when it runs elsewhere; SAVE REPORT is one file to
// attach to a report: what this is, the project whole as its own file has it, and what the page said and what went
// wrong, newest last.
const PAGE_LOG = [];
function pageLog(line) {
  PAGE_LOG.push(new Date().toISOString().slice(0, 19).replace("T", " ") + " " + String(line).slice(0, 400));
  if (PAGE_LOG.length > 2000) PAGE_LOG.splice(0, PAGE_LOG.length - 2000);
}
addEventListener("error", (e) => pageLog("ERROR " + (e.message || "") + (e.filename ? " at " + e.filename.split("/").pop() + ":" + e.lineno : "")));
addEventListener("unhandledrejection", (e) => pageLog("ERROR " + (e.reason && (e.reason.stack || e.reason.message) || e.reason)));
const spell = (c) => String(c).replace("+", "").split("").join(" ") + (String(c).includes("+") ? ", WITH CHANGES NOT COMMITTED" : "");
function aboutBox(x) {
  const rows = [{ label: "FEVERDREAM " + VERSION + (BETAW ? "  " + BETAW : ""), tip: "This page's version" + (BETA.endsWith("+") ? ", beta " + BETA.slice(0, -1) + " with changes made after it" : BETA ? ", beta " + BETA : "") },
    { label: "COMMIT " + COMMIT.toUpperCase(), tip: "The commit of the source this page was built from" + (COMMIT.includes("+") ? ", with changes not committed" : "") }];
  if (engine && engine.version) rows.push({ label: engineName() + " " + engine.version + (BETAW && engine.commit === COMMIT ? "  " + BETAW : "") + "  " + String(engine.commit || "").toUpperCase(), tip: "The engine this page plays: its version and commit" + (BETAW && engine.commit === COMMIT ? ", the same build as this page" : "") });
  rows.push({ label: "CODE: MPL-2.0", tip: "Feverdream's code is under the Mozilla Public License 2.0. The parts from elsewhere, and their licences, are in THIRD_PARTY_LICENSES.md" },
    { label: "SOUNDS: FREE IN MUSIC", tip: "The factory sounds and presets may be used freely in music, and may not be given on or sold as a pack (CONTENT-LICENSE.md)" },
    { label: "SOURCE: GITHUB QUIXOTIC7", tip: "github.com/Quixotic7/feverdream" });
  openMenu(x, 22, "ABOUT", rows.map((r) => ({ ...r, pick: () => {} })));
  say("FEVERDREAM " + VERSION + (BETA ? ", BETA " + BETA.replace("+", " WITH LATER CHANGES") : "") + ", BUILT FROM COMMIT " + spell(COMMIT) + "." + (engine && engine.version ? " " + engineName() + " RUNS " + engine.version + ", COMMIT " + spell(engine.commit || "") + "." : ""));
}
function saveReport(bytes) {
  const made = new Date(), stamp = made.toISOString().slice(0, 19).replace(/[-:]/g, "").replace("T", "-");
  const head = { "feverdream-report": 1, version: VERSION, beta: BETA, commit: COMMIT, made: made.toISOString(), host: "page", engine: engine || "this browser",
    browser: navigator.userAgent, screen: FW + " x " + H + " dots", late: S ? S.late || 0 : 0 };
  const text = JSON.stringify(head, null, 0).slice(0, -1) + ',\n"project": ' + utf8.decode(bytes) + ',\n"log": ' + JSON.stringify(PAGE_LOG.join("\n")) + "\n}\n";
  hand(new Blob([text], { type: "application/json" }), "REPORT-" + stamp + ".json");
  say("REPORT SAVED AS REPORT-" + stamp + ".JSON: THIS PROJECT AND WHAT THE PAGE SAID. ATTACH IT TO A REPORT OF THE FAULT.");
}
async function moveReport() {
  try {
    const r = await fetch("./report", { cache: "no-store" });
    if (!r.ok) { say("THE MOVE HAS NO REPORT YET. ON THE MOVE: SHIFT + STEP 2, SAVE REPORT."); return; }
    const text = await r.text(), m = text.match(/"made": "([0-9-]+) ([0-9:]+)"/), stamp = m ? m[1].replace(/-/g, "") + "-" + m[2].replace(/:/g, "") : "MOVE";
    hand(new Blob([text], { type: "application/json" }), "REPORT-" + stamp + ".json");
    say("THE MOVE'S NEWEST REPORT, REPORT-" + stamp + ".JSON, SAVED HERE. ATTACH IT TO A REPORT OF THE FAULT.");
  } catch { say("THE MOVE'S REPORT COULD NOT BE FETCHED."); }
}
function helpMenu(x) {
  openMenu(x, 22, "FEVERDREAM", [
    { label: "ABOUT FEVERDREAM", tip: "The version and the commit this was built from, and the licences", pick: () => setTimeout(() => aboutBox(x), 0) },
    { label: "SAVE REPORT", tip: "One file to attach to a report of a fault: this project whole, and what the page said and what went wrong", pick: () => { if (node) node.port.postMessage({ save: "report" }); } },
    ...(engine && engine.host === "move" ? [{ label: "THE MOVE'S NEWEST REPORT", tip: "The report made on the Move last (Shift + Step 2, SAVE REPORT), saved on this computer", pick: moveReport }] : [])]);
}
// The key and the scale from the EDIT menu: the same lists as the top bar's buttons, which leave the bar where
// they would reach LISTEN (the owner, audit 184)
function keyScaleItem(x) {
  const root = S.state[13] | 0, scale = S.state[14] | 0, rn = NOTEN[root] || "C", sn = SCALEN[scale] || "";
  return { label: "KEY AND SCALE: " + rn + " " + sn, tip: "The key is " + rn + " " + sn + ". Choose its note, then its scale. The clip editor marks the notes outside the key",
    pick: () => openMenu(x, 22, "THE KEY", [
      { label: "NOTE: " + rn, pick: () => setTimeout(() => openMenu(x, 22, "THE KEY'S NOTE", NOTEN.map((nm, i) => ({ label: nm, on: i === root, pick: () => { send("w_key", i, scale); say("THE KEY'S NOTE: " + nm + "."); } }))), 0) },
      { label: "SCALE: " + sn, pick: () => setTimeout(() => openMenu(x, 22, "THE SCALE", SCALEN.map((nm, i) => ({ label: nm, on: i === scale, pick: () => { send("w_key", root, i); say("THE SCALE: " + nm + "."); } }))), 0) }]) };
}
function clipDup(t, c) {                                // a copy of clip c in track (or strip, t below 0) t's next empty slot: the EDIT menu's DUPLICATE THE CLIP, and Cmd+D with a slot pressed (608)
  const T = tr(t); let k = -1;
  for (let i = 1; i < 16 && k < 0; i++) if (!(T.used >> ((c + i) % 16) & 1)) k = (c + i) % 16;
  if (k < 0) return say("EVERY SLOT OF " + trackName(t) + " IS FULL.");
  send("w_clipcopy", t, c, t, k); say("COPIED TO CLIP " + (k + 1)); if (t < 0) selectStrip(-1 - t, k); else select(t, k);
}
function editMenu(x) {                                 // every row on what is shown: a return's or the master's with one shown; what it cannot do is not listed (BETA-18-REVIEW-2 R1, 304)
  const t = shownT(), c = shownC(), sx = t < 0;
  openMenu(x, 22, "EDIT", [
    { label: "UNDO", tip: "Take back the last change to a clip. Command Z", pick: () => { send("w_undo", 0); resyncSoon(); say("UNDO"); } },
    { label: "REDO", tip: "Bring back what was undone. Shift Command Z", pick: () => { send("w_undo", 1); resyncSoon(); say("REDO"); } },
    { sep: true },
    { label: "RECORD SESSION TO ARRANGE", on: (S.state[8] & 8) > 0, tip: "While this is on and the session plays, what each track plays is written onto the arrangement's timeline, bar by bar, from where its playhead is",
      pick: () => { const on = (S.state[8] & 8) > 0; if (!on && arrange) setArrange(false); send("w_arrrec", on ? 0 : 1); say(on ? "THE SESSION IS NO LONGER WRITTEN TO THE ARRANGEMENT." : "WHAT THE SESSION PLAYS IS NOW WRITTEN TO THE ARRANGEMENT, FROM " + posWords(S.state[9] * 16).toUpperCase() + "."); } },
    { sep: true },
    keyScaleItem(x),
    { sep: true },
    { label: "NAME THE CLIP", tip: "Give the chosen clip a name of up to eleven letters", pick: nameClip },
    { label: "NAME A SCENE", tip: "Give a scene a name", pick: () => openMenu(x, 22, "WHICH SCENE?", Array.from({ length: ROWS }, (_, k) => ({ label: "SCENE " + (k + 1) + (snames[k] ? "  " + snames[k] : ""),
      pick: () => nameScene(k) }))) },
    { sep: true },
    { label: "COPY THE CLIP", tip: "Remember the chosen clip as it is now, to paste it into another slot", pick: () => { copyClip(t, c); } },
    ...(sx || c < 16 ? [{ label: "CUT THE CLIP", tip: "Remember the chosen clip and take it out of its slot, to paste it into another. Undo puts it back", pick: () => { cutClip(t, c); } }] : []),      // (a session clip's row: an item's own clip has no slot to take it out of, BETA-18-REVIEW-6 S8)
    { label: "PASTE INTO THIS SLOT", tip: "Put the copied clip in the chosen slot, replacing what is there", pick: () => {
      if (!clipboard || clipboard.kind !== "clip") return say("NO CLIP IS COPIED YET. CHOOSE A CLIP AND COPY IT FIRST.");
      pasteChosen(); } },
    { label: "DUPLICATE THE CLIP", tip: "A copy of the chosen clip in " + trackName(t) + "'s next empty slot", pick: () => clipDup(t, c) },
    { label: "COPY THE TRACK", tip: "Remember " + trackName(t) + " whole, to paste it over another " + (sx ? "return" : "track") + ". " + CMDKEY + "+C copies whatever was last pressed: a track's header, a clip or a device", pick: () => copyTrack(t) },
    { label: "COPY THE DEVICE", tip: "Remember the chosen " + (sx ? "effect" : "instrument or effect") + " as it stands, to paste it on another track", pick: () => copyDevice() },
    { label: "PASTE  " + CMDKEY.toUpperCase() + "+V", tip: clipboard ? "Paste what was copied (a " + clipboard.kind + ") onto what is chosen" : "Nothing is copied yet", pick: () => pasteChosen() },
    { sep: true },
    { label: "SAVE AS A PRESET", tip: sx ? "The settings of " + trackName(t) + "'s chosen effect, kept under a name as yours. A right-click on an effect does the same" : "The settings of the chosen effect, or else of " + trackName(t) + "'s instrument (its synth, its sampler, or the chosen pad of its kit), kept under a name as yours. A right-click on a device does the same", pick: () => savePresetAsk() },
    ...(sx ? [] : [{ label: "SAVE THE KIT", tip: "A kit track's sixteen pads and each pad's routing, kept under a name as yours: in the browser for any project. Loaded, it leaves a track's effects as they are", pick: () => saveKitAsk() }]),
    { label: "SAVE AS A RACK", tip: sx ? trackName(t) + "'s effects, in order, with its macros and modulators, kept under a name as yours: an effects rack, for any track, return or the master. Its mix is not in it" : "A kit track's kit, or a synth track's instrument, with the track's effects, MIDI effects, modulators and macros, kept under a name as yours: loaded, they all come too (docs/DEVICES-PLAN.md 1.3)", pick: () => saveKitAsk(true) },
    ...(!sx && fxCount(t) ? [{ label: "SAVE EFFECTS AS A RACK", tip: trackName(t) + "'s audio effects alone, in order, with its macros and modulators, kept under a name as yours: an effects rack, for any track, return or the master", pick: () => saveFxRackAsk(t) }] : []),
    { label: "LOAD A RACK", tip: sx ? "One of your effects racks in place of " + trackName(t) + "'s effects, macros and modulators. Undo brings back what it had" : "One of your racks in place of " + trackName(t) + "'s instrument and devices: a kit's on a kit track, an instrument's on a synth or an empty track. Undo brings back what it had", pick: () => setTimeout(() => rackMenu(t, x, 22), 0) },
    { label: "FORGET A PRESET OR KIT", tip: "Delete one of the presets or kits you saved", pick: () => forgetMenu(x) },
    { sep: true },
    { label: "STEP TOOLS", tip: "Rotate, shift, reverse, invert, thin out, fill in, or spread hits evenly: in the clip's editor, where they stay at hand", pick: () => { ui.tab = 1; ui.ctab = 1; keep(); say("THE STEP TOOLS ARE IN THE CLIP TAB, AT ITS LEFT."); } },
    ...(sx ? [] : [{ label: "BAKE TO STEPS", tip: "What " + trackName(t) + "'s sequencer plays of the chosen clip, written out as plain steps over a number of bars", pick: () => setTimeout(() => bakeMenu(x, 22), 0) },
      { label: "KIND OF TRACK", tip: trackName(t) + " is " + KINDS[tr(t).type][1] + ". Make it another kind: a synth, a sampler, a kit or an audio track", pick: () => setTimeout(() => kindMenu(t, x, 22), 0) }]),
    { label: "EMPTY THE CLIP", tip: sx ? "Take every step and lock out of the chosen clip" : "Take every note out of the chosen clip", pick: () => { send("w_clipop", t, c, 0); say("EMPTIED " + clipWord(t, c) + " OF " + trackName(t)); } },
    { label: "DOUBLE THE CLIP", tip: "The chosen clip's steps again after themselves", pick: () => { send("w_clipop", t, c, 1); say("DOUBLED " + clipWord(t, c) + " OF " + trackName(t)); } }]);
}
// The step tools. On a kit they work on the chosen pad's lane; on any other track rotate, shift and reverse move
// whole steps (their notes, trigs and locks), and the tools that need one row of notes work on the last note played.
// .. in the clip editor's left column, switched on by its TOOLS button (docs/M0-AUDIT.md 54): they stay at hand
// there, where the notes they change are seen changing.
// On a return or the master (t below 0) the same tools work on its steps, their locks moving with them; its steps are one
// row of no pitch, so the tools for one row of notes take the steps themselves; BAKE, which writes notes, is refused (the
// design session, 272)
const bakeNo = (t) => say("BAKE WRITES NOTES: " + (t === -3 ? "THE MASTER'S" : "A RETURN'S") + " CLIP HOLDS LOCKS ONLY.");     // (the words the design session accepted, 272)
function drawTools(t, c, ya, yb) {
  const sx = t < 0, isKit = !sx && tr(t).type === 2, pitch = isKit ? 36 + curPad() : sx ? 60 : lastPitch, all = isKit ? pitch : -1;
  const row = sx ? "THE STEPS" : isKit ? padLabel(curPad()) : noteSaid(pitch, t), what = isKit ? row : "THE STEPS", lw = what.toLowerCase(), where = " IN " + clipWord(t, c) + " OF " + (sx ? SNAME[-1 - t] : names[t] || ""), nts = sx ? "steps" : "notes";
  let y = ya;
  const B = (x, w, label, tip, id, p, amt, said) => { if (y + 10 <= yb) button(x, y, w, 10, label, false, { tip, click: () => { send("w_tool", t, c, id, p, amt); say(said + where + "."); } }); };
  if (S.seq[t] !== 2) {
    B(3, 40, "ROT <", "Rotate left: every step of " + lw + " one earlier; the first goes round to the last", 1, all, -1, "ROTATED " + what + " ONE STEP LEFT");
    B(45, 40, "ROT >", "Rotate right: every step of " + lw + " one later; the last comes round to the first", 1, all, 1, "ROTATED " + what + " ONE STEP RIGHT"); y += 11;
    B(3, 40, "SHIFT<", "Shift left: every step one earlier; what passes the start is lost", 2, all, -1, "SHIFTED " + what + " ONE STEP LEFT");
    B(45, 40, "SHIFT>", "Shift right: every step one later; what passes the end is lost", 2, all, 1, "SHIFTED " + what + " ONE STEP RIGHT"); y += 11;
    B(3, 45, "REVERSE", "Reverse: the loop turned round, its last step first", 3, all, 0, "REVERSED " + what);
    B(49, 36, "INVERT", "Invert " + row + ": where it plays it rests, and where it rests it plays", 4, pitch, 0, "INVERTED " + row); y += 11;
    B(3, 40, "THIN", "Thin out " + row.toLowerCase() + ": about half its " + nts + " are taken out", 5, pitch, 50, "THINNED OUT " + row);
    B(45, 40, "FILL", "Fill in " + row.toLowerCase() + ": about half the empty steps " + (sx ? "are put on" : "get a note of it"), 5, pitch, 150, "FILLED IN " + row); y += 11;
    if (y + 10 <= yb) text(3, y + 2, "SPREAD", DIM);
    [3, 4, 5, 7].forEach((n, i) => B(42 + i * 11, 10, String(n), "Spread " + n + ": " + n + " " + (sx ? "steps" : "notes of " + row) + " spread evenly over the loop, replacing the ones there", 0, pitch, n, sx ? "SPREAD " + n + " STEPS EVENLY" : "SPREAD " + n + " NOTES OF " + row + " EVENLY")); y += 11;
  } else { wrapWords("TUMBLE PLAYS THIS TRACK: ITS STEPS REST. BAKE WRITES WHAT IT PLAYS AS STEPS.", 77).forEach((l) => { if (y + 9 <= yb - 11) { text(3, y, l, DIM); y += 9; } }); y += 2; }
  if (y + 10 <= yb && sx) button(3, y, 82, 10, "BAKE TO STEPS", false, { tip: "Bake writes notes. " + (t === -3 ? "The master's" : "A return's") + " clip holds locks only", click: () => bakeNo(t) });
  else if (y + 10 <= yb) { const by = y; button(3, y, 82, 10, "BAKE TO STEPS", false, { tip: "Bake: what " + (SEQ[S.seq[t]] || "STEP") + " plays of this clip, written out as plain steps over a number of bars", click: () => bakeMenu(OX + 3, by + 12) }); }
}
// Baking (docs/M0-AUDIT.md 52): what the track's sequencer plays of the chosen clip over a number of bars, written into
// the clip as plain steps. TUMBLE's polygon, a kit's lanes that drift against each other, a step's chance, its
// ratchets and conditions, the clip's live functions: all played once, without sound, and kept as notes.
let baked = null;                                       // { t, c, bars, was, fx, id, ans }: a bake sent, to be told of when its answer has come (no clock: docs/REFACTOR-SPEC.md, phase 1)
function bakeMenu(x, y) {
  const t = sel.t, c = sel.c, T = tr(t), sq = SEQ[S.seq[t]] || "STEP";
  if (T.type === 3) return say(trackName(t) + " IS AN AUDIO TRACK: ITS CLIPS ARE SOUND. THERE ARE NO NOTES TO BAKE.");
  const fxOn = () => mfxOf(t).filter((d) => d.on !== 0).map((d) => (CAT && CAT.byType.get(d.type) || {}).name || "MIDI EFFECT"), after = () => ui.bakeFx === 1;
  const rows = () => [{ seg: ["WHAT " + sq + " PLAYS", "AFTER THE MIDI EFFECTS"], cur: after() ? 1 : 0, tips: ["What " + sq + " plays of the clip, before its MIDI effects", "What leaves " + trackName(t) + "'s MIDI effects that are switched on: they are then switched off, so the notes are not played through them twice"],
      pick: (i) => { ui.bakeFx = i; keep(); menu.items = rows(); say(i ? "BAKE AFTER THE MIDI EFFECTS." : "BAKE WHAT " + sq + " PLAYS."); } },
    ...[1, 2, 4, 8, 16].map((bars) => ({ label: bars + (bars === 1 ? " BAR" : " BARS"),
      tip: (after() ? "What leaves the MIDI effects of " + clipWord(t, c, "clip ") : "What " + sq + " plays of " + clipWord(t, c, "clip ")) + " over " + bars + (bars === 1 ? " bar" : " bars") + " at this tempo becomes the clip's own notes, " + bars * 16 + " steps long"
        + (after() ? ". The MIDI effects are then switched off, kept; one undo takes back the notes and switches them on again" : S.seq[t] === 2 ? ". " + trackName(t) + "'s sequencer becomes STEP, which plays them; the polygon is kept, and undo twice takes it all back" : ". Chance, ratchets, conditions and live functions are played into the notes and taken off the clip"),
      pick: () => { const fx = after(); baked = { t, c, bars, was: S.seq[t], fx: fx ? fxOn() : null }; const q = baked, s0 = sentId; send("w_bake", t, c, bars, fx ? 1 : 0); if (baked === q) { if (sentId !== s0) q.id = sentId; else baked = null; } } }))];
  openMenu(x, y, "BAKE " + clipWord(t, c) + " OF " + trackName(t), rows());
}
function bakeWatch() {                                  // the bake has arrived: its answer done and the page's copy at its revision (refused: answered drops it, the engine's words said)
  const q = baked;
  if (!q || !model || !q.ans || !revAt(q.ans.rev)) return;
  baked = null;
  const cl = clipOf(model, q.t, q.c), n = cl.notes.length;
  if (cl.len !== q.bars * 16) return;
  if (q.fx) {                                            // after the MIDI effects: they are switched off now (the arranger's notes 1, answer 1)
    const L = q.fx, names = L.length > 1 ? L.slice(0, -1).join(", ") + " AND " + L[L.length - 1] : L[0] || "";
    return say("BAKED " + q.bars + (q.bars === 1 ? " BAR" : " BARS") + " AFTER THE MIDI EFFECTS INTO " + clipWord(q.t, q.c) + " OF " + trackName(q.t) + ": " + n + (n === 1 ? " NOTE. " : " NOTES. ") + names + (L.length > 1 ? " ARE" : " IS") + " SWITCHED OFF.");
  }
  say("BAKED " + q.bars + (q.bars === 1 ? " BAR" : " BARS") + " OF " + (SEQ[q.was] || "STEP") + " INTO " + clipWord(q.t, q.c) + " OF " + trackName(q.t) + ": " + n + (n === 1 ? " NOTE" : " NOTES") + ", AS PLAIN STEPS."
    + (q.was === 2 ? " ITS SEQUENCER IS STEP NOW. UNDO TWICE TAKES IT BACK." : ""));
}
function viewMenu(x) {
  openMenu(x, 22, "VIEW", [
    { label: "SESSION", on: !arrange && !mixView, pick: () => setArrange(false) }, { label: "ARRANGE", on: arrange, pick: () => setArrange(true) },
    { label: "MIX", on: mixView, tip: "The mixer in place of the clips: every track's fader, sends and pan the whole height", pick: setMix },
    { sep: true },
    { label: "BROWSER", on: !!ui.bopen, pick: () => { ui.bopen = !ui.bopen; keep(); } },
    { label: "DEVICES", on: ui.tab === 0 && !showMaster, pick: () => { ui.tab = 0; if (showMaster) select(sel.t, sel.c); keep(); } },     // (a return left as select leaves it: its chosen steps and device too, BETA-18-REVIEW B11, 297)
    { label: "CLIP NOTES", on: ui.tab === 1, pick: () => { ui.tab = 1; keep(); } },
    { label: "ROUTES", on: ui.tab === 2, pick: () => { ui.tab = 2; if (showMaster) select(sel.t, sel.c); keep(); } },
    { label: "RETURNS AND MASTER", on: showMaster, pick: () => { if (showMaster) select(sel.t, sel.c); else { ui.strips = true; selectStrip(2); ui.tab = 0; } } },
    { label: "TRACK NUMBERS ONLY", on: !!ui.arrNums, tip: "In the arranger, each track is its number in its colour and nothing more: the timeline has the rest", pick: () => { headsTurn(); if (!arrange) setArrange(true); } },
    { sep: true },
    { label: "THE USUAL SIZES", tip: "Put the browser, the mixer and the lower part back to their usual sizes", pick: () => { ui.mixH = null; ui.botH = 212; ui.bw = 150; keep(); } }]);
}
const KNOBLANE = "a knob turned while it plays is written into its lane on the timeline, or as locks into the clip on a track that plays its session clips";      // (knob moves into the lanes: what the record buttons say, 815)
function drawTop() {
  const s = S.state, playing = s[0] > 0, rec = (s[8] & 2) > 0, c = tcol(sel.t);
  [5, 11, 7, 13, 9].forEach((hh, i) => rect(3 + i * 2, 11 - (hh >> 1), 1, hh, projCol() ? PROJ_RGB[projCol()] : ACC.top));     // the mark: a burst of sound
  text(15, 8, "FEVER"); text(45, 8, "DREAM", ACC.top);
  hit(1, 3, 72, 16, { tip: "Feverdream: about it, and SAVE REPORT", click: () => helpMenu(2) });     // the app's own menu, where Live keeps About Live
  [["FILE", fileMenu], ["EDIT", editMenu], ["VIEW", viewMenu]].forEach(([nm, open], i) => {
    const x = 76 + i * 30, over = hit(x, 5, 29, 13, { tip: nm + " menu", click: () => open(x) });
    if (over) fillr(x, 5, 29, 13, OFF);
    text(x + 3, 8, nm, over ? INK : DIM);
  });
  dith(167, 5, 1, 13, "hl");
  button(172, 5, 18, 13, (cc) => tri(179, 9, cc), playing, { tip: "Play. Space. With Shift, from the start, or from the loop's start while the loop is on", click: () => (mods.shift ? playFromTop() : send("w_play", 1)) }, ACC.ok);
  button(192, 5, 18, 13, (cc) => rect(198, 9, 5, 5, cc), false, { tip: stopTip(), click: stopPress });
  const ar = tr(sel.t).type === 3, ntip = recNotesTip(), lit = recNotes() ? true : ar ? recOn() && (recState() !== 2 || Math.floor(now / 300) % 2 === 0) : rec;       // on an audio track it records sound
  button(212, 5, 18, 13, (cc) => { rect(219, 9, 3, 5, lit ? PAPER : REC); rect(218, 10, 5, 3, lit ? PAPER : REC); }, lit,
    { tip: ntip ? ntip : ar ? recTip() : (rec ? "Recording: what you play on the keys is written into the chosen track's playing clip, and what reaches a track armed as well from another track into its playing clip" : "Record: write what you play on the keys into the chosen track's playing clip, and what reaches a track armed as well from another track (ROUTES) into its playing clip") + (ui.arm === false ? ". Knob moves are not written" : model && model.rlanes ? ", and " + KNOBLANE : ", and a knob turned while its clip plays is written there too, a lock on every step it passes") + (rec ? ". Click to stop recording" : ""), click: recPress }, REC);
  {   // The record buttons (docs/mockups/33-seq-record-buttons.png): beside Record, recording the session to the
      // arrangement (what the Edit menu's row does, which stays), and whether knob moves are written as well as notes
    const arw = (s[8] & 8) > 0, arm = ui.arm !== false, a1 = arw ? PAPER : REC, a2 = arw ? PAPER : INK;
    button(232, 5, 22, 13, () => { rect(236, 9, 3, 5, a1); rect(235, 10, 5, 3, a1); rect(242, 8, 6, 2, a2); rect(245, 11, 6, 2, a2); rect(242, 14, 4, 2, a2); }, arw,
      { tip: arw ? "Recording to the arrangement: while the session plays, what each track plays is written onto the timeline, bar by bar, from its playhead. Click to stop writing" : "Record to the arrangement: while this is on and the session plays, what each track plays is written onto the arrangement's timeline, bar by bar, from where its playhead is. The Edit menu's row does the same",
        click: () => { if (!arw && arrange) send("w_arrmode", 0); send("w_arrrec", arw ? 0 : 1); if (arw && arrange) send("w_arrmode", 1); say(arw ? "THE SESSION IS NO LONGER WRITTEN TO THE ARRANGEMENT." : "WHAT THE SESSION PLAYS IS NOW WRITTEN TO THE ARRANGEMENT, FROM ITS PLAYHEAD."); } }, REC);
    button(256, 5, 22, 13, (cc) => { [9, 9, 8, 7, 6, 5, 4, 4, 5, 6, 7, 7, 7, 7].forEach((yy, i) => rect(260 + i, 5 + yy, 1, 1, cc)); rect(260, 13, 2, 2, cc); rect(266, 8, 2, 2, cc); rect(272, 11, 2, 2, cc); }, arm,
      { tip: arm ? "Knob moves are written: with Record on, " + (model && model.rlanes ? KNOBLANE : "a knob turned while its clip plays is written into that clip, a lock on every step it passes") + ". Click: off, and a knob can be turned freely while recording" : "Knob moves are not written: recording takes notes and clips only, and a knob can be turned freely. Click: with Record on, " + (model && model.rlanes ? KNOBLANE : "a knob turned while its clip plays is written into that clip"),
        click: () => { ui.arm = !arm; keep(); say(arm ? "KNOB MOVES ARE NOT WRITTEN: RECORDING TAKES NOTES ONLY." : "KNOB MOVES ARE WRITTEN WHILE RECORD IS ON."); } }, c);
    // beside it, where knob moves go (docs/ARRANGER-STRIPS-SPEC.md 7, audit 529): into the timeline's lanes (a lane's line with
    // points) or into the playing clip as locks (a step with a lock's diamond, the start). The project's ("rlanes")
    const rl = !!(model && model.rlanes);
    button(280, 5, 18, 13, (cc) => { if (rl) { rect(283, 14, 12, 1, cc); rect(284, 9, 2, 2, cc); rect(288, 12, 2, 2, cc); rect(292, 8, 2, 2, cc); rect(285, 11, 3, 1, cc); rect(289, 10, 3, 1, cc); }
      else { rect(283, 13, 4, 1, cc); rect(286, 9, 1, 4, cc); rect(286, 9, 4, 1, cc); rect(289, 9, 1, 5, cc); rect(289, 13, 4, 1, cc); rect(292, 8, 1, 1, cc); rect(291, 9, 3, 1, cc); rect(292, 10, 1, 1, cc); } }, rl,
      { tip: rl ? "Knob moves go into the timeline's lanes" : "Knob moves go into the playing clip as locks",
        click: () => { send("w_reclanes", rl ? 0 : 1); say(rl ? "KNOB MOVES ARE WRITTEN INTO THE CLIPS." : "KNOB MOVES ARE WRITTEN INTO THE LANES."); } }, c);
  }
  const bpm = s[1].toFixed(1);
  button(304, 5, 46, 13, bpm, false, { tip: "Tempo " + bpm + " beats a minute. Drag up or right for more, down or left for less", start: () => s[1], drag: (d, v0) => send("w_bpm", Math.round((v0 + upOf(d) / 3) * 2) / 2) });
  const metro = (s[8] & 4) > 0;
  button(356, 5, 18, 13, (cc) => icon(362, 8, "metro", cc), metro, { tip: metro ? "The metronome is on: a click on every beat while it plays. Click to turn it off" : "Metronome: a click on every beat while it plays", click: () => send("w_metro", metro ? 0 : 1) });
  // LAUNCH AT after the metronome, where Live has its own; FILL after the position (docs/mockups/session/NOTES.md 1)
  const lat = (s[8] >> 13) & 3, fillOn = (s[8] & 4096) > 0;
  button(377, 5, 30, 13, (cc) => { tri(381, 9, playing ? cc : DIM); text(388, 8, LATW[lat], cc); }, false, { tip: "Launch at: " + LATL[lat].toLowerCase() + ". When a clip, a scene, a track's stop and STOP ALL take effect. Click to choose",
    click: () => openMenu(377, 22, "LAUNCH AT", LATL.map((nm, i) => ({ label: nm, on: i === lat, pick: () => { send("w_launchat", i); say("LAUNCH AT " + nm + "."); } }))) });
  if (arrange) text(414, 8, inTime() ? clockOf(secOf((s[9] + s[12]) * 16)) : (s[9] + 1) + "." + (Math.floor(s[12] * 4) + 1) + "." + (Math.floor(s[12] * 16) % 4 + 1));      // where the timeline is
  else text(414, 8, playing ? (s[2] + 1) + "." + (s[3] + 1) + "." + (s[4] + 1) : "1.1.1");   // the clock runs on while stopped
  const root = s[13] | 0, scale = s[14] | 0, rn = NOTEN[root] || "C", sn0 = SCALEN[scale] || "";
  // From the right: the Move, the audio thread's load, the two views, and LISTEN left of them. On a narrow screen
  // (640 dots, a window under about 1500 points wide) the two halves of the bar would run into each other: there
  // the CPU meter loses its word (it turns amber instead) and LISTEN its word (a light alone), and the scale's name
  // is cut to the room left. The key hint between the halves is shown only where it fits whole.
  // LISTEN keeps its place when clicked: SPK, shown while it listens, comes to its right, or on a narrow screen to its left.
  // Where FILL and the key and scale do not fit as they are, FILL is its sign (the FILL condition's filled square) and
  // the key and the scale are one button (the session's notes, answer 3)
  const leftEnd = 518 + tw(sn0) + 8, tight = W - 231 - (engine ? 78 : 0) - 6 < leftEnd, xm = W - 50, xc = xm - 30;
  const VW = tight ? [30, 30, 24] : [46, 46, 30], xs = xc - (tight ? 4 : 26) - (VW[0] + VW[1] + VW[2] + 3), vx = (i) => xs + (i ? VW[0] + 1 : 0) + (i > 1 ? VW[1] + 1 : 0);     // the three views; shorter words on a narrow screen
  const lw = tight ? 18 : 50, lx = tight ? xs - 2 - lw : xs - 78, spx = tight ? lx - 26 : lx + 52, rightStart = !engine ? xs : tight && lis.want ? spx : lx;
  const small = leftEnd > rightStart - 6, kx0 = small ? 462 : 494;
  const fillTip = { tip: (fillOn ? "FILL is on" : "FILL") + ": held, every step whose condition is FILL plays and every NOT FILL step does not, on every track, in the session and the arranger alike. Let go, it is off",
    start: () => { send("w_fill", 1); say("FILL ON."); }, end: () => { send("w_fill", 0); say("FILL OFF."); }, click: () => {} };
  if (small) button(444, 5, 15, 13, (cc) => rect(449, 9, 5, 5, cc), fillOn, fillTip);
  else button(444, 5, 30, 13, "FILL", fillOn, fillTip);
  if (fillOn) box(444, 5, small ? 15 : 30, 13, INK);    // held: a lit block with a white edge
  const keyMenu = () => openMenu(kx0, 22, "THE KEY'S NOTE", NOTEN.map((nm, i) => ({ label: nm, on: i === root, pick: () => send("w_key", i, scale) })));
  const scaleMenu = () => openMenu(kx0, 22, "THE SCALE", SCALEN.map((nm, i) => ({ label: nm, on: i === scale, pick: () => send("w_key", root, i) })));
  if (small) {                                          // the key and the scale, one button: a click gives the key's note, then the scale
    // (narrow: the key's note alone; and where even that would reach LISTEN or the views, none: the key and the scale
    // are then in the EDIT menu. The owner, audits 183 and 184)
    if (kx0 + 22 + 2 <= rightStart) button(kx0, 5, 22, 13, rn, false, { tip: "The key is " + rn + " " + sn0 + ". Click to choose its note, then its scale",
      click: () => openMenu(kx0, 22, "THE KEY", [{ label: "NOTE: " + rn, pick: () => setTimeout(keyMenu, 0) }, { label: "SCALE: " + sn0, pick: () => setTimeout(scaleMenu, 0) }]) });
  } else {
    const sn = tw(sn0) + 8 > rightStart - 6 - 518 ? fitw(sn0, rightStart - 6 - 518 - 7) : sn0;
    button(494, 5, 22, 13, rn, false, { tip: "The key's note is " + rn + ". Click to choose. The clip editor marks the notes outside the key", click: keyMenu });
    button(518, 5, tw(sn) + 8, 13, sn, false, { tip: "The scale is " + sn0 + ". Click to choose", click: scaleMenu });
  }
  const cpu = Math.max(0, Math.min(1, S.cpu || 0));
  if (engine) {                                         // left of the views: hear the engine's host on this page
    const on = lis.want, dry = on && performance.now() - lis.dryAt < 5000, st = lis.said;
    button(lx, 5, lw, 13, (cc) => { const lc = !on ? cc : lis.state === "on" && !dry ? ACC.ok : ACC.warn; if (tight) rect(lx + 6, 9, 6, 5, lc); else { rect(lx + 4, 9, 5, 5, lc); text(lx + 12, 8, "LISTEN", cc); } }, on,
      { tip: on ? "Listening to " + engineName().toLowerCase() + " here" + (lis.state === "on" ? "" : ": WAITING, nothing is heard now") + ". Pieces arriving: " + lis.rate + " a second (50 are due)" + (st ? "; " + st.ms + " milliseconds in store; run dry " + st.dry + (st.dry === 1 ? " time" : " times") : "; the player has not reported yet")
          + "; this browser's sound is " + (lis.ctx ? lis.ctx.state : "not started") + (lis.asks || lis.wakes ? "; put right by itself " + (lis.asks + lis.wakes) + (lis.asks + lis.wakes === 1 ? " time" : " times") + ", the last because " + lis.why.toLowerCase() : "") + ". Click to stop, and give it its own sound back"
        : "Hear " + engineName().toLowerCase() + "'s sound on this computer. About a quarter of a second behind: for listening, not for playing in time. It is quiet itself meanwhile, unless SPK is on", click: () => { if (lis.want) listenStop(); else listenStart(); } }, ACC.browser);
    if (on) button(spx, 5, 24, 13, "SPK", listenSpk(), { tip: listenSpk() ? engineName() + " plays on too while this page listens. Click to make it quiet" : engineName() + " is quiet while this page listens. Click to let it play on too", click: () => { ui.spk = !listenSpk(); keep(); listenTell(); say(listenSpk() ? engineName() + " PLAYS ON TOO." : engineName() + " IS QUIET WHILE THIS PAGE LISTENS."); } }, ACC.browser);
  }
  if (engine) button(xm, 5, 46, 13, link === "up" ? (engine.host === "move" ? "MOVE ON" : "DESK ON") : "LOST", link === "up", { tip: link === "up" ? "The engine is on " + engineName().toLowerCase() + ". This page controls it; closing the page stops nothing" : "The engine is out of reach. It plays on by itself; the page is looking for it",
    click: () => { say(link === "up" ? "THE ENGINE IS ON " + engineName() + ". THIS PAGE CONTROLS IT. CLOSING THE PAGE STOPS NOTHING." : "THE ENGINE ON " + engineName() + " IS OUT OF REACH. IT PLAYS ON BY ITSELF."); midiMenu(xm - 60, 22); } });
  else button(xm, 5, 46, 13, midiN ? "MIDI " + midiN : "MOVE --", midiN > 0, { tip: midiN ? midiN + " MIDI input" + (midiN > 1 ? "s play" : " plays") + " the chosen track" : "The engine is in this browser. Click for MIDI keyboards",
    click: () => midiMenu(xm - 60, 22) });
  const rs = S.res || [], dear = rs[10] > 700;         // the project reckoned at more than a Move can play
  hit(tight ? xc : xc - 20, 5, tight ? 26 : 46, 13, { tip: "The audio thread is busy " + Math.round(cpu * 100) + " percent of the time. " + s[6] + (s[6] === 1 ? " voice sounds" : " voices sound") + (dear ? ". This project is more than a Move can play" : "") + ". Click for the meter",
    click: () => { showRes = !showRes; } });
  if (!tight) text(xc - 20, 8, "CPU", dear ? ACC.warn : showRes ? INK : DIM);
  well(xc, 7, 24, 9); for (let i = 0; i < 7; i++) rect(xc + 2 + i * 3, 9, 2, 5, i < Math.round(cpu * 7) ? (cpu > 0.8 ? REC : ACC.ok) : tight && dear ? ACC.warn : OFF);
  [["SESSION", "SESS"], ["ARRANGE", "ARR"], ["MIX", "MIX"]].forEach(([nm, sh], i) => {
    const on = i === 2 ? mixView : i === 1 ? arrange : !arrange && !mixView;
    button(vx(i), 5, VW[i], 13, tight ? sh : nm, on, { tip: on ? nm + " view is shown" : ["The session view: clips to launch by hand", "The arrange view: the clips along a timeline", "The mix view: the mixer in place of the clips, every track's fader, sends and pan the whole height, with the In/Out section if it is shown"][i],
      click: () => { halfIs("upper"); if (i === 2) setMix(); else setArrange(i === 1); } }, ACC.top);
  });
  if (s[8] & 8) { const ax = vx(1) + VW[1] - 7; rect(ax + 1, 7, 3, 5, REC); rect(ax, 8, 5, 3, REC); }      // the session is being written into the arrangement
  rect(0, 23, W, 1, LINE);
}
// the project as a file: saved from the audio thread's copy, opened into it
const projPicker = document.createElement("input");
projPicker.type = "file"; projPicker.accept = ".json,.zip,application/json,application/zip"; projPicker.style.display = "none";
document.body.appendChild(projPicker);
// The projects read from zips, with their sounds, each by the word its load was sent with, which comes back with the answer: the sounds go in once the
// engine has opened that very project (feedBundle), and a refused one's are let go. Two files can be on their way at once, since the Move takes its time
// to open one (docs/M0-AUDIT.md 634). Another project made, or opened somewhere else, lets them all go
const bundlesIn = new Map();
let loadsSent = 0;
function bundleTake(why) { const b = bundlesIn.get(why); bundlesIn.delete(why); return b || null; }
function bundlesLetGo() { bundlesIn.clear(); }
function saveProject() { if (node) node.port.postMessage({ save: "file" }); }
projPicker.addEventListener("change", async () => {
  const f = projPicker.files[0];
  projPicker.value = "";
  if (!f || !node) return;
  let data = new Uint8Array(await f.arrayBuffer());
  const why = "file" + ++loadsSent; let b = null;
  if (isZip(data)) {                                    // a project exported with its sounds: the folder, zipped
    try { b = await unbundle(data); } catch {}
    if (!b) { if (!(await importLibrary(data))) say("THAT ZIP HOLDS NO FEVERDREAM PROJECT. NOTHING WAS CHANGED."); return; }      // a library of presets and kits is taken in as one
    bundlesIn.set(why, b); data = b.text.slice();
  } else if (presetInfo(utf8.decode(data))) { await importLibrary(data); return; }       // one preset's own file
  node.port.postMessage({ load: data, name: f.name, why }, [data.buffer]);
});
const findPicker = document.createElement("input");
findPicker.type = "file"; findPicker.multiple = true; findPicker.accept = "audio/*,.wav,.aif,.aiff,.mp3,.flac,.ogg"; findPicker.style.display = "none";
document.body.appendChild(findPicker);
findPicker.addEventListener("change", () => { const fs = [...findPicker.files]; findPicker.value = ""; findSounds(fs); });

