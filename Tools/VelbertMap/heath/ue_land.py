"""Loose land into Unreal, and the Blueprints of trees, land and crushable patches (after ue_walls.py and ue_flora.py). Report: land_ue.json"""
import json
import sys

import unreal

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks']
import heath_ue as h  # noqa: E402

M, E = h.HOME + '/Meshes/', '/Game/RTS_Survival/Blueprints/Environment/'
rock = unreal.load_asset(h.HOME + '/Materials/M_VEL_Rock')
t = {k: h.texture(h.OUT + 'tex/T_VEL_Heath_RadCrust_%s.png' % k, 'T_VEL_Heath_RadCrust_' + k, k) for k in ('BC', 'N', 'ORM')}
mats = {n: unreal.load_asset(h.HOME + '/Materials/' + n) for n in ('MI_VEL_StrataA', 'MI_VEL_StrataB', 'MI_VEL_Scree', 'MI_VEL_Plants', 'MI_VEL_Wood')}
mats['MI_VEL_RadCrust'] = h.instance('MI_VEL_RadCrust', rock, t, dict(SeepAmount=0.0, MossAmount=0.0, DustAmount=0.10, ContactHeight=4.0, ContactStrength=0.6, GlowAmount=2.2))
rep = {}
land = json.load(open(h.OUT + 'land.json'))
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
for n, w in land.items():
    if w.get('fringe'):
        rep[n] = h.mesh(h.OUT + 'fbx/%s.fbx' % n, n, mats, [(0.45, 0.10)], collision=False, df=False)
        continue
    r = rep[n] = h.mesh(h.OUT + 'fbx/%s.fbx' % n, n, mats, [(0.4, 0.14), (0.15, 0.05)] if w['tris'] > 600 else [(0.4, 0.10)] if w['tris'] > 300 else [], collision=w['hulls'] > 0, df=w['hulls'] > 0)
    if r and (r['hulls'] != w['hulls'] or max(abs(a - b) for k in ('min', 'max') for a, b in zip(r[k], w[k])) > 2):
        h.fail('differs from Blender', n, r, w)
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
for n, w in land.items():
    if w.get('fringe'):
        continue
    flat = w['hulls'] == 0
    c = dict(Rock=dict(mesh=unreal.load_asset(M + n), solid=not flat, shadow=not flat or 'Bank' in n, draw=0 if not flat else 20000))
    if 'Bank' in n:
        c['Fringe'] = dict(mesh=unreal.load_asset(M + n.replace('SM_VEL_', 'SM_VEL_Fringe_')), solid=False, shadow=False, draw=16000)
    h.blueprint(n.replace('SM_', 'BP_', 1), c)
for n in json.load(open(h.OUT + 'trees.json')):
    h.blueprint(n.replace('SM_', 'BP_', 1), dict(Wood=dict(mesh=unreal.load_asset(M + n))))


def crush_patch(name, source, variants, crushed, **layout):
    """Copy of a Kursk patch (its class, sound and debris), with the heath's plants."""
    p = h.HOME + '/BP_VEL_Veg_' + name
    bp = unreal.load_asset(p) if h.EAL.does_asset_exist(p) else h.EAL.duplicate_asset(E + 'Kursk/Vegetation/BP_KU_Veg_' + source, p)
    cdo = unreal.get_default_object(bp.generated_class())
    vs = []
    for m, w in variants:
        v = unreal.CrushableCropVariant()
        v.set_editor_property('intact_mesh', unreal.load_asset(M + 'SM_VEL_Veg_' + m))
        v.set_editor_property('crushed_mesh', unreal.load_asset(M + 'SM_VEL_Veg_' + crushed))
        v.set_editor_property('weight', w)
        vs.append(v)
    cdo.set_editor_property('variants', vs)
    lay = cdo.get_editor_property('layout').copy()
    for k, v in layout.items():
        lay.set_editor_property(k, v)
    cdo.set_editor_property('layout', lay)
    h.save(bp)
    fx = cdo.get_editor_property('crush_fx').collapse_sfx
    rep['BP_VEL_Veg_' + name] = dict(sound=fx.get_name() if fx else None, plants=[v.intact_mesh.get_name() for v in cdo.get_editor_property('variants')], parent=str(source))


crush_patch('Broom', 'Blackthorn', [('Broom_A', 1.0), ('Broom_B', 0.8)], 'Broom_Crushed', row_spacing=165.0, plant_spacing=155.0, random_seed=1976)
crush_patch('Thorn', 'Blackthorn', [('Thorn_A', 1.0), ('Bramble_A', 0.35)], 'Thorn_Crushed', random_seed=1977)
crush_patch('Bramble', 'Blackthorn', [('Bramble_A', 1.0)], 'Bramble_Crushed', row_spacing=160.0, plant_spacing=150.0, random_seed=1978)
crush_patch('Bracken', 'TallGrass', [('Bracken_Tall', 1.0), ('Bracken_A', 0.5)], 'Bracken_Crushed', row_spacing=135.0, plant_spacing=125.0, random_seed=1979)
crush_patch('HeatherTall', 'Wormwood', [('Heather_Tall', 1.0), ('Heather_A', 0.7)], 'Heather_Crushed', row_spacing=105.0, plant_spacing=100.0, random_seed=1980)
SDS, SDL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary


def components(bp):
    out = {}
    for k in SDS.k2_gather_subobject_data_for_blueprint(bp):
        o = SDL.get_object_for_blueprint(SDL.get_data(k), bp)
        if isinstance(o, unreal.ActorComponent):
            out.setdefault(o.get_name().replace('_GEN_VARIABLE', ''), o)
    return out


def crush_tree(name, source, mesh=None, mats_=None):
    """Copy of a project tree that tanks push over (AWpoTree): own mesh, or the old mesh with own materials."""
    p = h.HOME + '/BP_VEL_Tree_' + name
    bp = unreal.load_asset(p) if h.EAL.does_asset_exist(p) else h.EAL.duplicate_asset(source, p)
    cdo, comps = unreal.get_default_object(bp.generated_class()), components(bp)
    tree = comps['Tree']
    if mesh:
        cdo.set_editor_property('TreeMesh', mesh)
        tree.set_editor_property('static_mesh', mesh)
        tree.set_editor_property('override_materials', [])
        if 'Litter' in comps:
            comps['Litter'].set_editor_property('static_mesh', None)
    if mats_:
        tree.set_editor_property('override_materials', mats_)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    h.save(bp)
    got = components(bp)['Tree']
    rep['BP_VEL_Tree_' + name] = dict(mesh=str(got.static_mesh and got.static_mesh.get_name()), crush=str(cdo.get_editor_property('TankDestructionType')), mats=[str(q and q.get_name()) for q in got.get_editor_property('override_materials')])


for q in 'abcdefg':
    crush_tree('Snag_%s_Crush' % q, E + 'OreMountains/DeadForest/BP_OreDeadSpruce_Survivor_9m', unreal.load_asset(M + 'SM_VEL_Tree_Snag_' + q))
# the living spruces are made by ue_survivors.py
h.write_report('land_ue.json', dict(meshes=rep, mb=h.disk_mb()))
h.log('MB', h.disk_mb(), [(k, v) for k, v in rep.items() if k.startswith('BP_')])
