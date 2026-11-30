"""Bake the editable mission layout into Unreal vertex order (Y rows, X columns)."""
import json
import sys
from pathlib import Path

import numpy as np
from scipy.ndimage import gaussian_filter, map_coordinates, distance_transform_edt

ROOT = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(ROOT / "MapDesigner"))
from mapdesigner.grid import Raster, Terrain
from mapdesigner.spec import Spec


def build():
    spec = Spec(ROOT / "MapDesigner/maps/ural_shield_wall.layout.json")
    raster = Raster(spec, 150)
    terrain = Terrain(spec, raster, with_classes=False)
    nx, ny = 9, 13
    dx = (spec.xmax - spec.xmin) / (nx * 63)
    dy = (spec.ymax - spec.ymin) / (ny * 63)
    xs = np.linspace(spec.xmin, spec.xmax, nx * 63 + 1)
    ys = np.linspace(spec.ymin, spec.ymax, ny * 63 + 1)
    col, row = np.meshgrid((ys - raster.ymin) / raster.cell - .5,
                           (raster.xmax - xs) / raster.cell - .5, indexing="ij")

    def bake(field):
        return map_coordinates(field.astype(float), (row, col), order=1, mode="nearest")

    ground = terrain.ground.copy()
    rock = np.zeros_like(ground)
    mud = rock.copy()
    gravel = rock.copy()
    for region in spec.regions:
        mask = terrain.region_masks[region.id]
        if region.kind in ("ridge", "mountain", "rock", "rough"):
            rock[mask] = 1
            if region.kind == "ridge":
                ground += np.minimum(distance_transform_edt(mask) * 110, 950)
        elif region.kind in ("water", "marsh"):
            mud[mask] = 1
            if region.kind == "water":
                ground -= np.minimum(distance_transform_edt(mask) * 55, 350)
        elif region.kind in ("pad", "industrial"):
            gravel[mask] = 1
    for path in spec.paths:
        if path.kind in ("rail", "track", "road"):
            gravel[raster.mask_line(path.pts, path.width)] = 1
    out = ROOT / "Saved/UralShieldWall"
    out.mkdir(parents=True, exist_ok=True)
    h = bake(ground)
    np.rint(32768 + h * 1.28).clip(0,65535).astype("<u2").tofile(out / "height.r16")
    remain = np.ones_like(h) * 255
    for name, field in (("GraySand",gravel), ("DarkEarth",mud), ("SlateScree",rock)):
        weight = np.rint(remain * bake(gaussian_filter(field, .9))).clip(0,255)
        weight.astype("u1").tofile(out / (name + ".r8"))
        remain -= weight
    remain.astype("u1").tofile(out / "GrassCastle.r8")
    meta = dict(corner=[spec.xmin,spec.ymin],scale=[dx,dy],components=[nx,ny],
                paths={p.id: np.asarray(p.pts).tolist() for p in spec.paths})
    woods = np.isin(terrain.top,[i for i,r in enumerate(spec.regions) if r.kind=="forest"])
    for path in spec.paths:
        woods &= ~raster.mask_line(path.pts,path.width+1300)
    for base in spec.raw["bases"]:
        woods &= ~raster.mask_disc(base["at"],4500)
    for f in spec.raw["features"]:
        if isinstance(f.get("at"),list):
            woods &= ~raster.mask_disc(f["at"],f.get("build_radius",1400))
    rng = np.random.default_rng(1976)
    points = []
    for r in range(0,raster.rows-7,7):
        for c in range(0,raster.cols-7,7):
            rr,cc = r+rng.integers(7),c+rng.integers(7)
            if woods[rr,cc] and rng.random()<.65:
                points.append([*raster.to_world(rr,cc),int(rng.integers(360)),round(rng.uniform(.70,1.22),2)])
    meta["trees"]=points
    (out / "terrain.json").write_text(json.dumps(meta),encoding="utf8")
    print(h.shape, h.min(), h.max())


if __name__ == "__main__":
    build()
