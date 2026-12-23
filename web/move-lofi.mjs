// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// LOFI ON THE MOVE (docs/M0-AUDIT.md 37): as many as the budget takes, every one with everything in it at work, under
// a playing scene, with the engine's own meter read at the end. Started silent by scripts/deploy.sh --test 0.
//
//   scripts/deploy.sh --test 0        first
//   node web/move-lofi.mjs [SECONDS]  then this (default 30)
//
// It changes the project on the Move (it loads the demo and fills it): keep a copy first and put it back after.
import { execFileSync } from "node:child_process";
import { command } from "./js/cmds.js";
import { applyDelta, fromSnapshot } from "./js/model.js";
import { RemotePort } from "./js/remote.js";
import { catalogFrom } from "./js/devices.js";
const HOST = (process.env.MOVE_HOST || "move.local") + ":7730", SECS = +(process.argv[2] || 30);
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
const y = c.cat.effects.find((q) => q.name === "LOFI"), ins = (t) => c.model.tracks[t].devices.filter((d) => d.role === "ins");
ok("the Move's engine has LOFI in its catalog, eight values", !!y && y.params.length === 8, y ? y.params.map((p) => p.label).join(", ") : "it is not there");
if (!y) process.exit(1);
const BUSY = [12, 1, 0.5, 0.3, 0.6, 1, 0.5, 0];    // 4 bits, full drive, half the samples, some holes, the sine at full, freezes of a length by chance
const DV = [4, 5, 10, 11];
let made = 0, no = "";
for (let t = 0; t < 8 && !no; t++) for (let s = ins(t).length; s < 4 && !no; s++) {
  const n = ins(t).length, r0 = c.refused.length;
  send("w_insadd", t, -1, y.kind);
  await until(() => ins(t).length > n || c.refused.length > r0, 3000);
  if (c.refused.length > r0) { no = c.refused[c.refused.length - 1]; break; }
  BUSY.forEach((v, id) => send("w_set", t, DV[s], id, v));
  made++;
}
await sleep(600);
const set = ins(0).length ? [0, 1, 2, 3, 4, 5, 6, 7].map((i) => +(+ins(0)[ins(0).length - 1].p[i]).toFixed(2)).join(" ") : "";
ok("as many as the Move's budget takes are put on the tracks, each with everything in it at work", made >= 8 && c.tele.res[10] <= c.tele.res[11],
  made + " LOFIs taken" + (no ? "; then: " + no : "; every place is full") + ". The project is reckoned at " + (c.tele.res[10] / 10).toFixed(1) + " percent against the Move's " + (c.tele.res[11] / 10).toFixed(0) + "; one's values: " + set);
send("w_scene", 1);
await until(() => c.tele.state[0] === 1);
await sleep(12000);                                     // past the first window, which holds the start-up
const s0 = state(), t0 = Date.now();
let worstP99 = 0, worstBlock = 0;
while (Date.now() - t0 < SECS * 1000) {
  await sleep(5000);
  worstP99 = Math.max(worstP99, c.tele.res[2]); worstBlock = Math.max(worstBlock, c.tele.res[3]);
}
const s1 = state();
ok("a scene plays through them with its 99th block of a hundred under 70 percent of a block, and nothing late", worstP99 > 0 && worstP99 < 0.7 && s1.lateblk === s0.lateblk && +s1.over100 === +s0.over100,
  "the highest 99th percentile in " + SECS + " s: " + (worstP99 * 100).toFixed(1) + "%; the middle block now " + (c.tele.res[1] * 100).toFixed(1) + "%; the longest block " + (worstBlock * 100).toFixed(1) + "%; blocks past 70%: " + (+s1.over70 - +s0.over70)
  + "; late transfers since the start: " + (s1.lateblk === s0.lateblk ? "none" : "ONE OR MORE") + "; so one LOFI at work costs about " + ((c.tele.res[1] * 100 - 3.8) / made).toFixed(2) + "% of a block at the middle");
send("w_stopall"); send("w_play", 0);
await until(() => c.tele.state[0] === 0);
c.port.ws.onclose = null; c.port.ws.close();
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
