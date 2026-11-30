"""Probe (saves nothing): how UECP cue-graph actions behave on a duplicated DistanceCrossFade cue."""
import json
import unreal

OUT = 'D:/UE5Projects/RTS_Survival/Saved/LongRangeAudio/probe_cue.txt'
lines = []
def log(*a):
    lines.append(' '.join(str(x) for x in a))

def bridge(action, **params):
    raw = unreal.UECPScriptBridge.dispatch('audio', action, json.dumps(params))
    log('>>', action, json.dumps(params)[:200], '\n   ', raw[:1500])
    try:
        return json.loads(raw, strict=False)
    except Exception:
        return {'raw': raw}

def walk(n, d=0):
    if n is None:
        log('  ' * d + 'None'); return
    s = '  ' * d + n.get_name() + ' ' + n.get_class().get_name()
    if isinstance(n, unreal.SoundNodeWavePlayer):
        w = n.get_editor_property('sound_wave_asset_ptr')
        s += ' ' + str(w)
    if isinstance(n, unreal.SoundNodeDistanceCrossFade):
        s += ' ' + str([x.export_text() for x in n.get_editor_property('cross_fade_input')])
    log(s)
    for c in n.get_editor_property('child_nodes') or []:
        walk(c, d + 1)

SRC = '/Game/RTS_Survival/Blueprints/Turrets/German/Light/PumaTurrets/50mmPuma/VFX/S_FireWeapon_PumaMG'
DST = '/Game/RTS_Survival/Sounds/WeaponSounds/LongRangeDemo/_Probe/S_Probe'
cue = unreal.EditorAssetLibrary.duplicate_asset(SRC, DST)
log('dup', cue)
bridge('get_sound_cue_summary', sound_cue_path=DST)
root = cue.get_editor_property('first_node')
walk(root)
mixer = root.get_editor_property('child_nodes')[0]
# collect subtree names of input 0
names = []
def collect(n):
    if n is None: return
    names.append(n.get_name())
    for c in n.get_editor_property('child_nodes') or []:
        collect(c)
collect(mixer)
log('subtree count', len(names))
for nm in names:
    bridge('remove_sound_node', sound_cue_path=DST, node_name=nm)
walk(cue.get_editor_property('first_node'))
r = bridge('add_sound_node', sound_cue_path=DST, node_type='Random')
w = bridge('add_sound_node', sound_cue_path=DST, node_type='Wave',
           sound_wave_path='/Game/RTS_Survival/Sounds/WeaponSounds/HeavyCaliber/Ger_Panther_75/SoundFiles/75mm_Far1')
rn = r.get('node_name'); wn = w.get('node_name')
bridge('connect_sound_nodes', sound_cue_path=DST, child_node=wn, parent_node=rn)
bridge('connect_sound_nodes', sound_cue_path=DST, child_node=rn, parent_node=root.get_name())
walk(cue.get_editor_property('first_node'))
r2 = bridge('add_sound_node', sound_cue_path=DST, node_type='Random')
bridge('connect_sound_nodes', sound_cue_path=DST, child_node=r2.get('node_name'), parent_node=root.get_name())
walk(cue.get_editor_property('first_node'))
# python write of datums
cf = cue.get_editor_property('first_node')
data = cf.get_editor_property('cross_fade_input')
log('datum count', len(data))
try:
    d0 = unreal.DistanceDatum()
    d0.set_editor_property('fade_in_distance_start', 1.0)
    log('DistanceDatum ok', d0.export_text())
except Exception as e:
    log('DistanceDatum err', e)
open(OUT, 'w').write('\n'.join(lines))
print('LR_PROBE_CUE done')
