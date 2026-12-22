"""Unreal editor Python. Requires the UECPScriptBridge audio actions used by bb_build.
Only the two sound folders and DA_FarLaunchAudio are save targets. No weapon edits.
Run in a fresh editor process. A failure raises and leaves details in build.json.
"""
import json
from pathlib import Path
import traceback
import unreal

PROJECT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir()))
OUT = PROJECT/'Saved'/'NebelwerferSound'
IMPORT = OUT/'import'
BASE = '/Game/RTS_Survival/Sounds/WeaponSounds/'
NEAR = BASE+'Rockets/Nebelwerfer150mm/S_FireWeapon_Nebelwerfer150mm'
FAR = BASE+'FarLayers/Nebelwerfer150mm/S_Far_Nebelwerfer150mm'
SRC_NEAR = BASE+'HeavyCaliber/Bollwerk_Gewitter/S_FireWeapon_Bollwerk_Gewitter'
SRC_FAR = BASE+'FarLayers/Bollwerk_Gewitter/S_Far_Bollwerk_Gewitter'
DA = BASE+'FarLayers/DA_FarLaunchAudio'
SOURCE = BASE+'HeavyCaliber/Brummbar/S_BrummbarFire.S_BrummbarFire'
FIELDS = ('far_sound', 'size_class', 'loudness_group', 'measured_shot_level_db',
          'default_calibre_mm', 'level_offset_db')
LIB = unreal.EditorAssetLibrary
report = dict(errors=[], saves=[], cues={})


def require(ok, message):
    if not ok:
        raise RuntimeError(message)


def save(path):
    file = PROJECT/'Content'/(path[len('/Game/'):]+'.uasset')
    before = file.stat().st_mtime_ns if file.exists() else None
    record = dict(asset=path, before_ns=before)
    report['saves'].append(record)
    require(LIB.save_asset(path, only_if_is_dirty=False), 'Save failed '+path)
    after = file.stat().st_mtime_ns
    record['after_ns'] = after
    require(after != before and file.stat().st_size > 0, 'No disk update '+str(file))


def import_bank(folder, names):
    tasks = []
    for name in names:
        task = unreal.AssetImportTask()
        for k, v in dict(filename=str(IMPORT/(name+'.wav')), destination_path=folder,
                         destination_name=name, automated=True, replace_existing=True, save=False).items():
            task.set_editor_property(k, v)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    waves = []
    for task, name in zip(tasks, names):
        path = folder+'/'+name
        imported = [str(p).split('.')[0] for p in task.get_editor_property('imported_object_paths')]
        require(path in imported, f'Import did not return {path} (got {imported})')
        wave = unreal.load_asset(path)
        require(isinstance(wave, unreal.SoundWave), 'Expected SoundWave '+path)
        save(path)
        waves.append(wave)
    return waves


def duplicate(src, dst):
    # Reuse the duplicate on subsequent builds so external asset references remain stable.
    cue = unreal.load_asset(dst) if LIB.does_asset_exist(dst) else LIB.duplicate_asset(src, dst)
    require(isinstance(cue, unreal.SoundCue) and cue.get_path_name().split('.')[0] == dst, 'Cue error '+dst)
    return cue


def audio(action, **args):
    raw = unreal.UECPScriptBridge.dispatch('audio', action, json.dumps(dict(sound_cue_path=NEAR, **args)))
    result = json.loads(raw, strict=False)
    require(isinstance(result, dict) and result.get('success') is not False and
            result.get('ok') is not False and not result.get('error'), action+' failed '+raw[:500])
    return result


def add(kind, x, y, **params):
    result = audio('add_sound_node', node_type=kind, position_x=x, position_y=y, **params)
    name = result.get('node_name') or result.get('name') or result.get('node')
    require(name, 'Missing node name '+str(result))
    return name


def kids(node):
    return [c for c in node.get_editor_property('child_nodes') if c]


def root(cue):
    return cue.get_editor_property('first_node')


def build_random(cue, waves):
    # bb_build's graph-aware bridge creates the editor nodes and wires their pins.
    # Bypass the template DistanceCrossFade (including its 75 mm and explosion players).
    # Leave disconnected template nodes alone. Reuse an existing complete bank on reruns.
    old = root(cue)
    if isinstance(old, unreal.SoundNodeRandom) and len(kids(old)) == len(waves):
        return
    rnd = add('Random', -300, 1200)
    for i, wave in enumerate(waves):
        y = 1200+i*160
        mod = add('Modulator', -600, y)
        player = add('Wave', -900, y, sound_wave_path=wave.get_path_name().split('.')[0])
        audio('connect_sound_nodes', child_node=player, parent_node=mod)
        audio('connect_sound_nodes', child_node=mod, parent_node=rnd)
    audio('set_sound_cue_output', node_name=rnd)
    require(root(cue).get_name() == rnd, 'New Random is not connected to the output')


def players(cue, count, near):
    node = root(cue)
    require(isinstance(node, unreal.SoundNodeRandom), 'Expected Random output')
    branches = kids(node)
    require(len(branches) == count, f'Expected {count} connected branches, got {len(branches)}')
    leaves = []
    for branch in branches:
        if near:
            require(isinstance(branch, unreal.SoundNodeModulator) and len(kids(branch)) == 1,
                    'Expected one player under each modulator')
            branch = kids(branch)[0]
        require(isinstance(branch, unreal.SoundNodeWavePlayer), 'Expected wave player')
        leaves.append(branch)
    return leaves


def configure(cue, path, waves, volume):
    near = path == NEAR
    if near:
        build_random(cue, waves)
    leaves = players(cue, len(waves), near)
    if near:
        for mod in kids(root(cue)):
            for field, value in dict(pitch_min=.95, pitch_max=1.05, volume_min=1., volume_max=1.05).items():
                mod.set_editor_property(field, value)
    for player, wave in zip(leaves, waves):
        player.set_editor_property('sound_wave', wave)
        player.set_editor_property('looping', False)
    root(cue).set_editor_property('weights', [1.]*len(waves))
    root(cue).set_editor_property('randomize_without_replacement', True)
    cue.set_editor_property('volume_multiplier', float(volume))

    def check():
        actual = [p.get_editor_property('sound_wave').get_path_name() for p in players(cue, len(waves), near)]
        require(sorted(actual) == sorted(w.get_path_name() for w in waves), 'Wrong active waves '+str(actual))
        require(abs(cue.get_editor_property('volume_multiplier')-volume)<.0001, 'Wrong volume '+path)
        require(list(root(cue).get_editor_property('weights')) == [1.]*len(waves), 'Wrong weights '+path)
        report['cues'][path] = dict(volume=volume, active_waves=actual)

    check()
    save(path)
    check()


def update_da(near, far, level):
    asset = unreal.load_asset(DA)
    field = 'far_layers_by_launch_sound'
    layers = asset.get_editor_property(field)
    before = len(layers)
    key = next((k for k in layers.keys() if k and k.get_path_name() == SOURCE), None)
    require(key is not None, 'Missing S_BrummbarFire data entry')
    source = layers[key]
    values = {f:source.get_editor_property(f) for f in FIELDS}
    values.update(far_sound=far, default_calibre_mm=150., measured_shot_level_db=float(level))
    entry = unreal.FarLaunchSound()
    for f, v in values.items():
        entry.set_editor_property(f, v)
    expected = before+int(near not in layers)
    layers[near] = entry
    asset.set_editor_property(field, layers)
    result = asset.get_editor_property(field)
    require(len(result) == expected, 'Unexpected DA size')
    for f, v in values.items():
        got = result[near].get_editor_property(f)
        require(abs(got-v)<.001 if isinstance(v, float) else got == v, 'DA mismatch '+f)
    report['da_entry'] = {k:str(v) for k, v in values.items()}
    report['da_counts'] = [before, len(result)]
    save(DA)


def run():
    info = json.loads((IMPORT/'import.json').read_text())
    key = json.loads((OUT/'report.json').read_text())['mastered']
    report['direction'] = key
    require(key in 'ABCD' and len(key)==1, 'Unknown master')
    for kind, prefix, count in [('near', 'S_NbW_Launch_', 8 if key == 'C' else 4),
                                ('far', 'SW_Far_NbW_Launch_', 4)]:
        names = [prefix+str(i+1) for i in range(count)]
        require(info[kind]['waves'] == names, f'Expected {count} {kind} waves for {key}')
        for name in names:
            require((IMPORT/(name+'.wav')).is_file(), 'Missing wave '+name)
    require(info['near']['cue_volume'] == .8 and info['near']['node_gain'] == 1.025, 'Gain mismatch')
    near_waves = import_bank(NEAR.rsplit('/', 1)[0], info['near']['waves'])
    far_waves = import_bank(FAR.rsplit('/', 1)[0], info['far']['waves'])
    near = duplicate(SRC_NEAR, NEAR)
    far = duplicate(SRC_FAR, FAR)
    configure(near, NEAR, near_waves, .8)
    configure(far, FAR, far_waves, info['far']['far_gain'])
    update_da(near, far, info['near']['measured_shot_level_db'])


try:
    run()
except Exception:
    report['errors'].append(traceback.format_exc())
    unreal.log_error('NW_BUILD '+report['errors'][-1])
    raise
finally:
    (OUT/'build.json').write_text(json.dumps(report, indent=2))
