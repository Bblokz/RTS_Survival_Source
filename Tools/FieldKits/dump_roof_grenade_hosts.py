"""Read-only dump for the Roof Grenade Launcher field kit (Docs/Units/FieldKit_RoofGrenadeLauncher.md).

Writes Saved/FieldKits/RoofGrenade/:
  hosts.json      Blueprint children (by parent class) of the Puma and Sd.Kfz. 234/3 bases, mesh bounds, sockets and
                  vertices of the candidate mount meshes, and the grenade rifle mesh.
  graphs/*.json   EventGraphs of the MG 42 scavenger gunner and the grenade rifle (UECP bridge, when loaded).
  T3D/*.t3d       The vehicles, their turrets, the gunners and the Fuel Expansion (component overrides live there).
Throwaway headless editor (see setup_field_kit_roof_grenade.py for the command line); nothing is saved.
"""
import json
import os
import traceback

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/FieldKits/RoofGrenade"
ROOT = "/Game/RTS_Survival"
BASES = ["Ger_ArmoredCar_Puma", "Ger_ArmoredCar_FlamePuma", "Ger_ArmoredCar_Sdkfz_234_3"]
EXTRA_T3D = [
    "Ger_EIT_MG42_Scavenger", "Ger_EIT_MG34_Scavenger", "Ger_Weapon_GrenadeRifle", "EmbTurret_Sdkfz_234_3",
    "EmbTurret_Sdkfz_234_3_IncendiarySupport", "EmbTurret_Sdkfz_234_3_StummelAssault", "Ger_Turret_PumaNew_5cm",
    "Ger_Turret_Puma_DualBarrel", "Ger_Turret_PumaFlame", "Ger_Turret_Puma_OverchargedBeam",
    "Ger_Turret_Puma_RadixiteSniper", "PumaTurret", "Ger_Bxp_LFactoryFuelExpansion", "RTS_BP_EmbInfantryTurretMaster",
]
GRAPHS = ["Ger_EIT_MG42_Scavenger", "Ger_Weapon_GrenadeRifle", "EmbTurret_Sdkfz_234_3_IncendiarySupport"]
MESHES = [
    "SM_PumaHull", "SM_Collision_PUmaHull", "Sm_ArmoredPuma_Hull", "SM_Collision_ArmoredPumaHull",
    "SM_Puma_OverchargedBeam_Hull", "SM_Collision_Puma_OverchargedBeam_Hull", "SM_Collision_PumaTurret",
    "SM_Collision_Puma_DualBarrel_Turret", "SM_Collision_FlamePumaTurret", "SM_Collision_Puma_RadixiteSniper_Turret",
    "SM_Hull_Sdkfz_234_3", "SM_Sdkfz234_3_IncendiarySupport_Hull", "SM_Collision_Sdkfz234_3_IncendiarySupport_Hull",
    "SM_Sdkfz234_3_StummelAssault_Hull", "SM_Collision_Sdkfz234_3_StummelAssault_Hull",
    "SM_Ger_InfantryWeapon_GrenadeRifle",
]
SKELETAL = [
    "SK_Sdkfz_234_3_Turret", "SK_Sdkfz234_3_IncendiarySupport_Turret", "SK_Puma_DualBarrel_Turret",
    "SK_Puma_OverchargedBeam_Turret", "SK_Puma_RadixiteSniper_Turret",
]
MAX_VERTICES = 20000


def all_assets():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    return registry.get_assets_by_path(ROOT, recursive=True)


def short_class(tag_value):
    # "/Script/Engine.BlueprintGeneratedClass'/Game/.../X.X_C'" -> X
    text = str(tag_value or "")
    return text.rstrip("'").split(".")[-1].replace("_C", "") if text else ""


def blueprint_tree(assets):
    parent_of = {}
    path_of = {}
    for data in assets:
        if str(data.asset_class_path.asset_name) != "Blueprint":
            continue
        name = str(data.asset_name)
        path_of[name] = str(data.package_name)
        parent_of[name] = short_class(data.get_tag_value("ParentClass"))
    children = {}
    for base in BASES:
        found = []
        frontier = [base]
        while frontier:
            current = frontier.pop()
            for name, parent in parent_of.items():
                if parent == current and name not in found:
                    found.append(name)
                    frontier.append(name)
        children[base] = [[name, path_of[name], parent_of[name]] for name in found]
    return children, path_of


def mesh_info(mesh, with_vertices):
    box = mesh.get_bounding_box()
    info = {"bounds": [[box.min.x, box.min.y, box.min.z], [box.max.x, box.max.y, box.max.z]],
            "sockets": [[str(s.get_editor_property("socket_name")), [round(c, 2) for c in (
                s.get_editor_property("relative_location").x, s.get_editor_property("relative_location").y,
                s.get_editor_property("relative_location").z)]] for s in mesh.get_sockets_by_tag("")]}
    if with_vertices:
        description = mesh.get_static_mesh_description(0)
        count = min(description.get_vertex_count(), MAX_VERTICES)
        info["vertices"] = [[round(v.x, 1), round(v.y, 1), round(v.z, 1)] for v in
                            (description.get_vertex_position(unreal.VertexID(i)) for i in range(count))]
    return info


def export_t3d(path, folder):
    task = unreal.AssetExportTask()
    task.object = unreal.load_asset(path)
    task.filename = f"{folder}/{path.split('/')[-1]}.t3d"
    task.exporter = unreal.ObjectExporterT3D()
    task.automated = True
    task.prompt = False
    task.replace_identical = True
    return unreal.Exporter.run_asset_export_task(task)


def dump_graph(path, folder):
    raw = unreal.UECPScriptBridge.dispatch("blueprint", "get_blueprint_graph", json.dumps(
        {"blueprint_path": path, "graph_name": "EventGraph", "detail": "full", "include_unconnected_pins": True}))
    with open(f"{folder}/{path.split('/')[-1]}.json", "w") as handle:
        handle.write(raw)


def main():
    os.makedirs(f"{OUT}/T3D", exist_ok=True)
    os.makedirs(f"{OUT}/graphs", exist_ok=True)
    assets = all_assets()
    children, path_of = blueprint_tree(assets)
    result = {"children": children, "meshes": {}, "skeletal": {}, "errors": []}
    mesh_paths = {str(d.asset_name): str(d.package_name) for d in assets
                  if str(d.asset_name) in MESHES or str(d.asset_name) in SKELETAL}
    for name in MESHES:
        if name in mesh_paths:
            result["meshes"][name] = dict(path=mesh_paths[name], **mesh_info(unreal.load_asset(mesh_paths[name]), True))
        else:
            result["errors"].append("missing mesh " + name)
    for name in SKELETAL:
        if name not in mesh_paths:
            result["errors"].append("missing skeletal " + name)
            continue
        mesh = unreal.load_asset(mesh_paths[name])
        bounds = mesh.get_bounds()
        result["skeletal"][name] = {"path": mesh_paths[name], "origin": [bounds.origin.x, bounds.origin.y,
                                                                         bounds.origin.z],
                                    "extent": [bounds.box_extent.x, bounds.box_extent.y, bounds.box_extent.z],
                                    "sockets": [str(mesh.get_socket_by_index(i).get_editor_property("socket_name"))
                                                for i in range(mesh.num_sockets())]}
    exports = set(EXTRA_T3D) | set(BASES)
    for base in BASES:
        exports |= {name for name, _, _ in children[base]}
    for name in sorted(exports):
        if name not in path_of:
            result["errors"].append("missing blueprint " + name)
            continue
        try:
            export_t3d(path_of[name], f"{OUT}/T3D")
        except Exception:  # noqa: BLE001 - keep dumping the rest
            result["errors"].append(f"t3d {name}: {traceback.format_exc()[-300:]}")
    for name in GRAPHS:
        try:
            dump_graph(path_of[name], f"{OUT}/graphs")
        except Exception:  # noqa: BLE001
            result["errors"].append(f"graph {name}: {traceback.format_exc()[-300:]}")
    with open(f"{OUT}/hosts.json", "w") as handle:
        json.dump(result, handle)
    unreal.log(f"ROOFGRENADE_DUMP done children={ {k: len(v) for k, v in children.items()} } "
               f"errors={result['errors']}")


try:
    main()
except Exception:  # noqa: BLE001
    unreal.log_error("ROOFGRENADE_DUMP raised " + traceback.format_exc())
finally:
    unreal.SystemLibrary.quit_editor()
