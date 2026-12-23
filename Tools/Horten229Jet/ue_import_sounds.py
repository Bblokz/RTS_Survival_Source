"""Imports the Ho 229's jet sounds and puts them on AnimBp_Ho229 (python commandlet, after build_sounds.py).

The cues are copies of the Me 410's with the jet waves in the same places: same speed crossfade, sound class,
attenuation and levels. Nothing of the Me 410 or of the shared prop fly-bys is changed.
"""
import json
import os

import unreal

ROOT = 'D:/UE5Projects/RTS_Survival/Saved/Horten229Upgrade/'
SOUNDS = '/Game/RTS_Survival/Sounds/Aircraft/'
FOLDER = SOUNDS + 'GerHo229'
ANIM_BP = '/Game/RTS_Survival/Blueprints/Aircraft/GerAircraft/HO229/AnimBp_Ho229'
LOOPING = ('S_Ho229_Flying1', 'S_Ho229_Flying2')
EAL = unreal.EditorAssetLibrary
report = {}


def save(asset):
    assert EAL.save_asset(asset.get_path_name().split('.')[0], only_if_is_dirty=False), asset.get_name()


def import_wave(name):
    task = unreal.AssetImportTask()
    for key, value in dict(filename=ROOT + 'snd_out/%s.wav' % name, destination_path=FOLDER, destination_name=name,
                           automated=True, replace_existing=True, save=False, factory=unreal.SoundFactory()).items():
        task.set_editor_property(key, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    wave = unreal.load_asset(FOLDER + '/' + name)
    assert wave, name
    wave.set_editor_property('looping', name in LOOPING)
    save(wave)
    return wave


def players(node):
    found = [node] if isinstance(node, unreal.SoundNodeWavePlayer) else []
    for child in node.get_editor_property('child_nodes'):
        if child:
            found += players(child)
    return found


def make_cue(name, source, swaps):
    """swaps: wave name in the source cue -> new wave."""
    path = FOLDER + '/' + name
    if EAL.does_asset_exist(path):
        EAL.delete_asset(path)
    cue = EAL.duplicate_asset(SOUNDS + source, path)
    nodes = players(cue.get_editor_property('first_node'))
    used = []
    for node in nodes:
        old = node.get_editor_property('sound_wave').get_name()
        node.set_editor_property('sound_wave', swaps[old])
        node.set_editor_property('looping', swaps[old].get_name() in LOOPING)
        used.append('%s->%s loop=%s' % (old, swaps[old].get_name(), node.get_editor_property('looping')))
    assert used, source
    save(cue)
    report[name] = {'waves': used, 'duration': cue.get_editor_property('duration')}
    return cue


waves = {f[:-4]: import_wave(f[:-4]) for f in sorted(os.listdir(ROOT + 'snd_out')) if f.endswith('.wav')}
slots = dict(
    flight_engine_sound=make_cue('Cue_Ho229_Flying', 'GerMe410/ME410_Flying', {
        'S_ME410_Flying1': waves['S_Ho229_Flying1'], 'S_ME410_Flying2': waves['S_Ho229_Flying2']}),
    landed_engine_sound=make_cue('Cue_Ho229_Landed', 'Cue_AircraftLanded', {
        'S_Aircraft_IdleLanded': waves['S_Ho229_Landed']}),
    vto_prep_sound=make_cue('Cue_Ho229_PrepVTO', 'GerMe410/S_Me410_PrepVTO_Cue', {
        'S_Me410_PrepVTO': waves['S_Ho229_PrepVTO']}),
    vto_sound=make_cue('Cue_Ho229_VTO', 'GerMe410/S_ME410_VTO_Cue', {'S_ME410_VTO': waves['S_Ho229_VTO']}),
    landing_sound=make_cue('Cue_Ho229_Landing', 'GerMe410/S_ME410_Landing_Cue', {
        'S_ME410_Landing': waves['S_Ho229_Landing']}),
    random_fly_by_sounds=[make_cue('Cue_Ho229_FlyBy_%d' % i, 'PropFlyBy/S_RandomPropFlyBy_1_Cue', {
        'S_RandomPropFlyBy_1': waves['S_Ho229_FlyBy_%d' % i]}) for i in range(1, 7)])

bp = unreal.load_asset(ANIM_BP)
cdo = unreal.get_default_object(bp.generated_class())
controller = cdo.get_editor_property('aircraft_sound_controller')
for key, value in slots.items():
    controller.set_editor_property(key, value)
cdo.set_editor_property('aircraft_sound_controller', controller)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
save(bp)
check = unreal.get_default_object(unreal.load_asset(ANIM_BP).generated_class()).get_editor_property('aircraft_sound_controller')
report['on_anim_bp'] = check.export_text()
json.dump(report, open(ROOT + 'sounds.json', 'w'), indent=1, default=str)
left = [w for w in ('ME410', 'Me410', 'Prop', 'Cue_AircraftLanded') if w in report['on_anim_bp']]
unreal.log_warning('HORTEN sounds done; prop sounds left: %s' % (left or 'none'))
