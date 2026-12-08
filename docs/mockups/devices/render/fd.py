import os
# The page's drawing primitives (web/js/main.js), ported dot for dot, drawing into a PIL image of dots.
import re, json, math
from PIL import Image
JS = os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', '..', '..', 'web', 'js', '')
INK, PAPER, PANEL, WELL, OFF, REC, GREY, DIM = "#eae6d4", "#0f1219", "#1a1e2a", "#0b0d13", "#2c3242", "#ef4b3f", "#3a4256", "#9aa1b5"
PAL = ["#f07a28", "#f2d22e", "#4bd26b", "#2cc6d2", "#4c8df6", "#9b7bff", "#f25fa7", "#a8d24b"]
TOP, DEV, CLIPC, OK, WARN = "#f07a28", "#2cc6d2", "#f2d22e", "#4bd26b", "#f2d22e"
MIDI = "#f25fa7"      # the accent proposed for MIDI effects
DH, DEVH = 12, 156

def _arr(path, name):
    s = open(JS + path).read()
    return json.loads(re.search(r'export const ' + name + r' = (\[.*?\]);', s, re.S).group(1))
SILK, FONT5 = _arr('silk.js', 'SILK'), _arr('font5.js', 'FONT5')
def face(cols, gap): return dict(cols=cols, adv=[len(q) + 1 for q in cols], gap=gap)
SANS5 = {"I": "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ..#..", "J": "....# ....# ....# ....# ....# #...# .###.", "T": "##### ..#.. ..#.. ..#.. ..#.. ..#.. ..#..",
         "1": "..#.. .##.. ..#.. ..#.. ..#.. ..#.. ..#..", "i": "..#.. ..... ..#.. ..#.. ..#.. ..#.. ..#..", "l": "..#.. ..#.. ..#.. ..#.. ..#.. ..#.. ...#."}
def _sans():
    out = []
    for i, gl in enumerate(FONT5):
        rows = SANS5.get(chr(i + 32))
        if rows:
            r = rows.split(" "); gl = [sum((1 << y) for y, row in enumerate(r) if row[cx] == "#") for cx in range(5)]
        if i == 0: out.append([0, 0, 0]); continue
        if 16 <= i <= 25: out.append(gl); continue
        a, e = 0, 4
        while a < 4 and not gl[a]: a += 1
        while e > a and not gl[e]: e -= 1
        out.append(gl[a:e + 1])
    return face(out, 1)
SANS = _sans()
SILKF = face([q or SILK[i - 32] for i, q in enumerate(SILK)], 2)

class G: im = None; px = None; W = 0; H = 0; FG = INK; FACE = SILKF
def new(w, h):
    G.im = Image.new("RGB", (w, h), PAPER); G.W, G.H = w, h; G.FG = INK; G.FACE = SILKF
def rgb(c): n = int(c[1:], 16); return (n >> 16, (n >> 8) & 255, n & 255)
def mix(c, q, a):
    c, q = rgb(c), rgb(q); return "#%02x%02x%02x" % tuple(round(c[i] * a + q[i] * (1 - a)) for i in range(3))
def fade(c, a): return mix(c, PAPER, a)
def tint(c, a): return mix(INK, c, a)
def rect(x, y, w, h, c=None):
    x, y, w, h = int(round(x)), int(round(y)), int(round(w)), int(round(h))
    x1, y1, x2, y2 = max(0, x), max(0, y), min(G.W, x + w), min(G.H, y + h)
    if x2 > x1 and y2 > y1: G.im.paste(rgb(c or G.FG), (x1, y1, x2, y2))
def box(x, y, w, h, c=None):
    r = 1 if w >= 5 and h >= 5 else 0
    rect(x + r, y, w - 2 * r, 1, c); rect(x + r, y + h - 1, w - 2 * r, 1, c); rect(x, y + r, 1, h - 2 * r, c); rect(x + w - 1, y + r, 1, h - 2 * r, c)
def fillr(x, y, w, h, c=None):
    if w < 5 or h < 5: rect(x, y, w, h, c)
    else: rect(x + 1, y, w - 2, h, c); rect(x, y + 1, w, h - 2, c)
def slab(x, y, w, h, c=None):
    if w < 7 or h < 7: return fillr(x, y, w, h, c)
    rect(x + 2, y, w - 4, 1, c); rect(x + 1, y + 1, w - 2, 1, c); rect(x, y + 2, w, h - 4, c); rect(x + 1, y + h - 2, w - 2, 1, c); rect(x + 2, y + h - 1, w - 4, 1, c)
def rim(x, y, w, h, c=None):
    if w < 7 or h < 7: return box(x, y, w, h, c)
    rect(x + 2, y, w - 4, 1, c); rect(x + 2, y + h - 1, w - 4, 1, c); rect(x, y + 2, 1, h - 4, c); rect(x + w - 1, y + 2, 1, h - 4, c)
    for a, b in ((x + 1, y + 1), (x + w - 2, y + 1), (x + 1, y + h - 2), (x + w - 2, y + h - 2)): rect(a, b, 1, 1, c)
def panel(x, y, w, h, edge=GREY, fill=PANEL): slab(x, y, w, h, fill); rim(x, y, w, h, edge)
def well(x, y, w, h, edge=GREY): fillr(x, y, w, h, WELL); box(x, y, w, h, edge)
def text(x, y, s, c=INK, F=None):
    F = F or G.FACE; s = str(s).upper()
    for ch in s:
        n = ord(ch) - 32
        if n < 0 or n >= len(F["cols"]): x += 6; continue
        if n:
            for cx, bits in enumerate(F["cols"][n]):
                for yy in range(8):
                    if bits >> yy & 1: rect(x + cx, y + yy, 1, 1, c)
        x += F["adv"][n]
def tw(s, F=None):
    F = F or G.FACE; s = str(s).upper()
    if not s: return -1
    return sum((F["adv"][ord(ch) - 32] if 0 <= ord(ch) - 32 < len(F["adv"]) else 6) for ch in s) - F["gap"]
def ctext(x, y, w, s, c=INK, F=None): text(x + ((w - tw(s, F)) >> 1), y, s, c, F)
def line(x0, y0, x1, y1, c=None):
    x0, y0, x1, y1 = round(x0), round(y0), round(x1), round(y1)
    dx, dy, sx, sy = abs(x1 - x0), -abs(y1 - y0), (1 if x0 < x1 else -1), (1 if y0 < y1 else -1); e = dx + dy
    while True:
        rect(x0, y0, 1, 1, c)
        if x0 == x1 and y0 == y1: break
        e2 = 2 * e
        if e2 >= dy: e += dy; x0 += sx
        if e2 <= dx: e += dx; y0 += sy
def chip(x, y, v):
    lit = round(max(0, min(1, v)) * 6); fillr(x, y, 21, 9, WELL); box(x, y, 21, 9, GREY)
    for i in range(6): rect(x + 2 + i * 3, y + 2, 2, 5, [TOP, TOP, WARN, WARN, DEV, DEV][i] if i < lit else OFF)
ICONS = {
  "wave": ["..#....", ".#.#...", ".#.#...", "#...#.#", "....#.#", "....#.#", ".....#."], "keys": ["#######", "#.#.#.#", "#.#.#.#", "#.#.#.#", "#.....#", "#.#.#.#", "#######"],
  "grid": ["##.##.#", "##.##.#", ".......", "##.##.#", "##.##.#", ".......", "##.##.#"], "bars": ["...#...", "...#.#.", ".#.#.#.", ".#####.", ".#.#.#.", "...#.#.", "...#..."],
  "fx": [".#####.", "#.....#", "#.###.#", "#.#.#.#", "#.###.#", "#.....#", ".#####."], "steps": ["#.#.#.#", "#.#.#.#", ".......", "#...#..", "#...#..", ".......", "#.#...#"],
  "note": ["...###.", "...#.#.", "...#...", "...#...", ".###...", "####...", ".##...."],
  "rnd": [".#####.", "#.....#", "#.#.#.#", "#.....#", "#.#.#.#", "#.....#", ".#####."], "exp": ["...#...", "...#...", "#..#..#", ".#.#.#.", "..###..", "...#...", "#######"],
  "mac": [".#####.", "#.....#", "#...#.#", "#..#..#", "#.#...#", "#.....#", ".#####."], "mod": [".......", ".##....", "#..#..#", "#..#..#", "....##.", ".......", "#######"],
}
def icon(x, y, name, c=None):
    for j, row in enumerate(ICONS.get(name, [])):
        for i, ch in enumerate(row):
            if ch == "#": rect(x + i, y + j, 1, 1, c)
def knob(x, y, v, c=INK, n=13):
    hue = c if c != INK else G.FG; q = round(max(0, min(1, v)) * 54)
    r = (n - 1) / 2; big, lg = n >= 25, n >= 19; out = r + 0.6; inn = r - (2.5 if big else 1.5 if lg else 0.9); capR = inn - (2.2 if big else 1.6 if lg else 1.3)
    for py in range(n):
        for pxx in range(n):
            dx, dy = pxx - r, py - r; d = math.hypot(dx, dy); deg = math.degrees(math.atan2(dx, -dy))
            lit = hue if ((deg + 135) / 270 <= q / 54 + 0.02 and q > 0) else GREY
            if d > out: continue
            if d <= capR: rect(x + pxx, y + py, 1, 1, GREY if d > capR - 1.1 else OFF)
            elif d >= inn and -140 <= deg <= 140: rect(x + pxx, y + py, 1, 1, lit)
    ang = math.radians(-135 + 270 * q / 54); ptr = INK if c == INK else hue; off = 0.5 if big else 0
    t = capR * 0.35 if lg else 0.5
    while t <= capR - (1.3 if lg else 0.9):
        rect(round(r - off + t * math.sin(ang)) + x, round(r - off - t * math.cos(ang)) + y, 2 if big else 1, 2 if big else 1, ptr); t += 0.5
def band(x, y, n, lo, hi, c=INK, now=None):
    r = (n - 1) / 2; big = n >= 25; out = r + 0.6; m0 = out + 1; m1 = out + (3.3 if big else 2.3); pad = 4 if big else 3; lo -= 0.03; hi += 0.03
    for py in range(-pad, n + pad):
        for pxx in range(-pad, n + pad):
            dx, dy = pxx - r, py - r; d = math.hypot(dx, dy)
            if d < m0 or d > m1: continue
            deg = math.degrees(math.atan2(dx, -dy)); f = (deg + 135) / 270
            if abs(deg) <= 140 and lo <= f <= hi: rect(x + pxx, y + py, 1, 1, c)
    if now is not None:
        a = math.radians(-135 + 270 * now); k = m0
        while k <= m1 + 0.3: rect(x + round(r + k * math.sin(a)), y + round(r - k * math.cos(a)), 1, 1, INK); k += 0.5
def button(x, y, w, h, label, on=False, c=INK, over=False):
    hue = TOP if c == INK else c; ink = PAPER if on else (INK if c == INK else hue)
    fillr(x, y, w, h, hue if on else OFF)
    if over: box(x, y, w, h, INK)
    ctext(x, y + ((h - 7) >> 1), w, label, ink)
def hbtn(x, y, w, label, c=INK): rect(x, y, w, 9, PAPER); box(x, y, w, 9, GREY); ctext(x, y + 1, w, label, c)
def power(x, y, c): box(x, y + 2, 6, 6, c); rect(x + 2, y + 2, 2, 1, PAPER); rect(x + 2, y, 2, 5, c)
def section(x, y, w, title, col=None, h=128):
    G.FG = col or G.FG
    fillr(x - 3, y - 3, w + 6, h + 4, fade(PAPER, 0.55)); box(x - 3, y - 3, w + 6, h + 4, fade(G.FG, 0.45)); text(x, y, title, G.FG)
def kc(x, y, label, v, val, cw=38, n=13, c=INK, bd=None, lit=False):     # knobCell: label, knob, value
    kx = x + ((cw - n) >> 1)
    ctext(x, y, cw, label, bd[2] if bd else DIM); knob(kx, y + 10, v, c, n)
    if lit: box(kx - 3, y + 8, n + 6, n + 5, INK)
    if bd: band(kx, y + 10, n, bd[0], bd[1], bd[2], bd[3] if len(bd) > 3 else None)
    ctext(x, y + n + 13, cw, val, INK)
def num(x, y, label, val, c=None):                     # numCell: a value as a number under its name
    text(x, y, label, DIM); text(x, y + 9, val, c or G.FG)
def brow(x, y, labels, on, c, w=None, h=10, gap=1):     # a row of choices
    for i, l in enumerate(labels):
        bw = w or tw(l) + 8; button(x, y, bw, h, l, i == on, c); x += bw + gap
    return x
def curve(x, y, w, h, f, c, fill=True):                # a picture of f(0..1) -> 0..1: a line, and what is under it sunk
    prev = None
    for i in range(w):
        yy = y + h - 1 - round(max(0, min(1, f(i / max(1, w - 1)))) * (h - 1))
        if fill: rect(x + i, yy, 1, y + h - yy, fade(c, 0.3))
        if prev is not None: line(x + i - 1, prev, x + i, yy, c)
        prev = yy
def path(pts, c, base=None, handles=True):             # an envelope: lines through points, the area sunk, a handle a corner
    for (x0, y0), (x1, y1) in zip(pts, pts[1:]):
        if base is not None:
            for xx in range(round(x0), round(x1) + 1):
                t = (xx - x0) / max(1, x1 - x0); yy = round(y0 + (y1 - y0) * t); rect(xx, yy, 1, base - yy, fade(c, 0.3))
    for a, b in zip(pts, pts[1:]): line(a[0], a[1], b[0], b[1], c)
    if handles:
        for xx, yy in pts[1:-1]: rect(xx - 1, yy - 1, 3, 3, PAPER); box(xx - 2, yy - 2, 5, 5, INK)
def keys(x, y, n, kw, h, lit=(), c=None, first=0):    # a strip of keys: black ones dark, lit ones in colour
    for i in range(n):
        blk = (i + first) % 12 in (1, 3, 6, 8, 10)
        rect(x + i * kw, y, kw - 1, h, (c or G.FG) if i in lit else OFF if blk else DIM)
def wrap(x, y, w, s, c=DIM, F=None, lh=9):
    F = F or SANS; ln = ""
    for word in s.split(" "):
        t = (ln + " " + word).strip()
        if tw(t, F) > w and ln: text(x, y, ln, c, F); y += lh; ln = word
        else: ln = t
    if ln: text(x, y, ln, c, F); y += lh
    return y
def device(x, y, w, title, body, acc=DEV, me=False, ic="fx", tools=(), h=DEVH, pw=True):
    panel(x, y, w, h, acc if me else GREY)
    if me: rim(x + 1, y + 1, w - 2, h - 2, acc)
    fillr(x + 3, y + 2, 10, 9, OFF); rect(x + 5, y + 6, 6, 1, INK)
    icon(x + 17, y + 3, ic, acc); text(x + 28, y + 3, title, INK)
    xr = x + w - 3
    if pw: xr -= 12; power(xr + 3, y + 2, OK); xr -= 2
    if w >= 112 + tw(title): xr -= 21; chip(xr, y + 2, 0.5); xr -= 3
    for l in tools: bw = tw(l) + 8; xr -= bw; hbtn(xr, y + 2, bw, l); xr -= 2
    G.FG = acc; body(x + 4, y + DH + 4, w - 8); G.FG = INK
    return w + 3
def folded(x, y, title, h=DEVH, acc=DEV):
    panel(x, y, 16, h, GREY); button(x + 2, y + 2, 12, 10, "+", False, acc)
    for i, ch in enumerate(title): text(x + 5, y + 18 + i * 9, ch, INK)
    return 19
def save(path, k=2): G.im.resize((G.W * k, G.H * k), Image.NEAREST).save(path)
