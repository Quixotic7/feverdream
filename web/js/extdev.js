// SPDX-License-Identifier: MPL-2.0
// Devices from outside, in the page's own engine (docs/M0-AUDIT.md 26).
//
// On the Move a device from outside is a native library. In a browser it is the same source built as a WebAssembly
// module of its own, with its own memory. The engine (fd.wasm) cannot call into another module by itself, so it
// takes four calls from here, and they are all it takes from outside:
//   fd_ext_new(dev)                  a fresh state for one more of that device, made in the device's own memory
//   fd_ext_free(dev, handle)         that state let go
//   fd_ext_fx(dev, handle, ..)       a stretch of sound: copied into the device's memory, run, copied back
//   fd_ext_meter(dev, handle)        what it shows of itself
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
const API = 0;                                          // core/device.h, FD_DEVICE_API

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
    const d = { api, uid: str(v.getUint32(p + 4, true)), name: str(v.getUint32(p + 8, true)), say: str(v.getUint32(p + 12, true)), cost: v.getUint8(p + 16), vals: [], isInstrument: !!ins, size: 0, process: 0, meter: 0 };
    for (let j = 0; j < nval && val; j++) {             // fd_valdesc: 36 bytes each
      const q = val + j * 36, kind = v.getUint8(q + 12), max = v.getFloat32(q + 20, true), cp = v.getUint32(q + 32, true), choices = [];
      for (let k = 0; kind === 2 && cp && k <= max && k < 32; k++) choices.push(str(v.getUint32(cp + k * 4, true)));
      d.vals.push({ id: v.getUint8(q), name: str(v.getUint32(q + 4, true)), label: str(v.getUint32(q + 8, true)), kind, min: v.getFloat32(q + 16, true), max, def: v.getFloat32(q + 24, true),
        curve: v.getUint8(q + 28), unit: v.getUint8(q + 29), choices });
    }
    if (fx) { d.size = v.getUint32(fx + 4, true); d.process = v.getUint32(fx + 8, true); d.meter = v.getUint32(fx + 12, true); }      // fd_fxclass
    descs.push(d);
  }
  return { ex, descs };
}
// a description as the text the engine takes: a line for the device, then a line a value; fields parted by tabs
const clean = (s) => String(s).replace(/[\t\n|]/g, " ");
export const describe = (d) => [clean(d.uid), clean(d.name), clean(d.say), d.cost, d.meter ? 1 : 0].join("\t") + "\n"
  + d.vals.map((q) => [q.id, clean(q.name), clean(q.label), q.kind, q.min, q.max, q.def, q.curve, q.unit, q.choices.map(clean).join("|")].join("\t")).join("\n");

// The engine started, with the four calls it needs, and each device module in `devices` (bytes, or modules) opened
// and registered. Returns { x: the engine's calls, add(bytes): another device later, loaded: [{ uid, name }],
// refused: [words] }. log is told each line of what happened.
export function startEngine(wasmModule, devices = [], log = () => {}) {
  const devs = [];                                      // by the number the engine knows each stand-in by
  let x = null, EF = null, live = 0;
  const ef = () => (EF && EF.buffer === x.memory.buffer ? EF : (EF = new Float32Array(x.memory.buffer)));
  const env = {
    fd_ext_new: (dev) => {
      const d = devs[dev];
      if (!d) return 0;
      const h = d.ex.malloc(d.size);
      if (h) { new Uint8Array(d.ex.memory.buffer, h, d.size).fill(0); live++; }     // all zeros is a fresh one
      return h;
    },
    fd_ext_free: (dev, h) => { const d = devs[dev]; if (d && h) { d.ex.free(h); live--; } },
    fd_ext_fx: (dev, h, vP, lP, rP, n, bpm, beats, wet) => {
      const d = devs[dev];
      if (!d || n > 64) return;
      const buf = d.ex.memory.buffer;
      if (!d.F || d.F.buffer !== buf) { d.F = new Float32Array(buf); d.D = new Float64Array(buf); d.I = new Int32Array(buf); }
      const E = ef(), F = d.F, el = lP >> 2, er = rP >> 2, ev = vP >> 2, dl = d.l >> 2, dr = d.r >> 2, dv = d.v >> 2;
      for (let i = 0; i < n; i++) { F[dl + i] = E[el + i]; F[dr + i] = E[er + i]; }
      for (let i = 0; i < 16; i++) F[dv + i] = E[ev + i];
      F[d.ctx >> 2] = 44100; F[(d.ctx >> 2) + 1] = bpm; d.D[(d.ctx + 8) >> 3] = beats; d.I[(d.ctx + 16) >> 2] = wet;      // fd_fxctx
      d.process(h, d.v, d.ctx, d.l, d.r, n);
      const G = d.F.buffer === d.ex.memory.buffer ? d.F : (d.F = new Float32Array(d.ex.memory.buffer)), E2 = ef();
      for (let i = 0; i < n; i++) { E2[el + i] = G[dl + i]; E2[er + i] = G[dr + i]; }
    },
    fd_ext_meter: (dev, h) => { const d = devs[dev]; return d && d.meter ? d.meter(h) : 1; },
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
      else if (d.isInstrument || !d.process) why = "only effects from outside are loaded yet";
      else if (d.size < 1 || d.size > 32 * 1024 * 1024) why = "its state must be 1 byte to 32 megabytes";
      if (!why) {
        const text = describe(d), p = x.w_blob(text.length + 1), b = new Uint8Array(x.memory.buffer, p, text.length + 1);
        for (let i = 0; i < text.length; i++) b[i] = text.charCodeAt(i) & 127;
        b[text.length] = 0;
        const k = x.w_ext_add(p);
        if (k < 0) why = cstr(x.w_ext_why());
        else {
          const table = dev.ex.__indirect_function_table, mem = dev.ex.malloc(4 * (64 + 64 + 16) + 32);     // where a stretch of sound, the values and the context lie in the device's memory
          devs[k] = { ex: dev.ex, size: d.size, process: table.get(d.process), meter: d.meter ? table.get(d.meter) : null, l: mem, r: mem + 256, v: mem + 512, ctx: mem + 576, F: null, D: null, I: null };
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
