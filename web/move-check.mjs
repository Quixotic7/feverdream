// SPDX-License-Identifier: MPL-2.0
// Checks the engine running ON THE MOVE, over the network, with the page's own client code (web/js/remote.js).
// It is started silent by scripts/deploy.sh --test, so nothing here makes a sound.
//
//   scripts/deploy.sh --test 0        first: copies the build and starts it on the Move, silent. It refuses if another
//                                     standalone tool is running there
//   node web/move-check.mjs [SECONDS] then this; SECONDS is how long it watches for late transfers (default 60)
//
// It changes the project on the Move (it loads the demo into it): keep a copy of /data/UserData/feverdream/project.json
// first if that project matters, and put it back after stopping Feverdream.
import { execFileSync } from "node:child_process";
import { command } from "./js/cmds.js";
import { applyDelta, canon, fromSnapshot } from "./js/model.js";
import { RemotePort } from "./js/remote.js";
import { catalogFrom, find } from "./js/devices.js";
const HOST = (process.env.MOVE_HOST || "move.local") + ":7730";
const utf8 = new TextDecoder(), sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 6000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (f()) return true; await sleep(30); } return false; };
const state = () => { const s = execFileSync("ssh", ["-o", "BatchMode=yes", "-o", "ConnectTimeout=8", "-o", "LogLevel=ERROR", "ableton@move.local", "cat /dev/shm/fd-state"]).toString(); return Object.fromEntries(s.trim().split(" ").map((p) => p.split("="))); };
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
    if (d.refused) c.refused.push(d.refused);
  };
  c.send = (f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 1 }); };
  c.close = () => { c.port.ws.onclose = null; c.port.ws.close(); };
  return c;
}
const s0 = state();
const A = client();
ok("the Move's engine says hello and sends its whole project and its catalog", await until(() => A.model && A.tele && A.cat) && A.host === "move" && A.model.feverdream === 3 && A.cat.types.length > 20,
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
const up = await until(() => find(B.model.tracks[0].devices, "pad", 7).path === "page:LONG TONE", 15000);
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
  const up2 = await until(() => (B.model.tracks[7].sounds || [])[0] === "page:TONE", 15000);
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
B.send("w_scene", 1);
await until(() => B.tele.state[0] === 1);
B.send("w_stopall"); B.send("w_play", 0);
await until(() => B.tele.state[0] === 0);
await sleep(3000);
ok("stopped from here, the Move falls silent", +state().play === 0 && +state().voices === 0, "voices " + state().voices);
B.close();
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
