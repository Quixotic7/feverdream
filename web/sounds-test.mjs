// SPDX-License-Identifier: MPL-2.0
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
import { bundle, fileFor, isZip, nameOf, refsOf, unbundle, unusedOf, unzip, wavFloat, wavRead, zipStore } from "./js/bundle.js";

const web = dirname(fileURLToPath(import.meta.url)), utf8 = new TextDecoder(), sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 6000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (f()) return true; await sleep(25); } return false; };
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
const tone = (n, hz) => { const a = new Float32Array(n); for (let i = 0; i < n; i++) a[i] = 0.25 * Math.sin(2 * Math.PI * hz * i / 44100); return a; };
const TONE = tone(30000, 440), LOW = tone(20000, 110);

// ---------------------------------------------------------------- the page's engine and the bundle code
const wasm = new WebAssembly.Module(readFileSync(join(web, "fd.wasm")));
function engine() {
  const x = { ...new WebAssembly.Instance(wasm, {}).exports };
  x._initialize(); x.w_init();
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
let host = null;
async function start() {
  host = spawn(join(web, "../build/tools/fd-host"), ["--port", String(PORT), "--www", web, "--seconds", "60", "--data", folder], { stdio: ["ignore", "pipe", "inherit"] });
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
    if (d.refused) c.refused.push(d.refused);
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
  pj = JSON.parse(text); find(pj.tracks[0].devices, "pad", 3).path = "/etc/hosts"; find(pj.tracks[0].devices, "pad", 4).path = "proj:../../../etc/hosts"; find(pj.tracks[0].devices, "pad", 5).path = join(web, "index.html");
  find(pj.tracks[0].devices, "pad", 2).path = ext;
  await C.open(new TextEncoder().encode(JSON.stringify(pj)));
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
  const about = await (await fetch(base + "/engine")).json();
  ok("no thread but the audio thread took the engine's lock through all of that", about.faults === 0, about.faults + " faults");
  C.close();
} catch (e) { ok("the checks ran to the end", false, String(e && e.stack || e)); }
if (host) host.kill("SIGTERM");
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
