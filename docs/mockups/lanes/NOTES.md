# LANES after the review: notes for the build

Picture, in this folder at 2x: `01-lanes.png`. Drawn by `render/gen.py` over the page as it draws itself today;
exact positions are in that script, in dots. A lime bar marks what is new; it is mark-up and is not built.

Decided by the owner on 12 Dec 2026 (`docs/reviews/DECISIONS.md`): in LANES each pad's step has its own ratchet,
chance and condition. STEP stays one set a step. **Approved as drawn by the owner on 12 Dec 2026**, what is marked PROPOSED and the two answers at the end included.

## What changes

- Under LANES, RATCHET, CHANCE and CONDITION belong to a pad's step, not to the step. Setting the snare's step 13
  to RATCHET 3 leaves the kick on step 13 as it was. VELOCITY is already a note's own.
- FUNCTION and FN AMOUNT stay one a step: they act on the whole clip's playing, not on a pad.
- **The lanes under the grid** show the chosen pad's values, and say whose they are ("OF SNARE"). Choosing another
  pad's lane shows that pad's. They are worked as today.
- **In the grid** a step shows what is its own: a CHANCE under 100 is dithered, a RATCHET over 1 is cut into that
  many slices (up to four drawn), a CONDITION cuts a notch from the step's upper right corner. A plain step is a
  full block as today.
- The step editor and the step's right-click act on the chosen pad's step.

## PROPOSED

- An old project opens sounding as it did: each pad with a note on a step takes that step's ratchet, chance and
  condition as its own.
- A lane set free (its own length, rate or direction) now keeps its own ratchet, chance and condition on its own
  steps. Today it borrows chance and ratchet from the clip's step of the same number and follows no condition.
- A kit's clip under STEP keeps one set a step. Swapping the sequencer from LANES to STEP keeps, for each step, the
  values of the lowest pad that has a note there; the page says so. From STEP to LANES every pad on a step takes
  the step's values.
- The Move: the step values it edits under LANES are the chosen pad's. Its screens are not redrawn here.

## Answered by the owner, 12 Dec 2026

1. A lane set free gets no micro timing of its own now.
2. The three signs in the grid stay: dither, slices, notch.
