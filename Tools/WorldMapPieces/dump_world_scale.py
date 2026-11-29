"""Inventory for scaling up the campaign world: every actor of the campaign level with its place, size and scale,
and every distance-like number on the actors that drive the map (generator, camera, fog, boundary).

Read-only. Log: Saved/WorldMapPieces/world_scale.txt
"""
import os
import sys
import traceback

import unreal

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import piece_lib as lib  # noqa: E402

MAP = "/Game/RTS_Survival/Maps/Campaign/RTS_WorldCampaign"
DISTANCE_WORDS = ("distance", "radius", "spacing", "width", "height", "length", "size", "offset", "extent", "range",
                  "speed", "zoom", "min", "max", "falloff", "clearance", "amplitude", "separation", "cell", "jitter",
                  "margin", "scale", "location")


def describe_properties(target, prefix, depth=0):
    """Logs the float, int, vector and struct properties whose name sounds like a distance."""
    if target is None or depth > 2:
        return
    try:
        names = [name for name in dir(target) if not name.startswith("_")]
    except Exception:
        return
    for name in names:
        lowered = name.lower()
        if not any(word in lowered for word in DISTANCE_WORDS):
            continue
        try:
            value = target.get_editor_property(name)
        except Exception:
            continue
        if isinstance(value, (bool, str)) or value is None:
            continue
        if isinstance(value, (int, float, unreal.Vector, unreal.Vector2D, unreal.Rotator)):
            lib.log("    %s%s = %s" % (prefix, name, value))


def describe_struct_tree(target, prefix, depth=0):
    """Walks every struct-valued editor property two levels deep and logs its distance-like numbers."""
    if depth > 2:
        return
    describe_properties(target, prefix, depth)
    for name in [name for name in dir(target) if not name.startswith("_")]:
        try:
            value = target.get_editor_property(name)
        except Exception:
            continue
        if isinstance(value, unreal.StructBase) and not isinstance(
                value, (unreal.Vector, unreal.Vector2D, unreal.Rotator, unreal.Transform, unreal.LinearColor,
                        unreal.Color, unreal.Guid)):
            describe_struct_tree(value, prefix + name + ".", depth + 1)


def main():
    world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    if world is None:
        lib.log("could not load " + MAP)
        return
    actors = unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor)
    lib.log("actors: %d" % len(actors))
    by_class = {}
    for actor in actors:
        by_class.setdefault(actor.get_class().get_name(), []).append(actor)
    for class_name in sorted(by_class):
        group = by_class[class_name]
        lib.log("=== %s x%d" % (class_name, len(group)))
        for actor in group[:60]:
            origin, extent = actor.get_actor_bounds(False)
            location = actor.get_actor_location()
            scale = actor.get_actor_scale3d()
            attach = actor.get_attach_parent_actor()
            lib.log("  %s loc (%.0f, %.0f, %.0f) scale (%.2f, %.2f, %.2f) half size (%.0f, %.0f, %.0f)%s" % (
                actor.get_name(), location.x, location.y, location.z, scale.x, scale.y, scale.z, extent.x, extent.y,
                extent.z, " attached to " + attach.get_name() if attach else ""))
        if len(group) > 60:
            lib.log("  ... %d more" % (len(group) - 60))
    lib.log("")
    lib.log("##### distance-like numbers")
    for class_name in sorted(by_class):
        if class_name in ("StaticMeshActor", "AnchorPoint") or class_name.startswith("BP_Mission"):
            continue
        actor = by_class[class_name][0]
        lib.log("--- %s (%s)" % (class_name, actor.get_name()))
        describe_struct_tree(actor, "")
        for component in actor.get_components_by_class(unreal.ActorComponent):
            if isinstance(component, (unreal.StaticMeshComponent, unreal.BillboardComponent)):
                continue
            lib.log("  component %s (%s)" % (component.get_name(), component.get_class().get_name()))
            describe_struct_tree(component, "  ")


lib.LINES.clear()
try:
    main()
except Exception:
    lib.log(traceback.format_exc())
lib.write_log("world_scale.txt")
