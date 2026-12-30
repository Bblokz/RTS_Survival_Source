# Panther II armour camo with team colour bands on the refinery cranes and the metal depot elevator (owner's pick
# 2026-12-30: option 3 of both sketch rounds, Saved/Concepts/CranePantherCamo/).
# - M_Crane_PantherCamo: the cranes' bare metal (same samples as M_RefineryCrane_TankMetal), a camo layer from the
#   Panther II sheet textures inside up to five boxes (PC_Box1..5) and worn team paint inside up to three (TC_Box1..3).
#   Boxes are mesh-space centimetres; PC_Hole1/2 stay bare metal. The camo always shows, the bands only with a team
#   colour (custom primitive data 4-7, written by AResourceUnloadStation through FRTS_TeamColor).
# - The camo folds (mirror-tiles) the cranes' cube-projected UVs (1 UV per metre) into one clean patch of the sheet atlas.
# - One instance per part. Parts that are not listed (lattice boom, tie, rams, jaws, buckets, pulleys, grab heads) and the
#   resource meshes (ingots, crystals) are not touched; nor is M_RefineryCrane_TankMetal, which the HQ crane shares.
# Headless, with no editor or game holding the assets:
#   UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi
# or, when the shared agent editor holds them, execute_python there (it allows no os import).
# -CraneDryRun: everything in memory, nothing saved. Safe to re-run: change PARTS and run again to move the paint.
import unreal

BASE = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/'
REFINERY = BASE + 'GerEco/OpelBlitz_Ref/UnloadCrane/'
DEPOT = BASE + 'GerEco/Opel_MetalVault/UnloadElevator/'
SHEET = '/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherII/Textures/PantherII_Sheet_'
METAL = REFINERY + 'M_RefineryCrane_TankMetal'
NAME = 'M_Crane_PantherCamo'
PATCH_MIN, PATCH_SIZE, PATCH_METRES = (0.02, 0.20), 0.48, 2.6
CAMO_BOXES, TEAM_BOXES, HOLES = 5, 3, 2
ALL = ((-9999, -9999, -9999), (9999, 9999, 9999))
# Instance -> (meshes, camo boxes, team boxes, holes). MI_CraneTeam_* existed already (ue_team_color_cranes.py).
PARTS = {
    'MI_CraneCamo_Plain': ([REFINERY + 'SM_RefUnload_Portal', REFINERY + 'SM_RefUnload_Boom1',
                            DEPOT + 'SM_DepotElevator_Apron'], [ALL], [], []),
    'MI_CraneCamo_LuffPedestal': ([REFINERY + 'SM_RefTwin_LuffPedestal'], [ALL], [((330, 530, 215), (510, 710, 255))], []),
    # Ring round the machinery cabinet.
    'MI_CraneTeam_Turret': ([REFINERY + 'SM_RefUnload_Turret'], [ALL], [((-59, -38, 20), (61, 38, 36))], []),
    'MI_CraneTeam_Boom2': ([REFINERY + 'SM_RefUnload_Boom2'], [ALL], [((215, -30, -40), (255, 30, 40))], []),
    # Machine house below the A-frame, ring round it, mast head.
    'MI_CraneTeam_LuffHouse': ([REFINERY + 'SM_RefTwin_LuffHouse'], [((-210, -75, -5), (90, 75, 136))],
                               [((-210, -75, 72), (90, 75, 98)), ((-85, -19, 415), (-55, 19, 445))], []),
    'MI_CraneTeam_LuffJib': ([REFINERY + 'SM_RefTwin_LuffJib'], [ALL], [((285, -30, -40), (330, 30, 40))], []),
    # Hood, hopper, two masts and their cross beam; one ring each. The belt and truss inside hood and hopper stay metal.
    'MI_CraneTeam_DepotFrame': (
        [DEPOT + 'SM_DepotElevator_Frame'],
        [((-80, -125, 409), (36, 24, 486.5)), ((-93, -458, -5), (49, -296, 148)), ((-108, -308, -5), (-84, -284, 497)),
         ((40, -308, -5), (64, -284, 497)), ((-108, -302, 484), (64, -290, 497))],
        [((-80, -125, 424), (36, 24, 450)), ((-93, -458, 92), (49, -296, 120)), ((-108, -308, 385), (64, -284, 425))],
        [((-82, -438, 8), (38, -308, 200)), ((-68, -200, 380), (24, 14, 477))]),
}
BOX = 'saturate((Pos - {0}Min) * 2.0 + 0.5) * saturate(({0}Max - Pos) * 2.0 + 0.5)'
PAINT_ROUGHNESS = 0.55
DRY_RUN = '-CraneDryRun' in unreal.SystemLibrary.get_command_line()
LOG = 'RTS_CRANE_CAMO'
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
MP = unreal.MaterialProperty
OUT = unreal.CustomMaterialOutputType


def mask_code(prefix, count, scuff_from, scuff_strength, team):
    """1 inside any box, 0 in the holes, thinned on the metal's light scuffs."""
    lines = ['[branch] if (Weight <= 0.0) { return 0.0; }'] if team else []
    lines.append('float M = 0.0; float3 T;')
    for i in range(1, count + 1):
        n = '%s%d' % (prefix, i)
        lines.append('T = %s; M = max(M, T.x * T.y * T.z * step(1.0, %sMax.x - %sMin.x));' % (BOX.format(n), n, n))
    for i in range(1, HOLES + 1):
        n = 'Hole%d' % i
        lines.append('T = %s; M *= 1.0 - T.x * T.y * T.z * step(1.0, %sMax.x - %sMin.x);' % (BOX.format(n), n, n))
    lines.append('float Lum = dot(pow(max(Base, 0.0), 1.0 / 2.2), float3(0.30, 0.59, 0.11));')
    lines.append('M *= 1.0 - smoothstep(%s, %s, Lum) * %s;' % (scuff_from, scuff_from + 0.045, scuff_strength))
    lines.append('return M * 0.94 * saturate(Weight);' if team else 'return M;')
    return '\n'.join(lines)


# How much paint the metal's scuffs take off the bands. Higher and the sand camo shows through as white.
BAND_WEAR = 0.25
COLOUR_CODE = """// Camo over the metal, then team paint; the metal's own brightness stays in the paint as grime (gamma space).
float3 S = pow(max(Base, 0.0), 1.0 / 2.2);
float3 C = lerp(S, pow(max(Camo, 0.0), 1.0 / 2.2), CamoMask);
float Grime = clamp(0.62 + 5.0 * (dot(S, float3(0.30, 0.59, 0.11)) - 0.362), 0.4, 0.85);
return pow(max(lerp(C, pow(saturate(Team), 1.0 / 2.2) * Grime, TeamMask), 0.0), 2.2);
"""


def log(msg):
    unreal.log_warning('%s %s' % (LOG, msg))


def load(path):
    asset = unreal.load_asset(path)
    if asset is None:
        raise RuntimeError('missing %s' % path)
    return asset


def link(source, output, target, pin):
    if not MEL.connect_material_expressions(source, output, target, pin):
        raise RuntimeError('link failed: %s.%s -> %s.%s' % (source.get_name(), output, target.get_name(), pin))


def box_names():
    names = ['PC_Box%d' % i for i in range(1, CAMO_BOXES + 1)] + ['TC_Box%d' % i for i in range(1, TEAM_BOXES + 1)]
    return names + ['PC_Hole%d' % i for i in range(1, HOLES + 1)]


def metal_sample(metal, prop):
    """The bare metal's texture sample for a property: the first input of its paint node."""
    for expression in MEL.get_inputs_for_material_expression(metal, MEL.get_material_property_input_node(metal, prop)):
        if isinstance(expression, unreal.MaterialExpressionTextureSample):
            return expression
    raise RuntimeError('no metal sample for %s' % prop)


def refresh_wear(mat):
    """Writes the current band wear into an existing material."""
    colour = MEL.get_material_property_input_node(mat, MP.MP_BASE_COLOR)
    for expression in MEL.get_inputs_for_material_expression(mat, colour):
        if (isinstance(expression, unreal.MaterialExpressionCustom)
                and expression.get_editor_property('description') == 'Team colour boxes'):
            expression.set_editor_property('code', mask_code('Band', TEAM_BOXES, 0.38, BAND_WEAR, True))
            MEL.recompile_material(mat)
            return
    raise RuntimeError('no team mask in %s' % mat.get_name())


def make_material():
    metal = load(METAL)
    source = {p: metal_sample(metal, p) for p in (MP.MP_BASE_COLOR, MP.MP_METALLIC, MP.MP_ROUGHNESS)}
    if EAL.does_asset_exist(REFINERY + NAME):
        mat = load(REFINERY + NAME)
        refresh_wear(mat)
        log('%s present, band wear refreshed' % NAME)
        return mat
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, REFINERY[:-1], unreal.Material,
                                                                  unreal.MaterialFactoryNew())

    def node(cls, x, y, **props):
        expression = MEL.create_material_expression(mat, cls, x, y)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def custom(code, pins, out, x, y, desc):
        inputs = []
        for name in pins:
            pin = unreal.CustomInput()
            pin.set_editor_property('input_name', name)
            inputs.append(pin)
        return node(unreal.MaterialExpressionCustom, x, y, code=code, output_type=out, inputs=inputs, description=desc)

    def fold(minimum, size, metres, y, desc):
        code = 'float2 T = frac(UV * float2(%.6f, %.6f)) * 2.0 - 1.0;\nreturn float2(%.6f, %.6f) + abs(T) * float2(%.6f, %.6f);' % (
            0.5 / metres[0], 0.5 / metres[1], minimum[0], minimum[1], size[0], size[1])
        expression = custom(code, ['UV'], OUT.CMOT_FLOAT2, -1500, y, desc)
        link(uv, '', expression, 'UV')
        return expression

    uv = node(unreal.MaterialExpressionTextureCoordinate, -1800, 0)
    # Same patch and texel size as ue_make_refinery_crane_metal.py.
    metal_uv = fold((0.075, 0.585), (0.125, 0.105), (0.125 / 0.073, 0.105 / 0.073), -300, 'Metal patch (mirrored)')
    camo_uv = fold(PATCH_MIN, (PATCH_SIZE, PATCH_SIZE), (PATCH_METRES, PATCH_METRES), 600, 'Panther II patch (mirrored)')

    def sample(texture, sampler, coords, y):
        expression = node(unreal.MaterialExpressionTextureSample, -1150, y, texture=texture, sampler_type=sampler)
        link(coords, '', expression, 'UVs')
        return expression

    metals = {}
    for index, (prop, original) in enumerate(source.items()):
        metals[prop] = sample(original.get_editor_property('texture'), original.get_editor_property('sampler_type'),
                              metal_uv, -500 + index * 260)
    types = unreal.MaterialSamplerType
    camo = {name: sample(load(SHEET + name), kind, camo_uv, 400 + index * 260) for index, (name, kind) in enumerate((
        ('DesertCamo', types.SAMPLERTYPE_COLOR), ('Metallic', types.SAMPLERTYPE_LINEAR_COLOR),
        ('Roughness', types.SAMPLERTYPE_LINEAR_COLOR), ('Normal', types.SAMPLERTYPE_NORMAL)))}

    team = node(unreal.MaterialExpressionVectorParameter, -1150, 1500, parameter_name='TeamColor', group='TeamColor',
                default_value=unreal.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=4)
    position = node(unreal.MaterialExpressionLocalPosition, -1150, 1700,
                    included_offsets=unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    boxes = {}
    for index, name in enumerate(box_names()):
        for side, pin in enumerate(('Min', 'Max')):
            boxes[name + pin] = node(unreal.MaterialExpressionVectorParameter, -1150 + side * 250, 1900 + index * 200,
                                     parameter_name=name + pin, group='CraneBoxes',
                                     default_value=unreal.LinearColor(0, 0, 0, 0))

    def mask(prefix, param, count, scuff_from, scuff_strength, is_team, y):
        used = [('%s%d' % (prefix, i), '%s%d' % (param, i)) for i in range(1, count + 1)]
        used += [('Hole%d' % i, 'PC_Hole%d' % i) for i in range(1, HOLES + 1)]
        pins = ['Base', 'Pos'] + (['Weight'] if is_team else []) + [n + s for n, _ in used for s in ('Min', 'Max')]
        expression = custom(mask_code(prefix, count, scuff_from, scuff_strength, is_team), pins, OUT.CMOT_FLOAT1, -500, y,
                            'Team colour boxes' if is_team else 'Camo boxes')
        link(metals[MP.MP_BASE_COLOR], 'RGB', expression, 'Base')
        link(position, '', expression, 'Pos')
        if is_team:
            link(team, 'A', expression, 'Weight')
        for pin, name in used:
            for side in ('Min', 'Max'):
                link(boxes[name + side], '', expression, pin + side)
        return expression

    camo_mask = mask('Camo', 'PC_Box', CAMO_BOXES, 0.40, 0.45, False, 900)
    team_mask = mask('Band', 'TC_Box', TEAM_BOXES, 0.38, BAND_WEAR, True, 1400)

    colour = custom(COLOUR_CODE, ['Base', 'Camo', 'Team', 'CamoMask', 'TeamMask'], OUT.CMOT_FLOAT3, 0, -400, 'Paint')
    for output, expression, pin in (('RGB', metals[MP.MP_BASE_COLOR], 'Base'), ('RGB', camo['DesertCamo'], 'Camo'),
                                    ('', team, 'Team'), ('', camo_mask, 'CamoMask'), ('', team_mask, 'TeamMask')):
        link(expression, output, colour, pin)
    ok = MEL.connect_material_property(colour, '', MP.MP_BASE_COLOR)
    for prop, name, painted, y in ((MP.MP_METALLIC, 'Metallic', 0.0, 0), (MP.MP_ROUGHNESS, 'Roughness', PAINT_ROUGHNESS, 300)):
        armour = node(unreal.MaterialExpressionLinearInterpolate, 0, y)
        link(metals[prop], 'R', armour, 'A')
        link(camo[name], 'R', armour, 'B')
        link(camo_mask, '', armour, 'Alpha')
        band = node(unreal.MaterialExpressionLinearInterpolate, 250, y, const_b=painted)
        link(armour, '', band, 'A')
        link(team_mask, '', band, 'Alpha')
        ok = MEL.connect_material_property(band, '', prop) and ok
    # The mirrored halves of the patch need their normals mirrored too.
    flip = 0.5 / PATCH_METRES
    normal = custom('float2 T = frac(UV * %.6f) * 2.0 - 1.0;\nfloat2 Side = float2(T.x < 0.0 ? -1.0 : 1.0, T.y < 0.0 ? -1.0 : 1.0);\n'
                    'return normalize(lerp(float3(0.0, 0.0, 1.0), float3(N.xy * Side, N.z), Mask));' % flip,
                    ['UV', 'N', 'Mask'], OUT.CMOT_FLOAT3, 0, 650, 'Armour relief')
    link(uv, '', normal, 'UV')
    link(camo['Normal'], 'RGB', normal, 'N')
    link(camo_mask, '', normal, 'Mask')
    ok = MEL.connect_material_property(normal, '', MP.MP_NORMAL) and ok
    if not ok:
        raise RuntimeError('material output link failed')
    MEL.recompile_material(mat)
    log('%s made' % NAME)
    return mat


def make_instance(name, camo, team, holes, master):
    path = REFINERY + name
    if EAL.does_asset_exist(path):
        instance = load(path)
        MEL.clear_all_material_instance_parameters(instance)
    else:
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            name, REFINERY[:-1], unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(instance, master)
    for prefix, group in (('PC_Box', camo), ('TC_Box', team), ('PC_Hole', holes)):
        for index, box in enumerate(group, 1):
            for pin, corner in zip(('Min', 'Max'), box):
                param = '%s%d%s' % (prefix, index, pin)
                MEL.set_material_instance_vector_parameter_value(instance, param, unreal.LinearColor(*corner, 0))
                got = MEL.get_material_instance_vector_parameter_value(instance, param)
                if abs(got.r - corner[0]) + abs(got.g - corner[1]) + abs(got.b - corner[2]) > 0.01:
                    raise RuntimeError('%s.%s reads back %s' % (name, param, got))
    MEL.update_material_instance(instance)
    return instance


def apply_camo():
    master = make_material()
    changed = [master]
    for name, (paths, camo, team, holes) in PARTS.items():
        instance = make_instance(name, camo, team, holes, master)
        changed.append(instance)
        for path in paths:
            mesh = load(path)
            mesh.set_material(0, instance)
            log('%s -> %s' % (mesh.get_name(), [m.material_interface.get_name() for m in mesh.static_materials]))
            changed.append(mesh)
    return changed


assets = apply_camo()
if DRY_RUN:
    log('DRY RUN, nothing saved')
else:
    failed = [a.get_name() for a in assets if not EAL.save_loaded_asset(a, False)]
    log('SAVE FAILED %s' % failed if failed else 'saved %d assets' % len(assets))
log('DONE')
