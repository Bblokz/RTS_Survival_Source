"""Test map for the radixite pools (sent to the throwaway editor through rp_cmd.py; saves only the test map).

Copies RTS_ToCopySmall to /Game/RTS_Survival/Maps/TestRadixitePools/RTS_RadixitePools_Test (first run), loads it,
places the three BP_RadixitePool_* in a row near the map centre and a field of harvestable
Resource_Radixite_Crystal_NoDecal around each (kit.json "field" positions thinned to 4 m), waits for the navmesh,
saves. Labels RPOOL_*; a rerun deletes its own labels first.
"""
import json
import math
import random
import time

import unreal

SRC = "/Game/RTS_Survival/Maps/ToCopy/RTS_ToCopySmall"
DST = "/Game/RTS_Survival/Maps/TestRadixitePools/RTS_RadixitePools_Test"
KIT = "D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/RadixiteCraterPools/Kit/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/RadixitePools/"
CRYSTAL = "/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/Resource_Radixite_Crystal_NoDecal"
POOLS = [("3", "Siedetopf"), ("4", "Spaltquelle"), ("5", "Trichterkette")]
SPACING_CM = 6000.0
EAL = unreal.EditorAssetLibrary
LES = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
EAS = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
UES = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)


def ground_z(world, x, y):
    hit = unreal.SystemLibrary.line_trace_single(world, unreal.Vector(x, y, 50000), unreal.Vector(x, y, -50000),
                                                 unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, False, [],
                                                 unreal.DrawDebugTrace.NONE, True)
    if hit is None:
        return None
    t = hit.to_tuple()
    return t[4].z if t[0] else None      # blocking_hit, ..., location


def landscape_centre(world):
    for a in EAS.get_all_level_actors():
        if isinstance(a, unreal.Landscape) or a.get_class().get_name().startswith("Landscape"):
            o, e = a.get_actor_bounds(False)
            return o, e
    return unreal.Vector(0, 0, 0), unreal.Vector(10000, 10000, 0)


# The map file is a disk copy of SRC made before the editor starts (duplicating a loaded map in the editor and then
# loading the copy crashes: the old world is kept alive by Niagara's data channel handler). The editor opens on DST.
world = UES.get_editor_world()
assert world.get_path_name().startswith(DST), "open the editor on " + DST
for a in EAS.get_all_level_actors():
    if a.get_actor_label().startswith("RPOOL_"):
        EAS.destroy_actor(a)
origin, ext = landscape_centre(world)
print("landscape centre", origin, "extent", ext)
crystal_cls = unreal.EditorAssetLibrary.load_blueprint_class(CRYSTAL)
rng = random.Random(9)
placed = []
for i, (k, name) in enumerate(POOLS):
    x = origin.x + (i - 1) * SPACING_CM
    y = origin.y
    z = ground_z(world, x, y)
    bp_cls = unreal.EditorAssetLibrary.load_blueprint_class(HOME + "BP_RadixitePool_" + name)
    pool = EAS.spawn_actor_from_class(bp_cls, unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0))
    pool.set_actor_label("RPOOL_" + name)
    pool.set_folder_path("RadixitePools")
    kit = json.load(open(KIT + k + "/kit.json"))
    kept = []
    for f in kit["field"]:
        fx, fy = f["loc"][0], f["loc"][1]
        if any(math.hypot(fx - a, fy - b) < 400.0 for a, b in kept):
            continue
        kept.append((fx, fy))
        gz = ground_z(world, x + fx, y + fy)
        c = EAS.spawn_actor_from_class(crystal_cls, unreal.Vector(x + fx, y + fy, gz - 10.0),
                                       unreal.Rotator(roll=0, pitch=0, yaw=rng.uniform(0, 360)))
        c.set_actor_label("RPOOL_%s_Crystal_%02d" % (name, len(kept)))
        c.set_folder_path("RadixitePools")
    placed.append((name, x, y, z, len(kept)))
    print("placed", name, "at", round(x), round(y), round(z), "field crystals", len(kept))

S = {"t": time.time()}


def _wait_nav():
    if time.time() - S["t"] < 8.0:
        return False
    nav = unreal.NavigationSystemV1.get_navigation_system(world)
    if nav is not None and unreal.NavigationSystemV1.is_navigation_being_built(world):
        return False
    ok = LES.save_current_level()
    print("saved", ok)
    return True


_defer = _wait_nav
