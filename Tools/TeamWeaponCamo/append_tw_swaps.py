"""Headless: adds the team weapon veterancy camo swaps to DA_VeterancyCamo.

Reads Saved/TeamWeaponCamo/weapons/da_swaps.json: {camo material path: {mesh object path: marked material object path}}.
For a camo material that already has a swap, the meshes are merged into its MarkedMaterialPerMesh (existing meshes
keep theirs unless listed). Otherwise a new swap is added with no plain material, so every other user of that
material (building-expansion turrets) keeps its look. The vehicle camo session's apply step only replaces swaps of the
camo materials it imports, so these survive its re-imports. Writes da_swaps_report.json.
"""
import json
import traceback

import unreal

W = "D:/UE5Projects/RTS_Survival/Saved/TeamWeaponCamo/weapons/"
DATA_ASSET = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/VeterancyCamo/" \
             "DA_VeterancyCamo"
report = {"added": [], "merged": [], "errors": []}
try:
    wanted = json.load(open(W + "da_swaps.json"))
    asset = unreal.load_asset(DATA_ASSET)
    swaps = list(asset.get_editor_property("m_swaps"))
    report["before"] = len(swaps)
    for camo_path, meshes in wanted.items():
        camo = unreal.load_asset(camo_path)
        if camo is None:
            report["errors"].append("missing camo material " + camo_path)
            continue
        per_mesh = {}
        for mesh_path, marked_path in meshes.items():
            mesh, marked = unreal.load_asset(mesh_path), unreal.load_asset(marked_path)
            if mesh is None or marked is None:
                report["errors"].append("missing %s or %s" % (mesh_path, marked_path))
                continue
            per_mesh[mesh] = marked
        existing = [s for s in swaps if s.get_editor_property("camo_material")
                    and s.get_editor_property("camo_material").get_path_name() == camo.get_path_name()]
        if existing:
            swap = existing[0]
            merged = dict(swap.get_editor_property("marked_material_per_mesh"))
            merged.update(per_mesh)
            swap.set_editor_property("marked_material_per_mesh", merged)
            report["merged"].append(camo.get_path_name())
        else:
            swap = unreal.VeterancyCamoSwap()
            swap.set_editor_property("camo_material", camo)
            swap.set_editor_property("marked_material_per_mesh", per_mesh)
            swaps.append(swap)
            report["added"].append(camo.get_path_name())
    asset.set_editor_property("m_swaps", swaps)
    report["saved"] = bool(unreal.EditorAssetLibrary.save_loaded_asset(asset, False))
    report["after"] = len(asset.get_editor_property("m_swaps"))
except Exception:
    report["errors"].append(traceback.format_exc())
finally:
    json.dump(report, open(W + "da_swaps_report.json", "w"), indent=1)
    unreal.log("TWCAMO da swaps " + json.dumps(report)[:600])
    unreal.SystemLibrary.quit_editor()
