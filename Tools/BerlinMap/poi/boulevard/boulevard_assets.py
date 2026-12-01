"""Boulevard airstrip C "Behelfspiste": import the Blender kit into /Game/RTS_Survival/Blueprints/Environment/Berlin/Boulevard.

    import importlib, sys; sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/poi/boulevard")
    import boulevard_assets as ba; importlib.reload(ba)
    ba.build()      # material instances + legacy FBX import (UCX kept) + per-slot materials; saves ONLY these packages

Kit: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinBoulevard/Model/gen_boulevard.py
(FBX/<name>.FBX, Boulevard_Report.txt = tris, UCX count, bounds, slot names). Materials are assigned by SLOT NAME.
Legacy FBX path (Interchange drops UCX hulls), as poi/start_crater.py import_kit.
"""
import re

import unreal

HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Boulevard"
KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinBoulevard/Model/"
EAL = unreal.EditorAssetLibrary
MESHES = ["SM_BLV_VictoryColumn", "SM_BLV_LampStump", "SM_BLV_RunwayDash", "SM_BLV_LandingT", "SM_BLV_WindSock",
          "SM_BLV_Revetment", "SM_BLV_StorchWreck", "SM_BLV_Il2_Parked", "SM_BLV_FlakSandbagRing"]

BG = "/Game/RTS_Survival/Blueprints/Environment/Landmarks/BrandenburgGate/"
FS = "/Game/RTS_Survival/Blueprints/Environment/Berlin/ForgeStation/"
# new material instances: name -> (parent, {vector param: rgb}, {scalar param: value})
NEW_MI = {
    "MI_BLV_Granite": (BG + "MI_BG_Sandstone", {"BG_StoneTint": (0.78, 0.78, 0.8)}, {}),
    "MI_BLV_Gilt": (BG + "M_BG_BronzePatina", {"BronzeDark": (0.36, 0.22, 0.04), "BronzeLight": (0.95, 0.7, 0.22),
                                               "VerdDark": (0.3, 0.2, 0.05), "VerdLight": (0.6, 0.45, 0.15)},
                    {"PatinaAmount": 0.08}),
    "MI_BLV_WhitePaint": (FS + "MI_FS_Canvas", {"BaseColor_Tint": (2.1, 2.1, 2.0)}, {}),
    "MI_BLV_SockCloth": (FS + "MI_FS_Canvas", {"BaseColor_Tint": (2.2, 0.75, 0.15)}, {}),
    "MI_BLV_StorchPaint": (FS + "MI_FS_PaintedSteel", {"BaseColor_Tint": (0.42, 0.46, 0.36)}, {}),
}
IRON = "/Game/RTS_Survival/Blueprints/Environment/Berlin/ReichstagRuin/Banners/Materials/MI_ShieldBanner_Iron"
SLOT_MAT = {
    "M_BLV_Granite": HOME + "/MI_BLV_Granite",
    "M_BLV_Sandstone": BG + "MI_BG_Sandstone",
    "M_BLV_Gilt": HOME + "/MI_BLV_Gilt",
    "M_BLV_Iron": IRON,
    "M_BLV_White": HOME + "/MI_BLV_WhitePaint",
    "M_BLV_Earth": "/Game/RTS_Survival/Blueprints/Environment/Berlin/DemeterPod/MI_DP_BerlinMud",
    "M_BLV_Bark": "/Game/RTS_Survival/Meshes/Nature/Trees/DeadTrees/Materials/MI_Env_DeadTree_1",
    "M_BLV_Camo": "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/FactoryMeshes/Materials/MI_SovietCamonet",
    "M_BLV_Paint": HOME + "/MI_BLV_StorchPaint",
    "M_BLV_Glass": IRON,
    "M_BLV_Cloth": HOME + "/MI_BLV_SockCloth",
    "M_Rus_IL2_Atlas": "/Game/RTS_Survival/Blueprints/Aircraft/RusAircraft/Sturmovic/Material/M_SturmovicAtlas",
    "M_RusSandBags_001": "/Game/SandBagPack/Materials/MI_Rus_SandBag_01",
}


def save(asset):
    assert EAL.save_asset(asset.get_path_name(), False), "save failed " + asset.get_path_name()


def make_mis():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    MEL = unreal.MaterialEditingLibrary
    for name, (parent_path, vecs, scal) in NEW_MI.items():
        path = HOME + "/" + name
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else \
            tools.create_asset(name, HOME, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        parent = unreal.load_asset(parent_path)
        assert parent is not None, parent_path
        MEL.set_material_instance_parent(mi, parent)
        for k, rgb in vecs.items():
            MEL.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(rgb[0], rgb[1], rgb[2], 1.0))
        for k, v in scal.items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        MEL.update_material_instance(mi)
        save(mi)
        print("MI", name, "parent", parent.get_name())


def report_kit():
    """{mesh: (ucx count, lo xyz, hi xyz, slots)} from Boulevard_Report.txt."""
    out = {}
    pat = re.compile(r"^(SM_BLV_\w+): \d+ tris, (\d+) UCX, bounds cm \(([-\d, ]+)\)\.\.\(([-\d, ]+)\), slots \[(.*)\]")
    for line in open(KIT + "Boulevard_Report.txt"):
        m = pat.match(line.strip())
        if m:
            lo = [float(v) for v in m.group(3).split(",")]
            hi = [float(v) for v in m.group(4).split(",")]
            out[m.group(1)] = (int(m.group(2)), lo, hi, [s.strip(" '") for s in m.group(5).split(",")])
    return out


def import_meshes():
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for name in MESHES:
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
            path = HOME + "/" + name
            if EAL.does_asset_exist(path):      # a replace-import reuses the stored import data
                aid = unreal.load_asset(path).get_editor_property("asset_import_data")
                aid.set_editor_property("auto_generate_collision", False)
                aid.set_editor_property("one_convex_hull_per_ucx", True)
                aid.set_editor_property("generate_lightmap_u_vs", False)
            task = unreal.AssetImportTask()
            task.filename = KIT + "FBX/" + name + ".FBX"
            task.destination_path = HOME
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = True
            task.options = ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")


def assign_and_verify():
    kit = report_kit()
    bad = []
    for name in MESHES:
        mesh = unreal.load_asset(HOME + "/" + name)
        assert mesh is not None, "import made nothing for " + name
        slots = mesh.get_editor_property("static_materials")
        names = []
        for i, s in enumerate(slots):
            sn = str(s.get_editor_property("material_slot_name"))
            mat_path = SLOT_MAT.get(sn) or SLOT_MAT.get(re.sub(r"_\d+$", "", sn))
            assert mat_path, "no material for slot %s on %s" % (sn, name)
            mat = unreal.load_asset(mat_path)
            assert mat is not None, mat_path
            mesh.set_material(i, mat)
            names.append("%s=%s" % (sn, mat.get_name()))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        if body and hulls:
            body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_DEFAULT)
        box = mesh.get_bounding_box()
        k_hulls, lo, hi, k_slots = kit[name]
        # UE mirrors Y on import: compare Y as a mirrored interval
        err = max(abs(box.min.x - lo[0]), abs(box.max.x - hi[0]), abs(box.min.y + hi[1]), abs(box.max.y + lo[1]),
                  abs(box.min.z - lo[2]), abs(box.max.z - hi[2]))
        line = "%s hulls %d (kit %d) bounds (%.0f %.0f %.0f)..(%.0f %.0f %.0f) err %.1f cm, %s" % (
            name, hulls, k_hulls, box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z, err, names)
        print(line)
        if hulls != k_hulls or err > 5.0:
            bad.append(line)
        mesh.modify()
        save(mesh)
    assert not bad, "kit mismatch: %s" % bad


def build():
    if not EAL.does_directory_exist(HOME):
        EAL.make_directory(HOME)
    make_mis()
    import_meshes()
    assign_and_verify()
    print("assets:", sorted(str(p).rsplit("/", 1)[1] for p in EAL.list_assets(HOME, False, False)))
