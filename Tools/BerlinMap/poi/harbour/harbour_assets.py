"""Imports the harbour assets (Blender: CustomMapItems/Environment/BerlinHarbour/Model/hb_assets.py -> FBX/) into
/Game/RTS_Survival/Blueprints/Environment/Berlin/Harbour and builds BP_Berlin_BargeSalvage. Saves only packages in
that folder. Legacy FBX path (Interchange off), UCX collision kept, SOCKET_ empties become mesh sockets.

    import sys, importlib; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/harbour")
    import harbour_assets as ha; importlib.reload(ha); ha.run()
"""
import json

import unreal

HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Harbour"
FBX = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinHarbour/Model/FBX/"
REPORT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinHarbour/Model/hb_assets.json"
EAL = unreal.EditorAssetLibrary
CRANE_SK = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Cranes/SovietCrane_2/SK_4Legged_SovietCrane"
T = "/Game/MilitaryAirport/Materials/Tileable/"
MATS = {
    "SM_Berlin_CraneBridgeWalk": {"Planks": T + "MI_Planks_1", "Rope": T + "MI_MetalRope"},
    "SM_Berlin_Barge": {"Hull": T + "MI_Metal_Plate_2", "Deck": T + "MI_Planks_2", "Cabin": T + "MI_Planks_1",
                        "Tarp": "/Game/MilitaryBaseCamp/Materials/MI_MilitaryTent"},
}
SCAV_BASE = "/Game/RTS_Survival/Blueprints/Environment/ScavengeObjects/BP_ScavengeableObject"
BARGE_BP = "BP_Berlin_BargeSalvage"
SCAV_TIME = 30.0


def import_mesh(name):
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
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
        data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
        task = unreal.AssetImportTask()
        task.filename = FBX + name + ".fbx"
        task.destination_path = HOME
        task.destination_name = name
        task.automated = True
        task.save = False
        task.replace_existing = True
        task.options = ui
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mesh = unreal.load_asset(HOME + "/" + name)
    assert mesh is not None, "import made nothing for " + name
    return mesh


def set_materials(mesh, mapping):
    out = []
    for i, sm in enumerate(mesh.get_editor_property("static_materials")):
        slot = str(sm.get_editor_property("material_slot_name"))
        path = mapping.get(slot)
        if path is None:
            # FBX slot names may carry a suffix; match on the prefix
            path = next((p for k, p in mapping.items() if slot.startswith(k)), None)
        if path is not None:
            mesh.set_material(i, unreal.load_asset(path))
        out.append((slot, mesh.get_material(i).get_name() if mesh.get_material(i) else None))
    return out


def crane_mapping():
    sk = unreal.load_asset(CRANE_SK)
    mapping = {}
    for m in sk.get_editor_property("materials"):
        slot = str(m.get_editor_property("material_slot_name"))
        mi = m.get_editor_property("material_interface")
        if mi is not None:
            mapping[slot] = mi.get_path_name()
    return mapping


def mesh_report(mesh):
    b = mesh.get_bounding_box()
    body = mesh.get_editor_property("body_setup")
    hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
    # StaticMesh.sockets is protected from python (memory headless-mesh-socket-python): list by an empty tag
    socks = [str(s.get_editor_property("socket_name")) for s in mesh.get_sockets_by_tag("")]
    return dict(bounds=[[round(v) for v in (b.min.x, b.min.y, b.min.z)], [round(v) for v in (b.max.x, b.max.y, b.max.z)]],
                hulls=hulls, sockets=socks, materials=len(mesh.get_editor_property("static_materials")))


def build_barge_bp():
    path = HOME + "/" + BARGE_BP
    parent = EAL.load_blueprint_class(SCAV_BASE)
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
    if bp is None:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(BARGE_BP, HOME, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    mesh_set = []
    for handle in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = lib.get_object_for_blueprint(lib.get_data(handle), bp)
        if isinstance(obj, unreal.StaticMeshComponent) and obj.get_name().startswith("Mesh"):
            obj.set_editor_property("static_mesh", unreal.load_asset(HOME + "/SM_Berlin_Barge"))
            obj.set_editor_property("can_ever_affect_navigation", False)
            mesh_set.append(obj.get_name())
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("scavenge_time", SCAV_TIME)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    saved = EAL.save_loaded_asset(bp, False)
    return dict(mesh_components=mesh_set, saved=saved, scavenge_time=cdo.get_editor_property("scavenge_time"),
                rewards=cdo.get_editor_property("give_player_resource_rewards"))


def run():
    if not EAL.does_directory_exist(HOME):
        EAL.make_directory(HOME)
    rep = {}
    blender = json.load(open(REPORT))
    for name in ("SM_4LeggedCrane_Fallen", "SM_Berlin_CraneBridgeWalk", "SM_Berlin_Barge"):
        mesh = import_mesh(name)
        mapping = crane_mapping() if name == "SM_4LeggedCrane_Fallen" else MATS[name]
        mats = set_materials(mesh, mapping)
        mesh.set_editor_property("light_map_coordinate_index", 1)
        if name == "SM_4LeggedCrane_Fallen":
            body = mesh.get_editor_property("body_setup")
            if body is not None:
                body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
        saved = EAL.save_asset(HOME + "/" + name, False)
        r = mesh_report(mesh)
        r.update(materials=mats, saved=saved, blender_ucx=blender[name].get("ucx"),
                 blender_bounds=blender[name].get("bounds_cm_blender"))
        rep[name] = r
        print(name, json.dumps(r))
    rep[BARGE_BP] = build_barge_bp()
    print(BARGE_BP, json.dumps(rep[BARGE_BP]))
    return rep
