"""Older German defense guns (old 37 mm Flak, Flakvierling bunker, old Pak 38, old static Flak 88): writes weapon.json,
prepares and bakes each part like setup_pit_parts.py, then renders previews of each old gun wearing the camo of the
team weapon / pit gun whose texture it shares (to judge whether that camo can be reused).
Run: python setup_legacy_parts.py [part ...]   (meshes come from inventory_legacy_guns.py)"""
import json
import os
import sys

import twcamo

W = twcamo.ROOT
FULL = {"uv_region": [0, 0, 1, 1], "uv_scale": [1, 1]}
PARTS = {
    "Flak37Old": dict(mesh="SK_Flak37mm", slots=[0], texture="ger_btry_flak38_turret_col", material="MI_Flak38",
                      weapons=["RTS_BP_EmbTurret_37mmFlak", "RTS_BP_EmbTurret_HQ_Flak37"], reuse="Flak37_Gun", **FULL),
    "Pak38Old": dict(mesh="SK_Pak38", slots=[0], texture="PAK38_D", material="M_Pak38",
                     weapons=["RTS_BP_EmbTurret_Pak38"], reuse="Pak38", **FULL),
    "Flak88Old_01": dict(mesh="S_FLak88", slots=[0], texture="Flak88_01_BC", material="M_Flak88_01",
                         weapons=["RTS_BP_EmbTurret_88mmFlak"], siblings=["Flak88Old_02"], reuse="Flak88Pit_01", **FULL),
    "Flak88Old_02": dict(mesh="S_FLak88", slots=[1], texture="Flak88_02_BC", material="M_Flak88_02",
                         weapons=["RTS_BP_EmbTurret_88mmFlak"], siblings=["Flak88Old_01"], reuse="Flak88Pit_02", **FULL),
    # No texture on either Flakvierling material: a flat grey stand-in gives the canvas its (empty) detail.
    "Flakvierling_Mount": dict(mesh="SK_Flak4_20mm", slots=[0], texture="Flakvierling_Flat",
                               material="Building_03_HP_Glass_M", weapons=["RTS_BP_EmbTurret_BF_Flakvierling"],
                               siblings=["Flakvierling_Barrels"], **FULL),
    "Flakvierling_Barrels": dict(mesh="SK_Flak4_20mm", slots=[1], texture="Flakvierling_Flat",
                                 material="M_Metall_Barrel_Grey", weapons=["RTS_BP_EmbTurret_BF_Flakvierling"],
                                 siblings=["Flakvierling_Mount"], **FULL),
}


def setup(name):
    part = PARTS[name]
    os.makedirs(twcamo.folder(name), exist_ok=True)
    config = {"mesh_obj": W + "/meshes/" + part["mesh"] + ".obj", "camo_slots": part["slots"],
              "texture_png": W + "/textures/" + part["texture"] + ".png", "uv_region": part["uv_region"],
              "uv_scale": part["uv_scale"], "material": part["material"], "mesh": part["mesh"],
              "weapons": part["weapons"], "siblings": part.get("siblings", []), "reuse": part.get("reuse")}
    with open(os.path.join(twcamo.folder(name), "weapon.json"), "w") as handle:
        json.dump(config, handle, indent=1)
    twcamo.prepare(name)
    twcamo.bake(name)


def reuse_previews(names, out_name):
    textures = [twcamo.load_texture(os.path.join(twcamo.folder(PARTS[n]["reuse"]), "out", "EisernesKreuz.png"))
                for n in names]
    renderer = twcamo.Renderer(names)
    out = os.path.join(twcamo.folder(names[0]), "out")
    os.makedirs(out, exist_ok=True)
    from PIL import Image
    sheet = Image.new("RGB", (1400, 700))
    for index, (yaw, pitch) in enumerate([(70, -62), (250, -62), (90, -15), (270, -15)]):
        view = renderer.render(textures, yaw_deg=yaw, pitch_deg=pitch, size=700)
        sheet.paste(view.resize((700, 700)) if index == 0 else view.resize((350, 350)),
                    (0, 0) if index == 0 else (700 + ((index - 1) % 2) * 350, ((index - 1) // 2) * 350))
    path = os.path.join(out, out_name)
    sheet.save(path)
    print("preview", path)


if __name__ == "__main__":
    names = sys.argv[1:] or list(PARTS)
    for name in names:
        setup(name)
    for group in (["Flak37Old"], ["Pak38Old"], ["Flak88Old_01", "Flak88Old_02"]):
        if all(n in names for n in group):
            reuse_previews(group, "reuse_preview.png")
