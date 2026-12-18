"""Rasterises the Flak 88 team weapon's triangles into its 2048 camo atlas (the Brummbar hull texture it borrows).

MM_Ger_PostApoTank_NoBlend is an atlas material: TankDiffuse covers the mesh's top-left UV quadrant ("Get Tank UVs
top left"); the other quadrants sample the fuel and antenna textures. So only triangles in that quadrant are baked,
at texture UV = mesh UV x 2 (found with hue-coded U/V calibration textures pictured in game).

Per texel: the part (bone) that uses it, object-space position (m) and normal, and how many triangles share it (the
gun's UV islands overlap a lot). Writes flak88_maps.npz and parts_overlay.png next to the mesh dump.
Usage: python bake_flak88_maps.py <flak88_parts.npz> <atlas png> <out folder>
"""
import os
import sys

import numpy as np
from PIL import Image

N = 2048
PART_COLOURS = np.array([[60, 60, 60], [230, 80, 40], [60, 200, 90], [250, 230, 40], [60, 120, 250], [200, 60, 220],
                         [120, 120, 120]], np.uint8)


def main(parts_path, atlas_path, out_dir):
    dump = np.load(parts_path)
    positions, uvs, normals = dump["positions"], dump["uvs"], dump["normals"]
    bones, materials = dump["bones"], dump["materials"]
    # Parts: 0 base (unweighted cruciform), 1 pedestal+shield, 2 cradle, 3 barrel, 4 outrigger legs.
    part_of_bone = {-1: 0, 0: 1, 1: 2, 2: 3, 3: 4, 4: 4}
    part = np.zeros((N, N), np.int8) - 1
    pos = np.zeros((N, N, 3), np.float32)
    nrm = np.zeros((N, N, 3), np.float32)
    count = np.zeros((N, N), np.int16)
    best_area = np.zeros((N, N), np.float32)
    # Per texel the range of x, |y| and z over every triangle that uses it: small when the sharing triangles are the
    # same spot or its left/right mirror twin, so position-driven marks stay consistent there.
    low = np.full((N, N, 3), np.inf, np.float32)
    high = np.full((N, N, 3), -np.inf, np.float32)
    unreal_v = 1 - uvs[..., 1]
    in_tank_quadrant = (uvs[..., 0].mean(1) < 0.5) & (unreal_v.mean(1) < 0.5)
    print(f"triangles in the tank quadrant: {(in_tank_quadrant & (materials == 0)).sum()} of {(materials == 0).sum()}")
    for index in np.flatnonzero((materials == 0) & in_tank_quadrant):
        uv = np.stack([uvs[index, :, 0] * 2, unreal_v[index] * 2], 1) * N
        p = positions[index]
        area3d = np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) * 0.5
        x0, y0 = np.floor(uv.min(0)).astype(int)
        x1, y1 = np.ceil(uv.max(0)).astype(int)
        x0, y0, x1, y1 = max(x0, 0), max(y0, 0), min(x1, N - 1), min(y1, N - 1)
        if x1 < x0 or y1 < y0:
            continue
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        px, py = xs + 0.5, ys + 0.5
        (ax, ay), (bx, by), (cx, cy) = uv
        denominator = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy)
        if abs(denominator) < 1e-9:
            continue
        w0 = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / denominator
        w1 = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / denominator
        w2 = 1 - w0 - w1
        # A half-texel margin so thin islands still get texels; seams are dilated later.
        margin = -0.5 / max(np.sqrt(abs(denominator)), 1.0)
        inside = (w0 >= margin) & (w1 >= margin) & (w2 >= margin)
        if not inside.any():
            continue
        yy, xx = ys[inside], xs[inside]
        count[yy, xx] += 1
        weights_all = np.stack([w0[inside], w1[inside], w2[inside]], 1)
        mirrored = weights_all @ p
        mirrored[:, 1] = np.abs(mirrored[:, 1])
        low[yy, xx] = np.minimum(low[yy, xx], mirrored)
        high[yy, xx] = np.maximum(high[yy, xx], mirrored)
        # Where islands overlap, the biggest surface decides what the texel is painted as.
        take = area3d > best_area[yy, xx]
        yy, xx = yy[take], xx[take]
        weights = np.stack([w0[inside][take], w1[inside][take], w2[inside][take]], 1)
        pos[yy, xx] = weights @ p
        nrm[yy, xx] = normals[index]
        part[yy, xx] = part_of_bone.get(int(bones[index]), 0)
        best_area[yy, xx] = area3d
    spread = np.where(count[..., None] > 0, high - low, 0).max(2).astype(np.float32)
    np.savez_compressed(os.path.join(out_dir, "flak88_maps.npz"), part=part, pos=pos, nrm=nrm, count=count,
                        spread=spread)
    atlas = np.asarray(Image.open(atlas_path).convert("RGB")).astype(np.float32)
    colour = PART_COLOURS[np.where(part >= 0, part, 6)]
    overlay = np.where((part >= 0)[..., None], atlas * 0.35 + colour * 0.65, atlas * 0.5)
    overlay[count > 1] = overlay[count > 1] * 0.6 + np.array([255, 255, 255]) * 0.4
    Image.fromarray(overlay.astype(np.uint8)).resize((1024, 1024)).save(os.path.join(out_dir, "parts_overlay.png"))
    for value, name in enumerate(["base", "pedestal_shield", "cradle", "barrel", "legs"]):
        texels = part == value
        print(f"{name}: texels={texels.sum()} shared={(texels & (count > 1)).sum()} "
              f"conflicting={(texels & (spread > 0.06)).sum()}")
    print(f"used={(part >= 0).mean():.3f} shared={(count > 1).mean():.3f}")


if __name__ == "__main__":
    main(*sys.argv[1:4])
