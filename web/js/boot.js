// SPDX-License-Identifier: MPL-2.0
// This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
// distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
// The boot screen's moving picture (docs/M0-AUDIT.md 66), from the owner's own mockup of it ("Fever Dream terminal
// boot", version 2): a one-bit picture 256 dots across, dithered, in which dark tentacles rise and lift monitors with
// eyes in them, carry them into the face of a great creature, whose third eye opens and turns into a spiral that
// goes on turning. Its drawing code is the mockup's, kept as it was written; what was the mockup's own page (its
// frame, its buttons for trying things, its colour themes) is not here. js/main.js lays the screen out around it.
// A frame is a thirtieth of a second.

export function bootScene() {
  const state = { vhsFx: true };                        // the band of torn rows that travels down the picture

  const BW = 256;
  let   BH = 160; // Dynamically matched to CRT aspect ratio for 1:1 square pixels

  let density = new Float32Array(BW * BH);
  let crisp   = new Int8Array(BW * BH);
  let fbRaw   = new Uint8Array(BW * BH);
  let fbOut   = new Uint8Array(BW * BH);

  const BAYER4 = [
    [ 0,  8,  2, 10],
    [12,  4, 14,  6],
    [ 3, 11,  1,  9],
    [15,  7, 13,  5]
  ];

  function hash(x, y, s) {
    let n = (Math.imul(x | 0, 374761393) + Math.imul(y | 0, 668265263) + Math.imul(s | 0, 1442695041)) | 0;
    n = Math.imul(n ^ (n >>> 13), 1274126177);
    return ((n ^ (n >>> 16)) >>> 0) / 4294967296;
  }

  function clamp(v, lo, hi) {
    return v < lo ? lo : (v > hi ? hi : v);
  }

  function lerp(a, b, t) {
    return a + (b - a) * t;
  }

  function smoothstep(e0, e1, x) {
    const t = clamp((x - e0) / (e1 - e0), 0, 1);
    return t * t * (3 - 2 * t);
  }

  function addBgDensity(x, y, v) {
    x = x | 0; y = y | 0;
    if (x >= 0 && x < BW && y >= 0 && y < BH) {
      const idx = y * BW + x;
      const nv = density[idx] + v;
      density[idx] = nv > 1 ? 1 : (nv < 0 ? 0 : nv);
    }
  }

  function setBgCrisp(x, y, v) {
    x = x | 0; y = y | 0;
    if (x >= 0 && x < BW && y >= 0 && y < BH) {
      crisp[y * BW + x] = v ? 1 : 0;
    }
  }

  const FONT_SHARP = {
    'F': [
      "111111111111111111","111111111111111111","111111111111111111","111111111111111111",
      "1111..............","1111..............","1111..............","1111..............",
      "111111111111111...","111111111111111...","111111111111111...","111111111111111...",
      "1111..............","1111..............","1111..............","1111..............",
      "1111..............","1111..............","1111..............","1111.............."
    ],
    'E': [
      "111111111111111111","111111111111111111","111111111111111111","111111111111111111",
      "1111..............","1111..............","1111..............","1111..............",
      "111111111111111...","111111111111111...","111111111111111...","111111111111111...",
      "1111..............","1111..............","1111..............","1111..............",
      "111111111111111111","111111111111111111","111111111111111111","111111111111111111"
    ],
    'V': [
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111",
      "1111..........1111","1111..........1111",".1111........1111.",".1111........1111.",
      "..1111......1111..","..1111......1111..","...1111....1111...","...1111....1111...",
      "....1111..1111....","....1111..1111....",".....11111111.....",".....11111111.....",
      "......111111......","......111111......",".......1111.......",".......1111......."
    ],
    'R': [
      "111111111111111111","111111111111111111","111111111111111111","111111111111111111",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111",
      "111111111111111111","111111111111111111","111111111111111111","111111111111111111",
      "1111......1111....","1111.......1111...","1111........1111..","1111.........1111.",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111"
    ],
    'D': [
      "111111111111111111","111111111111111111","111111111111111111","111111111111111111",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111",
      "111111111111111111","111111111111111111","111111111111111111","111111111111111111"
    ],
    'A': [
      "111111111111111111","111111111111111111","111111111111111111","111111111111111111",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111",
      "1111..........1111","1111..........1111","111111111111111111","111111111111111111",
      "111111111111111111","111111111111111111","1111..........1111","1111..........1111",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111"
    ],
    'M': [
      "1111..........1111","11111........11111","111111......111111","1111111....1111111",
      "11111111..11111111","1111.11111111.1111","1111..111111..1111","1111...1111...1111",
      "1111....11....1111","1111..........1111","1111..........1111","1111..........1111",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111",
      "1111..........1111","1111..........1111","1111..........1111","1111..........1111"
    ]
  };

  let COMETS = [];
  let ORGANISM_TENDRILS = [];
  let ORGANISM_CRTS = [];
  let CABLE_JUNGLE = [];

  function rebuildSceneLayout() {
    COMETS = [];
    for (let i = 0; i < 24; i++) {
      const dir = (i % 3 === 0) ? -1 : 1;
      COMETS.push({
        y: Math.floor(hash(i, 1, 21) * (BH - 8)) + 4,
        startX: dir === 1 ? -20 - hash(i, 2, 21) * 140 : BW + 20 + hash(i, 2, 21) * 140,
        speed: (2.8 + hash(i, 3, 21) * 4.2) * dir,
        length: 18 + Math.floor(hash(i, 4, 21) * 30),
        delay: Math.floor(hash(i, 5, 21) * 18)
      });
    }

    // 7 CRT monitors lifted from the bottom abyss by dedicated shadowy tentacles.
    // As morphC -> 1, each tentacle guides its monitor seamlessly into Cthulhu's
    // enlarged eye sockets—never detaching from the screen it carries.
    ORGANISM_CRTS = [
      // Primary Left & Right CRT eyes -> huge slanted primary eyes
      { baseX: 52,  liftX: 54,  liftY: BH * 0.34, w: 40, h: 30, appearF: 4,  phase: 0.4, swayAmp: 5.5, bendDir: -1, role: "primaryL", targetDx: -28.0, targetDy:  5.0 },
      { baseX: 204, liftX: 202, liftY: BH * 0.34, w: 40, h: 30, appearF: 6,  phase: 1.7, swayAmp: 5.5, bendDir:  1, role: "primaryR", targetDx:  28.0, targetDy:  5.0 },
      // Top-center CRT eye -> massive central Third Eye
      { baseX: 128, liftX: 128, liftY: BH * 0.20, w: 42, h: 30, appearF: 8,  phase: 2.3, swayAmp: 4.0, bendDir:  1, role: "third",    targetDx:   0.0, targetDy: -19.0 },
      // Outer flank CRT eyes -> enlarged temple/brow eyes
      { baseX: 18,  liftX: 26,  liftY: BH * 0.58, w: 34, h: 25, appearF: 12, phase: 3.1, swayAmp: 6.2, bendDir: -1, role: "minor",    targetDx: -40.0, targetDy: -15.0, r: 5.0 },
      { baseX: 238, liftX: 230, liftY: BH * 0.58, w: 34, h: 25, appearF: 13, phase: 4.4, swayAmp: 6.2, bendDir:  1, role: "minor",    targetDx:  40.0, targetDy: -15.0, r: 5.0 },
      // Lower-mid CRT eyes -> upper brow eyes
      { baseX: 90,  liftX: 88,  liftY: BH * 0.62, w: 32, h: 24, appearF: 16, phase: 5.1, swayAmp: 4.8, bendDir: -1, role: "minor",    targetDx: -20.0, targetDy: -33.0, r: 4.2 },
      { baseX: 166, liftX: 168, liftY: BH * 0.62, w: 32, h: 24, appearF: 17, phase: 0.9, swayAmp: 4.8, bendDir:  1, role: "minor",    targetDx:  20.0, targetDy: -33.0, r: 4.2 }
    ];

    // 12 Background & Foreground Shadowy Coiling Tentacles:
    // At morphC=0 they rise from the bottom abyss alongside the lifting tentacles.
    // At morphC=1 they curl seamlessly around the colossal Cthulhu's jaw and flanks.
    ORGANISM_TENDRILS = [
      // Tall outer shadowy rising tentacles -> wide sweeping crown/flank tentacles (layer 0)
      { riseBaseX: 10,  riseAng: -1.35, riseLen: BH * 0.92, r0: 11.5, r1: 2.4, startF: 2,  rootDx: -44, rootDy: -10, baseAng: -2.55, len: 120, arch: -0.85, waves: 5.0, sAmp: 0.44, tipCurl:  2.8, speed: 0.085, phase: 0.3, layer: 0, drips: true },
      { riseBaseX: 246, riseAng: -1.79, riseLen: BH * 0.92, r0: 11.5, r1: 2.4, startF: 2,  rootDx:  44, rootDy: -10, baseAng: -0.59, len: 120, arch:  0.85, waves: 5.0, sAmp: 0.44, tipCurl: -2.8, speed: 0.085, phase: 1.7, layer: 0, drips: true },

      // Wide lateral S-curving shadowy tentacles (layer 0)
      { riseBaseX: 36,  riseAng: -1.48, riseLen: BH * 0.85, r0: 10.8, r1: 2.2, startF: 5,  rootDx: -48, rootDy:  8,  baseAng:  2.88, len: 122, arch: -0.60, waves: 6.2, sAmp: 0.50, tipCurl: -3.2, speed: 0.095, phase: 2.4, layer: 0, drips: true },
      { riseBaseX: 220, riseAng: -1.66, riseLen: BH * 0.85, r0: 10.8, r1: 2.2, startF: 5,  rootDx:  48, rootDy:  8,  baseAng:  0.26, len: 122, arch:  0.60, waves: 6.2, sAmp: 0.50, tipCurl:  3.2, speed: 0.095, phase: 3.6, layer: 0, drips: true },

      // Heavy mid-jaw curling tentacles (layer 1)
      { riseBaseX: 72,  riseAng: -1.52, riseLen: BH * 0.78, r0: 11.0, r1: 2.1, startF: 7,  rootDx: -36, rootDy: 24,  baseAng:  2.32, len: 114, arch: -0.48, waves: 5.8, sAmp: 0.54, tipCurl:  3.3, speed: 0.09,  phase: 0.9, layer: 1, drips: true },
      { riseBaseX: 184, riseAng: -1.62, riseLen: BH * 0.78, r0: 11.0, r1: 2.1, startF: 7,  rootDx:  36, rootDy: 24,  baseAng:  0.82, len: 114, arch:  0.48, waves: 5.8, sAmp: 0.54, tipCurl: -3.3, speed: 0.09,  phase: 4.1, layer: 1, drips: true },

      // Sweeping lower beard tentacles with deep spiral hooks (layer 1)
      { riseBaseX: 104, riseAng: -1.55, riseLen: BH * 0.72, r0: 9.8,  r1: 1.9, startF: 9,  rootDx: -24, rootDy: 28,  baseAng:  1.98, len: 102, arch: -0.36, waves: 6.4, sAmp: 0.50, tipCurl:  3.5, speed: 0.105, phase: 1.9, layer: 1, drips: true },
      { riseBaseX: 152, riseAng: -1.59, riseLen: BH * 0.72, r0: 9.8,  r1: 1.9, startF: 9,  rootDx:  24, rootDy: 28,  baseAng:  1.16, len: 102, arch:  0.36, waves: 6.4, sAmp: 0.50, tipCurl: -3.5, speed: 0.105, phase: 2.8, layer: 1, drips: true },

      // Foreground jaw beard tentacles — sinuous S-coils cascading down (layer 2)
      { riseBaseX: 118, riseAng: -1.56, riseLen: BH * 0.64, r0: 9.2,  r1: 1.7, startF: 11, rootDx: -13, rootDy: 30,  baseAng:  1.78, len: 92,  arch: -0.28, waves: 7.0, sAmp: 0.56, tipCurl: -3.6, speed: 0.11,  phase: 0.6, layer: 2, drips: true },
      { riseBaseX: 138, riseAng: -1.58, riseLen: BH * 0.64, r0: 9.2,  r1: 1.7, startF: 11, rootDx:  13, rootDy: 30,  baseAng:  1.36, len: 92,  arch:  0.28, waves: 7.0, sAmp: 0.56, tipCurl:  3.6, speed: 0.11,  phase: 3.7, layer: 2, drips: true },

      // Central massive curling beard tentacle (layer 2)
      { riseBaseX: 128, riseAng: -1.57, riseLen: BH * 0.58, r0: 10.4, r1: 1.8, startF: 10, rootDx:   0, rootDy: 31,  baseAng:  1.57, len: 94,  arch:  0.16, waves: 6.6, sAmp: 0.60, tipCurl: -3.8, speed: 0.10,  phase: 2.1, layer: 2, drips: true },

      // Foreground curling abyssal arms rising from the lower corners to frame the creature (layer 2)
      { riseBaseX: 28,  riseAng: -1.42, riseLen: BH * 0.66, r0: 9.2,  r1: 1.8, startF: 13, rootDx: -100, rootDy: BH * 0.62, baseAng: -1.62, len: 86, arch:  0.82, waves: 4.8, sAmp: 0.38, tipCurl:  3.9, speed: 0.088, phase: 1.1, layer: 2, drips: false }
    ];

    // Dense jungle of computer cables, sagging catenary wires, ribbed conduits,
    // and inline connector blocks linking the CRT monitors and walls.
    CABLE_JUNGLE = [
      // Inter-monitor sagging catenary cables (dynamically follow lifted monitors)
      { type: "link", a: 0, b: 2, sag: 22, thick: 2, ribbed: true,  block: true,  phase: 0.4 },
      { type: "link", a: 2, b: 1, sag: 22, thick: 2, ribbed: true,  block: false, phase: 1.3 },
      { type: "link", a: 0, b: 3, sag: 18, thick: 1, ribbed: false, block: true,  phase: 2.1 },
      { type: "link", a: 1, b: 4, sag: 18, thick: 1, ribbed: false, block: true,  phase: 2.9 },
      { type: "link", a: 0, b: 5, sag: 26, thick: 2, ribbed: true,  block: false, phase: 0.8 },
      { type: "link", a: 1, b: 6, sag: 26, thick: 2, ribbed: true,  block: false, phase: 3.4 },
      { type: "link", a: 5, b: 6, sag: 20, thick: 1, ribbed: false, block: true,  phase: 1.7 },
      { type: "link", a: 3, b: 5, sag: 16, thick: 1, ribbed: false, block: false, phase: 4.2 },
      { type: "link", a: 4, b: 6, sag: 16, thick: 1, ribbed: false, block: false, phase: 5.0 },
      { type: "link", a: 0, b: 1, sag: 34, thick: 1, ribbed: false, block: true,  phase: 2.5 },
      // Dangling umbilical cables from monitors down into the abyss / off-screen edges
      { type: "anchor", a: 0, ax: -10,       ay: BH * 0.20, sag: 18, thick: 2, ribbed: true,  block: false, phase: 0.5 },
      { type: "anchor", a: 1, ax: BW + 10,   ay: BH * 0.20, sag: 18, thick: 2, ribbed: true,  block: false, phase: 1.9 },
      { type: "anchor", a: 2, ax: BW * 0.34, ay: -8,        sag: 14, thick: 2, ribbed: true,  block: true,  phase: 2.7 },
      { type: "anchor", a: 2, ax: BW * 0.66, ay: -8,        sag: 14, thick: 2, ribbed: true,  block: false, phase: 3.8 },
      { type: "anchor", a: 3, ax: -8,        ay: BH * 0.78, sag: 15, thick: 1, ribbed: false, block: false, phase: 1.1 },
      { type: "anchor", a: 4, ax: BW + 8,    ay: BH * 0.78, sag: 15, thick: 1, ribbed: false, block: false, phase: 4.5 },
      { type: "anchor", a: 5, ax: BW * 0.26, ay: BH + 10,   sag: 12, thick: 1, ribbed: false, block: true,  phase: 0.9 },
      { type: "anchor", a: 6, ax: BW * 0.74, ay: BH + 10,   sag: 12, thick: 1, ribbed: false, block: true,  phase: 3.1 },
      // Overhead & background sweeping cable bundles framing the CRT jungle
      { type: "span", x0: -6, y0: BH * 0.08, x1: BW * 0.44, y1: -6,        sag: 24, thick: 2, ribbed: true,  block: false, phase: 1.4 },
      { type: "span", x0: BW + 6, y0: BH * 0.08, x1: BW * 0.56, y1: -6,    sag: 24, thick: 2, ribbed: true,  block: false, phase: 2.6 },
      { type: "span", x0: -6, y0: BH * 0.36, x1: BW * 0.22, y1: BH + 8,    sag: 20, thick: 1, ribbed: false, block: true,  phase: 3.9 },
      { type: "span", x0: BW + 6, y0: BH * 0.36, x1: BW * 0.78, y1: BH + 8, sag: 20, thick: 1, ribbed: false, block: true,  phase: 0.3 }
    ];
  }

  function evalTentacleSpiral(x, y, cx, cy, spin, twist, f) {
    const dx = x - cx;
    const dy = y - cy;
    const r = Math.hypot(dx, dy);
    if (r < 3.0) return 0.1;

    const ang = Math.atan2(dy, dx);
    const arms = 5;
    const writhe = Math.sin(r * 0.12 - f * 0.14) * 0.055;
    const raw = (ang * arms / (Math.PI * 2) - r * twist + spin * arms / (Math.PI * 2) + writhe);
    const frac = raw - Math.floor(raw);

    const halfWidth = clamp(0.10 + (r / 155) * 0.21, 0.08, 0.29);
    const distFromCenter = Math.abs(frac - 0.5);

    if (distFromCenter <= halfWidth) {
      const normDist = distFromCenter / halfWidth;
      return clamp(Math.pow(1 - normDist * normDist, 0.65) * 0.9, 0, 1);
    }

    if (frac > 0.5 && distFromCenter <= halfWidth + 0.12 && r > 12) {
      const spacing = 11.0;
      const phase = (r % spacing) / spacing;
      const sDistR = Math.abs(phase - 0.5) * spacing;
      const sDistA = (distFromCenter - halfWidth) * (r * 0.26);
      const suckerRad = clamp(1.8 + r * 0.015, 1.8, 3.2);
      const dSucker = Math.hypot(sDistR, sDistA);
      if (dSucker <= suckerRad) {
        return dSucker < suckerRad * 0.42 ? 0.15 : 0.95;
      }
    }

    return 0;
  }

  function drawLineBg(x0, y0, x1, y1, v = 1) {
    x0 = Math.round(x0); y0 = Math.round(y0);
    x1 = Math.round(x1); y1 = Math.round(y1);
    const dx = Math.abs(x1 - x0);
    const dy = Math.abs(y1 - y0);
    const sx = x0 < x1 ? 1 : -1;
    const sy = y0 < y1 ? 1 : -1;
    let err = dx - dy;
    while (true) {
      setBgCrisp(x0, y0, v);
      if (x0 === x1 && y0 === y1) break;
      const e2 = 2 * err;
      if (e2 > -dy) { err -= dy; x0 += sx; }
      if (e2 < dx)  { err += dx; y0 += sy; }
    }
  }

  // Computes the exact live tip position of a monitor-lifting tentacle.
  // Both the tentacle tip and the CRT monitor use this exact coordinate,
  // guaranteeing the tentacle NEVER detaches from its monitor.
  function getCarrierTip(m, f, morphC, cx, cy, breath) {
    const riseT = smoothstep(m.appearF, m.appearF + 26, f);
    const settleT = smoothstep(0.06, 0.94, morphC);
    const swayX = Math.sin(f * 0.085 + m.phase) * m.swayAmp * riseT * (1 - settleT * 0.72);
    const bobY = (Math.cos(f * 0.105 + m.phase) * 2.2 + breath * 1.8) * riseT * (1 - settleT * 0.72);

    const liftedX = lerp(m.baseX, m.liftX, riseT) + swayX;
    const liftedY = lerp(BH + 22, m.liftY, riseT) + bobY;

    const targetX = cx + m.targetDx;
    const targetY = cy + m.targetDy;

    return {
      x: lerp(liftedX, targetX, settleT),
      y: lerp(liftedY, targetY, settleT),
      riseT
    };
  }

  // Draws a long, dark, shadowy S-curving tentacle rising from the bottom abyss
  // directly into the underside of its CRT monitor (and smoothly merging into
  // the colossal Cthulhu's shadowy neck/beard as the monitor melts into an eye).
  function drawLiftingTentacle(m, f, morphC, swirlT, cx, cy, eyeX, eyeY, breath, fadeOut) {
    if (f < m.appearF || fadeOut <= 0.01) return;
    const tip = getCarrierTip(m, f, morphC, cx, cy, breath);
    if (tip.riseT <= 0.01) return;

    const steps = 46;
    const startX = lerp(m.baseX, cx + m.targetDx * 1.35, morphC * 0.55);
    const startY = BH + 14;
    // Tip attaches smoothly to the bottom cradle of the CRT, sliding right into
    // the dark socket behind the eye as the bezel dissolves.
    const endX = tip.x;
    const endY = tip.y + lerp(m.h * 0.36, 4.0, morphC);

    const swirlStrength = swirlT * 2.9;

    for (let i = 0; i <= steps; i++) {
      const t = i / steps;
      const archEnv = Math.sin(t * Math.PI); // 0 at bottom & 0 at tip -> locked to monitor!
      const sCurve = Math.sin(t * 5.0 - f * 0.095 + m.phase) * 9.5 + m.bendDir * 15.0 * (1 - morphC * 0.4);
      let x = lerp(startX, endX, t) + archEnv * sCurve;
      let y = lerp(startY, endY, t);

      if (swirlStrength > 0.001) {
        const dxS = x - eyeX;
        const dyS = y - eyeY;
        const rS = Math.hypot(dxS, dyS);
        const angS = Math.atan2(dyS, dxS) + swirlStrength * (1.3 - clamp(rS / 150, 0, 1) * 0.72);
        x = eyeX + Math.cos(angS) * rS;
        y = eyeY + Math.sin(angS) * rS;
      }

      // Thick dark shadowy base tapering up to a sturdy cradle under the screen
      const rad = lerp(10.5, 4.4, Math.pow(t, 0.78)) + breath * 0.4 * (1 - t);
      const ir = Math.ceil(rad) + 1;

      for (let dy = -ir; dy <= ir; dy++) {
        const py = Math.round(y + dy);
        if (py < 0 || py >= BH) continue;
        for (let dx = -ir; dx <= ir; dx++) {
          const px = Math.round(x + dx);
          if (px < 0 || px >= BW) continue;
          const d = Math.hypot(dx, dy);
          const idx = py * BW + px;
          if (d <= rad) {
            // Subtle rim highlight along one shadowy edge; deep black core
            const rimSide = (dx * m.bendDir) / (rad || 1);
            if (d >= rad - 1.25 && rimSide > 0.42) {
              density[idx] = lerp(density[idx], 0.72, fadeOut * 0.85);
              crisp[idx] = -1;
            } else {
              density[idx] = lerp(density[idx], 0.015, fadeOut);
              crisp[idx] = -1;
            }
          } else if (d <= rad + 1.4 && (i % 5 === 0) && (dx * m.bendDir) < -rad * 0.45 && t > 0.15 && t < 0.88) {
            addBgDensity(px, py, 0.52 * fadeOut);
          }
        }
      }
    }
  }

  // Draws the dense, breathing jungle of computer cables, ribbed conduits,
  // dangling catenary wires, and inline connector boxes around the CRT monitors.
  function drawCableJungle(f, morphC, cx, cy, breath) {
    const cableAlpha = (1 - smoothstep(0.32, 0.84, morphC)) * smoothstep(2, 22, f);
    if (cableAlpha <= 0.02) return;

    for (let cIdx = 0; cIdx < CABLE_JUNGLE.length; cIdx++) {
      const c = CABLE_JUNGLE[cIdx];
      let x0, y0, x1, y1;

      if (c.type === "link") {
        const mA = ORGANISM_CRTS[c.a];
        const mB = ORGANISM_CRTS[c.b];
        if (f < Math.min(mA.appearF, mB.appearF)) continue;
        const tipA = getCarrierTip(mA, f, morphC, cx, cy, breath);
        const tipB = getCarrierTip(mB, f, morphC, cx, cy, breath);
        x0 = tipA.x; y0 = tipA.y + mA.h * 0.32;
        x1 = tipB.x; y1 = tipB.y + mB.h * 0.32;
      } else if (c.type === "anchor") {
        const mA = ORGANISM_CRTS[c.a];
        if (f < mA.appearF) continue;
        const tipA = getCarrierTip(mA, f, morphC, cx, cy, breath);
        x0 = tipA.x; y0 = tipA.y + (c.ay < tipA.y ? -mA.h * 0.42 : mA.h * 0.36);
        x1 = c.ax;   y1 = c.ay;
      } else {
        x0 = c.x0; y0 = c.y0;
        x1 = c.x1; y1 = c.y1;
      }

      const steps = 38;
      const sway = Math.sin(f * 0.08 + c.phase) * 3.0 + breath * 1.6;
      const midX = (x0 + x1) * 0.5 + sway * 0.5;
      const midY = (y0 + y1) * 0.5 + c.sag + sway;

      for (let i = 0; i <= steps; i++) {
        const t = i / steps;
        const u = 1 - t;
        const px = Math.round(u * u * x0 + 2 * u * t * midX + t * t * x1);
        const py = Math.round(u * u * y0 + 2 * u * t * midY + t * t * y1);

        if (px < 0 || px >= BW || py < 0 || py >= BH) continue;
        if (cableAlpha < 0.92 && hash(px, py, 41 + cIdx) > cableAlpha) continue;

        if (c.thick >= 2) {
          // Dark ribbed computer conduit with bright top-edge highlight & ribbing ticks
          setBgCrisp(px, py, 0);
          setBgCrisp(px, py + 1, 0);
          const isRib = c.ribbed && ((i & 3) === 0);
          if (isRib) {
            setBgCrisp(px, py - 1, 1);
            addBgDensity(px, py + 1, 0.55 * cableAlpha);
          } else {
            addBgDensity(px, py - 1, 0.72 * cableAlpha);
          }
        } else {
          // Crisp 1-bit dangling signal wire
          if ((i & 1) === 0 || cableAlpha > 0.6) {
            addBgDensity(px, py, 0.68 * cableAlpha);
          }
          setBgCrisp(px, py + 1, 0);
        }

        // Inline ferrite bead / junction connector box midway along selected cables
        if (c.block && i === 19) {
          for (let by = -2; by <= 2; by++) {
            for (let bx = -3; bx <= 3; bx++) {
              const isEdge = Math.abs(bx) === 3 || Math.abs(by) === 2;
              setBgCrisp(px + bx, py + by, isEdge ? 1 : 0);
            }
          }
        }
      }
    }
  }

  // CRT Monitor carried directly on the tip of its shadowy lifting tentacle.
  // Detailed retro CRT casing with beveled frame, recessed curved tube, vents,
  // rotary dials, power LED, and side cable plugs. As morphC -> 1, the casing
  // melts into Cthulhu's flesh while the staring eye expands into its socket.
  function renderCarriedCRT(m, f, morphC, cx, cy, breath) {
    if (f < m.appearF) return;
    const tip = getCarrierTip(m, f, morphC, cx, cy, breath);
    if (tip.riseT <= 0.03) return;

    const { w, h, phase } = m;
    const x = Math.round(tip.x - w * 0.5);
    const y = Math.round(tip.y - h * 0.5);
    const x2 = x + w - 1;
    const y2 = y + h - 1;

    // 1. Detailed Retro CRT Casing, Recessed Glass Bezel, Vents & Rotary Dials
    const bezelAlpha = 1 - smoothstep(0.24, 0.78, morphC);
    if (bezelAlpha > 0.03) {
      const panelX = x2 - 7;
      const scrX1 = x + 3;
      const scrY1 = y + 3;
      const scrX2 = panelX - 2;
      const scrY2 = y2 - 3;

      for (let py = y; py <= y2; py++) {
        for (let px = x; px <= x2; px++) {
          if (bezelAlpha < 0.95 && hash(px, py, 19) > bezelAlpha) continue;
          // Chamfered 1px outer CRT corners for authentic retro TV chassis silhouette
          if ((px === x || px === x2) && (py === y || py === y2)) continue;

          const isOuterEdge = (px === x || px === x2 || py === y || py === y2);
          const isTopBevel  = (py === y + 1 && px > x + 1 && px < x2 - 1);
          const isLeftBevel = (px === x + 1 && py > y + 1 && py < y2 - 1);
          const isRecessedFrame =
            (px >= scrX1 - 1 && px <= scrX2 + 1 && (py === scrY1 - 1 || py === scrY2 + 1)) ||
            (py >= scrY1 - 1 && py <= scrY2 + 1 && (px === scrX1 - 1 || px === scrX2 + 1));

          if (isOuterEdge || isTopBevel) {
            setBgCrisp(px, py, 1);
          } else if (isLeftBevel || isRecessedFrame) {
            // Dithered inner bezel rim
            setBgCrisp(px, py, ((px + py) & 1) === 0 ? 1 : 0);
          } else if (px >= scrX1 && px <= scrX2 && py >= scrY1 && py <= scrY2) {
            // Subtle CRT scanline static glow inside recessed glass tube
            const scan = ((py + (f >> 1)) & 1) === 0 ? 0.14 : 0.03;
            setBgCrisp(px, py, 0);
            addBgDensity(px, py, scan * bezelAlpha);
          } else {
            setBgCrisp(px, py, 0);
          }
        }
      }

      // Top ventilation slots & side plug housings
      if (tip.riseT > 0.35 && bezelAlpha > 0.4) {
        for (let vx = x + 5; vx <= x2 - 9; vx += 3) {
          setBgCrisp(vx, y - 1, 1);
        }
        // Bottom mounting collar where the lifting tentacle grips the chassis
        for (let bx = Math.round(tip.x) - 5; bx <= Math.round(tip.x) + 5; bx++) {
          setBgCrisp(bx, y2 + 1, (bx & 1) ? 1 : 0);
        }
      }

      // Right-hand CRT control strip: 2 rotary dials, blinking power LED, speaker grille
      if (tip.riseT > 0.3 && bezelAlpha > 0.35 && panelX > x + 12) {
        drawLineBg(panelX, y + 2, panelX, y2 - 2, 1);
        // Upper rotary dial (3x3 hollow ring)
        for (let dy = 0; dy < 3; dy++) {
          for (let dx = 0; dx < 3; dx++) {
            setBgCrisp(x2 - 5 + dx, y + 4 + dy, (dx === 1 && dy === 1) ? 0 : 1);
          }
        }
        // Lower rotary dial (3x3 hollow ring)
        for (let dy = 0; dy < 3; dy++) {
          for (let dx = 0; dx < 3; dx++) {
            setBgCrisp(x2 - 5 + dx, y + 9 + dy, (dx === 1 && dy === 1) ? 0 : 1);
          }
        }
        // Blinking power LED
        if (((f + Math.floor(phase * 10)) & 7) < 5) {
          setBgCrisp(x2 - 4, y + 14, 1);
          setBgCrisp(x2 - 3, y + 14, 1);
        }
        // Horizontal speaker grille slits
        for (let sy = y + 17; sy <= y2 - 3; sy += 2) {
          drawLineBg(x2 - 5, sy, x2 - 2, sy, 1);
        }
      }
    }

    // 2. Staring Eye inside the CRT -> expands smoothly into Cthulhu's oversized level eyes
    if (tip.riseT > 0.25 && morphC < 0.96) {
      const migrateT = smoothstep(0.08, 0.95, morphC);
      const curCx = tip.x - 3.5 * (1 - migrateT);
      const curCy = tip.y;

      const srcRx = (w - 13) * 0.45;
      const srcRy = (h - 9) * 0.36;
      const dstRx = m.role === "third" ? 12.5 : (m.role === "minor" ? m.r : 18.5);
      const dstRy = m.role === "third" ? 7.8  : (m.role === "minor" ? m.r * 0.66 : 7.8);

      const rx = lerp(srcRx, dstRx, migrateT);
      const ryBase = lerp(srcRy, dstRy, migrateT);

      const blinkCycle = ((f + Math.floor(phase * 15)) % 46);
      const blinkOpen = (blinkCycle < 3 && morphC < 0.5) ? 0.16 : 1.0;
      const eyeOpen = smoothstep(m.appearF + 6, m.appearF + 16, f) * blinkOpen;
      const ry = Math.max(1.0, ryBase * eyeOpen);

      // Smoothly tilt the two primary eyes into a subtle menacing inward slant (~15°)
      const slant = m.role === "primaryL" ? (0.26 * migrateT) : (m.role === "primaryR" ? (-0.26 * migrateT) : 0);
      const cosA = Math.cos(slant);
      const sinA = Math.sin(slant);

      const lookX = Math.sin(f * 0.10 + phase) * 2.2 * (1 - migrateT * 0.45);
      const lookY = Math.cos(f * 0.08 + phase) * 0.8 * (1 - migrateT * 0.45);

      const padX = Math.ceil(rx) + 5;
      const padY = Math.ceil(ry) + 7;

      for (let py = Math.floor(curCy - padY); py <= Math.ceil(curCy + padY); py++) {
        for (let px = Math.floor(curCx - padX); px <= Math.ceil(curCx + padX); px++) {
          const lx = px - curCx;
          const ly = py - curCy;
          const u = lx * cosA + ly * sinA;
          const v = -lx * sinA + ly * cosA;
          const ex = u / rx;
          const ey = (v < 0 ? v * (1 + 0.14 * migrateT) : v) / ry;
          const eyeShape = ex * ex + ey * ey * (1 + 0.48 * ex * ex);

          if (eyeShape <= 1.0) {
            const dxI = u - lookX;
            const dyI = v - lookY;
            const distI = Math.hypot(dxI, dyI);
            const slitMask = Math.abs(dxI) < lerp(rx * 0.24, 1.85, migrateT) && Math.abs(dyI) < ry * 0.86;
            const roundPupil = distI <= Math.min(rx, ry) * 0.44;
            const inPupil = migrateT > 0.55 ? slitMask : roundPupil;

            if (inPupil) {
              const isGlint = (migrateT < 0.5) && (dxI < -0.2 && dxI > -1.8 && dyI < -0.2 && dyI > -1.8);
              setBgCrisp(px, py, isGlint ? 1 : 0);
            } else {
              setBgCrisp(px, py, 1);
            }
          } else if (eyeShape <= 1.48) {
            setBgCrisp(px, py, 0);
          }
        }
      }
    }
  }

  // Draws a deeply curving, rim-lit shadowy tentacle that rises from the bottom
  // abyss during the CRT intro and smoothly coils into Cthulhu's colossal flanks & beard.
  function drawUnifiedTendril(tn, cx, cy, f, morphC, swirlT, eyeX, eyeY, breath, fadeOut) {
    if (f < tn.startF || fadeOut <= 0.01) return;
    const riseProg = smoothstep(tn.startF, tn.startF + 30, f);
    if (riseProg <= 0.01) return;

    const steps = 44;
    const startX = lerp(tn.riseBaseX, cx + tn.rootDx, morphC);
    const startY = lerp(BH + 12, cy + tn.rootDy, morphC);

    // Smooth shortest-angle interpolation from rising angle to Cthulhu flank/beard angle
    let angDiff = tn.baseAng - tn.riseAng;
    while (angDiff > Math.PI) angDiff -= Math.PI * 2;
    while (angDiff < -Math.PI) angDiff += Math.PI * 2;
    const baseAngle = tn.riseAng + angDiff * morphC;

    const totalLen = lerp(tn.riseLen * riseProg, tn.len, morphC);
    const stepLen = totalLen / steps;
    const swirlStrength = swirlT * 2.9;

    let x = startX;
    let y = startY;
    let ang = baseAngle;

    for (let i = 0; i <= steps; i++) {
      const t = i / steps;
      const sway = Math.sin(t * tn.waves - f * tn.speed + tn.phase) * tn.sAmp;
      const archCurve = tn.arch * t * (0.45 + 0.55 * morphC);
      const curl = Math.pow(t, 2.2) * tn.tipCurl * (0.28 + 0.72 * morphC);
      ang = baseAngle + archCurve + sway + curl;

      let px0 = x;
      let py0 = y;
      if (swirlStrength > 0.001) {
        const dxS = px0 - eyeX;
        const dyS = py0 - eyeY;
        const rS = Math.hypot(dxS, dyS);
        const angS = Math.atan2(dyS, dxS) + swirlStrength * (1.3 - clamp(rS / 150, 0, 1) * 0.72);
        px0 = eyeX + Math.cos(angS) * rS;
        py0 = eyeY + Math.sin(angS) * rS;
      }

      const rad = lerp(tn.r0, tn.r1, Math.pow(t, 0.75)) + breath * 0.35 * (1 - t);
      const ir = Math.ceil(rad) + 1;
      const nx = -Math.sin(ang);
      const ny = Math.cos(ang);

      for (let dy = -ir; dy <= ir; dy++) {
        const py = Math.round(py0 + dy);
        if (py < 0 || py >= BH) continue;
        for (let dx = -ir; dx <= ir; dx++) {
          const px = Math.round(px0 + dx);
          if (px < 0 || px >= BW) continue;
          const d = Math.hypot(dx, dy);
          const idx = py * BW + px;
          if (d <= rad) {
            const sideDot = (dx * nx + dy * ny) / (rad || 1);
            if (d >= rad - 1.3 && sideDot > 0.35) {
              density[idx] = lerp(density[idx], 0.88, fadeOut * 0.9);
              crisp[idx] = -1;
            } else {
              density[idx] = lerp(density[idx], 0.015, fadeOut);
              crisp[idx] = -1;
            }
          } else if (d <= rad + 1.4 && (i % 5 === 0) && (dx * nx + dy * ny) < -rad * 0.45 && t > 0.14 && t < 0.88) {
            // Sucker highlight along inner edge
            addBgDensity(px, py, 0.62 * fadeOut);
          }
        }
      }

      // Hanging vertical ink/slime drips from undersides of coiled tentacles
      if (tn.drips && swirlT < 0.25 && t > 0.22 && t < 0.78 && (i % 7 === 0)) {
        const dripLen = 4 + Math.floor(hash(i, Math.round(tn.phase * 10), 83) * 9);
        const dxD = Math.round(px0);
        const startD = Math.round(py0 + rad);
        for (let dl = 0; dl < dripLen; dl++) {
          const dyD = startD + dl;
          if (dyD >= 0 && dyD < BH && dxD >= 0 && dxD < BW) {
            if (dl === dripLen - 1 || (dl & 1) === 0) {
              density[dyD * BW + dxD] = lerp(density[dyD * BW + dxD], 0.02, fadeOut * 0.9);
            }
          }
        }
      }

      x += Math.cos(ang) * stepLen;
      y += Math.sin(ang) * stepLen;
    }
  }

  // Iconic Enlarged Central Third Eye: opens on Cthulhu's brow, spins the 5-arm
  // tentacle spiral directly inside its iris, and dilates seamlessly to fill the screen.
  function drawThirdEyeVortex(eyeX, eyeY, rx, ry, openAmt, vortexAmt, spin, f) {
    if (openAmt <= 0.02) return;
    const curRy = Math.max(1.2, ry * openAmt);
    const minX = Math.max(0, Math.floor(eyeX - rx - 3));
    const maxX = Math.min(BW - 1, Math.ceil(eyeX + rx + 3));
    const minY = Math.max(0, Math.floor(eyeY - curRy - 3));
    const maxY = Math.min(BH - 1, Math.ceil(eyeY + curRy + 3));

    for (let y = minY; y <= maxY; y++) {
      for (let x = minX; x <= maxX; x++) {
        const nx = (x - eyeX) / rx;
        const ny = (y - eyeY) / curRy;
        const d = nx * nx + ny * ny * (1 + 0.25 * nx * nx * (1 - vortexAmt));
        if (d <= 1.0) {
          if (vortexAmt > 0.04) {
            const sp = evalTentacleSpiral(x, y, eyeX, eyeY, spin, 0.0185, f);
            density[y * BW + x] = lerp(1.0, sp, vortexAmt);
            crisp[y * BW + x] = -1;
          } else {
            const isSlit = Math.abs(x - eyeX) < 1.8 && Math.abs(y - eyeY) < curRy * 0.86;
            setBgCrisp(x, y, isSlit ? 0 : 1);
          }
        } else if (d <= 1.45 && vortexAmt < 0.88) {
          setBgCrisp(x, y, 0);
        }
      }
    }
  }

  function renderBackgroundFrame(f, launchBoost) {
    density.fill(0);
    crisp.fill(-1);

    const breath = Math.sin(f * 0.11);
    const morphC = smoothstep(48, 92, f);      // 0 = shadowy tentacles lifting CRTs, 1 = colossal Cthulhu
    const breachT = smoothstep(106, 138, f);   // 0 = Cthulhu looming, 1 = full-screen Third Eye spiral
    const creatureFade = 1 - smoothstep(126, 140, f);

    const cx = BW * 0.5;
    const cy = lerp(BH * 0.66, BH * 0.42, morphC) + breath * 1.5 * morphC;
    const eyeX = cx;
    const eyeY = lerp(cy - 19.0, BH * 0.52, breachT);
    const spinRate = 0.032 + launchBoost * 0.065;
    const spin = Math.max(0, f - 104) * spinRate;

    // 1. Horizontal Comets streaking behind the rising shadowy tentacles (Frames 0..64)
    const cometFade = 1 - smoothstep(40, 64, f);
    if (cometFade > 0.01) {
      for (let i = 0; i < COMETS.length; i++) {
        const c = COMETS[i];
        const age = f - c.delay;
        if (age < 0) continue;
        const rawX = c.startX + age * c.speed;
        const headX = ((rawX + 160) % (BW + 240)) - 60;
        const dir = c.speed >= 0 ? 1 : -1;
        for (let t = 0; t < c.length; t++) {
          const px = Math.round(headX - dir * t);
          if (px < 0 || px >= BW) continue;
          const tailFrac = 1 - t / c.length;
          if (t <= 1 && cometFade > 0.5) setBgCrisp(px, c.y, 1);
          else addBgDensity(px, c.y, Math.pow(tailFrac, 1.55) * cometFade * 0.85);
        }
      }
    }

    // 2. Atmospheric Abyssal Backlight silhouettes the dark shadowy tentacles & giant head
    const auraStrength = (0.34 + 0.66 * morphC) * creatureFade;
    if (auraStrength > 0.01) {
      for (let y = 0; y < BH; y++) {
        const ny = y / BH;
        const horizonGlow = Math.exp(-Math.pow((ny - 0.52) * 1.95, 2)) * (0.46 + breath * 0.04);
        const mistFlow = Math.sin(y * 0.14 - f * 0.07) * 0.05;
        for (let x = 0; x < BW; x++) {
          const dAura = Math.hypot((x - cx) / 145, (y - (cy + 10)) / (BH * 0.78));
          const aura = dAura < 1 ? Math.pow(1 - dAura, 1.2) * 0.54 : 0;
          addBgDensity(x, y, (aura + horizonGlow + mistFlow) * auraStrength);
        }
      }
    }

    // 3. Background Shadowy Rising / Coiling Tentacles (Layer 0)
    if (creatureFade > 0.01) {
      for (let i = 0; i < ORGANISM_TENDRILS.length; i++) {
        if (ORGANISM_TENDRILS[i].layer === 0) {
          drawUnifiedTendril(ORGANISM_TENDRILS[i], cx, cy, f, morphC, breachT, eyeX, eyeY, breath, creatureFade);
        }
      }
    }

    // 4. Shadowy Lifting Tentacles (continuously attached to every CRT monitor)
    if (creatureFade > 0.01) {
      for (let i = 0; i < ORGANISM_CRTS.length; i++) {
        drawLiftingTentacle(ORGANISM_CRTS[i], f, morphC, breachT, cx, cy, eyeX, eyeY, breath, creatureFade);
      }
    }

    // 4B. Dense Breathing Computer Cable Jungle (sagging wires, ribbed conduits & inline blocks)
    if (morphC < 0.86) {
      drawCableJungle(f, morphC, cx, cy, breath);
    }

    // 5. Enlarged, Overpowering Colossal Cthulhu Face, Cranium & Brow Ridge
    const bodyPresence = smoothstep(50, 88, f) * creatureFade;
    if (bodyPresence > 0.01) {
      const swirlStrength = breachT * 2.9;
      for (let y = 0; y < BH; y++) {
        for (let x = 0; x < BW; x++) {
          let sx = x;
          let sy = y;
          if (swirlStrength > 0.001) {
            const dxS = x - eyeX;
            const dyS = y - eyeY;
            const rS = Math.hypot(dxS, dyS);
            const angS = Math.atan2(dyS, dxS) + swirlStrength * (1.3 - clamp(rS / 150, 0, 1) * 0.72);
            sx = eyeX + Math.cos(angS) * rS;
            sy = eyeY + Math.sin(angS) * rS;
          }

          const dy = sy - cy;
          if (dy < -72 || dy > 52) continue;
          const dx = sx - cx;
          const ax = Math.abs(dx);
          if (ax > 82) continue;

          // Massive bulbous cephalopod cranium (~116px wide, towering overhead)
          let halfW = 0;
          if (dy < 0) {
            const nt = clamp(-dy / 66, 0, 1);
            halfW = (54 + breath * 1.4) * Math.sqrt(Math.max(0, 1 - nt * nt)) + Math.sin(nt * Math.PI) * 11.5;
          } else {
            const nt = clamp(dy / 48, 0, 1);
            halfW = (54 + breath * 1.4) * (1 - nt * 0.22);
          }

          const lobeWave = Math.sin(dy * 0.17 + ax * 0.06) * 3.0;
          const totalW = halfW + lobeWave;
          const idx = y * BW + x;

          if (ax <= totalW) {
            const edgeDist = totalW - ax;
            const topDist = dy + 66;
            if (edgeDist < 2.6 || (topDist < 3.4 && ax < 44)) {
              // Stark pixel-art rim light along the colossal cranium silhouette
              density[idx] = lerp(density[idx], 0.94, bodyPresence * 0.92);
            } else if (edgeDist < 6.5 && dy < -10 && ((Math.round(dy) & 3) === 0)) {
              // Ribbed cranial folds along the temples
              density[idx] = lerp(density[idx], 0.45, bodyPresence * 0.7);
            } else {
              density[idx] = lerp(density[idx], 0.012, bodyPresence);
              crisp[idx] = -1;
            }
          }
        }
      }
    }

    // 6. Midground & Foreground Coiling Shadowy Tentacles (Layers 1 & 2)
    if (creatureFade > 0.01) {
      for (let pass = 1; pass <= 2; pass++) {
        for (let i = 0; i < ORGANISM_TENDRILS.length; i++) {
          if (ORGANISM_TENDRILS[i].layer === pass) {
            drawUnifiedTendril(ORGANISM_TENDRILS[i], cx, cy, f, morphC, breachT, eyeX, eyeY, breath, creatureFade);
          }
        }
      }
    }

    // 7. Carried CRT Monitors (attached to lifting tentacles -> melting into enlarged eyes)
    if (morphC < 0.96) {
      for (let i = 0; i < ORGANISM_CRTS.length; i++) {
        renderCarriedCRT(ORGANISM_CRTS[i], f, morphC, cx, cy, breath);
      }
    }

    // 8. Settled Oversized Cthulhu Eyes + Iconic Massive Third Eye Morph into Spiral
    if (morphC >= 0.92 && f < 138) {
      const sideFade = smoothstep(0.92, 0.98, morphC) * (1 - smoothstep(108, 124, f));
      const pupilDrift = Math.sin(f * 0.08) * 2.0;

      if (sideFade > 0.03) {
        // Huge slightly slanted, menacing primary eyes (\ /) with stark vertical slit pupils
        for (const side of [-1, 1]) {
          const ex = cx + side * 28.0;
          const ey = cy + 5.0;
          const rx = 18.5;
          const ry = Math.max(1.2, 7.6 * sideFade);
          const slant = -side * 0.26; // Subtle ~15° inward menacing slant
          const cosA = Math.cos(slant);
          const sinA = Math.sin(slant);

          for (let py = Math.floor(ey - 15); py <= Math.ceil(ey + 15); py++) {
            for (let px = Math.floor(ex - 23); px <= Math.ceil(ex + 23); px++) {
              const lx = px - ex;
              const ly = py - ey;
              const u = lx * cosA + ly * sinA;
              const v = -lx * sinA + ly * cosA;
              const nx = u / rx;
              const ny = (v < 0 ? v * 1.14 : v) / ry;
              const d = nx * nx + ny * ny * (1 + 0.48 * nx * nx);
              if (d <= 1.0) {
                const isSlit = Math.abs(u - pupilDrift * 0.55) < 1.85 && Math.abs(v) < ry * 0.86;
                setBgCrisp(px, py, isSlit ? 0 : 1);
              } else if (d <= 2.15) {
                const glow = (1 - (d - 1.0) / 1.15) * 0.54 * sideFade;
                addBgDensity(px, py, glow);
              }
            }
          }
        }

        // Enlarged secondary temple & brow eyes
        for (let i = 0; i < ORGANISM_CRTS.length; i++) {
          const m = ORGANISM_CRTS[i];
          if (m.role !== "minor") continue;
          const ex = cx + m.targetDx;
          const ey = cy + m.targetDy;
          const rx = m.r;
          const ry = Math.max(1.0, m.r * 0.66 * sideFade);
          for (let py = Math.floor(ey - ry - 1); py <= Math.ceil(ey + ry + 1); py++) {
            for (let px = Math.floor(ex - rx - 1); px <= Math.ceil(ex + rx + 1); px++) {
              const d = Math.pow((px - ex) / rx, 2) + Math.pow((py - ey) / ry, 2);
              if (d <= 1.0) {
                const isSlit = Math.abs(px - (ex + pupilDrift * 0.4)) < 1.05 && Math.abs(py - ey) < ry * 0.85;
                setBgCrisp(px, py, isSlit ? 0 : 1);
              } else if (d <= 1.55) {
                setBgCrisp(px, py, 0);
              }
            }
          }
        }
      }

      // Massive Third Eye opens, spins the 5-arm tentacle spiral inside its iris, and dilates to fill screen
      const thirdOpen = smoothstep(0.92, 0.98, morphC);
      const dilateRx = lerp(12.5, 185, Math.pow(breachT, 1.55));
      const dilateRy = lerp(7.8,  185, Math.pow(breachT, 1.55));
      const vortexAmt = smoothstep(104, 122, f);
      drawThirdEyeVortex(eyeX, eyeY, dilateRx, dilateRy, thirdOpen, vortexAmt, spin, f);
    }

    // 9. Ambient 5-Arm Organic Tentacle Spiral (Seamless handoff from dilated Third Eye)
    const spiralFull = smoothstep(130, 142, f);
    if (spiralFull > 0.01) {
      const twist = 0.0185;
      const scx = BW * 0.5;
      const scy = BH * 0.52;
      const ambientCalm = lerp(0.96, 0.58 + launchBoost * 0.35, smoothstep(140, 176, f));
      for (let y = 0; y < BH; y++) {
        for (let x = 0; x < BW; x++) {
          const sp = evalTentacleSpiral(x, y, scx, scy, spin, twist, f) * ambientCalm;
          const idx = y * BW + x;
          density[idx] = lerp(density[idx], sp, spiralFull);
          if (spiralFull > 0.85) crisp[idx] = -1;
        }
      }
    }

    // 10. Quantize to Strict 1-Bit (4x4 Bayer Ordered Dither)
    for (let y = 0; y < BH; y++) {
      const bRow = BAYER4[y & 3];
      const rowOff = y * BW;
      for (let x = 0; x < BW; x++) {
        const idx = rowOff + x;
        const c = crisp[idx];
        if (c !== -1) fbRaw[idx] = c;
        else fbRaw[idx] = density[idx] > ((bRow[x & 3] + 0.5) / 16) ? 1 : 0;
      }
    }

    // 11. Subtle 4-Row VHS Tracking Band (±1..4px horizontal shear, zero snow)
    if (state.vhsFx) {
      const bandTop = Math.floor((f * 0.65) % (BH + 16)) - 8;
      const bandHeight = 4;
      for (let y = 0; y < BH; y++) {
        const rowOff = y * BW;
        let shiftX = 0;
        if (y >= bandTop && y < bandTop + bandHeight) {
          const mag = 1 + Math.floor(hash(y, f, 517) * 4);
          const dir = hash(y, f, 919) > 0.5 ? 1 : -1;
          shiftX = dir * mag;
        }
        if (shiftX === 0) {
          for (let x = 0; x < BW; x++) fbOut[rowOff + x] = fbRaw[rowOff + x];
        } else {
          for (let x = 0; x < BW; x++) {
            let sx = (x - shiftX) % BW;
            if (sx < 0) sx += BW;
            fbOut[rowOff + x] = fbRaw[rowOff + sx];
          }
        }
      }
    } else {
      fbOut.set(fbRaw);
    }
  }

  function computeCargoY(f, startF, landF, startY, restY) {
    if (f < startF) return startY;
    if (f <= landF) {
      const t = (f - startF) / (landF - startF);
      return lerp(startY, restY, t * t * t);
    }
    const post = f - landF;
    if (post < 6) {
      return restY - Math.sin((post / 6) * Math.PI) * 3.0;
    }
    if (post < 10) {
      return restY - Math.sin(((post - 6) / 4) * Math.PI) * 1.1;
    }
    return restY;
  }

  const BOOT_LINES = [
    { f: 6,   text: "READY." },
    { f: 16,  text: 'LOAD "FEVERDREAM",8,1', typed: true, duration: 24 },
    { f: 44,  text: "" },
    { f: 46,  text: "SEARCHING FOR FEVERDREAM" },
    { f: 62,  text: "LOADING" },
    { f: 78,  text: "SUB. SAMPLER. KIT. STEPS. CLIPS." },
    { f: 96,  text: "READY." }
  ];

  // The picture for frame f, BW dots across and h down, as a canvas: dark dots in `off`, lit ones in `on` ([r, g, b]).
  // It is worked out again only when the frame, its height or its colours change.
  let cvs = null, ctx = null, img = null, lastKey = "";
  function background(f, launchBoost, h, off, on) {
    h = clamp(h | 0, 100, 240);
    if (!cvs || h !== BH) {
      BH = h;
      density = new Float32Array(BW * BH); crisp = new Int8Array(BW * BH); fbRaw = new Uint8Array(BW * BH); fbOut = new Uint8Array(BW * BH);
      rebuildSceneLayout();
      cvs = document.createElement("canvas"); cvs.width = BW; cvs.height = BH;
      ctx = cvs.getContext("2d", { alpha: false }); img = ctx.createImageData(BW, BH);
      lastKey = "";
    }
    const key = f + "/" + launchBoost + "/" + off + "/" + on;
    if (key !== lastKey) {
      lastKey = key;
      renderBackgroundFrame(f, launchBoost);
      const data = img.data;
      for (let i = 0; i < BW * BH; i++) {
        const c = fbOut[i] ? on : off, at = i << 2;
        data[at] = c[0]; data[at + 1] = c[1]; data[at + 2] = c[2]; data[at + 3] = 255;
      }
      ctx.putImageData(img, 0, 0);
    }
    return cvs;
  }
  return { BW, background, FONT: FONT_SHARP, LINES: BOOT_LINES, cargoY: computeCargoY, hash, clamp, lerp };
}
