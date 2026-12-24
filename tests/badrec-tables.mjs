// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// BAD RECEPTION's tables in C, from the approved ones (tests/badrec/values.js; docs/M0-AUDIT.md 808):
//
//   node tests/badrec-tables.mjs           writes core/badrec_tab.h
//   node tests/badrec-tables.mjs --check   exits 1 if core/badrec_tab.h is not what this makes
//
// The file it makes is never changed by hand, nor are the approved ones.
import { readFileSync, writeFileSync } from "node:fs";
import * as V from "./badrec/values.js";

const OUT = new URL("../core/badrec_tab.h", import.meta.url), id = (q) => "RX_" + NAME[q.key];
const NAME = { tune: "TUNE", recep: "RECEP", reach: "REACH", lock: "LOCK", drift: "DRIFT", fade: "FADE", pace: "PACE", slip: "SLIP", borrow: "BORROW", how: "HOW", grid: "GRID", pat: "PAT",
  length: "LENGTH", bleed: "BLEED", far: "FAR", hit: "ONHIT", static: "STATIC", pulse: "PULSE", whistle: "WHISTLE", range: "RANGE", glide: "GLIDE", dirt: "DIRT", set: "SET", level: "LEVEL" };
const f = (x) => { const s = String(+(+x).toFixed(6)); return s + (/[.e]/.test(s) ? "f" : ""); }, str = (s) => '"' + s.replace(/\\/g, "\\\\").replace(/"/g, '\\"') + '"', WIDE = 116;
const list = (a, pad = "    ") => { const L = [""]; for (const w of a) { if (L[L.length - 1] && (pad + L[L.length - 1] + w).length > WIDE) L.push(""); L[L.length - 1] += (L[L.length - 1] ? " " : "") + w + ","; } return L.map((s) => pad + s).join("\n"); };
// a value's unit (core/core.h): the words it is said in; the rest are a percentage
const UNIT = { tune: "U_RTUNE", lock: "U_ROFF", drift: "U_ROFF", fade: "U_ROFF", pace: "U_RPACE", slip: "U_RSLIP", borrow: "U_ROFF", bleed: "U_ROFF", far: "U_RFAR", static: "U_ROFF", whistle: "U_ROFF", range: "U_ROCT", glide: "U_ROFF", dirt: "U_ROFF", level: "U_RLEV" };
// HOW starts at NOTES in the engine (docs/M0-AUDIT.md 808): it is the wish, done the way each station allows; the mockup's stations were recordings, which DEAL serves
const def = (q, v) => (q.key === "how" ? 2 : v);
const row = (q) => {
  const pick = q.kind === "pick", u = UNIT[q.key], pct = !pick && !u;
  return `    { ${id(q)}, ${str(q.name)}, ${str(q.label)}, ${pick ? "K_CHOICE" : "K_CONT"}, 0, ${pick ? q.max : pct ? 100 : 1}, ${f(def(q, V.DEF[q.key]))}, 0, ${pick ? "0" : u || "U_PCT"}, ${q.key === "level" ? "PIC_LEVEL" : "PIC_BAR"}, PF_LOCK, ${pick ? "RX_" + NAME[q.key] + "_W" : "0"} },`;
};
const T = `/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BAD RECEPTION's tables: its values, their words, its presets. Made by tests/badrec-tables.mjs from the approved
 * tests/badrec/values.js, and changed nowhere else. A file asks for the part it needs: RX_TAB_VALUES (core/devices.c) or
 * RX_TAB_SOUND (core/badrec.c). */
#ifdef RX_TAB_VALUES
${V.VALUES.filter((q) => q.kind === "pick").map((q) => `static const char *const RX_${NAME[q.key]}_W[] = {\n${list(q.names.map(str))}\n};`).join("\n")}
static const fd_param RX_PAR[RX_NP] = {
${V.VALUES.map(row).join("\n")}
};
static const fd_page RX_PAGE[${V.PAGES.length}] = {
${V.PAGES.map((p, i) => { const q = V.VALUES.filter((v) => v.page === i); return `    { ${str(p)}, ${q.length}, { ${q.map(id).join(", ")} } },`; }).join("\n")}
};
#endif
#ifdef RX_TAB_SOUND
#define RX_NPRE ${V.PRESETS.length}
static const struct { const char *name; int uni; float v[RX_NP]; } RX_PRE[RX_NPRE] = {
${V.PRESETS.map((p) => `    { ${str(p.name)}, ${p.v.uni}, {\n${list(V.VALUES.map((q) => f(def(q, p.v[q.key]))), "        ")} } },`).join("\n")}
};
static const uint8_t RX_MAX[RX_NP] = { ${V.VALUES.map((q) => (q.kind === "pick" ? q.max : 0)).join(", ")} };        /* a choice's last; 0: it slides */
#endif
`;
if (V.VALUES.length !== 24 || V.VALUES.some((q, i) => q.page !== Math.floor(i / 8))) throw new Error("three pages of eight, in order");
if (process.argv[2] === "--check") {
  let was = ""; try { was = readFileSync(OUT, "utf8"); } catch { /* not there */ }
  console.log(was === T ? "ok   BAD RECEPTION's tables are what tests/badrec-tables.mjs makes" : "FAIL core/badrec_tab.h is not what tests/badrec-tables.mjs makes"); process.exit(was === T ? 0 : 1);
}
writeFileSync(OUT, T);
