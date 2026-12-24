// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// What every value of BAD RECEPTION says, from the approved mockup (tests/badrec/values.js), for tools/badrectest.c to set the
// engine's own words against: a line each, "id value|WORD". The values that slide are tried at 998 places, none of them exactly
// between two whole numbers, where the mockup rounds up and C to the even one. Node only: node tests/badrec-words.mjs
import { VALUES } from "./badrec/values.js";
VALUES.forEach((q, id) => {
  if (q.kind === "cont") for (let i = 0; i <= 997; i++) console.log(`${id} ${(i / 997).toFixed(9)}|${q.say(i / 997).replace("-0.0", "0.0")}`);
  else for (let v = q.min; v <= q.max; v++) console.log(`${id} ${v}|${q.say(v)}`);
});
