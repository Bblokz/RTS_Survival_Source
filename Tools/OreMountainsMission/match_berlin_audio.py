"""Run with Ore current in the DebugGame editor, outside PIE. Settings only. Local sound spots are informational."""
DRY_RUN = True

import unreal


def match_berlin_audio():
    root = '/Game/RTS_Survival/Maps/GerMissions/'
    ore = root + 'Ger_2ndOreMountains.Ger_2ndOreMountains'
    berlin = root + 'Ger_Berlin.Ger_Berlin'
    editor = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem)
    levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)

    def guard():
        world = editor.get_editor_world()
        level = levels.get_current_level()
        if (editor.get_game_world() or not world or world.get_path_name() != ore
                or not level or level.get_path_name() != ore + ':PersistentLevel'):
            raise RuntimeError('Require Ore Mountains current persistent level outside PIE.')

    guard()
    source = unreal.load_asset(berlin)
    if not source or source.get_path_name() != berlin:
        raise RuntimeError('Failed to read Berlin package. No map switch attempted.')
    guard()

    def actors(path):
        # A package-only world need not have an initialized gameplay actor iterator.
        level = path + ':PersistentLevel'
        return [a for a in unreal.ObjectIterator(unreal.Actor)
                if a.get_outer().get_path_name() == level]

    def cls(a):
        return a.get_class().get_name()

    def one(items, what):
        if len(items) != 1:
            raise RuntimeError('Expected one %s, found %s' % (what, [a.get_path_name() for a in items]))
        return items[0]

    def prop(obj, key):
        return obj.get_editor_property(key)

    def show(value):
        if hasattr(value, 'export_text'):
            return value.export_text()
        if hasattr(value, 'get_path_name'):
            return value.get_path_name()
        if isinstance(value, list):
            return str([str(t) for t in value])
        return str(value)

    def tags(a):
        return list(prop(a, 'tags'))

    def dependencies(path):
        registry = unreal.AssetRegistryHelpers.get_asset_registry()
        opts = unreal.AssetRegistryDependencyOptions(include_soft_package_references=True,
                                                     include_hard_package_references=True)
        paths = registry.get_dependencies(path.split('.')[0], opts) or []
        return sorted(str(p) for p in paths if any(word in str(p).lower() for word in
                      ('music', 'ambience', 'soundscape', 'palette', 'soundmix', 'reverb', 'playlist')))

    def inventory(items):
        ws = one([a for a in items if cls(a) == 'WorldSettings'], 'WorldSettings')
        manager = one([a for a in items if cls(a) == 'BP_MissionManager_C'], 'mission manager')
        spots, other = [], []
        for a in items:
            kind = cls(a)
            if kind == 'AmbientSound' or kind.startswith('BP_BerlinSnd_'):
                # Labels can repeat, and package-only Blueprints may lack constructed components.
                sounds = [show(prop(c, 'Sound')) for c in a.get_components_by_class(unreal.AudioComponent)]
                spots.append('%s (%s) %s' % (a.get_actor_label(), kind, sounds))
            elif any(s in kind.lower() for s in ('audiovolume', 'soundscape', 'musicmanager',
                                                  'soundmix', 'reverb', 'playlist', 'ambientsound')):
                other.append(a.get_path_name())
            else:
                for component in a.get_components_by_class(unreal.AudioComponent):
                    sound = prop(component, 'Sound')
                    if sound and any(s in show(sound).lower() for s in ('ambience', 'music', 'soundscape')):
                        other.append(component.get_path_name() + ' ' + show(sound))
        return ws, manager, spots, other

    bw, bm, bs, extra = inventory(actors(berlin))
    mute = unreal.Name('RTS.DisableMusic')

    def plan(verbose):
        ow, om, osounds, unexpected = inventory(actors(ore))
        changes = []

        def row(name, left, right):
            if verbose:
                print(name, '|', show(left), '|', show(right))

        def compare(obj, key, target, name, source_value=None):
            before = tags(obj) if key == 'tags' else prop(obj, key)
            row(name + '.' + key, target if source_value is None else source_value, before)
            if show(before) != show(target):
                print(name, key, 'BEFORE', show(before), '-> AFTER', show(target))
                changes.append((obj, key, target))

        if verbose:
            print('DRY RUN' if DRY_RUN else 'APPLY', 'Setting | Berlin | Ore')
            row('On-disk audio / palette dependencies (includes FX)', dependencies(berlin), dependencies(ore))
        row('Audio volumes / soundscape managers / mixes / playlists', extra, unexpected)
        row('Local audio actor count', len(bs), len(osounds))
        row('Local sound spots (information only)', sorted(bs), sorted(osounds))
        if extra or unexpected:
            raise RuntimeError('Review unexpected audio systems before applying: ' + str(extra + unexpected))

        target_tags = [t for t in tags(ow) if t != mute]
        compare(ow, 'tags', target_tags, 'WorldSettings', tags(bw))
        for key in ('DefaultReverbSettings', 'DefaultAmbientZoneSettings', 'DefaultBaseSoundMix'):
            compare(ow, key, prop(bw, key), 'WorldSettings')
        for key in ('M_AmbienceType', 'bUseDynamicBattleMusic', 'DynamicMusicProfile'):
            compare(om, key, prop(bm, key), 'MissionManager')

        return changes

    work = plan(True)
    if not work:
        print('No changes. No save.')
        return
    if DRY_RUN:
        print('Dry run complete. No edits or save.')
        return
    guard()
    with unreal.ScopedEditorTransaction('Match Ore audio to Berlin'):
        for obj, key, value in work:
            if not obj or not obj.get_path_name().startswith(ore + ':PersistentLevel.'):
                raise RuntimeError('Invalid write target for ' + key)
            obj.modify()
            obj.set_editor_property(key, value)
        if plan(False):
            raise RuntimeError('Audio verification failed. Ore not saved.')
    guard()
    if not unreal.EditorLoadingAndSavingUtils.save_current_level():
        raise RuntimeError('Ore save failed. Changes in memory only.')
    print('Verified and saved Ger_2ndOreMountains only.')


match_berlin_audio()
