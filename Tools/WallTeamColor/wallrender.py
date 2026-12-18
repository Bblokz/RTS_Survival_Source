"""Software render of the Soviet wall meshes (OBJ from run_inventory.py) with a per-pixel shader that sees the texture
colour, the object-space position (m, Unreal axes) and the face normal: for team colour stripe mock-ups."""
import os
import sys

import numpy as np
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "TeamWeaponCamo"))
import twcamo as tw  # noqa: E402

PROJECT = os.path.abspath(os.path.join(HERE, "..", "..", "..")).replace("\\", "/")
WORK = PROJECT + "/Saved/WallTeamColor"
INV = WORK + "/inventory"


def tex(name):
    return tw.load_texture(INV + "/textures/%s.png" % name)


class Mesh:
    def __init__(self, name, offset=(0, 0, 0), yaw_deg=0.0):
        p, uv, f = tw.read_obj(INV + "/meshes/%s.obj" % name)
        mat = np.loadtxt(INV + "/meshes/%s.mat" % name, dtype=int, ndmin=1)
        c, s = np.cos(np.radians(yaw_deg)), np.sin(np.radians(yaw_deg))
        rot = np.array([[c, -s, 0], [s, c, 0], [0, 0, 1]])
        self.local = p[f[:, :, 0]]
        self.pos = self.local @ rot.T + np.asarray(offset)
        self.uv = uv[f[:, :, 1]]
        self.mat = mat
        n = np.cross(self.local[:, 1] - self.local[:, 0], self.local[:, 2] - self.local[:, 0])
        self.local_n = n / (np.linalg.norm(n, axis=1, keepdims=True) + 1e-12)
        self.n = self.local_n @ rot.T


def render(meshes, texture, shade=None, yaw_deg=70.0, pitch_deg=-62.0, size=800, extent=None, centre=None,
           ground=True):
    """shade(rgb[k,3], local_pos[k,3], local_normal[3]) -> rgb; slot 1 (barbed wire) draws dark grey."""
    allp = np.concatenate([m.pos.reshape(-1, 3) for m in meshes])
    lo, hi = allp.min(0), allp.max(0)
    centre = (lo + hi) / 2 if centre is None else np.asarray(centre)
    extent = extent or float(np.max(hi - lo)) * 1.05
    yaw, pitch = np.radians(yaw_deg), np.radians(pitch_deg)
    fwd = np.array([np.cos(pitch) * np.cos(yaw), np.cos(pitch) * np.sin(yaw), np.sin(pitch)])
    right = np.cross(fwd, [0, 0, 1.0])
    right /= np.linalg.norm(right)
    up = np.cross(right, fwd)
    scale = size / extent
    sun = -np.array([0.4, -0.3, -0.85])
    sun /= np.linalg.norm(sun)
    image = np.zeros((size, size, 3))
    image[:] = [0.55, 0.47, 0.36]
    zbuf = np.full((size, size), np.inf)
    h, w = texture.shape[:2]
    tris = []
    for m in meshes:
        for t in range(len(m.pos)):
            tris.append((m, t))
    if ground:
        g = 40.0
        gp = np.array([[[-g, -g, 0], [g, -g, 0], [g, g, 0]], [[-g, -g, 0], [g, g, 0], [-g, g, 0]]]) + [centre[0], centre[1], -0.01]
    for m, t in tris + ([(None, 0), (None, 1)] if ground else []):
        P = gp[t] if m is None else m.pos[t]
        rel = P - centre
        sx = size / 2 + (rel @ right) * scale
        sy = size / 2 - (rel @ up) * scale
        depth = rel @ fwd
        ax, bx, cx = sx
        ay, by, cy = sy
        x0, x1 = int(max(min(sx), 0)), int(min(max(sx) + 1, size - 1))
        y0, y1 = int(max(min(sy), 0)), int(min(max(sy) + 1, size - 1))
        if x1 < x0 or y1 < y0:
            continue
        den = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(den) < 1e-9:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        px, py = xs + 0.5, ys + 0.5
        w0 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / den
        w1 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / den
        w2 = 1 - w0 - w1
        inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not inside.any():
            continue
        z = w0 * depth[0] + w1 * depth[1] + w2 * depth[2]
        yy, xx, zz = ys[inside], xs[inside], z[inside]
        front = zz < zbuf[yy, xx]
        if not front.any():
            continue
        yy, xx, zz = yy[front], xx[front], zz[front]
        zbuf[yy, xx] = zz
        if m is None:
            image[yy, xx] = [0.55, 0.47, 0.36]
            continue
        light = 0.35 + 0.75 * max(m.n[t] @ sun, 0.0) + 0.1
        if m.mat[t] != 0:
            image[yy, xx] = np.array([0.12, 0.12, 0.12]) * light
            continue
        ww = np.stack([w0[inside][front], w1[inside][front], w2[inside][front]], 1)
        uv = ww @ m.uv[t]
        tx = ((uv[:, 0] % 1.0) * w).astype(int) % w
        ty = ((uv[:, 1] % 1.0) * h).astype(int) % h
        rgb = texture[ty, tx]
        if shade is not None:
            rgb = shade(rgb, ww @ m.local[t], m.local_n[t])
        image[yy, xx] = rgb * light
    return Image.fromarray((np.clip(image, 0, 1) * 255).astype(np.uint8))
