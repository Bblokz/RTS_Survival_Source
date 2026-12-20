"""Clears only the second start's alternate HQ square on the authored map (land.py does it on a fresh one)."""
import unreal
X0, Y0, X1, Y1 = 850, 41500, 2850, 43500
S = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in S.get_all_level_actors():
    for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
        spots = [c.get_instance_transform(i, True).translation for i in range(c.get_instance_count())]
        hits = [i for i, p in enumerate(spots) if X0 < p.x < X1 and Y0 < p.y < Y1]
        if hits:
            a.modify(); c.modify(); c.remove_instances(hits); print(a.get_actor_label(), c.static_mesh.get_name(), len(hits))
