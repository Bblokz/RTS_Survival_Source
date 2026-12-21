"""Headless, read-only: who references the Soviet wall materials, the hole material chain, the _At50 meshes.
Args: --out=<json>"""
import json
import sys

import unreal

ARGS = dict(a[2:].split("=", 1) for a in sys.argv[1:] if a.startswith("--") and "=" in a)
reg = unreal.AssetRegistryHelpers.get_asset_registry()
opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True, include_hard_package_references=True)
out = {"referencers": {}, "holes": {}, "at50": {}}
for pkg in ["/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/M_Nuclear_Tower_Soviet",
            "/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/M_Nuclear_Tower_Soviet2",
            "/Game/RTS_Survival/Meshes/Buildings/Industrial/Textures/M_Nuclear_Tower"]:
    out["referencers"][pkg] = [str(r) for r in reg.get_referencers(pkg, opts) or []]
HOLES = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/Holes"
for a in reg.get_assets_by_path(HOLES, recursive=True):
    if str(a.asset_class_path.asset_name) != "MaterialInstanceConstant":
        continue
    mi = a.get_asset()
    chain, m = [], mi
    while isinstance(m, unreal.MaterialInstance):
        m = m.get_editor_property("parent")
        chain.append(m.get_path_name() if m else None)
    out["holes"][mi.get_path_name()] = {"chain": chain,
                                        "referencers": [str(r) for r in reg.get_referencers(str(a.package_name), opts) or []]}
for a in reg.get_assets_by_path("/Game/RTS_Survival/Meshes/RustedRefinery", recursive=False):
    if "At50" in str(a.asset_name):
        mesh = a.get_asset()
        out["at50"][mesh.get_path_name()] = [s.material_interface.get_path_name() if s.material_interface else None
                                             for s in mesh.get_editor_property("static_materials")]
for pkg in list(out["holes"].keys())[:0]:
    pass
# parents of the masked hole masters
masters = set(c for v in out["holes"].values() for c in v["chain"] if c)
out["master_referencers"] = {m: [str(r) for r in reg.get_referencers(m.split(".")[0], opts) or []] for m in masters}
json.dump(out, open(ARGS["out"], "w"), indent=1)
unreal.log("WALLTC done")
