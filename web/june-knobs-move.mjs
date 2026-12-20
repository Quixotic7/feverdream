// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// JUNE on the Move, its own knobs turned (docs/DEVICES-PLAN.md 9.11): a probe, not a check. Needs Feverdream started
// with the test hook (scripts/deploy.sh --test 0: silent), and scripts/deploy.sh --leave after it. The project open
// there is kept from the link and put back at the end; meanwhile JUNE on track 1 with six notes held, and each of the
// eight knobs of each of its pages turned by the test hook as a hand turns one (a click every 16 ms, 60 one way and
// 60 back), the Move drawing its screen as it does for a hand. The Move's own late-block count is read before and
// after each knob, and the longest block it made. node web/june-knobs-move.mjs
import { execFileSync } from "node:child_process";
import { command } from "./js/cmds.js";
import { RemotePort } from "./js/remote.js";
const HOST = (process.env.MOVE_HOST || "move.local") + ":7730";
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 8000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (f()) return true; await sleep(20); } return false; };
const sh = (cmd) => execFileSync("ssh", ["-o", "BatchMode=yes", "-o", "ConnectTimeout=8", "-o", "LogLevel=ERROR", "ableton@move.local", cmd]).toString();
const state = () => Object.fromEntries(sh("cat /dev/shm/fd-state").trim().split(" ").map((p) => p.split("=")));
const c = { port: new RemotePort("ws://" + HOST + "/ws"), snap: null, tele: null };
c.port.onmessage = ({ data: d }) => { if (d.snapshot && !c.snap) c.snap = d.snapshot.slice(); if (d.state) c.tele = d; };
// (flags 5: 1, and FD_CF_REPLACE: the demo or a new project in the open one's place, which is put back after: docs/M0-AUDIT.md 606)
const send = (f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 5 }); };
if (!(await until(() => c.snap && c.tele))) { console.log("the Move's engine did not answer"); process.exit(2); }
const s0 = state();
if (s0.vol === undefined) { console.log("no test hook: start it with scripts/deploy.sh --test 0"); process.exit(2); }
const kept = c.snap;
const hook = (lines) => sh("for l in " + lines.map((l) => "'" + l + "'").join(" ") + "; do echo \"$l\" >> /dev/shm/fd-cmd; usleep 16000; done");
try {
  send("w_new"); await sleep(800);
  send("w_tracktype", 0, 0, 0); await sleep(300);
  send("w_engine", 0, 7, 0); await sleep(1000);
  hook(["cc 43 127", "cc 43 0"]);                         // (track 1 chosen on the Move)
  await sleep(600);
  for (let k = 0; k < 6; k++) send("w_pad", 0, 48 + k * 4, 100);
  await sleep(1500);
  const b = state();
  console.log("six notes held, the Move idle: late blocks " + b.late + ", longest block " + b.blk + " us");
  for (let page = 0; page < 4; page++) {
    for (let kn = 0; kn < 8; kn++) {
      const a = state();
      hook([...Array(60).fill("cc " + (71 + kn) + " 1"), ...Array(60).fill("cc " + (71 + kn) + " 127")]);
      const z = state();
      console.log("page " + (page + 1) + " knob " + (kn + 1) + ": late blocks " + (z.late - a.late) + (z.late - a.late ? " (the gap before the last one " + z.lategap + " us, the block after it made in " + z.blk + " us)" : ""));
    }
    hook(["cc 63 127", "cc 63 0"]);                       // the next page (Right)
    await sleep(300);
  }
} finally {
  for (let k = 0; k < 6; k++) send("w_pad", 0, 48 + k * 4, 0);
  await sleep(1200);
  send("w_load", kept); await sleep(1500);
  console.log("the Move's own project put back");
  c.port.ws.onclose = null; c.port.ws.close();
  process.exit(0);
}
