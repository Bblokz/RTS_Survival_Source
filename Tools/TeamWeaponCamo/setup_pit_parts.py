"""Writes weapon.json for the German pit guns that need their own veterancy camo (the guns that are not team weapon
meshes), then prepares and bakes each part like setup_parts.py. Run: python setup_pit_parts.py [part ...]"""
import json
import os
import sys

import twcamo

W = twcamo.ROOT
FULL = {"uv_region": [0, 0, 1, 1], "uv_scale": [1, 1]}
PARTS = {
    "Flak88Pit_01": dict(mesh="SK_GerFlak88Pit_Gun", slots=[0], texture="Flak88_01_BC", material="M_Flak88_01",
                         weapons=["RTS_BP_EmbTurret_GerPit_Flak88"], siblings=["Flak88Pit_02"], **FULL),
    "Flak88Pit_02": dict(mesh="SK_GerFlak88Pit_Gun", slots=[1], texture="Flak88_02_BC", material="M_Flak88_02",
                         weapons=["RTS_BP_EmbTurret_GerPit_Flak88"], siblings=["Flak88Pit_01"], **FULL),
    # Both small pit guns sample the German infantry weapon atlas (M_GerSmallPit_Gun); each gets its own copy.
    "Puppchen": dict(mesh="SK_GerPuppchenPit_Gun", slots=[0], texture="T_Ger_InfWeapons_Base_atlas",
                     material="M_GerSmallPit_Gun", weapons=["RTS_BP_EmbTurret_GerPit_Puppchen"], **FULL),
    "Panzerschreck": dict(mesh="SK_GerPanzerschreckPit_Gun", slots=[0], texture="T_Ger_InfWeapons_Base_atlas",
                          material="M_GerSmallPit_Gun", weapons=["RTS_BP_EmbTurret_GerPit_Panzerschreck"], **FULL),
}

if __name__ == "__main__":
    for name in sys.argv[1:] or list(PARTS):
        part = PARTS[name]
        os.makedirs(twcamo.folder(name), exist_ok=True)
        config = {"mesh_obj": W + "/meshes/" + part["mesh"] + ".obj", "camo_slots": part["slots"],
                  "texture_png": W + "/textures/" + part["texture"] + ".png", "uv_region": part["uv_region"],
                  "uv_scale": part["uv_scale"], "material": part["material"], "mesh": part["mesh"],
                  "weapons": part["weapons"], "siblings": part.get("siblings", [])}
        with open(os.path.join(twcamo.folder(name), "weapon.json"), "w") as handle:
            json.dump(config, handle, indent=1)
        twcamo.prepare(name)
        twcamo.bake(name)
