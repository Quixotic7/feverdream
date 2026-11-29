// SPDX-License-Identifier: MPL-2.0
// Tests the engine the page runs (web/fd.wasm) by the commands the page sends, built by the page's own table
// (js/cmds.js): node web/test.mjs, or
// make web-test. No browser and no sound: each test plays into memory and looks at what came out.
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { CALLS, command, sender } from "./js/cmds.js";
import { applyDelta, canon, fromSnapshot } from "./js/model.js";

const wasm = new WebAssembly.Module(readFileSync(join(dirname(fileURLToPath(import.meta.url)), "fd.wasm")));
const BAR = 689;                                        // blocks of 128 in a bar at 120 beats a minute, near enough
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
function engine() {
  const x = { ...new WebAssembly.Instance(wasm, {}).exports };     // a copy: the module's own list of calls cannot be added to
  x._initialize(); x.w_init();
  const tx = sender(x), lock = { c: 0, step: -1 }, shown = x.w_lockstep;
  x.last = null;                                        // the reply to the newest command: { ok, result, rev, err }
  for (const name of Object.keys(CALLS))                // x.w_toggle(...) and the rest: each a command, as the page sends it
    x[name] = (...a) => { const m = command(name, a, { lock }); if (!m) return 0; x.last = tx(m.name, m.k, m.blob); return name === "w_load" ? +x.last.ok : x.last.result; };
  x.w_lockstep = (c, step) => { lock.c = c; lock.step = step; shown(c, step); };       // the page's own knowledge; the engine is only told what to show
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
  x.load = (s) => x.w_load(new Uint8Array(Buffer.from(s, "latin1")));
  x.notes = (t, c) => { const p = x.w_roll(t, c), h = new Uint8Array(x.memory.buffer, p, 4), n = h[2] | h[3] << 8, a = new Uint8Array(x.memory.buffer, p, 4 + n * 4), o = []; for (let i = 0; i < n; i++) o.push({ s: a[4 + i * 4], p: a[5 + i * 4], v: a[6 + i * 4], l: a[7 + i * 4] }); return o; };
  x.solo = (t) => { for (let k = 0; k < 8; k++) x.w_mute(k, k === t ? 0 : 1); };
  return x;
}

{ // the module needs nothing from outside: the audio thread gives it nothing
  ok("the module imports nothing", WebAssembly.Module.imports(wasm).length === 0);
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
  const x = engine(), items = (t) => { const a = new Uint8Array(x.memory.buffer, x.w_arr(), x.w_arrlen()); let o = 0, out = []; for (let k = 0; k < 8; k++) { const n = a[o++]; for (let i = 0; i < n; i++, o += 5) if (k === t) out.push((a[o] | a[o + 1] << 8) + "+" + (a[o + 2] | a[o + 3] << 8) + ":" + a[o + 4]); } return out.sort((p, q) => parseInt(p) - parseInt(q)).join(" "); };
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
  const st = new Uint8Array(x.memory.buffer, x.w_steps(1, 0), 4 + 16 * 4), base = x.w_get(1, 2, 8);
  ok("a lock names its clip and step in the command itself", st[4 + 5 * 4 + 3] === 1 && Math.abs(base - 0.25) > 0.01, "locks on step 6: " + st[4 + 5 * 4 + 3] + ", the track's own value " + base.toFixed(2));
  const y = engine();
  y.w_rename(2, "ELECTRIC"); y.w_clipname(2, 1, "LIFT"); y.w_scenename(1, "RISE");
  const names = (z) => { const u = new Uint8Array(z.memory.buffer); let q = "", i = z.w_cnames(); while (u[i]) q += String.fromCharCode(u[i++]); return q.split("\n"); };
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
    lock: () => { x.w_lockstep(C(), S()); x.w_set(T(), 2, R(27), Math.random()); x.w_lockstep(0, -1); }, unlock: () => { x.w_lockstep(C(), S()); x.w_unlock(T(), R(2) ? R(27) : -1); x.w_lockstep(0, -1); },
    engine: () => x.w_engine(T(), R(3), R(5)), insert: () => x.w_insert(T(), R(5), R(6)), insadd: () => x.w_insadd(T(), R(5) - 1, 1 + R(5)), insmove: () => x.w_insmove(T(), R(4), R(4)),
    power: () => x.w_power(T(), R(6), R(2)), seqtype: () => x.w_seqtype(T(), R(2)), padsrc: () => x.w_padsrc(R(2) ? 0 : 4, R(16), R(2), R(8)), builtin: () => x.w_builtin(T(), R(16), R(17)),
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
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
