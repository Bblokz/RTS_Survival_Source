"""Geometry helpers (plain Python + numpy + PIL, outside Unreal) for the crew hatch planner.

load_geo(name)      -> (vertices Nx3 float32 cm, triangles Mx3 int32) from Saved/CrewEscape/Wrecks/geo/<name>.bin
sample_surface()    -> dense surface points + triangle normals (area-proportional samples), for splat rendering
heightmap()         -> top-view max-Z map (cm, NaN = empty) on a fixed cm grid
render_views()      -> top / side / rear PIL images with the planned sockets drawn on them
"""
import json
import math
import os

import numpy as np
from PIL import Image, ImageDraw, ImageFont

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/CrewEscape/Wrecks/'
GEO = ROOT + 'geo/'

KIND_COLOURS = {
    'TurretTop': (255, 60, 60), 'TurretRear': (255, 150, 40), 'HullTop': (60, 140, 255), 'Belly': (40, 220, 90),
    'Rear': (230, 60, 230), 'Side': (40, 230, 230), 'Door': (250, 230, 40), 'OpenTop': (255, 255, 255),
}


def load_geo(name):
    with open(GEO + name + '.bin', 'rb') as handle:
        header = json.loads(handle.readline().decode('utf-8'))
        data = handle.read()
    nv, nt = header['nv'], header['nt']
    vertices = np.frombuffer(data, dtype='<f4', count=nv * 3).reshape(nv, 3).astype(np.float64)
    triangles = np.frombuffer(data, dtype='<i4', count=nt * 3, offset=nv * 12).reshape(nt, 3)
    return vertices, triangles


def sample_surface(vertices, triangles, spacing=1.5, max_points=6_000_000):
    """Area-proportional random points on every triangle (plus its corners) with the triangle normal."""
    a = vertices[triangles[:, 0]]
    b = vertices[triangles[:, 1]]
    c = vertices[triangles[:, 2]]
    cross = np.cross(b - a, c - a)
    area = 0.5 * np.linalg.norm(cross, axis=1)
    normals = cross / np.maximum(2 * area, 1e-9)[:, None]
    counts = np.ceil(area / (spacing * spacing) * 2.0).astype(np.int64) + 1
    total = counts.sum()
    if total > max_points:
        counts = np.maximum(1, (counts * (max_points / total)).astype(np.int64))
    tri_index = np.repeat(np.arange(len(triangles)), counts)
    rng = np.random.default_rng(7)
    r1 = rng.random(len(tri_index))
    r2 = rng.random(len(tri_index))
    flip = r1 + r2 > 1
    r1[flip] = 1 - r1[flip]
    r2[flip] = 1 - r2[flip]
    points = a[tri_index] + (b - a)[tri_index] * r1[:, None] + (c - a)[tri_index] * r2[:, None]
    points = np.concatenate([points, a, b, c])
    point_normals = np.concatenate([normals[tri_index], normals, normals, normals])
    return points, point_normals


class Grid:
    """Axis grid in mesh cm: u axis -> image x, v axis -> image y (v grows down the image)."""

    def __init__(self, u_min, u_max, v_min, v_max, cm_per_px):
        self.u_min, self.v_max, self.cm = u_min, v_max, cm_per_px
        self.w = int(math.ceil((u_max - u_min) / cm_per_px)) + 1
        self.h = int(math.ceil((v_max - v_min) / cm_per_px)) + 1

    def px(self, u, v):
        return (np.asarray(u) - self.u_min) / self.cm, (self.v_max - np.asarray(v)) / self.cm


def raster(grid, tri_u, tri_v, tri_d, tri_val, keep='max'):
    """Z-buffer rasterisation of triangles given per-corner (u, v, depth) arrays Mx3 and a per-triangle value."""
    depth_map = np.full((grid.h, grid.w), -np.inf if keep == 'max' else np.inf)
    value_map = np.full((grid.h, grid.w), np.nan)
    pu = (tri_u - grid.u_min) / grid.cm
    pv = (grid.v_max - tri_v) / grid.cm
    sign = 1.0 if keep == 'max' else -1.0
    for t in range(len(pu)):
        x0, x1 = int(max(0, np.floor(pu[t].min()))), int(min(grid.w - 1, np.ceil(pu[t].max())))
        y0, y1 = int(max(0, np.floor(pv[t].min()))), int(min(grid.h - 1, np.ceil(pv[t].max())))
        if x1 < x0 or y1 < y0:
            continue
        xs, ys = np.meshgrid(np.arange(x0, x1 + 1) + 0.5, np.arange(y0, y1 + 1) + 0.5)
        (ax, bx, cx), (ay, by, cy) = pu[t], pv[t]
        det = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(det) < 1e-12:
            # degenerate in this view (edge-on): draw its corners only
            for k in range(3):
                ix, iy = int(np.clip(pu[t][k], 0, grid.w - 1)), int(np.clip(pv[t][k], 0, grid.h - 1))
                if sign * tri_d[t][k] > sign * depth_map[iy, ix]:
                    depth_map[iy, ix] = tri_d[t][k]
                    value_map[iy, ix] = tri_val[t]
            continue
        l1 = ((by - cy) * (xs - cx) + (cx - bx) * (ys - cy)) / det
        l2 = ((cy - ay) * (xs - cx) + (ax - cx) * (ys - cy)) / det
        l3 = 1 - l1 - l2
        eps = -0.35 / max(1.0, (x1 - x0 + y1 - y0))
        inside = (l1 >= eps) & (l2 >= eps) & (l3 >= eps)
        if not inside.any():
            continue
        d = l1 * tri_d[t][0] + l2 * tri_d[t][1] + l3 * tri_d[t][2]
        sub_d = depth_map[y0:y1 + 1, x0:x1 + 1]
        sub_v = value_map[y0:y1 + 1, x0:x1 + 1]
        better = inside & (sign * d > sign * sub_d)
        sub_d[better] = d[better]
        sub_v[better] = tri_val[t]
    depth_map[np.isinf(depth_map)] = np.nan
    return depth_map, value_map


def splat(grid, u, v, depth, value, keep='max'):
    """Per-pixel depth test: keeps the value of the point with max (or min) depth."""
    iu = np.clip(((u - grid.u_min) / grid.cm).astype(np.int64), 0, grid.w - 1)
    iv = np.clip(((grid.v_max - v) / grid.cm).astype(np.int64), 0, grid.h - 1)
    flat = iv * grid.w + iu
    order = np.argsort(depth if keep == 'max' else -depth, kind='stable')
    depth_map = np.full(grid.w * grid.h, np.nan)
    value_map = np.full(grid.w * grid.h, np.nan)
    depth_map[flat[order]] = depth[order]
    value_map[flat[order]] = value[order]
    depth_map = depth_map.reshape(grid.h, grid.w)
    value_map = value_map.reshape(grid.h, grid.w)
    return _fill_specks(depth_map, value_map, keep)


def _fill_specks(depth_map, value_map, keep, passes=2):
    """Fills single empty pixels (sampling gaps) from the best 3x3 neighbour."""
    for _ in range(passes):
        empty = np.isnan(depth_map)
        if not empty.any():
            break
        pad_d = np.pad(depth_map, 1, constant_values=np.nan)
        pad_v = np.pad(value_map, 1, constant_values=np.nan)
        h, w = depth_map.shape
        stack_d = np.stack([pad_d[1 + dy:1 + dy + h, 1 + dx:1 + dx + w] for dy in (-1, 0, 1) for dx in (-1, 0, 1)])
        stack_v = np.stack([pad_v[1 + dy:1 + dy + h, 1 + dx:1 + dx + w] for dy in (-1, 0, 1) for dx in (-1, 0, 1)])
        count = np.sum(~np.isnan(stack_d), axis=0)
        filler = np.where(np.isnan(stack_d), -np.inf if keep == 'max' else np.inf, stack_d)
        index = np.argmax(filler, axis=0) if keep == 'max' else np.argmin(filler, axis=0)
        best_d = np.take_along_axis(stack_d, index[None], 0)[0]
        best_v = np.take_along_axis(stack_v, index[None], 0)[0]
        fill = empty & (count >= 5)
        depth_map = np.where(fill, best_d, depth_map)
        value_map = np.where(fill, best_v, value_map)
    return depth_map, value_map


def heightmap(points, cm_per_px=2.0, bounds=None):
    x, y, z = points[:, 0], points[:, 1], points[:, 2]
    if bounds is None:
        bounds = (x.min(), x.max(), y.min(), y.max())
    # Top view: image right = +X (forward), image up = -Y (Unreal left), so the view matches the editor top view.
    grid = Grid(bounds[0], bounds[1], -bounds[3], -bounds[2], cm_per_px)
    height, _ = splat(grid, x, -y, z, z, 'max')
    return grid, height


def _shade(depth_map, normal_light, empty=(24, 26, 30)):
    img = np.zeros(depth_map.shape + (3,), dtype=np.uint8)
    valid = ~np.isnan(normal_light)
    light = np.clip(normal_light, 0, 1)
    shade = (50 + 205 * light)
    img[..., 0] = np.where(valid, shade * 0.95, empty[0])
    img[..., 1] = np.where(valid, shade * 0.92, empty[1])
    img[..., 2] = np.where(valid, shade * 0.85, empty[2])
    return img


def _light(normals, direction):
    d = np.asarray(direction, dtype=np.float64)
    d /= np.linalg.norm(d)
    return np.abs(normals @ d) * 0.75 + 0.25 * np.abs(normals[:, 2])


def _hillshade(height, cm):
    filled = np.where(np.isnan(height), np.nanmin(height) if np.any(~np.isnan(height)) else 0, height)
    gy, gx = np.gradient(filled, cm)
    # light from the upper left of the image (front-left in mesh terms)
    nx, ny, nz = -gx, -gy, np.ones_like(gx)
    norm = np.sqrt(nx * nx + ny * ny + nz * nz)
    lx, ly, lz = -0.5, 0.5, 0.7
    shade = (nx * lx + ny * ly + nz * lz) / norm / math.sqrt(lx * lx + ly * ly + lz * lz)
    shade = np.where(np.isnan(height), np.nan, shade)
    return shade


def _height_tint(img, height):
    valid = ~np.isnan(height)
    if not np.any(valid):
        return img
    lo, hi = np.nanpercentile(height, 2), np.nanmax(height)
    t = np.clip((height - lo) / max(hi - lo, 1e-6), 0, 1)
    t = np.where(valid, t, 0)
    out = img.astype(np.float64)
    out[..., 0] *= 0.75 + 0.35 * t
    out[..., 2] *= 1.15 - 0.45 * t
    return np.clip(out, 0, 255).astype(np.uint8)


def _font(size=13):
    for path in ('C:/Windows/Fonts/consola.ttf', 'C:/Windows/Fonts/arial.ttf'):
        if os.path.exists(path):
            return ImageFont.truetype(path, size)
    return ImageFont.load_default()


def _arrow(draw, x0, y0, dx, dy, colour, length=28, width=3):
    norm = math.hypot(dx, dy)
    if norm < 1e-6:
        draw.ellipse([x0 - 6, y0 - 6, x0 + 6, y0 + 6], outline=colour, width=2)
        return
    dx, dy = dx / norm, dy / norm
    x1, y1 = x0 + dx * length, y0 + dy * length
    draw.line([x0, y0, x1, y1], fill=colour, width=width)
    left = (x1 - dx * 9 - dy * 6, y1 - dy * 9 + dx * 6)
    right = (x1 - dx * 9 + dy * 6, y1 - dy * 9 - dx * 6)
    draw.polygon([(x1, y1), left, right], fill=colour)


def _ticks(draw, grid, factor, u_axis, v_axis, font, step=50):
    """cm ticks along the image edges: u (image x) labels at the bottom, v (image y) at the left."""
    w, h = grid.w * factor, grid.h * factor
    u0 = math.ceil(grid.u_min / step) * step
    u = u0
    while (u - grid.u_min) / grid.cm * factor < w:
        x = (u - grid.u_min) / grid.cm * factor
        major = u % (step * 2) == 0
        draw.line([x, h - (10 if major else 5), x, h], fill=(150, 150, 150))
        draw.line([x, 0, x, 6 if major else 3], fill=(150, 150, 150))
        if major:
            draw.text((x + 2, h - 22), '%s%d' % (u_axis, u), fill=(170, 170, 170), font=font)
        u += step
    v_top = grid.v_max
    v = math.floor(v_top / step) * step
    while (v_top - v) / grid.cm * factor < h:
        y = (v_top - v) / grid.cm * factor
        major = v % (step * 2) == 0
        draw.line([0, y, 10 if major else 5, y], fill=(150, 150, 150))
        draw.line([w - (10 if major else 5), y, w, y], fill=(150, 150, 150))
        if major:
            draw.text((12, y - 7), '%s%d' % (v_axis, v), fill=(170, 170, 170), font=font)
        v -= step


def _scale_up(img, factor):
    return img.resize((img.width * factor, img.height * factor), Image.NEAREST) if factor > 1 else img


def _tri_light(vertices, triangles, direction):
    a, b, c = (vertices[triangles[:, k]] for k in range(3))
    n = np.cross(b - a, c - a)
    n /= np.maximum(np.linalg.norm(n, axis=1), 1e-9)[:, None]
    d = np.asarray(direction, dtype=np.float64)
    d /= np.linalg.norm(d)
    return np.abs(n @ d) * 0.8 + 0.2 * np.abs(n[:, 2])


def _view_image(grid, depth, light, tint_height=None):
    img = _shade(depth, light)
    if tint_height is not None:
        img = _height_tint(img, tint_height)
    return Image.fromarray(img)


def render_views(vertices, triangles, sockets, title, out_prefix, cm_per_px=None, extra_marks=None, crop=None,
                 tick_step=50, window=None):
    """Writes <out_prefix>_top.png, _side.png, _rear.png (z-buffer raster). sockets: plan entries (mesh-local).
    crop: optional (xmin, xmax, ymin, ymax, zmin, zmax) to ignore loose debris far from the body."""
    keep = np.ones(len(triangles), dtype=bool)
    if crop is not None:
        centre = vertices[triangles].mean(axis=1)
        keep = ((centre[:, 0] >= crop[0]) & (centre[:, 0] <= crop[1]) & (centre[:, 1] >= crop[2]) &
                (centre[:, 1] <= crop[3]) & (centre[:, 2] >= crop[4]) & (centre[:, 2] <= crop[5]))
    tris = triangles[keep]
    used = vertices[np.unique(tris)]
    x, y, z = used[:, 0], used[:, 1], used[:, 2]
    span = max(x.max() - x.min(), y.max() - y.min(), z.max() - z.min())
    if cm_per_px is None:
        cm_per_px = max(span / 640.0, 0.4)
    pad = 14 * cm_per_px
    bounds = (x.min() - pad, x.max() + pad, y.min() - pad, y.max() + pad)
    zlo, zhi = z.min() - pad, z.max() + pad
    if window is not None:
        # view window (xmin, xmax, ymin, ymax, zmin, zmax); every triangle is still drawn (clipped)
        bounds = tuple(window[:4])
        zlo, zhi = window[4], window[5]
        tris = triangles
    font = _font(13)
    outputs = {}
    extra_marks = extra_marks or []
    tv = vertices[tris]

    # ---------------- top: image right = +X, image down = +Y (Unreal top view)
    grid = Grid(bounds[0], bounds[1], -bounds[3], -bounds[2], cm_per_px)
    height, light = raster(grid, tv[:, :, 0], -tv[:, :, 1], tv[:, :, 2], _tri_light(vertices, tris, (-0.4, 0.5, 0.8)))
    top = _view_image(grid, height, light, height)
    factor = max(1, int(760 / max(top.width, top.height)))
    top = _scale_up(top, factor)
    draw = ImageDraw.Draw(top)
    _ticks(draw, grid, factor, 'x', '-y', _font(11), tick_step)

    def top_px(px_, py_):
        u, v = grid.px(px_, -py_)
        return float(u) * factor, float(v) * factor

    for mark in extra_marks:
        mx, my = top_px(mark['loc'][0], mark['loc'][1])
        draw.rectangle([mx - 4, my - 4, mx + 4, my + 4], outline=(0, 255, 255), width=2)
        draw.text((mx + 6, my - 6), mark['name'], fill=(0, 255, 255), font=font)
    for socket in sockets:
        colour = KIND_COLOURS.get(socket['kind'], (255, 255, 255))
        sx, sy = top_px(socket['location'][0], socket['location'][1])
        yaw = math.radians(socket['rotation'][1])
        _arrow(draw, sx, sy, math.cos(yaw), math.sin(yaw), colour)
        draw.ellipse([sx - 5, sy - 5, sx + 5, sy + 5], fill=colour, outline=(0, 0, 0))
        draw.text((sx + 7, sy + 4), socket['socket_name'].replace('CrewHatch_', ''), fill=colour, font=font)
    draw.text((6, 4), title + '  TOP (+X right, +Y down)', fill=(255, 255, 0), font=font)
    top.save(out_prefix + '_top.png')
    outputs['top'] = out_prefix + '_top.png'

    # ---------------- side: viewer at -Y looking +Y. image right = +X, image up = +Z
    grid_s = Grid(bounds[0], bounds[1], zlo, zhi, cm_per_px)
    depth, light = raster(grid_s, tv[:, :, 0], tv[:, :, 2], -tv[:, :, 1], _tri_light(vertices, tris, (0.3, -1.0, 0.6)))
    side = _view_image(grid_s, depth, light)
    factor_s = max(1, int(760 / max(side.width, side.height)))
    side = _scale_up(side, factor_s)
    draw = ImageDraw.Draw(side)
    _ticks(draw, grid_s, factor_s, 'x', 'z', _font(11), tick_step)
    for mark in extra_marks:
        u, v = grid_s.px(mark['loc'][0], mark['loc'][2])
        mx, my = float(u) * factor_s, float(v) * factor_s
        draw.rectangle([mx - 4, my - 4, mx + 4, my + 4], outline=(0, 255, 255), width=2)
        draw.text((mx + 6, my - 18), mark['name'], fill=(0, 255, 255), font=font)
    for socket in sockets:
        colour = KIND_COLOURS.get(socket['kind'], (255, 255, 255))
        u, v = grid_s.px(socket['location'][0], socket['location'][2])
        sx, sy = float(u) * factor_s, float(v) * factor_s
        yaw = math.radians(socket['rotation'][1])
        _arrow(draw, sx, sy, math.cos(yaw), 0.0, colour, length=22)
        draw.ellipse([sx - 5, sy - 5, sx + 5, sy + 5], fill=colour, outline=(0, 0, 0))
        draw.text((sx + 7, sy - 16), socket['socket_name'].replace('CrewHatch_', ''), fill=colour, font=font)
    draw.text((6, 4), title + '  SIDE from -Y (+X right, +Z up)', fill=(255, 255, 0), font=font)
    side.save(out_prefix + '_side.png')
    outputs['side'] = out_prefix + '_side.png'

    # ---------------- rear: viewer at -X looking +X. image right = +Y, image up = +Z
    grid_r = Grid(bounds[2], bounds[3], zlo, zhi, cm_per_px)
    depth, light = raster(grid_r, tv[:, :, 1], tv[:, :, 2], -tv[:, :, 0], _tri_light(vertices, tris, (-1.0, 0.3, 0.6)))
    rear = _view_image(grid_r, depth, light)
    factor_r = max(1, int(420 / max(rear.width, rear.height)))
    rear = _scale_up(rear, factor_r)
    draw = ImageDraw.Draw(rear)
    _ticks(draw, grid_r, factor_r, 'y', 'z', _font(11), tick_step)
    for socket in sockets:
        colour = KIND_COLOURS.get(socket['kind'], (255, 255, 255))
        u, v = grid_r.px(socket['location'][1], socket['location'][2])
        sx, sy = float(u) * factor_r, float(v) * factor_r
        draw.ellipse([sx - 5, sy - 5, sx + 5, sy + 5], fill=colour, outline=(0, 0, 0))
        draw.text((sx + 7, sy - 16), socket['socket_name'].replace('CrewHatch_', ''), fill=colour, font=font)
    draw.text((6, 4), 'REAR from -X (+Y right, +Z up)', fill=(255, 255, 0), font=font)
    rear.save(out_prefix + '_rear.png')
    outputs['rear'] = out_prefix + '_rear.png'
    return outputs


def contact_sheet(image_paths, labels, out_path, columns=3, cell=(460, 300)):
    font = _font(14)
    rows = int(math.ceil(len(image_paths) / columns))
    sheet = Image.new('RGB', (cell[0] * columns, (cell[1] + 18) * rows), (10, 10, 12))
    draw = ImageDraw.Draw(sheet)
    for index, (path, label) in enumerate(zip(image_paths, labels)):
        img = Image.open(path)
        img.thumbnail(cell)
        cx, cy = (index % columns) * cell[0], (index // columns) * (cell[1] + 18)
        sheet.paste(img, (cx, cy + 18))
        draw.text((cx + 4, cy + 2), label, fill=(255, 255, 0), font=font)
    sheet.save(out_path)
    return out_path


# ------------------------------------------------------------------ ray casting (mesh-local cm)
def raycast(vertices, triangles, origin, direction, both_sides=True):
    """Nearest hit distance t >= 0 along direction (Moller-Trumbore, all triangles); None if no hit."""
    o = np.asarray(origin, dtype=np.float64)
    d = np.asarray(direction, dtype=np.float64)
    d = d / np.linalg.norm(d)
    a = vertices[triangles[:, 0]]
    e1 = vertices[triangles[:, 1]] - a
    e2 = vertices[triangles[:, 2]] - a
    p = np.cross(d, e2)
    det = np.einsum('ij,ij->i', e1, p)
    ok = np.abs(det) > 1e-9 if both_sides else det > 1e-9
    inv = np.where(ok, 1.0 / np.where(ok, det, 1.0), 0.0)
    s = o - a
    u = np.einsum('ij,ij->i', s, p) * inv
    q = np.cross(s, e1)
    v = (q @ d) * inv
    t = np.einsum('ij,ij->i', e2, q) * inv
    hit = ok & (u >= 0) & (v >= 0) & (u + v <= 1) & (t >= 0)
    if not hit.any():
        return None
    return float(t[hit].min())


def top_z(vertices, triangles, x, y, z_from=2000.0, below=None):
    """Z of the first surface hit by a ray straight down at (x, y). below: start the ray at this z instead."""
    start = z_from if below is None else below
    t = raycast(vertices, triangles, (x, y, start), (0, 0, -1))
    return None if t is None else start - t


def surface_along(vertices, triangles, start, direction):
    """First hit point from start along direction (e.g. from outside the hull towards its centre)."""
    t = raycast(vertices, triangles, start, direction)
    if t is None:
        return None
    d = np.asarray(direction, dtype=np.float64)
    d /= np.linalg.norm(d)
    return np.asarray(start, dtype=np.float64) + d * t


def ground_z(vertices, triangles, x_range, y_abs_range, percentile=3.0):
    """Track/wheel contact height: low percentile of the vertex z inside the running-gear band."""
    vx, vy, vz = vertices[:, 0], vertices[:, 1], vertices[:, 2]
    band = (vx >= x_range[0]) & (vx <= x_range[1]) & (np.abs(vy) >= y_abs_range[0]) & (np.abs(vy) <= y_abs_range[1])
    if band.sum() < 10:
        band = (vx >= x_range[0]) & (vx <= x_range[1])
    return float(np.percentile(vz[band], percentile))
