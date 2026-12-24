"""sheet.py OUT cols a.png b.png ...  joins screenshots into one contact sheet"""
import sys
from PIL import Image
o, c, f = sys.argv[1], int(sys.argv[2]), sys.argv[3:]; w, h = 960, 540
s = Image.new("RGB", (w * c, h * ((len(f) + c - 1) // c)))
for i, p in enumerate(f): s.paste(Image.open(p).convert("RGB").resize((w, h), Image.LANCZOS), (i % c * w, i // c * h))
s.save(o)
