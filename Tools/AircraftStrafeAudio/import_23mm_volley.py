"""Imports the Il-2 VYa-23 volley set (build_23mm_volley.py) and fills ONLY DA_AircraftGunAudio.StrafeCannon (2026-12-01).

The other sets, attenuations and levels in the data asset stay as they are (they may have been tuned by hand since
import_aircraft_gun_sounds.py last ran). Also raises SC_AircraftGun_Fire to 16 voices: two Il-2s each keep ~3 volley
one-shots ringing (1.3 s every 0.4 s) on top of their MG loops.

Launch (headless, no window; needs an editor build with UAircraftGunAudioDataAsset::StrafeCannon and
FAircraftGunSoundSet::VolleyOneShotMinIntervalSeconds):
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nosplash -nullrhi
    -DisablePlugins=Fab,BpGeneratorUltimate
Results: VYA23_SND lines in the log.
"""
import hashlib
import os

import unreal

WAVES = 'D:/UE_Assets/Sounds/WeaponFire/AircraftGuns/23mm_Volley/'
FOLDER = '/Game/RTS_Survival/Sounds/WeaponSounds/AircraftGuns'
CONTENT = 'D:/UE5Projects/RTS_Survival/Content/'
SOUND_CLASS = '/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Weapons'
DATA = FOLDER + '/DA_AircraftGunAudio'
FIRE_CONCURRENCY = FOLDER + '/SC_AircraftGun_Fire'
HASH_TAG = 'AircraftGunSourceSha1'
FIRE_VOICES = 16
EAL = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def log(message):
    unreal.log_warning('VYA23_SND ' + message)


def save(asset):
    path = asset.get_path_name().split('.')[0]
    ok = bool(EAL.save_asset(path, only_if_is_dirty=False))
    if not (ok and os.path.isfile(CONTENT + path[len('/Game/'):] + '.uasset')):
        raise RuntimeError('save failed: ' + path)


def import_wave(name, sound_class):
    wav = WAVES + name + '.wav'
    digest = hashlib.sha1(open(wav, 'rb').read()).hexdigest()
    path = f'{FOLDER}/{name}'
    looping = 'Loop' in name
    if EAL.does_asset_exist(path):
        wave = unreal.load_asset(path)
        if EAL.get_metadata_tag(wave, HASH_TAG) == digest and bool(wave.get_editor_property('looping')) == looping:
            return wave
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
    wave.set_editor_property('sound_class_object', sound_class)
    wave.set_editor_property('looping', looping)
    EAL.set_metadata_tag(wave, HASH_TAG, digest)
    save(wave)
    return wave


def run():
    sound_class = unreal.load_asset(SOUND_CLASS)
    data = unreal.load_asset(DATA)
    if sound_class is None or data is None:
        raise RuntimeError('missing sound class or data asset')
    names = sorted(f[:-4] for f in os.listdir(WAVES) if f.endswith('.wav'))
    waves = {name: import_wave(name, sound_class) for name in names}
    log('waves: %s' % ', '.join(f'{n} ({w.get_editor_property("duration"):.2f}s, loop={w.get_editor_property("looping")})'
                                for n, w in waves.items()))

    strafe = unreal.AircraftGunSoundSet()
    strafe.set_editor_property('fire_volley_one_shots', [waves[f'S_Aircraft23mm_Volley_{i}'] for i in range(1, 7)])
    strafe.set_editor_property('fire_volume', 1.2)
    # A random burst fires a volley every ~0.1 s: one report pair per ~0.36 s keeps the BOM-BOM cadence of the preview
    # (the owner picked it by ear) instead of stacking a dozen 1.3 s one-shots per aircraft.
    strafe.set_editor_property('volley_one_shot_min_interval_seconds', 0.36)
    strafe.set_editor_property('impact_loop_soft_few_guns', waves['S_Aircraft23mm_ImpactLoop'])
    strafe.set_editor_property('impact_loop_soft_many_guns', waves['S_Aircraft23mm_ImpactLoop'])
    strafe.set_editor_property('impact_tails', [waves[f'S_Aircraft23mm_ImpactTail_{i}'] for i in (1, 2, 3)])
    # Unit hits: the heavy cannon set's clangs (same metal clusters the 30 mm uses).
    heavy = data.get_editor_property('heavy_cannon')
    strafe.set_editor_property('unit_hit_clusters', list(heavy.get_editor_property('unit_hit_clusters')))
    strafe.set_editor_property('impact_volume', 1.1)
    # A volley every 0.4 s (+-10 %): the MG-tuned 0.45 s cap would end a burst on a slow volley; the impact churn
    # still stops ~1 s after the last round (stop gap + one interval).
    strafe.set_editor_property('max_stop_gap_seconds', 0.6)
    data.set_editor_property('strafe_cannon', strafe)
    save(data)

    concurrency = unreal.load_asset(FIRE_CONCURRENCY)
    settings = concurrency.get_editor_property('concurrency')
    old_voices = settings.get_editor_property('max_count')
    if old_voices < FIRE_VOICES:
        settings.set_editor_property('max_count', FIRE_VOICES)
        concurrency.set_editor_property('concurrency', settings)
        save(concurrency)

    check = unreal.load_asset(DATA).get_editor_property('strafe_cannon')
    log('done: strafe_cannon volleys=%d impact_loop=%s tails=%d clusters=%d stop_gap_max=%.2f min_interval=%.2f; fire voices %d -> %d' % (
        len(check.get_editor_property('fire_volley_one_shots')),
        check.get_editor_property('impact_loop_soft_few_guns').get_name(),
        len(check.get_editor_property('impact_tails')), len(check.get_editor_property('unit_hit_clusters')),
        check.get_editor_property('max_stop_gap_seconds'),
        check.get_editor_property('volley_one_shot_min_interval_seconds'), old_voices,
        unreal.load_asset(FIRE_CONCURRENCY).get_editor_property('concurrency').get_editor_property('max_count')))


try:
    run()
except Exception as error:  # noqa: BLE001
    log(f'ERROR {error!r}')
    raise
