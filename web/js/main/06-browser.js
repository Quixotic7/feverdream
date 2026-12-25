// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- changed by this part alone, and read by others (docs/M0-AUDIT.md 602)
let bfolderOver = null;
// ---------------------------------------------------------------- the browser: what can be loaded, down the left
// Double-click a thing to load it on the chosen track, or drag it to a track. It folds to a rail, and its right edge
// is a handle.
let bscroll = 0, bsel = "", bseek = "", carry = null, bseen = false;
// A row of the list is chosen by its key, its kind and its name. Chosen by its name from elsewhere it is brought into view too, once its folder
// has been read; chosen by the arrow keys, as little as will do
function browChoose(key) { bsel = key; }
function browSeek(key) { bsel = bseek = key; }
function browPlace(n) { bplace = n; }                   // which of the places samples are in
function browFindNone() { bfind = ""; }
function browTop() { bscroll = 0; }
function browStep(key) { bsel = bkeep = key; }
function carryUp(what) { carry = what; }               // something is carried: its label, and what it is
function carryLetGo() { carry = null; }
// the box that finds a thing by name: a field of the page's own, out of sight, that takes the typing
const findIn = document.createElement("input");
findIn.type = "text"; findIn.maxLength = 20; findIn.spellcheck = false; findIn.autocapitalize = "characters";
findIn.setAttribute("aria-label", "Find in the browser");
findIn.style.cssText = "position:absolute;left:0;top:0;width:120px;height:20px;border:0;padding:0;opacity:0;pointer-events:none;font-size:16px";
document.body.appendChild(findIn);
findIn.addEventListener("input", () => { bfind = findIn.value.toUpperCase().replace(/[^ -~]/g, ""); bscroll = 0; });
findIn.addEventListener("keydown", (e) => { e.stopPropagation(); if (e.key === "Escape") { bfind = ""; findIn.value = ""; findIn.blur(); } else if (e.key === "Enter") findIn.blur(); });
findIn.addEventListener("keyup", (e) => e.stopPropagation());
findIn.addEventListener("focus", () => { bfocus = true; });
findIn.addEventListener("blur", () => { bfocus = false; });
function findFocus() { const r = cv.getBoundingClientRect(); findIn.style.left = r.left + 90 + "px"; findIn.style.top = r.top + 40 + "px"; findIn.value = bfind; findIn.focus(); }
// ---- the projects kept on the Move (the owner, 7 December 2026: "save, name and load projects on the Move itself").
// The Move does each as its own PROJECTS list does (core/app.c proj_step): opening one saves the one left first. The page
// asks (serve.c 9, 10) and shows the list the Move gives back. A project's folder has underscores; it is shown with spaces
const PJ = { OPEN: 1, NEW: 2, COPY: 3, FORGET: 4, SAVE: 5, INCR: 6, SAVEAS: 7, RENAME: 8, DEMO: 9, SAFE: 11, SURE: 132 };      // (FORGET deletes nothing by itself: the Move waits for SURE, which YES sends: 569)
let projInfo = null, projAskT = 0, projWait = null, projSafeOf = "";      // projWait: the count of things done when one was asked, until it moves; projSafeOf: whose safety copy was asked for (607)
const PJ_INCR_TIP = "Save it under the next number (NAME 1, NAME 2) and go on in that one. The one before stays as it was";
const projIncr = () => projDo(PJ.INCR, "", "SAVING " + projOpen() + " UNDER THE NEXT NUMBER.");      // (the Move's own Save Incremental, from the page: 607)
const projSafe = (f) => { projSafeOf = f; projDo(PJ.SAFE, f); };      // a project's safety copy, as it was when it was last opened, as a project of its own (607)
const projOpen = () => (projInfo ? projShow(projInfo.open) : "THE OPEN ONE");
const projDue = () => { if (projWait !== null) projList(); };      // (asked of with the list not on the screen, from the FILE menu: how it went is asked for all the same)
const projShow = (f) => String(f || "").replace(/_/g, " ").toUpperCase();
function projList() { const t = performance.now(); if (node && hostProj && t - projAskT > 1500) { projAskT = t; node.port.postMessage({ projList: true }); } }
function projDo(what, name, said) {
  if (!node || !hostProj) return say("PROJECTS ON THE MOVE: OPEN THIS PAGE FROM THE MOVE.");
  projWait = projInfo ? projInfo.seq : -1; projAskT = 0; node.port.postMessage({ projDo: { what, name: name || "" } }); if (said) say(said);
}
const projAskForget = (f) => { if (node && hostProj) node.port.postMessage({ projDo: { what: PJ.FORGET, name: f } }); };      // (the first of the two: nothing is done, nothing said)
function projGot(j) {
  projInfo = j;
  if (j.took === 2) return;
  if (j.took === 3) { projWait = null; return say("NOTHING WAS FORGOTTEN. RIGHT-CLICK THE PROJECT AND ASK AGAIN."); }
  if (j.took === 0) return say("THE MOVE IS BUSY WITH A PROJECT. TRY AGAIN IN A MOMENT.");
  if (projWait !== null && j.seq !== projWait && !j.busy) { projWait = null; say(!j.ok ? "NOT DONE: " + j.msg.toUpperCase() + "." : j.what === PJ.SAFE ? "THE SAFETY COPY OF " + projShow(projSafeOf) + " IS OPEN AS " + projShow(j.msg) + "." :
    ["", "OPENED", "NEW PROJECT", "COPY KEPT", "FORGOTTEN", "SAVED", "SAVED AS", "SAVED AS", "RENAMED", "THE DEMO, IN A NEW PROJECT"][j.what] + ": " + projShow(j.msg) + "."); }
  if (j.busy || projWait !== null) projAskT = performance.now() - 1200;                 // (asked again soon, to hear how it went)
}
function projName(it, what, def) {                      // a name for SAVE AS or RENAME: letters, numbers, - and spaces
  setTimeout(() => rename(sel.t, ...spotAt(it.kind + it.label), { save: "ask", def, what: what === PJ.RENAME ? "PROJECT NAME" : "SAVE AS", max: 40, ask: (name) => {
    name = String(name || "").trim().toUpperCase().replace(/\s+/g, " ");
    if (!name || !/^[A-Z0-9 -]+$/.test(name)) return say("A PROJECT'S NAME IS LETTERS, NUMBERS, SPACES AND -.");
    projDo(what, name, (what === PJ.RENAME ? "RENAMING TO " : "SAVING AS ") + name + ".");
  } }), 0);
}
function projRows(list) {
  if (!engine || !hostProj) { list.push({ head: "PROJECTS ON THE MOVE:", head2: "OPEN THIS PAGE FROM THE MOVE." }); return; }
  projList();
  if (!projInfo) { list.push({ head: "ASKING THE MOVE..." }); return; }
  const open = projInfo.open;
  list.push({ label: "SAVE " + projShow(open), kind: "project", pin: true, tip: "Save the open project, " + projShow(open) + ", on the Move now", act: () => projDo(PJ.SAVE, "", "SAVING " + projShow(open) + ".") });
  list.push({ label: "+ NEW PROJECT", kind: "project", pin: true, tip: "An empty project on the Move. The open one is saved first", act: () => projDo(PJ.NEW, "", "A NEW PROJECT. " + projShow(open) + " IS SAVED FIRST.") });
  if (projInfo.busy) list.push({ head: "THE MOVE IS WORKING..." });
  for (const f of projInfo.list || []) {
    const it = { label: projShow(f), kind: "project", right: f === open ? "OPEN" : "" };
    it.tip = f === open ? projShow(f) + ": the open project. Right-click to save it, save it as, rename or copy it" : projShow(f) + ". Click to open it: " + projShow(open) + " is saved first. Right-click for more";
    it.act = () => (f === open ? say(projShow(f) + " IS OPEN ALREADY.") : projDo(PJ.OPEN, f, "OPENING " + projShow(f) + ". " + projShow(open) + " IS SAVED FIRST."));
    const safe = (projInfo.safe || []).includes(f) ? [{ label: "OPEN THE SAFETY COPY", tip: "The project as it was when it was last opened, as a project of its own. Nothing is replaced", pick: () => projSafe(f) }] : [];      // (none kept: no row, 607)
    it.menu = () => openMenu(mouse.x, mouse.y, projShow(f), f === open ? [
      { label: "SAVE", tip: "Save it on the Move now", pick: () => projDo(PJ.SAVE, "", "SAVING " + projShow(f) + ".") },
      { label: "SAVE AS...", tip: "Keep it under a new name, which becomes the open project. The old one stays as it was last saved", pick: () => projName(it, PJ.SAVEAS, projShow(f)) },
      { label: "SAVE INCREMENTAL", tip: PJ_INCR_TIP, pick: projIncr },
      { label: "RENAME...", tip: "Give it another name", pick: () => projName(it, PJ.RENAME, projShow(f)) },
      { label: "SAVE A COPY", tip: "Keep a copy of it beside it, and stay in this one", pick: () => projDo(PJ.COPY, "", "A COPY OF " + projShow(f) + " IS KEPT.") },
      ...safe,
    ] : [
      { label: "OPEN", tip: "Open it. " + projShow(open) + " is saved first", pick: () => it.act() },
      ...safe,
      { label: "FORGET...", tip: "Delete it from the Move for good, with the sounds it stores", pick: () => setTimeout(() => { projAskForget(f); openMenu(mouse.x, mouse.y, "FORGET " + projShow(f) + "?", [
        { label: "YES. THIS CANNOT BE UNDONE", tip: "Its folder on the Move is deleted, with the sounds it stores", pick: () => projDo(PJ.SURE, f, "FORGETTING " + projShow(f) + ".") }]); }, 0) },
    ]);
    list.push(it);
  }
}
const bopen = {};                                       // (what the folding list kept; the kinds are a column now)
// The browser in two columns, as Live's (docs/M0-AUDIT.md 57): the kinds of thing down the left, the things of the
// chosen kind on the right, under a box to find one by name and the marks to narrow them by: what device a thing is
// for, and what sort of sound it is. A thing that can be heard has a small player under the list.
const BCATS = [["PROJECTS", "", "The projects kept on the Move: open one, save this one, name it, copy it"], ["PRESETS", "keys", "Your presets: what Save as a preset kept"], ["KITS", "drum", "Your kits: what Save the kit kept. Loaded, a track's effects stay"], ["RACKS", "fx", "Your racks: a kit or an instrument with the track's effects, MIDI effects, modulators and macros, what Save as a rack kept. A chain saved before racks were loads as one"], ["SOUNDS", "wave", "The synths' sounds"],
  ["INSTRUMENTS", "keys", "The instruments themselves: the sampler and the synths"], ["DRUM SYNTHS", "drum", "Drum synths, for a kit's pads"], ["MULTISAMPLE", "keys", "Sampled instruments, for MULTI: SFZ files and DecentSampler presets"], ["SAMPLES", "bars", "Samples, for a sampler, a kit's pad or an audio clip"],
  ["MIDI FX", "note", "MIDI effects, which change a track's notes before its instrument gets them"], ["AUDIO FX", "fx", "Effects, for a track's chain"], ["SEQUENCERS", "steps", "What plays a track's clips"], ["TAGS", "", "Your own tags for samples: made, renamed and forgotten here"]];
// What a preset of yours is tagged (docs/M0-AUDIT.md 106): the first tag a FIZZ sound came with, else YOURS.
const tagOf = new WeakMap();
function presetTag(q) {
  if (!tagOf.has(q)) { let g = ""; try { const j = JSON.parse(q.text); if (j && Array.isArray(j.tags) && j.tags[0]) g = String(j.tags[0]).toUpperCase().slice(0, 8); } catch { } tagOf.set(q, g || "YOURS"); }
  return tagOf.get(q);
}
const SOUND_TAG = { BASS: "BASS", "FM BASS": "BASS", LEAD: "LEAD", PAD: "PAD", PLUCK: "PLUCK", NYLON: "PLUCK", STEEL: "PLUCK", HARP: "PLUCK", MUTED: "PLUCK", KOTO: "PLUCK", "E PIANO": "KEYS", ORGAN: "KEYS", BELL: "BELL", BRASS: "BRASS",
  EP: "KEYS", CLAV: "KEYS", "GLASS PAD": "PAD", HOLLOW: "PAD", STRINGS: "PAD", DRONE: "PAD", "SQUARE LEAD": "LEAD", METAL: "BELL", MARIMBA: "PLUCK", WOBBLE: "BASS", FEEDBACK: "FX", "NOISE-ISH": "FX" };     // (FM TONE's, by FIZZ's kinds)
const FX_TAG = { DRIVE: "DIRT", CRUSH: "DIRT", LOFI: "DIRT", FILTER: "TONE", EQ: "TONE", COMP: "DYNAMICS", GATE: "DYNAMICS", "PULSE GATE": "DYNAMICS", STUTTER: "MOVEMENT", RESONATOR: "TONE", PITCH: "TONE", TREMOLO: "MOVEMENT", CHORUS: "MOVEMENT", WOBBLE: "MOVEMENT", DELAY: "SPACE", REVERB: "SPACE",
  "CAT DELAY": "SPACE", "CAT VERB": "SPACE", ECHO: "SPACE", BLACKHOLE: "SPACE", "TAPE ECHO": "SPACE", "CAT LOFI": "DIRT", DESTROY: "DIRT", CASSETTE: "DIRT", RINGS: "DIRT",
  "CAT COMP": "DYNAMICS", DUCK: "DYNAMICS", LIMIT: "DYNAMICS", "CAT CHOR": "MOVEMENT", FLANGER: "MOVEMENT", PHASER: "MOVEMENT", MOTION: "MOVEMENT", "DJ EQ": "TONE" };
const drumTag = (n) => /KICK/.test(n) ? "KICK" : /SNARE|RIM/.test(n) ? "SNARE" : /CLAP|SNAP/.test(n) ? "CLAP" : /HAT|OPEN/.test(n) ? "HAT" : /TOM/.test(n) ? "TOM" : /CRASH|RIDE/.test(n) ? "CYMBAL" : "PERC";
let bcat = "SOUNDS", bfind = "", bfocus = false;
// Marks (docs/M0-AUDIT.md 64): the stars, none to five, and the tags a person gives a sample. Kept in this browser
// with their presets and kits. A mark remembers what its sample is called and where it is, so that every marked
// sample can be listed whatever folder is open.
const marks = () => library.marks || (library.marks = {}), userTags = () => library.tags || (library.tags = []);
const markOf = (key) => marks()[key] || { r: 0, t: [] };
function markSet(it, change) {
  const was = markOf(it.mk), m = { r: was.r | 0, t: [...(was.t || [])], name: it.label, ref: it.ref };
  change(m);
  if (!m.r && !m.t.length) delete marks()[it.mk]; else marks()[it.mk] = m;
  keepLibrary();
}
function star(x, y, col) { rect(x + 2, y, 1, 5, col); rect(x, y + 2, 5, 1, col); rect(x + 1, y + 1, 3, 3, col); }      // a small star: five dots across
function tagNew(then) {                                 // a tag of your own, named in the field every name is typed in
  rename(sel.t, ...spotAt(), { save: "ask", def: "", what: "TAG", ask: (name) => {
    name = name.toUpperCase();
    if (!name) return say("A TAG NEEDS A NAME.");
    if (!userTags().includes(name)) userTags().push(name);
    keepLibrary();
    if (then) then(name);
    say("YOUR TAG " + name + (then ? " IS ON IT." : " IS MADE. A RIGHT-CLICK ON A SAMPLE, A PRESET OR A KIT OF YOURS PUTS IT ON."));
  } });
}
// Your tags on a preset or a kit of yours (docs/M0-AUDIT.md 109): kept on it, as { tags } beside its name
const keptTags = (one) => one.tags || [];
const tagUses = (tg) => Object.values(marks()).filter((m) => (m.t || []).includes(tg)).length + [...library.presets, ...library.kits].filter((q) => keptTags(q).includes(tg)).length;
function keptTagMenu(one) {
  const has = (tg) => keptTags(one).includes(tg), put = (tg) => { one.tags = has(tg) ? keptTags(one).filter((q) => q !== tg) : [...keptTags(one), tg]; keepLibrary(); say(has(tg) ? "YOUR TAG " + tg + " IS ON " + one.name + "." : "YOUR TAG " + tg + " IS OFF " + one.name + "."); };
  openMenu(mouse.x, mouse.y, "TAGS OF " + one.name, [...userTags().map((tg) => ({ label: tg, on: has(tg), tip: has(tg) ? "Take your tag " + tg + " off " + one.name : "Put your tag " + tg + " on " + one.name, pick: () => put(tg) })),
    { label: "NEW TAG...", tip: "Make a tag of your own and put it on " + one.name, pick: () => setTimeout(() => tagNew((name) => { if (!has(name)) { one.tags = [...keptTags(one), name]; keepLibrary(); } }), 0) }]);
}
function tagMenu(it) {
  const has = (tg) => markOf(it.mk).t.includes(tg);
  openMenu(mouse.x, mouse.y, "TAGS OF " + it.label, [...userTags().map((tg) => ({ label: tg, on: has(tg), tip: has(tg) ? "Take your tag " + tg + " off " + it.label : "Put your tag " + tg + " on " + it.label,
    pick: () => markSet(it, (m) => { const i = m.t.indexOf(tg); if (i >= 0) m.t.splice(i, 1); else m.t.push(tg); }) })),
    { label: "NEW TAG...", tip: "Make a tag of your own and put it on " + it.label, pick: () => setTimeout(() => tagNew((name) => markSet(it, (m) => { if (!m.t.includes(name)) m.t.push(name); })), 0) }]);
}
function sampleMenu(it) {
  const r = markOf(it.mk).r;
  openMenu(mouse.x, mouse.y, it.label, [{ label: "LOAD ON " + (rxPlaced(shownT()) >= 0 ? "STATION " + (rxPlaced(shownT()) + 1) : loName()), tip: "As a double-click does", pick: () => loadOn(it, shownT()) },
    ...[5, 4, 3, 2, 1, 0].map((n) => ({ label: n ? n + (n > 1 ? " STARS" : " STAR") : "NO STARS", on: r === n, tip: n ? "Give " + it.label + " " + n + (n > 1 ? " stars" : " star") : "Take its stars away", pick: () => markSet(it, (m) => { m.r = n; }) })),
    { label: "TAGS...", tip: "Put your own tags on " + it.label + ", or take them off", pick: () => setTimeout(() => tagMenu(it), 0) },
    ...(it.ref && it.ref.place === 0 ? libMenu(it.ref.rel, false, it.label) : [])]);
}
// a sample as a row of the browser, from what it is: a starter sound, or a file in a library
function sampleItem(label, ref, tag) {
  const it = ref.builtin !== undefined
    ? { label, kind: "sample", dev: "STARTER", tag, mk: "builtin:" + ref.builtin, ref, hear: { builtin: ref.builtin }, load: (t) => loadStarter(t, ref.builtin, label) }
    : { label, kind: "sample", tag, mk: "lib:" + ref.place + ":" + ref.rel, ref, hear: { url: libBase + "/libfile/" + ref.place + "/" + enc(ref.rel) },
      load: (t) => (libFar || ref.place === 4 ? loadFar(t, libBase + "/libfile/" + ref.place + "/" + enc(ref.rel), ref.file, label) : loadHostFile(t, ref.path, label)) };
  it.menu = () => sampleMenu(it);
  return it;
}
function markedItems(f) {                               // every marked sample that the chosen stars and tag let through
  const mine = userTags().includes(f.tag);
  return Object.values(marks()).filter((m) => m.ref && (m.r | 0) >= (f.stars | 0) && (!mine || (m.t || []).includes(f.tag))).map((m) => sampleItem(m.name, m.ref, "")).sort((a, b) => markOf(b.mk).r - markOf(a.mk).r || (a.label < b.label ? -1 : 1));
}
function loadStarter(t, i, label) {                     // a starter sound onto a track: a kit's chosen pad, a sampler, or an audio track's chosen clip
  const T = tr(t), nm = names[t] || "TRACK " + (t + 1), pad = t === sel.t ? curSlot(t) : 0;
  if (T.type === 3) {
    return void audioInto(t, takeSpot(t), label, (at) => send("w_builtin", t, at, i), "builtin:" + i);
  }
  if (T.type === 4) return say(nm + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
  if (isRadio(t)) { const k = rxTakes(t); if (k >= 0) { send("w_builtin", t, k, i); rxLanded(t, k, label); } return; }
  if (T.type === 0 && !smpLike(T)) return say(nm + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
  send("w_builtin", t, T.type === 2 ? pad : poolSlot(t), i); say("LOADED " + label + (T.type === 2 ? " ON " + slotWords(t, pad) + " OF " : " ON ") + nm);
}
// A name that nothing in the list has yet: the one asked for, or it with the next number after it
function freeName(base, taken) {
  const b = tidy(base) || "MINE", has = (s) => taken.some((q) => sameName(q, s));
  if (!has(b)) return b;
  for (let n = 2; n < 1000; n++) { const s2 = b.slice(0, 11 - String(n).length - 1).trim() + " " + n; if (!has(s2)) return s2; }
  return b;
}
// One of your presets or kits, by a right-click on it in the browser: loaded, given another name, copied, forgotten
// A kit or a preset of yours renamed where it stands in the browser's list (docs/M0-AUDIT.md 106): from its menu, by a
// second click on it once it is chosen, or by Command or Control with R
let browList = [], bkeep = "";                          // bkeep: a row chosen by the keys, brought into view as little as will do                                      // the rows of the browser's list as last drawn, for the arrow keys
const browAt = new Map();                               // where each row of the list was drawn last: its key, to where its name begins
let renameWait = 0;
// What a kit of yours is, said one way everywhere (the browser's rows, a rename, FORGET): an effects rack, a rack (a kit with its effects:
// the RACKS list), or a kit (BETA-18-REVIEW-2 T7, docs/M0-AUDIT.md 321)
const kitWord = (k, inRacks = kitKind(k.text).chain) => (fxRack(k) ? "EFFECTS RACK" : inRacks ? "RACK" : "KIT");
const kitRowKind = (k, inRacks) => "your " + kitWord(k, inRacks).toLowerCase();
function keptRename(kind, one) {
  const list = kind === "kit" ? library.kits : library.presets, same = (q) => q !== one && (kind === "kit" || (q.device === one.device && isChain(q) === isChain(one))), what = kind === "kit" ? kitWord(one, ui.bcat === "RACKS") : (one.device || "") + (isChain(one) ? " RACK" : " PRESET");     // (an effects rack is never called a kit: 286)
  const rowKey = (nm) => (kind === "kit" ? kitRowKind(one, ui.bcat === "RACKS") : one.device + (isChain(one) ? " chain" : " preset")) + nm, key = rowKey(one.name);     // (the row's own key, as its list makes it: 321)
  rename(sel.t, ...spotAt(key), { save: "ask", def: one.name, what, ask: (name) => {
    if (!name || name === one.name) return;
    if (list.some((q) => same(q) && sameName(q.name, name))) return say("YOU HAVE A " + what + " CALLED " + name + " ALREADY. IT KEEPS ITS NAME, AND SO DOES THIS ONE.");
    const was = one.name; one.name = name; try { const j = JSON.parse(one.text); j.name = name; one.text = JSON.stringify(j); } catch {}
    keepLibrary(); bsel = rowKey(name);
    say("YOUR " + what + " " + was + " IS NOW " + name + ".");
  } });
}
function keptMenu(kind, one) {
  const list = kind === "kit" ? library.kits : library.presets, same = (q) => q !== one && (kind === "kit" || (q.device === one.device && isChain(q) === isChain(one))), what = kind === "kit" ? kitWord(one, ui.bcat === "RACKS") : (one.device || "") + (isChain(one) ? " RACK" : " PRESET");     // (an effects rack is never called a kit: 286)
  const named = (q, name) => { q.name = name; try { const j = JSON.parse(q.text); j.name = name; q.text = JSON.stringify(j); } catch {} };
  openMenu(mouse.x, mouse.y, "YOUR " + what + " " + one.name, [
    { label: "LOAD ON " + loName(), tip: "As a double-click does", pick: () => setTimeout(() => (kind === "kit" ? loadOn(fxRack(one) ? { label: one.name, fxr: one, load: (t) => loadFxRack(one, t) }      // (on the return shown, or the track: 286)
      : { label: one.name, chain: ui.bcat === "RACKS", load: (t) => loadKit(one, t, ui.bcat === "RACKS") }, shownT()) : showMaster && strip >= 0 ? loadPresetStrip(one, strip) : loadPreset(one, sel.t)), 0) },
    { label: "RENAME", tip: "Give your " + what.toLowerCase() + " " + one.name + " another name. A second click on it in the list does the same, and so does Command or Control with R", pick: () => setTimeout(() => keptRename(kind, one), 0) },
    { label: "TAGS...", tip: "Put a tag of yours on " + one.name + ", or take one off. The browser's tag buttons then show only what carries it", pick: () => setTimeout(() => keptTagMenu(one), 0) },
    { label: "MAKE A COPY", tip: "A second one like it, under the next free name", pick: () => { const copy = JSON.parse(JSON.stringify({ ...one, sound: undefined, sounds: undefined })); if (one.sound) copy.sound = one.sound; if (one.sounds) copy.sounds = one.sounds;
      named(copy, freeName(one.name, list.filter((q) => kind === "kit" || q.device === one.device).map((q) => q.name))); list.push(copy); keepLibrary(); say("COPIED YOUR " + what + " " + one.name + " AS " + copy.name + "."); } },
    { label: "FORGET", tip: "Delete your " + what.toLowerCase() + " " + one.name + " from this browser. Projects that used it keep what they took from it", pick: () => setTimeout(() => openMenu(mouse.x, mouse.y, "FORGET " + one.name + "?", [
      { label: "YES. THIS CANNOT BE UNDONE", pick: () => { if (kind === "kit") library.kits = library.kits.filter((q) => q !== one); else library.presets = library.presets.filter((q) => q !== one); keepLibrary(); say("FORGOT YOUR " + what + " " + one.name + "."); } },
      { label: "NO, KEEP IT", pick: () => {} }]), 0) }]);
}
// The sample libraries of the engine's host (docs/M0-AUDIT.md 58): the person's own samples and the Move's factory
// ones, where the page controls an engine that has them. The host lists a folder (GET lib/P/...) and hands out a
// file to be heard (GET libfile/P/...); it writes nothing and names nothing outside the two. A sample is loaded by
// its path on that host: the project points at the file where it is.
const LIBS = [{ name: "STARTER", has: true }, { name: "MY SAMPLES", has: false }, { name: "MOVE LIBRARY", has: false }, { name: "PROJECTS", has: true }];      // (the last: the sounds projects keep themselves, docs/M0-AUDIT.md 119)
let projLib = false;                                    // the host lists its projects' kept sounds (its place 4)
let bplace = 0;
const bpath = ["", "", "", ""], libCache = new Map(), enc = (rel) => rel.split("/").map(encodeURIComponent).join("/");
// Where the libraries are (docs/M0-AUDIT.md 63): this page's own host when that is an engine's; else the Move on the
// network (move.local, or ?move=name:port), which lets a page of this computer read them. From there a file cannot be
// pointed at, the engine being in this browser: it is fetched and put into this page's engine, as a file of this
// computer's is.
const MOVE_AT = "http://" + (new URLSearchParams(location.search).get("move") || "move.local:7730");
let libBase = ".", libFar = false;
const libWhere = () => (libFar ? "the Move at " + MOVE_AT.slice(7) : engineName().toLowerCase());
async function libProbe(far) {
  libBase = far ? MOVE_AT : "."; libFar = far;
  for (const p of [0, 1]) try { const r = await fetch(libBase + "/lib/" + p, { cache: "no-store", signal: AbortSignal.timeout(4000) }); if (r.ok) { libCache.set(p + ":", await r.json()); LIBS[p + 1].has = true; } } catch {}
  projLib = false; try { const r = await fetch(libBase + "/lib/4", { cache: "no-store", signal: AbortSignal.timeout(4000) }); if (r.ok) { libCache.set("4:", await r.json()); projLib = true; } } catch {}
  for (const p of [0, 3]) try { const r = await fetch(libBase + "/lib/inst/" + p, { cache: "no-store", signal: AbortSignal.timeout(4000) }); if (r.ok) { libCache.set("i" + p + ":", await r.json()); instLibs[p] = true; } } catch {}
  try { const r = await fetch(libBase + "/lib/2", { cache: "no-store", signal: AbortSignal.timeout(4000) }); if (r.ok) { const j = await r.json(); libCache.set("2:", j); moveKits = j.dirs.length + j.files.length > 0; } } catch {}
}
// The Move's own kits (docs/M0-AUDIT.md 64): the engine's host lists them (place 2 of its libraries) and hands one
// out written as a kit of Feverdream's, each pad naming one of the Move's samples where it lies. Where the engine is
// in this page and the Move is across the network, the kit's samples are fetched and kept by the page, as one sample
// loaded from there is.
let moveKits = false, kplace = 0;
const kitLabel = (file) => file.replace(/\.json$/i, "").replace(/ Kit(?= |$)/i, "").toUpperCase();
function moveKitRows() {
  const top = libList(2, ""), rows = [];
  if (!top) return [{ head: "READING THE MOVE'S KITS..." }];
  for (const dir of top.dirs) {
    const L = libList(2, dir);
    if (!L) { rows.push({ head: "READING " + dir.toUpperCase() + "..." }); continue; }
    L.files.forEach((f) => { const rel = dir + "/" + f, label = kitLabel(f), row = { label, kind: "Move kit", tag: dir.toUpperCase(), icon: "drum", kit: () => fetchMoveKit(rel, label), load: (t) => loadMoveKit(rel, label, t) };
      row.menu = () => openMenu(mouse.x, mouse.y, "THE MOVE'S KIT " + label, [{ label: "LOAD ON " + loName(), tip: "As a double-click does", pick: () => setTimeout(() => loadOn(row, shownT()), 0) }]);     // (on what is shown, as every LOAD ON row: BETA-18-REVIEW-2 R1, 304)
      rows.push(row); });
  }
  if (!rows.length) rows.push({ head: "NONE FOUND." });
  return rows;
}
const moveKitGot = new Map();                         // the last few of the Move's kits read: a kit tried and then kept is read once
async function fetchMoveKit(rel, label) {
  if (moveKitGot.has(rel)) return moveKitGot.get(rel);
  try {
    const r = await fetch(libBase + "/lib/kit/2/" + enc(rel), { cache: "no-store" });
    if (!r.ok) throw new Error("not there");
    const text = await r.text(), j = JSON.parse(text), k = { name: j.name || label, text, sounds: [], move: true };
    if (libFar) {                                       // the engine is in this page: the kit's samples are fetched from the Move
      const root = (libCache.get("1:") || {}).dir || "", pads = j.devices.filter((d) => d.role === "pad" && d.path && root && d.path.startsWith(root + "/"));
      say("FETCHING THE " + pads.length + " SOUNDS OF " + k.name + " FROM THE MOVE...");
      await Promise.all(pads.map(async (d) => {
        try { const q = await fetch(libBase + "/libfile/1/" + enc(d.path.slice(root.length + 1)), { cache: "no-store" });
          if (q.ok) k.sounds.push({ slot: d.at, name: d.path.slice(d.path.lastIndexOf("/") + 1).replace(/\.[^.]+$/, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23), wav: new Uint8Array(await q.arrayBuffer()) }); } catch {}
      }));
    }
    if (moveKitGot.size >= 4) moveKitGot.delete(moveKitGot.keys().next().value);
    moveKitGot.set(rel, k);
    return k;
  } catch { say("COULD NOT READ THE MOVE'S KIT " + label + "."); return null; }
}
async function loadMoveKit(rel, label, t) {
  if (tr(t).type !== 2) return say(trackName(t) + " IS NOT A KIT. A KIT GOES ON A KIT TRACK.");
  const seq = kitSeqNext(), k = await fetchMoveKit(rel, label);
  if (k && seq === kitSeq) loadKit(k, t);
}
async function loadFar(t, url, file, label) {           // a file of the Move's, from a page whose engine is here: fetched, then loaded as this computer's own would be
  if (tr(t).type === 4) return say((names[t] || "") + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
  const st = isRadio(t) ? rxTakes(t) : -1;
  if (isRadio(t)) { if (st < 0) return; }
  else if (tr(t).type === 0 && !smpLike(tr(t)) && !isZones(t)) return say((names[t] || "") + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
  const spot = tr(t).type === 3 ? takeSpot(t) : st >= 0 ? { st } : null;     // (where it was let go, before the wait: 565)
  const forProj = proj;
  say("FETCHING " + label + (libFar ? " FROM THE MOVE..." : "..."));
  try {
    const r = await fetch(url, { cache: "no-store" });
    if (!r.ok) throw new Error("not there");
    const ab = await r.arrayBuffer();
    if (forProj !== proj) return otherSaid();
    if (t !== sel.t || showMaster) select(t, tr(t).clip >= 0 ? tr(t).clip : 0);
    await loadFile({ name: file, arrayBuffer: async () => ab }, false, spot);
  } catch { rxMissed(); say("COULD NOT FETCH " + label + " FROM THE MOVE."); }
}
function libList(place, rel) {                          // a folder's listing, asked for once; null while it is on its way
  const key = place + ":" + rel;
  if (!libCache.has(key)) {
    libCache.set(key, null);
    fetch(libBase + "/lib/" + place + (rel ? "/" + enc(rel) : ""), { cache: "no-store" }).then((r) => (r.ok ? r.json() : Promise.reject())).then((j) => libCache.set(key, j)).catch(() => libCache.set(key, { dirs: [], files: [], bad: true }));
  }
  return libCache.get(key);
}
function loadHostFile(t, path, label) {                     // a file of the host's onto a track: a kit's chosen pad, a sampler, or an audio track's chosen clip
  const T = tr(t), nm = names[t] || "TRACK " + (t + 1);
  if (T.type === 4) return say(nm + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
  if (isZones(t)) return zonesAdd(t, [{ path, name: path.slice(path.lastIndexOf("/") + 1) }]);
  const st = isRadio(t) ? rxTakes(t) : -1;
  if (isRadio(t)) { if (st < 0) return; }
  else if (T.type === 0 && !smpLike(T)) return say(nm + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
  if (path.length >= 160) return rxMissed(), say("THAT FILE'S PATH IS " + path.length + " LETTERS LONG, AND A PROJECT KEEPS 159 AT THE MOST. MOVE OR RENAME IT.");
  if (T.type === 3) {
    return void audioInto(t, takeSpot(t), label, (at) => send("w_padfile", t, at, path), path);
  }
  if (st >= 0) { send("w_padfile", t, st, path); return rxLanded(t, st, label); }
  const slot = T.type === 2 ? (t === sel.t ? curSlot(t) : 0) : poolSlot(t);
  send("w_padfile", t, slot, path);
  say("LOADED " + label + (T.type === 2 ? " ON " + slotWords(t, slot) + " OF " : " ON ") + nm);
}
// a sound file's samples, for hearing it: a WAV or an AIFF, folded to one channel, its first thirty seconds
function pcmOf(ab) {
  const v = new DataView(ab), id = (o) => String.fromCharCode(v.getUint8(o), v.getUint8(o + 1), v.getUint8(o + 2), v.getUint8(o + 3));
  if (ab.byteLength < 44) return null;
  let ch = 0, bits = 0, rate = 0, at = -1, bytes = 0, little = true, float = false;
  if (id(0) === "RIFF" && id(8) === "WAVE") {
    for (let o = 12; o + 8 <= ab.byteLength;) {
      const k = id(o), n = v.getUint32(o + 4, true);
      if (k === "fmt ") { let tag = v.getUint16(o + 8, true); ch = v.getUint16(o + 10, true); rate = v.getUint32(o + 12, true); bits = v.getUint16(o + 22, true); if (tag === 0xFFFE && n >= 26) tag = v.getUint16(o + 32, true); float = tag === 3; if (tag !== 1 && tag !== 3) return null; }
      else if (k === "data") { at = o + 8; bytes = Math.min(n, ab.byteLength - at); break; }
      o += 8 + n + (n & 1);
    }
  } else if (id(0) === "FORM" && (id(8) === "AIFF" || id(8) === "AIFC")) {
    little = false;
    for (let o = 12; o + 8 <= ab.byteLength;) {
      const k = id(o), n = v.getUint32(o + 4);
      if (k === "COMM") {
        ch = v.getUint16(o + 8); bits = v.getUint16(o + 14);
        const e = (v.getUint16(o + 16) & 0x7FFF) - 16383 - 63; rate = (v.getUint32(o + 18) * 4294967296 + v.getUint32(o + 22)) * Math.pow(2, e);
        if (id(8) === "AIFC" && n >= 22) { const cmp = id(o + 26); little = cmp === "sowt"; float = cmp === "fl32" || cmp === "FL32"; if (!little && !float && cmp !== "NONE" && cmp !== "twos") return null; }
      } else if (k === "SSND") { const off = v.getUint32(o + 8); at = o + 16 + off; bytes = Math.min(n - 8 - off, ab.byteLength - at); }
      o += 8 + n + (n & 1);
    }
  } else return null;
  const bps = (bits + 7) >> 3;
  if (at < 0 || ch < 1 || ch > 8 || bps < 1 || bps > 4 || rate < 1000 || (float && bps !== 4)) return null;
  const frames = Math.min(Math.floor(bytes / (ch * bps)), Math.floor(rate * 30)), pcm = new Float32Array(frames);
  for (let i = 0; i < frames; i++) {
    let x = 0;
    for (let c = 0; c < ch; c++) {
      const o = at + (i * ch + c) * bps;
      x += float ? v.getFloat32(o, little) : bps === 1 ? (little ? (v.getUint8(o) - 128) / 128 : v.getInt8(o) / 128) : bps === 2 ? v.getInt16(o, little) / 32768
        : bps === 3 ? (little ? (v.getUint8(o) | v.getUint8(o + 1) << 8 | v.getInt8(o + 2) << 16) : (v.getInt8(o) << 16 | v.getUint8(o + 1) << 8 | v.getUint8(o + 2))) / 8388608 : v.getInt32(o, little) / 2147483648;
    }
    pcm[i] = x / ch;
  }
  pcm.rate = rate;
  return pcm;
}
const bfilt = {};                                       // by kind: { dev, tag }, each "" for all
const bunf = new Set();                                // the instruments unfolded in the browser, to show their sounds
// A device's sounds shown in the browser (docs/M0-AUDIT.md 105): the instruments, that one unfolded, the sound in use chosen and in view
function showPresets(t) {
  const T = tr(t), e = ENGINES[T.engine], own = devName(t), key = own && library.presets.some((q) => q.name === own) ? e + " preset" + own : e + " sound" + PRESETS[T.engine][T.preset || 0];
  ui.bopen = true; browseTo("INSTRUMENTS"); bfind = ""; findIn.value = ""; bunf.add(e); browSeek(key); keep();
  say(e + "'S SOUNDS ARE IN THE BROWSER: " + (PRESETS[T.engine].length) + " OF ITS OWN" + (own ? ", AND YOURS." : "."));
}
function browseTo(cat) { if (bcat !== cat) { bcat = cat; bscroll = 0; } ui.bcat = cat; }
function browserItems(cat) {
  const list = [], nm = (t) => names[t] || "TRACK " + (t + 1), pad = (t) => t === sel.t ? curSlot(t) : 0;
  if (cat === "PRESETS") {                              // a person's own: what EDIT > SAVE AS A PRESET kept
    const mine = library.presets.filter((p) => !isChain(p));      // (a synth's chains are under CHAINS: 139)
    if (!mine.length) list.push({ head: "NONE YET.", head2: "EDIT > SAVE AS A PRESET" });
    mine.forEach((p) => { const f = presetFor(p); list.push({ label: p.name, kind: f.device + " preset", dev: f.device, tag: f.kind.toUpperCase(), right: f.device, utags: keptTags(p), rename: () => keptRename("preset", p), icon: f.kind === "instrument" ? "keys" : f.kind === "pad" ? "drum" : f.kind === "sampler" ? "bars" : "fx", pre: p, load: (t) => loadPreset(p, t), menu: () => keptMenu("preset", p) }); });
  }
  if (cat === "KITS" && moveKits && kplace === 1) list.push(...moveKitRows());
  else if (cat === "KITS") {
    const kits = library.kits.filter((k) => !kitKind(k.text).chain);
    if (!kits.length) list.push({ head: "NONE YET.", head2: "EDIT > SAVE THE KIT" });
    kits.forEach((k) => list.push({ label: k.name, kind: kitRowKind(k, false), icon: "drum", utags: keptTags(k), rename: () => keptRename("kit", k), kit: () => k, load: (t) => loadKit(k, t), menu: () => keptMenu("kit", k) }));
  } else if (cat === "RACKS") {                        // a kit with its effects: saved as a chain, or a kit saved before chains were that holds effects (docs/M0-AUDIT.md 138)
    const chains = library.kits.filter(kitRack), synths = library.presets.filter(isChain);
    if (!chains.length && !synths.length && !library.kits.some(fxRack)) list.push({ head: "NONE YET.", head2: "EDIT > SAVE AS A RACK" });
    library.kits.filter(fxRack).forEach((k) => list.push({ label: k.name, kind: kitRowKind(k, true), icon: "fx", tag: "EFFECTS", utags: keptTags(k), rename: () => keptRename("kit", k), fxr: k, load: (t) => loadFxRack(k, t), menu: () => keptMenu("kit", k) }));     // (281; never a kit, so never heard on a kit track: 286)
    chains.forEach((k) => list.push({ label: k.name, kind: kitRowKind(k, true), icon: "fx", tag: "KIT", utags: keptTags(k), rename: () => keptRename("kit", k), kit: () => k, chain: true, load: (t) => loadKit(k, t, true), menu: () => keptMenu("kit", k) }));
    synths.forEach((p) => { const f = presetFor(p); list.push({ label: p.name, kind: f.device + " chain", dev: f.device, tag: "INSTRUMENT", right: f.device, icon: "keys", utags: keptTags(p), rename: () => keptRename("preset", p), load: (t) => loadChain(p, t, f), menu: () => keptMenu("preset", p) }); });      // a synth's (docs/M0-AUDIT.md 139)
  }
  // an instrument's sounds: the ones it comes with, then your own presets for it
  const soundRows = (e, ei, ind) => [...PRESETS[ei].map((label, pi) => ({ label, kind: e + " sound", dev: e, ind, tag: (e === "FM TONE" && CAT.ptags && CAT.ptags[pi]) || SOUND_TAG[label] || "", hear: { sound: [ei, pi] }, load: (t) => {
      const was = tr(t).type;
      if (putInst(t, ei, pi) && (was === 0 || was === 4)) say("LOADED " + label + " ON " + nm(t));
    } })), ...(ind ? library.presets.map((q) => [q, presetFor(q)]).filter(([, f]) => f.here && f.kind === "instrument" && f.device === e)
      .map(([q, f]) => ({ label: q.name, kind: f.device + " preset", dev: e, ind, tag: presetTag(q), utags: keptTags(q), icon: "keys", rename: () => keptRename("preset", q), pre: q, load: (t) => loadPreset(q, t), menu: () => keptMenu("preset", q) })) : [])];
  if (cat === "SOUNDS") ENGINES.forEach((e, ei) => list.push(...soundRows(e, ei, 0)));
  if (cat === "INSTRUMENTS") {                          // the sampler is one of them, as in Live: any of them takes the place of the track's instrument
    const rows = [[{ label: "SAMPLER", kind: "instrument", fold: null, tip: "A sampler: one sound played across the keys. Double-click to put it on " + (shownT() < 0 ? "the chosen track" : names[sel.t] || "the chosen track") + " in place of its instrument, or drag it to a track", load: (t) => { putInst(t, -1); } }]];
    ENGINES.forEach((label, ei) => {                    // one that has sounds to choose from unfolds to show them, as a device does in Live's browser
      const kids = soundRows(label, ei, 1), open = bunf.has(label);
      rows.push([{ label, kind: "instrument", fold: kids.length > 1 ? open : null, toggle: () => { if (open) bunf.delete(label); else bunf.add(label); }, right: kids.length > 1 ? kids.length : undefined, hear: { sound: [ei, 0] }, load: (t) => {
        const was = tr(t).type;
        if (putInst(t, ei) && (was === 0 || was === 4)) say(nm(t) + " IS NOW " + label + " " + PRESETS[ei][0]);
      } }, ...(open && kids.length > 1 ? kids : [])]);
    });
    rows.sort((a, b) => byLabel(a[0], b[0])).forEach((r) => list.push(...r));      // by name, each with its sounds under it
  }
  if (cat === "DRUM SYNTHS") DRUMS.map((label, i) => [label, i]).sort((a, b) => byName(a[0], b[0])).forEach(([label, i]) => list.push({ label, kind: "drum synth", tag: drumTag(label), hear: { drum: i }, load: (t) => {
    if (tr(t).type !== 2) return say(nm(t) + " IS NOT A KIT. A DRUM SYNTH GOES ON A KIT'S PAD.");
    const at = pad(t); send("w_padsrc", t, at, 1, i); say("LOADED " + label + " ON " + slotWords(t, at) + " OF " + nm(t));
  } }));
  if (cat === "MULTISAMPLE") list.push(...multiRows());
  if (cat === "SAMPLES" && bplace === 3 && (bpath[3] === "" || bpath[3] === "@")) {      // the sounds projects keep (docs/M0-AUDIT.md 119): this one's, and where the host lists them the others'
    if (bpath[3] === "") {
      const mine = ownSounds().length;
      list.push({ label: "THIS PROJECT", kind: "folder", icon: "folder", enter: "@", right: mine || undefined, tip: "The sounds this project keeps itself: files loaded from this computer, recordings, and sounds that were trimmed or otherwise changed" });
      const L = projLib ? libList(4, "") : null;
      if (L) L.dirs.forEach((d) => list.push({ label: d.toUpperCase(), kind: "folder", icon: "folder", enter: d + "/sounds" }));
      else if (!projLib) list.push({ head: "NO OTHER PROJECTS HERE." });      // (they are listed where the engine keeps them as folders: on the Move, or a computer that runs the engine)
    } else {
      list.push({ label: "..", kind: "the folder above", icon: "folder", pin: true, enter: "" });
      const own = ownSounds();
      own.forEach((r) => { const label = soundName(CAT, r.ref), q = { t: r.t, slot: r.slot, path: r.ref, name: label, zone: r.zone };
        list.push({ label, kind: "sample", tag: "", hear: { wav: () => soundWav(q) }, tip: "Kept with this project, and played by " + trackName(r.t),
          load: async (t) => { const forProj = proj, spot = tr(t).type === 3 ? takeSpot(t) : null, w = await soundWav(q); if (forProj !== proj) return otherSaid(); if (!w) return say("COULD NOT GET " + label + " FROM WHERE IT IS KEPT."); if (t !== sel.t || showMaster) select(t, tr(t).clip >= 0 ? tr(t).clip : 0); await loadFile({ name: label + ".wav", arrayBuffer: async () => w.buffer.slice(w.byteOffset, w.byteOffset + w.byteLength) }, false, spot); } }); });
      if (!own.length) list.push({ head: "THIS PROJECT KEEPS NO SOUNDS OF ITS OWN YET." });
    }
  } else if (cat === "SAMPLES" && bplace > 0 && LIBS[bplace].has) {      // a folder of one of the host's libraries
    const place = bplace === 3 ? 4 : bplace - 1, rel = bpath[bplace], L = libList(place, rel);
    if (rel) list.push({ label: "..", kind: "the folder above", icon: "folder", pin: true, enter: place === 4 && /^[^\/]+\/sounds$/.test(rel) ? "" : rel.includes("/") ? rel.slice(0, rel.lastIndexOf("/")) : "" });
    if (place === 0) list.push({ label: "NEW FOLDER...", kind: "make a folder here", icon: "folder", pin: true, tip: "Make a folder in " + (rel ? rel.toUpperCase() : "MY SAMPLES") + ", the folder shown. A right-click on the list does the same", act: () => libFolderAsk(rel) });
    if (!L) list.push({ head: "READING..." });
    else {
      L.dirs.forEach((d) => { const to = rel ? rel + "/" + d : d; list.push({ label: d.toUpperCase(), kind: "folder", icon: "folder", enter: to, ...(place === 0 ? { menu: () => openMenu(mouse.x, mouse.y, d.toUpperCase(), libMenu(to, true, d.toUpperCase())) } : {}) }); });
      L.files.forEach((f) => { const label = f.replace(/\.[^.]+$/, "").toUpperCase(), r2 = rel ? rel + "/" + f : f, guess = drumTag(label);
        list.push(sampleItem(label, { place, rel: r2, path: L.dir + "/" + f, file: f }, guess === "PERC" && !/PERC|SHAKER|CLAVE|COWBELL|CONGA|BONGO|TAMB|WOOD|BELL/.test(label) ? "" : guess)); });
      if (!L.dirs.length && !L.files.length) list.push({ head: L.bad ? "COULD NOT BE READ." : "NOTHING HERE." });
    }
  } else if (cat === "SAMPLES") {
    list.push({ label: "LOAD A FILE", kind: "a sound file from this computer", pin: true, load: (t) => {
      if (tr(t).type === 4) return say(nm(t) + " HAS NO INSTRUMENT YET. ADD A DEVICE TO IT FIRST.");
      if (isRadio(t)) { if (rxTakes(t) < 0) return; }
      else if (tr(t).type === 0 && !smpLike(tr(t))) return say(nm(t) + " IS A SYNTH. A SAMPLE GOES ON A SAMPLER, AN ELASTICAT OR A KIT'S PAD.");
      picker.click();
    } });
    PADS.forEach((label, i) => list.push(sampleItem(label, { builtin: i }, drumTag(label))));
  }
  if (cat === "MIDI FX") mfxKinds().forEach((k) => list.push({ label: k.name, kind: "midi effect", tag: k.name === "MONITOR" ? "TOOL" : "NOTES", tip: helpFlat(MFX_HELP[k.panel]) || MFX_OUTSIDE, load: (t, at = -1) => mfxAdd(t, k.kind, k.name, at) }));
  if (cat === "AUDIO FX") effectKinds().forEach(([label, k]) => list.push({ label, kind: "effect", fxk: k, tag: FX_TAG[label] || "OTHER", load: (t, at = -1) => {
    if (tr(t).ins.indexOf(0) < 0) return say(nm(t) + " HAS FOUR EFFECTS, WHICH IS ALL IT HOLDS. TAKE ONE OUT FIRST.");
    send("w_insadd", t, at, k); sayDone("ADDED " + label + " TO " + nm(t));
  } }));
  if (cat === "TAGS") {                                 // your own tags: made, renamed and forgotten here
    list.push({ label: "+ NEW TAG", kind: "tag", pin: true, tip: "Make a tag of your own, to put on samples, presets and kits", act: () => tagNew() });
    if (!userTags().length) list.push({ head: "NONE YET. RIGHT-CLICK A", head2: "SAMPLE, PRESET OR KIT." });
    userTags().forEach((tg) => { const n = tagUses(tg), kept = library.presets.some((q) => keptTags(q).includes(tg)) ? "PRESETS" : library.kits.some((q) => keptTags(q).includes(tg)) ? "KITS" : "", smp = Object.values(marks()).some((m) => (m.t || []).includes(tg)), to = smp || !kept ? "SAMPLES" : kept;
      list.push({ label: tg, kind: "tag", right: n, tip: "Your tag " + tg + ", on " + n + (n === 1 ? " thing" : " things") + ". Click to see them; right-click to rename or forget it",
      act: () => { browseTo(to); (bfilt[to] || (bfilt[to] = { dev: "", tag: "", stars: 0 })).tag = tg; bscroll = 0; },
      menu: () => openMenu(mouse.x, mouse.y, "YOUR TAG " + tg, [
        { label: "RENAME", tip: "Call it something else, on everything that carries it", pick: () => setTimeout(() => rename(sel.t, ...spotAt("tag" + tg), { save: "ask", def: tg, what: "TAG", ask: (name) => {
          name = name.toUpperCase();                    // a tag is a word of the page's, in capitals as the tags it comes with are
          if (!name || name === tg) return;
          if (userTags().includes(name)) return say("YOU HAVE A TAG CALLED " + name + " ALREADY.");
          library.tags = userTags().map((q) => (q === tg ? name : q)); for (const m of Object.values(marks())) m.t = (m.t || []).map((q) => (q === tg ? name : q)); for (const q of [...library.presets, ...library.kits]) if (q.tags) q.tags = q.tags.map((x) => (x === tg ? name : x)); keepLibrary(); say("YOUR TAG " + tg + " IS NOW " + name + ".");
        } }), 0) },
        { label: "FORGET", tip: "Delete the tag, and take it off the " + n + (n === 1 ? " thing" : " things") + " that carry it", pick: () => { library.tags = userTags().filter((q) => q !== tg);
          for (const [k, m] of Object.entries(marks())) { m.t = (m.t || []).filter((q) => q !== tg); if (!m.r && !m.t.length) delete marks()[k]; } for (const q of [...library.presets, ...library.kits]) if (q.tags) q.tags = q.tags.filter((x) => x !== tg); keepLibrary(); say("FORGOT YOUR TAG " + tg + "."); } }]) }); });
  }
  if (cat === "PROJECTS") projRows(list);
  if (cat === "SEQUENCERS") SEQ.map((label, i) => [label, i]).sort((a, b) => byName(a[0], b[0])).forEach(([label, i]) => list.push({ label, kind: "sequencer", load: (t) => {
    if (tr(t).type === 3) return say(nm(t) + " IS AN AUDIO TRACK. ITS CLIPS ARE SOUND: IT HAS NO SEQUENCER.");
    if (i === 1 && tr(t).type !== 2) return say("LANES IS A KIT'S SEQUENCER. " + nm(t) + " IS NOT A KIT.");
    setSeq(t, i); say(nm(t) + " IS PLAYED BY " + label);
  } }));
  return list;
}
// ---- hearing a thing before it is loaded (docs/M0-AUDIT.md 57). A second engine, beside the one that plays and
// away from the speakers, makes the sound: a starter sample as it is, a drum synth struck once, a synth's sound
// playing one note. It is kept, drawn as a wave, and played through the page's own way out at the master's level.
const heard = new Map();                                // by a thing's key: Float32Array, one channel, 44100 a second
let hearEng = null, hearSrc = null, hearing = { key: "", label: "", pcm: null, t0: 0, busy: false, out: null, ow: 0 };
async function hearEngine() {
  if (!hearEng) hearEng = (async () => {
    const x = startEngine(new WebAssembly.Module(await (await fetch("./fd.wasm")).arrayBuffer()), extDevices).x, tx = sender(x);
    return { x, run: (f, ...a) => { const m = command(f, a); return tx(m.name, m.k, m.blob); } };
  })();
  return hearEng;
}
async function hearPcm(key, h) {
  if (heard.has(key)) return heard.get(key);
  let pcm;
  if (h.url) {                                          // a file of the host's: fetched, and read here
    const r = await fetch(h.url, { cache: "no-store" });
    if (!r.ok || !(pcm = pcmOf(await r.arrayBuffer()))) throw new Error("not a sound this page reads");
    if (heard.size > 24) heard.delete(heard.keys().next().value);
    heard.set(key, pcm);
    return pcm;
  }
  if (h.wav) {                                          // a sound the project keeps: asked of whoever holds it
    const w = await h.wav();
    if (!w || !(pcm = pcmOf(w.buffer.slice(w.byteOffset, w.byteOffset + w.byteLength)))) throw new Error("not to be had");
    return pcm;
  }
  const { x, run } = await hearEngine();
  if (h.builtin !== undefined) {
    run("w_builtin", 0, 0, h.builtin);
    pcm = new Float32Array(x.memory.buffer, x.w_sound(0, 0), x.w_soundlen(0, 0)).slice();
  } else {
    const t = h.drum !== undefined ? 0 : 1, pitch = h.drum !== undefined ? 37 : 48, hold = h.drum !== undefined ? 30 : 170, total = h.drum !== undefined ? 420 : 620;     // in blocks of 128
    if (h.drum !== undefined) run("w_padsrc", 0, 1, 1, h.drum); else run("w_engine", 1, h.sound[0], h.sound[1]);
    for (let i = 0; i < 40; i++) x.w_render(128);       // what rang before is let die away
    pcm = new Float32Array(total * 128);
    run("w_pad", t, pitch, 100);
    for (let i = 0; i < total; i++) {
      if (i === hold) run("w_pad", t, pitch, 0);
      const f = new Float32Array(x.memory.buffer, x.w_render(128), 256);
      for (let k = 0; k < 128; k++) pcm[i * 128 + k] = (f[k] + f[128 + k]) * 0.5;
    }
    let n = pcm.length;
    while (n > 4410 && Math.abs(pcm[n - 1]) < 2e-4) n--;
    pcm = pcm.slice(0, n);
  }
  heard.set(key, pcm);
  return pcm;
}
function hearStop() { if (hearSrc) { try { hearSrc.stop(); } catch {} hearSrc = null; } }
function hearPlay() {
  const pcm = hearing.pcm;
  if (!pcm || !pcm.length) return;
  hearStop();
  const asked0 = new URLSearchParams(location.search).get("vol");
  if (node && !(engine && asked0 !== null)) {           // through the engine's master, where everything else is heard (docs/M0-AUDIT.md 83): out of the Move when the engine is the Move's, and to this computer when LISTEN is on
    const rate = pcm.rate || 44100, n = Math.min(Math.floor(pcm.length * 44100 / rate), 44100 * 20);
    let data = pcm;
    if (rate !== 44100) { data = new Float32Array(n); for (let i = 0; i < n; i++) { const q = i * rate / 44100, i0 = Math.floor(q), f = q - i0; data[i] = pcm[i0] * (1 - f) + (pcm[Math.min(pcm.length - 1, i0 + 1)] || 0) * f; } }
    else if (pcm.length > n) data = pcm.subarray(0, n);
    const src = { stop: () => send("w_preview", null) };
    send("w_preview", data);
    hearSrc = src; hearing.t0 = performance.now();
    setTimeout(() => { if (hearSrc === src) hearSrc = null; }, Math.ceil(n / 44.1) + 60);
    return;
  }
  try {
    if (!ac) soundIs("playback");
    const a = ac || (hearing.ac = hearing.ac || new AudioContext({ sampleRate: 44100 }));
    const buf = a.createBuffer(1, pcm.length, pcm.rate || 44100), src = a.createBufferSource(), gn = a.createGain(), m = S ? S.state[7] : 0.8;
    buf.copyToChannel(pcm, 0);
    const asked = new URLSearchParams(location.search).get("vol");       // ?vol=N: a page asked to be that loud previews that loud, whatever engine it controls
    gn.gain.value = asked !== null ? Math.pow(Math.max(0, Math.min(100, +asked || 0)) / 100 * 1.25, 2) : Math.min(1, m * 1.25 * m * 1.25);      // else the master's level
    src.buffer = buf; src.connect(gn); gn.connect(a.destination);
    src.onended = () => { if (hearSrc === src) hearSrc = null; };
    src.start(); hearSrc = src; hearing.t0 = performance.now();
  } catch { hearSrc = null; }
}
async function hearChoose(it, play) {                   // a thing chosen in the browser: its sound made ready, and played if asked
  const key = it.hear && it.hear.url ? it.hear.url : it.kind + it.label;
  if (!it.hear) { if (hearing.key !== key) { hearStop(); hearing = { ...hearing, key, label: it.label, pcm: null, busy: false, out: null }; } if (it.kit && play && !(kitHear && kitHear.key === key)) kitTryOn(it); else if (it.fxr && play) fxRackNotHeard(it.label); return; }      // a kit: heard on the kit track (docs/M0-AUDIT.md 133)
  if (hearing.key !== key) { hearStop(); hearing = { ...hearing, key, label: it.label, pcm: heard.get(key) || null, busy: !heard.has(key), out: null }; }
  try { const pcm = await hearPcm(key, it.hear); if (hearing.key === key) { hearing.pcm = pcm; hearing.busy = false; hearing.out = null; if (play) hearPlay(); } }
  catch { if (hearing.key === key) { hearing.busy = false; say("THAT SOUND COULD NOT BE MADE READY TO HEAR."); } }
}
function drawHear(x, y, w, h, c, it) {                  // the player: the thing's wave, where the playing is, and its buttons; a sample's stars and tags
  const mk = it && it.mk ? markOf(it.mk) : null, top2 = mk ? 12 : 0;
  const pcm = hearing.pcm, ww = w - 4, wh = h - 16 - top2, wy = y + 13 + top2, playing = !!hearSrc, secs = pcm ? pcm.length / (pcm.rate || 44100) : 0;
  if (mk) {                                             // under its name: five stars to click, and its tags
    for (let n = 1; n <= 5; n++) {
      const sx = x + 2 + (n - 1) * 9, ov = hit(sx, y + 13, 9, 10, { tip: mk.r === n ? "It has " + n + (n > 1 ? " stars" : " star") + ". Click to take them away" : "Give " + it.label + " " + n + (n > 1 ? " stars" : " star"), click: () => markSet(it, (m) => { m.r = m.r === n ? 0 : n; }) });
      star(sx + 2, y + 15, n <= mk.r ? ACC.top : ov ? INK : GREY);
    }
    const tx = x + 52, words = mk.t.join(" "), room = Math.max(0, Math.floor((w - 52 - 34) / 6));
    text(tx, y + 15, words.slice(0, room), ACC.clip);
    const ob = hit(x + w - 31, y + 13, 29, 10, { tip: "Put your own tags on " + it.label + ", or take them off", click: () => tagMenu(it) });
    rim(x + w - 31, y + 13, 29, 10, ob ? ACC.clip : GREY); text(x + w - 28, y + 15, "#TAG", ob ? ACC.clip : INK);
  }
  rect(x, y, w, 1, GREY);
  const ob = hit(x + 2, y + 2, 11, 10, { tip: playing ? "Stop " + hearing.label : "Hear " + hearing.label, click: () => { if (hearSrc) hearStop(); else hearPlay(); } });
  fillr(x + 2, y + 2, 11, 10, ob ? c : OFF);
  if (playing) rect(x + 5, y + 5, 5, 5, ob ? PAPER : c); else tri(x + 6, y + 5, ob ? PAPER : c);
  text(x + 16, y + 4, fitw(hearing.label, w - 60), INK);
  if (pcm) { const s = secs.toFixed(secs < 10 ? 2 : 1) + "S"; text(x + w - 2 - tw(s), y + 4, s, DIM); }
  rect(x + 2, wy, ww, wh, WELL);
  if (hearing.busy || !pcm) { text(x + 6, wy + ((wh - 7) >> 1), hearing.busy ? "..." : "", DIM); return; }
  if (!hearing.out || hearing.ow !== ww) {              // its outline, a dot wide at a time: the loudest and the quietest there
    const out = new Float32Array(ww * 2), per = pcm.length / ww;
    for (let i = 0; i < ww; i++) { let lo = 0, hi = 0; const a = Math.floor(i * per), b = Math.max(a + 1, Math.floor((i + 1) * per)), st = Math.max(1, Math.floor((b - a) / 64));
      for (let k = a; k < b && k < pcm.length; k += st) { const v = pcm[k]; if (v < lo) lo = v; if (v > hi) hi = v; }
      out[i * 2] = lo; out[i * 2 + 1] = hi; }
    let pk = 0.05; for (let i = 0; i < out.length; i++) pk = Math.max(pk, Math.abs(out[i]));
    for (let i = 0; i < out.length; i++) out[i] /= pk;
    hearing.out = out; hearing.ow = ww;
  }
  const mid = wy + (wh >> 1), half = (wh >> 1) - 1, at = playing ? Math.min(1, (performance.now() - hearing.t0) / 1000 / Math.max(0.01, secs)) : -1;
  for (let i = 0; i < ww; i++) { const a = Math.round(hearing.out[i * 2 + 1] * half), b = Math.round(-hearing.out[i * 2] * half); rect(x + 2 + i, mid - a, 1, Math.max(1, a + b), at >= 0 && i / ww <= at ? INK : c); }
  if (at >= 0) rect(x + 2 + Math.round(at * (ww - 1)), wy, 1, wh, INK);
  hit(x + 2, wy, ww, wh, { tip: hearing.label + ": " + secs.toFixed(2) + " seconds. Click to hear it" + (ui.hear === false ? "" : "; it is also heard when it is chosen"), click: () => hearPlay() });
}
// A browser row let go over track t (dropTrack's; -1 nowhere) or over strip s's column or its lane (-1 none)
function browserDrop(it, t, s) {
  if (s >= 0) { selectStrip(s); return loadOn(it, sxT(s)); }     // a return's or the master's column, or its lane shown: onto it, as its menu's LOAD; what it cannot hold refused in words (BETA-18-REVIEW C12, B12, 297)
  if (t < 0) return; const at = t === sel.t ? (it.kind === "midi effect" ? mfxAt() : insertAt()) : -1, pr = t === sel.t && padRects.find((r) => mouse.x >= r.x && mouse.x < r.x + r.w && mouse.y >= r.y && mouse.y < r.y + r.h);
  if (pr) { noteIs(36 + pr.l); send("w_padsel", t, pr.l); layChoose(t, pr.l, 0); }       /* let go over a pad of the drum rack: that pad takes it, as its first layer */
  const padish = it.kind === "sample" || it.kind === "drum synth" || (it.tag === "PAD" && String(it.kind).endsWith(" preset"));
  const lr = t === sel.t && !pr && padish && layRects.find((r) => mouse.x >= r.x && mouse.x < r.x + r.w && mouse.y >= r.y && mouse.y < r.y + r.h);
  if (lr) { chooseDevice("sound"); if (lr.i < 0) { if (layNew(t, lr.pad) < 0) return; } else layChoose(t, lr.pad, lr.i); }       /* let go over a layer of the chosen pad: that layer takes it; over the row past the last, it is one more layer */
  if (it.kind === "sample" && tr(t).type === 3) {       // onto an audio track: where it is let go, a slot, an item or a place on the timeline (565)
    const q = audioSpot(t);
    if (!q) return say(arrange ? WRITING_WHY.toUpperCase() + "." : "THAT SLOT OF " + trackName(t) + " IS BEING RECORDED INTO: NOTHING IS PUT IN IT.");
    atSpot(q, () => loadOn(it, t, at)); return;
  }
  if (it.kind === "sample") rxDropAt(t);                 // let go on a station of a radio: that station takes it
  if (t !== sel.t || showMaster) select(t, tr(t).clip >= 0 ? tr(t).clip : 0); loadOn(it, t, at);
}
// What is carried is a thing from the browser (a row of its list: it has a kind), which browserDrop takes onto a return or the master. A
// return's effect being moved, a MIDI effect, a device or a rack carried to the browser, a pad's sound: none goes onto a return (W3, 336)
const carryBrowsed = () => !!carry && typeof carry.kind === "string";
// Let go inside a large view (it lies over the session, the arrangement or the mixer): a drop on the device lane's owner, the return or the
// master shown, else the chosen track, as a drop over the lower lane away from any gap; nothing under the large view takes it (X2, 351)
const inBig = () => bigOver() && mouse.y >= SY && mouse.y < TABY && mouse.x >= TOPX;
function dropStrip() {                                  // a return's or the master's column under the mouse, or the lower lane while one is shown; -1 none (297)
  const x = mouse.x - (mouse.y < TABY ? TOPX : BWID);
  if (x < 0 || mouse.y < SY || mouse.y >= H - STAT) return -1;
  if (mouse.y >= TABY || inBig()) return showMaster && strip >= 0 ? strip : -1;
  const col = arrange ? -1 : Math.floor(x / CW) - 8;
  return col >= 0 && col < nStrips() ? col : -1;
}
function dropTrack() {                                  // the track under the mouse, for a thing being carried; -1: nowhere
  const x = mouse.x - (mouse.y < TABY ? TOPX : BWID);
  if (x < 0 || mouse.y < SY || mouse.y >= H - STAT) return -1;
  if (inBig()) return showMaster && strip >= 0 ? -1 : sel.t;     // (the lane's owner: a return's is dropStrip's)
  if (mouse.y >= TABY) return sel.t;
  if (arrange) return arrRowAt(mouse.y);
  return x < 8 * CW ? Math.floor(x / CW) : -1;
}
function drawBrowser() {                                // returns its width
  const top = SY, bot = infoOn() ? infoTop() : H - STAT, max = Math.max(190, Math.min(330, FW - 450)), c = ACC.browser;
  if (mapping) return drawMapList(top, bot, Math.max(190, Math.min(max, +ui.bw2 || 244)) & ~1, max);     // a source is being mapped: its mappings take the browser's place, at its width
  if (!ui.bopen) {                                      // folded: a rail
    const over = hit(0, top, 14, bot - top, { tip: "Open the browser", click: () => { ui.bopen = true; } });
    rect(13, top, 1, bot - top, fade(c, 0.5));
    box(1, top + 1, 12, 10, over ? c : GREY); text(4, top + 3, "+", over ? c : INK);
    [..."BROWSER"].forEach((ch, i) => text(4, top + 18 + i * 9, ch, c));
    return 14;
  }
  const bw = Math.max(190, Math.min(max, +ui.bw2 || 244)) & ~1, RH = 10, LW = 82;
  panel(0, top + 1, bw - 2, bot - top - 2, GREY);       // the browser is a panel like any other
  const oc = hit(1, top + 1, 12, 10, { tip: "Fold the browser away", click: () => { ui.bopen = false; } });
  fillr(3, top + 3, 10, 9, oc ? GREY : OFF); rect(5, top + 7, 6, 1, INK);
  icon(17, top + 4, "folder", c); text(28, top + 4, "BROWSER", INK);
  {   // at its head, on the right: whether a thing chosen is heard at once
    const on = ui.hear !== false, bx = bw - 50;
    const ov = hit(bx, top + 2, 44, 10, { tip: on ? "Preview is on: a sound, a drum or a sample is heard when it is chosen. Click to switch that off" : "Preview is off: a thing chosen is not heard until its player's button is pressed. Click to switch it on",
      click: () => { ui.hear = !on; keep(); if (on) hearStop(); say(on ? "PREVIEW IS OFF." : "PREVIEW IS ON: A THING CHOSEN IS HEARD."); } });
    fillr(bx, top + 2, 44, 10, on ? c : OFF); if (ov && !on) box(bx, top + 2, 44, 10, c);
    text(bx + 1, top + 4, "PREVIEW", on ? PAPER : DIM);
  }
  if (ui.bcat && BCATS.some((k) => k[0] === ui.bcat) && !bseen) { bcat = ui.bcat; } bseen = true;
  const y0 = top + DH + 2, vh = bot - y0 - 2, rx = LW + 3, rw = bw - rx - 5;
  // the kinds, down the left
  BCATS.forEach(([name, ic, what], i) => {
    const y = y0 + i * (RH + 1) + (name === "TAGS" ? 6 : 0), me = bcat === name, n = name === "PRESETS" ? library.presets.filter((p) => !isChain(p)).length : name === "KITS" ? library.kits.filter((k) => !kitKind(k.text).chain).length : name === "RACKS" ? library.kits.filter(kitRack).length + library.kits.filter(fxRack).length + library.presets.filter(isChain).length : name === "TAGS" ? userTags().length : -1;
    if (y + RH > bot - 2) return;
    const over = hit(2, y, LW - 3, RH, { tip: what + (n >= 0 ? ": " + n : "") + (me ? ". Shown on the right" : ". Click to show them"), click: () => { browseTo(name); keep(); } });
    if (me) fillr(3, y, LW - 5, RH - 1, c); else if (over) box(3, y, LW - 5, RH - 1, c);
    if (name === "TAGS") { rect(4, y - 4, LW - 8, 1, GREY); text(7, y + 1, "#", me ? PAPER : ACC.clip); }
    else icon(6, y + 1, ic, me ? PAPER : over ? c : fade(c, 0.75));
    text(16, y + 1, name, me ? PAPER : n === 0 ? DIM : INK);
  });
  rect(LW, y0, 1, vh, GREY);
  // on the right: a box to find a thing by name
  let y = y0;
  {
    const ov = hit(rx, y, rw, 11, { tip: bfind ? "Showing the " + bcat.toLowerCase() + " with " + bfind + " in their name. Click to type; the X clears it" : "Find one of the " + bcat.toLowerCase() + " by name. Click and type", click: () => findFocus() });
    rect(rx, y, rw, 11, WELL); box(rx, y, rw, 11, bfocus ? c : ov ? INK : GREY);
    let shown = bfind; while (shown.length > 1 && tw(shown) >= rw - 24) shown = shown.slice(1);
    if (bfind || bfocus) { text(rx + 3, y + 2, shown, INK); if (bfocus && Math.floor(now / 400) % 2 === 0) rect(rx + 3 + tw(shown) + 2, y + 2, 1, 7, INK); }
    else text(rx + 3, y + 2, "FIND", DIM);
    if (bfind) { const ox2 = hit(rx + rw - 11, y, 11, 11, { tip: "Show them all again", click: () => { bfind = ""; findIn.value = ""; bscroll = 0; } }); text(rx + rw - 8, y + 2, "X", ox2 ? c : INK); }
    y += 13;
  }
  // The rows that narrow the list (docs/M0-AUDIT.md 64), each kind drawn its own way so that one is not taken for
  // another: where things are from, and what device they are for, as boxes joined in a strip, in the browser's colour;
  // under a line, what sort a thing is and the tags a person has given it, as separate rounded marks in yellow after a
  // #; and the stars, in orange after a star.
  const TAGC = ACC.clip, STARC = ACC.top;
  const strip = (opts, cur, pick, tipOf) => {
    let cx = rx;
    opts.forEach(([val, word]) => {
      const cwid = tw(word) + 8, on = cur === val;
      if (cx + cwid > rx + rw && cx > rx) { cx = rx; y += 11; }
      const ov = hit(cx, y, cwid, 10, { tip: tipOf(val, on), click: () => pick(val, on) });
      rect(cx, y, cwid, 10, on ? c : OFF); if (!on) box(cx, y, cwid, 10, ov ? c : GREY);
      text(cx + 4, y + 2, word, on ? PAPER : ov ? c : INK);
      cx += cwid - 1;
    });
    y += 12;
  };
  const marksRow = (lead, col, opts, cur, pick, tipOf) => {
    let cx = rx + 9;
    lead(rx, y + 2, col);
    opts.forEach(([val, word, mine]) => {
      const cwid = tw(word) + 10, on = cur === val;       // (two dots clear of the rim on every side: docs/M0-AUDIT.md 109)
      if (cx + cwid > rx + rw && cx > rx + 9) { cx = rx + 9; y += 13; }
      const ov = hit(cx, y, cwid, 11, { tip: tipOf(val, on, mine), click: () => pick(val, on) });
      if (on) fillr(cx, y, cwid, 11, col); else rim(cx, y, cwid, 11, ov ? col : mine ? fade(col, 0.7) : GREY);
      text(cx + 5, y + 2, word, on ? PAPER : ov || mine ? col : INK);
      cx += cwid + 3;
    });
    y += 13;
  };
  if (bcat === "SAMPLES") {      // where the samples are: the engine's starter sounds, or one of its host's libraries
    if (!LIBS[bplace].has) bplace = 0;
    strip(LIBS.map((L, i) => [i, L.name]).filter(([i]) => LIBS[i].has), bplace, (i) => { bplace = i; bscroll = 0; },
      (i) => (i === 0 ? "The engine's own starter sounds" : i === 1 ? "Your samples on " + libWhere() + ": its User Library" + (libFar ? ". One loaded is fetched, and kept by this page" : "") : i === 3 ? "The sounds projects keep themselves: this project's trimmed, changed and recorded sounds" + (projLib ? ", and those of the other projects on " + libWhere() + ". One loaded from another project is copied into this one" : "") : "The Move's factory sounds, from " + libWhere() + (libFar ? ". One loaded is fetched, and kept by this page" : "")));
    if (bplace > 0) { const where = "/" + (bplace === 3 ? bpath[3].replace(/^@$/, "THIS PROJECT").replace(/\/sounds$/, "") : bpath[bplace]).toUpperCase(), tail = (s) => { while (s.length > 1 && tw("<" + s) >= rw) s = s.slice(1); return "<" + s; }; text(rx + 1, y, tw(where) >= rw ? tail(where) : where, DIM); y += 10; }
  }
  if (bcat === "KITS" && moveKits)                    // whose kits: the ones you saved, or the ones the Move comes with
    strip([[0, "YOURS"], [1, "MOVE KITS"]], kplace, (i) => { kplace = i; bscroll = 0; }, (i) => (i ? "The kits the Move comes with, from " + libWhere() + ": each pad plays one of the Move's own samples" + (libFar ? ". One loaded has its samples fetched, and kept by this page" : "") : "The kits you saved"));
  const all = browserItems(bcat), f = bfilt[bcat] || (bfilt[bcat] = { dev: "", tag: "", stars: 0 }), marked = all.some((it) => it.mk), mine = marked || all.some((it) => it.utags) ? userTags() : [];
  {
    const vals = [...new Set(all.map((it) => it.dev).filter(Boolean))];
    if (vals.length < 2) f.dev = "";
    else {
      if (f.dev && !vals.includes(f.dev)) f.dev = "";
      strip([["", "ALL"], ...vals.map((v) => [v, v])], f.dev, (v, on) => { f.dev = on ? "" : v; bscroll = 0; }, (v, on) => (v ? "Show only what is for " + v + (on ? ". Shown now: click for all" : "") : "Show every device's"));
    }
  }
  {
    const sorts = [...new Set(all.map((it) => it.tag).filter(Boolean))], vals = [...sorts.map((v) => [v, v, false]), ...mine.filter((v) => !sorts.includes(v)).map((v) => [v, v, true])];
    if (f.tag && !vals.some(([v]) => v === f.tag)) f.tag = "";
    if (vals.length > 1 || mine.length) {
      rect(rx, y, rw, 1, GREY); y += 3;                 // a line between where things are from and what they are
      marksRow((x, yy, col) => text(x, yy, "#", col), TAGC, [["", "ALL", false], ...vals], f.tag, (v, on) => { f.tag = on ? "" : v; bscroll = 0; },
        (v, on, own) => (v ? (own ? (marked ? "Your tag " + v + ": show the samples that carry it, from every place" : "Your tag " + v + ": show only what carries it") : "Show only the " + v.toLowerCase() + " ones") + (on ? ". Shown now: click for all" : "") : "Show every sort"));
    }
    if (marked) marksRow((x, yy, col) => star(x + 1, yy + 1, col), STARC, [[0, "ANY", false], ...[1, 2, 3, 4, 5].map((n) => [n, n < 5 ? n + "+" : "5", false])], f.stars | 0, (v) => { f.stars = v; bscroll = 0; },
      (v) => (v ? "Show only the samples you gave " + v + (v < 5 ? " stars or more" : " stars") + ", from every place" : "Stars do not narrow the list"));
  }
  // with a tag of your own or stars chosen, the list is every sample you have marked that fits, wherever it is
  const yours = marked && ((f.stars | 0) > 0 || mine.includes(f.tag));
  const pool = yours ? [{ head: "MARKED, FROM EVERY PLACE:" }, ...markedItems(f)] : all;
  const items = pool.filter((it) => it.head || it.pin || ((!f.dev || it.dev === f.dev) && (yours || !f.tag || it.tag === f.tag || (it.utags || []).includes(f.tag)) && (!bfind || it.label.includes(bfind))));
  const chosen = items.find((it) => !it.head && it.kind + it.label === bsel), ph = chosen && chosen.hear ? (chosen.mk ? 62 : 50) : 0;
  const ly = y + 1, lh = bot - ly - 2 - ph, total = items.length * RH;
  bscroll = Math.max(0, Math.min(Math.max(0, total - lh), bscroll));
  clipTo({ x: rx, y: ly, w: rw + 2, h: lh });
  bfolderOver = null;
  if (bseek) {                                          // a row asked for by name is brought into view, once its folder has been read
    const i = items.findIndex((it) => !it.head && it.kind + it.label === bseek);
    if (i >= 0) { bscroll = Math.max(0, Math.min(Math.max(0, total - lh), i * RH - (lh >> 1))); bseek = ""; }
    else if (!items.some((it) => it.head && String(it.head).startsWith("READING"))) bseek = "";
  }
  if (bcat === "SAMPLES" && bplace === 1 && LIBS[1].has && !yours) {
    const sc = drag && carry && carry.sound && drag.moved && mouse.x < BWID;
    hit(rx, ly, rw, lh, { tip: "Your own samples" + (bpath[1] ? ", in " + bpath[1].toUpperCase() : "") + ". Right-click to make a folder here. A sampler's sound carried here is kept in this folder as a file", menu: () => openMenu(mouse.x, mouse.y, "MY SAMPLES" + (bpath[1] ? " / " + bpath[1].toUpperCase().slice(-18) : ""), libMenu("", false, "")) });
    if (sc) box(rx, ly, rw, lh, c);                     // a sound is carried over it: it would land here
  }
  if (bkeep) {
    const i = items.findIndex((it) => !it.head && it.kind + it.label === bkeep);
    if (i >= 0) bscroll = Math.max(0, Math.min(Math.max(0, total - lh), i * RH < bscroll ? i * RH : (i + 1) * RH > bscroll + lh ? (i + 1) * RH - lh : bscroll));
    bkeep = "";
  }
  browAt.clear();
  browList = items;
  g.save(); g.beginPath(); g.rect(rx, ly, rw + 2, lh); g.clip();
  items.forEach((it, i) => {
    const iy = ly + i * RH - Math.round(bscroll);
    if (iy + RH < ly || iy > ly + lh) return;
    if (it.head) { text(rx + 3, iy + 1, it.head, DIM); if (it.head2) text(rx + 3, iy + 1 + RH, it.head2, DIM); return; }
    const key = it.kind + it.label, me = bsel === key, mk = it.mk ? markOf(it.mk) : null;
    const over = it.enter !== undefined ? hit(rx, iy, rw - 2, RH, { tip: it.label === ".." ? "Back to the folder above" : it.label + ", a folder. Click to open it" + (it.menu ? ". Right-click to rename it. A sampler's sound carried here is kept in it" : ""), click: () => { bpath[bplace] = it.enter; bscroll = 0; }, ...(it.menu ? { menu: () => it.menu() } : {}) })
      : it.act ? hit(rx, iy, rw - 2, RH, { tip: it.tip || it.label, click: () => { bsel = key; it.act(); }, ...(it.menu ? { menu: () => { bsel = key; it.menu(); } } : {}) })
      : hit(rx, iy, rw - 2, RH, { tip: it.label + ", " + it.kind + (it.tag ? ", " + it.tag.toLowerCase() : "") + (mk && mk.r ? ", " + mk.r + (mk.r > 1 ? " stars" : " star") : "") + (mk && mk.t.length ? ", tagged " + mk.t.join(", ") : "") + (it.utags && it.utags.length ? ", tagged " + it.utags.join(", ") : "")
        + (it.fold != null ? ". The triangle " + (it.fold ? "folds its sounds away" : "unfolds its sounds") : "") + (it.kit && shownT() < 0 ? ". A kit is heard on a kit track: choose one to hear it there. A double-click or a drag onto a kit track loads it" : it.kit ? ". A click hears it on " + (names[sel.t] || "") + " playing its clip" + (ui.hear === false ? ", while PREVIEW is on" : "") + "; a click again or Escape gives back the track's own pads; a double-click, Enter or a drag keeps it" : ". Double-click or Enter to load it on " + (SQS >= 0 ? SNAME[SQS] : names[sel.t] || "") + ", or drag it to a track") + (it.kind === "effect" ? " or into the chain of devices" : "") + (it.hear ? ". Its player is under the list" : "") + ". Up and down go through the list" + (it.menu ? ". Right-click for more" : ""),
      click: () => { clearTimeout(renameWait); focusOn("browser");      // the arrow keys go through the list from here (docs/M0-AUDIT.md 134)
        if (me && it.kit && kitHear && kitHear.key === key) { renameWait = setTimeout(() => { if (bsel === key && !drag) kitTryCancel(); }, 300); return; }      // the kit being heard clicked again: the track as it was, unless the click is half a double-click
        if (me && it.rename && !(it.kit && ui.hear !== false)) renameWait = setTimeout(() => { if (bsel === key && !drag) it.rename(); }, 430);      // a second click on the one chosen: its name is typed over, unless a third makes it a double-click; a kit's click that starts a hearing does only that (its name from the right-click list, or with PREVIEW off: 355)
        bsel = key; hearChoose(it, ui.hear !== false); if (it.fold != null && mouse.x < rx + 11) it.toggle(); }, dbl: () => { clearTimeout(renameWait); bsel = key; loadOn(it, shownT()); }, drag: () => { bsel = key; carry = it; }, end: () => { carry = null; }, ...(it.menu ? { menu: () => { bsel = key; it.menu(); } } : {}),
      drop: (t) => browserDrop(it, t, dropStrip()) });
    if (over && it.enter !== undefined && it.menu) bfolderOver = it.enter;       // a folder of your own, under the pointer: where a sound carried here would be kept
    if (me) fillr(rx, iy, rw - 3, RH - 1, c); else if (over) box(rx, iy, rw - 3, RH - 1, c);
    const off = (it.fold !== undefined ? 8 : 0) + (it.ind || 0) * 16;
    browAt.set(key, { x: rx + 13 + off, y: iy, it });      // room for the triangle that unfolds it; what it unfolds stands further in
    if (it.fold != null) { const tc = me ? PAPER : over ? INK : DIM; if (it.fold) { rect(rx + 3, iy + 3, 5, 1, tc); rect(rx + 4, iy + 4, 3, 1, tc); rect(rx + 5, iy + 5, 1, 1, tc); } else { rect(rx + 4, iy + 2, 1, 5, tc); rect(rx + 5, iy + 3, 1, 3, tc); rect(rx + 6, iy + 4, 1, 1, tc); } }
    if (it.kind === "tag") text(rx + 4, iy + 1, "#", me ? PAPER : TAGC);
    else icon(rx + 3 + off, iy + 1, it.icon || { effect: "fx", sequencer: "steps", sample: "bars", instrument: "keys", "drum synth": "drum" }[it.kind] || (it.kind.startsWith("a sound") ? "folder" : "wave"), me ? PAPER : over ? c : fade(c, 0.75));
    const room = Math.floor((rw - 18 - off) / 6), right = it.right !== undefined ? String(it.right) : mk && mk.r ? "" : it.tag || "", tagw = right && room - it.label.length > right.length + 1 ? right : "";
    ntext(rx + 13 + off, iy + 1, it.label.slice(0, mk && mk.r ? Math.max(4, room - 6) : room), me ? PAPER : INK);
    if (tagw) text(rx + rw - 5 - tw(tagw), iy + 1, tagw, me ? PAPER : DIM);      // what sort it is, at the right when there is room
    if (mk && mk.r) for (let k = 0; k < mk.r; k++) star(rx + rw - 9 - k * 6, iy + 2, me ? PAPER : STARC);      // .. or the stars it was given
    if (mk && mk.t.length) rect(rx + 1, iy + 3, 1, 3, me ? PAPER : TAGC);      // a mark at its left: it carries a tag of yours
  });
  g.restore(); clipTo(null);
  if (!items.some((it) => !it.head && !it.pin) && pool.some((it) => !it.head && !it.pin)) text(rx + 3, ly + (items.length ? RH + 2 : 2), "NONE LIKE THAT.", DIM);
  else if (yours && items.length < 2) text(rx + 3, ly + RH + 2, "NONE YET.", DIM);
  if (total > lh) { const th = Math.max(8, Math.round(lh * lh / total)); rect(bw - 5, ly + Math.round(bscroll / (total - lh) * (lh - th)), 2, th, fade(c, 0.7)); }
  else if (lh - total > 78 && rw >= 100 && !ph) sunset(rx + 2, bot - 74, rw - 6, 70);
  hits.push({ x: rx, y: ly, w: rw, h: lh, list: true, wheel: (dx, dy) => { bscroll += dy; }, pan: { start: () => bscroll, drag: (d, v0) => { bscroll = v0 - d.dy; } } });
  if (ph) drawHear(rx, bot - 2 - ph, rw + 1, ph, c, chosen);
  const overS = grip(bw - 4, top, 8, bot - top, { id: "sideEdge", tip: "Drag to resize the browser", cursor: "ew-resize", start: () => bw, drag: (d, v0) => { ui.bw2 = Math.max(190, Math.min(max, v0 + d.dx)); } });
  if (edgeOn(overS, "sideEdge")) rect(bw - 2, top, 3, bot - top, c);
  return bw;
}

