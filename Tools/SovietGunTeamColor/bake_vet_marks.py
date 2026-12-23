"""Veteran guns: takes the Gvardiya star, Guards badge, St George ribbon and gold rings out of the band. Replays the
placement of the veteran paint (d5paint.py / b4paint.py in Saved/T34RankCamo, nothing there is written) and records the
exact stamp shapes. Run after bake_masks.py. Output: masks/T_GunBand_<Set>_Vet.png = T_GunBand_<Set> without the marks.
Usage: bake_vet_marks.py <Set ...>, one kind per call: the B4_ sets or the other guns."""
import os, sys
import numpy as np
from PIL import Image, ImageFilter
R = "D:/UE5Projects/RTS_Survival/Saved/T34RankCamo/"
MASKS = "D:/UE5Projects/RTS_Survival/Saved/SovietGunTeamColor/masks/T_GunBand_%s.png"
names = sys.argv[1:]
is_b4 = names[0].startswith("B4_")
assert all(n.startswith("B4_") == is_b4 for n in names), "B-4 sets and other guns use other part folders: separate calls"
sys.path.insert(0, R + "b4/scripts")
import b4paint as lib
if not is_b4:
    sys.path.insert(0, R + "tw/scripts"); import d5paint as d5
keep = None
real_put = lib.put


def put(c, layer, image, *a, **k):
    changed = real_put(c, layer, image, *a, **k)
    alpha = np.asarray(image.convert("RGBA"))[..., 3]; z = np.zeros((c.count, 3))
    real_put(c, z, Image.fromarray(np.dstack([np.full(alpha.shape + (3,), 255, "uint8"), alpha])), *a, **k)
    keep[:] = np.maximum(keep, z[:, 0])
    return changed


def record(function):
    def wrapped(*a, **k):
        m = function(*a, **k); keep[m] = 1.0
        return m
    return wrapped


lib.put = put
if is_b4:
    lib.ribbon_band = record(lib.ribbon_band)
else:
    d5.ribbon = record(d5.ribbon)
for n in names:
    c = (lib.twcamo if is_b4 else d5.tw).Canvas(n); keep = np.zeros(c.count)
    if is_b4:
        lib.D5_gvardiya(n, c, (c.pos * 100).astype(np.float32), c.nrm.astype(np.float32))
    else:
        d5.tw.Canvas, real = (lambda part: c), d5.tw.Canvas
        d5.paint(n); d5.tw.Canvas = real
    for design_part, marks in lib.MARKS.items():
        if design_part[1] == n and "rings" in marks:
            keep[marks["rings"][0]] = 1.0
    full = np.zeros(c.used.shape, "float32"); full[c.ys, c.xs] = keep
    band = Image.open(MASKS % n); size = band.size[0]
    # a texel of margin, so the band's filtering does not tint the rim of a mark
    k = np.asarray(Image.fromarray((full * 255).astype("uint8")).filter(ImageFilter.MaxFilter(3)).resize((size, size), Image.BOX), float)[..., None] / 255
    a = np.asarray(band, float); out = a * [1, 1, 1]; out[..., :2] *= 1 - k
    Image.fromarray(out.round().astype("uint8")).save(MASKS % (n + "_Vet"))
    print("%s: marks on %.2f %% of the texture, band texels kept clean %.1f %%" % (n, 100 * (full > .5).mean(), 100 * ((a[..., 0] > 60) & (k[..., 0] > .5)).sum() / max((a[..., 0] > 60).sum(), 1)), flush=True)
