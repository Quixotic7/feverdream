// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A note's shape, drawn (docs/M0-AUDIT.md 809): the line of its bend, how hard it is pressed, and which note of the next chord each note
// glides to. The same sums as the engine's (core/shape.c), which play it, and as the approved mock-up's (docs/mockups/note-bends/model.js):
// web/test.mjs holds these to the mock-up's, tools/shapetest.c the engine's. v is a note's eight values as shapeOf gives them (js/model.js): START and END in semitones,
// IN, OUT and both pressures in per cent, TO NEXT 0 or 1, CURVE -100 to 100. Nothing here changes a note.
import { SHAPE as D } from "./model.js";

export const curve = (u, c) => (c === 0 ? u : c > 0 ? 1 - Math.pow(1 - u, 1 + 4 * c) : Math.pow(u, 1 - 4 * c));      // c: -1 slow first, 0 straight, 1 fast first
// semitones off the note's pitch at x, 0 to 1 of its time; end: where it ends, its END or with TO NEXT the way to the note it goes to; come: another note glided here, so it begins at its pitch
export function shapeBend(v, x, end, come = false) {
  const i = v[D.IN] / 100, o = v[D.OUT] / 100, c = v[D.CURVE] / 100;
  let b = 0;
  x = Math.max(0, Math.min(1, x));
  if (!come && v[D.START] && x < i) b += v[D.START] * (1 - curve(x / i, c));
  if (end && x > 1 - o) b += end * curve(Math.min(1, (x - 1 + o) / o), c);
  return b;
}
export const shapePress = (v, x) => (v[D.PRESS0] + (v[D.PRESS1] - v[D.PRESS0]) * Math.max(0, Math.min(1, x))) / 100;      // 0 to 1
export const heardShape = (v) => !!(v[D.START] || v[D.END] || v[D.NEXT] || v[D.PRESS0] || v[D.PRESS1]);      // it changes what is heard: IN, OUT and CURVE alone do not

// a and b: the pitches of a chord and of the next one, each from the lowest. Which of b each of a goes to: no two cross, and the ways are together the
// shortest there are; with more here than there, several may go to one. Of two answers as short, the lower notes'
export function pairsOf(a, b) {
  const n = a.length, m = b.length, cost = Array.from({ length: n + 1 }, () => new Array(m + 1).fill(0)), at = Array.from({ length: n }, () => new Array(m + 1).fill(m - 1));
  if (!n || !m) return [];
  for (let i = n - 1; i >= 0; i--) for (let j = 0; j <= m; j++) {
    cost[i][j] = 1 << 20;
    for (let t = j; t < m && !(n <= m && m - t < n - i); t++) { const c = Math.abs(a[i] - b[t]) + cost[i + 1][n <= m ? t + 1 : t]; if (c < cost[i][j]) { cost[i][j] = c; at[i][j] = t; } }
  }
  const out = [];
  for (let i = 0, j = 0; i < n; i++) { const t = at[i][j]; out.push(t); j = n <= m ? t + 1 : t; }
  return out;
}
const REV = 1;                                          // (core.h, DIR_REV: there and back, and random, are drawn as going forward)
const chordOf = (q, s) => q.notes.filter((n) => n[0] === s).sort((x, y) => x[2] - y[2]);
// The next step with notes after step s of the page's copy of a clip, the way the clip runs, over the steps a triplet page has not and round the loop; s itself
// where there is no other. { to, gap: how many steps are played until then, span: how many steps of the grid that is }; null: s is not in the loop, or there are no notes
export function nextChord(q, s) {
  const n = Math.max(1, q.len | 0), a = (q.la | 0) * 16 + (q.lo | 0), by = (q.dir | 0) === REV ? -1 : 1, has = new Set(q.notes.map((x) => x[0]));
  let pos = s - a, went = 0;
  if (pos < 0 || pos >= n) return null;
  for (let i = 1; i <= n; i++) {
    pos = ((pos + by) % n + n) % n;
    if (q.feel && (a + pos) % 4 === 3) continue;
    went++;
    if (has.has(a + pos)) return { to: a + pos, gap: went, span: i };
  }
  return null;
}
// Where the notes of step s glide to with TO NEXT: { to, gap, span, late: how far off its step the next chord's note starts, by pitch, map: pitch -> the pitch it goes to }
const kept = new WeakMap();                             // (by the clip's own copy, which is a new one at each change of it)
export function glideOf(q, s) {
  let m = kept.get(q);
  if (!m) kept.set(q, m = new Map());
  if (!m.has(s)) {
    const go = nextChord(q, s), A = go ? chordOf(q, s) : [], B = go ? chordOf(q, go.to) : [], way = pairsOf(A.map((n) => n[2]), B.map((n) => n[2]));
    m.set(s, go && A.length ? { ...go, map: new Map(A.map((n, i) => [n[2], B[way[i]][2]])), late: new Map(A.map((n, i) => [n[2], B[way[i]][1]])) } : null);
  }
  return m.get(s);
}
