# LANES on the Move

Drawn 13 Dec 2026. Approved by the owner on 13 Dec 2026 ("Approve as drawn"), the three recommendations under
"Open, for the owner" taken as decided. Picture: `01-lanes-move.png`, the Move's screen at 4 times its size, drawn by
`render/gen.py` over the Move's own screens. The lime bars are mark-up and are not built.

It follows `docs/mockups/lanes/` (the page, approved 12 Dec 2026): under LANES a pad's step has its own RATCHET,
CHANCE and CONDITION.

## What the Move does today

- A kit under LANES has the step pages and one more, LANE: the chosen pad's lane length, speed and direction.
- The step lights and the screen's step row show the chosen pad's notes only.
- A held step's RATCHET, CHANCE and CONDITION are already the chosen pad's (audit 180). The screen does not say so.
- The step row shows a chance as a dithered block and a condition as a hollow block. A ratchet has no sign.

## What changes

1. **The header names the pad** (picture 1). After the device's name, in a slot of ten letters, the chosen pad's
   name. A longer name is cut, never made smaller. Another pad chosen: the name changes with it.
2. **The step row uses the page's three signs** (picture 1, and the row at the foot of the sheet): a CHANCE under 100
   is dithered, a RATCHET over 1 is cut into slices (two, or three for three and more), a CONDITION is a notch from
   the upper right corner. They are drawn together when a step has more than one. The hollow block for a condition
   goes. Under STEP, and on a track that is not a kit, the row uses the same signs for the step's values.
3. **A held step's card says whose value it is** (pictures 2 and 3). RATCHET, CHANCE and CONDITION: the header is the
   step and the pad, "STEP 13 SNARE". Every other value is the step's, and the header is "STEP 13" as today.
4. **A held step where the chosen pad has no note** (picture 4): the value shown and turned is the step's, so the
   header is the step alone. A note put there afterwards takes it, as on the page.
5. **Swapping the sequencer on the Move** says what the page says. To LANES: "LANES. EVERY PAD ON A STEP TAKES THE
   STEP'S RATCHET, CHANCE AND CONDITION." To STEP: "STEP. EACH STEP KEEPS THE VALUES OF ITS LOWEST PAD."

Nothing changes in the lights, the LANE page, or what a control does.

## Words for the screen reader

- A pad's value turned: "SNARE, STEP 13, CHANCE 50 PERCENT."
- The step's value turned under LANES: "STEP 13, FUNCTION TIE."
- A held step where the pad has no note: "SNARE HAS NO NOTE ON STEP 6. STEP 6, CHANCE 100 PERCENT."

## Open, for the owner

1. Three signs in a block of 5 by 5 dots: a step with all three is hard to read (the last sign on the sheet).
   Recommended: draw them together anyway, as the page does; the held step's card gives the exact values.
2. The signs under STEP and on other tracks. Recommended: the same three everywhere, so a sign means one thing.
3. The pad's name in the header on the LANE page too ("LANES:LANE" today). Recommended: yes, the same slot.

## The pad's name on the pages inside LANES (13 Dec 2026, approved by the owner the same day: "Approve")

Picture: `02-pages-pad-name.png` (`render/gen_pages.py`): today's four screens, then the proposal with SNARE and
with a long name, CLOSED HAT.

The owner, 13 Dec 2026, on the first drawing (the pad's name after LANES): "Maybe just show name of the pad, showing
Lanes takes up a lot of real estate". Redrawn so:

- Under LANES the header reads the chosen pad's name where it read LANES: at rest "SNARE", on TRIG "SNARE:TRIG", on
  LANE "SNARE:LANE". This replaces change 1 above ("LANES SNARE").
- CLIP stays "LANES:CLIP": SPEED, FEEL, LP LEN and DIRECTN are the clip's, the same for every pad.
- A name of ten letters fits whole on every one of them (CLOSED HAT:TRIG).
- The belt's card for the device still reads LANES, and the voice still says "Lane sequencer".

Decided by the owner the same day: a held step's card stays as the Move draws it today, and only its banner changes
("STEP 13 SNARE CHANCE", K3 at the right). Pictures 2 to 4 of `01-lanes-move.png` drew another card and are not the
design.
