// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// MULTI in a page whose engine is in the browser (docs/M0-AUDIT.md 101). There the engine has no files to read, so
// the page puts an instrument together for it: the instrument's text, with what it includes put in; then each recording
// the engine says the text names, found among the instrument's files and handed over as frames at the rate it was
// recorded at (the places an instrument names in a recording, where it loops and where it starts, count its own frames).

const utf8 = new TextDecoder();
export const isInstrument = (name) => /\.(sfz|dspreset)$/i.test(name) && !/\.converted\./i.test(name);
export const kindOf = (name) => (/\.dspreset$/i.test(name) ? 1 : 0);
export const labelOf = (path) => String(path || "").replace(/^.*[\/:]/, "").replace(/\.(sfz|dspreset)$/i, "").toUpperCase().replace(/[^ -~]/g, "").slice(0, 23);

// a path as an instrument writes it, made one this page can look up: from the folder `dir`, with \ as /, and . and .. followed
export function resolve(dir, rel) {
  const out = dir ? dir.split("/") : [];
  for (const part of String(rel).replace(/\\/g, "/").split("/")) {
    if (part === "" || part === ".") continue;
    if (part === "..") out.pop(); else out.push(part);
  }
  return out.join("/");
}
const dirOf = (path) => (path.includes("/") ? path.slice(0, path.lastIndexOf("/")) : "");

// An instrument's text with each #include put in where it stands (SFZ; a DecentSampler preset has none). get(path)
// gives a file's bytes or null. Eight deep at the most, and 4 MB.
export async function textOf(main, get) {
  const read = async (path, depth) => {
    const ab = await get(path);
    if (!ab) return depth ? "" : null;
    let s = utf8.decode(ab);
    if (kindOf(main) || depth >= 8) return s;
    const re = /^[ \t]*#include[ \t]+"([^"\r\n]+)"/gm, parts = [];
    let at = 0, m;
    while ((m = re.exec(s))) {
      parts.push(s.slice(at, m.index));
      parts.push(await read(resolve(dirOf(main), m[1]), depth + 1));     // an include is named from the instrument's own folder
      at = m.index + m[0].length;
    }
    parts.push(s.slice(at));
    s = parts.join("\n");
    return s.length > (4 << 20) ? s.slice(0, 4 << 20) : s;
  };
  return read(main, 0);
}

// the rate a recording was made at, read from its first bytes: a WAV, an AIFF or a FLAC. 0: not told
export function rateOf(ab) {
  const v = new DataView(ab), n = ab.byteLength, id = (o) => String.fromCharCode(v.getUint8(o), v.getUint8(o + 1), v.getUint8(o + 2), v.getUint8(o + 3));
  if (n < 44) return 0;
  if (id(0) === "RIFF" && id(8) === "WAVE") {
    for (let o = 12; o + 8 <= n;) { const k = id(o), len = v.getUint32(o + 4, true); if (k === "fmt " && o + 16 <= n) return v.getUint32(o + 12, true); o += 8 + len + (len & 1); }
  } else if (id(0) === "fLaC") return (v.getUint8(18) << 12) | (v.getUint8(19) << 4) | (v.getUint8(20) >> 4);
  else if (id(0) === "FORM") {
    for (let o = 12; o + 8 <= n;) {
      const k = id(o), len = v.getUint32(o + 4, false);
      if (k === "COMM" && o + 26 <= n) { const e = v.getUint16(o + 16, false) & 0x7FFF, hi = v.getUint32(o + 18, false); return Math.round(hi * Math.pow(2, e - 16383 - 31)); }      // an 80-bit number: its first 32 bits are enough
      o += 8 + len + (len & 1);
    }
  }
  return 0;
}

// A recording as frames at its own rate: { data (the left's frames, then the right's when ch is 2), frames, ch, rate }.
// The browser decodes it, in a context of the recording's own rate so that nothing is resampled; what the browser
// does not read (an AIFF, in most) is read by `plain`, the page's own reader, which gives one channel. null: not a sound.
export async function decode(ab, plain, most) {
  const rate = rateOf(ab);
  let buf = null;
  try {
    const C = globalThis.OfflineAudioContext || globalThis.webkitOfflineAudioContext;
    buf = await new C(1, 1, rate >= 8000 && rate <= 96000 ? rate : 44100).decodeAudioData(ab.slice(0));
  } catch {}
  if (!buf) {
    const pcm = plain ? plain(ab) : null;
    if (!pcm) return null;
    const n = Math.min(pcm.length, most);
    return { data: Float32Array.from(pcm.subarray(0, n)), frames: n, ch: 1, rate: pcm.rate || 44100 };
  }
  const n = Math.min(buf.length, most), two = buf.numberOfChannels >= 2, data = new Float32Array(two ? n * 2 : n);
  data.set(buf.getChannelData(0).subarray(0, n));
  if (two) data.set(buf.getChannelData(1).subarray(0, n), n);
  return { data, frames: n, ch: two ? 2 : 1, rate: buf.sampleRate };
}
