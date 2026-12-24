"""Puts the owner's picks (2026-12-21/22) in the game. Writes Content. Heavy cues (S_HeavyGas, S_PantherG_Gas) untouched.
Headless: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
(keep BpGeneratorUltimate enabled: cue graphs are edited through unreal.UECPScriptBridge).

  GerLight  -> S_GasMedium3        rebuilt in place, its vehicles follow
  GerMedium -> S_MediumGas2        rebuilt in place
  SovMedium -> Soviet/S_MediumGas  rebuilt in place
  GerWheeled-> S_LightGas          rebuilt in place, now German only
  SovWheeled-> Soviet/S_MoveStart_SovWheeled  new cue; Soviet armoured cars, trucks, Ore Mountains ZIL convoy trucks
  SovLight  -> Soviet/S_MoveStart_SovLight    new cue; BT-7, MS-1, T-26, T-50, T-70
Waves are dual mono on purpose: 3D stereo is not normalised here, so a mono file plays ~6 dB below the stereo originals.
Cue tree: Modulator(pitch 0.98-1.02, volume 0.95-1.05) > Random > waves. Volumes keep the old cues' average level (the old
S_LightGas and S_MediumGas2 turned some of their waves down).
Idempotent. A .uasset held by another editor is skipped and listed under 'locked': rerun once it is free.
Report: Saved/EngineStartSounds/import/build.json"""
import json
import unreal

IMPORT = 'D:/UE5Projects/RTS_Survival/Saved/EngineStartSounds/import/'
E = '/Game/RTS_Survival/Sounds/EngineSounds/'
WAVES = E + 'Gas/MoveStart'
LIGHT = E + 'Gas/S_LightGas'
SOV_WHEELED = E + 'Gas/Soviet/S_MoveStart_SovWheeled'
SOV_LIGHT = E + 'Gas/Soviet/S_MoveStart_SovLight'
# new Soviet cues come first: they are copied from S_LightGas for its class / attenuation settings
CUES = [('SovWheeled', SOV_WHEELED, 0.43), ('SovLight', SOV_LIGHT, 0.43), ('GerWheeled', LIGHT, 0.43),
        ('GerLight', E + 'Gas/S_GasMedium3', 0.67), ('GerMedium', E + 'Gas/S_MediumGas2', 0.437),
        ('SovMedium', E + 'Gas/Soviet/S_MediumGas', 0.40)]
groups = json.load(open(IMPORT + 'groups.json'))
probe = json.load(open(IMPORT + 'probe.json'))
# inherits the cue from a German truck, so it needs its own value
HQ = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/RusHQ/Rus_HQ_Truck'
BPS = probe['referencers'][LIGHT] + ([] if HQ in probe['referencers'][LIGHT] else [HQ])
report = {'done': [], 'locked': [], 'errors': []}


def probe_writable(path):
    """Run before anything loads: this process keeps its own loaded packages open too."""
    try:
        with open('D:/UE5Projects/RTS_Survival/Content/' + path[6:] + '.uasset', 'r+b'):
            return True
    except FileNotFoundError:
        return True
    except OSError:
        return False


FREE = {p: probe_writable(p) for p in [c[1] for c in CUES] + BPS}


def writable(path):
    if not FREE[path]:
        report['locked'].append(path)
    return FREE[path]


def save(path):
    if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
        raise RuntimeError('save failed ' + path)
    report['done'].append(path)


def bridge(action, **params):
    raw = unreal.UECPScriptBridge.dispatch('audio', action, json.dumps(params))
    data = json.loads(raw, strict=False)
    if data.get('ok') is False or data.get('success') is False or data.get('error'):
        raise RuntimeError('%s %s -> %s' % (action, params, raw[:600]))
    return data.get('node_name') or data.get('name') or data.get('node')


def kids(node):
    return [c for c in node.get_editor_property('child_nodes') if c]


def cue_waves(cue):
    root = cue.get_editor_property('first_node')
    rnd = kids(root)[0] if root and kids(root) else None
    return [p.get_editor_property('sound_wave').get_name() for p in kids(rnd)
            if isinstance(p, unreal.SoundNodeWavePlayer)] if rnd else []


def rebuild(path, names, volume):
    cue = unreal.load_asset(path)
    if sorted(cue_waves(cue)) != sorted(names):
        mod = bridge('add_sound_node', sound_cue_path=path, node_type='Modulator', position_x=-300, position_y=600)
        rnd = bridge('add_sound_node', sound_cue_path=path, node_type='Random', position_x=-600, position_y=600)
        for i, name in enumerate(names):
            wave = bridge('add_sound_node', sound_cue_path=path, node_type='Wave', position_x=-900,
                          position_y=600 + i * 130, sound_wave_path=WAVES + '/' + name)
            bridge('connect_sound_nodes', sound_cue_path=path, child_node=wave, parent_node=rnd)
        bridge('connect_sound_nodes', sound_cue_path=path, child_node=rnd, parent_node=mod)
        bridge('set_sound_cue_output', sound_cue_path=path, node_name=mod)
    root = cue.get_editor_property('first_node')
    for k, v in dict(pitch_min=0.98, pitch_max=1.02, volume_min=0.95, volume_max=1.05).items():
        root.set_editor_property(k, v)
    rnd = kids(root)[0]
    rnd.set_editor_property('weights', [1.0] * len(names))
    rnd.set_editor_property('randomize_without_replacement', True)
    cue.set_editor_property('volume_multiplier', volume)
    if sorted(cue_waves(cue)) != sorted(names):
        raise RuntimeError('%s plays %s' % (path, cue_waves(cue)))
    save(path)


def main():
    names = [n for g in groups.values() for n in g]
    missing = [n for n in names if not unreal.EditorAssetLibrary.does_asset_exist(WAVES + '/' + n)]
    tasks = []
    for n in missing:
        t = unreal.AssetImportTask()
        for k, v in dict(filename=IMPORT + n + '.wav', destination_path=WAVES, destination_name=n, automated=True,
                         replace_existing=True, save=False).items():
            t.set_editor_property(k, v)
        tasks.append(t)
    if tasks:
        unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for n in missing:
        save(WAVES + '/' + n)
    for path in (SOV_WHEELED, SOV_LIGHT):
        if not unreal.EditorAssetLibrary.does_asset_exist(path):
            if unreal.EditorAssetLibrary.duplicate_asset(LIGHT, path) is None:
                raise RuntimeError('duplicate failed ' + path)
    for group, path, volume in CUES:
        try:
            cue = unreal.load_asset(path)
            if sorted(cue_waves(cue)) == sorted(groups[group]) and abs(cue.get_editor_property('volume_multiplier') - volume) < 1e-4:
                continue
            if writable(path):
                rebuild(path, groups[group], volume)
        except Exception as e:  # noqa: BLE001
            report['errors'].append('%s: %s' % (path, str(e)[:500]))
    for bp in BPS:   # only classes that set the cue themselves; children inherit
        target = (SOV_LIGHT if '/Rus_Light/' in bp else
                  SOV_WHEELED if any(k in bp for k in ('/Rus_ArmoredCar/', '/Rus_HQ_Truck', '/BP_Ore_')) else None)
        if target is None:
            continue
        try:
            cdo = unreal.get_default_object(unreal.load_object(None, bp + '.' + bp.split('/')[-1] + '_C'))
            cue = unreal.load_asset(target)
            if cdo.get_editor_property('m_engine_gas_sound') == cue:
                continue
            if writable(bp):
                cdo.set_editor_property('m_engine_gas_sound', cue)
                save(bp)
        except Exception as e:  # noqa: BLE001
            report['errors'].append('%s: %s' % (bp, str(e)[:500]))


try:
    main()
except Exception as e:  # noqa: BLE001
    report['errors'].append(str(e)[:800])
json.dump(report, open(IMPORT + 'build.json', 'w'), indent=1)
unreal.log_warning('ES_IMPORT saved %d locked %d errors %d' % tuple(len(report[k]) for k in ('done', 'locked', 'errors')))
