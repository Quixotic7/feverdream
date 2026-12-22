/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH's sound against the approved one (docs/M0-AUDIT.md 753): tests/brackish/ref.mjs plays its 118 cases and sets
 * each beside what the engine made of it (build/tools/fd-brackishtest --cases DIR). The same as `ref.mjs check DIR`, by
 * several workers at once; first, that the approved files are the approved ones; and beside the sound its picture, every
 * number of it, four times a second (DIR/<name>.see) against the mockup's own view(). Three cases are compared with the
 * approved sound without its click (brackish-fade.mjs, docs/M0-AUDIT.md 754). node tests/brackish-check.mjs DIR [-v] */
import { createHash } from "node:crypto";
import { existsSync, readFileSync } from "node:fs";
import { availableParallelism } from "node:os";
import { join } from "node:path";
import { fileURLToPath } from "node:url";
import { isMainThread, parentPort, Worker, workerData } from "node:worker_threads";
import { FADED, FadedRef } from "./brackish-fade.mjs";
import { cases, differ, LIMIT, Ref, render, WORST } from "./brackish/ref.mjs";

const APPROVED = {
  "tank.js": "fc1afbfbe722153c4758d300a9ec696a543bd903c0a8284e4fd457dbbce1de8c",
  "values.js": "ba8e776f67c591b764fdaf966da07dce4920cd20b4b70f9fc0c9a0a5fc654eef",
  "throw.js": "becef855d1b87e245cc5fd2be36f9f20ae88bc5a32074a3000d7573d91534933",
};
// ---- its picture: core/brackish.h's BK_VTANK numbers of a tank, by name, out of what view() gives
const VIEW = 449, VTANK = 134, NEVER = 99;
const age = (s) => Math.min(NEVER, s);
const flat = (T) => {
  const o = { note: T.note, held: +T.held, loud: T.loud, locked: +T.locked, ang: T.ang, up: T.up, x: T.x, y: T.y, z: T.z, air: T.air, k: T.k, p: T.p, a: T.a, n: T.n, phi: T.phi, s2: T.s2, spl: age(T.spl), spa: T.spa, spn: T.spn, rip: age(T.rip), asp: T.asp, hs: T.hs,
    shape: T.shape, water: T.water, liquid: T.liquid, material: T.material, creature: T.creature, heat: T.heat, crack: T.crack, earx: T.earx, eary: T.eary, under: T.under, fc: T.fc, stones: T.stones, rub: T.rub, hit: T.count ? age(T.hit) : NEVER, "stones there": T.st.length, "creatures there": T.fish.length };
  for (let i = 0; i < 6; i++) { const s = T.st[i]; o[`stone ${i} x`] = s ? s.x : 0; o[`stone ${i} y`] = s ? s.y : 0; o[`stone ${i} flash`] = s ? age(s.flash) : 0; }
  for (let i = 0; i < 6; i++) { const c = T.fish[i], at = c && c.at ? c.at : [0, 0], q = c ? [c.x, c.y, c.to, c.f, c.u, age(c.flash), at[0], at[1], c.runs, c.rot, c.walk, c.lure < 0 && c.lure !== -1 ? c.lure : age(c.lure), age(c.bite)] : Array(13).fill(0); ["x", "y", "to", "f", "u", "flash", "at x", "at y", "runs", "rot", "walk", "lure", "bite"].forEach((w, j) => { o[`creature ${i} ${w}`] = q[j]; }); }
  return o;
};
const more = (T) => {
  const o = {}, put = (what, list, cap, w) => { o[what] = Math.min(cap, list.length); for (let i = 0; i < cap; i++) for (let j = 0; j < w; j++) o[`${what} ${i}.${j}`] = i < list.length ? list[i][j] : 0; };
  put("marks", T.marks, 32, 2), put("rain", T.rain, 28, 3), put("bubbles", T.bubs.map((b) => [b.x, b.y, +b.pop]), 16, 3);
  for (let i = 0; i < 16; i++) o["bump " + i] = T.bumps ? T.bumps[i] : 0;
  return o;
};
// the sound as `render` makes it, and what is seen after every 86 blocks
const seeing = (list, R) => class extends R {
  render(l, r, n) { super.render(l, r, n); this.blocks = (this.blocks || 0) + 1; if (this.blocks % 86) return; for (const T of this.tanks) T.mid = null; /* (it keeps a LAUNCH's marks from the strike before, which was as hard or not) */ list.push(this.view().map((T) => [flat(T), more(T)])); }
};
function look(f, seen) {                                // how many numbers, how many of them not the same, and the first of those
  const b = existsSync(f) ? readFileSync(f) : Buffer.alloc(0), F = new Float32Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length)), size = VIEW + 8 * VTANK, out = { n: 0, off: 0, first: "" };
  if (F.length !== seen.length * size) return { n: 0, off: 1, first: `${F.length / size} pictures and not ${seen.length}` };
  seen.forEach((tanks, i) => {
    const at = i * size, front = (i + 1) % 8, same = (name, is, want) => { out.n++; if (!(Math.abs(is - want) <= 0.002 + 0.002 * Math.abs(want)) && !out.off++) out.first = `${name} after ${((i + 1) * 86 * 128 / 44100).toFixed(2)} s: ${is.toFixed(4)}, it is ${(+want).toFixed(4)}`; };
    tanks.forEach(([T], k) => Object.entries(T).forEach(([w, x], j) => { same(`tank ${k + 1} ${w}`, F[at + VIEW + k * VTANK + j], x); if (k === front) same(`the front one, ${k + 1}, ${w}`, F[at + 100 + j], x); }));
    Object.entries(tanks[front][1]).forEach(([w, x], j) => same(`the front one, ${front + 1}, ${w}`, F[at + 234 + j], x));
  });
  return out;
}
if (isMainThread) {
  const dir = process.argv[2], n = Math.max(2, Math.min(12, availableParallelism() - 2)), all = [];
  let failed = 0;
  const say = (ok, what) => { failed += !ok; console.log(`${ok ? "ok  " : "FAIL"} ${what}`); };
  const wrong = Object.keys(APPROVED).filter((f) => createHash("sha256").update(readFileSync(new URL("./brackish/" + f, import.meta.url))).digest("hex") !== APPROVED[f]);
  say(!wrong.length, `the approved sound's three files are as they were approved${wrong.length ? "  changed: " + wrong.join(", ") : ""}`);
  await Promise.all(Array.from({ length: n }, (_, i) => new Promise((done, no) => {
    const w = new Worker(fileURLToPath(import.meta.url), { workerData: { dir, i, n } });
    w.on("message", (m) => all.push(...m)), w.on("error", no), w.on("exit", done);
  })));
  const bad = all.filter((q) => !q.ok), by = (k) => all.reduce((a, b) => (b[k] > a[k] ? b : a), { name: "none", all: -999, worst: -999, at: 0 });
  const line = (q) => `${q.name}  ${q.all.toFixed(1)} dB, worst ${q.worst.toFixed(1)} dB at ${q.at.toFixed(1)} s`;
  for (const q of process.argv[3] === "-v" ? all.sort((a, b) => b.all - a.all) : bad) console.log(`${q.ok ? "ok  " : "FAIL"} ${line(q)}`);
  const a = by("all"), w = by("worst");
  say(!bad.length && all.length === 118, `its sound is the approved one: ${all.length} cases, ${bad.length} too far off, ${FADED.length} of them without its click (${FADED.join(", ")}). The furthest ${a.all.toFixed(1)} dB under the case (${a.name}; at most ${LIMIT}), and ${w.worst.toFixed(1)} in its worst tenth of a second (${w.name}; at most ${WORST})`);
  const blind = all.filter((q) => q.see.off);
  for (const q of blind.sort((x, y) => y.see.off - x.see.off).slice(0, 12)) console.log(`     ${q.name}: ${q.see.off} of ${q.see.n}, ${q.see.first}`);
  say(!blind.length && all.length === 118, `and it is seen as the approved one is: ${all.reduce((k, q) => k + q.see.n, 0)} numbers of its picture, ${all.reduce((k, q) => k + q.see.off, 0)} not the same`);
  process.exit(failed ? 1 : 0);
} else {
  const { dir, i, n } = workerData;
  parentPort.postMessage(cases().filter((_, k) => k % n === i).map((c) => {
    const f = join(dir, c.name + ".f32");
    if (!existsSync(f)) return { name: c.name + " (not there)", ok: false, all: 0, worst: 0, at: 0, see: { n: 0, off: 0 } };
    const b = readFileSync(f), seen = [], q = differ(render(c, seeing(seen, FADED.includes(c.name) ? FadedRef : Ref)), new Float32Array(b.buffer.slice(b.byteOffset, b.byteOffset + b.length)));
    return { name: c.name, ok: !q.bad && q.all <= LIMIT && q.worst <= WORST, all: q.all, worst: q.worst, at: q.at, see: look(join(dir, c.name + ".see"), seen) };
  }));
}
