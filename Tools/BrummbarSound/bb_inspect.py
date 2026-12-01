"""Read-only: dump the Brummbar near/far cue trees, DA_FarLaunchAudio entries for them and their referencers.
Headless: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this> -nullrhi
Output: Saved/BrummbarSound/inspect.json"""
import json

import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/BrummbarSound/inspect.json'
BB = '/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/Brummbar/'
FAR = '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers/'
CUES = [BB + 'S_BrummbarFire', BB + 'S_BrummbarImpact', FAR + 'BrummbarFire/S_Far_BrummbarFire',
        FAR + 'Impacts/BrummbarImpact/S_FarImp_BrummbarImpact']
DA = FAR + 'DA_FarLaunchAudio'
report = {}


def tree(node):
    out = {'class': node.get_class().get_name(), 'name': node.get_name()}
    if isinstance(node, unreal.SoundNodeWavePlayer):
        wave = node.get_editor_property('sound_wave')
        out['wave'] = wave.get_path_name() if wave else None
    if isinstance(node, unreal.SoundNodeModulator):
        out['mod'] = [round(node.get_editor_property(k), 3) for k in ('pitch_min', 'pitch_max', 'volume_min',
                                                                       'volume_max')]
    if isinstance(node, unreal.SoundNodeRandom):
        out['weights'] = list(node.get_editor_property('weights'))
    if isinstance(node, unreal.SoundNodeDistanceCrossFade):
        out['crossfade'] = [d.export_text() for d in node.get_editor_property('cross_fade_input')]
    kids = [tree(c) for c in node.get_editor_property('child_nodes') if c]
    if kids:
        out['children'] = kids
    return out


reg = unreal.AssetRegistryHelpers.get_asset_registry()
opts = unreal.AssetRegistryDependencyOptions()
for path in CUES:
    cue = unreal.load_asset(path)
    entry = {'volume': cue.get_editor_property('volume_multiplier'),
             'pitch': cue.get_editor_property('pitch_multiplier'),
             'class': str(cue.get_editor_property('sound_class_object')),
             'att': str(cue.get_editor_property('attenuation_settings')),
             'tree': tree(cue.get_editor_property('first_node'))}
    entry['referencers'] = [str(r) for r in reg.get_referencers(path, opts) or []]
    report[path] = entry

da = unreal.load_asset(DA)
for field in ('far_layers_by_launch_sound', 'far_layers_by_impact_sound'):
    try:
        mapping = da.get_editor_property(field)
        report[field] = {k.get_path_name(): v.export_text() for k, v in mapping.items()
                         if 'Brummbar' in k.get_path_name()}
    except Exception as error:  # noqa: BLE001
        report[field] = 'ERR ' + str(error)

with open(OUT, 'w') as handle:
    json.dump(report, handle, indent=1, default=str)
unreal.log_warning('BB_INSPECT done ' + OUT)
