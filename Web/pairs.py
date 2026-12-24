"""pair.py out.jpg name name ...: the game's picture on the left, the browser's on the right"""
import sys; from PIL import Image
o, names = sys.argv[1], sys.argv[2:]; W, H = 640, 360; S = Image.new("RGB", (W * 2, H * len(names)))
for i, n in enumerate(names):
    for k, d in enumerate(("../Saved/Shots", ".obj/shots")):
        try: S.paste(Image.open(f"{d}/{n}.png").convert("RGB").resize((W, H)), (k * W, i * H))
        except Exception as e: print(n, d, e)
S.save(o, quality=88)
