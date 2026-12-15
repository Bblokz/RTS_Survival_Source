"""Helpers for the veterancy camo scripts (not part of the kit).

Why: on the UV x2 (wrapping) masters every texel shows several times on a mesh (up to 4 tiles, plus mirrored or
reused UVs), and the shipped texel maps keep only the position of the LAST triangle that wrote a texel. To place a
mark on, say, the turret roof, we bake a texel map of just the roof triangles with the kit's own baker
(meshes.bake_texel_map, same uv_scale as info.json), so every roof texel gets its roof position. The leak audit
lists every other triangle of a mesh that shows texels a mark covers.
"""
import os, sys, json
KIT = "C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/kit"
sys.path.insert(0, KIT)
import numpy as np
from PIL import Image
import vetcamo as vc
from meshes import load_mesh, bake_texel_map

ROOT = "C:/Users/basbl/AppData/Local/Temp/claude/s/477664656651/scratchpad/vetcamo/"
_MESH_CACHE = {}


def mesh_info(tid, mesh):
    return json.load(open(ROOT + "texelmaps/" + tid + "/info.json"))["meshes"][mesh]


def mesh_tris(mesh, slots, unit=1.0):
    if mesh not in _MESH_CACHE:
        _MESH_CACHE[mesh] = load_mesh(mesh)
    m = _MESH_CACHE[mesh]
    sel = np.isin(m["SLOT"], slots)
    tri = m["TRI"][sel] * unit
    n = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    area = np.linalg.norm(n, axis=1) / 2
    n = n / np.maximum(2 * area[:, None], 1e-9)
    return {"TRI": tri, "C": tri.mean(1), "N": n, "A": area, "SEL": sel, "mesh": m}


class PartMap:
    """MeshMap-like (COUNT, POS, NRM, X, Y, Z, COVERED, px_per_cm) for a subset of one mesh's triangles."""

    def __init__(self, tid, mesh, tri_mask=None, unit=1.0, pad=3):
        info = mesh_info(tid, mesh)
        self.name = mesh
        m = _MESH_CACHE.get(mesh) or load_mesh(mesh)
        _MESH_CACHE[mesh] = m
        slots = info["slots"]
        scale = float(list(info["uv_scale_slots"].keys())[0])
        self.uv_scale = scale
        sel = np.isin(m["SLOT"], slots)
        idx = np.nonzero(sel)[0]
        if tri_mask is not None:
            idx = idx[tri_mask]
        sub = {"TRI": m["TRI"][idx], "UV0": m["UV0"][idx], "SLOT": m["SLOT"][idx]}
        H = W = 2048
        img = Image.open(ROOT + "sources/" + tid + ".png")
        W, H = img.size
        count, pos, nrm, dens, bounds = bake_texel_map(sub, np.unique(sub["SLOT"]), W, H,
                                                       uv_scale=(scale, scale), pad=pad)
        self.COUNT = count.astype(np.int32)
        self.POS = pos.astype(np.float32) * unit
        self.NRM = nrm.astype(np.float32)
        self.X, self.Y, self.Z = self.POS[..., 0], self.POS[..., 1], self.POS[..., 2]
        self.COVERED = self.COUNT > 0
        self.px_per_cm = dens / unit
        self.bounds = bounds * unit

    region = vc.MeshMap.region


def tri_texel_lists(tid, mesh, coverage_mask, unit=1.0, threshold=0.05):
    """For every triangle of the mesh's camo slots: how many covered (marked) texels it shows. Returns dict with
    per-triangle centroid (cm), normal, 3D area (cm^2) and marked texel count, for triangles that show any mark."""
    info = mesh_info(tid, mesh)
    m = _MESH_CACHE.get(mesh) or load_mesh(mesh)
    _MESH_CACHE[mesh] = m
    scale = float(list(info["uv_scale_slots"].keys())[0])
    H, W = coverage_mask.shape
    sel = np.nonzero(np.isin(m["SLOT"], info["slots"]))[0]
    out = []
    cov = coverage_mask > threshold
    for i in sel:
        uv = m["UV0"][i] * scale
        tile = np.floor(uv.mean(0))
        p = (uv - tile) * np.array([W, H], np.float32)
        x0, y0 = np.floor(p.min(0)).astype(int)
        x1, y1 = np.ceil(p.max(0)).astype(int)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, W - 1), min(y1, H - 1)
        if x1 < x0 or y1 < y0:
            continue
        if not cov[y0:y1 + 1, x0:x1 + 1].any():
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        px, py = xs + 0.5, ys + 0.5
        d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
        if abs(d) < 1e-9:
            continue
        w0 = ((p[1, 1] - p[2, 1]) * (px - p[2, 0]) + (p[2, 0] - p[1, 0]) * (py - p[2, 1])) / d
        w1 = ((p[2, 1] - p[0, 1]) * (px - p[2, 0]) + (p[0, 0] - p[2, 0]) * (py - p[2, 1])) / d
        w2 = 1 - w0 - w1
        inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        hit = (inside & cov[ys, xs]).sum()
        if hit == 0:
            continue
        tri = m["TRI"][i] * unit
        n = np.cross(tri[1] - tri[0], tri[2] - tri[0])
        a = np.linalg.norm(n) / 2
        out.append((i, tri.mean(0), n / max(2 * a, 1e-9), a, hit, inside.sum()))
    return out


def leak_report(tid, mesh, coverage_mask, unit=1.0, expected=None, min_px=30):
    """Prints triangles showing marks, grouped; expected(c, n) -> True marks those that are intended."""
    rows = tri_texel_lists(tid, mesh, coverage_mask, unit)
    bad = []
    for i, c, n, a, hit, tot in rows:
        ok = expected(c, n) if expected else False
        if not ok and hit >= min_px:
            bad.append((hit, i, c, n, a, tot))
    bad.sort(key=lambda r: -r[0])
    print("LEAKS on", mesh, ":", len(bad), "triangles with >=", min_px, "marked px outside intended parts")
    for hit, i, c, n, a, tot in bad[:25]:
        print("   tri %5d  marked px %6d / %6d  c=(%.0f %.0f %.0f) n=(%.2f %.2f %.2f) area %.0f cm2" %
              (i, hit, tot, c[0], c[1], c[2], n[0], n[1], n[2], a))
    return bad


def save_marked(style, marked_layer, marks, coverage, path, wear=0.4):
    out = style.finish(marked_layer, marks, coverage, wear)
    vc.save_rgba(path, out, style.src.ALPHA)
    return out


def preview_entry(tid, mesh, texture, unit_offset=(0, 0, 0)):
    info = mesh_info(tid, mesh)
    s = float(list(info["uv_scale_slots"].keys())[0])
    return {"mesh": mesh, "slots": info["slots"], "texture": texture, "uv_scale": (s, s), "offset": unit_offset}


def render_tricolour(tri, colours, azimuth, elevation, size=420, light=(0.4, 0.3, 0.85)):
    """Flat-colour software render of triangles (N,3,3) with per-triangle RGB colours (N,3); for analysis."""
    import render as R
    right, up, forward = R._view_basis(azimuth, elevation)
    pts = tri.reshape(-1, 3)
    sx, sy, depth = pts @ right, pts @ up, pts @ forward
    span = max(np.ptp(sx), np.ptp(sy)) * 1.06
    cx, cy = (sx.max() + sx.min()) / 2, (sy.max() + sy.min()) / 2
    px = ((sx - cx) / span + 0.5) * size
    py = (0.5 - (sy - cy) / span) * size
    screen = np.stack([px, py, depth], 1).reshape(-1, 3, 3)
    zbuf = np.full((size, size), np.inf, np.float32)
    image = np.zeros((size, size, 3), np.float32) + np.array([0.23, 0.25, 0.27])
    light = np.asarray(light, np.float32) / np.linalg.norm(light)
    normals = np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0])
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    for i in range(len(screen)):
        p = screen[i]
        x0, y0 = max(int(p[:, 0].min()), 0), max(int(p[:, 1].min()), 0)
        x1, y1 = min(int(p[:, 0].max()) + 1, size - 1), min(int(p[:, 1].max()) + 1, size - 1)
        if x1 < x0 or y1 < y0:
            continue
        d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
        if abs(d) < 1e-9:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        qx, qy = xs + 0.5, ys + 0.5
        w0 = ((p[1, 1] - p[2, 1]) * (qx - p[2, 0]) + (p[2, 0] - p[1, 0]) * (qy - p[2, 1])) / d
        w1 = ((p[2, 1] - p[0, 1]) * (qx - p[2, 0]) + (p[0, 0] - p[2, 0]) * (qy - p[2, 1])) / d
        inside = (w0 >= 0) & (w1 >= 0) & (1 - w0 - w1 >= 0)
        if not inside.any():
            continue
        z = (w0 * p[0, 2] + w1 * p[1, 2] + (1 - w0 - w1) * p[2, 2])[inside]
        yy, xx = ys[inside], xs[inside]
        nearer = z < zbuf[yy, xx]
        yy, xx = yy[nearer], xx[nearer]
        zbuf[yy, xx] = z[nearer]
        n = normals[i] if normals[i] @ forward < 0 else -normals[i]
        image[yy, xx] = colours[i] * (0.35 + 0.65 * max(0.0, float(n @ light)))
    return np.clip(image, 0, 1)


def tricolour_sheet(tri, colours, out, views=(("rts", 35, 55), ("top", 0, 89.9), ("left", -90, 10), ("right", 90, 10),
                                            ("rear", 180, 20), ("front", 0, 15)), size=420):
    tiles = [render_tricolour(tri, colours, a, e, size) for _, a, e in views]
    Image.fromarray((np.hstack(tiles) * 255).astype(np.uint8)).save(out)


def heightmap(tri, xr, yr, res=1.0, samples_per_cm2=4, rng_seed=0):
    """Top-down max-z map (rows = x descending, cols = y ascending) by sampling triangles."""
    rng = np.random.default_rng(rng_seed)
    a = np.linalg.norm(np.cross(tri[:, 1] - tri[:, 0], tri[:, 2] - tri[:, 0]), axis=1) / 2
    n = np.clip((a * samples_per_cm2).astype(int), 3, 200000)
    idx = np.repeat(np.arange(len(tri)), n)
    r1, r2 = rng.random(len(idx)), rng.random(len(idx))
    flip = r1 + r2 > 1
    r1[flip], r2[flip] = 1 - r1[flip], 1 - r2[flip]
    p = tri[idx, 0] + r1[:, None] * (tri[idx, 1] - tri[idx, 0]) + r2[:, None] * (tri[idx, 2] - tri[idx, 0])
    H = int((xr[1] - xr[0]) / res) + 1
    W = int((yr[1] - yr[0]) / res) + 1
    hm = np.full((H, W), -1e9, np.float32)
    rows = ((xr[1] - p[:, 0]) / res).astype(int)
    cols = ((p[:, 1] - yr[0]) / res).astype(int)
    ok = (rows >= 0) & (rows < H) & (cols >= 0) & (cols < W)
    np.maximum.at(hm, (rows[ok], cols[ok]), p[ok, 2])
    return hm


def render_tex(tid, mesh, texture, azimuth, elevation, size=700, keep=None, unit=1.0, light=(0.4, 0.3, 0.85),
               extra=None):
    """Like render.render, for one mesh, with a centroid filter keep(C)->bool mask to zoom on a part."""
    info = mesh_info(tid, mesh)
    s = float(list(info["uv_scale_slots"].keys())[0])
    m = _MESH_CACHE.get(mesh) or load_mesh(mesh)
    _MESH_CACHE[mesh] = m
    tris = m["TRI"] * unit
    uvs = m["UV0"] * s
    camo = np.isin(m["SLOT"], info["slots"])
    if keep is not None:
        k = keep(tris.mean(1))
        tris, uvs, camo = tris[k], uvs[k], camo[k]
    tex = np.asarray(Image.open(texture).convert("RGB")).astype(np.float32) / 255 if isinstance(texture, str) else texture
    import render as R
    right, up, forward = R._view_basis(azimuth, elevation)
    pts = tris.reshape(-1, 3)
    sx, sy, depth = pts @ right, pts @ up, pts @ forward
    span = max(np.ptp(sx), np.ptp(sy)) * 1.06
    cx, cy = (sx.max() + sx.min()) / 2, (sy.max() + sy.min()) / 2
    px = ((sx - cx) / span + 0.5) * size
    py = (0.5 - (sy - cy) / span) * size
    screen = np.stack([px, py, depth], 1).reshape(-1, 3, 3)
    zbuf = np.full((size, size), np.inf, np.float32)
    image = np.zeros((size, size, 3), np.float32) + np.array([0.23, 0.25, 0.27])
    light = np.asarray(light, np.float32) / np.linalg.norm(light)
    normals = np.cross(tris[:, 1] - tris[:, 0], tris[:, 2] - tris[:, 0])
    normals /= np.maximum(np.linalg.norm(normals, axis=1, keepdims=True), 1e-9)
    th, tw = tex.shape[:2]
    for i in range(len(screen)):
        p = screen[i]
        x0, y0 = max(int(p[:, 0].min()), 0), max(int(p[:, 1].min()), 0)
        x1, y1 = min(int(p[:, 0].max()) + 1, size - 1), min(int(p[:, 1].max()) + 1, size - 1)
        if x1 < x0 or y1 < y0:
            continue
        d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
        if abs(d) < 1e-9:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        qx, qy = xs + 0.5, ys + 0.5
        w0 = ((p[1, 1] - p[2, 1]) * (qx - p[2, 0]) + (p[2, 0] - p[1, 0]) * (qy - p[2, 1])) / d
        w1 = ((p[2, 1] - p[0, 1]) * (qx - p[2, 0]) + (p[0, 0] - p[2, 0]) * (qy - p[2, 1])) / d
        w2 = 1 - w0 - w1
        inside = (w0 >= 0) & (w1 >= 0) & (w2 >= 0)
        if not inside.any():
            continue
        z = (w0 * p[0, 2] + w1 * p[1, 2] + w2 * p[2, 2])[inside]
        yy, xx = ys[inside], xs[inside]
        nearer = z < zbuf[yy, xx]
        if not nearer.any():
            continue
        yy, xx = yy[nearer], xx[nearer]
        a, b, c = w0[inside][nearer], w1[inside][nearer], w2[inside][nearer]
        zbuf[yy, xx] = z[nearer]
        n = normals[i] if normals[i] @ forward < 0 else -normals[i]
        shade = 0.35 + 0.65 * max(0.0, float(n @ light))
        if not camo[i]:
            image[yy, xx] = np.array([0.42, 0.42, 0.40]) * shade
            continue
        uv = a[:, None] * uvs[i, 0] + b[:, None] * uvs[i, 1] + c[:, None] * uvs[i, 2]
        tx = np.mod(uv[:, 0], 1.0) * (tw - 1)
        ty = np.mod(uv[:, 1], 1.0) * (th - 1)
        image[yy, xx] = tex[ty.astype(int), tx.astype(int)] * shade
    return np.clip(image, 0, 1)


def zoom_sheet(tid, mesh, texture, views, out, size=700, keep=None, unit=1.0):
    tiles = [render_tex(tid, mesh, texture, a, e, size, keep, unit) for a, e in views]
    Image.fromarray((np.hstack(tiles) * 255).astype(np.uint8)).save(out)


def leak_weight_map(tid, mesh, tri_mask, unit=1.0, W=2048, H=2048):
    """Per texel: visible 3D area (cm^2) per texel summed over the triangles in tri_mask (the faces where a mark
    would be a leak). area per px = 1 / density^2 of that triangle."""
    info = mesh_info(tid, mesh)
    m = _MESH_CACHE.get(mesh) or load_mesh(mesh)
    _MESH_CACHE[mesh] = m
    scale = float(list(info["uv_scale_slots"].keys())[0])
    sel = np.nonzero(np.isin(m["SLOT"], info["slots"]))[0][tri_mask]
    acc = np.zeros((H, W), np.float32)
    for i in sel:
        tri = m["TRI"][i] * unit
        a3 = np.linalg.norm(np.cross(tri[1] - tri[0], tri[2] - tri[0])) / 2
        uv = m["UV0"][i] * scale
        tile = np.floor(uv.mean(0))
        p = (uv - tile) * np.array([W, H], np.float32)
        apx = abs((p[1, 0] - p[0, 0]) * (p[2, 1] - p[0, 1]) - (p[1, 1] - p[0, 1]) * (p[2, 0] - p[0, 0])) / 2
        if apx < 1e-6 or a3 < 1e-6:
            continue
        x0, y0 = np.floor(p.min(0)).astype(int)
        x1, y1 = np.ceil(p.max(0)).astype(int)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, W - 1), min(y1, H - 1)
        if x1 < x0 or y1 < y0:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        px, py = xs + 0.5, ys + 0.5
        d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
        w0 = ((p[1, 1] - p[2, 1]) * (px - p[2, 0]) + (p[2, 0] - p[1, 0]) * (py - p[2, 1])) / d
        w1 = ((p[2, 1] - p[0, 1]) * (px - p[2, 0]) + (p[0, 0] - p[2, 0]) * (py - p[2, 1])) / d
        inside = (w0 >= 0) & (w1 >= 0) & (1 - w0 - w1 >= 0)
        acc[ys[inside], xs[inside]] += a3 / apx
    return acc


def stamp_alpha(stamp, mask, u, v):
    """Total coverage of a stamp on texels in mask (HxW float)."""
    out = np.zeros(mask.shape, np.float32)
    ys, xs = np.nonzero(mask)
    for name in stamp.layers:
        out[ys, xs] = np.maximum(out[ys, xs], stamp.sample(name, u[ys, xs], v[ys, xs]))
    return out


def tri_radius(tri):
    c = tri.mean(1)
    return c, np.linalg.norm(tri - c[:, None], axis=2).max(1)


def local_part(t, base_mask, centre, radius, axes=(0, 1)):
    """Triangles of base_mask that reach within radius of centre (in the given axes)."""
    c, rad = tri_radius(t["TRI"])
    d = np.hypot(c[:, axes[0]] - centre[0], c[:, axes[1]] - centre[1])
    return base_mask & (d < radius + rad)
