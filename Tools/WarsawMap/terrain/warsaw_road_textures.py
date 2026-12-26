"""Avenue atlas for Warsaw: a copy of Berlin's M_A with calmer holes. Berlin's mask marks the rims of the holes in the asphalt as wet, and the sun made white
glints of them; nineteen holes in 40 m repeated along every avenue. Here: no wet rims, darker setts in the holes, half of the holes, in two groups, and a darker tram bed.
Reads the Berlin atlas pictures, writes Saved/Warsaw/terrain/texsrc/T_WAR_Road_M_A_{BC,N,M}.png."""
import numpy as np
from PIL import Image
from scipy import ndimage

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinRoads/Concepts/atlas/T_BerlinRoad_M_A_%s.png"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/terrain/texsrc/T_WAR_Road_M_A_%s.png"
bc, n, m = (np.asarray(Image.open(SRC % s).convert("RGB")).astype(float) for s in ("BC", "N", "M"))
h, w = m.shape[:2]
x = np.arange(w)[None] / w
lane = ((x > 0.236) & (x < 0.384)) | ((x > 0.616) & (x < 0.764))                    # asphalt between kerb and tram bed
hole = ndimage.binary_closing(np.pad((m[..., 2] > 110.0) & lane, ((60, 60), (0, 0)), mode="wrap"), iterations=3)[60:-60]
label, count = ndimage.label(hole)
grown = ndimage.binary_dilation(hole, iterations=5) & lane
keep = np.zeros((h, w), bool)
kept = 0
for k in range(1, count + 1):
    r, c = np.nonzero(label == k)
    left = c.mean() < w / 2
    if len(r) > 40 and (0.36 < r.mean() / h < 0.53 if left else 0.62 < r.mean() / h < 0.84):
        keep |= label == k
        kept += 1
drop = grown & ~(ndimage.binary_dilation(keep, iterations=5) & lane)
for shift in (int(h * f) for f in (0.13, 0.21, 0.31, 0.44, 0.57, 0.71, 0.83)):         # the asphalt of another place in the same lane covers a dropped hole
    clean = drop & ~np.roll(grown, shift, 0)
    for a in (bc, n, m):
        a[clean] = np.roll(a, shift, 0)[clean]
    drop = drop & ~clean
soft = np.clip(ndimage.gaussian_filter(keep.astype(float), 1.2), 0.0, 1.0)[..., None]
bc *= 1.0 - 0.25 * soft
bed = ((x > 0.384) & (x < 0.616)).astype(float)[..., None]
bc *= 1.0 - 0.15 * bed
dry = np.median(m[:, int(0.40 * w):int(0.60 * w)].reshape(-1, 3), 0)                   # the mask of the dry setts in the tram bed
inside = ndimage.binary_dilation(keep, iterations=2) & lane
m[inside] = dry
for name, a in (("BC", bc), ("N", n), ("M", m)):
    Image.fromarray(np.clip(np.round(a), 0, 255).astype(np.uint8)).save(OUT % name)
print("holes", count, "kept", kept, "not covered", int(drop.sum()), "dry mask", dry)
