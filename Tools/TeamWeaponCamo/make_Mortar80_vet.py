"""8 cm wheeled mortar (SK_Ger_WheeledMortar), part Mortar80_Gun: "Eisernes Kreuz" veterancy camo.

The part is two material slots that wear the same texture: slot 2 is the mortar (base plate, tube, bipod, feet) and
slot 0 is the two wheels. The wheels' UVs were laid out for some other texture: they cover the whole sheet with
big discs and strips, so 2.8M of the 3.9M used texels are sampled by both the wheels and the mortar. Things learned:

  * twcamo's maps.npz keeps the biggest triangle per texel, and on half of the shared texels that is a wheel
    triangle, so Rangkeile, stamps and grime would be evaluated at wheel positions. This script re-rasterises the
    triangles exactly and puts mortar positions/normals into the canvas (wheel positions only on wheel-only texels).
  * The triangle normals in tris.npz are inverted (the visible plate top has nz = -1). The canvas normals are negated
    here, so stamps use +Z for the plate top and finish() shades top faces as tops.
  * twcamo.sample_mesh() samples 300 points per triangle and misses most texels of the big wheel triangles (it found
    118k wheel texels of 2.8M), so its leak report would pass marks that sit on the wheels. The masks and the leak
    report here come from the exact raster, with the texel masks grown by 2 texels for mip/bilinear bleed. Every
    wheel triangle counts as "outside" for every mark, whatever its visibility (the wheels spin on bones 5 and 6).

Wheel decision (SHARED_MODE "quiet", the deliverable): the wheels do NOT keep the original texture. Keeping the
original on every texel the wheels sample would leave about two thirds of the mortar green (base 0.87 of 2.54 m2
camo, bipod 0.48 of 1.74, tube 0.41 of 1.02), with borders following the wheel's circular UV islands across the
plate and bipod. So every texel a wheel samples (shared and wheel-only) gets the quiet part of Rangkeile: dark grey
plates and black splinters, no red bars, no light plate-edge lines, no marks (finish() still adds wear, grime and
the original's fine detail). The mortar keeps a whole camo, and the wheels turn plain dark grey in one piece
(keeping the original on wheel-only texels left them a green/dark patchwork). Red bars, the medal and the rings only
go on texels no wheel samples, so no team red ever shows on a wheel. Run with "original" as the first argument to
render the other option (every wheel texel keeps the original texture) as out/EisernesKreuz_sharedOriginal_preview.png
for comparison; it is not a deliverable and its PNG is deleted.

Marks (positions in metres, Unreal axes; the tube leans towards +X, the wheels are at y +-1.05):
  * One Iron Cross medal, 0.32 m, flat on the base plate top at (-1.43, 0.17, 0.55), cross upright along +X. The plate
    is a ring round four cut-outs; the only plate stretch whose texels nothing else samples is the rear ring (-X) and
    the strip running from it along y 0.1-0.35 (the rest is shared with the wheel discs or the plate underside). A
    medal over 0.34 m does not fit there, and the cut-outs/rim take about 15 % of the disc at 0.32 m.
  * Two gold rings (3.5 cm) on the gunmetal tube at 0.29 m and 1.44 m along the tube axis from its foot
    (TUBE_FOOT, TUBE_AXIS). Exact scan of 3.5 cm bands: clean along 0.275-0.31 and 1.41-1.475 only; elsewhere the
    tube's texels are also sampled by the wheels or other parts. The upper stretch is 6.5 cm, too short for a pair,
    so the rings are split: one just above the base-plate socket and one just under the bipod collar.

Usage (from Source/Tools/TeamWeaponCamo): python make_Mortar80_vet.py [quiet|original]
"""
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

import twcamo as tc
from twcamo import BLACK, DARK, GOLD, N, RED

PART = "Mortar80_Gun"
CARRIAGE = "Mortar80_Carriage"
NAME = "EisernesKreuz"
SHARED_MODE = sys.argv[1] if len(sys.argv) > 1 else "quiet"
RANGKEILE_SCALE = 0.6
SEED = 40
WHEEL_SLOT, MORTAR_SLOT = 0, 2
TUBE_BONE = 4
TUBE_FOOT = np.array([-1.04, 0.05, 0.48])
TUBE_AXIS = np.array([0.434, 0.009, 0.901]) / np.linalg.norm([0.434, 0.009, 0.901])
TUBE_RADIUS = 0.085
RING_ATS = [0.29, 1.44]
RING_WIDTH = 0.035
PLATE_CENTRE = np.array([-1.02, 0.05])
MEDALS = [((-1.43, 0.17, 0.55), 0.32)]
BLEED = 2  # texels a mark keeps away from any texel another surface samples
WHEEL_MARGIN = 4  # texels red bars and marks keep away from wheel texels (mips 2-4 at RTS distance)


class ExactRaster:
    """Every texel every triangle of the part rasterises (same rule as twcamo.bake), with its 3D point and area."""

    def __init__(self, part):
        tris = np.load(os.path.join(tc.folder(part), "tris.npz"))
        self.positions, self.uvs = tris["positions"], tris["uvs"]
        self.materials, self.bones = tris["materials"], tris["bones"][:, 0]
        self.normals = -tris["normals"]  # stored normals are inverted
        p = self.positions
        self.areas = np.linalg.norm(np.cross(p[:, 1] - p[:, 0], p[:, 2] - p[:, 0]), axis=1) * 0.5
        tri, flat, points, weight = [], [], [], []
        for index in range(len(p)):
            ys, xs, w = tc._raster(self.uvs[index] * N)
            if ys is None:
                continue
            tri.append(np.full(len(ys), index, np.int32))
            flat.append((ys * N + xs).astype(np.int32))
            points.append((w @ p[index]).astype(np.float32))
            weight.append(np.full(len(ys), self.areas[index] / len(ys), np.float32))
        self.tri, self.flat = np.concatenate(tri), np.concatenate(flat)
        self.points, self.weight = np.concatenate(points), np.concatenate(weight)
        self.slot = self.materials[self.tri]
        self.wheel_texels = self.texels(self.slot == WHEEL_SLOT)
        self.mortar_texels = self.texels(self.slot == MORTAR_SLOT)
        self.near_wheel_texels = ndimage.binary_dilation(self.wheel_texels.reshape(N, N),
                                                         iterations=WHEEL_MARGIN).ravel()

    def texels(self, entries):
        flags = np.zeros(N * N, bool)
        flags[self.flat[entries]] = True
        return flags

    def seen_outside(self, intended):
        """Texels (N*N flags) some surface outside `intended` (entries -> bool) samples, grown by BLEED texels."""
        seen = self.texels(~intended)
        return ndimage.binary_dilation(seen.reshape(N, N), iterations=BLEED).ravel()

    def tube_entries(self):
        rel = self.points - TUBE_FOOT
        along = rel @ TUBE_AXIS
        off_axis = np.linalg.norm(rel - np.outer(along, TUBE_AXIS), axis=1)
        on_tube = (self.slot == MORTAR_SLOT) & (self.bones[self.tri] == TUBE_BONE) & (off_axis < TUBE_RADIUS)
        return on_tube, along

    def plate_top_entries(self):
        p = self.points
        return (self.slot == MORTAR_SLOT) & (self.normals[self.tri, 2] > 0.85) & (p[:, 2] > 0.52) & \
            (p[:, 2] < 0.6) & (np.hypot(p[:, 0] - PLATE_CENTRE[0], p[:, 1] - PLATE_CENTRE[1]) < 0.62)

    def leak_report(self, marks):
        """marks: {name: (N*N texel flags, intended entries)}. Same line format as twcamo plus the area on wheels."""
        ok = True
        for name, (flags, intended) in marks.items():
            on = flags[self.flat]
            stray = on & ~intended
            shown, lost = self.weight[on].sum(), self.weight[stray].sum()
            wheels = self.weight[on & (self.slot == WHEEL_SLOT)].sum()
            print(f"leak {name}: shows on {shown:.3f} m2, {lost:.3f} m2 outside its spot, {wheels:.3f} m2 on wheels")
            if lost > 0.02 * max(shown, 1e-9):
                ok = False
                cells, inverse = np.unique(np.round(self.points[stray] / 0.3) * 0.3, axis=0, return_inverse=True)
                totals = np.bincount(inverse.ravel(), self.weight[stray])
                for i in np.argsort(-totals)[:8]:
                    print(f"   stray {totals[i]:.4f} m2 near {np.round(cells[i], 1).tolist()}")
        return ok


def mortar_first_geometry(canvas, raster):
    """Canvas positions/normals from the biggest mortar triangle on each texel; wheel ones only where no mortar
    triangle samples it. Normals un-inverted."""
    pos, nrm = canvas.pos.copy(), -canvas.nrm
    for slot in (WHEEL_SLOT, MORTAR_SLOT):
        entries = np.flatnonzero(raster.slot == slot)
        entries = entries[np.argsort(raster.areas[raster.tri[entries]], kind="stable")]  # biggest written last
        index = canvas.texel_index.ravel()[raster.flat[entries]]
        keep = index >= 0
        pos[index[keep]] = raster.points[entries[keep]]
        nrm[index[keep]] = raster.normals[raster.tri[entries[keep]]]
    canvas.pos, canvas.nrm = pos, nrm


def quiet_rangkeile(canvas, scale):
    """Rangkeile's splinter layer only: dark grey with black splinters, no red bars and no light plate edges."""
    layer = np.empty((canvas.count, 3), np.float32)
    layer[:] = DARK
    splinters, _ = canvas.voronoi(0.28 * scale, SEED + 3, stretch=(1.6, 1.0, 1.0))
    layer[canvas.choose(splinters, [1 - 0.24, 0.24], SEED + 4) == 1] = BLACK
    return layer


def finish_keeping(canvas, layer, name, keep_original, wear=0.5, grime=0.35):
    """twcamo.Canvas.finish, but texels in keep_original (canvas index flags) get the original texture back before
    the gutter is grown, so no camo fringe shows round them."""
    z = canvas.pos[:, 2]
    low = tc.smoothstep(0.9, 0.25, z)
    under = tc.smoothstep(0.0, -0.8, canvas.nrm[:, 2])
    shade = (1 - grime * 0.55 * low) * (1 - 0.3 * under)
    chips = tc.smoothstep(0.74, 0.8, canvas.noise(0.06, 91, 3)) * wear
    colour = layer * shade[:, None] * (0.6 + 0.4 * canvas.detail[:, None])
    colour = colour * (1 - chips[:, None]) + tc.CHIP * 0.8 * chips[:, None]
    dust = tc.smoothstep(0.55, 0.85, canvas.noise(0.5, 92, 3)) * low * grime
    colour = colour * (1 - dust[:, None]) + np.array([0.33, 0.30, 0.26]) * dust[:, None]
    out = canvas.atlas.copy()
    painted = ~keep_original
    out[canvas.ys[painted], canvas.xs[painted], :3] = np.clip(colour[painted], 0, 1)
    camo = np.zeros((N, N), bool)
    camo[canvas.ys[painted], canvas.xs[painted]] = True
    grown = ndimage.binary_dilation(camo, iterations=4) & ~canvas.used
    _, (iy, ix) = ndimage.distance_transform_edt(~camo, return_indices=True)
    out[grown, :3] = out[iy[grown], ix[grown], :3]
    path = os.path.join(canvas.folder, "out", name + ".png")
    Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(path)
    return path


def paint(canvas, raster):
    texel_flat = canvas.ys * N + canvas.xs
    wheel = raster.wheel_texels[texel_flat]
    near_wheel = raster.near_wheel_texels[texel_flat]
    layer = canvas.rangkeile(seed=SEED, scale=RANGKEILE_SCALE)
    if SHARED_MODE == "quiet":
        layer[near_wheel] = quiet_rangkeile(canvas, RANGKEILE_SCALE)[near_wheel]
    on_tube, along = raster.tube_entries()
    tube = raster.texels(on_tube)[texel_flat]
    layer[tube] = DARK * 0.7
    marks = {}
    for at in RING_ATS:
        intended = on_tube & (np.abs(along - at) < 0.06)
        allowed = ~raster.seen_outside(intended)[texel_flat] & ~near_wheel
        band = np.zeros(canvas.count, np.float32)
        rel = canvas.pos - TUBE_FOOT
        a = rel @ TUBE_AXIS
        off_axis = np.linalg.norm(rel - np.outer(a, TUBE_AXIS), axis=1)
        band[:] = tc.smoothstep(RING_WIDTH / 2 + 0.004, RING_WIDTH / 2 - 0.004, np.abs(a - at)) * \
            (off_axis < TUBE_RADIUS) * tube * allowed
        layer[:] = layer * (1 - band[:, None]) + GOLD * band[:, None]
        flags = np.zeros(N * N, bool)
        flags[texel_flat[band > 0.02]] = True
        marks[f"ring {at:.2f}"] = (flags, intended)
    plate_top = raster.plate_top_entries()
    medal = tc.iron_cross_medal(512)
    for number, (centre, size) in enumerate(MEDALS):
        near = plate_top & (np.hypot(raster.points[:, 0] - centre[0], raster.points[:, 1] - centre[1]) < size / 2 + 0.03)
        allowed = ~raster.seen_outside(near)[texel_flat] & ~near_wheel
        changed = canvas.stamp(layer, medal, centre, (0, 0, 1), (1, 0, 0), size, max_offset=0.03, min_facing=0.85,
                               mask=allowed)
        flags = np.zeros(N * N, bool)
        flags[texel_flat[changed]] = True
        marks[f"medal {number + 1}"] = (flags, near)
        print(f"medal {number + 1} at {centre}, {size} m: {changed.sum()} texels")
    keep_original = wheel if SHARED_MODE == "original" else np.zeros(canvas.count, bool)
    return layer, marks, keep_original


def check_wheel_red(path, raster):
    """Reads the written PNG back: texels within WHEEL_MARGIN of a wheel texel that the shader would key as team red
    (renderer rule) or that are gold (rings, medal rims)."""
    texture = tc.load_texture(path).reshape(-1, 3)
    keyed = np.abs(texture - RED).sum(1) < 0.2
    gold = np.abs(texture - GOLD).sum(1) < 0.25
    near = raster.near_wheel_texels
    print(f"near wheel texels: team red {(keyed & near).sum()}, gold {(gold & near).sum()} "
          f"(red texels in total {keyed.sum()}, gold {gold.sum()})")


def previews(path, folder):
    carriage = os.path.join(tc.folder(CARRIAGE), "out", "EisernesKreuz.png")
    if not os.path.exists(carriage):
        carriage = os.path.join(tc.folder(CARRIAGE), "out", "Z_Debug.png")
    print("carriage texture:", carriage)
    textures = [tc.load_texture(path), tc.load_texture(carriage)]
    renderer = tc.Renderer([PART, CARRIAGE])
    out = os.path.join(folder, "out")
    if SHARED_MODE == "original":
        renderer.render(textures, size=700).save(os.path.join(out, NAME + "_sharedOriginal_preview.png"))
        return
    renderer.render(textures, size=700).save(os.path.join(out, "preview_rts.png"))
    renderer.render(textures, yaw_deg=90, pitch_deg=-20, size=700).save(os.path.join(out, "preview_side.png"))
    renderer.render(textures, size=700, team=(0.02, 0.1, 0.8)).save(os.path.join(out, "preview_rts_blue.png"))


def main():
    canvas = tc.Canvas(PART)
    raster = ExactRaster(PART)
    shared = raster.wheel_texels & raster.mortar_texels
    print(f"texels: wheels {raster.wheel_texels.sum()}, mortar {raster.mortar_texels.sum()}, shared {shared.sum()}")
    mortar_first_geometry(canvas, raster)
    layer, marks, keep_original = paint(canvas, raster)
    raster.leak_report(marks)
    name = NAME if SHARED_MODE == "quiet" else NAME + "_sharedOriginal"
    path = finish_keeping(canvas, layer, name, keep_original)
    check_wheel_red(path, raster)
    previews(path, canvas.folder)
    if SHARED_MODE == "original":
        os.remove(path)  # comparison only; keep just its preview
    print("written", path)


if __name__ == "__main__":
    main()
