"""Imports the Yak-3 UBS 12.7 mm set (build_aircraft_12mm_sounds.py) and fills ONLY DA_AircraftGunAudio.HeavyMachineGun.

The other sets (MachineGun, Cannon, HeavyCannon, StrafeCannon), attenuations, concurrencies and the calibre thresholds
stay as they are. HeavyMachineGun starts as a copy of MachineGun (volumes, timing, unit-hit interval, pitch range),
then gets the 12.7 mm waves. Strafe MGs of HeavyMachineGunFromCalibreMm (11 mm) and up use it once it has a fire loop.

Reads D:/UE_Assets/Sounds/WeaponFire/AircraftGuns/S_Aircraft12mm_*.wav and writes the SoundWaves into
/Game/RTS_Survival/Sounds/WeaponSounds/AircraftGuns/ with the settings of the MG waves (sound class, attenuation and
concurrency copied from S_AircraftMG_FireLoop_Pair); *Loop* waves loop. The source WAV's SHA-1 is kept as metadata,
so an unchanged wave is skipped on a re-run. Saves only the new waves and the data asset.

Launch (headless; needs an editor build with UAircraftGunAudioDataAsset::HeavyMachineGun):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
    -unattended -nosplash -nullrhi -NoSound -nop4 -DisablePlugins=Fab
The pythonscript commandlet hides Python log output: results go to Saved/AircraftGunAudio/import_12mm_report.txt.
"""
import hashlib
import os
import traceback

import unreal

WAVES = 'D:/UE_Assets/Sounds/WeaponFire/AircraftGuns/'
PREFIX = 'S_Aircraft12mm_'
FOLDER = '/Game/RTS_Survival/Sounds/WeaponSounds/AircraftGuns'
CONTENT = 'D:/UE5Projects/RTS_Survival/Content/'
DATA = FOLDER + '/DA_AircraftGunAudio'
REFERENCE_WAVE = FOLDER + '/S_AircraftMG_FireLoop_Pair'
FALLBACK_SOUND_CLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Weapons'
REPORT = 'D:/UE5Projects/RTS_Survival/Saved/AircraftGunAudio/import_12mm_report.txt'
HASH_TAG = 'AircraftGunSourceSha1'
# Wave settings copied from the reference MG wave (whichever exist in this engine's Python API).
COPIED_WAVE_PROPERTIES = ('sound_class_object', 'attenuation_settings', 'concurrency_set', 'override_concurrency',
                          'virtualization_mode', 'priority')
# Non-sound fields of FAircraftGunSoundSet copied from the MachineGun set as a start.
COPIED_SET_FIELDS = ('fire_volume', 'volley_one_shot_min_interval_seconds', 'impact_volume',
                     'unit_hit_min_interval_seconds', 'many_guns_from_sockets', 'stop_after_missed_volleys',
                     'min_stop_gap_seconds', 'max_stop_gap_seconds', 'loop_fade_out_seconds', 'pitch_range',
                     'impact_centre_follow_share')
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
LINES = []


def log(message):
    LINES.append(message)
    unreal.log_warning('UBS12_SND ' + message)


def save(asset):
    path = asset.get_path_name().split('.')[0]
    ok = bool(EAL.save_asset(path, only_if_is_dirty=False))
    if not (ok and os.path.isfile(CONTENT + path[len('/Game/'):] + '.uasset')):
        raise RuntimeError('save failed: ' + path)


def reference_settings():
    """Settings of the MG fire loop wave, so the new waves play exactly like the MG waves."""
    settings = {}
    reference = unreal.load_asset(REFERENCE_WAVE) if EAL.does_asset_exist(REFERENCE_WAVE) else None
    if reference is None:
        log(f'WARNING reference wave {REFERENCE_WAVE} missing: sound class {FALLBACK_SOUND_CLASS} only')
        settings['sound_class_object'] = unreal.load_asset(FALLBACK_SOUND_CLASS)
        return settings
    for prop in COPIED_WAVE_PROPERTIES:
        try:
            settings[prop] = reference.get_editor_property(prop)
        except Exception:  # noqa: BLE001  (property not exposed in this engine version)
            continue
    if settings.get('sound_class_object') is None:
        settings['sound_class_object'] = unreal.load_asset(FALLBACK_SOUND_CLASS)
    log('wave settings from %s: %s' % (REFERENCE_WAVE, ', '.join(
        f'{k}={v.get_name() if hasattr(v, "get_name") else v}' for k, v in settings.items())))
    return settings


def settings_match(wave, settings):
    for prop, value in settings.items():
        try:
            if str(wave.get_editor_property(prop)) != str(value):  # str: Unreal sets/structs compare by identity
                return False
        except Exception:  # noqa: BLE001
            return False
    return True


def import_wave(name, settings):
    wav = WAVES + name + '.wav'
    digest = hashlib.sha1(open(wav, 'rb').read()).hexdigest()
    path = f'{FOLDER}/{name}'
    looping = 'Loop' in name
    if EAL.does_asset_exist(path):
        wave = unreal.load_asset(path)
        if (EAL.get_metadata_tag(wave, HASH_TAG) == digest and bool(wave.get_editor_property('looping')) == looping
                and settings_match(wave, settings)):
            return wave, 'unchanged'
    task = unreal.AssetImportTask()
    task.set_editor_property('filename', wav)
    task.set_editor_property('destination_path', FOLDER)
    task.set_editor_property('destination_name', name)
    task.set_editor_property('automated', True)
    task.set_editor_property('replace_existing', True)
    task.set_editor_property('save', False)
    task.set_editor_property('factory', unreal.SoundFactory())
    TOOLS.import_asset_tasks([task])
    wave = unreal.load_asset(path)
    if wave is None:
        raise RuntimeError('import failed: ' + wav)
    # An import over an existing asset resets these.
    for prop, value in settings.items():
        try:
            wave.set_editor_property(prop, value)
        except Exception as error:  # noqa: BLE001
            log(f'WARNING {name}: could not set {prop}: {error!r}')
    wave.set_editor_property('looping', looping)
    EAL.set_metadata_tag(wave, HASH_TAG, digest)
    save(wave)
    return wave, 'imported'


def name_of(sound):
    return sound.get_name() if sound else 'None'


def describe_set(s):
    fields = []
    for prop in ('fire_loop_few_guns', 'fire_loop_many_guns', 'impact_loop_soft_few_guns', 'impact_loop_soft_many_guns',
                 'impact_loop_hard_few_guns', 'impact_loop_hard_many_guns'):
        fields.append(f'{prop}={name_of(s.get_editor_property(prop))}')
    for prop in ('fire_tails', 'fire_volley_one_shots', 'impact_tails', 'unit_hit_clusters'):
        fields.append(f'{prop}=[{", ".join(name_of(x) for x in s.get_editor_property(prop))}]')
    for prop in COPIED_SET_FIELDS:
        fields.append(f'{prop}={s.get_editor_property(prop)}')
    return '\n    '.join(fields)


def run():
    data = unreal.load_asset(DATA)
    if data is None:
        raise RuntimeError(DATA + ' missing')
    try:
        data.get_editor_property('heavy_machine_gun')
    except Exception as error:  # noqa: BLE001
        raise RuntimeError('DA_AircraftGunAudio has no heavy_machine_gun property: the editor build running this '
                           'script predates FAircraftGunSoundSet HeavyMachineGun (rebuild the editor target). '
                           + repr(error))
    mg_fire_before = name_of(data.get_editor_property('machine_gun').get_editor_property('fire_loop_few_guns'))

    settings = reference_settings()
    names = sorted(f[:-4] for f in os.listdir(WAVES) if f.startswith(PREFIX) and f.endswith('.wav'))
    if not names:
        raise RuntimeError(f'no {PREFIX}*.wav in {WAVES}: run build_aircraft_12mm_sounds.py first')
    waves = {}
    for name in names:
        wave, action = import_wave(name, settings)
        waves[name[len(PREFIX):]] = wave
        log(f'{action:9s} {name} ({wave.get_editor_property("duration"):.2f}s, '
            f'loop={bool(wave.get_editor_property("looping"))})')

    mg = data.get_editor_property('machine_gun')
    heavy = unreal.AircraftGunSoundSet()
    for prop in COPIED_SET_FIELDS:
        heavy.set_editor_property(prop, mg.get_editor_property(prop))
    heavy.set_editor_property('fire_loop_few_guns', waves['FireLoop_Pair'])
    heavy.set_editor_property('fire_loop_many_guns', waves['FireLoop_Quad'])
    heavy.set_editor_property('fire_tails', [waves[f'FireTail_{i}'] for i in (1, 2, 3)])
    heavy.set_editor_property('fire_volley_one_shots', [])
    heavy.set_editor_property('impact_loop_soft_few_guns', waves['ImpactLoop_Soft_Pair'])
    heavy.set_editor_property('impact_loop_soft_many_guns', waves['ImpactLoop_Soft_Quad'])
    heavy.set_editor_property('impact_loop_hard_few_guns', waves['ImpactLoop_Hard_Pair'])
    heavy.set_editor_property('impact_loop_hard_many_guns', waves['ImpactLoop_Hard_Quad'])
    heavy.set_editor_property('impact_tails', [waves[f'ImpactTail_{i}'] for i in (1, 2, 3)])
    heavy.set_editor_property('unit_hit_clusters', [waves[f'MetalCluster_{i}'] for i in range(1, 7)])
    heavy.set_editor_property('ground_impact_per_projectile', None)
    data.set_editor_property('heavy_machine_gun', heavy)
    save(data)

    check = unreal.load_asset(DATA)
    mg_fire_after = name_of(check.get_editor_property('machine_gun').get_editor_property('fire_loop_few_guns'))
    log('heavy_machine_gun after save:\n    ' + describe_set(check.get_editor_property('heavy_machine_gun')))
    log(f'heavy_machine_gun_from_calibre_mm={check.get_editor_property("heavy_machine_gun_from_calibre_mm")}')
    log(f'machine_gun fire loop unchanged: {mg_fire_before} -> {mg_fire_after} '
        f'({"OK" if mg_fire_before == mg_fire_after else "CHANGED"})')
    if not check.get_editor_property('heavy_machine_gun').get_editor_property('fire_loop_few_guns'):
        raise RuntimeError('heavy_machine_gun has no fire loop after save')
    log('RESULT OK')


try:
    run()
except Exception as error:  # noqa: BLE001
    log(f'RESULT ERROR {error!r}\n{traceback.format_exc()}')
    raise
finally:
    os.makedirs(os.path.dirname(REPORT), exist_ok=True)
    with open(REPORT, 'w') as handle:
        handle.write('\n'.join(LINES) + '\n')
