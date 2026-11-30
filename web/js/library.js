// SPDX-License-Identifier: MPL-2.0
// Presets and kits (docs/M0-AUDIT.md 28). A preset is one device's values under a name; a kit is a Drum Rack as one
// thing: its pads, each pad's routing and the track's effects. Neither belongs to a project: they are a person's own,
// kept in a library and put into whatever project is open.
//
// Both are text, made here from the page's own copy of the project (a device is written exactly as the project file
// writes it) and put into the engine by a command (core/cmd.def: PRESET_LOAD, KIT_LOAD). So the same text works
// whether the engine is in the page, on the desk host or on the Move, and nothing here touches the engine.
//
// A kit's sounds follow the rule for a project's sounds: a pad that points at a file goes on pointing at it; a sound
// that only the page holds travels with the kit, as a WAV beside its text.

import { unzip, zipStore } from "./bundle.js";

const enc = new TextEncoder(), dec = new TextDecoder();
export const tidy = (name) => String(name || "").toUpperCase().replace(/[^A-Z0-9 \-]/g, "").trim().slice(0, 11);
const part = (d, keys) => { const o = {}; for (const k of keys) if (d[k] !== undefined) o[k] = d[k]; return o; };

// The preset of a device of track t: place -1 its instrument (a synth track's), 0..3 the effect there. cat: the catalog.
// Returns { name, kind: "instrument" or "effect", device: the kind's name, text } or null where there is nothing to save.
export function presetOf(model, t, place, cat, name) {
  const T = model.tracks[t], d = place < 0 ? (T.type === 0 ? T.devices.find((x) => x.role === "src") : null) : T.devices.find((x) => x.role === "ins" && x.at === place);
  const y = d && cat.byType.get(d.type);
  if (!d || !y) return null;
  const nm = tidy(name) || y.name;
  return { name: nm, kind: place < 0 ? "instrument" : "effect", device: y.name, text: JSON.stringify({ "feverdream-preset": 1, name: nm, device: part(d, ["type", "uid", "ver", "preset", "p"]) }) };
}
// what a preset's text says it is, without loading it: { name, type, uid } or null
export function presetInfo(text) {
  try { const j = JSON.parse(text); return j && j["feverdream-preset"] === 1 && j.device ? { name: tidy(j.name), type: j.device.type, uid: j.device.uid || "" } : null; } catch { return null; }
}
// The kit of kit track t: { name, text, refs: the pads that play a sound which is not one of the engine's own, as { slot, ref } }.
// The sounds themselves are the caller's to gather. null where the track is not a kit.
export function kitOf(model, t, name) {
  const T = model.tracks[t];
  if (T.type !== 2) return null;
  const devices = T.devices.filter((d) => d.role === "pad" || d.role === "strip" || d.role === "ins").map((d) => part(d, ["role", "at", "type", "uid", "ver", "on", "path", "p"]));
  const refs = devices.filter((d) => d.role === "pad" && d.type === 21 && d.path && !d.path.startsWith("builtin:")).map((d) => ({ slot: d.at, ref: d.path }));
  const nm = tidy(name) || "KIT";
  return { name: nm, text: JSON.stringify({ "feverdream-kit": 1, name: nm, devices }), refs };
}

// ---------------------------------------------------------------- the library as one file
// lib: { presets: [{ name, kind, device, text }], kits: [{ name, text, sounds: [{ slot, name, wav }] }] }
// The file is a zip: presets/NAME.json, and a folder a kit: kits/NAME/kit.json and kits/NAME/sounds/PAD-NAME.wav.
const fileName = (s) => tidy(s).replace(/ /g, "_") || "UNNAMED";
export function libraryZip(lib) {
  const files = [], seen = new Set(), unique = (base) => { let n = base, i = 2; while (seen.has(n)) n = base + "-" + i++; seen.add(n); return n; };
  for (const p of lib.presets) files.push({ name: "presets/" + unique("p:" + fileName(p.name)).slice(2) + ".json", data: enc.encode(JSON.stringify({ kind: p.kind, of: p.device, preset: JSON.parse(p.text) })) });
  for (const k of lib.kits) {
    const dir = "kits/" + unique("k:" + fileName(k.name)).slice(2) + "/", sounds = {};
    for (const s of k.sounds || []) { const f = String(s.slot + 1).padStart(2, "0") + "-" + fileName(s.name) + ".wav"; sounds[s.slot] = { file: f, name: s.name }; files.push({ name: dir + "sounds/" + f, data: s.wav }); }
    files.push({ name: dir + "kit.json", data: enc.encode(JSON.stringify({ kit: JSON.parse(k.text), sounds })) });
  }
  return zipStore(files);
}
// A library read back out of such a file; also takes one preset's own text. null: neither.
export async function libraryFrom(bytes) {
  if (!(bytes.length > 4 && bytes[0] === 0x50 && bytes[1] === 0x4b)) {
    const info = presetInfo(dec.decode(bytes));
    return info ? { presets: [{ name: info.name || "PRESET", kind: "", device: "", text: dec.decode(bytes) }], kits: [] } : null;
  }
  let all;
  try { all = await unzip(bytes); } catch { return null; }
  const out = { presets: [], kits: [] };
  for (const [name, data] of all) {
    try {
      if (/^presets\/[^/]+\.json$/.test(name)) { const j = JSON.parse(dec.decode(data)), info = presetInfo(JSON.stringify(j.preset)); if (info) out.presets.push({ name: info.name, kind: j.kind || "", device: j.of || "", text: JSON.stringify(j.preset) }); }
      else if (/^kits\/[^/]+\/kit\.json$/.test(name)) {
        const j = JSON.parse(dec.decode(data)), dir = name.slice(0, -8), sounds = [];
        if (!j.kit || j.kit["feverdream-kit"] !== 1) continue;
        for (const [slot, s] of Object.entries(j.sounds || {})) { const wav = all.get(dir + "sounds/" + s.file); if (wav) sounds.push({ slot: +slot, name: s.name, wav }); }
        out.kits.push({ name: tidy(j.kit.name) || "KIT", text: JSON.stringify(j.kit), sounds });
      }
    } catch {}
  }
  return out.presets.length || out.kits.length ? out : null;
}
// one library's things into another: a thing of the same name and kind is replaced. Returns how many went in.
export function merge(lib, more) {
  let n = 0;
  for (const p of more.presets) { const i = lib.presets.findIndex((q) => q.name === p.name && q.device === p.device); if (i >= 0) lib.presets[i] = p; else lib.presets.push(p); n++; }
  for (const k of more.kits) { const i = lib.kits.findIndex((q) => q.name === k.name); if (i >= 0) lib.kits[i] = k; else lib.kits.push(k); n++; }
  return n;
}
