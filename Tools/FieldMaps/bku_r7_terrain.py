"""Round 7 terrain for Field_BerlinKanal: the saved map's landscape everywhere, the regenerated round-7 rubble mounds
only inside the rebuilt row-house blocks.

Why: bku_r6_gen.py always rebuilds from the pre-round-6 baseline plus a feature file; the feature state the 10:45 map
was saved with (hill, rail yard) is not reproducible, so a full regen lowered the hill by up to 4 m. Instead:
    old  = r7/old_*.raw   (bku_map_build export of the saved map, RTSShortsLandscapeLibrary.ExportLandscapeRegion)
    new  = terrain/BKU_*.raw as bku_r6_gen.py wrote them for rows_r7a
    out  = old + w * (new - old), w = 1 inside the rebuilt blocks (grown by GROW), easing to 0 over FEATHER cm
Writes terrain/BKU_height.raw + terrain/BKU_layer_*.raw (what step_reimport_terrain reads) after keeping the regen
output as r7/gen_*.raw; r7/blend_mask.png shows w.

    python bku_r7_terrain.py [rows tag, default r7a]
"""
import json
import os
import shutil
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

SAVED = "D:/UE5Projects/RTS_Survival/Saved/FieldMaps/BerlinKanal/"
R6, R7, TERRAIN = SAVED + "r6/", SAVED + "r7/", SAVED + "terrain/"
V = 883
LAYERS = ["BerlinRubble", "BerlinAsh", "BerlinCobble", "BerlinGlass", "BerlinScrub", "BerlinMud"]
GROW = 400.0        # cm past the block polygon that still takes the new mounds (skirts + aprons reach the kerb)
FEATHER = 800.0     # cm of ease to the old ground


def poly_mask(points):
    from PIL import ImageDraw
    img = Image.new("L", (V, V), 0)
    pts = [((x + 44100.0) / 100.0, (y + 44100.0) / 100.0) for x, y in points]
    ImageDraw.Draw(img).polygon(pts, fill=1)
    return np.array(img, dtype=bool)


def main():
    tag = sys.argv[1] if len(sys.argv) > 1 else "r7a"
    rows = json.load(open(R6 + "rows_%s.json" % tag))
    lay = json.load(open(TERRAIN + "BKU_layout.json"))
    ids = {b["id"] for b in rows["blocks"]}
    inside = np.zeros((V, V), dtype=bool)
    for r in lay["regions"]:
        if r["id"] in ids:
            inside |= poly_mask(r["points"])
    dist = ndimage.distance_transform_edt(~inside) * 100.0          # cm from the nearest block cell
    w = np.clip(1.0 - (dist - GROW) / FEATHER, 0.0, 1.0)
    w = w * w * (3.0 - 2.0 * w)                                     # smoothstep

    # keep the regen output once (never overwrite it with a blend)
    if not os.path.exists(R7 + "gen_height.raw"):
        shutil.copy2(TERRAIN + "BKU_height.raw", R7 + "gen_height.raw")
        for n in LAYERS:
            shutil.copy2(TERRAIN + "BKU_layer_%s.raw" % n, R7 + "gen_layer_%s.raw" % n)

    old = np.fromfile(R7 + "old_height.raw", dtype=np.uint16).reshape(V, V).astype(np.float64)
    new = np.fromfile(R7 + "gen_height.raw", dtype=np.uint16).reshape(V, V).astype(np.float64)
    cm = 100.0 / 128.0
    d = (new - old) * cm
    far = w == 0.0
    print("height new-old outside blend: max |d| %.0f cm, cells >20 cm %d; inside: mean %.0f max %.0f"
          % (np.abs(d[far]).max(), int((np.abs(d[far]) > 20).sum()), d[w > 0.99].mean(), d[w > 0.99].max()))
    out = old + w * (new - old)
    np.clip(np.round(out), 0, 65535).astype(np.uint16).tofile(TERRAIN + "BKU_height.raw")

    # paint: blend each layer, then renormalise so every vertex sums to 255
    ow = np.stack([np.fromfile(R7 + "old_layer_%s.raw" % n, dtype=np.uint8).reshape(V, V) for n in LAYERS]).astype(float)
    nw = np.stack([np.fromfile(R7 + "gen_layer_%s.raw" % n, dtype=np.uint8).reshape(V, V) for n in LAYERS]).astype(float)
    bw = ow + w[None] * (nw - ow)
    s = bw.sum(0)
    s[s == 0] = 1.0
    bw = bw * (255.0 / s)[None]
    q = np.floor(bw).astype(np.int32)
    rem = 255 - q.sum(0)                                          # hand the rounding remainder to the largest layer
    top = np.argmax(bw - q, axis=0)
    for k in range(len(LAYERS)):
        q[k] += np.where(top == k, rem, 0)
    for k, n in enumerate(LAYERS):
        np.clip(q[k], 0, 255).astype(np.uint8).tofile(TERRAIN + "BKU_layer_%s.raw" % n)
    print("paint: layer changes outside blend %d cells (should be 0)"
          % int((np.abs(q - ow).sum(0)[far] > 2).sum()))
    Image.fromarray((w * 255).astype(np.uint8)).save(R7 + "blend_mask.png")
    print("wrote blended terrain, blocks %d, blend cells %d" % (len(ids), int((w > 0).sum())))


if __name__ == "__main__":
    main()
