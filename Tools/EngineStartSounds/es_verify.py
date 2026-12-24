"""Read-only, fresh process after es_import.py: cue trees and the cue each former S_LightGas vehicle now plays.
Vehicles on the other cues keep their pin, so only their cue is checked. Report: Saved/EngineStartSounds/import/verify.json"""
import json
import unreal
IMPORT = 'D:/UE5Projects/RTS_Survival/Saved/EngineStartSounds/import/'
src = open('D:/UE5Projects/RTS_Survival/Source/Tools/EngineStartSounds/es_import.py').read()
exec(src[:src.index('def save(')])
fails, out = [], {'cues': {}, 'vehicles': {}}
for group, path, volume in CUES:
    cue = unreal.load_asset(path)
    mod = cue.get_editor_property('first_node')
    rnd = [c for c in mod.get_editor_property('child_nodes') if c]
    players = [c for c in rnd[0].get_editor_property('child_nodes') if c] if rnd else []
    waves = [p.get_editor_property('sound_wave') if isinstance(p, unreal.SoundNodeWavePlayer) else None for p in players]
    names = [w.get_name() if w else None for w in waves]
    out['cues'][path] = dict(waves=names, volume=cue.get_editor_property('volume_multiplier'),
                             channels=[w.get_editor_property('num_channels') for w in waves if w],
                             duration=[round(w.get_editor_property('duration'), 2) for w in waves if w],
                             pitch=[mod.get_editor_property('pitch_min'), mod.get_editor_property('pitch_max')],
                             sound_class=cue.get_editor_property('sound_class_object').get_name())
    if sorted(map(str, names)) != sorted(groups[group]) or abs(out['cues'][path]['volume'] - volume) > 1e-4 \
            or set(out['cues'][path]['channels']) != {2}:
        fails.append(path)
for bp, info in probe['vehicles'].items():
    if info['cue'] != LIGHT:
        continue
    want = (SOV_LIGHT if '/Rus_Light/' in bp else
            SOV_WHEELED if any(k in bp for k in ('/Rus_ArmoredCar/', '/Rus_HQ_Truck', '/BP_Ore_')) else LIGHT)
    cdo = unreal.get_default_object(unreal.load_object(None, bp + '.' + bp.split('/')[-1] + '_C'))
    got = cdo.get_editor_property('m_engine_gas_sound').get_path_name().split('.')[0]
    out['vehicles'][bp] = got
    if got != want:
        fails.append('%s plays %s' % (bp, got))
out['fails'] = fails
json.dump(out, open(IMPORT + 'verify.json', 'w'), indent=1)
unreal.log_warning('ES_VERIFY vehicles %d fails %d' % (len(out['vehicles']), len(fails)))
