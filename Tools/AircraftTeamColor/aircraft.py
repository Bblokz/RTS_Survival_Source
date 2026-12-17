"""Shared setup for the Soviet aircraft team colour study: frames, their textures and PBR channels, twcamo parts."""
import json
import os
import sys

import numpy as np

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, "..", "TeamWeaponCamo"))
import twcamo as tw  # noqa: E402

PROJECT = os.path.abspath(os.path.join(HERE, "..", "..", "..")).replace("\\", "/")
WORK = PROJECT + "/Saved/AircraftTeamColor"
INV = WORK + "/inventory"
tw.ROOT = WORK + "/parts"

# frame mesh, diffuse, normal, packed PBR texture and its channel order (metal, rough, ao), material
FRAMES = {
    "Il2": ("SM_Sturmovic_Frame", "T_Rus_IL2_Atlas_Diffuse", "T_Rus_IL2_Atlas_Normal", "T_Rus_IL2_Atlas_RAOM", (2, 0, 1),
            "M_SturmovicAtlas"),
    "Su2": ("SM_Su2_Frame", "T_Su2_Diffuse", "T_Su2_Normal", "T_Su2_RAOM", (2, 0, 1), "MI_Su2"),
    "Yak3": ("SM_Yak3_Frame", "T_Yak3_Diffuse", "T_Yak3_Normal", "T_Yak3_RAOM", (2, 0, 1), "MI_Yak3"),
    "MiG21": ("SM_MiG21_Frame", "T_MiG21_Diffuse", "T_MiG21_Normal", "T_MiG21_RAOM", (2, 0, 1), "MI_MiG21"),
    "Po2": ("SM_PO2_Frame", "T_PO2_Diffuse", "T_PO2_Normal", "T_PO2_ORM", (2, 1, 0), "M_PO2"),
    "Pe2": ("SM_PE2_Frame", "T_PE2_DiffuseCamo", "T_PE2_Normal", None, None, "M_PE2"),
    "Pe8": ("SM_PE8_Bomber_Frame", "T_PE8_DiffuseText", "T_PE8_Normal", "T_PE8_Metallic", (0, None, None), "M_PE8"),
}


def tex(name, mode="RGB"):
    from PIL import Image
    return np.asarray(Image.open(INV + "/textures/%s.png" % name).convert(mode)).astype(np.float32) / 255.0


def setup(name, bake=True):
    mesh = FRAMES[name][0]
    folder = tw.folder(name)
    os.makedirs(folder, exist_ok=True)
    cfg = {"mesh_obj": INV + "/meshes/%s.obj" % mesh, "camo_slots": [0],
           "texture_png": INV + "/textures/%s.png" % FRAMES[name][1], "uv_region": [0, 0, 1, 1], "uv_scale": [1, 1],
           "material": FRAMES[name][5], "mesh": mesh, "siblings": []}
    json.dump(cfg, open(os.path.join(folder, "weapon.json"), "w"), indent=1)
    tw.prepare(name)
    if bake:
        tw.bake(name)


if __name__ == "__main__":
    for n in (sys.argv[1:] or FRAMES):
        setup(n)
