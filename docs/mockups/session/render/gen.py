# The session after the review of it (docs/reviews/SESSION-ARRANGER-REVIEW.md, docs/reviews/DECISIONS.md).
# Run: python3 gen.py. Each board is the page as it draws itself today (base-*.png, 800 by 450 dots, a dot a pixel)
# with what is to be built drawn into it with the page's own shapes (../../devices/render/fd.py).
# A lime bar marks what is new; it is mark-up and is not built. Writes ../*.png at 2x.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "devices", "render"))
from fd import *
from PIL import Image
OUT = os.path.join(HERE, "..")
LIME, YEL, GO = "#a8d24b", "#f2d22e", "#4bd26b"

def start(name):
    im = Image.open(os.path.join(HERE, name)).convert("RGB")
    G.im = im; G.W, G.H = im.size; G.FG = INK; G.FACE = SANS
def mark(x0, x1, y): rect(x0, y, x1 - x0, 2, LIME)
def shift(x0, x1, dx, y0, y1, bg=PAPER):
    reg = G.im.crop((x0, y0, x1, y1)); rect(x0, y0, x1 - x0, y1 - y0, bg); G.im.paste(reg, (x0 + dx, y0))
def tri(x, y, c):                                        # the page's play sign, five dots tall
    for i in range(3): rect(x + i, y + i, 1, 5 - 2 * i, c)
def drop(x, y, w, label, c=INK):                         # a list's button, as VELOCITY's in the clip's column
    rect(x, y, w, 13, PAPER); box(x, y, w, 13, c); text(x + 4, y + 3, label, c)
    rect(x + w - 10, y + 5, 5, 1, c); rect(x + w - 9, y + 6, 3, 1, c); rect(x + w - 8, y + 7, 1, 1, c)
def menu(x, y, w, title, rows, at=-1, c=YEL):            # a right-click list, as the page draws one
    h = 15 + 11 * len(rows) + 3
    rect(x, y, w, h, PANEL); box(x, y, w, h, c); rect(x + 2, y + 2, w - 4, 11, c); text(x + 5, y + 4, title, PAPER)
    for i, r in enumerate(rows):
        yy = y + 15 + 11 * i
        if i == at: rect(x + 2, yy, w - 4, 11, OFF)
        if r.startswith("*"): rect(x + 6, yy + 3, 5, 5, c); r = r[1:]        # the one that is set
        text(x + 15, yy + 2, r, INK if i == at else DIM)
    return h
def follow(x, y, c):                                     # the sign of a clip with a follow action: an arrow that turns down
    rect(x, y, 5, 1, c); rect(x + 4, y, 1, 5, c); rect(x + 2, y + 4, 5, 1, c); rect(x + 3, y + 5, 3, 1, c); rect(x + 4, y + 6, 1, 1, c)

def signs():                                             # SUB 1, 2 and 3 each go on to the next
    for i, y in enumerate((40, 54, 68)):                 # (the name is cut ten dots sooner, to leave the sign its place)
        bg = "#%02x%02x%02x" % G.im.getpixel((313, y + 1)); rect(322, y, 42, 9, bg); text(324, y + 1, "SUB %d" % (i + 1), PAPER); follow(357, y + 1, PAPER)

def topbar(held=False):
    """the launch setting after the metronome, as Live has it; FILL after the position"""
    shift(404, 468, 66, 4, 19)                            # the key and the scale move right
    shift(356, 384, 34, 4, 19)                            # the position moves right
    fillr(357, 5, 30, 13, OFF); tri(361, 9, DIM); text(368, 8, "BAR", INK); mark(357, 387, 20)
    button(424, 5, 30, 13, "FILL", held, INK, over=held); mark(424, 454, 20)

def board_session():
    start("base-devices.png"); topbar(held=True)
    # a clip with a follow action carries its sign at its right end
    signs(); mark(354, 365, 81)
    # the scene's list, with what is new in it
    h = menu(690, 60, 108, "SCENE 2 VERSE", ["RENAME", "LAUNCH", "COPY", "PASTE OVER IT", "INSERT A SCENE", "DELETE"], at=4)
    rect(686, 60 + 15 + 22, 2, 44, LIME)
    save(os.path.join(OUT, "01-session.png"))

def board_clip():
    start("base-clip.png"); topbar()
    x, w = 247, 82
    rect(245, 253, 86, 120, PAPER)                        # the column under the clip's name
    hw = w // 2
    fillr(x, 254, hw, 11, OFF); ctext(x, 256, hw, "CLIP", YEL)                # one bar, two parts: round at its outer ends only
    fillr(x + hw, 254, hw, 11, YEL); ctext(x + hw, 256, hw, "LAUNCH", PAPER)
    rect(x + hw - 1, 254, 2, 11, OFF); rect(x + hw, 254, 1, 11, PAPER); rect(x + hw + 1, 254, 1, 11, YEL)
    mark(x, x + w, 266)
    text(x, 271, "MODE", DIM); drop(x, 280, w, "TRIGGER")
    text(x, 297, "LAUNCH AT", DIM); drop(x, 306, w, "PROJECT: BAR")
    text(x, 323, "FOLLOW", DIM); drop(x, 332, w, "NEXT CLIP")
    text(x, 351, "AFTER", DIM)
    fillr(x + 30, 348, 13, 13, OFF); ctext(x + 30, 351, 13, "-", INK)
    fillr(x + 45, 348, 22, 13, OFF); ctext(x + 45, 351, 22, "2", INK)
    fillr(x + 69, 348, 13, 13, OFF); ctext(x + 69, 351, 13, "+", INK)
    text(x, 364, "TIMES ROUND", DIM)
    rect(241, 269, 2, 102, LIME)
    signs()
    save(os.path.join(OUT, "02-clip-launch.png"))

def board_lists():
    new(800, 150); G.FACE = SANS
    rect(0, 0, 800, 150, PAPER)
    cols = [(8, 120, "LAUNCH AT", ["AT ONCE", "NEXT BEAT", "*NEXT BAR"], "THE TOP BAR"),
            (140, 110, "MODE", ["*TRIGGER", "GATE", "TOGGLE"], "A CLIP'S: MODE"),
            (262, 140, "LAUNCH AT", ["*AS THE PROJECT: BAR", "AT ONCE", "NEXT BEAT", "NEXT BAR"], "A CLIP'S: LAUNCH AT"),
            (414, 130, "FOLLOW", ["*NOTHING", "STOP", "PLAY AGAIN", "NEXT CLIP", "CLIP BEFORE", "FIRST CLIP", "LAST CLIP", "ANY CLIP", "ANY OTHER CLIP"], "A CLIP'S: FOLLOW"),
            (556, 120, "SCENE 2 VERSE", ["RENAME", "LAUNCH", "COPY", "PASTE OVER IT", "INSERT A SCENE", "DELETE"], "A SCENE'S RIGHT-CLICK")]
    for x, w, t, rows, cap in cols:
        text(x, 6, cap, LIME); menu(x, 18, w, t, rows)
    save(os.path.join(OUT, "03-lists.png"))

board_session(); board_clip(); board_lists()
