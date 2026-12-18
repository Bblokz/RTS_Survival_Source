"""Eisernes Kreuz veterancy camo for the Flakvierling bunker's quad 20 mm (SK_Flak4_20mm).

The mesh came with two untextured kit materials, so both camo textures are new full-UV textures:
  * Flakvierling_Barrels (slot 1, M_Metall_Barrel_Grey): the four guns, their cradles, the elevating disc and the
    curved side shields. Its UVs are almost all unique (90 % of texels are sampled by one surface only), so it gets
    the same 3D treatment as the team weapon guns: Rangkeile (seed 40, scale 0.7, like the Flak 37), gunmetal
    barrels, two gold kill rings near each muzzle (all four barrels) and an Iron Cross medal on the outer face of
    each cradle (y = +-0.40 m, facing out, the largest unshared flat faces that face sideways).
  * Flakvierling_Mount (slot 0, Building_03_HP_Glass_M): the base ring, pedestal, shields and seats. Its UVs overlap
    heavily (half its texels are sampled by surfaces 15 cm or more apart), so a 3D pattern would break into shards.
    The same Rangkeile is painted flat across the UV layout instead (texel grid at the mesh's 540 texels per metre),
    so every face shows a whole slice of it. No marks on this part.

The four barrels share texels pairwise (left and right guns are mirrored), so each ring and medal is checked
against the union of all its copies: a mark may show on any of its own copies, nowhere else.

Usage: python make_Flakvierling_vet.py   (after setup_legacy_parts.py with the Flakvierling parts)
Writes weapons/Flakvierling_*/out/EisernesKreuz.png and RAOM.png, previews and notes in Flakvierling_Barrels.
"""
import os

import numpy as np
from PIL import Image

import make_pak_vet as mp
import twcamo as tw
from twcamo import DARK, GOLD

NAME = "EisernesKreuz"
SEED = 40
SCALE = 0.7
MOUNT_TEXELS_PER_METRE = 540.0
# Barrel axes in the bind pose (fitted to the tubes): point near the muzzle, direction towards it, muzzle along.
BARRELS = [
    dict(point=(1.040, -0.335, 1.810), direction=(0.846, 0.024, 0.532), muzzle=0.11),
    dict(point=(1.143, -0.336, 1.522), direction=(0.849, 0.014, 0.528), muzzle=0.18),
    dict(point=(1.040, 0.335, 1.810), direction=(0.846, -0.024, 0.532), muzzle=0.11),
    dict(point=(1.143, 0.336, 1.522), direction=(0.849, -0.013, 0.528), muzzle=0.18),
]
TUBE_LENGTH = 0.93  # the thin tube runs from 0.93 m behind the muzzle (the cradle front) to the muzzle
TUBE_RADIUS = 0.045
GUNMETAL_RADIUS = 0.06
RINGS_BEHIND_MUZZLE = [0.56, 0.48]
RING_WIDTH = 0.03
MEDALS = [
    dict(name="cross +Y gun pair top", centre=(0.18, 0.33, 1.40), normal=(0.45, 0.0, 0.89), up=(1.0, 0.0, 0.0),
         size=0.30),
    dict(name="cross -Y gun pair top", centre=(0.18, -0.33, 1.40), normal=(0.45, 0.0, 0.89), up=(1.0, 0.0, 0.0),
         size=0.30),
]
# Packed R roughness, G AO, B metal (linear) for the full-UV master: painted steel.
RAOM = {"Flakvierling_Barrels": (0.55, 1.0, 0.45), "Flakvierling_Mount": (0.62, 1.0, 0.3)}


def unit(v):
    v = np.asarray(v, np.float64)
    return v / np.linalg.norm(v)


def ring_spots(behind):
    """Intended region for one ring position: that band on every barrel."""
    def intended(points):
        hit = np.zeros(len(points), bool)
        for barrel in BARRELS:
            d = unit(barrel["direction"])
            rel = points - np.asarray(barrel["point"])
            along = rel @ d
            off = np.linalg.norm(rel - np.outer(along, d), axis=1)
            hit |= (off < TUBE_RADIUS + 0.03) & (np.abs(along - (barrel["muzzle"] - behind)) < RING_WIDTH / 2 + 0.02)
        return hit
    return intended


def paint_barrels(log):
    canvas = mp.prepare_canvas("Flakvierling_Barrels")
    layer = canvas.rangkeile(seed=SEED, scale=SCALE)
    for barrel in BARRELS:
        start = barrel["muzzle"] - TUBE_LENGTH
        canvas.ring(layer, DARK * 0.7, barrel["point"], barrel["direction"], GUNMETAL_RADIUS,
                    (start + barrel["muzzle"]) / 2 + 0.02, barrel["muzzle"] - start + 0.04)
    marks = {}
    for behind in RINGS_BEHIND_MUZZLE:
        intended = ring_spots(behind)
        mask = ~mp.grow(canvas, canvas.texels_seen_outside(intended))
        changed = np.zeros(canvas.count, bool)
        for barrel in BARRELS:
            changed |= canvas.ring(layer, GOLD, barrel["point"], barrel["direction"], TUBE_RADIUS,
                                   barrel["muzzle"] - behind, RING_WIDTH, mask=mask)
        marks[f"rings {behind:.2f} m behind the muzzles"] = (changed, intended)
        log(f"rings {behind:.2f} m behind the muzzles: {changed.sum()} texels")
    medal = tw.iron_cross_medal()
    spots = []
    for spec in MEDALS:
        normal = unit(spec["normal"])
        spec["snapped"] = mp.snap_to_plate(canvas, np.asarray(spec["centre"], np.float64), normal, spec["size"])
        spots.append(mp.medal_spot(canvas, spec["snapped"], normal, spec["size"]))
    both = lambda points: spots[0](points) | spots[1](points)
    mask = ~mp.grow(canvas, canvas.texels_seen_outside(both))
    for spec in MEDALS:
        normal = unit(spec["normal"])
        changed = canvas.stamp(layer, medal, spec["snapped"], normal, spec.get("up", (0, 0, 1)), spec["size"], max_offset=0.05,
                               min_facing=0.8, mask=mask)
        whole = mp.medal_wholeness(canvas, changed, spec["snapped"], normal, spec["size"])
        marks[spec["name"]] = (changed, both)
        log(f"{spec['name']}: centre {np.round(spec['snapped'], 3).tolist()}, whole {whole * 100:.1f} %, "
            f"camera dot {float(normal @ mp.CAMERA_FORWARD):+.2f}")
    leak, worst = mp.leak_lines(canvas, marks)
    for line in leak:
        log("Barrels " + line)
    log(f"Barrels worst stray share {worst * 100:.2f} %")
    return canvas.finish(layer, NAME), worst


def paint_mount(log):
    canvas = mp.prepare_canvas("Flakvierling_Mount")
    log(f"Mount texels {canvas.count}, shared {canvas.shared.mean() * 100:.0f} % -> Rangkeile flat in UV space")
    true_pos, true_nrm = canvas.pos, canvas.nrm
    # The pattern functions read canvas.pos: give them the texel grid in metres for this one call.
    canvas.pos = np.stack([canvas.xs / MOUNT_TEXELS_PER_METRE, canvas.ys / MOUNT_TEXELS_PER_METRE,
                           np.zeros(canvas.count)], 1)
    canvas.nrm = np.tile([0.0, 0.0, 1.0], (canvas.count, 1))
    layer = canvas.rangkeile(seed=SEED, scale=SCALE)
    canvas.pos, canvas.nrm = true_pos, true_nrm
    # The seats and a few small blocks squeeze whole faces into a handful of texels: one flat colour there, or the
    # pattern (and its chipped edge lines) smears across the whole seat.
    squeezed = squeezed_texels(canvas)
    layer[squeezed] = DARK * 0.85
    log(f"Mount squeezed faces (< {SQUEEZED_TEXELS_PER_METRE:.0f} texels/m): {squeezed.sum()} texels painted flat dark")
    return canvas.finish(layer, NAME)


SQUEEZED_TEXELS_PER_METRE = 60.0


def squeezed_texels(canvas):
    """Texels (canvas index) sampled by faces whose UVs give them fewer than SQUEEZED_TEXELS_PER_METRE, grown 3."""
    tris = np.load(os.path.join(canvas.folder, "tris.npz"))
    positions, uvs = tris["positions"], tris["uvs"] * tw.N
    area = np.linalg.norm(np.cross(positions[:, 1] - positions[:, 0], positions[:, 2] - positions[:, 0]), axis=1) / 2
    uv_edges1, uv_edges2 = uvs[:, 1] - uvs[:, 0], uvs[:, 2] - uvs[:, 0]
    uv_area = np.abs(uv_edges1[:, 0] * uv_edges2[:, 1] - uv_edges1[:, 1] * uv_edges2[:, 0]) / 2
    density = np.sqrt(uv_area / np.maximum(area, 1e-9))
    image = np.zeros((tw.N, tw.N), bool)
    for index in np.flatnonzero((area > 1e-4) & (density < SQUEEZED_TEXELS_PER_METRE)):
        low = np.clip(np.floor(uvs[index].min(0)).astype(int), 0, tw.N - 1)
        high = np.clip(np.ceil(uvs[index].max(0)).astype(int), 0, tw.N - 1)
        image[low[1]:high[1] + 1, low[0]:high[0] + 1] = True
    from scipy import ndimage
    image = ndimage.binary_dilation(image, iterations=3)
    return image[canvas.ys, canvas.xs]


def write_raom(part):
    rough, ao, metal = RAOM[part]
    image = np.zeros((256, 256, 3), np.uint8)
    image[...] = [round(rough * 255), round(ao * 255), round(metal * 255)]
    path = os.path.join(tw.folder(part), "out", "RAOM.png")
    Image.fromarray(image).save(path)
    return path


def previews(pngs):
    out = os.path.join(tw.folder("Flakvierling_Barrels"), "out")
    textures = [tw.load_texture(png) for png in pngs]
    renderer = tw.Renderer(["Flakvierling_Mount", "Flakvierling_Barrels"])
    renderer.render(textures, size=700).save(os.path.join(out, "preview_rts.png"))
    renderer.render(textures, size=700, team=(0.02, 0.1, 0.8)).save(os.path.join(out, "preview_rts_blue.png"))
    renderer.render(textures, yaw_deg=90, pitch_deg=-15, size=700).save(os.path.join(out, "preview_side.png"))
    sheet = Image.new("RGB", (700, 700))
    for index, yaw in enumerate([70, 160, 250, 340]):
        sheet.paste(renderer.render(textures, yaw_deg=yaw, pitch_deg=-62, size=350),
                    ((index % 2) * 350, (index // 2) * 350))
    sheet.save(os.path.join(out, "preview_headings.png"))


def run():
    lines = []

    def log(message):
        print(message)
        lines.append(message)

    mount = paint_mount(log)
    barrels, worst = paint_barrels(log)
    for part in RAOM:
        write_raom(part)
    previews([mount, barrels])
    notes = ["# Flakvierling bunker quad 20 mm: Eisernes Kreuz veterancy camo", "",
             "Script: `Source/Tools/TeamWeaponCamo/make_Flakvierling_vet.py`. Outputs: "
             "`Flakvierling_Mount/out/EisernesKreuz.png` (slot 0) and `Flakvierling_Barrels/out/EisernesKreuz.png` "
             "(slot 1), plus a flat RAOM.png per part.", ""] + [f"- {line}" for line in lines] + [
             "", f"Worst mark: {worst * 100:.2f} % of its area outside its spots.", ""]
    with open(os.path.join(tw.folder("Flakvierling_Barrels"), "notes.md"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(notes))
    print("written", mount, barrels)


if __name__ == "__main__":
    run()
