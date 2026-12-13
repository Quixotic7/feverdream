# A record arm for each track (docs/M0-AUDIT.md 183, the owner's answer on routed notes: "any track with record
# armed"). Run: python3 gen.py. Each board is the page as it draws itself today (base-*.png, 800 by 450 dots, a dot a
# pixel) with what is to be built drawn into it with the page's own shapes (../../devices/render/fd.py).
# A lime bar marks what is new; it is mark-up and is not built. Writes ../*.png at 2x.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "devices", "render"))
from fd import *
from PIL import Image
OUT = os.path.join(HERE, "..")
LIME = "#a8d24b"
CW, SX, SBY, BQ = 62, 247, 198, 18                       # the session: a track's width, the first strip's buttons, their row

def start(name):
    im = Image.open(os.path.join(HERE, name)).convert("RGB")
    G.im = im; G.W, G.H = im.size; G.FG = INK; G.FACE = SANS
def mark(x0, x1, y): rect(x0, y, x1 - x0, 2, LIME)
def px(x, y): return "#%02x%02x%02x" % G.im.getpixel((x, y))[:3]
def dot(x, y, w, h, c):                                   # the arm sign, as the page draws it in a button w by h
    rect(x + ((w - 3) >> 1), y + ((h - 5) >> 1), 3, 5, c); rect(x + ((w - 5) >> 1), y + ((h - 3) >> 1), 5, 3, c)
def arm(x, y, w, h, c, state):                            # 0 not armed, 1 armed, 2 armed while Record is on
    fillr(x, y, w, h, OFF if state == 0 else c if state == 1 else REC); dot(x, y, w, h, c if state == 0 else PAPER)
def record_on():                                          # the top bar's Record, lit
    x0 = next(x for x in range(205, 240) if px(x, 11) == REC or px(x, 12) == REC) - 6
    fillr(x0, 5, 18, 13, REC); rect(x0 + 6, 9, 5, 5, PAPER); rect(x0 + 7, 8, 3, 7, PAPER); rect(x0 + 5, 10, 7, 3, PAPER)

def strip(t, state): arm(SX + 2 * (BQ + 1) + t * CW, SBY, BQ, 13, PAL[t], state)

def board_armed():                                        # KIT is chosen and so armed; KEYS was armed too, with Shift
    start("base-session.png")
    strip(0, 1); strip(2, 1); mark(SX + 2 * (BQ + 1) + 2 * CW, SX + 2 * (BQ + 1) + 2 * CW + BQ, SBY + 15)
    save(os.path.join(OUT, "01-two-armed.png"))

def board_recording():                                    # Record on: every armed track's button is red
    start("base-session.png"); record_on()
    strip(0, 2); strip(2, 2)
    mark(SX + 2 * (BQ + 1), SX + 2 * (BQ + 1) + BQ, SBY + 15); mark(SX + 2 * (BQ + 1) + 2 * CW, SX + 2 * (BQ + 1) + 2 * CW + BQ, SBY + 15)
    save(os.path.join(OUT, "02-recording.png"))

def board_arrange():                                      # the arrangement's track list: an arm button after S, the list 13 wider
    start("base-arrange.png"); record_on()
    AX, D, Y0, Y1, AR = 349, 13, 22, 222, 23              # where the fold arrow stood; how far all moves right
    for y0, y1, x1 in ((Y0, 38, 712), (38, Y1, 800 - D)):  # the ruler moves under GRID and zoom, which stay; the rows move whole
        reg = G.im.crop((AX, y0, x1, y1)); G.im.paste(reg, (AX + D, y0))
    for y in range(Y0, Y1):                               # the gap takes the row's own ground
        rect(AX, y, D, 1, px(300 if y < 38 else 322, y))
    for t in range(8):
        y = 38 + t * AR + 6
        arm(AX, y, 12, 11, PAL[t], 2 if t in (0, 2) else 0)
    mark(AX, AX + 12, 38 + 8 * AR + 2)
    save(os.path.join(OUT, "03-arrange.png"))

board_armed(); board_recording(); board_arrange()
