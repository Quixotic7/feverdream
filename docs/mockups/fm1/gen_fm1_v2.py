#!/usr/bin/env python3
"""Fever Dream on an FM-1, round 2: the screens for the owner's first test on a real FM-1 (12 December 2026).

New here: PRESETS picks the track, the black keys pick the device, a quick click of B11 makes the white keys a
keyboard while the knobs keep editing, B11 held picks pads on a drum track, OCT-/OCT+ are F1/F2 as in Fizz,
Elasticat and Evil Genius, ChoralRoot takes the keybed, and the screen gets more contrast.

Uses gen_fm1_screens.py's drawing (the page's look, its faces read from web/js). Writes screens-v2/ (240 x 240) and
screens-v2-x2/ (480 x 480), and contrast/ (before and after, from the build's own screens). Standard library and PIL.
"""
import os
import re

HERE = os.path.dirname(os.path.abspath(__file__))
SRC = open(os.path.join(HERE, 'gen_fm1_screens.py')).read()
exec(SRC.split('\nCHAIN = [')[0].replace('__file__', repr(os.path.join(HERE, 'gen_fm1_screens.py'))))   # the look only

WORDS2 = []


def save2(s, name, words):
    for folder, k in (('screens-v2', 2), ('screens-v2-x2', 4)):
        os.makedirs(os.path.join(HERE, folder), exist_ok=True)
        rows = []
        for y in range(G):
            r = [rgb(v) for v in s.c[y] for _ in range(k)]
            rows.extend([r] * k)
        png(os.path.join(HERE, folder, name + '.png'), rows)
    WORDS2.append('%s\n  %s\n' % (name, words))


MAGENTA = '#9b7bff'


def keybelt(s, y, items, sel):
    """The chain as the black keys: each box carries its key's number above it (B1 ...). The FM-1's key lights
    have one colour and four levels, so the colours live here on the screen; the keys say: lit = chosen,
    dim = a device there, off = nothing."""
    x = 2
    for i, (name, hue) in enumerate(items):
        w = max(s.tw(name, SILKF) + 4, 11)
        s.text_c(x + w // 2, y - 8, 'B%d' % (i + 1), INK if i == sel else DIM, SANS)
        s.fillr(x, y, w, 9, hue if i == sel else OFF)
        if i != sel:
            s.rect(x, y + 8, w, 1, hue)               # its kind's colour, a line under it
        s.text(x + 2, y + 1, name, PAPER if i == sel else DIM, SILKF)
        x += w + 1


CHAIN2 = [('ARP', YELLOW), ('JUNE', ORANGE), ('DLY', CYAN), ('VERB', CYAN)]


def device_top(s, title, hue, page=0, pages=4, device='JUNE'):
    """Fizz's top line: the page dots first, always in the same place, then the page's name; the device's name
    at the right. The chosen page's dot is a block of the device's colour, the others dark."""
    s.panel(0, 13, G, 82, hue)
    for i in range(pages):
        s.fillr(4 + i * 6, 16, 5, 5, hue if i == page else OFF)
    s.text(6 + pages * 6, 15, title, hue, SILKF)
    s.text_r(115, 15, device, DIM, SILKF)


# A. TRACK: the black keys are the chain ----------------------------------------------------------------------------
s = Screen()
s.top(3, 'BRASS PAD', 0.66)
device_top(s, 'VCF', ORANGE)
s.well(4, 25, 112, 30, ORANGE)
filter_pic(s, 5, 26, 110, 28, 0.42, 0.55, ORANGE)
s.text(7, 28, 'FREQ 1.2 KHZ', INK)
s.knob_row(60, (('FREQ', 0.55, '1.2 K'), ('RES', 0.6, '60 %'), ('ENV', 0.7, '+40 %'), ('KEY', 0.5, '50 %')), ORANGE)
keybelt(s, 108, CHAIN2, 1)
save2(s, 'A-track-device-keys', 'Track 3, Brass Pad. June, VCF, page 1 of 4. (B2: "June". PRESETS: "Track 4, Lead".)')

# B. TRACK with the keyboard on (B11 clicked) -----------------------------------------------------------------------
s = Screen()
s.top(3, 'BRASS PAD', 0.8)
s.fillr(70, 1, 27, 9, GREEN)                       # the keyboard's mark in the top bar: the white keys play
s.text_c(83, 2, 'KEYS', PAPER, SILKF)
device_top(s, 'VCF', ORANGE)
s.well(4, 25, 112, 30, ORANGE)
filter_pic(s, 5, 26, 110, 28, 0.55, 0.7, ORANGE)
s.text(7, 28, 'FREQ 1.6 KHZ', INK)
s.text_r(114, 46, 'C3 EB3 G3', GREEN)
s.knob_row(60, (('FREQ', 0.62, '1.6 K'), ('RES', 0.7, '70 %'), ('ENV', 0.7, '+40 %'), ('KEY', 0.5, '50 %')), ORANGE)
keybelt(s, 108, CHAIN2, 1)
save2(s, 'B-track-keyboard', 'Keyboard on: the white keys play C minor, octave 3. (Each knob turn as before: "Frequency: 1.6 kilohertz".)')

# The step view: what B11, F1 and F2 show while held (the owner, 13 December: see the trigs, the locks and the
# ghost steps at a glance, and which page). Pages on top (B1-B8 under B11, as Fizz), the page's sixteen steps under
# them, one cell over each white key.
TRIG, LOCKED, GHOST = 'T', 'L', 'G'
STEPS_P2 = {0: TRIG, 2: GHOST, 4: LOCKED, 6: TRIG, 8: TRIG, 10: GHOST, 11: TRIG, 12: LOCKED, 14: TRIG}


PAGES = [{0: TRIG, 4: TRIG, 8: TRIG, 12: TRIG, 6: GHOST},
         STEPS_P2,
         {0: TRIG, 3: LOCKED, 8: TRIG, 10: TRIG, 14: GHOST},
         {0: TRIG, 2: TRIG, 4: TRIG, 6: LOCKED, 8: TRIG, 9: TRIG, 12: TRIG, 13: GHOST, 15: TRIG}]


def pages(s, y, book, page, playing, hue):
    """The clip's pages as a 4 x 2 grid of square boxes (pages 1-4 over 5-8, as B1-B8 change them), each box the
    page's sixteen steps in four rows of four, so a page reads as its steps and never as a track: a trig a dot of
    the track's colour, a trig with locks a dot of the dimmer colour, a ghost a grey dot. The page shown is edged
    white, the clip's other pages grey; a page past the clip's length is an empty dark square. The playing page has
    a white bar under it."""
    cell, box, gap, vgap = 4, 22, 5, 2
    x0 = (G - (4 * box + 3 * gap)) // 2
    for i in range(8):
        x, yy = x0 + (i % 4) * (box + gap), y + (i // 4) * (box + vgap)
        if i >= len(book):
            s.fillr(x, yy, box, box, OFF)
            continue
        s.fillr(x, yy, box, box, WELL)
        s.box(x, yy, box, box, INK if i == page else GREY)
        for st in range(16):
            cx, cy = x + 2 + (st % 4) * (cell + 1), yy + 2 + (st // 4) * (cell + 1)
            k = book[i].get(st)
            if k == GHOST:
                dither(s, cx, cy, cell, cell, hue)
                continue
            c = hue if k == TRIG else mix(hue, WELL, 0.5) if k == LOCKED else PANEL
            s.rect(cx, cy, cell, cell, c)
        if i == playing:
            s.rect(x + 3, yy + box + 1, box - 6, 1, INK)


def dither(s, x, y, w, h, c):
    """One ink, half its dots: the page's one-ink dither, so a ghost reads as see-through."""
    for yy in range(y, y + h):
        for xx in range(x, x + w):
            if (xx + yy) % 2 == 0:
                s.px(xx, yy, c)


def steps(s, y, cells, hue, mark=(), play=None, h=24):
    """Sixteen step cells (the owner, 13 December): a trig a block of the track's colour, a trig with locks dimmer
    with a white cap, a ghost step the same block dithered (see-through), no step only a line at the foot. No
    outlines: the playing step is drawn white (white says now); copied or picked-up steps have a yellow bar over
    them."""
    for i in range(16):
        x = 4 + i * 7
        k = cells.get(i)
        c = INK if i == play else hue
        if k == TRIG:
            s.rect(x, y, 6, h, c)
        elif k == LOCKED:
            s.rect(x, y, 6, h, INK if i == play else mix(hue, WELL, 0.45))
            s.rect(x, y, 6, 2, INK)                   # its locks: a white cap
        elif k == GHOST:
            dither(s, x, y, 6, h, c)
        else:
            s.rect(x, y + h - 2, 6, 2, INK if i == play else GREY)
        if i in mark:
            s.rect(x, y - 3, 6, 2, YELLOW)


def stepmap(name, title, rows, words, mark=(), hand=None):
    s = Screen()
    s.top(3, title, bar=YELLOW)
    if not hand:
        s.text_r(116, 2, 'PAGE 2/4', PAPER)
    s.panel(0, 13, G, 107, YELLOW)
    pages(s, 15, PAGES, 1, 0, TRK[2])
    steps(s, 107, STEPS_P2, TRK[2], mark=mark, play=6, h=10)       # the steps at the foot, next to the keys
    if hand:
        s.text_r(116, 2, hand, PAPER)
    for i, (k, v) in enumerate(rows):
        y = 64 + i * 10
        s.button(4, y, 38, 9, k, False, YELLOW)
        s.text(46, y + 1, v, INK)
    save2(s, name, words)


# D. B11 held: the step view ----------------------------------------------------------------------------------------
stepmap('D-b11-map', 'B11 HELD', [('B1-B8', 'PAGE'), ('CLICK', 'KEYS / STEPS'), ('STEP+', 'RESET STEP'),
                                   ('PRESETS', 'CLIP')],
        'B11. Page 2 of 4, playing page 1. Steps 1, 7, 9, 12 and 15 trigs; 5 and 13 with locks; 3 and 11 ghost steps. '
        'B1 to B8: page. Click: the white keys play or are steps.')

# E, F. F1 / F2 held: the same step view, what is copied or in the hand marked --------------------------------------
stepmap('E-f1-map', 'F1 COPY', [('WHITE', 'COPY, PASTE'), ('BLACK', 'COPY DEVICE'), ('F1+F2', 'PANIC'),
                                ('TAP', 'OCTAVE DOWN')],
        'F1, copy. Page 2 of 4. Steps 5 to 8 copied. White keys: copy, then paste. Black keys: copy a device.',
        mark=(4, 5, 6, 7), hand='4 COPIED')
stepmap('F-f2-map', 'F2 MOVE', [('WHITE', 'CUT, DROP'), ('BLACK', 'DELETE DEVICE'), ('F1+F2', 'PANIC'),
                                ('TAP', 'OCTAVE UP')],
        'F2, move. Page 2 of 4. Steps 9 and 12 in the hand. White keys: pick up, then drop. Black keys: delete a device.',
        mark=(8, 11), hand='2 IN HAND')

# C. A drum track, B11 held: the chosen pad's steps, and the white keys pick the pad --------------------------------
s = Screen()
s.top(5, 'B11  PAD 2 SNARE', bar=YELLOW)
s.text_r(116, 2, '2/4', PAPER)
s.panel(0, 13, G, 107, YELLOW)
KIT = [{0: TRIG, 8: TRIG}, {4: TRIG, 7: LOCKED, 12: TRIG, 14: GHOST}, {4: TRIG, 12: TRIG}, {4: TRIG, 12: TRIG, 15: TRIG}]
pages(s, 15, KIT, 1, 0, TRK[4])
steps(s, 102, KIT[1], TRK[4], play=6, h=14)                       # the pad's steps at the foot
for i in range(16):                               # the pads, one over each white key
    x = 4 + i * 7
    s.fillr(x, 65, 6, 32, INK if i == 1 else mix(TRK[4], WELL, 0.25 if i < 14 else 0.75))
save2(s, 'C-drum-b11-pads', 'B11. Pad 2, Snare, page 2 of 4: steps 5 and 13, 8 with locks, 15 ghost. White keys pick the pad.')

def modmap(name, title, bar, rows, words):
    s = Screen()
    s.top(3, title, bar=bar)
    s.panel(0, 13, G, 107, bar)
    for i, (k, v) in enumerate(rows):
        y = 16 + i * 11
        s.button(4, y, 38, 9, k, False, bar)
        s.text(46, y + 1, v, INK)
    save2(s, name, words)


modmap('G-shift-map', 'SHIFT (GLO)', YELLOW,
       [('F1 / F2', 'UNDO / REDO'), ('SAVE', 'SAVE PROJECT'), ('HOME', 'SETTINGS'), ('SELECT', 'TEMPO'),
        ('ALGO', 'SCALE'), ('PRESETS', 'ROOT'), ('KNOB', 'FINE'), ('WHITE', 'GHOST STEP'), ('REC', 'CAPTURE')],
       'Shift. F1, F2: undo, redo. Save: save project. Home: settings. Select: tempo. Algorithm: scale. '
       'Presets: root. A knob: fine steps. A white key: ghost step. Rec: capture.')

# I. A page turned: B2 again (or ALGORITHM) --------------------------------------------------------------------------
s = Screen()
s.top(3, 'BRASS PAD', 0.66)
device_top(s, 'ENV', ORANGE, page=1)
s.well(4, 25, 112, 30, ORANGE)
pts = [(5, 53), (22, 27), (44, 38), (88, 38), (114, 53)]          # the envelope's picture: attack, decay, sustain, release
fill = mix(ORANGE, WELL, 0.62)
for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
    for x in range(x0, x1 + 1):
        y = round(y0 + (y1 - y0) * (x - x0) / max(1, x1 - x0))
        s.rect(x, y + 1, 1, 54 - y, fill)
        s.px(x, y, ORANGE)
s.fillr(24, 33, 72, 13, PANEL)                                  # the page change, said big in the well for 1 s
s.box(24, 33, 72, 13, ORANGE)
s.text_c(60, 36, 'PAGE 2  ENV', INK)
s.knob_row(60, (('ATK', 0.2, '12 MS'), ('DEC', 0.45, '340'), ('SUS', 0.6, '60 %'), ('REL', 0.5, '800')), ORANGE)
keybelt(s, 108, CHAIN2, 1)
save2(s, 'I-page-turned', 'Page 2 of 4, Envelope. (Then each turn: "Attack: 14 milliseconds".)')

# J. SEL held: the track's layout ----------------------------------------------------------------------------------
s = Screen()
s.top(3, 'LAYOUT', bar=YELLOW)
s.text_r(116, 2, 'TRACK 3', PAPER)
s.panel(0, 13, G, 107, YELLOW)
opts = [('DEFAULT', 'DEVICES + NOTES', 1), ('CHROMATIC', '27 KEYS', 1), ('DRUM 16', '16 PITCHES', 0), ('CHORAL ROOT', 'ON THIS TRACK', 1)]
for i, (nm, sub, ok) in enumerate(opts):
    y = 20 + i * 20
    if i == 3:
        s.fillr(3, y - 2, 114, 16, YELLOW)
    s.text(6, y, nm, PAPER if i == 3 else (INK if ok else OFF))
    s.text(6, y + 7, sub, PAPER if i == 3 else (DIM if ok else OFF), SILKF)
save2(s, 'J-sel-layouts', 'Layout for track 3: Choral Root. (Drum 16 is for a kit: not on this track.)')

# H. KEYS with ChoralRoot on the track: the keybed is ChoralRoot's ----------------------------------------------------
s = Screen()
s.top(3, 'CHORDS', 0.7)
s.text_r(95, 2, 'KEY C', DIM)
s.panel(0, 13, G, 107, YELLOW)
s.well(4, 16, 112, 34, YELLOW)
s.text_c(60, 20, 'C MIN 7', INK, k=2)
s.text_c(60, 39, 'C3 EB3 G3 BB3', DIM)
KX = 5 + (110 - (16 * 6 - 1)) // 2
ZW = {0: ORANGE, 1: ORANGE, 2: ORANGE, 3: ORANGE}  # F3 G3 A3 B3: the extensions 6 m7 M7 9
for i in range(16):
    x = KX + 6 * i
    c = mix(ORANGE, WELL, 0.3) if i < 4 else GREEN if i == 4 else INK
    if i == 2:
        c = ORANGE
    s.rect(x, 54, 5, 34, c)
for j, wi in enumerate([0, 1, 2, 4, 5, 7, 8, 9, 11, 12, 14]):
    x = KX + 6 * wi + 4
    s.rect(x - 1, 54, 5, 20, WELL)
    c = YELLOW if j == 1 else mix(YELLOW, WELL, 0.35) if j < 3 else DIM
    s.rect(x, 54, 3, 19, c)
s.text(KX, 91, '6 M7 M7 9', ORANGE, SILKF)
s.text(KX + 24, 99, 'ROOTS C4 - G5', GREEN, SILKF)
s.text(KX + 2, 108, 'DIM MIN MAJ', YELLOW, SILKF)
save2(s, 'H-keys-choralroot', 'Choral Root, key of C. C minor 7: C, E flat, G, B flat. (Each chord change says its name.)')

with open(os.path.join(HERE, 'screens-v2', 'words.txt'), 'w') as f:
    f.write('What each round-2 screen says (Speech On; in Jog mode on request).\n\n' + '\n'.join(WORDS2))

# Contrast: the build's own screens, then the same with the curve the FM-1 would get ---------------------------------
from PIL import Image  # noqa: E402

SHOTS = os.path.normpath(os.path.join(HERE, '..', '..', '..', '.claude', 'worktrees', 'fm1-surface', 'build', 'fm1shots'))
LO, HI = 20, 232                                   # darks under LO go black, lights over HI go white; between, a line


def curve(v):
    return max(0, min(255, round((v - LO) * 255 / (HI - LO))))


os.makedirs(os.path.join(HERE, 'contrast'), exist_ok=True)
for name in ('01-track', '06-mix', '08-keys'):
    src = os.path.join(SHOTS, name + '.png')
    if not os.path.exists(src):
        continue
    im = Image.open(src).convert('RGB')
    im.save(os.path.join(HERE, 'contrast', name + '-now.png'))
    im.point(curve).save(os.path.join(HERE, 'contrast', name + '-more.png'))
print('wrote', len(WORDS2), 'screens and the contrast pairs')
