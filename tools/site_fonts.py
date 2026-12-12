# SPDX-License-Identifier: MPL-2.0
# This Source Code Form is subject to the terms of the Mozilla Public License, v. 2.0. If a copy of the MPL was not
# distributed with this file, You can obtain one at https://mozilla.org/MPL/2.0/.
"""The site's two faces, made from the page's own (docs/DESIGN-LOOK.md, rule 7), so the site is written in the same
dots as the page:

  site/fonts/fd-pixel.woff   the 5 by 7 face, from core/font5.h: each letter as wide as it is, the figures all one
                             width. The site's words.
  site/fonts/fd-silk.woff    Silkscreen's capitals, five dots tall, from web/js/silk.js: names and labels, as on a
                             device. A Modified Version of Silkscreen, under the SIL Open Font License, whose text is
                             written beside it (site/fonts/OFL.txt), as the licence asks.

A dot is a square, an eighth of the em: at 16 px a dot is 2 px, the page's own chunky dot.

    python3 tools/site_fonts.py        (needs fontTools)
"""
import os, re, sys
from fontTools.fontBuilder import FontBuilder
from fontTools.pens.ttGlyphPen import TTGlyphPen

root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DOT, EM = 100, 800


def glyph(cols, base_row):
    """cols: a column a number, bit 0 the top dot. base_row: the row whose foot is the baseline."""
    pen = TTGlyphPen(None)
    for x, c in enumerate(cols):
        r = 0
        while r < 8:                                    # runs of dots down a column: one box a run
            if c >> r & 1:
                r0 = r
                while r < 8 and c >> r & 1:
                    r += 1
                top, bot = (base_row + 1 - r0) * DOT, (base_row + 1 - r) * DOT
                pen.moveTo((x * DOT, bot)); pen.lineTo((x * DOT, top)); pen.lineTo(((x + 1) * DOT, top)); pen.lineTo(((x + 1) * DOT, bot)); pen.closePath()
            else:
                r += 1
    return pen.glyph()


def build(path, family, glyphs, copyright_, licence, licence_url):
    """glyphs: {codepoint: (columns, advance in dots, base_row)}"""
    order, cmap, table, metrics = [".notdef"], {}, {}, {}
    table[".notdef"] = glyph([0x7F, 0x41, 0x41, 0x41, 0x7F], 6); metrics[".notdef"] = (6 * DOT, 0)
    for cp in sorted(glyphs):
        cols, adv, base = glyphs[cp]
        name = "u%04X" % cp
        order.append(name); cmap[cp] = name; table[name] = glyph(cols, base); metrics[name] = (adv * DOT, 0)
    fb = FontBuilder(EM, isTTF=True)
    fb.setupGlyphOrder(order); fb.setupCharacterMap(cmap); fb.setupGlyf(table); fb.setupHorizontalMetrics(metrics)
    fb.setupHorizontalHeader(ascent=700, descent=-100)
    fb.setupNameTable({"familyName": family, "styleName": "Regular", "copyright": copyright_, "licenseDescription": licence, "licenseInfoURL": licence_url})
    fb.setupOS2(sTypoAscender=700, sTypoDescender=-100, sTypoLineGap=0, usWinAscent=700, usWinDescent=100, sxHeight=500, sCapHeight=700)
    fb.setupPost(isFixedPitch=0)
    fb.font.flavor = "woff"
    fb.save(path)
    print("%s: %d glyphs, %d bytes" % (os.path.relpath(path, root), len(order), os.path.getsize(path)))


os.makedirs(os.path.join(root, "site/fonts"), exist_ok=True)

# the 5 by 7 face: 95 glyphs from the space; a letter keeps only the columns it has ink in, and one dot after it
rows = [[int(v, 16) for v in m.group(1).split(",")] for m in re.finditer(r"\{(0x[0-9A-Fa-f]{2}(?:,\s*0x[0-9A-Fa-f]{2}){4})\}", open(os.path.join(root, "core/font5.h")).read())]
if len(rows) != 95:
    sys.exit("core/font5.h: expected 95 glyphs, found %d" % len(rows))
five = {}
for i, cols in enumerate(rows):
    cp = 32 + i
    if cp == 32:
        five[cp] = ([], 3, 6)
    elif 48 <= cp <= 57:
        five[cp] = (cols, 6, 6)                         # the figures: all one width, so a number does not shift as it changes
    else:
        ink = [k for k, c in enumerate(cols) if c]
        cut = cols[ink[0]:ink[-1] + 1] if ink else []
        five[cp] = (cut, len(cut) + 1, 6)
build(os.path.join(root, "site/fonts/fd-pixel.woff"), "FD Pixel", five,
      "The 5 by 7 face of Fever Dream's page (core/font5.h), from Ableton Move Designer's Pixel 5x7. See THIRD_PARTY_LICENSES.md.",
      "Mozilla Public License 2.0", "https://mozilla.org/MPL/2.0/")

# Silkscreen's capitals: a glyph is its columns, the gap after it among them; the small letters take the capitals'
src = open(os.path.join(root, "web/js/silk.js")).read()
silk = eval(re.search(r"export const SILK = (\[\[.*?\]\]);", src, re.S).group(1))
caps = {}
for i, cols in enumerate(silk):
    cp = 32 + i
    if cols and cols != 0:
        caps[cp] = (cols, len(cols), 5)
for cp in range(97, 123):
    if cp not in caps and cp - 32 in caps:
        caps[cp] = caps[cp - 32]
build(os.path.join(root, "site/fonts/fd-silk.woff"), "FD Silk", caps,
      "Copyright 2001 The Silkscreen Project Authors (https://github.com/googlefonts/silkscreen). A Modified Version: its 8 px capitals read out dot by dot for Fever Dream (web/js/silk.js).",
      "This Font Software is licensed under the SIL Open Font License, Version 1.1.", "https://scripts.sil.org/OFL")
# .. and the licence's own words beside it, from where the page keeps them
ofl = [l[3:] if l.startswith("// ") else l[2:] for l in src.split("\n") if l.startswith("//")]
start = next(k for k, l in enumerate(ofl) if l.startswith("Copyright 2001"))
open(os.path.join(root, "site/fonts/OFL.txt"), "w").write("fd-silk.woff is a Modified Version of the Silkscreen font.\n\n" + "\n".join(ofl[start:]) + "\n")
print("site/fonts/OFL.txt")
