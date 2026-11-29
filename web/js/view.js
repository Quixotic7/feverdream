// SPDX-License-Identifier: MPL-2.0
// What the page draws a clip, the session and the arrangement from, made out of its own copy of the project
// (js/model.js) instead of asked of the engine thirty times a second. The shapes are the ones the page's drawing code
// has always read (they were the engine's read-back calls: w_steps, w_roll, w_trigs and the rest), so that code did
// not have to change when the page began to hold the project itself.

const NS = 256, CHORD = 8, NLANE = 16, LANE_MAX = 64, DR_PITCH = 1, SM_TUNE = 2;
// a clip nothing has been put in: what the engine's own empty clip holds
const EMPTY = { i: -1, name: "", speed: 5, feel: 0, dir: 0, pages: 1, la: 0, len: 16, notes: [], trigs: [], locks: [] };

export const clipOf = (model, t, c) => model.tracks[t].clips.find((q) => q.i === c) || EMPTY;

// Everything about clip c of track t, and the project's lists. lanePlay: the engine's sixteen lanes of eight bytes,
// of which only each lane's playhead (the fifth byte) is taken; without it no lane is shown as playing.
export function derive(model, t, c, lanePlay) {
  const tr = model.tracks[t], q = clipOf(model, t, c), len = q.len, n = Math.min(len, NS);

  // a step's notes are its first eight, in the order they were put in
  const by = Array.from({ length: n }, () => []);
  for (const nt of q.notes) if (nt[0] < n && by[nt[0]].length < CHORD) by[nt[0]].push(nt);

  const steps = new Uint8Array(4 + n * 4);              // length, speed, then a step: how many notes, the first one's pitch and velocity, its locks
  steps[0] = len & 255; steps[1] = len >> 8; steps[2] = q.speed;
  for (let s = 0; s < n; s++) if (by[s].length) { steps[4 + s * 4] = by[s].length; steps[5 + s * 4] = by[s][0][2]; steps[6 + s * 4] = by[s][0][3]; }
  for (const l of q.locks) if (l[0] < n) steps[7 + l[0] * 4]++;

  const rows = new Uint8Array(256);                     // a kit's lanes: pad by step, the first page, each the velocity there
  if (tr.type === 2)
    for (let s = 0; s < 16 && s < n; s++)
      for (const nt of by[s]) { const r = nt[2] - 36; if (r >= 0 && r < 16 && !rows[r * 16 + s]) rows[r * 16 + s] = nt[3]; }

  const nn = q.notes.length, roll = new Uint8Array(4 + nn * 4);     // every note: step, pitch, velocity, length in steps
  roll[0] = len & 255; roll[1] = len >> 8; roll[2] = nn & 255; roll[3] = nn >> 8;
  q.notes.forEach((nt, i) => { const o = 4 + i * 4, l = Math.floor((nt[4] + 23) / 24); roll[o] = nt[0]; roll[o + 1] = nt[2]; roll[o + 2] = nt[3]; roll[o + 3] = l < 1 ? 1 : l > 255 ? 255 : l; });

  const trigs = new Uint8Array(n * 6);                  // a step's trig: chance, condition, ratchet, function, amount + 128, flags
  for (let s = 0; s < n; s++) { trigs[s * 6] = 100; trigs[s * 6 + 2] = 1; trigs[s * 6 + 4] = 129; }
  for (const g of q.trigs) if (g[0] < n) { const o = g[0] * 6; trigs[o] = g[1]; trigs[o + 1] = g[2]; trigs[o + 2] = g[3]; trigs[o + 3] = g[4]; trigs[o + 4] = (g[5] + 128) & 255; trigs[o + 5] = g[6]; }

  const fl = q.fns || [], nf = fl.length / 3, fns = new Uint8Array(25);       // the live functions: how many, then kind, off, amount (two bytes)
  fns[0] = nf;
  for (let i = 0; i < nf; i++) { const a = fl[i * 3 + 2]; fns[1 + i * 4] = fl[i * 3]; fns[2 + i * 4] = fl[i * 3 + 1]; fns[3 + i * 4] = a & 255; fns[4 + i * 4] = (a >> 8) & 255; }

  const ql = q.lanes || [], lanes = new Uint8Array(NLANE * 8);      // a lane: length, speed and direction as they play, which are its own, its playhead, its pad
  for (let l = 0; l < NLANE; l++) {
    const o = l * 8, ll = ql[l * 3] | 0, ls = ql[l * 3 + 1] | 0, ld = ql[l * 3 + 2] | 0, slot = tr.slots[l];
    lanes[o] = ll || Math.min(len, LANE_MAX);
    lanes[o + 1] = ls ? (ls - 1) & 7 : q.speed & 7;
    lanes[o + 2] = ld ? (ld - 1) % 4 : q.dir;
    lanes[o + 3] = (ll ? 1 : 0) | (ls ? 2 : 0) | (ld ? 4 : 0);
    lanes[o + 4] = lanePlay ? lanePlay[o + 4] : 0;
    lanes[o + 5] = slot.src;
    lanes[o + 6] = slot.src === 1 ? Math.floor(slot.d[DR_PITCH] + 0.5) : 64 + Math.floor((slot.p[SM_TUNE] - 0.5) * 48 + 0.5);
  }

  let total = 8;                                        // every track's arrangement: how many items, then bar, bars (two bytes each) and clip
  for (const k of model.tracks) total += (k.arr.length / 3) * 5;
  const arr = new Uint8Array(total);
  let at = 0;
  for (const k of model.tracks) {
    arr[at++] = k.arr.length / 3;
    for (let i = 0; i < k.arr.length; i += 3) { arr[at++] = k.arr[i] & 255; arr[at++] = k.arr[i] >> 8; arr[at++] = k.arr[i + 1] & 255; arr[at++] = k.arr[i + 1] >> 8; arr[at++] = k.arr[i + 2]; }
  }

  let cnames = "";                                      // the first eight clips' names of each track, then the first eight scenes'
  for (const k of model.tracks) { for (let i = 0; i < 8; i++) cnames += (k.clips.find((x) => x.i === i) || EMPTY).name + "|"; cnames += "\n"; }
  for (let i = 0; i < 8; i++) cnames += model.scenes[i] + "|";
  cnames += "\n";

  return { steps, rows, roll, trigs, fns, lanes, arr, cnames, names: model.tracks.map((k) => k.name + "\n").join(""), at: t * 16 + c };
}

// The numbers the page reads the transport and the tracks from. What moves (the clock, playheads, meters) is the
// engine's telemetry; what is the project's (tempo, key, each track's kind, mix and devices) is written over it from
// the copy, so the page shows a change when it is told of it and not before.
export function state(tele, model) {
  const s = Float32Array.from(tele);
  s[1] = model.bpm; s[7] = model.master; s[10] = model.loopa; s[11] = model.loopn; s[13] = model.root; s[14] = model.scale;
  s[8] = (s[8] & ~4) | (model.metro ? 4 : 0);
  model.tracks.forEach((k, t) => {
    const o = 16 + t * 20;
    let used = 0;
    for (const q of k.clips) if (q.notes.length || q.locks.length) used |= 1 << q.i;
    s[o] = k.type; s[o + 5] = used; s[o + 6] = k.mute; s[o + 7] = k.level; s[o + 8] = k.engine; s[o + 9] = k.preset;
    s[o + 10] = k.ins[0]; s[o + 11] = k.ins[1]; s[o + 12] = k.ins[2]; s[o + 13] = k.ins[3]; s[o + 14] = k.off; s[o + 15] = k.solo;
    s[o + 16] = k.pan; s[o + 17] = k.send1; s[o + 18] = k.send2; s[o + 19] = k.send3;
  });
  return s;
}
