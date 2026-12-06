# The MIDI effects, each drawn at the height every device has.
from rack import *
GL = ["o", "o", "", "-", "o", "=", "R", "o", "^", "", "o", "-", "o", "o", "P", "2"]
TR = [0, 0, 7, 7, 0, 0, 12, 0, 0, -5, -5, 0, 3, 3, 0, -12]
def glyph(x, y, w, h, g, c):                           # a mod step's picture
    cx, cy = x + w // 2, y + h // 2
    if g == "o": fillr(cx - 2, cy - 2, 5, 5, c)
    elif g == "-": rect(x, cy - 1, w, 3, c)
    elif g == "=":
        for k in (-3, 0, 3): rect(cx - 3, cy + k - 1, 7, 2, c)
    elif g == "R": box(cx - 3, cy - 3, 7, 7, c); rect(cx - 1, cy - 1, 3, 3, c)
    elif g == "^": rect(cx, cy - 4, 1, 8, c); rect(cx - 1, cy - 3, 3, 1, c); rect(cx - 2, cy - 2, 5, 1, c)
    elif g == "P": rect(cx - 3, cy - 3, 7, 2, c); rect(cx - 3, cy + 2, 7, 2, c)
    elif g: ctext(x, cy - 3, w, g, c)
def arprows(x, y, cw, mh, th, c, at=4, mlen=12):
    for i in range(16):
        sx = x + i * cw; dead = i >= mlen
        fillr(sx, y, cw - 1, mh, INK if i == at else (WELL if dead else OFF if i % 4 else GREY)); glyph(sx, y, cw - 1, mh, GL[i], PAPER if i == at else fade(c, 0.4) if dead else c)
        rect(sx, y + mh + 2, cw - 1, th, WELL); mid = y + mh + 2 + th // 2; hh = round(abs(TR[i]) * th / 26)
        rect(sx + 1, mid - hh if TR[i] > 0 else mid, cw - 3, max(1, hh), INK if i == at else c)
def monitor(x, y, me=False):
    def body(bx, by, bw):
        well(bx, by, bw, 76, MIDI)
        for i, (n, v) in enumerate([("D3", "96"), ("A3", "96"), ("F3", "96"), ("D3", "96"), ("F2", "110"), ("D3", "96"), ("A3", "90")]):
            text(bx + 4, by + 4 + i * 10, n, INK if i == 0 else DIM); text(bx + bw - 5 - tw(v), by + 4 + i * 10, v, INK if i == 0 else DIM)
        keys(bx, by + 82, 29, 4, 14, (2, 9, 5), INK)
        brow(bx, by + 104, ["NOTES", "ALL"], 0, MIDI); button(bx, by + 118, 30, 10, "HOLD", False, MIDI)
    return device(x, y, 146, "MONITOR", body, MIDI, me, "note", ("EXPAND",))
def arp(x, y, me=False, big=False):
    def body(bx, by, bw):
        section(bx + 3, by + 3, 70, "PATTERN", MIDI)
        well(bx + 3, by + 14, 70, 44, MIDI)
        pts = [(bx + 8 + i * 12, by + 52 - h) for i, h in enumerate([4, 14, 24, 34, 24, 14])]
        for a, b in zip(pts, pts[1:]): line(a[0], a[1], b[0], b[1], MIDI)
        for px_, py_ in pts: rect(px_ - 1, py_ - 1, 3, 3, INK)
        ctext(bx + 3, by + 62, 70, "UP DOWN", INK)
        for i, l in enumerate(["ON", "1-SHOT", "ONCE", "HOLD"]): button(bx + 3 + (i % 2) * 36, by + 76 + (i // 2) * 12, 34, 10, l, i == 0, MIDI)
        text(bx + 3, by + 104, "RESET", DIM); text(bx + 36, by + 104, "NORMAL", MIDI); text(bx + 3, by + 114, "QUANT", DIM); text(bx + 36, by + 114, "GLOBAL", MIDI)
        sx = bx + 82; section(sx + 3, by + 3, 180, "STEPS", MIDI)
        text(sx + 3, by + 14, "MOD", DIM); text(sx + 150, by + 14, "LEN 12", MIDI)
        arprows(sx + 3, by + 24, 11, 13, 52, MIDI)
        text(sx + 3, by + 96, "TRANSPOSE", DIM); text(sx + 150, by + 96, "LEN 16", MIDI)
        text(sx + 3, by + 110, "STEP 5", INK); text(sx + 46, by + 110, "PLAYED  +0 ST", MIDI)
        kx = sx + 192; section(kx + 3, by + 3, 78, "PLAY", MIDI)
        kc(kx + 2, by + 16, "RATE", 0.42, "1/8"); kc(kx + 42, by + 16, "GATE", 0.45, "90 %", bd=(0.45, 0.65, OK))
        kc(kx + 2, by + 54, "OCTS", 0.15, "2"); kc(kx + 42, by + 54, "SWING", 0, "0 %")
        kc(kx + 2, by + 92, "DIST", 0.75, "+12"); kc(kx + 42, by + 92, "CHANCE", 1, "100 %")
    return device(x, y, 372, "ARP > INIT", body, MIDI, me, "note", ("CLOSE" if big else "EXPAND", "PRESETS"))
def arpbig(x, y, w, h):
    c = MIDI; icon(x + 2, y + 4, "note", c); text(x + 12, y + 4, "ARP  INIT", INK, SANS); hbtn(x + w - 36, y + 2, 34, "CLOSE")
    cw = (w - 10) // 16
    text(x + 4, y + 18, "MOD PATTERN", DIM, SANS); text(x + 80, y + 18, "LENGTH 12", c, SANS)
    for i in range(16):
        sx = x + 4 + i * cw; dead = i >= 12
        fillr(sx, y + 28, cw - 2, 30, INK if i == 4 else (WELL if dead else OFF if i % 4 else GREY)); glyph(sx, y + 28, cw - 2, 22, GL[i], PAPER if i == 4 else fade(c, 0.4) if dead else c)
        nm = {"o": "PLAY", "": "REST", "-": "TIE", "=": "CHORD", "R": "REPEAT", "^": "HI +OCT", "P": "POWER", "2": "NOTE 2"}[GL[i]]
        ctext(sx, y + 49, cw - 2, nm, PAPER if i == 4 else DIM, SANS)
    text(x + 4, y + 64, "TRANSPOSE PATTERN", DIM, SANS); text(x + 110, y + 64, "LENGTH 16", c, SANS)
    for i in range(16):
        sx = x + 4 + i * cw; rect(sx, y + 74, cw - 2, 80, WELL); mid = y + 114; hh = round(abs(TR[i]) * 2.4)
        rect(sx + 2, mid - hh if TR[i] > 0 else mid, cw - 6, max(1, hh), INK if i == 4 else c)
        ctext(sx, y + 145, cw - 2, ("+" if TR[i] > 0 else "") + str(TR[i]), DIM, SANS)
    rect(x + 4, y + 114, 16 * cw - 2, 1, GREY)
    text(x + 4, y + 162, "KEYS HELD, IN THE ORDER THEY PLAY", DIM, SANS)
    G.FG = c; kw = 9
    for i in range(48):
        blk = i % 12 in (1, 3, 6, 8, 10); held = {12: "1", 15: "2", 19: "3", 22: "4"}.get(i)
        rect(x + 4 + i * kw, y + 172, kw - 1, 30, c if held else OFF if blk else DIM)
        if held: ctext(x + 4 + i * kw, y + 190, kw - 1, held, PAPER, SANS)
    nx = x + 460
    for i, (l, v) in enumerate([("PATTERN", "UP DOWN"), ("RATE", "1/8"), ("OCTAVES", "2"), ("GATE", "90 %"), ("RESET", "NORMAL")]): text(nx + i * 70, y + 174, l, DIM, SANS); text(nx + i * 70, y + 184, v, c, SANS)
def chord(x, y):
    def body(bx, by, bw):
        brow(bx, by, ["BASIC", "INTERVAL"], 0, MIDI)
        well(bx, by + 14, bw, 56, MIDI); lit = {0: 46, 3: 34, 7: 40, 10: 26}
        for i in range(20):
            blk = i % 12 in (1, 3, 6, 8, 10); hh = lit.get(i, 12)
            rect(bx + 4 + i * 6, by + 66 - hh, 5, hh, MIDI if i in lit else OFF if blk else GREY)
        num(bx, by + 76, "CHORD", "MIN 7", MIDI); num(bx + 60, by + 76, "ROOT", "FROM NOTE", MIDI)
        kc(bx, by + 98, "BALANCE", 0.4, "TRIAD+7", 60); kc(bx + 66, by + 98, "CHANCE", 1, "100 %", 44)
    return device(x, y, 132, "CHORD", body, MIDI, False, "note")
def repeat(x, y):
    def body(bx, by, bw):
        well(bx, by, bw, 56, MIDI)
        xx = bx + 6
        for i, hh in enumerate([46, 38, 30, 23, 17, 12]): rect(xx, by + 52 - hh, 6, hh, MIDI); xx += 10 + i * 3
        brow(bx, by + 60, ["FADE VEL", "FADE RATE"], 0, MIDI)
        kc(bx, by + 76, "RATE", 0.5, "1/16", 40); kc(bx + 40, by + 76, "REPEATS", 0.1, "6", 44); kc(bx + 84, by + 76, "GATE", 0.45, "90 %", 36)
        num(bx, by + 114, "MODE", "ON", MIDI); num(bx + 40, by + 114, "VEL END", "25 %", MIDI); num(bx + 84, by + 114, "CHANCE", "100 %", MIDI)
    return device(x, y, 132, "REPEAT", body, MIDI, False, "note")
def small(x, y, title, w, pic, ctl):
    def body(bx, by, bw):
        well(bx, by, bw, 52, MIDI); pic(bx, by, bw); ctl(bx, by + 58, bw)
    return device(x, y, w, title, body, MIDI, False, "note")
def smalls(x, y):
    c = MIDI; x0 = x
    def p_tr(bx, by, bw): keys(bx + 4, by + 30, 22, 4, 16, (), c); rect(bx + 4 + 5 * 4, by + 30, 3, 16, DIM); rect(bx + 4 + 12 * 4, by + 30, 3, 16, INK); line(bx + 26, by + 22, bx + 52, by + 22, c); rect(bx + 51, by + 20, 1, 5, c)
    def c_tr(bx, by, bw): kc(bx, by, "SEMIS", 0.65, "+7"); kc(bx + 38, by, "OCTAVE", 0.5, "0"); kc(bx, by + 38, "CHANCE", 1, "100 %")
    x += small(x, y, "TRANSPOSE", 96, p_tr, c_tr)
    def p_sc(bx, by, bw):
        for i in range(12): fillr(bx + 5 + i * 8, by + 16, 7, 22, c if i in (0, 2, 3, 5, 7, 8, 10) else OFF)
    def c_sc(bx, by, bw): brow(bx, by, ["TRACK", "OWN"], 0, c); num(bx, by + 16, "ROOT", "C", c); num(bx + 40, by + 16, "SCALE", "MINOR", c); kc(bx, by + 40, "CHANCE", 1, "100 %")
    x += small(x, y, "SCALE", 112, p_sc, c_sc)
    def p_ha(bx, by, bw):
        keys(bx + 4, by + 34, 26, 4, 12, (), c)
        for k, hh in ((6, 26), (13, 18), (18, 12), (10, 14)): rect(bx + 4 + k * 4, by + 32 - hh, 3, hh, INK if k == 6 else c)
    def c_ha(bx, by, bw):
        button(bx, by, 44, 10, "ORIGINAL", True, c)
        for i, v in enumerate(["+7", "+12", "+4", "OFF", "OFF", "OFF", "OFF"]): num(bx + (i % 4) * 28, by + 16 + (i // 4) * 22, "N" + str(i + 2), v, c if v != "OFF" else GREY)
    x += small(x, y, "HARMONIZE", 122, p_ha, c_ha)
    def p_rn(bx, by, bw):
        box(bx + 24, by + 8, 70, 36, fade(c, 0.5))
        for i in range(22): rect(bx + 26 + (i * 37) % 64, by + 10 + (i * 53) % 30, 2, 2, c)
        rect(bx + 57, by + 24, 4, 4, INK)
    def c_rn(bx, by, bw): kc(bx, by, "NOTE", 0.3, "-3 +4"); kc(bx + 38, by, "OCT", 0.25, "+1"); kc(bx + 76, by, "VEL", 0.4, "+-20"); kc(bx, by + 38, "LENGTH", 0.2, "20 %"); kc(bx + 38, by + 38, "DELAY", 0.3, "1/32"); kc(bx + 76, by + 38, "CHANCE", 1, "100 %")
    x += small(x, y, "RANDOM NOTE", 126, p_rn, c_rn)
    def p_ch(bx, by, bw):
        for i in range(16): fillr(bx + 6 + (i % 8) * 10, by + 12 + (i // 8) * 16, 8, 12, c if i in (0, 1, 3, 4, 6, 8, 9, 11, 12, 14) else OFF)
    def c_ch(bx, by, bw): kc(bx + 20, by + 4, "CHANCE", 0.62, "62 %", 46, 27)
    x += small(x, y, "CHANCE", 96, p_ch, c_ch)
    def p_mo(bx, by, bw): rect(bx + 8, by + 14, 34, 8, c); rect(bx + 42, by + 14, 20, 8, fade(c, 0.3)); rect(bx + 42, by + 30, 36, 8, c); rect(bx + 42, by + 10, 1, 32, INK)
    def c_mo(bx, by, bw): kc(bx, by, "CHANCE", 1, "100 %")
    x += small(x, y, "MONO", 96, p_mo, c_mo)
    def p_se(bx, by, bw):
        for i in range(3): fillr(bx + 30, by + 8 + i * 13, 50, 10, c if i == 1 else OFF); line(bx + 8, by + 26, bx + 29, by + 13 + i * 13, INK if i == 1 else GREY)
    def c_se(bx, by, bw): brow(bx, by, ["RND", "UP", "DOWN"], 0, c); kc(bx, by + 18, "COUNT", 1, "3"); kc(bx + 38, by + 18, "CHANCE", 1, "100 %")
    x += small(x, y, "SELECT", 96, p_se, c_se)
    return x - x0
