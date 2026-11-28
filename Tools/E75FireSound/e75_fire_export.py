"""E75 main cannon fire sound, step 1: export source waves to WAV and dump the current fire cue.

Headless, read-only (writes nothing into Content):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/E75FireSound/e75_fire_export.py
      -unattended -nosplash -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate
Output: Saved/E75FireSfx/src/<AssetName>.wav and Saved/E75FireSfx/reference_dump.json.
Next step: e75_fire_lab.py (offline numpy remix -> 6 candidate samples).
"""
import json
import os

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/'
SRC = OUT + 'src/'
W = '/Game/WARFARE_SOUNDS/'
R = '/Game/RTS_Survival/'
SOURCES = [
    (R + 'Sounds/WeaponSounds/HeavyCaliber', []),
    (R + 'Sounds/Explosions/Explosion_02_Low', []),
    (R + 'Sounds/Explosions', ['Explosion_Heavy', 'Explosion_02_Low', 'Explosion_04', 'Explosion_05', 'Explosion_07',
                               'Explosion_Grap', 'Explosion_Reverb']),
    (R + 'Sounds/Explosions/ViolentExplosion', []),
    (R + 'Sounds/Explosions/General_Large', []),
    (R + 'Sounds/Explosions/TankExplosion', []),
    (R + 'Sounds/Explosions/Bombs', []),
    (W + 'Explosion_Fire_Gas/Wavs', ['explosion_deep_low', 'explosion_far_distant', 'explosion_large']),
    (W + 'Weapons/Guns/Wavs', ['machinegun_auto_heavy_shot_00_first', 'sniper_shot', 'shotgun_shot']),
    (W + 'Miscellaneous_Sounds/Metal/Wavs', ['heavy', 'impact', 'hit', 'clang', 'slam']),
    (R + 'Sounds/DropCasing', []),
]
REFERENCE_CUES = [
    R + 'Sounds/WeaponSounds/HeavyCaliber/SuperHeavy_KWK43/S_FireWeapon_KWK43',
    R + 'Sounds/WeaponSounds/HeavyCaliber/Kwk44_128MM/S_FireWeapon_Kwk128MM',
    R + 'Sounds/WeaponSounds/HeavyCaliber/SuperHeavyDefault/S_FireWeapon_SuperHeavy_Default',
]
SETTINGS = [R + 'Sounds/Settings/HeavyCaliber/Att_HeavyCaliber_Launch', R + 'Sounds/Settings/HeavyCaliber/SC_HeavyCaliber_Launch']


def log(message):
    unreal.log_warning('E75_SND_EXPORT ' + message)


def name_of(obj):
    return obj.get_path_name().split('.')[0] if obj else None


def prop(obj, name):
    try:
        value = obj.get_editor_property(name)
    except Exception:  # noqa: BLE001
        return None
    if isinstance(value, (int, float, bool, str)) or value is None:
        return value
    if isinstance(value, unreal.Object):
        return name_of(value)
    try:
        return value.export_text()
    except Exception:  # noqa: BLE001
        return str(value)


def node_tree(node, waves):
    if node is None:
        return None
    out = {'class': node.get_class().get_name()}
    for key in ('pitch_min', 'pitch_max', 'volume_min', 'volume_max', 'weights', 'randomize_without_replacement',
                'looping', 'input_volume', 'delay_min', 'delay_max'):
        value = prop(node, key)
        if value is not None:
            out[key] = list(value) if isinstance(value, unreal.Array) else value
    if isinstance(node, unreal.SoundNodeWavePlayer):
        wave = node.get_editor_property('sound_wave')
        out['wave'] = name_of(wave)
        if wave is not None:
            waves.append(wave)
    children = [node_tree(child, waves) for child in node.get_editor_property('child_nodes')]
    if children:
        out['children'] = children
    return out


def wave_info(wave):
    return dict(path=name_of(wave), duration=round(wave.get_editor_property('duration'), 3),
                channels=wave.get_editor_property('num_channels'), volume=prop(wave, 'volume'),
                sound_class=prop(wave, 'sound_class_object'), attenuation=prop(wave, 'attenuation_settings'))


def export_wave(wave):
    target = SRC + wave.get_name() + '.wav'
    if os.path.isfile(target) and os.path.getsize(target) > 1000:
        return True
    task = unreal.AssetExportTask()
    task.set_editor_property('object', wave)
    task.set_editor_property('filename', target)
    task.set_editor_property('automated', True)
    task.set_editor_property('prompt', False)
    task.set_editor_property('replace_identical', True)
    task.set_editor_property('exporter', unreal.SoundExporterWAV())
    return bool(unreal.Exporter.run_asset_export_task(task))


def run():
    os.makedirs(SRC, exist_ok=True)
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    dump = {'waves': {}, 'cues': {}, 'settings': {}, 'failed': []}
    cue_waves = []
    for path in REFERENCE_CUES:
        asset = unreal.load_asset(path)
        if asset is None:
            dump['cues'][path] = None
            continue
        entry = dict(cls=asset.get_class().get_name(), volume_multiplier=prop(asset, 'volume_multiplier'),
                     pitch_multiplier=prop(asset, 'pitch_multiplier'), sound_class=prop(asset, 'sound_class_object'),
                     attenuation=prop(asset, 'attenuation_settings'), concurrency=prop(asset, 'concurrency_set'))
        if isinstance(asset, unreal.SoundCue):
            entry['tree'] = node_tree(asset.get_editor_property('first_node'), cue_waves)
        elif isinstance(asset, unreal.SoundWave):
            cue_waves.append(asset)
        dump['cues'][path] = entry
    for path in SETTINGS:
        asset = unreal.load_asset(path)
        if asset is None:
            continue
        key = 'attenuation' if isinstance(asset, unreal.SoundAttenuation) else 'concurrency'
        dump['settings'][path] = prop(asset, key)
    waves = {wave.get_path_name(): wave for wave in cue_waves}
    for folder, filters in SOURCES:
        for data in registry.get_assets_by_path(folder, recursive=True):
            if str(data.asset_class_path.asset_name) != 'SoundWave':
                continue
            name = str(data.asset_name)
            if filters and not any(f.lower() in name.lower() for f in filters):
                continue
            wave = data.get_asset()
            if wave is not None:
                waves[wave.get_path_name()] = wave
    for wave in waves.values():
        ok = export_wave(wave)
        info = wave_info(wave)
        info['exported'] = ok
        dump['waves'][wave.get_name()] = info
        if not ok:
            dump['failed'].append(info['path'])
    with open(OUT + 'reference_dump.json', 'w') as handle:
        json.dump(dump, handle, indent=1, default=str)
    log(f'done: {len(waves)} waves, {len(dump["failed"])} failed, dump {OUT}reference_dump.json')


run()
