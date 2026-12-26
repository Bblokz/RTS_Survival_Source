"""Commandlet: M_WAR_CraterEarth, dark matt earth for the craters of the radixite fields (their own material has a pale yellow rim). World aligned, one picture pair."""
import unreal
DIR, NAME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/Terrain", "M_WAR_CraterEarth"
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
path = DIR + "/" + NAME
mat = unreal.load_asset(path) if EAL.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DIR, unreal.Material, unreal.MaterialFactoryNew())
MEL.delete_all_material_expressions(mat)
def node(cls, x, y, **kw):
    n = MEL.create_material_expression(mat, getattr(unreal, "MaterialExpression" + cls), x, y)
    for k, v in kw.items():
        n.set_editor_property(k, v)
    return n
pos = node("WorldPosition", -1100, 0)
xy = node("ComponentMask", -900, 0, r=True, g=True, b=False, a=False)
scale = node("Divide", -750, 0, const_b=420.0)
MEL.connect_material_expressions(pos, "", xy, "")
MEL.connect_material_expressions(xy, "", scale, "A")
d = node("TextureSample", -550, -150, texture=unreal.load_asset(DIR + "/Textures/T_WAR_DryMud_D"))
n = node("TextureSample", -550, 200, texture=unreal.load_asset(DIR + "/Textures/T_WAR_DryMud_N"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
for s in (d, n):
    MEL.connect_material_expressions(scale, "", s, "UVs")
tint = node("Constant3Vector", -550, 30, constant=unreal.LinearColor(0.62, 0.54, 0.45, 1.0))
mul = node("Multiply", -250, -100)
MEL.connect_material_expressions(d, "RGB", mul, "A")
MEL.connect_material_expressions(tint, "", mul, "B")
MEL.connect_material_property(mul, "", unreal.MaterialProperty.MP_BASE_COLOR)
MEL.connect_material_property(n, "RGB", unreal.MaterialProperty.MP_NORMAL)
rough = node("Constant", -250, 60, r=0.94)
MEL.connect_material_property(rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
mat.set_editor_property("used_with_nanite", True)
MEL.recompile_material(mat)
ok = EAL.save_loaded_asset(mat, False)
unreal.log_warning("WARSAW_ crater earth saved %s, ps %d" % (ok, MEL.get_statistics(mat).num_pixel_shader_instructions))
