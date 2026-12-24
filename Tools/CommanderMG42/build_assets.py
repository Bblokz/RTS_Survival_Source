"""Commander hull MG 42 assets (writes Content). Run after synthesize.py, headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -unattended
New assets only (no shared asset is edited):
  /Game/RTS_Survival/SpecialEffects/BulletStream/SW_CommanderMG42_Overload_Loop   looping wave (mix of both layers)
  /Game/RTS_Survival/SpecialEffects/BulletStream/Cue_CommanderMG42_Overload       duplicate of Cue_OverloadMG_Long
      (weapons sound class) with its wave player pointed at the loop and set to loop.
Also reports, read-only: Beh_CommanderMgs defaults, the HQ stream loop wave settings, and the colour values of
NS_PumaMG_LaunchEffect_BBlue (the commander MG 34 overload flash) for the C++ palette.
Report: Saved/CommanderMG42/build.json"""
import json
import re

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/'
OUT = ROOT + 'Saved/CommanderMG42/build.json'
FOLDER = '/Game/RTS_Survival/SpecialEffects/BulletStream'
WAVE = FOLDER + '/SW_CommanderMG42_Overload_Loop'
CUE = FOLDER + '/Cue_CommanderMG42_Overload'
SOURCE_CUE = '/Game/RTS_Survival/Sounds/WeaponSounds/SmallArms/MachineGuns/MG_OverLoaded/Cue_OverloadMG_Long'
HQ_WAVE = FOLDER + '/SW_BulletStream_Loop'
BEH = '/Game/RTS_Survival/Blueprints/Behaviours/WeaponAndVFX/Beh_CommanderMgs'
BLUE = '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PumaTurrets/50mmPuma/VFX/NS_PumaMG_LaunchEffect_BBlue'
RED = '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PumaTurrets/50mmPuma/VFX/NS_PumaMG_LaunchEffect_RedLong'
report = {'steps': [], 'errors': []}


def log(message):
    report['steps'].append(message)
    unreal.log_warning('CMD_MG42 ' + message)


def fail(message):
    report['errors'].append(message)
    unreal.log_error('CMD_MG42 FAIL ' + message)


def import_wave():
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', ROOT + 'Saved/CommanderMG42/SW_CommanderMG42_Overload_Loop.wav')
    task.set_editor_property('destination_path', FOLDER)
    task.set_editor_property('destination_name', 'SW_CommanderMG42_Overload_Loop')
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = unreal.load_asset(WAVE)
    if wave is None:
        raise RuntimeError('wave import failed')
    wave.set_editor_property('looping', True)
    hq = unreal.load_asset(HQ_WAVE)
    # Same class/attenuation/concurrency as the HQ loop so the two MG 42 streams sit at one level in the mix.
    for key in ('sound_class_object', 'attenuation_settings', 'concurrency_set', 'volume', 'pitch'):
        try:
            wave.set_editor_property(key, hq.get_editor_property(key))
        except Exception as error:  # noqa: BLE001
            log('copy %s skipped: %s' % (key, error))
    report['wave'] = {'duration': wave.get_editor_property('duration'), 'looping': wave.get_editor_property('looping'),
                      'class': str(wave.get_editor_property('sound_class_object'))}
    report['hq_wave'] = {k: str(hq.get_editor_property(k)) for k in ('duration', 'looping', 'sound_class_object',
                                                                    'attenuation_settings', 'volume')}
    log('wave imported %s' % report['wave'])
    return wave


def make_cue(wave):
    if unreal.EditorAssetLibrary.does_asset_exist(CUE):
        unreal.EditorAssetLibrary.delete_asset(CUE)
    cue = unreal.EditorAssetLibrary.duplicate_asset(SOURCE_CUE, CUE)
    if cue is None:
        raise RuntimeError('duplicate cue failed')
    first = cue.get_editor_property('first_node')
    players = []

    def walk(node):
        if isinstance(node, unreal.SoundNodeWavePlayer):
            players.append(node)
        for child in list(node.get_editor_property('child_nodes')):
            walk(child)
    walk(first)
    if len(players) != 1:
        raise RuntimeError('expected one wave player in %s, found %d' % (SOURCE_CUE, len(players)))
    players[0].set_editor_property('sound_wave', wave)
    players[0].set_editor_property('looping', True)
    # The loop is already level-matched to the HQ stream loop (played at 1.0); the source cue's 0.25 tamed the raw
    # overload recording. Pitch stays 1.0: any pitch change stretches the 0.048 s round grid off the muzzle flashes.
    if isinstance(first, unreal.SoundNodeModulator):
        report['source_modulator'] = [first.get_editor_property(k) for k in ('pitch_min', 'pitch_max', 'volume_min',
                                                                             'volume_max')]
        for key, value in (('pitch_min', 1.0), ('pitch_max', 1.0), ('volume_min', 1.0), ('volume_max', 1.0)):
            first.set_editor_property(key, value)
    cue.set_editor_property('volume_multiplier', 1.0)
    report['cue'] = {'first_node': first.get_class().get_name(), 'wave': players[0].get_editor_property(
        'sound_wave').get_path_name(), 'looping': players[0].get_editor_property('looping'),
        'class': str(cue.get_editor_property('sound_class_object')), 'volume': cue.get_editor_property(
            'volume_multiplier'), 'duration': cue.get_editor_property('duration')}
    log('cue built %s' % report['cue'])
    return cue


def export_text(asset):
    task = unreal.AssetExportTask()
    task.set_editor_property('object', asset)
    task.set_editor_property('exporter', unreal.ObjectExporterT3D())
    task.set_editor_property('filename', ROOT + 'Saved/CommanderMG42/%s.t3d' % asset.get_name())
    task.set_editor_property('automated', True)
    task.set_editor_property('prompt', False)
    task.set_editor_property('replace_identical', True)
    unreal.Exporter.run_asset_export_task(task)
    with open(task.get_editor_property('filename'), encoding='utf-8', errors='ignore') as handle:
        return handle.read()


def read_colours():
    for path in (BLUE, RED):
        system = unreal.load_asset(path)
        if system is None:
            fail('missing ' + path)
            continue
        text = export_text(system)
        colours = re.findall(r'\(R=[-\d.e]+,G=[-\d.e]+,B=[-\d.e]+,A=[-\d.e]+\)', text)
        names = sorted(set(re.findall(r'(?:Color|Colour)[A-Za-z_]*', text)))[:40]
        report[system.get_name()] = {'colours': sorted(set(colours))[:60], 'colour_names': names,
                                     't3d_bytes': len(text)}
        log('%s: %d colour literals' % (system.get_name(), len(colours)))


def read_behaviour():
    cls = unreal.EditorAssetLibrary.load_blueprint_class(BEH)
    cdo = unreal.get_default_object(cls)
    out = {}
    for key in ('minimal_weapon_calibre_to_apply_to', 'maximum_weapon_calibre_to_apply_to', 'weapon_names_to_apply_to'):
        try:
            out[key] = str(cdo.get_editor_property(key))
        except Exception as error:  # noqa: BLE001
            out[key] = 'n/a %s' % error
    for key in ('behaviour_weapon_multipliers', 'BehaviourWeaponMultipliers'):
        try:
            out['multipliers'] = cdo.get_editor_property(key).export_text()
            break
        except Exception as error:  # noqa: BLE001
            out['multipliers_err'] = str(error)
    report['beh_commander_mgs'] = out
    log('behaviour %s' % out)


def run():
    try:
        read_behaviour()
    except Exception as error:  # noqa: BLE001
        fail('behaviour: %s' % error)
    try:
        read_colours()
    except Exception as error:  # noqa: BLE001
        fail('colours: %s' % error)
    try:
        wave = import_wave()
        make_cue(wave)
        for path in (WAVE, CUE):
            if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
                fail('save failed ' + path)
        log('saved')
    except Exception as error:  # noqa: BLE001
        fail(str(error))
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1, default=str)
    unreal.log_warning('CMD_MG42 done errors=%d' % len(report['errors']))


run()
