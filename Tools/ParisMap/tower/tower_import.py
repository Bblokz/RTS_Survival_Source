"""Imports the Paris Tower into Unreal (commandlet: sh run_ue.sh .../tower_import.py). Rerunnable.

Blender source: CustomMapItems/Environment/ParisTower (generate_paris_tower.py -- --export). Makes, in
/Game/RTS_Survival/Blueprints/Environment/Paris/Tower: 1 small master with 4 instances, 18 static meshes with
hand-made LOD1/LOD2 and UCX hulls, BP_ParisTower_Stump, BP_ParisTower_Wreck and one BP per loose prop.
Set env PT_STAGES=mats,mesh,bp to run a part (inst = only the material instances). Report: Saved/Paris/tower/import_report.json
"""
import json
import os
import sys
import time

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/tower")
import tower_material  # noqa: E402

SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/ParisTower/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Paris/Tower"
TMP = "/Temp/ParisTowerLod"
OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/tower/"
STAGES = os.environ.get("PT_STAGES", "mats,mesh,bp").split(",")
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SUB = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
LIB = unreal.SubobjectDataBlueprintFunctionLibrary
KIT = json.load(open(SRC + "kit.json"))
REPORT = {}

MASTER = HOME + "/Materials/M_ParisTower_Iron"            # tower_material.py: large patches, soot, streaks under the joints
GRANITE = "/Game/RTS_Survival/Blueprints/Environment/OreMountains/A4Viaduct/MI_A4_Granite"
C = lambda r, g, b, a=1.0: unreal.LinearColor(r, g, b, a)                                 # noqa: E731
# slot: name, ash on flat faces, colours. Bias = rust, soot, streaks
SHARED = dict(Paint=C(0.080, 0.055, 0.038), Soot=C(0.007, 0.0065, 0.006))
MATS = {
    "PT_Iron": ("MI_ParisTower_Iron", 0.28, dict(Bias=C(-0.03, 0.08, 1.3))),
    "PT_Rust": ("MI_ParisTower_Rust", 0.25, dict(Bias=C(0.06, 0.04, 1.3))),
    "PT_Soot": ("MI_ParisTower_Soot", 0.20, dict(Bias=C(-0.05, 0.28, 1.3))),
    "PT_Plate": ("MI_ParisTower_Plate", 0.42, dict(Bias=C(-0.08, 0.10, 0.6), Paint=C(0.080, 0.065, 0.052))),
}
STUMP = ["LegNE", "LegNW", "LegSE", "LegSW", "Arches", "Floor", "Hanging"]
WRECK = ["DeckA", "DeckB", "WreckA", "WreckB", "Top"]
PROPS = ["GirderA", "GirderB", "Tangle", "Plates", "LiftCabin", "SpiralStair"]
DECKS = ("DeckA", "DeckB")


def save(obj):
    obj.modify()
    for _ in range(40):                     # another editor that has the map open can hold the file for a moment
        if unreal.EditorLoadingAndSavingUtils.save_packages([obj.get_outermost()], False):
            return
        time.sleep(6)
    raise RuntimeError("save failed " + obj.get_path_name())


def materials():
    out = {"PT_Stone": unreal.load_asset(GRANITE)}
    if "mats" in STAGES:
        save(tower_material.build(MASTER))
    for slot, (name, ash, values) in MATS.items():
        path = HOME + "/Materials/" + name
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else TOOLS.create_asset(
            name, HOME + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        if "mats" in STAGES or "inst" in STAGES:
            MEL.clear_all_material_instance_parameters(mi)
            MEL.set_material_instance_parent(mi, unreal.load_asset(MASTER))
            MEL.set_material_instance_scalar_parameter_value(mi, "AshAmount", ash)
            for k, v in {**SHARED, **values}.items():
                MEL.set_material_instance_vector_parameter_value(mi, k, v)
            MEL.update_material_instance(mi)
            save(mi)
        out[slot] = mi
    assert all(out.values()), out
    return out


def fbx_import(path, folder, name):
    """Legacy FBX: Interchange drops the UCX hulls."""
    ui = unreal.FbxImportUI()
    for k, v in (("import_mesh", True), ("import_as_skeletal", False), ("import_materials", False), ("import_textures", False),
                 ("import_animations", False), ("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)):
        ui.set_editor_property(k, v)
    d = ui.get_editor_property("static_mesh_import_data")
    for k, v in (("combine_meshes", True), ("auto_generate_collision", False), ("one_convex_hull_per_ucx", True),
                 ("generate_lightmap_u_vs", False), ("build_nanite", False),
                 ("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS),
                 ("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)):
        d.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    t.filename, t.destination_path, t.destination_name = path, folder, name
    t.automated, t.save, t.replace_existing, t.options = True, False, True, ui
    TOOLS.import_asset_tasks([t])
    mesh = unreal.load_asset(folder + "/" + name)
    if mesh is None:
        raise RuntimeError("import made nothing: " + path)
    return mesh


def assign(mesh, mats):
    slots = []
    for i, s in enumerate(mesh.get_editor_property("static_materials")):
        slot = str(s.get_editor_property("material_slot_name"))
        key = next((k for k in mats if slot.startswith(k)), None)
        if key is None:
            raise RuntimeError("unknown slot %s on %s" % (slot, mesh.get_name()))
        mesh.set_material(i, mats[key])
        slots.append(key)
    return slots


def one_mesh(short, mats):
    name = "SM_ParisTower_" + short
    k = KIT[name]
    path = HOME + "/Mesh/" + name
    if EAL.does_asset_exist(path):          # reimporting over a mesh with LODs left broken LODs before: start fresh
        old = unreal.load_asset(path)
        SMS.remove_lods(old)
    mesh = fbx_import(SRC + "FBX/" + name + ".FBX", HOME + "/Mesh", name)
    nan = mesh.get_editor_property("nanite_settings")
    nan.set_editor_property("enabled", False)
    mesh.set_editor_property("nanite_settings", nan)
    slots = assign(mesh, mats)
    for lod in (1, 2):
        src = fbx_import(SRC + "FBX/LOD/%s_LOD%d.FBX" % (name, lod), TMP, "%s_LOD%d" % (name, lod))
        assign(src, mats)
        got = SMS.set_lod_from_static_mesh(mesh, lod, src, 0, True)
        if got != lod:
            raise RuntimeError("LOD %d of %s failed: %s" % (lod, name, got))
    prop = short in PROPS
    # the hero shot starts 30 m from the tip: LOD0 holds until a piece is small on the screen
    SMS.set_lod_screen_sizes(mesh, [1.0, 0.14 if prop else 0.34, 0.05 if prop else 0.13])
    mesh.set_editor_property("light_map_coordinate_index", 0)
    body = mesh.get_editor_property("body_setup")
    hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
    if body is not None:
        # no hulls = no collision at all (arches, floor, hanging iron): never fall back to the triangles
        body.set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
    b = mesh.get_bounding_box()
    lo, hi = k["bounds_cm_unreal"]
    err = max(abs(a - c) for a, c in zip((b.min.x, b.min.y, b.min.z, b.max.x, b.max.y, b.max.z), lo + hi))
    tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
    lod_mats = [[SMS.get_lod_material_slot(mesh, i, s) for s in range(mesh.get_num_sections(i))] for i in range(len(tris))]
    names = [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]
    lod_names = [[names[j] for j in row] for row in lod_mats]
    save(mesh)
    ok = err < 3 and hulls == k["hulls"] and tris == k["tris"] and lod_names == k["slots"]
    REPORT[name] = dict(ok=ok, tris=tris, want=k["tris"], hulls=hulls, bounds_err_cm=round(err, 2), slots=slots, lod_slots=lod_names)
    print("TOWER mesh", name, "OK" if ok else "BAD", json.dumps(REPORT[name]))


def component(bp, cls, name):
    handles = SUB.k2_gather_subobject_data_for_blueprint(bp)
    for h in handles:
        d = LIB.get_data(h)
        if str(LIB.get_variable_name(d)) == name:
            return LIB.get_object_for_blueprint(d, bp)
    handle, fail = SUB.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=cls, blueprint_context=bp))
    if not fail.is_empty():
        raise RuntimeError("add %s: %s" % (name, fail))
    SUB.rename_subobject(handle, unreal.Text(name))
    return LIB.get_object_for_blueprint(LIB.get_data(handle), bp)


def blueprint(name, parts):
    path = HOME + "/" + name
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property("parent_class", unreal.Actor)
        bp = TOOLS.create_asset(name, HOME, unreal.Blueprint, f)
    rows = []
    for short in parts:
        c = component(bp, unreal.StaticMeshComponent, short)
        mesh = unreal.load_asset(HOME + "/Mesh/SM_ParisTower_" + short)
        c.set_editor_property("static_mesh", mesh)
        c.set_editor_property("mobility", unreal.ComponentMobility.STATIC)
        solid = KIT["SM_ParisTower_" + short]["hulls"] > 0
        # decks are ground (they answer the Landscape channel units drive on); the rest blocks; bare iron has no collision
        c.set_collision_profile_name("GroundNoBuilding" if short in DECKS else "BlockAll" if solid else "NoCollision")
        c.set_editor_property("can_ever_affect_navigation", solid)
        rows.append((short, str(c.get_collision_profile_name()), solid))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    REPORT[name] = rows
    print("TOWER bp", path, rows)


def main():
    mats = materials()
    if "mesh" in STAGES:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
        try:
            for short in os.environ.get("PT_MESHES", ",".join(STUMP + WRECK + PROPS)).split(","):
                one_mesh(short, mats)
        finally:
            unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    if "bp" in STAGES:
        blueprint("BP_ParisTower_Stump", STUMP)
        blueprint("BP_ParisTower_Wreck", WRECK)
        for p in PROPS:
            blueprint("BP_ParisTower_" + p, [p])
    if "mesh" in STAGES:
        old = json.load(open(OUT + "import_report.json")) if os.path.exists(OUT + "import_report.json") else {}
        REPORT.update({k: v for k, v in old.items() if k not in REPORT})
        json.dump(REPORT, open(OUT + "import_report.json", "w"), indent=1)
    print("TOWER import done, bad:", [n for n, r in REPORT.items() if isinstance(r, dict) and not r["ok"]])


main()
