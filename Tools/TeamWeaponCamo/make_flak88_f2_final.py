"""Refined F2 "Eisernes Kreuz" Flak 88 veterancy camo (picked by the owner from F1-F4 on 2026-12-15).

Changes from the F2 draft, all from where marks really show in game (the gun's UV islands overlap heavily):
  * Iron crosses on the two wheel guards of one side (+Y, the far side in the RTS view), front and rear. Of the other
    side, the front guard shares its texels with 17-30 other triangles (mostly the pedestal) and the rear guard's
    are two-thirds shared, so crosses there could never show whole and would smear over the gun. Any cross texel
    another surface samples is left out, so the crosses show nowhere else.
  * Two gold kill rings on the barrel at x 2.13 and 2.265 m, the only visible stretches of the barrel's UV strip that
    no other surface samples (the first also gilds the muzzle tip, which reads as intended). Rings further back
    also showed on the recuperator, the base and the muzzle; past 2.3 m the strip only covers a thin taper step.
  * The crosses get a thin gold rim round the red disc, like the Panzer III medal sigils.

Also writes a leak report: for each mark, every place on the mesh that samples its texels, so marks that show up
somewhere they were not painted are caught before the in-game capture.
Usage: python make_flak88_f2_final.py <flak88 folder>
"""
import os
import sys

import numpy as np
from PIL import Image, ImageDraw

import flak88_paint as fp
from flak88_paint import RED, GOLD, SILVER, ENAMEL, DARK

FOLDER = sys.argv[1]
NAME = "EisernesKreuz"
STAMP = 512
# (centre, size) per guard; the rear cross sits 0.1 m forward where its guard's texels are clean.
CROSS_GUARDS = [((2.85, 1.27, 1.1), 0.78), ((-2.45, 1.27, 1.12), 0.74)]
RING_XS = [2.13, 2.265]
RING_WIDTH = 0.035


def rgba(colour, alpha=255):
    return tuple(int(c * 255 + 0.5) for c in colour) + (alpha,)


def cross_pattee(draw, cx, cy, radius, centre_half, tip_half, fill):
    c = np.array([cx, cy])
    for arm in range(4):
        a = np.radians(arm * 90)
        d = np.array([np.cos(a), -np.sin(a)])
        side = np.array([-d[1], d[0]])
        mid = c + d * radius * 0.45
        mid_half = centre_half + (tip_half - centre_half) * 0.28
        tip = c + d * radius
        draw.polygon([tuple(c - side * centre_half), tuple(mid - side * mid_half), tuple(tip - side * tip_half),
                      tuple(tip + side * tip_half), tuple(mid + side * mid_half), tuple(c + side * centre_half)],
                     fill=fill)
    draw.rectangle([cx - centre_half, cy - centre_half, cx + centre_half, cy + centre_half], fill=fill)


def iron_cross_medal():
    """Red disc with a gold rim, silver-bordered black cross pattee."""
    image = Image.new("RGBA", (STAMP, STAMP), (0, 0, 0, 0))
    draw = ImageDraw.Draw(image)
    s = STAMP / 2
    draw.ellipse([s * 0.02, s * 0.02, STAMP - s * 0.02, STAMP - s * 0.02], fill=rgba(GOLD))
    draw.ellipse([s * 0.11, s * 0.11, STAMP - s * 0.11, STAMP - s * 0.11], fill=rgba(RED))
    radius = s * 0.76
    cross_pattee(draw, s, s, radius, radius * 0.17, radius * 0.46, rgba(SILVER))
    cross_pattee(draw, s, s, radius * 0.85, radius * 0.10, radius * 0.37, rgba(ENAMEL))
    return image


def sample_mesh(canvas):
    """Every triangle of the gun on a fine barycentric grid: sample points (m), the canvas texel each samples (-1 if
    none) and the surface area each sample stands for (m2)."""
    dump = np.load(os.path.join(FOLDER, "mesh", "flak88_parts.npz"))
    positions, uvs, materials = dump["positions"], dump["uvs"], dump["materials"]
    unreal_v = 1 - uvs[..., 1]
    tank = (materials == 0) & (uvs[..., 0].mean(1) < 0.5) & (unreal_v.mean(1) < 0.5)
    texel_index = np.full((fp.N, fp.N), -1, np.int64)
    texel_index[canvas.ys, canvas.xs] = np.arange(canvas.count)
    grid = np.linspace(0, 1, 24)
    weights = np.array([(a, b, 1 - a - b) for a in grid for b in grid if a + b <= 1])
    all_points, all_ids, all_area = [], [], []
    for index in np.flatnonzero(tank):
        p = positions[index]
        texels = (weights @ np.stack([uvs[index, :, 0] * 2, unreal_v[index] * 2], 1) * fp.N).astype(int)
        texels = texels.clip(0, fp.N - 1)
        all_points.append(weights @ p)
        all_ids.append(texel_index[texels[:, 1], texels[:, 0]])
        all_area.append(np.full(len(weights), np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) * 0.5 / len(weights)))
    return np.concatenate(all_points), np.concatenate(all_ids), np.concatenate(all_area)


def texels_seen_outside(canvas, samples, intended):
    """Texels that some surface outside the intended spot samples: a mark painted there would show up there too."""
    points, ids, _area = samples
    outside = (ids >= 0) & ~intended(points)
    seen = np.zeros(canvas.count, bool)
    seen[ids[outside]] = True
    return seen


def near_cross_guard(p):
    near_front = (np.abs(p[:, 0] - 2.85) < 0.6) & (np.abs(p[:, 1] - 1.27) < 0.6)
    near_rear = (np.abs(p[:, 0] + 2.5) < 0.6) & (np.abs(p[:, 1] - 1.27) < 0.6)
    return (near_front | near_rear) & (p[:, 2] > 0.6)


def on_ring_stretch(p):
    on_barrel = np.hypot(p[:, 1], p[:, 2] - 2.05) < 0.16
    return on_barrel & (((p[:, 0] > 2.08) & (p[:, 0] < 2.5)) | (p[:, 0] > 3.85))


def paint(canvas, samples):
    layer = canvas.rangkeile(seed=40)
    marks = {}
    # Gunmetal barrel from x 1.0 m to past the rings: the gold reads against it, and the muzzle tip (which samples
    # the barrel's texels at x 1.0-2.16 m) stays dark instead of showing whatever camo bar lies there.
    canvas.barrel_rings(layer, 1, DARK * 0.7, start_x=1.65, pitch=0.0, width=1.3)
    before = layer.copy()
    for x in RING_XS:
        canvas.barrel_rings(layer, 1, GOLD, start_x=x, pitch=0.0, width=RING_WIDTH)
    marks["barrel rings"] = np.any(layer != before, axis=1)
    before = layer.copy()
    stamped = layer.copy()
    for centre, size in CROSS_GUARDS:
        hits = canvas.stamp(stamped, iron_cross_medal(), centre, (0, 0, 1), (1, 0, 0), size, max_offset=0.45,
                            min_facing=0.25, allow_shared=True)
        print(f"cross at {centre}: {hits} texels")
    leaky = texels_seen_outside(canvas, samples, near_cross_guard)
    keep = np.any(stamped != before, axis=1) & ~leaky
    print(f"crosses: {keep.sum()} texels kept, {(np.any(stamped != before, axis=1) & leaky).sum()} dropped as leaky")
    layer[keep] = stamped[keep]
    marks["crosses"] = keep
    return layer, marks


def leak_report(marks, samples, intended):
    """Where each mark's texels show, as surface area (m2), so a stray mark on many tiny hidden faces weighs less than
    one on a big visible plate."""
    all_points, ids, all_area = samples
    shown, area = {}, {}
    for name, mask in marks.items():
        on = (ids >= 0) & mask[np.maximum(ids, 0)]
        shown[name] = [all_points[on]]
        area[name] = [all_area[on]]
    ok = True
    for name, chunks in shown.items():
        points = np.concatenate(chunks)
        weight = np.concatenate(area[name])
        stray = ~intended[name](points)
        print(f"{name}: shows on {weight.sum():.3f} m2, {weight[stray].sum():.3f} m2 outside the intended spot")
        if weight[stray].sum() > 0.05 * weight.sum():
            ok = False
            cells, inverse = np.unique(np.round(points[stray] / 0.3) * 0.3, axis=0, return_inverse=True)
            totals = np.bincount(inverse.ravel(), weight[stray])
            for order in np.argsort(-totals)[:10]:
                print(f"   stray {totals[order]:.4f} m2 near {np.round(cells[order], 1).tolist()}")
    return ok


def main():
    canvas = fp.Flak88Canvas(FOLDER)
    samples = sample_mesh(canvas)
    layer, marks = paint(canvas, samples)
    leak_report(marks, samples, {"barrel rings": on_ring_stretch, "crosses": near_cross_guard})
    canvas.finish(layer, NAME)
    texture = fp.load_texture(os.path.join(FOLDER, "drafts", NAME + ".png"))
    renderer = fp.Flak88Renderer(os.path.join(FOLDER, "mesh", "flak88_parts.npz"))
    sheet = Image.new("RGB", (1560, 520))
    for column, (yaw, pitch, team) in enumerate([(70, -62, None), (70, -62, (0.02, 0.1, 0.85)), (90, -22, None)]):
        sheet.paste(renderer.render(texture, yaw_deg=yaw, pitch_deg=pitch, size=520, extent=7.6, team=team),
                    (column * 520, 0))
    sheet.save(os.path.join(FOLDER, f"{NAME}_software.jpg"), quality=90)
    print("written", NAME)


if __name__ == "__main__":
    main()
