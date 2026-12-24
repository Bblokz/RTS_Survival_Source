"""M_BF_TeamPaint: worn painted steel in the player's team colour, shared by the Breakthrough buildings (2026-12-23).

FRTS_TeamColor writes the colour to custom primitive data 4-7 (7 = weight). Weight 0, which is also what an unset slot reads, shows the
faction's Dunkelgelb; weight 1 the team colour with the same grime and scuffs. Tiling FieldSteel set: its ORM blue marks the scuffs.
Headless: UnrealEditor-Cmd RTS_Survival.uproject -run=pythonscript -script=<this file>. Creates the asset, or updates an existing one in place.
"""
import unreal

SHARED = '/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/BreakthroughShared'
NAME = 'M_BF_TeamPaint'
MEL = unreal.MaterialEditingLibrary
MP = unreal.MaterialProperty
F1, F3 = unreal.CustomMaterialOutputType.CMOT_FLOAT1, unreal.CustomMaterialOutputType.CMOT_FLOAT3

# The steel's brightness stays in the paint as grime (gamma space, as the unload cranes' paint).
PAINT = """float3 S = pow(max(Steel, 0.0), 1.0 / 2.2);
float Lum = dot(S, float3(0.30, 0.59, 0.11));
float Grime = clamp(0.92 + 1.6 * (Lum - 0.246), 0.80, 1.0);    // soft: 4.0 read as chipboard on the pale coat
float3 Coat = lerp(pow(saturate(Base), 1.0 / 2.2), pow(saturate(Team), 1.0 / 2.2) * 0.86, saturate(TeamWeight));
return lerp(pow(max(Coat * Grime, 0.0), 2.2), Steel * SteelGain, Worn);"""
WEAR_AMOUNT = 0.6
WORN = "return smoothstep(0.15, 0.55, Metal) * WearAmount;"


def update(mat):
    """Brings an existing asset to this script's paint maths, defaults and usage flags without rebuilding its graph."""
    paint = MEL.get_material_property_input_node(mat, MP.MP_BASE_COLOR)
    paint.set_editor_property('code', PAINT)
    pins = [str(pin.get_editor_property('input_name')) for pin in paint.get_editor_property('inputs')]
    worn = MEL.get_inputs_for_material_expression(mat, paint)[pins.index('Worn')]
    wear = MEL.get_inputs_for_material_expression(mat, worn)[1]
    if str(wear.get_editor_property('parameter_name')) != 'WearAmount':
        raise RuntimeError('unexpected graph')
    wear.set_editor_property('default_value', WEAR_AMOUNT)
    MEL.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)    # airbase dome, vault crane
    MEL.recompile_material(mat)
    unreal.log('RESULT updated, skeletal %s, wear %s, saved %s' % (mat.get_editor_property('used_with_skeletal_mesh'),
               wear.get_editor_property('default_value'), unreal.EditorAssetLibrary.save_loaded_asset(mat, False)))


def build():
    path = SHARED + '/' + NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        update(unreal.load_asset(path))
        return
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, SHARED, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls, x, y, **props):
        expression = MEL.create_material_expression(mat, cls, x, y)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def custom(code, out, x, y, **pins):
        inputs = []
        for name in pins:
            pin = unreal.CustomInput()
            pin.set_editor_property('input_name', name)
            inputs.append(pin)
        expression = node(unreal.MaterialExpressionCustom, x, y, code=code, output_type=out, inputs=inputs)
        for name, (source, output) in pins.items():
            if not MEL.connect_material_expressions(source, output, expression, name):
                raise RuntimeError('link failed ' + name)
        return expression

    def scalar(name, value, y):
        return node(unreal.MaterialExpressionScalarParameter, -900, y, parameter_name=name, group='TeamPaint', default_value=value)

    def sample(suffix, kind, y):
        texture = unreal.load_asset(SHARED + '/Textures/T_BF_Radar_FieldSteel_' + suffix)
        return node(unreal.MaterialExpressionTextureSample, -900, y, texture=texture, sampler_type=kind)

    steel = sample('BaseColor', unreal.MaterialSamplerType.SAMPLERTYPE_COLOR, -600)
    orm = sample('ORM', unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, -300)
    normal = sample('NormalDX', unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL, 0)
    base = node(unreal.MaterialExpressionVectorParameter, -900, 300, parameter_name='BaseCoat', group='TeamPaint',
                default_value=unreal.LinearColor(0.34, 0.25, 0.105, 1))
    team = node(unreal.MaterialExpressionVectorParameter, -900, 550, parameter_name='TeamColor', group='TeamColor',
                default_value=unreal.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=4)
    worn = custom(WORN, F1, -450, -300, Metal=(orm, 'B'), WearAmount=(scalar('WearAmount', WEAR_AMOUNT, 800), ''))
    paint = custom(PAINT, F3, -100, -500, Steel=(steel, 'RGB'), Base=(base, ''), Team=(team, ''), TeamWeight=(team, 'A'),
                   Worn=(worn, ''), SteelGain=(scalar('SteelGain', 3.0, 950), ''))
    for source, output, prop in ((paint, '', MP.MP_BASE_COLOR), (worn, '', MP.MP_METALLIC), (orm, 'G', MP.MP_ROUGHNESS),
                                 (normal, 'RGB', MP.MP_NORMAL)):
        if not MEL.connect_material_property(source, output, prop):
            raise RuntimeError('output failed %s' % prop)
    MEL.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)    # airbase dome, vault crane
    MEL.recompile_material(mat)
    unreal.log('RESULT built, saved %s' % unreal.EditorAssetLibrary.save_loaded_asset(mat, False))


build()
