"""Lists the map actors of SK_Spreeinsel whose components overlap the wall pieces of a showcase run (read-only).

Input: Saved/SkirmishAI/RusHQ/spree_wall_boxes.json (actor, min, max world bounds per piece). Output: map_overlaps.json
with each overlapping component's collision setup, to see why USkirmishWallComponent's blocker probe missed it.
"""
import json

import unreal

MAP = '/Game/RTS_Survival/Maps/Skirmish/SK_Spreeinsel'
IN = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/RusHQ/spree_wall_boxes.json'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/SkirmishAI/RusHQ/map_overlaps.json'
SHRINK = 30.0  # ignore contact within this many cm (touching the wall's face)


def overlaps(a_min, a_max, b_min, b_max):
    return all(a_min[i] + SHRINK < b_max[i] and b_min[i] + SHRINK < a_max[i] for i in range(3))


def main():
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    boxes = json.load(open(IN))
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    found = []
    for actor in actors:
        if isinstance(actor, unreal.LandscapeProxy):
            continue
        for comp in actor.get_components_by_class(unreal.PrimitiveComponent):
            if isinstance(comp, unreal.InstancedStaticMeshComponent):
                count = comp.get_instance_count()
                for index in range(count):
                    t = comp.get_instance_transform(index, True)
                    mesh = comp.get_editor_property('static_mesh')
                    if mesh is None:
                        break
                    bb = mesh.get_bounding_box()
                    corners = [t.transform_location(unreal.Vector(x, y, z)) for x in (bb.min.x, bb.max.x)
                               for y in (bb.min.y, bb.max.y) for z in (bb.min.z, bb.max.z)]
                    mn = [min(c.x for c in corners), min(c.y for c in corners), min(c.z for c in corners)]
                    mx = [max(c.x for c in corners), max(c.y for c in corners), max(c.z for c in corners)]
                    hit = [b['actor'] for b in boxes if overlaps(mn, mx, b['min'], b['max'])]
                    if hit:
                        found.append(describe(actor, comp, mn, mx, hit, index))
                continue
            o, e, _ = unreal.SystemLibrary.get_component_bounds(comp)
            mn = [o.x - e.x, o.y - e.y, o.z - e.z]
            mx = [o.x + e.x, o.y + e.y, o.z + e.z]
            hit = [b['actor'] for b in boxes if overlaps(mn, mx, b['min'], b['max'])]
            if hit:
                found.append(describe(actor, comp, mn, mx, hit, -1))
    with open(OUT, 'w') as handle:
        json.dump(found, handle, indent=1)
    print('[WallMap] overlaps', len(found))


def describe(actor, comp, mn, mx, hit, index):
    mesh = comp.get_editor_property('static_mesh') if isinstance(comp, unreal.StaticMeshComponent) else None
    return {'actor': actor.get_name(), 'actor_class': actor.get_class().get_name(), 'label': actor.get_actor_label(),
            'component': comp.get_name(), 'component_class': comp.get_class().get_name(), 'instance': index,
            'mesh': mesh.get_path_name() if mesh else '', 'min': [round(v) for v in mn], 'max': [round(v) for v in mx],
            'collision_enabled': str(comp.get_collision_enabled()), 'object_type': str(comp.get_collision_object_type()),
            'profile': str(comp.get_collision_profile_name()), 'walls': hit[:4]}


main()
