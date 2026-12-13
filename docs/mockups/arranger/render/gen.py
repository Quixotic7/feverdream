# The arranger after the review of it (docs/reviews/SESSION-ARRANGER-REVIEW.md, docs/reviews/DECISIONS.md).
# Run: python3 gen.py. Each board is the page as it draws itself today (base-arrange.png, 800 by 450 dots, a dot a
# pixel) with what is to be built drawn into it with the page's own shapes (../../devices/render/fd.py).
# A lime bar marks what is new; it is mark-up and is not built. Writes ../*.png at 2x.
import os, sys
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "devices", "render"))
from fd import *
from PIL import Image
OUT = os.path.join(HERE, "..")
LIME, YEL = "#a8d24b", "#f2d22e"
OX, GX, SY, TOP, AR, BW, ALH = 245, 353, 24, 38, 23, 24, 36     # the list's left, the timeline's left, the ruler, the first row, a row, a bar, a lane
# (a lane is 18 dots tall today; the one shown has been dragged to twice that)
ADD = 14                                                 # the track list is this much wider, for the lanes' button

def start(extra=0):
    im = Image.open(os.path.join(HERE, "base-arrange.png")).convert("RGB")
    out = Image.new("RGB", (im.width, im.height + extra), PAPER); out.paste(im, (0, 0))
    G.im = out; G.W, G.H = out.size; G.FG = INK; G.FACE = SANS
def mark(x0, x1, y): rect(x0, y, x1 - x0, 2, LIME)
def vmark(x, y0, y1): rect(x, y0, 2, y1 - y0, LIME)
def bx(b): return GX + ADD + round(b * BW)
def ry(t, lanes_above=0): return TOP + t * AR + lanes_above * ALH
def dith(x, y, w, h, c, kind="d25"):
    for yy in range(y, y + h):
        for xx in range(x, x + w):
            if (kind == "d50" and (xx + yy) % 2 == 0) or (kind == "d25" and xx % 2 == 0 and yy % 2 == 0): rect(xx, yy, 1, 1, c)
def menu(x, y, w, title, rows, at=-1, c=YEL):
    h = 15 + 11 * len(rows) + 3
    rect(x, y, w, h, PANEL); box(x, y, w, h, c); rect(x + 2, y + 2, w - 4, 11, c); text(x + 5, y + 4, title, PAPER)
    for i, r in enumerate(rows):
        yy = y + 15 + 11 * i
        if i == at: rect(x + 2, yy, w - 4, 11, OFF)
        if r.startswith("*"): rect(x + 6, yy + 3, 5, 5, c); r = r[1:]
        text(x + 15, yy + 2, r, INK if i == at else DIM)
    return h
def link(x, y, c):                                       # the sign of an item that is still its session clip: two links of a chain
    box(x, y + 1, 5, 5, c); box(x + 3, y + 1, 5, 5, c)
def lanesign(x, y, c, open_=False):                      # the lanes' button: an arrow, right while they are folded away, down while they show
    for i in range(3):
        if open_: rect(x + 1 + i, y + 2 + i, 7 - 2 * i - 1, 1, c)
        else: rect(x + 3 + i, y + i, 1, 7 - 2 * i, c)

def widen():
    """the track list 14 dots wider: the timeline moves right and loses its last 14 dots"""
    reg = G.im.crop((GX - 1, SY, 800 - ADD, 222)); G.im.paste(reg, (GX - 1 + ADD, SY))
    rect(GX - 1, SY, ADD, 222 - SY, PAPER)
    for t in range(8):
        y = TOP + t * AR
        c = PAL[t]; sel = t == 1
        if sel: rect(GX - 1, y, ADD, AR - 1, c)
        rect(GX - 1, y + AR - 1, ADD, 1, INK if t == 7 else GREY)
        rect(OX + 106, y + 6, 12, 11, PAPER); fillr(OX + 106, y + 6, 12, 11, OFF); lanesign(OX + 108, y + 8, c)
    rect(GX - 1, SY + 13, ADD, 1, OFF)
    rect(GX + ADD - 1, SY, 1, 222 - SY, OFF)
def lanebtn_on(t, y):
    c = PAL[t]; fillr(OX + 106, y + 6, 12, 11, PAPER if t == 1 else c); lanesign(OX + 108, y + 8, c if t == 1 else PAPER, True)
def openrow(t):
    """room for one lane under track t: everything below moves down a lane's height"""
    y = TOP + (t + 1) * AR
    reg = G.im.crop((OX, y, 800, G.H - ALH)); G.im.paste(reg, (OX, y + ALH))
    rect(OX, y, 800 - OX, ALH, PAPER); rect(OX, y + ALH - 1, 800 - OX, 1, GREY); rect(GX + ADD - 1, y, 1, ALH, OFF)
    px = G.im.load()                                      # the browser beside it grows by as much, at a line of it with no words
    by = next(q for q in range(218, 180, -1) if len({px[x, q] for x in range(4, OX - 4)}) <= 3)
    low = G.im.crop((0, by, OX, G.H - ALH)); G.im.paste(low, (0, by + ALH))
    line = G.im.crop((0, by, OX, by + 1)).resize((OX, ALH)); G.im.paste(line, (0, by))
    return y
def label(b, t, name, linked, c, lanes_above=0, w=None):
    x, y = bx(b), ry(t, lanes_above)
    w = w or tw(name) + 16
    rect(x + 1, y + 2, w, 9, PAPER)
    if linked: link(x + 3, y + 3, c); text(x + 13, y + 3, name, INK)
    else: text(x + 3, y + 3, name, INK)
def tools():
    """at the ruler's right end, over it: the grid, and the zoom"""
    x = 800 - 86; rect(x - 2, SY, 88, 13, PAPER)
    fillr(x, SY + 1, 58, 11, OFF); text(x + 4, SY + 3, "GRID", DIM); text(x + 30, SY + 3, "BEAT", INK)
    fillr(x + 60, SY + 1, 12, 11, OFF); ctext(x + 60, SY + 3, 12, "-", INK)
    fillr(x + 73, SY + 1, 12, 11, OFF); ctext(x + 73, SY + 3, 12, "+", INK)
    mark(x, x + 85, SY + 13)

def scene(writing=False):
    start(ALH); widen(); tools()
    ly = openrow(1); lanebtn_on(1, TOP + AR)
    mark(OX + 106, OX + 118, TOP + AR + 19)
    # the items: every one still its session clip carries the chain; SUB 2 has been changed here and is its own
    K, S, G3 = PAL[0], PAL[1], PAL[2]
    for b, t, n, lk, c, la in ((0, 0, "BEAT A", 1, K, 0), (4, 0, "BEAT B", 1, K, 0), (2, 1, "SUB 1", 1, S, 0), (4, 1, "SUB 2", 0, S, 0),
                               (8, 1, "SUB 3", 1, S, 0), (2, 2, "CHORDS", 1, G3, 1), (4, 2, "CHORDS 2", 1, G3, 1), (8, 2, "STABS", 1, G3, 1)):
        if n == "BEAT A": rect(bx(0) + 1, ry(0) + 2, 94, 9, K); link(bx(0) + 3, ry(0) + 3, PAPER); text(bx(0) + 13, ry(0) + 3, n, PAPER)
        else: label(b, t, n, lk, fade(c, 0.9), la)
    # BEAT FILL begins half way through bar 10: an item need not sit on a bar
    y = ry(0); it = G.im.crop((bx(8), y, bx(8) + 60, y + AR - 1)); edge = G.im.crop((bx(12) - 2, y, bx(12), y + AR - 1))
    rect(bx(8), y, 800 - bx(8), AR - 1, PAPER); rect(bx(8), y, 1, AR - 1, GREY); rect(bx(12), y, 1, AR - 1, GREY)
    G.im.paste(it, (bx(9.5), y)); G.im.paste(edge, (bx(12) - 2, y)); label(9.5, 0, "BEAT FILL", 1, fade(K, 0.9))
    mark(bx(9.5), bx(12) - 1, y + AR - 2)
    # the LEVEL lane of SYNTH, with points put there by hand; the one under the pointer is in a white box
    c = S; text(OX + 16, ly + 5, "LEVEL", c)
    rect(OX, ly + ALH - 1, 800 - OX, 1, INK); mark(OX + 40, OX + 100, ly + ALH - 4)      # its lower edge is a handle: drag it for the lane's height
    pts = [(0, 0.75), (4, 0.75), (5, 0.35), (8, 0.35), (9.5, 0.9), (12.4, 0.9)]
    yv = lambda v: ly + ALH - 4 - round(v * (ALH - 6))
    for i in range(len(pts) - 1):
        (b0, v0), (b1, v1) = pts[i], pts[i + 1]
        for x in range(bx(b0), min(799, bx(b1)), 2):
            v = v0 + (v1 - v0) * (x - bx(b0)) / max(1, bx(b1) - bx(b0)); py = yv(v)
            dith(x, py, 2, ly + ALH - 3 - py, c); rect(x, py, 2, 2, c)
    for b, v in pts[1:5]:
        dx, dy = bx(b) - 2, yv(v) - 1; rect(dx + 2, dy, 1, 5, INK); rect(dx + 1, dy + 1, 3, 3, INK); rect(dx, dy + 2, 5, 1, INK)
    box(bx(5) - 5, yv(0.35) - 4, 11, 11, INK)
    return ly

def board_arrange():
    ly = scene()
    # the left edge of an item is a handle too (SUB 3's, under the pointer)
    y = ry(1); rect(bx(8), y + 1, 2, AR - 3, INK)
    save(os.path.join(OUT, "01-arrange.png"))

def board_writing():
    ly = scene()
    # the session is being written here, and the timeline is open to watch it: the playhead is red, what is being
    # written grows behind it, the corner says so
    p = bx(6.5)
    for t, la in ((0, 0), (1, 0), (2, 1)):
        y = ry(t, la); rect(p, y, 800 - p, AR - 1, PAPER); rect(p, y + AR - 1, 800 - p, 1, GREY); rect(bx(8), y, 1, AR - 1, GREY); rect(bx(12), y, 1, AR - 1, GREY)
        rect(p - 1, y + 1, 1, AR - 3, fade(PAL[t], 0.6))
    rect(p, ly, 800 - p, ALH - 1, PAPER)
    rect(GX + ADD - 3, SY, 7, 4, PAPER); rect(GX + ADD - 1, SY, 1, 4, OFF); rect(GX + ADD, SY, 1, 4, INK)      # (the playhead has left bar 1)
    rect(p, SY, 1, 222 + ALH - SY, REC); rect(p - 3, SY, 7, 4, REC)
    rect(OX, SY, 62, 12, PAPER); rect(OX + 3, SY + 4, 5, 5, REC); text(OX + 12, SY + 3, "WRITING", REC); mark(OX, OX + 60, SY + 12)
    fillr(232, 5, 22, 13, REC); rect(235, 9, 5, 5, PAPER); rect(242, 8, 9, 2, PAPER); rect(244, 11, 7, 2, PAPER); rect(242, 14, 5, 2, PAPER)
    save(os.path.join(OUT, "02-arrange-writing.png"))

def drop(x, y, w, label, c=INK):
    rect(x, y, w, 13, PAPER); box(x, y, w, 13, c); text(x + 4, y + 3, label, c)
    rect(x + w - 10, y + 5, 5, 1, c); rect(x + w - 9, y + 6, 3, 1, c); rect(x + w - 8, y + 7, 1, 1, c)
def board_lower():
    """SUB 2 chosen on the timeline, its notes open below: one of the lanes under the notes is the timeline's LEVEL"""
    ly = scene(); S = PAL[1]
    low = Image.open(os.path.join(HERE, "base-clip.png")).convert("RGB").crop((OX, 222, 800, 450)); G.im.paste(low, (OX, 222 + ALH))
    x, y = bx(4), ry(1); box(x, y + 1, 4 * BW - 1, AR - 3, S); box(x + 1, y + 2, 4 * BW - 3, AR - 5, S)      # the chosen item
    D = ALH                                               # (everything below the timeline stands this much lower)
    rect(690, 224 + D, 108, 10, S); text(694, 226 + D, "SUB 2 ON BARS 5-8", PAPER)
    rect(247, 240 + D, 80, 11, S); text(251, 242 + D, "SUB 2 SYNTH", PAPER)      # the corner says what is open
    # the third lane: the timeline's LEVEL over the item's bars, with the same points, large enough to work on
    y0, y1, x0, x1 = 393 + D, 436 + D, 362, 778
    rect(332, y0, 800 - 332 - 4, y1 - y0, PAPER); rect(332, y0, 800 - 336, 1, OFF)
    rect(245, y0, 86, y1 - y0 + 4, PAPER); drop(247, y0 + 4, 82, "TL LEVEL", S); text(247, y0 + 22, "THE TIMELINE'S", DIM); text(247, y0 + 31, "BARS 5 TO 8", DIM)
    for k in range(5):
        xx = x0 + round(k * (x1 - x0) / 4); rect(xx, y0 + 1, 1, y1 - y0 - 1, OFF)
        if k < 4: text(xx + 3, y0 + 3, str(5 + k), DIM)
    pts = [(0, 0.75), (1, 0.35), (4, 0.35)]; h = y1 - y0 - 6
    yv = lambda v: y1 - 3 - round(v * h)
    for i in range(len(pts) - 1):
        (b0, v0), (b1, v1) = pts[i], pts[i + 1]; a, b = x0 + round(b0 * 104), x0 + round(b1 * 104)
        for xx in range(a, b, 2):
            v = v0 + (v1 - v0) * (xx - a) / max(1, b - a); py = yv(v); dith(xx, py, 2, y1 - 2 - py, S); rect(xx, py, 2, 2, S)
    for b, v in pts[:2]:
        dx, dy = x0 + round(b * 104) - 2, yv(v) - 1; rect(dx + 2, dy, 1, 5, INK); rect(dx + 1, dy + 1, 3, 3, INK); rect(dx, dy + 2, 5, 1, INK)
    vmark(241, y0, y1)
    save(os.path.join(OUT, "04-lane-in-lower-view.png"))

def board_lists():
    new(800, 150); G.FACE = SANS; rect(0, 0, 800, 150, PAPER)
    cols = [(8, 150, "SUB 2, BARS 5 TO 8", ["ITS NOTES", "COPY", "DUPLICATE", "SPLIT HERE", "MAKE IT ITS OWN", "DELETE"], "AN ITEM'S RIGHT-CLICK"),
            (170, 120, "SYNTH, BAR 13", ["PASTE HERE"], "AN EMPTY PLACE'S"),
            (302, 110, "LANES OF SYNTH", ["*LEVEL", "PAN", "SEND A", "SEND B", "MUTE"], "THE ARROW'S RIGHT-CLICK"),
            (424, 150, "LEVEL OF SYNTH", ["DELETE THE POINT", "CLEAR THE LANE", "CLEAR ALL ITS LANES"], "A POINT'S RIGHT-CLICK"),
            (586, 100, "GRID", ["BAR", "HALF BAR", "*BEAT", "1/8", "1/16"], "GRID"),
            (696, 100, "LANE", ["VELOCITY", "CHANCE", "CONDITION", "...", "*TL LEVEL", "TL PAN", "TL SEND A", "TL SEND B", "TL MUTE"], "A LOWER LANE'S LIST")]
    for x, w, t, rows, cap in cols:
        text(x, 6, cap, LIME); menu(x, 18, w, t, rows)
    save(os.path.join(OUT, "03-lists.png"))

board_arrange(); board_writing(); board_lists(); board_lower()
