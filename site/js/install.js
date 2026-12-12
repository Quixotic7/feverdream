// SPDX-License-Identifier: MPL-2.0
// The install page: the newest beta's file, the steps ticked off (kept in this browser), and every beta to look through.
import { betas, day, el, first, megabytes, notesURL } from "./site.js";

const $ = (id) => document.getElementById(id);

// ---- the steps: a tick is kept in this browser, so a reader who goes to the Move and comes back finds their place
const KEY = "feverdream-site-install";
let done = {};
try { done = JSON.parse(localStorage.getItem(KEY) || "{}") || {}; } catch (e) { done = {}; }
const keep = () => { try { localStorage.setItem(KEY, JSON.stringify(done)); } catch (e) { /* a browser that keeps nothing: the ticks last the visit */ } };
const items = [...document.querySelectorAll("#todo > li")];
function showTicks() {
  items.forEach((li, i) => {
    const on = !!done[li.dataset.k], b = li.querySelector(".tick");
    li.classList.toggle("done", on); b.setAttribute("aria-pressed", on ? "true" : "false"); b.setAttribute("aria-label", "Step " + (i + 1) + (on ? ": done. Press to untick" : ": press when done"));
  });
}
items.forEach((li) => li.querySelector(".tick").addEventListener("click", () => { done[li.dataset.k] = !done[li.dataset.k]; keep(); showTicks(); }));
$("todoClear").addEventListener("click", () => { done = {}; keep(); showTicks(); });
showTicks();

// ---- the betas
let list = [], at = 0;
function show(i) {
  at = Math.max(0, Math.min(list.length - 1, i));
  const b = list[at];
  [...$("betaLine").children].forEach((c, k) => { c.setAttribute("aria-selected", k === at ? "true" : "false"); c.tabIndex = k === at ? 0 : -1; });
  $("bName").textContent = "BETA " + b.n + (at === 0 ? "  THE NEWEST" : ""); $("bDay").textContent = day(b.day); $("bNum").textContent = b.n;
  const sum = b.summary && b.summary.length ? b.summary : [b.title || "No summary was written for this one."];
  $("bSummary").replaceChildren(...sum.map((s) => el("li", {}, s.charAt(0).toUpperCase() + s.slice(1))));
  const pts = (b.points || []).map(first);
  $("bMore").classList.toggle("hide", !pts.length); $("bPoints").replaceChildren(...pts.map((p) => el("li", {}, p)));
  $("bNotes").href = notesURL(b);
  $("bFile").classList.toggle("hide", !b.download); if (b.download) $("bFile").href = b.download;
  $("bNoFile").classList.toggle("hide", !!b.download);
  $("bPrev").disabled = at >= list.length - 1; $("bNext").disabled = at <= 0;
  $("bPrev").classList.toggle("hide", at >= list.length - 1); $("bNext").classList.toggle("hide", at <= 0);
}
betas().then((l) => {
  list = l;
  if (!list.length) { $("dlState").textContent = "see GitHub"; return; }
  // the newest with a file is the one to download
  const b = list.find((q) => q.download) || list[0];
  $("dlNum").textContent = b.n; $("dlDay").textContent = day(b.day); $("dlTitle").textContent = b.title || "Beta " + b.n;
  $("dlNotes").href = notesURL(b); $("dlState").textContent = b.live ? "as GitHub has it now" : "as this page was built";
  if (b.download) { $("dlFile").href = b.download; for (const a of document.querySelectorAll(".dlLink")) a.href = b.download; }
  if (b.sha) $("dlSha").href = b.sha;
  if (b.size) $("dlSize").textContent = megabytes(b.size);
  $("dlFile").textContent = "Download beta " + b.n;
  const line = $("betaLine");
  line.replaceChildren(...list.map((q, i) => {
    const c = el("button", { class: "btn c2", role: "tab", "aria-selected": "false", title: day(q.day) }, "BETA " + q.n);
    c.addEventListener("click", () => show(i));
    return c;
  }));
  line.addEventListener("keydown", (e) => {
    const d = e.key === "ArrowRight" ? 1 : e.key === "ArrowLeft" ? -1 : 0;
    if (!d) return;
    e.preventDefault(); show(at + d); line.children[at].focus();
  });
  $("bPrev").addEventListener("click", () => show(at + 1)); $("bNext").addEventListener("click", () => show(at - 1));
  // an address that names one opens on it: install.html#beta-11
  const m = /^#beta-(\d+)$/.exec(location.hash), want = m ? list.findIndex((q) => q.n === +m[1]) : -1;
  show(want >= 0 ? want : 0);
  if (want >= 0) $("history").scrollIntoView();
});
