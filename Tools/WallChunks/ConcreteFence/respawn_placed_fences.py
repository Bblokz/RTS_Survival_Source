"""Replaces every placed PostApo concrete fence in the open editor level with a fresh spawn of its class (same
transform, label, folder, tags), so its components take the Blueprint's current defaults.

Why (2026-12-01): the Blueprints were re-authored (own debris, Crumble=1, the Long panel's 10.2 m wall line) while
Ger_Berlin was loaded in the same editor. The authoring writes the component templates without propagating to placed
instances, so on recompile the instances kept their old values as per-instance overrides (old debris, the 3.4 m line,
no crumble), and a map save would write those out. Exec inside the editor (berlin_editor_server request).
"""
import unreal

PREFIX = 'BP_Dest_PostApo_ConcreteFence'
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
replaced = 0
for old in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
    cls = old.get_class()
    if not cls.get_name().startswith(PREFIX):
        continue
    transform = old.get_actor_transform()
    label = old.get_actor_label()
    folder = old.get_folder_path()
    tags = list(old.tags)
    new = actors.spawn_actor_from_class(cls, transform.translation, transform.rotation.rotator())
    new.set_actor_scale3d(transform.scale3d)
    new.set_folder_path(folder)
    new.tags = tags
    actors.destroy_actor(old)
    new.set_actor_label(label)
    replaced += 1
check = []
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
    if a.get_class().get_name().startswith(PREFIX):
        holes = a.get_component_by_class(unreal.WallHoleDamageComponent)
        breach = a.get_component_by_class(unreal.WallTankBreachComponent)
        check.append((holes.get_editor_property('debris_meshes')[0].get_name(),
                      round(holes.get_editor_property('field_settings').get_editor_property('wall_path_points')[1].y),
                      breach.get_editor_property('settings').get_editor_property('crumble_in_place_on_death')))
print('replaced', replaced, 'distinct component states', sorted(set(check)))
