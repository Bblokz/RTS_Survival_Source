"""Brummbar sounds, build step (writes Content). Owner scope 2026-12-01: the Brummbar AND every weapon that shares its
sounds, so the SHARED cues are rebuilt in place (no Blueprint pin changes; all referencers pick it up):
  S_BrummbarFire   -> Random(3 x Modulator x BrummbarLaunch_Druckschlag_1-3), cue volume from launch.json
  S_BrummbarImpact -> Random(6 x Modulator x BrummbarImpact_Truemmer_1-6),    cue volume from impact.json
  S_Far_BrummbarFire / S_FarImp_BrummbarImpact -> same 4 players, new far waves, cue volume = far_gain (far.json)
  DA_FarLaunchAudio FarLayersByLaunchSound[S_BrummbarFire].MeasuredShotLevelDb = launch.json shot_level_db
Headless (no editor may hold these files):
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Idempotent: new nodes are added, the output is switched to them, old nodes are removed (or left orphaned).
Report: Saved/BrummbarSound/build.json"""
import json

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/'
IMPORT_DIR = ROOT + 'Saved/BrummbarSound/import/'
OUT = ROOT + 'Saved/BrummbarSound/build.json'
NEAR_DIR = '/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/Brummbar'
FAR_DIR = '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers'
DA = FAR_DIR + '/DA_FarLaunchAudio'
MOD_PITCH = (0.96, 1.04)
MOD_VOLUME = (0.97, 1.03)
report = {'steps': [], 'errors': []}


def log(message):
    report['steps'].append(message)
    unreal.log_warning('BB_BUILD ' + message)


def bridge(action, **params):
    raw = unreal.UECPScriptBridge.dispatch('audio', action, json.dumps(params))
    try:
        data = json.loads(raw, strict=False)
    except Exception:  # noqa: BLE001
        data = {'raw': raw}
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(params)[:300], raw[:800]))
    return data


def import_waves(names, folder):
    tasks = []
    for name in names:
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', IMPORT_DIR + name + '.wav')
        task.set_editor_property('destination_path', folder)
        task.set_editor_property('destination_name', name)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('save', False)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    paths = ['%s/%s' % (folder, name) for name in names]
    waves = [unreal.load_asset(path) for path in paths]
    if any(w is None for w in waves):
        raise RuntimeError('import failed: %s' % [p for p, w in zip(paths, waves) if w is None])
    log('imported %s: %s s' % (names, [round(w.get_editor_property('duration'), 2) for w in waves]))
    return paths, waves


def children(node):
    return [c for c in node.get_editor_property('child_nodes') if c]


def all_nodes(node, acc):
    acc.append(node)
    for child in children(node):
        all_nodes(child, acc)
    return acc


def node_name(response):
    return response.get('node_name') or response.get('name') or response.get('node')


def rebuild_near(cue_path, wave_paths, cue_volume):
    cue = unreal.load_asset(cue_path)
    old = [n.get_name() for n in all_nodes(cue.get_editor_property('first_node'), [])]
    random_name = node_name(bridge('add_sound_node', sound_cue_path=cue_path, node_type='Random', position_x=-300,
                                   position_y=0))
    for index, wave_path in enumerate(wave_paths):
        mod = node_name(bridge('add_sound_node', sound_cue_path=cue_path, node_type='Modulator', position_x=-600,
                               position_y=index * 160))
        wave = node_name(bridge('add_sound_node', sound_cue_path=cue_path, node_type='Wave', position_x=-900,
                                position_y=index * 160, sound_wave_path=wave_path))
        bridge('connect_sound_nodes', sound_cue_path=cue_path, child_node=wave, parent_node=mod)
        bridge('connect_sound_nodes', sound_cue_path=cue_path, child_node=mod, parent_node=random_name)
    bridge('set_sound_cue_output', sound_cue_path=cue_path, node_name=random_name)
    removed, kept = [], []
    for name in old:
        try:
            bridge('remove_sound_node', sound_cue_path=cue_path, node_name=name)
            removed.append(name)
        except Exception as error:  # noqa: BLE001
            kept.append('%s (%s)' % (name, str(error)[:120]))
    cue = unreal.load_asset(cue_path)
    root = cue.get_editor_property('first_node')
    if not isinstance(root, unreal.SoundNodeRandom) or root.get_name() != random_name:
        raise RuntimeError('%s output is %s, expected %s' % (cue_path, root.get_name(), random_name))
    mods = children(root)
    if len(mods) != len(wave_paths):
        raise RuntimeError('%s random has %d children' % (cue_path, len(mods)))
    for mod in mods:
        mod.set_editor_property('pitch_min', MOD_PITCH[0])
        mod.set_editor_property('pitch_max', MOD_PITCH[1])
        mod.set_editor_property('volume_min', MOD_VOLUME[0])
        mod.set_editor_property('volume_max', MOD_VOLUME[1])
    root.set_editor_property('weights', [1.0] * len(mods))
    root.set_editor_property('randomize_without_replacement', True)
    cue.set_editor_property('volume_multiplier', cue_volume)
    log('%s rebuilt: %d variants, volume %.3f, old nodes removed %s, kept %s' % (cue_path, len(mods), cue_volume,
                                                                              removed, kept))
    return cue


def swap_far(cue_path, waves, cue_volume):
    cue = unreal.load_asset(cue_path)
    players = [n for n in all_nodes(cue.get_editor_property('first_node'), [])
               if isinstance(n, unreal.SoundNodeWavePlayer)]
    if len(players) != len(waves):
        raise RuntimeError('%s has %d players for %d waves' % (cue_path, len(players), len(waves)))
    for player, wave in zip(players, waves):
        player.set_editor_property('sound_wave', wave)
    cue.set_editor_property('volume_multiplier', cue_volume)
    log('%s: waves swapped, volume %.3f' % (cue_path, cue_volume))
    return cue


def set_shot_level(near_cue, level_db):
    da = unreal.load_asset(DA)
    mapping = da.get_editor_property('far_layers_by_launch_sound')
    key = next(k for k in mapping.keys() if k.get_path_name() == near_cue.get_path_name())
    entry = mapping[key]
    old = entry.get_editor_property('measured_shot_level_db')
    entry.set_editor_property('measured_shot_level_db', level_db)
    mapping[key] = entry
    da.set_editor_property('far_layers_by_launch_sound', mapping)
    check = da.get_editor_property('far_layers_by_launch_sound')[key].get_editor_property('measured_shot_level_db')
    log('DA MeasuredShotLevelDb %s: %.2f -> %.2f' % (key.get_name(), old, check))


def tree(node):
    out = {'class': node.get_class().get_name(), 'name': node.get_name()}
    if isinstance(node, unreal.SoundNodeWavePlayer):
        wave = node.get_editor_property('sound_wave')
        out['wave'] = wave.get_name() if wave else None
    if isinstance(node, unreal.SoundNodeModulator):
        out['mod'] = [round(node.get_editor_property(k), 3) for k in ('pitch_min', 'pitch_max', 'volume_min',
                                                                       'volume_max')]
    kids = [tree(c) for c in children(node)]
    if kids:
        out['children'] = kids
    return out


def run():
    saves = []
    try:
        launch = json.load(open(IMPORT_DIR + 'launch.json'))
        impact = json.load(open(IMPORT_DIR + 'impact.json'))
        far = json.load(open(IMPORT_DIR + 'far.json'))
        launch_paths, _ = import_waves([w['asset'] for w in launch['waves']], NEAR_DIR)
        impact_paths, _ = import_waves([w['asset'] for w in impact['waves']], NEAR_DIR)
        far_launch_paths, far_launch = import_waves(far['launch']['waves'], FAR_DIR + '/BrummbarFire')
        far_impact_paths, far_impact = import_waves(far['impact']['waves'], FAR_DIR + '/Impacts/BrummbarImpact')
        saves += launch_paths + impact_paths + far_launch_paths + far_impact_paths
        cues = {
            'fire': rebuild_near(NEAR_DIR + '/S_BrummbarFire', launch_paths, float(launch['cue_volume'])),
            'impact': rebuild_near(NEAR_DIR + '/S_BrummbarImpact', impact_paths, float(impact['cue_volume'])),
            'far_fire': swap_far(FAR_DIR + '/BrummbarFire/S_Far_BrummbarFire', far_launch,
                                 float(far['launch']['far_gain'])),
            'far_impact': swap_far(FAR_DIR + '/Impacts/BrummbarImpact/S_FarImp_BrummbarImpact', far_impact,
                                   float(far['impact']['far_gain'])),
        }
        set_shot_level(cues['fire'], float(launch['shot_level_db']))
        for key, cue in cues.items():
            report[key] = {'volume': cue.get_editor_property('volume_multiplier'),
                           'tree': tree(cue.get_editor_property('first_node'))}
        saves += [c.get_path_name().split('.')[0] for c in cues.values()] + [DA]
        for path in saves:
            if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
                report['errors'].append('save failed ' + path)
        log('saved %d assets' % len(saves))
    except Exception as error:  # noqa: BLE001
        report['errors'].append(str(error))
        unreal.log_error('BB_BUILD FAIL ' + str(error))
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1, default=str)
    unreal.log_warning('BB_BUILD done errors=%d' % len(report['errors']))


run()
