"""Writes weapon.json for every painted part of the German team weapons, then prepares and bakes each part and writes
a debug texture (3D checker) for the in-game UV check. Run: python setup_parts.py [part ...]"""
import json
import os
import sys

import twcamo

W = twcamo.ROOT
MESHES = W + "/meshes/"
TEX = W + "/textures/"
ATLAS = {"uv_region": [0, 0, 0.5, 0.5], "uv_scale": [2, 2]}   # MM_Ger_PostApoTank_NoBlend: top-left quadrant x 2
FULL = {"uv_region": [0, 0, 1, 1], "uv_scale": [1, 1]}
ROOT = "/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/"
PARTS = {
    "Pak40": dict(mesh="Sk_FullAnimPak40TW", slots=[0], texture="Pak40_75_D", material="M_Pak40",
                  weapons=["Ger_TW_Pak40"], **FULL),
    "Pak38": dict(mesh="SK_FullAnim_Pak3850MM", slots=[0], texture="PAK38_D", material="M_Pak38",
                  weapons=["Ger_TW_Pak38"], **FULL),
    "LeFH": dict(mesh="SK_FieldHaubitze", slots=[0], texture="leFH_18_105_D", material="M_LeFH_18_Base",
                 weapons=["BP_TW_Lefh"], **FULL),
    "Morser": dict(mesh="SK_TW_Morser210mm", slots=[0], texture="Mörser_16_tex_BaseColor", material="M_Morser",
                   weapons=["BP_TW_Morser"], **FULL),
    "SFH18_Gun": dict(mesh="SK_Ger_SFH18Anim", slots=[0], texture="T_SFH18_Gun_BaseColor", material="MI_SFH18_Gun",
                      weapons=["BP_TW_Sfh18", "BP_TW_Lefh18"], siblings=["SFH18_Trail"], **FULL),
    "SFH18_Trail": dict(mesh="SK_Ger_SFH18Anim", slots=[2], texture="T_SFH18_Trail_BaseColor",
                        material="MI_SFH18_Trail", weapons=["BP_TW_Sfh18", "BP_TW_Lefh18"],
                        siblings=["SFH18_Gun"], **FULL),
    "Flak37_Carriage": dict(mesh="SK_TW_Flak37MM", slots=[1], texture="Brummbar_Yelow_Camo",
                            material="MI_Brumbar_Hull_DesertAPO", weapons=["Ger_TW_Flak37MM"],
                            siblings=["Flak37_Gun"], **ATLAS),
    "Flak37_Gun": dict(mesh="SK_TW_Flak37MM", slots=[2], texture="ger_btry_flak38_turret_col", material="MI_Flak38",
                       weapons=["Ger_TW_Flak37MM"], siblings=["Flak37_Carriage"], **FULL),
    "Mortar80_Carriage": dict(mesh="SK_Ger_WheeledMortar", slots=[1], texture="Brummbar_Yelow_Camo",
                              material="MI_Brumbar_Hull_DesertAPO", weapons=["BP_TW_Ger80MM_Mortar"],
                              siblings=["Mortar80_Gun"], **ATLAS),
    # Slot 0 (the wheels) wears MI_gerMortar too and samples this texture through its wheel UVs.
    "Mortar80_Gun": dict(mesh="SK_Ger_WheeledMortar", slots=[0, 2], texture="T_GerMortar_mortar_dif",
                         material="MI_gerMortar", weapons=["BP_TW_Ger80MM_Mortar"], siblings=["Mortar80_Carriage"],
                         **FULL),
}

if __name__ == "__main__":
    names = sys.argv[1:] or list(PARTS)
    for name in names:
        part = PARTS[name]
        os.makedirs(twcamo.folder(name), exist_ok=True)
        config = {"mesh_obj": MESHES + part["mesh"] + ".obj", "camo_slots": part["slots"],
                  "texture_png": TEX + part["texture"] + ".png", "uv_region": part["uv_region"],
                  "uv_scale": part["uv_scale"], "material": part["material"], "mesh": part["mesh"],
                  "weapons": part["weapons"], "siblings": part.get("siblings", [])}
        with open(os.path.join(twcamo.folder(name), "weapon.json"), "w") as handle:
            json.dump(config, handle, indent=1)
        twcamo.prepare(name)
        twcamo.bake(name)
        print(name, "debug ->", twcamo.debug_texture(name))


def write_unreal_table():
    """parts_unreal.json for import_parts.py (Unreal's Python has no numpy): per part the source material, its
    textures, the mesh asset and whether the camo instance copies the atlas instance or uses the full-UV master."""
    inventory = json.load(open(W + "/inventory.json"))
    guns = json.load(open(W + "/gun_materials.json"))["materials"]
    table = {}
    for name, part in PARTS.items():
        material = next(p for p in inventory["materials"] if p.split(".")[-1] == part["material"])
        mesh = next(p for p in inventory["meshes"] if p.split(".")[-1] == part["mesh"])
        textures = {}
        info = inventory["materials"][material]
        if info["textures"]:
            textures = {"diffuse": info["textures"].get("Diffuse") or info["textures"].get("TankDiffuse"),
                        "normal": info["textures"].get("NormalMap"), "raom": info["textures"].get("R_AO_M")}
        else:
            for entry in guns[part["material"]]["textures"]:
                feed = entry["feeds"][0]
                key = {"MP_BASE_COLOR": "diffuse", "MP_NORMAL": "normal", "MP_SPECULAR": "specular"}.get(feed)
                if key:
                    textures[key] = entry["texture"]
        table[name] = {"material": material.split(".")[0], "mesh": mesh, "atlas": part["uv_scale"] == [2, 2],
                       "textures": {k: v.split(".")[0] for k, v in textures.items() if v}}
    with open(W + "/parts_unreal.json", "w") as handle:
        json.dump(table, handle, indent=1)
    return table
