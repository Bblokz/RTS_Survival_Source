"""Eisernes Kreuz veterancy camo for the Flak 88 of the German Flak 88 pit and Flak 88 bunker (SK_GerFlak88Pit_Gun,
the old embedded Flak 88 model with its own two textures, so the Flak 88 team weapon camo cannot be reused).

Same family as the team weapon guns (make_pak_vet.py): Rangkeile base (seed 40), gunmetal barrel tube, two gold kill
rings on the barrel, one iron cross medal on each side of the gun.

Why the marks sit where they do (found with exact UV raster sampling, see make_pak_vet.exact_samples()):
  * Flak88Pit_01 (M_Flak88_01) holds the cross base and the barrel. The barrel tube (x 1.2-3.8 m) samples texels no
    other surface uses along its whole length. The original texture already has white rings at x 1.70-2.00; the
    gunmetal tube paints over them and two gold rings sit further forward at x 2.40 and 2.54.
  * Flak88Pit_02 (M_Flak88_02) holds the upper carriage and the cradle. This mount has no shield; the carriage's outer
    side plates (y = +-0.32 m, traversing with the gun) are the largest flat faces with unshared texels. Their lower
    middle (0.55 m free around z 1.19) hides behind the fuze-setter boxes, so one 0.32 m medal sits on each upper cheek
    at (-0.22, 0.32, 1.55) and (-0.30, -0.32, 1.50), above the boxes and below the cradle (a position search found this the most whole on
    the +Y side; further back or larger loses texels another surface also samples). Both are on the carriage bone.
  * The base arm tops were tried: the +Y arm shares its texels with the -Y arm, and the others leave room for 0.26 m
    medals at most, too small to read from the RTS camera.

Usage (from Source/Tools/TeamWeaponCamo): python make_Flak88Pit_vet.py
Writes weapons/Flak88Pit_0x/out/EisernesKreuz.png, preview_*.png in Flak88Pit_01/out and weapons/Flak88Pit_01/notes.md.
"""
import os

import numpy as np
from PIL import Image

import make_pak_vet as mp
import twcamo as tw
from twcamo import DARK, GOLD

NAME = "EisernesKreuz"
SCALE = 0.9
AXIS_POINT = (1.75, -0.003, 1.737)
AXIS_DIR = (1.0, 0.0, 0.0)
# (x from, x to, radius): the tube from the cradle front to the muzzle (it tapers from 0.14 to 0.08 m).
GUNMETAL = [(1.37, 3.85, 0.16)]
TUBE_RADIUS = 0.14
RINGS = [2.40, 2.54]
MEDALS = [
    dict(name="cross +Y carriage cheek", centre=(-0.22, 0.32, 1.55), normal=(0.0, 1.0, 0.0), size=0.32),
    dict(name="cross -Y carriage cheek", centre=(-0.30, -0.32, 1.50), normal=(0.0, -1.0, 0.0), size=0.32),
]
GUN = dict(axis_point=AXIS_POINT, axis_dir=AXIS_DIR, tube_radius=TUBE_RADIUS, gunmetal=GUNMETAL)


def paint_barrel_part(canvas, log):
    layer = canvas.rangkeile(seed=40, scale=SCALE)
    marks = {}
    for x0, x1, radius in GUNMETAL:
        a0, a1 = mp.along_of_x(GUN, x0), mp.along_of_x(GUN, x1)
        canvas.ring(layer, DARK * 0.7, AXIS_POINT, AXIS_DIR, radius, (a0 + a1) / 2, a1 - a0)
    for x in RINGS:
        intended = mp.ring_spot(GUN, x)
        mask = ~mp.grow(canvas, canvas.texels_seen_outside(intended))
        # The tube tapers: paint just outside its radius at this x.
        radius = 0.14 - (x - 1.37) * (0.14 - 0.08) / (3.8 - 1.37) + 0.015
        changed = canvas.ring(layer, GOLD, AXIS_POINT, AXIS_DIR, radius, mp.along_of_x(GUN, x), mp.RING_WIDTH,
                              mask=mask)
        marks[f"ring x {x:.2f}"] = (changed, intended)
    log(f"rings at x {RINGS}")
    return layer, marks


def paint_carriage_part(canvas, log):
    layer = canvas.rangkeile(seed=40, scale=SCALE)
    marks = {}
    medal = tw.iron_cross_medal()
    for spec in MEDALS:
        normal = mp.unit(spec["normal"])
        centre = mp.snap_to_plate(canvas, np.asarray(spec["centre"], np.float64), normal, spec["size"])
        spec["snapped"] = centre
        intended = mp.medal_spot(canvas, centre, normal, spec["size"])
        mask = ~mp.grow(canvas, canvas.texels_seen_outside(intended))
        changed = canvas.stamp(layer, medal, centre, normal, (0, 0, 1), spec["size"], max_offset=0.05,
                               min_facing=0.8, mask=mask)
        spec["whole"] = mp.medal_wholeness(canvas, changed, centre, normal, spec["size"])
        spec["camera_dot"] = float(normal @ mp.CAMERA_FORWARD)
        marks[spec["name"]] = (changed, intended)
        log(f"{spec['name']}: centre {np.round(centre, 3).tolist()}, whole {spec['whole'] * 100:.1f} %, "
            f"camera dot {spec['camera_dot']:+.2f}")
    return layer, marks


def previews(pngs):
    out = os.path.join(tw.folder("Flak88Pit_01"), "out")
    textures = [tw.load_texture(png) for png in pngs]
    renderer = tw.Renderer(["Flak88Pit_01", "Flak88Pit_02"])
    renderer.render(textures, size=700).save(os.path.join(out, "preview_rts.png"))
    renderer.render(textures, yaw_deg=90, pitch_deg=-20, size=700).save(os.path.join(out, "preview_side.png"))
    renderer.render(textures, size=700, team=(0.02, 0.1, 0.8)).save(os.path.join(out, "preview_rts_blue.png"))
    sheet = Image.new("RGB", (700, 700))
    for index, yaw in enumerate([70, 160, 250, 340]):
        view = renderer.render(textures, yaw_deg=yaw, pitch_deg=-62, size=350, extent=4.2, centre=(0.6, 0, 1.2))
        sheet.paste(view, ((index % 2) * 350, (index // 2) * 350))
    sheet.save(os.path.join(out, "preview_headings.png"))


def run():
    lines = []

    def log(message):
        print(message)
        lines.append(message)

    pngs, worst_all, leak_all = [], 0.0, []
    for part, painter in (("Flak88Pit_01", paint_barrel_part), ("Flak88Pit_02", paint_carriage_part)):
        canvas = mp.prepare_canvas(part)
        layer, marks = painter(canvas, log)
        leak, worst = mp.leak_lines(canvas, marks)
        leak_all += [f"{part}: {line}" for line in leak]
        worst_all = max(worst_all, worst)
        pngs.append(canvas.finish(layer, NAME))
    for line in leak_all:
        print(line)
    print(f"worst stray share {worst_all * 100:.2f} %")
    previews(pngs)
    notes = ["# Flak 88 pit gun: Eisernes Kreuz veterancy camo", "",
             "Script: `Source/Tools/TeamWeaponCamo/make_Flak88Pit_vet.py`. Outputs: "
             "`Flak88Pit_01/out/EisernesKreuz.png` (M_Flak88_01: base + barrel) and "
             "`Flak88Pit_02/out/EisernesKreuz.png` (M_Flak88_02: carriage + cradle), 2048 each "
             "(the sources are 4096).", "", "## Marks (metres; X towards the muzzle, Y right, Z up)", ""] + \
            [f"- {line}" for line in lines] + [
             f"- Gunmetal tube x {GUNMETAL[0][0]}-{GUNMETAL[0][1]} (paints over the old white rings at x 1.70-2.00).",
             f"- Rangkeile base: seed 40, scale {SCALE}.", "", "## Leak report", "", "```"] + leak_all + [
             "```", "", f"Worst mark: {worst_all * 100:.2f} % of its area outside its spot.", ""]
    with open(os.path.join(tw.folder("Flak88Pit_01"), "notes.md"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(notes))
    print("written", pngs)


if __name__ == "__main__":
    run()
