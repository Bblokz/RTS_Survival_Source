"""Forge launch sounds, step 4 (writes Content): BT-7-4 / KV-1 L-11 (+Siege) / SU-85 Soviet get their own launch cues.
Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
(keep BpGeneratorUltimate enabled: unreal.UECPScriptBridge splices the vehicle graphs).

The Forge variants inherit their turret (and its Make Weapon VFX) from the standard tanks, so the standard cues and
turrets stay untouched. Instead each variant gets a permanent behaviour, the way it already gets its HEAT/APCR rounds:
  BP_Beh_Permanent_ForgeLaunch_<Tank>  (UBehWeaponOverwriteVFX, Permanent, no icon/text like BP_Beh_Permanent_SetAPCRShells)
    WeaponNamesToApplyTo = the main gun only (coax MGs / the Siege's bazooka team keep their sounds)
    M_VfxOverrides.LaunchSound = S_FireWeapon_Forge_<Tank>
  vehicle EventGraph: a second AddBehaviour spliced after the existing (open) AddBehaviour, same BehaviourComp target.
Per tank also:
  near S_FireWeapon_Forge_<Tank>  <- copy of S_FireWeapon_Jagdpanther_Raubtier (Random of 4, cue volume 0.8)
  far  S_Far_Forge_<Tank>         <- copy of the ORIGINAL cue's far cue S_Far_<id>, volume = far_gain
  DA_FarLaunchAudio entry         <- copy of the original cue's entry (Medium, Cannon, calibre) + new far cue + shot level
Numbers: Saved/ForgeLaunchSound/import/import.json. Report: Saved/ForgeLaunchSound/build.json. Idempotent (rerun safe):
a vehicle whose .uasset is locked by an open editor is skipped and reported; rerun once it is free.
"""
import json

import unreal

IMPORT = 'D:/UE5Projects/RTS_Survival/Saved/ForgeLaunchSound/import/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/ForgeLaunchSound/build.json'
SOUNDS = '/Game/RTS_Survival/Sounds/WeaponSounds/'
TEMPLATE_NEAR = SOUNDS + 'HeavyCaliber/Jagdpanther_Raubtier/S_FireWeapon_Jagdpanther_Raubtier'
TEMPLATE_NEAR_PREFIX = 'S_JP_Raubtier_'
DATA_ASSET = SOUNDS + 'FarLayers/DA_FarLaunchAudio'
BEHAVIOUR_FOLDER = '/Game/RTS_Survival/Blueprints/Behaviours/Weapon/Permanent'
V = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/'
TANKS = {
    'BT': dict(original=SOUNDS + 'MediumCaliber/76MM_SmallBarrel/S_FireWeapon_Rus76_SmallBarrel',
               vehicles=[V + 'Rus_Light/BT-7/Rus_Vehicle_BT-7-4_Soviet']),
    'KV': dict(original=SOUNDS + 'MediumCaliber/76MM_L11_KV1/Cue_KV1_L11_76mm',
               vehicles=[V + 'Rus_Heavy/KV1/Rus_Vehicle_KV-1_L11_Soviet',
                         V + 'Rus_Heavy/KV1/Siege/Rus_Vehicle_KV1_L11_Soviet_Siege']),
    'SU': dict(original=SOUNDS + 'MediumCaliber/76mmZIS/S_FireWeapon_Su85',
               vehicles=[V + 'Rus_Medium/SU85/Rus_Vehicle_Su85_Soviet']),
}
ENTRY_FIELDS = ('far_sound', 'size_class', 'loudness_group', 'measured_shot_level_db', 'default_calibre_mm',
                'level_offset_db')
report = {'steps': [], 'errors': [], 'tanks': {}}
to_save = []


def log(message):
    report['steps'].append(message)
    unreal.log_warning('FV_BUILD ' + message)


def bridge(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    data = json.loads(raw, strict=False)
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(params)[:300], raw[:900]))
    return data


def import_waves(folder, names, source_dir):
    tasks = []
    for name in names:
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', source_dir + name + '.wav')
        task.set_editor_property('destination_path', folder)
        task.set_editor_property('destination_name', name)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('save', False)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    waves = [unreal.load_asset(folder + '/' + name) for name in names]
    if any(wave is None for wave in waves):
        raise RuntimeError('wave import failed in ' + folder)
    to_save.extend(folder + '/' + name for name in names)
    return waves


def wave_players(node, found):
    if node is None:
        return found
    if isinstance(node, unreal.SoundNodeWavePlayer):
        found.append(node)
    for child in node.get_editor_property('child_nodes'):
        wave_players(child, found)
    return found


def duplicate_cue_with_waves(source, target, waves, prefix):
    if unreal.EditorAssetLibrary.does_asset_exist(target):
        unreal.EditorAssetLibrary.delete_asset(target)
    cue = unreal.EditorAssetLibrary.duplicate_asset(source, target)
    if cue is None:
        raise RuntimeError('duplicate failed: ' + source)
    seen = set()
    for player in wave_players(cue.get_editor_property('first_node'), []):
        wave = player.get_editor_property('sound_wave')
        name = wave.get_name() if wave else ''
        if name.startswith(prefix) and name[len(prefix):].isdigit():
            index = int(name[len(prefix):]) - 1
            player.set_editor_property('sound_wave', waves[index])
            seen.add(index)
    if seen != set(range(len(waves))):
        raise RuntimeError('%s: swapped indices %s' % (source, sorted(seen)))
    to_save.append(target)
    return cue


def describe(cue):
    return dict(volume=round(cue.get_editor_property('volume_multiplier'), 3),
                sound_class=str(cue.get_editor_property('sound_class_object')).split("'")[1].split('.')[-1],
                waves=[p.get_editor_property('sound_wave').get_name()
                       for p in wave_players(cue.get_editor_property('first_node'), [])])


def add_data_asset_entry(asset, original_path, near_cue, far_cue, measured):
    layers = asset.get_editor_property('far_layers_by_launch_sound')
    key = next((k for k in layers.keys() if k and k.get_path_name().split('.')[0] == original_path), None)
    if key is None:
        raise RuntimeError('no DA entry for ' + original_path)
    source = layers[key]
    entry = unreal.FarLaunchSound()
    for field in ENTRY_FIELDS:
        entry.set_editor_property(field, source.get_editor_property(field))
    entry.set_editor_property('far_sound', far_cue)
    entry.set_editor_property('measured_shot_level_db', float(measured))
    layers[near_cue] = entry
    asset.set_editor_property('far_layers_by_launch_sound', layers)
    return {f: str(entry.get_editor_property(f)).split("'")[1].split('/')[-1] if "'" in str(entry.get_editor_property(f))
            else str(entry.get_editor_property(f)) for f in ENTRY_FIELDS}


def make_behaviour(stem, weapon_name, near_cue):
    name = 'BP_Beh_Permanent_ForgeLaunch_' + stem
    path = BEHAVIOUR_FOLDER + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property('parent_class', unreal.BehWeaponOverwriteVFX)
        bp = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, BEHAVIOUR_FOLDER, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(bp))
    cdo.set_editor_property('behaviour_life_time', unreal.BehaviourLifeTime.PERMANENT)
    cdo.set_editor_property('weapon_names_to_apply_to', [unreal.Name(weapon_name)])
    settings = unreal.BehWeaponVfxOverrideSettings()
    settings.set_editor_property('override_launch_sound', True)
    settings.set_editor_property('launch_sound', near_cue)
    for prop in ('m_vfx_overrides', 'vfx_overrides'):
        try:
            cdo.set_editor_property(prop, settings)
            break
        except Exception:  # noqa: BLE001
            continue
    else:
        raise RuntimeError('cannot set M_VfxOverrides on ' + name)
    check = cdo.get_editor_property(prop)
    if not check.get_editor_property('override_launch_sound') or check.get_editor_property('launch_sound') != near_cue:
        raise RuntimeError('behaviour override did not stick on ' + name)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    to_save.append(path)
    return bp, path + '.' + name + '_C', dict(path=path, weapon=weapon_name, property=prop,
                                              lifetime=str(cdo.get_editor_property('behaviour_life_time')))


def writable(asset_path):
    """An open editor that has the package loaded keeps the .uasset locked (save would fail with error 32)."""
    path = 'D:/UE5Projects/RTS_Survival/Content/' + asset_path[len('/Game/'):] + '.uasset'
    try:
        with open(path, 'r+b'):
            return True
    except OSError:
        return False


def add_behaviour_nodes(graph):
    return [n for n in graph.get('nodes', []) if n.get('title') == 'AddBehaviour' or 'AddBehaviour' == n.get('name')]


def pin(node, name):
    return next((p for p in node.get('pins', []) if p.get('name') == name), {})


def splice_vehicle(vehicle, class_path):
    graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=vehicle, graph_name='EventGraph', detail='full',
                   include_unconnected_pins=True)
    nodes = add_behaviour_nodes(graph)
    if any(class_path.split('.')[0] in json.dumps(n) for n in nodes):
        return 'already wired'
    open_nodes = [n for n in nodes if not pin(n, 'then').get('connected_to')]
    if len(open_nodes) != 1:
        raise RuntimeError('%s: expected 1 AddBehaviour with open exec out, found %d' % (vehicle, len(open_nodes)))
    anchor = open_nodes[0]
    anchor_id = anchor.get('id') or anchor.get('node_id')
    target = (pin(anchor, 'self').get('connected_to') or [None])[0]
    if not target:
        raise RuntimeError(vehicle + ': AddBehaviour target is not wired')
    snapshot = bridge('blueprint', 'get_graph_snapshot', blueprint_path=vehicle, graph_name='EventGraph', view='compact',
                      include_hashes=True)
    snap_node = next((n for n in snapshot.get('nodes', []) if anchor_id in (n.get('id'), n.get('node_id'), n.get('guid'))),
                     None)
    anchor_hash = next((v for k, v in (snap_node or {}).items() if 'hash' in k.lower()), None)
    if not anchor_hash:
        raise RuntimeError('%s: no content hash for the anchor; snapshot node: %s' % (vehicle, json.dumps(snap_node)[:600]))
    found = bridge('blueprint', 'discover_nodes', query='AddBehaviour', blueprint_path=vehicle)
    handles = [r.get('handle') for r in (found.get('results') or found.get('nodes') or []) if r.get('handle')]
    handle = next((h for h in handles if 'BehaviourComp' in h and 'AddBehaviour' in h), None) or \
        next((h for h in handles if h.endswith('AddBehaviour')), None)
    if not handle:
        raise RuntimeError('%s: no AddBehaviour handle in %s' % (vehicle, handles[:10]))
    op = {'op': 'insert_node', 'at': {'node_id': anchor_id, 'pin_name': 'then'}, 'handle': handle, 'inputs': {},
          'expected_hash': anchor_hash}
    result = bridge('blueprint', 'splice_graph', blueprint_path=vehicle, graph_name='EventGraph', patch=[op])
    if not result.get('applied', True):
        raise RuntimeError('%s: splice not applied: %s' % (vehicle, json.dumps(result)[:600]))
    graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=vehicle, graph_name='EventGraph', detail='full',
                   include_unconnected_pins=True)
    new = [n for n in add_behaviour_nodes(graph) if (n.get('id') or n.get('node_id')) != anchor_id
           and any(c.get('node_id') == anchor_id for c in (pin(n, 'execute').get('connected_to') or []))]
    if len(new) != 1:
        raise RuntimeError('%s: spliced node not found after the anchor' % vehicle)
    new_id = new[0].get('id') or new[0].get('node_id')
    if not pin(new[0], 'self').get('connected_to'):
        bridge('blueprint', 'connect_pins', blueprint_path=vehicle, graph_name='EventGraph',
               from_node=target['node_id'], from_pin=target['pin'], to_node=new_id, to_pin='self')
    bridge('blueprint', 'set_pin_default', blueprint_path=vehicle, graph_name='EventGraph', node_id=new_id,
           pin_name='BehaviourClass', value=class_path)
    compiled = bridge('blueprint', 'compile_blueprint', blueprint_path=vehicle)
    if compiled.get('error_count', 0):
        raise RuntimeError('%s compile errors: %s' % (vehicle, json.dumps(compiled)[:1200]))
    graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=vehicle, graph_name='EventGraph', detail='full',
                   include_unconnected_pins=True)
    check = next(n for n in add_behaviour_nodes(graph) if (n.get('id') or n.get('node_id')) == new_id)
    if class_path.split('.')[0] not in json.dumps(check) or not pin(check, 'self').get('connected_to'):
        raise RuntimeError('%s: new AddBehaviour not configured: %s' % (vehicle, json.dumps(check)[:800]))
    to_save.append(vehicle)
    return dict(anchor=anchor_id, new=new_id, handle=handle, warnings=compiled.get('warning_count'))


def already_built(asset, near_cue_path, stem):
    layers = asset.get_editor_property('far_layers_by_launch_sound')
    keyed = any(k and k.get_path_name().split('.')[0] == near_cue_path for k in layers.keys())
    behaviour = unreal.EditorAssetLibrary.does_asset_exist(BEHAVIOUR_FOLDER + '/BP_Beh_Permanent_ForgeLaunch_' + stem)
    return keyed and behaviour


def run():
    try:
        info = json.load(open(IMPORT + 'import.json'))
        asset = unreal.load_asset(DATA_ASSET)
        for key, spec in TANKS.items():
            tank = info[key]
            stem, rollout_id = tank['stem'], tank['rollout_id']
            near_folder = SOUNDS + 'MediumCaliber/Forge_' + stem
            far_folder = SOUNDS + 'FarLayers/Forge_' + stem
            if already_built(asset, near_folder + '/S_FireWeapon_Forge_' + stem, stem):
                # Rerun after a skipped (locked) vehicle: never delete/recreate cues the data asset already keys on;
                # only wire the vehicles that still miss the behaviour.
                class_path = '%s/BP_Beh_Permanent_ForgeLaunch_%s.BP_Beh_Permanent_ForgeLaunch_%s_C' % (
                    BEHAVIOUR_FOLDER, stem, stem)
                wired = {v.split('/')[-1]: (splice_vehicle(v, class_path) if writable(v) else 'LOCKED (skipped)')
                         for v in spec['vehicles']}
                report['tanks'][key] = dict(already_built=True, vehicles=wired)
                log('%s wiring only: %s' % (key, json.dumps(wired)))
                continue
            near_waves = import_waves(near_folder, tank['near']['waves'], IMPORT + key + '/')
            far_waves = import_waves(far_folder, tank['far']['waves'], IMPORT + key + '/')
            near_cue = duplicate_cue_with_waves(TEMPLATE_NEAR, near_folder + '/S_FireWeapon_Forge_' + stem, near_waves,
                                                TEMPLATE_NEAR_PREFIX)
            far_cue = duplicate_cue_with_waves(SOUNDS + 'FarLayers/%s/S_Far_%s' % (rollout_id, rollout_id),
                                               far_folder + '/S_Far_Forge_' + stem, far_waves,
                                               'SW_Far_%s_' % rollout_id)
            far_cue.set_editor_property('volume_multiplier', float(tank['far']['far_gain']))
            entry = add_data_asset_entry(asset, spec['original'], near_cue, far_cue,
                                         tank['near']['measured_shot_level_db'])
            _, class_path, behaviour = make_behaviour(stem, tank['weapon_name'], near_cue)
            wired = {v.split('/')[-1]: (splice_vehicle(v, class_path) if writable(v) else 'LOCKED (skipped)')
                     for v in spec['vehicles']}
            report['tanks'][key] = dict(near=describe(near_cue), far=describe(far_cue), da_entry=entry,
                                        behaviour=behaviour, vehicles=wired)
            log('%s done: %s' % (key, json.dumps(wired)))
        if any(not t.get('already_built') for t in report['tanks'].values()):
            to_save.append(DATA_ASSET)
        report['da_entries'] = len(asset.get_editor_property('far_layers_by_launch_sound'))
        for path in to_save:
            if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
                raise RuntimeError('save failed ' + path)
        log('saved %d assets' % len(to_save))
    except Exception as error:  # noqa: BLE001
        report['errors'].append(str(error))
        unreal.log_error('FV_BUILD FAIL ' + str(error))
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1, default=str)
    unreal.log_warning('FV_BUILD done errors=%d' % len(report['errors']))


run()
