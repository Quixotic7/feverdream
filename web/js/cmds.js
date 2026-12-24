// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The page's calls as commands (core/cmd.def, core/cmd.h). The page still says send("w_toggle", t, c, step, pitch);
// this turns that into the one record the engine takes, whoever carries it: the audio thread in this browser now, a
// socket to the Move later. The web checks (web/test.mjs) send through the same table.
//
// A record's places: track t, clip c, device dv, kit pad, three whole numbers a, b, d and one number v. A place that
// names nothing holds -1. A few commands also carry a blob of bytes: a name, a project's text, a sound.

const F = (t = -1, c = -1, a = 0, b = 0, d = 0, v = 0, more) => ({ t, c, dv: -1, pad: -1, a, b, d, v, ...more });
const ascii = (s, cap) => { const n = Math.min(s.length, cap), u = new Uint8Array(n); for (let i = 0; i < n; i++) u[i] = s.charCodeAt(i) & 127; return u; };
// a note's shape as NOTE_GROUP a 4 takes it, nine bytes (core/shape.c m_sh_bytes, 809). v: its eight values, as js/model.js shapeOf gives them; none: a plain note's
const shapeBytes = (v) => { const [a = 0, i = 25, o = 40, b = 0, n = 0, c = 0, p = 0, q = 0] = v || [], s = Math.round(a * 10), e = Math.round(b * 10); return [s & 255, s >> 8 & 255, i | (n ? 128 : 0), o, e & 255, e >> 8 & 255, c & 255, p, q]; };
const DV_SEQ = 1, DV_SOUND = 2, DV_MIX = 3, LOCKABLE = new Set([2, 4, 5, 10, 11, 12, 18, 19, 20, 21]);   // the sound, the four effects, a kit pad's routing (how its layers share a hit) and the four MIDI effects: what a step can lock
let X = null;                                           // what the sender knows, while a call is being turned into a record

// name the page uses: [the command, how its arguments fill the record]. x is what the page knows that the engine
// must not be left to remember: the step chosen for locking (x.lock: { t, c, step }, t the lane owner whose step it is; 306), the chosen clip (x.sel), and
// which device a place on a track means now (x.inst(t, dv): its instance id, from the page's copy of the project).
export const CALLS = {
  w_play: ["PLAY", (on) => F(-1, -1, on)],
  w_launch: ["LAUNCH", (t, c) => F(t, c)],
  w_clipsel: ["LAUNCH", (t, c) => F(t, c, 4)],      // the chosen clip, nothing launched: every client and the Move follow it
  w_scene: ["SCENE", (c) => F(-1, -1, c)],
  w_press: ["LAUNCH", (t, c, up = 0) => F(t, c, up ? 16 : 8)],      // a press (or with up, the release) of a clip's button: its MODE says what it does (docs/mockups/session/NOTES.md 2)
  w_fill: ["FILL", (on) => F(-1, -1, on ? 1 : 0)],     // FILL held: the steps whose condition is FILL play, NOT FILL's do not
  w_launchat: ["LAUNCH_AT", (a) => F(-1, -1, a)],      // the project's LAUNCH AT: 0 at once, 1 the next beat, 2 the next bar
  w_cliplaunch: ["CLIP_LAUNCH", (t, c, what, v) => F(t, c, what, v)],      // a clip's MODE (0), LAUNCH AT (1), FOLLOW (2) or AFTER (3)
  w_sceneop: ["SCENE_OP", (k, op) => F(-1, -1, k, op)],      // scene k's row: 0 copied, 1 pasted over, 2 an empty row put under it, 3 deleted
  w_stopall: ["STOP_ALL", () => F()],
  w_pad: ["PAD", (t, pitch, vel, at = 0) => F(t, -1, pitch, vel, at)],       // at: STRUM, where a clicked string is picked, 1..100 (0: its PLACE)
  w_rec: ["RECORD", (on) => F(-1, -1, on)],            // 1 on, 0 off, 2 off at the coming bar line (docs/M0-AUDIT.md 365)
  w_recclip: ["REC_CLIP", (t, c) => F(t, c)],           // a new clip recorded into empty slot c of track t (docs/PAGE-CLIPS-SPEC.md 3)
  w_arrmode: ["ARR_MODE", (on) => F(-1, -1, on)],
  w_arrseek: ["ARR_SEEK", (bar) => F(-1, -1, bar)],
  w_arrrec: ["ARR_REC", (on) => F(-1, -1, on)],
  w_bpm: ["TEMPO", (v) => F(-1, -1, 0, 0, 0, v)],
  w_bpmtap: ["TEMPO", (v) => F(-1, -1, 0, 1, 0, v)],     // a run of TAPs' first tempo: kept for undo first; the run's later taps are plain w_bpm, so the run is one step (DEVICES-PLAN.md 9.17 #13)
  w_master: ["MASTER", (v) => F(-1, -1, 0, 0, 0, v)],
  w_key: ["KEY", (root, scale) => F(-1, -1, root, scale)],
  w_metro: ["METRONOME", (on) => F(-1, -1, on)],
  w_fm1: ["HOST_SET", (on) => F(-1, -1, 4, on ? 1 : 0)],     // the FM-1 control surface on the Move: 1 it looks for one on Wi-Fi, 0 it opens nothing for it
  w_speech: ["SPEECH", (mode) => F(-1, -1, mode)],      // what a host with a voice says: 0 nothing, 1 everything, 2 only while its wheel is touched
  w_arrloop: ["ARR_LOOP", (a, n) => F(-1, -1, a, n)],
  w_scenename: ["SCENE_NAME", (c, name) => F(-1, -1, c, 0, 0, 0, { blob: ascii(name, 11) })],
  w_new: ["PROJECT_NEW", () => F()],                   // the starter tracks
  w_newempty: ["PROJECT_NEW", () => F(-1, -1, 1)],    // every track empty: a device is added where one is wanted (what FILE > NEW PROJECT makes)
  w_demo: ["PROJECT_DEMO", () => F()],
  w_load: ["PROJECT_LOAD", (bytes) => F(-1, -1, 0, 0, 0, 0, { blob: bytes })],
  w_undo: ["UNDO", (redo) => F(-1, -1, redo)],
  w_kittryback: ["UNDO", (t) => F(t, -1, 0, 1)],          // the kit tried on track t taken off, if it is still the newest step (docs/M0-AUDIT.md 133)
  w_mark: ["UNDO_MARK", (t, c) => F(t, c)],
  w_rename: ["TRACK_NAME", (t, name) => F(t, -1, 0, 0, 0, 0, { blob: ascii(name, 11) })],
  w_devname: ["DEVICE_NAME", (t, name) => F(t, -1, 0, 0, 0, 0, name ? { blob: ascii(name, 11) } : {})],      // what the track's instrument holds, by a name of its own
  w_mute: ["TRACK_MUTE", (t, on) => F(t, -1, on, X && X.arm === false ? -2 : 0)],     // (-2: knob moves are not written, so it puts no point on the timeline)
  // a track's lanes on the timeline, the mixer's moves: what 0 a point of parameter id put at `pos` sixteenths, 1 that point taken out, 2 the whole lane (id -1: every lane)
  w_arrlane: ["ARR_LANE", (t, what, id, pos = 0, v = 0, lane = -1) => F(t, -1, what, id, pos, v, { pad: lane })],     // lane: a lane by its number (516); -1, the mixer's value id
  w_solo: ["TRACK_SOLO", (t, on) => F(t, -1, on)],
  w_arm: ["TRACK_ARM", (t, on) => F(t, -1, on)],       // armed as well, besides the chosen track (docs/mockups/arm/NOTES.md)
  w_padsel: ["PAD_SELECT", (t, pad) => F(t, -1, pad)],
  // a kit pad's layers (docs/M0-AUDIT.md 82). what: 0 one more, empty; 1 layer `layer` taken away; 2 it is the one shown;
  // 3..8 its level, the low and high ends of its velocity range, its chance, its mute, its solo, set to v; 9 heard alone, struck as hard as v
  w_preview: ["PREVIEW", (data) => data ? F(-1, -1, 1, 0, 0, 0, { blob: new Uint8Array(data.buffer, data.byteOffset, data.byteLength).slice() }) : F(-1, -1, 0)],     // a sound heard once through the engine's master: one channel of floats at 44100; nothing: stop
  w_layer: ["LAYER", (t, pad, what, layer = 0, v = 0) => F(t, -1, pad, what, layer, v)],
  w_padclear: ["PAD_CLEAR", (t, pad) => F(t, -1, pad)],          // a kit's pads moved about, as a Drum Rack's are: emptied, swapped (or moved, onto an empty one), copied
  w_padswap: ["PAD_SWAP", (t, a, b) => F(t, -1, a, b)],
  w_padmute: ["PAD_MUTE", (t, pad, on) => F(t, -1, pad, on)],      // a kit's pad silenced, or heard alone
  w_padsolo: ["PAD_SOLO", (t, pad, on) => F(t, -1, pad, on)],
  w_padcopy: ["PAD_COPY", (t, from, to) => F(t, -1, from, to)],
  w_padstack: ["PAD_STACK", (t, from, to) => F(t, -1, from, to)],      // everything pad `from` holds, copied onto pad `to` as further layers
  // the pad struck once and written down as one sound: how 0 by itself, 1 through every effect; 3 lets one under way go.
  // opt: how hard it is struck (1 to 127; 0 is 100), 256 more for two channels, 512 more to put it on the first empty pad. tail: with every effect, how many
  // seconds are kept after the pad's own sound ends; under 0, until it is silent
  w_sedit: ["SAMPLE_EDIT", (t, slot, what) => F(t, -1, slot, what)],
  w_aslice: ["AUDIO_SLICE", (t, c, to, pad, i, n) => F(t, c, to, pad, n * 256 + i)],     // slice i of n of an audio clip's stretch onto pad `pad` of the kit on track `to` (docs/M0-AUDIT.md 122)
  w_aedit: ["SAMPLE_EDIT", (t, c, what) => F(t, c, 0, what)],     // an audio clip's sound made anew: what 0 trimmed to the stretch the clip plays, 1 made as loud as can be (docs/M0-AUDIT.md 121)     // a place's sound made anew from itself: what 0 trimmed to its start and end, 1 made as loud as can be
  w_padbake: ["PAD_BAKE", (t, pad, how = 0, opt = 0, tail = -1) => F(t, -1, pad, how, opt, tail)],
  w_tracksel: ["TRACK_CHOOSE", (t) => F(-1, -1, t)],     // the chosen track, and a track's chosen device: every client and the Move follow them
  w_devsel: ["DEVICE_CHOOSE", (t, code) => F(t, -1, code)],
  // a value of a device, which is named by its instance id when the sender knows it. With a step chosen for
  // locking, a value of the sound or of an effect that can be locked becomes a lock on that step; a clip's own
  // values (the sequencer's speed, feel, length, direction) name the clip they mean
  w_set: ["PARAM_SET", (t, dv, id, v) => {
    const x = X, L = x && x.lock, own = !!L && (L.t !== undefined ? L.t === t : dv !== DV_MIX || (!!x.sel && x.sel.t === t));     // (the lock context names its owner, the lane owner: a step chosen on a return locks only the return's values, BETA-18-REVIEW-2 R3, docs/M0-AUDIT.md 306)
    const lock = own && L.step >= 0 && (LOCKABLE.has(dv) || dv === DV_MIX) ? L : null;     // (the mixer too, of the track whose step is chosen: its level, pan and sends)
    const c = lock ? lock.c : (dv === DV_SEQ || (dv === 2 && x && x.au && x.au(t))) && x && x.sel && x.sel.t === t ? x.sel.c : -1;      // (LOOP's values are the audio clip's shown: 574)
    return F(t, c, id, lock ? lock.step : x && x.arm === false ? -2 : -1, x && x.inst ? x.inst(t, dv) | 0 : 0, v, { dv, lock: !!lock });      // -2: knob moves are not written (the top bar's third record button is off), so Record does not lock it on the playing step
  }],
  // a lock off the chosen step: one (parameter id of device inst), or with id -1 every lock on the step
  w_unlock: ["PARAM_UNLOCK", (t, id, inst = 0) => X && X.lock && X.lock.step >= 0 && (X.lock.t === undefined || X.lock.t === t) ? F(t, X.lock.c, id, X.lock.step, inst) : null],     // (the owner's own only: 306)
  // a lock put on a step named outright, or taken off it, on the device named by its id: the lanes of locks draw and
  // are drawn on (docs/mockups/32-seq-automation.png). It is the lock a chosen step and a turned knob make
  w_lockdel: ["PARAM_UNLOCK", (t, c, step, inst, id = -1) => F(t, c, id, step, inst)],      // a lock off a step that need not be the chosen one. id -1: every lock that device has there
  w_lockput: ["PARAM_SET", (t, c, step, inst, id, v) => F(t, c, id, step, inst, v, { dv: DV_SOUND, lock: true })],
  // a lock pasted from another track or strip (`from`: the engine's address, a track or 8 + s): onto the same kind of device here, or dropped (docs/M0-AUDIT.md 261, 266)
  w_lockcarry: ["LOCK_CARRY", (t, c, step, inst, id, v, from) => F(t, c, id, step, inst, v, { pad: from })],
  w_lockdel: ["PARAM_UNLOCK", (t, c, step, inst, id) => F(t, c, id, step, inst)],
  w_lanemode: ["LANE_MODE", (t, c, inst, id, mode) => F(t, c, id, mode, inst)],     // how that value's locks play in the clip: 0 TRIG, 1 STEP, 2 HOLD, 3 GLIDE
  w_lockrecend: ["LOCK_REC_END", () => F()],             // the hand has let go of what it turned while Record was on (docs/M0-AUDIT.md 110)
  w_trackcopy: ["TRACK_COPY", (to, from) => F(to, -1, from)],     // track `to` becomes a copy of track `from`
  w_engine: ["ENGINE", (t, engine, preset) => F(t, -1, engine, preset)],
  w_insert: ["INSERT_SET", (t, slot, kind) => F(t, -1, slot, kind)],
  w_insadd: ["INSERT_ADD", (t, at, kind) => F(t, -1, at, kind)],
  w_insmove: ["INSERT_MOVE", (t, from, to) => F(t, -1, from, to)],
  w_power: ["DEVICE_POWER", (t, which, on) => F(t, -1, which, on)],
  w_seqtype: ["SEQ_TYPE", (t, type) => F(t, -1, type)],
  w_tracktype: ["TRACK_TYPE", (t, type, eng = 0) => F(t, -1, type, eng)],        // eng, for a synth: one more than its instrument
  w_clean: ["SOUNDS_CLEAN", () => F()],
  // the last bars (1, 2, 4 or 8) of what the engine played, onto a place of track t; and the project's colour, 0 (none) to 15
  w_grab: ["GRAB", (t, slot, bars) => F(t, -1, slot, bars)],
  w_trackcol: ["TRACK_COLOUR", (t, col) => F(t, -1, col)],      // track t's colour, 0 to 7 in the Move's order; -1 its default, its number's
  w_projcol: ["PROJECT_COLOUR", (col) => F(-1, -1, col)],
  w_audiolay: ["AUDIO_LAY", (t, c, at, place, join = 0) => F(t, c, at, place, join ? 1 : 0)],     // join: one step of undo with the track made an audio track just before the sound, too (724, 732)
       // the sound in a place into clip c, or (c -1) on the timeline from sixteenth at (565)
  w_audioclip: ["AUDIO_CLIP", (t, c, part, slot, v) => F(t, c, part, slot, 0, v)],
  w_audiotrim: ["AUDIO_CLIP", (t, c, as, ae, len) => F(t, c, 3, Math.round(ae * 16777216), len, as)],      // the stretch from as to ae of the sound (past 1: silence), len steps long, at once (590)
  // a preset into track t: a synth's makes it the track's instrument; an effect's goes into the effect at place at, or with at -1 is added
  w_presetload: ["PRESET_LOAD", (t, at, text, chain = false, convert = false) => F(t, -1, at, (chain ? 1 : 0) | (convert ? 2 : 0), 0, 0, { blob: new TextEncoder().encode(text) })],      // convert: a rack makes the track a synth track first (7.4)      // chain: a synth's chain, its effects too (docs/M0-AUDIT.md 139)
  // a kit into kit track t: its pads, their routing and its effects
  w_kitload: ["KIT_LOAD", (t, text, chain = false, convert = false, effects = false) => F(t, -1, 0, (chain ? 1 : 0) | (convert ? 2 : 0) | (effects ? 4 : 0), 0, 0, { blob: new TextEncoder().encode(text) })],      // effects: an effects rack, on a track or a return (281)      // convert: a rack makes the track a kit track first (7.4)      // chain: with its effects (docs/M0-AUDIT.md 138)
  // a recording into clip c of audio track t: op 1 begin (from: 0 the input, 1 its left, 2 its right, 3 the engine's own mix; late: how many frames late the input arrives), 0 end, 2 drop
  w_audiorec: ["AUDIO_REC", (t, c, op, from = 0, late = 0) => F(t, c, op, from, late)],
  w_padrec: ["AUDIO_REC", (t, pad, from = 0, late = 0) => F(t, 0, 1, from, late, 0, { pad })],       // begun into a kit's pad (docs/M0-AUDIT.md 128): from 0..3 the input, its sides, the mix; 5 + n track n
  w_padsrc: ["PAD_SOURCE", (t, pad, src, preset) => F(t, -1, pad, src, preset)],
  w_builtin: ["PAD_BUILTIN", (t, slot, which) => F(t, -1, slot, which)],
  // a sound into a pad: 24 bytes of name, then its frames as 32-bit floats; of two channels (ch 2), the left's frames and then the right's
  // rate: the frames' own rate, where they were kept at it (a table for WAVES); 0: the engine's
  w_sample: ["PAD_SAMPLE", (t, slot, data, name, ch = 1, rate = 0) => {
    const blob = new Uint8Array(24 + data.byteLength);
    blob.set(ascii(name || "", 23));
    blob.set(new Uint8Array(data.buffer, data.byteOffset, data.byteLength), 24);
    return F(t, -1, slot, Math.round(rate) || 0, ch === 2 ? 2 : 0, 0, { blob });
  }],
  w_toggle: ["NOTE_TOGGLE", (t, c, step, pitch) => F(t, c, step, pitch)],
  // a step heard once, as it would play, and nothing changed: the page's Step Preview, as a step held on the Move. note: on a kit, that note of the step alone
  w_audition: ["AUDITION", (t, c, step, note = 0) => F(t, c, step, note)],
  w_note: ["NOTE_SET", (t, c, step, pitch, vel, len) => F(t, c, step, pitch, vel, len)],
  w_trig: ["TRIG_SET", (t, c, step, field, v, pad = -1) => F(t, c, step, field, v, 0, { pad })],      // pad: a kit under LANES, that pad's own chance, condition or ratchet (else the chosen pad's)
  w_stepclear: ["STEP_CLEAR", (t, c, step) => F(t, c, step)],      // a step emptied: its notes, its locks, its values
  w_stepunset: ["STEP_UNSET", (t, c, step, field, pitch = -1) => F(t, c, step, field, pitch)],     // one value of a step back to the track's own. field: 0 chance .. 6 mute, as TRIG_SET; 7 velocity, 8 length, 9 offset (pitch: of that note alone)
  w_cliplen: ["CLIP_LEN", (t, c, len) => F(t, c, len)],
  // where the clip loops: from page `la`, `len` steps long; pages: how many pages the clip has (-1: as it is)
  w_clipspan: ["CLIP_SPAN", (t, c, la, len, pages = -1) => F(t, c, la, len, pages)],
  w_cliploop: ["CLIP_LOOP", (t, c, a, len) => F(t, c, a, len)],      // the loop from step a, len steps long; the pages grow to its end (beta 19, 541)
  w_clipop: ["CLIP_OP", (t, c, op, b = 0) => F(t, c, op, b)],      // (op 5: b the empty slot the loop goes into, 542)
  w_clipname: ["CLIP_NAME", (t, c, name) => F(t, c, 0, 0, 0, 0, { blob: ascii(name, 11) })],
  w_clipcopy: ["CLIP_COPY", (t0, c0, t1, c1) => F(t0, c0, t1, c1)],
  w_cliphold: ["CLIP_HOLD", (t, c) => F(t, c)],          // clip c of track t held as it is now, outside the project (docs/M0-AUDIT.md 366)
  w_clipput: ["CLIP_PUT", (t, c) => F(t, c)],            // the clip held, into slot c of track t
  w_clipmove: ["CLIP_MOVE", (t0, c0, t1, c1) => F(t0, c0, t1, c1)],     // clip c0 of track t0 moved into slot c1 of track t1: one step of undo (369)
  w_lane: ["LANE_SET", (t, c, lane, field, v) => F(t, c, lane, field, v)],
  w_padfile: ["PAD_FILE", (t, pad, path) => F(t, -1, pad, 0, 0, 0, { blob: new TextEncoder().encode(path) })],     // a file on the engine's own host, by its path there
  w_noteput: ["NOTE_PUT", (t, c, step, pitch, vel, len) => F(t, c, step, pitch, vel, len)],      // len in parts of a step, 24 a step; 0: the track's own
  w_noteedit: ["NOTE_EDIT", (t, c, step, pitch, which, v) => F(t, c, step, pitch, which, v)],     // which: 0 velocity, 1 length in parts, 2 pitch, 3 offset, 4 start in parts
  w_notemove: ["NOTE_MOVE", (t, c, step, pitch, pos, to) => F(t, c, step, pitch, pos, to)],      // pos in parts of a step from the clip's start; to: its pitch
  w_notedel: ["NOTE_DEL", (t, c, step, pitch) => F(t, c, step, pitch)],     // notes out: step -1 every step, pitch -1 every pitch
  w_fn: ["FN", (t, c, op, i, v) => F(t, c, op, i, v)],
  // what TUMBLE plays of a clip: op 0 drop a note of that pitch in, 1 take one out, 2 take all out, 3 its seed
  w_tumble: ["TUMBLE", (t, c, op, pitch, seed) => F(t, c, op, pitch, seed)],
  // a step tool over a clip: 0 euclid, 1 rotate, 2 shift, 3 reverse, 4 invert, 5 density; pitch -1 is every note
  w_tool: ["STEP_TOOL", (t, c, tool, pitch, amt, page = 0) => F(t, c, tool, pitch, amt, page)],     // page: 0 the clip's loop; 1 and up: that page alone
  w_bake: ["BAKE", (t, c, bars, fx = 0) => F(t, c, bars, fx)],      // fx 1: what leaves its MIDI effects that are switched on, which are then switched off (docs/mockups/midifx/NOTES.md 1)       // what the track's sequencer plays of the clip over that many bars, as plain steps
  // what a return holds: bus 0 is A, 1 is B; kind 0 the delay, 1 the reverb, 2 the chorus
  w_return: ["RETURN_SET", (bus, kind) => F(-1, -1, bus, kind)],
  // the strips, return A (0), return B (1) and the master (2) (docs/mockups/move-screen 34, 36; docs/M0-AUDIT.md 237).
  // Their effects: op 0 kind put in at the end, 1 the effect at place p taken out, 2 the one at p moved to place v, 3 switched on (v 1) or off, 4 a return muted (v 1), 5 the one at p swapped for kind v in its place
  w_stripfx: ["STRIP_FX", (s, op, p = 0, v = 0) => F(-1, -1, s, op, p, v)],
  // their clips: op 0 clip c launched (v: LAT_*, -1 the project's), 1 stopped, 2 chosen; of the chosen: 3 its length c steps, 4 its speed, 5 its first page,
  // 6 its direction, 7 its locks cleared, 8 step c's locks cleared, 9 its loop doubled, 10 copied to clip c, 11 named (name), 12 clip c deleted
  w_sclip: ["SCLIP", (s, op, c = 0, v = -1, name = "") => F(-1, -1, s, op, c, v, name ? { blob: new TextEncoder().encode(name) } : {})],
  // a lock on step `step` of the strip's chosen clip: dv its device (16 + s a return's first place, 40 + 4 s + place its others, 52 + s its MIX), id the value
  w_slock: ["SLOCK", (s, step, dv, id, v) => F(-1, -1, s, step, id, v, { dv })],
  // a step of the strip's chosen clip, as a track's (part 37): op 0 on (v 1), off (0) or the other (-1); 1 its LENGTH, 2 its NUDGE, 3 CHANCE, 4 CONDITION,
  // 5 FUNCTION, 6 its amount; 7 a SEQ tool on the clip, step = the tool + 16 x the page (0 its loop), v its amount
  w_sstep: ["SSTEP", (s, step, op, v = 0) => F(-1, -1, s, step, op, v)],
  w_sunlock: ["SLOCK", (s, step, dv, id = -1) => F(-1, -1, s, step, id, 0, { dv, pad: 1 })],
  // a route from one port to another, made or taken away. A track's ports: 4 * track + 0 notes in, 1 notes out, 2 sound in, 3 sound out; 32 the master
  // Three more ports lie outside the engine: 35 notes out as MIDI (n: the channel), 36 notes in (n: the channel listened for, 0 all), 37 sound in (n: 0 both sides, 1 left, 2 right)
  w_audiofrom: ["AUDIO_FROM", (t, from, mon) => F(t, -1, from, mon)],
  // a track's MIDI effects (docs/DEVICES-PLAN.md 1.1): what 0 the one at place `at` becomes kind (0 takes it out); 1 a new one
  // of kind at place `at` (-1 the end); 2 the one at `at` moves to place `kind`; 3 switched on (kind 1) or off; 4 a MONITOR forgets
  w_mfx: ["MIDI_FX", (t, what, at, kind = 0) => F(t, -1, what, at, kind)],
  w_mod: ["MOD", (t, what, at, kind = 0) => F(t, -1, what, at, kind)],                  // a track's modulators (DEVICES-PLAN.md 1.2): what as MOD's a
  // a MIDI effect's number i beside its values (DEVICES-PLAN.md 1.1.2): the ARP's patterns, CHORD's CUSTOM. dv 18 to 21: its place
  w_mblob: ["DEV_BLOB", (t, dv, i, v) => F(t, -1, i, v, 0, 0, { dv })],
  // ZONES' zones (DEVICES-PLAN.md 4), as ZONE's a: 0 zone b's number d to v; 1 a new zone with the sound named by path over keys b to d;
  // 2 zone b out; 3 group b's setting d to v; 4 zone b copied; 5 zone b chosen; 6 a MULTI opened as ZONES
  w_qtseq: ["QT_SEQ", (t, what) => F(t, -1, what)],      // QUARTET's REC keys: 1 REST, 2 TIE, 3 RATCHET (DEVICES-PLAN.md 9.12)
  w_zone: ["ZONE", (t, what, b = 0, d = 0, v = 0, path = "") => F(t, -1, what, b, d, v, path ? { blob: new TextEncoder().encode(path) } : {})],
  w_route: ["ROUTE", (from, to, on, n = 0) => F(-1, -1, from, to, on, n)],
  // a note from outside (a MIDI keyboard): its first byte, its pitch and velocity; t the chosen track, or -1
  w_midiin: ["MIDI_IN", (t, st, pitch, vel, src = "") => F(t, -1, st, pitch, vel, 0, src ? { blob: ascii(src, 23) } : {})],     // src: the device it came from, by name
  w_mididev: ["MIDI_DEV", (t, which, name) => F(t, -1, which, 0, 0, 0, name ? { blob: ascii(name, 23) } : {})],      // which 0: MIDI From's source, 1: MIDI To's device; no name: all of them, or every output
  w_midictl: ["MIDI_CTL", (ch) => F(-1, -1, ch)],         // the control channel, 1..16
  // what the hand does to a track, moved from the page: src 1 the pitch wheel (a half: at rest), 2 the mod wheel, 3 pressure
  w_elcut: ["EL_CUT", (t, i, v, how = 0) => F(t, -1, i, how, 0, v)],      // how 1: a new line at v, one more slice; 2: line i taken out      // an ELASTICAT's slice line i put at v along the loop; v 0: back where the count puts it; i -1: all of them
  w_instact: ["INST_ACT", (t, act, b = -1) => F(t, -1, act, b)],         // a BRACKISH or a BAD RECEPTION changed as a whole: act 1 NUDGE (b its seed), 2 DICE (b its side, or its universe), 3 UNDO, 4 KEEP (a radio's on kept pad b), 5 RECALL (a radio's kept pad b); b under 0: the engine picks
  w_expr: ["EXPR", (t, src, v, ms = 0) => F(t, -1, src, ms, 0, v)],      // ms: the pitch wheel's: 0 it goes to v as a keyboard's does, -1 it is let go and springs back (794)
  // A mapping (docs/M0-AUDIT.md 80): value param of the device inst, in layer 0 random, 1 expression, 2 a kit's macro, from source src.
  // what: 0 how far (v; made if it was not there, and none at all takes it away), 1 a macro's MIN, 2 its MAX, 3 on (v 1) or off, 4 take it away, 5 a random source both ways (v 1) or one
  w_map: ["MAP", (t, inst, param, layer, src, what, v = 0) => F(t, -1, param, layer + 16 * src + 1024 * what, inst, v)],
  w_macro: ["MACRO", (t, i, v) => F(t, -1, i, 0, 0, v)],                 // a kit's macro turned
  w_macron: ["MACRO", (t, n) => F(t, -1, 0, 1, n)],                      // how many macros the kit has: even, 2 to 16
  w_macname: ["MACRO", (t, i, name) => F(t, -1, i, 2, 0, 0, name ? { blob: ascii(name, 12) } : {})],
  w_macclear: ["MACRO", (t, i) => F(t, -1, i, 3)],                       // CLEAR: the macro lets go of all it holds
  w_setinst: ["PARAM_SET", (t, inst, id, v) => F(t, -1, id, -1, inst, v)],     // a value of a device named by its id alone, wherever it sits
  w_arrput: ["ARR_PUT", (t, bar, len, clip) => F(t, -1, bar, len, clip)],
  w_arrlay: ["ARR_LAY", (t, at, len, clip, off = 0, from = -1) => F(t, -1, at, len, clip, off, { pad: from })],     // from: another track's clip, laid here as an own copy     // the timeline by sixteenths (docs/mockups/arranger/NOTES.md): an item, off sixteenths into its clip
  w_arredit: ["ARR_EDIT", (t, at, op, d, to = -1) => F(t, -1, at, op, d, 0, { pad: to })],     // (op 8: moved to track or strip to, from sixteenth d, 515)     // the item over sixteenth at: 0 moved to d, 1 d long, 2 its left edge to d, 3 split at d, 4 duplicated, 5 deleted
  // several items at once (584): op 0 moved, 1 copied, 2 taken out, 3 held, 4 what is held laid; by b sixteenths (4: from sixteenth b), d rows; 5 split at sixteenth d (608); list: [track or strip, a sixteenth each covers]
  w_arrgroup: ["ARR_GROUP", (op, b = 0, d = 0, list = []) => {
    const blob = new Uint8Array(list.length * 5), v = new DataView(blob.buffer);
    list.forEach(([t, at], i) => { blob[i * 5] = t; v.setUint32(i * 5 + 1, at, true); });
    return F(-1, -1, op, b, d, 0, list.length ? { blob } : {});
  }],
  // the arranger's own (720): bars cut (1: the loop's) or added (0), at sixteenth at for len sixteenths, or with no len as long as the loop, at its start
  w_arrbars: ["ARR_BARS", (cut, at = 0, len = 0) => F(-1, -1, cut ? 1 : 0, at, len)],
  w_arrpaste: ["ARR_GROUP", (at, rows = 0, all = false) => F(-1, -1, 6, at, rows, all ? 1 : 0)],     // what is held (w_arrgroup 3) laid, its first at sixteenth at, rows from where it was, with room made for it: on its rows, or on every one (all)
  w_rectl: ["REC_TL", (t) => F(t, -1)],                 // notes recorded onto track t's timeline where it is empty (616); how it goes is S.rtl
  w_arrnew: ["ARR_NEW", (t, at, len) => F(t, -1, at, len)],     // a new empty clip of track or strip t's timeline, laid from sixteenth at for len (613)
  // a ramp in lane number lane of track or strip t (612): from value from at sixteenth at (null: what the lane holds there) to value end at sixteenth to, bent by bend (-100 late .. 100 early). One gesture is one step of undo
  w_arrramp: ["ARR_RAMP", (t, lane, at, to, from, end, bend = 0) => F(t, -1, at, bend, to, end, { pad: lane, ...(from === null || from === undefined ? {} : { blob: new Uint8Array(new Float32Array([from]).buffer) }) })],
  w_timeshow: ["TIME_SHOW", (on) => F(-1, -1, on ? 1 : 0)],     // places in the song read in minutes and seconds (1) or bars and beats (0): the project's (610)
  // several notes at once (585): op 0 moved, 1 copied, 2 taken out, by b parts of a step: list [step, pitch, to pitch]; op 3 put in whole: list [step, nudge, pitch, velocity, length, and a kit's three];
  // op 4 as 3, with each note's shape (809): the eight values of shapeOf (js/model.js) after those eight, as the file has them
  w_notegroup: ["NOTE_GROUP", (t, c, op, b, list) => F(t, c, op, b, 0, 0, { blob: op === 3 || op === 4 ? Uint8Array.from(list.flatMap((n) => [n[0], n[1] & 255, n[2], n[3], n[4] & 255, n[4] >> 8, n[5] | 0, n[6] | 0, n[7] | 0, ...(op === 4 ? shapeBytes(n.slice(8, 16)) : [])])) : Uint8Array.from(list.flat()) })],
  // a note's shape (809): value d of the notes on a step (pitch -1: all of them): 0 START, 1 IN, 2 OUT, 3 END, 4 TO NEXT, 5 CURVE, 6 PRESS START, 7 PRESS END, as shapeOf gives them; d -1: all back to plain
  w_noteshape: ["NOTE_SHAPE", (t, c, step, pitch, d, v = 0) => F(t, c, step, pitch, d, v)],
  w_shapedef: ["SHAPE_DEF", (t, d, v = 0) => F(t, -1, 0, 0, d, v)],     // the track's shape for new notes, the same way
  w_arrgrid: ["ARR_GRID", (grid, zoom) => F(-1, -1, grid, zoom)],     // the arrange view's GRID and zoom, kept with the project (-1: as it is)
  w_alane: ["ARR_ALANE", (t, a, inst = 0, id = 0, lane = -1) => F(t, -1, a, id, inst, 0, { pad: lane })],     // a 0: the lane of device inst's value id (inst 0: the mixer's), shown, made if none; a 1: lane number lane taken out (516)
  w_arrback: ["ARR_BACK", () => F(-1, -1)],             // BACK TO ARRANGEMENT: every track and strip follows its arrangement again (517)
  w_reclanes: ["REC_LANES", (on) => F(-1, -1, on ? 1 : 0)],     // knob moves into the lanes (1) or into the clips (0): the project's (518)
  w_lanetouch: ["LANE_TOUCH", (t, on, dv, id) => F(t, -1, on ? 1 : 0, id, 0, 0, { dv })],     // a value held (1) or let go (0) by the hand, for Touch: by its device's number dv on the track or strip t (518)
  w_arrspan: ["ARR_SPAN", (t, lane, from, to) => F(t, -1, from, 0, to, 0, { pad: lane })],     // lane's points from sixteenth from up to (not at) to taken out (518)
  w_arrview: ["ARR_VIEW", (t, a, b, d = 0, lane = -1) => F(t, -1, a, b, d, 0, { pad: lane })],     // how a track's lanes show: 0 folded (b 1), 1 lane b shown (d 1), 2 lane b's height d
  w_arrseek16: ["ARR_SEEK", (pos) => F(-1, -1, pos, 0, 1)],
  w_arrloop16: ["ARR_LOOP", (a, n) => F(-1, -1, a, n, 1)],
  w_arrdel: ["ARR_DEL", (t, bar) => F(t, -1, bar)],
  w_arrset: ["ARR_MOVE", (t, at, bar, len) => F(t, -1, at, bar, len)],
};

// the commands that change a clip's own content: the first of a gesture is a step for undo, the rest go on with it
const EDITS = new Set(["ARR_LANE", "ARR_SPAN", "ARR_RAMP", "NOTE_PUT", "NOTE_EDIT", "NOTE_MOVE", "NOTE_GROUP", "NOTE_SHAPE", "NOTE_DEL", "BAKE", "NOTE_TOGGLE", "NOTE_SET", "TRIG_SET", "STEP_CLEAR", "STEP_UNSET", "CLIP_LEN", "CLIP_SPAN", "CLIP_LOOP", "CLIP_NAME", "LANE_SET", "LANE_MODE", "FN", "PARAM_UNLOCK", "TUMBLE", "STEP_TOOL", "AUDIO_CLIP", "DEV_BLOB", "ZONE"]);
export const FLAG_CONT = 1;
export const FLAG_BACK = 2;                           // a sound put back where it was: no step of undo (core/cmd.h, FD_CF_BACK)

// A sender's memory of the gesture in hand: which clips it has already changed. begin() at a press or a key.
// a strip's edits, a step of undo each gesture as a track's (review 6): its effects, its locks, its steps, its clips but for
// launching, stopping and choosing one (SCLIP ops 0 to 2)
const SEDIT = (name, k) => name === "STRIP_FX" || name === "SLOCK" || name === "SSTEP" || (name === "SCLIP" && k.b > 2);
export const isClipEdit = (name, k) => SEDIT(name, k) || (EDITS.has(name) && name !== "ARR_LANE" && name !== "ARR_SPAN" && name !== "ARR_RAMP" && !(name === "ZONE" && k.a === 5)) || (name === "PARAM_SET" && (k.lock || (k.dv === DV_SEQ && k.c >= 0)));
// The commands the engine refuses while REC_CLIP records into their clip (core/rec_rule.c, rec_rule's classes RC_CLIP, RC_SHAPE and RC_PARAM:
// docs/M0-AUDIT.md 461, 466, 467, 497): the clip such a record would change, else -1. The page sends none of them to a slot being recorded into
// (BETA-18-REVIEW-6, the design session's rule, 474). It is the engine's rule copied, and web/test.mjs holds the two to each other (503). q is
// the page's copy of the clip the record names, its index in q.i; for a clip's own SPEED .. DIRECTION with no session clip named, the track's
// chosen clip. With it a shape or a value as the clip has it already is told apart: the engine takes it and does nothing (RR_NOTHING), so it is
// sent. A move, a copy and a paste are left to the engine's answer (code 2, its words). The clips of returns and the master are never recorded into
const BUSY = new Set(["NOTE_TOGGLE", "NOTE_SET", "TRIG_SET", "TUMBLE", "STEP_TOOL", "NOTE_PUT", "NOTE_DEL", "NOTE_EDIT", "STEP_CLEAR", "FN", "NOTE_MOVE", "NOTE_GROUP", "NOTE_SHAPE", "LANE_MODE", "STEP_UNSET", "PARAM_UNLOCK"]);
const CL_SPEED = 8, CL_FEEL = 9, CL_LEN = 10, CL_DIR = 11, NS = 256, NPAGE = 16;     // (core/core.h: a clip's own values on the sequencer; FD_NS steps, FD_NPAGE pages)
const SEQ_RANGE = { [CL_SPEED]: [0, 7], [CL_FEEL]: [0, 1], [CL_LEN]: [1, NS], [CL_DIR]: [0, 3] };     // (core/devices.c: FD_NSPEED, the two feels, FD_NS, DIR_N)
// would CLIP_SPAN, CLIP_LOOP or CLIP_LEN leave the clip's shape as it is? By the engine's arithmetic (core/cmd.c span_do, loop_do and len_do, core/model.c
// m_clip_bound and m_clip_fit). lo: the loop's step on its first page, absent in the clip's text when 0 (format 6, 531)
function shapeSame(name, k, q) {
  const la0 = q.la | 0, lo0 = q.lo | 0, len0 = q.len | 0, pages0 = q.pages | 0;
  let la = la0, lo = lo0, len = len0, pages = pages0;
  if (name === "CLIP_SPAN") {
    if (k.a >= 0) { const la2 = Math.min(k.a, NPAGE - 1); if (la2 !== la) la = la2, lo = 0; }     // (another page: from its first step; the same keeps lo)
    if (k.b >= 0) len = Math.max(1, k.b);
    len = Math.min(len, NS - (la * 16 + lo));
    if (k.d >= 0) pages = Math.min(NPAGE, Math.max(1, k.d));
  } else if (name === "CLIP_LOOP") {
    const a = Math.min(NS - 1, Math.max(0, k.a));
    la = a >> 4, lo = q.au ? 0 : a & 15;
    len = Math.min(NS - (la * 16 + lo), Math.max(1, k.b));
  } else len = Math.min(NS, Math.max(1, k.a));
  if (lo > 15 || q.au) lo = lo > 15 && !q.au ? 15 : 0;
  if (len < 1) len = 1;
  if (q.au) { len = Math.min(len, NS); while (la > 0 && la * 16 + lo + len > NS) la--; } else if (la * 16 + lo + len > NS) len = NS - (la * 16 + lo);
  pages = Math.min(NPAGE, Math.max(pages, Math.floor((la * 16 + lo + len + 15) / 16)));
  pages = Math.max(pages, Math.floor((la * 16 + lo + len - 1) / 16) + 1);
  return la === la0 && lo === lo0 && len === len0 && pages === pages0;
}
// would PARAM_SET of the clip's own SPEED .. DIRECTION leave it as it is? v as the sequencer's value takes it (core/rec_rule.c seq_changes)
function seqSame(id, v, q) {
  const [lo, hi] = SEQ_RANGE[id];
  const iv = Math.round(v === v ? Math.min(hi, Math.max(lo, v)) : v);
  return id === CL_SPEED ? (q.speed | 0) === iv : id === CL_FEEL ? (q.feel | 0) === iv : id === CL_DIR ? (q.dir | 0) === iv : (q.len | 0) === Math.min(iv, NS - ((q.la | 0) * 16 + (q.lo | 0)));
}
export function busyClip(name, k, q = null) {
  if (!(k.t >= 0 && k.t < 8)) return -1;                // (a track's: a return's or the master's clip is never recorded into)
  if (BUSY.has(name)) return k.c;
  if (name === "LANE_SET") return k.b !== 4 ? k.c : -1;      // (field 4 is its pad's pitch: the track's, not the clip's, 469)
  if (name === "CAPTURE") return k.a !== 1 ? k.c : -1;      // (a 1 only forgets what was played)
  if (name === "CLIP_SPAN" || name === "CLIP_LOOP" || name === "CLIP_LEN") return q && q.i === k.c && shapeSame(name, k, q) ? -1 : k.c;     // (its shape as it is: nothing to do, 467)
  if (name === "PARAM_SET") {
    if (k.b >= 0 && k.b < NS) return k.c;                // a lock by hand on a step of it: its step in b, as the engine reads it (503)
    if (k.dv !== DV_SEQ || !(k.a >= CL_SPEED && k.a <= CL_DIR)) return -1;
    const c = k.c >= 0 && k.c < 16 ? k.c : q ? q.i : -1;     // its own SPEED .. DIRECTION: the clip named, else the track's chosen clip (497)
    return q && q.i === c && seqSame(k.a, k.v, q) ? -1 : c;     // (to the value it has: nothing to do, 467)
  }
  return -1;
}
export function gesture() {
  const seen = new Set();
  let n = 0;                                            // which gesture this is: a refusal is said once a gesture (474)
  return {
    begin: () => { seen.clear(); n++; },
    id: () => n,
    see: (t, c) => seen.add(t + ":" + c),          // (a clip this gesture has already changed by another way: an item made its own for it)
    // the flags for a record: it goes on with the gesture if this clip was already changed in it
    flags: (name, k) => {
      if (name === "TRACK_COLOUR" || name === "AUDIO_LAY") return 0;      // (each choice a step of undo of its own: 559; each sound let go: 565)
      if (name === "PARAM_SET" && k.dv === 0 && (k.a === 0 || k.a === 5 || k.a === 6)) return 0;      // (the track's LAYOUT, PAD BEND and BEND RANGE: each choice a step, 793)
      if (SEDIT(name, k)) { const key2 = "strip:" + k.a; if (seen.has(key2)) return FLAG_CONT; seen.add(key2); return 0; }
      const clipEdit = (EDITS.has(name) && !(name === "ZONE" && k.a === 5)) || (name === "PARAM_SET" && (k.lock || ((k.dv === DV_SEQ || k.dv === 2) && k.c >= 0)));      // (dv 2 with a clip: LOOP's value, the audio clip's own, 589)     // (a zone chosen is no edit: it leaves the gesture's step of undo alone)
      if (!clipEdit) return FLAG_CONT;
      const key = k.t + ":" + (name === "ARR_LANE" || name === "ARR_SPAN" || name === "ARR_RAMP" ? "timeline" : k.c);      // (a pencil's stroke, the chosen points taken out: one step, 530)
      if (seen.has(key)) return FLAG_CONT;
      seen.add(key);
      return 0;
    },
  };
}

// what a call becomes: { name, k, blob } or null when there is nothing to send (an unlock with no step chosen)
export function command(call, args, x) {
  const def = CALLS[call];
  if (!def) throw new Error("no command for " + call);
  X = x || null;
  const k = def[1](...args);
  X = null;
  return k ? { name: def[0], k, blob: k.blob || null } : null;
}

// the engine's own list (w_cmds: a line a command, "number|NAME"): name to number
export function opsFrom(text) {
  const ops = {};
  for (const line of text.split("\n")) { const [n, name] = line.split("|"); if (name) ops[name] = +n; }
  return ops;
}

// the 32 bytes of core/cmd.h's fd_cmd, little-endian, into a view at an offset
export function pack(view, at, op, flags, seq, k) {
  view.setUint16(at, op, true); view.setUint16(at + 2, flags, true); view.setUint32(at + 4, seq >>> 0, true);
  view.setInt16(at + 8, k.t, true); view.setInt16(at + 10, k.c, true); view.setInt16(at + 12, k.dv, true); view.setInt16(at + 14, k.pad, true);
  view.setInt32(at + 16, k.a | 0, true); view.setInt32(at + 20, k.b | 0, true); view.setInt32(at + 24, k.d | 0, true);
  view.setFloat32(at + 28, k.v, true);
}

// A sender over one engine's exports (the audio thread's, or a check's): send(name, k, blob, flags) gives the
// reply { ok, result, rev, err, code, seq } (plat/web/web.c w_reply: seq +0, rev +4, result +8, code +12, the words +16).
export function sender(x) {
  const ops = opsFrom(cstr(x, x.w_cmds()));
  let seq = 0;
  return (name, k, blob, flags = FLAG_CONT) => {
    const n = blob ? blob.byteLength : 0, bp = n ? x.w_blob(n) : 0;       // may grow the memory: views are made after it
    if (n) new Uint8Array(x.memory.buffer, bp, n).set(blob);
    const at = x.w_cmdbuf();
    pack(new DataView(x.memory.buffer), at, ops[name], flags, ++seq, k);
    const ok = x.w_cmd(at, bp, n) === 1, r = new DataView(x.memory.buffer, x.w_reply(), 88);
    return { ok, seq: r.getUint32(0, true), rev: r.getUint32(4, true), result: r.getInt32(8, true), code: r.getInt32(12, true), err: ok ? "" : cstr(x, x.w_reply() + 16) };
  };
}
function cstr(x, p) { const u = new Uint8Array(x.memory.buffer); let s = ""; for (let i = p; u[i]; i++) s += String.fromCharCode(u[i]); return s; }
