"""Draws DRIFTR's textures (signs, plates, tileable noise) into SourceArt/. Plain Python + PIL + numpy."""
import os, numpy as np
from PIL import Image, ImageDraw, ImageFont, ImageFilter
R = os.path.dirname(os.path.dirname(os.path.abspath(__file__))); OUT = os.path.join(R, "SourceArt")
JP = os.path.join(R, "Content/Fonts/DroidSansFallback.ttf"); EN = os.path.join(R, "Content/Fonts/Roboto-BlackItalic.ttf")
def font(p, s): return ImageFont.truetype(p, s)
def fnt(t, s): return font(JP if any(ord(c) > 0x2000 for c in t) else EN, s)
PAL = [(232,64,58),(70,165,235),(245,190,90),(240,238,230),(75,190,150),(240,125,60),(250,245,235),(110,150,225)]
INK = [(16,18,22),(14,24,38),(42,16,16),(14,30,28),(30,28,26)]

def text(img, xy, t, size, col, stroke=0, glow=True):
    f = fnt(t, size)
    if not glow:
        ImageDraw.Draw(img).text(xy, t, font=f, fill=col, anchor="mm", stroke_width=stroke, stroke_fill=col); return img
    lay = Image.new("RGB", img.size); d = ImageDraw.Draw(lay)
    d.text(xy, t, font=f, fill=col, anchor="mm", stroke_width=stroke, stroke_fill=col)
    out = np.asarray(img, float)
    out = out + np.asarray(lay.filter(ImageFilter.GaussianBlur(size * .16)), float) * .22
    return Image.fromarray(np.clip(np.maximum(out, np.asarray(lay, float)), 0, 255).astype("uint8"))

# Vertical signs, 8 x 2 cells of 256 x 1024
V = ["ラーメン","居酒屋","カラオケ","麻雀荘","寿司","喫茶店","銭湯","焼肉","餃子","酒場","質屋","電脳街","狐火","夜桜","薬局","峠茶屋"]
at = Image.new("RGB", (2048, 2048))
for i, t in enumerate(V):
    c = PAL[i % 8]; inv = i % 3 == 1; bg = c if inv else INK[i % 5]; fg = (20,8,24) if inv else c
    im = Image.new("RGB", (256, 1024), bg); d = ImageDraw.Draw(im)
    if not inv: d.rounded_rectangle((14,14,241,1009), 26, outline=PAL[(i+3) % 8], width=7)
    n = len(t); s = min(190, int(860 / n)); y0 = 512 - (n - 1) * s * .54
    for k, ch in enumerate(t):
        ch = "｜" if ch == "ー" else ch
        im = text(im, (128, y0 + k * s * 1.08), ch, s, fg, 5, not inv)
    at.paste(im, ((i % 8) * 256, (i // 8) * 1024))
at.save(f"{OUT}/T_SignsV.png")

# Horizontal signs, 4 x 8 cells of 512 x 256. Row 7 holds windscreen banners and the plate.
H = [("ラーメン 一番","24H"),("カラオケ館","KARAOKE"),("ゲームセンター","GAME"),("コンビニ 月","OPEN 24"),("ホテル 蓮","HOTEL"),("パチンコ","777"),("自動車整備","GARAGE"),("深夜食堂","MIDNIGHT"),
     ("珈琲","COFFEE"),("古本","BOOKS"),("中古タイヤ","TYRES"),("書店","BOOKS"),("おでん","ODEN"),("たこ焼き","TAKOYAKI"),("新町駅","SHINMACHI"),("駐車場","P"),
     ("花火","HANABI"),("電気街","DENKI"),("海鮮丼","SEAFOOD"),("猫カフェ","NEKO"),("雷神 RACING","RAIJIN"),("天狗タイヤ","TENGU"),("回転寿司","SUSHI"),("月光浴場","MOON"),
     ("峠 注意","SLOW"),("急カーブ","CURVE"),("展望台","VIEW"),("港","PORT")]
B = [("DRIFTR","#"),("NIGHT RUN","#"),("SIDEWAYS","#"),("PLATE","#")]
at = Image.new("RGB", (2048, 2048))
for i, (a, b) in enumerate(H):
    c = PAL[(i * 3 + 1) % 8]; inv = i % 4 == 2; bg = c if inv else INK[(i * 2) % 5]; fg = (20,8,24) if inv else c
    im = Image.new("RGB", (512, 256), bg); d = ImageDraw.Draw(im)
    if not inv: d.rounded_rectangle((10,10,501,245), 20, outline=PAL[(i * 3 + 4) % 8], width=6)
    im = text(im, (256, 104), a, min(130, int(455 / max(1, len(a.replace(' ',''))))), fg, 3, not inv)
    im = text(im, (256, 204), b, 48, (20,8,24) if inv else (255,245,235), 0, not inv)
    at.paste(im, ((i % 4) * 512, (i // 4) * 256))
for k, (a, _) in enumerate(B):
    im = Image.new("RGB", (512, 256), (12,10,18)); d = ImageDraw.Draw(im)
    if a == "PLATE":
        im = Image.new("RGB", (512, 256), (245,245,238)); d = ImageDraw.Draw(im)
        d.text((256,62), "新町 330", font=font(JP,64), fill=(16,92,60), anchor="mm", stroke_width=1); d.text((70,168), "す", font=font(JP,64), fill=(16,92,60), anchor="mm")
        d.text((300,166), "86-10", font=font(os.path.join(R,"Content/Fonts/Roboto-BoldCondensed.ttf"),132), fill=(16,92,60), anchor="mm")
    else: d.text((256,128), a, font=fnt(a, 150 if a == "DRIFTR" else 96), fill=(255,250,245), anchor="mm", stroke_width=1, stroke_fill=(255,250,245))
    at.paste(im, (k * 512, 7 * 256))
at.save(f"{OUT}/T_SignsH.png")

# Expressway signs, 2 x 4 cells of 1024 x 512
W2 = [("CITY CENTRE","Exit 1   1 km",0),("BAY TUNNEL","Keep left",0),("AIRPORT","Exit 3   2 km",1),("HARBOUR","Exit 4   600 m",0),("NORTH HILLS","Exit 5   1 km",0),("RING ROAD","All lanes",1),("SERVICES","Fuel   Food   4 km",1),("KUROKAMI","Exit 7   800 m",0)]
CB = os.path.join(R, "Content/Fonts/Roboto-BoldCondensed.ttf"); at = Image.new("RGB", (2048, 2048))
for i, (a, b, c) in enumerate(W2):
    im = Image.new("RGB", (1024, 512), (14, 60, 122) if c else (8, 92, 56)); d = ImageDraw.Draw(im); wh = (236, 240, 238); d.rounded_rectangle((14, 14, 1009, 497), 36, outline=wh, width=9)
    d.text((56, 170), a, font=font(CB, 168 if len(a) < 11 else 148), fill=wh, anchor="lm"); d.text((58, 372), b, font=font(CB, 104), fill=wh, anchor="lm")
    x, y = 900, 370; d.polygon([(x, y - 78), (x + 58, y - 8), (x + 22, y - 8), (x + 22, y + 74), (x - 22, y + 74), (x - 22, y - 8), (x - 58, y - 8)], fill=wh)
    at.paste(im, ((i % 2) * 1024, (i // 2) * 512))
at.save(f"{OUT}/T_Gantry.png")

# Tileable noise: R fbm, G cellular, B fine grain, A ridged
N = 512; rng = np.random.default_rng(86)
def fbm(b, o):
    f = np.fft.fftfreq(N)[:, None]**2 + np.fft.fftfreq(N)[None, :]**2; r = np.sqrt(f) * N
    amp = np.where((r >= b) & (r < b * 2**o), 1 / np.maximum(r, 1)**1.75, 0)
    x = np.real(np.fft.ifft2(np.fft.fft2(rng.standard_normal((N, N))) * amp)); s = np.argsort(np.argsort(x.ravel())).reshape(N, N)
    x = (x - x.mean()) / x.std(); return np.clip(x * .19 + .5, 0, 1)
from scipy.spatial import cKDTree
p = rng.random((170, 2)) * N; pp = np.concatenate([p + np.array([a, b]) * N for a in (-1,0,1) for b in (-1,0,1)])
yy, xx = np.mgrid[0:N, 0:N]; dd = cKDTree(pp).query(np.stack([xx.ravel(), yy.ravel()], 1))[0].reshape(N, N)
im = np.stack([fbm(3, 6), np.clip(dd / 38, 0, 1), fbm(40, 3), np.abs(fbm(4, 5) * 2 - 1)], -1)
Image.fromarray((im * 255).astype("uint8"), "RGBA").save(f"{OUT}/T_Noise.png")
print("textures ok")
