"""Read-only check after bb_build.py, in a fresh process: cue trees + graph summary (output pin), wave data, DA entry.
Output: Saved/BrummbarSound/verify.json"""
import json

import unreal

exec(open('D:/UE5Projects/RTS_Survival/Source/Tools/BrummbarSound/bb_inspect.py').read().split('reg = ')[0])
OUT = 'D:/UE5Projects/RTS_Survival/Saved/BrummbarSound/verify.json'
result = {}
for path in CUES:
    cue = unreal.load_asset(path)
    t = tree(cue.get_editor_property('first_node'))
    waves = []

    def walk(n):
        if 'wave' in n:
            waves.append(n['wave'])
        for c in n.get('children', []):
            walk(c)
    walk(t)
    info = []
    for w in waves:
        wave = unreal.load_asset(w.split('.')[0])
        info.append({'wave': wave.get_name(), 'dur': round(wave.get_editor_property('duration'), 2),
                     'channels': wave.get_editor_property('num_channels'),
                     'rate': wave.get_editor_property('imported_sample_rate')})
    summary = unreal.UECPScriptBridge.dispatch('audio', 'get_sound_cue_summary', json.dumps({'sound_cue_path': path}))
    result[path] = {'volume': cue.get_editor_property('volume_multiplier'), 'root': t['name'], 'waves': info,
                    'summary': json.loads(summary, strict=False)}
da = unreal.load_asset(DA)
for field in ('far_layers_by_launch_sound', 'far_layers_by_impact_sound'):
    result[field] = {k.get_name(): v.export_text() for k, v in da.get_editor_property(field).items()
                     if k.get_name() in ('S_BrummbarFire', 'S_BrummbarImpact')}
open(OUT, 'w').write(json.dumps(result, indent=1, default=str))
unreal.log_warning('BB_VERIFY done')
