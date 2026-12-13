# The UI pass over the "after" panels (asked for on the canvas: "there's so much empty space"). Run after gen.py: python3 fill.py
# One rule for every effect that left room under its knobs or beside its picture: the picture spans the device and is
# half as tall again (92 dots for 62), and everything that is not the picture sits in one row along the bottom edge:
# knobs, lists, buttons, choice bars. Nothing floats beside the picture. A lime bar under a cell marks a control that is
# new or changed. Drawn from nothing with the page's own shapes (../../devices/render/fd.py); only the header's tools
# are lifted from the page's own picture of the device. FILTER, EQ 8, UTILITY, WIDTH, SCOPE and SPECTRUM already fill
# their height and stay as gen.py draws them, as do the five retired devices. Writes ../<name>-after.png for 22
# devices and ../new-<name>.png for the four effects the reviewer asked for.
import os, sys, math
HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "..", "devices", "render"))
from fd import *
from PIL import Image
SRC = os.path.join(HERE, "..", "..", "..", "..", "site", "img", "dev")
OUT = os.path.join(HERE, "..")
LIME, YEL = "#a8d24b", "#f2d22e"
KY, WY, WH, CW = 119, 20, 92, 36                         # the control row's top, the picture's top and height, a knob's cell

# ---------------------------------------------------------------- the frame
def tools_of(name):
    """the header's right-hand end (swap, level, power) as the page draws it for this device"""
    im = Image.open(os.path.join(SRC, "effect-" + name + ".png")).convert("RGB"); w = im.width; px = im.load(); P = rgb(PANEL)
    plain = [x for x in range(18, w - 6) if all(px[x, y] == P for y in range(4, 14))]
    runs = []
    for x in plain:
        if runs and x - runs[-1][1] == 1: runs[-1][1] = x
        else: runs.append([x, x])
    run = max(runs, key=lambda r: r[1] - r[0])
    return im.crop((run[1] + 1, 0, w, 16))
def frame(pw, title, donor, tools=()):
    new(pw + 6, 166); G.FACE = SILKF
    panel(3, 3, pw, DEVH, GREY)
    fillr(6, 5, 10, 9, OFF); rect(8, 9, 6, 1, INK); icon(20, 6, "fx", TOP); text(31, 6, title, INK)
    t = tools_of(donor); G.im.paste(t, (pw + 6 - t.width, 0))
    xr = pw + 6 - t.width - 2
    for l in tools: bw = tw(l) + 8; xr -= bw; hbtn(xr, 5, bw, l); rect(xr + 1, 15, bw - 2, 1, LIME); xr -= 2
    G.FG = TOP
# ---------------------------------------------------------------- the control row's cells
def K(label, v, val, new=0, bd=None, w=None): return dict(t="k", label=label, v=v, val=val, new=new, bd=bd, w=w or CW)
def L(label, val, new=0, btn=None): return dict(t="l", label=label, val=val, new=new, btn=btn, w=max(34, max(tw(label), tw(val), tw(btn) + 6 if btn else 0) + 10))
def B(txt, on=False, c=YEL, new=1, label=None): return dict(t="b", txt=txt, on=on, c=c, new=new, label=label, w=max(tw(txt) + 8, tw(label) if label else 0) + 6)
def B2(a, b, new=1): return dict(t="b2", a=a, b=b, new=new, w=max(tw(a[0]), tw(b[0])) + 14)
def VBAR(labels, sel, new=1): return dict(t="vbar", labels=labels, sel=sel, new=new, w=max(tw(l) for l in labels) + 16)
def BAR(label, labels, sel, new=1, bw=None): return dict(t="bar", label=label, labels=labels, sel=sel, new=new, bw=bw, w=sum(bw or tw(l) + 8 for l in labels) + len(labels) - 1 + 8)
def HOLD(): return dict(t="hold", new=0, w=64)
def cell(x, s):
    w, t = s["w"], s["t"]; G.FG = TOP
    if t == "k":
        kc(x, KY, s["label"], s["v"], s["val"], w)
        if s["bd"]: band(x + ((w - 13) >> 1), KY + 10, 13, s["bd"][0], s["bd"][1], s["bd"][2])
    elif t == "l":
        text(x + 4, KY, s["label"], DIM); text(x + 4, KY + 10, s["val"], YEL)
        if s["btn"]: button(x + 3, KY + 20, w - 7, 11, s["btn"], False, YEL)
    elif t == "b":
        if s["label"]: ctext(x, KY, w, s["label"], DIM)
        button(x + 3, KY + 10, w - 6, 13, s["txt"], s["on"], s["c"])
    elif t == "b2":
        for i, (txt, on, c) in enumerate((s["a"], s["b"])): button(x + 3, KY + 4 + 13 * i, w - 6, 11, txt, on, c)
    elif t == "vbar":                                    # a pick-one row is one bar, here stood on end
        bx, bw, n = x + 4, w - 8, len(s["labels"]); top = KY - 1
        fillr(bx, top, bw, 12 * n - 1, OFF)
        for i, l in enumerate(s["labels"]):
            on = i == s["sel"]; y0 = top + 12 * i
            if on:
                fillr(bx, y0, bw, 11, YEL)
                if i > 0: rect(bx, y0, bw, 5, YEL)
                if i < n - 1: rect(bx, y0 + 6, bw, 5, YEL)
            if i: rect(bx, y0 - 1, bw, 1, PANEL)
            ctext(bx, y0 + 2, bw, l, PAPER if on else YEL)
    elif t == "bar":
        ctext(x, KY, w, s["label"], DIM); brow(x + 4, KY + 11, s["labels"], s["sel"], YEL, w=s["bw"], h=11)
    elif t == "hold":
        button(x + 4, KY - 1, 56, 21, "HOLD", True, YEL); button(x + 4, KY + 22, 56, 11, "LATCH", False, TOP)
    if s["new"]: rect(x + 2, 161, w - 4, 2, LIME)
def build(name, title, specs, pic, out=None, donor=None, tools=(), meter=False, raw=False, side=None):
    pw = 6 + sum(s["w"] for s in specs); frame(pw, title, donor or name, tools)
    ww = pw - 10 - (12 if meter else 0) - (side[0] + 12 if side else 0)
    if raw: pic(8, WY, ww, WH)
    else: well(8, WY, ww, WH); pic(10, WY + 2, ww - 4, WH - 4)
    if side:                                             # a column of settings beside the picture, behind a rule
        sx = 8 + ww + 6; rect(sx, WY + 2, 1, WH - 4, GREY); side[1](sx + 6, WY, side[0], WH)
    if meter:
        mx = 8 + ww + 3; fillr(mx, WY, 9, WH, WELL)
        for i in range(21): rect(mx + 2, WY + 4 + 4 * i, 5, 3, OFF)
    x = 6
    for s in specs: cell(x, s); x += s["w"]
    save(os.path.join(OUT, (out or name + "-after") + ".png")); print(name, pw + 6)
# ---------------------------------------------------------------- shapes for the pictures
def rnd(seed):
    s = [seed]
    def f():
        s[0] = (s[0] * 1103515245 + 12345) & 0x7fffffff; return ((s[0] >> 8) % 10000) / 10000
    return f
def wave(x0, x1, f, c):
    prev = None
    for x in range(x0, x1):
        y = round(f(x))
        if prev is not None: line(x - 1, prev, x, y, c)
        prev = y
def dots(x0, x1, y, c, step=2):
    for px in range(x0, x1, step): rect(px, y, 1, 1, c)
def reel(cx, cy, r):
    for a in range(0, 360, 12): rect(round(cx + r * math.cos(math.radians(a))), round(cy + r * math.sin(math.radians(a))), 1, 1, YEL)
    for a in (90, 210, 330): line(cx, cy, round(cx + (r - 4) * math.cos(math.radians(a))), round(cy - (r - 4) * math.sin(math.radians(a))), INK)
    rect(cx - 1, cy - 1, 3, 3, INK)
# ---------------------------------------------------------------- the pictures: each fills x, y, w, h
def p_delay(x, y, w, h):
    mid = y + h // 2; rect(x - 1, mid, w + 2, 1, GREY)
    for k in range(9):
        a = max(1, round((h // 2 - 2) * 0.6 ** k)); bx = x + 1 + k * (w - 6) // 9
        rect(bx, mid - a if k % 2 == 0 else mid + 1, 4, a, TOP)
def p_echo(x, y, w, h):
    lh = (h - 1) // 2; b1 = y + lh; b2 = y + h; rect(x - 1, b1, w + 2, 1, GREY)
    text(x + w - 6, y, "L", DIM); text(x + w - 6, b1 + 2, "R", DIM)
    rect(x + 1, y + 2, 3, lh - 3, INK); rect(x + 1, b1 + 3, 3, lh - 3, INK)         # the sound, in the middle: both sides
    for k in range(7):                                                              # PING: left, right, left, right
        hh = max(2, round((lh - 6) * 0.66 ** (k + 0.5))); bx = x + 1 + (k + 1) * (w - 14) // 8
        rect(bx, (b1 if k % 2 == 0 else b2) - hh, 3, hh, fade(YEL, 0.9 - 0.09 * k))
def p_tape(x, y, w, h):
    r = 12; c1, c2 = x + r + 2, x + w - r - 3; reel(c1, y + r + 2, r); reel(c2, y + r + 2, r)
    dots(c1, c2, y + 2 * r + 5, YEL, 3)
    lx = x + w // 2 - 44                                                            # the loop's gain against one
    text(lx, y + 5, "LOOP", DIM); well(lx + 26, y + 4, 46, 9); rect(lx + 28, y + 6, 26, 5, YEL); rect(lx + 61, y + 4, 1, 9, REC); text(lx + 76, y + 5, "X1", REC)
    base = y + h; rect(x + 1, base - 36, 3, 36, INK)
    for k in range(6):
        hh = max(2, round(30 * 0.62 ** k)); rect(x + 1 + (k + 1) * (w - 10) // 7, base - hh, 3, hh, fade(YEL, 0.85 - 0.1 * k))
def disc(cx, cy, r, c):
    for dy in range(-r, r + 1): hw = int(math.sqrt((r + 0.5) ** 2 - dy * dy)); rect(cx - hw, cy + dy, 2 * hw + 1, 1, c)
SKY, STEEL = "#22b4f0", "#7aa5d8"                        # the blues of the mock-up the user sent for TAPE ECHO
def spool(cx, cy, r):
    disc(cx, cy, r, INK)
    for a in (90, 210, 330):                             # three tapered windows: one on top, turned a third of the way round twice
        ux, uy = math.cos(math.radians(a)), -math.sin(math.radians(a))
        for dy in range(-r, r + 1):
            for dx in range(-r, r + 1):
                u = dx * ux + dy * uy; v = abs(dx * uy - dy * ux)
                if 6.5 <= u <= 16.5 and v <= 1.8 + (16.5 - u) * 0.3: rect(cx + dx, cy + dy, 1, 1, WELL)
    disc(cx, cy, 4, WELL); disc(cx, cy, 3, STEEL); disc(cx, cy, 2, WELL); rect(cx, cy, 1, 1, STEEL)      # a round post
def p_deck(x, y, w, h):
    """TAPE ECHO, matched to the mock-up the user sent: full spools on a tray with the heads between, over the echoes"""
    dh, r = h - 32, 20; c1, c2, cy, mid = x + 33, x + w - 34, y + 23, x + w // 2
    box(x - 2, y - 2, w + 4, h + 4, STEEL)
    for sx, sy in ((x + 5, y + 4), (x + w - 9, y + 4), (x + 5, y + dh - 10), (x + w - 9, y + dh - 10)): box(sx, sy, 4, 4, STEEL)
    t0, t1 = c1 + 13, c2 - 13                                                       # the tape, slack between the spools
    for o in (0, 1): wave(t0, t1 + 1, lambda px, o=o: cy - 16 + o + 10 * (1 - ((px - (t0 + t1) / 2) / ((t1 - t0) / 2)) ** 2), INK)
    spool(c1, cy, r); spool(c2, cy, r)
    ty = y + dh - 7                                                                 # the tray: down from each spool, a step up to the heads
    box(mid - 12, ty - 11, 25, 13, STEEL); box(mid - 7, ty - 6, 3, 3, STEEL); box(mid + 5, ty - 6, 3, 3, STEEL)
    for sgn, c in ((-1, c1), (1, c2)):
        e = c + sgn * 12; st = mid + sgn * 24; nb = mid + sgn * 12
        rect(min(e, e + sgn), ty - 5, 2, 7, STEEL); rect(min(e, st), ty, abs(st - e) + 1, 2, STEEL)
        rect(min(st, st + sgn), ty - 4, 2, 6, STEEL); rect(min(st, nb), ty - 4, abs(nb - st) + 1, 2, STEEL)
    rect(x - 1, y + dh, w + 2, 1, STEEL); base = y + h - 1
    rect(x + 3, base - 26, 4, 26, INK); rect(x + 37, base - 15, 4, 15, SKY); rect(x + 71, base - 5, 4, 5, SKY)
def s_tape(x, y, w, h):
    text(x, y + 9, "LOOP", DIM); text(x + w - tw("X1"), y + 9, "X1", SKY)
    box(x, y + 21, w, 11, STEEL); rect(x + 2, y + 23, round((w - 4) * 0.52), 7, SKY); rect(x + round(w * 0.72), y + 19, 1, 15, SKY)
    rect(x + 1, y + 36, w - 2, 2, LIME)
    text(x, y + 60, "TIME", DIM); bw = tw("1/4") + 12; fillr(x + w - bw, y + 56, bw, 13, SKY); ctext(x + w - bw, y + 59, bw, "1/4", PAPER)
def b_echo(pw, wh):
    """ECHO after the user's second picture: a lane for each side with its tag, the row split by rules"""
    w = pw - 10; lh = 44
    for i, tag in enumerate("LR"):
        y = WY + i * (lh + 4); well(8, y, w, lh); box(8, y, w, lh, SKY); fillr(8 + w - 11, y, 11, 10, SKY); text(8 + w - 8, y + 1, tag, PAPER)
        base = y + lh - 5; dots(16, 8 + w - 14, base, GREY, 4); rect(11, y + 4, 4, lh - 8, INK)
        for k in range(7):
            if k % 2 == i:
                hh = max(2, round((lh - 12) * 0.66 ** (k + 0.5))); rect(11 + (k + 1) * (w - 20) // 8, base + 1 - hh, 3, hh, fade(YEL, 0.95 - 0.08 * k))
    for rx in (36, pw - 41): rect(rx, 121, 1, 32, STEEL)
def V(label, val, c, new=0, arrow=False, fw=None): return dict(t="v", label=label, val=val, c=c, new=new, arrow=arrow, fw=fw)
def p_reverb(x, y, w, h):
    f = rnd(7)
    for i in range(360):                                                            # a denser tail: more of it, sooner
        t, u, v = f(), f(), f(); big = t < 0.3 and v > 0.72
        rect(x + int(t * t * (w - 2)), y + int(u * (h - 1)), 2 if big else 1, 2 if big else 1, fade(YEL if v < 0.22 else INK, 0.92 - 0.72 * t * t))
    rect(x, y, 1, h, GREY)
def p_catverb(x, y, w, h): curve(x, y, w, h, lambda t: 0.96 * math.exp(-3.4 * t) * (1 + 0.07 * math.sin(26 * t)) + 0.02, YEL)
def p_blackhole(x, y, w, h):
    f = rnd(11); cx, cy = x + w // 2, y + h // 2
    for i in range(760):
        a = 2 * math.pi * f(); rr = 0.12 + 0.88 * f() ** 0.9
        rect(round(cx + rr * (w / 2 - 6) * math.cos(a)), round(cy + rr * (h / 2 - 4) * math.sin(a)), 1, 1, fade(YEL, 1.0 - 0.78 * rr))
    for a in range(0, 360, 18): rect(round(cx + 11 * math.cos(math.radians(a))), round(cy + 5 * math.sin(math.radians(a))), 1, 1, INK)
def p_comp(x, y, w, h):                                                             # the curve, the meter, and what it did over time
    well(x, y, h, h); ix, iy, n = x + 2, y + 2, h - 4; thr = 0.55
    rect(ix, iy, n, n, mix(TOP, WELL, 0.16)); line(ix, iy + n - 1, ix + n - 1, iy, GREY)
    kx = ix + round(thr * (n - 1)); ky = iy + n - 1 - round(thr * (n - 1))
    line(ix, iy + n - 1, kx, ky, TOP); line(kx, ky, ix + n - 1, ky - round((1 - thr) * (n - 1) / 4), TOP)
    for py in range(iy, iy + n, 2): rect(kx, py, 1, 1, INK)
    rect(ix, iy + n - 3, 3, 3, INK)
    mx = x + h + 3; fillr(mx, y, 9, h, WELL)
    for i in range(21): rect(mx + 2, y + 4 + 4 * i, 5, 3, OFF)
    ax = mx + 12; aw = x + w - ax; well(ax, y, aw, h)
    text(ax + 4, y + 3, "HOLDS BACK", DIM); text(ax + 4, y + 12, "0.0 DB", INK); rect(ax + 2, y + 23, aw - 4, 1, GREY)
    span = h - 34; ty = y + h - 3 - round(thr * span)
    for px in range(aw - 4):
        e = 0.08
        for k, hx in enumerate(range(8, aw, 44)):
            if px >= hx: e = max(e, (0.98 if k % 2 == 0 else 0.72) * math.exp(-(px - hx) / 11.0))
        yy = y + h - 3 - round(e * span); rect(ax + 2 + px, yy, 1, y + h - 2 - yy, mix(GREY, WELL, 0.75))
        if e > thr: rect(ax + 2 + px, y + 24, 1, max(1, round((e - thr) * 22)), TOP)
    dots(ax + 2, ax + aw - 2, ty, INK, 3)
def p_duck(x, y, w, h):
    top, depth, per = y + 3, h - 26, 62; prev = None
    for px in range(w):
        q = px - 14; t = (q % per) / per if q >= 0 else 1.0
        lvl = 1 - 0.6 * (t / 0.05) if t < 0.05 else 0.4 + 0.6 * min(1.0, (t - 0.05) / 0.42)
        yy = top + round((1 - lvl) * depth); rect(x + px, yy, 1, y + h - yy, fade(YEL, 0.3))
        if prev is not None: line(x + px - 1, prev, x + px, yy, YEL)
        prev = yy
        if q >= 0 and q % per == 0: rect(x + px, y + h - 7, 3, 7, INK)               # the key's hits, under the dips they make
def p_limit(x, y, w, h):
    dots(x, x + w, y + 3, INK); dots(x, x + w, y + h - 4, INK)
    wave(x, x + w, lambda px: y + h / 2 - (h * 0.22) * math.sin((px - x) / (w / 2.4) * 2 * math.pi), YEL)
def p_gate(x, y, w, h):
    on = (1, 1, 0, 1, 1, 0, 1, 1, 1, 0, 0, 1, 1, 1, 0, 1); sw = w / 16.0; base = y + h - 4
    for k in range(16):
        sx = x + round(k * sw) + 1; bw = round(sw) - 3
        if on[k]: rect(sx, y + 2, bw, base - y - 2, YEL); rect(sx + bw, y + 8, 1, base - y - 8, fade(YEL, 0.5))
        else: rect(sx, base - 6, bw, 6, OFF)
        if k % 4 == 0: rect(sx, base + 1, 1, 3, INK)
    rect(x, base, w, 1, GREY)
def p_drive(x, y, w, h):
    cx, cy = x + w // 2, y + h // 2; dots(x, x + w, cy, GREY);
    for py in range(y, y + h, 2): rect(cx, py, 1, 1, GREY)
    wave(x, x + w, lambda px: cy - math.tanh(3.4 * ((px - x) / (w - 1) * 2 - 1)) / math.tanh(3.4) * (h / 2 - 3), TOP)
    rect(cx - 1, cy - 1, 3, 3, YEL)
def stepped(x, y, w, h, cyc, hold, lev, amp):
    def f(px):
        q = ((px - x) // hold) * hold + hold / 2; s = math.sin(q / w * cyc * 2 * math.pi)
        return y + h / 2 - round(s * lev) / lev * amp
    return f
def p_crush(x, y, w, h):
    wave(x, x + w, lambda px: y + h / 2 - h * 0.36 * math.sin((px - x) / w * 2 * 2 * math.pi), GREY)
    wave(x, x + w, stepped(x, y, w, h, 2, 5, 4, h * 0.42), YEL)
def p_lofi(x, y, w, h):
    w1 = round((w - 8) * 0.38); w2 = round((w - 8) * 0.22); w3 = w - 8 - w1 - w2
    well(x, y, w1, h); wave(x + 2, x + w1 - 2, lambda px: y + h / 2 - h * 0.26 * math.sin((px - x) / w1 * 1.5 * 2 * math.pi), GREY)
    wave(x + 2, x + w1 - 2, stepped(x, y, w1, h, 1.5, 6, 3, h * 0.40), YEL)
    x2 = x + w1 + 4; well(x2, y, w2, h); rect(x2 + 2, y + 9, w2 - 4, 1, YEL); rect(x2 + 2, y + h // 2, w2 - 4, 1, GREY); rect(x2 + 2, y + h - 10, w2 - 4, 1, fade(YEL, 0.6))
    x3 = x2 + w2 + 4; well(x3, y, w3, h)
    for bx in range(x3 + 4, x3 + w3 - 7, 6): rect(bx, y + 8, 4, h - 20, YEL)
    rect(x3 + w3 - 10, y + h - 7, 6, 2, INK)
def p_destroy(x, y, w, h):
    per = 58.0; top, bot = y + 6, y + h - 7
    def f(px):
        t = ((px - x) % per) / per
        return bot - (bot - top) * (t / 0.12) if t < 0.12 else top if t < 0.5 else top + (bot - top) * ((t - 0.5) / 0.12) if t < 0.62 else bot
    wave(x, x + w, f, YEL)
def p_cassette(x, y, w, h):
    box(x + 8, y + 5, w - 16, h - 10, YEL); wx, ww = x + w // 2 - 70, 140; box(wx, y + 18, ww, 44, GREY)
    reel(wx + 28, y + 40, 14); reel(wx + ww - 29, y + 40, 14)
    for px, py in ((wx + 60, 54), (wx + 72, 57), (wx + 81, 55), (wx + 66, 59)): rect(px, y + py, 1, 1, YEL)
    f = rnd(5)
    for i in range(40): rect(x + 12 + int(f() * (w - 26)), y + 68 + int(f() * 12), 1, 1, fade(YEL, 0.45))      # the hiss
def p_eq(x, y, w, h):
    my = y + h // 2; rect(x, my, w, 1, TOP)
    for t in (0.22, 0.52, 0.8): hx = x + round(t * w); rect(hx - 1, my - 1, 3, 3, PAPER); box(hx - 2, my - 2, 5, 5, INK)
def p_djeq(x, y, w, h):
    my = y + h // 2; x1, x2 = x + round(w * 0.21), x + round(w * 0.79)
    rect(x1, y, 1, h, INK); rect(x2, y, 1, h, INK); text(x + 3, y + 1, "LOW", DIM); text(x1 + 4, y + 1, "MID", DIM); text(x2 + 4, y + 1, "HIGH", DIM)
    rect(x, my, w, 1, YEL)
    for hx in ((x + x1) // 2, (x1 + x2) // 2, (x2 + x + w) // 2): rect(hx - 1, my - 1, 3, 3, PAPER); box(hx - 2, my - 2, 5, 5, INK)
def p_chorus(x, y, w, h):
    my = y + h // 2; rect(x, my, w, 1, GREY)
    for k, c in enumerate((fade(TOP, 0.6), fade(YEL, 0.55), YEL)):
        wave(x, x + w, lambda px, k=k: my + (h * 0.40 - 5 * k) * math.sin((px - x) / 21.0 + (2 - k) * 2.1), c)
def p_flanger(x, y, w, h):
    per = 60.0; base = y + h - 1
    f = lambda px, o=0.0: base - (h - 4) * abs(math.sin(math.pi * ((px - x) / per + 0.18 + o)))
    for px in range(x, x + w): yy = round(f(px)); rect(px, yy, 1, base + 1 - yy, fade(YEL, 0.3))
    wave(x, x + w, lambda px: f(px, 0.25), fade(INK, 0.55)); wave(x, x + w, f, YEL)   # the right side, a quarter cycle behind
def p_phaser(x, y, w, h):
    top, bot = y + 6, y + h - 5; cs = (0.38, 0.56)
    def notch(px, off):
        v = top
        for c in cs:
            d = abs((px - x) / w - c - off); v = max(v, bot - (bot - top) * min(1.0, d / 0.045))
        return v
    for px in range(x, x + w): yy = round(notch(px, 0)); rect(px, yy, 1, y + h - yy, fade(YEL, 0.3))
    wave(x, x + w, lambda px: notch(px, 0.05), fade(INK, 0.55)); wave(x, x + w, lambda px: notch(px, 0), YEL)
def p_motion(x, y, w, h):
    text(x + 2, y + 1, "L", DIM); text(x + w - 6, y + 1, "R", DIM); cx = x + w // 2; rect(cx, y, 1, h, GREY)
    fillr(cx - 34, y + 26, 34, 15, YEL)
    wave(x, x + w, lambda px: y + h - 14 - 6 * math.sin((px - x) / (w / 4.0) * 2 * math.pi), fade(YEL, 0.6))
    for k in range(5): rect(x + round(k * (w - 1) / 4), y + h - 6, 1, 6, INK)       # the beats: the cycle begins where a bar does
def p_rings(x, y, w, h):
    my = y + h // 2; rect(x, my, w, 1, GREY)
    wave(x, x + w, lambda px: my - h * 0.36 * math.sin((px - x) / w * 3 * 2 * math.pi), GREY)
    wave(x, x + w, lambda px: my - h * 0.42 * math.sin((px - x) / w * 3 * 2 * math.pi) * math.sin((px - x) / w * 17 * 2 * math.pi), YEL)
def p_stutter(x, y, w, h):
    hs = (12, 44, 20, 32, 11, 50, 17, 29, 56); sw = w / 16.0; base = y + h - 5
    for k in range(16):
        sx = x + round(k * sw) + 1; bw = round(sw) - 3
        if k < 8: rect(sx, base - hs[k], bw, hs[k], GREY)
        elif k == 8: rect(sx, base - hs[8], bw, hs[8], YEL); box(sx - 2, y + 1, bw + 4, base - y + 2, INK)
        else: hh = round(hs[8] * (1 - 0.09 * (k - 8))); rect(sx, base - hh, bw, hh, fade(YEL, 0.85 - 0.08 * (k - 8)))
        if k % 4 == 0: rect(sx, base + 2, 1, 3, INK)
    rect(x, base, w, 1, GREY)
def p_resonator(x, y, w, h):
    base = y + h - 2; peaks = [(0.14, 0.86), (0.36, 0.68), (0.51, 0.50), (0.63, 0.36), (0.73, 0.24), (0.81, 0.15), (0.88, 0.09)]
    def f(px): return base - min(h - 6, sum(hh * (h - 8) / (1 + (((px - x) / w - c) * w / 2.4) ** 2) for c, hh in peaks))
    for px in range(x, x + w): yy = round(f(px)); rect(px, yy, 1, base + 1 - yy, fade(YEL, 0.3))
    wave(x, x + w, f, YEL); text(x + 2, y + 1, "C3", INK)
def p_pitch(x, y, w, h):
    my = y + h // 2; rect(x, my, w, 1, GREY)
    wave(x, x + w, lambda px: my - h * 0.36 * math.sin((px - x) / 54.0 * 2 * math.pi), fade(INK, 0.45))
    wave(x, x + w, lambda px: my - h * 0.36 * math.sin((px - x) / 36.0 * 2 * math.pi), YEL)
    text(x + 2, y + 1, "+7 ST", INK)
def p_noisegate(x, y, w, h):
    thr = 0.30; last = -99; base = y + h - 4; span = h - 10
    hits = ((4, 1.0, 16.0), (int(w * 0.36), 0.8, 13.0), (int(w * 0.66), 0.95, 20.0))
    for px in range(w):
        e = 0.06 + 0.02 * math.sin(px * 1.7)                                         # the noise between the hits
        for hx, a, d in hits:
            if px >= hx: e = max(e, a * math.exp(-(px - hx) / d))
        if e > thr: last = px
        op = px - last <= 6; yy = base - round(e * span)
        rect(x + px, yy, 1, base - yy, fade(YEL, 0.3) if op else mix(GREY, WELL, 0.6)); rect(x + px, yy, 1, 1, YEL if op else GREY)
        if op: rect(x + px, base + 1, 1, 3, YEL)
    dots(x, x + w, base - round(thr * span), INK, 3)

# ---------------------------------------------------------------- the second pass: no wider than the device is today
# (asked for on the canvas: "I prefer the look of the less wide fx on the before"). A device keeps the width it has in
# the build. What is new goes where the build leaves room: a second row of controls in the band under the first, or a
# column of settings beside the picture. One row of controls: the picture is 92 dots tall. Two rows: 58 (62 today).
def cell2(x, w, s, ky, my):
    t = s["t"]; G.FG = TOP
    if t == "k":
        kc(x, ky, s["label"], s["v"], s["val"], w)
        if s["bd"]: band(x + ((w - 13) >> 1), ky + 10, 13, s["bd"][0], s["bd"][1], s["bd"][2])
    elif t == "l":
        ctext(x, ky, w, s["label"], DIM); ctext(x, ky + 10, w, s["val"], YEL)
        if s["btn"]: bw = tw(s["btn"]) + 10; button(x + (w - bw) // 2, ky + 20, bw, 11, s["btn"], False, YEL)
    elif t == "b":
        if s["label"]: ctext(x, ky, w, s["label"], DIM)
        bw = tw(s["txt"]) + s.get("pad", 12); button(x + (w - bw) // 2, ky + 10, bw, 13, s["txt"], s["on"], s["c"])
    elif t == "bar":
        ctext(x, ky, w, s["label"], DIM); n = len(s["labels"]); tot = n * s["bw"] + n - 1
        brow(x + (w - tot) // 2, ky + 11, s["labels"], s["sel"], YEL, w=s["bw"], h=11)
    elif t == "v":                                       # a list: its value in a box, an arrow if it opens
        ctext(x, ky, w, s["label"], DIM); bw = tw(s["val"]) + (16 if s["arrow"] else 9); bx = x + (w - bw) // 2; fillr(bx, ky + 10, bw, 13, s["c"]); text(bx + 4, ky + 13, s["val"], PAPER)
        if s["arrow"]:
            for i in range(3): rect(bx + bw - 9 + i, ky + 15 + i, 5 - 2 * i, 1, PAPER)
    if s["new"]: mw = min(w - 4, 30); rect(x + (w - mw) // 2, my, mw, 2, LIME)
def s_col(items, c=YEL):
    """a column of settings beside the picture: ("list", label, value, new) or ("btn", text, on, new)"""
    def f(x, y, w, h):
        n = len(items); gap = (h - 13 * n) / (n + 1)
        for i, it in enumerate(items):
            iy = round(y + gap * (i + 1) + 13 * i)
            if it[0] == "list": text(x, iy + 3, it[1], DIM); bw = tw(it[2]) + 12; fillr(x + w - bw, iy, bw, 13, c); ctext(x + w - bw, iy + 3, bw, it[2], PAPER)
            else: button(x, iy, w, 13, it[1], it[2], c)
            if it[3]: rect(x + 1, iy + 15, w - 2, 2, LIME)
    return f
def build2(name, title, W, rows, pic, side=None, meter=False, raw=False, tools=(), body=None):
    pw = W - 6; frame(pw, title, name, tools); two = len(rows) == 2
    wh = 58 if two else 92; kys = (84, 121) if two else (119,)
    ww = pw - 10 - (12 if meter else 0) - (side[0] + 12 if side else 0)
    if body: body(pw, wh)
    elif raw: pic(8, WY, ww, wh)
    else: well(8, WY, ww, wh); pic(10, WY + 2, ww - 4, wh - 4)
    if side: sx = 8 + ww + 6; rect(sx, WY + 2, 1, wh - 4, GREY); side[1](sx + 6, WY, side[0], wh)
    if meter:
        mx = 8 + ww + 3; fillr(mx, WY, 9, wh, WELL)
        for i in range((wh - 8) // 4): rect(mx + 2, WY + 4 + 4 * i, 5, 3, OFF)
    A = pw - 6
    for r, row in enumerate(rows):
        x = 6; n = max(len(q) for q in rows)                # one grid for both rows: a lower control sits under an upper one
        for i, c in enumerate(row):
            w = c.get("fw") or A // n + (1 if i < A % n else 0); cell2(x, w, c, kys[r], 161 if r == len(rows) - 1 else kys[r] + 35); x += w
    save(os.path.join(OUT, name + "-after.png")); print(name, W)
def p_cassette(x, y, w, h):
    r = 14 if h >= 80 else 11; box(x + 6, y + 3, w - 12, h - 6, YEL)
    ww = min(140, w - 44); wx = x + (w - ww) // 2; wy = y + 8; hh = 2 * r + 8; box(wx, wy, ww, hh, GREY); cy = wy + hh // 2
    reel(wx + r + 12, cy, r); reel(wx + ww - r - 13, cy, r); dots(wx + 2 * r + 16, wx + ww - 2 * r - 16, cy + r - 2, YEL, 4)
    f = rnd(5)
    for i in range(36): rect(x + 10 + int(f() * (w - 22)), wy + hh + 2 + int(f() * max(1, y + h - 6 - wy - hh - 2)), 1, 1, fade(YEL, 0.45))      # the hiss
def b_comp(pw, wh):                                      # the curve and the meter as today; LOOK under what it holds back
    x, y, h = 8, WY, wh; well(x, y, h, h); ix, iy, n = x + 2, y + 2, h - 4; thr = 0.55
    rect(ix, iy, n, n, mix(TOP, WELL, 0.16)); line(ix, iy + n - 1, ix + n - 1, iy, GREY)
    kx = ix + round(thr * (n - 1)); ky = iy + n - 1 - round(thr * (n - 1))
    line(ix, iy + n - 1, kx, ky, TOP); line(kx, ky, ix + n - 1, ky - round((1 - thr) * (n - 1) / 4), TOP)
    for py in range(iy, iy + n, 2): rect(kx, py, 1, 1, INK)
    rect(ix, iy + n - 3, 3, 3, INK)
    mx = x + h + 3; fillr(mx, y, 9, h, WELL)
    for i in range((h - 8) // 4): rect(mx + 2, y + 4 + 4 * i, 5, 3, OFF)
    cx = mx + 13; cw = pw - cx; text(cx, y + 1, "HOLDS", DIM); text(cx, y + 9, "BACK", DIM); text(cx, y + 20, "0.0 DB", INK)
    button(cx, y + 41, cw, 13, "LOOK", False, TOP); rect(cx + 1, y + 56, cw - 2, 2, LIME)
def b_drive(pw, wh):                                     # as today: the curve, MIX beside it; the band under the knobs holds what is new
    well(8, WY, 64, wh); p_drive(10, WY + 2, 60, wh - 4); G.FG = TOP; kc(74, WY + 9, "MIX", 1.0, "100 %", pw - 74, 17)
    brow(7, 124, ("SOFT", "HARD", "FOLD"), 0, YEL, w=(pw - 8 - 2) // 3, h=11)
    hw = (pw - 8 - 2) // 2; button(7, 139, hw, 11, "AUTO", True, TOP); button(7 + hw + 2, 139, hw, 11, "2X", False, TOP)
    rect(9, 161, pw - 12, 2, LIME)
k = K
build2("delay", "DELAY", 204, [[k("TIME", 0.5, "1/8D", 1), k("FEEDBK", 0.45, "45 %"), k("TONE", 0.5, "3.50K"), k("WIDTH", 0.7, "70 %"), k("MIX", 0.5, "50 %")]], p_delay)
build2("echo", "ECHO", 269, [[V("TIME", "1/4", SKY, fw=30), dict(k("OFFS", 0.5, "0 %"), fw=30), dict(k("FDBK", 0.3, "30 %"), fw=30), V("MODE", "PING", YEL, 1, True, 36), dict(k("TONE", 1.0, "100 %"), fw=30),
       dict(k("WOBL", 0.0, "0 %"), fw=30), dict(k("MIX", 0.5, "50 %"), fw=30), dict(B("FREEZE"), fw=41, pad=8)]], None, body=b_echo, tools=("PRESETS",))
build2("tape-echo", "TAPE ECHO", 257, [[k("FDBK", 0.3, "30 %", 1, (0.74, 1.0, REC)), k("WOW", 0.2, "20 %"), k("FLUT", 0.12, "12 %"), k("SAT", 0.24, "24 %"), k("TONE", 1.0, "100 %"), k("MIX", 0.5, "50 %")]],
       p_deck, side=(76, s_tape))
build2("reverb", "REVERB", 204, [[k("SIZE", 0.5, "50 %", 1), k("DECAY", 0.6, "60 %"), k("DAMP", 0.5, "50 %"), k("PREDLY", 0.2, "20 MS")], [k("LOCUT", 0.2, "120 HZ", 1), k("MOD", 0.15, "15 %", 1), k("MIX", 0.5, "50 %")]], p_reverb)
build2("cat-verb", "CAT VERB", 163, [[k("DECAY", 0.5, "50 %", 1), k("DAMP", 0.5, "50 %"), k("PRE", 0.1, "10 MS", 1)], [k("LOCUT", 0.2, "120 HZ", 1), k("MIX", 0.5, "50 %")]], p_catverb)
build2("blackhole", "BLACKHOLE", 220, [[k("SIZE", 0.5, "50 %"), k("GRAV", 0.5, "50 %", 1), k("MOD", 0.2, "20 %"), k("LOW", 0.1, "10 %")], [k("HIGH", 0.5, "50 %"), k("PRE", 0.1, "10 %"), k("CROSS", 0.3, "30 %", 1), k("MIX", 0.5, "50 %")]], p_blackhole)
build2("comp", "COMP", 138, [[k("THR", 0.55, "-19.2"), k("RATIO", 0.3, "4 X"), k("ATK", 0.25, "4 MS", 1), k("REL", 0.45, "96 MS")], [k("KNEE", 0.3, "6 DB", 1), k("GAIN", 0.4, "+3.6"), k("MIX", 1.0, "100 %", 1), L("KEY", "THIS", 1)]], None, body=b_comp)
build2("duck", "DUCK", 190, [[k("AMT", 0.6, "60 %"), k("SENS", 0.5, "50 %"), k("ATK", 0.2, "20 %"), k("REL", 0.4, "40 %")], [k("MIX", 1.0, "100 %"), L("KEY", "T1 KIT", 1), B("HEAR", False, TOP)]], p_duck, meter=True)
build2("limit", "LIMIT", 175, [[k("GAIN", 0.0, "0 %"), k("CEIL", 0.98, "98 %"), k("REL", 0.3, "30 %"), k("MIX", 1.0, "100 %")]], p_limit, meter=True)
build2("gate", "GATE", 166, [[k("RATE", 0.5, "1/16"), k("DEPTH", 1.0, "100 %"), k("WIDTH", 0.5, "50 %")], [k("SMOOTH", 0.15, "15 %"), k("SWING", 0.5, "50 %", 1), k("SHIFT", 0.5, "0", 1)]], p_gate)
build2("drive", "DRIVE", 118, [[k("DRIVE", 0.4, "40 %"), k("TONE", 0.5, "9.15K"), k("LEVEL", 0.7, "70 %")], []], None, body=b_drive)
build2("crush", "CRUSH", 118, [[k("BITS", 0.5, "50 %"), k("RATE", 0.4, "40 %"), k("MIX", 1.0, "100 %")]], p_crush)
build2("lofi", "LOFI", 290, [[k("BITS", 0.3, "10"), k("DRIVE", 0.2, "20 %"), k("REDUX", 0.3, "30 %"), k("DROP", 0.0, "0 %"), k("RATE", 0.5, "63 HZ"), k("DEPTH", 0.0, "0 %"), k("FRZ", 0.0, "0 %"), k("TIME", 0.5, "1/16")]],
       p_lofi, raw=True)                                 # no new knobs (the user, 12 Dec): the eight it has, the picture to the full height
def b_destroy(pw, wh):                                   # asked for on 12 Dec: a picture nearer square, the knobs in a grid at its right
    well(8, WY, 108, 130); p_destroy(10, WY + 2, 104, 126)
    grid = [[k("CRUSH", 0.0, "0 %"), k("SRR", 0.0, "0 %"), k("WARB", 0.0, "0 %"), k("DRIVE", 0.3, "30 %")], [k("FOLD", 0.0, "0 %"), k("SAT", 0.0, "0 %"), k("TONE", 1.0, "100 %"), k("LEVEL", 0.55, "55 %")],
            [B("AUTO", True, TOP), k("MIX", 1.0, "100 %")]]
    for r, row in enumerate(grid):
        cw = 132 // len(row)
        for i, c in enumerate(row): cell2(122 + i * cw, cw, c, 26 + 44 * r, 161)
build2("destroy", "DESTROY", 264, [[]], None, body=b_destroy)
def p_tapebox(x, y, w, h):
    """CASSETTE after the picture the user sent on 12 Dec: one cassette, drawn in line, over the hiss"""
    box(x - 2, y - 2, w + 4, h + 4, STEEL); box(x + 3, y + 3, 4, 4, STEEL); box(x + w - 7, y + 3, 4, 4, STEEL)
    cw, ch = 130, 76; cx, cy = x + (w - cw) // 2, y + 2
    box(cx, cy, cw, ch, INK)
    for px, py in ((cx, cy), (cx + cw - 1, cy), (cx, cy + ch - 1), (cx + cw - 1, cy + ch - 1)): rect(px, py, 1, 1, WELL)
    for sx, sy in ((cx + 5, cy + 5), (cx + cw - 9, cy + 5), (cx + 5, cy + ch - 11), (cx + cw - 9, cy + ch - 11)): box(sx, sy, 4, 4, STEEL)
    rect(cx + 14, cy + 6, cw - 28, 11, STEEL)                                       # the label stripe, hatched at its end
    for i in range(4): rect(cx + 14, cy + 6 + i, 4 - i, 1, WELL)
    for k in range(3):
        for i in range(11): rect(cx + cw - 50 + 10 * k + (10 - i), cy + 6 + i, 4, 1, WELL)
    box(cx + 10, cy + 22, cw - 20, 33, INK)                                         # the window: two hubs and the tape between
    for hx in (cx + 34, cx + cw - 35):
        hy = cy + 38; disc(hx, hy, 12, INK); disc(hx, hy, 5, WELL)
        rect(hx - 1, hy - 9, 3, 5, WELL); rect(hx - 1, hy + 5, 3, 5, WELL)            # six notches cut in the hub's inner edge, the same on both hubs
        for px, py in ((4, 2), (5, 3), (6, 3), (7, 4), (8, 4), (4, 3), (5, 4), (6, 4), (7, 5), (8, 5)):
            for sx in (-1, 1):
                for sy in (-1, 1): rect(hx + sx * px, hy + sy * py, 1, 1, WELL)
    box(cx + 52, cy + 31, cw - 104, 15, INK); rect(cx + 57, cy + 35, 2, 7, INK); rect(cx + cw - 59, cy + 35, 2, 7, INK)
    line(cx + 24, cy + ch + 1, cx + 29, cy + 61, INK); line(cx + cw - 25, cy + ch + 1, cx + cw - 30, cy + 61, INK)       # the foot
    rect(cx + 29, cy + 61, cw - 58, 1, INK); rect(cx + 24, cy + ch + 1, cw - 48, 1, INK); rect(cx + 25, cy + ch - 1, cw - 50, 1, WELL)
    box(cx + 38, cy + 66, 4, 4, STEEL); box(cx + cw - 42, cy + 66, 4, 4, STEEL)
    f = rnd(5)
    for i in range(150):                                                            # the hiss, thickest at the floor, around the cassette
        t = f(); hx = x + 3 + int(f() * (w - 6)); hy = y + h - 2 - int(t * t * 22)
        if not (cx - 3 <= hx <= cx + cw + 2 and hy <= cy + ch + 3): rect(hx, hy, 1, 1, STEEL if f() < 0.6 else SKY)
build2("cassette", "CASSETTE", 248, [[dict(k("WOW", 0.2, "20 %"), fw=29), dict(k("FLUT", 0.12, "12 %"), fw=29), dict(k("NOISE", 0.08, "8 %"), fw=29), V("HISS", "GATE", YEL, 1, True, 34), dict(k("CRKL", 0.0, "0 %"), fw=29),
       dict(k("DROP", 0.0, "0 %", 1), fw=29), dict(k("TONE", 0.63, "63 %"), fw=29), dict(k("MIX", 1.0, "100 %"), fw=28)]], p_tapebox)
build2("eq", "EQ", 156, [[k("LOW", 0.5, "-0.0"), k("MID", 0.5, "-0.0"), k("FREQ", 0.5, "1.10K"), k("HIGH", 0.5, "-0.0")]], p_eq)
build2("dj-eq", "DJ EQ", 214, [[k("LOW", 0.5, "0 %"), k("MID", 0.5, "0 %"), k("HIGH", 0.5, "0 %"), k("X LOW", 0.3, "30 %"), k("X HI", 0.7, "70 %"), k("MIX", 1.0, "100 %")]], p_djeq)
build2("chorus", "CHORUS", 156, [[k("RATE", 0.3, ".21 HZ"), k("DEPTH", 0.5, "50 %"), k("VOICE", 0.5, "2", 1), k("FDBK", 0.0, "0 %", 1)], [k("TONE", 0.8, "8.0K", 1), k("WIDTH", 0.5, "50 %", 1), k("MIX", 0.5, "50 %")]], p_chorus)
build2("flanger", "FLANGER", 177, [[k("RATE", 0.3, "30 %"), B("SYNC"), k("DEPTH", 0.3, "30 %"), k("FDBK", 0.5, "0 %")], [k("TONE", 0.8, "80 %"), k("CNTR", 0.3, "2.0 MS", 1), k("SPREAD", 0.25, "90", 1), k("MIX", 0.5, "50 %")]], p_flanger)
build2("phaser", "PHASER", 220, [[k("RATE", 0.3, "30 %"), k("DEPTH", 0.3, "30 %"), k("CNTR", 0.5, "50 %"), k("FDBK", 0.2, "20 %")], [BAR("STAGES", ("2", "4", "6", "8"), 1, 1, 11), k("SPREAD", 0.25, "90", 1), k("MIX", 1.0, "100 %", 1)]], p_phaser)
build2("motion", "MOTION", 238, [[k("WIDTH", 0.5, "0 %"), k("TREM", 0.0, "0 %"), k("PAN", 0.5, "50 %"), k("SPREAD", 0.0, "0", 1), k("MIX", 1.0, "100 %")]], p_motion,
       side=(76, s_col((("list", "RATE", "1/4", 0), ("btn", "FREE", False, 1), ("list", "SHAPE", "SINE", 0)))))
build2("rings", "RINGS", 223, [[k("FREQ", 0.5, "50 %", 1), k("FINE", 0.5, "0 %"), k("FDBK", 0.0, "0 %"), k("TONE", 0.8, "80 %"), k("MIX", 0.5, "50 %")]], p_rings,
       side=(64, s_col((("list", "MODE", "RING", 0), ("btn", "KEYS", False, 1)))))
# ---------------------------------------------------------------- the four the reviewer asked for (their names are proposals)
N = lambda specs: [dict(s, new=0) for s in specs]                                   # (all of a new device is new: no bars)
build("stutter", "STUTTER", N([HOLD(), L("LENGTH", "1/16"), K("CHANCE", 0.0, "0 %", w=40), K("DECAY", 0.2, "20 %"), K("PITCH", 0.5, "0 ST"), K("MIX", 1.0, "100 %")]), p_stutter, out="new-stutter", donor="echo")
build("resonator", "RESONATOR", N([B("KEYS", True), L("CHORD", "FIFTH"), K("TUNE", 0.5, "0 ST"), K("DECAY", 0.6, "60 %"), K("TONE", 0.7, "70 %"), K("MIX", 0.5, "50 %")]), p_resonator, out="new-resonator", donor="echo")
build("pitch", "PITCH", N([BAR("FOR", ("DRUMS", "TONES"), 1), K("PITCH", 0.79, "+7 ST"), K("FINE", 0.5, "0 CT"), K("FDBK", 0.0, "0 %"), K("TONE", 1.0, "100 %"), K("MIX", 1.0, "100 %")]), p_pitch, out="new-pitch", donor="echo")
build("noise-gate", "NOISE GATE", N([K("THR", 0.45, "-30 DB", w=40), K("HOLD", 0.2, "20 MS", w=40), K("REL", 0.4, "80 MS", w=40), K("FLOOR", 0.0, "-INF", w=40)]), p_noisegate, out="new-noise-gate", donor="echo", meter=True)
print("done")
