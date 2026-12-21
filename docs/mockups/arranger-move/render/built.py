# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""The built screens beside the mockup's (docs/M0-AUDIT.md 620). Run from the repository's root after `make test`, which
draws build/shots/arr-*.pgm from tests/arr6*.txt:

    python3 docs/mockups/arranger-move/render/built.py

writes docs/mockups/arranger-move/built/: each screen as the build draws it, the mockup's beside it, a picture of where
they differ (white: both, red: the build only, blue: the mockup only) and index.html with the count of dots that differ."""
import html
import os
import sys

from PIL import Image

sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from draw import *  # noqa: E402,F403

ROOT = os.path.normpath(os.path.join(HERE, "..", "..", "..", ".."))
OUT = os.path.normpath(os.path.join(HERE, "..", "built"))
LOOP = (5, 8)
# (the build's shot, the mockup's screen, what it is)
CASES = [
    ("arr-belt", lambda: belt(ic_arr, "ARRANGE", right=[ic_clip, ic_trk]),
     "ARRANGE on Session Mode's belt. The boxes beside it are today's SESSION and TRACK, which the mockup drew as stand-ins; the conveyor's dashes are the house belt's"),
    ("arr-rest", lambda: rest(V(play=5, loop=LOOP, trk=1)), "You are in: bar 5, the loop on bars 5 to 12, track 2 chosen"),
    ("arr-play", lambda: rest(V(play=6.5, run=True, loop=LOOP, trk=1)), "The song plays, bar 6 beat 3"),
    ("arr-zoom", lambda: rest(V(at=5, step=4, play=6.25, run=True, loop=LOOP, trk=1)), "Zoom in: a step is a beat, bars 5 to 8"),
    ("arr-low", lambda: rest(V(rows=4, trk=5, play=5, loop=LOOP)), "Minus: tracks 5 to 8"),
    ("arr-strips", lambda: rest(V(rows=8, trk=8, at=9, play=13, loop=LOOP)), "Minus again: return A, return B, the master"),
    ("arr-pages", lambda: songpages(V(at=17, play=6, loop=(17, 8), trk=1), "BARS 17-32"), "Loop held: the song whole, page 2"),
    ("arr-card-tempo", lambda: card("TEMPO", p_tempo, "120 BPM"), "Knob 7: TEMPO"),
    ("arr-card-zoom", lambda: card("ZOOM", p_zoom(2), "2 BARS"), "Knob 8: ZOOM, 2 bars a pad"),
    ("arr-card-zoom32", lambda: card("ZOOM", p_zoom(1), "1/32"), "Knob 8 all the way: 1/32"),
    ("arr-fromhere", lambda: rest(V(play=9, run=True, loop=None, trk=1)), "Play from here: step 9 double clicked"),
    ("arr-loop", lambda: rest(V(play=9, run=False, loop=(9, 4), trk=1)), "The loop set with two fingers: bars 9 to 12"),
    ("arr-loopoff", lambda: rest(V(play=9, loop=(9, 4), loop_on=False, trk=1)), "Loop's click: the loop off, its bars kept as dashes"),
    ("arr-card-loopfrom", lambda: card("LOOP FROM", p_loop(32, 96), "BAR 5"), "Knob 5: LOOP FROM"),
    ("arr-card-looplen", lambda: card("LOOP LEN", p_loop(32, 96), "8 BARS"), "Knob 6: LOOP LEN"),
    ("arr-card-loopoff", lambda: card("LOOP LEN", p_loop(32, 96, 0), "OFF"), "Knob 6 all the way down: OFF"),
    ("arr-chosen", lambda: rest(V(play=5, loop=LOOP, trk=1, sel=[(1, 5)]), "SUB 1"), "An item clicked: chosen, its name in the header"),
    ("arr-move", lambda: card("SUB 1", p_move(V(s=song(r1=[(9, 8, "SUB 1"), (17, 8, "SUB 2"), (25, 4, "SUB 1")]), play=5, trk=1, sel=[(1, 9)], ghost=[(1, 5, 8)])), "BAR 9"),
     "Held, the wheel: where it would land, where it was in dots"),
    ("arr-len", lambda: card("SUB 1", p_len, "12 BARS"), "Held, a later pad: its end there. The box has the item's own name; the mockup's says SUB 2 on every card"),
    ("arr-split", lambda: card("SPLIT", p_left, "BAR 9"), "Held, a step: cut there. The item's own name in the box, as above"),
    ("arr-many", lambda: rest(V(play=5, loop=LOOP, trk=2, sel=[(0, 5), (1, 5), (2, 9)]), "3 ITEMS"), "Several, with the Session button held"),
    ("arr-laid", lambda: rest(V(s=song(r2=[(1, 4, "STABS"), (9, 6, "CHORDS"), (17, 4, "STABS"), (21, 4, "STABS"), (33, 8, "CHORDS")]), play=5, loop=LOOP, trk=2, sel=[(2, 1)]), "STABS"),
     "An empty pad held, the wheel, let go: laid"),
    ("arr-card-start", lambda: card("START", p_start, "BAR 17"), "Knob 1: START"),
    ("arr-card-length", lambda: card("LENGTH", p_len, "8 BARS"), "Knob 2: LENGTH"),
    ("arr-card-left", lambda: card("LEFT EDGE", p_left, "BAR 18"), "Knob 3: LEFT EDGE"),
    ("arr-card-clip", lambda: card("CLIP", p_clip(1, 4), "SUB 2"), "Knob 4: CLIP. A box for each of the row's clips that holds something (2 here); under them the clip's real notes, where the mockup drew made-up ones"),
    ("arr-list", lambda: lst(["ITS NOTES", "DUPLICATE", "SPLIT"], 1, "*"), "Shift + a press: the item's list, drawn as every list on the Move is (its name on a bar along the top)"),
    ("arr-cut", lambda: toast("SUB 1", "CUT"), "Delete held + a press: the house message, a line higher than the mockup's"),
    ("arr-copied", lambda: toast("CHORDS", "COPIED"), "Copy held + an item: the house message"),
    ("arr-undo-move", lambda: toast("UNDO", "MOVE ITEM"), "Undo names what it undid: the house message"),
    ("arr-lane", lambda: lane("LEVEL", [(3, .8), (7, .35), (13, .7)], V(play=5, trk=1)), "A press with nothing chosen: the row's lanes, LEVEL"),
    ("arr-bend", lambda: card("BEND", p_bend(.5), "+50"), "A ramp, knob 2: BEND. The curve is the one the engine plays (4 to the power of -BEND / 100); the mockup drew another of the same sense"),
    ("arr-rest-sec", lambda: rest(V(play=6.5, loop=LOOP, trk=1), secs=True), "TIME at seconds: at rest"),
    ("arr-start-sec", lambda: card("START", p_start, secs_text(17, 1)), "TIME at seconds: START"),
    ("arr-len-sec", lambda: card("LENGTH", p_len, "16.0 SEC"), "TIME at seconds: LENGTH"),
    ("arr-time", lambda: opts_time(1), "TIME in the list for nothing chosen, drawn as every list on the Move is"),
    ("arr-rec-note", lambda: toast("RECORDING", "BAR 13"), "Record, come from the arranger, over nothing: the house message"),
    ("arr-added", lambda: toast("ADDED", "4 BARS"), "ADD BARS done: the house message"),
    ("arr-reclist", lambda: setrows([("KNOBS", "CLIPS"), ("SONG", "WRITE"), ("COUNT IN", "1 BAR")], 1), "SONG in the RECORD list, drawn as that list is; REC QUANT, which it had, is the third row"),
]


def load(path):
    im = Image.open(path)
    return [[1 if im.getpixel((x * 4 + 1, y * 4 + 1)) else 0 for x in range(128)] for y in range(64)]


def pic(rows, name):
    im = Image.new("RGB", (128, 64))
    for y in range(64):
        for x in range(128):
            im.putpixel((x, y), rows(x, y))
    im.resize((512, 256), Image.NEAREST).save(os.path.join(OUT, name))


def main():
    os.makedirs(OUT, exist_ok=True)
    out = []
    for shot, mock, what in CASES:
        src = os.path.join(ROOT, "build", "shots", shot + ".pgm")
        if not os.path.exists(src):
            print("no", src, "- run make test first")
            continue
        b, m = load(src), mock()
        n = sum(1 for y in range(64) for x in range(128) if b[y][x] != (1 if m.get(x, y) else 0))
        ink, bg = (238, 240, 232), (6, 6, 8)
        pic(lambda x, y: ink if b[y][x] else bg, shot + ".png")
        pic(lambda x, y: ink if m.get(x, y) else bg, shot + "-mockup.png")
        pic(lambda x, y: (255, 255, 255) if b[y][x] and m.get(x, y) else (255, 40, 40) if b[y][x] else (40, 160, 255) if m.get(x, y) else (0, 0, 0), shot + "-diff.png")
        out.append((shot, what, n))
        print("%-18s %4d dots differ" % (shot, n))
    rows = "".join('<tr><td>%s</td><td><img src="%s.png" alt="built"></td><td><img src="%s-mockup.png" alt="mockup"></td><td><img src="%s-diff.png" alt="where they differ"></td><td>%d</td></tr>'
                   % (html.escape(w), s, s, s, n) for s, w, n in out)
    page = ('<!DOCTYPE html><html lang="en"><head><meta charset="utf-8"><title>The arranger on the Move: built beside the mockup</title>'
            '<style>body{background:#0f1219;color:#eae6d4;font:16px system-ui,sans-serif;margin:24px}img{width:256px;image-rendering:pixelated}'
            'td{padding:6px 10px;vertical-align:top;border-bottom:1px solid #343b4d}th{text-align:left;color:#a9b0c3}</style></head><body>'
            '<h1>The arranger on the Move: built beside the mockup</h1><p>Each screen as the build draws it (tests/arr6*.txt), the mockup\u2019s '
            '(render/draw.py) and where they differ: white both, red the build only, blue the mockup only.</p>'
            '<table><tr><th>Screen</th><th>Built</th><th>Mockup</th><th>Difference</th><th>Dots</th></tr>%s</table></body></html>\n') % rows
    with open(os.path.join(OUT, "index.html"), "w", encoding="utf-8") as f:
        f.write(page)


if __name__ == "__main__":
    main()
