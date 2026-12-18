"""Eisernes Kreuz veterancy camo drafts for the German Panzerschreck and Puppchen pits (SK_GerPanzerschreckPit_Gun,
SK_GerPuppchenPit_Gun). Both guns use M_GerSmallPit_Gun: a copy of the infantry weapon material on the shared German
infantry weapon atlas (T_Ger_InfWeapons_Base_atlas, 2048). Each gun gets its own copy of that atlas; the shared atlas
is never changed. Only the sand-yellow paint changes: the crates, wood, rockets, rubber and steel keep their texels.

  * Panzerschreck: the tube and the blast shield have their own UV islands in the atlas that nothing else on the mesh
    samples (exact UV raster sampling; the rear of the tube shares some), so it takes the full design: Rangkeile
    (scale 0.45: the tube is 6 cm thick), two gold rings near the muzzle and an iron cross medal on both faces of the blast shield, below the
    tube where the shield is flat and free.
  * Puppchen: every yellow face samples one palette swatch (one 470 x 470 texel island used by all of them), so the
    paint cannot vary over the gun and nothing can sit in one place. Two drafts:
      PlainDark      - the swatch repainted in the camo's dark grey (with the swatch's own fine detail);
      SwatchSplinter - Rangkeile painted across the swatch in 2D: each face shows the slice its UVs cover, so the gun
                       gets irregular dark, black and red patches (not the wedges of the other guns) and no marks.

Usage (from Source/Tools/TeamWeaponCamo): python make_SmallPit_vet.py
Writes weapons/<Part>/out/<draft>.png and preview_<draft>.png.
"""
import os

import numpy as np
from PIL import Image
from scipy import ndimage

import make_pak_vet as mp
import twcamo as tw
from twcamo import BLACK, DARK, GOLD, RED

SCALE = 0.45
# Panzerschreck tube (metres; X runs to the muzzle at 1.38).
TUBE_POINT = (1.15, 0.177, 1.612)
TUBE_DIR = (1.0, 0.0, 0.0)
TUBE_RADIUS = 0.075
RINGS = [1.12, 1.22]
SHIELD_MEDALS = [
    dict(name="cross shield front", centre=(0.87, 0.04, 1.48), normal=(1.0, 0.0, 0.0), size=0.26),
    dict(name="cross shield back", centre=(0.86, 0.04, 1.48), normal=(-1.0, 0.0, 0.0), size=0.26),
]


def yellow_paint(colour):
    """The sand-yellow paint swatches (sRGB about 185 159 99 and 154 132 81) and nothing else on the atlas."""
    r, g, b = colour[:, 0], colour[:, 1], colour[:, 2]
    return (r > 0.5) & (g > 0.42) & (b < 0.45) & (r - b > 0.18) & (g - b > 0.12)


def keep_other_texels(png, canvas, painted):
    """Copies the original atlas back over every texel that is not yellow paint (the finish shades all used texels)."""
    image = np.zeros((tw.N, tw.N), bool)
    image[canvas.ys[painted], canvas.xs[painted]] = True
    original = canvas.atlas[..., :3]
    image = ndimage.binary_dilation(image, iterations=3) & yellow_paint(original.reshape(-1, 3)).reshape(tw.N, tw.N)
    out = np.asarray(Image.open(png).convert("RGBA")).astype(np.float32) / 255.0
    out[~image, :3] = original[~image]
    Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(png)


def panzerschreck(log):
    canvas = mp.prepare_canvas("Panzerschreck")
    painted = yellow_paint(canvas.atlas[canvas.ys, canvas.xs, :3])
    original = canvas.atlas[canvas.ys, canvas.xs, :3].astype(np.float32)
    layer = canvas.rangkeile(seed=40, scale=SCALE)
    layer[~painted] = original[~painted]
    marks = {}
    gun = dict(axis_point=TUBE_POINT, axis_dir=TUBE_DIR, tube_radius=TUBE_RADIUS, gunmetal=[])
    for x in RINGS:
        intended = mp.ring_spot(gun, x)
        mask = ~mp.grow(canvas, canvas.texels_seen_outside(intended)) & painted
        changed = canvas.ring(layer, GOLD, TUBE_POINT, TUBE_DIR, TUBE_RADIUS, x - TUBE_POINT[0], mp.RING_WIDTH,
                              mask=mask)
        marks[f"ring x {x:.2f}"] = (changed, intended)
    medal = tw.iron_cross_medal()
    for spec in SHIELD_MEDALS:
        normal = mp.unit(spec["normal"])
        centre = mp.snap_to_plate(canvas, np.asarray(spec["centre"], np.float64), normal, spec["size"])
        intended = mp.medal_spot(canvas, centre, normal, spec["size"])
        mask = ~mp.grow(canvas, canvas.texels_seen_outside(intended)) & painted
        changed = canvas.stamp(layer, medal, centre, normal, (0, 0, 1), spec["size"], max_offset=0.04,
                               min_facing=0.8, mask=mask)
        whole = mp.medal_wholeness(canvas, changed, centre, normal, spec["size"])
        marks[spec["name"]] = (changed, intended)
        log(f"Panzerschreck {spec['name']}: centre {np.round(centre, 3).tolist()}, whole {whole * 100:.1f} %")
    leak, worst = mp.leak_lines(canvas, marks)
    for line in leak:
        log("Panzerschreck " + line)
    log(f"Panzerschreck worst stray share {worst * 100:.2f} %")
    png = canvas.finish(layer, "EisernesKreuz")
    keep_other_texels(png, canvas, painted)
    return {"EisernesKreuz": png}


def puppchen(log):
    pngs = {}
    canvas = tw.Canvas("Puppchen")
    canvas.nrm = -canvas.nrm  # tris.npz normals point into the mesh
    colour = canvas.atlas[canvas.ys, canvas.xs, :3].astype(np.float32)
    painted = yellow_paint(colour)
    log(f"Puppchen yellow texels {painted.sum()}, shared {canvas.shared[painted].mean() * 100:.0f} %")
    plain = colour.copy()
    plain[painted] = DARK
    pngs["PlainDark"] = canvas.finish(plain, "PlainDark", wear=0.25, grime=0.2)
    keep_other_texels(pngs["PlainDark"], canvas, painted)
    # 2D Rangkeile across the swatch: rotate the texel grid so the bars run diagonally, as on the other guns.
    swatch = colour.copy()
    u = (canvas.xs * 0.8 + canvas.ys * 0.6) / 140.0
    v = (canvas.ys * 0.8 - canvas.xs * 0.6) / 90.0
    cells = (np.floor(u) * 7 + np.floor(v) * 13) % 5
    swatch[painted] = DARK
    swatch[painted & (cells == 1)] = BLACK
    bars = painted & (cells == 3) & ((u * 3) % 1 < 0.45)
    swatch[bars] = RED
    pngs["SwatchSplinter"] = canvas.finish(swatch, "SwatchSplinter", wear=0.25, grime=0.2)
    keep_other_texels(pngs["SwatchSplinter"], canvas, painted)
    return pngs


def previews(part, pngs, extent=None, centre=None):
    renderer = tw.Renderer(part)
    original = tw.load_texture(tw.load_config(part)["texture_png"])
    for name, png in list(pngs.items()) + [("Original", None)]:
        texture = original if png is None else tw.load_texture(png)
        sheet = Image.new("RGB", (1050, 350))
        views = [(70, -62, None), (250, -62, None), (90, -15, (0, 0, 0))]
        for index, (yaw, pitch, team) in enumerate(views):
            team = (0.02, 0.1, 0.8) if index == 1 else None
            view = renderer.render(texture, yaw_deg=yaw, pitch_deg=pitch, size=350, extent=extent, centre=centre,
                                   team=team)
            sheet.paste(view, (index * 350, 0))
        sheet.save(os.path.join(tw.folder(part), "out", f"preview_{name}.png"))


def run():
    lines = []

    def log(message):
        print(message)
        lines.append(message)

    schreck = panzerschreck(log)
    pupp = puppchen(log)
    previews("Panzerschreck", schreck, extent=2.0, centre=(0.5, 0.05, 1.3))
    previews("Puppchen", pupp)
    with open(os.path.join(tw.folder("Panzerschreck"), "notes.md"), "w", encoding="utf-8") as handle:
        handle.write("# Small pit guns: veterancy camo drafts\n\nScript: `Source/Tools/TeamWeaponCamo/make_SmallPit_vet.py`"
                     "\n\n" + "\n".join(f"- {line}" for line in lines) + "\n")


if __name__ == "__main__":
    run()
