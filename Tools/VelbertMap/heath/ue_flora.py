"""Trees, plants and foliage types into Unreal (after ue_walls.py). Report: V:/RR_Velbert/heath/flora_ue.json"""
import json
import sys

import unreal

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks']
import heath_ue as h  # noqa: E402

M = h.HOME + '/Meshes/'
t = {k: h.texture(h.OUT + 'tex/T_VEL_Heath_Wood_%s.png' % k, 'T_VEL_Heath_Wood_' + k, k) for k in ('BC', 'N', 'ORM')}
rock = unreal.load_asset(h.HOME + '/Materials/M_VEL_Rock')
mats = {'MI_VEL_Wood': h.instance('MI_VEL_Wood', rock, t, dict(SeepAmount=0.0, DustAmount=0.12, MossAmount=0.55, ContactHeight=10.0, MacroAmount=0.10), dict(RockTint=(1.0, 1.0, 1.0), HueCool=(0.94, 0.97, 1.02), HueWarm=(1.06, 1.0, 0.92), DustColor=(0.16, 0.145, 0.125))),
        'MI_VEL_Scree': unreal.load_asset(h.HOME + '/Materials/MI_VEL_Scree'), 'MI_VEL_Plants': unreal.load_asset(h.HOME + '/Materials/MI_VEL_Plants')}
rep = {}
trees, plants = json.load(open(h.OUT + 'trees.json')), json.load(open(h.OUT + 'plants.json'))
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
for n, w in trees.items():
    r = rep[n] = h.mesh(h.OUT + 'fbx/%s.fbx' % n, n, mats, [(0.45, 0.12)] if w['tris'] > 300 else [])
    if r and (r['hulls'] != w['hulls'] or max(abs(a - b) for k in ('min', 'max') for a, b in zip(r[k], w[k])) > 2):
        h.fail('differs from Blender', n, r, w)
for n, w in plants.items():
    r = rep[n] = h.mesh(h.OUT + 'fbx/%s.fbx' % n, n, mats, collision=False, df=False)
    if r and (r['tris'][0] != w['tris'] or max(abs(a - b) for k in ('min', 'max') for a, b in zip(r[k], w[k])) > 2):
        h.fail('differs from Blender', n, r, w)
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
SHADOW = ('Heather', 'Bracken_Drift', 'Broom', 'Bramble')              # the others are too low to matter
for n, w in plants.items():
    if w['role'] != 'foliage':
        continue
    f = n.replace('SM_', 'FT_', 1)
    p = h.HOME + '/FoliageTypes/' + f
    ft = unreal.load_asset(p) if h.EAL.does_asset_exist(p) else h.TOOLS.create_asset(f, h.HOME + '/FoliageTypes', unreal.FoliageType_InstancedStaticMesh, unreal.FoliageType_InstancedStaticMeshFactory())
    cast = any(s in n for s in SHADOW)
    ft.set_editor_property('mesh', unreal.load_asset(M + n))
    for k, v in dict(cast_shadow=cast, cast_dynamic_shadow=cast, cast_static_shadow=False, affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False, receives_decals=False, enable_density_scaling=not cast,
                     cull_distance=unreal.Int32Interval(min=13000, max=17000)).items():
        ft.set_editor_property(k, v)
    b = ft.get_editor_property('body_instance')
    b.set_editor_property('collision_profile_name', 'NoCollision')
    ft.set_editor_property('body_instance', b)
    h.save(ft)
h.write_report('flora_ue.json', dict(meshes=rep, mb=h.disk_mb()))
h.log('MB', h.disk_mb())
