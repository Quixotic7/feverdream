// SPDX-License-Identifier: MPL-2.0
// BAD RECEPTION: the sound. One class, used by the sound's own thread, by the page and by the tests in Node alike.
// Everything it chooses is drawn from the place in the song, the universe's number and the values: the same bar gives the same sound every time.
export const SR = 44100, STEP = 5625, NS = 8;                    // a sixteenth at 117.6 beats a minute is 5,625 frames exactly
export const BAR = 16 * STEP;
export const SCALE = [0, 2, 3, 5, 7, 8, 10], ROOT = 7;          // G minor, the example song's
export const GRIDS = [1, 2, 4, 8, 16], PATS = [1, 2, 4, 8], HOWS = ["OPEN", "DEAL", "NOTES"], SETS = ["HI-FI", "KITCHEN", "CAR", "POCKET", "PHONE"];
export const HITS = ["OFF", "NUDGE", "DICE", "UNDO"];

const cl = (v, a = 0, b = 1) => v < a ? a : v > b ? b : v, sm = (a, b, v) => { v = cl((v - a) / (b - a)); return v * v * (3 - 2 * v); };
const soft = (v) => v > 0.7 ? 0.7 + 0.28 * Math.tanh((v - 0.7) / 0.28) : v < -0.7 ? -0.7 + 0.28 * Math.tanh((v + 0.7) / 0.28) : v;
export const hash = (a, b = 0, c = 0) => {                       // 0..1, the same on every machine
  let h = Math.imul(a ^ 0x9e3779b9, 0x85ebca6b) ^ Math.imul(b + 0x7f4a7c15, 0xc2b2ae35) ^ Math.imul(c + 0x165667b1, 0x27d4eb2f);
  h ^= h >>> 15; h = Math.imul(h, 0x2c1b3c6d); h ^= h >>> 12; h = Math.imul(h, 0x297a2d39); h ^= h >>> 15; return (h >>> 0) / 4294967296;
};

// ---- a universe: which station stands where on the dial, how strong it is, and the seed of every choice. 0 is home: in order, all alike
const DIALS = new Map();
export function universe(n) {
  if (DIALS.has(n)) return DIALS.get(n);
  const at = Array.from({ length: NS }, (_, i) => i), place = [], pow = [], side = [], order = at.slice();
  if (n) for (let i = NS - 1; i > 0; i--) { const j = Math.floor(hash(n, i, 1) * (i + 1)); [order[i], order[j]] = [order[j], order[i]]; }
  order.forEach((s, k) => { place[s] = k + 0.5 + (n ? (hash(n, k, 2) - 0.5) * 0.3 : 0); pow[s] = n ? 0.72 + 0.28 * hash(n, k, 3) : 1; side[s] = k === 0 ? 1 : k === NS - 1 ? -1 : hash(n, k, 4) < 0.5 ? -1 : 1; });
  const u = { n, order, place, pow, side }; if (DIALS.size > 300) DIALS.clear(); DIALS.set(n, u); return u;
}

export const DEF = { tune: 0.1875, recep: 0.5, reach: 0.6, lock: 0.3, drift: 0.2, pace: 0.4, slip: 0.35, level: 0.8,
  borrow: 0.8, how: 1, grid: 2, pat: 1, length: 0.5, bleed: 0.25, far: 0.5, dirt: 0.25,
  static: 0.4, pulse: 0.7, whistle: 0.3, range: 0.5, glide: 0.3, set: 0, fade: 0.2, width: 0.8, hit: 0, uni: 0 };

const SETEQ = [[18, 19000, 0, 0], [140, 5200, 3, 900], [70, 7600, 4, 120], [330, 3600, 7, 1500], [420, 2600, 9, 1900]];     // low cut, high cut, a bump's dB and its Hz
const NV = 10;

export class Radio {
  constructor() {
    this.v = { ...DEF }; this.st = []; this.pos = 0; this.playing = false; this.clip = Array.from({ length: 16 }, () => null); this.lk = null; this.stepNote = -1; this.noteOff = 0;
    this.tap = new Float32Array(NS); this.press = new Float32Array(NS); this.order = [];     // the stations held, oldest first
    this.beat = -1; this.bits = -1; this.bitv = 0;
    this.sg = new Float32Array(NS); this.gate = 0; this.gateHold = 0; this.gateLen = 0; this.vo = Array.from({ length: NV }, () => ({ on: 0, st: 0, p: 0, g: 0, to: 0, left: 0, rel: 0, kind: 0, gl: 1, gr: 1, dly: 0 }));
    this.hand = 0; this.pull = 0; this.pullTo = 0; this.u = 1.5; this.q = 0.5; this.on = 0;
    this.f = { hl: 0, hr: 0, hl2: 0, hr2: 0, l1: 0, l2: 0, r1: 0, r2: 0, bl: 0, bb: 0, bl2: 0, bb2: 0, nb: 0, nl: 0, pk: 0, pk1: 0, pr: 0, pr1: 0 }; this.lp = 18000; this.hp = 20;
    this.nseed = 12345; this.senv = 0; this.sdec = 0.999; this.w = [{ ph: 0, f: 400, a: 0 }, { ph: 0, f: 600, a: 0 }]; this.wn = [0, 0]; this.wenv = 0; this.crush = 0; this.crn = 0;
    this.now = { m: 0, r: 0, a: 0, b: 1, c: -1, phi: 0 }; this.hits = new Float32Array(NS); this.bleedOn = 0; this.lastStep = -1; this.over = null; this.trail = []; this.avc = 1; this.pw = 0.01; this.und = null; this.under = 0; this.ug = 0;
  }
  // the stations: { name, l, r, on: [[step, velocity 0..1, length in steps, pitch]...] sorted }, all of the same whole number of bars
  setStations(list) {
    this.st = list; this.N = list[0].l.length; this.steps = this.N / STEP;
    for (const s of list) {
      s.at = Array.from({ length: this.steps }, () => null); s.on.forEach((o, i) => { s.at[o[0]] = { i, s: o[0], v: o[1], len: o[2], pitch: o[3], next: (s.on[i + 1] || [this.steps])[0] }; });
      // a slow note is cut where its sound has arrived, or a short beat would hear only its beginning
      s.on.forEach((o) => { const a = o[0] * STEP, n = Math.min(Math.round(0.45 * SR), s.l.length - a), w = 441, e = []; for (let i = 0; i + w <= n; i += w) { let q = 0; for (let j = 0; j < w; j += 4) q += s.l[a + i + j] ** 2 + s.r[a + i + j] ** 2; e.push(Math.sqrt(q)); } const top = Math.max(...e, 1e-9), k = e.findIndex((q) => q > top * 0.5); s.at[o[0]].skip = k > 2 ? k * w : 0; });
      s.win = Array.from({ length: this.steps / 8 }, (_, w) => s.on.filter((o) => o[0] >> 3 === w).map((o) => o[0]));
      s.before = Array.from({ length: this.steps }, (_, q) => { let r = null; for (const o of s.on) if (o[0] <= q) r = o[0]; return r === null ? s.on.at(-1)[0] : r; });
    }
  }
  val(k) { return this.lk && this.lk[k] !== undefined ? this.lk[k] : this.v[k]; }

  // ---- the hands
  hold(k, on, press = 0.5) { this.order = this.order.filter((q) => q !== k); if (on) { this.order.push(k); this.press[k] = press; this.hand = Math.max(this.hand, 0.25); } this.tap[k] = on ? 1 : 0; }
  lean(k, press) { this.press[k] = press; }
  beatOf(k, on) { if (on) this.beat = k; else if (this.beat === k) this.beat = -1; }
  bitsOf(k, on, v = 1) { if (on) { this.bits = k; this.bitv = v; this.bitNow = true; } else if (this.bits === k) this.bits = -1; }
  stop() { this.playing = false; this.pos = 0; this.stepNote = -1; this.lk = null; this.over = null; this.lastStep = -1; for (const o of this.vo) if (o.on) o.left = 0; }

  // ---- where the needle stands, what is strong there, and what that makes of each cell of time
  aim(pos, dt) {
    const uni = universe(this.val("uni")), v = (k) => this.val(k), bars = pos / BAR, pace = 0.25 * Math.pow(16, v("pace")), T = 2 * Math.PI * bars / 8 * pace;
    const held = this.order.length ? this.order[0] : this.stepNote, press = this.order.length ? this.press[held] : this.stepNote >= 0 ? this.stepVel : 0;
    if (held >= 0) { this.pullTo = uni.place[held] + uni.side[held] * 0.3 * Math.pow(1 - press, 1.5); this.pull += (1 - this.pull) * (1 - Math.exp(-dt / (0.012 * SR))); this.hand += (press - this.hand) * (1 - Math.exp(-dt / ((press > this.hand ? 0.25 : 0.12) * SR))); }
    else { const slip = (0.02 + 3 * v("slip") * v("slip")) * BAR; const k = Math.exp(-dt / slip); this.pull *= k; this.hand *= k; if (this.pull < 0.002) this.pull = 0; }
    let u = v("tune") * NS;
    // LOCK: a station nearby pulls the needle in, as the lock on a good set does
    let near = 0; for (let k = 1; k < NS; k++) if (Math.abs(uni.place[k] - u) < Math.abs(uni.place[near] - u)) near = k;
    { const d = u - uni.place[near]; u = uni.place[near] + d * (1 - v("lock") * sm(0.5, 0, Math.abs(d))); }
    u += v("drift") * 0.45 * (Math.sin(T) + 0.6 * Math.sin(T * 1.618 + 1) + 0.4 * Math.sin(T * 2.7 + 2.2)) / 1.6;
    u += (this.pullTo - u) * this.pull; u = cl(u, 0, NS);
    const q = cl(v("recep") + (1 - v("recep")) * this.hand), reach = 0.35 + 0.95 * v("reach"), sig = [];
    for (let k = 0; k < NS; k++) { const d = Math.abs(u - uni.place[k]), f = 1 - v("fade") * (0.5 - 0.5 * Math.cos(T * (0.9 + 0.35 * hash(uni.n, k, 5)) + 6.283 * hash(uni.n, k, 6))); sig[k] = uni.pow[k] * f * (1 - sm(0.12, reach, d)) + 0.0005 / (0.05 + d); }
    let a = 0, b = -1; for (let k = 1; k < NS; k++) if (sig[k] > sig[a]) a = k;
    for (let k = 0; k < NS; k++) if (k !== a && (b < 0 || sig[k] > sig[b])) b = k;
    const two = this.order.length > 1; if (two) { a = this.order[0]; b = this.order[1]; }
    const phi = two ? 0.5 : sig[b] / (sig[a] + sig[b]), bad = 1 - q, strong = Math.min(1, sig[a]);
    return { uni, u, q, a, b, two, phi, bad, strong, clear: cl(q * (0.35 + 0.65 * strong) + (q > 0.98 ? 1 : 0)), da: Math.abs(u - uni.place[a]), db: Math.abs(u - uni.place[b]) };
  }
  // the choices for the cell that step s lies in. x: aim()'s
  cell(s, x) {
    const v = (k) => this.val(k), len = GRIDS[v("grid")], pat = PATS[v("pat")] * 16, c = Math.floor((s % pat) / len), seed = x.uni.n * 31 + Math.round(x.a * 8 + x.b), h = (i) => hash(seed, c, i);
    const edge = cl(x.phi * 2 + 0.5 * x.bad - 0.12), pr = x.two ? 1 : this.beat >= 0 ? 1 : cl(edge * 1.25 * x.bad * 1.7) * v("borrow"), pm = x.two ? 0 : 0.5 * sm(0.55, 1, x.phi * 2) * cl(x.bad * 2);
    let m = h(1) < pm ? x.b : x.a, r = h(2) < pr ? (this.beat >= 0 ? this.beat : m === x.a ? x.b : x.a) : m;
    let bc = -1; if (this.bits >= 0) bc = this.bits; else if (h(3) < v("bleed") * (0.15 + 0.85 * x.bad)) { const near = [...Array(NS).keys()].filter((k) => k !== m).sort((p, q) => Math.abs(x.uni.place[p] - x.u) - Math.abs(x.uni.place[q] - x.u)); bc = near[Math.floor(h(4) * (1 + v("far") * (NS - 2)))]; }
    const lost = h(5) < 0.55 * v("static") * x.bad * (1 - x.strong);
    return { m, r, c: bc, lost, len };
  }
  // the next sixteen steps as the picture shows them: whose tune, whose beat, whose bits, lost
  plan() { const x = this.aim(this.pos, 0), b = Math.floor(this.pos / BAR) * 16; return Array.from({ length: 16 }, (_, i) => { const lk = this.lk; const c = this.cell(b + i, x), a = this.st[c.r]?.at[(b + i) % this.steps]; this.lk = lk; return { m: c.m, r: c.r, c: c.c, lost: c.lost, hit: a ? a.v : 0, pitch: this.st[c.m]?.at[this.pick(c.m, c.r, (b + i) % this.steps)]?.pitch || 0 }; }); }

  // DEAL: the tune's notes of this half bar, in their order, dealt out on the beat's hits of the same half bar
  pick(m, r, s) {
    const A = this.st[m], B = this.st[r]; if (!A) return 0; if (m === r) return A.before[s];
    const w = s >> 3, a = A.win[w], b = B.win[w], i = Math.max(0, b.filter((q) => q <= s).length - 1);
    return a.length ? a[a.length <= b.length ? i % a.length : Math.floor(i * a.length / Math.max(1, b.length))] : A.before[w * 8];
  }
  voice(st, step, gain, len, kind, pan = 0) {
    const A = this.st[st]; let q = null; for (const o of this.vo) if (!o.on) { q = o; break; } if (!q) { q = this.vo[0]; for (const o of this.vo) if (o.left < q.left) q = o; }
    q.on = 1; q.st = st; { const sk = A.at[step]?.skip || 0; q.p = step * STEP + (sk || (step ? -48 : 0)); } q.g = 0; q.to = gain; q.kind = kind; q.left = len; q.gl = Math.min(1, 1 - pan); q.gr = Math.min(1, 1 + pan); q.bank = null;
    if (kind === 0 && this.val("how") === 2 && A.bank) { const n = A.at[step]; const b = n && A.bank[n.i]; if (b) { q.bank = b; q.p = 0; } }
  }
  hush(kind) { for (const o of this.vo) if (o.on && o.kind === kind) o.left = Math.min(o.left, 0); }

  step(s, x) {                                                 // a sixteenth begins
    const S = s % this.steps, e = this.clip[S % 16]; this.lk = this.playing && e && e.lock ? e.lock : null;
    if (this.playing) { if (e && e.st >= 0 && e.st !== undefined) { this.stepNote = e.st; this.stepVel = e.vel ?? 0.6; this.noteEnd = s + (e.len || 1); this.hand = Math.max(this.hand, 0.3); if (this.onHit && this.val("hit")) this.onHit(this.val("hit"), s); } else if (this.stepNote >= 0 && s >= this.noteEnd) this.stepNote = -1; }
    x = this.aim(this.pos, 0); const c = this.cell(s, x), was = this.now, how = this.val("how"), R = this.st[c.r].at[S], len = this.val("length");
    const mix = c.m !== c.r; for (let k = 0; k < NS; k++) { const o = this.st[k].at[S]; if (o) this.hits[k] = Math.max(this.hits[k], o.v); }
    this.now = { ...c, a: x.a, b: x.b, phi: x.phi, u: x.u, q: x.q };
    if (mix && R) {
      const gap = R.next - S, l = len < 0.5 ? Math.max(0.35, Math.min(gap, R.len)) * (0.25 + 1.5 * len) : Math.min(gap, R.len) + (gap - Math.min(gap, R.len)) * (len * 2 - 1);
      if (how === 0) { this.gateV = 0.65 + 0.6 * R.v; this.gateHold = l * STEP * 0.92; }
      else { this.hush(0); const at = this.pick(c.m, c.r, S), own = this.st[c.m].at[at]; this.voice(c.m, at, (0.5 + 0.5 * R.v) * (1 + 0.6 * Math.max(0, 1 - l)), Math.min(l, how === 2 && this.st[c.m].bank ? 99 : Math.max(1, own ? own.next - own.s : 4)) * STEP * 0.96, 0); }
    } else if (!mix) { this.hush(0); this.gateHold = 0; }
    // bits of another station: its own hits, or on the grid while a pad asks for them
    if (c.c >= 0) { const C = this.st[c.c], o = C.at[S], d = hash(x.uni.n, s % (PATS[this.val("pat")] * 16), 7); if (o || (this.bits >= 0 && d < 0.6) || d < 0.12) { this.hush(1); const at = o ? S : C.before[S]; this.voice(c.c, at, (0.55 + 0.35 * d) * (this.bits >= 0 ? 1.1 : 0.9), (this.bits >= 0 ? 0.9 : 0.6 + 1.2 * d) * STEP, 1, (d - 0.5) * 1.4 * this.val("width")); } }
    // the static keeps the beat of the station that is losing
    const L = this.st[c.r === x.a ? x.b : x.a].at[S]; if (L) { this.senv = Math.max(this.senv, 0.35 + 0.65 * L.v); this.sdec = Math.exp(-1 / ((0.02 + 0.05 * Math.min(2, L.len)) * SR)); }
    // the whistles move only on a sixteenth, and only to notes of the key
    [x.da, x.db].forEach((d, i) => { const semi = 3 + Math.min(1, d) * 12 * (1 + 2 * this.val("range")), n = this.snap(55 + ROOT - 7 + 12 + semi); if (n !== this.wn[i]) { this.wn[i] = n; this.wenv = 1; } });
    return x;
  }
  snap(n) { let best = 0, d = 99; for (let k = Math.floor(n) - 3; k <= n + 3; k++) if (SCALE.includes(((k - ROOT) % 12 + 12) % 12) && Math.abs(k - n) < d) d = Math.abs(k - n), best = k; return best; }

  render(L, R, n, at = 0) {
    if (!this.st.length) { L.fill(0, at, at + n); R.fill(0, at, at + n); return; }
    while (n > 0) { const m = Math.min(n, 64, STEP - this.pos % STEP); this.tick(L, R, at, m); at += m; n -= m; }
  }
  tick(L, R, at, n) {
    const run = this.playing || this.order.length > 0 || this.beat >= 0 || this.bits >= 0, onTo = run ? 1 : 0;
    if (!run && this.on < 0.0005) { for (let i = 0; i < n; i++) L[at + i] = R[at + i] = 0; this.on = 0; this.pull = this.hand = 0; if (!this.playing) this.lastStep = -1; return; }
    const s = Math.floor(this.pos / STEP); let x = this.aim(this.pos, n);
    if (s !== this.lastStep) { this.lastStep = s; x = this.step(s, x); }
    else {                                                     // a hand or a knob is heard at once, not on the next step
      const c = this.cell(s, x), w = this.now; if (this.bitNow && this.bits >= 0) { this.bitNow = false; this.hush(1); this.voice(this.bits, this.st[this.bits].before[s % this.steps], 0.9, STEP, 1); }
      if (c.m !== w.m || c.r !== w.r) { this.now = { ...w, ...c }; if (c.m === c.r) this.hush(0); else if (this.val("how")) { this.hush(0); const S = s % this.steps, Q = this.st[c.r].before[S], o = this.st[c.r].at[Q]; if (o && S - Q < o.len) this.voice(c.m, this.pick(c.m, c.r, S), 0.5 + 0.5 * o.v, Math.max(0.5, o.next - S) * STEP * 0.96 - this.pos % STEP, 0); } }
      this.now.a = x.a; this.now.b = x.b; this.now.phi = x.phi; this.now.u = x.u; this.now.q = x.q;
    }
    const v = (k) => this.val(k), now = this.now, how = v("how"), bad = x.bad, N = this.N, p0 = this.pos % N;
    // the straight players: the station whose tune and beat are both its own, or, with OPEN, the tune's station under the beat's gate
    const l = this._l ??= new Float32Array(64), r = this._r ??= new Float32Array(64), bl = this._bl ??= new Float32Array(64), br = this._br ??= new Float32Array(64); l.fill(0, 0, n); r.fill(0, 0, n); bl.fill(0, 0, n); br.fill(0, 0, n);
    const gTo = this.gateHold > 0 ? this.gateV : 0; this.gateHold -= n; const g0 = this.gate; this.gate += (gTo - g0) * (1 - Math.exp(-n / ((gTo > g0 ? 0.0015 : 0.03) * SR)));
    for (let k = 0; k < NS; k++) {
      const straight = now.m === k && (now.r === k || how === 0) && !now.lost, to = straight ? (now.r === k ? 1 : this.gate) : 0, a = this.sg[k]; let b = a + (to - a) * (1 - Math.exp(-n / (0.004 * SR))); if (b < 0.0004 && to === 0) b = 0; this.sg[k] = b; if (a === 0 && b === 0) continue;
      const A = this.st[k], d = (b - a) / n; for (let i = 0, g = a; i < n; i++) { g += d; l[i] += A.l[p0 + i] * g; r[i] += A.r[p0 + i] * g; }
    }
    for (const o of this.vo) {
      if (!o.on) continue; const A = o.bank || this.st[o.st], M = o.bank ? A.l.length : N, OL = o.kind ? bl : l, OR = o.kind ? br : r, up = 1 / (o.kind ? 60 : 90), dn = 1 / (o.kind ? 500 : 900);
      for (let i = 0; i < n; i++) {
        if (o.left-- > 0) { if (o.g < o.to) o.g = Math.min(o.to, o.g + up); } else { o.g -= dn; if (o.g <= 0) { o.on = 0; break; } }
        if (o.p >= M) { if (o.bank) { o.on = 0; break; } o.p -= M; } OL[i] += A.l[o.p] * o.g * o.gl; OR[i] += A.r[o.p] * o.g * o.gr; o.p++;
      }
    }
    // ---- the set: what a bad signal and a small loudspeaker leave of it
    const set = SETEQ[v("set")], clr = cl(x.clear), hpT = Math.max(set[0], 20 + 260 * Math.pow(1 - clr, 2.2)), lpT = Math.min(set[1], 2300 * Math.pow(8.2, Math.pow(clr, 0.8)));
    this.hp += (hpT - this.hp) * 0.02; this.lp += (lpT - this.lp) * 0.02;
    const F = this.f, ha = 1 - Math.exp(-2 * Math.PI * this.hp / SR), la = 1 - Math.exp(-2 * Math.PI * this.lp / SR), dirt = v("dirt"), drv = 1 + 5 * dirt * (0.3 + 0.7 * bad), dk = 1 / (1 + (drv - 1) * 0.55), wid = v("width") * (0.35 + 0.65 * clr);
    const bf = 2 * Math.sin(Math.PI * 1500 / SR), hold = 1 + Math.floor(1 + 7 * dirt), pf = set[2] ? 2 * Math.sin(Math.PI * set[3] / SR) : 0, pg = set[2] ? Math.pow(10, set[2] / 20) - 1 : 0;
    // ---- the air: static in time, whistles in key
    const st = v("static") * Math.pow(bad, 0.8), pul = v("pulse"), sf = st * (1 - 0.85 * pul) * 0.05 * (1.2 - 0.6 * x.strong) + (now.lost ? st * 0.05 : 0), sp = st * pul * 0.2 * (1.25 - 0.5 * x.strong), wa = v("whistle") * Math.pow(bad, 0.7) * 0.075;
    const wt = [wa * sm(0.05, 0.3, x.da) * sm(1.2, 0.6, x.da), wa * 0.7 * sm(0.05, 0.3, x.db) * sm(1.2, 0.6, x.db)], gl = 1 - Math.exp(-n / ((0.002 + 0.25 * v("glide") * v("glide")) * SR)), vib = 1 + 0.0035 * Math.sin(this.pos / SR * 2 * Math.PI * 5.2), W = this.w;
    for (let k = 0; k < 2; k++) { W[k].f += (440 * Math.pow(2, (this.wn[k] - 69) / 12) - W[k].f) * gl; W[k].a1 = W[k].a + (wt[k] - W[k].a) * (1 - Math.exp(-n / (0.012 * SR))); }
    const w0 = 2 * Math.PI * W[0].f * vib / SR, w1 = 2 * Math.PI * W[1].f * vib / SR, lev = v("level") * 1.5 * this.avc, on0 = this.on; this.on += (onTo - on0) * (1 - Math.exp(-n / ((onTo ? 0.003 : 0.04) * SR)));
    const duck = 1 - 0.35 * this.bleedOn; let any = 0;
    for (let i = 0; i < n; i++) {
      let a = l[i] * duck, b = r[i] * duck, m = (a + b) * 0.5, d = (a - b) * 0.5 * wid;
      m = Math.tanh(m * drv) * dk; d = d * dk * Math.min(drv, 2);
      F.hl += (m - F.hl) * ha; m -= F.hl; F.hl2 += (m - F.hl2) * ha; m -= F.hl2; F.hr += (d - F.hr) * ha; d -= F.hr;
      F.l1 += (m - F.l1) * la; F.l2 += (F.l1 - F.l2) * la; m = F.l2; F.r1 += (d - F.r1) * la; F.r2 += (F.r1 - F.r2) * la; d = F.r2;
      if (pf) { F.pk += pf * F.pk1; const h = m - F.pk - 0.9 * F.pk1; F.pk1 += pf * h; m += F.pk1 * pg * 0.9; }
      // the bits: a narrow band, driven hard, held for a few samples
      if (++this.crn >= hold) { this.crn = 0; this.cl_ = bl[i]; this.cr_ = br[i]; if (this.cl_ || this.cr_) any = 1; }
      const cl_ = this.cl_ || 0, cr_ = this.cr_ || 0; F.bl += bf * F.bb; F.bb += bf * (cl_ - F.bl - 0.75 * F.bb); F.bl2 += bf * F.bb2; F.bb2 += bf * (cr_ - F.bl2 - 0.75 * F.bb2);
      const kl = Math.tanh(F.bb * (3 + 5 * dirt)) * 0.42, kr = Math.tanh(F.bb2 * (3 + 5 * dirt)) * 0.42;
      this.nseed = Math.imul(this.nseed, 1664525) + 1013904223 | 0; const wn = this.nseed / 2147483648; F.nb += 0.55 * (wn - F.nb); F.nl += 0.12 * (F.nb - F.nl); const hiss = (F.nb - F.nl); this.senv *= this.sdec;
      const crack = Math.abs(wn) > 0.99985 - 0.0004 * bad ? wn * st * 0.35 : 0, no = hiss * (sf + sp * this.senv) * 2.2 + crack;
      W[0].ph += w0; W[1].ph += w1; const t = (i + 1) / n, ww = (Math.sin(W[0].ph) + 0.12 * Math.sin(2 * W[0].ph)) * (W[0].a + (W[0].a1 - W[0].a) * t), wx = (Math.sin(W[1].ph) + 0.12 * Math.sin(2 * W[1].ph)) * (W[1].a + (W[1].a1 - W[1].a) * t), we = 0.55 + 0.45 * this.wenv; this.wenv *= 0.99988;
      const oo = (on0 + (this.on - on0) * t) * lev; a = (m + d + kl + no + (ww * 1.2 + wx * 0.7) * we) * oo; b = (m - d + kr + no * 0.96 + (ww * 0.7 + wx * 1.2) * we) * oo;
      L[at + i] = soft(a); R[at + i] = soft(b);
    }
    if (run && lev > 0.001) { let e = 0; for (let i = 0; i < n; i++) e += L[at + i] ** 2 + R[at + i] ** 2; e /= 2 * n * (v("level") / 0.8) ** 2 * this.avc * this.avc; const c = 1 - Math.exp(-n / (1.2 * SR)); this.pw += (e - this.pw) * c; this.avc += (cl(Math.sqrt(0.0092 / Math.max(1e-5, this.pw)) ** 0.7, 0.5, 1.6) - this.avc) * c; }
    if (this.und && (this.ug > 0.001 || this.under)) { const to = this.playing ? this.under : 0, U = this.und, p = p0 % U.l.length; for (let i = 0; i < n; i++) { this.ug += (to - this.ug) * 0.002; L[at + i] += U.l[p + i] * this.ug; R[at + i] += U.r[p + i] * this.ug; } }
    this.bleedOn += (any - this.bleedOn) * 0.12; for (let k = 0; k < 2; k++) { W[k].a = W[k].a1; if (W[k].ph > 6283) W[k].ph %= 2 * Math.PI; }
    for (let k = 0; k < NS; k++) this.hits[k] *= Math.exp(-n / (0.09 * SR));
    this.pos += n;
  }
  view() { if (!this.on && this.st.length) { const x = this.aim(this.pos, 0); this.now = { ...this.now, ...this.cell(0, x), a: x.a, b: x.b, phi: x.phi, u: x.u, q: x.q }; } const w = this.now; return { pos: this.pos, u: this.aim(this.pos, 0).u, a: w.a, b: w.b, m: w.m, r: w.r, c: w.c, lost: w.lost, phi: w.phi, q: w.q ?? 0.5, hits: Array.from(this.hits), plan: this.plan(), wh: [this.w[0].a, this.w[1].a], wn: this.wn.slice(), st: this.senv, uni: this.val("uni"), lk: !!this.lk }; }
}
