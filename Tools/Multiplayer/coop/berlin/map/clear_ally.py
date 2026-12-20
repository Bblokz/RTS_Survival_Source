"""Frees the second player's start of ruins (owner's wish). Inside INNER every ruin, heap and merged rubble goes; in the
ring up to OUTER only one-storey ruins and low heaps stay. Safe to run again; land.py output must already be on the map."""
import collections

import unreal

INNER = (-5200, 38600, 9000, 50300)
OUTER = (-9000, 36000, 9000, 53420)
# Foundations whose walls are gone: three by the cemetery wall and the courtyard on the eastern edge.
EMPTY = [(-4700, 35900, -1000, 38700), (7600, 50300, 10300, 53420)]
RUINS = ("RUIN_", "FOOT_", "BER_HeapCover", "BER_Cover", "RUBDECAL_", "FURN_", "DET_B_furn", "AMB_Litter", "BFD_", "DET_D_furn", "BP_BerlinFurn")
TALL = ("_E2_", "_B2_", "_B3_", "_B4_", "_B5_", "_B6_", "_B7_")
RUBBLE = ("DBK_Concrete", "BerlinFoot", "Floor_Tile", "FurnDebris", "Brick", "Rubble", "Slab", "Stub", "Debris", "Ruin")
S = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)


def inside(area, place):
    return area[0] < place.x < area[2] and area[1] < place.y < area[3]


def run():
    gone, kept, left = [], [], collections.Counter()
    removed = collections.Counter()
    for actor in S.get_all_level_actors():
        label, place = actor.get_actor_label(), actor.get_actor_location()
        if label.startswith(RUINS) and not label.startswith("COOP_") and inside(OUTER, place):
            if inside(INNER, place) or any(t in label for t in TALL) or (
                    label.startswith("BFD_") and any(inside(e, place) for e in EMPTY)):
                gone.append(label)
                S.destroy_actor(actor)
            else:
                kept.append(label)
            continue
        for part in actor.get_components_by_class(unreal.InstancedStaticMeshComponent):
            if label.startswith("COOP_") or not part.static_mesh:
                continue
            spots = [part.get_instance_transform(i, True).translation for i in range(part.get_instance_count())]
            hits = [i for i, p in enumerate(spots) if inside(INNER, p) or any(inside(e, p) for e in EMPTY)]
            if not hits:
                continue
            name = part.static_mesh.get_name()
            if any(w.lower() in name.lower() for w in RUBBLE):
                actor.modify()
                part.modify()
                part.remove_instances(hits)
                removed[name] += len(hits)
            else:
                left[name] += len(hits)
    print("removed", len(gone), gone)
    print("kept at the edge", kept)
    print("rubble", dict(removed))
    print("left", dict(left))


run()
