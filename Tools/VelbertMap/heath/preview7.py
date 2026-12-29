"""Preview of the round 7 rims: preview6.py with walls7.blend open, the south pieces and the trees fetched from their files, and the actors of placement_r7.json that lean.  -- <prefix> <views> night|day"""
import json
import bpy
O = 'V:/RR_Velbert/'
for f, key in (('walls6', '_r6'), ('trees', 'Tree_'), ('extra7', 'SM_VEL_')):
    with bpy.data.libraries.load(O + 'blender/heath/%s.blend' % f) as (a, b):
        b.meshes = [n for n in a.meshes if key in n and n not in bpy.data.meshes]
p = [dict(mesh=a['class'].split('.')[-1][:-2].replace('BP_', 'SM_', 1).replace('_Crush', ''), at=a['at'], yaw=a['yaw'], s=a['scale'], pitch=a.get('pitch', 0)) for a in json.load(open(O + 'heath/placement_r7.json'))['actors'] if '_70' in a['label'] or '_71' in a['label']]
json.dump([q for q in p if q['at'][2] and not isinstance(q['s'], list)], open(O + 'heath/extra_places7.json', 'w'))
import os
os.environ['HEATH_PLACES'], os.environ['HEATH_HEIGHT'] = 'wall_places7.json', O + 'terrain/gen_r7/height.npy'
s = open('D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath/preview6.py', encoding='utf-8').read()
s = s.replace("\"OUT + 'extra_places6.json'\"", "\"OUT + 'extra_places7.json'\"").replace("exec(compile(s, 'preview6', 'exec'))", """
s = s.replace("@ Matrix.Diagonal((s * g, g, g, 1))", "@ Matrix.Rotation(-math.radians(p.get('pitch', 0)), 4, 'Y') @ Matrix.Diagonal((s * g, g, g, 1))")
s = s.replace("for s in ('StrataA', 'StrataB', 'Scree'):", "for s in ('StrataA', 'StrataB', 'Scree', 'Wood'):")
s = s.replace("VIEWS = {", "VIEWS = {'spur': ((98, -17, 9), 30, 55, 0), 'hillw': ((60, -140, 9), 52, 58, 0), 'heathw': ((270, -62, 0), 52, 58, 0), 'close7': ((93, -12, 9), 14, 50, 0), ", 1)
exec(compile(s, 'preview6', 'exec'))""")
exec(compile(s, 'preview7', 'exec'))
