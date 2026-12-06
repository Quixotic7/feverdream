# The frame the devices sit in: the Info box, the tab bar, the row of devices, the side bar, the steps.
import math
from fd import *
IX = 152                                                # where the rack starts: the Info box is to its left
def frame(w, top, track, name, info, title):
    """a picture w dots wide: 'top' dots of large view (0 for none) over the rack. Returns the rack's y."""
    H = top + 14 + DEVH + 30
    new(w, H); c = PAL[track]
    panel(0, 0, IX - 3, H, GREY); rect(4, 6, 6, 1, INK); text(14, 3, "?", DEV, SANS); text(22, 3, "INFO", INK, SANS)
    y = wrap(5, 16, IX - 14, title, INK, SANS) + 4
    for para in info: y = wrap(5, y, IX - 14, para, DIM, SANS) + 4
    ry = top
    rect(IX, ry, w - IX, 12, PANEL)
    fillr(IX + 1, ry + 1, 40, 10, DEV); ctext(IX + 1, ry + 2, 40, "DEVICES", PAPER, SANS); text(IX + 56, ry + 2, "CLIP", CLIPC, SANS); text(IX + 92, ry + 2, "ROUTES", OK, SANS)
    s = name + "  CLIP 1"; text(w - 4 - tw(s, SANS), ry + 2, s, c, SANS)
    sy = ry + 14 + DEVH + 4
    text(IX + 2, sy + 2, "CLIP 1", INK, SANS); text(IX + 2, sy + 11, "STEPS", INK, SANS)
    cw = (w - IX - 44) // 16
    for k in range(16):
        on = k in (0, 3, 4, 8, 10, 12, 15); sx = IX + 42 + k * cw
        fillr(sx, sy + 1, cw - 2, 15, c if on else (OFF if k % 4 else GREY)); text(sx + 3, sy + 5, str(k + 1), PAPER if on else (DIM if k % 4 else INK), SANS); fillr(sx, sy + 18, cw - 2, 5, WELL)
    return ry + 14
def seq(x, y, track):
    def body(bx, by, bw):
        c = PAL[track]
        for k in range(16):
            rect(bx + 2 + k * 6, by + 4, 5, 96, WELL)
            if k in (0, 3, 4, 8, 10, 12, 15): rect(bx + 2 + k * 6, by + 100 - (30 + (k * 13) % 50), 5, 30 + (k * 13) % 50, c)
            ctext(bx + 2 + k * 6, by + 104, 5, str(k + 1)[-1], DIM)
    return device(x, y, 108, "SEQ > STEP", body, DEV, ic="steps")
def addslot(x, y, c=GREY, h=DEVH):                     # the dotted place where a device can be added
    for i in range(0, h, 3): rect(x, y + i, 1, 1, c); rect(x + 15, y + i, 1, 1, c)
    for i in range(0, 16, 3): rect(x + i, y, 1, 1, c); rect(x + i, y + h - 1, 1, 1, c)
    text(x + 6, y + 6, "+", INK)
    return 19
def mixdev(x, y):
    def body(bx, by, bw):
        kc(bx, by + 4, "LEVEL", 0.7, "-1.8 DB", 44, c=OK); kc(bx + 44, by + 4, "PAN", 0.5, "C", 34, c=OK)
    return device(x, y, 92, "MIX", body, OK, ic="bars", pw=False)
TABS = ["rnd", "exp", "mac", "mod"]
def sidebar(x, y, tab, body, w):
    """the bar beside the sound: its tabs down the left, then what the chosen one holds"""
    for i, t in enumerate(TABS):
        on = t == tab; fillr(x, y + i * 14, 13, 13, TOP if on else OFF); icon(x + 3, y + i * 14 + 3, t, PAPER if on else DIM)
    panel(x + 15, y, w, DEVH, GREY); G.FG = TOP; body(x + 19, y + 4, w - 8); G.FG = INK
    return w + 18
