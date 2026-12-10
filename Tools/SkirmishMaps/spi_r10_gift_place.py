# r10 (owner 2026-12-10): seat + build the Giftschimmer plan (spi_r10_gift_plan.py -> r10/plan.json) in the throwaway
# SK_Spreeinsel editor (spi_editor_nullrhi.sh; send with spi_cmd.py). Adapted from BerlinMap/poi/giftschimmer/gift_place.py:
# one holder per area (FOL_Gift_SPI_<field>_s/_n, FOL_Gift_SPI_Ruins_s/_n; folder Spreeinsel/Giftschimmer), one HISM per
# plant, only landscape hits kept, no collision / navigation. Rerunnable (old FOL_Gift_SPI_* destroyed). Does NOT save.
import json
import math

import sys

import unreal

sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/SkirmishMaps")
import spi_map_build as S  # noqa: E402  (-nullrhi spawn shim)

PLAN = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/r10/plan.json"
MESH = "/Game/RTS_Survival/Blueprints/Environment/GroundFoliage/Giftschimmer/Meshes/SM_GF_Gift_"
FOLDER = "Spreeinsel/Giftschimmer"
# shadow, cull start, cull end (cm): matches the FT_Gift_* foliage types
LOOK = {"Fireweed": (True, 9000, 12000), "Mugwort": (True, 9000, 12000), "Grass": (False, 7000, 9000),
        "Rosette": (False, 7000, 9000)}
MAX_TILT = 20.0

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
plan = json.load(open(PLAN))

for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
    if a.get_actor_label().startswith("FOL_Gift_SPI_"):
        actors.destroy_actor(a)


def seat(x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    if not hit:
        return None
    t = hit.to_tuple()
    comp = t[9] if len(t) > 9 else None  # HitComponent
    if comp is None or "Landscape" not in comp.get_class().get_name():
        return None
    return t[4], t[6]  # ImpactPoint, ImpactNormal


def add_hism(holder):
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    root = sds.k2_gather_subobject_data_for_instance(holder)[0]
    handle, fail = sds.add_new_subobject(unreal.AddNewSubobjectParams(
        parent_handle=root, new_class=unreal.HierarchicalInstancedStaticMeshComponent, blueprint_context=None))
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    comp = lib.get_object(lib.get_data(handle))
    if comp is None:
        raise RuntimeError(f"add_new_subobject failed: {fail}")
    return comp


report = {}
for area, roles in sorted(plan["areas"].items()):
    pts = [p for lst in roles.values() for p in lst]
    cx = sum(p[0] for p in pts) / len(pts)
    cy = sum(p[1] for p in pts) / len(pts)
    holder = S.actors_sub().spawn_actor_from_class(unreal.StaticMeshActor, unreal.Vector(cx, cy, 0))
    holder.set_actor_label(f"FOL_Gift_SPI_{area}")
    holder.set_folder_path(FOLDER)
    holder.root_component.set_mobility(unreal.ComponentMobility.STATIC)
    holder.static_mesh_component.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    holder.static_mesh_component.set_editor_property("can_ever_affect_navigation", False)
    origin = holder.get_actor_location()
    kept = {}
    for role, lst in roles.items():
        shadow, c0, c1 = LOOK[role]
        comp = add_hism(holder)
        comp.set_static_mesh(unreal.load_asset(MESH + role))
        comp.set_mobility(unreal.ComponentMobility.STATIC)
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("can_ever_affect_navigation", False)
        comp.set_editor_property("cast_shadow", shadow)
        comp.set_editor_property("instance_start_cull_distance", c0)
        comp.set_editor_property("instance_end_cull_distance", c1)
        comp.set_editor_property("affect_distance_field_lighting", False)
        transforms = []
        for x, y, yaw, s in lst:
            seated = seat(x, y)
            if seated is None:
                continue
            p, n = seated
            tilt = math.degrees(math.acos(max(-1.0, min(1.0, n.z))))
            if tilt > 35.0:
                continue
            if tilt > MAX_TILT:  # pull the normal toward up
                k = MAX_TILT / tilt
                n = unreal.Vector(n.x * k, n.y * k, n.z).normal()
            fwd = unreal.Vector(math.cos(math.radians(yaw)), math.sin(math.radians(yaw)), 0.0)
            rot = unreal.MathLibrary.make_rot_from_zx(n, fwd)
            transforms.append(unreal.Transform(p - origin + unreal.Vector(0, 0, -1.5), rot, unreal.Vector(s, s, s)))
        if transforms:
            comp.add_instances(transforms, False, False)
        kept[role] = (len(transforms), len(lst))
    report[area] = kept
    print(area, kept)

total = sum(v[0] for k in report.values() for v in k.values())
asked = sum(v[1] for k in report.values() for v in k.values())
print(f"placed {total} of {asked} planned")
json.dump(report, open("D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Spreeinsel/r10/place_report.json", "w"),
          indent=1)
