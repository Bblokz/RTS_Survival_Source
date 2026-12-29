"""Shared Unreal helpers of the package heath (python commandlet): textures, meshes, instances. Creates and changes only assets under HOME."""
import hashlib
import json
import os

import unreal

HOME = '/Game/RTS_Survival/Blueprints/Environment/Velbert/Heath'
OUT = 'V:/RR_Velbert/heath/'
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
mel = unreal.MaterialEditingLibrary
RVT_ENV, RVT_HEIGHT = '/Game/RTS_Survival/Meshes/RVTs/RVT_Environment', '/Game/RTS_Survival/Meshes/RVTs/RVT_Height'
NOISE = '/Game/RTS_Survival/Textures/Noise/T_RTS_PackedNoise'
failures = []


def log(*a):
    unreal.log_warning('HEATH ' + ' '.join(str(x) for x in a))


def fail(*a):
    failures.append(' '.join(str(x) for x in a))
    log('PROBLEM', *a)


def save(o):
    if not o.get_path_name().startswith(HOME):
        raise RuntimeError('not mine: ' + o.get_path_name())
    o.modify()
    if not unreal.EditorLoadingAndSavingUtils.save_packages([o.get_outermost()], False):
        fail('save', o.get_path_name())


STATE = OUT + 'import_state.json'                       # asset -> hash of the source file that is on disk in Content


def _state():
    return json.load(open(STATE)) if os.path.exists(STATE) else {}


def disk(asset):
    return unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir()) + asset[6:] + '.uasset'


def todo(asset, *sources):
    """None = up to date. 'held' = another process has the file open (a test on the map): do not touch it now. Else the hash to give to done()."""
    x = hashlib.sha1()
    for q in sources:
        x.update(open(q, 'rb').read() if os.path.exists(q) else q.encode())
    d = disk(asset)
    if os.path.exists(d):
        if _state().get(asset) == x.hexdigest():
            return None
        try:
            open(d, 'r+b').close()
        except OSError:
            return 'held'
    return x.hexdigest()


def done(asset, key, since):
    """Notes an asset as up to date, if its file was really written after `since`."""
    if not os.path.exists(disk(asset)) or os.path.getmtime(disk(asset)) < since:
        fail('not written', asset)
        return
    q = _state()
    q[asset] = key
    json.dump(q, open(STATE, 'w'), indent=0)


def texture(png, name, kind, folder=None, size=None):
    t = unreal.AssetImportTask()
    for k, v in dict(filename=png, destination_path=folder or HOME + '/Textures', destination_name=name, automated=True, replace_existing=True, save=False).items():
        t.set_editor_property(k, v)
    TOOLS.import_asset_tasks([t])
    x = unreal.load_asset((folder or HOME + '/Textures') + '/' + name)
    C = unreal.TextureCompressionSettings
    x.set_editor_property('srgb', kind == 'BC')
    x.set_editor_property('compression_settings', {'BC': C.TC_DEFAULT, 'N': C.TC_NORMALMAP, 'ORM': C.TC_MASKS}[kind])
    if kind == 'N':
        x.set_editor_property('flip_green_channel', False)
    x.set_editor_property('lod_group', unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == 'N' else unreal.TextureGroup.TEXTUREGROUP_WORLD)
    if size:
        x.set_editor_property('max_texture_size', size)
    save(x)
    return x


def set_lods(m, lods):
    """lods: [(share of the triangles, screen size)] beyond LOD 0."""
    o = unreal.StaticMeshReductionOptions()
    o.auto_compute_lod_screen_size = False
    r = []
    for share, screen in [(1.0, 1.0)] + list(lods):
        s = unreal.StaticMeshReductionSettings()
        s.percent_triangles, s.screen_size = share, screen
        r.append(s)
    o.reduction_settings = r
    SMS.set_lods(m, o)


def mesh(fbx, name, mats, lods=(), folder=None, nav=True, collision=True, df=True, profile='GroundNoBuilding'):
    """mats: {slot name: material}. lods: [(share, screen size)] beyond LOD 0."""
    folder = folder or HOME + '/Meshes'
    p = folder + '/' + name
    if EAL.does_asset_exist(p):
        EAL.delete_asset(p)                                 # my own mesh: a reimport would keep old settings
    ui = unreal.FbxImportUI()
    for k, v in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(k, v)
    d = ui.get_editor_property('static_mesh_import_data')
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, build_nanite=False, remove_degenerates=True,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        d.set_editor_property(k, v)
    t = unreal.AssetImportTask()
    for k, v in dict(filename=fbx, destination_path=folder, destination_name=name, automated=True, save=False, replace_existing=True, options=ui).items():
        t.set_editor_property(k, v)
    TOOLS.import_asset_tasks([t])
    m = unreal.load_asset(p)
    if not isinstance(m, unreal.StaticMesh):
        fail('import', name)
        return None
    ns = m.get_editor_property('nanite_settings')
    ns.enabled = False
    m.set_editor_property('nanite_settings', ns)
    b = SMS.get_lod_build_settings(m, 0)
    b.set_editor_property('generate_lightmap_u_vs', False)
    b.set_editor_property('recompute_normals', False)
    b.set_editor_property('recompute_tangents', True)
    b.set_editor_property('use_mikk_t_space', True)
    b.set_editor_property('distance_field_resolution_scale', 1.0 if df else 0.0)
    SMS.set_lod_build_settings(m, 0, b)
    if lods:
        set_lods(m, lods)
    slots = [str(s.get_editor_property('material_slot_name')) for s in m.static_materials]
    for i, s in enumerate(slots):
        k = next((q for q in mats if s.startswith(q)), None)
        if k is None:
            fail('slot', name, s)
        else:
            m.set_material(i, mats[k])
    if not collision:
        SMS.remove_collisions(m)
    body = m.get_editor_property('body_setup')
    if body:
        body.set_editor_property('collision_trace_flag', unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        inst = body.get_editor_property('default_instance')
        inst.set_editor_property('collision_profile_name', profile if collision else 'NoCollision')
        body.set_editor_property('default_instance', inst)
    save(m)
    hulls = len(body.get_editor_property('agg_geom').get_editor_property('convex_elems')) if body else 0
    x = m.get_bounding_box()
    return dict(tris=[m.get_num_triangles(i) for i in range(m.get_num_lods())], hulls=hulls, slots=slots, min=[round(v, 1) for v in (x.min.x, x.min.y, x.min.z)], max=[round(v, 1) for v in (x.max.x, x.max.y, x.max.z)])


def instance(name, parent, tex=None, scalars=None, vectors=None, folder=None):
    folder = folder or HOME + '/Materials'
    p = folder + '/' + name
    mi = unreal.load_asset(p) if EAL.does_asset_exist(p) else TOOLS.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    for k, v in (tex or {}).items():
        mel.set_material_instance_texture_parameter_value(mi, k, v)          # its return value is not reliable: read back
        if mel.get_material_instance_texture_parameter_value(mi, k) != v:
            fail('param', name, k)
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(mi, k, unreal.LinearColor(*v, 1.0))
    mel.update_material_instance(mi)
    save(mi)
    return mi


def _node(mat, cls, x, y, **props):
    e = mel.create_material_expression(mat, getattr(unreal, 'MaterialExpression' + cls), x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


SHADE = r"""
float turf = saturate(1.0 - VC.a);
float shade = lerp(1.0, VC.r, ShadeStrength);
float3 rock = BC.rgb * RockTint * lerp(HueCool, HueWarm, Macro.g) * lerp(1.0 - MacroAmount, 1.0 + MacroAmount, Macro.r);
rock *= lerp(0.45, 1.0, lerp(1.0, ORM.r, CavityStrength));
float3 wn = normalize(WN);
// iron water: runs down from the coal, long dry
float seep = saturate(VC.b * (Streak.r - 0.30) * 3.2) * SeepAmount;
rock = lerp(rock, lerp(SeepColor, SeepColor * 2.1, saturate(Streak.g)), seep);
// moss in the damp places, dust on every ledge
float moss = saturate((VC.g * 0.55 + Fine.g * 0.5 - 0.46) * 5.0) * MossAmount;
rock = lerp(rock, MossColor * lerp(0.6, 1.5, Fine.r), moss);
float dust = saturate(smoothstep(0.72, 0.97, wn.z) * DustAmount * lerp(0.4, 1.3, Fine.g)) * (1.0 - moss * 0.6);
rock = lerp(rock, DustColor, dust);
// lichen and soot: faces that look at the sky, and on the walls the first metres under the lip, are darker and greyer
float old = max(smoothstep(0.25, 0.75, wn.z) * TopShade, smoothstep(-260.0, -80.0, LZ + (Fine.r - 0.5) * 90.0) * RimShade);
rock = lerp(rock, dot(rock, float3(0.3, 0.6, 0.1)) * float3(0.94, 1.0, 1.04), old * 0.5) * lerp(1.0, 0.40, old);
// turf and foot take the colour of the landscape
float3 ground = lerp(GroundColor * lerp(0.6, 1.4, Fine.r), Ground, GroundFromRVT);
float above = WP.z - GroundZ + (Fine.r - 0.5) * 45.0;
float contact = (1.0 - saturate(above / max(ContactHeight, 1.0))) * ContactStrength;
float g = max(saturate(turf * 1.5 + (Fine.r - 0.5) * turf * (1.0 - turf) * 4.0), contact);
rock = lerp(rock, ground, g);
Normal = normalize(lerp(normalize(lerp(float3(0, 0, 1), NTS, NormalStrength)), float3(0, 0, 1), saturate(g * 0.9 + dust * 0.4)));
Roughness = saturate(lerp(lerp(ORM.g * lerp(1.0, 0.72, seep), 0.95, max(dust, moss)), 0.95, g));
Metallic = ORM.b * (1.0 - g) * (1.0 - max(dust, moss));
AO = lerp(ORM.r, 1.0, g) * lerp(shade, 1.0, contact * 0.5);
// warm cracks (Radixite crust only: GlowAmount 0 elsewhere)
Glow = GlowColor * (GlowAmount * saturate((GlowMask - 0.06) / 0.94) * (1.0 - g) * lerp(0.35, 1.0, Macro.r));
return rock * lerp(1.0, shade, 0.45);
"""
SCALARS = dict(ShadeStrength=0.9, CavityStrength=0.8, MacroAmount=0.16, SeepAmount=0.9, MossAmount=0.75, DustAmount=0.55, GroundFromRVT=0.9, ContactHeight=35.0, ContactStrength=0.9, NormalStrength=1.0, GlowAmount=0.0, TopShade=0.0, RimShade=0.0)
VECTORS = dict(RockTint=(1.0, 0.97, 0.93), HueCool=(0.90, 0.95, 1.02), HueWarm=(1.10, 1.0, 0.88), SeepColor=(0.13, 0.038, 0.010), MossColor=(0.040, 0.045, 0.016), DustColor=(0.21, 0.17, 0.115), GroundColor=(0.075, 0.066, 0.034), GlowColor=(1.0, 0.30, 0.06))


def rock_master(bc, n, orm):
    """M_VEL_Rock: the ore rockwork's idea (ground colour from the RVT, dust, world noise) with metallic and the kit's vertex colours."""
    p = HOME + '/Materials/M_VEL_Rock'
    mat = unreal.load_asset(p) if EAL.does_asset_exist(p) else TOOLS.create_asset('M_VEL_Rock', HOME + '/Materials', unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(8):
        mel.delete_all_material_expressions(mat)
        if mel.get_num_material_expressions(mat) == 0:
            break
    mat.set_editor_property('used_with_instanced_static_meshes', True)
    T, G = unreal.MaterialSamplerType, 'Velbert Rock'

    def C(a, o, b, i):
        if not mel.connect_material_expressions(a, o, b, i):
            fail('wire', a.get_name(), o, b.get_name(), i)

    tx = {}
    for i, (k, t, s) in enumerate((('BC', bc, T.SAMPLERTYPE_COLOR), ('N', n, T.SAMPLERTYPE_NORMAL), ('ORM', orm, T.SAMPLERTYPE_MASKS))):
        tx[k] = _node(mat, 'TextureSampleParameter2D', -1900, -900 + 250 * i, parameter_name=k, texture=t, sampler_type=s, group=G)
    tw = _node(mat, 'Transform', -1600, -640, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    C(tx['N'], 'RGB', tw, '')
    vc, wp = _node(mat, 'VertexColor', -1900, -150), _node(mat, 'WorldPosition', -2500, 100)
    xy = _node(mat, 'ComponentMask', -2300, 100, r=True, g=True, b=False, a=False)
    C(wp, '', xy, '')
    noise = unreal.load_asset(NOISE)

    def smp(uv, y):
        t = _node(mat, 'TextureSample', -1900, y, texture=noise, sampler_type=T.SAMPLERTYPE_MASKS)
        C(uv, '', t, 'UVs')
        return t

    def div(v, y):
        d = _node(mat, 'Divide', -2100, y, const_b=v)
        C(xy, '', d, 'A')
        return d
    macro, fine = smp(div(5200.0, 100), 100), smp(div(230.0, 300), 300)
    # streaks in the sheet's own space: narrow along the wall, long down it
    st = _node(mat, 'TextureCoordinate', -2100, 500, u_tiling=4.0, v_tiling=0.35)
    streak = smp(st, 500)
    env = _node(mat, 'RuntimeVirtualTextureSample', -1900, 750, virtual_texture=unreal.load_asset(RVT_ENV), material_type=unreal.RuntimeVirtualTextureMaterialType.BASE_COLOR_NORMAL_SPECULAR)
    # the landscape is painted as a rock slope along the lip: turf takes its colour GroundShift cm further into the hill (-Y of the piece)
    into = _node(mat, 'Constant3Vector', -3300, 750, constant=unreal.LinearColor(0, -1, 0, 0))
    turn = _node(mat, 'Transform', -3100, 750, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    C(into, '', turn, '')
    loc = _node(mat, 'TransformPosition', -2300, 1150, transform_source_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_WORLD, transform_type=unreal.MaterialPositionTransformSource.TRANSFORMPOSSOURCE_LOCAL)
    C(wp, '', loc, '')
    lz = _node(mat, 'ComponentMask', -2100, 1150, r=False, g=False, b=True, a=False)
    C(loc, '', lz, '')
    turf, far, way, spot = _node(mat, 'OneMinus', -3100, 900), _node(mat, 'Multiply', -2900, 900), _node(mat, 'Multiply', -2700, 800), _node(mat, 'Add', -2300, 750)
    C(vc, 'A', turf, '')
    C(turf, '', far, 'A')
    C(_node(mat, 'ScalarParameter', -3100, 1000, parameter_name='GroundShift', default_value=0.0, group=G), '', far, 'B')
    C(turn, '', way, 'A')
    C(far, '', way, 'B')
    C(wp, '', spot, 'A')
    C(way, '', spot, 'B')
    C(spot, '', env, 'World Position')
    hgt = _node(mat, 'RuntimeVirtualTextureSample', -1900, 1000, virtual_texture=unreal.load_asset(RVT_HEIGHT), material_type=unreal.RuntimeVirtualTextureMaterialType.WORLD_HEIGHT)
    cu = _node(mat, 'Custom', -800, -200, code=SHADE, description='VelbertRock', output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3)
    # vertex colour as one float4
    ap = _node(mat, 'AppendVector', -1600, -150)
    C(vc, '', ap, 'A')
    C(vc, 'A', ap, 'B')
    spec = [('BC', tx['BC'], 'RGB'), ('GlowMask', tx['BC'], 'A'), ('NTS', tx['N'], 'RGB'), ('ORM', tx['ORM'], 'RGB'), ('WN', tw, ''), ('VC', ap, ''), ('WP', wp, ''), ('LZ', lz, ''), ('Macro', macro, 'RGB'), ('Fine', fine, 'RGB'), ('Streak', streak, 'RGB'),
            ('Ground', env, 'BaseColor'), ('GroundZ', hgt, 'WorldHeight')]
    y = 1200
    for k, v in SCALARS.items():
        y += 70
        spec.append((k, _node(mat, 'ScalarParameter', -1300, y, parameter_name=k, default_value=v, group=G), ''))
    for k, v in VECTORS.items():
        y += 70
        spec.append((k, _node(mat, 'VectorParameter', -1300, y, parameter_name=k, default_value=unreal.LinearColor(*v, 1.0), group=G), ''))
    ins, outs = [], []
    for k, _, _ in spec:
        i = unreal.CustomInput()
        i.set_editor_property('input_name', k)
        ins.append(i)
    cu.set_editor_property('inputs', ins)
    for k, t in (('Normal', 'FLOAT3'), ('Roughness', 'FLOAT1'), ('Metallic', 'FLOAT1'), ('AO', 'FLOAT1'), ('Glow', 'FLOAT3')):
        o = unreal.CustomOutput()
        o.set_editor_property('output_name', k)
        o.set_editor_property('output_type', getattr(unreal.CustomMaterialOutputType, 'CMOT_' + t))
        outs.append(o)
    cu.set_editor_property('additional_outputs', outs)
    for k, e, o in spec:
        C(e, o, cu, k)
    P = unreal.MaterialProperty
    for pr, o in ((P.MP_BASE_COLOR, ''), (P.MP_NORMAL, 'Normal'), (P.MP_ROUGHNESS, 'Roughness'), (P.MP_METALLIC, 'Metallic'), (P.MP_AMBIENT_OCCLUSION, 'AO'), (P.MP_EMISSIVE_COLOR, 'Glow')):
        if not mel.connect_material_property(cu, o, pr):
            fail('property', o)
    mel.connect_material_property(_node(mat, 'Constant', -500, 300, r=0.32), '', P.MP_SPECULAR)
    mel.recompile_material(mat)
    save(mat)
    return mat


def plant_master():
    """M_VEL_Foliage: the project's M_GroundFoliage (wind, root occlusion, tint) as a copy with an ORM picture for roughness and occlusion."""
    p = HOME + '/Materials/M_VEL_Foliage'
    if EAL.does_asset_exist(p):
        return unreal.load_asset(p)
    mat = EAL.duplicate_asset('/Game/RTS_Survival/Blueprints/Environment/GroundFoliage/Materials/M_GroundFoliage', p)
    t = _node(mat, 'TextureSampleParameter2D', -900, 1500, parameter_name='ORM', texture=unreal.load_asset(HOME + '/Textures/T_VEL_Heath_Plants_ORM'), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    P = unreal.MaterialProperty
    log('foliage master', mat.get_editor_property('blend_mode'), mat.get_editor_property('shading_model'), 'roughness was', mel.get_material_property_input_node(mat, P.MP_ROUGHNESS), 'ao was', mel.get_material_property_input_node(mat, P.MP_AMBIENT_OCCLUSION))
    if not mel.connect_material_property(t, 'G', P.MP_ROUGHNESS):
        fail('foliage roughness')
    if mel.get_material_property_input_node(mat, P.MP_AMBIENT_OCCLUSION) is None and not mel.connect_material_property(t, 'R', P.MP_AMBIENT_OCCLUSION):
        fail('foliage ao')
    mel.recompile_material(mat)
    save(mat)
    return mat


def plant_textures(kinds=('BC', 'N', 'ORM')):
    out = {}
    for k in kinds:
        x = out[k] = texture(OUT + 'tex/T_VEL_Heath_Plants_%s.png' % k, 'T_VEL_Heath_Plants_' + k, k)
        if k == 'BC':
            x.set_editor_property('do_scale_mips_for_alpha_coverage', True)
            x.set_editor_property('alpha_coverage_thresholds', unreal.Vector4(0, 0, 0, 0.5))
        x.set_editor_property('never_stream', True)
        save(x)
    return out


def blueprint(name, comps):
    """Static actor without tick. comps: {name: dict(mesh, profile, nav, shadow, draw)}"""
    import landmarks_build as lb
    lb.HOME = HOME
    bp = lb.new_blueprint(name, unreal.Actor)
    named = lb.sync_components(bp, {c: (unreal.StaticMeshComponent, True) for c in comps})
    for c, k in comps.items():
        o = named[c][1]
        solid = k.get('solid', True)
        for a, v in dict(static_mesh=k['mesh'], mobility=unreal.ComponentMobility.STATIC, can_ever_affect_navigation=solid, receives_decals=solid, generate_overlap_events=False, cast_shadow=k.get('shadow', True),
                         ld_max_draw_distance=float(k.get('draw', 0))).items():
            o.set_editor_property(a, v)
        o.set_collision_profile_name('GroundNoBuilding' if solid else 'NoCollision')
        if not solid:
            o.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)


def write_report(name, data):
    data = dict(data, problems=failures)
    json.dump(data, open(OUT + name, 'w'), indent=1)
    log('DONE', name, 'problems', len(failures))


def disk_mb():
    root = unreal.Paths.project_content_dir() + HOME[6:]
    return round(sum(os.path.getsize(os.path.join(d, f)) for d, _, fs in os.walk(root) for f in fs) / 2 ** 20, 1)
