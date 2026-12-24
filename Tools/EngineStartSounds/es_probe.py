"""Read-only: which move-start cue each tracked/wheeled vehicle class really plays, and how the old cues are set up.
Headless: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Output: Saved/EngineStartSounds/import/probe.json"""
import json
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/EngineStartSounds/import/probe.json'
E = '/Game/RTS_Survival/Sounds/EngineSounds/'
CUES = [E + 'Gas/S_LightGas', E + 'Gas/S_GasMedium3', E + 'Gas/S_MediumGas2', E + 'Gas/Soviet/S_MediumGas',
        E + 'Gas/S_HeavyGas', E + 'PantherSounds/S_PantherG_Gas']
result = {'cues': {}, 'vehicles': {}, 'referencers': {}, 'errors': []}
reg = unreal.AssetRegistryHelpers.get_asset_registry()
reg.search_all_assets(True)


def tree(node):
    if node is None:
        return None
    out = {'class': node.get_class().get_name()}
    for p in ('sound_wave', 'pitch_min', 'pitch_max', 'volume_min', 'volume_max', 'weights', 'looping'):
        try:
            v = node.get_editor_property(p)
            out[p] = v.get_name() if hasattr(v, 'get_name') else (list(v) if p == 'weights' else v)
        except Exception:  # noqa: BLE001
            pass
    out['children'] = [tree(c) for c in node.get_editor_property('child_nodes')]
    return out


for path in CUES:
    cue = unreal.load_asset(path)
    if cue is None:
        result['errors'].append('no cue ' + path)
        continue
    info = {'tree': tree(cue.get_editor_property('first_node'))}
    for p in ('volume_multiplier', 'pitch_multiplier', 'attenuation_settings', 'override_attenuation',
              'sound_class_object', 'concurrency_set', 'override_concurrency', 'priority', 'virtualization_mode'):
        try:
            info[p] = str(cue.get_editor_property(p))[:300]
        except Exception as e:  # noqa: BLE001
            info[p] = 'ERR ' + str(e)[:80]
    result['cues'][path] = info
    result['referencers'][path] = sorted(str(r) for r in reg.get_referencers(path, unreal.AssetRegistryDependencyOptions()) or [])

paths = set()
for refs in result['referencers'].values():
    paths.update(refs)
flt = unreal.ARFilter(class_names=['Blueprint'], package_paths=['/Game/RTS_Survival'], recursive_paths=True)
for data in reg.get_assets(flt):
    p = str(data.package_name)
    if any(k in p for k in ('GroundVehicles', 'Truck', 'Vehicle', 'Harvester', 'ArmoredCar')):
        paths.add(p)
for p in sorted(paths):
    try:
        cls = unreal.load_object(None, p + '.' + p.split('/')[-1] + '_C')
        cdo = unreal.get_default_object(cls) if cls else None
        if cdo is None or not isinstance(cdo, unreal.TrackedTankMaster):
            continue
        s = cdo.get_editor_property('m_engine_gas_sound')
        parent = unreal.SystemLibrary.get_class_display_name(cls)
        result['vehicles'][p] = {'cue': s.get_path_name().split('.')[0] if s else None}
    except Exception as e:  # noqa: BLE001
        result['errors'].append(p + ': ' + str(e)[:160])
json.dump(result, open(OUT, 'w'), indent=1, default=str)
unreal.log_warning('ES_PROBE done %d vehicles %d errors' % (len(result['vehicles']), len(result['errors'])))
