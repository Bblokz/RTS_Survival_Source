"""SK_Greenhouse round 2 kit (owner 2026-12-10): tall greenhouse walls, low walls that break, fallen roof glass.

Owner: "We need large walls created to really make it feel like we're inside this greenhouse. And also maybe some
smaller walls that can be destructible as well, and pieces of the glass roof that have fallen that are crushable."

- Meshes: D:/Blender/.../CustomMapItems/Environment/Greenhouse/Model/gen_gh_r2.py (r2_out/*.fbx, gh_r2_kit.json), four
  groups:
    static  SM_GH_Curtain_*, SM_GH_Post_Tall, SM_GH_Pylon_*, SM_GH_DomeRib_Tall: instanced kit walls like round 1
            (Greenhouse/Kit, the round 1 kit materials, hulls only up to 8 m);
    coverM  SM_GH_Cover_*: Blueprints BP_GH_Cover_*, AnySide: medium and heavy vehicles of every player break them,
            light vehicles and infantry go round, shells cut holes, they crumble in place;
    glass   SM_GH_RoofFall_*: Blueprints BP_GH_RoofFall_*, AnyVehicle: every vehicle crushes them, infantry go round;
    debris  SM_GH_Debris_*: rubble of the two groups above.
- Blueprints are copies of BP_Dest_PostApo_ConcreteFence on the fence breach system, like the cathedral cover pieces
  (dom_r6_build.py) and statues (dom_r5_build.py); Docs/Environment/WallChunkDamage.md. Folder Greenhouse/Cover.
- Shell holes need masked field materials, one per mesh slot: step_materials() makes opaque steel and glass masters
  (the kit's glass is translucent and its steel an instance of the crane steel) and the field copies of all four.
- Health in play comes from the Blueprints' own table Cover/DT_GH_Cover (the copied construction script reads a table).

Run in an editor that has no placed piece loaded (stale per-instance override trap), before the map step:
    import gh_r2_build as R2; print(R2.run())
"""
import json
import os
import sys

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/"
for _p in (TOOLS + "SkirmishMaps", TOOLS + "BerlinMap/garden", TOOLS + "WallChunks"):
    if _p not in sys.path:
        sys.path.insert(0, _p)
import gh_map_build as GM                      # noqa: E402  (kit folder, material helpers)
import garden_walls_build as GW                # noqa: E402  (source Blueprint, dust, sound settings)
import make_wall_field_holes_material as F     # noqa: E402  (field master builder)

EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
ENV = "/Game/RTS_Survival/Blueprints/Environment/"
KIT_HOME = GM.KIT_HOME
MATS = KIT_HOME + "/Materials"
HOME = ENV + "Greenhouse/Cover"
SRC = GM.KIT_SRC + "r2_out/"
KIT_FILE = GM.KIT_SRC + "gh_r2_kit.json"
SHARED_DT = ENV + "DestructableEnvActor/DestructableData/DT_RTS_DestructableEnvActorData"
DT_PATH = HOME + "/DT_GH_Cover"
NAV = "/Game/RTS_Survival/Blueprints/Nav/SpecificNavTypeBlockers/"
OUT = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/"
EDITS = OUT + "r2_health_pin_edits.json"
REPORT = OUT + "r2_build_report.json"
METAL_SOUND = "/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingMetal/MetalObject/Cue_MetalObj_Destruction"

# slot -> (material on the intact Blueprint mesh, field instance, rebar, inner colour, inner darken)
SLOTS = {
    "M_GH_Concrete": ("M_GH_Concrete", "MI_GH_Concrete_HolesField", 0.6, (0.10, 0.095, 0.09), 0.65),
    "M_GH_Steel": ("M_GH_SteelSolid", "MI_GH_Steel_HolesField", 0.0, (0.07, 0.045, 0.03), 0.6),
    "M_GH_Glass": ("M_GH_GlassPane", "MI_GH_Glass_HolesField", 0.0, (0.10, 0.15, 0.13), 0.0),   # translucent: glass_field()
    "M_GH_Soil": ("M_GH_Soil", "MI_GH_Soil_HolesField", 0.0, (0.08, 0.06, 0.04), 0.6),
}
DEBRIS = {
    "concrete": ["SM_GH_Debris_Concrete_%d" % i for i in range(4)],
    "glass": ["SM_GH_Debris_Glass_%d" % i for i in range(4)],
    "steel": ["SM_GH_Debris_Steel_%d" % i for i in range(2)],
}
# group -> (breach args, baked nav area of the Blueprint's own modifier, debris kinds, sound)
GROUPS = {
    # dom_r6_build coverM: masonry that slows a medium tank to under half its speed.
    "coverM": ({"AnySide": 1, "Crumble": 1, "MeshNoNav": "StaticMesh", "SideMargin": 40, "VSlope": 0.35, "EdgeBand": 60,
                "StubHeight": 18, "RubblePieces": 18, "RubbleMaxScale": 1.4, "MediumShare": 0.45, "HeavyShare": 0.7},
               NAV + "RTS_NavArea_BlockCharLight", ("concrete", "concrete", "steel"), GW.SOUND),
    # dom_r5_build statues (AnyVehicle) with the wire fence's light values: bars and glass cost little momentum.
    "glass": ({"AnyVehicle": 1, "Crumble": 1, "MeshNoNav": "StaticMesh", "SideMargin": 30, "VSlope": 0.2, "EdgeBand": 30,
               "StubHeight": 5, "RubblePieces": 12, "RubbleMaxScale": 1.3, "LightShare": 0.7, "MediumShare": 0.85,
               "HeavyShare": 0.9, "NoDecal": 1, "DustScale": 0.4, "TopDelay": 0.15, "TopDuration": 0.25},
              NAV + "RTS_NavArea_BlockCharLight", ("glass", "glass", "steel"), METAL_SOUND),
}
# mesh -> health; a mesh not listed takes its group's default. Health in play comes from DT_GH_Cover.
HEALTH = {"SM_GH_Cover_Low_A": 480.0, "SM_GH_Cover_Low_B": 420.0, "SM_GH_Cover_Low_C": 360.0,
          "SM_GH_Cover_Corner_A": 520.0, "SM_GH_Cover_Bench_A": 640.0, "SM_GH_Cover_Bench_B": 460.0,
          "SM_GH_Cover_Med_A": 560.0, "SM_GH_Cover_Med_B": 500.0,
          "SM_GH_RoofFall_A": 220.0, "SM_GH_RoofFall_B": 300.0, "SM_GH_RoofFall_C": 200.0, "SM_GH_RoofFall_D": 240.0,
          "SM_GH_RoofFall_E": 140.0,
          # round 2d: hexagon cover walls (a 4 m side, a 2 + 2 m corner) and whole roof cells
          "SM_GH_Cover_Hex_A": 600.0, "SM_GH_Cover_Hex_B": 540.0, "SM_GH_Cover_HexCorner_A": 620.0,
          "SM_GH_Cover_HexCorner_B": 500.0, "SM_GH_RoofFall_Hex_A": 180.0, "SM_GH_RoofFall_Hex_B": 280.0,
          "SM_GH_RoofFall_Hex_C": 200.0}
GROUP_HEALTH = {"coverM": 480.0, "glass": 200.0}


def load_kit():
    return json.load(open(KIT_FILE))["meshes"]


def bp_name(mesh_name):
    return "BP_" + mesh_name[3:]                # SM_GH_Cover_Low_A -> BP_GH_Cover_Low_A


def row_name(mesh_name):
    return "Dest_" + mesh_name[3:]


def health_of(mesh_name, spec):
    return HEALTH.get(mesh_name, GROUP_HEALTH[spec["group"]])


def home_of(spec):
    return KIT_HOME if spec["group"] == "static" else HOME


# ================================================================================================== materials
def glass_field(master_path, rebuild=False):
    """`<master>_WallHolesField` for the translucent pane glass. The shared field_master_for makes a masked copy, which
    would turn the panes opaque again; this copy stays translucent and the hole mask goes into its opacity instead.
    The breach code only sets the field parameters on the material, it does not ask for a blend mode."""
    PROP = unreal.MaterialProperty
    target = master_path + F.SUFFIX
    if EAL.does_asset_exist(target) and not rebuild:
        return unreal.load_asset(target)
    if EAL.does_asset_exist(target):
        EAL.delete_asset(target)
    material = EAL.duplicate_asset(master_path, target)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)      # while the mask is wired
    failed = F._inject(material, keep_source_opacity=False)
    visible = MEL.get_material_property_input_node(material, PROP.MP_OPACITY_MASK)
    visible_out = MEL.get_material_property_input_node_output_name(material, PROP.MP_OPACITY_MASK)
    opacity = MEL.get_material_property_input_node(material, PROP.MP_OPACITY)
    opacity_out = MEL.get_material_property_input_node_output_name(material, PROP.MP_OPACITY)
    if visible is None or opacity is None:
        raise RuntimeError("%s: no hole mask (%s) or no opacity (%s)" % (target, visible, opacity))
    cut = MEL.create_material_expression(material, unreal.MaterialExpressionMultiply, 900, 1100)
    links = [MEL.connect_material_expressions(opacity, opacity_out, cut, "A"),
             MEL.connect_material_expressions(visible, visible_out, cut, "B"),
             MEL.connect_material_property(cut, "", PROP.MP_OPACITY)]
    failed += links.count(False)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)
    material.set_editor_property("translucency_pass", unreal.MaterialTranslucencyPass.MTP_BEFORE_DOF)
    material.set_editor_property("two_sided", False)
    material.set_editor_property("used_with_instanced_static_meshes", True)
    material.set_editor_property("used_with_niagara_mesh_particles", True)
    MEL.recompile_material(material)
    EAL.save_loaded_asset(material, False)
    unreal.log("WALL_FIELD master %s failed_links=%d ps=%d (translucent)"
               % (target, failed, MEL.get_statistics(material).num_pixel_shader_instructions))
    if failed:
        raise RuntimeError("%s: %d links failed" % (target, failed))
    return material


def step_materials(rebuild=False):
    """Opaque masters for steel and glass, the masked field copy of each slot master and one two-sided field instance
    per slot. Returns slot -> (intact material path, field instance path)."""
    import gh_pbr                                # the surfaces themselves: gh_pbr.py (2026-12-10)
    GM.kit_materials(rebuild)                    # M_GH_Concrete, M_GH_SteelSolid, M_GH_Soil (and the static kit's)
    GM._master("M_GH_GlassSolid", gh_pbr.glass_solid(), rebuild=rebuild)      # kept: the opaque look, no piece uses it now
    GM._master("M_GH_GlassPane", gh_pbr.glass_pane(), unreal.BlendMode.BLEND_TRANSLUCENT, False, rebuild=rebuild)
    out = {}
    for slot, (master, instance, rebar, inner, darken) in SLOTS.items():
        glass = slot == "M_GH_Glass"
        field = glass_field(MATS + "/" + master, rebuild) if glass else F.field_master_for(MATS + "/" + master, rebuild=rebuild)
        path = MATS + "/" + instance
        mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            instance, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        MEL.set_material_instance_parent(mi, field)
        MEL.set_material_instance_scalar_parameter_value(mi, F.REBAR, float(rebar))
        MEL.set_material_instance_scalar_parameter_value(mi, F.INNER_DARKEN, float(darken))
        MEL.set_material_instance_vector_parameter_value(mi, F.INNER_COLOR, unreal.LinearColor(inner[0], inner[1], inner[2], 1.0))
        overrides = mi.get_editor_property("base_property_overrides")
        overrides.set_editor_property("override_two_sided", True)
        overrides.set_editor_property("two_sided", not glass)      # panes are modelled with two faces (pane2)
        mi.set_editor_property("base_property_overrides", overrides)
        MEL.update_material_instance(mi)
        EAL.save_loaded_asset(mi, False)
        out[slot] = (MATS + "/" + master, path)
    return out


# ===================================================================================================== import
def step_import(only=None, force=False):
    kit = load_kit()
    names = [n for n in kit if not only or n in only]
    todo = [n for n in names if force or not EAL.does_asset_exist(home_of(kit[n]) + "/" + n)]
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
            task.destination_path = home_of(kit[name])
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = True
            task.options = ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    kit_mats = GM.kit_materials(False)
    solid = {slot: unreal.load_asset(MATS + "/" + SLOTS[slot][0]) for slot in SLOTS}
    for name in todo:
        mesh = unreal.load_asset(home_of(kit[name]) + "/" + name)
        if mesh is None:
            log.append(name + ": NOT IMPORTED")
            continue
        mats = kit_mats if kit[name]["group"] == "static" else solid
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


def step_slot_materials():
    """The intact material of every breakable and debris mesh, set again from SLOTS (meshes that were not imported in
    this run keep an older one otherwise). Returns the meshes it changed."""
    kit, changed = load_kit(), []
    solid = {slot: unreal.load_asset(MATS + "/" + SLOTS[slot][0]) for slot in SLOTS}
    for name, spec in kit.items():
        if spec["group"] == "static":
            continue
        mesh = unreal.load_asset(home_of(spec) + "/" + name)
        if mesh is None:
            continue
        dirty = False
        for i, sm in enumerate(mesh.get_editor_property("static_materials")):
            want = solid.get(str(sm.get_editor_property("material_slot_name")))
            if want is not None and mesh.get_material(i) != want:
                mesh.set_material(i, want)
                dirty = True
        if dirty:
            mesh.modify()
            EAL.save_asset(mesh.get_path_name(), False)
            changed.append(name)
    return changed


def verify(lines=False):
    """Read-only: every mesh against gh_r2_kit.json (bounds, triangles, slots, hulls) and the Blueprints' settings."""
    out, bad = [], []
    for name, want in load_kit().items():
        path = home_of(want) + "/" + name
        mesh = unreal.load_asset(path) if EAL.does_asset_exist(path) else None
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
            m = mesh.get_material(i)
            pairs.append(str(sm.get_editor_property("material_slot_name")) + "=" + (m.get_name() if m else "None"))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        if err > 2.0:
            bad.append("%s: bounds off by %.1f cm" % (name, err))
        if tris != want["tris"]:
            bad.append("%s: %d triangles, wanted %d" % (name, tris, want["tris"]))
        if [p.split("=")[0] for p in pairs] != want["slots"]:
            bad.append("%s: slots %s, wanted %s" % (name, pairs, want["slots"]))
        if any(p.endswith("=None") or p.endswith("=WorldGridMaterial") for p in pairs):
            bad.append("%s: unbound slot %s" % (name, pairs))
        if hulls != want["hulls"]:
            bad.append("%s: hulls %d of %d" % (name, hulls, want["hulls"]))
        extra = ""
        if want["group"] in GROUPS:
            bp_path = HOME + "/" + bp_name(name)
            if not EAL.does_asset_exist(bp_path):
                bad.append(bp_name(name) + ": Blueprint missing")
            else:
                cdo = unreal.get_default_object(unreal.load_asset(bp_path).generated_class())
                comps = [c.get_class().get_name() for c in cdo.get_components_by_class(unreal.ActorComponent)] if hasattr(cdo, "get_components_by_class") else []
                extra = " bp health %.0f" % cdo.get_editor_property("health")
        out.append("%s (%.0f, %.0f, %.0f) tris %d hulls %d %s%s" % (
            name, box.max.x - box.min.x, box.max.y - box.min.y, box.max.z - box.min.z, tris, hulls, " ".join(pairs), extra))
    return "\n".join((out if lines else []) + ["%d meshes checked" % len(out), "PROBLEMS: %s" % (bad or "none")])


# ================================================================================================== Blueprints
def ensure_piece(name, mesh_name, health, aim):
    path = HOME + "/" + name
    bp = unreal.load_asset(path) if EAL.does_asset_exist(path) else EAL.duplicate_asset(GW.SOURCE_BP, path)
    if bp is None:
        raise RuntimeError("could not create " + path)
    comp = GW._mesh_template(bp)
    comp.set_editor_property("static_mesh", unreal.load_asset(HOME + "/" + mesh_name))
    comp.set_editor_property("override_materials", [])
    comp.set_editor_property("relative_location", unreal.Vector(0, 0, 0))
    comp.set_editor_property("relative_rotation", unreal.Rotator(0, 0, 0))
    comp.set_editor_property("relative_scale3d", unreal.Vector(1, 1, 1))
    comp.set_editor_property("receives_decals", False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("health", float(health))
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(float(x), float(y), float(z)) for x, y, z in aim])
    return bp


def step_pieces(save=True, only=None):
    done = []
    for mesh_name, spec in load_kit().items():
        if spec["group"] not in GROUPS or (only and mesh_name not in only):
            continue
        args, nav_area, debris_kinds, sound = GROUPS[spec["group"]]
        name, health = bp_name(mesh_name), health_of(mesh_name, spec)
        bp = ensure_piece(name, mesh_name, health, spec["aim_cm"])
        thickness = float(spec["thickness_cm"])
        extra = " ".join("%s=%s" % kv for kv in args.items())
        line = ";".join("%d,%d" % (round(x), round(y)) for x, y in spec["path_cm"])
        # One hole material per mesh slot, in slot order: a slot left out is never cut and stays standing.
        field = "|".join(MATS + "/" + SLOTS[slot][1] for slot in spec["slots"])
        debris = "|".join(HOME + "/" + m for kind in debris_kinds for m in DEBRIS[kind])
        command = ("RTS.WallBreach.ConfigureRusWall Blueprint=%s/%s Materials=%s Path=%s Thickness=%d NavHalfDepth=%d %s "
                   "SetDebris=%s NavArea=%s Dust=%s Sound=%s Attenuation=%s Concurrency=%s%s"
                   % (HOME, name, field, line, thickness, thickness / 2.0 + 15.0, extra, debris, nav_area, GW.DUST,
                      sound, GW.ATTENUATION, GW.CONCURRENCY, "" if save else " NoSave=1"))
        unreal.log_warning("GH_R2 " + command)
        unreal.SystemLibrary.execute_console_command(None, command)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("health", float(health))
        if save:
            EAL.save_loaded_asset(bp, False)
        done.append(name)
    return done


def step_health():
    """Own health table and the copied GetDataTableRow pins pointed at it (garden_walls_health.py)."""
    kit = load_kit()
    pieces = [m for m, spec in kit.items() if spec["group"] in GROUPS]
    table = unreal.load_asset(DT_PATH) if EAL.does_asset_exist(DT_PATH) else EAL.duplicate_asset(SHARED_DT, DT_PATH)
    wanted = {row_name(mesh): health_of(mesh, kit[mesh]) for mesh in pieces}
    rows = [{"Name": name, "Health": health} for name, health in wanted.items()]
    if not unreal.DataTableFunctionLibrary.fill_data_table_from_json_string(table, json.dumps(rows)):
        raise RuntimeError("could not fill " + DT_PATH)
    after = {row["Name"]: row["Health"] for row in json.loads(table.export_to_json_string())}
    if after != wanted:
        raise RuntimeError("table holds %s, wanted %s" % (after, wanted))
    if not EAL.save_loaded_asset(table, False):
        raise RuntimeError("could not save " + DT_PATH)
    entries = []
    for mesh in pieces:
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
    os.makedirs(OUT, exist_ok=True)
    report = {"materials": step_materials()}
    report["import"] = step_import(only, force)
    report["slot_materials"] = step_slot_materials()
    report["pieces"] = step_pieces(save, only)
    report["health"] = step_health() if save else "skipped (NoSave)"
    report["verify"] = verify()
    json.dump(report, open(REPORT, "w"), indent=1)
    return json.dumps(report, indent=1)
