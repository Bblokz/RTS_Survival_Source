"""python picture.py <Gear> : draws gears/<Gear>/side.png (old belt against new links), link.png (six links close up from outside
and from the wheels) and whole.png (old wheels with the new track). No Unreal, no graphics card."""
import json
import math
import sys
import numpy as np
from PIL import Image, ImageDraw
import gear_path

gear = sys.argv[1]
OUT = gear_path.HERE + "gears/%s/" % gear
spec = gear_path.load(gear)
old = json.load(open(gear_path.DATA + "old/%s.json" % spec["meshes"][0].split("/")[-1]))
axles = gear_path.facts(spec["meshes"][0])["axles"]
sheet = np.asarray(Image.open(gear_path.DATA + "textures/%s.png" % spec["texture"]).convert("RGB")).astype(float) / 255


def side():
    s, pts = 3.0, old["points"]
    x0, x1 = min(p[0] for p in pts) - 15, max(p[0] for p in pts) + 15
    z0, z1 = min(p[2] for p in pts) - 15, max(p[2] for p in pts) + 15
    im = Image.new("RGB", (int((x1 - x0) * s), int((z1 - z0) * s)), "white")
    draw, at = ImageDraw.Draw(im), lambda x, z: ((x - x0) * s, (z1 - z) * s)
    for tri, slot in zip(old["tris"], old["slots"]):
        p = [pts[v] for v in tri]
        if slot == spec["track_slots"]["left"] and all(q[1] < 0 for q in p):
            draw.polygon([at(q[0], q[2]) for q in p], outline=(200, 200, 200))
    for (x, z, r, role), a in zip(gear_path.circles(spec), spec["axles"]):
        r = a["radius"]
        color = {"Road": "blue", "End": "red", "ReturnRoller": "green", "Steered": "purple"}[role]
        draw.ellipse([*at(x - r, z + r), *at(x + r, z - r)], outline=color)
        draw.text(at(x - 12, z), a["left"], fill=color)
    links, pitch = gear_path.rest(spec)
    t = spec["track_thickness"] / 2
    for x, z, dx, dz in links:
        h = pitch / 2 - 0.3
        draw.polygon([at(x + a * dx - b * dz, z + a * dz + b * dx) for a, b in ((-h, -t), (h, -t), (h, t), (-h, t))], outline="black")
    draw.text((5, 5), "%s: grey old belt, black new links, %d links of %.1f cm" % (gear, len(links), pitch), fill="black")
    im.save(OUT + "side.png")


def render(tris, uvs, normals, tint, eye, target, up, scale, size):
    """Flat shaded, textured, seen from far away. tris: n x 3 x 3."""
    tris, uvs, normals = np.asarray(tris, float), np.asarray(uvs, float), np.asarray(normals, float)
    ahead = np.subtract(target, eye) / np.linalg.norm(np.subtract(target, eye))
    right = np.cross(up, ahead)
    right /= np.linalg.norm(right)
    above = np.cross(ahead, right)
    rel = tris - np.asarray(target, float)
    w, h = size
    sx, sy, depth = rel @ right * scale + w / 2, h / 2 - rel @ above * scale, rel @ ahead
    image, zbuf = np.ones((h, w, 3)) * 0.78, np.full((h, w), 1e9)
    sun = np.array([0.35, 0.5, 0.8]) / np.linalg.norm([0.35, 0.5, 0.8])
    for i in range(len(tris)):
        if normals[i] @ ahead > 0.02:
            continue
        x, y = sx[i], sy[i]
        lo_x, hi_x = max(0, int(x.min())), min(w - 1, int(x.max()) + 1)
        lo_y, hi_y = max(0, int(y.min())), min(h - 1, int(y.max()) + 1)
        area = (x[1] - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (y[1] - y[0])
        if lo_x > hi_x or lo_y > hi_y or abs(area) < 1e-6:
            continue
        gx, gy = np.meshgrid(np.arange(lo_x, hi_x + 1) + 0.5, np.arange(lo_y, hi_y + 1) + 0.5)
        b = ((gx - x[0]) * (y[2] - y[0]) - (x[2] - x[0]) * (gy - y[0])) / area
        c = ((x[1] - x[0]) * (gy - y[0]) - (gx - x[0]) * (y[1] - y[0])) / area
        a = 1 - b - c
        d = a * depth[i][0] + b * depth[i][1] + c * depth[i][2]
        seen = (a >= -1e-6) & (b >= -1e-6) & (c >= -1e-6) & (d < zbuf[lo_y:hi_y + 1, lo_x:hi_x + 1])
        if not seen.any():
            continue
        light = 0.75 + 1.6 * max(0, normals[i] @ sun)
        if tint[i] is None:
            u = (a * uvs[i][0][0] + b * uvs[i][1][0] + c * uvs[i][2][0]) % 1
            v = (a * uvs[i][0][1] + b * uvs[i][1][1] + c * uvs[i][2][1]) % 1
            color = sheet[(v * (sheet.shape[0] - 1)).astype(int), (u * (sheet.shape[1] - 1)).astype(int)] * light * 1.5
        else:
            color = np.ones((*d.shape, 3)) * np.array(tint[i]) * light
        zbuf[lo_y:hi_y + 1, lo_x:hi_x + 1][seen] = d[seen]
        image[lo_y:hi_y + 1, lo_x:hi_x + 1][seen] = np.clip(color, 0, 1)[seen]
    return Image.fromarray((image * 255).astype(np.uint8))


def put(links, rest, middle, out):
    """The modelled links in turn at every place in rest, right track."""
    for number, (x, z, dx, dz) in enumerate(rest):
        link = links[number % len(links)]
        move = lambda p, m=(x, middle, z): (m[0] + p[0] * dx - p[2] * dz, m[1] + p[1], m[2] + p[0] * dz + p[2] * dx)
        for tri in link["triangles"]:
            out[0].append([move(link["points"][v]) for v in tri])
            out[1].append([link["uvs"][v] for v in tri])
            out[2].append(move(link["normals"][tri[0]], (0, 0, 0)))
            out[3].append(None)


side()
try:
    links = gear_path.link_shapes(gear, spec)
except FileNotFoundError:
    print("side.png written; no link.json yet")
    sys.exit()
_, pitch = gear_path.rest(spec, "right")
row = ([], [], [], [])
bend = [((i - 2.5) * pitch, 0.0, 1.0, 0.0) for i in range(4)]
bend += [(bend[-1][0] + pitch * 0.95, -pitch * 0.25, math.cos(0.4), -math.sin(0.4)), (bend[-1][0] + pitch * 1.72, -pitch * 0.85, math.cos(0.9), -math.sin(0.9))]
put(links, bend, 0, row)
scale = 700 / max(6 * pitch, 2.6 * spec["half_width"])
views = [render(*row, eye, (0, 0, 0), (0, 0, 1) if abs(eye[2]) < 900 else (1, 0, 0), scale, (900, 620)) for eye in ((-300, 500, 520), (300, 500, -520), (0, 1000, 20), (0, 1, 1000))]
close = Image.new("RGB", (1800, 1240))
for i, view in enumerate(views):
    ImageDraw.Draw(view).text((8, 8), ("outside", "wheel side", "from the side", "from the ground")[i], fill=(200, 0, 0))
    close.paste(view, ((i % 2) * 900, (i // 2) * 620))
close.save(OUT + "link.png")
whole = ([], [], [], [])
used = {a["right"] for a in spec["axles"]}
for tri in old["tris"]:
    if old["bone_names"][old["bone"][tri[0]]] in used:
        p = np.asarray([old["points"][v] for v in tri])
        n = np.cross(p[2] - p[0], p[1] - p[0])
        if np.linalg.norm(n) > 1e-6:
            whole[0].append(p.tolist()); whole[1].append([[0, 0]] * 3); whole[2].append(n / np.linalg.norm(n)); whole[3].append((0.33, 0.36, 0.3))
put(links, gear_path.rest(spec, "right")[0], spec["track_y"]["right"], whole)
xs = [p[0] for t in whole[0] for p in t]
middle = ((min(xs) + max(xs)) / 2, spec["track_y"]["right"], 60)
render(*whole, (middle[0] + 350, middle[1] + 900, 380), middle, (0, 0, 1), 1700 / (max(xs) - min(xs) + 40), (1800, 760)).save(OUT + "whole.png")
print("wrote side.png, link.png, whole.png")
