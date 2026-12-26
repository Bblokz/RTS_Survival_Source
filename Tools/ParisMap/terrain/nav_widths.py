"""nav_widths.py <tag> <name> [picture]: narrowest open strip for a class at the stump, the wreck and the crown circle, from req/nav_grid.py.
The strip is where the middle of the tank may drive; the ground between the solid things is at least 4 m wider (2 m of clearance on each side)."""
import json, sys
import numpy as np
from scipy import ndimage

W = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/%s/%s_grid" % (sys.argv[1], sys.argv[2])
info = json.load(open(W + ".json"))
(x0, x1), (y0, y1), s = info["x"], info["y"], info["step"]
data = np.fromfile(W + ".bin", np.uint8).reshape(3, (y1 - y0) // s, (x1 - x0) // s).astype(bool)
WAYS = {"under the stump": ((-3700, -5000), (-12400, -5000)), "over the wreck": ((-4300, -5000), (6000, -3700)),
        "crown circle to the west": ((-4300, -4900), (-9000, -4500)), "crown circle to the south quay": ((-4300, -4900), (-5500, 300)),
        "crown circle to the north": ((-4300, -4900), (-6500, -9500)), "along the south quay street": ((-4000, -3200), (-4500, 300))}


def widest(free, a, b):
    """Widest way: the largest clearance at which both ends still hang together, and the tightest spot of it."""
    d = ndimage.distance_transform_edt(np.pad(free, 1))[1:-1, 1:-1] * s / 100.0
    near = lambda p: np.unravel_index(np.argmax(np.where(((yy - p[1]) ** 2 + (xx - p[0]) ** 2) < 500 ** 2, d, 0)), d.shape)
    yy, xx = np.mgrid[y0:y1:s, x0:x1:s]
    i, j, best = near(a), near(b), None
    for k in np.arange(0.25, 12.0, 0.25):
        lab, _ = ndimage.label(d >= k, np.ones((3, 3)))
        if not lab[i] or lab[i] != lab[j]:
            break
        best = k
    if best is None:
        return None, None
    lab, _ = ndimage.label(d >= best, np.ones((3, 3)))
    tight = np.argwhere((lab == lab[i]) & (d < best + 0.25))
    more, _ = ndimage.label(d >= best + 0.25, np.ones((3, 3)))
    spots = sorted({(int(x0 + c * s) // 500 * 500, int(y0 + r * s) // 500 * 500) for r, c in tight})
    return best * 2, spots[:6]


for free in data:                                                             # single closed cells are the measuring grid, not a wall
    lab, n = ndimage.label(~free)
    size = ndimage.sum(~free, lab, range(n + 1))
    free[size[lab] < 8] = True
for n, free in zip(info["names"], data):
    print(n)
    for way, (a, b) in WAYS.items():
        print("   %-32s %s m, tightest near %s" % ((way,) + widest(free, a, b)))
if len(sys.argv) > 3:
    from PIL import Image, ImageDraw
    h, l, c = data
    im = np.zeros(h.shape + (3,), np.uint8) + 40
    im[c] = (120, 90, 60); im[l] = (90, 120, 160); im[h] = (190, 200, 190)
    pic = Image.fromarray(im).resize((im.shape[1] * 3, im.shape[0] * 3), 0); dr = ImageDraw.Draw(pic); f = 3.0 / s
    for name, p in info["pieces"]:
        if "Stump" in name or "_Wreck" in name and name.startswith("PAR"): continue
        q = [((x - x0) * f, (y - y0) * f) for x, y in p]
        dr.polygon(q, outline=(230, 30, 30)); dr.text(q[0], name.replace("PAR_TOWER_", "").replace("PAR_CATACOMBS_", ""), fill=(200, 0, 0))
    for k in range(-14000, 10000, 1000): dr.text(((k - x0) * f, 2), str(k // 100), fill=(255, 255, 0))
    for k in range(-10000, 1000, 1000): dr.text((2, (k - y0) * f), str(k // 100), fill=(255, 255, 0))
    pic.save(sys.argv[3])
