# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""The artboard page. Run from the repository's root: python3 docs/mockups/arranger-move/render/gen.py
writes docs/mockups/arranger-move/index.html, one file with everything in it."""
import html
import os
import sys

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from draw import *  # noqa: E402,F403

n_fig = [0]


def img(s, alt):
    return '<img class="scr" src="%s" width="512" height="256" alt="%s">' % (png(s, 4), html.escape(alt))


def fig(title, svg, scr, body, says="", wide=0):
    """one state: the whole Move, its screen large, what to do and what is said"""
    n_fig[0] += 1
    out = '<figure%s id="p%d">%s<figcaption><div>%s</div><div><h3><b>%d</b> %s</h3>%s%s</div></figcaption></figure>'
    return out % (' class="wide"' if wide else "", n_fig[0], svg.replace('aria-label=""', 'aria-label="%s"' % html.escape(title)), img(scr, "Screen: " + title),
                  n_fig[0], title, body, '<p class="say">Says: \u201c%s\u201d</p>' % says if says else "")


def scrs(items):
    return '<div class="scrs">%s</div>' % "".join('<figure>%s<figcaption>%s</figcaption></figure>' % (img(s, c), c) for s, c in items)


def sec(i, title, lead, body):
    return '<section id="%s"><h2>%s</h2><p class="lead">%s</p>%s</section>' % (i, title, lead, body)


def figs(*f, three=0):
    return '<div class="figs%s">%s</div>' % (" three" if three else "", "".join(f))


# ------------------------------------------------------------------ the views used more than once
LOOP = (5, 8)
playing = V(play=6.5, run=True, loop=LOOP, trk=1)
chosen = V(play=5, loop=LOOP, trk=1, sel=[(1, 5)])
moved = V(s=song(r1=[(9, 8, "SUB 1"), (17, 8, "SUB 2"), (25, 4, "SUB 1")]), play=5, trk=1, sel=[(1, 9)], ghost=[(1, 5, 8)])
hero = draw(playing, label="The Move in the arranger while the song plays")

# ------------------------------------------------------------------ the three directions
colpads = []
for r in range(4):
    for c in range(8):
        a, b, col = r * 4 + 1, r * 4 + 5, OFF
        for it in SONG[c]:
            if a <= it[0] < b:
                col = TRK[c]
                break
            if it[0] < a < it[0] + it[1]:
                col = mix(TRK[c], .34)
        if r == 1:
            col = DGREEN if col == OFF else (BLUE, TRK[c])
        colpads.append(col)
colsteps = [(40, 90, 255) if i % 2 == 0 else DRED if i != 3 else RED for i in range(16)]
dirB = surface(columns_screen(), colpads, colsteps, [LGREY, GREEN, LGREY, LGREY], play=1, label="Direction B, columns")
keys = [(TRK[1] if (c + (3 - r) * 3) % 7 == 0 else LGREY) for r in range(4) for c in range(8)]
stepC = [WHITE if i == 4 else mix(TRK[1], .5) if 4 < i < 12 else DGREY for i in range(16)]
stepC[5] = GREEN
dirC = surface(steps_screen(), keys, stepC, [TRK[0], WHITE, TRK[2], TRK[3]], knobs=[.4, .7, .5, .3, .9, .2, .5, .6], play=1, label="Direction C, steps")


def direction(name, svg, scr, what, good, bad, rec=0):
    return ('<figure class="dir%s">%s<figcaption><div>%s</div><div><h3>%s</h3><p>%s</p><p><b>For:</b> %s</p><p><b>Against:</b> %s</p></div></figcaption></figure>'
            % (" rec" if rec else "", svg, img(scr, "Screen of " + name), name, what, good, bad))


directions = '<div class="figs three">' + "".join([
    direction("A. Map (chosen)", hero, rest(playing), "Each pad row is a track and time runs left to right. The steps under the pads are the ruler.",
              "The same picture as the page and the screen. The track buttons name the rows, as in Note Mode. One hand can stretch an item.",
              "Four tracks at a time. Rows are tracks here and columns are tracks in Session Mode.", 1),
    direction("B. Columns", dirB, columns_screen(), "Session Mode turned into a song: each pad column is a track and time runs down.",
              "All eight tracks at once. Nothing to relearn from Session Mode.",
              "Only four places in time, and time runs down while the page runs across. The steps stay mute and arm, so there is no ruler for the loop."),
    direction("C. Steps", dirC, steps_screen(), "One track at a time: a step is a bar, an item is a long note, and the pads stay an instrument.",
              "The step sequencer\u2019s gestures just work. You can play while you arrange.",
              "You never see two tracks together in the lights, which is most of what arranging is."),
]) + "</div>"

# ------------------------------------------------------------------ in and out
sess_has = {(0, 0), (0, 1), (1, 1), (1, 0), (0, 2), (1, 2), (0, 3), (2, 0), (0, 5), (0, 6), (2, 2)}
sesspads = [TRK[c] if (r, c) in sess_has else OFF for r in range(4) for c in range(8)]
sesssteps = [(40, 90, 255) if i % 2 == 0 else (RED if i == 3 else DGREY) for i in range(16)]
beltscr = belt(ic_arr, "ARRANGE", right=[ic_clip, ic_trk])
notepads = [(TRK[1] if (c + (3 - r) * 3) % 7 == 0 else LGREY) for r in range(4) for c in range(8)]
notesteps = [WHITE if i in (0, 3, 6, 10, 12) else mix(TRK[1], .3) for i in range(16)]
notetrk = [TRK[0], WHITE, TRK[2], TRK[3]]
inout = figs(
    fig("The way in: one click left of SESSION", surface(beltscr, sesspads, sesssteps, [LGREY, LGREY, LGREY, OFF], marks=[("wheel", "L")], label=""), beltscr,
        "<p>In Session Mode, turn the wheel one click left. ARRANGE is a new box on the belt, before SESSION. Press the wheel to go in. Until then the pads are still your clips.</p><p>SESSION is today\u2019s CLIP box, renamed, so the two boxes carry the names of the page\u2019s two views: SESSION and ARRANGE.</p>",
        "Arrange. Press to open"),
    fig("You are in", draw(V(play=5, loop=LOOP, trk=1), marks=[("press", "L")], label=""), rest(V(play=5, loop=LOOP, trk=1)),
        "<p>Four things say so at once: coloured track buttons, the song on the pads, a green playhead on the steps, and the bar and beat in the screen\u2019s header.</p>"
        "<p><b>Back</b> goes out to SESSION, the clips.</p>", "Arranger, tracks 1 to 4, bars 1 to 16"),
    fig("Session button: to the track\u2019s pads and back", surface(track_pop("2", "SYNTH", "BASS"), notepads, notesteps, notetrk, knobs=[.4, .7, .5, .3, .9, .2, .5, .6],
        btn={"mode": .25, "plus": .25}, marks=[("mode", "L")], label=""), track_pop("2", "SYNTH", "BASS"),
        "<p>One click: play and edit the chosen track. One click more: the arranger again, where you left it. Session Mode remembers which page it was on.</p>",
        "Track 2, Bass, Synth"),
    fig("Shortcut: Shift + double click Session, from anywhere", draw(playing, marks=[("shift", "R"), ("mode", "L")], btn={"shift": 1, "mode": 1}, label=""), rest(playing),
        "<p>Hold <b>Shift</b> and <b>double click Session</b>: straight to the arranger, from Note Mode, Session Mode or a device. Again: back where you were.</p>"
        "<p>Shift + a single click stays the returns and the master, as today. It now opens once the double-click window has passed. In the arranger the returns are also the third bank (Minus, Minus).</p>",
        "Arranger, bar 6"))

# ------------------------------------------------------------------ lights
LIGHTS = [((TRK[1],), "an item starts here"), ((mix(TRK[1], .34),), "the item goes on"), ((BLUE, TRK[1]), "the arrangement is playing it: blue and its colour, in turn"),
          ((WHITE,), "chosen, or held"), ((DGREEN,), "the playhead over an empty place"), ((LGREY, ), "its track plays the session instead"),
          ((AMBER,), "on a step: press here to cut the held item"), ((RED,), "being recorded"),
          ((tint(TRK[1]),), "an item with a clip of its own starts here (not linked); on the screen its box has a folded corner")]
lights = '<ul class="lights">%s</ul>' % "".join(
    '<li><svg viewBox="0 0 72 52" aria-hidden="true">%s</svg><span>%s</span></li>' % (lit(c if len(c) == 2 else c[0], "r", (0, 0, 72, 52, 4)), t) for c, t in LIGHTS)
lights += '<ul class="lights">%s</ul>' % "".join(
    '<li><svg viewBox="0 0 52 52" aria-hidden="true"><circle cx="26" cy="26" r="22" fill="%s"/></svg><span>%s</span></li>' % (hexc(c), t)
    for c, t in [(GREEN, "step: the playhead"), (WHITE, "step: an end of the loop"), (LGREY, "step: inside the loop"), (GREY, "step: every fourth line, to count by")])
lights += ('<div class="kinds">%s'
           '<div><h3>On the screen: the tab at a clip\u2019s left is its kind</h3><ul>'
           '<li><b>Solid:</b> a synth</li><li><b>Fine checker:</b> a sampler</li><li><b>Steps:</b> a kit</li><li><b>Wave:</b> recorded sound</li></ul>'
           '<p>The left side is square, the right side round, so the start of a clip is plain even where two touch. The kind is the track\u2019s, so a row\u2019s clips share a tab.</p></div></div>') % img(kinds_screen(), "Screen: four clips, one of each kind, each with its tab at the left")

# ------------------------------------------------------------------ moving around
zoomed = V(at=5, step=4, play=6.25, run=True, loop=LOOP, trk=1)
low = V(rows=4, trk=5, play=5, loop=LOOP)
strips = V(rows=8, trk=8, at=9, play=13, loop=LOOP)
pagesv = V(at=17, play=6, loop=(17, 8), trk=1)
pg = []
for i in range(16):
    b0 = i * 16 + 1
    pg.append(GREEN if i == 0 else WHITE if i == 1 else GREY if b0 <= SONGLEN else DGREY if i < 4 else OFF)
around = figs(
    fig("The song plays", draw(playing, label=""), rest(playing),
        "<p>The view follows the playhead a screen at a time. Scroll away and it stops following; scroll back and it follows again.</p>"
        "<p>The screen\u2019s four rows are the pads\u2019 four rows, each clip a box with its name. The header is the small one the other pages have: at its left where the playhead is (6.3 is bar 6, beat 3), at its right the chosen track\u2019s clips over the whole song, with a frame round the bars on the pads. The loop sits on its dotted rule.</p>", "Playing, bar 6"),
    fig("Zoom in: a step is a beat", draw(zoomed, marks=[("shift", "R"), ("wheel", "L")], btn={"shift": 1}, label=""), rest(zoomed),
        "<p><b>Wheel</b>: along the song, a pad a click. <b>Shift + wheel</b>, or knob 8: zoom.</p>"
        "<p>One rule: <b>everything lands on a step</b>. So the zoom is also the grid. It names what a pad is: 8 bars, 4, 2 (where it starts), 1 bar, 1/2, 1/4, 1/8, 1/16, out to 1/32. A step is half a pad.</p>", "A step is a beat. Bars 5 to 8"),
    fig("Minus: tracks 5 to 8", draw(low, marks=[("minus", "R")], label=""), rest(low),
        "<p><b>Plus / Minus</b> turn the rows in three banks: 1 to 4, 5 to 8, then the returns and the master. Shift + a track button swaps 1 to 4 and 5 to 8, as in Note Mode. (In Session Mode the track buttons launch scenes: clash 7.)</p>", "Tracks 5 to 8"),
    fig("Minus again: RETURN A, RETURN B, MASTER", draw(strips, marks=[("minus", "R")], label=""), rest(strips),
        "<p>Their items work as a track\u2019s do. The fourth row and its button are dark.</p>", "Return A, return B, master"),
    fig("Loop held: the steps are the whole song", draw(pagesv, scr=songpages(pagesv, "BARS 17-32"), step=pg, marks=[("loop", "R"), ("step2", "L")], btn={"loop": 1}, label=""), songpages(pagesv, "BARS 17-32"),
        "<p>A step is now a screenful, sixteen bars at this zoom. Press one to go there. Let go of Loop and the steps are the ruler again.</p>", "Song, page 2, bars 17 to 32"),
)
around += scrs([(card("TEMPO", p_tempo, "120 BPM"), "Knob 7: the song\u2019s tempo"), (card("ZOOM", p_zoom(2), "2 BARS"), "Knob 8: what a pad is, here two bars, with a step each"),
                 (card("ZOOM", p_zoom(1), "1/32"), "Knob 8 turned all the way: a pad is 1/32, a step 1/64. Finer than 1/16 is new engine work, so a press lands where it looks")])

secv = V(play=6.5, run=True, loop=LOOP, trk=1)
around += ('<h3 class="sub" id="seconds">Beats or seconds</h3>'
           '<p class="lead">Testers asked to work in seconds as well as beats. The switch is TIME, the last row of the list that Shift + wheel press opens with nothing chosen. '
           'In seconds every place reads as minutes and seconds: the screen at rest, the cards, the song pages. Decided: the grid stays in steps and bars, so items still land on the beat, '
           'and only what you read changes. It is one setting of the project, the same on the page.</p>')
around += scrs([(opts_time(1), "Shift + wheel press, nothing chosen, at its last row (after ADD BARS and CUT BARS). A click turns it. Says: \u201cTime, seconds\u201d"),
                (rest(secv, secs=True), "At rest, in seconds: 0:11 is bar 6, beat 3 at 120 beats a minute"),
                (card("START", p_start, secs_text(17, 1)), "Knob 1: the start, to a tenth of a second (bar 17). Every card reads the same way: LENGTH 16.0 SEC")])

# ------------------------------------------------------------------ play and loop
fromhere = V(play=9, run=True, loop=None, trk=1)
looping = V(play=9, run=False, loop=(9, 4), trk=1)
playloop = figs(
    fig("Play from here", draw(fromhere, marks=[("step9", "R")], label=""), rest(fromhere),
        "<p><b>Click a step</b>: the playhead goes there, playing or stopped. <b>Double click</b>: it goes there and plays.</p>"
        "<p>While the song plays, the jump lands as the project\u2019s launch quantize says (a bar, a beat, or at once). Until then the step blinks.</p>"
        "<p>Play goes on from where it stopped. Shift + Play is from the top, as today.</p>", "Bar 9"),
    fig("Set the loop with two fingers", draw(looping, marks=[("step9", "R"), ("step12", "R")], label=""), rest(looping),
        "<p><b>Hold a step, press another</b>: the loop is those bars and all between, and it is on. This is how a clip\u2019s pages are looped in Loop Mode today.</p>"
        "<p><b>Loop, click</b>: the loop off, and on again with the same bars.</p>", "Loop, bars 9 to 12"),
)
playloop += scrs([(card("LOOP FROM", p_loop(32, 96), "BAR 5"), "Knob 5: where it starts"), (card("LOOP LEN", p_loop(32, 96), "8 BARS"), "Knob 6: how long"),
                  (card("LOOP LEN", p_loop(32, 96, 0), "OFF"), "Knob 6 turned all the way down")])
playloop += ('<h3 class="sub" id="time">Add or cut bars across every row</h3>'
             '<p class="lead">Set the loop over the bars, then Shift + wheel press with nothing chosen. <b>ADD BARS</b> puts that many empty bars in at the loop\u2019s start, pushing everything later along on every row, lanes too. '
             '<b>CUT BARS</b> takes those bars out of every row and closes the gap. One step of undo. New engine work.</p>')
playloop += scrs([(lst(["ALL BACK", "ADD BARS", "CUT BARS"], 1, "*"), "Shift + wheel press, nothing chosen, the loop on bars 9 to 12. Says: \u201cAdd bars, 4\u201d"),
                  (toast("ADDED", "4 BARS"), "Done: bars 9 to 12 are empty, the rest of the song 4 bars later")])

# ------------------------------------------------------------------ one item, and several
st_steps = ruler(chosen)
cut = [AMBER if 4 < i < 12 else OFF for i in range(16)]
longer = V(s=song(r1=[(5, 12, "SUB 1"), (17, 8, "SUB 2"), (25, 4, "SUB 1")]), play=5, trk=1, sel=[(1, 5)])
splitv = V(s=song(r1=[(5, 4, "SUB 1"), (9, 4, "SUB 1"), (17, 8, "SUB 2")]), play=5, trk=1, sel=[(1, 5)])
lower = V(s=song(r1=[(17, 8, "SUB 2")], r2=[(5, 8, "SUB 1"), (17, 4, "STABS")]), play=5, trk=2, sel=[(2, 5)], ghost=[(1, 5, 8)])
many = V(play=5, loop=LOOP, trk=2, sel=[(0, 5), (1, 5), (2, 9)])
gone = V(s=song(r1=[(17, 8, "SUB 2"), (25, 4, "SUB 1")]), play=5, loop=LOOP, trk=1)
opts = lst(["ITS NOTES", "DUPLICATE", "SPLIT"], 1, "*")
items = figs(
    fig("Click an item: it is chosen", draw(chosen, marks=[("pad11", "R")], label=""), rest(chosen, "SUB 1"),
        "<p>It turns white and its name shows in the header for a second. Knobs 1 to 4 light: they are this item\u2019s. A click on an empty place, or Back, lets it go.</p>"
        "<p><b>Double click</b>, or press the wheel: its notes.</p>", "Sub 1, linked, bars 5 to 12"),
    fig("Hold it and turn the wheel: it moves", draw(moved, scr=card("SUB 1", p_move(moved), "BAR 9"), marks=[("pad13", "R"), ("wheel", "L")], label=""), card("SUB 1", p_move(moved), "BAR 9"),
        "<p>Right finger holds, left thumb turns. A click of the wheel is a step. <b>Plus / Minus</b> while held: to the row above or below.</p>"
        "<p>It is laid when you let go: one Undo. Back before that, and it never moved.</p>", "Sub 1, bar 9"),
    fig("Hold it and press another pad: its end goes there", draw(longer, scr=card("SUB 1", p_len, "12 BARS"), marks=[("pad11", "R"), ("pad16", "R")], label=""), card("SUB 1", p_len, "12 BARS"),
        "<p>The same as a long note on the steps. A pad further on makes it longer, one inside it makes it shorter. A pad <b>before</b> it pulls the left edge out.</p>", "Sub 1, 12 bars"),
    fig("Hold it and press a step: it is cut there", draw(chosen, scr=card("SPLIT", p_left, "BAR 9"), step=cut, marks=[("pad11", "R"), ("step9", "L")], label=""), card("SPLIT", p_left, "BAR 9"),
        "<p>While an item is held, the steps inside it light amber: they are the places it can be cut. Nothing you hear changes.</p>", "Split at bar 9"),
    fig("Several: hold the Session button and tap", draw(many, marks=[("mode", "L"), ("pad3", "R"), ("pad11", "R"), ("pad21", "R")], btn={"mode": 1}, label=""), rest(many, "3 ITEMS"),
        "<p>The left thumb\u2019s Shift. Each tap adds an item or takes it out. Then hold any one of them and turn the wheel: they all move, as one Undo.</p>", "3 items"),
    fig("Delete held, then a press", draw(gone, scr=toast("SUB 1", "CUT"), marks=[("delete", "R"), ("press", "L")], btn={"delete": 1}, label=""), toast("SUB 1", "CUT"),
        "<p>Delete held + <b>wheel press</b> takes out what is chosen, one hand each. Delete held + <b>a pad</b> takes out that item. Delete alone does nothing, as everywhere.</p>"
        "<p>What was cut can be pasted.</p>", "Sub 1 cut"),
)
items += scrs([(card("START", p_start, "BAR 17"), "Knob 1"), (card("LENGTH", p_len, "8 BARS"), "Knob 2"), (card("LEFT EDGE", p_left, "BAR 18"), "Knob 3: trims the front, what you hear stays put"),
               (card("CLIP", p_clip(1, 4), "SUB 2"), "Knob 4: which of the track\u2019s clips it plays"), (opts, "Shift + wheel press: all it can do, as the page\u2019s right-click"),
               (toast("UNDO", "MOVE ITEM"), "Undo names what it undid, as today")])

# ------------------------------------------------------------------ laying and copying
pick = V(play=5, trk=2)
pickpads = pads(pick)
pickpads[16] = WHITE
for i in range(1, 4):
    pickpads[16 + i] = GREY
pickscr = card("STABS", p_clip(1, 4, "STABS"), "4 BARS")
laid = V(s=song(r2=[(1, 4, "STABS"), (9, 6, "CHORDS")]), play=5, trk=2, sel=[(2, 1)])
copied = V(s=song(), play=5, trk=2)
cp = pads(copied)
cp[20] = cp[21] = cp[22] = (WHITE, TRK[2])
cp[20] = (WHITE, TRK[2])
laying = figs(
    fig("Hold an empty pad, turn the wheel: pick a clip", draw(pick, scr=pickscr, pad=pickpads, marks=[("pad17", "R"), ("wheel", "L")], label=""), pickscr,
        "<p>After the 300 ms hold, the track\u2019s clips come up, starting with its chosen one. The wheel walks them; NEW CLIP is last.</p>"
        "<p>Press a later pad (the grey ones) and it fills up to there, going round as often as it needs.</p>", "Stabs, clip 2 of 4, 4 bars"),
    fig("Let go: it is laid", draw(laid, label=""), rest(laid, "STABS"),
        "<p>One hold, one turn, one let go. It is linked: change the clip in the session and every item of it changes. Back while you hold calls it off.</p>", "Stabs laid, bar 1"),
    fig("Copy", draw(copied, pad=cp, scr=toast("CHORDS", "COPIED"), marks=[("copy", "R"), ("pad21", "R")], btn={"copy": 1}, label=""), toast("CHORDS", "COPIED"),
        "<p>The rules you know from clips. <b>Copy held + an item</b>: copied, it blinks white. Let go, then <b>press an empty pad</b>: pasted there. Keep Copy held to paste again and again.</p>"
        "<p>With items chosen, Copy held + <b>wheel press</b> copies them all, one hand each. A clip copied in Session Mode pastes here too.</p>", "Chords copied"), three=1)

# ------------------------------------------------------------------ recording
recnotes = [WHITE if i in (0, 4, 7) else OFF for i in range(16)]
recnotes[9] = GREEN
keysdown = list(notepads)
keysdown[18] = WHITE
recsong = song(r1=[(13, 2.6, "NEW"), (17, 8, "SUB 2")])
recv = V(s=recsong, play=15.5, run=True, trk=1, rec=[(1, 13)])
aud = V(s=song(r5=[(5, 4, "VOX 1"), (13, 3, "NEW")]), rows=4, trk=5, play=15.9, run=True, rec=[(5, 13)])
wr = setrows([("KNOBS", "CLIPS"), ("SONG", "WRITE"), ("COUNT IN", "1 BAR")], 1)
recording = figs(
    fig("Notes: choose the row and the place, then play", surface(toast("RECORDING", "BAR 13"), keysdown, recnotes, notetrk, knobs=[.4, .7, .5, .3, .9, .2, .5, .6], play=1, rec=1,
        btn={"mode": .25, "plus": .25}, marks=[("rec", "L"), ("pad19", "R")], label=""), toast("RECORDING", "BAR 13"),
        "<p>1. Click the track\u2019s button, click the step to begin at. 2. Click the Session button: your pads. 3. Record, and play.</p>"
        "<p>The message says it goes onto the timeline. Over an item, it goes into that item, which becomes its own clip first. Over nothing, a new clip grows.</p>", "Recording onto the timeline, bar 13"),
    fig("Click back: the take is on its row, in red", draw(recv, rec=1, marks=[("mode", "L")], label=""), rest(recv),
        "<p>Record again ends it at the bar line. Then it is an item like any other.</p>", "Arranger, recording, bar 15"),
    fig("Sound: Record right here", draw(aud, rec=1, marks=[("rec", "L")], label=""), rest(aud),
        "<p>With an audio track\u2019s row chosen there are no pads to play, so Record works in the arranger: it starts at the next bar and grows until you press it again.</p>", "Recording vox, bar 13"),
    fig("Perform the song: launches written down", surface(wr, [OFF] * 32, [OFF] * 16, [LGREY, LGREY, LGREY, OFF], knobs=[1] + [0] * 7, marks=[("shift", "R"), ("rec", "L")], btn={"shift": 1}, label=""), wr,
        "<p>A new row, SONG, in the RECORD list (Shift + Record). With WRITE on, press Record in Session Mode and launch clips: every launch lands on the timeline where you made it.</p>"
        "<p>It writes only what it covers: a track\u2019s new item replaces the bars it plays, and everything later on that row stays. Tracks you do not touch are left alone.</p>", "Song: write what the session plays"),
)

# ------------------------------------------------------------------ back to the arrangement
awayv = V(play=18.5, run=True, at=17, trk=2, away=[2], loop=None)
backv = V(play=18.5, run=True, at=17, trk=2)
away = figs(
    fig("A track has left", draw(awayv, label=""), rest(awayv),
        "<p>Launch a clip in Session Mode and its track leaves the arrangement. Here its row goes grey and dotted, and its button comes and goes. No blue on it: the song is not playing it.</p>",
        "Track 3 plays its session"),
    fig("Press its button: it comes back", draw(backv, scr=toast("TRACK 3", "ARRANGE"), marks=[("trk3", "L")], label=""), toast("TRACK 3", "ARRANGE"),
        "<p>The first click chooses the row, the next brings it back, from wherever the playhead is. Everything at once: Shift + wheel press with nothing chosen, ALL BACK.</p>",
        "Track 3 plays the arrangement"),
)
away += scrs([(lst(["LANES", "TAKE LOOP", "ALL BACK"], 2, "*"), "Shift + wheel press, nothing chosen. TAKE LOOP chooses every item that starts in the loop, on all eleven rows")])

# ------------------------------------------------------------------ lanes
def icon_lane(s):
    bars_under(s)
    for a, b, c, d in [(0, 22, 24, 22), (24, 22, 56, 36), (56, 36, 104, 25), (104, 25, 127, 25)]:
        s.line(a, b, c, d), s.line(a, b + 1, c, d + 1)
    s.fill(52, 32, 9, 9)


PTS = [(3, .8), (7, .35), (13, .7)]
DCOLS = [4, 3, 3, 2, 1, 2, 3, 4]                         # a curve drawn on the pads: each column's height
DRAWN = [(1 + c * 2, HEIGHTS[h - 1]) for c, h in enumerate(DCOLS)]
lv = V(play=5, trk=1)
ls = ruler(lv)
for b, _ in PTS:
    ls[b - 1] = TRK[1]
dls = ruler(V(play=5, trk=1))
for b, _ in DRAWN:
    dls[b - 1] = TRK[1]
lanes = figs(
    fig("Press the wheel with nothing chosen: the row\u2019s lanes", draw(lv, scr=lane("LEVEL", PTS, lv), step=ls, knobs=[.7] + [0] * 7, marks=[("wheel", "L")], label=""), lane("LEVEL", PTS, lv),
        "<p>One lane, large, over the same bars as the pads. The wheel walks the lanes: LEVEL, PAN, SEND A, SEND B, MUTE, then any device value that has one. Steps with a point are in the track\u2019s colour. Back leaves.</p>",
        "Level, track 2, 3 points"),
    fig("Hold a step, turn knob 1: a point", draw(lv, scr=card("LEVEL", lambda s: icon_lane(s), "-9.5 DB"), step=[WHITE if i == 6 else c for i, c in enumerate(ls)], knobs=[.4] + [0] * 7, marks=[("step7", "L"), ("knob1", "R")], label=""),
        card("LEVEL", lambda s: icon_lane(s), "-9.5 DB"),
        "<p>The gesture that locks a value on a step in a clip. Delete held + a step takes a point out; Delete held + wheel press clears the lane.</p>"
        "<p>Or <b>Record on, turn the knob</b> while it plays. That works today with KNOBS on LANES.</p>", "Level, bar 7, minus 9.5 decibels"),
    fig("Hold a step, press a later one: a ramp", draw(lv, scr=card("BEND", p_bend(.5), "+50"), step=[WHITE if i in (2, 12) else mix(TRK[1], .34) if 2 < i < 12 else c for i, c in enumerate(ls)],
        knobs=[.7, .75] + [0] * 6, marks=[("step3", "L"), ("step13", "L"), ("knob2", "R")], label=""), card("BEND", p_bend(.5), "+50"),
        "<p>A ramp from the first step\u2019s value to the second\u2019s, with a point made at each end if there is none. The steps between light dim in the track\u2019s colour.</p>"
        "<p><b>Knob 1</b>: the value at the end. <b>Knob 2</b>: BEND, from \u2212100 (rises late) through 0 (straight) to +100 (rises early). One step of undo when you let go.</p>",
        "Ramp, bars 3 to 13, bend plus 50"),
    fig("In a lane, the pads draw", draw(lv, scr=lane("LEVEL", DRAWN, lv), pad=lane_pads(DCOLS, 1), step=dls, knobs=[.7] + [0] * 7, marks=[("pad29", "R"), ("pad8", "R")], label=""), lane("LEVEL", DRAWN, lv),
        "<p>While a lane is open, the pads are its drawing surface. A column is a pad\u2019s time, a row a quarter of the range: the top row high, the bottom low. How hard you press sets the height inside that quarter. The lane lights as columns, filled up to its height.</p>"
        "<p><b>Press a pad</b>: a point at that time and height. <b>Hold one, press another</b>: a ramp between them, which knob 2 bends. For the exact value, hold the step under it and turn knob 1.</p>",
        "Level drawn, 8 points"),
)


# ------------------------------------------------------------------ the control map
MAP = [
    ("Pad with an item", "Chooses it", "Picks it up: wheel moves it, a pad sets an end, a step cuts it, Plus / Minus change row", "Opens its notes", "New"),
    ("Empty pad", "Lets go of what is chosen, or pastes", "Lays a clip: wheel picks, let go lays", "Nothing", "New"),
    ("Step", "Playhead there; while playing, on the launch quantize", "With a second step: the loop", "Plays from there", "Clash 1"),
    ("Wheel, turn", "Along the song; with Shift, zoom", "With an item held: moves it", "", "Clash 2"),
    ("Wheel, press", "The chosen item\u2019s notes; nothing chosen, the row\u2019s lanes. With Shift, the list", "", "", "As in the chain: a press goes in"),
    ("Back", "One thing back: a hold, a paste, a choice, the lanes, then out to SESSION", "", "", "Same idea"),
    ("Session", "The chosen track\u2019s pads, and back here", "The left-hand Shift", "", "Clash 3"),
    ("Shift + Session", "Returns and master, as today", "", "To the arranger from anywhere; again, back where you were", "Clash 6"),
    ("Track button", "Chooses the row; again, brings it back to the arrangement", "Its name; with Volume its level, with the wheel its pan", "", "Clash 7: as Note Mode; in Session Mode they launch scenes"),
    ("Plus / Minus", "Tracks 1\u20134, 5\u20138, returns and master", "", "", "Session moves scenes by one"),
    ("Left / Right", "A screenful back or on; with Shift, the song\u2019s start or end", "With an item held: a step earlier or later", "", "Same idea as pages"),
    ("Loop", "Loop on or off", "The steps are the whole song", "", "Clash 4"),
    ("Copy, Delete", "Nothing alone", "With a pad: that item. With a wheel press: what is chosen", "", "Same rules: in Session Mode + a pad is that clip, + a track button that scene"),
    ("Mute", "Nothing alone", "With a track button: mutes it; with Shift too, solo", "", "As Note Mode; in Session Mode it is Mute + the S1 step"),
    ("Knobs 1\u20134", "START, LENGTH, LEFT EDGE, CLIP of the chosen item", "", "", "Dark with nothing chosen"),
    ("Knobs 5\u20138", "LOOP FROM, LOOP LEN, TEMPO, ZOOM", "", "", "Always lit"),
    ("Play", "Plays the arrangement, or stops; with Shift, from the top", "", "", "Same"),
    ("Record", "Audio row: records here. Note row: Record on, for its pads. With Shift, the RECORD list", "", "", "One new row, SONG"),
    ("Shift + step", "1, 2, 3, 5, 6 and 12 as today; 14 a new empty clip at the playhead; 15 the chosen item again after itself", "", "", "14 and 15 replace today\u2019s jobs here (a new clip in the first empty slot; the loop doubled). The other eight are dark and say why"),
    ("Undo, Capture, Sampling, Volume", "As today", "As today", "", "Same"),
]
cmap = '<div class="scroll"><table class="stack"><thead><tr><th>Control</th><th>Click or turn</th><th>Hold (300 ms)</th><th>Double click</th><th>Against today</th></tr></thead><tbody>%s</tbody></table></div>' % "".join(
    "<tr>%s</tr>" % "".join('<td data-l="%s"%s>%s</td>' % (h, ' class="clash"' if c.startswith("Clash") else "", c)
                            for h, c in zip(("Control", "Click or turn", "Hold", "Double click", "Today"), row)) for row in MAP)
clashes = """<ol class="clashes">
<li><b>Steps.</b> In Session Mode they are mute and arm, two a track. Here they are the ruler. Muting is Mute + a track button.</li>
<li><b>Wheel with something held.</b> With a step held it changes the note\u2019s length. With an item held it moves the item; length is a second pad.</li>
<li><b>Session button.</b> From Note Mode it returns to the arranger if that is where you were, not to SESSION. SESSION is one Back further.</li>
<li><b>Loop.</b> In Note Mode a click opens the clip\u2019s pages, in Session Mode it is the stop mode. Here it switches the song\u2019s loop.</li>
<li><b>Rows and columns.</b> Tracks are columns in Session Mode and rows here, as they are on the track buttons and on the page.</li>
<li><b>Shift + Session.</b> A single click still opens the returns and the master, but now after the double-click window (300 ms, FD_DOUBLE_MS), since Shift + a double click is the way to the arranger from anywhere. On the TRACK to SEND B boxes a click flips the mixer\u2019s columns today; a double click there must still go to the arranger.</li>
<li><b>Track buttons.</b> In Session Mode they launch scenes, ignore Shift, and Mute there is Mute + the S1 step. Here, as in Note Mode, they choose a row, Shift swaps the banks and Mute + the button mutes. The arranger is entered from Session Mode, so the hand meets both.</li></ol>"""

QS = [
    ("The main view", "A, the map: tracks down, time across, the steps as the ruler.", "directions"),
    ("The way in", "ARRANGE on the Session wheel, left of SESSION (today\u2019s CLIP, renamed). Inside, the Session button flips between the chosen track\u2019s pads and the arranger. Shift + a double click of Session: the arranger from anywhere.", "in"),
    ("A clip held, the wheel turned", "It moves. Its length is a second pad pressed while it is held.", "items"),
    ("Laying a clip on an empty place", "Hold the empty pad, turn the wheel to pick the clip, let go to lay it. A stray touch adds nothing.", "lay"),
    ("Lanes, first version", "See a lane, points on steps, record knob moves, clear. And curves: a ramp between two steps that knob 2 bends, and the pads as a drawing surface.", "lanes"),
    ("Beats or seconds", "Readings only. The grid stays in steps and bars.", "seconds"),
    ("Returns and master", "Shift + a click of Session, as today. The arranger takes Shift + a double click.", "in"),
    ("Zoom", "From 8 bars a pad in to 1/32. Finer places than a sixteenth are new engine work, so a press lands where it looks.", "around"),
    ("The playhead over a name", "As drawn: a solid line in front.", "around"),
    ("Linked or own (after the review)", "An item with a clip of its own has a white-tinted first pad and a folded corner on the screen. Linked items look as before.", "lights"),
    ("Ways to do one thing", "Knob 7 SONG goes; knob 7 is TEMPO. The other two ways stay: Left / Right and the wheel, knob 1 and a held item with the wheel, a double click and a wheel press for notes.", "around"),
    ("A step clicked while playing", "The jump lands on the project\u2019s launch quantize.", "play"),
    ("A second click of the track button", "Kept: it brings the track back to the arrangement.", "back"),
    ("SONG: WRITE", "It writes only what it covers; later items on the row stay.", "record"),
    ("Names that do not fit", "Cut to fit, as drawn; the whole name shows in the header when the item is chosen.", "around"),
    ("Add or cut bars on every row", "Now: the loop marks the bars; ADD BARS and CUT BARS in the Shift + wheel press list. New engine work.", "time"),
    ("Drawing heights on the pads", "The row picks the quarter, how hard you press the height inside it.", "lanes"),
]
questions = '<ol class="qs">%s</ol>' % "".join('<li><h3>%s</h3><p>%s <a href="#%s">See it</a></p></li>' % q for q in QS)

# ------------------------------------------------------------------ the page
CSS = """
:root{color-scheme:dark;--bg:#0f1219;--pan:#1a1e2a;--ln:#343b4d;--ink:#eae6d4;--dim:#a9b0c3;--lime:#beff3c;--or:#ff8a3c}
*{box-sizing:border-box;min-width:0}html{scroll-padding-top:60px}
body{margin:0;background:var(--bg);color:var(--ink);font:17px/1.5 system-ui,-apple-system,"Segoe UI",sans-serif;overflow-x:clip}
header,section,nav{padding-inline:max(16px,4vw)}header,section>*,header>*{max-width:1400px;margin-inline:auto}
header{padding-top:28px;padding-bottom:8px}h1{font-size:clamp(32px,5vw,50px);line-height:1.05;margin:0 auto 12px}
h2{font-size:clamp(26px,3.4vw,36px);line-height:1.1;margin:0 auto 8px}h3{font-size:19px;line-height:1.25;margin:0 0 6px}h3 b{color:var(--lime);margin-right:4px}
p{margin:0 0 8px;max-width:68ch}.lead{color:var(--dim);margin-bottom:20px}header p,.lead{margin-inline:auto;max-width:1400px}
section{padding-block:40px;border-top:1px solid var(--ln)}
nav{position:sticky;top:0;z-index:2;background:var(--bg);border-block:1px solid var(--ln);overflow-x:auto;scrollbar-width:none;display:flex;gap:4px}nav::-webkit-scrollbar{display:none}
nav a{flex:none;padding:11px 10px;color:var(--ink);text-decoration:none;font-size:15px}nav a:hover,nav a:focus-visible{color:var(--lime)}nav a.q{color:var(--or)}
a{color:var(--lime)}
.figs{display:grid;grid-template-columns:repeat(2,minmax(0,1fr));gap:20px}.figs.three{grid-template-columns:repeat(3,minmax(0,1fr))}
figure{margin:0;background:var(--pan);border:1px solid var(--ln);border-radius:10px;padding:14px;scroll-margin-top:64px}
.rec{border:3px solid var(--lime)}
.mv{display:block;width:100%;height:auto}.mv text{text-anchor:middle;font-family:system-ui,-apple-system,sans-serif}
.mv image,.scr{image-rendering:pixelated}.scr{display:block;width:264px;max-width:100%;height:auto;border-radius:4px;border:4px solid #060608;background:#060608}
figcaption{display:grid;grid-template-columns:auto minmax(0,1fr);gap:18px;margin-top:14px;font-size:16px}
.three figcaption{grid-template-columns:1fr}
.say{color:var(--dim);font-size:15px;margin:0}
.scrs{display:grid;grid-template-columns:repeat(auto-fill,minmax(230px,1fr));gap:14px;margin-top:20px}.scrs figure{padding:10px}.scrs figcaption{display:block;margin-top:8px;font-size:15px}
.lights{list-style:none;padding:0;margin:0 auto 16px;display:grid;grid-template-columns:repeat(auto-fit,minmax(250px,1fr));gap:10px 22px}
.kinds{display:flex;gap:24px;align-items:center;flex-wrap:wrap;margin:8px 0 16px}.kinds .scr{width:264px;max-width:100%}.kinds h3{margin:0 0 6px;font-size:17px}.kinds ul{margin:0 0 8px;padding-left:18px;font-size:16px;line-height:1.4}.kinds p{margin:0;font-size:16px;max-width:52ch}
.lights li{display:flex;gap:12px;align-items:center;font-size:16px;line-height:1.3}.lights svg{width:44px;height:32px;flex:none}
.scroll{overflow-x:auto}table{border-collapse:collapse;width:100%;font-size:15.5px;line-height:1.4}
th,td{text-align:left;vertical-align:top;padding:9px 12px 9px 0;border-bottom:1px solid var(--ln)}td:first-child{font-weight:650}td:last-child{color:var(--dim)}th{color:var(--dim);font-weight:600}
td.clash{color:var(--or)!important;font-weight:650}
.clashes li{margin-bottom:8px;max-width:75ch}.clashes{padding-left:22px}
.qs{padding-left:0;list-style:none;counter-reset:q}.qs li{counter-increment:q;position:relative;padding:14px 0 10px 62px;border-bottom:1px solid var(--ln)}
.qs li::before{content:counter(q);position:absolute;left:0;top:8px;font-size:42px;line-height:1.05;font-weight:700;color:var(--or)}.qs h3{max-width:60ch}
.mark{display:inline-block;width:1.5em;height:1.5em;border-radius:50%;background:var(--lime);color:#14181d;font-weight:700;font-size:.85em;text-align:center;line-height:1.5em}
@media(max-width:1100px){.figs.three{grid-template-columns:1fr}.three figcaption{grid-template-columns:auto minmax(0,1fr)}.figs:not(.three) figcaption{grid-template-columns:1fr}}
@media(max-width:720px){.figs{grid-template-columns:1fr}}
@media(max-width:560px){figure{padding:10px}.scr{width:100%}figcaption,.three figcaption{grid-template-columns:1fr}.scrs{grid-template-columns:repeat(2,minmax(0,1fr));gap:10px}
.stack thead{display:none}.stack tr{display:block;padding:10px 0;border-bottom:1px solid var(--ln)}.stack td{display:block;border:0;padding:2px 0}.stack td:first-child{font-size:18px}
.stack td:not(:first-child)::before{content:attr(data-l) ": ";color:var(--dim);font-weight:400}.stack td:empty{display:none}}
"""
NAV = [("directions", "Directions"), ("lights", "Lights"), ("in", "In and out"), ("around", "Moving around"), ("play", "Play and loop"), ("items", "Items"), ("lay", "Lay and copy"),
       ("record", "Record"), ("back", "Back to the song"), ("lanes", "Lanes"), ("map", "Control map")]
page = """<!DOCTYPE html>
<html lang="en"><head><meta charset="utf-8"><title>Arranger on the Move</title>
<meta name="claude:search" content="A design artboard for arranging a song on the Ableton Move hardware with the Fever Dream groovebox. Dark page with drawings of the whole Move in each state: screen, pads, steps, knobs and lights. Three directions for the main view, the recommended one worked through every task, a control map, and the owner\u2019s decisions. A UI mock-up, not a working tool.">
<meta name="viewport" content="width=device-width,initial-scale=1"><style>%s</style></head><body>
<svg width="0" height="0" style="position:absolute" aria-hidden="true">%s</svg>
<header><h1>The arranger on the Move</h1>
<p><b>The pads become a map of your song.</b> Four tracks down, time across, the steps as the ruler. You can arrange, record and play a whole song with no browser. Nothing here is built yet.</p>
<p>In the pictures, <span class="mark">L</span> is your left hand and <span class="mark">R</span> your right. The lime rings are only drawn on; they are not lights. <a href="#questions">The owner\u2019s decisions</a> are at the end.</p></header>
<nav aria-label="Sections"><a class="q" href="#questions">Decisions</a>%s</nav>
%s</body></html>
""" % (CSS, CHASSIS, "".join('<a href="#%s">%s</a>' % n for n in NAV), "".join([
    sec("directions", "Three ways it could look", "The same song at the same moment, bar 6. The rest of this page works out A.", directions),
    sec("lights", "What the lights mean", "A pad in two colours is one that comes and goes between them. The returns and the master have their own colours. On the pads, blue is only ever the arrangement.", lights),
    sec("in", "In and out", "All with the left hand.", inout),
    sec("around", "Moving around a long song", "The pads show sixteen steps of time and four rows. You move that window.", around),
    sec("play", "Play from here, and the loop", "The steps are the ruler, so this never leaves the bottom row.", playloop),
    sec("items", "Choose, move, trim, split, delete", "Press an item to choose it. Hold it to do something with it.", items),
    sec("lay", "Lay a clip, copy a clip", "From the session onto the timeline, without leaving the arranger.", laying),
    sec("record", "Record onto the timeline", "Where it lands follows the page\u2019s rule: come from the arranger and it lands on the timeline, come from the clips and it lands in a slot.", recording),
    sec("back", "Take a track back to the arrangement", "Blue means the song is playing it. Grey means it plays its session.", away),
    sec("lanes", "Automation lanes: how far to go first", "My advice: see them, put points on steps, record them, clear them. Drawing stays on the page.", lanes),
    sec("map", "Every control", "Orange clashes with what the control does today; each is explained under the table.", cmap + clashes),
    sec("questions", "Decided", "The owner\u2019s answers, 20 December 2026. The builder builds this page as it stands.", questions)]))

if __name__ == "__main__":
    out = os.path.normpath(os.path.join(HERE, "..", "index.html"))
    with open(out, "w", encoding="utf-8") as f:
        f.write(page)
    print(out, len(page) // 1024, "KB", page.count("data:image"), "pictures")
