// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Checks the engine running ON THE MOVE, over the network, with the page's own client code (web/js/remote.js).
// It is started silent by scripts/deploy.sh --test, so nothing here makes a sound.
//
//   scripts/deploy.sh --test 0        first: copies the build and starts it on the Move, silent. It refuses if another
//                                     standalone tool is running there
//   node web/move-check.mjs [SECONDS] then this; SECONDS is how long it watches for late transfers (default 60)
//   scripts/deploy.sh --leave         LAST: the hook cleared and Feverdream started plainly. A build left for the owner
//                                     is never left in test mode (`make move-check` says so loudly when it is)
//
// It changes the project on the Move (it loads the demo into it): keep a copy of /data/UserData/feverdream/project.json
// first if that project matters, and put it back after stopping Feverdream.
import { execFileSync } from "node:child_process";
import { command } from "./js/cmds.js";
import { applyDelta, canon, fromSnapshot } from "./js/model.js";
import { RemotePort } from "./js/remote.js";
import { catalogFrom, find } from "./js/devices.js";
import { bundle, fileFor, refsOf, unbundle, wavRead } from "./js/bundle.js";
import { kitOf, presetOf } from "./js/library.js";
const HOST = (process.env.MOVE_HOST || "move.local") + ":7730";
const utf8 = new TextDecoder(), sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 6000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (f()) return true; await sleep(30); } return false; };
const state = () => { const s = execFileSync("ssh", ["-o", "BatchMode=yes", "-o", "ConnectTimeout=8", "-o", "LogLevel=ERROR", "ableton@move.local", "cat /dev/shm/fd-state"]).toString(); return Object.fromEntries(s.trim().split(" ").map((p) => p.split("="))); };
const sh = (cmd) => execFileSync("ssh", ["-o", "BatchMode=yes", "-o", "ConnectTimeout=8", "-o", "LogLevel=ERROR", "ableton@move.local", cmd]).toString();
const FOLDER = "/data/UserData/feverdream/projects/default", stored = () => sh("ls " + FOLDER + "/sounds").trim().split(/\s+/).filter(Boolean);
const KEEP = new Float32Array(26000); for (let i = 0; i < KEEP.length; i++) KEEP[i] = 0.25 * Math.sin(2 * Math.PI * 330 * i / 44100);
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
function client() {
  const c = { port: new RemotePort("ws://" + HOST + "/ws"), model: null, tele: null, refused: [], n: 0 };
  c.port.onmessage = ({ data: d }) => {
    if (d.link) { c.link = d.link; c.host = d.host || c.host; }
    if (d.catalog) c.cat = catalogFrom(d.catalog);
    if (d.snapshot) { c.model = fromSnapshot(utf8.decode(d.snapshot)); c.snaps = (c.snaps || 0) + 1; }
    if (d.delta && c.model) { c.deltas = (c.deltas || 0) + 1; if (!applyDelta(c.model, JSON.parse(utf8.decode(d.delta)))) c.port.postMessage({ want: "snapshot" }); }
    if (d.state) { c.tele = d; c.n++; }
    if (d.answer && !d.answer.ok) c.refused.push(d.answer.words);      // (a refusal: its answer, js/remote.js)
  };
  // (flags 5: 1, and FD_CF_REPLACE: the demo or a new project in the open one's place, which is put back after: docs/M0-AUDIT.md 606)
  c.send = (f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 5 }); };
  c.close = () => { c.port.ws.onclose = null; c.port.ws.close(); };
  return c;
}
if (process.argv[2] === "again") {                      // after Feverdream was stopped and started again on the unit: is the stored sound still found?
  const R = client();
  await until(() => R.model && R.tele && R.cat);
  const pad = find(R.model.tracks[0].devices, "pad", 11), want = "proj:" + fileFor("KEEPME", KEEP);
  R.send("w_padsel", 0, 11); R.port.postMessage({ sel: { t: 0, c: 0 } });
  await until(() => R.model.tracks[0].pad === 11); await sleep(500);
  const wv = R.tele.wave, frames = wv[0] | wv[1] << 8 | wv[2] << 16 | wv[3] << 24, miss = R.tele.state[16 + 19];
  ok("started again, the Move reads the project from its folder and finds the sound stored in it", pad.path === want && frames === KEEP.length && (miss & 1 << 11) === 0 && stored().includes(want.slice(5)),
    "pad 12 holds " + pad.path + ", " + frames + " frames; missing bits on the kit " + miss.toString(2) + "; the project is " + sh("ls -l " + FOLDER + "/project.json").trim().split(/\s+/).slice(4, 5) + " bytes in its folder");
  const au = R.model.tracks[7];
  ok("and the audio track's sound, sent up before, is there too", au.type === 3 && (au.sounds[0] || "").startsWith("proj:TONE-") && (R.tele.state[16 + 7 * 20 + 19] & 1) === 0, "place 1 holds " + au.sounds[0]);
  R.close();
  console.log(failed ? failed + " FAILED" : "all passed");
  process.exit(failed ? 1 : 0);
}
const s0 = state();
{ // a run before this one may have left its test sounds in the project's folder: with them there, the check of cleaning fails for no fault of the engine's
  const left = stored();
  if (left.length && process.argv[2] !== "again") {
    console.log("STOPPED: the Move's project folder holds " + left.length + " sounds from an earlier run (" + left.join(", ") + "). Stop Feverdream there, take them out of " + FOLDER + "/sounds, start it again, and run this again.");
    process.exit(2);
  }
}
const A = client();
ok("the Move's engine says hello and sends its whole project and its catalog", await until(() => A.model && A.tele && A.cat) && A.host === "move" && A.model.feverdream === 4 && A.cat.types.length > 20,
  "host " + A.host + ", format " + (A.model && A.model.feverdream) + ", " + (A.cat ? A.cat.types.length : 0) + " kinds of device, " + (A.model ? A.model.tracks.length : 0) + " tracks");
const before = canon(A.model);
A.send("w_toggle", 3, 5, 9, 61);
ok("a change made from here reaches the Move and comes back as a delta", await until(() => ((A.model.tracks[3].clips.find((q) => q.i === 5) || {}).notes || []).some((n) => n[0] === 9 && n[2] === 61)) && A.snaps === 1, "deltas so far: " + A.deltas);
A.send("w_toggle", 0, 0, 9999, 60);
ok("a refusal comes back in words", await until(() => A.refused.length === 1) && /step/i.test(A.refused[0]), A.refused[0]);
A.send("w_demo");
await until(() => A.model.tracks[0].clips.length >= 3 && A.model.tracks[2].name === "KEYS");
A.send("w_scene", 1);
ok("it plays on the Move when a scene is launched from here", await until(() => A.tele.state[0] === 1 && A.tele.state[16 + 3] >= 0), "playing " + A.tele.state[0] + ", the kit's step " + A.tele.state[16 + 3]);
await sleep(4000);
const s1 = state();
ok("the Move makes the sound itself: its own output has level, and voices sound there", +s1.play === 1 && +s1.peak > 0 && +s1.voices > 0 && +s1.vol === 0, "the unit says play=" + s1.play + " peak=" + s1.peak + " voices=" + s1.voices + ", output at " + s1.vol + " percent");
const n0 = A.n, t0 = Date.now(); await sleep(3000);
ok("what moves arrives about thirty times a second", (A.n - n0) / ((Date.now() - t0) / 1000) > 20, ((A.n - n0) / ((Date.now() - t0) / 1000)).toFixed(1) + " a second, load " + (A.tele.cpu * 100).toFixed(0) + " percent of a block");
// a route, a pad's entry point, a lock on an effect, a sequencer swap: the newer commands, on the real unit
A.send("w_insadd", 1, -1, 3);
await until(() => find(A.model.tracks[1].devices, "ins", 0));
const filt = find(A.model.tracks[1].devices, "ins", 0), strip = find(A.model.tracks[0].devices, "strip", 2);
A.port.postMessage({ name: "PARAM_SET", k: { t: 1, c: 1, dv: -1, pad: -1, a: 0, b: 4, d: filt.id, v: 0.2 }, flags: 0 });
A.port.postMessage({ name: "PARAM_SET", k: { t: 0, c: -1, dv: -1, pad: -1, a: 1, b: -1, d: strip.id, v: 4 }, flags: 1 });
A.send("w_route", 1 * 4 + 3, 2 * 4 + 2, 1); A.send("w_seqtype", 5, 2); A.send("w_tumble", 5, 1, 0, 60, 0); A.send("w_tool", 0, 1, 1, 36, 1);
const got = await until(() => A.model.tracks[1].out === 3 && find(A.model.tracks[0].devices, "strip", 2).p[1] === 4 && ((A.model.tracks[1].clips.find((q) => q.i === 1) || {}).locks || []).some((l) => l[1] === filt.id)
  && A.cat.byType.get(find(A.model.tracks[5].devices, "seq").type).name === "TUMBLE" && JSON.stringify((A.model.tracks[5].clips.find((q) => q.i === 1) || {}).tum) === "[0,60]");
ok("a lock on an effect, a pad's routing, a route, TUMBLE and a step tool all take on the unit", got && A.refused.length === 1, "refusals: " + A.refused.slice(1).join(" / "));
// closing the page changes nothing; reopening shows the true state
await sleep(1500);                                     // the last command's delta (the step tool's) has come back before this page shuts
const bar = A.tele.state[2];
A.close(); await sleep(5000);
const s2 = state();
const B = client();
ok("with the page closed the Move plays on, and a new page is shown where it has got to", +s2.play === 1 && await until(() => B.model && B.tele) && B.tele.state[0] === 1 && B.tele.state[2] >= bar + 1 && canon(B.model) === canon(A.model) && before !== canon(B.model),
  "the unit said play=" + s2.play + " while no page was open; bar " + (bar + 1) + " then, bar " + (B.tele ? B.tele.state[2] + 1 : "?") + " now");
// late transfers with a client connected, and during a big upload
const lateBefore = +state().late, tl0 = Date.now();
const pcm = new Float32Array(60000); for (let i = 0; i < pcm.length; i++) pcm[i] = Math.sin(i * 0.05) * 0.5;
B.send("w_sample", 0, 7, pcm, "LONG TONE");
const up = await until(() => find(B.model.tracks[0].devices, "pad", 7).path.startsWith("proj:LONG_TONE-"), 15000);      // stored in the project's folder: it has no source on the unit
const secs = +(process.argv[2] || 60);
await sleep(secs * 1000);
const sl = state(), took = (Date.now() - tl0) / 1000;
ok("a 240 KB sound goes up to the Move as one command", up);
ok("late transfers with a page connected, playing, through that upload", +sl.late - lateBefore <= 2, (+sl.late - lateBefore) + " late in " + took.toFixed(0) + " s (" + sl.late + " since it started, " + s0.late + " of them before this check began); load now " + (B.tele.cpu * 100).toFixed(0) + " percent");
// everything at once, while it plays: six hundred changes, then the whole project saved from the unit and opened on it again
const got2 = []; const keep = B.port.onmessage;
B.port.onmessage = (e) => { if (e.data.project || e.data.loaded !== undefined) got2.push(e.data); keep(e); };
for (let i = 0; i < 600; i++) B.send("w_set", 1, 3, 1, (i % 100) / 100);
const flood = await until(() => Math.abs(find(B.model.tracks[1].devices, "mix").p[1] - 0.99) < 1e-3, 10000);
B.port.postMessage({ save: "file" });
await until(() => got2.length === 1, 8000);
const file = got2[0] && got2[0].project;
if (file) B.port.postMessage({ load: file.slice(), name: "again", why: "open" });
const opened = await until(() => got2.length === 2 && got2[1].loaded, 10000);
await sleep(3000);
const sx = state();
ok("six hundred changes at once, then the project saved from the unit and opened on it again", flood && !!file && opened, "the file was " + (file ? file.length : 0) + " bytes");
ok("the audio thread's time on the server's jobs stays far inside a block, and no transfer is late", +sx.cross < 1500 && +sx.late - lateBefore <= 2,
  "the longest before any one block since it started: " + sx.cross + " microseconds of 2902; late transfers: " + (+sx.late - lateBefore));
// an audio track on the unit: a track made one, a two-second sound sent up, cut into slices, through a pulse gate
{
  const late0 = +state().late, name = (d) => B.cat.byType.get(d.type).name;
  B.send("w_tracktype", 7, 3);
  const kind = await until(() => B.model.tracks[7].type === 3 && !!find(B.model.tracks[7].devices, "src") && name(find(B.model.tracks[7].devices, "src")) === "LOOP" && !find(B.model.tracks[7].devices, "seq"));
  const tone = new Float32Array(88200); for (let i = 0; i < tone.length; i++) tone[i] = 0.25 * Math.sin(2 * Math.PI * 441 * i / 44100);
  B.send("w_sample", 7, 0, tone, "TONE");
  const up2 = await until(() => ((B.model.tracks[7].sounds || [])[0] || "").startsWith("proj:TONE-"), 15000);
  const loop = find(B.model.tracks[7].devices, "src"), gate = B.cat.effects.find((e) => e.name === "GATE");
  B.send("w_audioclip", 7, 0, 0, 0, 0); B.send("w_cliplen", 7, 0, 16);
  B.port.postMessage({ name: "PARAM_SET", k: { t: 7, c: -1, dv: -1, pad: -1, a: 0, b: -1, d: loop.id, v: 1 }, flags: 1 });      // SLICE
  B.send("w_insadd", 7, -1, gate.kind);
  const made = await until(() => { const q = B.model.tracks[7].clips.find((x) => x.i === 0); return q && q.au && q.au[0] === 1 && q.len === 16 && B.model.tracks[7].devices.some((d) => d.role === "ins" && name(d) === "GATE") && find(B.model.tracks[7].devices, "src").p[0] === 1; });
  ok("a track is made an audio track on the unit, a 350 KB sound goes up into it, and a clip plays it in slices through a gate", kind && up2 && made, "its devices: " + B.model.tracks[7].devices.map(name).join(" "));
  const slot = (B.model.tracks[7].devices.find((d) => d.role === "ins" && name(d) === "GATE") || { at: 0 }).at;
  B.port.postMessage({ sel: { t: 7, c: 0 } });
  B.send("w_launch", 7, 0); B.send("w_play", 1);
  await until(() => B.tele.state[0] === 1 && B.tele.live[0] >= 0, 8000);
  const pos = [], open = []; let meter = 0, secs = 0;
  for (let i = 0; i < 60; i++) { pos.push(B.tele.live[0]); open.push(B.tele.insgr[slot]); meter = Math.max(meter, B.tele.state[16 + 7 * 20 + 4]); secs = B.tele.live[1]; await sleep(50); }
  const heard = pos.filter((v) => v >= 0), sa = state();
  ok("LOOP plays on the Move: it reads through the sound, the gate opens and shuts, the track has level", heard.length > 40 && Math.max(...heard) - Math.min(...heard) > 0.3 && Math.max(...heard) <= 1 && Math.abs(secs - 2) < 0.01
    && Math.min(...open) < 0.3 && Math.max(...open) > 0.7 && meter > 0.001 && +sa.voices > 0,
    "read from " + Math.min(...heard).toFixed(2) + " to " + Math.max(...heard).toFixed(2) + " of a " + secs.toFixed(2) + " s sound; the gate from " + Math.min(...open).toFixed(2) + " to " + Math.max(...open).toFixed(2) + "; level " + meter.toFixed(3) + "; the unit says voices=" + sa.voices);
  await sleep(8000);
  const sb = state();
  ok("no transfer is late while the audio track plays, and the server's jobs stay inside a block", +sb.late - late0 <= 1 && +sb.cross < 1500, (+sb.late - late0) + " late; the longest before any one block since it started: " + sb.cross + " microseconds");
}
// Effects as devices, on the unit (docs/M0-AUDIT.md 22): twelve large effects made at once while it plays. The audio
// thread takes no memory: the Move's other threads take it and hand it over.
{
  const delay = B.cat.effects.find((e) => e.name === "DELAY"), reverb = B.cat.effects.find((e) => e.name === "REVERB"), name = (d) => B.cat.byType.get(d.type).name;
  const about = async () => (await fetch("http://" + HOST + "/engine")).json(), a0 = await about(), late0 = +state().late;
  B.send("w_scene", 1);
  await until(() => B.tele.state[0] === 1);
  const t0 = Date.now();
  for (let t = 1; t < 7; t++) { B.send("w_insert", t, 0, delay.kind); B.send("w_insert", t, 1, reverb.kind); }
  const inModel = await until(() => [1, 2, 3, 4, 5, 6].every((t) => { const L = B.model.tracks[t].devices.filter((d) => d.role === "ins"); return L.length >= 2 && name(L[0]) === "DELAY" && name(L[1]) === "REVERB"; }), 8000);
  const want = B.model.tracks.reduce((n, T) => n + T.devices.filter((d) => d.role === "ins").length, 0) + 2 + B.model.tracks.filter((T) => T.type === 0).length;      // every effect, the two returns, and each synth
  let a = null;
  for (let i = 0; i < 100; i++) { a = await about(); if (a.waiting === 0 && a.states === want) break; await sleep(30); }
  const took = Date.now() - t0;
  ok("twelve large effects made at once on the Move, while it plays, all get their memory from another thread", inModel && a.waiting === 0 && a.states === want && took < 4000,
    a.states + " devices hold state (" + a0.states + " before); " + took + " ms from the first command to the last one having its memory");
  await sleep(10000);
  const s1 = state(), load = B.tele.cpu;
  ok("with six delays and six reverbs in the tracks' chains and a scene playing, no transfer is late", +s1.late - late0 <= 1 && +s1.cross < 1500 && +s1.voices > 0,
    (+s1.late - late0) + " late in ten seconds; load " + (load * 100).toFixed(0) + " percent of a block; voices " + s1.voices + "; the audio thread's longest turn on the server's jobs since it started: " + s1.cross + " microseconds");
  for (let t = 1; t < 7; t++) { B.send("w_insert", t, 1, 0); B.send("w_insert", t, 0, 0); }
  let b = null;
  for (let i = 0; i < 100; i++) { b = await about(); if (b.states <= a.states - 12) break; await sleep(30); }
  ok("taken out again, their memory is given back", b.states === a.states - 12 && b.waiting === 0, b.states + " devices hold state");
}
// Instruments as devices, on the unit (docs/M0-AUDIT.md 23): every synth swapped for another at once while it plays
{
  const about = async () => (await fetch("http://" + HOST + "/engine")).json(), name = (d) => B.cat.byType.get(d.type).name, late0 = +state().late;
  const synths = B.model.tracks.map((T, t) => T.type === 0 ? t : -1).filter((t) => t >= 0), ids = () => synths.map((t) => find(B.model.tracks[t].devices, "src").id).join(",");
  B.send("w_scene", 1);
  await until(() => B.tele.state[0] === 1);
  const a0 = await about(), was = ids(), t0 = Date.now();
  for (const t of synths) B.send("w_engine", t, 2, 0);
  const swapped = await until(() => synths.every((t) => name(find(B.model.tracks[t].devices, "src")) === "PLUCK"), 8000);
  let a = null;
  for (let i = 0; i < 100; i++) { a = await about(); if (a.waiting === 0 && a.states === a0.states) break; await sleep(30); }
  const took = Date.now() - t0;
  await sleep(8000);
  const s1 = state();
  ok("every synth on the Move swapped for a string at once while it plays: each gets its memory from another thread, and it plays on", swapped && ids() !== was && a.waiting === 0 && a.states === a0.states && took < 4000
    && +s1.voices > 0 && +s1.late - late0 <= 1, synths.length + " instruments, " + took + " ms; " + a.states + " devices hold state, as before; voices " + s1.voices + "; " + (+s1.late - late0) + " late in eight seconds");
  for (const t of synths) B.send("w_engine", t, t % 2, 0);
  await until(() => synths.every((t) => name(find(B.model.tracks[t].devices, "src")) !== "PLUCK"), 8000);
  for (let i = 0; i < 100; i++) { a = await about(); if (a.waiting === 0 && a.states === a0.states) break; await sleep(30); }
  ok("swapped back to SUB and FM, nothing waits and nothing is left over", a.waiting === 0 && a.states === a0.states, a.states + " devices hold state");
}
// A device from outside the engine, loaded on the unit as a library when Feverdream started (docs/M0-AUDIT.md 25).
// It must have been copied there first: build/devices/move/wobble.so into /data/UserData/feverdream/devices/
{
  const y = B.cat.effects.find((e) => e.name === "WOBBLE"), row = y && B.cat.byType.get(y.type), late0 = +state().late;
  const said = sh("grep devices: /data/UserData/schwung/feverdream-host.log || true").trim();
  ok("the Move loaded the example device from its library when it started", !!y && row.uid === "feverdream.wobble" && /WOBBLE \(feverdream\.wobble\) is loaded/.test(said), said || "its log says nothing of devices");
  if (y) {
    B.send("w_scene", 1);
    await until(() => B.tele.state[0] === 1);
    B.send("w_insert", 1, 0, y.kind);
    const there = await until(() => { const d = find(B.model.tracks[1].devices, "ins", 0); return !!d && d.uid === "feverdream.wobble"; });
    B.port.postMessage({ sel: { t: 1, c: 1 } });
    const open = [];
    for (let i = 0; i < 60; i++) { open.push(B.tele.insgr[0]); await sleep(50); }
    await sleep(5000);
    const s1 = state();
    ok("it runs in a track's chain on the Move, in time with the clock, and nothing is late", there && Math.min(...open) < 0.45 && Math.max(...open) > 0.7 && +s1.late - late0 <= 1 && +s1.voices > 0,
      "it showed itself open from " + Math.min(...open).toFixed(2) + " to " + Math.max(...open).toFixed(2) + " over three seconds; " + (+s1.late - late0) + " late in eight; the engine's longest block since it started: " + s1.blk + " microseconds");
    const n0 = got2.length; B.port.postMessage({ save: "file" });
    await until(() => got2.length > n0, 8000);
    const file = got2[got2.length - 1].project, text = utf8.decode(file);
    B.port.postMessage({ load: file.slice(), name: "again", why: "open" });
    const n1 = got2.length;
    await until(() => got2.length > n1 && got2[got2.length - 1].loaded, 10000); await sleep(800);
    const d2 = find(B.model.tracks[1].devices, "ins", 0);
    ok("the project saved from the Move calls it by its uid, and opened again it is still in the chain", text.includes('"uid":"feverdream.wobble"') && !!d2 && d2.uid === "feverdream.wobble", "after opening, the bass's first effect is " + (d2 ? B.cat.byType.get(d2.type).name : "nothing"));
    B.send("w_insert", 1, 0, 0);
    await until(() => !B.model.tracks[1].devices.some((d) => d.uid === "feverdream.wobble"));
  }
}
// An instrument from outside the engine, loaded on the unit as a library (docs/M0-AUDIT.md 27).
// It must have been copied there first: build/devices/move/ping.so into /data/UserData/feverdream/devices/
{
  const y = B.cat.engines.find((e) => e.name === "PING"), late0 = +state().late, name = (d) => B.cat.byType.get(d.type).name;
  const said = sh("grep devices: /data/UserData/schwung/feverdream-host.log || true").trim();
  ok("the Move loaded the example instrument from its library when it started", !!y && B.cat.byType.get(y.type).uid === "feverdream.ping" && /PING \(feverdream\.ping\) is loaded/.test(said), said.split("\n").join(" / ") || "its log says nothing of devices");
  if (y) {
    B.send("w_scene", 1);
    await until(() => B.tele.state[0] === 1);
    const was = find(B.model.tracks[1].devices, "src").id;
    B.send("w_engine", 1, y.kind, 0);
    const there = await until(() => find(B.model.tracks[1].devices, "src").uid === "feverdream.ping");
    B.port.postMessage({ sel: { t: 1, c: 1 } });
    let meter = 0;
    for (let i = 0; i < 80; i++) { meter = Math.max(meter, B.tele.state[16 + 1 * 20 + 4]); await sleep(50); }
    await sleep(4000);
    const s1 = state();
    ok("the bass plays it on the Move while the scene runs, and nothing is late", there && find(B.model.tracks[1].devices, "src").id !== was && meter > 0.001 && +s1.voices > 0 && +s1.late - late0 <= 1,
      "the bass's level through it reached " + meter.toFixed(3) + "; voices " + s1.voices + "; " + (+s1.late - late0) + " late in eight seconds; the engine's longest block since it started: " + s1.blk + " microseconds");
    const n0 = got2.length; B.port.postMessage({ save: "file" });
    await until(() => got2.length > n0, 8000);
    const file = got2[got2.length - 1].project, text = utf8.decode(file);
    B.port.postMessage({ load: file.slice(), name: "again", why: "open" });
    const n1 = got2.length;
    await until(() => got2.length > n1 && got2[got2.length - 1].loaded, 10000); await sleep(800);
    const d2 = find(B.model.tracks[1].devices, "src");
    ok("the project saved from the Move calls it by its uid, and opened again the bass still holds it", text.includes('"uid":"feverdream.ping"') && d2.uid === "feverdream.ping", "after opening, the bass's instrument is " + name(d2));
    B.send("w_engine", 1, 0, 0);
    await until(() => !find(B.model.tracks[1].devices, "src").uid);
  }
}
// a project's sounds on the unit: stored in the project's folder, handed out for an export, cleaned
{
  const want = fileFor("KEEPME", KEEP), pad = (i) => find(B.model.tracks[0].devices, "pad", i).path, late0 = +state().late;
  B.send("w_sample", 0, 11, KEEP, "KEEPME");
  const up3 = await until(() => pad(11) === "proj:" + want, 15000), size = up3 ? +sh("ls -l " + FOLDER + "/sounds/" + want).trim().split(/\s+/)[4] : 0;
  ok("a sound sent up is stored in the project's folder on the Move, under the name the page's own code gives it", up3 && size === 44 + 4 * KEEP.length && pad(7).startsWith("proj:LONG_TONE-") && (B.model.tracks[7].sounds[0] || "").startsWith("proj:TONE-"),
    "pad 12 holds " + pad(11) + ", " + size + " bytes on the unit; sounds/ holds " + stored().join(", "));
  const r = await fetch("http://" + HOST + "/sound/0/11"), body = new Uint8Array(await r.arrayBuffer()), w = r.ok ? wavRead(body) : null, no = (await fetch("http://" + HOST + "/sound/0/0")).status;
  ok("the Move hands the stored sound back, sample for sample, and refuses a starter sound", r.status === 200 && !!w && w.data.length === KEEP.length && w.data.every((v, i) => v === KEEP[i]) && no === 404, "a stored sound " + r.status + ", a starter sound " + no);
  const n0 = got2.length; B.port.postMessage({ save: "file" });
  await until(() => got2.length > n0, 8000);
  const text = utf8.decode(got2[got2.length - 1].project), have = new Map();
  for (const q of refsOf(JSON.parse(text))) { const res = await fetch("http://" + HOST + "/sound/" + q.t + "/" + q.slot); if (res.ok) have.set(q.t + ":" + q.slot, { file: q.ref.slice(5), bytes: new Uint8Array(await res.arrayBuffer()) }); }
  const bz = bundle(text, have, "from-the-move"), un = await unbundle(bz.zip);
  ok("the project is exported from the Move as one folder with every sound it plays inside", bz.kept >= 3 && bz.lost.length === 0 && un.sounds.has(want) && un.sounds.size >= 3, bz.kept + " sounds, none left out; the zip is " + Math.round(bz.zip.length / 1024) + " KB: " + [...un.sounds.keys()].join(", "));
  const DROP = KEEP.map((v) => -v), dropFile = fileFor("DROPME", DROP);
  B.send("w_sample", 0, 12, DROP, "DROPME");
  await until(() => pad(12) === "proj:" + dropFile, 15000);
  B.send("w_builtin", 0, 12, 12);
  await until(() => pad(12).startsWith("builtin:"));
  const before = stored();
  B.send("w_clean");
  await sleep(1500);
  const after = stored();
  ok("cleaning on the Move deletes the stored sound nothing names, and keeps the ones that are named", before.includes(dropFile) && !after.includes(dropFile) && after.includes(want) && after.length === before.length - 1,
    "sounds/ held " + before.length + " files, then " + after.length);
  await sleep(4000);
  const sc = state();
  ok("none of that made a transfer late", +sc.late - late0 <= 1 && +sc.cross < 1500, (+sc.late - late0) + " late; the longest before any one block since it started: " + sc.cross + " microseconds");
}
// presets and kits on the unit (docs/M0-AUDIT.md 28): their text made here by the page's own code (web/js/library.js),
// put into the Move's project by a command. It comes after the sounds: the kit's pad 12 plays the sound stored above.
{
  const src = (t) => find(B.model.tracks[t].devices, "src"), rack = (t) => B.model.tracks[t].devices.filter((d) => d.role === "pad" || d.role === "strip" || d.role === "ins").map(({ id, ...d }) => d);
  B.send("w_scene", 1);
  await until(() => B.tele.state[0] === 1);
  await sleep(1500);
  const pluck = B.cat.engines.find((e) => e.name === "PLUCK");
  B.send("w_engine", 1, pluck.kind, 3);                 // the bass a PLUCK, so the preset is of another synth than track 3 holds (the checks above left both on SUB)
  await until(() => src(1).type === pluck.type);
  const late0 = +state().late, p = presetOf(B.model, 1, -1, B.cat, "move bass"), was = src(2);
  B.send("w_presetload", 2, -1, p.text);
  const took = await until(() => src(2).type === src(1).type && canon(src(2).p) === canon(src(1).p));
  ok("a synth's preset, sent from here, makes another track on the Move that synth with those values", took && src(2).type !== was.type && src(2).id !== was.id,
    p.name + ", for " + p.device + ": track 3 held " + B.cat.byType.get(was.type).name + " and holds " + B.cat.byType.get(src(2).type).name + " with the bass's " + Object.keys(src(2).p).length + " values");
  B.send("w_undo", 0);
  ok("and one undo on the Move puts back the synth it had, the same device", await until(() => src(2).type === was.type && src(2).id === was.id && canon(src(2).p) === canon(was.p)), "track 3 holds " + B.cat.byType.get(src(2).type).name + " again");
  const nr = B.refused.length;
  B.send("w_presetload", 2, -1, JSON.stringify({ "feverdream-preset": 1, name: "X", device: { type: 1000, uid: "nobody.elsewhere", p: {} } }));
  ok("a preset for a device the Move does not have is refused by its name", await until(() => B.refused.length > nr) && /nobody\.elsewhere/.test(B.refused[B.refused.length - 1]), B.refused[B.refused.length - 1]);
  // a kit: the first track's rack, with one pad pointed at a file that is not there
  const k = kitOf(B.model, 0, "move kit"), kit = JSON.parse(k.text), gone = "/data/UserData/feverdream/nowhere/gone.wav";
  kit.devices.find((d) => d.role === "pad" && d.at === 3).path = gone;
  B.send("w_tracktype", 6, 2);
  await until(() => B.model.tracks[6].type === 2);
  B.send("w_kitload", 6, JSON.stringify(kit));
  const want = canon(rack(0).map((d) => d.role === "pad" && d.at === 3 ? { ...d, path: gone } : d)), same = await until(() => canon(rack(6)) === want, 10000);
  await until(() => (B.tele.state[16 + 6 * 20 + 19] | 0) === 1 << 3, 6000);
  const miss = B.tele.state[16 + 6 * 20 + 19] | 0, r = await fetch("http://" + HOST + "/sound/6/11"), w = r.ok ? wavRead(new Uint8Array(await r.arrayBuffer())) : null;
  ok("a kit, sent from here, makes another kit track on the Move that rack", same && k.refs.some((q) => q.slot === 11 && q.ref.startsWith("proj:KEEPME-")), rack(6).length + " devices as the first track's; the kit names " + k.refs.map((q) => q.ref).join(", "));
  ok("the Move finds the kit's stored sound by itself, sample for sample, and marks the pad whose file is not there", miss === 1 << 3 && !!w && w.data.length === KEEP.length && w.data.every((v, i) => v === KEEP[i]),
    "missing bits on the new kit " + miss.toString(2) + "; pad 12 hands back " + (w ? w.data.length : 0) + " frames");
  await sleep(4000);
  const s1 = state();
  ok("none of that made a transfer late while the scene played", +s1.late - late0 <= 1 && +s1.voices > 0, (+s1.late - late0) + " late; voices " + s1.voices + "; the engine's longest block since it started: " + s1.blk + " microseconds");
}
// recording on the unit (docs/M0-AUDIT.md 29): the Move's own mix, from one bar to the next, into a clip of the audio
// track; stored in the project's folder by the Move itself. The input is only looked at: nothing of the room is recorded.
{
  const clip = () => B.model.tracks[7].clips.find((q) => q.i === 5), before = stored();
  B.send("w_scene", 1);
  await until(() => B.tele.state[0] === 1);
  await sleep(1500);
  const late0 = +state().late, level = B.tele.live[10];
  B.send("w_audiorec", 7, 5, 1, 3, 0);
  const began = await until(() => B.tele.live[6] === 2, 5000);
  await sleep(700);
  const secs = B.tele.live[9];
  B.send("w_audiorec", 7, 5, 0);
  const ended = await until(() => B.tele.live[6] === 0 && clip() && clip().au, 8000);
  await sleep(1200);
  const q = clip(), slot = q && q.au ? q.au[0] - 1 : -1, ref = slot >= 0 ? B.model.tracks[7].sounds[slot] || "" : "", made = stored().filter((f) => !before.includes(f));
  const r = slot >= 0 ? await fetch("http://" + HOST + "/sound/7/" + slot) : null, w = r && r.ok ? wavRead(new Uint8Array(await r.arrayBuffer())) : null, pk = w ? w.data.reduce((m, v) => Math.max(m, Math.abs(v)), 0) : 0;
  ok("the Move records its own mix from a bar to a bar into a clip, which plays on", began && ended && q.len === 16 && B.tele.state[16 + 7 * 20 + 1] === 5 && !!w && Math.abs(w.data.length - 88200) < 33 && pk > 0.01,
    "recording for " + secs.toFixed(2) + " s when asked to end; " + (w ? w.data.length : 0) + " frames (a bar is 88200), loudest " + pk.toFixed(3) + "; the clip is " + (q ? q.len : 0) + " steps and the track plays clip " + (B.tele.state[16 + 7 * 20 + 1] + 1));
  ok("and stores it in the project's folder by itself", ref.startsWith("proj:REC_") && made.length === 1 && made[0] === ref.slice(5), "the project calls it " + ref + "; new in sounds/: " + made.join(", "));
  await sleep(4000);
  const s1 = state();
  ok("nothing was late while it recorded, landed and was put away", +s1.late - late0 <= 1, (+s1.late - late0) + " late; the engine's longest block since it started: " + s1.blk + " microseconds; the unit's input read level " + level.toFixed(4) + " (looked at, not recorded)");
}
// a pad's preset and the pads' strike counts on the unit (docs/M0-AUDIT.md 30)
{
  const pad = (t, i) => find(B.model.tracks[t].devices, "pad", i), bare = ({ id, role, at, ...d }) => d;
  B.send("w_padsrc", 0, 3, 1, 2);                       // the first kit's pad 4 a drum synth
  await until(() => pad(0, 3).type === 22);
  const p = presetOf(B.model, 0, -1, B.cat, "move tom", 3);
  B.send("w_presetload", 6, 9, p.text);                 // onto pad 10 of the kit the checks above made of track 7
  const took = await until(() => pad(6, 9).type === 22 && canon(bare(pad(6, 9))) === canon(bare(pad(0, 3))));
  ok("a pad's preset, sent from here, goes onto a pad of another kit on the Move", took && p.kind === "pad", p.name + " for " + p.device + ": pad 10 of track 7 holds " + B.cat.byType.get(pad(6, 9).type).name + " with the same values");
  B.send("w_scene", 1);
  await until(() => B.tele.state[0] === 1);
  B.port.postMessage({ sel: { t: 0, c: 1 } });
  await sleep(600);
  const h0 = Array.from({ length: 16 }, (_, l) => B.tele.lanes[l * 8 + 7]);
  await sleep(4200);
  const h1 = Array.from({ length: 16 }, (_, l) => B.tele.lanes[l * 8 + 7]), moved = h1.map((n, l) => n !== h0[l] ? l + 1 : 0).filter(Boolean);
  ok("the Move counts each pad's strikes as its kit plays", moved.length >= 2 && moved.length < 16, "in four seconds of the scene the counts of pads " + moved.join(", ") + " moved, and no others");
}
// routes to and from outside on the unit (docs/M0-AUDIT.md 31). Nothing is plugged into the Move's USB port: what can
// be seen from here is that the routes are taken, that notes sent out make nothing late, that a note sent in plays,
// and that the input let into a track shows on that track's meter. The output is at nothing, so nothing is heard.
{
  const late0 = +state().late, meter = (t) => B.tele.state[16 + t * 20 + 4];
  B.send("w_route", 1 * 4 + 1, 35, 1, 3);               // the bass's notes out as MIDI on channel 3, while it plays
  const outOn = await until(() => B.model.tracks[1].mo === 3);
  await sleep(4000);
  B.send("w_route", 1 * 4 + 1, 35, 0);
  await until(() => !B.model.tracks[1].mo);
  B.send("w_stopall"); B.send("w_play", 0);
  await until(() => B.tele.state[0] === 0);
  await sleep(2500);
  const quiet = meter(2);
  B.send("w_midiin", 2, 0x90, 60, 100);                 // a note from outside for the chosen track: the keys
  let up = 0;
  for (let i = 0; i < 20; i++) { up = Math.max(up, meter(2)); await sleep(40); }
  B.send("w_midiin", 2, 0x80, 60, 0);
  ok("a note sent in as from outside plays the chosen track on the Move", up > quiet + 0.005, "the keys' level went from " + quiet.toFixed(4) + " to " + up.toFixed(4));
  await sleep(2500);
  const before = meter(5);
  B.send("w_route", 37, 5 * 4 + 2, 1, 0);               // track 6 hears the input
  const hears = await until(() => B.model.tracks[5].ain === 1);
  let lv = 0;
  for (let i = 0; i < 40; i++) { lv = Math.max(lv, meter(5)); await sleep(50); }
  const inLevel = B.tele.live[10];
  B.send("w_route", 37, 5 * 4 + 2, 0);
  await until(() => !B.model.tracks[5].ain);
  await sleep(2500);
  const after = meter(5);
  ok("the Move lets its input into a track: the track's meter shows it, and stops when the route is taken away", hears && lv > before && lv > 0.0005 && after < lv * 0.2,
    "track 6's level " + before.toFixed(5) + " before, up to " + lv.toFixed(5) + " while it heard the input (which read " + inLevel.toFixed(5) + "), " + after.toFixed(5) + " after; nothing was recorded and the output is at nothing");
  const s1 = state();
  ok("notes sent out of the USB port, and the input let in, made nothing late", outOn && +s1.late - late0 <= 1, (+s1.late - late0) + " late; the engine's longest block since it started: " + s1.blk + " microseconds");
}
// what the engine costs, and saving, on the unit (docs/M0-AUDIT.md 32)
{
  B.send("w_scene", 1);
  await until(() => B.tele.state[0] === 1);
  await sleep(11000);                                   // a whole window of the meter
  const r = B.tele.res, st0 = state();
  ok("the Move times its own blocks and says what the project is reckoned at", r[2] > 0 && r[2] < 0.7 && r[1] > 0 && r[1] <= r[2] && r[3] >= r[2] - 0.02 && r[10] > 30 && r[11] === 700,
    "a scene playing: the middle block " + (r[1] * 100).toFixed(1) + "% of its time, the 99th of a hundred " + (r[2] * 100).toFixed(1) + "%, the longest of ten seconds " + (r[3] * 100).toFixed(1) + "%; the project reckoned at " + (r[10] / 10).toFixed(1) + "% of a budget of " + (r[11] / 10).toFixed(0));
  const stamp = () => sh("stat -c %Y " + FOLDER + "/project.json 2>/dev/null || echo 0").trim();
  const t0 = stamp(), bpm0 = B.model.bpm;
  B.send("w_bpm", bpm0 + 1);
  await until(() => B.model.bpm === bpm0 + 1);
  const saved = await until(() => stamp() !== t0, 9000);     // three seconds after the change, by the server's thread
  await sleep(600);
  const onDisk = JSON.parse(sh("cat " + FOLDER + "/project.json")), files = sh("ls " + FOLDER).trim().split(/\s+/), st1 = state();
  B.send("w_bpm", bpm0);
  await until(() => B.model.bpm === bpm0);
  ok("the Move saves a change by itself, keeps the file before it, and nothing is late for it", saved && onDisk.bpm === bpm0 + 1 && files.includes("project.json.bak") && !files.includes("project.json.tmp") && +st1.late === +st0.late,
    "the tempo changed from here was in the project's file within seconds (" + onDisk.bpm + "); the folder holds " + files.join(", ") + "; " + (+st1.late - +st0.late) + " late transfers through the save");
  const said = sh("grep jacks: /data/UserData/schwung/feverdream-host.log || true").trim();
  ok("the Move says what it knows of its jacks", /jacks: the way out is/.test(said) && (B.tele.state[8] & 16) > 0 === /speaker|a jack/.test(said), said + "; a page is told: " + ((B.tele.state[8] & 16) ? ((B.tele.state[8] & 32) ? "its own speaker plays" : "a jack is in") : "not known") + ", " + ((B.tele.state[8] & 64) ? ((B.tele.state[8] & 128) ? "its own microphone listens" : "a line is plugged") : "the way in not known"));
}
{ // ---- the Move's own controls change the project by commands (docs/M0-AUDIT.md 33): a page beside it is sent each change by itself, never the whole project
  const press = (...lines) => sh(lines.map((l) => "echo '" + l + "' > /dev/shm/fd-cmd").join("; sleep 0.08; "));     // the test hook: a control of the surface, as its MIDI
  const s0 = state(), t = +s0.trk - 1, ci = +s0.clip, late0 = +s0.late;
  const count = () => { const c = B.model.tracks[t].clips.find((q) => q.i === ci); return c ? c.notes.length : 0; };
  const n0 = count(), snaps = B.snaps, deltas = B.deltas || 0;
  press("note 31 100", "note 31 0");                    // the sixteenth step button, clicked: a step goes in, or comes out
  const went = await until(() => count() !== n0, 4000), n1 = count();
  press("note 31 100", "note 31 0");                    // and again: as it was
  const back = await until(() => count() === n0, 4000);
  ok("a step clicked on the Move itself reaches a page as that one clip, and clicked again is as it was", s0.mode === "note" && went && back && B.snaps === snaps && B.deltas >= deltas + 2,
    "track " + (t + 1) + " clip " + (ci + 1) + ": " + n0 + " notes, then " + n1 + ", then " + count() + "; " + (B.deltas - deltas) + " small changes came and " + (B.snaps - snaps) + " whole projects");
  const m0 = B.model.master, d1 = B.deltas;
  press("cc 79 2");                                     // the Volume knob, two clicks up: the master volume
  const up = await until(() => B.model.master > m0 + 0.005, 4000), m1 = B.model.master;
  press("cc 79 126");
  const down = await until(() => Math.abs(B.model.master - m0) < 0.0005, 4000);
  ok("a knob turned on the Move reaches a page as the project's own values, and nothing is late for either", up && down && B.snaps === snaps && B.deltas >= d1 + 2 && +state().late === late0,
    "the master volume " + m0.toFixed(4) + ", then " + m1.toFixed(4) + ", then " + B.model.master.toFixed(4) + "; " + (+state().late - late0) + " late transfers");
  // ---- the belt (docs/M0-AUDIT.md 36): an effect added with the Move's own wheel, and taken out again with Delete and a press
  {
    const fx = () => B.model.tracks[t].devices.filter((q) => q.role === "ins").length, f0 = fx(), d2 = B.deltas, late1 = +state().lateblk;
    const left = Array(8).fill("cc 14 127"), right = Array(2 + f0).fill("cc 14 1");      // the wheel to the far left (SEQ), then past the sound and the effects to the +
    press(...left, ...right);
    const onPlus = +state().dev === 12;
    press("cc 3 127", "cc 3 0", "cc 3 127", "cc 3 0");  // a press: the list of effects; a press: the first of them
    const added = await until(() => fx() === f0 + 1, 4000), name = added ? B.cat.byType.get(B.model.tracks[t].devices.filter((q) => q.role === "ins")[f0].type).name : "nothing";
    press("cc 119 127", "cc 3 127", "cc 3 0", "cc 119 0");      // Delete + a press: out again
    const gone = await until(() => fx() === f0, 4000);
    press(...Array(8).fill("cc 14 127"), "cc 14 1");    // the wheel back on the sound
    ok("an effect is added and taken out with the Move's own wheel, and a page sees each as its track alone", f0 < 4 && onPlus && added && gone && B.snaps === snaps && B.deltas >= d2 + 2 && +state().lateblk === late1,
      "track " + (t + 1) + " had " + f0 + " effects; from the + a press and a press added " + name + "; Delete and a press took it out; " + (B.deltas - d2) + " small changes came and no whole project; no late transfer");
  }
  // ---- Session Mode's belt past the sends (docs/M0-AUDIT.md 38): a return's value turned on the unit is the project's, and a page is sent it as that
  {
    const fb = () => +B.model.devices.find((q) => q.role === "fx" && q.at === 0).p[Object.keys(B.model.devices.find((q) => q.role === "fx" && q.at === 0).p)[1]];   // return A's second value
    const f0 = fb(), d3 = B.deltas, lb = state().lateblk;
    press("cc 50 127", "cc 50 0");                      // Session Mode
    press(...Array(9).fill("cc 14 127"), ...Array(6).fill("cc 14 1"));        // the wheel to CLIP, then on to RETURN A
    const there = state().mode === "session";
    press("cc 72 4");                                   // its second knob, four clicks: a value that moves by the click (its first moves by the step)
    const moved = await until(() => Math.abs(fb() - f0 - 0.02) < 0.002, 4000), f1 = fb();
    press("cc 72 124");
    const back = await until(() => Math.abs(fb() - f0) < 0.002, 4000);
    press(...Array(9).fill("cc 14 127"), "cc 50 127", "cc 50 0");     // the wheel back on CLIP, and Note Mode again
    ok("a return's value turned on the Move, from Session Mode's belt, reaches a page as the project's own", there && moved && back && B.snaps === snaps && B.deltas >= d3 + 2 && state().lateblk === lb && state().mode === "note",
      "in Session Mode, six clicks past CLIP is RETURN A; its second knob took the value from " + f0.toFixed(3) + " to " + f1.toFixed(3) + " and back to " + fb().toFixed(3) + "; " + (B.deltas - d3) + " small changes came and no whole project; no late transfer");
  }
  // ---- the sequencers (docs/M0-AUDIT.md 39): swapped for TUMBLE with the unit's own wheel, a note dropped in with a pad, and both taken back
  {
    const seqOf = () => (B.model.tracks[t].devices.find((q) => q.role === "seq") || {}).type, s0 = seqOf(), kit = B.model.tracks[t].type === 2;
    const balls = () => { const q = B.model.tracks[t].clips.find((x) => x.i === +state().clip); return q && q.tum ? q.tum.length - 1 : 0; };
    const lb = state().lateblk, d4 = B.deltas;
    const list = ["cc 49 127", "cc 3 127", "cc 3 0", "cc 49 0"];       // Shift + a press on SEQ: the sequencers
    press(...Array(8).fill("cc 14 127"), ...list, "cc 14 2", "cc 3 127", "cc 3 0");    // the wheel to SEQ; the list; down to its last, TUMBLE; a press
    const tumbling = await until(() => seqOf() === 3, 4000);
    press("note 68 100", "note 68 0");                  // the first pad: a note dropped into the polygon
    const dropped = await until(() => balls() === 1, 4000);
    press("cc 119 127", "note 68 100", "note 68 0", "cc 119 0");       // Delete + that pad: out again
    const out = await until(() => balls() === 0, 4000);
    press(...list, "cc 14 127", "cc 14 127", ...(s0 === 2 ? ["cc 14 1"] : []), "cc 3 127", "cc 3 0", "cc 14 1");   // the list again; the one it had; a press; the wheel back on the sound
    const back = await until(() => seqOf() === s0, 4000);
    ok("the sequencer is swapped for TUMBLE on the Move itself, a pad drops a note into it, and both are taken back", (s0 === 1 || s0 === 2) && tumbling && dropped && out && back && B.snaps === snaps && state().lateblk === lb,
      "track " + (t + 1) + (kit ? ", a kit," : "") + " had sequencer type " + s0 + "; Shift and a press, the wheel, a press: type 3 (TUMBLE); a pad: 1 note in the polygon; Delete and the pad: none; the list again: type " + seqOf() + "; " + (B.deltas - d4) + " small changes, no whole project, no late transfer");
  }
  // ---- a kit pad's own page (docs/M0-AUDIT.md 42): the last page of the kit's sound; its send, which is the pad's routing, turned with the unit's own knob
  {
    const kit = B.model.tracks[t].type === 2, pad = +state().pad - 1, lb = state().lateblk, d5 = B.deltas;
    const strip = () => find(B.model.tracks[t].devices, "strip", pad), sendA = () => (strip() ? +strip().p[2] : -1), f0 = sendA();
    press("cc 3 127", "cc 3 0", ...Array(4).fill("cc 14 1"));          // a press: into the sound; the wheel to its last page, PAD
    const there = await until(() => +state().in === 1 && +state().page === 2, 4000);
    press("cc 73 4");                                   // its third knob, four clicks: the pad's send to return A
    const moved = await until(() => Math.abs(sendA() - (f0 + 0.02)) < 0.001, 4000), f1 = sendA();
    press("cc 73 124");
    const back = await until(() => Math.abs(sendA() - f0) < 0.001, 4000);
    press("cc 51 127", "cc 51 0");                      // Back: out to the chain
    const out = await until(() => +state().in === 0, 4000);
    ok("a kit pad's own page is reached on the Move, and its send turned there reaches a page as that pad's routing", kit && there && moved && back && out && B.snaps === snaps && state().lateblk === lb,
      "track " + (t + 1) + (kit ? ", a kit" : ", NOT A KIT") + ", pad " + (pad + 1) + ": a press and the wheel reach the third page of its sound; knob 3 took the pad's send to return A from " + f0.toFixed(3) + " to " + f1.toFixed(3) + " and back to " + sendA().toFixed(3) + "; " + (B.deltas - d5) + " small changes, no whole project, no late transfer");
  }
  // ---- Sampling Mode (docs/M0-AUDIT.md 43): on the audio track the checks above made of track 8, with the unit's own buttons: the howl's warning,
  //      the mix recorded into a clip from a pad's press to another's, the recording stored by the Move itself. The input is never let through
  {
    const T8 = 7, CL = 6, pad = "note " + (68 + 2 * 8 + 2);            // clip 7: the third pad of the second row from the top
    const clip7 = () => B.model.tracks[T8].clips.find((q) => q.i === CL), before = stored(), lb = state().lateblk, d6 = B.deltas, snaps6 = B.snaps;
    press("cc 49 127", "cc 40 127", "cc 40 0", "cc 49 0");            // Shift + the fourth track button: the same row of the other bank, track 8
    const on8 = await until(() => +state().trk === 8 && +state().type === 3, 4000);
    press("cc 118 127", "cc 118 0");                    // Sampling
    const inMode = await until(() => +state().samp === 1, 4000);
    press("cc 3 127", "cc 3 0");                        // a press of the wheel, to hear the input: beside its own speaker the Move only warns
    await sleep(500);
    const warned = state().toast.startsWith("HOWL"), heard = +state().ain !== 0;
    if (heard) press("cc 3 127", "cc 3 0");            // (a jack was in its way out, so it was let through: taken away again at once)
    const quiet = await until(() => +state().ain === 0, 4000);
    press("cc 14 1", "cc 14 1", "cc 14 1");             // the wheel: past the two sides to the mix
    const mix = await until(() => +state().rfrom === 3, 4000);
    press(pad + " 100", pad + " 0");                    // the pad: it records (at the next bar, if the clock runs)
    const began = await until(() => +state().rst === 2, 6000);
    await sleep(800);
    press(pad + " 100", pad + " 0");                    // and again: it ends (at the coming bar, if the clock runs)
    const ended = await until(() => +state().rst === 0 && clip7() && clip7().au, 9000);
    await sleep(1500);
    const q = clip7(), slot = q && q.au ? q.au[0] - 1 : -1, ref = slot >= 0 ? B.model.tracks[T8].sounds[slot] || "" : "", made = stored().filter((f) => !before.includes(f));
    press("cc 118 127", "cc 118 0");                    // Sampling again: out
    const left = await until(() => +state().samp === 0, 4000);
    press("cc 49 127", "cc 43 127", "cc 43 0", "cc 49 0");            // and the first track again
    const home = await until(() => +state().trk === 1, 4000);
    ok("Sampling Mode on the Move records the mix into an audio track's clip with a pad, warns of a howl before the input is heard, and the Move stores the recording",
      on8 && inMode && (warned || heard) && quiet && mix && began && ended && !!q && q.len >= 1 && ref.startsWith("proj:REC_") && made.length === 1 && left && home && B.snaps === snaps6 && state().lateblk === lb,
      "track 8, an audio track; a press of the wheel " + (warned ? "warned (HOWL RISK) and let nothing through" : heard ? "let the input through, a jack being in the way out, and it was taken away at once" : "DID NOTHING") + "; the wheel chose the mix; a pad began a recording and a pad ended it: clip 7 is "
      + (q ? q.len : 0) + " steps and plays " + ref + "; new in sounds/: " + made.join(", ") + "; " + (B.deltas - d6) + " small changes, no whole project; no late transfer; the longest block since it started: " + state().blk + " microseconds");
  }
  // ---- keeping (docs/M0-AUDIT.md 44): the kit of track 1 kept on the Move's own disk with the unit's buttons, changed, loaded again, and forgotten;
  //      then a synth's preset kept and forgotten. Whatever it writes it takes away again
  {
    const DATA = "/data/UserData/feverdream", lsr = () => sh("cd " + DATA + " && ls -R kits presets 2>/dev/null || true").trim().replace(/\s+/g, " ");
    const sheet = ["cc 49 127", "cc 3 127", "cc 3 0", "cc 49 0"], click = ["cc 3 127", "cc 3 0"], lb = state().lateblk, d7 = B.deltas;
    const pad = +state().pad - 1, strip = () => find(B.model.tracks[t].devices, "strip", pad), sendA = () => (strip() ? +strip().p[2] : -1), f0 = sendA();
    // (a message has spaces in it, and the state line is cut at spaces: it is read whole here, up to the next thing the line says)
    const toastNow = () => { const m = sh("cat /dev/shm/fd-state").match(/toast=(.*?)(?= [a-z0-9]+=|\s*$)/s); return m ? m[1].trim() : ""; };
    const toastIs = (w) => until(() => toastNow().startsWith(w), 5000);
    const before = lsr();
    press(...sheet, "cc 14 2", ...click);               // Shift + a press on the kit's sound: its sheet; down to SAVE KIT; a press
    const saved = await toastIs("KIT SAVED"), kname = (toastNow().split("/")[1] || "").trim(), afterSave = lsr();
    await sleep(1400);
    press(...click, ...Array(4).fill("cc 14 1"), "cc 73 4", "cc 51 127", "cc 51 0");     // into the sound, to PAD; the pad's send to A turned; Back
    const changed = await until(() => Math.abs(sendA() - (f0 + 0.02)) < 0.001, 4000);
    press(...sheet, "cc 14 1", ...click);               // the sheet; LOAD KIT; a press: the list of kits
    const listed = await until(() => +state().ov === 12 && +state().ovn >= 1, 4000);
    press(...click);                                    // a press on the kit: it cannot be undone, so it only says so
    const asked = await toastIs("NO UNDO");
    press(...click);                                    // again: loaded
    const loaded = await toastIs("KIT LOADED"), back = await until(() => Math.abs(sendA() - f0) < 0.001, 4000);
    await sleep(1400);
    press(...sheet, "cc 14 1", ...click, "cc 119 127", ...click);     // the list again; Delete + a press: forget it? asked
    const asked2 = await toastIs("FORGET");
    press(...click, "cc 119 0");                        // again: gone
    const forgot = await toastIs("FORGOTTEN"), afterForget = lsr();
    await sleep(1400);
    press("cc 42 127", "cc 42 0");                      // the second track, a synth
    const on2 = await until(() => +state().trk === 2 && +state().type === 0, 4000);
    press(...sheet, "cc 14 1", ...click);               // its sheet; SAVE PRESET; a press
    const psaved = await toastIs("SAVED"), pname = (toastNow().split("/")[1] || "").trim(), afterPreset = lsr();
    await sleep(1400);
    press(...sheet, ...click, "cc 119 127", ...click);  // its sheet; LOAD PRESET: the list; Delete + a press
    const pasked = await toastIs("FORGET");
    press(...click, "cc 119 0");
    const pforgot = await toastIs("FORGOTTEN"), afterAll = lsr();
    await sleep(1400);
    press("cc 43 127", "cc 43 0");                      // and the first track again
    const home = await until(() => +state().trk === 1, 4000);
    const kfile = kname.replace(/ /g, "_"), pfile = pname.replace(/ /g, "_");
    ok("the Move keeps a kit and a synth's preset on its own disk with its own buttons, loads the kit again, and forgets both",
      saved && kname.startsWith("KIT ") && afterSave.includes(kfile) && afterSave.includes("kit.json") && changed && listed && asked && loaded && back && asked2 && forgot && !afterForget.includes(kfile)
      && on2 && psaved && pname.length > 2 && afterPreset.includes(pfile + ".json") && pasked && pforgot && !afterAll.includes(pfile + ".json") && home && state().lateblk === lb,
      "track 1's kit was kept as " + kname + " (the Move's disk then held: " + afterSave + "); its pad's send was turned from " + f0.toFixed(3) + " and loading the kit, asked twice, put it back to " + sendA().toFixed(3)
      + "; forgotten, asked twice. Track 2's synth was kept as " + pname + " (" + afterPreset + ") and forgotten. What is left of the library's folders: " + (afterAll || "nothing") + " (before: " + (before || "nothing") + "); "
      + (B.deltas - d7) + " changes sent to a page; no late transfer");
  }
  // ---- routes (docs/M0-AUDIT.md 47): the second page of MIX, with the unit's own wheel and knobs: the track's notes also play another track, and are taken back
  {
    const lb = state().lateblk, d8 = B.deltas, evto = () => B.model.tracks[t].evto | 0, e0 = evto();
    press(...Array(8).fill("cc 14 1"), "cc 3 127", "cc 3 0", "cc 14 1");      // the wheel to the end of the belt, MIX; a press: into it; its second page, ROUTES
    const there = await until(() => +state().dev === 3 && +state().in === 1 && +state().page === 1, 4000);
    press("cc 72 6");                                   // its second knob, a step: the track's notes also play the next track that can take them (itself is stepped over)
    const made = await until(() => evto() !== e0 && evto() !== t + 1, 4000), e1 = evto(), onUnit = state().rt;
    press(...Array(4).fill("cc 72 122"));              // and back down to none
    const taken = await until(() => evto() === 0, 4000);
    press("cc 51 127", "cc 51 0", ...Array(8).fill("cc 14 127"), "cc 14 1");   // Back; the wheel back on the sound
    const home = await until(() => +state().dev === 2 && +state().in === 0, 4000);
    ok("a route is made and taken away on the Move's own ROUTES page, and reaches a page as the track's own", e0 === 0 && there && made && e1 > 0 && taken && home && B.snaps === snaps && state().lateblk === lb,
      "track " + (t + 1) + ": the wheel to MIX, a press, its second page; knob 2 made its notes also play track " + e1 + " (the unit said its routes were " + onUnit + "), and turned back they play no other: " + evto() + "; "
      + (B.deltas - d8) + " small changes, no whole project, no late transfer");
  }
  // ---- what is chosen, in step (docs/M0-AUDIT.md 49): the unit's track button, wheel and pad reach a page; a page's choices move the unit
  {
    const lb = state().lateblk, trk = () => B.model.trk | 0, dev = (k) => B.model.tracks[k].dev | 0;
    press("cc 42 127", "cc 42 0");                      // the second track button
    const a1 = await until(() => trk() === 1 && +state().trk === 2, 4000);
    B.send("w_tracksel", 0);                            // a page chooses the first track: the unit shows it
    const a2 = await until(() => +state().trk === 1, 4000);
    B.send("w_tracksel", 5);                            // .. and one in the other bank
    const a3 = await until(() => +state().trk === 6 && +state().bank === 1, 4000);
    B.send("w_tracksel", 0);
    const a4 = await until(() => +state().trk === 1 && +state().bank === 0, 4000);
    press(...Array(8).fill("cc 14 127"));               // the unit's wheel to the first box, SEQ
    const b1 = await until(() => dev(0) === 0, 4000);
    B.send("w_devsel", 0, 6);                           // a page chooses MIX: the wheel stands on it
    const b2 = await until(() => +state().dev === 3, 4000);
    B.send("w_devsel", 0, 1);                           // and the sound
    const b3 = await until(() => +state().dev === 2 && dev(0) === 1, 4000);
    const p0 = +state().pad;
    B.send("w_padsel", 0, p0 === 9 ? 3 : 8);            // a page chooses another pad of the kit: it is the unit's chosen pad
    const c1 = await until(() => +state().pad === (p0 === 9 ? 4 : 9), 4000);
    const padNote = 68 + Math.floor((p0 - 1) / 4) * 8 + (p0 - 1) % 4;      // (a kit's pads are the left four of each row of eight)
    press("note " + padNote + " 100", "note " + padNote + " 0");      // the unit's own pad, as it was: a page is sent it
    const c2 = await until(() => (B.model.tracks[0].pad | 0) === p0 - 1 && +state().pad === p0, 4000);
    ok("the chosen track, device and pad are in step between the Move and a page, both ways", a1 && a2 && a3 && a4 && b1 && b2 && b3 && c1 && c2 && state().lateblk === lb,
      "the unit's second track button: a page is told track 2; a page chose track 1, then 6 (the unit's bank followed), then 1; the unit's wheel to SEQ: a page is told; a page chose MIX and then the sound: the wheel stood on each; "
      + "a page chose another pad and the unit's own pad chose the first again: " + (c1 && c2 ? "each followed the other" : "NOT FOLLOWED") + "; no late transfer");
  }
  // ---- the words are spoken (docs/M0-AUDIT.md 34): Schwung's speech program, started by Feverdream, asked and mixed in. A silent test stays silent
  const log = sh("cat /data/UserData/schwung/feverdream-host.log"), v0 = state(), speech0 = B.model.speech | 0;
  ok("the Move starts Schwung's speech program, and it answers with the player's own settings", +v0.voice === 1 && /voice: .*schwung-tts started/.test(log) && /voice: ready: /.test(log),
    (log.match(/voice: ready: .*/) || ["its log says nothing of a voice"])[0]);
  B.send("w_speech", 1);                                // Speech: On
  await until(() => (B.model.speech | 0) === 1);
  press("cc 42 127", "cc 42 0");                        // the second track button: the track is said
  await sleep(1500);
  press("cc 43 127", "cc 43 0");                        // and the first again
  await sleep(2500);
  const v1 = state();
  B.send("w_speech", speech0);
  await until(() => (B.model.speech | 0) === speech0);
  ok("words asked for on the Move are sent, acted on, and their sound taken into the output, with nothing late", +v1.said >= +v0.said + 2 && +v1.acked === +v1.said && +v1.spoken > +v0.spoken + 4000 && +v1.vpeak > 500 && +v1.late === +v0.late,
    (+v1.said - +v0.said) + " utterances sent, " + (+v1.acked - +v0.acked) + " acted on; " + (+v1.spoken - +v0.spoken) + " frames of speech mixed (" + ((+v1.spoken - +v0.spoken) / 44100).toFixed(1) + " s), their loudest sample " + v1.vpeak
    + " of 32767; the output at " + v1.vol + " percent; " + (+v1.late - +v0.late) + " late transfers");
}
B.send("w_scene", 1);
await until(() => B.tele.state[0] === 1);
B.send("w_stopall"); B.send("w_play", 0);
await until(() => B.tele.state[0] === 0);
await sleep(3000);
ok("stopped from here, the Move falls silent", +state().play === 0 && +state().voices === 0, "voices " + state().voices);
// ---- projects (docs/M0-AUDIT.md 45), last of all, since a project opened is a whole project sent: with the unit's own buttons a new project is
//      made and opened, changed, the first opened again, and the new one forgotten. Each project's file must hold its own tempo and never the
//      other's: the Move saves from two threads, and one of them holds a copy of the project that was left.
{
  const ROOT = "/data/UserData/feverdream/projects", press = (...lines) => sh(lines.map((l) => "echo '" + l + "' > /dev/shm/fd-cmd").join("; sleep 0.08; "));
  const toastNow = () => { const m = sh("cat /dev/shm/fd-state").match(/toast=(.*?)(?= [a-z0-9]+=|\s*$)/s); return m ? m[1].trim() : ""; };
  const toastIs = (w) => until(() => toastNow().startsWith(w), 6000);
  const onDisk = (name) => { try { return JSON.parse(sh("cat " + ROOT + "/" + name + "/project.json")).bpm; } catch { return -1; } };
  const setup = ["cc 49 127", "note 17 100", "note 17 0", "cc 49 0", "cc 14 2", "cc 3 127", "cc 3 0"];      // Shift + Step 2: Setup; down to PROJECTS; a press: the list
  const click = ["cc 3 127", "cc 3 0"], lb = state().lateblk, was = state().proj;
  B.send("w_bpm", 137);                                 // the project there is: its tempo, to know it by
  await until(() => B.model.bpm === 137);
  const kept = await until(() => onDisk("default") === 137, 9000);
  press(...setup, "cc 14 1", ...click);                 // the list stands on the open one; NEW is next; a press
  const made = await toastIs("NEW"), pname = (toastNow().split("/")[1] || "").trim().replace(/ /g, "_");
  const inNew = await until(() => state().proj === pname && B.model.bpm === 120, 6000);
  await sleep(1400);
  B.send("w_bpm", 99);                                  // the new one's tempo
  await until(() => B.model.bpm === 99);
  const keptNew = await until(() => onDisk(pname) === 99, 12000);
  await sleep(4000);                                    // long enough for a save from the copy that was left, if one were to come
  const apart1 = onDisk("default") === 137 && onDisk(pname) === 99;
  press(...setup, "cc 14 127", ...click);               // the list stands on the new one; the first is above it; a press
  const opened = await toastIs("OPENED"), backHome = await until(() => state().proj === "default" && B.model.bpm === 137, 6000);
  await sleep(5000);
  const apart2 = onDisk("default") === 137 && onDisk(pname) === 99;
  press(...setup, "cc 14 1", "cc 119 127", ...click);   // the list; down to the new one; Delete + a press: forget it? asked
  const asked = await toastIs("FORGET");
  press(...click, "cc 119 0");                          // again: gone
  const forgot = await toastIs("FORGOTTEN"), left = sh("ls -a " + ROOT).trim().split(/\s+/).filter((f) => f !== "." && f !== "..").join(" ");
  ok("the Move makes a project, opens it and the first again, and forgets it, with its own buttons; each project's file holds its own and never the other's",
    was === "default" && kept && made && pname.startsWith("PROJECT_") && inNew && keptNew && apart1 && opened && backHome && apart2 && asked && forgot && !left.includes(pname) && state().lateblk === lb,
    "the first project's tempo set to 137 and saved; NEW made " + pname + " and opened it, empty, at 120; its tempo set to 99 and saved; seconds later the files held " + (apart1 ? "137 and 99" : "NOT 137 AND 99")
    + "; the first opened again at " + B.model.bpm + "; seconds later the files held " + (apart2 ? "137 and 99" : "default " + onDisk("default") + ", " + pname + " " + onDisk(pname)) + "; forgotten, asked twice; the projects' folder holds: " + left
    + "; no late transfer");
}
B.close();
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
