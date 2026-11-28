"""E75 fire sound, step 4 (writes Content): import the 4 Donnerschlag waves, build S_FireWeapon_E75_Donnerschlag and
point Ger_Turret_E75's Make Weapon VFX LaunchSound pin at it. Headless:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi -DisablePlugins=Fab
(keep BpGeneratorUltimate/UECP enabled: unreal.UECPScriptBridge does the cue topology and the BP pin).

Cue = duplicate of S_FireWeapon_KWK43 (shared with E50 / King Tiger / Maus AA, left untouched), so the
DistanceCrossFade ranges and the 75mm_Far far branch carry over:
  input 0 (0-3 m: KwK 43 bed mix)      -> volume 0, its gun wave swapped to Donnerschlag 1
  input 1 (now 0-200 m)                -> Random(4 x Modulator(pitch 0.97-1.03, vol 0.97-1.03) x Donnerschlag 1-4)
  input 2 (150-300 m, 75mm_Far)        -> volume 0.8 / cue volume, so the far shot keeps its old level
Cue volume from Saved/E75FireSfx/import/import.json (in-game level 1.5 dB above the KwK 43).
Result + verification: Saved/E75FireSfx/build.json."""
import json
import os

import unreal

IMPORT_DIR = 'D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/import/'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/E75FireSfx/build.json'
FOLDER = '/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/E75_Donnerschlag'
SOURCE_CUE = '/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/SuperHeavy_KWK43/S_FireWeapon_KWK43'
CUE = FOLDER + '/S_FireWeapon_E75_Donnerschlag'
BP = '/Game/RTS_Survival/Blueprints/Turrets/German/Heavy/E75/Ger_Turret_E75'
OLD_LAUNCH = SOURCE_CUE + '.S_FireWeapon_KWK43'
OLD_CUE_VOLUME = 0.8
WAVES = [FOLDER + '/S_E75_Donnerschlag_%d' % n for n in range(1, 5)]
report = {'steps': [], 'errors': []}


def log(message):
    report['steps'].append(message)
    unreal.log_warning('E75_BUILD ' + message)


def fail(message):
    report['errors'].append(message)
    unreal.log_error('E75_BUILD FAIL ' + message)


def bridge(category, action, **params):
    raw = unreal.UECPScriptBridge.dispatch(category, action, json.dumps(params))
    try:
        data = json.loads(raw, strict=False)
    except Exception:  # noqa: BLE001
        data = {'raw': raw}
    if isinstance(data, dict) and (data.get('ok') is False or data.get('success') is False or data.get('error')):
        raise RuntimeError('%s %s -> %s' % (action, json.dumps(params)[:300], raw[:800]))
    return data


def import_waves():
    tasks = []
    for n in range(1, 5):
        task = unreal.AssetImportTask()
        task.set_editor_property('filename', IMPORT_DIR + 'S_E75_Donnerschlag_%d.wav' % n)
        task.set_editor_property('destination_path', FOLDER)
        task.set_editor_property('destination_name', 'S_E75_Donnerschlag_%d' % n)
        task.set_editor_property('automated', True)
        task.set_editor_property('replace_existing', True)
        task.set_editor_property('save', False)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    waves = [unreal.load_asset(path) for path in WAVES]
    if any(wave is None for wave in waves):
        raise RuntimeError('wave import failed: %s' % [path for path, wave in zip(WAVES, waves) if wave is None])
    log('imported %d waves, durations %s' % (len(waves), [round(w.get_editor_property('duration'), 2) for w in waves]))
    return waves


def children(node):
    return list(node.get_editor_property('child_nodes'))


def wave_of(node):
    wave = node.get_editor_property('sound_wave') if isinstance(node, unreal.SoundNodeWavePlayer) else None
    return wave.get_name() if wave else None


def set_modulator(node, low, high):
    for key, value in (('pitch_min', low), ('pitch_max', high), ('volume_min', low), ('volume_max', high)):
        node.set_editor_property(key, value)


def make_cue(waves, cue_volume):
    if unreal.EditorAssetLibrary.does_asset_exist(CUE):
        unreal.EditorAssetLibrary.delete_asset(CUE)  # rebuilt from the KwK 43 every run (idempotent)
    cue = unreal.EditorAssetLibrary.duplicate_asset(SOURCE_CUE, CUE)
    if cue is None:
        raise RuntimeError('duplicate cue failed')
    crossfade = cue.get_editor_property('first_node')
    near_bed, near_random, far_random = children(crossfade)
    if not isinstance(near_random, unreal.SoundNodeRandom) or not isinstance(far_random, unreal.SoundNodeRandom):
        raise RuntimeError('unexpected KwK 43 cue layout')
    # Near branch: the three modulated SuperHeavy players -> Donnerschlag 1-3.
    modulators = children(near_random)
    for index, modulator in enumerate(modulators):
        set_modulator(modulator, 0.97, 1.03)
        children(modulator)[0].set_editor_property('sound_wave', waves[index])
    # 0-3 m bed branch: silenced, and its gun wave swapped so the cue no longer needs the KwK 43 waves up close.
    for node in [near_bed] + children(near_bed):
        for child in children(node):
            if isinstance(child, unreal.SoundNodeWavePlayer) and (wave_of(child) or '').startswith('SuperHeavy'):
                child.set_editor_property('sound_wave', waves[0])
    # 4th variation through UECP (cue topology must go through the cue graph).
    summary = bridge('audio', 'get_sound_cue_summary', sound_cue_path=CUE)
    random_name = near_random.get_name()
    log('near random node %s, summary nodes %d' % (random_name, summary.get('node_count', -1)))
    added_mod = bridge('audio', 'add_sound_node', sound_cue_path=CUE, node_type='Modulator', position_x=-600,
                       position_y=400)
    added_wave = bridge('audio', 'add_sound_node', sound_cue_path=CUE, node_type='Wave', position_x=-900,
                        position_y=400, sound_wave_path=WAVES[3])
    report['add_responses'] = [added_mod, added_wave]
    mod_name = added_mod.get('node_name') or added_mod.get('name') or added_mod.get('node')
    wave_name = added_wave.get('node_name') or added_wave.get('name') or added_wave.get('node')
    bridge('audio', 'connect_sound_nodes', sound_cue_path=CUE, child_node=wave_name, parent_node=mod_name)
    bridge('audio', 'connect_sound_nodes', sound_cue_path=CUE, child_node=mod_name, parent_node=random_name)
    # Re-read nodes after the graph edit (UECP may rebuild the node tree).
    crossfade = cue.get_editor_property('first_node')
    near_bed, near_random, far_random = children(crossfade)
    modulators = children(near_random)
    if len(modulators) != 4:
        raise RuntimeError('near random has %d children after the add' % len(modulators))
    set_modulator(modulators[3], 0.97, 1.03)
    near_random.set_editor_property('weights', [1.0, 1.0, 1.0, 1.0])
    near_random.set_editor_property('randomize_without_replacement', True)
    # Cross-fade ranges: bed off, main branch from 0 m, far branch level kept.
    data = list(crossfade.get_editor_property('cross_fade_input'))
    data[0].set_editor_property('volume', 0.0)
    data[1].set_editor_property('fade_in_distance_start', 0.0)
    data[1].set_editor_property('fade_in_distance_end', 0.0)
    data[2].set_editor_property('volume', round(OLD_CUE_VOLUME / cue_volume, 3))
    crossfade.set_editor_property('cross_fade_input', data)
    cue.set_editor_property('volume_multiplier', cue_volume)
    log('cue built, volume %.3f, far input volume %.3f' % (cue_volume, OLD_CUE_VOLUME / cue_volume))
    return cue


def set_turret_pin():
    graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=BP, graph_name='EventGraph', detail='full',
                   include_unconnected_pins=True)
    hits = []
    for node in graph.get('nodes', []):
        for pin in node.get('pins', []):
            if pin.get('name') == 'LaunchSound' and OLD_LAUNCH in str(pin.get('default_value') or pin.get('default')):
                hits.append(node.get('id') or node.get('node_id'))
    if len(hits) != 1:
        raise RuntimeError('expected one Make Weapon VFX with the KwK 43 LaunchSound, found %s' % hits)
    bridge('blueprint', 'set_pin_default', blueprint_path=BP, graph_name='EventGraph', node_id=hits[0],
           pin_name='LaunchSound', value=CUE + '.S_FireWeapon_E75_Donnerschlag')
    compiled = bridge('blueprint', 'compile_blueprint', blueprint_path=BP)
    report['compile'] = compiled
    if compiled.get('error_count', 0):
        raise RuntimeError('compile errors: %s' % json.dumps(compiled)[:1500])
    log('turret pin set on %s, compiled' % hits[0])


def verify(cue):
    def tree(node):
        out = {'class': node.get_class().get_name(), 'name': node.get_name()}
        if isinstance(node, unreal.SoundNodeWavePlayer):
            out['wave'] = wave_of(node)
        if isinstance(node, unreal.SoundNodeModulator):
            out['mod'] = [round(node.get_editor_property(k), 3) for k in ('pitch_min', 'pitch_max', 'volume_min',
                                                                           'volume_max')]
        kids = [tree(child) for child in children(node)]
        if kids:
            out['children'] = kids
        return out
    first = cue.get_editor_property('first_node')
    report['cue_tree'] = tree(first)
    report['crossfade'] = [d.export_text() for d in first.get_editor_property('cross_fade_input')]
    report['cue_volume'] = cue.get_editor_property('volume_multiplier')
    report['cue_sound_class'] = str(cue.get_editor_property('sound_class_object'))
    graph = bridge('blueprint', 'get_blueprint_graph', blueprint_path=BP, graph_name='EventGraph', detail='full',
                   include_unconnected_pins=True)
    report['launch_pins'] = [str(pin.get('default_value') or pin.get('default')) for node in graph.get('nodes', [])
                             for pin in node.get('pins', []) if pin.get('name') == 'LaunchSound']


def run():
    try:
        info = json.load(open(IMPORT_DIR + 'import.json'))
        waves = import_waves()
        cue = make_cue(waves, float(info['cue_volume']))
        set_turret_pin()
        verify(cue)
        for path in WAVES + [CUE, BP]:
            if not unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False):
                fail('save failed ' + path)
        log('saved')
    except Exception as error:  # noqa: BLE001
        fail(str(error))
    with open(OUT, 'w') as handle:
        json.dump(report, handle, indent=1, default=str)
    unreal.log_warning('E75_BUILD done errors=%d %s' % (len(report['errors']), OUT))


run()
