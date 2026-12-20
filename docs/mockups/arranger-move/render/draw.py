# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""The arranger on the Move: the example song, the 128 x 64 screens and the surface with its lights.
gen.py puts them on the page. Screens use design/tools/gfx.py and its one 5 x 7 face."""
import base64
import io
import os
import sys

from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.normpath(os.path.join(HERE, "..", "..", "..", "..", "design", "tools")))
from gfx import Scr, w5  # noqa: E402

BAR = 16
# core/model.c FD_TRACK_RGB; the returns and the master: core/leds.c SX_RGB at full
TRK = [(255, 110, 20), (255, 170, 0), (255, 230, 30), (150, 235, 40), (30, 220, 190), (60, 170, 255), (130, 130, 255),
       (180, 90, 255), (122, 165, 216), (178, 156, 245), (234, 230, 212)]
WHITE, LGREY, GREY, DGREY, OFF = (255, 255, 255), (150, 150, 150), (84, 84, 84), (42, 42, 42), (20, 21, 24)
GREEN, DGREEN, RED, DRED = (0, 224, 80), (0, 74, 28), (255, 32, 32), (90, 14, 14)
BLUE, AMBER = (40, 90, 255), (255, 144, 0)
NAMES = ["KIT", "BASS", "KEYS", "LEAD", "PERC", "VOX", "PAD", "BELL", "RETURN A", "RETURN B", "MASTER"]
SONG = {  # row: (first bar, bars, name)
    0: [(1, 4, "BEAT A"), (5, 8, "BEAT B"), (13, 4, "BEAT A"), (17, 8, "BEAT B"), (25, 6, "BEAT C"), (33, 8, "BEAT B"),
        (41, 4, "BEAT A")],
    1: [(5, 8, "SUB 1"), (17, 8, "SUB 2"), (25, 4, "SUB 1"), (33, 8, "SUB 2")],
    2: [(9, 6, "CHORDS"), (17, 4, "STABS"), (21, 4, "STABS"), (33, 8, "CHORDS")],
    3: [(3, 2, "RISE"), (11, 2, "RISE"), (17, 8, "HOOK"), (37, 4, "HOOK")],
    4: [(9, 8, "SHAKER"), (17, 8, "SHAKER"), (33, 8, "SHAKER")],
    5: [(5, 4, "VOX 1"), (25, 8, "VOX 2"), (37, 8, "VOX 1")],
    6: [(1, 12, "AIR"), (25, 8, "AIR"), (41, 4, "AIR")],
    7: [(13, 4, "BELLS"), (33, 4, "BELLS")],
    8: [(9, 8, "WASH"), (25, 8, "WASH")],
    9: [],
    10: [(13, 4, "SWEEP"), (29, 4, "SWEEP")],
}
SONGLEN = 48
OWN = {(2, 21), (3, 37)}                                # items with a clip of their own (not linked): a white-tinted head, a folded corner
# each row's track kind (core/core.h TY_*), which sets the tab at a clip's left: the returns' clips are sound
KIND = ["KIT", "SYNTH", "SAMPLER", "SYNTH", "KIT", "AUDIO", "SYNTH", "SAMPLER", "AUDIO", "AUDIO", "AUDIO"]
TABW = 4


def tab(s, x, y, h, kind, v=1):
    """the clip's left side, TABW dots wide, square: SYNTH solid, KIT steps, SAMPLER a fine checker, AUDIO a wave"""
    for j in range(h):
        for i in range(TABW):
            if kind == "SYNTH":
                on = True
            elif kind == "KIT":
                on = j % 3 != 2 and 0 < j < h - 1 or i == 0
            elif kind == "SAMPLER":
                on = (i + j) % 2 == 0 or i == 0
            else:
                on = i == 0 or i == 1 + [0, 1, 2, 1][j % 4]
            if on:
                s.set(x + i, y + j, v)


def song(**change):
    """the song with some rows changed: r0=[...]"""
    s = {k: list(v) for k, v in SONG.items()}
    for k, v in change.items():
        s[int(k[1:])] = v
    return s


# ------------------------------------------------------------------ the view and its state
class V:
    """at: the first bar on the pads; step: sixteenths a step button is; rows: the first row; play: the playhead's
    bar; loop: (first bar, bars); sel, rec: (row, an item's first bar); ghost: (row, bar, bars)"""

    def __init__(self, s=None, at=1, step=BAR, rows=0, play=None, run=False, loop=None, loop_on=True, sel=(), away=(),
                 mute=(), trk=0, rec=(), ghost=()):
        self.s, self.at, self.step, self.rows, self.play, self.run = s or song(), (at - 1) * BAR, step, rows, play, run
        self.loop, self.loop_on, self.sel, self.away, self.mute = loop, loop_on, set(sel), set(away), set(mute)
        self.trk, self.rec, self.ghost = trk, set(rec), list(ghost)

    def x(self, t16):
        return (t16 - self.at) * 8 / self.step


def s16(bar):
    return int(round((bar - 1) * BAR))


def tint(c):
    """an own item's first pad: its colour halfway to white, never as white as chosen"""
    return tuple(int(x * 0.55 + 255 * 0.45) for x in c)


def mix(c, k):
    return tuple(int(v * k) for v in c)


def pads(v):
    out = []
    for r in range(4):
        row = v.rows + r
        for c in range(8):
            a = v.at + c * 2 * v.step
            b = a + 2 * v.step
            col, hit, head = OFF, None, 0
            if row < 11:
                for it in v.s[row]:
                    i0, i1 = s16(it[0]), s16(it[0] + it[1])
                    if a <= i0 < b:
                        hit, head = it, 1
                        break
                    if i0 < a < i1:
                        hit = it
            if hit:
                base = LGREY if row in v.away else TRK[row]
                col = (tint(base) if (row, hit[0]) in OWN and row not in v.away else base) if head else mix(base, 0.34)
                if row in v.mute:
                    col = mix(base, 0.2)
                if (row, hit[0]) in v.sel:
                    col = WHITE
                if (row, hit[0]) in v.rec:
                    col = RED
            if v.run and v.play is not None and row < 11 and a <= s16(v.play) < b and not (hit and (row, hit[0]) in v.rec):
                if not hit:
                    col = DGREEN
                elif row not in v.away:
                    col = (BLUE, TRK[row])
            out.append(col)
    return out


def ruler(v):
    out = []
    for i in range(16):
        a = v.at + i * v.step
        col = GREY if i % 4 == 0 else DGREY
        if v.loop and v.loop_on:
            l0, l1 = s16(v.loop[0]), s16(v.loop[0] + v.loop[1])
            if l0 <= a < l1:
                col = WHITE if a == l0 or a + v.step >= l1 else LGREY
        if v.play is not None and a <= s16(v.play) < a + v.step:
            col = GREEN
        out.append(col)
    return out


def tracks(v):
    out = []
    for r in range(4):
        row = v.rows + r
        if row > 10:
            out.append(OFF)
        elif row in v.away:
            out.append((WHITE, GREY) if row == v.trk else (GREY, TRK[row]))
        else:
            out.append(WHITE if row == v.trk else mix(TRK[row], 0.3) if row in v.mute else TRK[row])
    return out


# ------------------------------------------------------------------ the screens
# core/gfx.c TINY: the small 3 x 5 face of the other pages' headers, five rows of three dots, the top row first
TINY = {32: 0o00000, 33: 0o22202, 35: 0o57575, 37: 0o51245, 38: 0o25253, 39: 0o22000, 40: 0o12221, 41: 0o42224, 42: 0o05250, 43: 0o02720, 44: 0o00024, 45: 0o00700, 46: 0o00002, 47: 0o11244, 48: 0o75557, 49: 0o26227, 50: 0o61247, 51: 0o61216, 52: 0o55711, 53: 0o74616, 54: 0o34757, 55: 0o71222, 56: 0o75757, 57: 0o75716, 58: 0o02020, 60: 0o12421, 61: 0o07070, 62: 0o42124, 63: 0o61202, 65: 0o25755, 66: 0o65656, 67: 0o34443, 68: 0o65556, 69: 0o74647, 70: 0o74644, 71: 0o34553, 72: 0o55755, 73: 0o72227, 74: 0o11152, 75: 0o55655, 76: 0o44447, 77: 0o57555, 78: 0o65555, 79: 0o25552, 80: 0o65644, 81: 0o25571, 82: 0o65655, 83: 0o34216, 84: 0o72222, 85: 0o55557, 86: 0o55552, 87: 0o55575, 88: 0o55255, 89: 0o55222, 90: 0o71247, 95: 0o00007}


def tiny(s, x, y, text, v=1):
    for ch in text.upper():
        rows = TINY.get(ord(ch), 0)
        for r in range(5):
            for c in range(3):
                if rows >> ((4 - r) * 3 + (2 - c)) & 1:
                    s.set(x + c, y + r, v)
        x += 4
    return x


def tinyw(text):
    return len(text) * 4 - 1 if text else 0


def t2(s, x, y, text, v=1):
    if w5(text, 2) > 126:
        raise ValueError("%r is longer than ten letters" % text)
    s.t5(x, y, text, v, 2)


def notes(s, x, y, w, h, seed, v=1, loop=16):
    """a clip's notes as dots, the same for every turn of the clip, clipped to the box"""
    k = 1 + sum(ord(c) * (i + 3) for i, c in enumerate(seed))
    rows = max(2, h // 2)
    n = []
    for i in range(0, loop, 3):
        k = (k * 1103 + 12345) % 65536
        if k % 5 < 4:
            n.append((i, (k >> 5) % rows, 1 + (k >> 9) % 2))
    for base in range(0, int(max(0, w)) + loop, loop):
        for i, r, ln in n:
            for j in range(ln):
                if base + i + j < w:
                    s.set(x + base + i + j, y + r * 2, v)


def pos_text(bar):
    b = int(bar)
    return "%d.%d" % (b, int((bar - b) * 4 + 1e-6) + 1)


TEMPO = 120                                             # the example song's: a bar is two seconds


def sec_of(bar):
    return (bar - 1) * 4 * 60.0 / TEMPO


def secs_text(bar, tenths=False):
    """a place in the song as minutes and seconds: 0:11, or 0:11.0 on a card"""
    t = sec_of(bar)
    m, x = int(t // 60), t - 60 * int(t // 60)
    return "%d:%04.1f" % (m, x) if tenths else "%d:%02d" % (m, int(x))


def opts_time(on):
    """Shift + wheel press with nothing chosen, scrolled to its last row: TIME, beats or seconds"""
    s = Scr()
    for i, r in enumerate(["ADD BARS", "CUT BARS"]):
        s.t5(20, 3 + i * 21, r, 1, 2)
    s.t5(20, 49, "TIME", 1, 1)
    val = "SEC" if on else "BEATS"
    s.t5(127 - w5(val, 2), 45, val, 1, 2)
    for k in range(7):
        s.vl(6 + k, 45 + k, 14 - 2 * k)
    return s


def minimap(s, v, x=64, w=63, y=1, k=1):
    """the whole song, all eleven rows, k dots a row, and the part on the pads in a frame"""
    f = w / float(SONGLEN * BAR)
    for r in range(11):
        for it in v.s[r]:
            a, b = x + int(s16(it[0]) * f), x + int(s16(it[0] + it[1]) * f)
            s.fill(a, y + r * k, max(1, b - a - 1), max(1, k - 1))
    a, b = x + int(v.at * f), x + int((v.at + 16 * v.step) * f)
    a, b = max(x, a), min(x + w, max(b, a + 4))
    for px in (a - 1, b):
        s.vl(px, y - 1, 11 * k + 2)
    s.hl(a - 1, y - 1, b - a + 2)
    s.hl(a - 1, y + 11 * k, b - a + 2)
    if v.play is not None and k > 1:
        px = x + int(s16(v.play) * f)
        for j in range(0, 11 * k):
            s.set(px, y + j, j % 2)


def fit(name, w):
    """the clip's name cut to the letters that fit in w dots; short clips show what fits, or nothing"""
    t = name
    while t and w5(t) > w:
        t = t[:-1].rstrip()
    return t


def grid(s, v, y0=11, rh=12, pitch=13):
    """four rows, each clip a box with its name; chosen = filled, the name cut out"""
    for r in range(4):
        row, y = v.rows + r, y0 + r * pitch
        if row > 10:
            continue
        if row == v.trk:                                # the chosen row: a whole line; the others dots
            s.hl(0, y + rh // 2, 128)
        else:
            s.dots(0, y + rh // 2, 128, 8)
        for it in v.s[row]:
            a, b = v.x(s16(it[0])), v.x(s16(it[0] + it[1]))
            xa, xb = int(round(max(-3, a))), int(round(min(131, b)))
            if xb <= 0 or xa >= 128:
                continue
            w = xb - xa - 1
            key = (row, it[0])
            full = key in v.sel or key in v.rec
            s.fill(xa, y, w + 1, rh, 0)
            if full:
                s.fill(xa, y, w, rh)
            elif row in v.away:                         # it plays its session: the box in dots
                s.dots(xa, y, w, 2), s.dots(xa, y + rh - 1, w, 2)
                s.vdots(xa, y, rh, 2), s.vdots(xa + w - 1, y, rh, 2)
            else:
                s.rect(xa, y, w, rh)
            for cx, cy in ((xa + w - 1, y), (xa + w - 1, y + rh - 1)):
                s.set(cx, cy, 0)                        # the right side round, the left square
            if key in OWN and xa + w <= 128:            # its own clip: the top right corner folded
                ex = xa + w - 1                         # the corner cut off, its flap folded down in solid
                for k in range(5):
                    s.hl(ex - 4 + k, y + k, 5 - k, 0)
                    s.hl(ex - 4, y + k, k + 1, 0 if full else 1)
            if row not in v.away and xa >= 0:
                tab(s, xa, y, rh, KIND[row], 0 if full else 1)
            tx = max(xa, 0) + (TABW + 2 if xa >= 0 else 3)
            name = fit(it[2], min(xa + w, 128) - tx - (7 if key in OWN else 2))
            if name:
                s.t5(tx, y + (rh - 7) // 2, name, 0 if full else 1)
            if row in v.mute:
                for j in range(rh):
                    for i in range(w):
                        if (i + j) % 2:
                            s.set(xa + i, y + j, 0)
    for row, bar, bars in v.ghost:
        a, b, y = int(v.x(s16(bar))), int(v.x(s16(bar + bars))), y0 + (row - v.rows) * pitch
        s.dots(a, y, b - a - 1, 3), s.dots(a, y + rh - 1, b - a - 1, 3)
        s.vdots(a, y, rh, 3), s.vdots(b - 2, y, rh, 3)


def kinds_screen():
    """the key to the tabs: one clip of each kind, named for it"""
    s = Scr()
    for r, k in enumerate(["SYNTH", "SAMPLER", "KIT", "AUDIO"]):
        y = 3 + r * 15
        s.rect(0, y, 100, 12)
        s.set(99, y, 0), s.set(99, y + 11, 0)
        tab(s, 0, y, 12, k)
        s.t5(TABW + 3, y + 3, k)
    return s


def songbar(s, v, x=68, w=58):
    """the whole song as one bar, the part on the pads filled, the playhead a gap or a mark in it"""
    f = w / float(SONGLEN * BAR)
    s.rect(x, 2, w, 8)
    a, b = int(v.at * f), int((v.at + 16 * v.step) * f)
    s.fill(x + a, 2, max(4, min(w, b) - a), 8)
    if v.play is not None:
        p = x + min(w - 2, int(s16(v.play) * f))
        for j in range(0, 12):
            s.set(p, j, 1), s.set(p - 1, j, 0), s.set(p + 1, j, 0)


def rulerline(s, v, y=14):
    if v.loop:
        a, b = max(0, int(v.x(s16(v.loop[0])))), min(128, int(v.x(s16(v.loop[0] + v.loop[1]))))
        if b > a and v.loop_on:
            s.fill(a, y, b - a, 2)
            s.vl(a, y, 3), s.vl(b - 1, y, 3)
        elif b > a:                                     # off: the rule broken into dashes, its ends kept
            s.hl(a, y, b - a, 0)
            for i in range(a, b - 1, 4):
                s.hl(i, y, 2)
            s.vl(a, y - 1, 3), s.vl(b - 1, y - 1, 3)


def playline(s, v, y=14):
    if v.play is None:
        return
    x = int(v.x(s16(v.play)))
    if 0 <= x < 128:
        s.vl(x - 1, y + 3, 64 - y, 0), s.vl(x + 1, y + 3, 64 - y, 0)
        s.vl(x, y, 64 - y)
        if v.run:
            for k in range(4):
                s.hl(x - 3 + k, y - 1 + k, 7 - 2 * k)


def header(s, v, tag, secs=False):
    """the header the other pages have: eight dots high, the small face, a dotted rule. At the left the playhead's place
    (bar.beat, or minutes:seconds), or a chosen item's name; at the right the chosen track's clips over the whole song,
    the bars on the pads framed"""
    at = v.play if v.play is not None else 1 + v.at / BAR
    x = tiny(s, 1, 1, tag or (secs_text(at) if secs else pos_text(at)))
    f = 50 / float(SONGLEN * BAR)
    x0 = 77
    for it in v.s[v.trk]:                               # the chosen track's clips over the whole song
        a, b = x0 + int(s16(it[0]) * f), x0 + int(s16(it[0] + it[1]) * f)
        s.fill(a, 2, max(1, b - a - 1), 3)
    s.hl(x0, 3, 50) if not v.s[v.trk] else None
    a, b = x0 + int(v.at * f), x0 + min(50, int((v.at + 16 * v.step) * f))
    b = max(b, a + 3)                                   # the bars on the pads: a frame round them
    s.hl(a - 1, 0, b - a + 2), s.hl(a - 1, 6, b - a + 2), s.vl(a - 1, 0, 7), s.vl(b, 0, 7)
    if v.play is not None:
        p = x0 + min(49, int(s16(v.play) * f))
        for j in range(0, 7):
            s.set(p, j, 1 if j in (0, 1, 5, 6) else 1 - s.get(p, j))
    for i in range(0, 128, 2):
        s.set(i, 7)


def rest(v, head=None, secs=False):
    """the picture at rest: the header (where the playhead is, the song), the loop on its rule, the four rows"""
    s = Scr()
    grid(s, v)
    s.fill(0, 0, 128, 10, 0)
    header(s, v, head, secs)
    rulerline(s, v, 7)
    playline(s, v, 7)
    return s


def card(name, pic, value):
    s = Scr()
    t2(s, 1, 0, name)
    if pic:
        pic(s)
    s.fill(0, 48, 128, 16)
    if w5(value, 2) > 124:
        raise ValueError(value)
    s.t5c(64, 49, value, 0, 2)
    return s


def toast(a, b):
    s = Scr()
    if max(w5(a, 2), w5(b, 2)) > 126:
        raise ValueError(a + "/" + b)
    s.t5c(64, 14, a, 1, 2)
    s.t5c(64, 36, b, 1, 2)
    return s


def lst(rows, cur, cursor=">"):
    """a list, its first row at the top, the cursor beside the chosen one"""
    s = Scr()
    for i, r in enumerate(rows[:3]):
        y = 3 + i * 21
        if w5(r, 2) > 107:
            raise ValueError(r)
        s.t5(20, y, r, 1, 2)
        if i == cur and cursor == ">":
            for k in range(7):
                s.vl(6 + k, y + k, 14 - 2 * k)
        elif i == cur:
            for d in range(-7, 8):
                h = 7 - abs(d)
                s.vl(9 + d, y + 7 - h, 2 * h + 1)
    return s


def setrows(rows, cur):
    """settings' rows: the name small, the value large at the right (the Move's RECORD list)"""
    s = Scr()
    for i, (n, val) in enumerate(rows[:3]):
        y = 3 + i * 21
        s.t5(10, y + 4, n, 1, 1)
        s.t5(127 - w5(val, 2), y, val, 1, 2)
        if i == cur:
            for k in range(5):
                s.vl(2 + k, y + 2 + k, 10 - 2 * k)
    return s


def bars_under(s):
    s.hl(0, 45, 128)
    for i in range(0, 128, 8):
        h = 5 if i % 32 == 0 else 2
        s.vl(i, 45 - h, h)


def block(s, x, y, w, h, seed="SUB 2", kind="SYNTH"):
    """a clip as the map draws it: its kind's tab, a box with its name"""
    s.rect(x, y, w, h)
    for cx, cy in ((x + w - 1, y), (x + w - 1, y + h - 1)):
        s.set(cx, cy, 0)
    tab(s, x, y, h, kind)
    s.t5(x + TABW + 3, y + (h - 7) // 2, fit(seed, w - TABW - 6))


def p_start(s):
    bars_under(s)
    block(s, 48, 20, 57, 18)
    s.fill(46, 18, 3, 22)
    s.hl(14, 29, 26)
    for k in range(5):
        s.vl(44 - k, 29 - k, 2 * k + 1)


def p_len(s):
    bars_under(s)
    block(s, 16, 20, 64, 18)
    s.fill(79, 18, 3, 22)
    s.hl(86, 29, 22)
    for k in range(5):
        s.vl(112 - k, 29 - k, 2 * k + 1)


def p_left(s):
    bars_under(s)
    block(s, 40, 20, 64, 18)
    s.dots(16, 20, 24, 3), s.dots(16, 37, 24, 3), s.vdots(16, 20, 18, 3)
    s.fill(39, 18, 3, 22)


def p_clip(n, of, seed="SUB 2"):
    def f(s):
        w = 12
        x0 = 64 - of * w // 2
        for i in range(of):
            if i == n:
                s.fill(x0 + i * w, 18, w - 2, 8)
            else:
                s.rect(x0 + i * w, 20, w - 2, 5)
        s.rect(4, 29, 120, 17)
        notes(s, 8, 32, 112, 12, seed, 1, 42)
    return f


def p_loop(a, b, on=1):
    def f(s):
        bars_under(s)
        if on:
            s.fill(a, 24, b - a, 5)
            s.fill(a, 20, 3, 20), s.fill(b - 3, 20, 3, 20)
        else:
            for i in range(a, b, 4):
                s.hl(i, 26, 2)
    return f


def p_song(v):
    def f(s):
        minimap(s, v, x=2, w=122, y=20, k=2)
    return f


def p_tempo(s):
    """a metronome, its arm leaning"""
    s.line(50, 44, 58, 16), s.line(78, 44, 70, 16), s.hl(58, 16, 13), s.hl(48, 44, 33)
    s.line(64, 40, 76, 20), s.line(65, 40, 77, 20)
    s.fill(73, 24, 4, 3)


def p_zoom(n):
    """a pad over its two steps, with the bar lines that fall in it"""
    def f(s):
        s.rect(24, 18, 80, 16)
        for i in range(1, n):
            s.vdots(24 + i * 80 // n, 20, 12, 2)
        for cx in (44, 84):
            s.circ(cx, 41, 4)
    return f


def p_move(v):
    """the held item on its row: where it was in dots, where it is now solid"""
    def f(s):
        row, bar = list(v.sel)[0]
        it = [i for i in v.s[row] if i[0] == bar][0]
        bars_under(s)
        for _, gb, gn in v.ghost:
            a, b = int(v.x(s16(gb))), int(v.x(s16(gb + gn)))
            s.dots(a, 19, b - a - 1, 3), s.dots(a, 36, b - a - 1, 3), s.vdots(a, 19, 18, 3)
        a, b = int(v.x(s16(it[0]))), int(v.x(s16(it[0] + it[1])))
        s.fill(a, 19, b - a - 1, 18)
        s.set(b - a - 2 + a, 19, 0), s.set(b - 2, 36, 0)
        tab(s, a, 19, 18, KIND[row], 0)
        s.t5(a + TABW + 3, 24, fit(it[2], b - a - TABW - 8), 0)
    return f


def songpages(v, text):
    s = Scr()
    t2(s, 0, 0, text)
    minimap(s, v, x=1, w=125, y=19, k=4)
    return s


def lane(name, pts, v, held=None):
    """one lane of the chosen track, large: the points over the pads' bars"""
    s = Scr()
    t2(s, 0, 0, name)
    y0, y1 = 20, 60

    def yy(val):
        return y1 - int(val * (y1 - y0))
    for i in range(0, 17, 4):
        s.vdots(min(127, i * 8), y0, y1 - y0 + 1, 4)
    px, py = 0, yy(pts[0][1])
    for b, val in pts + [(99, pts[-1][1])]:
        x, y = min(127, v.x(s16(b))), yy(val)
        s.line(px, py, x, y), s.line(px, py + 1, x, y + 1)
        px, py = x, y
    for b, val in pts:
        x, y, r = int(v.x(s16(b))), yy(val), 4 if held == b else 2
        s.fill(x - r, y - r, 2 * r + 1, 2 * r + 1)
        if held != b:
            s.fill(x - 1, y - 1, 3, 3, 0)
    playline(s, v, 16)
    return s


def p_bend(k):
    """a ramp between two points, bent by k (-1 to 1): below 0 it rises late, above 0 early"""
    def f(s):
        bars_under(s)
        x0, y0, x1, y1 = 14, 38, 112, 18
        px, py = x0, y0
        for i in range(1, 49):
            t = i / 48.0
            e = t ** (1 + 2 * abs(k)) if k < 0 else 1 - (1 - t) ** (1 + 2 * abs(k))
            x, y = x0 + int((x1 - x0) * t), int(round(y0 + (y1 - y0) * e))
            s.line(px, py, x, y), s.line(px, py + 1, x, y + 1)
            px, py = x, y
        for x, y in ((x0, y0), (x1, y1)):
            s.fill(x - 2, y - 2, 5, 5)
        s.dots(x0, y0, x1 - x0, 4)
    return f


HEIGHTS = (0.2, 0.45, 0.7, 0.95)                        # a lane's value for a pad row pressed, the bottom row first


def lane_pads(cols, trk):
    """the pads in a lane: a column is a pad's time, lit up to the height drawn there; the top one bright"""
    out = []
    for r in range(4):
        for c in range(8):
            h = cols[c]
            out.append(TRK[trk] if h and 4 - r == h else mix(TRK[trk], .34) if h and 4 - r < h else OFF)
    return out


def belt(sel_icon, name, right=()):
    s, big = Scr(), Scr()
    sel_icon(big, 0, 0)
    for j in range(18):
        for i in range(18):
            if big.get(i, j):
                s.fill(46 + i * 2, 1 + j * 2, 2, 2)
    s.inv(45, 0, 38, 38)
    for n, ic in enumerate(right):
        x = 55 + (n + 1) * 22 + 10
        if x + 17 <= 126:
            ic(s, x, 20)
    s.hl(0, 38, 128)
    for x in range(4, 122, 6):
        s.hl(x, 40, 2)
    s.disc(2, 40, 1), s.disc(125, 40, 1)
    s.t5c(64, 47, name, 1, 2)
    return s


def ic_arr(s, x, y):
    s.fill(x, y, 8, 4), s.fill(x + 9, y, 9, 4)
    s.fill(x + 4, y + 5, 9, 4)
    s.fill(x, y + 10, 5, 4), s.fill(x + 10, y + 10, 8, 4)
    s.hl(x, y + 16, 18), s.vl(x + 6, y + 14, 4)


def ic_clip(s, x, y):
    for r in range(3):
        for c in range(3):
            (s.fill if (r, c) == (1, 1) else s.rect)(x + 1 + c * 6, y + 1 + r * 6, 5, 5)


def ic_trk(s, x, y):
    s.vl(x + 4, y + 1, 16), s.fill(x + 1, y + 9, 7, 3)
    s.circ(x + 13, y + 6, 4), s.vl(x + 13, y + 11, 6)


def session_grid(has, play):
    """the clips, as Session Mode draws them today (core/ui.c draw_clips)"""
    s = Scr()
    s.fill(17, 0, 14, 2)
    for r in range(4):
        for c in range(8):
            x, y = c * 16 + 1, 4 + r * 15
            if (r, c) in has:
                s.rect(x, y, 14, 13)
                if (r, c) in play:
                    for k in range(4):
                        s.vl(x + 5 + k, y + 3 + k, 7 - 2 * k)
            else:
                s.fill(x + 6, y + 5, 2, 2)
    return s


def track_pop(n, kind, name):
    """the track popup, as today: its number, its type, its preset"""
    s = Scr()
    s.fill(0, 0, 40, 64)
    s.t5c(20, 21, n, 0, 3)
    s.t5(44, 2, kind, 1, 2)
    s.t5(44, 24, name, 1, 2)
    s.poly([(44, 60), (62, 47), (62, 60), (80, 47), (80, 60)])
    return s


def columns_screen():
    """direction B: the tracks across, time down"""
    s = Scr()
    for c in range(8):
        x = c * 16 + 1
        for it in SONG[c]:
            a, b = int((it[0] - 1) * 4), int((it[0] + it[1] - 1) * 4)
            if a < 64:
                s.rect(x, a, 14, min(70, b) - a - 1)
                notes(s, x + 3, a + 3, 9, min(62, b) - a - 5, it[2], 1, 9)
    s.hl(0, 22, 128)
    s.hl(0, 21, 128, 0), s.hl(0, 23, 128, 0)
    return s


def steps_screen():
    """direction C: one track, sixteen bars, as a page of steps"""
    s = Scr()
    t2(s, 0, 0, "BASS")
    s.t5(127 - w5("6.3", 2), 0, "6.3", 1, 2)
    v = V(play=6.5, run=True)
    for it in SONG[1]:
        a, b = int(v.x(s16(it[0]))), int(v.x(s16(it[0] + it[1])))
        if a < 128:
            s.rect(a, 22, b - a - 1, 28)
            notes(s, a + 3, 26, b - a - 8, 21, it[2], 1, 33)
    for i in range(16):
        s.fill(i * 8 + 1, 56, 5, 5) if 4 <= i < 12 else s.set(i * 8 + 3, 58)
    playline(s, v, 18)
    return s


def png(s, k=3, ink=(238, 240, 232), bg=(6, 6, 8)):
    im = Image.new("P", (128, 64))
    im.putpalette(list(bg) + list(ink))
    im.putdata([1 if p else 0 for p in s.p])
    im = im.resize((128 * k, 64 * k), Image.NEAREST)
    f = io.BytesIO()
    im.save(f, "PNG", optimize=True, bits=1)
    return "data:image/png;base64," + base64.b64encode(f.getvalue()).decode()


# ------------------------------------------------------------------ the surface (geometry: Move Designer's hardware.ts)
BTN = {"back": (45, 269, 21, "BACK"), "mode": (104, 269, 21, "SESS"), "capture": (903, 139, 21, "CAPT"),
       "sample": (961, 139, 21, "SAMP"), "loop": (903, 204, 21, "LOOP"), "mute": (961, 204, 21, "MUTE"),
       "delete": (903, 269, 21, "DEL"), "copy": (961, 269, 21, "COPY"), "undo": (903, 334, 21, "UNDO"),
       "shift": (961, 334, 21, "SHIFT"), "left": (895, 411, 15, "\u2039"), "right": (970, 411, 15, "\u203a"),
       "plus": (933, 391, 15, "+"), "minus": (933, 431, 15, "\u2212")}


def hexc(c):
    return "#%02x%02x%02x" % tuple(c)


def padxy(i):
    return 191 + (i % 8) * 85.3, 114 + (i // 8) * 64.9


def where(cid):
    """a control's middle and the ring round it"""
    if cid.startswith("pad"):
        x, y = padxy(int(cid[3:]) - 1)
        return x + 36, y + 26, 32
    if cid.startswith("step"):
        return 206 + (int(cid[4:]) - 1) * 42.67, 411, 22
    if cid.startswith("knob"):
        return 227 + (int(cid[4:]) - 1) * 85.2, 46, 27
    if cid.startswith("trk"):
        return 146, 140 + (int(cid[3:]) - 1) * 64.6, 30
    if cid in ("wheel", "press", "play", "rec", "vol"):
        return {"wheel": (75, 172, 50), "press": (75, 172, 24), "play": (48, 411, 29), "rec": (104, 411, 29), "vol": (961, 53, 30)}[cid]
    x, y, r, _ = BTN[cid]
    return x, y, r + 7


def lit(c, kind, a):
    """a light: one colour, or two it comes and goes between (drawn half and half)"""
    col, two = c if isinstance(c[0], tuple) else (c, None)
    if kind == "c":
        return '<circle cx="%g" cy="%g" r="%g" fill="%s"/>' % (a + (hexc(col),))
    x, y, w, h, rx = a
    out = '<rect x="%g" y="%g" width="%g" height="%g" rx="%g" fill="%s"/>' % (x, y, w, h, rx, hexc(col))
    if two:
        out += '<path d="M%g %gh%gv%gz" fill="%s"/>' % (x + 2, y, w - 2, h - 2, hexc(two)) if rx < 9 else \
            '<path d="M%g %gh%gv%ga%g %g 0 0 1 %g 0z" fill="%s"/>' % (x, y + h / 2, w, h / 2 - rx, rx, rx, -w, hexc(two))
    return out


CHASSIS = ('<symbol id="m" viewBox="0 0 1008 470"><rect x="1" y="1" width="1006" height="468" rx="22" fill="#25272b" stroke="#43464d" stroke-width="2"/>'
           '<rect x="20" y="25" width="116" height="62" rx="3" fill="#060608"/>'
           + "".join('<circle cx="%g" cy="46" r="20" fill="#3a3d44" stroke="#555a63"/><path d="M%g 29v9" stroke="#b4bac2" stroke-width="3"/>'
                     % (227 + i * 85.2, 227 + i * 85.2) for i in range(8))
           + '<circle cx="961" cy="53" r="24" fill="#3a3d44" stroke="#555a63"/><path d="M961 32v9" stroke="#b4bac2" stroke-width="3"/>'
           '<circle cx="75" cy="172" r="43" fill="#3a3d44" stroke="#555a63"/><circle cx="75" cy="172" r="29" fill="#303339" stroke="#4b4f57"/>'
           + "".join('<circle cx="%g" cy="%g" r="%g" fill="#17181b" stroke="#43464d"/>' % b[:3] for b in BTN.values())
           + '<circle cx="48" cy="411" r="22" fill="#17181b" stroke="#43464d"/><circle cx="104" cy="411" r="22" fill="#17181b" stroke="#43464d"/></symbol>')


def grey(v):
    return hexc([int(60 + 195 * v)] * 3)


def surface(scr, pad, step, trk, knobs=(0,) * 8, btn=None, play=0, rec=0, marks=(), icons=(), label=""):
    """the whole Move. btn: name -> brightness 0..1. marks: (control, 'L' or 'R' or ''), lime: the hands"""
    b = {"mode": 1, "back": .5, "capture": .25, "sample": 0, "loop": .25, "mute": .25, "delete": .25, "copy": .25,
         "undo": .25, "shift": .25, "left": .25, "right": .25, "plus": 0, "minus": .25}
    b.update(btn or {})
    o = ['<svg class="mv" viewBox="0 0 1008 470" role="img" aria-label="%s"><use href="#m"/>' % label,
         '<image x="24" y="29" width="108" height="54" href="%s"/>' % png(scr, 2)]
    for i in range(8):
        o.append('<circle cx="%g" cy="84" r="6" fill="%s"/>' % (227 + i * 85.2, grey(knobs[i]) if knobs[i] else "#141518"))
    for i, c in enumerate(pad):
        o.append(lit(c, "r", padxy(i) + (72, 52, 4)))
    for i, c in enumerate(step):
        o.append(lit(c, "c", (206 + i * 42.67, 411, 15)))
        o.append('<circle cx="%g" cy="446" r="4" fill="%s"/>' % (206 + i * 42.67, "#fff" if i + 1 in icons else "#3a3d43"))
    for i, c in enumerate(trk):
        o.append(lit(c, "r", (134, 115 + i * 64.6, 24, 50, 12)))
    for n, (x, y, r, t) in BTN.items():
        o.append('<text x="%g" y="%g" font-size="%d" fill="%s">%s</text>'
                 % (x, y + (4 if r > 16 else 8), 13 if r > 16 else 26, grey(b[n]) if b[n] else "#33363c", t))
    o.append('<path d="M41 401l16 10-16 10z" fill="%s"/>' % ("#00e050" if play else "#7d828a"))
    o.append('<circle cx="104" cy="411" r="9" fill="%s"/>' % ("#ff2020" if rec else "#6e1414"))
    for cid, hand in marks:
        x, y, r = where(cid)
        o.append('<circle cx="%g" cy="%g" r="%g" fill="none" stroke="#14181d" stroke-width="13"/><circle cx="%g" cy="%g" r="%g" fill="none" stroke="#beff3c" stroke-width="7"/>'
                 % (x, y, r, x, y, r))
        if hand:
            lx, ly = x + r * .8, y - r * .8
            if cid.startswith("knob"):
                lx, ly = x + 34, y + 22
            if cid.startswith("step"):
                lx, ly = x, y + 36
            o.append('<circle cx="%g" cy="%g" r="17" fill="#beff3c" stroke="#14181d" stroke-width="3"/><text x="%g" y="%g" font-size="23" font-weight="700" fill="#14181d">%s</text>'
                     % (lx, ly, lx, ly + 8, hand))
    o.append("</svg>")
    return "".join(o)


def draw(v, scr=None, **kw):
    """the Move in the arranger, its lights from the view"""
    kn = [1, .8, .5, .6] if v.sel else [0] * 4
    kn += [.5, .6] if v.loop and v.loop_on else [.12, .12]
    kn += [.4, .55]                                     # knob 7 TEMPO, knob 8 ZOOM
    b = {"loop": 1 if v.loop and v.loop_on else .25, "left": .25 if v.at else 0, "plus": .25 if v.rows else 0,
         "minus": .25 if v.rows < 8 else 0}
    b.update(kw.pop("btn", {}))
    return surface(scr or rest(v), kw.pop("pad", None) or pads(v), kw.pop("step", None) or ruler(v),
                   kw.pop("trk", None) or tracks(v), knobs=kw.pop("knobs", kn), btn=b, play=v.run, rec=kw.pop("rec", 0), **kw)
