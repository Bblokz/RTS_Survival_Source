"""Read-only: level actors of the template and Coop_Berlin that are not dressing, plus sizes of kit meshes.
Run as -run=pythonscript under a ue slot. Writes Saved/Paris/terrain/logs/probe_levels.json."""
import collections
import json

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/Paris/terrain/logs/probe_levels.json"
result = {}


def vec(v):
    return [round(v.x, 1), round(v.y, 1), round(v.z, 1)]


reg = unreal.AssetRegistryHelpers.get_asset_registry()
meshes = {}
for root in ("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Meshes", "/Game/DBK_Apartments", "/Game/ModernBridges",
             "/Game/ScorchedCity", "/Game/ApocalypticCity", "/Game/RTS_Survival/Blueprints/Environment/Berlin/Roads/Meshes",
             "/Game/Distant_buildings", "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Footprints"):
    reg.scan_paths_synchronous([root])
    for d in reg.get_assets_by_path(root, recursive=True):
        if str(d.asset_class_path.asset_name) == "StaticMesh":
            m = d.get_asset()
            if m:
                b = m.get_bounding_box()
                meshes[str(d.package_name)] = [vec(b.min), vec(b.max), m.get_num_triangles(0), m.get_num_lods()]
result["meshes"] = meshes
for path in ("/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopyMap", "/Game/RTS_Survival/Maps/COOP/Coop_Berlin"):
    unreal.EditorLoadingAndSavingUtils.load_map(path)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    counts = collections.Counter(a.get_class().get_name() for a in actors)
    rows = []
    for a in actors:
        name = a.get_class().get_name()
        if counts[name] > 8:
            continue
        rows.append([a.get_actor_label(), name, vec(a.get_actor_location()), [round(v, 1) for v in (
            a.get_actor_rotation().roll, a.get_actor_rotation().pitch, a.get_actor_rotation().yaw)],
            vec(a.get_actor_scale3d()), str(a.get_folder_path())])
    ws = world.get_world_settings()
    extra = {}
    for prop in ("default_game_mode", "navigation_system_config", "kill_z", "force_no_precomputed_lighting"):
        try:
            extra[prop] = str(ws.get_editor_property(prop))
        except Exception as error:
            extra[prop] = "ERR %s" % error
    for a in actors:
        n = a.get_class().get_name()
        if n in ("DirectionalLight", "SkyLight"):
            c = a.light_component
            extra[n] = [c.get_editor_property("intensity"), str(c.get_editor_property("light_color")), str(a.get_actor_rotation())]
            if n == "DirectionalLight":
                lf = c.get_editor_property("light_function_material")
                extra["light_function"] = lf.get_path_name() if lf else None
        if isinstance(a, unreal.RecastNavMesh):
            extra.setdefault("nav", []).append([a.get_actor_label(), str(a.get_editor_property("runtime_generation"))])
        if isinstance(a, unreal.Landscape):
            extra["landscape"] = [str(a.get_editor_property("bake_material_position_offset_into_collision")),
                                  str(a.get_editor_property("body_instance"))[:300], a.get_editor_property("landscape_material").get_path_name()]
    result[path] = {"counts": dict(counts.most_common()), "rows": rows, "extra": extra}
with open(OUT, "w") as handle:
    json.dump(result, handle, indent=0)
unreal.log_warning("PARIS_PROBE done")
