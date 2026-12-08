// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
/* The Feverdream design site. Data comes from data.js (python3 design/tools/site.py); this file only draws it. */
(function () {
  'use strict';
  const FD = window.FD;
  const $ = (id) => document.getElementById(id);
  const el = (t, a, ...kids) => {
    const e = document.createElement(t);
    for (const k in a || {}) {
      const v = a[k];
      if (v === null || v === undefined) continue;
      if (k === 'class') e.className = v;
      else if (k === 'html') e.innerHTML = v;
      else if (k.startsWith('on')) e.addEventListener(k.slice(2), v);
      else e.setAttribute(k, v);
    }
    for (const c of kids.flat()) if (c !== null && c !== undefined) e.append(c);
    return e;
  };
  const esc = (s) => String(s).replace(/[&<>"]/g, (c) => ({ '&': '&amp;', '<': '&lt;', '>': '&gt;', '"': '&quot;' }[c]));
  const TAGT = { M: 'Identical to Move', 'M+': 'A Move gesture carried further', New: 'New in Feverdream' };
  const tags = (s) => esc(s).replace(/\[(M\+|M|New)([^\]]*)\]/g, (m, a, b) =>
    `<span class="tag ${a === 'New' ? 'new' : a === 'M+' ? 'plus' : ''}" title="${TAGT[a]}">${a}</span>` +
    (b.replace(/^[;,:\s]+/, '') ? ` <span class="mute">${b.replace(/^[;,:\s]+/, '')}</span>` : ''));
  const md = (s) => (window.marked ? window.marked.parseInline(s) : esc(s));
  const RM = window.matchMedia('(prefers-reduced-motion: reduce)').matches;
  const clamp = (v, a, b) => Math.max(a, Math.min(b, v));

  /* ------------------------------------------------------------ the one-bit screen */
  const cache = new Map();
  function bits(b64) {
    let p = cache.get(b64);
    if (!p) {
      const s = atob(b64);
      p = new Uint8Array(8192);
      for (let i = 0; i < 8192; i++) p[i] = (s.charCodeAt(i >> 3) >> (7 - (i & 7))) & 1;
      cache.set(b64, p);
    }
    return p;
  }
  function paint(cv, p) {
    const c = cv.getContext('2d');
    const im = c.createImageData(128, 64);
    const d = im.data;
    for (let i = 0; i < 8192; i++) {
      const o = i * 4;
      if (p[i]) { d[o] = 234; d[o + 1] = 246; d[o + 2] = 255; } else { d[o] = 6; d[o + 1] = 8; d[o + 2] = 10; }
      d[o + 3] = 255;
    }
    c.putImageData(im, 0, 0);
  }
  const players = [];
  function bind(cv, key) {
    const s = FD.screens[key];
    const fr = s.frames.map(bits);
    let rest = 0;
    s.ms.forEach((m, i) => { if (m > s.ms[rest]) rest = i; });
    paint(cv, fr[rest]);
    cv.setAttribute('aria-label', s.name);
    const at = players.findIndex((p) => p.cv === cv);
    if (at >= 0) players.splice(at, 1);
    if (fr.length > 1 && !RM) players.push({ cv, fr, ms: s.ms, i: rest, t: 0 });
  }
  function oled(key, cls) {
    const cv = el('canvas', { class: cls === undefined ? 'oled' : cls, width: 128, height: 64, role: 'img' });
    bind(cv, key);
    return cv;
  }
  const shot = (key) => {
    const s = FD.screens[key];
    return el('div', { class: 'sec', style: 'gap:8px' }, oled(key), el('h3', {}, s.name), el('p', { class: 'mute', style: 'font-size:13.5px' }, s.desc));
  };

  /* ------------------------------------------------------------ views */
  const VIEWS = ['map', 'move', 'chain', 'screens', 'grammar', 'steps', 'build', 'decisions', 'spec'];
  let specDone = false;
  function route() {
    let h = location.hash.slice(1);
    if (!VIEWS.includes(h)) h = 'map';
    VIEWS.forEach((v) => { $('v-' + v).hidden = v !== h; });
    document.querySelectorAll('#nav a').forEach((a) => {
      if (a.getAttribute('href') === '#' + h) { a.setAttribute('aria-current', 'page'); a.scrollIntoView({ block: 'nearest', inline: 'nearest' }); } else a.removeAttribute('aria-current');
    });
    if (h === 'spec' && !specDone) renderSpec('design');
    window.scrollTo(0, 0);
  }
  function go(v) { if (location.hash !== '#' + v) location.hash = v; route(); }
  window.addEventListener('hashchange', route);
  document.querySelectorAll('#nav a, .brand').forEach((a) => a.addEventListener('click', (e) => { e.preventDefault(); go(a.getAttribute('href').slice(1)); }));

  /* ------------------------------------------------------------ map */
  $('draft').textContent = FD.draft + ' · proposal for review';
  const N = (key, title, how, to) => ({ key, title, how, to });
  const E = (text, both) => ({ edge: text, both });
  function flow(id, items) {
    $(id).append(...items.map((it) => it.edge !== undefined
      ? el('div', { class: 'edge' + (it.both ? ' both' : '') }, it.edge)
      : el('button', { class: 'node', type: 'button', onclick: () => { if (it.to[0] === 'move') setLayout(it.to[1]); go(it.to[0]); } },
        oled(it.key), el('b', {}, it.title), el('span', {}, it.how))));
  }
  flow('flow-modes', [
    N('projects', 'Projects', '32 projects on the pads', ['screens']), E('Shift + Step 1 · Back', 1),
    N('note-device-view', 'Note Mode', 'play, sequence and edit one track', ['move', 0]), E('Note/Session, quick click', 1),
    N('session', 'Session Mode', 'columns are tracks, rows are scenes', ['move', 4])]);
  flow('flow-wheel', [
    N('note-device-view', 'The chain', 'home: the macros; the belt on a turn', ['chain']), E('press: in · Back: out', 1),
    N('device-main', 'Main page', "where a device opens: its own world, eight key parameters", ['chain']), E('wheel turn', 1),
    N('param-page', 'Plain pages', 'eight pictograms a page: OSC A, FILTER…', ['chain']), E('touch an encoder'),
    N('param-touch', 'Touch view', 'name and value take the screen', ['screens']), E('wheel left of the main page, press'),
    N('preset-sheet', 'The name', 'Load, Save, Save As, Init, Revert', ['chain'])]);
  flow('flow-held', [
    N('step-held', 'A step held', 'the controls edit that step only', ['move', 1]),
    N('shift-map', 'Shift', 'Shift, or Note/Session held', ['move', 2]),
    N('hint-copy', 'A modifier held', 'Copy, Delete, Mute: a hint card', ['steps']),
    N('loop-pages', 'Loop Mode', 'Loop: the steps are pages', ['move', 3]),
    N('sampling', 'Sampling Mode', 'Sampling: pads take samples', ['move', 5]),
    N('map-row', 'The map row', 'track button again, inside a device', ['move', 9]),
    N('view-scope8', 'Views', 'track button again, at the chain', ['screens']),
    N('belt-pick', 'A picker belt', 'Shift + Step 8: pad layouts', ['chain']),
    N('chords', 'Chords layout', 'chord types, chord pads, roots', ['move', 7]),
    N('toast', 'A message', 'what just happened, for a second', ['screens'])]);

  const bar = (w, h, c) => el('i', { style: `width:${w}px;height:${h}px${c ? ';background:' + c : ''}` });
  const rung = (title, pic, text) => el('div', { class: 'panel rung' }, el('div', { class: 'pic' }, pic), el('h3', {}, title), el('p', {}, text));
  $('ladder').append(
    rung('Project', [...FD.track.map((c) => bar(12, 50, c)), bar(12, 34), bar(12, 34), bar(12, 50)],
      'Eight tracks in two banks, Send A, Send B and Master. Sixteen scenes across them.'),
    rung('Track', [26, 26, 18, 18, 14, 14, 34, 16, 16, 20].map((w, i) => bar(w, i === 6 ? 46 : 30, i === 6 ? FD.track[2] : null)),
      'A chain of devices with macros over it, and sixteen clips, four on the pads at a time.'),
    rung('Clip', Array.from({ length: 16 }, (_, i) => bar(16, 24, i < 4 ? FD.track[2] : null)),
      'Up to sixteen pages, any length from 1 to 256 steps, and its own speed: 1/16X, a bar a step, to 2X, a 32nd note a step.'),
    rung('Page', Array.from({ length: 16 }, (_, i) => bar(8, [0, 4, 8, 10, 14].includes(i) ? 40 : 14, [0, 4, 8, 10, 14].includes(i) ? '#f4f6f8' : null)),
      'Sixteen steps on the step buttons. Left and Right turn the pages.'),
    rung('Step', [bar(60, 12, '#f4f6f8'), bar(40, 12, FD.track[2]), bar(26, 12, '#ff9000')],
      'Notes, parameter locks on any device in the chain, and its TRIG values: chance, condition, ratchet, micro timing, function.'));

  /* ------------------------------------------------------------ the Move */
  const SVG = 'http://www.w3.org/2000/svg';
  const sv = (t, a) => { const e = document.createElementNS(SVG, t); for (const k in a) e.setAttribute(k, a[k]); return e; };
  const CT = [];
  const circ = (id, name, cx, cy, r, label, kind) => CT.push({ id, name, c: [cx, cy, r], label, kind: kind || 'button' });
  for (let i = 0; i < 8; i++) circ('knob-' + (i + 1), 'Encoder ' + (i + 1), 227 + i * 85.2, 46, 19, String(i + 1), 'knob');
  for (let i = 0; i < 8; i++) circ('knobled-' + (i + 1), 'Encoder ' + (i + 1) + ' light', 227 + i * 85.2, 84, 5, '', 'led');
  circ('volume', 'Volume', 961, 53, 23, 'VOL', 'knob');
  circ('wheel', 'Jog wheel', 75, 172, 42, 'WHEEL', 'knob');
  circ('back', 'Back', 45, 269, 21, 'BACK');
  circ('menu', 'Note / Session', 104, 269, 21, 'NOTE');
  for (let i = 0; i < 4; i++) CT.push({ id: 'track-' + (i + 1), name: 'Track button ' + (i + 1), r: [134, 140 + i * 64.6 - 25, 24, 50, 12], kind: 'track' });
  for (let r = 0; r < 4; r++) for (let c = 0; c < 8; c++) CT.push({ id: `pad-${r + 1}-${c + 1}`, name: `Pad, row ${r + 1}, column ${c + 1}`, r: [191 + c * 85.3, 114 + r * 64.9, 72, 52, 3], kind: 'pad' });
  [['capture', 'Capture', 903, 139, 'CAPT'], ['sample', 'Sampling', 961, 139, 'SAMP'], ['loop', 'Loop', 903, 204, 'LOOP'], ['mute', 'Mute', 961, 204, 'MUTE'],
    ['delete', 'Delete', 903, 269, 'DEL'], ['copy', 'Copy', 961, 269, 'COPY'], ['undo', 'Undo', 903, 334, 'UNDO'], ['shift', 'Shift', 961, 334, 'SHIFT']]
    .forEach(([id, n, x, y, l]) => circ(id, n, x, y, 21, l));
  circ('play', 'Play', 48, 411, 22, '▶'); circ('record', 'Record', 104, 411, 22, '●');
  for (let i = 0; i < 16; i++) circ('step-' + (i + 1), 'Step ' + (i + 1), 206 + i * 42.67, 411, 15, String(i + 1), 'step');
  for (let i = 0; i < 16; i++) circ('stepicon-' + (i + 1), 'Icon under step ' + (i + 1), 206 + i * 42.67, 448, 9, FD.shift[i], 'icon');
  circ('left', 'Left', 895, 411, 15, '‹'); circ('right', 'Right', 970, 411, 15, '›');
  circ('up', 'Plus (octave up)', 933, 391, 15, '+'); circ('down', 'Minus (octave down)', 933, 431, 15, '−');
  CT.push({ id: 'power', name: 'Power (rear)', r: [760, -16, 34, 12, 4], kind: 'button' });

  let cur = 0, pinned = null;
  const parts = {};
  const lum = (hex) => { const n = parseInt(hex.slice(1), 16); return (0.3 * (n >> 16) + 0.59 * ((n >> 8) & 255) + 0.11 * (n & 255)) / 255; };
  function ledFill(v, kind) {
    if (typeof v === 'string') return v;
    if (typeof v === 'number' && v > 0) { const a = v > 1 ? v / 127 : v; const g = Math.round(46 + 200 * a); return `rgb(${g},${g},${g})`; }
    return kind === 'led' ? '#15171a' : '#2a2d32';
  }
  const brightOf = (v) => (typeof v === 'string' ? lum(v) : typeof v === 'number' ? (v > 1 ? v / 127 : v) : 0);
  let moveCanvas;
  (function buildMove() {
    const svg = sv('svg', { viewBox: '0 -20 1008 494', role: 'group', 'aria-label': 'Ableton Move top panel' });
    svg.append(sv('rect', { x: 1, y: 1, width: 1006, height: 468, rx: 20, style: 'fill:var(--dev);stroke:var(--dev-edge)', 'stroke-width': 2 }));
    svg.append(sv('rect', { x: 22, y: 27, width: 112, height: 58, rx: 2, style: 'fill:var(--oled);stroke:var(--dev-edge)' }));
    for (const c of CT) {
      const g = sv('g', { class: 'ctl', tabindex: 0, role: 'button', 'aria-label': c.name });
      const shape = c.c ? sv('circle', { cx: c.c[0], cy: c.c[1], r: c.c[2] }) : sv('rect', { x: c.r[0], y: c.r[1], width: c.r[2], height: c.r[3], rx: c.r[4] });
      shape.setAttribute('class', 'ring');
      shape.setAttribute('stroke', c.kind === 'icon' ? 'none' : '#3a3e44');
      shape.setAttribute('stroke-width', 1.2);
      g.append(shape);
      let text = null;
      if (c.label) {
        const big = c.label.length === 1;
        text = sv('text', { x: c.c[0], y: c.c[1] + (c.kind === 'icon' ? 2.5 : big ? 4.5 : 3), 'text-anchor': 'middle', 'font-size': c.kind === 'icon' ? 7 : big ? 13 : c.kind === 'step' ? 10 : 8.5,
          'font-family': 'IBM Plex Mono, ui-monospace, monospace', 'font-weight': 500, 'pointer-events': 'none' });
        text.textContent = c.label;
        g.append(text);
      }
      if (c.kind === 'knob' && c.id !== 'wheel') g.append(sv('line', { x1: c.c[0], y1: c.c[1] - c.c[2] + 3, x2: c.c[0], y2: c.c[1] - c.c[2] + 9, stroke: '#7b828a', 'stroke-width': 2, 'pointer-events': 'none' }));
      parts[c.id] = { shape, text, kind: c.kind };
      g.addEventListener('mouseenter', () => showInfo(c.id));
      g.addEventListener('mouseleave', () => showInfo(pinned));
      g.addEventListener('focus', () => showInfo(c.id));
      const pick = () => { pinned = pinned === c.id ? null : c.id; markSel(); showInfo(c.id); };
      g.addEventListener('click', pick);
      g.addEventListener('keydown', (e) => { if (e.key === 'Enter' || e.key === ' ') { e.preventDefault(); pick(); } });
      svg.append(g);
    }
    moveCanvas = el('canvas', { width: 128, height: 64, role: 'img' });
    $('surface').append(svg, moveCanvas);
    const short = ['Note Mode', 'Step held', 'Shift held', 'Loop Mode', 'Session Mode', 'Sampling', 'Keyboard layout', 'Chords layout', 'Progression layout', 'Map row'];
    $('states').append(...FD.layouts.map((L, i) => el('button', { class: 'btn', type: 'button', 'aria-pressed': 'false', onclick: () => setLayout(i) }, short[i] || L.name)));
    const LEG = [['#ffffff', 'selected, or a step with notes'], [FD.track[0], 'track colour: it exists'], ['#4a4a4a', 'available, empty'], ['#00e050', 'playing'],
      ['#ff2020', 'recording, automation'], ['#ff40a0', 'sampling'], ['#2060ff', 'solo'], ['#ff9000', "a held modifier's targets"]];
    $('legend').append(...LEG.map(([c, t]) => el('span', {}, el('i', { style: 'background:' + c }), t)));
  })();
  function markSel() { document.querySelectorAll('.ctl').forEach((g, i) => g.classList.toggle('sel', CT[i].id === pinned)); }
  function setLayout(i) {
    cur = i;
    const L = FD.layouts[i];
    for (const c of CT) {
      const p = parts[c.id];
      const v = (L.controls[c.id] || [null])[0];
      if (p.kind === 'icon') { p.shape.setAttribute('fill', 'transparent'); p.text.setAttribute('fill', brightOf(v) > 0 ? '#ffffff' : '#555b63'); continue; }
      const lit = p.kind === 'knob' ? '#24272b' : ledFill(v, p.kind);
      p.shape.setAttribute('fill', lit);
      if (p.text) p.text.setAttribute('fill', p.kind !== 'knob' && brightOf(v) > 0.5 ? '#14181d' : '#9aa1a9');
    }
    bind(moveCanvas, L.screen);
    bind($('move-big'), L.screen);
    document.querySelectorAll('#states .btn').forEach((b, k) => b.setAttribute('aria-pressed', k === i ? 'true' : 'false'));
    showInfo(pinned);
  }
  const FIELDS = [['function', 'What it is here'], ['click', 'Quick click'], ['doubleClick', 'Double click'], ['hold', 'Hold'], ['turn', 'Turn'],
    ['shiftTurn', 'Shift + turn'], ['touch', 'Touch'], ['shift', 'With Shift'], ['description', 'Also']];
  function showInfo(id) {
    const L = FD.layouts[cur], box = $('info');
    box.textContent = '';
    if (!id) {
      box.append(el('span', { class: 'lab' }, 'State'), el('h2', {}, L.name), el('p', { html: tags(L.desc) }),
        el('p', { class: 'mute', style: 'font-size:13px' }, 'Point at a control to read it. Click to keep it while you change state.'));
      return;
    }
    const c = CT.find((x) => x.id === id);
    const m = FD.metas[(L.controls[id] || [])[1]] || {};
    box.append(el('span', { class: 'lab' }, c.name + ' · ' + L.name), el('h2', {}, m.label || c.name));
    const dl = el('dl');
    for (const [k, label] of FIELDS) if (m[k]) dl.append(el('div', {}, el('dt', {}, label), el('dd', { html: tags(m[k]) })));
    if (!dl.children.length) dl.append(el('div', {}, el('dd', { class: 'mute' }, 'Nothing is written for this control in this state.')));
    box.append(dl);
  }

  /* ------------------------------------------------------------ drawing for the simulator */
  class Scr {
    constructor() { this.p = new Uint8Array(8192); }
    set(x, y, v = 1) { x = Math.round(x); y = Math.round(y); if (x >= 0 && x < 128 && y >= 0 && y < 64) this.p[y * 128 + x] = v; }
    fill(x, y, w, h, v = 1) { for (let j = 0; j < h; j++) for (let i = 0; i < w; i++) this.set(x + i, y + j, v); }
    hl(x, y, w, v = 1) { this.fill(x, y, w, 1, v); }
    vl(x, y, h, v = 1) { this.fill(x, y, 1, h, v); }
    rect(x, y, w, h, v = 1) { this.hl(x, y, w, v); this.hl(x, y + h - 1, w, v); this.vl(x, y, h, v); this.vl(x + w - 1, y, h, v); }
    inv(x, y, w, h) { for (let j = y; j < y + h; j++) for (let i = x; i < x + w; i++) if (i >= 0 && i < 128 && j >= 0 && j < 64) this.p[j * 128 + i] ^= 1; }
    line(x0, y0, x1, y1) { const n = Math.max(Math.abs(x1 - x0), Math.abs(y1 - y0)) || 1; for (let i = 0; i <= n; i++) this.set(x0 + (x1 - x0) * i / n, y0 + (y1 - y0) * i / n); }
    poly(pts) { for (let i = 1; i < pts.length; i++) this.line(pts[i - 1][0], pts[i - 1][1], pts[i][0], pts[i][1]); }
    t(x, y, s, k = 1, v = 1) {
      for (const ch of s) {
        const g = FD.font[ch.charCodeAt(0) - 32] || FD.font[0];
        for (let c = 0; c < 5; c++) for (let r = 0; r < 8; r++) if (g[c] & (1 << r)) this.fill(x + c * k, y + r * k, k, k, v);
        x += 6 * k;
      }
      return x;
    }
    tc(xc, y, s, k = 1, v = 1) { return this.t(Math.round(xc - (s.length * 6 - 1) * k / 2), y, s, k, v); }
  }
  const ICON = {
    rack: (s, x, y) => { s.rect(x + 3, y + 2, 12, 14); s.rect(x + 6, y + 2, 6, 5); s.hl(x + 5, y + 10, 8); s.hl(x + 5, y + 12, 8); },
    macro: (s, x, y) => { for (let r = 0; r < 2; r++) for (let c = 0; c < 3; c++) { s.rect(x + 1 + c * 6, y + 3 + r * 8, 5, 5); s.set(x + 3 + c * 6, y + 4 + r * 8); } },
    pads: (s, x, y) => { for (let r = 0; r < 3; r++) for (let c = 0; c < 3; c++) ((r === 2 && c === 0) || (r === 1 && c === 2) ? s.fill(x + 2 + c * 5, y + 2 + r * 5, 4, 4) : s.rect(x + 2 + c * 5, y + 2 + r * 5, 4, 4)); },
    seq: (s, x, y) => { for (let r = 0; r < 2; r++) for (let c = 0; c < 4; c++) ((r + c) % 2 === 0 || (r === 1 && c === 2) ? s.fill(x + 1 + c * 4, y + 4 + r * 6, 3, 4) : s.rect(x + 1 + c * 4, y + 4 + r * 6, 3, 4)); },
    chord: (s, x, y) => { s.vl(x + 3, y + 3, 11); for (let i = 0; i < 3; i++) s.fill(x + 5, y + 3 + i * 4, 9 - i * 2, 3); },
    arp: (s, x, y) => { for (let i = 0; i < 4; i++) s.fill(x + 2 + i * 3, y + 12 - i * 3, 3, 3); },
    plus: (s, x, y) => { s.hl(x + 4, y + 8, 9); s.vl(x + 8, y + 4, 9); },
    synth: (s, x, y) => { s.poly([[x + 1, y + 13], [x + 7, y + 4], [x + 7, y + 13], [x + 13, y + 4], [x + 13, y + 13], [x + 16, y + 9]]); for (let i = 1; i < 17; i += 2) s.set(x + i, y + 15); },
    filter: (s, x, y) => { s.poly([[x + 1, y + 7], [x + 8, y + 7], [x + 10, y + 4], [x + 12, y + 7], [x + 16, y + 14]]); for (let i = 1; i < 17; i += 2) s.set(x + i, y + 15); },
    delay: (s, x, y) => { [12, 8, 5, 3].forEach((h, i) => s.fill(x + 2 + i * 4, y + 15 - h, 2, h)); },
    mix: (s, x, y) => { [9, 4, 11].forEach((k, i) => { const cx = x + 3 + i * 6; s.vl(cx, y + 2, 14); s.fill(cx - 2, y + k, 5, 3); }); },
  };
  function strip(s, n, curI, y, front, boxes) {
    if (boxes) {                       // the marks of a belt: a small box a kind, the current one filled
      const seg = Math.floor((128 - (n - 1) * 3) / n);
      for (let i = 0; i < n; i++) { const x = i * (seg + 3); if (i === curI) s.fill(x, y - 1, seg, 4); else s.rect(x, y - 1, seg, 4); }
      return;
    }
    const x0 = front ? 8 : 0;
    if (front) { if (curI < 0) s.fill(0, y - 1, 4, 3); else s.hl(1, y, 2); }
    const seg = Math.floor((128 - x0 - (n - 1) * 2) / n);
    for (let i = 0; i < n; i++) { const x = x0 + i * (seg + 2); s.hl(x, y, seg); if (i === curI) { s.hl(x, y - 1, seg); s.hl(x, y + 1, seg); } }
  }
  function listScreen(s, items, i) {
    if (items[i - 1]) s.t(4, 3, items[i - 1]);
    s.t(4, 17, items[i], 2); s.inv(0, 15, 122, 18);
    if (items[i + 1]) s.t(4, 38, items[i + 1]);
    s.vl(125, 2, 44); s.fill(124, 2 + Math.round(i * 36 / Math.max(1, items.length - 1)), 3, 8);
    strip(s, items.length, i, 58);
  }

  /* ------------------------------------------------------------ the chain simulator */
  const prm = (...n) => n.map((x, i) => (x ? { n: x, v: ((i * 37 + x.length * 13) % 80 + 10) / 100 } : null));
  const TRIG = ['MICRO', 'RATCH', 'CHANCE', 'COND', 'FUNC', 'AMOUNT', 'LENGTH', 'SLIDE'];
  const OSC = ['WAVE', 'SHAPE', 'OCTAVE', 'SEMI', 'FINE', 'UNISON', 'DETUNE', 'LEVEL'];
  const chain = [
    { zone: 'RACK', name: 'GLASS', full: 'Glass Keys', kind: 'the rack', ic: 'rack', rack: 1 },
    { zone: 'MACROS', name: 'MACROS', full: 'Macros', kind: 'macros', ic: 'macro', nofront: 1, pages: [{ name: 'BANK A', p: prm('BRIGHT', 'MOVE', 'SPACE', 'DIRT', 'ATTACK', 'TAIL', 'WIDTH', 'LEVEL') }, { name: 'BANK B', p: prm('WOBBLE', 'GRIT', 0, 0, 0, 0, 0, 0) }] },
    { zone: 'NOTES IN', name: 'PADS', full: 'Pads', kind: 'pad layout', ic: 'pads', preset: 'CHORDS', pages: [{ name: 'PADS', main: 1, p: prm('VOICING', 'PERFORM', 'AMOUNT', 'ROOTS', 'STYLE', 'BANK', 0, 0) }] },
    { zone: 'NOTES IN', name: 'SEQ', full: 'Sequencer', kind: 'sequencer', ic: 'seq', preset: 'STEP', pages: [{ name: 'ROLL', main: 1, p: prm(...TRIG) }, { name: 'TRIG', p: prm(...TRIG) }, { name: 'MORE', p: prm('VELOCITY', 'V RAMP', 0, 0, 0, 0, 0, 0) }, { name: 'CLIP', p: prm('RATE', 'FEEL', 'LENGTH', 'DIRECTION', 'SWING', 'TRANSPOSE', 0, 0) }] },
    { zone: 'MIDI FX', name: 'CHORD', full: 'Chord', kind: 'MIDI effect', ic: 'chord', preset: 'TRIADS', move: 1, pages: [{ name: 'CHORD', main: 1, p: prm('SHAPE', 'SPREAD', 'INVERT', 'STRUM', 0, 0, 0, 0) }] },
    { zone: 'MIDI FX', name: 'ARP', full: 'Arp', kind: 'MIDI effect', ic: 'arp', preset: 'UP 16', move: 1, pages: [{ name: 'ARP', main: 1, p: prm('RATE', 'GATE', 'STYLE', 'OCTAVES', 'STEPS', 'SWING', 0, 0) }] },
    { zone: 'MIDI FX', name: 'ADD', full: 'Add a MIDI effect', kind: 'empty place', ic: 'plus', plus: 1 },
    { zone: 'INSTRUMENT', name: 'DRIFT', full: 'Drift', kind: 'instrument', ic: 'synth', preset: 'DARK POLY', pages: [
      { name: 'DRIFT', main: 1, p: prm('CUTOFF', 'RESO', 'SHAPE A', 'SHAPE B', 'ATTACK', 'RELEASE', 'LFO RATE', 'LEVEL') },
      { name: 'OSC A', p: prm(...OSC) }, { name: 'OSC B', p: prm(...OSC) },
      { name: 'FILTER', p: prm('CUTOFF', 'RESO', 'TYPE', 'DRIVE', 'ENV AMT', 'KEY TRACK', 0, 'LEVEL') },
      { name: 'ENV', p: prm('ATTACK', 'DECAY', 'SUSTAIN', 'RELEASE', 0, 0, 0, 0) },
      { name: 'LFO', p: prm('RATE', 'SHAPE', 'SYNC', 'FADE', 0, 0, 0, 0) },
      { name: 'MIX', p: prm('OSC A', 'OSC B', 'NOISE', 'SUB', 0, 0, 'PAN', 'LEVEL') }] },
    { zone: 'AUDIO FX', name: 'FILTER', full: 'Filter', kind: 'audio effect', ic: 'filter', preset: 'LOW 24', move: 1, pages: [{ name: 'FILTER', main: 1, p: prm('CUTOFF', 'RESO', 'TYPE', 'DRIVE', 0, 0, 0, 0) }] },
    { zone: 'AUDIO FX', name: 'DELAY', full: 'Delay', kind: 'audio effect', ic: 'delay', preset: 'CANYON', move: 1, world: 'device-main', pages: [{ name: 'DELAY', main: 1, p: prm('TIME', 'FEEDBACK', 'FOG', 'WIDTH', 'WOW', 'DUCK', 0, 'MIX') }] },
    { zone: 'AUDIO FX', name: 'ADD', full: 'Add an audio effect', kind: 'empty place', ic: 'plus', plus: 1 },
    { zone: 'MIX', name: 'MIX', full: 'Mix', kind: 'the strip', ic: 'mix', nofront: 1, pages: [{ name: 'MIX', main: 1, p: prm('VOLUME', 'PAN', 'SEND A', 'SEND B', 'DRIVE', 'WIDTH', 'OUTPUT', 'INPUT') }] },
  ];
  const SHEET = ['LOAD', 'SAVE', 'SAVE AS', 'INIT', 'REVERT'];
  const S = { lvl: 'chain', i: 7, pg: 0, touch: -1, touchUntil: 0, shift: false, toast: null, toastUntil: 0, sheet: 0, list: 0, off: 0, flash: 0, beltUntil: 0, owner: 'chain', note: '' };
  const dev = () => chain[S.i];
  const title = (t) => t.charAt(0) + t.slice(1).toLowerCase();
  function params() {
    if (S.lvl === 'chain') return chain.find((d) => d.ic === 'macro').pages[0].p;
    if (S.lvl === 'dev' && S.pg >= 0) return dev().pages[S.pg].p;
    return [null, null, null, null, null, null, null, null];
  }
  function toast(a, b) { S.toast = [a, b || '']; S.toastUntil = performance.now() + 1100; }
  function turn(d) {
    S.note = '';
    if (S.lvl === 'chain') {
      const j = S.i + d;
      if (S.shift) {
        const a = dev(), b = chain[j];
        if (a.move && b && b.move && b.zone === a.zone) { chain[S.i] = b; chain[j] = a; S.i = j; S.off = 22 * d; S.note = `${a.full} moved inside ${title(a.zone)}.`; } else S.note = a.move ? `${a.full} stays inside ${title(a.zone)}: a device moves only in its zone.` : `${a.full} cannot be moved.`;
      } else if (j >= 0 && j < chain.length) { S.i = j; S.off = 22 * d; }
      S.beltUntil = performance.now() + 1100;                  // the belt shows only while the wheel turns, and a second after
    } else if (S.lvl === 'dev') {
      const pg = clamp(S.pg + d, dev().nofront ? 0 : -1, dev().pages.length - 1);
      if (pg !== S.pg) { S.pg = pg; if (pg >= 0) S.flash = performance.now() + 550; }
    } else if (S.lvl === 'sheet') S.sheet = clamp(S.sheet + d, 0, SHEET.length - 1);
    else if (S.lvl === 'list') S.list = clamp(S.list + d, 0, dev().pages.length - 1);
    S.touch = -1;
    syncSim();
  }
  function press() {
    S.note = '';
    const d = dev();
    if (S.lvl === 'chain') {
      if (d.plus) { toast('ADD', 'PICK A KIND'); S.note = 'A belt of the kinds of device that fit this place opens.'; } else if (d.rack) { S.lvl = 'sheet'; S.owner = 'chain'; S.sheet = 0; } else { S.lvl = 'dev'; S.pg = d.last === undefined ? 0 : d.last; S.flash = performance.now() + 550; }
    } else if (S.lvl === 'dev') {
      if (S.pg < 0) { S.lvl = 'sheet'; S.owner = 'dev'; S.sheet = 0; } else { S.lvl = 'list'; S.list = S.pg; }
    } else if (S.lvl === 'sheet') { toast(SHEET[S.sheet], S.owner === 'chain' ? 'GLASS' : d.preset); S.lvl = S.owner; } else if (S.lvl === 'list') { S.pg = S.list; S.lvl = 'dev'; S.flash = performance.now() + 550; }
    S.touch = -1;
    syncSim();
  }
  function back() {
    S.note = '';
    if (S.lvl === 'sheet') S.lvl = S.owner;
    else if (S.lvl === 'list') S.lvl = 'dev';
    else if (S.lvl === 'dev') { if (S.pg >= 0) dev().last = S.pg; S.lvl = 'chain'; } else S.note = 'Already home: the chain.';
    S.touch = -1;
    syncSim();
  }
  function say() {
    const d = dev();
    if (S.note) return S.note;
    const ps = params();
    if (S.touch >= 0 && ps[S.touch]) return `${title(ps[S.touch].n)}: ${Math.round(ps[S.touch].v * 100)}`;
    if (S.lvl === 'chain') return `Track 3. ${d.full}, ${d.kind}, ${S.i + 1} of ${chain.length}.` + (S.shift ? ' Shift: turn to move it.' : d.plus ? ' Press to add a device.' : ' Press to enter. The encoders are the macros.');
    if (S.lvl === 'sheet') return `${title(SHEET[S.sheet])}, ${S.sheet + 1} of ${SHEET.length}.`;
    if (S.lvl === 'list') return `${title(d.pages[S.list].name)}, ${S.list + 1} of ${d.pages.length}. Press to go there.`;
    if (S.pg < 0) return `${d.full}, preset ${title(d.preset)}. Press to load or save.`;
    const pg = d.pages[S.pg];
    if (pg.main) return `${d.full}, main page.` + (d.world ? ' A canyon and a ball: a sketch of a world.' : ' Its world is not designed yet.');
    const named = d.pages.filter((p) => !p.main);
    return `${d.full}, ${title(pg.name)}, page ${named.indexOf(pg) + 1} of ${named.length}.`;
  }
  function syncSim() {
    const belt = $('sim-belt');
    belt.textContent = '';
    let zone = null, rowEl = null;
    chain.forEach((d, i) => {
      if (d.zone !== zone) { zone = d.zone; rowEl = el('div'); belt.append(el('div', { class: 'zone' }, el('span', { class: 'lab' }, zone), rowEl)); }
      rowEl.append(el('span', { class: 'dv' + (i === S.i ? (S.lvl === 'chain' ? ' cur' : ' in') : '') }, d.plus ? '+' : d.name));
    });
    const d = dev(), pgs = $('sim-pgs');
    pgs.textContent = '';
    const inside = S.lvl !== 'chain' && d.pages;
    $('sim-pglab').textContent = inside ? `Pages of ${d.full}` : 'Pages: enter a device to see them';
    if (inside) {
      if (!d.nofront) pgs.append(el('span', { class: 'dv' + (S.pg < 0 ? ' cur' : '') }, '■ ' + d.preset));
      d.pages.forEach((p, i) => pgs.append(el('span', { class: 'dv' + (S.pg === i ? ' cur' : '') }, p.main ? p.name + ' · main' : p.name)));
    }
    const ps = params();
    document.querySelectorAll('#sim-knobs .knob').forEach((k, i) => {
      k.classList.toggle('on', !!ps[i]); k.classList.toggle('touch', S.touch === i);
      k.setAttribute('aria-label', 'Encoder ' + (i + 1) + (ps[i] ? ': ' + ps[i].n : ': no job here'));
    });
    $('k-s').setAttribute('aria-pressed', S.shift ? 'true' : 'false');
    $('sim-say').textContent = say();
  }
  function drawSim(now) {
    const s = new Scr(), d = dev(), ps = params();
    if (S.touch >= 0 && S.touchUntil && now > S.touchUntil) { S.touch = -1; S.touchUntil = 0; syncSim(); }
    if (S.toast && now < S.toastUntil) { s.tc(64, 14, S.toast[0], 2); s.tc(64, 36, S.toast[1], 2); return s.p; }
    if (S.touch >= 0 && ps[S.touch]) {
      const p = ps[S.touch];
      s.t(2, 2, p.n, 2); s.t(2, 22, String(Math.round(p.v * 100)), 4);
      for (let i = 0; i < 8; i++) { const x = 3 + i * 16; if (i === S.touch) s.fill(x, 57, 10, 5); else s.rect(x, 57, 10, 5); }
      return s.p;
    }
    const pictos = (list, y0) => list.forEach((p, k) => {
      const x = (k % 4) * 32, y = y0 + (k >> 2) * 13;
      if (!p) { s.set(x + 10, y + 5); s.set(x + 16, y + 5); s.set(x + 22, y + 5); return; }
      const wob = p.n === 'CUTOFF' && !RM ? Math.sin(now / 420) * 0.13 : 0;
      s.hl(x + 4, y + 5, 24); s.vl(x + 4 + Math.round(p.v * 22), y + 9, 2);
      s.fill(x + 3 + Math.round(clamp(p.v + wob, 0, 1) * 22), y + 1, 3, 9);
    });
    const stepsRow = () => {
      const pat = 'n...n..%n.k.c.n.', play = Math.floor(now / 240) % 16;
      for (let i = 0; i < 16; i++) { const x = i * 8, c = pat[i]; if (c === 'n') s.fill(x + 1, 54, 5, 5); else if (c === '.') s.set(x + 3, 56); else s.rect(x + 1, 54, 5, 5); if (i === play) s.inv(x, 53, 7, 7); }
    };
    if (S.lvl === 'chain' && now >= S.beltUntil && !S.off) {
      // at rest: no belt. The marks along the top, the macros the encoders turn, the track and the device's name
      strip(s, chain.length, S.i, 1, false, true);
      pictos(ps, 6);
      s.fill(0, 34, 14, 17); s.t(2, 35, '3', 2, 0); s.t(18, 35, d.name, 2);
      stepsRow();
      return s.p;
    }
    if (S.lvl === 'chain') {
      // the belt, only while the wheel turns, on the whole screen: the chosen device at twice the size
      const off = Math.round(S.off), last = chain.length - 1;
      chain.forEach((c, j) => {
        if (j === last) return;
        const k = j - S.i;
        if (off === 0 && k === 0) {
          const tmp = new Scr(); ICON[c.ic](tmp, 0, 0);
          for (let y = 0; y < 18; y++) for (let x = 0; x < 18; x++) if (tmp.p[y * 128 + x]) s.fill(46 + 2 * x, 1 + 2 * y, 2, 2);
          s.inv(45, 0, 38, 38); return;
        }
        const x = off ? 55 + k * 22 + off : 55 + k * 22 + (k > 0 ? 10 : -10);
        if (x >= 0 && x + 17 <= 104) ICON[c.ic](s, x, 20);
      });
      s.hl(0, 38, 106);
      const ph = (((-S.i * 22 + off) % 6) + 6) % 6;
      for (let x = -6 + ph; x < 104; x += 6) if (x >= 0) s.hl(x, 40, 2);
      s.rect(106, 12, 22, 30); s.vl(106, 21, 16, 0); ICON.mix(s, 109, 18);
      if (S.i === last && off === 0) s.inv(107, 13, 20, 28);
      s.tc(64, 47, d.name, 2);
      return s.p;
    }
    if (S.lvl === 'sheet') { listScreen(s, SHEET, S.sheet); return s.p; }
    if (S.lvl === 'list') { listScreen(s, d.pages.map((p) => p.name), S.list); return s.p; }
    if (S.pg < 0) { strip(s, d.pages.length, -1, 1, true); s.t(2, 8, d.name); s.tc(64, 28, d.preset, 2); return s.p; }
    const pg = d.pages[S.pg];
    if (now < S.flash) { s.tc(64, 24, pg.name, 2); return s.p; }
    if (pg.main && d.world) { const fr = FD.screens[d.world].frames; return bits(fr[RM ? 0 : Math.floor(now / 110) % fr.length]); }
    if (pg.main) {
      for (let x = 0; x < 128; x += 3) s.set(x, 50);
      pg.p.forEach((p, k) => { if (!p) return; const x = 8 + k * 16, h = Math.round(6 + p.v * 30 + (RM ? 0 : Math.sin(now / 320 + k * 1.3) * 2)); s.vl(x, 50 - h, h); s.rect(x - 3, 50 - h - 6, 7, 7); s.set(x - 1, 50 - h - 4); s.set(x + 1, 50 - h - 4); });
    } else {
      pictos(pg.p, 6);
      s.tc(64, 36, pg.name, 2);
    }
    strip(s, d.pages.length, S.pg, 1, !d.nofront);
    return s.p;
  }
  (function buildSim() {
    const kn = $('sim-knobs');
    for (let i = 0; i < 8; i++) {
      const k = el('button', { class: 'knob', type: 'button' });
      let y0 = null;
      const touch = () => { if (params()[i]) { S.touch = i; S.touchUntil = 0; S.note = ''; syncSim(); } };
      const nudge = (dv) => { const p = params()[i]; if (p) { p.v = clamp(p.v + dv, 0, 1); syncSim(); } };
      k.addEventListener('pointerdown', (e) => { k.setPointerCapture(e.pointerId); y0 = e.clientY; touch(); });
      k.addEventListener('pointermove', (e) => { if (y0 !== null) { nudge((y0 - e.clientY) / 160); y0 = e.clientY; } });
      const up = () => { y0 = null; if (S.touch === i) S.touchUntil = performance.now() + 900; };
      k.addEventListener('pointerup', up); k.addEventListener('pointercancel', up);
      k.addEventListener('keydown', (e) => { if (e.key === 'ArrowUp' || e.key === 'ArrowDown') { e.preventDefault(); e.stopPropagation(); touch(); nudge(e.key === 'ArrowUp' ? 0.02 : -0.02); S.touchUntil = performance.now() + 900; } });
      kn.append(k);
    }
    $('k-l').onclick = () => turn(-1); $('k-r').onclick = () => turn(1); $('k-p').onclick = press; $('k-b').onclick = back;
    $('k-s').onclick = () => { S.shift = !S.shift; S.note = ''; syncSim(); };
    document.addEventListener('keydown', (e) => {
      if ($('v-chain').hidden || e.metaKey || e.ctrlKey || e.altKey) return;
      const onBtn = e.target.closest && e.target.closest('button, a, select, input');
      if (e.key === 'Shift' && !S.shift) { S.shift = true; syncSim(); } else if (e.key === 'ArrowLeft') { e.preventDefault(); turn(-1); } else if (e.key === 'ArrowRight') { e.preventDefault(); turn(1); } else if (e.key === 'Enter' && !onBtn) { e.preventDefault(); press(); } else if (e.key === 'Escape') back();
    });
    document.addEventListener('keyup', (e) => { if (e.key === 'Shift' && S.shift && !$('v-chain').hidden) { S.shift = false; syncSim(); } });
    $('belt-shots').append(shot('chain-belt'), shot('belt-session'), shot('belt-pick'));
    syncSim();
  })();

  /* ------------------------------------------------------------ screens */
  $('gallery').append(...Object.keys(FD.screens).map(shot));

  /* ------------------------------------------------------------ grammar */
  let pressFrame = null;
  (function pressDemo() {
    const b = $('press'), fillEl = $('tl').querySelector('i');
    let t0 = 0, isDown = false, held = false, dbl = false, holdT = null, clickT = null, lastUp = -1e9;
    const log = (t) => { const ul = $('plog'); ul.prepend(el('li', {}, t)); while (ul.children.length > 5) ul.lastChild.remove(); };
    function down() {
      if (isDown) return;
      const now = performance.now();
      isDown = true; held = false; t0 = now; b.classList.add('down');
      if (clickT && now - lastUp < 300) { clearTimeout(clickT); clickT = null; dbl = true; log('DOUBLE CLICK: it acts now, at the second press.'); return; }
      dbl = false;
      log('Pressed: the button lights. Nothing else shows yet.');
      holdT = setTimeout(() => { held = true; log('HOLD: it acts now, as the window ends. The release will do nothing.'); }, 300);
    }
    function up() {
      if (!isDown) return;
      isDown = false; clearTimeout(holdT); b.classList.remove('down');
      if (held) log('Released after a hold: nothing happens.');
      else if (!dbl) { lastUp = performance.now(); log('Released inside the window. Waiting 300 ms for a second press.'); clickT = setTimeout(() => { clickT = null; log('QUICK CLICK: it acts now. No second press came.'); }, 300); }
    }
    b.addEventListener('pointerdown', (e) => { b.setPointerCapture(e.pointerId); down(); });
    b.addEventListener('pointerup', up); b.addEventListener('pointercancel', up);
    b.addEventListener('keydown', (e) => { if ((e.key === ' ' || e.key === 'Enter') && !e.repeat) { e.preventDefault(); down(); } });
    b.addEventListener('keyup', (e) => { if (e.key === ' ' || e.key === 'Enter') up(); });
    pressFrame = (now) => { if (isDown) fillEl.style.width = clamp((now - t0) / 6, 0, 100) + '%'; };
  })();

  (function bankDemo() {
    let bank = 0, row = 2, shift = false;
    const btns = [0, 1, 2, 3].map((r) => el('button', { type: 'button', onclick: () => { if (shift) bank = 1 - bank; row = r; draw(); } }));
    $('tb').append(...btns);
    $('tshift').onclick = () => { shift = !shift; draw(); };
    function draw() {
      const shown = shift ? 1 - bank : bank;
      btns.forEach((b, r) => { b.style.background = !shift && r === row ? '#ffffff' : FD.track[shown * 4 + r]; b.setAttribute('aria-label', 'Track ' + (shown * 4 + r + 1)); });
      $('tnum').textContent = bank * 4 + row + 1;
      $('tbank').textContent = 'BANK ' + 'AB'[bank] + (shift ? ' · the buttons show bank ' + 'AB'[1 - bank] : '');
      $('tshift').setAttribute('aria-pressed', shift ? 'true' : 'false');
    }
    draw();
  })();

  (function shiftMap() {
    const M = [
      ['Projects', 'M', 'Set Overview, as on Move: 32 projects on the pads.'],
      ['Setup', 'M+', 'Speech (Off, On, Jog) first, then Wi-Fi, Feverdream Manager, MIDI, brightness, about, Exit to Move.'],
      ['Workflow Settings', 'M+', 'Quantize, Step Grid, Count-In, Autoload, Launch Quantize, Record Mode, Page Follow.'],
      ['Track Setup', 'New', 'The cylinder, read as the body of the track: type, name, colour, MIDI channel, voices, output. Ableton has not said what this icon is for.'],
      ['Tempo', 'M+', 'The wheel sets it, Shift for fine, a press confirms. Each further press of Step 5 is a tap of the tempo.'],
      ['Metronome', 'M', 'As on Move.'],
      ['Groove', 'M+', 'Encoders 1 to 8 set how much each track takes.'],
      ['Pad layout', 'M+', 'A belt of layouts. Melodic tracks: In Key, Chromatic, Keyboard, Chords, Progression. Kits: 16 Pitches, 16 Velocities. Then Perform on any track.'],
      ['Keys & Scales', 'M', 'As on Move.'],
      ['Full Velocity', 'M', 'As on Move.'],
      ['Repeat / Arp', 'M', "The track's first MIDI effect."],
      ['Mixer', 'New', "Layers merging into one, read as tracks mixed: Session Mode's mix pages over Note Mode. The encoders are the eight tracks' levels; the wheel turns to pan and the sends. Step 12 again, or Back, leaves."],
      ['Tools', 'New', "The star, as in Schwung and EvilGenius: transpose, shift, reverse, randomize, humanize, regrid, locks to automation, and Bounce."],
      ['New Clip', 'M', "Select the track's next empty slot."],
      ['Double Loop', 'M', 'As on Move.'],
      ['Quantize', 'M', 'As on Move.']];
    let sel = 3;
    const btns = M.map((m, i) => el('button', { type: 'button', class: m[1] === 'New' ? 'new' : '', 'aria-label': 'Step ' + (i + 1) + ': ' + m[0], onclick: () => { sel = i; draw(); }, onmouseenter: () => { sel = i; draw(); } }, String(i + 1)));
    $('shiftsteps').append(...btns);
    function draw() {
      btns.forEach((b, i) => b.classList.toggle('head', i === sel));
      const m = M[sel], box = $('shiftinfo');
      box.textContent = '';
      box.append(el('span', { class: 'lab' }, 'Shift + Step ' + (sel + 1)), el('h3', { style: 'margin:4px 0', html: esc(m[0]) + ' ' + tags('[' + m[1] + ']') }), el('p', { class: 'mute' }, m[2]));
    }
    draw();
    const LED = [['#ffffff', 'White', 'selected, or a step that holds notes'], [FD.track[0], 'Track colour', 'exists and belongs to this track'], ['#4a4a4a', 'Dim grey', 'available but empty'],
      ['#00e050', 'Green', 'playing, the playhead, queued to play'], ['#ff2020', 'Red', 'recording, automation'], ['#ff40a0', 'Pink', 'sampling: this pad can take a sample'],
      ['#2060ff', 'Blue', 'solo'], ['#ff9000', 'Amber', "new: a held modifier's valid targets, and nothing else"], [FD.track[2], 'Bright track colour on a step', 'new: locks but no note']];
    $('ledtable').append(...LED.map(([c, n, t]) => el('tr', {}, el('td', { class: 'legend' }, el('i', { style: 'background:' + c }), el('b', { style: 'color:var(--ink)' }, n)), el('td', {}, t))));
  })();

  /* ------------------------------------------------------------ sequencing */
  (function lengthDemo() {
    /* Loop Mode exactly as RemoteFM1's page edit (its README, "Pages and the loop"): a tap shows a page, past the
       clip's end too; two pages held make the loop (Shift stands in for the hold) and the page shown moves into it;
       a double tap within 400 ms loops that page alone; the wheel sets the length a step a click, Shift a page;
       Right past the clip offers ghost pages, and pressing a ghost reached with Right confirms the new pages. */
    let pages, len, la, shown, play, ghostR, held = -1, lastClick = { i: -1, t: 0 };
    const RATES = [['1/16X', 1, '1 bar'], ['1/8X', 1 / 2, 'half a bar'], ['1/4X', 1 / 4, 'a quarter note'], ['1/2X', 1 / 8, 'an eighth note'], ['3/4X', 1 / 12, 'an eighth-note triplet'], ['1X', 1 / 16, 'a 16th note'], ['3/2X', 1 / 24, 'a 16th-note triplet'], ['2X', 1 / 32, 'a 32nd note']];
    let has = new Set();                 // pages with steps on them
    const reset = () => { pages = 4; la = 0; len = 53; shown = 0; play = 0; ghostR = false; held = -1; has = new Set([0, 1]); };
    reset();
    const end = () => la + Math.ceil(len / 16) - 1;               // the loop's last page
    const lastLen = () => ((len - 1) % 16) + 1;                   // steps in that page
    const fit = () => { pages = Math.max(pages, end() + 1); if (play < la || play > end()) play = la; };
    addEventListener('keyup', (e) => { if (e.key === 'Shift' && held >= 0) { held = -1; draw(); } });
    addEventListener('blur', () => { held = -1; });
    function press(i, ev) {
      const now = performance.now(), dbl = lastClick.i === i && now - lastClick.t < 400;
      lastClick = dbl ? { i: -1, t: 0 } : { i, t: now };
      if (ev.shiftKey && held >= 0 && held !== i) {
        la = Math.min(held, i); len = (Math.abs(held - i) + 1) * 16; fit();
        if (shown < la || shown > end()) shown = la;
        ghostR = false; say(`Pages ${held + 1} and ${i + 1} held: the loop is pages ${la + 1} to ${end() + 1}.`);
      } else if (dbl) {
        la = i; len = 16; shown = i; fit(); play = i; ghostR = false; say(`Double click: the loop is page ${i + 1} alone.`);
      } else if (ghostR && i === shown && i >= pages) {
        pages = i + 1; ghostR = false; say(`New pages confirmed: the clip reaches page ${pages}. The loop is unchanged.`);
      } else {
        shown = i; ghostR = false;
        if (ev.shiftKey) { held = i; say(`Page ${i + 1} held. Keep Shift down and click another page.`); }
        else say(`Page ${i + 1} shown` + (i >= pages ? ', past the clip. A tap only shows it.' : '. The loop is unchanged.'));
      }
      draw();
    }
    const pb = Array.from({ length: 16 }, (_, i) => el('button', { type: 'button', onclick: (ev) => press(i, ev) }, String(i + 1)));
    const lb = Array.from({ length: 16 }, (_, i) => el('button', { type: 'button', 'aria-label': 'the loop\'s last page ends after ' + (i + 1) + ' steps', onclick: () => { len = (end() - la) * 16 + i + 1; say(`The loop's last page ends after ${i + 1} step${i ? 's' : ''}.`); draw(); } }, String(i + 1)));
    $('pgsteps').append(...pb); $('lastpads').append(...lb);
    $('pg-left').onclick = () => { if (shown > 0) { shown--; ghostR = shown >= pages; say(`Page ${shown + 1} shown.`); } else say('The first page. Left does not wrap.'); draw(); };
    $('pg-right').onclick = () => {
      if (shown >= 15) say('Sixteen pages is the most a clip holds.');
      else { shown++; ghostR = shown >= pages; say(ghostR ? `Page ${shown + 1}: the clip does not have it yet. Press its key to confirm it; leaving adds nothing.` : `Page ${shown + 1} shown.`); }
      draw();
    };
    const wheel = (d, ev) => { const by = ev.shiftKey ? 16 : 1; len = Math.max(1, Math.min((16 - la) * 16, len + d * by)); fit(); say(`Wheel: the loop is ${len} steps` + (ev.shiftKey ? ', a page a click with Shift.' : ', a step a click. Shift: a page.')); draw(); };
    $('pg-wdn').onclick = (ev) => wheel(-1, ev); $('pg-wup').onclick = (ev) => wheel(1, ev);
    $('pg-whole').onclick = () => {                              // Back + Loop: trim the loop to the pages with steps
      if (!has.size) return say('No page has steps, so there is nothing to trim to. The loop is unchanged.'), draw();
      const a = Math.min(...has), b = Math.max(...has);
      la = a; len = (b - a + 1) * 16; fit(); if (shown < la || shown > end()) shown = la; ghostR = false;
      say(a === b ? `Trimmed: only page ${a + 1} has steps, so the loop is page ${a + 1}.` : `Trimmed to the pages with steps: the loop is pages ${a + 1} to ${b + 1}.`); draw();
    };
    $('pg-has').onclick = () => { if (has.has(shown)) { has.delete(shown); say(`Page ${shown + 1}: steps cleared.`); } else { has.add(shown); pages = Math.max(pages, shown + 1); ghostR = false; say(`Page ${shown + 1} has steps now.`); } draw(); };
    $('pg-reset').onclick = () => { reset(); say(''); draw(); };
    let speed = 5;
    let feel = 0;
    const fb = ['', '', '', '', '', '', 'STRAIGHT', 'TRIPLET'].map((n, i) => el('button', n ? { type: 'button', onclick: () => { feel = i - 6; say(i > 6 ? 'Feel: triplet. Three steps of every four; the fourth is dark and dead.' : 'Feel: straight. All sixteen steps of a page play.'); draw(); } } : { type: 'button', disabled: '', 'aria-label': 'Dark and dead' }, n ? (i > 6 ? 'TRIP' : 'STR') : ''));
    $('feelpads').append(...fb);
    const sb = RATES.map(([n, , w], i) => el('button', { type: 'button', onclick: () => { speed = i; say(`Speed ${n}: a step lasts ${w}.`); draw(); } }, n));
    $('speedpads').append(...sb);
    function say(s) { $('pgkey').textContent = s; }
    function draw() {
      const e = end(), ll = lastLen();
      pb.forEach((b, i) => {
        const real = i < pages, inLoop = i >= la && i <= e, g = ghostR && i === shown && !real;
        b.className = [g ? 'new' : i === shown ? 'head' : inLoop ? 'lit' : real ? 'dim' : '', i === play ? 'play' : '', i === held ? 'fn' : '', has.has(i) ? 'has' : ''].join(' ').trim();
        b.textContent = g ? '+' : String(i + 1);
        b.setAttribute('aria-label', 'Page ' + (i + 1) + (g ? ', new, not confirmed' : (i === shown ? ', shown' : '') + (inLoop ? ', in the loop' : real ? ', in the clip, outside the loop' : ', past the clip') + (i === play ? ', playing' : '') + (i === held ? ', held' : '') + (has.has(i) ? ', has steps' : ', empty')));
      });
      $('pg-has').textContent = has.has(shown) ? `Clear page ${shown + 1}'s steps` : `Put steps on page ${shown + 1}`;
      lb.forEach((b, i) => { b.className = (i + 1 === ll ? 'head' : i < ll ? 'lit' : '') + (feel && i % 4 === 3 ? ' dead' : ''); });
      fb.forEach((b, i) => { if (i > 5) { b.className = i - 6 === feel ? 'head' : 'blue'; b.setAttribute('aria-label', 'Feel: ' + (i > 6 ? 'triplet' : 'straight') + (i - 6 === feel ? ', current' : '')); } });
      sb.forEach((b, i) => { b.className = i === speed ? 'head' : 'blue'; b.setAttribute('aria-label', 'Speed ' + RATES[i][0] + ', a step lasts ' + RATES[i][2] + (i === speed ? ', current' : '')); });
      const full = Math.floor(len / 16), rest = len % 16;
      $('lenout').textContent = (la === e ? `Bar ${la + 1}` : `Bars ${la + 1}-${e + 1}`) + ' · ' + (full === 0 ? `${rest} Step${rest > 1 ? 's' : ''}` : `${full} Bar${full > 1 ? 's' : ''}` + (rest ? ` +${rest}` : ''));
      const bars = len * RATES[speed][1], live = feel ? len - Math.floor(len / 4) : len;
      $('lensub').textContent = `The loop is ${len} steps` + (feel ? `, ${live} of them live in triplet feel, each a third longer` : '') + `: at ${RATES[speed][0]}, ${feel ? 'four steps in the time of ' + (speed === 5 ? 'a quarter note' : 'four ' + RATES[speed][2].replace(/^an? /, '') + 's') : RATES[speed][2] + ' a step'}, that is ${+bars.toFixed(3)} bar${bars === 1 ? '' : 's'} of the song. The clip has ${pages} page${pages > 1 ? 's' : ''}. White: shown. Filled: in the loop. Outlined: the clip's other pages. Plain: past the clip. Ringed: playing. Dot: has steps.`;
    }
    setInterval(() => { play = play >= end() || play < la ? la : play + 1; draw(); }, 900);
    draw();
  })();

  let fnFrame = () => {};
  (function fnDemo() {
    /* Each function is drawn, not only told: an arrow from the function's step to where the playhead goes, the
       steps that never play struck out, a loop over the step a REPEAT holds, and a trail behind the playhead. */
    let N = 32, FN = 8;                                     // the loop's length in steps, and the step with the function
    const F = {
      RESTART: "Back to the loop's start. The steps after it never play.",
      REVERSE: 'The direction is set to backwards, and stays so. Every step still plays, the other way round.',
      FORWARD: 'The direction is set to forwards. Here the track starts out running backwards, from the last step.',
      FLIP: 'The direction turns round each time the step plays, so the playhead bounces off it.',
      RANDOM: 'The playhead jumps to a random step. The dashed arrows are four it might pick; the solid one is the last it did.',
      'RND FN': 'A random one of the other functions, each time. The arrow shows the one it just ran.',
      LEAP: 'The playhead skips the amount of steps. The struck-out steps are the ones leapt over.',
      JUMP: 'The playhead goes to the step named by the amount, counted from the start of the loop.',
      'JUMP PG': 'The playhead goes to the start of the page named by the amount. A page past the loop wraps round to one inside it.',
      REPEAT: 'The playhead stays on the step and plays it again, the amount of times, and only then moves on. Nothing is skipped: the track runs that many steps late.' };
    const NS = 'http://www.w3.org/2000/svg';
    const sel = $('fn'), amt = $('amt'), box = $('fnsteps'), len = $('fnlen');
    let cells = [];
    Object.keys(F).forEach((k) => sel.append(el('option', {}, k)));
    const svg = document.createElementNS(NS, 'svg');
    svg.setAttribute('class', 'fnarcs'); svg.setAttribute('aria-hidden', 'true');
    svg.innerHTML = '<defs><marker id="fnah" viewBox="0 0 10 10" refX="8" refY="5" markerWidth="7" markerHeight="7" orient="auto-start-reverse"><path d="M0 0L10 5L0 10z" fill="context-stroke"/></marker></defs>';
    function build() {
      cells = Array.from({ length: N }, (_, i) => el('button', { type: 'button', onclick: () => { FN = i; reset(); } }, String(i + 1)));
      box.replaceChildren(...cells, svg);
    }
    let pos = 0, dir = 1, rep = 0, playing = false, acc = 0, lastT = 0, trail = [], landed = -1, ran = '', reps = 0;
    const mod = (n) => ((n % N) + N) % N;
    const pageOf = (a) => ((a - 1) % Math.ceil(N / 16)) * 16;
    function reset() { pos = sel.value === 'FORWARD' ? N - 1 : 0; dir = sel.value === 'FORWARD' ? -1 : 1; rep = 0; reps = 0; trail = []; landed = -1; ran = ''; draw(); }
    /* what the picture shows for a function f with amount a: arrows [from, to, dashed], steps never played, copies */
    function plan(f, a) {
      const p = { arcs: [], skip: [], copy: [], note: '' };
      const range = (x, y) => { for (let i = x; i <= y; i++) p.skip.push(i); };
      if (f === 'RESTART') { p.arcs.push([FN, 0]); range(FN + 1, N - 1); p.note = `Step ${FN + 1} to step 1, every time.`; }
      else if (f === 'REVERSE') { p.arcs.push([FN, mod(FN - 1)]); p.note = `From step ${FN + 1} the playhead runs backwards, round to step ${N} and on down.`; }
      else if (f === 'FORWARD') { p.arcs.push([FN, mod(FN + 1)]); p.note = `It comes down from step ${N} to step ${FN + 1}, then runs forwards.`; }
      else if (f === 'FLIP') { p.arcs.push([FN, mod(FN + 1), 1], [FN, mod(FN - 1), 1]); p.note = `Forwards into step ${FN + 1} and it leaves backwards; backwards into it and it leaves forwards.`; }
      else if (f === 'RANDOM') { [0.08, 0.4, 0.66, 0.9].map((k) => Math.floor(k * N)).filter((x, i, r) => x !== FN && r.indexOf(x) === i).forEach((x) => p.arcs.push([FN, x, 1])); p.note = `Any of the ${N} steps, a new one each time.`; }
      else if (f === 'LEAP') { const to = mod(FN + a + 1); p.arcs.push([FN, to]); for (let i = 1; i <= a; i++) p.skip.push(mod(FN + i)); p.note = `Step ${FN + 1} leaps ${a} step${a > 1 ? 's' : ''} and lands on step ${to + 1}` + (FN + a + 1 >= N ? ', round the end of the loop.' : '.'); }
      else if (f === 'JUMP' || f === 'JUMP PG') {
        const to = f === 'JUMP' ? (mod(a - 1) === FN ? 0 : mod(a - 1)) : pageOf(a);
        if (to !== FN) p.arcs.push([FN, to]); if (to > FN) range(FN + 1, to - 1); else range(FN + 1, N - 1);
        p.note = f === 'JUMP' ? `Step ${FN + 1} jumps to step ${to + 1}.` + (mod(a - 1) === FN ? ' (A jump onto itself would stand still, so here it restarts.)' : a > N ? ` (Step ${a} is past the loop, so it wraps.)` : '')
          : `Step ${FN + 1} jumps to page ${to / 16 + 1}, which starts at step ${to + 1}.`;
      } else if (f === 'REPEAT') { p.arcs.push([FN, FN]); p.note = `Step ${FN + 1} plays, then ${a} more time${a > 1 ? 's' : ''} without the playhead moving, then step ${mod(FN + 1) + 1}.` + (rep > 0 || (pos === FN && reps > 0) ? ` Now: play ${reps + 1} of ${a + 1}.` : ''); }
      else if (f === 'RND FN') p.note = ran ? 'It just ran ' + ran + '.' : 'Press Play: each pass it picks one and shows it.';
      return p;
    }
    function arc(from, to, dashed, strong) {
      if (from === to) {                                         // a loop over the step: it holds the playhead
        const C = cells[from], cx = C.offsetLeft + C.offsetWidth / 2, y = C.offsetTop - 2, q = document.createElementNS(NS, 'path');
        q.setAttribute('d', `M${cx - 5} ${y}C${cx - 18} ${y - 26} ${cx + 18} ${y - 26} ${cx + 5} ${y - 1}`);
        q.setAttribute('class', 'fnarc'); q.setAttribute('marker-end', 'url(#fnah)'); svg.append(q); return;
      }
      const A = cells[from], B = cells[to], w = A.offsetWidth, h = A.offsetHeight;
      const x1 = A.offsetLeft + w / 2, x2 = B.offsetLeft + w / 2, sameRow = A.offsetTop === B.offsetTop;
      const y1 = A.offsetTop + (sameRow ? 0 : (B.offsetTop > A.offsetTop ? h : 0)), y2 = B.offsetTop + (sameRow ? 0 : (B.offsetTop > A.offsetTop ? 0 : h));
      const lift = sameRow ? Math.min(30, 10 + Math.abs(x2 - x1) / 5) : 0;
      const p = document.createElementNS(NS, 'path');
      p.setAttribute('d', sameRow ? `M${x1} ${y1 - 2}Q${(x1 + x2) / 2} ${y1 - 2 - lift * 2} ${x2} ${y2 - 3}` : `M${x1} ${y1}L${x2} ${y2}`);
      p.setAttribute('class', 'fnarc' + (dashed ? ' dash' : '') + (strong ? ' strong' : ''));
      p.setAttribute('marker-end', 'url(#fnah)');
      svg.append(p);
    }
    function draw() {
      const f = sel.value, a = +amt.value, show = f === 'RND FN' && ran ? ran : f, p = plan(show, a);
      if (f === 'RND FN') p.note = plan('RND FN', a).note;
      cells.forEach((c, i) => {
        const t = trail.indexOf(i);
        c.className = [i === pos ? 'head' : i === FN ? 'fn' : p.copy.includes(i) ? 'cp' : p.skip.includes(i) ? 'skip' : t >= 0 ? 'tr' + Math.min(3, t + 1) : '', i === landed && i !== pos ? 'tgt' : ''].join(' ').trim();
        c.textContent = p.copy.includes(i) ? String(FN + 1) : String(i + 1);
        c.setAttribute('aria-label', 'Step ' + (i + 1) + (i === FN ? ', has the function' : ', put the function here') + (i === pos ? ', playhead' : ''));
      });
      [...svg.querySelectorAll('path.fnarc')].forEach((x) => x.remove());
      svg.setAttribute('viewBox', `0 0 ${box.clientWidth} ${box.clientHeight}`);
      p.arcs.forEach(([x, y, d]) => arc(x, y, d, false));
      if (landed >= 0 && (show === 'RANDOM')) arc(FN, landed, false, true);
      $('fntext').textContent = F[f];
      $('fnnote').textContent = p.note + (f === 'REVERSE' || f === 'FORWARD' || f === 'FLIP' || f === 'RND FN' ? ' Playhead now: ' + (dir > 0 ? 'forwards.' : 'backwards.') : '');
      $('amtv').textContent = f === 'JUMP PG' ? 'page ' + (pageOf(a) / 16 + 1) : amt.value;
      amt.disabled = !['LEAP', 'JUMP', 'JUMP PG', 'REPEAT', 'RND FN'].includes(f);
    }
    function step() {
      const a = +amt.value;
      trail.unshift(pos); trail.length = Math.min(trail.length, 3);
      if (rep > 0) { rep--; reps++; return; }                   // REPEAT: the playhead holds its step
      if (reps > 0) { reps = 0; pos = mod(pos + dir); return; }  // the repeats are done: move on, without running it again
      if (pos === FN) {
        let f = sel.value;
        if (f === 'RND FN') { f = ['RESTART', 'REVERSE', 'FLIP', 'RANDOM', 'LEAP', 'JUMP', 'JUMP PG', 'REPEAT'][Math.floor(Math.random() * 8)]; ran = f; }
        landed = -1;
        if (f === 'RESTART') { pos = 0; return; }
        if (f === 'RANDOM') { pos = Math.floor(Math.random() * N); landed = pos; return; }
        if (f === 'JUMP') { pos = mod(a - 1) === FN ? 0 : mod(a - 1); return; }
        if (f === 'JUMP PG') { pos = pageOf(a); return; }
        if (f === 'REVERSE') dir = -1; else if (f === 'FORWARD') dir = 1; else if (f === 'FLIP') dir = -dir;
        else if (f === 'LEAP') { pos = mod(pos + dir * (a + 1)); return; } else if (f === 'REPEAT') { rep = a - 1; reps = 1; return; }
      }
      pos = mod(pos + dir);
    }
    sel.onchange = reset; amt.oninput = draw;
    len.oninput = () => { N = +len.value; if (FN >= N) FN = N - 1; $('fnlenv').textContent = N + ' steps'; build(); reset(); };
    addEventListener('resize', draw);
    $('fnplay').onclick = () => { playing = !playing; $('fnplay').setAttribute('aria-pressed', playing ? 'true' : 'false'); $('fnplay').textContent = playing ? 'Stop' : 'Play'; lastT = 0; };
    let seen = false;
    fnFrame = (now) => {
      if ($('v-steps').hidden) return;
      if (!seen) { seen = true; draw(); }                       // first time the view has a size to draw arrows in
      if (!playing) return;
      if (!lastT) lastT = now; acc += now - lastT; lastT = now; if (acc > 230) { acc = 0; step(); draw(); }
    };
    build(); reset();
  })();
  $('stepsrow').append(oled('note-device-view'));
  $('copyshot').append(oled('hint-copy'));

  /* ------------------------------------------------------------ decisions */
  /* Each item can be approved, rejected or marked for discussion, with an answer and notes. Inside a claude.ai
     artifact the review is kept in the artifact's own store, where Claude can read it; anywhere else (GitHub Pages,
     a local copy) it is kept in this browser, and "Copy my review" turns it into text to paste. */
  (function review() {
    const LS = 'fd-review-v1';
    const slug = (s) => s.toLowerCase().replace(/[^a-z0-9]+/g, '-').replace(/^-|-$/g, '').slice(0, 60);
    const items = [
      ...FD.open.map((o) => ({ key: 'open-' + slug(o.title), kind: 'open', lead: String(o.n), title: o.title, text: o.text })),
      ...FD.decided.map((d) => ({ key: 'decided-' + slug(d.title), kind: 'decided', lead: d.date, title: d.title, text: d.text }))];
    const WORD = { approve: 'Approved', reject: 'Rejected', discuss: 'To discuss' };
    let recs = {}, db = null, filter = 'all';
    const ui = {}, dirty = new Set(), timers = {}, chain = {};
    const note = (t) => { $('rv-note').textContent = t; };
    const blank = (r) => !r || (!r.status && !(r.answer || '').trim() && !(r.notes || '').trim());

    function card(it) {
      const st = el('span', { class: 'chipst' });
      const btns = {};
      const row = el('div', { class: 'row' }, ['approve', 'reject', 'discuss'].map((s) => {
        btns[s] = el('button', { class: 'btn b-' + s, type: 'button', 'aria-pressed': 'false', onclick: () => { const r = get(it.key); r.status = r.status === s ? '' : s; commit(it, 0); } },
          s === 'approve' ? 'Approve' : s === 'reject' ? 'Reject' : 'Discuss');
        return btns[s];
      }));
      const ans = el('textarea', { id: 'rv-a-' + it.key, rows: 2, placeholder: it.kind === 'open' ? 'Your decision, in your words' : 'Anything to change about this?' });
      const nts = el('textarea', { id: 'rv-n-' + it.key, rows: 2, placeholder: 'Notes, questions, things to try on the unit' });
      const saved = el('span', { class: 'saved', role: 'status' });
      ans.addEventListener('input', () => { get(it.key).answer = ans.value; commit(it, 800); });
      nts.addEventListener('input', () => { get(it.key).notes = nts.value; commit(it, 800); });
      [ans, nts].forEach((t) => t.addEventListener('blur', () => { if (timers[it.key]) { clearTimeout(timers[it.key]); timers[it.key] = null; write(it); } }));
      const root = el('div', { class: 'card' },
        el('div', { class: 'top3' }, el('span', { class: it.kind === 'open' ? 'n' : 'lab' }, it.lead), st),
        el('h3', { html: md(it.title) }), el('p', { html: md(it.text) }),
        el('div', { class: 'rv' }, row, el('label', { for: ans.id }, 'Your answer'), ans, el('label', { for: nts.id }, 'Notes'), nts, saved));
      ui[it.key] = { root, st, btns, ans, nts, saved, it };
      return root;
    }
    function get(key) { if (!recs[key]) recs[key] = { status: '', answer: '', notes: '' }; return recs[key]; }
    function show(key) {
      const u = ui[key], r = recs[key] || {};
      if (!u) return;
      u.root.className = 'card' + (r.status ? ' ' + r.status : '');
      u.st.textContent = WORD[r.status] || (u.it.kind === 'open' ? 'Unanswered' : 'Decided');
      for (const s in u.btns) u.btns[s].setAttribute('aria-pressed', r.status === s ? 'true' : 'false');
      if (document.activeElement !== u.ans) u.ans.value = r.answer || '';
      if (document.activeElement !== u.nts) u.nts.value = r.notes || '';
      const hide = filter === 'todo' ? !blank(r) : filter === 'discuss' ? r.status !== 'discuss' : filter === 'answered' ? blank(r) : false;
      u.root.hidden = hide;
    }
    function showAll() {
      items.forEach((it) => show(it.key));
      const c = { approve: 0, reject: 0, discuss: 0 };
      let open = 0;
      items.forEach((it) => { const r = recs[it.key]; if (r && r.status) c[r.status]++; if (it.kind === 'open' && blank(r)) open++; });
      $('rv-count').textContent = `${c.approve} approved · ${c.reject} rejected · ${c.discuss} to discuss · ${open} of ${FD.open.length} open items unanswered`;
    }
    function commit(it, wait) {
      dirty.add(it.key);
      showAll();
      ui[it.key].saved.textContent = 'Saving…';
      clearTimeout(timers[it.key]);
      if (wait) timers[it.key] = setTimeout(() => { timers[it.key] = null; write(it); }, wait); else write(it);
    }
    function write(it) {
      const r = get(it.key), u = ui[it.key];
      const body = { status: r.status || '', answer: r.answer || '', notes: r.notes || '', title: it.title, kind: it.kind, updated: new Date().toISOString() };
      const done = () => { dirty.delete(it.key); u.saved.textContent = blank(body) ? '' : 'Saved'; };
      if (!db) {
        try { const all = {}; items.forEach((x) => { if (!blank(recs[x.key])) all[x.key] = recs[x.key]; }); localStorage.setItem(LS, JSON.stringify(all)); done(); } catch (e) { u.saved.textContent = 'Not saved: this browser blocks storage. Use Copy my review.'; }
        return;
      }
      const ref = db.doc('reviews/' + it.key);
      chain[it.key] = (chain[it.key] || Promise.resolve()).then(() => (blank(body) ? ref.delete() : ref.set(body))).then(done)
        .catch((e) => { u.saved.textContent = e && e.code === 'invalid_argument' ? 'Not saved: you can read this review but not change it.' : 'Not saved yet. Edit again to retry.'; });
    }
    function useLocal(why) {
      db = null;
      try { recs = JSON.parse(localStorage.getItem(LS) || '{}') || {}; } catch (e) { recs = {}; }
      note((why ? why + ' ' : '') + 'Your review is kept in this browser only. Use Copy my review to hand it to Claude.');
      showAll();
    }

    $('open').append(...items.filter((i) => i.kind === 'open').map(card));
    if (!FD.open.length) $('open').append(el('p', { class: 'mute' }, 'Nothing is open. Every item raised so far has an answer below; new ones appear here as the devices are designed.'));
    $('decided').append(...items.filter((i) => i.kind === 'decided').map(card));
    [['all', 'All'], ['todo', 'Unanswered'], ['discuss', 'To discuss'], ['answered', 'Answered']].forEach(([k, t]) =>
      $('rv-filter').append(el('button', { class: 'btn', type: 'button', 'aria-pressed': k === 'all' ? 'true' : 'false', onclick: (e) => { filter = k; $('rv-filter').querySelectorAll('.btn').forEach((b) => b.setAttribute('aria-pressed', b === e.currentTarget ? 'true' : 'false')); showAll(); } }, t)));
    $('rv-copy').onclick = () => {
      const lines = ['Feverdream design review (' + FD.draft + ')', ''];
      items.forEach((it) => {
        const r = recs[it.key];
        if (blank(r)) return;
        lines.push(`${it.kind === 'open' ? 'OPEN ' + it.lead + '.' : 'DECIDED:'} ${it.title} — ${(WORD[r.status] || 'no verdict').toUpperCase()}`);
        if ((r.answer || '').trim()) lines.push('  Answer: ' + r.answer.trim());
        if ((r.notes || '').trim()) lines.push('  Notes: ' + r.notes.trim());
        lines.push('');
      });
      const text = lines.length > 2 ? lines.join('\n') : 'Nothing reviewed yet.';
      const out = $('rv-out');
      const fallback = () => { out.hidden = false; out.value = text; out.focus(); out.select(); };
      const b = $('rv-copy');
      if (navigator.clipboard && navigator.clipboard.writeText) navigator.clipboard.writeText(text).then(() => { b.textContent = 'Copied'; setTimeout(() => { b.textContent = 'Copy my review'; }, 1500); }, fallback); else fallback();
    };

    showAll();
    if (window.claude && typeof window.claude.use === 'function') {
      note('Loading your saved review…');
      window.claude.use('db').then((d) => {
        if (!d) { useLocal(); return; }
        db = d;
        let got = false;
        const slow = setTimeout(() => { if (!got) note("Your saved review can't be reached yet. What you enter now is still sent when it answers."); }, 10000);
        d.collection('reviews').onSnapshot((snap) => {
          got = true; clearTimeout(slow);
          const next = {};
          snap.docs.forEach((x) => { const v = x.data() || {}; next[x.id] = { status: String(v.status || ''), answer: String(v.answer || ''), notes: String(v.notes || '') }; });
          dirty.forEach((k) => { if (recs[k]) next[k] = recs[k]; });
          recs = next;
          note('Your review is saved with this artifact, where Claude can read it. Tell Claude when you are done.');
          showAll();
        }, () => { clearTimeout(slow); useLocal('The saved review could not be opened.'); });
      }, () => useLocal());
    } else useLocal();
  })();

  /* ------------------------------------------------------------ the documents */
  function renderSpec(which) {
    specDone = true;
    const doc = $('doc'), toc = $('toc'), text = FD.docs[which];
    $('doc-design').setAttribute('aria-pressed', which === 'design' ? 'true' : 'false');
    $('doc-arch').setAttribute('aria-pressed', which === 'arch' ? 'true' : 'false');
    if (!window.marked) { doc.textContent = ''; doc.append(el('pre', {}, text)); return; }
    doc.innerHTML = window.marked.parse(text.replace(/!\[[^\]]*\]\(img\/([\w-]+)\.png\)/g, '<span data-oled="$1"></span>'));
    doc.querySelectorAll('[data-oled]').forEach((sp) => {
      const k = sp.getAttribute('data-oled');
      if (FD.screens[k]) sp.replaceWith(oled(k)); else sp.remove();
    });
    doc.querySelectorAll('table').forEach((t) => { const w = el('div', { class: 'tw' }); t.replaceWith(w); w.append(t); });
    toc.textContent = '';
    doc.querySelectorAll('h2').forEach((h) => toc.append(el('a', { tabindex: 0, role: 'link', onclick: () => h.scrollIntoView({ block: 'start' }), onkeydown: (e) => { if (e.key === 'Enter') h.scrollIntoView({ block: 'start' }); } }, h.textContent)));
    doc.querySelectorAll('h2').forEach((h) => { h.style.scrollMarginTop = '70px'; });
  }
  $('doc-design').onclick = () => renderSpec('design');
  $('doc-arch').onclick = () => renderSpec('arch');

  /* ------------------------------------------------------------ run */
  const simCv = $('sim-oled');
  let lastNow = 0;
  function frame(now) {
    const dt = Math.min(100, now - lastNow);
    lastNow = now;
    for (const p of players) {
      if (!p.cv.isConnected || p.cv.offsetParent === null) continue;
      p.t += dt;
      if (p.t >= p.ms[p.i]) { p.t = 0; p.i = (p.i + 1) % p.fr.length; paint(p.cv, p.fr[p.i]); }
    }
    if (!$('v-chain').hidden) {
      if (S.off) { S.off = RM ? 0 : S.off * Math.pow(0.0001, dt / 180); if (Math.abs(S.off) < 0.6) S.off = 0; }
      paint(simCv, drawSim(now));
    }
    if (pressFrame) pressFrame(now);
    fnFrame(now);
    requestAnimationFrame(frame);
  }
  setLayout(0);
  route();
  requestAnimationFrame(frame);
})();
