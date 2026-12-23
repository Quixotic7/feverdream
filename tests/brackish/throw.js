// SPDX-License-Identifier: MPL-2.0
// BRACKISH's DICE and NUDGE. The dice have 1024 sides, and each is always the same instrument: throw 417 is throw 417 on every
// machine. So a step can throw them in the middle of a song with nothing to work out first, a song sounds the same each time it is
// played, and a throw can be told to a friend by its number. A side too quiet to be of use was
// drawn again, and how loud each one is was measured once: TABLE holds, for each side, which draw it is and its LEVEL.
import { VALUES, CREATURE } from "./values.js";
export const hash = (a, b, c, d) => { let x = (a * 374761393 + b * 668265263 + c * 2147483647 + d * 1274126177) | 0; x = Math.imul(x ^ (x >>> 13), 1274126177); x = Math.imul(x ^ (x >>> 16), 2246822519); return ((x ^ (x >>> 15)) >>> 0) / 4294967296; };
export const SIDES = 1024;
const TABLE = "0m2_2X2Y1W0b0\\1k0_0:0h1L0W0U3e0L0S2]0i0P0X1l0Z0b1a0M0K0R0l0k0\\0D0L0S0U0]0U1U0[0d0U0a0k0I0c0b0g0k0b0P0b1R0b0T0[0S0X0]0J0]1K0M0E0`1R0a0V0O0c0f0B0h0U1Z0@0?0U0T0C0F0?3X0c0d1f0K0^0F0>1Q0I1a0Y0R0m1Y0\\1Q1\\3]1I2k0;0d0m0X1S1]0a0b1f0L0b0i0c0M0K0T0A0j0`0j0O1[1M1G0T2Z0L0P1R0U0e0`0I0X1j0O5R1S0N0U0d2D0[0f0Q2i0U0J0X0L0b0@0F0g1T1]0k3[0T0k4X2h0e0T1M0X0h0W0`0k0[0E2Q0C0R2X1V0D4f1N1N1X0\\0I1j0V0b0?0S0k0J0c1]2S1c0R0T1B0E0]0m0R0V0j1T1\\0k1`0K0b0E3_1N0^0D0X0K0f0Y0f0k1k0N0]0X0b0M1e0C0A0G0Y0b0e0S1Q0L0a0D2_0R0?0`2^3R2m0L1[0[0^1\\0T1Z1I0Z0[0c0V0S0Q0d0K2C0h1L1B2K0<1U0K0h0D0;0Q1m0h0j0P2`0T0N0`0l1a0h0[0S1E0J0L0O1^0Q0a1`0U2X1_0R0K0U0G0Y0[0`0V1e0V1H1i1E0P0f0]1f2R1<1H0Z0a2g0c0T0>1g2^0e3N0e0Z1N0a0F0H2O0A0O0N0F1C0`0e0k1U2\\0\\0S0V0=0>1W0D0k0Z0h0i0N0E0Z2:0i1B0L0[1F0M0X0T0f1\\1Q0P0e0a0U0h1C0e1R0d0f0K0V0d0L0]1l0U0O0d0=0U2j0B0I0j0P0X0i0C1Q3[4Y0l0a1R0[0R0g1W0d0Q0I0X0H1j0S2I0k1M0e0J0;0_0_2]0P1D2P0C0=0d0T0a1e0B0T0^0Y0S0Z1O0m0\\1C0W0g0m1W0N1`3F0`0^0Y0f2F1:0Q1K0I0`0M0;0h0_1j1K0B0i0_0U1Y0D0N0i1>0I0I1i0d0Y0S1V1`0e0h0X0N1?0^0g2k0C0I1Z2]0\\0J0R1L0W0W2^1B0j1`0d0J0j3S1E0^0P0l0?2Y0B0\\0a1j1Q0W0k1d0P0`1S0i1L0a1^0l0e1C0I0N0^0f0B0J0d1i0B0D0B0?0^0G1E0O0B0N0a0V0]1Z0e0T0^0O1K2O0b0D0a1`0b0k0l0l1U0c0D0O0c2^0E2i0]0c080i0:0i0P1?0e0_0V2e0E0O0D0J0[0f0S0[0_1X0k0b1H0V0_0I1i0T1P0[0A0C1O0G1`1O1?0[1P0<0i0O0f0O2F0f0d0U0U0_0S0B0=0k090U1k3i0X0B0f0U0K0T0O0b0B0A0H1\\0G0h1Z2C1F2b0K0h0`0]1V0f0V0`0O0a0A0a0k1`0k0F0?0Z0X0`0K0c0b2[0Z0H3L0j2O0@0P0L0E0L0f0m0k1L0D0?0X0H0i0S1e0M0Y1j0g0E0_0@1f3Y0f0g0b0O0m0^0=0X0G1G0T0Q0D0g0P0N1E0g0^0`1]0E0U0l0A0G0]0J1e0\\1^0R0U0V0O0R1F1j0P0Z0k0T1X0P0T0`0R0m0b0\\0j0l0`0^0[0]0b0Z0N0i0K0T2P0f0^0E0K0J1V3R0D0;0e0\\0a0J0^0>5L0H1G0e0X1R0W0R0j1N080a0l1O0S0I0C0]2=1P0`1\\0e1L0P0E0b0K0_0V1[0g1V0Q0U0K0B0h0X2b1S0\\0_0[1e0P0^0Z1M1h0N1X0<0M0S2g0Q0D1Q0W0T0f0P1]1D0_1e0e0k0K1?0?0[0j0k0D0P0V0`0>0Z0Z0Q1L0D0T0H1>0l1S0g0a0T0P1?0U0>0P0V1c1m0P1e0c0N2V0H0N4`0M1h0\\1H0e0C0U0h0h0U0O0V0A0]0I0T0j0N0`0H0^0U0_0D0M0[090m0H0e0X0I0R0d0^2R0Y0j0m0\\2g1T0S1V0X1Z1\\1\\0E0_0S0D0_0]0O0g1O0k1d0h0k0K0U0Z3T0b0e1j1c1Q0O0h0[0a0\\1C1@0l0Z0H0R0G0j2F1T1Z1X0W1V0B0U0h1V1E1^0O0^0=0[2E0i0B0e1T0Y0B3g3\\0i0]0;1]0_0B1O0N0_0B0_1^0@0\\0d0N";
// side k of the dice: every value but ON HIT
export const throwOf = (k) => ({ ...draw(k + SIDES * (TABLE.charCodeAt(2 * k) - 48)), level: 0.25 + 0.75 * (TABLE.charCodeAt(2 * k + 1) - 48) / 63 });
export function draw(n) {
  let q = 0; const r = () => hash(977, n, 81, q++), pick = (a) => a[Math.floor(r() * a.length)], some = (p, a, b, no = 0) => { const h = r(), u = r(); return h < p ? a + (b - a) * u : no; }, v = {
    shape: r(), material: pick([0, 0, 1, 1, 2, 3, 4]), ring: some(1, 0.25, 0.8), damp: some(1, 0.1, 0.7), crack: some(0.3, 0.1, 0.65), hard: r(), rub: some(0.4, 0.25, 0.95), rain: some(0.25, 0.25, 0.8),
    water: some(1, 0.1, 0.9), liquid: pick([0, 0, 0, 1, 2, 3]), heat: some(0.5, 0, 1, 0.5), slosh: some(1, 0.1, 0.65), splash: some(1, 0, 0.6), earx: r(), eary: some(1, 0.25, 0.95), focus: some(1, 0, 0.95),
    motion: Math.floor(r() * 12), force: some(1, 0.4, 1), speed: pick([1, 2, 2, 3]), tilt: 0.5, stones: Math.floor(r() * 4), many: pick([0, 0, 1, 2, 3, 3, 4, 5]), ripple: pick([0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, -5, -3, -2, 2, 3, 4]), rtime: pick([1, 2, 2, 4]),
    creature: Math.floor(r() * CREATURE.length), count: pick([1, 1, 2, 3]), nerves: some(1, 0.3, 0.9), notes: pick([2, 2, 2, 1]), grid: pick([0, 3, 3, 5, 1]), octave: pick([-1, 0, 0, 0, 1]), spread: some(1, 0.4, 1), level: 0.6 };
  return v;
}
// a few values moved a little; n says which way. LEVEL, TILT, OCTAVE and ON HIT stay as they are
export function nudged(from, n) {
  let q = 0, moved = 0; const r = () => hash(977, n, 82, q++), v = { ...from };
  for (const p of VALUES) {
    const go = r(), u = r(); if (["level", "tilt", "octave", "onhit"].includes(p.key) || go >= (p.kind === "cont" ? 0.4 : 0.1)) continue;
    moved++; v[p.key] = p.kind === "cont" ? Math.max(0, Math.min(1, from[p.key] + (u - 0.5) * 0.36)) : p.kind === "int" ? Math.max(p.min, Math.min(p.max, from[p.key] + (u < 0.5 ? -1 : 1))) : Math.floor(u * (p.max + 1));
  }
  delete v.onhit; return { v, moved };
}
// what a sound is called: a preset, or DICE and its number, and how many nudges since
export const called = (name, more = 0) => { const q = / \+(\d+)$/.exec(name), n = more + (q ? +q[1] : 0); return name.replace(/ \+\d+$/, "") + (n ? " +" + n : ""); };
