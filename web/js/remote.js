// SPDX-License-Identifier: MPL-2.0
// An engine that is somewhere else: on the Move, or a headless one on a desk (plat/net/serve.c). To the page this
// is what the audio thread's port is when the engine runs in the browser: it takes the same messages and gives the
// same ones back, so nothing else in the page knows which engine it is talking to. Underneath, each message is one
// binary WebSocket message whose first byte says what it is (the list is at the top of serve.c).
import { opsFrom, pack } from "./cmds.js";

const ascii = (s) => { const u = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) u[i] = s.charCodeAt(i) & 127; return u; };
const join = (...parts) => { const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0)); let at = 0; for (const p of parts) { out.set(p, at); at += p.length; } return out; };

export class RemotePort {
  constructor(url) {
    this.url = url; this.onmessage = null; this.ops = null; this.seq = 0;
    this.focus = { t: 0, c: 0, lc: 0, ls: -1 };
    this.waiting = [];                                  // what was asked before the engine said hello
    this.up = false; this.met = false;                  // connected now; has been connected at all
    this.text = new TextDecoder();
    this.open();
  }
  give(data) { if (this.onmessage) this.onmessage({ data }); }
  open() {
    const ws = this.ws = new WebSocket(this.url);
    ws.binaryType = "arraybuffer";
    ws.onmessage = (e) => this.got(new Uint8Array(e.data));
    ws.onclose = () => {                                // the engine plays on without us: keep asking for it
      if (this.up) this.give({ link: "lost" });
      this.up = false; this.ops = null;
      setTimeout(() => this.open(), 1000);
    };
    ws.onerror = () => {};
  }
  raw(bytes) { if (this.ws.readyState === 1 && this.ops) this.ws.send(bytes); else this.waiting.push(bytes); }
  sendFocus() { const b = new Uint8Array(9), v = new DataView(b.buffer); b[0] = 2; v.setInt16(1, this.focus.t, true); v.setInt16(3, this.focus.c, true); v.setInt16(5, this.focus.lc, true); v.setInt16(7, this.focus.ls, true); this.raw(b); }

  // what the page posts to its engine
  postMessage(m) {
    if (m.k && this.met && !this.up) {                  // the engine is out of reach: a change made now would land late, or not at all. It is not kept
      this.give({ refused: "The engine is not connected. Nothing was changed" });
      return;
    }
    if (m.k) {                                          // a command: the record, then its blob. Its number comes from the engine's own list
      const blob = m.blob ? new Uint8Array(m.blob.buffer || m.blob, m.blob.byteOffset || 0, m.blob.byteLength) : null;
      const later = () => { const b = new Uint8Array(33 + (blob ? blob.length : 0)); b[0] = 1; pack(new DataView(b.buffer), 1, this.ops[m.name], m.flags ?? 1, ++this.seq, m.k); if (blob) b.set(blob, 33); return b; };
      if (this.ops && this.ws.readyState === 1) this.ws.send(later()); else this.waiting.push(later);
    } else if (m.sel) { this.focus.t = m.sel.t; this.focus.c = m.sel.c; this.sendFocus(); }
    else if (m.lock) { this.focus.lc = m.lock.c; this.focus.ls = m.lock.step; this.sendFocus(); }
    else if (m.want === "snapshot") this.raw(new Uint8Array([3]));
    else if (m.save) this.raw(join([4], ascii(String(m.save))));
    else if (m.load) { const why = ascii(String(m.why || "").slice(0, 60)), name = ascii(String(m.name || "").slice(0, 200)); this.raw(join([5, why.length], why, [name.length], name, new Uint8Array(m.load))); }
    else if (m.seq) {                                   // a track's sequencer: STEP and LANES are the engine's; TUMBLE still lives only in a browser's audio thread
      if (m.seq.type === 2) this.give({ refused: "Tumble runs only when the engine is in this browser, for now" });
      else this.postMessage({ name: "SEQ_TYPE", k: { t: m.seq.t, c: -1, dv: -1, pad: -1, a: m.seq.type, b: 0, d: 0, v: 0 } });
    }
    // fresh, ball, tum, clear: the browser engine's own affairs; nothing to say to this one
  }

  // what the engine sends
  got(b) {
    const body = b.subarray(1), str = (u) => this.text.decode(u);
    switch (b[0]) {
      case 129: {                                       // hello: who it is, and the lists of names
        const j = JSON.parse(str(body));
        this.ops = opsFrom(j.cmds); this.up = true; this.met = true;
        this.give({ link: "up", host: j.host, trignames: j.trignames, fninfo: j.fninfo, keynames: j.keynames });
        this.sendFocus();
        for (const w of this.waiting.splice(0)) this.ws.send(typeof w === "function" ? w() : w);
        break;
      }
      case 130: this.give({ snapshot: body.slice(4) }); break;
      case 131: this.give({ delta: body.slice() }); break;
      case 132: this.give(this.tele(b)); break;
      case 133: this.give({ refused: str(body) }); break;
      case 134: { const n = body[0]; this.give({ project: body.slice(1 + n), why: str(body.subarray(1, 1 + n)) }); break; }
      case 135: { const wn = body[1], nn = body[2 + wn]; this.give({ loaded: body[0] === 1, why: str(body.subarray(2, 2 + wn)), name: str(body.subarray(3 + wn, 3 + wn + nn)) }); break; }
    }
  }
  // what moves, unpacked into what the browser engine's thread posts (serve.c, tele)
  tele(b) {
    const buf = b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength);
    let at = 4;
    const f = (n) => { const a = new Float32Array(buf, at, n); at += n * 4; return a; };
    const state = f(176), insgr = f(4), cpu = f(1)[0], live = f(6), scope = f(512), mscope = f(512);
    const lanes = new Uint8Array(buf, at, 128); at += 128;
    const wave = new Uint8Array(buf, at, 132); at += 132;
    const v = new DataView(buf), texts = [];
    for (let i = 0; i < 11; i++) { const n = v.getUint16(at, true); texts.push(this.text.decode(new Uint8Array(buf, at + 2, n))); at += 2 + n; }
    return { state, insgr, cpu: cpu < 0 ? 0 : cpu, live, scope, mscope, lanes, wave, params: texts[0], mix: texts[1], ins: texts.slice(2, 6), fx: texts.slice(6, 10), sound: texts[10],
      seq: new Uint8Array(8), tum: { sides: 5, spin: 0, grav: 0, bounce: 0, a: 0, balls: [] } };
  }
}

// Is this page being served by an engine? Its host answers GET /engine with a line saying who it is; the development
// server, which only serves files, does not. Returns { host } or null.
export async function findEngine() {
  try {
    const r = await fetch("./engine", { cache: "no-store" });
    if (!r.ok) return null;
    const j = await r.json();
    return j && j.feverdream ? j : null;
  } catch { return null; }
}
