// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The long run ON THE MOVE (docs/M0-AUDIT.md 32): the fullest project its budget allows, playing for a stretch, with
// the engine's own meter read at the end. It is started silent by scripts/deploy.sh --test 0, so nothing is heard.
//
//   scripts/deploy.sh --test 0        first
//   node web/move-soak.mjs [MINUTES]  then this (default 20)
//
// It changes the project on the Move (it loads the demo and fills it): keep a copy first and put it back after.
// What it shows: that a device past the budget is refused on the unit, and, for the project that fits, the share of
// a block the 99th block of a hundred took, the longest block, and how many transfers were late.
import { execFileSync } from "node:child_process";
import { command } from "./js/cmds.js";
import { applyDelta, fromSnapshot } from "./js/model.js";
import { RemotePort } from "./js/remote.js";
import { catalogFrom } from "./js/devices.js";
const HOST = (process.env.MOVE_HOST || "move.local") + ":7730", MIN = +(process.argv[2] || 20);
const utf8 = new TextDecoder(), sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 6000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (f()) return true; await sleep(30); } return false; };
const state = () => { const s = execFileSync("ssh", ["-o", "BatchMode=yes", "-o", "ConnectTimeout=8", "-o", "LogLevel=ERROR", "ableton@move.local", "cat /dev/shm/fd-state"]).toString(); return Object.fromEntries(s.trim().split(" ").map((p) => p.split("="))); };
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
const c = { port: new RemotePort("ws://" + HOST + "/ws"), model: null, tele: null, refused: [] };
c.port.onmessage = ({ data: d }) => {
  if (d.catalog) c.cat = catalogFrom(d.catalog);
  if (d.snapshot) c.model = fromSnapshot(utf8.decode(d.snapshot));
  if (d.delta && c.model && !applyDelta(c.model, JSON.parse(utf8.decode(d.delta)))) c.port.postMessage({ want: "snapshot" });
  if (d.state) c.tele = d;
  if (d.answer && !d.answer.ok) c.refused.push(d.answer.words);      // (a refusal: its answer, js/remote.js)
};
// (flags 5: 1, and FD_CF_REPLACE: the demo or a new project in the open one's place, which is put back after: docs/M0-AUDIT.md 606)
const send = (f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 5 }); };
await until(() => c.model && c.tele && c.cat);
send("w_demo");
await until(() => c.model.tracks[2].name === "KEYS");
await sleep(500);
// the fullest project the budget takes: a reverb in every place of every track until one is refused, then lighter ones
const reverb = c.cat.effects.find((q) => q.name === "REVERB").kind, filter = c.cat.effects.find((q) => q.name === "FILTER").kind, ins = (t) => c.model.tracks[t].devices.filter((d) => d.role === "ins").length;
let reverbs = 0, filters = 0, no = "";
for (let t = 0; t < 8 && !no; t++) for (let s = ins(t); s < 4 && !no; s++) {
  const n = ins(t), r0 = c.refused.length;
  send("w_insadd", t, -1, reverb);
  await until(() => ins(t) > n || c.refused.length > r0, 3000);
  if (c.refused.length > r0) no = c.refused[c.refused.length - 1]; else reverbs++;
}
for (let t = 0; t < 8; t++) for (let s = ins(t); s < 4; s++) {
  const n = ins(t), r0 = c.refused.length;
  send("w_insadd", t, -1, filter);
  await until(() => ins(t) > n || c.refused.length > r0, 3000);
  if (c.refused.length > r0) break; else filters++;
}
await sleep(400);
const cost = c.tele.res[10] / 10, budget = c.tele.res[11] / 10;
ok("on the Move a device past its budget is refused, in words", !!no && /take a device out/.test(no) && reverbs >= 16 && reverbs < 32 && cost <= budget && budget === 70,
  reverbs + " reverbs and " + filters + " filters were taken; then: " + no + ". The project is reckoned at " + cost.toFixed(1) + " percent against the Move's " + budget.toFixed(0));
send("w_scene", 1);
await until(() => c.tele.state[0] === 1);
await sleep(12000);                                     // past the first window, which holds the start-up
const s0 = state(), t0 = Date.now();
let worstP99 = 0, worstBlock = 0, voices = 0, n = 0;
console.log("     playing for " + MIN + " minutes; the engine's own figures, a window of ten seconds each:");
while (Date.now() - t0 < MIN * 60000) {
  await sleep(10000);
  const r = c.tele.res;
  worstP99 = Math.max(worstP99, r[2]); worstBlock = Math.max(worstBlock, r[3]); voices = Math.max(voices, r[7]); n++;
  if (n % 12 === 0) console.log("     minute " + (n / 6).toFixed(0) + ": 99th percentile " + (r[2] * 100).toFixed(1) + "%, longest of the window " + (r[3] * 100).toFixed(1) + "%, busy " + (r[0] * 100).toFixed(1) + "%, voices up to " + r[7]);
}
const s1 = state(), late = +s1.late - +s0.late, r = c.tele.res;
ok("the fullest project the budget takes plays with its 99th block of a hundred under 70 percent of a block", worstP99 > 0 && worstP99 < 0.7,
  "the highest 99th percentile of any ten seconds in " + MIN + " minutes: " + (worstP99 * 100).toFixed(1) + "% (the middle block now " + (r[1] * 100).toFixed(1) + "%); it was reckoned at " + cost.toFixed(1) + "%; up to " + voices + " voices");
ok("and no transfer is late in the whole run", late === 0 && +s1.over100 === +s0.over100,
  late + " late transfers; the longest block of the run " + (worstBlock * 100).toFixed(1) + "% of its time; blocks past all of their time: " + (+s1.over100 - +s0.over100) + "; past 70%: " + (+s1.over70 - +s0.over70) + " of " + Math.round(MIN * 60 * 344.5));
send("w_stopall"); send("w_play", 0);
await until(() => c.tele.state[0] === 0);
c.port.ws.onclose = null; c.port.ws.close();
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
