"""System python: tonemaps the EXR captures of a polish round (wismut_polish.shots) to PNG and builds contact sheets.

    python Source/Tools/EnemyItemMaps/wismut_shots.py r1
"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "FieldMaps"))
import dfs_tonemap  # noqa: E402
from PIL import Image, ImageDraw  # noqa: E402

POLISH = "D:/UE5Projects/RTS_Survival/Saved/EnemyItemMaps/WismutPlateau/polish/"


def run(tag):
    d = POLISH + tag + "/"
    pngs = []
    for name in sorted(f[:-4] for f in os.listdir(d) if f.endswith(".exr")):
        pngs.append(dfs_tonemap.tonemap(d + name + ".exr")[0])
    tiles = []
    for p in pngs:
        im = Image.open(p).convert("RGB")
        im.thumbnail((640, 640))
        tiles.append((os.path.basename(p)[:-4], im))
    cols = 4
    rows = (len(tiles) + cols - 1) // cols
    sheet = Image.new("RGB", (640 * cols, 400 * rows + 30), (20, 18, 16))
    dr = ImageDraw.Draw(sheet)
    dr.text((8, 8), "EnemyItem_WismutPlateau polish %s" % tag, fill=(240, 230, 210))
    for i, (n, im) in enumerate(tiles):
        x, y = (i % cols) * 640, 30 + (i // cols) * 400
        sheet.paste(im.crop((0, 0, 640, min(im.height, 400))), (x, y))
        dr.text((x + 6, y + 6), n, fill=(255, 220, 120))
    sheet.save(d + "sheet_%s.jpg" % tag, quality=88)
    return pngs


if __name__ == "__main__":
    for t in sys.argv[1:]:
        print(len(run(t)), "shots", t)
