"""Mesh data for the veterancy camo kit: the dumped meshes (meshdump/*.txt -> meshnpz/*.npz) and texel maps.

A dumped mesh has per triangle: material slot, three corner positions (mesh-local cm, Unreal axes: +X forward,
+Y right, +Z up) and UV0 / UV1 (Unreal UV: u right, v down, (0,0) = texture top-left).
"""
import os
import numpy as np

KIT = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(KIT)
DUMP = os.path.join(ROOT, "meshdump")
NPZ = os.path.join(ROOT, "meshnpz")


def load_mesh(name):
    """Returns dict TRI (N,3,3) cm, UV0 (N,3,2), UV1 (N,3,2), SLOT (N,), SLOTS (material path per slot)."""
    cached = os.path.join(NPZ, name + ".npz")
    if os.path.exists(cached):
        data = np.load(cached, allow_pickle=True)
        return {key: data[key] for key in data.files}
    with open(os.path.join(DUMP, name + ".txt")) as handle:
        header = handle.readline().strip()
        rows = np.loadtxt(handle, ndmin=2) if os.path.getsize(os.path.join(DUMP, name + ".txt")) > len(header) + 2 else np.zeros((0, 22))
    slots = header.split(" slots ", 1)[1].split("|") if " slots " in header else []
    mesh = {"TRI": rows[:, 1:10].reshape(-1, 3, 3).astype(np.float32),
            "UV0": rows[:, 10:16].reshape(-1, 3, 2).astype(np.float32),
            "UV1": rows[:, 16:22].reshape(-1, 3, 2).astype(np.float32),
            "SLOT": rows[:, 0].astype(np.int16), "SLOTS": np.array(slots)}
    os.makedirs(NPZ, exist_ok=True)
    np.savez_compressed(cached, **mesh)
    return mesh


def bake_texel_map(mesh, slots, width, height, uv_channel=0, uv_scale=(1.0, 1.0), uv_offset=(0.0, 0.0), pad=3):
    """Rasterises the triangles of the given material slots into texture space.

    Returns COUNT (how many triangles show each texel), POS, NRM (mesh-local), PX_PER_CM (median texel density) and
    BOUNDS (min, max of the rasterised triangles). Texels within pad pixels of an island take the nearest island
    values, so marks reach the island edges that texture filtering samples.
    """
    from scipy import ndimage
    select = np.isin(mesh["SLOT"], np.asarray(slots))
    tris = mesh["TRI"][select]
    uvs = mesh["UV%d" % uv_channel][select] * np.asarray(uv_scale, np.float32) + np.asarray(uv_offset, np.float32)
    count = np.zeros((height, width), np.uint16)
    pos = np.zeros((height, width, 3), np.float32)
    nrm = np.zeros((height, width, 3), np.float32)
    densities, weights = [], []
    for tri, uv in zip(tris, uvs):
        tile = np.floor(uv.mean(0))
        p = (uv - tile) * np.array([width, height], np.float32)
        normal = np.cross(tri[1] - tri[0], tri[2] - tri[0])
        area3d = np.linalg.norm(normal) / 2
        area_px = abs(np.cross(p[1] - p[0], p[2] - p[0])) / 2
        if area3d < 1e-6 or area_px < 1e-6:
            continue
        densities.append(np.sqrt(area_px / area3d))
        weights.append(area3d)
        normal = normal / (2 * area3d)
        x0, y0 = np.floor(p.min(0)).astype(int)
        x1, y1 = np.ceil(p.max(0)).astype(int)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, width - 1), min(y1, height - 1)
        if x1 < x0 or y1 < y0:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        px, py = xs + 0.5, ys + 0.5
        d = (p[1, 1] - p[2, 1]) * (p[0, 0] - p[2, 0]) + (p[2, 0] - p[1, 0]) * (p[0, 1] - p[2, 1])
        w0 = ((p[1, 1] - p[2, 1]) * (px - p[2, 0]) + (p[2, 0] - p[1, 0]) * (py - p[2, 1])) / d
        w1 = ((p[2, 1] - p[0, 1]) * (px - p[2, 0]) + (p[0, 0] - p[2, 0]) * (py - p[2, 1])) / d
        w2 = 1 - w0 - w1
        inside = (w0 >= -1e-4) & (w1 >= -1e-4) & (w2 >= -1e-4)
        if not inside.any():
            continue
        yy, xx = ys[inside], xs[inside]
        position = w0[inside, None] * tri[0] + w1[inside, None] * tri[1] + w2[inside, None] * tri[2]
        count[yy, xx] += 1
        pos[yy, xx] = position
        nrm[yy, xx] = normal
    covered = count > 0
    if covered.any() and pad > 0:
        distance, (iy, ix) = ndimage.distance_transform_edt(~covered, return_indices=True)
        near = (~covered) & (distance <= pad)
        pos[near] = pos[iy[near], ix[near]]
        nrm[near] = nrm[iy[near], ix[near]]
        count[near] = count[iy[near], ix[near]]
    density = float(np.average(densities, weights=weights)) if densities else 0.0
    bounds = np.stack([tris.reshape(-1, 3).min(0), tris.reshape(-1, 3).max(0)]) if len(tris) else np.zeros((2, 3))
    return count, pos, nrm, density, bounds


def save_texel_map(path, count, pos, nrm, density, bounds):
    os.makedirs(os.path.dirname(path), exist_ok=True)
    np.savez_compressed(path, COUNT=np.minimum(count, 255).astype(np.uint8), POS=pos.astype(np.float16),
                        NRM=nrm.astype(np.float16), PX_PER_CM=np.float32(density), BOUNDS=bounds.astype(np.float32))
