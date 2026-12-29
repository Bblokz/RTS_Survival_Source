"""The meshes in motion as the player sees them (looking north, 58 degrees down), without a graphics card: a z-buffer in numpy; pose and glow come from the shader text (motion.py).
    python preview.py [Name[@second,second,...] ...]  [--day] [--side]      ->  V:/RR_Velbert/living/shots/pre_<n>.jpg, one row per object"""
import math
import sys

import numpy as np
from PIL import Image, ImageDraw

import motion as M

import os
ROOT = os.environ.get("VEL_LIV_OUT", "V:/RR_Velbert/living/")
W = 460
SKIP = ("SearchBeam", "DriftLeaves", "DriftFluff", "DriftAsh")


def view(co, tris, uv, glow, slot, seconds, tex, frame, day, pitch, yaw=0.0):
    base, normal, orm, soft = tex
    p, y = math.radians(pitch), math.radians(yaw)
    fwd = np.array((math.cos(p) * math.cos(y), math.cos(p) * math.sin(y), -math.sin(p)))
    right = np.array((-math.sin(y), math.cos(y), 0.0))
    up = np.cross(fwd, right) * -1
    up = up if up[2] > 0 else -up
    mid, size = frame
    dist = size * 2.4
    q = co - (mid - fwd * dist)
    x, yy, z = q @ right, q @ up, q @ fwd
    f = W / 2 / 0.46
    sx, sy = W / 2 + f * x / z, W / 2 - f * yy / z
    ground = (0.030, 0.034, 0.030) if not day else (0.13, 0.12, 0.09)
    moon = -np.array((0.3999, 0.64, -0.6561))
    sun, sky = ((0.6, 0.76, 1.0), (0.25, 0.46, 1.0)) if not day else ((3.0, 2.9, 2.7), (0.45, 0.5, 0.56))
    sun, sky = np.array(sun) * (1.15 if not day else 1), np.array(sky) * (0.42 if not day else 1)
    img = np.zeros((W, W, 3)) + np.array(ground) * (sun * .65 + sky)
    depth = np.full((W, W), 1e9)
    e1, e2 = co[tris[:, 1]] - co[tris[:, 0]], co[tris[:, 2]] - co[tris[:, 0]]
    n = np.cross(e1, e2)
    n /= np.linalg.norm(n, axis=1)[:, None] + 1e-9
    n *= np.sign(-(n * (co[tris[:, 0]] - (mid - fwd * dist))).sum(1))[:, None]
    light = M.glow(np.round(glow[:, 0]), glow[:, 1], seconds) * np.array(M.STRENGTH)[np.round(glow[:, 0]).astype(int)][:, None] * 0.7
    S = base.shape[0]
    for pass_light in (False, True):
        for i in np.nonzero((slot == 2) == pass_light)[0]:
            t = tris[i]
            X, Y = sx[t], sy[t]
            x0, x1, y0, y1 = max(int(X.min()), 0), min(int(X.max()) + 2, W), max(int(Y.min()), 0), min(int(Y.max()) + 2, W)
            area = (X[1] - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (Y[1] - Y[0])
            if x0 >= x1 or y0 >= y1 or abs(area) < 1e-6 or z[t].min() < 1:
                continue
            gx, gy = np.meshgrid(np.arange(x0, x1) + 0.5, np.arange(y0, y1) + 0.5)
            b1 = ((gx - X[0]) * (Y[2] - Y[0]) - (X[2] - X[0]) * (gy - Y[0])) / area
            b2 = ((X[1] - X[0]) * (gy - Y[0]) - (gx - X[0]) * (Y[1] - Y[0])) / area
            b0 = 1 - b1 - b2
            d = b0 * z[t[0]] + b1 * z[t[1]] + b2 * z[t[2]]
            u, v = (b0[..., None] * uv[t[0]] + b1[..., None] * uv[t[1]] + b2[..., None] * uv[t[2]]).transpose(2, 0, 1)
            ty, tx = np.clip(((1 - v) * S).astype(int), 0, S - 1), np.clip((u * S).astype(int), 0, S - 1)
            c = base[ty, tx]
            ok = (b0 >= -0.01) & (b1 >= -0.01) & (b2 >= -0.01) & (d < depth[y0:y1, x0:x1])
            g = light[t].mean(0)
            if pass_light:
                R = soft.shape[0]
                a = soft[np.clip(((1 - v) * R).astype(int), 0, R - 1), np.clip((u * R).astype(int), 0, R - 1)] * g * (abs(float(n[i] @ fwd)) ** 1.5 if glow[t[0], 0] in (M.BEAM, M.CONE) else 1.0)
                img[y0:y1, x0:x1][ok] += a[ok]
                continue
            ok &= c[..., 3] > 0.33
            e = e1[i] / (np.linalg.norm(e1[i]) + 1e-9)
            nm = normal[ty, tx] * 2 - 1
            nn = n[i] * nm[..., 2:] + e * nm[..., :1] + np.cross(n[i], e) * nm[..., 1:2]
            lam = np.clip(nn @ moon, 0, 1)[..., None]
            metal = orm[ty, tx][..., 2:]
            half = moon - fwd
            half /= np.linalg.norm(half)
            gloss = 2 + 60 * (1 - orm[ty, tx][..., 1:2]) ** 2
            spec = (0.04 + metal * c[..., :3]) * np.clip(nn @ half, 0, 1)[..., None] ** gloss * (0.6 + gloss * 0.12)
            colour = c[..., :3] * ((1 - 0.6 * metal) * lam * sun + sky * (0.55 + 0.45 * nn[..., 2:]) * orm[ty, tx][..., :1]) + spec * sun + c[..., :3] * g
            img[y0:y1, x0:x1][ok] = colour[ok]
            depth[y0:y1, x0:x1][ok] = d[ok]
    img = np.clip(img, 0, None)
    glare = np.clip(img - 0.9, 0, 3)
    for r in (2, 6, 14):                                                                        # a little bloom
        k = np.exp(-0.5 * (np.arange(-3 * r, 3 * r + 1) / r) ** 2)
        k /= k.sum()
        g = np.apply_along_axis(lambda a: np.convolve(a, k, "same"), 0, glare)
        img = img + 0.12 * np.apply_along_axis(lambda a: np.convolve(a, k, "same"), 1, g)
    out = np.where(img < 0.0031, img * 12.92, 1.055 * np.clip(img, 1e-6, None) ** (1 / 2.4) - 0.055)
    return Image.fromarray((np.clip(out, 0, 1) * 255).astype(np.uint8))


def textures():
    load = lambda n: np.asarray(Image.open(ROOT + "textures/T_VEL_LIV_Atlas_%s.png" % n).resize((1024, 1024), Image.LANCZOS)).astype(float) / 255
    bc, nm, orm = load("BC"), load("N"), load("ORM")
    bc = bc.copy()
    bc[..., :3] = np.where(bc[..., :3] < 0.0405, bc[..., :3] / 12.92, ((bc[..., :3] + 0.055) / 1.055) ** 2.4)
    return bc, nm, orm, np.asarray(Image.open(ROOT + "textures/T_VEL_LIV_Light.png")).astype(float) / 255


def main():
    import json
    flags = [a for a in sys.argv[1:] if a.startswith("--")]
    names = [a for a in sys.argv[1:] if not a.startswith("--")] or [n for n in json.load(open(ROOT + "fbx/info.json")) if n not in SKIP]
    tex, day, pitch = textures(), "--day" in flags, 20 if "--side" in flags else 58
    for page in range(0, len(names), 4):
        rows = names[page:page + 4]
        sheet = Image.new("RGB", (W * 4, W * len(rows)))
        for r, entry in enumerate(rows):
            name, _, when = entry.partition("@")
            times = [float(v) for v in when.split(",")] if when else [1.0, 2.6, 4.1, 9.0]
            z = np.load(ROOT + "test/%s.npz" % name)
            co = z["co"] * (1, -1, 1)
            big = co[~np.isin(np.round(z["data"][:, 0]), (M.SPARK, M.DRIFT, M.ORBIT))] if name not in ("Bats",) else co
            lo, hi = big.min(0), big.max(0)
            for c, t in enumerate(times[:4]):
                pic = view(co + M.offsets(co, z["data"], t, t * 330.0), z["tris"], z["uv"], z["glow"], z["slot"], t, tex, ((lo + hi) / 2, max(np.linalg.norm(hi - lo) / 2, 40)), day, pitch, 55.0 if name.startswith("Train") else 0.0)
                ImageDraw.Draw(pic).text((6, 4), "%s %.2f s" % (name, t), fill=(255, 255, 255))
                sheet.paste(pic, (W * c, W * r))
        path = ROOT + "shots/pre_%d.jpg" % (page // 4)
        sheet.save(path, quality=86)
        print(path, rows)


if __name__ == "__main__":
    main()
