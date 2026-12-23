"""Exports the jet recordings and the prop sounds they replace to Saved/Horten229Upgrade/snd_src (python commandlet)."""
import json
import os

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/Horten229Upgrade/snd_src/'
JETS = '/Game/Aircraft_Sound_Vol1/Aircraft_Sound_Effects/Aircraft_Jet_Effects/Audio/Sus4_'
OWN = '/Game/RTS_Survival/Sounds/Aircraft/'
os.makedirs(OUT, exist_ok=True)
paths = [JETS + n for n in (
    'Jet_Idle_2 Jet_A10Engine_4 Jet_A10Engine_5 Jet_Fly_By_1 Jet_Fly_By_2 F18Fly_By_Fast_1 F16Fly_By_1 Jet_Pass_By_8 '
    'Jet_Pass_By_14').split()]
paths += [OWN + n for n in (
    'S_Aircraft_IdleLanded GerMe410/S_ME410_Flying1 GerMe410/S_ME410_Flying2 GerMe410/S_Me410_PrepVTO GerMe410/S_ME410_VTO '
    'GerMe410/S_ME410_Landing PropFlyBy/S_RandomPropFlyBy_1 PropFlyBy/S_RandomPropFlyBy_2 PropFlyBy/S_RandomPropFlyBy_3').split()]
info = {}
for path in paths:
    wave = unreal.load_asset(path)
    task = unreal.AssetExportTask()
    for key, value in dict(object=wave, exporter=unreal.SoundExporterWAV(), filename=OUT + path.split('/')[-1] + '.wav',
                           automated=True, prompt=False, replace_identical=True).items():
        task.set_editor_property(key, value)
    ok = unreal.Exporter.run_asset_export_task(task)
    info[path.split('/')[-1]] = [ok, wave.get_editor_property('duration'), wave.get_editor_property('volume')]


def describe(node):
    text = {'class': node.get_class().get_name()}
    for key in ('sound_wave', 'looping', 'pitch_min', 'pitch_max', 'volume_min', 'volume_max', 'param_name',
                'fade_input', 'crossfade_input', 'input_volume', 'attenuation_settings', 'param_min', 'param_max',
                'default_value', 'parameter_name'):
        try:
            text[key] = str(node.get_editor_property(key))[:400]
        except Exception:  # noqa: BLE001
            pass
    text['children'] = [describe(child) for child in node.get_editor_property('child_nodes') if child]
    return text


cues = {}
for path in ('Cue_AircraftLanded', 'GerMe410/ME410_Flying', 'GerMe410/S_Me410_PrepVTO_Cue', 'GerMe410/S_ME410_VTO_Cue',
             'GerMe410/S_ME410_Landing_Cue', 'PropFlyBy/S_RandomPropFlyBy_1_Cue'):
    cue = unreal.load_asset(OWN + path)
    cues[path] = {'volume': cue.get_editor_property('volume_multiplier'), 'pitch': cue.get_editor_property('pitch_multiplier'),
                  'class': str(cue.get_editor_property('sound_class_object')), 'duration': cue.get_editor_property('duration'),
                  'attenuation': str(cue.get_editor_property('attenuation_settings')),
                  'graph': describe(cue.get_editor_property('first_node'))}
json.dump({'waves': info, 'cues': cues}, open(OUT + 'info.json', 'w'), indent=1)
unreal.log_warning('HORTEN exported %d/%d' % (sum(1 for v in info.values() if v[0]), len(info)))
