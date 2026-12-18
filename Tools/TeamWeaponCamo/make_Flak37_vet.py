"""Flak 37 (3.7 cm) "Eisernes Kreuz" veterancy camo: the Flak 88's F2 design on the small gun.

Parts: Flak37_Carriage (slot 1, Brummbaer atlas at UV x 2) and Flak37_Gun (slot 2). The 8 cm wheeled mortar uses the
same carriage mesh with identical UVs, so the carriage texture is copied to Mortar80_Carriage/out as well.

Design, all checked against where texels really show (UV islands overlap heavily):
  * Rangkeile base, seed 40, scale 0.7 on both parts (small gun, so a smaller pattern than the Flak 88's 1.0).
  * Carriage: one Iron Cross medal (0.44 m) on the near (-Y) wheel guard top, the first thing the RTS camera (yaw 70)
    sees, on the rear half of the arc (x -0.20): the 7 triangles there are the only ones sampling its texels. From
    x 0 forward the outer 15 cm of that guard share texels with the carriage, and about 75 % of the +Y guard top is
    shared with the carriage centre and trails, so a cross there could never show whole.
  * Gun: one medal on the left (-Y) half of the upper shield front, upright and square to the plate, for views from
    the front and the side; the barrel hole and the right half have shared spots.
  * Gunmetal barrel (DARK * 0.7) from the shield front to the muzzle, with two narrow gold rings at the stretches of
    the barrel tube no other surface samples (found by the scan in pick_ring_positions()).
Every mark is masked with the texels some other surface samples, so marks show nowhere else.

The part data's normals point INTO the mesh (Unreal winding; the lead confirmed it: the outer fender shell has normal
-Z, the signed volume is negative). outward_canvas() and exact_samples() flip them when the part's signed volume says
they point inward (so a later re-bake with outward normals still works), so stamps, spot tests and finish()'s underside
shading all use outward normals.

Leak checks rasterise every triangle into its texels (plus a barycentric grid for sub-texel triangles), because the
toolkit's 24-step grid misses most texels of the big, sparsely tessellated shield and barrel triangles.

Usage: python make_Flak37_vet.py   (from Source/Tools/TeamWeaponCamo)
"""
import os
import shutil

import numpy as np

import twcamo
from twcamo import DARK, GOLD, Canvas, Renderer, iron_cross_medal, load_texture

NAME = "EisernesKreuz"
SEED = 40
SCALE = 0.7

# Carriage: medal on the -Y wheel guard top (guard arc spans x -0.43..0.67, y -1.21..-0.65, top z 0.91), on the rear
# half of the arc: from x 0 forward the outer 15 cm of the guard share texels with the carriage.
GUARD_SPOT = (-0.20, -0.93)  # (x, y); height and normal are taken from the guard surface
GUARD_MEDAL_SIZE = 0.44
# Gun: medal on the -Y half of the upper shield front (plate normal (0.89, 0, 0.45), y -0.71..-0.09, z 1.39..2.14),
# clear of the shared spots round the barrel hole and the sight cut-outs.
SHIELD_NORMAL = np.array([0.893, 0.0, 0.45])
SHIELD_SPOT = (-0.43, 1.80)  # (y, z); x is taken from the plate
SHIELD_MEDAL_SIZE = 0.42

BARREL_START_X = 1.0  # just in front of the shield / mantlet plates
BARREL_RADIUS = 0.095
RING_WIDTH = 0.035
RING_CLEAR = 0.06  # a ring texel may show on the barrel within this distance of its ring, nowhere else


def normal_sign(part):
    """-1 when the part's stored triangle normals point into the mesh (negative signed volume), else +1."""
    tris = np.load(os.path.join(twcamo.folder(part), "tris.npz"))
    p, n = tris["positions"], tris["normals"]
    area = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1) * 0.5
    centre = p.reshape(-1, 3).mean(0)
    outwardness = np.sum(area * np.einsum("ij,ij->i", p.mean(1) - centre, n))
    sign = 1 if outwardness > 0 else -1
    print(f"{part}: stored normals point {'outward' if sign > 0 else 'inward, flipped'}")
    return sign


def outward_canvas(part):
    canvas = Canvas(part)
    canvas.normal_sign = normal_sign(part)
    canvas.nrm = canvas.nrm * canvas.normal_sign
    return canvas


# --- exact sampling -------------------------------------------------------------------------------------------------
def exact_samples(canvas, grid_density=24):
    """Every texel each triangle covers (texel centre -> 3D point), plus a barycentric grid so triangles smaller than a
    texel count too. Returns points, normals, texel ids (-1 none) and the surface area each sample stands for (m2)."""
    tris = np.load(os.path.join(canvas.folder, "tris.npz"))
    grid = np.linspace(0, 1, grid_density)
    grid_weights = np.array([(a, b, 1 - a - b) for a in grid for b in grid if a + b <= 1])
    points, normals, ids, areas = [], [], [], []
    for p, uv, n in zip(tris["positions"], tris["uvs"], tris["normals"]):
        area = np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) * 0.5
        ys, xs, weights = twcamo._raster(uv * twcamo.N)
        if ys is not None:
            weights = np.clip(weights, 0, None)
            weights /= weights.sum(1, keepdims=True)
            points.append(weights @ p)
            ids.append(canvas.texel_index[ys, xs])
            areas.append(np.full(len(ys), area * 0.5 / len(ys)))
            normals.append(np.repeat(n[None] * canvas.normal_sign, len(ys), 0))
        texels = np.clip((grid_weights @ uv * twcamo.N).astype(int), 0, twcamo.N - 1)
        points.append(grid_weights @ p)
        ids.append(canvas.texel_index[texels[:, 1], texels[:, 0]])
        areas.append(np.full(len(grid_weights), area * (0.5 if ys is not None else 1.0) / len(grid_weights)))
        normals.append(np.repeat(n[None] * canvas.normal_sign, len(grid_weights), 0))
    return np.concatenate(points), np.concatenate(normals), np.concatenate(ids), np.concatenate(areas)


def seen_outside(canvas, samples, intended):
    """Texels that some surface outside `intended(points, normals)` also samples."""
    points, normals, ids, _ = samples
    outside = (ids >= 0) & ~intended(points, normals)
    seen = np.zeros(canvas.count, bool)
    seen[ids[outside]] = True
    return seen


def leak_report(samples, marks, lines):
    """marks: {name: (texel mask, intended)}. Prints and collects area shown and area outside the spot per mark."""
    points, normals, ids, areas = samples
    for name, (mask, intended) in marks.items():
        on = (ids >= 0) & mask[np.maximum(ids, 0)]
        stray = on & ~intended(points, normals)
        shown, lost = areas[on].sum(), areas[stray].sum()
        line = f"leak {name}: shows on {shown:.3f} m2, {lost:.3f} m2 outside its spot ({100 * lost / max(shown, 1e-9):.1f} %)"
        print(line)
        lines.append(line)
        if lost > 0.02 * shown:
            cells, inverse = np.unique(np.round(points[stray] / 0.3) * 0.3, axis=0, return_inverse=True)
            totals = np.bincount(inverse.ravel(), areas[stray])
            for i in np.argsort(-totals)[:6]:
                print(f"   stray {totals[i]:.4f} m2 near {np.round(cells[i], 1).tolist()}")


# --- carriage -------------------------------------------------------------------------------------------------------
def on_near_guard_top(points, normals):
    p = points
    return (p[:, 1] < -0.55) & (p[:, 1] > -1.3) & (p[:, 0] > -0.5) & (p[:, 0] < 0.75) & (p[:, 2] > 0.55) & \
        (normals[:, 2] > 0.1)


def guard_spot(canvas):
    """Point and mean outward normal of the guard top under the medal centre (the arc curves, so tilt with it)."""
    x, y = GUARD_SPOT
    near = (np.hypot(canvas.pos[:, 0] - x, canvas.pos[:, 1] - y) < 0.06) & (canvas.nrm[:, 2] > 0.3) & \
        (canvas.pos[:, 2] > 0.6)
    normal = canvas.nrm[near].mean(0)
    return np.array([x, y, np.median(canvas.pos[near, 2])]), normal / np.linalg.norm(normal)


def paint_carriage(lines, report):
    canvas = outward_canvas("Flak37_Carriage")
    samples = exact_samples(canvas)
    layer = canvas.rangkeile(seed=SEED, scale=SCALE)
    leaky = seen_outside(canvas, samples, on_near_guard_top)
    centre, normal = guard_spot(canvas)
    medal = canvas.stamp(layer, iron_cross_medal(), centre, normal, (1, 0, 0), GUARD_MEDAL_SIZE, max_offset=0.08,
                         min_facing=0.6, mask=~leaky)
    print(f"guard medal at {np.round(centre, 3).tolist()} normal {np.round(normal, 2).tolist()}: {medal.sum()} texels")
    report.append(f"guard medal centre {np.round(centre, 3).tolist()}, normal {np.round(normal, 2).tolist()}, "
                  f"size {GUARD_MEDAL_SIZE} m")
    leak_report(samples, {"carriage guard medal": (medal, on_near_guard_top)}, lines)
    report.append(f"guard medal: a whole disc would cover ~{disc_area(GUARD_MEDAL_SIZE):.3f} m2")
    path = canvas.finish(layer, NAME)
    print("written", path)
    return path, (canvas.ys[medal], canvas.xs[medal])


def disc_area(size):
    return np.pi * (0.49 * size) ** 2


def check_mortar(medal_texels, lines):
    """The mortar carriage is the same mesh; prove its UVs put the guard medal on the same spot and nowhere else."""
    canvas = outward_canvas("Mortar80_Carriage")
    index = canvas.texel_index[medal_texels]
    mask = np.zeros(canvas.count, bool)
    mask[index[index >= 0]] = True
    print(f"mortar: {len(index)} medal texels, {(index < 0).sum()} unused by the mortar carriage")
    leak_report(exact_samples(canvas), {"mortar carriage guard medal": (mask, on_near_guard_top)}, lines)


# --- gun ------------------------------------------------------------------------------------------------------------
def barrel_axis():
    """Line through the barrel tube (bone 5), fitted to its vertices: point at x 0 and unit direction."""
    tris = np.load(os.path.join(twcamo.folder("Flak37_Gun"), "tris.npz"))
    vertices = tris["positions"][(tris["bones"] == 5).all(1)].reshape(-1, 3)
    slope_y, offset_y = np.polyfit(vertices[:, 0], vertices[:, 1], 1)
    slope_z, offset_z = np.polyfit(vertices[:, 0], vertices[:, 2], 1)
    direction = np.array([1.0, slope_y, slope_z])
    return np.array([0.0, offset_y, offset_z]), direction / np.linalg.norm(direction)


def barrel_coords(points, axis_point, axis_direction):
    rel = points - axis_point
    along = rel @ axis_direction
    off_axis = np.linalg.norm(rel - np.outer(along, axis_direction), axis=1)
    return along, off_axis


def barrel_samples(samples, axis_point, axis_direction):
    """Mesh samples on the barrel (sleeve, tube and muzzle in front of the shield): mask and distance along the axis."""
    points, _, ids, _ = samples
    along, off_axis = barrel_coords(points, axis_point, axis_direction)
    return (off_axis < BARREL_RADIUS) & (points[:, 0] > BARREL_START_X) & (ids >= 0), along


def pick_ring_positions(canvas, samples, axis_point, axis_direction):
    """Scans the barrel tube for ring positions whose texels nobody else samples (no other surface, and no other
    stretch of the barrel further than RING_CLEAR away). Returns the clean positions (along the axis, m)."""
    ids = samples[2]
    on_barrel, along = barrel_samples(samples, axis_point, axis_direction)
    foreign = np.zeros(canvas.count, bool)
    foreign[ids[(ids >= 0) & ~on_barrel]] = True
    low = np.full(canvas.count, np.inf)
    high = np.full(canvas.count, -np.inf)
    np.minimum.at(low, ids[on_barrel], along[on_barrel])
    np.maximum.at(high, ids[on_barrel], along[on_barrel])
    clean = []
    for at in np.arange(1.55, 2.80, 0.005):
        band = np.unique(ids[on_barrel & (np.abs(along - at) < RING_WIDTH / 2 + 0.004)])
        if len(band) < 20:
            continue
        bad = foreign[band] | (low[band] < at - RING_CLEAR) | (high[band] > at + RING_CLEAR)
        if not bad.any():
            clean.append(round(float(at), 3))
    return clean


def shield_spot(canvas):
    y, z = SHIELD_SPOT
    near = (np.abs(canvas.pos[:, 1] - y) < 0.05) & (np.abs(canvas.pos[:, 2] - z) < 0.05) & \
        (canvas.nrm @ SHIELD_NORMAL > 0.95) & (canvas.pos[:, 0] > 0.6) & (canvas.pos[:, 0] < 1.0)
    return np.array([np.median(canvas.pos[near, 0]), y, z])


def on_shield_front(points, normals):
    p = points
    return (p[:, 0] > 0.6) & (p[:, 0] < 1.0) & (p[:, 1] > -0.75) & (p[:, 1] < -0.02) & (p[:, 2] > 1.36) & \
        (p[:, 2] < 2.2) & (normals @ SHIELD_NORMAL > 0.5)


def paint_gun(lines, report):
    canvas = outward_canvas("Flak37_Gun")
    samples = exact_samples(canvas)
    layer = canvas.rangkeile(seed=SEED, scale=SCALE)
    axis_point, axis_direction = barrel_axis()
    texel_along, texel_off = barrel_coords(canvas.pos, axis_point, axis_direction)
    barrel = (texel_off < BARREL_RADIUS) & (canvas.pos[:, 0] > BARREL_START_X)
    on_barrel, along = barrel_samples(samples, axis_point, axis_direction)
    barrel[samples[2][on_barrel]] = True  # also texels whose recorded position lies on another surface
    layer[barrel] = DARK * 0.7
    report.append(f"barrel axis: point {np.round(axis_point, 3).tolist()} direction {np.round(axis_direction, 4).tolist()}")

    clean = pick_ring_positions(canvas, samples, axis_point, axis_direction)
    runs = compact_runs(clean)
    print("clean ring positions (along axis, ~x):", runs)
    report.append(f"clean ring positions (m along the barrel axis, ~x): {runs}")
    rings = choose_rings(clean)

    def on_rings(points, normals):
        along, off_axis = barrel_coords(points, axis_point, axis_direction)
        near_any = np.zeros(len(points), bool)
        for at in rings:
            near_any |= np.abs(along - at) < RING_CLEAR
        return near_any & (off_axis < BARREL_RADIUS)

    ring_leaky = seen_outside(canvas, samples, on_rings)
    ring_mask = np.zeros(canvas.count, bool)
    for at in rings:
        # hard band from the mesh samples (every texel the ring's stretch samples), soft edges from the texel positions
        ring_mask[samples[2][on_barrel & (np.abs(along - at) < RING_WIDTH / 2)]] = True
    ring_mask &= ~ring_leaky
    layer[ring_mask] = GOLD
    for at in rings:
        ring_mask |= canvas.ring(layer, GOLD, axis_point, axis_direction, 0.07, at, RING_WIDTH, mask=~ring_leaky)

    centre = shield_spot(canvas)
    leaky = seen_outside(canvas, samples, on_shield_front)
    medal = canvas.stamp(layer, iron_cross_medal(), centre, SHIELD_NORMAL, (0, 0, 1), SHIELD_MEDAL_SIZE,
                         max_offset=0.03, min_facing=0.9, mask=~leaky)
    print(f"shield medal at {np.round(centre, 3).tolist()}: {medal.sum()} texels")
    report.append(f"shield medal centre {np.round(centre, 3).tolist()}, size {SHIELD_MEDAL_SIZE} m")
    report.append(f"gold rings at {rings} m along the barrel axis, {RING_WIDTH * 100:.1f} cm wide")
    leak_report(samples, {"gun shield medal": (medal, on_shield_front), "gun barrel rings": (ring_mask, on_rings)},
                lines)
    report.append(f"shield medal: a whole disc would cover ~{disc_area(SHIELD_MEDAL_SIZE):.3f} m2; two rings "
                  f"~{2 * 2 * np.pi * 0.042 * RING_WIDTH:.3f} m2")
    path = canvas.finish(layer, NAME)
    print("written", path)
    return path


def compact_runs(values, step=0.005):
    """[1.55, 1.555, 1.56, 2.0] -> '1.55-1.56, 2.0'."""
    runs, start = [], None
    for index, value in enumerate(values):
        if start is None:
            start = value
        if index + 1 == len(values) or values[index + 1] - value > step * 1.5:
            runs.append(f"{start}-{value}" if value != start else f"{value}")
            start = None
    return ", ".join(runs)


def choose_rings(clean):
    """Two rings about 12 cm apart in the front half of the tube, like the Flak 88's pair, from the clean positions."""
    clean = np.asarray(clean)
    best = None
    for first in clean:
        for second in clean:
            gap = second - first
            if gap < 0.09 or gap > 0.18:
                continue
            score = abs(gap - 0.12) + abs((first + second) / 2 - 2.35) * 0.5
            if best is None or score < best[0]:
                best = (score, float(first), float(second))
    if best is None:
        raise RuntimeError(f"no clean ring pair in {clean.tolist()}")
    return [round(best[1], 3), round(best[2], 3)]


# --- previews -------------------------------------------------------------------------------------------------------
def previews(carriage_png, gun_png):
    out = os.path.join(twcamo.folder("Flak37_Gun"), "out")
    textures = [load_texture(carriage_png), load_texture(gun_png)]
    renderer = Renderer(["Flak37_Carriage", "Flak37_Gun"])
    renderer.render(textures).save(os.path.join(out, "preview_rts.png"))
    renderer.render(textures, yaw_deg=90, pitch_deg=-20).save(os.path.join(out, "preview_side.png"))
    renderer.render(textures, team=(0.02, 0.1, 0.8)).save(os.path.join(out, "preview_rts_blue.png"))
    mortar_gun = load_texture(os.path.join(twcamo.folder("Mortar80_Gun"), "out", "Z_Debug.png"))
    mortar_carriage = load_texture(os.path.join(twcamo.folder("Mortar80_Carriage"), "out", NAME + ".png"))
    mortar = Renderer(["Mortar80_Carriage", "Mortar80_Gun"])
    mortar.render([mortar_carriage, mortar_gun]).save(
        os.path.join(twcamo.folder("Mortar80_Carriage"), "out", "preview_mortar_rts.png"))


def main():
    lines, report = [], []
    carriage_png, medal_texels = paint_carriage(lines, report)
    check_mortar(medal_texels, lines)
    mortar_png = os.path.join(twcamo.folder("Mortar80_Carriage"), "out", NAME + ".png")
    shutil.copyfile(carriage_png, mortar_png)
    print("copied to", mortar_png)
    gun_png = paint_gun(lines, report)
    previews(carriage_png, gun_png)
    print("\n".join(report))
    print("\n".join(lines))


if __name__ == "__main__":
    main()
