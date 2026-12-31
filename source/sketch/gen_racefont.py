"""app/racefont.h: 2 bits a pixel. The titles and values in Tektur, the start screen's name in Anton, the small text in Barlow Semi Condensed (all OFL 1.1).
usage: gen_racefont.py ANTON.woff2 BARLOW.woff2 TEKTUR.woff2 OUT.h (needs Pillow, fonttools, brotli)"""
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
anton, barlow, tektur = [load(p) for p in sys.argv[1:4]]
o = ["/* made by sketch/gen_racefont.py: Anton (Copyright 2020 The Anton Project Authors), Tektur (Copyright 2023 The Tektur Project Authors) and Barlow Semi Condensed (Copyright 2017 The Barlow Project",
     " * Authors), SIL Open Font License 1.1 (samples/CREDITS.md). 2 bits a pixel, a glyph after another, row by row. */",
     "typedef struct { uint16_t at; uint8_t w, adv; int8_t l; } glyph2_t;"]
UP = "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
face(o, "RF", tektur, 9, 0, " !#%&'()+,-./0123456789:<=>?" + UP + "abdijmsu", 0)
face(o, "XF", barlow, 8, 0, " !#%&'()+,-./0123456789:<=>?" + UP + UP.lower(), 1)
LEAN = 0.24                               # the name leans forward, its shades too
def name(q):
    t = ImageFont.truetype(io.BytesIO(anton), q * 4); x = 40 * 4; im = Image.new("L", (280 * 4, 90 * 4), 0)
    for c in "ROXDRUM": ImageDraw.Draw(im).text((x, -t.getbbox("H")[1] + 4 * 4), c, font=t, fill=255); x += t.getlength(c) + 2 * 4
    im = im.transform(im.size, Image.AFFINE, (1, LEAN, -LEAN * im.height / 2, 0, 1, 0), Image.BICUBIC).resize((280, 90), Image.BOX)
    return im.crop(im.getbbox())
q = 20
while name(q + 1).width <= 196: q += 1
im = name(q); D = pack(im)
o += [f"#define RL_W {im.width}\n#define RL_H {im.height}", "static const uint8_t RL_D[%d] = {%s};" % (len(D), ",".join(map(str, D)))]
open(sys.argv[4], "w").write("\n".join(o) + "\n"); print("name", im.size, len(D), "B")
