// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// JUNE on the Move as a hand turns it (docs/DEVICES-PLAN.md 9.11): a probe, not a check. Over the network, with the
// page's own client: the project open there is kept (its text, from the link) and put back at the end; meanwhile a
// new project with JUNE on track 1, six notes held, each smooth value turned as a knob turns it (a step every 16 ms),
// and the Move's sound heard here through LISTEN with the Move itself quiet (SPK off), so nothing sounds in the room.
// For each value: the largest break in what was recorded (the largest second difference) turned and held still at its
// ends, the pieces that did not arrive, and the Move's late blocks (its meter's count of blocks past their time) over
// that value's turn. Then the seventh and eighth key over the six. Writes the recording to build/june-move.wav.
//   node web/june-move.mjs [STEP]
import { writeFileSync } from "node:fs";
import { command } from "./js/cmds.js";
import { RemotePort } from "./js/remote.js";
import { catalogFrom } from "./js/devices.js";
const HOST = (process.env.MOVE_HOST || "move.local") + ":7730", STEP = +(process.argv[2] || 0.03);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 8000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (f()) return true; await sleep(20); } return false; };
const c = { port: new RemotePort("ws://" + HOST + "/ws"), snap: null, tele: null, rec: [], seq: -1, gaps: 0, on: false };
c.port.onmessage = ({ data: d }) => {
  if (d.catalog) c.cat = catalogFrom(d.catalog);
  if (d.snapshot && !c.snap) c.snap = d.snapshot.slice();
  if (d.state) c.tele = d;
  if (d.sound && c.on) { if (c.seq >= 0 && d.seq !== ((c.seq + 1) >>> 0)) c.gaps++; c.seq = d.seq; c.rec.push(d.sound); }
};
// (flags 5: 1, and FD_CF_REPLACE: the demo or a new project in the open one's place, which is put back after: docs/M0-AUDIT.md 606)
const send = (f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 5 }); };
const late = () => c.tele && c.tele.res ? c.tele.res[6] : NaN, over70 = () => c.tele && c.tele.res ? c.tele.res[5] : NaN;
let hb = null;
const listen = (on) => { c.port.postMessage({ listen: { on, spk: false, click: on } }); clearInterval(hb); if (on) hb = setInterval(() => c.port.postMessage({ listen: { on: true, spk: false } }), 900); };
function bendOf(from) {                                // the largest second difference in the recording from piece `from` on, left channel
  let p1 = 0, p2 = 0, mx = 0, n = 0;
  for (let k = from; k < c.rec.length; k++) for (let i = 0; i < c.rec[k].length; i += 2, n++) { const v = c.rec[k][i] / 32768; const b = Math.abs(v - 2 * p1 + p2); if (n > 8 && b > mx) mx = b; p2 = p1; p1 = v; }
  return mx;
}
if (!(await until(() => c.snap && c.tele && c.cat))) { console.log("the Move's engine did not answer at " + HOST); process.exit(2); }
const kept = c.snap;
console.log("kept the Move's open project (" + kept.length + " bytes) to put back at the end");
try {
  send("w_new"); await sleep(800);
  send("w_tracktype", 0, 0, 0); await sleep(300);
  send("w_engine", 0, 7, 0); await sleep(800);           // JUNE (core.h EN_JUNE)
  c.port.postMessage({ sel: { t: 0, c: 0 } });
  const juneType = c.cat.types.find((y) => y.name === "JUNE"), params = juneType.params.filter((q) => q.kind === 0);
  listen(true); c.on = true; await sleep(1500);
  for (let k = 0; k < 6; k++) send("w_pad", 0, 48 + k * 4, 100);
  await sleep(1500);
  const base = c.rec.length; await sleep(2000);
  console.log("six notes held, nothing turned: largest break " + bendOf(base).toFixed(5) + ", pieces missing " + c.gaps + ", late blocks so far " + late() + ", past 70% " + over70());
  for (const q of params) {
    send("w_set", 0, 2, q.id, 0.2); await sleep(400);
    let r0 = c.rec.length; await sleep(700); const lo = bendOf(r0);
    send("w_set", 0, 2, q.id, 0.8); await sleep(400);
    r0 = c.rec.length; await sleep(700); const hi = bendOf(r0);
    send("w_set", 0, 2, q.id, 0.2); await sleep(300);
    const g0 = c.gaps, l0 = late(), o0 = over70(); r0 = c.rec.length;
    let v = 0.2, dir = 1;
    for (let i = 0; i < 120; i++) { v += dir * STEP; if (v > 0.8) { v = 0.8; dir = -1; } if (v < 0.2) { v = 0.2; dir = 1; } send("w_set", 0, 2, q.id, v); await sleep(16); }
    await sleep(300);
    const turned = bendOf(r0), held = Math.max(lo, hi);
    console.log((turned > 2 * held ? "BREAK " : "      ") + q.name.padEnd(24) + " turned " + turned.toFixed(5) + ", held at its ends " + held.toFixed(5) + " (x" + (turned / held).toFixed(1) + "); pieces missing " + (c.gaps - g0) + "; late blocks " + (late() - l0) + ", past 70% " + (over70() - o0));
    send("w_set", 0, 2, q.id, q.def);
  }
  { // the seventh and eighth key over six held: a voice is taken
    const r0 = c.rec.length, l0 = late();
    send("w_pad", 0, 76, 100); await sleep(500); send("w_pad", 0, 79, 100); await sleep(800);
    console.log("seventh and eighth key over six: largest break " + bendOf(r0).toFixed(5) + "; late blocks " + (late() - l0));
  }
} finally {
  c.on = false;                                       // (the Move stays quiet until its own project is back: JUNE hisses while it is there)
  for (let k = 0; k < 8; k++) send("w_pad", 0, 48 + k * 4, 0);
  send("w_pad", 0, 76, 0); send("w_pad", 0, 79, 0);
  await sleep(1500);
  send("w_load", kept); await sleep(1500);
  listen(false);
  console.log("the Move's own project put back");
  const n = c.rec.reduce((a, p) => a + p.length, 0), wav = Buffer.alloc(44 + n * 2);
  wav.write("RIFF", 0); wav.writeUInt32LE(36 + n * 2, 4); wav.write("WAVEfmt ", 8); wav.writeUInt32LE(16, 16); wav.writeUInt16LE(1, 20); wav.writeUInt16LE(2, 22); wav.writeUInt32LE(44100, 24); wav.writeUInt32LE(44100 * 4, 28); wav.writeUInt16LE(4, 32); wav.writeUInt16LE(16, 34); wav.write("data", 36); wav.writeUInt32LE(n * 2, 40);
  let at = 44; for (const p of c.rec) for (const s of p) { wav.writeInt16LE(s, at); at += 2; }
  writeFileSync(new URL("../build/june-move.wav", import.meta.url), wav);
  c.port.ws.onclose = null; c.port.ws.close();
  process.exit(0);
}
