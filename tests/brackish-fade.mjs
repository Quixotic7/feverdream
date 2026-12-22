/* SPDX-License-Identifier: MPL-2.0 */
/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
 * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */
/* BRACKISH's approved sound with the one change made to it since (docs/M0-AUDIT.md 754): a cracked tank lent to another
 * note lets go of its cracked part softly, where the approved one ends it in a step, a click. The approved file is not
 * touched: it is read, these four places in it are put otherwise, and the engine's rules are laid over it as over the
 * approved one (ref.mjs, refOf). Only the cases named in FADED are compared with this one. */
import { readFileSync } from "node:fs";
import { refOf } from "./brackish/ref.mjs";

export const FADED = ["dice-926", "dice-595", "dice-419"];

const at = (f) => new URL("./brackish/" + f, import.meta.url);
let src = readFileSync(at("tank.js"), "utf8");
const put = (was, is) => { if (src.split(was).length !== 2) throw new Error("tank.js has not one of: " + was); src = src.replace(was, () => is); };
// what CRACK made of it: where it is, and how far it went in its last frame
put("O[i] = O[i] * (1 - m) + m * z1; }", "O[i] = O[i] * (1 - m) + m * z1; if (i >= TICK - 2) cl[side + 2] = i === TICK - 2 ? z1 : z1 - cl[side + 2]; }");
// lent: the part that was not cracked goes as before, as much as there was of it; the cracked part goes on from its place, at its speed, for one tick
put("retune(T, note) {", "retune(T, note) { const mix = T.cl ? Math.min(1, 4 * T.ck) : 0; if (T.pg && mix > 0) for (let j = 0; j < 2; j++) this.fades.push({ re: T.cl[j + 2] / Math.sin(0.31), im: T.cl[j], c: Math.cos(0.31), s: Math.sin(0.31), gl: mix * T.pg[2 * j], gr: mix * T.pg[2 * j + 1], n: 1, of: 1 }); T.cl = null;");
put("const e = T.eg[RK[j]]; this.fades.push(", "const e = T.eg[RK[j]] * (1 - mix); this.fades.push(");
put("const g = (f.n - i / TICK) / FADE;", "const g = (f.n - i / TICK) / (f.of || FADE);");
src = src.replace(/from "\.\/(\w+\.js)"/g, (_, f) => `from "${at(f).href}"`);

const { Brackish } = await import("data:text/javascript;base64," + Buffer.from(src).toString("base64"));
export const FadedRef = refOf(Brackish);
