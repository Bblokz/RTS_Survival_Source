"""Before/after contact sheet for the Field_OreViadukt polish rounds (system python).

    python Source/Tools/FieldMaps/ovk_before_after.py   -> polish/before_after.png (r0 vs final, RTS views)
                                                           polish/before_after_oblique.png (r2 vs final, oblique views; r0 had none)
"""
import os

from PIL import Image, ImageDraw

POLISH = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/OreViadukt/polish/"
TILE = (880, 495)


def sheet(before, after, names, out, title):
    rows = [n for n in names if os.path.exists(POLISH + before + "/" + n + ".png") and os.path.exists(POLISH + after + "/" + n + ".png")]
    W, H = TILE[0] * 2 + 30, 50 + len(rows) * (TILE[1] + 10)
    im = Image.new("RGB", (W, H), (20, 18, 16))
    dr = ImageDraw.Draw(im)
    dr.text((10, 10), title, fill=(240, 230, 210))
    dr.text((10, 30), "before: " + before, fill=(255, 220, 120))
    dr.text((TILE[0] + 20, 30), "after: " + after, fill=(255, 220, 120))
    for r, n in enumerate(rows):
        y = 50 + r * (TILE[1] + 10)
        for c, tag in enumerate((before, after)):
            t = Image.open(POLISH + tag + "/" + n + ".png").convert("RGB")
            if n == "top":
                t = t.resize((TILE[1], TILE[1]))
                tile = Image.new("RGB", TILE, (20, 18, 16))
                tile.paste(t, ((TILE[0] - TILE[1]) // 2, 0))
                t = tile
            else:
                t = t.resize(TILE)
            x = 10 + c * (TILE[0] + 10)
            im.paste(t, (x, y))
            dr.text((x + 6, y + 6), "%s  %s" % (n, tag), fill=(255, 220, 120))
    im.save(out)
    return out


if __name__ == "__main__":
    print(sheet("r0", "final", ["top", "viaduct", "depot_stop", "rim_road", "trestle_bend", "shaft7_ford", "player_start",
                                "entry_west"], POLISH + "before_after.png", "Field_OreViadukt polish: before (r0) / after (final)"))
    print(sheet("r2", "final", ["obl_abutment", "obl_rimwoods", "obl_heap", "obl_crag", "obl_ford", "obl_trestle", "obl_depot"],
                POLISH + "before_after_oblique.png", "Field_OreViadukt polish oblique views: round 2 / final"))
