// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Who changes what in the page (docs/REFACTOR-SPEC.md, phase 3b; docs/M0-AUDIT.md 601). The page's parts, web/js/main/*.js, are one program and can all
// change each other's variables. A variable has one home, the part that declares it; this fails when
//   1. a part changes a variable of another part in more places than web/partcheck-baseline.json allows. Ask its home to: a function there, named for what is asked;
//   2. a name is used that nothing declares and the browser does not give (GIVEN, below);
//   3. while the page loads, outside any function, a part uses a const, a let or a class of a later part, which is not there yet.
//   4. a field is used of `proj`, what the page keeps of the open project (docs/M0-AUDIT.md 603), that freshProj does not make. Its fields are variables to rule 1, each with the home
//      PROJ names below: a new one is put into both.
// The self-tests' part may change anything: it sets the page up on purpose. Its changes are counted, not held.
// Run: node web/partcheck.mjs; --map: every shared variable, its home, who changes it and who reads it; --write: the baseline anew, which only goes
// down; a variable that must go up is named, --write --allow NAME, with the design session's yes.
// It reads with acorn, the parser Emscripten comes with: nothing is installed for it, and nothing of it goes into a build.
// Its limit: a change made inside a variable (`ui.tab = 1`, `clipboard.t = 2`, `list.push(x)`) is not a change of the variable, and is not seen; a function called while
// loading is not followed (rule 3).
import { execFileSync } from "node:child_process";
import { existsSync, readFileSync, readdirSync, writeFileSync } from "node:fs";
import { createRequire } from "node:module";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const here = dirname(fileURLToPath(import.meta.url)), dir = process.env.PARTS || join(here, "js/main"), basePath = process.env.PARTBASE || join(here, "partcheck-baseline.json");
const arg = (k) => process.argv.includes(k), allow = process.argv.filter((a, i) => process.argv[i - 1] === "--allow");
const SELFTEST = /selftest/;
// whose each field of proj is, by the part's number
const PROJ = process.env.PARTPROJ ? JSON.parse(process.env.PARTPROJ) : {
  "01": "ownTo", "03": "recSeen recNews recLand pendingFit missTold fileWaits", "04": "landWaits pendingKit kitTry kitBack kitOff",
  "05": "layWaits doneWaits selArr arrMany selPt selPts itemBox manyGhost arrWait arrCopy arrY arrClip auLast", "16": "padRecAsk", "17": "selNote noteMany noteBox noteCopy rollKey", "19": "arrNew tlRec", "23": "rxPlace" };
// what the browser gives, as far as the page uses it
const GIVEN = new Set(`undefined NaN Infinity globalThis window document location navigator localStorage performance console crypto
  Object Array String Number Boolean Symbol Math JSON Date RegExp Map Set WeakMap WeakSet Promise Error TypeError Proxy Reflect Intl BigInt parseInt parseFloat isNaN isFinite
  ArrayBuffer DataView Uint8Array Int8Array Uint16Array Int16Array Uint32Array Int32Array Float32Array Float64Array Uint8ClampedArray
  setTimeout clearTimeout setInterval clearInterval queueMicrotask requestAnimationFrame cancelAnimationFrame structuredClone
  addEventListener removeEventListener dispatchEvent innerWidth innerHeight devicePixelRatio matchMedia getComputedStyle open close alert confirm prompt print scrollTo
  fetch Request Response Headers URL URLSearchParams Blob File FileReader FormData AbortController AbortSignal WebSocket Worker MessageChannel TextEncoder TextDecoder
  encodeURIComponent decodeURIComponent encodeURI decodeURI btoa atob indexedDB WebAssembly AudioContext webkitAudioContext OfflineAudioContext AudioWorkletNode AudioBuffer MediaStream
  HTMLElement HTMLAnchorElement HTMLCanvasElement HTMLInputElement CanvasRenderingContext2D OffscreenCanvas Image ImageData Path2D DOMRect MutationObserver ResizeObserver
  Event CustomEvent MouseEvent KeyboardEvent PointerEvent TouchEvent WheelEvent DragEvent InputEvent DataTransfer Touch EventTarget`.split(/\s+/));

function parser() {
  const tried = [];
  for (const root of [() => execFileSync("em-config", ["EMSCRIPTEN_ROOT"], { encoding: "utf8", stdio: ["ignore", "pipe", "ignore"] }).trim(), () => process.env.EMSDK && join(process.env.EMSDK, "upstream/emscripten")]) {
    let at = ""; try { at = root() || ""; } catch {}
    if (at) tried.push(at);
    if (at && existsSync(join(at, "node_modules/acorn"))) return createRequire(join(at, "package.json"))("acorn");
  }
  console.error("FAIL partcheck: acorn was not found in Emscripten's node_modules" + (tried.length ? " (" + tried.join(", ") + ")" : ": em-config is not on the path") + ". make web needs Emscripten too");
  process.exit(1);
}
const acorn = parser(), files = readdirSync(dir).filter((f) => f.endsWith(".js")).sort();
const trees = files.map((f) => { try { return acorn.parse(readFileSync(join(dir, f), "utf8"), { ecmaVersion: "latest", sourceType: "module", locations: true }); } catch (e) { console.error("FAIL partcheck: " + f + ": " + e.message); process.exit(1); } });
const isTest = files.map((f) => SELFTEST.test(f)), fails = [];

// ---- the names the parts declare
const top = new Map();                                  // name -> { name, part, line, kind, w: Map part -> lines, r: Map part -> count }
const bound = (p, out = []) => {                        // the names a pattern binds
  if (!p) return out;
  switch (p.type) {
    case "Identifier": out.push(p.name); break;
    case "ObjectPattern": for (const q of p.properties) bound(q.type === "RestElement" ? q.argument : q.value, out); break;
    case "ArrayPattern": for (const q of p.elements) bound(q, out); break;
    case "RestElement": bound(p.argument, out); break;
    case "AssignmentPattern": bound(p.left, out); break;
  }
  return out;
};
trees.forEach((a, part) => { for (const n of a.body) {
  const add = (name, kind) => { if (top.has(name)) fails.push(files[part] + ":" + n.loc.start.line + " " + name + " is declared in " + files[top.get(name).part] + " already"); top.set(name, { name, part, kind, line: n.loc.start.line, w: new Map(), r: new Map() }); };
  if (n.type === "VariableDeclaration") for (const d of n.declarations) bound(d.id).forEach((x) => add(x, n.kind));
  else if (n.type === "FunctionDeclaration" || n.type === "ClassDeclaration") add(n.id.name, n.type === "FunctionDeclaration" ? "function" : "class");
  else if (n.type === "ImportDeclaration") for (const s of n.specifiers) add(s.local.name, "import");
} });

// the fields of proj, as freshProj makes them: variables of the parts PROJ names
const maker = trees.flatMap((a) => a.body).flatMap((n) => (n.type === "VariableDeclaration" ? n.declarations : [])).find((q) => q.id.name === "freshProj");
if (maker) {
  const made = maker.init.body.properties.map((q) => q.key.name), homes = new Map(Object.entries(PROJ).flatMap(([p, l]) => l.split(" ").map((f) => [f, files.findIndex((x) => x.startsWith(p))])));
  for (const f of made) { if (!homes.has(f)) fails.push("proj." + f + " is made by freshProj, and PROJ in web/partcheck.mjs does not say whose it is"); else top.set("proj." + f, { name: "proj." + f, part: homes.get(f), kind: "field", line: maker.loc.start.line, w: new Map(), r: new Map() }); }
  for (const f of homes.keys()) if (!made.includes(f)) fails.push("PROJ in web/partcheck.mjs names " + f + ", and freshProj does not make it");
}
// ---- every use of them, followed through the scopes
let part = 0, depth = 0;                                // depth: inside how many functions
const unknown = new Map();
function use(node, write, sc) {
  const name = node.name;
  for (let s = sc; s; s = s.up) if (s.set.has(name)) return;
  const t = top.get(name);
  if (!t) { if (!GIVEN.has(name) && !unknown.has(name)) { unknown.set(name, 1); fails.push(files[part] + ":" + node.loc.start.line + " " + name + " is " + (write ? "changed" : "used") + ", and nothing declares it"); } return; }
  if (write) (t.w.get(part) || t.w.set(part, []).get(part)).push(node.loc.start.line); else t.r.set(part, (t.r.get(part) || 0) + 1);
  if (!depth && t.part > part && t.kind !== "function") fails.push(files[part] + ":" + node.loc.start.line + " uses " + name + " while the page loads, and " + files[t.part] + ", which declares it, has not run yet");
}
function field(n, write, sc) {                           // proj.x: true if it was that
  if (!maker || n.computed || n.object.type !== "Identifier" || n.object.name !== "proj") return false;
  for (let s = sc; s; s = s.up) if (s.set.has("proj")) return false;
  const t = top.get("proj." + n.property.name), line = n.loc.start.line;
  if (!t) fails.push(files[part] + ":" + line + " proj." + n.property.name + " is " + (write ? "changed" : "used") + ", and freshProj does not make it");
  else if (write) (t.w.get(part) || t.w.set(part, []).get(part)).push(line);
  else t.r.set(part, (t.r.get(part) || 0) + 1);
  return true;
}
const block = (body, set) => { for (const n of body) { if (n.type === "VariableDeclaration" && n.kind !== "var") n.declarations.forEach((d) => bound(d.id).forEach((x) => set.add(x))); else if ((n.type === "FunctionDeclaration" || n.type === "ClassDeclaration") && n.id) set.add(n.id.name); } };
const vars = (n, set) => {                              // var, wherever in the function it stands
  if (!n || typeof n !== "object") return;
  if (Array.isArray(n)) return n.forEach((x) => vars(x, set));
  if (/Function/.test(n.type || "")) return;
  if (n.type === "VariableDeclaration" && n.kind === "var") n.declarations.forEach((d) => bound(d.id).forEach((x) => set.add(x)));
  for (const k in n) if (k !== "loc" && k !== "type") vars(n[k], set);
};
function target(p, sc) {                                // what an assignment changes
  if (!p) return;
  switch (p.type) {
    case "Identifier": use(p, true, sc); break;
    case "MemberExpression": if (!field(p, true, sc)) walk(p, sc); break;
    case "ObjectPattern": for (const q of p.properties) { if (q.type === "RestElement") target(q.argument, sc); else { if (q.computed) walk(q.key, sc); target(q.value, sc); } } break;
    case "ArrayPattern": p.elements.forEach((q) => target(q, sc)); break;
    case "RestElement": target(p.argument, sc); break;
    case "AssignmentPattern": target(p.left, sc); walk(p.right, sc); break;
  }
}
function defaults(p, sc) {                              // what a pattern's defaults and computed keys use
  if (!p) return;
  switch (p.type) {
    case "ObjectPattern": for (const q of p.properties) { if (q.type === "RestElement") continue; if (q.computed) walk(q.key, sc); defaults(q.value, sc); } break;
    case "ArrayPattern": p.elements.forEach((q) => defaults(q, sc)); break;
    case "AssignmentPattern": walk(p.right, sc); defaults(p.left, sc); break;
  }
}
const inner = (up, names = []) => ({ set: new Set(names), up });
function walk(n, sc) {
  if (!n || typeof n !== "object") return;
  if (Array.isArray(n)) return n.forEach((x) => walk(x, sc));
  switch (n.type) {
    case "Identifier": return use(n, false, sc);
    case "ImportDeclaration": case "BreakStatement": case "ContinueStatement": case "MetaProperty": return;
    case "LabeledStatement": return walk(n.body, sc);
    case "VariableDeclaration": return n.declarations.forEach((d) => { defaults(d.id, sc); walk(d.init, sc); });
    case "FunctionDeclaration": case "FunctionExpression": case "ArrowFunctionExpression": {
      const s = inner(sc, n.params.flatMap((p) => bound(p)));
      if (n.type === "FunctionExpression" && n.id) s.set.add(n.id.name);
      if (n.type !== "ArrowFunctionExpression") s.set.add("arguments");
      vars(n.body, s.set); depth++;
      n.params.forEach((p) => defaults(p, s));
      if (n.body.type === "BlockStatement") { block(n.body.body, s.set); walk(n.body.body, s); } else walk(n.body, s);
      depth--; return;
    }
    case "ClassDeclaration": case "ClassExpression":
      walk(n.superClass, sc);
      for (const m of n.body.body) { if (m.type === "StaticBlock") { walk(m.body, sc); continue; } if (m.computed) walk(m.key, sc); if (m.type === "PropertyDefinition" && !m.static) { depth++; walk(m.value, sc); depth--; } else walk(m.value, sc); }
      return;
    case "BlockStatement": { const s = inner(sc); block(n.body, s.set); return walk(n.body, s); }
    case "SwitchStatement": { walk(n.discriminant, sc); const s = inner(sc); n.cases.forEach((c) => block(c.consequent, s.set)); return n.cases.forEach((c) => { walk(c.test, s); walk(c.consequent, s); }); }
    case "ForStatement": { const s = inner(sc); if (n.init && n.init.type === "VariableDeclaration") block([n.init], s.set); walk(n.init, s); walk(n.test, s); walk(n.update, s); return walk(n.body, s); }
    case "ForOfStatement": case "ForInStatement": { const s = inner(sc); if (n.left.type === "VariableDeclaration") { block([n.left], s.set); walk(n.left, s); } else target(n.left, sc); walk(n.right, sc); return walk(n.body, s); }
    case "CatchClause": return walk(n.body, inner(sc, bound(n.param)));
    case "AssignmentExpression": target(n.left, sc); if (n.operator !== "=" && n.left.type === "Identifier") use(n.left, false, sc); return walk(n.right, sc);
    case "UpdateExpression": return target(n.argument, sc);
    case "UnaryExpression": if (n.operator === "typeof" && n.argument.type === "Identifier" && !top.has(n.argument.name)) return; return walk(n.argument, sc);      // (typeof asks whether there is one)
    case "MemberExpression": if (!field(n, false, sc)) walk(n.object, sc); if (n.computed) walk(n.property, sc); return;
    case "Property": if (n.computed) walk(n.key, sc); return walk(n.value, sc);
  }
  for (const k in n) if (k !== "loc" && k !== "type" && n[k] && typeof n[k] === "object") walk(n[k], sc);
}
trees.forEach((a, i) => { part = i; walk(a.body, null); });

// ---- rule 1: the changes from outside, against the baseline
const no = (i) => files[i].slice(0, 2), count = {};     // "seldev" -> { "05": 11, ... }
for (const t of top.values()) { if (t.kind === "import") continue; for (const [p, l] of t.w) if (p !== t.part && !isTest[p]) (count[t.name] = count[t.name] || {})[no(p)] = l.length; }
const sum = (o) => Object.values(o).reduce((a, b) => a + b, 0), nVars = Object.keys(count).length, nPlaces = Object.values(count).reduce((a, o) => a + sum(o), 0);
const base = existsSync(basePath) ? JSON.parse(readFileSync(basePath, "utf8")) : null;
const over = [];
for (const [name, by] of Object.entries(count)) for (const [p, k] of Object.entries(by)) { const may = (base && base[name] && base[name][p]) || 0; if (base && k > may) over.push({ name, p, k, may }); }
if (arg("--write")) {
  const bad = over.filter((o) => !allow.includes(o.name));
  if (bad.length) { for (const o of bad) console.error("FAIL partcheck: " + o.name + " is changed in " + o.k + " places of part " + o.p + ", and " + o.may + " were allowed: the baseline only goes down (--allow " + o.name + ")"); process.exit(1); }
  const keys = Object.keys(count).sort();
  writeFileSync(basePath, "{\n" + keys.map((k) => " " + JSON.stringify(k) + ": " + JSON.stringify(Object.fromEntries(Object.entries(count[k]).sort()))).join(",\n") + "\n}\n");
  console.log("wrote web/partcheck-baseline.json: " + nVars + " variables, " + nPlaces + " places");
} else for (const o of over) {
  const t = top.get(o.name), i = files.findIndex((f) => f.startsWith(o.p));
  fails.push(files[i] + ":" + t.w.get(i).join(",") + " changes " + o.name + ", whose home is " + files[t.part] + ", in " + o.k + (o.k === 1 ? " place" : " places") + "; " + o.may + " allowed. Ask its home to: a function there, named for what is asked");
}

if (arg("--map")) {
  const lets = [...top.values()].filter((t) => t.kind === "let" || t.kind === "var" || t.kind === "field"), out = (t, m) => [...m.keys()].filter((p) => p !== t.part && !isTest[p]), shared = lets.filter((t) => out(t, t.w).length || out(t, t.r).length);
  const tests = lets.filter((t) => !isTest[t.part] && [...t.w.keys()].some((p) => isTest[p]));
  console.log(top.size + " names, " + lets.length + " variables; " + shared.length + " used by another part, " + nVars + " changed by another part, in " + nPlaces + " places; the self-tests change " + tests.length + ", in " + tests.reduce((a, t) => a + [...t.w].reduce((q, [p, l]) => q + (isTest[p] ? l.length : 0), 0), 0) + " places");
  for (const t of shared.sort((a, b) => sum(count[b.name] || {}) - sum(count[a.name] || {}) || (a.name < b.name ? -1 : 1)))
    console.log("  " + t.name.padEnd(16) + " " + files[t.part] + ":" + t.line + "  at home " + (t.w.get(t.part) || []).length + "  changed by " + (out(t, t.w).map((p) => no(p) + ":" + t.w.get(p).length).join(" ") || "nobody else") + "  read by " + out(t, t.r).map(no).join(" "));
}
if (!base && !arg("--write")) fails.push("web/partcheck-baseline.json is not there: --write makes it");
for (const f of fails) console.error("FAIL partcheck: " + f);
if (!fails.length) console.log("ok   the page's parts: " + nVars + " variables are changed from another part, in " + nPlaces + " places, and no more than the baseline allows; every name is declared; nothing is used before its part has run");
process.exit(fails.length ? 1 : 0);
