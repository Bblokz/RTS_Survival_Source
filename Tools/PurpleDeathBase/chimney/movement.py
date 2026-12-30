"""Movement textures and the haze of the crowns, from C.npz.   python movement.py   ->  Saved/PurpleFaction/base/chimney/tex/T_PD_CloudChimney_{Offset.exr,Turn.png} and manifest.json

One column for every moving vertex, then 8 lamp columns that only hold light. The clips lie below each other: loop, release, sleep. A moment takes "blocks" rows,
because there are more columns than a texture should be wide.   Offset: way from the mesh in cm (Unreal's axes), alpha = light.   Turn: normal, alpha = 1 where it counts."""
import json, os, sys
os.environ["OPENCV_IO_ENABLE_OPENEXR"] = "1"
sys.dont_write_bytecode = True
import cv2
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "sketch"))
import haze_events, vatdata
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/chimney/"; UE = np.array((1.0, -1.0, 1.0)); LAMPS = 8
V = vatdata.Vat(OUT + "C.npz"); ids, F = V.moving, V.faces; R = len(V.offset_cm); cols = len(ids) + LAMPS; blocks = -(-cols // 4096); W = -(-cols // blocks)
offset, turn = np.zeros((R * blocks * W, 4), np.float32), np.zeros((R * blocks * W, 4), np.uint8); size = blocks * W; mesh_n = None
for r in range(R):
    p = V.rest.astype(float).copy(); p[ids] += V.offset_cm[r].astype(float) / 100; f = np.cross(p[F[:, 1]] - p[F[:, 0]], p[F[:, 2]] - p[F[:, 0]]); n = np.zeros_like(p)
    for k in range(3):
        for a in range(3): n[:, a] += np.bincount(F[:, k], f[:, a], len(p))
    n /= np.linalg.norm(n, axis=1, keepdims=True) + 1e-12; at = r * size
    offset[at:at + len(ids), :3] = V.offset_cm[r].astype(np.float32) * UE; offset[at:at + len(ids), 3] = V.light[r] / 200.0; offset[at + len(ids):at + cols, 3] = V.lamp[r] / 200.0
    turn[at:at + len(ids), :3] = np.round((n[ids] * UE * .5 + .5) * 255); turn[at:at + len(ids), 3] = 255
o = offset.reshape(R * blocks, W, 4); t = turn.reshape(R * blocks, W, 4); assert np.abs(o).max() < 60000
path = OUT + "tex/T_PD_CloudChimney_Offset.exr"; assert cv2.imwrite(path, o[..., [2, 1, 0, 3]], [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_HALF])
back = cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., [2, 1, 0, 3]]; assert np.abs(back - o).max() < .3, np.abs(back - o).max()
Image.fromarray(t, "RGBA").save(OUT + "tex/T_PD_CloudChimney_Turn.png")
P = V.rest[ids][None] * 100 * UE + V.offset_cm.astype(float) * UE; box = lambda q: [np.round(q.min(0), 1).tolist(), np.round(q.max(0), 1).tolist()]
whole = np.concatenate([V.rest * 100 * UE, P.reshape(-1, 3)])
H = haze_events.Haze("C", V); puffs = []
for t0, i, s, lit in haze_events.HAZE["C"][0]: puffs.append(("loop", t0 % H.T, i, s))
for t0, i, s, lit in haze_events.HAZE["C"][1]: puffs.append(("release", t0, i, s))
puffs = [dict(clip=c, seconds=round(t0, 3), column=int(i), size_cm=round(s * haze_events.S[i][5] * 100, 1), place=np.round(H.tip(i, c, t0) * 100 * UE, 1).tolist(), up=np.round(np.array(H.up(i, c, t0)) * UE, 3).tolist()) for c, t0, i, s in sorted(puffs)]
json.dump(dict(texture=[W, R * blocks], blocks=blocks, columns=cols, lamps_from=len(ids), rows=R, loop=int(V.clip_loop[1]), release=int(V.clip_release[1]), sleep=int(V.clip_sleep[1]), rows_per_second=V.rate, puffs=puffs, rest_box=box(V.rest * 100 * UE), all_box=box(whole)),
          open(OUT + "manifest.json", "w"), indent=1)
rest = V.rest[ids].astype(float) * 100 * UE; json.dump(dict(rest=np.round(rest, 2).tolist(), asleep=np.round(rest + V.offset_cm[-1].astype(float) * UE, 2).tolist()), open(OUT + "columns.json", "w"))
print("MOVEMENT_DONE", W, R * blocks, "blocks", blocks, "puffs", len(puffs), "rest", box(V.rest * 100 * UE), "all", box(whole))
