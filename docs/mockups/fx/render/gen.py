# The 33 audio effects before and after the review of them (docs/reviews/AUDIO-FX-REVIEW.md). Run: python3 gen.py
# "Before" is the device as the page draws it today (site/img/dev/effect-*.png, a dot a pixel). "After" is that same
# picture with what the review asks for drawn into it with the page's own shapes (../../devices/render/fd.py).
# A lime bar under a device marks what is new or changed in it. Writes ../<name>-before.png and ../<name>-after.png.
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "devices", "render"))
from fd import *
from PIL import Image
SRC = os.path.join(HERE, "..", "..", "..", "..", "site", "img", "dev")
OUT = os.path.join(HERE, "..")
LIME, YEL = "#a8d24b", "#f2d22e"
ROWS, FULL = 159, 166
S = {}                                                  # what start() found: the picture's width, where the header's tools begin

def src(name): return Image.open(os.path.join(SRC, "effect-" + name + ".png")).convert("RGB")
def start(name, extra=0):
    """the device as it is, made `extra` dots wider at its right edge: the header's tools move with the edge"""
    im = src(name); w = im.width; px = im.load(); P = rgb(PANEL)
    plain = [x for x in range(18, w - 6) if all(px[x, y] == P for y in range(4, 14))]
    runs = []
    for x in plain:
        if runs and x - runs[-1][1] == 1: runs[-1][1] = x
        else: runs.append([x, x])
    run = max(runs, key=lambda r: r[1] - r[0])
    out = Image.new("RGB", (w + extra, FULL), PAPER)
    for y0, y1, cut in ((0, 15, run[1]), (15, ROWS, w - 6)):
        out.paste(im.crop((0, y0, cut, y1)), (0, y0))
        if extra: out.paste(im.crop((cut, y0, cut + 1, y1)).resize((extra, y1 - y0)), (cut, y0))
        out.paste(im.crop((cut, y0, w, y1)), (cut + extra, y0))
    G.im = out; G.W, G.H = out.size; G.FG = TOP; G.FACE = SILKF
    S.update(w=w, W=w + extra, tools=run[1] + extra)
    return out
def done(name):
    save(os.path.join(OUT, name + "-after.png"))
    b = Image.new("RGB", (src(name).width, FULL), PAPER); b.paste(src(name).crop((0, 0, b.width, ROWS)), (0, 0))
    b.resize((b.width * 2, FULL * 2), Image.NEAREST).save(os.path.join(OUT, name + "-before.png"))
def mark(x0, x1): rect(x0, 161, x1 - x0, 2, LIME)
def clear(x, y, w, h, c=PANEL): rect(x, y, w, h, c)
def shift(x0, x1, dx, y0=90, y1=136):
    x1 = min(x1, S["w"] - 6)                              # (never the old rim with it)
    reg = G.im.crop((x0, y0, x1, y1)); rect(x0, y0, x1 - x0, y1 - y0, PANEL); G.im.paste(reg, (x0 + dx, y0))
def cell(cx, label, v, val, y=96, cw=34, n=13, new=True):
    x0, x1 = max(5, cx - cw // 2), min(S["W"] - 5, cx - cw // 2 + cw)
    clear(x0, y - 1, x1 - x0, n + 23); kc(cx - cw // 2, y - 1, label, v, val, cw, n)       # (the face draws a dot under where it is put)
    if new: mark(cx - cw // 2 + 2, cx + cw // 2 - 2)
def drop(x, y, w, label, c=TOP):
    fillr(x, y, w, 10, OFF); text(x + 3, y + 2, label, c)
    rect(x + w - 8, y + 4, 5, 1, c); rect(x + w - 7, y + 5, 3, 1, c); rect(x + w - 6, y + 6, 1, 1, c)
def btn(x, y, w, label, on=False, c=YEL, new=True):
    button(x, y, w, 11, label, on, c)
    if new: mark(x, x + w)
def retired(name, why):
    im = src(name); w = im.width; out = Image.new("RGB", (w, FULL), PAPER)
    out.paste(Image.blend(im.crop((0, 0, w, ROWS)), Image.new("RGB", (w, ROWS), PAPER), 0.72), (0, 0))
    G.im = out; G.W, G.H = out.size; G.FACE = SILKF
    bw = min(w - 12, max(tw("RETIRED"), max(tw(l) for l in why)) + 12); bx = (w - bw) // 2; bh = 22 + 9 * len(why)
    fillr(bx, 44, bw, bh, PAPER); box(bx, 44, bw, bh, REC); ctext(bx, 50, bw, "RETIRED", REC)
    for i, l in enumerate(why): ctext(bx, 62 + 9 * i, bw, l, INK)
    done(name)
def wave(x0, x1, f, c):
    prev = None
    for x in range(x0, x1):
        y = round(f(x))
        if prev is not None: line(x - 1, prev, x, y, c)
        prev = y

# ---------------------------------------------------------------- delays
def delay():
    start("delay"); mark(9, 43)                                   # TIME: the list goes on to two bars
    done("delay")
def echo():
    start("echo")
    well(8, 20, 148, 62); rect(9, 50, 146, 1, GREY); text(148, 23, "L", DIM); text(148, 54, "R", DIM)
    rect(10, 22, 3, 27, INK); rect(10, 52, 3, 27, INK)             # the sound, in the middle: both sides
    for k, (x, hgt) in enumerate(((43, 16), (76, 10), (109, 6), (142, 3))):
        yb = 49 if k % 2 == 0 else 80
        rect(x, yb - hgt, 3, hgt, fade(YEL, 0.75 - 0.12 * k))     # PING: left, right, left, right
    clear(123, 103, 44, 9); text(127, 104, "PING", YEL); mark(125, 150)
    btn(164, 24, 40, "FREEZE")
    bw = tw("PRESETS") + 8; hbtn(S["tools"] - bw - 2, 5, bw, "PRESETS"); mark(S["tools"] - bw - 2, S["tools"] - 2)
    done("echo")
def tape():
    start("tape-echo")
    band(63, 106, 13, 0.74, 1.0, REC); mark(54, 84)               # FEEDBACK: where the echoes begin to feed themselves
    text(164, 21, "LOOP", DIM); well(164, 31, 62, 9); rect(166, 33, 34, 5, YEL); rect(210, 31, 1, 9, REC); text(213, 21, "X1", REC)
    mark(164, 226)
    done("tape-echo")
# ---------------------------------------------------------------- reverbs
def reverb():
    start("reverb", 68); shift(160, 194, 68)
    cell(177, "LOCUT", 0.2, "120 HZ"); cell(211, "MOD", 0.15, "15 %")
    seed = 7
    for i in range(150):                                          # a denser tail: more of it, sooner
        seed = (seed * 1103515245 + 12345) & 0x7fffffff; t = (seed >> 8) % 1000 / 1000
        seed = (seed * 1103515245 + 12345) & 0x7fffffff; u = (seed >> 8) % 1000 / 1000
        x = 12 + int(t * t * 190); y = 22 + int(u * 58)
        rect(x, y, 1, 1, fade(INK, 0.75 - 0.6 * t * t))
    mark(9, 43); mark(60, 150)
    done("reverb")
def catverb():
    start("cat-verb", 23); shift(74, 108, 68)
    clear(6, 95, 34, 7); ctext(6, 95, 34, "DECAY", DIM); mark(8, 38)
    cell(91, "PRE", 0.1, "10 MS"); cell(125, "LOCUT", 0.2, "120 HZ")
    done("cat-verb")
def blackhole():
    start("blackhole", 34); shift(210, 244, 34)
    cell(227, "CROSS", 0.3, "30 %"); mark(42, 72)                 # GRAVITY: a short end
    done("blackhole")
# ---------------------------------------------------------------- dynamics
def comp():
    start("comp", 100); clear(5, 90, S["W"] - 11, 46)
    for i, (l, v, s, nw) in enumerate((("THR", 0.55, "-19.2", 0), ("RATIO", 0.3, "4 X", 0), ("ATK", 0.25, "4 MS", 1), ("REL", 0.45, "96 MS", 0),
                                       ("KNEE", 0.3, "6 DB", 1), ("GAIN", 0.4, "+3.6", 0), ("MIX", 1.0, "100 %", 1))):
        cell(22 + 32 * i, l, v, s, y=92, cw=32, new=nw)
    text(128, 22, "KEY", DIM); drop(128, 31, 76, "THIS TRACK"); mark(128, 204)
    btn(128, 46, 36, "LOOK", False, TOP)
    done("comp")
def duck():
    start("duck", 70)
    text(178, 22, "KEY", DIM); drop(178, 31, 68, "T1 KIT"); mark(178, 246)
    btn(178, 46, 32, "HEAR", False, TOP)
    for x in (34, 107): rect(x, 75, 3, 6, INK)                   # the key's hits, under the dips they make
    mark(30, 112)
    done("duck")
def limit():
    start("limit"); done("limit")
def gate():
    start("gate", 76)
    well(8, 20, 150, 62); on = (1, 1, 0, 1, 1, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 1)
    for k in range(16):
        x = 11 + k * 9
        if on[k]: rect(x, 24, 5, 53, YEL); rect(x + 5, 30, 1, 47, fade(YEL, 0.5))
        else: rect(x, 71, 5, 6, OFF)
        if k % 4 == 0: rect(x, 79, 1, 2, INK)
    rect(10, 77, 146, 1, GREY); mark(9, 157)
    cell(177, "SWING", 0.5, "50 %", cw=38); cell(215, "SHIFT", 0.5, "0", cw=38)
    done("gate")
# ---------------------------------------------------------------- dirt
def drive():
    start("drive", 42)
    fillr(116, 20, 36, 35, OFF); fillr(116, 20, 36, 11, YEL); rect(116, 26, 36, 5, YEL)      # a pick-one row is one bar
    for i, l in enumerate(("SOFT", "HARD", "FOLD")):
        if i: rect(116, 19 + 12 * i, 36, 1, PANEL)
        ctext(116, 22 + 12 * i, 36, l, PAPER if i == 0 else YEL)
    mark(116, 152)
    btn(111, 102, 36, "AUTO", True, TOP); button(111, 115, 36, 11, "2X", False, TOP)
    done("drive")
def crush():
    start("crush"); done("crush")
def lofi():
    start("lofi", 102)
    cell(297, "TONE", 0.8, "9.0K", y=92); cell(331, "LEVEL", 0.5, "+0 DB", y=92); cell(365, "MIX", 1.0, "100 %", y=92)
    done("lofi")
def destroy():
    start("destroy"); btn(244, 78, 34, "AUTO", True, TOP); done("destroy")
def cassette():
    start("cassette"); btn(164, 24, 62, "HISS GATE", True); mark(142, 177)      # DROP: all the way to silence
    done("cassette")
# ---------------------------------------------------------------- tone
def filt():
    start("filter", 46); clear(5, 85, S["W"] - 11, 15)
    x = brow(7, 87, ("LOW", "BAND", "HIGH", "NOTCH"), 0, YEL, h=11); mark(x - tw("NOTCH") - 9, x - 1)
    x2 = brow(x + 4, 87, ("12", "24"), 1, TOP, h=11); mark(x + 4, x2 - 1)
    cell(131, "DRIVE", 0.2, "20 %", y=106, cw=44, n=19)
    done("filter")
def eq():
    start("eq"); done("eq")
def eq8():
    start("eq-8"); mark(8, 68); done("eq-8")                      # BAND 1's kinds: LOW CUT 24 between 12 and 48
def djeq():
    start("dj-eq"); done("dj-eq")
# ---------------------------------------------------------------- movement
def chorus():
    start("chorus", 124); W = S["W"]; clear(5, 16, W - 11, 120)
    for k, c in enumerate((fade(TOP, 0.6), fade(YEL, 0.55), YEL)):
        wave(8, W - 9, lambda x, k=k: 50 + (20 - 3 * k) * math.sin((x - 8) / 19.0 + (2 - k) * 2.1), c)
    rect(8, 50, W - 17, 1, GREY)
    for i, (l, v, s, nw) in enumerate((("RATE", 0.3, "0.21 HZ", 0), ("DEPTH", 0.5, "50 %", 0), ("VOICE", 0.5, "2", 1), ("FDBK", 0.0, "0 %", 1),
                                       ("TONE", 0.8, "8.0K", 1), ("WIDTH", 0.5, "50 %", 1), ("MIX", 0.5, "50 %", 0))):
        cell(25 + 34 * i, l, v, s, new=nw)
    done("chorus")
def flanger():
    start("flanger", 68); shift(142, 176, 68)
    cell(159, "CNTR", 0.3, "2.0 MS"); cell(193, "SPREAD", 0.25, "90"); btn(164, 24, 34, "SYNC", False)
    wave(10, 154, lambda x: 79 - 56 * abs(math.sin(math.pi * (x - 30 + 13.5) / 54)), fade(INK, 0.55)); mark(9, 157)
    done("flanger")
def phaser():
    start("phaser", 34); shift(188, 222, 34); clear(108, 94, 46, 40)
    ctext(108, 95, 46, "STAGES", DIM); brow(110, 106, ("2", "4", "6", "8"), 1, YEL, w=10, h=11); mark(110, 153)
    cell(205, "SPREAD", 0.25, "90"); cell(239, "MIX", 1.0, "100 %")
    for x0 in (62, 86):                                           # the right side's notches, a little apart
        line(x0, 23, x0 + 5, 76, fade(INK, 0.5)); line(x0 + 5, 76, x0 + 10, 23, fade(INK, 0.5))
    done("phaser")
def motion():
    start("motion", 34); shift(194, 232, 34); shift(156, 192, 34, 94, 116)
    cell(171, "SPREAD", 0.0, "0")
    btn(44, 116, 26, "FREE", False, YEL)
    for k in range(5): rect(9 + round(k * 36.25), 76, 1, 5, INK)  # the beats: the cycle begins where a bar does
    mark(9, 157)
    done("motion")
def rings():
    start("rings"); btn(164, 24, 34, "KEYS", False); mark(54, 84); done("rings")     # FREQ: out to 8 kHz
# ---------------------------------------------------------------- tools
def utility():
    im = start("utility"); bg = "#%02x%02x%02x" % im.getpixel((175, 60))
    clear(165, 36, 46, 7, bg); ctext(167, 37, 38, "PAN", DIM); mark(167, 205)
    clear(118, 106, 94, 42, bg); G.FG = TOP
    kc(123, 107, "DELAY", 0.0, "0.0 MS", 34); mark(123, 157)
    brow(167, 122, ("BAL", "PAN"), 1, TOP, w=21, h=11)
    done("utility")
def width():
    start("width"); num(188, 112, "PEAK", "+3.5", YEL); mark(186, 216); done("width")
def scope():
    start("scope"); btn(11, 128, 40, "1 SHOT", False, TOP); done("scope")
def spectrum():
    start("spectrum")
    text(84, 131, "COMPARE", DIM); drop(84, 140, 50, "PRE"); mark(84, 134)
    for c, lift, seed in ((DEV, 0, 3), (TOP, 9, 5)):
        def f(x, lift=lift, seed=seed):
            t = (x - 144) / 254.0
            return 60 + 62 * t * t - lift * math.exp(-((t - 0.55) ** 2) * 30) + 5 * math.sin(x * 0.9 + seed) * (0.4 + t) + 3 * math.sin(x * 0.23 + seed)
        wave(144, 398, f, c)
    text(150, 27, "PRE", DEV); text(172, 27, "POST", TOP); mark(142, 400)
    done("spectrum")

for f in (delay, echo, tape, reverb, catverb, blackhole, comp, duck, limit, gate, drive, crush, lofi, destroy, cassette, filt, eq, eq8, djeq,
          chorus, flanger, phaser, motion, rings, utility, width, scope, spectrum): f()
retired("cat-delay", ["NOW A PRESET", "OF ECHO"])
retired("cat-comp", ["ATTACK AND MIX", "MOVE TO COMP"])
retired("cat-lofi", ["LOFI DOES ALL", "OF IT, BETTER"])
retired("cat-chor", ["ONE CHORUS NOW:", "TONE AND WIDTH", "MOVE THERE"])
retired("tremolo", ["MOTION", "DOES IT", "IN TIME"])
print("done")
