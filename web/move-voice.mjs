// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The voice ON THE MOVE, to be heard (docs/M0-AUDIT.md 34): a few controls pressed through the test hook with Speech
// On, then in its Jog mode. Unlike web/move-check.mjs this is meant to make a sound: start Feverdream with a little
// output first, and keep it low, the speaker is loud.
//
//   scripts/deploy.sh --test 10       first: the output at 10 percent
//   node web/move-voice.mjs           then this: about twenty seconds, some eight short utterances
//
// It changes the project's Speech setting and puts it back. What it can show without an ear: that each thing asked for
// was sent and acted on, that speech in Jog mode waits for the wheel, and that letting the wheel go stops it.
import { execFileSync } from "node:child_process";
import { command } from "./js/cmds.js";
import { applyDelta, fromSnapshot } from "./js/model.js";
import { RemotePort } from "./js/remote.js";
const HOST = (process.env.MOVE_HOST || "move.local") + ":7730";
const utf8 = new TextDecoder(), sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 6000) => { const t0 = Date.now(); while (Date.now() - t0 < ms) { if (f()) return true; await sleep(30); } return false; };
const sh = (cmd) => execFileSync("ssh", ["-o", "BatchMode=yes", "-o", "ConnectTimeout=8", "-o", "LogLevel=ERROR", "ableton@move.local", cmd]).toString();
const state = () => Object.fromEntries(sh("cat /dev/shm/fd-state").trim().split(" ").map((p) => p.split("=")));
const press = (...lines) => sh(lines.map((l) => "echo '" + l + "' > /dev/shm/fd-cmd").join("; sleep 0.08; "));
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
const c = { port: new RemotePort("ws://" + HOST + "/ws"), model: null };
c.port.onmessage = ({ data: d }) => {
  if (d.snapshot) c.model = fromSnapshot(utf8.decode(d.snapshot));
  if (d.delta && c.model && !applyDelta(c.model, JSON.parse(utf8.decode(d.delta)))) c.port.postMessage({ want: "snapshot" });
};
const send = (f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags: 1 }); };
await until(() => c.model);
const speech0 = c.model.speech | 0, s0 = state();
console.log("     the output is at " + s0.vol + " percent");

send("w_speech", 1);                                    // Speech: On
await until(() => (c.model.speech | 0) === 1);
press("cc 42 127", "cc 42 0");                          // track 2
await sleep(2600);
press("cc 43 127", "cc 43 0");                          // track 1
await sleep(2600);
press("note 0 127");                                    // knob 1 touched: its name and value
await sleep(1800);
press("cc 71 3", "cc 71 3");                            // and turned: its new value
await sleep(1800);
press("note 0 0");
press("cc 49 127", "note 21 127", "note 21 0", "cc 49 0");      // Shift + Step 6: the metronome, on
await sleep(1800);
press("cc 49 127", "note 21 127", "note 21 0", "cc 49 0");      // and off again
await sleep(1800);
const s1 = state();
ok("with Speech on, what is pressed on the Move is said", +s1.said >= +s0.said + 5 && +s1.acked === +s1.said && +s1.spoken > +s0.spoken + 44100 && s1.lateblk === s0.lateblk,
  (+s1.said - +s0.said) + " utterances sent, all acted on: " + (+s1.acked === +s1.said ? "yes" : "NO") + "; " + ((+s1.spoken - +s0.spoken) / 44100).toFixed(1) + " s of speech mixed in; the last late transfer is still block " + s1.lateblk
  + (s1.lateblk === s0.lateblk ? " (the one at the start: none since)" : " (it was block " + s0.lateblk + ": ONE CAME WHILE IT SPOKE)"));     // (the count of late transfers is added up every ten seconds, so the one at the start can arrive in it meanwhile: the block's number cannot)

send("w_speech", 2);                                    // Speech: Jog (only while the wheel is touched)
await until(() => (c.model.speech | 0) === 2);
await sleep(1500);                                      // (its own change is said)
const j0 = state();
press("cc 42 127", "cc 42 0");                          // track 2, the wheel not touched: nothing
await sleep(1500);
const j1 = state();
press("note 9 127");                                    // the wheel touched: where we are, said
await sleep(700);
const j2 = state();
press("note 9 0");                                      // let go in the middle of it: cut off
await sleep(1200);
const j3 = state();
await sleep(800);
const j4 = state();
ok("in Jog mode nothing is said until the wheel is touched", +j1.said === +j0.said && +j2.said === +j1.said + 1, "untouched: " + (+j1.said - +j0.said) + " sent; touched: " + (+j2.said - +j1.said) + " sent");
ok("and letting the wheel go stops the words", +j2.spoken > +j1.spoken && +j4.spoken === +j3.spoken,
  ((+j2.spoken - +j1.spoken) / 44100).toFixed(2) + " s were heard while it was touched; " + (+j4.spoken - +j3.spoken) + " frames in the 0.8 s after it was let go");

press("cc 43 127", "cc 43 0");                          // back on track 1
send("w_speech", speech0);
await until(() => (c.model.speech | 0) === speech0);
await sleep(1500);
const said = sh("grep 'voice: \"' /data/UserData/schwung/feverdream-host.log").trim().split("\n");
console.log("     what was sent to be spoken:");
for (const l of said) console.log("       " + l.replace(/^voice: /, ""));
c.port.ws.onclose = null; c.port.ws.close();
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
