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

import { poolOf, unzip, zipStore } from "./bundle.js";

const enc = new TextEncoder(), dec = new TextDecoder();
// a name as it is kept: its letters in the case they were typed, figures, spaces and dashes, eleven at the most
export const tidy = (name) => String(name || "").replace(/[^A-Za-z0-9 \-]/g, "").trim().slice(0, 11);
// two names that differ only in case are one name: a preset saved as Bass replaces BASS, and no two files of a
// library differ only in case, which a disk that ignores case could not hold
export const sameName = (a, b) => String(a).toUpperCase() === String(b).toUpperCase();
const part = (d, keys) => { const o = {}; for (const k of keys) if (d[k] !== undefined) o[k] = d[k]; return o; };

// The preset of a device of track t: place -1 its instrument, 0..3 the effect there. A track's instrument is its synth,
// its sampler, or on a kit the device on pad `pad` (a sampler pad or a drum synth); an audio track has none to save.
// cat: the catalog. Returns { name, kind: "instrument", "sampler", "pad" or "effect", device: the kind's name, text,
// slot and ref: the place and the name of the sound it plays, when that is not one of the engine's own } or null
// where there is nothing to save. The sound itself is the caller's to gather.
export function presetOf(model, t, place, cat, name, pad = 0) {
  const T = model.tracks[t], src = () => T.type === 2 ? T.devices.find((x) => (x.role === "pad" || x.role === "layer") && x.at === pad) : T.type === 3 ? null : T.devices.find((x) => x.role === "src");      // (pad: a pad, or the place of one of a pad's further layers, 32 to 63)
  const d = place < 0 ? src() : T.devices.find((x) => x.role === "ins" && x.at === place), y = d && cat.byType.get(d.type);
  if (!d || !y) return null;
  const nm = tidy(name) || y.name, kind = place >= 0 ? "effect" : T.type === 2 ? "pad" : T.type === 1 ? "sampler" : "instrument";
  const ref = kind !== "effect" && (kind !== "instrument" || d.type === 27) && d.path && !/^(builtin|drum):/.test(d.path) ? d.path : "";
  const pool = kind === "instrument" && d.type === 27 ? poolOf(T) : null;      // an ELASTICAT's: all sixteen of its sounds, by place (docs/M0-AUDIT.md 111)
  const refs = pool ? pool.map((r, slot) => ({ slot, ref: r })).filter((q) => q.slot > 0 && q.ref && !/^(builtin|drum):/.test(q.ref)) : [];
  return { name: nm, kind, device: y.name, slot: T.type === 2 ? pad : 0, ref, refs, text: JSON.stringify({ "feverdream-preset": 1, name: nm, device: part(d, ["type", "uid", "ver", "preset", "path", "p"]), ...(pool ? { pool: pool.map((r, k) => r || (k ? "builtin:16" : "")) } : {}) }) };
}
// what a preset's text says it is, without loading it: { name, type, uid, path: the sound it names, if it names one } or null
export function presetInfo(text) {
  try {
    const j = JSON.parse(text);
    if (isFizz(j)) return { name: tidy(j.name) || "FIZZ SOUND", type: DT_TONE, uid: "", path: "" };
    return j && j["feverdream-preset"] === 1 && j.device ? { name: tidy(j.name), type: j.device.type, uid: j.device.uid || "", path: j.device.path || "" } : null;
  } catch { return null; }
}
// A sound of FIZZ's (a .fizzsnd file: FIZZ's own text, FM TONE's patch in it as FIZZ packs it) is a preset of FM TONE's
// here, kept and loaded as the text it is: the engine reads it (core/store.c, docs/M0-AUDIT.md 102). A FIZZ library
// (.fizzlib) is a zip of them.
const DT_TONE = 26;                                     // FM TONE's kind (core.h)
const isFizz = (j) => !!j && j.format === "fizz-sound" && !!j.patch && typeof j.patch.blob === "string" && (j.patch.blobVersion === 5 || j.patch.blobVersion === 6);
const fizzPreset = (text) => { try { const j = JSON.parse(text); return isFizz(j) ? { name: tidy(j.name) || "FIZZ SOUND", kind: "instrument", device: "FM TONE", text } : null; } catch { return null; } };
// The kit of kit track t: { name, text, refs: the pads that play a sound which is not one of the engine's own, as { slot, ref } }.
// The sounds themselves are the caller's to gather. null where the track is not a kit.
export function kitOf(model, t, name) {
  const T = model.tracks[t];
  if (T.type !== 2) return null;
  const devices = T.devices.filter((d) => d.role === "pad" || d.role === "strip" || d.role === "ins" || d.role === "layer").map((d) => part(d, ["role", "at", "pad", "type", "uid", "ver", "on", "path", "p", "lay"]));      // (a pad's further layers, each with its pad and its place among them: docs/M0-AUDIT.md 82)
  const refs = devices.filter((d) => (d.role === "pad" || d.role === "layer") && d.type === 21 && d.path && !d.path.startsWith("builtin:")).map((d) => ({ slot: d.at, ref: d.path }));
  const nm = tidy(name) || "KIT";
  // its macros and what they hold, and what its pads' random sources and the hand move (docs/M0-AUDIT.md 80): a mapping names its
  // device by its place in the kit (0 a pad, 1 its routing, 2 an effect, 3 a pad's further layer; then which), as the engine writes a kit (core/store.c)
  const maps = (T.maps || []).map((m) => { const d = T.devices.find((q) => q.id === m[0]), what = d ? ["pad", "strip", "ins", "layer"].indexOf(d.role) : -1; return what < 0 ? null : [what, d.at, ...m.slice(1)]; }).filter(Boolean);
  const more = { ...(T.nmac ? { nmac: T.nmac, mac: T.mac || [] } : {}), ...(T.macn ? { macn: T.macn } : {}), ...(maps.length ? { maps } : {}) };
  return { name: nm, text: JSON.stringify({ "feverdream-kit": 1, name: nm, devices, ...more }), refs };
}

// ---------------------------------------------------------------- the library as one file
// lib: { presets: [{ name, kind, device, text, sound: { name, wav } if it carries one }], kits: [{ name, text, sounds: [{ slot, name, wav }] }] }
// The file is a zip: presets/NAME.json (and NAME.wav beside it, for a pad's or a sampler's preset that carries its
// sound), and a folder a kit: kits/NAME/kit.json and kits/NAME/sounds/PAD-NAME.wav.
const fileName = (s) => tidy(s).replace(/ /g, "_") || "UNNAMED";
export function libraryZip(lib) {
  const files = [], seen = new Set(), unique = (base) => { let n = base, i = 2; while (seen.has(n.toUpperCase())) n = base + "-" + i++; seen.add(n.toUpperCase()); return n; };
  for (const p of lib.presets) {
    const base = "presets/" + unique("p:" + fileName(p.name)).slice(2);
    if (p.sound) files.push({ name: base + ".wav", data: p.sound.wav });
    for (const q of p.sounds || []) files.push({ name: base + "." + q.slot + ".wav", data: q.wav });       // an ELASTICAT's other sounds, a file a place
    files.push({ name: base + ".json", data: enc.encode(JSON.stringify({ kind: p.kind, of: p.device, preset: JSON.parse(p.text), ...(p.sound ? { sound: p.sound.name } : {}), ...(p.sounds && p.sounds.length ? { sounds: p.sounds.map((q) => ({ slot: q.slot, name: q.name })) } : {}) })) });
  }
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
    const info = presetInfo(dec.decode(bytes)), fz = fizzPreset(dec.decode(bytes));
    if (fz) return { presets: [fz], kits: [] };
    return info ? { presets: [{ name: info.name || "PRESET", kind: "", device: "", text: dec.decode(bytes) }], kits: [] } : null;
  }
  let all;
  try { all = await unzip(bytes); } catch { return null; }
  const out = { presets: [], kits: [] };
  for (const [name, data] of all) {
    try {
      if (/\.fizzsnd$/i.test(name)) { const fz = fizzPreset(dec.decode(data)); if (fz) out.presets.push(fz); }       // a FIZZ library, or FIZZ sounds put in any zip
      else if (/^presets\/[^/]+\.json$/.test(name)) {
        const j = JSON.parse(dec.decode(data)), info = presetInfo(JSON.stringify(j.preset)), wav = j.sound ? all.get(name.slice(0, -5) + ".wav") : null;
        if (info) out.presets.push({ name: info.name, kind: j.kind || "", device: j.of || "", text: JSON.stringify(j.preset), ...(wav ? { sound: { name: j.sound, wav } } : {}),
          ...(Array.isArray(j.sounds) ? { sounds: j.sounds.map((q) => ({ slot: q.slot, name: q.name, wav: all.get(name.slice(0, -5) + "." + q.slot + ".wav") })).filter((q) => q.wav) } : {}) });
      }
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
  for (const p of more.presets) { const i = lib.presets.findIndex((q) => sameName(q.name, p.name) && q.device === p.device); if (i >= 0) lib.presets[i] = p; else lib.presets.push(p); n++; }
  for (const k of more.kits) { const i = lib.kits.findIndex((q) => sameName(q.name, k.name)); if (i >= 0) lib.kits[i] = k; else lib.kits.push(k); n++; }
  return n;
}
