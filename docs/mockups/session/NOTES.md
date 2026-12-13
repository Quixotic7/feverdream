# The session after the review: notes for the build

Pictures, in this folder at 2x: `01-session.png`, `02-clip-launch.png`, `03-lists.png`.
Drawn by `render/gen.py` over the page as it draws itself today (800 by 450 dots); exact positions are in that
script, in dots. A lime bar marks what is new; it is mark-up and is not built.

Decided by the owner on 12 Dec 2026 (`docs/reviews/DECISIONS.md`): a fill button that can be clicked, global; a
project launch setting and each clip's own launch settings (quantize, follow actions, launch modes); scene copy,
insert and delete. **Approved as drawn by the owner on 12 Dec 2026**, the behaviour marked PROPOSED and the five answers at the end
included. The builder builds it and brings gaps back as questions.

## 1. The top bar (pictures 1 and 2)

**LAUNCH AT**, after the metronome, where Live has its own. A dark button, 30 dots wide, with the play sign and the
value: NOW, BEAT or BAR. A click opens the list in picture 3: AT ONCE, NEXT BEAT, NEXT BAR. A new project and an old
one open at NEXT BAR, which is what the page does today.
- It is the project's: saved with it, a step of undo.
- It sets when a launched clip, a launched scene, a track's stop and STOP ALL take effect.
- The engine already launches at once (`FD_CMD(LAUNCH)`, a + 1). NEXT BEAT is new in the engine.

**FILL**, after the position. A dark button, 30 dots wide. Pressed and held, it is a lit block with a white edge and
fill is on; let go, fill is off. It sends `FD_CMD(FILL)`: every step whose condition is FILL plays, every NOT FILL
step does not, on every track, in the session and in the arranger alike.
- It also lights while fill is held on the Move.
- The position, the key and the scale move right to make room (34 and 66 dots).
- Words for the screen reader and the Info box: "FILL ON." / "FILL OFF."; the tip says what fill does and that it is
  held.

## 2. A clip's launch settings (picture 2)

The CLIP tab's left column gets one bar of two parts under the clip's name: CLIP and LAUNCH (round at its outer ends
only). CLIP shows what the column shows today (PLAY, the rate, the direction, LENGTH, TOOLS, FUNCTIONS). LAUNCH
shows the three settings below. The lanes' lists under it (VELOCITY, CHANCE, CONDITION) stay in both.

| Setting | Values | Default |
|---|---|---|
| MODE | TRIGGER, GATE, TOGGLE | see the first question |
| LAUNCH AT | AS THE PROJECT, AT ONCE, NEXT BEAT, NEXT BAR | AS THE PROJECT |
| FOLLOW | NOTHING, STOP, PLAY AGAIN, NEXT CLIP, CLIP BEFORE, FIRST CLIP, LAST CLIP, ANY CLIP, ANY OTHER CLIP | NOTHING |
| AFTER | 1 to 64 times round | 1 |

Each is the clip's own: saved with it, copied with it, a step of undo. LAUNCH AT's button shows what the project's
value is while the clip follows it ("PROJECT: BAR"). AFTER and its two buttons show only while FOLLOW is not NOTHING.

PROPOSED, the behaviour:
- **TRIGGER**: a press starts the clip. A press on it while it plays starts it again from its first step.
- **GATE**: the clip plays while the button or the pad is held and stops when it is let go. Both ends keep the
  clip's LAUNCH AT.
- **TOGGLE**: a press starts it; a press on it while it plays stops it. This is what the page does today.
- **FOLLOW** acts when the clip has gone round AFTER times since it was launched. The clips it chooses among are
  the track's slots that hold a clip, top to bottom; NEXT past the last is the first, BEFORE the first is the
  last. ANY may choose the clip itself; ANY OTHER may not. The clip it starts begins on that same tick, whatever
  its LAUNCH AT. A clip launched by hand, a scene or a stop ends the count.
- A scene launches its whole row at the project's LAUNCH AT, so that a row still starts on one tick. A clip's own
  LAUNCH AT is for a launch of that clip alone.

**In the session (picture 1)**: a clip whose FOLLOW is not NOTHING carries a sign at its right end, an arrow that
turns down, in the clip's ink. Its name is cut ten dots sooner to leave the sign its place. MODE and LAUNCH AT have
no sign.

## 3. A scene's right-click (pictures 1 and 3)

The list becomes: RENAME, LAUNCH, COPY, PASTE OVER IT, INSERT A SCENE, DELETE (then TAKE EMPTY ROWS AWAY, where it
shows today).
- **COPY** remembers the row: its name and its clip on every track.
- **PASTE OVER IT** makes this row the copied one. A track whose copied slot was empty is emptied here.
- **INSERT A SCENE** puts an empty row under this one; the rows below move down one. Refused, with words, when the
  sixteenth row holds a clip or a name.
- **DELETE** takes the row out, its clips with it; the rows below move up one. A clip of it that plays is stopped
  first.
- Each is one step of undo. A clip that moves with its row keeps playing. The arranger's items follow their clips
  to the new rows.

## Answered by the owner, 12 Dec 2026

1. MODE's default: a clip in an old project opens as TOGGLE (what a press does today); a new clip is TRIGGER.
2. FILL is held only. No latch.
3. Narrow windows: where the two buttons do not fit, FILL is its sign (the FILL condition's filled square) and the
   key and scale are one button. This is not drawn and not checked to fit: the builder measures it and brings it
   back if it does not.
4. The Move: the engine obeys every setting here whichever side launched the clip. Setting them on the Move is not
   designed and is not built from this: a later mock-up.
5. FOLLOW has one action and no chance.
