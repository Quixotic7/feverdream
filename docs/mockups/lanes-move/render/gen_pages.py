# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""LANES on the Move, the pad's name on the pages inside LANES: today beside the proposal, over the simulator's own
screens (render/base-page-*.png). Run from the repository's root: python3 docs/mockups/lanes-move/render/gen_pages.py"""
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "design", "tools")))
from gfx import Scr  # noqa: E402

LIME, INK = (190, 255, 60), (238, 240, 232)


def base(name):
    im = Image.open(os.path.join(HERE, "base-page-%s.png" % name)).convert("L")
    s = Scr()
    for y in range(64):
        for x in range(128):
            if im.getpixel((x, y)) > 127:
                s.set(x, y)
    return s


def head(s, lit, words, pad, end):
    """The header's words from x 1, the pad's name after them in a slot that ends at x end (the page marks follow)."""
    x0 = 1 + len(words) * 6
    s.fill(x0, 0, end + 1 - x0, 8 if lit else 7, 1 if lit else 0)
    if lit:
        s.fill(0, 0, x0, 8, 1)
    else:
        s.fill(0, 0, x0, 7, 0)
    s.t5(1, 0, words, 0 if lit else 1)
    room = (end - (x0 + 6)) // 6
    if pad:
        s.t5(x0 + 6, 0, pad[:room], 0 if lit else 1)
    return x0 + 6, room


ROWS = [("rest", 0, "LANES", "AT REST"), ("trig", 1, "LANES:TRIG", "TRIG"), ("clip", 1, "LANES:CLIP", "CLIP"),
        ("lane", 1, "LANES:LANE", "LANE")]


def main():
    """Today, then the pad's name in place of LANES (the owner, 13 Dec 2026: LANES takes too much of the header)."""
    K = 3
    w, h = 128 * K + 16, 64 * K + 16
    cols = [("TODAY (BETA 17)", None), ("PROPOSED: SNARE", "SNARE"), ("A LONG NAME: CLOSED HAT", "CLOSED HAT")]
    sheet = Image.new("RGB", (60 + 3 * (w + 16) + 10, 40 + 4 * (h + 26) + 10), (24, 24, 27))
    d = ImageDraw.Draw(sheet)
    for c, (title, pad) in enumerate(cols):
        d.text((70 + c * (w + 16), 10), title, fill=INK)
    for r, (b, lit, words, name) in enumerate(ROWS):
        y = 34 + r * (h + 26)
        d.text((10, y + h // 2), name, fill=INK)
        for c, (title, pad) in enumerate(cols):
            s = base(b)
            new = pad and b != "clip"                        # CLIP's values are the clip's, not a pad's: as today
            say = (pad + words[5:]) if new else words        # the pad's name where LANES was
            head(s, lit, say, None, 106 if lit else 97)
            x = 70 + c * (w + 16)
            sheet.paste(s.image(K), (x, y))
            if new:
                d.rectangle([x + 8 + 1 * K, y + 3, x + 8 + (1 + len(pad) * 6) * K, y + 5], fill=LIME)
    sheet.save(os.path.join(HERE, "..", "02-pages-pad-name.png"))


main()
