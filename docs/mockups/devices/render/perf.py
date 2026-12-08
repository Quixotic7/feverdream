# CHORALROOT, RAKE and GRIII in the rack, and their large views; MONITOR's large view.
from midi import *
def ring(cx, cy, r, n, on=(), faint=(), c=MIDI, s=1, play=None):
    for i in range(n):
        a = i / n * math.tau - math.pi / 2; px_, py_ = cx + r * math.cos(a), cy + r * math.sin(a)
        if i in on: rect(px_ - s, py_ - s, 2 * s + 1, 2 * s + 1, INK if i == play else c)
        elif i in faint: rect(px_ - s + 1, py_ - s + 1, 2 * s - 1, 2 * s - 1, fade(c, 0.45))
        else: rect(px_, py_, 1, 1, GREY)
def circ(cx, cy, r, c, a0=0, a1=math.tau, th=1):
    n = int(r * 8)
    for i in range(n + 1):
        a = a0 + (a1 - a0) * i / n - math.pi / 2; rect(cx + r * math.cos(a) - th // 2, cy + r * math.sin(a) - th // 2, th, th, c)
VI, OR, TE = PAL[5], PAL[0], DEV                          # ChoralRoot's zones: chord types violet, extensions orange, chord pads teal
QK, EK = ["DIM", "MIN", "MAJ", "SUS"], ["6", "M7", "MAJ7", "9"]
CRPADS = ["CMIN", "AB", "FMAJ7", "G7", "DMIN7", None, None, None]
def btext(x, y, s, c, F, k):                             # text with each dot k dots square
    for ch in str(s).upper():
        n = ord(ch) - 32
        for cx, bits in enumerate(F["cols"][n]):
            for yy in range(8):
                if bits >> yy & 1: rect(x + cx * k, y + yy * k, k, k, c)
        x += F["adv"][n] * k
def ckeys(x, y, kw, kh, step, F=None, held=(2, 6)):      # the eight chord keys: types over extensions, names above and below
    for i in range(8):
        col, row = i % 4, i // 4; c = VI if row == 0 else OR; on = i in held; kx = x + col * step; ky = y + 9 + row * (kh + 2)
        fillr(kx, ky, kw, kh, c if on else fade(c, 0.32))
        if on: box(kx, ky, kw, kh, INK)
        ctext(kx, y if row == 0 else y + 12 + 2 * kh + 2, kw, (QK + EK)[i], (c if on else DIM), F)
def tonic(x, y, kw, kh, sel=0, F=None):                  # the key's root: one octave as a piano
    for i, n in enumerate(["C#", "D#", None, "F#", "G#", "A#"]):
        if n: fillr(x + i * (kw + 1) + (kw + 1) // 2 + 1, y, kw - 2, kh, OFF); ctext(x + i * (kw + 1) + (kw + 1) // 2 + 1, y + ((kh - 7) >> 1), kw - 2, n, DIM, F)
    for i, n in enumerate("CDEFGAB"):
        on = i == sel; fillr(x + i * (kw + 1), y + kh + 2, kw, kh, MIDI if on else GREY); ctext(x + i * (kw + 1), y + kh + 2 + ((kh - 7) >> 1), kw, n, PAPER if on else INK, F)
def cpads(x, y, pw, ph, step, F=None, play=2, nums=False):           # the eight chord pads, four over four
    for i, n in enumerate(CRPADS):
        px_, py_ = x + (i % 4) * step, y + (i // 4) * (ph + 2)
        if n is None: fillr(px_, py_, pw, ph, WELL); box(px_, py_, pw, ph, OFF)
        else: fillr(px_, py_, pw, ph, TE if i == play else fade(TE, 0.32)); ctext(px_, py_ + ((ph - 7) >> 1), pw, str(i + 1) if nums else n, PAPER if i == play else TE, F)
def choral(x, y, me=False, big=False):
    def body(bx, by, bw):
        sx = bx + 3; section(sx, by + 3, 116, "CHORD", MIDI); ckeys(sx, by + 14, 28, 24, 29)
        kc(sx, by + 90, "VOICING", 0.5, "0", 38); kc(sx + 38, by + 90, "BASS", 0.5, "0 OCT", 38)
        button(sx + 82, by + 96, 34, 10, "BASS", True, MIDI); button(sx + 82, by + 109, 34, 10, "LOCK", True, MIDI)
        kx = sx + 125; section(kx, by + 3, 100, "KEY", MIDI); button(kx + 24, by + 2, 18, 9, "ON", True, MIDI); brow(kx + 54, by + 2, ["MAJ", "MIN"], 0, MIDI, 22, 9)
        well(kx, by + 14, 100, 38, MIDI); btext(kx + 5, by + 18, "FMAJ7", INK, SILKF, 2); text(kx + 5, by + 32, "F3 A3 C4 E4", DIM)
        keys(kx + 2, by + 42, 24, 4, 8, (), MIDI, 0)
        for n, c in ((5, VI), (9, VI), (12, VI), (16, OR)): rect(kx + 2 + n * 4, by + 42, 3, 8, c)
        tonic(kx + 1, by + 56, 13, 11)
        text(kx, by + 86, "PADS", DIM); text(kx + 100 - tw("BANK 1"), by + 86, "BANK 1", TE); cpads(kx, by + 96, 24, 13, 25.34, None, 2, True)
        px0 = kx + 109; section(px0, by + 3, 154, "PERFORM", MIDI); button(px0 + 134, by + 2, 20, 9, "ON", True, MIDI)
        for i, l in enumerate(["STRUM", "SLOP", "ARP", "PATTERN", "HARP"]): button(px0, by + 15 + i * 13, 44, 11, l, i == 2, MIDI)
        for i, (l, v, t) in enumerate([("DIV", 0.55, "1/8"), ("ORDER", 0, "UP"), ("RANGE", 0.33, "2"), ("GATE", 0.55, "70 %"), ("SWING", 0, "50 %"), ("CHANCE", 1, "100 %")]):
            kc(px0 + 48 + (i % 3) * 35, by + 14 + (i // 3) * 37, l, v, t, 35)
        button(px0 + 50, by + 90, 50, 10, "HOLD", True, MIDI); button(px0 + 102, by + 90, 50, 10, "RETRIG", True, MIDI)
        G.FG = MIDI; num(px0, by + 106, "STYLE", "SIMPLE"); num(px0 + 46, by + 106, "EXT", "ADD NOTE"); num(px0 + 110, by + 106, "SECRET", "OFF")
    return device(x, y, 406, "CHORALROOT", body, MIDI, me, "note", ("CLOSE" if big else "EXPAND",))
def rake(x, y, me=False, big=False):
    def body(bx, by, bw):
        well(bx, by, 104, 104, MIDI); cx, cy = bx + 52, by + 52
        circ(cx, cy, 42, GREY); circ(cx, cy, 42, fade(MIDI, 0.6), 0.2, 1.0, 3)
        ring(cx, cy, 42, 12, range(12), (), INK, 1); rect(cx + 34, cy - 24, 5, 5, MIDI)
        text(bx, by + 108, "STYLE", DIM); text(bx + 30, by + 108, "UP", MIDI); text(bx + 56, by + 108, "LATCH", DIM); text(bx + 86, by + 108, "ON", MIDI)
        sx = bx + 110
        for i, l in enumerate(["STRUM", "WALL", "CHIMES", "WIND"]): button(sx + (i % 2) * 37, by + (i // 2) * 12, 35, 10, l, i == 0, MIDI)
        kc(sx - 1, by + 28, "RANGE", 0.33, "2"); kc(sx + 37, by + 28, "FRICT", 0.15, "15 %"); kc(sx - 1, by + 66, "GATE", 0.35, "350MS"); kc(sx + 37, by + 66, "LFO", 0, "OFF")
        text(sx, by + 108, "QUANT", DIM); text(sx + 34, by + 108, "1/16", MIDI)
    return device(x, y, 196, "RAKE", body, MIDI, me, "note", ("CLOSE" if big else "EXPAND",))
VO = [("KICK", (0, 6, 12, 16, 22, 28), (3,)), ("SNARE", (8, 24), (14, 30)), ("HAT", (0, 4, 8, 12, 16, 20, 24, 28), (2, 26)), ("PERC", (5, 13, 21), ())]
def griii(x, y, me=False, big=False):
    def body(bx, by, bw):
        for i, (n, on, fa) in enumerate(VO):
            vx = bx + i * 48; well(vx, by, 46, 46, INK if i == 0 else MIDI); ring(vx + 23, by + 23, 18, 32, on, fa, MIDI, 1, 12)
            kc(vx + 4, by + 50, n, [0.5, 0.3, 0.7, 0.25][i], str([128, 76, 180, 64][i]))
        mx = bx + 196; well(mx, by, 46, 46, MIDI)
        for k in range(1, 5): rect(mx + k * 9, by + 1, 1, 44, OFF); rect(mx + 1, by + k * 9, 44, 1, OFF)
        rect(mx + 26, by + 15, 5, 5, INK); ctext(mx, by + 50, 46, "MAP", DIM); ctext(mx, by + 60, 46, "X128 Y90", MIDI)
        brow(bx, by + 88, ["MAPS", "EUCLID"], 0, MIDI); button(bx + 76, by + 88, 28, 10, "FILL", False, MIDI); button(bx + 106, by + 88, 32, 10, "DROP", False, MIDI); text(bx + 146, by + 90, "SCENE A", DIM)
        for i, (l, v, t) in enumerate([("CHAOS", 0.1, "12"), ("SWING", 0, "0 %"), ("HUMAN", 0.2, "20 %"), ("SCENE", 0, "A"), ("DROP", 0, "0")]): kc(bx + i * 48, by + 102, l, v, t, 46)
    return device(x, y, 254, "GRIII", body, MIDI, me, "note", ("CLOSE" if big else "EXPAND",))
def head(x, y, w, name, sub):
    icon(x + 2, y + 4, "note", G.FG); text(x + 12, y + 4, name + "  " + sub, INK, SANS); hbtn(x + w - 36, y + 2, 34, "CLOSE")
def vals(x, y, items, c, step=70):
    for i, (l, v) in enumerate(items): text(x + i * step, y, l, DIM, SANS); text(x + i * step, y + 10, v, c, SANS)
def rakebig(x, y, w, h):
    G.FG = MIDI; head(x, y, w, "RAKE", "A MINOR 7, UP, 2 OCTAVES"); cx, cy, r = x + w // 2, y + 108, 84
    rect(x, y + 16, w, h - 44, fade(MIDI, 0.12)); circ(cx, cy, r, GREY, th=2); circ(cx, cy, r, fade(MIDI, 0.7), 0.35, 1.25, 5)
    names = ["A2", "C3", "E3", "G3", "A3", "C4", "E4", "G4"]
    for i in range(8):
        a = i / 8 * math.tau - math.pi / 2; px_, py_ = cx + r * math.cos(a), cy + r * math.sin(a)
        fillr(px_ - 4, py_ - 4, 9, 9, INK); ctext(cx + (r + 16) * math.cos(a) - 10, cy + (r + 16) * math.sin(a) - 3, 20, names[i], DIM, SANS)
    a = 1.25 - math.pi / 2; fillr(cx + r * math.cos(a) - 5, cy + r * math.sin(a) - 5, 11, 11, MIDI)
    ctext(cx - 40, cy - 8, 80, "DRAG ROUND", GREY, SANS); ctext(cx - 40, cy + 2, 80, "TO STRUM", GREY, SANS)
    brow(x + 2, y + h - 22, ["STRUM", "WALL", "CHIMES", "WIND"], 0, MIDI, 44)
    vals(x + 200, y + h - 24, [("STYLE", "UP"), ("RANGE", "2"), ("FRICTION", "15 %"), ("GATE", "350 MS"), ("PICK SPEED", "4.2"), ("QUANTIZE", "1/16  100 %"), ("LFO", "OFF")], MIDI, 84)
def griiibig(x, y, w, h):
    G.FG = MIDI; head(x, y, w, "GRIII", "MAPS"); cw = 150
    for i, (n, on, fa) in enumerate(VO):
        vx = x + 6 + i * cw; rect(vx, y + 18, cw - 8, 150, fade(MIDI, 0.12)); box(vx, y + 18, cw - 8, 150, INK if i == 0 else fade(MIDI, 0.45))
        ring(vx + 71, y + 78, 50, 32, on, fa, MIDI, 3, 12); ctext(vx, y + 74, cw - 8, n, INK, SANS)
        for (l, v), ox in zip([("NOTE", ["C1", "D1", "F#1", "C#1"][i]), ("RATE", "1/1"), ("LAYER", ["BD", "SD", "HH", "BD"][i]), ("VEL", "80-127")], (0, 30, 60, 96)): vals(vx + 5 + ox, y + 138, [(l, v)], MIDI)
    mx = x + 6 + 4 * cw; well(mx, y + 18, 150, 150, MIDI)
    for k in range(1, 5): rect(mx + k * 30, y + 19, 1, 148, OFF); rect(mx + 1, y + 18 + k * 30, 148, 1, OFF)
    fillr(mx + 84, y + 60, 9, 9, INK); text(mx + 4, y + 22, "MAP  X 128  Y 90", DIM, SANS)
    brow(x + 6, y + h - 22, ["MAPS", "EUCLID"], 0, MIDI, 44); button(x + 110, y + h - 22, 60, 10, "FILL (HOLD)", False, MIDI); button(x + 174, y + h - 22, 44, 10, "DROP", False, MIDI)
    text(x + 240, y + h - 20, "SCENE  A", DIM, SANS); rect(x + 290, y + h - 18, 160, 3, WELL); fillr(x + 300, y + h - 21, 9, 9, INK); text(x + 456, y + h - 20, "B", DIM, SANS)
    vals(x + 500, y + h - 24, [("CHAOS", "12"), ("SWING", "0 %"), ("HUMANIZE", "20 %")], MIDI, 64)
def choralbig(x, y, w, h):
    G.FG = MIDI; head(x, y, w, "CHORALROOT", "FMAJ7 IN C MAJOR"); gx = x + 8
    ckeys(gx, y + 20, 46, 44, 48, SANS)
    vx = x + 210; kc(vx, y + 26, "VOICING", 0.5, "0", 48, 27); kc(vx, y + 80, "BASS", 0.5, "0 OCT", 48, 19); button(vx + 2, y + 124, 44, 10, "BASS", True, MIDI)
    for i, (l, opts, on) in enumerate([("STYLE", ["SIMPLE", "ADVANCED", "FREE"], 0), ("EXT", ["ADD NOTE", "PLAY CHORD"], 0), ("SECRET", ["OFF", "SIMPLE", "ALL"], 0)]):
        text(gx, y + 144 + i * 13, l, DIM, SANS); brow(gx + 44, y + 142 + i * 13, opts, on, MIDI, 50, 11)
    button(vx + 2, y + 142, 44, 11, "LOCK", True, MIDI)
    cx = x + 282; well(cx, y + 20, 150, 62, MIDI); btext(cx + 8, y + 27, "FMAJ7", INK, SANS, 3); text(cx + 8, y + 56, "F3  A3  C4", VI, SANS); text(cx + 8 + tw("F3  A3  C4  ", SANS), y + 56, "E4", OR, SANS); text(cx + 8, y + 68, "BASS F1", MIDI, SANS)
    text(cx, y + 93, "KEY", DIM, SANS); button(cx + 24, y + 91, 22, 11, "ON", True, MIDI); brow(cx + 92, y + 91, ["MAJ", "MIN"], 0, MIDI, 28, 11)
    tonic(cx, y + 106, 20, 15, 0, SANS)
    vals(cx, y + 150, [("6TH", "AS PLAYED"), ("CHANCE", "100 %")], MIDI, 76)
    qx = cx + 170; text(qx, y + 20, "CHORD PADS", DIM, SANS); cpads(qx, y + 30, 40, 26, 42, SANS)
    text(qx, y + 93, "BANK", DIM, SANS); brow(qx, y + 104, [str(i + 1) for i in range(8)], 0, TE, 20, 11)
    rx = x + 640; text(rx, y + 20, "PERFORM", DIM, SANS); button(rx + 52, y + 18, 22, 11, "ON", True, MIDI)
    rows = [("STRUM", 36, [("RATE", "40 MS"), ("DIR", "UP"), ("RANGE", "1")]), ("SLOP", 58, [("RATE", "40 MS"), ("DIR", "UP"), ("RANGE", "1"), ("AMOUNT", "30 %")]),
            ("ARP", 80, [("DIV", "1/8"), ("ORDER", "UP"), ("RANGE", "2"), ("GATE", "70 %"), ("SWING", "50 %"), ("HOLD", "ON"), ("RETRIG", "ON")]),
            ("PATTERN", 102, [("DIV", "1/8"), ("RANGE", "1"), ("GATE", "70 %"), ("ROTATE", "0"), ("SWING", "50 %"), ("RETRIG", "ON")]), ("HARP", 144, [("RATE", "8 MS"), ("DIR", "UP"), ("RANGE", "3"), ("GATE", "100 %")])]
    for n, ry, items in rows:
        on = n == "ARP"
        if on: rect(rx - 4, y + ry - 3, 396, 23, fade(MIDI, 0.14))
        fillr(rx, y + ry + 1, 6, 6, MIDI if on else GREY); text(rx + 12, y + ry, n, INK if on else DIM, SANS)
        for i, (l, v) in enumerate(items): text(rx + 70 + i * 46, y + ry, l, DIM if on else GREY, SANS); text(rx + 70 + i * 46, y + ry + 10, v, MIDI if on else DIM, SANS)
    for i in range(12): button(rx + 70 + i * 23, y + 126, 21, 11, str(i + 1), i == 0, DIM)
    kx0, kw = x + 8, 14; keys(kx0, y + 188, 73, kw, 16, (), MIDI, 0)
    for n, c in ((17, MIDI), (41, VI), (45, VI), (48, VI), (52, OR)): rect(kx0 + n * kw, y + 188, kw - 1, 16, c)
    rect(kx0 + 17 * kw, y + 206, kw - 1, 2, MIDI); rect(kx0 + 41 * kw, y + 206, 12 * kw - 1, 2, VI)
    for o in range(7): text(kx0 + o * 12 * kw, y + 211, "C" + str(o), DIM, SANS)
def monitorbig(x, y, w, h):
    G.FG = MIDI; head(x, y, w, "MONITOR", "LAST 64"); hbtn(x + w - 80, y + 2, 40, "CLEAR")
    cols = [("TIME", 0), ("NOTE", 70), ("NUMBER", 120), ("VELOCITY", 180), ("LENGTH", 250), ("FROM", 320)]
    for l, cx in cols: text(x + 6 + cx, y + 20, l, DIM, SANS)
    rows = [("3.2.48", "D 3", "62", "96", "1/8", "ARP"), ("3.2.00", "A 3", "69", "96", "1/8", "ARP"), ("3.1.48", "F 3", "65", "96", "1/8", "ARP"), ("3.1.00", "D 3", "62", "96", "1/8", "ARP"), ("3.1.00", "F 2", "53", "110", "HELD", "PAD"), ("2.4.48", "A 3", "69", "96", "1/8", "ARP"), ("2.4.00", "F 3", "65", "96", "1/8", "ARP")]
    for j in range(15):
        r = rows[j % 7]; yy = y + 32 + j * 10
        if j == 0: rect(x + 2, yy - 1, 420, 9, OFF)
        for (l, cx), v in zip(cols, r): text(x + 6 + cx, yy, v, INK if j == 0 else DIM, SANS)
    text(x + 460, y + 20, "SOUNDING NOW", DIM, SANS); keys(x + 460, y + 32, 60, 6, 40, (17, 26, 29, 33), INK)
    vals(x + 460, y + 90, [("NOTES A SECOND", "8"), ("SHOW", "NOTES"), ("HOLD", "OFF")], MIDI, 110)
