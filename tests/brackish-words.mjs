// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// What every value of BRACKISH says, from the approved mockup (tests/brackish/values.js), for tools/brackishtest.c to set the
// engine's own words against: a line each, "id value|WORD". The values that slide are tried at 998 places, none of them exactly
// between two whole numbers, where the mockup rounds up and C to the even one. SPEED's words hang on MOTION: "motion speed|WORD"
// after a line of "-". Node only: node tests/brackish-words.mjs
import { VALUES } from "./brackish/values.js";
const out = [], V = VALUES;
for (const q of V) {
  if (q.key === "speed") continue;
  if (q.kind === "cont") for (let i = 0; i <= 997; i++) out.push(`${q.id} ${(i / 997).toFixed(9)}|${q.say(i / 997)}`);
  else for (let v = q.min; v <= q.max; v++) out.push(`${q.id} ${v}|${q.say(v)}`);
}
out.push("-");
const speed = V.find((q) => q.key === "speed");
for (let m = 0; m <= V.find((q) => q.key === "motion").max; m++) for (let v = speed.min; v <= speed.max; v++) out.push(`${m} ${v}|${speed.say(v, { motion: m })}`);
console.log(out.join("\n"));
