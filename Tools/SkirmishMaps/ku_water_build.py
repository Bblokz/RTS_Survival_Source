"""SK_Kursk's own stream water: M_KU_StreamWater + MI_KU_StreamWater2 (run in the ku_ editor).

Lit translucent plane. Depth = vertical water depth over the bed. Shallow water is nearly clear, so a chalk ford shows its
stones; deep water is a dark green-brown. Two slow world-space ripple layers, a thin wet edge, no foam."""
import unreal

FOLDER = "/Game/RTS_Survival/Maps/Skirmish/SK_Kursk/"
NAME, MI_NAME = "M_KU_StreamWater", "MI_KU_StreamWater2"
SCALARS = {"DeepAt": 125.0, "ShallowOpacity": 0.36, "DeepOpacity": 0.93, "EdgeFade": 7.0, "RippleSize": 900.0, "RippleStrength": 0.34,
           "RippleSpeed": 0.012, "Roughness": 0.24, "Specular": 0.35, "Glow": 0.10}
VECTORS = {"ShallowColor": (0.115, 0.150, 0.110), "DeepColor": (0.036, 0.055, 0.044)}
CODE = """
float k = SceneD / max(PixD, 1.0);
float depth = max((CamZ - WorldZ) * (k - 1.0), 0.0);
float t = smoothstep(0.0, DeepAt, depth);
float3 c = lerp(Shallow, Deep, t);
float o = lerp(ShallowOpacity, DeepOpacity, t) * saturate(depth / max(EdgeFade, 0.1));
return float4(c, o);
"""
mel, eal, P = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary, unreal.MaterialProperty


def ripple_texture():
    base = unreal.load_asset("/Game/RTS_Survival/Materials/water/JungleWater/Masters/M_RTS_Water_Shore")
    for tex in mel.get_used_textures(base):
        if isinstance(tex, unreal.Texture2D) and tex.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_NORMALMAP:
            return tex
    raise RuntimeError("no normal map in the shared water")


def build():
    m = unreal.load_asset(FOLDER + NAME) if eal.does_asset_exist(FOLDER + NAME) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        NAME, FOLDER.rstrip("/"), unreal.Material, unreal.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    m.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    m.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE)

    def ex(cls, x, y, **props):
        e = mel.create_material_expression(m, cls, x, y)
        for a, v in props.items():
            e.set_editor_property(a, v)
        return e

    def link(a, b, pin, out=""):
        if not mel.connect_material_expressions(a, out, b, pin):
            raise RuntimeError("no link to %s of %s" % (pin, b.get_name()))
    S = {n: ex(unreal.MaterialExpressionScalarParameter, -1500, -400 + 90 * i, parameter_name=n, default_value=v) for i, (n, v) in enumerate(SCALARS.items())}
    V = {n: ex(unreal.MaterialExpressionVectorParameter, -1500, 700 + 220 * i, parameter_name=n, default_value=unreal.LinearColor(*v, 1.0))
         for i, (n, v) in enumerate(VECTORS.items())}
    world = ex(unreal.MaterialExpressionWorldPosition, -1500, -700)
    cam = ex(unreal.MaterialExpressionCameraPositionWS, -1500, -800)
    wz, cz = (ex(unreal.MaterialExpressionComponentMask, -1250, y, r=False, g=False, b=True, a=False) for y in (-700, -800))
    link(world, wz, "")
    link(cam, cz, "")
    body = ex(unreal.MaterialExpressionCustom, -800, 0, code=CODE, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4, description="KurskStream")
    pins = {"SceneD": ex(unreal.MaterialExpressionSceneDepth, -1250, -600), "PixD": ex(unreal.MaterialExpressionPixelDepth, -1250, -520), "CamZ": cz, "WorldZ": wz,
            "DeepAt": S["DeepAt"], "ShallowOpacity": S["ShallowOpacity"], "DeepOpacity": S["DeepOpacity"], "EdgeFade": S["EdgeFade"],
            "Shallow": V["ShallowColor"], "Deep": V["DeepColor"]}
    inputs = []
    for n in pins:
        i = unreal.CustomInput()
        i.set_editor_property("input_name", n)
        inputs.append(i)
    body.set_editor_property("inputs", inputs)
    for n, e in pins.items():
        link(e, body, n)
    rgb = ex(unreal.MaterialExpressionComponentMask, -500, 0, r=True, g=True, b=True, a=False)
    alpha = ex(unreal.MaterialExpressionComponentMask, -500, 150, r=False, g=False, b=False, a=True)
    link(body, rgb, "")
    link(body, alpha, "")
    glow = ex(unreal.MaterialExpressionMultiply, -300, 60)
    link(rgb, glow, "A")
    link(S["Glow"], glow, "B")
    # ripples: world xy, two directions
    xy = ex(unreal.MaterialExpressionComponentMask, -1250, 1200, r=True, g=True, b=False, a=False)
    link(world, xy, "")
    uv = ex(unreal.MaterialExpressionDivide, -1050, 1200)
    link(xy, uv, "A")
    link(S["RippleSize"], uv, "B")
    time = ex(unreal.MaterialExpressionTime, -1250, 1400)
    flow = ex(unreal.MaterialExpressionMultiply, -1050, 1400)
    link(time, flow, "A")
    link(S["RippleSpeed"], flow, "B")
    samples = []
    for i, (scale, sx, sy) in enumerate(((1.0, 1.0, 0.35), (2.37, -0.6, 0.9))):
        su = ex(unreal.MaterialExpressionMultiply, -850, 1200 + 260 * i, const_b=scale)
        link(uv, su, "A")
        pan = ex(unreal.MaterialExpressionPanner, -680, 1200 + 260 * i, speed_x=sx, speed_y=sy)
        link(su, pan, "Coordinate")
        link(flow, pan, "Time")
        t = ex(unreal.MaterialExpressionTextureSample, -500, 1200 + 260 * i, texture=ripple_texture(), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        link(pan, t, "UVs")
        samples.append(t)
    add = ex(unreal.MaterialExpressionAdd, -250, 1300)
    link(samples[0], add, "A")
    link(samples[1], add, "B")
    flat = ex(unreal.MaterialExpressionConstant3Vector, -250, 1500, constant=unreal.LinearColor(0.0, 0.0, 1.0, 1.0))
    mix = ex(unreal.MaterialExpressionLinearInterpolate, -80, 1350)
    link(flat, mix, "A")
    link(add, mix, "B")
    link(S["RippleStrength"], mix, "Alpha")
    norm = ex(unreal.MaterialExpressionNormalize, 60, 1350)
    link(mix, norm, "")
    for e, p in ((rgb, "MP_BASE_COLOR"), (alpha, "MP_OPACITY"), (glow, "MP_EMISSIVE_COLOR"), (norm, "MP_NORMAL"), (S["Roughness"], "MP_ROUGHNESS"), (S["Specular"], "MP_SPECULAR")):
        if not mel.connect_material_property(e, "", getattr(P, p)):
            raise RuntimeError("no link to " + p)
    mel.recompile_material(m)
    eal.save_loaded_asset(m, False)
    mi = unreal.load_asset(FOLDER + MI_NAME) if eal.does_asset_exist(FOLDER + MI_NAME) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        MI_NAME, FOLDER.rstrip("/"), unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi, m)
    mel.update_material_instance(mi)
    eal.save_loaded_asset(mi, False)
    print("RESULT water built", m.get_name(), mi.get_name())
    return mi


def use(mi):
    import ku_map_build as G
    for a in G.W.all_actors():
        if a.get_actor_label().startswith(G.PREFIX + "Water"):
            a.static_mesh_component.set_material(0, mi)
