"""Shared offline helpers for Field_DesertFelsentor round 6+ (villages, scorched city, hills, cacti, POIs).

Coordinates: UE cm, +X north, +Y east. Raster index [j, i] = [y, x] (DF_height.raw is row-major over y).
Base terrain = Saved/FieldMaps/DesertFelsentor/pre_r6 (copied before round 6): every rerun of the generator starts
from it, so it never stacks patches.
"""
import json
import math
import os

import numpy as np

ROOT = "D:/UE5Projects/RTS_Survival/"
SAVED = ROOT + "Saved/FieldMaps/DesertFelsentor/"
PRE = SAVED + "pre_r6/"
TERRAIN = SAVED + "terrain/"
R6 = SAVED + "r6/"
N = 883
CORNER = -44100.0
Q = 100.0
LAYERS = ["Sand", "DesertGravel", "DesertRockDark", "ScorchSandyStone", "Weedy", "ScorchConcrete"]
os.makedirs(R6, exist_ok=True)

XS = CORNER + np.arange(N) * Q          # world x of column i
YS = CORNER + np.arange(N) * Q          # world y of row j
GX, GY = np.meshgrid(XS, YS)            # GX[j, i] = x, GY[j, i] = y


def layout():
    return json.load(open(PRE + "DF_layout.json"))


def load_height(path=PRE + "DF_height.raw"):
    raw = np.fromfile(path, dtype="<u2").astype(np.float64).reshape(N, N)
    return (raw - 32768.0) * 100.0 / 128.0          # cm


def save_height(z_cm, path):
    raw = np.clip(np.round(z_cm * 128.0 / 100.0 + 32768.0), 0, 65535).astype("<u2")
    raw.tofile(path)


def load_layer(name, base=PRE):
    return np.fromfile(base + "DF_layer_%s.raw" % name, dtype=np.uint8).astype(np.float64).reshape(N, N)


def save_layer(w, name, base=TERRAIN):
    np.clip(np.round(w), 0, 255).astype(np.uint8).tofile(base + "DF_layer_%s.raw" % name)


def smoothstep(e0, e1, x):
    t = np.clip((x - e0) / (e1 - e0), 0.0, 1.0)
    return t * t * (3.0 - 2.0 * t)


def dist_polyline_grid(pts):
    """distance (cm) of every grid vertex to a polyline (list of [x, y])."""
    d = np.full((N, N), 1e12)
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        dx, dy = bx - ax, by - ay
        l2 = dx * dx + dy * dy or 1.0
        t = np.clip(((GX - ax) * dx + (GY - ay) * dy) / l2, 0.0, 1.0)
        dd = np.hypot(GX - (ax + t * dx), GY - (ay + t * dy))
        d = np.minimum(d, dd)
    return d


def dist_polyline(x, y, pts):
    best = 1e12
    for (ax, ay), (bx, by) in zip(pts, pts[1:]):
        dx, dy = bx - ax, by - ay
        l2 = dx * dx + dy * dy or 1.0
        t = max(0.0, min(1.0, ((x - ax) * dx + (y - ay) * dy) / l2))
        best = min(best, math.hypot(x - ax - t * dx, y - ay - t * dy))
    return best


def poly_mask(poly):
    """inside mask of a polygon (list of [x, y]) on the grid (even-odd)."""
    inside = np.zeros((N, N), dtype=bool)
    n = len(poly)
    for k in range(n):
        x1, y1 = poly[k]
        x2, y2 = poly[(k + 1) % n]
        cond = (GY > min(y1, y2)) & (GY <= max(y1, y2))
        with np.errstate(divide="ignore", invalid="ignore"):
            xint = x1 + (GY - y1) * (x2 - x1) / ((y2 - y1) if y2 != y1 else 1e-9)
        inside ^= cond & (GX < xint)
    return inside


def keepout_distance(lay=None):
    """distance (cm) to the nearest thing round 6 must not touch: road bed, tracks, hunter lane, gameplay points,
    the ridge, Adlerhorst, start pan, checkpoint yard, ridge gaps. Returns (dist, hard_mask)."""
    lay = lay or layout()
    d = np.full((N, N), 1e12)
    hard = np.zeros((N, N), dtype=bool)
    for p in lay["paths"]:
        pts = p["points"]
        pad = {"road": 2400.0, "track": 600.0, "lane": 800.0}.get(p.get("kind"), 600.0)
        dd = dist_polyline_grid(pts) - pad
        d = np.minimum(d, dd)
    for f in lay["features"]:
        x, y = f["points"][0]
        r = 2500.0 if f.get("kind") in ("defense_point", "enemy_group", "player_start", "enemy_spawn", "ramp",
                                         "trigger", "landmark") else 1200.0
        dd = np.hypot(GX - x, GY - y) - r
        d = np.minimum(d, dd)
    for r in lay["regions"]:
        if r["id"] in ("ridge", "adlerhorst", "start_pan", "checkpoint_yard", "scree_s", "scree_s2", "dry_lake",
                       "rocks_n", "rocks_s", "rocks_lake", "pass_mouth_garden"):
            poly = r.get("points") or r.get("polygon")
            m = poly_mask(poly)
            hard |= m
    from scipy.ndimage import distance_transform_edt
    if hard.any():
        d = np.minimum(d, distance_transform_edt(~hard) * Q)
    d = np.where(hard, -1.0, d)
    # the outer border: nothing new within 15 m of the play-area edge (+-350 m)
    edge = 35000.0 - np.maximum(np.abs(GX), np.abs(GY)) - 1500.0
    d = np.minimum(d, edge)
    return d, hard
