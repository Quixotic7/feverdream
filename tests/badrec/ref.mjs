// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// BAD RECEPTION's approved sound (radio.js) as the engine plays it, for tools/badrectest.c to be set beside (docs/M0-AUDIT.md 808).
//
//   node tests/badrec/ref.mjs choices DIR   hashes, universes, throws, nudges and 200,000 cells, as text
//   node tests/badrec/ref.mjs cases DIR     eight made-up stations, and the presets and throws played over them
//   node tests/badrec/ref.mjs compare DIR   the engine's (DIR/<case>.f32) against them: 40 dB apart as a whole, 30 in the worst tenth of a second
//
// What differs from radio.js, and nothing else does:
//   1. everything slow and everything chosen moves on a grid of 32 frames counted from Play, not on the mockup's blocks of up to 64 cut at each sixteenth
//      (its two filters' and the bits' ducking's shares of a block are those of half a block); what falls on a sixteenth begins at the grid's line before it;
//   2. BITS are torn from the first 12,000 frames of the station's newest note, there only once it has been struck, end 560 frames before those do,
//      and were kept in 16 bits, to four times full;
//   3. each station is brought to one loudness by its mean since Play;
//   4. a held note takes the needle to 0.3 at once, as a clip's step did; a hand's pad 0.25;
//   5. DEAL is a kept sound's. Live, OPEN is at work here (NOTES is the sequencer's: tools/badrectest.c). In the cases whose names begin with k all eight
//      stations are kept sounds: DEAL is at work, each one's loudness is its mean over the whole of it,
//      and where it goes round it is let down over 64 frames and up over 24, so that no seam clicks
import { readFileSync, writeFileSync } from "node:fs";
import { Radio, universe, hash, SR, STEP, NS, GRIDS, PATS } from "./radio.js";
import { VALUES, PRESETS, throwOf, nudged, DEF } from "./values.js";

const cl = (v, a = 0, b = 1) => v < a ? a : v > b ? b : v, sm = (a, b, v) => { v = cl((v - a) / (b - a)); return v * v * (3 - 2 * v); };
const soft = (v) => v > 0.7 ? 0.7 + 0.28 * Math.tanh((v - 0.7) / 0.28) : v < -0.7 ? -0.7 + 0.28 * Math.tanh((v + 0.7) / 0.28) : v;
const SETEQ = [[18, 19000, 0, 0], [140, 5200, 3, 900], [70, 7600, 4, 120], [330, 3600, 7, 1500], [420, 2600, 9, 1900]];
const T = 32, SCRAP = 12000, EVEN = 0.0092, half = (c) => 1 - Math.sqrt(1 - c), kept = (x) => Math.trunc(cl(x * 8192, -32768, 32767)) / 8192;

export class Ref extends Radio {
  constructor() { super(); this.mg = new Float64Array(NS).fill(1); this.pw = 0.01; this.sum = new Float64Array(NS); this.cnt = new Float64Array(NS); this.last = new Array(NS).fill(-1); this.f0 = 0; this.playing = true; this.sgd = new Float64Array(NS); this.hold2 = 0; }
  hold(k, on, press) { super.hold(k, on, press); if (on) this.hand = Math.max(this.hand, 0.3); }
  keep() { this.kept = true; this.st.forEach((s, k) => { const n = s.l.length; s.sl = s.l.slice(); s.sr = s.r.slice(); for (const o of [s.sl, s.sr]) { for (let i = 0; i < 24; i++) o[i] *= i / 24; for (let i = 0; i < 64; i++) o[n - 64 + i] *= (64 - i) / 64; } let sum = 0, cnt = 0; for (let f = 0; f + T <= s.l.length; f += T) { let e = 0; for (let i = f; i < f + T; i++) e += s.l[i] ** 2 + s.r[i] ** 2; e /= 2 * T; if (e > 1e-5) { sum += e; cnt++; } } this.mg[k] = cnt ? cl(Math.sqrt(EVEN / (sum / cnt)), 0.25, 4) : 1; }); }
  deal(m, at, gain, left) { this.hush(0); this.voice(m, at, gain * this.mg[m], Math.floor(left), 0); }
  tear(k, gain, len, pan) { if (this.last[k] < 0) return; let q = this.vo.find((o) => !o.on); if (!q) { q = this.vo[0]; for (const o of this.vo) if (o.left < q.left) q = o; } Object.assign(q, { on: 1, st: k, p: this.last[k], g: 0, to: gain * this.mg[k], kind: 1, left: Math.floor(Math.min(len, SCRAP - 560)), gl: Math.min(1, 1 - pan), gr: Math.min(1, 1 + pan) }); }
  grid(L, R, at) {                                             // the 32 frames from this.pos on
    const f = this.pos, s = Math.floor((f + T) / STEP - 1e-7), v = (k) => this.val(k), S = s % this.steps, n = T;
    if (s !== this.lastStep && this.lk && s >= this.lkEnd) this.lk = null;
    let x = this.aim(f, T); const fresh = s !== this.lastStep; this.lastStep = s;
    if (fresh) {
      x = this.aim(s * STEP, 0); this.now = this.cell(s, x); if (this.now.m === this.now.r) { this.gateHold = 0; this.hush(0); }
      [x.da, x.db].forEach((d, i) => { const semi = 3 + Math.min(1, d) * 12 * (1 + 2 * v("range")), w = this.snap(67 + semi); if (w !== this.wn[i]) { this.wn[i] = w; this.wenv = 1; } });
    } else {
      const c = this.cell(s, x); if (this.bitNow && this.bits >= 0) { this.bitNow = false; this.hush(1); this.tear(this.bits, 0.9, STEP, 0); }
      if (c.m !== this.now.m || c.r !== this.now.r) {
        this.now = c; this.hush(0);
        if (this.kept && c.m !== c.r) { const Q = this.st[c.r].before[S], o = this.st[c.r].at[Q], now = f / STEP, gone = now - (s - S + Q); if (o && gone >= 0 && gone < o.len) this.deal(c.m, this.pick(c.m, c.r, S), 0.5 + 0.5 * o.v, (Math.max(0.5, s - S + o.next - Math.floor(now)) * 0.96 - (now - Math.floor(now))) * STEP); }
      }
    }
    const now = this.now, hit = (k) => (fresh && k >= 0 ? this.st[k].at[S] : null);
    for (let k = 0; k < NS; k++) { const o = hit(k); if (o) { this.hits[k] = Math.max(this.hits[k], o.v); this.last[k] = f; if (k === (now.r === x.a ? x.b : x.a)) { this.senv = Math.max(this.senv, 0.35 + 0.65 * o.v); this.sdec = Math.exp(-1 / ((0.02 + 0.05 * Math.min(2, o.len)) * SR)); } } }
    if (now.m !== now.r && hit(now.r)) { const o = hit(now.r), len = v("length"), gap = o.next - S, own = Math.min(gap, o.len), l = len < 0.5 ? Math.max(0.35, own) * (0.25 + 1.5 * len) : own + (gap - own) * (len * 2 - 1); if (this.kept) { const at = this.pick(now.m, now.r, S), a = this.st[now.m].at[at]; this.deal(now.m, at, (0.5 + 0.5 * o.v) * (1 + 0.6 * Math.max(0, 1 - l)), Math.min(l, Math.max(1, a.next - a.s)) * STEP * 0.96); } else { this.gateV = 0.65 + 0.6 * o.v; this.gateHold = l * STEP * 0.92; } }
    if (now.c >= 0 && fresh) { const d = hash(x.uni.n, s % (PATS[v("pat")] * 16), 7), pad = this.bits >= 0; if (hit(now.c) || (pad && d < 0.6) || d < 0.12) { this.hush(1); this.tear(now.c, (0.55 + 0.35 * d) * (pad ? 1.1 : 0.9), (pad ? 0.9 : 0.6 + 1.2 * d) * STEP, (d - 0.5) * 1.4 * 0.8); } }
    // from here on radio.js's tick(), its sums as they stand
    const bad = x.bad, N = this.N, p0 = f % N, l = new Float64Array(T), r = new Float64Array(T), bl = new Float64Array(T), br = new Float64Array(T);
    const gTo = this.gateHold > 0 ? this.gateV : 0; this.gateHold -= n; const g0 = this.gate; this.gate += (gTo - g0) * (1 - Math.exp(-n / ((gTo > g0 ? 0.0015 : 0.03) * SR)));
    const duck = 1 - 0.35 * this.bleedOn;
    for (let k = 0; k < NS; k++) {
      const to = now.m === k && !now.lost ? (now.r === k ? 1 : this.kept ? 0 : this.gate) : 0, a = this.sgd[k]; let b = a + (to - a) * (1 - Math.exp(-n / (0.004 * SR))); if (b < 0.0004 && to === 0) b = 0; this.sgd[k] = b; if (a === 0 && b === 0) continue;
      const A = this.st[k]; for (let i = 0; i < n; i++) { const g = (a + (b - a) * (i + 1) / n) * this.mg[k] * duck; l[i] += (A.sl || A.l)[(p0 + i) % N] * g; r[i] += (A.sr || A.r)[(p0 + i) % N] * g; }
    }
    for (const o of this.vo) {
      if (!o.on) continue; const A = this.st[o.st], up = 1 / (o.kind ? 60 : 90), dn = 1 / (o.kind ? 500 : 900);
      if (!o.kind) { for (let i = 0; i < n; i++) { if (o.left > 0) { o.left--; if (o.g < o.to) o.g = Math.min(o.to, o.g + up); } else { o.g -= dn; if (o.g <= 0) { o.on = 0; break; } } l[i] += A.l[o.p] * o.g * duck; r[i] += A.r[o.p] * o.g * duck; if (++o.p >= N) o.p -= N; } continue; }
      for (let i = 0; i < n; i++) { if (o.left > 0) { o.left--; if (o.g < o.to) o.g = Math.min(o.to, o.g + up); } else { o.g -= dn; if (o.g <= 0) { o.on = 0; break; } } bl[i] += kept((A.sl || A.l)[o.p % N]) * o.g * o.gl; br[i] += kept((A.sr || A.r)[o.p % N]) * o.g * o.gr; o.p++; }
    }
    const set = SETEQ[v("set")], clr = cl(x.clear), hpT = Math.max(set[0], 20 + 260 * Math.pow(1 - clr, 2.2)), lpT = Math.min(set[1], 2300 * Math.pow(8.2, Math.pow(clr, 0.8)));
    this.hp += (hpT - this.hp) * half(0.02); this.lp += (lpT - this.lp) * half(0.02);
    const F = this.f, ha = 1 - Math.exp(-2 * Math.PI * this.hp / SR), la = 1 - Math.exp(-2 * Math.PI * this.lp / SR), dirt = v("dirt"), drv = 1 + 5 * dirt * (0.3 + 0.7 * bad), dk = 1 / (1 + (drv - 1) * 0.55), wid = v("width") * (0.35 + 0.65 * clr);
    const bf = 2 * Math.sin(Math.PI * 1500 / SR), hold = 1 + Math.floor(1 + 7 * dirt), pf = set[2] ? 2 * Math.sin(Math.PI * set[3] / SR) : 0, pg = set[2] ? Math.pow(10, set[2] / 20) - 1 : 0;
    const st = v("static") * Math.pow(bad, 0.8), pul = v("pulse"), sf = st * (1 - 0.85 * pul) * 0.05 * (1.2 - 0.6 * x.strong) + (now.lost ? st * 0.05 : 0), sp = st * pul * 0.2 * (1.25 - 0.5 * x.strong), wa = v("whistle") * Math.pow(bad, 0.7) * 0.075;
    const wt = [wa * sm(0.05, 0.3, x.da) * sm(1.2, 0.6, x.da), wa * 0.7 * sm(0.05, 0.3, x.db) * sm(1.2, 0.6, x.db)], gl = 1 - Math.exp(-n / ((0.002 + 0.25 * v("glide") * v("glide")) * SR)), vib = 1 + 0.0035 * Math.sin(f / SR * 2 * Math.PI * 5.2), W = this.w;
    for (let k = 0; k < 2; k++) { W[k].f += (440 * Math.pow(2, (this.wn[k] - 69) / 12) - W[k].f) * gl; W[k].a1 = W[k].a + (wt[k] - W[k].a) * (1 - Math.exp(-n / (0.012 * SR))); }
    const w0 = 2 * Math.PI * W[0].f * vib / SR, w1 = 2 * Math.PI * W[1].f * vib / SR, lev = v("level") * 1.5 * this.avc, on0 = this.on; this.on += (1 - on0) * (1 - Math.exp(-n / (0.003 * SR)));
    let any = 0;
    for (let i = 0; i < n; i++) {
      let a = l[i], b = r[i], m = (a + b) * 0.5, d = (a - b) * 0.5 * wid;
      m = Math.tanh(m * drv) * dk; d = d * dk * Math.min(drv, 2);
      F.hl += (m - F.hl) * ha; m -= F.hl; F.hl2 += (m - F.hl2) * ha; m -= F.hl2; F.hr += (d - F.hr) * ha; d -= F.hr;
      F.l1 += (m - F.l1) * la; F.l2 += (F.l1 - F.l2) * la; m = F.l2; F.r1 += (d - F.r1) * la; F.r2 += (F.r1 - F.r2) * la; d = F.r2;
      if (pf) { F.pk += pf * F.pk1; const h = m - F.pk - 0.9 * F.pk1; F.pk1 += pf * h; m += F.pk1 * pg * 0.9; }
      if (++this.crn >= hold) { this.crn = 0; this.cl_ = bl[i]; this.cr_ = br[i]; if (this.cl_ || this.cr_) any = 1; }
      const cl_ = this.cl_ || 0, cr_ = this.cr_ || 0; F.bl += bf * F.bb; F.bb += bf * (cl_ - F.bl - 0.75 * F.bb); F.bl2 += bf * F.bb2; F.bb2 += bf * (cr_ - F.bl2 - 0.75 * F.bb2);
      const kl = Math.tanh(F.bb * (3 + 5 * dirt)) * 0.42, kr = Math.tanh(F.bb2 * (3 + 5 * dirt)) * 0.42;
      this.nseed = Math.imul(this.nseed, 1664525) + 1013904223 | 0; const wn = this.nseed / 2147483648; F.nb += 0.55 * (wn - F.nb); F.nl += 0.12 * (F.nb - F.nl); const hiss = (F.nb - F.nl); this.senv *= this.sdec;
      const crack = Math.abs(wn) > 0.99985 - 0.0004 * bad ? wn * st * 0.35 : 0, no = hiss * (sf + sp * this.senv) * 2.2 + crack;
      W[0].ph += w0; W[1].ph += w1; const t = (i + 1) / n, ww = (Math.sin(W[0].ph) + 0.12 * Math.sin(2 * W[0].ph)) * (W[0].a + (W[0].a1 - W[0].a) * t), wx = (Math.sin(W[1].ph) + 0.12 * Math.sin(2 * W[1].ph)) * (W[1].a + (W[1].a1 - W[1].a) * t), we = 0.55 + 0.45 * this.wenv; this.wenv *= 0.99988;
      const oo = (on0 + (this.on - on0) * t) * lev; a = (m + d + kl + no + (ww * 1.2 + wx * 0.7) * we) * oo; b = (m - d + kr + no * 0.96 + (ww * 0.7 + wx * 1.2) * we) * oo;
      L[at + i] = soft(a); R[at + i] = soft(b);
    }
    if (lev > 0.001) { let e = 0; for (let i = 0; i < n; i++) e += L[at + i] ** 2 + R[at + i] ** 2; e /= 2 * n * (v("level") / 0.8) ** 2 * this.avc * this.avc; const c = 1 - Math.exp(-n / (1.2 * SR)); this.pw += (e - this.pw) * c; this.avc += (cl(Math.sqrt(0.0092 / Math.max(1e-5, this.pw)) ** 0.7, 0.5, 1.6) - this.avc) * c; }
    this.bleedOn += (any - this.bleedOn) * half(0.12); for (let k = 0; k < 2; k++) { W[k].a = W[k].a1; if (W[k].ph > 6283) W[k].ph %= 2 * Math.PI; }
    for (let k = 0; k < NS; k++) { this.hits[k] *= Math.exp(-n / (0.09 * SR)); let e = 0; for (let i = 0; i < n; i++) e += this.st[k].l[(p0 + i) % N] ** 2 + this.st[k].r[(p0 + i) % N] ** 2; e /= 2 * n; if (e > 1e-5 && !this.kept) { this.sum[k] += e; this.cnt[k]++; const from = 0.5 * SR / T; this.mg[k] = cl(Math.sqrt(EVEN / ((EVEN * from + this.sum[k]) / (from + this.cnt[k]))), 0.25, 4); } }
    this.pos += n;
  }
}

// ---- eight stations of two bars, made here: a kit, a bass, two leads, chords, a pluck, bells and a drone
export function stations() {
  const N = 32 * STEP, out = [], rnd = (a, b) => hash(a, b, 3) * 2 - 1;
  const put = (name, on, tone, gain) => { const l = new Float32Array(N), r = new Float32Array(N); on.forEach(([s, v, len, p], j) => { const hz = 440 * 2 ** ((p - 69) / 12), n = Math.min(N - s * STEP, Math.round(len * STEP + 6000)); for (let i = 0; i < n; i++) { const e = (1 - Math.exp(-i / 60)) * (i < len * STEP ? 1 : Math.exp(-(i - len * STEP) / 900)), [a, b] = tone(i / SR, hz, i, j); l[s * STEP + i] += a * e * v * gain; r[s * STEP + i] += b * e * v * gain; } }); out.push({ name, l, r, on }); };
  const seq = (list) => list.map((q) => q), sine = (x) => Math.sin(2 * Math.PI * x), saw = (x) => 2 * (x - Math.floor(x)) - 1;
  put("KIT", seq([[0, 1, 1, 36], [2, 0.4, 0.5, 42], [4, 0.9, 1, 38], [6, 0.5, 0.5, 42], [8, 1, 1, 36], [10, 0.45, 0.5, 42], [11, 0.7, 1, 36], [12, 0.9, 1, 38], [14, 0.5, 0.5, 42], [16, 1, 1, 36], [18, 0.4, 0.5, 42], [20, 0.9, 1, 38], [24, 1, 1, 36], [27, 0.6, 0.5, 42], [28, 0.95, 1, 38], [30, 0.5, 0.5, 42]]), (t, hz, i, j) => { const a = p36(t, j), b = rnd(i, j) * Math.exp(-t * 25) * 0.4; return [a + b, a + b * 0.7]; }, 0.7);
  put("BASS", seq([[0, 0.9, 2, 31], [3, 0.6, 1, 31], [6, 0.8, 2, 34], [8, 0.9, 3, 36], [14, 0.6, 2, 38], [16, 0.9, 2, 31], [19, 0.6, 1, 31], [22, 0.8, 2, 29], [24, 0.9, 6, 27]]), (t, hz) => { const a = 0.35 * saw(hz * t) * Math.exp(-t * 2) + 0.4 * sine(hz * t); return [a, a]; }, 0.35);
  put("LEAD", seq([[0, 0.8, 1.5, 67], [2, 0.7, 1.5, 70], [4, 0.9, 3, 74], [8, 0.8, 1.5, 72], [10, 0.7, 1.5, 70], [12, 0.8, 4, 67], [16, 0.8, 1.5, 65], [18, 0.7, 1.5, 67], [20, 0.9, 3, 70], [24, 0.8, 6, 67]]), (t, hz) => [0.3 * saw(hz * t) + 0.2 * sine(hz * t), 0.3 * saw(hz * 1.004 * t) + 0.2 * sine(hz * t)], 0.35);
  put("CHORDS", seq([[0, 0.7, 7, 55], [8, 0.7, 7, 58], [16, 0.7, 7, 51], [24, 0.7, 7, 53]]), (t, hz) => { const a = sine(hz * t) + 0.7 * sine(hz * 1.4983 * t), b = sine(hz * t) + 0.7 * sine(hz * 1.1892 * t); return [a * 0.3, b * 0.3]; }, 0.45);
  put("PLUCK", seq([[1, 0.6, 1, 79], [3, 0.8, 1, 82], [5, 0.6, 1, 79], [7, 0.9, 1, 86], [9, 0.6, 1, 84], [11, 0.8, 1, 82], [13, 0.6, 1, 79], [15, 0.9, 1, 77], [17, 0.6, 1, 79], [19, 0.8, 1, 82], [23, 0.9, 1, 86], [27, 0.8, 1, 82], [31, 0.9, 1, 77]]), (t, hz) => { const a = 0.6 * sine(hz * t + 0.4 * sine(hz * 2 * t) * Math.exp(-t * 14)) * Math.exp(-t * 9); return [a, a * 0.6]; }, 0.9);
  put("ARP", seq(Array.from({ length: 16 }, (_, i) => [i * 2, 0.5 + 0.4 * hash(i, 4, 4), 1.2, [67, 70, 74, 79][i % 4]])), (t, hz) => { const a = 0.35 * Math.sign(sine(hz * t)) * Math.exp(-t * 5); return [a * 0.6, a]; }, 0.35);
  put("BELLS", seq([[4, 0.8, 4, 91], [12, 0.6, 4, 86], [20, 0.8, 4, 94], [28, 0.6, 4, 89]]), (t, hz) => { const a = 0.4 * (sine(hz * t) + 0.5 * sine(hz * 2.76 * t)) * Math.exp(-t * 4); return [a, a * 0.8]; }, 0.8);
  put("DRONE", seq([[0, 0.6, 15.5, 43], [16, 0.6, 15.5, 43]]), (t, hz) => [0.25 * saw(hz * t), 0.25 * saw(hz * 1.003 * t)], 0.35);
  return out;
}
const p36 = (t, j) => (j % 3 === 0 || j % 5 === 0 ? 0.9 * Math.sin(2 * Math.PI * (50 * t + 6 * (1 - Math.exp(-t * 30)))) * Math.exp(-t * 7) : 0);

const secs = 8, N = Math.ceil(secs * SR / 128) * 128, name = (i) => (i < 8 ? "p" + i : "d" + (i - 8));
const NAMES = VALUES.map((q) => q.key), BITS = { pick: 1 };
// the cases: the presets by themselves; then throws, each with notes held, beats, bits and a step's locks on the way
function cases() {
  const list = PRESETS.map((p, i) => ({ name: name(i), v: { ...p.v, how: 0 }, ev: [] }));
  for (let i = 0; i < 16; i++) {
    const n = 1 + Math.floor(hash(i, 1, 11) * 1023), v = { ...throwOf(n, { ...DEF, tune: hash(i, 2, 11), slip: hash(i, 3, 11) * 0.5 }), how: 0, hit: 0 }, ev = [], h = (q) => hash(i, q, 12);
    for (let j = 0; j < 4; j++) { const at = Math.floor((0.3 + j * 1.8 + h(j)) * SR / 32) * 32, len = Math.floor((0.3 + h(j + 4)) * SR / 32) * 32, k = Math.floor(h(j + 8) * 8), kind = (i + j) % 4, note = kind === 0 ? 8 + k : kind === 1 ? k : 60 + k, vel = 40 + Math.floor(h(j + 12) * 87); ev.push([at, 1, note, vel], [at + len, 0, note, 0]); if (kind === 3) ev.push([at + 6400, 1, 60 + (k + 3) % 8, 90], [at + len + 9600, 0, 60 + (k + 3) % 8, 0]); }
    // a step's locks without a note: at the grid's line a sixteenth begins on
    for (let j = 0; j < 3; j++) { const s = 6 + Math.floor(h(j + 20) * 50), at = Math.floor(s * STEP / 32) * 32, q = VALUES[[1, 10, 16, 21, 22, 13][(i + j) % 6]]; ev.push([at, 2, q.key === "recep" ? 1 : NAMES.indexOf(q.key), q.kind === "pick" ? Math.floor(h(j + 24) * (q.max + 1)) : +h(j + 24).toFixed(4), s]); }
    list.push({ name: name(8 + i), v, ev: ev.sort((a, b) => a[0] - b[0]) });
  }
  return list.concat(list.map((c, i) => ({ ...c, name: "k" + i, kept: true, v: { ...c.v, how: 1 } })));
}
function play(c, st) {
  const m = new Ref(); m.setStations(st); if (c.kept) m.keep(); m.v = { ...DEF, ...c.v }; const L = new Float32Array(N), R = new Float32Array(N); let e = 0; const order = [];
  for (let f = 0; f < N; f += 32) {
    for (; e < c.ev.length && c.ev[e][0] <= f; e++) { const [, w, a, b, s] = c.ev[e]; if (w === 2) { m.lk = { ...(m.lk || {}), [NAMES[a]]: b }; m.lkEnd = s + 1; } else if (a >= 24) m.hold((a - 60) & 7, !!w, b / 127); else if (a >= 8) m.beatOf(a - 8, !!w); else m.bitsOf(a, !!w); }
    m.pos = f; m.grid(L, R, f);
  }
  return [L, R];
}
const [mode, dir] = process.argv.slice(2);
if (mode === "choices") {
  const out = []; for (let i = 0; i < 4000; i++) { const a = Math.floor(hash(i, 1, 1) * 40000), b = Math.floor(hash(i, 2, 1) * 200), c = Math.floor(hash(i, 3, 1) * 100); out.push(`h ${a} ${b} ${c} ${hash(a, b, c) * 4294967296}`); }
  for (let n = 0; n < 1024; n++) { const u = universe(n); out.push(`u ${n} ${u.order.join(" ")} ${u.side.join(" ")} ${u.place.map((x) => x.toFixed(12)).join(" ")} ${u.pow.map((x) => x.toFixed(12)).join(" ")}`); }
  const row = (v) => NAMES.map((k) => (+v[k]).toFixed(9)).join(" ");
  for (let n = 1; n < 1024; n++) out.push(`t ${n} ${row(throwOf(n, { ...DEF, how: 2 }))}`);
  for (let n = 0; n < 1024; n++) { const from = throwOf(1 + n % 1023, { ...DEF, how: 2 }), rounded = Object.fromEntries(Object.entries(from).map(([k, x]) => [k, Math.fround(x)])), q = nudged(rounded, n * 977); out.push(`n ${n} ${q.moved} ${row(q.v)}`); }
  // cells: a radio that never sounds, asked in 2,000 places for a hundred sixteenths each
  const m = new Radio(); for (let i = 0; i < 2000; i++) { const n = Math.floor(hash(i, 5, 2) * 1024), v = n ? throwOf(n, { ...DEF }) : { ...DEF }; v.tune = Math.fround(hash(i, 6, 2)); v.hit = 0; m.v = Object.fromEntries(Object.entries(v).map(([k, x]) => [k, Math.fround(x)])); m.v.uni = n; m.st = []; const s0 = Math.floor(hash(i, 7, 2) * 2000), c = []; for (let s = s0; s < s0 + 100; s++) { const x = m.aim(s * STEP, 0), q = m.cell(s, x); c.push(`${q.m}${q.r}${q.c < 0 ? "-" : q.c}${q.lost ? 1 : 0}`); } out.push(`c ${n} ${s0} ${NAMES.map((k) => m.v[k].toFixed(9)).join(" ")} ${c.join("")}`); }
  writeFileSync(dir + "/choices.txt", out.join("\n") + "\n");
} else if (mode === "cases") {
  const st = stations(), all = new Float32Array(NS * 2 * st[0].l.length); st.forEach((s, k) => { all.set(s.l, k * 2 * s.l.length); all.set(s.r, (k * 2 + 1) * s.l.length); });
  writeFileSync(dir + "/stations.f32", Buffer.from(all.buffer)); const R = new Radio(); R.setStations(st);
  writeFileSync(dir + "/hits.txt", st.flatMap((s, k) => s.at.flatMap((o, i) => (o ? [`${k} ${i} ${o.v} ${o.len} ${o.next - i} ${o.pitch}`] : []))).join("\n") + "\n");
  writeFileSync(dir + "/skips.txt", st.flatMap((s, k) => s.at.flatMap((o, i) => (o ? [`${k} ${i} ${o.skip}`] : []))).join("\n") + "\n");
  const list = cases(); writeFileSync(dir + "/cases.txt", list.map((c) => c.name).join("\n") + "\n");
  for (const c of list) {
    writeFileSync(`${dir}/${c.name}.txt`, `${N} ${c.v.uni || 0}\n${NAMES.map((k) => (+c.v[k]).toFixed(9)).join(" ")}\n${c.ev.map((e) => e.join(" ")).join("\n")}${c.ev.length ? "\n" : ""}`);
    const [L, R2] = play(c, st), o = new Float32Array(2 * N); for (let i = 0; i < N; i++) { o[2 * i] = L[i]; o[2 * i + 1] = R2[i]; } writeFileSync(`${dir}/${c.name}.ref.f32`, Buffer.from(o.buffer));
  }
} else if (mode === "compare") {
  const f32 = (p) => { const b = readFileSync(p); return new Float32Array(b.buffer, b.byteOffset, b.length / 4); }; let bad = 0, all = 1e9, tenth = 1e9;
  const names = readFileSync(dir + "/cases.txt", "utf8").trim().split("\n"), n = names.length;
  for (const c of names) {
    const a = f32(`${dir}/${c}.ref.f32`), b = f32(`${dir}/${c}.f32`); let s = 0, d = 0, worst = 1e9, at = 0; const W = 8820;
    for (let i = 0; i + W <= a.length; i += W) { let ws = 0, wd = 0; for (let j = i; j < i + W; j++) { ws += a[j] ** 2; wd += (a[j] - b[j]) ** 2; } s += ws; d += wd; const q = 10 * Math.log10((ws + 1e-7) / (wd + 1e-12)); if (q < worst) { worst = q; at = i / 2 / SR; } }
    const q = 10 * Math.log10(s / (d + 1e-12)), good = q >= 40 && worst >= 30 && a.length === b.length; bad += !good; all = Math.min(all, q); tenth = Math.min(tenth, worst);
    if (!good || process.argv[4] === "-v") console.log(`${good ? "     " : "FAIL "}${c}: ${q.toFixed(1)} dB apart, ${worst.toFixed(1)} in the worst tenth of a second (at ${at.toFixed(1)} s)`);
  }
  console.log(`${bad ? "FAIL" : "ok  "} its sound is the approved mockup's  ${bad} of ${n} differ; ${all.toFixed(1)} dB apart at the least, ${tenth.toFixed(1)} in the worst tenth of a second`); process.exit(bad ? 1 : 0);
}
