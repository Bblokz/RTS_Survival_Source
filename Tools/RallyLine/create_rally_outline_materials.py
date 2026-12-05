"""Black outline for the rally point: M_RallyPointLine (dashes) and M_RallyPointMarker (marker sprites), plus the
2x line size on BP_RallyPoint.

The outline works like a text border: a fixed number of screen pixels (fwidth of the UV), so it stays as thick at
every zoom. Both materials composite "colour over black": the colour layer (alpha c) on top of the black border layer
(alpha k), so Opacity = c + k(1 - c) and Emissive = Colour * c / Opacity.

- Dashes: the border is the outer OutlinePixels of the quad.
- Marker: the border is the texture mask dilated by OutlinePixels (16 taps), hardened (OutlineHarden) so it stays solid
  where the texture fades (the arrow's shaft). Emissive is the particle colour times MarkerBrightness.
- Marker size: World Position Offset pushes every sprite vertex away from its particle centre by (MarkerScale - 1), so
  the sprites draw MarkerScale times larger. The Niagara copy's own sprite sizes are left as the original's; the
  BP_RallyPoint Niagara component is scaled 2x so the arrow's height above the ground grows with it.

Headless: UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<this file> -DisablePlugins=Fab
The Niagara copy (NS_RallyPointMarker, a duplicate of NS_Targeting_Player_Movement_INF with these two instances on
its sprite renderers) is made in the editor: Python cannot set Niagara renderer materials.
"""
import unreal

FOLDER = '/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/RallyPoint'
LINE_MAT = FOLDER + '/M_RallyPointLine'
MARKER_MAT = FOLDER + '/M_RallyPointMarker'
MARKER_MI_CIRCLE = 'MI_RallyPointMarker_Circle'
MARKER_MI_ARROW = 'MI_RallyPointMarker_Arrow'
TEXTURES = '/Game/RTS_Survival/SpecialEffects/Dependencies/RPGEffects/Textures/'
BP_PATH = FOLDER + '/BP_RallyPoint'

LINE_COLOR = unreal.LinearColor(0.0, 0.15, 0.16, 1.0)
OUTLINE_PIXELS = 2.0
OUTLINE_OPACITY = 0.95
# Particle colour (0.018, 0.80, 0.84) times this: a solid teal close to the old see-through marker's look.
MARKER_BRIGHTNESS = 0.6
# The marker's particle alpha is about 0.52; this makes its fill opaque while a fade-out still fades it.
MARKER_FILL_BOOST = 1.9
MARKER_SCALE = 2.0
# The dilated mask times this, clamped: a solid border even where the texture is faint.
OUTLINE_HARDEN = 3.0

# Twice the old line: 80 long, 60 gap, 22 wide, 160 clear of the marker.
LINE_SIZES = {'DashLength': 160.0, 'DashGap': 120.0, 'DashWidth': 44.0, 'EndClearance': 320.0}

LINE_HLSL = """
float2 PixelSize = max(fwidth(UV), 1e-6);
float2 PixelsToEdge = min(UV, 1.0 - UV) / PixelSize;
float Edge = min(PixelsToEdge.x, PixelsToEdge.y);
float Fill = saturate(Edge - OutlinePixels);
float Shape = saturate(Edge);
return float2(Fill, Shape);
"""

MARKER_HLSL = """
float2 Ddx = ddx(UV);
float2 Ddy = ddy(UV);
float2 Radius = max(abs(Ddx) + abs(Ddy), 1e-6) * OutlinePixels;
float Core = Tex.SampleGrad(TexSampler, UV, Ddx, Ddy).r;
float Dilated = Core;
[unroll] for (int i = 0; i < 16; i++)
{
    float Angle = i * 0.39269908;
    float2 Offset = float2(cos(Angle), sin(Angle)) * Radius;
    Dilated = max(Dilated, Tex.SampleGrad(TexSampler, UV + Offset, Ddx, Ddy).r);
}
return float2(Core, Dilated);
"""

mel = unreal.MaterialEditingLibrary


def log(msg):
    unreal.log_warning('[RallyOutline] ' + str(msg))


def connect(source, source_output, target, target_input):
    if not mel.connect_material_expressions(source, source_output, target, target_input):
        log('FAILED to wire {} -> {}.{}'.format(source.get_name(), target.get_name(), target_input))


def scalar(mat, name, value, x, y):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    node.set_editor_property('parameter_name', name)
    node.set_editor_property('default_value', value)
    return node


def custom(mat, code, inputs, x, y, description):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property('code', code)
    node.set_editor_property('output_type', unreal.CustomMaterialOutputType.CMOT_FLOAT2)
    node.set_editor_property('description', description)
    custom_inputs = []
    for name in inputs:
        entry = unreal.CustomInput()
        entry.set_editor_property('input_name', name)
        custom_inputs.append(entry)
    node.set_editor_property('inputs', custom_inputs)
    return node


def mask(mat, source, channel, x, y):
    node = mel.create_material_expression(mat, unreal.MaterialExpressionComponentMask, x, y)
    for c in 'rgba':
        node.set_editor_property(c, c == channel)
    connect(source, '', node, '')
    return node


def binary(mat, cls, a, b, x, y):
    node = mel.create_material_expression(mat, cls, x, y)
    connect(a[0], a[1], node, 'A')
    connect(b[0], b[1], node, 'B')
    return node


def composite(mat, colour, fill_alpha, border_alpha, x):
    """Opacity = c + k(1 - c); Emissive = Colour * c / max(Opacity, eps). Wires both material outputs."""
    one_minus_c = mel.create_material_expression(mat, unreal.MaterialExpressionOneMinus, x, 200)
    connect(fill_alpha[0], fill_alpha[1], one_minus_c, '')
    k_part = binary(mat, unreal.MaterialExpressionMultiply, border_alpha, (one_minus_c, ''), x + 150, 200)
    opacity = binary(mat, unreal.MaterialExpressionAdd, fill_alpha, (k_part, ''), x + 300, 200)
    safe = mel.create_material_expression(mat, unreal.MaterialExpressionMax, x + 450, 300)
    connect(opacity, '', safe, 'A')
    safe.set_editor_property('const_b', 0.0001)
    ratio = binary(mat, unreal.MaterialExpressionDivide, fill_alpha, (safe, ''), x + 600, 100)
    emissive = binary(mat, unreal.MaterialExpressionMultiply, colour, (ratio, ''), x + 750, 0)
    log('emissive wired=' + str(mel.connect_material_property(emissive, '', unreal.MaterialProperty.MP_EMISSIVE_COLOR)))
    log('opacity wired=' + str(mel.connect_material_property(opacity, '', unreal.MaterialProperty.MP_OPACITY)))


def reset_material(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mat = unreal.load_asset(path)
        mel.delete_all_material_expressions(mat)
        return mat
    folder, name = path.rsplit('/', 1)
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, folder, unreal.Material,
                                                                   unreal.MaterialFactoryNew())


def set_unlit_translucent(mat):
    mat.set_editor_property('shading_model', unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property('blend_mode', unreal.BlendMode.BLEND_TRANSLUCENT)
    mat.set_editor_property('translucency_pass', unreal.MaterialTranslucencyPass.MTP_AFTER_DOF)


def build_line_material():
    mat = reset_material(LINE_MAT)
    set_unlit_translucent(mat)
    mat.set_editor_property('used_with_instanced_static_meshes', True)

    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1600, 0)
    px = scalar(mat, 'OutlinePixels', OUTLINE_PIXELS, -1600, 150)
    shape = custom(mat, LINE_HLSL, ['UV', 'OutlinePixels'], -1350, 0, 'DashFillAndShape')
    connect(uv, '', shape, 'UV')
    connect(px, '', shape, 'OutlinePixels')
    fill = mask(mat, shape, 'r', -1100, -100)
    outer = mask(mat, shape, 'g', -1100, 100)

    opacity_param = scalar(mat, 'Opacity', 1.0, -1100, 250)
    outline_param = scalar(mat, 'OutlineOpacity', OUTLINE_OPACITY, -1100, 400)
    c = binary(mat, unreal.MaterialExpressionMultiply, (fill, ''), (opacity_param, ''), -900, 0)
    k = binary(mat, unreal.MaterialExpressionMultiply, (outer, ''), (outline_param, ''), -900, 250)

    color = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, -1100, -350)
    color.set_editor_property('parameter_name', 'Color')
    color.set_editor_property('default_value', LINE_COLOR)
    intensity = scalar(mat, 'Intensity', 1.0, -1100, -200)
    # VectorParameter's RGB output has an empty name ('RGB' silently fails to connect).
    colour = binary(mat, unreal.MaterialExpressionMultiply, (color, ''), (intensity, ''), -900, -300)

    composite(mat, (colour, ''), (c, ''), (k, ''), -700)
    mel.recompile_material(mat)
    log('line material saved=' + str(unreal.EditorAssetLibrary.save_asset(LINE_MAT, only_if_is_dirty=False)))


def build_marker_material():
    mat = reset_material(MARKER_MAT)
    set_unlit_translucent(mat)
    mat.set_editor_property('used_with_niagara_sprites', True)

    tex = mel.create_material_expression(mat, unreal.MaterialExpressionTextureObjectParameter, -1700, 0)
    tex.set_editor_property('parameter_name', 'Texture')
    tex.set_editor_property('texture', unreal.load_asset(TEXTURES + 'T_Movement_Arrows'))
    uv = mel.create_material_expression(mat, unreal.MaterialExpressionTextureCoordinate, -1700, 150)
    px = scalar(mat, 'OutlinePixels', OUTLINE_PIXELS, -1700, 250)
    sample = custom(mat, MARKER_HLSL, ['Tex', 'UV', 'OutlinePixels'], -1400, 0, 'MaskAndDilated')
    connect(tex, '', sample, 'Tex')
    connect(uv, '', sample, 'UV')
    connect(px, '', sample, 'OutlinePixels')
    core = mask(mat, sample, 'r', -1150, -50)
    dilated = mask(mat, sample, 'g', -1150, 150)

    particle = mel.create_material_expression(mat, unreal.MaterialExpressionParticleColor, -1400, -350)
    boost = scalar(mat, 'MarkerFillBoost', MARKER_FILL_BOOST, -1400, -200)
    alpha = binary(mat, unreal.MaterialExpressionMultiply, (particle, 'A'), (boost, ''), -1150, -250)
    alpha_sat = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, -1000, -250)
    connect(alpha, '', alpha_sat, '')

    c = binary(mat, unreal.MaterialExpressionMultiply, (core, ''), (alpha_sat, ''), -850, -50)
    outline_param = scalar(mat, 'OutlineOpacity', OUTLINE_OPACITY, -1000, 300)
    harden = scalar(mat, 'OutlineHarden', OUTLINE_HARDEN, -1150, 350)
    hardened = binary(mat, unreal.MaterialExpressionMultiply, (dilated, ''), (harden, ''), -1000, 150)
    hardened_sat = mel.create_material_expression(mat, unreal.MaterialExpressionSaturate, -900, 150)
    connect(hardened, '', hardened_sat, '')
    k_shape = binary(mat, unreal.MaterialExpressionMultiply, (hardened_sat, ''), (outline_param, ''), -850, 200)
    k = binary(mat, unreal.MaterialExpressionMultiply, (k_shape, ''), (alpha_sat, ''), -700, 200)

    brightness = scalar(mat, 'MarkerBrightness', MARKER_BRIGHTNESS, -1150, -450)
    colour = binary(mat, unreal.MaterialExpressionMultiply, (particle, 'RGB'), (brightness, ''), -850, -400)

    composite(mat, (colour, ''), (c, ''), (k, ''), -600)

    # Size: offset = (vertex - particle centre) * (MarkerScale - 1).
    world_pos = mel.create_material_expression(mat, unreal.MaterialExpressionWorldPosition, -900, 600)
    particle_pos = mel.create_material_expression(mat, unreal.MaterialExpressionParticlePositionWS, -900, 700)
    from_centre = binary(mat, unreal.MaterialExpressionSubtract, (world_pos, ''), (particle_pos, ''), -700, 650)
    scale = scalar(mat, 'MarkerScale', MARKER_SCALE, -900, 800)
    grow = mel.create_material_expression(mat, unreal.MaterialExpressionSubtract, -700, 800)
    connect(scale, '', grow, 'A')
    grow.set_editor_property('const_b', 1.0)
    offset = binary(mat, unreal.MaterialExpressionMultiply, (from_centre, ''), (grow, ''), -500, 700)
    offset.set_editor_property('desc', 'MarkerScaleOffset')
    # Python's MaterialProperty has no World Position Offset: wire this node's output to it in the editor
    # (UECP connect_material_nodes, node_index -1 / WorldPositionOffset).
    log('wpo node ready (wire by hand): ' + offset.get_name())
    mel.recompile_material(mat)
    log('marker material saved=' + str(unreal.EditorAssetLibrary.save_asset(MARKER_MAT, only_if_is_dirty=False)))
    return mat


def make_instance(parent, name, texture_name):
    path = FOLDER + '/' + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        mi = unreal.load_asset(path)
    else:
        mi = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.MaterialInstanceConstant,
                                                                     unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, parent)
    mel.set_material_instance_texture_parameter_value(mi, 'Texture', unreal.load_asset(TEXTURES + texture_name))
    log(name + ' saved=' + str(unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)))


def resize_line():
    bp = unreal.load_asset(BP_PATH)
    cdo = unreal.get_default_object(bp.generated_class())
    for name, value in LINE_SIZES.items():
        cdo.set_editor_property(name, value)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    log('BP line sizes ' + str({name: cdo.get_editor_property(name) for name in LINE_SIZES}))
    log('BP saved=' + str(unreal.EditorAssetLibrary.save_asset(BP_PATH, only_if_is_dirty=False)))


build_line_material()
marker = build_marker_material()
make_instance(marker, MARKER_MI_CIRCLE, 'T_Movement_Arrows')
make_instance(marker, MARKER_MI_ARROW, 'T_Movement_Arrow')
resize_line()
