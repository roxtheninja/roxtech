"""app/racefont.h: 2 bits a pixel. The titles and values in Tektur, the start screen's name in Black Ops One, the small text in Barlow Semi Condensed (all OFL 1.1).
usage: gen_racefont.py BARLOW.woff2 TEKTUR.woff2 BLACKOPS.woff2 OUT.h [app/loader/ldr_screen.c] (needs Pillow, fonttools, brotli)"""
import io, sys, warnings
warnings.simplefilter("ignore")
from fontTools.ttLib import TTFont
from PIL import Image, ImageDraw, ImageFont
def load(p):
    f = TTFont(p); f.flavor = None; b = io.BytesIO(); f.save(b); return b.getvalue()
def pack(im):
    px = [min(3, (v * 3 + 127) // 255) for v in im.getdata()]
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
            im = Image.new("L", (w, H), 0); ImageDraw.Draw(im).text((-l, up - top), c, font=ft, fill=255); p = pack(im)
        else: p = []
        G.append((len(D), w, max(1, round(ft.getlength(c))) + gap, l)); D += p
    o += [f"#define {tag}_H {H}", f"#define {tag}_UP {up}", 'static const char %s_CH[] = "%s";' % (tag, chars.replace('"', '\\"')),
          "static const glyph2_t %s_G[%d] = {%s};" % (tag, len(G), ",".join("{%d,%d,%d,%d}" % g for g in G)), "static const uint8_t %s_D[%d] = {%s};" % (tag, len(D), ",".join(map(str, D)))]
    print(tag, "H", H, len(D), "B")
barlow, tektur, stencil = [load(p) for p in sys.argv[1:4]]
o = ["/* made by sketch/gen_racefont.py: Black Ops One (Copyright 2022 The Black-Ops Project Authors), Tektur (Copyright 2023 The Tektur Project Authors) and Barlow Semi Condensed (Copyright 2017 The Barlow Project",
     " * Authors), SIL Open Font License 1.1 (samples/CREDITS.md). 2 bits a pixel, a glyph after another, row by row. */",
     "typedef struct { uint16_t at; uint8_t w, adv; int8_t l; } glyph2_t;"]
UP = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
face(o, "RF", tektur, 9, 0, " !#%&'()+,-./0123456789:<=>?" + UP + "abdijmsu", 0)
face(o, "XF", barlow, 8, 0, " !#%&'()+,-./0123456789:<=>?" + UP + UP.lower(), 1)
def name(q):                              # upright, its cuts are the stencil's
    t = ImageFont.truetype(io.BytesIO(stencil), q * 4); x = 40 * 4; im = Image.new("L", (480 * 4, 90 * 4), 0)
    for c in "ROXTECH": ImageDraw.Draw(im).text((x, -t.getbbox("H")[1] + 4 * 4), c, font=t, fill=255); x += t.getlength(c) + 1 * 4
    im = im.crop(im.getbbox()); return im.resize((im.width * 5 // 32, im.height // 4), Image.BOX)      # and narrower than it is
q = 20
while name(q + 1).width <= 184: q += 1
im = name(q); D = pack(im)
o += [f"#define RL_W {im.width}\n#define RL_H {im.height}", "static const uint8_t RL_D[%d] = {%s};" % (len(D), ",".join(map(str, D)))]
print("name", im.size, len(D), "B")
def sign(r):                              # the trefoil: a dot, and three blades from 1.5 to 5 times as far, 60 degrees each
    n = 2 * r + 1; S = 8; im = Image.new("L", (n * S, n * S), 0); d = ImageDraw.Draw(im); c = n * S / 2; R = c
    for a in (30, 150, 270): d.pieslice((0, 0, n * S - 1, n * S - 1), a - 30, a + 30, fill=255)
    for k, f in ((.34, 0), (.2, 255)): d.ellipse((c - R * k, c - R * k, c + R * k, c + R * k), fill=f)
    return im.rotate(180).resize((n, n), Image.BOX)
for tag, r in (("RS", 6), ("RB", 19)):
    im = sign(r); D = pack(im); o += ["#define %s_W %d" % (tag, im.width), "static const uint8_t %s_D[%d] = {%s};" % (tag, len(D), ",".join(map(str, D)))]
if len(sys.argv) > 5:                     # the install screen's: the name again
    t = open(sys.argv[5]).read(); im = name(q); D = pack(im); a = t.index("static const uint8_t SCR_LOGO[] = {"); b = t.index("};", a)
    L = ",\n".join("    " + ",".join(map(str, D[i:i + 32])) for i in range(0, len(D), 32)); t = t[:a] + "static const uint8_t SCR_LOGO[] = {\n" + L + " " + t[b:]
    import re; t = re.sub(r"SCR_LOGO_W \d+u", f"SCR_LOGO_W {im.width}u", t); t = re.sub(r"SCR_LOGO_H \d+u", f"SCR_LOGO_H {im.height}u", t); open(sys.argv[5], "w").write(t)
open(sys.argv[4], "w").write("\n".join(o) + "\n")
