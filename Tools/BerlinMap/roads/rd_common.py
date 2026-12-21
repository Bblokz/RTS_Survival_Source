"""Shared helpers for the Berlin road pass (system python, numpy): landscape grid, lane centrelines, obstacles."""
import json
import math
from pathlib import Path

import numpy as np

ROOT = Path("D:/UE5Projects/RTS_Survival")
SAVED = ROOT / "Saved/Berlin/roads"
LAYOUT = ROOT / "Saved/Berlin/terrain/Ger_Berlin_layout.json"
ORIGIN = -59850.0
N = 1198


def land_dir(tag):
    return SAVED / ("land_%s" % tag)


def load_height(tag):
    raw = np.fromfile(land_dir(tag) / "height.r16", dtype="<u2").reshape(N, N)
    return (raw.astype(np.float64) - 32768.0) * 100.0 / 128.0          # [j (y), i (x)] in cm


def save_height(path, H):
    raw = np.clip(np.round(H * 128.0 / 100.0 + 32768.0), 0, 65535).astype("<u2")
    raw.tofile(path)


def bilinear(H, x, y):
    fi = (np.asarray(x, float) - ORIGIN) / 100.0
    fj = (np.asarray(y, float) - ORIGIN) / 100.0
    i0 = np.clip(np.floor(fi).astype(int), 0, N - 2)
    j0 = np.clip(np.floor(fj).astype(int), 0, N - 2)
    a, b = fi - i0, fj - j0
    return (H[j0, i0] * (1 - a) * (1 - b) + H[j0, i0 + 1] * a * (1 - b)
            + H[j0 + 1, i0] * (1 - a) * b + H[j0 + 1, i0 + 1] * a * b)


def lane_points():
    lay = json.load(open(LAYOUT))
    return {p["id"]: np.array(p["points"], float) for p in lay["paths"] if p["kind"] in ("lane", "road")}


def fillet(pts, radius, step=100.0):
    """Polyline -> dense centreline (step cm) with circular fillets at the corners (radius capped per corner)."""
    out = [pts[0]]
    for k in range(1, len(pts) - 1):
        a, b, c = pts[k - 1], pts[k], pts[k + 1]
        u = (a - b) / np.linalg.norm(a - b)
        v = (c - b) / np.linalg.norm(c - b)
        ang = math.acos(max(-1.0, min(1.0, float(u @ v))))
        if ang > math.pi - 1e-3:
            out.append(b)
            continue
        t = math.tan(ang / 2.0)
        r = min(radius, 0.45 * min(np.linalg.norm(a - b), np.linalg.norm(c - b)) * t)
        d = r / t
        p0, p1 = b + u * d, b + v * d
        bis = (u + v) / np.linalg.norm(u + v)
        centre = b + bis * (r / math.sin(ang / 2.0))
        a0 = math.atan2(*(p0 - centre)[::-1])
        a1 = math.atan2(*(p1 - centre)[::-1])
        da = (a1 - a0 + math.pi) % (2 * math.pi) - math.pi
        n = max(2, int(abs(da) * r / step))
        out.append(p0)
        for q in range(1, n):
            aa = a0 + da * q / n
            out.append(centre + r * np.array([math.cos(aa), math.sin(aa)]))
        out.append(p1)
    out.append(pts[-1])
    return resample(np.array(out), step)


def resample(line, step):
    seg = np.linalg.norm(np.diff(line, axis=0), axis=1)
    s = np.concatenate([[0.0], np.cumsum(seg)])
    n = max(2, int(round(s[-1] / step)) + 1)
    t = np.linspace(0.0, s[-1], n)
    return np.stack([np.interp(t, s, line[:, 0]), np.interp(t, s, line[:, 1])], 1)


def frames(line):
    """Unit tangents and left normals of a dense centreline."""
    t = np.gradient(line, axis=0)
    t /= np.linalg.norm(t, axis=1)[:, None]
    n = np.stack([-t[:, 1], t[:, 0]], 1)
    return t, n


def obstacle_grid(tag, H, min_h=40.0):
    o = json.load(open(land_dir(tag) / "obstacles.json"))
    G = np.zeros((N, N), bool)
    lab = {}
    for i, j, top, _land, label in o["hits"]:
        if top - H[j, i] > min_h:
            G[j, i] = True
            lab[(i, j)] = label
    return G, lab
