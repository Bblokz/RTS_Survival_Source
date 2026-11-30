"""Read back the rollout assets (attenuation curves, far cues, data asset).   $env:LR_FOLDER='/Game/_LRDryRun' to check the dry-run folder
Result: Saved/LongRangeAudio/rollout/verify_assets.json (or $env:LR_REPORT)
"""
import json
import os

import unreal

FOLDER = os.environ.get('LR_FOLDER', '/Game/RTS_Survival/Sounds/WeaponSounds/FarLayers')
OUT = os.environ.get('LR_REPORT', 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/rollout/verify_assets.json')
R = {'att': {}, 'cues': {}, 'data': None, 'errors': []}


def curve_summary(att):
    st = att.get_editor_property('attenuation')
    txt = st.export_text()
    i = txt.find('CustomAttenuationCurve')
    keys = txt[i:i + 4000]
    return dict(falloff=st.get_editor_property('falloff_distance'),
                inner=st.get_editor_property('attenuation_shape_extents').x,
                algo=str(st.get_editor_property('distance_algorithm')),
                lpf_max=st.get_editor_property('lpf_frequency_at_max'),
                keys_excerpt=keys[:600])


try:
    for cls in ('SmallArms', 'SmallCaliber', 'Medium', 'Heavy', 'SuperHeavy'):
        for layer in ('Near', 'Far'):
            a = unreal.load_asset('%s/Settings/Att_%s_%s' % (FOLDER, layer, cls))
            R['att']['%s_%s' % (layer, cls)] = curve_summary(a) if a else 'MISSING'
        c = unreal.load_asset('%s/Settings/SC_Far_%s' % (FOLDER, cls))
        R['att']['SC_' + cls] = c.get_editor_property('concurrency').get_editor_property('max_count') if c else 'MISSING'
    da = unreal.load_asset(FOLDER + '/DA_FarLaunchAudio')
    if da:
        layers = da.get_editor_property('far_layers_by_launch_sound')
        R['data'] = {k.get_name(): (v.get_editor_property('far_sound').get_path_name(),
                                    str(v.get_editor_property('size_class'))) for k, v in layers.items()}
        R['size_classes'] = len(da.get_editor_property('size_classes'))
        for k, v in layers.items():
            cue = v.get_editor_property('far_sound')
            root = cue.get_editor_property('first_node')
            kids = list(root.get_editor_property('child_nodes')) if root else []
            R['cues'][cue.get_name()] = dict(volume=cue.get_editor_property('volume_multiplier'),
                                            root=root.get_class().get_name() if root else None,
                                            players=[n.get_editor_property('sound_wave_asset_ptr').get_name()
                                                     if hasattr(n, 'get_editor_property') else None for n in kids],
                                            duration=cue.get_editor_property('duration'),
                                            sound_class=str(cue.get_editor_property('sound_class_object')))
except Exception as e:  # noqa: BLE001
    R['errors'].append(str(e))

json.dump(R, open(OUT, 'w'), indent=1, default=str)
# (deleting the dry-run folder in a commandlet crashes in GatherObjectReferencersForDeletion: remove it on disk)
unreal.log_warning('LR_VERIFY_ASSETS done errors=%d' % len(R['errors']))
