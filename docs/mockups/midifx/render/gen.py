# Keeping the notes that come out of the MIDI effects (docs/reviews/MIDI-FX-REVIEW.md, docs/reviews/DECISIONS.md).
# Run: python3 gen.py. Board 1 is the page as it draws itself today (base-routes.png, 800 by 450 dots) with what is
# to be built drawn into it (../../devices/render/fd.py); board 2 is the bake's list, today and after.
# A lime bar marks what is new; it is mark-up and is not built. Writes ../*.png at 2x.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "devices", "render"))
from fd import *
from PIL import Image
OUT = os.path.join(HERE, ".."); LIME, YEL = "#a8d24b", "#f2d22e"

def board_routes():
    im = Image.open(os.path.join(HERE, "base-routes.png")).convert("RGB"); G.im = im; G.W, G.H = im.size; G.FACE = SANS
    fillr(502, 278, 12, 14, PAL[1]); rect(502, 293, 12, 2, LIME)            # SYNTH's notes also play KEYS
    # KEYS records them: what arrives from SYNTH, after SYNTH's MIDI effects, is written into its clip as played notes would be
    fillr(370, 81, 57, 12, REC); rect(376, 85, 5, 5, PAPER); text(390, 84, "REC 2", PAPER); rect(370, 94, 57, 2, LIME)
    save(os.path.join(OUT, "01-track-to-track.png"))

def menu(x, y, w, title, rows, bar=None, c=YEL):
    h = 15 + 11 * len(rows) + 3 + (14 if bar else 0)
    rect(x, y, w, h, PANEL); box(x, y, w, h, c); rect(x + 2, y + 2, w - 4, 11, c); text(x + 5, y + 4, title, PAPER)
    yy = y + 15
    if bar:                                               # one bar of two parts, round at its outer ends only
        hw = (w - 8) // 2
        fillr(x + 4, yy, hw * 2, 11, OFF); fillr(x + 4 + hw, yy, hw, 11, c); rect(x + 4 + hw, yy, 2, 11, c)
        ctext(x + 4, yy + 2, hw, bar[0], c); ctext(x + 4 + hw, yy + 2, hw, bar[1], PAPER); yy += 14
    for i, r in enumerate(rows): text(x + 15, yy + 2 + 11 * i, r, DIM)
def board_bake():
    new(800, 120); G.FACE = SANS; rect(0, 0, 800, 120, PAPER)
    bars = ["1 BAR", "2 BARS", "4 BARS", "8 BARS", "16 BARS"]
    text(8, 6, "TODAY", DIM); menu(8, 18, 200, "BAKE CLIP 1: WHAT STEP PLAYS", bars)
    text(240, 6, "AFTER", LIME); menu(240, 18, 300, "BAKE CLIP 1 OF SYNTH", bars, bar=("WHAT STEP PLAYS", "AFTER THE MIDI EFFECTS"))
    rect(236, 33, 2, 11, LIME)
    save(os.path.join(OUT, "02-bake.png"))

board_routes(); board_bake()
