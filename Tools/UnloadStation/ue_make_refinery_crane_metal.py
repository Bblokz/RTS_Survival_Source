# Creates M_RefineryCrane_TankMetal: the bare metal of the refinery's twin gas tanks (M_OilTanks3) for the unload cranes.
# M_OilTanks3 is a baked atlas (danger labels, stretched padding), so it cannot tile over the cranes' cube-projected UVs
# (1 UV per metre). This material samples the same base colour, metallic and roughness textures, but folds (mirror-tiles)
# the UVs into one clean patch of the tank domes, at the texel size of the tanks (0.073 UV per metre).
# Headless: UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi
# Does nothing when the material already exists.
import unreal

DST = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/GerEco/OpelBlitz_Ref/UnloadCrane'
NAME = 'M_RefineryCrane_TankMetal'
TANK = '/Game/RTS_Survival/Meshes/RustedRefinery/Refinery/textures/M_OilTanks3'
TANK_UV_PER_METRE = 0.073
PATCH_MIN = (0.075, 0.585)
PATCH_SIZE = (0.125, 0.105)
LOG = 'RTS_CRANE_METAL'
MEL = unreal.MaterialEditingLibrary
PROPS = [('MP_BASE_COLOR', -300), ('MP_METALLIC', 0), ('MP_ROUGHNESS', 300)]


def log(msg):
    unreal.log_warning('%s %s' % (LOG, msg))


def link(source, target, pin):
    if not MEL.connect_material_expressions(source, '', target, pin):
        raise RuntimeError('link failed: %s -> %s.%s' % (source.get_name(), target.get_name(), pin))


def make_material():
    tank = unreal.load_asset(TANK)
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DST, unreal.Material, unreal.MaterialFactoryNew())

    def node(cls, x, y, **props):
        expression = MEL.create_material_expression(mat, cls, x, y)
        for key, value in props.items():
            expression.set_editor_property(key, value)
        return expression

    def pair(value, x, y):
        return node(unreal.MaterialExpressionConstant2Vector, x, y, r=value[0], g=value[1])

    def join(cls, a, b, x, y):
        expression = node(cls, x, y)
        link(a, expression, 'A')
        link(b, expression, 'B')
        return expression

    # Triangle wave: abs(frac(uv * scale) * 2 - 1) runs 1..0..1 over two patch lengths, so the patch mirrors at its edges.
    uv = node(unreal.MaterialExpressionTextureCoordinate, -1900, 0)
    scale = pair([TANK_UV_PER_METRE / (2.0 * size) for size in PATCH_SIZE], -1900, 150)
    scaled = join(unreal.MaterialExpressionMultiply, uv, scale, -1650, 0)
    frac = node(unreal.MaterialExpressionFrac, -1500, 0)
    link(scaled, frac, '')
    doubled = join(unreal.MaterialExpressionMultiply, frac, pair((2.0, 2.0), -1500, 150), -1350, 0)
    centred = join(unreal.MaterialExpressionSubtract, doubled, pair((1.0, 1.0), -1350, 150), -1200, 0)
    fold = node(unreal.MaterialExpressionAbs, -1050, 0)
    link(centred, fold, '')
    sized = join(unreal.MaterialExpressionMultiply, fold, pair(PATCH_SIZE, -1050, 150), -900, 0)
    patch_uv = join(unreal.MaterialExpressionAdd, sized, pair(PATCH_MIN, -900, 150), -750, 0)
    for prop_name, y in PROPS:
        prop = getattr(unreal.MaterialProperty, prop_name)
        source = MEL.get_material_property_input_node(tank, prop)
        sample = node(unreal.MaterialExpressionTextureSample, -450, y, texture=source.get_editor_property('texture'),
                      sampler_type=source.get_editor_property('sampler_type'))
        link(patch_uv, sample, 'UVs')
        if not MEL.connect_material_property(sample, 'RGB', prop):
            raise RuntimeError('output link failed: %s' % prop_name)
    MEL.recompile_material(mat)
    return mat


if unreal.EditorAssetLibrary.does_asset_exist(DST + '/' + NAME):
    log('exists, nothing done')
else:
    material = make_material()
    log('nodes=%d' % MEL.get_num_material_expressions(material))
    for prop_name, _ in PROPS:
        sample = MEL.get_material_property_input_node(material, getattr(unreal.MaterialProperty, prop_name))
        log('%s <- %s' % (prop_name, sample.get_editor_property('texture').get_path_name()))
    log('saved %s' % unreal.EditorAssetLibrary.save_loaded_asset(material, False))
log('DONE')
