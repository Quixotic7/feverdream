// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// node tools/mainline.mjs N: the part of web/js/main/ and the line in it that make the joined web/js/main.js's line N
// (docs/WEB.md), for a console error's line. Reads the parts as they are now: join first if they have changed.
import { readFileSync, readdirSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const dir = join(dirname(fileURLToPath(import.meta.url)), "..", "web", "js", "main");
const n = Number(process.argv[2]);
if (!Number.isInteger(n) || n < 1) { console.error("usage: node tools/mainline.mjs N (a line of web/js/main.js, from 1)"); process.exit(2); }
let at = 0;
for (const [i, f] of readdirSync(dir).filter((f) => /\.js$/.test(f)).sort().entries()) {
  const skip = i ? 3 : 0;      // (every part but the first gives the joined file its lines after its three-line notice: web/build.mjs)
  const text = readFileSync(join(dir, f), "utf8"), count = text.split("\n").length - (text.endsWith("\n") ? 1 : 0) - skip;
  if (n <= at + count) { console.log("web/js/main/" + f + ":" + (n - at + skip)); process.exit(0); }
  at += count;
}
console.error("web/js/main.js has " + at + " lines; there is no line " + n); process.exit(1);
