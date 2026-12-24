// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// What the site (site/) is told about Fever Dream, written from the product itself so the two cannot disagree:
//
//   site/data/devices.json   every device of the engine's catalog (web/fd.wasm: run `make web` first), with the words
//                            the page's Info box has for it and for each of its controls (web/js/help.js)
//   site/data/history.json   the betas: each beta-N tag, its day, its first line and its points
//
//     node tools/site_data.mjs             (after `make web`; run again when devices or their help change)
//     node tools/site_data.mjs --history   (the betas alone, from the tags: what .github/workflows/pages.yml runs)
//
// The install page also asks GitHub for the releases as it opens, so a beta newer than history.json still shows.
import { execFileSync } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { catalogFrom } from "../web/js/devices.js";
import { startEngine } from "../web/js/extdev.js";
import HELP from "../web/js/help.js";

const root = join(dirname(fileURLToPath(import.meta.url)), ".."), out = join(root, "site/data");
mkdirSync(out, { recursive: true });

// ---- the devices (not with --history: only the betas are written then, which needs no build)
if (!process.argv.includes("--history")) {
const wasm = new WebAssembly.Module(readFileSync(join(root, "web/fd.wasm")));
const x = startEngine(wasm).x, mem = () => new Uint8Array(x.memory.buffer);
let text = ""; for (let i = x.w_catalog(); mem()[i]; i++) text += String.fromCharCode(mem()[i]);
const cat = catalogFrom(text);
// a help in the Info box's own shape: line 1 a summary; "# HEADING" a section; "- " a point; else a paragraph
// the site's two faces hold only ASCII: a flat and a sharp sign are written as letters are
const ascii = (s) => String(s || "").replace(/\u266d/g, "b").replace(/\u266f/g, "#").replace(/[\u2018\u2019]/g, "'").replace(/[\u2013\u2014]/g, "-");
function shaped(s) {
  const lines = ascii(s).split("\n"), summary = lines.shift() || "", sections = [];
  let cur = null;
  for (const l of lines) {
    if (l.startsWith("# ")) sections.push(cur = { title: l.slice(2), points: [] });
    else { if (!cur) sections.push(cur = { title: "", points: [] }); cur.points.push(l.startsWith("- ") ? l.slice(2) : l); }
  }
  return { summary, sections };
}
const GROUPS = [
  ["instrument", "INSTRUMENTS", "What a track plays: synths, samplers and the kit."],
  ["pad", "KIT PADS", "What a pad of the Drum Rack holds."],
  ["effect", "EFFECTS", "A track holds a chain of them; the returns and the master take them too."],
  ["midi", "MIDI EFFECTS", "They change the notes before the instrument hears them."],
  ["sequencer", "SEQUENCERS", "What plays a track's clip."],
  ["modulator", "MODULATORS", "They move other devices' controls."],
  ["return", "RETURNS AND MASTER", "The two shared effects and the last stage."],
  ["mix", "MIX", "A track's level, pan and sends."],
];
const pre = { effect: "fx:", instrument: "inst:", pad: "inst:", midi: "mfx:", sequencer: "seq:", modulator: "mod:", return: "ret:" };
const groups = GROUPS.map(([id, title, blurb]) => ({ id, title, blurb, devices: [] })), seen = new Set();
for (const y of cat.types) {
  const g = groups.find((q) => q.id === (y.cat === "strip" ? "mix" : y.cat));
  if (!g || !y.name) continue;
  const tag = y.panel || String(y.name).toLowerCase().replace(/[^a-z0-9]/g, "");
  let key = y.cat === "mix" ? "mix" : y.cat === "strip" ? "strip" : y.name === "DRUM RACK" ? "kit:pads" : (pre[y.cat] || "") + (y.cat === "return" ? String(y.name).toLowerCase() : tag);
  if (y.cat === "modulator" && !HELP.devices[key]) key = "mod:" + ({ random: "modrandom" }[tag] || tag);
  if (seen.has(y.cat + "|" + y.name)) continue;
  seen.add(y.cat + "|" + y.name);
  const controls = [], had = new Set();
  for (const q of y.params || []) {
    if (!q.label || had.has(q.label)) continue;
    had.add(q.label);
    const words = HELP.controls && (HELP.controls[y.name + "/" + (q.name || q.label)] || HELP.controls[y.name + "/" + q.label]);
    controls.push({ label: q.label, text: ascii(words) });
  }
  // its picture, where one was taken from the page (site/img/dev/<group>-<name>.png: a dot a pixel), with its size
  const file = "img/dev/" + g.id + "-" + String(y.name).toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "") + ".png", at = join(root, "site", file);
  let pic = null;
  if (existsSync(at)) { const b = readFileSync(at); pic = { src: file, w: b.readUInt32BE(16), h: b.readUInt32BE(20) }; }
  g.devices.push({ name: y.name, key, ...shaped(HELP.devices[key]), controls, pic });
}
for (const g of groups) g.devices.sort((a, b) => a.name.localeCompare(b.name));
const shown = groups.filter((g) => g.devices.length);
const counts = Object.fromEntries(shown.map((g) => [g.id, g.devices.length]));
writeFileSync(join(out, "devices.json"), JSON.stringify({ counts, groups: shown }, null, 1) + "\n");
console.log("site/data/devices.json: " + shown.map((g) => g.devices.length + " " + g.title.toLowerCase()).join(", ")
  + "; " + shown.reduce((n, g) => n + g.devices.filter((d) => !d.summary).length, 0) + " without words; "
  + shown.reduce((n, g) => n + g.devices.reduce((m, d) => m + d.controls.filter((c) => c.text).length, 0), 0) + " controls with words; "
  + shown.reduce((n, g) => n + g.devices.filter((d) => d.pic).length, 0) + " with a picture");
}

// ---- the betas
const git = (...a) => execFileSync("git", a, { cwd: root, encoding: "utf8" }).trim();
const tags = git("tag", "-l", "beta-*").split("\n").filter((t) => /^beta-\d+$/.test(t)).sort((a, b) => +b.slice(5) - +a.slice(5));
// the first beta GitHub built: from it on, a beta has a file on its release page (.github/workflows/release.yml)
const BUILT = 13;
// a beta's first line, where the tag's own is not one to print
const SAID = { 9: "HARMONOSCOPE keeps whole chords; CHORD's balance redrawn, and struck again when its notes change; fixes", 10: "QUARTET's sound made anew; projects on the Move opened from the page; effect pictures on the Move's page" };
// a first line in its parts: "A, B (c, d), E; F" is A | B (c, d) | E | F
function parts(title) {
  const out = []; let cur = "", deep = 0;
  for (const ch of title) {
    if (ch === "(") deep++; else if (ch === ")") deep = Math.max(0, deep - 1);
    if ((ch === "," || ch === ";") && !deep) { if (cur.trim()) out.push(cur.trim()); cur = ""; } else cur += ch;
  }
  if (cur.trim()) out.push(cur.trim());
  return out;
}
const betas = tags.map((tag) => {
  const n = +tag.slice(5), day = git("log", "-1", "--format=%cs", tag + "^{commit}");
  let subject = git("tag", "-l", "--format=%(contents:subject)", tag), body = git("tag", "-l", "--format=%(contents:body)", tag);
  // a tag that begins with the two lines the release page puts there itself (release.yml): what comes after them is its first line
  if (/^Feverdream [\d.]+, beta \d+/.test(subject)) {
    const paras = body.split(/\n\s*\n/).filter((p) => p.trim() && !/^`?feverdream-module/.test(p.trim()));
    subject = (paras.shift() || "").trim().replace(/\s*\n\s*/g, " "), body = paras.join("\n\n");
  }
  subject = subject.replace(/^(Feverdream [\d.]+ )?beta \d+:?\s*/i, "");
  // a tag that says only its number: its commit's first line stands for it, without its "Beta N:" and its "(docs/...)"
  if (!subject) subject = git("log", "-1", "--format=%s", tag + "^{commit}").replace(/^beta \d+:?\s*/i, "").replace(/\s*\(docs\/[^)]*\)\s*$/, "");
  subject = SAID[n] || subject;
  // its points: the "- " lines, each with the lines that carry it on; a tag with none has only its first line
  const points = [];
  for (const l of body.split("\n")) {
    if (/^(Co-Authored-By:|docs\/)/.test(l)) continue;
    if (l.startsWith("- ")) points.push(l.slice(2).trim());
    else if (/^\s+\S/.test(l) && points.length) points[points.length - 1] += " " + l.trim();
  }
  return { n, tag, day, title: subject, summary: parts(subject), points, download: n >= BUILT };
});
writeFileSync(join(out, "history.json"), JSON.stringify({ repo: "Quixotic7/feverdream", betas }, null, 1) + "\n");
console.log("site/data/history.json: " + betas.length + " betas, " + betas[betas.length - 1].tag + " to " + betas[0].tag);
