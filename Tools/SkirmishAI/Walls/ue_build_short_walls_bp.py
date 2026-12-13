"""Rus_Building_WallHalf(_Soviet) and Rus_Building_WallQuarter(_Soviet): the short Soviet wall straights as building
expansions, copied from the straight's Blueprints (Rus_Building_Wall / _Soviet: cargo walkway, health, holes, nav
blocker) with the short meshes from ue_build_short_walls.py, the way ue_build_inner_corner_bp.py made the inner corner.

Besides the mesh swap, the straight's parts placed for 1181.16 cm are fitted to the short length (on parent and child):
- Blocking (BP_NavBlocker_Volume child actor): keeps the straight's overhang past both ends, so a short piece blocks
  nav only along itself (the full blocker would reach over the crater the short piece avoids).
- SelectedDecal and ProgressBarWidget: scaled / moved in proportion to the length.
- BuildingMeshComponent placement: set back to the straight's (0, 0, 0); the first build left the quarter parent's at
  (100, 100, 100) for no reason found.
All placements are absolute, computed from the straight Blueprints' values read before any edit: a parent edit that
propagates into the child's template must not be fitted twice. Safe to rerun.

Run headless (DebugGame-Cmd -run=pythonscript -nullrhi). The init-node mesh pins the copies carry (NewConstructionMesh =
the straight's mesh) are fixed afterwards by ue_build_short_walls_pins.py (needs the in-process UECP script bridge,
i.e. BpGeneratorUltimate loaded). Adds the Blueprint part to Saved/SkirmishAI/Walls/short_walls.json.
"""
import json
import os

import unreal

WALL = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/RusBuildings/Wall/"
SOURCE_PARENT = WALL + "Rus_Building_Wall"
SOURCE_CHILD = WALL + "Rus_Building_Wall_Soviet"
MESHES = "/Game/RTS_Survival/Meshes/RustedRefinery/"
NAV_BLOCKER = "/Game/RTS_Survival/Blueprints/Nav/BlockingActors/BP_NavBlocker_Volume"
PITCH = 1181.16
PIECES = [
    {"parent": WALL + "Rus_Building_WallHalf", "child": WALL + "Rus_Building_WallHalf_Soviet",
     "mesh": MESHES + "SM_RustedRefinery_WalkableWallHalf", "length": PITCH / 2.0},
    {"parent": WALL + "Rus_Building_WallQuarter", "child": WALL + "Rus_Building_WallQuarter_Soviet",
     "mesh": MESHES + "SM_RustedRefinery_WalkableWallQuarter", "length": PITCH / 4.0},
]
SAVED = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_saved_dir())
OUT_JSON = os.path.join(SAVED, "SkirmishAI", "Walls", "short_walls.json")
SDS = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
SLIB = unreal.SubobjectDataBlueprintFunctionLibrary


def log(*args):
    unreal.log("RTS_SHORT_WALLS_BP " + " ".join(str(a) for a in args))


def components(bp):
    out = {}
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        obj = SLIB.get_object_for_blueprint(SDS.k2_find_subobject_data_from_handle(handle), bp)
        if obj is not None:
            out[obj.get_name().split("_GEN_VARIABLE")[0]] = obj
    return out


def nav_blocker_half_extent_y():
    """Half length (local Y, unscaled) of the nav blocker volume's box; None if it can't be read."""
    bp = unreal.load_asset(NAV_BLOCKER)
    found = []
    for name, obj in components(bp).items():
        if isinstance(obj, unreal.BoxComponent):
            extent = obj.get_editor_property("box_extent")
            scale = obj.get_editor_property("relative_scale3d")
            loc = obj.get_editor_property("relative_location")
            found.append({"name": name, "extent": [extent.x, extent.y, extent.z], "scale": [scale.x, scale.y, scale.z],
                          "loc": [loc.x, loc.y, loc.z]})
        else:
            found.append({"name": name, "class": obj.get_class().get_name()})
    log("nav blocker components", json.dumps(found))
    boxes = [f for f in found if "extent" in f]
    if len(boxes) != 1 or abs(boxes[0]["loc"][1]) > 0.01:
        return None, found
    return boxes[0]["extent"][1] * boxes[0]["scale"][1], found


FITTED = ("BuildingMeshComponent", "Blocking", "SelectedDecal", "ProgressBarWidget")


def placements(bp):
    """Plain-float copies of the fitted parts' placements (Python reads of these structs follow later edits)."""
    out = {}
    for name, obj in components(bp).items():
        if name in FITTED:
            loc = obj.get_editor_property("relative_location")
            scale = obj.get_editor_property("relative_scale3d")
            out[name] = {"loc": [float(loc.x), float(loc.y), float(loc.z)], "scale": [float(scale.x), float(scale.y), float(scale.z)]}
    return out


def targets(source, length, half_extent_y):
    """Placements for length, from the source straight Blueprint's placements (absolute, so a parent edit that
    propagates into the child template is never fitted twice)."""
    ratio = length / PITCH
    shift = PITCH - length
    out = {}
    mesh = source.get("BuildingMeshComponent")
    if mesh:
        out["BuildingMeshComponent"] = {"loc": list(mesh["loc"]), "scale": list(mesh["scale"])}
    blocking = source.get("Blocking")
    if blocking:
        loc, scale = blocking["loc"], blocking["scale"]
        if half_extent_y:
            half = half_extent_y * scale[1]
            front, rear = loc[1] + half, loc[1] - half
            new_rear = rear + shift  # same overhang past the rear end as the straight's
            new_y, new_scale = (front + new_rear) / 2.0, (front - new_rear) / 2.0 / half_extent_y
            out["Blocking"] = {"loc": [loc[0], new_y, loc[2]], "scale": [scale[0], new_scale, scale[2]], "mode": "end_overhangs",
                               "covers_y": [new_rear, front], "straight_covers_y": [rear, front]}
        else:
            out["Blocking"] = {"loc": [loc[0], loc[1] * ratio, loc[2]], "scale": [scale[0], scale[1] * ratio, scale[2]],
                               "mode": "proportional"}
    decal = source.get("SelectedDecal")
    if decal:
        out["SelectedDecal"] = {"loc": [decal["loc"][0], decal["loc"][1] * ratio, decal["loc"][2]],
                                "scale": [decal["scale"][0], decal["scale"][1] * ratio, decal["scale"][2]]}
    bar = source.get("ProgressBarWidget")
    if bar:
        out["ProgressBarWidget"] = {"loc": [bar["loc"][0], bar["loc"][1] * ratio, bar["loc"][2]], "scale": list(bar["scale"])}
    return out


def fit_parts(bp, wanted):
    """Sets the fitted parts of bp (its own templates only) to the wanted placements; returns before / after."""
    own = unreal.BlueprintEditorLibrary.generated_class(bp).get_name()
    before = placements(bp)
    changes = {"skipped_not_own_template": [], "before": before, "wanted": wanted}
    for name, obj in components(bp).items():
        if name not in wanted:
            continue
        # Only this Blueprint's own templates: an inherited template without an override here belongs to another asset.
        if obj.get_outer().get_name() not in (own, "Default__" + own):
            changes["skipped_not_own_template"].append([name, obj.get_outer().get_path_name()])
            continue
        loc, scale = wanted[name]["loc"], wanted[name]["scale"]
        obj.set_editor_property("relative_location", unreal.Vector(loc[0], loc[1], loc[2]))
        obj.set_editor_property("relative_scale3d", unreal.Vector(scale[0], scale[1], scale[2]))
    return changes


def set_component_mesh(bp, mesh):
    obj = components(bp).get("BuildingMeshComponent")
    if obj is None:
        return False
    obj.set_editor_property("static_mesh", mesh)
    return True


def make(source, target):
    if not unreal.EditorAssetLibrary.does_asset_exist(target):
        unreal.EditorAssetLibrary.duplicate_asset(source, target)
    return unreal.load_asset(target)


def build(piece, half_extent_y, sources):
    mesh = unreal.load_asset(piece["mesh"])
    parent = make(SOURCE_PARENT, piece["parent"])
    log(piece["parent"], "mesh set", set_component_mesh(parent, mesh))
    parent_changes = fit_parts(parent, targets(sources["parent"], piece["length"], half_extent_y))
    unreal.BlueprintEditorLibrary.compile_blueprint(parent)
    child = make(SOURCE_CHILD, piece["child"])
    parent_class = unreal.BlueprintEditorLibrary.generated_class(parent)
    log(piece["child"], "reparent", unreal.BlueprintEditorLibrary.reparent_blueprint(child, parent_class))
    log(piece["child"], "mesh set", set_component_mesh(child, mesh))
    child_changes = fit_parts(child, targets(sources["child"], piece["length"], half_extent_y))
    unreal.BlueprintEditorLibrary.compile_blueprint(child)
    saved = unreal.EditorLoadingAndSavingUtils.save_packages([parent.get_outermost(), child.get_outermost()], False)
    child_class = unreal.BlueprintEditorLibrary.generated_class(child)
    info = {"parent": piece["parent"], "child": piece["child"],
            "parent_class_path": parent_class.get_path_name(), "child_class_path": child_class.get_path_name(),
            "parent_changes": parent_changes, "child_changes": child_changes,
            "parent_components": placements(parent), "child_components": placements(child), "saved": saved}
    log("built", json.dumps(info))
    return info


def registry_parent(path):
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    data = registry.get_asset_by_object_path(path + "." + path.rsplit("/", 1)[1])
    if not data.is_valid():
        return None
    return str(data.get_tag_value("ParentClass"))


def main():
    sources = {"parent": placements(unreal.load_asset(SOURCE_PARENT)), "child": placements(unreal.load_asset(SOURCE_CHILD))}
    log("source placements", json.dumps(sources))
    half_extent_y, blocker = nav_blocker_half_extent_y()
    report = {}
    if os.path.exists(OUT_JSON):
        with open(OUT_JSON) as handle:
            report = json.load(handle)
    blueprints = {"nav_blocker": {"half_extent_y": half_extent_y, "components": blocker}, "source_placements": sources}
    for piece in PIECES:
        info = build(piece, half_extent_y, sources)
        info["registry_parent_class"] = {"parent": registry_parent(piece["parent"]), "child": registry_parent(piece["child"])}
        blueprints[piece["child"].rsplit("/", 1)[1]] = info
    report["blueprints"] = blueprints
    with open(OUT_JSON, "w") as handle:
        json.dump(report, handle, indent=1)
    log("done", json.dumps(blueprints["nav_blocker"]))


main()
