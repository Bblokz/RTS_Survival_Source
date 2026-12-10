# Save Ger_Berlin after rt_berlin_place.py: remove the temporary capture actor, wait for the navmesh build, save only the
# map package. Sent through rt_cmd.py (uses the server's _defer hook to wait). Pattern: giftschimmer/gift_save.py.
import unreal

world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor):
    if a.get_actor_label().startswith('TMP_RadTree'):
        eas.destroy_actor(a)
n = sum(1 for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_actor_label().startswith('RADTREE_'))
gift = sum(1 for a in unreal.GameplayStatics.get_all_actors_of_class(world, unreal.Actor) if a.get_actor_label().startswith('FOL_Gift_'))
print('trees', n, 'giftschimmer holders still there', gift)
_state = {'ticks': 0}


def _wait_and_save():
    _state['ticks'] += 1
    nav = unreal.NavigationSystemV1.get_navigation_system(world)
    if nav is not None and nav.is_navigation_being_built(world) and _state['ticks'] < 20000:
        return False
    if _state['ticks'] < 30:
        return False
    ok = unreal.EditorLoadingAndSavingUtils.save_packages([world.get_outermost()], True)
    print('saved', ok, 'after ticks', _state['ticks'])
    return True


_defer = _wait_and_save
