"""Dry run on the open map: which actors carry an RTS component and with which owner, grouped by class; projectile
Niagara actors; the level script blueprint's graphs."""
import collections
import unreal

subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
print("open map", world.get_path_name())
owned = collections.defaultdict(list)
for actor in subsystem.get_all_level_actors():
    parts = actor.get_components_by_class(unreal.RTSComponent)
    if not parts:
        continue
    owner = int(parts[0].get_editor_property("owning_player"))
    owned[(owner, actor.get_class().get_name())].append(actor.get_actor_label())
for (owner, name), labels in sorted(owned.items()):
    print("owner %d %4d %s :: %s" % (owner, len(labels), name, ", ".join(labels[:4])))
for actor in subsystem.get_all_level_actors():
    if isinstance(actor, unreal.NiagaraActor):
        system = actor.get_component_by_class(unreal.NiagaraComponent).get_asset()
        if system and "Projectile" in system.get_name():
            print("projectile niagara", actor.get_actor_label(), system.get_path_name())
level_name = world.get_name()
script = unreal.find_object(None, "%s:PersistentLevel.%s" % (world.get_path_name(), level_name))
print("level script object", script)
lsb = unreal.load_object(None, world.get_path_name().split(".")[0] + "." + level_name + "_C") if False else None
for suffix in (":PersistentLevel.%s" % level_name,):
    obj = unreal.find_object(None, world.get_path_name() + suffix)
    print("lsb", suffix, obj)
