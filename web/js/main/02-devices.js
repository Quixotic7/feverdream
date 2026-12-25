// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let par = new Map(), mix = new Map();
let insPlay = [new Map(), new Map(), new Map(), new Map()];
let modp = Array.from({ length: 8 }, () => new Map()), mfxp = [new Map(), new Map(), new Map(), new Map()], ins = [new Map(), new Map()], fx = [new Map(), new Map(), new Map(), new Map()], sound = ["", ""], kit = [], seqPar = new Map(), stripPar = new Map();
let CAT = null, ENGINES = ["SUB", "FM", "PLUCK"], NPRE = [4, 5, 5], INSERTS = ["NONE", "DRIVE", "CRUSH", "FILTER", "COMP", "EQ"];
let DRUMS = ["SYN KICK", "SYN SNARE", "SYN HAT", "SYN OPEN", "SYN CLAP", "SYN TOM", "SYN BELL", "SYN ZAP"];
let retDev = [null, null], retPar = [new Map(), new Map()];      // a return that holds an effect of the chains' instead (docs/M0-AUDIT.md 110): its device and its values
let PRESETS = [["BASS", "LEAD", "PAD", "PLUCK"], ["E PIANO", "BELL", "FM BASS", "ORGAN", "BRASS"], ["NYLON", "STEEL", "HARP", "MUTED", "KOTO"]];      // until the catalog says
let SEQ = ["STEP", "LANES", "TUMBLE"];
// ---------------------------------------------------------------- devices, from the page's own copy of the project
// what a pad is called: what it holds, or, holding nothing, its note
function padLabel(l) { const k = kit[l]; return k ? (k.needs || (k.empty ? noteName(36 + l) : k.name || PADS[l & 15])) : PADS[l] || noteName(36 + l); }
const curPad = () => Math.max(0, Math.min(NPAD - 1, lastPitch - 36));         // the kit pad the page has chosen
// A kit pad's layers (docs/M0-AUDIT.md 82). A pad holds up to eight: its first is the pad's own device, each further
// one a device of role "layer" at a place of its own past the pads' (32 to 63), in the pad's order. layFor: which of
// the chosen pad's layers the page has chosen; slot: the place a layer just asked for will have, until the page's
// copy of the project shows it (the engine gives a new layer the first free place, and so does layNew).
const NLAY = 8, NSLOT = 64, PMODE = ["STACK", "VELOCITY", "CYCLE", "RANDOM", "MORPH", "SEQUENCE"], LAY_UNITY = 0.8, LAYC = "#2cc6d2";
let layFor = { t: -1, pad: -1, i: 0, slot: -1, until: 0 };
function laysOf(t, pad) {
  const L = model ? model.tracks[t].devices : [];
  return [find(L, "pad", pad) || null, ...L.filter((d) => d.role === "layer" && d.pad === pad)];
}
function curLay() {
  if (layFor.t !== sel.t || layFor.pad !== curPad() || !model) return 0;
  const n = laysOf(sel.t, layFor.pad).length;
  return layFor.i < n || (layFor.i === n && layFor.slot >= 0) ? layFor.i : n - 1;
}
function curSlot(t = sel.t) {                           // the place the track's chosen pad's chosen layer has: what is shown, shaped and loaded into
  if (!model || !model.tracks[t] || model.tracks[t].type !== 2) return 0;
  const T = model.tracks[t], mine = t === sel.t, pad = mine ? curPad() : T.pad | 0, i = mine ? curLay() : T.laysel | 0, L = laysOf(t, pad);
  return i > 0 && L[i] ? L[i].at : i > 0 && mine && i === L.length && layFor.slot >= 0 ? layFor.slot : pad;
}
const slotPad = (t, slot) => { if (slot < NPAD) return slot; const d = model && find(model.tracks[t].devices, "layer", slot); return d ? d.pad : -1; };      // the pad a place belongs to
const slotDev = (t, slot) => model ? find(model.tracks[t].devices, slot < NPAD ? "pad" : "layer", slot) : null;
function slotWords(t, slot) {                           // a place, said: its pad, and which layer when it is not the pad's only one
  const pad = slot < NPAD ? slot : slotPad(t, slot), L = pad >= 0 ? laysOf(t, pad) : [], i = L.findIndex((d) => d && d.at === slot && (slot < NPAD) === (d.role === "pad"));
  return pad < 0 ? "PAD " + (curPad() + 1) + ", A NEW LAYER" : "PAD " + (pad + 1) + (L.length > 1 ? ", LAYER " + (Math.max(0, i) + 1) : "");
}
function layChoose(t, pad, i) { layFor = { t, pad, i, slot: -1, until: 0 }; }
// One more layer on a pad, holding nothing: the engine is asked, and the place it will give is worked out here, so
// that a sound can be sent to it at once. -1, said: the pad has eight, or the kit's thirty-two further places are used.
function layNew(t, pad) {
  const L = laysOf(t, pad), used = new Set(model.tracks[t].devices.filter((d) => d.role === "layer").map((d) => d.at));
  if (layFor.t === t && layFor.slot >= 0) used.add(layFor.slot);
  if (L.length >= NLAY) { say("PAD " + (pad + 1) + " HOLDS EIGHT LAYERS, WHICH IS ALL A PAD HOLDS."); return -1; }
  let s = NPAD; while (s < NSLOT && used.has(s)) s++;
  if (s >= NSLOT) { say("THIS KIT HAS NO ROOM FOR ANOTHER LAYER: ITS PADS SHARE THIRTY-TWO PAST THEIR FIRST."); return -1; }
  send("w_layer", t, pad, 0);
  if (t === sel.t && pad === curPad()) layFor = { t, pad, i: L.length, slot: s, until: performance.now() + 2500 };
  return s;
}
// the device a place on a track means: dv is the number the panels have always used for it (core.h's DV_*)
function devAt(t, dv) {
  if (!model) return null;
  const T = model.tracks[t], L = T.devices, slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv];
  if (dv === 2) return T.type === 2 ? slotDev(t, curSlot(t)) : find(L, "src");      // a kit's: what the chosen pad's chosen layer holds
  if (dv === 3) return find(L, "mix");
  if (dv === 1) return find(L, "seq");
  if (dv === 12) return T.type === 2 ? find(L, "strip", t === sel.t ? curPad() : T.pad) : null;      // a kit pad's routing: a number of the page's own, past the core's
  if (slot !== undefined) return find(L, "ins", slot);
  if (dv >= 18 && dv <= 21) return find(L, "midi", dv - 18);      // a MIDI effect, by its place in the zone (DV_MFX1..4)
  if (dv >= DV_MOD1 && dv < DV_MOD1 + NMOD) return find(L, "mod", dv - DV_MOD1);      // a modulator, by its slot (DV_MOD1..8)
  if (dv === 16 || dv === 17) return retDev[dv - 16];   // the effect a return holds, where it is one of the chains'
  if (dv >= 40 && dv < 52) return (model.devices || []).find((d) => d.role === "sfx" && d.at === dv - 40) || null;     // a strip's further place (part 36)
  if (dv >= 52 && dv < 55) return { id: (0xFFFFFF00 + dv - 52) >>> 0, role: "smix", at: dv - 52, type: -1 };     // a strip's MIX: named by SX_MIX_INST (248)
  if (dv >= 64 && dv < 88) return (model.devices || []).find((d) => d.role === "smod" && d.at === dv - 64) || null;     // a strip's modulator (248)
  if (dv >= 6 && dv <= 9) return (model.devices || []).find((d) => d.role === "fx" && CAT && CAT.byType.get(d.type) && CAT.byType.get(d.type).cat !== "effect" && CAT.byType.get(d.type).kind === dv - 6) || null;     // a return or the master, by what it is
  return null;
}
const instOf = (t, dv) => { const d = devAt(t, dv); return d ? d.id : 0; };       // its instance id: what a command names it by
// The chosen track's devices as the panels read them (id to { label, v, text, lock, .. }), worded here from the
// copy and the catalog. With a step chosen for locking, a value locked on it shows the lock's value.
const baseSeen = new Map();                           // each played value's knob as last seen, and when it last moved (fromModel)
function fromModel() {
  const T = model.tracks[sel.t], L = T.devices, q = clipOf(model, sel.t, sel.c), isKit = T.type === 2;
  const lockAt = (d) => lockStep < 0 || !d ? null : (id) => { const l = q.locks.find((k) => k[0] === lockStep && k[1] === d.id && k[2] === id); return l ? l[3] : undefined; };
  // No step chosen: a value shows what is being played, not where its knob stands: a step's lock, what a random source
  // or the hand adds (docs/M0-AUDIT.md 112), what the track's modulators and an instrument's own LFO add (docs/DEVICES-
  // PLAN.md 7.2). The engine says which (S.now). What a note was given holds only while the clock runs; what is worked
  // out afresh (1024: a modulator, the hand, an instrument's own LFO) holds whether it runs or not
  const now = new Map();
  if (S && S.now && S.state) {
    const run = S.state[0] > 0, w = new DataView(S.now.buffer, S.now.byteOffset, S.now.byteLength), n = Math.min(96, w.getUint32(0, true));
    for (let i = 0; i < n; i++) {
      const id = w.getUint32(4 + 12 * i, true), pa = w.getUint32(8 + 12 * i, true), v = w.getFloat32(12 + 12 * i, true);
      if (!run && !(pa & 1024)) continue;
      const m = now.get(id) || now.set(id, new Map()).get(id), was = m.get(pa & 255);
      const e = was || m.set(pa & 255, { off: 0, over: 0 }).get(pa & 255);
      if (pa & 512) e.over += v; else if (pa & 256) e.off += v; else e.abs = v;
      if (!(pa & 1792)) e.step = true;                  // (a step's lock: drawn as one)
    }
  }
  // A value being changed (dragged here, or turned on the Move) shows where it is being put, not what is played:
  // for as long as the drag lasts, and a second and a half after its last change (docs/M0-AUDIT.md 113)
  const tnow = performance.now();
  const playAt = (d) => { const m = lockStep < 0 && d && now.get(d.id); return m ? (id) => {
    const e = m.get(id); if (!e) return undefined;
    const key = d.id + ":" + id, base = d.p ? d.p[id] : undefined, w = baseSeen.get(key);
    if (!w) { baseSeen.set(key, { v: base, t: -1e9, held: false }); return e; }
    if (w.v !== base) { w.v = base; w.t = tnow; w.held = !!drag; }
    if (w.held && !drag) { w.held = false; w.t = tnow; }
    return w.held || tnow - w.t < 1500 ? undefined : e;
  } : null; };
  const lockAtSteps = new Map();                        // "device id:value id" -> the clip's steps that lock it, in order (the signs: lockSign)
  for (const [st, inst, pa] of q.locks || []) { const k = inst + ":" + pa; (lockAtSteps.get(k) || lockAtSteps.set(k, []).get(k)).push(st); }
  for (const a of lockAtSteps.values()) a.sort((m, n) => m - n);
  const whereAt = (d) => (id) => lockAtSteps.get(d.id + ":" + id);
  const src0 = devAt(sel.t, 2), lpq = src0 && tr(sel.t).type === 3 ? clipOf(model, sel.t, sel.c).lp : null, src = lpq ? { ...src0, p: { ...src0.p, ...Object.fromEntries(lpq.map((v, i) => [i, v])) } } : src0;      // (an audio track's player shows the chosen clip's values: 574)
  const one = (d) => d ? params(CAT, d, lockAt(d), playAt(d), whereAt(d)) : new Map();
  par = one(src); mix = one(find(L, "mix")); seqPar = params(CAT, find(L, "seq")); stripPar = one(devAt(sel.t, 12));
  ins = [0, 1, 2, 3].map((i) => one(find(L, "ins", i)));
  insPlay = [0, 1, 2, 3].map((i) => { const d = find(L, "ins", i), m = d && now.get(d.id); return d ? params(CAT, d, null, m ? (id) => m.get(id) : null) : new Map(); });     // (as they play: for a SCOPE's picture, scPlayP)
  mfxp = [0, 1, 2, 3].map((i) => one(find(L, "midi", i)));      // the MIDI effects, by place
  modp = Array.from({ length: NMOD }, (_, i) => one(SQS >= 0 ? modDev(i) : find(L, "mod", i)));      // the modulators, by slot (a strip's own while one is shown: 248)
  fx = [new Map(), new Map(), new Map(), new Map()];    // by kind: the delay, the reverb, the chorus, the master; one a return does not hold has no values
  retDev = [null, null]; retPar = [new Map(), new Map()];
  for (const d of model.devices || []) {
    const y = CAT.byType.get(d.type);
    if (d.role !== "fx" || !y) continue;
    if (y.cat === "effect") { if (d.at < 2) { retDev[d.at] = d; retPar[d.at] = params(CAT, d); } }      // an effect of the chains' on a return: its kind is no return's number
    else { fx[y.kind] = params(CAT, d); if (d.at < 2) ret[d.at] = y.kind; }
  }
  const rack = find(L, "src"), y = rack && CAT.byType.get(rack.type), gone = T.type === 0 && L.find((q) => q.role === "src" && missingDev(q));
  sound = gone ? [needsLabel(gone), ""] : T.type === 0 ? [y ? y.name : "", (CAT.presets[y ? y.kind : 0] || [])[rack.preset || 0] || ""] : T.type === 3 ? ["LOOP", q.au ? soundName(CAT, (T.sounds || [])[q.au[0] - 1]) : "NO SOUND"]
    : T.type === 4 ? ["EMPTY", ""] : [isKit ? "KIT" : "SAMPLER", soundName(CAT, isKit ? (find(L, "pad", 0) || {}).path : (rack || {}).path)];
  const lays = isKit ? L.filter((q) => q.role === "layer") : [], full = (q) => !!q && (q.type === 22 || !!q.path || padExt(q));
  kit = isKit ? Array.from({ length: NPAD }, (_, i) => { const LS = [find(L, "pad", i), ...lays.filter((q) => q.pad === i)], d = LS.find(full) || {}, s = (find(L, "strip", i) || {}).p || {}, empty = !full(d);     // (a pad of the second bank that holds nothing is not in the list at all). A pad is what its first layer that holds something is
    const bit = 2 ** i, pm = T.pmute || 0, ps = T.psolo || 0, mute = Math.floor(pm / bit) % 2 === 1, solo = Math.floor(ps / bit) % 2 === 1;     // (a bit a pad, thirty-two of them: past what << can count)
    const gone = L.find((q) => q.role === "pad" && q.at === i && missingDev(q));     // (a device not loaded here, in the place of the pad's sound: what plays there now is not what the project wants)
    return { src: d.type === 22 ? 1 : padExt(d) ? 2 : 0, empty, needs: gone ? needsLabel(gone) : "", name: empty ? "" : padName(d), choke: s[0] | 0, entry: s[1] | 0, sends: (s[2] > 0.001) + (s[3] > 0.001), mute, solo, heard: !mute && (!ps || solo), lays: LS.length, mode: s[5] | 0 }; }) : [];
}
function gotCatalog(text) {
  CAT = catalogFrom(text);
  ENGINES = CAT.engines.filter((y) => y.kind >= 0 && y.name !== "SAMPLER").map((y) => y.name);
  PRESETS = CAT.presets; NPRE = PRESETS.map((l) => l.length); DRUMS = CAT.drums;
  INSERTS = ["NONE"]; for (const y of CAT.effects) INSERTS[y.kind] = y.name;
  SEQ = []; for (const y of CAT.types) if (y.cat === "sequencer") SEQ[y.kind] = y.name;
}
// a parameter's 0..1 back to what the core keeps: 0..1 for a continuous one, a whole number for the rest
// While a value is being dragged its knob stands where the hand has put it, at once; its words are the engine's own,
// a moment later. inHand: the values the drag in hand has given, by device and id.
const inHand = new Map();
// A value set by a click (a wave key, a mode) stands where it was put until the project the engine sends back says so
// too, or half a second has gone: else the next frame, made from the page's copy before the change came back, showed
// the old value for a frame or two (a picture that jumped back and forth). By device and id: { dv, id, v, until }
const clickHand = new Map();
const mapOfDv = (dv) => dv === 1 ? seqPar : dv === 2 ? par : dv === 3 ? mix : dv === 4 || dv === 5 ? ins[dv - 4] : dv === 10 || dv === 11 ? ins[dv - 8] : dv >= 6 && dv <= 9 ? fx[dv - 6] : dv === 12 ? stripPar : dv >= 18 && dv <= 21 ? mfxp[dv - 18] : dv >= DV_MOD1 && dv < DV_MOD1 + NMOD ? modp[dv - DV_MOD1] : null;
// What the hand does to any value (docs/M0-AUDIT.md 110), whichever control turns it. With Cmd or Ctrl held it goes to
// the nearest common value: an eighth of its turn (so the middle, the ends, the quarters), or where a new device has it;
// a pitch in semitones goes by octaves. With Alt held and a step chosen for locks, it is not turned at all: its lock
// comes off that step. With Record on and the clip playing, the engine writes it as a lock on each step that plays
// while it is held (recTurn: so the release can tell the engine the hand has let go).
const LOCKDV = new Set([2, 4, 5, 10, 11, 12, 18, 19, 20, 21]), recArmed = () => !!S && (S.state[8] & 2) > 0;
let recTurn = "", recAt = 0, recStep = -1;              // .. to a step ("lock") or a lane ("lane"); whose value it is: a track, or a return or the master (-1 - s); its step then
const recHand = new Map(), recTold = new Set();         // the values held that are locked on each step that plays; why others are only turned, said once a drag
function recStepNow() { recStep = tr(recAt).step; }     // the step the hand has been recorded on
function recTurnDone() { recTurn = ""; recHand.clear(); }
function recWhyNone() { recTold.clear(); }              // the next drag says again why it records nothing
function recWhy(why) { if (!recTold.has(why)) { recTold.add(why); say(why); } }
const recHeld = () => recArmed() && ui.arm !== false && (!!drag || handSets);      // a value turned now is recorded, if it can be. (A click, a list and a double click set a value and hold nothing: it is set, and stays; send1, 815)
// Record is on and a value is turned: is it being recorded, and where to? "lock": on the steps of the clip that plays; "lane": into its lane on the timeline; "": neither.
// Said each way, once a drag, so a turn that records nothing says why (docs/M0-AUDIT.md 111). Whatever kind of track it is: with knob moves going into the lanes, a track that
// follows its arrangement writes no lock (518), and what has no lane is only turned; the mixer goes there too while a session is written into the timeline (812). A return and the
// master are asked as a track is, and so is any track whose fader is moved, the chosen one or not (815)
const noLane = (dv, p) => dv >= 18 || (dv === 2 && ((isRadio(sel.t) && p.id === RXP.ONHIT) || (isBrackish(sel.t) && p.id === BKP.ONHIT)));      // (a MIDI effect's, and ON HIT, which is each step's own)
const recRow = (dv) => { const s = [0, 1, 2].findIndex((q) => sxDv(q, dv)); return s < 0 ? sel.t : -1 - s; };      // whose value it is: the chosen track's, or a return's or the master's
function recWhere(dv, p, t) {                           // [where to, why nowhere], of a value of t turned now
  const T = tr(t), who = trackName(t), row = engT(t), mixer = t < 0 ? dv === 51 - t : dv === 3, own = follows(row), runs = S.state[0] > 0, just = p.label + " IS JUST TURNED";      // (dv 52 + s: a strip's own mixer)
  const can = t < 0 || mixer || (p.lock && LOCKDV.has(dv)), lane = mixer ? t >= 0 || p.id < (t === -3 ? 1 : 2) : t < 0 ? !!p.lock : !noLane(dv, p), lanes = !!(model && model.rlanes) && own;
  if (!can) return ["", p.label + " IS NOT A VALUE A STEP CAN LOCK: IT IS JUST TURNED."];
  if (lanes && !lane) return ["", just + ": THE TIMELINE HAS NO LANE FOR IT."];
  if (!lanes && T.type === 3 && !(mixer && arrWriting() && !own)) return ["", just + ": AN AUDIO CLIP HAS NO STEPS."];      // (812: the engine writes no lock there. The value first, so a phone's one line has what matters)
  if (!runs) return ["", just + ": NOTHING PLAYS. PRESS PLAY TO RECORD IT."];
  if (lanes || (mixer && lane && arrWriting() && !own)) {
    const inst = mixer ? 0 : instOf(sel.t, dv) >>> 0, L = rowLanes(row);
    return L.length < 16 || L.some((l) => l.inst === inst && l.param === p.id) ? ["lane", ""] : ["", just + ": " + who + " HAS 16 LANES. DELETE ONE FIRST."];
  }
  if (t >= 0 && S.seq[t] === 2) return ["", just + ": TUMBLE HAS NO STEPS TO LOCK."];
  if (T.clip < 0) return ["", just + ": " + who + " PLAYS NO CLIP. LAUNCH ONE TO RECORD IT AS LOCKS."];
  if (t < 0 && T.clip !== sselOf(-1 - t)) return ["", just + ": " + who + " PLAYS ANOTHER CLIP. CHOOSE THAT ONE TO RECORD IT AS LOCKS."];      // (a strip's locks go into its chosen clip, while that is the one that plays)
  return ["lock", ""];
}
function recCheck(dv, p, t = recRow(dv)) {
  if (!recHeld() || (lockStep >= 0 && loT() === t)) return "";      // (KNOB MOVES off: nothing is written, and that was said as it was switched)
  const [at, why] = recWhere(dv, p, t);
  if (why) recWhy(why);
  else if (!recTurn) say("RECORDING " + p.label + (at === "lane" ? " INTO ITS LANE ON THE TIMELINE OF " + trackName(t) + "." : " AS LOCKS INTO " + clipWord(t, tr(t).clip) + " OF " + trackName(t) + ", ON EACH STEP THAT PLAYS WHILE IT IS HELD."));
  return at;
}
// .. and it is held from now on, so that the release lets it go and each step that plays meanwhile takes it (nv: as the command has it)
function recTake(dv, p, nv, t = recRow(dv)) {
  const at = recCheck(dv, p, t);
  if (!at) return;
  if (recTurn !== "lock") recTurn = at;                 // (locks and a lane in one drag, a track sent back to its session meanwhile: the locks are told of)
  recAt = t; recStepNow();
  if (at === "lock") recHand.set(dv + ":" + p.id, { t, dv, id: p.id, v: nv });
}
function snapV(p, v) {
  if (p.kind !== 0) {
    if (p.unit !== 5 || p.max - p.min < 24) return v;   // (a choice or a short count is stepped already)
    const st = Math.round((p.min + v * (p.max - p.min)) / 12) * 12;
    return clamp((st - p.min) / (p.max - p.min));
  }
  const e = Math.round(v * 8) / 8;
  return p.def !== undefined && Math.abs(v - p.def) < Math.abs(v - e) ? p.def : e;
}
function unlockPar(dv, p) {                             // the value's lock off the chosen steps
  if (p.lock !== 2 && lockSet.size < 2) { say(p.label + " IS NOT LOCKED ON " + lockWords() + "."); return; }
  if (SQS >= 0 && sxDv(SQS, dv)) {                      // a strip's value: off the strip's chosen steps, never the track's behind it (266)
    for (const st of lockSet.size ? lockSet : [lockStep]) send("w_sunlock", SQS, st, dv, p.id);
    say(p.label + " UNLOCKED FROM " + lockWords() + ".");
    return;
  }
  send("w_unlock", sel.t, p.id, instOf(sel.t, dv));
  say(p.label + " UNLOCKED FROM " + lockWords() + ".");
}
// With no step chosen: the value's locks in the chosen clip, all of them (the owner's: a value taken off every step it is
// locked on at once, where a chosen step takes it off that step). Its lane goes with them, as TAKE THE LANE AWAY has it
const parLane = (dv, p) => { const inst = instOf(sel.t, dv); return (inst && sel.c >= 0 && seqLanes(sel.t, sel.c).find((L) => L.inst === inst && L.param === p.id && L.locks.size)) || null; };
// every lock of a lane off clip c of track t: false when not sent, its clip being recorded into (474), and then the page's lanes stay as they were
function locksOff(t, c, L) { send("w_mark", t, c); for (const st of [...L.locks.keys()]) if (send("w_lockdel", t, c, st, L.inst, L.param) === false) return false; return true; }
function unlockAll(dv, p) {
  const t = sel.t, c = sel.c, L = parLane(dv, p);
  if (!L) return say(p.label + " IS NOT LOCKED ON ANY STEP OF " + clipName(t, c).toUpperCase() + ".");
  const n = L.locks.size, a = laneAdd.get(t + ":" + c);
  if (!locksOff(t, c, L)) return;
  if (a && a.includes(L.k)) a.splice(a.indexOf(L.k), 1);
  say(p.label + " UNLOCKED FROM " + (n > 1 ? "ALL " + n + " STEPS" : "THE ONE STEP") + " IT WAS LOCKED ON IN " + clipName(t, c).toUpperCase() + ". UNDO PUTS " + (n > 1 ? "THEM" : "IT") + " BACK.");
}
function setPar(dv, p, v) {
  if (mapping && p.kind === 0 && lockStep < 0) return;  // a source is being mapped: a knob is not turned, it is given to the source (mapTurn)
  const hb = heldBy(dv, p);
  if (hb >= 0) { say(macName(hb) + " HOLDS " + p.label + ": TURN THE MACRO, OR SWITCH ITS MAPPING OFF."); return; }
  if (altHeld && lockStep >= 0 && p.lock) {             // Alt: this value's lock comes off the step, and nothing is turned
    if (!drag || !drag.unlocked) unlockPar(dv, p);
    if (drag) drag.unlocked = true;
    return;
  }
  v = Math.max(0, Math.min(1, v));
  if (cmdHeld && drag) v = snapV(p, v);
  p.v = v;
  if (drag) inHand.set(dv + ":" + p.id, { dv, id: p.id, v });
  else clickHand.set(dv + ":" + p.id, { dv, id: p.id, v, until: performance.now() + 500 });
  const nv = p.kind === 0 ? v : Math.round(p.min + v * (p.max - p.min));
  recTake(dv, p, nv);
  if (dv === 2 && isEvil(sel.t) && p.id >= 1 && p.id < 22 && (p.id - 1) % 7 === 0 && nv === 7) {     // EVIL's OWN chosen, never drawn: the shape is drawn in and DEPTH goes to 100 % (core/cmd.c): said (review F7)
    const k = (p.id - 1) / 7, B = (find(model.tracks[sel.t].devices, "src") || {}).blob || [], d = par.get(EV.PAL(k, 3));
    if (!(B[k * EV.OWNN + EV.OLEN] | 0) && d && Math.abs(d.v - 1) > 0.001) say("PAL " + (k + 1) + ": YOUR OWN SHAPE. WHAT WAS SOUNDING IS DRAWN IN TO BEND, AND DEPTH IS SET TO 100 %.");
  }
  send("w_set", sel.t, dv, p.id, nv);
}
// the mixer's faders and bars, which are not knobs of a panel: the same double click and the same snap
const mixDef = (id) => { const d = model && find(model.tracks[sel.t].devices, "mix"), y = d && CAT && CAT.byType.get(d.type), q = y && y.par.get(id); return q ? q.def : 0; };
const mixSnap = (id, v) => { if (!cmdHeld) return v; const e = Math.round(v * 8) / 8, d = mixDef(id); return Math.abs(v - d) < Math.abs(v - e) ? d : e; };
// One of them moved, of track t or of a return or the master (-1 - s): recorded, held, let go and told of as a knob is (815: with Record on it was never let go, and wrote its lane on and on)
function mixTurn(t, id, v) {
  const label = ALN[id], s = -1 - t, dv = t < 0 ? 52 + s : 3, mm = t < 0 ? sxMM(s) : model.tracks[t], inst = t < 0 ? (0xFFFFFF00 + s) >>> 0 : (find(mm.devices, "mix") || {}).id;
  const m = (mm.maps || []).find((q) => q[0] === inst && q[1] === id && q[2] === ML_MAC && !(q[4] & 1) && q[3] < (mm.nmac || 8));
  if (m) return say(((mm.macn || [])[m[3]] || "MACRO " + (m[3] + 1)) + " HOLDS " + label + ": TURN THE MACRO, OR SWITCH ITS MAPPING OFF.");
  recTake(dv, { id, label, lock: 1 }, v, t);
  mixHand.set(t + ":" + id, { at: t < 0 ? SXB + s * 8 + 5 + id : 16 + t * 20 + [7, 16, 17, 18][id], v, by: drag, until: performance.now() + (laneOf(engT(t), 0, id) >= 0 ? 1500 : recTurn ? 0 : 500) });      // (with no lane until the project says so too, as a click's value has it: clickHand)
  send("w_set", t < 0 ? sel.t : t, dv, id, v);
}
// A fader stands where the value is heard, its lane's place or a lock's (core/view.c; 815); one in the hand stands where the hand has it, and with a lane a moment longer, as a knob does (113)
const mixHand = new Map();
function mixInHand() { for (const [k, h] of mixHand) { S.state[h.at] = h.v; if (h.by !== drag && performance.now() >= h.until) mixHand.delete(k); } }      // (by: the drag it is in; another control's does not keep it)
// Where the project has it, which stands still while a lane or a lock moves the fader: what its words say, so that a screen reader is not told of it at every moment. A drag begins
// there too, or a small move would make the lane's value of that moment the project's; one that is recorded goes on from what is heard (v)
function mixOwn(t, id) {
  if (t === -3) return model.master;
  if (t < 0) return model.strips ? model.strips[2 * id - 1 - t] : [0.8, 0.5][id];
  const d = find(model.tracks[t].devices, "mix");
  return d ? d.p[id] : 0;
}
const isMix = (dv, p) => dv === 3 || (dv >= 52 && dv <= 54 && p.id < (dv === 54 ? 1 : 2));      // a knob whose value a fader has too: a track's, a return's or the master's
const mixFrom = (t, id, v) => (recHeld() && recWhere(t < 0 ? 51 - t : 3, { id, label: "", lock: 1 }, t)[0] ? v : mixOwn(t, id));
function mixReset(t, id) { mixHand.delete(t + ":" + id); send("w_set", t, 3, id, mixDef(id)); say(trackName(t) + "'S " + ALN[id] + " BACK TO ITS FIRST VALUE."); }
function resetPar(dv, p) {                              // a double click: back to where a new device has it
  if (p.def === undefined) return;
  setPar(dv, p, p.def);
  say(p.label + (lockStep >= 0 && p.lock ? " LOCKED ON " + lockWords() + " AT ITS FIRST VALUE." : " BACK TO ITS FIRST VALUE."));
}
// A control's words in the Info box: its name and value, what the help file says of it (web/js/help.js, "DEVICE/LABEL"),
// why it does nothing now if it does nothing, then how to use it. ?helpkeys in the address shows each control's key
const HELPKEYS = new URLSearchParams(location.search).has("helpkeys");
// what a value does, from the help (web/js/help.js "DEVICE/Full Name" or "DEVICE/LABEL"): for the keys, switches and lists
// that are not knobs, so every one of a device's values explains itself in the Info box as its knobs do
function helpOf(p) {
  if (!p || !HELP.controls) return "";
  const dk = p.dev || helpDev || "TRACK", own = (p.name && HELP.controls[dk + "/" + p.name]) || HELP.controls[dk + "/" + p.label];
  return own ? "\n" + own : "";
}
function turn(dv, p, x, y, w, h, what, idle) {    // drag up or right to turn it up, down or left to turn it down (upOf). idle: why it does nothing as things stand, if it does nothing
  // by the device's name in the catalog, so every copy of it says the same; first by the control's full name ("QUARTET/Delay
  // Spacing"), for a label two of a device's controls share, then by its label
  const dk = p.dev || helpDev || "TRACK", hk = dk + "/" + p.label, nk = p.name ? dk + "/" + p.name : "", own = HELP.controls && ((nk && HELP.controls[nk]) || HELP.controls[hk]);
  // what it does is the help's (web/js/help.js, "DEVICE/LABEL"); how a knob is turned is not repeated on every knob. Only a step
  // chosen for locks changes what turning it does, and that is said
  const use = lockTipOf(p, "Turn it");
  const said = isMix(dv, p) && lockStep < 0 && p.live ? wordsOf(CAT, p.q, mixOwn(recRow(dv), p.id)) : p.text;      // (the mixer's under a lane: its words stand still, as its fader's do, 815)
  const tip = (what || p.label) + "  " + said + (own ? "\n" + own : "") + (idle ? "\n- It does nothing now: " + idle : "") + use + (HELPKEYS ? "\n# HELP KEY\n- " + hk : "");
  const cl = claimed(dv, p, x, y, w, h, what || p.label, undefined, false);      // (a knob: knobCell boxes it)
  if (cl) return cl.over;
  return hit(x, y, w, h, { tip, start: () => ({ v: isMix(dv, p) && lockStep < 0 ? mixFrom(recRow(dv), p.id, p.v) : p.v, u: 0 }),      // Shift: ten times finer, from where it is (no jump when Shift goes down in a drag)
    drag: (d, s) => { const u = upOf(d); s.v = clamp(s.v + (u - s.u) / (mods.shift ? 1100 : 110)); s.u = u; setPar(dv, p, s.v); },
    click: () => { if (altHeld && lockStep >= 0 && p.lock) unlockPar(dv, p); }, dbl: () => resetPar(dv, p), menu: (pt) => modWithMenu(dv, p, pt), par: p, pdv: dv });      // (par, pdv: the value it is, for Touch: 529)
}

// ---------------------------------------------------------------- values that follow a source (docs/M0-AUDIT.md 80)
// A device's four random sources, what the hand does to a note, and a kit's macros. A source is mapped the same way
// whichever it is: press its MAP (a macro's name), drag a knob for how far, click the knob to switch that off and
// on, Escape to end. While a source is being mapped the browser's place lists the mappings (drawMapList). Random and
// expression add to where a knob stands; a macro holds the knob, as Live's does, and the knob shows whose it is.
// A mapping as the project keeps it: [device's id, value's id, layer, source, flags (1 off, 2 both ways), a, b].
const ML_RND = 0, ML_EXP = 1, ML_MAC = 2, ML_MOD = 3, MP_VEL = 240, MP_TIME = 241, LATE_MS = 40;
const SRCC = ["#f07a28", "#f25fa7", "#9b7bff", "#a8d24b"], MACC = "#a8d24b", XSN = ["VELOCITY", "PITCH BEND", "MOD WHEEL", "PRESSURE"], LAYN = ["RANDOM", "EXPRESSION", "MACRO", "MODULATOR"];
const SBW = 17, EXW = 96, RNW = 172, RNC = 84, rnW = () => (SQS >= 0 ? RNC : RNW),      // (a strip's randomizer: its sources alone, no EACH NOTE column: 252)
  MCW = 54, macW = (n) => 4 * MCW + 10;      // (the macros in four columns, 54 a cell: mock-up 14, 11.12)
const MAPDV = [2, 12, 4, 5, 10, 11, 3];                 // the places a macro reaches: the pad, its routing, the effects, the mix
const sxReach = (dv) => SQS >= 0 && ((SQS < 2 && dv === 16 + SQS) || (dv >= 40 + 4 * SQS && dv < 44 + 4 * SQS) || dv === 52 + SQS || (dv >= 64 + 8 * SQS && dv < 72 + 8 * SQS));     // a strip's: its places, its MIX, its modulators (part 37; 248)
const macReach = (dv) => SQS >= 0 ? sxReach(dv) : MAPDV.includes(dv) || (dv >= 18 && dv <= 21) || (dv >= 23 && dv <= 30);     // .. and on every track, the MIDI effects and the modulators (docs/DEVICES-PLAN.md 1.3)
let mapping = null;                                     // the source being mapped: { layer, src, t }
const biWant = new Map();                               // a random source asked to reach both ways before anything follows it
const clamp = (v, lo = 0, hi = 1) => Math.max(lo, Math.min(hi, v));
// A drag as the turn of a knob, in pixels: up or right is more, down or left is less. The owner's rule for every knob and
// number in the page; a fader, a marker and an X-Y picture follow the pointer instead
const upOf = (d) => d.dx - d.dy;
const pc = (a) => (a < 0 ? "-" : "+") + Math.round(Math.abs(a) * 100) + " %";
// a strip's own (part 37; 248): its macros and mappings in the head's "smm", its modulators among the project's devices ("smod", at 8 s + slot)
const sxMM = (s) => (model && model.smm && model.smm[s]) || { nmac: 8, mac: [], macn: [], maps: [] };
const mmOf = (t = sel.t) => (SQS >= 0 && t === sel.t ? sxMM(SQS) : model && model.tracks[t]) || null;
const mapsOf = (t = sel.t) => (mmOf(t) && mmOf(t).maps) || [];
const mapFor = (inst, param, layer, src = -1) => mapsOf().find((m) => m[0] === inst && m[1] === param && m[2] === layer && (src < 0 || m[3] === src));     // (a modulator's: one a slot, so it is asked for by its slot)
const nmacOf = (t = sel.t) => (mmOf(t) && mmOf(t).nmac) || 8;
const macName = (i, t = sel.t) => ((mmOf(t) && mmOf(t).macn) || [])[i] || "MACRO " + (i + 1);
const srcName = (layer, src) => layer === ML_RND ? "RND " + (src + 1) : layer === ML_EXP ? XSN[src] : layer === ML_MOD ? modName(src) : macName(src);
const srcHue = (layer, src) => layer === ML_MAC ? MACC : layer === ML_MOD ? MOC[modKind(src)] || DIM : SRCC[src & 3];
const amtOf = (m) => m[2] === ML_MAC ? m[6] - m[5] : m[5];
// a value that moves in steps, at u (0..1 of its range), in its own words; and a macro's span on one, both ends (9.8)
const stepsOf = (p) => Math.max(1, Math.round(p.max - p.min));
const stepWords = (p, u) => p.q ? wordsOf(CAT, p.q, p.min + Math.round(clamp(u) * stepsOf(p))) : String(Math.round(clamp(u) * stepsOf(p)));
const spanWords = (p, m) => stepWords(p, m[5]) + " TO " + stepWords(p, m[6]);
const biOf = (m) => m[2] === ML_RND ? !!(m[4] & 2) : m[2] === ML_MOD ? !modUp(m[3]) : m[2] === ML_EXP && m[3] === 1;     // both ways about where the knob stands: a random source asked to, and the pitch wheel
const srcBi = (inst, src) => { const m = mapsOf().find((q) => q[0] === inst && q[2] === ML_RND && q[3] === src); return m ? !!(m[4] & 2) : !!biWant.get(inst + ":" + src); };
const mapCan = (dv, p) => !!mapping && (p.kind === 0 || mapping.layer === ML_MAC) && (mapping.layer === ML_MAC ? macReach(dv) : mapping.layer === ML_MOD ? modReach(dv) : farReach(dv));     // a macro takes a stepped value too, step by step (7.4)
// the random sources and the hand reach what a modulator does, every modulator's values included (docs/DEVICES-PLAN.md 1.2, review B6)
const farReach = (dv) => SQS >= 0 ? sxReach(dv) : farReachT(dv);     // (a strip's random sources reach what its macros do: 248)
const farReachT = (dv) => (dv === 2 && !(model && model.tracks[sel.t] && model.tracks[sel.t].type === 3)) || dv === 3 || dv === 12 || dv === 4 || dv === 5 || dv === 10 || dv === 11 || (dv >= 18 && dv <= 21) || (dv >= DV_MOD1 && dv < DV_MOD1 + NMOD);
// a modulator reaches the track's own values: its instrument, pads, effects, MIDI effects, mix, and the modulators below the one being mapped
const modReach = (dv) => SQS >= 0 ? sxReach(dv) && !(dv >= 64 && (dv - 64) % 8 <= mapping.src) : modReachT(dv);     // (on a strip: its own, a modulator only by one above it: 248)
const modReachT = (dv) => (dv === 2 && !(model && model.tracks[sel.t] && model.tracks[sel.t].type === 3)) || dv === 3 || dv === 12 || dv === 4 || dv === 5 || dv === 10 || dv === 11 || (dv >= 18 && dv <= 21) || (dv >= DV_MOD1 && dv - DV_MOD1 > mapping.src && dv - DV_MOD1 < NMOD);
// what a source is doing now: 0..1, or -1..1 for one that reaches both ways (S.live 12..19: the random sources of the chosen instrument, then the hand)
const srcNow = (layer, src, bi) => { if (layer === ML_MOD) return modOut(src);
  if (SQS >= 0 && layer === ML_RND) { const m = S && S.smv, r = m && m.length >= 36 ? m[32 + src] / 255 : 0; return bi ? 2 * r - 1 : r; }     // a strip's random sources, by its newest on step (248)
  const L = S && S.live, s = L && L.length >= 20 ? L[(layer === ML_RND ? 12 : 16) + src] : layer === ML_EXP && src === 1 ? 0.5 : 0; return bi ? 2 * s - 1 : s; };
function heldBy(dv, p) {                                // the macro that holds a value, or -1
  if (!model || !S || !macReach(dv) || (SQS < 0 && tr(sel.t).type === 4)) return -1;
  const m = mapFor(instOf(sel.t, dv), p.id, ML_MAC);
  return m && !(m[4] & 1) && m[3] < nmacOf() ? m[3] : -1;
}
function mapSrc(layer, src) {                           // begin mapping a source; the same one again ends it
  if (mapping && mapping.layer === layer && mapping.src === src) return mapEnd();
  mapping = { layer, src, t: sel.t, s: SQS };
  say("MAPPING " + srcName(layer, src) + ". DRAG A KNOB FOR HOW FAR IT MOVES IT; CLICK THE KNOB TO SWITCH THAT OFF AND ON. ESCAPE ENDS.");
}
function mapEnd() { if (mapping) { mapping = null; say("MAPPING ENDED. THE BROWSER IS BACK."); } }
function mapGuard() {                                   // what is being mapped is no longer on the page: mapping ends
  if (!mapping || !S) return;
  const T = SQS >= 0 ? { type: 0 } : tr(sel.t), l = mapping.layer;     // (a strip's mapping stays while the strip is shown: 248)
  if (mapping.t !== sel.t || (mapping.s | 0) !== SQS || ui.tab !== 0 || (showMaster && SQS < 0) || view !== "main" || (l === ML_MAC ? T.type === 4 || !ui.mac || mapping.src >= nmacOf() : l === ML_MOD ? T.type === 3 || ui.side !== "mod" || mapping.src >= modN() : T.type === 3 || ui.side !== (l === ML_RND ? "rnd" : "exp"))) mapping = null;
}
// A press on a value while a source is being mapped: a drag sets how far the source moves it (none at all takes the
// mapping away), a click switches it off and on. far: how that is worded.
function mapHit(x, y, w, h, inst, param, nm, delta, far = pc, more = "", p = null) {
  const { layer, src } = mapping, sn = srcName(layer, src), m = mapFor(inst, param, layer, layer === ML_MOD ? src : -1), mine = m && m[3] === src, off = m && (m[4] & 1);
  let last = null;
  if (layer === ML_MAC && p && p.kind !== 0) {          // a value that moves in steps: the depth is a span of steps, its far end dragged a step at a time (9.8)
    const n = stepsOf(p), from = mine ? m[5] : p.v, f0 = Math.round(from * n), span = (a) => stepWords(p, from) + " TO " + stepWords(p, from + a);
    return hit(x, y, w, h, { tip: nm + (mine ? ": " + sn + " takes it from " + span(amtOf(m)) + (off ? ", switched off" : "") + ". Drag for the far end, a step at a time; back to where it stands to take the mapping away; click to switch it " + (off ? "on" : "off")
        : m ? ": it follows " + srcName(layer, m[3]) + ". Drag to give it to " + sn + " instead" : ". Drag to have " + sn + " take it a step at a time: up or right for later steps, down or left for earlier ones") + more,
      start: () => mine ? Math.round(amtOf(m) * n) : 0,
      drag: (d, k0) => {
        const far = Math.max(0, Math.min(n, f0 + k0 + Math.round((d.dx - d.dy) / 12))), a = (far - f0) / n;
        if (last !== null && Math.abs(a - last) < 1e-6) return;
        if (last === null && Math.abs(a - (mine ? amtOf(m) : 0)) < 1e-6) return;
        last = a; send("w_map", sel.t, inst, param, layer, src, 0, a);
      },
      end: () => { if (last !== null) say(Math.abs(last) < 1e-6 ? nm + " NO LONGER FOLLOWS " + sn + "." : sn + " TAKES " + nm + " FROM " + span(last) + "."); },
      click: () => {
        if (!mine) return say("DRAG " + nm + " TO HAVE " + sn + " MOVE IT.");
        send("w_map", sel.t, inst, param, layer, src, 3, off ? 1 : 0);
        say(sn + " TO " + nm + (off ? " IS ON AGAIN." : " IS SWITCHED OFF: IT IS KEPT, AND DOES NOTHING."));
      } });
  }
  return hit(x, y, w, h, { tip: nm + (mine ? ": " + sn + " moves it " + far(amtOf(m)) + (off ? ", switched off" : "") + ". Drag to change how far, back to nothing to take the mapping away; click to switch it " + (off ? "on" : "off")
      : m ? ": it follows " + srcName(layer, m[3]) + ". Drag to give it to " + sn + " instead" : ". Drag to have " + sn + " move it: up or right for more, down or left for less") + more,
    start: () => mine ? amtOf(m) : 0,
    drag: (d, v0) => { last = clamp(v0 + delta(d), -1, 1); send("w_map", sel.t, inst, param, layer, src, 0, last); },
    end: () => {
      if (last === null) return;
      if (Math.abs(last) < 0.01) return say(nm + " NO LONGER FOLLOWS " + sn + ".");
      if (layer === ML_RND && !mine && biWant.get(inst + ":" + src)) send("w_map", sel.t, inst, param, layer, src, 5, 1);     // the source was set both ways before it had anything: now it has
      say(sn + " MOVES " + nm + " " + far(last) + (layer === ML_MAC ? " FROM WHERE IT STOOD." : "."));
    },
    click: () => {
      if (!mine) return say("DRAG " + nm + " TO HAVE " + sn + " MOVE IT.");
      send("w_map", sel.t, inst, param, layer, src, 3, off ? 1 : 0);
      say(sn + " TO " + nm + (off ? " IS ON AGAIN." : " IS SWITCHED OFF: IT IS KEPT, AND DOES NOTHING."));
    } });
}
// A value that is not the hand's to turn as things stand: a source is being mapped, so a press gives the value to
// the source; or a macro holds it. Every control that turns a value asks here first, the ones with a drag of their
// own too (a sample's points, a handle on a picture). null: it is free. delta: how far a drag is, where not a knob's.
// mark: while a source is being mapped, a control it can reach is boxed in the source's colour, as a knob is boxed
// white (knobCell), so a number, a handle or a slider shows it can take the mapping too; false where the caller boxes it
function claimed(dv, p, x, y, w, h, nm, delta, mark = true) {
  if (!p) return null;
  if (mapping && lockStep < 0) {
    if (mark && mapCan(dv, p)) box(x - 1, y - 1, w + 2, h + 2, srcHue(mapping.layer, mapping.src));
    return { over: mapTurn(dv, p, x, y, w, h, nm, delta) };
  }
  const hb = heldBy(dv, p);
  if (hb < 0) return null;
  return { over: hit(x, y, w, h, { tip: nm + " " + p.text + ". " + macName(hb) + " holds it: turn that macro to move it. To move it by hand, switch the mapping off or take it away, in the list the macro's name opens",
    click: () => say(macName(hb) + " HOLDS " + nm + ": TURN THE MACRO.") }) };
}
// A picture, or a handle on one, that sets a value across and a value up and down, while a source is being mapped:
// the way the drag first goes says which of the two is given to the source. sw, sh: the dots a whole turn is.
function mapPic(x, y, w, h, dv, px, py, sw, sh, what) {
  const { layer, src } = mapping, sn = srcName(layer, src), inst = instOf(sel.t, dv), can = (p) => !!p && mapCan(dv, p);
  const mine = (p) => { const m = can(p) ? mapFor(inst, p.id, layer, layer === ML_MOD ? src : -1) : null; return m && m[3] === src ? m : null; }, both = can(px) && can(py);
  if (can(px) || can(py)) box(x - 1, y - 1, w + 2, h + 2, srcHue(layer, src));      // a picture the source can reach: boxed in its colour, as a knob is
  if (!can(px) && !can(py)) return hit(x, y, w, h, { tip: what + ". " + sn + " cannot be mapped to this. Escape ends mapping", click: () => say(sn + " CANNOT BE MAPPED TO THIS.") });
  const told = [px, py].filter(mine).map((p) => { const m = mine(p); return sn + " moves " + p.label + " " + pc(amtOf(m)) + (m[4] & 1 ? ", switched off" : ""); }).join("; ");
  let axis = 0, last = null;
  return hit(x, y, w, h, { tip: what + ". Drag " + (both ? "across to have " + sn + " move " + px.label + ", up and down for " + py.label : "to have " + sn + " move " + (can(px) ? px : py).label) + ". " + (told ? told + ". " : "") + "Click to switch what it moves here off and on",
    start: () => [mine(px) ? amtOf(mine(px)) : 0, mine(py) ? amtOf(mine(py)) : 0],
    drag: (d, v0) => {
      if (!axis) axis = !can(py) ? 1 : !can(px) ? 2 : Math.abs(d.dx) >= Math.abs(d.dy) ? 1 : 2;
      const p = axis === 1 ? px : py, a = clamp(axis === 1 ? v0[0] + d.dx / sw : v0[1] - d.dy / sh, -1, 1);
      last = { p, a }; send("w_map", sel.t, inst, p.id, layer, src, 0, a);
    },
    end: () => { if (last) say(Math.abs(last.a) < 0.01 ? last.p.label + " NO LONGER FOLLOWS " + sn + "." : sn + " MOVES " + last.p.label + " " + pc(last.a) + (layer === ML_MAC ? " FROM WHERE IT STOOD." : ".")); },
    click: () => {
      const ms = [px, py].map((p) => [p, mine(p)]).filter(([, m]) => m);
      if (!ms.length) return say("DRAG HERE TO HAVE " + sn + " MOVE " + [px, py].filter(can).map((p) => p.label).join(" OR ") + ".");
      const off = ms.every(([, m]) => m[4] & 1);
      ms.forEach(([p]) => send("w_map", sel.t, inst, p.id, layer, src, 3, off ? 1 : 0));
      say(sn + " TO " + ms.map(([p]) => p.label).join(" AND ") + (off ? " IS ON AGAIN." : " IS SWITCHED OFF."));
    } });
}
function mapTurn(dv, p, x, y, w, h, nm, delta) {        // a knob or a number, while a source is being mapped
  if (!mapCan(dv, p)) {
    const why = p.kind !== 0 && mapping.layer !== ML_MAC ? "Only a macro takes a value that moves in steps" : mapping.layer === ML_MAC ? "A macro reaches any smooth value of the track but its sequencer's"
      : mapping.layer === ML_MOD ? (dv >= DV_MOD1 ? "A modulator is moved only by one above it" : "A modulator reaches this track's own values, not the returns' or the sequencer's") : LAYN[mapping.layer].toLowerCase() + " reaches this track's own values, not the returns' or the sequencer's";
    return hit(x, y, w, h, { tip: nm + " " + p.text + ". " + why + ". Escape ends mapping", click: () => say(why.toUpperCase() + ".") });
  }
  return mapHit(x, y, w, h, instOf(sel.t, dv), p.id, nm, delta || ((d) => (d.dx - d.dy) / 110), pc, "", p);
}
// A mapped value's reach, as its knob draws it: a band outside the knob from lo to hi, and a white mark where the
// value stands now. The band shown is the layer being mapped, or the open strip's, or the macros' when they are open.
// A macro moves a value from where its lane on the timeline has it, while that plays (811): how far that is from where the macro alone would have it, so that its
// reach is drawn where it is heard (815). A step's lock is not moved by it
function laneBy(dv, p, m) {
  if ((m[4] & 1) || p.at || laneOf(engT(loT()), dv === 3 || (dv >= 52 && dv < 55) ? 0 : instOf(sel.t, dv) >>> 0, p.id) < 0) return 0;
  return p.v - (m[5] + (m[6] - m[5]) * ((mmOf().mac || [])[m[3]] || 0));
}
function bandOf(dv, p) {
  if (!model || !S || !mapsOf().length) return null;
  if (p.kind !== 0) {                                   // a value that moves in steps: only a macro takes one, over a span of steps (9.8)
    if (tr(sel.t).type === 4 || !((mapping && mapping.layer === ML_MAC) || (!mapping && ui.mac && macReach(dv)))) return null;
    const m = mapFor(instOf(sel.t, dv), p.id, ML_MAC);
    if (!m) return null;
    const off = m[4] & 1, mine = !!mapping && mapping.src === m[3], hue = srcHue(ML_MAC, m[3]), c = off ? DIM : mapping && !mine ? fade(hue, 0.5) : hue, by = laneBy(dv, p, m);
    return { lo: Math.min(m[5], m[6]) + by, hi: Math.max(m[5], m[6]) + by, c, now: null, mine, words: spanWords(p, m) };
  }
  const isKit = tr(sel.t).type === 2, inst = instOf(sel.t, dv), side = ui.side === "mod" ? ML_MOD : ui.side === "rnd" ? ML_RND : ui.side === "exp" ? ML_EXP : -1;
  const order = mapping ? [mapping.layer] : [side, tr(sel.t).type !== 4 && ui.mac && macReach(dv) ? ML_MAC : -1];
  for (const layer of order) {
    const m = layer < 0 ? null : layer === ML_MOD ? mapFor(inst, p.id, layer, mapping ? mapping.src : modSel()) || (mapping ? null : mapFor(inst, p.id, layer)) : mapFor(inst, p.id, layer);
    if (!m) continue;
    const off = m[4] & 1, bi = biOf(m), a = m[5], mine = !!mapping && mapping.src === m[3], hue = srcHue(layer, m[3]), c = off ? DIM : mapping && !mine ? fade(hue, 0.5) : hue;
    if (layer === ML_MAC) { const by = laneBy(dv, p, m); return { lo: Math.min(m[5], m[6]) + by, hi: Math.max(m[5], m[6]) + by, c, now: null, mine, words: pc(m[6] - m[5]) }; }
    const v = p.v;
    return { lo: bi ? v - Math.abs(a) : Math.min(v, v + a), hi: bi ? v + Math.abs(a) : Math.max(v, v + a), c, now: off ? null : clamp(v + a * srcNow(layer, m[3], bi)), mine, words: (bi ? "+-" : "") + (bi ? pc(Math.abs(a)).slice(1) : pc(a)) };
  }
  return null;
}
function band(x, y, n, md) {                            // round a knob of n dots at x, y
  const r = (n - 1) / 2, big = n >= 25, out = r + 0.6, m0 = out + 1, m1 = out + (big ? 3.3 : 2.3), pad = big ? 4 : 3, lo = clamp(md.lo) - 0.03, hi = clamp(md.hi) + 0.03;
  for (let py = -pad; py < n + pad; py++) for (let px = -pad; px < n + pad; px++) {
    const dx = px - r, dy = py - r, d = Math.hypot(dx, dy);
    if (d < m0 || d > m1) continue;
    const deg = Math.atan2(dx, -dy) * 180 / Math.PI, f = (deg + 135) / 270;
    if (Math.abs(deg) <= 140 && f >= lo && f <= hi) rect(x + px, y + py, 1, 1, md.c);
  }
  if (md.now !== null && md.now !== undefined) { const c = (-135 + 270 * md.now) * Math.PI / 180; for (let k = m0; k <= m1 + 0.3; k += 0.5) rect(x + Math.round(r + k * Math.sin(c)), y + Math.round(r - k * Math.cos(c)), 1, 1, INK); }
}
// a tab's picture, nine dots square: a die, a press, a knob
const TABI = {
  pct: ["##.....#.", "##....#..", ".....#...", "....#....", "...#.....", "..#......", ".#.....##", "#......##", "........."],      // CHANCE (docs/HARMONOSCOPE.md)
  rnd: [".#######.", "#.......#", "#.#...#.#", "#.......#", "#...#...#", "#.......#", "#.#...#.#", "#.......#", ".#######."],
  exp: ["....#....", "....#....", "....#....", ".#..#..#.", "..#.#.#..", "...###...", "....#....", ".........", "#########"],
  mac: ["..#####..", ".#.....#.", "#.....#.#", "#....#..#", "#...#...#", "#.......#", "#.......#", ".#.....#.", "..#####.."],
  lay: ["....#....", "..#####..", "#########", "..#####..", "#...#...#", ".##...##.", "#..###..#", ".##...##.", "...###..."],      // layers: a sheet with two more under it
  mod: [".........", ".##......", "#..#.....", "#..#.....", "#...#...#", ".....#..#", ".....#..#", "......##.", "........."],      // modulators: a wave
};
function sideTab(x, y, key, hue, on, live, tip, click, menu) {      // menu: its right-click list (the bar's rack list, 283)
  const over = hit(x, y, SBW - 4, 19, menu ? { tip, click, menu } : { tip, click });
  fillr(x, y, SBW - 4, 19, on ? hue : OFF);
  if (over) box(x, y, SBW - 4, 19, INK);
  TABI[key].forEach((row, r) => { for (let i = 0; i < 9; i++) if (row[i] === "#") rect(x + 2 + i, y + 5 + r, 1, 1, on ? PAPER : hue); });
  if (!on && live) rect(x + 10, y + 1, 2, 2, INK);      // put away, it still works: a dot says so
}
// At an instrument's right edge: a tab for each extra it comes with, one open at a time. glue: gluedPanel's.
function sideBar(x, y, h, inst, glue) {
  gluedPanel(x, y, SBW, h, GREY, glue);
  [["rnd", ML_RND, SRCC[0], "The randomizer", "Four random sources, each given a new number by every note; map one to a knob and that value lands somewhere new each time. It can also throw how hard a note is struck, and how late it sounds", "THE RANDOMIZER"],
   ["exp", ML_EXP, SRCC[2], "The expression mapper", "What the hand does to a note, mapped to this track's knobs: how hard it is struck, the pitch wheel, the mod wheel, pressure", "THE EXPRESSION MAPPER"],
   ["mod", ML_MOD, MOC[1], "The modulators", "Eight slots of LFOs, random lines and envelopes, each a number that moves by itself; map one to any knob of the track for how far it moves it", "THE MODULATORS"]].forEach(([key, layer, hue, name, what, loud], i) => {
    const on = ui.side === key, live = mapsOf().some((m) => (layer === ML_MOD || m[0] === inst) && m[2] === layer && !(m[4] & 1));
    sideTab(x + 2, y + 2 + i * 22, key, hue, on, live, name + ". " + what + (on ? ". Click to put it away" + (live ? ": what it does goes on" : "") : live ? ". Put away, and working. Click to open it" : ". Click to open it"), () => {
      if (mapping && mapping.layer !== ML_MAC) mapping = null;
      ui.side = on ? "" : key; keep();
      say(on ? loud + (key === "mod" ? " ARE PUT AWAY" + (live ? ": WHAT THEY DO GOES ON." : ".") : " IS PUT AWAY" + (live ? ": WHAT IT DOES GOES ON." : ".")) : key === "mod" ? modWords() : loud + " IS OPEN.");
    });
  });
}
function noteCell(inst, param, x, y, w) {               // how hard a note is struck, or how late it sounds: a line with the note as played in its middle, and how far a source throws it
  const vel = param === MP_VEL, nm = vel ? "VELOCITY" : "TIMING", m = mapFor(inst, param, ML_RND), on = !!mapping && mapping.layer === ML_RND, mine = on && m && m[3] === mapping.src;
  const off = m && (m[4] & 1), bi = m && (m[4] & 2), a = m ? m[5] : 0, hue = m ? (off ? DIM : SRCC[m[3]]) : GREY, px = (v) => x + Math.round(clamp(v) * (w - 1));
  const far = (q) => (q < 0 ? "-" : "+") + (vel ? Math.round(Math.abs(q) * 100) + " %" : Math.round(Math.abs(q) * LATE_MS) + " MS");
  const what = vel ? ". A random source makes each note harder or softer than it was played, up to twice as hard" : ". A random source makes each note of a clip sound late, up to " + LATE_MS + " milliseconds. A note is never early: one thrown that way lands on time, and a pad struck by hand sounds at once";
  const over = on ? mapHit(x - 2, y - 2, w + 4, 33, inst, param, nm, (d) => upOf(d) / ((w - 1) / 2), far, what)
    : hit(x - 2, y - 2, w + 4, 33, { tip: nm + (m ? ": RND " + (m[3] + 1) + " throws it " + far(a) + (off ? ", switched off" : "") : vel ? ": as played" : ": on the grid") + what + ". Press a source's MAP, then drag here" });
  text(x, y, nm, mine ? hue : over && on ? INK : DIM);
  rect(x, y + 12, w, 3, WELL);
  if (m) { const lo = bi ? 0.5 - Math.abs(a) / 2 : Math.min(0.5, 0.5 + a / 2), hi = bi ? 0.5 + Math.abs(a) / 2 : Math.max(0.5, 0.5 + a / 2); rect(px(lo), y + 11, px(hi) - px(lo) + 1, 5, hue); }
  rect(px(0.5), y + 9, 1, 9, INK);
  if (m && !off) rect(px(0.5 + a * srcNow(ML_RND, m[3], bi) / 2) - 1, y + 9, 3, 9, INK);
  text(x, y + 21, !m ? (vel ? "AS PLAYED" : "ON THE GRID") : (bi ? "+-" + far(a).slice(1) : far(a)), m ? hue : GREY);
  if (m && !mine) { const s = "RND " + (m[3] + 1); text(x + w - tw(s), y + 21, s, hue); }
}
function rndStrip(x, y, h, inst, glue) {                // the randomizer, glued to the bar
  const on = !!mapping && mapping.layer === ML_RND, by = y + DH + 4, rp = clamp(Math.floor((h - DH - 8) / 4), 26, 31);
  gluedPanel(x, y, rnW(), h, on ? SRCC[mapping.src] : GREY, glue);
  hit(x + 1, y + 1, rnW() - 2, h - 2, { tip: SQS >= 0     // (a strip's: its on steps are its notes, 248; the words here, not on the device: 252)
    ? "The randomizer. Each of its four sources is given a new number by every on step of " + (SQS === 2 ? "the master's clip. The master plays" : "this return's clip. A return plays") + " no notes, so it has no how hard or how late. Press a source's MAP, then drag a knob of " + (SQS === 2 ? "the master's" : "this return's") + " effects, MIX or modulators for how far that source moves it; click the knob to switch that off and on; Escape ends. UNI moves a value one way from where its knob stands, BI both ways about it"
    : "The randomizer. Each of its four sources is given a new number by every note this track plays. Press a source's MAP, then drag a knob of this track's devices for how far that source moves it; click the knob to switch that off and on; Escape ends. UNI moves a value one way from where its knob stands, BI both ways about it" });
  text(x + 6, y + 3, "RANDOM", INK);
  for (let i = 0; i < 4; i++) {
    const ry = by + i * rp, c = SRCC[i], n = mapsOf().filter((m) => m[2] === ML_RND && m[3] === i).length, me = on && mapping.src === i, bi = srcBi(inst, i);
    text(x + 8, ry, "RND " + (i + 1), c);
    if (n) text(x + RNC - 8 - tw(String(n)), ry, n, DIM);
    button(x + 8, ry + 9, 34, 13, "MAP", me, { tip: "Random source " + (i + 1) + ", which " + (n ? "moves " + n + (n > 1 ? " values" : " value") : "moves nothing yet") + (me ? ". Being mapped: click to end, or press Escape" : ". Click to map it: then drag a knob on this track"), click: () => mapSrc(ML_RND, i) }, c);
    button(x + 45, ry + 9, 31, 13, bi ? "BI" : "UNI", false, { tip: "Random source " + (i + 1) + (bi ? " reaches both ways about where a knob stands. Click for one way" : " reaches one way from where a knob stands. Click for both ways"),
      click: () => { biWant.set(inst + ":" + i, !bi); for (const d of new Set([inst, ...mapsOf().filter((m) => m[2] === ML_RND && m[3] === i).map((m) => m[0])])) send("w_map", sel.t, d, 0, ML_RND, i, 5, bi ? 0 : 1); say("RND " + (i + 1) + (bi ? " REACHES ONE WAY FROM WHERE A KNOB STANDS." : " REACHES BOTH WAYS ABOUT WHERE A KNOB STANDS.")); } }, bi ? INK : DIM);
    rect(x + 8, ry + 23, 68, rp >= 28 ? 3 : 2, WELL); rect(x + 8, ry + 23, Math.round(clamp(srcNow(ML_RND, i, false)) * 68), rp >= 28 ? 3 : 2, c);      // the number its newest note gave it
  }
  if (SQS >= 0) return;                                 // (a strip's: no EACH NOTE column; what it does is its help, 252)
  const x1 = x + RNC + 4;
  rect(x1 - 5, by, 1, 4 * rp - 6, GREY);
  text(x1, by, "EACH NOTE", INK);
  noteCell(inst, MP_VEL, x1, by + 14, RNW - RNC - 12); noteCell(inst, MP_TIME, x1, by + 52, RNW - RNC - 12);
}
function expStrip(x, y, h, inst, glue) {                // the expression mapper: each source mapped as a random one is
  const on = !!mapping && mapping.layer === ML_EXP, by = y + DH + 4, rp = clamp(Math.floor((h - DH - 8) / 4), 26, 31), w = EXW - 16, bh = rp >= 30 ? 5 : 3;
  gluedPanel(x, y, EXW, h, on ? SRCC[mapping.src] : GREY, glue);
  hit(x + 1, y + 1, EXW - 2, h - 2, { tip: "The expression mapper. What the hand does to a note of this track: how hard it is struck, the pitch wheel, the mod wheel and pressure. Press a source's MAP, then drag a knob of this track's devices for how far that source moves it; click the knob to switch that off and on; Escape ends. The pitch wheel moves a value both ways about where its knob stands" });
  text(x + 6, y + 3, "EXPRESSION", INK);
  for (let i = 0; i < 4; i++) {
    const ry = by + i * rp, c = SRCC[i], n = mapsOf().filter((m) => m[2] === ML_EXP && m[3] === i).length, me = on && mapping.src === i, bi = i === 1;
    const s = clamp(srcNow(ML_EXP, i, false)), at = Math.round(s * (w - 1)), rd = bi ? pc(2 * s - 1) : Math.round(s * 100) + " %", low = XSN[i].toLowerCase();
    text(x + 8, ry, XSN[i], c);
    if (n) text(x + EXW - 8 - tw(String(n)), ry, n, DIM);
    button(x + 8, ry + 9, 34, 13, "MAP", me, { tip: "The " + low + ", which " + (n ? "moves " + n + (n > 1 ? " values" : " value") : "moves nothing yet") + (me ? ". Being mapped: click to end, or press Escape" : ". Click to map it: then drag a knob on this track"), click: () => mapSrc(ML_EXP, i) }, c);
    text(x + EXW - 8 - tw(rd), ry + 12, rd, DIM);
    const over = hit(x + 6, ry + 22, w + 4, bh + 2, i === 0 ? { tip: "How hard this track's newest note was struck: " + rd }
      : { tip: "The " + low + ", " + rd + ". Drag to move it by hand, as a keyboard's would" + (bi ? "; let go and it springs back to the middle" : ""), start: () => s,
          drag: (d, v0) => send("w_expr", sel.t, i, clamp(v0 + d.dx / (w - 1))), end: () => { if (bi) send("w_expr", sel.t, i, 0.5); } });
    rect(x + 8, ry + 23, w, bh, WELL);
    if (bi) { const mid = (w - 1) >> 1; rect(x + 8 + Math.min(mid, at), ry + 23, Math.abs(at - mid) + 1, bh, fade(c, 0.55)); } else rect(x + 8, ry + 23, at + 1, bh, fade(c, 0.55));
    rect(x + 8 + at - (over && i ? 1 : 0), ry + 22, over && i ? 3 : 1, bh + 2, over && i ? INK : c);
  }
}
// ---------------------------------------------------------------- the modulators (docs/DEVICES-PLAN.md 1.2, 3)
// The side bar's fourth tab, on every instrument (pictures 09, 10 and 12): the track's eight slots down the left,
// and the chosen one's panel beside them: its picture, its kind's shapes, its knobs, its MAP and what it reaches.
// A modulator is one number for the track that moves by itself; a value mapped to it is what its knob says plus the
// mapping's depth times that number. MAP works as the randomizer's: drag any knob of the track for the depth.
const NMOD = 8, DV_MOD1 = 23, MDW = 240, MOK = ["", "LFO", "RANDOM", "ENVELOPE"], MOSH = ["", "LFO", "RND", "ENV"], MOC = ["", "#5ed46c", "#f25fa7", "#f2c230"];
const MOPOL = [0, 9, 8, 10];                            // each kind's POLARITY, by id
const modDev = (i, t = sel.t) => SQS >= 0 && t === sel.t ? ((model && model.devices) || []).find((d) => d.role === "smod" && d.at === 8 * SQS + i) || null : model && model.tracks[t] ? find(model.tracks[t].devices, "mod", i) : null;
const modDv = (i) => (SQS >= 0 ? 64 + 8 * SQS + i : DV_MOD1 + i);     // a modulator's device number: a track's slot, or a strip's (248)
const modKind = (i, t = sel.t) => { const d = modDev(i, t), y = d && CAT ? CAT.byType.get(d.type) : null; return y ? y.kind : 0; };
const modN = (t = sel.t) => { let n = 0; while (n < NMOD && modDev(n, t)) n++; return n; };
const modName = (i, t = sel.t) => (MOK[modKind(i, t)] || "SLOT") + " " + (i + 1);
const modOn = (i) => { const d = modDev(i); return !!d && d.on !== 0 && d.on !== false; };
const modUp = (i) => { const p = modp[i] && modp[i].get(MOPOL[modKind(i)]); return !!p && val(p) === 1; };
const modView = (i) => { const m = S && (SQS >= 0 ? S.smv : S.mv); return m && m.length >= 32 ? m.subarray(i * 4, i * 4 + 4) : null; };
const modOut = (i) => { const v = modView(i); return v ? v[0] / 127.5 - 1 : 0; };
const modSel = () => Math.max(0, Math.min(Math.max(0, modN() - 1), ui.modSel | 0));
const modHist = new Map();                              // RANDOM's line as it was, a few seconds of it, for its picture
const modWords = () => { const n = modN(); return "THE MODULATORS ARE OPEN: " + (n ? n + " OF 8" + (n ? ", " + modName(modSel()) + " CHOSEN." : ".") : "NONE YET. CLICK A + TO ADD ONE."); };
function modAdd(kind) {
  const n = modN();
  if (n >= NMOD) return say("A TRACK HOLDS EIGHT MODULATORS, WHICH IS ALL IT HOLDS.");
  send("w_mod", sel.t, 1, -1, kind); ui.modSel = n; keep();
  say(MOK[kind] + " " + (n + 1) + " ADDED. PRESS ITS MAP, THEN DRAG A KNOB OF THE TRACK.");
}
const modAddMenu = (x, y) => openMenu(x, y, "ADD A MODULATOR", [1, 2, 3].map((k) => ({ label: MOK[k], tip: ["", "A wave: sine, triangle, saw, ramp, square, sample and hold or smooth, free in Hz or on the clock", "A line that moves by chance: stepped, gliding, drifting, or a new value each note", "Run by the track's notes: ADSR, AHR or ADHSR, each note, after silence, or again and again"][k], pick: () => modAdd(k) })));
function modFollow(from, to) {                          // a modulator moved while one is being mapped: the mapping goes on with the same one
  if (!mapping || mapping.layer !== ML_MOD) return;
  if (mapping.src === from) mapping.src = to;
  else if (mapping.src === to) mapping.src = from;
}
function modSlotMenu(i, x, y) {                         // a slot's right-click list
  const n = modN(), nm = modName(i), on = modOn(i), t = sel.t;
  openMenu(x, y, nm, [
    { label: "MAP", tip: "Map " + nm + ": then drag any knob of the track for how far it moves it", pick: () => { ui.modSel = i; mapSrc(ML_MOD, i); } },
    { label: "SAVE AS A PRESET", tip: "The settings of " + nm + " kept under a name as yours: in the browser for any project. Dragging it into the browser does the same", pick: () => savePresetAsk(96 + i) },
    { label: on ? "SWITCH OFF" : "SWITCH ON", tip: on ? "It is kept, with what follows it, and gives nothing" : "It moves what follows it again", pick: () => { send("w_mod", t, 3, i, on ? 0 : 1); say(nm + (on ? " IS SWITCHED OFF: WHAT FOLLOWS IT STANDS STILL." : " IS ON AGAIN.")); } },
    ...[1, 2, 3].filter((k) => k !== modKind(i)).map((k) => ({ label: "REPLACE WITH " + MOK[k], tip: "A new " + MOK[k] + " in this slot. What followed " + nm + " lets go", pick: () => { send("w_mod", t, 0, i, k); say(nm + " REPLACED WITH " + MOK[k] + ". WHAT FOLLOWED IT LET GO."); } })),
    ...(i > 0 ? [{ label: "MOVE UP", tip: "One slot up. What it moves goes with it; one above it can no longer move it", pick: () => { send("w_mod", t, 2, i, i - 1); ui.modSel = i - 1; modFollow(i, i - 1); say(nm + " MOVED UP TO SLOT " + i + "."); } }] : []),
    ...(i < n - 1 ? [{ label: "MOVE DOWN", tip: "One slot down. What it moves goes with it", pick: () => { send("w_mod", t, 2, i, i + 1); ui.modSel = i + 1; modFollow(i, i + 1); say(nm + " MOVED DOWN TO SLOT " + (i + 2) + "."); } }] : []),
    { label: "REMOVE", tip: "Taken out, with what follows it. Undo brings both back", pick: () => { if (mapping && mapping.layer === ML_MOD) mapping = null; send("w_mod", t, 0, i, 0); if ((ui.modSel | 0) >= i && (ui.modSel | 0) > 0) ui.modSel = (ui.modSel | 0) - 1; keep(); say(nm + " REMOVED, WITH WHAT FOLLOWED IT."); } },
  ]);
}
// a knob's right-click: MAP TO MACRO, which lists the track's macros (7.4), and MODULATE WITH .. the track's modulators
function macroMenu(dv, p, pt) {
  const inst = instOf(sel.t, dv), nm = p.label, n = nmacOf(), held = mapsOf().find((m) => m[0] === inst && m[1] === p.id && m[2] === ML_MAC);
  openMenu(pt.x, pt.y, "MAP " + fitw(nm, 80) + " TO", Array.from({ length: n }, (_, i) => {
    const mine = held && held[3] === i, mn = macName(i), far = p.v < 0.5 ? 1 - p.v : -p.v;
    return { label: mn, on: mine, tip: mine ? mn + " holds " + nm + ". Click to let it go" : held ? nm + " follows " + macName(held[3]) + ". Click to give it to " + mn + " instead" : mn + " moves " + nm + " from where it stands to the far end of its range: map " + mn + " and drag the knob for another reach",
      pick: () => { if (mine) { send("w_map", sel.t, inst, p.id, ML_MAC, i, 4, 0); return say(nm + " NO LONGER FOLLOWS " + mn + "."); }
        send("w_map", sel.t, inst, p.id, ML_MAC, i, 0, far); if (!ui.mac) { ui.mac = true; keep(); } say(mn + " MOVES " + nm + " FROM WHERE IT STOOD."); } };
  }));
}
// ADD AN AUTOMATION LANE (or SHOW ITS AUTOMATION LANE) at the head of a value's right-click (docs/ARRANGER-STRIPS-SPEC.md 5, audit
// 528): the lane of this value on the timeline of the track (or the return or the master) shown, added or shown, and ARRANGE
// up. The mixer's values by the lanes' own numbers (the device 0); a value a step cannot lock has none
function laneRow(dv, p) {
  if (!p || !p.lock || !model) return [];
  const t = showMaster && strip >= 0 ? 8 + strip : sel.t, s = t - 8;
  let inst = 0, value = "";
  if (t >= 8) {
    if (dv === 52 + s) { if (!rowMix(t).includes(p.id)) return []; value = ALN[p.id]; }      // (a strip's MIX: its level and pan, the master's level)
    else { const P0 = stripPlaces(s).find((q) => q.dv === dv); if (!P0 || !P0.dev) return []; inst = P0.dev.id >>> 0; }
  } else if (dv === 3) { if (p.id > 3) return []; value = ALN[p.id]; }      // (the mixer: level, pan and the sends, by the lanes' numbers)
  else inst = instOf(t, dv) >>> 0;
  if (!value) { const dev = laneDevOf(t < 8 ? t : -1 - s, inst), type = laneType(dev); if (!type) return []; value = (laneDev({ dev, type }) + " " + (p.name || p.label)).toUpperCase(); }
  const has = laneOf(t, inst, p.id) >= 0;
  return [{ label: has ? "SHOW ITS AUTOMATION LANE" : "ADD AN AUTOMATION LANE", tip: (has ? "Show the lane of " : "A lane for ") + value + " on the timeline of " + rowName(t) + ", in ARRANGE",
    pick: () => { if (!arrange) setArrange(true); arrAddLane(t, inst, p.id, value); } }, { sep: true }];
}
function modWithMenu(dv, p, pt) {
  const lane = laneRow(dv, p);
  const n = modN(), inst = instOf(sel.t, dv), nm = p.label, T = model.tracks[sel.t];
  const cap = p.kind !== 0 ? 0 : dv >= DV_MOD1 ? Math.min(n, dv - DV_MOD1) : n, reach = dv !== 1 && !(dv >= 6 && dv <= 9) && dv !== 16 && dv !== 17 && !(dv === 2 && T.type === 3);
  const mac = !!inst && T.type !== 4 && macReach(dv) ? [{ label: "MAP TO MACRO", tip: "The track's macros: one of them holds " + nm + " and moves it", pick: () => setTimeout(() => macroMenu(dv, p, pt), 0) }] : [];
  // Alt's action, for a finger that has no Alt: the value's lock off the chosen steps
  const all = lockStep < 0 ? parLane(dv, p) : null;      // no step chosen: its locks on every step of the clip
  const alt = lockStep >= 0 && p.lock ? [{ label: "REMOVE LOCK", tip: "Take " + nm + "'s lock off " + lockWords().toLowerCase() + ". Alt-click does the same", pick: () => unlockPar(dv, p) }, { sep: true }]
    : all ? [{ label: "REMOVE ALL LOCKS", tip: "Take " + nm + "'s lock off every step of " + clipName(sel.t, sel.c) + ": " + all.locks.size + (all.locks.size > 1 ? " steps" : " step") + ". With a step chosen, only that step's\n- Undo puts them back", pick: () => unlockAll(dv, p) }, { sep: true }] : [];
  if (!inst || (!reach && !mac.length)) return alt.length || lane.length ? openMenu(pt.x, pt.y, fitw(nm, 80), [...lane, ...alt.slice(0, 1)].filter((it, i, a) => !(it.sep && i === a.length - 1))) : undefined;
  if (!reach || p.kind !== 0) return mac.length || alt.length || lane.length ? openMenu(pt.x, pt.y, fitw(nm, 80), [...lane, ...alt, ...mac].filter((it, i, a) => !(it.sep && i === a.length - 1))) : undefined;
  const items = Array.from({ length: cap }, (_, i) => {
    const m = mapFor(inst, p.id, ML_MOD, i), sn = modName(i);
    return { label: sn + (m ? "  " + pc(m[5]) : ""), on: !!m, tip: m ? sn + " moves " + nm + " " + pc(m[5]) + ". Click to take that away" : "Have " + sn + " move " + nm + " by half its turn: drag the knob while " + sn + " is mapped for another depth",
      pick: () => { send("w_map", sel.t, inst, p.id, ML_MOD, i, m ? 4 : 0, m ? 0 : 0.5); say(m ? nm + " NO LONGER FOLLOWS " + sn + "." : sn + " MOVES " + nm + " +50 %."); } };
  });
  if (!items.length) items.push({ label: "OPEN THE MODULATORS", tip: "This track has no modulator yet: the track bar's second tab holds them", pick: () => { ui.side = "mod"; keep(); say(modWords()); } });
  openMenu(pt.x, pt.y, alt.length ? fitw(nm, 80) : "MODULATE " + fitw(nm, 80) + " WITH", [...lane, ...alt, ...mac, ...items]);
}
// LFO: one cycle of its wave as SHAPE and BEND make it, the dot where it is now
function lfoAt(shape, bend, p) {
  if (shape !== 4 && bend) p = Math.pow(p, Math.pow(4, -bend));
  const SH = [0.7, -0.4, 0.2, -0.9, 0.5, -0.1, 0.85, -0.6];
  switch (shape) {
    case 1: return p < 0.5 ? 4 * p - 1 : 3 - 4 * p;
    case 2: return 1 - 2 * p;
    case 3: return 2 * p - 1;
    case 4: return p < 0.5 + 0.45 * bend ? 1 : -1;
    case 5: return SH[Math.min(7, Math.floor(p * 4))];
    case 6: { const k = Math.min(3, Math.floor(p * 4)), f = p * 4 - k; return SH[k] + (SH[k + 1] - SH[k]) * (1 - Math.cos(Math.PI * f)) / 2; }
    default: return Math.sin(2 * Math.PI * p);
  }
}
function modPic(x, y, w, h, i, dv, c) {
  const k = modKind(i), M = modp[i], P = (id) => M.get(id), v = modView(i), on = modOn(i), ink = on ? c : GREY;
  well(x, y, w, h, on ? c : GREY);
  const ix = x + 2, iy = y + 2, iw = w - 4, ih = h - 4, ym = (u) => iy + Math.round((1 - (u + 1) / 2) * (ih - 1));
  if (k === 1) {                                        // LFO
    const shape = val(P(0)), bend = P(6) ? P(6).v * 2 - 1 : 0, ph = P(4) ? P(4).v : 0, dep = P(5) ? P(5).v : 1, up = modUp(i);
    const at = (u) => { const s0 = lfoAt(shape, bend, (u + ph) % 1); return up ? (s0 + 1) * dep - 1 : s0 * dep; };      // as drawn: UP ONLY stands on the floor
    let py = null;
    for (let u = 0; u < iw; u++) { const yy = ym(at(u / iw)); if (py !== null) rect(ix + u, Math.min(py, yy), 1, Math.abs(py - yy) + 1, ink); py = yy; }
    if (v && on) { const px = ix + Math.round((v[2] / 255) * (iw - 1)), py2 = ym(up ? modOut(i) * 2 - 1 : modOut(i)); rect(px - 1, py2 - 1, 3, 3, INK); }
  } else if (k === 2) {                                 // RANDOM: what it made, scrolling
    const key = sel.t + ":" + i, H = modHist.get(key) || Object.assign([], { at: performance.now() }), tn = performance.now();
    const k2 = Math.min(iw, Math.floor((tn - H.at) / 25));        // one point each 25 ms, however often the page is drawn
    if (k2 > 0) { H.at += k2 * 25; for (let j = 0; j < k2; j++) H.push(modOut(i)); if (H.length > iw) H.splice(0, H.length - iw); }
    if (tn - H.at > 1000) H.at = tn;
    modHist.set(key, H);
    const up = modUp(i);
    let py = null;
    H.forEach((u, j) => { const yy = ym(up ? u * 2 - 1 : u), xx = ix + iw - H.length + j; rect(xx, py === null ? yy : Math.min(py, yy), 1, py === null ? 1 : Math.abs(py - yy) + 1, ink); py = yy; });
    if (H.length) rect(ix + iw - 2, py - 1, 3, 3, INK);
  } else if (k === 3) {                                 // ENVELOPE: its corners, the dot where it is
    const type = val(P(0)), sp = (id) => 0.12 + 0.88 * (P(id) ? P(id).v : 0), su = P(4) ? P(4).v : 0.5, held = P(3) && P(3).v >= 0.999;
    const segs = [["A", 1, 1], ...(type !== 1 ? [["D", 2, su]] : []), ...(type !== 0 && !(type === 2 && held) ? [["H", 3, type === 1 ? 1 : su]] : []), ...(type !== 1 && (type === 0 || held) ? [["S", -1, su]] : []), ["R", 5, 0]];
    const tot = segs.reduce((a, [, id]) => a + (id < 0 ? 0.6 : sp(id)), 0), pts = [[0, 0]];
    let ax = 0;
    segs.forEach(([, id, lvl]) => { ax += (id < 0 ? 0.6 : sp(id)) / tot; pts.push([ax, lvl]); });
    const lvAt = (u) => { for (let j = 1; j < pts.length; j++) if (u <= pts[j][0]) { const [x0, y0] = pts[j - 1], [x1, y1] = pts[j]; return y0 + (y1 - y0) * ((u - x0) / Math.max(1e-6, x1 - x0)); } return 0; };
    area(ix, iy, iw, ih, lvAt, ink);
    const corner = (j) => [ix + Math.round(pts[j][0] * (iw - 1)), iy + Math.round((1 - pts[j][1]) * (ih - 1))];
    segs.forEach(([nm, id], j) => {                     // a corner to drag: across for its time; the decay's up and down for the sustain
      if (id < 0) return;
      const [cx, cy] = corner(j + 1), p = P(id), ps = P(4);
      if (!p) return;
      const over = !mapping && hit(cx - 3, cy - 3, 7, 7, { tip: p.label + " " + p.text + (nm === "D" && type !== 1 ? ", sustain " + (ps ? ps.text : "") + ". Drag across for the decay, up and down for the sustain" : ". Drag across to change it"),
        start: () => [p.v, ps ? ps.v : 0], drag: (d, v0) => { setPar(dv, p, v0[0] + d.dx / 80); if (nm === "D" && ps && type !== 1) setPar(dv, ps, v0[1] - d.dy / (ih - 1)); } });
      box(cx - 2, cy - 2, 5, 5, over ? INK : ink);
    });
    if (v && on && v[1]) {                              // the dot: along its stage by its level
      const lvl = v[3] / 255, st = v[1], seg = st === 1 ? "A" : st === 2 ? "D" : st === 3 ? "H" : st === 4 ? "S" : "R", j = segs.findIndex(([nm]) => nm === seg) + 1;
      if (j > 0) {
        const [x0, y0] = pts[j - 1], [x1, y1] = pts[j], f = st === 3 || st === 4 ? 0.5 : Math.abs(y1 - y0) > 1e-4 ? clamp((lvl - y0) / (y1 - y0)) : 0.5;
        rect(ix + Math.round((x0 + (x1 - x0) * f) * (iw - 1)) - 1, iy + Math.round((1 - lvl) * (ih - 1)) - 1, 3, 3, INK);
      }
    }
  }
  if (!on) text(x + w - 4 - tw("OFF"), y + 3, "OFF", DIM);
}
function modStrip(x, y, h, glue) {                      // glued to the bar: the slots, and the chosen one
  const t = sel.t, n = modN(), i = modSel(), k = n ? modKind(i) : 0, c = MOC[k] || DIM, dv = modDv(i), M = modp[i], P = (id) => M.get(id);
  const on = !!mapping && mapping.layer === ML_MOD, by = y + DH + 4;
  gluedPanel(x, y, MDW, h, on ? srcHue(ML_MOD, mapping.src) : GREY, glue);
  const mh = n ? helpText("mod:" + ["", "lfo", "modrandom", "envelope"][k]) : "";      // the chosen one's help (web/js/help.js), else the strip's own words
  hit(x + 1, y + 1, MDW - 2, h - 2, { tip: mh ? "MODULATORS > " + MOK[k] + "\n" + mh : "The modulators. Each is a number that moves by itself: an LFO's wave, a random line, an envelope the track's notes run. Click a + to add one; click one to show it; right-click one for its list. Press its MAP, then drag any knob of the track (the instrument, its pads, the effects, the MIDI effects, the mix, a modulator below it) for how far it moves it; Escape ends. Right-click any knob to MODULATE it WITH one" });
  text(x + 6, y + 3, "MODULATORS", INK);
  const lx = x + 5, lw = 64;
  for (let j = 0; j < NMOD; j++) {
    const ly = by + j * 12, kj = j < n ? modKind(j) : 0, cj = MOC[kj] || DIM, me = j === i && n > 0, onj = j < n && modOn(j);
    if (j < n) {
      const over = hit(lx, ly, lw, 11, { tip: modName(j) + (onj ? "" : ", switched off") + (me ? ", shown. Right-click for its list: MAP, SAVE AS A PRESET, SWITCH OFF, REPLACE, MOVE, REMOVE" : ". Click to show it; right-click for its list") + "; drag it into the browser to save it as a preset of yours",
        click: () => { ui.modSel = j; keep(); say(modName(j) + (onj ? "." : ", SWITCHED OFF.") + " IT MOVES " + mapRows(ML_MOD, j).length + "."); }, menu: (pt) => modSlotMenu(j, pt.x, pt.y),
        drag: () => { carryUp({ label: modName(j), save: true }); }, end: () => { carryLetGo(); }, drop: () => mouse.x < BWID ? savePresetAsk(96 + j) : say("LET " + modName(j) + " GO OVER THE BROWSER TO SAVE IT AS A PRESET OF YOURS.") });      // (dragged into the browser: a preset, 9.3)
      fillr(lx, ly, lw, 11, me ? (onj ? cj : GREY) : OFF);
      if (over) box(lx, ly, lw, 11, INK);
      text(lx + 4, ly + 2, (j + 1) + " " + MOSH[kj], me ? PAPER : onj ? cj : GREY);
      const mc = mapRows(ML_MOD, j).length;
      if (mc) text(lx + lw - 4 - tw(String(mc)), ly + 2, String(mc), me ? PAPER : DIM);
    } else {
      const over = hit(lx, ly, lw, 11, { tip: j === n ? "Slot " + (j + 1) + ", empty. Click to add an LFO, a random line or an envelope" : "Slot " + (j + 1) + ", empty. Click to add a modulator: it goes into slot " + (n + 1), click: () => modAddMenu(mouse.x, mouse.y) });
      fillr(lx, ly, lw, 11, over ? OFF : PANEL);
      text(lx + 4, ly + 2, (j + 1) + " +", over ? INK : GREY);
    }
  }
  const rx = x + lw + 10, rw = MDW - lw - 16;
  if (!n) { ["NO MODULATOR YET.", "CLICK A + TO ADD", "AN LFO, A RANDOM", "LINE OR AN", "ENVELOPE."].forEach((l, j) => text(rx, by + 4 + j * 10, l, DIM)); return; }
  text(rx, by, fitw((i + 1) + " " + MOK[k], rw - 40), c);
  button(rx + rw - 34, by - 2, 34, 11, "MAP", on && mapping.src === i, { tip: modName(i) + (on && mapping.src === i ? " is being mapped: drag any knob of the track for how far it moves it. Click to end, or press Escape" : ". Click to map it: then drag any knob of the track"), click: () => mapSrc(ML_MOD, i) }, c);
  modPic(rx, by + 11, rw, 30, i, dv, c);
  const cy = by + 44, ky = by + 58, ny = by + 93, cw4 = Math.floor(rw / 4);
  if (k === 1) {
    choice(rx, cy, rw, dv, P(0), ["SIN", "TRI", "SAW", "RMP", "SQR", "S&H", "SMO"]);
    const clock = val(P(1)) === 1;
    knobCell(dv, clock ? P(3) : P(2), rx, ky, "RATE", cw4); knobCell(dv, P(5), rx + cw4, ky, "DEPTH", cw4); knobCell(dv, P(4), rx + 2 * cw4, ky, "PHASE", cw4); knobCell(dv, P(8), rx + 3 * cw4, ky, "FADE", cw4);
    numCell(dv, P(1), rx, ny + 8, cw4 - 2, "SYNC", c); knobCell(dv, P(6), rx + cw4, ny, "BEND", cw4); numCell(dv, P(7), rx + 2 * cw4, ny + 8, cw4 - 2, "RETRIG", c); numCell(dv, P(9), rx + 3 * cw4, ny + 8, cw4 - 2, "POL", c);      // (the row under the drawn one, smooth values as knobs: 11.14)
  } else if (k === 2) {
    choice(rx, cy, rw, dv, P(0), ["STEP", "GLIDE", "DRIFT", "NOTE"]);
    const clock = val(P(1)) === 1;
    knobCell(dv, clock ? P(3) : P(2), rx, ky, "RATE", cw4, val(P(0)) === 3 ? "NOTE: a new value with each note" : ""); knobCell(dv, P(4), rx + cw4, ky, "SMOOTH", cw4); knobCell(dv, P(5), rx + 2 * cw4, ky, "DEPTH", cw4);
    { const sd = P(7); if (sd) knobCell(dv, val(sd) ? sd : { ...sd, text: "NEW" }, rx + 3 * cw4, ky, "SEED", cw4, "", 13, "SEED: NEW a new run each time; 1 to 99 the same run each time Play starts"); }      // (SEED the drawn knob with NEW: 11.12, 11.14)
    knobCell(dv, P(6), rx, ny, "SPREAD", cw4); numCell(dv, P(1), rx + cw4, ny + 8, cw4 - 2, "SYNC", c); numCell(dv, P(8), rx + 2 * cw4, ny + 8, 2 * cw4 - 2, "POLARITY", c);
  } else if (k === 3) {
    const type = val(P(0)), ids = type === 0 ? [1, 2, 4, 5] : type === 1 ? [1, 3, 5] : [1, 2, 3, 4, 5], cw = Math.floor(rw / ids.length), L = { 1: "A", 2: "D", 3: "H", 4: "S", 5: "R" };
    { let bx = rx; ["ADSR", "AHR", "ADHSR"].forEach((wd, j) => { const bw = tw(wd) + 8; button(bx, cy, bw, 10, wd, type === j, { tip: "TYPE " + wd, click: () => setInt(dv, P(0), j), menu: pmenu(dv, P(0)) }, c); bx += bw + 1; });
      const tr = P(9), tw2 = ["NOTE", "LEGATO", "LOOP"][val(tr)] || "NOTE", over = hit(bx + 8, cy, tw(tw2) + 2, 10, { tip: "TRIGGER: " + tw2 + ". Click for the list", click: () => openMenu(mouse.x, mouse.y, "TRIGGER", ["NOTE", "LEGATO", "LOOP"].map((wd, j) => ({ label: wd, on: j === val(tr), pick: () => setInt(dv, tr, j) }))), menu: pmenu(dv, tr) });
      text(bx + 8, cy + 2, tw2, over ? INK : c); lockSign(tr, bx + 12 + tw(tw2), cy + 1); }      // (TRIG is the drawn word NOTE beside the type row, clicked for its list: 11.12, 11.14)
    ids.forEach((id, j) => knobCell(dv, P(id), rx + j * cw, ky, L[id], cw));
    knobCell(dv, P(7), rx, ny, "DEPTH", cw4); knobCell(dv, P(6), rx + cw4, ny, "CURVE", cw4); knobCell(dv, P(8), rx + 2 * cw4, ny, "VEL", cw4); numCell(dv, P(10), rx + 3 * cw4, ny + 8, cw4 - 2, "POL", c);
  }
  // what it reaches, and how far: click one to switch it off and on, right-click to take it away
  const rows = mapRows(ML_MOD, i), ty = ny + 37, room = Math.max(1, Math.floor((y + h - 4 - ty) / 9));
  if (!rows.length) text(rx, ty, fitw("MOVES NOTHING YET: PRESS MAP", rw), DIM);
  rows.slice(0, room).forEach((row, j) => {
    const m = row.m, off = m[4] & 1, ry = ty + j * 9, amt = pc(m[5]), nm = row.where + " " + row.value;
    const over = hit(rx, ry - 1, rw, 9, { tip: modName(i) + " moves " + row.value + " of " + row.where + " " + amt + (off ? ", switched off" : "") + ". Click to switch it " + (off ? "on" : "off") + "; right-click to take it away",
      click: () => { send("w_map", t, m[0], m[1], ML_MOD, i, 3, off ? 1 : 0); say(modName(i) + " TO " + nm + (off ? " IS ON AGAIN." : " IS SWITCHED OFF.")); },
      menu: () => { send("w_map", t, m[0], m[1], ML_MOD, i, 4, 0); say(nm + " NO LONGER FOLLOWS " + modName(i) + "."); } });
    text(rx, ry, fitw(nm, rw - tw(amt) - 6), off ? GREY : over ? INK : DIM);
    text(rx + rw - tw(amt), ry, amt, off ? GREY : c);
  });
  if (rows.length > room) text(rx + rw - tw("+" + (rows.length - room)), ty - 10, "+" + (rows.length - room), DIM);
}
// A track's macros, at its instrument's left as in Live's rack (a kit's, and since devices group 4 every track's). The bar:
// the tab that opens them and, under it, two more and two fewer; a kit's has its pads' layers' tab as well.
// The track bar, at the chain's far left (docs/DEVICES-PLAN.md 9.2): what is the track's, top to bottom MACROS,
// MODULATORS, EXPRESSION and RANDOM, each folding out beside it, one open at a time, each reaching every device of the
// track. The bar itself is the track as a rack (9.3): a click chooses the whole track, a drag into the browser saves it
// as a rack, a rack dropped on it loads, and its right-click saves, loads and names it.
const trackStrip = () => ui.mac ? "mac" : T_SIDES.includes(ui.side) && tr(sel.t).type !== 3 ? ui.side : "";
const T_SIDES = ["mod", "exp", "rnd"];
const macWide = () => SBW - 1 + (ui.mac ? macW(nmacOf()) - 1 : trackStrip() === "rnd" ? RNW - 1 : trackStrip() === "exp" ? EXW - 1 : trackStrip() === "mod" ? MDW - 1 : 0);
function trackOpen(key) {                               // one of the bar's four opened, or put away; the others put away
  const was = trackStrip();
  if (mapping && (key === "mac" ? mapping.layer === ML_MAC : mapping.layer !== ML_MAC)) mapping = null;
  ui.mac = key === "mac" && was !== "mac";
  ui.side = key !== "mac" && was !== key ? key : "";
  keep();
}
function macBar(x, y, h, glue) {
  const t = sel.t, n = nmacOf(), open = !!ui.mac, live = mapsOf().some((m) => m[2] === ML_MAC && !(m[4] & 1)), isKit = tr(t).type === 2, own = "track";
  gluedPanel(x, y, SBW, h, seldev === "track" ? tcol(t) : GREY, glue);
  rackHit(x, y, SBW, h, t);                             // the bar itself: the track as a rack (under its tabs)
  sideTab(x + 2, y + 2, "mac", MACC, open, live, "The track's macros. A macro is one knob that moves any number of knobs of the track, each between a MIN and a MAX of its own: the instrument's" + (isKit ? ", a pad's, its routing's and sends" : "") + ", every effect's, every MIDI effect's, the modulators' and the mix's. Over a lane on the timeline it moves the value from where the lane has it" + (open ? ". Click to put them away" + (live ? ": they go on working" : "") : live ? ". Put away, and working. Click to open them" : ". Click to open them"), () => {
    trackOpen("mac");
    say(open ? "THE TRACK'S MACROS ARE PUT AWAY" + (live ? ": THEY GO ON WORKING." : ".") : "THE TRACK'S MACROS ARE OPEN: " + n + " OF 16.");
  }, () => rackBarMenu(t));                             // (a right-click on any tab: the bar's rack list; the tabs cover the bar, 283)
  if (tr(t).type !== 3) {                               // (an audio track: its macros alone, as before: nothing else of these reaches a sound player)
    const inst = instOf(t, 2);
    [["mod", ML_MOD, MOC[1], "The track's modulators", "Eight slots of LFOs, random lines and envelopes, each a number that moves by itself; map one to any knob of any device of the track for how far it moves it", "THE TRACK'S MODULATORS"],
     ["exp", ML_EXP, SRCC[2], "The track's expression mapper", "What the hand does to a note, mapped to any knob of any device of the track: how hard it is struck, the pitch wheel, the mod wheel, pressure", "THE TRACK'S EXPRESSION MAPPER"],
     ["rnd", ML_RND, SRCC[0], "The track's randomizer", "Four random sources, each given a new number by every note; map one to any knob of any device of the track and that value lands somewhere new each time. It can also throw how hard a note is struck, and how late it sounds", "THE TRACK'S RANDOMIZER"]].forEach(([key, layer, hue, name, what, loud], i) => {
      const on = trackStrip() === key, liveS = mapsOf().some((m) => m[2] === layer && !(m[4] & 1));
      sideTab(x + 2, y + 24 + i * 22, key, hue, on, liveS, name + ". " + what + (on ? ". Click to put it away" + (liveS ? ": what it does goes on" : "") : liveS ? ". Put away, and working. Click to open it" : ". Click to open it"), () => {
        trackOpen(key);
        say(on ? loud + (key === "mod" ? " ARE PUT AWAY" + (liveS ? ": WHAT THEY DO GOES ON." : ".") : " IS PUT AWAY" + (liveS ? ": WHAT IT DOES GOES ON." : ".")) : key === "mod" ? modWords().replace(/^THE /, "THE TRACK'S ") : loud + " IS OPEN.");
      }, () => rackBarMenu(t));
      void inst;
    });
  }
  if (!open) return;
  // (the macros' + and - are in their header now: "+ 8" and "-", 11.12 and 11.14)
}
// the track as a rack (docs/DEVICES-PLAN.md 9.3): saved whole as yours, and your racks loaded onto it
function rackSave(t) {                                  // (the bar is the chosen track's, and the askers save the chosen track)
  const ty = tr(t).type;
  if (ty === 2) return saveKitAsk(true);
  if (ty === 0) return saveChainAsk(t);
  say(trackName(t) + (ty === 3 ? " IS AN AUDIO TRACK" : ty === 1 ? " HOLDS A SAMPLER" : " IS EMPTY") + ": A RACK IS A SYNTH OR A KIT WITH THE TRACK'S EFFECTS, MIDI EFFECTS, MODULATORS AND MACROS.");
}
function rackLoads(t) {                                 // every rack of yours, kit or synth: one of the other kind asks first (CONVERT)
  return [...library.kits.filter(kitRack).map((k) => ({ label: "KIT RACK  " + k.name, tip: "Your rack " + k.name + ": a drum rack with its effects, MIDI effects, modulators and macros, onto " + trackName(t) + ". Undo brings back what was there", pick: () => setTimeout(() => loadKit(k, t, true), 0) })),
    ...library.presets.map((p) => [p, presetFor(p)]).filter(([, f]) => f.here && f.kind === "chain").map(([p, f]) => ({ label: f.device + " RACK  " + p.name, tip: "Your rack " + p.name + ": " + f.device + " with its effects, MIDI effects, modulators and macros, onto " + trackName(t) + ". Undo brings back what was there", pick: () => loadChain(p, t, f) })),
    ...fxRackRows(t).map((r) => ({ ...r, label: "EFFECTS RACK  " + r.label.replace(/  EFFECTS$/, "") }))];      // (281)
}
function rackBarMenu(t) {
  chooseDevice("track");
  devMenuHere();
  const loads = rackLoads(t), ty = tr(t).type;
  openMenu(mouse.x, mouse.y, trackName(t) + " > RACK", [
    { label: "SAVE RACK", tip: "The whole track, its instrument or kit with its effects, MIDI effects, modulators and macros, kept under a name as yours: in the browser for any project", pick: () => rackSave(t) },
    ...(fxCount(t) ? [{ label: "SAVE EFFECTS AS A RACK", tip: trackName(t) + "'s audio effects alone, in order, with its macros and modulators, kept under a name as yours: an effects rack, for any track, return or the master", pick: () => saveFxRackAsk(t) }] : []),     // (283)
    { label: "LOAD RACK...", tip: loads.length ? "One of your " + loads.length + " racks in place of what the track holds" : "You have no rack saved yet. SAVE RACK keeps this one", pick: () => setTimeout(() => loads.length ? openMenu(mouse.x, mouse.y, "LOAD RACK ONTO " + trackName(t), loads) : say("YOU HAVE NO RACK SAVED YET. SAVE RACK KEEPS THIS ONE."), 0) },
    ...(ty === 0 || ty === 2 ? [{ label: "RENAME", tip: "Give this rack a name of its own: it is kept with the project, and is the name it is saved under", pick: () => devRename(t, "RACK") }] : [])]);
}
// the bar under its tabs: a click chooses the whole track as one rack (the bar and every device show chosen); a drag
// into the browser saves it as a rack; a rack of yours dropped on it loads; a right-click lists the rest
function rackHit(x, y, w, h, t) {
  hit(x, y, w, h, { tip: "The track " + trackName(t) + " as a rack. Click to choose it whole; drag it into the browser to save it as a rack of yours; drop a rack of yours on it to load it; right-click to save, load or name it",
    click: () => { chooseDevice("track"); say(trackName(t) + " IS CHOSEN WHOLE, AS A RACK. DRAG IT INTO THE BROWSER TO SAVE IT; RIGHT-CLICK FOR MORE."); },
    drag: () => { chooseDevice("track"); carryUp({ label: trackName(t) + " RACK", rack: t }); }, end: () => { carryLetGo(); },
    drop: () => { if (mouse.x < BWID) rackSave(t); else say("LET IT GO OVER THE BROWSER TO SAVE IT AS A RACK."); },
    menu: () => rackBarMenu(t) });
}
function macLayTab(x, y, t) {                          // a kit's: its pads' layers, on the rack's strip at its left (y: the strip's top less 22)
  const lopen = !!ui.lay, llive = kit.some((k) => k.lays > 1);
  sideTab(x + 2, y + 24, "lay", LAYC, lopen, llive, "The pads' layers. A pad holds up to eight sounds, samplers or drum synths, and its mode says how a hit is shared among them: STACK, VELOCITY, CYCLE, RANDOM or MORPH. Every pad starts with one" + (lopen ? ". Click to put the list away" + (llive ? ": the layers go on sounding" : "") : llive ? ". Put away, and sounding. Click to show the chosen pad's layers" : ". Click to show the chosen pad's layers, and add more"), () => {
    ui.lay = !lopen; keep();
    say(lopen ? "THE LAYERS ARE PUT AWAY" + (llive ? ": THEY GO ON SOUNDING." : ".") : "LAYERS SHOWN. " + layWords(t, curPad()));
  });
}
function macCount(x, y, t, n) {                         // two more macros, or two fewer (under the bar's four tabs)
  const count = (to) => {
    if (to < 2) return say("A TRACK HAS AT LEAST TWO MACROS.");
    if (to > 16) return say("A TRACK HAS AT MOST SIXTEEN MACROS.");
    const lost = mapsOf().filter((m) => m[2] === ML_MAC && m[3] >= to).length;
    if (mapping && mapping.layer === ML_MAC && mapping.src >= to) mapping = null;
    send("w_macron", t, to);
    say(trackName(t) + " HAS " + to + " MACROS." + (lost ? " THE TWO TAKEN AWAY LET GO OF " + lost + (lost > 1 ? " VALUES." : " VALUE.") : ""));
  };
  button(x + 2, y + 46, SBW - 4, 11, "+", false, { tip: n < 16 ? "Two more macros: " + (n + 2) + " of 16" : "A track has at most sixteen macros", click: () => count(n + 2) }, n < 16 ? INK : DIM);
  button(x + 2, y + 59, SBW - 4, 11, "-", false, { tip: n > 2 ? "Two fewer macros: " + (n - 2) + " of 16. The two taken away let go of what they hold" : "A track has at least two macros", click: () => count(n - 2) }, n > 2 ? INK : DIM);
}
// the macros as mock-up 14 draws them (11.12, 11.14): MACROS with the "+ 8" key and "-" beside it in the header; four
// columns; above each knob its name as a plain label (a click maps it, right-click for its list), under it a bare number
function macStrip(x, y, h, glue) {
  const t = sel.t, n = nmacOf(), T = mmOf(t), MW = macW(n), cols = 4, rows = Math.ceil(n / cols), on = !!mapping && mapping.layer === ML_MAC, TOPC = ACC.top;
  const top = y + DH + 3, ch = Math.floor((h - DH - 6) / rows), kn = ch >= 52 ? 19 : 13;
  gluedPanel(x, y, MW, h, on ? MACC : GREY, glue);
  text(x + 6, y + 3, "MACROS", TOPC);
  const count = (to) => {
    to = Math.max(2, Math.min(16, to));
    if (to === n) return say(n >= 16 ? "A TRACK HAS AT MOST SIXTEEN MACROS." : "A TRACK HAS AT LEAST TWO MACROS.");
    const lost = mapsOf().filter((m) => m[2] === ML_MAC && m[3] >= to).length;
    if (mapping && mapping.layer === ML_MAC && mapping.src >= to) mapping = null;
    send("w_macron", t, to);
    say(trackName(t) + " HAS " + to + " MACROS." + (lost ? " THOSE TAKEN AWAY LET GO OF " + lost + (lost > 1 ? " VALUES." : " VALUE.") : ""));
  };
  button(x + MW - 30, y + 2, 24, 10, "+ 8", false, { tip: n < 16 ? "Eight more macros: " + Math.min(16, n + 8) + " of 16" : "A track has at most sixteen macros", click: () => count(n + 8) }, n < 16 ? TOPC : DIM);
  button(x + MW - 44, y + 2, 12, 10, "-", false, { tip: n > 2 ? "Two fewer macros: " + (n - 2) + " of 16. The two taken away let go of what they hold" : "A track has at least two macros", click: () => count(n - 2) }, n > 2 ? TOPC : DIM);
  inkTo(TOPC);
  for (let i = 0; i < n; i++) {
    const cx = x + 5 + (i % cols) * MCW, cy = top + Math.floor(i / cols) * ch, w = MCW - 2, me = on && mapping.src === i, v = (T.mac || [])[i] || 0, name = macName(i);
    const reach = mapsOf().filter((m) => m[2] === ML_MAC && m[3] === i).length, lab = fitw(name, w - 2);
    const naming = () => rename(t, cx, cy + 4, { save: "macro", raw: true, max: 12, def: (T.macn || [])[i] || "", what: "MACRO " + (i + 1), ask: (nm) => { send("w_macname", t, i, nm); say(nm ? "MACRO " + (i + 1) + " IS NOW " + nm + "." : "MACRO " + (i + 1) + " HAS ITS OWN NAME BACK."); } });
    const overN = hit(cx, cy, w, 9, { tip: name + (reach ? ", which holds " + reach + (reach > 1 ? " values" : " value") : ", which holds nothing yet") + (me ? ". Being mapped: drag a knob of the track for how far it moves it, click the knob to switch that off and on. Click here to end, or press Escape" : ". Click to map it; right-click to rename, map or clear it"),
      click: () => mapSrc(ML_MAC, i), menu: (pp) => openMenu(pp.x, pp.y, name, [{ label: "RENAME", tip: "Give " + name + " a name of its own, of up to twelve letters. An empty name gives it its number back", pick: () => setTimeout(naming, 0) },
        { label: me ? "END MAPPING" : "MAP IT", pick: () => mapSrc(ML_MAC, i) },
        { label: "CLEAR", tip: reach ? name + " lets go of the " + reach + (reach > 1 ? " values" : " value") + " it holds, each back at its MIN" : name + " holds nothing", pick: () => { if (!reach) return say(name + " HOLDS NOTHING."); send("w_macclear", t, i); say(name + " LETS GO OF " + reach + (reach > 1 ? " VALUES." : " VALUE.")); } }]) });
    if (me) fillr(cx, cy - 1, w, 9, MACC);
    text(cx + ((w - tw(lab)) >> 1), cy, lab, me ? PAPER : overN ? INK : reach ? MACC : DIM);
    const num = String(Math.round(v * 100)), ky = cy + 10, kx = cx + ((w - kn) >> 1);
    let last = null;
    const over = hit(cx, cy + 9, w, ch - 9, { tip: name + " at " + num + " %" + (reach ? ". Drag up or down to turn it: every value it holds moves between its MIN and its MAX" : ". It holds nothing yet: click its name, then drag a knob of the track"), start: () => v,
      drag: (d, v0) => { last = clamp(v0 + (d.dx - d.dy) / 110); if (recHeld()) recWhy(name + " IS JUST TURNED: A MACRO IS NOT RECORDED."); send("w_macro", t, i, last); }, end: () => { if (last !== null) say(name + " AT " + Math.round(last * 100) + " %."); } });
    knob(kx, ky, v, reach ? TOPC : over ? INK : DIM, kn);
    text(cx + ((w - tw(num)) >> 1), ky + kn + 3, num, reach ? INK : DIM);
  }
}
// ---- a pad's layers (docs/M0-AUDIT.md 82), between the rack and the chosen layer's device when their tab is open.
// Over the rows, the pad's mode: one button that opens the list of the five. A row is a layer: its number (lit as it
// sounds; pressed, the layer is heard alone), what it holds, a ring for a drum synth, what the mode makes of it, its
// level, its mute and its solo. Past the last, the row a sound is dropped on to add one. The value a mode has of its
// own (FADE, NO REPEAT, MORPH) stands at the right, and the box is that much wider only then.
const LYW = 184, LYOWN = 52, LAYDEF = [LAY_UNITY, 0, 1, 1, 0, 0, 0], LAY_AFTER_MS = 5000;       // (the seventh, how long after the hit it sounds in SEQUENCE, is a value of its own in the file: d.after)
const PMTIP = ["Stack: every layer sounds on every hit", "Velocity: a layer sounds for hits inside its own range of how hard; FADE crosses one into the next where two ranges meet", "Cycle: one layer a hit, each in its turn; the turn begins again when the transport starts",
  "Random: one layer a hit, drawn by the layers' chances; NO REPEAT never draws the same one twice running", "Morph: the MORPH knob moves through the layers in their order, crossing each into the next. It can be held by a macro, and locked on a step",
  "Sequence: every layer sounds, each as long after the hit as its own bar says, up to five seconds: one, then the next"];
function layRectsNone() { layRects = []; }
let layRects = [], laySeen = { key: "", n: new Uint8Array(NLAY) };
const layLit = new Float64Array(NLAY), layHand = new Map();
// a pad's device that is an instrument from outside (core/device.h, FD_DEV_PAD): it holds a sound of its own, and goes by its name
const padExt = (d) => { const y = d && d.uid && CAT && CAT.byType.get(d.type); return !!y && y.cat === "instrument" && y.uid === d.uid; };     // (an outside device's number is its run's only: the uid says which it is)
// A device the project names that is not loaded here (an outside one, or a later version's own): the engine keeps it as
// text and writes it back unchanged, and it plays nothing. Its place says so (store.c, st_missing; the Move: c_needs)
const missingDev = (d) => !!d && !!CAT && (d.uid ? !CAT.types.some((y) => y.uid === d.uid) : !CAT.byType.get(d.type));
const needsLabel = (d) => d.uid ? "NEEDS " + String(d.name || d.uid).toUpperCase() + " (" + d.uid + " v" + (d.ver || 1) + ")" : "NEEDS A DEVICE OF A LATER VERSION (type " + d.type + " v" + (d.ver || 1) + ")";
const padName = (d) => padExt(d) ? CAT.byType.get(d.type).name : soundName(CAT, d.path);
const layFull = (d) => !!d && (d.type === 22 || !!d.path || padExt(d)), layName = (d) => layFull(d) ? padName(d) : "EMPTY";
const layVal = (d, which) => { const hd = d ? layHand.get(d.at + ":" + which) : undefined; return hd !== undefined ? hd : which === 6 ? (d && d.after) || 0 : d && d.lay && d.lay[which] !== undefined ? d.lay[which] : LAYDEF[which]; };
const layDb = (v) => { const r = (v * 1.25) * (v * 1.25), db = 20 * Math.log10(r); return r < 0.0001 ? "-INF" : (db < -0.05 ? "-" : "+") + Math.abs(db).toFixed(1); };
const layModeOf = (t, pad) => { const sp = model ? find(model.tracks[t].devices, "strip", pad) : null; return sp && sp.p && sp.p[5] !== undefined ? sp.p[5] | 0 : 0; };
function layWords(t, pad) {                             // a pad and its layers, said
  const L = laysOf(t, pad), n = L.length, k = kit[pad];
  return "PAD " + (pad + 1) + (k && !k.empty ? " " + padLabel(pad) : "") + ": " + (n === 1 ? (layFull(L[0]) ? "1 LAYER." : "EMPTY.") : n + " LAYERS, " + PMODE[layModeOf(t, pad)] + ".");
}
function laySet(t, pad, i, d, which, v) { if (d) layHand.set(d.at + ":" + which, v); send("w_layer", t, pad, which === 6 ? 11 : 3 + which, i, v); }
function layRemove(t, pad, i) {                         // a layer taken off its pad; the sound this page keeps for it goes too
  const L = laysOf(t, pad), d = L[i];
  if (!d && L.length === 1) return say("PAD " + (pad + 1) + " HOLDS NOTHING.");
  const was = layName(d), a = userSamples.get(t + ":" + pad), b = L[1] ? userSamples.get(t + ":" + L[1].at) : null;
  if (i > 0) dropSample(t, d.at);
  else {                                                // its first: the second comes into the pad's own place
    userSamples.delete(t + ":" + pad);
    if (L[1]) { userSamples.delete(t + ":" + L[1].at); if (b) userSamples.set(t + ":" + pad, { ...b, slot: pad }); }
    if (a || b) keepSamples();
  }
  send("w_layer", t, pad, 1, i);
  if (t === sel.t && pad === curPad()) layChoose(t, pad, Math.max(0, Math.min(curLay() > i ? curLay() - 1 : curLay(), L.length - 2)));
  say(L.length > 1 ? "LAYER " + (i + 1) + " " + was + " TAKEN OFF PAD " + (pad + 1) + ": " + (L.length - 1) + (L.length === 2 ? " LAYER IS LEFT." : " LAYERS ARE LEFT.") + " THIS CANNOT BE UNDONE." : "PAD " + (pad + 1) + " EMPTIED: " + was + " IS GONE FROM IT. THIS CANNOT BE UNDONE.");
}
function layWatch(t, pad) {                             // which layers the newest hits sounded: the engine counts each layer's (S.live 22 to 29)
  const L = S.live, key = t + ":" + pad, fresh = laySeen.key !== key;
  if (!L || L.length < 30) return;
  for (let i = 0; i < NLAY; i++) { const n = L[22 + i] & 255; if (!fresh && n !== laySeen.n[i]) layLit[i] = performance.now(); laySeen.n[i] = n; }
  if (fresh) { laySeen.key = key; layLit.fill(0); }
}
function layStrip(x, y, h, glue, t, pad) {              // returns its width
  const L = laysOf(t, pad), n = L.length, hollow = n === 1 && !layFull(L[0]), P = (i) => stripPar.get(i), mode = P(5) ? val(P(5)) : 0, own = !hollow && (mode === 1 || mode === 3 || mode === 4), w = LYW + (own ? LYOWN : 0);
  const gx = OX, x0 = x + 6, by = y + DH + 4, rp = clamp(Math.floor((h - DH - 34) / NLAY), 11, 13), ry0 = by + 16, cur = curLay(), c = LAYC, at = performance.now(), cnt = (hollow ? 0 : n) + "/" + NLAY;
  const cx = x0 + 82, live = L.map((d, i) => (layFull(d) && layVal(d, 4) < 0.5 ? i : -1)).filter((i) => i >= 0), solo = L.some((d) => layFull(d) && layVal(d, 5) > 0.5);
  const carrying = carry && drag && drag.moved && (carry.kind === "sample" || carry.kind === "drum synth" || (carry.tag === "PAD" && String(carry.kind).endsWith(" preset")));
  const mid = (bx, bw, ty, str, col) => text(bx + ((bw - tw(str)) >> 1), ty, str, col), LV = S.live && S.live.length >= 30 ? S.live : null;
  const title = fitw("PAD " + (pad + 1) + " > " + (hollow ? "EMPTY" : padLabel(pad)), w - 18 - tw(cnt));
  layWatch(t, pad);
  gluedPanel(x, y, w, h, GREY, glue);
  hit(x + 1, y + 1, w - 2, h - 2, { tip: "The layers of pad " + (pad + 1) + ". A pad holds up to eight sounds, each a drum sampler or a drum synth with a device of its own; the pad's routing, choke group and sends stay the pad's. The button over them is the pad's mode: how a hit is shared among its layers. Click a layer to show its device; press its number to hear it alone; drag its level (in STACK the bar is the level); M mutes it, S solos it, and a soloed layer sounds on every hit, whatever the mode. Drop a sound from the browser on a layer to put it there, or on any empty row for one more layer. Right-click a layer to take it away" });
  text(x0, y + 3, title, INK); text(x + w - 6 - tw(cnt), y + 3, cnt, DIM);
  layRects = [];
  // the mode: a list button
  const canMode = !!P(5), overM = hit(x0, by, 64, 12, { tip: canMode ? "Pad " + (pad + 1) + "'s mode is " + PMODE[mode] + ". " + PMTIP[mode] + ". Click to choose another" : "An empty pad has no mode yet: give it a sound first",
    click: () => { if (!canMode) return say("PAD " + (pad + 1) + " HOLDS NOTHING: GIVE IT A SOUND FIRST."); openMenu(gx + x0, by + 13, "PAD " + (pad + 1) + " MODE", PMODE.map((nm, i) => ({ label: nm, on: i === mode, tip: PMTIP[i], pick: () => { setPar(12, P(5), i / (PMODE.length - 1)); say("PAD " + (pad + 1) + ": " + nm + "."); } }))); } });
  fillr(x0, by, 64, 12, OFF); if (overM) box(x0, by, 64, 12, INK);
  text(x0 + 4, by + 2, PMODE[mode], canMode ? c : DIM);
  for (let j = 0; j < 3; j++) rect(x0 + 55 + j, by + 5 + j, 5 - 2 * j, 1, overM ? INK : DIM);
  text(x0 + 150 - tw("DB"), by + 2, "DB", DIM);
  // the value the mode has of its own
  const ox1 = x0 + 177;
  if (own && mode === 1) knobCell(12, P(7), ox1, by + 15, "FADE", 50, live.length < 2 ? "the pad has one layer to sound" : "", 13, "Fade: how far a layer crosses into the next where their ranges meet");
  if (own && mode === 4) knobCell(12, P(6), ox1, by + 15, "MORPH", 50, live.length < 2 ? "the pad has one layer to sound" : "", 13, "Morph: where among the pad's layers a hit sounds");
  if (own && mode === 3 && P(8)) {
    const on = val(P(8)) === 1;
    mid(ox1, 50, by + 15, "NO", DIM); mid(ox1, 50, by + 23, "REPEAT", DIM);
    button(ox1 + 10, by + 34, 30, 12, on ? "ON" : "OFF", on, { tip: "No repeat is " + (on ? "on: the same layer is never drawn twice running. Click to let it be" : "off: a layer can be drawn twice running. Click to keep that from happening"),
      click: () => { setPar(12, P(8), on ? 0 : 1); say("PAD " + (pad + 1) + ": NO REPEAT " + (on ? "OFF." : "ON.")); } }, c);
  }
  // what the mode makes of each layer now
  const tot = live.reduce((a, i) => a + layVal(L[i], 3), 0), next = mode === 2 && LV && !solo ? LV[21] | 0 : -1, morph = P(6) ? P(6).v : 0, share = L.map(() => 0);
  if (mode === 4 && live.length === 1) share[live[0]] = 1;
  if (mode === 4 && live.length > 1) { const pos = morph * (live.length - 1), i0 = Math.min(live.length - 2, Math.floor(pos)), fq = pos - i0; share[live[i0]] = 1 - fq; share[live[i0 + 1]] = fq; }
  let note = "";
  for (let i = 0; i < NLAY; i++) {
    const ry = ry0 + i * rp, d = L[i], isAdd = hollow ? i === 0 : i === n;
    if (i >= n || hollow) {
      const aim = carrying && mouse.x - OX >= x0 - 2 && mouse.x - OX < x0 + 174 && mouse.y >= ry - 2 && mouse.y < ry - 2 + rp;
      const over = hit(x0 - 2, ry - 2, 176, rp, { tip: hollow ? "Pad " + (pad + 1) + " holds nothing. Drop a sound on it from the browser, or click for a drum synth or a sound file" : "One more layer on pad " + (pad + 1) + ", " + (n + 1) + " of " + NLAY + ". Drop a sound here from the browser, or click for a drum synth or a sound file",
        click: () => openMenu(gx + x0 + 12, ry + 9, hollow ? "PAD " + (pad + 1) : "LAYER " + (n + 1), [
          { label: "DRUM SYNTH", tip: "A drum synth" + (hollow ? " on this pad" : " as one more layer"), pick: () => { const s2 = hollow ? pad : layNew(t, pad); if (s2 < 0) return; chooseDevice("sound"); send("w_padsrc", t, s2, 1, (pad + n) % 8); say(hollow ? "PAD " + (pad + 1) + " HOLDS A DRUM SYNTH." : "LAYER " + (n + 1) + " OF PAD " + (pad + 1) + " IS A DRUM SYNTH."); } },
          { label: "A SOUND FILE", tip: "Choose a sound file from this computer" + (hollow ? " for this pad" : " as one more layer"), pick: () => { chooseDevice("sound"); pickSound(!hollow); } }]) });
      layRects.push({ pad, i: hollow ? 0 : -1, x: OX + x0 - 2, y: ry - 2, w: 176, h: rp });
      if (isAdd) { fillr(x0, ry - 1, 10, 9, OFF); mid(x0, 10, ry, "+", over || aim ? INK : DIM); text(x0 + 13, ry, "DROP A SOUND HERE", over || aim ? INK : DIM); }
      else { mid(x0, 10, ry, i + 1, over || aim ? INK : GREY); if (over && !carrying) text(x0 + 13, ry, "+", DIM); }     // every empty row takes a drop or a click: the sound becomes the next layer, whichever row it was
      if (aim) box(x0 - 2, ry - 2, 176, rp, INK);
      continue;
    }
    const full = layFull(d), on = cur === i, mute = layVal(d, 4) > 0.5, so = layVal(d, 5) > 0.5, lit = at - layLit[i] < 140, nm = layName(d), col = mute || !full ? GREY : c, soft = mute || !full ? GREY : fade(c, 0.5), what = "Layer " + (i + 1) + ", " + nm;
    const aim = carrying && mouse.x - OX >= x0 - 2 && mouse.x - OX < x0 + 174 && mouse.y >= ry - 2 && mouse.y < ry - 2 + rp;
    if (on) rect(x0 - 2, ry - 2, 176, rp, fade(c, 0.16));
    const hear = () => { if (full) send("w_layer", t, pad, 9, i, 100 / 127); }, quiet = () => { if (full) send("w_layer", t, pad, 9, i, 0); };      // (let go: a sample that sounds while it is held ends)
    const menu = (pt) => openMenu(pt.x, pt.y, "LAYER " + (i + 1) + " " + nm, [
      { label: "HEAR IT ALONE", tip: "This layer by itself, once, whatever the mode", pick: () => { hear(); setTimeout(quiet, 400); say(nm + ", ALONE."); } },
      { label: mute ? "LET IT SOUND" : "MUTE", pick: () => { laySet(t, pad, i, d, 4, mute ? 0 : 1); say(nm + (mute ? " SOUNDS AGAIN." : " MUTED.")); } },
      { label: n > 1 ? "TAKE THE LAYER AWAY" : "EMPTY THE PAD", tip: n > 1 ? "Layer " + (i + 1) + " goes, and those after it move up. This cannot be undone" : "The pad's only layer: the pad is emptied, and keeps its routing. This cannot be undone", pick: () => layRemove(t, pad, i) }]);
    hit(x0 - 2, ry - 2, 176, rp, { tip: what + (full ? ", a drum " + (d.type === 22 ? "synth" : "sampler") : ": it holds nothing; drop a sound on it") + (on ? ". Its device is the one shown" : ". Click to show its device") + ". Right-click to hear it alone, mute it or take it away",
      start: () => { layChoose(t, pad, i); chooseDevice("sound"); itemLetGo(); say("LAYER " + (i + 1) + ", " + nm + "."); return 0; }, menu });
    layRects.push({ pad, i, x: OX + x0 - 2, y: ry - 2, w: 176, h: rp });
    const o0 = hit(x0, ry - 1, 10, 9, { tip: what + ". Press to hear it alone, whatever the mode, and show its device",
      start: () => { layChoose(t, pad, i); chooseDevice("sound"); itemLetGo(); hear(); say(full ? nm + ", ALONE." : "LAYER " + (i + 1) + ": EMPTY."); return 0; }, end: quiet, menu });
    fillr(x0, ry - 1, 10, 9, lit ? INK : on ? c : OFF); mid(x0, 10, ry, i + 1, lit || on ? PAPER : o0 ? INK : DIM);
    text(x0 + 13, ry, fitw(nm, 58), mute || !full ? GREY : on ? INK : DIM);
    if (d && d.type === 22) { rect(x0 + 74, ry + 1, 5, 1, DIM); rect(x0 + 74, ry + 5, 5, 1, DIM); rect(x0 + 73, ry + 2, 1, 3, DIM); rect(x0 + 79, ry + 2, 1, 3, DIM); }     // a drum synth, not a sample: a small ring
    const lv = layVal(d, 0), db = layDb(lv);
    if (full && mode === 0) {                           // STACK: the bar is the layer's level, dragged across; it flashes as the layer sounds
      const os = hit(cx, ry - 1, 44, 9, { tip: what + ": its level, " + db + " dB. Drag up or right for more, down or left for less; double-click for 0 dB", start: () => lv, drag: (dd, v0) => laySet(t, pad, i, d, 0, clamp(v0 + upOf(dd) / 43)), end: () => say(nm + ": LEVEL " + layDb(layVal(d, 0)) + " DB."),
        dbl: () => { laySet(t, pad, i, d, 0, LAY_UNITY); say(nm + ": LEVEL 0 DB."); } });
      fillr(cx, ry, 44, 7, OFF); rect(cx, ry, Math.round(44 * lv), 7, lit ? INK : os ? col : soft); rect(cx + Math.round(44 * LAY_UNITY), ry, 1, 7, fade(INK, 0.35));
    }
    if (full && mode === 1) {                           // its range of how hard: each end dragged
      const lo = layVal(d, 1), hi = layVal(d, 2), a = Math.round(lo * 43), b = Math.max(a, Math.round(hi * 43)), m2 = (a + b) >> 1, said = Math.round(lo * 127) + " TO " + Math.round(hi * 127);
      rect(cx, ry + 3, 44, 1, OFF); rect(cx + a, ry, b - a + 1, 7, soft); rect(cx + a, ry, 1, 7, col); rect(cx + b, ry, 1, 7, col);
      const o1 = hit(cx + a - 3, ry - 1, m2 - a + 3, 9, { tip: what + ": it sounds for hits from " + Math.round(lo * 127) + " to " + Math.round(hi * 127) + " of 127. Drag this end, the softest hit that sounds it", start: () => lo, drag: (dd, v0) => laySet(t, pad, i, d, 1, clamp(Math.min(hi, v0 + dd.dx / 43))), end: () => say(nm + ": VELOCITY " + Math.round(layVal(d, 1) * 127) + " TO " + Math.round(layVal(d, 2) * 127) + ".") });
      const o2 = hit(cx + m2, ry - 1, b - m2 + 4, 9, { tip: what + ": it sounds for hits from " + Math.round(lo * 127) + " to " + Math.round(hi * 127) + " of 127. Drag this end, the hardest hit that sounds it", start: () => hi, drag: (dd, v0) => laySet(t, pad, i, d, 2, clamp(Math.max(lo, v0 + dd.dx / 43))), end: () => say(nm + ": VELOCITY " + Math.round(layVal(d, 1) * 127) + " TO " + Math.round(layVal(d, 2) * 127) + ".") });
      if (o1) rect(cx + a, ry, 1, 7, INK);
      if (o2) rect(cx + b, ry, 1, 7, INK);
      if (o1 || o2 || (drag && layHand.has(d.at + ":1")) || (drag && layHand.has(d.at + ":2"))) note = fitw(nm, 60) + ": VELOCITY " + said;
    }
    if (full && mode === 2) live.forEach((q, j) => { if (q === i) rect(cx + j * 5, ry, 4, 7, next === i ? INK : col); else rect(cx + j * 5, ry + 3, 4, 1, OFF); });      // its turn among the layers that sound; the next to sound is white
    if (full && mode === 3) {                           // its chance, dragged; the number is its share of the hits
      const ch = layVal(d, 3), sh = mute || !tot ? 0 : ch / tot, pct = Math.round(sh * 100) + " %";
      const o = hit(cx, ry - 1, 44, 9, { tip: what + ": its chance, " + Math.round(ch * 100) + " of 100, which is " + pct + " of the pad's hits as things stand. Drag up or right for more, down or left for less", start: () => ch, drag: (dd, v0) => laySet(t, pad, i, d, 3, clamp(v0 + upOf(dd) / 43)), end: () => say(nm + ": CHANCE " + Math.round(layVal(d, 3) * 100) + ".") });
      fillr(cx, ry, 44, 7, OFF); rect(cx, ry, Math.round(44 * ch), 7, o ? col : soft); mid(cx, 44, ry, pct, INK);
    }
    if (full && mode === 5) {                           // SEQUENCE: how long after the hit it sounds, dragged across (a finer drag than the bar is wide: 10 ms a dot)
      const af = layVal(d, 6), ms = Math.round(af * LAY_AFTER_MS), said = ms ? ms + " MS AFTER THE HIT" : "WITH THE HIT";
      const o = hit(cx, ry - 1, 44, 9, { tip: what + ": it sounds " + (ms ? ms + " ms after the hit" : "with the hit") + ". Drag up or right for later, down or left for sooner; double-click for with the hit", start: () => af, drag: (dd, v0) => laySet(t, pad, i, d, 6, clamp(v0 + upOf(dd) / 500)),
        end: () => say(nm + ": " + (Math.round(layVal(d, 6) * LAY_AFTER_MS) ? Math.round(layVal(d, 6) * LAY_AFTER_MS) + " MS AFTER THE HIT." : "WITH THE HIT.")), dbl: () => { laySet(t, pad, i, d, 6, 0); say(nm + ": WITH THE HIT."); } });
      fillr(cx, ry, 44, 7, OFF); rect(cx + Math.round(42 * af), ry, 2, 7, lit ? INK : o ? INK : col); rect(cx, ry + 3, Math.round(42 * af), 1, soft);       // a mark where it falls along the five seconds, and a line up to it
      if (ms) text(af < 0.5 ? cx + 43 - tw(String(ms)) : cx + 2, ry, String(ms), mute ? GREY : DIM);       // and its milliseconds, on the side the mark is not
      if (o || (drag && layHand.has(d.at + ":6"))) note = fitw(nm, 60) + ": " + said;
    }
    if (full && mode === 4) { fillr(cx, ry, 44, 7, OFF); rect(cx, ry, Math.round(44 * share[i]), 7, col); if (share[i] > 0.01) mid(cx, 44, ry, Math.round(share[i] * 100) + " %", INK); }
    const ol = hit(x0 + 128, ry - 1, 23, 9, { tip: what + ": its level, " + db + " dB. Drag up or right for more, down or left for less; double-click for 0 dB", start: () => lv, drag: (dd, v0) => laySet(t, pad, i, d, 0, clamp(v0 + upOf(dd) / 110)), end: () => say(nm + ": LEVEL " + layDb(layVal(d, 0)) + " DB."),
      dbl: () => { laySet(t, pad, i, d, 0, LAY_UNITY); say(nm + ": LEVEL 0 DB."); } });
    text(x0 + 150 - tw(db), ry, db, mute || !full ? GREY : ol ? c : INK);
    const om = hit(x0 + 153, ry - 1, 9, 9, { tip: what + (mute ? " is muted. Click to let it sound" : ". Click to mute it: the mode passes it over"), click: () => { laySet(t, pad, i, d, 4, mute ? 0 : 1); if (!mute && so) laySet(t, pad, i, d, 5, 0); say(nm + (mute ? " SOUNDS AGAIN." : " MUTED.")); } });
    fillr(x0 + 153, ry - 1, 9, 9, mute ? ACC.top : OFF); mid(x0 + 153, 9, ry, "M", mute ? PAPER : om ? INK : DIM);
    const os = hit(x0 + 163, ry - 1, 9, 9, { tip: what + (so ? " is soloed. Click to let the mode share the hits again" : ". Click to solo it: it sounds on every hit, whatever the mode"), click: () => { laySet(t, pad, i, d, 5, so ? 0 : 1); if (!so && mute) laySet(t, pad, i, d, 4, 0); say(nm + (so ? " WITH THE REST AGAIN." : ", ALONE ON EVERY HIT.")); } });
    fillr(x0 + 163, ry - 1, 9, 9, so ? ACC.clip : OFF); mid(x0 + 163, 9, ry, "S", so ? PAPER : os ? INK : DIM);
    if (aim) box(x0 - 2, ry - 2, 176, rp, INK);
  }
  // under the rows: the newest hit, or what a hand is on
  const hitN = layLit.filter((q, i) => i < n && at - q < 1500).length, vel = LV ? Math.round(LV[20] * 127) : 0, fresh = hitN > 0 && Math.max(...layLit) > 0;
  if (!hollow && mode === 1 && vel > 0 && !solo) rect(cx + Math.round(vel / 127 * 43), ry0 - 2, 1, n * rp - 1, INK);       // the newest hit, across every range
  if (!note && solo) note = "SOLOED: THE MODE IS PASSED OVER";
  if (!note && next >= 0 && L[next]) note = "NEXT: " + layName(L[next]);
  if (!note && fresh && vel > 0) note = "VELOCITY " + vel + ": " + hitN + (hitN === 1 ? " VOICE" : " VOICES");
  text(x0, ry0 + NLAY * rp + 2, fitw(note, w - 12), DIM);
  return w;
}
// The mappings of the layer being mapped, in the browser's place (as Live's Mapping Browser): every one on the track,
// the source in hand's standing out. A row: on and off, its source, where it is, the value, then where the value
// stands with the source at nothing (MIN) and at its full throw (MAX), both dragged; X takes it away.
function mapRows(layer = mapping.layer, src = -1) {
  const T = model.tracks[sel.t], n = nmacOf(), DL = SQS >= 0 ? sxDevs(SQS) : T.devices || [];     // (a strip's: its places, its MIX, its modulators: 248)
  return mapsOf().filter((m) => m[2] === layer && (layer !== ML_MAC || m[3] < n) && (src < 0 || m[3] === src)).map((m) => {
    const d = DL.find((q) => (q.id >>> 0) === (m[0] >>> 0)), y = d && d.role === "smix" ? sxMixType(d.at) : d && CAT ? CAT.byType.get(d.type) : null, q = y && m[1] < 240 ? y.params.find((k) => k.id === m[1]) : null;
    if (!d || !y || (!q && m[1] < 240)) return null;    // (its device is gone: the engine keeps it, and it does nothing)
    const pad = d.role === "pad" || d.role === "strip" ? d.at : d.role === "layer" ? d.pad : -1;
    return { m, d, q, pad, where: d.role === "layer" ? soundName(CAT, d.path) : pad >= 0 ? padLabel(pad) : d.role === "mix" || d.role === "smix" ? "MIX" : d.role === "mod" ? y.name + " " + (d.at + 1) : d.role === "smod" ? y.name + " " + (d.at % 8 + 1) : y.name, value: q ? q.label : m[1] === MP_VEL ? "VELOCITY" : "TIMING", v: q ? (d.p && d.p[q.id] !== undefined ? d.p[q.id] : q.def) : 0.5 };
  }).filter(Boolean).sort((a, b) => a.m[3] - b.m[3] || a.pad - b.pad);
}
function drawMapList(top, bot, w, max) {                // in the browser's place and of its width, resized by the same edge; returns its width
  // its columns share the width it is given: the source, where, the value, MIN and MAX
  const kx = (w - 34) / 266, X1 = 14, X2 = X1 + Math.round(70 * kx), X3 = X2 + Math.round(46 * kx), X4 = X3 + Math.round(66 * kx), X5 = X4 + Math.round(42 * kx), XE = w - 20, NW = Math.max(12, XE - X5 - 2);
  const { layer, src } = mapping, hue = srcHue(layer, src), rows = mapRows(), t = sel.t, RH = 10, room = Math.max(1, Math.floor((bot - top - 46) / RH)), cnt = String(rows.length);
  panel(0, top + 1, w - 2, bot - top - 2, hue);
  hit(1, top + 1, w - 4, bot - top - 4, { tip: LAYN[layer] + " mappings. Everything on this track that follows " + (layer === ML_MAC ? "a macro" : layer === ML_RND ? "a random source" : layer === ML_MOD ? "a modulator" : "what the hand does") + ". " + srcName(layer, src) + " is being mapped: drag a knob for how far it moves it. Here, drag a MIN or a MAX up and down, click a row's square to switch it off and on, its X to take it away, its place to show it. Escape, or DONE, gives the browser back" });
  rect(7, top + 7, 5, 1, hue); text(17, top + 4, fitw(LAYN[layer] + " MAPPINGS", w - 46 - tw(cnt) - 22), INK);
  button(w - 40, top + 2, 34, 10, "DONE", false, { tip: "End mapping: the browser comes back. Or press Escape", click: mapEnd }, hue);
  text(w - 46 - tw(cnt), top + 4, cnt, DIM);
  [[X1, layer === ML_MAC ? "MACRO" : "SOURCE", X2 - X1], [X2, "WHERE", X3 - X2], [X3, "VALUE", X4 - X3], [X4, "MIN", X5 - X4], [X5, "MAX", NW + 2]].forEach(([x, s, cw]) => text(x, top + 17, fitw(s, cw - 2), DIM));
  rect(4, top + 26, w - 10, 1, GREY);
  if (!rows.length) text(14, top + 31, "NOTHING FOLLOWS " + (layer === ML_MAC ? "A MACRO" : layer === ML_RND ? "A RANDOM SOURCE" : layer === ML_MOD ? "A MODULATOR" : "THE HAND") + " YET.", DIM);
  rows.slice(0, room).forEach((row, i) => {
    const { m, q, d } = row, y = top + 31 + i * RH, off = m[4] & 1, mine = m[3] === src, h2 = srcHue(layer, m[3]), c = off ? GREY : mine ? h2 : fade(h2, 0.6), bi = biOf(m), inst = m[0], param = m[1], sn = srcName(layer, m[3]);
    const d1 = (dd) => (dd.dx - dd.dy) / 110, keepAmt = (a) => Math.abs(a) < 0.011 ? (a < 0 ? -0.011 : 0.011) : clamp(a, -1, 1);       // (a MIN or a MAX dragged here never takes the mapping away: X does)
    const qn = q && q.kind !== 0 ? Math.max(1, Math.round(q.max - q.min)) : 0, snap = (v) => qn ? Math.round(clamp(v) * qn) / qn : clamp(v);      // (a stepped value: its ends on its steps, in its own words: 9.8)
    const wordAt = (u) => q ? wordsOf(CAT, q, qn ? q.min + Math.round(clamp(u) * qn) : clamp(u)) : (u < 0 ? "-" : u > 0 ? "+" : "") + (param === MP_VEL ? Math.round(Math.abs(u) * 100) + " %" : Math.round(Math.abs(u) * LATE_MS) + " MS");
    const ends = layer === ML_MAC ? [m[5], m[6]] : q ? (bi ? [row.v - Math.abs(m[5]), row.v + Math.abs(m[5])] : [row.v, row.v + m[5]]) : bi ? [-Math.abs(m[5]), Math.abs(m[5])] : [0, m[5]];
    if (mine) rect(3, y - 2, w - 8, RH, WELL);          // the source being mapped: its rows stand out
    const o1 = hit(4, y - 2, 9, RH, { tip: sn + " to " + row.value + " of " + row.where + (off ? ": switched off. Click to switch it on" : ": on. Click to switch it off; it is kept" + (layer === ML_MAC ? ", and lets the knob go" : "")),
      click: () => { send("w_map", t, inst, param, layer, m[3], 3, off ? 1 : 0); say(sn + " TO " + row.value + " OF " + row.where + (off ? " IS ON AGAIN." : " IS SWITCHED OFF.")); } });
    box(5, y, 6, 6, o1 ? INK : c); if (!off) rect(7, y + 2, 2, 2, c);
    const o2 = hit(13, y - 2, X2 - 15, RH, { tip: sn + (mine ? ", the source being mapped" : ". Click to map this one instead"), click: () => { if (!mine) { mapping = { layer, src: m[3], t }; say("MAPPING " + sn + "."); } } });
    text(X1, y, fitw(sn, X2 - X1 - 2), o2 && !mine ? INK : c);
    const o3 = hit(X2 - 2, y - 2, X4 - X2 - 2, RH, { tip: row.value + " of " + row.where + ". Click to show it among the devices", click: () => {
      if (row.pad >= 0) { noteIs(36 + row.pad); send("w_padsel", t, row.pad); }
      if (d.role === "layer" || d.role === "pad") layChoose(t, row.pad, Math.max(0, laysOf(t, row.pad).indexOf(d)));
      chooseDevice(d.role === "strip" ? "strip" : d.role === "ins" ? "ins" + d.at : d.role === "mix" ? "mix" : "sound");
      say(row.value + " OF " + row.where + ".");
    } });
    text(X2, y, fitw(row.where, X3 - X2 - 2), off ? GREY : o3 ? INK : DIM); text(X3, y, fitw(row.value, X4 - X3 - 2), off ? GREY : o3 ? INK : DIM);
    const cell = (x, s, tip, start, dragTo, said) => {
      let last = null;
      const cw = x === X4 ? X5 - X4 - 2 : NW, over = hit(x - 2, y - 2, cw, RH, dragTo ? { tip, start, drag: (dd, s0) => { last = dragTo(dd, s0); }, end: () => { if (last !== null) say(said(last)); } } : { tip });
      text(x, y, fitv(s, cw), off ? GREY : dragTo ? INK : DIM);
      if (over && dragTo) rect(x, y + 8, Math.min(cw - 2, tw(fitv(s, cw))), 1, INK);
    };
    const saidEnd = (which) => () => sn + " TO " + row.value + " OF " + row.where + ": " + which + " MOVED.";
    if (layer === ML_MAC) {
      cell(X4, wordAt(ends[0]), "MIN: where " + row.value + " stands with " + sn + " at nothing. Drag up or down", () => m[5], (dd, v0) => { const v = snap(v0 + d1(dd)); send("w_map", t, inst, param, layer, m[3], 1, v); return v; }, saidEnd("MIN"));
      cell(X5, wordAt(ends[1]), "MAX: where " + row.value + " stands with " + sn + " turned all the way. Drag up or down; under the MIN, the macro turns it backwards", () => m[6], (dd, v0) => { const v = snap(v0 + d1(dd)); send("w_map", t, inst, param, layer, m[3], 2, v); return v; }, saidEnd("MAX"));
    } else if (bi) {
      const amt = (to) => { const a = keepAmt(Math.max(0.011, to)) * (m[5] < 0 ? -1 : 1); send("w_map", t, inst, param, layer, m[3], 0, a); return a; };
      cell(X4, wordAt(ends[0]), "The low end of its reach: as far under where the knob stands as the high end is over it. Drag up or down for a wider or a narrower reach", () => Math.abs(m[5]), (dd, a0) => amt(a0 - d1(dd)), saidEnd("ITS REACH"));
      cell(X5, wordAt(ends[1]), "The high end of its reach. Drag up or down for a wider or a narrower reach", () => Math.abs(m[5]), (dd, a0) => amt(a0 + d1(dd)), saidEnd("ITS REACH"));
    } else {
      cell(X4, wordAt(ends[0]), q ? "MIN: where the knob itself stands, which is where " + row.value + " is with " + sn + " at nothing. Drag up or down: the knob turns, and the MAX stays where it is" : "As played: " + sn + " throws it one way from there",
        () => ({ v: row.v, a: m[5] }), !q ? null : (dd, s0) => { const v = clamp(s0.v + d1(dd)); send("w_setinst", t, inst, param, v); send("w_map", t, inst, param, layer, m[3], 0, keepAmt(s0.v + s0.a - v)); return v; }, saidEnd("MIN"));
      cell(X5, wordAt(ends[1]), "MAX: where " + row.value + " is with " + sn + " at its full throw. Drag up or down", () => m[5], (dd, a0) => { const a = keepAmt(a0 + d1(dd)); send("w_map", t, inst, param, layer, m[3], 0, a); return a; }, saidEnd("MAX"));
    }
    const ox = hit(w - 18, y - 2, 10, RH, { tip: "Take this mapping away: " + row.value + " of " + row.where + " no longer follows " + sn, click: () => { send("w_map", t, inst, param, layer, m[3], 4, 0); say(row.value + " OF " + row.where + " NO LONGER FOLLOWS " + sn + "."); } });
    text(w - 16, y, "X", ox ? INK : GREY);
  });
  if (rows.length > room) text(14, top + 31 + room * RH, "+" + (rows.length - room) + " MORE", DIM);
  const overS = grip(w - 4, top, 8, bot - top, { id: "sideEdge", tip: "Drag to resize the mappings: the browser keeps the width", cursor: "ew-resize", start: () => w, drag: (d, v0) => { ui.bw2 = Math.max(190, Math.min(max, v0 + d.dx)); } });
  if (edgeOn(overS, "sideEdge")) rect(w - 2, top, 3, bot - top, hue);
  return w;
}

// ---------------------------------------------------------------- devices from outside (docs/M0-AUDIT.md 26)
// The page's own engine loads a device as a WebAssembly module. The server lists the ones it has in devices/index.json;
// FILE > LOAD A DEVICE takes one from this computer. With the engine on the Move or the desk host this is not used:
// that engine loads its devices itself, as native libraries.
// the devices the page loads at start: those built from devices/ and those sent to us built (devices/prebuilt), the
// second only when its sha256 is the one written beside it. One refused is said, with why, when the engine reports
let preRefused = [];
async function findDevices() {
  const out = [];
  preRefused = [];
  try {
    const list = await (await fetch("./devices/index.json", { cache: "no-store" })).json();
    for (const name of Array.isArray(list) ? list : []) {
      const path = String(name).split("/").map(encodeURIComponent).join("/"), r = await fetch("./devices/" + path, { cache: "no-store" });
      if (!r.ok) continue;
      const bytes = await r.arrayBuffer(), label = String(name).replace(/^prebuilt\//, "").replace(/\.wasm$/, "").toUpperCase();
      if (String(name).startsWith("prebuilt/")) {
        const s = await fetch("./devices/" + path + ".sha256", { cache: "no-store" }).catch(() => null), why = prebuiltWhy(bytes, s && s.ok ? await s.text() : null);
        if (why) { preRefused.push(label + " (prebuilt) is not loaded: " + why); continue; }
      }
      out.push({ name: label, bytes });
    }
  } catch {}
  return out;
}
const devPicker = document.createElement("input");
devPicker.type = "file"; devPicker.accept = ".wasm,application/wasm"; devPicker.style.display = "none";
document.body.appendChild(devPicker);
devPicker.addEventListener("change", async () => {
  const f = devPicker.files[0];
  devPicker.value = "";
  if (!f || !node) return;
  if (engine) return say("THE ENGINE IS ON " + engineName() + ", WHICH LOADS ITS OWN DEVICES FROM ITS DEVICES FOLDER. NOTHING WAS LOADED HERE.");
  const bytes = await f.arrayBuffer(), name = f.name.replace(/\.wasm$/i, "").toUpperCase().slice(0, 24);
  extDevices.push({ name, bytes: bytes.slice(0) });
  node.port.postMessage({ device: bytes, name });
});

