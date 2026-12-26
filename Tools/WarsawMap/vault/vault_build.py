"""Warsaw vault package: textures, material, instances, meshes, effects, Blueprints from the Blender kit.
    sh cmdlet_dev.sh vault_build.py <log> [textures materials meshes effects blueprints]     (Development editor: it has the C++ classes)
Kit: D:/Blender/.../Environment/WarsawVault (gen_vault.py -> FBX + report.json). Saves only packages in HOME. Doc: Source/Docs/Environment/WarsawVault.md"""
import json
import os
import sys

import unreal

KIT = 'D:/Blender/BlenderProjects/BlenderTanks/CustomMapItems/Environment/WarsawVault/'
HOME = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/Vault'
OUT = 'D:/UE5Projects/RTS_Survival/Saved/Warsaw/vault/'
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
C = lambda r, g, b: unreal.LinearColor(r, g, b, 1.0)
V = lambda x, y, z: unreal.Vector(x, y, z)
LODS = [(1.0, 1.0), (0.55, 0.40), (0.25, 0.15)]


def log(*a):
    unreal.log_warning('VAULTB ' + ' '.join(str(x) for x in a))


def save(asset):
    assert asset.get_path_name().startswith(HOME), asset.get_path_name()
    assert EAL.save_loaded_asset(asset, False), 'save failed ' + asset.get_path_name()


# ------------------------------------------------------------------ textures
TEX = {'Steel_D': 'colour', 'Steel_N': 'normal', 'Grain_D': 'colour', 'Grain_N': 'normal', 'Burlap_D': 'colour', 'Wood_D': 'colour',
       'Concrete_D': 'colour', 'Earth_D': 'colour', 'Spill_D': 'colour', 'Signs_D': 'colour'}


def tex(n):
    return unreal.load_asset('%s/Textures/T_WAR_Vault_%s' % (HOME, n))


def textures():
    for n, kind in TEX.items():
        name = 'T_WAR_Vault_' + n
        t = unreal.AssetImportTask()
        t.filename, t.destination_path, t.destination_name = KIT + 'Textures/' + name + '.png', HOME + '/Textures', name
        t.automated, t.save, t.replace_existing = True, False, True
        TOOLS.import_asset_tasks([t])
        a = tex(n)
        assert a, name
        a.set_editor_property('srgb', kind == 'colour')
        a.set_editor_property('compression_settings', unreal.TextureCompressionSettings.TC_NORMALMAP if kind == 'normal' else unreal.TextureCompressionSettings.TC_DEFAULT)
        a.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == 'normal' else unreal.TextureGroup.TEXTUREGROUP_WORLD)
        save(a)
        log('texture', name)


# ------------------------------------------------------------------ material
NOISE = """struct FEmber
{
	float Hash(float2 P) { return frac(sin(dot(P, float2(12.9898, 78.233))) * 437.585); }
	float Noise(float2 P)
	{
		float2 I = floor(P), F = P - I;
		F = F * F * (3.0 - 2.0 * F);
		return lerp(lerp(Hash(I), Hash(I + float2(1, 0)), F.x), lerp(Hash(I + float2(0, 1)), Hash(I + 1.0), F.x), F.y);
	}
} Em;
"""
LOOK = NOISE + """
// VC: R soot, G paint pick, B dust, A ambient occlusion. BurnLine and Heat come from the silo actor.
float3 Paint = lerp(TintA, TintB, VC.g) * PaintGain;
float3 Col = lerp(Base.rgb, Base.rgb * Paint, Base.a * PaintAmount) * Mul;
Col = lerp(Col, Col * RustCol, RustAmount);
float Wob = (Base.r - 0.45) * 260.0 + 55.0 * sin(LP.x * 0.013 + LP.y * 0.017) + 35.0 * sin(LP.x * 0.031 - LP.y * 0.023);
float Gone = BurnLine + Wob - LP.z;
float On = step(1.0, BurnLine);
float Burnt = saturate(Gone / 160.0) * On;
float Soot = saturate(VC.r * SootAmount);
// Rusty parts of a silo that burnt out: dark grey-brown, rust towards the torn top, so its shape stays readable in the shade.
float Dead = step(1890.0, BurnLine) * RustAmount;
float Top = smoothstep(480.0, 900.0, LP.z + Wob * 0.8) * Dead;
float3 Char = lerp(SootCol, CharCol, Dead);
Col = lerp(Col, Char, Soot);
Col = lerp(Col, Char * (0.8 + 1.4 * Base.r), Burnt * (0.86 - 0.12 * Dead - 0.14 * Top));
Col += float3(0.070, 0.028, 0.014) * Top * smoothstep(0.2, 0.5, Base.r);
Col = lerp(Col, DustCol, saturate(VC.b * DustAmount) * (1.0 - Burnt * 0.8));
if (EmberAmount > 0.001)
{
	// grey ash on the charred grain
	float Ash = Em.Noise(LP.xy / 52.0 + float2(3, 7)) * 0.45 + Em.Noise(LP.xy / 13.0) * 0.30 + Em.Noise(LP.xy / 4.5 + float2(2, 0)) * 0.25;
	Col = lerp(Col, float3(0.095, 0.089, 0.082), smoothstep(0.40, 0.80, Ash) * 0.6 * EmberAmount);
}
return Col * lerp(0.35, 1.0, VC.a);
"""
GLOW = NOISE + """
float Wob = (Base.r - 0.45) * 260.0 + 55.0 * sin(LP.x * 0.013 + LP.y * 0.017) + 35.0 * sin(LP.x * 0.031 - LP.y * 0.023);
float Gone = BurnLine + Wob - LP.z;
float On = step(1.0, BurnLine) * (1.0 - step(1890.0, BurnLine));
float Rim = exp(-pow((Gone - 45.0) / 55.0, 2.0)) * On;
float Breath = 0.8 + 0.2 * sin(T * 2.3 + LP.x * 0.02 + LP.z * 0.01) * sin(T * 0.9 + LP.y * 0.02);
float3 Lit = 0;
if (EmberAmount > 0.001)
{
	// Charred grain: a few patches of fine, broken embers near the rim and the foot of the heap, never a closed net (SM_WAR_Silo_Burnt pours out along +X).
	// The noise is computed, not taken from the texture: its mips would be grey at the player's zoom.
	float2 Q = LP.xy;
	Q.x += 5.0 * sin(Q.y * 0.13 + 1.3);
	Q.y += 5.0 * sin(Q.x * 0.117 + 0.4);
	float2 Cell = floor(Q / 34.0), In = Q / 34.0 - Cell;
	float D1 = 9.0, D2 = 9.0;
	for (int A = -1; A <= 1; A++)
	{
		for (int B = -1; B <= 1; B++)
		{
			float2 N = float2(A, B), C = Cell + N;
			float2 H = float2(Em.Hash(C), frac(sin(dot(C, float2(39.346, 11.135))) * 437.585));
			float D = length(N + H - In);
			if (D < D1) { D2 = D1; D1 = D; }
			else { D2 = min(D2, D); }
		}
	}
	float Fine = 0.44 + 0.62 * (Em.Noise(Q / 8.0) * 0.6 + Em.Noise(Q / 3.7 + float2(9, 4)) * 0.4 - 0.5);
	float Out = saturate((LP.x - 285.0) / 600.0);
	float Side = abs(LP.y) / (145.0 + 290.0 * pow(max(Out, 0.0001), 0.8));
	float Zone = LP.x > 285.0 ? smoothstep(0.50, 0.92, max(Side, Out)) : 0.35;
	float Patch = smoothstep(0.47, 0.66, Em.Noise(Q / 105.0 + float2(5.3, 1.7)) * 0.75 + Em.Noise(Q / 33.0) * 0.25) * Zone;
	float Seam = D2 - D1 + (0.44 - Fine) * 0.55;
	float Crack = (1.0 - smoothstep(-0.02, 0.13, Seam)) * Patch;
	Lit = float3(1.0, 0.085, 0.012) * (Crack + smoothstep(0.47, 0.68, Fine) * Patch) * 1.5 * EmberAmount;
}
return (EmberCol * Rim * 7.0 * (1.0 - EmberAmount) + Lit) * Heat * Breath + float3(1.0, 0.42, 0.07) * LampGlow;
"""


def master():
    path = HOME + '/Materials/M_WAR_Vault'
    if EAL.does_asset_exist(path):
        m = unreal.load_asset(path)
        MEL.delete_all_material_expressions(m)
    else:
        m = TOOLS.create_asset('M_WAR_Vault', HOME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('two_sided', False)
    X = lambda cls, x, y: MEL.create_material_expression(m, getattr(unreal, 'MaterialExpression' + cls), x, y)

    def link(a, out, b, pin):
        assert MEL.connect_material_expressions(a, out, b, pin), (a.get_name(), out, b.get_name(), pin)

    def scalar(n, v, y, cpd=None):
        e = X('ScalarParameter', -1100, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', v)
        if cpd is not None:
            e.set_editor_property('use_custom_primitive_data', True)
            e.set_editor_property('primitive_data_index', cpd)
        return e

    def vector(n, v, y):
        e = X('VectorParameter', -1100, y)
        e.set_editor_property('parameter_name', n)
        e.set_editor_property('default_value', C(*v))
        return e
    bt = X('TextureSampleParameter2D', -1500, -200)
    bt.set_editor_property('parameter_name', 'BaseTex')
    bt.set_editor_property('texture', tex('Steel_D'))
    nt = X('TextureSampleParameter2D', -1500, 1500)
    nt.set_editor_property('parameter_name', 'NormalTex')
    nt.set_editor_property('texture', tex('Steel_N'))
    nt.set_editor_property('sampler_type', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    vc, lp, time = X('VertexColor', -1500, 100), X('LocalPosition', -1500, 350), X('Time', -1500, 500)
    base4 = X('AppendVector', -1250, -200)
    link(bt, 'RGB', base4, 'A')
    link(bt, 'A', base4, 'B')
    vc4 = X('AppendVector', -1250, 100)
    link(vc, '', vc4, 'A')
    link(vc, 'A', vc4, 'B')
    P = dict(BurnLine=scalar('BurnLine', 0.0, 0, 0), Heat=scalar('Heat', 0.0, 80, 1), PaintAmount=scalar('PaintAmount', 0.0, 160), PaintGain=scalar('PaintGain', 1.9, 240),
             SootAmount=scalar('SootAmount', 1.0, 320), DustAmount=scalar('DustAmount', 0.4, 400), EmberAmount=scalar('EmberAmount', 0.0, 480),
             RustAmount=scalar('RustAmount', 0.0, 560), LampGlow=scalar('LampGlow', 0.0, 2480), TintA=vector('TintA', (0.50, 0.33, 0.135), 660), TintB=vector('TintB', (0.135, 0.17, 0.12), 860),
             Mul=vector('Mul', (1, 1, 1), 1060), RustCol=vector('RustCol', (0.24, 0.13, 0.085), 1260), SootCol=vector('SootCol', (0.018, 0.016, 0.014), 1460), CharCol=vector('CharCol', (0.034, 0.029, 0.0245), 2560),
             DustCol=vector('DustCol', (0.23, 0.19, 0.13), 1660), EmberCol=vector('EmberCol', (1.0, 0.16, 0.02), 1860), Base=base4, VC=vc4, LP=lp, T=time)

    def custom(code, pins, y, desc):
        e = X('Custom', -500, y)
        e.set_editor_property('code', code)
        e.set_editor_property('description', desc)
        e.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT3)
        ins = []
        for p in pins:
            i = unreal.CustomInput()
            i.set_editor_property('input_name', p)
            ins.append(i)
        e.set_editor_property('inputs', ins)
        for p in pins:
            link(P[p], '', e, p)
        return e
    look = custom(LOOK, ['Base', 'VC', 'LP', 'BurnLine', 'PaintAmount', 'PaintGain', 'SootAmount', 'DustAmount', 'RustAmount', 'TintA', 'TintB', 'Mul', 'RustCol', 'SootCol', 'DustCol', 'CharCol', 'EmberAmount'], 0, 'vault paint, soot and burn line')
    glow = custom(GLOW, ['Base', 'LP', 'BurnLine', 'Heat', 'EmberAmount', 'EmberCol', 'T', 'LampGlow'], 500, 'ember rim and glowing grain')
    MP = unreal.MaterialProperty
    assert MEL.connect_material_property(look, '', MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(glow, '', MP.MP_EMISSIVE_COLOR)
    r0, r1 = scalar('RoughnessBare', 0.85, 2060), scalar('RoughnessPaint', 0.62, 2140)
    lerp = X('LinearInterpolate', -500, 1000)
    link(r0, '', lerp, 'A')
    link(r1, '', lerp, 'B')
    link(bt, 'A', lerp, 'Alpha')
    assert MEL.connect_material_property(lerp, '', MP.MP_ROUGHNESS)
    sp = scalar('Specular', 0.3, 2220)
    assert MEL.connect_material_property(sp, '', MP.MP_SPECULAR)
    assert MEL.connect_material_property(vc, 'A', MP.MP_AMBIENT_OCCLUSION)
    flat = X('Constant3Vector', -1100, 2320)
    flat.set_editor_property('constant', C(0, 0, 1))
    nl, na = X('LinearInterpolate', -500, 1400), scalar('NormalAmount', 1.0, 2400)
    link(flat, '', nl, 'A')
    link(nt, 'RGB', nl, 'B')
    link(na, '', nl, 'Alpha')
    assert MEL.connect_material_property(nl, '', MP.MP_NORMAL)
    # only instances with a masked blend mode use this: the last centimetres above the ground end in a ragged line
    cut = X('Custom', -500, 1700)
    cut.set_editor_property('code', 'return LP.z - 1.5 - 9.0 * saturate((Base.a - 0.36) * 3.6);')
    cut.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    pins = []
    for q in ('LP', 'Base'):
        i = unreal.CustomInput()
        i.set_editor_property('input_name', q)
        pins.append(i)
    cut.set_editor_property('inputs', pins)
    link(lp, '', cut, 'LP')
    link(base4, '', cut, 'Base')
    assert MEL.connect_material_property(cut, '', MP.MP_OPACITY_MASK)
    MEL.set_material_usage(m, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)
    MEL.recompile_material(m)
    save(m)
    return m


def spill_master():
    """Deferred decal: one cell of the 2x2 grain atlas."""
    path = HOME + '/Materials/M_WAR_VaultSpill'
    if EAL.does_asset_exist(path):
        m = unreal.load_asset(path)
        MEL.delete_all_material_expressions(m)
    else:
        m = TOOLS.create_asset('M_WAR_VaultSpill', HOME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    m.set_editor_property('material_domain', unreal.MaterialDomain.MD_DEFERRED_DECAL)
    m.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    X = lambda cls, x, y: MEL.create_material_expression(m, getattr(unreal, 'MaterialExpression' + cls), x, y)
    uv, cell = X('TextureCoordinate', -1000, 0), X('ScalarParameter', -1000, 150)
    cell.set_editor_property('parameter_name', 'Cell')
    cu = X('Custom', -700, 50)
    cu.set_editor_property('code', 'return (saturate(UV) * 0.98 + 0.01 + float2(fmod(Cell, 2.0), floor(Cell / 2.0))) * 0.5;')
    cu.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    ins = []
    for p in ('UV', 'Cell'):
        i = unreal.CustomInput()
        i.set_editor_property('input_name', p)
        ins.append(i)
    cu.set_editor_property('inputs', ins)
    t = X('TextureSample', -400, 0)
    t.set_editor_property('texture', tex('Spill_D'))
    op, mu, ro = X('ScalarParameter', -400, 300), X('Multiply', -100, 200), X('Constant', -100, 350)
    op.set_editor_property('parameter_name', 'Opacity')
    op.set_editor_property('default_value', 1.0)
    ro.set_editor_property('r', 0.9)
    for a, o, b, p in ((uv, '', cu, 'UV'), (cell, '', cu, 'Cell'), (cu, '', t, 'UVs'), (t, 'A', mu, 'A'), (op, '', mu, 'B')):
        assert MEL.connect_material_expressions(a, o, b, p), (p,)
    MP = unreal.MaterialProperty
    assert MEL.connect_material_property(t, 'RGB', MP.MP_BASE_COLOR)
    assert MEL.connect_material_property(mu, '', MP.MP_OPACITY)
    assert MEL.connect_material_property(ro, '', MP.MP_ROUGHNESS)
    MEL.recompile_material(m)
    save(m)
    return m


# slot -> (base texture, normal texture or None, scalars, vectors)
MI = {
    'Steel': ('Steel_D', 'Steel_N', dict(PaintAmount=1.0), {}),
    'Rust': ('Steel_D', 'Steel_N', dict(RustAmount=1.0, RoughnessPaint=0.8, DustAmount=0.2), {}),
    'Concrete': ('Concrete_D', None, dict(RoughnessPaint=0.9), {}),
    'Wood': ('Wood_D', None, dict(RoughnessPaint=0.88), {}),
    'Earth': ('Earth_D', None, dict(RoughnessPaint=0.95, DustAmount=0.1), {}),
    'Burlap': ('Burlap_D', None, dict(RoughnessPaint=0.95, DustAmount=0.15), {}),
    'Grain': ('Grain_D', 'Grain_N', dict(RoughnessPaint=0.85, DustAmount=0.05, SootAmount=0.6), {}),
    'Ember': ('Grain_D', 'Grain_N', dict(EmberAmount=1.0, SootAmount=1.0, DustAmount=0.0), dict(Mul=(0.085, 0.072, 0.066))),
    'Signs': ('Signs_D', None, dict(RoughnessPaint=0.6, DustAmount=0.15, SootAmount=0.8), {}),
    'Lamp': ('Concrete_D', None, dict(LampGlow=16.0, DustAmount=0.0), dict(Mul=(1.0, 0.45, 0.1))),
    'Glass': ('Concrete_D', None, dict(RoughnessPaint=0.22, RoughnessBare=0.3, Specular=0.5, DustAmount=0.25), dict(Mul=(0.05, 0.065, 0.07))),
}


def instance(name, parent):
    path = HOME + '/Materials/' + name
    if EAL.does_asset_exist(path):
        mi = unreal.load_asset(path)
        MEL.clear_all_material_instance_parameters(mi)
    else:
        mi = TOOLS.create_asset(name, HOME + '/Materials', unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, parent)
    return mi


def materials():
    m = master()
    for n, (b, nrm, sca, vec) in MI.items():
        mi = instance('MI_WAR_Vault_' + n, m)
        MEL.set_material_instance_texture_parameter_value(mi, 'BaseTex', tex(b))
        if nrm:
            MEL.set_material_instance_texture_parameter_value(mi, 'NormalTex', tex(nrm))
        else:
            MEL.set_material_instance_scalar_parameter_value(mi, 'NormalAmount', 0.0)
        for k, v in sca.items():
            MEL.set_material_instance_scalar_parameter_value(mi, k, v)
        for k, v in vec.items():
            MEL.set_material_instance_vector_parameter_value(mi, k, C(*v))
        if n == 'Earth':
            o = mi.get_editor_property('base_property_overrides')
            o.set_editor_property('override_blend_mode', True)
            o.set_editor_property('blend_mode', unreal.BlendMode.BLEND_MASKED)
            mi.set_editor_property('base_property_overrides', o)
        MEL.update_material_instance(mi)
        save(mi)
    d = spill_master()
    for i, n in enumerate(('Fan', 'Streak', 'Scatter', 'Scorch')):
        mi = instance('MI_WAR_Spill_' + n, d)
        MEL.set_material_instance_scalar_parameter_value(mi, 'Cell', float(i))
        save(mi)
    log('materials done')


# ------------------------------------------------------------------ meshes
def meshes(only=None):
    rep = json.load(open(KIT + 'report.json'))
    names = [n for n in rep if not only or n in only]
    unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 0')
    bad = {}
    try:
        for name in names:
            path = HOME + '/Meshes/' + name
            ui = unreal.FbxImportUI()
            for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                             mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
                ui.set_editor_property(k, v)
            targets = [ui.get_editor_property('static_mesh_import_data')]
            if EAL.does_asset_exist(path):
                targets.append(unreal.load_asset(path).get_editor_property('asset_import_data'))
            for t in targets:
                for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False,
                                 normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                                 vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
                    t.set_editor_property(k, v)
            task = unreal.AssetImportTask()
            task.filename, task.destination_path, task.destination_name = KIT + 'FBX/' + name + '.fbx', HOME + '/Meshes', name
            task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
            TOOLS.import_asset_tasks([task])
    finally:
        unreal.SystemLibrary.execute_console_command(None, 'Interchange.FeatureFlags.Import.FBX 1')
    for name in names:
        mesh, k = unreal.load_asset(HOME + '/Meshes/' + name), rep[name]
        assert mesh, name
        slots = [str(s.get_editor_property('material_slot_name')) for s in mesh.get_editor_property('static_materials')]
        for i, s in enumerate(slots):
            mi = unreal.load_asset(HOME + '/Materials/MI_WAR_Vault_' + s.replace('WAR_VLT_', ''))
            assert mi, s
            mesh.set_material(i, mi)
        mesh.set_editor_property('light_map_coordinate_index', 1)
        mesh.set_editor_property('light_map_resolution', 64)
        if k['tris'] > 400:
            o = unreal.StaticMeshReductionOptions()
            o.set_editor_property('auto_compute_lod_screen_size', False)
            o.set_editor_property('reduction_settings', [unreal.StaticMeshReductionSettings(percent_triangles=a, screen_size=b) for a, b in LODS])
            SMS.set_lods(mesh, o)
        mesh.modify()
        save(mesh)
        box, body = mesh.get_bounding_box(), mesh.get_editor_property('body_setup')
        hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
        err = max(abs(a - b) for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), k['lo'] + k['hi']))
        tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
        ok = err < 3 and hulls == k['hulls'] and SMS.has_vertex_colors(mesh) and tris[0] >= k['tris'] * 0.95 and slots == k['slots']
        log('mesh', name, 'hulls %d/%d' % (hulls, k['hulls']), 'err %.1f' % err, 'tris', tris, 'ok' if ok else 'BAD', '' if ok else (slots, k['slots']))
        if not ok:
            bad[name] = (err, hulls, tris)
    log('meshes done, bad:', bad)


# ------------------------------------------------------------------ effects: copies, so that a retuned Paris does not change Warsaw
PAR = '/Game/RTS_Survival/Blueprints/Environment/Paris/Atmosphere/NS_ParisAtmo_'      # only its fire sound settings are used
ATM = '/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere/NS_WAR_ATM_'
FX = dict(Column='Column_Big', ColumnThin='Column_Thin')
VFX = HOME + '/Effects/NS_WAR_Vault_'


def effects():
    """Living City's smoke columns, used as they are, and the vault's own flames, dust and blast (vault_fx.py)."""
    for n in FX:
        log('effect', n, '<-', need(own(n)).get_path_name())
    import vault_fx
    vault_fx.build(HOME, OUT, log)


def drop_old_effects():
    """Deletes my first four copies of the Paris fires, and only when old_effect_users.py found no user in any file on disk (its answer: old_effects_free.txt)."""
    proof = OUT + 'old_effects_free.txt'
    if not os.path.exists(proof):
        log('old effects stay: no proof that nothing uses them')
        return
    unreal.AssetRegistryHelpers.get_asset_registry().search_all_assets(True)
    for n in ('Flames', 'Column', 'ColumnThin', 'Smoulder'):
        path = HOME + '/Effects/NS_WAR_Vault_' + n
        if EAL.does_asset_exist(path):
            users = [str(u) for u in EAL.find_package_referencers_for_asset(path, False)]
            log('old effect', n, 'users', users, 'deleted', not users and EAL.delete_asset(path))


# ------------------------------------------------------------------ Blueprints (assets and numbers only; the logic is C++)
SND = '/Game/RTS_Survival/Sounds/Explosions/'
DUST, BLAST, GROUND = VFX + 'GroundDust', VFX + 'Blast', '/Game/BigExplosions/Niagara/NS_Ground_1'
S_HUGE, S_TANK = SND + 'Debris/CityLarge/Cue_RTSDebris_HugeExplosion', SND + 'TankExplosion/Cue_TankExplosionLarge'
S_LARGE, S_MED = SND + 'General_Large/Cue_Explosion_GeneralLarge', SND + 'General_Medium/Cue_Explosion_GeneralMedium'
S_SWITCH = '/Game/RTS_Survival/Sounds/Crane/Cue_Crane_AO'
S_ROOF = '/Game/RTS_Survival/Sounds/DestructionAndCollapse/CollapsingMetal/TowerCollapse/Cue_MetalResource_TowerCollase_Main'
S_COOK = '/Game/RTS_Survival/Sounds/CookOff/Cue_AmmoCookOff_MGGurt'
S_FIRE = '/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_BusFire'
A_FIRE, C_FIRE = PAR[:-len('NS_ParisAtmo_')] + 'Att_ParisAtmo_Fire', PAR[:-len('NS_ParisAtmo_')] + 'SC_ParisAtmo_Fire'
A_COL, C_COL = '/Game/RTS_Survival/Sounds/Settings/Collapse/Att_Collapse', '/Game/RTS_Survival/Sounds/Settings/Collapse/SC_Collapse'


def need(path):
    a = unreal.load_asset(path)
    assert a, 'missing ' + path
    return a


def fx(system=None, sound=None, at=(0, 0, 0), scale=1.0, delay=0.0):
    e = unreal.WarsawPropEffect()
    if system:
        e.set_editor_property('system', need(system))
    if sound:
        e.set_editor_property('sound', need(sound))
    e.set_editor_property('offset', V(*at))
    e.set_editor_property('scale', scale)
    e.set_editor_property('delay', delay)
    return e


def nav(x0, x1, y0, y1, h=300.0, yaw=0.0):
    b = unreal.WarsawNavBlock()
    b.set_editor_property('center', V((x0 + x1) / 2, (y0 + y1) / 2, h / 2 - 50))
    b.set_editor_property('half_size', V((x1 - x0) / 2, (y1 - y0) / 2, h / 2 + 50))
    b.set_editor_property('yaw', yaw)
    return b


def mesh(n):
    return need(HOME + '/Meshes/' + n)


def own(n):
    return ATM + FX[n]


def blueprint(name, parent, values):
    path = HOME + '/' + name
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property('parent_class', parent)
        bp = TOOLS.create_asset(name, HOME, unreal.Blueprint, f)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for k, v in values.items():
        cdo.set_editor_property(k, v)
    if 'scorch_material' in values:      # the scorch lies on the ground only; thrown earth, sleepers and rails keep their own colour on top of it
        cdo.get_editor_property('wreck_mesh').set_editor_property('receives_decals', False)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    if 'scorch_material' in values:
        log('wreck takes decals:', cdo.get_editor_property('wreck_mesh').get_editor_property('receives_decals'))
    log('blueprint', name, {k: (len(cdo.get_editor_property(k)) if isinstance(v, list) else cdo.get_editor_property(k)) for k, v in values.items() if not k.endswith('attenuation')})


def decal_blueprint(name, material, size):
    path = HOME + '/' + name
    if EAL.does_asset_exist(path):
        bp = unreal.load_asset(path)
    else:
        f = unreal.BlueprintFactory()
        f.set_editor_property('parent_class', unreal.DecalActor)
        bp = TOOLS.create_asset(name, HOME, unreal.Blueprint, f)
    d = unreal.get_default_object(bp.generated_class()).get_editor_property('decal')
    d.set_editor_property('decal_material', need(HOME + '/Materials/' + material))
    d.set_editor_property('decal_size', V(120.0, size, size))
    d.set_editor_property('fade_screen_size', 0.004)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    log('decal', name, unreal.get_default_object(bp.generated_class()).get_editor_property('decal').get_editor_property('decal_material'))


def stack(whole, wreck, health, half, height=1.0, burst=True):
    """Sacks, crates, heaps: a few hits or a tank flatten them."""
    return dict(whole_asset=mesh(whole), wreck_asset=mesh(wreck) if wreck else None, health=health, is_crushed_by_tanks=True, nav_blocks=[],
                blasts=[fx(DUST, None, (0, 0, 20), 0.22)] if burst else [], blast_attenuation=need(A_COL), blast_concurrency=need(C_COL),
                aim_offset_points=[V(0, 0, 60 * height), V(0, half, 50 * height), V(0, -half, 50 * height)])


def blueprints():
    blueprint('BP_WAR_VaultBase', unreal.WarsawVaultBase, dict(
        vault_asset=mesh('SM_WAR_VaultBase'), nav_blocks=[nav(-1185, 1185, -1185, 1185), nav(-1430, -1150, -1060, -600)]))
    fire = VFX + 'FireGround'
    blueprint('BP_WAR_Silo', unreal.WarsawSilo, dict(
        whole_asset=mesh('SM_WAR_Silo'), roof_asset=mesh('SM_WAR_Silo_Roof'), spout_asset=mesh('SM_WAR_Silo_Spout'), burnt_asset=mesh('SM_WAR_Silo_Burnt'),
        number_assets=[mesh('SM_WAR_Silo_Number_%d' % k) for k in (1, 2, 3, 4)], burn_seconds=30.0,
        fire_loops=[fx(VFX + 'FireLow'), fx(own('Column'), None, (0, 0, 1500), 1.5, 0.04), fx(VFX + 'FireMid', None, (0, 0, 0), 1.0, 0.35),
                    fx(VFX + 'FireHigh', None, (0, 0, 0), 1.0, 0.6), fx(VFX + 'FireRoof', None, (0, 0, 0), 1.0, 0.8)],
        smoulder_loops=[fx(VFX + 'FireWisp'), fx(VFX + 'FireEmber')],
        ignite_effect=fx(BLAST, S_MED, (430, 0, 200), 0.6),
        collapse_effects=[fx(VFX + 'RoofDust', S_HUGE), fx(VFX + 'CollapseSmoke'), fx(DUST, S_ROOF, (620, 0, 40), 0.7)],
        fire_sound=need(S_FIRE), fire_attenuation=need(A_FIRE), fire_concurrency=need(C_FIRE), collapse_attenuation=need(A_COL), collapse_concurrency=need(C_COL)))
    blueprint('BP_WAR_WeighStation', unreal.WarsawWeighStation, dict(
        base_asset=mesh('SM_WAR_Weigh_Base'), harvest_asset=mesh('SM_WAR_Weigh_Harvest'), captured_asset=mesh('SM_WAR_Weigh_Captured'),
        barrier_asset=mesh('SM_WAR_Weigh_Barrier'), arm_asset=mesh('SM_WAR_Weigh_Arm'), south_lamps_asset=mesh('SM_WAR_Weigh_LampsSouth'),
        river_lamps_asset=mesh('SM_WAR_Weigh_LampsRiver'), barrier_hinge=V(-730, -10, 118), south_arm_pivot=V(536, -140, 820), river_arm_pivot=V(536, -140, 640),
        nav_blocks=[nav(-360, 100, -440, -40), nav(140, 560, -990, -430), nav(515, 605, -185, -95)],
        switch_effect=fx(None, S_SWITCH), switch_attenuation=need(A_COL), switch_concurrency=need(C_COL)))
    blueprint('BP_WAR_AmmoDump', unreal.WarsawDemolitionTarget, dict(
        whole_asset=mesh('SM_WAR_AmmoDump'), wreck_asset=mesh('SM_WAR_AmmoDump_Destroyed'), health=2600.0, damage_reduction=8.0, swap_delay=1.55,
        nav_blocks=[nav(-680, 780, -780, 780)], blast_radius=1500.0, blast_damage=420.0, blast_attenuation=need(A_COL), blast_concurrency=need(C_COL),
        blasts=[fx(BLAST, S_MED, (-440, -220, 80), 1.0, 0.0), fx(BLAST, S_MED, (150, 320, 60), 1.1, 0.45), fx(BLAST, S_LARGE, (120, -260, 150), 1.4, 0.95),
                fx(GROUND, S_HUGE, (80, 0, 40), 1.0, 1.4), fx(DUST, S_TANK, (80, 0, 40), 1.5, 1.5), fx(BLAST, S_COOK, (420, 420, 100), 1.0, 2.3),
                fx(BLAST, S_MED, (-520, 180, 60), 0.8, 3.1), fx(BLAST, S_MED, (300, -480, 80), 0.9, 4.4)],
        wreck_loops=[fx(own('Column'), None, (80, 0, 60), 1.2), fx(fire, None, (150, 230, 30), 1.2), fx(fire, None, (-440, -220, 30), 0.9)],
        scorch_material=need(HOME + '/Materials/MI_WAR_Spill_Scorch'), scorch_center=V(40, 0, 0), scorch_half_size=unreal.Vector2D(1650, 1650),
        aim_offset_points=[V(100, 0, 250), V(100, 250, 200), V(100, -250, 200)]))
    blueprint('BP_WAR_RailJunction', unreal.WarsawDemolitionTarget, dict(
        whole_asset=mesh('SM_WAR_Junction'), wreck_asset=mesh('SM_WAR_Junction_Destroyed'), health=1400.0, damage_reduction=6.0, swap_delay=0.35,
        nav_blocks=[nav(-330, 230, 250, 650)], blast_attenuation=need(A_COL), blast_concurrency=need(C_COL),
        blasts=[fx(GROUND, S_LARGE, (-500, -317, 20), 0.55, 0.0), fx(DUST, S_HUGE, (-50, 450, 60), 0.9, 0.3), fx(BLAST, S_MED, (300, -377, 30), 0.7, 0.7)],
        wreck_loops=[fx(own('ColumnThin'), None, (-50, 450, 90), 1.3), fx(fire, None, (-30, 430, 95), 0.8)],
        scorch_material=need(HOME + '/Materials/MI_WAR_Spill_Scorch'), scorch_center=V(-500, -300, 0), scorch_half_size=unreal.Vector2D(1050, 1050),
        aim_offset_points=[V(-50, 450, 260), V(-250, 450, 200), V(150, 450, 200)]))
    blueprint('BP_WAR_SackPile', unreal.WarsawDemolitionTarget, stack('SM_WAR_SackPile', 'SM_WAR_SackBurst', 180.0, 80))
    blueprint('BP_WAR_SackWall', unreal.WarsawDemolitionTarget, stack('SM_WAR_SackWall', 'SM_WAR_SackBurst', 260.0, 120))
    blueprint('BP_WAR_SeedPallet', unreal.WarsawDemolitionTarget, stack('SM_WAR_SeedPallet', 'SM_WAR_SackBurst', 180.0, 80))
    blueprint('BP_WAR_GrainCrate', unreal.WarsawDemolitionTarget, stack('SM_WAR_GrainCrate', 'SM_WAR_GrainHeap_S', 80.0, 40, 0.7))
    blueprint('BP_WAR_GrainCrateOpen', unreal.WarsawDemolitionTarget, stack('SM_WAR_GrainCrateOpen', 'SM_WAR_GrainHeap_S', 80.0, 40, 0.7))
    blueprint('BP_WAR_GrainHeap_L', unreal.WarsawDemolitionTarget, stack('SM_WAR_GrainHeap_L', 'SM_WAR_GrainHeap_M', 400.0, 120))
    blueprint('BP_WAR_GrainHeap_M', unreal.WarsawDemolitionTarget, stack('SM_WAR_GrainHeap_M', 'SM_WAR_GrainHeap_S', 250.0, 80, 0.7))
    for n, size in (('Fan', 330.0), ('Streak', 300.0), ('Scatter', 260.0), ('Scorch', 900.0)):
        decal_blueprint('BP_WAR_Spill_' + n, 'MI_WAR_Spill_' + n, size)
    lay = json.load(open(OUT + 'rails.json'))
    lines = []
    for pts in lay['lines']:
        ln = unreal.WarsawRailLine()
        ln.set_editor_property('points', [V(*p) for p in pts])
        lines.append(ln)
    blueprint('BP_WAR_RailTracks', unreal.WarsawRailTracks, dict(piece_asset=mesh('SM_WAR_RailTrack'), piece_length=600.0, lines=lines))


STEPS = dict(textures=textures, materials=materials, meshes=meshes, effects=effects, blueprints=blueprints, cleanup=drop_old_effects)
if __name__ == '__main__':
    want = [a for a in sys.argv[1:] if a in STEPS] or list(STEPS)
    for s in want:
        log('step', s)
        STEPS[s]()
    log('ALL DONE', want)
