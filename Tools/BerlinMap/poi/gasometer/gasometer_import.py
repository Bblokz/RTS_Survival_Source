"""Imports the gasometer kit (Blender: BerlinGasometer/Model/gso_kit.py -> FBX/ + kit.json) and the four
DestroyedSteelTowers wrecks (LOD0 re-exports, gso_towers_lod0.py) into /Game/RTS_Survival/Blueprints/Environment/Berlin/
Gasometer, legacy FBX path (Interchange off, UCX kept), assigns materials and saves ONLY those packages.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/gasometer")
    import gasometer_import as gi; importlib.reload(gi); gi.run()
"""
import json

import unreal

MODEL = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinGasometer/Model/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Gasometer"
EAL = unreal.EditorAssetLibrary
STEEL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared/M_BF_Crane_WornSteel"
WALL = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Wall"
RUBBLE = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Rubble"
CONCRETE = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/MI_Berlin_Ruin_Concrete"
SLOTS = {  # per mesh: material per slot
    "SM_GSO_FrameStanding": (STEEL, CONCRETE),
    "SM_GSO_BasinWall_A": (WALL, RUBBLE), "SM_GSO_BasinWall_B": (WALL, RUBBLE), "SM_GSO_BasinWall_C": (WALL, RUBBLE),
    "SM_GSO_BreachRubble": (WALL, RUBBLE),
    "SM_GSO_RubbleFill": (RUBBLE, STEEL),     # kit slots 1 + 2 (slot 0 unused, dropped on import)
}
TOWER_SLOTS = {"MI_concrete": CONCRETE}
TOWER_SCALE = 0.01    # gso_towers_lod0.py exports in metres (default FBX units): 0.01 gives the source size in cm


def _import(fbx, name, vertex_colours=True, uniform_scale=1.0):
    ui = unreal.FbxImportUI()
    ui.set_editor_property("import_mesh", True)
    ui.set_editor_property("import_as_skeletal", False)
    ui.set_editor_property("import_materials", False)
    ui.set_editor_property("import_textures", False)
    ui.set_editor_property("import_animations", False)
    ui.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)
    data = ui.get_editor_property("static_mesh_import_data")
    data.set_editor_property("combine_meshes", True)
    data.set_editor_property("auto_generate_collision", False)
    data.set_editor_property("one_convex_hull_per_ucx", True)
    data.set_editor_property("generate_lightmap_u_vs", False)
    data.set_editor_property("import_uniform_scale", uniform_scale)
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    data.set_editor_property("vertex_color_import_option",
                             unreal.VertexColorImportOption.REPLACE if vertex_colours else
                             unreal.VertexColorImportOption.IGNORE)
    task = unreal.AssetImportTask()
    task.filename = fbx
    task.destination_path = HOME
    task.destination_name = name
    task.automated = True
    task.save = False
    task.replace_existing = True
    task.options = ui
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh = unreal.load_asset(HOME + "/" + name)
    assert mesh is not None, "import made nothing for " + name
    return mesh


def run(only=None):
    kit = json.load(open(MODEL + "kit.json"))
    towers = json.load(open(MODEL + "towers.json"))
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    report = {}
    try:
        for name, k in kit.items():
            if only and name not in only:
                continue
            mesh = _import(MODEL + "FBX/" + name + ".fbx", name)
            n = len(mesh.get_editor_property("static_materials"))
            mats = SLOTS.get(name, (STEEL,) * n)
            for i in range(n):
                mesh.set_material(i, unreal.load_asset(mats[min(i, len(mats) - 1)]))
            mesh.set_editor_property("light_map_coordinate_index", 1)
            box = mesh.get_bounding_box()
            body = mesh.get_editor_property("body_setup")
            hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
            lo, hi = k["bounds_cm_unreal"]
            err = max(abs(box.min.x - lo[0]), abs(box.max.x - hi[0]), abs(box.min.y - lo[1]), abs(box.max.y - hi[1]),
                      abs(box.min.z - lo[2]), abs(box.max.z - hi[2]))
            if hulls == 0 and k["hulls"] == 0 and body is not None:
                body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
            mesh.modify()
            ok = EAL.save_asset(HOME + "/" + name, only_if_is_dirty=False)
            report[name] = dict(hulls=hulls, kit_hulls=k["hulls"], bounds_err_cm=round(err, 1), saved=ok,
                                slots=n, mats=[mesh.get_material(i).get_name() for i in range(n)])
            print(name, report[name])
            assert err < 5.0, "bounds differ from the kit (mirror?) " + name
            assert hulls == k["hulls"], "hull count differs " + name
        for name, t in towers.items():
            if only and name not in only:
                continue
            mesh = _import(MODEL + "FBX/" + name + ".fbx", name, vertex_colours=False, uniform_scale=TOWER_SCALE)
            n = len(mesh.get_editor_property("static_materials"))
            for i in range(n):
                src = t["slots"][i] if i < len(t["slots"]) else ""
                mesh.set_material(i, unreal.load_asset(TOWER_SLOTS.get(src, STEEL)))
            box = mesh.get_bounding_box()
            mesh.modify()
            ok = EAL.save_asset(HOME + "/" + name, only_if_is_dirty=False)
            ext = [round(box.max.x - box.min.x), round(box.max.y - box.min.y), round(box.max.z - box.min.z)]
            bext = [round((t["blender_max"][i] - t["blender_min"][i]) * 100) for i in range(3)]
            report[name] = dict(extent_cm=ext, blender_extent_cm=bext, min=[round(box.min.x), round(box.min.y),
                                                                           round(box.min.z)], saved=ok)
            print(name, report[name])
            assert max(abs(ext[i] - bext[i]) for i in range(3)) < 10, "tower size differs from Blender " + name
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    json.dump(report, open("D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/gasometer/import_report.json", "w"), indent=1)
    return report
