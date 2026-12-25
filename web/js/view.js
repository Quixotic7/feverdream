// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// What the page draws a clip, the session and the arrangement from, made out of its own copy of the project
// (js/model.js) instead of asked of the engine thirty times a second. The shapes are the ones the page's drawing code
// has always read (they were the engine's read-back calls: w_steps, w_roll, w_trigs and the rest), so that code did
// not have to change when the page began to hold the project itself.

import { find } from "./devices.js";
import { shapeOf } from "./model.js";

const NC = 16;                                          // a track's session clips, and the scenes (core/core.h: FD_NC)
const NS = 256, CHORD = 8, NLANE = 32, LANE_MAX = 64, DR_PITCH = 1, SM_TUNE = 2, DT_DRUM = 22;
// a clip nothing has been put in: what the engine's own empty clip holds
const EMPTY = { i: -1, name: "", speed: 5, feel: 0, dir: 0, pages: 1, la: 0, len: 16, notes: [], trigs: [], locks: [] };

// (t below 0: a strip's clip, -1 - t the strip: part 37, docs/M0-AUDIT.md 244)
export const clipOf = (model, t, c) => (t < 0 ? ((model.sclips && model.sclips[-1 - t]) || []).find((q) => q.i === c) : model.tracks[t].clips.find((q) => q.i === c)) || EMPTY;

// Everything about clip c of track t, and the project's lists. lanePlay: the engine's thirty-two lanes of eight bytes,
// of which only each lane's playhead (the fifth byte) is taken; without it no lane is shown as playing.
export function derive(model, t, c, lanePlay) {
  // len: how far the clip's steps reach. Its loop is `la` pages and `lo` steps in and `q.len` steps long, and need not be all of it (a
  // page looped alone, as the Move's Loop button does): the loop's end where that is on the clip's last page, else
  // every page it has. With the loop the whole clip, as a clip is made, it is the loop's length
  const tr = model.tracks[t], q = clipOf(model, t, c), lend = (q.la | 0) * 16 + (q.lo | 0) + q.len, pend = (q.pages | 0) * 16, len = Math.min(NS, lend > pend - 16 ? lend : pend), n = Math.min(len, NS);

  // a step's notes are its first eight, in the order they were put in
  const by = Array.from({ length: n }, () => []);
  for (const nt of q.notes) if (nt[0] < n && by[nt[0]].length < CHORD) by[nt[0]].push(nt);

  const steps = new Uint8Array(4 + n * 4);              // length, speed, then a step: how many notes, the first one's pitch and velocity, its locks
  steps[0] = len & 255; steps[1] = len >> 8; steps[2] = q.speed;
  for (let s = 0; s < n; s++) if (by[s].length) { steps[4 + s * 4] = by[s].length; steps[5 + s * 4] = by[s][0][2]; steps[6 + s * 4] = by[s][0][3]; }
  for (const l of q.locks) if (l[0] < n) steps[7 + l[0] * 4]++;
  const ids = new Set(tr.devices.map((d) => d.id)), unres = new Uint8Array(n);     // a step's locks whose device is gone from the track
  for (const l of q.locks) if (l[0] < n && !ids.has(l[1])) unres[l[0]]++;

  const rows = new Uint8Array(512);                     // a kit's lanes: pad by step, the first page, each the velocity there
  if (tr.type === 2)
    for (let s = 0; s < 16 && s < n; s++)
      for (const nt of by[s]) { const r = nt[2] - 36; if (r >= 0 && r < 32 && !rows[r * 16 + s]) rows[r * 16 + s] = nt[3]; }

  const grid = new Uint8Array(tr.type === 2 ? n * 32 : 0);      // .. and every page of them: step by pad (docs/M0-AUDIT.md 51)
  for (let s = 0; s < n && tr.type === 2; s++)
    for (const nt of by[s]) { const r = nt[2] - 36; if (r >= 0 && r < 32 && !grid[s * 32 + r]) grid[s * 32 + r] = nt[3]; }

  const nn = q.notes.length, roll = new Uint8Array(4 + nn * 4);     // every note: step, pitch, velocity, length in steps
  roll[0] = len & 255; roll[1] = len >> 8; roll[2] = nn & 255; roll[3] = nn >> 8;
  q.notes.forEach((nt, i) => { const o = 4 + i * 4, l = Math.floor((nt[4] + 23) / 24); roll[o] = nt[0]; roll[o + 1] = nt[2]; roll[o + 2] = nt[3]; roll[o + 3] = l < 1 ? 1 : l > 255 ? 255 : l; });

  const trigs = new Uint8Array(n * 6);                  // a step's trig: chance, condition, ratchet, function, amount + 128, flags
  for (let s = 0; s < n; s++) { trigs[s * 6] = 100; trigs[s * 6 + 2] = 1; trigs[s * 6 + 4] = 129; }
  for (const g of q.trigs) if (g[0] < n) { const o = g[0] * 6; trigs[o] = g[1]; trigs[o + 1] = g[2]; trigs[o + 2] = g[3]; trigs[o + 3] = g[4]; trigs[o + 4] = (g[5] + 128) & 255; trigs[o + 5] = g[6]; }

  const ghost = new Int16Array(n * 3);                  // a ghost step's own values: velocity, length in parts, offset (0: none)
  for (const g of q.ghosts || []) if (g[0] < n) { const o = g[0] * 3; ghost[o] = g[1]; ghost[o + 1] = g[2]; ghost[o + 2] = g[3]; }

  const fl = q.fns || [], nf = fl.length / 3, fns = new Uint8Array(25);       // the live functions: how many, then kind, off, amount (two bytes)
  fns[0] = nf;
  for (let i = 0; i < nf; i++) { const a = fl[i * 3 + 2]; fns[1 + i * 4] = fl[i * 3]; fns[2 + i * 4] = fl[i * 3 + 1]; fns[3 + i * 4] = a & 255; fns[4 + i * 4] = (a >> 8) & 255; }

  const ql = q.lanes || [], lanes = new Uint8Array(NLANE * 8);      // a lane: length, speed and direction as they play, which are its own, its playhead, its pad
  for (let l = 0; l < NLANE; l++) {
    const o = l * 8, ll = ql[l * 3] | 0, ls = ql[l * 3 + 1] | 0, ld = ql[l * 3 + 2] | 0, pad = find(tr.devices, "pad", l), drum = !!pad && pad.type === DT_DRUM;
    lanes[o] = ll || Math.min(len, LANE_MAX);
    lanes[o + 1] = ls ? (ls - 1) & 7 : q.speed & 7;
    lanes[o + 2] = ld ? (ld - 1) % 4 : q.dir;
    lanes[o + 3] = (ll ? 1 : 0) | (ls ? 2 : 0) | (ld ? 4 : 0);
    lanes[o + 4] = lanePlay && lanePlay.length > o + 7 ? lanePlay[o + 4] : 0;
    lanes[o + 7] = lanePlay && lanePlay.length > o + 7 ? lanePlay[o + 7] : 0;      // how often its pad has been struck: the engine's count, for the rack's lights
    lanes[o + 5] = drum ? 1 : 0;                         // what its pad holds, and the pitch that plays: a drum synth's note, a sample's tuning
    lanes[o + 6] = !pad ? 64 : drum ? Math.floor(pad.p[DR_PITCH] + 0.5) : 64 + Math.floor((pad.p[SM_TUNE] - 0.5) * 48 + 0.5);
  }

  let total = 8;                                        // every track's arrangement, by sixteenths: how many items, then its sixteenth (three bytes), its length (two), its clip, its start in the clip (two), and 1 when the clip is its own
  for (const k of model.tracks) total += ((k.items || []).length / 4) * 9;
  const arr = new Uint8Array(total);
  let at = 0;
  for (const k of model.tracks) {
    const it = k.items || [];
    arr[at++] = it.length / 4;
    for (let i = 0; i < it.length; i += 4) { arr[at++] = it[i] & 255; arr[at++] = it[i] >> 8 & 255; arr[at++] = it[i] >> 16 & 255; arr[at++] = it[i + 1] & 255; arr[at++] = it[i + 1] >> 8; arr[at++] = it[i + 2]; arr[at++] = it[i + 3] & 255; arr[at++] = it[i + 3] >> 8; arr[at++] = it[i + 2] >= 16 ? 1 : 0; }
  }

  let cnames = "";                                      // the session clips' names of each track, then the scenes'
  for (const k of model.tracks) { for (let i = 0; i < NC; i++) cnames += (k.clips.find((x) => x.i === i) || EMPTY).name + "|"; cnames += "\n"; }
  for (let i = 0; i < NC; i++) cnames += model.scenes[i] + "|";
  cnames += "\n";

  return { steps, unres, rows, grid, roll, trigs, ghost, fns, lanes, arr, cnames, names: model.tracks.map((k) => k.name + "\n").join(""), at: t * 128 + c };      // (128 a track: its session clips and its own)
}

// The numbers the page reads the transport and the tracks from. What moves (the clock, playheads, meters) is the
// engine's telemetry; what is the project's (tempo, key, each track's kind, mix and devices) is written over it from
// the copy, so the page shows a change when it is told of it and not before. cat: the catalog (js/devices.js),
// which says what kind of effect or instrument a device's type is.
export function state(tele, model, cat) {
  const s = Float32Array.from(tele);
  s[1] = model.bpm; s[7] = model.master; s[10] = model.loop ? model.loop[0] : (model.loopa | 0) * 16; s[11] = model.loop ? model.loop[1] : (model.loopn | 0) * 16; s[13] = model.root; s[14] = model.scale;
  s[8] = (s[8] & ~(4 | 15 << 8)) | (model.metro ? 4 : 0) | ((model.col | 0) & 15) << 8;
  model.tracks.forEach((k, t) => {
    const o = 16 + t * 20;
    let used = 0;
    for (const q of k.clips) if (q.i < 16 && (q.notes.length || q.locks.length || (q.tum && q.tum.length > 1) || q.au)) used |= 1 << q.i;     // (the session's sixteen: the timeline's own clips go up to 79, where the number no longer holds its low bits, and a bit past 31 comes round to a slot's)
    const L = k.devices, mix = find(L, "mix"), src = find(L, "src"), seq = find(L, "seq"), kind = (d) => d && cat && cat.byType.get(d.type) ? cat.byType.get(d.type).kind : 0;
    let off = (seq && !seq.on ? 1 : 0) | (src && !src.on ? 2 : 0);
    s[o] = k.type; s[o + 5] = used; s[o + 6] = (k.mute ? 1 : 0) | ((s[o + 6] | 0) & ~1);     // (2: armed as well, as the engine gives it: docs/mockups/arm/NOTES.md; 4 and up: a slot being recorded into, docs/M0-AUDIT.md 365)
    s[o + 15] = (s[o + 15] & ~1) | (k.solo ? 1 : 0);     // (its second sixteen missing-sound flags ride above it: left as the engine gave them)
    s[o + 8] = k.type === 0 ? Math.max(0, kind(src)) : 0; s[o + 9] = (src && src.preset) || 0;
    for (let i = 0; i < 4; i++) { const d = find(L, "ins", i); s[o + 10 + i] = kind(d); if (d && !d.on) off |= 4 << i; }
    s[o + 14] = off;
    if (mix) [7, 16, 17, 18].forEach((i, k) => { if (!(s[o + i] >= 0)) s[o + i] = mix.p[k]; });     // level, pan, the sends to return A and return B: the engine gives where a lock or a lane has them (815), -1 where the project's own stand; the last of a track's numbers is the engine's own: which of its sounds are missing
  });
  return s;
}

// Steps cut, copied and pasted in the page (docs/M0-AUDIT.md 164), as the Move's own step clipboard has them
// (core/ctl.c, cb_take and cb_put): a step whole, its notes, its trig values, its own values where it has no note,
// its locks. q: a clip of the model. -> [{ off, notes, trig, ghost, locks }], the first step's off 0
export function stepsTake(q, steps, pad) {
  const ss = [...steps].sort((a, b) => a - b), mine = (l) => !pad || pad.ids.includes(l[1]);
  return ss.map((s) => ({ off: s - ss[0], ...(pad ? { pad: pad.pitch } : {}),
    notes: (q.notes || []).filter((n) => n[0] === s && (!pad || n[2] === pad.pitch)).map((n) => [n[2], n[3], n[4], n[1], ...n.slice(5)]),      // pitch, velocity, length, offset; then, where it has them, its own chance, condition and ratchet, and its shape (809)
    trig: ((q.trigs || []).find((g) => g[0] === s) || [s, 100, 0, 1, 0, 1, 0]).slice(1, 7),       // chance, condition, ratchet, function, amount, flags
    own: pad ? (((q.notes || []).find((n) => n[0] === s && n[2] === pad.pitch && n.length > 7) || []).slice(5, 8)) : [],      // a kit under LANES: the pad's own chance, condition, ratchet where not the step's (docs/mockups/lanes/NOTES.md)
    ghost: pad ? [0, 0, 0] : ((q.ghosts || []).find((g) => g[0] === s) || [s, 0, 0, 0]).slice(1, 4),               // a step with no note: its own velocity, length, offset
    locks: (q.locks || []).filter((l) => l[0] === s && mine(l)).map((l) => [l[1], l[2], l[3]]) }));          // device, parameter, value
}
// A kit (the owner's, docs/M0-AUDIT.md 164): a step is taken, cut and pasted for one pad alone. pad: { pitch, ids }, the
// pad's note and the ids of its own devices (what it holds, its layers, its routing). The pad's note and its own locks
// are the pad's; the step's values (chance, ratchet and the rest) are every pad's on that step, so they come along
// and go only where no other pad has a note there.
const padOthers = (q, s, pitch) => (q.notes || []).some((n) => n[0] === s && n[2] !== pitch);
function padOff(q, t, c, s, pad, out) {                 // the pad's own off a step: all of the step when nobody else is on it
  if (!padOthers(q, s, pad.pitch)) { out.push(["w_stepclear", t, c, s]); return false; }
  if ((q.notes || []).some((n) => n[0] === s && n[2] === pad.pitch)) out.push(["w_notedel", t, c, s, pad.pitch]);
  for (const id of new Set((q.locks || []).filter((l) => l[0] === s && pad.ids.includes(l[1])).map((l) => l[1]))) out.push(["w_lockdel", t, c, s, id, -1]);
  return true;
}
// -> the commands that clear those steps of clip q: whole, or for a kit's pad alone
export function stepsCut(q, t, c, steps, pad) {
  const out = [];
  for (const s of steps) { if (pad) padOff(q, t, c, s, pad, out); else out.push(["w_stepclear", t, c, s]); }
  return out;
}
// -> the commands that put them from step `at` on, each over what was there, as [name, ...arguments]. top: the clip's
// steps; one past them is left. locks: false on another track or strip, whose devices are not the ones the locks name: each
// lock is then carried to the same kind of device there by the engine (w_lockcarry, from `from`, the engine's address of
// where they were copied), or dropped (docs/M0-AUDIT.md 261, 266).
// kit: { pitch, ids, q } on a kit: what was taken for a pad goes onto that pad of clip q; its locks only onto the pad they were taken from
export function stepsPut(cb, t, c, at, top, locks, kit, from = -1, shapes = true) {      // shapes: false for a host from before 809, which does not know them
  const lk = (s, inst, param, v) => (locks ? ["w_lockput", t, c, s, inst, param, v] : ["w_lockcarry", t, c, s, inst, param, v, from]);
  const out = [];
  for (const o of cb) {
    const s = at + o.off, g = o.trig, trig = (always) => [g[0], g[1], g[2], g[3], g[4], g[5] & 1, g[5] >> 1 & 1].forEach((v, f) => { if (always || v !== [100, 0, 1, 0, 1, 0, 0][f]) out.push(["w_trig", t, c, s, f, v]); });
    if (s < 0 || s >= top) continue;
    if (kit && o.pad !== undefined) {
      const others = padOff(kit.q, t, c, s, kit, out);
      for (const [, v, l, m] of o.notes) { out.push(["w_noteput", t, c, s, kit.pitch, v, l]); if (m) out.push(["w_noteedit", t, c, s, kit.pitch, 3, m]); }
      if (!others && o.notes.length) trig(true);
      if (kit.lanes && o.own && o.own.length === 3 && o.notes.length) o.own.forEach((v, f) => out.push(["w_trig", t, c, s, f, v, kit.pitch - 36]));      // its own, onto its note there
      if ((locks || from >= 0) && o.pad === kit.pitch) for (const [inst, param, v] of o.locks) out.push(lk(s, inst, param, v));
      continue;
    }
    out.push(["w_stepclear", t, c, s]);
    const notes = t < 0 && o.notes.length ? [[60, o.notes[0][1], o.notes[0][2], o.notes[0][3]]] : o.notes;     // (a return's or the master's step: one note at its one row, 60, as its tools put it, 278; BETA-18-REVIEW-2 T5, 319)
    if (t < 0 || !shapes) for (const [p, v, l, m] of notes) { out.push(["w_noteput", t, c, s, p, v, l]); if (m) out.push(["w_noteedit", t, c, s, p, 3, m]); }
    else if (notes.length) out.push(["w_notegroup", t, c, 4, 0, notes.map(([p, v, l, m, ...own]) => [s, m, p, v, Math.max(1, l), ...(own.length > 2 ? [100 - own[0], own[1], own[2] - 1] : [0, 0, 0]), ...shapeOf([0, 0, 0, 0, 0, 0, 0, 0, ...own.slice(3)])])]);      // (a track's, each whole, with its own shape: 809)
    trig(o.notes.length > 0);       // (after the notes: the first of them gave the step the track's own. A step with no note: only what is not a new step's)
    if (!o.notes.length) [[0, o.ghost[0]], [1, o.ghost[1]], [3, o.ghost[2]]].forEach(([f, v]) => { if (v) out.push(["w_noteedit", t, c, s, -1, f, v]); });
    if (locks || from >= 0) for (const [inst, param, v] of o.locks) out.push(lk(s, inst, param, v));
  }
  return out;
}
