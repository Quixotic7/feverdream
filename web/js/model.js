// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// A client's copy of the project (docs/M0-AUDIT.md 5.1). It starts as the project file's own text, parsed, and is
// kept up to date by the engine's deltas (core/store.c, st_delta_text): each names the pieces that changed and gives
// each whole. The copy is never edited here: a client changes the project by sending a command and waiting to be told.

// the whole project, from its file's text
export const fromSnapshot = (text) => JSON.parse(text);

// One delta into the copy. Returns false when the engine said "all": the copy is stale and the caller must take the
// whole project again. Otherwise true, with model.rev set to the revision the copy now stands at.
// the project's head keys that core/store.c (write_head) writes only while they hold something: a strip's clips and its chosen
// clip, a strip's macros and mappings, the returns' mix away from unity, the project's colour
const HEAD_IF_SET = ["sclips", "ssel", "smm", "strips", "col", "stl", "tsec"];      // (tsec: TIME in seconds, 1 or not there, 720; stl: the strips' timelines, written while any holds something: 515)
// a strip's timeline as the head's "stl" has it (core/store.c write_tl), and whether all three are as a new project's (the head then has none)
const STL_NEW = (s) => ({ items: [], alanes: [], alfold: 0, apts: [], s });
const stlBlank = (L) => !L.items.length && !L.alanes.length && !L.alfold && !L.ah && !L.apts.length;
// a timeline's pieces a delta's "arrs" entry carries (core/store.c write_pts): its items, its lanes, whether they are folded, their points (516)
const TL_KEYS = ["items", "alanes", "alfold", "apts"];
const tlTake = (L, a) => { for (const k of TL_KEYS) L[k] = a[k]; if (a.ah) L.ah = a.ah; else delete L.ah; };      // (ah: its row's height, written while it is not small: 550)
export function applyDelta(model, d) {
  if (d.all) return false;
  if (d.project) for (const k of Object.keys(d.project)) model[k] = d.project[k];         // the project's own values; its tracks are not among them
  if (d.project) for (const k of HEAD_IF_SET) if (!(k in d.project)) delete model[k];     // (written only while set: gone from the head, they are none, review 10; BETA-18-REVIEW B10, 299)
  for (const tr of d.tracks || []) {                    // a track comes without its clips: they stay as they are
    const { t, ...rest } = tr;
    model.tracks[t] = { ...rest, clips: model.tracks[t].clips };
  }
  for (const a of d.arrs || []) {                       // a timeline: its items, its lanes and their points (516)
    if (a.t >= 8) {                                     // a strip's (t 8 return A, 9 return B, 10 the master): model.stl[t - 8], the head's "stl" (515)
      const stl = model.stl || [STL_NEW(0), STL_NEW(1), STL_NEW(2)], L = stl[a.t - 8];
      tlTake(L, a);
      if (stl.every(stlBlank)) delete model.stl; else model.stl = stl;
      continue;
    }
    const T = model.tracks[a.t];
    tlTake(T, a);
  }
  for (const q of d.clips || []) {                      // a clip whole, or gone; a track's clips are kept in the order of their places
    const list = model.tracks[q.t].clips, at = list.findIndex((c) => c.i === q.clip.i);
    if (q.clip.gone) { if (at >= 0) list.splice(at, 1); }
    else if (at >= 0) list[at] = q.clip;
    else { const after = list.findIndex((c) => c.i > q.clip.i); list.splice(after < 0 ? list.length : after, 0, q.clip); }
  }
  model.rev = d.rev;
  return true;
}

// A note's shape (docs/M0-AUDIT.md 809), read from the note as the file has it: [step, offset, pitch, velocity, length], then its own chance, condition and
// ratchet where they are not its step's, then, on a shaped note alone, the eight values in this order: START and END in semitones, IN, OUT and both
// pressures in per cent, CURVE -100 to 100, TO NEXT 0 or 1. The numbers NOTE_SHAPE's d goes by. A plain note's where it has none; a new array each time
export const SHAPE = { START: 0, IN: 1, OUT: 2, END: 3, NEXT: 4, CURVE: 5, PRESS0: 6, PRESS1: 7 }, SHAPE_PLAIN = [0, 25, 40, 0, 0, 0, 0, 0];
const eight = (v) => SHAPE_PLAIN.map((x, i) => (v && Number.isFinite(v[i]) ? v[i] : x));
export const shaped = (n) => n.length > 8;
export const shapeOf = (n) => eight(shaped(n) ? n.slice(8, 16) : null);
export const defShapeOf = (track) => eight(track.defshape);      // .. and a track's shape for new notes, which it has only where that is not a plain one
// What a shape does on the track the page shows, from the message of what moves (`sh`: worklet.js, remote.js; core/view.c, w_shapehere). The engine's own answers, never worked out here:
// has: 0 nothing (a kit, an audio track), 1 its pressure alone, 2 bend and pressure; why: why TO NEXT strikes on the track, a place in the third line of `trignames`, "WORD:said" (0: it
// carries on); press: what hears pressure, 0 nothing can, 1 the instrument by itself, 2 a mapping, 3 nothing is mapped to it
export const shapeHere = (msg) => { const [has = 0, why = 0, press = 0] = (msg && msg.sh) || []; return { has, why, press }; };
export const TOO_FAR = 6;                                        // .. and for one note, from its pitch to the one it goes to (core/shape.c, m_way_why)
export const noteWhy = (here, from, to) => here.why || (Math.abs(to - from) > 48 ? TOO_FAR : 0);

// the same thing written the same way whatever order its keys were made in: for comparing two copies
export function canon(v) {
  if (Array.isArray(v)) return "[" + v.map(canon).join(",") + "]";
  if (v && typeof v === "object") return "{" + Object.keys(v).filter((k) => k !== "rev").sort().map((k) => JSON.stringify(k) + ":" + canon(v[k])).join(",") + "}";
  return JSON.stringify(v);
}
