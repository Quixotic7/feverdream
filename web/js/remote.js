// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// An engine that is somewhere else: on the Move, or a headless one on a desk (plat/net/serve.c). To the page this
// is what the audio thread's port is when the engine runs in the browser: it takes the same messages and gives the
// same ones back, so nothing else in the page knows which engine it is talking to. Underneath, each message is one
// binary WebSocket message whose first byte says what it is (the list is at the top of serve.c).
// Every command is answered, as the audio thread answers it: { answer: { id, ok, code, result, rev, words } }, from the
// host's 142, or made here when the link is down (code 4). A host of another protocol than PROTO is sent nothing
// (docs/REFACTOR-SPEC.md, phase 1)
import { opsFrom, pack } from "./cmds.js";

const ascii = (s) => { const u = new Uint8Array(s.length); for (let i = 0; i < s.length; i++) u[i] = s.charCodeAt(i) & 127; return u; };
export const PROTO = 4;                                 // serve.c's PROTO this page speaks
const DOWN = "The engine is not connected. Nothing was changed", OLD = "This page is older than the engine it found. Reload the page";
const join = (...parts) => { const out = new Uint8Array(parts.reduce((n, p) => n + p.length, 0)); let at = 0; for (const p of parts) { out.set(p, at); at += p.length; } return out; };

export class RemotePort {
  constructor(url) {
    this.url = url; this.onmessage = null; this.ops = null;
    this.sent = new Set();                              // the ids of commands sent and not yet answered
    this.seen = 0; this.run = 0;                        // the epoch of the project this page has been given (said to the host, serve.c 13), and which launch of the host it was of
    this.old = false; this.epoch = 0;                   // the host speaks another protocol: nothing is sent to it; the project's epoch, from the hello and each snapshot
    this.focus = { t: 0, c: 0 };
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
      for (const id of [...this.sent]) this.no(id, 4, DOWN);     // sent, never answered: the link took them
      setTimeout(() => this.open(), 1000);
    };
    ws.onerror = () => {};
  }
  raw(bytes) { if (this.old) return; if (this.ws.readyState === 1 && this.ops) this.ws.send(bytes); else this.waiting.push(bytes); }
  sayEpoch(e) { const b = new Uint8Array(5); b[0] = 13; new DataView(b.buffer).setUint32(1, e >>> 0, true); this.raw(b); }      // what is sent from here on is for that project
  no(id, code, words) { this.sent.delete(id); this.give({ answer: { id, ok: false, code, result: -1, rev: 0, words } }); }      // an answer made here
  // which track and clip this page looks at, and the stretch of the chosen sample's outline it wants (each end 0..32767; none: the whole)
  sendFocus() { const b = new Uint8Array(9), v = new DataView(b.buffer), f = this.focus; b[0] = 2; v.setInt16(1, f.t, true); v.setInt16(3, f.c | ((f.wp | 0) << 8), true);
    v.setInt16(5, f.wb > f.wa ? Math.round(f.wa * 32767) : 0, true); v.setInt16(7, f.wb > f.wa ? Math.round(f.wb * 32767) : -1, true); this.raw(b); }

  // the effects' pictures on the screen ([slot, size] each), so the host sends them after what moves (serve.c, 8)
  sendFx() { const w = (this.fxw || []).slice(0, 6), b = new Uint8Array(3 + 6 * w.length), v = new DataView(b.buffer); b[0] = 8; b[1] = w.length;
    w.forEach(([s, n], i) => { v.setInt16(2 + i * 6, s, true); v.setInt32(4 + i * 6, n | 0, true); }); v.setInt8(2 + 6 * w.length, this.fxt == null ? -1 : this.fxt);     // (last, a strip chosen: FD_PT_STRIP, or -1; 240)
    if (this.ws.readyState === 1 && this.ops && !this.old) this.ws.send(b); }

  // what the page posts to its engine
  postMessage(m) {
    const id = (m.id ?? 0) >>> 0;
    if (m.k && this.old) return this.no(id, 4, OLD);     // a host this page cannot speak to: nothing is sent
    if ((m.projDo || m.save) && this.met && !this.up) return this.no(0, 4, DOWN);      // (a project opened, forgotten, or the Move left: never kept to be done when it is found again, 599)
    if (m.k && this.met && !this.up) return this.no(id, 4, DOWN);     // the engine is out of reach: a change made now would land late, or not at all. It is not kept
    if (m.k) {                                          // a command: the record, its id in seq, then its blob. Its number comes from the engine's own list
      const blob = m.blob ? new Uint8Array(m.blob.buffer || m.blob, m.blob.byteOffset || 0, m.blob.byteLength) : null;
      const later = () => { const b = new Uint8Array(33 + (blob ? blob.length : 0)); b[0] = 1; pack(new DataView(b.buffer), 1, this.ops[m.name], m.flags ?? 1, id, m.k); if (blob) b.set(blob, 33); this.sent.add(id); return b; };
      later.id = id;
      if (this.ops && this.ws.readyState === 1) this.ws.send(later()); else this.waiting.push(later);
    } else if (m.sel) { this.focus.t = m.sel.t; this.focus.c = m.sel.c; this.focus.wa = m.sel.wa || 0; this.focus.wb = m.sel.wb || 0; this.focus.wp = m.sel.wp || 0; this.sendFocus(); }
    else if (m.fxw) { this.fxw = m.fxw; this.fxt = m.fxt; this.sendFx(); }
    else if (m.projList) this.raw(new Uint8Array([9]));      // the projects kept on the host, please
    else if (m.projDo) this.raw(join([10, m.projDo.what & 255], ascii(String(m.projDo.name || "").slice(0, 60))));     // do this to one (core/ctl.h PROJ_OPEN .. PROJ_DEMO, PROJ_SAFE)
    else if (m.want === "snapshot") this.raw(new Uint8Array([3]));
    else if (m.peaks) { if (this.ws.readyState === 1 && this.ops && !this.old) this.ws.send(new Uint8Array([12, ...m.peaks.flat()])); }      // audio clips' peaks, a track and a clip each (serve.c, 12); not kept while out of reach: the page asks again
    else if (m.save) this.raw(join([4], ascii(String(m.save))));
    else if (m.fm1) { if (this.ws.readyState === 1 && this.ops && !this.old) this.ws.send(join([11], m.fm1)); }      // the FM-1 on this computer (js/fm1relay.js): not kept while the engine is out of reach
    else if (m.leave) this.raw(new Uint8Array([7]));     // leave: Feverdream closes on the Move, and Move comes back
    else if (m.listen) { if (this.ws.readyState === 1 && this.ops && !this.old) this.ws.send(new Uint8Array([6, m.listen.on ? 1 : 0, m.listen.spk ? 1 : 0, m.listen.click ? 1 : 0])); }      // let me hear what the host plays (said again each second while listening)
    else if (m.load) { const why = ascii(String(m.why || "").slice(0, 60)), name = ascii(String(m.name || "").slice(0, 200)); this.raw(join([5, why.length], why, [name.length], name, new Uint8Array(m.load))); }
    // fresh: the browser engine's own affair; nothing to say to this one
  }

  // what the engine sends
  got(b) {
    const body = b.subarray(1), str = (u) => this.text.decode(u);
    switch (b[0]) {
      case 129: {                                       // hello: who it is, and the lists of names
        const j = JSON.parse(str(body));
        this.met = true;
        if (j.proto !== PROTO) {                        // a host of another protocol (a page left open across an update): nothing is sent to it
          this.old = true; this.up = false; this.ops = null;
          for (const w of this.waiting.splice(0)) if (typeof w === "function") this.no(w.id, 4, OLD);
          this.give({ link: "old", host: j.host, proto: j.proto });
          break;
        }
        this.ops = opsFrom(j.cmds); this.up = true; this.epoch = j.epoch >>> 0;
        this.give({ link: "up", host: j.host, run: j.run, epoch: this.epoch, hostProjects: !!j.projects, trignames: j.trignames, fninfo: j.fninfo, keynames: j.keynames });
        this.sendFocus(); this.sendFx();
        if (this.seen) this.sayEpoch(this.run === j.run ? this.seen : 0xffffffff);      // (found again: this page still shows the project it had; of another launch, none of this one's)
        this.run = j.run;
        for (const w of this.waiting.splice(0)) this.ws.send(typeof w === "function" ? w() : w);
        break;
      }
      case 130: { const v = new DataView(body.buffer, body.byteOffset, body.byteLength); this.epoch = v.getUint32(4, true); this.seen = this.epoch; this.sayEpoch(this.epoch); this.give({ snapshot: body.slice(8), epoch: this.epoch, rev: v.getUint32(0, true) }); break; }     // the revision, the epoch, then the project's text
      case 141: this.give({ listenEnd: true }); break;       // the Move took its sound back: this page stops listening
      case 131: this.give({ delta: body.slice() }); break;
      case 132: this.give(this.tele(b)); break;
      case 142: {                                       // a command's answer: seq u32, code u16, result i32, rev u32, then its words (none when done)
        if (body.length < 14) break;
        const v = new DataView(body.buffer, body.byteOffset, body.byteLength), id = v.getUint32(0, true), code = v.getUint16(4, true);
        this.sent.delete(id);
        this.give({ answer: { id, ok: code === 0, code, result: v.getInt32(6, true), rev: v.getUint32(10, true), words: str(body.subarray(14)) } });
        break;
      }
      case 139: try { this.give({ projects: JSON.parse(str(body)) }); } catch {} break;      // the projects kept on the host (serve.c 9, 10)
      case 134: { const n = body[0]; this.give({ project: body.slice(1 + n), why: str(body.subarray(1, 1 + n)) }); break; }
      case 135: { const wn = body[1], nn = body[2 + wn]; this.give({ loaded: body[0] >= 1, notes: body[0], why: str(body.subarray(2, 2 + wn)), name: str(body.subarray(3 + wn, 3 + wn + nn)) }); break; }
      case 143: { const v = new DataView(b.buffer, b.byteOffset, b.byteLength); this.give({ peaks: { t: b[1], c: b[2], n: v.getUint32(5, true), w: b.slice(9, 137) } }); break; }      // one clip's peaks
      case 136: this.give({ catalog: str(body) }); break;
      case 140: this.give({ fm1: body.slice() }); break;       // bytes for the FM-1 on this computer (js/fm1relay.js)
      case 138: this.give({ midiPage: body.slice() }); break;   // a track's notes for a device of this computer (MIDI To): its track, then three bytes, each       // every kind of device there is: once, after hello
      case 137: {                                       // sound: a piece's number, its frames, its rate, then two 16-bit channels
        const v = new DataView(b.buffer, b.byteOffset + 1, 10), frames = v.getUint16(4, true), at = b.byteOffset + 11;
        if (b.byteLength >= 11 + frames * 4) this.give({ sound: new Int16Array(b.buffer.slice(at, at + frames * 4)), seq: v.getUint32(0, true), rate: v.getUint32(6, true) });
        break;
      }
    }
  }
  // what moves, unpacked into what the browser engine's thread posts (serve.c, tele)
  tele(b) {
    const buf = b.buffer.slice(b.byteOffset, b.byteOffset + b.byteLength);
    let at = 4;
    const f = (n) => { const a = new Float32Array(buf, at, n); at += n * 4; return a; };
    const state = f(212), insgr = f(4), cpu = f(1)[0], live = f(36), res = f(12), scope = f(512), mscope = f(512), tum = f(50);     // (state: the strips' 24 after the tracks', part 36)
    const lanes = new Uint8Array(buf, at, 256); at += 256;        // thirty-two lanes, eight bytes each
    const wave = new Uint8Array(buf, at, 132); at += 132;
    const mview = at + 96 <= buf.byteLength ? new Float32Array(buf, at, 24) : new Float32Array(24);       // MULTI's picture
    at += 96;
    const eview = at + 248 <= buf.byteLength ? new Float32Array(buf, at, 62) : new Float32Array(62);      // ELASTICAT's, after it
    at += 248;
    const now = at + 1156 <= buf.byteLength ? new Uint8Array(buf, at, 1156) : null;      // what is played, after that
    at += 1156;
    let mon = null;                                     // the MONITORs among the track's MIDI effects, last: a byte of places, then each one's list (view.c, w_monitor)
    if (at + 4 <= buf.byteLength) {
      const ZM = 32 + 12 * 64, bits = new Uint8Array(buf, at, 1)[0];
      mon = new Uint8Array(4 + 4 * ZM); mon[0] = bits; at += 4;
      for (let i = 0; i < 4; i++) if (bits >> i & 1 && at + ZM <= buf.byteLength) { mon.set(new Uint8Array(buf, at, ZM), 4 + i * ZM); at += ZM; }
    }
    const zv = at + 208 <= buf.byteLength ? new Uint8Array(buf, at, 208).slice() : null;      // what each MIDI effect that plays by itself is doing (view.c, w_zview)
    at += 208;
    const mv = at + 32 <= buf.byteLength ? new Uint8Array(buf, at, 32).slice() : null;       // and each modulator (view.c, w_modview: 4 bytes a slot)
    at += 32;
    // last, the track's instrument's own picture, for those the engine draws (view.c, w_tele; docs/DEVICES-PLAN.md 9.4):
    // a byte saying whose (1 EVIL GENIUS, 2 STRUM, 3 WAVES), three that say what a note's shape does on the track (js/model.js, shapeHere; 0 from a host from before 809), then its numbers
    const kind = at + 4 <= buf.byteLength ? new Uint8Array(buf, at, 1)[0] : 0, pic = (n) => { const a = at + n * 4 <= buf.byteLength ? new Float32Array(buf, at, n).slice() : null; at += n * 4; return a; };
    const sh = at + 4 <= buf.byteLength ? new Uint8Array(buf, at + 1, 3).slice() : null;
    at += 4;
    const evview = kind === 1 ? pic(385) : null, sview = kind === 2 ? pic(1 + 6 + 6 * 28 + 2) : null, sshapes = kind === 2 ? pic(121 * 7) : null, wview = kind === 3 ? pic(1 + 2 * (5 + 128 + 12 * 64)) : null;
    // then the effects' pictures asked for (view.c, w_tele_fx): a count, then each one's slot, size and numbers
    const fxv = {};
    if (at + 4 <= buf.byteLength) {
      const dv = new DataView(buf), cnt = dv.getInt32(at, true); at += 4;
      for (let i = 0; i < cnt && at + 8 <= buf.byteLength; i++) {
        const s = dv.getInt32(at, true), k = dv.getInt32(at + 4, true); at += 8;
        if (k > 0 && at + k * 4 <= buf.byteLength) fxv[s] = new Float32Array(buf, at, k).slice();
        at += k * 4;
      }
    }
    const snow = at + 1156 <= buf.byteLength ? new Uint8Array(buf, at, 1156).slice() : null;     // a chosen strip's locked values now, after its pictures (view.c, w_tele_fx; 240)
    const smv = at + 1156 + 36 <= buf.byteLength ? new Uint8Array(buf, at + 1156, 36).slice() : null;     // .. and what its modulators are doing (248)
    // last of all, notes being recorded onto the timeline (view.c, w_rtl; 721): four numbers. How much is left says whether they are there: a host from before sends
    // none after the pictures, or after a strip's 1192 bytes, and nothing is being recorded as far as this page knows
    const left = buf.byteLength - at, end = left >= 1192 ? at + 1192 : left >= 1156 ? at + 1156 : at;
    const rtl = end + 16 <= buf.byteLength ? new Float32Array(buf.slice(end, end + 16)) : new Float32Array([-1, 0, 0, 0]);
    return { state, rtl, insgr, cpu: cpu < 0 ? 0 : cpu, live, res, scope, mscope, lanes, wave, tum, mview, eview, now, mon, zv, mv, evview, sview, sshapes, wview, sh, fxv, snow, smv };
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
