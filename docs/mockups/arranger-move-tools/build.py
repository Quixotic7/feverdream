# SPDX-License-Identifier: MPL-2.0
"""index.html, one file with everything in it: python3 docs/mockups/arranger-move-tools/build.py"""
import base64
import os
import re

H = os.path.dirname(os.path.abspath(__file__))
R = os.path.join(H, "..", "..", "..")


def rd(*p):
    return open(os.path.join(*p), encoding="utf-8").read()


f5 = re.search(r"export const FONT5 = (\[\[.*?\]\]);", rd(H, "..", "brackish", "font5.js"), re.S).group(1)
silk = base64.b64encode(open(os.path.join(R, "site", "fonts", "fd-silk.woff"), "rb").read()).decode()
s = rd(H, "page.html")
for k, v in (("@SILK@", silk), ("@FONT5@", "window.FONT5=" + f5 + ";"), ("@MOVE@", rd(H, "move.js")), ("@PAGE@", rd(H, "page.js"))):
    s = s.replace(k, v)
open(os.path.join(H, "index.html"), "w", encoding="utf-8").write(s)
print(len(s), "characters")
