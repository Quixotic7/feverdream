# EVIL GENIUS in the rack and its large view: a SID chip a voice, and PAL, the brain's own modulators that move once a frame.
from synths import *
from genius_art import GENIUS_BIG, GENIUS_HA
C64 = ["#000000", "#ffffff", "#813338", "#75cec8", "#8e3c97", "#56ac4d", "#2e2c9b", "#edf171", "#8e5029", "#553800", "#c46c71", "#4a4a4a", "#7b7b7b", "#a9ff9f", "#706deb", "#b2b2b2"]
def sprite(x, y, d, k=1):
    for i in range(0, len(d), 5): rect(x + d[i] * k, y + d[i + 1] * k, d[i + 2] * k, d[i + 3] * k, C64[d[i + 4]])
def genius(x, y, k=1, laugh=False, t=3):
    """the machine, 100 x 88 at k dots a cell: the jar's liquid boiling (bubbles up its two sides, a pop at the surface, the surface running), the brain laughing or not"""
    sprite(x, y, GENIUS_BIG, k)
    for i in range(8):
        h = (i * 2654435761 + 97) & 0xffffff; rise = (t * (3 + (h & 3)) + (h >> 8 & 31)) % 25
        bx, by = x + ((74 if i & 1 else 29) + (h >> 16 & 3) + ((int(rise) >> 1) + i & 1)) * k, y + (56 - int(rise)) * k
        if rise >= 22: rect(bx, by, k, k, C64[1])
        elif i < 4:
            for dx, dy in ((0, -1), (0, 1), (-1, 0), (1, 0)): rect(bx + dx * k, by + dy * k, k, k, C64[13])
        else: rect(bx, by, k, k, C64[13])
    for i in range(28, 78):
        if (i < 44 or i > 66) and (i + int(t * 7)) % 7 < 2: rect(x + i * k, y + 30 * k, k, k, C64[13])
    if laugh: sprite(x + 33 * k, y + 28 * k, GENIUS_HA, k)
def stairs(x, y, w, h, f, n, c, now=None, names=None, F=None):
    """n frames across w: the value f(frame) -> 0..1 held for the frame, a tick a frame along the foot, the frame being played bright"""
    fw = w // n
    for i in range(n):
        yy = y + h - 4 - round(max(0, min(1, f(i))) * (h - (14 if names else 7))); col = INK if i == now else c
        rect(x + i * fw, yy, fw - 1, y + h - 3 - yy, fade(c, 0.6 if i == now else 0.25)); rect(x + i * fw, yy, fw - 1, 1 if fw < 8 else 2, col)
        rect(x + i * fw, y + h - 2, 1, 2, INK if i == now else GREY)
        if names: text(x + i * fw + 1, y + 1, names(i), INK if i == now else DIM, F)
MAJ = lambda i: (0, 4, 7)[i % 3] / 12
OWNV = [0.5, 0.9, 0.2, 0.7, 0.35, 1, 0.1, 0.6, 0.45, 0.8, 0.3, 0.65, 0.5, 0.15, 0.85, 0.4]   # a shape drawn by hand: 16 steps, 2 frames a step, looping from step 9
def own(i): k = i // 2; return OWNV[k if k < 16 else 8 + (k - 16) % 8]
def pulse(pw): return lambda u: 0.88 if (u * 2.5) % 1 < pw else 0.12
def synced(u): return 0.12 + 0.76 * (((u * 2) % 1) * 2.3 % 1)
def tri2(u): return 0.12 + 0.76 * abs(((u * 2) % 1) * 2 - 1)
def toggles(x, y, labels, on, c, w):
    for i, l in enumerate(labels): button(x + i * (w + 1), y, w, 10, l, i in on, c)
def lbtn(x, y, w, label, on, c):                         # a value chosen from a list that pops up: its name, and the mark that it opens
    button(x, y, w, 10, "", on, c); ink = PAPER if on else c; text(x + 4, y + 1, label, ink)
    for i in range(3): rect(x + w - 9 + i, y + 4 + i, 5 - 2 * i, 1, ink)
def evil(x, y, me=True, big=False):
    def body(bx, by, bw):
        sx = bx + 3; section(sx, by + 3, 282, "PAL", GN); well(sx, by + 13, 104, 92, GN); genius(sx + 2, by + 15)
        text(sx, by + 112, "CLOCK", DIM); brow(sx + 32, by + 110, ["50", "X2", "X4"], 0, GN, 22)
        x0 = sx + 110; brow(x0, by + 13, ["1", "2", "3"], 0, GN, 14); text(x0 + 54, by + 15, "TO", DIM); lbtn(x0 + 68, by + 13, 46, "PITCH", False, GN)
        well(x0, by + 25, 172, 39, GN); stairs(x0 + 2, by + 26, 168, 38, MAJ, 24, GN, 7)
        text(x0, by + 69, "SHAPE", DIM); lbtn(x0 + 32, by + 67, 42, "--", False, GN); text(x0 + 86, by + 69, "CHORD", DIM); lbtn(x0 + 120, by + 67, 42, "MAJ", True, GN)
        kr(x0, by + 80, [("SPEED", 1, "1 FR"), ("RANGE", 0.6, "UP 1"), ("PHASE", 0, "0"), ("FADE", 0.5, "0")], 43)
        text(x0, by + 119, "TRIG", DIM); brow(x0 + 26, by + 117, ["FREE", "NOTE", "ONCE", "HOLD"], 1, GN, 27)
        sx += 291; section(sx, by + 3, 150, "OSC", DEV)
        for k, (f, m) in enumerate(((pulse(0.4), ""), (synced, "S"), (tri2, "R"))):
            wx = sx + k * 51; well(wx, by + 13, 48, 38, INK if k == 0 else GREY); curve(wx + 10, by + 17, 35, 30, f, DEV if k == 0 else DIM, False)
            fillr(wx, by + 13, 8, 9, DEV if k == 0 else GREY); text(wx + 2, by + 14, str(k + 1), PAPER)
            if m:
                text(wx + 2, by + 41, m, PK)
                for dx, dy in ((-1, 0), (-2, -1), (-2, 1), (-3, -2), (-3, 2)): rect(wx + dx, by + 44 + dy, 1, 1, PK)
        text(sx, by + 54, "WAVE", DIM); toggles(sx, by + 64, ["TRI", "SAW", "PUL", "NOI"], (2,), DEV, 22)
        text(sx + 97, by + 54, "BY OSC 3", DIM); toggles(sx + 97, by + 64, ["SYNC", "RING"], (), PK, 26)
        kr(sx, by + 78, [("COARSE", 0.5, "0"), ("FINE", 0.5, "0 CT"), ("WIDTH", 0.4, "40 %"), ("DETUNE", 0.2, "20 %")], 37)
        sx += 159; section(sx, by + 3, 130, "FILTER", O); well(sx, by + 13, 130, 40, O); curve(sx + 1, by + 14, 128, 38, lp(0.5, 0.7), O); text(sx + 3, by + 15, "1024", INK)
        toggles(sx, by + 57, ["LP", "BP", "HP"], (0,), O, 20); text(sx + 72, by + 59, "IN", DIM); toggles(sx + 86, by + 57, ["1", "2", "3"], (0, 1), O, 13)
        kr(sx, by + 72, [("FREQ", 0.5, "1024"), ("RES", 0.6, "9"), ("ENV", 0.7, "+40"), ("KEY", 0.5, "50 %")], 32)
        text(sx, by + 114, "CHIP", DIM); brow(sx + 26, by + 112, ["6581", "8580"], 0, O)
        sx += 139; section(sx, by + 3, 104, "ENV", Y); brow(sx, by + 13, ["1", "2", "3", "FILTER"], 0, Y); well(sx, by + 26, 104, 34, Y); adsr(sx, by + 26, 104, 34, Y)
        kr(sx, by + 64, [("A", 0.13, "2"), ("D", 0.4, "6"), ("S", 0.67, "10"), ("R", 0.53, "8")], 26)
        num(sx, by + 103, "RESTART", "20 MS", Y); button(sx + 64, by + 107, 40, 10, "LINK", False, Y)
        sx += 113; section(sx, by + 3, 111, "VOICE", V); brow(sx, by + 13, ["POLY", "MONO"], 0, V)
        kr(sx, by + 27, [("UNISON", 0, "1"), ("DETUNE", 0.2, "20 %"), ("SPREAD", 0.5, "50 %")], 37)
        kr(sx, by + 65, [("PORTA", 0, "OFF"), ("VEL", 0.5, "50 %"), ("LEVEL", 0.5, "0 DB")], 37)
        text(sx, by + 108, "GLIDE", DIM); brow(sx + 34, by + 106, ["ALL", "LEGATO"], 0, V)
    return device(x, y, 829, "EVIL GENIUS > HERO LEAD", body, DEV, me, "wave", ("CLOSE" if big else "EXPAND", "PRESETS"))
def evilbig(x, y, w, h):
    G.FG = GN; head(x, y, w, "EVIL GENIUS", "HERO LEAD: THE MACHINE AND ITS FRAMES")
    well(x + 2, y + 18, 204, 180, GN); genius(x + 4, y + 20, 2, True, 5)
    text(x + 4, y + 204, "CLOCK 50 HZ    FRAME 13", DIM, SANS)
    fx = x + 222; text(fx, y + 20, "THE FRAMES: WHAT THE BRAIN WRITES TO THE CHIP, ONE COLUMN A FRAME", DIM, SANS)
    for f in range(0, 48, 8): text(fx + 2 + f * 8, y + 31, str(f), DIM, SANS)
    rows = [("1  CHORD MAJ  >  PITCH", "1 FRAME A NOTE, UP 1 OCTAVE", GN, MAJ, lambda i: "CEG"[i % 3]),
            ("2  OWN  >  WIDTH ALL", "16 STEPS, 2 FRAMES A STEP, LOOPS FROM 9", DEV, own, None),
            ("3  SIN  >  PITCH", "8 FRAMES A CYCLE, FADES IN", PK, lambda i: 0.5 + 0.45 * math.sin(i / 8 * math.tau) * min(1, i / 28), None)]
    for r, (nm, sub, c, f, names) in enumerate(rows):
        ry = y + 42 + r * 51; text(fx, ry, nm, c, SANS); text(fx + 386 - tw(sub, SANS), ry, sub, DIM, SANS)
        well(fx, ry + 10, 386, 36, c); stairs(fx + 1, ry + 11, 384, 35, f, 48, c, 13, names, SANS)
        if f is own:                                     # the shape is drawn here: a handle a step, a flag where it loops from, a line where it has played through
            for k in range(24):
                yy = ry + 11 + 35 - 4 - round(own(k * 2) * 28); hx = fx + 1 + k * 16 + 5
                if k < 16: rect(hx, yy - 2, 5, 5, PAPER); box(hx, yy - 2, 5, 5, INK)
            for fr, lab in ((16, "LOOP"), (32, "")):
                lx = fx + fr * 8
                for d in range(0, 34, 2): rect(lx, ry + 11 + d, 1, 1, INK)
                if lab: fillr(lx, ry + 11, tw(lab, SANS) + 6, 9, INK); text(lx + 3, ry + 12, lab, PAPER, SANS)
    cx = x + 624; text(cx, y + 20, "THE CHIP", DIM, SANS)
    for k, f in enumerate((pulse(0.4), synced, tri2)):
        oy = y + 32 + k * 27; fillr(cx, oy, 62, 23, OFF); box(cx, oy, 62, 23, DEV); text(cx + 3, oy + 2, str(k + 1), DEV, SANS); curve(cx + 14, oy + 3, 44, 17, f, DEV, False)
    flx = cx + 104; fillr(flx, y + 34, 74, 44, OFF); box(flx, y + 34, 74, 44, O); text(flx + 3, y + 36, "FILTER  LP", O, SANS); curve(flx + 3, y + 46, 68, 30, lp(0.5, 0.7), O, False)
    vx = cx + 226; fillr(vx, y + 50, 54, 39, OFF); box(vx, y + 50, 54, 39, V); text(vx + 3, y + 52, "VOLUME", V, SANS); btext(vx + 16, y + 64, "15", INK, SANS, 2)
    for k in (0, 1):                                     # oscillators 1 and 2 go through the filter
        oy = y + 43 + k * 27; line(cx + 62, oy, cx + 82, oy, DEV); line(cx + 82, oy, cx + 82, y + 56, DEV)
    line(cx + 82, y + 56, flx - 1, y + 56, DEV); line(flx + 74, y + 60, vx - 1, y + 60, O)
    oy = y + 43 + 54; line(cx + 62, oy, cx + 200, oy, DEV); line(cx + 200, oy, cx + 200, y + 78, DEV); line(cx + 200, y + 78, vx - 1, y + 78, DEV)   # 3 goes round it
    line(vx + 54, y + 69, vx + 70, y + 69, INK); rect(vx + 67, y + 67, 1, 5, INK); rect(vx + 68, y + 68, 1, 3, INK)
    text(cx, y + 122, "REGISTERS, AS LAST WRITTEN", DIM, SANS)
    regs = [("OSC 1", [("FREQ", "1CD6", 1), ("PW", "0666", 1), ("CTL", "41", 0), ("AD", "26", 0), ("SR", "A8", 0)]),
            ("OSC 2", [("FREQ", "0E6B", 1), ("PW", "0666", 1), ("CTL", "23", 0), ("AD", "26", 0), ("SR", "A8", 0)]),
            ("OSC 3", [("FREQ", "39AC", 1), ("PW", "0666", 1), ("CTL", "15", 0), ("AD", "26", 0), ("SR", "A8", 0)]),
            ("FILTER", [("CUT", "400", 0), ("RES", "9", 0), ("IN", "3", 0), ("MODE", "LP", 0), ("VOL", "F", 0)])]
    for r, (nm, cells) in enumerate(regs):
        ry = y + 134 + r * 12; text(cx, ry, nm, O if r == 3 else DEV, SANS); xx = cx + 44
        for (l, v, hot), cw in zip(cells, (66, 54, 44, 50, 40)): text(xx, ry, l, DIM, SANS); text(xx + tw(l, SANS) + 4, ry, v, INK if hot else DIM, SANS); xx += cw
    vals(fx, y + h - 22, [("PAL 1", "CHORD MAJ"), ("TO", "PITCH"), ("SPEED", "1 FRAME"), ("RANGE", "UP 1 OCTAVE"), ("TRIG", "NOTE"), ("FADE", "NONE")], GN, 76)
