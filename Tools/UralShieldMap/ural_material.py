"""Build Ural's four painted surfaces and feed the project's environment RVT."""
import unreal as ue

DIR = "/Game/RTS_Survival/Materials/ground/Landscape/UralShield"
NAME = "M_UralShield_Tundra"
MEL = ue.MaterialEditingLibrary
LAYERS = [
    ("GrassCastle", "Lichen heath", "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Textures/T_Berlin_BerlinScrub_", "D", (.88, .99, .80)),
    ("SlateScree", "Exposed slate", "/Game/RTS_Survival/Materials/ground/SmallHills/T_Desert_Western_Ground_Gravel_Slate_01_venoehv_1K_", "D", (.72, .80, .88)),
    ("DarkEarth", "Thaw mud", "/Game/RTS_Survival/Materials/ground/Landscape/Berlin/Textures/T_Berlin_BerlinMud_", "D", (.69, .77, .74)),
    ("GraySand", "Rail ballast", "/Game/RTS_Survival/StarterContent/Textures/T_Ground_Gravel_", "D", (.88, .86, .82)),
]


def build():
    path = DIR + "/" + NAME
    mat = ue.load_asset(path) if ue.EditorAssetLibrary.does_asset_exist(path) else None
    if mat and ue.EditorAssetLibrary.get_metadata_tag(mat,"UralTerrainVersion") == "4":
        return mat
    if mat:
        while MEL.get_num_material_expressions(mat):
            before = MEL.get_num_material_expressions(mat)
            MEL.delete_all_material_expressions(mat)
            assert MEL.get_num_material_expressions(mat) < before
    else:
        mat = ue.AssetToolsHelpers.get_asset_tools().create_asset(NAME, DIR, ue.Material, ue.MaterialFactoryNew())

    def node(cls, x, y, **props):
        e = MEL.create_material_expression(mat, cls, x, y)
        for key, value in props.items():
            e.set_editor_property(key, value)
        return e

    def wire(src, dest, pin, out=""):
        if not MEL.connect_material_expressions(src, out, dest, pin):
            raise RuntimeError("Material pin " + pin)

    uv = node(ue.MaterialExpressionLandscapeLayerCoords, -1500, 0, mapping_scale=2.4)
    for i, (weight, title, texture, suffix, tint) in enumerate(LAYERS):
        y = i * 480
        samples = []
        for j, (end, mode) in enumerate(((suffix, ue.MaterialSamplerType.SAMPLERTYPE_COLOR),
                                         ("N", ue.MaterialSamplerType.SAMPLERTYPE_NORMAL))):
            tex = ue.load_asset(texture + end)
            if not tex:
                raise RuntimeError(texture + end)
            sample = node(ue.MaterialExpressionTextureSample, -900, y+j*210, texture=tex, sampler_type=mode)
            wire(uv, sample, "UVs")
            samples.append(sample)
        color = node(ue.MaterialExpressionMultiply, -430, y)
        tint_param = node(ue.MaterialExpressionVectorParameter, -900, y-140, parameter_name=title+" tint",
                          default_value=ue.LinearColor(*tint, 1))
        wire(samples[0],color,"A","RGB")
        wire(tint_param,color,"B")
        mask = node(ue.MaterialExpressionLandscapeLayerSample, -430, y+160, parameter_name=weight)
        weighted = []
        for j,src in enumerate((color,samples[1])):
            term = node(ue.MaterialExpressionMultiply, 0, y+j*150)
            wire(src,term,"A")
            wire(mask,term,"B")
            if i:
                blend = node(ue.MaterialExpressionAdd, i*270, y+j*150)
                wire((albedo,normal)[j],blend,"A")
                wire(term,blend,"B")
                term = blend
            weighted.append(term)
        albedo, normal = weighted
    unit_normal = node(ue.MaterialExpressionNormalize, 1100, 600)
    wire(normal,unit_normal,"VectorInput")
    macro_uv = node(ue.MaterialExpressionLandscapeLayerCoords, 540,-740,mapping_scale=54)
    macro = node(ue.MaterialExpressionTextureSample,790,-740,
                 texture=ue.load_asset("/Game/RTS_Survival/Materials/ImperfectionsAndNoise/T_MacroVariation"))
    wire(macro_uv,macro,"UVs")
    heath = node(ue.MaterialExpressionVectorParameter,800,-560,parameter_name="Sheltered ground",
                 default_value=ue.LinearColor(.74,.81,.73,1))
    frost = node(ue.MaterialExpressionVectorParameter,800,-400,parameter_name="Wind exposed ground",
                  default_value=ue.LinearColor(1.56,1.54,1.59,1))
    tint = node(ue.MaterialExpressionLinearInterpolate,1080,-520)
    wire(heath,tint,"A")
    wire(frost,tint,"B")
    wire(macro,tint,"Alpha","R")
    surface = node(ue.MaterialExpressionMultiply,1380,-220)
    wire(tint,surface,"A")
    wire(albedo,surface,"B")
    rough = node(ue.MaterialExpressionScalarParameter, 720, 0, parameter_name="Surface roughness", default_value=.91)
    for src, prop in ((surface,ue.MaterialProperty.MP_BASE_COLOR),(unit_normal,ue.MaterialProperty.MP_NORMAL),
                      (rough,ue.MaterialProperty.MP_ROUGHNESS)):
        assert MEL.connect_material_property(src, "", prop)
    rvt = node(ue.MaterialExpressionRuntimeVirtualTextureOutput, 1200, 850)
    wire(surface,rvt,"BaseColor")
    wire(rough,rvt,"Roughness")
    ws_normal = node(ue.MaterialExpressionTransform, 1100, 1000,
                     transform_source_type=ue.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_TANGENT,
                     transform_type=ue.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    wire(unit_normal,ws_normal,"")
    wire(ws_normal,rvt,"Normal")
    wp = node(ue.MaterialExpressionWorldPosition,720,1250)
    z = node(ue.MaterialExpressionComponentMask,960,1250,r=False,g=False,b=True,a=False)
    wire(wp,z,"")
    wire(z,rvt,"WorldHeight")
    MEL.recompile_material(mat)
    ue.EditorAssetLibrary.set_metadata_tag(mat,"UralTerrainVersion","4")
    assert ue.EditorAssetLibrary.save_loaded_asset(mat,False)
    return mat
