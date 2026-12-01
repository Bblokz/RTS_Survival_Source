"""Church POI assets: import the Blender kit (legacy FBX, UCX kept) into /Game/RTS_Survival/Blueprints/Environment/Berlin/Church
and build the two destructible Blueprints (children of BP_BerlinRuin_Base, as the ruin kit) with their nav boxes.

Kit: D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinChurch/Model/gen_church.py -> FBX/ +
church_kit.json. Run in the throwaway editor:  exec(open(<this>).read()); run()
Saves only packages in the Church folder (EditorAssetLibrary.save_asset / save_loaded_asset).
"""
import importlib
import json
import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/BerlinMap/ruinkit")
import ruin_blueprints_build as rb  # noqa: E402

importlib.reload(rb)

KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/BerlinChurch/Model/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Church"
RUIN_MATS = "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/"
MATS = (RUIN_MATS + "MI_BerlinRuin_Wall", RUIN_MATS + "MI_BerlinRuin_Rubble")
EAL = unreal.EditorAssetLibrary
# destructible pieces: mesh -> (Blueprint, death class suffix for rb.death_defaults, health, reduction)
DESTRUCTIBLE = {
    "SM_Church_Nave": ("BP_Church_Nave", "E2_ChurchNave", 14000, 20),
    "SM_Church_Tower": ("BP_Church_Tower", "E1_ChurchTower", 10000, 20),
}
# Owner (2026-12-01): the death goes straight down 350 cm and the piece stays (no tilt, no yaw), as the Victory column.
SINK_DEATH = dict(SinkDeltaZ=350.0, LeaveRemnant=True, SinkOnDeath=True,
                  SinkMinTilt=0.0, SinkMaxTilt=0.0, SinkMinYaw=0.0, SinkMaxYaw=0.0)


def kit():
    return json.load(open(KIT + "church_kit.json"))


def import_meshes(only=None):
    k = kit()
    names = [n for n in k["meshes"] if not only or n in only]
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for name in names:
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
            data.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
            path = HOME + "/" + name
            if EAL.does_asset_exist(path):
                aid = unreal.load_asset(path).get_editor_property("asset_import_data")
                aid.set_editor_property("vertex_color_import_option", unreal.VertexColorImportOption.REPLACE)
                aid.set_editor_property("auto_generate_collision", False)
                aid.set_editor_property("one_convex_hull_per_ucx", True)
                aid.set_editor_property("generate_lightmap_u_vs", False)
            task = unreal.AssetImportTask()
            task.filename = KIT + "FBX/" + name + ".fbx"
            task.destination_path = HOME
            task.destination_name = name
            task.automated = True
            task.save = False
            task.replace_existing = True
            task.options = ui
            unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    bad = []
    for name in names:
        mesh = unreal.load_asset(HOME + "/" + name)
        assert mesh is not None, "import made nothing for " + name
        nslots = len(mesh.get_editor_property("static_materials"))
        for i in range(nslots):
            mesh.set_material(i, unreal.load_asset(MATS[min(i, 1)]))
        mesh.set_editor_property("light_map_coordinate_index", 1)
        if not name.startswith("SM_Church_Gravestone"):
            mesh.set_editor_property("light_map_resolution", 128 if name in DESTRUCTIBLE else 64)
        mesh.modify()
        EAL.save_asset(mesh.get_path_name(), False)
        box = mesh.get_bounding_box()
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        lo, hi = k["meshes"][name]["bounds_m_unreal"]
        err = max(abs(box.min.x - lo[0] * 100), abs(box.max.x - hi[0] * 100), abs(box.min.y - lo[1] * 100),
                  abs(box.max.y - hi[1] * 100), abs(box.min.z - lo[2] * 100), abs(box.max.z - hi[2] * 100))
        vc = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem).has_vertex_colors(mesh)
        print("%-26s slots %d hulls %2d (kit %2d) bounds err %.1f cm vc %s" % (name, nslots, hulls,
                                                                              k["meshes"][name]["hulls"], err, vc))
        if err > 5.0 or hulls != k["meshes"][name]["hulls"] or not vc:
            bad.append(name)
    print("import problems:", bad or "none")
    return bad


def _nav_box(comp, b, keep):
    cx, cy, z0, z1, hx, hy, yaw = b
    comp.set_editor_property("component_tags", [rb.REMNANT_NAV_TAG] if keep else [])
    comp.set_editor_property("relative_location", unreal.Vector(cx, cy, (z0 + z1) * 0.5))
    comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0.0, pitch=0.0, yaw=yaw))
    comp.set_editor_property("box_extent", unreal.Vector(hx, hy, (z1 - z0) * 0.5))
    comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    comp.set_editor_property("generate_overlap_events", False)
    comp.set_editor_property("can_ever_affect_navigation", True)
    comp.set_editor_property("dynamic_obstacle", True)
    comp.set_editor_property("area_class_override", unreal.NavArea_Null)
    comp.set_editor_property("use_system_default_obstacle_area_class", False)
    comp.set_editor_property("visible", False)
    comp.set_editor_property("hidden_in_game", True)


def build_blueprints():
    k = kit()
    rb.BLUEPRINTS = HOME            # get_or_create_blueprint reads this global at call time
    base = unreal.load_asset(rb.ROOT + "Blueprints/" + rb.BASE_NAME)
    assert base is not None, "BP_BerlinRuin_Base missing"
    graph_death = rb.base_death_ready(base)
    pieces = rb.debris_meshes()
    out = {}
    for mesh_name, (bp_name, suffix, health, reduction) in DESTRUCTIBLE.items():
        mesh = unreal.load_asset(HOME + "/" + mesh_name)
        boxes = k["meshes"][mesh_name]["nav_boxes"]
        bp, created = rb.get_or_create_blueprint(bp_name, base)
        named = rb.ensure_components(bp, len(boxes))
        rb.setup_mesh_template(named["StaticMesh"][1], mesh)
        rb.setup_holes_template(named["WallHoleDamage"][1], "hero", False, pieces, graph_death, suffix)
        for i, b in enumerate(boxes):
            _nav_box(named["NavBlock_%02d" % i][1], b, graph_death)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        cdo = unreal.get_default_object(bp.generated_class())
        cdo.set_editor_property("health", float(health))
        cdo.set_editor_property("damage_reduction", float(reduction))
        hulls = rb.hull_boxes(mesh)
        cdo.set_editor_property("aim_offset_points", rb.aim_points(hulls, 6))
        if graph_death:
            values, info = rb.death_defaults(suffix, mesh)
            values.update(SINK_DEATH)
            for key, value in values.items():
                cdo.set_editor_property(key, value)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        saved = EAL.save_loaded_asset(bp, False)
        assert saved, "save failed " + bp_name
        out[bp_name] = dict(created=created, saved=bool(saved), boxes=len(boxes), hulls=len(hulls),
                            graph_death=graph_death)
        print(bp_name, out[bp_name])
    return out


def apply_sink_death():
    """Only the sink values (SINK_DEATH) on the two saved Blueprints; components, holes and health stay as built."""
    out = {}
    for bp_name, _suffix, _health, _reduction in DESTRUCTIBLE.values():
        bp = unreal.load_asset(HOME + "/" + bp_name)
        cdo = unreal.get_default_object(bp.generated_class())
        before = {k: cdo.get_editor_property(k) for k in SINK_DEATH}
        for key, value in SINK_DEATH.items():
            cdo.set_editor_property(key, value)
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        assert EAL.save_loaded_asset(bp, False), "save failed " + bp_name
        cdo = unreal.get_default_object(bp.generated_class())
        out[bp_name] = dict(before=before, after={k: cdo.get_editor_property(k) for k in SINK_DEATH})
        print("CHURCH_SINK", bp_name, out[bp_name])
    return out


def run(only=None):
    bad = import_meshes(only)
    if not only or any(n in DESTRUCTIBLE for n in only):
        build_blueprints()
    return bad
