"""Movement textures from sketch/C.npz.   python movement.py   ->  Saved/PurpleFaction/base/knot/tex/T_PD_NerveKnot_{Offset.exr,Turn.png}, manifest.json, columns.json

One column for every vertex; a row takes "blocks" lines of the texture, because there are more vertices than a texture should be wide.
Offset: rows of the clips (listen, research, sleep; way from the mesh in cm, alpha = light), 8 shapes of the alarm, then 3 rows about the vertex itself.
Turn: normals of the clips, then 5 rows that make the normal of a full alarm in any direction (halved, because they are larger than 1)."""
import json, os, sys
os.environ["OPENCV_IO_ENABLE_OPENEXR"] = "1"; sys.dont_write_bytecode = True
import cv2
import numpy as np
from PIL import Image
HERE = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, os.path.join(HERE, "sketch"))
import vatdata
OUT = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/base/knot/"; UE = np.array((1.0, -1.0, 1.0)); TAU = 2 * np.pi
V = vatdata.Vat(os.path.join(HERE, "sketch", "C.npz")); F, N, R = V.faces, V.n, len(V.offset); blocks = -(-N // 4096); W = -(-N // blocks); MODES, FACTS, NORMALS = 8, 3, 5; ALL = R + MODES + FACTS
offset, turn = np.zeros((ALL, blocks * W, 4), np.float32), np.zeros((ALL, blocks * W, 4), np.uint8)


def normals(p):
    f = np.cross(p[F[:, 1]] - p[F[:, 0]], p[F[:, 2]] - p[F[:, 0]]); n = np.stack([sum(np.bincount(F[:, k], f[:, a], N) for k in range(3)) for a in range(3)], 1); return n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-12) * UE


def every(x): full = np.zeros((N, x.shape[-1])); full[V.moving] = x; full[V.still] = 0; return full


for r in range(R):
    m = every(V.offset[r].astype(float)); offset[r, :N, :3] = m[:, :3] * 100 * UE; offset[r, :N, 3] = m[:, 3]; turn[r, :N, :3] = np.round((normals(V.rest + m[:, :3]) * .5 + .5) * 255); turn[r, :N, 3] = 255
# The sketch counts the direction the other way round than Unreal: the sine turns its sign.
for k in range(MODES): offset[R + k, :N, :3] = every(V.modes[k].astype(float)) * 100 * UE * (-1 if k in (1, 5, 7) else 1)
facts = offset[R + MODES:, :N]; facts[0] = np.c_[V.side * UE[:2], V.delay, V.path]; facts[1] = np.c_[V.radial * 100 * UE, V.zone]; facts[2, :, 0] = V.alarm_mask; facts[1][V.still, :3] = 0


def alarm(angle):
    c, s = np.cos(angle), np.sin(angle); m = offset[R:R + MODES, :N, :3].astype(float); return c * m[0] + s * m[1] + m[2] + c * c * m[3] + s * s * m[4] + c * s * m[5] + c * m[6] + s * m[7]


around = np.arange(16) / 16 * TAU; basis = lambda a: np.stack([np.ones_like(a), np.cos(a), np.sin(a), np.cos(2 * a), np.sin(2 * a)], -1); want = np.array([normals(V.rest + alarm(a) / 100 * UE) for a in around])
fit = np.linalg.lstsq(basis(around), want.reshape(16, -1), rcond=None)[0].reshape(NORMALS, N, 3); assert np.abs(fit).max() < 2, np.abs(fit).max(); turn[R:R + NORMALS, :N, :3] = np.round((fit / 4 + .5) * 255); turn[R:R + NORMALS, :N, 3] = 255
back = ((turn[R:R + NORMALS, :N, :3] / 255.0) - .5) * 4; got = np.einsum("ak,knc->anc", basis(around), back); got /= np.linalg.norm(got, axis=-1, keepdims=True) + 1e-9; off = np.degrees(np.arccos(np.clip((got * want).sum(-1), -1, 1)))
print("alarm normals: median %.1f, 95 of 100 below %.1f degrees" % (np.median(off), np.quantile(off, .95)))
o = offset.reshape(ALL * blocks, W, 4); path = OUT + "tex/T_PD_NerveKnot_Offset.exr"; assert np.abs(o).max() < 60000 and cv2.imwrite(path, o[..., [2, 1, 0, 3]], [cv2.IMWRITE_EXR_TYPE, cv2.IMWRITE_EXR_TYPE_HALF])
read = cv2.imread(path, cv2.IMREAD_UNCHANGED)[..., [2, 1, 0, 3]]; assert np.abs(read - o).max() < .3, np.abs(read - o).max(); Image.fromarray(turn.reshape(ALL * blocks, W, 4), "RGBA").save(OUT + "tex/T_PD_NerveKnot_Turn.png")
rest = V.rest.astype(float) * 100 * UE; every_place = np.concatenate([rest[None] + offset[:R, :N, :3], np.array([rest + alarm(a) * k for a in around for k in (1, 1.1)])]); box = lambda q: [np.round(q.min(0), 1).tolist(), np.round(q.max(0), 1).tolist()]
info = {k: v for k, v in V.info.items()}; HOLDS = (.0 + .30 * .56, .30 + .32 * .56, .62 + .38 * .56)                       # listen() in sketch/motion.py: when it starts to turn to another side
json.dump(dict(texture=[W, ALL * blocks], blocks=blocks, columns=N, rows=R, listen=info["idle"][1], research=info["research"][1], sleep=info["sleep"][1], rows_per_second=float(V.rate), wedge=V.wedge.tolist(), turns=[round(h * info["idle"][2], 2) for h in HOLDS], rest_box=box(rest), all_box=box(every_place.reshape(-1, 3))), open(OUT + "manifest.json", "w"), indent=1)
json.dump(dict(rest=np.round(rest, 2).tolist(), asleep=np.round(rest + offset[R - 1, :N, :3], 2).tolist()), open(OUT + "columns.json", "w"))
print("MOVEMENT_DONE", open(OUT + "manifest.json").read().replace("\n", " "))
