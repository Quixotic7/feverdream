// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The audio thread: Feverdream's core (fd.wasm, plat/web/web.c) rendering blocks of 128. The page sends commands as
// { name, k, blob, flags } (js/cmds.js, core/cmd.def) and its selection as { sel: { t, c } }.
// The project goes back to the page as { snapshot } (its file's text, whole) and then as { delta } (the pieces that
// changed); about thirty times a second this also posts what moves: the clock, playheads, meters, scopes. Nothing
// of the project is in that: the page words its devices' values itself, from its copy and the catalog it is sent
// once. Every command is answered, done or refused, as { answer: { id, ok, code, result, rev, words } }: id is the one
// the page gave it (0 when it gave none), code core/cmd.h's (0 done, 2 a clip being recorded into, 3 the kit stays on,
// 1 any other refusal), words the engine's reason when refused (docs/REFACTOR-SPEC.md, phase 1). Each { snapshot }
// carries the project's epoch: it changes when the project is replaced (opened, made new, the demo, a file loaded)
import { startEngine } from "./extdev.js";

const DT = 128 / 44100;                 // a block in seconds

const K = (t = -1, c = -1, a = 0, b = 0, d = 0, v = 0) => ({ t, c, dv: -1, pad: -1, a, b, d, v });

class Feverdream extends AudioWorkletProcessor {
  constructor(o) {
    super();
    // the engine, the four calls it takes for devices from outside, and each device module the page found (js/extdev.js)
    this.ext = startEngine(new WebAssembly.Module(o.processorOptions.wasm), o.processorOptions.devices || []);
    this.x = this.ext.x;
    this.sel = { t: 0, c: 0 }; this.peaks = [];
    this.fxw = [];
    this.n = 0;
    this.state = new Float32Array(180);
    this.busy = 0; this.blocks = 0; this.cpu = 0;
    this.late = 0; this.got = 0; this.gps = 0;        // blocks that took longer than they last, since it began; the page's messages, and a second's of them (7.5)
    this.ops = {};                                      // the engine's own list of commands: name to number
    for (const line of this.str(this.x.w_cmds()).split("\n")) { const [n, name] = line.split("|"); if (name) this.ops[name] = +n; }
    this.port.onmessage = (e) => {
      const d = e.data, x = this.x;
      this.got++;
      if (d.sel) this.sel = d.sel;
      if (d.fxw) { this.fxw = d.fxw; this.fxt = d.fxt === undefined ? -1 : d.fxt; }     // (fxt: a strip's pictures, FD_PT_STRIP; -1 the chosen track's)      // the basics' panels on the screen, [slot, n] each: only these are asked for (docs/DEVICES-PLAN.md 10)
      else if (d.big) this.big = d.big;             // the stretch ELASTICAT's large view shows: its outline is sent too
      else if (d.k) this.cmd(d.name, d.k, d.blob, d.flags, d.id);
      else if (d.want === "snapshot") this.tell(true);
      else if (d.peaks) this.peaks.push(...d.peaks);      // audio clips' peaks, [t, c] each: one at each look (561)
      else if (d.save) {                           // the project as its file's text, back to the page
        const ptr = x.w_save(), n = x.w_savelen();
        if (ptr && n) this.port.postMessage({ project: new Uint8Array(x.memory.buffer, ptr, n).slice(), why: d.save });
      } else if (d.load) {                           // a project file from the page
        const res = this.cmd("PROJECT_LOAD", K(), d.load, 1, 0, true), ok = res >= 1;
        if (ok) this.fresh();
        this.port.postMessage({ loaded: ok, notes: ok ? res : 0, name: d.name, why: d.why });     // notes: what could not be brought across as it was (core/cmd.def, PROJECT_LOAD)
      } else if (d.fresh) this.fresh();
      else if (d.sound) {                            // a place's sound, for the page to keep its own copy of: what was just recorded
        const p = x.w_sound(d.sound.t, d.sound.slot), n = p ? x.w_soundlen(d.sound.t, d.sound.slot) : 0;
        const pr = n ? x.w_soundr(d.sound.t, d.sound.slot) : 0, data = new Float32Array(n * (pr ? 2 : 1));       // two channels: the right's frames after the left's
        if (n) data.set(new Float32Array(x.memory.buffer, p, n));
        if (pr) data.set(new Float32Array(x.memory.buffer, pr, n), n);
        this.port.postMessage({ sound: { ...d.sound, data, ch: pr ? 2 : 1 } }, [data.buffer]);
      } else if (d.multi) this.multi(d.multi);
      else if (d.device) {                           // another device from outside, while it runs: registered, and the catalog sent again
        const n0 = this.ext.refused.length, made = this.ext.add(d.device, d.name || "the device");
        this.port.postMessage({ catalog: this.str(x.w_catalog()), devices: { loaded: this.ext.loaded.slice(-made || this.ext.loaded.length), refused: this.ext.refused.slice(n0), added: made } });
      }
    };
    this.port.postMessage({ trignames: this.str(this.x.w_trignames()), fninfo: this.str(this.x.w_fninfo()), keynames: this.str(this.x.w_keynames()), catalog: this.str(this.x.w_catalog()),
      devices: { loaded: this.ext.loaded, refused: this.ext.refused, added: 0 } });
    this.tell(true);
  }

  // A command into the engine: the 32 bytes of core/cmd.h's record (the layout js/cmds.js packs; an audio thread
  // cannot be relied on to import it), its blob if it has one, then w_cmd. The page's id rides in the record's seq. Returns
  // what the command gave back, or -1 when it was refused; either way the page is sent its answer, read from w_reply
  // (plat/web/web.c: seq +0, rev +4, result +8, code +12, the words +16)
  // own: a command the audio thread runs itself (PROJECT_LOAD, for { load }), answered by { loaded } alone and by no { answer }
  cmd(name, k, blob, flags = 1, id = 0, own = false) {
    const x = this.x, n = blob ? blob.byteLength : 0, bp = n ? x.w_blob(n) : 0;       // may grow the memory: views are made after it
    if (n && !bp) { if (!own) this.port.postMessage({ answer: { id: id >>> 0, ok: false, code: 1, result: -1, rev: 0, words: "" } }); return -1; }      // (no room for its blob: refused, without words, as before)
    if (n) new Uint8Array(x.memory.buffer, bp, n).set(blob);
    const at = x.w_cmdbuf(), v = new DataView(x.memory.buffer);
    v.setUint16(at, this.ops[name], true); v.setUint16(at + 2, flags, true); v.setUint32(at + 4, id >>> 0, true);
    v.setInt16(at + 8, k.t, true); v.setInt16(at + 10, k.c, true); v.setInt16(at + 12, k.dv, true); v.setInt16(at + 14, k.pad, true);
    v.setInt32(at + 16, k.a | 0, true); v.setInt32(at + 20, k.b | 0, true); v.setInt32(at + 24, k.d | 0, true); v.setFloat32(at + 28, k.v, true);
    const ok = x.w_cmd(at, bp, n) === 1, rp = x.w_reply(), r = new DataView(x.memory.buffer);
    const result = r.getInt32(rp + 8, true);
    if (!own) this.port.postMessage({ answer: { id: id >>> 0, ok, code: ok ? 0 : r.getInt32(rp + 12, true), result, rev: r.getUint32(rp + 4, true), words: ok ? "" : this.str(rp + 16) } });
    return ok ? result : -1;
  }
  // MULTI's instrument, handed over by the page a piece at a time (core/multi.h): its text, which says what recordings
  // it names; each of those as frames; then it is made the track's. drop: the track holds none.
  multi(m) {
    const x = this.x, blob = (b) => { const p = x.w_blob(b.byteLength); if (p) new Uint8Array(x.memory.buffer, p, b.byteLength).set(new Uint8Array(b.buffer, b.byteOffset, b.byteLength)); return p; };
    if (m.text) {
      const n = blob(m.text) ? x.w_multi_begin(m.t, m.kind, m.text.byteLength) : -1, want = [];
      for (let i = 0; i < n; i++) want.push(this.str(x.w_multi_want(m.t, i)));
      this.port.postMessage({ multi: { ask: m.ask, n, want, why: n < 0 ? this.str(x.w_multi_why()) : "" } });
    } else if (m.put) this.port.postMessage({ multi: { ask: m.ask, ok: blob(m.put) ? x.w_multi_put(m.t, m.i, m.frames, m.ch, m.rate) : 0 } });
    else if (m.commit) this.port.postMessage({ multi: { ask: m.ask, ok: x.w_multi_commit(m.t) } });
    else if (m.drop) x.w_multi_drop(m.t);
  }
  pad(t, pitch, vel) { this.cmd("PAD", K(t, -1, pitch, vel)); }

  // The project to the page. The page holds its own copy (js/model.js): it is sent the whole project once, as its
  // file's text, and after that only the pieces that changed (core/store.c's delta). When the engine says everything
  // changed (a new, opened or undone project) the whole is sent again.
  tell(whole) {
    const x = this.x, dp = x.w_delta(), n = dp ? x.w_deltalen() : 0;
    if (n && !whole) {
      const d = new Uint8Array(x.memory.buffer, dp, n).slice();
      if (n < 64 && String.fromCharCode(...d).includes('"all":1')) whole = true;
      else this.port.postMessage({ delta: d }, [d.buffer]);
    }
    if (whole) {
      const p = x.w_save(), s = new Uint8Array(x.memory.buffer, p, x.w_savelen()).slice();
      this.port.postMessage({ snapshot: s, epoch: x.w_epoch() >>> 0, rev: x.w_rev() >>> 0 }, [s.buffer]);      // (rev: the revision it stands at, as a delta's)
    }
  }

  wave2(t, c) {                           // 512 columns of the stretch the large view shows, a quarter at a time
    const x = this.x, o = new Uint8Array(512), A = this.big.a, B = this.big.b;
    for (let q = 0; q < 4; q++) {
      const a = Math.round((A + (B - A) * q / 4) * 32767), b = Math.round((A + (B - A) * (q + 1) / 4) * 32767);
      if (b > a) o.set(new Uint8Array(x.memory.buffer, x.w_wave_in(t, c, a, b), 132).subarray(4), q * 128);
    }
    return o;
  }
  fresh() { this.sel = { t: 0, c: 0 }; }      // a new or opened project: the page looks at its first clip again

  str(p) {                                // no TextDecoder on this thread
    const u = new Uint8Array(this.x.memory.buffer);
    let s = "";
    for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]);
    return s;
  }

  process(inputs, outputs) {
    const o = outputs[0], x = this.x, began = Date.now(), inp = inputs[0];
    if (inp && inp[0] && inp[0].length >= 128) {      // the input, when the page has connected one: for the recorder. One side alone is both sides
      const g = new Float32Array(x.memory.buffer, x.w_in(), 256);
      g.set(inp[0].subarray(0, 128)); g.set((inp[1] || inp[0]).subarray(0, 128), 128);
    }
    const f = new Float32Array(x.memory.buffer, x.w_render(128), 256);
    o[0].set(f.subarray(0, 128));
    if (o[1]) o[1].set(f.subarray(128, 256));
    const nm = x.w_midioutn();              // notes on their way out as MIDI: to the page, which has the ports, with the time this block begins
    if (nm) { const q = new Uint16Array(x.memory.buffer, x.w_midiout(), nm * 5).slice(); this.port.postMessage({ midi: q, at: currentTime }, [q.buffer]); }
    // how busy this thread is: the clock here is coarse (a millisecond), so it is summed over about a second of blocks
    const took = Date.now() - began;
    this.busy += took;
    if (took > DT * 1000) this.late++;          // (a millisecond's clock: one that read 3 ms or more took longer than the 2.9 it lasts)
    if (++this.blocks >= 344) { this.cpu = this.busy / (344 * DT * 1000); this.gps = this.got / (344 * DT); this.busy = 0; this.blocks = 0; this.got = 0; }
    if (++this.n >= 11) {                 // 11 blocks of 128 at 44.1 kHz: 32 ms
      this.n = 0;
      const { t, c } = this.sel;
      x.w_rec_settle();                   // a recording that has ended is put away here: there is no other thread in a page's engine
      if (this.peaks.length && x.w_peaks) {
        const [t2, c2] = this.peaks.shift(), p = new Uint8Array(x.memory.buffer, x.w_peaks(t2, c2), 132).slice();
        this.port.postMessage({ peaks: { t: t2, c: c2, n: new DataView(p.buffer).getUint32(0, true), w: p.slice(4) } });
      }
      this.tell(false);                   // what changed in the project since the last look (this may grow the memory: views are made after it)
      const mem = x.memory.buffer;
      const state = this.state = new Float32Array(mem, x.w_state(), 212).slice();     // (188 the tracks' and the transport's; then 8 a strip, part 36)
      const fxv = {};
      if (x.w_fxview) for (const [s, n] of this.fxw) { const ptr = x.w_fxview(this.fxt >= 0 ? this.fxt : t, s, n), k = ptr ? new Float32Array(mem, ptr, 1)[0] : 0; if (k > 0) fxv[s] = new Float32Array(mem, ptr + 4, k).slice(); }
      this.port.postMessage({ state, rtl: x.w_rtl ? new Float32Array(mem, x.w_rtl(), 4).slice() : new Float32Array([-1, 0, 0, 0]), fxv, snow: this.fxt >= 10 && x.w_snow ? new Uint8Array(mem, x.w_snow(this.fxt - 10), 1156).slice() : null, smv: this.fxt >= 10 && x.w_modview ? new Uint8Array(mem, x.w_modview(8 + this.fxt - 10), 36).slice() : null, insgr: new Float32Array(mem, x.w_insgr(t), 4).slice(), cpu: this.cpu, late: this.late, gps: this.gps, lanes: new Uint8Array(mem, x.w_lanes(t, c), 256).slice(),
        tum: new Float32Array(mem, x.w_tumble(t), 50).slice(), mview: new Float32Array(mem, x.w_multi(t), 24).slice(), zs: x.w_zones ? new Int32Array(mem, x.w_zones(t), 5).slice() : null, now: x.w_now ? new Uint8Array(mem, x.w_now(t), 1156).slice() : null, mon: x.w_monitor ? new Uint8Array(mem, x.w_monitor(t), 4 + 4 * 800).slice() : null, zv: x.w_zview ? new Uint8Array(mem, x.w_zview(t), 208).slice() : null, mv: x.w_modview ? new Uint8Array(mem, x.w_modview(t), 32).slice() : null, sh: x.w_shapehere ? new Uint8Array(mem, x.w_shapehere(t), 3).slice() : null, eview: x.w_elasti ? new Float32Array(mem, x.w_elasti(t), 62).slice() : new Float32Array(62), wview: x.w_waves ? new Float32Array(mem, x.w_waves(t), 1 + 2 * (5 + 128 + 12 * 64)).slice() : null, wthumbs: x.w_wthumbs ? new Float32Array(mem, x.w_wthumbs(t), 56 * 32).slice() : null, sview: x.w_strum ? new Float32Array(mem, x.w_strum(t), 1 + 6 + 6 * 28 + 2).slice() : null, sshapes: x.w_stshapes ? new Float32Array(mem, x.w_stshapes(t), 121 * 7).slice() : null, evview: x.w_evil ? new Float32Array(mem, x.w_evil(t), 385).slice() : null, scope: new Float32Array(mem, x.w_scope(t), 512).slice(), mscope: new Float32Array(mem, x.w_scope(8), 512).slice(),
        live: new Float32Array(mem, x.w_live(t, c), 36).slice(), res: new Float32Array(mem, x.w_res(), 12).slice(), wave: new Uint8Array(mem, (x.w_wave_place && x.w_wave_place((this.sel.wp | 0) - 1), x.w_wave_in)(t, c, this.sel.wb > this.sel.wa ? Math.round(this.sel.wa * 32767) : 0, this.sel.wb > this.sel.wa ? Math.round(this.sel.wb * 32767) : -1), 132).slice(), wave2: this.big && this.big.b > this.big.a && x.w_elasti ? this.wave2(t, c) : null });
    }
    return true;
  }
}
registerProcessor("feverdream", Feverdream);
