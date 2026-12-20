"""Frees the ground where the Soviet base needs its refinery. Ruins, heaps and loose rubble inside PAD go. Safe to run again."""
import unreal

PAD = (7800, -33800, 13800, -28200)
RUINS = ("RUIN_", "FOOT_", "BER_HeapCover", "BER_Cover", "RUBDECAL_", "FURN_", "DET_B_furn", "AMB_Litter", "BFD_")
RUBBLE = ("concrete", "berlinfoot", "floor_tile", "brick", "rubble", "slab", "stub", "debris", "ruin")
# Larger actors hold the instances of a whole district: only their instances inside the pad may go.
LARGEST_PIECE = 1500.0
S = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def overlaps(origin, extent):
    return (origin.x + extent.x > PAD[0] and origin.x - extent.x < PAD[2]
            and origin.y + extent.y > PAD[1] and origin.y - extent.y < PAD[3])


def run():
    gone, rubble = [], 0
    for actor in S.get_all_level_actors():
        label = actor.get_actor_label()
        origin, extent = actor.get_actor_bounds(False)
        if label.startswith(RUINS) and max(extent.x, extent.y) < LARGEST_PIECE:
            if overlaps(origin, extent):
                gone.append(label)
                S.destroy_actor(actor)
            continue
        for part in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
            if not part.static_mesh or not (label.startswith(RUINS)
                                            or any(w in part.static_mesh.get_name().lower() for w in RUBBLE)):
                continue
            hits = [i for i in range(part.get_instance_count())
                    if overlaps(part.get_instance_transform(i, True).translation, unreal.Vector(0, 0, 0))]
            if hits:
                actor.modify()
                part.modify()
                part.remove_instances(hits)
                rubble += len(hits)
    print("removed", len(gone), gone, "rubble", rubble)


run()
