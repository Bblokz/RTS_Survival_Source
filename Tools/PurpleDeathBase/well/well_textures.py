"""After build_well.py: fills the space between the UV islands, and writes the movement textures, their manifest and the places to check.
One column for every moving vertex and one that never moves; the loop, then the sleep below it. A moment takes "blocks" rows, because 4595 columns are too wide.
Offset: way from the mesh in cm (Unreal's axes), alpha = how far the skin is stretched.   Turn: normal, alpha = 0 where the mesh's own normal counts (slabs, still skin)."""
import json, os
os.environ["OPENCV_IO_ENABLE_OPENEXR"] = "1"
import cv2
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/well/"; TEX = OUT + "tex/"; UE = np.array((1.0, -1.0, 1.0))
empty = np.asarray(Image.open(TEX + "raw_empty.png")) > 0; i = distance_transform_edt(empty, return_distances=False, return_indices=True)
for k in "DNM": Image.fromarray(np.asarray(Image.open(TEX + "raw_%s.png" % k))[i[0], i[1]]).save(TEX + "T_PD_WormWell_%s.png" % k)
z = np.load(OUT + "shape.npz"); rest, F, ids, move = z["rest"], z["faces"], z["moving"], z["offset"]; R, cols = len(move), len(ids) + 1; blocks = -(-cols // 4096); W = -(-cols // blocks); size = W * blocks
offset, turn = np.zeros((R * size, 4), np.float32), np.zeros((R * size, 4), np.uint8); turn[:, :3] = 128
for r in range(R):
    p = rest.copy(); p[ids] += move[r]; f = np.cross(p[F[:, 1]] - p[F[:, 0]], p[F[:, 2]] - p[F[:, 0]]); n = np.zeros_like(p)
    for k in range(3):
        for a in range(3): n[:, a] += np.bincount(F[:, k], f[:, a], len(p))
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12; at = r * size
    offset[at:at + len(ids), :3] = move[r] * 100 * UE; offset[at:at + len(ids), 3] = z["stretch"][r] / 255
    turn[at:at + len(ids), :3] = np.round((n[ids] * UE * .5 + .5) * 255); turn[at:at + len(ids), 3] = np.where(z["stone"][ids], 0, 255)
o = offset.reshape(R * blocks, W, 4); path = TEX + "T_PD_WormWell_Offset.exr"
assert cv2.imwrite(path, o[..., [2, 1, 0, 3]], [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_HALF])
far = np.abs(cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., [2, 1, 0, 3]] - o).max(); assert far < .1, far
Image.fromarray(turn.reshape(R * blocks, W, 4), "RGBA").save(TEX + "T_PD_WormWell_Turn.png")
box = lambda q: [np.round(q.min(0), 1).tolist(), np.round(q.max(0), 1).tolist()]; r_ = rest * 100 * UE; every = np.concatenate([r_, (r_[ids][None] + move * 100 * UE).reshape(-1, 3)]); mesh = json.load(open(OUT + "mesh.json"))
json.dump(dict(texture=[W, R * blocks], blocks=blocks, still=len(ids), rows=R, loop=int(z["rows"][0]), sleep=int(z["rows"][1]), rows_per_second=float(z["rate"]), rest_box=box(r_), all_box=box(every),
               mouths=[dict(place=np.round(np.array(m["place"]) * 100 * UE, 1).tolist(), start=m["start"]) for m in mesh["mouths"]]), open(OUT + "manifest.json", "w"), indent=1)
json.dump(dict(rest=np.round(r_[ids], 2).tolist(), asleep=np.round(r_[ids] + move[-1] * 100 * UE, 2).tolist()), open(OUT + "columns.json", "w"))
print("TEXTURES_DONE", W, R * blocks, "blocks", blocks, "half float error %.3f cm" % far, "rest", box(r_), "all", box(every), "empty %.2f" % empty.mean())
