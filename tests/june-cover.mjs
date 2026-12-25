// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// How much of core/june.c the comparison with the JUNE it was goes through (tools/junesame.c, docs/M0-AUDIT.md 814): the check that is in `make check`, its lives
// alone, with core/june.c counted line by line and each way out of each question on it. As it is and with its loops one by one (JU_PLAIN). Prints the lines never
// run, and the lines where one answer was never given. make june-same-cover [JUNE_SRC=path]
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), ".."), J = join(root, "build/tools/june"), dir = join(root, "build/june-cover");
const cc = process.env.CC || "cc", gcov = process.env.GCOV || "gcov", args = process.argv.slice(2);
const NAMES = ["E_JUNE", "ju_bind", "ju_held", "ju_preset", "ju_preset_n", "ju_preset_name"];
let bad = 0;
for (const kind of ["new_s", "plain_s"]) {
  const d = join(dir, kind);
  mkdirSync(d, { recursive: true });
  const src = readFileSync(join(J, "src.c"), "utf8");
  if (kind === "plain_s" && !src.includes("JU_PLAIN")) {
    console.log("(it asks nowhere for JU_PLAIN: one by one it is the same text)");
    continue;
  }
  const opt = (o, x) => execFileSync(cc, x, { cwd: o, stdio: ["ignore", "ignore", "inherit"] });
  opt(d, ["-O0", "--coverage", "-ffp-contract=off", "-std=gnu11", "-w", "-DFD_NO_FS", `-I${root}/core`, ...(kind === "plain_s" ? ["-DJU_PLAIN"] : []), ...NAMES.map((n) => `-D${n}=${n}_${kind}`), "-c", "-o", "june.o", join(J, "src.c")]);
  opt(d, ["--coverage", "-o", "same", ...["main", "old_s", "new_s", "plain_s", "old_f", "new_f", "plain_f", "engine"].map((k) => (k === kind ? "june.o" : join(J, `${k}.o`))), "-lm"]);
  const gcda = join(d, "june.gcda");
  if (existsSync(gcda))                                 // counted from nothing each time: what an earlier run left is emptied, not added to
    execFileSync("cp", ["/dev/null", gcda]);
  const out = execFileSync(join(d, "same"), ["--jobs", "1", "--songs", "0", ...args], { encoding: "utf8" });
  process.stdout.write(out);
  const said = execFileSync(gcov, ["-b", "-c", "-o", ".", "june.o"], { cwd: d, encoding: "utf8", stdio: ["ignore", "pipe", "ignore"] });
  const part = said.split(/\n\n/).find((x) => /src\.c'/.test(x)) || said;
  console.log(`${kind}: ${part.split("\n").filter((x) => /executed|Taken/.test(x)).join("; ")}`);
  let line = 0, text = "", lines = [], ways = new Map();
  for (const l of readFileSync(join(d, "src.c.gcov"), "utf8").split("\n")) {
    const m = l.match(/^\s*([^:]+):\s*(\d+):(.*)$/), b = l.match(/^branch\s+(\d+) (never executed|taken (\d+))/);
    if (m) {
      line = +m[2], text = m[3].trim();
      if (/^#+/.test(m[1]))
        lines.push(`  never run   ${line}: ${text}`), bad++;
    } else if (b && (b[2] === "never executed" || b[3] === "0"))
      ways.set(line, [...(ways.get(line)?.w || []), +b[1]].reduce((a, w) => (a.w.push(w), a), { w: [], text }));
  }
  console.log(lines.length ? lines.join("\n") : "  every line that can run has run");
  for (const [n, { w, text: t }] of ways)
    console.log(`  a way not gone ${n} (${w.join(", ")}): ${t.slice(0, 150)}`);
}
process.exit(bad ? 1 : 0);
