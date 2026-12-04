// SPDX-License-Identifier: MPL-2.0
// Tests the engine the page runs (web/fd.wasm) by the commands the page sends, built by the page's own table
// (js/cmds.js): node web/test.mjs, or
// make web-test. No browser and no sound: each test plays into memory and looks at what came out.
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { CALLS, command, sender } from "./js/cmds.js";
import { applyDelta, canon, fromSnapshot } from "./js/model.js";
import { clipOf, derive, state as stateOf } from "./js/view.js";
import { catalogFrom, find, locksOf, params, soundName, words } from "./js/devices.js";
import { describe, openDevice, startEngine } from "./js/extdev.js";
import { kitOf, libraryFrom, libraryZip, merge, presetInfo, presetOf } from "./js/library.js";
import { wavFloat, wavRead } from "./js/bundle.js";

const wasm = new WebAssembly.Module(readFileSync(join(dirname(fileURLToPath(import.meta.url)), "fd.wasm")));
const BAR = 689;                                        // blocks of 128 in a bar at 120 beats a minute, near enough
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
function engine() {
  const x = { ...startEngine(wasm).x };                 // a copy: the module's own list of calls cannot be added to
  const tx = sender(x), lock = { c: 0, step: -1 };
  x.last = null;                                        // the reply to the newest command: { ok, result, rev, err }
  x.byId = false;                                       // true: a device is named by its instance id, as the page names it; false: by its place, as an older sender did
  x.pad = 0;                                            // the kit pad the sender has chosen
  x.str = (p) => { const u = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]); return s; };
  x.model = () => JSON.parse(x.text());
  x.dev = (t, dv) => { const T = x.model().tracks[t], L = T.devices, slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv];
    return dv === 12 ? find(L, "strip", x.pad) : dv === 2 ? (T.type === 2 ? find(L, "pad", x.pad) : find(L, "src")) : dv === 3 ? find(L, "mix") : slot !== undefined ? find(L, "ins", slot) : dv >= 6 && dv <= 9 ? find(x.model().devices, "fx", dv - 6) : null; };
  const inst = (t, dv) => { const d = x.byId ? x.dev(t, dv) : null; return d ? d.id : 0; };
  for (const name of Object.keys(CALLS))                // x.w_toggle(...) and the rest: each a command, as the page sends it
    x[name] = (...a) => { const m = command(name, a, { lock, inst }); if (!m) return 0; x.last = tx(m.name, m.k, m.blob); return name === "w_load" ? +x.last.ok : x.last.result; };
  x.w_lockstep = (c, step) => { lock.c = c; lock.step = step; };       // the page's own knowledge: the step rides in each command
  x.state = () => new Float32Array(x.memory.buffer, x.w_state(), 176);
  x.track = (t, i) => x.state()[16 + t * 20 + i];
  x.play = (blocks, each) => {                          // returns { peak, rms, hot: the share of samples at the ceiling, nan }
    let peak = 0, sum = 0, hot = 0, nan = 0, n = 0;
    for (let b = 0; b < blocks; b++) {
      const f = new Float32Array(x.memory.buffer, x.w_render(128), 256);
      for (let i = 0; i < 256; i++, n++) { const v = f[i]; if (!(v === v)) nan++; const a = Math.abs(v); if (a > peak) peak = a; if (a > 0.95) hot++; sum += v * v; }
      if (each) each(b, f);
    }
    return { peak, rms: Math.sqrt(sum / n), hot: hot / n, nan };
  };
  x.text = () => Buffer.from(new Uint8Array(x.memory.buffer, x.w_save(), x.w_savelen())).toString("latin1");
  x.cat = catalogFrom(x.str(x.w_catalog()));
  x.view = (t, c) => derive(JSON.parse(x.text()), t, c, null);      // a clip and the project's lists as the page sees them: from the project's text (js/view.js)
  x.load = (s) => x.w_load(new Uint8Array(Buffer.from(s, "latin1")));
  x.notes = (t, c) => { const a = x.view(t, c).roll, n = a[2] | a[3] << 8, o = []; for (let i = 0; i < n; i++) o.push({ s: a[4 + i * 4], p: a[5 + i * 4], v: a[6 + i * 4], l: a[7 + i * 4] }); return o; };
  x.solo = (t) => { for (let k = 0; k < 8; k++) x.w_mute(k, k === t ? 0 : 1); };
  return x;
}

{ // the module needs nothing from outside: the audio thread gives it nothing
  const takes = WebAssembly.Module.imports(wasm).map((i) => i.module + "." + i.name).sort().join(" ");
  ok("the module takes nothing from outside but the six calls for devices from outside", takes === "env.fd_ext_free env.fd_ext_fx env.fd_ext_meter env.fd_ext_new env.fd_ext_note env.fd_ext_render", takes);
}
{ // the demo plays, stays in range and leaves headroom
  const x = engine();
  x.w_scene(1);
  const r = x.play(BAR * 4);
  ok("the demo's second scene sounds", r.peak > 0.2 && r.nan === 0, "peak " + r.peak.toFixed(3) + " rms " + r.rms.toFixed(3));
  ok("the demo leaves headroom", r.hot < 0.002, (r.hot * 100).toFixed(3) + " percent of samples at the ceiling");
}
{ // every synth preset, every drum sound and every effect makes sound and no nonsense
  const x = engine();
  let quiet = [], bad = 0;
  x.solo(1);
  for (const [e, n] of [[0, 4], [1, 5], [2, 5]]) for (let p = 0; p < n; p++) {
    x.w_engine(1, e, p); x.w_pad(1, 48, 100);            // a held note: a pad's slow attack needs the time
    const r = x.play(300); bad += r.nan; if (r.peak < 0.01) quiet.push("engine " + e + " preset " + p);
    x.w_pad(1, 48, 0); x.play(60);
  }
  x.solo(4);
  for (let d = 0; d < 8; d++) { x.w_padsrc(4, 0, 1, d); x.w_pad(4, 36, 110); const r = x.play(120); x.w_pad(4, 36, 0); bad += r.nan; if (r.peak < 0.01) quiet.push("drum " + d); }
  x.solo(1); x.w_engine(1, 0, 0);
  for (let k = 1; k <= 5; k++) { x.w_insert(1, 0, k); x.w_launch(1, 0); const r = x.play(300); bad += r.nan; if (r.peak < 0.01) quiet.push("effect " + k); x.w_stopall(); x.play(40); }
  ok("every preset, drum and effect sounds", quiet.length === 0 && bad === 0, quiet.join(", ") + (bad ? " NaN " + bad : ""));
}
{ // the chain of effects: add, order, move, take out, power
  const x = engine(), ins = () => [10, 11, 12, 13].map((i) => x.track(2, i)).join("");
  x.w_insert(2, 0, 0);                                   // the demo's keys have a chorus: out, for an empty chain to begin with
  x.w_insadd(2, -1, 1); x.w_insadd(2, -1, 2); x.w_insadd(2, 0, 3);
  ok("effects land where they are put", ins() === "3120", ins());
  x.w_insmove(2, 0, 2);
  ok("an effect moves along the chain", ins() === "1230", ins());
  x.w_insert(2, 1, 0);
  ok("taking one out closes the gap", ins() === "1300", ins());
  for (let k = 0; k < 6; k++) x.w_insadd(2, -1, 4);
  ok("a track holds four effects", ins() === "1344", ins());
  x.solo(2); x.w_launch(2, 0);
  const on = x.play(400).rms;
  x.w_power(2, 1, 0);
  const off = x.play(400).rms;
  ok("an instrument switched off is silent", on > 0.005 && off < on * 0.05, on.toFixed(4) + " then " + off.toFixed(5));
}
{ // the arrangement follows its bars and its loop
  const x = engine(), seen = [];
  x.w_arrmode(1); x.w_play(1);
  let last = -1;
  x.play(BAR * 10, () => { const s = x.state(); if (s[9] !== last) { last = s[9]; seen.push(s[9] + ":" + [0, 1, 2].map((t) => x.track(t, 1)).join("")); } });
  ok("the arrangement plays bar by bar and loops", seen.slice(0, 9).join(" ") === "0:0-1-1 1:0-1-1 2:000 3:000 4:111 5:111 6:111 7:111 4:111", seen.join(" "));
  x.w_arrseek(9); x.play(20);
  ok("the playhead moves on request", x.state()[9] === 9 && x.track(0, 1) === 2);
}
{ // a kit's lanes: their own length, rate and direction; hits spread evenly
  const x = engine(), lane = (l) => new Uint8Array(x.memory.buffer, x.w_lanes(0, 0), 128)[l * 8 + 4] - 1, seen = [[], [], []];
  x.w_lane(0, 0, 0, 0, 5); x.w_lane(0, 0, 0, 3, 2);
  x.w_lane(0, 0, 1, 0, 7); x.w_lane(0, 0, 1, 1, 3);
  x.w_lane(0, 0, 2, 2, 1);
  ok("hits are spread evenly over a lane", x.notes(0, 0).filter((n) => n.p === 36 && n.s < 5).map((n) => n.s).sort().join() === "0,3");
  x.w_launch(0, 0);
  x.play(43 * 16, (b) => { if (b % 43 === 21) for (let l = 0; l < 3; l++) seen[l].push(lane(l)); });
  ok("a lane of five steps goes round on its own", seen[0].slice(0, 11).join("") === "01234012340", seen[0].join(""));
  ok("a lane at half the rate takes twice as long", seen[1].slice(0, 8).join("") === "00112233", seen[1].join(""));
  ok("a lane runs backwards", seen[2].slice(0, 4).join() === "15,14,13,12", seen[2].join());
}
{ // live functions change what is heard and leave the notes alone
  const tone = (setup) => { const x = engine(); x.solo(1); setup(x); x.w_launch(1, 0); let zc = 0, last = 0; const r = x.play(1033, (b, f) => { for (let i = 0; i < 128; i++) { if (last <= 0 && f[i] > 0) zc++; last = f[i]; } }); return { zc, peak: r.peak, notes: JSON.stringify(x.notes(1, 0)) }; };
  const add = (kind, amt) => (x) => { const i = x.w_fn(1, 0, 0, 0, kind); x.w_fn(1, 0, 3, i, amt); };
  const plain = tone(() => {}), up = tone(add(5, 12)), soft = tone(add(6, -60)), off = tone((x) => { const i = x.w_fn(1, 0, 0, 0, 5); x.w_fn(1, 0, 4, i, 0); });
  ok("transpose an octave doubles the pitch", Math.abs(up.zc / plain.zc - 2) < 0.2, plain.zc + " to " + up.zc);
  ok("velocity down is quieter", soft.peak < plain.peak * 0.8);
  ok("a function switched off changes nothing", off.zc === plain.zc && off.peak === plain.peak);
  ok("the notes stay as written", up.notes === plain.notes);
}
{ // the project as a file: out, in, the same; a file that is not a project changes nothing
  const x = engine();
  x.w_lane(0, 0, 0, 0, 5); x.w_fn(1, 0, 0, 0, 2); x.w_insadd(2, -1, 5); x.w_power(2, 2, 0); x.w_key(3, 1); x.w_arrput(3, 2, 4, 0);
  const a = x.text();
  x.w_new();
  ok("a new project is empty", x.notes(0, 0).length === 0 && x.track(2, 10) === 0);
  ok("a saved project opens", x.load(a) === 1);
  ok("it comes back exactly", x.text() === a);
  ok("a file that is not a project is refused", x.load("not a project at all") === 0 && x.text() === a);
}
{ // undo and redo, and a clip copied
  const x = engine(), n = () => x.notes(0, 0).length, n0 = n();
  x.w_mark(0, 0); x.w_toggle(0, 0, 1, 40);
  const n1 = n(); x.w_undo(0); const n2 = n(); x.w_undo(1);
  ok("undo takes a note back and redo returns it", n1 === n0 + 1 && n2 === n0 && n() === n1);
  x.w_clipcopy(0, 0, 0, 5);
  ok("a clip is copied to another slot", JSON.stringify(x.notes(0, 5)) === JSON.stringify(x.notes(0, 0)));
}
{ // the compressor holds a loud sound back; the equaliser at rest changes nothing
  const run = (setup) => { const x = engine(); x.solo(1); setup(x); x.w_launch(1, 0); return x.play(900); };
  const plain = run(() => {}), comp = run((x) => { x.w_insadd(1, -1, 4); x.w_set(1, 4, 0, 0.25); x.w_set(1, 4, 1, 20); x.w_set(1, 4, 3, 0); }), eq = run((x) => x.w_insadd(1, -1, 5));
  ok("the compressor holds a loud sound back", comp.peak < plain.peak * 0.5, plain.peak.toFixed(3) + " to " + comp.peak.toFixed(3));
  ok("the equaliser at rest changes nothing", Math.abs(eq.rms - plain.rms) < 1e-4);
}
{ // the metronome, and the song rendered from its first bar to its last with its tail dying away
  const x = engine();
  x.w_new(); x.w_play(1);
  const quiet = x.play(BAR).peak;
  x.w_metro(1);
  ok("the metronome clicks", quiet === 0 && x.play(BAR).peak > 0.1);
  const y = engine();
  y.w_arrloop(0, 0); y.w_arrseek(0); y.w_arrmode(1); y.w_play(1);
  const song = y.play(BAR * 12);
  y.w_play(0);
  let tail = 0; y.play(1034, (b, f) => { if (b > 980) for (let i = 0; i < 256; i++) tail = Math.max(tail, Math.abs(f[i])); });
  ok("the whole arrangement renders and its tail dies away", song.peak > 0.3 && song.nan === 0 && tail < 1e-3, "peak " + song.peak.toFixed(3) + ", " + (song.hot * 100).toFixed(2) + " percent at the ceiling, tail " + tail.toFixed(5));
}
{ // the session written into the arrangement as it plays
  const x = engine(), items = (t) => { const a = x.view(0, 0).arr; let o = 0, out = []; for (let k = 0; k < 8; k++) { const n = a[o++]; for (let i = 0; i < n; i++, o += 5) if (k === t) out.push((a[o] | a[o + 1] << 8) + "+" + (a[o + 2] | a[o + 3] << 8) + ":" + a[o + 4]); } return out.sort((p, q) => parseInt(p) - parseInt(q)).join(" "); };
  x.w_new(); x.w_toggle(0, 0, 0, 36); x.w_toggle(0, 1, 0, 38);
  x.w_arrrec(1); x.w_launch(0, 0);
  x.play(BAR * 2 + 200);                                // two bars and a little of clip 1
  x.w_launch(0, 1);                                     // clip 2, from the next bar
  x.play(BAR * 2);
  x.w_launch(0, -1);
  x.play(BAR * 2);
  ok("the session is written into the arrangement", items(0) === "0+3:0 3+2:1", items(0));
}
{ // the command layer as a client meets it
  const x = engine(), rev = () => x.w_rev();
  const r0 = rev(), t0 = x.text();
  x.w_toggle(11, 0, 0, 60);
  const bad = x.last;
  x.w_toggle(0, 0, 9999, 60);
  ok("a refused command says why and changes nothing", !bad.ok && /track/i.test(bad.err) && !x.last.ok && /step/i.test(x.last.err) && rev() === r0 && x.text() === t0, bad.err + " / " + x.last.err);
  x.w_play(1); x.w_play(0);
  const r1 = rev();
  x.w_toggle(1, 0, 5, 50);
  ok("the revision rises with a change and not with playing", r1 === r0 && rev() === r0 + 1 && x.last.rev === r0 + 1, r0 + " " + r1 + " " + rev());
  x.w_lockstep(0, 5); x.w_set(1, 2, 8, 0.25); x.w_lockstep(0, -1);       // SY_CUT on step 5: the step rides in the command
  const st = x.view(1, 0).steps, base = x.w_get(1, 2, 8);
  ok("a lock names its clip and step in the command itself", st[4 + 5 * 4 + 3] === 1 && Math.abs(base - 0.25) > 0.01, "locks on step 6: " + st[4 + 5 * 4 + 3] + ", the track's own value " + base.toFixed(2));
  const y = engine();
  y.w_rename(2, "ELECTRIC"); y.w_clipname(2, 1, "LIFT"); y.w_scenename(1, "RISE");
  const names = (z) => z.view(0, 0).cnames.split("\n");
  ok("names travel as a command's blob", names(y)[2].split("|")[1] === "LIFT" && names(y)[8].split("|")[1] === "RISE" && /"ELECTRIC"/.test(y.text()), names(y)[2] + " " + names(y)[8]);
  const pcm = new Float32Array(4000); for (let i = 0; i < pcm.length; i++) pcm[i] = Math.sin(i * 0.2) * 0.8;
  const z = engine();
  z.w_new(); z.w_sample(0, 3, pcm, "TEST TONE"); z.w_toggle(0, 0, 0, 39); z.w_launch(0, 0);
  const heard = z.play(BAR);
  ok("a sound travels as a command's blob and plays", z.last.ok && /page:TEST TONE/.test(z.text()) && heard.peak > 0.05, "peak " + heard.peak.toFixed(3));
}
{ // a client's copy of the project, kept by deltas alone, stays the project
  const x = engine();
  const delta = () => { const p = x.w_delta(); return p ? JSON.parse(Buffer.from(new Uint8Array(x.memory.buffer, p, x.w_deltalen())).toString("latin1")) : null; };
  let seed = 12345;
  const R = (n) => { seed = (seed * 1664525 + 1013904223) >>> 0; return Math.floor(seed / 4294967296 * n); };
  const T = () => R(8), C = () => R(6), S = () => R(20), name = () => ["", "A", "LOW END", "RISER 2", "ELEVENCHARS"][R(5)];
  const pcm = new Float32Array(600).fill(0.25);
  const OPS = {
    toggle: () => x.w_toggle(T(), C(), S(), 36 + R(40)), note: () => x.w_note(T(), C(), S(), R(3) ? 36 + R(40) : -1, R(128), R(9) - 1),
    trig: () => x.w_trig(T(), C(), S(), R(5), R(60) - 5), cliplen: () => x.w_cliplen(T(), C(), 1 + R(64)), clipop: () => x.w_clipop(T(), C(), R(2)),
    clipname: () => x.w_clipname(T(), C(), name()), clipcopy: () => x.w_clipcopy(T(), C(), T(), C()), lane: () => x.w_lane(R(2) ? 0 : 4, C(), R(16), R(5), R(70) - 2),
    fn: () => x.w_fn(T(), C(), R(6), R(6), R(9)), set: () => x.w_set(T(), R(12), R(14), R(2) ? Math.random() : R(9)),
    lock: () => { x.w_lockstep(C(), S()); x.byId = !!R(2); x.pad = R(16); x.w_set(T(), [2, 2, 4, 5, 10][R(5)], R(27), Math.random()); x.byId = false; x.w_lockstep(0, -1); }, unlock: () => { x.w_lockstep(C(), S()); x.w_unlock(T(), R(2) ? R(27) : -1); x.w_lockstep(0, -1); },
    engine: () => x.w_engine(T(), R(3), R(5)), insert: () => x.w_insert(T(), R(5), R(7)), insadd: () => x.w_insadd(T(), R(5) - 1, 1 + R(6)), insmove: () => x.w_insmove(T(), R(4), R(4)),
    power: () => x.w_power(T(), R(6), R(2)), seqtype: () => x.w_seqtype(T(), R(3)), route: () => x.w_route(R(8) * 4 + (R(2) ? 3 : 1), R(4) ? R(8) * 4 + (R(2) ? 2 : 0) : 32, R(3) ? 1 : 0), ret: () => x.w_return(R(2), R(3)), tumble: () => x.w_tumble(T(), C(), R(4), R(2) ? 40 + R(40) : -1, R(100)), tool: () => x.w_tool(T(), C(), R(6), R(3) ? 36 + R(40) : -1, R(9) - 3 + (R(4) ? 0 : 150)), padsrc: () => x.w_padsrc(R(2) ? 0 : 4, R(16), R(2), R(8)), builtin: () => x.w_builtin(T(), R(16), R(17)),
    sample: () => x.w_sample(T(), R(16), pcm, name() || "TONE"), rename: () => x.w_rename(T(), name() || "X"), mute: () => x.w_mute(T(), R(2)), solo: () => x.w_solo(T(), R(2)),
    padsel: () => x.w_padsel(T(), R(16)), bpm: () => x.w_bpm(60 + R(120)), master: () => x.w_master(Math.random()), key: () => x.w_key(R(12), R(12)), metro: () => x.w_metro(R(2)),
    arrloop: () => x.w_arrloop(R(8), R(9)), scenename: () => x.w_scenename(R(16), name()), arrput: () => x.w_arrput(T(), R(30), 1 + R(8), C()), arrdel: () => x.w_arrdel(T(), R(30)),
    arrset: () => x.w_arrset(T(), R(30), R(30), 1 + R(8)), launch: () => x.w_launch(T(), R(7) - 1), scene: () => x.w_scene(C()), stopall: () => x.w_stopall(),
    padrec: () => { x.w_rec(1); x.w_pad(T(), 48 + R(12), 100); x.play(40); x.w_pad(T(), 48, 0); x.w_rec(0); }, undo: () => x.w_undo(R(2)),
    bad: () => { x.w_toggle(R(40), R(40), R(999), 60); x.w_load(new Uint8Array([123, 125])); }, demo: () => x.w_demo(), fresh: () => x.w_new(), reload: () => x.load(x.text()),
  };
  const names = Object.keys(OPS), rare = new Set(["demo", "fresh", "reload"]);
  delta();
  let model = fromSnapshot(x.text()), whole = 0, pieces = 0, wrong = "", revOff = 0;
  for (let i = 0; i < 1500 && !wrong; i++) {
    let op = names[R(names.length)];
    if (rare.has(op) && R(12)) op = "toggle";
    OPS[op]();
    const d = delta();
    if (d) {
      if (d.rev !== x.w_rev()) revOff++;
      if (applyDelta(model, d)) pieces++; else { model = fromSnapshot(x.text()); whole++; }
    }
    if ((i % 10 === 9 || rare.has(op)) && canon(model) !== canon(JSON.parse(x.text()))) wrong = "after " + op + ", command " + i;
  }
  ok("a client's copy kept by deltas alone stays the project", !wrong && !revOff && pieces > 800, wrong || pieces + " deltas applied, " + whole + " times told to take it all again");
  x.w_new(); x.w_toggle(0, 0, 0, 36); x.w_toggle(0, 1, 0, 38); delta(); model = fromSnapshot(x.text());
  x.w_arrrec(1); x.w_launch(0, 0); x.play(BAR * 2 + 200); x.w_launch(0, 1); x.play(BAR * 2); x.w_arrrec(0);
  const d = delta(), had = d && applyDelta(model, d);
  ok("what the sequencer writes by itself reaches the copy too", had && canon(model) === canon(JSON.parse(x.text())) && model.tracks[0].arr.length >= 6, "arrangement of track 1: " + (model.tracks[0].arr || []).join(","));
}

// ---------------------------------------------------------------- devices as instances (docs/M0-AUDIT.md, M2b)
const fixture = (name) => readFileSync(join(dirname(fileURLToPath(import.meta.url)), "..", "tests", "fixtures", name), "latin1");
// what one bar of track t sounds like, as three numbers: how loud, how bright (upward zero crossings), its peak
function hear(x, t, bars = 1) {
  let zc = 0, last = 0;
  x.w_stopall(); x.w_play(0); x.solo(t); x.w_launch(t, 0);
  const r = x.play(BAR * bars, (b, f) => { for (let i = 0; i < 128; i++) { if (last <= 0 && f[i] > 0) zc++; last = f[i]; } });
  x.w_play(0); x.play(BAR);                             // and its tail, away
  return { rms: r.rms, zc, peak: r.peak };
}
// the same sound twice: a drum's noise is never the same twice, so a little is allowed
const near = (a, b) => Math.abs(a.rms - b.rms) <= 0.005 * Math.max(a.rms, b.rms) + 1e-7 && Math.abs(a.zc - b.zc) <= 0.01 * Math.max(a.zc, b.zc);
const DT_DRUM = 22, DT_FILTER = 34, DR_PITCH = 1, DV_INS1 = 4, DV_INS2 = 5;

{ // the catalog: every kind of device, and the page wording values as the core does
  const x = engine(), cat = x.cat;
  let bad = "", n = 0;
  for (const y of cat.types) for (const q of y.params) {
    const vals = q.kind === 0 ? [0, 0.1, 0.25, 0.5, 0.77, 1] : [q.min, q.min + 1, Math.round((q.min + q.max) / 2), q.max].filter((v) => v <= q.max);
    for (const v of vals) {
      const [nv, text] = x.str(x.w_partext(y.type, q.id, v)).split("|"), mine = words(cat, q, v), p = params(cat, { type: y.type, p: { [q.id]: v } }).get(q.id);
      n++;
      if (text.trim() !== mine || Math.abs(+nv - p.v) > 1e-3) bad = bad || y.name + " " + q.label + " at " + v + ": the core says '" + text.trim() + "' " + nv + ", the page '" + mine + "' " + p.v.toFixed(4);
    }
  }
  ok("the page words every value of every device as the core does", !bad && n > 400, bad || n + " values of " + cat.types.length + " kinds of device");
  const m = x.model(), ids = [];
  for (const k of m.tracks) for (const d of k.devices) ids.push(d.id);
  for (const d of m.devices) ids.push(d.id);
  ok("every device has an id of its own", ids.length === new Set(ids).size && ids.every((i) => i > 0) && m.nextid > Math.max(...ids), ids.length + " devices, the next id " + m.nextid);
}
{ // spec test 3: a drum pad's pitch and a filter's cutoff locked on one step survive a reorder, a save and a reload
  const x = engine();
  x.byId = true;
  x.w_new(); x.w_padsrc(0, 0, 1, 0); x.w_toggle(0, 0, 0, 36); x.w_toggle(0, 0, 8, 36);
  x.w_insadd(0, -1, 3); x.w_insadd(0, -1, 1);          // a filter, then a drive
  x.w_set(0, DV_INS1, 0, 0.3);                         // the filter nearly shut, so that a step which opens it is heard
  const plain = hear(x, 0);
  const pad = () => find(x.model().tracks[0].devices, "pad", 0), filt = () => x.model().tracks[0].devices.find((d) => d.type === DT_FILTER);
  const padId = pad().id, filtId = filt().id;
  x.pad = 0; x.w_lockstep(0, 0);
  x.w_set(0, 2, DR_PITCH, 84);                         // the pad's pitch, four octaves up, on step 1
  x.w_set(0, DV_INS1, 0, 0.92);                        // the filter wide open on step 1 only
  x.w_lockstep(0, -1);
  const locked = hear(x, 0), L0 = x.model().tracks[0].clips[0].locks;
  x.w_insmove(0, 0, 1);                                // the filter goes after the drive
  const moved = filt(), after = hear(x, 0), saved = x.text();
  const y = engine(); y.byId = true; y.load(saved);
  const again = hear(y, 0), L1 = y.model().tracks[0].clips[0].locks;
  ok("a pad's pitch and an effect's value lock on one step, each by its device's id", L0.length === 2 && L0.some((l) => l[1] === padId && l[2] === DR_PITCH) && L0.some((l) => l[1] === filtId && l[2] === 0)
    && locked.zc !== plain.zc, JSON.stringify(L0) + ", brightness " + plain.zc + " to " + locked.zc);
  ok("an effect that is moved keeps its id and its lock", moved.id === filtId && moved.at === 1 && x.model().tracks[0].clips[0].locks.some((l) => l[1] === filtId), "the filter is device " + moved.id + " at place " + (moved.at + 1));
  ok("saved and opened again, both locks still play", JSON.stringify(L1) === JSON.stringify(L0) && near(again, after), "level " + after.rms.toFixed(5) + " and " + again.rms.toFixed(5) + ", brightness " + after.zc + " and " + again.zc);
  y.w_lockstep(0, 0); y.w_unlock(0, 0, filtId); y.w_lockstep(0, -1);
  const noFilt = hear(y, 0);
  y.w_lockstep(0, 0); y.pad = 0; y.w_unlock(0, DR_PITCH, padId); y.w_lockstep(0, -1);
  const noLocks = hear(y, 0);
  ok("each lock is heard: taking either off changes the sound", !near(noFilt, again) && !near(noLocks, noFilt) && y.model().tracks[0].clips[0].locks.length === 0,
    "brightness " + again.zc + ", without the filter's " + noFilt.zc + ", without both " + noLocks.zc);

  // the filter taken out: its lock is kept, unresolved; undo brings the device and the lock's meaning back
  x.w_insert(0, 1, 0);
  const T1 = x.model().tracks[0], lk1 = locksOf(x.cat, T1, clipOf(x.model(), 0, 0)), v1 = x.view(0, 0), gone = hear(x, 0);
  ok("an effect taken out leaves its lock unresolved, and kept", !filt() && lk1.length === 2 && lk1.filter((l) => !l.dev).length === 1 && lk1.find((l) => !l.dev).inst === filtId && v1.unres[0] === 1 && v1.steps[4 + 3] === 2,
    "locks on step 1: " + v1.steps[7] + ", unresolved: " + v1.unres[0]);
  x.w_undo(0);
  const T2 = x.model().tracks[0], lk2 = locksOf(x.cat, T2, clipOf(x.model(), 0, 0)), back = hear(x, 0);
  ok("undo brings the effect back with its id, and its lock with it", !!filt() && filt().id === filtId && filt().at === 1 && lk2.every((l) => l.dev) && x.view(0, 0).unres[0] === 0 && near(back, after) && !near(gone, after),
    "level " + after.rms.toFixed(5) + ", without the filter " + gone.rms.toFixed(5) + ", after undo " + back.rms.toFixed(5));
  x.w_undo(1);
  ok("redo takes it out again", !filt() && x.view(0, 0).unres[0] === 1);
  x.w_undo(0);

  // a device is named by its id, wherever it now sits; one that is gone is refused in words
  x.w_set(0, DV_INS2, 1, 0.9);                         // the filter is at the second place now: its resonance
  const byPlace = filt().p[1];
  x.w_insmove(0, 1, 0);
  const tx = sender(x), K = (d, a, v) => ({ t: 0, c: -1, dv: -1, pad: -1, a, b: -1, d, v });
  const r1 = tx("PARAM_SET", K(filtId, 1, 0.33)), f1 = filt().p[1], r2 = tx("PARAM_SET", K(987654, 1, 0.5));
  ok("a command names a device by its id, and a device that is gone is refused", Math.abs(byPlace - 0.9) < 1e-3 && r1.ok && Math.abs(f1 - 0.33) < 1e-3 && filt().at === 0 && !r2.ok && /no longer/i.test(r2.err), r2.err);
  x.w_padsel(0, 9);                                    // the engine's own chosen pad is another one: the id still means pad 1
  tx("PARAM_SET", K(padId, DR_PITCH, 50));
  ok("a kit pad's value goes to the pad that was named, not the one last chosen", pad().p[DR_PITCH] === 50 && find(x.model().tracks[0].devices, "pad", 9).p[DR_PITCH] !== 50);
}
{ // a kind of device the page has no code for: listed by the catalog, worded by it, sounding
  const x = engine(), trem = x.cat.effects.find((y) => y.name === "TREMOLO");
  x.w_new(); x.w_toggle(1, 0, 0, 48); x.w_note(1, 0, 0, 48, 100, 16);
  const before = hear(x, 1);
  const mem0 = x.memory.buffer.byteLength;
  x.w_launch(1, 0); x.play(40);
  x.w_insadd(1, -1, trem ? trem.kind : -1);            // added while it plays
  const grew = x.memory.buffer.byteLength - mem0, d = find(x.model().tracks[1].devices, "ins", 0), m = params(x.cat, d);
  x.byId = true; x.w_set(1, DV_INS1, 1, 1); x.w_set(1, DV_INS1, 0, 0.9);
  const withIt = hear(x, 1);
  ok("a new kind of effect is in the catalog with no picture of its own", !!trem && trem.panel === "" && trem.params.length === 3 && trem.cat === "effect", trem ? trem.name + ", parameters " + trem.params.map((q) => q.label).join(" ") : "not there");
  ok("its values are worded from the catalog alone, and it sounds", !!d && d.type === trem.type && m.size === 3 && /HZ$/.test(m.get(0).text) && /%$/.test(m.get(1).text) && m.get(0).lock === 1 && !near(before, withIt),
    [...m.values()].map((p) => p.label + " " + p.text).join(", ") + "; level " + before.rms.toFixed(4) + " to " + withIt.rms.toFixed(4));
  ok("adding a device while playing takes no new memory", grew === 0, grew + " bytes");
  const st = stateOf(new Float32Array(176), x.model(), x.cat);
  ok("the page reads a track's devices from its own copy", st[16 + 20 + 10] === trem.kind && st[16 + 20 + 8] === 0 && Math.abs(st[16 + 20 + 7] - 0.72) < 1e-3 && soundName(x.cat, "builtin:0") === "KICK");
}
{ // a project as the build before instance ids saved it (format 1) opens as format 2
  const x = engine();
  const okLoad = x.load(fixture("everything.v1.json")), m = x.model(), src1 = find(m.tracks[1].devices, "src"), L = m.tracks[1].clips[0].locks;
  ok("a format 1 project opens, and its locks name their track's sound", okLoad === 1 && m.feverdream === 3 && L.length === 2 && L.every((l) => l[1] === src1.id && l[2] === 8) && m.tracks.every((k) => k.devices.filter((d) => d.role === "ins").length === 4),
    "locks of track 2: " + JSON.stringify(L) + ", its sound is device " + src1.id);
  const y = engine();
  y.load(fixture("kitlocks.v1.json"));
  const k0 = y.model().tracks[0], k4 = y.model().tracks[4], on = (k, step) => k.clips[0].notes.filter((n) => n[0] === step).map((n) => find(k.devices, "pad", n[2] - 36).id).sort();
  const l0 = k0.clips[0].locks.filter((l) => l[0] === 2).map((l) => l[1]).sort(), l4 = k4.clips[0].locks.filter((l) => l[0] === 5).map((l) => l[1]).sort();
  ok("a kit's format 1 lock becomes one for each pad that sounded on its step", l0.length === 2 && JSON.stringify(l0) === JSON.stringify(on(k0, 2)) && JSON.stringify(l4) === JSON.stringify(on(k4, 5)), "pads' devices " + l0.join(",") + " and " + l4.join(","));
  const t1 = y.text(), z = engine(); z.load(t1);
  ok("the format written now comes back exactly", z.text() === t1 && /"feverdream":3/.test(t1));
}
{ // a device of a kind this version does not know is kept as it was written, and saved again
  const x = engine();
  x.w_new();
  const future = '{"id":9000,"role":"ins","at":2,"type":999,"ver":3,"on":1,"p":{"0":0.5,"7":12},"future":["of","a","later","version"]}';
  const text = x.text().replace('"devices":[\n{"id":' + find(x.model().tracks[1].devices, "seq").id + ',', (s) => '"devices":[\n' + future + ',' + s.slice(12));
  const opened = x.load(text), m = x.model(), kept = x.text().includes(future);
  x.w_insadd(1, -1, 1);
  const newId = find(x.model().tracks[1].devices, "ins", 0).id;
  ok("a device of an unknown kind is kept as written and saved again", text.includes(future) && opened === 1 && kept && m.tracks[1].devices.some((d) => d.type === 999) && x.text().includes(future),
    "it " + (kept ? "is" : "is not") + " in the saved project");
  ok("no id is given twice: a new device's is past the unknown one's", newId > 9000, "the new effect is device " + newId);
}

// ---------------------------------------------------------------- the drum rack routes its pads (docs/M0-AUDIT.md, M3a)
const PS_CHOKE = 0, PS_ENTRY = 1, PS_S1 = 2, DV_STRIP = 12, DRIVE = 1, FILTER = 3;
// a kit playing, built by f, and what it sounds like for so many blocks: the left side, sample by sample
function rack(f, blocks = BAR) {
  const x = engine(), out = new Float32Array(blocks * 128);
  x.byId = true;
  x.w_new(); x.w_master(0.02);                          // very quiet: the way out has a soft ceiling, which bends loud sounds a little, and these sums must be exact
  x.w_play(1);                                          // running, with nothing launched: a note put in now is not sounded to be heard
  x.strip = (pad, id, v) => { x.pad = pad; x.w_set(0, DV_STRIP, id, v); };
  x.hits = (pad, steps) => steps.forEach((s) => x.w_toggle(0, 0, s, 36 + pad));
  f(x);
  x.w_launch(0, 0);
  x.play(blocks, (b, buf) => out.set(buf.subarray(0, 128), b * 128));
  return { x, out };
}
const peakOf = (a, from = 0, to = a.length) => { let m = 0; for (let i = from; i < to; i++) m = Math.max(m, Math.abs(a[i])); return m; };
const apart = (a, b, from = 0, to = a.length) => { let m = 0; for (let i = from; i < to; i++) m = Math.max(m, Math.abs(a[i] - b[i])); return m; };
const KICK = [0, 8], SNARE = [4, 12], HAT = [2, 6, 10, 14];
{ // spec test 4: the kick before the first effect, the snare between the two, the hat past both; nothing twice
  const fx = (x) => { x.w_insadd(0, -1, DRIVE); x.w_insadd(0, -1, FILTER); x.w_set(0, 4, 0, 0.9); x.w_set(0, 5, 0, 0.35); };
  const all = rack((x) => { fx(x); x.hits(0, KICK); x.hits(1, SNARE); x.hits(2, HAT); x.strip(1, PS_ENTRY, 1); x.strip(2, PS_ENTRY, 4); });
  const flat = rack((x) => { fx(x); x.hits(0, KICK); x.hits(1, SNARE); x.hits(2, HAT); });
  // each pad alone, through exactly the effects its path should have passed
  const kick = rack((x) => { fx(x); x.hits(0, KICK); });
  const snare = rack((x) => { x.w_insadd(0, -1, FILTER); x.w_set(0, 4, 0, 0.35); x.hits(1, SNARE); });
  const hat = rack((x) => { x.hits(2, HAT); });
  const sum = all.out.map((_, i) => kick.out[i] + snare.out[i] + hat.out[i]), pk = peakOf(all.out);
  const off = apart(all.out, sum) / pk, moved = apart(all.out, flat.out) / pk;
  ok("each pad takes its own way through the track's effects, and nothing is heard twice", pk > 1e-5 && off < 1e-4 && moved > 0.02,
    "against each pad alone on its own path, summed: " + (off * 100).toFixed(4) + " percent of the peak apart; against every pad through the whole chain: " + (moved * 100).toFixed(1) + " percent");
  const m = all.x.model(), s1 = find(m.tracks[0].devices, "strip", 1), s2 = find(m.tracks[0].devices, "strip", 2), y = engine();
  y.load(all.x.text());
  ok("a pad's routing is a device of its own, saved with the project", s1.p[PS_ENTRY] === 1 && s2.p[PS_ENTRY] === 4 && find(y.model().tracks[0].devices, "strip", 2).p[PS_ENTRY] === 4 && y.text() === all.x.text()
    && params(all.x.cat, s2).get(PS_ENTRY).text === "AFTER FX 4", "the hat's routing is device " + s2.id + ": " + [...params(all.x.cat, s2).values()].map((p) => p.label + " " + p.text).join(", "));
  const older = all.x.text().replace(/,\n\{"id":\d+,"role":"strip"[^\n]*\}/g, ""), z = engine();
  ok("a project from before pads had routing opens, each pad on the whole chain", !/"strip"/.test(older) && z.load(older) === 1 && z.model().tracks[0].devices.filter((d) => d.role === "strip").length === 16
    && find(z.model().tracks[0].devices, "strip", 2).p[PS_ENTRY] === 0);
}
{ // a pad's own send: the dry sound is as it was, and the return is added; it follows the track's fader
  const wet = rack((x) => { x.hits(4, [0]); x.strip(4, PS_S1, 0.8); }, BAR * 2), dry = rack((x) => { x.hits(4, [0]); }, BAR * 2);
  const gone = rack((x) => { x.hits(4, [0]); x.strip(4, PS_S1, 0.8); x.w_set(0, 3, 0, 0); }, BAR * 2);
  const first = 100 * 128, pk = peakOf(dry.out), early = apart(wet.out, dry.out, 0, first) / pk, late = apart(wet.out, dry.out, first) / pk;
  ok("a pad sends to a return by itself: its dry sound unchanged, the echoes added", pk > 1e-5 && early < 1e-5 && late > 0.01,
    "before the first echo " + (early * 100).toFixed(5) + " percent apart, after it " + (late * 100).toFixed(1) + " percent");
  ok("and the pad's send follows the track's fader", peakOf(gone.out) < pk * 1e-6, "with the track's fader down the whole output peaks at " + peakOf(gone.out).toExponential(1));
}
{ // choke groups: a pad that sounds silences the others of its group, sampled or synthesised
  const after = 100 * 128, to = 170 * 128;              // from 40 ms after the second hit, which falls at a quarter of a second
  const both = (choke, synth) => rack((x) => { if (synth) { x.w_padsrc(0, 14, 1, 0); x.pad = 14; x.w_set(0, 2, 4, 0.9); } x.hits(14, [0]); x.hits(0, [2]); if (choke) { x.strip(14, PS_CHOKE, 3); x.strip(0, PS_CHOKE, 3); } });
  const alone = rack((x) => { x.hits(0, [2]); }), pk = peakOf(alone.out);
  for (const synth of [0, 1]) {
    const cut = both(1, synth), ring = both(0, synth), left = apart(cut.out, alone.out, after, to) / pk, was = apart(ring.out, alone.out, after, to) / pk;
    ok("a pad silences " + (synth ? "a drum synth" : "a sampled pad") + " of its choke group", pk > 1e-5 && left < 0.01 && was > 0.05,
      "40 ms after the second pad: " + (left * 100).toFixed(2) + " percent of the first is left; without the group " + (was * 100).toFixed(0) + " percent");
  }
  const other = rack((x) => { x.hits(14, [0]); x.hits(0, [2]); x.strip(14, PS_CHOKE, 3); x.strip(0, PS_CHOKE, 5); }), free = both(0, 0);
  ok("pads of different groups leave each other alone", apart(other.out, free.out) / pk < 1e-6);
}

// ---------------------------------------------------------------- two returns, and routes (docs/M0-AUDIT.md, M3b)
{ // a project from when there were three returns: a send to the third is a chorus of the track's own now
  const x = engine();
  x.load(fixture("chorus.v2.json"));
  const res = x.last.result, m = x.model(), cho = (t) => m.tracks[t].devices.find((d) => d.role === "ins" && x.cat.byType.get(d.type).name === "CHORUS");
  const rets = m.devices.filter((d) => d.role === "fx").map((d) => x.cat.byType.get(d.type).name).join(" ");
  ok("a send to the old third return becomes a chorus on that track, as loud as it was", res === 5 && m.feverdream === 3 && rets === "DELAY REVERB MASTER" && !!cho(1) && Math.abs(cho(1).p[2] - 0.45) < 1e-3
    && Math.abs(cho(1).p[1] - 0.7) < 1e-3 && !!cho(2) && cho(2).at === 1 && Math.abs(cho(2).p[2] - 0.2625) < 1e-3 && Object.keys(find(m.tracks[1].devices, "mix").p).length === 4,
    "result " + res + "; the returns are " + rets + "; the bass's chorus mixes " + (cho(1) ? cho(1).p[2] : "nothing") + ", the keys' sits at place " + (cho(2) ? cho(2).at + 1 : 0));
  const y = engine();
  y.w_new(); for (let i = 0; i < 4; i++) y.w_insadd(1, -1, 1);
  const full = y.text().replace('"feverdream":3', '"feverdream":2').replace(/("role":"mix","at":0,"type":64,"ver":1,"on":1,"p":\{[^}]*)\}/g, '$1,"4":0.5000}');
  y.load(full);
  ok("a track with no room for the chorus loses it, and the opener is told", y.last.ok && (y.last.result & 12) === 12 && y.model().tracks[1].devices.filter((d) => d.role === "ins").length === 4, "result " + y.last.result);
}
{ // routes and what the returns hold are the project's: saved, opened, and in a client's copy
  const x = engine();
  x.w_new(); x.w_route(1 * 4 + 3, 2 * 4 + 2, 1); x.w_route(5 * 4 + 1, 6 * 4 + 0, 1); x.w_return(1, 2);
  const m = x.model(), y = engine(); y.load(x.text());
  x.w_route(2 * 4 + 3, 1 * 4 + 2, 1);
  const loop = x.last;
  x.w_return(0, 2);
  ok("routes and the returns are saved and come back", m.tracks[1].out === 3 && m.tracks[5].evto === 7 && x.cat.byType.get(find(m.devices, "fx", 1).type).name === "CHORUS" && y.text() === x.text()
    && !loop.ok && /loop/.test(loop.err) && !x.last.ok && /other return/.test(x.last.err), loop.err + " / " + x.last.err);
}

// ---------------------------------------------------------------- audio tracks and the pulse gate (docs/M0-AUDIT.md 20)
{ // by the page's own commands: a track made an audio track, a sound into it, a clip that plays it
  const x = engine();
  x.w_new(); x.w_master(0.5);
  const before = x.model().tracks[3];
  x.w_tracktype(3, 3);
  const tone = new Float32Array(88200); for (let i = 0; i < tone.length; i++) tone[i] = 0.25 * Math.sin(2 * Math.PI * 441 * i / 44100);
  x.w_sample(3, 5, tone, "TONE"); x.w_audioclip(3, 0, 0, 5, 0); x.w_audioclip(3, 0, 1, 0, 0.25); x.w_cliplen(3, 0, 16);
  const m = x.model(), T = m.tracks[3], q = clipOf(m, 3, 0), src = find(T.devices, "src"), y = x.cat.byType.get(src.type);
  ok("an audio track's one device is LOOP, and it has no sequencer", T.type === 3 && y.name === "LOOP" && y.panel === "loop" && !find(T.devices, "seq") && src.id !== find(before.devices, "src").id,
    "devices: " + T.devices.map((d) => x.cat.byType.get(d.type).name).join(" "));
  ok("its clip names the sound's place and the stretch, and the track lists its sounds", q.au && q.au[0] === 6 && Math.abs(q.au[1] - 0.25) < 1e-6 && q.au[2] === 1 && T.sounds.length === 16 && soundName(x.cat, T.sounds[5]) === "TONE",
    "au " + JSON.stringify(q.au) + ", place 6 holds " + soundName(x.cat, T.sounds[5]));
  const st = stateOf(x.state(), m, x.cat);
  ok("the session shows the clip as holding something", (st[16 + 3 * 20 + 5] & 1) === 1 && st[16 + 3 * 20] === 3);
  x.w_launch(3, 0); x.w_play(1);
  const r = x.play(BAR), live = new Float32Array(x.memory.buffer, x.w_live(3, 0), 6).slice(), wave = new Uint8Array(x.memory.buffer, x.w_wave(3, 0), 132).slice();
  ok("it sounds, and the page is told where it reads, how long the sound is and what it looks like", r.peak > 0.05 && r.nan === 0 && live[0] >= 0.25 && live[0] <= 1 && Math.abs(live[1] - 2) < 0.01 && live[2] === 0
    && (wave[0] | wave[1] << 8 | wave[2] << 16) === 88200 && wave[40] > 50, "peak " + r.peak.toFixed(3) + ", reading at " + live[0].toFixed(3) + " of " + live[1].toFixed(2) + " s");
  const p = params(x.cat, src);
  ok("LOOP's values are worded from the catalog", p.get(0).text.trim() === "REPITCH" && p.get(2).label === "PITCH" && p.size === 6, [...p.values()].map((v) => v.label + " " + v.text.trim()).join(", "));
  x.w_seqtype(3, 2);
  ok("an audio track refuses a sequencer, in words", !x.last.ok && /no sequencer/.test(x.last.err), x.last.err);
  const z = engine(); z.load(x.text());
  ok("an audio track comes back from its file as it was saved", z.last.ok && z.text() === x.text());
}
{ // the pulse gate is in the catalog with a picture of its own, and gates
  const x = engine();
  x.w_new(); x.w_master(0.5);
  for (let s = 0; s < 16; s += 4) x.w_toggle(1, 0, s, 48);
  x.w_set(1, 2, 18, 1);                                 // the sub synth's sustain: a held note
  const y = x.cat.effects.find((e) => e.name === "GATE");
  x.w_launch(1, 0); x.w_play(1);
  const dry = x.play(BAR).rms;
  x.w_insadd(1, -1, y.kind);
  const wet = x.play(BAR).rms, gr = new Float32Array(x.memory.buffer, x.w_insgr(1), 4)[0];
  ok("GATE is an effect the page has a picture for, and it takes sound away in pulses", !!y && y.panel === "gate" && wet < dry * 0.9 && wet > dry * 0.3 && gr >= 0 && gr <= 1, "level " + dry.toFixed(4) + " without, " + wet.toFixed(4) + " with; open " + gr.toFixed(2) + " now");
}

// ---------------------------------------------------------------- devices from outside, in the page's own engine (docs/M0-AUDIT.md 26)
{
  const here = dirname(fileURLToPath(import.meta.url)), bytes = readFileSync(join(here, "devices/wobble.wasm"));
  const dev = openDevice(bytes), d = dev.descs[0];
  ok("a device's module describes itself, and the description is read out of its own memory", dev.descs.length === 1 && d.uid === "feverdream.wobble" && d.name === "WOBBLE" && d.say === "Wobble filter" && d.vals.length === 4
    && d.vals[0].choices.join(" ") === "1 BAR 1/2 1/4 1/8 1/16" && d.vals[2].label === "CUTOFF" && d.vals[2].min === 60 && d.vals[2].max === 18000 && Math.abs(d.vals[2].def - 0.8) < 1e-6 && d.size === 20 && d.process > 0 && d.meter > 0
    && WebAssembly.Module.imports(new WebAssembly.Module(bytes)).length === 0, d.name + " (" + d.uid + "), " + d.vals.length + " values, a state of " + d.size + " bytes; its module is " + bytes.length + " bytes and takes nothing from outside");
  const mk = (devices) => {                             // an engine with those devices beside it, and the calls the checks use
    const e = startEngine(wasm, devices), x = { ...e.x }, tx = sender(x);
    for (const name of Object.keys(CALLS)) x[name] = (...a) => { const m = command(name, a, { lock: { c: 0, step: -1 }, inst: () => 0 }); x.last = tx(m.name, m.k, m.blob); return name === "w_load" ? +x.last.ok : x.last.result; };
    x.str = (p) => { const u = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]); return s; };
    x.text = () => Buffer.from(new Uint8Array(x.memory.buffer, x.w_save(), x.w_savelen())).toString("latin1");
    x.model = () => JSON.parse(x.text());
    x.cat = () => catalogFrom(x.str(x.w_catalog()));
    x.peak = (blocks) => { let p = 0; for (let b = 0; b < blocks; b++) { const f = new Float32Array(x.memory.buffer, x.w_render(128), 256); for (let i = 0; i < 256; i++) p = Math.max(p, Math.abs(f[i])); } return p; };
    x.setIns = (t, at, id, v) => tx("PARAM_SET", { t, c: -1, dv: -1, pad: -1, a: id, b: -1, d: find(x.model().tracks[t].devices, "ins", at).id, v });
    return { e, x };
  };
  const { e, x } = mk([{ name: "WOBBLE", bytes }]), cat = x.cat(), y = cat.effects.find((q) => q.name === "WOBBLE");
  ok("loaded beside the engine it is a kind of effect like any other, with its uid", e.loaded.length === 1 && e.refused.length === 0 && !!y && cat.byType.get(y.type).uid === "feverdream.wobble" && cat.byType.get(y.type).params.length === 4,
    "loaded: " + e.loaded.map((q) => q.name + " (" + q.uid + ")").join(", ") + "; kind " + (y ? y.kind : "?"));
  x.w_new(); x.w_master(0.5);
  x.w_toggle(1, 0, 0, 60); x.w_note(1, 0, 0, 60, 100, 16);
  x.w_insadd(1, -1, y.kind);
  x.setIns(1, 0, 1, 0); x.setIns(1, 0, 2, 1); x.setIns(1, 0, 3, 0);
  x.peak(344 * 3);
  x.w_launch(1, 0);
  x.peak(172);
  const open = x.peak(344);
  x.setIns(1, 0, 2, 0.05);
  x.peak(172);
  const shut = x.peak(344);
  ok("it is handed the sound across to its own memory and back, and changes it", open > 0.02 && shut < open * 0.25 && e.live() === 1, "a saw through it: level " + open.toFixed(4) + " wide open, " + shut.toFixed(4) + " nearly shut (as a native library on the desk: 0.0941 and 0.0191); "
    + e.live() + " state of it exists");
  x.setIns(1, 0, 2, 0.9); x.setIns(1, 0, 1, 1); x.setIns(1, 0, 0, 2);
  let lo = 9, hi = -9;
  for (let b = 0; b < 688; b++) { x.w_render(128); const g = new Float32Array(x.memory.buffer, x.w_insgr(1), 4)[0]; lo = Math.min(lo, g); hi = Math.max(hi, g); }
  ok("it is handed the clock, and what it shows of itself comes back", lo < 0.1 && hi > 0.85, "over two seconds it showed itself open from " + lo.toFixed(2) + " to " + hi.toFixed(2));
  const text = x.text(), bare = mk([]).x, again = mk([{ name: "WOBBLE", bytes }]).x;
  bare.w_load(new Uint8Array(Buffer.from(text, "latin1"))); again.w_load(new Uint8Array(Buffer.from(text, "latin1")));
  const kept = bare.text(), dv = find(again.model().tracks[1].devices, "ins", 0);
  ok("a project keeps it by its uid: opened without the device it is kept aside, opened with it it is in the chain", text.includes('"uid":"feverdream.wobble"') && bare.last.ok && !bare.model().tracks[1].devices.some((q) => q.role === "ins" && q.at === 0 && bare.cat().byType.has(q.type))
    && kept.includes('"uid":"feverdream.wobble"') && again.last.ok && !!dv && dv.uid === "feverdream.wobble" && Math.abs(dv.p[2] - 0.9) < 1e-3, "without it the file still names it: " + kept.includes('"uid":"feverdream.wobble"') + "; with it, CUTOFF is " + (dv ? dv.p[2] : "?"));
  for (let i = 0; i < 300; i++) { x.w_insert(1, 0, 0); x.w_render(128); x.w_insadd(1, -1, y.kind); x.w_render(128); }
  x.w_insert(1, 0, 0); x.w_render(128);
  ok("three hundred of it put in and taken out leave no state behind in its memory", e.live() === 0, e.live() + " states exist");
  // what the crossing costs: four of it in a chain against four of the engine's own filter, a note sounding
  const cost = (kind) => { const q = mk([{ name: "WOBBLE", bytes }]).x; q.w_new(); q.w_master(0.5); q.w_toggle(1, 0, 0, 60); q.w_note(1, 0, 0, 60, 100, 16); for (let i = 0; i < 4; i++) q.w_insadd(1, -1, kind); q.w_launch(1, 0);
    for (let b = 0; b < 2000; b++) q.w_render(128); const t0 = process.hrtime.bigint(); for (let b = 0; b < 8000; b++) q.w_render(128); return Number(process.hrtime.bigint() - t0) / 1000 / 8000; };
  const none = cost(0), own = cost(cat.effects.find((q) => q.name === "FILTER").kind), out = cost(y.kind);
  ok("a device from outside costs little more than one of the engine's own", (out - none) / 4 < 25, "a block with no effects " + none.toFixed(2) + " us; each built-in FILTER adds " + ((own - none) / 4).toFixed(2) + " us, each WOBBLE from outside " + ((out - none) / 4).toFixed(2)
    + " us (it is called four times a block, and the sound is copied across and back each time)");
  const late = mk([]), n0 = late.x.cat().effects.length;
  const made = late.e.add(bytes, "WOBBLE"), bad1 = late.e.add(readFileSync(join(here, "fd.wasm")), "THE ENGINE ITSELF"), bad2 = late.e.add(bytes, "WOBBLE AGAIN");
  ok("a device can be added while the engine runs; what is not a device, or is loaded already, is refused in words", made === 1 && late.x.cat().effects.length === n0 + 1 && bad1 === 0 && bad2 === 0 && late.e.refused.length === 2
    && /from outside/.test(late.e.refused[0]) && /already/.test(late.e.refused[1]), late.e.refused.join(" / "));
}

// ---------------------------------------------------------------- an instrument from outside, in the page's own engine (docs/M0-AUDIT.md 27)
{
  const here = dirname(fileURLToPath(import.meta.url)), bytes = readFileSync(join(here, "devices/ping.wasm")), wob = readFileSync(join(here, "devices/wobble.wasm"));
  const d = openDevice(bytes).descs[0];
  const e = startEngine(wasm, [{ name: "PING", bytes }, { name: "WOBBLE", bytes: wob }]), x = { ...e.x }, tx = sender(x);
  for (const name of Object.keys(CALLS)) x[name] = (...a) => { const m = command(name, a, { lock: { c: 0, step: -1 }, inst: () => 0 }); x.last = tx(m.name, m.k, m.blob); return x.last.result; };
  x.str = (p) => { const u = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]); return s; };
  x.model = () => JSON.parse(Buffer.from(new Uint8Array(x.memory.buffer, x.w_save(), x.w_savelen())).toString("latin1"));
  const cat = catalogFrom(x.str(x.w_catalog())), y = cat.engines.find((q) => q.name === "PING"), row = y && cat.byType.get(y.type);
  ok("an instrument's module describes itself, and loaded beside the engine it is an instrument a synth track can hold", d.isInstrument && d.uid === "feverdream.ping" && d.vals.length === 5 && d.on > 0 && d.render > 0
    && e.loaded.length === 2 && e.refused.length === 0 && !!y && row.uid === "feverdream.ping" && row.cat === "instrument" && (cat.presets[y.kind] || []).join() === "INIT",
    "loaded: " + e.loaded.map((q) => q.name).join(", ") + "; PING is engine " + (y ? y.kind : "?") + " with the presets " + JSON.stringify(y ? cat.presets[y.kind] : null));
  const out = [], rec = (blocks) => { for (let b = 0; b < blocks; b++) { const f = new Float32Array(x.memory.buffer, x.w_render(128), 128); for (let i = 0; i < 128; i++) out.push(f[i]); } };
  const peak = (a, b) => { let p = 0; for (let i = a; i < b && i < out.length; i++) p = Math.max(p, Math.abs(out[i])); return p; };
  x.w_new(); x.w_master(0.5);
  x.w_toggle(1, 0, 0, 57); x.w_note(1, 0, 0, 57, 100, 4);
  x.w_engine(1, y.kind, 0);
  const src = () => find(x.model().tracks[1].devices, "src");
  tx("PARAM_SET", { t: 1, c: -1, dv: -1, pad: -1, a: 2, b: -1, d: src().id, v: 0 });
  rec(344 * 3); out.length = 0;
  x.w_launch(1, 0);
  rec(655);
  const ups = []; for (let i = 501; i < 12000; i++) if (out[i - 1] < 0 && out[i] >= 0) ups.push(i - out[i] / (out[i] - out[i - 1]));
  const gaps = ups.slice(1).map((u, i) => u - ups[i]).sort((a, b) => a - b), per = gaps[gaps.length >> 1], early = peak(0, 4000), late = peak(16000, 20000), gone = peak(60000, 80000);
  ok("it is handed notes across to its own memory and plays them in tune, dying away", Math.abs(per - 200.45) < 0.3 && early > 0.02 && late < early * 0.5 && late > early * 0.005 && gone < 0.0005 && src().uid === "feverdream.ping" && e.live() === 1,
    "a wave every " + per.toFixed(2) + " frames (the A at 220 is 200.45); level " + early.toFixed(4) + " at the strike, " + late.toFixed(4) + " a third of a second on (as a native library on the desk: 0.1180 and 0.0032)");
  x.w_toggle(1, 0, 8, 57); x.w_note(1, 0, 8, 57, 100, 4);
  tx("PARAM_SET", { t: 1, c: 0, dv: -1, pad: -1, a: 4, b: 8, d: src().id, v: 0 });
  rec(344 * 3); x.w_play(0); rec(344); out.length = 0;
  x.w_launch(1, 0);
  rec(655);
  ok("a step's lock on one of its values crosses with the note", peak(0, 4000) > 0.02 && peak(44100, 48100) < 0.0005, "the first note at level " + peak(0, 4000).toFixed(4) + "; the second, whose step locks LEVEL at nothing, at " + peak(44100, 48100).toFixed(5));
  x.w_insadd(1, -1, cat.effects.find((q) => q.name === "WOBBLE").kind);
  out.length = 0; rec(344);
  ok("an instrument and an effect from outside hold their states in one chain at once, and every sample made is a number", e.live() === 2 && out.every((v) => v === v && Math.abs(v) < 4), e.live() + " states of devices from outside exist; loudest sample " + peak(0, out.length).toFixed(4));
  for (let i = 0; i < 100; i++) { x.w_engine(1, 0, 0); x.w_render(128); x.w_engine(1, y.kind, 0); x.w_toggle(1, 1, 0, 60); x.w_launch(1, 1); x.w_render(128); x.w_render(128); }
  x.w_engine(1, 0, 0); x.w_insert(1, 0, 0); x.w_render(128);
  ok("swapped in and out a hundred times it leaves no state behind in its memory", e.live() === 0, e.live() + " states exist");
}
{ // FM TONE (docs/M0-AUDIT.md 102): FIZZ's voice as an instrument; a sound of FIZZ's, as FIZZ's own pages write its file, is a preset of it
  const x = engine(), cat = x.cat, M = () => x.model(), src = (t) => find(M().tracks[t].devices, "src");
  const t = M().tracks.findIndex((T) => T.type === 0), y = cat.types.find((q) => q.name === "FM TONE"), kind = cat.engines.findIndex((q) => q.name === "FM TONE");
  ok("the catalog has FM TONE: an instrument with a panel of its own, 115 values on 17 pages, FIZZ's seventeen sounds and a FIZZ library's ninety-three, each with its kind", y && y.panel === "tone" && y.params.length === 115 && y.pages.length === 17 && kind >= 0 && cat.presets[kind].length === 110 && cat.presets[kind][2] === "BELL" && cat.presets[kind][17] === "DUST KICK" && cat.ptags.length === 110 && cat.ptags[17] === "DRUMS",
    y ? y.params.length + " values, " + y.pages.length + " pages, sounds: " + (cat.presets[kind] || []).slice(0, 4).join(", ") + ".." : "not in the catalog");
  x.w_engine(t, kind, 2);
  const m = params(cat, src(t)), ratio = m.get(1), freq = m.get(34), hold = m.get(75);
  ok("its values are worded as FIZZ words them: a ratio, a number in hundredths, a word where a number has one", /^\d+\.\d\d$/.test(ratio.text) && /^\d+\.\d\d$/.test(freq.text) && words(cat, y.par.get(75), 127) === "NOTE" && words(cat, y.par.get(75), 12) === "12" && words(cat, y.par.get(36), 3) === "LP24",
    "RATIO C " + ratio.text + ", FREQ " + freq.text + ", HOLD " + hold.text);
  x.w_set(t, 2, 34, 0.25); x.w_set(t, 2, 113, 99);
  ok("a value past the thirty-second is set and comes back in the page's copy of the project", Math.abs(src(t).p[34] - 0.25) < 1e-6 && src(t).p[113] === 99, "FREQ " + src(t).p[34] + ", SPREAD " + src(t).p[113]);
  const here = dirname(fileURLToPath(import.meta.url)), fizz = readFileSync(join(here, "../tests/fixtures/fizz/050 SUNFADE.fizzsnd")), text = new TextDecoder().decode(fizz);
  const one = await libraryFrom(new Uint8Array(fizz)), info = presetInfo(text);
  ok("a .fizzsnd file is taken in as a preset of FM TONE's, under the name it has inside", one && one.presets.length === 1 && one.presets[0].name === "SUNFADE" && one.presets[0].device === "FM TONE" && one.presets[0].kind === "instrument" && info && info.type === y.type,
    one ? one.presets[0].name + ", for " + one.presets[0].device : "not taken");
  const { zipStore } = await import("./js/bundle.js");
  const lib = await libraryFrom(zipStore([{ name: "library.json", data: new TextEncoder().encode("{\"format\":\"fizz-library\",\"version\":1}") }, { name: "001 ONE.fizzsnd", data: new TextEncoder().encode(text.replace("SUNFADE", "ONE")) }, { name: "002 TWO.fizzsnd", data: new TextEncoder().encode(text.replace("SUNFADE", "TWO")) }]));
  ok("a FIZZ library, a zip of them, is taken in as that many presets", lib && lib.presets.length === 2 && lib.presets[1].name === "TWO" && lib.kits.length === 0, lib ? lib.presets.map((q) => q.name).join(", ") : "not taken");
  const other = M().tracks.findIndex((T, i) => T.type === 0 && i !== t), was = src(other).type;
  x.w_presetload(other, -1, one.presets[0].text);
  ok("loaded on a track with another synth, it brings FM TONE and the sound's values; undo puts the old synth back", x.last.ok && src(other).type === y.type && src(other).p[0] === 2 && was !== y.type && (x.w_undo(0), src(other).type === was),
    "the track was type " + was + ", then type " + y.type + " with algorithm 2");
  const back = await libraryFrom(libraryZip({ presets: one.presets, kits: [] }));
  ok("and it goes out with the library and comes back still a FIZZ sound", back && back.presets.length === 1 && back.presets[0].name === "SUNFADE" && presetInfo(back.presets[0].text).type === y.type, "");
}
{ // ELASTICAT (docs/M0-AUDIT.md 103): Elasticat's engine as an instrument that reads the sound in the track's first place
  const x = engine(), cat = x.cat, M = () => x.model(), src = (t) => find(M().tracks[t].devices, "src");
  const t = M().tracks.findIndex((T) => T.type === 0), y = cat.types.find((q) => q.name === "ELASTICAT"), kind = cat.engines.findIndex((q) => q.name === "ELASTICAT");
  ok("the catalog has ELASTICAT: an instrument with a panel of its own, 116 values on 18 pages", y && y.panel === "elasti" && y.params.length === 116 && y.pages.length === 18 && kind >= 0,
    y ? y.params.length + " values, " + y.pages.length + " pages" : "not in the catalog");
  x.solo(t); x.w_engine(t, kind, 0);
  const pcm = new Float32Array(44100); for (let i = 0; i < pcm.length; i++) pcm[i] = 0.5 * Math.sin(2 * Math.PI * 220 * i / 44100);
  x.w_sample(t, 0, pcm, "SINE");
  x.w_set(t, 2, 0, 1);                                  // TRIG: a note plays the stretch at the note's pitch
  x.play(40);                                           // its sound is made ready off the sound's own thread
  let zc = 0, last = 0; x.w_pad(t, 60, 100);
  const r = x.play(345, (b, f) => { for (let i = 0; i < 128; i++) { if (last <= 0 && f[i] > 0) zc++; last = f[i]; } });
  const view = Array.from(new Float32Array(x.memory.buffer, x.w_elasti(t), 62));
  x.w_pad(t, 60, 0); const after = (x.play(200), x.play(40).peak);
  ok("it takes a sound in the track's first place and a note plays it at its pitch; at key-up it stops", r.peak > 0.05 && !r.nan && after < 0.01 && Math.abs(zc - 220) < 25,
    "a held middle C: peak " + r.peak.toFixed(3) + ", " + zc + " cycles in a second; after key-up " + after.toFixed(4));
  ok("the page is told what it is doing: sounding, and where it reads", view.length === 62 && view[0] === 1 && view[1] >= 0 && view[1] <= 1, view.length ? "sounding " + view[0] + ", reads at " + view[1].toFixed(3) : "no view");
  const m = params(cat, src(t));
  ok("its values are worded: the machine, the warp, an envelope time", m.get(0).text === "TRIG" && m.get(8).text === "TAPE" && words(cat, y.par.get(70), 128) === "INF", m.get(0).text + ", " + m.get(8).text + ", HOLD at the top " + words(cat, y.par.get(70), 128));
  // the expression mapper reaches a value past the thirty-second (docs/M0-AUDIT.md 104): the mod wheel takes LEVEL to nothing
  const lev = y.params.find((q) => q.label === "LEVEL"), note = () => { x.w_pad(t, 60, 100); x.play(200); const pk = x.play(100).peak; x.w_pad(t, 60, 0); x.play(240); return pk; };
  x.w_map(t, src(t).id, lev.id, 1, 2, 0, -1);
  const made = x.last.ok; x.w_expr(t, 2, 1); const down = note(); x.w_expr(t, 2, 0); const up = note();
  ok("a source mapped to one of its later values moves it for the note: the mod wheel, mapped to LEVEL, silences a note (its level glides there) and lets the next one sound", made && lev.id >= 32 && down < 0.005 && up > 0.05,
    "LEVEL is value " + lev.id + "; with the wheel up a note peaks " + down.toFixed(4) + ", with it down " + up.toFixed(3));
  const smp = M().tracks.findIndex((T) => T.type === 1);
  if (smp >= 0) {
    x.w_tracktype(smp, 0, kind + 1);
    const now = M().tracks[smp].type === 0 && src(smp).type === y.type; x.w_undo(0);
    ok("an instrument takes a sampler's place on its track, and undo brings the sampler back", now && M().tracks[smp].type === 1, "after the change type " + (now ? 0 : "?") + ", after undo type " + M().tracks[smp].type);
  }
}
{ // what a jam asked for (docs/M0-AUDIT.md 110): knob moves recorded as locks, a track copied, ELASTICAT's preset with its sound
  const x = engine(), cat = x.cat, M = () => x.model(), src = (t) => find(M().tracks[t].devices, "src");
  const t = M().tracks.findIndex((T) => T.type === 0), o = M().tracks.findIndex((T, i) => T.type === 0 && i !== t);
  const y = cat.byType.get(src(t).type), q = y.params.find((p) => p.lock && p.kind === 0), val = () => { const v = src(t).p[q.id]; return v === undefined ? q.def : v; }, base = val();
  const lk = (tt = t) => clipOf(M(), tt, 0).locks.filter((k) => k[2] === q.id);
  x.w_toggle(t, 0, 0, 60); x.w_launch(t, 0); x.w_play(1); x.play(20);
  x.w_set(t, 2, q.id, 0.31);
  const plain = lk().length === 0 && Math.abs(val() - 0.31) < 1e-6;
  x.w_set(t, 2, q.id, base); x.w_rec(1);
  x.w_set(t, 2, q.id, 0.11); const s1 = lk().map((k) => k[0]);
  x.play(Math.round(BAR / 16 * 3)); x.w_set(t, 2, q.id, 0.22); const during = val(), got = lk();
  x.w_lockrecend(); const after = val();
  ok("with Record on and the clip playing a value turned is locked on the step that plays, heard at once, and the device's own value comes back when the hand lets go; without Record it is just set",
    plain && s1.length === 1 && got.length === 2 && got[0][0] !== got[1][0] && Math.abs(got[0][3] - 0.11) < 1e-6 && Math.abs(got[1][3] - 0.22) < 1e-6 && Math.abs(during - 0.22) < 1e-6 && Math.abs(after - base) < 1e-6,
    q.label + ": locks on steps " + got.map((k) => k[0] + 1).join(" and ") + "; while held " + during.toFixed(2) + ", let go " + after.toFixed(2) + " (it stood at " + base.toFixed(2) + ")");
  x.w_set(t, 2, q.id, 0.44); const again = lk().find((k) => k[0] === got[1][0] || k[3] > 0.43);
  x.w_rec(0); const off = val();
  ok("a lock recorded on a step that has one takes its place, and Record going off puts the value back too", lk().length <= 3 && !!again && Math.abs(off - base) < 1e-6, lk().length + " locks; the value " + off.toFixed(2));
  x.w_play(0);
  const was = src(o).type, id0 = src(o).id; x.w_engine(t, 2, 1);
  x.w_trackcopy(o, t);
  const T2 = M().tracks[o], copied = x.last.ok && src(o).type === src(t).type && src(o).id !== src(t).id && clipOf(M(), o, 0).notes.length === clipOf(M(), t, 0).notes.length;
  x.w_undo(0);
  ok("a track pasted over another makes it a copy with devices of its own, its clips too; undo brings back what it was", copied && src(o).type === was && src(o).id === id0, "the copy was type " + T2.devices.find((d) => d.role === "src").type + ", after undo type " + src(o).type);
  const el = cat.types.find((z) => z.name === "ELASTICAT"), kind = cat.engines.findIndex((z) => z.name === "ELASTICAT");
  x.w_engine(t, kind, 0);
  const pcm = new Float32Array(4410); for (let i = 0; i < pcm.length; i++) pcm[i] = 0.4 * Math.sin(2 * Math.PI * 330 * i / 44100);
  x.w_sample(t, 0, pcm, "BLEEP");
  const pz = presetOf(M(), t, -1, cat, "MINE");
  x.w_presetload(o, -1, pz.text);
  ok("ELASTICAT's preset names the sound it reads, and loaded on another track that track's ELASTICAT names it too", !!pz.ref && pz.ref === src(t).path && x.last.ok && src(o).type === el.type && src(o).path === pz.ref,
    "the preset names " + pz.ref + "; the other track's then " + src(o).path);
  const view = () => Array.from(new Float32Array(x.memory.buffer, x.w_elasti(t), 62)).slice(0, 4);
  x.solo(t); x.w_set(t, 2, 0, 0); x.w_play(1); x.play(40); x.w_pad(t, 60, 100); x.play(60); const whole = view();
  x.w_pad(t, 66, 100); x.play(60); const key = view();
  x.w_pad(t, 66, 0); x.w_pad(t, 60, 0); x.w_play(0);
  ok("the page is told the part ELASTICAT is playing: the whole stretch, and while a loop key is held the division it holds", whole[0] === 1 && whole[3] - whole[2] > 0.9 && key[3] - key[2] > 0.01 && key[3] - key[2] < 0.2,
    "playing " + whole[2].toFixed(3) + " to " + whole[3].toFixed(3) + "; with the sixth loop key held " + key[2].toFixed(3) + " to " + key[3].toFixed(3));
}
{ // STEPS is how long ELASTICAT's range lasts (docs/M0-AUDIT.md 111): at 16 a bar, whatever part of the sound the range is
  const period = (half) => {
    const x = engine(), cat = x.cat, M = () => x.model(), t = M().tracks.findIndex((T) => T.type === 0), kind = cat.engines.findIndex((z) => z.name === "ELASTICAT");
    x.w_engine(t, kind, 0); x.w_set(t, 2, 0, 0); x.w_set(t, 2, 8, 13); if (half) x.w_set(t, 2, 7, 0.5);
    const n = 44100 * 4, a = new Float32Array(n);
    for (let i = 0; i < n; i++) a[i] = 0.05 * Math.sin(i * 0.05) + (i < 400 ? 0.9 * Math.sin(i * 0.9) : 0);
    x.w_sample(t, 0, a, "CLK");
    const ec = [1, 2, 3, 4, 5, 6, 7].find((c) => !clipOf(M(), t, c).notes.length);
    x.w_toggle(t, ec, 0, 60); x.solo(t); x.play(300); x.w_launch(t, ec); x.w_play(1);
    const hits = []; let last = -1e9;
    for (let b = 0; b < 44100 * 7 / 128; b++) { const f = new Float32Array(x.memory.buffer, x.w_render(128), 256); let pk = 0; for (let i = 0; i < 128; i++) pk = Math.max(pk, Math.abs(f[i])); if (pk > 0.12 && b - last > 40) hits.push(b * 128 / 44100); if (pk > 0.12) last = b; }
    return hits.length > 2 ? (hits[hits.length - 1] - hits[0]) / (hits.length - 1) : 0;
  };
  const whole = period(false), half = period(true);
  ok("ELASTICAT's STRTCH warp at 16 STEPS plays its range once a bar, the whole sound or half of it", Math.abs(whole - 2) < 0.03 && Math.abs(half - 2) < 0.03,
    "at 120 a bar is 2 seconds: the whole of a four-second sound comes round every " + whole.toFixed(2) + " s, its first half alone every " + half.toFixed(2) + " s");
}
{ // ELASTICAT's sixteen sounds, and a step that locks which one; a return that holds an effect of the chains' (docs/M0-AUDIT.md 110)
  const x = engine(), cat = x.cat, M = () => x.model(), t = M().tracks.findIndex((T) => T.type === 0), kind = cat.engines.findIndex((z) => z.name === "ELASTICAT");
  x.w_engine(t, kind, 0); x.w_set(t, 2, 0, 1);
  const loud = new Float32Array(22050), soft = new Float32Array(22050);
  for (let i = 0; i < loud.length; i++) { loud[i] = 0.4 * Math.sin(2 * Math.PI * 330 * i / 44100); soft[i] = 0.4 * Math.sin(2 * Math.PI * 990 * i / 44100); }
  x.w_sample(t, 0, loud, "LOUD"); x.w_sample(t, 1, soft, "SOFT");
  const pool = M().tracks[t].sounds || [];
  const ec = [1, 2, 3, 4, 5, 6, 7].find((c) => !clipOf(M(), t, c).notes.length);      // a clip with nothing in it
  x.w_toggle(t, ec, 0, 60); x.w_toggle(t, ec, 8, 60);
  x.w_lockstep(ec, 0); x.w_set(t, 2, 115, 2); x.w_lockstep(0, -1);
  const lkd = clipOf(M(), t, ec).locks.filter((k) => k[2] === 115), four = Math.round(BAR / 4);
  x.solo(t); x.play(200); x.w_launch(t, ec); x.w_play(1);        // (the notes heard as they were written have rung out)
  const hzOf = (blocks) => { let n = 0, was = 0; for (let b = 0; b < blocks; b++) { const f = new Float32Array(x.memory.buffer, x.w_render(128), 256); for (let i = 0; i < 128; i++) { const v = f[i]; if (was <= 0 && v > 0) n++; if (v !== 0) was = v; } } return n * 44100 / (blocks * 128); };
  const eighth = Math.round(BAR / 16);
  const q1 = hzOf(eighth); x.play(four * 2 - eighth); const q3 = hzOf(eighth); x.w_play(0);
  ok("ELASTICAT holds sixteen sounds, the project names each, and a step that locks SAMPLE plays that one while the next step plays the track's own",
    pool.length === 16 && !/^builtin:/.test(pool[1] || "builtin:") && lkd.length === 1 && lkd[0][0] === 0 && Math.abs(q1 - 990) < 60 && Math.abs(q3 - 330) < 30,
    "its second place holds " + pool[1] + "; the step locked to its second sound, of 990 Hz: " + q1.toFixed(0) + " Hz; the next, the first sound of 330 Hz: " + q3.toFixed(0) + " Hz");
  { // a knob of ELASTICAT's turned while Record is on and its clip plays: locks on the steps that played (docs/M0-AUDIT.md 111)
    const pl = () => clipOf(M(), t, ec).locks.filter((k) => k[2] === 1), pv = () => { const v = find(M().tracks[t].devices, "src").p[1]; return v === undefined ? 0 : v; };
    x.w_rec(1); x.w_play(1); x.play(eighth); x.w_set(t, 2, 1, 7); x.play(eighth * 3); x.w_set(t, 2, 1, 12); const held = pv(), got = pl();
    x.w_lockrecend(); const let_go = pv(); x.w_rec(0); x.w_play(0);
    ok("ELASTICAT's PITCH turned while Record is on is locked on each step it was turned on, and its own value comes back", got.length === 2 && got[0][0] !== got[1][0] && held === 12 && let_go === 0,
      got.length + " locks, on steps " + got.map((k) => k[0] + 1).join(" and ") + "; held " + held + ", let go " + let_go);
  }
  { const o2 = M().tracks.findIndex((T, i) => T.type === 0 && i !== t), pz = presetOf(M(), t, -1, cat, "POOLED");
    x.w_presetload(o2, -1, pz.text);
    const got = (M().tracks[o2].sounds || []);
    ok("ELASTICAT's preset names all sixteen of its sounds, and the track it is loaded on then names them too", pz.refs.length === 1 && pz.refs[0].slot === 1 && x.last.ok && got[1] === pool[1] && got[2] === "builtin:16",
      "the preset's other sounds: " + pz.refs.map((q) => q.slot + 1 + " " + q.ref).join(", ") + "; the other track's second place: " + got[1]); }
  // a return that holds an effect of the chains'
  const dk = cat.effects.find((z) => z.name === "DRIVE"), fxr = () => (M().devices || []).filter((d) => d.role === "fx" && d.at === 0);
  x.w_return(0, 16 + dk.kind);
  const r1 = fxr(), okPut = x.last.ok && r1.length === 1 && r1[0].type === dk.type, pid = dk.params[0].id;
  x.w_setinst(0, r1[0].id, pid, 0.3125);
  const setv = fxr()[0].p[pid];
  x.w_return(0, 0);
  const back = fxr(), byType = back.length === 1 && cat.byType.get(back[0].type);
  ok("a return holds any effect a chain can: the project lists it with its own type, a value of it is set by its id, and the delay comes back when asked",
    okPut && Math.abs(setv - 0.3125) < 1e-6 && byType && byType.cat !== "effect" && byType.kind === 0, "return A held type " + (r1[0] || {}).type + " (DRIVE is " + dk.type + "), its " + dk.params[0].label + " " + setv + "; then " + (byType ? byType.name : "nothing"));
}
{ // presets and kits (docs/M0-AUDIT.md 28): made by the page from its own copy of the project (js/library.js), put in by a command
  const x = engine(), cat = x.cat, M = () => x.model(), src = (t) => find(M().tracks[t].devices, "src"), ins = (t, at) => find(M().tracks[t].devices, "ins", at);
  const synths = M().tracks.map((T, t) => T.type === 0 ? t : -1).filter((t) => t >= 0), a = synths[0], b = synths[1];
  x.w_engine(a, 2, 2); x.w_set(a, 2, 3, 0.9125); x.w_set(a, 2, 5, 0.0625);        // PLUCK, its third sound, two values moved: track b holds another synth
  const p = presetOf(M(), a, -1, cat, "My Bass!"), was = src(b);
  x.w_presetload(b, -1, p.text);
  ok("a synth's preset, made from the page's copy, makes another track that synth with those values", x.last.ok && p.name === "My Bass" && p.kind === "instrument" && src(b).type === src(a).type && canon(src(b).p) === canon(src(a).p) && src(b).preset === src(a).preset && src(b).type !== was.type,
    p.name + ", for " + p.device + ": track " + (b + 1) + " was type " + was.type + " and is type " + src(b).type + " with the same " + Object.keys(src(b).p).length + " values");
  x.w_undo(0);
  ok("and one undo puts back the synth it had", canon(src(b).p) === canon(was.p) && src(b).type === was.type, "type " + src(b).type);
  const kind = cat.effects.find((q) => q.name === "DELAY").kind;
  x.w_insadd(a, -1, kind);
  const d0 = ins(a, 0), ids = Object.keys(d0.p).map(Number);
  x.w_set(a, 4, ids[1], 0.8125);
  const e = presetOf(M(), a, 0, cat, "long echo");
  x.w_presetload(b, -1, e.text);
  const place = x.last.result, got = ins(b, place);
  x.w_set(b, [4, 5, 10, 11][place], ids[1], 0.25);
  x.w_presetload(b, place, e.text);
  ok("an effect's preset is added to a chain, and goes into the effect that is there", e.kind === "effect" && e.device === "DELAY" && got && got.type === d0.type && canon(got.p) === canon(ins(a, 0).p) && canon(ins(b, place).p) === canon(ins(a, 0).p) && M().tracks[b].devices.filter((q) => q.role === "ins").length === place + 1,
    e.name + ": added at place " + (place + 1) + " of track " + (b + 1) + ", then loaded again over a changed value: " + JSON.stringify(ins(b, place).p));
  x.w_presetload(0, -1, p.text);
  const no1 = !x.last.ok && x.last.err;
  x.w_presetload(b, -1, "{\"feverdream-preset\":1,\"name\":\"X\",\"device\":{\"type\":1000,\"uid\":\"someone.else\",\"p\":{}}}");
  ok("a synth's preset is refused on a kit, and one for a device not installed is refused by its name", !!no1 && !x.last.ok && /someone\.else/.test(x.last.err), JSON.stringify(no1) + "; " + JSON.stringify(x.last.err));
  ok("a preset's text says what it is for without being loaded", presetInfo(p.text).type === src(a).type && presetInfo("{\"feverdream-kit\":1}") === null && presetInfo("nonsense") === null);

  // a kit: the demo's rack with a drum synth on one pad, a sound of the page's own on another, a routing and an effect
  const wave = new Float32Array(2000).map((_, i) => Math.sin(i / 9) * (1 - i / 2000)), k2 = synths[2];
  x.w_padsrc(0, 3, 1, 2); x.w_sample(0, 5, wave, "MINE"); x.pad = 5; x.w_set(0, 2, 2, 0.875); x.pad = 0;
  x.w_insadd(0, -1, kind);
  const k = kitOf(M(), 0, "House Kit");
  x.w_tracktype(k2, 2);
  x.w_toggle(k2, 0, 0, 36);
  const padsOf = (t) => M().tracks[t].devices.filter((q) => q.role === "pad" || q.role === "strip" || q.role === "ins").map(({ id, ...q }) => q), before = M().tracks[k2];
  x.w_kitload(k2, k.text);
  x.play(4);
  const after = M().tracks[k2], miss = x.track(k2, 19) | 0;
  ok("a kit, made from the page's copy, makes another kit track that rack: pads, routing and effects", x.last.ok && x.last.result === 0 && k.name === "House Kit" && canon(padsOf(k2)) === canon(padsOf(0)) && canon(after.clips) === canon(before.clips) && canon(find(after.devices, "mix")) === canon(find(before.devices, "mix")),
    padsOf(k2).length + " devices the same as track 1's; its clip and its mix are as they were");
  ok("the kit names the sound only the page holds, and the engine says that pad's sound is missing", k.refs.length === 1 && k.refs[0].slot === 5 && k.refs[0].ref === "page:MINE" && miss === 1 << 5, "refs " + JSON.stringify(k.refs) + "; missing bits " + miss.toString(2));
  x.w_sample(k2, 5, wave, "MINE"); x.play(2);
  ok("handed the kit's own copy, nothing is missing", (x.track(k2, 19) | 0) === 0 && find(M().tracks[k2].devices, "pad", 5).path === "page:MINE");
  x.w_kitload(a, k.text);
  ok("a kit is refused on a synth track", !x.last.ok && /kit/i.test(x.last.err), JSON.stringify(x.last.err));

  // (docs/M0-AUDIT.md 80) a kit's macros and what follows a source: made by the page's own commands, and kept in the kit the page makes
  {
    const padOf = (t) => find(M().tracks[t].devices, "pad", 0), q = cat.byType.get(padOf(0).type).params.find((y) => y.kind === 0 && y.def <= 0.7), at = (t) => { const v = padOf(t).p[q.id]; return v === undefined ? q.def : v; }, base = at(0);
    x.w_map(0, padOf(0).id, q.id, 2, 3, 0, 0.25);       // the fourth macro: from where the value stands to a quarter further
    const made = x.last.ok, m0 = (M().tracks[0].maps || [])[0];
    x.w_macro(0, 3, 1);
    const up = at(0);
    x.w_setinst(0, padOf(0).id, q.id, 0.1);
    const held = !x.last.ok && /macro/i.test(x.last.err);
    ok("a macro mapped by the page holds the value: it stands at its MAX with the macro turned up, and a turn by hand is refused", made && m0 && m0[0] === padOf(0).id && m0[2] === 2 && m0[3] === 3 && Math.abs(up - Math.min(1, base + 0.25)) < 0.001 && held && Math.abs(at(0) - up) < 0.001,
      q.label + " " + base.toFixed(2) + " to " + up.toFixed(2) + "; the mapping " + JSON.stringify(m0));
    x.w_map(0, padOf(0).id, 240, 0, 0, 0, 0.5);        // the first random source throws how hard a note is struck
    x.w_map(0, padOf(0).id, 0, 0, 0, 5, 1);            // and reaches both ways
    x.w_macname(0, 3, "Punch"); x.w_macron(0, 10);
    const kk = kitOf(M(), 0, "Macro Kit");
    x.w_kitload(k2, kk.text);
    const T2 = M().tracks[k2], maps = T2.maps || [], rnd = maps.find((m) => m[2] === 0);
    ok("the kit the page makes carries its macros and mappings, and they name the new rack's own devices", x.last.ok && T2.nmac === 10 && (T2.macn || [])[3] === "Punch" && T2.mac[3] === 1 && maps.length === 2 && maps.every((m) => m[0] === padOf(k2).id) && rnd && rnd[1] === 240 && rnd[4] === 2 && Math.abs(at(k2) - up) < 0.001,
      "macros " + T2.nmac + ", the fourth called " + JSON.stringify((T2.macn || [])[3]) + " at " + (T2.mac || [])[3] + "; " + maps.length + " mappings: " + JSON.stringify(maps));
    x.w_macron(0, 2);
    ok("macros taken away let go of what they held: the value is back where it stood", x.last.ok && (M().tracks[0].maps || []).every((m) => m[2] !== 2) && Math.abs(at(0) - base) < 0.001, q.label + " " + at(0).toFixed(2));
    x.w_macron(0, 8);
  }

  // (docs/M0-AUDIT.md 82) a pad's layers: made, set, shared out and locked by the page's own commands, and kept in the kit the page makes
  {
    const laysOf = (t, pad) => M().tracks[t].devices.filter((q) => q.role === "layer" && q.pad === pad), strip = (t, pad) => find(M().tracks[t].devices, "strip", pad);
    const strike = (vel = 100) => { let zc = 0, last = 0; x.w_pad(0, 37, vel); const r = x.play(160, (b, f) => { for (let i = 0; i < 128; i++) { if (last <= 0 && f[i] > 0) zc++; last = f[i]; } }); x.w_pad(0, 37, 0); x.play(400); return { rms: r.rms, zc }; };
    const fx = (r) => r.rms.toFixed(4) + "/" + r.zc, like = (a, b) => Math.abs(a.rms - b.rms) <= 0.02 * b.rms && Math.abs(a.zc - b.zc) <= 0.1 * b.zc;   // a drum synth's noise is never the same twice
    x.w_play(0); x.play(BAR); x.w_padsel(0, 1);
    const one = strike(), again = strike();
    const place = x.w_layer(0, 1, 0);                   // one more layer on pad 2: the engine says which place it took
    x.w_padsrc(0, place, 1, 6);                         // a drum synth there
    const two = strike(), L1 = laysOf(0, 1);
    ok("a layer added by the page takes the first free place, is the one shown, and sounds with the pad's first", near(one, again) && place === 32 && L1.length === 1 && L1[0].at === 32 && L1[0].type === DT_DRUM && M().tracks[0].laysel === 1 && two.rms > one.rms * 1.05,
      "place " + place + ", type " + (L1[0] || {}).type + ", shown " + M().tracks[0].laysel + "; twice alone " + fx(one) + " " + fx(again) + "; the pad alone " + fx(one) + ", with its second layer " + fx(two));
    x.w_layer(0, 1, 3, 1, 0.4); x.w_layer(0, 1, 7, 1, 1);       // its level, and muted
    const muted = strike(), L2 = laysOf(0, 1)[0].lay;
    ok("a layer's level and its mute are in the project; muted, the pad sounds as it did with one layer", !!L2 && Math.abs(L2[0] - 0.4) < 1e-3 && L2[4] === 1 && near(muted, one), JSON.stringify(L2) + "; " + fx(muted));
    x.w_layer(0, 1, 7, 1, 0); x.w_layer(0, 1, 3, 1, 0.8);
    x.byId = true; x.pad = 1; x.w_set(0, 12, 5, 4);     // the pad's mode: the last of the five, MORPH. The strip is named by its id, as the page names it
    x.w_set(0, 12, 6, 0); const m0 = strike();
    x.w_set(0, 12, 6, 1); const m1 = strike();
    ok("MORPH at nothing plays the first layer alone, and at the top the last alone", strip(0, 1).p[5] === 4 && near(m0, one) && !near(m1, one) && !near(m1, two), "mode " + strip(0, 1).p[5] + "; at nothing " + fx(m0) + ", at the top " + fx(m1) + ", both " + fx(two));
    x.w_set(0, 12, 6, 0);
    x.w_lockstep(0, 2); x.w_set(0, 12, 6, 0.75); x.w_lockstep(0, -1);
    const lk = M().tracks[0].clips[0].locks.filter((l) => l[1] === strip(0, 1).id);
    ok("MORPH locks on a step, by the pad's strip", x.last.ok && lk.length === 1 && lk[0][0] === 2 && lk[0][2] === 6 && (strip(0, 1).p[6] || 0) === 0, JSON.stringify(lk));
    x.w_lockstep(0, 2); x.w_unlock(0, 6, strip(0, 1).id); x.w_lockstep(0, -1);
    x.w_map(0, strip(0, 1).id, 6, 2, 0, 0, 1);          // the first macro takes MORPH from nothing to the top
    x.w_macro(0, 0, 1);
    const mm = strike();
    ok("a macro mapped to MORPH moves it: turned up, the last layer alone", x.last.ok && like(mm, m1) && !like(mm, one), fx(mm) + ", as " + fx(m1));
    const kk = kitOf(M(), 0, "Layer Kit");
    x.w_kitload(k2, kk.text);
    const K1 = laysOf(k2, 1), S2 = strip(k2, 1);
    ok("the kit the page makes carries the pad's layers, their values and the pad's mode", x.last.ok && K1.length === 1 && K1[0].type === DT_DRUM && S2.p[5] === 4 && canon(K1[0].p) === canon(laysOf(0, 1)[0].p) && (M().tracks[k2].maps || []).some((m) => m[0] === S2.id && m[1] === 6),
      K1.length + " layer on pad 2 of the other kit, at place " + (K1[0] || {}).at + "; mode " + S2.p[5]);
    x.w_macro(0, 0, 0);
    x.w_map(0, strip(0, 1).id, 6, 2, 0, 4);       // the mapping taken away
    x.w_layer(0, 1, 1, 1);                              // the second layer taken away
    x.pad = 1; x.w_set(0, 12, 5, 0); x.pad = 0; x.byId = false;
    const gone = strike();
    ok("a layer taken away is gone from the project, the first is the one shown, and the pad sounds as it did", x.last.ok && laysOf(0, 1).length === 0 && (M().tracks[0].laysel || 0) === 0 && near(gone, one), fx(gone));
  }

  // the library as one file: out and back, sounds and all
  const lib = { presets: [{ name: p.name, kind: p.kind, device: p.device, text: p.text }, { name: e.name, kind: e.kind, device: e.device, text: e.text }], kits: [{ name: k.name, text: k.text, sounds: [{ slot: 5, name: "MINE", wav: wavFloat(wave) }] }] };
  const zip = libraryZip(lib), back = await libraryFrom(zip), snd = back && back.kits[0] && back.kits[0].sounds[0], heard = snd && wavRead(snd.wav);
  ok("the library goes out as one file and comes back the same, a kit's sound with it", back && canon(back.presets) === canon(lib.presets) && back.kits[0].text === k.text && snd.slot === 5 && snd.name === "MINE" && heard.data.length === wave.length && heard.data.every((v, i) => v === wave[i]),
    zip.length + " bytes: " + (back ? back.presets.length + " presets, " + back.kits.length + " kit with " + back.kits[0].sounds.length + " sound of " + (heard ? heard.data.length : 0) + " frames" : "not read"));
  const one = await libraryFrom(new TextEncoder().encode(p.text)), mine = { presets: [...lib.presets], kits: [] }, n = merge(mine, { presets: [{ ...lib.presets[0], text: "changed" }], kits: lib.kits });
  ok("one preset's own text is taken as a library of one; taking in a thing of the same name replaces it", one && one.presets.length === 1 && one.presets[0].name === "My Bass" && (await libraryFrom(new TextEncoder().encode("{}"))) === null && n === 2 && mine.presets.length === 2 && mine.presets[0].text === "changed" && mine.kits.length === 1);
  // (docs/M0-AUDIT.md 76) a name keeps the case it was typed in; two that differ only in case are one name
  const caps = merge(mine, { presets: [{ ...lib.presets[0], name: "MY BASS", text: "in capitals" }], kits: [{ ...lib.kits[0], name: lib.kits[0].name.toLowerCase() }] });
  const zip2 = libraryZip({ presets: [lib.presets[0], { ...lib.presets[0], name: "MY BASS" }], kits: [] }), back2 = await libraryFrom(zip2);
  ok("a name keeps its small letters, and one that differs only in case is the same name: it replaces, and two such go out as two files a disk can hold",
    caps === 2 && mine.presets.length === 2 && mine.presets[0].text === "in capitals" && mine.presets[0].name === "MY BASS" && mine.kits.length === 1 && back2 && back2.presets.length === 2,
    "taken in under MY BASS over My Bass: " + mine.presets.length + " presets, the first now " + mine.presets[0].name + "; " + mine.kits.length + " kit; two presets of one name in two cases came back from the file as " + (back2 ? back2.presets.length : 0));
}
{ // recording sound (docs/M0-AUDIT.md 29), by the page's own commands and the calls its audio thread makes
  const x = engine(), live = () => new Float32Array(x.memory.buffer, x.w_live(7, 0), 12), clip = () => x.model().tracks[7].clips.find((q) => q.i === 0);
  const sound = (slot) => new Float32Array(x.memory.buffer, x.w_sound(7, slot), x.w_soundlen(7, slot)).slice();
  x.w_tracktype(7, 3);
  x.w_scene(1); x.play(40);
  const slot = x.w_audiorec(7, 0, 1, 3, 0), waiting = live()[6];
  let n = 0;
  while (live()[6] === 1 && n++ < 800) x.play(1);
  const began = live()[6];
  x.play(200);
  const secs = live()[9];
  x.w_audiorec(7, 0, 0);
  const ending = live()[6];
  n = 0;
  while (live()[6] === 3 && n++ < 800) x.play(1);
  const q = clip(), snd = sound(slot), pk = snd.reduce((m, v) => Math.max(m, Math.abs(v)), 0), playing = x.track(7, 1);
  ok("the mix is recorded from one bar to the next into an audio track's clip, which plays on", slot === 0 && waiting === 1 && began === 2 && ending === 3 && Math.abs(snd.length - 88200) < 33 && pk > 0.02 && q && q.au && q.au[0] === 1 && q.len === 16 && playing === 0,
    "waited for the bar, recorded " + secs.toFixed(2) + " s when asked to end, ended at the bar: " + snd.length + " frames (a bar is 88200), loudest " + pk.toFixed(3) + "; the clip is " + (q ? q.len : 0) + " steps and plays");
  const before = x.model().tracks[7].sounds[0], did = x.w_rec_settle(), after = sound(slot);
  ok("put away between blocks, as the page's audio thread does, it is the same sound and the recorder is free", did === 1 && x.w_rec_settle() === 0 && live()[6] === 0 && before === "page:REC 1" && after.length === snd.length && after.every((v, i) => v === snd[i]),
    "the project calls it " + before + "; " + after.length + " frames after");
  // the input: a block of it handed over before each block made, as the worklet hands it
  x.w_play(0); x.play(20);
  const wave = (i) => Math.fround(0.5 * Math.sin(i / 11)), fed = [];
  let at = 0;
  const feed = (blocks) => { for (let b = 0; b < blocks; b++) { const g = new Float32Array(x.memory.buffer, x.w_in(), 256); for (let i = 0; i < 128; i++) { g[i] = wave(at + i); g[128 + i] = 0; } at += 128; x.w_render(128); } };
  feed(4);
  const s2 = x.w_audiorec(7, 1, 1, 1, 0), a0 = at;
  feed(100);
  const level = live()[10];
  const steps = x.w_audiorec(7, 1, 0);
  const got = sound(s2), q2 = x.model().tracks[7].clips.find((k) => k.i === 1);
  let bad = 0;
  for (let i = 0; i < 12800; i++) if (got[i] !== wave(a0 + i)) bad++;
  ok("the input's left side, handed over a block at a time, is recorded as it was given", s2 === 1 && steps === 2 && bad === 0 && got.length === 12800 && Math.abs(level - 0.5) < 0.02 && q2 && q2.au[0] === 2 && q2.len === 2 && x.track(7, 1) !== 1,
    "12800 frames in, " + got.length + " in the sound, " + bad + " differ; the input's level read " + level.toFixed(3) + " (the wave is 0.5); a clip of " + steps + " steps, not launched: the clock stands");
  x.w_rec_settle();
  x.w_audiorec(1, 0, 1, 0, 0);
  ok("a synth track's clip is not recorded into", !x.last.ok && /audio track/.test(x.last.err), JSON.stringify(x.last.err));
}
{ // a kit's pads are counted as they are struck, whatever strikes them: what the page lights its pads by
  const x = engine(), hits = (t) => { const L = new Uint8Array(x.memory.buffer, x.w_lanes(t, 0), 128); return Array.from({ length: 16 }, (_, l) => L[l * 8 + 7]); };
  x.w_new();
  const h0 = hits(0);
  x.w_pad(0, 38, 100); x.play(4);
  const h1 = hits(0);
  x.w_seqtype(0, 2); x.w_tumble(0, 0, 0, 36, 0); x.w_tumble(0, 0, 0, 41, 0);     // TUMBLE plays the kit: two notes thrown in
  x.w_launch(0, 0); x.play(BAR * 2);
  const h2 = hits(0), moved = h2.map((n, l) => n !== h1[l] ? l : -1).filter((l) => l >= 0);
  ok("a pad pressed is counted once, and under TUMBLE the pads it strikes are counted and no others", h1[2] === ((h0[2] + 1) & 255) && h1.every((n, l) => l === 2 || n === h0[l]) && moved.join() === "0,5",
    "pad 3 pressed: its count went from " + h0[2] + " to " + h1[2] + "; two bars of TUMBLE with notes for pads 1 and 6: the counts that moved are of pads " + moved.map((l) => l + 1).join(" and ") + " (" + (h2[0] - h1[0]) + " and " + (h2[5] - h1[5]) + " strikes)");
  // Play picks up what was playing, and nothing else
  const y = engine();
  y.w_launch(1, 1); y.play(60);
  y.w_play(0); y.play(20); y.w_play(1); y.play(60);
  const clips = Array.from({ length: 8 }, (_, t) => y.track(t, 1));
  y.w_launch(1, -1); y.play(BAR + 40); y.w_play(0); y.play(10); y.w_play(1); y.play(40);
  const after = Array.from({ length: 8 }, (_, t) => y.track(t, 1));
  ok("stopped and played again, the clips that were playing play, and the silent tracks stay silent", clips.join() === "-1,1,-1,-1,-1,-1,-1,-1" && after.every((c) => c === -1) && y.state()[0] === 1,
    "one clip launched, then stop and play: tracks play clips " + clips.join(" ") + "; that clip stopped, then stop and play: " + after.join(" ") + ", the clock running");
}
{ // a pad's preset and a sampler's, made by the page's own code (js/library.js) and put in by the command
  const x = engine(), cat = x.cat, M = () => x.model(), pad = (t, i) => find(M().tracks[t].devices, "pad", i), bare = ({ id, role, at, ...d }) => d;
  const wave = new Float32Array(1500).map((_, i) => Math.sin(i / 7) * (1 - i / 1500));
  x.w_padsrc(0, 3, 1, 2); x.pad = 3; x.w_set(0, 2, 1, 44); x.pad = 0;       // pad 4 a drum synth, its pitch moved
  x.w_sample(0, 5, wave, "MINE"); x.pad = 5; x.w_set(0, 2, 2, 0.875); x.pad = 0;      // pad 6 a sound only the page holds, tuned
  const kt = M().tracks.findIndex((T, t) => t > 0 && T.type === 0);
  x.w_tracktype(kt, 2);
  const dp = presetOf(M(), 0, -1, cat, "low tom", 3), sp = presetOf(M(), 0, -1, cat, "my hit", 5), bp = presetOf(M(), 0, -1, cat, "", 0);
  x.w_presetload(kt, 9, dp.text);
  const r1 = x.last.result;
  x.w_padsel(kt, 12); x.w_presetload(kt, -1, sp.text);
  const r2 = x.last.result;
  x.play(2);
  const miss = x.track(kt, 19) | 0;
  ok("a kit pad's preset, a drum synth's or a sampler pad's, goes onto a pad of another kit with its values", dp.kind === "pad" && dp.device === "DRUM" && dp.ref === "" && sp.kind === "pad" && sp.ref === "page:MINE" && sp.slot === 5 && bp.ref === ""
    && r1 === 9 && r2 === 12 && canon(bare(pad(kt, 9))) === canon(bare(pad(0, 3))) && canon(bare(pad(kt, 12))) === canon(bare(pad(0, 5))) && miss === 1 << 12,
    dp.name + " for " + dp.device + " onto pad 10; " + sp.name + " for " + sp.device + " onto the chosen pad 13, naming " + sp.ref + ": the engine marks that pad's sound missing (bits " + miss.toString(2) + ") until the page hands it over");
  x.w_sample(kt, 12, wave, "MINE"); x.play(2);
  ok("handed the preset's own copy of its sound, nothing is missing", (x.track(kt, 19) | 0) === 0);
  const st = M().tracks.findIndex((T) => T.type === 1), s2 = M().tracks.findIndex((T, t) => T.type === 0);
  x.w_set(st, 2, 2, 0.3125);
  const mp = presetOf(M(), st, -1, cat, "sampler one");
  x.w_tracktype(s2, 1); x.w_presetload(s2, -1, mp.text);
  const srcOf = (t) => bare(find(M().tracks[t].devices, "src"));
  ok("a sampler's preset goes onto another sampler track", mp.kind === "sampler" && x.last.ok && canon(srcOf(s2)) === canon(srcOf(st)), mp.name + " for " + mp.device + ": " + JSON.stringify(srcOf(s2)).slice(0, 90));
  x.w_presetload(M().tracks.findIndex((T) => T.type === 0), -1, dp.text);
  ok("a pad's preset is refused on a synth track", !x.last.ok && /kit/i.test(x.last.err), JSON.stringify(x.last.err));
  const lib = { presets: [{ name: sp.name, kind: sp.kind, device: sp.device, text: sp.text, sound: { name: "MINE", wav: wavFloat(wave) } }, { name: dp.name, kind: dp.kind, device: dp.device, text: dp.text }], kits: [] };
  const back = await libraryFrom(libraryZip(lib)), heard = back && back.presets[0].sound && wavRead(back.presets[0].sound.wav);
  ok("a preset that carries its sound goes out in the library file and comes back with it", back && back.presets.length === 2 && back.presets[0].text === sp.text && back.presets[0].sound.name === "MINE" && heard.data.every((v, i) => v === wave[i]) && !back.presets[1].sound
    && presetInfo(sp.text).path === "page:MINE", (heard ? heard.data.length : 0) + " frames of MINE beside " + (back ? back.presets[0].name : "?"));
}
{ // routes to and from outside (docs/M0-AUDIT.md 31), by the page's own commands and the calls its audio thread makes
  const x = engine(), M = () => x.model(), out = [];
  const take = (block) => { const n = x.w_midioutn(), q = new Uint16Array(x.memory.buffer, x.w_midiout(), n * 4); for (let i = 0; i < n; i++) out.push({ at: block * 128 + q[i * 4], st: q[i * 4 + 1], d1: q[i * 4 + 2], d2: q[i * 4 + 3] }); };
  let blk = 0;
  const run = (blocks, feed) => { for (let b = 0; b < blocks; b++, blk++) { if (feed) { const g = new Float32Array(x.memory.buffer, x.w_in(), 256); for (let i = 0; i < 128; i++) { g[i] = feed(blk * 128 + i); g[128 + i] = 0; } } take(blk); x.w_render(128); take(blk); } };
  x.w_new(); x.w_master(0.8);
  x.w_toggle(1, 0, 0, 50); x.w_toggle(1, 0, 8, 53);
  run(700);                                             // the notes just entered were sounded: let them ring out
  x.w_route(1 * 4 + 1, 35, 1, 4);
  out.length = 0;
  x.w_launch(1, 0);
  const b0 = blk;
  run(BAR);
  const ons = out.filter((e) => e.st === 0x93), offs = out.filter((e) => e.st === 0x83), t1 = M().tracks[1];
  ok("a track's notes go out as MIDI on its channel, in the frames the clock puts them", t1.mo === 4 && ons.length === 2 && offs.length === 2 && ons[0].d1 === 50 && ons[1].d1 === 53 && Math.abs(ons[1].at - ons[0].at - 44100) <= 32 && Math.abs(ons[0].at - b0 * 128) <= 32 && out.length === 4,
    "the project says channel " + t1.mo + "; two notes out on it, " + (ons.length > 1 ? ons[1].at - ons[0].at : 0) + " frames apart (half a bar is 44100), each ended");
  x.w_play(0); run(4);
  ok("stopping ends what is out there", out.some((e) => e.st === 0xB3 && e.d1 === 123), "the message that ends every note on channel 4 was sent");
  out.length = 0;
  x.w_route(36, 3 * 4, 1, 9); x.w_route(3 * 4 + 1, 35, 1, 2);      // track 4 listens for channel 9 always, and sends on channel 2: so it can be seen to play
  x.w_midiin(1, 0x98, 64, 90); run(2);
  x.w_midiin(1, 0x88, 64, 0); run(2);
  x.w_midiin(-1, 0x91, 65, 90); run(2);
  ok("a note that comes in is played by the chosen track and by a track that listens for its channel", out.filter((e) => e.st === 0x93 && e.d1 === 64).length === 1 && out.filter((e) => e.st === 0x91 && e.d1 === 64).length === 1 && out.filter((e) => e.st === 0x81).length === 1
    && !out.some((e) => e.d1 === 65) && M().tracks[3].mi === 9, "channel 9 with track 2 chosen: out again on channel 4 (track 2) and channel 2 (track 4); channel 2 with nothing chosen: nobody");
  // the input into a track
  const wave = (i) => 0.25 * Math.sin(i / 13);
  let pk0 = 0, pk1 = 0, pk2 = 0;
  const peak = (blocks) => { let p = 0; for (let b = 0; b < blocks; b++, blk++) { const g = new Float32Array(x.memory.buffer, x.w_in(), 256); for (let i = 0; i < 128; i++) { g[i] = wave(blk * 128 + i); g[128 + i] = 0; } const f = new Float32Array(x.memory.buffer, x.w_render(128), 256); for (let i = 0; i < 256; i++) p = Math.max(p, Math.abs(f[i])); } return p; };
  peak(900);                                            // the notes just played ring out first
  pk0 = peak(40);
  x.w_route(37, 5 * 4 + 2, 1, 1);                         // track 6 hears the input's left side
  peak(20); pk1 = peak(40);
  x.w_route(37, 5 * 4 + 2, 0);
  peak(20); pk2 = peak(40);
  ok("the input is heard only through a track told to hear it", pk0 < 1e-5 && Math.abs(pk1 - 0.2996) < 0.005 && pk2 < 1e-5 && (M().tracks[5].ain | 0) === 0,
    "level out " + pk0.toFixed(5) + " with no route, " + pk1.toFixed(4) + " heard through track 6 (the wave of 0.25 at the fader's 0.81 is 0.2025, which the way out bends to 0.2996), " + pk2.toFixed(5) + " with the route taken away");
  x.w_tracktype(7, 3); x.w_route(7 * 4 + 1, 35, 1, 1);
  ok("an audio track's notes cannot go out: it has none", !x.last.ok && /no notes/.test(x.last.err), JSON.stringify(x.last.err));
}
{ // what the engine costs, as a page's meter is told it (docs/M0-AUDIT.md 32)
  const x = engine(), res = () => new Float32Array(x.memory.buffer, x.w_res(), 12).slice();
  x.w_new();
  const r0 = res();
  x.w_insadd(1, -1, x.cat.effects.find((q) => q.name === "REVERB").kind);
  const r1 = res();
  ok("a page is told what the project is reckoned at, and that its own engine sets no budget and cannot time its blocks", r0[10] > 30 && r1[10] - r0[10] === 20 && r1[11] === 0 && r1[2] === 0 && x.cat.effects.find((q) => q.name === "CHORUS").cost === 2,
    "a new project " + (r0[10] / 10).toFixed(1) + " percent of a block on the Move; a reverb more: " + (r1[10] / 10).toFixed(1) + "; budget " + r1[11] + "; the 99th percentile reads " + r1[2]);
}
{ // (docs/M0-AUDIT.md 83) a sound heard before it is chosen, a kit's step put in by its lane, a ghost step, a pad off its pitch
  const x = engine();
  x.w_new(); x.w_play(0); x.play(40);
  const tone = new Float32Array(8000).map((_, i) => Math.sin(i / 7) * 0.5), before = x.play(40).peak, T0 = x.text();
  x.w_preview(tone);
  const during = x.play(40).peak;
  x.w_preview(null);
  x.play(4); const after = x.play(40).peak;
  ok("a sound sent to be heard plays once into the master, stops when asked, and leaves the project as it was", x.last.ok && before < 1e-4 && during > 0.05 && after < 1e-4 && x.text() === T0, "peak before " + before.toFixed(4) + ", while it plays " + during.toFixed(3) + ", after it is stopped " + after.toFixed(4));
  const zc = (r) => r, hearStep = (y, f, blocks = 200) => { let n = 0, last = 0; f(); const r = y.play(blocks, (b, fr) => { for (let i = 0; i < 128; i++) { if (last <= 0 && fr[i] > 0) n++; last = fr[i]; } }); y.play(600); return { rms: r.rms, zc: n }; };
  const y = engine(); y.w_new(); y.w_play(0); y.play(40);
  const alone = hearStep(y, () => y.w_toggle(0, 0, 4, 38));       // pad 3 put on an empty step: it is heard
  y.w_toggle(0, 0, 6, 36); y.play(800);
  const beside = hearStep(y, () => y.w_toggle(0, 0, 6, 38));      // pad 3 put on a step that holds pad 1 already
  ok("a step put in on a kit's lane sounds that pad alone, not the step's other pads", near(alone, beside), "on an empty step " + alone.rms.toFixed(4) + "/" + alone.zc + ", beside another pad's note " + beside.rms.toFixed(4) + "/" + beside.zc);
  y.byId = true; y.pad = 0;
  y.w_lockstep(0, 9); y.w_set(0, 2, 2, 0.9); y.w_lockstep(0, -1);  // a value of pad 1's locked on step 10, which holds no note
  const M = y.model().tracks[0].clips[0], ghost = M.locks.some((l) => l[0] === 9) && !M.notes.some((n) => n[0] === 9 || n.step === 9);
  ok("a value locked on a step with no note is kept: a ghost step", y.last.ok && ghost, JSON.stringify(M.locks));
  { // the ghost step is heard: the kick struck on step 1 is let down to nothing by a lock on step 2, where no note is
    const z = engine(); z.w_new(); z.byId = true; z.pad = 0;
    for (let k = 1; k < 8; k++) z.w_mute(k, 1);
    z.w_toggle(0, 0, 0, 36); z.play(900);
    const plain = hear(z, 0);
    z.w_lockstep(0, 1); z.w_set(0, 2, 7, 0); z.w_lockstep(0, -1);
    const cut = hear(z, 0);
    ok("a ghost step on a kit moves the voice that is sounding: its pad's note is cut short by a level locked at nothing on the next step", z.last.ok && cut.rms < plain.rms * 0.95 && cut.rms > plain.rms * 0.1, "the bar's level " + plain.rms.toFixed(5) + ", with the ghost step " + cut.rms.toFixed(5));
  }
  const lasts = (semis) => { let end = 0; y.w_layer(0, 0, 10, semis, 0.8); y.play(700, (b, fr) => { for (let i = 0; i < 128; i++) if (Math.abs(fr[i]) > 2e-3) end = b; }); y.w_layer(0, 0, 10, semis, 0); y.play(200); return end; };
  const own = lasts(0), up = lasts(7);                  // a one-shot played faster is over sooner: seven semitones up, in two thirds of the time
  ok("a pad played off its pitch by hand sounds higher, and writes nothing", own > 20 && up < own * 0.8 && up > own * 0.5 && y.model().tracks[0].clips[0].notes.length === M.notes.length, "at its own pitch it lasts " + own + " blocks, seven semitones up " + up);
}
{ // (docs/M0-AUDIT.md 84) SEQUENCE, a pad added to another as layers, and a pad baked
  const x = engine(); x.w_new(); x.w_play(0); x.play(40);
  const M = () => x.model(), lays = (pad) => M().tracks[0].devices.filter((q) => q.role === "layer" && q.pad === pad), padDev = (pad) => find(M().tracks[0].devices, "pad", pad), strip = (pad) => find(M().tracks[0].devices, "strip", pad);
  const env = (pad, blocks = 420) => { const e = []; x.w_pad(0, 36 + pad, 100); x.play(blocks, (b, f) => { let p = 0; for (let i = 0; i < 128; i++) p = Math.max(p, Math.abs(f[i])); e.push(p); }); x.w_pad(0, 36 + pad, 0); x.play(300); return e; };
  const top = (e, a, b) => Math.max(...e.slice(a, b)), rms = (e) => Math.sqrt(e.reduce((q, v) => q + v * v, 0) / e.length);
  const place = x.w_layer(0, 1, 0); x.w_padsrc(0, place, 1, 6);          // pad 2: its sample, and a drum synth as a second layer
  x.w_layer(0, 1, 11, 1, 0.2);                                           // which is to come a second after the hit (a fifth of the five seconds there are): block 344
  const stack = env(1);
  x.byId = true; x.pad = 1; x.w_set(0, 12, 5, 5);                        // the pad's mode: the sixth, SEQUENCE
  const seq = env(1), L = lays(1)[0];
  ok("SEQUENCE sounds a layer as long after the hit as its own value says, and STACK sounds it with the hit", strip(1).p[5] === 5 && Math.abs(L.after - 0.2) < 1e-3 && top(seq, 344, 352) > 0.02 && top(seq, 330, 343) < top(seq, 344, 352) * 0.2 && top(stack, 344, 352) < top(seq, 344, 352) * 0.2,
    "after " + L.after + "; in SEQUENCE the blocks before its time " + top(seq, 330, 343).toFixed(4) + ", at its time " + top(seq, 344, 352).toFixed(4) + "; in STACK at that time " + top(stack, 344, 352).toFixed(4));
  x.w_set(0, 12, 5, 0);
  const left = x.w_padstack(0, 1, 0), A = lays(0), ids = new Set([padDev(0).id, padDev(1).id, ...A.map((d) => d.id), ...lays(1).map((d) => d.id)]);
  ok("a pad added to another: everything it holds becomes further layers there, as devices of their own, and it stays as it was", x.last.ok && left === 0 && A.length === 2 && lays(1).length === 1 && ids.size === 5 && A[0].path === padDev(1).path && A[1].type === lays(1)[0].type && Math.abs(A[1].after - 0.2) < 1e-3,
    "left " + left + "; pad 1 has " + A.length + " further layers, pad 2 still " + lays(1).length + "; " + ids.size + " devices of their own");
  x.w_padstack(0, 1, 20);
  ok("added to a pad that holds nothing, its first layer is that pad's first", x.last.ok && !!padDev(20) && padDev(20).path === padDev(1).path && lays(20).length === 1, JSON.stringify([padDev(20) && padDev(20).path, lays(20).length]));
  x.w_padstack(0, 25, 0);
  ok("a pad that holds nothing adds nothing", !x.last.ok, String(x.last.err));
  const settle = (blocks) => { for (let b = 0; b < blocks; b++) { x.play(1); x.w_rec_settle(); } };
  x.w_layer(0, 0, 7, 2, 1);                                              // (pad 1's drum synth layer muted: its noise is never the same twice, and the bake is to be weighed against a hit)
  const before = rms(env(0, 200));
  x.w_padbake(0, 0, 0);
  const began = x.last.ok; settle(900);
  const after = rms(env(0, 200)), D = padDev(0);
  ok("a pad baked holds one sound, in a sampler, that sounds as the pad did", began && lays(0).length === 0 && /^page:.* BK$/.test(D.path) && Math.abs(after - before) < before * 0.05 && before > 0.01,
    "it holds " + D.path + ", " + lays(0).length + " further layers; a hit before " + before.toFixed(4) + ", after " + after.toFixed(4));
  x.w_play(1); x.w_padbake(0, 2, 1);
  const refused = !x.last.ok, why = String(x.last.err);
  x.w_play(0); x.play(600);
  x.w_padbake(0, 2, 1);
  const began2 = x.last.ok; settle(1400);
  const D2 = padDev(2), S2 = strip(2);
  ok("BAKE + FX is refused while the transport runs; stopped, the pad holds what the master heard and goes past the track's effects", refused && began2 && /^page:.* BK$/.test(D2.path) && S2.p[1] >= 4 && !(S2.p[2] > 0) && !(S2.p[3] > 0),
    "while playing: " + why + "; then it holds " + D2.path + ", entering at " + S2.p[1]);
  x.w_padbake(0, 25, 0);
  ok("a pad that holds nothing is not baked", !x.last.ok, String(x.last.err));
}
{ // (docs/M0-AUDIT.md 85) sounds of two channels, and a bake's velocity, channels, tail and undo
  const x = engine(); x.w_new(); x.w_play(0); x.play(40);
  const M = () => x.model(), lays = (pad) => M().tracks[0].devices.filter((q) => q.role === "layer" && q.pad === pad), padDev = (pad) => find(M().tracks[0].devices, "pad", pad);
  const lr = (pad, vel = 100, blocks = 200) => { let l = 0, r = 0, n = 0; x.w_pad(0, 36 + pad, vel); x.play(blocks, (b, f) => { for (let i = 0; i < 128; i++) { l += f[i] * f[i]; r += f[128 + i] * f[128 + i]; n++; } }); x.w_pad(0, 36 + pad, 0); x.play(300); return [Math.sqrt(l / n), Math.sqrt(r / n)]; };
  const settle = (blocks) => { for (let b = 0; b < blocks; b++) { x.play(1); x.w_rec_settle(); } };
  const N = 22050, two = new Float32Array(N * 2), one = new Float32Array(N);
  for (let i = 0; i < N; i++) { one[i] = two[i] = 0.5 * Math.sin(i * 0.05) * (1 - i / N); two[N + i] = 0; }      // the left channel sounds, the right is silent
  x.w_sample(0, 8, two, "LEFT ONLY", 2); x.w_sample(0, 9, one, "ONE", 1); x.w_sample(0, 10, two, "LEFT ONLY", 2);
  const st = lr(8), mo = lr(9);
  ok("a sound of two channels plays each on its own side, and one of one channel plays on both", x.w_soundr(0, 8) !== 0 && x.w_soundr(0, 9) === 0 && x.w_soundlen(0, 8) === N && st[0] > 0.01 && st[1] < st[0] * 0.02 && Math.abs(mo[0] - mo[1]) < mo[0] * 0.02 && mo[0] > 0.01,
    "two channels: left " + st[0].toFixed(4) + ", right " + st[1].toFixed(4) + "; one: " + mo[0].toFixed(4) + ", " + mo[1].toFixed(4));
  const w = wavRead(wavFloat(two, 44100, 2)), w1 = wavRead(wavFloat(one));
  ok("a file written of two channels is read back as two, each as it was", !!w && w.ch === 2 && w.data.length === N * 2 && w.data[100] === two[100] && w.data[N + 100] === 0 && w1.ch === 1 && w1.data.length === N, w ? "ch " + w.ch + ", " + w.data.length + " values" : "not read");
  x.w_padbake(0, 8, 0, 100 + 256); settle(500);
  const bs = lr(8);
  x.w_padbake(0, 10, 0, 100); settle(500);
  const bm = lr(10);
  ok("baked in stereo a pad keeps its sides; baked in mono they are one", /BK$/.test(padDev(8).path) && x.w_soundr(0, 8) !== 0 && bs[1] < bs[0] * 0.02 && Math.abs(bs[0] - st[0]) < st[0] * 0.05 && /BK$/.test(padDev(10).path) && x.w_soundr(0, 10) === 0 && Math.abs(bm[0] - bm[1]) < bm[0] * 0.02 && bm[0] > 0.004,
    "stereo: " + bs.map((v) => v.toFixed(4)) + " (before " + st.map((v) => v.toFixed(4)) + "); mono: " + bm.map((v) => v.toFixed(4)));
  const b100 = lr(1), b50 = lr(1, 50);
  x.w_padbake(0, 1, 0, 50); settle(900);
  const a100 = lr(1), a50 = lr(1, 50);
  ok("a pad baked at a velocity of its own is, struck that hard, as loud as it was; and struck harder, louder", /BK$/.test(padDev(1).path) && Math.abs(a50[0] - b50[0]) < b50[0] * 0.05 && a100[0] > a50[0] * 2 && b50[0] > 0.001,
    "at 50: before " + b50[0].toFixed(4) + ", after " + a50[0].toFixed(4) + "; at 100: before " + b100[0].toFixed(4) + ", after " + a100[0].toFixed(4));
  // undo: a pad of two layers baked, taken back, done again
  const place = x.w_layer(0, 2, 0); x.w_padsrc(0, place, 1, 6); x.w_layer(0, 2, 7, 1, 1);      // (the drum synth layer muted: its noise is never the same twice)
  const was = { path: padDev(2).path, n: lays(2).length, id: lays(2)[0].id, type: lays(2)[0].type, loud: lr(2)[0] };
  x.w_padbake(0, 2, 0); settle(900);
  const baked = { path: padDev(2).path, n: lays(2).length, loud: lr(2)[0] };
  x.w_undo(0);
  const undone = x.last.result, back = { path: padDev(2).path, n: lays(2).length, id: lays(2)[0] && lays(2)[0].id, type: lays(2)[0] && lays(2)[0].type, mute: lays(2)[0] && lays(2)[0].lay[4], loud: lr(2)[0] };
  x.w_undo(1);
  const again = { path: padDev(2).path, n: lays(2).length, loud: lr(2)[0] };
  x.w_undo(0);
  const back2 = { path: padDev(2).path, n: lays(2).length };
  ok("a bake is a step of undo: the pad holds what it held, its layers and their sounds; redo bakes it again without playing it", undone === 1 && /BK$/.test(baked.path) && baked.n === 0 && back.path === was.path && back.n === 1 && back.id === was.id && back.type === was.type && back.mute === 1
    && Math.abs(back.loud - was.loud) < was.loud * 0.02 && again.path === baked.path && again.n === 0 && Math.abs(again.loud - baked.loud) < baked.loud * 0.02 && back2.path === was.path && back2.n === 1,
    JSON.stringify([was.path, was.n, baked.path, baked.n, back.path, back.n, again.path, again.n, back2.path, back2.n]) + "; as loud " + [was.loud, baked.loud, back.loud, again.loud].map((v) => v.toFixed(4)));
  // the tail: with every effect, a set length after the pad's own sound has ended is kept whole
  x.w_padbake(0, 3, 1, 100, 0); settle(1500);
  const len0 = x.w_soundlen(0, 3), p0 = padDev(3).path;
  x.w_undo(0);
  x.w_padbake(0, 3, 1, 100, 1); settle(1500);
  const len1 = x.w_soundlen(0, 3);
  ok("BAKE + FX keeps as long a tail after the pad's own sound as is asked", /BK$/.test(p0) && /BK$/.test(padDev(3).path) && len0 > 1000 && Math.abs(len1 - len0 - 44100) < 4000, "with no tail " + len0 + " frames, with a second " + len1);
  // more bakes than are kept for undo: the oldest is given up, and taking the rest back leaves it baked
  const firsts = [4, 5, 6, 7, 11].map((pad) => { x.w_padbake(0, pad, 0); settle(700); return /BK$/.test(padDev(pad).path); });
  for (let i = 0; i < 5; i++) x.w_undo(0);
  const after = [4, 5, 6, 7, 11].map((pad) => /BK$/.test(padDev(pad).path)), q = x.play(60);
  ok("of more bakes than undo keeps, the oldest stays baked and the rest are taken back", firsts.every(Boolean) && after[0] && !after.slice(1).some(Boolean) && !q.nan, JSON.stringify(after));
}
{ // (docs/M0-AUDIT.md 87) a pad moved, swapped, copied or emptied is a step of undo
  const x = engine(); x.w_new(); x.w_play(0); x.play(40);
  const M = () => x.model(), T = () => M().tracks[0], lays = (pad) => T().devices.filter((q) => q.role === "layer" && q.pad === pad), padDev = (pad) => find(T().devices, "pad", pad);
  const what = (pad) => { const d = padDev(pad); return d ? d.path + "/" + d.id + "/" + lays(pad).length : "-"; }, all = () => [0, 1, 2, 20].map(what).join(" ");
  const loud = (pad) => { let s = 0, n = 0; x.w_pad(0, 36 + pad, 100); x.play(120, (b, f) => { for (let i = 0; i < 128; i++) { s += f[i] * f[i]; n++; } }); x.w_pad(0, 36 + pad, 0); x.play(200); return Math.sqrt(s / n); };
  const place = x.w_layer(0, 1, 0); x.w_padsrc(0, place, 1, 6); x.w_layer(0, 1, 7, 1, 1);      // pad 2: a second layer, muted
  x.w_padmute(0, 0, 1);
  const s0 = all(), l0 = loud(1), m0 = T().pmute;
  x.w_padswap(0, 0, 1);
  const s1 = all(), m1 = T().pmute;
  x.w_undo(0);
  const s2 = all(), l2 = loud(1), m2 = T().pmute;
  x.w_undo(1);
  const s3 = all();
  x.w_undo(0);
  ok("two pads that changed places are put back by undo, layers, sounds and mute, and changed again by redo", s1 !== s0 && s2 === s0 && s3 === s1 && all() === s0 && Math.abs(l2 - l0) < l0 * 0.02 && l0 > 0.005 && m2 === m0 && m1 !== m0, s0 + " | " + s1 + " | " + s2 + "; mutes " + [m0, m1, m2]);
  x.w_padswap(0, 1, 20);
  const moved = all();
  x.w_undo(0);
  ok("a pad moved to an empty one is moved back", moved !== s0 && all() === s0, moved + " | " + all());
  x.w_padcopy(0, 2, 1);
  const copied = all();
  x.w_undo(0);
  const back = all(), lb = loud(1);
  x.w_undo(1);
  const again = all();
  x.w_undo(0);
  ok("a pad copied over another: undo brings back what was there, its layers too; redo the copy", copied !== s0 && back === s0 && again === copied && all() === s0 && Math.abs(lb - l0) < l0 * 0.02, copied + " | " + back);
  x.w_padclear(0, 1);
  const empty = what(1), heard = loud(1);
  x.w_undo(0);
  ok("a pad emptied is brought back by undo, and sounds as it did", empty !== what(1) && heard < 0.0005 && all() === s0 && Math.abs(loud(1) - l0) < l0 * 0.02, empty + " | " + what(1));
  x.w_padclear(0, 25);
  const n0 = x.w_undo(0);
  ok("emptying a pad that holds nothing is no step of undo", n0 === 0 && all() === s0, "undo then gave " + n0);
}
{ // (docs/M0-AUDIT.md 88) a bake onto a new pad; a sound trimmed and made louder, each a step of undo
  const x = engine(); x.w_new(); x.w_play(0); x.play(40);
  const M = () => x.model(), padDev = (pad) => find(M().tracks[0].devices, "pad", pad), settle = (blocks) => { for (let b = 0; b < blocks; b++) { x.play(1); x.w_rec_settle(); } };
  const loud = (pad, blocks = 160) => { let s = 0, n = 0, pk = 0; x.w_pad(0, 36 + pad, 100); x.play(blocks, (b, f) => { for (let i = 0; i < 128; i++) { s += f[i] * f[i]; n++; pk = Math.max(pk, Math.abs(f[i])); } }); x.w_pad(0, 36 + pad, 0); x.play(260); return [Math.sqrt(s / n), pk]; };
  const free = M().tracks[0].devices.filter((d) => d.role === "pad").length, src0 = padDev(0).path, l0 = loud(0)[0];
  const to = x.w_padbake(0, 0, 0, 100 + 512);
  settle(900);
  const D = padDev(to), ln = D ? loud(to)[0] : 0;
  x.w_undo(0);
  ok("a pad baked onto a new pad stays as it was; the first pad that held nothing holds the sound, and undo empties it again", x.last.ok && to >= free && !!D && /BK$/.test(D.path) && padDev(0).path === src0 && Math.abs(ln - l0) < l0 * 0.05 && (!padDev(to) || !padDev(to).path),
    "onto pad " + (to + 1) + ", which holds " + (D && D.path) + "; the pad struck still " + padDev(0).path + "; as loud " + l0.toFixed(4) + " and " + ln.toFixed(4));
  const N = 22050, snd = new Float32Array(N);
  for (let i = 0; i < N; i++) snd[i] = i >= 4410 && i < 13230 ? 0.25 * Math.sin(i * 0.2) : 0;      // silent, then two tenths of a second of sound, then silent
  x.w_sample(0, 12, snd, "QUIET MID");
  x.byId = true; x.pad = 12;
  const P0 = x.dev(0, 2);
  x.w_set(0, 2, 0, 0.2 + 1e-4); x.w_set(0, 2, 1, 0.6);   // its start at a fifth, its end at three fifths: just the sound
  const before = loud(12), n0 = x.w_soundlen(0, 12);
  x.w_sedit(0, 12, 0);
  const trimmed = x.last.ok, n1 = x.w_soundlen(0, 12), P1 = x.dev(0, 2), after = loud(12);
  ok("a sound trimmed is just the part between its start and its end, which are then its whole length, and sounds as it did", trimmed && Math.abs(n1 - 0.4 * N) < 40 && P1.p[0] === 0 && P1.p[1] === 1 && /TRIM$/.test(P1.path) && Math.abs(after[0] - before[0]) < before[0] * 0.03 && n0 === N && !!P0,
    n0 + " frames, then " + n1 + "; it is " + P1.path + "; as loud " + before[0].toFixed(4) + " and " + after[0].toFixed(4));
  x.w_sedit(0, 12, 0);
  const again = !x.last.ok, why = String(x.last.err);
  x.w_sedit(0, 12, 1);
  const normed = x.last.ok, P2 = x.dev(0, 2), big = loud(12), data = new Float32Array(x.memory.buffer, x.w_sound(0, 12), n1), top = data.reduce((m, v) => Math.max(m, Math.abs(v)), 0);
  ok("a sound made as loud as can be has its loudest moment at full level; one with nothing to trim is left alone", again && normed && Math.abs(top - 1) < 1e-3 && /NORM$/.test(P2.path) && Math.abs(big[0] / after[0] - 4) < 0.2, "its peak " + top.toFixed(4) + "; four times as loud: " + (big[0] / after[0]).toFixed(2) + "; a second trim: " + why);
  x.w_undo(0);
  const u1 = x.dev(0, 2).path, lu1 = loud(12)[0];
  x.w_undo(0);
  const u2 = x.dev(0, 2), nu = x.w_soundlen(0, 12);
  x.w_undo(1);
  ok("each is a step of undo: the sound and its start and end come back, and go again by redo", u1 === P1.path && Math.abs(lu1 - after[0]) < after[0] * 0.03 && u2.path === "page:QUIET MID" && nu === N && Math.abs(u2.p[1] - 0.6) < 1e-3 && x.dev(0, 2).path === P1.path && x.w_soundlen(0, 12) === n1,
    [u1, u2.path, nu, x.dev(0, 2).path].join(" | "));
  x.w_sedit(0, 3, 1);
  const builtin = x.last.ok, pb = padDev(3).path;
  x.w_sedit(0, 25, 0);
  ok("a starter sound can be made louder, becoming the project's own; a pad that holds nothing has no sound to change", builtin && /^page:.*NORM$/.test(pb) && !x.last.ok, pb + "; " + x.last.err);
}
{ // tracks with no instrument (docs/M0-AUDIT.md 93): a new project of them, a device added, taken out, kept in the file
  const x = engine(), T = () => fromSnapshot(x.text()).tracks, src = (t) => T()[t].devices.filter((d) => d.role === "src").length;
  x.w_newempty();
  const types = T().map((k) => k.type).join(""), none = T().every((k, t) => src(t) === 0 && k.devices.some((d) => d.role === "seq") && k.devices.some((d) => d.role === "mix"));
  x.w_toggle(0, 0, 0, 60); x.w_launch(0, 0); x.w_play(1);
  const quiet = x.play(BAR).peak;
  x.w_play(0);
  x.w_tracktype(0, 0, 2);                               // a synth, and which: the second of them
  const sd = () => T()[0].devices.find((d) => d.role === "src").type, e = sd(), t0 = T()[0].type, y = engine();
  y.w_newempty(); y.w_tracktype(0, 0);
  const e0 = fromSnapshot(y.text()).tracks[0].devices.find((d) => d.role === "src").type;
  x.w_play(1); x.w_launch(0, 0);
  const loud = x.play(BAR * 2).peak;
  x.w_play(0);
  x.w_tracktype(1, 2);                                  // a Drum Rack on the next
  const text = x.text();
  x.w_tracktype(0, 4);                                  // the synth taken out whole: its clip stays
  const gone = T()[0].type, nn = T()[0].clips[0].notes.length;
  x.w_undo(0);
  const back = T()[0].type + "/" + (sd() === e);
  x.w_undo(0); x.w_undo(0);                             // the rack's adding, then the synth's
  const first = T()[0].type + "" + T()[1].type;
  x.load(new TextEncoder().encode(text));
  const read = T().map((k) => k.type).join("");
  ok("a new project's tracks are empty and silent; a device is added, taken out and brought back by undo, and an empty track is kept in the file",
    types === "44444444" && none && quiet === 0 && t0 === 0 && e !== e0 && loud > 0.01 && gone === 4 && nn === 1 && back === "0/true" && first === "44" && read === "02444444",
    [types, none, quiet, t0 + "/" + e + " not " + e0, loud.toFixed(3), gone, nn, back, first, read].join(" | "));
}
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
