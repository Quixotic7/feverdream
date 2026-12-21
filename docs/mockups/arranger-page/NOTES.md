# The page's arranger gets what only the Move has

`index.html` beside this file is the mockup. Its pictures are the real page at `c5aad17`, in a scratch copy, with the new
parts drawn into it. **Not approved yet.** The engine has every command of 1 to 5; the page sends none of
them today.

1. **Add and cut bars** (`ARR_BARS`): two rows at the top of the loop's right-click list, ADD n BARS HERE and CUT THESE n
   BARS. A row under the pointer shows its effect over every row: a white line where bars go in, red over what goes. A loop
   that is not whole bars reads ADD THE LOOP'S LENGTH HERE and CUT WHAT IS IN THE LOOP. Loop off: both dim, and the tip
   says to set it first.
   The owner's second comment, 21 December 2026: ADD BARS AT THE PLAYHEAD in the ruler's own list, with or without a loop,
   then how many: 1, 2, 4, 8 or 16. They go in at the start of the bar the playhead is in; the playhead stands on the first
   of them. A loop that begins there or later moves along, one across it grows. Engine work: ARR_BARS takes a place and a
   length of its own, not only the loop's.
2. **Record notes onto the timeline** (`REC_TL`): Record in the arranger, the chosen track following the arrangement, with
   no item where recording would begin. Drawn as sound being recorded is (593). Done, the clip is chosen and its notes open
   below.
3. **A new empty clip** (`ARR_NEW`): NEW CLIP HERE in an empty place's list, one bar. NEW CLIP first in LAY DOWN, then a
   drag gives its length; the row's button reads NEW until another clip is picked. Not on audio tracks.
4. **Bent lines** (`ARR_RAMP`): Alt over a line between two points turns it white. A drag up or down sets BEND, the old
   line kept as dashes, a label with the value. A finger's way: the line's list has EARLY, STRAIGHT, LATE (+70, 0, -70).
   Points closer than 7 dots on both sides are drawn without their marks until the pointer is on them. Not in lanes that
   move in steps.
5. **Minutes and seconds** (`TIME_SHOW`): BARS / MIN:SEC at the top of the ruler's list. The ruler and the position in the
   top bar read time; the rows' lines stay on bars. Kept with the project, so the Move's switch and the page's are one.
6. **Render bars to audio** (the owner's comment on the mockup, 21 December 2026; new, the Move has none): two rows in the
   loop's list, RENDER TO AN AUDIO TRACK and RENDER TO A WAV FILE. By the second engine FILE > EXPORT uses, from the song's
   first bar so what rings into the loop is in it, and only the loop's frames kept: exactly its length, no tail. Mutes and
   solos count. To a track: the sum before the master's effects, laid as an own audio clip at the loop's start, one step of
   undo; the list names the audio tracks, and NEW AUDIO TRACK while a track is empty. To a file: after the master, named for
   the project and the bars. Over four minutes: refused for a track, not for a file. Loop off: both dim.
7. **Paste and shift** (the owner's third comment, 21 December 2026): two rows after PASTE HERE, in the list of an empty
   place and of a clip (which gets all three): PASTE AND SHIFT TRACK (TRACKS for several) and PASTE AND SHIFT ALL. The paste
   goes in at the pointer's grid line, and from there the pasted rows, or every row with the strips, go later by the copied
   span rounded up to whole bars, with their lanes; an item across the line is split, as ARR_BARS does. The ruler's list has
   the two as well, at the playhead's bar, onto the rows copied from. ALL moves a later loop along. One step of undo. Nothing
   copied: dim. Engine work: ARR_GROUP's paste with a shift, of its rows or of all.

Every picture has its words in the page's status line and Info box, as today.
