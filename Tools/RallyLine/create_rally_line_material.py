"""Create M_RallyPointLine (dash material for the rally point line) and assign it to BP_RallyPoint.

Unlit translucent, like the marker's M_Decal: emissive = Color * Intensity, opacity = soft-edged quad * Opacity.
The dash shape comes from the instance scale (ARTSRallyPointActor), so the mask only softens the four edges.

Headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<this file> -nullrhi -DisablePlugins=Fab
"""
import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/RallyPoint'
MAT_NAME = 'M_RallyPointLine'
BP_PATH = FOLDER + '/BP_RallyPoint'
# Linear teal of the marker's particle colour (marker rim renders about sRGB 0,108,113).
COLOR = unreal.LinearColor(0.0, 0.15, 0.16, 1.0)
INTENSITY = 1.0
OPACITY = 0.85
# Fraction of the half-extent kept fully opaque before the edge fade starts (length, width).
EDGE_START_U = 0.55
EDGE_START_V = 0.35

mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log_warning('[RallyLine] ' + str(msg))


def connect(source, source_output, target, target_input):
    if not mel.connect_material_expressions(source, source_output, target, target_input):
        log('FAILED to wire {} -> {}.{}'.format(source.get_name(), target.get_name(), target_input))


def edge_mask(mat, uv, mask_channel, edge_start, x):
    """1 - saturate((abs(uv - 0.5) * 2 - edge_start) / (1 - edge_start)), for one UV channel."""
    comp = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, 0)
    comp.set_editor_property('r', mask_channel == 'r')
    comp.set_editor_property('g', mask_channel == 'g')
    connect(uv, '', comp, '')
    centred = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, x + 150, 0)
    centred.set_editor_property('const_b', 0.5)
    connect(comp, '', centred, 'A')
    absolute = mel.create_material_expression(mat, unreal.MaterialExpressionAbs, x + 300, 0)
    connect(centred, '', absolute, '')
    doubled = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, x + 450, 0)
    doubled.set_editor_property('const_b', 2.0)
    connect(absolute, '', doubled, 'A')
    shifted = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, x + 600, 0)
    shifted.set_editor_property('const_b', edge_start)
    connect(doubled, '', shifted, 'A')
    scaled = mel.create_material_expression(mat, unreal.MaterialExpressionDivide, x + 750, 0)
    scaled.set_editor_property('const_b', 1.0 - edge_start)
    connect(shifted, '', scaled, 'A')
    inverted = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, x + 900, 0)
    sat = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, x + 1050, 0)
    connect(scaled, '', sat, '')
    connect(sat, '', inverted, '')
    return inverted


def build_material():
    path = FOLDER + '/' + MAT_NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        # Rebuild in place so BP_RallyPoint keeps its reference.
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
    else:
        mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(MAT_NAME, FOLDER, unreal.Material,
                                                                      unreal.MaterialFactoryNew())
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('used_with_instanced_static_meshes', True)

    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1800, 0)
    mask_u = edge_mask(mat, uv, 'r', EDGE_START_U, -1600)
    mask_v = edge_mask(mat, uv, 'g', EDGE_START_V, -1600)
    mask_v.set_editor_property('material_expression_editor_y', 250)
    mask = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -400, 100)
    connect(mask_u, '', mask, 'A')
    connect(mask_v, '', mask, 'B')

    opacity_param = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -400, 250)
    opacity_param.set_editor_property('parameter_name', 'Opacity')
    opacity_param.set_editor_property('default_value', OPACITY)
    opacity = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, 150)
    connect(mask, '', opacity, 'A')
    connect(opacity_param, '', opacity, 'B')
    log('opacity wired=' + str(mel.connect_material_property(opacity, '', unreal.MaterialProperty.MP_OPACITY)))

    color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -400, -250)
    color.set_editor_property('parameter_name', 'Color')
    color.set_editor_property('default_value', COLOR)
    intensity = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -400, -100)
    intensity.set_editor_property('parameter_name', 'Intensity')
    intensity.set_editor_property('default_value', INTENSITY)
    emissive = mel.create_material_expression(mat, unreal.MaterialExpressionMultiply, -200, -200)
    # VectorParameter's first output is the RGB one and has an empty name ('RGB' silently fails to connect).
    connect(color, '', emissive, 'A')
    connect(intensity, '', emissive, 'B')
    log('emissive wired=' + str(mel.connect_material_property(emissive, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)))

    mel.recompile_material(mat)
    log('material saved=' + str(unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)))
    return mat


def assign(mat):
    bp = unreal.load_asset(BP_PATH)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property('DashMaterial', mat)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    log('BP DashMaterial=' + str(cdo.get_editor_property('DashMaterial')) +
        ' mesh=' + str(cdo.get_editor_property('DashMesh')))
    log('BP saved=' + str(unreal.EditorAssetLibrary.save_asset(BP_PATH, only_if_is_dirty=False)))


assign(build_material())
