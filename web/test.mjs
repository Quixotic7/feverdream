// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Tests the engine the page runs (web/fd.wasm) by the commands the page sends, built by the page's own table
// (js/cmds.js): node web/test.mjs, or
// make web-test. No browser and no sound: each test plays into memory and looks at what came out.
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { CALLS, busyClip, command, gesture, opsFrom, pack, sender } from "./js/cmds.js";
import { applyDelta, canon, fromSnapshot, noteWhy, SHAPE, SHAPE_PLAIN, shaped, shapeHere, shapeOf, TOO_FAR } from "./js/model.js";
import { glideOf, heardShape, nextChord, pairsOf, shapeBend, shapePress } from "./js/shape.js";
import { clipOf, derive, state as stateOf, stepsCut, stepsPut, stepsTake } from "./js/view.js";
import { catalogFrom, chordName, find, locksOf, params, soundName, words } from "./js/devices.js";
import { describe, openDevice, prebuiltWhy, sha256, startEngine } from "./js/extdev.js";
import { chainOf, fxRackText, kitKind, kitOf, libraryFrom, libraryZip, merge, presetInfo, presetOf } from "./js/library.js";
import { bundle, refsOf, unbundle, wavFloat, wavRead } from "./js/bundle.js";
import { hsName } from "./js/harmon.js";
import { rxRead, RX_SLOT } from "./js/badrec.js";
import { pickPoint, Rope, REACH } from "./js/qtpatch.js";
import { VALUES as BRACKISH } from "../tests/brackish/values.js";
import { VALUES as RADIO } from "../tests/badrec/values.js";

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
  x.arm = true;                                         // false: a value set is not to be recorded (KNOB MOVES off, or no hand on it)
  x.fl = undefined;                                     // the flags the next commands go with: undefined, on with the step before (FLAG_CONT); 0, a step of its own, as the page's first edit of a clip; 3, a sound put back (FLAG_BACK)
  x.fl = undefined;                                     // the flags the next commands go with: undefined, on with the step before (FLAG_CONT); 0, a step of its own, as the page's first edit of a clip; 3, a sound put back (FLAG_BACK)
  x.str = (p) => { const u = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]); return s; };
  x.model = () => JSON.parse(x.text());
  x.dev = (t, dv) => { const T = x.model().tracks[t], L = T.devices, slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv];
    return dv === 12 ? find(L, "strip", x.pad) : dv === 2 ? (T.type === 2 ? find(L, "pad", x.pad) : find(L, "src")) : dv === 3 ? find(L, "mix") : slot !== undefined ? find(L, "ins", slot) : dv >= 6 && dv <= 9 ? find(x.model().devices, "fx", dv - 6) : null; };
  const inst = (t, dv) => { const d = x.byId ? x.dev(t, dv) : null; return d ? d.id : 0; };
  for (const name of Object.keys(CALLS))                // x.w_toggle(...) and the rest: each a command, as the page sends it
    x[name] = (...a) => { const m = command(name, a, { lock, inst, arm: x.arm }); if (!m) return 0; x.last = tx(m.name, m.k, m.blob, x.fl); return name === "w_load" ? +x.last.ok : x.last.result; };
  x.w_lockstep = (c, step) => { lock.c = c; lock.step = step; };       // the page's own knowledge: the step rides in each command
  { const fresh = x.w_new; x.w_new = (...a) => { const r = fresh(...a); x.w_arrmode(0); return r; }; }     // a new project with every track and strip on its session: these checks press Play and hear the clips, as before the tracks followed their arrangement (answer 13, docs/M0-AUDIT.md 517)
  x.state = () => new Float32Array(x.memory.buffer, x.w_state(), 180);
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
  ok("the module takes nothing from outside but the seven calls for devices from outside", takes === "env.fd_ext_free env.fd_ext_fx env.fd_ext_meter env.fd_ext_midi env.fd_ext_new env.fd_ext_note env.fd_ext_render", takes);
}
{ // the arrange view's GRID and zoom are the project's (the owner, audit 183): the page reads them from the state's eighth number
  const x = engine(), bits = () => { const v = x.state()[8] | 0; return [(v >> 15) & 7, (v >> 18) & 3]; }, b0 = bits();
  x.w_arrgrid(3, 2);
  const ok1 = x.last.ok, b1 = bits();
  ok("GRID and zoom: kept by the engine and shown to the page", b0[0] === 0 && b0[1] === 1 && ok1 && b1[0] === 3 && b1[1] === 2, `new: grid ${b0[0]}, zoom ${b0[1]}; set to 1/8 and the third: ${ok1 ? "" : "refused (" + x.last.err + "), "}grid ${b1[0]}, zoom ${b1[1]}`);
}
{ // record arm for each track (docs/mockups/arm/NOTES.md): a track armed as well rides on its mute number, as the page reads it (tr: mute & 1, arm >> 1)
  const x = engine(), num = (t) => x.state()[16 + t * 20 + 6] | 0;
  x.w_mute(2, 1); x.w_arm(2, 1);
  const on = num(2), ok1 = x.last.ok;
  x.w_mute(2, 0); x.w_arm(2, 0);
  const off = num(2);
  x.w_tracktype(5, 3); x.w_arm(5, 1);
  const aud = x.last.ok, why = x.last.err || "";
  ok("ARM: a track armed as well is shown to the page beside its mute; an audio track is refused", ok1 && on === 3 && off === 0 && !aud && /audio track/i.test(why), `muted and armed: ${on} (3), both off: ${off} (0); an audio track: ${aud ? "armed" : "refused, " + why.toLowerCase()}`);
}
{ // Shift and a click on an arm button (main.js armAsWell, owner's answer to audit 185): on the chosen track it changes nothing and says it is always armed
  const src = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8");
  const body = (/function armAsWell\(t\) \{[\s\S]*?\n\}/.exec(src) || [""])[0];
  const run = (t, T) => { const sent = [], said = []; new Function("tr", "trackName", "sel", "send", "say", body + "; armAsWell(" + t + ");")(() => T, () => "KIT", { t: 1 }, (...a) => sent.push(a), (w) => said.push(w)); return { sent, said: said.join("") }; };
  const own = run(1, { arm: 0, type: 0 }), own2 = run(1, { arm: 1, type: 0 }), other = run(2, { arm: 0, type: 0 }), aud = run(2, { arm: 0, type: 3 });
  ok("ARM: Shift on the chosen track's own arm changes nothing and says it is always armed; on another track it arms it as well",
    !!body && !own.sent.length && !own2.sent.length && /ALWAYS ARMED/.test(own.said) && other.sent.length === 1 && other.sent[0][0] === "w_arm" && other.sent[0][2] === 1 && !aud.sent.length && /AUDIO TRACK/.test(aud.said),
    `chosen: ${own.sent.length} sent, "${own.said}"; another: ${JSON.stringify(other.sent)}; audio: ${aud.sent.length} sent`);
}
{ // the Move's wheel on a box the page has none of (its MACROS, 19; a modulator, 11 on): the page sends no choice of its own back (docs/M0-AUDIT.md 203)
  const src = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8");
  const body = (/const devCode = [\s\S]*?\nfunction selSync\(\) \{[\s\S]*?\n\}/.exec(src) || [""])[0];
  const sent = [], model = { trk: 0, tracks: [{ type: 0, clip: 0, dev: 1, devices: [{ role: "ins", at: 0 }] }] };
  const sync = new Function("model", "S", "send", "performance", "let seldev = 'sound', syn = null, sel = { t: 0, c: 0 }, showMaster = false, layFor = { slot: -1 }; const select = () => {}, curPad = () => 0, chooseDevice = (k) => { seldev = k; };" + body + "; return { run: selSync, pick: (k) => { seldev = k; }, at: () => seldev };");
  let now = 0;
  const p = sync(model, {}, (...a) => sent.push(a), { now: () => (now += 100) }), T = model.tracks[0], dev = () => sent.filter((a) => a[0] === "w_devsel").map((a) => a[2]);
  p.run(); p.run();
  const first = dev().length;
  for (const d of [19, 12]) { T.dev = d; for (let i = 0; i < 30; i++) p.run(); }
  const none = dev().length === first && p.at() === "sound";
  p.pick("ins0"); p.run(); const mine = dev().at(-1); T.dev = 2; p.run();
  T.dev = 1; for (let i = 0; i < 30; i++) p.run();
  ok("the Move's wheel on MACROS or a modulator is left there by an open page; a device chosen in the page is still sent, and the Move's choice still taken up", !!body && none && mine === 2 && p.at() === "sound", `sent back while on 19 and 12: ${dev().length - first - 1}; chosen here: ${mine}; after the Move's 1: ${p.at()}`);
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
  const x = engine(), items = (t) => { const a = x.view(0, 0).arr; let o = 0, out = []; for (let k = 0; k < 8; k++) { const n = a[o++]; for (let i = 0; i < n; i++, o += 9) if (k === t) out.push((a[o] | a[o + 1] << 8 | a[o + 2] << 16) + "+" + (a[o + 3] | a[o + 4] << 8) + ":" + a[o + 5]); } return out.sort((p, q) => parseInt(p) - parseInt(q)).join(" "); };
  x.w_new(); x.w_toggle(0, 0, 0, 36); x.w_toggle(0, 1, 0, 38);
  x.w_arrrec(1); x.w_launch(0, 0);
  x.play(BAR * 2 + 200);                                // two bars and a little of clip 1
  x.w_launch(0, 1);                                     // clip 2, from the next bar
  x.play(BAR * 2);
  x.w_launch(0, -1);
  x.play(BAR * 2);
  ok("the session is written into the arrangement, by sixteenths", items(0) === "0+48:0 48+32:1", items(0));
}
{ // notes being recorded onto the timeline, as the audio thread tells the page (S.rtl; docs/M0-AUDIT.md 721); and a bend dragged is one step of undo (720)
  const x = engine(), rtl = () => [...new Float32Array(x.memory.buffer, x.w_rtl(), 4)].join();
  x.w_new(); const none = rtl(); x.w_arrseek16(160); x.w_play(1); x.play(60); x.w_rectl(1); const w = rtl();
  x.play(BAR); const r = rtl(); x.play(BAR); const r2 = rtl(); x.w_rec(0); x.w_play(0);
  ok("notes being recorded onto the timeline: the track, where they begin, how long, waiting or recording", none === "-1,0,0,0" && w === "1,176,0,1" && r === "1,176,16,2" && r2 === "1,176,32,2" && rtl() === none, [none, w, r, r2, rtl()].join("; "));
  const g = gesture(), k = { t: 1, c: -1 }, f = [g.flags("ARR_RAMP", k), g.flags("ARR_RAMP", k)]; g.begin(); f.push(g.flags("ARR_RAMP", k));
  ok("a bend dragged is one step of undo, the next drag another", f.join() === "0,1,0", f.join());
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
    rowh: () => x.w_arrview(R(11), 3, 0, R(3) ? R(500) : 0),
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
  ok("what the sequencer writes by itself reaches the copy too", had && canon(model) === canon(JSON.parse(x.text())) && model.tracks[0].items.length >= 8, "arrangement of track 1: " + (model.tracks[0].items || []).join(","));
  {   // a return's macro mapping taken away, its mix back to as it was, and a return's modulator's value: a copy kept by deltas alone stays the
      // project (BETA-18-REVIEW B10, C1, docs/M0-AUDIT.md 299)
    x.w_new(); delta(); let m = fromSnapshot(x.text());
    const step = (what) => { const d = delta(); if (d && !applyDelta(m, d)) m = fromSnapshot(x.text()); return canon(m) === canon(JSON.parse(x.text())) ? "" : what; };
    let bad = "";
    x.w_map(8, 0xFFFFFF00, 0, 2, 0, 0, -0.3); bad = bad || step("a return's macro mapped");
    x.w_map(8, 0xFFFFFF00, 0, 2, 0, 4); bad = bad || step("its mapping taken away (smm)");
    x.w_stripfx(0, 4, 0, 1); bad = bad || step("return A muted");
    x.w_stripfx(0, 4, 0, 0); bad = bad || step("return A unmuted (strips)");
    x.w_mod(8, 1, -1, 1); bad = bad || step("an LFO on return A");
    const v0 = JSON.stringify((JSON.parse(x.text()).devices || []).find((dd) => dd.role === "smod"));
    x.w_set(0, 64, 0, 0.77); bad = bad || step("its first value set, as a page sends it (a return's modulator's value)");     // (on the chosen track's address, dv 64: modDv)
    if (!bad && JSON.stringify((JSON.parse(x.text()).devices || []).find((dd) => dd.role === "smod")) === v0) bad = "the modulator's value did not change: nothing tested";
    ok("a client's copy kept by deltas alone follows a return's maps, mix and modulator values", !bad, bad || "all six as the project");
  }
  {   // the strips' timelines (docs/ARRANGER-STRIPS-SPEC.md 2, answer 8, docs/M0-AUDIT.md 515): a delta's "arrs" entry with t 8 to 10 goes to
      // model.stl[t - 8], the head's "stl"; all three back to nothing, the copy has none, as the head
    x.w_new(); delta(); let m = fromSnapshot(x.text());
    const step = (what) => { const d = delta(); if (d && !applyDelta(m, d)) m = fromSnapshot(x.text()); return canon(m) === canon(JSON.parse(x.text())) ? "" : what; };
    let bad = "";
    x.w_sclip(2, 3, 0, 32); bad = bad || step("the master's clip made");
    x.w_arrlay(10, 16, 32, 0); bad = bad || step("the master's clip laid on its timeline");
    x.w_arredit(10, 20, 3, 32); bad = bad || step("the master's item split");
    x.w_arredit(10, 16, 5); x.w_arredit(10, 40, 5); bad = bad || step("the master's items taken out: no strip holds anything");
    if (!bad && m.stl) bad = "the copy kept the strips' timelines when the head has none";
    x.w_arrlane(8, 0, 1, 8, 0.25); bad = bad || step("a point on return A's pan lane (its lane made)");
    x.w_arrlane(8, 2, -1); bad = bad || step("return A's points taken out (its lane stays)");
    x.w_new(); delta(); m = fromSnapshot(x.text());     // a row's own height, a return's and a track's, and small again (550)
    x.w_arrview(9, 3, 0, 120); bad = bad || step("return B's row made taller"); if (!bad && !(m.stl && m.stl[1].ah === 120)) bad = "return B's height is not in the copy";
    x.w_arrview(9, 3, 0, 0); bad = bad || step("return B's row small again"); if (!bad && m.stl) bad = "the copy kept the strips' timelines for a row made small again";
    x.w_arrview(2, 3, 0, 200); bad = bad || step("track 3's row made taller"); if (!bad && m.tracks[2].ah !== 200) bad = "track 3's height is not in the copy";
    x.w_arrput(2, 4, 1, 0); bad = bad || step("an item on it");
    x.w_arrview(2, 3, 0, 0); bad = bad || step("track 3's row small again"); if (!bad && "ah" in m.tracks[2]) bad = "track 3's copy kept a height";
    ok("a client's copy kept by deltas alone follows the returns' and the master's timelines, and every row's height", !bad, bad || "all eleven as the project");
  }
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
  {   // BRACKISH's words are the approved mockup's, every value at each place it can stand (751)
    const y = cat.types.find((q) => q.name === "BRACKISH");
    let wrong = "", tried = 0;
    for (const q of y ? BRACKISH : []) {
      const mine = y.params.find((p) => p.id === q.id), at = q.kind === "cont" ? Array.from({ length: 998 }, (_, i) => i / 997) : Array.from({ length: q.max - q.min + 1 }, (_, i) => q.min + i);
      for (const v of q.key === "speed" ? [] : at) { tried++; const a = words(cat, mine, v).replace(" %", "%"), b = q.say(v); if (a !== b) wrong = wrong || q.label + " at " + v + ": the page '" + a + "', the mockup '" + b + "'"; }
    }
    ok("the page words BRACKISH's values as the approved mockup does", !wrong && tried > 19000, wrong || tried + " places");
  }
  {   // .. and so are BAD RECEPTION's (808)
    const y = cat.types.find((q) => q.name === "BAD RECEPTION");
    let wrong = "", tried = 0;
    for (const [i, q] of y ? RADIO.entries() : []) {
      const mine = y.params.find((p) => p.id === i), at = q.kind === "cont" ? Array.from({ length: 998 }, (_, n) => n / 997) : Array.from({ length: q.max - q.min + 1 }, (_, n) => q.min + n);
      for (const v of at) { tried++; const a = words(cat, mine, v).replace(" %", "%"), b = q.say(v).replace("-0.0", "0.0"); if (a !== b || mine.label !== q.label) wrong = wrong || q.label + " at " + v + ": the page '" + a + "', the mockup '" + b + "'"; }
    }
    ok("the page words BAD RECEPTION's values as the approved mockup does", !wrong && tried > 18000, wrong || tried + " places");
  }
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
{ // a kind of effect worded from the catalog alone, sounding when added while it plays. (TREMOLO, the one effect with no
  // picture of its own, is retired into MOTION: docs/mockups/fx/NOTES.md. Every built-in effect has a picture now; CRUSH
  // stands in, as a small effect the catalog words)
  const x = engine(), trem = x.cat.effects.find((y) => y.name === "CRUSH");
  x.w_new(); x.w_toggle(1, 0, 0, 48); x.w_note(1, 0, 0, 48, 100, 16);
  const before = hear(x, 1);
  const mem0 = x.memory.buffer.byteLength;
  x.w_launch(1, 0); x.play(40);
  x.w_insadd(1, -1, trem ? trem.kind : -1);            // added while it plays
  const grew = x.memory.buffer.byteLength - mem0, d = find(x.model().tracks[1].devices, "ins", 0), m = params(x.cat, d);
  x.byId = true; x.w_set(1, DV_INS1, 1, 1); x.w_set(1, DV_INS1, 0, 0.9);
  const withIt = hear(x, 1);
  ok("every built-in effect has a picture of its own, and the retired ones are not listed", !!trem && trem.cat === "effect" && x.cat.effects.every((y) => y.panel !== "" || y.uid) && !x.cat.effects.some((y) => ["TREMOLO", "CAT DELAY", "CAT COMP", "CAT LOFI", "CAT CHOR"].includes(y.name)),
    x.cat.effects.filter((y) => y.panel === "" && !y.uid).map((y) => y.name).join(", ") || "all have one");
  ok("its values are worded from the catalog alone, and it sounds", !!d && d.type === trem.type && m.size === 3 && /%$/.test(m.get(0).text) && /%$/.test(m.get(1).text) && m.get(0).lock === 1 && !near(before, withIt),
    [...m.values()].map((p) => p.label + " " + p.text).join(", ") + "; level " + before.rms.toFixed(4) + " to " + withIt.rms.toFixed(4));
  ok("adding a device while playing takes no new memory", grew === 0, grew + " bytes");
  const st = stateOf(x.state(), x.model(), x.cat);
  ok("the page reads a track's devices from its own copy", st[16 + 20 + 10] === trem.kind && st[16 + 20 + 8] === 0 && Math.abs(st[16 + 20 + 7] - 0.72) < 1e-3 && soundName(x.cat, "builtin:0") === "KICK");
}
{ // a project as the build before instance ids saved it (format 1) opens as format 2
  const x = engine();
  const okLoad = x.load(fixture("everything.v1.json")), m = x.model(), src1 = find(m.tracks[1].devices, "src"), L = m.tracks[1].clips[0].locks;
  ok("a format 1 project opens, and its locks name their track's sound", okLoad === 1 && m.feverdream === 6 && L.length === 2 && L.every((l) => l[1] === src1.id && l[2] === 8) && m.tracks.every((k) => k.devices.filter((d) => d.role === "ins").length === 4),
    "locks of track 2: " + JSON.stringify(L) + ", its sound is device " + src1.id);
  const y = engine();
  y.load(fixture("kitlocks.v1.json"));
  const k0 = y.model().tracks[0], k4 = y.model().tracks[4], on = (k, step) => k.clips[0].notes.filter((n) => n[0] === step).map((n) => find(k.devices, "pad", n[2] - 36).id).sort();
  const l0 = k0.clips[0].locks.filter((l) => l[0] === 2).map((l) => l[1]).sort(), l4 = k4.clips[0].locks.filter((l) => l[0] === 5).map((l) => l[1]).sort();
  ok("a kit's format 1 lock becomes one for each pad that sounded on its step", l0.length === 2 && JSON.stringify(l0) === JSON.stringify(on(k0, 2)) && JSON.stringify(l4) === JSON.stringify(on(k4, 5)), "pads' devices " + l0.join(",") + " and " + l4.join(","));
  const t1 = y.text(), z = engine(); z.load(t1);
  ok("the format written now comes back exactly", z.text() === t1 && /"feverdream":6/.test(t1));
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
  ok("a send to the old third return becomes a chorus on that track, as loud as it was, its MIX then as DRY/WET, as loud and in the same balance (docs/M0-AUDIT.md 233)", res === 5 && m.feverdream === 6 && rets === "DELAY REVERB MASTER" && !!cho(1) && Math.abs(cho(1).p[2] - 0.45 * 0.45 / 2) < 1e-3
    && Math.abs(cho(1).p[1] - 0.7) < 1e-3 && !!cho(2) && cho(2).at === 1 && Math.abs(cho(2).p[2] - 0.2625 * 0.2625 / 2) < 1e-3 && Object.keys(find(m.tracks[1].devices, "mix").p).length === 4,
    "result " + res + "; the returns are " + rets + "; the bass's chorus mixes " + (cho(1) ? cho(1).p[2] : "nothing") + ", the keys' sits at place " + (cho(2) ? cho(2).at + 1 : 0));
  const y = engine();
  y.w_new(); for (let i = 0; i < 4; i++) y.w_insadd(1, -1, 1);
  const full = y.text().replace('"feverdream":6', '"feverdream":2').replace(/("role":"mix","at":0,"type":64,"ver":1,"on":1,"p":\{[^}]*)\}/g, '$1,"4":0.5000}');
  y.load(full);
  ok("a track with no room for the chorus loses it, and the opener is told", y.last.ok && (y.last.result & 12) === 12 && y.model().tracks[1].devices.filter((d) => d.role === "ins").length === 4, "result " + y.last.result);
}
{ // the strips in the page (docs/mockups/move-screen 36; docs/M0-AUDIT.md 237): an effect put in, a lock on a strip's clip put and taken off, a clip named,
  // copied and deleted, and each reaches a client's copy
  const x = engine();
  x.w_new();
  const drive = x.cat.effects.find((z) => z.name === "DRIVE").kind;
  x.w_stripfx(0, 0, drive);
  const sfx = () => (x.model().devices || []).filter((d) => d.role === "sfx");
  const put = sfx().length === 1 && sfx()[0].at === 1 && x.cat.byType.get(sfx()[0].type).name === "DRIVE";
  x.w_slock(0, 2, 16, 1, 0.7);                         // return A's DELAY (its first place, dv 16): FEEDBACK on step 3
  const sc = () => ((x.model().sclips || [])[0] || []).find((q) => q.i === 0) || { locks: [] };
  const locked = sc().locks.length === 1 && sc().locks[0][0] === 2 && Math.abs(sc().locks[0][3] - 0.7) < 1e-4;
  x.w_slock(0, 4, 52, 0, 0.3);                         // its MIX's LEVEL on step 5
  const mixLock = sc().locks.length === 2;
  x.w_sunlock(0, 2, 16, 1);
  const off = sc().locks.length === 1;
  x.w_sclip(0, 11, 0, -1, "THROW");
  const named = sc().name === "THROW";
  x.w_sclip(0, 10, 3);
  const copied = (((x.model().sclips || [])[0] || []).find((q) => q.i === 3) || {}).name === "THROW";
  x.w_sclip(0, 12, 3);
  const deleted = !((((x.model().sclips || [])[0] || []).find((q) => q.i === 3) || {}).locks || []).length;
  ok("a strip's effect, its clip's locks, its clip's name, a copy and a delete reach a client's copy", put && locked && mixLock && off && named && copied && deleted,
    [put, locked, mixLock, off, named, copied, deleted].join(","));
}
{ // the page's own step calls on a strip's address, 8 + s, as the engine takes them since 255 (docs/M0-AUDIT.md 266): a step on and off,
  // a value back to its own, a lock taken off by its device; a step pasted from a track carries its MIX lock onto the return's MIX
  // and drops one whose kind the return has not; an effect's preset onto a return
  const x = engine();
  x.w_new();
  const sc = () => ((x.model().sclips || [])[0] || []).find((q) => q.i === 0) || { notes: [], locks: [], trigs: [] };
  x.w_toggle(8, 0, 3, 60);                             // return A's step 4 on, by the track's NOTE_TOGGLE
  const on = sc().notes.some((n) => n[0] === 3);
  x.w_trig(8, 0, 3, 0, 40); x.w_stepunset(8, 0, 3, 0);  // its chance to 40, then back to its own
  const tg = (sc().trigs || []).find((g) => g[0] === 3), back = !tg || tg[1] === 100;
  x.w_lockput(8, 0, 5, 0xFFFFFF00, 0, 0.3);            // a lock on its MIX's level on step 6, by the track's PARAM_SET; then off by PARAM_UNLOCK
  const lk = sc().locks.length === 1;
  x.w_lockdel(8, 0, 5, 0xFFFFFF00, 0);
  const unl = sc().locks.length === 0;
  x.w_toggle(8, 0, 3, 60);
  const offd = !sc().notes.some((n) => n[0] === 3);
  const tk = x.model().tracks[1], mix = find(tk.devices, "mix");
  x.w_insadd(1, -1, x.cat.effects.find((z) => z.name === "CHORUS").kind);
  const ch = (x.model().tracks[1].devices || []).find((d) => d.role === "ins");
  x.w_lockcarry(8, 0, 7, mix.id, 0, 0.4, 1);          // track 2's level lock pasted onto return A: onto A's level
  x.w_lockcarry(8, 0, 7, ch.id, 0, 0.6, 1);           // its CHORUS's lock: return A has no CHORUS, dropped
  const car = sc().locks.filter((l) => l[0] === 7), carried = car.length === 1 && (car[0][1] >>> 0) === 0xFFFFFF00 && car[0][2] === 0;
  const pre = JSON.stringify({ "feverdream-preset": 1, dw: 1, name: "CH", device: { type: ch.type, p: ch.p } }), n0 = (x.model().devices || []).filter((d) => d.role === "sfx" && d.at < 4).length;
  x.w_presetload(8, -1, pre);                           // the CHORUS's preset onto return A: one more effect, at the end of its chain
  const added = (x.model().devices || []).filter((d) => d.role === "sfx" && d.at < 4).length === n0 + 1;
  ok("the page's step calls reach a strip by its address: on, off, a value back, a lock on and off; a pasted lock carried or dropped; an effect's preset onto a return",
    on && back && lk && unl && offd && carried && added, [on, back, lk, unl, offd, carried, added].join(","));
}
{ // a strip's effect swapped in its place, one command and one step of undo, as a track's swap; refused, the old one stays (review 13)
  const x = engine();
  x.w_new(); x.fl = 0;                                 // (each command a step of its own, as a page's first edit of a gesture)
  const kd = (nm) => x.cat.effects.find((z) => z.name === nm).kind, names = () => ((x.model().devices || []).filter((d) => d.role === "sfx" && d.at >= 8).sort((p, q) => p.at - q.at)).map((d) => x.cat.byType.get(d.type).name).join(",");
  x.w_stripfx(2, 0, kd("DRIVE")); x.w_stripfx(2, 0, kd("LOFI"));
  const before = names();
  x.w_stripfx(2, 5, 0, kd("CHORUS"));
  const swapped = names(), why = x.last.err || "";
  x.w_stripfx(2, 5, 1, 4000);
  const refused = !x.last.ok && names() === swapped;
  x.w_undo();
  const back = names() === before;
  ok("a strip's effect swapped in its place, refused whole, undone in one step", before === "DRIVE,LOFI" && swapped === "CHORUS,LOFI" && refused && back, [before, swapped, refused, back, why].join(" / "));
}
{ // a strip's macros, mappings and modulators from the page, as a track's (part 37; docs/M0-AUDIT.md 248): commands at FD_NT + s;
  // a macro on return A's MIX LEVEL and its DELAY's FEEDBACK, a modulator added; each in a client's copy
  const x = engine();
  x.w_new(); x.fl = 0;
  x.w_map(8, 0xFFFFFF00, 0, 2, 0, 0, -0.3);            // macro 1 on return A's LEVEL, 0.3 down
  const r1 = x.last;
  const fb = x.model().devices.find((d) => d.role === "fx" && d.at === 0);
  x.w_map(8, fb.id, 1, 2, 0, 0, 0.3);                   // .. and on its DELAY's FEEDBACK
  x.w_macro(8, 0, 1);
  const mm = (x.model().smm || [])[0] || {}, maps = mm.maps || [];
  x.w_mod(8, 1, -1, 1);                                 // an LFO on return A
  const mod = (x.model().devices || []).some((d) => d.role === "smod" && d.at === 0);
  ok("a strip's macro reaches its MIX and its effect, and a modulator goes on it, from the page", r1.ok && maps.length === 2 && Math.abs((mm.mac || [])[0] - 1) < 1e-4 && mod,
    [r1.ok ? "level mapped" : "level refused: " + r1.err, maps.length + " maps", "macro " + ((mm.mac || [])[0]), mod ? "LFO there" : "no LFO"].join(", "));
}
{ // the returns' and the master's 24 modulators all reach a page's copy (BETA-18-REVIEW A2, docs/M0-AUDIT.md 285)
  const x = engine();
  x.w_new(); x.fl = 0;
  let took = 0;
  for (const t of [8, 9, 10]) for (let i = 0; i < 8; i++) { x.w_mod(t, 1, -1, 1 + (i % 3)); took += x.last.ok ? 1 : 0; }
  const smods = (x.model().devices || []).filter((d) => d.role === "smod");
  const each = [0, 1, 2].map((s) => smods.filter((d) => d.at >= 8 * s && d.at < 8 * s + 8).length);
  ok("all 24 modulators of both returns and the master are in a page's copy of the project", took === 24 && smods.length === 24 && each.every((n) => n === 8), took + " added; the page has " + each.join("/"));
}
{ // the last of a strip's clips that held anything deleted: a client's copy holds none, as the file does (review 10)
  const x = engine();
  x.w_new();
  x.w_slock(0, 2, 16, 1, 0.7);
  const had = ((x.model().sclips || [])[0] || []).length === 1;
  x.w_sclip(0, 12, 0);
  const none = !((x.model().sclips || [])[0] || []).length;
  ok("the last strip clip that held anything deleted is gone from a client's copy too", had && none, [had, none].join(","));
}
{ // a strip sequences as a track does (part 37; docs/M0-AUDIT.md 242, 244): a step on, its LENGTH, NUDGE, CHANCE, CONDITION, FUNCTION, a SEQ tool, off;
  // each reaches a client's copy, and the clip comes back from its file
  const x = engine();
  x.w_new();
  const sc = () => ((x.model().sclips || [])[1] || []).find((q) => q.i === 0) || { notes: [], trigs: [] };
  x.w_sstep(1, 2, 0, -1);                              // return B's step 3 on
  const on = sc().notes.length === 1 && sc().notes[0][0] === 2;
  x.w_sstep(1, 2, 1, 48); x.w_sstep(1, 2, 2, 6); x.w_sstep(1, 2, 3, 40); x.w_sstep(1, 2, 4, 3); x.w_sstep(1, 2, 5, 2);
  const n = sc().notes[0] || [], g = (sc().trigs || []).find((q) => q[0] === 2) || [];
  const vals = n[4] === 48 && n[1] === 6 && g[1] === 40 && g[2] === 3 && g[4] === 2;
  const y = engine(); y.load(x.text());
  const back = JSON.stringify(((y.model().sclips || [])[1] || [])[0].notes) === JSON.stringify(sc().notes);
  x.w_sstep(1, 3 + 16 * 0, 7, 0);                      // REVERSE over its loop: step 3 to step 14
  const rev = sc().notes.length === 1 && sc().notes[0][0] === 13;
  x.w_sstep(1, 13, 0, 0);
  const off = sc().notes.length === 0;
  x.w_sstep(1, 5, 1, 30);
  const refused = !x.last.ok;                           // (an off step has no length to set)
  ok("a strip's step goes on, takes its values and a SEQ tool, comes back from its file and goes off", on && vals && back && rev && off && refused, [on, vals, back, rev, off, refused].join(","));
}
{ // routes and what the returns hold are the project's: saved, opened, and in a client's copy
  const x = engine();
  x.w_new(); x.w_route(1 * 4 + 3, 2 * 4 + 2, 1); x.w_route(5 * 4 + 1, 6 * 4 + 0, 1); x.w_return(1, 2);
  const m = x.model(), y = engine(), xt = x.text(); y.load(xt);
  x.w_route(2 * 4 + 3, 1 * 4 + 2, 1);
  const loop = x.last;
  x.w_return(0, 2);
  ok("routes and the returns are saved and come back", m.tracks[1].out === 3 && m.tracks[5].evto === 7 && x.cat.byType.get(find(m.devices, "fx", 1).type).name === "CHORUS" && y.text() === xt
    && !loop.ok && /loop/.test(loop.err) && x.last.ok && x.cat.byType.get(find(x.model().devices, "fx", 0).type).name === "CHORUS", loop.err + " / " + x.last.err);     // (both may hold the same since part 35: 233)
}
{ // one track's sound into all the others, and its notes to several: saved and opened; a file from before keeps its one route (docs/M0-AUDIT.md 136)
  const x = engine();
  x.w_new();
  for (let u = 0; u < 8; u++) if (u !== 1) x.w_route(1 * 4 + 3, u * 4 + 2, 2);
  x.w_route(1 * 4 + 3, 32, 0);                          // and not to the master itself
  x.w_route(1 * 4 + 1, 2 * 4, 2); x.w_route(1 * 4 + 1, 3 * 4, 2);
  const m = x.model(), saved = x.text(), y = engine(); y.load(saved);
  const n = y.model(), old = engine();
  old.load(saved.replace(/"outs":\d+,"nomst":\d+,"evs":\d+,/g, ""));     // as an older engine wrote it: the first of each, the master taken away
  const o = old.model().tracks[1];
  x.w_route(1 * 4 + 3, 3 * 4 + 2, 0);
  const one = x.model().tracks[1].outs;
  ok("a track's sound goes into all seven others and its notes to two, saved and opened; a file from before keeps its first; one taken away leaves the rest",
    m.tracks[1].outs === 0xfd && m.tracks[1].nomst === 1 && m.tracks[1].evs === 12 && m.tracks[1].out === 1 && n.tracks[1].outs === 0xfd && y.text() === saved
    && o.outs === 1 && o.nomst === 1 && o.evs === 4 && one === 0xf5, JSON.stringify([m.tracks[1].outs, m.tracks[1].nomst, m.tracks[1].evs, o.outs, o.nomst, o.evs, one]));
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
  {   // any clip's peaks, for the arranger (docs/M0-AUDIT.md 551): the session's clip's as its own outline, its item's own clip's the same; none where there is no sound
    const pk = (t, c) => new Uint8Array(x.memory.buffer, x.w_peaks(t, c), 132).slice(), sounds = () => x.state()[178] >> 18 & 63;
    const s0 = sounds(), a = pk(3, 0), e = pk(3, 1), k = pk(0, 0), off = pk(40, 200);
    x.w_arrput(3, 4, 1, 0); x.w_arredit(3, 64, 6);
    const own = x.model().tracks[3].clips.find((c) => c.i >= 16), o = own ? pk(3, own.i) : null, s1 = sounds();
    x.w_sample(3, 6, tone, "OTHER");
    const s2 = sounds(), quiet = (w) => w.every((v) => v === 0);
    ok("any audio clip's 128 peaks, the timeline's own clips too; none where there is no sound; and the track's sounds said to be others when one is",
      a.join() === wave.join() && !!o && o.join() === a.join() && quiet(e) && quiet(k) && quiet(off) && s1 === s0 && s2 !== s1,
      "own clip " + (own && own.i) + ", the sounds' six bits " + s0 + ", " + s1 + ", then " + s2);
  }
  const p = params(x.cat, src);
  ok("LOOP's values are worded from the catalog (WARP's FOR the seventh, docs/M0-AUDIT.md 177)", p.get(0).text.trim() === "REPITCH" && p.get(2).label === "PITCH" && p.size === 7 && p.get(6).text.trim() === "TONES", [...p.values()].map((v) => v.label + " " + v.text.trim()).join(", "));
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
  const y = x.cat.effects.find((e) => e.name === "PULSE GATE");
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
// ---------------------------------------------------------------- draft 1 of the interface, in the page's own engine (devices/README.md): MODAL, in C++, forty values, on a pad
{
  const here = dirname(fileURLToPath(import.meta.url)), bytes = readFileSync(join(here, "devices/modal.wasm"));
  const d = openDevice(bytes).descs[0];
  const mk = () => {
    const e = startEngine(wasm, [{ name: "MODAL", bytes }]), x = { ...e.x }, tx = sender(x);
    for (const name of Object.keys(CALLS)) x[name] = (...a) => { const m = command(name, a, { lock: { c: 0, step: -1 }, inst: () => 0 }); x.last = tx(m.name, m.k, m.blob); return name === "w_load" ? +x.last.ok : x.last.result; };
    x.str = (p) => { const u = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]); return s; };
    x.text = () => Buffer.from(new Uint8Array(x.memory.buffer, x.w_save(), x.w_savelen())).toString("latin1");
    x.model = () => JSON.parse(x.text());
    x.out = []; x.rec = (blocks) => { for (let b = 0; b < blocks; b++) { const f = new Float32Array(x.memory.buffer, x.w_render(128), 128); for (let i = 0; i < 128; i++) x.out.push(f[i]); } };
    x.peak = (a, b) => { let p = 0; for (let i = a; i < b && i < x.out.length; i++) p = Math.max(p, Math.abs(x.out[i])); return p; };
    x.set = (t, c, id, step, dev, v) => tx("PARAM_SET", { t, c, dv: -1, pad: -1, a: id, b: step, d: dev, v });
    x.play = (t) => { x.rec(344 * 3); x.w_play(0); x.rec(344); x.out.length = 0; x.w_launch(t, 0); x.rec(655); };
    return { e, x };
  };
  const { e, x } = mk(), cat = catalogFrom(x.str(x.w_catalog())), y = cat.engines.find((q) => q.name === "MODAL"), row = y && cat.byType.get(y.type);
  ok("a C++ device's module describes itself as draft 1 has it: forty values, its version, a place on a pad; and it takes nothing from outside", d.api === 1 && d.uid === "feverdream.modal" && d.vals.length === 40 && d.version === 1 && d.pad
    && d.lockw > 0 && WebAssembly.Module.imports(new WebAssembly.Module(bytes)).length === 0 && e.loaded.length === 1 && !!y && row.params.length === 40 && row.pages.length === 5 && row.pad === 1 && row.dver === 1,
    d.name + " (" + d.uid + "), " + d.vals.length + " values, version " + d.version + ", pad " + d.pad + "; in the catalog " + (row ? row.params.length + " values on " + row.pages.length + " pages, pad " + row.pad : "missing"));
  x.w_new(); x.w_master(0.5);
  x.w_toggle(1, 0, 0, 60); x.w_note(1, 0, 0, 60, 100, 4);
  x.w_toggle(1, 0, 8, 60); x.w_note(1, 0, 8, 60, 100, 4);
  x.w_engine(1, y.kind, 0);
  const src = () => find(x.model().tracks[1].devices, "src");
  x.set(1, -1, 2, -1, src().id, 1);                     // the first mode's decay at its longest, so a note rings past its step
  x.set(1, 0, 34, 8, src().id, 0);                      // LEVEL, value 34, locked at nothing on the second note
  x.play(1);
  const first = x.peak(0, 4000), ring = x.peak(12000, 20000), second = x.peak(44100, 50100);
  ok("on a synth track it plays, and a step's lock on its 35th value crosses with the note (every word of the locks, lockw)", first > 0.02 && ring > 0.003 && second < 0.0005 && e.live() === 1,
    "the first note at " + first.toFixed(4) + ", still " + ring.toFixed(4) + " a third of a second on; the second, LEVEL locked at nothing, at " + second.toFixed(5));
  x.set(1, 0, 34, 2, src().id, 0);                      // .. and on step 2, where no note is: what sounds takes it (the trigless lock, through lockw)
  x.play(1);
  const first2 = x.peak(0, 4000), ring2 = x.peak(12000, 20000);
  ok("a step's lock with no note reaches what is sounding", first2 > 0.02 && ring2 < 0.0005, "the note at " + first2.toFixed(4) + ", after the step that locks LEVEL at nothing " + ring2.toFixed(5) + " (" + ring.toFixed(4) + " without)");
  const kt = x.model().tracks.findIndex((T) => T.type === 2), pad = 4, note = 36 + pad;
  x.w_engine(1, 0, 0); x.w_toggle(1, 0, 0, 60); x.w_toggle(1, 0, 8, 60); x.rec(8);      // (the synth track's notes out: the checks hear the pad alone)
  const r = x.w_padsrc(kt, pad, 2, y.kind), dev = () => find(x.model().tracks[kt].devices, "pad", pad);
  x.w_toggle(kt, 0, 0, note); x.w_note(kt, 0, 0, note, 110, 4);
  x.w_toggle(kt, 0, 8, note); x.w_note(kt, 0, 8, note, 110, 4);
  x.set(kt, 0, 34, 8, dev().id, 0);
  x.set(kt, -1, 38, -1, dev().id, 0.25);                // BASE turned, to find in the file
  x.play(kt);
  const hit = x.peak(0, 6000), hit2 = x.peak(44100, 50100);
  ok("on a kit's pad it is the pad's sound, and a lock on its 35th value comes with the hit", r === pad && dev().uid === "feverdream.modal" && dev().type === y.type && hit > 0.02 && hit2 < 0.0005 && e.live() === 1,
    "PAD_SOURCE gave " + r + "; the pad holds " + (dev() ? dev().uid : "?") + "; the first hit at " + hit.toFixed(4) + ", the second (LEVEL locked at nothing) at " + hit2.toFixed(5) + "; " + e.live() + " state exists");
  const text = x.text(), b = mk().x;
  b.w_load(new Uint8Array(Buffer.from(text, "latin1")));
  const bd = find(b.model().tracks[kt].devices, "pad", pad);
  b.play(kt);
  const again = b.peak(0, 6000), again2 = b.peak(44100, 50100);
  ok("a project keeps the pad's instrument by its uid and version, and opened in another page it plays as it did", text.includes('"role":"pad","at":4,"type":' + y.type + ',"ver":1,"on":1,"uid":"feverdream.modal"') && b.last.ok && !!bd && bd.uid === "feverdream.modal"
    && Math.abs(bd.p[38] - 0.25) < 1e-4 && Math.abs(again - hit) < hit * 0.05 && again2 < 0.0005, "opened: the pad holds " + (bd ? bd.uid : "?") + " with BASE " + (bd ? bd.p[38] : "?") + "; the first hit at " + again.toFixed(4) + " (" + hit.toFixed(4) + " before), the second at " + again2.toFixed(5));
  for (let i = 0; i < 50; i++) { x.w_padsrc(kt, pad, 2, y.kind); x.rec(2); x.w_padsrc(kt, pad, 0, 0); x.rec(2); }
  ok("put on a pad and taken off fifty times it leaves no state behind in its memory", e.live() === 0, e.live() + " states exist");
}
// ---------------------------------------------------------------- a MIDI effect from outside, in the page's own engine (docs/M0-AUDIT.md 806): NOTE DELAY
{
  const here = dirname(fileURLToPath(import.meta.url)), bytes = readFileSync(join(here, "devices/notedelay.wasm")), want = readFileSync(join(here, "../tests/fixtures/notedelay.txt"), "utf8");
  const d = openDevice(bytes).descs[0], other = openDevice(readFileSync(join(here, "devices/wobble.wasm"))).descs[0];
  ok("a MIDI effect's module describes itself, and one that is none is not read as one", d.isMidi && d.uid === "feverdream.notedelay" && d.vals.length === 3 && d.vals[0].choices.join(" ") === "1/16 1/8 1/4" && d.takes === 1 && d.run > 0 && d.reset === 0 && d.size > 1000
    && !d.isInstrument && !d.process && !other.isMidi && other.run === 0, d.name + " (" + d.uid + "), " + d.vals.length + " values, a state of " + d.size + " bytes, asks for " + d.takes);
  const mk = (devices) => {
    const e = startEngine(wasm, devices), x = { ...e.x }, tx = sender(x);
    for (const name of Object.keys(CALLS)) x[name] = (...a) => { const m = command(name, a, { lock: { c: 0, step: -1 }, inst: () => 0 }); x.last = tx(m.name, m.k, m.blob); return name === "w_load" ? +x.last.ok : x.last.result; };
    x.str = (p) => { const u = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]); return s; };
    x.text = () => Buffer.from(new Uint8Array(x.memory.buffer, x.w_save(), x.w_savelen())).toString("latin1");
    x.model = () => JSON.parse(x.text());
    x.at = 0; x.ev = [];
    x.rec = (blocks) => { for (let b = 0; b < blocks; b++) { x.w_render(128); const n = x.w_midioutn(), q = n ? new Uint16Array(x.memory.buffer, x.w_midiout(), n * 5) : []; for (let i = 0; i < n; i++) x.ev.push([x.at + q[i * 5], q[i * 5 + 1], q[i * 5 + 2], q[i * 5 + 3]]); x.at += 128; } };
    x.val = (t, at, id, v) => tx("PARAM_SET", { t, c: -1, dv: -1, pad: -1, a: id, b: -1, d: find(x.model().tracks[t].devices, "midi", at).id, v });
    x.cat = () => catalogFrom(x.str(x.w_catalog()));
    return { e, x };
  };
  const { e, x } = mk([{ name: "NOTE DELAY", bytes }]), cat = x.cat(), y = cat.types.find((q) => q.name === "NOTE DELAY");
  ok("loaded beside the engine it is a kind of MIDI effect, with its uid and its values", e.loaded.length === 1 && !e.refused.length && !!y && y.cat === "midi" && y.uid === "feverdream.notedelay" && y.params.length === 3 && y.kind > 15, "kind " + (y ? y.kind : "?"));
  x.w_new(); x.w_bpm(120); x.w_master(0.5); x.w_route(5, 35, 1, 1);      // the second track's notes out as MIDI (core.h, FD_PORT and PT_MIDI_OUT)
  [[0, 1], [3, 2], [6, 3], [10, 1], [14, 4]].forEach(([s, len], i) => { x.w_toggle(1, 0, s, 48 + 3 * i); x.w_note(1, 0, s, 48 + 3 * i, 60 + 10 * i, len); });
  x.w_mfx(1, 1, -1, y.kind); x.val(1, 0, 0, 0); x.val(1, 0, 1, 0.5);
  x.rec(344 * 2); x.ev.length = 0; x.at = 0; x.w_launch(1, 0); x.rec(700);
  const got = x.ev.map((q) => q[0] + " " + q[1].toString(16) + " " + q[2] + " " + q[3] + "\n").join("");
  ok("a bar through it puts out the same messages at the same frames as the native library does (tests/fixtures/notedelay.txt)", got === want && got.length > 100, x.ev.length + " messages; the first that differs: " + (got.split("\n").find((l, i) => l !== want.split("\n")[i]) || "none"));
  x.w_play(0); x.rec(344); x.ev.length = 0;
  x.w_midiin(1, 0xef, 0, 96, ""); x.rec(20);
  const bend = x.ev.filter((q) => q[1] === 0xe0).pop();
  x.val(1, 0, 2, 0.5); x.w_midiin(1, 0xef, 0, 127, ""); x.rec(20);
  const half = x.ev.filter((q) => q[1] === 0xe0).pop();
  ok("the pitch bend crosses to it and back, and goes out as MIDI", !!bend && (bend[3] << 7 | bend[2]) === 12288 && !!half && (half[3] << 7 | half[2]) === 8192 + 4032, "sent 12288, out " + (bend ? bend[3] << 7 | bend[2] : "nothing") + "; at BEND 50%, sent 16256, out " + (half ? half[3] << 7 | half[2] : "nothing"));
  const live = e.live(), text = x.text(), bare = mk([]).x, again = mk([{ name: "NOTE DELAY", bytes }]).x;
  bare.w_load(new Uint8Array(Buffer.from(text, "latin1"))); again.w_load(new Uint8Array(Buffer.from(text, "latin1")));
  const dv = find(again.model().tracks[1].devices, "midi", 0), aside = find(bare.model().tracks[1].devices, "midi", 0);      // (kept aside: after everything that is loaded)
  ok("a project keeps it by its uid: without the device it is kept aside, with it it is in its place", live === 1 && text.includes('"uid":"feverdream.notedelay"') && bare.last.ok && !!aside && aside.uid === "feverdream.notedelay" && Math.abs(aside.p[2] - 0.5) < 1e-3
    && bare.model().tracks[1].devices.indexOf(bare.model().tracks[1].devices.find((q) => q.role === "mix")) < bare.model().tracks[1].devices.findIndex((q) => q.role === "midi") && again.last.ok && !!dv && dv.uid === "feverdream.notedelay" && Math.abs(dv.p[2] - 0.5) < 1e-3, live + " state of it existed");
  for (let i = 0; i < 300; i++) { x.w_mfx(1, 0, 0, 0); x.rec(1); x.w_mfx(1, 1, -1, y.kind); x.rec(1); }
  x.w_mfx(1, 0, 0, 0); x.rec(1);
  ok("three hundred of it put in and taken out leave no state behind in its memory", e.live() === 0, e.live() + " states exist");
}
// ---------------------------------------------------------------- each note's own bend and pressure (docs/M0-AUDIT.md 807), through two devices made for the checks (tests/fixtures/each.c)
{
  const here = dirname(fileURLToPath(import.meta.url)), bytes = readFileSync(join(here, "../build/devices/test/each.wasm")), want = readFileSync(join(here, "../tests/fixtures/each.txt"), "utf8");
  const ds = openDevice(bytes).descs, e = startEngine(wasm, [{ name: "EACH", bytes }]), x = { ...e.x }, tx = sender(x), old = startEngine(wasm, []);
  for (const name of Object.keys(CALLS)) x[name] = (...a) => { const m = command(name, a, { lock: { c: 0, step: -1 }, inst: () => 0 }); x.last = tx(m.name, m.k, m.blob); return x.last.result; };
  const str = (p) => { const u = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]); return s; };
  let at = 0, ev = [], snd = [];
  const rec = (blocks) => { for (let b = 0; b < blocks; b++) { const p = x.w_render(128) >> 2, n = x.w_midioutn(), q = n ? new Uint16Array(x.memory.buffer, x.w_midiout(), n * 5) : [];
    snd.push(...new Float32Array(x.memory.buffer).subarray(p, p + 128)); for (let i = 0; i < n; i++) ev.push([at + q[i * 5], q[i * 5 + 1], q[i * 5 + 2], q[i * 5 + 3]]); at += 128; } };
  const cat = catalogFrom(str(x.w_catalog())), fx = cat.types.find((q) => q.uid === "test.eachnote"), ins = cat.types.find((q) => q.uid === "test.eachsine");
  ok("devices that take each note's own bend and pressure are loaded", ds.length === 3 && ds[0].isMidi && ds[0].takes === 16 && ds[0].flags === 12 && ds[1].isInstrument && ds[1].flags === 8 && ds[2].flags === 24 && e.loaded.length === 3 && !e.refused.length && !!fx && !!ins && old.loaded.length === 0, e.refused.join("; "));
  x.w_new(); x.w_bpm(120); x.w_master(0.5); x.w_route(5, 35, 1, 17);     // the second track's notes out as MPE (core.h, FD_MPE)
  [[0, 1], [3, 2], [6, 3], [10, 1], [14, 4]].forEach(([s, len], i) => { x.w_toggle(1, 0, s, 48 + 3 * i); x.w_note(1, 0, s, 48 + 3 * i, 60 + 10 * i, len); });
  x.w_mfx(1, 1, -1, fx.kind);
  rec(344 * 2); ev = []; at = 0; x.w_launch(1, 0); rec(700);
  const got = ev.map((q) => q[0] + " " + q[1].toString(16) + " " + q[2] + " " + q[3] + "\n").join("");
  ok("a bar out as MPE puts out the same messages at the same frames as the native engine does (tests/fixtures/each.txt)", got === want && got.length > 1000, ev.length + " messages; the first that differs: " + (got.split("\n").find((l, i) => l !== want.split("\n")[i]) || "none"));
  x.w_play(0); x.w_new(); x.w_bpm(120); x.w_master(0.5); x.w_engine(1, ins.kind, 0); x.w_mfx(1, 1, -1, fx.kind);
  rec(40); snd = []; x.w_pad(1, 57, 100); rec(500);
  // how often it crosses nothing upwards in a stretch of it: its pitch; the note begins an octave above and is at its pitch half a second on
  const hz = (a, n) => { let first = -1, last = 0, c = 0; for (let i = a + 1; i < a + n; i++) if (snd[i - 1] < 0 && snd[i] >= 0) { const w = i - snd[i] / (snd[i] - snd[i - 1]); if (first < 0) first = w; else c++; last = w; } return c / (last - first) * 44100; };
  const pk = (a, n) => { let m = 0; for (let i = a; i < a + n; i++) m = Math.max(m, Math.abs(snd[i])); return m; };
  const low = hz(200, 1500), mid = hz(11025 - 700, 1400), end = hz(40000, 8000), quiet = pk(200, 1500), loud = pk(40000, 8000);
  ok("an instrument from outside bends each note by its own bend and plays it as hard as its own pressure", Math.abs(end - 220) < 0.5 && Math.abs(low / 440 - 1) < 0.06 && Math.abs(mid / 311.1 - 1) < 0.03 && loud > 5 * quiet, "begins at " + low.toFixed(1) + " Hz, halfway " + mid.toFixed(1) + ", ends at " + end.toFixed(1) + "; its peak " + quiet.toFixed(4) + ", then " + loud.toFixed(4));
  x.w_pad(1, 57, 0); rec(20); x.w_mfx(1, 0, 0, 0); x.w_engine(1, 0, 0); rec(4);
  // a note with a shape (809): an octave above its pitch at its start, there a second later, and on to the next, a fifth up. Only the one that says it takes a shaped note
  // (core/device.h, FD_DEV_SHAPE) hears that; the other was made for 64 places, and is given none past them
  const line = (uid) => { const y = cat.types.find((q) => q.uid === uid); x.w_play(0); x.w_new(); x.w_bpm(120); x.w_master(0.5); x.w_engine(1, y.kind, 0); x.w_noteput(1, 0, 0, 57, 100, 192); x.w_noteput(1, 0, 8, 64, 100, 192);
    [[SHAPE.START, 12], [SHAPE.IN, 100], [SHAPE.PRESS0, 100], [SHAPE.PRESS1, 100], [SHAPE.NEXT, 1]].forEach(([d, v]) => x.w_noteshape(1, 0, 0, 57, d, v)); x.w_launch(1, 0); rec(40);
    x.w_play(0); x.w_play(1); snd = []; rec(600); return [hz(1000, 2000), hz(50000, 8000), pk(1000, 2000), shapeHere({ sh: new Uint8Array(x.memory.buffer, x.w_shapehere(1), 3) })]; };
  const is = line("test.shapesine"), not = line("test.eachsine");
  ok("a note's shape is heard on one that says it takes it; one that does not hears the pitch as it is, the pressure as the track's, and is said to have one bend", Math.abs(is[0] / 422 - 1) < 0.03 && Math.abs(is[1] - 329.63) < 0.5 && is[3].has === 2 && !is[3].why
    && Math.abs(not[0] - 220) < 0.5 && Math.abs(not[1] - 329.63) < 0.5 && Math.abs(not[2] / is[2] - 1) < 0.05 && not[3].has === 1 && not[3].why === 5, "one begins at " + is[0].toFixed(1) + " Hz, " + is[1].toFixed(1) + " a second on; the other at " + not[0].toFixed(1) + ", then " + not[1].toFixed(1) + "; " + is[2].toFixed(3) + " and " + not[2].toFixed(3) + " loud; " + JSON.stringify([is[3], not[3]]));
  x.w_play(0); x.w_engine(1, 0, 0); rec(4);
  ok("taken out they leave no state behind", e.live() === 0, e.live() + " states exist");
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
{ // a library from a file is untrusted: a preset's kind and device come out as words whatever the file holds (a number there
  // broke the browser's list on every frame and froze the page: docs/M0-AUDIT.md 159)
  const { zipStore } = await import("./js/bundle.js");
  const bad = await libraryFrom(zipStore([{ name: "presets/a.json", data: new TextEncoder().encode(JSON.stringify({ kind: 5, of: { x: 1 }, preset: { "feverdream-preset": 1, name: "A", device: { type: 999, uid: "nope" } } })) }]));
  const p = bad && bad.presets[0];
  ok("a library preset whose kind and device are not words is taken in with none, not as it stands", !!p && p.kind === "" && p.device === "" && p.name === "A", p ? JSON.stringify([p.kind, p.device]) : "not taken in");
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
  const bare = [1, 2, 3, 4, 5, 6, 7].find((c) => !clipOf(M(), t, c).notes.length);      // a clip with no notes: the notes of the first are low enough to be loop keys
  x.solo(t); x.w_set(t, 2, 0, 0); x.w_launch(t, bare); x.w_play(1); x.play(40); x.w_pad(t, 60, 100); x.play(60); const whole = view();
  x.w_pad(t, 41, 100); x.play(60); const key = view();
  x.w_pad(t, 44, 100); x.play(60); const span = view();
  x.w_pad(t, 44, 0); x.w_pad(t, 41, 0); x.w_pad(t, 60, 0); x.play(30);
  x.w_tracksel(t);                                    // (only an armed track writes, and the chosen one is: docs/mockups/arm/NOTES.md)
  x.w_rec(1); x.w_pad(t, 43, 100); x.play(20); x.w_pad(t, 43, 0); x.w_rec(0);
  const recd = JSON.stringify(clipOf(M(), t, bare).notes);
  ok("a loop key played with Record on is written into the playing clip as its note", clipOf(M(), t, bare).notes.length === 1 && recd.includes("43"), "the clip's notes: " + recd.slice(0, 120));
  x.w_undo(0); x.w_play(0); x.play(300);
  x.w_pad(t, 38, 100); x.play(60); const still = view(); x.w_pad(t, 38, 0); x.play(300);
  ok("ELASTICAT's loop keys are counted from C2 (docs/M0-AUDIT.md 124): two held play from the lower to the higher, and while the clock stands a key plays its own division",
    Math.abs((span[3] - span[2]) - 4 / 16) < 0.02 && Math.abs(span[2] - 5 / 16) < 0.02 && still[0] === 1 && Math.abs(still[2] - 2 / 16) < 0.02 && Math.abs((still[3] - still[2]) - 1 / 16) < 0.02,
    "the sixth and ninth keys held: " + span[2].toFixed(3) + " to " + span[3].toFixed(3) + "; stopped, the third key: " + still[2].toFixed(3) + " to " + still[3].toFixed(3) + (still[0] === 1 ? ", sounding" : ", SILENT"));
  ok("the page is told the part ELASTICAT is playing: the whole stretch, and while a loop key is held the division it holds", whole[0] === 1 && whole[3] - whole[2] > 0.9 && key[3] - key[2] > 0.01 && key[3] - key[2] < 0.2,
    "playing " + whole[2].toFixed(3) + " to " + whole[3].toFixed(3) + "; with the sixth loop key held " + key[2].toFixed(3) + " to " + key[3].toFixed(3));
}
{ // Audio From, Monitor and what an audio track records (docs/M0-AUDIT.md 126)
  const x = engine(), M = () => x.model(), at = 3, sy = 1;
  x.w_tracktype(at, 3);
  x.w_audiofrom(at, 4 + sy, 2); const set = x.last.ok, k = M().tracks[at];
  x.w_audiofrom(at, 4 + at, -1); const self = !x.last.ok;
  x.w_route(at * 4 + 3, sy * 4 + 2, 1); const round = !x.last.ok;
  const txt = x.text(); x.w_load(txt); const back = M().tracks[at];
  ok("a track's Audio From and Monitor are the project's: another track as its input, heard while it records; a track cannot take itself, nor be sent to the one it takes from",
    set && k.afrom === 4 + sy && k.mon === 2 && self && round && back.afrom === 4 + sy && back.mon === 2, "audio from " + k.afrom + ", monitor " + k.mon + "; opened again " + back.afrom + " and " + back.mon);
}
{ // No Input, and an instrument track's own input (docs/M0-AUDIT.md 127)
  const x = engine(), M = () => x.model(), at = 3, sy = 1;
  x.w_tracktype(at, 3);
  x.w_audiofrom(at, 12, -1); const none = x.last.ok && M().tracks[at].afrom === 12;
  x.w_audiofrom(at, 13, -1); const past = !x.last.ok;
  x.w_audiofrom(sy, 4 + at, 1); const inst = x.last.ok, k = M().tracks[sy];
  x.w_audiofrom(at, 4 + sy, -1); const round = !x.last.ok;
  const txt = x.text(); x.w_load(txt); const back = M().tracks;
  ok("a track can have no input of its own; an instrument track takes another track as its input and hears it through its effects; two tracks cannot take each other",
    none && past && inst && k.afrom === 4 + at && k.mon === 1 && round && back[at].afrom === 12 && back[sy].afrom === 4 + at, "no input " + none + ", past the last refused " + past + ", synth from " + k.afrom + " monitor " + k.mon + ", round refused " + round + "; opened again " + back[at].afrom + " and " + back[sy].afrom);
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
    for (let b = 0; b < 44100 * 7 / 128; b++) { const f = new Float32Array(x.memory.buffer, x.w_render(128), 256); let pk = 0; for (let i = 0; i < 128; i++) pk = Math.max(pk, Math.abs(f[i])); if (pk > 0.08 && b - last > 40) hits.push(b * 128 / 44100); if (pk > 0.08) last = b; }      // (the way out no longer lifts quiet sounds: 7.5)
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
    // and played back, the engine says what is played in the knob's place (docs/M0-AUDIT.md 112), which the page's panel then shows
    const sid = find(M().tracks[t].devices, "src").id, seen = new Set(), shown = new Set();
    const nowOf = () => { const w = new DataView(x.memory.buffer, x.w_now(t), 1156), o = []; for (let i = 0; i < w.getUint32(0, true); i++) o.push([w.getUint32(4 + 12 * i, true), w.getUint32(8 + 12 * i, true), w.getFloat32(12 + 12 * i, true)]); return o; };
    x.w_play(1);
    x.play(eighth * 16, (b) => { if (b % 16) return; const m = new Map(nowOf().filter((k) => k[0] === sid).map((k) => [k[1], k[2]])); if (m.has(1)) { seen.add(m.get(1)); shown.add(params(cat, find(M().tracks[t].devices, "src"), null, (id) => m.has(id) ? { abs: m.get(id) } : undefined).get(1).text); } });
    x.w_play(0);
    ok("a locked value played back is told as played: ELASTICAT's PITCH is told at both its locks, and the panel words them", seen.has(7) && seen.has(12) && seen.size === 2 && shown.size === 2 && pv() === 0,
      "told " + [...seen].join(" and ") + "; worded " + [...shown].join(" and ") + "; the knob itself stands at " + pv());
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
    okPut && Math.abs(setv - 0.3125) < 1e-6 && byType && byType.name === "DELAY" && back[0].p[4] === 1, "return A held type " + (r1[0] || {}).type + " (DRIVE is " + dk.type + "), its " + dk.params[0].label + " " + setv + "; then " + (byType ? byType.name : "nothing"));
  { // a project that uses the strips' places (docs/M0-AUDIT.md 227): the page draws none of it yet, but opens it, plays it and keeps it
    const j = JSON.parse(x.text()), drv = cat.effects.find((z) => z.name === "DRIVE");
    j.devices.push({ id: 90001, role: "sfx", at: 8, type: drv.type, ver: 1, on: 1, p: { [drv.params[0].id]: 0.9 } });     // the master's first place: DRIVE
    j.strips = [0.6, 0.8, 0.5, 0.3, 0, 0];
    const okLoad = x.load(JSON.stringify(j)), back = JSON.parse(x.text());
    let pk = 0;
    for (let b = 0; b < 200; b++) { const f = new Float32Array(x.memory.buffer, x.w_render(128), 256); for (let i = 0; i < 256; i++) if (!(f[i] === f[i])) pk = NaN; else pk = Math.max(pk, Math.abs(f[i])); }
    const kept = (back.devices || []).some((d) => d.role === "sfx" && d.at === 8 && d.type === drv.type) && JSON.stringify(back.strips) === JSON.stringify([0.6, 0.8, 0.5, 0.3, 0, 0]);
    ok("the page opens a project with the strips' places, plays it, and writes them back", okLoad && kept && pk === pk && fxr().length === 1,
      "opened: " + okLoad + "; written back with them: " + kept + "; the sound's peak in the first 200 blocks " + pk + "; return A still listed as before: " + fxr().length);
  }
}
{ // ELASTICAT's sound trimmed to its range, and brought back (docs/M0-AUDIT.md 115)
  const x = engine(), cat = x.cat, M = () => x.model(), t = M().tracks.findIndex((T) => T.type === 0), kind = cat.engines.findIndex((z) => z.name === "ELASTICAT");
  const rng = () => { const p = find(M().tracks[t].devices, "src").p || {}; return [p[6] === undefined ? 0 : p[6], p[7] === undefined ? 1 : p[7]]; };
  x.w_engine(t, kind, 0);
  const n = 44100 * 2, a = new Float32Array(n); for (let i = 0; i < n; i++) a[i] = 0.3 * Math.sin(i * 0.05);
  x.w_sample(t, 0, a, "TWO S");
  x.w_sedit(t, 0, 0); const none = !x.last.ok;
  x.w_set(t, 2, 6, 0.25); x.w_set(t, 2, 7, 0.75);
  x.w_sedit(t, 0, 0); const got = x.last.result, okT = x.last.ok, r1 = rng();
  x.w_undo(0); const r2 = rng();
  x.w_sedit(t, 0, 0); const again = x.last.result;
  ok("ELASTICAT's sound is trimmed to its range, which is then the whole of it; undo brings back the sound and the range; a range that is the whole sound is not trimmed",
    none && okT && Math.abs(got - n / 2) < 8 && r1[0] === 0 && r1[1] === 1 && Math.abs(r2[0] - 0.25) < 1e-6 && Math.abs(r2[1] - 0.75) < 1e-6 && Math.abs(again - n / 2) < 8,
    "two seconds trimmed to " + (got / 44100).toFixed(2) + " s, its range then " + r1.join(" to ") + "; after undo " + r2.join(" to ") + ", and trimmed again to " + (again / 44100).toFixed(2) + " s");
  { // its slices' lines moved by hand (docs/M0-AUDIT.md 116)
    const ev = () => new Float32Array(x.memory.buffer, x.w_elasti(t), 62), cutsOf = () => M().tracks[t].cuts || [];
    const b = new Float32Array(44100 * 2); for (let i = 0; i < b.length; i++) b[i] = 0.3 * Math.sin(i * 0.05);
    x.w_sample(t, 0, b, "TWO S"); x.w_set(t, 2, 6, 0); x.w_set(t, 2, 7, 1); x.w_set(t, 2, 0, 2); x.w_set(t, 2, 28, 4);
    const at = (key) => { x.w_pad(t, key, 100); x.play(6); const q = ev()[5]; x.w_pad(t, key, 0); x.play(200); return q; };
    const grid = at(61);
    x.w_elcut(t, 0, 0.4); const okC = x.last.ok, moved = at(61), kept = cutsOf()[0];
    x.w_elcut(t, 1, 0.1); const clamped = cutsOf()[1];
    const txt = x.text(); x.w_load(txt); const again = cutsOf()[0];
    x.w_elcut(t, -1, 0); const none = cutsOf().length === 0 || cutsOf().every((q) => !q), back = at(61);
    x.w_elcut(t, 5, 0.5); const refused = !x.last.ok;
    ok("ELASTICAT's slice line moved by hand: the second of four slices then begins where the line was put, the project keeps it, a line cannot pass the one before it, and put back the slices are of one length",
      okC && Math.abs(grid - 0.25) < 0.02 && Math.abs(moved - 0.4) < 0.02 && Math.abs(kept - 0.4) < 1e-4 && clamped > 0.4 && Math.abs(again - 0.4) < 1e-4 && none && Math.abs(back - 0.25) < 0.02 && refused,
      "the second slice began at " + grid.toFixed(3) + " of the sound, then at " + moved.toFixed(3) + "; the next line asked for 0.1 lies at " + (clamped || 0).toFixed(3) + "; opened again the line is at " + again + "; all put back it begins at " + back.toFixed(3));
    x.w_elcut(t, 0, 0.6, 1); const five = find(M().tracks[t].devices, "src").p[28], c5 = cutsOf().slice(0, 4).map((q) => +q.toFixed(3)).join(" ");
    x.w_elcut(t, 0, 0, 2); const four = find(M().tracks[t].devices, "src").p[28], c4 = cutsOf().slice(0, 4).map((q) => +q.toFixed(3)).join(" ");
    x.w_set(t, 2, 28, 8); const even = cutsOf().every((q) => !q);
    ok("a slice is cut by hand and a line taken out: a line put at 0.6 of four even slices makes five, every other line where it lay; the first line taken out leaves four; another count cuts it evenly again",
      five === 5 && c5 === "0.25 0.5 0.6 0.75" && four === 4 && c4 === "0.5 0.6 0.75 0" && even, "five: " + c5 + "; four: " + c4 + "; after a count of 8, lines by hand: " + (even ? "none" : "some"));
    x.w_set(t, 2, 28, 16); const k16 = [36, 44, 60, 52].map(at).map((q) => Math.round(q * 16) + 1);
    x.w_pad(t, 40, 100); x.play(24); x.w_pad(t, 40, 0); x.play(3); x.w_pad(t, 45, 100); x.play(1);
    const shown = Array.from(ev().slice(5, 13)).filter((q) => q >= 0).map((q) => Math.floor(q * 16 + 1e-4) + 1); x.w_pad(t, 45, 0); x.play(200);
    ok("a slice played straight after another shows alone: the one before, fading out under it, is not shown as playing", shown.join(" ") === "10", "the fifth then the tenth of 16: shown playing " + shown.join(" and "));
    x.w_set(t, 2, 28, 5); const k5 = [36, 37, 41, 60].map(at).map((q) => Math.round(q * 5) + 1);
    x.w_set(t, 2, 28, 32); const k32 = [36, 60, 67].map(at).map((q) => Math.round(q * 32) + 1);
    ok("which slice a key plays (docs/M0-AUDIT.md 124): C2 is always the first, whatever the count, and each key up the next; up to 24 slices middle C is the first too",
      k16.join(" ") === "1 9 1 1" && k5.join(" ") === "1 2 1 1" && k32.join(" ") === "1 25 32", "of 16, the keys C2, G sharp 2, middle C and E3 play slices " + k16.join(", ") + "; of 5, C2, C sharp 2, F2 and middle C play " + k5.join(", ") + "; of 32, C2, middle C and G4 play " + k32.join(", "));
    x.w_set(t, 2, 0, 0);
  }
  { // an audio clip's sound trimmed and made loud (docs/M0-AUDIT.md 121)
    const y = engine(); y.w_new(); y.w_tracktype(3, 3);
    const tone = new Float32Array(88200); for (let i = 0; i < tone.length; i++) tone[i] = 0.25 * Math.sin(2 * Math.PI * 441 * i / 44100);
    y.w_sample(3, 5, tone, "TONE"); y.w_audioclip(3, 0, 0, 5, 0); y.w_audioclip(3, 1, 0, 5, 0); y.w_audioclip(3, 0, 1, 0, 0.25); y.w_audioclip(3, 0, 2, 0, 0.75);
    const au = (c) => clipOf(y.model(), 3, c).au;
    y.w_aedit(3, 0, 0); const got = y.last.result, okT = y.last.ok, a1 = au(0), other = au(1), nm = soundName(y.cat, y.model().tracks[3].sounds[a1[0] - 1]);
    y.w_aedit(3, 0, 0); const none = !y.last.ok;
    y.w_aedit(3, 0, 1); const okN = y.last.ok, a2 = au(0);
    y.w_undo(0); const a3 = au(0); y.w_undo(0); const a4 = au(0);
    ok("an audio clip's sound is trimmed to the stretch the clip plays, in a place of its own: the clip then plays the whole of that, another clip of the old sound is left alone, a second trim is refused; made loud it is another place again; undo steps the clip back",
      okT && Math.abs(got - 44100) < 8 && a1[0] !== 6 && a1[1] === 0 && a1[2] === 1 && other[0] === 6 && none && okN && a2[0] !== a1[0] && a2[0] !== 6 && a3[0] === a1[0] && a4[0] === 6 && Math.abs(a4[1] - 0.25) < 1e-6,
      "trimmed to " + (got / 44100).toFixed(2) + " s as " + nm + " in place " + a1[0] + "; the other clip still plays place " + other[0] + "; made loud in place " + a2[0] + "; after two undos place " + a4[0] + " from " + a4[1] + " to " + a4[2]);
  }
  { // an audio clip sliced onto a kit's pads (docs/M0-AUDIT.md 122)
    const y = engine(); y.w_new(); y.w_tracktype(3, 3); y.w_tracktype(4, 2);
    const ramp = new Float32Array(44100); for (let i = 0; i < ramp.length; i++) ramp[i] = 0.5 * Math.sin(i * 0.05);
    y.w_sample(3, 0, ramp, "RAMP"); y.w_audioclip(3, 0, 0, 0, 0); y.w_audioclip(3, 0, 2, 0, 0.5);
    const fr = []; for (let i = 0; i < 4; i++) { y.w_aslice(3, 0, 4, i, i, 4); fr.push(y.last.ok ? y.last.result : -1); }
    const K = y.model().tracks[4], nm = [0, 1, 2, 3].map((i) => { const d = K.devices.find((q) => q.role === "pad" && q.at === i); return d && d.path ? soundName(y.cat, d.path) : "?"; });
    y.w_aslice(3, 0, 5, 0, 0, 4); const notKit = !y.last.ok; y.w_aslice(3, 1, 4, 0, 0, 4); const noSound = !y.last.ok;
    ok("an audio clip's stretch is sliced onto a kit's pads: four slices of half a second of sound are each an eighth of a second, named and numbered, one a pad; a track that is no kit and a clip with no sound are refused",
      fr.every((f) => Math.abs(f - 5512) <= 2) && nm.join(",") === "RAMP 1,RAMP 2,RAMP 3,RAMP 4" && notKit && noSound, "frames " + fr.join(" ") + "; the pads hold " + nm.join(", "));
  }
  // a synth's newest note: how long ago it began and was let go (the line along a page's envelopes)
  const lv = () => new Float32Array(x.memory.buffer, x.w_live(t, 0), 32);
  const before = lv()[30]; x.w_pad(t, 60, 100); x.play(345); const held = [lv()[30], lv()[31]]; x.w_pad(t, 60, 0); x.play(172); const let_go = [lv()[30], lv()[31]];
  ok("a synth's newest note is told: a second after it began it reads one second and held; half a second after it is let go, that too", Math.abs(held[0] - 2) < 0.02 && held[1] === 0 && Math.abs(let_go[0] - 2.5) < 0.02 && Math.abs(let_go[1] - 1.5) < 0.02,
    "held: began " + (held[0] - 1).toFixed(2) + " s ago; let go: began " + (let_go[0] - 1).toFixed(2) + " s ago, let go " + (let_go[1] - 1).toFixed(2) + " s ago (before any note: " + before + ")");
}
{ // an instrument's own LFO is told as it moves the values it is sent to (docs/M0-AUDIT.md 113)
  const x = engine(), cat = x.cat, M = () => x.model(), src = (t) => find(M().tracks[t].devices, "src");
  const nowOf = (t) => { const w = new DataView(x.memory.buffer, x.w_now(t), 1156), o = []; for (let i = 0; i < w.getUint32(0, true); i++) o.push([w.getUint32(4 + 12 * i, true), w.getUint32(8 + 12 * i, true), w.getFloat32(12 + 12 * i, true)]); return o; };
  const idOf = (t, label, nth = 0) => cat.byType.get(src(t).type).params.filter((q) => q.label === label)[nth].id;
  const watch = (t, blocks) => { const got = new Map(); x.play(blocks, (b) => { if (b % 8) return; for (const k of nowOf(t)) if (k[0] === src(t).id) { const kk = k[1] & ~1024, a = got.get(kk) || got.set(kk, []).get(kk); a.push(k[2]); /* (1024: worked out afresh, 7.2) */ } }); return got; };
  const span = (a) => a && a.length ? Math.max(...a) - Math.min(...a) : 0;
  // SUB: LFO CUTOFF
  x.w_engine(1, 0, 0); const cu = idOf(1, "CUTOFF"), lc = idOf(1, "LFO CUTOFF"), lr = idOf(1, "LFO RATE");
  x.w_pad(1, 48, 100); const still = watch(1, 200); x.w_set(1, 2, lc, 1); x.w_set(1, 2, lr, 0.8); const sub = watch(1, 600); x.w_pad(1, 48, 0);
  const sa = sub.get(cu | 512) || [];
  ok("SUB's LFO sent to its cutoff is told as the cutoff moving both ways, and nothing is told while it is sent nowhere", !still.size && sa.length > 10 && Math.min(...sa) < -0.2 && Math.max(...sa) > 0.2,
    sa.length + " tellings, from " + (sa.length ? Math.min(...sa).toFixed(2) : "-") + " to " + (sa.length ? Math.max(...sa).toFixed(2) : "-") + " of the knob's travel");
  // a sampler: LFO PAN
  const st = M().tracks.findIndex((T) => T.type === 1), pn = idOf(st, "PAN"), lp = idOf(st, "LFO PAN"), slr = idOf(st, "LFO RATE");
  x.w_set(st, 2, lp, 1); x.w_set(st, 2, slr, 0.9); x.w_pad(st, 60, 100); const sm = watch(st, 300); x.w_pad(st, 60, 0);
  const pa = sm.get(pn | 512) || [];
  ok("a sampler's LFO sent to its pan is told as the pan moving both ways", pa.length > 5 && Math.min(...pa) < -0.15 && Math.max(...pa) > 0.15, pa.length + " tellings, spanning " + span(pa).toFixed(2));
  // FM TONE: its first LFO, sent to each thing in turn until one moves
  const tk = cat.engines.findIndex((z) => z.name === "FM TONE");
  x.w_engine(1, tk, 0); const dst = idOf(1, "DEST"), dep = idOf(1, "DEPTH"), dq = cat.byType.get(src(1).type).params.find((q) => q.id === dst);
  let moved = null;
  for (let d = 1; d <= dq.max && !moved; d++) {
    x.w_set(1, 2, dst, d); x.w_set(1, 2, dep, 1); x.w_pad(1, 48, 100); const g = watch(1, 300); x.w_pad(1, 48, 0); x.play(40);
    for (const [k, a] of g) if (k < 256 && span(a) > 0) moved = { d, id: k, a };
  }
  const mq = moved && cat.byType.get(src(1).type).params.find((q) => q.id === moved.id);
  ok("FM TONE's first LFO, sent to a value, is told as that value moving", !!moved && !!mq, moved ? "DEST " + moved.d + " moves " + (mq ? mq.label : moved.id) + " over " + span(moved.a).toFixed(2) : "nothing moved for any DEST");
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
  {                                                     // a synth's chain (docs/M0-AUDIT.md 139): the instrument, the track's effects and what reaches the instrument
    const fxOf = (t) => canon(M().tracks[t].devices.filter((q) => q.role === "ins").map(({ id, ...q }) => q)), q = cat.byType.get(src(a).type).params.find((y) => y.kind === 0 && y.id < 200);
    x.w_map(a, src(a).id, q.id, 0, 0, 0, 0.5);        // the first random source throws one of its values
    const c = chainOf(M(), a, cat, "Lead Chain"), j = JSON.parse(c.text), fxA = fxOf(a);
    x.w_engine(b, 0, 0);
    const fxB = fxOf(b), typeB = src(b).type;
    x.w_presetload(b, -1, c.text, true);
    const T = M().tracks[b], mp = (T.maps || [])[0];
    ok("a synth's chain, made from the page's copy, brings its instrument, its effects in place of the track's, and its mapping", x.last.ok && kitKind(c.text).chain && c.kind === "chain" && j.devices.length === 1 && src(b).type === src(a).type && fxOf(b) === fxA && fxA !== fxB
      && (T.maps || []).length === 1 && mp[0] === src(b).id && mp[1] === q.id, c.name + ": " + j.devices.length + " effect; track " + (b + 1) + " has " + T.devices.filter((d) => d.role === "ins").length + " effects and maps " + JSON.stringify(T.maps));
    x.w_undo(0);
    const und = fxOf(b) === fxB && src(b).type === typeB;
    x.w_presetload(b, -1, c.text);                      // read as a preset: the instrument alone, the track's effects stay
    ok("one undo gives the track back, and the chain loaded as a preset is the instrument alone", und && x.last.ok && src(b).type === src(a).type && fxOf(b) === fxB, "undone: " + und);
    x.w_undo(0);
    x.w_presetload(0, -1, c.text, true);
    ok("a synth's chain is refused on a kit, in words", !x.last.ok && /synth track/.test(x.last.err), JSON.stringify(x.last.err));
    const lib = { presets: [{ name: "X", device: p.device, text: p.text }], kits: [] };
    merge(lib, { presets: [{ name: "X", device: p.device, kind: "chain", text: chainOf(M(), a, cat, "X").text }], kits: [] });
    ok("a synth's preset and its chain may share a name", lib.presets.length === 2);
  }
  ok("a preset's text says what it is for without being loaded", presetInfo(p.text).type === src(a).type && presetInfo("{\"feverdream-kit\":1}") === null && presetInfo("nonsense") === null);

  // a kit: the demo's rack with a drum synth on one pad, a sound of the page's own on another, a routing and an effect
  const wave = new Float32Array(2000).map((_, i) => Math.sin(i / 9) * (1 - i / 2000)), k2 = synths[2];
  x.w_padsrc(0, 3, 1, 2); x.w_sample(0, 5, wave, "MINE"); x.pad = 5; x.w_set(0, 2, 2, 0.875); x.pad = 0;
  x.w_insadd(0, -1, kind);
  const k = kitOf(M(), 0, "House Kit", true);            // a chain: the kit with the track's effects (docs/M0-AUDIT.md 138)
  x.w_tracktype(k2, 2);
  x.w_toggle(k2, 0, 0, 36);
  const padsOf = (t) => M().tracks[t].devices.filter((q) => q.role === "pad" || q.role === "strip" || q.role === "ins").map(({ id, ...q }) => q), before = M().tracks[k2];
  x.w_kitload(k2, k.text, true);
  x.play(4);
  const after = M().tracks[k2], miss = x.track(k2, 19) | 0;
  ok("a chain, made from the page's copy, makes another kit track that rack: pads, routing and effects", x.last.ok && x.last.result === 0 && k.name === "House Kit" && canon(padsOf(k2)) === canon(padsOf(0)) && canon(after.clips) === canon(before.clips) && canon(find(after.devices, "mix")) === canon(find(before.devices, "mix")),
    padsOf(k2).length + " devices the same as track 1's; its clip and its mix are as they were");
  ok("the kit names the sound only the page holds, and the engine says that pad's sound is missing", k.refs.length === 1 && k.refs[0].slot === 5 && k.refs[0].ref === "page:MINE" && miss === 1 << 5, "refs " + JSON.stringify(k.refs) + "; missing bits " + miss.toString(2));
  x.w_sample(k2, 5, wave, "MINE"); x.play(2);
  ok("handed the kit's own copy, nothing is missing", (x.track(k2, 19) | 0) === 0 && find(M().tracks[k2].devices, "pad", 5).path === "page:MINE");
  {                                                     // a kit alone (docs/M0-AUDIT.md 138): the drum rack, and the track's effects stay as they are
    const fxOf = (t) => canon(M().tracks[t].devices.filter((q) => q.role === "ins").map(({ id, ...q }) => q)), had = fxOf(k2), plain = kitOf(M(), 0, "Plain Kit");
    x.w_padsrc(0, 7, 1, 3);                             // track 1's pad 8 a drum synth, so the kit differs
    const plain2 = kitOf(M(), 0, "Plain Kit");
    x.w_kitload(k2, plain2.text);
    const fxKept = fxOf(k2) === had && had !== "[]", padIn = find(M().tracks[k2].devices, "pad", 7).type === find(M().tracks[0].devices, "pad", 7).type;
    x.w_undo();
    ok("a kit alone holds no effects, and loaded it leaves the track's effects where they were; a chain says it is one",
      !kitKind(plain.text).chain && !kitKind(plain.text).fx && kitKind(k.text).chain && kitKind(k.text).fx && fxKept && padIn && x.last.ok && fxOf(k2) === had, had.length + " characters of effects; kept " + fxKept + ", the pad came " + padIn);
    x.w_kitload(k2, k.text, true);                      // the chain again, onto a track that has its effects already: they are replaced, not added to
    const nfx = (t) => M().tracks[t].devices.filter((q) => q.role === "ins").length, again = nfx(k2);
    x.w_undo();
    ok("a chain loaded onto a track with effects puts its own in their place, none added", x.last.ok && again === nfx(0) && again > 0 && fxOf(k2) === had, again + " effects after, " + nfx(0) + " in the chain");
  }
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
    // (review B6) a macro's name holds twelve letters, and CLEAR lets go of all a macro holds
    x.w_macname(0, 1, "Twelveletter");
    const nm12 = (M().tracks[0].macn || [])[1];
    x.w_map(0, padOf(0).id, q.id, 2, 1, 0, 0.25);
    const had = (M().tracks[0].maps || []).filter((m) => m[2] === 2 && m[3] === 1).length;
    x.w_macclear(0, 1);
    const left = (M().tracks[0].maps || []).filter((m) => m[2] === 2 && m[3] === 1).length;
    ok("a macro's name holds twelve letters, and CLEAR takes all its mappings away", nm12 === "Twelveletter" && had === 1 && x.last.ok && left === 0, JSON.stringify(nm12) + "; " + had + " mapping, " + left + " after CLEAR");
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
{ // a kit's pad sampled from one track (docs/M0-AUDIT.md 128): the page's RECORD INTO, as the Move's Sampling wheel
  const x = engine(), live = () => new Float32Array(x.memory.buffer, x.w_live(0, 0), 12);
  const sound = (slot) => new Float32Array(x.memory.buffer, x.w_sound(0, slot), x.w_soundlen(0, slot)).slice();
  const was = x.w_soundlen(0, 5);
  x.w_pad(1, 48, 110); x.play(4);                       // the bass holds a note; the kit is silent
  const pad = x.w_padrec(0, 5, 5 + 1, 0), began = live()[6];
  x.play(60);
  x.w_audiorec(0, 0, 0); x.play(2); x.w_rec_settle();
  x.w_pad(1, 48, 0);
  const snd = sound(5), pk = snd.reduce((m, v) => Math.max(m, Math.abs(v)), 0), now = snd.length;
  x.w_padrec(0, 5, 5 + 20, 0); const none = !x.last.ok;
  ok("a kit's pad is sampled from one track as it leaves its fader: it begins at once, and the pad holds what that track played",
    pad === 5 && began === 2 && snd.length > 6000 && pk > 0.02 && now !== was && none, "began in state " + began + ", " + snd.length + " frames, loudest " + pk.toFixed(3) + "; the pad held " + was + " frames and holds " + now + "; a track there is none of: refused " + none);
}
{ // Grab from the page onto a sampler and an audio track's clip (docs/M0-AUDIT.md 130, 131): the page's engine keeps
  // 35 seconds, as the Move does, so eight bars are whole at 70; a sampler's grab is a step of undo. (This sender sends
  // every command on with the step before it, so a clip's own step is not made here: the page makes it, and was tried)
  const x = engine(), len = (t, s) => x.w_soundlen(t, s);
  x.w_bpm(70); x.w_master(0); x.w_tracktype(3, 1, 0); x.w_tracktype(5, 3, 0);       // the master all the way down, as a quiet page has it: the ring is before it
  x.w_pad(1, 48, 110); x.w_play(1); x.play(Math.round(BAR * 120 / 70 * 10.9));
  const sWas = len(3, 0), want = Math.round(44100 * 240 / 70 * 8);
  const toA = x.w_grab(5, 2, 8), aLen = len(5, 2);
  x.w_audioclip(5, 0, 0, 2, 0);
  const q = x.model().tracks[5].clips.find((k) => k.i === 0);
  const toS = x.w_grab(3, 0, 8), sLen = len(3, 0), sPk = new Float32Array(x.memory.buffer, x.w_sound(3, 0), sLen).reduce((m, v) => Math.max(m, Math.abs(v)), 0);
  const pic = new Uint8Array(x.memory.buffer, x.w_wave(3, 0), 132).slice(4), lit = pic.filter((v) => v > 2).length;      // the sampler's picture
  x.w_undo(0); const sAfter = len(3, 0), q2 = x.model().tracks[5].clips.find((k) => k.i === 0);
  x.w_undo(1); const sRedo = len(3, 0);
  x.w_pad(1, 48, 0);
  ok("Grab from the page fills a sampler and an audio track's place, eight bars at 70; undo gives the sampler its sound back, redo the grab",
    toS === 8 && toA === 8 && sPk > 0.01 && lit > 64 && Math.abs(sLen - want) < 64 && Math.abs(aLen - want) < 64 && q && q.au && q.au[0] === 3 && sWas !== sLen && sAfter === sWas && q2 && q2.au && q2.au[0] === 3 && sRedo === sLen,
    "sampler: " + toS + " bars, " + sLen + " frames, loudest " + sPk.toFixed(3) + ", " + lit + " of its picture's 128 columns lit (8 bars at 70 is " + want + "); audio place 3: " + toA + " bars, " + aLen + " frames, played by the clip; undone, the sampler holds " + sAfter + " frames as before (" + sWas + ") and the clip still plays place " + (q2 && q2.au ? q2.au[0] : "none") + "; redone, " + sRedo);
}
{ // A sound into any place is a step of undo (docs/M0-AUDIT.md 132): an audio track's place and the clip given it are
  // one step; sounds loaded one after another into one place are one step, as a browser rests on each; a sound a page
  // puts back is none; a kit's pad and a sampler as before
  const x = engine(), len = (t, s) => x.w_soundlen(t, s), au = (t, c) => { const q = x.model().tracks[t].clips.find((k) => k.i === c); return q && q.au ? q.au[0] : 0; };
  x.w_tracktype(5, 3, 0); x.w_tracktype(3, 1, 0);
  const a0 = len(5, 2), c0 = au(5, 0);
  x.w_builtin(5, 2, 3); x.fl = 0; x.w_audioclip(5, 0, 0, 2, 0); x.fl = undefined;
  const a1 = len(5, 2), c1 = au(5, 0);
  x.w_undo(0); const a2 = len(5, 2), c2 = au(5, 0);
  x.w_undo(1); const a3 = len(5, 2), c3 = au(5, 0);
  ok("an audio track: a sound into a place and the clip given it are one step of undo",
    a1 > 0 && a1 !== a0 && c1 === 3 && a2 === a0 && c2 === c0 && a3 === a1 && c3 === 3, "place 3 held " + a0 + " frames, then " + a1 + ", undone " + a2 + ", redone " + a3 + "; the clip played " + c0 + ", " + c1 + ", " + c2 + ", " + c3);
  const s0 = len(3, 0);
  x.w_builtin(3, 0, 2); x.w_builtin(3, 0, 5); x.w_builtin(3, 0, 7);
  const s1 = len(3, 0);
  x.w_undo(0); const s2 = len(3, 0);
  x.w_undo(1); const s3 = len(3, 0);
  ok("three sounds loaded one after another onto a sampler are one step: undo gives back what it had before them",
    s1 !== s0 && s2 === s0 && s3 === s1, "the sampler held " + s0 + " frames, " + s1 + " after three loads, " + s2 + " undone, " + s3 + " redone");
  const k0 = len(0, 5);
  x.w_builtin(0, 5, 4); const k1 = len(0, 5);
  x.fl = 3; x.w_sample(0, 6, new Float32Array(1000), "PUT BACK", 1); x.fl = undefined;
  x.w_undo(0); const k2 = len(0, 5), back = len(0, 6);
  ok("a kit's pad loaded is a step of undo; a sound put back where it was is none",
    k1 !== k0 && k2 === k0 && back === 1000, "pad 6 held " + k0 + " frames, " + k1 + " loaded, " + k2 + " undone; pad 7, put back, holds " + back + " after the undo");
}
{ // A kit tried in the browser (docs/M0-AUDIT.md 133): loaded, it is one step of undo; taken off by the undo that is
  // only for it, the track's pads are as they were; with an edit made after it, that undo does nothing and the kit stays
  const x = engine(), M = () => x.model(), pads = (t) => M().tracks[t].devices.filter((d) => d.role === "pad").map((d) => d.type + ":" + (d.path || "")).join(" ");
  x.w_tracktype(3, 2);
  x.w_padsrc(0, 0, 1, 3); x.w_padsrc(0, 1, 1, 5);       // track 1's rack made unlike a new kit's
  const k = kitOf(M(), 0, "TRY ME"), before = pads(3);
  x.w_kitload(3, k.text); const tried = pads(3);
  x.w_kittryback(3); const off = x.last.result, back = pads(3);
  x.w_kitload(3, k.text);
  x.fl = 0; x.w_toggle(3, 0, 5, 38); x.fl = undefined;  // a step put in the clip: an edit of its own
  x.w_kittryback(3); const kept = x.last.ok ? x.last.result : 0, keptWhy = x.last.ok ? "" : x.last.err, stays = pads(3);     // (refused, with its words: BETA-18-REVIEW-3 V4, 332)
  x.w_undo(0); x.w_undo(0); const undone = pads(3);
  ok("a kit tried is taken off by its own undo, which leaves it on once something else was changed after it",
    tried !== before && off === 1 && back === before && kept === 0 && /stays on/i.test(keptWhy) && stays === tried && undone === before, "before " + before.slice(0, 40) + "; tried " + tried.slice(0, 40) + "; taken off " + off + "; after an edit, taken off " + kept + " (" + keptWhy + "); two undos give back " + (undone === before ? "the pads it had" : undone.slice(0, 40)));
}
{ // A track muted, or left out by another's solo, plays on unheard (docs/M0-AUDIT.md 135): its meter shows what it
  // would sound, and nothing of it reaches the master
  const x = engine();
  x.w_scene(1); x.play(BAR);
  for (let t = 0; t < 8; t++) x.w_mute(t, 1);
  x.play(BAR * 6);                                      // (the returns' echoes of what was heard die away)
  let m0 = 0; const quiet = x.play(BAR, () => { m0 = Math.max(m0, x.track(0, 4)); });
  for (let t = 0; t < 8; t++) x.w_mute(t, 0);
  x.w_solo(1, 1); x.play(200);
  let m1 = 0; x.play(BAR, () => { m1 = Math.max(m1, x.track(0, 4)); });
  x.w_solo(1, 0);
  ok("a muted track's meter moves while nothing of it is heard; so does one left out by another's solo",
    m0 > 0.02 && quiet.peak < 1e-4 && m1 > 0.02, "every track muted: track 1's meter reached " + m0.toFixed(3) + ", the master's loudest " + quiet.peak.toExponential(1) + "; track 2 soloed: track 1's meter reached " + m1.toFixed(3));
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
  y.w_arrmode(0);                                       // (every track on its session: answer 13, 517)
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
{ // a song's stems (docs/M0-AUDIT.md 580): what each track and return gives the master, in one pass, adds up to the mix before the master's own; and the render is the same with them or without
  const make = (on) => {
    const x = engine(), mix = [], stems = Array.from({ length: 10 }, () => []), from = on ? x.w_stems(1) : 0;
    x.w_demo(); x.w_master(0.8); x.w_metro(0); x.w_arrloop(0, 0); x.w_arrseek(0); x.w_arrmode(1); x.w_play(1);
    for (const i of [1, 2]) x.w_set(0, 54, i, 0);      // the master's DRIVE and GLUE at rest
    for (let b = 0; b < 3000; b++) {
      const at = x.w_render(128), f = new Float32Array(x.memory.buffer, at, 128); for (const v of f) mix.push(v);
      if (on) for (let k = 0; k < 10; k++) for (const v of new Float32Array(x.memory.buffer, from + k * 1024, 128)) stems[k].push(v);
    }
    return { mix, stems };
  };
  const a = make(true), b = make(false); let top = 0, off = 0, same = 0, late = 64;
  for (const v of a.mix) top = Math.max(top, Math.abs(v));
  const apart = (d) => { let m = 0; for (let i = 60000; i < 300000; i++) { let q = 0; for (let k = 0; k < 10; k++) q += a.stems[k][i - d]; m = Math.max(m, Math.abs(q - a.mix[i])); } return m; };
  for (const d of [0, 32, 63, 64, 65, 96, 128]) if (apart(d) < apart(late)) late = d;
  off = apart(late); for (let i = 0; i < a.mix.length; i++) same = Math.max(same, Math.abs(a.mix[i] - b.mix[i]));
  ok("a song's stems add up to the song, and asking for them changes nothing of it", top > 0.05 && off < 0.002 && same === 0 && a.stems.filter((q) => q.some((v) => v)).length >= 3,
    "peak " + top.toFixed(3) + ", the sum off by " + off.toFixed(5) + " at most, " + late + " frames late, " + a.stems.filter((q) => q.some((v) => v)).length + " of ten sound; with and without " + same);
}
{ // routes to and from outside (docs/M0-AUDIT.md 31), by the page's own commands and the calls its audio thread makes
  const x = engine(), M = () => x.model(), out = [];
  const take = (block) => { const n = x.w_midioutn(), q = new Uint16Array(x.memory.buffer, x.w_midiout(), n * 5); for (let i = 0; i < n; i++) out.push({ at: block * 128 + q[i * 5], st: q[i * 5 + 1], d1: q[i * 5 + 2], d2: q[i * 5 + 3], t: q[i * 5 + 4] }); };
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
  x.w_route(36, 3 * 4, 1, 9); x.w_audiofrom(3, -1, 1); x.w_route(3 * 4 + 1, 35, 1, 2);      // track 4 hears channel 9, always (Monitor IN), and sends on channel 2: so it can be seen to play
  x.w_midiin(1, 0x98, 64, 90); run(2);
  x.w_midiin(1, 0x88, 64, 0); run(2);
  x.w_midiin(-1, 0x91, 65, 90); run(2);
  ok("a note that comes in is played by the chosen track and by a track that listens for its channel", out.filter((e) => e.st === 0x93 && e.d1 === 64).length === 1 && out.filter((e) => e.st === 0x91 && e.d1 === 64).length === 1 && out.filter((e) => e.st === 0x81).length === 1
    && !out.some((e) => e.d1 === 65) && M().tracks[3].mi === 9 && M().tracks[3].mon === 1, "channel 9 with track 2 chosen: out again on channel 4 (track 2, Monitor AUTO) and channel 2 (track 4, Monitor IN); channel 2 with nothing chosen: nobody");
  { // MIDI From's source, the control channel, Monitor OFF, MIDI To's device (as Live's In/Out), and a file from before them
    const n4 = () => out.filter((e) => e.st === 0x91 && e.d2 > 0).length, hit = (src, st = 0x98) => { out.length = 0; x.w_midiin(-1, st, 70, 90, src); run(2); x.w_midiin(-1, st & 0xEF, 70, 0, src); run(2); return n4(); };
    x.w_mididev(3, 0, "KEYSTEP 37");
    const fromKey = hit("KEYSTEP 37"), fromOther = hit("MINILOGUE XD"), fromMove = hit("");
    x.w_midictl(5);
    out.length = 0; x.w_midiin(3, 0x94, 71, 90, "MINILOGUE XD"); run(2); x.w_midiin(3, 0x84, 71, 0, "MINILOGUE XD"); run(2);
    const ctl = out.filter((e) => e.st === 0x91 && e.d1 === 71 && e.d2 > 0).length, ctlNot = (out.length = 0, x.w_midiin(-1, 0x94, 72, 90, "KEYSTEP 37"), run(2), x.w_midiin(-1, 0x84, 72, 0, "KEYSTEP 37"), run(2), out.filter((e) => e.d1 === 72 && e.d2 > 0).length);
    ok("a track hears only its MIDI From's source, and the control channel plays the chosen track from any device", fromKey === 1 && fromOther === 0 && fromMove === 0 && ctl === 1 && ctlNot === 0 && M().ctlch === 5 && M().tracks[3].mfrom === "KEYSTEP 37",
      "from its source " + fromKey + ", from another " + fromOther + ", from the Move's socket " + fromMove + "; on control channel 5 with track 4 chosen " + ctl + ", with none chosen " + ctlNot);
    x.w_audiofrom(3, -1, 0);
    const off = hit("KEYSTEP 37");
    x.w_audiofrom(3, -1, 1); x.w_mididev(3, 1, "MINILOGUE XD");
    out.length = 0; x.w_midiin(-1, 0x98, 73, 90, "KEYSTEP 37"); run(2);
    const tagged = out.filter((e) => e.st === 0x91 && e.d1 === 73);
    ok("Monitor OFF hears nothing, and a note out names its track, whose MIDI To picks the device", off === 0 && tagged.length === 1 && tagged[0].t === 3 && M().tracks[3].mto === "MINILOGUE XD", "Monitor OFF: " + off + "; out with track " + (tagged[0] ? tagged[0].t : "-"));
    x.w_midiin(-1, 0x88, 73, 0, "KEYSTEP 37"); run(2);
    const old = JSON.parse(x.text());
    delete old.midi; old.tracks[3].mon = 0; old.tracks[3].mi = 17; old.tracks[2].mon = 0; delete old.tracks[3].mfrom; delete old.tracks[3].afrom; old.tracks[3].ain = 0;
    x.load(JSON.stringify(old));
    const k3 = M().tracks[3], k2 = M().tracks[2];
    ok("a file from before MIDI From and Monitor plays as it did", k3.mon === 1 && (k3.mi | 0) === 0 && k3.afrom === 12 && (k3.ain | 0) === 0 && k2.mon === 2 && M().midi === 2,
      "a track that listened always: Monitor " + k3.mon + ", every channel, no sound let in (" + k3.afrom + "); one that played while chosen: Monitor " + k2.mon);
  }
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
  ok("the input is heard only through a track told to hear it", pk0 < 1e-5 && Math.abs(pk1 - 0.2025) < 0.005 && pk2 < 1e-5 && (M().tracks[5].ain | 0) === 0,
    "level out " + pk0.toFixed(5) + " with no route, " + pk1.toFixed(4) + " heard through track 6 (the wave of 0.25 at the fader's 0.81 is 0.2025, which the way out leaves as it is: 7.5), " + pk2.toFixed(5) + " with the route taken away");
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
  // five pads baked and taken back: pads of built-in sounds and synths, whose steps of undo hold no sound of the project's own, all come back (604); of pads that
  // held sounds of their own, which are large, the last four do, and the oldest is given up and stays baked
  const five = [4, 5, 6, 7, 11], bakeAll = () => five.map((pad) => { x.w_padbake(0, pad, 0); settle(700); return /BK$/.test(padDev(pad).path); }), backAll = () => { for (let i = 0; i < 5; i++) x.w_undo(0); return five.map((pad) => /BK$/.test(padDev(pad).path)); };
  const first0 = bakeAll(), after0 = backAll();
  ok("five bakes of pads that held no sound of their own are all taken back", first0.every(Boolean) && !after0.some(Boolean), JSON.stringify(after0));
  const tone5 = new Float32Array(6000).map((_, i) => Math.sin(i / 8) * 0.5 * (1 - i / 6000)); five.forEach((pad) => x.w_sample(0, pad, tone5, "OWN" + pad));
  const firsts = bakeAll(), after = backAll(), q = x.play(60);
  ok("of more bakes of pads' own sounds than undo keeps, the oldest stays baked and the rest are taken back", firsts.every(Boolean) && after[0] && !after.slice(1).some(Boolean) && !q.nan, JSON.stringify(after));
}
{ // (docs/M0-AUDIT.md 87) a pad moved, swapped, copied or emptied is a step of undo
  const x = engine(); x.w_new(); x.w_play(0); x.play(40);
  const M = () => x.model(), T = () => M().tracks[0], lays = (pad) => T().devices.filter((q) => q.role === "layer" && q.pad === pad), padDev = (pad) => find(T().devices, "pad", pad);
  const what = (pad) => { const d = padDev(pad); return d ? d.path + "/" + d.id + "/" + lays(pad).length : "-"; }, all = () => [0, 1, 2, 20].map(what).join(" ");
  const loud = (pad) => { let s = 0, n = 0; x.w_pad(0, 36 + pad, 100); x.play(120, (b, f) => { for (let i = 0; i < 128; i++) { s += f[i] * f[i]; n++; } }); x.w_pad(0, 36 + pad, 0); x.play(200); return Math.sqrt(s / n); };
  x.fl = 3; const place = x.w_layer(0, 1, 0); x.w_padsrc(0, place, 1, 6); x.w_layer(0, 1, 7, 1, 1); x.fl = undefined;      // pad 2: a second layer, muted (as a project opened has it: no step of undo, docs/M0-AUDIT.md 132)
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
{ // devices group 5 (docs/M0-AUDIT.md 145): CHORALROOT, RAKE and GRIII as the page adds and writes them
  const x = engine(), M = () => x.model(), D = (i) => find(M().tracks[1].devices, "midi", i), panel = (i) => { const d = D(i), y = d && x.cat.byType.get(d.type); return y ? y.panel : ""; };
  x.w_mfx(1, 1, -1, 12); x.w_mfx(1, 1, -1, 13); x.w_mfx(1, 1, -1, 14);
  const kinds = [0, 1, 2].map(panel).join(" "), keys = D(0).blob[0], kick = D(2).blob[3];
  x.fl = 0; x.w_mblob(1, 18, 0, 2 | 32); x.fl = undefined;          // CHORALROOT's keys: MIN and M7, a step of undo
  x.fl = 0; x.w_mblob(1, 19, 1, 500); x.w_mblob(1, 19, 0, 1); x.fl = undefined;     // RAKE pushed by the hand: no step of undo
  const spun = D(1).blob[0];
  x.w_undo(0);                                          // the last step: the chord keys, not the push
  const after = D(0).blob[0] + "/" + ((D(1).blob || [])[0] | 0);
  ok("CHORALROOT, RAKE and GRIII added with their data; a chord key is a step of undo, a push of RAKE's pick is not (undo after it takes back the keys)",
    kinds === "choralroot rake griii" && keys === 4 && kick === 36 && spun === 1 && after === "4/0", [kinds, keys, kick, spun, after].join(" | "));
}
{ // devices group 6 (docs/M0-AUDIT.md 147): ZONES as the page adds and changes its zones
  const x = engine(), M = () => x.model(), S2 = () => find(M().tracks[1].devices, "src"), panel = () => { const d = S2(), y = d && x.cat.byType.get(d.type); return y ? y.panel : ""; };
  x.w_engine(1, 6, 0);                                  // ZONES (core.h EN_ZONES)
  x.fl = 0;
  const a = x.w_zone(1, 1, 60, 64, 0, "page:low.wav"), b = x.w_zone(1, 1, 40, 40, 0, "page:high.wav");
  x.w_zone(1, 0, a, 1, 50);                             // HIGH set below LOW: LOW goes with it
  x.w_zone(1, 3, 2, 0, 3);                              // group 3 chooses at random
  x.fl = undefined;
  const d = S2(), z0 = d.zones[0].z, view = new Int32Array(x.memory.buffer, x.w_zones(1), 4)[0];
  x.w_undo(0);
  const trigAfter = (S2().groups[2] || [])[0];
  ok("ZONES is added by the page; a zone added names its sound, a range keeps its ends in order, a group's TRIGGER is kept and undone",
    panel() === "zones" && a === 0 && b === 1 && d.zones.length === 2 && d.zones[1].path === "page:high.wav" && z0[0] === 50 && z0[1] === 50 && d.groups[2][0] === 3 && view === -1 && trigAfter === 0,
    [panel(), a, b, d.zones.length, d.zones[1].path, z0.slice(0, 3).join(","), JSON.stringify(d.groups[2]), view, trigAfter].join(" | "));
}
{ // a table dropped on WAVES is kept at its file's own rate, so its frames of 2048 are the file's (review E5: the page made it 44.1 kHz first)
  const x = engine();
  x.w_engine(1, 9, 0);                                  // WAVES (core.h EN_WAVES)
  const pcm = new Float32Array(2048 * 4); for (let i = 0; i < pcm.length; i++) pcm[i] = Math.sin(2 * Math.PI * (i % 2048) / 2048) * (1 + Math.floor(i / 2048)) / 4;
  x.w_sample(1, 0, pcm, "TABLE48", 1, 48000);
  const rate = x.w_soundrate ? x.w_soundrate(1, 0) : 44100, n = x.w_soundlen(1, 0);
  ok("a WAVES table keeps its own rate and its frames as they were", x.last.ok && rate === 48000 && n === 2048 * 4, "rate " + rate + ", frames " + n);
}
{ // export with its sounds bundles a ZONES' sounds too, and the project then points at the copies (review A2)
  const x = engine(), S2 = () => find(x.model().tracks[1].devices, "src");
  x.w_engine(1, 6, 0); x.w_zone(1, 1, 60, 64, 0, "page:low.wav"); x.w_zone(1, 1, 40, 40, 0, "page:high.wav");
  const text = JSON.stringify({ name: "Z", tracks: [{ type: 0, devices: [] }, { type: 0, devices: [S2()] }] }), refs = refsOf(JSON.parse(text));
  const sounds = new Map([["1:0", { file: "LOW-00000001.wav", bytes: new Uint8Array(8) }], ["1:1", { file: "HIGH-00000002.wav", bytes: new Uint8Array(8) }]]);
  const b = bundle(text, sounds, "z"), back = await unbundle(b.zip), zs = back ? find(back.model.tracks[1].devices, "src").zones.map((q) => q.path) : [];
  ok("export with its sounds takes a ZONES' sounds: each zone's file is in the zip and the zone points at it", refs.length === 2 && refs.every((r) => r.zone) && b.kept === 2 && back && back.sounds.has("LOW-00000001.wav") && back.sounds.has("HIGH-00000002.wav") && zs.join() === "proj:LOW-00000001.wav,proj:HIGH-00000002.wav",
    refs.length + " named, " + b.kept + " kept; zones now " + zs.join(", "));
}
{ // the song's place counts from where Play began, though the clock ran on while it was stopped (docs/M0-AUDIT.md 146)
  const x = engine();
  x.w_new(); x.play(Math.round(BAR * 0.6));              // stopped a while: the clock is past the second beat
  x.w_play(1); x.play(8);
  const s = x.state(), at = (s[2] + 1) + "." + (s[3] + 1) + "." + (s[4] + 1);
  x.play(BAR + 20);
  const s2 = x.state(), later = (s2[2] + 1) + "." + (s2[3] + 1);
  x.w_play(0);
  ok("after Play the song's place starts at 1.1.1, and a bar on is 2.1", at === "1.1.1" && later === "2.1", at + " | " + later);
}
{ // EVIL GENIUS (docs/DEVICES-PLAN.md 5.5): a note's samples in the page the same as the engine's own checks give, and the Move's
  const x = engine(), h = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "../tools/evilhash.h"), "utf8");
  const want = (n) => parseInt(h.match(new RegExp(n + " 0x([0-9a-f]+)u"))[1], 16) >>> 0;
  const a = x.w_evilhash(0) >>> 0, b = x.w_evilhash(26) >>> 0;
  ok("EVIL GENIUS: a note's samples here are the native engine's and the Move's", a === want("EV_HASH_INIT") && b === want("EV_HASH_P26"), a.toString(16) + " " + b.toString(16) + " (tools/evilhash.h: " + want("EV_HASH_INIT").toString(16) + " " + want("EV_HASH_P26").toString(16) + ")");
}
{ // EVIL GENIUS's room (docs/DEVICES-PLAN.md 7.3): the page reads the engine's view (w_evil) at the places core/evil.h has
  // them and at the length the worklet asks for; a note held, the agent stands on it, and a higher note after it stands him higher
  const here = dirname(fileURLToPath(import.meta.url)), x = engine();
  const len = +((/w_evil\(t\), (\d+)\)/.exec(readFileSync(join(here, "js/worklet.js"), "utf8")) || [])[1]);
  const [RUN, ROOM, RHEAD, RPLAT, RNP] = (/RUN: (\d+), ROOM: (\d+), RHEAD: (\d+), RPLAT: (\d+), RNP: (\d+)/.exec(readFileSync(join(here, "js/main.js"), "utf8")) || []).slice(1).map(Number), NOTES = RUN + 6;
  x.solo(1); x.w_engine(1, 11, 0);
  const view = () => new Float32Array(x.memory.buffer, x.w_evil(1), len).slice();
  x.w_pad(1, 48, 100); x.play(60); const a = view();
  x.w_pad(1, 48, 0); x.play(10); x.w_pad(1, 67, 100); x.play(60); const b = view(); x.w_pad(1, 67, 0); x.play(20);
  ok("EVIL GENIUS: the page reads the room where the engine puts it, and the agent stands higher on a higher note",
    len === ROOM + RHEAD + RNP * RPLAT && ROOM === NOTES + 36 && a[RUN + 5] === 1 && a[NOTES] === 48 && a[NOTES + 2] === -1 && b[NOTES] === 67 && b[NOTES + 3] === 48 && a[ROOM + 8] >= 1 && b[ROOM + 1] > a[ROOM + 1],
    "view " + len + " numbers, the room at " + ROOM + "; C3 held: " + a[RUN + 5] + " note, height " + (a[ROOM + 1] || 0).toFixed(2) + "; G4 after it: " + (b[ROOM + 1] || 0).toFixed(2));
}
{ // CHORALROOT's chord names: the page's rule is the Move's (review G, 153): the same table as tools/mfxtest.c checks z_chord_name with
  const src = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "../tools/mfxtest.c"), "utf8");
  const body = src.slice(src.indexOf("const char *want; } N[] = {"), src.indexOf("};", src.indexOf("const char *want; } N[] = {")));
  const rows = [...body.matchAll(/\{ (-?\d+), (-?\d+), (-?\d+), "([^"]*)" \}/g)];
  const bad = rows.filter((m) => chordName(+m[1], +m[2], +m[3]) !== m[4]).map((m) => chordName(+m[1], +m[2], +m[3]) + " for " + m[4]);
  ok("CHORALROOT: the page names chords as the Move does", rows.length >= 10 && !bad.length, rows.length + " names" + (bad.length ? ": " + bad.join(", ") : ""));
}
{ // no instruction drawn on a device: what to do is the Info box's (review H, 153): EVIL's registers, QUARTET's PATCH
  const src = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8");
  const drawn = ["PLAY A NOTE TO SEE THEM WRITTEN", "FLIP TO PATCH"].filter((w) => new RegExp("text\\([^;]*\"[^\"]*" + w).test(src));
  ok("EVIL's registers and QUARTET's PATCH draw no instruction (it is in the Info box)", !drawn.length, drawn.join(" | ") || "none drawn");
}
{ // words on devices are whole (review H, 153): measured in Silkscreen, the face devices are written in
  const src = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8");
  const { SILK } = await import("./js/silk.js");
  const cols = SILK.map((q, i) => q || SILK[i - 32]), adv = cols.map((q) => q.length + 1);
  const tw = (s) => { s = String(s).toUpperCase(); if (!s) return -1; let w = 0; for (const ch of s) w += adv[ch.charCodeAt(0) - 32] || 6; return w - 2; };
  const fitw = (s, w) => { s = String(s); while (s && tw(s) >= w) s = s.slice(0, -1); return s; };
  const fsrc = /function fitv\(s, w\) \{[\s\S]*?\n\}/.exec(src);
  const fitv = fsrc && new Function("tw", "fitw", fsrc[0] + "; return fitv;")(tw, fitw);
  const times = fitv ? [["300 MS", "0.30S"], ["1000 MS", "1.00S"], ["5 MS", "5 MS"], ["12000 MS", "12.0S"], ["300 MS", "0.3S", 20]].filter(([v, want, w = 26]) => fitv(v, w) !== want).map(([v, want, w = 26]) => v + " -> " + fitv(v, w) + ", not " + want) : ["no fitv"];
  ok("a time with no room is said in seconds, not cut (JUNE's ENV: 300M, 1000)", !times.length, times.join(", "));
  const num = (re) => { const m = re.exec(src); return m ? m.slice(1).map(Number) : null; };
  const st = /words = \["NEAREST", "STRING 1", "STRING 2", "STRING 3", "STRING 4", "STRING 5", "STRING 6"\]/.test(src) && /fitw\(cur \? "S " \+ cur : "NEAR", 31\)/.test(src);
  ok("STRUM's STRING is a list in MORE (11.14): NEAREST and STRING 1 whole in the list, its chip's short word fits", st && tw("NEAR") < 31 && tw("S 6") < 31, st ? "the list and its chip" : "not found");
  const cr = /const kx2 = px \+ 48 \+ \(k % 3\) \* (\d+) - (\d+), ky[\s\S]{0,200}?knobCell\(dv, P\(e\[1\]\), kx2, ky, e\[2\], (\d+),/.exec(src), longest = Math.max(...["PATTERN", "AMOUNT", "CHANCE", "ROTATE"].map(tw));
  const crRows = [["DIV", "ORDER", "RANGE"], ["GATE", "SWING", "CHANCE"], ["DIV", "PATTERN", "RANGE"], ["GATE", "ROTATE", "SWING"], ["RATE", "DIR", "RANGE"], ["AMOUNT"], ["GATE"]];      // (SLOP, STRUM and HARP have CHANCE in the last column, a cell clear of the rest)
  const crTouch = cr ? crRows.flatMap((r) => r.slice(1).map((l, k) => [r[k], l])).filter(([a, b]) => (tw(a) + tw(b)) / 2 + 2 > +cr[1]) : [];
  ok("CHORALROOT's perform values are named whole, a gap between (CHANC)", cr && +cr[3] - 2 > longest && !crTouch.length, cr ? "cells " + cr[3] + " wide, " + cr[1] + " apart; touching: " + crTouch.map((q) => q.join("/")).join(", ") : "not found")
  const rk = /inl\(dv, P\(9\), x, y \+ 116, 100, "QUANT", c(?:, (\d+))?\)/.exec(src), lw = rk ? +(rk[1] || 34) : 0;
  ok("RAKE's STYLE and QUANT values stand apart from their names", lw - Math.max(tw("STYLE"), tw("QUANT")) >= 5, lw + " for " + tw("QUANT"));
  const kb = num(/button\(sx \+ 52, by - 14, (\d+), 10, "KEEP B"/);      // (KEEP B moved beside the large view's scene slider: 11.14)
  ok("GRIII's KEEP B is whole, beside the scene slider (11.14)", kb && kb[0] - 2 > tw("KEEP B"), kb ? kb[0] + " wide" : "not found")
}
{ // a macro is the track's, and a rack goes on any track (docs/DEVICES-PLAN.md 7.4): one macro on the synth's cutoff, the delay's
  // time and the arp's rate (the last two move in steps); all three move with it and are heard; through a preset and undo
  // it keeps its hold; saved as a rack and loaded onto a kit track, which becomes a synth track as one step of undo, the
  // macro still moves all three
  const x = engine(), cat = x.cat, M = () => x.model(), t = M().tracks.findIndex((T) => T.type === 0), kt = M().tracks.findIndex((T) => T.type === 2);
  const dev = (tt, role) => M().tracks[tt].devices.find((d) => d.role === role), par = (d, label) => cat.byType.get(d.type).params.find((q) => q.label === label);
  x.w_insadd(t, -1, cat.effects.find((q) => q.name === "DELAY").kind);
  x.w_mfx(t, 1, -1, 7);
  const three = (tt) => [[dev(tt, "src"), "CUTOFF"], [dev(tt, "ins"), "TIME"], [dev(tt, "midi"), "RATE"]].map(([d, l]) => ({ d, q: d && par(d, l) }));
  const vals = (tt) => three(tt).map(({ d, q }) => { const n = M().tracks[tt].devices.find((e) => e.id === d.id); return n.p[q.id]; });
  const got = three(t), have = got.every((g) => g.d && g.q);
  if (have) got.forEach(({ d, q }) => x.w_map(t, d.id, q.id, 2, 0, 0, q.kind === 0 ? 0.6 : 0.9));
  const mapped = have && got.every(() => x.last && x.last.ok);
  x.w_macro(t, 0, 0); const lo = vals(t);
  const loud = () => { let s = 0; for (let b = 0; b < 200; b++) { const f = new Float32Array(x.memory.buffer, x.w_render(128), 256); for (let i = 0; i < 256; i++) s += f[i] * f[i]; } return s; };
  x.w_pad(t, 60, 100); const a0 = loud();
  x.w_macro(t, 0, 1); const hi = vals(t), a1 = loud(); x.w_pad(t, 60, 0);
  const moved = have && lo.every((v, i) => v !== hi[i]);
  ok("one macro moves the synth's cutoff, the delay's time and the arp's rate (two of them in steps), and is heard", mapped && moved && a0 !== a1,
    (have ? "" : "a device or value not found; ") + "at 0 " + JSON.stringify(lo) + ", at 1 " + JSON.stringify(hi) + "; heard " + a0.toFixed(2) + " / " + a1.toFixed(2));
  const before = vals(t);
  x.w_engine(t, M().tracks[t].engine, 1); const pre = vals(t);
  x.w_undo(0); const und = vals(t);
  ok("a macro keeps its hold through a preset loaded into the instrument and through undo (review A4)", JSON.stringify(pre) === JSON.stringify(before) && JSON.stringify(und) === JSON.stringify(before),
    "held " + JSON.stringify(before) + "; after a preset " + JSON.stringify(pre) + "; after undo " + JSON.stringify(und));
  const c = chainOf(M(), t, cat, "WARM PAD");
  x.w_presetload(kt, -1, c.text, true); const asked = !x.last.ok;
  const clips = JSON.stringify(M().tracks[kt].clips);
  x.w_presetload(kt, -1, c.text, true, true);
  const conv = x.last.ok && M().tracks[kt].type === 0 && JSON.stringify(M().tracks[kt].clips) === clips;
  const three2 = three(kt), have2 = three2.every((g) => g.d && g.q);
  x.w_macro(kt, 0, 0); const lo2 = have2 ? vals(kt) : []; x.w_macro(kt, 0, 1); const hi2 = have2 ? vals(kt) : [];
  const still = have2 && lo2.every((v, i) => v !== hi2[i]);
  x.w_undo(0);
  ok("a synth's rack on a kit track is refused unless the track is converted; converted, its clips stay, the macro moves all three, and one undo gives the kit back",
    asked && conv && still && M().tracks[kt].type === 2, "refused first: " + asked + "; converted: " + conv + "; at 0 " + JSON.stringify(lo2) + ", at 1 " + JSON.stringify(hi2) + "; after undo the track is type " + M().tracks[kt].type);
}
{ // QUARTET's patching (docs/DEVICES-PLAN.md 9.9): the one answer to "where would it go", and the rope. The page's own
  // drag of every output to every input is ?selftest in the browser (main.js); here the rules it stands on
  const pts = [];
  for (let r = 0; r < 4; r++) for (let c = 0; c < 12; c++) pts.push({ key: (c % 3 ? "i" : "o") + (r * 12 + c), out: c % 3 === 0, x: 20 + c * 30, y: 20 + r * 22, vis: !(r === 3 && c > 8) });
  let right = 0, none = 0, hidden = 0, kind = 0, n = 0;
  for (const p of pts) for (const [dx, dy] of [[0, 0], [5, 7], [-8, 3], [9, -9]]) {
    n++;
    const got = pickPoint(pts, p.out, p.x + dx, p.y + dy);
    if (!p.vis) { if (!got || got.key !== p.key) hidden++; continue; }
    if (got && got.key === p.key) right++;
    if (got && !!got.out !== p.out) kind++;
  }
  for (const p of pts) if (pickPoint(pts, !p.out, p.x, p.y) && pickPoint(pts, !p.out, p.x, p.y).key === p.key) kind++;
  none = pickPoint(pts, false, 20 + 1.5 * 30, 20 + 11) === null ? 1 : 0;      // (between rows and columns: no point within reach)
  const vis = pts.filter((p) => p.vis).length * 4;
  ok("a held plug takes the nearest point of the kind it goes into, within reach, and never one that cannot be seen (9.9)", right === vis && kind === 0 && hidden === (pts.length * 4 - vis) && none === 1,
    right + " of " + vis + " aims, up to " + REACH + " dots off, took the point aimed at; " + kind + " took a point of the wrong kind; " + hidden + " aims at hidden points took nothing there; between points: " + (none ? "nothing" : "SOMETHING"));
  const r = new Rope(16), a = [10, 10], b = [200, 30];
  let moved = 0;
  for (let f = 0; f < 600; f++) if (r.step(a, b, 60)) moved++;
  const low = r.lowest(), ends = Math.hypot(r.p[0][0] - a[0], r.p[0][1] - a[1]) + Math.hypot(r.p[15][0] - b[0], r.p[15][1] - b[1]);
  const below = r.p.some((q) => q[1] > 60.001);
  let woke = r.step([12, 10], b, 60);
  ok("a cable is a rope: pinned on its points, hanging under them, never below the panel, still at rest and stirred when an end moves (9.9)", ends < 1e-6 && low[1] > 30 && !below && moved < 600 && woke,
    "ends off their points by " + ends.toFixed(6) + "; lowest at " + low[1].toFixed(1) + " (ends at 10 and 30, floor 60); worked out in " + moved + " of 600 frames before it rested; moved again when an end moved: " + woke);
}
{ // HARMONOSCOPE's names (docs/HARMONOSCOPE.md; core/hscope.c is the same rule): the board's progression in C minor
  const CMIN = [0, 2, 3, 5, 7, 8, 10], key = (ps) => [ps.reduce((m, p) => m | 1 << (p % 12), 0), ps[0] % 12];
  const want = [[[48, 51, 55, 58, 62], "Cm9", "i9", "DO RE ME SOL TE"], [[44, 48, 51, 55, 62], "A♭maj7♯11", "VImaj7♯11", "LE DO RE ME SOL"],
    [[50, 53, 56, 60], "Dm7♭5", "iiø7", "RE FA LE DO"], [[43, 47, 50, 53, 56], "G7♭9", "V7♭9", "SOL LE TI RE FA"], [[46, 51, 55], "E♭maj/B♭", "III6/4", "TE ME SOL"],
    [[47, 51, 54, 58], "Bmaj7", "out of key", "TI RI FI LI"], [[48, 52, 55, 57], "C6", "Iadd6", "DO MI SOL LA"]];
  const bad = want.filter(([ps, nm, ro, so]) => { const [m, b] = key(ps), c = hsName(m, b, 0, CMIN, false); return c.name !== nm || c.roman !== ro || c.solf.join(" ") !== so; })
    .map(([ps, nm]) => { const [m, b] = key(ps), c = hsName(m, b, 0, CMIN, false); return nm + " came out " + c.name + " " + c.roman + " " + c.solf.join(" "); });
  const g = hsName(key([50, 53, 56, 60])[0], 2, 7, [0, 2, 4, 5, 7, 9, 11], true);
  ok("HARMONOSCOPE names chords in the project's key: names, Roman numerals, notes spelled by degree, solfege movable and fixed", !bad.length && g.solf.join(" ") === "RE FA LE DO",
    bad.join("; ") || "all " + want.length + " named as the board has them; in G major with FIXED DO, Dm7♭5 is " + g.solf.join(" "));
}
{ // lanes that play by themselves (core.h, LANE_*), by the page's own commands: a lock on the mixer's level at each end of
  // the loop, the lane set to GLIDE, and the track is heard rising. A mute is no step lock (the owner: "Mutes should only be
  // available as an arranger lane", docs/M0-AUDIT.md 265): the lock is refused and the step is heard
  const x = engine();
  x.w_new();
  const mix = find(x.model().tracks[1].devices, "mix"), q = x.cat.byType.get(mix.type).par.get(0);
  for (let s = 0; s < 16; s += 4) x.w_toggle(1, 0, s, 48);
  x.w_lockput(1, 0, 0, mix.id, 0, 0.05); x.w_lockput(1, 0, 15, mix.id, 0, 0.9);
  const n = x.w_lanemode(1, 0, mix.id, 0, 3);
  x.w_lockput(1, 0, 8, mix.id, 4, 1);
  const clip = clipOf(x.model(), 1, 0), lanes = JSON.stringify(clip.lmodes), nl = clip.locks.length;
  x.solo(1); x.w_launch(1, 0); x.w_play(1);
  const q1 = x.play(Math.round(BAR / 4)).rms, q2 = (x.play(Math.round(BAR / 4)), x.play(Math.round(BAR / 16)).rms), q4 = (x.play(Math.round(BAR * 3 / 16)), x.play(Math.round(BAR / 4)).rms);
  ok("a lane plays by itself from the page's commands: the mixer's level glides up through the bar; a mute lock is refused and its step is heard",
    q && q.lock === 1 && n === 1 && nl === 2 && lanes === "[[" + mix.id + ",0,3]]" && q4 > q1 * 3 && q2 > q1,
    "the first quarter " + q1.toFixed(4) + ", step 9 " + q2.toFixed(5) + ", the last quarter " + q4.toFixed(4) + "; " + nl + " locks, the mute's refused; lanes " + lanes);
}
{ // a strip's lanes play by themselves as a track's (docs/M0-AUDIT.md 271): the master's level locked at each end of its clip's loop,
  // its lane set to GLIDE on the master's address (8 + 2) by the track's own LANE_MODE, and the project is heard rising
  const x = engine();
  x.w_new();
  for (let s = 0; s < 16; s += 4) x.w_toggle(1, 0, s, 48);
  const MI = 0xFFFFFF02;
  x.w_lockput(10, 0, 0, MI, 0, 0.05); x.w_lockput(10, 0, 15, MI, 0, 0.9);
  const n = x.w_lanemode(10, 0, MI, 0, 3);
  const sc = ((x.model().sclips || [])[2] || []).find((q) => q.i === 0) || {}, lanes = JSON.stringify(sc.lmodes || []);
  x.solo(1); x.w_launch(1, 0); x.w_play(1);
  const q1 = x.play(Math.round(BAR / 4)).rms, q4 = (x.play(Math.round(BAR / 2)), x.play(Math.round(BAR / 4)).rms);
  ok("a strip's lane plays by itself: the master's level glides up through the bar, set by the track's own LANE_MODE on its address",
    lanes === "[[" + (MI >>> 0) + ",0,3]]" && q4 > q1 * 3, "the first quarter " + q1.toFixed(4) + ", the last quarter " + q4.toFixed(4) + "; lanes " + lanes + ", result " + JSON.stringify(n));
}
{ // a return's clips launch, follow and are copied by the track's own commands on its address (docs/M0-AUDIT.md 274): a TOGGLE clip
  // pressed twice plays and stops; a clip whose FOLLOW is NEXT gives way to the next after one time round; a clip copied from
  // return A to return B carries its MIX lock and drops its DELAY lock (B has none: 261); a return's clip is never pasted onto a
  // track, nor a track's onto a return; the tracks' clips are untouched
  const x = engine();
  x.w_new();
  const st = (s) => { const z = new Float32Array(x.memory.buffer, x.w_state(), 200); return { clip: z[188 + s * 8] | 0, queued: z[189 + s * 8] | 0 }; };
  const was = JSON.stringify(x.model().tracks.map((T) => T.clips)), A = 8, MA = 0xFFFFFF00, dl = (x.model().devices || []).find((d) => d.role === "fx" && d.at === 0);
  x.w_toggle(A, 0, 0, 60); x.w_toggle(A, 1, 4, 60);
  x.w_lockput(A, 0, 0, MA, 0, 0.3); x.w_lockput(A, 0, 0, dl.id, 1, 0.4);
  x.w_cliplaunch(A, 0, 0, 2);                           // TOGGLE
  x.w_launch(A, -1);                                    // (a new project's return plays its chosen clip: stopped first)
  x.w_play(1); x.w_press(A, 0); x.play(BAR + 64);
  const on1 = st(0).clip;
  x.w_press(A, 0); x.play(BAR + 64);
  const off1 = st(0).clip;
  x.w_cliplaunch(A, 0, 0, 0); x.w_cliplaunch(A, 0, 2, 3); x.w_cliplaunch(A, 0, 3, 1);       // TRIGGER, FOLLOW NEXT, AFTER 1
  x.w_press(A, 0); x.play(BAR + 64);
  const f0 = st(0).clip; x.play(BAR);
  const f1 = st(0).clip;
  x.w_play(0);
  const dropped = x.w_clipcopy(A, 0, 9, 3), sb = ((x.model().sclips || [])[1] || []).find((q) => q.i === 3) || {}, lk = JSON.stringify(sb.locks || []);
  x.w_clipcopy(A, 0, 0, 5); const no1 = x.last && !x.last.ok; x.w_clipcopy(0, 0, A, 5); const no2 = x.last && !x.last.ok;
  const same = JSON.stringify(x.model().tracks.map((T) => T.clips)) === was;
  ok("a return's clip launches by the track's LAUNCH (TOGGLE: on, then off), follows NEXT after one time round, and is copied to return B with its MIX lock, its DELAY lock dropped; never onto a track; the tracks untouched",
    on1 === 0 && off1 === -1 && f0 === 0 && f1 === 1 && dropped === 1 && lk === "[[0," + ((MA + 1) >>> 0) + ",0,0.3]]" && no1 && no2 && same,
    "toggle " + on1 + "/" + off1 + ", follow " + f0 + " then " + f1 + ", dropped " + dropped + ", B's locks " + lk + ", refused " + no1 + "/" + no2 + ", tracks the same " + same);
}
{ // a return copied whole over the other by the track's COPY THE TRACK / PASTE OVER IT (docs/M0-AUDIT.md 276): return B becomes
  // return A's effects with their values, its MIX (level, mute), its clips with their locks on B's own devices now; one step of
  // undo brings B back; the master, a track and a return never take one another's place; the tracks and return A untouched
  const x = engine();
  x.w_new();
  const M = () => x.model(), D = () => M().devices || [], cat = x.cat, drv = cat.effects.find((z) => z.name === "DRIVE"), pid = drv.params[0].id;
  const chain = (s) => [...D().filter((d) => d.role === "fx" && d.at === s), ...D().filter((d) => d.role === "sfx" && d.at >= s * 4 && d.at < s * 4 + 4).sort((a, b) => a.at - b.at)];
  const kinds = (s) => chain(s).map((d) => cat.byType.get(d.type).name + ":" + JSON.stringify(d.p)).join(" ");
  const A = 8, B = 9, MA = 0xFFFFFF00, trk = JSON.stringify(M().tracks);
  x.w_stripfx(0, 0, drv.kind);
  const dA = chain(0)[1];
  x.w_setinst(0, dA.id, pid, 0.3125);
  x.w_set(0, 52, 0, 0.55); x.w_stripfx(0, 4, 0, 1);
  x.w_toggle(A, 0, 0, 60); x.w_lockput(A, 0, 0, MA, 0, 0.3); x.w_lockput(A, 0, 0, dA.id, pid, 0.4);
  x.w_map(A, dA.id, pid, 2, 0, 0, 0.3); x.w_macro(A, 0, 1); x.w_mod(A, 1, -1, 1);       // macro 1 on A's DRIVE, an LFO on A
  const mmOf = (s) => { const m = (M().smm || [])[s] || {}; return { n: (m.maps || []).length, mac: (m.mac || [])[0], inst: ((m.maps || [])[0] || [])[0] }; };
  const smods = (s) => D().filter((d) => d.role === "smod" && d.at >= s * 8 && d.at < s * 8 + 8);
  const aWas = kinds(0), aClips = JSON.stringify((M().sclips || [])[0]), bWas = kinds(1), stWas = JSON.stringify(M().strips), bClips = JSON.stringify((M().sclips || [])[1]);
  x.w_trackcopy(B, A);
  const okCopy = x.last && x.last.ok, cB = chain(1), bNow = kinds(1), stNow = JSON.stringify(M().strips);
  const b0 = ((M().sclips || [])[1] || []).find((q) => q.i === 0) || {}, lk = JSON.stringify(b0.locks || []);
  const want = JSON.stringify([[0, (MA + 1) >>> 0, 0, 0.3], [0, cB[1] ? cB[1].id : -1, pid, 0.4]].sort());
  const idsOwn = cB.length === 2 && cB.every((d, i) => d.id !== chain(0)[i].id);
  const mB = mmOf(1), mA = mmOf(0), modB = smods(1), modA = smods(0);
  const mmOk = mB.n === 1 && Math.abs(mB.mac - 1) < 1e-4 && JSON.stringify(mB.inst) !== JSON.stringify(mA.inst) && modB.length === 1 && modA.length === 1 && modB[0].id !== modA[0].id && modB[0].type === modA[0].type;
  const aSame = kinds(0) === aWas && JSON.stringify((M().sclips || [])[0]) === aClips;
  x.w_undo(0);
  const bBack = kinds(1) === bWas && JSON.stringify((M().sclips || [])[1]) === bClips && JSON.stringify(M().strips) === stWas;
  x.w_undo(1);
  const bRedo = kinds(1) === bNow;
  x.w_trackcopy(10, A); const no1 = x.last && !x.last.ok; x.w_trackcopy(A, 10); const no2 = x.last && !x.last.ok;
  x.w_trackcopy(1, A); const no3 = x.last && !x.last.ok; x.w_trackcopy(A, 1); const no4 = x.last && !x.last.ok;
  const same = JSON.stringify(M().tracks) === trk;
  ok("return B becomes a copy of return A whole: its effects and values, its MIX, its clips with their locks on B's own devices; one undo brings B back and redo the copy; the master and the tracks never take part; the tracks and return A untouched",
    okCopy && bNow === aWas && idsOwn && mmOk && JSON.stringify(JSON.parse(lk).sort()) === want && aSame && bBack && bRedo && no1 && no2 && no3 && no4 && same,
    "B " + bNow + " (A " + aWas + "); B's locks " + lk + " want " + want + "; strips " + stWas + " -> " + stNow + "; own ids " + idsOwn + "; macros, maps and modulators " + JSON.stringify([mA, mB, modA.length, modB.length]) + " " + mmOk + ", A the same " + aSame + ", undo " + bBack + ", redo " + bRedo + ", refused " + [no1, no2, no3, no4] + ", tracks the same " + same);
}
{ // the clip's live functions on a return's or the master's clip, by the track's own FN on its address (docs/M0-AUDIT.md 280): the master's
  // level locked to nothing on its step 2 silences that step; SWING starts the silence late, LENGTH ends it early, QUANTIZE pulls a step
  // nudged late back onto its place, HUMANIZE moves it by chance; TRANSPOSE, STRUM and VELOCITY are refused; the tracks' clips untouched
  const run = (kind, amt, micro = 0, bars = 1) => {
    const x = engine();
    x.w_new();
    for (let s = 0; s < 16; s++) x.w_toggle(1, 0, s, 48);
    x.w_toggle(10, 0, 1, 60); x.w_lockput(10, 0, 1, 0xFFFFFF02, 0, 0);
    if (micro) x.w_noteedit(10, 0, 1, 60, 3, micro);
    let added = null;
    if (kind) { added = x.w_fn(10, 0, 0, 0, kind); x.w_fn(10, 0, 3, 0, amt); }
    const sc = ((x.model().sclips || [])[2] || []).find((q) => q.i === 0) || {}, fns = JSON.stringify(sc.fns || []);
    x.solo(1); x.w_launch(1, 0); x.w_play(1);
    const r = [];
    x.play(BAR * (1 + bars), (b, f) => { let s = 0; for (let i = 0; i < 256; i++) s += f[i] * f[i]; r.push(Math.sqrt(s / 256)); });
    const loud = [...r].sort((a, b) => a - b)[Math.floor(r.length / 2)], out = [];
    for (let k = 1; k <= bars; k++) {                    // each bar from the second: where the silence begins and ends, in blocks from step 2's place
      const s0 = k * BAR + Math.round(BAR / 16), q = (i) => r[i] < loud * 0.1;
      let a = s0 - 20; while (a < s0 + 60 && !q(a)) a++;
      let e = a; while (e < s0 + 120 && q(e)) e++;
      out.push([a - s0, e - s0]);
    }
    return { x, out, fns, added };
  };
  const plain = run(0, 0).out[0], sw = run(4, 100), ln = run(7, 25), late = run(0, 0, 12).out[0], qn = run(1, 100, 12), hu = run(3, 100, 0, 6);
  const x = engine(); x.w_new();
  const was = JSON.stringify(x.model().tracks.map((T) => T.clips));
  const no = [5, 2, 6].map((k) => (x.w_fn(9, 0, 0, 0, k), x.last && !x.last.ok && /notes/.test(x.last.err || "")));
  x.w_fn(9, 0, 0, 0, 1); const ok5 = x.last && x.last.ok; x.w_fn(9, 0, 5, 0, 5); const no5 = x.last && !x.last.ok;
  const same = JSON.stringify(x.model().tracks.map((T) => T.clips)) === was && JSON.stringify(sw.x.model().tracks[1].clips) === JSON.stringify(run(0, 0).x.model().tracks[1].clips);
  const step = BAR / 16, hs = hu.out.map((o) => o[0]), hmoved = hs.some((v) => v > plain[0] + 2) && hs.every((v) => v >= plain[0] - 1 && v <= plain[0] + step / 4 + 2);
  ok("a return's and the master's clip take QUANTIZE, HUMANIZE, SWING and LENGTH by the track's FN on its address, heard in its locks' timing; TRANSPOSE, STRUM and VELOCITY refused; the tracks' clips untouched",
    sw.fns === "[4,0,100]" && sw.out[0][0] > plain[0] + step / 4 && ln.out[0][1] - ln.out[0][0] < (plain[1] - plain[0]) * 0.5 && late[0] > plain[0] + step / 3 && Math.abs(qn.out[0][0] - plain[0]) <= 2
      && hmoved && no.every(Boolean) && ok5 && no5 && same,
    "silence on step 2 from/to (blocks): plain " + plain + ", SWING 100 " + sw.out[0] + ", LENGTH 25 " + ln.out[0] + ", nudged late " + late + ", QUANTIZE 100 " + qn.out[0] + ", HUMANIZE 100 starts " + hs + "; fns " + sw.fns + "; refused " + no + "/" + no5 + ", tracks the same " + same);
}
{ // an effects rack (docs/M0-AUDIT.md 281): the track rack's own text with the mark "effects" (library.js fxRackText), loaded by the track's
  // KIT_LOAD with b 4. Return A's chain (DELAY, DRIVE) with a macro on DRIVE and an LFO, saved and loaded on return B: B's effects are A's,
  // new devices, its macro and LFO with it, the macro's map on B's own DRIVE; undo brings B back. Loaded on track 2: its effects are the
  // rack's, its instrument, MIDI effects, macros, modulators, clips and name stay, its macro's map on the instrument still moves it, its
  // map on the effect replaced is gone; undo. Track 2's rack loaded on the master: its effects, macros and modulator, the map re-pointed,
  // the map on its instrument not in it; undo. Five effects and a kit's rack refused on a return before anything changes
  const x = engine();
  x.w_new();
  const M = () => x.model(), D = () => M().devices || [], cat = x.cat, drv = cat.effects.find((z) => z.name === "DRIVE"), crs = cat.effects.find((z) => z.name === "CRUSH"), pid = drv.params[0].id;
  const nameOf = (d) => cat.byType.get(d.type).name;
  const chainS = (s) => [...D().filter((d) => d.role === "fx" && d.at === s && cat.byType.get(d.type) && cat.byType.get(d.type).cat === "effect"), ...D().filter((d) => d.role === "sfx" && d.at >= s * 4 && d.at < s * 4 + 4).sort((a, b) => a.at - b.at)];
  const smods = (s) => D().filter((d) => d.role === "smod" && (d.at >> 3) === s).sort((a, b) => a.at - b.at), smm = (s) => (M().smm || [])[s] || {};
  const kinds = (L) => L.map((d) => nameOf(d) + ":" + JSON.stringify(d.p)).join(" ");
  const A = 8, B = 9, MS = 10;
  x.w_stripfx(0, 0, drv.kind);
  const dA = chainS(0)[1];
  x.w_setinst(0, dA.id, pid, 0.3125);
  x.w_map(A, dA.id, pid, 2, 0, 0, 0.3); x.w_macro(A, 0, 0.7); x.w_mod(A, 1, -1, 1);
  const rA = fxRackText("RA", chainS(0), smods(0), smm(0)), jA = JSON.parse(rA.text);
  const bWas = kinds(chainS(1)), bmm = JSON.stringify(smm(1)), trk = JSON.stringify(M().tracks);
  x.w_kitload(B, rA.text, false, false, true);
  const okB = x.last && x.last.ok, cB = chainS(1), mB = smm(1), modB = smods(1);
  const bLoaded = kinds(cB) === kinds(chainS(0)) && cB.every((d, i) => d.id !== chainS(0)[i].id) && Math.abs(((mB.mac || [])[0] || 0) - 0.7) < 1e-3
    && (mB.maps || []).length === 1 && mB.maps[0][0] === cB[1].id && modB.length === 1 && modB[0].type === smods(0)[0].type && modB[0].id !== smods(0)[0].id;
  const aSame = chainS(0).length === 2 && JSON.stringify(M().tracks) === trk;
  x.w_undo(0);
  const bBack = kinds(chainS(1)) === bWas && JSON.stringify(smm(1)) === bmm && smods(1).length === 0;
  // onto track 2 (a synth): its own macro on its instrument and on an effect of its own, its own LFO, a lock on that effect
  const T = () => M().tracks[1], src = find(T().devices, "src"), sp = cat.byType.get(src.type).params[0].id;
  x.w_insert(1, 0, crs.kind);
  const e0 = find(T().devices, "ins", 0);
  x.w_map(1, src.id, sp, 2, 0, 0, 1); x.w_map(1, e0.id, crs.params[0].id, 2, 0, 0, 1); x.w_mod(1, 1, -1, 1); x.w_macro(1, 0, 0.25);
  const t2 = { type: T().type, src: src.id, clips: JSON.stringify(T().clips), name: T().name, mods: T().devices.filter((d) => d.role === "mod").map((d) => d.id).join(), mac: JSON.stringify(T().mac), insWas: kinds(T().devices.filter((d) => d.role === "ins")) };
  x.w_kitload(1, rA.text, false, false, true);
  const okT = x.last && x.last.ok, ins = T().devices.filter((d) => d.role === "ins").sort((a, b) => a.at - b.at);
  const tKept = T().type === t2.type && find(T().devices, "src").id === t2.src && JSON.stringify(T().clips) === t2.clips && T().name === t2.name
    && T().devices.filter((d) => d.role === "mod").map((d) => d.id).join() === t2.mods && JSON.stringify(T().mac) === t2.mac;
  const tFx = ins.map(nameOf).join() === chainS(0).map(nameOf).join() && (T().maps || []).length === 1 && T().maps[0][0] === t2.src;
  x.w_macro(1, 0, 0.9); const sv1 = find(T().devices, "src").p[sp]; x.w_macro(1, 0, 0.1); const sv2 = find(T().devices, "src").p[sp];
  const macWorks = Math.abs(sv1 - sv2) > 0.1;
  x.w_undo(0); x.w_undo(0); x.w_undo(0);                // (the two macro turns are steps of their own, then the load)
  const tBack = kinds(T().devices.filter((d) => d.role === "ins")) === t2.insWas && (T().maps || []).length === 2;
  // track 2's rack onto the master
  const fxT = T().devices.filter((d) => d.role === "ins").sort((a, b) => a.at - b.at), rT = fxRackText("RT", fxT, T().devices.filter((d) => d.role === "mod"), T()), jT = JSON.parse(rT.text);
  const mWas = kinds(chainS(2)), mmWas = JSON.stringify(smm(2));
  x.w_kitload(MS, rT.text, false, false, true);
  const okM = x.last && x.last.ok, cM = chainS(2), mM = smm(2);
  const mLoaded = cM.map(nameOf).join() === "CRUSH" && (mM.maps || []).length === 1 && mM.maps[0][0] === cM[0].id && smods(2).length === 1 && jT.maps.length === 1;
  x.w_undo(0);
  const mBack = kinds(chainS(2)) === mWas && JSON.stringify(smm(2)) === mmWas;
  // refusals: five effects; a kit's rack on a return
  const five = JSON.stringify({ ...jA, devices: [0, 1, 2, 3, 4].map((i) => ({ ...jA.devices[1], at: i })).concat(jA.devices.filter((d) => d.role === "mod")), maps: [] });
  const before = JSON.stringify([D(), M().smm]);
  x.w_kitload(B, five, false, false, true); const no5 = x.last && !x.last.ok && /more effects/i.test(x.last.err || "");
  x.w_kitload(B, kitOf(M(), 0, "K", true).text, true); const noKit = x.last && !x.last.ok && /no instrument/i.test(x.last.err || "");
  const still = JSON.stringify([D(), M().smm]) === before;
  ok("an effects rack: return A's to return B with its macro, LFO and map re-pointed, and undo; onto track 2, its instrument, MIDI effects, macros, modulators, clips and name kept, its macro still moving its instrument, and undo; track 2's onto the master, and undo; five effects and a kit's rack refused on a return",
    jA.effects === 1 && jA.chain === 1 && jA.rack === 1 && okB && bLoaded && aSame && bBack && okT && tKept && tFx && macWorks && tBack && okM && mLoaded && mBack && no5 && noKit && still,
    JSON.stringify({ text: jA.devices.map((d) => d.role + d.at).join(), okB, bLoaded, aSame, bBack, okT, tKept, tFx, macWorks: [sv1, sv2], tBack, okM, mLoaded, mM: mM.maps, mBack, no5, noKit, still, err: x.last && x.last.err }));
}
{ // a return's step clicked off by the track's NOTE_TOGGLE on its address (the page's step row since docs/M0-AUDIT.md 282) takes its
  // values and locks with it, as a track's does; undo brings them back
  const x = engine();
  x.w_new();
  const A = 8, MA = 0xFFFFFF00, sc = () => ((x.model().sclips || [])[0] || []).find((q) => q.i === 0) || {};
  x.w_toggle(A, 0, 2, 60); x.w_lockput(A, 0, 2, MA, 0, 0.3);
  const n1 = (sc().locks || []).length, on1 = (sc().notes || []).length;
  x.fl = 0; x.w_toggle(A, 0, 2, 60); x.fl = undefined;
  const n2 = (sc().locks || []).length, on2 = (sc().notes || []).length;
  x.w_undo(0);
  const n3 = (sc().locks || []).length;
  ok("a return's step clicked off by the track's toggle takes its locks with it; undo brings them back", n1 === 1 && on1 === 1 && n2 === 0 && on2 === 0 && n3 === 1, [n1, on1, n2, on2, n3].join());
}
{ // a track's lanes on the timeline (core.h, fd_apt), by the page's own commands: two points of the level, and the
  // arrangement plays the track rising; the points come to the page with the project, and a lane is cleared
  const x = engine();
  x.w_new();
  for (let s = 0; s < 16; s += 2) x.w_toggle(1, 0, s, 48);
  x.w_arrput(1, 0, 2, 0);
  x.w_arrlane(1, 0, 0, 0, 0.05); const n = x.w_arrlane(1, 0, 0, 32, 0.9);
  const pts = JSON.stringify(x.model().tracks[1].apts);      // (format 5: its points by lane, the level's lane the first: 516)
  x.solo(1); x.w_arrmode(1); x.w_arrseek(0); x.w_play(1);
  const a = x.play(Math.round(BAR / 2)).rms, b = (x.play(BAR), x.play(Math.round(BAR / 2)).rms);
  x.w_play(0);
  const left = x.w_arrlane(1, 2, 0);
  ok("a track's lane on the timeline plays with the arrangement from the page's commands, comes to the page with the project, and is cleared",
    n === 2 && pts === "[0,0,0.05,32,0,0.9]" && b > a * 5 && left === 0 && !x.model().tracks[1].apts.length, "the first half bar " + a.toFixed(4) + ", the last " + b.toFixed(4) + "; points " + pts);
}
{ // a prebuilt device (devices/prebuilt/README.md) is loaded only with the sha256 written beside it (js/extdev.js)
  const { createHash } = await import("node:crypto"), te = new TextEncoder();
  const here = dirname(fileURLToPath(import.meta.url)), bytes = readFileSync(join(here, "devices/modal.wasm"));
  const vec = [["", "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"], ["abc", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"],
    ["abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq", "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"]];
  const badv = vec.filter(([t, h]) => sha256(te.encode(t)) !== h).length, len = [55, 56, 63, 64, 65, 1000].filter((n) => { const b = new Uint8Array(n).map((_, i) => i * 7); return sha256(b) !== createHash("sha256").update(b).digest("hex"); }).length;
  const real = createHash("sha256").update(bytes).digest("hex"), good = prebuiltWhy(bytes, real + "  modal.wasm\n"), other = prebuiltWhy(bytes, "0".repeat(64) + "  modal.wasm\n");
  const none = prebuiltWhy(bytes, null), junk = prebuiltWhy(bytes, "not a hash\n"), flipped = new Uint8Array(bytes); flipped[100] ^= 1;
  const changed = prebuiltWhy(flipped, real + "  modal.wasm\n");
  ok("a prebuilt device loads only when its sha256 is the one beside it: refused with why when it differs, when its bytes changed, when the file is missing or holds no hash",
    !badv && !len && good === "" && /not the 0000/.test(other) && /no sha256 file/.test(none) && /does not begin/.test(junk) && /its sha256 is/.test(changed),
    "test vectors " + (vec.length - badv) + "/" + vec.length + ", lengths across a block " + (6 - len) + "/6; MODAL's own: " + JSON.stringify(good) + "; another: " + other + "; one byte changed: " + changed + "; none: " + none);
}
{ // Step Preview's command: a step is heard once with nothing playing, an empty step is silent, and nothing is changed
  const x = engine();
  x.w_new();
  x.w_toggle(1, 0, 4, 48);
  const before = JSON.stringify(x.model().tracks[1]);
  x.solo(1);
  x.play(BAR * 2);                                     // (a note put on a step is heard as it goes in: let it end)
  const quiet = x.play(Math.round(BAR / 8)).rms;
  x.w_audition(1, 0, 4);
  const heard = x.play(Math.round(BAR / 8)).rms;
  x.play(BAR * 2);
  x.w_audition(1, 0, 5);
  const empty = x.play(Math.round(BAR / 8)).rms;
  ok("a step chosen with Step Preview on is heard once, with nothing playing: an empty step is silent, and the project is as it was",
    quiet < 1e-5 && heard > 0.001 && empty < heard / 50 && JSON.stringify(x.model().tracks[1]) === before, "before " + quiet.toFixed(5) + ", the step " + heard.toFixed(4) + ", an empty step " + empty.toFixed(5));
}
{ // A value drawn on a step with no note (a ghost step) reaches the page, and a note toggled in takes it; a page looped
  // alone leaves the page every step of the clip to show
  const x = engine();
  x.w_new();
  x.w_noteedit(1, 0, 6, -1, 0, 33);
  x.w_noteedit(1, 0, 6, -1, 1, 72);
  x.w_noteedit(1, 0, 6, -1, 3, -5);
  const g = x.view(1, 0).ghost, mg = (x.model().tracks[1].clips.find((q) => q.i === 0) || {}).ghosts;
  x.w_toggle(1, 0, 6, 50);
  const n = x.model().tracks[1].clips.find((q) => q.i === 0).notes.find((q) => q[0] === 6);
  ok("a velocity, a length and an offset drawn on a step with no note reach the page, in the project's text and in the copy kept by deltas, and a note toggled onto the step takes them",
    g[18] === 33 && g[19] === 72 && g[20] === -5 && JSON.stringify(mg) === "[[6,33,72,-5]]" && n && n[3] === 33 && n[4] === 72 && n[1] === -5,
    "the page's: " + [g[18], g[19], g[20]] + "; the delta copy's: " + JSON.stringify(mg) + "; the note: " + JSON.stringify(n));
  x.w_clipspan(1, 0, 0, 64, 4);                         // four pages, all looped
  const whole = x.view(1, 0).steps;
  x.w_clipspan(1, 0, 1, 16, -1);                        // the second alone
  const one = x.view(1, 0), q = x.model().tracks[1].clips.find((q) => q.i === 0);
  x.w_clipspan(1, 0, 0, 20, 1);                         // one page and a bit: the loop's end is the clip's
  const odd = x.view(1, 0).steps;
  ok("a page looped alone still shows the page every step of the clip: four pages, the loop the second; and a loop that ends inside the last page ends the steps there",
    (whole[0] | whole[1] << 8) === 64 && (one.steps[0] | one.steps[1] << 8) === 64 && q.la === 1 && q.len === 16 && q.pages === 4 && (odd[0] | odd[1] << 8) === 20,
    "all looped " + (whole[0] | whole[1] << 8) + ", the second alone " + (one.steps[0] | one.steps[1] << 8) + " (la " + q.la + ", len " + q.len + ", pages " + q.pages + "), 20 steps " + (odd[0] | odd[1] << 8));
}
{ // a step's function that sends the playhead to the step it stands on does not hold it there (docs/M0-AUDIT.md 162)
  const went = (put) => { const x = engine(); x.w_new(); for (let s = 0; s < 16; s++) x.w_noteput(1, 0, s, 48 + s, 100, 0); put(x); x.w_launch(1, 0); x.w_play(1); x.play(BAR * 2);
    const seen = new Set(); x.play(BAR * 4, () => seen.add(x.track(1, 3))); return seen.size; };
  const restart = went((x) => x.w_trig(1, 0, 0, 3, 1)), jump = went((x) => { x.w_trig(1, 0, 0, 3, 8); x.w_trig(1, 0, 0, 4, 1); }), jpg = went((x) => { x.w_trig(1, 0, 0, 3, 9); x.w_trig(1, 0, 0, 4, 1); });
  const loop4 = went((x) => x.w_trig(1, 0, 3, 3, 1)), plain = went(() => {});
  ok("RESTART, JUMP 1 and JUMP PG 1 on the first step play it and go on: the playhead is not held on one step; RESTART on step 4 still loops four",
    restart === 16 && jump === 16 && jpg === 16 && loop4 === 4 && plain === 16, "steps visited: RESTART on 1: " + restart + ", JUMP 1 on 1: " + jump + ", JUMP PG 1 on 1: " + jpg + ", RESTART on 4: " + loop4 + ", none: " + plain);
}
{ // a step's value let go, a step emptied, and steps copied and pasted as the page does it (docs/M0-AUDIT.md 164)
  const x = engine(); x.w_new(); x.byId = true;
  const q = () => clipOf(x.model(), 1, 0), at = (s) => { const k = q(); return JSON.stringify([k.notes.filter((n) => n[0] === s).map((n) => n.slice(1)), (k.trigs.find((g) => g[0] === s) || []).slice(1), ((k.ghosts || []).find((g) => g[0] === s) || []).slice(1), k.locks.filter((l) => l[0] === s).map((l) => l.slice(1))]); };
  x.w_noteput(1, 0, 2, 60, 77, 48); x.w_noteput(1, 0, 2, 64, 90, 12); x.w_noteedit(1, 0, 2, 60, 3, -5);
  x.w_trig(1, 0, 2, 0, 40); x.w_trig(1, 0, 2, 2, 3); x.w_trig(1, 0, 2, 3, 4); x.w_trig(1, 0, 2, 5, 1);
  const src = x.model().tracks[1].devices.find((d) => d.role === "src");
  x.w_lockput(1, 0, 2, src.id, 0, 0.25); const lockOk = x.last.ok;
  x.w_noteedit(1, 0, 5, -1, 0, 33); x.w_trig(1, 0, 5, 0, 60);      // step 6: no note, a velocity and a chance of its own
  const two = at(2), five = at(5), deflen = (() => { x.w_noteput(1, 0, 9, 50, 100, 0); const l = q().notes.find((n) => n[0] === 9)[4]; x.w_stepclear(1, 0, 9); return l; })();
  const cb = stepsTake(q(), [2, 5]);
  for (const m of stepsPut(cb, 1, 0, 10, 16, true)) x[m[0]](...m.slice(1));
  const fits = at(10) === two && at(13) === five && at(2) === two;
  for (const m of stepsPut(cb, 1, 0, 14, 16, true)) x[m[0]](...m.slice(1));      // the second of them would be step 18 of 16: left
  const edge = at(14) === two && q().notes.every((n) => n[0] < 16);
  ok("steps copied and pasted are the same steps: notes, offset, trig values, a step's own values, locks; one past the clip's end is left", lockOk && fits && edge && cb.length === 2 && cb[1].off === 3, "step 3: " + two + "; step 6: " + five);
  x.w_stepunset(1, 0, 10, 0); x.w_stepunset(1, 0, 10, 2); x.w_stepunset(1, 0, 10, 3); x.w_stepunset(1, 0, 10, 7, 60); x.w_stepunset(1, 0, 10, 8); x.w_stepunset(1, 0, 10, 9);
  const n10 = q().notes.filter((n) => n[0] === 10).sort((a, b) => a[2] - b[2]), g10 = q().trigs.find((g) => g[0] === 10) || [10, 100, 0, 1, 0, 1, 0];
  x.w_stepunset(1, 0, 13, 7); x.w_stepunset(1, 0, 13, 0);
  const g13 = at(13);
  ok("a value of a step let go is the track's own again: chance, ratchet, function, one note's velocity, the notes' length and offset; a step with no note loses its own",
    n10.length === 2 && n10[0][3] === 100 && n10[1][3] === 90 && n10.every((n) => n[4] === deflen && n[1] === 0) && g10[1] === 100 && g10[3] === 1 && g10[4] === 0 && (g10[6] & 1) === 1 && g13 === "[[],[],[],[]]",
    "step 11's notes " + JSON.stringify(n10) + ", its trig " + JSON.stringify(g10) + " (the track's own length " + deflen + "); step 14 " + g13);
  x.w_stepclear(1, 0, 2);
  ok("a step cleared has no note, no value and no lock left", at(2) === "[[],[],[],[]]", at(2));
  { // a kit: cut, copied and pasted for one pad alone (the owner's). Track 1 of a new project is a kit
    const y = engine(); y.w_new(); y.byId = true; y.w_seqtype(0, 0);      // (STEP: the step's values are every pad's; under LANES each pad's are its own, below)
    const L = y.model().tracks[0].devices, ctx = (pad) => ({ pitch: 36 + pad, ids: [L.find((d) => d.role === "pad" && d.at === pad), ...L.filter((d) => d.role === "layer" && d.pad === pad), L.find((d) => d.role === "strip" && d.at === pad)].filter(Boolean).map((d) => d.id) });
    const kq = () => clipOf(y.model(), 0, 1), run = (list) => { for (const m of list) y[m[0]](...m.slice(1)); };
    const ns = (st) => kq().notes.filter((n) => n[0] === st).map((n) => n[2] + ":" + n[3]).sort().join(" "), tg = (st) => (kq().trigs.find((g) => g[0] === st) || []).slice(1, 4).join(","), lk = (st) => kq().locks.filter((l) => l[0] === st).map((l) => l[1] + "/" + l[2]).sort().join(" ");
    const kick = ctx(0), snare = ctx(1);
    y.w_noteput(0, 1, 2, 36, 111, 24); y.w_noteput(0, 1, 2, 37, 90, 24); y.w_trig(0, 1, 2, 0, 40);       // step 3: the kick and the snare, a chance of 40
    y.w_lockput(0, 1, 2, kick.ids[0], 0, 0.3); const l1 = y.last.ok; y.w_lockput(0, 1, 2, snare.ids[0], 0, 0.6); const l2 = y.last.ok;
    y.w_noteput(0, 1, 6, 37, 80, 24); y.w_trig(0, 1, 6, 2, 3);                                          // step 7: the snare alone, three ratchets
    const cb = stepsTake(kq(), [2], kick);
    const took = cb[0].pad === 36 && cb[0].notes.length === 1 && cb[0].notes[0][0] === 36 && cb[0].locks.length === 1 && cb[0].locks[0][0] === kick.ids[0];
    run(stepsPut(cb, 0, 1, 6, 16, true, { ...kick, q: kq() }));                                          // onto step 7, where the snare is: the snare and the step's values stay
    const beside = ns(6) === "36:111 37:80" && tg(6) === "100,0,3" && lk(6) === kick.ids[0] + "/0";
    run(stepsPut(cb, 0, 1, 10, 16, true, { ...kick, q: kq() }));                                         // onto an empty step: the step's values come too
    const alone = ns(10) === "36:111" && tg(10) === "40,0,1" && lk(10) === kick.ids[0] + "/0";
    run(stepsPut(cb, 0, 1, 12, 16, true, { ...snare, q: kq() }));                                        // onto another pad: its note there, the kick's lock stays behind
    const other = ns(12) === "37:111" && lk(12) === "";
    run(stepsCut(kq(), 0, 1, [2], kick));                                                                // cut where the snare is too: the snare, its lock and the step's chance stay
    const cut = ns(2) === "37:90" && tg(2) === "40,0,1" && lk(2) === snare.ids[0] + "/0";
    run(stepsCut(kq(), 0, 1, [10], kick));                                                               // cut where nobody else is: the step is empty
    const last = ns(10) === "" && tg(10) === "" && lk(10) === "";
    ok("a kit's step is taken, pasted and cut for one pad alone: the other pads' notes and locks stay, the step's values go and come only where no other pad plays, a lock is pasted only onto its own pad",
      l1 && l2 && took && beside && alone && other && cut && last, JSON.stringify({ l1, l2, took, beside, alone, other, cut, last, s7: ns(6) + " | " + tg(6) + " | " + lk(6), s11: ns(10) + " | " + tg(10), s13: ns(12) + " | " + lk(12), s3: ns(2) + " | " + tg(2) + " | " + lk(2) }));
  }
  { // a kit under LANES: a pad's step taken and pasted carries its own chance, condition and ratchet (docs/mockups/lanes/NOTES.md)
    const y = engine(); y.w_new(); y.byId = true;
    const L = y.model().tracks[0].devices, ctx = (pad) => ({ pitch: 36 + pad, ids: [L.find((d) => d.role === "pad" && d.at === pad)].filter(Boolean).map((d) => d.id) });
    const kq = () => clipOf(y.model(), 0, 1), run = (list) => { for (const m of list) y[m[0]](...m.slice(1)); }, own = (st, p) => (kq().notes.find((n) => n[0] === st && n[2] === p) || []).slice(5, 8).join(",");
    y.w_noteput(0, 1, 2, 36, 111, 24); y.w_noteput(0, 1, 2, 37, 90, 24); y.w_trig(0, 1, 2, 0, 40, 0); y.w_trig(0, 1, 2, 2, 3, 0);      // step 3: the kick's own chance 40, ratchet 3; the snare's plain
    run(stepsPut(stepsTake(kq(), [2], ctx(0)), 0, 1, 10, 16, true, { ...ctx(0), q: kq(), lanes: true }));
    ok("LANES: a pad's step pasted carries its own chance and ratchet; the other pad's are its own", own(2, 36) === "40,0,3" && own(2, 37) === "" && own(10, 36) === "40,0,3", "kick on step 3: " + own(2, 36) + "; snare: " + (own(2, 37) || "the step's") + "; kick pasted on step 11: " + own(10, 36));
  }
  const g = gesture(), k = { t: 1, c: 0 };                // (seen in the page: Delete after a paste was undone with the paste, the two one step)
  ok("a step cleared and a value let go are edits of a clip: the first of a press or a key is a step for undo, the next goes on with it",
    g.flags("STEP_CLEAR", k) === 0 && g.flags("STEP_UNSET", k) === 1 && (g.begin(), g.flags("STEP_UNSET", k)) === 0);
  { // a strip's edits are steps of undo as a track's clip's are: the first of a gesture a step, the rest with it; launching,
    // stopping and choosing a clip no step (review 6)
    const h = gesture(), sa = { a: 0, b: 0 }, sb = { a: 1, b: 0 };
    const fx1 = h.flags("STRIP_FX", sa), fx2 = h.flags("STRIP_FX", { a: 0, b: 1 }), lk = h.flags("SLOCK", sb), st2 = h.flags("SSTEP", sb);
    h.begin();
    const launch = h.flags("SCLIP", { a: 0, b: 0 }), stop = h.flags("SCLIP", { a: 0, b: 1 }), len = h.flags("SCLIP", { a: 0, b: 3 });
    ok("a strip's edits are steps of undo in the page, as a track's clip's: launching and choosing are not", fx1 === 0 && fx2 === 1 && lk === 0 && st2 === 1 && launch === 1 && stop === 1 && len === 0,
      [fx1, fx2, lk, st2, launch, stop, len].join(","));
  }
}
{ // a step taken off goes whole: its values and its locks with it, not kept for the next press (docs/M0-AUDIT.md 171)
  const x = engine(); x.w_new(); x.byId = true;
  const q = (t) => clipOf(x.model(), t, 0), at = (t, s) => { const k = q(t); return JSON.stringify([k.notes.filter((n) => n[0] === s).map((n) => n[2]).sort(), (k.trigs.find((g) => g[0] === s) || []).slice(1), ((k.ghosts || []).find((g) => g[0] === s) || []).slice(1), k.locks.filter((l) => l[0] === s).map((l) => l[1]).sort()]); };
  const src = x.model().tracks[1].devices.find((d) => d.role === "src"), EMPTY = at(1, 15);
  x.w_toggle(1, 0, 2, 60); x.w_trig(1, 0, 2, 0, 40); x.w_trig(1, 0, 2, 2, 3); x.w_noteedit(1, 0, 2, 60, 0, 77); x.w_lockput(1, 0, 2, src.id, 0, 0.25);
  const full = at(1, 2), had = q(1).locks.some((l) => l[0] === 2);
  x.w_mark(1, 0); x.w_toggle(1, 0, 2, 60); const off = at(1, 2);
  x.w_undo(0); const back = at(1, 2);
  x.w_mark(1, 0); x.w_toggle(1, 0, 2, 60); x.w_mark(1, 0); x.w_toggle(1, 0, 2, 60); const again = q(1).notes.find((n) => n[0] === 2), againAt = at(1, 2);
  ok("a synth's step toggled off is empty: no note, no value of its own, no lock; toggled on again it is a new step; undo puts the old one back",
    had && off === EMPTY && again && again[3] === 100 && !q(1).locks.some((l) => l[0] === 2) && back === full, "full " + full + "; off " + off + "; on again " + againAt + "; undone " + back);
  x.w_noteput(1, 0, 5, 60, 100, 0); x.w_noteput(1, 0, 5, 64, 100, 0); x.w_trig(1, 0, 5, 0, 55); x.w_lockput(1, 0, 5, src.id, 0, 0.5);
  x.w_toggle(1, 0, 5, 64); const chord = at(1, 5);
  x.w_toggle(1, 0, 5, 60); const chordOff = at(1, 5);
  ok("one note of a chord toggled off leaves the step its values and its lock; the last note takes them with it",
    JSON.parse(chord)[0].length === 1 && JSON.parse(chord)[1][0] === 55 && JSON.parse(chord)[3].length === 1 && chordOff === EMPTY, "one note left " + chord + "; none " + chordOff);
  x.w_lockput(1, 0, 9, src.id, 0, 0.7); x.w_noteput(1, 0, 9, 60, 100, 0); x.w_notedel(1, 0, 9, -1);
  ok("a step's notes cleared by themselves leave its lock: that is still a ghost step, and asked for by name", q(1).locks.some((l) => l[0] === 9) && !q(1).notes.some((n) => n[0] === 9), at(1, 9));
  // a kit: the pad's note and the pad's own locks; the step's values go with the last thing on it
  x.w_seqtype(0, 0);                                    // (the kit under STEP: one set of values a step)
  const D = x.model().tracks[0].devices, padDev = (p) => D.find((d) => d.role === "pad" && d.at === p);
  const A = padDev(0), B = padDev(2);
  x.w_toggle(0, 0, 3, 36); x.w_toggle(0, 0, 3, 38); x.w_trig(0, 0, 3, 0, 60);
  x.w_lockput(0, 0, 3, A.id, 0, 0.3); const okA = x.last.ok; x.w_lockput(0, 0, 3, B.id, 0, 0.6); const okB = x.last.ok;
  x.w_toggle(0, 0, 3, 36); const one = JSON.parse(at(0, 3));
  x.w_toggle(0, 0, 3, 38); const none = at(0, 3);
  ok("a kit's pad toggled off a step takes its own locks with it and leaves the other pad's note, its locks and the step's values; the last pad off empties the step",
    okA && okB && JSON.stringify(one[0]) === "[38]" && one[1][0] === 60 && JSON.stringify(one[3]) === JSON.stringify([B.id]) && none === at(0, 15), "pad 1 off " + JSON.stringify(one) + "; pad 3 off " + none);
  x.w_toggle(0, 0, 7, 36); x.w_trig(0, 0, 7, 0, 70); x.w_lockput(0, 0, 7, B.id, 0, 0.6);      // pad 3 has no note there: a lock of its own, a ghost step of that pad's
  x.w_toggle(0, 0, 7, 36); const kept = JSON.parse(at(0, 7));
  ok("another pad's lock on the step is not taken by a pad toggled off: that pad's ghost step stays, with the step's values", !kept[0].length && kept[1][0] === 70 && JSON.stringify(kept[3]) === JSON.stringify([B.id]), JSON.stringify(kept));
}
{ // every command through the audio thread's path (js/worklet.js) has one answer, by the id the page gave it, which rides in the record's seq and
  // comes back in the engine's reply; a refusal has its code: REC_BUSY's is 2 (docs/REFACTOR-SPEC.md, phase 1)
  const got = [];
  let Proc = null;
  globalThis.AudioWorkletProcessor = class { constructor() { this.port = { postMessage: (m) => got.push(m) }; } };
  globalThis.registerProcessor = (n, c) => { Proc = c; };
  globalThis.currentTime = 0;
  await import("./js/worklet.js");
  const w = new Proc({ processorOptions: { wasm: readFileSync(join(dirname(fileURLToPath(import.meta.url)), "fd.wasm")), devices: [] } });
  const seqOf = () => new DataView(w.x.memory.buffer).getUint32(w.x.w_reply(), true);
  const post = (id, f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); got.length = 0; w.port.onmessage({ data: { id, name: m.name, k: m.k, blob: m.blob, flags: 1 } }); return { answers: got.filter((q) => q.answer).map((q) => q.answer), seq: seqOf() }; };
  const cases = [
    ["a note put", 7, "w_toggle", 1, 0, 3, 60],
    ["track 6 made an audio track", 6, "w_tracktype", 5, 3],
    ["an audio track armed: refused", 8, "w_arm", 5, 1],
    ["REC_CLIP into an empty slot", 9, "w_recclip", 1, 4],
    ["a note onto the clip being recorded into", 10, "w_toggle", 1, 4, 2, 60],
    ["an id at the counter's top", 0xffffffff, "w_mute", 2, 1],
  ];
  const seen = cases.map(([what, id, f, ...a]) => ({ what, id, ...post(id, f, ...a) }));
  const one = seen.every((q) => q.answers.length === 1 && q.answers[0].id === q.id && q.seq === q.id);
  const [put, , bad, rc, busy, top] = seen.map((q) => q.answers[0] || {});
  ok("the audio thread answers every command once, by its id (the record's seq, given back by the engine)", one && put.ok && put.code === 0 && rc.ok && top.ok && !bad.ok && bad.code === 1 && bad.words.length > 0,
    seen.map((q) => q.what + ": " + q.answers.length + " answer(s), id " + (q.answers[0] || {}).id + " of " + q.id + ", seq " + q.seq + (q.answers[0] && !q.answers[0].ok ? ", refused " + q.answers[0].code + " \"" + q.answers[0].words + "\"" : "")).join("; "));
  ok("REC_BUSY's answer has code 2, with its words", !busy.ok && busy.code === 2 && /being recorded/.test(busy.words), "code " + busy.code + ", \"" + busy.words + "\"");
  { // what a note's shape does on the track in view, told by the engine with what moves (809)
    const at = (t) => { got.length = 0; w.port.onmessage({ data: { sel: { t, c: 0 } } }); for (let i = 0; i < 60; i++) w.process([], [[new Float32Array(128), new Float32Array(128)]], {}); return shapeHere(got.filter((q) => q.state).pop()); };
    const why = w.str(w.x.w_trignames()).split("\n")[2].split("|").map((q) => q.split(":")), say = (h) => [h.has, why[h.why][0], h.press].join();
    const seenAs = [];
    for (const [, f, ...a] of [["SUB", "w_tracktype", 3, 0, 1], ["a MIDI effect", "w_mfx", 3, 1, -1, 2], ["none", "w_mfx", 3, 0, 0], ["PLUCK", "w_engine", 3, 2, 0], ["BAD RECEPTION", "w_engine", 3, 13, 0], ["a kit", "w_tracktype", 3, 2]]) { post(1, f, ...a); seenAs.push(say(at(3))); }
    post(1, "w_tracktype", 4, 0, 1); post(1, "w_toggle", 4, 0, 0, 60); const before = say(at(4)); post(1, "w_noteshape", 4, 0, 0, 60, 7, 50); seenAs.push(before + ">" + say(at(4)));
    const want = "2,,3 2,MIDI FX,3 2,,3 2,STRUCK SOUND,3 1,ONE BEND,1 0,,0 2,,3>2,,2";
    ok("a page's own engine says what a note's shape does on the track in view: bend and pressure, why TO NEXT strikes, what hears pressure", seenAs.join(" ") === want, seenAs.join(" "));
    ok("one note's reason: the track's, or TOO FAR past 48 semitones, in the engine's words", noteWhy({ why: 1 }, 0, 100) === 1 && noteWhy({ why: 0 }, 20, 68) === 0 && noteWhy({ why: 0 }, 69, 20) === TOO_FAR && why[TOO_FAR].join() === "TOO FAR,it is more than 48 semitones away" && why.length === TOO_FAR + 1, why.map((q) => q[0]).join());
  }
  got.length = 0; w.port.onmessage({ data: { want: "snapshot" } });
  const snap = got.find((q) => q.snapshot);
  ok("a snapshot from the audio thread carries the project's epoch and its revision", !!snap && snap.epoch >= 1 && snap.rev === w.x.w_rev() >>> 0, snap ? "epoch " + snap.epoch + ", rev " + snap.rev : "none");
}
{ // js/remote.js over a socket stood in for: message 142 and 130 read at the spec's offsets; a host of another protocol is sent nothing and every
  // command is answered with code 4 and the approved words; commands sent and not answered when the link closes are answered with code 4
  const { RemotePort, PROTO } = await import("./js/remote.js");
  const socks = [];
  globalThis.WebSocket = class { constructor(url) { this.url = url; this.readyState = 1; this.sent = []; socks.push(this); } send(b) { this.sent.push(b); } close() {} };
  const realTimeout = globalThis.setTimeout; globalThis.setTimeout = () => 0;      // (no reconnecting in a test)
  const hello = (proto) => { const j = new TextEncoder().encode(JSON.stringify({ feverdream: 1, proto, host: "desk", run: 1, epoch: 7, cmds: "1|NOTE_TOGGLE\n2|MUTE" })); const b = new Uint8Array(1 + j.length); b[0] = 129; b.set(j, 1); return b; };
  const cmd = (id) => ({ id, name: "MUTE", k: { t: 0, c: -1, dv: -1, pad: -1, a: 1, b: 0, d: 0, v: 0 }, flags: 1 });
  // a host of this protocol
  const P = new RemotePort("ws://x/ws"), got = []; P.onmessage = ({ data }) => got.push(data);
  P.got(hello(PROTO));
  P.postMessage(cmd(41)); P.postMessage(cmd(42));
  const sentSeq = socks[0].sent.filter((b) => b[0] === 1).map((b) => new DataView(b.buffer, b.byteOffset).getUint32(5, true));
  const a142 = new Uint8Array(1 + 14 + 5), v = new DataView(a142.buffer); a142[0] = 142; v.setUint32(1, 41, true); v.setUint16(5, 2, true); v.setInt32(7, -1, true); v.setUint32(11, 99, true); a142.set(new TextEncoder().encode("busy!"), 15);
  P.got(a142);
  const s130 = new Uint8Array(1 + 8 + 2), w = new DataView(s130.buffer); s130[0] = 130; w.setUint32(1, 99, true); w.setUint32(5, 8, true); s130.set([123, 125], 9);
  P.got(s130);
  const ans = got.filter((q) => q.answer).map((q) => q.answer), snap = got.find((q) => q.snapshot), up = got.find((q) => q.link === "up");
  {   // out of reach: a project opened, forgotten, the Move left, a save, are answered and not kept to be done once it is found again (docs/M0-AUDIT.md 599)
    const Q = new RemotePort("ws://y/ws"), gq = [], sock = () => socks[socks.length - 1]; Q.onmessage = ({ data }) => gq.push(data); Q.got(hello(PROTO)); const s1 = sock(); s1.readyState = 3; s1.onclose(); gq.length = 0;
    Q.postMessage({ projDo: { what: 4, name: "SONG" } }); Q.postMessage({ save: "file" }); const told = gq.filter((q) => q.answer && !q.answer.ok && q.answer.words).length;
    Q.open(); Q.got(hello(PROTO)); const kinds = sock().sent.map((b) => b[0]);
    ok("while the engine is out of reach a project's order and a save are refused in words, and not done when it is found again", told === 2 && !kinds.includes(10) && !kinds.includes(4), told + " told; sent once found: " + kinds.join(" "));
  }
  ok("remote.js: the page's ids go out as seq; 142 is read as seq, code, result, rev, words; 130 as revision, epoch, text; the hello's epoch is passed on",
    PROTO === 4 && sentSeq.join() === "41,42" && ans.length === 1 && ans[0].id === 41 && ans[0].code === 2 && !ans[0].ok && ans[0].result === -1 && ans[0].rev === 99 && ans[0].words === "busy!"
      && !!snap && snap.epoch === 8 && snap.rev === 99 && new TextDecoder().decode(snap.snapshot) === "{}" && !!up && up.epoch === 7, JSON.stringify({ sentSeq, ans, snap: snap && { epoch: snap.epoch, rev: snap.rev } }));
  got.length = 0; socks[0].onclose();
  const closed = got.filter((q) => q.answer).map((q) => q.answer);
  ok("remote.js: a command sent and never answered is answered with code 4 when the link closes; one already answered is not answered again",
    closed.length === 1 && closed[0].id === 42 && closed[0].code === 4 && closed[0].words === "The engine is not connected. Nothing was changed" && got.some((q) => q.link === "lost"), JSON.stringify(closed));
  got.length = 0; P.postMessage(cmd(43));
  const down = got.filter((q) => q.answer).map((q) => q.answer);
  ok("remote.js: a command while the link is down is answered at once, code 4, the same words", down.length === 1 && down[0].id === 43 && down[0].code === 4 && /not connected/.test(down[0].words), JSON.stringify(down));
  // a host of another protocol
  const Q = new RemotePort("ws://x/ws"), got2 = []; Q.onmessage = ({ data }) => got2.push(data);
  const sq = socks[socks.length - 1];
  Q.postMessage(cmd(7));                                // asked before the hello: waits, then is answered, not sent
  Q.got(hello(PROTO - 1));
  Q.postMessage(cmd(8)); Q.postMessage({ sel: { t: 1, c: 0 } }); Q.postMessage({ want: "snapshot" });
  const old = got2.filter((q) => q.answer).map((q) => q.answer);
  ok("remote.js: a host of another protocol is sent nothing; the page is told (link old) and every command is answered with code 4 and the approved words",
    sq.sent.length === 0 && got2.some((q) => q.link === "old") && !got2.some((q) => q.link === "up") && old.length === 2 && old.map((q) => q.id).join() === "7,8"
      && old.every((q) => q.code === 4 && q.words === "This page is older than the engine it found. Reload the page"), "sent " + sq.sent.length + "; " + JSON.stringify(old));
  globalThis.setTimeout = realTimeout;
}
// ---------------------------------------------------------------- the page's copy of the recording rule (docs/REFACTOR-SPEC.md 2.7, docs/M0-AUDIT.md 503)
{ // cmds.js' busyClip, which keeps the page from sending an edit of a clip being recorded into, against the engine's own rule
  // (core/rec_rule.c, w_rec_rule: 0 allow, 1 refuse, 2 nothing to do, 3 end first), with a REC_CLIP recording running: every
  // command of cmd.def, with the fields that matter. busyClip is the copy: where they differ, it follows the engine
  const x = engine();
  x.w_new(); x.w_play(1);
  const T = 1, RC = 5;
  x.w_recclip(T, RC); x.play(20);
  const ops = opsFrom(x.str(x.w_cmds()));
  const cls = {};                                       // each command's recording class, as cmd.def declares it
  for (const m of readFileSync(join(dirname(fileURLToPath(import.meta.url)), "../core/cmd.def"), "latin1").matchAll(/^FD_CMD\((\w+),\s*\d+,\s*\w+,\s*(RC_\w+),/gm)) cls[m[1]] = m[2];
  const rule = (name, k) => { pack(new DataView(x.memory.buffer), x.w_cmdbuf(), ops[name], 1, 0, k); return x.w_rec_rule(); };
  const K = (o) => ({ t: T, c: RC, dv: -1, pad: -1, a: 0, b: -1, d: 0, v: 0, ...o });
  const M = x.model(), clip = M.tracks[T].clips.find((q) => q.i === RC) || {};
  const copyOf = (k) => { const i = !(k.t >= 0 && k.t < 8) ? -1 : k.c >= 0 && k.c < 16 ? k.c : M.tracks[k.t].clip | 0; return i >= 0 ? { ...clipOf(M, k.t, i), i } : null; };     // (as main.js' send1 gives it)
  const cases = (name) => {
    const o = [K({}), K({ c: 3 }), K({ t: 2 })];
    if (name === "LANE_SET") for (const b of [0, 1, 2, 3, 4, 5]) o.push(K({ b }));
    if (name === "CAPTURE") for (const a of [0, 1, 2]) o.push(K({ a }));
    if (name === "PARAM_SET") {
      for (const step of [0, 7, 255]) o.push(K({ dv: 2, a: 1, b: step, lock: true }), K({ dv: 3, a: 0, b: step, lock: true }), K({ c: 3, dv: 2, a: 1, b: step, lock: true }));
      o.push(K({ dv: 2, a: 1 }), K({ dv: 2, a: 1, b: -2 }), K({ dv: 1, a: 2 }));
      const now = { 8: clip.speed, 9: clip.feel, 10: clip.len, 11: clip.dir };
      for (const a of [8, 9, 10, 11])                   // the clip's own SPEED .. DIRECTION: changed, as it is, out of range; no session clip named (the chosen one); another clip
        o.push(K({ dv: 1, a, v: a === 10 ? now[a] + 16 : (now[a] + 1) % 2 }), K({ dv: 1, a, v: now[a] }), K({ dv: 1, a, v: 999 }), K({ dv: 1, a, v: -5 }),
          K({ dv: 1, a, c: -1, v: a === 10 ? now[a] + 16 : (now[a] + 1) % 2 }), K({ dv: 1, a, c: -1, v: now[a] }), K({ dv: 1, a, c: 20, v: now[a] + 1 }), K({ dv: 1, a, c: 3, v: 2 }));
    }
    if (name === "CLIP_LEN") o.push(K({ a: clip.len + 16 }), K({ a: clip.len }), K({ a: 0 }), K({ a: 999 }));     // a shape changed, as it is, and out of range
    if (name === "CLIP_SPAN") o.push(K({ a: -1, b: clip.len + 16, d: -1 }), K({ a: -1, b: -1, d: -1 }), K({ a: clip.la, b: clip.len, d: clip.pages }), K({ a: 1, b: -1, d: -1 }),
      K({ a: -1, b: -1, d: 1 }), K({ a: -1, b: -1, d: clip.pages + 2 }), K({ a: 99, b: 999, d: 99 }));
    return o;
  };
  const off = [], cnt = {};
  for (const name of Object.keys(ops)) {
    const c0 = cls[name];
    if (!c0) { off.push(name + ": no class in cmd.def"); continue; }
    if (c0 === "RC_MOVE" || c0 === "RC_COPY" || c0 === "RC_PUT") continue;     // (the clip commands: refused by the engine with its words, the page's own guards apart: D1)
    for (const k of cases(name)) {
      const e = rule(name, k), bc = busyClip(name, k, copyOf(k)), p = bc >= 0 && k.t === T && bc === RC;
      cnt[e] = (cnt[e] || 0) + 1;
      if (p !== (e === 1)) off.push(name + " " + JSON.stringify(k) + ": engine " + e + ", page " + (p ? "refuses" : "sends"));
    }
  }
  ok("busyClip agrees with the engine's rule (w_rec_rule) for every command and the fields that matter, a REC_CLIP recording running",
    !off.length && Object.keys(ops).length > 100 && cnt[1] > 20 && cnt[2] > 5, off.length ? off.join("; ") : JSON.stringify(cnt) + " (answers: count)");
  // a move, a copy and a paste onto the slot being recorded into are the engine's to refuse (busyClip leaves them): code 2, the engine's words
  x.w_toggle(T, 0, 0, 60); x.w_cliphold(T, 0);
  const d0 = x.text(), mv = (x.w_clipmove(T, 0, T, RC), x.last), cp = (x.w_clipcopy(T, 0, T, RC), x.last), pt = (x.w_clipput(T, RC), x.last);
  ok("a move, a copy and a paste onto the slot being recorded into are refused by the engine with code 2 and its words, nothing changed",
    [mv, cp, pt].every((r) => !r.ok && r.code === 2 && r.err.length > 0) && x.text() === d0, JSON.stringify([mv, cp, pt].map((r) => [r.ok, r.code, r.err])));
}
{ // a radio's needle moved by a hand in the middle of a kept sound's long hit, in a half bar that has no hit of its own: a division by zero, which stops WebAssembly for good (808)
  const x = engine(), v = (id, q) => x.w_set(7, 2, id, q), L = new Float32Array(44100 * 3);
  for (let i = 0; i < L.length; i++) L[i] = 0.5 * Math.sin(i * 0.06) * Math.min(1, i / 400);
  x.w_new(); x.w_play(0); x.w_engine(7, 13, 0);         // BAD RECEPTION on the last track, one long sound on its station 2
  for (let i = 0; i < 16; i++) x.w_toggle(0, 0, i, 50 + i);
  x.w_mute(0, 1); x.w_sample(7, 1, L, "LONG");
  for (const [id, q] of [[4, 0], [5, 0], [3, 0], [2, 1], [1, 0.35], [8, 1], [9, 2], [10, 1]]) v(id, q);     // no drift, fade or lock; all of it borrowed, NOTES, a cell an eighth
  const sound = x.last.ok; let i = 0, stopped = "";
  x.w_launch(0, 0); x.w_play(1);
  try { for (; i < 300; i++) { v(0, ((i * 37) % 100) / 99); x.play(11 + (i % 7)); } } catch (e) { stopped = e.message; }
  ok("a radio's needle moved in the middle of a kept sound's long hit never stops the engine", sound && !stopped, stopped ? stopped + " after " + i + " moves" : i + " moves");
}
{ // both together: a radio's picture takes a chord that is only glided to for no hit (808, 809). As the page reads it, the clock standing and running
  const x = engine(), see = () => { const q = x.w_fxview(7, RX_SLOT, 0), n = new Float32Array(x.memory.buffer, q, 1)[0], V = rxRead(new Float32Array(x.memory.buffer, q + 4, n)); return V.plan.map((p, i) => (p.r === 1 && !p.lost && p.hit ? i + (p.hit < 0 ? "-" : "") : "")).filter((q2) => q2 !== "").join(); };
  x.w_new(); x.w_play(0); x.w_engine(1, 0, 0); x.w_engine(7, 13, 0);
  for (const [s, p] of [[0, 60], [4, 62], [8, 64], [12, 65]]) x.w_noteput(1, 0, s, p, 100, 96);
  for (const [id, q] of [[4, 0], [5, 0], [3, 0], [2, 1], [1, 1], [0, 1 / 7]]) x.w_set(7, 2, id, q);        // no drift and no fade; the whole reach, the needle on station 2
  x.w_launch(1, 0); const struck = see(); x.w_noteshape(1, 0, 0, 60, SHAPE.NEXT, 1); x.w_noteshape(1, 0, 8, 64, SHAPE.NEXT, 1); const stands = see();
  x.w_play(1); x.play(400); const runs = see();
  ok("a radio's picture shows no hit where a note only glides to the next chord, and one where it is struck", struck === "0,4,8,12" && stands === "0,8" && runs === "0,8", [struck, stands, runs].join(" | "));
}
{ // note bends (docs/M0-AUDIT.md 809): what the page draws of a shape, against the approved mock-up's own sums, which tools/shapetest.c holds the engine to; and the steps' clipboard
  const win = {}; new Function("window", readFileSync(join(dirname(fileURLToPath(import.meta.url)), "../docs/mockups/note-bends/model.js"), "utf8"))(win);
  const M = win.Clip; let seed = 809; const rnd = (n) => { seed = (seed * 1103515245 + 12345) & 0x7fffffff; return (seed >> 8) % n; };
  let line = 0, way = 0, worst = 0, count = 0;
  for (let k = 0; k < 600; k++) {
    // a clip of a few chords of one to five notes, on sixteen steps, the same in both
    const steps = [...new Set(Array.from({ length: 1 + rnd(5) }, () => rnd(16)))], list = steps.flatMap((s) => [...new Set(Array.from({ length: 1 + rnd(5) }, () => 40 + rnd(30)))].map((p) => ({ s, p, v: [rnd(481) / 10 - 24, 5 + rnd(96), 5 + rnd(96), rnd(481) / 10 - 24, rnd(2), rnd(201) - 100, rnd(101), rnd(101)] })));
    M.S.notes = list.map((n, id) => ({ id, s: n.s, pitch: n.p, len: 4, a: n.v[0], i: n.v[1] / 100, o: n.v[2] / 100, b: n.v[3], next: !!n.v[4], c: n.v[5] / 100, p: n.v[6] / 100, q: n.v[7] / 100 }));
    const q = { la: 0, lo: 0, len: 16, dir: 0, feel: 0, notes: list.map((n) => [n.s, 0, n.p, 100, 96, 100, 0, 1, ...n.v]) };
    for (const n of M.S.notes) {
      const go = glideOf(q, n.s), to = M.target(n), v = shapeOf(q.notes[n.id]), end = v[SHAPE.NEXT] ? go.map.get(n.pitch) - n.pitch : v[SHAPE.END]; count++;
      if (!go || go.map.get(n.pitch) !== to.pitch || go.gap !== M.gap(n.s) || go.span !== go.gap) way++;
      for (let x = 0; x <= 20; x++) for (const come of [false, true]) { const d = Math.max(Math.abs(shapeBend(v, x / 20, end, come) - M.bendAt(n, x / 20, come)), Math.abs(shapePress(v, x / 20) - M.pressAt(n, x / 20))); worst = Math.max(worst, d); if (!(d < 1e-9)) line++; }
    }
  }
  ok("a shape's line, its pressure and the note of the next chord it goes to are the mock-up's: 600 clips of chance", count > 3000 && !line && !way, count + " notes; lines apart: " + line + " (by " + worst + "), ways apart: " + way);
  const nt = (s, p = 60, m = 0) => [s, m, p, 100, 24], cl = (o, ...n) => ({ la: 0, lo: 0, len: 16, dir: 0, feel: 0, notes: n, ...o }), nx = (q, s) => { const r = nextChord(q, s); return r ? r.to + "/" + r.gap + "/" + r.span : "none"; };
  const next = [nx(cl({}, nt(2), nt(6)), 2), nx(cl({}, nt(2), nt(6)), 6), nx(cl({}, nt(5)), 5), nx(cl({ dir: 1 }, nt(2), nt(6)), 2), nx(cl({ dir: 1 }, nt(2), nt(6)), 6), nx(cl({ feel: 1 }, nt(2), nt(4)), 2), nx(cl({ feel: 1 }, nt(2), nt(3), nt(5)), 2), nx(cl({ la: 1, lo: 4, len: 8 }, nt(20), nt(26), nt(28)), 26), nx(cl({ la: 1, lo: 4, len: 8 }, nt(20), nt(28)), 28)].join(" ");
  ok("the next chord: along the clip, round the loop, the one chord to itself, backwards in REVERSE, over the steps a triplet has not, and inside a loop alone", next === "6/4/4 2/12/12 5/16/16 6/12/12 2/4/4 4/1/2 5/2/3 20/2/2 none", next);
  const q3 = cl({}, nt(0, 60), nt(0, 64), nt(0, 67), nt(4, 62, -5), nt(4, 71, 7)), g3 = glideOf(q3, 0);
  ok("three notes to a chord of two, none crossing, each with how far off its step the other starts", [...g3.map].join(" ") === "60,62 64,62 67,71" && [...g3.late].join(" ") === "60,-5 64,-5 67,7" && pairsOf([60], [55, 61, 70]).join() === "1" && pairsOf([], [60]).length === 0, [...g3.map].join(" ") + "; " + [...g3.late].join(" "));
  ok("what a shape changes in what is heard: not IN, OUT or CURVE alone", !heardShape(SHAPE_PLAIN) && !heardShape([0, 50, 60, 0, 0, 30, 0, 0]) && [0, 3, 4, 6, 7].every((d) => heardShape(SHAPE_PLAIN.map((v, i) => (i === d ? 1 : v)))));
  // the page's copy after a change: the way is worked out anew
  const y = engine(); y.w_new(); y.byId = true; const Q = () => clipOf(y.model(), 1, 0), run = (l) => { for (const m of l) y[m[0]](...m.slice(1)); };
  y.w_noteput(1, 0, 0, 60, 100, 24); y.w_noteput(1, 0, 4, 64, 100, 24); const w1 = glideOf(Q(), 0).map.get(60); y.w_notemove(1, 0, 4, 64, 4 * 24, 67); const w2 = glideOf(Q(), 0).map.get(60);
  ok("the next chord changed: the way goes to where it is now", w1 === 64 && w2 === 67, w1 + ", then " + w2);
  // a step copied and pasted keeps each note's own shape; a note without one stays plain, also where new notes of the track have a shape
  y.w_noteput(1, 0, 0, 63, 90, 48); y.w_noteedit(1, 0, 0, 63, 3, 7); y.w_noteshape(1, 0, 0, 63, SHAPE.START, -2.5); y.w_noteshape(1, 0, 0, 63, SHAPE.PRESS1, 80); y.w_shapedef(1, SHAPE.END, 5);
  const of = (s, p) => Q().notes.find((n) => n[0] === s && n[2] === p) || [], cb = stepsTake(Q(), [0]); run(stepsPut(cb, 1, 0, 8, 16, true));
  ok("a step copied and pasted: each note with its own shape, its offset, its length and its velocity, a plain one plain", of(8, 63).slice(1).join() === of(0, 63).slice(1).join() && shapeOf(of(8, 63)).join() === "-2.5,25,40,0,0,0,0,80" && !shaped(of(8, 60)) && of(8, 60)[3] === 100, JSON.stringify(of(8, 63)) + " " + JSON.stringify(of(8, 60)));
  ok("for a host from before 809 no command it does not know", stepsPut(cb, 1, 0, 8, 16, true, null, -1, false).map((m) => m[0]).join() === "w_stepclear,w_noteput,w_noteput,w_noteedit," + "w_trig,".repeat(7).slice(0, -1), stepsPut(cb, 1, 0, 8, 16, true, null, -1, false).map((m) => m[0]).join());
  const kit = stepsPut(cb, 0, 1, 8, 16, true); run(kit); const kn = clipOf(y.model(), 0, 1).notes.filter((n) => n[0] === 8);
  ok("onto a kit's step they are plain", kn.length === 2 && kn.every((n) => !shaped(n)), JSON.stringify(kn));
}
{ // sixteen clips a track and sixteen scenes, named (docs/M0-AUDIT.md 813): the page's lists had the first eight, so slots 9 to 16 were called CLIP 9 and their box opened empty
  const x = engine(); x.w_new(); for (let c = 0; c < 16; c++) { x.w_noteput(1, c, 0, 60, 100, 24); x.w_clipname(1, c, "C" + (c + 1)); x.w_scenename(c, "S" + (c + 1)); }
  const L = x.view(0, 0).cnames.split("\n").map((l) => l.split("|")), want = (k) => Array.from({ length: 16 }, (_, i) => k + (i + 1)).join();
  ok("813: sixteen clips' names and sixteen scenes' in the page's lists", L[1].slice(0, 16).join() === want("C") && L[8].slice(0, 16).join() === want("S"), L[1].join(" ") + " / " + L[8].join(" "));
}
{ // what the engine refuses says so in its answer, with the words the page says, and leaves no step of undo (813): a fifth effect, a seventh function, one item too many
  const x = engine(); x.w_new(); x.w_tracktype(1, 0, 1); x.w_noteput(1, 0, 0, 60, 100, 24); x.w_noteput(2, 0, 0, 60, 100, 24); for (let i = 0; i < 4; i++) x.w_insadd(1, -1, 1 + i); for (let i = 0; i < 6; i++) x.w_fn(1, 0, 0, 0, 4);
  x.w_arrlay(1, 0, 64, 0, 0); for (let i = 1; i < 64; i++) x.w_arrlay(1, 64 + 32 * i, 16, 0, 0); x.w_arrlay(2, 80, 16, 0, 0);
  const t0 = x.text(), rows = [["w_insadd", 1, -1, 2], ["w_fn", 1, 0, 0, 0, 4], ["w_arredit", 1, 0, 3, 32], ["w_arredit", 1, 96, 4, 0], ["w_arrlay", 1, 64, 16, 0, 0], ["w_arrlay", 1, 64, 16, 0, 0, 2], ["w_arredit", 2, 80, 8, 64, 1]];
  const said = rows.map(([f, ...a]) => { x[f](...a); return (x.last.ok ? "DONE" : x.last.err) + (x.text() === t0 ? "" : " (CHANGED)"); }), FULL = "No room on the timeline: a track has 64 items";
  ok("813: a fifth effect, a seventh function, and a split, a copy, a paste and a move that make a 65th item: refused with their words, nothing changed", said.join("|") === ["That track has four effects, which is all it holds", "That clip has six functions, which is all it holds", FULL, FULL, FULL, FULL, FULL].join("|"), said.join(" | "));
}
{ // the page's own rules, from its text: the name's box, the arrows, the words after the answer, and why a row was not recorded (813)
  const src = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8"), take = (re) => (re.exec(src) || [""])[0], fn = (n) => take(new RegExp("\\nfunction " + n + "\\([^\\n]*\\) \\{[^\\n]*(\\}[^\\n}]*\\n|\\n[\\s\\S]*?\\n\\})"));
  // the box, on a project whose lists were read a while ago: slot 9, a timeline's own clip (slot 17 on), an empty slot, a scene; shut unchanged, changed, emptied
  const box = (what, type, list) => { const sent = [], said = [], nameIn = { style: {}, value: "", maxLength: 0, focus() {}, select() {} }, clips = { 8: "NINE", 16: "MINE" };
    new Function("nameIn", "cv", "FW", "BWID", "innerWidth", "innerHeight", "tidy", "clipOf", "names", "cnames", "snames", "send", "say", "saveKit", "saveChain", "savePreset", "let edit = null; const model = {};" + fn("rename") + fn("renameEnd") + "; return (w, typed) => { rename(1, 0, 0, w); const had = nameIn.value; if (typed !== undefined) nameIn.value = typed; renameEnd(true); return had; };")(nameIn, { getBoundingClientRect: () => ({ width: 800, left: 0, top: 0 }), focus() {} }, 800, 0, 1600, 1000, (q) => q || "", (m, t, c) => ({ name: clips[c] || "" }), ["KIT", "BASS"], list || [[], []], Array.from({ length: 16 }, (_, i) => (i === 11 ? "TWELVE" : "")), (...a) => sent.push(a), (w) => said.push(w), 0, 0, 0)(what.save ? { ...what, ask: (n) => sent.push(["asked", n]) } : what, type);
    return { had: nameIn.value, sent: sent.map((q) => q.join(":")).join(), said: said.join() }; };
  const q9 = box({ clip: 8 }), q17 = box({ clip: 16 }), q5 = box({ clip: 4 }), s12 = box({ scene: 11 }), st = box({ save: "sclip", def: "LIFT" });
  ok("813: the name's box opens on the clip's own name, slot 9's and a timeline's own clip's too, and shut unchanged sends nothing, a return's clip's neither", q9.had === "NINE" && q17.had === "MINE" && q5.had === "" && s12.had === "TWELVE" && st.had === "LIFT" && [q9, q17, q5, s12, st].every((q) => !q.sent && !q.said), JSON.stringify([q9, q17, q5, s12, st]));
  const c9 = box({ clip: 8 }, "NEW"), c17 = box({ clip: 16 }, "YOURS"), e9 = box({ clip: 8 }, ""), n5 = box({ clip: 4 }, "FIVE");
  ok("813: .. a name typed there is sent for its slot, and one emptied is taken off", c9.sent === "w_clipname:1:8:NEW" && c9.said === "CLIP 9 OF BASS IS NOW NEW" && c17.sent === "w_clipname:1:16:YOURS" && c17.said === "OWN CLIP OF BASS IS NOW YOURS" && e9.sent === "w_clipname:1:8:" && n5.sent === "w_clipname:1:4:FIVE", JSON.stringify([c9, c17, e9, n5]));
  // a return's clip, renamed, is told as a track's is; and a clip said by its number is CLIP n only while it is one of the session's: a timeline's own (17 on) is its name or OWN CLIP
  const named = (c, typed) => { const said = [], sent = []; let ask; new Function("rename", "arrange", "rowShown", "spotAt", "sclipOf", "send", "say", "trackName", "shownT", "shownC", "t", "c", fn("nameClip") + "; nameClip(t, c);")((...a) => { ask = a[a.length - 1].ask; }, true, () => false, () => [0, 0], () => ({ name: "" }), (...a) => sent.push(a.join(":")), (w) => said.push(w), () => "RETURN A", 0, 0, -1, c); ask(typed); return sent.join() + " " + said.join(); };
  ok("813: .. a return's clip, renamed, says so, as a track's does", named(0, "SWELL") === "w_clipname:-1:0:SWELL CLIP 1 OF RETURN A IS NOW SWELL" && named(16, "SWELL") === "w_clipname:-1:16:SWELL OWN CLIP OF RETURN A IS NOW SWELL" && named(0, "") === "w_clipname:-1:0: THE CLIP HAS NO NAME", [named(0, "SWELL"), named(16, "SWELL"), named(0, "")].join(" | "));
  const word = new Function("model", "clipOf", "sclipOf", "slotName", take(/\nconst sclipName = [^\n]*/) + take(/\nconst clipName = [^\n]*/) + take(/\nconst clipWord = [^\n]*/) + "; return (t, c, w) => clipWord(t, c, w);")({}, (m, t, c) => ({ name: c === 17 ? "MINE" : c === 18 ? "CLIP 4" : "" }), (s, c) => ({ name: c === 17 ? "SWELL" : "" }), () => "NINE");
  const said16 = src.slice(0, src.indexOf("window.fdSelfTest = {")) + src.slice(src.indexOf("\n// ----", src.indexOf("names813:"))), byNo = said16.split("\n").filter((l) => /clip " \+ \((sel\.c|pc|T\.clip|q\.c|c) \+ 1\)/i.test(l) && !/c < 16 \?|slotName\(t, c\) \|\||NOTHING WAS PLAYED|NEVER BEGAN|"RECORDING " \+ recWords/.test(l));
  ok("813: .. and a timeline's own clip is nowhere CLIP 17", [word(1, 8), word(1, 8, "clip "), word(1, 16), word(1, 17), word(1, 18), word(-1, 3), word(-1, 16), word(-1, 17)].join() === "CLIP 9,clip 9,OWN CLIP,MINE,OWN CLIP,CLIP 4,OWN CLIP,SWELL" && !byNo.length, byNo.length + " by their number: " + byNo.map((l) => l.trim().slice(0, 90)).join(" | "));
  // what is done to a slot, asked with a timeline's own clip chosen, which has none: said so, nothing sent, and nowhere SLOT 17; and the session opened with one chosen has a slot chosen (815)
  const noSlotOf = take(/\nconst noSlot = [^\n]*/), slot = (f, t) => { const said = [], sent = []; new Function("say", "send", "trackName", "clipWord", "tr", "madeOf", "clipboard", "recSlot", "t", noSlotOf + fn(f) + "; " + f + "(t, 16);")((w) => said.push(w), (...a) => sent.push(a), (t) => (t < 0 ? "RETURN A" : "BASS"), () => "OWN CLIP", () => ({ used: 0, clip: 16 }), () => 0, { kind: "clip", t, c: 0 }, () => false, t); return said.join() + sent.join(); };
  const slots = ["copyClip", "cutClip", "deleteClip", "pasteClip"].flatMap((f) => [slot(f, 1), slot(f, -1)]), enter = src.slice(src.indexOf('if (e.key === "Enter" && !arrange && !menu && focusKind === "clip"'), src.indexOf('if (e.key === "Tab")'));
  ok("815: copy, cut, delete and paste with a timeline's own clip chosen say that it is in no slot, and Enter asks too", slots.every((w, i) => w === "OWN CLIP OF " + (i % 2 ? "RETURN A" : "BASS") + " IS ON THE TIMELINE, IN NO SLOT. CHOOSE A SLOT, OR WORK ON IT IN ARRANGE.") && (enter.match(/if \(noSlot\(/g) || []).length === 2, slots.join(" | "));
  // .. and it stays chosen when ARRANGE is left, for the tabs that show it: NOTES went on with the session's clip, and a note put in there went into that one (815)
  const views = (f, arrange, last) => { const did = []; new Function("did", "say", "slotShown", "let arrange = " + arrange + ", mixView = false, lastFlat = '" + last + "'; const proj = {};" + take(/\nfunction tabViews\([^\n]*/) + take(/\nfunction setMix\([^\n]*/) + take(/\nfunction setArrange\([^\n]*/) + "\n" + f + "; did.push(arrange, mixView);")(did, () => {}, () => did.push("ANOTHER CHOSEN")); return did.join(); };
  const left = [views("setArrange(false)", true, ""), views("setMix()", true, ""), views("tabViews()", true, "mix"), views("tabViews()", true, "session"), views("tabViews()", false, "")];
  ok("815: a timeline's own clip stays chosen as ARRANGE is left, for the session, the mixer or a tab of the phone's", left.join("|") === "false,false|false,true|false,true|false,false|true,false", left.join("|"));
  // a MIDI key let go while a name is typed or a list is open: told all the same, or it stays down (815)
  const midiIn = (view, edit, st, vel) => { const sent = []; new Function("e", "S", "view", "edit", "sel", "fm1here", "portName", "notePlayed", "handDown", "handUp", "tr", "dropNote", "ccHeard", "send", fn("onMidi") + "; onMidi(e);")({ data: [st, 60, vel], target: 0 }, { seq: [0, 0] }, view, edit, { t: 1 }, null, () => "KEYS", () => {}, () => {}, () => {}, () => ({ type: 0 }), () => {}, () => false, (...a) => sent.push(a[2].toString(16))); return sent.join(); };
  const ups = [midiIn("main", null, 0x90, 90), midiIn("main", {}, 0x90, 90), midiIn("main", {}, 0x81, 64), midiIn("main", {}, 0x92, 0), midiIn("synths", null, 0x80, 0), midiIn("synths", null, 0xe0, 9)].join("|");
  ok("815: a MIDI key let go while a name is typed or another view is open is told to the engine", ups === "90||81|82|80|", ups);
  // two quick actions on the timeline, each choosing where its item goes: what is chosen after a refusal is what lay there last, not a place with nothing on it (813, 815)
  const picks = (...ans) => { const proj = { selArr: { t: 0, at: 0 }, arrWait: null }, w = new Function("proj", "let sentId = 0, lastPick;" + fn("arrPick") + fn("arrPickAnswer") + "; return { pick: (t, at) => { sentId++; arrPick(t, at); }, ans: arrPickAnswer };")(proj); ans.forEach((_, i) => w.pick(1, 16 * (i + 1))); ans.forEach((ok, i) => w.ans({ id: i + 1, ok })); return proj.selArr.t + ":" + proj.selArr.at; };
  const kept = [picks(false), picks(true), picks(false, false), picks(true, false), picks(false, true), picks(false, false, false), picks(true, false, false)];
  ok("815: .. two and three quick ones too, whichever are refused", kept.join() === "0:0,1:16,0:0,1:16,1:32,0:0,1:16", kept.join());
  // the arrow keys in the session: to row 16 when sixteen are shown, on a track and on a return, and no farther than the rows there are
  const from = src.indexOf('if (e.key.startsWith("Arrow") && !arrange && !menu && (focusKind === "clip" || focusKind === "track") && sxOn)'), to = src.indexOf('if (e.key === "Enter" && !arrange && !menu && focusKind === "clip"', from), body = src.slice(from, to);
  const arrows = (sxOn, ROWS, at, key, n) => { const o = { t: 1, c: at }; const press = new Function("o", "sxOn", "ROWS", "const arrange = false, menu = null, focusKind = 'clip', strip = 0, sel = o, SNAME = ['A', 'B', 'M'], sselOf = () => o.c, nStrips = () => 3; let gridFocus; const select = (t, c) => { o.t = t; o.c = c; }, selectStrip = (s, c) => { o.c = c; }, focusOn = () => {}, arrowSaid = () => {}, stripArrowSaid = () => {}, say = () => {}; return (e) => { " + body + " };")(o, sxOn, ROWS); for (let i = 0; i < n; i++) press({ key, preventDefault() {} }); return o.t + ":" + (o.c + 1); };
  const keys = [arrows(false, 16, 6, "ArrowDown", 12), arrows(true, 16, 6, "ArrowDown", 12), arrows(false, 16, 11, "ArrowUp", 1), arrows(false, 16, 11, "ArrowRight", 1), arrows(true, 16, 11, "ArrowUp", 1), arrows(false, 8, 6, "ArrowDown", 12)];
  ok("813: the arrow keys go to row 16, and leave a clip below row 8 for the one beside it", from > 0 && to > from && keys.join() === "1:16,1:16,1:11,2:12,1:11,1:8", keys.join());
  // said only once the engine has answered: refused, nothing but the engine's words
  const words = (good) => { const said = [], proj = { doneWaits: [] }; const f = new Function("proj", "say", "revAt", "let sentId = 7;" + take(/\nfunction whenDone\([^\n]*/) + take(/\nfunction sayDone\([^\n]*/) + fn("doneAnswer") + take(/\nfunction doneWatch\([^\n]*/) + "; return { sayDone, doneAnswer, doneWatch };")(proj, (w) => said.push(w), () => true); f.sayDone("IS SPLIT"); const before = said.length; f.doneAnswer({ id: 7, ok: good, rev: 1 }); f.doneWatch(); return before + ":" + said.join(); };
  let after = ""; try { after = words(true) + " " + words(false); } catch (e) { after = String(e.message); }
  const early = src.split("\n").filter((l) => /send\("w_(arredit|arrlay|arrgroup|insadd|stripfx|mfx)"[^;]*;[^\n]*[^.\w]say\([^;]*(IS SPLIT|ARE SPLIT|IS DUPLICATED|IS PASTED|ADDED |IS NOW ITS OWN CLIP)/.test(l) && !/fdSelfTest|heard\(\)/.test(l));
  ok("813: SPLIT, DUPLICATE, PASTE and ADDED are said after the engine's answer, and not at all when it refuses", after === "0:IS SPLIT 0:" && !early.length, after + (early.length ? "; said before it: " + early.length + ", " + early[0].trim().slice(0, 120) : ""));
  const why = take(/\nconst REC_LOST = \[[^\n]*\];/), list = why ? new Function(why + "; return REC_LOST;")() : [];
  ok("813: the fourth reason a take was not recorded has its words", list[3] === "A TRACK HAS 64 ITEMS." && list.length === 4, list.join(" | "));
}
// The page's hand on a value while Record is on, by the page's own text (js/main.js): what it says and sends as a value is taken hold of, turned, held still and let go, and
// what the engine makes of that. o: { t the chosen track, strip a return or the master shown, arm KNOB MOVES }
function hand(x, o = {}) {
  const src = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8"), said = [], refused = [];
  const cut = (from, to, past = false) => { const i = src.indexOf(from), j = src.indexOf(to, i); if (i < 0 || j < 0) throw new Error("the page's text has no " + from); return src.slice(i, past ? j + to.length : j) + "\n"; };
  const one = (start) => { const i = src.indexOf("\n" + start); if (i < 0) throw new Error("the page's text has no " + start); return src.slice(i, src.indexOf("\n", i + 1)) + "\n"; };
  const code = `let drag = null, handSets = false, clock = 0, S, model, lockStep = o.step === undefined ? -1 : o.step, laneHeld = null, now = 0; const SQS = o.strip === undefined ? -1 : o.strip, strip = SQS, showMaster = strip >= 0, sel = { t: o.t === undefined ? 1 : o.t, c: 0 }, ui = { arm: o.arm };
const names = ["KIT", "BASS", "KEYS", "PAD", "FIVE", "SIX", "SEVEN", "EIGHT"], ML_MAC = 2, isRadio = (t) => kind(t) === 13, isBrackish = (t) => kind(t) === 14, slotName = () => "", select = (t, c) => { sel.t = t; sel.c = c; }, performance = { now: () => clock };
const kind = (t) => { const d = find(model.tracks[t].devices, "src"); return d ? x.cat.byType.get(d.type).kind : -1; };
const instOf = (t, dv) => { const d = dv === 16 || dv === 17 ? find(model.devices, "fx", dv - 16) : dv >= 40 && dv < 52 ? find(model.devices, "sfx", dv - 40) : x.dev(t, dv); return d ? d.id : 0; };`
    + ["const SCOL = ", "const sselOf = ", "const sxT = ", "const sxDv = ", "const engT = ", "const loT = ", "const rowTl = ", "const laneOf = ", "const sxMM = ", "const arrWriting = ", "const ALH = ", "const AFOL_ALL = ", "const trackName = ", "const sclipName = ", "const clipName = ", "const clipWord = ", "function rowLanes("].map(one).join("")
    + cut("\nconst tr = ", "\n// ----") + cut("\nfunction stripSt(", "\n}\n", true) + cut("\nfunction sclipOf(", "\n}\n", true) + cut("\nconst LOCKDV = ", "\nfunction snapV(") + cut("\nfunction mixTurn(", "\nfunction mixReset(") + cut("\nfunction laneTouch(", "\n}\n", true) + one("const laneTwice = ")
    + "function send1(f, ...a) {" + cut("\n  let noRec = false;", "\n  if (!node) return;") + "go(f, a, !noRec && ui.arm !== false); }\nconst send = send1;"
    + "function letGo() {" + cut("\n  if (recTurn) { ", "\n  }\n  recWhyNone();", true) + "}\nfunction pressed(r, p) {" + cut("\n  laneTouch(r, 1);  ", "\n  drag = { r, p, v0,") + "\n  drag = { r };\n}\nfunction ended(r, cancelled) {" + one("  if (r.end) {") + "}\nfunction still() {" + cut('\n      if (drag && recTurn === "lock"', "\n      }\n", true) + "}\n"
    + `return { seen: (m, st) => { model = m; S = st; }, down: (r) => { if (r) laneTouch(r, 1); drag = {}; }, up: () => { drag = null; laneTouch(null, 0); letGo(); }, turn: (dv, p, v) => { recTake(dv, p, v); send("w_set", sel.t, dv, p.id, v); }, click: (dv, id, v) => { drag = null; send("w_set", sel.t, dv, id, v); }, twice: (r, v) => { laneTouch(r, 1); drag = null; send("w_set", sel.t, r.pdv, r.par.id, v); laneTouch(r, 0); letGo(); }, fader: mixTurn, still, press: pressed, letgo: (r) => { drag = null; ended(r, false); laneTouch(null, 0); letGo(); }, from: mixFrom, own: mixOwn, waits: (ms) => { clock = ms; mixInHand(); return [...mixHand.keys()].join(); }, other: () => { drag = {}; }, asked: (dv, p) => recCheck(dv, p), sel, ui };`;
  const see = () => { const model = x.model(); page.seen(model, { state: stateOf(new Float32Array(x.memory.buffer, x.w_state(), 212), model, x.cat), seq: model.tracks.map((k) => { const d = find(k.devices, "seq"), y = d && x.cat.byType.get(d.type); return y ? y.kind : 0; }) }); };
  const page = new Function("o", "x", "find", "clipOf", "RXP", "BKP", "say", "go", code)(o, x, find, clipOf, { ONHIT: 15 }, { ONHIT: 32 }, (w) => said.push(w), (f, a, arm) => { x.arm = arm; x[f](...a); x.arm = true; if (!x.last.ok) refused.push(x.last.err); });
  const h = { said: () => said.splice(0).join(" "), refused, sel: page.sel, ui: page.ui, play: (blocks) => { for (let b = 0; b < blocks; b += 12) { x.play(Math.min(12, blocks - b)); see(); page.still(); } } };      // (the page looks thirty times a second)
  for (const k of ["down", "up", "turn", "click", "twice", "fader", "asked", "press", "letgo", "from", "own", "waits", "other"]) h[k] = (...a) => { see(); return page[k](...a); };
  return h;
}
{ // what the page says of a knob turned with Record on is what the engine does with it (812): the page's own words (recCheck), beside the engine, for every kind of track and device,
  // with knob moves going into the clips or the lanes, the track following its arrangement or not, a session being written or not
  const rows = [], all = [];
  for (const lanes of [0, 1]) for (const own of [true, false]) for (const writing of [false, true]) for (const kind of ["synth", "radio", "kit", "audio", "tumble", "full"]) {
    const x = engine(); x.byId = true; x.w_new(); x.w_tracktype(1, { kit: 2, audio: 3 }[kind] || 0, 0); if (kind === "radio") x.w_engine(1, 13, 0); if (kind === "tumble") x.w_seqtype(1, 2);
    if (kind === "audio") x.w_cliplen(1, 0, 16); else x.w_noteput(1, 0, 0, kind === "kit" ? 36 : 60, 100, 24);
    x.w_insadd(1, -1, 1); if (kind !== "audio") { x.w_mfx(1, 0, 0, 1); x.w_mod(1, 0, 0, 1); }
    if (kind === "full") for (const i of [5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 21]) x.w_alane(1, 0, x.dev(1, 2).id, i);      // (a track with its sixteen lanes: 815)
    x.w_arrlay(1, 0, 64, 0, 0); x.w_reclanes(lanes); if (own) x.w_arrback(); x.w_arrrec(writing ? 1 : 0); x.w_play(1); if (!own) x.w_launch(1, 0); x.w_rec(1); x.play(BAR + 200);
    const T0 = x.model().tracks[1], h = hand(x);
    for (const d of T0.devices) {
      const dv = { src: kind === "kit" ? 0 : 2, pad: 2, strip: 12, ins: 4, mix: 3, mfx: 18, mod: 23 }[d.role], cat = x.cat.byType.get(d.type); if (!dv || d.at > 0 || !cat) continue;
      const ps = [...cat.par.values()], some = [ps.find((q) => q.lock), ps.find((q) => !q.lock), kind === "radio" && dv === 2 ? ps.find((q) => q.id === 15) : null, kind === "full" && dv === 2 ? ps.find((q) => q.id === 7) : null].filter(Boolean);      // (ON HIT, each step's own; a value that has a lane already)
      for (const q of some) {
        const m0 = x.model().tracks[1]; h.said(); h.down(); const got = h.asked(dv, q), said = h.said(); h.up();
        x.w_set(1, dv, q.id, q.kind === 0 ? 0.37 : Math.min(q.max, q.min + 1)); if (!x.last.ok) { all.push([kind, d.role, q.label, "refused: " + x.last.err].join(" ")); continue; }
        const m1 = x.model().tracks[1], locks = ((m1.clips[0] || {}).locks || []).length > ((m0.clips[0] || {}).locks || []).length, pts = (m) => JSON.stringify([m.alanes, m.apts]), lane = pts(m1) !== pts(m0), did = locks ? "lock" : lane ? "lane" : "";
        const words = did === "lock" ? /^RECORDING .* AS LOCKS INTO CLIP 1 OF BASS/ : did === "lane" ? /^RECORDING .* INTO ITS LANE ON THE TIMELINE OF BASS\.$/ : /IS JUST TURNED/;
        all.push(did); if (got !== did || !words.test(said)) rows.push([kind, d.role, q.label, lanes ? "lanes" : "clips", own ? "follows" : "session", writing ? "writing" : "", "the engine: " + (did || "nothing"), "the page: " + (got || "nothing") + ", " + said].join(" "));
        x.w_lockrecend(); x.play(40);
      }
    }
  }
  const n = (k) => all.filter((q) => q === k).length;
  ok("812: a knob turned with Record on is said to be recorded as locks, into its lane, or just turned, as the engine has it, under TUMBLE and on a track with its 16 lanes too", !rows.length && n("lock") > 30 && n("lane") > 30 && n("") > 60 && !all.some((q) => /refused/.test(q)), `${n("lock")} as locks, ${n("lane")} into a lane, ${n("")} just turned` + (rows.length ? "; wrong " + rows.length + ": " + rows.slice(0, 4).join(" | ") : "") + (all.find((q) => /refused/.test(q)) || ""));
  // on a phone the first words are what is seen: the value's name, and that it is only turned; and two values of one picture say each its reason once
  const x = engine(); x.byId = true; x.w_new(); x.w_tracktype(1, 3, 0); x.w_cliplen(1, 0, 16); x.w_insadd(1, -1, 1); x.w_tracktype(2, 0, 1); x.w_noteput(2, 0, 0, 60, 100, 24); x.w_mfx(2, 0, 0, 1); x.w_rec(1);
  const h = hand(x), k = hand(x, { t: 2 }), told = (g, dv, ...p) => { g.said(); g.down(); for (const q of p) g.asked(dv, q); g.up(); return g.said(); }, P = (label, lock, id = 0) => ({ label, lock, id });
  const w = [told(k, 2, P("DETUNE", 1)), told(h, 2, P("LEVEL", 0)), told(k, 2, P("FREQ", 1), P("RES", 1, 1), P("FREQ", 1), P("RES", 1, 1))]; x.w_play(1); x.play(60); w.push(told(h, 4, P("SIZE", 1)), told(k, 2, P("DETUNE", 1))); x.w_reclanes(1); x.w_arrback(); x.play(20); w.push(told(k, 18, P("RATE", 1)));
  const NP = " IS JUST TURNED: NOTHING PLAYS. PRESS PLAY TO RECORD IT.";
  ok("812: .. in words that begin with what matters, each once a drag", w.join("|") === ["DETUNE" + NP, "LEVEL IS NOT A VALUE A STEP CAN LOCK: IT IS JUST TURNED.", "FREQ" + NP + " RES" + NP, "SIZE IS JUST TURNED: AN AUDIO CLIP HAS NO STEPS.", "DETUNE IS JUST TURNED: KEYS PLAYS NO CLIP. LAUNCH ONE TO RECORD IT AS LOCKS.", "RATE IS JUST TURNED: THE TIMELINE HAS NO LANE FOR IT."].join("|"), w.join(" | "));
}
{ // the mixer's faders, the returns' and the master's knobs, KNOB MOVES off, and a click, with Record on (815): said, recorded while held, let go, and nothing written after
  const song = (lanes, own, more = () => {}) => { const x = engine(); x.byId = true; x.w_new(); for (const t of [1, 2]) { x.w_tracktype(t, 0, t === 1 ? 0 : 1); x.w_noteput(t, 0, 0, 60, 100, 24); x.w_arrlay(t, 0, 512, 0, 0); } for (const s of [0, 2]) { x.w_cliplen(8 + s, 0, 16); x.w_arrlay(8 + s, 0, 512, 0, 0); }
    x.w_reclanes(lanes); more(x); if (own) x.w_arrback(); x.w_play(1); if (!own) { x.w_launch(1, 0); x.w_launch(2, 0); for (const s of [0, 2]) x.w_sclip(s, 0, 0); } x.w_rec(1); x.play(BAR + 200); return x; };
  const row = (x, t) => { const m = x.model(), T = t < 8 ? m.tracks[t] : m.stl[t - 8] || {}, c = t < 8 ? m.tracks[t].clips[0] : ((m.sclips || [])[t - 8] || [])[0] || {}; return { pts: (T.apts || []).length / 3, lanes: (T.alanes || []).length / 4, locks: (c.locks || []).length }; };
  const mix = (x, t) => { const m = x.model(); return t < 8 ? find(m.tracks[t].devices, "mix").p[0] : t === 10 ? m.master : new Float32Array(x.memory.buffer, x.w_state(), 212)[188 + (t - 8) * 8 + 5]; };
  // a fader moved, held still for half a bar, let go: of the chosen track, of another, of a return, of the master; into the lanes, and as locks. knob: the project's own value after it
  const bad = [];
  for (const lanes of [1, 0]) for (const t of [1, 2, -1, -3]) {
    const x = song(lanes, !!lanes), h = hand(x), r = t < 0 ? 7 - t : t, who = { 1: "BASS", 2: "KEYS", "-1": "RETURN A", "-3": "MASTER" }[t], was = mix(x, r), at0 = row(x, r); h.said();
    h.down(); h.fader(t, 0, 0.3); h.play(20); h.fader(t, 0, 0.35); h.play(BAR / 2 | 0); h.up(); const w = h.said(), at1 = row(x, r); x.play(2 * BAR); const at2 = row(x, r); x.w_play(0); x.play(4);
    const begun = lanes ? "RECORDING LEVEL INTO ITS LANE ON THE TIMELINE OF " + who + "." : "RECORDING LEVEL AS LOCKS INTO CLIP 1 OF " + who + ", ON EACH STEP THAT PLAYS WHILE IT IS HELD.", ended = lanes ? "" : " RECORDED AS LOCKS IN CLIP 1 OF " + who + ", ON THE STEPS THAT PLAYED" + (t === 1 ? ": THE DIAMONDS UNDER THE STEPS" : "") + ". UNDO TAKES THEM OFF.";
    const got = lanes ? at1.pts - at0.pts >= 8 && at1.lanes === at0.lanes + 1 && !at1.locks : at1.locks >= 8 && !at1.lanes, stays = JSON.stringify(at1) === JSON.stringify(at2), knob = t < 8 && (t >= 0 || t === -3) ? Math.abs(mix(x, r) - was) < 1e-6 : true;
    if (w !== begun + ended || !got || !stays || !knob || h.refused.length) bad.push([lanes ? "lanes" : "clips", who, JSON.stringify([at0, at1, at2]), "knob " + was + " then " + mix(x, r), w, h.refused.join()].join(" "));
  }
  ok("815: a fader of the mixer moved with Record on: said, written while it is held, let go, and not a point or a lock after that", !bad.length, bad.length + " of 8 wrong" + (bad.length ? ": " + bad.slice(0, 2).join(" | ") : ""));
  { const page = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8"), vols = page.split("\n").filter((l) => /tip: "Volume " \+/.test(l)); ok("815: .. and the volume beside the scenes and on the phone is the master's fader", vols.length === 3 && vols.every((l) => /drag: \(d, v0\) => mixTurn\(sxT\(2\), 0, /.test(l)), vols.length + " sliders"); }
  // a key that is on while it is held (a MIDI effect's), a dial that goes to where it is pressed, a value that springs back as it is let go: each is the hand's from the press to the let-go
  const held = [];
  for (const lanes of [1, 0]) for (const what of ["fill", "dial", "tilt"]) {
    const x = song(lanes, !!lanes), h = hand(x), dv = what === "fill" ? 18 : 2; if (what === "fill") x.w_mfx(1, 0, 0, 14);      // (GRIII's FILL)
    const d = what === "fill" ? find(x.model().tracks[1].devices, "midi") : x.dev(1, dv), q = [...x.cat.byType.get(d.type).par.values()].find((p) => (what === "fill" ? p.label === "FILL" : p.lock && p.kind === 0)), get = () => find(x.model().tracks[1].devices, d.role).p[q.id], was = get(), set = (v) => () => { h.turn(dv, q, v); };
    const r = what === "tilt" ? { end: set(0.5) } : what === "fill" ? { start: set(1), end: set(0) } : { start: set(0.9) }; h.said();
    h.press(r); if (what === "tilt") h.turn(dv, q, 0.9); h.play(BAR / 2 | 0); h.letgo(r); const w = h.said(), at1 = row(x, 1), T = x.model().tracks[1], vals = lanes ? (T.apts || []).filter((_, i) => i % 3 === 2) : T.clips[0].locks.map((l) => l[3]); x.play(2 * BAR); const at2 = row(x, 1);
    const on = vals.filter((v) => Math.abs(v - (what === "fill" ? 1 : 0.9)) < 1e-4).length, last = lanes ? vals[vals.length - 1] : what === "fill" ? 0 : 0.5, none = lanes && what === "fill";      // (a MIDI effect's value has no lane)
    const good = none ? !vals.length && /THE TIMELINE HAS NO LANE FOR IT/.test(w) : on >= 6 && (what === "dial" || (Math.abs(last - (what === "fill" ? 0 : 0.5)) < 1e-4 && vals.some((v) => Math.abs(v - last) < 1e-4))) && /^RECORDING /.test(w) && JSON.stringify(at1) === JSON.stringify(at2);
    if (!good || Math.abs(get() - (none ? 0 : was)) > 1e-6 || h.refused.length) held.push([lanes ? "lanes" : "clips", what, JSON.stringify(at1), JSON.stringify(at2), vals.slice(0, 12).map((v) => v.toFixed(2)).join(), "knob " + was + " then " + get(), w, h.refused.join()].join(" "));
  }
  { const x = song(0, false), h = hand(x), q = [...x.cat.byType.get(x.dev(1, 2).type).par.values()].find((p) => p.lock && p.kind === 0), r = { end: () => h.turn(2, q, 0.9) }; h.press(r); h.letgo(r); x.play(BAR); if (row(x, 1).locks || Math.abs(x.dev(1, 2).p[q.id] - 0.9) > 1e-4) held.push("a press that turned nothing, whose let-go sets a value: " + JSON.stringify(row(x, 1)) + ", " + x.dev(1, 2).p[q.id]); }
  // .. but a press that chooses (a kept chord pad, a HOLD that latches) is a click: its value is set and stays, in no clip; where the lanes take a switch's click they take it too
  for (const lanes of [1, 0]) {
    const x = song(lanes, !!lanes), h = hand(x), q = [...x.cat.byType.get(x.dev(1, 2).type).par.values()].find((p) => p.lock && p.kind === 0), r = { sets: true, par: q, pdv: 2, start: () => { h.turn(2, q, 0.9); } }, was = JSON.stringify(row(x, 1)); h.said();
    const own = x.dev(1, 2).p[q.id]; h.press(r); h.play(BAR / 2 | 0); h.letgo(r); const at1 = JSON.stringify(row(x, 1)); x.play(BAR); const now = x.dev(1, 2).p[q.id], vals = (x.model().tracks[1].apts || []).filter((_, i) => i % 3 === 2);
    if (lanes ? JSON.stringify(row(x, 1)) !== at1 || row(x, 1).lanes !== 1 || Math.abs(vals[vals.length - 1] - 0.9) > 1e-4 || Math.abs(now - own) > 1e-6 : JSON.stringify(row(x, 1)) !== was || Math.abs(now - 0.9) > 1e-4) held.push((lanes ? "lanes" : "clips") + ", a press that chooses: " + was + " then " + JSON.stringify(row(x, 1)) + ", " + x.dev(1, 2).p[q.id]);
  }
  { const page = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8").split("\n"), pad = page.findIndex((l) => l.includes("start: () => { if (kept) { blobSet(slot, 0, pk)")), hold = page.findIndex((l) => l.includes('"HOLD: hold it down to catch')); if (!page[pad - 1].includes("sets: true") || !page[hold].includes("sets: !!lp && val(lp) > 0")) held.push("a chord pad or a HOLD that latches is not told as a press that chooses"); }
  ok("815: a key held, a dial pressed and a value that springs back are recorded from the press to the let-go, and the value's own comes back; a press that recorded nothing only sets", !held.length, held.slice(0, 3).join(" | "));
  // a fader under a lane or a lock: drawn where the sound has it; its words and its drag have the project's own, or a small move would make the lane's value of that moment the project's; one that is recorded goes on from what is heard
  const under = [];
  for (const lanes of [1, 0]) for (const t of [1, -1, -3]) {
    const k = t < 0 ? 7 - t : t, x = song(lanes, !!lanes, (y) => { if (lanes) y.w_arrlane(k, 0, 0, 0, 0.2); else y.w_lockput(k, 0, 0, t < 0 ? 0xFFFFFF00 - 1 - t : y.dev(1, 3).id, 0, 0.2); }), h = hand(x), own = mix(song(0, false), k); x.w_rec(0); while (Math.floor(new Float32Array(x.memory.buffer, x.w_state(), 212)[3]) % 16) x.play(1);
    x.play(2); const st = stateOf(new Float32Array(x.memory.buffer, x.w_state(), 212), x.model(), x.cat), at = st[t < 0 ? 188 + (-1 - t) * 8 + 5 : 16 + 20 + 7], off = [h.own(t, 0), h.from(t, 0, at)]; x.w_rec(1); h.down(); const on = h.from(t, 0, at); h.up();
    if (Math.abs(at - 0.2) > 1e-4 || off.some((v) => Math.abs(v - own) > 1e-4) || Math.abs(on - 0.2) > 1e-4) under.push([lanes ? "lane" : "lock", t, "drawn at", at, "own", own, "words and drag", off.join(), "recorded from", on].join(" "));
  }
  const drawn = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8").split("\n").filter((l) => /drag: \(d, v0\) => (mixTurn|lvSet)\(/.test(l)), src0 = readFileSync(join(dirname(fileURLToPath(import.meta.url)), "js/main.js"), "utf8"), from = (src0.match(/start: \(\) => mixFrom\(/g) || []).length;
  const moving = src0.split("\n").filter((l) => /T\.level|T\.pan|st\.level|st\.pan|" \+ vol\b/.test((/tip: .*?, start:/.exec(l) || [""])[0]) || /Math\.round\(T\.sends/.test(l));
  ok("815: a fader under a lane or a lock is drawn where the sound has it, and its words and a drag that is not recorded have the project's own value", !under.length && drawn.length === 9 && from === 9 && !moving.length && /start: \(\) => \(\{ v: isMix\(dv, p\) && lockStep < 0 \? mixFrom\(/.test(src0) && /p\.live \? wordsOf\(CAT, p\.q, mixOwn\(/.test(src0), under.slice(0, 3).join(" | ") + "; " + drawn.length + " faders, " + from + " begin at their own, " + moving.length + " say what moves");
  // a fader let go stands where it was put for half a second, a second and a half over a lane, whatever else is held by then
  { const x = song(1, true, (y) => y.w_arrlane(2, 0, 0, 0, 0.2)), h = hand(x); x.w_rec(0); h.down(); h.fader(1, 0, 0.3); h.fader(2, 0, 0.3); const all = h.waits(9000); h.up(); h.waits(9000); h.down(); h.fader(1, 0, 0.4); h.fader(2, 0, 0.4); h.up(); h.other(); const w = [all, h.waits(9400), h.waits(9600), h.waits(10400), h.waits(10600)].join("|");
    ok("815: a fader let go goes back to what is heard while another control is held", w === "1:0,2:0|1:0,2:0|1:0,2:0|2:0|2:0" || w === "1:0,2:0|1:0,2:0|2:0|2:0|", w); }
  // a return's effect and the master's level by their knobs, the strip shown: taken hold of at 0.8, turned to 0.2, held
  const strips = [];
  for (const lanes of [1, 0]) for (const arm of [true, false]) {
    const x = song(lanes, !!lanes), d = find(x.model().devices, "fx", 0), y = x.cat.byType.get(d.type), q = [...y.par.values()].find((p) => p.lock && p.kind === 0), dv = y.cat === "effect" ? 16 : 6 + y.kind, h = hand(x, { strip: 0, arm }), at0 = row(x, 8); h.said();
    h.down({ par: q, pdv: 16 }); h.turn(16, q, 0.2); h.play(BAR / 2 | 0); h.up(); const w = h.said(), at1 = row(x, 8), S0 = x.model().stl[0] || {}, vals = lanes ? (S0.apts || []).filter((_, i) => i % 3 === 2) : (((x.model().sclips || [])[0] || [])[0] || {}).locks.map((l) => l[3]); x.play(BAR);
    const good = !arm ? !at1.pts && !at1.locks && !w : (lanes ? at1.pts >= 7 && !at1.locks : at1.locks >= 7 && !at1.pts) && vals.every((v) => Math.abs(v - 0.2) < 1e-4) && w.startsWith("RECORDING " + q.label + (lanes ? " INTO ITS LANE ON THE TIMELINE OF RETURN A." : " AS LOCKS INTO CLIP 1 OF RETURN A, ")) && row(x, 8).pts === at1.pts;
    if (!good || h.refused.length) strips.push([lanes ? "lanes" : "clips", arm ? "" : "KNOB MOVES off", y.name, dv, q.label, JSON.stringify([at0, at1]), vals.slice(0, 4).join(), w, h.refused.join()].join(" "));
  }
  ok("815: a return's knob turned with Record on is written as it is turned, into its lane or as locks into its own clip, and not at all with KNOB MOVES off", !strips.length, strips.join(" | "));
  { const x = song(0, false, (y) => y.w_cliplen(8, 1, 16)), h = hand(x, { strip: 0 }); x.w_sclip(0, 2, 1); x.play(4); h.said(); h.down(); h.fader(-1, 0, 0.3); h.up(); ok("815: .. and a return whose chosen clip is not the one that plays says so, and the fader moves", h.said() === "LEVEL IS JUST TURNED: RETURN A PLAYS ANOTHER CLIP. CHOOSE THAT ONE TO RECORD IT AS LOCKS." && Math.abs(mix(x, 8) - 0.3) < 1e-6 && !h.refused.length, mix(x, 8) + " " + h.refused.join()); }
  // KNOB MOVES off: a track's knob under the lanes writes nothing, pressed or turned, and what the hand set stays
  { const x = song(1, true), h = hand(x, { arm: false }), q = [...x.cat.byType.get(x.dev(1, 2).type).par.values()].find((p) => p.lock && p.kind === 0); h.down({ par: q, pdv: 2 }); h.turn(2, q, 0.21); h.play(BAR); h.up(); const r = row(x, 1), v = x.dev(1, 2).p[q.id];
    ok("815: KNOB MOVES off: a knob held and turned draws nothing into its lane, and stays where it is put", !r.pts && !r.lanes && Math.abs(v - 0.21) < 1e-6 && h.said() === "", JSON.stringify(r) + ", the knob " + v); }
  // a click, a list, a double click hold nothing: the value is set, is not recorded, and is still there after the next knob is let go
  const clicks = [0, 1].map((lanes) => { const x = song(lanes, !!lanes), h = hand(x), ps = [...x.cat.byType.get(x.dev(1, 2).type).par.values()], q = ps.find((p) => p.lock && p.kind === 0), k = ps.filter((p) => p.lock && p.kind === 0)[1]; h.click(2, q.id, 0.21); const r = row(x, 1); x.play(100); h.down(); h.turn(2, k, 0.4); h.play(60); h.up(); return !r.pts && !r.locks && Math.abs(x.dev(1, 2).p[q.id] - 0.21) < 1e-6; });
  ok("815: a value set by a click with Record on is set and stays, and nothing of it is recorded", clicks.every(Boolean), clicks.join());
  // a knob pressed twice for its first value, with the lanes on: its press is a hold, so the first value goes into the lane too, and is what is heard; on a track that plays its session clips it is just set
  const twice = [true, false].map((own) => { const x = song(1, own), h = hand(x), q = [...x.cat.byType.get(x.dev(1, 2).type).par.values()].find((p) => p.lock && p.kind === 0), v0 = x.dev(1, 2).p[q.id], to = v0 > 0.5 ? 0.1 : 0.9; h.twice({ par: q, pdv: 2 }, to); x.play(200); const T = x.model().tracks[1], last = (T.apts || []).slice(-1)[0], r = row(x, 1); return own ? Math.abs(last - to) < 1e-4 && Math.abs(x.dev(1, 2).p[q.id] - v0) < 1e-6 : !r.pts && !r.locks && Math.abs(x.dev(1, 2).p[q.id] - to) < 1e-6; });
  ok("815: a knob pressed twice with the lanes on: its first value is what its lane has from there", twice.every(Boolean), twice.join());
  // a macro holds it: the page says whose it is, as at a knob, and nothing is written
  { const x = song(1, true, (y) => { const m = find(y.model().tracks[2].devices, "mix").id; y.w_map(2, m, 0, 2, 3, 0, 0.2); }), h = hand(x); h.down(); h.fader(2, 0, 0.3); h.play(100); h.up(); const r = row(x, 2), w = h.said(); ok("815: a fader a macro holds is the macro's to move", w === "MACRO 4 HOLDS LEVEL: TURN THE MACRO, OR SWITCH ITS MAPPING OFF." && !r.pts && !h.refused.length, w + " " + JSON.stringify([r, x.model().tracks[2].maps])); }
}
{ // the mixer as it is heard (815): a fader and the MIX knobs stand where a lane or a lock has them, and where the project has them when nothing does
  const x = engine(); x.byId = true; x.w_new(); x.w_tracktype(1, 0, 0); x.w_noteput(1, 0, 0, 60, 100, 24); x.w_arrlay(1, 0, 256, 0, 0); x.w_cliplen(8, 0, 16); x.w_arrlay(8, 0, 256, 0, 0); x.w_arrlane(1, 0, 0, 0, 0.35); x.w_arrlane(8, 0, 0, 0, 0.25); x.w_arrlane(8, 0, 1, 0, 0.9);
  const own = find(x.model().tracks[1].devices, "mix").p[0], st = () => stateOf(new Float32Array(x.memory.buffer, x.w_state(), 212), x.model(), x.cat), at = () => [st()[16 + 20 + 7], st()[16 + 20 + 16], st()[188 + 5], st()[188 + 6]].map((v) => +v.toFixed(3)).join();
  const word = () => { const a = new Uint32Array(x.memory.buffer, x.w_now(1), 289), id = find(x.model().tracks[1].devices, "mix").id, f = new Float32Array(1), u = new Uint32Array(f.buffer); for (let i = 0; i < a[0]; i++) if (a[1 + 3 * i] === id && (a[2 + 3 * i] & 255) === 0) { u[0] = a[3 + 3 * i]; return +f[0].toFixed(3); } return "none"; };
  const a0 = at(), w0 = word(); x.w_arrback(); x.w_play(1); x.play(60); const a1 = at(), w1 = word();
  const id = find(x.model().tracks[1].devices, "mix").id; x.w_map(1, id, 0, 2, 0, 0, 0.1); x.w_macro(1, 0, 1); x.play(60); const a2 = at(), w2 = word();
  ok("815: the faders and the MIX knobs stand where their lanes have them, a macro over the lane in it", a0 === [own, 0.5, 0.64, 0.5].map((v) => +v.toFixed(3)).join() && w0 === "none" && a1 === "0.35,0.5,0.25,0.9" && w1 === 0.35 && a2 === "0.45,0.5,0.25,0.9" && w2 === 0.45, [a0, w0, a1, w1, a2, w2].join(" | "));
}
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
