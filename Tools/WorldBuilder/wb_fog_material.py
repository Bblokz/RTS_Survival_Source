"""Makes M_WB_LocalFog, the drifting fog of the builder's local fog squares (AWorldBuilderFogSheets gives each square its own
instance). It is the haze sheet of the Berlin map (Tools/BerlinMap/atmosphere/atmosphere_build.py) with parameters in place
of that map's district mask and knobs, so it needs nothing of the Berlin folder. Run in the throwaway editor (wb_cmd.py):
  python wb_cmd.py -c "import wb_fog_material; wb_fog_material.build()"
"""
import unreal

FOLDER = "/Game/RTS_Survival/WorldBuilder/Materials"
NAME = "M_WB_LocalFog"
MEL = unreal.MaterialEditingLibrary

# Name and default; AWorldBuilderFogSheets::ApplyLook sets them all.
SCALARS = [("SheetOpacity", 0.4), ("Threshold", 0.40), ("CloudSize", 4200.0), ("SoftEdge", 0.6), ("Glow", 0.0)]
VECTORS = [("FogColor", (0.27, 0.26, 0.24, 1.0)), ("Drift", (29.0, 137.0, 0.0, 0.0)), ("SquareSize", (8000.0, 8000.0, 0.0, 0.0))]
FADE_LENGTH = 520.0

CODE = '''
struct FFogNoise
{
    float Hash(float2 Cell) { return frac(sin(dot(Cell, float2(127.1, 311.7))) * 43758.5453); }
    float Value(float2 Q)
    {
        float2 Cell = floor(Q);
        float2 F = frac(Q);
        F = F * F * (3.0 - 2.0 * F);
        return lerp(lerp(Hash(Cell), Hash(Cell + float2(1.0, 0.0)), F.x),
                    lerp(Hash(Cell + float2(0.0, 1.0)), Hash(Cell + float2(1.0, 1.0)), F.x), F.y);
    }
    float Soft2(float2 Q) { return Value(Q) * 0.64 + Value(Q * 2.07 + 17.3) * 0.36; }
};
FFogNoise N;
// The clouds lie in the world, so squares beside each other go on into each other. Each of the two sheets has its own.
float Speed = length(Drift.xy);
float2 WindDir = Speed > 0.5 ? Drift.xy / Speed : float2(0.0, 1.0);
float2 Across = float2(-WindDir.y, WindDir.x);
float Lift = 1.2 + 1.4 * Sheet;
float2 G1 = P.xy - T * (1.0 + 0.2 * Lift) * Drift.xy;
float2 G2 = P.xy - T * 1.7 * Drift.xy;
float Bank = N.Soft2(float2(dot(G1, WindDir), dot(G1, Across) * 1.5) / CloudSize + Lift * 7.3);
float Wisp = N.Soft2(float2(dot(G2, WindDir), dot(G2, Across) * 1.9) / (CloudSize * 0.34) + Lift * 3.1 + 31.7);
float Body = Bank * 0.72 + Wisp * 0.28;
float Cover = smoothstep(Threshold, Threshold + 0.3, Body) * lerp(0.6, 1.0, Wisp);
float Pulse = lerp(1.0, 0.86 + 0.14 * sin(T * 0.55 + Bank * 6.0), Glow);
// The fog thins out towards the sides, and the wisps fray that edge.
float2 FromSide = (0.5 - abs(UV - 0.5)) * SquareSize.xy;
float FadeWidth = max(SoftEdge * 0.5 * min(SquareSize.x, SquareSize.y), 100.0);
float2 Inside = saturate(FromSide / FadeWidth);
float Mask = Inside.x * Inside.y;
Mask = saturate(Mask + (Wisp - 0.5) * 2.0 * Mask * (1.0 - Mask));
return Cover * Pulse * smoothstep(0.0, 1.0, Mask) * SheetOpacity;
'''


def node(material, name, x, y, **settings):
    made = MEL.create_material_expression(material, getattr(unreal, "MaterialExpression" + name), x, y)
    for key, value in settings.items():
        made.set_editor_property(key, value)
    return made


def link(source, output, target, name):
    if not MEL.connect_material_expressions(source, output, target, name):
        raise RuntimeError("no link from %s to %s" % (source.get_name(), name))


def make_empty():
    path = "%s/%s" % (FOLDER, NAME)
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        material = unreal.load_asset(path)
        MEL.delete_all_material_expressions(material)
        return material
    return unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def add_code(material, inputs):
    code = node(material, "Custom", -500, 100, code=CODE, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                description="Drifting fog")
    entries = []
    for name in inputs:
        entry = unreal.CustomInput()
        entry.set_editor_property("input_name", name)
        entries.append(entry)
    code.set_editor_property("inputs", entries)
    for name, (source, output) in inputs.items():
        link(source, output, code, name)
    return code


def build():
    material = make_empty()
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    material.set_editor_property("two_sided", True)
    inputs = {"P": (node(material, "WorldPosition", -1100, -200), ""),
              "T": (node(material, "Time", -1100, -100), ""),
              "UV": (node(material, "TextureCoordinate", -1100, 0), ""),
              # Written per sheet by AWorldBuilderFogSheets::BuildSheets.
              "Sheet": (node(material, "VertexColor", -1100, 100), "R")}
    for index, (name, value) in enumerate(SCALARS):
        inputs[name] = (node(material, "ScalarParameter", -1100, 250 + 100 * index, parameter_name=name, default_value=value), "")
    vectors = {}
    for index, (name, value) in enumerate(VECTORS):
        vectors[name] = node(material, "VectorParameter", -800, 250 + 200 * index, parameter_name=name,
                             default_value=unreal.LinearColor(*value))
    inputs["Drift"] = (vectors["Drift"], "")
    inputs["SquareSize"] = (vectors["SquareSize"], "")
    code = add_code(material, inputs)
    length = node(material, "ScalarParameter", -500, 400, parameter_name="FadeLength", default_value=FADE_LENGTH)
    fade = node(material, "DepthFade", -250, 100, fade_distance_default=FADE_LENGTH)
    if not MEL.connect_material_expressions(code, "", fade, "Opacity"):
        link(code, "", fade, "InOpacity")
    link(length, "", fade, "FadeDistance")
    MEL.connect_material_property(vectors["FogColor"], "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(fade, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(material)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    needed = registry.get_dependencies("%s/%s" % (FOLDER, NAME), unreal.AssetRegistryDependencyOptions())
    print("%s saved %s, expressions %d, needs %s" % (NAME, saved, MEL.get_num_material_expressions(material),
                                                     [str(name) for name in needed or []]))
    return saved
