"""Draw a block-out storyboard of the films from the layout sketch. CPU only, nothing from Unreal is needed.

    python -B preview.py [cut ...]      # writes Saved/Paris/cinema/<cut>.png, start, middle and end of every shot

Ground = the layout picture. Boxes = ruins at an assumed height, landmarks at the sizes of the build contract.
"""
import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image, ImageDraw

import camera as cam

OUT = cam.ROOT / "Saved/Paris/cinema"
W, H = 480, 270
COLOURS = {"leg": (150, 84, 52), "wreck": (172, 96, 58), "arc_mass": (214, 196, 160), "inv_dome": (196, 170, 96),
           "heart": (150, 30, 170), "hq": (70, 120, 220), "bridge": (120, 122, 124)}


def prism(polygon, low, high):
    n = len(polygon)
    top = [(x, y, high) for x, y in polygon]
    faces = [top]
    for i in range(n):
        (x1, y1), (x2, y2) = polygon[i], polygon[(i + 1) % n]
        faces.append([(x1, y1, low), (x2, y2, low), (x2, y2, high), (x1, y1, high)])
    return faces


def scene(data):
    items = [(faces, COLOURS["leg"] if name.startswith("leg") else COLOURS.get(name, (128, 118, 110)))
             for name, faces in ((n, prism(p, 0, h)) for n, p, h in cam.blocks(data))]
    # First floor of the stump: a ring with a large hole.
    x, y = cam.feature(data, "heart")["at"]
    for dx, dy, sx, sy in ((3000, 0, 1300, 7300), (-3000, 0, 1300, 7300), (0, 3000, 7300, 1300), (0, -3000, 7300, 1300)):
        items.append((prism(cam.rect((x + dx, y + dy), (sx, sy)), 2900, 3500), COLOURS["leg"]))
    spine = cam.feature(data, "wreck_deck")["spine"]
    widths = (2900, 2300, 1700, 900)
    for i, (a, b) in enumerate(zip(spine, spine[1:])):
        d = np.subtract(b, a) / np.linalg.norm(np.subtract(b, a))
        side = np.array((-d[1], d[0]))
        shape = [tuple(np.add(a, side * widths[i] / 2)), tuple(np.add(b, side * widths[i + 1] / 2)),
                 tuple(np.subtract(b, side * widths[i + 1] / 2)), tuple(np.subtract(a, side * widths[i] / 2))]
        items.append((prism(shape, 0, 900 - 150 * i), COLOURS["wreck"]))
    for name in ("hq_1", "hq_2", "hq_soviet"):
        items.append((prism(cam.rect(cam.feature(data, name)["at"], (1800, 1800)), 0, 900), COLOURS["hq"]))
    items.append((prism(cam.rect((x, y), (1500, 1500)), 0, 700), COLOURS["heart"]))
    return items


def clip(face, eye, frame):
    """To view space (right, up, depth), cut at the near plane."""
    points = np.dot(np.subtract(face, eye), np.array([frame[1], frame[2], frame[0]]).T)
    out = []
    for a, b in zip(points, np.roll(points, -1, axis=0)):
        if a[2] >= 100:
            out.append(a)
        if (a[2] >= 100) != (b[2] >= 100):
            out.append(a + (b - a) * (100 - a[2]) / (b[2] - a[2]))
    return out


def draw(state, items, look):
    eye, frame = np.array(cam.camera(state)), cam.axes(state[1], state[2])
    f, r, u = map(np.array, frame)
    sx, sy = np.meshgrid((np.arange(W) + .5) / W * 2 - 1, 1 - (np.arange(H) + .5) / H * 2)
    ray = f + sx[..., None] * r + sy[..., None] * u / cam.ASPECT
    k = np.where(ray[..., 2] < -1e-3, -eye[2] / np.minimum(ray[..., 2], -1e-3), 1e9)
    gx, gy = eye[0] + ray[..., 0] * k, eye[1] + ray[..., 1] * k
    px, py = ((gy + 35000) / 35).astype(int), ((22500 - gx) / 35).astype(int)
    onmap = (px >= 0) & (px < 2000) & (py >= 0) & (py < 1285)
    image = np.full((H, W, 3), (92, 84, 78), float)
    image[onmap] = look[py[onmap], px[onmap]]
    image[k > 1e8] = (190, 160, 130)
    depth = np.where(k < 1e8, k, 1e9)
    for faces, colour in items:
        for number, face in enumerate(faces):
            view = clip(face, eye, frame)
            if len(view) < 3:
                continue
            p = np.array([((v[0] / v[2] + 1) * W / 2, (1 - v[1] / v[2] * cam.ASPECT) * H / 2, 1 / v[2]) for v in view])
            shade = 1.0 if number == 0 else 0.55 + 0.1 * (number % 3)
            for i in range(1, len(p) - 1):
                raster(image, depth, p[0], p[i], p[i + 1], np.array(colour) * shade)
    return Image.fromarray(image.clip(0, 255).astype("uint8"))


def raster(image, depth, a, b, c, colour):
    x0, x1 = int(max(min(a[0], b[0], c[0]), 0)), int(min(max(a[0], b[0], c[0]) + 1, W))
    y0, y1 = int(max(min(a[1], b[1], c[1]), 0)), int(min(max(a[1], b[1], c[1]) + 1, H))
    area = (b[0] - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (b[1] - a[1])
    if x0 >= x1 or y0 >= y1 or abs(area) < 1e-6:
        return
    xs, ys = np.meshgrid(np.arange(x0, x1) + .5, np.arange(y0, y1) + .5)
    u = ((xs - a[0]) * (c[1] - a[1]) - (c[0] - a[0]) * (ys - a[1])) / area
    v = ((b[0] - a[0]) * (ys - a[1]) - (xs - a[0]) * (b[1] - a[1])) / area
    z = 1 / np.maximum(a[2] + u * (b[2] - a[2]) + v * (c[2] - a[2]), 1e-9)
    hit = (u >= 0) & (v >= 0) & (u + v <= 1) & (z < depth[y0:y1, x0:x1])
    depth[y0:y1, x0:x1][hit] = z[hit]
    image[y0:y1, x0:x1][hit] = colour


def main():
    data = cam.layout()
    items = scene(data)
    look = np.asarray(Image.open(cam.ROOT / "MapDesigner/ParisCoop/paris_A_look.png").convert("RGB"))
    source = json.loads((Path(__file__).parent / "shots.json").read_text(encoding="utf-8"))["source"]
    OUT.mkdir(parents=True, exist_ok=True)
    for name in sys.argv[1:] or [k for k, v in source.items() if isinstance(v, dict) and "Shots" in v]:
        shots = [row["Shot"] for row in source[name]["Shots"] if row["Part"] == "Tour"]
        sheet = Image.new("RGB", (W * 3, (H + 16) * len(shots)), "black")
        pen = ImageDraw.Draw(sheet)
        for i, shot in enumerate(shots):
            # The first frame that is free of the blend from the shot before it.
            times = (shot["BlendInSeconds"] if i else 0.0, shot["Seconds"] / 2, shot["Seconds"])
            for j, t in enumerate(times):
                state = cam.pose(shots, i, t)
                sheet.paste(draw(state, items, look), (W * j, (H + 16) * i + 16))
                eye = cam.camera(state)
                pen.text((W * j + 4, (H + 16) * i + 2), f"{name} {i + 1} t={t:.1f}s eye {eye[0]:.0f},{eye[1]:.0f},{eye[2]:.0f}"
                         f" yaw {state[1]:.0f} pitch {state[2] - 70:.0f} arm {state[3]:.0f}", fill="white")
        sheet.save(OUT / f"{name}.png")
        print(OUT / f"{name}.png")


if __name__ == "__main__":
    main()
