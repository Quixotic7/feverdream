# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""LANES on the Move: the mock-up's sheet, drawn over the Move's own screens (render/base-*.png, from build/shots).
Run from the repository's root: python3 docs/mockups/lanes-move/render/gen.py"""
import os
import sys

from PIL import Image, ImageDraw

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "design", "tools")))
from gfx import Scr, w5  # noqa: E402

LIME = (190, 255, 60)
INK = (238, 240, 232)
DIM = (150, 152, 146)


def base(name):
    im = Image.open(os.path.join(HERE, "base-%s.png" % name)).convert("L")
    s = Scr()
    for y in range(64):
        for x in range(128):
            if im.getpixel((x, y)) > 127:
                s.set(x, y)
    return s


def step(s, i, y, note=0, chance=100, cond=0, ratchet=1, lock=0):
    """One cell of the step row, 8 dots wide: the page's three signs in a block of 5 x 5."""
    x = i * 8
    if i % 4 == 0:
        s.hl(x + 1, y + 9, 5)
    if not note:
        s.set(x + 3, y + 4)
        return
    s.fill(x + 1, y + 2, 5, 5)
    if ratchet == 2:                     # two slices: the middle column out
        s.vl(x + 3, y + 2, 5, 0)
    elif ratchet >= 3:                   # three or more: three slices
        s.vl(x + 2, y + 2, 5, 0)
        s.vl(x + 4, y + 2, 5, 0)
    if chance < 100:                     # dithered: every other dot of what is left
        for j in range(5):
            for k in range(5):
                if (k + j) % 2:
                    s.set(x + 1 + k, y + 2 + j, 0)
    if cond:                             # a notch from the upper right corner
        s.fill(x + 4, y + 2, 2, 2, 0)
    if lock:
        s.hl(x + 2, y, 3)


ROW = [dict(note=1), dict(), dict(note=1, chance=50), dict(), dict(note=1, ratchet=2), dict(), dict(note=1, ratchet=3),
       dict(), dict(note=1, cond=1), dict(), dict(note=1, chance=50, ratchet=2, cond=1), dict(), dict(note=1, lock=1),
       dict(), dict(note=1, ratchet=4, chance=70), dict()]


def rest():
    s = base("75-lane-steps")
    s.fill(0, 0, 96, 7, 0)               # the header's name slot: the device, then the chosen pad
    s.t5(1, 0, "LANES")
    s.t5(37, 0, "SNARE")
    s.fill(0, 53, 128, 11, 0)
    for i, c in enumerate(ROW):
        step(s, i, 54, **c)
    return s


def card(head, big, small):
    s = Scr()
    s.fill(0, 0, 128, 9)
    s.t5(2, 1, head, 0)
    s.t5c(64, 16, big, 1, 4)
    s.t5c(64, 48, small, 1, 2)
    return s


def legend(d, x, y):
    items = [("NOTE", dict(note=1)), ("CHANCE", dict(note=1, chance=50)), ("RATCHET 2", dict(note=1, ratchet=2)),
             ("RATCHET 3+", dict(note=1, ratchet=3)), ("CONDITION", dict(note=1, cond=1)),
             ("ALL THREE", dict(note=1, chance=50, ratchet=2, cond=1))]
    k = 12
    for n, (name, c) in enumerate(items):
        s = Scr()
        step(s, 0, 0, **c)
        ox = x + n * 150
        for j in range(5):
            for i in range(5):
                if s.get(1 + i, 2 + j):
                    d.rectangle([ox + i * k, y + j * k, ox + i * k + k - 1, y + j * k + k - 1], fill=INK)
        d.text((ox, y + 5 * k + 8), name, fill=DIM)


def main():
    shots = [("1  AT REST: THE HEADER NAMES THE PAD, THE STEP ROW SHOWS ITS SIGNS", rest()),
             ("2  STEP 13 HELD, CHANCE TURNED: THE PAD'S OWN", card("STEP 13 SNARE", "50%", "CHANCE")),
             ("3  STEP 13 HELD, FUNC TURNED: THE STEP'S", card("STEP 13", "TIE", "+1")),
             ("4  STEP 6 HELD, THE PAD HAS NO NOTE THERE: THE STEP'S", card("STEP 6", "100%", "CHANCE"))]
    K = 4
    w, h = 128 * K + 16, 64 * K + 16
    sheet = Image.new("RGB", (2 * w + 60, 2 * (h + 40) + 170), (24, 24, 27))
    d = ImageDraw.Draw(sheet)
    for n, (title, s) in enumerate(shots):
        x, y = 20 + (n % 2) * (w + 20), 30 + (n // 2) * (h + 40)
        sheet.paste(s.image(K), (x, y))
        d.text((x, y - 16), title, fill=INK)
        if n == 0:                       # mark-up: what is new
            d.rectangle([x + 8 + 36 * K, y + 4, x + 8 + 68 * K, y + 7], fill=LIME)
            d.rectangle([x + 8, y + 8 + 52 * K - 4, x + 8 + 128 * K - 1, y + 8 + 52 * K - 1], fill=LIME)
        elif n == 1:
            d.rectangle([x + 8 + 50 * K, y + 4, x + 8 + 80 * K, y + 7], fill=LIME)
    ly = 30 + 2 * (h + 40) + 10
    d.text((20, ly - 16), "THE STEP ROW'S SIGNS, 12 TIMES THEIR SIZE (THE PAGE'S OWN THREE)", fill=INK)
    legend(d, 20, ly + 6)
    sheet.save(os.path.join(HERE, "..", "01-lanes-move.png"))


main()
