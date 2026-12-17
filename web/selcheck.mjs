// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The chosen track named in the page's actions (BETA-18-REVIEW-6 step 6, docs/M0-AUDIT.md 428). While a return or the master is shown,
// `sel.t` and `sel.c` still name the hidden track; an action means what is shown (`shownT()`, `shownC()`, `loT()`, `loC()`). This counts
// the uses of `sel.t` and `sel.c` on the lines of web/js/main.js that begin an action, a `click:`, `pick:`, `drop:`, `dbl:`, `drag:`,
// `start:`, `hold:`, `menu:`, `sweep:` or `end:` arrow, and in the keydown handler's body, each counted under the function it stands in,
// and fails when one has more than web/selcheck-baseline.json allows. A line that means the hidden track carries the marker
// `hidden-track: meant`, with the reason after it, and is not counted. The page's self-tests (`window.fdSelfTest`) are left out.
// Its limit: it reads text. A helper called from an action is not followed, and an action's arrow that runs on over further lines is
// counted on its first line only; a use guarded by an earlier return still counts (the baseline holds those of today).
// Run: node web/selcheck.mjs; node web/selcheck.mjs --write writes the baseline anew (after a use is taken out, or with the design
// session's yes for a new one).
import { readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url));
const file = process.argv.find((a) => a.endsWith(".js")) || join(here, "js/main.js"), basePath = join(here, "selcheck-baseline.json");
const lines = readFileSync(file, "utf8").split("\n");
const USE = /\bsel\.[tc]\b/g, MARK = /hidden-track: meant/, ACTION = /\b(click|pick|drop|dbl|drag|start|hold|menu|sweep|end): *(async *)?\(?[\w, {}=]*\)? *=>/;
const TOP = /^(?:async +)?function +(\w+)|^(?:const|let) +(\w+) *=|^(\w+)\.addEventListener\("(\w+)"|^addEventListener\("(\w+)"/;

// the self-tests' block, left out
const t0 = lines.findIndex((l) => /window\.fdSelfTest = \{/.test(l));
let t1 = t0;
if (t0 >= 0) while (t1 < lines.length && !/^\};/.test(lines[t1])) t1++;
// the keydown handler with a body (the one whose line opens a block)
const k0 = lines.findIndex((l) => /^addEventListener\("keydown", \(e\) => \{$/.test(l));
let k1 = k0;
if (k0 >= 0) while (k1 < lines.length && !/^\}\);/.test(lines[k1])) k1++;

const count = {}, where = {};
let fn = "(top)", kd = 0;
lines.forEach((l, i) => {
  if (t0 >= 0 && i >= t0 && i <= t1) return;
  const m = TOP.exec(l);
  if (m) { const ev = m[4] || m[5]; fn = ev ? (m[3] || "window") + ":" + ev + (ev === "keydown" ? "#" + ++kd : "") : m[1] || m[2]; }
  const inKey = k0 >= 0 && i > k0 && i < k1;
  if (!inKey && !ACTION.test(l)) return;
  if (MARK.test(l)) return;
  const n = (l.match(USE) || []).length;
  if (!n) return;
  const key = inKey ? "keydown" : fn;
  count[key] = (count[key] || 0) + n;
  (where[key] = where[key] || []).push(i + 1);
});

if (process.argv.includes("--write")) {
  writeFileSync(basePath, JSON.stringify(Object.fromEntries(Object.entries(count).sort(([a], [b]) => a.localeCompare(b))), null, 1) + "\n");
  console.log("wrote web/selcheck-baseline.json: " + Object.values(count).reduce((a, b) => a + b, 0) + " uses in " + Object.keys(count).length + " places");
  process.exit(0);
}
const base = JSON.parse(readFileSync(basePath, "utf8"));
let failed = 0;
for (const [key, n] of Object.entries(count)) {
  const b = base[key] || 0;
  if (n <= b) continue;
  failed++;
  console.log("FAIL sel.t / sel.c in an action of " + key + ": " + n + " uses, " + b + " allowed; its lines in " + file.replace(/^.*\/web\//, "web/") + ": " + where[key].join(", ")
    + ". While a return is shown they name the hidden track: use shownT() / shownC() (or loT() / loC()), or, if the hidden track is meant, end the line with a comment `hidden-track: meant` and the reason");
}
const total = Object.values(count).reduce((a, b) => a + b, 0), allowed = Object.values(base).reduce((a, b) => a + b, 0);
console.log((failed ? "FAIL " : "ok   ") + "sel.t / sel.c in the page's actions: " + total + " uses, " + allowed + " in the baseline" + (total < allowed ? " (fewer: node web/selcheck.mjs --write lowers it)" : ""));
process.exit(failed ? 1 : 0);
