"""atmo_sheet.py <tag> <out name> <picture names...>   puts pictures of run_look.sh side by side, two in a row"""
import sys

from PIL import Image

D = "D:/UE5Projects/RTS_Survival/Saved/Paris/atmo/%s/" % sys.argv[1]
ims = [Image.open(D + n + ".png").convert("RGB") for n in sys.argv[3:]]
w, h = 960, 540
s = Image.new("RGB", (w * 2, h * ((len(ims) + 1) // 2)))
for i, m in enumerate(ims):
    s.paste(m.resize((w, h), Image.LANCZOS), (i % 2 * w, i // 2 * h))
s.save(D + sys.argv[2] + ".png")
