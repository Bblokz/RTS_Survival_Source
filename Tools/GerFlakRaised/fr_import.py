"""Imports the raised Flak 37 pit (fr_production.py) as a FRESH SM_GerPit_Flak at the old path (delete + import, never
a reimport over the asset: see the field trench empty-LOD trap). References are by path and keep working.

Headless: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this> -nullrhi -unattended
  -nosplash -DisablePlugins=Fab -NoLiveCoding      (FR_IMPORT lines in the log; env FR_IMPORT_CHECK=1 only checks)
Adds TrenchPort_Rear at the plinth's rear face (ground level, same rotation as before) and pins the old LOD screen sizes.
"""
import json
import os

import unreal

FBX = "D:/UE5Projects/RTS_Survival/Saved/GerFlakRaised/production/SM_GerPit_Flak.fbx"
DIR = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Meshes"
NAME = "SM_GerPit_Flak"
PORT = unreal.Vector(-645.0, 0.0, 0.0)
PORT_ROT = unreal.Rotator(roll=-90.0, pitch=0.0, yaw=180.0)
SCREEN = [2.0, 0.448, 0.157, 0.059]   # the old asset's
PATH = DIR + "/" + NAME
SLOTS = {
    "GerPit_Atlas": "/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerBuildingAtlassing/M_GerCamoConcretePalet_Atlas",
    "GerPit_Ammo": "/Game/RTS_Survival/Meshes/Props/Ammo/Materials/M_Ger_AmmoBox",
    "GerPit_Sandbag": "/Game/RTS_Survival/Meshes/Props/SandBags/Textures/M_GerSandBagScaffold_Atlas",
    "GerPit_Steel": "/Game/RTS_Survival/Blueprints/Environment/Trenches/TrenchPositions/Materials/M_TrenchPosition_Steel",
}
eal = unreal.EditorAssetLibrary
sms = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)


def log(msg):
    unreal.log("FR_IMPORT " + msg)


def report(mesh):
    n = sms.get_lod_count(mesh)
    verts = [sms.get_number_verts(mesh, i) for i in range(n)]
    b = mesh.get_bounding_box()
    body = mesh.get_editor_property("body_setup")
    convex = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else -1
    slots = [(str(s.material_slot_name), s.material_interface.get_name() if s.material_interface else None)
             for s in mesh.get_editor_property("static_materials")]
    out = {"lods": n, "verts": verts, "min": [round(b.min.x), round(b.min.y), round(b.min.z)],
           "max": [round(b.max.x), round(b.max.y), round(b.max.z)], "convex": convex, "slots": slots,
           "nanite": mesh.get_editor_property("nanite_settings").enabled,
           "cpu": mesh.get_editor_property("allow_cpu_access"),
           "trace": str(body.get_editor_property("collision_trace_flag")) if body else None,
           "trench_socket": mesh.find_socket("TrenchPort_Rear") is not None,
           "socket": str(mesh.find_socket("TrenchPort_Rear").get_editor_property("relative_location")) if mesh.find_socket("TrenchPort_Rear") else None,
           "screen": [round(x, 3) for x in sms.get_lod_screen_sizes(mesh)] if hasattr(sms, "get_lod_screen_sizes") else None}
    log("REPORT " + json.dumps(out))
    ok = n >= 3 and all(v > 0 for v in verts) and convex > 10 and not out["nanite"] and out["cpu"] \
        and [s[0] for s in slots] == list(SLOTS) and all(s[1] for s in slots) and b.max.z > 180 and b.min.z < -50 and out["trench_socket"]
    log("RESULT " + ("PASS" if ok else "FAIL"))
    return ok


def run():
    # The legacy FBX importer honours FbxImportUI (UCX_ hulls); Interchange ignores those options.
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    if os.environ.get("FR_IMPORT_CHECK") == "1":
        report(unreal.load_asset(PATH))
        return
    if eal.does_asset_exist(PATH):
        log("deleted old %s" % eal.delete_asset(PATH))
    task = unreal.AssetImportTask()
    task.filename = FBX
    task.destination_path = DIR
    task.destination_name = NAME
    task.automated = True
    task.save = False
    task.replace_existing = True
    opts = unreal.FbxImportUI()
    opts.automated_import_should_detect_type = False
    opts.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    opts.import_mesh = True
    opts.import_materials = False
    opts.import_textures = False
    opts.import_as_skeletal = False
    data = opts.static_mesh_import_data
    data.combine_meshes = True
    data.generate_lightmap_u_vs = False
    data.auto_generate_collision = False
    data.one_convex_hull_per_ucx = True
    data.convert_scene_unit = False
    data.build_nanite = False
    task.options = opts
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset(PATH)
    if mesh is None:
        log("RESULT FAIL import")
        return
    for i, slot in enumerate(mesh.get_editor_property("static_materials")):
        name = str(slot.material_slot_name)
        mesh.set_material(i, unreal.load_asset(SLOTS[name]))
    ns = mesh.get_editor_property("nanite_settings")
    ns.enabled = False
    sms.set_nanite_settings(mesh, ns, apply_changes=True)
    mesh.set_editor_property("allow_cpu_access", True)
    body = mesh.get_editor_property("body_setup")
    body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    sms.set_lod_group(mesh, "LargeProp", True)
    if sms.get_lod_count(mesh) == len(SCREEN):
        log("screen sizes set %s" % sms.set_lod_screen_sizes(mesh, SCREEN))
    sock = unreal.StaticMeshSocket(mesh)
    sock.set_editor_property("socket_name", "TrenchPort_Rear")
    sock.set_editor_property("relative_location", PORT)
    sock.set_editor_property("relative_rotation", PORT_ROT)
    mesh.add_socket(sock)
    if report(mesh):
        log("saved %s" % eal.save_asset(PATH, only_if_is_dirty=False))


run()
