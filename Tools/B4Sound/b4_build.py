"""B-4 fire sound, step 4 (writes Content): import the Stalinskaya waves, build the near + far cues, add the
DA_FarLaunchAudio entry and point the B-4 team weapon and both B-4 gun pit turrets at the new near cue. Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
(keep BpGeneratorUltimate enabled: unreal.UECPScriptBridge sets the BP pins and compiles). Idempotent.

Cues are duplicates of the Bollwerk Gewitter cues (sources untouched), so node layout, modulators, sound class and
settings carry over; every player of <prefix><n> gets the new wave <n>:
  near S_FireWeapon_B4_Stalinskaya <- S_FireWeapon_Bollwerk_Gewitter (Random of 4, node 1.0-1.05, cue vol 0.8)
  far  S_Far_B4_Stalinskaya        <- S_Far_Bollwerk_Gewitter (Random of 4 far waves, volume = far_gain)
DA entry = copy of the S_BrummbarFire entry (SuperHeavy size class, Cannon loudness group, offset) with the new far
cue, the new MeasuredShotLevelDb and DefaultCalibreMm 203. Numbers: Saved/B4Sound/import/import.json.
Report: Saved/B4Sound/build.json. The old cues (S_BrummbarFire, Cue_Morser_Mortar) are untouched.
"""
import json

import unreal

IMPORT = 'D:/UE5Projects/RTS_Survival/Saved/B4Sound/import/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/B4Sound/build.json'
SOUNDS = '/Game/RTS_Survival/Sounds/WeaponSounds/'
NEAR_FOLDER = SOUNDS + 'HeavyCaliber/B4_Stalinskaya'
FAR_FOLDER = SOUNDS + 'FarLayers/B4_Stalinskaya'
SRC_NEAR = SOUNDS + 'HeavyCaliber/Bollwerk_Gewitter/S_FireWeapon_Bollwerk_Gewitter'
SRC_FAR = SOUNDS + 'FarLayers/Bollwerk_Gewitter/S_Far_Bollwerk_Gewitter'
NEAR_CUE = NEAR_FOLDER + '/S_FireWeapon_B4_Stalinskaya'
FAR_CUE = FAR_FOLDER + '/S_Far_B4_Stalinskaya'
NEAR_CUE_REF = NEAR_CUE + '.S_FireWeapon_B4_Stalinskaya'
DATA_ASSET = SOUNDS + 'FarLayers/DA_FarLaunchAudio'
DA_SOURCE = SOUNDS + 'HeavyCaliber/Brummbar/S_BrummbarFire.S_BrummbarFire'
B4 = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/'
MORSER = SOUNDS + 'Artillery/Mortars/Morser/Cue_Morser_Mortar.Cue_Morser_Mortar'
# (blueprint, launch sound its Make Weapon VFX node has today)
TARGETS = [(B4 + 'BP_TW_B4', DA_SOURCE),
           (B4 + 'Pit/RTS_BP_EmbTurret_B4Pit', MORSER),
           (B4 + 'Pit/RTS_BP_EmbTurret_B4Pit_Concrete', MORSER)]
CALIBRE_MM = 203.0
ENTRY_FIELDS = ('far_sound', 'size_class', 'loudness_group', 'measured_shot_level_db', 'default_calibre_mm',
                'level_offset_db')
report = {'steps': [], 'errors': []}


def log(message):
    report['steps'].append(message)
    unreal.log_warning('B4_BUILD ' + message)


def bridge(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    data = json.loads(raw, strict=False)
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(params)[:300], raw[:800]))
    return data


def import_waves(names, folder):
    tasks = []
    for name in names:
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', IMPORT + name + '.wav')
        task.set_editor_property('destination_path', folder)
        task.set_editor_property('destination_name', name)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('save', False)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    waves = [unreal.load_asset(folder + '/' + name) for name in names]
    if any(wave is None for wave in waves):
        raise RuntimeError('wave import failed in %s' % folder)
    log('imported %s: %s s' % (names, [round(w.get_editor_property('duration'), 2) for w in waves]))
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
    """Duplicate `source`, swap every wave player whose wave is <prefix><n> to waves[n-1]; other players stay."""
    if unreal.EditorAssetLibrary.does_asset_exist(target):
        unreal.EditorAssetLibrary.delete_asset(target)
    cue = unreal.EditorAssetLibrary.duplicate_asset(source, target)
    if cue is None:
        raise RuntimeError('duplicate failed: ' + source)
    swapped, seen = 0, set()
    for player in wave_players(cue.get_editor_property('first_node'), []):
        wave = player.get_editor_property('sound_wave')
        name = wave.get_name() if wave else ''
        if not name.startswith(prefix) or not name[len(prefix):].isdigit():
            continue
        index = int(name[len(prefix):]) - 1
        if not 0 <= index < len(waves):
            raise RuntimeError('%s: %s has no new wave' % (source, name))
        player.set_editor_property('sound_wave', waves[index])
        swapped += 1
        seen.add(index)
    if seen != set(range(len(waves))):
        raise RuntimeError('%s: only swapped indices %s' % (source, sorted(seen)))
    log('%s: swapped %d wave players' % (target.split('/')[-1], swapped))
    return cue


def tree(node):
    if node is None:
        return None
    out = {'class': node.get_class().get_name().replace('SoundNode', '')}
    if isinstance(node, unreal.SoundNodeWavePlayer):
        wave = node.get_editor_property('sound_wave')
        out['wave'] = wave.get_name() if wave else None
    if isinstance(node, unreal.SoundNodeModulator):
        out['mod'] = [round(node.get_editor_property(k), 3) for k in ('pitch_min', 'pitch_max', 'volume_min',
                                                                       'volume_max')]
    kids = [tree(child) for child in node.get_editor_property('child_nodes')]
    if kids:
        out['children'] = kids
    return out


def add_data_asset_entry(near_cue, far_cue, measured):
    asset = unreal.load_asset(DATA_ASSET)
    layers = asset.get_editor_property('far_layers_by_launch_sound')
    report['da_entries_before'] = len(layers)
    source_key = next((key for key in layers.keys() if key and key.get_path_name() == DA_SOURCE), None)
    if source_key is None:
        raise RuntimeError('no DA entry for S_BrummbarFire')
    source = layers[source_key]
    entry = unreal.FarLaunchSound()
    for field in ENTRY_FIELDS:
        entry.set_editor_property(field, source.get_editor_property(field))
    entry.set_editor_property('far_sound', far_cue)
    entry.set_editor_property('measured_shot_level_db', float(measured))
    entry.set_editor_property('default_calibre_mm', CALIBRE_MM)
    layers[near_cue] = entry
    asset.set_editor_property('far_layers_by_launch_sound', layers)
    report['da_source_entry'] = {f: str(source.get_editor_property(f)) for f in ENTRY_FIELDS}
    report['da_new_entry'] = {f: str(entry.get_editor_property(f)) for f in ENTRY_FIELDS}
    report['da_entries'] = len(layers)
    log('DA entry added (%d -> %d entries)' % (report['da_entries_before'], len(layers)))
    return asset


def launch_pins(bp):
    graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=bp, graph_name='EventGraph', detail='full',
                   include_unconnected_pins=True)
    return [(node.get('id') or node.get('node_id'), str(pin.get('default_value') or pin.get('default') or ''))
            for node in graph.get('nodes', []) for pin in node.get('pins', []) if pin.get('name') == 'LaunchSound']


def set_launch_pin(bp, old):
    pins = launch_pins(bp)
    hits = [node for node, value in pins if old in value or NEAR_CUE_REF in value]
    if len(hits) != 1:
        raise RuntimeError('%s: expected one Make Weapon VFX LaunchSound = %s, found %s' % (bp, old, pins))
    bridge('blueprint', 'set_pin_default', blueprint_path=bp, graph_name='EventGraph', node_id=hits[0],
           pin_name='LaunchSound', value=NEAR_CUE_REF)
    compiled = bridge('blueprint', 'compile_blueprint', blueprint_path=bp)
    if compiled.get('error_count', 0):
        raise RuntimeError('%s compile errors: %s' % (bp, json.dumps(compiled)[:1500]))
    after = launch_pins(bp)
    report.setdefault('pins', {})[bp] = dict(before=pins, after=after, warnings=compiled.get('warning_count'))
    if not any(NEAR_CUE_REF in value for _, value in after):
        raise RuntimeError('%s: pin did not take: %s' % (bp, after))
    log('%s: LaunchSound -> new cue, compiled' % bp.split('/')[-1])


def describe(cue):
    return dict(volume=cue.get_editor_property('volume_multiplier'),
                sound_class=str(cue.get_editor_property('sound_class_object')),
                tree=tree(cue.get_editor_property('first_node')))


def run():
    try:
        info = json.load(open(IMPORT + 'import.json'))
        near_waves = import_waves(info['near']['waves'], NEAR_FOLDER)
        far_waves = import_waves(info['far']['waves'], FAR_FOLDER)
        near_cue = duplicate_cue_with_waves(SRC_NEAR, NEAR_CUE, near_waves, 'S_BW_Gewitter_')
        if abs(near_cue.get_editor_property('volume_multiplier') - info['near']['cue_volume']) > 1e-3:
            raise RuntimeError('near cue volume differs from the measured assumption')
        far_cue = duplicate_cue_with_waves(SRC_FAR, FAR_CUE, far_waves, 'SW_Far_BW_Gewitter_')
        far_cue.set_editor_property('volume_multiplier', float(info['far']['far_gain']))
        report['near_cue'], report['far_cue'] = describe(near_cue), describe(far_cue)
        add_data_asset_entry(near_cue, far_cue, info['near']['measured_shot_level_db'])
        for bp, old in TARGETS:
            set_launch_pin(bp, old)
        paths = [NEAR_FOLDER + '/' + n for n in info['near']['waves']] + \
                [FAR_FOLDER + '/' + n for n in info['far']['waves']] + [NEAR_CUE, FAR_CUE, DATA_ASSET] + \
                [bp for bp, _ in TARGETS]
        for path in paths:
            if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
                raise RuntimeError('save failed ' + path)
        log('saved %d assets' % len(paths))
    except Exception as error:  # noqa: BLE001
        report['errors'].append(str(error))
        unreal.log_error('B4_BUILD FAIL ' + str(error))
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1, default=str)
    unreal.log_warning('B4_BUILD done errors=%d' % len(report['errors']))


run()
