"""Read-only probe for the gasometer build (run in the -nullrhi dry-run editor): sizes of the existing assets the POI
reuses, the landscape grid / layers and the ground round the site. Writes Saved/BerlinPOI/gasometer/probe.json."""
import json
import math
import os

import unreal

OUT = "D:/UE5Projects/RTS_Survival/Saved/BerlinPOI/gasometer/"
os.makedirs(OUT, exist_ok=True)
C = (4300.0, 35000.0)
ASSETS = {
    "E5_A": "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_E5_Shell1St_A",
    "E5_B": "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_E5_Shell1St_B",
    "B4": "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Blueprints/BP_BerlinRuin_B4_Firewall",
    "chimney": "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/PostApo/BP_Dest_PostApo_Chimney",
    "heapL": "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Cover/BP_BerlinCoverHeap_Collapse_L",
    "t34": "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Military/DestTanks/BP_Env_DestroyedT34",
    "blocker": "/Game/RTS_Survival/Blueprints/Nav/BlockingActors/BP_NavBlocker_VolumeBlockTanks",
}
MESHES = {
    "mgnest": "/Game/RTS_Survival/Blueprints/Environment/RedLine/Meshes/SM_RL_MGNest",
    "sandarc": "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/NaturalCover/SandBagWalls/Meshes/SM_Rus_Sandbag_LongArc",
    "ladder2": "/Game/MillitaryBase/Meshes/SM_ladder2",
    "platform1": "/Game/QuarryEnv/Meshes/SM_Platform_1",
}
res = {"meshes": {}, "bps": {}}
for k, p in MESHES.items():
    m = unreal.load_asset(p)
    if m is None:
        res["meshes"][k] = None
        continue
    b = m.get_bounding_box()
    res["meshes"][k] = [round(b.min.x), round(b.min.y), round(b.min.z), round(b.max.x), round(b.max.y), round(b.max.z),
                        m.get_num_sections(0) if hasattr(m, "get_num_sections") else None]
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
mode = globals().get("GSO_SPAWN_TEST", True)
for k, p in ASSETS.items():
    bp = unreal.load_asset(p)
    if bp is None:
        res["bps"][k] = None
        continue
    a = sub.spawn_actor_from_object(bp, unreal.Vector(C[0], C[1] + 30000.0, 5000.0), unreal.Rotator(0, 0, 0))
    o, e = a.get_actor_bounds(False)
    comps = [c.get_class().get_name() + ":" + c.get_name() for c in a.get_components_by_class(unreal.SceneComponent)][:14]
    res["bps"][k] = dict(origin_off=[round(o.x - C[0]), round(o.y - C[1] - 30000.0), round(o.z - 5000.0)],
                         ext=[round(e.x), round(e.y), round(e.z)], comps=comps)
    sub.destroy_actor(a)
land = [a for a in sub.get_all_level_actors() if isinstance(a, unreal.LandscapeProxy)][0]
res["grid"] = unreal.RTSShortsLandscapeLibrary.get_landscape_grid_info(land)
tf = land.get_actor_transform()
res["land_tf"] = [tf.translation.x, tf.translation.y, tf.translation.z, tf.scale3d.x, tf.scale3d.y, tf.scale3d.z,
                  tf.rotation.rotator().yaw]
res["layers"] = [str(k) for k in land.get_editor_property("target_layers").keys()]
w = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()


def gz(x, y):
    ignore = []
    for _ in range(16):
        hit = unreal.SystemLibrary.line_trace_single(w, unreal.Vector(x, y, 30000), unreal.Vector(x, y, -30000),
                                                     unreal.TraceTypeQuery.TRACE_TYPE_QUERY1, True, ignore,
                                                     unreal.DrawDebugTrace.NONE, True)
        if hit is None:
            return None
        t = hit.to_tuple()
        if isinstance(t[9], unreal.LandscapeProxy):
            return round(t[4].z, 1)
        ignore.append(t[9])
    return None


res["ground_rings"] = {}
for r in (0, 1500, 3000, 4500, 6000):
    res["ground_rings"][r] = [gz(C[0] + math.cos(math.radians(a)) * r, C[1] + math.sin(math.radians(a)) * r)
                              for a in range(0, 360, 45)]
res["strongpoints"] = [a.get_actor_label() for a in sub.get_all_level_actors() if isinstance(a, unreal.EnemyStrongpoint)]
json.dump(res, open(OUT + "probe.json", "w"), indent=1)
print(json.dumps(res, indent=1))
