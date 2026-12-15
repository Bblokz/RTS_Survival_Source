"""Bakes texel maps for every camo texture: texelmaps/<texture id>/<mesh>.npz (see meshes.bake_texel_map) plus
texelmaps/<texture id>/islands.png (each mesh's islands in its own colour, white where two meshes overlap) and
texelmaps/<texture id>/info.json (mesh -> slots, texel density, bounds, coverage).

    python bake_texelmaps.py [texture id ...]
"""
import json
import os
import sys
from multiprocessing import Pool

import numpy as np
from PIL import Image

from meshes import ROOT, load_mesh, bake_texel_map, save_texel_map

WORK = json.load(open(os.path.join(ROOT, "work_table.json")))
SOURCES = json.load(open(os.path.join(ROOT, "sources.json")))
# Material -> UV scale its master samples the camo with (MM_Ger_PostApoTank* and M_Puma use UV0 * 2; see uv_resolve.py).
UV_SCALE = json.load(open(os.path.join(ROOT, "material_uv_scale.json")))
PALETTE = np.array([[230, 80, 60], [60, 160, 230], [90, 200, 90], [230, 200, 50], [200, 90, 220], [60, 210, 200],
                    [240, 140, 40], [150, 150, 255], [255, 120, 160], [140, 220, 140], [200, 160, 110], [120, 120, 200]])


def jobs():
    result = {}
    for texture_path, entry in WORK.items():
        texture_id = SOURCES[texture_path]["id"]
        meshes = {}
        for mesh_path, slot, material in entry["slots"]:
            meshes.setdefault(mesh_path, {}).setdefault(UV_SCALE[material.split(".")[0]], set()).add(slot)
        result[texture_id] = (texture_path, {m: {k: sorted(v) for k, v in s.items()} for m, s in meshes.items()})
    return result


def bake(texture_id):
    texture_path, meshes = jobs()[texture_id]
    width, height = SOURCES[texture_path]["w"], SOURCES[texture_path]["h"]
    out_dir = os.path.join(ROOT, "texelmaps", texture_id)
    os.makedirs(out_dir, exist_ok=True)
    islands = np.zeros((height, width, 3), np.float32)
    owners = np.zeros((height, width), np.int16)
    info = {"texture": texture_path, "width": width, "height": height, "meshes": {}}
    for index, (mesh_path, slots) in enumerate(sorted(meshes.items())):
        name = mesh_path.split(".")[-1]
        try:
            mesh = load_mesh(name)
        except Exception as error:
            info["meshes"][name] = {"error": str(error)}
            continue
        count = None
        for uv_scale, scale_slots in sorted(slots.items()):
            c, p, n, d, b = bake_texel_map(mesh, scale_slots, width, height, uv_scale=(uv_scale, uv_scale))
            if count is None:
                count, pos, nrm, density, bounds = c, p, n, d, b
            else:
                fill = (count == 0) & (c > 0)
                pos[fill], nrm[fill] = p[fill], n[fill]
                count = count + c
                density = max(density, d)
        uv_scales = {str(k): v for k, v in slots.items()}
        slots = sorted({x for v in slots.values() for x in v})
        save_texel_map(os.path.join(out_dir, name + ".npz"), count, pos, nrm, density, bounds)
        covered = count > 0
        islands[covered] += PALETTE[index % len(PALETTE)] / 255.0
        owners[covered] += 1
        info["meshes"][name] = {"path": mesh_path, "slots": slots, "uv_scale_slots": uv_scales, "px_per_cm": round(density, 3),
                                "bounds_cm": np.round(bounds, 1).tolist(), "texels": int(covered.sum()),
                                "texels_mapped_more_than_once": int((count > 1).sum()),
                                "colour": PALETTE[index % len(PALETTE)].tolist()}
    islands[owners > 1] = 1.0
    source = np.asarray(Image.open(SOURCES[texture_path]["file"]).convert("RGB")).astype(np.float32) / 255
    if source.shape[:2] != islands.shape[:2]:
        source = np.asarray(Image.fromarray((source * 255).astype(np.uint8)).resize((width, height))) / 255.0
    overlay = np.where(owners[..., None] > 0, source * 0.45 + islands * 0.55, source * 0.25)
    Image.fromarray((np.clip(overlay, 0, 1) * 255).astype(np.uint8)).save(os.path.join(out_dir, "islands.png"))
    json.dump(info, open(os.path.join(out_dir, "info.json"), "w"), indent=1)
    return texture_id


if __name__ == "__main__":
    wanted = sys.argv[1:] or sorted(jobs())
    with Pool(8) as pool:
        for done in pool.imap_unordered(bake, wanted):
            print("baked", done, flush=True)
