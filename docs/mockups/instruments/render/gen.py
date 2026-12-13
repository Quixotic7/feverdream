# FM, PLUCK, SUB and DRUM after the review of the instruments (docs/reviews/INSTRUMENTS-REVIEW.md,
# docs/reviews/DECISIONS.md). Run: python3 gen.py. "Before" is the device as the page draws it today
# (site/img/dev/instrument-*.png, a dot a pixel); "after" is that picture with what is to be built drawn into it with
# the page's own shapes (../../devices/render/fd.py). DRUM has no picture on the site: both of its are drawn here
# from drawDrum() in web/js/main.js. A lime bar marks what is new; it is mark-up and is not built.
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "devices", "render"))
from fd import *
from PIL import Image
SRC = os.path.join(HERE, "..", "..", "..", "..", "site", "img", "dev"); OUT = os.path.join(HERE, "..")
LIME, YEL, CY, GRN = "#a8d24b", "#f2d22e", "#2cc6d2", "#4bd26b"

def src(name): return Image.open(os.path.join(SRC, "instrument-" + name + ".png")).convert("RGB")
def use(im): G.im = im; G.W, G.H = im.size; G.FG = INK; G.FACE = SILKF
def before(name, im=None):
    b = im or src(name); b.resize((b.width * 2, b.height * 2), Image.NEAREST).save(os.path.join(OUT, name + "-before.png"))
def after(name): save(os.path.join(OUT, name + "-after.png"))
def mark(x0, x1, y): rect(x0, y, x1 - x0, 2, LIME)
def insert(im, bands):
    """the picture made wider: in each band of rows, the column at x is drawn `extra` times more"""
    add = sum(e for _, e in bands[0][2]); out = Image.new("RGB", (im.width + add, im.height), PAPER)
    for y0, y1, cuts in bands:
        sx = dx = 0
        for x, e in cuts:
            out.paste(im.crop((sx, y0, x, y1)), (dx, y0)); dx += x - sx
            out.paste(im.crop((x, y0, x + 1, y1)).resize((e, y1 - y0)), (dx, y0)); dx += e; sx = x
        out.paste(im.crop((sx, y0, im.width, y1)), (dx, y0))
    return out

def fm():
    im = src("fm"); before("fm"); w = im.width
    out = Image.blend(im, Image.new("RGB", im.size, PAPER), 0.72); use(out)
    why = ["FOLDED INTO FM TONE", "AN OLD PROJECT'S FM OPENS", "AS FM TONE, THE SAME SOUND"]
    bw = max(tw(l) for l in why) + 14; bx = (w - bw) // 2; bh = 22 + 9 * len(why)
    fillr(bx, 48, bw, bh, PAPER); box(bx, 48, bw, bh, REC); ctext(bx, 54, bw, "RETIRED", REC)
    for i, l in enumerate(why): ctext(bx, 66 + 9 * i, bw, l, INK)
    after("fm")

def pluck():
    im = src("pluck"); before("pluck")
    use(insert(im, [(0, 15, [(166, 92)]), (15, 98, [(100, 92)]), (98, 140, [(99, 46), (236, 46)]), (140, 162, [(100, 92)])]))
    kc(99, 99, "WIDTH", 0.5, "50 %", 46, 13, CY); mark(104, 140, 138)
    kc(282, 99, "V>TONE", 0.5, "50 %", 46, 13, CY); mark(287, 323, 138)
    after("pluck")

def sub():
    im = src("sub"); before("sub"); use(im.copy())
    kc(158, 112, "SPREAD", 0.4, "40 %", 38, 13, CY); mark(160, 194, 150)
    band(217, 110, 13, 0.9, 1.0, REC); mark(206, 240, 137)                    # RESO: its last tenth rings by itself
    button(595, 134, 62, 11, "EACH KEY", True, GRN); mark(595, 657, 147)
    after("sub")

def drum(new_):
    def body(x, y, w):
        section(x, y, 170, "SHAPE", DEV, 92)
        py, h, hh = y + 12, 76, 54
        curve(x, py + h - hh, 170, hh, lambda u: math.exp(-u / 0.33) * 0.8, DEV)
        curve(x, py + h - hh, 170, hh, lambda u: math.exp(-u / 0.12) * 0.45, PAL[0])
        f = (lambda u: 1 - 0.75 * math.exp(-u / 0.1)) if new_ else (lambda u: 0.25 + 0.75 * math.exp(-u / 0.1))
        curve(x, py, 170, 20, f, YEL, fill=False)
        if new_: rect(x, py + h - 40, 2, 40, INK); mark(x, x + 12, py + h + 3)         # the click: a thin bar at the hit's start
        rect(x, py + h, 170, 1, fade(DEV, 0.5))
        rx = x + 178
        text(rx, y, "PITCH", DEV); box(rx, y + 12, 76, 24, DEV); ctext(rx, y + 20, 76, "C1", INK)
        text(rx, y + 44, "WAVE", DEV); brow(rx, y + 54, ["SIN", "TRI", "SQR", "MTL"], 0, DEV, w=18)
        if new_:
            text(rx, y + 70, "SWEEP", DEV)
            fillr(rx, y + 80, 76, 10, OFF); fillr(rx + 38, y + 80, 38, 10, DEV); rect(rx + 38, y + 80, 2, 10, DEV)
            ctext(rx, y + 82, 38, "DOWN", DEV); ctext(rx + 38, y + 82, 38, "UP", PAPER); mark(rx, rx + 76, y + 92)
        ks = [("N TONE", 0.5, "50 %"), ("DRIVE", 0.1, "10 %"), ("PAN", 0.5, "C")] + ([("CLICK", 0.4, "40 %")] if new_ else [])
        for i, (l, v, t) in enumerate(ks): kc(x + i * 44, y + 100, l, v, t, 40, 13, DEV)
        if new_: mark(x + 134, x + 170, y + 138)
    new(276, 162); G.FACE = SILKF
    device(3, 2, 270, "PAD 1 > DRUM", body, acc=DEV, me=True, ic="fx", tools=("LOAD",), pw=False)
    if new_: after("drum")
    else: before("drum", G.im)

fm(); pluck(); sub(); drum(False); drum(True)
ns = ["fm", "pluck", "sub", "drum"]; ims = [(Image.open(os.path.join(OUT, n + "-before.png")), Image.open(os.path.join(OUT, n + "-after.png"))) for n in ns]
W = max(a.width + b.width + 24 for a, b in ims); H = sum(max(a.height, b.height) + 16 for a, b in ims)
sheet = Image.new("RGB", (W, H), rgb(PAPER)); y = 0
for a, b in ims: sheet.paste(a, (0, y)); sheet.paste(b, (a.width + 24, y)); y += max(a.height, b.height) + 16
sheet.save(os.path.join(OUT, "00-all-before-and-after.png")); print(sheet.size)
