"""Does scripted foliage work? Adds three plants through the foliage actor, counts, clears them. Saves nothing."""
import unreal
W = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
IFA = unreal.InstancedFoliageActor
print([n for n in dir(IFA) if "instances" in n.lower()])
ft = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Kursk/Vegetation/FoliageTypes/FT_KUV_Fescue_A")
sub = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
def count():
    n = {}
    for a in sub.get_all_level_actors():
        if isinstance(a, IFA):
            for c in a.get_components_by_class(unreal.InstancedStaticMeshComponent):
                n[(a.get_name(), c.static_mesh.get_name() if c.static_mesh else None)] = (c.get_instance_count(), str(c.get_collision_enabled()), c.get_class().get_name(), bool(c.cast_shadow), c.get_editor_property("instance_end_cull_distance"))
    return n
print("before", count())
IFA.add_instances(W, ft, [unreal.Transform(unreal.Vector(i * 300.0, 0, 500), unreal.Rotator(0, 0, 30 * i), unreal.Vector(1, 1, 1)) for i in range(3)])
print("added", count())
IFA.remove_all_instances(W, ft)
print("removed", count())
