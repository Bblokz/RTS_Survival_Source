"""Builds M_VEL_LowHaze (run as a commandlet with -AllowCommandletRendering, never with a map loaded).
Unlit, translucent, one world-aligned noise that drifts, round soft edge, fades where it meets geometry."""
import unreal

FOLDER, NAME = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain", "M_VEL_LowHaze"
mel = unreal.MaterialEditingLibrary
path = FOLDER + "/" + NAME
if unreal.EditorAssetLibrary.does_asset_exist(path):
    mat = unreal.load_asset(path)
    mel.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)


def node(cls, x, y, **props):
    e = mel.create_material_expression(mat, getattr(unreal, "MaterialExpression" + cls), x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, b, pin, out=""):
    if not mel.connect_material_expressions(a, out, b, pin):
        raise RuntimeError("link failed %s -> %s.%s" % (a.get_name(), b.get_name(), pin))


colour = node("VectorParameter", -500, -200, parameter_name="HazeColor", default_value=unreal.LinearColor(0.050, 0.068, 0.100, 1.0))
opacity = node("ScalarParameter", -900, 500, parameter_name="HazeOpacity", default_value=0.30)
wp = node("WorldPosition", -2000, 0)
xy = node("ComponentMask", -1800, 0, r=True, g=True, b=False, a=False)
link(wp, xy, "")
sums = []
for k, (size, speed) in enumerate(((3400.0, (0.006, 0.004)), (1300.0, (-0.011, 0.007)))):
    div = node("Divide", -1600, 200 * k, const_b=size)
    link(xy, div, "A")
    pan = node("Panner", -1400, 200 * k, speed_x=speed[0], speed_y=speed[1])
    link(div, pan, "Coordinate")
    noise = unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions02/ExampleContent/Textures/LowResBlurredNoise")
    tex = node("TextureSample", -1150, 200 * k, texture=noise,
               sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_GRAYSCALE)     # the texture is a linear grey mask
    link(pan, tex, "UVs")
    sums.append(tex)
unreal.log_warning("VELBERT_ haze noise " + str(sums[0].get_editor_property("texture").get_path_name()))
mul = node("Multiply", -850, 100)
link(sums[0], mul, "A", "R")
link(sums[1], mul, "B", "R")
gain = node("Multiply", -700, 100, const_b=2.6)
link(mul, gain, "A")
mask = node("SphereMask", -900, 300, attenuation_radius=0.5, hardness_percent=8.0)
uv = node("TextureCoordinate", -1150, 420)
mid = node("Constant2Vector", -1150, 520, r=0.5, g=0.5)
link(uv, mask, "A")
link(mid, mask, "B")
m1 = node("Multiply", -500, 200)
link(gain, m1, "A")
link(mask, m1, "B")
m2 = node("Multiply", -350, 300)
link(m1, m2, "A")
link(opacity, m2, "B")
fade = node("DepthFade", -150, 300, fade_distance_default=170.0)
link(m2, fade, "Opacity")
mel.connect_material_property(colour, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.connect_material_property(fade, "", unreal.MaterialProperty.MP_OPACITY)
mel.set_material_usage(mat, unreal.MaterialUsage.MATUSAGE_INSTANCED_STATIC_MESHES)        # the cards are instances; without it the running game draws the default material, the editor hides that
mel.recompile_material(mat)
ok = unreal.EditorAssetLibrary.save_loaded_asset(mat, False)
unreal.log_warning("VELBERT_ haze material saved %s, %d expressions" % (ok, mel.get_num_material_expressions(mat)))

# ---- the night sky dome: blue-grey haze at the horizon, nearly black above ----
NAME2 = "M_VEL_NightSky"
path = FOLDER + "/" + NAME2
if unreal.EditorAssetLibrary.does_asset_exist(path):
    mat = unreal.load_asset(path)
    mel.delete_all_material_expressions(mat)
else:
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME2, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
mat.set_editor_property("two_sided", True)
low = node("VectorParameter", -600, -200, parameter_name="HorizonColor", default_value=unreal.LinearColor(0.030, 0.042, 0.064, 1.0))
high = node("VectorParameter", -600, 0, parameter_name="HighColor", default_value=unreal.LinearColor(0.006, 0.009, 0.017, 1.0))
wp = node("WorldPosition", -1200, 200)
z = node("ComponentMask", -1000, 200, r=False, g=False, b=True, a=False)
link(wp, z, "")
div = node("Divide", -800, 200, const_b=45000.0)
link(z, div, "A")
sat = node("Saturate", -650, 200)
link(div, sat, "")
root = node("Power", -480, 200, const_exponent=0.55)
link(sat, root, "Base")
mix = node("LinearInterpolate", -300, 0)
link(low, mix, "A")
link(high, mix, "B")
link(root, mix, "Alpha")
mel.connect_material_property(mix, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
mel.recompile_material(mat)
ok = unreal.EditorAssetLibrary.save_loaded_asset(mat, False)
unreal.log_warning("VELBERT_ haze used with instances: %s" % unreal.load_asset(FOLDER + "/M_VEL_LowHaze").get_editor_property("used_with_instanced_static_meshes"))
unreal.log_warning("VELBERT_ night sky saved %s" % ok)
