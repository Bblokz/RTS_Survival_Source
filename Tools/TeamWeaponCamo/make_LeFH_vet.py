"""leFH 18 (10.5 cm, SK_FieldHaubitze) "Eisernes Kreuz" veterancy camo, same family as the Flak 88 F2 final.

Mesh facts (metres, Unreal axes, measured from tris.npz):
  * Barrel points +X; muzzle brake tip at x 2.31, bore axis y 0, z 1.176. The tube is clear of other geometry only
    from x 1.3 to 1.75 (the cradle sleeve wraps it up to x 1.3, the collar and brake start at x 1.8).
  * Gun shield: faceted, facing +X and leaning back about 20 deg, at x 0.15..0.3, z 0.7..1.68, wings out to |y| 0.72
    at the top. Each wing carries a spring cylinder in front of it at |y| 0.25 (z 1.05..1.4) and the left wing has a
    sight window at y -0.42..-0.3, z 1.45..1.6. The flat part of each wing outside its cylinder is the cleanest spot.
  * Split trails run back to x -3.8 at y +-1.5 and are only about 0.16 m wide on top. Each ends in an upper spade
    plate (0.64 x 0.31 m) facing up and towards the gun, with a fin and the handle bar across its inner half: the only
    flat plate on the gun that the steep RTS camera sees at every gun yaw.
  * No texel is shared between distant surfaces; the left and right spades share UVs mirrored. The leak check below
    rasterises every triangle exactly and tests the facing side too (the shield is a thin plate).
  * tris.npz normals point INTO the mesh (signed volume < 0, every bone), so canvas.nrm is flipped before painting:
    otherwise stamp() would paint the hidden side of thin plates and finish() would shade every top face as an
    underside.

Marks:
  * Iron Cross medals (0.32 m) on both shield wings at y +-0.40, z 1.27: they read from the front and front-right,
    and from the RTS camera whenever the gun faces it (camera yaw 90..270 relative to the gun). With the gun side-on
    the shield is edge-on.
  * Smaller medals (0.28 m) on the outer half of both upper spade plates, (-3.42, +-1.575, 0.435), on a plain dark
    plate: they face up, so they show from the RTS camera at any gun yaw (the handle bar crosses their inner edge).
  * Gunmetal barrel (DARK * 0.7) from the breech to the muzzle brake, two gold kill rings at x 1.42 and 1.555.
Usage: python make_LeFH_vet.py   (run from Source/Tools/TeamWeaponCamo)
"""
import os

import numpy as np

import twcamo as tw
from twcamo import DARK, GOLD

PART = "LeFH"
NAME = "EisernesKreuz"
SCALE = 0.8
AXIS_Y, AXIS_Z = 0.0, 1.176
BARREL_RADIUS = 0.105
BARREL_START_X = -0.55
RING_XS = [1.42, 1.555]
RING_WIDTH = 0.035
RING_RADIUS = 0.09

SHIELD_NORMAL = np.array([0.97, 0.0, 0.24]) / np.linalg.norm([0.97, 0.0, 0.24])
# centred on each wing's flat outer part, clear of the spring cylinder at |y| 0.25 and the sight window above it;
# the wing curves back past |y| 0.45, so the stamp normal leans out a little
SHIELD_MEDALS = [((0.235, 0.40 * side, 1.27), 0.32, side) for side in (1, -1)]


def wing_normal(side):
    n = np.array([0.93, 0.10 * side, 0.35])
    return n / np.linalg.norm(n)


def spade_normal(side):
    """Upper spade plate, measured from its triangles: faces up and towards the gun."""
    n = np.array([0.52, -0.16 * side, 0.84])
    return n / np.linalg.norm(n)


# Upper spade plates: 0.64 m along y by 0.31 m up the slope, corners (-3.25, 1.69, 0.35), (-3.43, 1.08, 0.35),
# (-3.68, 1.15, 0.52), (-3.5, 1.77, 0.52) (mirrored for -y). A fin and the handle bar cross the inner half, so the
# medal sits on the outer half. The two plates share their UVs mirrored, so the two stamps land on the same texels.
SPADE_MEDALS = [((-3.42, 1.575 * side, 0.435), 0.28, side) for side in (1, -1)]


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
    the area shown on each side (y > 0 / y < 0)."""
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
def on_shield_wing(side):
    """The front of either wing (symmetric in y in case the wings share UVs mirrored)."""
    def test(p, n):
        return (np.abs(p[:, 0] - 0.22) < 0.18) & (np.abs(np.abs(p[:, 1]) - 0.40) < 0.25) & \
            (np.abs(p[:, 2] - 1.27) < 0.25) & (n @ SHIELD_NORMAL > 0.5)
    return test


def on_spade(p, n):
    """Either upper spade plate, facing up (symmetric in y: the plates share UVs mirrored)."""
    mirrored = n.copy()
    mirrored[:, 1] = np.where(p[:, 1] > 0, n[:, 1], -n[:, 1])
    return (np.abs(p[:, 0] + 3.46) < 0.3) & (np.abs(np.abs(p[:, 1]) - 1.42) < 0.4) & (p[:, 2] > 0.28) & \
        (p[:, 2] < 0.62) & (mirrored @ spade_normal(1) > 0.7)


def on_ring(x):
    def test(p, n):
        off_axis = np.hypot(p[:, 1] - AXIS_Y, p[:, 2] - AXIS_Z)
        return (off_axis < RING_RADIUS) & (np.abs(p[:, 0] - x) < 0.05)
    return test


def paint(canvas):
    layer = canvas.rangkeile(seed=40, scale=SCALE)
    p = canvas.pos
    off_axis = np.hypot(p[:, 1] - AXIS_Y, p[:, 2] - AXIS_Z)
    layer[(off_axis < BARREL_RADIUS) & (p[:, 0] > BARREL_START_X)] = DARK * 0.7
    marks = {}
    for x in RING_XS:
        intended = on_ring(x)
        hit = canvas.ring(layer, GOLD, (0, AXIS_Y, AXIS_Z), (1, 0, 0), RING_RADIUS, x, RING_WIDTH,
                          mask=~seen_outside(canvas, intended))
        marks[f"ring x {x}"] = (hit, intended, None)
    medal = tw.iron_cross_medal()
    for centre, size, side in SHIELD_MEDALS:
        intended = on_shield_wing(side)
        hit = canvas.stamp(layer, medal, centre, wing_normal(side), (0, 0, 1), size, max_offset=0.08, min_facing=0.6,
                           mask=~seen_outside(canvas, intended))
        marks[f"shield medal y {centre[1]:+.2f}"] = (hit, intended, medal_area(size))
    # plain dark upper spade plates (once, before both stamps), so the small medals are not lost in a red bar
    clean = ~seen_outside(canvas, on_spade)
    layer[on_spade(canvas.pos, canvas.nrm) & clean] = DARK
    spade_hits = np.zeros(canvas.count, bool)
    for centre, size, side in SPADE_MEDALS:
        spade_hits |= canvas.stamp(layer, medal, centre, spade_normal(side), (0, 0, 1), size, max_offset=0.06,
                                   min_facing=0.8, mask=clean)
    marks["spade medals (both, mirrored UVs)"] = (spade_hits, on_spade, 2 * medal_area(SPADE_MEDALS[0][1]))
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
