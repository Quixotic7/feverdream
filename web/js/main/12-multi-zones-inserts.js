// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// ---- MULTI, the multisample player (docs/M0-AUDIT.md 101). Where the engine has files (the Move, the desk host) an
// instrument is loaded by its path there and the engine reads it. Where the engine is in this page it has none, so the
// page hands the instrument over (js/multi.js): from a folder of this computer, or fetched from the Move; what was
// handed over is kept in this browser under the name the project points at, "page:NAME.sfz", so a reload, an undo or
// the project opened again finds it.
const muSt = [], muHave = new Array(8).fill(null), muSrc = new Map(), muKept = new Map(), muAsks = new Map(), instLibs = { 0: false, 3: false };
let muAskN = 0, muChain = Promise.resolve(), muTold = null, mnav = { place: -1, rel: "" };
const isMulti = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "multi"; };
const multiPath = (t) => { const d = isMulti(t) ? find(model.tracks[t].devices, "src") : null; return d && d.path && isInstrument(d.path) ? d.path : ""; };     // (what the place held before it was MULTI's is no instrument)
const muAsk = (m, xfer) => new Promise((done) => {
  const ask = ++muAskN;
  muAsks.set(ask, done); node.port.postMessage({ multi: { ...m, ask } }, xfer || []);
  setTimeout(() => { if (muAsks.delete(ask)) done({ n: -1, ok: 0, why: "the engine did not answer" }); }, 20000);
});
const keptSrc = (key) => { const k = muKept.get(key); return k ? { main: k.main, get: async (p) => k.files.get(p.toLowerCase()) || null } : null; };
const farSrc = (place, rel) => ({ main: rel, get: async (p) => { try { const r = await fetch(libBase + "/libfile/" + place + "/" + enc(p), { cache: "no-store" }); return r.ok ? await r.arrayBuffer() : null; } catch { return null; } } });
function muKeep(key, main, files) {
  muKept.set(key, { key, main, files });
  if (KEEP) { kvPut("inst:" + key, muKept.get(key)); kvPut("insts", [...muKept.keys()]); }
}
async function multiHand(t, key) {                      // the instrument the project says track t plays, into this page's engine
  if (multiPath(t) !== key) return;
  const src = muSrc.get(key) || keptSrc(key), label = instLabel(key), nm = trackName(t);
  if (!src) { muSt[t] = { key, state: "gone" }; return; }
  const st = muSt[t] = { key, state: "loading", done: 0, n: 0 }, used = new Map(), dir = src.main.includes("/") ? src.main.slice(0, src.main.lastIndexOf("/")) : "";
  const get = async (p) => { const ab = await src.get(p); if (ab) used.set(p.toLowerCase(), ab); return ab; };
  const fail = (why) => { st.state = "failed"; say("COULD NOT READ " + label + ": " + why.toUpperCase().replace(/\.$/, "") + "."); };
  const txt = await instText(src.main, get);
  if (txt === null) return fail("its file is not there");
  const r = await muAsk({ t, kind: instKind(src.main), text: new TextEncoder().encode(txt) });
  if (r.n < 0) return fail(r.why || "it is not an instrument");
  st.n = r.n;
  let missing = 0, full = 0;
  for (let i = 0; i < r.n; i++) {
    if (multiPath(t) !== key) return;                   // the track plays something else by now
    const ab = await get(instResolve(dir, r.want[i])), d = ab ? await instDecode(ab, pcmOf, 2880000) : null;
    if (!d) missing++;
    else if (!(await muAsk({ t, i, put: d.data, frames: d.frames, ch: d.ch, rate: d.rate }, [d.data.buffer])).ok) full++;
    st.done = i + 1;
  }
  if (multiPath(t) !== key) return;
  if (r.n > 0 && missing >= r.n) return fail("none of its recordings could be found");
  await muAsk({ t, commit: 1 });
  st.state = "ready";
  if (muSrc.has(key) || !muKept.has(key)) muKeep(key, src.main, used);
  muSrc.delete(key);
  if (muTold && muTold.key === key) { muTold = null; say("LOADED " + label + " ON " + nm + ": " + (r.n - missing - full) + (r.n - missing - full === 1 ? " RECORDING" : " RECORDINGS")
    + (missing ? ". " + missing + " COULD NOT BE FOUND" : "") + (full ? ". " + full + " WERE LEFT OUT: IT IS MORE THAN A BROWSER'S ENGINE HOLDS" : "") + "."); }
}
function multiFollow() {                                // each track is given what the project says it plays, whenever that changes
  if (engine) {                                         // the engine reads its own files: only what it says of one asked for here is passed on
    const V = S.mview;
    if (muTold && V && sel.t === muTold.t && multiPath(sel.t) === muTold.key && now > muTold.at + 500 && V[0] >= 2) {
      say(V[0] === 2 ? "LOADED " + muTold.label + " ON " + trackName(sel.t) + ": " + V[1] + (V[1] === 1 ? " REGION" : " REGIONS") + (V[5] ? ". " + V[5] + " OF ITS " + V[2] + " RECORDINGS COULD NOT BE FOUND." : ".") : "COULD NOT READ " + muTold.label + ".");
      muTold = null;
    }
    return;
  }
  if (!muReady || !model || !node) return;
  for (let t = 0; t < 8; t++) {
    const want = multiPath(t);
    if (want === muHave[t]) continue;
    muHave[t] = want;
    if (!want) { node.port.postMessage({ multi: { t, drop: 1 } }); muSt[t] = null; }
    else muChain = muChain.then(() => multiHand(t, want)).catch(() => {});
  }
}
function multiSet(t, key, src, label) {                 // an instrument onto a track: a synth track becomes MULTI for it, as a sound of another synth's makes it that synth
  if (tr(t).type !== 0) return say(trackName(t) + " IS NOT A SYNTH TRACK. A MULTISAMPLE GOES ON A SYNTH TRACK.");
  if (key.length >= 160) return say("THAT FILE'S PATH IS " + key.length + " LETTERS LONG, AND A PROJECT KEEPS 159 AT THE MOST. MOVE OR RENAME IT.");
  if (!isMulti(t)) send("w_engine", t, ENGINES.indexOf("MULTI"), 0);
  if (src) muSrc.set(key, src);
  if (multiPath(t) === key) muHave[t] = null;           // the same name again: read again
  muTold = { t, key, label, at: now };
  send("w_padfile", t, 0, key);
  say("LOADING " + label + " ON " + trackName(t) + "...");
}
function multiChoose() { ui.bopen = true; browseTo("MULTISAMPLE"); keep(); }
// a folder of this computer, with an instrument in it: its files by their paths in the folder
const instPicker = document.createElement("input");
instPicker.type = "file"; instPicker.webkitdirectory = true; instPicker.multiple = true; instPicker.style.display = "none";
document.body.appendChild(instPicker);
// An instrument's folder with a return or the master shown (356, as X3): the picker does not open, and an answer arriving then loads nothing
const instPick = () => showMaster && strip >= 0 ? say(SNAME[strip] + " HOLDS EFFECTS AND MODULATORS ONLY: AN INSTRUMENT IS NEITHER.") : instPicker.click();
instPicker.addEventListener("change", () => {
  if (showMaster && strip >= 0) { const f0 = instPicker.files[0], nm = f0 ? (f0.webkitRelativePath || f0.name).split("/")[0] : ""; instPicker.value = ""; if (f0) fileOnStrip({ name: nm }); return; }
  const files = new Map([...instPicker.files].map((f) => [(f.webkitRelativePath || f.name).toLowerCase(), f])), t = sel.t;
  const base = new Map([...instPicker.files].map((f) => [f.name.toLowerCase(), f]));
  const mains = [...instPicker.files].filter((f) => isInstrument(f.name)).map((f) => f.webkitRelativePath || f.name).sort();
  instPicker.value = "";
  const load = (main) => multiSet(t, "page:" + main.slice(main.lastIndexOf("/") + 1), { main, get: async (p) => { const q = p.toLowerCase(), f = files.get(q) || base.get(q.slice(q.lastIndexOf("/") + 1)); return f ? await f.arrayBuffer() : null; } }, instLabel(main));     // by its path in the folder; failing that, by its name alone
  if (!mains.length) return say("THERE IS NO SFZ FILE OR DECENTSAMPLER PRESET IN THAT FOLDER.");
  if (mains.length === 1) return load(mains[0]);
  openMenu(mouse.x, mouse.y, "WHICH INSTRUMENT", mains.slice(0, 24).map((m) => ({ label: instLabel(m), tip: "Load " + m + " on " + trackName(t), pick: () => setTimeout(() => load(m), 0) })));
});
function instList(place, rel) {                         // a folder's instruments and folders, asked for once; null while it is on its way
  const key = "i" + place + ":" + rel;
  if (!libCache.has(key)) {
    libCache.set(key, null);
    fetch(libBase + "/lib/inst/" + place + (rel ? "/" + enc(rel) : ""), { cache: "no-store" }).then((r) => (r.ok ? r.json() : Promise.reject())).then((j) => libCache.set(key, j)).catch(() => libCache.set(key, { dirs: [], files: [], bad: true }));
  }
  return libCache.get(key);
}
function multiRows() {                                  // the browser's MULTISAMPLE: what is kept in this browser, and the libraries of the engine's host
  const list = [], go = (to) => () => { mnav = to; browTop(); };
  if (mnav.place >= 0 && !instLibs[mnav.place]) mnav = { place: -1, rel: "" };
  if (mnav.place < 0) {
    if (!engine) list.push({ label: "LOAD A FOLDER", kind: "an instrument's folder, from this computer", icon: "folder", pin: true,
      tip: "Choose the folder an instrument lies in: its SFZ file or DecentSampler preset, with its recordings. " + (showMaster && strip >= 0 ? "A return holds no instrument: choose a track first." : "It is loaded on " + trackName(sel.t) + " and kept in this browser"), act: instPick });
    if (!engine) for (const k of muKept.values()) { const label = instLabel(k.key); list.push({ label, kind: "multisample", tag: "KEPT HERE", icon: "keys", load: (t) => multiSet(t, k.key, null, label),
      menu: () => openMenu(mouse.x, mouse.y, label, [{ label: "LOAD ON " + trackName(sel.t), tip: "As a double-click does", pick: () => multiSet(sel.t, k.key, null, label) },
        { label: "FORGET IT", tip: "Take " + label + " out of this browser. A track that plays it keeps playing it until the page is loaded again", pick: () => { muKept.delete(k.key); if (KEEP) { kvPut("inst:" + k.key, null); kvPut("insts", [...muKept.keys()]); } say("FORGOT " + label + "."); } }]) }); }
    for (const [p, name, what] of [[0, "MY SAMPLES", "Instruments among your own samples on " + libWhere()], [3, "SFZ LIBRARY", "The instruments of the Multisampler module on " + libWhere()]])
      if (instLibs[p]) list.push({ label: name, kind: "folder", icon: "folder", tip: what + ". Click to open it", act: go({ place: p, rel: "" }) });
    if (!list.length) list.push({ head: "NONE HERE." });
    return list;
  }
  const { place, rel } = mnav, L = instList(place, rel);
  list.push({ label: "..", kind: "the folder above", icon: "folder", pin: true, tip: "Back to the folder above", act: go(rel ? { place, rel: rel.includes("/") ? rel.slice(0, rel.lastIndexOf("/")) : "" } : { place: -1, rel: "" }) });
  if (!L) list.push({ head: "READING..." });
  else {
    L.dirs.forEach((d) => list.push({ label: d.toUpperCase(), kind: "folder", icon: "folder", tip: d + ", a folder. Click to open it", act: go({ place, rel: rel ? rel + "/" + d : d }) }));
    L.files.forEach((f) => { const label = instLabel(f), r2 = rel ? rel + "/" + f : f;
      list.push({ label, kind: "multisample", tag: /\.dspreset$/i.test(f) ? "DECENT" : "SFZ", icon: "keys", load: (t) => (libFar ? multiSet(t, "page:" + f, farSrc(place, r2), label) : multiSet(t, L.dir + "/" + f, null, label)),
        menu: () => openMenu(mouse.x, mouse.y, label, [{ label: "LOAD ON " + trackName(sel.t), tip: "As a double-click does", pick: () => (libFar ? multiSet(sel.t, "page:" + f, farSrc(place, r2), label) : multiSet(sel.t, L.dir + "/" + f, null, label)) }]) }); });
    if (!L.dirs.length && !L.files.length) list.push({ head: L.bad ? "COULD NOT BE READ." : "NOTHING HERE." });
  }
  return list;
}
// Its picture: the keys the instrument covers. A key that plays is bright, one that sounds is in the track's colour.
function drawMulti(x, y) {
  const P = (i) => par.get(i), c = tcol(sel.t), t = sel.t, V = S.mview || new Float32Array(24), path = multiPath(t), st = engine ? null : muSt[t], W = 368;
  if (!P(7)) return;
  const state = !path ? "none" : st && st.key === path && st.state !== "ready" ? st.state : engine ? ["none", "loading", "ready", "failed"][V[0] | 0] || "none" : V[0] === 2 ? "ready" : "loading";
  const ready = state === "ready", name = instLabel(path), ky = y + 13, kh = 42;
  section(x, y, W, "INSTRUMENT", ACC.dev, 74);
  if (name) text(x + W - tw(name), y, name, INK);
  let lo = ready ? V[6] | 0 : 36, hi = ready ? V[7] | 0 : 96;
  lo = Math.max(0, Math.floor(lo / 12) * 12); hi = Math.min(127, Math.ceil((hi + 1) / 12) * 12 - 1);
  if (hi - lo < 23) hi = Math.min(127, lo + 23);
  const black = (k) => [1, 3, 6, 8, 10].includes(k % 12), bit = (o, k) => ((V[o + (k >> 4)] | 0) >> (k & 15)) & 1, pos = {};
  let nw = 0;
  for (let k = lo; k <= hi; k++) if (!black(k)) nw++;
  const ww = Math.max(2, Math.floor(W / nw)), bw = Math.max(2, Math.round(ww * 0.6)), bh = Math.round(kh * 0.6);
  let wx = x + Math.floor((W - ww * nw) / 2);
  for (let k = lo; k <= hi; k++) if (!black(k)) { rect(wx, ky, ww - 1, kh, ready && bit(8, k) ? c : ready && bit(16, k) ? INK : fade(INK, 0.2)); if (k % 12 === 0 && ww >= 4) rect(wx, ky + kh + 1, ww - 1, 1, DIM); pos[k] = wx; wx += ww; }
  for (let k = lo; k <= hi; k++) if (black(k) && pos[k - 1] !== undefined && k < hi) { const bx = pos[k - 1] + ww - 1 - Math.floor(bw / 2), on = ready && bit(8, k);
    rect(bx, ky, bw, bh, on ? c : PAPER); if (ready && bit(16, k) && !on) rect(bx, ky + bh - 2, bw, 2, DIM); }
  const word = (s2, col) => { const w2 = tw(s2) + 8; fillr(x + (W - w2) / 2 | 0, ky + 14, w2, 13, PAPER); text((x + (W - w2) / 2 | 0) + 4, ky + 17, s2, col); };
  if (state === "loading") {
    const n = engine ? V[2] : st ? st.n : 0, d = engine ? V[3] : st ? st.done : 0;
    word("LOADING" + (n ? " " + d + " OF " + n : ""), INK);
    box(x, ky + kh - 8, W, 7, DIM); rect(x + 2, ky + kh - 6, Math.round((W - 4) * (n ? d / n : 0)), 3, c);
  } else if (state === "none") word("NO INSTRUMENT", DIM);
  else if (state === "failed") word("COULD NOT BE READ", ACC.warn);
  else if (state === "gone") word("NOT IN THIS BROWSER", ACC.warn);
  if (ready) {
    const line = (V[1] | 0) + (V[1] === 1 ? " REGION  " : " REGIONS  ") + (V[2] | 0) + (V[2] === 1 ? " RECORDING" : " RECORDINGS") + (V[4] ? "  " + (V[4] | 0) + " FROM DISK" : "");
    text(x, y + 61, line, DIM);
    if (V[5]) text(x + tw(line) + 8, y + 61, (V[5] | 0) + " MISSING", ACC.warn);
  }
  hit(x, ky - 2, W, kh + 4, { tip: "MULTI plays an instrument made of many recordings laid over the keys: an SFZ file or a DecentSampler preset"
    + (state === "gone" ? ". This one was loaded in another browser, and its recordings are not in this one: load its folder again" : state === "failed" ? ". This one could not be read" : "")
    + ". Click to choose one in the browser; right-click for more. A key that plays is bright, a key that sounds has the track's colour" + (ready && V[4] ? ". Its long recordings are read from the disk as they play" : ""),
    click: () => multiChoose(), menu: () => openMenu(mouse.x, mouse.y, "MULTI" + (name ? " " + name : ""), [{ label: "CHOOSE AN INSTRUMENT...", tip: "Open the browser at the instruments MULTI plays", pick: () => multiChoose() },
      ...(engine ? [] : [{ label: "LOAD A FOLDER...", tip: "Choose the folder an instrument lies in, on this computer: its SFZ file or DecentSampler preset, with its recordings", pick: instPick }]),
      ...(path && ready ? [{ label: "OPEN AS ZONES", tip: "This instrument's regions, the first 64, as ZONES' zones to change by hand. Each points at its recording where it is", pick: () => { send("w_zone", t, 6); say("OPENED AS ZONES."); } }] : []),
      ...(!engine && path ? [{ label: "READ IT AGAIN", tip: "Hand " + name + " to the engine again, from what this browser keeps of it", pick: () => { muHave[t] = null; muTold = { t, key: path, label: name, at: now }; } }] : [])]) });
  inkTo(DACC);
  [[0, "LEVEL"], [1, "TUNE"], [2, "ATTACK"], [3, "RELEASE"], [4, "CUTOFF"], [5, "RES"], [6, "VEL"], [7, "VOICES"]].forEach(([id, l], i) => knobCell(2, P(id), x + i * GW, y + 80, l, GW));
}

// ---- ZONES, the multisampler built by hand (docs/DEVICES-PLAN.md 4). Its zones are kept in the track (the src
// device's "zones" and "groups" in the project's text); the engine plays them through MULTI's voices. Where the
// engine is in this page the sounds are handed over as MULTI's are: each zone's sound is kept in this browser under
// the name its zone gives it ("page:NAME"), and the instrument is handed over again whenever a sound changes.
const ZF = { LO: 0, HI: 1, ROOT: 2, VLO: 3, VHI: 4, GRP: 5, WHEN: 6, LOOP: 7, TUNE: 8, LEVEL: 9, PAN: 10, START: 11, END: 12, LS: 13, LE: 14 };
const ZT_NAME = ["STACK", "VELOCITY", "ROUND ROBIN", "RANDOM", "CYCLE"], ZT_TIP = ["all the zones that fit play together", "the zone whose velocity range holds the note plays; XFADE blends neighbours",
  "the next zone each time, in order", "any zone, never the same twice running", "the next zone each time, back to the first when a bar starts"];
const zoneSnd = new Map(), zHave = new Array(8).fill(null), zSt = [];
let zGeom = null, zTab = -1, zLastSeen = [-1, -1, -1, -1, -1, -1, -1, -1];
const isZones = (t) => { const d = model && CAT && find(model.tracks[t].devices, "src"), y = d && CAT.byType.get(d.type); return !!y && y.panel === "zones"; };
function zonesOf(t) {
  const d = isZones(t) ? find(model.tracks[t].devices, "src") : null;
  if (!d) return { zones: [], groups: [], sel: 0 };
  return { zones: (d.zones || []).map((q) => ({ path: q.path || "", z: q.z || [] })), groups: d.groups || [], sel: d.zsel | 0 };
}
const zName = (p) => !p ? "NO SOUND" : p.slice(p.lastIndexOf("/") + 1).replace(/^page:/, "").replace(/\.[^.]+$/, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23);
const zGrp = (Z, g) => Z.groups[g] || [0, 0, 0];
const zCol = (g) => ZPAL[(g + 4) & 7];
function zKeyOfName(name) {                             // a sound's name that ends in a note's name (C3, F#2, Bb1) or a key's number: that key
  const b = name.replace(/\.[^.]+$/, ""), m = /(?:^|[^A-Za-z])([A-Ga-g])([#sb]?)(-?\d)$/.exec(b);
  if (m) { const k = "C D EF G A B".indexOf(m[1].toUpperCase()) + (m[2] === "#" || m[2] === "s" ? 1 : m[2] === "b" ? -1 : 0) + 12 * (+m[3] + 1); if (k >= 0 && k < 128) return k; }
  const n = /(?:^|\D)(\d{2,3})$/.exec(b);
  return n && +n[1] < 128 ? +n[1] : -1;
}
function zNextKey(t) { const zs = zonesOf(t).zones; let k = -1; for (const q of zs) k = Math.max(k, q.z[ZF.HI] | 0); return k < 0 ? 60 : Math.min(127, k + 1); }
function zDropKey() {                                   // the key under the pointer, where it is over the zones' map
  const g = zGeom, m = mouse;
  if (!g || g.t !== sel.t || m.x - g.ox < g.x || m.x - g.ox >= g.x + g.w || m.y < g.y || m.y >= g.y + g.h) return -1;
  return Math.max(0, Math.min(127, g.lo + Math.floor((m.x - g.ox - g.x) / g.kw)));
}
// sounds added as zones: one on the key dropped on (or the next free one), several spread across from there, a name
// ending in a note's name or number placed by it. items: [{ path, name }]
function zonesAdd(t, items, at = -1) {
  let k = at >= 0 ? at : zNextKey(t), n = zonesOf(t).zones.length, done = 0;
  for (const q of items) {
    if (n >= 64) { say("ZONES HOLDS 64 ZONES, WHICH IS ALL IT HAS. " + (items.length - done) + " WERE LEFT OUT."); break; }
    if (q.path.length >= 160) { say("THAT FILE'S PATH IS " + q.path.length + " LETTERS LONG, AND A PROJECT KEEPS 159 AT THE MOST. MOVE OR RENAME IT."); continue; }
    const named = zKeyOfName(q.name), key = named >= 0 ? named : k;
    send("w_zone", t, 1, key, key, 0, q.path);
    if (named < 0) k = Math.min(127, k + 1);
    n++, done++;
  }
  if (done) say(done === 1 ? "ZONE ADDED: " + zName(items[0].path) + "." : done + " ZONES ADDED.");
}
async function zonesLoadFiles(t, files) {                // sound files of this computer, as zones: kept in this browser, where the engine is here
  if (engine) return say("A FILE OF THIS COMPUTER GOES ONTO THE MOVE FIRST: DROP IT ON MY SAMPLES IN THE BROWSER, THEN CLICK IT THERE.");
  const items = [], at = zDropKey(), forProj = proj;
  for (const f of files) {
    if (!/\.(wav|aif|aiff|aifc|mp3|m4a|flac|ogg)$/i.test(f.name)) continue;
    try {
      const buf = await decodeSound(await f.arrayBuffer()), path = ("page:" + f.name).slice(0, 159), q = { data: buf.data.slice(), n: buf.n, ch: buf.ch };
      zoneSnd.set(path, q);
      if (KEEP) kvPut("zsnd:" + path, q);
      items.push({ path, name: f.name });
    } catch { say("COULD NOT READ " + f.name.toUpperCase().slice(0, 40)); }
  }
  if (forProj !== proj) return otherSaid();
  if (items.length) zonesAdd(t, items, at);
}
async function zoneData(path) {
  if (zoneSnd.has(path)) return zoneSnd.get(path);
  const q = KEEP ? await kvGet("zsnd:" + path) : null;
  if (q && q.data) { zoneSnd.set(path, q); return q; }
  for (const key of [...muSrc.keys(), ...muKept.keys()]) {        // a MULTI kept here, opened as ZONES: "page:X.sfz/" and the sound as it names it
    if (!path.startsWith(key + "/")) continue;
    const src = muSrc.get(key) || keptSrc(key), dir = src && src.main.includes("/") ? src.main.slice(0, src.main.lastIndexOf("/")) : "";
    const ab = src ? await src.get(instResolve(dir, path.slice(key.length + 1))) : null, d = ab ? await instDecode(ab, pcmOf, 2880000) : null;
    if (!d) return null;
    const z = { data: d.data, n: d.frames, ch: d.ch, rate: d.rate || 44100 };
    zoneSnd.set(path, z);
    return z;
  }
  return null;
}
const zKey = (t) => isZones(t) ? zonesOf(t).zones.map((q) => q.path).join("\n") + "|" + zonesOf(t).zones.length : null;
async function zonesHand(t, key) {                       // the track's zones' sounds, into this page's engine
  if (zKey(t) !== key) return;
  const zs = zonesOf(t).zones, txt = zs.map((q, i) => q.path && !q.path.startsWith("builtin:") ? "<region> fd_zone=" + i + " fd_sample=" + q.path + "\n" : "").join("");
  if (!txt) { node.port.postMessage({ multi: { t, drop: 1 } }); zSt[t] = { key, state: "none" }; return; }
  const r = await muAsk({ t, kind: 0, text: new TextEncoder().encode(txt) });
  if (r.n < 0) { zSt[t] = { key, state: "failed" }; return; }
  const st = zSt[t] = { key, state: "loading", n: r.n, done: 0, missing: 0, full: 0 };
  for (let i = 0; i < r.n; i++) {
    if (zKey(t) !== key) return;
    const d = await zoneData(r.want[i]);
    if (!d) st.missing++;
    else { const data = d.data.slice(0, d.n * d.ch); if (!(await muAsk({ t, i, put: data, frames: d.n, ch: d.ch, rate: d.rate || 44100 }, [data.buffer])).ok) st.full++; }
    st.done = i + 1;
  }
  if (zKey(t) !== key) return;
  await muAsk({ t, commit: 1 });
  st.state = "ready";
  if (st.full !== (zFullSaid[t] || 0)) {                // sounds past what a browser's engine holds: said once, and again when that changes (review C4)
    zFullSaid[t] = st.full;
    if (st.full) say(trackName(t) + ": " + st.full + (st.full === 1 ? " ZONE IS" : " ZONES ARE") + " SILENT HERE. ITS SOUNDS ARE MORE THAN A BROWSER'S ENGINE HOLDS. THE MOVE PLAYS THEM ALL.");
  }
}
const zFullSaid = [];
function zonesFollow() {                                // each ZONES track is handed its sounds whenever they change; and the zone that sounded is chosen
  if (!model) return;
  const V = S && S.zs, t0 = sel.t;
  if (V && isZones(t0) && V[0] >= 0 && V[4] !== zLastSeen[t0]) {     // a zone began: chosen if a note played by hand began it, not the clock's (as on the Move)
    zLastSeen[t0] = V[4];
    if (performance.now() - zHandAt < 300 && V[0] !== zonesOf(t0).sel && V[0] < zonesOf(t0).zones.length) send("w_zone", t0, 5, V[0]);
  }
  if (engine || !muReady || !node) return;
  for (let t = 0; t < 8; t++) {
    const want = zKey(t);
    if (want === zHave[t]) continue;
    const was = zHave[t];
    zHave[t] = want;
    if (want === null) { if (was !== null) { node.port.postMessage({ multi: { t, drop: 1 } }); zSt[t] = null; } }
    else muChain = muChain.then(() => zonesHand(t, want)).catch(() => {});
  }
}
// the map: the keys along the bottom, each zone a block as wide as its keys and as tall as its velocity range, in its
// group's colour; a zone sounding is lit, the chosen one outlined. big: its edges are dragged (the large view)
function zoneMap(x, y, w, h, t, Z, big, khh = 0) {     // khh: the keys' height under the map (0: as before)
  const zs = Z.zones, V = S && S.zs, MV = S && S.mview, c = tcol(t), ox0 = OX;
  let lo = 36, hi = 83;
  for (const q of zs) { lo = Math.min(lo, q.z[ZF.LO] | 0); hi = Math.max(hi, q.z[ZF.HI] | 0); }
  lo = Math.max(0, Math.floor(lo / 12) * 12); hi = Math.min(127, Math.ceil((hi + 1) / 12) * 12 - 1);
  if (khh && hi - lo < 60) { lo = Math.max(0, Math.min(lo, 24)); hi = Math.min(127, Math.max(hi, lo + 60)); }      // (five octaves at the least, as the pictures have the map)
  const nk = hi - lo + 1, kw = Math.max(1, khh ? w / nk : Math.floor(w / nk)), mw = khh ? w : kw * nk, kh = khh || (big ? 20 : 9), bh = h - kh - 2, x0 = x + ((w - mw) >> 1);
  zGeom = { t, x: x0, y, w: mw, h, lo, kw, ox: OX };
  fillr(x0 - 1, y, mw + 2, bh, WELL);
  const sounding = (i) => !!V && (((i < 32 ? V[1] >>> i : V[2] >>> (i - 32)) & 1) === 1);
  const keyOn = (k) => !!MV && (((MV[8 + (k >> 4)] | 0) >> (k & 15)) & 1) === 1;
  if (khh) { for (let i = 0; i < nk; i++) { const k = (lo + i) % 12, blk = [1, 3, 6, 8, 10].includes(k), on = keyOn(lo + i); rect(Math.round(x0 + i * kw), y + bh + 2, Math.max(1, Math.round(x0 + (i + 1) * kw) - Math.round(x0 + i * kw) - 1), kh, on ? c : blk ? OFF : DIM); } }
  else keyStrip(x0, y + bh + 2, nk, kw, kh, lo, (i) => keyOn(lo + i) ? c : null);
  for (let o = Math.ceil(lo / 12) * 12; o <= hi && big; o += 12) text(Math.round(x0 + (o - lo) * kw) + 1, y + bh + 2 + kh + 2, noteName(o), DIM);
  hit(x0, y, mw, bh, { tip: zs.length ? "The zones: a block a zone, as wide as its keys and as tall as its velocity range, in its group's colour. Click one to choose it; right-click for more. Drop sounds here: one lands on the key it is dropped on, several spread across from there"
    : "No zones yet. Drop sounds here from this computer, or click one in the browser: each becomes a zone. One lands on the key it is dropped on, several spread across from there; a name that ends in a note's name or number goes to that key",
    menu: () => zMapMenu(t) });
  const blk = (q) => { const z = q.z, bx = Math.round(x0 + ((z[ZF.LO] | 0) - lo) * kw), bw = Math.round(((z[ZF.HI] | 0) - (z[ZF.LO] | 0) + 1) * kw), ty = y + Math.round((127 - (z[ZF.VHI] | 0)) / 127 * (bh - 2)) + 1, by = y + Math.round((128 - (z[ZF.VLO] | 0)) / 127 * (bh - 2)) + 1; return [bx, ty, bw, Math.max(3, by - ty)]; };
  zs.forEach((q, i) => {
    const [bx, ty, bw, bht] = blk(q), g = q.z[ZF.GRP] | 0, on = sounding(i), chosen = i === Z.sel, gc = zCol(g);
    rect(bx, ty, Math.max(1, bw - 1), bht, on ? gc : fade(gc, chosen ? 0.6 : 0.35));
    if (chosen) box(bx - 1, ty - 1, bw + 1, bht + 2, INK);
    const rk = (q.z[ZF.ROOT] | 0) - lo;
    if (rk >= 0 && rk < nk) rect(Math.round(x0 + rk * kw + kw / 2), ty, 1, bht, on ? PAPER : INK);
    if (big && bw >= 24 && bht >= 9) text(bx + 2, ty + 2, fitw(zName(q.path), bw - 4), on ? PAPER : INK);
    const tip = "Zone " + (i + 1) + ": " + zName(q.path) + ", keys " + noteName(q.z[ZF.LO] | 0) + " to " + noteName(q.z[ZF.HI] | 0) + ", root " + noteName(q.z[ZF.ROOT] | 0) + ", velocity " + (q.z[ZF.VLO] | 0) + " to " + (q.z[ZF.VHI] | 0)
      + ", group " + (g + 1) + ((q.z[ZF.WHEN] | 0) ? ", on release" : "") + ". Click to choose it" + (big ? "; drag an edge for its range, the middle to move it" : "") + "; right-click for more";
    hit(bx, ty, Math.max(2, bw - 1), bht, { tip, click: () => { send("w_zone", t, 5, i); zTab = g; },
      menu: () => zZoneMenu(t, i),
      start: big ? (p) => { const px = p.x - ox0; return { e: px < bx + 3 ? "lo" : px >= bx + bw - 4 ? "hi" : p.y < ty + 3 ? "vhi" : p.y >= ty + bht - 3 ? "vlo" : "mid", z: q.z.slice() }; } : undefined,
      drag: big ? (d, s) => { if (!s || !s.z) return; zDrag(t, i, s, Math.round(d.dx / kw), -Math.round(d.dy / Math.max(1, bh - 2) * 127)); } : undefined });
  });
}
function zDrag(t, i, s, dk, dv) {                        // a block's edge, or the whole of it, moved by dk keys and dv in velocity
  const z = s.z, set = (f, v) => { const was = zonesOf(t).zones[i]; if (was && (was.z[f] | 0) !== v) send("w_zone", t, 0, i, f, v); };
  const cl = (v, a, b) => Math.max(a, Math.min(b, v));
  if (s.e === "lo") set(ZF.LO, cl(z[ZF.LO] + dk, 0, z[ZF.HI]));
  else if (s.e === "hi") set(ZF.HI, cl(z[ZF.HI] + dk, z[ZF.LO], 127));
  else if (s.e === "vhi") set(ZF.VHI, cl(z[ZF.VHI] + dv, z[ZF.VLO], 127));
  else if (s.e === "vlo") set(ZF.VLO, cl(z[ZF.VLO] + dv, 1, z[ZF.VHI]));
  else { const k = cl(dk, -z[ZF.LO], 127 - z[ZF.HI]); set(ZF.LO, z[ZF.LO] + k); set(ZF.HI, z[ZF.HI] + k); set(ZF.ROOT, cl(z[ZF.ROOT] + k, 0, 127)); }
}
function zZoneMenu(t, i) {
  const q = zonesOf(t).zones[i];
  if (!q) return;
  const z = q.z, rel = (z[ZF.WHEN] | 0) === 1, loop = (z[ZF.LOOP] | 0) === 1, key = typeof lastPitch === "number" ? lastPitch : -1;
  openMenu(mouse.x, mouse.y, "ZONE " + (i + 1) + " " + zName(q.path), [
    { label: "SET ROOT FROM THE KEY", tip: key >= 0 ? "The root becomes " + noteName(key) + ", the key played last" : "Play a key first", pick: () => { if (key >= 0) { send("w_zone", t, 0, i, ZF.ROOT, key); say("ROOT " + noteName(key) + "."); } } },
    { label: rel ? "ON PRESS" : "ON RELEASE", tip: rel ? "It plays when the key goes down" : "It plays when the key comes up, softer the longer it was held (its group's RELEASE FADE)", pick: () => { send("w_zone", t, 0, i, ZF.WHEN, rel ? 0 : 1); say(rel ? "ZONE " + (i + 1) + " PLAYS ON PRESS." : "ZONE " + (i + 1) + " PLAYS ON RELEASE."); } },
    { label: loop ? "LOOP OFF" : "LOOP ON", tip: loop ? "It plays once through" : "It loops between its loop points while the key is held", pick: () => send("w_zone", t, 0, i, ZF.LOOP, loop ? 0 : 1) },
    ...[0, 1, 2, 3, 4, 5, 6, 7].filter((g) => g !== (z[ZF.GRP] | 0)).map((g) => ({ label: "INTO GROUP " + (g + 1), tip: "Group " + (g + 1) + " chooses its zones by " + ZT_NAME[zGrp(zonesOf(t), g)[0] | 0], pick: () => { send("w_zone", t, 0, i, ZF.GRP, g); zTab = g; } })),
    { label: "DUPLICATE", tip: "A copy of this zone, as the last", pick: () => { send("w_zone", t, 4, i); say("ZONE " + (i + 1) + " DUPLICATED."); } },
    { label: "REMOVE", tip: "Take this zone out", pick: () => { send("w_zone", t, 2, i); say("ZONE " + (i + 1) + " REMOVED."); } }]);
}
function zMapMenu(t) {
  const Z = zonesOf(t), zs = Z.zones, n = zs.length, c = zs[Z.sel];
  const lo0 = n ? Math.min(...zs.map((q) => q.z[ZF.LO] | 0)) : 36, hi0 = n ? Math.max(...zs.map((q) => q.z[ZF.HI] | 0)) : 96;
  openMenu(mouse.x, mouse.y, "ZONES", [
    { label: "ADD A SAMPLE...", tip: "Choose a sound file: it becomes a zone. Sounds from the browser are clicked there", pick: () => { pickSound(); } },
    ...(n > 1 ? [{ label: "SPREAD EVENLY", tip: "The zones laid side by side over " + noteName(lo0) + " to " + noteName(hi0) + " in the order of their roots, each as wide as the others; their roots stay", pick: () => {
      const order = zs.map((q, i) => i).sort((a, b) => (zs[a].z[ZF.ROOT] - zs[b].z[ZF.ROOT]) || a - b), span = (hi0 - lo0 + 1) / n;
      order.forEach((i, k) => { const a = Math.round(lo0 + k * span), b = Math.max(a, Math.round(lo0 + (k + 1) * span) - 1); send("w_zone", t, 0, i, ZF.LO, a); send("w_zone", t, 0, i, ZF.HI, b); });
      say("ZONES SPREAD EVENLY OVER " + noteName(lo0) + " TO " + noteName(hi0) + "."); } },
    { label: "ONE ZONE A KEY", tip: "Each zone on one key of its own, from " + noteName(lo0) + " up, in their order", pick: () => {
      zs.forEach((q, i) => { const k = Math.min(127, lo0 + i); send("w_zone", t, 0, i, ZF.LO, k); send("w_zone", t, 0, i, ZF.HI, k); send("w_zone", t, 0, i, ZF.ROOT, k); });
      say("ONE ZONE A KEY, FROM " + noteName(lo0) + "."); } }] : []),
    ...(c ? [{ label: "VELOCITY LAYERS FROM THE CHOSEN", tip: "The zones over the chosen zone's keys share the velocities between them, softest first, and their group chooses by VELOCITY", pick: () => {
      const a = c.z[ZF.LO] | 0, b = c.z[ZF.HI] | 0, g = c.z[ZF.GRP] | 0, ly = zs.map((q, i) => i).filter((i) => (zs[i].z[ZF.HI] | 0) >= a && (zs[i].z[ZF.LO] | 0) <= b), m = ly.length;
      ly.forEach((i, k) => { send("w_zone", t, 0, i, ZF.VLO, Math.max(1, Math.round(1 + k * 127 / m))); send("w_zone", t, 0, i, ZF.VHI, Math.min(127, Math.round((k + 1) * 127 / m))); send("w_zone", t, 0, i, ZF.GRP, g); });
      send("w_zone", t, 3, g, 0, 1);
      say(m + (m === 1 ? " VELOCITY LAYER" : " VELOCITY LAYERS") + " IN GROUP " + (g + 1) + "."); } }] : [])]);
}
function zoneState(t) {
  const V = S.mview || new Float32Array(24), st = engine ? null : zSt[t], n = zonesOf(t).zones.length;
  if (!n) return "none";
  if (st && st.state !== "ready") return st.state;
  return engine ? ["none", "loading", "ready", "failed"][V[0] | 0] || "none" : V[0] === 2 ? "ready" : "loading";
}
// ZONES in the rack, as mock-up 16 draws it (docs/DEVICES-PLAN.md 11.5, 11.14): ZONES (the map, 280 by 70, the keys
// under it, GROUP keys for the groups that exist, TRIGGER and XFADE); ZONE with its eight numbers; AMP (its envelope,
// A D S R); FILTER (its curve, FREQ RES ENV VOICES). The right-click lists stay
const zGroupsIn = (Z) => [0, 1, 2, 3, 4, 5, 6, 7].filter((g) => Z.zones.some((q) => (q.z[ZF.GRP] | 0) === g) || g === zTab);
const zGroupRel = (Z, g) => Z.zones.some((q) => (q.z[ZF.GRP] | 0) === g && (q.z[ZF.WHEN] | 0) === 1);      // a group of release zones
const zCur = (Z) => { const q = Z.zones[Z.sel]; return zTab >= 0 ? zTab : q ? q.z[ZF.GRP] | 0 : 0; };
function zTrigPick(t, Z, g, x, y) { openMenu(x, y, "GROUP " + (g + 1) + " TRIGGER", ZT_NAME.map((wd, k) => ({ label: wd, on: (zGrp(Z, g)[0] | 0) === k, tip: ZT_TIP[k], pick: () => { send("w_zone", t, 3, g, 0, k); say("GROUP " + (g + 1) + " CHOOSES BY " + wd + "."); } }))); }
function zXfade(t, Z, g, x, y, w, words) {              // XFADE as words, dragged up and down
  const xf = +zGrp(Z, g)[1] || 0, over = hit(x, y - 2, w, 11, { tip: "XFADE " + Math.round(xf * 100) + " %: how far VELOCITY blends a zone into its neighbours. Drag up or right for more, down or left for less", start: () => xf, drag: (d, v0) => send("w_zone", t, 3, g, 1, Math.max(0, Math.min(1, v0 + upOf(d) / 110))) });
  text(x, y, words(Math.round(xf * 100) + " %"), over ? INK : DIM);
}
function zCell(x, y, label, show, col, tip, o) {         // a zone's number as the pictures draw it: its name, its value under it
  const over = hit(x, y, 50, 18, { tip: label + " " + show + ". " + tip, ...o });
  text(x, y, label, over ? INK : DIM); text(x, y + 9, show, col);
}
function zZoneCells(t, Z, x, y, cols, step, names, col) {      // the chosen zone's numbers: names in their order, in `cols` columns `step` apart
  const q = Z.zones[Z.sel];
  if (!q) return;
  const z = q.z, i = Z.sel, num = (f, lo, hi, per) => ({ start: () => +z[f], drag: (d, v0) => send("w_zone", t, 0, i, f, Math.max(lo, Math.min(hi, v0 + upOf(d) * per))) });
  const sec = (f) => { const d = zoneSnd.get(q.path); return d && d.n ? (z[f] * d.n / (d.rate || 44100)).toFixed(3) : (z[f] * 100).toFixed(1) + " %"; };
  const C = {
    LOW: ["LOW", noteName(z[ZF.LO] | 0), "The lowest key it plays. Drag up or down", num(ZF.LO, 0, 127, 0.2)],
    HIGH: ["HIGH", noteName(z[ZF.HI] | 0), "The highest key it plays. Drag up or down", num(ZF.HI, 0, 127, 0.2)],
    ROOT: ["ROOT", noteName(z[ZF.ROOT] | 0), "The key it plays as recorded. Drag up or down", num(ZF.ROOT, 0, 127, 0.2)],
    VEL: ["VEL", (z[ZF.VLO] | 0) + "-" + (z[ZF.VHI] | 0), "Its velocity range. Drag up or right to move it up, down or left to move it down", { start: () => [z[ZF.VLO] | 0, z[ZF.VHI] | 0], drag: (d, v0) => { const k = Math.max(1 - v0[0], Math.min(127 - v0[1], Math.round(upOf(d) * 0.5))); send("w_zone", t, 0, i, ZF.VLO, v0[0] + k); send("w_zone", t, 0, i, ZF.VHI, v0[1] + k); } }],
    "VEL LOW": ["VEL LOW", String(z[ZF.VLO] | 0), "Drag up or down", num(ZF.VLO, 1, 127, 0.5)],
    "VEL HIGH": ["VEL HIGH", String(z[ZF.VHI] | 0), "Drag up or down", num(ZF.VHI, 1, 127, 0.5)],
    TUNE: ["TUNE", Math.round(z[ZF.TUNE] * 100) + " CT", "Its tuning, in cents. Drag up or down", num(ZF.TUNE, -48, 48, 0.01)],
    LEVEL: ["LEVEL", (+z[ZF.LEVEL]).toFixed(0) + " DB", "Its level. Drag up or down", num(ZF.LEVEL, -60, 12, 0.2)],
    WHEN: ["WHEN", (z[ZF.WHEN] | 0) ? "ON RELEASE" : "ON PRESS", "When it plays. Click for " + ((z[ZF.WHEN] | 0) ? "on press" : "on release"), { click: () => send("w_zone", t, 0, i, ZF.WHEN, (z[ZF.WHEN] | 0) ? 0 : 1) }],
    LOOP: ["LOOP", (z[ZF.LOOP] | 0) ? "ON" : "OFF", "Click to turn its loop " + ((z[ZF.LOOP] | 0) ? "off" : "on"), { click: () => send("w_zone", t, 0, i, ZF.LOOP, (z[ZF.LOOP] | 0) ? 0 : 1) }],
    START: ["START", sec(ZF.START), "Where it starts, in seconds. Drag up or down", num(ZF.START, 0, 1, 0.002)],
    END: ["END", sec(ZF.END), "Where it ends, in seconds. Drag up or down", num(ZF.END, 0, 1, 0.002)],
    "LOOP S": ["LOOP", sec(ZF.LS), "Where its loop starts, in seconds. Drag up or down", num(ZF.LS, 0, 1, 0.002)],
    TO: ["TO", sec(ZF.LE), "Where its loop ends, in seconds. Drag up or down", num(ZF.LE, 0, 1, 0.002)],
    PAN: ["PAN", (+z[ZF.PAN]).toFixed(2), "Its place left to right. Drag up or down", num(ZF.PAN, -1, 1, 0.01)] };
  names.forEach((n, k) => { const [l, v, tip, o] = C[n]; zCell(x + (k % cols) * step, y + Math.floor(k / cols) * 22, l, v, col, tip, o); });
}
function drawZones(x, y) {
  const P = (i) => par.get(i), t = sel.t, Z = zonesOf(t), n = Z.zones.length, q = Z.zones[Z.sel], st = zoneState(t), ZC = ZPAL[4], Y = "#f2d22e", O = "#f07a28";
  if (!P(14)) return;
  const full = !engine && zSt[t] && zSt[t].full || 0;
  section(x, y, 280, "ZONES  " + n + (st === "loading" ? "  LOADING" : st === "failed" ? "  NOT READ" : full ? "  " + full + " SILENT" : ""), ACC.dev, 128);
  well(x, y + 10, 280, 70, ACC.dev);
  zoneMap(x + 1, y + 11, 278, 81, t, Z, false, 10);
  if (!n) { const w2 = tw("DROP SOUNDS HERE") + 8, bx = x + ((280 - w2) >> 1); fillr(bx, y + 38, w2, 13, PAPER); text(bx + 4, y + 41, "DROP SOUNDS HERE", DIM); }
  const g = zCur(Z);
  text(x, y + 97, "GROUP", DIM);
  { let bx = x + 34; for (const k of zGroupsIn(Z)) { const l = (k + 1) + (zGroupRel(Z, k) ? " REL" : ""), bw = tw(l) + 8; button(bx, y + 95, bw, 10, l, k === g, { tip: "Group " + (k + 1) + (zGroupRel(Z, k) ? ", its zones play on release" : "") + ": chosen by " + ZT_NAME[zGrp(Z, k)[0] | 0] + ". Click to show it", click: () => { zTab = k; } }, zCol(k)); bx += bw + 1; } }
  text(x + 100, y + 97, "TRIGGER", DIM);
  { const tw2 = tw(ZT_NAME[zGrp(Z, g)[0] | 0]), over = hit(x + 146, y + 95, tw2 + 2, 11, { tip: "Group " + (g + 1) + "'s TRIGGER: " + ZT_NAME[zGrp(Z, g)[0] | 0] + ". Click for the list", click: () => zTrigPick(t, Z, g, x + 146, y + 107) });
    text(x + 146, y + 97, ZT_NAME[zGrp(Z, g)[0] | 0], over ? INK : ZC); }
  zXfade(t, Z, g, x + 200, y + 97, 78, (v) => "XFADE " + v);
  const x2 = x + 289;
  section(x2, y, 104, "ZONE  " + (q ? fitw(zName(q.path), 104 - tw("ZONE  ")) : "NONE"), ZC, 128);
  if (q) zZoneCells(t, Z, x2, y + 11, 2, 54, ["LOW", "HIGH", "ROOT", "VEL", "TUNE", "LEVEL", "WHEN", "LOOP"], ZC);
  else text(x2, y + 14, "NO ZONE CHOSEN", DIM);
  const x3 = x2 + 113;
  section(x3, y, 104, "AMP", Y, 128);
  { const ps = [2, 8, 9, 3].map(P); well(x3, y + 10, 104, 40, Y); envPic(x3 + 1, y + 11, 102, 38, ps[0].v, ps[1].v, ps[2].v, ps[3].v, null, 2, ps); }
  [[2, "A"], [8, "D"], [9, "S"], [3, "R"]].forEach(([id, l], i) => knobCell(2, P(id), x3 + i * 26, y + 55, l, 26));
  const x4 = x3 + 113;
  section(x4, y, 86, "FILTER", O, 128);
  well(x4, y + 10, 86, 40, O); area(x4 + 1, y + 11, 84, 38, (u) => resp(u, P(4).v, P(5).v, 0), O);
  pad2(x4 + 1, y + 11, 84, 38, 2, P(4), P(5), "Filter. Drag across for its frequency " + P(4).text + ", up and down for its resonance " + P(5).text);
  [[4, "FREQ"], [5, "RES"]].forEach(([id, l], i) => knobCell(2, P(id), x4 + i * 43, y + 55, l, 43));
  [[10, "ENV"], [7, "VOICES"]].forEach(([id, l], i) => knobCell(2, P(id), x4 + i * 43, y + 93, l, 43));
}
// a zone's number as a number under its name, dragged up and down (the large view's)
function zNum(x, y, w, label, t, i, f, v, show, lo, hi, per, tip) {
  const over = hit(x, y, w, 18, { tip: label + " " + show + ". " + tip, start: () => v, drag: (d, v0) => { const nv = Math.max(lo, Math.min(hi, v0 + upOf(d) * per)); send("w_zone", t, 0, i, f, nv); } });
  text(x, y, label, over ? INK : DIM); text(x, y + 9, show, tcol(t));
}
// ZONES' large view, as mock-up 17 draws it (docs/DEVICES-PLAN.md 11.5, 11.14, 11.1): the group tabs (only those
// that exist, "GROUP 3 RELEASE", and "+") and TRIGGER above the map; the map with the zones named, "127" and "1" on
// the velocity axis, the keys and their octaves under it; at its right the chosen zone's wave titled by the sample's
// name alone and its numbers (LOOP / TO and START / END in seconds, WHEN as a number cell, TUNE in cents); the kept
// additions (PAN, XFADE, REL FADE, DUPLICATE, REMOVE; the root line on each block); MORE at the lower right
const zHead = () => { const Z = zonesOf(sel.t), n = Z.zones.length, gs = new Set(Z.zones.map((q) => q.z[ZF.GRP] | 0)).size, nm = model && model.tracks[sel.t] && model.tracks[sel.t].dname ? model.tracks[sel.t].dname + ", " : "";
  return nm + n + (n === 1 ? " ZONE, " : " ZONES, ") + gs + (gs === 1 ? " GROUP" : " GROUPS"); };      // the large view's head: "GRAND, 10 ZONES, 3 GROUPS"
function drawZonesBig(x, top, Wd, h) {
  const t = sel.t, Z = zonesOf(t), P = (i) => par.get(i), c = tcol(t), q = Z.zones[Z.sel], ZC = ZPAL[4];
  if (!P(14)) return;
  inkTo(ACC.dev);
  const Y0 = top - 16, mw = 600, mh = Math.max(40, h + 16 - 78), g = zCur(Z), G = zGrp(Z, g);
  let ex = x + 4;
  for (const k of zGroupsIn(Z)) { const l = "GROUP " + (k + 1) + (zGroupRel(Z, k) ? " RELEASE" : ""), bw = tw(l) + 8; button(ex, Y0 + 18, bw, 10, l, k === g, { tip: "Group " + (k + 1) + ": chosen by " + ZT_NAME[zGrp(Z, k)[0] | 0] + ". Click to show it", click: () => { zTab = k; } }, zCol(k)); ex += bw + 1; }
  { const used = new Set(Z.zones.map((zq) => zq.z[ZF.GRP] | 0)), free = [0, 1, 2, 3, 4, 5, 6, 7].find((k) => !used.has(k) && k !== zTab);
    button(ex, Y0 + 18, 16, 10, "+", false, { tip: free === undefined ? "All eight groups are in use" : "A new group, " + (free + 1) + ": move zones into it with a zone's right-click list", click: () => { if (free === undefined) return say("ALL EIGHT GROUPS ARE IN USE."); zTab = free; say("GROUP " + (free + 1) + ". RIGHT-CLICK A ZONE TO MOVE IT INTO THIS GROUP."); } }, ZC); ex += 17; }
  text(ex + 14, Y0 + 20, "TRIGGER", DIM);
  { let bx = ex + 60; ZT_NAME.forEach((wd, k) => { const bw = tw(wd) + 8; button(bx, Y0 + 18, bw, 10, wd, (G[0] | 0) === k, { tip: "TRIGGER " + wd + ": " + ZT_TIP[k], click: () => { send("w_zone", t, 3, g, 0, k); say("GROUP " + (g + 1) + " CHOOSES BY " + wd + "."); } }, ZC); bx += bw + 1; }); }
  well(x + 22, Y0 + 32, mw, mh, ACC.dev);
  zoneMap(x + 23, Y0 + 33, mw - 2, mh - 2 + 2 + 16, t, Z, true, 16);
  text(x + 2, Y0 + 34, "127", DIM); text(x + 10, Y0 + 26 + mh, "1", DIM);
  const sx = x + 640;
  if (q) {
    const z = q.z, d = zoneSnd.get(q.path);
    text(sx, Y0 + 34, fitw(zName(q.path), 220), INK);           // (the wave titled by the sample's name alone)
    well(sx, Y0 + 46, 220, 50, ZC);
    if (d && d.n > 1) { const step = d.n / 218; for (let i = 0; i < 218; i++) { let m = 0; for (let j = Math.floor(i * step), e = Math.min(d.n, Math.floor((i + 1) * step)); j < e; j += Math.max(1, (e - j) >> 4)) m = Math.max(m, Math.abs(d.data[j])); const a = Math.max(1, Math.round(m * 22)); rect(sx + 1 + i, Y0 + 71 - a, 1, 2 * a, fade(ZC, 0.8)); } }
    else text(sx + 6, Y0 + 66, engine ? "THE WAVE IS ON THE MOVE" : "NOT IN THIS BROWSER", DIM);
    const mark = (f, col) => rect(sx + 1 + Math.round(Math.max(0, Math.min(1, z[f])) * 217), Y0 + 47, 1, 48, col);
    mark(ZF.START, INK); mark(ZF.END, INK);
    if ((z[ZF.LOOP] | 0) === 1) { mark(ZF.LS, ACC.warn); mark(ZF.LE, ACC.warn); }
    zZoneCells(t, Z, sx, Y0 + 104, 4, 56, ["LOW", "HIGH", "ROOT", "TUNE", "VEL LOW", "VEL HIGH", "START", "END", "LOOP S", "TO", "WHEN", "LEVEL"], ZC);
    // the kept additions (11.1): PAN, XFADE, REL FADE, LOOP as a key, DUPLICATE, REMOVE
    const ky = Y0 + 172;
    zZoneCells(t, Z, sx, ky, 1, 56, ["PAN"], ZC);
    zXfade(t, Z, g, sx + 56, ky, 52, (v) => "XFADE");
    text(sx + 56, ky + 9, Math.round((+G[1] || 0) * 100) + " %", (G[0] | 0) === 1 ? ZC : GREY);
    { const rf = +G[2] || 0, over = hit(sx + 112, ky - 2, 56, 20, { tip: "RELEASE FADE " + rf.toFixed(1) + " s: a release zone of this group plays softer the longer its key was held, and not at all past this. 0: always as loud. Drag up or right for more, down or left for less", start: () => rf, drag: (d, v0) => send("w_zone", t, 3, g, 2, Math.max(0, Math.min(10, v0 + upOf(d) / 20))) });
      text(sx + 112, ky, "REL FADE", over ? INK : DIM); text(sx + 112, ky + 9, rf ? rf.toFixed(1) + " S" : "OFF", ZC); }
    button(sx, ky + 24, 46, 11, "LOOP", (z[ZF.LOOP] | 0) === 1, { tip: "LOOP " + ((z[ZF.LOOP] | 0) ? "on: it loops between its loop points while held" : "off: it plays once through"), click: () => send("w_zone", t, 0, Z.sel, ZF.LOOP, (z[ZF.LOOP] | 0) ? 0 : 1) }, ZC);
    button(sx + 50, ky + 24, 70, 11, "DUPLICATE", false, { tip: "A copy of this zone, as the last", click: () => { send("w_zone", t, 4, Z.sel); say("ZONE DUPLICATED."); } }, ZC);
    button(sx + 124, ky + 24, 58, 11, "REMOVE", false, { tip: "Take this zone out", click: () => { send("w_zone", t, 2, Z.sel); say("ZONE REMOVED."); } }, ZC);
  } else text(sx, Y0 + 34, "NO ZONE CHOSEN", DIM);
  { // MORE (11.14): LEVEL, TUNE, GLIDE, VELOCITY, LFO RATE, LFO PITCH, LFO FILT, cells 37 wide, two rows, at the lower right
    const ids = [[0, "LEVEL"], [1, "TUNE"], [11, "GLIDE"], [6, "VELOCITY"], [12, "LFO RATE"], [13, "LFO PITCH"], [14, "LFO FILT"]];
    const cwOf = (l) => Math.max(37, tw(l) + 3), rows = [ids.slice(0, 4), ids.slice(4)], rw = Math.max(...rows.map((r) => r.reduce((a, [, l]) => a + cwOf(l), 0)));      // (cells 37, or as wide as their word: no label cut)
    const mx = x + Wd - rw - 6, my = Y0 + h + 16 - 84 - 6;
    section(mx, my, rw, "MORE", ACC.dev, 84);
    rows.forEach((r, ri) => { let cx = mx; r.forEach(([id, l]) => { knobCell(2, P(id), cx, my + 10 + ri * 36, l, cwOf(l)); cx += cwOf(l); }); });
  }
}
// ---- the inserts
function drawDrive(x, y, dv, m) {                     // what comes out for what goes in; the dot rides it as loud as the track
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(3)) return;
  const g = 1 + P(0).v * P(0).v * 12, f = (v) => Math.tanh(v * g) / Math.tanh(g), a = Math.sin(now / 70) * level();
  const x0 = x, y0 = y;                                 // (laid out as docs/mockups/fx/drive-after.png: the curve in a well, MIX beside it; the curve's kind, AUTO and 2X in the band under the knobs)
  well(x, y, 64, 58); x += 2; y += 2;
  dith(x + 30, y, 1, 54, "hl", GREY); dith(x, y + 27, 60, 1, "vl", GREY);
  plot(x, y, 60, 54, (u) => f(u * 2 - 1));
  rect(x + 29 + Math.round(a * 29), y + 26 - Math.round(f(a) * 26), 3, 3, c);
  pad2(x0, y0, 64, 58, dv, P(1), P(0), "Drive " + P(0).text + ". Drag up and down for drive, across for tone " + P(1).text);
  knobCell(dv, P(2), x0 + 66, y0 + 9, "MIX", 38, "", 17);
  fxGrid(x0, y0, dv, 112, [[FXK(P(0), "DRIVE"), FXK(P(1), "TONE"), FXK(P(3), "LEVEL")], []], c);
  if (P(4)) { const cw = 34, cur = val(P(4)), W3 = ["SOFT", "HARD", "FOLD"]; segBar(x0 - 1, y0 + 104, [cw, cw + 1, cw + 1], W3, cur, W3.map((w2) => "The curve: " + w2 + helpOf(P(4))), (i) => { setInt(dv, P(4), i); say("CURVE " + W3[i] + "."); }, c); }
  if (P(5)) fxSwitch(x0 - 1, y0 + 119, 51, 11, dv, P(5), "AUTO", ACC.top);
  if (P(6)) fxSwitch(x0 + 52, y0 + 119, 51, 11, dv, P(6), "2X", ACC.top);
}
function drawCrush(x, y, dv, m) {                     // a sine as the effect leaves it: fewer bits, fewer samples
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(2)) return;
  const q = Math.pow(2, 1 + 6 * (1 - P(0).v)), n = Math.round(6 + 58 * Math.pow(1 - P(1).v, 2)), ph = now / 2400;
  well(x, y, 102, 92);                                  // (laid out as docs/mockups/fx/crush-after.png)
  plot(x + 2, y + 2, 98, 88, (u) => Math.sin(2 * Math.PI * (u * 1.5 + ph)) * 0.72, GREY);
  plot(x + 2, y + 2, 98, 88, (u) => Math.round(Math.sin(2 * Math.PI * (Math.floor(u * n) / n * 1.5 + ph)) * q) / q * 0.84, c);
  pad2(x, y, 102, 92, dv, P(1), P(0), "Crush. Drag across for fewer samples " + P(1).text + ", up and down for fewer bits " + P(0).text);
  fxGrid(x, y, dv, 112, [[FXK(P(0), "BITS"), FXK(P(1), "RATE"), FXK(P(2), "MIX")]], c);
}
function drawFilterIns(x, y, dv, m) {
  const P = (i) => m.get(i);
  if (!P(2)) return;
  filterPic(x, y, 114, 60, dv, P(0), P(1), Math.min(2, val(P(2))), -1);
  if (P(3)) {                                           // (filter-after.png: NOTCH among the kinds, the 12 / 24 slope beside them, DRIVE beside RES)
    const W4 = fxWords(P(2)), ws = W4.map((w2) => tw(w2) + 8), x2 = x - 1 + ws.reduce((a, b) => a + b, 0) + 4;
    segBar(x - 1, y + 67, ws, W4, val(P(2)), W4.map((w2) => "Filter type " + w2 + helpOf(P(2))), (i) => { setInt(dv, P(2), i); say("FILTER " + W4[i] + "."); }, tcol(sel.t));
    segBar(x2, y + 67, [16, 16], ["12", "24"], val(P(3)), ["12 dB an octave: gentle", "24 dB an octave: steep"], (i) => { setInt(dv, P(3), i); say(["12", "24"][i] + " DB SLOPE."); }, ACC.top);
    knobCell(dv, P(4), x + 101, y + 86, "DRIVE", 44, "", 19);
  } else choice(x, y + 68, 114, dv, P(2), ["LOW", "BAND", "HIGH"]);
  knobCell(dv, P(0), x + 13, y + 86, "FREQ", 44, "", 19); knobCell(dv, P(1), x + 57, y + 86, "RES", 44, "", 19);
}

function drawComp(x, y, dv, m) {                      // what comes out for what goes in, bent over at the threshold; the dot is the track now, the meter how much is held back
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(3)) return;
  const thr = P(0).v * 48 - 48, ratio = Math.max(1, val(P(1))), f = (db) => db < thr ? db : thr + (db - thr) / ratio, slot = dv < 6 ? dv - 4 : dv - 8;
  const gr = S.insgr ? S.insgr[slot] : 1, lv = Math.max(-48, 20 * Math.log10(Math.max(0.004, tr(sel.t).meter)));
  const x0 = x, y0 = y, N = 54;                         // (laid out as docs/mockups/fx/comp-after.png: the curve and the meter as before, LOOK under what it holds back, two rows)
  well(x, y, 58, 58); x += 2; y += 2;
  dith(x, y, N, N, "d12");
  line(x, y + N - 1, x + N - 1, y, GREY);
  plot(x, y, N, N, (u) => f(u * 48 - 48) / 24 + 1);
  const tx = x + Math.round((thr + 48) / 48 * (N - 1));
  dith(tx, y, 1, N, "hl", INK);
  rect(x + Math.round((lv + 48) / 48 * (N - 1)) - 1, y + N - 1 - Math.round((f(lv) + 48) / 48 * (N - 1)) - 1, 3, 3, INK);
  pad2(x0, y0, 58, 58, dv, P(0), P(1), "Compressor. Drag across for the threshold " + P(0).text + ", up and down for the ratio " + P(1).text);
  meter(x0 + 61, y0, 9, 58, (1 - gr) * 2.5);
  const cx = x0 + 74;
  text(cx, y0 + 1, "HOLDS", DIM); text(cx, y0 + 9, "BACK", DIM);
  text(cx, y0 + 20, (gr < 0.999 ? (20 * Math.log10(gr)).toFixed(1) : "0.0") + " DB", gr < 0.999 ? c : INK);
  if (P(7)) fxSwitch(cx, y0 + 41, 50, 13, dv, P(7), "LOOK", ACC.top);
  fxGrid(x0, y0, dv, 132, [[FXK(P(0), "THR"), FXK(P(1), "RATIO"), FXK(P(4), "ATK"), FXK(P(2), "REL")], [FXK(P(5), "KNEE"), FXK(P(3), "GAIN"), FXK(P(6), "MIX"), P(8) ? FXL(P(8), "KEY") : null]], c);
}
function drawEq(x, y, dv, m) {                        // what the three bands do across the range: a handle each, dragged up and down, the middle one across too
  const P = (i) => m.get(i), w = 136, h = 88, x0 = x;      // (laid out as docs/mockups/fx/eq-after.png: the picture in a well, the knobs under it)
  if (!P(3)) return;
  well(x, y, 140, 92); x += 2; y += 2;
  const gl = (P(0).v - 0.5) * 30, gm = (P(1).v - 0.5) * 30, gh = (P(3).v - 0.5) * 30, fm = 200 * Math.pow(30, P(2).v), F = (u) => 30 * Math.pow(600, u), U = (f) => Math.log(f / 30) / Math.log(600);
  const at = (u) => { const f = F(u), q = Math.log2(f / fm); return gl / (1 + (f / 150) ** 2) + gm * Math.exp(-q * q / 1.3) + gh * (f / 5000) ** 2 / (1 + (f / 5000) ** 2); };
  const Y = (db) => y + (h >> 1) - Math.round(Math.max(-15, Math.min(15, db)) / 15 * ((h >> 1) - 1));
  rect(x, y + (h >> 1), w, 1, GREY);
  g.globalAlpha = 0.22; g.fillStyle = FG;
  for (let i = 0; i < w; i++) { const yy = Y(at(i / (w - 1))), mid = y + (h >> 1); g.fillRect(x + i, Math.min(yy, mid), 1, Math.abs(yy - mid) + 1); }
  g.globalAlpha = 1;
  plot(x, y, w, h, (u) => Math.max(-15, Math.min(15, at(u))) / 15 * (1 - 2 / h));
  grab(x + Math.round(U(150) * (w - 1)), Y(gl), dv, null, P(0), w, h, "Low band " + P(0).text + ". Drag up and down");
  grab(x + Math.round(U(fm) * (w - 1)), Y(gm), dv, P(2), P(1), w * 0.62, h, "Middle band " + P(1).text + " at " + P(2).text + ". Drag across for where, up and down for how much");
  grab(x + Math.round(U(5000) * (w - 1)), Y(gh), dv, null, P(3), w, h, "High band " + P(3).text + ". Drag up and down");
  fxGrid(x0, y - 2, dv, 150, [[FXK(P(0), "LOW"), FXK(P(1), "MID"), FXK(P(2), "FREQ"), FXK(P(3), "HIGH")]]);
}
// ---- the returns and the master
// The delay's picture is the same whether the delay is a return's or sits in a track's chain: it is drawn from whichever
// device's values it is given (m), and its controls name that device (dv). So with the reverb's below.
function drawDelay(x, y, dv = 6, m = fx[0], last = "RETURN") {       // the echoes: how far apart, how fast they fade, which side; the one sounding now is lit
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(4)) return;
  const steps = [0.5, 2 / 3, 1, 4 / 3, 2, 3, 4, 6, 8, 16, 32][val(P(0))], ins = last === "MIX", PW = ins ? 184 : 190, PH = ins ? 88 : 64, x0 = x, y0 = y;
  if (ins) { well(x, y, 188, 92); x += 2; y += 2; }      // (the insert laid out as docs/mockups/fx/delay-after.png)
  const gap = Math.max(5, 8 + Math.round(Math.min(steps, 8) * 5 * (steps > 8 ? 1 + Math.log2(steps / 8) * 0.5 : 1))), fb = P(1).v * 0.95, wdt = P(3).v, tone = P(2).v, mid = PH >> 1, tall = mid - 2;
  const beat = S.state[0] > 0 ? Math.floor(now / (steps * 15000 / S.state[1])) : -1, n = Math.floor((PW - 4) / gap);
  rect(x, y + mid, PW, 1, GREY);
  for (let k = 0; k <= n; k++) {
    const hgt = Math.max(1, Math.round(Math.pow(fb, k) * tall)), up = wdt < 0.3 || k % 2 === 0, lit = beat >= 0 && beat % (n + 1) === k, dull = Math.pow(tone, k * 0.5);
    const bx = x + k * gap, by = up ? y + mid - hgt : y + mid + 1;
    if (lit) rect(bx, by, 4, hgt, c); else if (dull > 0.6) rect(bx, by, 4, hgt); else dith(bx, by, 4, hgt, dull > 0.3 ? "d75" : "d50");
  }
  pad2(x0, y0, ins ? 188 : 190, ins ? 92 : 64, dv, P(0), P(1), "Delay. Drag across for the time " + P(0).text + ", up and down for feedback " + P(1).text);
  if (ins) return fxGrid(x0, y0, dv, 198, [[FXK(P(0), "TIME", 36), FXK(P(1), "FEEDBK", 36), FXK(P(2), "TONE", 36), FXK(P(3), "WIDTH", 36), FXK(P(4), "DRY/WET", 48)]], c);     // (DRY/WET since part 35: docs/M0-AUDIT.md 233)
  [[0, "TIME"], [1, "FEEDBK"], [2, "TONE"], [3, "WIDTH"], [4, last]].forEach(([id, l], i) => knobCell(dv, P(id), x + i * 38, y + 76, l));
}
// REVERB (docs/M0-AUDIT.md 780): a drawing of the room its settings make, not a measurement. The sound at the left, PREDELAY's
// gap, the room's first reflections (the catalog's "rooms", core/verb.c) and the tail behind them, falling as DECAY lets it;
// how fast the highs and the lows fall as a line each. Time is drawn in close at its start, so 5 ms and 12 s both show
const RV_CLASSIC = 6, rvOld = (m) => !m.get(7) || val(m.get(7)) === RV_CLASSIC;
function drawReverb(x, y, dv, m) {
  const P = (i) => m.get(i), c = showMaster && strip >= 0 ? SCOL[strip] : tcol(sel.t), old = rvOld(m), W = old ? 188 : 260, H = 58;
  if (!P(6)) return;
  const size = P(0).v, dec = P(1).v, pre = P(3).v * 0.2, iw = W - 14, x0 = x + 5, base = y + H - 12, tall = H - 17;
  const sec = old ? 0.098 * (0.6 + 0.9 * size) / -Math.log10(0.72 + 0.265 * dec) : 0.2 * Math.pow(60, dec);      // (CLASSIC's: its combs' mean turn and what each gives back)
  const X = (t) => x0 + Math.round(Math.pow(Math.min(1, t / 12.2), 0.35) * iw), T = (px) => 12.2 * Math.pow(Math.max(0, px - x0) / iw, 1 / 0.35);
  const xs = X(pre) + 2, xe = Math.min(X(pre + sec), x0 + iw), hAt = (px, s) => Math.round(Math.max(0, Math.min(1, 1 - (T(px) - pre) / s)) * tall * 0.8), loud = level(), tick = Math.floor(now / 130);
  const rnd = (i) => fr(Math.sin(i * 127.1) * 43758.5453);
  well(x, y, W, H);
  rect(x0 - 2, base + 1, iw + 4, 1, GREY);
  for (const [t, l] of [[0.1, "100 MS"], [1, "1 S"], [10, "10 S"]]) { rect(X(t), base + 1, 1, 3, GREY); text(t > 5 ? X(t) - tw(l) - 1 : X(t) + 3, base + 4, l, GREY); }
  if (xe > xs) {
    area(xs, base - tall, xe - xs + 1, tall + 1, (u) => hAt(xs + u * (xe - xs), sec) / tall, c);
    const n = old ? 40 : 30 + Math.round(P(11).v * 130);      // the thicker the DIFFUSE, the more of it there is; a quarter out at any moment: it shimmers
    for (let i = 0; i < n; i++) {
      const px = xs + Math.round(rnd(i) * (xe - xs)), h = hAt(px, sec);
      if (h > 2 && fr(rnd(i + tick) * 7) > 0.25) rect(px, base - 1 - Math.floor(rnd(i + 500) * (h - 2)), 1, 1, rnd(i + 900) < 0.15 + loud ? INK : c);
    }
  }
  if (!old) {
    for (const [s, col] of [[sec * 0.4 * Math.pow(4, P(9).v), ACC.warn], [sec * (1 - 0.85 * P(2).v), FX_SKY]])      // the lows, the highs: a dot in two
      for (let px = xs; px <= x0 + iw && T(px) - pre < s; px += 2) rect(px, base - hAt(px, s), 1, 1, col);
    const room = ((CAT && CAT.rooms) || [])[val(P(7))] || [], er = P(10).v;
    for (const [ms, lv] of room) { const h = Math.round(lv * (er < 0.5 ? 2 * er : 1) * (0.55 + 0.45 * er) * tall), px = X(pre + ms * (0.55 + 0.9 * size) / 1000); if (h > 1) { rect(px - 1, base - h, 3, h, WELL); rect(px, base - h, 1, h + 1, INK); } }
  }
  rect(x0 - 2, base - tall, 3, tall + 1, loud > 0.05 ? c : INK);      // the sound itself
  const dp = old ? { ...P(1), text: Math.round(dec * 100) + " %" } : P(1);      // (CLASSIC has no seconds to show: a percent, as it had)
  pad2(x, y, W, H, dv, P(1), P(0), (old ? "The old reverb. " : "A drawing of the room from its settings. ") + "Drag across for decay " + dp.text + ", up and down for size " + P(0).text);
  if (!old) grab(X(pre), base - tall + 2, dv, P(3), P(10), X(0.2) - x0, tall, "Predelay " + P(3).text + ", early reflections " + P(10).text + ". Drag across for the gap, up and down for the reflections");
  if (P(7)) fxListBox(x + W - 60, y + 4, 56, dv, P(7), "MODE", c);
  if (old) return fxGrid(x, y, dv, 198, [[FXK(P(0), "SIZE"), FXK(dp, "DECAY"), FXK(P(2), "DAMP"), FXK(P(3), "PREDLY")], [FXK(P(5), "LOCUT"), FXK(P(6), "MOD"), FXK(P(4), "DRY/WET")]], c);
  const K = (i, l, fw = 36) => FXK(P(i), l, fw);
  fxGrid(x, y, dv, 270, [[K(1, "DECAY"), K(0, "SIZE"), K(3, "PREDLY"), K(5, "LOCUT"), K(8, "HICUT"), K(6, "MOD"), K(4, "DRY/WET", 48)],
    [K(2, "DAMP"), K(9, "BASS"), K(10, "EARLY"), K(11, "DIFFUS"), K(12, "WIDTH"), K(13, "DUCK"), { ...K(14, "RELEASE", 48), idle: P(13).v < 0.005 ? "DUCK is at 0" : "" }]], c);
}
function drawChorus(x, y) {                           // two copies drifting against the straight line of the sound
  const P = (i) => fx[2].get(i), c = tcol(sel.t);
  if (!P(12)) return;
  const hz = 0.05 * Math.pow(120, P(10).v), d = P(11).v, ph = now / 1000 * hz * 2 * Math.PI;
  rect(x, y + 32, 116, 1, GREY);
  plot(x, y, 116, 64, (u) => Math.sin(u * 9 + Math.sin(ph) * d * 3) * (0.25 + d * 0.6));
  plot(x, y, 116, 64, (u) => Math.sin(u * 9 + Math.sin(ph + 1.57) * d * 3 + 1) * (0.25 + d * 0.6), c);
  pad2(x, y, 116, 64, 8, P(10), P(11), "Chorus. Drag across for rate " + P(10).text + ", up and down for depth " + P(11).text);
  [[10, "RATE"], [11, "DEPTH"], [12, "RETURN"]].forEach(([id, l], i) => knobCell(8, P(id), x + i * 38, y + 76, l));
}
// ---- an audio track's player, and the picture of a clip's sound that it and the clip editor share
// The outline of the chosen clip's sound, w dots wide: the stretch that plays is in the track's colour and the rest
// grey; in SLICE mode a tick stands where each piece begins; a white line runs where LOOP is reading. The left half
// drags the stretch's start, the right half its end: a trim, as in Live (the owner, 590): the clip gets shorter or longer with it, so its speed and pitch
// stay. With Cmd, or a second finger held, the clip keeps its length and what is left is stretched to fill it, as it was before. FREE plays at its own
// speed whatever the stretch, so there only the mark moves
function trimDrag(k, v, left) {                         // k: the stretch as the drag found it { as, ae, len, u }, u how much of the sound a step plays; v: where the mark would be. Gives [as, ae, len]
  if (left) {
    v = Math.max(0, Math.min(0.999, v));
    if (k.ae >= 0.999) { const n = Math.max(1, Math.min(256, Math.ceil((1 - v) / k.u - 1e-4))); return [v, v + n * k.u, n]; }      // to the sound's very end: the start anywhere, the last step's rest silent
    const n = Math.max(1, Math.min(256, Math.floor(k.ae / k.u + 1e-4), Math.round((k.ae - v) / k.u))); return [Math.max(0, k.ae - n * k.u), k.ae, n];      // its end is cut already: the start by whole steps, so the end stays where it is
  }
  const n = Math.max(1, Math.min(256, v >= 0.995 ? Math.ceil((1 - k.as) / k.u - 1e-4) : Math.round((v - k.as) / k.u))); return [k.as, k.as + n * k.u, n];
}
function soundPic(x, y, w, h, tall) {
  const t = sel.t, c = sel.c, q = clipOf(model, t, c), au = q.au, col = tcol(t), wv = S.wave, mode = par.get(0) ? val(par.get(0)) : 0;
  well(x - 1, y - 1, w + 2, h + 2);
  if (!au) {
    const m1 = recHere(t, c) && recOn() ? (recState() === 1 ? "WAITING FOR THE BAR" : "RECORDING") : "NO SOUND IN THIS CLIP", m2 = recHere(t, c) && recOn() ? "PRESS REC AGAIN TO END" : tall ? "PRESS REC, DROP A SOUND FILE ON THE PAGE, OR CLICK HERE TO CHOOSE ONE" : "DROP A FILE OR PRESS LOAD";
    text(x + ((w - tw(m1)) >> 1), y + (h >> 1) - 9, m1, INK); text(x + Math.max(2, (w - tw(m2)) >> 1), y + (h >> 1) + 2, fitw(m2, w), DIM);
    hit(x, y, w, h, { tip: clipWord(t, c, "Clip ") + " holds no sound yet. Click to choose a sound file, or drop one on the page", click: () => picker.click() });
    return;
  }
  const as = au[1], ae = Math.min(1, au[2]), xs = Math.round(as * (w - 1)), xe = Math.max(xs + 2, Math.round(ae * (w - 1)) + 1);
  for (let i = 0; i < w; i++) { const bh = Math.max(1, Math.round(wv[4 + Math.floor(i * 128 / w)] / 255 * (h - 2))); rect(x + i, y + ((h - bh) >> 1), 1, bh, i >= xs && i < xe ? col : GREY); }
  if (mode === 1 && par.get(1)) {                       // SLICE: where each piece begins
    const per = [4, 2, 1, 0.5][val(par.get(1))] || 1, n = Math.max(1, Math.round(q.len / per));
    if ((xe - xs) / n >= 3) for (let k = 0; k < n; k++) rect(x + xs + Math.round(k * (xe - xs) / n), y, 1, tall ? 6 : 4, INK);
  }
  rect(x + xs, y, 1, h, INK); rect(x + xs, y, 4, 3, INK);
  rect(x + xe - 1, y, 1, h, INK); rect(x + xe - 4, y + h - 3, 4, 3, INK);
  if (S.live[0] >= 0 && S.live[2] === c && S.state[0] > 0) rect(x + Math.round(S.live[0] * (w - 1)), y, 1, h, "#ffffff");
  const mid = (xs + xe) >> 1, pc = (v) => Math.round(v * 100) + " percent";
  const how = mode === 2 ? "" : ". Drag to trim: the clip's length goes with it, its pitch stays. With " + CMDKEY + ", or a second finger, the clip keeps its length and the sound is stretched to fill it";
  const trim = (left) => ({ start: () => ({ as: au[1], ae: au[2], len: q.len, u: (au[2] - au[1]) / q.len, was: "" }),
    drag: (d, k) => {
      const v = (left ? k.as : Math.min(1, k.ae)) + d.dx / w;
      if (mode === 2 || cmdHeld) { k.was = "s"; return send("w_audioclip", t, c, left ? 1 : 2, 0, left ? Math.max(0, Math.min(Math.min(1, au[2]) - 0.005, v)) : Math.max(au[1] + 0.005, Math.min(1, v))); }
      const r = trimDrag(k, v, left), key = r.join(); if (key === k.was) return;
      k.was = key; k.n = r[2]; if (send("w_audiotrim", t, c, r[0], r[1], r[2]) !== false) say((left ? "IT STARTS " + pc(r[0]).toUpperCase() + " IN: " : "IT ENDS " + pc(Math.min(1, r[1])).toUpperCase() + " IN: ") + lenWords(r[2]) + ", AT THE SAME PITCH.");
    }, menu: () => audioMenu(t, c) });
  hit(x, y, mid, h, { tip: "The stretch starts " + pc(as) + " of the way into the sound" + (how || ". Drag across to move where it starts"), ...trim(true) });
  hit(x + mid, y, w - mid, h, { tip: "The stretch ends " + pc(ae) + " of the way into the sound" + (how || ". Drag across to move where it ends"), ...trim(false) });
}
// how far from its own speed REPITCH plays the chosen clip's stretch, in semitones; null when that is not known
function loopShift() {
  const q = clipOf(model, sel.t, sel.c), secs = S.live[1];
  if (!q.au || !(secs > 0)) return null;
  return 12 * Math.log2(secs * (q.au[2] - q.au[1]) / (q.len * 15 / S.state[1]));
}
function drawLoop(x, y, dv, m) {
  const P = (i) => m.get(i);
  if (!P(5)) return;
  const mode = val(P(0)), sh = loopShift();
  section(x, y, 242, ["REPITCH: AS LONG AS THE CLIP", "SLICE: EACH PIECE ON ITS BEAT", "FREE: AT ITS OWN SPEED", "WARP: THE CLIP'S TIME, ITS OWN PITCH"][mode] || "LOOP", ACC.dev);
  soundPic(x, y + 12, 242, 54, false);
  choice(x, y + 72, 178, dv, P(0), ["REPITCH", "SLICE", "FREE", "WARP"]);      // (WARP: stretched to the clip's length at its own pitch, docs/M0-AUDIT.md 123)
  choice(x + 182, y + 72, 60, dv, P(4), ["FWD", "REV"]);
  if (mode === 1) knobCell(dv, P(1), x, y + 92, "GRID"); else if (mode === 0) {                // REPITCH has no grid: say what it does to the pitch instead
    const s = sh == null ? "" : Math.abs(sh) < 0.05 ? "OWN" : (sh > 0 ? "+" : "") + sh.toFixed(1);
    if (sh != null) { const u = Math.abs(sh) < 0.05 ? "SPEED" : "SEMI"; text(x + ((40 - tw("PITCH")) >> 1), y + 96, "PITCH", DIM); text(x + ((40 - tw(s)) >> 1), y + 106, s, INK); text(x + ((40 - tw(u)) >> 1), y + 116, u, DIM); }
    hit(x, y + 92, 40, 34, { tip: sh == null ? "Launch the clip to see how far from its own speed the sound is played" : Math.abs(sh) < 0.05 ? "The sound is played at its own speed and pitch" : "To last the clip's length the sound is played " + Math.abs(sh).toFixed(1) + " semitones " + (sh > 0 ? "up" : "down") + ". Change the clip's length, or choose SLICE to keep its pitch" });
  }
  if (mode !== 0) knobCell(dv, P(2), x + 40, y + 92, "PITCH");
  if (mode === 1) knobCell(dv, P(3), x + 80, y + 92, "LENGTH");
  if (mode === 3 && P(6)) text(x + 84, y + 92, "FOR", DIM), choice(x + 84, y + 104, 84, dv, P(6), ["DRUMS", "TONES"]);      // WARP's grain: short for hits, long for held sounds
  knobCell(dv, P(5), x + 200, y + 92, "LEVEL");
}
// The pulse gate: one quarter note of its pulses. A block is as wide as the gate stays open and the gap after it as
// low as it shuts; soft edges lean. The bar under it is what it lets through now.
function drawGate(x, y, dv, m) {
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(3)) return;
  const n = [1, 2, 3, 4, 6, 8][val(P(0))] || 4, depth = P(1).v, width = 0.05 + 0.9 * P(2).v, sm = P(3).v, slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv], open = S.insgr ? Math.max(0, Math.min(1, S.insgr[slot])) : 1;
  const w = 150, h = 52, pw = (w - 4) / n, low = Math.round((h - 6) * (1 - depth));      // (laid out as docs/mockups/fx/gate-after.png: the picture over two rows)
  well(x, y, w, h + 6);
  if (P(6)) { gateSteps(x, y, w, h + 6, dv, P, c); return fxGrid(x, y, dv, 160, [[FXK(P(0), "RATE"), FXK(P(1), "DEPTH"), FXK(P(2), "WIDTH")], [FXK(P(3), "SMOOTH"), FXK(P(4), "SWING"), FXK(P(5), "SHIFT")]], c); }
  for (let k = 0; k < n; k++) {
    const bx = x + 2 + Math.round(k * pw), ow = Math.max(1, Math.round(pw * width)), gw = Math.round((k + 1) * pw) - Math.round(k * pw) - ow, lean = Math.min(gw, Math.round(sm * gw * 0.8));
    rect(bx, y + 3, ow, h - 6, c);
    for (let i = 0; i < gw; i++) { const hh = i < lean ? Math.round(low + (h - 6 - low) * (1 - (i + 1) / (lean + 1))) : low; rect(bx + ow + i, y + h - 3 - Math.max(1, hh), 1, Math.max(1, hh), i < lean ? fade(c, 0.75) : hh > 1 ? fade(c, 0.5) : GREY); }
  }
  rect(x + 2, y + h, Math.round((w - 4) * open), 3, INK);
  pad2(x, y, w, h + 6, dv, P(2), P(1), "Pulse gate, " + P(0).text + " notes. Drag across for how much of each pulse is open, " + P(2).text + ", up and down for how far it shuts between them, " + P(1).text);
  fxGrid(x, y, dv, 160, [[FXK(P(0), "RATE"), FXK(P(1), "DEPTH"), FXK(P(2), "WIDTH")], [FXK(P(3), "SMOOTH"), FXK(P(4), "SWING"), FXK(P(5), "SHIFT")]], c);
}
// LOFI, three pictures to drag on: the wave as it leaves (driven, with fewer samples and fewer levels); the sine it is
// multiplied by; and a tape of what the device has just done, a block every tenth of a second: the sound passing, a
// hole, or a piece played again. The tape is the device's own word (its meter), not a guess at it.
const lofiTape = new Map();
function drawLofi(x, y, dv, m) {
  const P = (i) => m.get(i), c = tcol(sel.t);
  if (!P(7)) return;
  const slot = { 4: 0, 5: 1, 10: 2, 11: 3 }[dv], st = S.insgr && S.insgr[slot] !== undefined ? S.insgr[slot] : 1;
  const bits = 16 - val(P(0)), q = bits >= 16 ? 0 : Math.pow(2, bits - 1), n = Math.round(4 + 92 * Math.pow(1 - P(2).v, 2)), d = P(1).v, gn = 1 + d * d * 40, wet = Math.min(1, d * 8), ph = now / 2400;
  const drive = (v) => v + (Math.tanh(v * gn) / Math.tanh(Math.min(gn, 4)) - v) * wet, crush = (v) => q <= 0 ? v : Math.abs(v) < 0.002 ? 0 : (Math.floor(v * q) + 0.5) / q;
  well(x, y, 101, 92);                                  // (laid out as docs/mockups/fx/lofi-after.png: the three pictures the full height)
  plot(x + 2, y + 2, 97, 88, (u) => Math.sin(TAU * (u * 1.5 + ph)) * 0.6, GREY);
  plot(x + 2, y + 2, 97, 88, (u) => crush(drive(Math.sin(TAU * (Math.floor(u * n) / n * 1.5 + ph)) * 0.6)) * 0.95, c);
  pad2(x, y, 101, 92, dv, P(2), P(0), "The wave as it leaves. Drag across to keep fewer samples, " + P(2).text + ", up and down for fewer bits, " + P(0).text + ". Drive " + P(1).text + " flattens its tops");
  const dep = P(5).v, cyc = 1 + 5 * P(4).v, mp = now / 1000 * (0.4 + 3 * P(4).v), mod = (u) => 1 - dep + dep * Math.sin(TAU * (u * cyc + mp));
  well(x + 105, y, 59, 92);
  rect(x + 107, y + 46, 55, 1, GREY);
  plot(x + 107, y + 2, 55, 88, (u) => -Math.abs(mod(u)) * 0.9, fade(c, 0.5));
  plot(x + 107, y + 2, 55, 88, (u) => Math.abs(mod(u)) * 0.9, c);
  pad2(x + 105, y, 59, 92, dv, P(4), P(5), "The sine the sound is multiplied by. Drag across for how fast, " + P(4).text + ", up and down for how much, " + P(5).text);
  const key = sel.t + ":" + dv;
  let h = lofiTape.get(key);
  if (!h) lofiTape.set(key, h = { t: now, a: new Array(19).fill(1), low: 1 });
  h.low = Math.min(h.low, st);                          // the least it was since the last block: a short hole is not missed
  if (now - h.t >= 100) { h.a.push(h.low); h.a.shift(); h.t = now; h.low = 1; }
  well(x + 168, y, 106, 92);
  h.a.forEach((v, i) => {
    const bx = x + 172 + i * 5, last = i === h.a.length - 1;
    if (v < 0.25) rect(bx, y + 74, 4, 2, GREY);         // a hole: nothing there
    else if (v < 0.75) { rect(bx, y + 8, 4, 72, fade(c, 0.5)); rect(bx, y + 8, 4, 2, INK); }      // a piece played again
    else rect(bx, y + 8, 4, 72, c);
    if (last) rect(bx, y + 85, 4, 2, INK);              // now
  });
  text(x + 172, y + 2, st < 0.25 ? "HOLE" : st < 0.75 ? "FROZEN" : "", INK);
  pad2(x + 168, y, 106, 92, dv, P(6), P(3), "What it has just done: the sound passing, a hole, or a piece played again. Drag across for more freezes, " + P(6).text + ", up and down for more holes, " + P(3).text + ". A frozen piece is " + P(7).text + " long");
  fxGrid(x, y, dv, 284, [[FXK(P(0), "BITS"), FXK(P(1), "DRIVE"), FXK(P(2), "REDUX"), FXK(P(3), "DROP"), FXK(P(4), "RATE"), FXK(P(5), "DEPTH"), FXK(P(6), "FRZ"), FXK(P(7), "TIME")]], c);
}
