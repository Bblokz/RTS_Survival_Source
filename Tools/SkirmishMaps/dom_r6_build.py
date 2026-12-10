"""SK_Domruine round 6 kit (owner 2026-12-09): cover debris and wall pieces that vehicles crush.

Owner: "add around 16 pieces of debris and pieces of wall that can be used as cover, but that are also procedurally
destructible, as well as crushable by medium vehicles, where light vehicles have to drive around them. Also make some
very large pieces that are only crushable by heavy vehicles."

- Meshes: D:/Blender/.../CustomMapItems/Environment/BerlinDom/Model/gen_dom_r6.py (r6_out/*.fbx, dom_r6_kit.json):
  16 x SM_DomCover_* and 4 x SM_DomBlock_*. Slots by NAME as in round 5 (StatueStone and M_BerlinRuin_Wall ->
  MI_BerlinRuin_Wall, M_BerlinRuin_Rubble -> MI_BerlinRuin_Rubble).
- Blueprints BP_DomCover_* / BP_DomBlock_*: copies of BP_Dest_PostApo_ConcreteFence on the fence breach system, like the
  statues and the Berlin garden walls (Docs/Environment/WallChunkDamage.md):
    BP_DomCover_*  AnySide: medium and heavy vehicles of every player break them, light vehicles and infantry go round;
    BP_DomBlock_*  AnySideHeavy: heavy vehicles of every player only (FWallTankBreachSettings::bAnySideHeavyBreaks,
                   UNavArea_BreachableAnySideHeavy; HeavyOnly + Unowned stay set for an editor built before that flag).
  Shell holes on MI_BerlinRuin_Wall_HolesField (one hole material per mesh slot), Crumble on death, health from their own
  table DT_DomCover. The wall line and its thickness come from the kit file (path_cm, thickness_cm).

Run in an editor that has no placed piece loaded (stale per-instance override trap), before the map step:
    import dom_r6_build as R6; print(R6.run())
"""
import json
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/garden")
import garden_walls_build as G     # noqa: E402  (paths of the ruin kit materials, breach dust and sound)

EAL = unreal.EditorAssetLibrary
SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/r6_out/"
KIT_COPY = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_r6_kit.json"
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
HOME = ENV + "Berlin/Dom/R6"
SLOT_MATS = {"StatueStone": G.WALL_MI, "M_BerlinRuin_Wall": G.WALL_MI, "M_BerlinRuin_Rubble": G.RUBBLE_MI}
WALL_CPD = (1.0, 0.9, 0.8, 0.7)            # dom_map_build.WALL_CPD: the tint of the Dom kit walls
SHARED_DT = ENV + "DestructableEnvActor/DestructableData/DT_RTS_DestructableEnvActorData"
DT_PATH = HOME + "/DT_DomCover"
NAV = "/Game/RTS_Survival/Blueprints/Nav/SpecificNavTypeBlockers/"
EDITS = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/r6_health_pin_edits.json"
REPORT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/r6_build_report.json"
STATUE_DEBRIS = [ENV + "Berlin/Dom/R5/SM_DomStatue_Debris_%d" % i for i in range(3)]
DEBRIS = "|".join(G.DEBRIS.split("|") + STATUE_DEBRIS)
# group -> (breach args, baked nav area). Masonry 60 cm and more: a medium is slowed to under half its speed.
GROUPS = {
    "coverM": ({"AnySide": 1, "Crumble": 1, "MeshNoNav": "StaticMesh", "SideMargin": 40, "VSlope": 0.35, "EdgeBand": 60,
                "StubHeight": 20, "RubblePieces": 20, "RubbleMaxScale": 1.4, "MediumShare": 0.45, "HeavyShare": 0.7},
               NAV + "RTS_NavArea_BlockCharLight"),
    "coverH": ({"AnySideHeavy": 1, "HeavyOnly": 1, "Unowned": 1, "Crumble": 1, "MeshNoNav": "StaticMesh", "SideMargin": 50,
                "VSlope": 0.3, "EdgeBand": 90, "StubHeight": 32, "RubblePieces": 30, "RubbleMaxScale": 2.0,
                "HeavyShare": 0.45},
               NAV + "RTS_NavArea_BlockCharLightMedium"),
}
# mesh -> health. Health in play comes from DT_DomCover.
HEALTH = {"SM_DomCover_Stub_A": 520.0, "SM_DomCover_Stub_B": 480.0, "SM_DomCover_Stub_C": 640.0,
          "SM_DomCover_Pier_A": 600.0, "SM_DomCover_Window_A": 680.0, "SM_DomCover_Corner_A": 700.0,
          "SM_DomCover_Corner_B": 820.0, "SM_DomCover_Arch_A": 560.0, "SM_DomCover_Slab_A": 500.0,
          "SM_DomCover_Blocks_A": 560.0, "SM_DomCover_Blocks_B": 600.0, "SM_DomCover_Drums_A": 620.0,
          "SM_DomCover_Drums_B": 700.0, "SM_DomCover_Pinnacle_A": 600.0, "SM_DomCover_Tracery_A": 580.0,
          "SM_DomCover_Bank_A": 720.0, "SM_DomBlock_Gable_A": 3200.0, "SM_DomBlock_Tower_A": 3800.0,
          "SM_DomBlock_PierFall_A": 3600.0, "SM_DomBlock_Vault_A": 3400.0}


def load_kit():
    return json.load(open(KIT_COPY))["meshes"]


def bp_name(mesh_name):
    return "BP_" + mesh_name[3:]                # SM_DomCover_Stub_A -> BP_DomCover_Stub_A


def row_name(mesh_name):
    return "Dest_" + mesh_name[3:]


def step_import(only=None, force=False):
    kit = load_kit()
    names = [n for n in kit if not only or n in only]
    todo = [n for n in names if force or not EAL.does_asset_exist(HOME + "/" + n)]
    log = ["skipped (exists): %d" % (len(names) - len(todo))]
    if not todo:
        return log
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for name in todo:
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
            data.set_editor_property("build_nanite", False)
            data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
            data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
            task = unreal.AssetImportTask()
            task.filename = SRC + name + ".fbx"
            task.destination_path = HOME
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = bool(force)
            task.options = ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    mats = {slot: unreal.load_asset(path) for slot, path in SLOT_MATS.items()}
    for name in todo:
        mesh = unreal.load_asset(HOME + "/" + name)
        if mesh is None:
            log.append(name + ": NOT IMPORTED")
            continue
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            slot = str(sm.get_editor_property("material_slot_name"))
            if mats.get(slot) is not None:
                mesh.set_material(i, mats[slot])
            else:
                log.append("%s: slot %d has an unknown name '%s'" % (name, i, slot))
        mesh.set_editor_property("light_map_coordinate_index", 1)
        mesh.set_editor_property("light_map_resolution", 64)
        mesh.modify()
        log.append("%s imported, saved=%s" % (name, EAL.save_asset(mesh.get_path_name(), False)))
    return log


def verify(lines=False):
    """Read-only: every mesh against dom_r6_kit.json (bounds, triangles, slots -> materials, hulls) and its Blueprint."""
    out, bad = [], []
    for name, want in load_kit().items():
        mesh = unreal.load_asset(HOME + "/" + name) if EAL.does_asset_exist(HOME + "/" + name) else None
        if mesh is None:
            bad.append(name + ": missing")
            continue
        box = mesh.get_bounding_box()
        lo, hi = want["min_cm"], want["max_cm"]
        err = max(abs(box.min.x - lo[0]), abs(box.max.x - hi[0]), abs(box.min.y - lo[1]), abs(box.max.y - hi[1]),
                  abs(box.min.z - lo[2]), abs(box.max.z - hi[2]))
        tris = mesh.get_num_triangles(0)
        pairs = []
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            slot = str(sm.get_editor_property("material_slot_name"))
            m = mesh.get_material(i)
            mname = m.get_name() if m else "None"
            pairs.append(slot + "=" + mname)
            if slot not in SLOT_MATS or mname != SLOT_MATS[slot].rsplit("/", 1)[1]:
                bad.append("%s: slot %s has %s" % (name, slot, mname))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        if err > 1.5:
            bad.append("%s: bounds off by %.1f cm" % (name, err))
        if tris != want["tris"]:
            bad.append("%s: %d triangles, wanted %d" % (name, tris, want["tris"]))
        if [p.split("=")[0] for p in pairs] != want["slots"]:
            bad.append("%s: slots %s, wanted %s" % (name, pairs, want["slots"]))
        if hulls != want["hulls"]:
            bad.append("%s: hulls %d of %d" % (name, hulls, want["hulls"]))
        if not EAL.does_asset_exist(HOME + "/" + bp_name(name)):
            bad.append(bp_name(name) + ": Blueprint missing")
        out.append("%s (%.0f, %.0f, %.0f) tris %d hulls %d %s" % (
            name, box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z, tris, hulls, " ".join(pairs)))
    return "\n".join((out if lines else []) + ["%d meshes checked" % len(out), "PROBLEMS: %s" % (bad or "none")])


def ensure_piece(name, mesh_name, health, aim):
    path = HOME + "/" + name
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(G.SOURCE_BP, path)
    if bp is None:
        raise RuntimeError("could not create " + path)
    comp = G._mesh_template(bp)
    comp.set_editor_property("static_mesh", unreal.load_asset(HOME + "/" + mesh_name))
    comp.set_editor_property("override_materials", [])
    comp.set_editor_property("relative_location", unreal.Vector(0, 0, 0))
    comp.set_editor_property("relative_rotation", unreal.Rotator(0, 0, 0))
    comp.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
    comp.set_editor_property("receives_decals", False)
    for index, value in enumerate(WALL_CPD):
        comp.set_default_custom_primitive_data_float(index, float(value))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("health", float(health))
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(float(x), float(y), float(z)) for x, y, z in aim])
    return bp


def step_pieces(save=True, only=None):
    done = []
    for mesh_name, spec in load_kit().items():
        if only and mesh_name not in only:
            continue
        args, nav_area = GROUPS[spec["group"]]
        name, health = bp_name(mesh_name), HEALTH[mesh_name]
        bp = ensure_piece(name, mesh_name, health, spec["aim_cm"])
        thickness = float(spec["thickness_cm"])
        extra = " ".join("%s=%s" % kv for kv in args.items())
        line = ";".join("%d,%d" % (round(x), round(y)) for x, y in spec["path_cm"])
        # One hole material per mesh slot: a slot left out is never cut and stays standing after a crumble.
        field = "|".join([G.FIELD_MI] * len(spec["slots"]))
        command = ("RTS.WallBreach.ConfigureRusWall Blueprint=%s/%s Materials=%s Path=%s Thickness=%d NavHalfDepth=%d %s "
                   "SetDebris=%s NavArea=%s Dust=%s Sound=%s Attenuation=%s Concurrency=%s%s"
                   % (HOME, name, field, line, thickness, thickness / 2.0 + 15.0, extra, DEBRIS, nav_area, G.DUST,
                      G.SOUND, G.ATTENUATION, G.CONCURRENCY, "" if save else " NoSave=1"))
        unreal.log_warning("DOM_R6 " + command)
        unreal.SystemLibrary.execute_console_command(None, command)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("health", float(health))
        if save:
            EAL.save_loaded_asset(bp, False)
        done.append(name)
    return done


def step_health():
    """Own health table and the copied GetDataTableRow pins pointed at it (garden_walls_health.py)."""
    table = unreal.load_asset(DT_PATH) if EAL.does_asset_exist(DT_PATH) else EAL.duplicate_asset(SHARED_DT, DT_PATH)
    wanted = {row_name(mesh): health for mesh, health in HEALTH.items()}
    rows = [{"Name": name, "Health": health} for name, health in wanted.items()]
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
        raise RuntimeError("could not fill " + DT_PATH)
    after = {row["Name"]: row["Health"] for row in json.loads(table.export_to_json_string())}
    if after != wanted:
        raise RuntimeError("table holds %s, wanted %s" % (after, wanted))
    if not EAL.save_loaded_asset(table, False):
        raise RuntimeError("could not save " + DT_PATH)
    entries = []
    for mesh in HEALTH:
        for graph in ("EventGraph", "UserConstructionScript"):
            for node in ["K2Node_GetDataTableRow_%d" % i for i in range(6)]:
                entries.append({"blueprint": HOME + "/" + bp_name(mesh),
                                "edits": [{"graph": graph, "node": node, "pin": "DataTable",
                                           "value": DT_PATH + "." + DT_PATH.split("/")[-1]},
                                          {"graph": graph, "node": node, "pin": "RowName", "value": row_name(mesh)}]})
    json.dump(entries, open(EDITS, "w"), indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.Blueprint.SetPinDefaults " + EDITS)
    return after


def run(only=None, force=False, save=True):
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    report = {"import": step_import(only, force)}
    report["pieces"] = step_pieces(save, only)
    report["health"] = step_health() if save else "skipped (NoSave)"
    report["verify"] = verify()
    json.dump(report, open(REPORT, "w"), indent=1)
    return json.dumps(report, indent=1)
