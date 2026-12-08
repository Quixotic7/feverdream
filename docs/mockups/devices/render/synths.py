# The four synths and ZONES in the rack, their large views, and the side bar's modulators and macros.
from perf import *
V, O, Y, GN, PK = PAL[5], PAL[0], PAL[1], PAL[2], PAL[6]
def saw(u): return (u * 3) % 1
def sq(u): return 0.9 if (u * 3) % 1 < 0.4 else 0.1
def tri(u): return abs(((u * 3) % 1) * 2 - 1)
def sin_(u): return 0.5 + 0.45 * math.sin(u * math.tau * 3)
def lp(cut, res): return lambda u: (0.55 + res * 0.4 * math.exp(-((u - cut) * 14) ** 2)) * (1 if u < cut else max(0, 1 - (u - cut) * 5))
def adsr(x, y, w, h, c, a=0.12, d=0.3, s=0.5, r=0.8):
    path([(x + 2, y + h - 2), (x + 2 + w * a, y + 3), (x + 2 + w * d, y + h - 2 - (h - 5) * s), (x + w * r, y + h - 2 - (h - 5) * s), (x + w - 3, y + h - 2)], c, y + h - 1)
def kr(x, y, items, cw=37, **k):
    for i, (l, v, t) in enumerate(items): kc(x + i * cw, y, l, v, t, cw, **k)
def june(x, y, me=True, mapping=False):
    def body(bx, by, bw):
        sx = bx + 3; section(sx, by + 3, 150, "DCO", DEV); well(sx, by + 13, 150, 40, DEV)
        curve(sx + 1, by + 14, 148, 38, lambda u: 0.15 + 0.5 * saw(u) + (0.3 if (u * 3) % 1 < 0.35 else 0), DEV)
        brow(sx, by + 57, ["PULSE", "SAW"], 0, DEV); button(sx + 34, by + 57, 26, 10, "SAW", True, DEV); brow(sx + 96, by + 57, ["16'", "8'", "4'"], 1, DEV)
        kc(sx, by + 72, "PWM", 0.5, "50 %", 37); kc(sx + 37, by + 72, "SUB", 0.5, "50 %", 37); kc(sx + 74, by + 72, "NOISE", 0, "0 %", 37); kc(sx + 111, by + 72, "LFO", 0.1, "10 %", 37)
        text(sx, by + 112, "PWM BY", DIM); brow(sx + 36, by + 110, ["LFO", "ENV", "MAN"], 0, DEV)
        sx += 159; section(sx, by + 3, 130, "VCF", O); well(sx, by + 13, 130, 40, O); curve(sx + 1, by + 14, 128, 38, lp(0.55, 0.6), O)
        text(sx + 3, by + 15, "1.2 KHZ", INK)
        kc(sx, by + 58, "FREQ", 0.55, "1.2 K", 43, bd=(0.55, 0.8, GN, 0.68) if mapping else None, lit=mapping); kc(sx + 43, by + 58, "RES", 0.6, "60 %", 43, lit=mapping); kc(sx + 86, by + 58, "ENV", 0.7, "+40 %", 43, lit=mapping)
        kc(sx, by + 96, "LFO", 0.1, "10 %", 43, lit=mapping); kc(sx + 43, by + 96, "KEY", 0.5, "50 %", 43, lit=mapping); text(sx + 90, by + 96, "HPF", DIM); brow(sx + 88, by + 108, ["0", "1", "2", "3"], 1, O, 10)
        sx += 139; section(sx, by + 3, 104, "ENV", Y); well(sx, by + 13, 104, 40, Y); adsr(sx, by + 13, 104, 40, Y)
        kr(sx, by + 58, [("A", 0.1, "5 MS"), ("D", 0.4, "300"), ("S", 0.5, "50 %"), ("R", 0.6, "800")], 26)
        text(sx, by + 100, "VCA", DIM); brow(sx + 22, by + 98, ["ENV", "GATE"], 0, Y)
        sx += 113; section(sx, by + 3, 44, "LFO", GN); kc(sx + 3, by + 14, "RATE", 0.45, "4 HZ"); kc(sx + 3, by + 52, "DELAY", 0.2, "0.3 S")
        sx += 53; section(sx, by + 3, 46, "CHORUS", PK); fillr(sx, by + 16, 22, 26, PK); ctext(sx, by + 26, 22, "I", PAPER); fillr(sx + 24, by + 16, 22, 26, OFF); ctext(sx + 24, by + 26, 22, "II", PK)
        kc(sx + 4, by + 52, "HISS", 0.2, "20 %")
        sx += 55; section(sx, by + 3, 144, "PLAY", V); text(sx, by + 15, "ASSIGN", DIM); brow(sx, by + 25, ["POLY 1", "POLY 2", "UNISON"], 0, V)
        kr(sx, by + 44, [("PORTA", 0, "OFF"), ("BEND", 0.17, "2 ST"), ("BEND VCF", 0, "0 %")], 48)
        kr(sx, by + 82, [("MOD LFO", 0.3, "30 %"), ("VEL", 0, "0 %"), ("LEVEL", 0.5, "0 DB")], 48)
    return device(x, y, 701, "JUNE > BRASS PAD", body, DEV, me, "wave", ("PRESETS",))
# ---- QUARTET's patch side: every module's patch points, after the way the Matriarch is patched
# a module: title, colour, rows (name, is an output), column heads (name, is an output or "knob"), and which cells hold a socket
PM = [("KEYS", DIM, [("PITCH", 1), ("GATE", 1), ("VEL", 1), ("PRESS", 1)], [("", 0)], None),
      ("LFO 1", V, [("RATE", 0), ("SYNC", 0), ("WAVE", 1), ("S&H", 1), ("NOISE", 1)], [("", 0)], None),
      ("OSCILLATORS", DEV, [("PITCH", 0), ("LIN FM", 0), ("PWM", 0), ("WAVE", 1)], [("1", 0), ("2", 0), ("3", 0), ("4", 0)], None),
      ("MIXER", GN, [("OSC 1", 0), ("OSC 2", 0), ("OSC 3", 0), ("OSC 4", 0), ("NOISE", 0)], [("IN", 0), ("OUT", 1)], {(r, 1) for r in range(1, 5)}),
      ("FILTERS", O, [("IN", 0), ("CUT", 0), ("AMT", 0), ("OUT", 1)], [("1", 0), ("2", 0)], {(2, 1)}),
      ("ENVELOPES", Y, [("TRIG", 0), ("ENV", 1), ("END", 1)], [("FILT", 0), ("AMP", 0)], None),
      ("OUTPUT", GN, [("IN", 0), ("CV", 0)], [("1", 0), ("2", 0)], None),
      ("DELAY", PK, [("IN", 0), ("TIME", 0), ("FB", 0), ("MIX", 0)], [("1", 0), ("2", 0)], {(3, 1)}),
      ("ATTENUATORS", V, [("ATT 1", 0), ("ATT 2", 0), ("ATT 3", 0)], [("AMT", "knob"), ("IN", 0), ("CV", 0), ("OUT", 1)], None),
      ("LFO 2", V, [("RATE", 0), ("TRI", 1), ("SQR", 1)], [("", 0)], None)]
ATTV = [(0.2, "-60"), (0.5, "0"), (0.5, "0")]
CABLES = [("LFO 1.2.0", "FILTERS.1.0", V, "LFO 1 WAVE", "CUT 1", "60 %"), ("OSCILLATORS.3.1", "OSCILLATORS.1.0", GN, "OSC 2 WAVE", "OSC 1 LIN FM", "25 %"),
          ("ENVELOPES.1.0", "ATTENUATORS.0.1", O, "FILTER ENV", "ATT 1 IN", "100 %"), ("ATTENUATORS.0.3", "OSCILLATORS.2.2", O, "ATT 1 OUT", "OSC 3 PWM", "100 %"),
          ("LFO 1.3.0", "DELAY.1.0", PK, "LFO 1 S&H", "DELAY TIME 1", "100 %")]
NORMALS = [("KEYS.0.0", "OSCILLATORS.0.0"), ("OSCILLATORS.0.0", "OSCILLATORS.0.1"), ("OSCILLATORS.0.1", "OSCILLATORS.0.2"), ("OSCILLATORS.0.2", "OSCILLATORS.0.3"),
           ("OSCILLATORS.3.0", "MIXER.0.0"), ("OSCILLATORS.3.1", "MIXER.1.0"), ("OSCILLATORS.3.2", "MIXER.2.0"), ("OSCILLATORS.3.3", "MIXER.3.0"), ("LFO 1.4.0", "MIXER.4.0"),
           ("MIXER.0.1", "FILTERS.0.0"), ("MIXER.0.1", "FILTERS.0.1"), ("FILTERS.1.0", "FILTERS.1.1"), ("FILTERS.3.0", "OUTPUT.0.0"), ("FILTERS.3.1", "OUTPUT.0.1"),
           ("KEYS.1.0", "ENVELOPES.0.0"), ("KEYS.1.0", "ENVELOPES.0.1"), ("ENVELOPES.1.1", "OUTPUT.1.0"), ("ENVELOPES.1.1", "OUTPUT.1.1"), ("DELAY.2.0", "DELAY.2.1")]
def sock(cx, cy, out, big):
    if big: circ(cx, cy, 5, INK if out else DIM, th=2); rect(cx - 2, cy - 2, 5, 5, INK if out else WELL)
    else: rect(cx - 3, cy - 3, 7, 7, INK if out else DIM); rect(cx - 2, cy - 2, 5, 5, WELL); rect(cx - 1, cy - 1, 3, 3, INK if out else WELL)
def olabel(x, y, s, out, F):                             # an output's name is on a filled chip, as outputs are marked on the instrument
    if out and s: fillr(x - 2, y - 1, tw(s, F) + 4, 9, DIM); text(x, y, s, PAPER, F)
    else: text(x, y, s, DIM, F)
def patchside(x, y, big, hh, layer=2):
    """the modules from x. layer 0: the sections alone; 1: names, sockets and knobs alone (over the cables); 2: both. Returns each socket's place."""
    F = SANS if big else SILKF; rs, cs0, top, hd, gap, sw = (28, 31, 50, 30, 15, 11) if big else (19, 22, 33, 15, 16, 7); P = {}
    def lab(lx, ly, t, out):
        if not t: return
        if out: fillr(lx - 2, ly - 1, tw(t, F) + 4, 9, DIM); text(lx, ly, t, PAPER, F)
        else: rect(lx - 1, ly - 1, tw(t, F) + 2, 9, PAPER); text(lx, ly, t, DIM, F)
    for title, col, rows, heads, skip in PM:
        lw = max(tw(r[0], F) for r in rows); pad = 9 if big else 6; gx = x + lw + pad
        cs = max(cs0, max(tw(h[0], F) for h in heads) + (8 if big else 6))
        w = max(lw + pad + len(heads) * cs - (cs - sw), tw(title, F) + 2)
        if layer != 1: section(x, y, w, title, col, hh)
        G.FG = col; cx0 = [gx + i * cs + sw // 2 for i in range(len(heads))]
        for r, (rn, ro) in enumerate(rows):
            cy = y + top + r * rs
            for c, (hn, ho) in enumerate(heads):
                if (skip and (r, c) in skip) or ho == "knob": continue
                P["%s.%d.%d" % (title, r, c)] = (cx0[c], cy)
        if layer != 0:
            for i, (hn, ho) in enumerate(heads): lab(cx0[i] - tw(hn, F) // 2, y + hd, hn, ho == 1)
            for r, (rn, ro) in enumerate(rows):
                cy = y + top + r * rs; lab(x, cy - 3, rn, ro == 1)
                for c, (hn, ho) in enumerate(heads):
                    if skip and (r, c) in skip: continue
                    if ho == "knob": n = 19 if big else 13; rect(cx0[c] - n // 2 - 1, cy - n // 2 - 1, n + 2, n + 2, PAPER); knob(cx0[c] - n // 2, cy - n // 2, ATTV[r][0], col, n)
                    else: sock(cx0[c], cy, ro == 1 or ho == 1, big)
        x += w + gap
    return P
def cable(p0, p1, c, sag, th=2):
    prev = None; n = 96
    for k in range(n + 1):
        t = k / n; px_, py_ = p0[0] + (p1[0] - p0[0]) * t, p0[1] + (p1[1] - p0[1]) * t + sag * math.sin(t * math.pi) ** 0.3
        if prev:
            for d in range(th): line(prev[0], prev[1] + d, px_, py_ + d, c)
        prev = (px_, py_)
def plugs(P, big):
    for p0, p1, c, a, b2, d in CABLES:
        for p in (P[p0], P[p1]): fillr(p[0] - 2, p[1] - 2, 5, 5, c)
def patched(x, y, big, hh, sag, th, normals=False):     # sections, then what is joined inside, then cables, then names and sockets over them
    P = patchside(x, y, big, hh, 0)
    if normals:
        for a, b in NORMALS: dotted(P[a], P[b], GREY)
    for p0, p1, c, a, b2, d in CABLES: cable(P[p0], P[p1], c, sag, th)
    patchside(x, y, big, hh, 1); plugs(P, big)
def dotted(p0, p1, c):
    n = int(max(abs(p1[0] - p0[0]), abs(p1[1] - p0[1])) / 3)
    for k in range(1, n): rect(round(p0[0] + (p1[0] - p0[0]) * k / n), round(p0[1] + (p1[1] - p0[1]) * k / n), 1, 1, c)
def quartet(x, y, me=True, big=False, flip=False):
    def front(bx, by, bw):
        sx = bx + 3; section(sx, by + 3, 150, "OSCILLATORS", DEV)
        for i, (f, n) in enumerate([(saw, "SAW"), (saw, "SAW"), (sq, "SQR"), (tri, "TRI")]):
            ox = sx + i * 38; well(ox, by + 13, 36, 24, DEV); curve(ox + 1, by + 14, 34, 22, f, DEV, False); button(ox, by + 40, 36, 10, n, False, DEV); ctext(ox, by + 53, 36, ["16'", "8'", "8'", "4'"][i], INK)
            if i: kc(ox - 1, by + 64, "TUNE", 0.5 + i * 0.02, "+" + str(i * 4) + " CT")
            else: text(ox, by + 66, "SYNC", DIM); button(ox, by + 76, 34, 10, "2 > 1", True, DEV)
        text(sx, by + 106, "MODE", DIM); brow(sx + 30, by + 104, ["MONO", "DUO", "PARA"], 2, DEV)
        sx += 159; section(sx, by + 3, 70, "MIX", GN)
        for i, l in enumerate(["1", "2", "3", "4", "N"]):
            fx = sx + 4 + i * 13; rect(fx + 2, by + 16, 3, 60, WELL); fillr(fx - 1, by + 16 + [14, 20, 30, 44, 56][i], 9, 4, INK); text(fx + 1, by + 80, l, DIM)
        sx += 79; section(sx, by + 3, 122, "FILTERS", O); well(sx, by + 13, 122, 40, O); curve(sx + 1, by + 14, 120, 38, lp(0.45, 0.5), O); curve(sx + 1, by + 14, 120, 38, lp(0.68, 0.5), Y, False)
        kr(sx, by + 58, [("CUTOFF", 0.45, "800 HZ"), ("SPACE", 0.6, "+7 ST"), ("RES", 0.5, "50 %")], 41); brow(sx, by + 98, ["SERIES", "PAR", "STEREO"], 2, O)
        sx += 131; section(sx, by + 3, 84, "ENVELOPES", Y); text(sx, by + 14, "FILTER", DIM); well(sx, by + 23, 84, 34, Y); adsr(sx, by + 23, 84, 34, Y, 0.05, 0.3, 0.3, 0.7)
        text(sx, by + 62, "AMP", DIM); well(sx, by + 71, 84, 34, Y); adsr(sx, by + 71, 84, 34, Y, 0.1, 0.25, 0.8, 0.8)
        sx += 93; section(sx, by + 3, 76, "DELAY", PK); kr(sx, by + 14, [("TIME", 0.4, "1/8 D"), ("SPACE", 0.3, "+12 MS")], 38); kr(sx, by + 52, [("FDBK", 0.45, "45 %"), ("MIX", 0.25, "25 %")], 38); button(sx, by + 92, 30, 10, "SYNC", True, PK)
        sx += 85; section(sx, by + 3, 76, "LFO 1", V); well(sx, by + 13, 76, 22, V); curve(sx + 1, by + 14, 74, 20, sin_, V, False); kr(sx, by + 40, [("RATE", 0.4, "4 HZ"), ("WAVE", 0, "SINE")], 38)
        kr(sx, by + 78, [("PITCH", 0, "0"), ("CUT", 0.3, "30 %")], 38)
        sx += 85; section(sx, by + 3, 92, "PATCH  5 OF 16", V)
        for i, (p0, p1, c, a, b2, d) in enumerate(CABLES):
            yy = by + 15 + i * 22; fillr(sx, yy, 92, 20, OFF); rect(sx, yy, 2, 20, c); text(sx + 5, yy + 2, a, c); text(sx + 5, yy + 11, "> " + b2, INK)
    def back(bx, by, bw):
        patched(bx + 3, by + 3, False, 128, 9, 1)
    return device(x, y, 744, "QUARTET > INIT" + ("  PATCH SIDE" if flip else ""), back if flip else front, DEV, me, "wave", ("CLOSE" if big else "EXPAND", "FRONT" if flip else "FLIP", "PRESETS"))
def quartetbig(x, y, w, h):
    G.FG = V; head(x, y, w, "QUARTET", "PATCH SIDE, 5 OF 16 CABLES")
    patched(x + 8, y + 22, True, 168, 14, 2, True)
    xx = x + 5
    for i, (p0, p1, c, a, b2, d) in enumerate(CABLES):
        s2 = "%s > %s" % (a, b2); cw = tw(s2, SANS) + tw(d, SANS) + 22
        fillr(xx, y + h - 23, cw, 13, OFF); rect(xx, y + h - 23, 3, 13, c); text(xx + 7, y + h - 20, s2, INK, SANS); text(xx + cw - 4 - tw(d, SANS), y + h - 20, d, c, SANS); xx += cw + 6
def wtable(x, y, w, h, c, pos=0.4, n=10):
    for k in range(n):
        f = k / (n - 1); ox, oy = x + 4 + k * 3, y + h - 6 - k * 3; col = INK if abs(f - pos) < 0.06 else fade(c, 0.35 + 0.4 * f); prev = None
        for i in range(w - 8 - n * 3):
            u = i / (w - 8 - n * 3); v = math.sin(u * math.tau) * (1 - f) + math.sin(u * math.tau * (1 + round(f * 5))) * f * 0.8; yy = oy - (h - 12 - n * 3) / 2 * (1 + v) * 0.5
            if prev is not None: line(ox + i - 1, prev, ox + i, yy, col)
            prev = yy
def waves(x, y, me=True, big=False):
    def body(bx, by, bw):
        sx = bx + 3
        for nm, c, pos in (("OSC A", DEV, 0.4), ("OSC B", V, 0.7)):
            section(sx, by + 3, 150, nm, c); well(sx, by + 13, 150, 50, c); wtable(sx, by + 13, 150, 50, c, pos)
            text(sx, by + 66, "FORMANT SWEEP" if c == DEV else "FOLDED SINE", INK); text(sx + 126, by + 66, "BEND" if c == DEV else "FM", c)
            kr(sx, by + 78, [("POS", pos, str(round(pos * 100))), ("WARP", 0.3, "30 %"), ("UNISON", 0.5, "3"), ("DETUNE", 0.2, "12 CT")], 37)
            text(sx, by + 118, "OCT 0  SEMI 0  FINE +3", DIM); sx += 159
        section(sx, by + 3, 42, "MIX", GN); kc(sx + 2, by + 13, "A", 0.8, "80 %"); kc(sx + 2, by + 50, "B", 0.6, "60 %"); kc(sx + 2, by + 87, "SUB", 0.3, "30 %")
        sx += 51; section(sx, by + 3, 122, "FILTERS", O); well(sx, by + 13, 122, 40, O); curve(sx + 1, by + 14, 120, 38, lp(0.6, 0.4), O)
        brow(sx, by + 57, ["LOW", "BAND", "HIGH", "COMB"], 0, O); kr(sx, by + 72, [("CUTOFF", 0.6, "2.1 K"), ("RES", 0.4, "40 %"), ("DRIVE", 0.2, "20 %")], 41); text(sx, by + 112, "1 > 2 SERIES", DIM)
        sx += 131; section(sx, by + 3, 104, "ENVELOPES", Y); brow(sx, by + 13, ["AMP", "ENV 2", "ENV 3"], 0, Y); well(sx, by + 26, 104, 36, Y); adsr(sx, by + 26, 104, 36, Y)
        kr(sx, by + 66, [("A", 0.1, "5 MS"), ("D", 0.4, "300"), ("S", 0.5, "50 %"), ("R", 0.6, "800")], 26); text(sx, by + 106, "MATRIX 3 OF 8", DIM)
    return device(x, y, 692, "WAVES > GLASS", body, DEV, me, "wave", ("CLOSE" if big else "EXPAND", "PRESETS"))
def wavesbig(x, y, w, h):
    G.FG = DEV; head(x, y, w, "WAVES", "OSC A: FORMANT SWEEP, 64 FRAMES"); rect(x, y + 16, 600, h - 44, fade(DEV, 0.12))
    wtable(x + 10, y + 20, 560, h - 60, DEV, 0.4, 28)
    px0 = x + 612; text(px0, y + 20, "THE CYCLE BEING READ", DIM, SANS); well(px0, y + 30, 150, 50, DEV); curve(px0 + 1, y + 31, 148, 48, lambda u: 0.5 + 0.3 * math.sin(u * math.tau) + 0.15 * math.sin(u * math.tau * 3), DEV, False)
    text(px0, y + 88, "TABLES", DIM, SANS)
    for i, n in enumerate(["BASIC SHAPES", "FORMANT SWEEP", "PWM SWEEP", "FOLDED SINE", "FM SWEEP", "BIT PATTERNS", "YOURS: VOX 01"]):
        on = i == 1; rect(px0, y + 98 + i * 11, 150, 10, OFF if on else PAPER); text(px0 + 3, y + 99 + i * 11, n, INK if on else DIM, SANS)
    addslot(px0 + 170, y + 30, DEV, 50)
    vals(x + 4, y + h - 24, [("POSITION", "40"), ("WARP", "BEND 30 %"), ("UNISON", "3"), ("DETUNE", "12 CT"), ("FRAMES", "64"), ("OSC", "A")], DEV, 84); brow(x + 520, y + h - 22, ["OSC A", "OSC B"], 0, DEV, 40)
CH = ["AM", "B DIM", "C", "DM", "EM", "F", "G"]
def strings(x, y, w, h, c, hot=(1, 2, 4), amp=3):
    for s in range(6):
        yy = y + 6 + s * (h - 12) / 5
        for i in range(w - 4):
            d = round(amp * math.sin(i / (w - 4) * math.pi) * math.sin(i * 0.9 + s)) if s in hot else 0
            rect(x + 2 + i, yy + d, 1, 1 + (5 - s) // 3, INK if s in hot else c)
def strum(x, y, me=True, big=False):
    def body(bx, by, bw):
        sx = bx + 3; section(sx, by + 3, 214, "STRINGS", DEV); well(sx, by + 13, 214, 64, DEV); strings(sx, by + 13, 214, 64, DEV)
        for i, n in enumerate(CH): fillr(sx + i * 31, by + 81, 29, 14, DEV if i == 0 else OFF); ctext(sx + i * 31, by + 84, 29, n, PAPER if i == 0 else DEV)
        num(sx, by + 102, "TUNING", "STANDARD", DEV); num(sx + 70, by + 102, "CAPO", "0", DEV); num(sx + 110, by + 102, "SHAPE", "OPEN, FRET 0", DEV)
        sx += 223; section(sx, by + 3, 114, "STRING", GN); kr(sx, by + 14, [("DECAY", 0.6, "4 S"), ("DAMP", 0.3, "30 %"), ("STIFF", 0.2, "20 %")], 38); kr(sx, by + 52, [("SYMPATH", 0.25, "25 %")], 44)
        sx += 123; section(sx, by + 3, 76, "PICK", Y); kr(sx, by + 14, [("PLACE", 0.2, "BRIDGE"), ("HARD", 0.7, "70 %")], 38); text(sx, by + 54, "FORCE BY", DIM); brow(sx, by + 64, ["VEL", "PRESS"], 0, Y)
        sx += 85; section(sx, by + 3, 78, "BODY", O); brow(sx, by + 14, ["WOOD", "STEEL", "BOX"], 0, O, 24); kr(sx, by + 28, [("SIZE", 0.5, "MID"), ("AMP", 0, "OFF")], 38)
        sx += 85; section(sx, by + 3, 76, "STRUM", PK); kr(sx, by + 14, [("TIME", 0.2, "40 MS"), ("HUMAN", 0.15, "15 %")], 38); brow(sx, by + 54, ["DOWN", "UP", "ALT"], 2, PK)
    return device(x, y, 652, "STRUM > NYLON", body, DEV, me, "wave", ("CLOSE" if big else "EXPAND", "PRESETS"))
def strumbig(x, y, w, h):
    G.FG = DEV; head(x, y, w, "STRUM", "A MINOR, OPEN SHAPE"); nx, ny, nw, nh = x + 60, y + 30, 560, 130
    rect(nx, ny, nw, nh, fade(O, 0.22)); text(x + 4, y + 20, "THE NECK", DIM, SANS)
    for f in range(13):
        fx = nx + round(nw * (1 - 0.5 ** (f / 12)) * 2 * 0.98); rect(fx, ny, 2 if f else 4, nh, DIM if f else INK); ctext(fx - 10, ny + nh + 4, 20, str(f), DIM, SANS)
    for s, n in enumerate(["E", "B", "G", "D", "A", "E"]): text(x + 46, ny + 8 + s * 22, n, DIM, SANS)
    strings(nx, ny, nw, nh, DEV, (), 0)
    for s, f in ((1, 1), (2, 2), (3, 2)):
        fx = nx + round(nw * (1 - 0.5 ** ((f - 0.5) / 12)) * 2 * 0.98); fillr(fx - 5, ny + 4 + s * 23.6, 11, 11, INK); ctext(fx - 5, ny + 6 + s * 23.6, 11, str([0, 1, 3, 2][s]), PAPER, SANS)
    sx = x + 640; well(sx, ny, 200, nh, DEV); strings(sx, ny, 200, nh, DEV, (0, 1, 2, 3), 4); line(sx + 120, ny + 4, sx + 100, ny + 90, INK); fillr(sx + 96, ny + 86, 9, 9, INK)
    text(x + 4, y + h - 34, "CHORDS", DIM, SANS)
    for i, n in enumerate(CH): fillr(x + 60 + i * 44, y + h - 38, 42, 16, DEV if i == 0 else OFF); ctext(x + 60 + i * 44, y + h - 34, 42, n, PAPER if i == 0 else DEV, SANS)
    brow(x + 380, y + h - 36, ["MAJOR / MINOR", "7TH", "SUS / ADD"], 0, DEV, 70); vals(x + 640, y + h - 40, [("TUNING", "STANDARD"), ("CAPO", "0")], DEV, 80)
ZN = [("C2 P", 0, 12, 0, 60, 4), ("C2 F", 0, 12, 60, 127, 4), ("F3 P", 12, 30, 0, 45, 4), ("F3 MF", 12, 30, 45, 90, 4), ("F3 F", 12, 30, 90, 127, 4), ("C5 P", 30, 48, 0, 60, 4), ("C5 F", 30, 48, 60, 127, 4), ("BELL", 48, 61, 14, 127, 0), ("REL LO", 0, 30, 0, 14, 5), ("REL HI", 30, 61, 0, 14, 5)]
def zmap(x, y, w, h, names=False, F=None):
    for n, k0, k1, v0, v1, g in ZN:
        zx, zw, zy, zh = x + round(k0 / 61 * w), round((k1 - k0) / 61 * w), y + round((127 - v1) / 127 * h), round((v1 - v0) / 127 * h)
        if g != 5 or zh > 3: rect(zx + 1, zy + 1, zw - 1, zh - 1, PAL[g])
        if n == "F3 MF": box(zx, zy, zw + 1, zh + 1, INK)
        if names and zh > 12: text(zx + 4, zy + 4, n, PAPER, F)
def zones(x, y, me=True, big=False):
    def body(bx, by, bw):
        sx = bx + 3; section(sx, by + 3, 280, "ZONES  10", DEV); well(sx, by + 13, 280, 70, DEV); zmap(sx + 1, by + 14, 278, 68)
        keys(sx + 1, by + 85, 61, 278 / 61, 10, (), DEV)
        text(sx, by + 100, "GROUP", DIM); brow(sx + 34, by + 98, ["1", "2", "3 REL"], 0, PAL[4]); text(sx + 100, by + 100, "TRIGGER", DIM); text(sx + 146, by + 100, "VELOCITY", PAL[4]); text(sx + 200, by + 100, "XFADE 20 %", DIM)
        pass
        sx += 289; section(sx, by + 3, 104, "ZONE  F3 MF", PAL[4])
        for i, (l, v) in enumerate([("LOW", "C3"), ("HIGH", "F#4"), ("ROOT", "F3"), ("VEL", "45-90"), ("TUNE", "0 CT"), ("LEVEL", "0 DB"), ("WHEN", "ON PRESS"), ("LOOP", "ON")]): num(sx + (i % 2) * 54, by + 14 + (i // 2) * 22, l, v, PAL[4])
        sx += 113; section(sx, by + 3, 104, "AMP", Y); well(sx, by + 13, 104, 40, Y); adsr(sx, by + 13, 104, 40, Y); kr(sx, by + 58, [("A", 0.05, "2 MS"), ("D", 0.4, "300"), ("S", 0.7, "70 %"), ("R", 0.6, "800")], 26)
        sx += 113; section(sx, by + 3, 86, "FILTER", O); well(sx, by + 13, 86, 40, O); curve(sx + 1, by + 14, 84, 38, lp(0.7, 0.2), O); kr(sx, by + 58, [("FREQ", 0.7, "6 K"), ("RES", 0.2, "20 %")], 43); kr(sx, by + 96, [("ENV", 0.3, "30 %"), ("VOICES", 0.5, "8")], 43)
    return device(x, y, 628, "ZONES > GRAND", body, DEV, me, "bars", ("CLOSE" if big else "EXPAND", "PRESETS"))
def zonesbig(x, y, w, h):
    G.FG = DEV; head(x, y, w, "ZONES", "GRAND, 10 ZONES, 3 GROUPS"); mw, mh = 600, h - 78
    ex = brow(x + 4, y + 18, ["GROUP 1", "GROUP 2", "GROUP 3 RELEASE", "+"], 0, PAL[4]); text(ex + 14, y + 20, "TRIGGER", DIM, SANS); brow(ex + 60, y + 18, ["STACK", "VELOCITY", "ROUND ROBIN", "RANDOM", "CYCLE"], 1, PAL[4])
    well(x + 22, y + 32, mw, mh, DEV); zmap(x + 23, y + 33, mw - 2, mh - 2, True, SANS); text(x + 2, y + 34, "127", DIM, SANS); text(x + 10, y + 26 + mh, "1", DIM, SANS)
    keys(x + 23, y + 34 + mh, 61, (mw - 2) / 61, 16, (), DEV)
    for o in range(6): text(x + 24 + round(o * 12 * (mw - 2) / 61), y + 52 + mh, "C" + str(o + 1), DIM, SANS)
    sx = x + 640; text(sx, y + 34, "PIANO F3 MF", INK, SANS); well(sx, y + 46, 220, 50, PAL[4])
    curve(sx + 1, y + 47, 218, 48, lambda u: 0.5 + 0.45 * math.exp(-u * 3) * math.sin(u * 60), PAL[4], False); rect(sx + 140, y + 47, 1, 48, INK); rect(sx + 200, y + 47, 1, 48, INK)
    for i, (l, v) in enumerate([("LOW", "C3"), ("HIGH", "F#4"), ("ROOT", "F3"), ("TUNE", "0 CT"), ("VEL LOW", "45"), ("VEL HIGH", "90"), ("START", "0.000"), ("END", "4.812"), ("LOOP", "2.410"), ("TO", "3.600"), ("WHEN", "ON PRESS"), ("LEVEL", "0 DB")]):
        text(sx + (i % 4) * 56, y + 104 + (i // 4) * 22, l, DIM, SANS); text(sx + (i % 4) * 56, y + 114 + (i // 4) * 22, v, PAL[4], SANS)
    pass
# ---- the side bar: modulators and macros
def modbar(kind, mapping=False):
    def body(bx, by, bw):
        text(bx, by, "MODULATORS", TOP)
        for i, n in enumerate(["LFO", "ENV", "RND", "+", "+", "+", "+", "+"]):
            on = n.lower()[:3] == kind[:3]; yy = by + 12 + i * 14; fillr(bx, yy, 58, 12, OFF if not on else [GN, Y, PK][["lfo", "env", "rnd"].index(kind)])
            text(bx + 3, yy + 2, str(i + 1), PAPER if on else DIM); text(bx + 14, yy + 2, n, PAPER if on else INK if n != "+" else DIM)
        sx = bx + 68; c = {"lfo": GN, "env": Y, "rnd": PK}[kind]; nm = {"lfo": "1 LFO", "env": "2 ENVELOPE", "rnd": "3 RANDOM"}[kind]
        section(sx, by + 3, 150, nm, c); button(sx + 124, by + 1, 26, 10, "MAP", mapping, c); well(sx, by + 14, 150, 34, c)
        if kind == "lfo":
            curve(sx + 1, by + 15, 148, 32, lambda u: 0.5 + 0.45 * math.sin(u * math.tau * 2), c, False); fillr(sx + 52, by + 38, 5, 5, INK)
            brow(sx, by + 51, ["SIN", "TRI", "SAW", "RMP", "SQR", "S&H", "SMO"], 0, c, 20); kr(sx, by + 65, [("RATE", 0.4, "1/4"), ("DEPTH", 1, "100 %"), ("PHASE", 0, "0"), ("FADE", 0, "0 S")], 37)
            rows = [("VCF FREQ", "+35 %"), ("ARP GATE", "+20 %")]
        elif kind == "env":
            path([(sx + 3, by + 46), (sx + 22, by + 17), (sx + 48, by + 30), (sx + 96, by + 30), (sx + 146, by + 46)], c, by + 47)
            brow(sx, by + 51, ["ADSR", "AHR", "ADHSR"], 2, c); text(sx + 96, by + 53, "NOTE", c); kr(sx, by + 65, [("A", 0.2, "20 MS"), ("D", 0.35, "180"), ("H", 0.45, "400"), ("S", 0.55, "55 %"), ("R", 0.5, "600")], 30)
            rows = [("FILTER SPACE", "+50 %")]
        else:
            pv = None
            for i in range(148):
                v = [0.3, 0.8, 0.2, 0.65, 0.45, 0.9, 0.25, 0.6][i * 8 // 148]; yy = by + 46 - round(v * 30)
                if pv is not None: line(sx + i, pv, sx + 1 + i, yy, c)
                pv = yy
            brow(sx, by + 51, ["STEP", "GLIDE", "DRIFT", "NOTE"], 0, c); kr(sx, by + 65, [("RATE", 0.5, "1/8"), ("SMOOTH", 0, "0 %"), ("DEPTH", 0.8, "80 %"), ("SEED", 0, "NEW")], 37)
            rows = [("OSC A POS", "+60 %")]
        for i, (l, v) in enumerate(rows): text(sx, by + 104 + i * 10, l, DIM); text(sx + 150 - tw(v), by + 104 + i * 10, v, c)
    return body
def macbar(bx, by, bw):
    text(bx, by, "MACROS", TOP); button(bx + bw - 26, by - 1, 24, 10, "+ 8", False, TOP)
    for i, (l, v) in enumerate([("BRIGHT", 0.6), ("MOTION", 0.3), ("SPACE", 0.45), ("GRIT", 0.1), ("ATTACK", 0.05), ("RELEASE", 0.55), ("STRUM", 0.5), ("MACRO 8", 0)]):
        kc(bx + (i % 4) * 54, by + 16 + (i // 4) * 54, l, v, str(round(v * 100)), 52, 19, TOP)
    pass
