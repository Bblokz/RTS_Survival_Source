"""Pictures of the poses without the graphics card: a small painter of shaded triangles.

    python plot_moves.py side|game <old|new> <out.png> Kind:frame[:frame2:blend] ...
side = level view from the right (+X to the right), game = the player's camera, 56 degrees down from 34 m.
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from old_clips import SOURCE, rig  # noqa: E402

WORK = "D:/UE5Projects/RTS_Survival/Saved/PurpleFaction/units/spines/"
MESHES, STRIPS = {}, {}


def strip(kind, which):
    key = (kind, which)
    if key not in STRIPS:
        z = np.load((SOURCE + "Work/%s_strip.npz" if which == "old" else WORK + "strips/%s_strip.npz") % kind)
        s = rig.Strip.__new__(rig.Strip)
        s.rest, s.dir, s.p, s.w, s.swing, s.scale = (z[k] for k in ("rest", "dir", "p", "w", "swing", "scale"))
        s.frames = len(s.p)
        STRIPS[key] = s
    return STRIPS[key]


def mesh(kind):
    if kind not in MESHES:
        z = np.load(WORK + "mesh/%s.npz" % kind)
        MESHES[kind] = (z["p"].astype(float), z["t"], z["c"].astype(float))
    return MESHES[kind]


def blended(kind, which, frame, frame2=None, blend=0.0):
    """The same sums as the material: both rows are mixed before the vertex is turned."""
    s, (p, _, c) = strip(kind, which), mesh(kind)
    if not blend:
        return s.move(p, c, frame)
    one = rig.Strip.__new__(rig.Strip)
    one.rest, one.dir, one.frames = s.rest, s.dir, 1
    every = np.arange(rig.COLUMNS, dtype=float)
    for name in ("p", "w", "swing", "scale"):
        field = getattr(s, name)
        setattr(one, name, (s._at(field, frame, every) * (1 - blend) + s._at(field, frame2, every) * blend)[None])
    return one.move(p, c, 0)


def soldier(x, y):
    """A man of 1.80 m, as a box figure."""
    return box(x, y, 0, .45, .3, .85) + box(x, y, .85, .5, .35, .65) + box(x, y, 1.5, .25, .25, .3)


def tank(x, y, yaw=0.0):
    """About a Panzer IV."""
    parts = box(0, 0, .3, 5.9, 2.9, .9) + box(-.3, 0, 1.2, 4.4, 2.2, .6) + box(0, 0, 1.8, 2.2, 1.9, .75) + box(2.6, 0, 2.1, 3.4, .16, .16)
    a = math.radians(yaw)
    turn = np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]])
    return [t @ turn.T + (x, y, 0) for t in parts]


def box(x, y, z, sx, sy, sz):
    c = np.array([[(i & 1) - .5, (i >> 1 & 1) - .5, i >> 2 & 1] for i in range(8)]) * (sx, sy, sz) + (x, y, z)
    q = ((0, 1, 3, 2), (4, 6, 7, 5), (0, 4, 5, 1), (2, 3, 7, 6), (0, 2, 6, 4), (1, 5, 7, 3))
    return [c[list(t)] for a in q for t in ((a[0], a[1], a[2]), (a[0], a[2], a[3]))]


def paint(size, view, bodies, ground=True, span=None, target=(0, 0, 1.5), distance=34.0, twice=2):
    """bodies: (triangles (N, 3, 3), colour). Bodies are cut at the ground."""
    w, h = size[0] * twice, size[1] * twice
    image = Image.new("RGB", (w, h), (118, 112, 104) if view == "game" else (206, 203, 198))
    draw = ImageDraw.Draw(image)
    if view == "game":
        a = math.radians(56)
        look = np.array([math.cos(a), 0, -math.sin(a)])
        eye, right, up = np.array(target, float) - look * distance, np.array([0, -1.0, 0]), np.array([math.sin(a), 0, math.cos(a)])
        k = w / 2 / math.tan(math.radians(45)) if span is None else w / span * distance
        def project(p):
            d = p - eye
            z = d @ look
            return np.stack([w / 2 + d @ right / z * k, h / 2 - d @ up / z * k], -1), z
        for n in range(-30, 31, 2):
            for line in (np.array([[n, -30, 0], [n, 30, 0]], float), np.array([[-30, n, 0], [30, n, 0]], float)):
                q, z = project(line)
                if (z > 1).all():
                    draw.line([tuple(v) for v in q], fill=(106, 100, 93), width=1)
    else:
        k, look = w / span, np.array([0, 1.0, 0])
        def project(p):
            return np.stack([w / 2 + (p[..., 0] - target[0]) * k, h * .5 - (p[..., 2] - target[2]) * k], -1), p[..., 1]
        zero = h * .5 + target[2] * k
        draw.rectangle([0, zero, w, h], fill=(120, 110, 100))
    light = np.array([-.35, -.45, .82]) / np.linalg.norm([-.35, -.45, .82])
    todo = []
    for tris, colour in bodies:
        tris = np.asarray(tris, float)
        if view == "game" and ground:                                                        # flat shadow
            s = tris.copy()
            lift = np.maximum(s[..., 2:3], 0)
            s = s + lift * np.array([.45, .5, 0])
            s[..., 2] = .01
            q, z = project(s[tris[..., 2].max(1) > 0])
            for t in q:
                draw.polygon([tuple(v) for v in t], fill=(84, 79, 74))
    for tris, colour in bodies:
        tris = np.asarray(tris, float)
        tris = tris[tris[..., 2].max(1) > (0 if ground else -99)]
        n = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
        n /= np.maximum(np.linalg.norm(n, axis=1, keepdims=True), 1e-9)
        shade = .38 + .62 * np.clip(np.abs(n @ light), 0, 1)
        q, z = project(tris)
        todo += [(float(d), t, colour, float(s)) for d, t, s in zip(z.mean(1), q, shade)]
    todo.sort(key=lambda e: -e[0])
    for _, t, colour, s in todo:
        draw.polygon([tuple(v) for v in t], fill=tuple(int(min(255, c * s)) for c in colour))
    return image.resize(size, Image.LANCZOS)


FLESH, BONE, STEEL, CLOTH = (104, 62, 108), (222, 208, 178), (150, 146, 112), (92, 104, 82)


def spine(kind, which, frame, frame2=None, blend=0.0, at=(0, 0), yaw=0.0, size=1.0):
    p, t, c = blended(kind, which, frame, frame2, blend) * size, mesh(kind)[1], mesh(kind)[2]
    a = math.radians(yaw)
    p = p @ np.array([[math.cos(a), -math.sin(a), 0], [math.sin(a), math.cos(a), 0], [0, 0, 1]]).T + (at[0], at[1], 0)
    bone = {"Scythe": lambda k: (k > 20) & (k < 46), "Quill": lambda k: k > 23.5, "Tusk": lambda k: k < .5}.get(kind, lambda k: k < 7.5)(c)
    share = bone[t].mean(1) > .5
    return [(p[t[share]], BONE), (p[t[~share]], FLESH)]


def label(image, text):
    ImageDraw.Draw(image).text((6, 4), text, fill=(20, 16, 20))
    return image


def sheet(images, columns, path):
    w, h = images[0].size
    rows = (len(images) + columns - 1) // columns
    out = Image.new("RGB", (w * columns + 2 * (columns - 1), h * rows + 2 * (rows - 1)), (255, 255, 255))
    for n, i in enumerate(images):
        out.paste(i, ((n % columns) * (w + 2), (n // columns) * (h + 2)))
    out.save(path)
    print("PLOT", path, out.size)


if __name__ == "__main__":
    view, which, path = sys.argv[1:4]
    pictures = []
    for item in sys.argv[4:]:
        f = item.split(":")
        kind, numbers = f[0], [float(v) for v in f[1:]]
        wide = {"Scythe": 24, "Quill": 14, "Tusk": 11}.get(kind, 7)
        body = spine(kind, which, *numbers)
        if view == "side":
            pictures.append(label(paint((300, 260), view, body, span=wide, target=(0, 0, wide * .3)), item))
        else:
            pictures.append(label(paint((420, 320), view, body + [(soldier(3, -3), CLOTH)], span=wide * 1.1, target=(0, 0, 1.5)), item))
    sheet(pictures, 6, path)
