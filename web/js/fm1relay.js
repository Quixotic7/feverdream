// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// An FM-1 on this computer playing Feverdream on the Move (plat/fm1/fm1pipe.h). The FM-1 runs RemoteFM1's own build
// (USB, or Bluetooth MIDI once paired in Audio MIDI Setup) and is plugged into this computer; the Move draws its
// screen and lights and plays its panel, as it does an FM-1 on Wi-Fi. This page only carries the bytes: the FM-1's
// SysEx (F0 7D 52 46 cmd <7-in-8> F7) and its panel's plain MIDI go to the Move in the Wi-Fi build's framing ('R' 'F'
// cmd 00 len16 seq32 body; the panel as PANEL_EV), and what the Move sends back goes to the FM-1 as SysEx.
//
// It finds the FM-1 as RemoteFM1's own page does (docs/PROTOCOL.md section 2): a MIDI port whose name holds "FM-1" or
// "RemoteFM1" (and not "update") is sent HELLO, and only an answer from RemoteFM1, protocol 2, counts. No other port
// is sent a byte. It needs MIDI with SysEx, which the browser asks for once.

const ID = [0xf0, 0x7d, 0x52, 0x46];
const HELLO = 0x01, SESSION = 0x10, HELLO_R = 0x41, PANEL_EV = 0x56;
const OFFER_MS = 2000, PROBE_MS = 2000;

const named = (p) => { const n = String((p && p.name) || ""); return /FM-1|RemoteFM1/i.test(n) && !/update/i.test(n); };

function pack7(b) {
  const out = [];
  for (let i = 0; i < b.length; i += 7) {
    const g = Math.min(7, b.length - i);
    let msb = 0;
    for (let k = 0; k < g; k++) msb |= (b[i + k] >> 7) << k;
    out.push(msb);
    for (let k = 0; k < g; k++) out.push(b[i + k] & 0x7f);
  }
  return out;
}
function unpack7(b) {
  const out = [];
  for (let i = 0; i < b.length; ) {
    const msb = b[i++];
    for (let k = 0; k < 7 && i < b.length; k++, i++) out.push(b[i] | ((msb >> k) & 1) << 7);
  }
  return Uint8Array.from(out);
}
const sysex = (cmd, body) => [...ID, cmd & 0x7f, ...pack7(body || []), 0xf7];

export class Fm1Relay {
  // post(bytes): a message 11 for the Move (its first byte, 11, left to the caller); say(words): for the screen reader
  constructor(post, say) {
    this.post = post; this.say = say || (() => {});
    this.midi = null; this.unit = null;                 // { inp, out, name, ble }
    this.on = false; this.seq = 0; this.buf = new Uint8Array(0); this.ev = [];
    this.timer = 0; this.lastOffer = 0; this.probeAt = new Map();
    this.stats = { toMove: 0, toUnit: 0, events: 0 };
  }
  // is this MIDI input the FM-1 this page carries? (its panel's notes are not the page's to play)
  owns(port) { return !!(this.unit && port && (port.id === this.unit.inp.id || port.name === this.unit.inp.name)); }
  get name() { return this.unit ? this.unit.name : ""; }

  // what the browser already allows: true when MIDI with SysEx is granted, so nothing has to be asked
  static async allowed() {
    try { return (await navigator.permissions.query({ name: "midi", sysex: true })).state === "granted"; } catch { return false; }
  }
  // start looking (ask: the browser may ask the person; call it from a click). false when MIDI with SysEx is not had
  async start(ask) {
    if (this.on) return true;
    if (!navigator.requestMIDIAccess) return false;
    if (!ask && !(await Fm1Relay.allowed())) return false;
    try { this.midi = await navigator.requestMIDIAccess({ sysex: true }); } catch { return false; }
    this.on = true;
    this.midi.addEventListener("statechange", () => this.ports());
    this.ports();
    this.timer = setInterval(() => this.tick(), 250);
    return true;
  }
  stop() {
    if (!this.on) return;
    if (this.unit) {                                    // no FM-1 here any more: the Move lets it go, and the FM-1 is told the session is over
      this.post([0]);                                   // (the Move can no longer reach it to say so: its own screens come back at once, not after the keepalive)
      try { this.unit.out.send(sysex(SESSION, [0, 0, 0])); } catch {}
    }
    this.on = false; clearInterval(this.timer); this.timer = 0;
    this.forget();
    for (const i of this.midi.inputs.values()) i.removeEventListener("midimessage", this.listen);
    this.midi = null;
  }
  forget() { this.unit = null; this.buf = new Uint8Array(0); this.ev = []; }

  // the ports there now: each FM-1-named input is listened to, and its output sent HELLO now and then until one answers
  ports() {
    if (!this.on) return;
    if (this.unit && (this.unit.inp.state !== "connected" || this.unit.out.state !== "connected")) {
      this.say("THE FM-1 ON THIS COMPUTER HAS GONE.");
      this.post([0]); this.forget();
    }
    for (const i of this.midi.inputs.values()) {
      i.removeEventListener("midimessage", this.listen);
      if (named(i)) i.addEventListener("midimessage", this.listen);
    }
  }
  tick() {
    if (!this.on) return;
    const now = performance.now();
    if (!this.unit) {
      for (const o of this.midi.outputs.values()) {
        if (!named(o) || o.state !== "connected" || now - (this.probeAt.get(o.id) || -1e9) < PROBE_MS) continue;
        this.probeAt.set(o.id, now);
        try { o.send(sysex(HELLO, [...new TextEncoder().encode("FEVER DREAM")])); } catch {}
      }
    } else if (now - this.lastOffer >= OFFER_MS) this.offer();
  }
  offer() {
    const u = this.unit, name = [...u.name.replace(/[^ -~]/g, "").slice(0, 28)].map((c) => c.charCodeAt(0));
    this.lastOffer = performance.now();
    this.post([1, u.ble ? 1 : 0, ...name]);
  }

  // from an FM-1-named input
  listen = (e) => {
    const d = e.data, port = e.target;
    if (d[0] === 0xf0) {
      if (d.length < 6 || d[1] !== ID[1] || d[2] !== ID[2] || d[3] !== ID[3] || d[d.length - 1] !== 0xf7) return;
      const cmd = d[4], body = unpack7(d.subarray(5, d.length - 1));
      if (!this.unit) {
        if (cmd === HELLO_R && this.found(port, body)) return;
        return;
      }
      if (!this.owns(port)) return;
      this.toMove(cmd, body);
    } else if (this.unit && this.owns(port)) {          // the panel's plain MIDI: keys (channel 16), buttons (15), encoders and MASTER (CC on 15)
      const st = d[0];
      if (st === 0x9f || st === 0x8f || st === 0xaf || st === 0x9e || st === 0x8e || st === 0xbe) {
        this.stats.events++;
        this.toMove(PANEL_EV, d.subarray(0, 3));         // at once, one by one: what a hand does is not kept waiting
      }
    }
  };
  // a HELLO_R: RemoteFM1, protocol 2? Then it is the one this page carries
  found(inp, b) {
    if (b.length < 51) return false;
    const name = new TextDecoder().decode(b.subarray(0, 16)).replace(/\0.*$/, "");
    if (name !== "RemoteFM1" || b[16] !== 2) return false;
    const out = [...this.midi.outputs.values()].find((o) => o.name === inp.name && o.state === "connected");
    if (!out) return false;
    const sxq = b[29] | (b[30] << 8), ble = (b[25] & 0x10) !== 0 && sxq <= 256;
    this.unit = { inp, out, name: inp.name, ble };
    this.say("FM-1 FOUND ON THIS COMPUTER" + (ble ? ", OVER BLUETOOTH" : "") + ". IT PLAYS FEVERDREAM ON THE MOVE.");
    this.offer();
    return true;
  }
  // one message to the Move, in the Wi-Fi build's framing
  toMove(cmd, body) {
    const n = body.length, m = new Uint8Array(1 + 10 + n);
    m[0] = 2; m[1] = 0x52; m[2] = 0x46; m[3] = cmd; m[4] = 0; m[5] = n & 255; m[6] = n >> 8;
    const s = this.seq++ >>> 0; m[7] = s & 255; m[8] = (s >> 8) & 255; m[9] = (s >> 16) & 255; m[10] = (s >>> 24) & 255;
    m.set(body, 11);
    this.stats.toMove += m.length;
    this.post(m);
  }
  // what the Move sends (message 140): whole messages out of the stream, each to the FM-1 as SysEx
  fromMove(bytes) {
    if (!this.unit) return;
    const all = new Uint8Array(this.buf.length + bytes.length);
    all.set(this.buf); all.set(bytes, this.buf.length);
    let at = 0;
    while (all.length - at >= 10) {
      if (all[at] !== 0x52 || all[at + 1] !== 0x46) { at++; continue; }       // (not a header: hunted for)
      const n = all[at + 4] | (all[at + 5] << 8);
      if (all.length - at < 10 + n) break;
      const cmd = all[at + 2], body = all.subarray(at + 10, at + 10 + n), sx = sysex(cmd, body);
      try { this.unit.out.send(sx); this.stats.toUnit += sx.length; } catch {}
      at += 10 + n;
    }
    this.buf = all.slice(at);
  }
}
