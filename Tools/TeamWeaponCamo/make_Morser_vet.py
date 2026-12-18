"""21 cm Moerser (SK_TW_Morser210mm) "Eisernes Kreuz" veterancy camo, same family as the Flak 88 F2 final.

The mesh is the WW1-pattern 21 cm Moerser 16: spoked wheels with track shoes, a single box trail, a short conical
barrel. One material for everything, so the wheels, trail and firing float share this 1024 px texture (Canvas works
at 2048 and the output is 2048).

Mesh facts (metres, Unreal axes, measured from tris.npz):
  * Barrel (bone 4) points +X, bore axis y 0, z 1.222, tube from the trunnions at x 0.4 to the muzzle at x 1.7,
    radius 0.175 tapering to 0.11. A step at x 1.25-1.3; the cradle sits under it back to x 1.35.
  * There IS a plate on the cradle (bone 2, elevates with the gun): a top plate leaning back, its front face at
    x 0.43 -> 0.11 as z goes 1.42 -> 1.9, |y| < 0.71, facing (0.83, 0, 0.55) - up and forward. Below it a vertical
    strip (x 0.425, z 1.15..1.4) either side of the barrel. Its front face samples texels nothing else samples, and it
    is the biggest flat face on the gun that the steep RTS camera can see.
  * Wheels: bones 5/6, hub at x 0.52, z 0.6, radius 0.6, |y| 0.39..0.73. Trail and carriage: bone 7.
  * UVs: about 1.0 M of the 1.79 M used texels are shared mirrored between the left and right halves (so a mark
    anywhere off the centre line shows mirrored on the other side); about 37 k are shared between unrelated surfaces
    (mostly the trail centre). The leak check rasterises every triangle exactly and tests facing too.
  * tris.npz normals point INTO the mesh (signed volume < 0), so canvas.nrm is flipped before painting.

Marks:
  * Iron Cross medals (0.44 m) on the cradle plate's front face either side of the barrel, y +-0.40, z 1.65: they read
    from the RTS camera unless the gun points straight away from it, and from the front.
  * Gunmetal barrel (DARK * 0.7) from the breech block (radius up to 0.3 m behind x 0.4) to the muzzle; gold kill rings at x 0.95 and 1.085, on the clean
    stretch of the tube (x 0.4-1.2: no other surface samples it).
  * Wheels in the Rangkeile base without the red bars, so no team-colour bars spin on the spokes.
Usage: python make_Morser_vet.py   (run from Source/Tools/TeamWeaponCamo)
"""
import os

import numpy as np

import twcamo as tw
from twcamo import DARK, GOLD

PART = "Morser"
NAME = "EisernesKreuz"
SCALE = 0.85
AXIS_Y, AXIS_Z = 0.0, 1.222
BARREL_RADIUS = 0.195
BARREL_START_X = -0.3
BREECH_RADIUS = 0.3
RING_XS = [0.95, 1.085]
RING_WIDTH = 0.035
WHEEL_HUB_X, WHEEL_HUB_Z, WHEEL_RADIUS = 0.515, 0.605, 0.64

PLATE_NORMAL = np.array([0.83, 0.0, 0.556]) / np.linalg.norm([0.83, 0.0, 0.556])
PLATE_MEDALS = [((0.257, 0.40 * side, 1.65), 0.44, side) for side in (1, -1)]


def edge_samples(p, uv_px):
    """Points every half texel along a triangle's three edges: (3D points, texel xy). Thin or zero-area UV triangles
    cover texels that twcamo._raster (and so bake()) misses."""
    points, texels = [], []
    for a, b in ((0, 1), (1, 2), (2, 0)):
        steps = int(np.ceil(np.linalg.norm(uv_px[b] - uv_px[a]) * 2)) + 1
        t = np.linspace(0, 1, steps)[:, None]
        points.append(p[a] + t * (p[b] - p[a]))
        texels.append(uv_px[a] + t * (uv_px[b] - uv_px[a]))
    return np.concatenate(points), np.clip(np.concatenate(texels).astype(int), 0, tw.N - 1)


def add_missed_texels(canvas):
    """Adds to the canvas the texels that triangles sample but bake() never rasterised (thin or zero-area UV
    triangles, e.g. the drawbar and the ladder rungs on the trail). Without this finish() leaves the ORIGINAL camo
    there, so those parts would keep the old paint in game. Call before flipping canvas.nrm (uses stored normals)."""
    tris = np.load(os.path.join(canvas.folder, "tris.npz"))
    new_pos, new_nrm, new_xy = [], [], []
    for p, uv, n in zip(tris["positions"], tris["uvs"], tris["normals"]):
        points, texels = edge_samples(p, uv * tw.N)
        missed = ~canvas.used[texels[:, 1], texels[:, 0]]
        if missed.any():
            new_pos.append(points[missed])
            new_nrm.append(np.repeat(n[None], missed.sum(), 0))
            new_xy.append(texels[missed])
    if not new_xy:
        return 0
    xy = np.concatenate(new_xy)
    keys, first = np.unique(xy[:, 1] * tw.N + xy[:, 0], return_index=True)
    xs, ys = xy[first, 0], xy[first, 1]
    canvas.used = canvas.used.copy()
    canvas.used[ys, xs] = True
    canvas.ys = np.concatenate([canvas.ys, ys])
    canvas.xs = np.concatenate([canvas.xs, xs])
    canvas.pos = np.concatenate([canvas.pos, np.concatenate(new_pos)[first]])
    canvas.nrm = np.concatenate([canvas.nrm, np.concatenate(new_nrm)[first]])
    canvas.shared = np.concatenate([canvas.shared, np.zeros(len(xs), bool)])
    canvas.detail = np.concatenate([canvas.detail, np.ones(len(xs), canvas.detail.dtype)])
    canvas.count = len(canvas.ys)
    canvas.texel_index = np.full((tw.N, tw.N), -1, np.int64)
    canvas.texel_index[canvas.ys, canvas.xs] = np.arange(canvas.count)
    canvas._samples = None
    return len(xs)


# --- leak checking: exact raster + facing (own copy; twcamo's sample_mesh has neither) ----------------------------
def sample_mesh_n(canvas):
    """Like Canvas.sample_mesh, plus outward normals, but exact: every texel each triangle covers, rasterised the way
    bake() does (twcamo._raster). twcamo's fixed 24-step grid gives a big plate a few hundred samples for thousands
    of texels and skips texels on long thin triangles, so medals read 0 m2 and leaks onto them go unseen."""
    if getattr(canvas, "_samples_n", None) is not None:
        return canvas._samples_n
    tris = np.load(os.path.join(canvas.folder, "tris.npz"))
    points, ids, areas, normals = [], [], [], []
    for p, uv, n in zip(tris["positions"], tris["uvs"], tris["normals"]):
        ys, xs, weights = tw._raster(uv * tw.N)
        edge_points, edge_texels = edge_samples(p, uv * tw.N)
        tri_points = edge_points if ys is None else np.concatenate([weights @ p, edge_points])
        tri_ids = canvas.texel_index[edge_texels[:, 1], edge_texels[:, 0]]
        if ys is not None:
            tri_ids = np.concatenate([canvas.texel_index[ys, xs], tri_ids])
        points.append(tri_points.astype(np.float32))
        ids.append(tri_ids)
        area = np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) * 0.5 / len(tri_ids)
        areas.append(np.full(len(tri_ids), area, np.float32))
        normals.append(np.repeat((-n[None]).astype(np.float32), len(tri_ids), 0))  # stored normals point inwards
    canvas._samples_n = tuple(np.concatenate(x) for x in (points, ids, areas, normals))
    return canvas._samples_n


def seen_outside(canvas, intended):
    points, ids, _, normals = sample_mesh_n(canvas)
    outside = (ids >= 0) & ~intended(points, normals)
    seen = np.zeros(canvas.count, bool)
    seen[ids[outside]] = True
    return seen


def report(canvas, marks):
    """marks: {name: (mask, intended(points, normals), expected m2 or None)}. Same lines as Canvas.leak_report, plus
    the area shown on each side (y > 0 / y < 0), since this mesh mirrors most UVs left/right."""
    points, ids, areas, normals = sample_mesh_n(canvas)
    lines = []
    for name, (mask, intended, expected) in marks.items():
        on = (ids >= 0) & mask[np.maximum(ids, 0)]
        stray = on & ~intended(points, normals)
        shown, lost = areas[on].sum(), areas[stray].sum()
        left, right = areas[on & (points[:, 1] > 0)].sum(), areas[on & (points[:, 1] <= 0)].sum()
        line = f"leak {name}: shows on {shown:.3f} m2, {lost:.3f} m2 outside its spot"
        if expected:
            line += f" (whole mark {expected:.3f} m2; +y {left:.3f}, -y {right:.3f})"
        lines.append(line)
        print(line)
        if lost > 0.02 * max(shown, 1e-9):
            cells, inverse = np.unique(np.round(points[stray] / 0.3) * 0.3, axis=0, return_inverse=True)
            totals = np.bincount(inverse.ravel(), areas[stray])
            for i in np.argsort(-totals)[:8]:
                print(f"   stray {totals[i]:.4f} m2 near {np.round(cells[i], 1).tolist()}")
    return lines


def medal_area(size):
    return np.pi * (0.49 * size) ** 2


# --- spots ------------------------------------------------------------------------------------------------------------
def on_plate(side):
    """The cradle plate's front face, either half (symmetric in y: the halves may share UVs mirrored)."""
    def test(p, n):
        return (p[:, 0] > 0.05) & (p[:, 0] < 0.5) & (np.abs(p[:, 1]) < 0.72) & (p[:, 2] > 1.38) & \
            (p[:, 2] < 1.95) & (n @ PLATE_NORMAL > 0.8)
    return test


def on_ring(x, radius):
    def test(p, n):
        off_axis = np.hypot(p[:, 1] - AXIS_Y, p[:, 2] - AXIS_Z)
        return (off_axis < radius) & (np.abs(p[:, 0] - x) < 0.05)
    return test


def tube_radius(canvas, x):
    """Radius of the barrel's outer surface at x (texels facing away from the axis)."""
    p = canvas.pos
    rel = np.stack([np.zeros(len(p)), p[:, 1] - AXIS_Y, p[:, 2] - AXIS_Z], 1)
    r = np.linalg.norm(rel, axis=1)
    radial = np.sum(canvas.nrm * rel, 1) / (r + 1e-9)
    tube = (np.abs(p[:, 0] - x) < 0.02) & (radial > 0.85) & (r < 0.25)
    return float(np.median(r[tube]))


def paint(canvas):
    layer = canvas.rangkeile(seed=40, scale=SCALE)
    p = canvas.pos
    wheels = (np.abs(p[:, 1]) > 0.38) & (np.hypot(p[:, 0] - WHEEL_HUB_X, p[:, 2] - WHEEL_HUB_Z) < WHEEL_RADIUS)
    plain = canvas.rangkeile(seed=40, scale=SCALE, bar_share=0.0)
    layer[wheels] = plain[wheels]
    off_axis = np.hypot(p[:, 1] - AXIS_Y, p[:, 2] - AXIS_Z)
    layer[(off_axis < BARREL_RADIUS) & (p[:, 0] > BARREL_START_X)] = DARK * 0.7
    # the breech and trunnion block behind x 0.4 is fatter (up to 0.3 m); keep the cradle plate (x > 0.05, z > 1.38)
    breech = (off_axis < BREECH_RADIUS) & (p[:, 0] > BARREL_START_X) & (p[:, 0] < 0.4) & \
        ~((p[:, 0] > 0.05) & (p[:, 2] > 1.38)) & (np.abs(p[:, 1]) < 0.2)
    layer[breech] = DARK * 0.7
    marks = {}
    for x in RING_XS:
        radius = tube_radius(canvas, x) + 0.02
        intended = on_ring(x, radius)
        hit = canvas.ring(layer, GOLD, (0, AXIS_Y, AXIS_Z), (1, 0, 0), radius, x, RING_WIDTH,
                          mask=~seen_outside(canvas, intended))
        marks[f"ring x {x}"] = (hit, intended, None)
    medal = tw.iron_cross_medal()
    for centre, size, side in PLATE_MEDALS:
        intended = on_plate(side)
        hit = canvas.stamp(layer, medal, centre, PLATE_NORMAL, (0, 0, 1), size, max_offset=0.06, min_facing=0.8,
                           mask=~seen_outside(canvas, intended))
        marks[f"plate medal y {centre[1]:+.2f}"] = (hit, intended, medal_area(size))
    return layer, marks


def previews(png):
    out = os.path.dirname(png)
    texture = tw.load_texture(png)
    renderer = tw.Renderer(PART)
    renderer.render(texture).save(os.path.join(out, "preview_rts.png"))
    renderer.render(texture, yaw_deg=90, pitch_deg=-20).save(os.path.join(out, "preview_side.png"))
    renderer.render(texture, team=(0.02, 0.1, 0.8)).save(os.path.join(out, "preview_rts_blue.png"))


def main():
    canvas = tw.Canvas(PART)
    print(f"texels bake() missed, added: {add_missed_texels(canvas)}")
    canvas.nrm = -canvas.nrm  # tris.npz normals point inwards
    layer, marks = paint(canvas)
    report(canvas, marks)
    png = canvas.finish(layer, NAME)
    previews(png)
    print("written", png)


if __name__ == "__main__":
    main()
