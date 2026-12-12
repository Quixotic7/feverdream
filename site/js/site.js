// SPDX-License-Identifier: MPL-2.0
// What every page of the site shares: making elements, reading the site's data, and the betas (the list baked into
// data/history.json by tools/site_data.mjs, brought up to date from GitHub's releases as a page opens).
export const REPO = "Quixotic7/feverdream", GH = "https://github.com/" + REPO;

// an element: el("a", { href, class }, "text", child, ...). Text is always set as text, never as markup.
export function el(tag, attrs, ...kids) {
  const n = document.createElement(tag);
  for (const [k, v] of Object.entries(attrs || {})) if (v !== null && v !== undefined && v !== false) n.setAttribute(k, v === true ? "" : v);
  for (const k of kids.flat()) if (k !== null && k !== undefined && k !== false) n.append(k.nodeType ? k : document.createTextNode(String(k)));
  return n;
}
export const getJSON = (path) => fetch(path).then((r) => (r.ok ? r.json() : null)).catch(() => null);
export const slug = (s) => String(s).toLowerCase().replace(/[^a-z0-9]+/g, "-").replace(/^-|-$/g, "");
// only ASCII is in the site's two faces: what comes from outside is brought to it
export const plain = (s) => String(s || "").replace(/[\u2018\u2019]/g, "'").replace(/[\u201c\u201d]/g, '"').replace(/[\u2013\u2014]/g, "-").replace(/\u2026/g, "...").replace(/[^\x20-\x7e\n]/g, "");

// a title in parts: "A, B (c, d), E; F" is A | B (c, d) | E | F. A comma inside brackets is left alone.
export function parts(title) {
  const out = []; let cur = "", deep = 0;
  for (const ch of String(title || "")) {
    if (ch === "(") deep++; else if (ch === ")") deep = Math.max(0, deep - 1);
    if ((ch === "," || ch === ";") && !deep) { if (cur.trim()) out.push(cur.trim()); cur = ""; } else cur += ch;
  }
  if (cur.trim()) out.push(cur.trim());
  return out;
}
// a point's first sentence, for a short list
export const first = (s) => { const m = /^(.*?[.:])(\s|$)/.exec(String(s)); const t = m && m[1].length > 24 ? m[1].replace(/:$/, ".") : String(s); return t.length > 150 ? t.slice(0, 147).replace(/\s+\S*$/, "") + "..." : t; };

// a release as GitHub gives it, in history.json's shape. Its body is two lines of the workflow's own, then the tag's
// words: a first line, then its points ("- ", a point's later lines set in).
function fromRelease(r) {
  const m = /^beta-(\d+)$/.exec(r.tag_name || "");
  if (!m || r.draft) return null;
  const paras = plain(r.body).replace(/\r/g, "").split(/\n\s*\n/).map((p) => p.trim()).filter((p) => p && !/^Feverdream [\d.]+, beta/.test(p) && !/^`?feverdream-module/.test(p));
  const title = paras.length && !paras[0].startsWith("- ") ? paras.shift().replace(/\s*\n\s*/g, " ") : "", points = [];
  for (const l of paras.join("\n").split("\n")) {
    if (/^(Co-Authored-By:|docs\/)/.test(l)) continue;
    if (l.startsWith("- ")) points.push(l.slice(2).trim());
    else if (/^\s+\S/.test(l) && points.length) points[points.length - 1] += " " + l.trim();
  }
  const file = (r.assets || []).find((a) => a.name === "feverdream-module.tar.gz"), sum = (r.assets || []).find((a) => a.name === "feverdream-module.tar.gz.sha256");
  return { n: +m[1], tag: r.tag_name, day: String(r.published_at || "").slice(0, 10), title, summary: parts(title), points,
    download: file ? file.browser_download_url : "", size: file ? file.size : 0, sha: sum ? sum.browser_download_url : "", live: true };
}
// every beta, newest first: the baked list, with what GitHub knows now laid over it (a newer beta, a download's
// size). GitHub not answering leaves the baked list, which is whole by itself.
let all = null;
export function betas() {
  if (all) return all;
  all = (async () => {
    const baked = await getJSON("data/history.json"), by = new Map();
    for (const b of (baked && baked.betas) || []) by.set(b.n, { ...b, download: b.download ? GH + "/releases/download/" + b.tag + "/feverdream-module.tar.gz" : "", sha: b.download ? GH + "/releases/download/" + b.tag + "/feverdream-module.tar.gz.sha256" : "" });
    try {
      const r = await fetch("https://api.github.com/repos/" + REPO + "/releases?per_page=100", { headers: { Accept: "application/vnd.github+json" } });
      if (r.ok) for (const q of await r.json()) {
        const b = fromRelease(q);
        if (!b) continue;
        const old = by.get(b.n);
        // the baked words are kept where there are any (they were looked over); GitHub's fill the rest
        by.set(b.n, old ? { ...old, download: b.download || old.download, sha: b.sha || old.sha, size: b.size, live: true } : b);
      }
    } catch (e) { /* offline, or GitHub's limit for the hour reached: the baked list stands */ }
    return [...by.values()].sort((a, b) => b.n - a.n);
  })();
  return all;
}
// the newest beta there is a file for
export const newest = () => betas().then((l) => l.find((b) => b.download) || l[0] || null);
export const notesURL = (b) => GH + "/releases/tag/" + b.tag;
export const megabytes = (n) => (n ? Math.round(n / 1048576) + " MB" : "");
const MONTHS = ["JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"];
export const day = (s) => { const m = /^(\d{4})-(\d\d)-(\d\d)/.exec(s || ""); return m ? +m[3] + " " + MONTHS[+m[2] - 1] + " " + m[1] : ""; };
