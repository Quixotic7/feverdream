// SPDX-License-Identifier: MPL-2.0
// BRACKISH, the sound of a mockup (docs/mockups/brackish/). Not engine code: a model to play and to measure.
//
// Eight tanks. A note is a tank: its body rings at the note, its water rocks and bends the ring, an ear hears it from where
// it hangs, stones knock as it moves and what swims in it takes fright and knocks too. All from published theory:
//   BODY    eight ring modes. SHAPE slides between five published sets: a pipe's (1, 2, 3 ..), a thin shell's
//           (n(n*n-1)/sqrt(n*n+1)), a church bell's, a clamped round plate's and a simply supported slab's (Fletcher and
//           Rossing). The low ones are pairs a hair apart, as any body not perfectly round has. Water loads the low
//           modes more than the high ones (French, 1983); the tank is tuned so that its first stays the note.
//   WATER   the first two standing waves of a tank, w*w = g k tanh(k h): how deep and wide it is sets how fast it rocks.
//   EAR     a pick-up: across, each mode is as loud as its shape is there; down, water takes the highs. No filter is run:
//           every mode is simply given the level the ear hears it at, so one mode can be picked out alone.
//   BUBBLES Minnaert's resonance, f = 3.26 / r, dying at 0.13/r + 0.0072 r^-1.5 and rising as it dies (van den Doel, 2005).
// Nothing is left to chance: every choice is a hash of the seed, the tank, the creature and a count.
// A motion is a planned path with the stones' knocks written along it, and a creature picks a place on the glass and the
// moment it will be there: so each knock is heard exactly when it is seen, and GRID moves the arrival, never the sound.
import { DEF, BEATS, SPEED, GRIDB, RTIMEB } from "./values.js";
import { hash, throwOf, nudged, called, SIDES } from "./throw.js";

const TICK = 64, TAU = Math.PI * 2, NT = 8, NM = 8, NR = 12, NPING = 24, NBUB = 16, NSONG = 8, MAXC = 6, NST = 6, SOFT = 16, FADE = 4;
const RK = [0, 0, 1, 1, 2, 2, 3, 3, 4, 5, 6, 7], RA = [0, 1, 0, 1, 0, 1, 0, 1, 0, 1, 0, 1];          // a resonator's mode, and which side it stands
const WIN = Array.from({ length: SOFT }, (_, i) => (1 - Math.cos(TAU * (i + 0.5) / SOFT)) / SOFT);        // a blow is a short push, not a corner
const TURNS = [0, 0, 0, 1, 1, 1, 1, 1, 0, 0, 1, 0];     // 1: let go, it ends the movement it is in. 0: let go, it dies away
const SHAPES = [            // how wide for its height; its modes; how loud each
  { asp: 0.55, r: [1, 2, 3, 4, 5, 6, 7, 8], g: [1, 0.8, 0.62, 0.5, 0.4, 0.32, 0.26, 0.2] },
  { asp: 1.15, r: [1, 2.83, 5.42, 8.77, 12.86, 17.7, 23.3, 29.7], g: [1, 0.72, 0.5, 0.34, 0.24, 0.16, 0.1, 0.07] },
  { asp: 1.45, r: [1, 2, 2.4, 3, 4, 5.33, 6.67, 8], g: [0.75, 1, 0.85, 0.6, 0.62, 0.42, 0.3, 0.24] },
  { asp: 1.95, r: [1, 2.08, 3.41, 3.89, 5, 5.95, 6.82, 8.28], g: [0.9, 0.95, 0.85, 0.8, 0.65, 0.55, 0.45, 0.38] },
  { asp: 2.5, r: [1, 1.84, 3.16, 3.25, 4, 5.21, 5.4, 6.75], g: [0.75, 0.9, 0.95, 0.9, 0.85, 0.75, 0.7, 0.6] },
];
// t seconds its first mode rings (middle C, RING in the middle); p how much sooner the high ones die; b how bright; k a knock's length; drop how far it falls in pitch as it is hit
const MATS = [{ t: 5, p: 0.62, b: 0, k: 1.4, split: 0.0007, drop: 0 }, { t: 8, p: 0.2, b: 0.22, k: 1.8, split: 0.0014, drop: 0 }, { t: 1.3, p: 0.85, b: -0.25, k: 0.5, split: 0.0009, drop: 0 }, { t: 0.55, p: 1.1, b: -0.35, k: 0.3, split: 0.0003, drop: 0 }, { t: 0.6, p: 0.75, b: -0.15, k: 0.4, split: 0.0022, drop: 0.75 }];
// damp how fast its waves die, run how fast they go, dens how it loads the body, loss how it takes the highs, bub its bubbles' size, bend how far a wave bends the note
const LIQS = [{ damp: 0.75, run: 1, dens: 1, loss: 1, bub: 1, bend: 1, grit: 0 }, { damp: 1.5, run: 0.45, dens: 1.5, loss: 1.8, bub: 0.5, bend: 1.8, grit: 0 }, { damp: 0.35, run: 1.5, dens: 7, loss: 0.5, bub: 2, bend: 1.2, grit: 0 }, { damp: 1.1, run: 0.3, dens: 3, loss: 1.3, bub: 0.25, bend: 2.4, grit: 0.28 }];
const STONE = [null, { r: 3, g: 0.22, k: 0.8, hard: 0.35, up: 0 }, { r: 2.76, g: 0.8, k: 0.9, hard: 0.9, up: 12 }, { r: 2.4, g: 0.5, k: 3, hard: 0.35, up: 12 }];      // PEBBLES knock as the tank does; the others bring a ring of their own
// the tardigrade's way: down one wall, over the floor, up the other, and back. Sixteen steps, a note each: [x, y, which wall it stands on (0 the floor), its rung]
const WAY = [[0, 0.9, 3, 6], [0, 0.62, 3, 4], [0, 0.34, 3, 2], [0.2, 0, 0, 0], [0.5, 0, 0, 1], [0.8, 0, 0, 0], [1, 0.34, 1, 2], [1, 0.62, 1, 4], [1, 0.9, 1, 6]], LAP = [0, 1, 2, 3, 4, 5, 6, 7, 8, 7, 6, 5, 4, 3, 2, 1];
const hz = (n) => 440 * Math.pow(2, (n - 69) / 12), clamp = (v, a, b) => v < a ? a : v > b ? b : v, lerp = (a, b, u) => a + (b - a) * u;
export function shapeAt(v) { const p = clamp(v, 0, 1) * 4, i = Math.min(3, Math.floor(p)), u = p - i, A = SHAPES[i], B = SHAPES[i + 1], asp = lerp(A.asp, B.asp, u); return { asp, hs: Math.min(1.25, Math.sqrt(1.15 / asp)), r: A.r.map((q, k) => Math.exp(lerp(Math.log(q), Math.log(B.r[k]), u))), g: A.g.map((q, k) => lerp(q, B.g[k], u)) }; }

export class Brackish {
  constructor(rate = 44100, seed = 1) {
    this.sr = rate; this.seed = seed; this.v = { ...DEF }; this.scale = [0, 2, 4, 5, 7, 9, 11]; this.root = 0; this.bpm = 100; this.home = [60, 62, 64, 65, 67, 69, 71, 72];
    this.clip = null; this.playing = false; this.step = -1; this.press = 0; this.thrown = []; this.acted = -1e9; this.loose = 0; this.at0 = 0; this.did = { n: 0, k: 0, name: "", moved: 0 }; this.reset();
  }
  reset() {
    this.now = 0; this.anchor = 0; this.next = 0; this.offs = []; this.later = [];
    this.tanks = Array.from({ length: NT }, (_, i) => this.fresh(i));
    this.pings = Array.from({ length: NPING }, () => ({ on: false })); this.bubs = Array.from({ length: NBUB }, () => ({ on: false })); this.songs = Array.from({ length: NSONG }, () => ({ on: false }));
    this.L = new Float64Array(TICK); this.R = new Float64Array(TICK); this.at = TICK; this.A = new Float64Array(TICK); this.B = new Float64Array(TICK); this.queue = []; this.fades = []; this.lv = -1;
  }
  fresh(i) {
    const f = (n) => new Float64Array(n);
    const T = { i, V: this.v, base: this.v, note: this.home[i], held: false, ghost: false, until: 0, used: -1, re: f(NR), im: f(NR), c: f(NR), s: f(NR), ex: f(NR), eg: f(NM), loud: 0, vel: 0.8,
      s1: 0, v1: 0, s2: 0, v2: 0, side: 1, nz: 0, nl: 0, wet: 0, count: 0, f: 0, hit: 0, hitx: 0.5, bubT: 0, bubN: 0, lift: 0, up: false, land: -1, shake: 0, fed: -1, fedx: 0.5, c0: [], slow: 1,
      pg: null, wg: 0, ck: 0, dropE: 0, fc: 9000, ed: -0.4, wetEar: 0, dry: true, phi: 0, lean: 0, lside: 0, slides: [], rainT: 0, rainN: 0, rq: [], sh: null, shv: -1,
      mk: 0, mw: this.v.motion, m0: 0, mp: 1, mn: 0, ma: 0, mf: 0, mv: 1, msd: 1, me: [], mi: 0, dr: 0, from: null, fromT: 0, spl: -1e9, spa: 0, bumps: null, rip: -1e9,
      st: Array.from({ length: NST }, (_, j) => ({ x: 0.16 + 0.136 * j + 0.06 * hash(this.seed, i, j, 21), y: 0, p0: 0, next: null, flash: -1e9, x0: 0, t0: 0, t1: 0 })) };
    for (let k = 0; k < MAXC; k++) T.c0.push({ x0: 0.3 + 0.4 * hash(this.seed, i, k, 1), y0: 0.35 + 0.3 * hash(this.seed, i, k, 2), x1: 0, y1: 0, t0: 0, t1: 0, knock: 0, wall: 0, n: 0, f: 0, dir: 1, flash: -1e9 });
    for (const c of T.c0) c.x1 = c.x0, c.y1 = c.y0;
    return T;
  }
  shape(T) { if (T.shv !== T.V.shape) { T.shv = T.V.shape; T.sh = shapeAt(T.shv); } return T.sh; }
  // the note a tank sounds, and the values it has: a step's locks lie over the device's for as long as the note rings
  key(T) { return T.note + 12 * T.V.octave; }
  over(T, lock, base = this.heard()) { T.base = base; T.V = lock && Object.keys(lock).length ? Object.assign(Object.create(base), lock) : base; T.locked = T.V !== base; }
  // ---- ON HIT: a note, or a step with no note, that nudges the sound, throws the dice or takes one of those back. What it makes lies
  // over the player's own values and never changes them: a note keeps the sound it was struck with, and those after it take the new one
  heard() { return this.thrown.length ? this.thrown[this.thrown.length - 1].v : this.v; }
  act(k, at) {
    if (!k || at - this.acted < 0.12 * 60 / this.bpm * this.sr) return;      // a chord throws once
    this.acted = at; const n = this.playing ? 1 + Math.round((at - this.anchor) / (60 / this.bpm * this.sr) * 8) : --this.loose, top = this.thrown[this.thrown.length - 1], was = top ? top.name : ""; let moved = 0;      // where in the song it falls says what comes up
    if (k === 3) this.thrown.pop();
    else { let v, name; if (k === 2) { const side = Math.floor(hash(this.seed, n, 71, 0) * SIDES); v = throwOf(side); name = "DICE " + side; } else { const q = nudged(this.heard(), Math.floor(hash(this.seed, n, 72, 0) * 1e6)); v = q.v; moved = q.moved; name = called(was, 1); } this.thrown.push({ v, name }); if (this.thrown.length > 16) this.thrown.shift(); }
    this.did = { n: this.did.n + 1, k, moved, name: this.thrown.length ? this.thrown[this.thrown.length - 1].name : "" };
  }
  own(ring) { this.thrown = []; if (ring) for (const T of this.tanks) this.over(T, T.locked ? { ...T.V } : null); }      // back to the player's own sound. ring: what rings now takes it too
  hand(k, v) { this.v[k] = v; if (k === "onhit") return; for (const q of this.thrown) q.v[k] = v; for (const T of this.tanks) if (T.base !== this.v) T.base[k] = v; }      // a knob in the hand counts at once, over anything thrown
  told() { return { ...this.did, v: this.thrown.length ? { ...this.heard() } : null }; }
  // ---- what is played
  lift(T) { return T.V.level === this.v.level ? 1 : Math.min(400, Math.pow(T.V.level / Math.max(0.05, this.v.level), 2)); }      // a step's own LEVEL, or a thrown one, over the device's
  retune(T, note) {                                     // a tank lent to another note: what it was ringing is let go softly
    T.note = note;
    if (T.pg) for (let j = 0; j < NR; j++) if (Math.abs(T.re[j]) + Math.abs(T.im[j]) > 0.00003) { const e = T.eg[RK[j]]; this.fades.push({ re: T.re[j], im: T.im[j], c: T.c[j], s: T.s[j], gl: T.pg[RA[j] ? 2 : 0] * e, gr: T.pg[RA[j] ? 3 : 1] * e, n: FADE }); }
    T.re.fill(0); T.im.fill(0); T.ex.fill(0);
  }
  tankFor(note, ghost) {
    let best = null;
    for (const T of this.tanks) if (T.note === note && !(ghost && T.held)) return T;
    for (const T of this.tanks) if (!T.held && (!best || T.used < best.used)) best = T;
    if (!best && ghost) return null;                    // a ripple never takes a tank from a finger
    if (!best) for (const T of this.tanks) if (!best || T.ghost > best.ghost || (T.ghost === best.ghost && T.used < best.used)) best = T;
    this.retune(best, note); return best;
  }
  noteOn(note, vel = 100, lock = null, x = 0.5, ghost = false, base) { if (!ghost) this.act(lock && lock.onhit !== undefined ? lock.onhit : this.v.onhit, this.at0 || this.now); const T = this.tankFor(note, ghost); if (!T) return -1; this.over(T, lock, base); T.held = true; T.ghost = ghost; this.tap(T, vel / 127, x); return T.i; }
  noteOff(note) { for (const T of this.tanks) if (T.held && T.note === note) T.held = false; }
  allOff() { for (const T of this.tanks) { T.held = false; T.up = false; T.shake = 0; } this.later = []; this.offs = []; this.calm(); }
  // STOP, and everything let go: what swims in a tank no hand holds is calm, and a song still going fades in a second
  calm() { for (const T of this.tanks) if (!T.held) { T.f = 0; T.c0.forEach((c) => c.f = c.knock = 0); } this.queue = this.queue.filter((q) => q.T.held); for (const p of this.songs) if (p.on && !this.tanks[p.T].held) p.end = true; }
  tap(T, vel, x) {
    const V = T.V, still = !this.playing && this.tanks.every((q) => q.f < 0.02 && q.loud < 0.002), v = 0.3 + 0.7 * vel;
    if (still) this.anchor = this.now;                  // stopped, the grid begins at the first touch
    T.used = this.now; T.count++; T.vel = vel; T.dropE = vel;
    this.strike(T, 0.32 * v * (1 - 0.9 * V.rub), V.hard, vel, x);
    T.v1 += T.side * (0.5 + vel) * 5.5; T.v2 += (0.4 + vel) * 3 * (hash(this.seed, T.i, T.count, 5) - 0.3); T.side = -T.side;
    T.f = Math.min(1, T.f * 0.4 + (0.25 + 0.75 * vel) * (0.15 + 0.85 * V.nerves) * (V.nerves > 0 ? 1 : 0));
    T.wet = Math.max(T.wet, vel * V.splash); T.hit = this.now; T.hitx = x; T.mv = vel; T.msd = x <= 0.5 ? 1 : -1; this.move(T, true);
    const drops = Math.round(V.splash * (1 + 5 * vel) * Math.min(1, V.water * 2.5) * (V.heat < 0.15 ? 0 : 1));      // what the blow throws up falls back
    for (let k = 0; k < drops; k++) this.bubble(T, 0.05 + 0.32 * hash(this.seed, T.i, T.count * 16 + k, 6), 0.16 + 0.2 * vel, hash(this.seed, T.i, T.count * 16 + k, 7), 14);
    T.c0.forEach((c, k) => { if (k < this.kinds(T)) { this.where(c); c.f = T.f * (0.75 + 0.25 * hash(this.seed, T.i, k, 8)); this.leg(T, c, k, true); } });
    if (V.ripple && !T.ghost) { const up = Math.sign(V.ripple), n = Math.abs(V.ripple), dt = RTIMEB[V.rtime] * 60 / this.bpm * this.sr, L = T.locked ? { ...V } : null, base = T.base; T.rip = this.now; let p = T.note; for (let k = 1; k <= n; k++) { p = this.walk(T, p, up); this.later.push({ t: this.now + k * dt, note: p, vel: vel * Math.pow(0.84, k), x, L, base }); } }
  }
  walk(T, p, up) {                                      // the next note a ripple comes to
    const V = T.V, set = V.notes === 0 ? [0, 7] : V.notes === 1 ? this.chord(T) : null;
    for (let q = p + up; q > 12 && q < 115; q += up) { const iv = (((q - T.note) % 12) + 12) % 12; if (set ? (V.notes === 0 ? set.includes(iv) : set.has(q % 12)) : iv !== 1 && iv !== 6 && iv !== 11 && this.scale.includes((q - this.root + 120) % 12)) return q; }
    return p;
  }
  chord(T) { const held = new Set(this.tanks.filter((q) => (q.held && !q.ghost) || q.loud > 0.02).map((q) => q.note % 12)); held.add(T.note % 12); return held; }
  kinds(T) { return T.V.creature ? clamp(T.V.count, 0, MAXC) : 0; }
  body(T, k) { return this.shape(T).g[k] * Math.pow(T.sh.r[k], MATS[T.V.material].b); }
  // a blow on the body, added to what it is doing
  strike(T, amp, hard, vel, x) {
    const f0 = hz(this.key(T)), tc = 0.0021 * Math.pow(0.016, hard) * (1.45 - 0.8 * vel); let sum = 0; for (let k = 0; k < NM; k++) sum += this.body(T, k);
    amp *= 1.75 / Math.pow(sum, 0.9);
    for (let j = 0; j < NR; j++) {
      const k = RK[j], f = f0 * this.ratio(T, k); if (f > this.sr * 0.45) continue;
      const a = amp * this.body(T, k) / (1 + Math.pow(2 * f * tc, 2)), ang = 0.6 + 0.9 * (x - 0.5) + k * 0.4; T.ex[j] += k < 4 ? a * (RA[j] ? Math.sin(ang) : Math.cos(ang)) : a;
    }
  }
  // how far mode k stands over the note
  ratio(T, k) { const V = T.V, w = V.water, dens = LIQS[V.liquid].dens, L = (j) => 1 / Math.sqrt(1 + dens * (2 / (j + 1)) * Math.pow(w, 4 + 2 * j)), cold = Math.max(0, 0.5 - V.heat) * 2; return this.shape(T).r[k] * L(k) / L(0) * (1 + 0.012 * k * cold * cold); }
  t60(T, k, f0) { const V = T.V, w = V.water, M = MATS[V.material], cold = Math.max(0, 0.5 - V.heat) * 2; return M.t * Math.pow(24, V.ring - 0.55) * Math.pow(this.shape(T).r[k], -M.p * (1 - 0.5 * cold)) * Math.pow(261.6 / f0, 0.45) / (1 + LIQS[V.liquid].loss * w * w * (0.6 + 1.0 * k) * (1 - cold)) * (1 + 3 * cold + (T.held && cold > 0.8 ? 300 * (cold - 0.8) : 0)); }
  rungs(T) {                                            // the notes a knock may be, low to high up the glass
    const V = T.V, n = T.note, o = 12 * V.octave, out = [];
    if (V.notes === 1) { const held = this.chord(T); if (held.size > 1) { for (let p = n; p <= n + 26 && out.length < 8; p++) if (held.has(p % 12)) out.push(p + o); return out; } }
    if (V.notes === 2) { for (let p = n; p <= n + 24 && out.length < 9; p++) { const iv = (p - n) % 12; if (iv !== 1 && iv !== 6 && iv !== 11 && this.scale.includes((p - this.root + 120) % 12)) out.push(p + o); } return out; }      // the scale over the note, without what rubs against it (a semitone, a tritone, a major seventh)
    return [n + o, n + 12 + o, n + 19 + o, n + 24 + o];
  }
  // ---- the ear: how loud it hears a frequency in this tank, as deep as it is now
  hear(T, f) { const q = T.V.focus, x = f / T.fc, o = Math.log2(x), lp = 1 / Math.sqrt(1 + x * x * x * x), wet = T.wetEar; return lp * (1 - wet * 0.92 * q * q * (o < 0 ? Math.min(1, -o) : 0)) + wet * q * (0.7 + 2.1 * q) * Math.exp(-Math.pow(o / (0.8 - 0.62 * q), 2)); }
  pick(T, k) { const a = Math.abs(Math.cos(Math.PI * (k + 1) * T.V.earx)); return k ? 0.08 + 0.92 * a : 0.35 + 0.65 * a; }
  // ---- what swims
  top(T) { return clamp(T.V.water, 0.06, 1); }          // the surface, 0 the floor, 1 the rim
  where(c) {                                            // its place now, made its place to leave from
    const u = c.t1 > c.t0 ? clamp((this.now - c.t0) / (c.t1 - c.t0), 0, 1) : 1, e = (1 - Math.exp(-2.2 * u)) / (1 - Math.exp(-2.2));
    c.x0 = c.x0 + (c.x1 - c.x0) * e; c.y0 = c.y0 + (c.y1 - c.y0) * e; c.t0 = c.t1 = this.now; c.x1 = c.x0; c.y1 = c.y0;
  }
  snap(T, t, least) {                                   // the first line of the grid at or after t (never sooner than least from now)
    const g = GRIDB[T.V.grid] * 60 / this.bpm * this.sr;
    if (!g) return Math.round(t);
    const from = Math.max(t - g * 0.5, this.now + least);
    return Math.round(this.anchor + Math.ceil((from - this.anchor) / g - 1e-6) * g);
  }
  leg(T, c, k, fright = false) {                        // where it goes next, and when it will be there
    const V = T.V, kind = V.creature, n = c.n++, H = (q) => hash(this.seed * 131 + T.i, k, n, q), sr = this.sr, slow = Math.pow(2, k * 0.13) * T.slow, top = this.top(T);
    const fed = T.fed >= 0 && this.now < T.fed;
    c.kind = kind;
    if (kind === 4) {                                   // the crab: a step at a time along the floor
      const go = c.f > 0.12, step = 0.075 + 0.05 / Math.max(0.15, c.f);
      if (fright) c.dir = H(1) < 0.5 ? -1 : 1;
      let x = c.x0 + c.dir * 0.09; if (x > 0.93 || x < 0.07) { c.dir = -c.dir; x = c.x0 + c.dir * 0.09; c.turn = 1; } else c.turn = 0;
      c.y1 = 0.02; c.x1 = go ? x : c.x0; c.knock = go ? (0.3 + 0.5 * c.f) * (c.turn ? 1.5 : n & 1 ? 0.7 : 1) : 0; c.t0 = this.now; c.t1 = this.snap(T, this.now + (go ? step * slow : 0.4) * sr, 0.05 * sr); return;
    }
    if (kind === 3) {                                   // the jellyfish: a squeeze, a rise, a sinking
      const go = c.f > 0.05, per = (0.9 + 0.35 * k) * (1.4 - 0.7 * c.f) * T.slow;
      const down = c.y0 > top * 0.7; c.x1 = clamp(c.x0 + (H(1) - 0.5) * 0.25, 0.2, 0.8); c.y1 = clamp(down ? c.y0 - 0.12 : c.y0 + 0.16, 0.12, top * 0.8);
      c.knock = go ? 0.35 + 0.65 * c.f : 0; c.t0 = this.now; c.t1 = this.snap(T, this.now + per * sr, 0.35 * sr); return;
    }
    if (kind === 6) {                                   // the whale: a long drift, and a song on the way
      const go = c.f > 0.05, per = (2.6 + 1.1 * H(4)) * (1.3 - 0.5 * c.f) * slow, R = this.rungs(T), right = c.x0 < 0.5;
      c.x1 = right ? 0.62 + 0.2 * H(1) : 0.18 + 0.2 * H(1); c.y1 = clamp((0.25 + 0.5 * H(2)) * top, 0.1, top - 0.08); c.knock = 0; c.t0 = this.now; c.t1 = this.snap(T, this.now + per * sr, 0.8 * sr);
      if (go) { this.sing(T, 1, R[Math.floor(H(3) * Math.min(5, R.length) * 0.999)], (0.3 + 0.7 * c.f) * 0.15, (c.t1 - c.t0) / sr * 0.8, (c.x0 + c.x1) / 2, H(5) < 0.5 ? -5 : 7); c.flash = this.now; c.at = [c.x0, c.y0]; }
      return;
    }
    if (kind === 7) {                                   // the anglerfish: it hangs low and swings its lamp, three times. Then it bites
      const go = c.f > 0.08 || fed; if (fright || !go || c.m === undefined) c.m = -1; c.m = go ? (c.m + 1) % 4 : -1; c.bites = go && (c.m === 3 || fed); c.t0 = this.now;
      if (!go) { c.knock = 0; c.x1 = 0.3 + 0.4 * H(1); c.y1 = clamp(top * (0.25 + 0.3 * H(2)), 0.05, top); c.t1 = Math.round(this.now + (1.8 + 1.6 * H(4)) * T.slow * sr); return; }
      c.knock = 0.35 + 0.65 * c.f;
      if (c.bites) { c.x1 = c.x0 < 0.5 ? 0.92 : 0.08; c.y1 = clamp(top * (0.3 + 0.45 * H(3)), 0.05, top); c.t1 = this.snap(T, this.now + 0.17 * slow * sr, 0.09 * sr); }
      else { c.x1 = clamp(c.x0 + (c.x0 < 0.5 ? -0.06 : 0.06) + (H(1) - 0.5) * 0.08, 0.15, 0.85); c.y1 = clamp(top * (0.25 + 0.2 * H(2)), 0.05, top); c.t1 = this.snap(T, this.now + (0.19 + 0.26 * (1 - c.f)) * slow * sr, 0.1 * sr); }
      return;
    }
    if (kind === 8) {                                   // the tardigrade: a step, and a step, and a step. Cold is nothing to it
      const go = c.f > 0.06; if (c.s === undefined) c.s = (k * 5) % 16; if (go) c.s = (c.s + 1) % 16; const q = WAY[LAP[c.s]]; c.dir = c.s && c.s <= 8 ? 1 : -1; c.x1 = q[0]; c.y1 = q[1]; c.rot = q[2]; c.rung = q[3];
      c.knock = go ? 0.4 + 0.6 * c.f : 0; c.t0 = this.now; c.t1 = this.snap(T, this.now + (go ? 0.15 + 0.13 * (1 - c.f) : 0.4) * sr, 0.06 * sr); return;
    }
    if (kind === 9) {                                   // the axolotl: over to the glass, and there it sings
      const go = c.f > 0.05 || fed, R = this.rungs(T); c.t0 = this.now; c.knock = go ? 0.4 + 0.6 * c.f : 0; c.rung = Math.floor(H(1) * Math.min(5, R.length) * 0.999);
      c.x1 = go ? (c.x0 < 0.5 ? 0.92 : 0.08) : 0.25 + 0.5 * H(2); c.y1 = clamp(top * (0.3 + 0.5 * H(3)), 0.05, top);
      c.t1 = go ? this.snap(T, this.now + Math.max((0.45 + 0.9 * (1 - c.f)) * slow, 4.4 * this.gap(T)) * sr, 0.3 * sr) : Math.round(this.now + (1.7 + 1.5 * H(4)) * T.slow * sr); return;
    }
    const school = kind === 2, eel = kind === 5, pace = school ? 1.7 : eel ? 1.5 : 1, dur = 0.115 * pace * slow / Math.max(0.05, c.f), go = c.f > 0.13 || fed;
    const R = this.rungs(T), rung = Math.floor(H(1) * R.length * 0.999);
    c.t0 = this.now;
    if (!go) { c.knock = 0; c.x1 = 0.22 + 0.56 * H(2); c.y1 = clamp((0.2 + 0.6 * H(3)) * top, 0.05, top - 0.04); c.t1 = Math.round(this.now + (1.6 + 1.8 * H(4)) * T.slow * sr); return; }
    const right = c.x0 < 0.5; c.x1 = right ? 0.96 : 0.04; if (H(5) < 0.18) c.x1 = 0.3 + 0.4 * H(6);      // now and then the floor or the surface, not a side
    const mid = c.x1 > 0.05 && c.x1 < 0.95; c.rung = fed ? R.length - 1 - (rung % 2) : rung;
    c.y1 = clamp(((c.rung + 0.5) / R.length) * top, 0.05, top - 0.03); if (mid) c.y1 = c.rung > R.length / 2 ? top : 0.03; if (fed) { c.x1 = clamp(T.fedx + (H(6) - 0.5) * 0.2, 0.06, 0.94); c.y1 = top; }
    c.knock = 0.25 + 0.75 * c.f; c.runs = school ? 3 + (n % 2) : 1; c.updown = H(7) < 0.5 ? -1 : 1;
    c.t1 = this.snap(T, this.now + (fed ? 0.2 : dur) * sr, 0.07 * sr);
  }
  gap(T) { const g = GRIDB[T.V.grid]; return g ? Math.min(0.5, g) * 60 / this.bpm : 0.17; }      // from one call of the axolotl to the next
  arrive(T, c, k) {                                     // it is there: the knock
    const V = T.V, kind = c.kind, off = c.t1 - this.now, key = this.key(T);
    c.x0 = c.x1; c.y0 = c.y1;
    if (c.knock > 0) {
      if (kind !== 9 && !(kind === 7 && !c.bites)) { c.flash = c.t1; c.at = [c.x1, c.y1]; }
      if (kind === 7) {
        const R = this.rungs(T), side = c.x1 > 0.5 ? 1 : -1;
        if (!c.bites) { c.lure = c.t1; this.ping(T, R[Math.max(0, R.length - 1 - [0, 2, 1][c.m % 3])] + (key < 66 ? 12 : 0), 0.085 * c.knock, 2, 0.12, off, c.x1, 0.02); }
        else { c.bite = c.t1; this.ping(T, Math.max(28, key - 12), 0.27 * c.knock, 0.55, 0.3, off, c.x1, 0.2, 0.9); this.ping(T, key, 0.1 * c.knock, 0.35, 0.7, off, c.x1, 0.3); T.v1 += side * 1.6; T.v2 += 2.2; T.wet = Math.max(T.wet, 0.35 * V.splash); if (V.heat > 0.15) for (let q = 0; q < 2; q++) this.bubble(T, off / this.sr + 0.05 + 0.08 * q, 0.2 * V.splash, hash(this.seed, T.i, c.n * 4 + q, 61), 12); }
      }
      else if (kind === 8) { const R = this.rungs(T); this.ping(T, R[Math.min(c.rung, R.length - 1)], 0.2 * c.knock, 0.42, 0.14, off, c.x1, 0.04, 0.3); }
      else if (kind === 9) { const R = this.rungs(T), g = this.gap(T); for (let q = 0; q < 4; q++) this.queue.push({ t: this.now + Math.max(0, Math.round(off + q * g * this.sr)), T, c, song: [2, R[Math.min(R.length - 1, c.rung + (q & 1 ? 2 : 0))], 0.15 * c.knock * (0.3 + 0.7 * q / 3), Math.min(0.34, g * 1.25), c.x1, -4] }); }
      else if (kind === 3) { T.swell = Math.max(T.swell || 0, c.knock); T.swellT = 0; T.v2 += 0.8; }
      else if (kind === 4) this.ping(T, key + (c.turn ? 0 : c.n & 1 ? 12 : 7) + (key < 54 ? 12 : 0), 0.2 * c.knock, 0.2, 0.6, off, c.x1, 0.16);
      else if (kind === 5) { const R = this.rungs(T); this.sing(T, 0, R[clamp(c.rung, 0, R.length - 1)] + (key < 50 ? 12 : 0), 0.085 * (0.4 + 0.6 * c.knock), 0.09 + 0.16 * hash(this.seed, T.i, c.n, 41), c.x1, 0); T.v2 += 1.5; }
      else {
        const R = this.rungs(T);
        for (let q = 0; q < c.runs; q++) { const r = clamp(c.rung + q * c.updown, 0, R.length - 1); this.ping(T, R[r] + (kind === 2 ? 12 : 0), (kind === 2 ? 0.075 : 0.17) * c.knock * (1 - 0.12 * q), kind === 2 ? 0.4 : 1, kind === 2 ? 0.6 : 0.3 + 0.3 * c.knock, off + q * 0.034 * this.sr, c.x1, 0.06); }
        T.v1 += (c.x1 > 0.5 ? 1 : -1) * 0.5 * c.knock; if (c.y1 >= this.top(T) - 0.01) T.wet = Math.max(T.wet, 0.25 * V.splash);
      }
    }
    if (kind === 3 && c.f < 0.05) c.knock = 0;
    this.leg(T, c, k);
  }
  // the whale (1): one long note that glides to its pitch. The eel (0): a crackle at the note, all sidebands. The axolotl (2): a short call that scoops up to it
  sing(T, kind, note, amp, secs, x, from) {
    let p = null, low = null; for (const q of this.songs) { if (!q.on) { p = q; break; } if (!low || q.amp < low.amp) low = q; }
    if (!p) return;                                     // six at once is a choir already
    p.on = true; p.kind = kind; p.T = T.i; p.f1 = hz(note); p.f0 = hz(note + from); p.amp = amp; p.t = 0; p.n = Math.round(Math.min(8, secs) * this.sr); p.ph = 0; p.pm = 0; p.g = this.hear(T, p.f1); p.e = 0; p.q = 1; p.end = false;
    const pan = clamp(0.5 + (x - 0.5) * T.V.spread, 0, 1), up = this.lift(T); p.gl = up * Math.cos(pan * Math.PI / 2); p.gr = up * Math.sin(pan * Math.PI / 2);
  }
  // a knock: a small ring of two partials at its own note, and the touch itself. It waits in a queue for its moment
  ping(T, note, amp, long, hard, off, x, tick, fall = 0, kind = 0) { if (this.queue.length < 96) this.queue.push({ t: this.now + Math.max(0, Math.round(off)), T, note, amp, long, hard, x, tick, fall, kind }); }
  sound(q, off) {
    if (q.song) { q.c.flash = q.t; q.c.at = [q.c.x1, q.c.y1]; this.sing(q.T, ...q.song); return; }
    const T = q.T, V = T.V, M = MATS[V.material], Q = STONE[q.kind], sr = this.sr; let p = null, low = null;
    for (const v of this.pings) { if (!v.on) { if (!p) p = v; } else if (v.T === T.i && v.note === q.note && v.kind === q.kind && !v.fall && !q.fall) { p = v; break; } else if (!low || v.a < low.a) low = v; }
    if (!p) { if (low.a > q.amp) return; p = low; for (let i = 0; i < 2; i++) this.fades.push({ re: p.re[i], im: p.im[i], c: p.c[i], s: p.s[i], gl: p.gl * p.g[i], gr: p.gr * p.g[i], n: FADE }); p.on = false; }      // all in use: the quietest is let go softly, or the new one, if that is quieter still
    const hard = Q ? Math.min(1, q.hard + Q.hard) : q.hard, f = Math.min(hz(q.note), sr * 0.4), tc = 0.0032 * Math.pow(0.045, hard), t = Math.max(0.04, 0.75 * (Q ? Q.k : M.k) * q.long * Math.pow(4, V.ring - 0.55) * Math.pow(523 / f, 0.35)), r1 = Q ? Q.r : this.ratio(T, 1);
    if (!p.on) {                                        // a place that rings already is struck again where it is; a new one starts here
      const pan = clamp(0.5 + (q.x - 0.5) * V.spread, 0, 1);
      p.on = true; p.a = 0; p.T = T.i; p.note = q.note; p.kind = q.kind; p.re = [0, 0]; p.im = [0, 0]; p.g = [this.hear(T, f), this.hear(T, f * r1)]; p.tick = 0; p.lp = 0; p.h0 = p.h1 = 0; p.age = 0; const up = this.lift(T); p.gl = up * Math.cos(pan * Math.PI / 2); p.gr = up * Math.sin(pan * Math.PI / 2); p.rng = (q.note * 7919 + T.i * 104729 + (this.now & 0xffff)) | 0;
    }
    p.f = f; p.fall = q.fall; p.d = [Math.pow(0.001, 1 / (t * sr)), Math.pow(0.001, 1 / (t * (Q ? 0.7 : 0.4) * sr))]; p.r = [1, r1]; this.turn(p);
    p.h0 = q.amp; p.h1 = f * r1 > sr * 0.45 ? 0 : q.amp * (Q ? Q.g : 0.3) / (1 + Math.pow(2 * f * r1 * tc, 2)); p.hi = 0; p.off = off; p.a = Math.max(p.a || 0, q.amp); { const h = Math.min(1, V.hard * 1.8); p.tn = q.tick * q.amp * (0.12 + 0.88 * h * h); p.tl = 0.1 + 0.3 * h; }      // (a soft hand: the touch is felt, not heard)
    p.td = Math.exp(-1 / ((0.0016 + 0.008 * q.tick) * sr));
    this.strike(T, q.amp * 0.12, q.hard, 0.5, q.x);
  }
  turn(p) { p.c = []; p.s = []; for (let i = 0; i < 2; i++) { const w = TAU * Math.min(p.f * p.r[i] * (1 + p.fall * Math.exp(-p.age / 0.028)), this.sr * 0.45) / this.sr; p.c[i] = p.d[i] * Math.cos(w); p.s[i] = p.d[i] * Math.sin(w); } }
  bubble(T, after, amp, h, up = 24) {
    let p = null; for (const q of this.bubs) if (!q.on) { p = q; break; }
    if (!p) return;
    const R = this.rungs(T), big = LIQS[T.V.liquid].bub; let f = hz(R[Math.floor(h * R.length * 0.999)] + up); while (f < 650 * big) f *= 2; while (f > 4200 * big) f /= 2;
    const r = 3.26 / f, d = 0.13 / r + 0.0072 * Math.pow(r, -1.5);
    p.on = true; p.age = 0; p.off = Math.round(after * this.sr); p.f = f; p.ph = 0; p.a = amp * 0.3; p.d = Math.exp(-d * 0.6 / this.sr); p.rise = d * 0.035 / this.sr; p.up = 1; p.x = 0.2 + 0.6 * h; p.T = T.i; p.life = p.off; p.g = this.hear(T, f);
    const pan = 0.5 + (p.x - 0.5) * T.V.spread, lv = this.lift(T); p.gl = lv * Math.cos(pan * Math.PI / 2); p.gr = lv * Math.sin(pan * Math.PI / 2);
  }
  // ---- how the tank moves
  span(T, k) { const hard = k === 4 ? (T.mv >= 0.7 ? 1 : T.mv >= 0.4 ? 0.5 : 0.25) : 1; return Math.max(TICK * 4, Math.round(BEATS[k] * SPEED[T.V.speed] * hard * 60 / this.bpm * this.sr)); }      // LAUNCH: the harder the hit, the longer the flight
  move(T, hit) {                                        // a note, or another motion chosen: it begins
    const V = T.V, k = V.motion, was = this.pose(T, this.now), on = k > 0 && (hit || T.held);
    T.mf = V.force * (0.45 + 0.55 * T.mv); T.mw = k;
    if (on && !TURNS[k] && T.mk === k && T.ma > 0.1) return;      // pushed again, a swing keeps its time
    T.mk = on && V.force > 0.01 ? k : 0; T.m0 = this.now; T.mn = 0; T.ma = k === 1 || k === 8 || k === 11 ? 0.05 : T.mf;
    if (T.mk) { T.mp = this.span(T, k); this.plan(T); }
    this.ease(T, was);
  }
  ease(T, was) { const is = this.pose(T, this.now, true); T.from = {}; for (const q of ["ang", "x", "y", "z", "air", "phi"]) T.from[q] = was[q] - is[q]; for (const q of ["ang", "phi"]) T.from[q] -= TAU * Math.round(T.from[q] / TAU); T.fromT = this.now; }
  // one movement's knocks: p the moment (0 to 1), j the stone, x y where it lands, r the rung of the scale, a how loud, l how long, h how hard
  events(T, k, n, mp) {
    const ev = [], H = (q) => hash(this.seed * 977 + T.i, k, n, q), Z = (q) => hash(this.seed * 977 + T.i, k, 0, q + 100), R = this.rungs(T).length, many = T.V.many;
    const add = (p, o) => {                             // MANY: fewer than three leave some out, more than three land in pairs
      if (o.j === undefined) { ev.push({ p, ...o }); return; }
      if (o.j >= many) { if (o.s || o.th || o.w || o.b) ev.push({ p, ...o, j: undefined, a: 0 }); return; }
      ev.push({ p, ...o }); if (o.a && o.j + 3 < many) ev.push({ p: Math.min(0.9998, p + 60 / this.bpm * this.sr / 8 / mp), j: o.j + 3, x: clamp(o.x + (o.x > 0.5 ? -0.14 : 0.14), 0.04, 0.96), y: o.y, r: o.r + 2, o: o.o, a: o.a * 0.6, l: o.l, h: o.h, t: o.t });
    };
    if (k === 1) { add(0.25, { b: 0.8 }); add(0.75, { b: 0.8 }); add(0.25, { j: 0, x: 0.96, y: 0, r: 2, a: 0.07, l: 1.3, h: 0.1 }); add(0.28, { j: 1, x: 0.9, y: 0 }); add(0.75, { j: 0, x: 0.04, y: 0, r: 1, a: 0.07, l: 1.3, h: 0.1 }); add(0.78, { j: 1, x: 0.1, y: 0 }); }
    if (k === 2) { const a = 2 + Math.floor(Z(1) * 3), b = Math.floor(Z(2) * 3), up = n % 4 === 3 ? 1 : 0; add(0.25, { j: 0, x: 0.97, y: 0, r: a + up, a: 0.17, l: 1, h: 0.35, w: 0.3 }); add(0.3125, { j: 1, x: 0.88, y: 0, r: a + 2, a: 0.1, l: 0.8, h: 0.35 }); add(0.75, { j: 0, x: 0.03, y: 0, r: b + up, a: 0.15, l: 1, h: 0.35, w: 0.3 }); add(0.8125, { j: 1, x: 0.12, y: 0, r: b + 2, a: 0.09, l: 0.8, h: 0.35 }); }
    if (k === 3) [[0.5, 1], [0.75, 0.62], [0.875, 0.4], [0.9995, 0.3]].forEach(([p, a], i) => add(p, { j: i % 3, x: 0.15 + 0.7 * H(i), y: 0, r: [0, 2, 3, 4][i], a: 0.15 * a, l: 0.6, h: 0.45, s: 0.5 * a, th: 0.2 * a, w: 0.5 * a }));
    if (k === 4) { [0.125, 0.1875, 0.25].forEach((p, i) => add(p, { j: i, x: 0.2 + 0.3 * i, y: 0.93, r: 3 + i * 2, a: 0.07, l: 1.3, h: 0.3 })); add(0, { w: 0.5 }); add(0.5, { s: 1, th: 0.5, w: 1 }); [0.5, 0.5625, 0.625, 0.6875, 0.75].forEach((p, i) => add(p, { j: i % 3, x: 0.1 + 0.8 * H(i), y: 0, r: 6 - i, a: 0.2 * (1 - 0.14 * i), l: 0.9, h: 0.5 })); }
    if (k === 5) for (let q = 0; q < 4; q++) { const top = R - 1 - Math.floor(H(q) * 3), side = q & 1 ? 0.04 : 0.96; for (let i = 0; i < 3; i++) add(Math.min(0.9995, (q + 0.5 + i * 0.25) / 4), { j: i, x: Math.abs(side - i * 0.12), y: 0, r: top - i * 2, a: 0.17 - 0.025 * i, l: 0.75, h: 0.5, w: i ? 0 : 0.3 }); }
    if (k === 6) { T.bumps = Array.from({ length: 16 }, (_, i) => i === 6 || i === 10 || i === 0 || Z(i) < 0.3 ? 0.35 + 0.65 * Z(i + 20) : 0); T.bumps.forEach((b, i) => { if (b && (i || n)) add(i / 16, { j: i % 3, x: 0.1 + 0.8 * Z(i + 40), y: 0, r: Math.floor(b * 6), a: 0.17 * b, l: 0.45, h: 0.6, s: 0.22 * b, w: 0.3 * b, t: 0.12 }); }); }
    if (k === 7) [0, 2, 3, 5, 7, 5, 3, 2].forEach((r, i) => { if (i || n) add(i / 8, { j: i % 3, x: 0.5 + 0.46 * Math.sin(TAU * i / 8), y: 0.05, r, a: 0.13 + 0.05 * Math.cos(TAU * i / 8), l: 0.9, h: 0.35 }); });
    if (k === 8) for (let i = 0; i < 4; i++) { const step = (n * 4 + i) % (2 * R - 2); add(i / 4, { j: i % 3, x: 0.5 + 0.46 * Math.sin(TAU * i / 4), y: 0.1 + 0.4 * step / (2 * R), r: step < R ? step : 2 * R - 2 - step, o: 12, a: 0.1, l: 0.3, h: 0.3 }); }
    if (k === 9) [1, 0.4, 0.7, 0.45].forEach((a, i) => { for (let q = 0; q < 2; q++) if (!q || H(i) < 0.35) add((i + q * 0.5) / 4, { j: (i + q) % 3, x: (i + q) & 1 ? 0.05 : 0.95, y: 0.2 * H(i + 8), r: Math.floor(H(i * 2 + q + 16) * R), o: 12, a: 0.11 * a * (q ? 0.6 : 1), l: 0.15, h: 0.7, t: 0.35, w: 0.25 * a }); });
    if (k === 10) { [4, 8, 12, 15, 18, 20, 21, 22, 23].forEach((q, i) => add(q / 32, { j: i % 3, x: 0.96 - 0.1 * (i % 3), y: 0, r: i, a: 0.06 + 0.012 * i, l: 0.6, h: 0.3 + 0.03 * i })); add(0.75, { s: 1, th: 0.55, w: 1 }); [24, 25, 26, 27, 28].forEach((q, i) => add(q / 32, { j: i % 3, x: 0.1 + 0.8 * H(i), y: 0, r: 7 - i * 2, a: 0.2 * (1 - 0.13 * i), l: 0.8, h: 0.5 })); add(0.9995, { s: 0.25, j: 0, x: 0.3, y: 0 }); }
    if (k === 11) for (let i = 0; i < 5; i++) add((1 + 3 * i + Math.floor(H(i) * 2)) / 16, { j: i % 3, x: H(i + 5) < 0.5 ? 0.05 : 0.95, y: 0.2 + 0.6 * H(i + 10), r: Math.floor(H(i + 15) * R), o: 12, a: 0.075, l: 1.8, h: 0.12 });
    return ev.sort((a, b) => a.p - b.p);
  }
  plan(T) {
    const ev = this.events(T, T.mk, T.mn, T.mp); for (const s of T.st) { s.p0 = 0; s.next = null; }
    for (let i = ev.length - 1; i >= 0; i--) if (ev[i].j !== undefined) { const s = T.st[ev[i].j]; ev[i].nx = s.next; s.next = ev[i]; }
    T.me = ev; T.mi = 0;
  }
  fire(T, e, off) {
    const V = T.V, A = 1.55 * Math.pow(T.ma, 0.7), at = this.now + off, Q = STONE[V.stones], key = this.key(T);
    if (e.j !== undefined) { const s = T.st[e.j]; s.x = e.x; s.y = e.y; s.p0 = e.p; s.next = e.nx; if (e.a) { s.flash = at; const R = this.rungs(T); this.ping(T, R[clamp(e.r, 0, R.length - 1)] + Math.max(e.o || 0, Q ? Q.up : 0), e.a * A * (Q ? 0.8 : 1), e.l, e.h, off, clamp(e.x + (T.px || 0), 0, 1), e.t || 0.05, 0, V.stones); } }
    if (e.s) { this.strike(T, 0.3 * e.s * A * 0.7, V.hard, e.s, 0.5); T.hit = at; T.dropE = Math.max(T.dropE, e.s); T.v1 += T.side * e.s * 3; T.side = -T.side; }
    if (e.th) this.ping(T, Math.max(28, key - (e.th > 0.4 ? 24 : 12)), e.th * A * 0.6, 0.7, 0.02, off, 0.5, 0.05, 1.4);
    if (e.b) { T.swell = Math.max(T.swell || 0, e.b * T.ma * 1.5); T.swellT = 0; }
    if (e.w) { T.wet = Math.max(T.wet, e.w * V.splash * Math.min(1, A)); T.v2 += e.w * 3 * T.ma * (T.mn & 1 ? -1 : 1); if (e.w >= 0.3) { T.spl = at; T.spa = e.w * T.ma; } const n = e.w > 0.45 && V.heat > 0.15 ? Math.round(V.splash * 6 * e.w * Math.min(1, V.water * 2.5)) : 0; for (let q = 0; q < n; q++) this.bubble(T, 0.05 + 0.3 * hash(this.seed, T.i, T.mn * 16 + q, 31), 0.2 * e.w, hash(this.seed, T.i, T.mn * 16 + q, 32), 14); }
  }
  // where the tank is at a moment. ang: turned (right is more). x, y: moved, in tank heights. z: near 1, far 0. phi: which way is up for the water. air: how weightless. Pure: the same moment gives the same place
  pose(T, t, bare) {
    const k = T.mk || T.V.motion, A = T.mk ? T.ma : 0, V = Math.pow(A, 0.6), sd = T.msd, P = { ang: 0, x: 0, y: 0, z: 1, air: 0, phi: 0, p: 0, k }, p = P.p = T.mk ? clamp((t - T.m0) / T.mp, 0, 1) : 0, w = TAU * p, sin = Math.sin;
    if (k === 1) { P.ang = sd * V * 0.3 * sin(w); P.x = sd * V * 0.1 * sin(w); P.phi = -P.ang; }
    if (k === 2) { P.ang = sd * V * 0.5 * sin(w); P.x = -1.55 * sin(P.ang); P.y = 1.55 * (1 - Math.cos(P.ang)); P.phi = -0.4 * P.ang; }
    if (k === 3) { P.y = 0.24; if (A) { const h = p < 0.5 ? [0, 0.5] : p < 0.75 ? [0.5, 0.25] : p < 0.875 ? [0.75, 0.125] : [0.875, 0.125], u = clamp((p - h[0]) / h[1], 0, 1); P.y += V * 1.05 * h[1] * h[1] * 4 * 4 * u * (1 - u); P.ang = sd * V * 0.1 * sin(TAU * u / 2) * h[1] * 2; P.air = 0.35 * V * sin(Math.PI * u) * h[1] * 2; } P.phi = -P.ang; }
    if (k === 4) { P.y = 0.1; const u = p * 2; if (A && u < 1) { P.y += V * 1.3 * 4 * u * (1 - u); P.ang = sd * V * 0.35 * sin(TAU * u); P.air = sin(Math.PI * Math.min(1, u * 1.02)); } else if (A && p < 0.625) { const q = (p - 0.5) * 8; P.y += V * 0.22 * q * (1 - q); } P.phi = -P.ang * (1 - P.air); }
    if (k === 5) { P.y = 0.32; P.ang = sd * (w - 0.35 * sin(2 * w) * 0.5); P.phi = -P.ang; }
    if (k === 6) { P.y = 0.2; if (T.bumps && A) { const s = 16 * p, G = (q) => { let v = 0; for (let i = 0; i < 16; i++) { const d = Math.abs(((q - i) % 16 + 24) % 16 - 8); v = Math.max(v, T.bumps[i] * Math.max(0, 1 - d / 0.7)); } return v; }, f = G(s), r = G(s - 3.2); P.y += V * 0.12 * (f + r); P.ang = -V * 0.2 * (f - r); } P.phi = -P.ang; }
    if (k === 7) { P.z = T.mk ? 0.5 + 0.5 * Math.cos(w) : 1; P.x = sd * 0.72 * sin(w); P.y = 0.12 + 0.42 * (1 - P.z); P.ang = sd * V * 0.22 * sin(w); P.phi = -0.4 * P.ang; }
    if (k === 8) { P.y = 0.18; P.ang = 0.05 * V * sin(w); }
    if (k === 9) { P.y = 0.12; P.x = V * 0.11 * sin(w * 4); P.ang = V * 0.09 * sin(w * 4 + 1); P.phi = -2 * P.ang; }
    if (k === 10) {                                     // over on its side about the corner it stands on, and back
      const sh = this.shape(T), W = sh.asp * sh.hs / 2, H = sh.hs / 2, a = p < 0.625 ? 0.8 * Math.pow(p / 0.625, 1.6) : p < 0.75 ? 0.8 + (Math.PI / 2 - 0.8) * Math.pow((p - 0.625) * 8, 2) : p < 0.875 ? Math.PI / 2 - 0.12 * sin(Math.PI * Math.min(1, (p - 0.75) * 16)) : Math.PI / 2 * (0.5 + 0.5 * Math.cos(Math.PI * (p - 0.875) * 8)), c = Math.cos(a), s = sin(a);
      P.ang = A ? sd * a : 0; if (A) { P.x = sd * (W - W * c + H * s - 0.55 * Math.min(1, a)); P.y = -H + W * s + H * c; } P.phi = -P.ang;
    }
    if (k === 11) { const L = TAU * (T.mn + p); P.y = 0.25 + V * (0.3 + 0.14 * sin(L * 2)); P.x = V * 0.45 * sin(L); P.ang = V * 0.45 * sin(L * 0.5); P.air = clamp(A * 2.5, 0, 1); P.phi = -P.ang * 0.3; }
    if (T.lift) P.y += T.lift * 0.5;
    if (T.from && !bare) { const e = Math.exp(-(t - T.fromT) / (0.085 * this.sr)); if (e > 0.004) for (const q in T.from) P[q] += T.from[q] * e; }
    if (T.lean) { P.ang += T.lean; P.phi -= T.lean; P.y += Math.abs(sin(T.lean)) * 0.28; }      // TILT: leant by hand, under whatever motion it has
    return P;
  }
  // ---- the touches (the pads' four rows, and the page's)
  touch(kind, i, down, vel = 100, x = 0.5) {
    const T = this.tanks[i], v = vel / 127;
    if (kind === "tap") { if (down) { this.act(this.v.onhit, this.now); if (T.note !== this.home[i]) this.retune(T, this.home[i]); this.over(T, null); T.held = true; T.ghost = false; this.tap(T, v, x); } else T.held = false; }
    if (kind === "shake") { T.shake = down ? 0.35 + 0.65 * v : 0; if (down) { T.used = this.now; if (T.loud < 0.02) this.strike(T, 0.12 * v, T.V.hard, v, 0.5); } }
    if (kind === "feed" && down) { T.fed = this.now + Math.round((1 + 2 * v) * this.sr); T.fedx = x; T.used = this.now; T.c0.forEach((c, k) => { if (k < this.kinds(T)) { this.where(c); c.f = Math.max(c.f, 0.45); this.leg(T, c, k); } }); }
    if (kind === "drop") { if (down) { T.up = true; T.land = -1; T.used = this.now; } else if (T.up) { T.up = false; T.fallT = this.now; const g = (T.V.grid ? GRIDB[T.V.grid] : this.playing ? 0.5 : 0) * 60 / this.bpm * this.sr, t = this.now + 0.12 * this.sr; T.land = Math.round(g ? this.anchor + Math.ceil((t - this.anchor) / g) * g : t); T.dropv = v; } }
  }
  // ---- the clip under the rack: sixteen steps, each with its notes and its locks
  play(on) { if (on && !this.playing) { this.playing = true; this.anchor = this.next = this.now + TICK; this.step = -1; this.acted = -1e9; this.own(false); } else if (!on && this.playing) { this.playing = false; this.step = -1; this.offs = []; this.own(false); for (const T of this.tanks) if (T.seq) { T.held = false; T.seq = false; } this.later = []; this.calm(); } }
  clock() {
    const end = this.now + TICK, st = 15 / this.bpm * this.sr;
    if (this.offs.length) this.offs = this.offs.filter((o) => { if (o.t >= end) return true; const T = this.tanks[o.i]; if (T.count === o.n) { T.held = false; T.seq = false; } return false; });
    if (this.playing) while (this.next < end) {
      this.step = (this.step + 1) % 16; const s = this.clip && this.clip[this.step];
      this.at0 = this.next; if (s && s.on && s.n.length) { const L = s.lock || null; for (const n of s.n) { const i = this.noteOn(n, s.vel, L, 0.3 + 0.4 * (this.step & 1)); if (i >= 0) { this.tanks[i].seq = true; this.offs.push({ t: this.next + st * (s.len - 0.08), i, n: this.tanks[i].count }); } } }
      else if (s && s.lock) { this.act(s.lock.onhit || 0, this.next); for (const T of this.tanks) if (T.held) this.over(T, { ...(T.locked ? T.V : {}), ...s.lock }, s.lock.onhit ? this.heard() : T.base); }      // a step with locks and no note: what is held takes them, and what it threw
      this.at0 = 0;
      this.next += st;
    }
    if (this.later.length) this.later = this.later.filter((q) => { if (q.t >= end) return true; const i = this.noteOn(q.note, q.vel * 127, q.L, q.x, true, q.base); if (i >= 0) this.offs.push({ t: this.now + st * 1.5, i, n: this.tanks[i].count }); return false; });
  }
  // ---- a tick: 64 frames
  tick() {
    this.clock();
    const sr = this.sr, L = this.L, R = this.R, dt = TICK / sr;
    L.fill(0); R.fill(0);
    for (const T of this.tanks) {
      const V = T.V, M = MATS[V.material], Q = LIQS[V.liquid], sh = this.shape(T), w = V.water, kinds = this.kinds(T), cold = Math.max(0, 0.5 - V.heat) * 2, hot = Math.max(0, V.heat - 0.5) * 2, ice = 1 - cold * cold;
      const f0 = hz(this.key(T)), W = clamp(0.3 * Math.sqrt(261.6 / f0), 0.12, 0.6) * Math.sqrt(sh.asp / 1.15), h = Math.max(0.01, w * W * 1.2);
      T.slow = Math.min(12, 1 / Math.max(0.08, 1 - 0.95 * cold)); T.dropE *= Math.exp(-dt / 0.04);
      if (T.land >= 0 && T.land < this.now + TICK) { T.land = -1; this.tap(T, 1, 0.5); T.v1 *= 1.8; T.wet = Math.max(T.wet, V.splash); T.f = V.nerves > 0 ? 1 : 0; this.ping(T, this.key(T) - 12, 0.22, 0.5, 0.05, 0, 0.5, 0.3); T.lift = 0; }
      if (T.up) T.lift += (1 - T.lift) * dt * 5; else if (T.land >= 0) T.lift = Math.max(0, 1 - Math.pow((this.now - T.fallT) / Math.max(1, T.land - T.fallT), 2));
      // the water: two standing waves, let ring down
      const g = T.up || T.land >= 0 ? 0.6 : 9.81, w1 = Q.run * Math.sqrt(g * Math.PI / W * Math.tanh(Math.PI * h / W)), w2 = Q.run * Math.sqrt(g * 2 * Math.PI / W * Math.tanh(2 * Math.PI * h / W));
      // the motion: its path, its knocks, and which way it throws the water
      if (T.mw !== V.motion) this.move(T, false);
      if (T.mk) {
        if (T.held) { T.mf = V.force * (0.45 + 0.55 * T.mv); const rise = T.mk === 1 || T.mk === 8 || T.mk === 11 ? 0.3 : 0.05; T.ma += (T.mf - T.ma) * (1 - Math.exp(-dt / rise)); }
        else if (!TURNS[T.mk]) T.ma *= Math.exp(-dt / clamp(0.7 * T.mp / sr, 0.45, 1.3));
        const mp = this.span(T, T.mk); if (mp !== T.mp) { T.m0 = this.now - (this.now - T.m0) / T.mp * mp; T.mp = mp; }      // another speed: it goes on from where it is
        for (let guard = 0; T.mk && guard < 4; guard++) {
          while (T.mi < T.me.length && T.m0 + T.me[T.mi].p * T.mp < this.now + TICK) { const e = T.me[T.mi++]; this.fire(T, e, Math.max(0, T.m0 + e.p * T.mp - this.now)); }
          if (T.m0 + T.mp >= this.now + TICK) break;
          if (T.held || !TURNS[T.mk]) { T.m0 += T.mp; T.mn++; this.plan(T); } else this.rest(T);
        }
        if (T.mk && T.ma < 0.05 && !T.held) this.rest(T);
      }
      // TILT: the hand's lean. Past a little of it the loose stones slide to the low side, each heard as it arrives
      const to = (V.tilt - 0.5) * 2, lean = Math.abs(to) < 0.02 ? 0 : to * 0.95; T.lean += (lean - T.lean) * (1 - Math.exp(-dt / 0.05)); if (Math.abs(T.lean) < 1e-4) T.lean = 0;
      const side = T.lean > 0.1 ? 1 : T.lean < -0.1 ? -1 : 0;
      if (side && side !== T.lside) { if (!T.mk && (T.held || T.loud > 0.0003)) { const n = V.many, R1 = this.rungs(T).length; T.slides = []; for (let j = 0; j < n; j++) { const s = T.st[j], t = this.snap(T, this.now + (0.1 + 0.055 * j) / Math.sqrt(Math.abs(T.lean)) * sr, 0.04 * sr) + (V.grid ? j * GRIDB[V.grid] * 60 / this.bpm * sr : 0); s.x0 = s.x; s.t0 = this.now; s.t1 = t; s.x1 = side > 0 ? 0.96 - 0.11 * j : 0.04 + 0.11 * j; T.slides.push({ t, j, r: side > 0 ? j * 2 % R1 : (R1 - 1 - j * 2 + R1 * 2) % R1 }); } } T.lside = side; }
      if (T.slides.length) T.slides = T.slides.filter((q) => { if (q.t >= this.now + TICK) return true; const s = T.st[q.j], S = STONE[V.stones], R1 = this.rungs(T); s.x = s.x1; s.y = 0; s.flash = q.t; s.t1 = 0; this.ping(T, R1[clamp(q.r, 0, R1.length - 1)] + (S ? S.up : 0), 0.15 * (0.5 + 0.5 * Math.abs(T.lean)), 0.9, 0.4, Math.max(0, q.t - this.now), s.x, 0.05, 0, V.stones); return false; });
      const P = this.pose(T, this.now + TICK), mA = T.mk ? T.ma : 0; T.dr = 0.55 * Math.sin(P.phi) * (1 - P.air); T.px = clamp(P.x * 0.35, -0.4, 0.4);
      if (T.shake) { T.v1 += T.shake * 60 * dt * Math.sign(T.v1 || 1); T.f = Math.max(T.f, T.shake * 0.8 * (V.nerves > 0 ? 1 : 0)); T.c0.forEach((c, k) => { if (k < kinds && c.f < T.f * 0.6) { this.where(c); c.f = T.f; this.leg(T, c, k); } }); T.wet = Math.max(T.wet, 0.6 * V.splash); }
      const dead = 60 * Math.pow(cold, 4); T.v1 += (-w1 * w1 * (T.s1 - T.dr) - (Q.damp + 2 * mA + dead) * T.v1) * dt; T.s1 += T.v1 * dt; T.v2 += (-w2 * w2 * T.s2 - (Q.damp * 1.7 + dead) * T.v2) * dt; T.s2 += T.v2 * dt;
      T.s1 = clamp(T.s1, -1.2, 1.2); T.v1 = clamp(T.v1, -14, 14); T.s2 = clamp(T.s2, -1.5, 1.5);
      const b1 = T.s1 * (1 + 2 * mA), glide = P.k === 4 && P.air > 0 && mA ? 0.022 * mA * (1 - 4 * P.p) : P.k === 7 && mA ? -0.006 * mA * Math.sin(TAU * P.p) * T.msd : P.k === 11 ? 0.004 * mA * Math.sin(TAU * P.p * 4) : 0, tm = this.now / sr;
      const shiver = hot * hot * (0.0045 * Math.sin(TAU * 7.1 * tm + T.i * 2) + 0.0035 * Math.sin(TAU * 11.3 * tm + T.i)), bend = V.slosh * V.slosh * 0.085 * Q.bend * ice * clamp(0.12 + 2.4 * w * w * w / (1 + 2 * w * w * w * w), 0, 1);      // water near the rim moves the note; a dry tank stands still
      // the ear: how deep it is under the surface as it leans and rolls, and so how much of the high sound is left
      T.phi = P.phi + clamp(T.s1 - T.dr, -1, 1) * (P.k === 8 ? 0.15 : 0.38) * ice; const slope = Math.tan(clamp(T.phi, -1.15, 1.15)), ball = Math.sqrt(w / Math.PI) - Math.hypot(V.earx - 0.5, V.eary - 0.5), deep = w < 0.02 ? -1 : lerp(w - slope * (V.earx - 0.5) * sh.asp + 0.07 * T.s2 * ice * Math.cos(TAU * V.earx) * Math.min(1, w * 3) - V.eary, ball, P.air);
      T.ed += (clamp(deep, -1, 1) - T.ed) * 0.35; T.wetEar = 0.5 + 0.5 * Math.tanh((T.ed + 0.02) / 0.05); T.fc = 2700 * Math.pow(2, -(1.9 * Math.tanh(T.ed / 0.07) + 2.4 * clamp(T.ed, 0, 1))) * Math.pow(f0 / 261.6, 0.55);
      // the creatures
      for (let k = 0; k < kinds; k++) {
        const c = T.c0[k], floor = Math.max(T.held ? V.nerves * (0.42 + 0.4 * hot) : 0, V.nerves * 0.45 * mA);
        c.f = Math.max(floor, c.f * Math.exp(-dt / (0.7 + 1.8 * V.nerves)));
        if (c.kind !== V.creature) { this.where(c); if (V.creature === 4) c.y0 = 0.02; this.leg(T, c, k); }      // another creature put in: it begins from where the last one was
        if (c.t1 <= c.t0) this.leg(T, c, k);
        let guard = 0; while (c.t1 < this.now + TICK && guard++ < 4) this.arrive(T, c, k);
      }
      T.f *= Math.exp(-dt / (0.7 + 1.8 * V.nerves));
      // boiling: bubbles while the tank sounds, each let go so that it reaches the top on the grid. Freezing: now and then the ice cracks
      if (hot > 0.03 && w > 0.03 && (T.held || T.loud > 0.004)) { if (T.bubT <= this.now) { const n = T.bubN++, rate = 0.6 + 15 * hot * hot, t = this.snap(T, this.now + (0.5 + hash(this.seed, T.i, n, 9)) / rate * sr, 0.03 * sr); this.bubble(T, (t - this.now) / sr, 0.2 + 0.2 * hash(this.seed, T.i, n, 10), hash(this.seed, T.i, n, 11)); T.bubT = t; } }
      if (cold > 0.5 && T.held && T.bubT <= this.now) { const n = T.bubN++; if (n) this.ping(T, this.rungs(T)[0] + 36 + Math.floor(hash(this.seed, T.i, n, 9) * 12), 0.02 * cold, 0.2, 1, 0, hash(this.seed, T.i, n, 10), 0.3); T.bubT = this.now + (0.4 + 1.6 * hash(this.seed, T.i, n, 11)) * sr; }
      // rain: drops on the glass, each a small blow on two or three of its modes
      if (V.rain > 0.01 && (T.held || T.loud > 0.003)) { if (T.rainT < this.now) T.rainT = this.now; while (T.rainT < this.now + TICK) { const n = T.rainN++, rate = 1.5 * Math.pow(2, V.rain * 5.4), fall = 0.12 * sr; let t = this.now - Math.log(1 - 0.98 * hash(this.seed, T.i, n, 51)) / rate * sr; if (V.rain < 0.6) t = Math.max(t, this.snap(T, t, 0.02 * sr)); if (T.held) T.rq.push({ t: t + fall, x: hash(this.seed, T.i, n, 52), n }); T.rainT = Math.max(this.now + 8, t); if (T.rq.length > 24) break; } }
      if (T.rq.length) T.rq = T.rq.filter((q) => { if (q.t < this.now - 0.1 * sr) return false; if (!q.hit && q.t < this.now + TICK) { q.hit = true; const a = (0.035 + 0.075 * hash(this.seed, T.i, q.n, 53)) * (0.55 + 0.45 * T.vel) * (1.25 - 0.55 * V.rain) * (1 - 0.3 * V.rub); for (let e = 0; e < 3; e++) { const j = Math.floor(hash(this.seed, T.i, q.n, 54 + e) * NR), f = f0 * this.ratio(T, RK[j]); if (f < sr * 0.45) T.ex[j] += a * Math.sqrt(this.body(T, RK[j])) * (e ? 0.6 : 1); } if (w > 0.05 && ice > 0.3 && hash(this.seed, T.i, q.n, 57) < 0.25 * V.splash) this.bubble(T, 0.02, 0.1, q.x, 24); } return true; });
      // the body
      const rel = T.held ? 1 : Math.pow(0.001, 1 / (Math.max(0.05, 6 * Math.pow(1 - V.damp, 3)) * sr)), rub = T.held ? Math.min(1, V.rub + 0.6 * this.press) : 0; let loud = 0, want = rub * 0.13 * (0.45 + 0.55 * T.vel), rise = 0.02 + 0.3 * V.rub * V.rub;
      if (T.swell) { T.swellT += dt; if (T.swellT > 0.55) T.swell = 0; else { const e = Math.sin(Math.PI * clamp(T.swellT / 0.55, 0, 1)); if (0.16 * T.swell * e > want) { want = 0.16 * T.swell * e; rise = 0.06; } } }
      for (let j = 0; j < NR; j++) loud += Math.abs(T.re[j]) + Math.abs(T.im[j]);
      T.loud = loud;
      for (let j = 0; j < NR; j++) loud += Math.abs(T.ex[j]);
      const near = this.lift(T) * (P.k === 7 ? 0.5 + 0.5 * P.z : P.k === 8 ? 1 - 0.45 * mA * (0.5 - 0.5 * Math.cos(TAU * P.p)) : 1), px = T.px + (V.earx - 0.5) * 0.24, pa = clamp(0.5 + (0.32 + px) * V.spread, 0, 1) * Math.PI / 2, pb = clamp(0.5 + (px - 0.32) * V.spread, 0, 1) * Math.PI / 2, pg = [near * Math.cos(pa), near * Math.sin(pa), near * Math.cos(pb), near * Math.sin(pb)], p0 = T.pg || pg, ck0 = T.ck, ck = T.ck + (Math.max(V.crack, Q.grit * w) - T.ck) * 0.3; T.ck = ck < 0.0005 ? 0 : ck;
      if (loud > 0.00002 || want > 0.0005) {
        const A = this.A, B = this.B; A.fill(0); B.fill(0); const eg = []; for (let k = 0; k < NM; k++) eg.push(this.hear(T, Math.min(f0 * this.ratio(T, k), sr * 0.45)) * this.pick(T, k));
        if (T.dry) for (let k = 0; k < NM; k++) T.eg[k] = eg[k];      // (from silence: heard at once from where the ear is)
        T.dry = false;
        for (let j = 0; j < NR; j++) {
          const k = RK[j], ab = RA[j], sg = ab ? -1 : 1, fr = f0 * this.ratio(T, k) * (1 + sg * M.split * (1 + 0.7 * k) + bend * (ab ? 0.75 * b1 - 0.5 * T.s2 : b1 + 0.2 * T.s2) * (k ? 0.6 : 1) + glide + shiver * (ab ? -1 : 1) + M.drop * T.dropE * T.dropE);
          if (fr > sr * 0.45) { T.re[j] = T.im[j] = T.ex[j] = 0; continue; }
          let d = Math.pow(0.001, 1 / (this.t60(T, k, f0) * (1 + 0.8 * P.air) * sr)) * rel;
          if (want > 0.0005) { const m = Math.hypot(T.re[j], T.im[j]), need = want * this.body(T, k) * (k ? 1 / (1 + Math.pow(fr * 0.0011 * Math.pow(0.06, V.hard), 1.5)) : 1) * (ab ? 0.8 : 1); if (m < need * 0.03) T.ex[j] += need * 0.03; else if (m < need) d *= Math.pow(1 + Math.min(0.2, (need - m) / m * (1 - Math.exp(-dt / rise))), 1 / TICK); }      // rubbed: what the ring loses is given back, and a little more until it is as loud as the finger wants
          const cs = d * Math.cos(TAU * fr / sr), sn = d * Math.sin(TAU * fr / sr), O = ab ? B : A, x = T.ex[j], e0 = T.eg[k], de = (eg[k] - e0) / TICK; T.c[j] = cs; T.s[j] = sn;
          let re = T.re[j], im = T.im[j];
          for (let i = 0; i < TICK; i++) { if (i < SOFT) re += x * WIN[i]; const a = re * cs - im * sn; im = re * sn + im * cs; re = a; O[i] += im * (e0 + de * i); }
          T.re[j] = re; T.im[j] = im; T.ex[j] = 0;
        }
        for (let k = 0; k < NM; k++) T.eg[k] = eg[k];
        if (ck0 > 0 || T.ck > 0) { let x = T.rng || (T.rng = 12345 + T.i * 777 + this.seed); const cl = T.cl || (T.cl = [0, 0]), cf = 1 - Math.exp(-TAU * 5200 / sr); for (const [side, O] of [[0, A], [1, B]]) { let z1 = cl[side]; for (let i = 0; i < TICK; i++) {      // cracked: pressed flat, then folded over, and past a point it rattles
          const c = ck0 + (T.ck - ck0) * i / TICK, D = 1 + 70 * c * c, z = O[i] * D, s = z / Math.sqrt(1 + z * z), y = Math.sin(s * (Math.PI / 2) * (1 + 3.4 * c * c)), m = Math.min(1, c * 4); x = (Math.imul(x, 1664525) + 1013904223) | 0; z1 += (y * 0.22 / (1 + 0.9 * c) + x / 2147483648 * 0.24 * Math.max(0, c - 0.5) * Math.max(0, Math.abs(s) - 0.5) - z1) * cf; O[i] = O[i] * (1 - m) + m * z1; } cl[side] = z1; } T.rng = x; } else if (T.cl) T.cl = null;
        for (let i = 0; i < TICK; i++) { const q = (i + 1) / TICK; L[i] += A[i] * (p0[0] + (pg[0] - p0[0]) * q) + B[i] * (p0[2] + (pg[2] - p0[2]) * q); R[i] += A[i] * (p0[1] + (pg[1] - p0[1]) * q) + B[i] * (p0[3] + (pg[3] - p0[3]) * q); }
      } else { T.dry = true; T.re.fill(0); T.im.fill(0); T.ex.fill(0); }
      T.pg = pg;
      // the water heard: what washes against the glass, and steam
      T.wet *= Math.exp(-dt / 0.16); const wash = ((V.splash * V.splash * 0.02 * Math.min(1.5, Math.abs(T.v1) * 0.16 + mA * 0.4) * (w > 0.05 ? 1 : 0) * ice + hot * hot * hot * 0.012 * V.splash) * clamp(T.loud * 30, 0, 1) + T.wet * 0.035 * ice) * this.lift(T);
      if (wash > 0.00005 || T.wg > 0.00005) { const w0 = T.wg, dw = (wash - w0) / TICK; T.wg = wash; const fc = 1 - Math.exp(-TAU * Math.min(T.fc, (700 + 900 * Math.abs(T.s1)) * (0.6 + 0.4 * Q.run)) / sr), fl = 1 - Math.exp(-TAU * 260 / sr); let nz = T.nz, nl = T.nl, x = T.rng || (T.rng = 12345 + T.i * 777 + this.seed); for (let i = 0; i < TICK; i++) { x = (Math.imul(x, 1664525) + 1013904223) | 0; nz += (x / 2147483648 - nz) * fc; nl += (nz - nl) * fl; const o = (nz - nl) * (w0 + dw * i); L[i] += o; R[i] += o; } T.nz = nz; T.nl = nl; T.rng = x; }
      if (!T.held && T.loud < 0.00003 && T.f < 0.02 && !T.mk && T.note !== this.home[T.i]) T.note = this.home[T.i];      // a tank lent to another note goes home when it is still
      if (!T.held && !T.mk && T.f < 0.02 && T.loud < 0.00003 && T.V !== this.heard()) this.over(T, null);      // still, it shows the sound the next note will have
    }
    if (this.queue.length) { const end = this.now + TICK, now = this.queue.filter((q) => q.t < end); if (now.length) { this.queue = this.queue.filter((q) => q.t >= end); for (const q of now) this.sound(q, Math.max(0, q.t - this.now)); } }
    for (const p of this.pings) if (p.on) {
      if (p.fall) { this.turn(p); p.age += dt; }
      const T = this.tanks[p.T], g0 = this.hear(T, p.f), g1 = this.hear(T, p.f * p.r[1]), d0 = (g0 - p.g[0]) / TICK, d1 = (g1 - p.g[1]) / TICK; let a0 = p.g[0], a1 = p.g[1]; p.g = [g0, g1];
      const [c0, c1] = p.c, [s0, s1] = p.s; let [r0, r1] = p.re, [i0, i1] = p.im, x = p.rng, tk = p.tick, lp = p.lp; const tl = p.tl;
      for (let i = 0; i < TICK; i++) {
        if (p.off > 0) p.off--; else if (p.hi < SOFT) { const q = WIN[p.hi++]; r0 += p.h0 * q; r1 += p.h1 * q; tk += p.tn * q; }
        let a = r0 * c0 - i0 * s0; i0 = r0 * s0 + i0 * c0; r0 = a; a = r1 * c1 - i1 * s1; i1 = r1 * s1 + i1 * c1; r1 = a; x = (Math.imul(x, 1664525) + 1013904223) | 0; tk *= p.td; lp += (x / 2147483648 * tk - lp) * tl; a0 += d0; a1 += d1; const o = i0 * a0 + i1 * a1 + lp; L[i] += o * p.gl; R[i] += o * p.gr;
      }
      p.re = [r0, r1]; p.im = [i0, i1]; p.tick = tk; p.lp = lp; p.rng = x; const a = Math.abs(r0) + Math.abs(i0) + Math.abs(r1) + Math.abs(i1); p.a = p.hi < SOFT ? Math.max(a, p.h0) : a; if (p.hi >= SOFT && a < 0.00004) p.on = false;
    }
    if (this.fades.length) { for (const f of this.fades) { for (let i = 0; i < TICK; i++) { const a = f.re * f.c - f.im * f.s; f.im = f.re * f.s + f.im * f.c; f.re = a; const g = (f.n - i / TICK) / FADE; L[i] += f.im * f.gl * g; R[i] += f.im * f.gr * g; } f.n--; } this.fades = this.fades.filter((f) => f.n > 0); }
    for (const p of this.songs) if (p.on) {
      if (p.end) { p.q *= Math.exp(-dt / 0.3); if (p.q < 0.001) { p.on = false; continue; } }
      const T = this.tanks[p.T], g1 = p.q * this.hear(T, p.f1 * (p.kind ? 1 : 2)), dg = (g1 - p.g) / TICK, u = p.t / p.n, bent = 1 + T.V.slosh * T.V.slosh * 0.04 * T.s1; let e1, f, a = p.g; p.g = g1;
      if (p.kind === 2) { const v = Math.min(1, u * 3.2), m = v * v * (3 - 2 * v); e1 = u < 1 ? Math.pow(Math.sin(Math.PI * Math.pow(u, 0.7)), 0.8) : 0; f = p.f0 * Math.pow(p.f1 / p.f0, m) * (1 - 0.03 * Math.max(0, u - 0.7) / 0.3) * bent; }
      else if (p.kind) { e1 = Math.pow(Math.sin(Math.PI * Math.min(1, u)), 1.4); const v = Math.min(1, u * 2.2), m = v * v * (3 - 2 * v); f = p.f0 * Math.pow(p.f1 / p.f0, m) * (1 + 0.006 * Math.sin(TAU * 5.2 * p.t / sr) * u) * bent; }
      else { const z = Math.min(1, u) * 4 % 1; e1 = u < 1 ? (0.35 + 0.65 * Math.pow(1 - z, 2)) * (1 - 0.7 * u) : 0; f = p.f1 * bent; }
      const de = (e1 - p.e) / TICK, w = TAU * f / sr; let e = p.e; p.e = e1;
      for (let i = 0; i < TICK; i++) { p.ph += w; if (p.ph > TAU * 64) p.ph -= TAU * 64; e += de; a += dg; const o = p.kind === 2 ? (Math.sin(p.ph) + (0.2 + 0.45 * e) * Math.sin(2 * p.ph) + 0.3 * e * e * Math.sin(3 * p.ph)) * 0.75 : p.kind ? (Math.sin(p.ph) + 0.28 * Math.sin(2 * p.ph) + 0.12 * e * Math.sin(3 * p.ph)) * 0.8 : Math.sin(p.ph + 5.5 * e * Math.sin(p.ph * 0.5) + 2.6 * e * Math.sin(p.ph * 3)), q = o * e * a * p.amp; L[i] += q * p.gl; R[i] += q * p.gr; }
      p.t += TICK; if (p.t > p.n + TICK * 2) p.on = false;
    }
    for (const p of this.bubs) if (p.on) {
      let i = Math.min(TICK, p.off); p.off -= i; const g1 = this.hear(this.tanks[p.T], p.f), dg = (g1 - p.g) / TICK; let a = p.g; p.g = g1;
      for (; i < TICK; i++) { p.ph += TAU * p.f * p.up / sr; p.up += p.rise; p.a *= p.d; a += dg; const at = p.age = p.age + 1, o = Math.sin(p.ph) * p.a * a * Math.min(1, at / 40); L[i] += o * p.gl; R[i] += o * p.gr; }
      if (p.a < 0.00003) { p.on = false; p.age = 0; }
    }
    const V = this.v, lvl = V.level * V.level * 1.7, l0 = this.lv < 0 ? lvl : this.lv, dl = (lvl - l0) * 0.12 / TICK; this.lv = l0 + dl * TICK;
    for (let i = 0; i < TICK; i++) { const lv = l0 + dl * i, a = L[i] * lv, b = R[i] * lv; L[i] = a / Math.sqrt(1 + a * a * 1.1); R[i] = b / Math.sqrt(1 + b * b * 1.1); }
    this.now += TICK;
  }
  // the chosen motion as a pattern: when each stone or blow lands in one movement (0 to 1), and how hard. For the rack and the Move's screen
  marks(T) { const V = T.V, k = T.mk || V.motion, n = T.mk ? T.mn : 0, id = k + "/" + n + "/" + V.many + "/" + V.notes; if (T.mid !== id) { T.mid = id; T.marks = k ? this.events(T, k, n, this.span(T, k)).filter((e) => (e.j !== undefined && e.a) || e.s).map((e) => [e.p, clamp(Math.max(e.s || 0, (e.a || 0) * 4.5), 0.15, 1)]) : []; } return T.marks; }
  rest(T) { const was = this.pose(T, this.now); T.mk = 0; T.ma = 0; this.ease(T, was); for (const s of T.st) s.next = null; }
  render(l, r, n = l.length) { for (let i = 0; i < n; i++) { if (this.at >= TICK) { this.tick(); this.at = 0; } l[i] = this.L[this.at]; r[i] = this.R[this.at++]; } }
  // ---- what is seen: the same numbers the sound is made of
  view() {
    const t = this.now, sr = this.sr;
    return this.tanks.map((T) => {
      const P = this.pose(T, t), V = T.V, sh = this.shape(T), kinds = this.kinds(T);
      return { marks: this.marks(T), note: T.note, held: T.held, loud: T.loud, locked: !!T.locked && (T.held || T.loud > 0.001), count: T.count, used: T.used / sr, ang: P.ang, up: P.phi, x: P.x, y: P.y, z: P.z, air: clamp(P.air, 0, 1), k: P.k, p: P.p, a: T.mk ? T.ma : 0, n: T.mn, bumps: P.k === 6 ? T.bumps : null, phi: P.phi + clamp(T.s1 - T.dr, -1, 1) * (P.k === 8 ? 0.15 : 0.38) * (1 - Math.pow(Math.max(0, 0.5 - V.heat) * 2, 2)), s2: T.s2 * (1 - Math.pow(Math.max(0, 0.5 - V.heat) * 2, 2)), spl: (t - T.spl) / sr, spa: T.spa, spn: T.mn, rip: (t - T.rip) / sr,
        asp: sh.asp, hs: sh.hs, shape: V.shape, water: V.water, liquid: V.liquid, material: V.material, creature: V.creature, heat: V.heat, crack: V.crack, earx: V.earx, eary: V.eary, under: T.wetEar, fc: T.fc, stones: V.stones, rub: T.held ? Math.min(1, V.rub + 0.6 * this.press) : 0,
        rain: T.rq.map((q) => [q.x, (t - q.t) / sr, q.n]),
        st: T.st.slice(0, V.many).map((s) => { let x = s.x, y = s.y, up = 0; if (s.next && T.mk) { const far = s.next.p, go = Math.max(s.p0, far - 0.32 * sr / T.mp), u = clamp((P.p - go) / Math.max(1e-6, far - go), 0, 1); x += (s.next.x - x) * u; y += (s.next.y - y) * u; up = 0.22 * 4 * u * (1 - u) * Math.min(1, 0.4 + T.ma); } else if (s.t1 > t) { const u = clamp((t - s.t0) / (s.t1 - s.t0), 0, 1); x = s.x0 + (s.x1 - s.x0) * u * u; } return { x, y: clamp(y + up, 0, 1), flash: (t - s.flash) / sr }; }), hit: (t - T.hit) / sr, hitx: T.hitx, fed: T.fed > t ? (T.fed - t) / sr : 0, fedx: T.fedx, wet: T.wet,
        fish: T.c0.slice(0, kinds).map((c) => { const u = c.t1 > c.t0 ? clamp((t - c.t0) / (c.t1 - c.t0), 0, 1) : 1, e = (1 - Math.exp(-2.2 * u)) / (1 - Math.exp(-2.2)); return { x: c.x0 + (c.x1 - c.x0) * e, y: c.y0 + (c.y1 - c.y0) * e, to: c.kind === 8 ? c.dir : c.x1 >= c.x0 ? 1 : -1, f: c.f, u, flash: (t - c.flash) / sr, at: c.at, runs: c.runs || 1, rot: c.rot || 0, walk: c.kind === 8 ? c.n + (c.knock > 0 ? u : 0) : 0, lure: c.lure === undefined ? -1 : (t - c.lure) / sr, bite: c.bite === undefined ? -1 : (t - c.bite) / sr }; }),
        bubs: this.bubs.filter((p) => p.on && p.T === T.i).map((p) => ({ x: p.x, y: p.off > 0 ? 1 - p.off / Math.max(1, p.life) : 1, pop: p.off <= 0 })) };
    });
  }
}
