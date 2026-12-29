"""What lies on the east Radixite field, and what stands on hill 1 where no navigation is? (saves nothing)"""
exec(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain/req/setup.py").read())
import os
pc.MAP_PATH = "/Game/RTS_Survival/Maps/GerMissions/Ger_Velbert/Scratch/" + os.environ.get("HEATH_MAP", "Heath_Scratch")
pc.open_map()
for x, y in ((17600, -12000),):
    print("FIELD", x, y, "ground", round(pc.ground_z(x, y)))
    for a in pc.all_actors():
        p = a.get_actor_location()
        if (p.x - x) ** 2 + (p.y - y) ** 2 < 2200 ** 2 and "RadCrust" not in a.get_actor_label() and "Landscape" not in a.get_class().get_name():
            for c in a.get_components_by_class(unreal.MeshComponent):
                m = c.get_editor_property("static_mesh") if isinstance(c, unreal.StaticMeshComponent) else None
                w = c.get_world_location()
                print(" ", a.get_actor_label(), a.get_class().get_name(), c.get_name(), m.get_name() if m else c.get_class().get_name(), "above ground", round(w.z - pc.ground_z(w.x, w.y)), "visible", c.is_visible(), [q.get_name() if q else None for q in c.get_materials()][:2])
