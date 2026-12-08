#!/usr/bin/env python3
# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""Feverdream's own drum maps for GRIII (docs/DEVICES-PLAN.md 11.6): python3 tools/griii_maps.py > core/griii_maps.h

Twenty-five maps in a 5 x 5 square, each three parts (BD, SD, HH) of 32 steps a bar, a level 0..255 a step.
They are made here, by the rules below, and are the project's own: nothing in this file or its output is taken
from any other instrument's tables or code.

X, left to right, is the style: 0 four on the floor, 1 straight rock, 2 funk, 3 broken beat, 4 dotted.
Y, bottom to top, is how busy: 0 half-time and bare, 2 plain, 4 full, with ghost notes and rolls.
A style's main hits are high levels (heard at low density), its second hits come in near the middle, and what
is left fills in by its place in the bar as density rises."""
# a style: for each part, the main hits and the second hits, as sixteenths 0..15 of the bar, strongest first
STYLE = [
    dict(BD=([0, 8, 4, 12], [14]),            SD=([4, 12], [15]),          HH=([2, 6, 10, 14], [0, 4, 8, 12])),
    dict(BD=([0, 8, 10], [14, 3]),            SD=([4, 12], [15, 7]),       HH=([0, 4, 8, 12, 2, 6, 10, 14], [15, 7])),
    dict(BD=([0, 10, 6], [3, 13]),            SD=([4, 12], [7, 9, 15]),    HH=([0, 2, 4, 6, 8, 10, 12, 14, 3, 11], [7, 15, 1, 9])),
    dict(BD=([0, 10], [7, 15, 3]),            SD=([4, 13], [9, 14, 11]),   HH=([0, 2, 4, 8, 10, 12, 14, 7], [3, 11, 15])),
    dict(BD=([0, 6, 12, 3, 10], [14]),        SD=([6, 12], [3, 9]),        HH=([2, 5, 8, 11, 14], [0, 4, 6, 12])),
]
PARTS = ("BD", "SD", "HH")

def level(x, y, part, s):
    main, second = STYLE[x][part]
    pi = PARTS.index(part); jit = (s * 37 + x * 11 + y * 7 + pi * 53) % 16
    if s % 2 == 0:
        p = s // 2
        if p in main:
            k = main.index(p); v = 255 - 6 * k
            if k >= 2: v -= 22 * max(0, 2 - y)            # bare at the bottom: only the first two main hits stay loud
            return max(180, v)
        if p in second: return 150 - 10 * second.index(p) + (y - 2) * 25 + jit // 2
        beat = 40 if p % 4 == 0 else 22 if p % 2 == 0 else 8            # the other sixteenths fill in by their place: beats, eighths, the rest
        return round((20 + y * 12 + beat + jit * 2) * (0.6, 0.7, 1.3)[pi])   # the bass drum fills least, the hats most
    v = max(0, (y - 2) * 12) + jit                                      # between the sixteenths: only when busy
    if part == "SD" and s >= 27: v += 12 + y * 12                       # a roll into the next bar
    if part == "HH" and x >= 2: v += y * 6
    return v

def main():
    print("/* SPDX-License-Identifier: MPL-2.0 */")
    print("/* This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not")
    print(" * distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/. */")
    print("/* GRIII's drum maps, Feverdream's own (docs/DEVICES-PLAN.md 11.6). Made by tools/griii_maps.py: change that, not this.")
    print(" * GR_MAPS[y * 5 + x][part][step]: x the style, y how busy, part 0 BD 1 SD 2 HH, 32 steps a bar, a level 0..255. */")
    print("static const unsigned char GR_MAPS[25][3][32] = {")
    for y in range(5):
        for x in range(5):
            print("    { /* x %d y %d */" % (x, y))
            for part in PARTS:
                print("        { " + ", ".join("%3d" % max(0, min(255, level(x, y, part, s))) for s in range(32)) + " },")
            print("    },")
    print("};")

if __name__ == "__main__": main()
