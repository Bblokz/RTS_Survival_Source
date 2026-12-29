"""Atlas PBR maps for the Warsaw living city and living river masters (2026-12-26).

Adds to a master, behind the static switch UsePbrMaps (off by default, on in the Solid / Turn instances only, so cloth,
crops, glow, sludge and the flag are untouched): ORM (AO, roughness, metallic per atlas region), a brighter base colour
on bare metal, and on M_WAR_LCT_Shader a normal map. Char fades the metal out. Emissive, opacity and WPO stay as they are.
Bakes: livingcity/pbr_bake.py, living_river/lrv_pbr_bake.py (run them before this). Safe to run twice.
build.py and lrv_build.py call apply_city() / apply_river(); on the live assets it only adds nodes."""
import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/"
CITY, RIVER = HOME + "LivingCity/Materials/", HOME + "LivingRiver/Materials/"
CITY_SOLID = ("MI_WAR_LCT_Shader_Solid", "MI_WAR_LCT_TrolleyArc_Solid", "MI_WAR_LCT_TheatreCurtain_Solid",
              "MI_WAR_LCT_WashingLine_Solid", "MI_WAR_LCT_WashingYard_Solid")
RIVER_SOLID = ("MI_WAR_LRV_Solid", "MI_WAR_LRV_Turn")
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
P = unreal.MaterialProperty

SURFACE = """// ORM of the atlas; soot (Char) dulls it and hides the metal
float b = saturate(Burnt);
return float3(O.r, lerp(O.g, 0.92, b * 0.9), O.b * (1 - b));"""
LIFT = """// the atlas draws its metals dark: bare metal needs a light base colour or it renders black
float l = dot(C, float3(0.3, 0.59, 0.11));
return C * lerp(1.0, clamp(0.3 / max(l, 0.04), 1.0, 3.5), saturate(M * 2.0 - 1.0));"""


def import_map(folder, name, filename, normal):
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = filename, folder.rstrip("/"), name
    task.automated, task.replace_existing, task.save = True, True, False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    t = unreal.load_asset(folder + name)
    t.set_editor_property("srgb", False)
    t.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if normal else unreal.TextureCompressionSettings.TC_MASKS)
    t.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if normal else unreal.TextureGroup.TEXTUREGROUP_WORLD)
    if not EAL.save_loaded_asset(t, False):
        raise RuntimeError("not saved " + name)
    return t


def node(m, cls, x, y, **props):
    e = MEL.create_material_expression(m, getattr(unreal, "MaterialExpression" + cls), x, y)
    for k, v in props.items():
        e.set_editor_property(k, v)
    return e


def link(a, a_out, b, b_in):
    if not MEL.connect_material_expressions(a, a_out, b, b_in):
        raise RuntimeError("link failed %s.%s -> %s.%s" % (a.get_name(), a_out, b.get_name(), b_in))


def custom(m, x, y, code, kind, inputs, text):
    c = node(m, "Custom", x, y, code=code, output_type=getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % kind), description=text)
    pins = []
    for name, _s, _o in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    c.set_editor_property("inputs", pins)
    for name, source, out in inputs:
        link(source, out, c, name)
    return c


def mask(m, source, channel, x, y):
    k = node(m, "ComponentMask", x, y, r=channel == 0, g=channel == 1, b=channel == 2, a=False)
    link(source, "", k, "")
    return k


def add_to_master(m, orm, normal=None):
    if "UsePbrMaps" in [str(n) for n in MEL.get_static_switch_parameter_names(m)]:
        return False
    colour = MEL.get_material_property_input_node(m, P.MP_BASE_COLOR)
    rough = MEL.get_material_property_input_node(m, P.MP_ROUGHNESS)
    metal = MEL.get_material_property_input_node(m, P.MP_METALLIC)
    colour_out = MEL.get_material_property_input_node_output_name(m, P.MP_BASE_COLOR)
    char = None
    if isinstance(colour, unreal.MaterialExpressionCustom):
        char = MEL.get_inputs_for_material_expression(m, colour)[2]
        if str(char.get_editor_property("parameter_name")) != "Char":
            raise RuntimeError("base colour inputs changed")
    if char is None:
        char = node(m, "Constant", -1500, 1900, r=0.0)

    def switch(name_on, out_on, name_off, out_off, x, y, prop):
        s = node(m, "StaticSwitchParameter", x, y, parameter_name="UsePbrMaps", default_value=False)
        link(name_on, out_on, s, "True")
        link(name_off, out_off, s, "False")
        if not MEL.connect_material_property(s, "", prop):
            raise RuntimeError("output not wired %s" % prop)

    tex = node(m, "TextureSampleParameter2D", -1500, 1750, parameter_name="ORM", texture=orm, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    surface = custom(m, -1100, 1800, SURFACE, 3, [("O", tex, "RGB"), ("Burnt", char, "")], "Atlas ORM: AO, roughness, metallic")
    ao, r, mt = (mask(m, surface, k, -800, 1750 + 100 * k) for k in range(3))
    lifted = custom(m, -450, 1600, LIFT, 3, [("C", colour, colour_out), ("M", mt, "")], "Bare metal base colour")
    switch(lifted, "", colour, colour_out, -200, 1600, P.MP_BASE_COLOR)
    switch(ao, "", node(m, "Constant", -450, 1780, r=1.0), "", -200, 1750, P.MP_AMBIENT_OCCLUSION)
    switch(r, "", rough, "", -200, 1900, P.MP_ROUGHNESS)
    switch(mt, "", metal, "", -200, 2050, P.MP_METALLIC)
    if normal:
        n = node(m, "TextureSampleParameter2D", -1500, 2200, parameter_name="NormalMap", texture=normal, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        strength = node(m, "ScalarParameter", -1500, 2450, parameter_name="DetailNormalStrength", default_value=1.0)
        scaled = custom(m, -1000, 2250, "return normalize(float3(N.xy * S, N.z));", 3, [("N", n, "RGB"), ("S", strength, "")], "Atlas normal")
        switch(scaled, "", node(m, "Constant3Vector", -600, 2350, constant=unreal.LinearColor(0, 0, 1, 0)), "", -200, 2200, P.MP_NORMAL)
    return True


def opt_in(folder, names):
    for name in names:
        mi = unreal.load_asset(folder + name)
        MEL.set_material_instance_static_switch_parameter_value(mi, "UsePbrMaps", True)
        MEL.update_material_instance(mi)
        if not MEL.get_material_instance_static_switch_parameter_value(mi, "UsePbrMaps"):
            raise RuntimeError("switch not set " + name)
        if not EAL.save_loaded_asset(mi, False):
            raise RuntimeError("not saved " + name)


def finish(m):
    unreal.NomadicDeployEditorLibrary.refresh_material(m)
    MEL.recompile_material(m)
    if not EAL.save_loaded_asset(m, False):
        raise RuntimeError("not saved " + m.get_name())


def apply_city():
    src = ROOT + "Saved/Warsaw/livingcity/textures/"
    orm = import_map(CITY, "T_WAR_LCT_Atlas_ORM", src + "T_WAR_LCT_Atlas_ORM.png", False)
    n = import_map(CITY, "T_WAR_LCT_Atlas_N", src + "T_WAR_LCT_Atlas_N.png", True)
    for name, normal in (("M_WAR_LCT_Shader", n), ("M_WAR_LCT_VAT", None)):    # VAT writes a world space normal of its own
        m = unreal.load_asset(CITY + name)
        if add_to_master(m, orm, normal):
            finish(m)
    opt_in(CITY, CITY_SOLID)


def apply_river():
    orm = import_map(RIVER, "T_WAR_LRV_Atlas_ORM", ROOT + "Saved/Warsaw/living_river/textures/T_WAR_LRV_Atlas_ORM.png", False)
    m = unreal.load_asset(RIVER + "M_WAR_LivingRiver")
    if add_to_master(m, orm):
        finish(m)
    opt_in(RIVER, RIVER_SOLID)
