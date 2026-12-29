"""Pieces of round 3 into Unreal: broken field walls (rim, cover at the ramps) and rail fences. Report: rim_ue.json. New assets only; run again until LEFT 0."""
import json
import sys

import unreal

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap']
import heath_ue as h  # noqa: E402

M = h.HOME + '/Meshes/'
want = {k: v for f in ('land.json', 'trees.json') for k, v in json.load(open(h.OUT + f)).items() if 'FieldWall' in k or 'Fence' in k}
held = [n for n in want if h.todo(M + n, h.OUT + 'fbx/%s.fbx' % n) == 'held']
mats = {n: unreal.load_asset(h.HOME + '/Materials/' + n) for n in ('MI_VEL_StrataA', 'MI_VEL_StrataB', 'MI_VEL_Scree', 'MI_VEL_Wood')}
rep = {}
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
for n, w in want.items():
    if n in held:
        continue
    fence = 'Fence' in n
    r = rep[n] = h.mesh(h.OUT + 'fbx/%s.fbx' % n, n, mats, [(0.5, 0.12)] if fence else [(0.4, 0.22), (0.15, 0.08)], collision=not fence, df=not fence)
    if r and (r['hulls'] != w['hulls'] or max(abs(a - b) for k in ('min', 'max') for a, b in zip(r[k], w[k])) > 2):
        h.fail('differs from Blender', n, r, w)
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
for n in want:
    bp = n.replace('SM_', 'BP_', 1)
    if not h.EAL.does_asset_exist(h.HOME + '/' + bp) and n not in held:
        h.blueprint(bp, {'Wood' if 'Fence' in n else 'Rock': dict(mesh=unreal.load_asset(M + n), solid='Fence' not in n, draw=20000 if 'Fence' in n else 0)})
h.write_report('rim_ue.json', dict(meshes=rep, left=held, mb=h.disk_mb()))
h.log('RIM', {k: v['tris'] for k, v in rep.items() if v}, 'LEFT', len(held))
