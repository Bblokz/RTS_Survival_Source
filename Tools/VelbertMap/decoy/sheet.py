"""python sheet.py out.jpg name name ... : contact sheet of previews, two in a row"""
import sys
from PIL import Image
P, w = "V:/RR_Velbert/decoy/pics/", 900
ims = [Image.open(P + n + ".jpg").convert("RGB").resize((w, w * 9 // 16)) for n in sys.argv[2:]]
s = Image.new("RGB", (2 * w, (len(ims) + 1) // 2 * w * 9 // 16))
for i, m in enumerate(ims):
    s.paste(m, (i % 2 * w, i // 2 * w * 9 // 16))
s.save(P + sys.argv[1], quality=88)
