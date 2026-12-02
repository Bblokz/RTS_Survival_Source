"""Panther fire sound, build step (writes Content). Either inside the open editor (UECP execute_python with this
file's text as `code`; never `py <file>` from execute_python, which crashed the editor before; PIE stopped) or, with
no editor open, headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
(keep BpGeneratorUltimate enabled: unreal.UECPScriptBridge sets the turret pins and compiles).

Owner pick 2026-12-02: round-2 J "Nachhall" (original 75mm_Shot + crack + mid echo), one variation per original shot,
for the Panther's random picker. Steps (idempotent, the cue is rebuilt from its source every run):
  1. import Saved/PantherSound/import/S_PA_Nachhall_1-4.wav -> HeavyCaliber/Panther_Nachhall/
  2. S_FireWeapon_Panther_Nachhall = duplicate of S_FireWeapon_Jagdpanther_Raubtier (DistanceCrossFade: 0-3 m bed,
     Random of 4 x Modulator 0.95-1.05, 75mm_Far branch; cue volume 0.8), every S_JP_Raubtier_<n> player -> new wave n.
     The old S_FireWeapon_PantherG_75mm stays as it is (JagdPanzer IV/70 keeps using it).
  3. DA_FarLaunchAudio: new entry = copy of the S_FireWeapon_PantherG_75mm entry (Heavy, Cannon, 75 mm, far layer
     S_Far_PantherG_75mm) with MeasuredShotLevelDb from import.json.
  4. Ger_Turret_PantherD / _PantherG: every LaunchSound pin playing the old cue -> the new cue, compiled.
  5. save everything.
Report: Saved/PantherSound/build.json
"""
import json

import unreal

IMPORT = 'D:/UE5Projects/RTS_Survival/Saved/PantherSound/import/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/PantherSound/build.json'
SOUNDS = '/Game/RTS_Survival/Sounds/WeaponSounds/'
NEAR_FOLDER = SOUNDS + 'HeavyCaliber/Panther_Nachhall'
SRC_NEAR = SOUNDS + 'HeavyCaliber/Jagdpanther_Raubtier/S_FireWeapon_Jagdpanther_Raubtier'
NEAR_CUE = NEAR_FOLDER + '/S_FireWeapon_Panther_Nachhall'
OLD_LAUNCH = SOUNDS + 'HeavyCaliber/Ger_Panther_75/S_FireWeapon_PantherG_75mm.S_FireWeapon_PantherG_75mm'
DATA_ASSET = SOUNDS + 'FarLayers/DA_FarLaunchAudio'
SOURCE_PREFIX = 'S_JP_Raubtier_'
TURRETS = ['/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/PantherTurrets/PantherD/Ger_Turret_PantherD',
           '/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/PantherTurrets/PantherG/Ger_Turret_PantherG']
ENTRY_FIELDS = ('far_sound', 'size_class', 'loudness_group', 'measured_shot_level_db', 'default_calibre_mm',
                'level_offset_db')
report = {'steps': [], 'errors': []}


def log(message):
    report['steps'].append(message)
    unreal.log_warning('PA_BUILD ' + message)


def import_waves(names):
    tasks = []
    for name in names:
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', IMPORT + name + '.wav')
        task.set_editor_property('destination_path', NEAR_FOLDER)
        task.set_editor_property('destination_name', name)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('save', False)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    waves = [unreal.load_asset(NEAR_FOLDER + '/' + name) for name in names]
    if any(wave is None for wave in waves):
        raise RuntimeError('wave import failed')
    log('imported %s' % [round(w.get_editor_property('duration'), 2) for w in waves])
    return waves


def wave_players(node, found):
    if node is None:
        return found
    if isinstance(node, unreal.SoundNodeWavePlayer):
        found.append(node)
    for child in node.get_editor_property('child_nodes'):
        wave_players(child, found)
    return found


def build_cue(waves):
    if unreal.EditorAssetLibrary.does_asset_exist(NEAR_CUE):
        unreal.EditorAssetLibrary.delete_asset(NEAR_CUE)
    cue = unreal.EditorAssetLibrary.duplicate_asset(SRC_NEAR, NEAR_CUE)
    if cue is None:
        raise RuntimeError('duplicate failed')
    swapped, seen = 0, set()
    for player in wave_players(cue.get_editor_property('first_node'), []):
        wave = player.get_editor_property('sound_wave')
        name = wave.get_name() if wave else ''
        if not name.startswith(SOURCE_PREFIX) or not name[len(SOURCE_PREFIX):].isdigit():
            continue
        index = int(name[len(SOURCE_PREFIX):]) - 1
        player.set_editor_property('sound_wave', waves[index])
        swapped += 1
        seen.add(index)
    if seen != set(range(len(waves))):
        raise RuntimeError('only swapped indices %s' % sorted(seen))
    log('cue built, %d players swapped, volume %.3f' % (swapped, cue.get_editor_property('volume_multiplier')))
    return cue


def add_entry(cue, measured):
    asset = unreal.load_asset(DATA_ASSET)
    layers = asset.get_editor_property('far_layers_by_launch_sound')
    before = len(layers)
    source_key = next((key for key in layers.keys() if key and key.get_path_name() == OLD_LAUNCH), None)
    if source_key is None:
        raise RuntimeError('no DA entry for S_FireWeapon_PantherG_75mm')
    source = layers[source_key]
    entry = unreal.FarLaunchSound()
    for field in ENTRY_FIELDS:
        entry.set_editor_property(field, source.get_editor_property(field))
    entry.set_editor_property('measured_shot_level_db', float(measured))
    layers[cue] = entry
    asset.set_editor_property('far_layers_by_launch_sound', layers)
    report['da_new_entry'] = {f: str(entry.get_editor_property(f)) for f in ENTRY_FIELDS}
    report['da_entries'] = [before, len(layers)]
    log('DA entry set (%d -> %d entries)' % (before, len(layers)))


def bridge(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    data = json.loads(raw, strict=False)
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(params)[:300], raw[:800]))
    return data


def launch_pins(bp, graph_name):
    graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=bp, graph_name=graph_name, detail='full',
                   include_unconnected_pins=True)
    return [(node.get('id') or node.get('node_id'), str(pin.get('default_value') or pin.get('default')))
            for node in graph.get('nodes', []) for pin in node.get('pins', []) if pin.get('name') == 'LaunchSound']


def set_turret_pins():
    """Every LaunchSound pin that plays the old Panther cue -> the new cue; then compile (0 errors required)."""
    report['turrets'] = {}
    for bp in TURRETS:
        hits = [node for node, value in launch_pins(bp, 'EventGraph') if OLD_LAUNCH in value]
        if not hits:
            raise RuntimeError('%s: no LaunchSound pin with the old Panther cue: %s'
                               % (bp, launch_pins(bp, 'EventGraph')))
        for node in hits:
            bridge('blueprint', 'set_pin_default', blueprint_path=bp, graph_name='EventGraph', node_id=node,
                   pin_name='LaunchSound', value=NEAR_CUE + '.S_FireWeapon_Panther_Nachhall')
        compiled = bridge('blueprint', 'compile_blueprint', blueprint_path=bp)
        if compiled.get('error_count', 0):
            raise RuntimeError('%s compile errors: %s' % (bp, json.dumps(compiled)[:1500]))
        report['turrets'][bp.split('/')[-1]] = dict(pins_set=len(hits), after=launch_pins(bp, 'EventGraph'),
                                                    warnings=compiled.get('warning_count'))
        log('%s: %d LaunchSound pin(s) set, compiled' % (bp.split('/')[-1], len(hits)))


def run():
    try:
        subsystem = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
        if subsystem is not None and subsystem.is_in_play_in_editor():
            raise RuntimeError('PIE is running; stop it first')
        info = json.load(open(IMPORT + 'import.json'))
        cue = build_cue(import_waves(info['waves']))
        if abs(cue.get_editor_property('volume_multiplier') - info['cue_volume']) > 1e-3:
            raise RuntimeError('cue volume differs from the measured assumption')
        add_entry(cue, info['measured_shot_level_db'])
        set_turret_pins()
        paths = [NEAR_FOLDER + '/' + n for n in info['waves']] + [NEAR_CUE, DATA_ASSET] + TURRETS
        for path in paths:
            if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
                raise RuntimeError('save failed ' + path)
        log('saved %d assets' % len(paths))
    except Exception as error:  # noqa: BLE001
        report['errors'].append(str(error))
        unreal.log_error('PA_BUILD FAIL ' + str(error))
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1, default=str)
    print(json.dumps(report, indent=1, default=str))


run()
