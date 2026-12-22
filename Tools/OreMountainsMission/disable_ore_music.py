"""Run with the Ore Mountains persistent level current, outside PIE."""
DRY_RUN = True

import unreal


def disable_ore_music():
    map_path = '/Game/RTS_Survival/Maps/GerMissions/Ger_2ndOreMountains.Ger_2ndOreMountains'
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    if not world or world.get_path_name() != map_path:
        raise RuntimeError('Open Ger_2ndOreMountains outside PIE before running this job.')
    level = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).get_current_level()
    if not level or level.get_path_name() != map_path + ':PersistentLevel':
        raise RuntimeError('Make the Ore Mountains persistent level current first.')

    settings = world.get_world_settings()
    tag = unreal.Name('RTS.DisableMusic')
    before = list(settings.get_editor_property('tags'))
    if tag in before:
        print('Ore Mountains already has RTS.DisableMusic. No changes or save.')
        return

    after = before + [tag]
    print('DRY RUN' if DRY_RUN else 'APPLY', settings.get_path_name(), 'Tags',
          'BEFORE', before, '-> AFTER', after)
    if DRY_RUN:
        return

    settings.set_editor_property('tags', after)
    if list(settings.get_editor_property('tags')) != after:
        raise RuntimeError('World Settings tag verification failed. Level not saved.')
    if not unreal.EditorLoadingAndSavingUtils.save_current_level():
        raise RuntimeError('Ore Mountains tag changed in memory only. Level save failed.')
    print('Saved Ger_2ndOreMountains.')


disable_ore_music()
