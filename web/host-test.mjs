// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Checks the engine behind a socket (plat/net, tools/host.c) with the page's own client code (js/remote.js,
// js/cmds.js, js/model.js): make host-test. It starts a headless engine on this machine, talks to it as two pages
// would, drops them, comes back, and looks at what it is told. No browser and no sound.
import { spawn } from "node:child_process";
import { connect } from "node:net";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { command, opsFrom } from "./js/cmds.js";
import { applyDelta, canon, fromSnapshot, shapeHere } from "./js/model.js";
import { RemotePort, findEngine } from "./js/remote.js";
import { catalogFrom, find, params } from "./js/devices.js";
import { BK_SLOT, BK_SLOT_ALL, bkRead, bkReadAll } from "./js/brackish.js";
import { RX_SLOT, RXS, rxRead } from "./js/badrec.js";
// Every reply is read whole as it comes (docs/M0-AUDIT.md 487). The host ends each reply by closing its connection, and
// Node 24's own fetch fails an assertion inside it ("assert(!this.paused)") when a connection closes under a reply left
// unread; a check that wants only the status, or only a header, would leave one. Node 26 does not; GitHub's does
const fetchRaw = globalThis.fetch;
globalThis.fetch = async (u, o) => {
  const r = await fetchRaw(u, o), b = await r.arrayBuffer();
  return new Response(r.status === 204 || r.status === 304 ? null : b, { status: r.status, statusText: r.statusText, headers: r.headers });
};

const web = dirname(fileURLToPath(import.meta.url)), PORT = 7741, base = "http://127.0.0.1:" + PORT;
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 3000) => { const t = Date.now(); while (Date.now() - t < ms) { if (f()) return true; await sleep(15); } return false; };
const utf8 = new TextDecoder();

const host = spawn(join(web, "../build/tools/fd-host"), ["--port", String(PORT), "--www", web, "--seconds", "110", "--devices", join(web, "../build/devices")], { stdio: ["ignore", "pipe", "inherit"] });
let alive = true;
host.on("exit", () => { alive = false; });
await new Promise((r) => host.stdout.once("data", r));

// a page's worth of client: the port, its copy of the project, the newest of everything else
function client() {
  const c = { port: new RemotePort("ws://127.0.0.1:" + PORT + "/ws"), model: null, tele: null, refused: [], got: [], link: "" };
  c.port.onmessage = ({ data: d }) => {
    if (d.link) { c.link = d.link; c.host = d.host || c.host; }
    if (d.snapshot) { c.model = fromSnapshot(utf8.decode(d.snapshot)); c.snaps = (c.snaps || 0) + 1; }
    if (d.delta && c.model) { c.deltas = (c.deltas || 0) + 1; if (!applyDelta(c.model, JSON.parse(utf8.decode(d.delta)))) c.port.postMessage({ want: "snapshot" }); }
    if (d.state) c.tele = d;
    if (d.peaks) (c.peaks = c.peaks || []).push(d.peaks);
    if (d.catalog) c.cat = catalogFrom(d.catalog);
    if (d.refused) c.refused.push(d.refused);
    if (d.answer && !d.answer.ok) c.refused.push(d.answer.words);      // (the answer every command gets since protocol 4: a refused one's words, docs/M0-AUDIT.md 491)
    if (d.project || d.loaded !== undefined) c.got.push(d);
  };
  c.send = (f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 1 }); };
  c.close = () => { c.port.ws.onclose = null; c.port.ws.close(); };
  return c;
}
const notesOf = (m, t, c) => ((m.tracks[t].clips.find((q) => q.i === c) || {}).notes || []).map((n) => n[0] + ":" + n[2]).join(" ");

// A host that stops answering must fail these checks, not hang them: it did once, when a command took the engine's
// lock twice (the Move froze the same way).
setTimeout(() => { console.log("FAIL the checks hung: the host stopped answering"); try { host.kill("SIGKILL"); } catch {} process.exit(1); }, 120000).unref();
try {
  { // the files and the question "is an engine serving this page?"
    globalThis.location = { host: "127.0.0.1:" + PORT };
    const page = await (await fetch(base + "/")).text(), js = await fetch(base + "/js/main.js"), who = await (await fetch(base + "/engine")).json();
    const up = await fetch(base + "/../Makefile").then((r) => r.status, () => 0), none = (await fetch(base + "/nothing.here")).status;
    ok("the host serves the page and says who it is", /Feverdream/i.test(page) && /javascript/.test(js.headers.get("content-type")) && who.host === "desk" && none === 404 && up !== 200, "engine: " + who.host + ", a missing file: " + none);
  }
  const A = client(), B = client();
  ok("two clients connect and are each sent the whole project", await until(() => A.model && B.model && A.tele && B.tele) && A.host === "desk" && canon(A.model) === canon(B.model), "tracks: " + (A.model ? A.model.tracks.length : 0));

  A.send("w_toggle", 3, 2, 5, 61);
  await until(() => /5:61/.test(notesOf(B.model, 3, 2)) && /5:61/.test(notesOf(A.model, 3, 2)));
  ok("one client's change reaches the other as a delta", /5:61/.test(notesOf(A.model, 3, 2)) && /5:61/.test(notesOf(B.model, 3, 2)) && canon(A.model) === canon(B.model) && B.deltas >= 1 && B.snaps === 1, "track 4 clip 3: " + notesOf(B.model, 3, 2));

  B.send("w_rename", 3, "SHARED"); B.send("w_bpm", 137); A.send("w_mute", 5, 1);
  await until(() => A.model.tracks[3].name === "SHARED" && B.model.tracks[5].mute === 1 && A.model.bpm === 137);
  ok("and the other way, piece by piece", A.model.tracks[3].name === "SHARED" && A.model.bpm === 137 && B.model.tracks[5].mute === 1 && canon(A.model) === canon(B.model));

  A.send("w_toggle", 0, 0, 9999, 60);
  ok("a refusal goes to the one who asked, with its reason", await until(() => A.refused.length === 1) && /step/i.test(A.refused[0]) && B.refused.length === 0, A.refused[0]);

  A.port.postMessage({ sel: { t: 1, c: 0 } });
  await sleep(120);
  // what moves is each client's own: the outline of the sound on the track it chose (a synth's has none of a kit pad's)
  const frames = (c) => { const w = c.tele.wave; return w[0] | w[1] << 8 | w[2] << 16 | w[3] << 24; };
  ok("each client is shown the track it chose", frames(A) !== frames(B) && A.tele.params === undefined && !!A.cat && A.cat.types.length > 15,
    "A's outline has " + frames(A) + " frames, B's " + frames(B) + "; the catalog names " + (A.cat ? A.cat.types.length : 0) + " kinds of device");

  { // one moves an effect while the other, who has not heard yet, turns its knob: the knob names the device, not the place
    const ins = (m, at) => find(m.tracks[2].devices, "ins", at);
    A.send("w_insadd", 2, -1, 1); A.send("w_insadd", 2, -1, 3);       // a drive, then a filter
    await until(() => ins(B.model, 1) && ins(A.model, 1));
    const filt = ins(B.model, 1).id;
    A.send("w_insmove", 2, 1, 0);                        // the filter to the front
    B.port.postMessage({ name: "PARAM_SET", k: { t: 2, c: -1, dv: -1, pad: -1, a: 0, b: -1, d: filt, v: 0.11 }, flags: 1 });
    await until(() => ins(A.model, 0) && ins(A.model, 0).id === filt && Math.abs(ins(A.model, 0).p[0] - 0.11) < 1e-3 && canon(A.model) === canon(B.model));
    ok("a knob turned by one client lands on the device another has just moved", ins(A.model, 0).id === filt && Math.abs(ins(A.model, 0).p[0] - 0.11) < 1e-3 && Math.abs(ins(A.model, 1).p[0] - 0.11) > 0.05 && canon(A.model) === canon(B.model),
      "device " + filt + " is at place " + (ins(A.model, 0).id === filt ? 1 : 2) + ", its cutoff " + ins(A.model, 0).p[0]);
  }

  A.send("w_scene", 1);
  ok("it plays, and says so", await until(() => A.tele.state[0] === 1 && B.tele.state[0] === 1), "bar " + (A.tele.state[2] + 1));

  { // what a note's shape does on the track each page has in view, over the socket as from a page's own engine (docs/M0-AUDIT.md 809)
    const t = 2, was = { ...A.port.focus }, bwas = { ...B.port.focus }, say = (c) => { const h = shapeHere(c.tele); return [h.has, h.why, h.press].join(); }, seen = [];
    const step = async (want, f, ...a) => { A.send(f, ...a); await until(() => say(A) === want); seen.push(say(A)); };
    A.port.postMessage({ sel: { t, c: 0 } }); B.port.postMessage({ sel: { t: 5, c: 0 } });
    await step("2,0,3", "w_engine", t, 0, 0); await step("2,1,3", "w_mfx", t, 1, -1, 2); await step("2,0,3", "w_mfx", t, 0, 0); await step("2,0,2", "w_shapedef", t, 7, 50); const b0 = say(B); await step("1,5,1", "w_engine", t, 13, 0);
    ok("each page is told what a note's shape does on the track it has in view", seen.join(" ") === "2,0,3 2,1,3 2,0,3 2,0,2 1,5,1" && say(B) === b0, seen.join(" ") + "; the other page's track: " + say(B));
    for (let i = 0; i < 5; i++) A.send("w_undo"); A.send("w_shapedef", t, -1);
    A.port.postMessage({ sel: was }); B.port.postMessage({ sel: bwas }); await sleep(100);
  }
  { // the effects' pictures reach a page linked to the host: WIDTH and SCOPE stood still on the Move's page (the owner, 7 December 2026)
    A.send("w_insadd", 5, -1, 30); A.send("w_insadd", 5, -1, 31);      // WIDTH, then SCOPE (core.h IN_WIDTH, IN_SCOPE), on a track with room
    const at = (ty) => A.model.tracks[5].devices.filter((d) => d.role === "ins").findIndex((d) => d.type === ty);
    await until(() => at(54) >= 0);
    const ws = at(53), ss = at(54), was = { ...A.port.focus };
    A.port.postMessage({ sel: { t: 5, c: 0 } }); A.port.postMessage({ fxw: [[ws, 0], [ss, 0]] });
    const got = await until(() => A.tele.fxv && A.tele.fxv[ws] && A.tele.fxv[ss], 3000), w = got ? A.tele.fxv[ws] : [], sc = got ? A.tele.fxv[ss] : [];
    const none = await until(() => B.tele && B.tele.fxv && Object.keys(B.tele.fxv).length === 0, 1000);
    ok("a page is sent the pictures of the effects it has on its screen, and one that asks for none is sent none", got && w.length === 323 && sc.length > 100 && none,
      "WIDTH at place " + (ws + 1) + ": " + w.length + " numbers, folds " + (w[0] !== undefined ? w[0].toFixed(2) : "-") + "; SCOPE at " + (ss + 1) + ": " + sc.length);
    A.port.postMessage({ fxw: [] }); A.port.postMessage({ sel: was });      // (the track it had in view before)
  }
  { // BRACKISH from a page far from its engine (docs/M0-AUDIT.md 759): its two pictures asked for by their slots; what a hand does to it reaches a client that gets only changes
    const t = 6, src = (m) => find(m.tracks[t].devices, "src"), was = { ...A.port.focus }, eng = { type: src(A.model).type, p: JSON.stringify(src(A.model).p || {}) }, snaps = B.snaps;
    A.send("w_engine", t, 12, 14); await until(() => src(B.model).type !== eng.type && src(A.model).type === src(B.model).type);
    A.port.postMessage({ sel: { t, c: 0 } }); A.port.postMessage({ fxw: [[BK_SLOT, 0], [BK_SLOT_ALL, 0]] });
    await until(() => A.tele.fxv && A.tele.fxv[BK_SLOT] && A.tele.fxv[BK_SLOT_ALL]); A.send("w_pad", t, bkRead(A.tele.fxv[BK_SLOT]).views[2].note, 100, 0);
    const held = await until(() => { const V = bkRead(A.tele.fxv[BK_SLOT]); return V && V.views[2].held && V.views[2].loud > 0.02 && V.front === 2; }), V = bkRead(A.tele.fxv[BK_SLOT]), all = bkReadAll(A.tele.fxv[BK_SLOT_ALL]);
    ok("BRACKISH's tanks are drawn from what the socket brings: the one in front whole, and all eight", held && !!V && V.views.length === 8 && !!all && all.length === 8 && V.T.note === all[2].note && all.every((T, i) => T.note === V.views[i].note), "tank 3 held, note " + (V ? V.T.note : "-") + "; " + (A.tele.fxv[BK_SLOT] || []).length + " and " + (A.tele.fxv[BK_SLOT_ALL] || []).length + " numbers");
    A.send("w_pad", t, V.views[2].note, 0, 0);
    A.port.postMessage({ fxw: [[0, 0]] }); const old = await until(() => A.tele.fxv && !A.tele.fxv[BK_SLOT] && !A.tele.fxv[BK_SLOT_ALL]);
    ok("a page that asks only for effects, as one from before does, is sent no tanks", old && (!B.tele.fxv || !Object.keys(B.tele.fxv).length));
    const p0 = JSON.stringify(src(B.model).p), step = async (act, b, f) => { A.send("w_instact", t, act, b); return until(() => f(src(B.model)) && canon(A.model) === canon(B.model)); }, side = (d) => (d.blob || [])[0] | 0, n = (d) => (d.blob || [])[1] | 0;
    const dice = await step(2, 417, (d) => side(d) === 418 && JSON.stringify(d.p) !== p0), p1 = JSON.stringify(src(B.model).p), nudge = await step(1, 5, (d) => n(d) === 1 && JSON.stringify(d.p) !== p1), undo = await step(3, -1, (d) => n(d) === 0 && JSON.stringify(d.p) === p1), undo2 = await step(3, -1, (d) => side(d) === 0 && JSON.stringify(d.p) === p0);
    ok("DICE, NUDGE and UNDO pressed on one page are on the other, by changes alone", dice && nudge && undo && undo2 && B.snaps === snaps, [dice, nudge, undo, undo2].join() + ", whole projects sent since: " + (B.snaps - snaps));
    A.send("w_undo"); A.port.postMessage({ fxw: [] }); A.port.postMessage({ sel: was }); for (let i = 0; i < 12 && src(A.model).type !== eng.type; i++) { A.send("w_undo"); await sleep(120); }
    await until(() => canon(A.model) === canon(B.model)); if (src(A.model).type !== eng.type || JSON.stringify(src(A.model).p || {}) !== eng.p) ok("and the track is taken back to what it was", false, JSON.stringify(src(A.model)).slice(0, 200));
  }
  { // BAD RECEPTION from a page far from its engine (docs/M0-AUDIT.md 808): its picture by its slot, a station tuned in to, and what a hand does to it by changes alone
    const t = 6, src = (m) => find(m.tracks[t].devices, "src"), was = { ...A.port.focus }, eng = { type: src(A.model).type, p: JSON.stringify(src(A.model).p || {}) }, view = () => A.tele.fxv && rxRead(A.tele.fxv[RX_SLOT]);
    A.send("w_engine", t, 13, 0); await until(() => src(B.model).type !== eng.type && src(A.model).type === src(B.model).type);
    A.port.postMessage({ sel: { t, c: 0 } }); A.port.postMessage({ fxw: [[RX_SLOT, 0]] }); await until(view);
    A.send("w_pad", t, 60, 110, 0);
    const held = await until(() => { const V = view(); return V && V.held === 1 && (V.st[0] !== RXS.LIVE || V.a === 0); }), V = view();
    ok("BAD RECEPTION is drawn from what the socket brings: its stations, the bar's sixteen cells, the pad that is held", held && !!V && V.st[t] === RXS.SELF && V.plan.length === 16 && V.place.length === 8 && V.note.length === 8 && [...V.note].every((q) => q >= 0 && q <= 1), "station 1 held; " + (A.tele.fxv[RX_SLOT] || []).length + " numbers");
    A.send("w_pad", t, 60, 0, 0);
    const snaps = B.snaps, p0 = JSON.stringify(src(B.model).p), step = async (act, b, f) => { A.send("w_instact", t, act, b); return until(() => f(src(B.model)) && canon(A.model) === canon(B.model)); }, at = (d, i) => (d.blob || [])[i] | 0;
    const dice = await step(2, 417, (d) => at(d, 0) === 417 && JSON.stringify(d.p) !== p0), p1 = JSON.stringify(src(B.model).p), nudge = await step(1, 5, (d) => at(d, 1) === 1 && JSON.stringify(d.p) !== p1), keep = await step(4, -1, (d) => at(d, 10) === 418 && at(d, 11) === 1);
    const undo = await step(3, -1, (d) => at(d, 1) === 0 && JSON.stringify(d.p) === p1), undo2 = await step(3, -1, (d) => at(d, 0) === 0 && JSON.stringify(d.p) === p0), back = await step(5, 0, (d) => at(d, 0) === 417 && at(d, 1) === 1);
    ok("its DICE, NUDGE, KEEP, UNDO and a kept moment gone back to are on the other page, by changes alone", dice && nudge && keep && undo && undo2 && back && B.snaps === snaps, [dice, nudge, keep, undo, undo2, back].join() + ", whole projects sent since: " + (B.snaps - snaps));
    A.port.postMessage({ fxw: [] }); A.port.postMessage({ sel: was }); for (let i = 0; i < 14 && src(A.model).type !== eng.type; i++) { const n0 = A.snaps; A.send("w_undo"); await until(() => A.snaps !== n0); }      // (each comes back as a whole project)
    await until(() => canon(A.model) === canon(B.model)); if (src(A.model).type !== eng.type || JSON.stringify(src(A.model).p || {}) !== eng.p) ok("and the track is taken back to what it was", false, JSON.stringify(src(A.model)).slice(0, 200));
  }
  { // TUMBLE is the engine's now: a client far from it swaps a track to it, drops a note in, and watches it fall
    A.send("w_seqtype", 1, 2); A.send("w_tumble", 1, 0, 0, 60, 0); A.send("w_launch", 1, 0);
    await until(() => A.tele.tum && A.tele.tum[1] === 1);
    const y0 = A.tele.tum[3];
    await until(() => A.tele.tum[1] === 1 && A.tele.tum[3] !== y0);
    const clip = B.model.tracks[1].clips.find((q) => q.i === 0) || {};
    ok("TUMBLE runs in the engine: its notes are the project's, and its picture reaches a client", A.tele.tum[1] === 1 && A.tele.tum[4] === 60 && A.tele.tum[3] !== y0 && JSON.stringify(clip.tum) === "[0,60]",
      "one note of pitch " + A.tele.tum[4] + ", fallen from " + y0.toFixed(3) + " to " + A.tele.tum[3].toFixed(3) + "; the other client's copy holds " + JSON.stringify(clip.tum));
  }
  { // a page gone while it holds a pitch bent: the bend is let go, never left hanging; one that let it go itself, or never bent, changes nothing (797)
    const E = client(), D = client(); await until(() => E.model && D.model && E.tele && D.tele); E.port.postMessage({ sel: { t: 1, c: 0 } });
    const at = () => E.tele.live[17]; await until(() => Math.abs(at() - 0.5) < 0.002);
    D.send("w_expr", 1, 1, 0.9); const bent = await until(() => at() > 0.89); await sleep(400); const stays = at() > 0.89;
    D.close(); const back = await until(() => Math.abs(at() - 0.5) < 0.002);
    A.send("w_expr", 1, 1, 0.2); await until(() => at() < 0.21); const F = client(); await until(() => F.model); F.close(); await sleep(400); const others = at() < 0.21; A.send("w_expr", 1, 1, 0.5, -1);
    ok("a page that goes while it bends a track lets the bend go, and only its own", bent && stays && back && others && await until(() => Math.abs(at() - 0.5) < 0.002), "bent " + bent + ", held " + stays + ", back " + back + ", another page's stays " + others);
    E.close();
  }
  const rev = A.model.rev;
  A.close(); B.close();
  await sleep(2600);                                    // more than a bar at 137, with nobody connected
  const C = client();
  await until(() => C.model && C.tele);
  ok("with every client gone it plays on, and a new one is shown where it has got to", C.tele.state[0] === 1 && C.tele.state[2] >= 1 && /5:61/.test(notesOf(C.model, 3, 2)) && C.model.tracks[3].name === "SHARED",
    "now in bar " + (C.tele.state[2] + 1) + ", revision was " + rev);

  C.port.postMessage({ save: "file" });
  await until(() => C.got.length === 1);
  const file = C.got[0] && C.got[0].project ? utf8.decode(C.got[0].project) : "";
  ok("the project comes back as a file when asked for", C.got[0] && C.got[0].why === "file" && JSON.parse(file || "{}").feverdream === 6 && canon(JSON.parse(file)) === canon(C.model), file.length + " bytes");

  const changed = new TextEncoder().encode(file.replace('"SHARED"', '"OPENED"'));
  C.port.postMessage({ load: changed, name: "song.json", why: "file" });
  await until(() => C.got.length === 2 && C.model.tracks[3].name === "OPENED");
  ok("a project is opened from a file, and everyone is sent it whole", C.got[1] && C.got[1].loaded === true && C.got[1].name === "song.json" && C.model.tracks[3].name === "OPENED" && C.snaps >= 2);
  C.port.postMessage({ load: new TextEncoder().encode("{}"), name: "bad.json", why: "file" });
  await until(() => C.got.length === 3);
  ok("a file that is not a project is refused and nothing changes", C.got[2] && C.got[2].loaded === false && C.model.tracks[3].name === "OPENED");

  const pcm = new Float32Array(60000); for (let i = 0; i < pcm.length; i++) pcm[i] = Math.sin(i * 0.05) * 0.5;
  C.send("w_sample", 0, 7, pcm, "LONG TONE");
  ok("a sound of 240 KB travels as one command", await until(() => find(C.model.tracks[0].devices, "pad", 7).path === "page:LONG TONE"), find(C.model.tracks[0].devices, "pad", 7).path);

  { // rubbish must not take it down: junk message kinds, a short command, and a request that is not HTTP
    const ws = new WebSocket("ws://127.0.0.1:" + PORT + "/ws"); ws.binaryType = "arraybuffer";
    await new Promise((r) => { ws.onopen = r; });
    for (const junk of [[99, 1, 2, 3], [1, 0, 0], [2], [5], [5, 200, 1], [4]]) ws.send(new Uint8Array(junk));
    ws.send("text, which it does not speak");
    await new Promise((r) => { const s = connect(PORT, "127.0.0.1", () => { s.write(Buffer.from([0, 255, 1, 2, 13, 10, 13, 10])); setTimeout(() => { s.destroy(); r(); }, 150); }); });
    await sleep(200);
    C.send("w_solo", 2, 1);
    ok("rubbish from a client or a stranger does not stop it", await until(() => C.model.tracks[2].solo === 1) && alive && (await findEngineAt()) === "desk");
    ws.close();
  }
  { // the server and the audio thread share no lock: neither can hold the other up (docs/M0-AUDIT.md 19)
    // a flood: 600 changes at once, then a whole project opened, while it plays
    const before = find(C.model.tracks[1].devices, "mix").p[1];
    for (let i = 0; i < 600; i++) C.send("w_set", 1, 3, 1, (i % 100) / 100);
    C.send("w_toggle", 6, 4, 3, 70);
    ok("six hundred changes sent at once all arrive, in order", await until(() => Math.abs(find(C.model.tracks[1].devices, "mix").p[1] - 0.99) < 1e-3 && /3:70/.test(notesOf(C.model, 6, 4)), 8000) && before !== 0.99,
      "the pan ended at " + find(C.model.tracks[1].devices, "mix").p[1]);
    // Large effects made while it plays: a delay's two megabytes are never taken by the audio thread. Another thread
    // takes them and hands them over; the device lets the sound pass until they come (docs/M0-AUDIT.md 22).
    {
      const delay = C.cat.effects.find((e) => e.name === "DELAY"), reverb = C.cat.effects.find((e) => e.name === "REVERB"), s0 = (await (await fetch(base + "/engine")).json()).states, t0 = Date.now();
      for (let t = 0; t < 8; t++) { C.send("w_insert", t, 0, delay.kind); C.send("w_insert", t, 1, reverb.kind); }
      let seen = 0, a = null;
      const came = await until(() => { fetch(base + "/engine").then((r) => r.json()).then((j) => { a = j; seen = Math.max(seen, j.waiting); }); return a && a.waiting === 0 && a.states >= 16 + 2; }, 5000), took = Date.now() - t0;
      ok("sixteen large effects made at once while it plays all get their memory from another thread, soon", came && !!delay && !!reverb && a.faults === 0 && a.worst_us < 2902 && took < 3000,
        (a ? a.states : "?") + " effects hold state (" + s0 + " before); it took " + took + " ms from the first command; the audio thread's longest turn on the server's jobs: " + (a ? a.worst_us : "?") + " microseconds");
      for (let t = 0; t < 8; t++) { C.send("w_insert", t, 1, 0); C.send("w_insert", t, 0, 0); }
      const back = await until(() => { fetch(base + "/engine").then((r) => r.json()).then((j) => { a = j; }); return a && a.states <= s0; }, 5000);
      ok("taken out again, their memory is given back", back, (a ? a.states : "?") + " effects hold state");
    }
    // a device from outside the engine, loaded by the host as a library when it started (docs/M0-AUDIT.md 25)
    {
      const y = C.cat.effects.find((e) => e.name === "WOBBLE"), row = y && C.cat.byType.get(y.type);
      C.send("w_insadd", 6, -1, y ? y.kind : 0);
      const there = await until(() => C.model.tracks[6].devices.some((d) => d.role === "ins" && d.uid === "feverdream.wobble"));
      const dev = C.model.tracks[6].devices.find((d) => d.uid === "feverdream.wobble"), p = dev ? params(C.cat, dev) : new Map();
      ok("a device loaded from a library is in the catalog a page is sent, goes into a chain, and is worded like any other", !!y && row.uid === "feverdream.wobble" && row.panel === "" && there && p.size === 4
        && p.get(0).text.trim() === "1/4" && /HZ|K/.test(p.get(2).text), y ? "WOBBLE is kind " + y.kind + "; its values: " + [...p.values()].map((v) => v.label + " " + v.text.trim()).join(", ") : "not in the catalog");
    }
    // an instrument from outside, loaded by the host from its library
    {
      const y = C.cat.engines.find((e) => e.name === "PING");
      C.send("w_engine", 5, y ? y.kind : 0, 0);
      const there = await until(() => find(C.model.tracks[5].devices, "src").uid === "feverdream.ping");
      const dev = find(C.model.tracks[5].devices, "src"), p = params(C.cat, dev);
      ok("an instrument loaded from a library is in the catalog, goes onto a synth track, and is worded like any other", !!y && there && C.cat.byType.get(y.type).cat === "instrument" && (C.cat.presets[y.kind] || []).join() === "INIT" && p.size === 5
        && /MS/.test(p.get(0).text) && p.get(1).text.trim() === "BELL", y ? "PING is engine " + y.kind + "; its values: " + [...p.values()].map((v) => v.label + " " + v.text.trim()).join(", ") : "not in the catalog");
      C.send("w_engine", 5, 2, 0);
      await until(() => !find(C.model.tracks[5].devices, "src").uid);
    }
    // instruments are devices too: every synth swapped for another at once, while it plays (docs/M0-AUDIT.md 23)
    {
      const synths = C.model.tracks.map((T, t) => T.type === 0 ? t : -1).filter((t) => t >= 0), ids = () => synths.map((t) => find(C.model.tracks[t].devices, "src").id).join(","), was = ids(), t0 = Date.now();
      const s0 = (await (await fetch(base + "/engine")).json()).states;
      for (const t of synths) C.send("w_engine", t, 2, 0);
      let a = null;
      const came = await until(() => { fetch(base + "/engine").then((r) => r.json()).then((j) => { a = j; }); return a && a.waiting === 0 && a.states === s0 && synths.every((t) => C.cat.byType.get(find(C.model.tracks[t].devices, "src").type).name === "PLUCK"); }, 5000);
      ok("every synth swapped for a string at once while it plays: each new instrument gets its memory from another thread", came && ids() !== was && a.faults === 0 && a.worst_us < 2902,
        synths.length + " instruments, " + (Date.now() - t0) + " ms; " + (a ? a.states : "?") + " devices hold state, as before; faults " + (a ? a.faults : "?"));
    }
    const about0 = await (await fetch(base + "/engine")).json();
    // the audio thread stops coming round for three seconds: the server must go on answering, and say so if asked too much
    host.kill("SIGUSR1");
    await sleep(300);
    const t0 = Date.now(), who = await (await fetch(base + "/engine")).json(), page = (await fetch(base + "/js/main.js")).status, took = Date.now() - t0;
    C.send("w_rename", 4, "WAITED");
    await sleep(500);
    const still = C.model.tracks[4].name;
    ok("with the audio thread stuck the server goes on serving, and what was asked is done when it comes back",
      who.host === "desk" && page === 200 && took < 1000 && still !== "WAITED" && await until(() => C.model.tracks[4].name === "WAITED", 6000),
      "it answered in " + took + " ms while stuck; the name was '" + still + "' then, '" + C.model.tracks[4].name + "' after");
    const about = await (await fetch(base + "/engine")).json();
    ok("no thread but the audio thread took the engine's lock, and its jobs fitted in a block", about.faults === 0 && about.worst_us < 2902 && about0.worst_us >= 0,
      about.faults + " faults; the longest the audio thread spent on the server's jobs before one block: " + about.worst_us + " microseconds");
  }
  {   // listening (docs/M0-AUDIT.md 59): the host's sound sent to a page that asks, and the host told to be quiet meanwhile
    const got = [], was = C.port.onmessage, engineSays = async () => (await fetch(base + "/engine")).json();
    C.port.onmessage = (e) => { if (e.data.sound) got.push(e.data); else was(e); };
    C.send("w_new");                                    // a project whose first track is a kit with its starter sounds
    await sleep(400);
    const before = await engineSays();
    C.port.postMessage({ listen: { on: true, spk: false } });       // no click of LISTEN (a page that was listening before a relaunch): it is sent the sound, and the host keeps its own (213)
    await sleep(250);
    const unclicked = await engineSays();
    ok("the host keeps its own sound from its launch until LISTEN is clicked", unclicked.listen === 1 && unclicked.quiet === 0, "listening " + unclicked.listen + ", quiet " + unclicked.quiet);
    C.port.postMessage({ listen: { on: true, spk: false, click: true } });
    await sleep(250);
    C.send("w_master", 0.8); C.send("w_pad", 0, 36, 120);
    await sleep(500); C.port.postMessage({ listen: { on: true, spk: false } });
    await sleep(1000);
    const during = await engineSays(), n = got.length, loud = got.some((p) => p.sound.some((v) => Math.abs(v) > 300));
    let inOrder = true;
    got.forEach((p, i) => { if (p.seq !== got[0].seq + i || p.sound.length !== 1764 || p.rate !== 44100) inOrder = false; });
    ok("a page that asks is sent the host's sound: twenty milliseconds a piece, in order, none missing, and the sound is in it",
      before.listen === 0 && during.listen === 1 && during.quiet === 1 && n >= 85 && n <= 110 && inOrder && loud && during.unheard === before.unheard,
      n + " pieces in two seconds (100 are due), each " + (got[0] ? got[0].sound.length / 2 : 0) + " frames; the host says " + during.listen + " listening and itself quiet: " + during.quiet + "; blocks it could not hand over: " + (during.unheard - before.unheard) + "; in order " + inOrder + "; its loudest sample " + got.reduce((m, p) => Math.max(m, p.sound.reduce((q, v) => Math.max(q, Math.abs(v)), 0)), 0) + "; before: " + before.listen);
    C.port.postMessage({ listen: { on: true, spk: true } });
    await sleep(300);
    const spk = await engineSays();
    await sleep(2700);                                  // .. and then says nothing more: still heard after three seconds
    const held = await engineSays();
    await sleep(3700);                                  // .. a page gone quiet for six is let go
    const gone = await engineSays(), n2 = got.length;
    await sleep(400);
    ok("a listener that wants the host to play on leaves it playing; one not heard from for three seconds is kept, for six is let go, and the sending stops",
      spk.listen === 1 && spk.quiet === 0 && held.listen === 1 && gone.listen === 0 && gone.quiet === 0 && got.length === n2, "playing on too: quiet " + spk.quiet + "; after three seconds of silence from the page: " + held.listen + " listening; after six: " + gone.listen + " listening, " + (got.length - n2) + " pieces more");
    C.port.onmessage = was;
  }
  {   // each launch of the host says which it is: a page that was listening knows a relaunch from a link lost for a moment (213)
    const runOf = async () => {
      const h = spawn(join(web, "../build/tools/fd-host"), ["--port", String(PORT + 1), "--www", web, "--seconds", "10"], { stdio: "ignore" });
      const hello = () => new Promise((r) => { const ws = new WebSocket("ws://127.0.0.1:" + (PORT + 1) + "/ws"); ws.binaryType = "arraybuffer";
        ws.onerror = () => r(0); ws.onmessage = (e) => { const b = new Uint8Array(e.data); if (b[0] === 129) { r(JSON.parse(new TextDecoder().decode(b.subarray(1))).run); ws.close(); } }; });
      let one = 0;
      for (let i = 0; i < 40 && !one; i++) { await sleep(100); one = await hello(); }
      const two = await hello();
      h.kill("SIGTERM"); await new Promise((r) => h.on("exit", r));
      return [one, two];
    };
    const a = await runOf(), b = await runOf();
    ok("a link lost and found again finds the same launch, and a relaunch another", a[0] > 0 && a[0] === a[1] && b[0] > 0 && b[0] === b[1] && a[0] !== b[0], a + " then " + b);
  }
  // ---- a sample's outline, the whole of it or a stretch a page has drawn in close (docs/M0-AUDIT.md 69)
  {
    C.send("w_new");
    await sleep(600);
    C.port.postMessage({ sel: { t: 0, c: 0 } });        // pad 1 of a new kit: a kick, loud at its start and dying away
    await sleep(300);
    const whole = [...C.tele.wave.slice(4)];
    C.port.postMessage({ sel: { t: 0, c: 0, wa: 0.5, wb: 0.75 } });
    const got = await until(() => C.tele.wave[4] < whole[0] * 0.8, 3000), part = [...C.tele.wave.slice(4)];
    C.port.postMessage({ sel: { t: 0, c: 0 } });
    const back = await until(() => C.tele.wave[4] === whole[0], 3000);
    ok("a page is sent the outline of the stretch of a sample it asks for, and the whole again when it asks for none",
      got && back && Math.abs(part[0] - whole[64]) <= Math.max(6, whole[64] * 0.25) && C.tele.wave.slice(0, 4).join() === new Uint8Array(new Uint32Array([frames(C)]).buffer).join(),
      "the whole begins at " + whole[0] + " of 255 and is " + whole[64] + " at its middle; the stretch from its middle begins at " + part[0]);
  }
  C.close();
  // ---- who may give orders, and a project deleted for good (docs/M0-AUDIT.md 569): a socket asked for by a page of somewhere else is not opened; this
  // host's own page, one of this computer and a program that names none are. PROJ_FORGET (4) deletes nothing; 132 after it, from the same page, does
  {
    const h = spawn(join(web, "../build/tools/fd-host"), ["--port", String(PORT + 1), "--www", web, "--seconds", "20", "--projects"], { stdio: "ignore" });
    const open = (origin, hostName = "127.0.0.1:" + (PORT + 1)) => new Promise((r) => {
      const so = connect(PORT + 1, "127.0.0.1"); let got = "";
      so.on("error", () => r("no answer")); so.on("data", (d) => { got += d.toString("latin1"); if (got.includes("\r\n")) { so.destroy(); r(got.slice(9, 12)); } });
      so.on("connect", () => so.write("GET /ws HTTP/1.1\r\nHost: " + hostName + "\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Version: 13\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\n" + (origin ? "Origin: " + origin + "\r\n" : "") + "\r\n"));
    });
    let up = "";
    for (let i = 0; i < 80 && up !== "101"; i++) { up = await open(""); if (up !== "101") await sleep(100); }      // (one at a time: the host has a few places)
    {   // every place taken by connections that say nothing: the quietest gives way to a page (docs/M0-AUDIT.md 599)
      const idle = Array.from({ length: 14 }, () => { const so = connect(PORT + 1, "127.0.0.1"); so.on("error", () => {}); return so; }); await sleep(1600);
      const got = await open(""); ok("fourteen connections that say nothing do not shut a page out", got === "101", "answered " + got); for (const so of idle) so.destroy(); await sleep(100);
    }
    {   // a large upload from somewhere else is refused at its headers, its body not waited for
      const t0 = Date.now(), got = await new Promise((r) => { const so = connect(PORT + 1, "127.0.0.1"); let g = ""; so.on("error", () => r(g)); so.on("close", () => r(g)); so.on("data", (d) => { g += d.toString("latin1"); }); so.on("connect", () => so.write("POST /libput/0/X.wav HTTP/1.1\r\nHost: 127.0.0.1:" + (PORT + 1) + "\r\nOrigin: http://evil.example\r\nContent-Length: 60000000\r\n\r\nRIFF")); setTimeout(() => { so.destroy(); r(g); }, 3000); });
      ok("an upload from a page of somewhere else is refused before its body comes", got.slice(9, 12) === "403" && Date.now() - t0 < 2000, got.slice(0, 22) + ", after " + (Date.now() - t0) + " ms");
    }
    {   // the name the page was asked for by (docs/M0-AUDIT.md 597): one a page elsewhere can have pointed at this host is turned away, though the page's own name is the same
      const P1 = ":" + (PORT + 1), ask = (hostName) => new Promise((r) => { const so = connect(PORT + 1, "127.0.0.1"); let got = ""; so.on("error", () => r("")); so.on("data", (d) => { got += d.toString("latin1"); if (got.includes("\r\n")) { so.destroy(); r(got.slice(9, 12)); } }); so.on("connect", () => so.write("GET /lib/0 HTTP/1.1\r\nHost: " + hostName + "\r\n\r\n")); });
      const bad = [], good = [];
      for (const h of ["evil.example" + P1, "move.local.evil.example" + P1, "10.0.0.5.evil.example", "notlocal"+ ".com" + P1]) { bad.push(await open("http://" + h, h)); bad.push(await ask(h)); await sleep(20); }
      for (const h of ["127.0.0.1" + P1, "move.local" + P1, "MOVE.LOCAL" + P1, "10.0.0.148" + P1, "[::1]" + P1, "move" + P1, "move.lan", "move.home.arpa" + P1, "move.local." + P1]) { good.push(await open("http://" + h, h)); await sleep(20); }
      ok("a name that can be pointed at this host from outside is not answered, the socket or a file; the Move's own names and numbers are", bad.every((q) => q === "403") && good.every((q) => q === "101"), "turned away: " + bad.join(" ") + "; let in: " + good.join(" "));
    }
    const far = [await open("http://example.com"), await open("https://example.com"), await open("null"), await open("http://move.local.example.com", "move.local:7730"), await open("http://move.local:80", "move.local:7730"), await open("http://localhost.example.com")];
    const own = [await open(""), await open("http://move.local:7730", "move.local:7730"), await open("https://move.local", "move.local"), await open("http://localhost:7731", "move.local:7730"), await open("http://127.0.0.1:5000", "move.local:7730")];
    ok("the socket is opened for this host's page, this computer's and a program, and for no other page", far.every((q) => q === "403") && own.every((q) => q === "101"), "others: " + far.join(" ") + "; its own: " + own.join(" "));
    const page = () => new Promise((r) => { const ws = new WebSocket("ws://127.0.0.1:" + (PORT + 1) + "/ws"), q = { ws, got: [] }; ws.binaryType = "arraybuffer"; ws.onopen = () => r(q);
      ws.onmessage = ({ data }) => { const b = typeof data === "string" ? [] : new Uint8Array(data); if (b[0] === 139) q.got.push(JSON.parse(utf8.decode(b.subarray(1)))); }; });
    const A = await page(), B = await page();
    const ask = async (q, what, name) => { const n = q.got.length; q.ws.send(new Uint8Array([10, what, ...new TextEncoder().encode(name)])); await until(() => q.got.length > n, 3000); return q.got[q.got.length - 1] || {}; };
    const l0 = await ask(A, 5, ""), gone = l0.list.find((q) => q !== l0.open), other = l0.list.find((q) => q !== l0.open && q !== gone) || l0.open;
    const one = await ask(A, 4, gone), bB = await ask(B, 132, gone), wrong = await ask(A, 132, other), kept = wrong.list.includes(gone) && wrong.list.includes(other) && one.list.length === l0.list.length;
    const two = await ask(A, 132, gone), lost = await ask(A, 4, gone), done = await ask(A, 132, gone), again = await ask(A, 132, gone);
    ok("a project is deleted only by two messages of one page, the second naming it again", kept && one.took === 2 && bB.took === 3 && wrong.took === 3 && two.took === 3 && two.list.includes(gone) && lost.took === 2 && done.took === 1 && !done.list.includes(gone) && again.took === 3,
      "took " + [one, bB, wrong, two, lost, done, again].map((q) => q.took).join(" ") + "; " + l0.list.length + " projects, then " + (done.list || []).length);
    A.ws.close(); B.ws.close(); h.kill();
  }
  // ---- the epoch (refactor phase 1, docs/M0-AUDIT.md 489, 491): one page opens a project while another is connected; the other is sent the whole
  // project with a higher epoch. Read from the wire itself: the hello's "epoch", and 130's revision, epoch, then the text from byte 8. The page that
  // asked is answered by 142, its seq and code 0; the other is not
  {
    const raw = () => {
      const r = { ws: new WebSocket("ws://127.0.0.1:" + PORT + "/ws"), hello: null, snaps: [], answers: [], peaks: [] };
      r.ws.binaryType = "arraybuffer";
      r.ws.onmessage = ({ data }) => {
        if (typeof data === "string") return;
        const b = new Uint8Array(data), dv = new DataView(data);
        if (b[0] === 129) r.hello = JSON.parse(utf8.decode(b.subarray(1)));
        if (b[0] === 130) r.snaps.push({ rev: dv.getUint32(1, true), epoch: dv.getUint32(5, true), text: utf8.decode(b.subarray(9, 9 + 16)) });
        if (b[0] === 143) r.peaks.push({ t: b[1], c: b[2], frames: dv.getUint32(5, true), pk: [...b.subarray(9, 137)] });
        if (b[0] === 142) r.answers.push({ seq: dv.getUint32(1, true), code: dv.getUint16(5, true), result: dv.getInt32(7, true), rev: dv.getUint32(11, true), words: utf8.decode(b.subarray(15)) });
      };
      return r;
    };
    const PA = raw(), PB = raw();
    const up = await until(() => PA.hello && PB.hello && PA.snaps.length && PB.snaps.length, 4000), e0 = PB.hello ? PB.hello.epoch : -1;
    const rec = new Uint8Array(33), k = new DataView(rec.buffer);
    rec[0] = 1;                                             // a command: PROJECT_NEW (22), seq 4242, every place -1
    k.setUint16(1, 22, true), k.setUint16(3, 1, true), k.setUint32(5, 4242, true);
    for (let i = 0; i < 4; i++) k.setInt16(9 + i * 2, -1, true);
    PA.ws.send(rec);
    const came = await until(() => PB.snaps.some((s) => s.epoch > e0) && PA.answers.length, 4000);
    const s = PB.snaps.find((q) => q.epoch > e0) || {}, a = PA.answers[0] || {};
    ok("a project made new by one page reaches another whole, with a higher epoch; the page that asked is answered by its seq",
      up && PB.hello.proto === 4 && e0 >= 1 && PB.snaps[0].epoch === e0 && came && s.text.startsWith("{") && a.seq === 4242 && a.code === 0 && a.words === "" && !PB.answers.length,
      "proto " + (PB.hello && PB.hello.proto) + "; epoch " + e0 + " then " + s.epoch + "; the answer: seq " + a.seq + ", code " + a.code + ", rev " + a.rev + "; the other page's answers " + PB.answers.length);
    { // ---- a command meant for the project before (605): a page that said (13) which project it was sent, and has not been sent the new one yet. (These pages
      // are read off the wire: each says 13 when the check does, so the moment between lasts as long as it is wanted)
      const cmdTo = (p, op, seq, f = {}) => { const b = new Uint8Array(33), v = new DataView(b.buffer); b[0] = 1; v.setUint16(1, op, true); v.setUint16(3, 1, true); v.setUint32(5, seq, true);
        ["t", "c", "dv", "pad"].forEach((q, i) => v.setInt16(9 + i * 2, f[q] ?? -1, true)); v.setInt32(17, f.a || 0, true); v.setInt32(21, f.b || 0, true); v.setInt32(25, f.d || 0, true); v.setFloat32(29, f.v || 0, true); p.ws.send(b); };
      const say = (p, e) => { const b = new Uint8Array(5); b[0] = 13; new DataView(b.buffer).setUint32(1, e, true); p.ws.send(b); }, ans = (p, seq) => p.answers.find((q) => q.seq === seq);
      const ops = opsFrom(PB.hello.cmds), NEW = ops.PROJECT_NEW, MUTE = ops.TRACK_MUTE, e1 = PB.snaps[PB.snaps.length - 1].epoch;
      say(PA, e1); say(PB, e1); cmdTo(PB, MUTE, 1, { t: 2, a: 1 }); await until(() => ans(PB, 1));
      cmdTo(PA, NEW, 2); cmdTo(PA, MUTE, 3, { t: 1, a: 1 });      // (the page that made it goes on in it at once)
      await until(() => ans(PA, 3));
      cmdTo(PB, MUTE, 4, { t: 2, a: 1 }); cmdTo(PB, NEW, 5); cmdTo(PB, ops.PAD, 6, { t: 0, a: 60, b: 0 });      // (an edit, a project made new, a note's end)
      await until(() => ans(PB, 6));
      const snapE = PB.snaps[PB.snaps.length - 1].epoch; say(PB, e1 + 1); cmdTo(PB, MUTE, 7, { t: 3, a: 1 }); await until(() => ans(PB, 7));
      // (the server's copy follows a tick after the answers: a page that joins now may be sent the one before, so it waits for the copy to catch up, as a page does)
      const C3 = client(), mutes = () => C3.model ? C3.model.tracks.map((t) => t.mute | 0).join("") : "";
      await until(() => mutes() === "01010000", 4000); const m = mutes(); C3.close();
      const no = (q) => !!q && q.code === 9 && /^Another project was opened/.test(q.words);
      ok("an edit meant for the project before is refused once another is open, and so is a project made new over it; a note's end is not; the page that opened it goes on at once, and the other from when it was sent it",
        ans(PB, 1).code === 0 && ans(PA, 2).code === 0 && ans(PA, 3).code === 0 && no(ans(PB, 4)) && no(ans(PB, 5)) && ans(PB, 6).code === 0 && ans(PB, 7).code === 0 && m === "01010000",
        "codes " + [1, 4, 5, 6, 7].map((q) => (ans(PB, q) || {}).code).join(" ") + "; the maker's " + [2, 3].map((q) => (ans(PA, q) || {}).code).join(" ") + "; muted " + m + "; epochs " + e1 + " then " + snapE + "; \"" + (ans(PB, 4) || {}).words + "\"");
    }
    // ---- any audio clip's peaks (docs/M0-AUDIT.md 551): asked for by 12, two bytes a clip, each answered once by 143, to the page that asked
    PA.ws.send(new Uint8Array([12, 3, 0, 3, 1, 0, 0, 9, 0, 3, 200]));      // (the project just made new: no audio track. Track 10 and clip 201 are none: passed over)
    const none = await until(() => PA.peaks.length >= 3, 4000);
    ok("a clip with no sound is answered with no frames, one that is no clip with nothing", none && PA.peaks.length === 3 && PA.peaks.every((p) => p.frames === 0 && p.pk.every((v) => v === 0)) && PB.peaks.length === 0,
      PA.peaks.map((p) => p.t + ":" + p.c + " " + p.frames).join(", "));
    const C2 = client();
    await until(() => C2.model && C2.tele);
    const m0 = C2.tele ? C2.tele.state[178] >> 18 & 63 : -1;      // (track 4's six bits, the last of the first number)
    C2.send("w_tracktype", 3, 3); C2.send("w_sample", 3, 0, Float32Array.from({ length: 64000 }, (_, i) => Math.sin(i * 0.3) * (i < 32000 ? 0.25 : 0.75)), "HALVES");
    C2.send("w_audioclip", 3, 2, 0, 0, 0);
    await until(() => C2.model && C2.model.tracks[3].type === 3 && C2.model.tracks[3].clips.some((q) => q.i === 2 && q.au), 4000);
    const moved = await until(() => (C2.tele.state[178] >> 18 & 63) !== m0, 2000), m1 = C2.tele.state[178] >> 18 & 63;
    await sleep(200);
    const still = (C2.tele.state[178] >> 18 & 63) === m1 && (C2.tele.state[178] & 0x3ffff) === 0;
    PA.peaks.length = 0;
    PA.ws.send(new Uint8Array([12, 3, 2]));
    const got = await until(() => PA.peaks.length >= 1, 4000), p = PA.peaks[0] || { pk: [] };
    ok("an audio clip's 128 peaks, for any clip a page names", got && p.t === 3 && p.c === 2 && p.frames === 64000 && Math.abs(p.pk[10] - 64) <= 3 && Math.abs(p.pk[100] - 191) <= 3,
      "track " + p.t + " clip " + p.c + ", " + p.frames + " frames, " + p.pk[10] + " early and " + p.pk[100] + " late");
    C2.port.postMessage({ peaks: [[3, 2], [3, 1]] });      // (the page's own asking, js/remote.js: 561)
    const own = await until(() => (C2.peaks || []).length >= 2, 4000), p2 = (C2.peaks || []).find((q) => q.c === 2) || { w: [] }, p1 = (C2.peaks || []).find((q) => q.c === 1) || {};
    ok("the page's own client asks for clips' peaks and is given them as the browser's engine gives them", own && p2.t === 3 && p2.n === 64000 && p2.w.length === 128 && [...p2.w].join() === p.pk.join() && p1.n === 0, p2.n + " frames, " + p2.w.length + " peaks");
    ok("what moves says when an audio track's sounds have become others, that track's six bits alone", moved && still, m0 + " then " + m1);
    // a timeline's own clip chosen (16 and up): its sound's length and outline come as a session clip's do (the owner's, docs/M0-AUDIT.md 573)
    C2.send("w_audiolay", 3, -1, 32, 0);
    const laid = await until(() => C2.model.tracks[3].clips.some((q) => q.i === 16 && q.au), 4000);
    C2.port.postMessage({ sel: { t: 3, c: 16 } });
    const seen = await until(() => C2.tele.live[1] > 1 && C2.tele.wave[4 + 100] > 100, 3000);
    ok("a clip of the timeline's own is shown its sound: its length, its outline", laid && seen && Math.abs(C2.tele.live[1] - 64000 / 44100) < 0.01, "length " + C2.tele.live[1].toFixed(3) + " s, outline " + C2.tele.wave[4 + 10] + " and " + C2.tele.wave[4 + 100]);
    // sound recorded onto the timeline over the link (docs/M0-AUDIT.md 593): where it begins is told as it waits and records; its clip is laid, its sound stored
    C2.send("w_play", 0); C2.send("w_bpm", 240); C2.send("w_audiofrom", 3, 3, 0); C2.send("w_arrseek16", 160); await sleep(150);
    C2.send("w_audiorec", 3, -1, 1, 4, 0);
    const recs = await until(() => C2.tele.live[6] === 2, 3000), at8 = C2.tele.live[8]; await sleep(300); C2.send("w_audiorec", 3, -1, 0);
    const tlAt = () => { const it = C2.model.tracks[3].items || [], l = []; for (let i = 0; i + 3 < it.length; i += 4) if (it[i] >= 160) l.push([it[i], it[i + 1], it[i + 2]]); return l; };
    const laid2 = await until(() => tlAt().length === 1 && C2.tele.live[6] === 0, 5000), got2 = tlAt()[0] || [], place2 = ((C2.model.tracks[3].clips.find((q) => q.i === got2[2]) || {}).au || [0])[0] - 1;
    const stored = await until(() => /REC/.test((C2.model.tracks[3].sounds || [])[place2] || ""), 3000);
    ok("sound recorded onto an audio track's timeline over the link: from the playhead, to a bar, its sound named", recs && at8 === -161 && laid2 && got2[0] === 160 && got2[1] % 16 === 0 && got2[1] >= 16 && got2[2] >= 16 && stored,
      "where it begins " + at8 + "; laid at " + got2[0] + " for " + got2[1] + ", clip " + got2[2] + "; its sound " + (C2.model.tracks[3].sounds || [])[place2]);
    C2.send("w_play", 0); C2.send("w_bpm", 120); await sleep(100);
    C2.close();
    PA.ws.close(), PB.ws.close();
  }
  // ---- the arranger's commands of beta 28 (docs/M0-AUDIT.md 720, 721), by the page's own calls, to a page that takes only what changed: its copy is what the host has
  // after each, and after its undo. What moves tells of notes being recorded onto the timeline
  {
    const D = client(); await until(() => D.model && D.tele);
    D.port.onmessage = ((was) => (e) => { if (e.data.answer) D.last = e.data.answer; if (e.data.snapshot) D.whole = (D.whole || 0) + 1; was(e); })(D.port.onmessage);
    D.send("w_new"); await until(() => D.whole); await sleep(150); D.whole = 0;
    const say = async (f, ...a) => { D.last = null; const m = command(f, a, null), { t, c, dv, pad, a: ka, b, d, v } = m.k; D.port.postMessage({ name: m.name, k: { t, c, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 0, id: 7000 }); await until(() => D.last); return D.last || {}; };
    const fileOf = async () => { D.got.length = 0; D.port.postMessage({ save: "file" }); await until(() => D.got.length); return JSON.parse(utf8.decode(D.got[0].project)); };
    const wrong = [], right = async (what) => { const f = await fileOf(); await until(() => canon(f) === canon(D.model), 1000); if (canon(f) !== canon(D.model)) { const keys = Object.keys({ ...f, ...D.model }).filter((k) => canon(f[k] ?? null) !== canon(D.model[k] ?? null)); wrong.push(what + " (" + keys + ")"); } };
    const items = (t) => { const l = (t < 8 ? D.model.tracks[t].items : D.model.stl ? D.model.stl[t - 8].items : []) || [], o = []; for (let i = 0; i + 3 < l.length; i += 4) o.push([l[i], l[i + 1], l[i + 2], l[i + 3]]); return o.sort((a, b) => a[0] - b[0]); };
    const undo = async (again, what) => { await say("w_undo", again); await right(what); if (D.whole) D.whole--; };      // (an undo is told as the whole project)
    const at = (t) => items(t).map((i) => i[0] + "+" + i[1]).join(" ");
    await say("w_toggle", 1, 0, 0, 60);
    await say("w_timeshow", 1); await right("w_timeshow 1"); const s1 = D.model.tsec; await say("w_timeshow", 0); await right("w_timeshow 0"); const s0 = D.model.tsec;
    const a1 = await say("w_arrnew", 1, 16, 32); await right("w_arrnew"); await say("w_arrnew", 9, 0, 16); await right("w_arrnew of a strip");
    await say("w_arrlay", 2, 0, 16, 0); const ln = await say("w_alane", 1, 0, 0, 1);
    const rp = await say("w_arrramp", 1, ln.result, 0, 64, 0, 1, 70); await right("w_arrramp"); await say("w_arrramp", 1, ln.result, 64, 96, null, 0); await right("w_arrramp from what is there");
    ok("TIME, a new empty clip and a ramp, by the page's calls: a page that takes only what changed has them", !wrong.length && s1 === 1 && s0 === undefined && a1.ok && a1.result === 16 && rp.ok && rp.result === 65 && at(1) === "16+32" && at(9) === "0+16" && !D.whole, wrong.join("; ") || "tsec " + s1 + " then " + s0 + "; items " + at(1) + "; points " + rp.result + "; whole projects sent " + (D.whole | 0));
    await say("w_arrloop16", 0, 32);
    const b1 = await say("w_arrbars", 0, 24, 16); await right("w_arrbars with a place"); const g1 = at(1) + " | " + D.model.loop.join(); await undo(0, "its undo"); const g2 = at(1); await undo(1, "its redo");
    const c1 = await say("w_arrbars", 1, 24, 16); await right("w_arrbars cut at a place"); const g3 = at(1) + " | " + D.model.loop.join(); await undo(0, "its undo"); const g4 = at(1) + " | " + D.model.loop.join();
    const b2 = await say("w_arrbars", 0); await right("w_arrbars over the loop");
    ok("bars added at a place: the items and the loop go along; undone; cut at that place, all of it back in its place; undone; and over the loop as before", !wrong.length && b1.ok && g1 === "16+8 40+24 | 0,48" && g2 === "16+32" && c1.ok && g3 === "16+8 24+24 | 0,32" && g4 === g1 && b2.ok && at(1) === "64+8 88+24" && !D.whole,
      wrong.join("; ") || g1 + "; undone " + g2 + "; cut " + g3 + "; undone " + g4 + "; " + at(1) + "; \"" + (c1.words || "") + "\"");
    await say("w_arrloop16", 96, 16);
    await say("w_arrgroup", 3, 0, 0, [[1, 88]]);
    const p1 = await say("w_arrpaste", 64, 0, false); await right("w_arrpaste"); const h1 = at(1) + " | " + at(2) + " | " + D.model.loop.join(); await undo(0, "its undo");
    const p2 = await say("w_arrpaste", 48, 1, true); await right("w_arrpaste all"); const h2 = at(1) + " | " + at(2) + " | " + at(9) + " | " + D.model.loop.join();
    ok("what is held laid with room made for it, on its row, and on every row a row down", !wrong.length && p1.ok && p1.result === 1 && h1 === "64+24 96+8 120+24 | 48+16 | 96,16" && p2.ok && p2.result === 1 && h2 === "96+8 120+24 | 48+24 80+16 | 80+16 | 128,16" && !D.whole, wrong.join("; ") || h1 + "; then " + h2 + "; " + (p1.words || p2.words || ""));
    // notes onto the timeline: waiting for its bar, recording, a bar longer; gone when it ends. The same with a strip chosen, whose own bytes come before it
    const rtl = () => [...D.tele.rtl].join();
    const none = rtl(); D.send("w_arrloop16", 0, 0); D.send("w_bpm", 200); D.send("w_arrseek16", 320); D.send("w_play", 1); await sleep(300);
    D.port.postMessage({ fxw: [], fxt: 10 }); await sleep(150);
    const r1 = await say("w_rectl", 1); await until(() => D.tele.rtl[3] === 1, 1000); const w = rtl(), strip = !!D.tele.snow && !!D.tele.smv;
    await until(() => D.tele.rtl[3] === 2, 3000); const r = rtl(); await until(() => D.tele.rtl[2] === 32, 3000); const r2 = rtl(); await right("a take growing"); D.port.postMessage({ fxw: [], fxt: -1 });
    await sleep(100); const r3 = rtl(); D.send("w_rec", 0); D.send("w_play", 0); const end = await until(() => D.tele.rtl[0] === -1, 2000); await right("w_rectl");
    ok("notes being recorded onto the timeline: the track, where, how long, waiting or recording; with a strip chosen too", r1.ok && none === "-1,0,0,0" && w === "1,336,0,1" && r === "1,336,16,2" && r2 === "1,336,32,2" && r3 === "1,336,32,2" && strip && end && !wrong.length,
      [none, w, r, r2, r3, rtl()].join("; ") + (wrong.length ? "; " + wrong : ""));
    // a host from before sends none: read as nothing being recorded, everything else as it was
    const raw = await new Promise((res) => { const ws = new WebSocket("ws://127.0.0.1:" + PORT + "/ws"); ws.binaryType = "arraybuffer"; ws.onmessage = ({ data }) => { const b = typeof data === "string" ? [] : new Uint8Array(data); if (b[0] === 132) { ws.close(); res(b); } }; });
    const now = D.port.tele(raw), then = D.port.tele(raw.slice(0, raw.length - 16));
    ok("what moves without its last sixteen bytes, as a host from before sends it, is read as it was, nothing being recorded", now.rtl.length === 4 && [...then.rtl].join() === "-1,0,0,0" && now.state.join() === then.state.join() && Object.keys(then.fxv).length === 0 && then.snow === null && now.snow === null, raw.length + " bytes");
    D.close();
  }
  // ---- sounds of every length a page sends (docs/M0-AUDIT.md 725): four minutes of two channels is taken whole; longer is refused in words, and the link stays
  {
    const E = client(); await until(() => E.model && E.tele);
    E.port.onmessage = ((was) => (e) => { if (e.data.answer) (E.ans = E.ans || []).push(e.data.answer); was(e); })(E.port.onmessage);
    E.send("w_tracktype", 6, 3); await until(() => E.model.tracks[6].type === 3);
    const send = async (frames, ch, name) => { const n = (E.ans || []).length, x = new Float32Array(frames * ch); for (let i = 0; i < x.length; i += 997) x[i] = 0.25;
      E.send("w_sample", 6, 2, x, name, ch); await until(() => (E.ans || []).length > n, 30000); return (E.ans || [])[n] || { words: "no answer" }; };
    const t0 = Date.now(), old = await send(3400000, 2, "OVER24"), took = Date.now() - t0;      // (27 MB, over the old 24)
    const four = await send(44100 * 240, 2, "FOUR"), path = await until(() => /FOUR/.test((E.model.tracks[6].sounds || [])[2] || ""), 5000) ? E.model.tracks[6].sounds[2] : String((E.model.tracks[6].sounds || [])[2]);
    const over = await send(44100 * 240 + 100000, 2, "OVER");
    E.send("w_rename", 6, "STILL"); const still = await until(() => E.model.tracks[6].name === "STILL", 5000);
    ok("a sound over 24 MB and one of four minutes in two channels (85 MB) reach the host whole; one longer is refused in words, and the link stays", old.ok && four.ok && /FOUR/.test(path) && !over.ok && /too long to send at once/.test(over.words) && still && alive,
      "27 MB in " + took + " ms: " + (old.ok ? "taken" : old.words) + "; 85 MB: " + (four.ok ? "taken, " + path : four.words) + "; longer: \"" + over.words + "\"; the link " + (still ? "stays" : "IS GONE"));
    E.close();
  }
  // ---- what any program on the network can send (docs/M0-AUDIT.md 723): each of these once killed the host, froze its sound or was misread. A host of its own, which keeps projects
  {
    const h = spawn(join(web, "../build/tools/fd-host"), ["--port", String(PORT + 1), "--www", web, "--seconds", "60", "--projects"], { stdio: "ignore" }); let up = true; h.on("exit", () => { up = false; });
    const raw = () => new Promise((r) => { const ws = new WebSocket("ws://127.0.0.1:" + (PORT + 1) + "/ws"), q = { ws, got: [], ans: [], ops: null, sent: 0, tele: null }; ws.binaryType = "arraybuffer"; ws.onerror = () => r(null); ws.onopen = () => r(q);
      ws.onmessage = ({ data }) => { const b = typeof data === "string" ? [] : new Uint8Array(data), v = typeof data === "string" ? null : new DataView(data); if (b[0] === 129) q.ops = opsFrom(JSON.parse(utf8.decode(b.subarray(1))).cmds); if (b[0] === 139) q.got.push(JSON.parse(utf8.decode(b.subarray(1)))); if (b[0] === 132) q.tele = b;
        if (b[0] === 130) q.model = JSON.parse(utf8.decode(b.subarray(9))); if (b[0] === 131 && q.model) applyDelta(q.model, JSON.parse(utf8.decode(b.subarray(1)))); if (b[0] === 142) q.ans.push({ seq: v.getUint32(1, true), code: v.getUint16(5, true), result: v.getInt32(7, true), words: utf8.decode(b.subarray(15)) }); }; });
    let Q = null; for (let i = 0; i < 60 && !Q; i++) { await sleep(100); Q = await raw(); }
    await until(() => Q.ops && Q.model && Q.tele);
    const lives = async () => { await sleep(120); return up && (await fetch("http://127.0.0.1:" + (PORT + 1) + "/engine").then((r) => r.ok, () => false)); };
    const cmd = async (name, f = {}, blob = []) => { const b = new Uint8Array(33 + blob.length), v = new DataView(b.buffer), seq = ++Q.sent; b[0] = 1; v.setUint16(1, Q.ops[name] ?? 999, true); v.setUint16(3, 1, true); v.setUint32(5, seq, true); ["t", "c", "dv", "pad"].forEach((q, i) => v.setInt16(9 + 2 * i, f[q] ?? -1, true));
      v.setInt32(17, f.a ?? 0, true); v.setInt32(21, f.b ?? 0, true); v.setInt32(25, f.d ?? 0, true); v.setFloat32(29, f.v ?? 0, true); b.set(blob, 33); Q.ws.send(b); await until(() => Q.ans.some((a) => a.seq === seq), 3000); return Q.ans.find((a) => a.seq === seq) || { code: -1, words: "NO ANSWER" }; };
    const list = async (...m) => { const n = Q.got.length; Q.ws.send(new Uint8Array(m)); await until(() => Q.got.length > n, 2000); return Q.got.length > n ? Q.got[Q.got.length - 1] : {}; };
    const l9 = await list(9), l0 = await list(10, 0), l1 = await list(10), l2 = await list(10, 0, 65, 66), odd = await list(10, 77, 65), long = await list(10, 4, ...Array(300).fill(65));
    ok("message 10 that asks for nothing is answered with the list, as 9 is; an ask there is none of, a name with no end and one of 300 letters do no harm", await lives() && [l9, l0, l1, l2].every((l) => l.list && l.list.join() === "DEMO,NIGHT_DRIVE" && l.took === undefined) && odd.list && long.took === 2, "alive " + up + "; " + [l9, l0, l1, l2].map((l) => (l.list || []).length).join(" ") + "; took " + odd.took + " " + long.took);
    { // the strip after the pictures asked for: where the message says it is, and only one there is
      const pics = (count, sent, strip) => { const b = [8, count]; for (let i = 0; i < sent; i++) b.push(0, 0, 0, 0, 0, 0); if (strip !== undefined) b.push(strip & 255); return new Uint8Array(b); };
      const size = async (m) => { Q.ws.send(m); Q.tele = null; await sleep(150); await until(() => Q.tele); return Q.tele.length; };
      const plain = await size(pics(0, 0)), strip = await size(pics(0, 0, 10)), eight = await size(pics(8, 8, 10)), none = await size(pics(0, 0, 100)), neg = await size(pics(0, 0, -128)), cut = await size(pics(255, 1));
      ok("a strip is read after all the pictures the message says it asks for, and one there is none of is none", await lives() && strip === plain + 1192 && eight === strip + 48 && none === plain && neg === plain && cut === plain + 8, [plain, strip, eight, none, neg, cut].join(" "));
    }
    { // numbers no command can have
      const no = (a) => a.code === 1 && a.words === "That is no number for this", bake = { t: 1, c: 0, a: 0x7fffffff };
      const n1 = await cmd("PARAM_SET", { t: 1, dv: 3, a: 0, b: -1, v: NaN }), n2 = await cmd("MASTER", { v: Infinity }), n3 = await cmd("BAKE", bake), n4 = await cmd("ARR_SEEK", { a: -0x80000000 }), n5 = await cmd("BAKE", { ...bake, a: 0x7ffffff }), fine = await cmd("MASTER", { v: 0.5 }), what = await cmd("nothing", {}), far = await cmd("TRACK_MUTE", { t: 32767, a: 1 });
      const bad = new Uint8Array(24 + 4000), bv = new DataView(bad.buffer); for (let i = 0; i < 1000; i++) bv.setFloat32(24 + 4 * i, i % 3 ? NaN : 1e38, true);
      const smp = await cmd("PAD_SAMPLE", { t: 0, a: 0 }, bad); await cmd("PAD", { t: 0, a: 36, b: 120 }); await sleep(250); await cmd("PAD", { t: 0, a: 36, b: 0 }); await sleep(150);
      const st = new Float32Array(Q.tele.slice(4, 4 + 212 * 4).buffer), m = [...st];
      ok("a value that is no number, or a count past all sense, is refused, and the sound goes on; a sound full of such numbers is taken without them", await lives() && [n1, n2, n3, n4].every(no) && n5.code === 1 && /1 to 16 bars/.test(n5.words) && fine.code === 0 && what.code !== 0 && far.code !== 0 && smp.code === 0 && m.every(Number.isFinite),
        [n1, n2, n3, n4, n5, fine, what, far, smp].map((a) => a.code).join(" ") + "; \"" + n1.words + "\"; the meters " + (m.every(Number.isFinite) ? "are numbers" : "ARE NOT"));
    }
    { // a list longer than two hundred bytes: 60 items at once, 40 notes at once
      await cmd("PROJECT_NEW", { a: 0 }).catch(() => {}); await sleep(200); await cmd("NOTE_TOGGLE", { t: 1, c: 0, a: 0, b: 60 });
      for (let i = 0; i < 60; i++) await cmd("ARR_LAY", { t: 1, a: 16 * i, b: 16, d: 0 });
      const names = []; for (let i = 0; i < 60; i++) names.push(1, 16 * i & 255, 16 * i >> 8, 0, 0);
      const hold = await cmd("ARR_GROUP", { a: 3 }, names), take = await cmd("ARR_GROUP", { a: 2 }, names), lay = await cmd("ARR_GROUP", { a: 6, b: 32, v: 1 });
      const notes = []; for (let i = 0; i < 40; i++) notes.push(16 + i, 0, 62, 100, 24, 0, 0, 0, 0);
      const put = await cmd("NOTE_GROUP", { t: 1, c: 0, a: 3 }, notes);
      ok("sixty items and forty notes at once, over the link, are all taken", hold.result === 60 && take.result === 60 && lay.result === 60 && put.result === 40, [hold, take, lay, put].map((a) => a.result + (a.words ? " (" + a.words + ")" : "")).join(", "));
    }
    { // anything at all, by chance: every kind of message, any length, any bytes; then the host is as it should be
      let s = 723; const rnd = (n) => { s = (Math.imul(s, 1664525) + 1013904223) >>> 0; return (s >>> 8) % n; };
      for (let i = 0; i < 3000; i++) { const k = [0, 1, 2, 3, 4, 5, 6, 8, 9, 10, 11, 12, 13, 99][rnd(14)], b = new Uint8Array(1 + (rnd(3) ? rnd(14) : rnd(300))); for (let q = 1; q < b.length; q++) b[q] = rnd(3) ? rnd(12) : rnd(256); b[0] = k; if (Q.ws.readyState === 1) Q.ws.send(b); if (i % 50 === 0) await sleep(5); }
      const R2 = await raw(); const well = R2 && await until(() => R2.model && R2.tele, 5000);
      ok("three thousand messages of any kind, length and bytes leave the host as it was: another page is let in and sent the project", await lives() && well && R2.model.tracks.length === 8);
      if (R2) R2.ws.close();
    }
    Q.ws.close(); h.kill("SIGKILL");
  }
} catch (e) { ok("the checks ran to the end", false, String(e && e.stack || e)); }
async function findEngineAt() { const r = await fetch(base + "/engine"); return (await r.json()).host; }
void findEngine;
host.kill("SIGTERM");
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
