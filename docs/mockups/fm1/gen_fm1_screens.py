#!/usr/bin/env python3
"""Fever Dream on an FM-1 (RemoteFM1 Wi-Fi): mock-up screens, in Fever Dream's own look.

Design only. The look is the page's (docs/DESIGN-LOOK.md, web/js/main.js): flat blocks of colour on dark rounded
panels, a panel's name top left in Silkscreen, pictures in darker wells edged in their colour, knobs as a cap with a
coloured arc, off = a dark block and on = a block of colour, white = now, the six-segment level chip. Its two faces
are read from the page's own tables (web/js/silk.js, web/js/font5.js) so every letter is the page's, dot for dot.
Elasticat FM-1 is the workflow reference only (what the controls do), not the look.

The FM-1's screen is 240 x 240; it is drawn here as 120 x 120 of the page's dots, each 2 x 2 LCD pixels: the page's
own 2x chunky pixel. Writes, next to this file:
  screens/NN-name.png      240 x 240, the LCD's true pixels
  screens-x2/NN-name.png   480 x 480, the same at 2x (nearest neighbour), for the canvas
  screens/words.txt        what each screen says to a screen reader
Standard library only. Run: python3 gen_fm1_screens.py
"""
import json
import math
import os
import re
import struct
import zlib

HERE = os.path.dirname(os.path.abspath(__file__))
WEB = os.path.normpath(os.path.join(HERE, '..', '..', '..', 'web', 'js'))
G = 120

# --- the page's colours (web/js/main.js) ------------------------------------------------------------------------
INK, PAPER, PANEL, WELL, OFF, REC, GREY, DIM = '#eae6d4', '#0f1219', '#1a1e2a', '#0b0d13', '#2c3242', '#ef4b3f', '#3a4256', '#9aa1b5'
TRK = ['#f07a28', '#f2d22e', '#4bd26b', '#2cc6d2', '#4c8df6', '#9b7bff', '#f25fa7', '#a8d24b']
ORANGE, YELLOW, GREEN, CYAN = '#f07a28', '#f2d22e', '#4bd26b', '#2cc6d2'   # ACC.top / warn / ok / dev


def rgb(h):
    return int(h[1:], 16)


def mix(a, b, f):  # a toward b by f
    a, b = rgb(a), rgb(b)
    ch = [round(((a >> s) & 255) * (1 - f) + ((b >> s) & 255) * f) for s in (16, 8, 0)]
    return '#%02x%02x%02x' % tuple(ch)


# --- the page's faces ---------------------------------------------------------------------------------------------
def js_array(path, name):
    src = open(path).read()
    m = re.search(r'export const %s = (\[.*?\]);\s*$' % name, src, re.S | re.M)
    return json.loads(m.group(1))


SILK = js_array(os.path.join(WEB, 'silk.js'), 'SILK')
FONT5 = js_array(os.path.join(WEB, 'font5.js'), 'FONT5')
SANS5 = {'I': "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ..#..", 'J': "....# ....# ....# ....# ....# #...# .###.",
         'T': "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..", '1': "..#.. .##.. ..#.. ..#.. ..#.. ..#.. ..#.."}


def sans_cols():
    out = []
    for i, gl in enumerate(FONT5):
        ch = chr(i + 32)
        if ch in SANS5:
            r = SANS5[ch].split(' ')
            gl = [sum(1 << y for y, row in enumerate(r) if row[cx] == '#') for cx in range(5)]
        if i == 0:
            out.append([0, 0, 0]); continue
        if 16 <= i <= 25:
            out.append(gl); continue
        a, e = 0, 4
        while a < 4 and not gl[a]:
            a += 1
        while e > a and not gl[e]:
            e -= 1
        out.append(gl[a:e + 1])
    return out


SANS = {'cols': sans_cols(), 'gap': 1}
SILKF = {'cols': [q or SILK[i - 32] for i, q in enumerate(SILK)], 'gap': 2}


class Screen:
    def __init__(self):
        self.c = [[PAPER] * G for _ in range(G)]

    def rect(self, x, y, w, h, c):
        for yy in range(max(0, y), min(G, y + h)):
            row = self.c[yy]
            for xx in range(max(0, x), min(G, x + w)):
                row[xx] = c

    def px(self, x, y, c):
        if 0 <= x < G and 0 <= y < G:
            self.c[y][x] = c

    # the page's shapes (main.js) ---------------------------------------------------------------------------------
    def box(self, x, y, w, h, c):
        r = 1 if w >= 5 and h >= 5 else 0
        self.rect(x + r, y, w - 2 * r, 1, c); self.rect(x + r, y + h - 1, w - 2 * r, 1, c)
        self.rect(x, y + r, 1, h - 2 * r, c); self.rect(x + w - 1, y + r, 1, h - 2 * r, c)

    def fillr(self, x, y, w, h, c):
        if w < 5 or h < 5:
            return self.rect(x, y, w, h, c)
        self.rect(x + 1, y, w - 2, h, c); self.rect(x, y + 1, w, h - 2, c)

    def slab(self, x, y, w, h, c):
        if w < 7 or h < 7:
            return self.fillr(x, y, w, h, c)
        self.rect(x + 2, y, w - 4, 1, c); self.rect(x + 1, y + 1, w - 2, 1, c); self.rect(x, y + 2, w, h - 4, c)
        self.rect(x + 1, y + h - 2, w - 2, 1, c); self.rect(x + 2, y + h - 1, w - 4, 1, c)

    def rim(self, x, y, w, h, c):
        if w < 7 or h < 7:
            return self.box(x, y, w, h, c)
        self.rect(x + 2, y, w - 4, 1, c); self.rect(x + 2, y + h - 1, w - 4, 1, c)
        self.rect(x, y + 2, 1, h - 4, c); self.rect(x + w - 1, y + 2, 1, h - 4, c)
        for cx, cy in ((x + 1, y + 1), (x + w - 2, y + 1), (x + 1, y + h - 2), (x + w - 2, y + h - 2)):
            self.px(cx, cy, c)

    def panel(self, x, y, w, h, edge=GREY, fill=PANEL):
        self.slab(x, y, w, h, fill); self.rim(x, y, w, h, edge)

    def well(self, x, y, w, h, edge=GREY):
        self.fillr(x, y, w, h, WELL); self.box(x, y, w, h, edge)

    def chip(self, x, y, v):  # the six segments: how loud the sound passing is
        lit = round(max(0, min(1, v)) * 6)
        self.fillr(x, y, 21, 9, WELL); self.box(x, y, 21, 9, GREY)
        for i in range(6):
            self.rect(x + 2 + i * 3, y + 2, 2, 5, [ORANGE, ORANGE, YELLOW, YELLOW, CYAN, CYAN][i] if i < lit else OFF)

    def knob(self, x, y, v, hue, n=13):
        q = round(max(0, min(1, v)) * 54)
        r = (n - 1) / 2
        big, lg = n >= 25, n >= 19
        out, inn = r + 0.6, r - (2.5 if big else 1.5 if lg else 0.9)
        capR = inn - (2.2 if big else 1.6 if lg else 1.3)
        for py in range(n):
            for pxx in range(n):
                dx, dy = pxx - r, py - r
                d = math.hypot(dx, dy)
                deg = math.degrees(math.atan2(dx, -dy))
                lit = hue if ((deg + 135) / 270 <= q / 54 + 0.02 and q > 0) else GREY
                if d > out:
                    continue
                if d <= capR:
                    self.px(x + pxx, y + py, GREY if d > capR - 1.1 else OFF)
                elif d >= inn and -140 <= deg <= 140:
                    self.px(x + pxx, y + py, lit)
        ang = math.radians(-135 + 270 * q / 54)
        t = 0.5
        while t <= capR - 0.9:
            self.px(x + round(r + t * math.sin(ang)), y + round(r - t * math.cos(ang)), hue)
            t += 0.5

    def meter(self, x, y, w, h, v):
        n = max(1, (h - 2) // 3)
        lit = round(max(0, min(1, v)) * n)
        self.rect(x, y, w, h, WELL)
        for i in range(n):
            f = i / n
            c = OFF if i >= lit else (REC if f > 0.86 else YELLOW if f > 0.62 else GREEN)
            self.rect(x + 1, y + h - 3 - i * 3, w - 2, 2, c)

    def button(self, x, y, w, h, label, on, hue=ORANGE, face=None):
        face = face or SILKF
        self.fillr(x, y, w, h, hue if on else OFF)
        self.text_c(x + w // 2, y + (h - 7) // 2, label, PAPER if on else hue, face)

    # words ---------------------------------------------------------------------------------------------------------
    def text(self, x, y, s, c=INK, face=None, k=1):
        face = face or SANS
        for ch in s.upper():
            i = ord(ch) - 32
            cols = face['cols'][i] if 0 <= i < len(face['cols']) else [0, 0, 0]
            for cx, bits in enumerate(cols):
                for by in range(8):
                    if bits >> by & 1:
                        self.rect(x + cx * k, y + by * k, k, k, c)
            x += (len(cols) + 1) * k
        return x

    @staticmethod
    def tw(s, face=None, k=1):
        face = face or SANS
        if not s:
            return 0
        w = sum(len(face['cols'][ord(ch) - 32]) + 1 for ch in s.upper())
        return (w - face['gap']) * k

    def text_r(self, xr, y, s, c=INK, face=None, k=1):
        return self.text(xr - self.tw(s, face, k), y, s, c, face, k)

    def text_c(self, xc, y, s, c=INK, face=None, k=1):
        return self.text(xc - self.tw(s, face, k) // 2, y, s, c, face, k)

    # the FM-1 view's own parts -------------------------------------------------------------------------------------
    def top(self, track, title, level=0.6, bar=None, bar_ink=PAPER):
        """The top bar: the track as a block of its colour, the view's words, the level chip. bar: a colour that
        takes the whole bar (a held step, a modifier), as the page's step card bar does."""
        if bar:
            self.fillr(0, 0, G, 11, bar)
            self.text(4, 2, title, bar_ink)
            return
        self.fillr(0, 0, 13, 11, TRK[track - 1])
        self.text_c(6, 2, str(track), PAPER)
        self.text(16, 2, title, INK)
        self.chip(99, 1, level)

    def knob_cell(self, x, y, w, label, v, value, hue, lock=False):
        """The page's knobCell: the label above in the labels' ink, the knob, the value under it."""
        self.text_c(x + w // 2, y - 1, label, DIM, SILKF)
        if lock:  # a lock: a white diamond beside the label
            lx = x + w // 2 + self.tw(label, SILKF) // 2 + 3
            for d, ww in ((0, 1), (1, 3), (2, 1)):
                self.rect(lx + 1 - ww // 2, y + 1 + d, ww, 1, INK)
        self.knob(x + (w - 13) // 2, y + 7, v, hue)
        self.text_c(x + w // 2, y + 22, value, INK)

    def knob_row(self, y, cells, hue):
        """Four knob cells across the screen, spaced by what each needs (label, knob, value), the room left
        shared out between them, so no two labels touch."""
        ws = [max(self.tw(c[0], SILKF) + (6 if len(c) > 3 and c[3] else 0), 15, self.tw(c[2])) for c in cells]
        gap = (G - 4 - sum(ws)) / (len(cells) + 1)
        x = 2 + gap
        for c, w in zip(cells, ws):
            lock = len(c) > 3 and bool(c[3])
            self.knob_cell(round(x), y, w, c[0], c[1], c[2], INK if lock else hue, lock=lock)
            x += w + gap

    def belt(self, y, items, sel, hue=CYAN):
        x = 2
        for i, name in enumerate(items):
            w = self.tw(name, SILKF) + 4
            self.fillr(x, y, w, 9, hue if i == sel else OFF)
            self.text(x + 2, y + 1, name, PAPER if i == sel else DIM, SILKF)
            x += w + 1


def png(path, rows):
    h, w = len(rows), len(rows[0])
    raw = b''.join(b'\x00' + b''.join(struct.pack('>I', p)[1:] for p in r) for r in rows)

    def chunk(t, d):
        return struct.pack('>I', len(d)) + t + d + struct.pack('>I', zlib.crc32(t + d) & 0xffffffff)

    with open(path, 'wb') as f:
        f.write(b'\x89PNG\r\n\x1a\n' + chunk(b'IHDR', struct.pack('>IIBBBBB', w, h, 8, 2, 0, 0, 0))
                + chunk(b'IDAT', zlib.compress(raw, 9)) + chunk(b'IEND', b''))


def save(s, name):
    for folder, k in (('screens', 2), ('screens-x2', 4)):
        os.makedirs(os.path.join(HERE, folder), exist_ok=True)
        rows = []
        for y in range(G):
            r = [rgb(v) for v in s.c[y] for _ in range(k)]
            rows.extend([r] * k)
        png(os.path.join(HERE, folder, name + '.png'), rows)


WORDS = []


def say(name, words):
    WORDS.append('%s\n  %s\n' % (name, words))


def filter_pic(s, x, y, w, h, cut, res, hue):
    """The VCF's picture as the page draws it: the curve in its colour, the ground under it a dark tint of it."""
    fill = mix(hue, WELL, 0.62)
    for i in range(w):
        f = i / (w - 1)
        d = (f - cut) * 7
        g = 1.0 if d < 0 else 1.0 / (1 + d * d * 1.6)
        g += res * math.exp(-((f - cut) * 12) ** 2)
        top = y + h - 1 - int(min(1.0, g * 0.62) * (h - 2))
        s.rect(x + i, top + 1, 1, y + h - top - 1, fill)
        s.px(x + i, top, hue)


CHAIN = ['SEQ', 'ARP', 'JUNE', 'DLY', 'MIX']

# 01 TRACK: a device -------------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'BRASS PAD', 0.66)
s.panel(0, 13, G, 94, ORANGE)
s.text(4, 15, 'VCF', ORANGE, SILKF)
for i in range(4):  # the device's pages: VCF is page 1 of 4; the four knobs are its first half (1-4)
    s.rect(92 + i * 6, 17, 4, 2, ORANGE if i == 0 else OFF)
s.well(4, 25, 112, 36, ORANGE)
filter_pic(s, 5, 26, 110, 34, 0.42, 0.55, ORANGE)
s.text(7, 28, 'FREQ 1.2 KHZ', INK)
s.knob_row(66, (('FREQ', 0.55, '1.2 K'), ('RES', 0.6, '60 %'), ('ENV', 0.7, '+40 %'),
                                   ('KEY', 0.5, '50 %')), ORANGE)
s.belt(110, CHAIN, 2)
save(s, '01-track-device')
say('01 TRACK', 'Track 3, Brass Pad, June. VCF, page 1 of 4, knobs 1 to 4. Frequency: 1.2 kilohertz. '
    '(A turn says only "Frequency: 1.31 kilohertz".)')

# 02 TRACK, a step held ----------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'STEP 5 HELD', bar=GREEN)
s.text_r(116, 2, '1', PAPER)
s.panel(0, 13, G, 94, ORANGE)
s.text(4, 15, 'VCF', ORANGE, SILKF)
for i in range(4):
    s.rect(92 + i * 6, 17, 4, 2, ORANGE if i == 0 else OFF)
s.well(4, 25, 112, 36, ORANGE)
filter_pic(s, 5, 26, 110, 34, 0.66, 0.55, ORANGE)
s.text(7, 28, 'FREQ 2.8 KHZ', INK)
s.knob_row(66, (('FREQ', 0.75, '2.8 K', 1), ('RES', 0.6, '60 %', 0), ('ENV', 0.7, '+40 %', 0),
                                       ('KEY', 0.5, '50 %', 0)), INK)
s.belt(110, CHAIN, 2)
save(s, '02-track-step-held')
say('02 STEP HELD', 'Step 5 held. Frequency locked: 2.8 kilohertz.')

# 03 STEPS -----------------------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'STEP 7 HELD', bar=GREEN)
s.text_r(116, 2, 'CLIP 2', PAPER)
s.panel(0, 13, G, 107, GREY)
s.text(4, 15, 'SEQ > STEP', DIM, SILKF)
x = 4
for lab, on in (('NOTE', 0), ('VEL', 1), ('LEN', 0), ('CHANCE', 0)):
    w = s.tw(lab, SILKF) + 6
    s.button(x, 24, w, 9, lab, on, GREEN)
    x += w + 2
vel = {0: 0.9, 2: 0.6, 3: 0.4, 4: 0.75, 6: 0.72, 7: 0.55, 8: 0.9, 10: 0.5, 12: 0.85, 14: 0.6}
for i in range(16):
    cx, top, bot = 4 + i * 7, 36, 76
    s.rect(cx, top, 6, bot - top, WELL if i % 4 else OFF)
    if i in vel:
        hgt = int(vel[i] * (bot - top))
        s.rect(cx, bot - hgt, 6, hgt, INK if i == 9 else GREEN)
    if i == 6:
        s.box(cx - 1, top - 1, 8, bot - top + 2, INK)
for i in range(4):  # the clip's pages
    s.rect(4 + i * 10, 79, 8, 2, GREEN if i == 0 else OFF)
s.knob_row(86, (('NOTE', 0.45, 'A#2'), ('VEL', 0.57, '72'), ('LEN', 0.25, '2 ST'),
                                   ('CHANCE', 0.75, '75 %')), GREEN)
save(s, '03-steps')
say('03 STEPS', 'Track 3, clip 2, steps 1 to 16, velocity. Step 7 held: A sharp 2, velocity 72, length 2 steps, chance 75%.')

# 04 KEYS ------------------------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'KEYS', 0.5)
s.panel(0, 13, G, 107, GREEN)
s.text(4, 15, 'KEYS', GREEN, SILKF)
s.text_r(115, 15, 'C3 D#3 G3', INK)
s.well(4, 25, 112, 40, GREEN)
scale_w = {0, 1, 4, 5, 7, 8, 11, 12, 14, 15}
scale_b = {1, 2, 4, 6, 7, 9}
held_w, held_b = {4, 8}, {4}
KX = 5 + (110 - (16 * 6 - 1)) // 2   # the keys centred in the well's inside (x 5..114)
for i in range(16):
    x = KX + 6 * i
    s.rect(x, 27, 5, 36, GREEN if i in held_w else (INK if i in scale_w else GREY))
for j, wi in enumerate([0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]):
    x = KX + 6 * wi + 4            # over the gap between two white keys
    s.rect(x - 1, 27, 5, 22, WELL)
    s.rect(x, 27, 3, 21, GREEN if j in held_b else (DIM if j in scale_b else OFF))
s.knob_row(72, (('OCT', 0.5, '3'), ('SCALE', 0.2, 'MINOR'), ('ROOT', 0.0, 'C'),
                                   ('VEL', 1.0, 'TOUCH')), GREEN)
save(s, '04-keys')
say('04 KEYS', 'Keys, track 3, C minor, octave 3. (Notes are not named while playing; held notes on request.)')

# 05 MIX -------------------------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'MIX', 0.8)
s.panel(0, 13, G, 107, GREEN)
s.text(4, 15, 'MIX', GREEN, SILKF)
s.text_r(115, 15, 'TRACK 3  -3.0 DB', DIM, SILKF)
# The eight tracks only (the owner, 12 December 2026: at most eight strips on this screen). The sends' returns and
# master are on the FX view (the buses) and on the MASTER pot.
lev = [0.7, 0.55, 0.82, 0.6, 0.0, 0.48, 0.66, 0.3]
fad = [0.7, 0.7, 0.62, 0.7, 0.7, 0.55, 0.7, 0.7]
for i in range(8):
    x = 4 + i * 14
    top, bot = 25, 64
    s.meter(x, top, 6, bot - top, lev[i])
    s.rect(x + 8, top, 2, bot - top, WELL)   # the fader's slot
    fy = bot - int(fad[i] * (bot - top)) - 2
    s.rect(x + 6, fy, 6, 3, INK)              # its cap
    on = i != 4
    s.fillr(x, 67, 12, 10, TRK[i] if on else OFF)
    s.text_c(x + 6, 69, str(i + 1), PAPER if on else DIM)
    if i == 2:
        s.box(x - 1, 66, 14, 12, INK)
s.knob_row(82, (('LEVEL', 0.62, '-3.0'), ('PAN', 0.5, 'C'), ('SEND1', 0.2, '20 %'),
                                   ('SEND2', 0.0, '0 %')), GREEN)
save(s, '05-mix')
say('05 MIX', 'Mix. Track 3: level minus 3 decibels, pan centre, send 1 20%, send 2 0%. Track 5 muted.')

# 06 SESSION ---------------------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'SESSION', 0.7)
s.panel(0, 13, G, 107, YELLOW)
s.text(4, 15, 'CLIPS', YELLOW, SILKF)
s.text_r(115, 15, 'SCENES 1-4', DIM, SILKF)
grid = ["PC.CC.PC", "CQ.CCS.C", "CC..C..C", ".C...C.."]
for r, row in enumerate(grid):
    for t, k in enumerate(row):
        x, y = 5 + t * 14, 27 + r * 14
        if k == '.':
            s.fillr(x, y, 12, 12, OFF)
        elif k == 'P':  # playing: the track's colour, the play mark in white (white says now)
            s.fillr(x, y, 12, 12, TRK[t])
            for d in range(4):
                s.rect(x + 4 + d, y + 2 + d, 1, 8 - 2 * d, INK)
        elif k == 'Q':  # queued: blinks; drawn here lit, edged white
            s.fillr(x, y, 12, 12, mix(TRK[t], WELL, 0.4)); s.box(x, y, 12, 12, INK)
        elif k == 'S':  # stopping: blinks in its colour
            s.fillr(x, y, 12, 12, mix(TRK[t], WELL, 0.55))
        else:
            s.fillr(x, y, 12, 12, mix(TRK[t], WELL, 0.25))
for t in range(8):  # the selected track: a white bar over its column
    s.rect(5 + t * 14, 24, 12, 2, INK if t == 2 else PANEL)
for i in range(16):  # the sixteen scenes
    x = 4 + i * 7
    s.fillr(x, 86, 6, 6, INK if i == 0 else (DIM if i in (1, 2, 5, 8) else OFF))
    if i < 4:
        s.rect(x, 93, 6, 1, YELLOW)
s.text(4, 99, 'SCENE 1  VERSE', INK)
s.text(4, 109, 'LAUNCH: 1 BAR', DIM, SILKF)
save(s, '06-session')
say('06 SESSION', 'Session, scenes 1 to 4. Track 3 selected. Scene 1, Verse. Track 1 clip 1 playing, track 2 clip 2 '
    'queued, track 6 clip 2 stopping. Launch at 1 bar.')

# 07 BROWSE ----------------------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'ADD TO TRACK 3', 0.0)
s.panel(0, 13, G, 107, CYAN)
x = 4
for lab, on in (('SYNTHS', 1), ('KITS', 0), ('FX', 0), ('MINE', 0)):
    w = s.tw(lab, SILKF) + 6
    s.button(x, 16, w, 9, lab, on, CYAN)
    x += w + 2
items = [('EVIL GENIUS', 'SID'), ('JUNE', 'POLY'), ('QUARTET', 'FM'), ('STRUM', 'PLUCK'), ('WAVES', 'WAVE'),
         ('ZONES', 'SAMPLER')]
for i, (name, kind) in enumerate(items):
    y = 29 + i * 14
    if i == 1:
        s.fillr(3, y - 2, 114, 13, CYAN)
    s.text(6, y + 1, name, PAPER if i == 1 else INK)
    s.text_r(114, y + 1, kind, PAPER if i == 1 else DIM, SILKF)
s.rect(117, 27, 1, 20, CYAN)
save(s, '07-browse')
say('07 BROWSE', 'Add to track 3: Synths, 6. June, poly synth. (Each turn says the name it lands on.)')

# 08 TRANSPORT -------------------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'TRANSPORT', 0.7)
s.panel(0, 13, G, 107, GREY)
s.well(4, 17, 112, 33, GREY)
s.text(8, 21, '120.0', INK, k=3)
s.text_r(112, 37, 'BPM', DIM, SILKF)
s.text(8, 54, 'BAR 12.3.1', INK)
s.button(4, 64, 26, 11, 'PLAY', True, GREEN)
s.button(32, 64, 22, 11, 'REC', True, REC)
s.button(56, 64, 28, 11, 'CLICK', False, YELLOW)
for b in range(4):  # the FM-1's own Wi-Fi signal
    s.rect(98 + b * 4, 72 - b * 2, 3, 3 + b * 2, CYAN if b < 3 else OFF)
s.knob_row(82, (('BPM', 0.4, '120'), ('SWING', 0.54, '54 %'), ('CLICK', 0.0, 'OFF'),
                                   ('QUANT', 0.5, '1 BAR')), ORANGE)
save(s, '08-transport')
say('08 TRANSPORT', 'Playing, 120 beats a minute, bar 12, beat 3. Recording. Click off. FM-1 on Wi-Fi, signal good.')

# 09 SHIFT held ------------------------------------------------------------------------------------------------------
s = Screen()
s.top(3, 'SHIFT', bar=YELLOW)
s.panel(0, 13, G, 107, YELLOW)
rows = [('SAVE', 'SAVE PROJECT'), ('HOME', 'SETTINGS'), ('PLAY', 'RETRIGGER'), ('REC', 'CAPTURE'), ('F1', 'UNDO'),
        ('F2', 'REDO'), ('B11+B', 'SOLO TRACK'), ('SELECT', 'MOVE DEVICE'), ('KEY', 'GHOST STEP')]
for i, (k, v) in enumerate(rows):
    y = 16 + i * 11
    s.button(4, y, 34, 9, k, False, YELLOW)
    s.text(43, y + 1, v, INK)
save(s, '09-shift-map')
say('09 SHIFT', 'Shift. Save: save project. Home: settings. Play: retrigger clips. Rec: capture. F1: undo. F2: redo. '
    'B11 and a track key: solo. Select: move device. A white key: ghost step.')

with open(os.path.join(HERE, 'screens', 'words.txt'), 'w') as f:
    f.write('What each screen says (Speech On; in Jog mode on request).\n\n' + '\n'.join(WORDS))
print('wrote', len(WORDS), 'screens')
