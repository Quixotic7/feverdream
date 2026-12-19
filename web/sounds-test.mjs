// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Checks of a project's sounds (docs/M0-AUDIT.md 21): a project points at its sounds; a sound with no source is
// stored in the project's folder; missing sounds are said to be missing and can be found again; unused sounds can be
// cleaned out; a project can be exported as one folder with every sound inside. No browser and no sound.
//   node web/sounds-test.mjs        (make sounds-test builds what it needs first)
// The first half runs the page's engine (web/fd.wasm) and the page's bundle code. The second starts the desk host
// with a project folder of its own under build/, and looks at the files it writes there.
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, statSync, unlinkSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { CALLS, command, sender } from "./js/cmds.js";
import { applyDelta, canon, fromSnapshot } from "./js/model.js";
import { catalogFrom, find } from "./js/devices.js";
import { RemotePort } from "./js/remote.js";
import { startEngine } from "./js/extdev.js";
import { bundle, fileFor, isZip, nameOf, refsOf, unbundle, unusedOf, unzip, wavFloat, wavRead, zipStore } from "./js/bundle.js";
// Every reply is read whole as it comes (docs/M0-AUDIT.md 487). The host ends each reply by closing its connection, and
// Node 24's own fetch fails an assertion inside it ("assert(!this.paused)") when a connection closes under a reply left
// unread; a check that wants only the status, or only a header, would leave one. Node 26 does not; GitHub's does
const fetchRaw = globalThis.fetch;
globalThis.fetch = async (u, o) => {
  const r = await fetchRaw(u, o), b = await r.arrayBuffer();
  return new Response(r.status === 204 || r.status === 304 ? null : b, { status: r.status, statusText: r.statusText, headers: r.headers });
};

const web = dirname(fileURLToPath(import.meta.url)), utf8 = new TextDecoder(), sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 6000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (f()) return true; await sleep(25); } return false; };
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
const tone = (n, hz) => { const a = new Float32Array(n); for (let i = 0; i < n; i++) a[i] = 0.25 * Math.sin(2 * Math.PI * hz * i / 44100); return a; };
const TONE = tone(30000, 440), LOW = tone(20000, 110);

// ---------------------------------------------------------------- the page's engine and the bundle code
const wasm = new WebAssembly.Module(readFileSync(join(web, "fd.wasm")));
function engine() {
  const x = { ...startEngine(wasm).x };
  const tx = sender(x);
  for (const name of Object.keys(CALLS)) x[name] = (...a) => { const m = command(name, a, { lock: { c: 0, step: -1 }, inst: () => 0 }); x.last = tx(m.name, m.k, m.blob); return name === "w_load" ? +x.last.ok : x.last.result; };
  x.text = () => Buffer.from(new Uint8Array(x.memory.buffer, x.w_save(), x.w_savelen())).toString("latin1");
  x.model = () => JSON.parse(x.text());
  x.load = (s) => x.w_load(new Uint8Array(Buffer.from(s, "latin1")));
  x.miss = (t) => new Float32Array(x.memory.buffer, x.w_state(), 176)[16 + t * 20 + 19];
  return x;
}
{
  const z = zipStore([{ name: "a/project.json", data: new Uint8Array([1, 2, 3]) }, { name: "a/sounds/x.wav", data: wavFloat(TONE) }]), back = await unzip(z), w = wavRead(back.get("a/sounds/x.wav"));
  ok("a zip written here opens here, and a sound written as a WAV reads back the same", isZip(z) && back.size === 2 && back.get("a/project.json")[2] === 3 && w.rate === 44100 && w.data.length === TONE.length && w.data.every((v, i) => v === TONE[i]),
    z.length + " bytes, " + back.size + " files");
  ok("a reference's name is the file's own, without its folder, its ending or its mark", nameOf("proj:KICK_LONG-0a1b2c3d.wav") === "KICK LONG" && nameOf("/data/UserData/Samples/Snare 2.WAV") === "SNARE 2" && nameOf("page:TONE") === "TONE" && nameOf("tone.wav") === "TONE");
}
{
  const x = engine();
  x.w_new();
  x.w_sample(0, 7, TONE, "TONE");
  x.w_tracktype(3, 3);
  x.w_sample(3, 2, LOW, "LOW"); x.w_audioclip(3, 0, 0, 2, 0);
  x.w_sample(3, 5, TONE, "SPARE");                      // a sound no clip plays
  const m = x.model(), refs = refsOf(m);
  ok("in the page's engine a loaded sound is the page's to hold, and the project says so", find(m.tracks[0].devices, "pad", 7).path === "page:TONE" && m.tracks[3].sounds[2] === "page:LOW" && x.miss(0) === 0 && x.miss(3) === 0);
  ok("what a project plays: its kit's samples and the audio places its clips name, not the starter sounds, not the spare", refs.length === 2 && refs[0].t === 0 && refs[0].slot === 7 && refs[1].t === 3 && refs[1].slot === 2
    && unusedOf(m).length === 1 && unusedOf(m)[0].slot === 5, JSON.stringify(refs));
  // opened where the sounds are not: each is missing, the project still names it, and sending it again finds it
  const y = engine(); y.load(x.text());
  const lost = [y.miss(0), y.miss(3)], named = find(y.model().tracks[0].devices, "pad", 7).path;
  y.w_sample(0, 7, TONE, "TONE");
  ok("a project opened without its sounds says which are missing, goes on naming them, and takes one back", lost[0] === 1 << 7 && lost[1] === (1 << 2 | 1 << 5) && named === "page:TONE" && y.miss(0) === 0 && y.miss(3) === lost[1],
    "missing on the kit: bit " + Math.log2(lost[0]) + "; after it was sent again: " + y.miss(0));
  // exported: one folder, every sound it plays inside, the project pointing into it
  const got = new Map([["0:7", { file: fileFor("TONE", TONE), bytes: wavFloat(TONE) }], ["3:2", { file: fileFor("LOW", LOW), bytes: wavFloat(LOW) }]]);
  const b = bundle(x.text(), got, "my-song"), files = await unzip(b.zip), un = await unbundle(b.zip);
  ok("an export is one folder: the project and, in sounds/, every sound it plays and no other", b.kept === 2 && b.lost.length === 0 && [...files.keys()].sort().join(" ") === ["my-song/project.json", "my-song/sounds/" + fileFor("LOW", LOW), "my-song/sounds/" + fileFor("TONE", TONE)].sort().join(" ")
    && un.sounds.size === 2, [...files.keys()].join(", "));
  const zm = un.model;
  ok("the exported project points into its own folder", find(zm.tracks[0].devices, "pad", 7).path === "proj:" + fileFor("TONE", TONE) && zm.tracks[3].sounds[2] === "proj:" + fileFor("LOW", LOW) && zm.tracks[3].sounds[5] === "page:SPARE");
  const w = engine(); w.load(utf8.decode(un.text));
  const opened = w.last.ok, before = [w.miss(0), w.miss(3)];
  for (const r of refsOf(w.model())) { const s = wavRead(un.sounds.get(r.ref.slice(5))); w.w_sample(r.t, r.slot, s.data, nameOf(r.ref)); }
  const same = (a, c) => canon({ ...a, tracks: a.tracks.map((T) => ({ ...T, sounds: 0, devices: T.devices.map((d) => ({ ...d, path: 0 })) })) }) === canon({ ...c, tracks: c.tracks.map((T) => ({ ...T, sounds: 0, devices: T.devices.map((d) => ({ ...d, path: 0 })) })) });
  ok("the export opens as a project, its sounds go back in, and apart from where the sounds are it is the same project", opened && before[0] === 1 << 7 && w.miss(0) === 0 && (w.miss(3) & 1 << 2) === 0 && same(x.model(), w.model()),
    "missing before its sounds went in: " + before.join(" and ") + "; after: " + w.miss(0) + " and " + w.miss(3));
  const half = bundle(x.text(), new Map([["0:7", got.get("0:7")]]));
  ok("a sound that could not be had stays a pointer, and the export says so", half.kept === 1 && half.lost.length === 1 && half.lost[0].t === 3);
  // cleaned
  const n = x.w_clean(), after = x.model();
  ok("cleaning lets go of the sound nothing plays, and of nothing else", n === 1 && after.tracks[3].sounds[5].startsWith("builtin:") && after.tracks[3].sounds[2] === "page:LOW" && find(after.tracks[0].devices, "pad", 7).path === "page:TONE" && unusedOf(after).length === 0,
    n + " place emptied");
  ok("and cleaning a clean project changes nothing", x.w_clean() === 0 && canon(x.model()) === canon(after));
}

// ---------------------------------------------------------------- a host with files: the project's folder
const PORT = 7741, base = "http://127.0.0.1:" + PORT, DIR = join(web, "../build/sounds-test"), EXT = join(DIR, "elsewhere");
rmSync(DIR, { recursive: true, force: true });
mkdirSync(EXT, { recursive: true });
writeFileSync(join(EXT, "Outside Kick.wav"), wavFloat(LOW));     // a sound that lives somewhere else: the project is to point at it
const folder = join(DIR, "project");
// two sample libraries for the host to list (docs/M0-AUDIT.md 58): a person's own, and one laid out as the Move's is
const LIBM = join(DIR, "mine"), LIBC = join(DIR, "corelib"), LIBK = join(DIR, "corekits");
function aiff(a, { bits = 16, ch = 1, sowt = false } = {}) {       // an AIFF file of those samples
  const bps = bits / 8, data = Buffer.alloc(a.length * ch * bps);
  for (let i = 0; i < a.length; i++) for (let c = 0; c < ch; c++) {
    const o = (i * ch + c) * bps, v = Math.round(a[i] * (bits === 16 ? 32767 : 8388607));
    if (bits === 16) { if (sowt) data.writeInt16LE(v, o); else data.writeInt16BE(v, o); } else data.writeIntBE(v, o, 3);
  }
  const comm = Buffer.alloc(sowt ? 24 : 18);
  comm.writeInt16BE(ch, 0); comm.writeUInt32BE(a.length, 2); comm.writeInt16BE(bits, 6);
  comm.writeUInt16BE(16383 + 15, 8); comm.writeUInt32BE(44100 * 65536, 10); comm.writeUInt32BE(0, 14);     // 44100, as the ten-byte number AIFF keeps
  if (sowt) comm.write("sowt", 18, "latin1");
  const h4 = (id, n) => { const b = Buffer.alloc(8); b.write(id, 0, "latin1"); b.writeUInt32BE(n, 4); return b; };
  const body = Buffer.concat([Buffer.from(sowt ? "AIFC" : "AIFF", "latin1"), h4("COMM", comm.length), comm, h4("SSND", data.length + 8), Buffer.alloc(8), data]);
  return Buffer.concat([h4("FORM", body.length), body]);
}
mkdirSync(join(LIBM, "My Kicks"), { recursive: true }); mkdirSync(join(LIBC, "Drums", "Kick"), { recursive: true }); mkdirSync(join(LIBC, "Loops"), { recursive: true });
writeFileSync(join(LIBM, "My Kicks", "Kick (dry).wav"), wavFloat(LOW)); writeFileSync(join(LIBM, "Loose.wav"), wavFloat(TONE)); writeFileSync(join(LIBM, ".hidden.wav"), wavFloat(TONE));
writeFileSync(join(LIBC, "Drums", "Kick", "Kick 808.aif"), aiff(LOW)); writeFileSync(join(LIBC, "Drums", "Kick", "Wide 24.aif"), aiff(TONE, { bits: 24, ch: 2 }));
writeFileSync(join(LIBC, "Loops", "Loop.aifc"), aiff(TONE, { sowt: true })); writeFileSync(join(LIBC, "Loops", "Not A Sound.aif"), "words, not sound"); writeFileSync(join(LIBC, "Drums", "notes.txt"), "x");
writeFileSync(join(DIR, "secret.txt"), "outside both libraries");
// one of the Move's own kits, as the Move writes them (docs/M0-AUDIT.md 64): two pads on samples of its library, one on a sample that is not there
{
  const cell = (file, par) => ({ kind: "drumCell", parameters: { Volume: 0, Voice_Gain: 1, Voice_Envelope_Mode: "A-H-D", Voice_Envelope_Decay: 10, Voice_Filter_On: true, Voice_Filter_Type: "Lowpass", Voice_Filter_Frequency: 22000, ...par },
    deviceData: { sampleUri: "ableton:/packs/abl-core-library/Samples/" + file.split("/").map(encodeURIComponent).join("/") } });
  const chain = (note, dev, choke) => ({ devices: [dev], mixer: { pan: 0, volume: 0 }, drumZoneSettings: { receivingNote: note, sendingNote: 60, chokeGroup: choke } });
  const rack = { kind: "drumRack", chains: [chain(36, cell("Drums/Kick/Kick 808.aif", { Volume: -12 }), null), chain(38, cell("Drums/Kick/Wide 24.aif", { Voice_Transpose: 12 }), 2), chain(40, cell("Drums/Hat/Gone.wav", {}), null)] };
  mkdirSync(join(LIBK, "Desk"), { recursive: true });
  writeFileSync(join(LIBK, "Desk", "Small Kit.json"), JSON.stringify({ kind: "instrumentRack", name: "Small Kit", chains: [{ devices: [rack, { kind: "saturator" }] }] }));
  writeFileSync(join(LIBK, "Desk", "No Kit Here.json"), JSON.stringify({ kind: "instrumentRack", chains: [{ devices: [{ kind: "drift" }] }] }));
}
let host = null;
async function start() {
  host = spawn(join(web, "../build/tools/fd-host"), ["--port", String(PORT), "--www", web, "--seconds", "60", "--data", folder], { stdio: ["ignore", "pipe", "inherit"], env: { ...process.env, FD_SAMPLES: LIBM, FD_CORELIB: LIBC, FD_COREKITS: LIBK } });
  for (let i = 0; i < 100; i++) { try { if ((await fetch(base + "/engine")).ok) return; } catch {} await sleep(50); }
  throw new Error("the desk host did not start");
}
const stop = async () => { host.kill("SIGTERM"); await new Promise((r) => host.once("exit", r)); };
function client() {
  const c = { port: new RemotePort("ws://127.0.0.1:" + PORT + "/ws"), model: null, tele: null, refused: [], got: [] };
  c.port.onmessage = ({ data: d }) => {
    if (d.catalog) c.cat = catalogFrom(d.catalog);
    if (d.snapshot) c.model = fromSnapshot(utf8.decode(d.snapshot));
    if (d.delta && c.model && !applyDelta(c.model, JSON.parse(utf8.decode(d.delta)))) c.port.postMessage({ want: "snapshot" });
    if (d.state) c.tele = d;
    if (d.answer && !d.answer.ok) c.refused.push(d.answer.words);      // (a refusal: its answer, js/remote.js)
    if (d.project || d.loaded !== undefined) c.got.push(d);
  };
  c.send = (f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 }, inst: () => 0 }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 1 }); };
  c.pad = (t, i) => find(c.model.tracks[t].devices, "pad", i).path;
  c.miss = (t) => c.tele.state[16 + t * 20 + 19];
  c.save = async () => { const n = c.got.length; c.port.postMessage({ save: "file" }); await until(() => c.got.length > n); return c.got[c.got.length - 1].project; };
  c.open = async (bytes) => { const n = c.got.length; c.port.postMessage({ load: bytes.slice(), name: "x", why: "open" }); await until(() => c.got.length > n, 8000); await sleep(400); return c.got[c.got.length - 1].loaded; };
  c.close = () => { c.port.ws.onclose = null; c.port.ws.close(); };
  return c;
}
const stored = () => existsSync(join(folder, "sounds")) ? readdirSync(join(folder, "sounds")).sort() : [];
try {
  await start();
  let C = client();
  await until(() => C.model && C.tele && C.cat);
  C.send("w_new");
  await until(() => C.model.tracks[0].clips.length <= 1 && C.pad(0, 7).startsWith("builtin:"));
  C.send("w_sample", 0, 7, TONE, "TONE");
  const want = fileFor("TONE", TONE);
  const up = await until(() => C.pad(0, 7) === "proj:" + want);
  ok("a sound sent up from a page has no source to point at: the host stores it in the project's folder, and the project names that file",
    up && stored().join(" ") === want && statSync(join(folder, "sounds", want)).size === 44 + 4 * TONE.length, "the pad holds " + C.pad(0, 7) + "; sounds/ holds " + stored().join(", "));
  const back = wavRead(new Uint8Array(readFileSync(join(folder, "sounds", want))));
  ok("the stored file is the sound, sample for sample", !!back && back.data.length === TONE.length && back.data.every((v, i) => v === TONE[i]));
  C.send("w_sample", 0, 8, TONE, "TONE");
  await until(() => C.pad(0, 8) === "proj:" + want);
  ok("the same sound kept twice is one file", C.pad(0, 8) === C.pad(0, 7) && stored().length === 1);
  // a sound that lives elsewhere: pointed at, never copied
  let text = utf8.decode(await C.save());
  const ext = join(EXT, "Outside Kick.wav");
  let pj = JSON.parse(text); find(pj.tracks[0].devices, "pad", 2).path = ext;
  ok("a project that points at a file elsewhere opens with that sound, and copies nothing", await C.open(new TextEncoder().encode(JSON.stringify(pj))) && await until(() => C.pad(0, 2) === ext) && C.miss(0) === 0 && stored().length === 1,
    "pad 3 holds " + C.pad(0, 2) + "; missing bits " + C.miss(0));
  // the server hands out a sound's file, and only a sound's file
  const r7 = await fetch(base + "/sound/0/7"), b7 = new Uint8Array(await r7.arrayBuffer()), r2 = await fetch(base + "/sound/0/2"), r0 = await fetch(base + "/sound/0/0");
  pj = JSON.parse(text); find(pj.tracks[0].devices, "pad", 6).path = join(web, "../tests/lib/core/Drums/Snare/Snare Tight.aif");      // an AIFF is handed out too: a render and a zip of the project left it out (579)
  await C.open(new TextEncoder().encode(JSON.stringify(pj)));
  let aif = null; for (let i = 0; i < 40 && !aif; i++) { const r = await fetch(base + "/sound/0/6"); if (r.ok) aif = new Uint8Array(await r.arrayBuffer()); else await new Promise((q) => setTimeout(q, 50)); }
  ok("an AIFF the project points at is handed out as a WAV is", !!aif && new TextDecoder().decode(aif.subarray(0, 4)) === "FORM", aif ? aif.length + " bytes" : "not served");
  {   // an audio track's sound may be longer than a minute, as what is recorded onto a timeline is (593): a file of seventy seconds is read whole there, and laid as long as it is
    const long = join(EXT, "Long.wav"); writeFileSync(long, wavFloat(new Float32Array(44100 * 70).fill(0.1), 44100, 1));
    const T = 5; C.send("w_tracktype", T, 3); C.send("w_padfile", T, 0, long);
    const steps = () => { const it = (C.model && C.model.tracks[T].items) || []; let n = 0; for (let i = 0; i + 3 < it.length; i += 4) n += it[i + 1]; return n; };
    for (let i = 0; i < 40 && !steps(); i++) { C.send("w_audiolay", T, -1, 0, 0); await new Promise((r) => setTimeout(r, 150)); }
    ok("a file of seventy seconds on an audio track is read whole", Math.abs(steps() * 15 / 120 - 70) < 0.2 || Math.abs(steps() * 15 / (C.model.bpm || 120) - 70) < 0.3, steps() + " sixteenths at " + C.model.bpm + " beats a minute");
  }
  pj = JSON.parse(text); find(pj.tracks[0].devices, "pad", 3).path = "/etc/hosts"; find(pj.tracks[0].devices, "pad", 4).path = "proj:../../../etc/hosts"; find(pj.tracks[0].devices, "pad", 5).path = join(web, "index.html");
  find(pj.tracks[0].devices, "pad", 2).path = ext;
  await C.open(new TextEncoder().encode(JSON.stringify(pj)));
  await until(() => (C.miss(0) & (1 << 3 | 1 << 4 | 1 << 5)) === (1 << 3 | 1 << 4 | 1 << 5), 3000);      // (the report of what is missing follows the project: wait for it)
  const bad = [(await fetch(base + "/sound/0/3")).status, (await fetch(base + "/sound/0/4")).status, (await fetch(base + "/sound/0/5")).status, (await fetch(base + "/sound/9/0")).status];
  ok("the host hands out the file behind a sound the project names, and no other kind of file", r7.status === 200 && b7.length === 44 + 4 * TONE.length && r2.status === 200 && r0.status === 404 && bad.every((s) => s === 404),
    "a stored sound " + r7.status + ", a pointed-at one " + r2.status + ", a starter sound " + r0.status + "; /etc/hosts, a way out of the folder, a page file, no such track: " + bad.join(" "));
  ok("and a project that names a file which is not there, or not a sound, has it marked missing", (C.miss(0) & (1 << 3 | 1 << 4 | 1 << 5)) === (1 << 3 | 1 << 4 | 1 << 5) && (C.miss(0) & (1 << 2 | 1 << 7)) === 0, "missing bits " + C.miss(0).toString(2));
  // exported from the host with the page's own code
  text = utf8.decode(await C.save());
  const got = new Map();
  for (const r of refsOf(JSON.parse(text))) { const res = await fetch(base + "/sound/" + r.t + "/" + r.slot); if (res.ok) got.set(r.t + ":" + r.slot, { file: r.ref.startsWith("proj:") ? r.ref.slice(5) : r.ref.replace(/^.*[\/\\]/, ""), bytes: new Uint8Array(await res.arrayBuffer()) }); }
  const bz = bundle(text, got, "from-host"), un = await unbundle(bz.zip);
  ok("an export from the host bundles the stored sound and the one it only pointed at, and lists what it could not have", bz.kept === 3 && bz.lost.length === 3 && un.sounds.has(want) && un.sounds.has("Outside Kick.wav")
    && find(un.model.tracks[0].devices, "pad", 2).path === "proj:Outside Kick.wav" && wavRead(un.sounds.get("Outside Kick.wav")).data.length === LOW.length,
    bz.kept + " places point into the folder, " + bz.lost.length + " could not be had; sounds/ in the export: " + [...un.sounds.keys()].join(", "));
  // it is there after the host is started again
  pj = JSON.parse(text); for (const i of [3, 4, 5]) find(pj.tracks[0].devices, "pad", i).path = "builtin:" + i;
  const good = new TextEncoder().encode(JSON.stringify(pj));
  C.close(); await stop(); await start();
  C = client();
  await until(() => C.model && C.tele && C.cat);
  const reopened = await C.open(good);
  C.send("w_padsel", 0, 7); C.port.postMessage({ sel: { t: 0, c: 0 } });
  await until(() => C.model.tracks[0].pad === 7); await sleep(300);
  const wv = C.tele.wave, frames = wv[0] | wv[1] << 8 | wv[2] << 16 | wv[3] << 24;
  ok("after the host is started again the project's stored sound is read from its folder", reopened && C.miss(0) === 0 && frames === TONE.length && C.pad(0, 7) === "proj:" + want, "pad 8 holds " + frames + " frames of " + C.pad(0, 7) + "; missing bits " + C.miss(0));
  // its file taken away: missing, and found again by sending it
  unlinkSync(join(folder, "sounds", want));
  await C.open(good);
  await until(() => (C.miss(0) & (1 << 7 | 1 << 8)) === (1 << 7 | 1 << 8), 3000);      // (the host's report of what is missing follows the project's own: wait for it)
  const gone = C.miss(0);
  C.send("w_sample", 0, 7, TONE, "TONE");
  await until(() => (C.miss(0) & 1 << 7) === 0);
  ok("with its file gone the sound is missing; sent again it is stored again and found", (gone & (1 << 7 | 1 << 8)) === (1 << 7 | 1 << 8) && (C.miss(0) & 1 << 7) === 0 && stored().join(" ") === want, "missing bits " + gone.toString(2) + " then " + C.miss(0).toString(2));
  // cleaned: stored files nothing names go; a file only pointed at is never touched
  C.send("w_sample", 0, 9, LOW, "LOW");
  await until(() => C.pad(0, 9).startsWith("proj:LOW"));
  const two = stored().length;
  C.send("w_builtin", 0, 9, 9);                          // the pad holds a starter sound again: its stored file is nobody's
  await until(() => C.pad(0, 9).startsWith("builtin:"));
  const kept = stored().length;
  C.send("w_clean");
  const cleaned = await until(() => stored().length === 1, 4000);
  ok("a stored sound nothing names stays until the project is cleaned, then goes; one that is named stays; one only pointed at is never touched",
    two === 2 && kept === 2 && cleaned && stored()[0] === want && existsSync(ext) && C.refused.length === 0, "sounds/ held " + two + ", then " + kept + " with one unused, then " + stored().length + " after cleaning; the file elsewhere is " + (existsSync(ext) ? "still there" : "GONE"));
  // ---- the host's two sample libraries (docs/M0-AUDIT.md 58): listed, handed out to be heard, and loaded by path
  {
    const get = async (u) => { const r = await fetch(base + u); return { code: r.status, body: r.ok ? await r.arrayBuffer() : null }; }, json = (g) => JSON.parse(utf8.decode(g.body));
    const mine = json(await get("/lib/0")), kick = json(await get("/lib/1/Drums/Kick")), drums = json(await get("/lib/1/Drums")), sub = json(await get("/lib/0/My%20Kicks"));
    ok("a library's folder is listed: its folders and the sound files in it by name, nothing hidden and nothing that is not a sound",
      mine.dirs.join() === "My Kicks" && mine.files.join() === "Loose.wav" && sub.files.join() === "Kick (dry).wav" && drums.dirs.join() === "Kick" && drums.files.length === 0 && kick.files.join() === "Kick 808.aif,Wide 24.aif",
      "mine: " + JSON.stringify([mine.dirs, mine.files]) + "; the Move's Drums/Kick: " + kick.files.join(", "));
    const out = [];
    for (const u of ["/lib/3", "/lib/0/..", "/lib/0/%2e%2e", "/lib/0/..%2Fsecret.txt", "/lib/1/Drums/%2e%2e/%2e%2e", "/libfile/0/%2e%2e/secret.txt", "/libfile/1/Drums/notes.txt", "/libfile/0/.hidden.wav", "/lib/0/%00"]) out.push((await get(u)).code);
    ok("nothing outside a library, nothing hidden and nothing that is not a sound is listed or handed out", out.every((c) => c === 404 || c === 400), "answers: " + out.join(" "));
    // a page that this host did not serve may read a library only if it comes from the computer its browser is on (docs/M0-AUDIT.md 63)
    const acao = async (u, origin) => (await fetch(base + u, { headers: { Origin: origin } })).headers.get("access-control-allow-origin");
    const may = [await acao("/lib/1", "http://localhost:7730"), await acao("/libfile/1/Drums/Kick/Kick%20808.aif", "http://127.0.0.1:8080")];
    const mayNot = [await acao("/lib/1", "http://example.com"), await acao("/lib/1", "http://localhost.example.com"), await acao("/lib/1", "https://localhost:7730"), await acao("/engine", "http://localhost:7730")];
    ok("a library is readable by a page from the same computer served elsewhere, and by no other page; nothing else of the host is",
      may[0] === "http://localhost:7730" && may[1] === "http://127.0.0.1:8080" && mayNot.every((v) => v === null), "allowed: " + may.join(", ") + "; the rest: " + mayNot.join(", "));
    const file = await get("/libfile/1/Drums/Kick/Kick%20808.aif");
    ok("a sound file of a library is handed out whole, to be heard before it is loaded", file.code === 200 && file.body.byteLength === aiff(LOW).length, file.body ? file.body.byteLength + " bytes" : "none");
    // ---- your own samples written to (docs/M0-AUDIT.md 88): a folder made, a WAV file put in, a name changed; only there, and nothing written over
    {
      const post = async (u, body, origin) => { const r = await fetch(base + u, { method: "POST", body: new Blob([body || ""], { type: "text/plain" }), headers: origin ? { Origin: origin } : {} }); return r.status; };
      const wavBytes = wavFloat(new Float32Array(2000).map((_, i) => Math.sin(i * 0.1) * 0.5));
      const made = [await post("/libmk/0/Bakes"), await post("/libmk/0/Bakes"), await post("/libmk/0/Bakes/Deep%20One")];
      const put = [await post("/libput/0/Bakes/First.wav", wavBytes), await post("/libput/0/Bakes/First.wav", wavBytes), await post("/libput/0/Bakes/Not%20A%20Wav.wav", "hello there, this is no sound at all, only words of some length"), await post("/libput/0/Bakes/First.txt", wavBytes)];
      const back = await get("/libfile/0/Bakes/First.wav");
      const moved = [await post("/libmv/0/Bakes/First.wav", "Second"), await post("/libmv/0/Bakes/Deep%20One", "Deeper"), await post("/libmv/0/Bakes/Second.wav", "../../escaped"), await post("/libmv/0/Loose.wav", "Second"), await post("/libmv/0/Bakes/Second.wav", "Second.wav")];
      const after = json(await get("/lib/0/Bakes")), top = json(await get("/lib/0"));
      ok("in your own samples a folder is made, a WAV file is put, and each is renamed where it lies; a name taken is refused, and what is no WAV file is not put",
        made.join() === "200,409,200" && put.join() === "200,409,400,400" && back.code === 200 && back.body.byteLength === wavBytes.length && moved[0] === 200 && moved[1] === 200 && moved[2] === 400 && moved[3] === 200 && moved[4] === 409
        && after.dirs.join() === "Deeper" && after.files.join() === "Second.wav" && top.files.join() === "Second.wav" && top.dirs.join() === "Bakes,My Kicks",
        "made " + made.join(" ") + "; put " + put.join(" ") + "; renamed " + moved.join(" ") + "; Bakes holds " + JSON.stringify([after.dirs, after.files]) + "; the top " + JSON.stringify([top.dirs, top.files]));
      await post("/libmv/0/Second.wav", "Loose");        // (as it was, for what follows)
      const no = [await post("/libmk/1/Mine"), await post("/libput/1/Drums/X.wav", wavBytes), await post("/libmv/1/Drums", "Drams"), await post("/libmk/0/..%2FOut"), await post("/libmk/0/.hidden"), await post("/libput/0/%2e%2e/Out.wav", wavBytes), await post("/libmk/2/Kits"), await post("/sound/0/0", wavBytes)];
      const far = [await post("/libmk/0/From%20Elsewhere", "", "http://example.com"), await post("/libmk/0/From%20Here", "", "http://localhost:7730")];
      const top2 = json(await get("/lib/0"));
      ok("nothing is written outside your own samples, and nothing for a page from elsewhere", no.every((c) => c === 400 || c === 404) && far[0] === 403 && far[1] === 200 && top2.dirs.join() === "Bakes,From Here,My Kicks" && top2.files.join() === "Loose.wav" && !existsSync(join(LIBM, "..", "Out")) && !existsSync(join(LIBM, "..", "Out.wav")),
        "answers " + no.join(" ") + "; from elsewhere " + far.join(" ") + "; the top " + JSON.stringify([top2.dirs, top2.files]));
    }
    // loaded onto pads by their paths on the host: the project points at them, and the engine reads AIFF as it reads WAV
    const paths = [kick.dir + "/Kick 808.aif", kick.dir + "/Wide 24.aif", join(LIBC, "Loops", "Loop.aifc"), sub.dir + "/Kick (dry).wav", join(LIBC, "Loops", "Not A Sound.aif")];
    paths.forEach((p, i) => C.send("w_padfile", 0, 10 + i, p));
    const there = await until(() => paths.every((p, i) => C.pad(0, 10 + i).endsWith(p.slice(p.lastIndexOf("/")))), 6000);
    await sleep(600);
    const miss = C.miss(0) >> 10 & 31, frames = [];
    for (let i = 0; i < 5; i++) { const r = await fetch(base + "/sound/0/" + (10 + i)); frames.push(r.status); }
    ok("a library's sounds load onto pads by their paths: an AIFF, a 24-bit AIFF of two channels, an AIFF-C the other way round and a WAV; a file that only says it is one is named missing",
      there && miss === 16 && C.refused.length === 0, "the pads' paths set: " + there + "; missing among the five: bits " + miss.toString(2).padStart(5, "0") + " (the last is the one that is not a sound)");
  }
  // ---- the Move's own kits (docs/M0-AUDIT.md 64): listed, and one handed out as a kit of this engine's
  {
    const get = async (u) => { const r = await fetch(base + u); return { code: r.status, text: r.ok ? await r.text() : "" }; };
    const list = JSON.parse((await get("/lib/2/Desk")).text), got = await get("/lib/kit/2/Desk/Small%20Kit.json"), kit = got.code === 200 ? JSON.parse(got.text) : { devices: [] };
    const pads = kit.devices.filter((d) => d.role === "pad" && d.path), strip = kit.devices.find((d) => d.role === "strip" && d.at === 2);
    ok("the Move's kits are listed, and one is handed out as a kit of this engine's: its pads on the library's samples by their paths, quieter pads under the loudest, a tuning, a choke group",
      list.files.join() === "No Kit Here.json,Small Kit.json" && kit["feverdream-kit"] === 1 && kit.name === "SMALL" && pads.length === 2 && pads[0].at === 0 && pads[0].path === join(LIBC, "Drums", "Kick", "Kick 808.aif") && pads[1].at === 2
      && Math.abs(pads[1].p["7"] - 0.9) < 0.001 && Math.abs(pads[0].p["7"] - 0.9 * Math.pow(10, -12 / 40)) < 0.001 && Math.abs(pads[1].p["2"] - 0.75) < 0.001 && strip && strip.p["0"] === 2,
      "listed: " + list.files.join(", ") + "; " + kit.name + " has " + pads.length + " pads with a sound (a third names a sample that is not there); levels " + pads.map((d) => d.p["7"]).join(" and "));
    const no = [];
    for (const u of ["/lib/kit/2/Desk/No%20Kit%20Here.json", "/lib/kit/2/Desk/Nothing.json", "/lib/kit/2/..%2Fsecret.txt", "/lib/kit/2/%2e%2e/corelib/Drums/notes.txt", "/lib/kit/1/Drums/Kick/Kick%20808.aif", "/lib/kit/2/Desk", "/libfile/2/Desk/Small%20Kit.json"]) no.push((await get(u)).code);
    ok("a file that holds no drum rack is no kit, nothing outside the kits is read as one, and a kit's own file is never handed out as it is", no.every((c) => c === 404 || c === 400), "answers: " + no.join(" "));
    C.send("w_kitload", 0, got.text);
    const on = await until(() => C.pad(0, 0) === join(LIBC, "Drums", "Kick", "Kick 808.aif") && C.pad(0, 2) === join(LIBC, "Drums", "Kick", "Wide 24.aif") && C.model.tracks[0].dname === "SMALL", 6000);
    await sleep(600);
    ok("loaded as any kit is, its pads have their sounds and the rack is called what the kit is", on && (C.miss(0) & 5) === 0 && C.refused.length === 0, "pad 1 holds " + C.pad(0, 0) + "; the rack is called " + C.model.tracks[0].dname + "; missing bits " + C.miss(0).toString(2));
  }
  const about = await (await fetch(base + "/engine")).json();
  ok("no thread but the audio thread took the engine's lock through all of that", about.faults === 0, about.faults + " faults");
  C.close();
} catch (e) { ok("the checks ran to the end", false, String(e && e.stack || e)); }
if (host) host.kill("SIGTERM");
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
