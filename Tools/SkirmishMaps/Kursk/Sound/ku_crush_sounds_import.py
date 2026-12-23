"""Crushable prop sounds, step 3 (runs INSIDE the editor): import the 33 waves and make the eleven Sound Cues. Idempotent.

Reads  Saved/SkirmishMaps/Kursk/agents/sound/wav/S_KU_Crush_<Group>_<1..3>.wav (ku_crush_sounds_build.py)
Writes /Game/RTS_Survival/Sounds/Environment/KurskCrush/
  S_KU_Crush_<Group>_<n>   SoundWave (mono, 48 kHz); the SHA-1 of its WAV is kept as metadata, unchanged waves are skipped
  Cue_KU_Crush_<Group>     Modulator (pitch / volume roll) -> Random without replacement -> three wave players, sound class
                           RTS_SClass_Weapons. No attenuation or concurrency on the cue, as the Berlin furniture cues:
                           the crush call must pass Att_Collapse and SC_Collapse.
A new cue is a duplicate of Cue_Cactus_Collapse (Python cannot create Sound Cue graph nodes), so three waves is fixed.
Self-contained on purpose (no __file__, no sibling import): the command server execs this file.
Report: Saved/SkirmishMaps/Kursk/agents/sound/import_report.json. Last line: RESULT ku_crush_sounds_import OK | FAIL <why>.
"""
import hashlib
import json
import os
import traceback

import unreal

KU_PROJECT = 'D:/UE5Projects/RTS_Survival/'
KU_ROOT = KU_PROJECT + 'Saved/SkirmishMaps/Kursk/agents/sound/'
KU_DIR = '/Game/RTS_Survival/Sounds/Environment/KurskCrush'
KU_TEMPLATE = '/Game/RTS_Survival/Sounds/DestructionAndCollapse/Cactus/Cue_Cactus_Collapse'
KU_CLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Weapons'
KU_CALLER_ASSETS = ['/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse', '/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse']
KU_TAG = 'KurskCrushSourceSha1'
KU_PITCH, KU_VOLUME = (0.94, 1.06), (0.88, 1.0)
# group -> cue volume. Wheat is lower because a field replays its cue every 0.45 s and three of its long rustles overlap.
# The five small plants are lower still: one tank in a drift crushes about three patches at once, each replaying every 0.45 s.
# At these values that case stays under the Wheat field (patches_loudness in ku_crush_sounds_build.py; keep CUE_VOLUME there equal).
KU_GROUPS = {'DryGrass': 0.55, 'Wheat': 0.55, 'Rock': 0.75, 'FenceWood': 0.75, 'Stump': 0.75, 'ScrapMetal': 0.75,
             'Stalks': 0.36, 'Reeds': 0.31, 'Twigs': 0.45, 'Leaves': 0.42, 'Tumbleweed': 0.38}
KU_EAL = unreal.EditorAssetLibrary


def ku_save(asset_path):
    if not KU_EAL.save_asset(asset_path, only_if_is_dirty=False):
        raise RuntimeError('save failed (is the asset open in another editor?): ' + asset_path)
    if not os.path.isfile(KU_PROJECT + 'Content/' + asset_path[len('/Game/'):] + '.uasset'):
        raise RuntimeError('no file on disk after the save: ' + asset_path)


def ku_wave(name, sound_class):
    wav = KU_ROOT + 'wav/' + name + '.wav'
    if not os.path.isfile(wav):
        raise RuntimeError(wav + ' missing: run ku_crush_sounds_build.py')
    with open(wav, 'rb') as handle:
        digest = hashlib.sha1(handle.read()).hexdigest()
    path = f'{KU_DIR}/{name}'
    if KU_EAL.does_asset_exist(path):
        wave = unreal.load_asset(path)
        if KU_EAL.get_metadata_tag(wave, KU_TAG) == digest and wave.get_editor_property('sound_class_object') == sound_class:
            return wave, 'unchanged'
    task = unreal.AssetImportTask()
    for key, value in dict(filename=wav, destination_path=KU_DIR, destination_name=name, automated=True, replace_existing=True,
                           save=False, factory=unreal.SoundFactory()).items():
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = unreal.load_asset(path)
    if wave is None:
        raise RuntimeError('import failed: ' + wav)
    wave.set_editor_property('sound_class_object', sound_class)      # an import over an asset resets it
    KU_EAL.set_metadata_tag(wave, KU_TAG, digest)
    ku_save(path)
    return wave, 'imported'


def ku_nodes(cue):
    """-> (modulator, random, [wave players]), or None when the cue has another shape."""
    modulator = cue.get_editor_property('first_node')
    if not isinstance(modulator, unreal.SoundNodeModulator):
        return None
    children = list(modulator.get_editor_property('child_nodes'))
    if len(children) != 1 or not isinstance(children[0], unreal.SoundNodeRandom):
        return None
    players = list(children[0].get_editor_property('child_nodes'))
    if not players or not all(isinstance(player, unreal.SoundNodeWavePlayer) for player in players):
        return None
    return modulator, children[0], players


def ku_state(cue):
    nodes = ku_nodes(cue)
    if nodes is None:
        return None
    modulator, random, players = nodes
    waves = [player.get_editor_property('sound_wave') for player in players]
    sound_class = cue.get_editor_property('sound_class_object')
    return dict(volume=round(cue.get_editor_property('volume_multiplier'), 4),
                pitch=[round(modulator.get_editor_property(k), 4) for k in ('pitch_min', 'pitch_max')],
                roll=[round(modulator.get_editor_property(k), 4) for k in ('volume_min', 'volume_max')],
                without_replacement=bool(random.get_editor_property('randomize_without_replacement')),
                waves=[wave.get_path_name().split('.')[0] if wave else None for wave in waves],
                sound_class=sound_class.get_name() if sound_class else None,
                attenuation=str(cue.get_editor_property('attenuation_settings')))


def ku_wanted(group):
    return dict(volume=KU_GROUPS[group], pitch=list(KU_PITCH), roll=list(KU_VOLUME), without_replacement=True,
                waves=[f'{KU_DIR}/S_KU_Crush_{group}_{n}' for n in (1, 2, 3)], sound_class=KU_CLASS.split('/')[-1], attenuation='None')


def ku_cue(group, waves, sound_class):
    path = f'{KU_DIR}/Cue_KU_Crush_{group}'
    created = not KU_EAL.does_asset_exist(path)
    if created and KU_EAL.duplicate_asset(KU_TEMPLATE, path) is None:
        raise RuntimeError('could not duplicate the template cue to ' + path)
    cue = unreal.load_asset(path)
    if not created and ku_state(cue) == ku_wanted(group):
        return 'unchanged'
    nodes = ku_nodes(cue)
    if nodes is None or len(nodes[2]) != len(waves):
        raise RuntimeError(f'{path} is not Modulator -> Random -> {len(waves)} wave players; delete it and check the template cue')
    modulator, random, players = nodes
    for player, wave in zip(players, waves):
        player.set_editor_property('sound_wave', wave)
        player.set_editor_property('looping', False)
    random.set_editor_property('randomize_without_replacement', True)
    random.set_editor_property('weights', [1.0] * len(waves))
    modulator.set_editor_property('pitch_min', KU_PITCH[0])
    modulator.set_editor_property('pitch_max', KU_PITCH[1])
    modulator.set_editor_property('volume_min', KU_VOLUME[0])
    modulator.set_editor_property('volume_max', KU_VOLUME[1])
    cue.set_editor_property('volume_multiplier', KU_GROUPS[group])
    cue.set_editor_property('pitch_multiplier', 1.0)
    cue.set_editor_property('sound_class_object', sound_class)
    cue.set_editor_property('attenuation_settings', None)
    cue.set_editor_property('override_attenuation', False)
    cue.modify()
    ku_save(path)
    return 'created' if created else 'updated'


def ku_run():
    sound_class = unreal.load_asset(KU_CLASS)
    for path in [KU_CLASS, KU_TEMPLATE] + KU_CALLER_ASSETS:
        if not KU_EAL.does_asset_exist(path):
            raise RuntimeError(path + ' missing')
    report, bad = {}, []
    for group in KU_GROUPS:
        waves = []
        for n in (1, 2, 3):
            name = f'S_KU_Crush_{group}_{n}'
            wave, action = ku_wave(name, sound_class)
            waves.append(wave)
            seconds, channels = wave.get_editor_property('duration'), wave.get_editor_property('num_channels')
            report[name] = dict(action=action, seconds=round(seconds, 3), channels=channels)
            if channels != 1 or not 0.3 < seconds < 1.8:
                bad.append(f'{name}: {channels} channels, {seconds:.2f} s')
        action = ku_cue(group, waves, sound_class)
        state = ku_state(unreal.load_asset(f'{KU_DIR}/Cue_KU_Crush_{group}'))
        report[f'Cue_KU_Crush_{group}'] = dict(action=action, state=state, as_wanted=state == ku_wanted(group))
        if state != ku_wanted(group):
            bad.append(f'Cue_KU_Crush_{group} read back {state}')
        print(f'KU_CRUSH Cue_KU_Crush_{group}: {action}')
    with open(KU_ROOT + 'import_report.json', 'w') as handle:
        json.dump(report, handle, indent=1)
    if bad:
        raise RuntimeError('; '.join(bad))


try:
    ku_run()
    print('RESULT ku_crush_sounds_import OK')
except Exception as ku_error:  # noqa: BLE001
    print(traceback.format_exc())
    print(f'RESULT ku_crush_sounds_import FAIL {ku_error}')
