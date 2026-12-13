# FM, PLUCK, SUB and DRUM after the review: notes for the build

Pictures, in this folder at 2x: `<name>-before.png` (today) and `<name>-after.png` (to build) for fm, pluck, sub and
drum; `00-all-before-and-after.png` is all eight on one sheet. Drawn by `render/gen.py`; exact positions are in that
script, in dots. DRUM has no picture on the site, so both of its are drawn from `drawDrum()` in `web/js/main.js`
and may differ from the page in small things. A lime bar marks what is new; it is mark-up and is not built.
Every device stays 156 dots tall.

Decided by the owner on 12 Dec 2026 (`docs/reviews/DECISIONS.md`): FM folded into FM TONE; PLUCK a hard key
brighter and the second string spread for stereo; SUB a stereo spread, a filter that can ring, an LFO a voice; DRUM
a click and a sweep that can go up. **Approved as drawn by the owner on 13 Dec 2026**, what is marked PROPOSED and the four answers at the end included.

## FM (`fm`), review 5 of 10: RETIRED

- FM leaves the lists of instruments. FM TONE's panel does not change.
- An old project's FM opens as FM TONE set to sound the same: FM's two modulators and carrier as FM TONE's stack
  (B2 into B1 into C), its ratios, indexes, index envelope, feedback, vibrato, amp envelope, velocity and level
  carried over. FM's own sounds become sounds of FM TONE under the same names.
- PROPOSED, the test of "the same": each of FM's sounds played as FM and as the FM TONE it opens as, three notes
  (C2, C4, C6) at two strengths; the difference at least 40 dB under the sound. A sound that cannot be brought that
  close comes back as a question with its number, and FM is not retired until then.
- Locks, lanes, macros and mappings on FM's values follow them to FM TONE's, as the retired effects' did
  (docs/M0-AUDIT.md 175b).

## PLUCK (`pluck`), review 6 of 10

- **WIDTH**, after DETUNE: how far the second string sits from the first across the two sides. At 0 both are in
  the middle (today). It does nothing while UNISON is 0, and is drawn dim then.
- **V>TONE**, after VEL: how much a hard key brightens the pick. At 0 a hard key is only louder (today).
- An old project and the five sounds PLUCK comes with keep WIDTH 0 and V>TONE 0. PROPOSED: INIT, and a new PLUCK,
  have both at 50 %.
- The device is 92 dots wider (396): the string's picture takes the width.

## SUB (`sub`), review 6 of 10

- **SPREAD**, after LEVEL in OSC: the two oscillators apart across the two sides, the sub and noise in the middle.
  At 0 it is as today.
- **RESO rings**: its last tenth is marked red on its arc, as TAPE ECHO's FEEDBACK is, and there the filter rings by
  itself at its cutoff. Below the mark it is as today, so no saved sound changes unless its RESO was over 90 %.
  (The builder reports which of the four sounds, if any, are.)
- **EACH KEY**, a button under the LFO's knobs: on, every key has its own LFO, begun when the key goes down; off,
  one LFO for all (today). Old projects and the four sounds open with it off.
- The panel is no wider.

## DRUM (`drum`), review 5.5 of 10

- **SWEEP: DOWN / UP**, one bar of two parts under WAVE. UP: the pitch starts under the note and rises to it over
  the sweep's time, as far as the sweep's amount (up to four octaves). The picture's pitch line rises. Old projects
  and the eight sounds open at DOWN.
- **CLICK**, a fourth knob after PAN: a click at the very start of the hit, from none to loud. It is drawn in SHAPE
  as a thin white bar at the left, as tall as it is loud. At 0 the hit is as today.
- The panel is no wider.

## Answered by the owner, 13 Dec 2026

1. PLUCK gets the two knobs and grows by 92 dots.
2. SUB's EACH KEY: each key's LFO begins when its key goes down.
3. DRUM's CLICK is one knob, with no tone of its own.
4. FM: "the same sound" is a difference at least 40 dB under the sound, measured on each of FM's sounds. A sound
   that misses comes back to the owner before FM is retired.
