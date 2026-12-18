"""Eisernes Kreuz veterancy camo for the old embedded 3.7 cm Flak (SK_Flak37mm, MI_Flak38). It is used by the Flak
bunker, the 37 mm capture bunker, the HQ platform Flak and RTS_BP_BXP_37mmFlak.

SK_Flak37mm samples the same texture (ger_btry_flak38_turret_col) as the Flak 37 team weapon's gun part
(SK_TW_Flak37MM slot 2, camo in Flak37_Gun/out/EisernesKreuz.png), with ~85 % of its triangles on identical UVs.
Its gun, shield and barrel therefore take the team weapon gun texture as it is: same medal, same gold rings.
The old mesh also has the cross-shaped base platform and pedestal on that texture, on texels the team weapon gun
never samples (they keep the original olive paint there). This script paints only those texels with the same
Rangkeile (seed 40, scale 0.7) on the old mesh, and keeps every texel the team weapon uses unchanged.

Checks: the team weapon marks (shield medal, barrel with its rings) must show nowhere else on the old mesh: every old
triangle sampling a mark texel must lie at the same place (after aligning the meshes) as on the team weapon.

Usage: python make_Flak37Old_vet.py   (after setup_legacy_parts.py Flak37Old)
Writes weapons/Flak37Old/out/EisernesKreuz.png, preview_*.png and notes.md.
"""
import os

import numpy as np
from PIL import Image
from scipy import ndimage

import make_pak_vet as mp
import twcamo as tw

NAME = "EisernesKreuz"
SEED = 40
SCALE = 0.7
PART, TW_PART = "Flak37Old", "Flak37_Gun"
# Team weapon mark spots (from make_Flak37_vet.py): shield medal (y, z) and the gunmetal barrel from x 1.0.
SHIELD_SPOT = (-0.43, 1.80)
SHIELD_RADIUS = 0.30
BARREL_START_X = 1.0
BARREL_RADIUS = 0.16
SAME_PLACE = 0.05


def load_maps(part):
    maps = np.load(os.path.join(tw.folder(part), "maps.npz"))
    return maps["used"], maps["pos"], maps["spread"]


def alignment_offset():
    """Old minus team weapon position over the triangles whose UVs match exactly (median, m)."""
    old = np.load(os.path.join(tw.folder(PART), "tris.npz"))
    new = np.load(os.path.join(tw.folder(TW_PART), "tris.npz"))
    key = lambda uv: tuple(sorted(map(tuple, np.round(uv * 2048).astype(int))))
    lookup = {key(uv): p.mean(0) for uv, p in zip(new["uvs"], new["positions"])}
    deltas = [p.mean(0) - lookup[key(uv)] for uv, p in zip(old["uvs"], old["positions"]) if key(uv) in lookup]
    return np.median(np.array(deltas), axis=0), len(deltas)


def mark_texels(tw_used, tw_pos):
    """Texels whose team weapon surface is the shield medal spot or the barrel (with its rings)."""
    p = tw_pos
    shield = (np.hypot(p[..., 1] - SHIELD_SPOT[0], p[..., 2] - SHIELD_SPOT[1]) < SHIELD_RADIUS) & (p[..., 0] > 0.3)
    barrel_axis_z = np.median(p[tw_used & (p[..., 0] > 2.0)][:, 2]) if (tw_used & (p[..., 0] > 2.0)).any() else 1.9
    barrel = (p[..., 0] > BARREL_START_X) & (np.hypot(p[..., 1], p[..., 2] - barrel_axis_z) < BARREL_RADIUS)
    return tw_used & (shield | barrel)


def run():
    lines = []

    def log(message):
        print(message)
        lines.append(message)

    tw_used, tw_pos, _ = load_maps(TW_PART)
    old_used, old_pos, old_spread = load_maps(PART)
    offset, matched = alignment_offset()
    log(f"alignment: old = team weapon + {np.round(offset, 3).tolist()} m ({matched} matching triangles)")
    marks = mark_texels(tw_used, tw_pos)
    both = marks & old_used
    moved = np.linalg.norm(old_pos - (tw_pos + offset), axis=2) > SAME_PLACE
    shared_old = old_spread > 0.06
    stray = both & (moved | shared_old)
    log(f"mark texels {marks.sum()}, sampled by the old mesh {both.sum()}, "
        f"of those elsewhere on the old mesh {stray.sum()} ({stray.sum() / max(both.sum(), 1) * 100:.2f} %)")
    if stray.any():
        ys, xs = np.nonzero(stray)
        log(f"  stray old positions (sample): {np.round(old_pos[ys[:5], xs[:5]], 2).tolist()}")

    tw_png = os.path.join(tw.folder(TW_PART), "out", NAME + ".png")
    tw_image = np.asarray(Image.open(tw_png).convert("RGBA")).astype(np.float32) / 255.0
    canvas = mp.prepare_canvas(PART)
    layer = canvas.rangkeile(seed=SEED, scale=SCALE)
    painted = canvas.finish(layer, "_OldOnly")
    old_image = np.asarray(Image.open(painted).convert("RGBA")).astype(np.float32) / 255.0
    # The team weapon texture already holds its texels and their 4 texel bleed: keep all of that.
    keep = ndimage.binary_dilation(tw_used, iterations=4)
    out = tw_image.copy()
    out[~keep] = old_image[~keep]
    new_texels = old_used & ~tw_used
    log(f"old mesh texels {old_used.sum()}, painted new (not on the team weapon) {new_texels.sum()} "
        f"({new_texels.sum() / old_used.sum() * 100:.1f} %), kept from the team weapon {(old_used & tw_used).sum()}")
    path = os.path.join(tw.folder(PART), "out", NAME + ".png")
    Image.fromarray((np.clip(out, 0, 1) * 255 + 0.5).astype(np.uint8), "RGBA").save(path)
    os.remove(painted)

    texture = tw.load_texture(path)
    renderer = tw.Renderer(PART)
    folder = os.path.join(tw.folder(PART), "out")
    renderer.render(texture, size=700).save(os.path.join(folder, "preview_rts.png"))
    renderer.render(texture, size=700, team=(0.02, 0.1, 0.8)).save(os.path.join(folder, "preview_rts_blue.png"))
    renderer.render(texture, yaw_deg=90, pitch_deg=-20, size=700).save(os.path.join(folder, "preview_side.png"))
    sheet = Image.new("RGB", (700, 700))
    for index, yaw in enumerate([70, 160, 250, 340]):
        sheet.paste(renderer.render(texture, yaw_deg=yaw, pitch_deg=-62, size=350), ((index % 2) * 350,
                                                                                     (index // 2) * 350))
    sheet.save(os.path.join(folder, "preview_headings.png"))
    notes = ["# Old 3.7 cm Flak (SK_Flak37mm): Eisernes Kreuz veterancy camo", "",
             "Script: `Source/Tools/TeamWeaponCamo/make_Flak37Old_vet.py`. Output: `Flak37Old/out/EisernesKreuz.png` "
             "(MI_Flak38 slot): the Flak 37 team weapon gun texture, plus the base platform texels painted with the "
             f"same Rangkeile (seed {SEED}, scale {SCALE}).", ""] + [f"- {line}" for line in lines] + [""]
    with open(os.path.join(tw.folder(PART), "notes.md"), "w", encoding="utf-8") as handle:
        handle.write("\n".join(notes))
    print("written", path)


if __name__ == "__main__":
    run()
