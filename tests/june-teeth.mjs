// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// Has the comparison of JUNE with the JUNE it was (tools/junesame.c, docs/M0-AUDIT.md 814) teeth? The old one (tools/june_old.c) is spoiled in one small place
// at a time, put where the present one stands, and the check that is in `make check` is run on it as it is: it must fail each time. Nothing in the
// project is changed: each spoiled one is made in build/june-teeth. make june-same-teeth [ONLY=words of a name]
import { execFile } from "node:child_process";
import { mkdirSync, readFileSync, writeFileSync } from "node:fs";
import { dirname, join } from "node:path";
import { fileURLToPath } from "node:url";

const root = join(dirname(fileURLToPath(import.meta.url)), "..");
const old = readFileSync(join(root, "tools/june_old.c"), "utf8");
const cc = process.env.CC || "cc", only = process.env.ONLY || "";
const NAMES = ["E_JUNE", "ju_bind", "ju_held", "ju_preset", "ju_preset_n", "ju_preset_name"];

// the next number a float can be after this one
const up = (x) => { const f = new Float32Array([x]), u = new Uint32Array(f.buffer); u[0]++; return f[0].toPrecision(9); };
const bit = (name, text, num) => [`${name}: its last bit`, text, text.replace(num, up(parseFloat(num)))];

const SPOILED = [
  // a coefficient's last bit
  bit("the half-band's third coefficient", "0.609524315f", "0.609524315"),
  bit("the half-band's last coefficient", "0.949742784f", "0.949742784"),
  bit("the filter's level going in", "o *= 0.142f;", "0.142"),
  bit("the resonance", "kres = 4.3f *", "4.3"),
  bit("the sixth voice's envelope", "0.95f, 1.02f }", "1.02"),
  bit("the fourth voice's cutoff", "-0.01f, 0.017f", "0.017"),
  ["the 1.6 Hz high-pass: its last bit", "hpc = expf(-2 * PI * 1.6f / sr2)", "hpc = nextafterf(expf(-2 * PI * 1.6f / sr2), 0)"],
  ["the gain's smoother: its last bit", "vcc = 1.0f - expf(-1.0f / (0.000687f * sr))", "vcc = nextafterf(1.0f - expf(-1.0f / (0.000687f * sr)), 1)"],
  // (where a last bit is rounded away before it is heard: a thousandth)
  ["the third voice's tuning", "2.3f, -1.9f", "2.3f, -1.901f"],
  ["the chorus's slower rate", "0.514f", "0.5141f"],
  bit("I+II's depth", "0.236f }", "0.236"),
  bit("the chorus's dry level", "(1 - 0.863f)", "0.863"),
  bit("the hiss's swish", "1.502e-3f", "1.502e-3"),
  bit("a voice cut short", "v->kill *= 0.993f", "0.993"),
  bit("the gate's own smoother", "v->gatev) * 0.02f", "0.02"),
  bit("the jump's curve", "0.75f * s * s", "0.75"),
  bit("UNISON's level", "0.55f : 1.0f", "0.55"),
  bit("the noise's level", "0.25f * 1.41421356f * SP(JU_NOISE)", "1.41421356"),
  // the order of what is added, and other ways to write the same sum
  ["voices 2 and 3 added in the other order", "        for (k = 0; k < NJV; k++) {\n            ju_voice *const v = &z->v[k];", "        for (int kk = 0; kk < NJV; kk++) {\n            ju_voice *const v = &z->v[k = kk == 1 ? 2 : kk == 2 ? 1 : kk];"],
  ["voices 5 and 6 added in the other order", "        for (k = 0; k < NJV; k++) {\n            ju_voice *const v = &z->v[k];", "        for (int kk = 0; kk < NJV; kk++) {\n            ju_voice *const v = &z->v[k = kk == 4 ? 5 : kk == 5 ? 4 : kk];"],
  ["the ladder's four added in the other order", "(a0 * s0 + a1 * s1 + a2 * s2 + a3 * s3)", "(a3 * s3 + a2 * s2 + a1 * s1 + a0 * s0)"],
  ["the ladder's four added two and two", "(a0 * s0 + a1 * s1 + a2 * s2 + a3 * s3)", "((a0 * s0 + a1 * s1) + (a2 * s2 + a3 * s3))"],
  ["sat multiplied out another way", "return x * (27 + x * x) / (27 + 9 * x * x);", "return x * ((27 + x * x) / (27 + 9 * x * x));"],
  ["a division made a multiplication", "return x * (27 + x * x) / (27 + 9 * x * x);", "return x * (27 + x * x) * (1 / (27 + 9 * x * x));"],
  ["the jump's curve by Horner", "(4 * s - 2 * s * s * s + 0.75f * s * s * s * s)", "(s * (4 - s * s * (2 - 0.75f * s)))"],
  ["the 1.6 Hz high-pass's sum the other way round", "hy0 = hpc * (hy0 + o - hx0)", "hy0 = hpc * (hy0 + (o - hx0))"],
  ["the divisions by the pitch's step made one", "bq((1 - ph) * id2)", "bq((1 - ph) / d2)"],
  ["the pitch glides by another sum", "v->semi += (v->target - v->semi) * glide;", "v->semi = v->semi * (1 - glide) + v->target * glide;"],
  // a step left out
  ["the cutoff's smoother: one frame of sixteen left out", "v->gs += (g - v->gs) * gsc;", "if (i != 15) v->gs += (g - v->gs) * gsc;"],
  ["the control smoother: left out where fewer than sixteen frames are left", "smooth(z->sm, raw, ~0u, sma, steps, 0);", "smooth(z->sm, raw, ~0u, m < SUBN ? 0 : sma, steps, 0);"],
  ["a lock's smoother: one step left out where a voice takes no new lock", "smooth(z->v[k].ls, z->v[k].lv, z->v[k].mask, sma, steps, 0);", "smooth(z->v[k].ls, z->v[k].lv, z->v[k].mask, k == 3 ? sma * 0.9999999f : sma, steps, 0);"],
  ["the width still for a block's last pass", "dpw = (pw - pw0) / (float)m", "dpw = m < SUBN ? 0 : (pw - pw0) / (float)m"],
  // sat's clamp
  ["sat with no clamp at its top", "x < -3 ? -3 : x > 3 ? 3 : x", "x < -3 ? -3 : x"],
  ["sat with no clamp at its bottom", "x < -3 ? -3 : x > 3 ? 3 : x", "x > 3 ? 3 : x"],
  ["sat clamped a hair later", "x < -3 ? -3 : x > 3 ? 3 : x", "x < -3 ? -3 : x > 3.0000005f ? 3.0000005f : x"],
  // the noise
  ["noise drawn once less a pass, where NOISE is off", ": 1e-5f * noise(&rng);", ": i || h ? 1e-5f * noise(&rng) : 0;"],
  ["noise drawn once less a pass, where NOISE is up", "mix_n ? mix_n * noise(&rng) :", "mix_n ? (i || h ? mix_n * noise(&rng) : 0) :"],
  ["the breath of noise left out", ": 1e-5f * noise(&rng);", ": 0 * noise(&rng);"],
  ["the hiss drawn once for its two uses", "c = noise(&z->hrng[s2]);", "c = a;"],
  ["the hiss drawn even where HISS is nothing", "for (s2 = 0; s2 < 2 && hiss > 0; s2++)", "for (s2 = 0; s2 < 2; s2++)"],
  ["a voice's noise begun anew with each note", "if (!v->rng)", "if (!v->rng || !v->on)"],
  // the numbers it asks about
  ["a value arrives a little later", "fabsf(w - to[i]) < 1e-6f", "fabsf(w - to[i]) < 2e-7f"],
  ["the envelope never quite at SUSTAIN", "fabsf(v->env - sus) < 1e-7f ? sus : v->env", "v->env"],
  ["the slide ends sooner", "fabsf(v->target - v->semi) < 0.01f", "fabsf(v->target - v->semi) < 0.02f"],
  ["the pitch's step held at another top", "dt = dt > 0.45f ? 0.45f : dt;", "dt = dt > 0.46f ? 0.46f : dt;"],
  ["the cutoff's top", "fc > 0.85f * sr ? 0.85f * sr", "fc > 0.86f * sr ? 0.86f * sr"],
  ["the cutoff's bottom", "fc = fc < 8 ? 8 :", "fc = fc < 7.9f ? 7.9f :"],
  ["a voice stays on a little longer", "v->vca < 1e-4f &&", "v->vca < 0.9e-4f &&"],
  ["what falls away is cut off sooner", "fabsf(f[k]) < 1e-15f", "fabsf(f[k]) < 1e-7f"],
  ["a voice cut short ends sooner", "v->kill < 1e-3f", "v->kill < 1e-2f"],
  ["silence begins later", "sr * 0.25f", "sr * 0.26f"],
  ["the envelope's top passed and not touched", "if (v->env >= 1)", "if (v->env > 1.0001f)"],
  ["ATTACK through the smoother as well", "(1u << JU_A) | (1u << JU_D)", "(1u << JU_D)"],
  ["a slide with PORTA off takes another time", "coef(60.0f, sr / (float)m)", "coef(61.0f, sr / (float)m)"],
  ["PORTA on a hair sooner", "glide = porta > 0.001f", "glide = porta >= 0.001f"],
  ["a wave begins at half on, not below", "mix_s = SP(JU_SAW) >= 0.5f", "mix_s = SP(JU_SAW) > 0.5f"],
  ["another corner under 44 kHz", "sr > 44000 ? 20000.0f", "sr > 20000 ? 20000.0f"],
  // the seldom ones
  ["a place of 128 rounded down", "* 127.0f + 0.5f)", "* 127.0f)"],
  ["fifteen keys kept in order, not sixteen", "z->nstack == 16", "z->nstack == 15"],
  ["a note's own pressure not heard", "md_hard(lever0, v->ch)", "lever0"],
  ["a note's own bend a stretch late", "md_ch[v->ch].st[1]", "md_ch[v->ch].st[0]"],
  ["a lock given back stays where it was", "z->v[k].lv[i] = raw[i];", "(void)raw;"],
  ["a new lock does not glide from where the value was", "z->v[k].ls[i] = z->sm[i];", "z->v[k].ls[i] = lv[i] == lv[i] ? lv[i] : z->sm[i];"],
  ["the high pass before does not go on from where it was", "z->hp2 = z->q.hp,", "z->hp2 = 0,"],
  ["the high pass before fades with the new one's corner", "z->hp2 += (s0 - z->hp2) * hpb;", "z->hp2 += (s0 - z->hp2) * hpa;"],
  ["the chorus's fade goes over its top", "z->cfade = z->cfade + fst > 1 ? 1 : z->cfade + fst;", "z->cfade = z->cfade >= 1 ? z->cfade : z->cfade + fst;"],
  ["the voice let go first is taken as the latest", "z->frames - z->v[k].freed < z->frames - v->freed", "z->frames - z->v[k].freed > z->frames - v->freed"],
  ["the LFO's DELAY does not begin again", "        z->ldel = 0;", "        ;"],
  ["all off keeps the keys in order", "z->held = 0, z->nstack = 0;", "z->held = 0;"],
  ["UNISON goes back to the key below with the place it had", "z->v[k].ch = md_each_of(z->track - 1, top)", "z->v[k].ch = z->v[k].ch"],
  ["a lock goes by the key and the place alone, not by the note", "md_lk(z->v[k].pitch, z->v[k].ch, z->v[k].hid)", "md_lk(z->v[k].pitch, z->v[k].ch, md_lki)"],
  ["a voice slid to another key keeps its note's number", "v->slid = 1, v->ch = q->chan, v->hid = 0;", "v->slid = 1, v->ch = q->chan;"],
  ["UNISON slid to another key keeps its note's number", "z->v[k].ch = q->chan, z->v[k].hid = 0;", "z->v[k].ch = q->chan;"],
  ["UNISON gone back to a key keeps its note's number", "z->v[k].ch = md_each_of(z->track - 1, top), z->v[k].hid = 0;", "z->v[k].ch = md_each_of(z->track - 1, top);"],
  ["a voice struck again has the number of the note before", "v->ch = q->chan, v->hid = md_nid;", "v->ch = q->chan, v->hid = v->hid ? v->hid : md_nid;"],
  ["what a cutoff's picture shows", "v->cutk = SP(JU_FREQ) + oct", "v->cutk = b[JU_FREQ] + oct"],
  ["one too many voices said to be left", "return voices;\n}\n\nstatic void ju_lock", "return voices + (voices == 5);\n}\n\nstatic void ju_lock"],
  ["it writes one frame too far", "    for (voices = 0, k = 0; k < NJV; k++)\n        voices += z->v[k].on;\n    return voices;", "    l[n] += 0.5f;\n    for (voices = 0, k = 0; k < NJV; k++)\n        voices += z->v[k].on;\n    return voices;"],
  ["it reads a value it has not", "const float sma = ", "const float sma = b[JU_NP] != b[JU_NP] ? 0.1f : raw[JU_NP] != raw[JU_NP] ? 0.2f : "],
  // what a quicker way would be tempted to do
  ["a time's coefficient kept, whatever the rate is now", "ca = coef_n(expmap(JU_A_LO, JU_A_HI, SP(JU_A)) * VENV[k], sr, 1.466f);", "{ static float a0[NJV], c0[NJV]; if (!c0[k] || a0[k] != SP(JU_A)) a0[k] = SP(JU_A), c0[k] = coef_n(expmap(JU_A_LO, JU_A_HI, SP(JU_A)) * VENV[k], sr, 1.466f); ca = c0[k]; }"],
  ["a voice at rest runs with the rest of its four, and its noise moves on", "            if (!v->on)\n                continue;", "            if (!v->on) { noise(&v->rng); continue; }"],
  ["a voice at rest runs with the rest of its four, and its phase moves on", "            if (!v->on)\n                continue;", "            if (!v->on) { v->dts = 0; continue; }"],
  ["2 to the power by another function", "* powf(2.0f, oct)", "* exp2f(oct) * (1 + 1e-7f)"],
  ["the pitch kept while the key and the bend stand still, the LFO forgotten", "dt = dt > 0.45f ? 0.45f : dt;", "{ static float s0[NJV], d0[NJV]; if (s0[k] == v->semi && !(SP(JU_DLFO) > 0 && k == 5)) dt = d0[k]; s0[k] = v->semi, d0[k] = dt; } dt = dt > 0.45f ? 0.45f : dt;"],
  ["the envelope's time kept in the voice, a lock on it forgotten", "cd = coef_n(expmap(JU_A_LO, JU_DR_HI, SP(JU_D))", "cd = coef_n(expmap(JU_A_LO, JU_DR_HI, b[JU_D])"],
  ["the cutoff not worked out again where only the wheel moved", "+ SP(JU_BENDF) * 4 * bend + VCUT[k];", "+ (SP(JU_BENDF) > 0.001f ? SP(JU_BENDF) : 0) * 4 * bend + VCUT[k];"],
];

const run = (cmd, args) => new Promise((done) => execFile(cmd, args, { cwd: root, maxBuffer: 1 << 26 }, (e, out, err) => done({ code: e ? e.code ?? 1 : 0, out: out + err })));
const J = "build/tools/june/", list = SPOILED.filter(([n]) => n.includes(only));
let missed = 0, at = 0;
if (!list.length) {                                     // (none tried is not all caught)
  console.log(`FAIL no spoiled one has "${only}" in its name`);
  process.exit(1);
}
async function one(i) {
  const [name, a, b] = list[i], dir = `build/june-teeth/${i}`;
  if (old.split(a).length !== 2 || a === b) {
    console.log(`FAIL ${name}: the place to spoil is ${a === b ? "not changed" : `there ${old.split(a).length - 1} times`}`), missed++;
    return;
  }
  mkdirSync(join(root, dir), { recursive: true });
  writeFileSync(join(root, dir, "june.c"), old.replace(a, () => b));
  const flags = ["-O2", "-ffp-contract=off", "-std=gnu11", "-w", "-DFD_NO_FS", "-Icore", "-Itools"];
  const c = await run(cc, [...flags, ...NAMES.map((n) => `-D${n}=${n}_new_s`), "-c", "-o", `${dir}/new_s.o`, `${dir}/june.c`]);
  const l = c.code ? c : await run(cc, ["-o", `${dir}/same`, `${J}main.o`, `${J}old_s.o`, `${dir}/new_s.o`, `${J}plain_s.o`, `${J}old_f.o`, `${J}new_f.o`, `${J}plain_f.o`, `${J}engine.o`, "-lm"]);
  if (l.code) {
    console.log(`FAIL ${name}: it could not be built\n${l.out}`), missed++;
    return;
  }
  const r = await run(`${dir}/same`, []), lives = (r.out.match(/^FAIL {2}life \d+ \([^)]*\): new_s/gm) || []).length;
  const eng = /FAIL {2}(in the engine|song)/.test(r.out), first = (r.out.match(/^FAIL {2}.*new_s.*$/m) || [""])[0].replace(/^FAIL {2}/, "").replace(/\. At frame.*/, "").slice(0, 150);
  const caught = r.code !== 0 && first;
  console.log(`${caught ? "ok  " : "FAIL"} ${name}: ${caught ? `caught in ${lives} lives${eng ? " and in the engine" : ""}` : "NOT caught"}${lives && lives < 3 ? `  [${first}]` : ""}`);
  missed += !caught;
}
await Promise.all(Array.from({ length: 4 }, async () => { while (at < list.length) await one(at++); }));
console.log(missed ? `${missed} FAILED` : `all passed: ${list.length} spoiled ones, each caught`);
process.exit(missed ? 1 : 0);
