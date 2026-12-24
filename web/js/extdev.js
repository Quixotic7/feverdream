// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Devices from outside, in the page's own engine (docs/M0-AUDIT.md 26).
//
// On the Move a device from outside is a native library. In a browser it is the same source built as a WebAssembly
// module of its own, with its own memory. The engine (fd.wasm) cannot call into another module by itself, so it
// takes these calls from here, and they are all it takes from outside:
//   fd_ext_new(dev)                  a fresh state for one more of that device, made in the device's own memory
//   fd_ext_free(dev, handle)         that state let go
//   fd_ext_fx(dev, handle, ..)       a stretch of sound: copied into the device's memory, run, copied back
//   fd_ext_meter(dev, handle)        what it shows of itself
// and, for an instrument,
//   fd_ext_note(dev, handle, ..)     a note begins, ends, or all end; or a step's locks with no note
//   fd_ext_render(dev, handle, ..)   a stretch of its sound, added to what is there
// and, for a MIDI effect (docs/M0-AUDIT.md 806),
//   fd_ext_midi(dev, handle, ..)     a stretch of time: the messages that came copied across, what it answers copied back; or its reset
// Each is handed the context as the engine has it (core/device.h, fd_fxctx, fd_inctx and fd_mictx), and what is in it is copied
// across as it is: the rate the engine runs at, the tempo, the clock, every value and every lock.
// The device describes itself exactly as it does to the Move (core/device.h, fd_devdesc). The description is read
// here, out of the device's memory, and handed to the engine as text (plat/web/web.c, w_ext_add).
//
// A device's module must take nothing from outside itself and give: memory, fd_device, malloc, free and its table of
// functions. Because its memory is its own, a faulty device in a browser cannot write over the engine's.
//
// This runs on the audio thread, where there is no TextDecoder: text is ASCII, read a byte at a time. The calls made
// for every stretch of sound take no memory: the views they copy through are kept and only remade when a module's
// memory has grown.

const NEEDS = ["memory", "fd_device", "malloc", "free", "__indirect_function_table"];
const API = 1;                                          // core/device.h, FD_DEVICE_API
const NINSTV = 128;                                     // core/device.h, FD_NINSTV: the most values an instrument has
const NEACH = 80;                                       // core/device.h, FD_NEACH: the places of its notes' own bends and pressures (64 the MIDI effects', 16 the sequencer's: 809)
const PAD = 1;                                          // core/device.h, FD_DEV_PAD: an instrument that may be a kit pad's sound
const EACH = 8;                                         // core/device.h, FD_DEV_EACH: it has to do with each note's own bend and pressure (one without FD_DEV_SHAPE, 16, is never given a note past the first 64: the engine sees to it)
const MIDI = 4;                                         // core/device.h, FD_DEV_MIDI: a MIDI effect, its calls at the description's end
const MIN = 1024, MOUT = 256;                           // the most messages a MIDI effect is given, and may give, in a stretch (core/midifx.c: 806 and 256)

// SHA-256 of bytes, as 64 hex digits (FIPS 180-4). Here, not crypto.subtle: that is only in a secure page, and the
// page is also served over plain http (from the Move, from a desk host on the network).
export function sha256(bytes) {
  const K = new Uint32Array([0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be, 0x550c7dc3,
    0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa, 0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d,
    0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85, 0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85,
    0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3, 0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a,
    0x5b9cca4f, 0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2]);
  const b = new Uint8Array(bytes), n = b.length, len = ((n + 9 + 63) >> 6) << 6, m = new Uint8Array(len), dv = new DataView(m.buffer);
  m.set(b), m[n] = 0x80;
  dv.setUint32(len - 8, Math.floor(n / 0x20000000)), dv.setUint32(len - 4, (n * 8) >>> 0);
  const H = new Uint32Array([0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19]), w = new Uint32Array(64);
  const r = (x, k) => (x >>> k) | (x << (32 - k));
  for (let o = 0; o < len; o += 64) {
    for (let i = 0; i < 16; i++) w[i] = dv.getUint32(o + i * 4);
    for (let i = 16; i < 64; i++) w[i] = (w[i - 16] + (r(w[i - 15], 7) ^ r(w[i - 15], 18) ^ (w[i - 15] >>> 3)) + w[i - 7] + (r(w[i - 2], 17) ^ r(w[i - 2], 19) ^ (w[i - 2] >>> 10))) >>> 0;
    let [a, bb, c, d, e, f, g, h] = H;
    for (let i = 0; i < 64; i++) {
      const t1 = (h + (r(e, 6) ^ r(e, 11) ^ r(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i]) >>> 0, t2 = ((r(a, 2) ^ r(a, 13) ^ r(a, 22)) + ((a & bb) ^ (a & c) ^ (bb & c))) >>> 0;
      h = g, g = f, f = e, e = (d + t1) >>> 0, d = c, c = bb, bb = a, a = (t1 + t2) >>> 0;
    }
    H[0] += a, H[1] += bb, H[2] += c, H[3] += d, H[4] += e, H[5] += f, H[6] += g, H[7] += h;
  }
  return Array.from(H, (x) => x.toString(16).padStart(8, "0")).join("");
}
// A prebuilt device (devices/prebuilt/README.md) is loaded only as it was reviewed: its bytes' sha256 must be the one
// written beside it (shaText, its NAME.wasm.sha256 file as sha256sum writes it: the 64 hex digits first; null: there is
// none). "": it may be loaded; else why not, in words the page shows
export function prebuiltWhy(bytes, shaText) {
  const want = ((String(shaText || "").trim().match(/^[0-9a-fA-F]{64}(?![0-9a-fA-F])/) || [""])[0]).toLowerCase();
  if (shaText == null) return "it has no sha256 file beside it";
  if (!want) return "the sha256 file beside it does not begin with a sha256";
  const got = sha256(bytes);
  return got === want ? "" : "its sha256 is " + got.slice(0, 12) + ", not the " + want.slice(0, 12) + " beside it";
}

// One device module opened: { ex, descs }. Throws, in words, if it is not a device.
export function openDevice(bytes) {
  let mod;
  try { mod = bytes instanceof WebAssembly.Module ? bytes : new WebAssembly.Module(bytes); } catch { throw new Error("it is not a WebAssembly file"); }
  const takes = WebAssembly.Module.imports(mod);
  if (takes.length) throw new Error("it takes " + takes[0].module + "." + takes[0].name + " from outside: a device must be whole in itself");
  const ex = new WebAssembly.Instance(mod, {}).exports;
  for (const n of NEEDS) if (!ex[n]) throw new Error("it does not give " + n + ": it was not built as a Feverdream device");
  if (ex._initialize) ex._initialize();
  const u8 = () => new Uint8Array(ex.memory.buffer), view = () => new DataView(ex.memory.buffer);
  const str = (p) => { let s = ""; if (!p) return s; const b = u8(); for (let i = p; b[i] && s.length < 200; i++) s += String.fromCharCode(b[i]); return s; };
  const descs = [];
  for (let i = 0; i < 24; i++) {
    const p = ex.fd_device(i);
    if (!p) break;
    const v = view(), api = v.getUint32(p, true), nval = v.getUint8(p + 17), val = v.getUint32(p + 20, true), fx = v.getUint32(p + 24, true), ins = v.getUint32(p + 28, true);
    const later = api >= 1;                             // (draft 0's description ends at its instrument's calls: no version, no flags)
    const d = { api, uid: str(v.getUint32(p + 4, true)), name: str(v.getUint32(p + 8, true)), say: str(v.getUint32(p + 12, true)), cost: v.getUint8(p + 16), vals: [], isInstrument: !!ins, size: 0, process: 0, meter: 0,
      on: 0, off: 0, allOff: 0, render: 0, lock: 0, lockw: 0, version: later ? v.getUint32(p + 32, true) || 1 : 1, flags: later ? v.getUint32(p + 36, true) : 0 };
    d.pad = !!(d.flags & PAD);
    d.isMidi = !!(d.flags & MIDI); d.kinds = !!fx + !!ins; d.run = d.reset = d.takes = 0;
    const mi = d.isMidi ? v.getUint32(p + 40, true) : 0;      // (read only where the flag says it is there)
    if (mi) { d.size = v.getUint32(mi, true); d.takes = v.getUint32(mi + 4, true); d.run = v.getUint32(mi + 8, true); d.reset = v.getUint32(mi + 12, true); }      // fd_miclass
    for (let j = 0; j < nval && val; j++) {             // fd_valdesc: 36 bytes each
      const q = val + j * 36, kind = v.getUint8(q + 12), max = v.getFloat32(q + 20, true), cp = v.getUint32(q + 32, true), choices = [];
      for (let k = 0; kind === 2 && cp && k <= max && k < 32; k++) choices.push(str(v.getUint32(cp + k * 4, true)));
      d.vals.push({ id: v.getUint8(q), name: str(v.getUint32(q + 4, true)), label: str(v.getUint32(q + 8, true)), kind, min: v.getFloat32(q + 16, true), max, def: v.getFloat32(q + 24, true),
        curve: v.getUint8(q + 28), unit: v.getUint8(q + 29), choices });
    }
    if (fx) { d.size = v.getUint32(fx + 4, true); d.process = v.getUint32(fx + 8, true); d.meter = v.getUint32(fx + 12, true); }      // fd_fxclass
    if (ins) { d.size = v.getUint32(ins + 4, true); d.on = v.getUint32(ins + 8, true); d.off = v.getUint32(ins + 12, true); d.allOff = v.getUint32(ins + 16, true); d.render = v.getUint32(ins + 20, true);
      d.lock = v.getUint32(ins + 24, true); d.lockw = v.getUint32(ins + 32, true); }      // fd_inclass: type, state_size, note_on, note_off, all_off, render, lock, peek, lockw
    descs.push(d);
  }
  return { ex, descs };
}
// a description as the text the engine takes: a line for the device, then a line a value; fields parted by tabs
const clean = (s) => String(s).replace(/[\t\n|]/g, " ");
export const describe = (d) => [clean(d.uid), clean(d.name), clean(d.say), d.cost, d.meter ? 1 : 0, d.isMidi ? 2 : d.isInstrument ? 1 : 0, d.version >>> 0, d.flags >>> 0, d.lock || d.lockw ? 1 : 0, d.takes >>> 0].join("\t") + "\n"
  + d.vals.map((q) => [q.id, clean(q.name), clean(q.label), q.kind, q.min, q.max, q.def, q.curve, q.unit, q.choices.map(clean).join("|")].join("\t")).join("\n");

// The engine started, with the calls it needs, and each device module in `devices` (bytes, or modules) opened
// and registered. Returns { x: the engine's calls, add(bytes): another device later, loaded: [{ uid, name }],
// refused: [words] }. log is told each line of what happened.
export function startEngine(wasmModule, devices = [], log = () => {}) {
  const devs = [];                                      // by the number the engine knows each stand-in by
  let x = null, EF = null, ED = null, EI = null, live = 0;
  // the engine's memory as numbers of each width, remade only when it has grown
  const ev = () => { if (!EF || EF.buffer !== x.memory.buffer) { EF = new Float32Array(x.memory.buffer); ED = new Float64Array(x.memory.buffer); EI = new Int32Array(x.memory.buffer); } };
  // .. and a device's
  const dv = (d) => { const buf = d.ex.memory.buffer; if (!d.F || d.F.buffer !== buf) { d.F = new Float32Array(buf); d.D = new Float64Array(buf); d.I = new Int32Array(buf); } };
  // an instrument's context (core/device.h, fd_inctx: rate, bpm, beats, v, ain[2], playing, press, bend, nbend, npress) from the engine's
  // into the device's memory: the rate the engine runs at, the tempo, the clock and whether the song runs, the pressure, the bend, each
  // note's own (only for one that says it reads them), and its values, all FD_NINSTV of them
  const inctx = (d, xP) => {
    const F = d.F, I = d.I, c = d.ctx >> 2, e = xP >> 2, vP = EI[e + 4] >> 2, dvv = d.v >> 2;
    F[c] = EF[e]; F[c + 1] = EF[e + 1]; d.D[(d.ctx + 8) >> 3] = ED[(xP + 8) >> 3]; I[c + 4] = d.v; I[c + 5] = 0; I[c + 6] = 0; I[c + 7] = EI[e + 7];
    F[c + 8] = EF[e + 8]; F[c + 9] = EF[e + 9]; I[c + 10] = d.nb; I[c + 11] = d.np;
    if (d.each) { const b = EI[e + 10] >> 2, p = EI[e + 11] >> 2, db = d.nb >> 2, dp = d.np >> 2; for (let i = 0; i < NEACH; i++) { F[db + i] = EF[b + i]; F[dp + i] = EF[p + i]; } }
    for (let i = 0; i < NINSTV; i++) F[dvv + i] = EF[vP + i];
  };
  const env = {
    fd_ext_new: (dev) => {
      const d = devs[dev];
      if (!d) return 0;
      const h = d.ex.malloc(d.size);
      if (h) { new Uint8Array(d.ex.memory.buffer, h, d.size).fill(0); live++; }     // all zeros is a fresh one
      return h;
    },
    fd_ext_free: (dev, h) => { const d = devs[dev]; if (d && h) { d.ex.free(h); live--; } },
    // an effect's stretch of sound: its values, its context (fd_fxctx: rate, bpm, beats, wet_only, blob, keynote) and the sound copied in, run, copied back
    fd_ext_fx: (dev, h, vP, xP, lP, rP, n) => {
      const d = devs[dev];
      if (!d || n > 64) return;
      ev(); dv(d);
      const F = d.F, el = lP >> 2, er = rP >> 2, evv = vP >> 2, dl = d.l >> 2, dr = d.r >> 2, dvv = d.v >> 2, c = d.ctx >> 2, e = xP >> 2;
      for (let i = 0; i < n; i++) { F[dl + i] = EF[el + i]; F[dr + i] = EF[er + i]; }
      for (let i = 0; i < 16; i++) F[dvv + i] = EF[evv + i];
      F[c] = EF[e]; F[c + 1] = EF[e + 1]; d.D[(d.ctx + 8) >> 3] = ED[(xP + 8) >> 3]; d.I[c + 4] = EI[e + 4]; d.I[c + 5] = 0; d.I[c + 6] = EI[e + 6];
      d.process(h, d.v, d.ctx, d.l, d.r, n);
      dv(d); ev();
      const G = d.F;
      for (let i = 0; i < n; i++) { EF[el + i] = G[dl + i]; EF[er + i] = G[dr + i]; }
    },
    fd_ext_meter: (dev, h) => { const d = devs[dev]; return d && d.meter ? d.meter(h) : 1; },
    // an instrument's note (op 1 begins, 0 ends, 2 all end, 3 a step's locks with no note): its values, its context, and
    // the step's locks on it (a bit a value in lockw, FD_NINSTV of them, and what each is locked at) copied into the device's memory
    fd_ext_note: (dev, h, op, pitch, vel, slide, lockwP, lockP, xP, chan) => {
      const d = devs[dev];
      if (!d || !d.on) return;
      if (op === 2) { d.allOff(h); return; }
      ev(); dv(d);
      const F = d.F, I = d.I, dk = d.lock >> 2, dw = d.lockw_ >> 2;
      if (op === 1 || op === 3) {
        const w = lockwP >> 2, l = lockP >> 2;
        for (let j = 0; j < NINSTV / 32; j++) {
          const bits = lockwP ? EI[w + j] : 0;
          I[dw + j] = bits;
          for (let i = 0; bits && i < 32; i++) if ((bits >>> i) & 1) F[dk + j * 32 + i] = EF[l + j * 32 + i];
        }
      }
      if (op === 3) {                                   // a step's locks, no note: its lockw if it has one, else its lock with the first 32
        if (d.lockw) d.lockw(h, d.lockw_, d.lock); else if (d.lock1 && I[dw]) d.lock1(h, I[dw], d.lock);
        return;
      }
      inctx(d, xP);
      if (op === 0) { d.off(h, d.ctx, pitch); return; }
      const nt = d.note >> 2;
      I[nt] = pitch; I[nt + 1] = vel; I[nt + 2] = slide; I[nt + 3] = I[dw]; I[nt + 4] = d.lock; I[nt + 5] = d.lockw_; I[nt + 6] = chan;      // fd_noteon
      d.on(h, d.ctx, d.note);
    },
    fd_ext_render: (dev, h, xP, lP, rP, n) => {
      const d = devs[dev];
      if (!d || !d.render || n > 64) return 0;
      ev(); dv(d);
      const F = d.F, el = lP >> 2, er = rP >> 2, dl = d.l >> 2, dr = d.r >> 2;
      for (let i = 0; i < n; i++) { F[dl + i] = 0; F[dr + i] = 0; }
      inctx(d, xP);
      const live = d.render(h, d.ctx, d.l, d.r, n);
      dv(d); ev();
      const G = d.F;
      for (let i = 0; i < n; i++) { EF[el + i] += G[dl + i]; EF[er + i] += G[dr + i]; }      // added to what is there
      return live;
    },
    // a MIDI effect's stretch of time (fd_miclass.run; nin -1: its reset): its values, its context (fd_mictx: rate, bpm, beats, v, n, playing) and
    // the messages (fd_midiev: 8 bytes each) copied in, run, its answer copied back
    fd_ext_midi: (dev, h, xP, inP, nin, outP, cap) => {
      const d = devs[dev];
      if (!d || !d.run) return 0;
      if (nin < 0) {                                    // (with no reset of its own its state is cleared)
        if (d.reset) d.reset(h); else new Uint8Array(d.ex.memory.buffer, h, d.size).fill(0);
        return 0;
      }
      ev(); dv(d);
      const F = d.F, I = d.I, c = d.ctx >> 2, e = xP >> 2, vP = EI[e + 4] >> 2, dvv = d.v >> 2, di = d.ev >> 2, ei = inP >> 2, n = Math.min(nin, MIN);
      F[c] = EF[e]; F[c + 1] = EF[e + 1]; d.D[(d.ctx + 8) >> 3] = ED[(xP + 8) >> 3]; I[c + 4] = d.v; I[c + 5] = EI[e + 5]; I[c + 6] = EI[e + 6];
      for (let i = 0; i < 16; i++) F[dvv + i] = EF[vP + i];
      for (let i = 0; i < n * 2; i++) I[di + i] = EI[ei + i];
      const got = d.run(h, d.ctx, d.ev, n, d.ev + MIN * 8, Math.min(cap, MOUT)) | 0, m = Math.max(0, Math.min(got, cap, MOUT));
      dv(d); ev();
      const J = d.I, dO = (d.ev >> 2) + MIN * 2, eO = outP >> 2;
      for (let i = 0; i < m * 2; i++) EI[eO + i] = J[dO + i];
      return m;
    },
  };
  x = new WebAssembly.Instance(wasmModule, { env }).exports;
  x._initialize();
  x.w_init();
  const cstr = (p) => { const b = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; b[i]; i++) s += String.fromCharCode(b[i]); return s; };
  const out = { x, loaded: [], refused: [], live: () => live };     // live: how many states of devices from outside exist now
  out.add = (bytes, from = "a device") => {
    let dev;
    try { dev = openDevice(bytes); } catch (err) { const w = from + " is not loaded: " + String(err.message || err); out.refused.push(w); log(w); return 0; }
    let made = 0;
    for (const d of dev.descs) {
      let why = "";
      if (d.api !== API) why = "it was made for another draft of the device interface";
      else if (d.isMidi && (d.kinds || !d.takes && !d.size && !d.run)) why = "a MIDI effect gives its own calls (mi), and is not an effect or an instrument too";
      else if (d.isMidi && !d.run) why = "a MIDI effect needs a run call and a state of 1 byte to 32 megabytes";
      else if (d.isMidi && !d.reset && d.size > 65536) why = "a MIDI effect with a state of more than 64 kilobytes needs a reset call";
      else if (d.isMidi) ;
      else if (d.isInstrument ? !(d.on && d.off && d.allOff && d.render) : !d.process) why = "it has not the calls an " + (d.isInstrument ? "instrument" : "effect") + " needs";
      if (!why && (d.size < 1 || d.size > 32 * 1024 * 1024)) why = "its state must be 1 byte to 32 megabytes";
      if (!why) {
        const text = describe(d), p = x.w_blob(text.length + 1), b = new Uint8Array(x.memory.buffer, p, text.length + 1);
        for (let i = 0; i < text.length; i++) b[i] = text.charCodeAt(i) & 127;
        b[text.length] = 0;
        const k = x.w_ext_add(p);
        if (k < 0) why = cstr(x.w_ext_why());
        else {
          // where a stretch of sound (64 frames a side), the values (FD_NINSTV), a note's locks and their bits, the context, a note, and the notes' own bends and pressures lie in the device's memory
          const table = dev.ex.__indirect_function_table, mem = dev.ex.malloc(1664 + 8 * NEACH), fn = (i) => (i ? table.get(i) : null);
          new Uint8Array(dev.ex.memory.buffer, mem, 1664 + 8 * NEACH).fill(0);
          devs[k] = { ex: dev.ex, size: d.size, process: fn(d.process), meter: fn(d.meter), on: fn(d.on), off: fn(d.off), allOff: fn(d.allOff), render: fn(d.render), lock1: fn(d.lock), lockw: fn(d.lockw),
            l: mem, r: mem + 256, v: mem + 512, lock: mem + 1024, lockw_: mem + 1536, ctx: mem + 1552, note: mem + 1600, nb: mem + 1664, np: mem + 1664 + 4 * NEACH, each: !!(d.flags & EACH), run: fn(d.run), reset: fn(d.reset), ev: d.isMidi ? dev.ex.malloc((MIN + MOUT) * 8) : 0, F: null, D: null, I: null };
          out.loaded.push({ uid: d.uid, name: d.name }); made++;
          log(from + ": " + d.name + " (" + d.uid + ") is loaded");
        }
      }
      if (why) { const w = from + ": " + (d.name || "a device") + " is not loaded: " + why; out.refused.push(w); log(w); }
    }
    return made;
  };
  devices.forEach((b, i) => out.add(b.bytes || b, b.name || "device " + (i + 1)));
  return out;
}
