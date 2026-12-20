// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// What a page does to the projects kept on the Move, checked on the files (docs/M0-AUDIT.md 606): make app-test. It
// starts the app with its disk and its server (tools/apphost.c) and talks to it with the page's own client code. The
// one thing asked all through: whatever a page does, the song that was open is still in its own file.
//     node web/app-test.mjs [bare]     bare: the host without its two hooks, as it was until then: the checks fail
import { spawn } from "node:child_process";
import { existsSync, mkdirSync, readFileSync, readdirSync, rmSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";
import { command } from "./js/cmds.js";
import { applyDelta, fromSnapshot } from "./js/model.js";
import { RemotePort } from "./js/remote.js";

const web = dirname(fileURLToPath(import.meta.url)), PORT = 7743, DATA = join(web, "../build/appdata"), P = join(DATA, "projects"), bare = process.argv[2] === "bare";
let failed = 0;
const ok = (name, pass, detail = "") => { console.log((pass ? "ok   " : "FAIL ") + name + (detail ? "  " + detail : "")); if (!pass) failed++; };
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const until = async (f, ms = 5000) => { const t = Date.now(); while (Date.now() - t < ms) { if (f()) return true; await sleep(15); } return false; };
const utf8 = new TextDecoder();
rmSync(DATA, { recursive: true, force: true }); mkdirSync(DATA, { recursive: true });
const host = spawn(join(web, "../build/sim/fd-apphost"), [DATA, String(PORT), web, "90", ...(bare ? ["bare"] : [])], { stdio: ["ignore", "pipe", "ignore"] });
const gone = new Promise((r) => host.on("exit", r));
await new Promise((r) => host.stdout.once("data", r));
setTimeout(() => { console.log("FAIL the checks hung"); host.kill("SIGKILL"); process.exit(1); }, 100000).unref();

function client() {
  const c = { port: new RemotePort("ws://127.0.0.1:" + PORT + "/ws"), model: null, refused: [], got: [], info: null, order: [] };
  c.port.onmessage = ({ data: d }) => {
    if (d.snapshot) { c.model = fromSnapshot(utf8.decode(d.snapshot)); c.order.push("project"); }
    if (d.delta && c.model && !applyDelta(c.model, JSON.parse(utf8.decode(d.delta)))) c.port.postMessage({ want: "snapshot" });
    if (d.projects) c.info = d.projects;
    if (d.answer && !d.answer.ok) c.refused.push(d.answer.words);
    if (d.project || d.loaded !== undefined) { c.got.push(d); c.order.push(d.project ? "file" : "loaded"); }
  };
  c.send = (f, ...a) => c.sendAs(1, f, ...a);
  c.sendAs = (flags, f, ...a) => { const m = command(f, a, { lock: { c: 0, step: -1 } }); const { t, c: cc, dv, pad, a: ka, b, d, v } = m.k; c.port.postMessage({ name: m.name, k: { t, c: cc, dv, pad, a: ka, b, d, v }, blob: m.blob, flags }); };
  // one thing done to a project, and how it went
  c.proj = async (what, name = "") => { c.info = null; c.port.postMessage({ projList: true }); await until(() => c.info); const s = c.info.seq; c.port.postMessage({ projDo: { what, name } });
    await until(() => { c.port.postMessage({ projList: true }); return c.info.seq !== s && !c.info.busy; }); return c.info; };
  return c;
}
const disk = (name) => { try { const j = JSON.parse(readFileSync(join(P, name, "project.json"), "utf8")); return j; } catch { return null; } };
const holds = (name, bpm, track) => { const j = disk(name); return !!j && j.bpm === bpm && JSON.stringify(j).includes(track); };
const songs = () => readdirSync(P).filter((f) => !f.startsWith(".")).sort().join(" ");
try {
  const A = client();
  await until(() => A.model);
  A.send("w_rename", 1, "SONG606"); A.send("w_bpm", 133);
  A.send("w_sample", 0, 3, Float32Array.from({ length: 22050 }, (_, i) => Math.sin(i * 0.07) * 0.5), "MINE606");
  const kept = await until(() => holds("default", 133, "SONG606") && JSON.stringify(disk("default")).includes("proj:"), 12000);
  ok("a song is in its project's file a few seconds after it was made", kept, "default at " + (disk("default") || {}).bpm);

  { // a page from before: it sends the bare command, which empties what is open; the Move then saved that over the song
    A.refused.length = 0; A.send("w_newempty"); await sleep(400); A.send("w_demo"); await sleep(8000);
    ok("a bare NEW PROJECT or DEMO from a page changes nothing on a host that keeps projects, and says what to do", holds("default", 133, "SONG606") && A.model.bpm === 133 && A.refused.length === 2 && A.refused.every((w) => /^Nothing was changed\. Reload this page/.test(w)),
      "the song's file " + (holds("default", 133, "SONG606") ? "still holds it" : "IS EMPTIED") + "; \"" + (A.refused[0] || "no refusal") + "\"");
  }
  { // FILE > NEW PROJECT and THE DEMO PROJECT, as the page asks for them
    A.send("w_bpm", 134);                                   // (not yet in the file: saved as it is left)
    await until(() => A.model.bpm === 134);
    const n = await A.proj(2); await until(() => A.model.bpm === 120);
    const left = holds("default", 134, "SONG606"), name = n.open;
    A.send("w_bpm", 99); const own = await until(() => (disk(name) || {}).bpm === 99, 12000);
    ok("a new project is one of its own: the song is saved as it was left, and what is done next goes into the new one's file", n.ok === 1 && name === "PROJECT_1" && left && own && holds("default", 134, "SONG606"), songs());
    const d = await A.proj(9); await until(() => A.model.tracks[2].name === "KEYS"); A.send("w_bpm", 98); const dn = await until(() => (disk(d.open) || {}).bpm === 98, 12000);
    ok("and so is the demo", d.ok === 1 && d.open === "DEMO_1" && dn && disk("PROJECT_1").bpm === 99 && holds("default", 134, "SONG606"), songs());
  }
  { // FILE > OPEN A PROJECT FILE
    await A.proj(1, "default"); await until(() => A.model.bpm === 134);
    A.port.postMessage({ save: "file" }); await until(() => A.got.length); const text = A.got[0].project;
    A.send("w_bpm", 90); await until(() => A.model.bpm === 90); A.got.length = 0; A.order.length = 0; A.refused.length = 0;
    A.port.postMessage({ load: text.slice(), name: "My song.json", why: "file" });
    await until(() => A.got.length); A.send("w_bpm", 91);     // (at once, before the project itself has come)
    await until(() => A.model.bpm === 91); await sleep(6000);
    const snd = (n) => { try { return readdirSync(join(P, n, "sounds")).filter((f) => f.includes("MINE606")).length; } catch { return -1; } };
    ok("a project's file is opened as a project of its own, named for it, with the sounds it names; the one that was open keeps its own last change; its page is told first and goes on at once",
      A.got[0].loaded && A.got[0].name === "My song.json" && A.order[0] === "loaded" && holds("MY_SONG", 91, "SONG606") && holds("default", 90, "SONG606") && snd("MY_SONG") === 1 && snd("default") === 1 && !A.refused.length,
      songs() + "; its sounds " + snd("MY_SONG") + "; told in this order: " + A.order.join(", ") + (A.refused.length ? "; REFUSED " + A.refused : ""));
    A.got.length = 0; A.port.postMessage({ load: text.slice(), name: "My song.json", why: "file" }); await until(() => A.got.length && A.model.bpm === 134);
    const two = await A.proj(5); const was = songs(); A.got.length = 0; A.refused.length = 0;
    A.port.postMessage({ load: new TextEncoder().encode("{}"), name: "bad.json", why: "file" }); await until(() => A.got.length); await sleep(300);
    ok("the same file again is another; one that is no project is refused, and leaves nothing behind", two.open === "MY_SONG_1" && A.got[0].loaded === false && songs() === was && !A.refused.length && A.model.bpm === 134, songs() + "; open " + two.open + "; loaded " + A.got[0].loaded + "; " + (A.refused.join() || "no words of its own") + "; at " + A.model.bpm);
  }
  { // the Move's own check puts back what it found, in its place
    A.got.length = 0; A.port.postMessage({ save: "file" }); await until(() => A.got.length); const text = A.got[0].project; A.got.length = 0; const was = songs();
    A.send("w_bpm", 77); A.port.postMessage({ load: text, name: "again", why: "open" }); await until(() => A.got.length); await until(() => A.model.bpm === 134);
    ok("a check that says \"open\" is given the open project's place", A.got[0].loaded && songs() === was && A.model.bpm === 134);
  }
  { // forgotten whole, with a file an earlier version left
    writeFileSync(join(P, "MY_SONG", "project.json.format3"), "{}"); writeFileSync(join(P, "MY_SONG", "project.json.unread1"), "{}");
    A.port.postMessage({ projDo: { what: 4, name: "MY_SONG" } }); const f = await A.proj(132, "MY_SONG");
    ok("a project is forgotten whole, with what an earlier version's file left beside it", f.ok === 1 && !existsSync(join(P, "MY_SONG")), songs());
  }
  ok("and the song that was open is in its own file after all of it", holds("default", 90, "SONG606"));

  // ---- the safety copy (docs/M0-AUDIT.md 607): the song as it was when it was opened, whatever is saved over it after
  const opened = (name) => { try { return JSON.parse(readFileSync(join(P, name, "project.json.opened"), "utf8")); } catch { return null; } };
  const sounds = (n) => { try { return readdirSync(join(P, n, "sounds")).filter((f) => f.includes("MINE606")).length; } catch { return -1; } };
  {
    const o = await A.proj(1, "default"); await until(() => A.model.bpm === 90);
    const first = opened("default");
    A.send("w_bpm", 101); await until(() => (disk("default") || {}).bpm === 101, 12000);
    A.send("w_bpm", 102); await until(() => (disk("default") || {}).bpm === 102, 12000);
    const kept = opened("default");
    ok("opening a project keeps its file as it was, and later saves leave that copy alone", o.ok === 1 && !!first && first.bpm === 90 && !!kept && kept.bpm === 90 && JSON.stringify(kept).includes("SONG606") && disk("default").bpm === 102 && (o.safe || []).includes("default"),
      "the copy at " + (kept || {}).bpm + ", the file at " + (disk("default") || {}).bpm + "; listed as kept: " + JSON.stringify(o.safe));
    ok("a project made new has none until it is opened", !existsSync(join(P, "PROJECT_1", "project.json.opened")) && existsSync(join(P, "PROJECT_1", "project.json")));
    // emptied in place, as the fault of 606 did: a new project in the open one's place, which the Move then saves over its file and over the one before
    A.sendAs(5, "w_newempty");      // (flags 1 and FD_CF_REPLACE: in the open one's place, meant so)
    await until(() => A.model.bpm === 120); A.send("w_bpm", 121); await until(() => (disk("default") || {}).bpm === 121, 12000);
    A.send("w_bpm", 122); await until(() => (disk("default") || {}).bpm === 122, 12000);
    const empt = !JSON.stringify(disk("default") || {}).includes("SONG606");
    ok("emptied and saved twice over, the song is still in its safety copy", empt && (opened("default") || {}).bpm === 90 && JSON.stringify(opened("default")).includes("SONG606"), "the file " + (empt ? "emptied" : "NOT EMPTIED"));
    A.send("w_clean"); await sleep(1500);
    ok("cleaning out unused sounds keeps a sound only the safety copy names", sounds("default") === 1, "its sounds: " + sounds("default"));
    A.got.length = 0;
    const r = await A.proj(11, "default"); await until(() => A.model.bpm === 90);
    A.send("w_bpm", 92); const own = await until(() => (disk("default_SAFE") || {}).bpm === 92, 12000);
    ok("OPEN THE SAFETY COPY brings the song back as a project of its own, with its stored sound; the open one is not replaced", r.ok === 1 && r.what === 11 && r.open === "default_SAFE" && r.msg === "default_SAFE" && own && holds("default_SAFE", 92, "SONG606") && sounds("default_SAFE") === 1 && (disk("default") || {}).bpm === 122,
      songs() + "; open " + r.open + "; " + (r.ok ? "" : "NOT DONE: " + r.msg));
    const one = await A.proj(6), two = await A.proj(6);
    ok("save incremental numbers it, and the one before keeps its file", one.ok === 1 && one.open === "default_SAFE_1" && one.msg === "default_SAFE_1" && two.open === "default_SAFE_2" && holds("default_SAFE", 92, "SONG606") && holds("default_SAFE_1", 92, "SONG606") && holds("default_SAFE_2", 92, "SONG606"), songs());
    const LONG = "ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789WXYZ", sa = await A.proj(7, LONG), inc = await A.proj(6);
    ok("a forty-letter name numbers to its first 36 and _1", sa.open === LONG && inc.ok === 1 && inc.open === LONG.slice(0, 36) + "_1" && !!disk(LONG.slice(0, 36) + "_1"), "open " + inc.open + "; " + (inc.ok ? "" : inc.msg));
    const lo = await A.proj(1, LONG), s1 = await A.proj(11, LONG), s2 = await A.proj(11, LONG);     // a forty-letter name's safety copy: cut to 35, then to 31 numbered, never into _SAFE
    ok("a forty-letter name's safety copy opens as its first 35 and _SAFE, then its first 31 and _SAFE_1", lo.ok === 1 && s1.ok === 1 && s1.open === LONG.slice(0, 35) + "_SAFE" && s2.ok === 1 && s2.open === LONG.slice(0, 31) + "_SAFE_1", s1.open + ", " + s2.open + (s2.ok ? "" : "; " + s2.msg));
    mkdirSync(join(P, "SPOILT"), { recursive: true }); writeFileSync(join(P, "SPOILT", "project.json"), "{\"bpm\":"); const sp = await A.proj(1, "SPOILT");
    ok("a file that would not open is not kept as a safety copy", sp.ok === 0 && !existsSync(join(P, "SPOILT", "project.json.opened")), sp.msg);
    A.port.postMessage({ projDo: { what: 4, name: "default" } }); const f = await A.proj(132, "default");
    ok("a project is forgotten with its safety copy", f.ok === 1 && !existsSync(join(P, "default")), songs());
  }
  { // at the next start, the project open then is kept as it is on the disk then
    const at = A.info.open;
    for (let i = 0; i < 4 && (disk(at) || {}).bpm !== 93; i++) { A.send("w_bpm", 93); await until(() => (disk(at) || {}).bpm === 93, 6000); }     // (until the page has been sent the project just opened, its command is refused: 605)
    host.kill("SIGTERM"); await Promise.race([gone, sleep(4000)]);
    const again = spawn(join(web, "../build/sim/fd-apphost"), [DATA, String(PORT), web, "90", ...(bare ? ["bare"] : [])], { stdio: ["ignore", "pipe", "ignore"] });
    await new Promise((r) => again.stdout.once("data", r)); await sleep(500);
    ok("the project open at the start is kept as it was then", (opened(at) || {}).bpm === 93 && readFileSync(join(P, at, "project.json.opened"), "utf8") === readFileSync(join(P, at, "project.json"), "utf8"), at + " kept at " + (opened(at) || {}).bpm);
    again.kill("SIGTERM"); await sleep(500);
  }
} catch (e) { ok("the checks ran", false, String(e && e.stack)); }
host.kill("SIGTERM"); await Promise.race([gone, sleep(4000)]);
console.log(failed ? failed + " FAILED" : "all passed");
process.exit(failed ? 1 : 0);
