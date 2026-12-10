"""Author and save the two Radixite breathing ground Blueprint kits in Unreal."""

from pathlib import Path

import unreal


ROOT = Path(__file__).resolve().parents[3] / "Saved" / "RadixiteBreathingGround" / "Source"
HOME = "/Game/RTS_Survival/Blueprints/Environment/AmbientFx/RadixiteBreathingGround"
CONCRETE = "/Game/RTS_Survival/StarterContent/Textures/T_Concrete_Poured"
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
ASSETS = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary
FLOAT4 = unreal.CustomMaterialOutputType.CMOT_FLOAT4


FISSURE = """
float2 p = (UV - 0.5) * float2(1.0, 0.375);
float stepX = saturate(UV.x) * 13.0;
float cell = floor(stepX);
float start = frac(sin((cell + 3.2) * 43.378) * 17819.43);
float finish = frac(sin((cell + 4.2) * 43.378) * 17819.43);
float path = 0.040 * sin(10.0 * p.x) + 0.030 * (lerp(start, finish, frac(stepX)) - 0.5);
float lengthFade = smoothstep(0.0, 0.115, UV.x) * smoothstep(1.0, 0.88, UV.x);
float distance = abs(p.y - path);
float gap = 1.0 - smoothstep(0.005, 0.0105, distance);
float vein = 1.0 - smoothstep(0.0014, 0.0055, distance);
float halo = 1.0 - smoothstep(0.003, 0.019, distance);
float branches = 0.0;
[unroll] for (int branch = 0; branch < 3; ++branch)
{
    float x = 0.19 + branch * 0.25;
    float node = x * 13.0;
    float xCell = floor(node);
    float nodeY = 0.04 * sin(10.0 * (x - 0.5)) + 0.03 * (lerp(
        frac(sin((xCell + 3.2) * 43.378) * 17819.43),
        frac(sin((xCell + 4.2) * 43.378) * 17819.43), frac(node)) - 0.5);
    float2 origin = float2(x - 0.5, nodeY);
    float2 end = float2(0.090, (branch == 1) ? -0.073 : 0.064);
    float t = saturate(dot(p - origin, end) / dot(end, end));
    float d = length(p - origin - end * t + float2(0.0, 0.0035 * sin(t * 20.0)));
    branches = max(branches, (1.0 - smoothstep(0.001, 0.005, d)) * (1.0 - t));
}
float flash = Amount * (0.79 + 0.21 * cos(29.0 * p.x + start));
float power = (vein + 0.40 * branches + 0.13 * halo) * flash * lengthFade;
float alpha = saturate((gap * 0.74 + branches * 0.49 + halo * 0.17 * Amount) * lengthFade);
return float4(float3(0.019, 0.015, 0.013) + float3(0.07, 1.56, 0.25) * power, alpha);
"""

SEAM = """
float2 edge = abs(UV - 0.5);
float dist = abs(max(edge.x - 0.451, edge.y - 0.452));
float thin = 1.0 - smoothstep(0.013, 0.052, dist);
float spill = 1.0 - smoothstep(0.018, 0.112, dist);
float boundary = 1.0 - smoothstep(0.48, 0.50, max(edge.x, edge.y));
float variation = lerp(0.59, 1.0, saturate(0.5 + 0.5 * sin(UV.x * 26.0 + cos(UV.y * 22.0))));
float energy = Amount * variation * (1.55 * thin + 0.35 * spill);
return float4(float3(0.075, 1.68, 0.36) * energy,
              saturate(Amount * boundary * (0.74 * thin + 0.34 * spill)));
"""

VAPOR = """
struct MistNoise
{
    float Hash(float2 p)
    {
        return frac(sin(dot(p, float2(127.1, 311.7))) * 43758.5453);
    }
    float Field(float2 p)
    {
        float2 i = floor(p);
        float2 f = frac(p);
        float2 u = f*f*(3.0 - 2.0*f);
        return lerp(lerp(Hash(i), Hash(i + float2(1,0)), u.x),
                    lerp(Hash(i + float2(0,1)), Hash(i + 1), u.x), u.y);
    }
};
MistNoise noise;
float2 uv = UV - 0.5;
float2 moving = uv * float2(10.0, 5.2) + float2(-0.15, -0.78) * BreathTime;
float curl = noise.Field(moving * 0.77) - 0.5;
float cloud = noise.Field(moving + float2(curl, 1.4 * curl)) * 0.59
    + noise.Field(moving * 2.23 + float2(0.0, BreathTime * 0.18)) * 0.28
    + noise.Field(moving * 4.91) * 0.13;
float shape = saturate(1.0 - length(float2(uv.x * 2.12, uv.y * 2.43 + 0.19 * sin(uv.x * 8.0))));
float feather = pow(shape, 1.27);
float opacity = smoothstep(0.18, 0.62, cloud) * feather * Amount * Tint.a;
return float4(Tint.rgb * lerp(0.65, 1.4, cloud), opacity);
"""


def save(asset):
    if not ASSETS.save_loaded_asset(asset, only_if_is_dirty=False):
        raise RuntimeError(f"Unable to save {asset.get_name()}")


def get_or_create(folder, name, cls, factory):
    path = f"{HOME}/{folder + '/' if folder else ''}{name}"
    asset = unreal.load_asset(path) if ASSETS.does_asset_exist(path) else None
    if asset is None:
        asset = TOOLS.create_asset(name, path.rsplit("/", 1)[0], cls, factory)
    if asset is None:
        raise RuntimeError(f"Unable to create {path}")
    return asset


def material(name, translucent=False):
    asset = get_or_create("Materials", name, unreal.Material, unreal.MaterialFactoryNew())
    MAT.delete_all_material_expressions(asset)
    if translucent:
        asset.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
        asset.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
        asset.set_editor_property("two_sided", True)
    return asset


def node(mat, cls, x, y, **properties):
    expression = MAT.create_material_expression(mat, cls, x, y)
    for name, value in properties.items():
        expression.set_editor_property(name, value)
    return expression


def connect(source, target, inlet, outlet=""):
    if not MAT.connect_material_expressions(source, outlet, target, inlet):
        raise RuntimeError(f"Can't connect {source.get_name()} to {inlet}")


def output(source, slot, outlet=""):
    if not MAT.connect_material_property(source, outlet, slot):
        raise RuntimeError(f"Can't connect {source.get_name()} to {slot}")


def custom(mat, source, output_type, x, y, inputs, description):
    function = node(mat, unreal.MaterialExpressionCustom, x, y, code=source, output_type=output_type,
                    description=description)
    slots = []
    for name in inputs:
        slot = unreal.CustomInput()
        slot.set_editor_property("input_name", name)
        slots.append(slot)
    function.set_editor_property("inputs", slots)
    for name, expression in inputs.items():
        connect(expression, function, name)
    return function


def finish_material(mat):
    MAT.layout_material_expressions(mat)
    MAT.recompile_material(mat)
    save(mat)


def effect_material(name, code, tint=None):
    mat = material(name, translucent=True)
    uv = node(mat, unreal.MaterialExpressionTextureCoordinate, -640, -200)
    amount = node(mat, unreal.MaterialExpressionScalarParameter, -640, -80,
                  parameter_name="Amount", default_value=0.0)
    inputs = {"UV": uv, "Amount": amount}
    if tint is not None:
        inputs["BreathTime"] = node(mat, unreal.MaterialExpressionScalarParameter, -640, 40,
                                    parameter_name="BreathTime", default_value=0.0)
        tint_const = node(mat, unreal.MaterialExpressionConstant4Vector, -640, 160,
                          constant=unreal.LinearColor(*tint))
        inputs["Tint"] = tint_const
    rgba = custom(mat, code, FLOAT4, -360, -80, inputs, "Radixite surface effect")
    rgb = node(mat, unreal.MaterialExpressionComponentMask, -70, -120, r=True, g=True, b=True, a=False)
    alpha = node(mat, unreal.MaterialExpressionComponentMask, -70, 80, r=False, g=False, b=False, a=True)
    connect(rgba, rgb, "")
    connect(rgba, alpha, "")
    output(rgb, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    output(alpha, unreal.MaterialProperty.MP_OPACITY)
    finish_material(mat)
    return mat


def prop_material(name, tint, roughness, metallic, textured=True):
    mat = material(name)
    base = node(mat, unreal.MaterialExpressionConstant3Vector, -480, -150,
                constant=unreal.LinearColor(*tint, 1.0))
    if textured:
        color_tex = node(mat, unreal.MaterialExpressionTextureSample, -760, -100,
                         texture=unreal.load_asset(CONCRETE + "_D"))
        detail = node(mat, unreal.MaterialExpressionMultiply, -200, -100)
        connect(color_tex, detail, "A", "RGB")
        connect(base, detail, "B")
        base = detail
        normal = node(mat, unreal.MaterialExpressionTextureSample, -600, 210,
                      texture=unreal.load_asset(CONCRETE + "_N"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        output(normal, unreal.MaterialProperty.MP_NORMAL, "RGB")
    output(base, unreal.MaterialProperty.MP_BASE_COLOR)
    for index, (slot, value) in enumerate(((unreal.MaterialProperty.MP_ROUGHNESS, roughness),
                                          (unreal.MaterialProperty.MP_METALLIC, metallic))):
        output(node(mat, unreal.MaterialExpressionConstant, -350, 60 + 110 * index, r=value), slot)
    finish_material(mat)
    return mat


def import_source(folder, filename, cls, options=None):
    path = f"{HOME}/{folder}/{filename.stem}"
    if ASSETS.does_asset_exist(path):
        return unreal.load_asset(path)
    task = unreal.AssetImportTask()
    task.filename = str(filename)
    task.destination_name = filename.stem
    task.destination_path = f"{HOME}/{folder}"
    task.automated = True
    task.save = False
    if options:
        task.options = options
    TOOLS.import_asset_tasks([task])
    return next(asset for asset in task.get_objects() if isinstance(asset, cls))


def mesh(name, surfaces):
    options = unreal.FbxImportUI()
    options.import_materials = False
    options.import_textures = False
    options.import_as_skeletal = False
    options.automated_import_should_detect_type = False
    options.mesh_type_to_import = unreal.FBXImportType.FBXIT_STATIC_MESH
    mesh_options = options.static_mesh_import_data
    mesh_options.auto_generate_collision = False
    mesh_options.combine_meshes = True
    mesh_options.build_nanite = False
    mesh_options.generate_lightmap_u_vs = False
    mesh_options.convert_scene_unit = True
    obj = import_source("Meshes", ROOT / f"{name}.fbx", unreal.StaticMesh, options)
    for index, slot in enumerate(obj.get_editor_property("static_materials")):
        obj.set_material(index, surfaces[str(slot.get_editor_property("material_slot_name"))])
    save(obj)
    return obj


def attenuation():
    asset = get_or_create("Audio", "ATT_RadixiteBreath", unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    settings = asset.get_editor_property("attenuation")
    for name, value in (("attenuate", True), ("spatialize", True), ("falloff_distance", 3250.0),
                        ("attenuation_shape_extents", unreal.Vector(350.0, 0.0, 0.0))):
        settings.set_editor_property(name, value)
    asset.set_editor_property("attenuation", settings)
    save(asset)
    return asset


def sound(name, att):
    wave = import_source("Audio", ROOT / f"{name}.wav", unreal.SoundWave)
    wave.set_editor_property("attenuation_settings", att)
    wave.set_editor_property("looping", False)
    wave.set_editor_property("volume", 0.55)
    wave.set_editor_property("sound_class_object", unreal.load_asset(
        "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"))
    save(wave)
    return wave


def blueprint(name, style, surface, vapor, foley, tile=None, drain=None):
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.RadixiteBreathingGround)
    asset = get_or_create("", name, unreal.Blueprint, factory)
    cdo = unreal.get_default_object(asset.generated_class())
    for field, value in (
        ("m_style", style), ("m_surface_card_mesh", unreal.load_asset("/Engine/BasicShapes/Plane")),
        ("m_surface_material", surface), ("m_vapor_material", vapor), ("m_breath_sound", foley),
        ("m_tile_mesh", tile), ("m_drain_mesh", drain),
    ):
        cdo.set_editor_property(field, value)
    unreal.BlueprintEditorLibrary.compile_blueprint(asset)
    save(asset)
    unreal.log(f"RADIXITE BREATH ASSET SAVED {asset.get_path_name()}")


def main():
    concrete = prop_material("M_RadixiteWetSlab", (0.38, 0.43, 0.40), 0.38, 0.0)
    rust = prop_material("M_RadixiteDrainRust", (0.45, 0.20, 0.10), 0.56, 0.33)
    shadow = prop_material("M_RadixiteDrainShadow", (0.012, 0.014, 0.012), 0.78, 0.0, textured=False)
    tile = mesh("SM_RadixitePressureSlab", {"WetConcrete": concrete})
    drain = mesh("SM_RadixitePressureDrain", {"DrainRust": rust, "DrainShadow": shadow})
    crack = effect_material("M_RadixiteDustFissure", FISSURE)
    seam = effect_material("M_RadixiteTileSeam", SEAM)
    dust = effect_material("M_RadixiteDustSigh", VAPOR, (0.46, 0.41, 0.31, 0.91))
    vapor = effect_material("M_RadixiteTileVapor", VAPOR, (0.18, 0.55, 0.25, 0.91))
    att = attenuation()
    blueprint("BP_RadixiteDustSigh", unreal.RadixiteBreathStyle.DUST_SIGH, crack, dust,
              sound("S_RadixiteDustSigh", att))
    blueprint("BP_RadixitePressureTiles", unreal.RadixiteBreathStyle.PRESSURE_TILES, seam, vapor,
              sound("S_RadixitePressureTiles", att), tile, drain)


main()
