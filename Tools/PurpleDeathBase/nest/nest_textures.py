"""After build_nest.py: fills the space between the UV islands, writes the movement textures, the manifest and the places to check.
Offset: way from the mesh in cm, Unreal's axes.   Turn: how far the normal turns away from the mesh's own one, as (d * 127 + 128) / 255.
Both hold LAYERS that the shader adds up: idle, one clip for each cup, cut off, and the swelling of the heartbeat (one row)."""
import json, os
os.environ["OPENCV_IO_ENABLE_OPENEXR"] = "1"
import cv2
import numpy as np
from PIL import Image
from scipy.ndimage import distance_transform_edt
B = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/"; OUT = B + "nest/"; TEX = OUT + "tex/"; UE = np.array((1.0, -1.0, 1.0))
empty = np.asarray(Image.open(TEX + "raw_empty.png")) > 0; i = distance_transform_edt(empty, return_distances=False, return_indices=True)
for k in "DNM": Image.fromarray(np.asarray(Image.open(TEX + "raw_%s.png" % k))[i[0], i[1]]).save(TEX + "T_PD_Nest_%s.png" % k)
z, mesh = np.load(OUT + "shape.npz"), json.load(open(OUT + "mesh.json")); rest, F, ids, move = z["rest"], z["faces"], z["moving"], z["offset"]; R, W = len(move), len(ids) + 1; assert W <= 4096


def normals(p):
    f = np.cross(p[F[:, 1]] - p[F[:, 0]], p[F[:, 2]] - p[F[:, 0]]); n = np.stack([sum(np.bincount(F[:, k], f[:, a], len(p)) for k in range(3)) for a in range(3)], 1); return n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-12)


still = normals(rest); offset, turn = np.zeros((R, W, 4), np.float32), np.full((R, W, 4), 128, np.uint8); turn[..., 3] = 255; most = 0
for r in range(R):
    p = rest.copy(); p[ids] += move[r]; d = (normals(p) - still)[ids] * UE; most = max(most, np.quantile(np.abs(d), .999)); offset[r, :-1, :3] = move[r] * 100 * UE; turn[r, :-1, :3] = np.clip(np.round(d * 127) + 128, 1, 255)
path = TEX + "T_PD_Nest_Offset.exr"; assert cv2.imwrite(path, offset[..., [2, 1, 0, 3]], [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_HALF]); far = np.abs(cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., [2, 1, 0, 3]] - offset).max(); assert far < .1, far
Image.fromarray(turn, "RGBA").save(TEX + "T_PD_Nest_Turn.png")
egg = np.load(B + "egg/offset.npy"); a, k, _ = json.load(open(B + "egg/manifest.json"))["clips"]["idle"]; shape = np.array(json.load(open(B + "egg/check.json"))) + egg[a, :, :3]; body = np.median(np.linalg.norm(shape - (shape.max(0) + shape.min(0)) / 2, axis=1)); print("EGG body radius %.1f cm, box" % body, shape.min(0).round(), shape.max(0).round())
cm = lambda v: np.round(np.array(v) * 100 * UE, 3).tolist(); box = lambda q: [np.round(q.min(0), 1).tolist(), np.round(q.max(0), 1).tolist()]; r_ = rest * 100 * UE
# All layers at their largest at once; the box only has to be large enough.
c = mesh["clips"]; span = lambda n: move[c[n][0]:c[n][0] + c[n][1]] * 100 * UE; hi = sum(np.maximum(span(n).max(0), 0) for n in ("idle", "swell")) + np.maximum(np.concatenate([span("regrow"), span("hatch")]).max(0), 0) + np.maximum(span("cut").max(0), 0); lo = sum(np.minimum(span(n).min(0), 0) for n in ("idle", "swell")) + np.minimum(np.concatenate([span("regrow"), span("hatch")]).min(0), 0) + np.minimum(span("cut").min(0), 0)
every = np.concatenate([r_, r_[ids] + hi, r_[ids] + lo]); every[:, 2] = np.maximum(every[:, 2], r_[:, 2].min())
# The egg of the sketch was a ball of 0.80 m with studs to 0.88 m in a cup of 0.92 m.
eggs = [dict(at=cm(e["at"]), up=np.round(np.array(e["up"]) * UE, 5).tolist(), radius=e["radius"] * 100, scale=round(80.0 * e["radius"] / .92 / body, 4), idle=cm(e["idle"]), swell=cm(e["swell"]), cut=cm(e["cut"]), delay=round(e["delay"], 4)) for e in mesh["eggs"]]
json.dump(dict(texture=[W, R], still=len(ids), clips=c, lit_max=mesh["lit_max"], rest_box=box(r_), all_box=box(every), eggs=eggs), open(OUT + "manifest.json", "w"), indent=1)
dead = r_[ids] + (move[c["cut"][0] + c["cut"][1] - 1] + move[c["regrow"][0]]) * 100 * UE; json.dump(dict(rest=np.round(r_[ids], 2).tolist(), dead=np.round(dead, 2).tolist()), open(OUT + "columns.json", "w"))
print("TEXTURES_DONE", W, R, "half float error %.3f cm" % far, "normal turns up to %.2f" % most, "rest", box(r_), "all", box(every)); print(json.dumps(eggs))
