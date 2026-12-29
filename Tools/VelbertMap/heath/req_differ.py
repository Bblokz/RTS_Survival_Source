"""Why does the spot check say that the crushable patches differ? (own map copy, saves nothing)"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import os
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/Heath_Nav"
pc.open_map()
look = lambda a: sorted((c.get_name(), str(c.static_mesh and c.static_mesh.get_name()), str([m and m.get_name() for m in c.get_materials()])) for c in a.get_components_by_class(unreal.StaticMeshComponent))
acts = [a for a in pc.all_actors() if a.get_actor_label().startswith("VEL_HEATH_Veg_")]
print("stored in the map", len(acts))
seen = set()
for a in acts:
    k = a.get_class().get_name()
    if k in seen: continue
    seen.add(k)
    f = pc.actors_sub().spawn_actor_from_class(a.get_class(), unreal.Vector(0, 0, 60000))
    print(k, "MAP", look(a)[:3], len(look(a)), "FRESH", look(f)[:3], len(look(f)))
    pc.actors_sub().destroy_actor(f)
imp.run("heath")
seen = set()
for a in [a for a in pc.all_actors() if a.get_actor_label().startswith("VEL_HEATH_Veg_")]:
    k = a.get_class().get_name()
    if k not in seen:
        seen.add(k); print(k, "PLACED", a.get_actor_label(), look(a)[:3], len(look(a)))
