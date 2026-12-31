"""Chakra Petch (OFL 1.1), a little narrower: what fits the FM-1's screen, and the page's and the manual's. usage: narrow.py FONT.ttf WIDTH OUT.ttf|OUT.woff2
(WIDTH 1: as it is; a .woff2 keeps the latin letters alone; needs fonttools, brotli)"""
import sys
from fontTools.ttLib import TTFont
from fontTools.ttLib.tables import ttProgram
from fontTools import subset
f = TTFont(sys.argv[1]); k = float(sys.argv[2]); web = sys.argv[3].endswith("woff2")
if web:
    s = subset.Subsetter(); s.populate(unicodes=[*range(32, 383), 0x2013, 0x2014, 0x2018, 0x2019, 0x201c, 0x201d, 0x2022, 0x2026, 0x2190, 0x2192, 0x2212, 0xd7]); s.subset(f)
g = f["glyf"]
for n in f.getGlyphOrder():
    q = g[n]
    if q.isComposite():
        for c in q.components: c.x = round(c.x * k)
    elif q.numberOfContours > 0:
        q.coordinates.scale((k, 1)); q.coordinates.toInt(); q.program = ttProgram.Program(); q.program.fromBytecode(b"")
for n in f.getGlyphOrder():
    q = g[n]
    if q.numberOfContours: q.recalcBounds(g)
    f["hmtx"][n] = (round(f["hmtx"][n][0] * k), getattr(q, "xMin", 0) or 0)
for t in ("GPOS", "GSUB", "fpgm", "prep", "cvt ", "gasp", "hdmx", "VDMX"):
    if t in f: del f[t]
if web: f.flavor = "woff2"
f.save(sys.argv[3])
