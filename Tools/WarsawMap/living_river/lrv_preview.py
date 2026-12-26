"""Quick look at the meshes in motion without a graphics card: a small z-buffer in numpy, seen as the game camera sees them.

    python lrv_preview.py [Name ...]   ->  Saved/Warsaw/living_river/test/preview_<n>.jpg   (three moments per object side by side)"""
import math
import sys

import numpy as np
from PIL import Image, ImageDraw

import lrv_pose
import lrv_look_shots as L

ROOT = "D:/UE5Projects/RTS_Survival/Saved/Warsaw/living_river/"
W, H = 420, 420


def draw(co, tris, uv, atlas, distance, height, yaw):
    a, p = math.radians(yaw), math.radians(50)
    fwd = np.array((-math.cos(a) * math.cos(p), -math.sin(a) * math.cos(p), -math.sin(p)))
    right = np.array((-math.sin(a), math.cos(a), 0.0)) * -1
    up = np.cross(right, fwd)
    up = up if up[2] > 0 else -up
    q = co - (np.array((0, 0, height)) - fwd * distance)
    x, y, z = q @ right, q @ up, q @ fwd
    f = W / 2 / math.tan(math.radians(22))
    sx, sy = W / 2 + f * x / z, H / 2 - f * y / z
    img, depth = np.zeros((H, W, 3)) + (96, 84, 66), np.full((H, W), 1e9)
    light = np.array((0.45, 0.35, 0.82)) / np.linalg.norm((0.45, 0.35, 0.82))
    n = np.cross(co[tris[:, 1]] - co[tris[:, 0]], co[tris[:, 2]] - co[tris[:, 0]])
    n /= np.linalg.norm(n, axis=1)[:, None] + 1e-9
    shade = 0.45 + 0.75 * np.abs(n @ light)
    for t, s in zip(tris, shade):
        X, Y = sx[t], sy[t]
        x0, x1, y0, y1 = max(int(X.min()), 0), min(int(X.max()) + 2, W), max(int(Y.min()), 0), min(int(Y.max()) + 2, H)
        area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0])
        if x0 >= x1 or y0 >= y1 or abs(area) < 1e-6:
            continue
        gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
        b1 = ((gx - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (gy - Y[0])) / area
        b2 = ((X[1] - X[0]) * (gy - Y[0]) - (gx - X[0]) * (Y[1] - Y[0])) / area
        b0 = 1 - b1 - b2
        d = b0 * z[t[0]] + b1 * z[t[1]] + b2 * z[t[2]]
        u = b0 * uv[t[0], 0] + b1 * uv[t[1], 0] + b2 * uv[t[2], 0]
        v = b0 * uv[t[0], 1] + b1 * uv[t[1], 1] + b2 * uv[t[2], 1]
        c = atlas[np.clip(((1 - v) * atlas.shape[0]).astype(int), 0, atlas.shape[0] - 1), np.clip((u * atlas.shape[1]).astype(int), 0, atlas.shape[1] - 1)]
        ok = (b0 >= -0.01) & (b1 >= -0.01) & (b2 >= -0.01) & (d < depth[y0:y1, x0:x1]) & (c[..., 3] > 90)
        img[y0:y1, x0:x1][ok] = c[..., :3][ok] * s
        depth[y0:y1, x0:x1][ok] = d[ok]
    return Image.fromarray(np.clip(img, 0, 255).astype(np.uint8))


def main():
    atlas = np.asarray(Image.open(ROOT + "textures/T_WAR_LRV_Atlas.png").convert("RGBA").resize((1024, 1024))).astype(float)
    names = sys.argv[1:] or [n for n in L.SHOTS if n not in ("ReedBed", "DustSnake")]
    for page in range(0, len(names), 4):
        rows = names[page:page + 4]
        sheet = Image.new("RGB", (W * 3, H * len(rows)))
        for r, name in enumerate(rows):
            z = np.load(ROOT + "test/mesh_SM_WAR_LRV_%s.npz" % name)
            co, (distance, height, times) = z["co"] * (1, -1, 1), L.SHOTS[name]
            for c, t in enumerate(times):
                pic = draw(co + lrv_pose.offsets(co, z["data"], t), z["tris"], z["uv"], atlas, distance * 0.72, height - (335 if name == "Gangway" else 0), 35)
                ImageDraw.Draw(pic).text((6, 4), "%s %.2f s" % (name, t), fill=(255, 255, 255))
                sheet.paste(pic, (W * c, H * r))
        sheet.save(ROOT + "test/preview_%d.jpg" % (page // 4), quality=85)


if __name__ == "__main__":
    main()
