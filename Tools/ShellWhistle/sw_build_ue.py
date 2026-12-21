"""Shell descent sounds (writes Content): import the picked grounded-whistle waves, build one Random cue per calibre and
point every howitzer's Make Arch Projectile Settings.DescentSound pin at its calibre's cue. Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
(BpGeneratorUltimate stays enabled: unreal.UECPScriptBridge builds the cues, sets the pins and compiles). Idempotent.
Waves come from sw_export.py (Saved/ShellWhistle/import). The old cue Artillery_Descent and its waves are untouched.
Report: Saved/ShellWhistle/build_ue.json.
"""
import json

import unreal

IMPORT = 'D:/UE5Projects/RTS_Survival/Saved/ShellWhistle/import/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/ShellWhistle/build_ue.json'
DESCENT = '/Game/RTS_Survival/Sounds/WeaponSounds/Artillery/Descent/'
OLD_CUE = DESCENT + 'Artillery_Descent.Artillery_Descent'
CUE_VOLUME = 0.75  # same as the old cue; waves are level matched to the old waves (light -3 dB, heavy +1.5 dB baked in)
GER = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/Turrets/'
B4 = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/B4_203MM/Pit/'
ML20 = '/Game/RTS_Survival/Blueprints/Squads/TeamWeapons/Soviet/ML20_152MM/Pit/'
TARGETS = {
    'Light': [GER + 'RTS_BP_EmbTurret_GerPit_LeFH18',
              '/Game/RTS_Survival/Blueprints/Turrets/EmbeddedTurrets/LeFH_105mm/RTS_BP_EmbTurret_LeFH_105mm'],
    'Medium': [GER + 'RTS_BP_EmbTurret_GerPit_SFH18', ML20 + 'RTS_BP_EmbTurret_ML20Pit',
               ML20 + 'RTS_BP_EmbTurret_ML20Pit_Concrete'],
    'Heavy': [B4 + 'RTS_BP_EmbTurret_B4Pit', B4 + 'RTS_BP_EmbTurret_B4Pit_Concrete'],
}
report = {'steps': [], 'errors': []}


def log(message):
    report['steps'].append(message)
    unreal.log_warning('SW_BUILD ' + message)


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
    log('imported %s: %s s' % (names, [round(w.get_editor_property('duration'), 3) for w in waves]))
    return waves


def build_cue(cal, folder, names):
    path = folder + '/Cue_ShellDescent_' + cal
    waves = [folder + '/' + n for n in names]
    spec = dict(asset_path=path, waves=waves,
                nodes=[{'id': 'random', 'type': 'Random', 'props': {'bRandomizeWithoutReplacement': True}}],
                connections=[{'from': 'wave_%d' % i, 'to': 'random'} for i in range(len(waves))], output='random')
    res = bridge('audio', 'build_sound_cue_from_spec', **spec)
    cue = unreal.load_asset(path)
    if cue is None:
        raise RuntimeError('cue not created: %s (%s)' % (path, res))
    cue.set_editor_property('volume_multiplier', CUE_VOLUME)
    first = cue.get_editor_property('first_node')
    kids = [c.get_editor_property('sound_wave').get_name() for c in first.get_editor_property('child_nodes')]
    if sorted(kids) != sorted(names):
        raise RuntimeError('%s children %s != %s' % (path, kids, names))
    report.setdefault('cues', {})[cal] = dict(path=path, children=kids, duration=cue.get_editor_property('duration'),
                                              node=first.get_class().get_name())
    log('%s: Random of %d, %.3f s' % (path.split('/')[-1], len(kids), cue.get_editor_property('duration')))
    return path, path + '.' + path.split('/')[-1]


def descent_pins(bp):
    graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=bp, graph_name='EventGraph', detail='full',
                   include_unconnected_pins=True)
    return [(node.get('id') or node.get('node_id'), str(pin.get('default_value') or pin.get('default') or ''))
            for node in graph.get('nodes', []) for pin in node.get('pins', []) if pin.get('name') == 'DescentSound']


def set_descent_pin(bp, cue_ref):
    pins = descent_pins(bp)
    hits = [node for node, value in pins if 'Artillery_Descent' in value or 'Cue_ShellDescent_' in value]
    if len(hits) != 1:
        raise RuntimeError('%s: expected one DescentSound pin on the old/new cue, found %s' % (bp, pins))
    bridge('blueprint', 'set_pin_default', blueprint_path=bp, graph_name='EventGraph', node_id=hits[0],
           pin_name='DescentSound', value=cue_ref)
    compiled = bridge('blueprint', 'compile_blueprint', blueprint_path=bp)
    if compiled.get('error_count', 0):
        raise RuntimeError('%s compile errors: %s' % (bp, json.dumps(compiled)[:1500]))
    after = descent_pins(bp)
    report.setdefault('pins', {})[bp] = dict(before=pins, after=after, warnings=compiled.get('warning_count'))
    if not any(cue_ref in value for _, value in after):
        raise RuntimeError('%s: pin did not take: %s' % (bp, after))
    log('%s: DescentSound -> %s, compiled' % (bp.split('/')[-1], cue_ref.split('.')[-1]))


def run():
    try:
        info = json.load(open(IMPORT + 'import.json'))
        paths = []
        for cal, bps in TARGETS.items():
            folder = DESCENT + cal
            names = [w['name'] for w in info[cal]['waves']]
            import_waves(names, folder)
            cue_path, cue_ref = build_cue(cal, folder, names)
            paths += [folder + '/' + n for n in names] + [cue_path]
            for bp in bps:
                set_descent_pin(bp, cue_ref)
                paths.append(bp)
        for path in paths:
            if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
                raise RuntimeError('save failed ' + path)
        log('saved %d assets' % len(paths))
    except Exception as error:  # noqa: BLE001
        report['errors'].append(str(error))
        unreal.log_error('SW_BUILD ' + str(error))
    json.dump(report, open(OUT, 'w'), indent=1, default=str)


run()
