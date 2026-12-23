// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// BRACKISH's tables in C, from the approved ones (tests/brackish/values.js and throw.js; docs/M0-AUDIT.md 750):
//
//   node tests/brackish-tables.mjs           writes core/brackish_tab.h
//   node tests/brackish-tables.mjs --check   exits 1 if core/brackish_tab.h is not what this makes
//
// The file it makes is never changed by hand, nor are the approved ones.
import { readFileSync, writeFileSync } from "node:fs";
import * as V from "./brackish/values.js";

const OUT = new URL("../core/brackish_tab.h", import.meta.url), SIDE = readFileSync(new URL("./brackish/throw.js", import.meta.url), "utf8");
const dice = JSON.parse(/const TABLE = ("(?:[^"\\]|\\.)*");/.exec(SIDE)[1]), id = (q) => "BK_" + q.key.toUpperCase();
if (dice.length !== 2048) throw new Error("the dice's table is " + dice.length + " letters, not 2048");
const f = (x) => { const s = String(+(+x).toFixed(6)); return s + (/[.e]/.test(s) ? "f" : ""); }, str = (s) => '"' + s.replace(/\\/g, "\\\\").replace(/"/g, '\\"') + '"', WIDE = 116;
const list = (a, pad = "    ") => { const L = [""]; for (const w of a) { if (L[L.length - 1] && (pad + L[L.length - 1] + w).length > WIDE) L.push(""); L[L.length - 1] += (L[L.length - 1] ? " " : "") + w + ","; } return L.map((s) => pad + s).join("\n"); };
// a value's unit (core/core.h): the words it is said in, each a function of values.js; the rest are a percentage or a plain number
const UNIT = { shape: "U_BSHAPE", hard: "U_BHARD", heat: "U_BHEAT", earx: "U_BEAR", tilt: "U_BTILT", ripple: "U_BRIP", octave: "U_BOCT" }, PIC = { octave: "PIC_OCTAVE", level: "PIC_LEVEL", spread: "PIC_PAN" };
const WORDS = { material: "MATERIAL", liquid: "LIQUID", motion: "MOTION", speed: "SPEED", stones: "STONES", rtime: "RTIME", creature: "CREATURE", notes: "NOTES", grid: "GRID", onhit: "ONHIT" };
const speeds = ["1/4X", "1/2X", "1X", "2X", "4X"], words = (q) => (q.key === "speed" ? speeds : q.words);      // SPEED is a choice of five; its length in beats is said where MOTION is known
const row = (q) => {
  const w = WORDS[q.key], kind = w ? "K_CHOICE" : q.kind === "cont" ? "K_CONT" : "K_INT", u = UNIT[q.key], pct = kind === "K_CONT" && !u;
  return `    { ${id(q)}, ${str(q.name)}, ${str(q.label)}, ${kind}, ${q.min}, ${pct ? 100 : q.max}, ${f(q.def)}, 0, ${u || (pct ? "U_PCT" : "0")}, ${PIC[q.key] || "PIC_BAR"}, PF_LOCK, ${w ? "BK_" + w + "_W" : "0"} },`;
};
const T = `/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH's tables: its values, their words, its presets, its dice. Made by tests/brackish-tables.mjs from the approved
 * tests/brackish/values.js and throw.js, and changed nowhere else. A file asks for the part it needs: BK_TAB_VALUES
 * (core/devices.c) or BK_TAB_SOUND (core/brackish.c). */
#ifdef BK_TAB_VALUES
${V.VALUES.filter(words).map((q) => `static const char *const BK_${WORDS[q.key]}_W[] = {\n${list(words(q).map(str))}\n};`).join("\n")}
static const fd_param BK_PAR[BK_NP] = {
${V.VALUES.map(row).join("\n")}
};
static const fd_page BK_PAGE[${V.PAGES.length}] = {
${V.PAGES.map((p, i) => { const q = V.VALUES.filter((v) => v.page === i); return `    { ${str(p)}, ${q.length}, { ${q.map(id).join(", ")} } },`; }).join("\n")}
};
#endif
#ifdef BK_TAB_SOUND
#define BK_NPRE ${V.PRESETS.length}
static const struct { const char *name; float v[BK_NP]; } BK_PRE[BK_NPRE] = {
${V.PRESETS.map((p, i) => { const v = V.preset(i); return `    { ${str(p.name)}, {\n${list(V.VALUES.map((q) => f(v[q.key])), "        ")} } },`; }).join("\n")}
};
static const uint8_t BK_KIND[BK_NP] = { ${V.VALUES.map((q) => (q.kind === "cont" ? 0 : q.kind === "int" ? 1 : 2)).join(", ")} };        /* 0 slides, 1 counts, 2 a choice */
static const int8_t BK_MIN[BK_NP] = { ${V.VALUES.map((q) => q.min).join(", ")} };
static const int8_t BK_MAX[BK_NP] = { ${V.VALUES.map((q) => q.max).join(", ")} };
static const double BK_BEATS[${V.BEATS.length}] = { ${V.BEATS.join(", ")} };                  /* how many beats one movement takes */
static const double BK_SPEEDK[${V.SPEED.length}] = { ${V.SPEED.join(", ")} };                                 /* .. and SPEED's share of them */
static const double BK_GRIDB[${V.GRIDB.length}] = { 0, 1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 1.0 / 2, 1 };
static const double BK_RTIMEB[${V.RTIMEB.length}] = { 1.0 / 8, 1.0 / 6, 1.0 / 4, 1.0 / 3, 1.0 / 2, 1 };
/* the dice: two letters a side, which draw it is and its LEVEL (throw.js, TABLE) */
static const char BK_DICE[] =
${dice.match(/.{1,100}/gs).map((s) => "    " + str(s)).join("\n")};
#endif
`;
// what is written by hand above is what the approved file says
const eq = (a, b) => a.length === b.length && a.every((x, i) => x === b[i]);
if (!eq(V.GRIDB, [0, 1 / 8, 1 / 6, 1 / 4, 1 / 3, 1 / 2, 1]) || !eq(V.RTIMEB, [1 / 8, 1 / 6, 1 / 4, 1 / 3, 1 / 2, 1]) || !eq(V.SPEED, [4, 2, 1, 0.5, 0.25])) throw new Error("the grid's, the ripple's or SPEED's numbers have changed");
if (process.argv[2] === "--check") {
  let was = ""; try { was = readFileSync(OUT, "utf8"); } catch { /* not there */ }
  console.log(was === T ? "ok   BRACKISH's tables are what tests/brackish-tables.mjs makes" : "FAIL core/brackish_tab.h is not what tests/brackish-tables.mjs makes"); process.exit(was === T ? 0 : 1);
}
writeFileSync(OUT, T);
