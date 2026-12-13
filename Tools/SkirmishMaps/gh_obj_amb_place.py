"""Places the object sounds of gh_obj_build.py next to their props in SK_Greenhouse (owner picks 2026-12-12: steam
pipes, glass tanks, chimney moan). Run in the map's editor (not a -run=pythonscript commandlet):
    python gh_cmd.py gh_obj_amb_place.py
Re-running replaces every GH_ObjAmb_* actor. Only audio components (and the chimney's unit-duck component): no
collision, no navigation effect. Does not save.

The props are instanced meshes (gh_terrain_gen.py), read from the map as it is:
  SM_GH_PipeRun    500 cm segments in chains: one BP_GH_SteamPipe every PIPE_EVERY segments of a chain
  SM_GH_Manifold   one BP_GH_SteamPipe each, a little louder (the joints leak most)
  SM_GH_Standpipe  one BP_GH_SteamPipe each, quiet
  SM_GH_GlassTank  one BP_GH_GlassTank each; every CRACKED_EVERY-th tank gets BP_GH_GlassTank_Cracked
                   (fewer tanks than that: the last one)
  SM_GH_Chimney    one BP_GH_ChimneyMoan each (sinks while a unit stands within 9 m)
"""
import math

import unreal

HOME = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Ambient/"
FOLDER = "Greenhouse/Ambient/Objects"
PREFIX = "GH_ObjAmb_"
PIPE_EVERY = 4                 # one sound per 20 m of pipe: neighbours overlap a little (cut 22 m) but never stack
CHAIN_GAP = 700.0              # segments further apart than this start a new chain
CRACKED_EVERY = 3
SEGMENT = 500.0

sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def instances(mesh_name):
    res = []
    for a in sub.get_all_level_actors():
        for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
            m = c.get_editor_property("static_mesh")
            if m is None or m.get_name() != mesh_name:
                continue
            for i in range(c.get_instance_count()):
                t = c.get_instance_transform(i, True)
                res.append((t.translation.x, t.translation.y, t.translation.z, t.rotation.rotator().yaw))
    return res


def chains(segs):
    out = []
    for s in segs:      # instances come in chain order (gh_terrain_gen lays each run start to end)
        if out and math.dist(out[-1][-1][:2], s[:2]) <= CHAIN_GAP:
            out[-1].append(s)
        else:
            out.append([s])
    return out


def place(label, bp, x, y, z, vols):
    a = sub.spawn_actor_from_object(unreal.load_asset(HOME + bp), unreal.Vector(x, y, z), unreal.Rotator(0, 0, 0))
    a.set_actor_location(unreal.Vector(x, y, z), False, False)
    a.set_actor_label(PREFIX + label)
    a.set_folder_path(FOLDER)
    for k, v in vols.items():
        a.set_editor_property(k, v)
    return "%s (%d, %d, %d)" % (label, x, y, z)


def main():
    removed = 0
    for a in sub.get_all_level_actors():
        if a.get_actor_label().startswith(PREFIX):
            sub.destroy_actor(a)
            removed += 1
    placed = []
    for ci, chain in enumerate(chains(instances("SM_GH_PipeRun"))):
        picks = list(range(PIPE_EVERY // 2, len(chain), PIPE_EVERY)) or [len(chain) // 2]
        for k in picks:
            x, y, z, yaw = chain[k]
            mx = x + math.cos(math.radians(yaw)) * SEGMENT / 2     # the middle of the segment, not its end
            my = y + math.sin(math.radians(yaw)) * SEGMENT / 2
            placed.append(place("Pipe_%02d_%02d" % (ci, k), "BP_GH_SteamPipe", mx, my, z, {"HissSoundVolume": 0.8}))
    for i, (x, y, z, _) in enumerate(instances("SM_GH_Manifold")):
        placed.append(place("Manifold_%02d" % i, "BP_GH_SteamPipe", x, y, z, {"HissSoundVolume": 1.0}))
    for i, (x, y, z, _) in enumerate(instances("SM_GH_Standpipe")):
        placed.append(place("Standpipe_%02d" % i, "BP_GH_SteamPipe", x, y, z, {"HissSoundVolume": 0.45}))
    tanks = sorted(instances("SM_GH_GlassTank"))
    for i, (x, y, z, _) in enumerate(tanks):
        # a short row (fewer tanks than CRACKED_EVERY) still gets one cracked tank: its last
        cracked = i % CRACKED_EVERY == CRACKED_EVERY - 1 or (len(tanks) < CRACKED_EVERY and i == len(tanks) - 1)
        bp = "BP_GH_GlassTank_Cracked" if cracked else "BP_GH_GlassTank"
        placed.append(place("Tank_%02d" % i, bp, x, y, z, {"DripSoundVolume": 0.7}))
    for i, (x, y, z, _) in enumerate(instances("SM_GH_Chimney")):
        placed.append(place("Chimney_%02d" % i, "BP_GH_ChimneyMoan", x, y, z, {}))
    print("removed %d, placed %d" % (removed, len(placed)))
    print("\n".join(placed))
    print("OK")


main()
