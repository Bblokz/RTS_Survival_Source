"""SK_Greenhouse round 3: the painted floor lettering atlas (one room name per row, worn paint in a frame).

    python gh_floor_marks.py   ->  Saved/SkirmishMaps/Greenhouse/decals/T_GH_FloorMarks.png  (2048 x 2048, 8 rows)

One channel: the paint's coverage. gh_path_decal_build.py imports it and makes MI_GH_FloorMark_<NN>_<Name>; a placed
decal is 8 : 1 (a row is 2048 x 256). Row order = WORDS; gh_terrain_gen.py places them by room id.
"""
import os
import random

from PIL import Image, ImageDraw, ImageFilter, ImageFont

OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/decals"
# room id -> painted name (the map's own German, as on the lobby name GLASHAUS)
WORDS = [("dome", "SCHAUHAUS"), ("potting_hall", "TOPFHALLE"), ("shipping_hall", "VERSAND"),
         ("nursery_gallery", "ANZUCHT"), ("fern_ravine", "FARNSCHLUCHT"), ("propagation_lab", "LABOR"),
         ("orchid_court", "ORCHIDEEN"), ("boiler_wing", "KESSELHAUS")]
W, ROW = 2048, 256


def main():
    os.makedirs(OUT, exist_ok=True)
    font = ImageFont.truetype("C:/Windows/Fonts/bahnschrift.ttf", 176)
    try:
        font.set_variation_by_name("Bold SemiCondensed")
    except Exception:
        try:
            font.set_variation_by_name("Bold")
        except Exception:
            pass
    atlas = Image.new("L", (W, ROW * len(WORDS)), 0)
    for i, (_room, word) in enumerate(WORDS):
        row = Image.new("L", (W, ROW), 0)
        dr = ImageDraw.Draw(row)
        box = dr.textbbox((0, 0), word, font=font)
        tw, th = box[2] - box[0], box[3] - box[1]
        gap = max(0.0, min(26.0, (W - 300 - tw) / max(1, len(word) - 1)))          # letter spacing fills the row
        total = tw + gap * (len(word) - 1)
        x = (W - total) / 2.0 - box[0]
        y = (ROW - th) / 2.0 - box[1]
        for ch in word:
            dr.text((x, y), ch, font=font, fill=255)
            x += dr.textlength(ch, font=font) + gap
        x0, x1 = (W - total) / 2.0 - 70, (W + total) / 2.0 + 70
        # frame: two bars with end ticks
        dr.rectangle((x0, 14, x1, 30), fill=255)
        dr.rectangle((x0, ROW - 30, x1, ROW - 14), fill=255)
        dr.rectangle((x0, 14, x0 + 16, 70), fill=255)
        dr.rectangle((x1 - 16, 14, x1, 70), fill=255)
        dr.rectangle((x0, ROW - 70, x0 + 16, ROW - 14), fill=255)
        dr.rectangle((x1 - 16, ROW - 70, x1, ROW - 14), fill=255)
        # worn paint: soft edge, speckle, a few scuffs
        rng = random.Random("gh:marks:%d" % i)
        row = row.filter(ImageFilter.GaussianBlur(1.2))
        noise = Image.effect_noise((W // 4, ROW // 4), 70).resize((W, ROW), Image.BICUBIC)
        fine = Image.effect_noise((W, ROW), 60)
        px, pn, pf = row.load(), noise.load(), fine.load()
        for yy in range(ROW):
            for xx in range(W):
                v = px[xx, yy]
                if v:
                    wear = (pn[xx, yy] - 128) / 128.0 * 0.3 + (pf[xx, yy] - 128) / 128.0 * 0.25
                    px[xx, yy] = max(0, min(255, int(v * (0.92 + wear))))
        dr = ImageDraw.Draw(row)
        for _ in range(4):                                               # tyre / track scuffs across the paint
            sx = rng.uniform(x0, x1)
            w_ = rng.uniform(6, 16)
            sl = rng.uniform(-60, 60)
            dr.polygon([(sx, 0), (sx + w_, 0), (sx + w_ + sl, ROW), (sx + sl, ROW)], fill=0)
        row = row.filter(ImageFilter.GaussianBlur(0.7))
        atlas.paste(row, (0, i * ROW))
    path = OUT + "/T_GH_FloorMarks.png"
    atlas.save(path)
    print("wrote", path, atlas.size, [w for _r, w in WORDS])


if __name__ == "__main__":
    main()
