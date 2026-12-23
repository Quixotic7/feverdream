// SPDX-License-Identifier: MPL-2.0
// BRACKISH's values, as the engine's own table would hold them (core/device.h, fd_valdesc): an id, a name that is said, a label
// of at most ten capitals, a kind, a range, where it starts. 33 of them, any of which a step can lock: four pages of
// eight on the Move, a knob each, and ON HIT on a fifth. The same table draws the rack, the large view and the Move's screen.
export const MATERIAL = ["GLASS", "STEEL", "CLAY", "WOOD", "SKIN"], LIQUID = ["WATER", "HONEY", "MERCURY", "LAVA"], STONES = ["PEBBLES", "MARBLES", "COINS", "BELLS"];
export const CREATURE = ["NONE", "GOLDFISH", "MINNOWS", "JELLYFISH", "CRAB", "EEL", "WHALE", "ANGLERFISH", "TARDIGRADE", "AXOLOTL"], NOTES = ["GLASS", "CHORD", "SCALE"];
export const LIVES = [                                   // what each of them does, said in the Info box when it is chosen
  "Nobody lives here.", "Takes fright and knocks on the glass, faster the more it is scared. A plucked melody.", "A shoal that turns together: quick little runs up and down the scale.", "Squeezes and rises. Each squeeze is a slow swell of the tank itself.",
  "Walks the floor on hard feet. Dry ticks, and a louder one where it turns round.", "Lets go a spark when it touches the glass: a short, bright zap.", "Drifts and sings: one long note that glides to its pitch.",
  "Swings its lamp three times, high and soft. Then it bites: a deep thump.", "Walks up the wall and down again, a note a step, sixteen steps. Ice does not stop it.", "Swims up and sings to you. Each call comes back louder, as its legs do."];
export const MOTION = ["STILL", "SWAY", "SWING", "BOUNCE", "LAUNCH", "TUMBLE", "ROLL", "ORBIT", "VORTEX", "SHAKE", "CAPSIZE", "FLOAT"];
export const BEATS = [1, 4, 2, 2, 4, 4, 4, 4, 1, 1, 8, 8], SPEED = [4, 2, 1, 0.5, 0.25];      // how many beats one movement takes; SPEED makes it longer or shorter
export const GRID = ["FREE", "1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4"], GRIDB = [0, 1 / 8, 1 / 6, 1 / 4, 1 / 3, 1 / 2, 1];
export const RTIME = ["1/32", "1/16T", "1/16", "1/8T", "1/8", "1/4"], RTIMEB = [1 / 8, 1 / 6, 1 / 4, 1 / 3, 1 / 2, 1];
export const ONHIT = ["OFF", "NUDGE", "DICE", "UNDO"];
export const PAGES = ["TANK", "WATER", "MOTION", "LIFE", "DICE"];
export const HUE = { tank: "#4bd26b", hand: "#f2d22e", water: "#2cc6d2", ear: "#eae6d4", motion: "#f25fa7", stones: "#f25fa7", life: "#f07a28", out: "#9aa1b5" };
const pct = (v) => Math.round(v * 100) + "%", near = (names) => (v) => { const p = v * (names.length - 1), i = Math.round(p), d = Math.round((p - i) * 100); return names[i] + (Math.abs(d) < 6 ? "" : d > 0 ? "+" : "-"); };
const heat = (v) => v < 0.03 ? "FROZEN" : v < 0.3 ? "ICY" : v < 0.44 ? "COLD" : v < 0.56 ? "ROOM" : v < 0.75 ? "WARM" : v < 0.93 ? "HOT" : "BOILING";
const long = (b) => b >= 4 ? b / 4 + (b > 4 ? " BARS" : " BAR") : b >= 1 ? b + (b > 1 ? " BEATS" : " BEAT") : "1/" + Math.round(4 / b);
const C = (key, name, label, def, part, info, say = pct) => ({ key, name, label, def, part, info, say, kind: "cont", min: 0, max: 1 });
const W = (key, name, label, def, part, info, words) => ({ key, name, label, def, part, info, words, say: (v) => words[v], kind: "choice", min: 0, max: words.length - 1 });
const N = (key, name, label, def, part, info, min, max, say = String) => ({ key, name, label, def, part, info, say, kind: "int", min, max });
export const VALUES = [
  // ---- TANK: what is struck, and with what
  C("shape", "Shape", "SHAPE", 0.25, "tank", "Pull the tank's corner. A pipe, a bowl, a bell, a dish, a slab, and bells nobody has cast between them.", near(["TUBE", "BOWL", "BELL", "DISH", "SLAB"])),
  W("material", "Material", "MATERIAL", 0, "tank", "Glass and steel ring on, clay and wood knock, a skin drops in pitch like a drum.", MATERIAL),
  C("ring", "Ring", "RING", 0.55, "tank", "How long it rings: from a tick to half a minute."),
  C("damp", "Damp", "DAMP", 0.35, "tank", "How fast a hand stops it once the note is let go."),
  C("crack", "Crack", "CRACK", 0, "tank", "Cracks the tank. A little is warmth, more is buzz, all of it is a broken amplifier."),
  C("hard", "Hardness", "HARD", 0.42, "hand", "What strikes it: a finger, a mallet, a stick, a nail.", (v) => v < 0.2 ? "FINGER" : v < 0.5 ? "MALLET" : v < 0.8 ? "STICK" : "NAIL"),
  C("rub", "Rub", "RUB", 0, "hand", "A wet finger round the rim: a pad for as long as the note. Pressing a pad harder rubs harder."),
  C("rain", "Rain", "RAIN", 0, "hand", "Drops fall on the tank while the note is held: a few drips, or a downpour."),
  // ---- WATER: what is in it, and where it is heard from
  C("water", "Water", "WATER", 0.45, "water", "Drag the surface. More is duller and shorter, and bends further. The note stays in tune."),
  W("liquid", "Liquid", "LIQUID", 0, "water", "Honey is slow and deep, mercury pulls the overtones apart, lava plops and growls.", LIQUID),
  C("heat", "Heat", "HEAT", 0.5, "water", "Left freezes it: the ring goes on and on. Right boils it: bubbles play the scale.", heat),
  C("slosh", "Slosh", "SLOSH", 0.35, "water", "How far the wave bends the note."),
  C("splash", "Splash", "SPLASH", 0.3, "water", "How much of the water is heard: spray, wash and falling drops."),
  C("earx", "Ear across", "EAR X", 0.97, "ear", "Drag the ear. Across, it picks which overtones reach it.", (v) => v < 0.44 ? "L" + Math.round((0.5 - v) * 200) : v > 0.56 ? "R" + Math.round((v - 0.5) * 200) : "MIDDLE"),
  C("eary", "Ear height", "EAR Y", 0.86, "ear", "Drag the ear. Above water is bright, below is muffled. At the waterline every wave ducks it."),
  C("focus", "Focus", "FOCUS", 0.3, "ear", "How narrowly the ear hears under water. All the way up it whistles as the wave passes."),
  // ---- MOTION: what moves the tank, and what is loose in it
  W("motion", "Motion", "MOTION", 2, "motion", "How the tank moves. A tap is one movement, a held note repeats it, always in time.", MOTION),
  C("force", "Force", "FORCE", 0.6, "motion", "How far it moves, and how hard things hit."),
  N("speed", "Speed", "SPEED", 2, "motion", "How long one movement takes, in beats.", 0, 4, (v, V) => long(BEATS[V ? V.motion : 2] * SPEED[v])),
  C("tilt", "Tilt", "TILT", 0.5, "motion", "Leans the tank. The water runs, the note bends, the stones slide over in time.", (v) => Math.abs(v - 0.5) < 0.02 ? "LEVEL" : (v < 0.5 ? "L" : "R") + Math.round(Math.abs(v - 0.5) * 200)),
  W("stones", "Stones", "STONES", 0, "stones", "What is loose in the tank. Each knocks exactly when you see it land.", STONES),
  N("many", "How many", "MANY", 3, "stones", "How many are loose. Past three they land in pairs.", 0, 6),
  N("ripple", "Ripple", "RIPPLE", 0, "motion", "A strike runs on to the next tanks, up the scale or down it.", -7, 7, (v) => v ? (v > 0 ? "UP " : "DOWN ") + Math.abs(v) : "OFF"),
  W("rtime", "Ripple time", "R TIME", 2, "motion", "How long the ripple takes from one tank to the next.", RTIME),
  // ---- LIFE: what lives in it, and how all of it is tuned
  W("creature", "Creature", "CREATURE", 1, "life", "What lives in every tank, and so what melody it plays by itself.", CREATURE),
  N("count", "Count", "COUNT", 1, "life", "How many live in each tank.", 0, 6),
  C("nerves", "Nerves", "NERVES", 0.5, "life", "How easily they take fright, and how long it lasts."),
  W("notes", "Notes", "NOTES", 2, "life", "What the knocks may play: the glass's own overtones, the chord you hold, or the scale.", NOTES),
  W("grid", "Grid", "GRID", 0, "life", "When creatures and bubbles may knock: freely, or on a line of the grid.", GRID),
  N("octave", "Octave", "OCTAVE", 0, "out", "Moves the whole tank down for bass or up for bells.", -2, 2, (v) => (v > 0 ? "+" : "") + v),
  C("spread", "Spread", "SPREAD", 0.6, "out", "How wide the tanks stand."),
  C("level", "Level", "LEVEL", 0.6, "out", "How loud it is."),
  // ---- DICE: what a note does to the sound before it is heard
  W("onhit", "On hit", "ON HIT", 0, "life", "What each note does first: nudge the sound, throw the dice, or take one back. Made for locking on a step. STOP brings your own sound back.", ONHIT),
];
VALUES.forEach((q, i) => { q.id = i; q.page = i >> 3; });
export const BY = Object.fromEntries(VALUES.map((q) => [q.key, q])), DEF = Object.fromEntries(VALUES.map((q) => [q.key, q.def]));
export const norm = (q, v) => (v - q.min) / (q.max - q.min), fromNorm = (q, u) => { const v = q.min + Math.max(0, Math.min(1, u)) * (q.max - q.min); return q.kind === "cont" ? v : Math.round(v); };
export const NOTE = ["C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"], noteName = (n) => NOTE[n % 12] + (Math.floor(n / 12) - 2);      // (C3 is 60, as Live and Fever Dream name it)

// ---- clips to turn the knobs against: [step, notes, how long, how hard]
export const CLIPS = [
  { name: "CHORDS", bpm: 92, n: [[0, [57, 60, 64, 67], 7, 100], [8, [53, 57, 60, 64], 5, 92], [14, [55, 59, 62], 2, 80]] },
  { name: "RIFF", bpm: 104, n: [[0, [69], 1, 110], [2, [72], 1, 84], [3, [76], 1, 96], [6, [74], 2, 104], [8, [69], 1, 84], [10, [67], 1, 100], [11, [69], 1, 76], [13, [64], 2, 108], [15, [62], 1, 72]] },
  { name: "BASS", bpm: 112, n: [[0, [45], 2, 118], [3, [45], 1, 86], [6, [48], 2, 104], [8, [45], 1, 112], [10, [52], 1, 90], [11, [50], 2, 104], [14, [43], 2, 110]] },
  { name: "BEAT", bpm: 118, n: [[0, [48], 1, 124], [2, [72], 1, 62], [4, [60, 67], 1, 112], [6, [72], 1, 78], [7, [48], 1, 92], [8, [48], 1, 116], [10, [74], 1, 70], [11, [72], 1, 54], [12, [60, 67], 1, 118], [14, [72], 1, 84], [15, [64], 1, 66]] },
  { name: "DRONE", bpm: 84, n: [[0, [57, 64], 15, 96]] },
  { name: "ROULETTE", bpm: 104, n: [[0, [57], 2, 112], [3, [64], 1, 84], [4, [69], 2, 104], [7, [67], 1, 80], [8, [57], 2, 110], [11, [64], 1, 84], [12, [72], 2, 104], [14, [67], 1, 88]], l: { 0: { onhit: 2 }, 4: { onhit: 1 }, 8: { onhit: 2 }, 12: { onhit: 3 } } },
];
// ---- presets: each a different instrument from the same tank. Only what differs from a fresh one
export const PRESETS = [
  { name: "FISHBOWL", clip: 1, v: { level: 0.64 } },
  { name: "GLASS CHOIR", clip: 0, v: { shape: 0.12, rub: 0.85, hard: 0.2, water: 0.5, slosh: 0.42, eary: 0.5, earx: 0.96, focus: 0.45, motion: 1, force: 0.75, speed: 1, many: 0, creature: 3, count: 2, ring: 0.6, damp: 0.2, splash: 0.12, spread: 0.9, level: 0.63 } },
  { name: "HONEY BASS", clip: 2, v: { shape: 0.04, material: 1, liquid: 1, water: 0.7, octave: -1, rub: 0.35, hard: 0.5, crack: 0.34, ring: 0.42, damp: 0.7, slosh: 0.3, eary: 0.62, focus: 0.7, motion: 9, force: 0.3, many: 0, creature: 0, splash: 0, spread: 0.2, level: 0.68 } },
  { name: "TIN CAN BAND", clip: 3, v: { shape: 0.62, material: 1, ring: 0.2, damp: 0.75, hard: 0.85, water: 0.2, motion: 6, force: 0.85, stones: 2, many: 5, creature: 4, count: 2, grid: 3, slosh: 0.15, splash: 0.2, level: 0.64 } },
  { name: "RAIN ROOM", clip: 4, v: { shape: 0.4, material: 0, rain: 0.62, rub: 0.15, ring: 0.7, damp: 0.15, water: 0.35, motion: 11, force: 0.6, stones: 1, many: 2, creature: 0, eary: 0.75, spread: 1, splash: 0.4, level: 0.57 } },
  { name: "ICE BELLS", clip: 1, v: { shape: 0.5, heat: 0.08, ring: 0.62, damp: 0.1, hard: 0.45, octave: 1, water: 0.6, ripple: 4, rtime: 2, motion: 0, stones: 3, many: 3, creature: 0, spread: 0.9, level: 0.7 } },
  { name: "KETTLE", clip: 0, v: { shape: 0.2, material: 2, heat: 0.96, grid: 3, water: 0.55, rub: 0.25, eary: 0.6, focus: 0.5, motion: 9, force: 0.35, speed: 1, many: 0, creature: 0, splash: 0.35, level: 0.8 } },
  { name: "SKIN DIVER", clip: 3, v: { shape: 0.72, material: 4, octave: -1, ring: 0.5, damp: 0.6, hard: 0.55, water: 0.65, slosh: 0.7, motion: 3, force: 0.8, speed: 3, stones: 0, many: 3, creature: 2, grid: 1, splash: 0.4, level: 0.7 } },
  { name: "MERCURY SEVEN", clip: 1, v: { shape: 0.85, liquid: 2, material: 1, water: 0.72, eary: 0.66, earx: 0.8, focus: 0.85, slosh: 0.5, motion: 7, force: 0.7, stones: 1, many: 3, creature: 0, ring: 0.5, damp: 0.4, level: 0.95 } },
  { name: "EEL FARM", clip: 2, v: { shape: 0.3, material: 1, crack: 0.55, creature: 5, count: 3, nerves: 0.8, grid: 3, motion: 8, force: 0.6, many: 2, stones: 2, water: 0.5, ring: 0.35, damp: 0.6, level: 0.63 } },
  { name: "WHALE SONG", clip: 4, v: { shape: 0.1, rub: 0.55, octave: -1, creature: 6, count: 3, nerves: 0.7, water: 0.8, eary: 0.8, focus: 0.35, motion: 11, force: 0.7, many: 0, ring: 0.8, damp: 0.1, slosh: 0.6, spread: 1, level: 0.7 } },
  { name: "BROKEN VASE", clip: 4, v: { shape: 0.95, crack: 0.8, material: 0, motion: 10, force: 1, speed: 3, stones: 2, many: 6, hard: 0.9, water: 0.25, splash: 0.6, creature: 0, ring: 0.5, focus: 0.6, eary: 0.4, level: 0.58 } },
  { name: "LAVA LAMP", clip: 0, v: { shape: 0.15, liquid: 3, material: 2, heat: 0.8, octave: -1, rub: 0.7, water: 0.75, slosh: 0.55, eary: 0.7, focus: 0.7, crack: 0.25, motion: 2, speed: 0, force: 0.8, many: 0, creature: 3, ring: 0.6, level: 0.68 } },
  { name: "DEEP LURE", clip: 0, v: { shape: 0.4, material: 0, creature: 7, count: 2, nerves: 0.75, grid: 3, water: 0.85, eary: 0.62, focus: 0.45, motion: 11, force: 0.45, many: 0, ring: 0.62, damp: 0.25, octave: 0, rub: 0.25, spread: 0.9, level: 0.58 } },
  { name: "WATER BEAR", clip: 2, v: { shape: 0.3, material: 3, creature: 8, count: 2, nerves: 0.85, grid: 3, heat: 0.12, water: 0.6, motion: 0, many: 0, ring: 0.45, damp: 0.6, hard: 0.35, octave: 0, spread: 0.8, level: 0.63 } },
  { name: "AXOLOTL CHOIR", clip: 4, v: { shape: 0.1, material: 0, creature: 9, count: 3, nerves: 0.7, grid: 5, water: 0.75, eary: 0.8, focus: 0.3, rub: 0.4, motion: 1, force: 0.5, many: 0, ring: 0.7, damp: 0.15, notes: 2, spread: 1, level: 0.72 } },
  { name: "MUSIC BOX", clip: 1, v: { shape: 0.55, material: 1, octave: 1, ring: 0.4, hard: 0.7, water: 0.1, motion: 5, force: 0.5, speed: 3, stones: 3, many: 3, creature: 0, slosh: 0.1, ripple: 2, rtime: 4, level: 0.72 } },
];
export const preset = (i) => ({ ...DEF, ...PRESETS[i].v });
export const clipSteps = (i) => { const s = Array.from({ length: 16 }, () => null); for (const [at, n, len, vel] of CLIPS[i].n) s[at] = { n, len, vel, on: true, lock: null }; for (const [at, lock] of Object.entries(CLIPS[i].l || {})) (s[at] = s[at] || { n: [], len: 1, vel: 100, on: true }).lock = { ...lock }; return s; };
