// SPDX-License-Identifier: MPL-2.0
// The audio thread: Feverdream's core (fd.wasm, plat/web/web.c) rendering blocks of 128. The page sends commands as
// { name, k, blob, flags } (js/cmds.js, core/cmd.def), its selection as { sel: { t, c } }, the step whose locks to
// show as { lock: { c, step } }, and a track's sequencer as { seq: { t, type } };
// The project goes back to the page as { snapshot } (its file's text, whole) and then as { delta } (the pieces that
// changed); about thirty times a second this also posts what moves: the clock, playheads, meters, scopes, and the
// chosen track's device values as the engine words them. A command the engine refuses is posted back as
// { refused: its reason }.
//
// A track's sequencer is a device with a type: 0 STEP and 1 LANES play the track's clips (the core's sequencer),
// 2 TUMBLE is here for now: notes dropped into a turning polygon, each sounding when it strikes a wall. It is not in
// the core yet, so it is not saved and the Move would not have it.
const DT = 128 / 44100, R = 0.07;       // a block in seconds; a note's radius, the polygon's being 1

class Tumble {
  constructor() { this.sides = 5; this.spin = 0.12; this.grav = 1.6; this.bounce = 0.92; this.a = 0; this.balls = []; }
  add(pitch) {
    if (this.balls.length >= 12) this.balls.shift();
    const k = this.balls.length;
    this.balls.push({ x: (k % 3 - 1) * 0.2, y: -0.2, vx: 0.4 - (k % 4) * 0.25, vy: 0, pitch, hit: 0, wait: 0 });
  }
  step(on, off) {                       // one block: on(pitch, vel) and off(pitch) sound the track
    const n = this.sides, w = this.spin * 2 * Math.PI;
    this.a += w * DT;
    for (const b of this.balls) {
      b.vy += this.grav * DT;
      b.x += b.vx * DT; b.y += b.vy * DT;
      if (b.hit > 0 && --b.hit === 0) off(b.pitch);
      if (b.wait > 0) b.wait--;
      for (let i = 0; i < n; i++) {
        const m = this.a + (i + 0.5) * 2 * Math.PI / n, nx = -Math.cos(m), ny = -Math.sin(m);     // the wall's inward normal
        const d = b.x * nx + b.y * ny + Math.cos(Math.PI / n);                                    // how far inside it
        if (d >= R) continue;
        const wx = -w * b.y, wy = w * b.x;                                                        // the wall's own speed there
        const rv = (b.vx - wx) * nx + (b.vy - wy) * ny;
        b.x += (R - d) * nx; b.y += (R - d) * ny;
        if (rv >= 0) continue;
        b.vx -= (1 + this.bounce) * rv * nx; b.vy -= (1 + this.bounce) * rv * ny;
        if (b.wait === 0 && -rv > 0.25) {
          if (b.hit > 0) off(b.pitch);
          on(b.pitch, Math.max(30, Math.min(127, Math.round(50 - rv * 45))));
          b.hit = 40; b.wait = 24;      // sounds for 116 ms; not again for 70
        }
      }
      const sp = Math.hypot(b.vx, b.vy);
      if (sp > 4) { b.vx *= 4 / sp; b.vy *= 4 / sp; }
    }
  }
  silence(off) { for (const b of this.balls) if (b.hit > 0) { b.hit = 0; off(b.pitch); } }
}

const K = (t = -1, c = -1, a = 0, b = 0, d = 0, v = 0) => ({ t, c, dv: -1, pad: -1, a, b, d, v });

class Feverdream extends AudioWorkletProcessor {
  constructor(o) {
    super();
    this.x = new WebAssembly.Instance(new WebAssembly.Module(o.processorOptions.wasm), {}).exports;
    this.x._initialize();
    this.x.w_init();
    this.sel = { t: 0, c: 0 };
    this.n = 0;
    this.state = new Float32Array(176);
    this.busy = 0; this.blocks = 0; this.cpu = 0;
    this.seq = new Uint8Array(8);
    this.tum = Array.from({ length: 8 }, () => new Tumble());
    for (let t = 0; t < 8; t++) if (new Float32Array(this.x.memory.buffer, this.x.w_state(), 176)[16 + t * 20] === 2) this.seq[t] = 1;
    this.ops = {};                                      // the engine's own list of commands: name to number
    for (const line of this.str(this.x.w_cmds()).split("\n")) { const [n, name] = line.split("|"); if (name) this.ops[name] = +n; }
    this.cseq = 0;
    this.port.onmessage = (e) => {
      const d = e.data, x = this.x;
      if (d.sel) this.sel = d.sel;
      else if (d.k) this.cmd(d.name, d.k, d.blob, d.flags);
      else if (d.lock) x.w_lockstep(d.lock.c, d.lock.step);
      else if (d.want === "snapshot") this.tell(true);
      else if (d.seq) {
        const { t, type } = d.seq;
        if (this.seq[t] === 2) this.tum[t].silence((p) => this.pad(t, p, 0));
        this.seq[t] = type;
        this.cmd("SEQ_TYPE", K(t, -1, type === 1 ? 1 : 0));    // LANES is the core's; under TUMBLE the clips rest
        if (type === 2) this.cmd("LAUNCH", K(t, -1));           // the clips rest while the polygon plays
      } else if (d.save) {                           // the project as its file's text, back to the page
        const ptr = x.w_save(), n = x.w_savelen();
        if (ptr && n) this.port.postMessage({ project: new Uint8Array(x.memory.buffer, ptr, n).slice(), why: d.save });
      } else if (d.load) {                           // a project file from the page
        const ok = this.cmd("PROJECT_LOAD", K(), d.load, 1, true) === 1;
        if (ok) this.fresh();
        this.port.postMessage({ loaded: ok, name: d.name, why: d.why });
      } else if (d.fresh) this.fresh();
      else if (d.ball) this.tum[d.ball.t].add(d.ball.pitch);
      else if (d.tum) Object.assign(this.tum[d.tum.t], d.tum.set);
      else if (d.clear !== undefined) { this.tum[d.clear].silence((p) => this.pad(d.clear, p, 0)); this.tum[d.clear].balls = []; }
    };
    this.port.postMessage({ trignames: this.str(this.x.w_trignames()), fninfo: this.str(this.x.w_fninfo()), keynames: this.str(this.x.w_keynames()) });
    this.tell(true);
  }

  // A command into the engine: the 32 bytes of core/cmd.h's record (the layout js/cmds.js packs; an audio thread
  // cannot be relied on to import it), its blob if it has one, then w_cmd. Returns what the command gave back, or
  // -1 when it was refused, which the page is told unless quiet.
  cmd(name, k, blob, flags = 1, quiet = false) {
    const x = this.x, n = blob ? blob.byteLength : 0, bp = n ? x.w_blob(n) : 0;       // may grow the memory: views are made after it
    if (n && !bp) return -1;
    if (n) new Uint8Array(x.memory.buffer, bp, n).set(blob);
    const at = x.w_cmdbuf(), v = new DataView(x.memory.buffer);
    v.setUint16(at, this.ops[name], true); v.setUint16(at + 2, flags, true); v.setUint32(at + 4, ++this.cseq >>> 0, true);
    v.setInt16(at + 8, k.t, true); v.setInt16(at + 10, k.c, true); v.setInt16(at + 12, k.dv, true); v.setInt16(at + 14, k.pad, true);
    v.setInt32(at + 16, k.a | 0, true); v.setInt32(at + 20, k.b | 0, true); v.setInt32(at + 24, k.d | 0, true); v.setFloat32(at + 28, k.v, true);
    if (x.w_cmd(at, bp, n) === 1) return new DataView(x.memory.buffer).getInt32(x.w_reply() + 8, true);
    if (!quiet) this.port.postMessage({ refused: this.str(x.w_reply() + 12), cmd: name });
    return -1;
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
      this.port.postMessage({ snapshot: s }, [s.buffer]);
    }
  }

  fresh() {                               // a new or opened project: each track's sequencer as the core has it, no notes tumbling
    for (let t = 0; t < 8; t++) { this.seq[t] = this.x.w_seqof(t) === 1 ? 1 : 0; this.tum[t] = new Tumble(); }
    this.sel = { t: 0, c: 0 };
  }

  str(p) {                                // no TextDecoder on this thread
    const u = new Uint8Array(this.x.memory.buffer);
    let s = "";
    for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]);
    return s;
  }

  process(_, outputs) {
    const o = outputs[0], x = this.x, playing = this.state[0] > 0, began = Date.now();
    for (let t = 0; t < 8; t++) {
      if (this.seq[t] !== 2) continue;
      if (playing && !(this.state[16 + t * 20 + 14] & 1)) this.tum[t].step((p, v) => this.pad(t, p, v), (p) => this.pad(t, p, 0));
      else this.tum[t].silence((p) => this.pad(t, p, 0));
    }
    const f = new Float32Array(x.memory.buffer, x.w_render(128), 256);
    o[0].set(f.subarray(0, 128));
    if (o[1]) o[1].set(f.subarray(128, 256));
    // how busy this thread is: the clock here is coarse (a millisecond), so it is summed over about a second of blocks
    this.busy += Date.now() - began;
    if (++this.blocks >= 344) { this.cpu = this.busy / (344 * DT * 1000); this.busy = 0; this.blocks = 0; }
    if (++this.n >= 11) {                 // 11 blocks of 128 at 44.1 kHz: 32 ms
      this.n = 0;
      const { t, c } = this.sel;
      this.tell(false);                   // what changed in the project since the last look (this may grow the memory: views are made after it)
      const mem = x.memory.buffer;
      const state = this.state = new Float32Array(mem, x.w_state(), 176).slice();
      const T = this.tum[t];
      this.port.postMessage({ state, insgr: new Float32Array(mem, x.w_insgr(t), 4).slice(), cpu: this.cpu, lanes: new Uint8Array(mem, x.w_lanes(t, c), 128).slice(),
        params: this.str(x.w_params(t, 2)), mix: this.str(x.w_params(t, 3)), seq: this.seq.slice(),
        sound: this.str(x.w_sound(t)), scope: new Float32Array(mem, x.w_scope(t), 512).slice(), mscope: new Float32Array(mem, x.w_scope(8), 512).slice(),
        live: new Float32Array(mem, x.w_live(t), 6).slice(), wave: new Uint8Array(mem, x.w_wave(t), 132).slice(), ins: [4, 5, 10, 11].map((dv) => this.str(x.w_params(t, dv))), fx: [6, 7, 8, 9].map((dv) => this.str(x.w_params(0, dv))),
        tum: { sides: T.sides, spin: T.spin, grav: T.grav, bounce: T.bounce, a: T.a, balls: T.balls.map((b) => [b.x, b.y, b.pitch, b.hit]) } });
    }
    return true;
  }
}
registerProcessor("feverdream", Feverdream);
