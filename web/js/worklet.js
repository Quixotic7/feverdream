// SPDX-License-Identifier: MPL-2.0
// The audio thread: Feverdream's core (fd.wasm, plat/web/web.c) rendering blocks of 128. The page sends commands as
// { f: "w_...", a: [...] }, its selection as { sel: { t, c } }, a track's sequencer as { seq: { t, type } }, and a
// decoded sound file as { sample: { t, slot, data, name } };
// about thirty times a second this posts back what the page draws from.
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
    this.port.onmessage = (e) => {
      const d = e.data, x = this.x;
      if (d.sel) this.sel = d.sel;
      else if (d.seq) {
        const { t, type } = d.seq;
        if (this.seq[t] === 2) this.tum[t].silence((p) => x.w_pad(t, p, 0));
        this.seq[t] = type;
        x.w_seqtype(t, type === 1 ? 1 : 0);          // LANES is the core's; under TUMBLE the clips rest
        if (type === 2) x.w_launch(t, -1);            // the clips rest while the polygon plays
      } else if (d.sample) {                         // a file the page decoded: into the core's own memory, then handed over
        const { t, slot, data, name } = d.sample, ptr = x.w_alloc(data.length);
        if (!ptr) return;
        new Float32Array(x.memory.buffer, ptr, data.length).set(data);
        const nb = new Uint8Array(x.memory.buffer, x.w_namebuf(), 24);
        nb.fill(0);
        for (let i = 0; i < 23 && i < name.length; i++) nb[i] = name.charCodeAt(i) & 127;
        x.w_sample(t, slot, ptr, data.length);
      } else if (d.rename) {                         // a track's new name: through the name buffer
        const nb = new Uint8Array(x.memory.buffer, x.w_namebuf(), 24), name = d.rename.name;
        nb.fill(0);
        for (let i = 0; i < 11 && i < name.length; i++) nb[i] = name.charCodeAt(i) & 127;
        if (d.rename.scene !== undefined) x.w_scenename(d.rename.scene); else if (d.rename.clip !== undefined) x.w_clipname(d.rename.t, d.rename.clip); else x.w_rename(d.rename.t);
      } else if (d.save) {                           // the project as its file's text, back to the page
        const ptr = x.w_save(), n = x.w_savelen();
        if (ptr && n) this.port.postMessage({ project: new Uint8Array(x.memory.buffer, ptr, n).slice(), why: d.save });
      } else if (d.load) {                           // a project file from the page: into the core's memory, then read
        const ptr = x.w_alloc((d.load.length >> 2) + 2);
        if (!ptr) return;
        new Uint8Array(x.memory.buffer, ptr, d.load.length).set(d.load);
        const ok = x.w_load(ptr, d.load.length);
        if (ok) this.fresh();
        this.port.postMessage({ loaded: ok, name: d.name, why: d.why });
      } else if (d.fresh) this.fresh();
      else if (d.ball) this.tum[d.ball.t].add(d.ball.pitch);
      else if (d.tum) Object.assign(this.tum[d.tum.t], d.tum.set);
      else if (d.clear !== undefined) { this.tum[d.clear].silence((p) => x.w_pad(d.clear, p, 0)); this.tum[d.clear].balls = []; }
      else if (typeof d.f === "string" && d.f.startsWith("w_") && typeof x[d.f] === "function") x[d.f](...d.a);
    };
    this.port.postMessage({ names: this.str(this.x.w_names()).trim().split("\n"), trignames: this.str(this.x.w_trignames()), fninfo: this.str(this.x.w_fninfo()), keynames: this.str(this.x.w_keynames()) });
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
      if (playing && !(this.state[16 + t * 20 + 14] & 1)) this.tum[t].step((p, v) => x.w_pad(t, p, v), (p) => x.w_pad(t, p, 0));
      else this.tum[t].silence((p) => x.w_pad(t, p, 0));
    }
    const f = new Float32Array(x.memory.buffer, x.w_render(128), 256);
    o[0].set(f.subarray(0, 128));
    if (o[1]) o[1].set(f.subarray(128, 256));
    // how busy this thread is: the clock here is coarse (a millisecond), so it is summed over about a second of blocks
    this.busy += Date.now() - began;
    if (++this.blocks >= 344) { this.cpu = this.busy / (344 * DT * 1000); this.busy = 0; this.blocks = 0; }
    if (++this.n >= 11) {                 // 11 blocks of 128 at 44.1 kHz: 32 ms
      this.n = 0;
      const { t, c } = this.sel, mem = x.memory.buffer;
      const state = this.state = new Float32Array(mem, x.w_state(), 176).slice();
      const sp = x.w_steps(t, c), head = new Uint8Array(mem, sp, 4), len = head[0] | head[1] << 8;
      const steps = new Uint8Array(mem, sp, 4 + len * 4).slice();
      const rows = new Uint8Array(16 * 16);                 // a kit's lanes: pad by step, the first page
      if (state[16 + t * 20] === 2)
        for (let r = 0; r < 16; r++) for (let s = 0; s < 16 && s < len; s++) rows[r * 16 + s] = x.w_has(t, c, s, 36 + r);
      const T = this.tum[t];
      const rp = x.w_roll(t, c), rh = new Uint8Array(mem, rp, 4), roll = new Uint8Array(mem, rp, 4 + (rh[2] | rh[3] << 8) * 4).slice();     // every note, for the clip editor
      this.port.postMessage({ state, steps, rows, roll, at: t * 16 + c, cnames: this.str(x.w_cnames()), insgr: new Float32Array(mem, x.w_insgr(t), 4).slice(), cpu: this.cpu, fns: new Uint8Array(mem, x.w_fns(t, c), 25).slice(), lanes: new Uint8Array(mem, x.w_lanes(t, c), 128).slice(), arr: new Uint8Array(mem, x.w_arr(), x.w_arrlen()).slice(), names: this.str(x.w_names()), params: this.str(x.w_params(t, 2)), mix: this.str(x.w_params(t, 3)), seq: this.seq.slice(),
        sound: this.str(x.w_sound(t)), scope: new Float32Array(mem, x.w_scope(t), 512).slice(), mscope: new Float32Array(mem, x.w_scope(8), 512).slice(),
        live: new Float32Array(mem, x.w_live(t), 6).slice(), wave: new Uint8Array(mem, x.w_wave(t), 132).slice(), ins: [4, 5, 10, 11].map((dv) => this.str(x.w_params(t, dv))), trigs: new Uint8Array(mem, x.w_trigs(t, c), Math.min(256, len) * 6).slice(), fx: [6, 7, 8, 9].map((dv) => this.str(x.w_params(0, dv))),
        tum: { sides: T.sides, spin: T.spin, grav: T.grav, bounce: T.bounce, a: T.a, balls: T.balls.map((b) => [b.x, b.y, b.pitch, b.hit]) } });
    }
    return true;
  }
}
registerProcessor("feverdream", Feverdream);
