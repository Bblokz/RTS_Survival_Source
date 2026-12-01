"""BS-3 impacts, step 2 (writes Content): import the picked waves, build the 3 BS-3 cues, add their far layers (the
88 mm cues' far layers) and point both BS-3 blueprints at them. Headless, editor closed:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
Reads Saved/ImpactLayers/bs3/plan.json (bs3_bake.py). Blueprints: every pin checked against the expected old cue, set,
read back and compiled; BPs are saved only when all of that passed. Result: Saved/ImpactLayers/bs3/build.json
"""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/ImpactLayers/bs3/'
P = json.load(open(OUT + 'plan.json'))
R = {'errors': [], 'steps': []}


def log(m):
    R['steps'].append(m)
    unreal.log_warning('BS3_BUILD ' + m)


def bridge(action, **p):
    d = json.loads(unreal.UECPScriptBridge.dispatch('blueprint', action, json.dumps(p)), strict=False)
    if isinstance(d, dict) and (d.get('ok') is False or d.get('error')):
        raise RuntimeError('%s -> %s' % (action, json.dumps(d)[:400]))
    return d


def save(asset, what):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError('save failed: ' + what)


def import_waves():
    tasks = []
    for name, w in P['waves'].items():
        t = unreal.AssetImportTask()
        t.set_editor_property('filename', w['file'])
        t.set_editor_property('destination_path', w['asset'].rsplit('/', 1)[0])
        t.set_editor_property('destination_name', name)
        t.set_editor_property('automated', True)
        t.set_editor_property('replace_existing', True)
        t.set_editor_property('save', False)
        tasks.append(t)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for name, w in P['waves'].items():
        a = unreal.load_asset(w['asset'])
        if not isinstance(a, unreal.SoundWave) or a.get_editor_property('num_channels') != 2:
            raise RuntimeError('wave import ' + name)
        a.set_editor_property('volume', float(w['volume']))
        a.set_editor_property('compression_quality', 80)
        save(a, name)
    log('waves %d' % len(P['waves']))


def build_cues():
    for sid, c in P['cues'].items():
        if unreal.EditorAssetLibrary.does_asset_exist(c['asset']):
            unreal.EditorAssetLibrary.delete_asset(c['asset'])
        cue = unreal.EditorAssetLibrary.duplicate_asset(c['source'], c['asset'])
        rnd = list(cue.get_editor_property('first_node').get_editor_property('child_nodes'))[0]
        players = list(rnd.get_editor_property('child_nodes'))
        if not isinstance(rnd, unreal.SoundNodeRandom) or len(players) != len(c['waves']):
            raise RuntimeError('cue layout ' + c['name'])
        for p, w in zip(players, c['waves']):
            p.set_editor_property('sound_wave_asset_ptr', unreal.load_asset(w))
        got = sorted(p.get_editor_property('sound_wave_asset_ptr').get_path_name().split('.')[0] for p in players)
        if got != sorted(c['waves']):
            raise RuntimeError('cue waves %s %s' % (c['name'], got))
        rnd.set_editor_property('weights', [1.0] * len(players))
        rnd.set_editor_property('randomize_without_replacement', True)
        cue.set_editor_property('volume_multiplier', c['volume'])
        save(cue, c['name'])
    log('cues %d' % len(P['cues']))


def far_layers():
    da = unreal.load_asset('/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/DA_FarLaunchAudio')
    m = da.get_editor_property('far_layers_by_impact_sound')
    before = len(m)
    by_path = {k.get_path_name().split('.')[0]: k for k in m.keys()}
    for sid, c in P['cues'].items():
        src = by_path.get(c['far_source'])
        if src is None:
            raise RuntimeError('88 mm cue has no far layer: ' + c['far_source'])
        base = m[src]
        e = unreal.FarLaunchSound()
        e.set_editor_property('far_sound', base.get_editor_property('far_sound'))
        e.set_editor_property('size_class', base.get_editor_property('size_class'))
        m[unreal.load_asset(c['asset'])] = e
        R.setdefault('far', {})[c['name']] = str(base.get_editor_property('size_class'))
    da.set_editor_property('far_layers_by_impact_sound', m)
    save(da, 'DA_FarLaunchAudio')
    log('far layers %d -> %d' % (before, len(da.get_editor_property('far_layers_by_impact_sound'))))


def pin_defaults(bp, graph):
    g = bridge('get_blueprint_graph', blueprint_path=bp, graph_name=graph, detail='full', include_unconnected_pins=True)
    return {(n['id'], p['name']): str(p.get('default')) for n in g.get('nodes', []) or [] for p in n.get('pins', [])}


def swap_pins():
    for bp, swaps in P['swaps'].items():
        graphs = sorted({s['graph'] for s in swaps})
        cur = {g: pin_defaults(bp, g) for g in graphs}
        bad = [s for s in swaps if cur[s['graph']].get((s['node'], s['pin'])) != s['old']]
        if bad:
            raise RuntimeError('%s pin not at expected old cue: %s' % (bp, cur[bad[0]['graph']].get(
                (bad[0]['node'], bad[0]['pin']))))
        for s in swaps:
            bridge('set_pin_default', blueprint_path=bp, graph_name=s['graph'], node_id=s['node'], pin_name=s['pin'],
                   value=s['new'])
        after = {g: pin_defaults(bp, g) for g in graphs}
        if any(after[s['graph']].get((s['node'], s['pin'])) != s['new'] for s in swaps):
            raise RuntimeError('read-back mismatch ' + bp)
        c = bridge('compile_blueprint', blueprint_path=bp)
        if c.get('error_count', 0):
            raise RuntimeError('compile errors %s %s' % (bp, json.dumps(c)[:300]))
    for bp in P['swaps']:
        save(unreal.load_asset(bp), bp)
    log('blueprints %d, pins %d' % (len(P['swaps']), sum(len(s) for s in P['swaps'].values())))


try:
    import_waves()
    build_cues()
    far_layers()
    swap_pins()
except Exception as ex:  # noqa: BLE001
    R['errors'].append(str(ex)[:600])
json.dump(R, open(OUT + 'build.json', 'w'), indent=1)
unreal.log_warning('BS3_BUILD done errors=%d %s' % (len(R['errors']), R['errors']))
