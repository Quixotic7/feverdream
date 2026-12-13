// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// js/fm1relay.js against stand-in MIDI ports: an FM-1 running RemoteFM1 (answers HELLO), a stale port named FM-1
// that does not answer, and a keyboard that must get nothing. Its bytes to the Move in the Wi-Fi build's framing, the
// Move's back to the FM-1 as SysEx. Run: node web/fm1relay-test.mjs
let failed = 0;
const ok = (name, pass) => { console.log((pass ? "ok   " : "FAIL ") + name); failed += !pass; };

function pack7(b) { const o = []; for (let i = 0; i < b.length; i += 7) { const g = Math.min(7, b.length - i); let m = 0; for (let k = 0; k < g; k++) m |= (b[i + k] >> 7) << k; o.push(m); for (let k = 0; k < g; k++) o.push(b[i + k] & 127); } return o; }
function unpack7(b) { const o = []; for (let i = 0; i < b.length; ) { const m = b[i++]; for (let k = 0; k < 7 && i < b.length; k++, i++) o.push(b[i] | ((m >> k) & 1) << 7); } return o; }

class Port extends EventTarget {
  constructor(id, name, type) { super(); this.id = id; this.name = name; this.type = type; this.state = "connected"; this.sent = []; }
  send(d) { this.sent.push([...d]); if (this.onsend) this.onsend([...d]); }
  emit(d) { const e = new Event("midimessage"); e.data = Uint8Array.from(d); Object.defineProperty(e, "target", { value: this }); this.dispatchEvent(e); }
}
const fmIn = new Port("i1", "FM-1", "input"), fmOut = new Port("o1", "FM-1", "output");
const staleIn = new Port("i2", "ChoralRoot FM-1", "input"), staleOut = new Port("o2", "ChoralRoot FM-1", "output");
const kbIn = new Port("i3", "KeyStep", "input"), kbOut = new Port("o3", "KeyStep", "output");
const access = new EventTarget();
access.inputs = new Map([[fmIn.id, fmIn], [staleIn.id, staleIn], [kbIn.id, kbIn]]);
access.outputs = new Map([[fmOut.id, fmOut], [staleOut.id, staleOut], [kbOut.id, kbOut]]);
let asked = null;
Object.defineProperty(globalThis, "navigator", { value: {
  requestMIDIAccess: async (o) => { asked = o; return access; },
  permissions: { query: async () => ({ state: "granted" }) },
}, configurable: true });

// the FM-1: HELLO answered with a HELLO_R of RemoteFM1 0.3.6 over USB
const helloR = new Uint8Array(67);
helloR.set(new TextEncoder().encode("RemoteFM1")); helloR[16] = 2; helloR[25] = 0x05; helloR[29] = 0xc0; helloR[30] = 3;
fmOut.onsend = (d) => { if (d[0] === 0xf0 && d[4] === 0x01) fmIn.emit([0xf0, 0x7d, 0x52, 0x46, 0x41, ...pack7(helloR), 0xf7]); };

const { Fm1Relay } = await import("./js/fm1relay.js");
const posted = [], said = [];
const r = new Fm1Relay((b) => posted.push(Uint8Array.from(b)), (w) => said.push(w));
ok("on by itself where SysEx is allowed", await r.start(false));
ok("asked for MIDI with SysEx", asked && asked.sysex === true);
r.tick();
ok("HELLO to the FM-1-named ports", fmOut.sent.length === 1 && staleOut.sent.length === 1);
ok("nothing to the keyboard", kbOut.sent.length === 0);
ok("found: the one that answered", r.name === "FM-1" && r.owns(fmIn) && !r.owns(staleIn));
ok("said so", said.some((w) => /FM-1 FOUND/.test(w)));
ok("offered to the Move: USB, its name", posted.length === 1 && posted[0][0] === 1 && posted[0][1] === 0 && new TextDecoder().decode(posted[0].subarray(2)) === "FM-1");

// the Move's HELLO, then a TILES body of 300 bytes with high bits, in one stream cut in two
const frame = (cmd, body, seq) => { const m = new Uint8Array(10 + body.length); m.set([0x52, 0x46, cmd, 0, body.length & 255, body.length >> 8, seq, 0, 0, 0]); m.set(body, 10); return m; };
const tiles = Uint8Array.from({ length: 300 }, (_, i) => (i * 37) & 255);
const stream = new Uint8Array([...frame(0x01, new TextEncoder().encode("FEVER DREAM"), 0), ...frame(0x12, tiles, 1)]);
fmOut.sent.length = 0; fmOut.onsend = null;
r.fromMove(stream.subarray(0, 100)); r.fromMove(stream.subarray(100));
ok("the Move's messages to the FM-1 as SysEx, whole", fmOut.sent.length === 2 && fmOut.sent[0][4] === 0x01 && fmOut.sent[1][4] === 0x12);
ok("the TILES body 7-in-8 packed, as it was", JSON.stringify(unpack7(fmOut.sent[1].slice(5, -1))) === JSON.stringify([...tiles]));
ok("every SysEx byte under 128 inside", fmOut.sent.every((s) => s.slice(1, -1).every((b) => b < 128)));

// the FM-1's answers and its panel to the Move
posted.length = 0;
fmIn.emit([0xf0, 0x7d, 0x52, 0x46, 0x53, ...pack7(Array.from({ length: 25 }, (_, i) => i * 9)), 0xf7]);    // PANEL_R
fmIn.emit([0xf0, 0x7d, 0x52, 0x46, 0x46, 0xf7]);                                                           // ACK: no body at all
fmIn.emit([0x9e, 6, 127]);                                                                                  // EDIT down
fmIn.emit([0xbe, 18, 60]);                                                                                  // K1, 4 back
staleIn.emit([0x9e, 6, 127]);                                                                               // not the one carried
const msg = (m) => ({ type: m[0], cmd: m[3], n: m[5] | (m[6] << 8), seq: m[7], body: [...m.subarray(11)] });
ok("four messages to the Move, in order", posted.length === 4 && posted.every((m) => m[0] === 2 && m[1] === 0x52 && m[2] === 0x46));
const [a, ack, b, c] = posted.map(msg);
ok("the ACK with no body passed on", ack.cmd === 0x46 && ack.n === 0);
ok("PANEL_R unpacked", a.cmd === 0x53 && a.n === 25 && a.body[24] === 216);
ok("the panel's MIDI as PANEL_EV", b.cmd === 0x56 && JSON.stringify(b.body) === "[158,6,127]" && c.cmd === 0x56 && JSON.stringify(c.body) === "[190,18,60]");
ok("numbered on", ack.seq === a.seq + 1 && b.seq === ack.seq + 1 && c.seq === b.seq + 1);

// unplugged: said, withdrawn from the Move, looking again
posted.length = 0;
fmIn.state = "disconnected";
access.dispatchEvent(new Event("statechange"));
ok("unplugged: the Move told", posted.length === 1 && posted[0][0] === 0 && !r.name);
ok("unplugged: said", said.some((w) => /HAS GONE/.test(w)));
// found again, then switched off: the FM-1's session ended by the page itself
fmIn.state = "connected"; fmOut.sent.length = 0;
fmOut.onsend = (d) => { if (d[0] === 0xf0 && d[4] === 0x01) fmIn.emit([0xf0, 0x7d, 0x52, 0x46, 0x41, ...pack7(helloR), 0xf7]); };
r.probeAt.clear(); r.tick();
ok("plugged in again: found", r.name === "FM-1");
fmOut.sent.length = 0; posted.length = 0;
r.stop();
ok("stopped: the Move told, the FM-1's session ended", !r.on && posted.length === 1 && posted[0][0] === 0 && fmOut.sent.some((d) => d[4] === 0x10 && d[5] === 0 && d[6] === 0));

console.log(failed ? "fm1relay-test: " + failed + " FAILED" : "fm1relay-test: all passed");
process.exit(failed ? 1 : 0);
