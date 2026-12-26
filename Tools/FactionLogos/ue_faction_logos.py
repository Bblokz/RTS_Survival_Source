"""Puts the faction logos of 2026-12-25 in the game with the team color on them. Headless, safe to run again:
  UnrealEditor-Cmd RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nullrhi
Pictures come from UISkins/Flags/build_team_color_textures.py. Report: Saved/AgentScripts/FactionIcons/faction_logos.json.
1. Imports the pictures and their masks (R = where the team color goes, G = light and dark).
2. MF_TeamColor_Logo: lerp(picture, TeamColor * G * G, R * TeamColor.a); alpha 0 returns the picture bit for bit.
3. MF_Apply4xSquareStamp (every vehicle): 4x4 atlas, mask atlas on the same tile, the logo function on the stamp color.
4. Vehicle materials that painted the team camo over the stamp now stamp after it; the four Sdkfz 9 materials read the
   faction from custom primitive data 0 like all others.
5. Flags and banners (M_FlagPole, M_SovietBanner) and the KV-1 emblem: EmblemMask texture + the logo function.
"""
import json, os, traceback
import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
SRC = ROOT + "UISkins/Flags/TeamColor/"
REPORT_PATH = ROOT + "Saved/AgentScripts/FactionIcons/faction_logos.json"
MEL, EAL = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
G = "/Game/RTS_Survival/"
MASTERS = G + "Blueprints/GroundVehicles/TrackBasedVehicle/MasterMaterials/"
FF, TC = MASTERS + "FactionFlags/", MASTERS + "TeamColor/"
SOVIET = G + "Blueprints/Buildings/BuildingExpansions/RusBuildings/SovietFlags/Mat/"
STAMPS = G + "Materials/MaterialFunctions/StampingSystem(Flags)/"
MINI = G + "Blueprints/GameUI/MiniMap/MiniMapIcons/"
KV1 = G + "Blueprints/GroundVehicles/TrackBasedVehicle/Rus_Heavy/KV1/Harvest/M_KV1_DirectorEmblem"
LOGO_FN, STAMP_FN, CAMO_FN = TC + "MF_TeamColor_Logo", STAMPS + "MF_Apply4xSquareStamp", TC + "MF_TeamColor_CamoSwap"
GERMAN, DIRECTORS = ("StrikeDivision", "Breakthrough"), ("Shield", "Forge", "Harvest")
BASE = unreal.MaterialProperty.MP_BASE_COLOR
HLSL = """// No team color (alpha 0: "Camo", neutral, most enemies): the logo keeps its own colors.
[branch] if (TeamWeight <= 0.0)
{
    return Picture.rgb;
}
// LogoMask.r = where the team color goes, LogoMask.g = light and dark of the painted part.
return lerp(Picture.rgb, Team.rgb * LogoMask.g * LogoMask.g, saturate(LogoMask.r * TeamWeight));
"""
R = {"log": [], "saved": [], "errors": []}


def log(m): unreal.log("LOGOS " + m); R["log"].append(m)
def nodes(outer, cls=unreal.MaterialExpression): return [e for e in unreal.ObjectIterator(cls) if e.get_outer() == outer]
def path(o): return o.get_path_name().split(".")[0]
def inputs(m, n): return dict(zip([str(x) for x in MEL.get_material_expression_input_names(n)], MEL.get_inputs_for_material_expression(m, n) or []))
def calls(outer, fn): return [c for c in nodes(outer, unreal.MaterialExpressionMaterialFunctionCall) if c.get_editor_property("material_function") and path(c.get_editor_property("material_function")) == fn]


def link(ok, what):
    if not ok: R["errors"].append("link failed: " + what)


def save(a):
    f = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir() + path(a)[6:] + ".uasset")
    before = os.path.getmtime(f) if os.path.exists(f) else 0
    ok = EAL.save_loaded_asset(a, only_if_is_dirty=False) and os.path.getmtime(f) > before
    (R["saved"] if ok else R["errors"]).append(("" if ok else "not saved: ") + path(a))


def texture(name, folder, kind):
    t = unreal.AssetImportTask(); t.filename = SRC + name + ".png"; t.destination_path = folder.rstrip("/"); t.destination_name = name
    t.automated = True; t.replace_existing = True; t.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([t]); x = unreal.load_asset(folder + name)
    C, L, M = unreal.TextureCompressionSettings, unreal.TextureGroup, unreal.TextureMipGenSettings
    x.set_editor_property("srgb", kind != "mask")
    x.set_editor_property("compression_settings", {"mask": C.TC_MASKS, "picture": C.TC_DEFAULT, "ui": C.TC_EDITOR_ICON}[kind])
    x.set_editor_property("lod_group", L.TEXTUREGROUP_UI if kind == "ui" else L.TEXTUREGROUP_WORLD)
    x.set_editor_property("mip_gen_settings", M.TMGS_NO_MIPMAPS if kind == "ui" else M.TMGS_FROM_TEXTURE_GROUP)
    if kind == "ui": x.set_editor_property("never_stream", True)
    save(x); return x


def import_textures():
    texture("FactionAtlas", FF, "picture"); texture("FactionAtlas_Mask", FF, "mask"); texture("T_FactionFlag_SovietStar_Mask", FF, "mask")
    for k in GERMAN:
        texture("T_FactionFlag_" + k, FF, "picture"); texture("T_FactionFlag_%s_Mask" % k, FF, "mask")
        texture("T_Faction_" + k, FF, "picture"); texture("T_Faction_%s_Team" % k, FF, "ui")
    for k in DIRECTORS: texture("T_Propaganda_DirectorOf%s_Mask" % k, SOVIET + "Textures/Emblems/", "mask")
    texture("DirectorOfHarvest_Mask", G + "Textures/Directoriate/", "mask")
    for kind, folder, dirs in (("SupplyFlag", "Supply/", DIRECTORS), ("DFStation", "DFStation/", DIRECTORS[:2])):
        for k in GERMAN: texture("T_MinimapIcon_%s_Ger%s" % (kind, k), MINI + folder, "ui"); texture("T_MinimapIcon_%s_Ger%s_Team" % (kind, k), MINI + folder, "ui")
        for k in dirs: texture("T_MinimapIcon_%s_DirectorOf%s_Team" % (kind, k), MINI + folder, "ui")


def logo_function():
    if not EAL.does_asset_exist(LOGO_FN):
        unreal.AssetToolsHelpers.get_asset_tools().create_asset("MF_TeamColor_Logo", TC.rstrip("/"), unreal.MaterialFunction, unreal.MaterialFunctionFactoryNew())
    f = unreal.load_asset(LOGO_FN); f.set_editor_property("description", "Team color on a faction logo: paints the owner's color (custom primitive data 4-7) where LogoMask.r is 1. Without a team color the picture is untouched. See Source/Docs/Rendering/TeamColorShaders.md.")
    make = lambda c, x, y: MEL.create_material_expression_in_function(f, c, x, y)
    if not nodes(f):
        ins = []
        for i, name in enumerate(("Picture", "LogoMask")):
            n = make(unreal.MaterialExpressionFunctionInput, -700, i * 180); n.set_editor_property("input_name", name)
            n.set_editor_property("input_type", unreal.FunctionInputType.FUNCTION_INPUT_VECTOR3); n.set_editor_property("sort_priority", i); ins.append(n)
        t = make(unreal.MaterialExpressionVectorParameter, -700, 360)
        for k, v in dict(parameter_name="TeamColor", group="TeamColor", default_value=unreal.LinearColor(0, 0, 0, 0), use_custom_primitive_data=True, primitive_data_index=4).items(): t.set_editor_property(k, v)
        c = make(unreal.MaterialExpressionCustom, -300, 120); L = []
        for name in ("Picture", "LogoMask", "Team", "TeamWeight"): q = unreal.CustomInput(); q.set_editor_property("input_name", name); L.append(q)
        for k, v in dict(description="Team color on the logo", code=HLSL, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, inputs=L).items(): c.set_editor_property(k, v)
        o = make(unreal.MaterialExpressionFunctionOutput, 60, 120); o.set_editor_property("output_name", "Result")
        for a, out, b, i in ((ins[0], "", c, "Picture"), (ins[1], "", c, "LogoMask"), (t, "", c, "Team"), (t, "A", c, "TeamWeight"), (c, "", o, "")): link(MEL.connect_material_expressions(a, out, b, i), "logo function " + i)
    MEL.update_material_function(f); save(f)


def stamp_function():
    f = unreal.load_asset(STAMP_FN)
    if calls(f, LOGO_FN): log("stamp function already done"); return
    combine, sample = calls(f, STAMPS + "MF_Combine4xStampMasks")[0], calls(f, STAMPS + "MF_SampleSquareStamp")[0]
    index = [n for n in nodes(f, unreal.MaterialExpressionFunctionInput) if str(n.get_editor_property("input_name")) == "AtlasIndex"][0]
    unused = [n for n in nodes(f, unreal.MaterialExpressionFunctionInput) if str(n.get_editor_property("input_name")) == "AtlasTilesPerAxis"][0]
    unused.set_editor_property("description", "Not used: the faction atlas is always 4x4 tiles (constant next to the atlas samples).")
    lerp = nodes(f, unreal.MaterialExpressionLinearInterpolate)
    if len(lerp) != 1: raise RuntimeError("expected one lerp in the stamp function, found %d" % len(lerp))
    make = lambda c, x, y: MEL.create_material_expression_in_function(f, c, x, y)
    four = make(unreal.MaterialExpressionConstant, 1180, 160); four.set_editor_property("r", 4.0); four.set_editor_property("desc", "Atlas tiles per axis")
    tile = make(unreal.MaterialExpressionMaterialFunctionCall, 1360, 200); tile.set_material_function(unreal.load_asset(STAMPS + "MF_StampAtlas"))
    mask = make(unreal.MaterialExpressionTextureSample, 1680, 200)
    for k, v in dict(texture=unreal.load_asset(FF + "FactionAtlas_Mask"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS, sampler_source=unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS).items(): mask.set_editor_property(k, v)
    logo = make(unreal.MaterialExpressionMaterialFunctionCall, 2000, 60); logo.set_material_function(unreal.load_asset(LOGO_FN)); logo.set_editor_property("desc", "Team color on the logo (mask atlas = same tiles as the faction atlas)")
    for a, out, b, i in ((four, "", sample, "AtlasTexturesPerRow"), (four, "", tile, "AmountTilesPerAxis"), (index, "", tile, "AtlasIndex"), (combine, "CombinedStampUV", tile, "StampLocalUV"),
                         (tile, "AtlasUV", mask, "UVs"), (sample, "StampColor", logo, "Picture"), (mask, "RGB", logo, "LogoMask"), (logo, "Result", lerp[0], "B")): link(MEL.connect_material_expressions(a, out, b, i), "stamp function " + i)
    MEL.update_material_function(f); save(f); log("stamp function done")


def vehicles():
    ar = unreal.AssetRegistryHelpers.get_asset_registry(); opt = unreal.AssetRegistryDependencyOptions(True, True, False, False, False); moved = sdkfz = 0
    for p in sorted(str(x) for x in ar.get_referencers(STAMP_FN, opt)):
        m = unreal.load_asset(p)
        if not isinstance(m, unreal.Material): continue
        stamp = calls(m, STAMP_FN)[0]; I = inputs(m, stamp); dirty = False; name = p.rsplit("/", 1)[1]
        if isinstance(I.get("AtlasIndex"), unreal.MaterialExpressionPerInstanceCustomData):
            old = I["AtlasIndex"]; s = MEL.create_material_expression(m, unreal.MaterialExpressionScalarParameter, old.get_editor_property("material_expression_editor_x"), old.get_editor_property("material_expression_editor_y"))
            for k, v in dict(parameter_name="FlagAtlasIndex", use_custom_primitive_data=True, primitive_data_index=0, default_value=0.0).items(): s.set_editor_property(k, v)
            link(MEL.connect_material_expressions(s, "", stamp, "AtlasIndex"), name + " AtlasIndex"); MEL.delete_material_expression(m, old); dirty = True; sdkfz += 1
        root = MEL.get_material_property_input_node(m, BASE); camo = calls(m, CAMO_FN)
        if camo and root == camo[0]:
            camo = camo[0]; paint = I["InDiffuse"]; before = inputs(m, camo)["BaseColor"]; out = "RGB" if isinstance(paint, unreal.MaterialExpressionTextureBase) else ""
            if isinstance(before, unreal.MaterialExpressionLinearInterpolate):   # Puma: a second paint layer without logos is mixed in
                alpha = inputs(m, before)["Alpha"]; reroute = inputs(m, before)["B"]
                mix = MEL.create_material_expression(m, unreal.MaterialExpressionLinearInterpolate, camo.get_editor_property("material_expression_editor_x") + 420, camo.get_editor_property("material_expression_editor_y"))
                for a, o, b, i in ((paint, out, before, "B"), (camo, "Result", stamp, "InDiffuse"), (camo, "Result", mix, "A"), (reroute, "", mix, "B"), (alpha, "", mix, "Alpha")): link(MEL.connect_material_expressions(a, o, b, i), name + " " + i)
                last = mix
            else:
                link(MEL.connect_material_expressions(paint, out, camo, "BaseColor"), name + " camo"); link(MEL.connect_material_expressions(camo, "Result", stamp, "InDiffuse"), name + " stamp"); last = before
            link(MEL.connect_material_property(last, "", BASE), name + " base color"); dirty = True; moved += 1
        if dirty: MEL.recompile_material(m); save(m)
    log("logo now on top of the camo: %d, Sdkfz 9 index: %d" % (moved, sdkfz))


def emblem(material_path, default_mask):
    m = unreal.load_asset(material_path); root = MEL.get_material_property_input_node(m, BASE)
    if calls(m, LOGO_FN): log(m.get_name() + " already done"); return
    x, y = root.get_editor_property("material_expression_editor_x"), root.get_editor_property("material_expression_editor_y")
    mask = MEL.create_material_expression(m, unreal.MaterialExpressionTextureSampleParameter2D, x, y + 300)
    for k, v in dict(parameter_name="EmblemMask", group="TeamColor", texture=default_mask, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS).items(): mask.set_editor_property(k, v)
    logo = MEL.create_material_expression(m, unreal.MaterialExpressionMaterialFunctionCall, x + 320, y + 120); logo.set_material_function(unreal.load_asset(LOGO_FN))
    uv = (MEL.get_inputs_for_material_expression(m, root) or [None])[0]
    if uv: link(MEL.connect_material_expressions(uv, "", mask, "UVs"), m.get_name() + " UVs")
    link(MEL.connect_material_expressions(root, "RGB", logo, "Picture"), "Picture"); link(MEL.connect_material_expressions(mask, "RGB", logo, "LogoMask"), "LogoMask"); link(MEL.connect_material_property(logo, "Result", BASE), "Base")
    MEL.recompile_material(m); save(m); log(m.get_name() + " done")


def flags():
    none = unreal.load_asset(TC + "T_TeamMask_None"); emblem(SOVIET + "M_FlagPole", none); emblem(SOVIET + "M_SovietBanner", none)
    emblem(KV1, unreal.load_asset(G + "Textures/Directoriate/DirectorOfHarvest_Mask"))
    rows = [(FF + "MI_%s%s" % (k, w), FF + "T_FactionFlag_%s_Mask" % k) for k in GERMAN for w in ("Banner", "Pole")] + [(FF + "MI_SovietFlagPole", FF + "T_FactionFlag_SovietStar_Mask")]
    rows += [(SOVIET + "Emblems/MI_Emblem_DirectorOf" + k, SOVIET + "Textures/Emblems/T_Propaganda_DirectorOf%s_Mask" % k) for k in DIRECTORS]
    for p, t in rows:
        mi = unreal.load_asset(p); MEL.set_material_instance_texture_parameter_value(mi, "EmblemMask", unreal.load_asset(t)); MEL.update_material_instance(mi)
        got = MEL.get_material_instance_texture_parameter_value(mi, "EmblemMask")
        if not got or path(got) != t: R["errors"].append("mask not set: " + p)
        save(mi)


try:
    only = os.environ.get("LOGO_STEP")                      # one step again, after a save that another editor blocked
    if only:
        {"stamp_function": stamp_function, "vehicles": vehicles, "flags": flags}[only]()
        raise SystemExit
    import_textures()
    if R["errors"]:                                         # the 4x4 atlas and the stamp function must change together
        raise RuntimeError("a picture is held open by another editor: nothing else changed, run again later")
    for step in (logo_function, stamp_function, vehicles, flags): step()
except SystemExit:
    pass
except Exception:
    R["errors"].append(traceback.format_exc())
json.dump(R, open(REPORT_PATH, "w"), indent=1)
unreal.log("LOGOS_DONE saved=%d errors=%d" % (len(R["saved"]), len(R["errors"])))
