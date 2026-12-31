"""app/letters.h: 2 bits a pixel. The titles, the values and the name in IBM Plex Sans Condensed Bold, the small text in Share Tech Mono (both OFL 1.1), and the flask that is the sign.
usage: gen_letters.py SHARETECHMONO.woff2 PLEX-BOLD.woff2 OUT.h [app/loader/ldr_screen.c] (needs Pillow, fonttools, brotli)"""
import io, sys, warnings
warnings.simplefilter("ignore")
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
def load(p):
    f = TTFont(p); f.flavor = None; b = io.BytesIO(); f.save(b); return b.getvalue()
def pack(im, k=1.0):                       # k < 1: thin strokes a little stronger
    px = [min(3, int((v / 255) ** k * 3 + .5)) for v in im.getdata()]
    px += [0] * (-len(px) % 4)
    return [px[i] | px[i + 1] << 2 | px[i + 2] << 4 | px[i + 3] << 6 for i in range(0, len(px), 4)]
def font(data, cap):                      # the size whose capitals are this tall
    for q in range(6, 140):
        t = ImageFont.truetype(io.BytesIO(data), q); b = t.getbbox("H")
        if b[3] - b[1] >= cap: return t, b[1], b[3]
def face(o, tag, data, cap, up, chars, gap):
    ft, top, bot = font(data, cap); H = bot - top + up + 3; G = []; D = []
    for c in chars:
        x0, _, x1, _ = ft.getbbox(c); l = min(0, x0); w = 0 if c == " " else max(1, x1 - l)
        if w:
            im = Image.new("L", (w, H), 0); ImageDraw.Draw(im).text((-l, up - top), c, font=ft, fill=255); p = pack(im, .75 if tag == "XF" else 1.0)
        else: p = []
        G.append((len(D), w, max(1, round(ft.getlength(c))) + gap, l)); D += p
    o += [f"#define {tag}_H {H}", f"#define {tag}_UP {up}", 'static const char %s_CH[] = "%s";' % (tag, chars.replace('"', '\\"')),
          "static const glyph2_t %s_G[%d] = {%s};" % (tag, len(G), ",".join("{%d,%d,%d,%d}" % g for g in G)), "static const uint8_t %s_D[%d] = {%s};" % (tag, len(D), ",".join(map(str, D)))]
    print(tag, "H", H, len(D), "B")
small, bold = [load(p) for p in sys.argv[1:3]]
o = ["/* made by sketch/gen_letters.py: IBM Plex Sans Condensed (Copyright 2017 IBM Corp. with Reserved Font Name \"Plex\") and Share Tech Mono (Copyright 2012 Carrois Type Design, Ralph du Carrois), SIL Open Font",
     " * License 1.1 (samples/CREDITS.md), as dots: 2 bits a pixel, a glyph after another, row by row. */",
     "typedef struct { uint16_t at; uint8_t w, adv; int8_t l; } glyph2_t;"]
UP = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
face(o, "RF", bold, 9, 0, " !#%&'()+,-./0123456789:<=>?" + UP + "abdijmsu", 0)
face(o, "XF", small, 8, 0, " !#%&'()+,-./0123456789:<=>?" + UP + UP.lower(), 0)
def name(q):
    t = ImageFont.truetype(io.BytesIO(bold), q * 4); x = 40 * 4; im = Image.new("L", (480 * 4, 90 * 4), 0)
    for c in "ROXTECH": ImageDraw.Draw(im).text((x, -t.getbbox("H")[1] + 4 * 4), c, font=t, fill=255); x += t.getlength(c) + 2 * 4
    im = im.crop(im.getbbox()); return im.resize((im.width // 4, im.height // 4), Image.BOX)
q = 20
while name(q + 1).width <= 184: q += 1
im = name(q); NAME = pack(im)
o += [f"#define RL_W {im.width}\n#define RL_H {im.height}", "static const uint8_t RL_D[%d] = {%s};" % (len(NAME), ",".join(map(str, NAME)))]
print("name", im.size, len(NAME), "B")
def sign(n):                              # the flask: its glass a line, its liquid full, a trefoil in it if there is room
    S = 16; im = Image.new("L", (n * S, n * S), 0); d = ImageDraw.Draw(im); u = n * S / 39; w = max(2.2 * u, 1.1 * S)
    P = lambda *a: [(x * u, y * u) for x, y in a]
    out = P((14, 3), (14, 13), (3, 33), (6, 37.5), (33, 37.5), (36, 33), (25, 13), (25, 3))
    d.polygon(P((9.8, 21), (3, 33), (6, 37.5), (33, 37.5), (36, 33), (29.2, 21)), fill=255)
    d.line(out, fill=255, width=int(w), joint="curve"); d.line(P((11, 2), (28, 2)), fill=255, width=int(w * 1.3))
    if n > 20:
        c = (19.5 * u, 29.6 * u); R = 6.6 * u; r = lambda k: (c[0] - R * k, c[1] - R * k, c[0] + R * k, c[1] + R * k)
        for a in (30, 150, 270): d.pieslice(r(1), a - 30, a + 30, fill=0)
        d.ellipse(r(.36), fill=255); d.ellipse(r(.2), fill=0)
        for x, y, k in ((17, 16.5, 1.3), (22, 12, 1.0), (19, 7, .8)): d.ellipse(((x - k) * u, (y - k) * u, (x + k) * u, (y + k) * u), fill=255)
    return im.resize((n, n), Image.BOX)
for tag, n in (("RS", 13), ("RB", 39)):
    im = sign(n); D = pack(im); o += ["#define %s_W %d" % (tag, im.width), "static const uint8_t %s_D[%d] = {%s};" % (tag, len(D), ",".join(map(str, D)))]
if len(sys.argv) > 4:                     # the install screen's: the name and the flask again
    import re
    t = open(sys.argv[4]).read(); im = name(q)
    for tag, D in (("SCR_LOGO", NAME), ("SCR_SIGN", pack(sign(39)))):
        a = t.index("static const uint8_t %s[] = {" % tag); b = t.index("};", a)
        t = t[:a] + "static const uint8_t %s[] = {\n" % tag + ",\n".join("    " + ",".join(map(str, D[i:i + 32])) for i in range(0, len(D), 32)) + " " + t[b:]
    t = re.sub(r"SCR_LOGO_W \d+u", f"SCR_LOGO_W {im.width}u", t); t = re.sub(r"SCR_LOGO_H \d+u", f"SCR_LOGO_H {im.height}u", t); open(sys.argv[4], "w").write(t)
open(sys.argv[3], "w").write("\n".join(o) + "\n")
