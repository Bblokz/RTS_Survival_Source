"""Makes the light functions of the builder's "Light Function (fake clouds)" section (WorldBuilderCloudShadows.cpp).

A sun takes one light function. M_WB_CloudMasks lays up to three cloud pictures over each other; the others are the light
functions of the game's own maps with parameters in place of their fixed numbers and of the collections that they share with
those maps, so nothing of a map changes. With the usual settings of WorldBuilderLightFunctions::GetRanges they look like the
originals. Every material has the settings of the panel as parameters by the same names. In the throwaway editor:
  python wb_cmd.py -c "<path> import wb_light_function_material as M; M.build()"      (after wb_cloud_masks.py)
  python wb_cmd.py -c "<path> import wb_light_function_material as M; M.check()"
<path> = import sys; sys.path.insert(0, 'D:/UE5Projects/RTS_WorldBuilder/Source/Tools/WorldBuilder'); 
"""
import unreal

FOLDER = "/Game/RTS_Survival/WorldBuilder/Materials/Clouds"
NOISE = "/Game/RTS_Survival/Textures/Noise/T_RTS_PackedNoise"
MEL = unreal.MaterialEditingLibrary

# Smooth noise of the originals, which differ only in the hash.
VALUE_NOISE = '''
struct FCloudNoise
{
    float Hash(float2 Cell) { %s }
    float Value(float2 Q)
    {
        float2 Cell = floor(Q);
        float2 F = frac(Q);
        F = F * F * (3.0 - 2.0 * F);
        return lerp(lerp(Hash(Cell), Hash(Cell + float2(1.0, 0.0)), F.x),
                    lerp(Hash(Cell + float2(0.0, 1.0)), Hash(Cell + float2(1.0, 1.0)), F.x), F.y);
    }
    float Soft3(float2 Q) { return Value(Q) * 0.56 + Value(Q * 2.03 + 17.3) * 0.30 + Value(Q * 4.11 + 41.7) * 0.14; }
};
FCloudNoise N;
'''
SINE_NOISE = VALUE_NOISE % "return frac(sin(dot(Cell, float2(127.1, 311.7))) * 43758.5453);"
MIXED_NOISE = VALUE_NOISE % ("float3 H = frac(float3(Cell.xyx) * 0.1031); H += dot(H, H.yzx + 33.33); "
                             "return frac((H.x + H.y) * H.z);")

# M_Clouds_Default: two sheets of the packed noise, the second three times as large.
DRIFTING = '''
float2 P = Position.xy;
float A = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * Drift.xy) / Size, 1).r;
float B = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * 1.875 * Drift.xy) / (3.0 * Size), 0).r;
float Light = pow(saturate((A + B) * 0.5), 0.4 + Cover);
float Contrast = 2.0 * (1.0 - Softness) * (1.0 - Softness);
return lerp(1.0, saturate(lerp(-Contrast, 1.0 + Contrast, Light)), Strength);
'''
# M_Clouds_Storm: the same with a third, faster sheet.
STORM = '''
float2 P = Position.xy;
float A = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * Drift.xy) / Size, 1).r;
float B = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * 1.875 * Drift.xy) / (3.0 * Size), 0).r;
float C = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * 2.5 * Drift.xy) / (3.0 * Size), 0).r;
float Light = pow(saturate((A + B + C) / 3.0), 0.4 + Cover);
float Contrast = 2.0 * (1.0 - Softness) * (1.0 - Softness);
return lerp(1.0, saturate(lerp(-Contrast, 1.0 + Contrast, Light)), Strength);
'''
# MF_BerlinSmokePallField without its term for the districts of Berlin, and with a wind that turns.
SMOKE_PALL = SINE_NOISE + '''
float Speed = length(Drift.xy);
float2 WindDir = Speed > 0.5 ? Drift.xy / Speed : float2(0.0, 1.0);
float2 Across = float2(-WindDir.y, WindDir.x);
float2 Ground = Position.xy - Time * Drift.xy;
float Cloud = N.Soft3(float2(dot(Ground, WindDir), dot(Ground, Across) * 1.3) / Size);
float Threshold = lerp(0.75, 0.25, Cover);
float Soft = 0.17 / pow(4.0, 1.0 - 2.0 * Softness);
float Opening = 1.0 - smoothstep(Threshold - Soft, Threshold + Soft, Cloud);
float2 WispGround = Position.xy - Time * 1.25 * Drift.xy;
float2 WispUV = float2(dot(WispGround, WindDir), dot(WispGround, Across) * 1.4) / DetailSize;
float Fine = lerp(1.0, smoothstep(0.3, 0.7, N.Soft3(WispUV + 73.1)), Detail);
return lerp(1.0 - Strength, 1.0, Opening * lerp(0.98 - 0.4 * Detail, 1.0, Fine));
'''
# MF_FirstMissionSunbreakField.
SUNBREAKS = MIXED_NOISE + '''
float2 P = Position.xy;
float2 Old = 2.273 * Drift.xy;
float OldA = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * Old) / 45000.0, 0).r;
float OldB = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * 1.875 * Old) / 135000.0, 0).r;
float Base = saturate(pow(saturate((OldA + OldB) * 0.5), 0.9) * 1.2 - 0.1);
float A = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * Drift.xy) / Size, 0).r;
float B = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * 1.875 * Drift.xy) / (3.0 * Size), 0).r;
float Contrast = pow(4.0, 1.0 - 2.0 * Softness);
float Broad = saturate(pow(saturate((A + B) * 0.5), 0.4 + 1.6 * Cover) * (1.0 + 2.0 * Contrast) - Contrast);
float2 Q = (P - Time * 0.06 * Drift.xy) / DetailSize;
float Small = N.Value(Q) * 0.8 + N.Value(Q * 2.13 + float2(12.5, 4.7)) * 0.2;
float Fine = lerp(1.0, lerp(0.12, 1.0, smoothstep(0.32, 0.62, Small)), Detail);
return saturate(lerp(1.0, Base, 0.35 * saturate(Strength / 0.6)) * lerp(1.0 - Strength, 1.0, Broad) * lerp(1.0 - 0.39 * Detail, 1.0, Fine));
'''
# MF_TrainsSunbreakField. On that map an actor moves the clouds; here the time does.
WIDE_SUNBREAKS = MIXED_NOISE + '''
float2 Ground = Position.xy - Time * Drift.xy;
float2 BroadUV = Ground / Size;
float BroadA = N.Value(BroadUV * 1.13 + float2(7.3, 12.7));
float BroadB = N.Value(BroadUV * 0.67 + float2(19.1, 3.9));
float2 Warp = float2(BroadB - 0.5, BroadA - 0.5) * 0.6;
float Broken = N.Value(BroadUV * float2(2.1, 2.55) + Warp + float2(3.4, 8.8));
float Cloud = pow(saturate(Broken * 0.80 + BroadB * 0.20), 0.2 + 1.6 * Cover);
float Soft = 0.20 / pow(4.0, 1.0 - 2.0 * Softness);
float Opening = smoothstep(0.52 - Soft, 0.52 + Soft, Cloud);
float Fine = lerp(1.0, smoothstep(0.24, 0.72, N.Value(Ground / DetailSize + Warp * 0.35 + float2(41.7, 29.4))), Detail);
return lerp(1.0 - Strength, 1.0, Opening * lerp(0.94 - 0.4 * Detail, 1.0, Fine));
'''
# M_LF_CNC_MarderGodRays with the numbers of its instance.
GOD_RAYS = MIXED_NOISE + '''
float2 P = Position.xy;
float A = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * Drift.xy) / Size, 5).r;
float B = Texture2DSampleLevel(Noise, NoiseSampler, (P - Time * 1.677 * Drift.xy) / (2.6 * Size), 5).r;
float Contrast = pow(4.0, 1.0 - 2.0 * Softness);
float Light = saturate(lerp(-Contrast, 1.0 + Contrast, pow(saturate((A + B) * 0.5), 0.4 + 1.6 * Cover)));
float2 Q = (P - Time * 0.85 * Drift.xy) / DetailSize;
float Small = N.Value(Q) * 0.8 + N.Value(Q * 2.13 + float2(12.5, 4.7)) * 0.2;
float Openings = lerp(0.12, 1.0, smoothstep(0.32, 0.62, Small));
return lerp(1.0 - Strength, 1.2, Light) * lerp(1.0, Openings, Detail);
'''
# Layer: tile size in cm (0 = off), then the drift in cm per second. The masks are even, so Cover is the share in shade;
# it is shared out over the layers, or every further mask would darken the map.
MASKS = '''
struct FCloudLayer
{
    float Clear(float Mask, float Edge, float Soft) { return 1.0 - smoothstep(Edge - Soft, Edge + Soft, Mask); }
};
FCloudLayer L;
float Count = max(step(1.0, Layer1.x) + step(1.0, Layer2.x) + step(1.0, Layer3.x), 1.0);
float Share = 1.0 - pow(saturate(1.0 - Cover), 1.0 / Count);
float Soft = lerp(0.03, 0.35, Softness);
float Edge = lerp(1.0 + Soft, -Soft, Share);
float Blur = 3.0 * Softness;
float2 P = Position.xy;
float Clear = 1.0;
if (Layer1.x > 1.0) { Clear *= L.Clear(Texture2DSampleLevel(Mask1, Mask1Sampler, (P - Time * Layer1.yz) / Layer1.x, Blur).r, Edge, Soft); }
if (Layer2.x > 1.0) { Clear *= L.Clear(Texture2DSampleLevel(Mask2, Mask2Sampler, (P - Time * Layer2.yz) / Layer2.x, Blur).r, Edge, Soft); }
if (Layer3.x > 1.0) { Clear *= L.Clear(Texture2DSampleLevel(Mask3, Mask3Sampler, (P - Time * Layer3.yz) / Layer3.x, Blur).r, Edge, Soft); }
return lerp(1.0 - Strength, 1.0, Clear);
'''

# Name: code, whether it takes the packed noise, and the usual settings. Keep these the same as in WorldBuilderLightFunctions
# (GetRanges); the drift is given in cm per second along world X and Y.
CLOUDS = {
    "M_WB_DriftingClouds": (DRIFTING, True, {"Size": 45000, "Strength": 1, "Softness": 0.78, "Cover": 0.5}, (-117.0, -18.0)),
    "M_WB_StormClouds": (STORM, True, {"Size": 45000, "Strength": 1, "Softness": 0.84, "Cover": 0.6}, (-270.0, -18.0)),
    "M_WB_SmokePall": (SMOKE_PALL, False, {"Size": 5200, "Strength": 0.62, "Softness": 0.39, "Cover": 0.5, "Detail": 0.25,
                                           "DetailSize": 3500}, (30.0, 137.0)),
    "M_WB_Sunbreaks": (SUNBREAKS, True, {"Size": 36000, "Strength": 0.6, "Softness": 0.5, "Cover": 0.5, "Detail": 0.9,
                                         "DetailSize": 3500}, (-51.5, -7.9)),
    "M_WB_WideSunbreaks": (WIDE_SUNBREAKS, False, {"Size": 11000, "Strength": 0.54, "Softness": 0.39, "Cover": 0.5, "Detail": 0.4,
                                                   "DetailSize": 4800}, (30.8, 8.6)),
    "M_WB_GodRays": (GOD_RAYS, True, {"Size": 36000, "Strength": 0.83, "Softness": 0.25, "Cover": 0.31, "Detail": 0.63,
                                      "DetailSize": 3500}, (3.5, 0.5)),
}


def node(material, name, x, y, **settings):
    made = MEL.create_material_expression(material, getattr(unreal, "MaterialExpression" + name), x, y)
    for key, value in settings.items():
        made.set_editor_property(key, value)
    return made


def make_empty(name):
    path = "%s/%s" % (FOLDER, name)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        MEL.delete_all_material_expressions(material)
    else:
        material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_LIGHT_FUNCTION)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    return material


def finish(material, code, inputs):
    """inputs: name -> node, in the order of the code node."""
    entries = []
    for name in inputs:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        entries.append(entry)
    custom = node(material, "Custom", -400, 0, code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                  description="Cloud shadows")
    custom.set_editor_property("inputs", entries)
    for name, source in inputs.items():
        if not MEL.connect_material_expressions(source, "", custom, name):
            raise RuntimeError("no link to " + name)
    if not MEL.connect_material_property(custom, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
        raise RuntimeError("no link to the light")
    MEL.recompile_material(material)
    print(material.get_name(), "saved", unreal.EditorAssetLibrary.save_loaded_asset(material, False), "nodes",
          MEL.get_num_material_expressions(material))


def add_shared(material, settings):
    inputs = {"Position": node(material, "WorldPosition", -1000, -200), "Time": node(material, "Time", -1000, -100)}
    for index, (name, value) in enumerate(settings.items()):
        inputs[name] = node(material, "ScalarParameter", -1000, 100 * index, parameter_name=name, default_value=float(value))
    return inputs


def build_masks():
    material = make_empty("M_WB_CloudMasks")
    inputs = add_shared(material, {"Strength": 0.6, "Softness": 0.4, "Cover": 0.4})
    for index in range(1, 4):
        first = index == 1
        inputs["Layer%d" % index] = node(material, "VectorParameter", -700, 250 * index, parameter_name="Layer%d" % index,
                                         default_value=unreal.LinearColor(21000.0 if first else 0.0, 200.0, 140.0, 0.0))
        picture = unreal.load_asset(FOLDER + "/T_WB_CloudMask_Broad")
        inputs["Mask%d" % index] = node(material, "TextureObjectParameter", -1000, 300 + 250 * index, parameter_name="Mask%d" % index,
                                        texture=picture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR)
    finish(material, MASKS, inputs)


def build():
    build_masks()
    for name, (code, takes_noise, settings, drift) in CLOUDS.items():
        material = make_empty(name)
        inputs = add_shared(material, settings)
        inputs["Drift"] = node(material, "VectorParameter", -700, 300, parameter_name="Drift",
                               default_value=unreal.LinearColor(drift[0], drift[1], 0.0, 0.0))
        if takes_noise:
            inputs["Noise"] = node(material, "TextureObject", -1000, 700, texture=unreal.load_asset(NOISE),
                                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
        finish(material, code, inputs)


def check():
    """Lists what each material needs and the parameters that it has; statistics only come with compiled shaders."""
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    for name in ["M_WB_CloudMasks"] + list(CLOUDS):
        material = unreal.load_asset("%s/%s" % (FOLDER, name))
        numbers = MEL.get_statistics(material)
        needed = registry.get_dependencies("%s/%s" % (FOLDER, name), unreal.AssetRegistryDependencyOptions())
        print(name, material.get_editor_property("material_domain"), "pixel instructions", numbers.num_pixel_shader_instructions,
              "samplers", numbers.num_samplers, [str(n) for n in MEL.get_scalar_parameter_names(material)],
              [str(n) for n in MEL.get_vector_parameter_names(material)], [str(n) for n in MEL.get_texture_parameter_names(material)],
              [str(n) for n in needed or [] if str(n).startswith("/Game")])
