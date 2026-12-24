// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Shapes and chords by chance, and what the mock-up the owner played makes of them (docs/mockups/note-bends/model.js), for
// tools/shapetest.c to compare the engine's with (docs/M0-AUDIT.md 809). node tools/shapemodel.mjs [how many] [seed]
import { readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const window = {};
new Function("window", readFileSync(join(dirname(fileURLToPath(import.meta.url)), "../docs/mockups/note-bends/model.js"), "utf8"))(window);
const M = window.Clip;
let r = Number(process.argv[3] || 809) >>> 0;
const rnd = (n) => { r = (Math.imul(r, 1664525) + 1013904223) >>> 0; return Math.floor((r / 4294967296) * n); }, span = (a, b) => a + rnd(b - a + 1);
const chord = () => { const n = span(1, 8), at = span(30, 80), s = new Set(); while (s.size < n) s.add(at + rnd(26)); return [...s].sort((a, b) => a - b); };
const out = [];
for (let k = 0; k < Number(process.argv[2] || 2000); k++) {
  const A = chord(), B = chord(), at = rnd(A.length), odd = rnd(5) === 0;
  const a = rnd(4) ? span(-240, 240) : 0, i = span(5, 100), o = span(5, 100), b = rnd(4) ? span(-240, 240) : 0, n = rnd(3) === 0, c = rnd(3) ? span(-100, 100) : 0, p = span(0, 100), q = span(0, 100);
  const x = { a: a / 10, i: i / 100, o: o / 100, b: b / 10, next: n, c: c / 100, p: p / 100, q: q / 100 };
  M.S.notes = [];
  A.forEach((pitch, j) => M.add(0, pitch, { ...M.PLAIN, len: 4, ...(j === at ? x : {}) }));
  B.forEach((pitch) => M.add(odd ? 9 : 4, pitch, { ...M.PLAIN, len: 4 }));
  const N = M.chord(0), note = N[at], to = M.pairs(0), row = [a, i, o, b, n ? 1 : 0, c, p, q, M.endOf(note), A.length, ...A, B.length, ...B, ...N.map((m) => B.indexOf(to.get(m.id).pitch))];
  for (let j = 0; j < 12; j++) { const u = j === 0 ? 0 : j === 1 ? 1 : rnd(10001) / 10000, come = rnd(4) === 0; row.push(u, come ? 1 : 0, M.bendAt(note, u, come), M.pressAt(note, u)); }
  out.push(row.join(" "));
}
process.stdout.write(out.length + "\n" + out.join("\n") + "\n");
