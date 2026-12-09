"""SK_Domruine round 5 kit (owner 2026-12-09): side altars with candles, votive racks, crypt furniture and statues.

Owner: "create more altars with a lot of candles. in some rooms add some crypts ... I want statues to be created and
added throughout that can be crushed by vehicles and that are procedurally destructible."

- Meshes: D:/Blender/.../CustomMapItems/Environment/BerlinDom/Model/gen_dom_r5.py (r5_out/*.fbx, dom_r5_kit.json).
  Slots are mapped by NAME: StatueStone and M_BerlinRuin_Wall -> MI_BerlinRuin_Wall, M_BerlinRuin_Rubble ->
  MI_BerlinRuin_Rubble, Stone / Wax / Flame / Iron / Bone / CharWood -> the round 3 M_DomRitual_<slot>.
- Statues: Blueprints BP_DomStatue_A..F, copies of BP_Dest_PostApo_ConcreteFence like the Berlin garden walls
  (garden_walls_build.py; Docs/Environment/WallChunkDamage.md): DestructableEnvActor + WallHoleDamage (field shell
  holes on MI_BerlinRuin_Wall_HolesField, the statue's own chips as debris) + WallTankBreach with AnyVehicle = every
  vehicle of every player breaks it where its hull passes, infantry go round, Crumble = it falls to a stub with rubble
  when it dies. Health comes from the Blueprint's own table DT_DomStatues (the copied construction script reads a data
  table row; garden_walls_health.py explains the trap).

Run in an editor that has no placed statue loaded (stale per-instance override trap), before the map step:
    import dom_r5_build as R5; print(R5.run())
"""
import json
import os
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/garden")
import garden_walls_build as G     # noqa: E402  (paths of the ruin kit materials, breach dust and sound)

EAL = unreal.EditorAssetLibrary
SRC = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinDom/Model/r5_out/"
KIT_COPY = "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps/dom_r5_kit.json"
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
HOME = ENV + "Berlin/Dom/R5"
RITUAL = ENV + "Berlin/Dom/Ritual/M_DomRitual_"
SLOT_MATS = {"StatueStone": G.WALL_MI, "M_BerlinRuin_Wall": G.WALL_MI, "M_BerlinRuin_Rubble": G.RUBBLE_MI}
SLOT_MATS.update({slot: RITUAL + slot for slot in ("Stone", "Wax", "Flame", "Iron", "Bone", "CharWood")})
WALL_CPD = (1.0, 0.9, 0.8, 0.7)            # dom_map_build.WALL_CPD: the tint of the Dom kit walls
SHARED_DT = ENV + "DestructableEnvActor/DestructableData/DT_RTS_DestructableEnvActorData"
DT_PATH = HOME + "/DT_DomStatues"
EDITS = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/r5_health_pin_edits.json"
REPORT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Domruine/r5_build_report.json"
# Stone on a plinth: every vehicle breaks it, a light one is slowed most. Stub = the plinth's foot.
ARGS = {"AnyVehicle": 1, "Crumble": 1, "MeshNoNav": "StaticMesh", "NavHalfDepth": 80, "SideMargin": 30, "VSlope": 0.3,
        "EdgeBand": 40, "StubHeight": 24, "RubblePieces": 14, "RubbleMaxScale": 1.5, "LightShare": 0.5,
        "MediumShare": 0.7, "HeavyShare": 0.85}
# Blueprint: (mesh, health). Health in play comes from DT_DomStatues.
STATUES = {"BP_DomStatue_A": ("SM_DomStatue_A", 420.0), "BP_DomStatue_B": ("SM_DomStatue_B", 460.0),
           "BP_DomStatue_C": ("SM_DomStatue_C", 480.0), "BP_DomStatue_D": ("SM_DomStatue_D", 420.0),
           "BP_DomStatue_E": ("SM_DomStatue_E", 380.0), "BP_DomStatue_F": ("SM_DomStatue_F", 360.0)}
DEBRIS = "|".join(HOME + "/SM_DomStatue_Debris_%d" % i for i in range(5))


def load_kit():
    return json.load(open(KIT_COPY))["meshes"]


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
    """Read-only: every mesh against dom_r5_kit.json (bounds, triangles, slots -> materials, hulls)."""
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
        out.append("%s (%.0f, %.0f, %.0f) tris %d hulls %d %s" % (
            name, box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z, tris, hulls, " ".join(pairs)))
    for name in STATUES:
        if not EAL.does_asset_exist(HOME + "/" + name):
            bad.append(name + ": Blueprint missing")
    return "\n".join((out if lines else []) + ["%d meshes checked" % len(out), "PROBLEMS: %s" % (bad or "none")])


def ensure_statue(name, mesh_name, health, aim_z):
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
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(0.0, 0.0, float(z)) for z in aim_z])
    return bp


def step_statues(save=True):
    kit = load_kit()
    extra = " ".join("%s=%s" % kv for kv in ARGS.items())
    done = []
    for name, (mesh_name, health) in STATUES.items():
        spec = kit[mesh_name]
        side = float(spec["plinth_cm"][0])
        bp = ensure_statue(name, mesh_name, health, spec["aim_z_cm"])
        # One hole material per mesh slot (stone shell, rubble core): a slot left out is never cut, and the core of a
        # crumbled statue then stays standing at full height (seen in the breach test pictures, 2026-12-09).
        field = "|".join([G.FIELD_MI] * len(spec["slots"]))
        command = ("RTS.WallBreach.ConfigureRusWall Blueprint=%s/%s Materials=%s Path=0,%d;0,%d Thickness=%d %s "
                   "SetDebris=%s NavArea=%s Dust=%s Sound=%s Attenuation=%s Concurrency=%s%s"
                   % (HOME, name, field, -side / 2, side / 2, side, extra, DEBRIS, G.NAV_AREA, G.DUST, G.SOUND,
                      G.ATTENUATION, G.CONCURRENCY, "" if save else " NoSave=1"))
        unreal.log_warning("DOM_R5 " + command)
        unreal.SystemLibrary.execute_console_command(None, command)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("health", float(health))
        if save:
            EAL.save_loaded_asset(bp, False)
        done.append(name)
    return done


def row_name(blueprint):
    return "Dest_" + blueprint[3:]          # BP_DomStatue_A -> Dest_DomStatue_A


def step_health():
    """Own health table and the copied GetDataTableRow pins pointed at it (garden_walls_health.py)."""
    table = unreal.load_asset(DT_PATH) if EAL.does_asset_exist(DT_PATH) else EAL.duplicate_asset(SHARED_DT, DT_PATH)
    wanted = {row_name(bp): health for bp, (_, health) in STATUES.items()}
    rows = [{"Name": name, "Health": health} for name, health in wanted.items()]
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
        raise RuntimeError("could not fill " + DT_PATH)
    after = {row["Name"]: row["Health"] for row in json.loads(table.export_to_json_string())}
    if after != wanted:
        raise RuntimeError("table holds %s, wanted %s" % (after, wanted))
    if not EAL.save_loaded_asset(table, False):
        raise RuntimeError("could not save " + DT_PATH)
    entries = []
    for blueprint in STATUES:
        for graph in ("EventGraph", "UserConstructionScript"):
            for node in ["K2Node_GetDataTableRow_%d" % i for i in range(6)]:
                entries.append({"blueprint": HOME + "/" + blueprint,
                                "edits": [{"graph": graph, "node": node, "pin": "DataTable",
                                           "value": DT_PATH + "." + DT_PATH.split("/")[-1]},
                                          {"graph": graph, "node": node, "pin": "RowName", "value": row_name(blueprint)}]})
    json.dump(entries, open(EDITS, "w"), indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.Blueprint.SetPinDefaults " + EDITS)
    return after


def run(only=None, force=False, save=True):
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    report = {"import": step_import(only, force)}
    report["statues"] = step_statues(save)
    report["health"] = step_health() if save else "skipped (NoSave)"
    report["verify"] = verify()
    json.dump(report, open(REPORT, "w"), indent=1)
    return json.dumps(report, indent=1)
