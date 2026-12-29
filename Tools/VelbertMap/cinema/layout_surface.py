"""Makes surface.json from the layout, so that preview.py and check_cinema.py work before the map exists. CPU only, about 20 s.

    python -X utf8 -B layout_surface.py

Same format as check_on_map.py writes from the real map; that one replaces this file.
"""
import json

import numpy as np
from PIL import Image, ImageDraw

import camera as cam

STEP, HALF = 200, (30000, 37500)


def grid():
    x, y = np.meshgrid(np.arange(-HALF[0], HALF[0] + 1, STEP), np.arange(-HALF[1], HALF[1] + 1, STEP), indexing="ij")
    return x.astype(float), y.astype(float)


def mask(shape, polygon=None, line=None, width=0):
    """Cells inside a polygon, or within half a width of a line."""
    image = Image.new("L", (shape[1], shape[0]))
    pen = ImageDraw.Draw(image)
    dots = [((p[1] + HALF[1]) / STEP, (p[0] + HALF[0]) / STEP) for p in polygon or line]
    if polygon:
        pen.polygon(dots, fill=1)
    else:
        pen.line(dots, fill=1, width=max(1, round(width / STEP)), joint="curve")
    return np.array(image, bool)


def main():
    x, y = grid()
    top = np.array([[cam.height(a, b) for a, b in zip(row_x, row_y)] for row_x, row_y in zip(x, y)])
    names, owner = [""], np.zeros(x.shape, int)

    def own(cells, name):
        if name not in names:
            names.append(name)
        owner[cells] = names.index(name)

    own(top > 600, "G_HILL")
    own(top < -300, "G_BED")
    for region in cam.DATA["regions"]:
        look, shape = region.get("look"), region.get("polygon")
        if shape and look in ("burnt", "field", "ash"):
            own(mask(x.shape, polygon=shape), "G_" + look.upper())
    for path in cam.DATA["paths"]:
        if path["kind"] in ("road", "rail"):
            own(mask(x.shape, line=path["points"], width=path["width"]), "G_" + path["kind"].upper())
    for feature in cam.SPANS + cam.RAMPS:
        own(mask(x.shape, line=feature["ends"], width=feature["width"]), "G_BRIDGE" if feature.get("span") else "G_ROAD")
    for name, shape, _, high in cam.blocks():
        cells = mask(x.shape, polygon=shape)
        top[cells] = high
        own(cells, "B_" + name)
    data = {"map": "layout", "step": STEP, "half": HALF, "names": names, "heights": [round(v) for v in top.ravel()],
            "owners": owner.ravel().tolist()}
    cam.OUT.mkdir(parents=True, exist_ok=True)
    (cam.OUT / "surface.json").write_text(json.dumps(data), encoding="utf-8")
    print("surface.json from the layout:", x.shape, len(names), "names")


if __name__ == "__main__":
    main()
