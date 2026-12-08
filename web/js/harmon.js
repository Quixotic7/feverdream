// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// HARMONOSCOPE's names (docs/HARMONOSCOPE.md): core/hscope.c's rule, line for line; change both. Here the signs are
// the real ones (♭ ♯ ø °); the page's 5x7 face draws them.
const F = "♭", S = "♯";
const T = [
  ["maj", "maj", "major", "", "major", 0, [0, 4, 7], ["R", "3", "5"]],
  ["m", "m", "minor", "", "minor", 1, [0, 3, 7], ["R", F + "3", "5"]],
  ["dim", "dim", "diminished", "°", "diminished", 1, [0, 3, 6], ["R", F + "3", F + "5"]],
  ["aug", "aug", "augmented", "+", "augmented", 0, [0, 4, 8], ["R", "3", S + "5"]],
  ["sus4", "sus4", "suspended four", "sus4", "suspended four", 0, [0, 5, 7], ["R", "4", "5"]],
  ["sus2", "sus2", "suspended two", "sus2", "suspended two", 0, [0, 2, 7], ["R", "2", "5"]],
  ["5", "5", "five", "5", "five", 0, [0, 7], ["R", "5"]],
  ["7", "7", "seven", "7", "seven", 0, [0, 4, 7, 10], ["R", "3", "5", F + "7"]],
  ["maj7", "M7", "major seven", "maj7", "major seven", 0, [0, 4, 7, 11], ["R", "3", "5", "7"]],
  ["m7", "m7", "minor seven", "7", "minor seven", 1, [0, 3, 7, 10], ["R", F + "3", "5", F + "7"]],
  ["m7" + F + "5", "m7" + F + "5", "minor seven flat five", "ø7", "half-diminished seven", 1, [0, 3, 6, 10], ["R", F + "3", F + "5", F + "7"]],
  ["dim7", "dim7", "diminished seven", "°7", "diminished seven", 1, [0, 3, 6, 9], ["R", F + "3", F + "5", F + F + "7"]],
  ["m(maj7)", "mM7", "minor major seven", "(maj7)", "minor major seven", 1, [0, 3, 7, 11], ["R", F + "3", "5", "7"]],
  ["6", "6", "six", "add6", "six", 0, [0, 4, 7, 9], ["R", "3", "5", "6"]],
  ["m6", "m6", "minor six", "add6", "minor six", 1, [0, 3, 7, 9], ["R", F + "3", "5", "6"]],
  ["7sus4", "7sus4", "seven suspended four", "7sus4", "seven suspended four", 0, [0, 5, 7, 10], ["R", "4", "5", F + "7"]],
  ["7" + S + "5", "7" + S + "5", "seven sharp five", "+7", "augmented seven", 0, [0, 4, 8, 10], ["R", "3", S + "5", F + "7"]],
  ["7" + F + "5", "7" + F + "5", "seven flat five", "7" + F + "5", "seven flat five", 0, [0, 4, 6, 10], ["R", "3", F + "5", F + "7"]],
  ["maj7" + S + "5", "M7" + S + "5", "major seven sharp five", "+maj7", "augmented major seven", 0, [0, 4, 8, 11], ["R", "3", S + "5", "7"]],
  ["add9", "add9", "add nine", "add9", "add nine", 0, [0, 2, 4, 7], ["R", "9", "3", "5"]],
  ["m(add9)", "madd9", "minor add nine", "add9", "minor add nine", 1, [0, 2, 3, 7], ["R", "9", F + "3", "5"]],
  ["9", "9", "nine", "9", "nine", 0, [0, 2, 4, 7, 10], ["R", "9", "3", "5", F + "7"]],
  ["maj9", "M9", "major nine", "maj9", "major nine", 0, [0, 2, 4, 7, 11], ["R", "9", "3", "5", "7"]],
  ["m9", "m9", "minor nine", "9", "minor nine", 1, [0, 2, 3, 7, 10], ["R", "9", F + "3", "5", F + "7"]],
  ["7" + F + "9", "7" + F + "9", "seven flat nine", "7" + F + "9", "seven flat nine", 0, [0, 1, 4, 7, 10], ["R", F + "9", "3", "5", F + "7"]],
  ["7" + S + "9", "7" + S + "9", "seven sharp nine", "7" + S + "9", "seven sharp nine", 0, [0, 3, 4, 7, 10], ["R", S + "9", "3", "5", F + "7"]],
  ["6/9", "6/9", "six nine", "6/9", "six nine", 0, [0, 2, 4, 7, 9], ["R", "9", "3", "5", "6"]],
  ["maj7" + S + "11", "M7" + S + "11", "major seven sharp eleven", "maj7" + S + "11", "major seven sharp eleven", 0, [0, 4, 6, 7, 11], ["R", "3", S + "11", "5", "7"]],
  ["7" + S + "11", "7" + S + "11", "seven sharp eleven", "7" + S + "11", "seven sharp eleven", 0, [0, 4, 6, 7, 10], ["R", "3", S + "11", "5", F + "7"]],
  ["11", "11", "eleven", "11", "eleven", 0, [0, 2, 5, 7, 10], ["R", "9", "11", "5", F + "7"]],
  ["m11", "m11", "minor eleven", "11", "minor eleven", 1, [0, 2, 3, 5, 7, 10], ["R", "9", F + "3", "11", "5", F + "7"]],
  ["7" + F + "13", "7" + F + "13", "seven flat thirteen", "7" + F + "13", "seven flat thirteen", 0, [0, 4, 7, 8, 10], ["R", "3", "5", F + "13", F + "7"]],
  ["13", "13", "thirteen", "13", "thirteen", 0, [0, 2, 4, 7, 9, 10], ["R", "9", "3", "5", "13", F + "7"]],
  ["maj13", "M13", "major thirteen", "maj13", "major thirteen", 0, [0, 2, 4, 7, 9, 11], ["R", "9", "3", "5", "13", "7"]],
];
const LET = "CDEFGAB", NAT = [0, 2, 4, 5, 7, 9, 11];
const GEN = ["R", F + "2", "2", F + "3", "3", "4", F + "5", "5", S + "5", "6", F + "7", "7"];
const NUM = ["", "I", "II", "III", "IV", "V", "VI", "VII"], NUMW = ["", "one", "two", "three", "four", "five", "six", "seven"];
const UP = ["DO", "DI", "RE", "RI", "MI", "FA", "FI", "SOL", "SI", "LA", "LI", "TI"], DN = ["DO", "RA", "RE", "ME", "MI", "FA", "SE", "SOL", "LE", "LA", "TE", "TI"];
// the intervals' names, by semitones over the root (the ladder and the Info box)
export const IVNAME = { "R": "ROOT", [F + "2"]: "MINOR SECOND", "2": "MAJOR SECOND", [F + "3"]: "MINOR THIRD", "3": "MAJOR THIRD", "4": "PERFECT FOURTH",
  [F + "5"]: "FLAT FIFTH", "5": "PERFECT FIFTH", [S + "5"]: "SHARP FIFTH", "6": "MAJOR SIXTH", [F + F + "7"]: "DIMINISHED SEVENTH", [F + "7"]: "MINOR SEVENTH", "7": "MAJOR SEVENTH",
  [F + "9"]: "FLAT NINTH", "9": "NINTH", [S + "9"]: "SHARP NINTH", "11": "ELEVENTH", [S + "11"]: "SHARP ELEVENTH", [F + "13"]: "FLAT THIRTEENTH", "13": "THIRTEENTH" };

const dnum = (d) => d === "R" ? 1 : parseInt(d.replace(/[♭♯]/g, ""), 10);
function keyFlats(root, iv) {
  const maj = ((root + (iv.includes(3) && !iv.includes(4) ? 3 : 0)) % 12 + 12) % 12;
  return [5, 10, 3, 8, 1, 6, 0].includes(maj);
}
function spellPc(pc, flats) {
  const n = NAT.indexOf(pc);
  if (n >= 0) return [n, 0];
  return flats && pc !== 6 ? [NAT.indexOf((pc + 1) % 12), -1] : [NAT.indexOf((pc + 11) % 12), 1];
}
const noteOf = (l, a) => LET[l] + (a === -1 ? F : a === -2 ? F + F : a === 1 ? S : a === 2 ? S + S : "");
const sayOf = (l, a) => LET[l] + (a === -1 ? " flat" : a === 1 ? " sharp" : a === -2 ? " double flat" : a === 2 ? " double sharp" : "");
function syll(l, pc, tl, tpc) {
  const step = ((l - tl) % 7 + 7) % 7, semi = ((pc - tpc) % 12 + 12) % 12, nat = NAT[step];
  if (semi === nat) return DN[semi];
  return ((semi - nat + 12) % 12) < 6 ? UP[semi] : DN[semi];
}
// mask: pitch classes (12 bits); bass 0..11; the key: its root and its scale's semitones; fixedDo: C is DO
export function hsName(mask, bass, keyRoot, scaleIv, fixedDo) {
  mask &= 0xfff; bass = ((bass % 12) + 12) % 12;
  const pcs = [];
  for (let i = 0; i < 12; i++) if (mask >> ((bass + i) % 12) & 1) pcs.push((bass + i) % 12);
  const c = { ok: false, root: bass, bass, tmpl: -1, n: 0, out: false, pc: [], deg: [], note: [], solf: [], name: "", shortn: "", roman: "", words: "", rwords: "" };
  if (!pcs.length) return c;
  c.ok = true;
  let best = -1, bscore = 1 << 30;
  for (const root of pcs) {
    let rel = 0;
    for (const p of pcs) rel |= 1 << ((p - root + 12) % 12);
    T.forEach((t, ti) => {
      let tm = 0, omit = false;
      for (const s of t[6]) tm |= 1 << s;
      if (rel !== tm) { if (t[6].length >= 4 && (tm & 1 << 7) && rel === (tm & ~(1 << 7))) omit = true; else return; }
      const sc = ti * 2 + (omit ? 3 : 0) + (root !== bass ? 10 : 0);
      if (sc < bscore) { bscore = sc; best = ti; c.root = root; }
    });
  }
  c.tmpl = best;
  const flats = keyFlats(keyRoot, scaleIv);
  const [rl, ra] = spellPc(c.root, flats);
  let [tl] = spellPc(((keyRoot % 12) + 12) % 12, flats);
  const tpc = fixedDo ? 0 : ((keyRoot % 12) + 12) % 12;
  if (fixedDo) tl = 0;
  const rn = noteOf(rl, ra), rw = sayOf(rl, ra);
  let bn = "", bl = 0, ba = 0;
  c.n = pcs.length;
  for (const pc of pcs) {
    const semi = (pc - c.root + 12) % 12;
    let d = null, l, a;
    if (best >= 0) { const k = T[best][6].indexOf(semi); if (k >= 0) d = T[best][7][k]; }
    if (d) {
      l = (rl + dnum(d) - 1) % 7;
      a = ((pc - NAT[l]) % 12 + 12) % 12; a = a > 6 ? a - 12 : a;
      if (a < -2 || a > 2) [l, a] = spellPc(pc, flats);
    } else { d = GEN[semi]; [l, a] = spellPc(pc, flats); }
    c.pc.push(pc); c.deg.push(d); c.note.push(noteOf(l, a)); c.solf.push(syll(l, pc, tl, tpc));
    if (pc === bass) { bn = noteOf(l, a); bl = l; ba = a; }
  }
  if (best < 0) {
    c.name = c.note.join(" ");
    c.shortn = pcs.length <= 2 ? c.name : "?";
    c.words = pcs.length === 1 ? rw : pcs.length + " notes from " + rw;
    c.rwords = c.words;
    return c;
  }
  const t = T[best], sl = c.root !== bass ? "/" + bn : "", slw = c.root !== bass ? " over " + sayOf(bl, ba) : "";
  c.name = rn + t[0] + sl; c.shortn = rn + t[1] + sl; c.words = rw + " " + t[2] + slw;
  // its numeral in the key: a root outside the scale is out of key
  const rel = (c.root - keyRoot % 12 + 24) % 12;
  let d = scaleIv.indexOf(rel);
  if (d >= 0 && scaleIv.length !== 7) d = NAT.indexOf(rel);
  if (d < 0) { c.roman = "out of key"; c.rwords = c.words + ", out of key"; c.out = true; return c; }
  let num = NUM[d + 1];
  if (t[5]) num = num.toLowerCase();
  let fig = "";
  if (c.root !== bass) {
    const k = t[6].indexOf((bass - c.root + 12) % 12);
    if (k >= 0) {
      const dn = dnum(t[7][k]);
      if (t[6].length === 3) fig = dn === 3 ? "6" : dn === 5 ? "6/4" : "";
      else if (t[6].length === 4 && dnum(t[7][3]) === 7) fig = dn === 3 ? "6/5" : dn === 5 ? "4/3" : dn === 7 ? "4/2" : "";
    }
  }
  c.roman = fig && t[6].length === 4 && t[3].includes("7") ? num + t[3].replace(/7/g, "") + fig : num + t[3] + fig;
  c.rwords = NUMW[d + 1] + " " + t[4];
  return c;
}
