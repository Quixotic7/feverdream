// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A project and its sounds as one thing to hand over (docs/M0-AUDIT.md 21). A project is a folder: project.json and
// sounds/. Plain saving writes only project.json, which points at its sounds where they are. Exporting makes the
// whole folder, with every sound the project plays copied into sounds/ and the project pointing at those copies, as
// one zip file. Opening that zip gives the project and its sounds back. Nothing here touches the page or the engine:
// it is called with bytes and gives bytes, so the checks run it without a browser.

const enc = new TextEncoder(), dec = new TextDecoder();
const DT_PADSMP = 21, DT_SAMPLER = 19, DT_ZONES = 28, DT_RADIO = 46;

// ---------------------------------------------------------------- what a project plays
// Every sound the project names that is in use and is not one of the engine's own: { t, slot, ref }. A kit's pads
// that hold a sample, a sampler's one sound, and the places of an audio track that a clip plays.
// An ELASTICAT's sounds by place, "" where a place holds none: its first is the one its device names, the rest the
// track's list. A place past the first that holds the starter sound holds nothing. Of a BAD RECEPTION's (device type
// 46) the first eight are its stations', and only a station that keeps a sound names one. [] for any other track
export function poolOf(T) {
  const d = T && T.type === 0 && T.devices && T.devices.find((x) => x.role === "src" && (x.type === 27 || x.type === 31 || x.type === DT_RADIO));      // an ELASTICAT's sixteen, or a WAVES' (its sounds made tables)
  if (!d) return [];
  if (d.type === DT_RADIO) return Array.from({ length: 8 }, (_, k) => { const r = (T.sounds || [])[k] || ""; return ((d.blob || [])[2 + k] | 0) > 0 && r !== "builtin:16" ? r : ""; });      // (how long each kept sound is stands beside the values: core/badrec.h, RXB_KEPT)
  return Array.from({ length: 16 }, (_, k) => { const r = k === 0 && d.type === 27 ? d.path || (T.sounds || [])[0] || "" : (T.sounds || [])[k] || ""; return (k > 0 || d.type === 31) && r === "builtin:16" ? "" : r; });
}
// a ZONES' instrument (device type 28): each zone names its sound. null for any other track
export const zonesSrc = (T) => (T && T.type === 0 && T.devices && T.devices.find((x) => x.role === "src" && x.type === DT_ZONES)) || null;
export function refsOf(model) {
  const out = [];
  model.tracks.forEach((T, t) => {
    const zs = zonesSrc(T);
    if (zs) { (zs.zones || []).forEach((q, slot) => { if (q && q.path) out.push({ t, slot, ref: q.path, zone: true }); }); return; }      // ZONES: zone n's sound, at place n (docs/DEVICES-PLAN.md 4)
    if (T.type === 2) { for (const d of T.devices) if ((d.role === "pad" || d.role === "layer") && d.type === DT_PADSMP && d.path) out.push({ t, slot: d.at, ref: d.path }); }      // (a pad's further layers too: each at a place of its own, 32 to 63)
    else if (T.type === 1) { const d = T.devices.find((x) => x.role === "src" && x.type === DT_SAMPLER); if (d && d.path) out.push({ t, slot: 0, ref: d.path }); }
    else if (T.type === 0) poolOf(T).forEach((ref, slot) => { if (ref) out.push({ t, slot, ref }); });      // an ELASTICAT's sixteen (docs/M0-AUDIT.md 110), a WAVES', a BAD RECEPTION's kept sounds
    else if (T.type === 3) { const used = new Set(T.clips.filter((q) => q.au).map((q) => q.au[0] - 1)); (T.sounds || []).forEach((ref, slot) => { if (used.has(slot) && ref) out.push({ t, slot, ref }); }); }
  });
  return out.filter((r) => !r.ref.startsWith("builtin:"));
}
// the places a clean would empty, by the engine's own rule (core/cmd.def, SOUNDS_CLEAN), as far as a client's copy shows them
export function unusedOf(model) {
  const out = [];
  model.tracks.forEach((T, t) => {
    if (T.type !== 3) return;
    const used = new Set(T.clips.filter((q) => q.au).map((q) => q.au[0] - 1));
    (T.sounds || []).forEach((ref, slot) => { if (!used.has(slot) && ref && !ref.startsWith("builtin:")) out.push({ t, slot, ref }); });
  });
  return out;
}
// what a reference is called, for matching a file to it: the file's own name without its folder, its ending, or the
// mark a stored sound carries of what it holds; capitals
export function nameOf(ref) {
  return String(ref || "").replace(/^(page|proj):/, "").replace(/^.*[\/\\]/, "").replace(/\.[A-Za-z0-9]+$/, "").replace(/-[0-9a-f]{8}$/, "").replace(/_/g, " ").toUpperCase().slice(0, 23).trim();
}
// the same sound under the same name is the same file: the name, then eight digits of what it holds (as core/sounds.c)
export function fileFor(name, floats) {
  const b = new Uint8Array(floats.buffer, floats.byteOffset, floats.byteLength);
  let h = 2166136261;
  for (let i = 0; i < b.length; i++) h = Math.imul(h ^ b[i], 16777619) >>> 0;
  const clean = [...String(name || "").slice(0, 23)].map((c) => /[A-Za-z0-9-]/.test(c) ? c : "_").join("") || "S";
  return clean + "-" + h.toString(16).padStart(8, "0") + ".wav";
}

// ---------------------------------------------------------------- WAV
export function wavHead(count, rate = 44100, ch = 1) {   // the 44 bytes before the samples of a 32-bit float file: count samples in all
  const b = new Uint8Array(44), v = new DataView(b.buffer);
  b.set(enc.encode("RIFF"), 0); v.setUint32(4, 36 + count * 4, true); b.set(enc.encode("WAVEfmt "), 8); v.setUint32(16, 16, true);
  v.setUint16(20, 3, true); v.setUint16(22, ch, true); v.setUint32(24, rate, true); v.setUint32(28, rate * 4 * ch, true); v.setUint16(32, 4 * ch, true); v.setUint16(34, 32, true);
  b.set(enc.encode("data"), 36); v.setUint32(40, count * 4, true);
  return b;
}
export function wavFloat(data, rate = 44100, ch = 1) {  // 32-bit float; of two channels, data holds the left's frames and then the right's
  ch = ch === 2 ? 2 : 1;
  const b = new Uint8Array(44 + data.length * 4), v = new DataView(b.buffer);
  b.set(wavHead(data.length, rate, ch), 0);
  if (ch === 2) { const n = data.length >> 1; for (let i = 0; i < n; i++) { v.setFloat32(44 + i * 8, data[i], true); v.setFloat32(48 + i * 8, data[n + i], true); } }
  else b.set(new Uint8Array(data.buffer, data.byteOffset, data.byteLength), 44);
  return b;
}
// PCM of 8, 16, 24 or 32 bits or 32-bit float. Two channels are kept (ch 2: the left's frames, then the right's);
// any other number is folded to one. null: not a WAV file this can read
export function wavRead(bytes) {
  const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength), tag = (o) => dec.decode(bytes.subarray(o, o + 4));
  if (bytes.length < 44 || tag(0) !== "RIFF" || tag(8) !== "WAVE") return null;
  let fmt = null;
  for (let at = 12; at + 8 <= bytes.length;) {
    const id = tag(at), sz = v.getUint32(at + 4, true);
    if (id === "fmt ") fmt = { tag: v.getUint16(at + 8, true), ch: v.getUint16(at + 10, true), rate: v.getUint32(at + 12, true), bits: v.getUint16(at + 22, true) };
    else if (id === "data" && fmt) {
      const bps = fmt.bits / 8, n = Math.floor(Math.min(sz, bytes.length - at - 8) / (fmt.ch * bps)), two = fmt.ch === 2, data = new Float32Array(two ? n * 2 : n);
      if (fmt.tag === 0xFFFE) fmt.tag = fmt.bits === 32 ? 3 : 1;
      if ((fmt.tag !== 1 && fmt.tag !== 3) || !fmt.ch || !bps) return null;
      for (let i = 0; i < n; i++) {
        let x = 0;
        for (let c = 0; c < fmt.ch; c++) {
          const o = at + 8 + (i * fmt.ch + c) * bps;
          const y = fmt.tag === 3 && bps === 4 ? v.getFloat32(o, true) : bps === 1 ? (bytes[o] - 128) / 128 : bps === 2 ? v.getInt16(o, true) / 32768
            : bps === 3 ? ((v.getInt8(o + 2) << 16) | (bytes[o + 1] << 8) | bytes[o]) / 8388608 : v.getInt32(o, true) / 2147483648;
          if (two) data[c * n + i] = y; else x += y;
        }
        if (!two) data[i] = x / fmt.ch;
      }
      return { data, rate: fmt.rate, ch: two ? 2 : 1 };
    }
    at += 8 + sz + (sz & 1);
  }
  return null;
}

// ---------------------------------------------------------------- zip
let CRC = null;
export function crc32(b, prev = 0) {                    // prev: what the bytes before these came to, for a file made in pieces
  if (!CRC) { CRC = new Uint32Array(256); for (let n = 0; n < 256; n++) { let c = n; for (let k = 0; k < 8; k++) c = c & 1 ? 0xEDB88320 ^ (c >>> 1) : c >>> 1; CRC[n] = c >>> 0; } }
  let c = (prev ^ 0xFFFFFFFF) >>> 0;
  for (let i = 0; i < b.length; i++) c = CRC[(c ^ b[i]) & 255] ^ (c >>> 8);
  return (c ^ 0xFFFFFFFF) >>> 0;
}
// files: [{ name, data }]. Stored, not squeezed: sound barely shrinks, and any unzip opens it
export function zipStore(files) {
  const parts = zipParts(files), out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0));
  let o = 0;
  for (const p of parts) { out.set(p, o); o += p.length; }
  return out;
}
// the same, as the pieces that make it (a file may be in pieces itself: { name, parts, size, crc }): a Blob takes them as they are, so a song's stems are never held twice
export function zipParts(files) {
  const parts = [], central = [];
  let at = 0;
  for (const f of files) {
    const name = enc.encode(f.name), crc = f.parts ? f.crc : crc32(f.data), len = f.parts ? f.size : f.data.length, h = new Uint8Array(30 + name.length), v = new DataView(h.buffer);
    v.setUint32(0, 0x04034b50, true); v.setUint16(4, 20, true); v.setUint16(6, 0x0800, true); v.setUint16(8, 0, true); v.setUint32(10, 0x00210000, true);
    v.setUint32(14, crc, true); v.setUint32(18, len, true); v.setUint32(22, len, true); v.setUint16(26, name.length, true);
    h.set(name, 30);
    const c = new Uint8Array(46 + name.length), w = new DataView(c.buffer);
    w.setUint32(0, 0x02014b50, true); w.setUint16(4, 20, true); w.setUint16(6, 20, true); w.setUint16(8, 0x0800, true); w.setUint32(12, 0x00210000, true);
    w.setUint32(16, crc, true); w.setUint32(20, len, true); w.setUint32(24, len, true); w.setUint16(28, name.length, true); w.setUint32(42, at, true);
    c.set(name, 46);
    parts.push(h, ...(f.parts || [f.data])); central.push(c);
    at += h.length + len;
  }
  const cn = central.reduce((n, c) => n + c.length, 0), end = new Uint8Array(22), e = new DataView(end.buffer);
  e.setUint32(0, 0x06054b50, true); e.setUint16(8, files.length, true); e.setUint16(10, files.length, true); e.setUint32(12, cn, true); e.setUint32(16, at, true);
  return [...parts, ...central, end];
}
// Map of name to bytes. Reads what zipStore writes and what a computer's own "compress" makes (stored or deflated)
export async function unzip(bytes) {
  const v = new DataView(bytes.buffer, bytes.byteOffset, bytes.byteLength), out = new Map();
  let e = bytes.length - 22;
  while (e >= 0 && v.getUint32(e, true) !== 0x06054b50) e--;
  if (e < 0) throw new Error("not a zip file");
  const n = v.getUint16(e + 10, true);
  let at = v.getUint32(e + 16, true);
  for (let i = 0; i < n && at + 46 <= bytes.length && v.getUint32(at, true) === 0x02014b50; i++) {
    const method = v.getUint16(at + 10, true), csize = v.getUint32(at + 20, true), nl = v.getUint16(at + 28, true), xl = v.getUint16(at + 30, true), cl = v.getUint16(at + 32, true), lo = v.getUint32(at + 42, true);
    const name = dec.decode(bytes.subarray(at + 46, at + 46 + nl)), ds = lo + 30 + v.getUint16(lo + 26, true) + v.getUint16(lo + 28, true), raw = bytes.subarray(ds, ds + csize);
    if (!name.endsWith("/") && !name.startsWith("__MACOSX/")) {
      if (method === 0) out.set(name, raw.slice());
      else if (method === 8) out.set(name, new Uint8Array(await new Response(new Blob([raw]).stream().pipeThrough(new DecompressionStream("deflate-raw"))).arrayBuffer()));
    }
    at += 46 + nl + xl + cl;
  }
  return out;
}

// ---------------------------------------------------------------- the bundle
// text: the project's file. sounds: Map of "track:place" to { file, bytes } for every sound that could be had.
// Returns { zip, kept, lost }: the folder as a zip, how many places now point into it, and the references left as
// they were because their sound could not be had (they stay pointers, and will show as missing elsewhere).
export function bundle(text, sounds, folder = "feverdream-project") {
  const model = JSON.parse(typeof text === "string" ? text : dec.decode(text)), files = new Map(), lost = [];
  let kept = 0;
  for (const r of refsOf(model)) {
    const s = sounds.get(r.t + ":" + r.slot), T = model.tracks[r.t];
    if (!s) { lost.push(r); continue; }
    files.set(s.file, s.bytes);
    const ref = "proj:" + s.file;
    if (r.zone) zonesSrc(T).zones[r.slot].path = ref;
    else if (T.type === 3) T.sounds[r.slot] = ref;
    else if (T.type === 0) { if (!T.sounds) T.sounds = Array.from({ length: 16 }, (_, k) => k ? "builtin:16" : ""); T.sounds[r.slot] = ref; if (r.slot === 0) T.devices.find((d) => d.role === "src").path = ref; }
    else (T.type === 2 ? T.devices.find((d) => (d.role === "pad" || d.role === "layer") && d.at === r.slot) : T.devices.find((d) => d.role === "src")).path = ref;
    kept++;
  }
  const list = [{ name: folder + "/project.json", data: enc.encode(JSON.stringify(model)) }];
  for (const [file, bytes] of files) list.push({ name: folder + "/sounds/" + file, data: bytes });
  return { zip: zipStore(list), kept, lost };
}
// A bundle opened: { text, model, sounds: Map of file name to bytes }. The folder may be at the top of the zip or one
// level in. null: no project in it.
export async function unbundle(bytes) {
  const all = await unzip(bytes), pj = [...all.keys()].filter((k) => k === "project.json" || k.endsWith("/project.json")).sort((a, b) => a.length - b.length)[0];
  if (pj === undefined) return null;
  const root = pj.slice(0, pj.length - "project.json".length), sounds = new Map();
  for (const [k, b] of all) if (k.startsWith(root + "sounds/")) sounds.set(k.slice(root.length + 7), b);
  return { text: all.get(pj), model: JSON.parse(dec.decode(all.get(pj))), sounds };
}
export const isZip = (bytes) => bytes.length > 4 && bytes[0] === 0x50 && bytes[1] === 0x4b;
