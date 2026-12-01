"""Enlarges the campaign world by one factor (headless, -nullrhi). Run once; a second run is refused.

Places stood too close for the size of their pieces. Everything that is a place or a distance between places is
multiplied by WORLDSCALE (default 1.6) around the world origin, on the map plane only (Z is kept, so the tuned heights
of country fill, roads and fog stay):
  level     RTS_WorldCampaign: every root actor's location; meshes, splines, volumes and the fog cloud also grow.
            The generator's spacing numbers on its level instance.
  assets    Blueprint defaults that override a code default: division speed and influence, support radii, road curve.
  config    DefaultGame.ini: pinned places, build spots, initial divisions.
Not scaled: what is measured against a piece or a road (reveal radii, corridor and road widths, piece sizes).
The code defaults are multiplied in C++ by WorldCampaignMapScale::DistanceScale; build that before this script, because
a Blueprint value equal to its code default is left alone and follows the code.
After this: rebuild the navmesh of the level (the divisions path on it), then start a NEW campaign; old campaign saves
hold the old places.
Backups of every changed file: Saved/WorldScaleBackup. Log: Saved/WorldMapPieces/scale_world.txt
WORLDSCALE_DRYRUN=1 changes nothing and only logs.
"""
import json
import os
import re
import shutil
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import piece_lib as lib  # noqa: E402

SCALE = float(os.environ.get("WORLDSCALE", "1.6"))
DRY_RUN = os.environ.get("WORLDSCALE_DRYRUN", "") == "1"
MAP = "/Game/RTS_Survival/Maps/Campaign/RTS_WorldCampaign"
CAMPAIGN_CONTENT = "/Game/RTS_Survival/WorldCampaign"
PROJECT_DIR = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())
# A later enlargement is a new step: WORLDSCALE_STEP=2 with WORLDSCALE as the factor on top of what is there (the
# level was scaled 1.6 as step 1 on 2026-11-27 and 1.33 as step 2 on 2026-12-01). Each step refuses to run twice and
# keeps its own backups.
STEP = int(os.environ.get("WORLDSCALE_STEP", "1"))
BACKUP_DIR = os.path.join(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir()),
                          "WorldScaleBackup" if STEP == 1 else os.path.join("WorldScaleBackup", "step%d" % STEP))
APPLIED_FILE = os.path.join(BACKUP_DIR, "applied.json")
INI_PATH = os.path.join(PROJECT_DIR, "Config", "DefaultGame.ini")
TAG_PREFIX = "WorldScale_"

# Level actors by class name. Anything not listed is scaled uniformly and logged as 'other'.
SKIP_CLASSES = {
    "AbstractNavData", "RecastNavMesh", "AnimatedTextPoolActor", "RTSTimedProgressBarPoolActor",
    "DefaultPhysicsVolume", "DirectionalLight", "ExponentialHeightFog", "GameplayDebuggerPlayerManager",
    "SkyAtmosphere", "SkyLight", "VolumetricCloud", "WorldSettings", "RTS_WorldCampaign_C", "Brush",
}
# A point on the map: it moves, its own size stays.
LOCATION_ONLY_CLASSES = {
    "BP_AnchorPoint_C", "BP_GeneratorCampaign_C", "PlayerStart", "CineCameraActor", "BP_World_PlayerHelper_C",
    "BP_PathTracer_C", "BP_PathTracer_Colored_C", "BPc_PT_Path_World_C", "WorldPathTester_C",
    "BP_Outliner_World_Actor_C", "PostProcessVolume",
}
LOCATION_ONLY_PREFIXES = ("BP_Division_", "BP_PathMark_")
# Grows on the map plane only: its height is tuned against the pieces (fog top, volume heights).
PLANE_SCALE_CLASSES = {"NavMeshBoundsVolume", "NavModifierVolume", "TriggerBox", "BP_BoundaryWorldSpline_C",
                       "BP_WorldFowCloud_C"}
UNIFORM_SCALE_CLASSES = {"StaticMeshActor", "InstancedFoliageActor", "BP_RoadSpline_C"}

# Float properties that are a distance between places; multiplied wherever they are found on the generator instance.
GENERATOR_DISTANCES = {
    "max_preferred_distance", "m_grid_cell_size", "m_keep_clear_distance", "m_min_distance_between_anchor_points",
    "m_spline_sample_spacing", "min_distance_player_hq_tier1_mission", "min_distance_player_hq_tier2_mission",
    "min_distance_player_hq_tier3_mission", "min_distance_player_hq_tier4_mission",
    "timeout_fail_safe_min_same_kind_xy_spacing", "min_xy_distance_from_hq", "max_xy_distance_from_hq",
    "min_mission_spacing_xy", "max_mission_spacing_xy",
}
# Blueprint defaults; only a value that differs from the parent class default (an override) is multiplied.
ASSET_DISTANCES = {
    "m_distance_travelled_per_turn", "m_speed", "m_influence_area_radius", "xy_radius", "m_max_curve_amplitude",
    "m_boundary_sample_spacing", "m_xy_speed",
}
# The divisions placed in the level override these; the Blueprint itself follows the code defaults.
DIVISION_INSTANCE_DISTANCES = {"m_distance_travelled_per_turn", "m_speed", "m_influence_area_radius"}
VECTOR_TARGETS = {"advance_turn_target_location", "m_pending_target_location"}
PLAIN_STRUCTS = (unreal.Vector, unreal.Vector2D, unreal.Rotator, unreal.Transform, unreal.LinearColor, unreal.Color,
                 unreal.Guid, unreal.Quat)


def backup(path):
    if DRY_RUN or not os.path.exists(path):
        return
    os.makedirs(BACKUP_DIR, exist_ok=True)
    target = os.path.join(BACKUP_DIR, os.path.relpath(path, PROJECT_DIR).replace(os.sep, "__"))
    if not os.path.exists(target):
        shutil.copy2(path, target)


def package_file(package_path, extension):
    return os.path.join(PROJECT_DIR, "Content", package_path[len("/Game/"):].replace("/", os.sep) + extension)


def scale_properties(target, names, where, changes, depth=0):
    """Multiplies the named float properties of an object or struct, also inside its structs, arrays and maps."""
    if target is None or depth > 5:
        return False
    changed = False
    for name in [name for name in dir(target) if not name.startswith("_")]:
        try:
            value = target.get_editor_property(name)
        except Exception:
            continue
        if isinstance(value, bool) or value is None:
            continue
        if isinstance(value, float) and name in names:
            if value != 0.0:
                changes.append("%s.%s %.1f -> %.1f" % (where, name, value, value * SCALE))
                if not DRY_RUN:
                    target.set_editor_property(name, value * SCALE)
                changed = True
        elif isinstance(value, unreal.StructBase) and not isinstance(value, PLAIN_STRUCTS):
            if scale_properties(value, names, where + "." + name, changes, depth + 1):
                if not DRY_RUN:
                    target.set_editor_property(name, value)
                changed = True
        elif isinstance(value, unreal.Array):
            array_changed = False
            for index in range(len(value)):
                item = value[index]
                if isinstance(item, unreal.StructBase) and not isinstance(item, PLAIN_STRUCTS):
                    if scale_properties(item, names, "%s.%s[%d]" % (where, name, index), changes, depth + 1):
                        value[index] = item
                        array_changed = True
            if array_changed:
                if not DRY_RUN:
                    target.set_editor_property(name, value)
                changed = True
        elif isinstance(value, unreal.Map):
            map_changed = False
            for key in list(value.keys()):
                item = value[key]
                if isinstance(item, unreal.StructBase) and not isinstance(item, PLAIN_STRUCTS):
                    if scale_properties(item, names, "%s.%s[%s]" % (where, name, key), changes, depth + 1):
                        value[key] = item
                        map_changed = True
            if map_changed:
                if not DRY_RUN:
                    target.set_editor_property(name, value)
                changed = True
    return changed


# ---------------------------------------------------------------------------------------------------------------------
# Config
# ---------------------------------------------------------------------------------------------------------------------

INI_LINE_KINDS = (("+PinnedPlaces=", "WorldLocation=("), ("+BuildNodes=", "WorldLocation=("),
                  ("+InitialWorldDivisions=", "Translation=("))
NUMBER = r"(-?\d+(?:\.\d+)?)"


def read_ini_points(text):
    """Returns (id, x, y) of every pinned place and build spot; for the before/after country check."""
    points = []
    for line in text.splitlines():
        if not (line.startswith("+PinnedPlaces=") or line.startswith("+BuildNodes=")):
            continue
        name = re.search(r'(?:PinId|BuildNodeId)="([^"]+)"', line)
        place = re.search(r"WorldLocation=\(X=" + NUMBER + ",Y=" + NUMBER, line)
        if name and place:
            points.append((name.group(1), float(place.group(1)), float(place.group(2))))
    return points


def scale_ini_text(text):
    lines, changed = [], 0
    for line in text.splitlines(keepends=True):
        for prefix, marker in INI_LINE_KINDS:
            if not line.startswith(prefix):
                continue
            pattern = re.escape(marker) + "X=" + NUMBER + ",Y=" + NUMBER
            match = re.search(pattern, line)
            if match:
                replacement = "%sX=%.3f,Y=%.3f" % (marker, float(match.group(1)) * SCALE,
                                                   float(match.group(2)) * SCALE)
                line = line[:match.start()] + replacement + line[match.end():]
                changed += 1
        lines.append(line)
    return "".join(lines), changed


# ---------------------------------------------------------------------------------------------------------------------
# Level
# ---------------------------------------------------------------------------------------------------------------------

def countries_at(mesh_actors, x, y):
    """Names of the mesh actors whose bounds hold the point; a pivot mismatch between level and ini changes this."""
    names = []
    for actor in mesh_actors:
        origin, extent = actor.get_actor_bounds(False)
        if abs(x - origin.x) <= extent.x and abs(y - origin.y) <= extent.y and extent.z < 30.0:
            names.append(actor.get_name())
    return sorted(names)


def scale_actor(actor, counts):
    class_name = actor.get_class().get_name()
    if class_name in SKIP_CLASSES or actor.get_attach_parent_actor() is not None:
        counts["skipped"] = counts.get("skipped", 0) + 1
        return
    location = actor.get_actor_location()
    scale = actor.get_actor_scale3d()
    new_location = unreal.Vector(location.x * SCALE, location.y * SCALE, location.z)
    if class_name in LOCATION_ONLY_CLASSES or class_name.startswith(LOCATION_ONLY_PREFIXES):
        kind, new_scale = "location only", scale
    elif class_name in PLANE_SCALE_CLASSES:
        kind, new_scale = "plane", unreal.Vector(scale.x * SCALE, scale.y * SCALE, scale.z)
    else:
        kind = "uniform" if class_name in UNIFORM_SCALE_CLASSES else "other (uniform)"
        new_scale = unreal.Vector(scale.x * SCALE, scale.y * SCALE, scale.z * SCALE)
        if kind.startswith("other"):
            lib.log("  other class scaled uniformly: %s %s" % (class_name, actor.get_name()))
    counts[kind] = counts.get(kind, 0) + 1
    if DRY_RUN:
        return
    actor.modify()
    root = actor.get_editor_property("root_component")
    if root is None:
        return
    root.modify()
    root.set_editor_property("relative_location", new_location)
    root.set_editor_property("relative_scale3d", new_scale)


def scale_level():
    world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    if world is None:
        lib.log("LEVEL FAILED: could not load " + MAP)
        return False
    actors = list(unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor))
    generators = [actor for actor in actors if actor.get_class().get_name() == "BP_GeneratorCampaign_C"]
    if len(generators) != 1:
        lib.log("LEVEL FAILED: expected one generator, found %d" % len(generators))
        return False
    generator = generators[0]
    applied_steps = [str(tag) for tag in generator.tags if str(tag).startswith(TAG_PREFIX)]
    if len(applied_steps) != STEP - 1:
        lib.log("LEVEL REFUSED: step %d needs %d earlier steps, the level carries %s" % (
            STEP, STEP - 1, applied_steps))
        return False

    ini_text = open(INI_PATH, encoding="utf-8").read()
    points = read_ini_points(ini_text)
    mesh_actors = [actor for actor in actors if actor.get_class().get_name() == "StaticMeshActor"]
    before = {name: countries_at(mesh_actors, x, y) for name, x, y in points}

    backup(package_file(MAP, ".umap"))
    counts = {}
    for actor in actors:
        scale_actor(actor, counts)
    lib.log("level actors: %s" % counts)

    changes = []
    scale_properties(generator, GENERATOR_DISTANCES, "generator", changes)
    for actor in actors:
        if not actor.get_class().get_name().startswith("BP_Division_"):
            continue
        scale_properties(actor, DIVISION_INSTANCE_DISTANCES, actor.get_name(), changes)
        for name in VECTOR_TARGETS:
            try:
                value = actor.get_editor_property(name)
            except Exception:
                continue
            if DRY_RUN:
                continue
            try:
                actor.set_editor_property(name, unreal.Vector(value.x * SCALE, value.y * SCALE, value.z))
                changes.append("%s.%s moved" % (actor.get_name(), name))
            except Exception:
                # Read-only runtime state of a placed division; it is set again when the division gets an order.
                changes.append("%s.%s is read-only, left" % (actor.get_name(), name))
    for change in changes:
        lib.log("  " + change)

    if not DRY_RUN:
        # The country shapes must hold the same places after the scale-up as before it.
        after = {name: countries_at(mesh_actors, x * SCALE, y * SCALE) for name, x, y in points}
        moved = [name for name in before if before[name] != after[name]]
        lib.log("country check: %d places, %d changed country%s" % (
            len(points), len(moved), "" if not moved else " -> " + ", ".join(moved)))
        if moved:
            lib.log("LEVEL FAILED: places changed country; the level is NOT saved")
            return False
        tags = list(generator.tags)
        tags.append(unreal.Name("%s%s" % (TAG_PREFIX, SCALE if STEP == 1 else "step%d_%s" % (STEP, SCALE))))
        generator.set_editor_property("tags", tags)
        saved = unreal.EditorLoadingAndSavingUtils.save_map(world, MAP)
        lib.log("level saved: %s" % saved)
        return bool(saved)
    return True


# ---------------------------------------------------------------------------------------------------------------------
# Blueprint defaults
# ---------------------------------------------------------------------------------------------------------------------

def scale_asset_defaults():
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    subsystem = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    for data in registry.get_assets_by_path(CAMPAIGN_CONTENT, recursive=True):
        if str(data.asset_class_path.asset_name) != "Blueprint":
            continue
        blueprint = data.get_asset()
        generated = blueprint.generated_class() if blueprint else None
        if generated is None:
            continue
        templates = [("defaults", unreal.get_default_object(generated))]
        for handle in subsystem.k2_gather_subobject_data_for_blueprint(blueprint):
            template = lib._subobject_object(subsystem, handle)
            if template is not None and isinstance(template, unreal.ActorComponent):
                templates.append((template.get_name(), template))
        changes = []
        for label, template in templates:
            # The Python type of a Blueprint object is its native parent, which holds the code defaults.
            parent_class = type(template).static_class()
            parent_defaults = unreal.get_default_object(parent_class) if parent_class else None
            scale_overrides(template, parent_defaults, label, changes)
        if not changes:
            continue
        lib.log("%s: %s" % (data.package_name, "; ".join(changes)))
        if not DRY_RUN:
            backup(package_file(str(data.package_name), ".uasset"))
            blueprint.modify()
            lib.save(blueprint)


def scale_overrides(template, parent_defaults, where, changes):
    """Multiplies the listed floats of a Blueprint template that differ from the code default (top level and one
    struct deep, which is where the strategic support radius lives)."""
    for name in [name for name in dir(template) if not name.startswith("_")]:
        try:
            value = template.get_editor_property(name)
        except Exception:
            continue
        try:
            parent_value = parent_defaults.get_editor_property(name) if parent_defaults else None
        except Exception:
            parent_value = None
        if isinstance(value, bool) or value is None:
            continue
        if isinstance(value, float) and name in ASSET_DISTANCES:
            if value != 0.0 and (parent_value is None or abs(value - parent_value) > 0.01):
                changes.append("%s.%s %.1f -> %.1f" % (where, name, value, value * SCALE))
                if not DRY_RUN:
                    template.set_editor_property(name, value * SCALE)
        elif isinstance(value, unreal.StructBase) and not isinstance(value, PLAIN_STRUCTS):
            struct_changed = False
            for inner in [inner for inner in dir(value) if not inner.startswith("_")]:
                if inner not in ASSET_DISTANCES:
                    continue
                try:
                    inner_value = value.get_editor_property(inner)
                    parent_inner = parent_value.get_editor_property(inner) if parent_value else None
                except Exception:
                    continue
                if isinstance(inner_value, float) and inner_value != 0.0 and (
                        parent_inner is None or abs(inner_value - parent_inner) > 0.01):
                    changes.append("%s.%s.%s %.1f -> %.1f" % (where, name, inner, inner_value, inner_value * SCALE))
                    value.set_editor_property(inner, inner_value * SCALE)
                    struct_changed = True
            if struct_changed and not DRY_RUN:
                template.set_editor_property(name, value)


def main():
    lib.log("world scale %.2f%s" % (SCALE, " (dry run)" if DRY_RUN else ""))
    if os.path.exists(APPLIED_FILE):
        lib.log("REFUSED: already applied, see " + APPLIED_FILE)
        return
    lib.log("##### level")
    if not scale_level():
        return
    lib.log("##### Blueprint defaults")
    scale_asset_defaults()
    lib.log("##### config")
    ini_text = open(INI_PATH, encoding="utf-8").read()
    new_text, changed = scale_ini_text(ini_text)
    lib.log("ini lines changed: %d" % changed)
    if not DRY_RUN:
        backup(INI_PATH)
        open(INI_PATH, "w", encoding="utf-8", newline="").write(new_text)
        os.makedirs(BACKUP_DIR, exist_ok=True)
        json.dump({"scale": SCALE, "map": MAP}, open(APPLIED_FILE, "w"))
    lib.log("done")


lib.LINES.clear()
try:
    main()
except Exception:
    lib.log(traceback.format_exc())
lib.write_log("scale_world_dry.txt" if DRY_RUN else "scale_world.txt")
