"""Paris ruin materials with relief: M_ParisRuinRelief and its hole copy. Never writes M_ParisRuin: Warsaw's houses are instances of that.

  python ../run_locked.py gpu ruins-look --debuggame -- sh ruinlook_cmd.sh look_material_build.py mat [LOOK_STEPS=textures,master,holes,test,live,liveothers,stats]
Headless only: rebuilding a master that a level uses asserts in an editor.
Same inputs as M_ParisRuin (UV0, vertex colour R soot, G lost facing, B dust, custom primitive data 0-4), plus:
  vertex alpha = how open the place is (parislook.bake_open), 0 = outer wall that reads T_ParisRelief_Big through UV2 (look_big.py), normal, roughness and cavity pictures (look_textures.py), a grain normal,
  Ruin_PurpleCoat: coat of the Purple Death from custom primitive data 5, 6, 7, 35 (Saved/Paris/death2/look/interface.md).
test = instances in Haussmann/_Look; live = MI_ParisRuin_* get the new parent (old files: Saved/Paris/ruins2/look/backup).
"""
import json
import os
import sys

import unreal

R = 'D:/UE5Projects/RTS_Survival/'
sys.path.insert(0, R + 'Source/Tools/BerlinMap/ruinkit')
import ruin_material_build as B  # noqa: E402

U, EAL, MEL, RP, PROP = unreal, B.EAL, B.MEL, B.RP, B.PROP
ROOT = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/'
FOLDER, TEST = ROOT + 'Materials', ROOT + '_Look'
MASTER, HOLES = FOLDER + '/M_ParisRuinRelief', FOLDER + '/M_ParisRuinRelief_WallHoles'
COAT = '/Game/RTS_Survival/Environment/PurpleDeathGrowth/Materials/Functions/MF_PurpleDeathCoat'
OUT = R + 'Saved/Paris/ruins2/look/'
B.TEX_DIR, B.FOLDER = OUT + 'textures', FOLDER
STEPS = os.environ.get('LOOK_STEPS', 'textures,master,holes,test,stats').split(',')
RP.TEXTURES = {'T_ParisRelief_' + n: {'srgb': n.endswith('_D')} for n in ('Face_D', 'Core_D', 'N', 'S', 'Rubble_D', 'Rubble_N', 'Grain_N', 'Big')}
RP.SCALARS = dict(
    RP.SCALARS, RuinWallTile=0.5, RuinRubbleDesaturation=0.20, RuinRubbleContrast=1.0,
    RuinPlasterEdgeLight=0.35, RuinPlasterEdgeShadow=0.40,
    RuinEdgeWide=0.12,             # soft shade on the core next to the facing that still stands
    RuinNormalStrength=1.0, RuinNormalFar=0.5,      # near strength; extra share from 60 m on, where the mips have flattened the picture
    RuinGrainTile=11.0, RuinGrainStrength=0.18,     # times UV0: 0.36 m per tile
    RuinCavityDark=0.32,           # how dark joints get in the colour
    RuinOpenPower=1.0, RuinCreaseDirt=0.15, RuinBigTone=1.0,
    RuinRoughShift=0.0, RuinSpecular=0.35)
RP.VECTORS = dict(RP.VECTORS, RuinDustColor=(0.246, 0.226, 0.193), RuinShadeColor=(0.52, 0.45, 0.38))   # multiplier where nothing is open
SWITCH, COAT_SWITCH, BIG_SWITCH = RP.STATIC_SWITCH, 'Ruin_PurpleCoat', 'Ruin_BigPicture'
NAMES = ('Wall', 'Rubble', 'Rubble_Foot', 'Wall_Holes')
FOOT = ({'RuinDustOpacity': 0.6}, {'RuinDustColor': (0.135, 0.118, 0.092)})
DARKEN, INNER = 0.55, (0.150, 0.122, 0.090)      # thickness of a shot wall: the broken core of parislook.break_colour, so holes and fallen sections match
REPORT = {}


def log(t):
    unreal.log_warning('RUINLOOK ' + t)


PARAMETER = {'Face_D': 'RuinFaceTexture', 'Core_D': 'RuinCoreTexture', 'Rubble_D': 'RuinRubbleTexture'}      # M_ParisRuin's names: Warsaw's scripts set them


def texture(self, tex, uv, linear=False):
    short = tex.get_name()[len('T_ParisRelief_'):]
    kind = U.MaterialSamplerType
    n = self.node(U.MaterialExpressionTextureSampleParameter2D, texture=tex, parameter_name=PARAMETER.get(short, 'Ruin%sTexture' % short.replace('_', '')), group='ParisRuin',
                  sampler_type=kind.SAMPLERTYPE_LINEAR_COLOR if linear else kind.SAMPLERTYPE_COLOR)
    self.link(uv, '', n, 'UVs')
    return n


def one_minus(g, a):
    return g.unary(U.MaterialExpressionOneMinus, a)


def coat(g, base, normal, rough, ao):
    """The coat's height over this pixel is linear over a triangle, so all of it runs in the vertex shader."""
    z, amount, dry, yaw = [g.cpd_scalar(n, i) for n, i in (('RuinCPD_CoatZ', 5), ('RuinCPD_CoatAmount', 6), ('RuinCPD_CoatDryness', 7), ('RuinCPD_CoatYaw', 35))]
    world = g.node(U.MaterialExpressionWorldPosition)
    pivot = g.node(U.MaterialExpressionObjectPositionWS)
    c = g.node(U.MaterialExpressionCustom, output_type=U.CustomMaterialOutputType.CMOT_FLOAT1, description='CoatHeight',
               code='float2 D = float2(cos(Yaw), sin(Yaw));\nreturn Z - 100000.0 - 0.5 * dot(World.xy - Pivot.xy, D) - World.z;')
    pins = []
    for name in ('Z', 'Yaw', 'World', 'Pivot'):
        p = U.CustomInput()
        p.set_editor_property('input_name', name)
        pins.append(p)
    c.set_editor_property('inputs', pins)
    for name, node in (('Z', z), ('Yaw', yaw), ('World', world), ('Pivot', pivot)):
        g.link(node, '', c, name)
    f = g.node(U.MaterialExpressionMaterialFunctionCall)
    f.set_material_function(U.load_asset(COAT))
    for pin, node in (('BaseColor', base), ('Normal', normal), ('Roughness', rough), ('AO', ao), ('CoatHeightCm', g.to_pixel(c)), ('Amount', amount), ('Dryness', dry)):
        n, out = node if isinstance(node, tuple) else (node, '')
        g.link(n, out, f, pin)
    return {k: (f, k) for k in ('BaseColor', 'Normal', 'Roughness', 'Specular', 'AO', 'Emissive')}


def graph(g, t):
    uv0 = g.node(U.MaterialExpressionTextureCoordinate, coordinate_index=0)
    uv = g.to_pixel(g.mul(uv0, g.switch(g.scalar('RuinRubbleTile'), g.scalar('RuinWallTile'))))
    grain_uv = g.to_pixel(g.mul(uv0, g.scalar('RuinGrainTile')))
    vc = g.node(U.MaterialExpressionVertexColor)
    # per component: tint, soot amount (0 = not set: the parameters)
    cpd = g.node(U.MaterialExpressionVectorParameter, parameter_name='RuinCPD_TintSoot', default_value=U.LinearColor(1, 1, 1, 1),
                 use_custom_primitive_data=True, primitive_data_index=RP.CPD_TINT_FIRST, group='ParisRuin')
    tint = g.lerp(g.vector_rgb('RuinTintFallback'), g.mask(cpd, 'rgb'), g.sat(g.mul(g.add(g.add((cpd, 'R'), (cpd, 'G')), (cpd, 'B')), 1e6)))
    tint = g.switch(g.mul(tint, g.vector_rgb('RuinRubbleColor')), tint)
    soot_set = g.sat(g.mul(g.unary(U.MaterialExpressionAbs, (cpd, 'A')), 1e6))
    soot_amount = g.lerp(g.scalar('RuinSootAmountFallback'), g.max((cpd, 'A'), 0.0), soot_set)
    comp = g.to_pixel(g.append(tint, soot_amount))
    tint_ps, amount_ps = g.mask(comp, 'rgb'), g.mask(comp, 'a')
    # outer walls of the houses (vertex alpha exactly 0): soot, loss, tone and openness from the one picture of all walls, third UV set
    big_uv = g.node(U.MaterialExpressionTextureCoordinate, coordinate_index=2)
    flag = g.to_pixel(g.sat(g.sub(1.0, g.mul((vc, 'A'), 20.0))))
    big = g.texture(t['Big'], big_uv, True)

    def of_big(value, other):
        return g.switch(value, other, BIG_SWITCH)
    open_v = g.sat(of_big(g.lerp((vc, 'A'), (big, 'A'), flag), (vc, 'A')))
    soot_ps = g.add(g.mul((vc, 'R'), amount_ps), of_big(g.mul(g.mul((big, 'R'), flag), g.max(amount_ps, 0.85)), g.const(0.0)))      # the map sets 0.45 to 1.25 per house: soot over a window stays readable
    big_loss = of_big(g.mul((big, 'G'), flag), g.const(0.0))
    big_tone = of_big(g.add(g.mul(g.sub(g.mul((big, 'B'), 2.0), 1.0), g.mul(flag, g.scalar('RuinBigTone'))), 1.0), g.const(1.0))

    # ---- wall: facing or core by vertex G against the facing's chip height
    face, core = g.texture(t['Face_D'], uv), g.texture(t['Core_D'], uv)
    nrm, srf = g.texture(t['N'], uv, True), g.texture(t['S'], uv, True)
    width = g.scalar('RuinPlasterEdgeWidth')
    k = g.add(g.mul(width, 2.0), 1.0)
    threshold = g.to_pixel(g.add(g.mul((vc, 'G'), k), g.sub(g.mul(g.scalar('RuinPlasterLoss'), k), width)))
    threshold = g.add(threshold, g.mul(big_loss, g.to_pixel(k)))
    d = g.mul(g.sub((face, 'A'), threshold), g.div(1.0, width))
    whole = g.sat(d)
    lost = one_minus(g, whole)
    light = g.mul(g.sat(g.sub(2.0, d)), g.scalar('RuinPlasterEdgeLight'))
    near = g.mul(g.sat(g.add(g.mul(d, 0.5), 1.0)), g.scalar('RuinPlasterEdgeShadow'))
    wide = g.mul(g.sat(g.add(g.mul(d, 0.12), 1.0)), g.scalar('RuinEdgeWide'))
    face_col = g.mul(g.mul((face, 'RGB'), g.vector_rgb('RuinPlasterColor')), g.add(light, 1.0))
    core_col = g.mul(g.mul((core, 'RGB'), g.vector_rgb('RuinBrickColor')), one_minus(g, g.sat(g.add(near, wide))))
    wall_col = g.lerp(core_col, face_col, whole)
    wall_nxy = g.lerp(g.mask((nrm, 'RGBA'), 'ba'), g.mask((nrm, 'RGBA'), 'rg'), whole)
    wall_cav, wall_rough = g.lerp((srf, 'A'), (srf, 'G'), whole), g.lerp((srf, 'B'), (srf, 'R'), whole)
    del lost

    # ---- rubble
    rub, rnm = g.texture(t['Rubble_D'], uv), g.texture(t['Rubble_N'], uv, True)
    dc = g.cpd_scalar('RuinCPD_Desaturation', RP.CPD_DESATURATION)
    desat = g.to_pixel(g.lerp(g.scalar('RuinRubbleDesaturation'), g.sat(dc), g.sat(g.mul(g.unary(U.MaterialExpressionAbs, dc), 1e6))))
    luma = g.node(U.MaterialExpressionDotProduct)
    g._in(luma, 'A', (rub, 'RGB'))
    g._in(luma, 'B', g.node(U.MaterialExpressionConstant3Vector, constant=U.LinearColor(0.3, 0.59, 0.11, 0)))
    contrast = g.scalar('RuinRubbleContrast')
    rub_col = g.add(g.mul(g.lerp((rub, 'RGB'), luma, desat), contrast), g.mul(g.scalar('RuinRubblePivot'), one_minus(g, contrast)))

    base = g.switch(rub_col, wall_col)
    noise = g.switch((rub, 'A'), (face, 'A'))
    cav = g.switch((rnm, 'B'), wall_cav)
    rough = g.switch((rnm, 'A'), wall_rough)
    nxy = g.switch(g.mask((rnm, 'RGBA'), 'rg'), wall_nxy)

    # ---- relief: stronger far away, where the mips have averaged the slopes away; a fine grain for the near views
    depth = g.node(U.MaterialExpressionPixelDepth)
    far = g.mul(g.sat(g.mul(g.sub(depth, 1500.0), 1 / 4500.0)), g.scalar('RuinNormalFar'))
    slope = g.mul(g.sub(g.mul(nxy, 2.0), 1.0), g.mul(g.scalar('RuinNormalStrength'), g.add(far, 1.0)))
    grain = g.texture(t['Grain_N'], grain_uv, True)
    slope = g.add(slope, g.mul(g.sub(g.mul(g.mask((grain, 'RGB'), 'rg'), 2.0), 1.0), g.scalar('RuinGrainStrength')))
    normal = g.append(slope, g.const(1.0))

    # ---- soot, dirt in the creases, dust, shade
    shut = one_minus(g, open_v)
    breakup = g.scalar('RuinSootBreakup')
    soot_k = g.add(g.mul(noise, breakup), g.sub(g.scalar('RuinSootStrength'), g.mul(breakup, 0.5)))
    soot = g.sat(g.mul(g.add(soot_ps, g.mul(shut, g.scalar('RuinCreaseDirt'))), soot_k))
    base = g.mul(g.mul(base, g.mul(tint_ps, big_tone)), g.add(g.mul(g.add(g.vector_rgb('RuinSootColor'), -1.0), soot), 1.0))
    dust_b = g.scalar('RuinDustBreakup')
    dust_k = g.sub(g.add(g.scalar('RuinDustStrength'), g.mul(dust_b, 0.5)), g.mul(noise, dust_b))
    base = g.lerp(base, g.vector_rgb('RuinDustColor'), g.mul(g.sat(g.mul((vc, 'B'), dust_k)), g.scalar('RuinDustOpacity')))
    open_ = g.node(U.MaterialExpressionPower)
    g.link(open_v, '', open_, 'Base')
    g.link(g.scalar('RuinOpenPower'), '', open_, 'Exp')
    shade = g.lerp(g.vector_rgb('RuinShadeColor'), g.const(1.0), open_)
    joints = g.add(g.mul(g.sub(cav, 1.0), g.scalar('RuinCavityDark')), 1.0)
    base = g.mul(base, g.mul(shade, joints))
    ao = cav                      # the openness is in the colour already: once more here and rooms in shade go black
    rough = g.sat(g.add(rough, g.scalar('RuinRoughShift')))
    out = {PROP.MP_BASE_COLOR: base, PROP.MP_NORMAL: normal, PROP.MP_ROUGHNESS: rough, PROP.MP_AMBIENT_OCCLUSION: ao,
           PROP.MP_SPECULAR: g.scalar('RuinSpecular')}
    if EAL.does_asset_exist(COAT):
        c = coat(g, base, normal, rough, ao)
        for prop, pin in ((PROP.MP_BASE_COLOR, 'BaseColor'), (PROP.MP_NORMAL, 'Normal'), (PROP.MP_ROUGHNESS, 'Roughness'), (PROP.MP_AMBIENT_OCCLUSION, 'AO'),
                          (PROP.MP_SPECULAR, 'Specular')):
            out[prop] = g.switch(c[pin], out[prop], COAT_SWITCH)
        out[PROP.MP_EMISSIVE_COLOR] = g.switch(c['Emissive'], g.node(U.MaterialExpressionConstant3Vector), COAT_SWITCH)
    return out


def master():
    tex = {n[len('T_ParisRelief_'):]: U.load_asset(FOLDER + '/' + n) for n in RP.TEXTURES}
    if EAL.does_asset_exist(MASTER):
        m = U.load_asset(MASTER)
        B.clear_graph(m)
    else:
        m = U.AssetToolsHelpers.get_asset_tools().create_asset('M_ParisRuinRelief', FOLDER, U.Material, U.MaterialFactoryNew())
    for key, value in dict(B.MASTER_FLAGS, fully_rough=False, blend_mode=U.BlendMode.BLEND_OPAQUE, two_sided=False).items():
        m.set_editor_property(key, value)
    g = B.Graph(m)
    g.flags['fully_rough'] = False
    for prop, node in graph(g, tex).items():
        if not MEL.connect_material_property(node, '', prop):
            g.failed += 1
            log('PIN FAILED %s' % prop)
    MEL.recompile_material(m)
    B._save(m)
    REPORT['coat'] = EAL.does_asset_exist(COAT)
    log('master %d expressions, %d failed links, coat %s' % (MEL.get_num_material_expressions(m), g.failed, REPORT['coat']))
    if g.failed:
        raise RuntimeError('failed links')


def holes():
    if EAL.does_asset_exist(HOLES) and not EAL.delete_asset(HOLES):
        raise RuntimeError('could not delete the stale ' + HOLES)
    B.WH.masked_master_for(MASTER, inner_tint=True)


def hole_values(mi, darken, color):
    for p, v in B.WH.grid_parameters(U.load_asset(B.PLACEHOLDER_MESH), None, 150.0).items():
        MEL.set_material_instance_scalar_parameter_value(mi, p, float(v))
    MEL.set_material_instance_scalar_parameter_value(mi, B.WH.INNER_DARKEN, darken)
    MEL.set_material_instance_vector_parameter_value(mi, B.WH.INNER_COLOR, U.LinearColor(*color, 1.0))
    o = mi.get_editor_property('base_property_overrides')
    o.set_editor_property('override_two_sided', True)
    o.set_editor_property('two_sided', True)
    mi.set_editor_property('base_property_overrides', o)
    MEL.update_material_instance(mi)


def instances(folder, prefix):
    """The four instances under the new masters. Existing ones keep their place (every mesh and Blueprint refers to them)."""
    sw = {SWITCH: False, COAT_SWITCH: REPORT.get('coat', EAL.does_asset_exist(COAT))}
    if not EAL.does_asset_exist(COAT):
        sw.pop(COAT_SWITCH)
    made = {}
    for name in NAMES:
        path = '%s/%s%s' % (folder, prefix, name)
        mi = U.load_asset(path) if EAL.does_asset_exist(path) else U.AssetToolsHelpers.get_asset_tools().create_asset(
            prefix + name, folder, U.MaterialInstanceConstant, U.MaterialInstanceConstantFactoryNew())
        MEL.clear_all_material_instance_parameters(mi)
        MEL.set_material_instance_parent(mi, made['Rubble'] if name == 'Rubble_Foot' else U.load_asset(HOLES if name == 'Wall_Holes' else MASTER))
        if name != 'Rubble_Foot':
            B._apply(mi, {}, {}, dict(sw, **{SWITCH: name == 'Rubble', BIG_SWITCH: name != 'Rubble'}))
        else:
            B._apply(mi, FOOT[0], FOOT[1], {})
        if name == 'Wall_Holes':
            hole_values(mi, DARKEN, INNER)
        B._save(mi)
        made[name] = mi


STONE = '/Game/RTS_Survival/Blueprints/Environment/Paris/ArcInvalides/'
LMK = '/Game/RTS_Survival/Blueprints/Environment/Paris/Landmarks/Materials/MI_ParisLmk_'
DUST = {'RuinDustColor': (0.255, 0.230, 0.190)}
LMK_COLOUR = dict(DUST, RuinPlasterColor=(1.40, 1.37, 1.32), RuinBrickColor=(0.66, 0.65, 0.78))
LEAD = dict(RuinNormalStrength=0.25, RuinNormalFar=0.0, RuinCavityDark=0.10)      # sheet metal over the picture of stone: hardly any joints
LMK_SIZE = dict(RuinWallTile=0.36, RuinCavityDark=0.32)                            # blocks of 0.8 m, not 0.6: big public buildings
SETS = {   # set -> textures on the parameters of the relief master
    'Stone': dict({p: STONE + 'Textures/T_ParisStone_%s_D' % n for n, p in (('Face', 'RuinFaceTexture'), ('Core', 'RuinCoreTexture'), ('Rubble', 'RuinRubbleTexture'))},
                  RuinCoreTexture=FOLDER + '/T_ParisStoneRelief_Core_D', RuinNTexture=FOLDER + '/T_ParisStoneRelief_N', RuinSTexture=FOLDER + '/T_ParisStoneRelief_S', RuinRubbleNTexture=FOLDER + '/T_ParisStoneRelief_Rubble_N'),
}
OTHERS = {   # test name -> (live asset, picture set, scalars, vectors, rubble, holes: inner darken and colour)
    'Stone_Wall': (STONE + 'Materials/MI_ParisStone_Wall', 'Stone', {'RuinRubbleTile': 0.75}, DUST, False, None),
    'Stone_Rubble': (STONE + 'Materials/MI_ParisStone_Rubble', 'Stone', {'RuinRubbleTile': 0.75}, DUST, True, None),
    'Stone_Lead': (STONE + 'Materials/MI_ParisStone_Lead', 'Stone', dict(LEAD, RuinRubbleTile=0.75), dict(DUST, RuinPlasterColor=(0.30, 0.36, 0.42)), False, None),
    'Stone_Wall_Holes': (STONE + 'Materials/MI_ParisStone_Wall_Holes', 'Stone', {}, DUST, False, (0.62, (0.085, 0.076, 0.064))),
    'Stone_Lead_Holes': (STONE + 'Materials/MI_ParisStone_Lead_Holes', 'Stone', LEAD, dict(DUST, RuinPlasterColor=(0.30, 0.36, 0.42)), False, (0.62, (0.085, 0.076, 0.064))),
    # the landmarks showed the smooth plaster of the Berlin kit tinted to stone: now the limestone of the Arc, brought to the same mean colour
    'Lmk_Stone': (LMK + 'Stone', 'Stone', LMK_SIZE, LMK_COLOUR, False, None),
    'Lmk_Stone_Holes': (LMK + 'Stone_Holes', 'Stone', LMK_SIZE, LMK_COLOUR, False, (0.65, (0.085, 0.060, 0.050))),
    'Lmk_Rubble': (LMK + 'Rubble', 'Stone', {}, {'RuinRubbleColor': (0.88, 0.78, 0.81)}, True, None),
}


def import_more():
    names = ['T_ParisStoneRelief_' + n for n in ('Core_D', 'N', 'S', 'Rubble_N')]
    keep, RP.TEXTURES = RP.TEXTURES, {n: {'srgb': n.endswith('_D')} for n in names}
    B.import_textures()
    RP.TEXTURES = keep


def others(live):
    """The other stone buildings of Paris on the relief master: own copies of their pictures' relief, colours as they were."""
    coat = EAL.does_asset_exist(COAT)
    for name, (asset, pictures, scalars, vectors, rubble, inner) in OTHERS.items():
        path = asset if live else TEST + '/MI_Look_' + name
        folder, short = path.rsplit('/', 1)
        mi = U.load_asset(path) if EAL.does_asset_exist(path) else U.AssetToolsHelpers.get_asset_tools().create_asset(
            short, folder, U.MaterialInstanceConstant, U.MaterialInstanceConstantFactoryNew())
        MEL.clear_all_material_instance_parameters(mi)
        MEL.set_material_instance_parent(mi, U.load_asset(HOLES if inner else MASTER))
        for par, tex in SETS[pictures].items():
            t = U.load_asset(tex)
            MEL.set_material_instance_texture_parameter_value(mi, par, t)
            if t is None or MEL.get_material_instance_texture_parameter_value(mi, par) != t:
                raise RuntimeError('%s: %s did not take %s' % (name, par, tex))
        B._apply(mi, scalars, vectors, dict({SWITCH: rubble}, **({COAT_SWITCH: True} if coat else {})))
        if inner:
            hole_values(mi, *inner)
        B._save(mi)


def stats():
    w = '/Game/RTS_Survival/Blueprints/Environment/Paris/Haussmann/Materials/'
    rows = {}
    for path in [w + 'M_ParisRuin', w + 'M_ParisRuin_WallHoles', MASTER, HOLES] + [w + 'MI_ParisRuin_' + n for n in NAMES] + [TEST + '/MI_Look_' + n for n in NAMES] + [v[0] for v in OTHERS.values()]:
        if EAL.does_asset_exist(path):
            s = MEL.get_statistics(U.load_asset(path))
            rows[path.rsplit('/', 1)[1]] = [s.num_pixel_shader_instructions, s.num_vertex_shader_instructions, s.num_pixel_texture_samples]
    # everything else that hangs on the old parents (Warsaw): its counts must never move
    reg = U.AssetRegistryHelpers.get_asset_registry()
    reg.scan_paths_synchronous(['/Game/RTS_Survival/Blueprints/Environment/Warsaw'], True)
    for a in reg.get_assets_by_path('/Game/RTS_Survival/Blueprints/Environment/Warsaw', recursive=True):
        if str(a.asset_class_path.asset_name) == 'MaterialInstanceConstant':
            m = a.get_asset()
            if m.get_base_material().get_name().startswith('M_ParisRuin'):
                s = MEL.get_statistics(m)
                rows['Warsaw/' + m.get_name()] = [m.get_base_material().get_name(), s.num_pixel_shader_instructions, s.num_vertex_shader_instructions, s.num_pixel_texture_samples]
    json.dump(rows, open(OUT + 'material_stats_%s.json' % os.environ.get('LOOK_TAG', 'now'), 'w'), indent=1)
    log('STATS ps, vs, tex ' + json.dumps(rows))


B.Graph.texture = texture
if 'textures' in STEPS:
    B.import_textures()
if 'master' in STEPS:
    master()
if 'holes' in STEPS:
    holes()
if 'test' in STEPS:
    instances(TEST, 'MI_Look_')
if 'live' in STEPS:
    instances(FOLDER, 'MI_ParisRuin_')
if 'textures' in STEPS:
    import_more()
if 'test' in STEPS:
    others(False)
if 'liveothers' in STEPS:
    others(True)
if 'stats' in STEPS:
    stats()
log('MATERIAL DONE ' + ','.join(STEPS))
