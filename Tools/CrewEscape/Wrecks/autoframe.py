"""Automatic canonical frame + body measurements for a wreck mesh (plain Python, numpy/scipy).

measure(vertices, triangles, frame_yaw) -> Body with box, ground, roof heights and a top heightmap in the
canonical frame. turret_forward_yaw() estimates where a knocked-askew turret mesh faces (mantlet/barrel side).
"""
import math

import numpy as np
from scipy import ndimage

import geomlib as g

CM = 3.0


def rot_z(deg):
    a = math.radians(deg)
    return np.array([[math.cos(a), -math.sin(a), 0.0], [math.sin(a), math.cos(a), 0.0], [0.0, 0.0, 1.0]])


class Body:
    pass


def top_heightmap(vertices, triangles, cm=CM, bounds=None):
    v = vertices
    if bounds is None:
        bounds = (v[:, 0].min() - cm, v[:, 0].max() + cm, v[:, 1].min() - cm, v[:, 1].max() + cm)
    grid = g.Grid(bounds[0], bounds[1], bounds[2], bounds[3], cm)  # u = x, v = y (image row 0 = max y)
    tv = v[triangles]
    height, _ = g.raster(grid, tv[:, :, 0], tv[:, :, 1], tv[:, :, 2], np.zeros(len(triangles)))
    return grid, height


def measure(vertices, triangles, frame_yaw=0.0, min_height_frac=0.25):
    """Body box of the largest connected blob that stands clear of the ground (debris pieces are separate)."""
    canon = vertices @ rot_z(frame_yaw).T
    grid, height = top_heightmap(canon, triangles)
    valid = ~np.isnan(height)
    z_lo = np.nanpercentile(height, 2)
    z_hi = np.nanpercentile(height, 99.5)
    mask = valid & (height > z_lo + min_height_frac * (z_hi - z_lo))
    labels, count = ndimage.label(ndimage.binary_closing(mask, iterations=2))
    if count == 0:
        raise ValueError('empty heightmap')
    sizes = ndimage.sum(np.ones_like(labels), labels, range(1, count + 1))
    main = labels == (1 + int(np.argmax(sizes)))
    # trim thin protrusions (gun barrels, antennas, masts) off the box: keep columns / rows that carry at least
    # 35 % of the widest cross-section of the blob
    col_count = main.sum(axis=0)
    row_count = main.sum(axis=1)
    keep_cols = np.nonzero(col_count >= 0.35 * col_count.max())[0]
    keep_rows = np.nonzero(row_count >= 0.35 * row_count.max())[0]
    rows = np.array([keep_rows.min(), keep_rows.max()])
    cols = np.array([keep_cols.min(), keep_cols.max()])
    body = Body()
    body.vertices = canon
    body.triangles = triangles
    body.grid = grid
    body.height = height
    body.mask = main
    body.x0 = grid.u_min + cols.min() * CM
    body.x1 = grid.u_min + (cols.max() + 1) * CM
    body.y1 = grid.v_max - rows.min() * CM
    body.y0 = grid.v_max - (rows.max() + 1) * CM
    footprint = (canon[:, 0] >= body.x0) & (canon[:, 0] <= body.x1) & (canon[:, 1] >= body.y0) & (
        canon[:, 1] <= body.y1)
    body.ground = float(np.percentile(canon[footprint, 2], 2.0))
    body.roof = float(np.nanpercentile(height[main], 90))
    body.top = float(np.nanpercentile(height[main], 99.5))
    body.length = body.x1 - body.x0
    body.half_width = (body.y1 - body.y0) / 2.0
    body.cy = (body.y0 + body.y1) / 2.0
    body.cx = (body.x0 + body.x1) / 2.0
    return body


def height_at(body, x, y):
    col = int((x - body.grid.u_min) / CM)
    row = int((body.grid.v_max - y) / CM)
    if 0 <= row < body.height.shape[0] and 0 <= col < body.height.shape[1]:
        value = body.height[row, col]
        return None if np.isnan(value) else float(value)
    return None


def smoothed_height(body, size=5):
    filled = np.where(body.mask, np.nan_to_num(body.height, nan=body.ground), body.ground)
    return ndimage.median_filter(filled, size=size)


def highest_spot(body, x_range, y_range, size=5, z_max=None):
    """Robust highest point (median filtered, thin lids ignored) inside a canonical box -> (x, y, z)."""
    smooth = smoothed_height(body, size)
    if z_max is not None:
        smooth = np.where(smooth > z_max, -1e9, smooth)
    rows, cols = np.indices(smooth.shape)
    xs = body.grid.u_min + (cols + 0.5) * CM
    ys = body.grid.v_max - (rows + 0.5) * CM
    inside = body.mask & (xs >= x_range[0]) & (xs <= x_range[1]) & (ys >= y_range[0]) & (ys <= y_range[1])
    if not inside.any():
        return None
    values = np.where(inside, smooth, -1e9)
    peak = values.max()
    near = inside & (values >= peak - 4.0)
    return float(xs[near].mean()), float(ys[near].mean()), float(peak)


def turret_forward_yaw(vertices, triangles):
    """Mesh-local yaw (deg) the turret front faces: body orientation (min-area rectangle of the roof footprint)
    resolved to the side the gun sticks out of."""
    grid, height = top_heightmap(vertices, triangles)
    valid = ~np.isnan(height)
    z_lo = np.nanpercentile(height, 2)
    z_hi = np.nanpercentile(height, 98)
    body_mask = valid & (height > z_lo + 0.45 * (z_hi - z_lo))
    labels, count = ndimage.label(body_mask)
    sizes = ndimage.sum(np.ones_like(labels), labels, range(1, count + 1))
    main = labels == (1 + int(np.argmax(sizes)))
    rows, cols = np.nonzero(main)
    pts = np.stack([grid.u_min + cols * CM, grid.v_max - rows * CM], axis=1)
    centre = pts.mean(axis=0)
    best = None
    for deg in np.arange(0.0, 90.0, 1.0):
        r = rot_z(-deg)[:2, :2]
        q = (pts - centre) @ r.T
        area = np.ptp(q[:, 0]) * np.ptp(q[:, 1])
        if best is None or area < best[0]:
            best = (area, deg, q)
    _, base, q = best
    half_x, half_y = np.ptp(q[:, 0]) / 2, np.ptp(q[:, 1]) / 2
    # gun side: the direction with the most mesh beyond the body box (barrel, mantlet)
    all_xy = vertices[:, :2] - centre
    scores = []
    for k in range(4):
        yaw = base + 90.0 * k
        d = np.array([math.cos(math.radians(yaw)), math.sin(math.radians(yaw))])
        along = all_xy @ d
        limit = half_x if k % 2 == 0 else half_y
        beyond = along[along > limit + 10.0] - limit
        scores.append(beyond.sum())
    k = int(np.argmax(scores))
    yaw = (base + 90.0 * k + 180.0) % 360.0 - 180.0
    return yaw, centre, scores
