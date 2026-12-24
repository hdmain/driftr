"""Draws SourceArt/T_Polska.png: the shop's logo, posters and Polish road signs. 2048 x 2048, cells of 256."""
import os, math
from PIL import Image, ImageDraw, ImageFont, ImageFilter
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); S = 2
F = "C:/Program Files/Epic Games/UE_5.8/Engine/Content/Slate/Fonts/Roboto-%s.ttf"
at = Image.new("RGBA", (2048, 2048), (0, 0, 0, 0))
YE, RE, BK, WH, BL, GR = (255, 212, 0), (214, 16, 30), (16, 16, 18), (250, 250, 248), (0, 82, 170), (0, 110, 60)
def fnt(s, w="Black"): return ImageFont.truetype(F % w, int(s * S))
def cell(w, h, bg=None):
    i = Image.new("RGBA", (w * S, h * S), (bg + (255,)) if bg else (0, 0, 0, 0)); return i, ImageDraw.Draw(i)
def put(i, x, y): at.paste(i.resize((i.width // S, i.height // S), Image.LANCZOS), (x, y))
def tx(d, x, y, t, s, c, w="Black", a="mm", **k): d.text((x * S, y * S), t, font=fnt(s, w), fill=c, anchor=a, **k)
def el(d, x, y, rx, ry, c, **k): d.ellipse([(x - rx) * S, (y - ry) * S, (x + rx) * S, (y + ry) * S], fill=c, **k)
def bug(d, x, y, r):
    # A ladybird from above, looking up and to the right
    def P(u, v): a = math.radians(32); return x + (u * math.cos(a) - v * math.sin(a)) * r, y + (u * math.sin(a) + v * math.cos(a)) * r
    for s in (-1, 1):
        for v0, v1 in ((-.45, -.75), (.05, .05), (.5, .85)): a, b = P(s * .8, v0), P(s * 1.22, v1); d.line([a[0] * S, a[1] * S, b[0] * S, b[1] * S], fill=BK, width=int(r * .11 * S))
        a, b = P(s * .2, -1.1), P(s * .5, -1.55); d.line([a[0] * S, a[1] * S, b[0] * S, b[1] * S], fill=BK, width=int(r * .08 * S)); el(d, *b, r * .09, r * .09, BK)
    el(d, *P(0, -.85), r * .55, r * .55, BK); el(d, x, y, r, r, RE, outline=BK, width=int(r * .07 * S))
    for s in (-1, 1): el(d, *P(s * .24, -1.08), r * .13, r * .13, WH)
    a, b = P(0, -.95), P(0, .97); d.line([a[0] * S, a[1] * S, b[0] * S, b[1] * S], fill=BK, width=int(r * .09 * S))
    for s in (-1, 1):
        for u, v, q in ((.42, -.42, .19), (.55, .15, .17), (.33, .60, .16)): el(d, *P(s * u, v), r * q, r * q, BK)
# 0: the long shop sign, 2048 x 512
i, d = cell(2048, 512, YE); bug(d, 290, 268, 150); tx(d, 1230, 252, "Biedronka", 330, RE); put(i, 0, 0)
# the round-cornered square one, 512 x 512
i, d = cell(512, 512, YE); bug(d, 250, 215, 112); tx(d, 256, 425, "Biedronka", 98, RE); put(i, 0, 512)
i, d = cell(1536, 256, RE); tx(d, 768, 128, "CODZIENNIE NISKIE CENY", 118, WH); put(i, 512, 512)
i, d = cell(768, 256, (245, 245, 240)); d.rectangle([0, 0, 768 * S - 1, 256 * S - 1], outline=BK, width=10 * S); tx(d, 384, 128, "KIOSK", 170, BL); put(i, 512, 768)
i, d = cell(768, 256, GR); d.rounded_rectangle([10 * S, 10 * S, 758 * S, 246 * S], 24 * S, outline=WH, width=8 * S); tx(d, 384, 128, "BIEDRONKOWO", 92, WH, "Bold"); put(i, 1280, 768)
# road signs, 256 x 256 with clear corners
def tri(d, up, edge, fill, w=30):
    p = [(128, 20), (246, 226), (10, 226)] if up else [(128, 236), (10, 30), (246, 30)]; c = (sum(a for a, _ in p) / 3, sum(b for _, b in p) / 3)
    d.polygon([(a * S, b * S) for a, b in p], fill=edge); k = 1 - w / 75; d.polygon([((c[0] + (a - c[0]) * k) * S, (c[1] + (b - c[1]) * k) * S) for a, b in p], fill=fill)
def sign(n, f): i, d = cell(256, 256); f(d); put(i, n % 8 * 256, 1024 + n // 8 * 256)
def dia(d):
    for r, c in ((122, BK), (117, WH), (84, YE)): d.polygon([(128 * S, (128 - r) * S), ((128 + r) * S, 128 * S), (128 * S, (128 + r) * S), ((128 - r) * S, 128 * S)], fill=c)
def stop(d):
    for r, c in ((126, WH), (118, RE)): d.polygon([((128 + r * math.cos(math.pi * (k + .5) / 4)) * S, (128 + r * math.sin(math.pi * (k + .5) / 4)) * S) for k in range(8)], fill=c)
    tx(d, 128, 130, "STOP", 84, WH, "BoldCondensed")
def lim(n):
    def f(d): el(d, 128, 128, 122, 122, RE); el(d, 128, 128, 94, 94, WH); tx(d, 128, 130, n, 118, BK, "Bold")
    return f
def park(d): d.rounded_rectangle([8 * S, 8 * S, 248 * S, 248 * S], 18 * S, fill=WH); d.rounded_rectangle([16 * S, 16 * S, 240 * S, 240 * S], 14 * S, fill=BL); tx(d, 128, 130, "P", 200, WH)
def bumps(d): tri(d, True, RE, YE); el(d, 98, 190, 27, 24, BK); el(d, 158, 190, 27, 24, BK); d.rectangle([62 * S, 186 * S, 194 * S, 204 * S], fill=BK)
def snow(d):
    tri(d, True, RE, YE)
    for k in range(3): a = math.pi * k / 3; d.line([(128 + 42 * math.cos(a)) * S, (155 + 42 * math.sin(a)) * S, (128 - 42 * math.cos(a)) * S, (155 - 42 * math.sin(a)) * S], fill=BK, width=9 * S)
def cross(d):
    d.rounded_rectangle([8 * S, 8 * S, 248 * S, 248 * S], 18 * S, fill=WH); d.rounded_rectangle([16 * S, 16 * S, 240 * S, 240 * S], 14 * S, fill=BL); d.polygon([(128 * S, 38 * S), (222 * S, 212 * S), (34 * S, 212 * S)], fill=WH)
    el(d, 132, 88, 11, 11, BK)
    for q in ((130, 100, 124, 145), (124, 145, 104, 192), (124, 145, 150, 190), (128, 108, 104, 130), (130, 108, 156, 128)): d.line([v * S for v in q], fill=BK, width=11 * S)
    for k in range(5): d.rectangle([(62 + k * 30) * S, 197 * S, (74 + k * 30) * S, 208 * S], fill=BK)
def bus(d): d.rounded_rectangle([8 * S, 8 * S, 248 * S, 248 * S], 18 * S, fill=BL); d.rectangle([40 * S, 40 * S, 216 * S, 216 * S], fill=WH); d.rounded_rectangle([58 * S, 88 * S, 198 * S, 166 * S], 10 * S, fill=BK); [d.rectangle([(68 + k * 31) * S, 98 * S, (92 + k * 31) * S, 126 * S], fill=WH) for k in range(4)]; [el(d, x, 168, 14, 14, BK) for x in (88, 168)]
for n, f in enumerate([dia, lambda d: tri(d, False, RE, YE), stop, lim("40"), park, bumps, snow, cross, lim("50"), bus]): sign(n, f)
def plate(n, w, t, bg, c, s): i, d = cell(w, 256, bg); d.rectangle([0, 0, w * S - 1, 256 * S - 1], outline=c, width=8 * S); tx(d, w / 2, 128, t, s, c); put(i, n % 8 * 256, 1024 + n // 8 * 256)
plate(10, 768, "WYJAZD", WH, BK, 130); plate(13, 768, "OTWARTE 6\u201323", YE, RE, 92)
# posters
def poster(k, a, b, c, bg, fg):
    i, d = cell(512, 512, bg); tx(d, 256, 80, a, 76, fg); d.ellipse([60 * S, 140 * S, 452 * S, 430 * S], fill=YE if bg != YE else RE); m = RE if bg != YE else WH; tx(d, 292, 290, b, 210, m, a="rm"); tx(d, 302, 235, c, 96, m, a="lm"); tx(d, 307, 330, "z\u0142", 60, m, a="lm"); tx(d, 256, 470, "SUPERCENA", 60, fg); put(i, k * 512, 1536)
poster(0, "MAS\u0141O 200 g", "4", "99", RE, WH); poster(1, "P\u0104CZEK", "0", "99", YE, RE); poster(2, "PIEROGI 1 kg", "9", "49", GR, WH)
i, d = cell(512, 512, YE); tx(d, 256, 120, "SKUP AUT", 96, BK); tx(d, 256, 250, "KA\u017bDY STAN", 74, RE); tx(d, 256, 370, "GOT\u00d3WKA OD R\u0118KI", 52, BK); tx(d, 256, 445, "DOJAZD GRATIS", 52, BK); put(i, 1536, 1536)
at.save(os.path.join(R, "SourceArt/T_Polska.png"))
