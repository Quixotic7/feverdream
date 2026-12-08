# HARMONOSCOPE, CHORD's modes, CHANCE as a tab

The approved board: `design/site/chord-view/index.html` (artifact "Feverdream: HARMONOSCOPE"). Decided with the
owner on 7 December 2026. This file is the build's checklist; the board is the picture.

## HARMONOSCOPE (a new MIDI effect)

- Changes no note: every note goes through as it came. It names the chord the notes make.
- What sounds is the notes held, plus notes begun within 300 ms of each other (an arpeggio is named as it builds).
  The chord is the fullest of that: it grows as notes are added and stays whole as they are let go one by one. It
  ends when nothing sounds, or when a note comes that it lacks while one of its own has gone; an ended chord of two
  notes or more goes into the history (never a half-built or half-released one). It is said once it has stood
  250 ms (the owner's report, 7 December 2026: halves filled the history and HOLD kept only the last note).
- Read in the project's key (the page's top bar; P.root, P.scale).
- Values: FORMAT (NAME, NOTES, DEGREES, ROMAN, SOLFEGE), HOLD (on by default: the last chord stays shown after the
  keys are let go, until the next; off: it clears when the notes end), DO (MOVABLE, FIXED; shown only while FORMAT is
  SOLFEGE), HISTORY (0 now, 1 to 15 back), CHANCE (its tab).
- Names in the page's 5x7 face, which has small letters: Cmaj, Cm9, A♭maj7♯11, Dm7♭5, G7♭9, E♭maj/B♭ (a major triad
  is "maj", so it is not read as a single note). History chips use a
  short form (A♭M7♯11). Roman numerals: capitals for a major third, small letters for minor; ø7, °, °7, +;
  inversions 6, 6/4 (triads), 6/5, 4/3, 4/2 (sevenths); a root outside the key: "out of key" (yellow).
- Notes spelled from the chord's root by degree (A♭ in Dm7♭5, D♯ in Bmaj7); the root by the key's signature.
- Solfege: MOVABLE DO, DO the key's tonic (in minor too), chromatic syllables DI RA RI ME FI SE SI LE LI TE; FIXED DO:
  C is DO.
- Info box (page): the name, NOTES, SOLFEGE, one line a note (degree, note, semitones from the root, the interval's
  name), why it has its name, "TO PLAY IT: root, THEN UP a, b, c SEMITONES".
- Page device (262 wide, one height): name big in a well with its notes under it and IN <KEY> at the right; a
  keyboard C2 to B4 with each lit key's degree under it (yellow for a note outside the key); the format as a mode group
  (one bar, round outer ends only); HISTORY label with MOVABLE DO / FIXED DO at its right only in SOLFEGE; four
  history chips, then HOLD as a square 15x15 pin button at the row's end. A chip clicked holds that chord (HISTORY).
- Expanded view: name 3x, notes, solfege line, roman at the right; three-octave keyboard; THE LADDER (a row a note:
  degree, note, semitones, interval name, syllable); PROGRESSION, ten chips with roman over name; the format bar and
  HOLD.
- Move (128x64, the 5x7 face): header HARMONOSCOPE + the format; the chord at 3x, centred, running along and back
  when too long (never shrunk); a two-octave keyboard (lit white key filled, lit black key hollow). K1 FORMAT,
  K2 HOLD, K3 HISTORY (card: -n, that chord at 2x, mini keys), K4 DO only in SOLFEGE. The pads light the chord's
  notes in the layout in use: the root white, the rest the track's colour. The screen reader says each settled chord
  in words ("D minor seven flat five"; ROMAN: "two half-diminished seven").

## CHORD

- Three modes as a mode group: BASIC (36 named chords, BALANCE), INTERVAL (as before), MANUAL (N1 to N6, -24..+24
  semitones or OFF; was CUSTOM in BASIC's list). A saved CUSTOM becomes MANUAL.
- Its keyboard's well takes the full width, with the chord's name (5x7 face) and degrees under the keys.
- No CHANCE knob of its own: its CHANCE is in the tab.

## CHANCE

- Every MIDI effect but CHANCE itself has a CHANCE: on a miss that effect does not happen and the note goes on down
  the chain untouched (its end follows it). The CHANCE MIDI effect stays, and drops notes.
- Page: a 17-dot bar glued to the device's left edge (square joins, round outer corners) with a yellow % tab (9x9);
  a white dot on it when under 100 % and put away. The tab pulls out a 44-dot strip: CHANCE, a yellow slider, the
  value, a die lit on a hit, dark with MISS on a miss.
- Instruments and audio effects: no CHANCE.

## Not decided by the board (kept as they were)

- On the Move, each effect's CHANCE stays a knob on its pages where it is.
