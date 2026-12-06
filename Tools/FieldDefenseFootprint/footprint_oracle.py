"""Independent check of the field defense footprints against their meshes.

1. Rasterises each preview mesh's above-ground triangles top down (2.5 cm cells, filled PIL polygons) from the dumps of
   dump_preview_meshes.py and measures how much of every 2.05 m grid tile the silhouette covers at each yaw.
2. Reads the RTS_FIELD_DEFENSE_FOOTPRINT TILES / CHECK lines that the -FieldDefenseFootprintValidate map test logged
   and compares the runtime tiles with the oracle. The coarse raster overcounts slightly (PIL also paints each
   polygon's outline, so walls seen edge-on add a pixel line), so every tile where the two disagree is measured again
   by point sampling every FINE_RES cm inside the tile; only that fine coverage decides whether the runtime was wrong.
   Free tiles the covered tiles fully enclose (a sunken pit centre) belong to the footprint as well.
3. Draws a review sheet: per defense and yaw the runtime tiles (green), the mesh silhouette (sand), and in red any
   tile that disagrees with the oracle.

Usage: python footprint_oracle.py <dump dir> <game log> <out dir>
"""
import json
import math
import re
import sys

import numpy as np
from PIL import Image, ImageDraw

RES = 2.5  # cm per oracle raster cell; filled without an outline, so it measures close to the true area
THRESHOLD = 0.025  # DeveloperSettings FieldDefense::MinFootprintTileCoverage
FINE_RES = 0.5  # cm between the points that re-measure a disputed tile
FINE_LOW, FINE_HIGH = 0.005, 0.06  # coarse coverage range that is always measured again finely
BAND = 0.002  # fine coverage this close to the threshold may round either way at the runtime's 5 cm cells
VISIBLE_MIN_Z = 0.0  # DeveloperSettings FieldDefense::FootprintVisibleMinZ


def load_triangles(path):
    sections = []
    with open(path) as dump:
        lines = dump.read().split("\n")
    i = 0
    while i < len(lines):
        if lines[i].startswith("S "):
            vertices = np.array([[float(c) for c in v.split(",")] for v in lines[i + 1].split()])
            indices = np.array([int(t) for t in lines[i + 2].split()]).reshape(-1, 3)
            sections.append(vertices[indices])
            i += 3
        else:
            i += 1
    return np.concatenate(sections)


def silhouette(triangles):
    visible = triangles[triangles[:, :, 2].max(1) >= VISIBLE_MIN_Z]
    xy = triangles.reshape(-1, 3)[:, :2]
    lo = xy.min(0) - 10
    hi = xy.max(0) + 10
    width = int(math.ceil((hi[0] - lo[0]) / RES)) + 2
    height = int(math.ceil((hi[1] - lo[1]) / RES)) + 2
    image = Image.new("1", (width, height), 0)
    draw = ImageDraw.Draw(image)
    for tri in visible:
        draw.polygon([((p[0] - lo[0]) / RES, (p[1] - lo[1]) / RES) for p in tri], fill=1)
    return np.array(image, dtype=bool), lo


def world_points(mask, lo, yaw):
    ys, xs = np.nonzero(mask)
    px = lo[0] + (xs + 0.5) * RES
    py = lo[1] + (ys + 0.5) * RES
    a = math.radians(yaw)
    return px * math.cos(a) - py * math.sin(a), px * math.sin(a) + py * math.cos(a)


def tile_coverage(mask, lo, yaw, step):
    wx, wy = world_points(mask, lo, yaw)
    ix = np.round(wx / step).astype(int)
    iy = np.round(wy / step).astype(int)
    keys, counts = np.unique(np.stack([ix, iy], 1), axis=0, return_counts=True)
    tile_cells = (step / RES) ** 2
    return {(int(k[0]), int(k[1])): c / tile_cells for k, c in zip(keys, counts)}


def fine_coverage(triangles, yaw, step, tile):
    """Share of the tile covered by the above-ground triangles, by point-in-triangle tests every FINE_RES cm."""
    visible = triangles[triangles[:, :, 2].max(1) >= VISIBLE_MIN_Z][:, :, :2]
    offsets = np.arange(-step / 2 + FINE_RES / 2, step / 2, FINE_RES)
    gx, gy = np.meshgrid(offsets + tile[0] * step, offsets + tile[1] * step)
    a = -math.radians(yaw)
    lx = (gx * math.cos(a) - gy * math.sin(a)).ravel()
    ly = (gx * math.sin(a) + gy * math.cos(a)).ravel()
    inside = np.zeros(lx.size, bool)
    lo = visible.min(1)
    hi = visible.max(1)
    near = (hi[:, 0] >= lx.min()) & (lo[:, 0] <= lx.max()) & (hi[:, 1] >= ly.min()) & (lo[:, 1] <= ly.max())
    for tri in visible[near]:
        candidates = ((lx >= tri[:, 0].min()) & (lx <= tri[:, 0].max()) & (ly >= tri[:, 1].min())
                      & (ly <= tri[:, 1].max()) & ~inside)
        if not candidates.any():
            continue
        px, py = lx[candidates], ly[candidates]
        edges = [(tri[(k + 1) % 3][0] - tri[k][0]) * (py - tri[k][1]) - (tri[(k + 1) % 3][1] - tri[k][1]) * (px - tri[k][0])
                 for k in range(3)]
        hit = ((edges[0] >= 0) & (edges[1] >= 0) & (edges[2] >= 0)) | ((edges[0] <= 0) & (edges[1] <= 0) & (edges[2] <= 0))
        inside[np.nonzero(candidates)[0][hit]] = True
    return float(inside.mean())


def add_enclosed(tiles):
    """Same rule as FPreviewToGridHelpers::AddEnclosedTiles: free tiles with no 4-connected way out become footprint."""
    if len(tiles) < 4:
        return set(tiles)
    xs = [t[0] for t in tiles]
    ys = [t[1] for t in tiles]
    x0, x1, y0, y1 = min(xs) - 1, max(xs) + 1, min(ys) - 1, max(ys) + 1
    outside = {(x0, y0)}
    frontier = [(x0, y0)]
    while frontier:
        x, y = frontier.pop()
        for nx, ny in ((x + 1, y), (x - 1, y), (x, y + 1), (x, y - 1)):
            if x0 <= nx <= x1 and y0 <= ny <= y1 and (nx, ny) not in tiles and (nx, ny) not in outside:
                outside.add((nx, ny))
                frontier.append((nx, ny))
    return {(x, y) for x in range(x0, x1 + 1) for y in range(y0, y1 + 1) if (x, y) not in outside}


def parse_log(path):
    tiles = {}
    checks = []
    tile_re = re.compile(r"RTS_FIELD_DEFENSE_FOOTPRINT TILES bxp=(\S+) mesh=(\S+) yaw=([-\d.]+) mesh_yaw=\S+ "
                         r"step=([\d.]+) count=(\d+) tiles=(\S*)")
    with open(path, encoding="utf-8", errors="replace") as log:
        for line in log:
            match = tile_re.search(line)
            if match:
                bxp, mesh, yaw, step, _count, tile_text = match.groups()
                cells = set()
                for part in filter(None, tile_text.split(",")):
                    x, y = part.split(":")
                    cells.add((int(x), int(y)))
                tiles[(bxp, float(yaw))] = (mesh, float(step), cells)
            elif "RTS_FIELD_DEFENSE_FOOTPRINT CHECK" in line or "RTS_FIELD_DEFENSE_FOOTPRINT RESULT" in line \
                    or "RTS_FIELD_DEFENSE_FOOTPRINT MESH_COLLISION" in line:
                checks.append(line.strip().split("RTS_FIELD_DEFENSE_FOOTPRINT ", 1)[1])
    return tiles, checks


def draw_case(mask, lo, yaw, step, runtime, coverage, title, size_px=360, span_cm=2400.0):
    scale = size_px / span_cm
    image = Image.new("RGB", (size_px, size_px), (34, 36, 38))
    draw = ImageDraw.Draw(image, "RGBA")
    half = size_px / 2

    def to_px(x, y):
        return half + x * scale, half - y * scale

    reach = int(span_cm / step / 2) + 1
    for ix in range(-reach, reach + 1):
        for iy in range(-reach, reach + 1):
            x0, y0 = to_px(ix * step - step / 2 + 2.5, iy * step + step / 2 - 2.5)
            x1, y1 = to_px(ix * step + step / 2 - 2.5, iy * step - step / 2 + 2.5)
            fill = (70, 150, 70, 255) if (ix, iy) in runtime else (62, 64, 66, 255)
            draw.rectangle([x0, y0, x1, y1], fill=fill)
    wx, wy = world_points(mask, lo, yaw)
    sel = slice(None, None, 9)  # every ninth silhouette cell is enough to draw the outline
    for x, y in zip(wx[sel], wy[sel]):
        draw.point(to_px(x, y), fill=(236, 214, 150, 160))
    for tile in runtime ^ add_enclosed({t for t, c in coverage.items() if c >= THRESHOLD}):
        x0, y0 = to_px(tile[0] * step - step / 2, tile[1] * step + step / 2)
        x1, y1 = to_px(tile[0] * step + step / 2, tile[1] * step - step / 2)
        draw.rectangle([x0, y0, x1, y1], outline=(230, 60, 60, 255), width=2)
    draw.text((5, 4), title, fill=(255, 255, 255, 255))
    return image


def main(dump_dir, log_path, out_dir):
    type_to_mesh = json.load(open(dump_dir + "/map.json"))
    runtime_tiles, checks = parse_log(log_path)
    masks = {}
    rows = []
    report = []
    hard_failures = 0
    for (bxp, yaw), (mesh, step, runtime) in sorted(runtime_tiles.items()):
        if mesh not in masks:
            triangles = load_triangles(dump_dir + "/dump_" + mesh + ".txt")
            masks[mesh] = (*silhouette(triangles), triangles)
        mask, lo, triangles = masks[mesh]
        coverage = tile_coverage(mask, lo, yaw, step)
        # Tiles the coarse raster puts anywhere near the threshold, and tiles the runtime disagrees on, are measured
        # again finely; that measurement replaces the coarse one, also for the oracle set and the sheet. This does not
        # depend on the runtime's answer, so a borderline tile cannot pass just because the runtime picked it.
        near = {t for t, c in coverage.items() if FINE_LOW <= c <= FINE_HIGH}
        for tile in near | (runtime ^ {t for t, c in coverage.items() if c >= THRESHOLD}):
            coverage[tile] = fine_coverage(triangles, yaw, step, tile)
        covered = {t for t, c in coverage.items() if c >= THRESHOLD}
        enclosed = add_enclosed(covered) - covered
        oracle = covered | enclosed
        differing = runtime ^ oracle
        hard = {t for t in differing if t in enclosed or abs(coverage.get(t, 0.0) - THRESHOLD) > BAND}
        hard_failures += len(hard)
        status = "EXACT" if not differing else ("NEAR" if not hard else "FAIL")
        report.append(f"{bxp:30s} yaw {yaw:5.0f}  runtime {len(runtime):3d}  oracle {len(oracle):3d}  {status}"
                      + (f"  enclosed={sorted(enclosed)}" if enclosed else "")
                      + (f"  differing={sorted(differing)} coverages="
                         f"{[round(float(coverage.get(t, 0.0)), 4) for t in sorted(differing)]}" if differing else ""))
        rows.append((bxp, yaw, draw_case(mask, lo, yaw, step, runtime, coverage,
                                         f"{bxp[8:]}  yaw {yaw:.0f}  {len(runtime)} tiles  {status}")))
    summary = f"cases={len(runtime_tiles)} hard_tile_mismatches={hard_failures}"
    with open(out_dir + "/footprint_report.txt", "w") as out:
        out.write("\n".join(report + ["", "Runtime checks:"] + checks + ["", summary]) + "\n")
    print("\n".join(report))
    print(summary)
    # One sheet per defense type row: its yaws side by side.
    by_type = {}
    for bxp, yaw, image in rows:
        by_type.setdefault(bxp, []).append(image)
    columns = max(len(v) for v in by_type.values())
    cell = rows[0][2].width
    sheet = Image.new("RGB", (cell * columns, cell * len(by_type)), (0, 0, 0))
    for r, bxp in enumerate(sorted(by_type)):
        for c, image in enumerate(by_type[bxp]):
            sheet.paste(image, (c * cell, r * cell))
    sheet.save(out_dir + "/footprint_sheet.png")
    return 0 if hard_failures == 0 else 1


if __name__ == "__main__":
    sys.exit(main(sys.argv[1], sys.argv[2], sys.argv[3]))
