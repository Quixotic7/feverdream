// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// QUARTET's patching (docs/DEVICES-PLAN.md 9.9), what does not draw: which point a held cable would take, and the
// cable as a rope. The page draws from these and drops by them, so what lights is what is made; the checks
// (web/test.mjs) run them on every layout.

export const REACH = 14;                                // how near a point the held plug must come to take it, in dots

// The one answer to "where would it go": of the points that can be seen and are of the kind wanted (out: an output),
// the nearest within reach of x, y; null if none. A point: { key, out, x, y, vis }
export function pickPoint(points, out, x, y, reach = REACH) {
  let best = null, bd = reach * reach;
  for (const p of points) {
    if (!p.vis || !!p.out !== !!out) continue;
    const d = (p.x - x) * (p.x - x) + (p.y - y) * (p.y - y);
    if (d <= bd) best = p, bd = d;
  }
  return best;
}

// A cable as a rope: N points worked by Verlet steps with gravity, its two ends pinned where they are put. Its length
// is a little over the distance between its ends; it never hangs below `floor`. At rest it stops being worked out,
// until an end moves.
export class Rope {
  constructor(n = 16) { this.n = n; this.p = null; this.q = null; this.still = 0; this.a = null; this.b = null; }
  place(a, b) {                                          // laid straight from a to b, at rest
    this.p = []; this.q = [];
    for (let i = 0; i < this.n; i++) { const u = i / (this.n - 1), x = a[0] + (b[0] - a[0]) * u, y = a[1] + (b[1] - a[1]) * u; this.p.push([x, y]); this.q.push([x, y]); }
    this.a = [...a]; this.b = [...b]; this.still = 0;
  }
  // a frame's step: a and b where the ends are now; floor, the lowest a point may be; returns whether it moved
  step(a, b, floor = 1e9, g = 0.35) {
    if (!this.p) this.place(a, b);
    const moved = !this.a || Math.abs(a[0] - this.a[0]) + Math.abs(a[1] - this.a[1]) + Math.abs(b[0] - this.b[0]) + Math.abs(b[1] - this.b[1]) > 0.01;
    this.a = [...a]; this.b = [...b];
    if (moved) this.still = 0;
    if (this.still > 40) return false;
    const n = this.n, d = Math.hypot(b[0] - a[0], b[1] - a[1]), len = d + 3 + 22 / (1 + d / 70), seg = len / (n - 1);      // (stretchy: the further apart its ends, the less it hangs; a short one droops, a long one pulls nearly straight: the owner, 7 December 2026)
    let mv = 0;
    for (let i = 1; i < n - 1; i++) {                    // inertia, a little damped, and gravity
      const P = this.p[i], Q = this.q[i], vx = (P[0] - Q[0]) * 0.96, vy = (P[1] - Q[1]) * 0.96;
      Q[0] = P[0], Q[1] = P[1];
      P[0] += vx, P[1] += vy + g;
      mv += Math.abs(vx) + Math.abs(vy);
    }
    this.p[0] = [...a], this.p[n - 1] = [...b];
    for (let it = 0; it < 12; it++) {                    // each link held to its length; the ends pinned
      for (let i = 0; i < n - 1; i++) {
        const P = this.p[i], R = this.p[i + 1], dx = R[0] - P[0], dy = R[1] - P[1], d = Math.hypot(dx, dy) || 1e-6, e = (d - seg) / d / 2;
        if (d <= seg) continue;                          // (a rope pushes nothing: only too long a link is pulled in)
        if (i > 0) P[0] += dx * e, P[1] += dy * e;
        if (i + 1 < n - 1) R[0] -= dx * e, R[1] -= dy * e;
        if (i === 0) R[0] -= dx * e, R[1] -= dy * e;
        if (i + 1 === n - 1) P[0] += dx * e, P[1] += dy * e;
      }
      this.p[0] = [...a], this.p[n - 1] = [...b];
      for (let i = 1; i < n - 1; i++) if (this.p[i][1] > floor) this.p[i][1] = floor;
    }
    this.still = mv < 0.05 * n ? this.still + 1 : 0;
    return true;
  }
  lowest() { let k = 0; for (let i = 1; i < this.n; i++) if (this.p[i][1] > this.p[k][1]) k = i; return this.p[k]; }
}

// how far a seating plug has gone in, 0..1, from when it began: about 120 ms, eased
export const seated = (t0, now) => { const u = Math.max(0, Math.min(1, (now - t0) / 120)); return 1 - (1 - u) * (1 - u); };
