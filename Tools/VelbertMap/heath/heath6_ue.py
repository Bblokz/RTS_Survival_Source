"""Round 6 into Unreal: new names only. Every asset that exists before the run and does not belong to round 6 must keep its file date, else the run stops.
Steps by HEATH6 (env): walls, plants, extra (comma list). Report: round6_ue.json. Resumable by the hash of each source."""
import json
import os
import sys
import time

import unreal

sys.dont_write_bytecode = True
sys.path[:0] = ['D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/heath', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/landmarks', 'D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap']
import heath_ue as h  # noqa: E402

F, OUT = h.HOME + '/', h.OUT
STEPS = os.environ.get('HEATH6', 'walls,plants,extra').split(',')
P6 = json.load(open(OUT + 'plants6.json')) if os.path.exists(OUT + 'plants6.json') else {}
X6 = json.load(open(OUT + 'extra6.json')) if os.path.exists(OUT + 'extra6.json') else {}
TEX, MATS = ['T_VEL_Heath_Mats_' + k for k in ('BC', 'N', 'ORM')], ['M_VEL_Cap', 'MI_VEL_Cap', 'MI_VEL_Lip', 'MI_VEL_Mats', 'MI_VEL_Wall6A', 'MI_VEL_Wall6B']


def mine6(n):
    n = n.rsplit('.', 1)[0]
    return n in TEX + MATS or n[-3:] in ('_r6', '_n6') or n in P6 or n.replace('FT_', 'SM_', 1) in P6 or n in X6 or n.replace('BP_', 'SM_', 1) in X6


ROOT = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + h.HOME[6:]
dates = lambda: {os.path.join(d, f): os.path.getmtime(os.path.join(d, f)) for d, _, fs in os.walk(ROOT) for f in fs if not mine6(f)}      # noqa: E731
BEFORE = dates()
_save = h.save


def save(o):
    if not mine6(o.get_outermost().get_name().rsplit('/', 1)[-1]):
        raise RuntimeError('an older asset would be saved: ' + o.get_path_name())
    _save(o)


h.save = save
left, new, rep = [], [], {}


def step(asset, sources, make):
    key = h.todo(F + asset, *sources)
    if key is None:
        return
    if key == 'held':
        left.append(asset)
        return
    t0 = time.time() - 2
    make()
    h.done(F + asset, key, t0)
    new.append(asset)
    now = dates()
    if now != BEFORE:
        raise RuntimeError('an older file changed at %s: %s' % (asset, [k for k in BEFORE if now.get(k) != BEFORE[k]] or [k for k in now if k not in BEFORE]))


CAP = r"""
// The cap is the ground itself: its colour, its slope, its roughness. It looks 3.6 m inland everywhere, because the landscape falls away at the edge.
float torn = Fine.r * 0.55 + Fine2.g * 0.45;
Mask = VC.b * 1.35 + (torn - 0.5) * 1.5 - 0.12;
Normal = normalize(GroundN + (VN - float3(0, 0, 1)) * Lumps);
Roughness = GroundR;
AO = lerp(1.0, VC.r, 0.6);
return Ground * lerp(1.0, VC.r, 0.25);
"""


def cap_master():
    """M_VEL_Cap: masked, one RVT sample, two noise samples, no texture of its own."""
    p = F + 'Materials/M_VEL_Cap'
    mel, node = h.mel, h._node
    mat = unreal.load_asset(p) if h.EAL.does_asset_exist(p) else h.TOOLS.create_asset('M_VEL_Cap', F + 'Materials', unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(8):
        mel.delete_all_material_expressions(mat)
        if mel.get_num_material_expressions(mat) == 0:
            break
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
    mat.set_editor_property('opacity_mask_clip_value', 0.5)
    mat.set_editor_property('tangent_space_normal', False)
    mat.set_editor_property('used_with_instanced_static_meshes', True)

    def C(a, o, b, i):
        if not mel.connect_material_expressions(a, o, b, i):
            h.fail('wire', a.get_name(), o, b.get_name(), i)
    vc, wp = node(mat, 'VertexColor', -1900, -150), node(mat, 'WorldPosition', -2500, 100)
    xy = node(mat, 'ComponentMask', -2300, 100, r=True, g=True, b=False, a=False)
    C(wp, '', xy, '')
    noise = unreal.load_asset(h.NOISE)

    def smp(v, y):
        d = node(mat, 'Divide', -2100, y, const_b=v)
        t = node(mat, 'TextureSample', -1900, y, texture=noise, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        C(xy, '', d, 'A')
        C(d, '', t, 'UVs')
        return t
    fine, fine2 = smp(230.0, 100), smp(61.0, 350)
    into = node(mat, 'Constant3Vector', -3300, 750, constant=unreal.LinearColor(0, -1, 0, 0))
    turn = node(mat, 'Transform', -3100, 750, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    C(into, '', turn, '')
    far, way, spot = node(mat, 'Multiply', -2900, 900), node(mat, 'Multiply', -2700, 800), node(mat, 'Add', -2300, 750)
    C(node(mat, 'Constant', -3100, 900, r=1.0), '', far, 'A')      # one shift for the whole cap: a shift that fades out copies one spot over metres and smears the cliff over the cap
    C(node(mat, 'ScalarParameter', -3100, 1000, parameter_name='GroundShift', default_value=360.0), '', far, 'B')
    C(turn, '', way, 'A')
    C(far, '', way, 'B')
    C(wp, '', spot, 'A')
    C(way, '', spot, 'B')
    env = node(mat, 'RuntimeVirtualTextureSample', -1900, 750, virtual_texture=unreal.load_asset(h.RVT_ENV), material_type=unreal.RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_SPECULAR)
    C(spot, '', env, 'World Position')
    vn = node(mat, 'VertexNormalWS', -1900, 1100)
    lump = node(mat, 'ScalarParameter', -1900, 1250, parameter_name='Lumps', default_value=0.5)
    ap = node(mat, 'AppendVector', -1600, -150)
    C(vc, '', ap, 'A')
    C(vc, 'A', ap, 'B')
    cu = node(mat, 'Custom', -800, -200, code=CAP, description='VelbertCap', output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    spec = [('VC', ap, ''), ('Fine', fine, 'RGB'), ('Fine2', fine2, 'RGB'), ('Ground', env, 'BaseColor'), ('GroundN', env, 'Normal'), ('GroundR', env, 'Roughness'), ('VN', vn, ''), ('Lumps', lump, '')]
    ins, outs = [], []
    for k, _, _ in spec:
        i = unreal.CustomInput()
        i.set_editor_property('input_name', k)
        ins.append(i)
    cu.set_editor_property('inputs', ins)
    for k, t in (('Mask', 'FLOAT1'), ('Normal', 'FLOAT3'), ('Roughness', 'FLOAT1'), ('AO', 'FLOAT1')):
        o = unreal.CustomOutput()
        o.set_editor_property('output_name', k)
        o.set_editor_property('output_type', getattr(unreal.CustomMaterialOutputType, 'CMOT_' + t))
        outs.append(o)
    cu.set_editor_property('additional_outputs', outs)
    for k, e, o in spec:
        C(e, o, cu, k)
    P = unreal.MaterialProperty
    for pr, o in ((P.MP_BASE_COLOR, ''), (P.MP_OPACITY_MASK, 'Mask'), (P.MP_NORMAL, 'Normal'), (P.MP_ROUGHNESS, 'Roughness'), (P.MP_AMBIENT_OCCLUSION, 'AO')):
        if not mel.connect_material_property(cu, o, pr):
            h.fail('property', o)
    mel.connect_material_property(env, 'Specular', P.MP_SPECULAR)
    mel.recompile_material(mat)
    h.save(mat)


T = lambda n, k: unreal.load_asset(F + 'Textures/T_VEL_Heath_%s_%s' % (n, k))      # noqa: E731
L = lambda n: unreal.load_asset(F + 'Materials/' + n)      # noqa: E731


def mats_texture(k):
    x = h.texture(OUT + 'tex6/T_VEL_Heath_Mats_%s.png' % k, 'T_VEL_Heath_Mats_' + k, k)
    if k == 'BC':
        x.set_editor_property('do_scale_mips_for_alpha_coverage', True)
        x.set_editor_property('alpha_coverage_thresholds', unreal.Vector4(0, 0, 0, 0.5))
    x.set_editor_property('never_stream', True)
    h.save(x)


for k in ('BC', 'N', 'ORM'):
    step('Textures/T_VEL_Heath_Mats_' + k, [OUT + 'tex6/T_VEL_Heath_Mats_%s.png' % k], lambda: mats_texture(k))
step('Materials/M_VEL_Cap', [CAP, 'v2'], cap_master)
step('Materials/MI_VEL_Cap', ['v1'], lambda: h.instance('MI_VEL_Cap', L('M_VEL_Cap')))
LOOK = dict(Wall6A=('StrataA', dict(GroundShift=340.0, TopShade=0.85, RimShade=0.7, DustAmount=0.25), dict(RockTint=(0.86, 0.835, 0.80))), Wall6B=('StrataB', dict(GroundShift=340.0, TopShade=0.85, RimShade=0.7, DustAmount=0.25), dict(RockTint=(0.86, 0.835, 0.80))),
            Lip=('StrataA', dict(TopShade=0.0, RimShade=0.0, GroundShift=360.0, GroundFromRVT=0.45, DustAmount=0.25, MossAmount=0.60, SeepAmount=0.0, ContactHeight=4.0, ContactStrength=0.4, MacroAmount=0.30, CavityStrength=0.9), dict(RockTint=(1.02, 0.96, 0.85), DustColor=(0.21, 0.18, 0.135), MossColor=(0.125, 0.122, 0.085), GroundColor=(0.150, 0.132, 0.098))))
for n, (t, par, vec) in LOOK.items():
    step('Materials/MI_VEL_' + n, [json.dumps([par, vec])], lambda: h.instance('MI_VEL_' + n, L('M_VEL_Rock'), {k: T(t, k) for k in ('BC', 'N', 'ORM')}, par, vec))
PL = (dict(RootOcclusion=0.35, Specular=0.14, WindSpeed=1.0, WindStrength=5.0), dict(TintA=(0.92, 0.90, 0.88), TintB=(1.10, 1.06, 1.02)))
step('Materials/MI_VEL_Mats', [json.dumps(PL)], lambda: h.instance('MI_VEL_Mats', L('M_VEL_Foliage'), {'Atlas': T('Mats', 'BC'), 'AtlasNormal': T('Mats', 'N'), 'ORM': T('Mats', 'ORM')}, *PL))
mi = {'MI_VEL_StrataA': L('MI_VEL_Wall6A'), 'MI_VEL_StrataB': L('MI_VEL_Wall6B'), 'MI_VEL_Cap': L('MI_VEL_Cap'), 'MI_VEL_Lip': L('MI_VEL_Lip'), 'MI_VEL_Mats': L('MI_VEL_Mats')}
loose = {'MI_VEL_StrataA': L('MI_VEL_StrataA'), 'MI_VEL_StrataB': L('MI_VEL_StrataB'), 'MI_VEL_Scree': L('MI_VEL_Scree'), 'MI_VEL_Mats': L('MI_VEL_Mats'), 'MI_VEL_Lip': L('MI_VEL_Lip'), 'MI_VEL_Cap': L('MI_VEL_Cap'), 'MI_VEL_Wood': L('MI_VEL_Wood')}
if not all(mi.values()) or not all(loose.values()):
    raise RuntimeError('a material is missing')


def close(n, r, w):
    if r and (r['hulls'] != w['hulls'] or max(abs(a - b) for k in ('min', 'max') for a, b in zip(r[k], w[k])) > 2):
        h.fail('differs from Blender', n, r, w)
    if r and (r['tris'][0] < w['tris'] * 0.97 or r['slots'] != [q for q in w['slots'] if not (q == 'MI_VEL_StrataB' and w.get('sheet') == 'A')]):
        h.fail('triangles or slots', n, r, w['tris'], w['slots'])


unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
if 'walls' in STEPS:
    want, places = json.load(open(OUT + 'walls6.json')), json.load(open(OUT + os.environ.get('HEATH_PLACES', 'wall_places6.json')))
    used = {p['mesh'] for p in places if p['mesh'][-3:] in ('_r6', '_n6')}
    for n in sorted(used):
        w, f = want[n], n.replace('_Wall_', '_Fringe_')

        def wall():
            rep[n] = h.mesh(OUT + 'fbx6/%s.fbx' % n, n, mi, [((1500 + (170 if n.endswith('n6') else 60)) / w['tris'], 0.42), (430 / w['tris'], 0.14)])
            close(n, rep[n], w)

        def fringe():
            rep[f] = h.mesh(OUT + 'fbx6/%s.fbx' % f, f, mi, [(0.5, 0.10)], collision=False, df=False)
            close(f, rep[f], want[f])
        step('Meshes/' + n, [OUT + 'fbx6/%s.fbx' % n], wall)
        step('Meshes/' + f, [OUT + 'fbx6/%s.fbx' % f], fringe)
        bp = n.replace('SM_', 'BP_', 1)
        step(bp, ['v1'], lambda: h.blueprint(bp, dict(Rock=dict(mesh=unreal.load_asset(F + 'Meshes/' + n)), Fringe=dict(mesh=unreal.load_asset(F + 'Meshes/' + f), solid=False, shadow=False, draw=16000))))
if 'plants' in STEPS:
    for n, w in P6.items():
        def plant():
            rep[n] = h.mesh(OUT + 'fbx6/%s.fbx' % n, n, mi, collision=False, df=False)
            close(n, rep[n], w)
        step('Meshes/' + n, [OUT + 'fbx6/%s.fbx' % n], plant)
        ft_name = n.replace('SM_', 'FT_', 1)

        def kind():
            p = F + 'FoliageTypes/' + ft_name
            ft = unreal.load_asset(p) if h.EAL.does_asset_exist(p) else h.TOOLS.create_asset(ft_name, h.HOME + '/FoliageTypes', unreal.FoliageType_InstancedStaticMesh, unreal.FoliageType_InstancedStaticMeshFactory())
            cast = w['shadow']
            ft.set_editor_property('mesh', unreal.load_asset(F + 'Meshes/' + n))
            for k, v in dict(cast_shadow=cast, cast_dynamic_shadow=cast, cast_static_shadow=False, affect_distance_field_lighting=False, affect_dynamic_indirect_lighting=False, receives_decals=False, enable_density_scaling=not cast,
                             cull_distance=unreal.Int32Interval(min=13000, max=17000)).items():
                ft.set_editor_property(k, v)
            b = ft.get_editor_property('body_instance')
            b.set_editor_property('collision_profile_name', 'NoCollision')
            ft.set_editor_property('body_instance', b)
            h.save(ft)
        step('FoliageTypes/' + ft_name, ['v1', str(w['shadow'])], kind)
if 'extra' in STEPS:
    for n, w in X6.items():
        def piece():
            t = w['tris']
            rep[n] = h.mesh(OUT + 'fbx6/%s.fbx' % n, n, loose, [(0.5, 0.35), (0.2, 0.16), (0.08, 0.07)] if t > 2000 else [(0.4, 0.12)] if t > 600 else [], collision=w['hulls'] > 0, df=w['hulls'] > 0)
            close(n, rep[n], w)
        step('Meshes/' + n, [OUT + 'fbx6/%s.fbx' % n], piece)
        bp = n.replace('SM_', 'BP_', 1)
        step(bp, ['v1'], lambda: h.blueprint(bp, dict(Rock=dict(mesh=unreal.load_asset(F + 'Meshes/' + n), solid=w['hulls'] > 0, draw=0 if w['hulls'] else 20000))))
unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
old = json.load(open(OUT + 'round6_ue.json'))['meshes'] if os.path.exists(OUT + 'round6_ue.json') else {}
h.write_report('round6_ue.json', dict(meshes=dict(old, **rep), new=new, left=left, mb=h.disk_mb(), older_files=len(BEFORE), older_changed=sum(dates().get(k) != v for k, v in BEFORE.items())))
h.log('R6 MB', h.disk_mb(), 'written', len(new), 'LEFT', len(left), left[:6], 'older files unchanged', dates() == BEFORE)
