// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// web/partcheck.mjs on a page of three small parts, right and then wrong in each way it looks for (docs/M0-AUDIT.md 601). Run: node web/partcheck-test.mjs
import { spawnSync } from "node:child_process";
import { mkdtempSync, rmSync, writeFileSync } from "node:fs";
import { tmpdir } from "node:os";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const tool = join(dirname(fileURLToPath(import.meta.url)), "partcheck.mjs"), dir = mkdtempSync(join(tmpdir(), "fd-parts-")), base = join(dir, "base.json");
let failed = 0;
const ok = (name, pass, detail) => { console.log((pass ? "ok   " : "FAIL ") + name + "  " + detail); if (!pass) failed++; };
const A = `let chosen = "", held = 0;\nconst INK = "#fff";\nfunction choose(v) { chosen = v; }\n`, B = `const look = { chosen: 1 };\nfunction press(chosen) { chosen = 2; choose("x"); return look.chosen + later(); }\nfunction drop() { held = 1; const { a: [q = INK] } = look; for (const held of [1]) look.x = held + q; }\n`;
const C = `function later() { return chosen + held; }\nconst LATE = 3;\n`, T = `const was = held;\nheld = 5; chosen = "t"; held++;\n`;
let homes = {};
const run = (b, args = [], c = C) => { writeFileSync(join(dir, "01-a.js"), A); writeFileSync(join(dir, "02-b.js"), b); writeFileSync(join(dir, "03-c.js"), c); writeFileSync(join(dir, "09-selftest.js"), T);
  const r = spawnSync(process.execPath, [tool, ...args], { env: { ...process.env, PARTS: dir, PARTBASE: base, PARTPROJ: JSON.stringify(homes) }, encoding: "utf8" }); return { code: r.status, says: (r.stdout + r.stderr).trim() }; };
try {
  let r = run(B, ["--write"]); ok("the baseline is written: one variable, one place; a parameter and a loop's own name are not the variable, nor is a field of that name", r.code === 0 && /1 variables, 1 places/.test(r.says), r.says.split("\n")[0]);
  r = run(B); ok("the same parts pass; what the self-tests change is not held against them", r.code === 0, r.says);
  r = run(B + `function again() { held = 2; }\n`); ok("one more change from outside fails, with the part, the lines and the home", r.code === 1 && /02-b\.js:3,4 changes held, whose home is 01-a\.js, in 2 places; 1 allowed/.test(r.says), r.says.split("\n")[0]);
  r = run(B + `const other = () => { [chosen] = ["y"]; };\n`); ok("a change by taking apart, of a variable no one outside changed", r.code === 1 && /changes chosen/.test(r.says), r.says.split("\n")[0]);
  r = run(B + `function again() { held = 2; }\n`, ["--write"]); ok("the baseline does not go up by itself", r.code === 1 && /only goes down/.test(r.says), r.says.split("\n")[0]);
  r = run(B + `function typo() { return chosn; }\n`); ok("a name nothing declares", r.code === 1 && /02-b\.js:4 chosn is used, and nothing declares it/.test(r.says), r.says.split("\n")[0]);
  r = run(B + `function typo2() { heId = 1; return typeof notThere; }\n`); ok("a name changed that nothing declares; typeof may ask", r.code === 1 && /heId is changed/.test(r.says) && !/notThere/.test(r.says), r.says.split("\n")[0]);
  r = run(B + `const early = LATE + 1;\n`); ok("a later part's constant while the page loads", r.code === 1 && /02-b\.js:4 uses LATE while the page loads/.test(r.says), r.says.split("\n")[0]);
  r = run(B + `const fine = () => LATE, soon = later;\n`); ok(".. in a function it is fine, and so is a later part's function", r.code === 0, r.says);
  r = run(B, [], C + `let held = 1;\n`); ok("a name declared twice", r.code === 1 && /held is declared in 01-a\.js already/.test(r.says), r.says.split("\n")[0]);
  const P = C + `const freshProj = () => ({ pick: null, waits: [] });\nlet proj = freshProj();\nfunction gone() { proj = freshProj(); }\nfunction pickIt(v) { proj.pick = v; }\n`; homes = { "03": "pick waits" };
  r = run(B + `function see() { return proj.pick || proj.waits.length; }\nfunction ask() { pickIt(1); }\n`, [], P); ok("what is kept of the open project: read anywhere, changed at home", r.code === 0, r.says);
  r = run(B + `function put() { proj.pick = 1; }\n`, [], P); ok(".. and not from another part", r.code === 1 && /02-b\.js:4 changes proj\.pick, whose home is 03-c\.js/.test(r.says), r.says.split("\n")[0]);
  r = run(B + `function see(proj) { proj.other = 1; return proj.any; }\n`, [], P); ok(".. a parameter of that name is another thing", r.code === 0, r.says);
  r = run(B + `function see() { return proj.pikc; }\n`, [], P); ok(".. a field freshProj does not make", r.code === 1 && /proj\.pikc is used, and freshProj does not make it/.test(r.says), r.says.split("\n")[0]);
  homes = { "03": "pick" }; r = run(B, [], P); ok(".. a field that is nobody's", r.code === 1 && /proj\.waits is made by freshProj, and PROJ/.test(r.says), r.says.split("\n")[0]);
} finally { rmSync(dir, { recursive: true, force: true }); }
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
