"""15 cm sFH 18 veterancy camo, "Eisernes Kreuz" (the Flak 88 F2 design), for both painted parts of SK_Ger_SFH18Anim
(BP_TW_Sfh18 and BP_TW_Lefh18 share the mesh): SFH18_Gun (slot 0) and SFH18_Trail (slot 2). Wheels stay as they are.

What this mesh taught (read before changing a placement):
  * The normals in tris.npz / maps.npz point INTO the mesh (an inverted winding from the export): the visible top of
    the trail spades has normal z -0.94, the outer cradle plates face the centre. This script flips Canvas.nrm after
    loading so stamp() facing tests and finish()'s underside shading work as intended (finish() would otherwise darken
    every upward face and lighten undersides).
  * Both halves of the gun are UV-mirrored: about a third of the Gun's area and 43 % of the Trail's sits on texels that
    a surface at -Y and its twin at +Y both sample. maps.npz "spread" folds |y|, so Z_Debug does not stripe these. Every
    mark is therefore painted in mirrored space (|y|) and shows on both sides; the iron cross medal and the barrel rings
    are mirror-symmetric, so that is exactly what we want.
  * twcamo's sample_mesh() puts 24 samples per triangle edge, which leaves most texels of the long barrel and trail
    triangles unsampled. Masks here come from an exact UV raster of every triangle (coverage()), so a mark texel is
    dropped if ANY surface outside its spot samples it. The toolkit's leak_report() lines are printed as well.
  * Rangkeile: Canvas.voronoi() scatters its sites over each part's own bounding box, so the two parts would get
    unrelated plates. rangkeile() here is the toolkit's copy with the sites spread over the union of both parts, so
    the plates, splinters and bars run on from the cradle onto the trails. Same seed 40 and scale on both.

Marks:
  * No shield on this gun. Iron cross medals:
      - Trail: one on each trail spade, the flat sloped plate at the very end of each trail (x -4.28 to -4.0, 0.65 m
        wide, normal (0.27, 0, 0.96)). It is the biggest clean plate that faces the RTS camera; the trail tops are only
        0.2 m wide. Medal 0.28 m, centred between the spade's two ribs (|y| 0.37 and 0.71), cross arms along the trail.
      - Gun: one on each outer cradle side plate (bone 11, so it elevates with the barrel), x -0.49 to -0.13,
        z 1.27 to 1.68, |y| 0.26 to 0.27. Medal 0.32 m. Reads in the side view; from the steep RTS camera only the
        plate's upper part shows under the recuperator. On the -Y side the elevating handwheel (wheel material) passes
        in front of its lower half.
  * Barrel: gunmetal DARK * 0.7 from x 0.15 (where it leaves the cradle block) to the muzzle (x 3.74), radius 0.155 m
    round the axis y 0, z 1.434 (the cradle collar at x 1.0-1.2 is wider and keeps the camo).
  * Two gold kill rings, 3.5 cm, on the front barrel section at RING_XS, found by ring_scan(): every texel of the band
    is sampled only by the barrel within 1 cm of the band.

Run from Source/Tools/TeamWeaponCamo: python make_SFH18_vet.py  (add "scan" to print the ring scan)
"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage
from scipy.spatial import cKDTree

import twcamo as tw
from twcamo import BLACK, CHIP, DARK, GOLD, RED, smoothstep

GUN, TRAIL = "SFH18_Gun", "SFH18_Trail"
NAME = "EisernesKreuz"
SEED = 40
SCALE = 0.9
BARREL_Z = 1.434
BARREL_RADIUS = 0.155
BARREL_START_X = 0.15
RING_XS = [2.93, 3.07]
RING_WIDTH = 0.035
# Medals, in mirrored space (+Y side); each also shows mirrored on the -Y side. Normals point out of the surface.
CRADLE_MEDAL = dict(centre=(-0.31, 0.264, 1.475), normal=(0.0, 1.0, 0.0), up=(0.0, 0.0, 1.0), size=0.32,
                    max_offset=0.02, min_facing=0.9)
SPADE_MEDAL = dict(centre=(-4.14, 0.54, 1.259), normal=(0.266, 0.0, 0.964), up=(0.964, 0.0, -0.266), size=0.28,
                   max_offset=0.025, min_facing=0.9)
MASK_GROW = 2  # texels: keep mark texels this far from any texel another surface samples (filtering, mips)


# --- canvases ---------------------------------------------------------------------------------------------------
def load_canvas(part):
    canvas = tw.Canvas(part)
    canvas.nrm = -canvas.nrm  # baked normals point inwards on this mesh (see docstring)
    side = np.where(canvas.pos[:, 1] < 0, -1.0, 1.0)[:, None]
    flip = np.ones((canvas.count, 3))
    flip[:, 1:2] = side
    canvas.mpos = canvas.pos * flip
    canvas.mnrm = canvas.nrm * flip
    return canvas


def coverage(part, canvas):
    """Exact UV raster of every triangle: canvas texel index, 3D point and area (m2) per covered texel."""
    tris = np.load(os.path.join(tw.folder(part), "tris.npz"))
    ids, points, areas = [], [], []
    for p, uv in zip(tris["positions"], tris["uvs"]):
        ys, xs, weights = tw._raster(uv * tw.N)
        if ys is None:
            continue
        ids.append(canvas.texel_index[ys, xs])
        points.append(weights @ p)
        area = np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) * 0.5
        areas.append(np.full(len(ys), area / len(ys)))
    ids, points, areas = np.concatenate(ids), np.concatenate(points), np.concatenate(areas)
    keep = ids >= 0
    return ids[keep], points[keep], areas[keep]


def seen_outside(canvas, cov, intended, grow=MASK_GROW):
    ids, points, _ = cov
    seen = np.zeros((tw.N, tw.N), bool)
    outside = ids[~intended(points)]
    seen[canvas.ys[outside], canvas.xs[outside]] = True
    if grow:
        seen = ndimage.binary_dilation(seen, iterations=grow)
    return seen[canvas.ys, canvas.xs]


def exact_leak(name, mask, cov, intended):
    ids, points, areas = cov
    on = mask[ids]
    shown = areas[on].sum()
    lost = areas[on][~intended(points[on])].sum() if on.any() else 0.0
    line = f"exact {name}: shows on {shown:.3f} m2, {lost:.4f} m2 outside its spot"
    print(line)
    return line


# --- pattern (twcamo's rangkeile with one site field for both parts) ------------------------------------------------
def voronoi(canvas, bounds, cell, seed, stretch=(1.0, 1.0, 1.0)):
    rng = np.random.default_rng(seed)
    low, high = bounds[0] - cell, bounds[1] + cell
    count = int(np.prod((high - low) / cell)) + 8
    sites = low + rng.random((count, 3)) * (high - low)
    scale = np.array(stretch)
    distances, labels = cKDTree(sites / scale).query(canvas.pos / scale, k=2)
    return labels[:, 0], distances[:, 1] - distances[:, 0]


def choose(labels, probabilities, seed, count):
    rng = np.random.default_rng(seed)
    return rng.choice(len(probabilities), size=count, p=probabilities)[labels]


def rangkeile(canvas, bounds, seed=SEED, scale=SCALE, bar_share=0.4, bar_direction=(1.0, 0.35, 1.0), bar_period=0.8,
              bar_half_width=0.12, splinter_share=0.24):
    layer = np.empty((canvas.count, 3), np.float32)
    layer[:] = DARK
    # label counts come from the shared site field, so both parts draw the same plate choices
    splinters, _ = voronoi(canvas, bounds, 0.28 * scale, seed + 3, stretch=(1.6, 1.0, 1.0))
    splinter_sites = site_count(bounds, 0.28 * scale)
    layer[choose(splinters, [1 - splinter_share, splinter_share], seed + 4, splinter_sites) == 1] = BLACK
    plates, plate_edge = voronoi(canvas, bounds, 0.85 * scale, seed + 1)
    barred = choose(plates, [1 - bar_share, bar_share], seed + 2, site_count(bounds, 0.85 * scale)) == 1
    bars = canvas.stripes(bar_direction, bar_period * scale, bar_half_width * scale) * barred
    bars = smoothstep(0.35, 0.65, bars * 0.8 + canvas.noise(0.12 * scale, seed + 5, 2) * 0.4 - 0.1)
    layer = layer * (1 - bars[:, None]) + RED * bars[:, None]
    line = smoothstep(0.035 * scale, 0.014 * scale, plate_edge)
    lines = line * smoothstep(0.52, 0.68, canvas.noise(0.4 * scale, seed + 6))
    return layer * (1 - 0.7 * lines[:, None]) + CHIP * 0.7 * lines[:, None]


def site_count(bounds, cell):
    low, high = bounds[0] - cell, bounds[1] + cell
    return int(np.prod((high - low) / cell)) + 8


# --- marks ----------------------------------------------------------------------------------------------------------
def stamp_mirrored(canvas, layer, image, centre, normal, up, size, max_offset, min_facing, mask):
    """twcamo's Canvas.stamp on mirrored positions (|y|), so twin texels on both sides get the same medal."""
    normal = np.asarray(normal, np.float64) / np.linalg.norm(normal)
    up = np.asarray(up, np.float64)
    up = up - normal * (up @ normal)
    up /= np.linalg.norm(up)
    right = np.cross(up, normal)
    rel = canvas.mpos - np.asarray(centre)
    u = rel @ right / size + 0.5
    v = 0.5 - rel @ up / size
    hit = (u >= 0) & (u < 1) & (v >= 0) & (v < 1) & (np.abs(rel @ normal) < max_offset) & \
          (canvas.mnrm @ normal > min_facing) & mask
    pixels = np.asarray(image.convert("RGBA")).astype(np.float32) / 255.0
    h, w = pixels.shape[:2]
    sample = pixels[np.clip((v[hit] * h).astype(int), 0, h - 1), np.clip((u[hit] * w).astype(int), 0, w - 1)]
    alpha = sample[:, 3:4]
    layer[hit] = layer[hit] * (1 - alpha) + sample[:, :3] * alpha
    changed = np.zeros(canvas.count, bool)
    changed[np.flatnonzero(hit)[alpha[:, 0] > 0.02]] = True
    return changed


def medal_spot(spec, margin=0.06):
    """Points (either side) within the medal's square plus a margin, on its plane."""
    centre, normal = np.asarray(spec["centre"]), np.asarray(spec["normal"], np.float64)
    normal = normal / np.linalg.norm(normal)
    half = spec["size"] / 2 + margin

    def intended(points):
        mirrored = points * np.array([1.0, 0.0, 1.0]) + np.abs(points[:, 1:2]) * np.array([0.0, 1.0, 0.0])
        rel = mirrored - centre
        in_plane = rel - np.outer(rel @ normal, normal)
        return (np.abs(rel @ normal) < spec["max_offset"] + 0.02) & (np.abs(in_plane).max(1) < half)
    return intended


def on_barrel(points):
    return (points[:, 0] > BARREL_START_X) & (np.hypot(points[:, 1], points[:, 2] - BARREL_Z) < BARREL_RADIUS)


def ring_band(at):
    def intended(points):
        return on_barrel(points) & (np.abs(points[:, 0] - at) < RING_WIDTH / 2 + 0.01)
    return intended


def ring_scan(canvas, cov):
    """Per candidate ring x: share of the band's texels that only the barrel within 1 cm of the band samples."""
    ids, points, _ = cov
    barrel = on_barrel(points)
    foreign = np.zeros(canvas.count, bool)
    foreign[ids[~barrel]] = True
    x_low = np.full(canvas.count, np.inf)
    x_high = np.full(canvas.count, -np.inf)
    np.minimum.at(x_low, ids[barrel], points[barrel, 0])
    np.maximum.at(x_high, ids[barrel], points[barrel, 0])
    in_barrel = on_barrel(canvas.mpos)
    results = []
    for at in np.arange(1.3, 3.70, 0.01):
        band = in_barrel & (np.abs(canvas.mpos[:, 0] - at) < RING_WIDTH / 2)
        clean = band & ~foreign & (x_low >= at - RING_WIDTH / 2 - 0.01) & (x_high <= at + RING_WIDTH / 2 + 0.01)
        results.append((round(float(at), 2), int(band.sum()), float(clean.sum() / max(band.sum(), 1))))
    return results


def paint_gun(canvas, cov, bounds):
    layer = rangkeile(canvas, bounds)
    marks = {}
    barrel_clean = ~seen_outside(canvas, cov, on_barrel, grow=0)
    barrel = on_barrel(canvas.mpos) & barrel_clean
    layer[barrel] = DARK * 0.7
    rings = np.zeros(canvas.count, bool)
    ring_spots = []
    for at in RING_XS:
        clean = ~seen_outside(canvas, cov, ring_band(at))
        rings |= canvas.ring(layer, GOLD, (0.0, 0.0, BARREL_Z), (1, 0, 0), BARREL_RADIUS, at, RING_WIDTH,
                             mask=clean & on_barrel(canvas.mpos))
        ring_spots.append(ring_band(at))
    marks["barrel rings"] = (rings, lambda p: ring_spots[0](p) | ring_spots[1](p))
    spot = medal_spot(CRADLE_MEDAL)
    medal = stamp_mirrored(canvas, layer, tw.iron_cross_medal(), mask=~seen_outside(canvas, cov, spot),
                           **CRADLE_MEDAL)
    full = stamp_mirrored(canvas, layer.copy(), tw.iron_cross_medal(), mask=np.ones(canvas.count, bool),
                          **CRADLE_MEDAL)
    print(f"cradle medal: {medal.sum()} texels kept of {full.sum()} ({medal.sum() / max(full.sum(), 1):.1%})")
    marks["cradle medals"] = (medal, spot)
    return layer, marks


def paint_trail(canvas, cov, bounds):
    layer = rangkeile(canvas, bounds)
    spot = medal_spot(SPADE_MEDAL)
    medal = stamp_mirrored(canvas, layer, tw.iron_cross_medal(), mask=~seen_outside(canvas, cov, spot), **SPADE_MEDAL)
    full = stamp_mirrored(canvas, layer.copy(), tw.iron_cross_medal(), mask=np.ones(canvas.count, bool),
                          **SPADE_MEDAL)
    print(f"spade medal: {medal.sum()} texels kept of {full.sum()} ({medal.sum() / max(full.sum(), 1):.1%})")
    return layer, {"spade medals": (medal, spot)}


def report(canvas, cov, marks):
    lines = []
    for name, (mask, intended) in marks.items():
        canvas.leak_report({name: (mask, intended)})
        lines.append(exact_leak(name, mask, cov, intended))
    return lines


def main():
    gun, trail = load_canvas(GUN), load_canvas(TRAIL)
    bounds = (np.minimum(gun.pos.min(0), trail.pos.min(0)), np.maximum(gun.pos.max(0), trail.pos.max(0)))
    gun_cov, trail_cov = coverage(GUN, gun), coverage(TRAIL, trail)
    if "scan" in sys.argv:
        for at, count, share in ring_scan(gun, gun_cov):
            print(f"ring x {at:.2f}: {count} texels, {share:.1%} clean")
        return
    gun_layer, gun_marks = paint_gun(gun, gun_cov, bounds)
    trail_layer, trail_marks = paint_trail(trail, trail_cov, bounds)
    report(gun, gun_cov, gun_marks)
    report(trail, trail_cov, trail_marks)
    gun_png = gun.finish(gun_layer, NAME)
    trail_png = trail.finish(trail_layer, NAME)
    textures = [tw.load_texture(gun_png), tw.load_texture(trail_png)]
    renderer = tw.Renderer([GUN, TRAIL])
    out = os.path.join(tw.folder(GUN), "out")
    renderer.render(textures).save(os.path.join(out, "preview_rts.png"))
    renderer.render(textures, yaw_deg=90, pitch_deg=-20).save(os.path.join(out, "preview_side.png"))
    renderer.render(textures, team=(0.02, 0.1, 0.8)).save(os.path.join(out, "preview_rts_blue.png"))
    print("written", gun_png, trail_png)


if __name__ == "__main__":
    main()
