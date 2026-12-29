"""hang_count.py: what stands or hangs in and on the ruins of Coop_Paris, and what of it is bound to one. Read only, never saves.
Writes Saved/Paris/ruins2/fall/hang_raw.json: the houses (name, class, mesh, transform, tags) and every other actor near one."""
import json
import unreal

unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).load_level('/Game/RTS_Survival/Maps/COOP/Coop_Paris')
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()


def place(a):
    t = a.get_actor_transform()
    q = t.rotation
    return {'at': list(t.translation.to_tuple()), 'q': [q.x, q.y, q.z, q.w], 's': list(t.scale3d.to_tuple())}


def row(a):
    o, e = a.get_actor_bounds(False)
    parent = a.get_attach_parent_actor()
    return dict(place(a), label=a.get_actor_label(), name=a.get_name(), cls=a.get_class().get_name(), tags=[str(t) for t in a.get_editor_property('tags')],
                o=list(o.to_tuple()), e=list(e.to_tuple()), parent=parent.get_name() if parent else None)


houses, others = [], []
for a in actors:
    if isinstance(a, unreal.DestructableEnvActor):
        r = row(a)
        r['meshes'] = [c.static_mesh.get_name() for c in a.get_components_by_class(unreal.StaticMeshComponent) if c.static_mesh]
        r['spots'] = [[c.get_name(), c.get_class().get_name(), [str(t) for t in c.get_editor_property('component_tags')], list(c.get_world_location().to_tuple())]
                      for c in a.get_components_by_class(unreal.SceneComponent) if not isinstance(c, (unreal.StaticMeshComponent, unreal.BoxComponent))]
        houses.append(r)
    else:
        others.append(a)
near = [row(a) for a in others]
json.dump({'houses': houses, 'others': near}, open('D:/UE5Projects/RTS_Survival/Saved/Paris/ruins2/fall/hang_raw.json', 'w'))
unreal.log('RUINFALL HANG houses=%d others=%d' % (len(houses), len(near)))
