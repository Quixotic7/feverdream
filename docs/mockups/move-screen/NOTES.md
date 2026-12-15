# The Move's screen and controls, round 1

Drawn 14 Dec 2026. The owner on 14 Dec 2026, of the whole round: "I think this round of mockup improvements looks
pretty good, lets build". Each part below also says what the owner said of it. The pictures are the Move's screen at
4 times its size (the clip cells at 6 times), drawn over the Move's own screens from the simulator.

The parts under "Build" are decided. The parts under "Held" are not built in this round. The values marked
*default* are the designer's, given so nothing is left to choose while building; the owner may change them.

## Build

### 1. The knob card loses its eight marks

Picture `01-knob-card-no-marks.png`. The owner: "Approved".

The row of eight which-knob marks on rows 57 to 60 of the knob card goes (`core/ui.c`, `touch_bar`). K1 to K8 in the
card's banner already says which knob. Nothing else on the card moves.

### 2. One header for every device

Pictures `02-headers-today.png`, `03-headers-new.png`, `04-header-at-rest.png`, `05-header-page-strip.png`. The
owner's own design: "a little page icon and then the page number next to it. Don't think it's needed to communicate
number of pages. Then maybe on the bottom of screen, very bottom, show all pages as 1px high with the current 2px
high. And only show this temporarly when you change the page."

- The header reads DEVICE:PAGE on every page of every device, in the header's face as today, from x = 1. The device's
  name is the one the product already has (`FD_ENGINE_NAME`, `FD_INSERT_NAME`, KIT). FM TONE, ELASTICAT, EVIL GENIUS
  and the four MATRIX pages of WAVES gain their device's name.
- The row of page boxes goes, on every device.
- At the right: the page icon, then the page's number, and no count. The number is right-aligned and ends at
  x = 126. The icon is 4 dots wide and 5 high on rows 1 to 5, dark on the lit header, and its left edge is 6 dots
  left of the number's first dot. Its rows, top first: `###.` `####` `#..#` `####` `####`.
- A device with one page shows no icon and no number.
- A device's front item (the sound's name, before page 1) shows the icon and no number. *Default.*
- The page strip: after the page changes, the bottom of the screen shows every page as a bar 6 dots wide with 1 dot
  between bars, the whole row centred. Each page's bar is on row 63. This page's bar is on rows 62 and 63. It shows
  for 600 ms, then the rows go back to the page. *Default: 600 ms.* While it shows, rows 61 to 63 under it are dark
  from one dot left of the first bar to one dot right of the last.
- The strip also shows after the wheel moves at the first or last page, where the page does not change.

Words for the screen reader stay as they are: "F M Tone, FILTER, page 7 of 17".

### 3. The Session grid's clip states

Pictures `06-session-grid.png`, `07-selected-every-state.png`, `08` to `11`. The owner: "This works" (selected);
"getting ready should flash with the play icon"; "needs a square stop icon" (stopping).

The cells stay where they are: 14 by 13 dots at x = column times 16 plus 1, y = 4 plus row times 15.

- **Selected** (new: today nothing marks the chosen clip). Brackets at the cell's four corners, each 4 dots along the
  top or bottom edge and 3 dots down the side. The clip is drawn smaller inside them, 8 by 7 dots at x + 3, y + 3:
  empty is the 2 by 2 dot as today; holds a clip is a frame; playing is filled with a dark play mark 3 columns wide
  at x + 6, y + 4; getting ready is a frame with a lit play mark; stopping is filled with a dark square 4 by 3 at
  x + 5, y + 5. Nothing is drawn outside the cell.
- **Getting ready** (not selected): a frame with a lit play mark, 4 columns wide at x + 5, y + 3 (`08`), then the
  frame alone (`09`), changing at the blink the grid already has (250 ms).
- **Stopping** (not selected): filled, with a dark square 6 by 5 at x + 4, y + 4 (`10`), then the frame alone
  (`11`), at the same blink.
- Empty, holds a clip, playing, and the track bars on the top rows stay as they are.

Words: moving to a clip says its state as today. No new words.

### 4. The settings list: three cursors, two faces

Pictures `12-settings-switch.png`, `13-settings-function.png`, `14-settings-reading.png`. The owner: "small font
means it's a label, just info, Large font is a parameter"; "I like the switch and dot, but I don't like the diamond";
"Circle target I think works".

In the settings list (Shift + step 2):

- A row whose value changes where it stands (SPEECH, METRO, REC QUANT, GRAB, COUNT IN, CLOCK OUT, FM-1): the switch
  cursor, and its value in the large face.
- A row that does something when pressed (PAGE, SAVE REPORT, EXIT): the circle with a dot in it, and no diamond. Its
  name is in the list's face and it has no value.
- A row that is only a reading (VERSION, BETA): the dot cursor, and its value in the small face.
- SOUND goes by the same rule: the circle if a press does something, the dot if it only shows a value.

Every other list keeps its cursors, the diamond included, in this round.

### 5. Copy and delete a scene

The owner: "Using the Delete/Cut and the Copy/Paste keys on Move should also be used to copy and paste a scene."
`docs/DESIGN.md` 1264 to 1265 already says it, and it is not built.

In Session Mode: Copy held + a track button copies that scene; with Copy still held, a second track button pastes it
there (`SCENE_OP` copied, then pasted over). Delete held + a track button deletes that scene (`SCENE_OP` deleted).
In Note Mode, Copy + a track button copies a track as today.

Words: "SCENE 3 COPIED", "SCENE 3 PASTED TO SCENE 5", "SCENE 3 DELETED".

### 6. A slot is greyed in its picture, never in its name

Pictures `17-greyed-today.png`, `18-greyed-evil-genius.png`.

`core/ui.c`, `icons_named`: a slot that does nothing at the moment is greyed over its picture only. Its name stays
solid. Today the grey box covers name and picture, and ZONES pages 4 to 6, STRUM page 5 and KIT page 7 cannot be
read in a new project.

### 7. One short form a word

`core/ui.c`, `lab_fit`: FEEDBACK is shown as FDBK, PREDELAY as PRE and VELOCITY as VEL, on every device. Today the
same knob reads FEEDBCK on DELAY and FDBK on CHORUS. Spoken names do not change.

### 8. A list choice is not an empty bar

Pictures `15-mod-today.png`, `16-mod-new.png`.

On the four MOD pages of FM TONE and the four of ELASTICAT, SRC draws the sign WAVES draws for its matrix's SOURCE
(`PIC_RT_OUT`), and DEST draws the sign WAVES draws for its TARGET. DEPTH stays as it is. No other slot changes in
this round.

### 9. SCOPE fills the screen

Pictures `19-scope-today.png`, `20-scope-at-rest.png`, `21-scope-page-change.png`. The owner: "yes make picture
fullscreen, however get rid of the black bar".

- Inside SCOPE, at rest, the picture is drawn on all 64 rows and all 128 columns, in every kind. No header, and no
  dark rows.
- After a page change or a wheel touch, the header of part 2 is drawn over the picture's top 7 rows and the page
  strip over its foot, for 1.5 seconds, then they go. *Default: 1.5 seconds.* No dark row is added under the header.
  The strip keeps only its one-dot dark edge.
- A knob touch shows the knob card as today.
- In picture `20` the top 13 rows are a stand-in (the rows under them, mirrored). The engine draws real ones.

## Build, round 2

The owner on 14 Dec 2026, of the round 2 board: "Mockup board is approved." Before that, of each of the three parts
below, on its own picture: "Agreed".

### 10. EVIL GENIUS's front: the jar moves down

Pictures `22-evil-front-today.png`, `23-evil-front-new.png`.

On EVIL GENIUS's front the jar and the two screens beside it are drawn 8 rows lower than before the header, so the
jar's lid and its two electrodes are clear of the header. Nothing is made smaller. The floor, the figure and the
ladder stay where they are. The header reads EVIL GENIUS with the page icon and no number, as built.

### 11. EVIL GENIUS's OWN page: the loop flag comes back

Pictures `24-evil-own-today.png`, `25-evil-own-new.png`.

On the OWN page the picture (the flag, the columns, the line) is drawn 3 rows lower than before the header, and the
large name under it 2 rows lower, so both are whole under the header. Nothing is made smaller. The large name then
reaches the last row; the page strip, while it shows, is drawn over the name's foot.

### 12. A return's page marks in Session Mode

Pictures `26-return-today.png`, `27-return-new.png`, `28-return-page-strip.png`.

- A return's row of page boxes goes (`core/ui.c`, `marks`), so the pictures under it are whole.
- A return whose effect has more than one page shows the page icon and the page's number at the right of the large
  name: the icon of part 2, lit on dark, on rows 55 to 59 at x = 116 to 119, and the number in the header's face
  ending at x = 126 on the same rows.
- After the return's page changes, the page strip of part 2 shows at the foot for 600 ms.
- A return whose effect has one page shows no icon and no number.
- The return keeps its layout: no lit header, the name large at the foot.
- The mixer's pages (LEVEL, PAN, the sends) draw no boxes and do not change.

## Build, round 3

Three ideas from an outside review, checked against the code on 14 Dec 2026 and redrawn. The owner on 14 Dec 2026,
asked whether to build the corrected B1 to B3 as now drawn: "Yes, build B1-B3". B2 is part 13, B3 part 14, B1 part 15.

### 13. The sign that a device has the steps

Pictures `34-steps-sign-arp-today.png`, `35-steps-sign-front.png`, `36-steps-sign-header.png`.

Six screens take the 16 steps from the clip (`own_steps` in `core/ctl.c`, and PULSE GATE's page): the fronts of ARP,
CHORALROOT and GRIII; EVIL GENIUS's OWN page; QUARTET while it records; PULSE GATE's page. RAKE does not.

- The sign is four step buttons: four blocks 2 dots wide and 3 high, 1 dot apart, on rows 2 to 4.
- On a front with no header: a lit tag at the top left, rows 0 to 6, from x = 0. The sign dark at x = 1, then the
  device's name dark in the header's face at x = 15, then 2 lit dots.
- On a page with a header: the sign dark in the header, 2 dots after the title's last letter.
- It shows only while that screen has the steps. Nothing else changes: leaving the screen gives the steps back, as now.
- Spoken after the view's own words: "The steps are ARP's."

### 14. A value a macro holds

Pictures `37-macro-held-today-touch.png`, `38-macro-held-today-turn.png`, `39-macro-held-card.png`.

Today a touch shows the value's plain card and a turn shows HELD BY A MACRO; neither names the macro.

- Touched: the card keeps its header and the value's picture at the left. In place of the number and bar: MACRO in
  the middle face at x = 50, y = 14; under it a bar at x = 50, y = 26, 74 by 9, filled to where the macro stands; and
  the macro's name in the large face at x = 4, y = 49. A name of more than ten letters is shortened by the rule a
  slot's name uses.
- Turned: the message reads HELD BY on the first line and the macro's name on the second.
- Spoken on a touch: "Delay Feedback, 45 percent, held by the macro Tone Sweep." On a turn: "The macro Tone Sweep
  holds that value: turn the macro."
- A macro with no name goes by MACRO 1, as now.

### 15. MACROS on the belt

Pictures `29-rack-home.png`, `33-macros-on-the-belt.png`.

Today the macros are a view reached from a list, headed KIT MACROS on every kind of track, with eight bars and no
names. `docs/DESIGN.md` 6.6 has MACROS near the front of the chain and a track played from them.

- MACROS is an item on the belt in front of the track's first device, while at least one macro holds a value. Its
  icon is eight bars in two rows of four, each 7 by 17, in the belt's middle box.
- Its page is eight named slots as any device's page: the macro's name, and a bar for where it stands. A macro
  that holds no value is greyed as an idle slot is.
- The header reads the track's name, a colon and MACROS; a track with no name, MACROS alone. More than eight
  macros: the second eight are page 2, with the page icon, number and strip of part 2.
- A track starts with the wheel on MACROS when a project or a rack is loaded. After that it remembers its place.
- The MACROS row in the lists opens this item. A wheel press on it opens NAME and COUNT, as now.

#### Part 15, answers to the builder's six questions

The owner on 14 Dec 2026, of the designer's answers below and the two fixes: "The answers seem reasonable".
Where these differ from part 15 above, these win.

- MACROS is on the belt of every track that is not empty, whether or not a macro holds a value. It never leaves
  the belt, so the wheel's place never has to move for it. The MACROS row in the lists always opens it. Today's
  KIT MACROS view goes.
- Page 2: at MACROS, Shift and the wheel turn its page, as on RAKE. Its header is lit, as in picture 29.
- Loading a project keeps each track's saved wheel place. Loading a rack puts the wheel on MACROS if at least one
  macro holds a value; otherwise where it would go today.
- No step locks for macros. The steps and pads stay the clip's and the notes'. A macro's knob turned while a step
  is held does nothing and says: "Macros take no step locks."
- The macro NAME will rename, the one turned last, is marked as today's view marks it: a line 6 dots wide and 1 high,
  centred 2 dots above that slot's name.

Two fixes with it:

- Part 14 covers EQ 8's first page: a FREQ or GAIN a macro holds shows and says what part 14 gives.
- Renaming a macro that has a name opens the editor with that name.

#### Round 3, four more answers

The owner on 14 Dec 2026, of the designer's answers below: "Your answers seem good to send".

- The list a press on MACROS opens is headed MACROS on every kind of track, not KIT MACROS.
- MACROS stays the belt's first box, before the sequencer.
- A return's large name: where "A: " and the effect's name do not fit whole, the name is drawn alone, with no
  "A: " or "B: ", and is not cut. (SPECTRUM is the case found.) The spoken words keep the return's letter.
- EVIL GENIUS's front: the figure passing behind the computer's feet at the far left stays as it is.
- The MACROS belt icon's bars are fixed, as built.

#### Round 3, the mixer's page marks

The owner on 14 Dec 2026, asked whether to replace the mixer's nine page boxes with the page icon and number, as on
devices: "Yes, replace them".

- The nine small boxes at the right of the mixer's title bar go.
- In their place: the page icon and the page's number, dark on the lit bar, placed as part 2 places them in a
  device's header (the number ending at x = 126, the icon 6 dots to its left).
- After the mixer's page changes, the page strip of part 2 shows at the foot for 600 ms, with as many bars as the
  mixer has pages.
- The title's words, the eight bars and the track numbers under them do not change.

Not drawn to a buildable state: a new project from a ready set (picture `32-new-project.png`; today NEW gives every
track empty, and the sets do not exist), and the page's Move Controls tab.

## Round 4, the owner's answers of 14 December 2026

Build (parts 16 to 18):

- **16. The mixer has no page strip.** The title bar's words change on every page; that is enough.
- **17. The mixer's page numbers start at TRACK.** TRACK shows 1 and the last page shows 8. CLIP is the page before
  them and shows no number.
- **18. SCOPE's first page, a knob touched:** the large page name under the header reads the kind (LIGHTHOUSE), not
  SCOPE. A kind name longer than 10 letters is shortened by the rule of part 14 and spoken in full. No kind is
  renamed.

Decided, to be drawn before it is built (not for the builder yet):

- **The circle cursor in every list** (devices, presets, samples, projects), as in settings. Each list is checked
  for room first.
- **A page list on a held Capture.** The owner's idea: a quick click captures as today, on release; held 300 ms, the
  screen lists the device's pages and the pads are shortcuts. The owner chose "pads do more": the top pad row jumps
  between the track's devices, the lower rows between this device's pages. The wheel moves the mark too, because the
  right hand is holding Capture.
- **Inserting and cutting a scene:** draw it now.
- **Arming a second track with Record held, and the CLIP:LAUNCH page:** check both controls are free, then draw.
- **SCOPE's pages by kind and its six look-alike signs:** drawn once the builder has answered the question below.
- **The Move Controls tab in the page** (B5): a mock-up in the page's look.
- **The mixer on the pads** (the owner's design), Shift + step 12 mixer only; Session Mode's mixer pages keep their
  pads for clips:
  - Steps, by the owner's board comment of 14 December 2026 (it replaces "left mutes, right solos"): "step buttons
    should use a blue for mute button, then make s2 a record arm button. Communicate mute/solo state on S1 LEDs.
    Blue = not muted, not soloed, Dark red = muted, Yellow = soloed. flashing = active track. On S1 buton, quick
    click to toggle mute, double click to solo. on S2 button, quick click to record arm the track." The designer's
    additions, not yet approved: S2 red when armed; flash of one second; the first click mutes at once and a second
    click inside the double-click time takes it back and solos.
  - A held pad is a target; the level moves toward it. The whole range takes 4 s on a light hold and 0.5 s at full
    pressure.
  - LEVEL shows one thing at a time. The owner: "While not touching the knobs or pads show the meter signal. When
    you are touching knobs or pads show the level, the level should then stay on for that track for about 1.5
    seconds before returning to a meter."
  - SEND A and SEND B are faders the same way. PAN: the four pads are L, half L, half R, R.
  - A pad pressed in a column, or its knob touched, chooses that track.
  - Drawn on the design board as "Round 3: the mixer on the pads" (14 December 2026), not yet approved. Three points
    there are the designer's and wait for the owner: two pads held in a column give 25%, 50% or 75% (the owner's comment: "can we make all the half-way points clean
    25, 50, and 75?"; one pad alone keeps 0, 33.3, 66.7, 100); on PAN the
    top pad is right; on LEVEL, PAN, SEND A and SEND B the pads and steps stop playing the chosen track.

Not changed: JUNE keeps LFO and CHORUS as two pages.

## Round 5: the mixer on the pads, and Session Mode's steps

Approved by the owner on 14 December 2026: "I approve the new mockups". The drawing is the design board "Round 3:
the mixer on the pads", items 1 to 9. Parts 19 and 20 below are that board in words. Where this text and the board
differ, ask.

### Part 19. Pad faders in the Shift + step 12 mixer

Where: only the mixer opened with Shift + step 12, and only on its pages LEVEL, PAN, SEND A and SEND B. On its other
pages, and in Session Mode, the pads are unchanged. On these four pages the pads and the steps stop playing and
editing the chosen track (the owner accepted this).

The pads. Each pad column is a track, 1 to 8 from the left, four pads high.

- **A held pad is a target.** While it is held the value moves toward the target and stops where it is when the pad
  is let go. One pad: bottom 0%, then 33.3%, 66.7%, top 100% of the value's range. Two pads next to each other in
  one column: bottom two 25%, middle two 50%, top two 75%.
- **Speed.** The whole range takes 4 s at the lightest hold and 0.5 s at full pressure. Speed rises in a straight
  line with pressure and follows the pressure while held. With two pads the harder one counts.
- **On letting go** the screen reader says the track and the value as the knob would, for example "Track 4 level 62
  percent". One hold is one step of undo. The value is set the same way the knob sets it, so anything a knob turn
  does (Record writing a move, for one) happens here too.
- **Choosing.** A pad pressed in a column, or that track's knob touched, makes it the chosen track.

What the pads show.

- **LEVEL at rest:** each column is that track's meter, in green. Pads are lit from the bottom; the top lit pad dims
  as the signal falls inside its quarter. A muted or silent track's column is dark.
- **LEVEL, a track touched** (a pad of its column held, or its knob touched): that one column shows the track's
  level in the track's own colour, filled from the bottom the same way. It stays for 1.5 s after the last touch,
  then is a meter again. The other columns stay meters.
- **SEND A, SEND B:** every column shows the send amount at all times, in the track's colour. No meter.
- **PAN:** bottom pad is full left, then half left, half right, top pad full right (100% L, 50% L, 50% R, 100% R).
  Pairs: bottom two 75% left, middle two centre, top two 75% right. One pad is lit for where the track sits, in the
  track's colour: within 25% of centre both middle pads are lit; from 25% up to 75% the half pad of that side; from
  75% the full pad. No meter.

The steps on these four pages. Two steps under each column: S1 the left, S2 the right.

- **S1 lights:** blue = neither muted nor soloed; dark red = muted; yellow = soloed. The chosen track's S1 flashes
  in its colour, 1 s a cycle, half on and half dim.
- **S1:** a quick click mutes or unmutes. A double click solos or unsolos. The first click does not wait: it mutes
  at once, and a second click inside the double-click time takes that mute back and solos.
- **S1 double click on a track that is already muted:** it unmutes and solos, so the soloed track is heard (the
  owner, 14 December 2026: "Yes, unmute and solo"). A double click never leaves a track both muted and soloed.
  A track that is already muted and soloed (one click on a soloed track's S1 gets there): a double click turns
  the solo off and the track stays muted (the owner, 14 December 2026: "Solo off, stay muted").
- **S2:** a quick click arms or disarms the track for recording (the engine's arm command, as docs/mockups/arm).
  Lit red when armed, dark when not.
- **Spoken:** "Track 6 muted", "Track 6 unmuted", "Track 3 solo", "Track 3 solo off", "Track 1 armed", "Track 1
  disarmed".

The screen is unchanged.

### Part 20. Session Mode's steps, and Loop as a stop mode

- **S1 and S2** in Session Mode light and work as in part 19: S1 mute and solo with the same three colours and the
  flash, S2 record arm. The left step no longer chooses a track and its double click no longer opens the track.
- **Choosing a track:** touch its knob. This works on CLIP today; add it on LEVEL, PAN, SEND A and SEND B.
- **Opening in Note Mode:** Shift + double click a clip pad. The first click chooses the clip without launching (as
  Shift + click does today); the second opens that track in Note Mode. Either Shift. A plain double click still
  launches the clip now.
- **Loop** in Session Mode: a quick click turns the stop mode on, another turns it off. It stays on until then;
  leaving Session Mode turns it off. Loop's light is on while it is on. Spoken: "Stop mode on", "Stop mode off";
  the same words as the usual two-line message.
- **With the stop mode on:** a press on a playing clip stops that track, whatever the clip's MODE. A press on a clip
  that is not playing launches it as today. A track button whose scene has a clip playing stops those clips; any
  other scene launches as today. S2 stops the track (and does not arm). S1 is unchanged.
- With the stop mode off the right step no longer stops a clip.

### Part 21. The mixer's page number on the belt

Approved by the owner on 14 December 2026: "Yes, on the belt". Drawn as item 10 of the same board.

- While the wheel turns the mixer's pages and the belt shows (the row of page pictures with the large name under
  it), the page icon and the page's number stand at the right of the name: the same icon and small digit as in the
  title bar, the digit ending at x 126, the icon 2 dots to its left, on rows 55 to 59.
- TRACK is 1, LEVEL 2, PAN 3, SEND A 4, SEND B 5, RETURN A 6, RETURN B 7, MASTER 8. CLIP shows none.
- Both mixers: Session Mode's and the Shift + step 12 one.
- At rest nothing changes: TRACK to SEND B keep the number in their title bar; the returns and MASTER show no mixer
  number. A return keeps its own effect page number where part 12 put it.
- Nothing is spoken that is not spoken today.
- In the board's pictures the icon stands 2 dots further left than this text says. The text is right.

## Round 6: the page list on a held Capture

Approved by the owner on 14 December 2026: "Round 4 mockups also approved". Drawn as the board "Round 4: a page
list on a held Capture" in the proposals artifact. Pictures: 40 to 44 in this folder (drawn by hand, 4 times
size, not from the simulator). The board left questions open; the approval is taken to cover them as drawn, and
each is marked "as drawn" below.

### Part 22. Capture: quick click and hold

- Note Mode only, and only when no list, name or sampling screen is open. In Session Mode and in the Shift + step
  12 mixer a held Capture does nothing more than today (as drawn).
- **Quick click** (let go before 300 ms): captures, as today, but on release. Nothing shows before the 300 ms.
- **Hold** (300 ms): the page list opens. Nothing is captured.
- Shift + Capture (forget) and Capture while a name is written (keep the name) are unchanged and open no list.
- The Capture light is as today and stays lit while the list is open.
- While the list is open the pads play no notes. A note already held sounds until its pad is let go.

### Part 23. The mark, and going there

- The list opens with the device and page you are on marked.
- A pad or the wheel moves the mark. Nothing changes behind the list until Capture is let go; then you are on the
  marked device and page (as drawn).
- The wheel walks the marked device's pages with no wrap: the front first, where the device has one.
- Back, pressed while Capture is held, closes the list and leaves you where you were. Letting go of Capture after
  that does nothing.
- Hold and let go without touching anything: nothing changes and nothing is captured.
- **Pin:** a click of the wheel while Capture is held pins the list. Capture can be let go and the list stays.
  The owner, 14 December 2026: "If pinned, selecting a pad should not close the page, in that case you would
  need to unpin, press back, or press capture button to exit the capture pad shortcuts", and on when you arrive:
  "At once, and also if you use the knobs/touch them you should see the parameters and be able to change them."
  So, while pinned:
  - A pad press moves the mark and goes there at once: the device and page behind the list change with the
    press. No pad press closes the list.
  - Touching a knob shows that page's knob card as it shows today, and turning it changes the value. When the
    hand leaves the knobs the pinned list shows again (the return to the list is my reading).
  - The list closes on a second wheel click (unpin), on Back, or on a press of Capture. You stay on the page you
    are on; none of the three captures anything or goes back (that Back does not go back while pinned is my
    reading: every pad press has already taken effect).
  - Not pinned, with Capture held, the rule above is unchanged: the owner chose "Go on letting go".

### Part 24. The pads

- **Top row, eight fixed places** (the owner: "Eight fixed places", and "device order on top row is good"):
  pad 1 MACROS, pad 2 SEQ, pad 3 the sound, pads 4 to 7 effects 1 to 4, pad 8 MIX. An empty effect place is dark.
- A device's pad moves the mark to that device, on the page it was last left on, and the lower rows change to its
  pages.
- **A pad pressed again** (the owner: "if there are more MIDI FX, or things that don't have pad, pressing same pad
  again will cycle those"). Which pad cycles what was mine and is agreed (the owner: "Yes, pads 2 and 8"): pad 2 goes SEQ, each MIDI effect in the
  belt's order, SEQ again; pad 8 goes MIX, each modulator in the belt's order, MIX again. With none on the track
  a second press does nothing. On pads 1 and 3 to 7 a second press marks the device's front, where it has one.
- **Lower three rows:** the marked device's pages, page 1 at the left of the second row, reading across and then
  down: 24 places. A pad with no page is dark and does nothing.
- Lights: the mark white; a device on the track and a page each in a dim colour (pages in the track's colour;
  the device colour is the builder's to propose).

### Part 25. The screen

From the top, as in pictures 40 to 44:

- **Rows 0 to 4:** the marked device's name, small face, centred.
- **Rows 7 to 17:** the chain. Eight boxes of 13 by 11 dots, 16 apart, the first at x 1, joined by a line 3 dots
  long on row 12. Each holds an icon of 9 by 7 dots for its kind, at 2 dots in and 2 down. The marked device's
  box is filled with a dark icon. An empty place is a dotted box.
- **Rows 21 to 34:** the marked page's name, large face at twice size, centred. FRONT when the front is marked.
  Ten letters fit; a longer name is cut and runs along.
- **Rows 37 to 63:** three rows of eight page glyphs, 13 by 9 dots, 16 apart across and 9 down, the first at
  x 1: a page with its upper right corner folded, its number inside in the small face. The marked page is
  filled with a dark number. A place with no page is a dotted box, so the screen always shows four rows of
  eight, a map of the pads (the owner's comment).
- When pad 2 or 8 has cycled to a MIDI effect or a modulator, that box stays the filled one and the name on rows
  0 to 4 is that device's.
- Icons, one a kind, every effect the same (as drawn). `#` is a lit dot:

```
MACROS      SEQ         sound       effect      MIX
..#####..   ##.##.##.   ..##.....   #..#...#.   ..#...#..
.#..#..#.   ##.##.##.   .#..#....   .#..#...#   ..#..###.
#...#...#   .........   #....#...   .#..#...#   .###..#..
#...#...#   ##.##.##.   #....#..#   .#..#...#   ..#...#..
#.......#   ##.##.##.   .....#..#   .#..#...#   ..#...#..
.#.....#.   .........   ......##.   .#..#...#   ..#...#..
..#####..   ##.##.##.   .........   #..#...#.   ..#...#..
```

### Part 26. What is spoken

- List opens: "Pages. F M Tone, page 5 of 17, Play."
- Mark moves to a page: "Page 14, Mod 1 to 2."
- Another device: "Delay, page 1 of 1, Main."
- Pad 2 or 8 cycled: "Arp, MIDI effect 1 of 2, page 1 of 3, Main."
- The front: "F M Tone, front."
- Capture let go: what the page says today when you arrive on it. Back: what the page you stayed on says today.
- Pinned: "Pages pinned."

### Part 27. A kit track

The owner, 14 December 2026: "Same list, chosen pad's pages". On a kit track a held Capture opens the same list.
Pad 3 is the chosen pad's sound and the lower rows are its pages (its sound pages, then PAD and LAYERS). A quick
click captures as on any track.

### To be drawn before it is built

The owner, 14 December 2026: "Do both changes".

- In Session Mode and the mixer a held Capture lists the mixer's nine pages: drawn and approved, part 29.

### Part 29. The mixer's pages on a held Capture

Approved by the owner on 14 December 2026: "Approve", to the question whether item 12 is approved as drawn. Drawn
as item 12 of the board "Round 4: a page list on a held Capture". Pictures 50 to 52; the six mixer icons and
CLIP's glyph, dot for dot, are in `49-mixer-icons.txt`. Every detail was mine; the approval covers them as drawn.

- **Where:** Session Mode and the Shift + step 12 mixer, when no list, name or sampling screen is open. A quick
  click of Capture does what it does there today, on release; a 300 ms hold opens the list and captures nothing.
- **Pads, top row:** the eight numbered pages, each on the pad of its number: TRACK 1, LEVEL 2, PAN 3, SEND A 4,
  SEND B 5, RETURN A 6, RETURN B 7, MASTER 8.
- **Pads, second row:** the first pad is CLIP. The other seven are dark and do nothing.
- **Pads, third row:** when a return that holds an effect is marked, that effect's own pages (the ones Shift and
  the wheel walk today), page 1 at the left. Dark for every other page. The fourth row is dark.
- **Screen:** as part 25, with these differences. Rows 0 to 4 read MIXER. The chain's eight boxes are the eight
  numbered pages; a return's box holds the icon of the effect it holds (part 28). The large name is the page's:
  LEVEL, RETURN A, CLIP. Under it the 3 by 8 map: CLIP's glyph on the first place of its first row, a marked
  return's page glyphs on its second row, dotted boxes everywhere else. With CLIP marked no chain box is filled
  and CLIP's glyph is.
- **The mark, going, the pin:** as part 23. The wheel walks CLIP, then the eight pages, with no wrap. Held: a
  pad or the wheel moves the mark, letting go goes there, Back cancels. A wheel click pins; pinned, a pad or the
  wheel goes at once, the knobs work as on that page, and a second wheel click, Back or Capture closes it.
- While the list is open the pads launch no clips and are not faders. Clips that are playing go on playing.
- Lights: the mark white; the eight pages dim grey as the device pads are; CLIP and a return's pages in a dim
  colour (the builder's to propose, as in part 24).
- **Spoken:** list opens: "Mixer pages. Level, page 2." Mark moves: "Pan, page 3." A return: "Return A, Delay,
  page 6." A return's own page: "Return A, Delay, page 1 of 2, Main." CLIP: "Clips."
- Not checked by me: what a quick click of Capture does in Session Mode today. The builder says what it found.

### Part 28. An icon for each effect

Approved by the owner on 14 December 2026: "Approve", to the question whether the effect icons are approved as
drawn. Drawn as item 11 of the board "Round 4: a page list on a held Capture". Pictures 46 and 47; the icons
themselves, dot for dot, are in `45-effect-icons.txt` in this folder.

- In the chain of the page list each effect's box holds the icon of its kind, in place of the one effect icon of
  part 25. 28 are the belt's own ideas drawn small; the CAT effects use the pictures the belt gives them.
- UTILITY, WIDTH, SCOPE, SPECTRUM and EQ 8 get the five new icons in the chain. The belt is not changed: whether
  it gets pictures for those five was asked and not answered.
- MACROS, SEQ, the sound and MIX keep the icons of part 25. A MIDI effect or modulator that pad 2 or 8 has
  cycled to keeps the SEQ or MIX icon: icons for those are not drawn.

## Round 7: sound out, and a saved solo

The owner's answers of 14 December 2026, from question dialogs. Their first words on it: "on a relaunch, sound
should go to the move speakers/headphones, there should be a global settings option to return sound to the
Move's speakers", and "I don't want to lose feature that keeps audio streaming to browser even after switching
windows or tabs on my computer."

- After a relaunch an open page waits for a click on LISTEN ("Wait for a click"). A short Wi-Fi drop without a
  relaunch still resumes by itself.
- The setting is SOUND OUT: MOVE or BROWSER, the second row of the settings list, under SPEECH ("SOUND OUT,
  second row"). Spoken "Sound out: Move" and "Sound out: browser".
- Choosing MOVE lasts until LISTEN is clicked again in a page ("Until LISTEN is clicked").
- When MOVE is chosen the page stops playing too ("Stop the page"). One click on LISTEN brings the stream back.
- BROWSER cannot be chosen on the Move while a page is listening ("No"). Only LISTEN in the page does it.
- A project saved with a track soloed: the solo is kept, and at launch the Move shows and says it ("Keep, show
  and say it"). The owner, 14 December 2026, on this launch order: "Sounds good". Picture 48.
  1. The logo animation, until the first press, as today.
  2. "Fever Dream" is spoken, as today.
  3. The TRACK 5 / SOLO message for one second, as other two-line messages are drawn, while "Track 5 is soloed.
     The other tracks are silent" is spoken.
  4. The current track's view, as today.
  The owner afterwards, 14 December 2026: "Just do one message, if multiple solos just say 3 tracks are soloed."
  and "if 1 track say track 3 is soloed". So:
  - One message whatever the count. One track soloed: TRACK 3 over SOLO, spoken "Track 3 is soloed". Two or
    more: "3 TRACKS" over SOLO, spoken "3 tracks are soloed". The tracks are not named one by one.
  - These words replace the longer sentence in step 3: "The other tracks are silent" is dropped (my reading of
    the owner's two lines, told to them).
  - With no solo nothing is added.

## Round 8: the owner's notes from the Move, 14 December 2026

Their words, in one message, after trying the build of audit 218:

1. "I keep seeing messages while playing, 'No String F#9'???"
2. "On the mixer can you drop the diagonal slashes on muted tracks. Instead if a track is muted either because
   it's muted or another track is soloed, draw it dithered like we do elsewhere."
3. "The capture and also the sampling buttons have no LEDs lit on the move so it makes me think there is no
   function there"
4. "I think when stopped in the mixer the levels should always show the level values, then show the
   meters(Current behaviour) while playing."
5. "In mixer, selecting the pages on the return tracks don't say which FX device they have"

What follows from each:

- **1. NO STRING.** From the code it is STRUM's message for a played note no string can reach (core/ctl.c, the
  toast "NO STRING"). The builder traced this one to a stray note at pitch 126 on step 17 of track 5's clip in
  the owner's project. The owner then, 14 December 2026: "Get rid of the 'No String F#9' device messages
  please." So STRUM's NO STRING message is no longer shown on the screen, for any note. The spoken line
  ("F sharp 9: no string can play it") goes as well: asked whether it should, the owner answered "Yes, remove
  it too". The knob card's own NO STRING, shown while a fret knob is turned past the last string, stays. The stray note in the project is not touched: deleting it was asked and not answered.
- **2. Muted tracks in the mixer.** The diagonal line through a muted track's column goes (core/ui.c draws it
  today). A track that is not heard, muted itself or left out by another track's solo, has its whole column
  dithered: every other dot taken away, as a device switched off is drawn on the belt. Its number stays whole.
- **3. Capture and Sample lights.** A button that does something is never dark. Capture: dim white at rest
  wherever a click or hold of it does something; bright white while there is something to capture, while the
  page list is open and while a name is written, as today. Sample: dim white at rest wherever it does something;
  white while sampling, red while recording, as today. (Dim white at rest is mine; the owner asked only that
  they not be dark.)
- **4. Levels when stopped.** On the LEVEL page of the mixer, on the pads (part 19): while the transport is
  stopped every column shows its track's level, in the track's colour, all the time. While playing it is as
  built: the meter, and a touched track's level for 1.5 seconds. On stopping the columns go to levels at once;
  on starting, to meters at once (the two "at once" are mine).
- **5. A return's effect.** Asked where it is missing, the owner answered: "The Capture list". So in the
  mixer's Capture list (part 29), when a return is marked, rows 0 to 4 read the name of the effect it holds
  (DELAY, TAPE ECHO) in place of MIXER, as the same rows name the device in Note Mode. The large name stays
  RETURN A. The other pages keep MIXER. (Putting it on those rows is mine; the owner said only where it was
  missing.) The belt is not changed.

## Round 9: the owner's notes on the mixer, 14 December 2026

Their words, in one message:

1. "Track view should use pads and UI and only show the values for what I'm manipulating with the knobs. Pads
   should work how they do for the other views."
2. "For whatever reason if I double click track 3 to solo, every track mutes but track 4 is showing as unmuted,
   why?"
3. "Pressing record arm button for track 4 shows 'Not Done'"
4. "UI on move should have some visual showing that a track is record armed."
5. "Not fully sure what the purpose of the 'Clip' Capture button shortcut is?"
6. "I think we should be allow to add audio FX to the master track."

What follows from each:

- **1. The TRACK page.** My reading, told to the owner: on TRACK the four knobs are the chosen track's level,
  pan, send A and send B, and the screen already shows the last touched one across all eight tracks. The pads
  become the pad faders of part 19 for that same value: touch the pan knob and the pads are PAN's pads, touch a
  send and they are that send's. They show it as that value's own page shows it. Before any knob is touched on
  the page, it is level. The screen and the pads always show the same value. In Session Mode the pads stay
  clips, as part 19 says.
- **2. Solo shows a wrong track.** A fault to find: the builder reproduces it, says why, and mends it if it is a
  plain fault. No design change.
- **3. NOT DONE on arming.** A fault to find, the same way. A message that says only NOT DONE is not kept where
  the cause is known: it names the cause.
- **4. A mark for an armed track.** Asked which mark, the owner chose "Dot over its number". On every page of
  the mixer's screen that has the row of track numbers, a track that is record armed has a filled dot, 3 dots
  wide and 3 high, centred over its number. The chosen track is always armed, so it always has the dot. The
  builder found only rows 53 and 54 free. Mine, told to the owner: the column boxes end one row higher, at
  row 51, and the dot sits in rows 52 to 54, the same rows on every mixer page.
  Spoken as today.
- **5. CLIP in the Capture list.** Told what it was for, the owner, 14 December 2026: "Ok think this adds
  confusion because it's not the clip normal mode, we're in the mixer mode, and I can just hit back to get back
  into the main clip mode." So CLIP leaves the mixer's Capture list (this replaces part 29 where it names
  CLIP): no CLIP pad, no grid glyph (its place is a dotted box), no "Clips" spoken, and the wheel walks the
  eight numbered pages only. Opened from CLIP, the list opens with TRACK marked (mine). The CLIP page itself
  and Back are not changed.
- **6. Audio effects on the master.** Asked how many places, the owner chose "Four, like a track". Four places
  for audio effects on the master, before the master's own controls. To be drawn before it is built: how they
  are reached and shown on the Move and in the page.

## Round 10: the owner's notes, 14 December 2026 (evening)

Their words, in one message, with a picture of Live's two return strips and its Main strip:

- "Mockup is good." (Item 13, the mixer's TRACK page: approved. Pictures 53 to 55.)
- "Using the Mixer shortcut from session doesn't launch the mixer with pad takeover, should be available from
  session view. Back would then close it and return to session mode"
- "While holding capture button I think you should be able to turn the jogwheel and change the selected device,
  this would help once you're in a device to get to the next device without needing to press pads or hit back
  then turn then click jogwheel."
- "There should be a setting you can turn on which will make it so once you're in the device pages you can keep
  turning the jogwheel and reach the pages of all the devices on the track like we can with the FM-1 interface
  turning SEL knob."
- "The two return tracks and master should be treated like tracks how Ableton Live does it. Each return can be
  mixed and each return track and the master can have multiple FX added to them."

What follows:

### Part 30. The mixer's TRACK page (approved)

As item 13 of the board "Round 5". The pads stay as audit 223 built them.

- Top line, rows 0 to 8, no lit bar: "TRACK 3" in the 5 by 7 face at the left; four pictures, 9 by 7, at x 47,
  58, 69 and 80, in knob order (level, pan, send A, send B: the LEVEL, PAN, SEND A and SEND B pictures of
  `49-mixer-icons.txt`), the last touched knob's inside a filled box 11 wide and 9 high, drawn dark; that
  value's name in the 5 by 7 face, ending at the right edge. A line across row 10.
- Below, the eight tracks show that value as its own page shows it, three rows shorter; the armed dots and the
  numbers as on the other pages.
- The target track: a frame down its whole column, from row 12 to the bottom of the screen.
- A pad pressed in another column makes that track the target; the frame and the number move.
- Spoken: knob touched, "Track 3, pan" then the value as today; target changes, "Track 5, pan".
- The pictures were drawn by hand: the text wins where they differ.

### Part 31. The pad mixer from Session Mode

Shift + step 12 in Session Mode opens the same mixer as in Note Mode, with the pads taken over (part 19). Back
closes it and returns to Session Mode's clips. Session Mode's own mixer pages on the wheel are not changed here.

### Part 32. The wheel on a held Capture moves by device

This replaces what part 23 says of the wheel in the Capture page list of a track. While Capture is held, or the
list is pinned, the wheel moves the mark from device to device along the top row's eight places, with no wrap;
the pads go on choosing pages. On each device the mark lands on the page that device was last on, its first if
none (mine). At pad 2 and pad 8 the wheel walks through each MIDI effect and each modulator in turn before
moving on (mine). Letting go goes there, as before. The mixer's list is not changed: its wheel already walks
the eight pages.

### Part 33. A setting: the wheel runs through every device

A new row in the settings, off as shipped. Name and words are mine: WHEEL over ONE DEVICE or ALL DEVICES.
With ALL DEVICES, inside a device's pages the wheel does not stop at the last page: the next click is the first
page of the next device on the track, and before the first page, the last page of the device before. It stops
at the two ends of the track's chain. With ONE DEVICE it is as today. Spoken on crossing: the device's name,
then the page as today.

### Part 34. Returns and the master as tracks

Approved by the owner on 14 December 2026: "I approve of it as it stands", of item 14 of the board "Round 5".
Pictures 56 to 59 (hand drawn; the text wins). The owner's words it rests on:

- "The two return tracks and master should be treated like tracks how Ableton Live does it. Each return can be
  mixed and each return track and the master can have multiple FX added to them." Places: "Four, like a track",
  for the master and for each return.
- "When mixer is up, since we can only show 8 tracks and returns and master makes 3 new tracks to mix, how about
  use the hamburger button that normally switches between clips and session view to switch between mixing
  tracks and mixing returns/master"
- "When not in mixer maybe use Shift + 'Note/Session' button to switch the banks to the returns and master, and
  you switch between each using the track buttons and can see and edit their devices in the same way as any
  other track."
- "One big notable difference from Ableton Live. The buses and the master track can have clips on them to
  sequence and lock the effect parameters. No notes on these clips, just locks. Should work the same as main seq
  sequencer"

Every detail below was mine and is covered by the approval as it stood on the board. The board's six questions
were not answered one by one; what was drawn stands.

**A. The strips.**
- RETURN A, RETURN B: MIX (level and pan), then up to four effects. A return can be muted. It does not send to
  the other return. It has no solo.
- MASTER: MIX (level, and the DRIVE and GLUE it has today), then up to four effects, then today's limiter, last
  and not a place. No pan, no mute, no solo.
- A track's SEND A and SEND B feed the returns as today.
- A project made before this opens with each return's one effect in its first place and its level at full, and
  sounds the same.

- Answers to the builder's four questions, mine, told to the owner (from "follow Live when in doubt" and
  "sounds the same"): an old project's return level is unity, 0 dB; on the master the order is DRIVE and GLUE,
  the four places, the level, the limiter; a return is still heard while tracks are soloed; a return's mute
  silences only its output, its effects go on running.

**B. In the mixer: pages 6, 7 and 8.** Each shows its strip's chain: MIX first, then the effects, then a + while
a place is free; free places dotted (pictures 56 to 58: boxes 18 by 15, the 9 by 7 icons of part 28, the marked
one's name large). On the page the knobs are the MIX. A wheel click goes into the chain; there the wheel moves
along it and a click goes into the marked effect's pages; a click on + opens the list of effects; Delete with a
held effect removes it, Shift and the wheel move it, as on a track; Back comes out one level at a time. A held
Capture there: second pad row the strip's chain, third row the marked effect's pages (this replaces part 29's
third row). Spoken: page opens, "Return A. Mix, Delay, Equaliser."; in the chain, "Delay, 2 of 3."; a knob on
MIX, "Return A level, 70 percent."

**C. In a mixer: the second bank.** While a mixer is up (the Shift + step 12 mixer, and Session Mode's own mixer
pages), the Note/Session button switches between the eight tracks and the returns and master; Back closes the
mixer first and the button is then itself again. In the second bank the first three columns are RETURN A,
RETURN B and MASTER, on the screen and the pads, numbered A, B and M; the other five are empty (picture 59).
The top bar reads RETURNS in place of MIXER. LEVEL: all three. PAN: the two returns. SEND A, SEND B: empty.
TRACK: its target is the chosen one of the three. Mute: A and B. The button's light is bright in the second
bank.

**D. Outside the mixer.** Shift + Note/Session switches to the returns and master, and again back to the track
that was chosen. There the first three track buttons are RETURN A, RETURN B and MASTER, the others dark. The
chosen one is shown and edited as a track is: its chain on the screen, the wheel along it, + to add, a held
Capture for its page list. The Note/Session button's light blinks slowly while there.

**E. Clips of locks.** Each return and the master has clips, as a track has, and its own SEQ. A clip holds no
notes: a step holds only locks, on the strip's MIX and effect values (a return's mute too). All else is the
main sequencer's: length, speed, pages of steps, hold a step and turn a knob to lock, Delete and a step to
clear, Record and a knob turn to write moves, copy and paste. A step with a lock is lit, one without dark; a
press alone puts nothing on a step. The pads are dark in Note Mode. In Session Mode, on the returns and master,
the first three pad columns are their clips, launched and stopped like any clip; a scene launches them with the
tracks' clips. Capture's quick click has nothing to capture there and says so.

- For E, answers to the builder's questions. From the owner's "Should work the same as main seq sequencer":
  locks play as a track's, length and speed go through Loop, clip edits can be undone, a press alone selects
  the step. Mine, told to the owner: the strips stay off the timeline for now; in Session Mode, Shift +
  Note/Session stays in Session Mode and shows the strips' clips on the first three pad columns; while the
  returns are shown, Shift + step 1, 2, 5, 6 and 12 stay global, 11 switches the marked effect, 14 to 16 act on
  the strip's clip, and 3, 4, 7, 8, 9, 10 and 13 are dark and say why.

**Order of building, one install each:** A with B; then C; then D; then E.

**Not drawn:** the browser page, where the three become strips at the right of the mixer with their chains and
clips. Nothing of this is built in the page until drawn and approved. Until then the page must still open and
play a project that uses the new places.

### Part 35. A return is a track without an instrument

The owner, 14 December 2026, asked about SCOPE, SPECTRUM and EQ 8 showing no live picture on a strip, and about
a return's own delay, reverb and chorus being different devices from a track's:

- "1. fix this gap"
- "2. Why do we have alternative FX on returns? Use the same FX we have available on tracks. The return should
  literally be the same as a track, just it gets no instrument or midifx, and the return track has in-built
  wiring through the sends to send audio to it. It shouldn't need it's own special versions of devices."

So:

- **One set of effects.** A return and the master hold only the effects a track's chain holds, the same
  devices with the same values, pages, pictures and words. The returns' own delay, reverb and chorus, with
  RETURN in place of MIX, are no longer devices.
- **All four places alike.** Every place of a return passes its input through as a track's effect does. No
  place is special.
- **Old projects.** On opening, a return's own delay, reverb or chorus becomes the chain's version in its
  first place, set so the project sounds the same (fully wet, its old return level carried into the return's
  level, as the builder proposed). Done once, marked in the file. Proven by test for every effect kind a
  return could hold; a kind that cannot be made to sound the same comes back as a question.
- **DRY/WET.** The builder found that DELAY, REVERB and CHORUS could not be fully wet: their MIX added the
  effect on top of the dry sound. Asked how they should become fully wet, the owner, with a picture of Live's
  Dry/Wet knob at 100 %: "I would copy the Ableton Live Dry/Wet knob, when at 100% that FX is fully wet. if a
  user adjusts the FX to be more dry, then yes dry signal will pass through adding to the loudness." So on
  those three, MIX becomes DRY/WET, a crossfade: 0 % only the dry sound, 100 % only the effect. No DRY knob is
  added. On a return they stand at 100 %. Mine, told to the owner: the name DRY/WET on the screen, the page and
  in speech ("dry wet"); a straight-line crossfade unless the builder shows a reason for another law; an old
  project's tracks keep the same balance of dry to effect, and the builder says how much quieter or louder
  each comes out. Locks, macros and lanes on the old MIX or RETURN move with the value (RETURN to the return's
  level), as the builder proposed.
- **The law, changed.** The owner, asked whether old tracks' level is made up on conversion: "1. make it
  up". The builder showed a straight line cannot do that without a new knob. Mine, told to the owner: the dry
  sound stays at full from 0 to 50 % and fades to nothing at 100 %; the effect rises to full by 50 % and stays
  full to 100 %. Old tracks then sound as before in level and balance; a new project's return levels read 64
  with the same sound. A lock on an Elasticat effect's MIX on a return, which used to do nothing, is removed
  on conversion (mine).
- **Live pictures.** SCOPE, SPECTRUM and EQ 8 on a return or the master show their live picture, and EQ 8's
  bands are edited there, as on a track.
- **Everything else a track's effects have** works on a strip's effects unless part 34 says otherwise. Where
  the builder finds another thing kept for tracks only, it reports it and mends it the same way (mine, from
  "literally be the same as a track").
- A new return's first place: empty in a new project? Not answered: until it is, a new project's returns hold
  the chain's DELAY on A and REVERB on B, fully wet, so a new project sounds as it does today (mine).
- The browser page's old swap of a return's effect goes with part 34's page work; until that is built the page
  must still open, play and save these projects.

### Part 36. Returns and the master in the browser page

Approved by the owner on 14 December 2026: "Mockup 15 seems good", of item 15 of the board "Round 5". The
sketch is `docs/mockups/session/strips-in-the-page.png`: a sketch in HTML, not a screenshot; sizes and the
three colours are approximate and the text wins. Every detail was mine; the approval covers it as drawn,
including the three points put as questions (below).

- **Where:** in SESS and in MIX, three strips at the right of track 8, before the scenes: A, B and MASTER, in
  the page's own look and density (docs/DESIGN-LOOK.md). A return's strip is named for its letter and its first
  effect ("A DELAY").
- **A strip has:** clip slots, a fader and a meter; a return also a pan and a mute (its letter, lit when on).
  No solo, no arm, no sends.
- **Click a strip** and the lower panel is its own, as for a track. DEVICES: MIX first, then its effects as the
  same panels a track's effects have, then a + while one of the four places is free. Drag to reorder,
  right-click to remove or swap, as on a track.
- **CLIP:** a strip's clip has no note grid: only the lanes of locks, one lane a value, drawn and edited as a
  track's automation lanes are. A clip is made, named, launched, copied and deleted as a track's. Scenes launch
  them.
- **MST:** stays, and becomes the switch that shows or hides the three strips; on as shipped. The lower panel's
  old "returns and master" view goes.
- As drawn, from the three questions: the strips show whenever MST is on; lock lanes only, no row of 16 steps;
  one fixed colour each (the builder proposes three from the page's palette and shows them).
- The three stay off the arranger's timeline.
- Help for the Info box and words for the screen reader for everything new, as the page has elsewhere.

### Part 37. A strip sequences as a track does

The owner, 15 December 2026, with five pictures of the page (a track's chain ending in + FX and MIX; RETURN A's
chain beginning with MIX; a track's side bar with its tabs; the row of 16 steps under the device lane; SEQ >
STEP with its lanes NOTE, VEL, LEN, NUDGE, CHANCE, COND, RATCH, FN):

"They move and update now. In browser GUI I am not seeing clips that appear in session for the returns and
master. The MIX device should be placed at the end like on tracks. Return buses should also include the macros
and modulators you have on tracks. They should also have the same interface you get normally for sequencing
below the device lane so I can lock steps easily and can set the same trig conditions you can set in the seq
sequencer. A bus seq step should have Length, Nudge/microtiming, Chance, Condition, and Functions."

"Please keep going at this, I want to have the complete feature working."

So, for RETURN A, RETURN B and the MASTER, on the Move and in the page (this replaces parts 34 and 36 where
they differ):

- **A fault:** a strip's clips do not show in the page's SESS columns. Found and mended first.
- **MIX is last.** A strip's chain is its effects, then +, then MIX at the end, as a track's is. On the Move's
  chain and Capture list, and in the page's device lane.
- **Macros and modulators.** A strip has its own MACROS and its own modulators, as a track has, reaching its
  own MIX and effects: the same side bar tabs in the page, the same places on the Move's chain and in the
  Capture list. Not the expression mapper: a strip takes no notes (mine; the owner named macros and modulators).
- **The steps.** A strip has a SEQ, shown as a track's is: in the page the row of 16 steps under the device
  lane and the SEQ > STEP device with its lanes; on the Move the steps as on a track. A strip's step has
  LENGTH, NUDGE, CHANCE, CONDITION and FUNCTION, with the lanes LEN, NUDGE, CHANCE, COND and FN. It has no
  note, velocity or ratchet, so the lanes NOTE, VEL and RATCH and the keys are not there.
- **What a step is** (mine, from "the same as the main seq sequencer"): a step is on or off as a track's is; a
  click puts it on or takes it off, a hold and a knob turn locks a value on it and puts it on. An on step plays
  its locks for its LENGTH, moved by its NUDGE, when its CHANCE and CONDITION let it, and does its FUNCTION, as
  a track's step does with its note. After its length the values go back to the strip's own. This replaces "a
  press alone puts nothing on a step".
- SEQ's tools that only shape steps and their settings (GEN, TOOLS for LEN, NUDGE, CHANCE, COND, FN, pages,
  length, speed, direction, follow, expand) work on a strip; those that need notes are not offered.
- The page's lock lanes of part 36 stay, as a track's automation lanes do, beside the step row.
- Words for the screen reader and help for the Info box for all of it.
- Anything else a track has that a strip lacks and that needs no notes: reported and built the same way.

## Part 38. Decisions of 15 December, after the returns' rework began

- **A return runs on a track's own code.** The owner: "I would expect this to work exactly the same as it does on a track."
  No second copy of a gesture; a branch only where a return truly differs (it plays no notes).
- **Mute is an arranger lane only.** The owner: "Mutes should only be available as an arranger lane". No mute step lock
  on the Move or in the page, no MUTE knob on a MIX page. The arranger's mock-up carries the mute lane.
- **Pasted locks carry** to the matching device of the same kind, the MIX always; what has no match is dropped and
  said. The owner: "1. Yes". The matching by order along the chain and the words are mine.
- **A track's MIX locks from a held step** (level, pan, sends). The owner: "2. Yes".
- **A step's LENGTH card** always reads two decimals over STEPS. The owner's own two pictures.
- **A return's effect has the track's options list** on Shift and a press (mine): mapping is reached from it, as on a track.
- **The Loop screen** writes the length without spaces round the plus, in a slot that ends before the corner mark (mine).
- **Words:** "strip" never reaches the owner; RETURN A, RETURN B, MASTER (mine).

## Held

- A new project from a ready set (B4): the sets do not exist.

## A question for the builder to answer, not to act on

For SCOPE's pages by kind: which of SCOPE's 17 values does each of its 10 kinds read when it draws? A list is enough.
