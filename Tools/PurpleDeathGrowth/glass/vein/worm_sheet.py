"""Puts the drawings of worm_glass.py on one sheet: Saved/PurpleFaction/units/glass_lines/WormGlass.jpg. A = long cords, B = rings, C = net; four worms, near and in the player's picture."""
import os
from PIL import Image, ImageDraw, ImageFont, ImageEnhance
D = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/glass_lines/"
F = lambda n, b=True: ImageFont.truetype("C:/Windows/Fonts/%s.ttf" % ("arialbd" if b else "arial"), n)
W, G, NEAR, GAME, BAR, HEAD = 792, 12, 530, 370, 62, 150
rows = [("burrower", "Burrower"), ("reclaimer", "Reclaimer, plates of black volcanic glass"), ("lasher", "Lasher"), ("runner", "Root Runner")]
cols = [("A", "Long cords"), ("B", "Rings"), ("C", "Net to the jaws")]
sheet = Image.new("RGB", (3 * W + 2 * G, HEAD + 4 * (BAR + NEAR + GAME + 6 + G)), (17, 16, 19)); d = ImageDraw.Draw(sheet)
for i, (l, t) in enumerate(cols):
    x = i * (W + G); d.text((x + 18, 6), l, font=F(128), fill=(232, 60, 60)); d.text((x + 140, 44), t, font=F(64), fill=(240, 238, 235))


def fit(im, w, h, up=0.5):
    k = max(w / im.width, h / im.height); im = im.resize((round(im.width * k), round(im.height * k)), Image.LANCZOS); x, y = (im.width - w) // 2, int((im.height - h) * up); return im.crop((x, y, x + w, y + h))


for r, (key, name) in enumerate(rows):
    y = HEAD + r * (BAR + NEAR + GAME + 6 + G); d.text((18, y + 6), name, font=F(44), fill=(240, 238, 235)); d.text((3 * W + 2 * G - 18, y + 14), "upper: near    lower: as the player sees it", font=F(34, False), fill=(170, 165, 170), anchor="ra")
    for i, (l, _) in enumerate(cols):
        x = i * (W + G)
        for v, h, yy in (("near", NEAR, y + BAR), ("game", GAME, y + BAR + NEAR + 6)):
            p = D + "draw/%s_%s.%s.png" % (key, l, v)
            if os.path.exists(p): sheet.paste(fit(ImageEnhance.Brightness(Image.open(p).convert("RGB")).enhance(1.12), W, h), (x, yy))
        d.text((x + 14, y + BAR + 4), l, font=F(76), fill=(232, 60, 60), stroke_width=3, stroke_fill=(10, 8, 10))
sheet.save(D + "WormGlass.jpg", quality=90); print(sheet.size, os.path.getsize(D + "WormGlass.jpg") // 1024, "KB")
