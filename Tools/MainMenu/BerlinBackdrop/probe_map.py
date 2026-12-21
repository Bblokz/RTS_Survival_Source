"""Lists the open/loaded map's actors by class (counts + labels of non-dressing classes) and its world settings."""
import collections
import unreal

MAP = globals().get("PROBE_MAP", "/Game/RTS_Survival/Blueprints/GameUI/StartGame/StartGame")
world = unreal.EditorLoadingAndSavingUtils.load_map(MAP)
subsystem = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
actors = subsystem.get_all_level_actors()
by_class = collections.defaultdict(list)
for actor in actors:
    by_class[actor.get_class().get_name()].append(actor.get_actor_label())
print("map", MAP, "actors", len(actors))
for name, labels in sorted(by_class.items(), key=lambda item: -len(item[1])):
    print("%5d %s :: %s" % (len(labels), name, ", ".join(labels[:6])))
settings = world.get_world_settings()
for prop in ("default_game_mode",):
    try:
        print(prop, settings.get_editor_property(prop))
    except Exception as error:
        print(prop, "ERR", error)
print("streaming levels", [l.get_world_asset_package_name() if hasattr(l, "get_world_asset_package_name") else str(l)
                           for l in unreal.EditorLevelUtils.get_levels(world)])
