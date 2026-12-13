# LANES after the review of it (docs/reviews/SEQUENCERS-REVIEW.md, docs/reviews/DECISIONS.md): each pad's step has
# its own ratchet, chance and condition. Run: python3 gen.py. The board is the page as it draws itself today
# (base-lanes.png, 800 by 450 dots) with what is to be built drawn into it (../../devices/render/fd.py).
# A lime bar marks what is new; it is mark-up and is not built. Writes ../01-lanes.png at 2x.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "devices", "render"))
from fd import *
from PIL import Image
LIME, K = "#a8d24b", PAL[0]
X0, Y0, P, RP = 483, 246, 9, 12                           # the first cell, a step's pitch, a row's pitch
def cx(i): return X0 + P * i
def cy(r): return Y0 + RP * r
def dith(x, y, w, h, c):
    for yy in range(y, y + h):
        for xx in range(x, x + w):
            if (xx + yy) % 2 == 0: rect(xx, yy, 1, 1, c)
def drop(x, y, w, label, c=INK):
    rect(x, y, w, 13, PAPER); box(x, y, w, 13, c); text(x + 4, y + 3, label, c)
    rect(x + w - 10, y + 5, 5, 1, c); rect(x + w - 9, y + 6, 3, 1, c); rect(x + w - 8, y + 7, 1, 1, c)

im = Image.open(os.path.join(HERE, "base-lanes.png")).convert("RGB"); G.im = im; G.W, G.H = im.size; G.FACE = SANS
# SNARE is the chosen lane (KICK was)
rect(331, 245, 52, 24, PAPER); text(336, 248, "KICK", INK); rect(332, 258, 2, 10, K); text(336, 260, "SNARE", K)
# in the grid a step shows what is its own: fewer than every time, dithered; a ratchet, cut in slices; a condition, a notch
def cell(i, r): rect(cx(i), cy(r), 8, 9, PAPER)
cell(4, 1); dith(cx(4), cy(1), 8, 9, K)                                        # SNARE, step 5: CHANCE 50
cell(12, 1); [rect(cx(12) + k * 3, cy(1), 2, 9, K) for k in range(3)]          # SNARE, step 13: RATCHET 3
rect(cx(10) + 5, cy(2), 3, 3, PAPER)                                           # HAT, step 11: a condition (FILL)
rect(cx(12), cy(1) + 10, 8, 2, LIME); rect(cx(4), cy(1) + 10, 8, 2, LIME); rect(cx(10), cy(2) + 10, 8, 2, LIME)
# the lanes under the grid are the chosen pad's own: SNARE's two steps, and nothing of KICK's on those steps
for y in (373, 395, 416): rect(480, y, 150, 18, PAPER)
drop(247, 375, 82, "CHANCE"); drop(247, 397, 82, "RATCHET"); drop(247, 419, 82, "CONDITION")
for y in (376, 398, 420): text(336, y + 2, "OF SNARE", DIM)
rect(cx(4), 383, 7, 8, K); rect(cx(4), 383, 7, 1, INK); rect(cx(12), 375, 7, 16, K)                    # CHANCE: 50 and 100
rect(cx(4), 406, 7, 6, fade(K, 0.6))                                                                     # RATCHET: 1 and 3
for k in range(3): rect(cx(12), 397 + k * 5, 7, 4, K)
text(cx(4), 422, "-", DIM); text(cx(12), 422, "-", DIM)                                               # CONDITION: none on either
rect(241, 373, 2, 62, LIME)
G.im.resize((1600, 900), Image.NEAREST).save(os.path.join(HERE, "..", "01-lanes.png"))
