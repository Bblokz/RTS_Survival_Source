"""Vertex colour for the edge blend: red = distance to the outer road edge, 0 at the edge, 1 from REACH_M inward.
    python rd_edge.py <plan dir> <out dir>
Copies the surface meshes (road chunks, junctions) of plan_<TAG>/meshes to <out dir>/meshes with an extra array "c".
Then run rd_fbx_blender.py on <out dir>. The edge is that of ALL pieces together, so chunk joints and junction overlaps
are not edges. Shell craters inside the road are filled first: they have their own broken slabs."""
import json, os, sys
import numpy as np
from PIL import Image, ImageDraw
from scipy import ndimage
REACH_M, CELL, HOLE_M2 = 4.0, 20.0, 160.0
plan, out = sys.argv[1:3]
os.makedirs(out + "/meshes", exist_ok=True)
info = json.load(open(plan + "/plan.json"))
pieces = {c["name"]: c for c in info["chunks"]}
surface = lambda z: np.isin(z["m"], [i for i, s in ((0, z["slots"][0]), (3, z["slots"][2] if len(z["slots"]) > 2 else ""))
                                     if str(s) in ("MI_BerlinRoad_M_A", "MI_BerlinRoad_D_A", "MI_BerlinRoad_S_A")])
data = {}
for n, c in pieces.items():
    z = dict(np.load(f"{plan}/meshes/{n}.npz"))
    data[n] = (z, z["v"][:, :2] + np.asarray(c["pivot"][:2]))
allv = np.concatenate([w for _, w in data.values()])
lo = allv.min(0) - 1000
size = np.ceil((allv.max(0) + 1000 - lo) / CELL).astype(int)
img = Image.new("L", tuple(size)); draw = ImageDraw.Draw(img)
for z, w in data.values():
    p = (w - lo) / CELL - 0.5
    # near-vertical faces (kerb sides, rails) add no area; every material counts as road
    for tri in p[z["f"]]:
        draw.polygon([tuple(q) for q in tri], fill=1)
road = np.asarray(img).astype(bool)
road = ndimage.binary_closing(road, iterations=2)
lab, count = ndimage.label(~road)
area = np.bincount(lab.ravel()) * (CELL / 100) ** 2
road |= (area < HOLE_M2)[lab] & (lab > 0)
dist = np.maximum(ndimage.distance_transform_edt(road) - 1.0, 0) * CELL / 100
print("grid", size, "road m2", int(road.sum() * (CELL / 100) ** 2), "holes filled", int((area < HOLE_M2).sum()))
Image.fromarray((np.clip(dist / REACH_M, 0, 1) * 255).astype(np.uint8)).save(out + "/edge.png")
for n, (z, w) in data.items():
    if not surface(z).any():
        continue
    p = (w - lo) / CELL - 0.5
    z["c"] = np.clip(ndimage.map_coordinates(dist, [p[:, 1], p[:, 0]], order=1) / REACH_M, 0, 1).astype(np.float32)
    np.savez_compressed(f"{out}/meshes/{n}.npz", **z)
print("written", len(os.listdir(out + "/meshes")))
