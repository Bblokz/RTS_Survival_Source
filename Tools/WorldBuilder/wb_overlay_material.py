"""Makes M_WB_Overlay, the decal that draws the grid and the pathing colours of the builder on the ground
(FWorldBuilderGroundOverlay gives it the size of the map and a texture with one pixel per vertex of the terrain: height in
R and G, blocked in B, cut off in A). Run in the throwaway editor (wb_cmd.py):
  python wb_cmd.py -c "import wb_overlay_material; wb_overlay_material.build()"
"""
import unreal

FOLDER = "/Game/RTS_Survival/WorldBuilder/Materials"
NAME = "M_WB_Overlay"
MEL = unreal.MaterialEditingLibrary

# Name and default; FWorldBuilderGroundOverlay::SendLook sets them all.
# Map: world X and Y of the first vertex, distance between vertices, vertices per side. Heights: lowest height, range.
SCALARS = [("GridSize", 500.0), ("Pathing", 0.0)]
VECTORS = [("Map", (-50400.0, -50400.0, 100.0, 1009.0)), ("Heights", (-3000.0, 9000.0, 0.0, 0.0))]
# How bright the colours are by themselves, so they can be read at night too.
GLOW = 0.45

CODE = '''
// The pictures of the overview and of the saved map are taken without perspective; they show the map as it is.
if (IsOrthoProjection(ResolvedView.ViewToClip)) { return float4(0.0, 0.0, 0.0, 0.0); }
float2 V = (P.xy - Map.xy) / Map.z;
float Last = Map.w - 1.0;
if (any(V < 0.0) || any(V > Last)) { return float4(0.0, 0.0, 0.0, 0.0); }
float2 Corner = min(floor(V), Last - 1.0);
float2 F = V - Corner;
int3 Cell = int3(int2(Corner), 0);
float4 A = Ground.Load(Cell);
float4 B = Ground.Load(Cell + int3(1, 0, 0));
float4 C = Ground.Load(Cell + int3(0, 1, 0));
float4 D = Ground.Load(Cell + int3(1, 1, 0));

// Only what lies on the ground gets a colour, not the roofs and vehicles above it. The landscape is coarser far away.
float4 H = Heights.x + Heights.y * (float4(A.r, B.r, C.r, D.r) * 65280.0 + float4(A.g, B.g, C.g, D.g) * 255.0) / 65535.0;
float Height = F.x > F.y ? H.x + (H.y - H.x) * F.x + (H.w - H.y) * F.y : H.x + (H.w - H.z) * F.x + (H.z - H.x) * F.y;
float Steps = max(max(H.x, H.y), max(H.z, H.w)) - min(min(H.x, H.y), min(H.z, H.w));
float Distance = length(P - Eye);
float Room = 40.0 + 0.006 * Distance + 0.6 * Steps;
float OnGround = 1.0 - saturate((abs(P.z - Height) - Room) / Room);

float2 State = lerp(lerp(float2(A.b, A.a), float2(B.b, B.a), F.x), lerp(float2(C.b, C.a), float2(D.b, D.a), F.x), F.y);
State = smoothstep(0.35, 0.65, State) * Pathing;
float3 Color = State.x >= State.y ? float3(0.9, 0.03, 0.02) : float3(1.0, 0.17, 0.0);
float Fill = 0.45 * max(State.x, State.y);

float Lines = 0.0;
if (GridSize > 0.0)
{
    // What a pixel covers of the ground to the north and to the east; more along the look than across it. Thinner lines would
    // fall between two pixels.
    float Pixel = Distance * 2.0 / (ResolvedView.ViewToClip[0][0] * ResolvedView.ViewSizeAndInvSize.x);
    float3 Look = (P - Eye) / max(Distance, 1.0);
    float2 Along = Look.xy / max(length(Look.xy), 0.0001);
    float Longer = 1.0 / max(abs(Look.z), 0.1);
    float2 Wide = max(Pixel * sqrt(Along * Along * Longer * Longer + Along.yx * Along.yx), 0.5);
    for (int Index = 0; Index < 2; ++Index)
    {
        // Every fifth line is stronger, and stays when the others get too close together.
        float Size = Index == 0 ? GridSize : GridSize * 5.0;
        float2 Beside = abs(frac(P.xy / Size + 0.5) - 0.5) * Size;
        float2 Half = max(Index == 0 ? 2.0 : 3.5, Wide * 0.6);
        float2 Line = 1.0 - smoothstep(Half, Half + Wide, Beside);
        float2 Fade = saturate((Size / Wide - 8.0) / 14.0);
        Lines = max(Lines, max(Line.x * Fade.x, Line.y * Fade.y) * (Index == 0 ? 0.26 : 0.45));
    }
}
float Opacity = Lines + Fill * (1.0 - Lines);
Color = lerp(Color, float3(0.75, 0.82, 0.85), Lines / max(Opacity, 0.0001));
return float4(Color, Opacity * OnGround);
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


def find_first_texture():
    """The builder puts its own in place; until then any texture of the engine will do."""
    for path in ("/Engine/EngineResources/Black", "/Engine/EngineResources/WhiteSquareTexture",
                 "/Engine/EngineResources/DefaultTexture"):
        texture = unreal.load_asset(path)
        if texture:
            kind = unreal.MaterialSamplerType
            return texture, kind.SAMPLERTYPE_COLOR if texture.get_editor_property("srgb") else kind.SAMPLERTYPE_LINEAR_COLOR
    raise RuntimeError("no texture to start with")


def add_code(material, inputs):
    code = node(material, "Custom", -500, 0, code=CODE, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT4,
                description="Grid and pathing")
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
    material.set_editor_property("material_domain", unreal.MaterialDomain.MD_DEFERRED_DECAL)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    texture, sampler = find_first_texture()
    inputs = {"P": (node(material, "WorldPosition", -1100, -300), ""),
              "Eye": (node(material, "CameraPositionWS", -1100, -200), ""),
              "Ground": (node(material, "TextureObjectParameter", -1100, -100, parameter_name="Ground", texture=texture,
                              sampler_type=sampler), "")}
    for index, (name, value) in enumerate(SCALARS):
        inputs[name] = (node(material, "ScalarParameter", -1100, 150 + 100 * index, parameter_name=name, default_value=value), "")
    for index, (name, value) in enumerate(VECTORS):
        vector = node(material, "VectorParameter", -1100, 400 + 200 * index, parameter_name=name,
                      default_value=unreal.LinearColor(*value))
        # The colour output of a vector parameter has three channels.
        both = node(material, "AppendVector", -800, 400 + 200 * index)
        link(vector, "", both, "A")
        link(vector, "A", both, "B")
        inputs[name] = (both, "")
    code = add_code(material, inputs)
    color = node(material, "ComponentMask", -250, 0, r=True, g=True, b=True, a=False)
    opacity = node(material, "ComponentMask", -250, 200, r=False, g=False, b=False, a=True)
    link(code, "", color, "")
    link(code, "", opacity, "")
    glow = node(material, "Multiply", -50, 100, const_b=GLOW)
    link(color, "", glow, "A")
    MEL.connect_material_property(color, "", unreal.MaterialProperty.MP_BASE_COLOR)
    MEL.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    MEL.connect_material_property(opacity, "", unreal.MaterialProperty.MP_OPACITY)
    MEL.recompile_material(material)
    saved = unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    registry = unreal.AssetRegistryHelpers.get_asset_registry()
    needed = registry.get_dependencies("%s/%s" % (FOLDER, NAME), unreal.AssetRegistryDependencyOptions())
    print("%s saved %s, expressions %d, needs %s" % (NAME, saved, MEL.get_num_material_expressions(material),
                                                     [str(name) for name in needed or []]))
    return saved
