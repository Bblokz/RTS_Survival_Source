"""Eisernes Kreuz veterancy camo for the Pak 40 and Pak 38 team weapons (same family as the Flak 88 F2 final).

Per gun: Rangkeile base (seed 40, smaller scale than the Flak 88), gunmetal barrel from where the tube leaves the
cradle to the muzzle brake, two gold kill rings in the barrel's forward third, and one iron cross medal on the front
of each shield half, either side of the barrel.

Why the marks sit where they do (found with an exact UV raster of every triangle, see exact_samples()):
  * The barrel tubes of both guns use texels no other surface samples along their whole length, so the rings were
    placed by look: the same relative spot on both guns (about 73 % and 82 % of the way from the cradle to the
    muzzle brake), 12 cm apart on the Pak 40 and 10 cm on the Pak 38.
  * Pak 40: the shield is two flat wings in a V (normals about +-45 deg yaw, tilted 17 deg up). From the RTS camera
    (yaw 70, pitch -62) the -Y wing front faces the camera at the default heading and the +Y wing front when the gun
    is turned the other way, so one medal sits on each wing front. The -Y wing has the sight port in its upper inner
    corner, which limits the medal to 0.38 m; the +Y wing gets the same size at the mirrored spot. The crew-side
    faces of the shield are left plain: from the steep RTS camera they face the ground.
  * Pak 38: the upper shield is sloped 41 deg back, so its front faces the camera at almost any heading. Its flat
    parts either side of the barrel are only about 0.35 m wide, so the medals are 0.34 m (below the brief's 0.35 m).
    The -Y half's sight port sits above and outside its medal.
  * Front and back faces of each shield plate are only 2-3 cm apart, so the "intended spot" tests also check the
    sample normal: a mark showing on the crew side would count as a leak.

Toolkit quirks handled here (not in twcamo.py, which is shared):
  * tris.npz / maps.npz normals point INTO the mesh (Unreal's left-handed winding with a right-handed cross product;
    n . radial is -0.99 on both barrel tubes). The canvas normals are flipped here so stamp() faces the right side
    and finish() darkens undersides, not tops.
  * Canvas.sample_mesh() samples triangles on a 24-step barycentric grid, which leaves 5 cm gaps along the long
    barrel triangles, so it is replaced by exact_samples(): every texel each triangle covers, plus a coarse grid.
  * Leaky texels are grown by 2 texels in texture space before masking, against bilinear and mip bleed.

Usage (from Source/Tools/TeamWeaponCamo): python make_pak_vet.py [Pak40] [Pak38]
Writes weapons/<Part>/out/EisernesKreuz.png, preview_rts.png, preview_side.png, preview_rts_blue.png,
preview_headings.png and weapons/<Part>/notes.md.
"""
import contextlib
import io
import os
import sys

import numpy as np
from PIL import Image
from scipy import ndimage

import twcamo as tw
from twcamo import DARK, GOLD

NAME = "EisernesKreuz"
RING_WIDTH = 0.035
LEAK_GROW_TEXELS = 2
CAMERA_FORWARD = np.array([np.cos(np.radians(-62)) * np.cos(np.radians(70)),
                           np.cos(np.radians(-62)) * np.sin(np.radians(70)), np.sin(np.radians(-62))])

GUNS = {
    "Pak40": dict(
        scale=0.7,
        axis_point=(1.423, -0.0411, 0.9328), axis_dir=(0.9998, -0.0175, 0.0038),
        # (x from, x to, radius): the tube, the muzzle brake, then the cradle sleeve in front of the shield.
        gunmetal=[(0.66, 2.03, 0.066), (2.0, 2.52, 0.16), (0.3, 0.68, 0.14)],
        tube=(0.66, 2.03), tube_radius=0.062,
        rings=[1.66, 1.78],
        medals=[
            dict(name="cross -Y wing", centre=(0.12, -0.49, 0.675), normal=(0.67, -0.69, 0.27), size=0.38),
            dict(name="cross +Y wing", centre=(0.11, 0.46, 0.70), normal=(0.69, 0.66, 0.30), size=0.38),
        ],
        stamp_offset=0.04, stamp_facing=0.8,
        doubts=[
            "At yaw 340 (gun pointing away from the camera) no medal shows; at the default yaw 70 only the -Y medal "
            "shows, foreshortened. The crew-side shield faces point at the ground, so medals there would not help.",
            "The +Y wing could take a 0.5 m medal; it is kept at 0.38 m to match the -Y wing, whose sight port "
            "limits it.",
        ]),
    "Pak38": dict(
        scale=0.62,
        axis_point=(1.0949, -0.0211, 0.8239), axis_dir=(1.0, 0.0, 0.0),
        gunmetal=[(0.5, 1.68, 0.07), (1.5, 2.02, 0.10), (0.2, 0.52, 0.14)],
        tube=(0.5, 1.5), tube_radius=0.062,
        rings=[1.22, 1.32],
        medals=[
            dict(name="cross -Y shield", centre=(0.08, -0.27, 0.70), normal=(0.75, 0.0, 0.66), size=0.34),
            dict(name="cross +Y shield", centre=(0.06, 0.255, 0.74), normal=(0.75, 0.0, 0.66), size=0.34),
        ],
        stamp_offset=0.07, stamp_facing=0.6,
        doubts=[
            "Medals are 0.34 m, under the brief's 0.35 m: the flat shield faces either side of the barrel are only "
            "about 0.35-0.38 m wide.",
            "With seed 40 the shield gets almost no red bars, so the team colour on the shield is carried by the "
            "medals. At yaw 340 the medals are thin slivers (dot about -0.25).",
            "A short red collar stays on the barrel where it passes through the shield slot (x about 0.0-0.2, "
            "behind the gunmetal sleeve); widening the sleeve paint further would start darkening the shield.",
            "The -Y medal reports 94 % whole: the missing part is the bent flange at the barrel slot (faces 50-60 "
            "deg off the plate) plus 469 texels dropped as shared; the flat plate shows the whole medal.",
            "The wheels sit at the origin in the exported OBJ (bind pose), so the previews show no wheel in place "
            "and cannot show whether a wheel hides the lower edge of a medal. Check in game.",
        ]),
}


# --- exact sampling -------------------------------------------------------------------------------------------------
def exact_samples(canvas, grid=12):
    """Every texel each camo triangle covers (UV raster at texel centres, like twcamo.bake) plus a coarse barycentric
    grid so sub-texel triangles count too. Returns points, texel ids, area per sample, outward normals."""
    tris = np.load(os.path.join(canvas.folder, "tris.npz"))
    positions, uvs, normals = tris["positions"], tris["uvs"], -tris["normals"]
    steps = np.linspace(0, 1, grid)
    weights = np.array([(a, b, 1 - a - b) for a in steps for b in steps if a + b <= 1])
    points, ids, areas, sample_normals = [], [], [], []
    for index in range(len(positions)):
        ys, xs, w = tw._raster(uvs[index] * tw.N)
        texels = np.clip((weights @ uvs[index] * tw.N).astype(int), 0, tw.N - 1)
        if ys is None:
            ys, xs, w = texels[:, 1], texels[:, 0], weights
        else:
            ys = np.concatenate([ys, texels[:, 1]])
            xs = np.concatenate([xs, texels[:, 0]])
            w = np.concatenate([w, weights])
        p = positions[index]
        area = np.linalg.norm(np.cross(p[1] - p[0], p[2] - p[0])) * 0.5
        points.append(w @ p)
        ids.append(canvas.texel_index[ys, xs])
        areas.append(np.full(len(ys), area / len(ys)))
        sample_normals.append(np.repeat(normals[index][None], len(ys), 0))
    return (np.concatenate(points), np.concatenate(ids), np.concatenate(areas),
            np.concatenate(sample_normals).astype(np.float32))


def prepare_canvas(part):
    canvas = tw.Canvas(part)
    canvas.nrm = -canvas.nrm
    points, ids, areas, normals = exact_samples(canvas)
    canvas._samples = (points, ids, areas)
    canvas.sample_normals = normals
    return canvas


def grow(canvas, mask, texels=LEAK_GROW_TEXELS):
    image = np.zeros((tw.N, tw.N), bool)
    image[canvas.ys, canvas.xs] = mask
    image = ndimage.binary_dilation(image, iterations=texels)
    return image[canvas.ys, canvas.xs]


def unit(v):
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


# --- intended spots -------------------------------------------------------------------------------------------------
def barrel_coords(gun, points):
    point, direction = np.asarray(gun["axis_point"]), unit(gun["axis_dir"])
    rel = points - point
    along = rel @ direction
    off_axis = np.linalg.norm(rel - np.outer(along, direction), axis=1)
    return along, off_axis


def along_of_x(gun, x):
    return (x - gun["axis_point"][0]) / unit(gun["axis_dir"])[0]


def ring_spot(gun, x):
    at = along_of_x(gun, x)

    def intended(points):
        along, off_axis = barrel_coords(gun, points)
        return (off_axis < gun["tube_radius"] + 0.03) & (np.abs(along - at) < RING_WIDTH / 2 + 0.02)
    return intended


def medal_spot(canvas, centre, normal, size):
    """On the plate front around the medal: near its plane, inside its disc plus 4 cm, facing the same way (the
    plate's crew-side face is 2-3 cm behind and faces the other way)."""
    def intended(points):
        rel = points - centre
        depth = rel @ normal
        in_plane = np.linalg.norm(rel - np.outer(depth, normal), axis=1)
        near = (np.abs(depth) < 0.08) & (in_plane < size / 2 + 0.04)
        if points is canvas._samples[0]:
            near &= canvas.sample_normals @ normal > 0.5
        return near
    return intended


def snap_to_plate(canvas, centre, normal, size):
    """Moves the medal centre onto the plate front (median depth of front-facing samples under the disc)."""
    points, ids, _ = canvas._samples
    rel = points - centre
    depth = rel @ normal
    in_plane = np.linalg.norm(rel - np.outer(depth, normal), axis=1)
    under = (ids >= 0) & (np.abs(depth) < 0.1) & (in_plane < size / 2) & (canvas.sample_normals @ normal > 0.9)
    return centre + normal * float(np.median(depth[under]))


def medal_wholeness(canvas, changed, centre, normal, size):
    """Share of the plate front inside 95 % of the medal disc whose texel carries the medal (1.0 = shows whole)."""
    points, ids, areas = canvas._samples
    rel = points - centre
    depth = rel @ normal
    in_plane = np.linalg.norm(rel - np.outer(depth, normal), axis=1)
    disc = (ids >= 0) & (np.abs(depth) < 0.08) & (in_plane < size / 2 * 0.95) & \
           (canvas.sample_normals @ normal > 0.5)
    carried = disc & changed[np.maximum(ids, 0)]
    return areas[carried].sum() / max(areas[disc].sum(), 1e-9)


# --- painting -------------------------------------------------------------------------------------------------------
def paint(part, canvas, gun, log):
    layer = canvas.rangkeile(seed=40, scale=gun["scale"])
    marks = {}
    point, direction = gun["axis_point"], gun["axis_dir"]
    gunmetal = np.zeros(canvas.count, bool)
    for x0, x1, radius in gun["gunmetal"]:
        a0, a1 = along_of_x(gun, x0), along_of_x(gun, x1)
        gunmetal |= canvas.ring(layer, DARK * 0.7, point, direction, radius, (a0 + a1) / 2, a1 - a0)
    points, ids, areas = canvas._samples
    on = (ids >= 0) & gunmetal[np.maximum(ids, 0)]
    stray = on & ~_near_barrel(gun, points)
    on_shield = np.zeros_like(on)
    for spec in gun["medals"]:
        on_shield |= on & (canvas.sample_normals @ unit(spec["normal"]) > 0.9)
    log(f"gunmetal barrel: {areas[on].sum():.3f} m2, {areas[stray].sum():.4f} m2 off the barrel, "
        f"{areas[on_shield].sum():.4f} m2 on shield-front faces")

    rings = np.zeros(canvas.count, bool)
    for x in gun["rings"]:
        intended = ring_spot(gun, x)
        mask = ~grow(canvas, canvas.texels_seen_outside(intended))
        changed = canvas.ring(layer, GOLD, point, direction, gun["tube_radius"] + 0.01, along_of_x(gun, x),
                              RING_WIDTH, mask=mask)
        marks[f"ring x {x:.2f}"] = (changed, intended)
        rings |= changed

    medal = tw.iron_cross_medal()
    for spec in gun["medals"]:
        normal = unit(spec["normal"])
        centre = snap_to_plate(canvas, np.asarray(spec["centre"], np.float64), normal, spec["size"])
        spec["snapped"] = centre
        intended = medal_spot(canvas, centre, normal, spec["size"])
        mask = ~grow(canvas, canvas.texels_seen_outside(intended))
        changed = canvas.stamp(layer, medal, centre, normal, (0, 0, 1), spec["size"],
                               max_offset=gun["stamp_offset"], min_facing=gun["stamp_facing"], mask=mask)
        spec["whole"] = medal_wholeness(canvas, changed, centre, normal, spec["size"])
        spec["camera_dot"] = float(normal @ CAMERA_FORWARD)
        marks[spec["name"]] = (changed, intended)
    return layer, marks


def _near_barrel(gun, points):
    along, off_axis = barrel_coords(gun, points)
    x = gun["axis_point"][0] + along * unit(gun["axis_dir"])[0]
    start = min(segment[0] for segment in gun["gunmetal"])
    return (off_axis < 0.18) & (x > start - 0.03)


def leak_lines(canvas, marks):
    buffer = io.StringIO()
    with contextlib.redirect_stdout(buffer):
        canvas.leak_report(marks)
    points, ids, areas = canvas._samples
    worst = 0.0
    for mask, intended in marks.values():
        on = (ids >= 0) & mask[np.maximum(ids, 0)]
        shown, lost = areas[on].sum(), areas[on & ~intended(points)].sum()
        worst = max(worst, lost / max(shown, 1e-9))
    return buffer.getvalue().rstrip().splitlines(), worst


# --- previews -------------------------------------------------------------------------------------------------------
def previews(part, png):
    out = os.path.join(tw.folder(part), "out")
    texture = tw.load_texture(png)
    renderer = tw.Renderer(part)
    renderer.render(texture, size=700).save(os.path.join(out, "preview_rts.png"))
    renderer.render(texture, yaw_deg=90, pitch_deg=-20, size=700).save(os.path.join(out, "preview_side.png"))
    renderer.render(texture, size=700, team=(0.02, 0.1, 0.8)).save(os.path.join(out, "preview_rts_blue.png"))
    sheet = Image.new("RGB", (700, 700))
    for index, yaw in enumerate([70, 160, 250, 340]):
        view = renderer.render(texture, yaw_deg=yaw, pitch_deg=-62, size=350, extent=2.6, centre=(0.4, 0, 0.7))
        sheet.paste(view, ((index % 2) * 350, (index // 2) * 350))
    sheet.save(os.path.join(out, "preview_headings.png"))


def write_notes(part, gun, lines, leak, worst):
    marks = []
    for spec in gun["medals"]:
        c = np.round(spec["snapped"], 3).tolist()
        facing = "faces the camera" if spec["camera_dot"] < 0 else "faces away"
        marks.append(f"- {spec['name']}: {spec['size']:.2f} m iron cross medal centred at {c} m, plate normal "
                     f"{np.round(unit(spec['normal']), 2).tolist()}, upright (world Z projected on the plate). "
                     f"Shows whole on {spec['whole'] * 100:.1f} % of its disc; at the default RTS heading it "
                     f"{facing} (dot {spec['camera_dot']:+.2f}).")
    rings = ", ".join(f"x {x:.2f}" for x in gun["rings"])
    text = [f"# {part}: Eisernes Kreuz veterancy camo", "",
            f"Script: `Source/Tools/TeamWeaponCamo/make_pak_vet.py {part}`. Output: `out/{NAME}.png` (2048).", "",
            "## Marks (metres, tris.npz axes: X towards the muzzle, Y right, Z up)", ""] + marks + [
            f"- Gold kill rings: two {RING_WIDTH * 100:.1f} cm rings on the barrel tube at {rings} "
            f"(axis {np.round(gun['axis_point'], 3).tolist()} dir {np.round(unit(gun['axis_dir']), 4).tolist()}).",
            f"- Gunmetal barrel (DARK * 0.7): tube x {gun['gunmetal'][0][0]:.2f}-{gun['gunmetal'][0][1]:.2f} "
            f"(r < {gun['gunmetal'][0][2]:.3f}), muzzle brake x {gun['gunmetal'][1][0]:.2f}-"
            f"{gun['gunmetal'][1][1]:.2f} (r < {gun['gunmetal'][1][2]:.2f}), cradle sleeve x "
            f"{gun['gunmetal'][2][0]:.2f}-{gun['gunmetal'][2][1]:.2f} (r < {gun['gunmetal'][2][2]:.3f}).",
            f"- Rangkeile base: seed 40, scale {gun['scale']:.2f}.", "",
            "## Leak report (exact UV raster sampling; spot tests include the sample normal)", "", "```"] + \
           lines + ["```", "", f"Worst mark: {worst * 100:.2f} % of its area outside its spot.", ""] + leak + [
            "", "## Doubtful / check in game", ""] + [f"- {d}" for d in gun["doubts"]] + [
            "- tris.npz/maps.npz normals point into the mesh; this script flips them. Other parts painted with "
            "twcamo.Canvas as is get stamp() facing and finish() shading on the wrong side.",
            "- Previews come from twcamo.Renderer, which uses a right-handed screen basis on Unreal (left-handed) "
            "positions (screen right is -Y looking along +X; Unreal's is +Y), so they are mirror images of the "
            "in-game view. The medals are symmetric, so this does not change the look.",
            "- No triangle has UVs outside 0..1, so the clamped raster used for the leak check misses no wrapped "
            "texels. Mirrored left/right UV twins would show up as leaks here (exact positions, not |y|); none do.",
            "- Leak checks cover LOD0 only (the exported triangles). Check that lower LODs at RTS distance keep the "
            "marks clean.",
            "- `preview_headings.png`: RTS pitch at yaw 70, 160 (top) and 250, 340 (bottom), zoomed on the shield.",
            ""]
    with open(os.path.join(tw.folder(part), "notes.md"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(text))


def run(part):
    gun = GUNS[part]
    log_lines = []

    def log(message):
        print(message)
        log_lines.append(message)

    canvas = prepare_canvas(part)
    layer, marks = paint(part, canvas, gun, log)
    lines, worst = leak_lines(canvas, marks)
    for line in lines:
        print(line)
    for spec in gun["medals"]:
        log(f"{spec['name']}: centre {np.round(spec['snapped'], 3).tolist()}, whole {spec['whole'] * 100:.1f} %, "
            f"camera dot {spec['camera_dot']:+.2f}")
    print(f"worst stray share {worst * 100:.2f} %")
    png = canvas.finish(layer, NAME)
    previews(part, png)
    write_notes(part, gun, lines, log_lines, worst)
    print("written", png)


if __name__ == "__main__":
    for name in sys.argv[1:] or list(GUNS):
        run(name)
