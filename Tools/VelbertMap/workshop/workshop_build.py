"""Workshop package of Ger_Velbert in Unreal: textures, materials, meshes, Blueprints. Writes only below /Game/RTS_Survival/Blueprints/Environment/Velbert/Workshop.

    bash ue.sh build workshop_build.py WS_STEPS=textures,materials,meshes,smoke,mills,yard,railway,evacuation [WS_ONLY=<part of a name>+<part>]

mills, evacuation: the editor must hold AVelbertMill / AVelbertEvacuation. Assets outside the folder are read, never changed.
"""
import json
import math
import os
import sys
import time
import traceback
import types

import unreal

TOOLS = "D:/UE5Projects/RTS_Survival/Source/Tools/"
sys.path[:0] = [TOOLS + "BerlinMap/ruinkit", TOOLS + "WallChunks", TOOLS + "WarsawMap/pockets", TOOLS + "VelbertMap/workshop"]
import who  # noqa: E402
import workshop_layout as L  # noqa: E402

V = "V:/RR_Velbert/workshop/"
HOME = L.HOME
MATS, TEXS, MESHES = HOME + "/Materials", HOME + "/Textures", HOME + "/Meshes"
EAL, MEL = unreal.EditorAssetLibrary, unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
SMS = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
SETS = ["Stone", "Brick", "Infill", "Slate", "Pantile", "Felt", "Timber", "Metal", "Atlas", "Floor", "Rubble", "Ballast", "Scrap", "Mud", "Setts"]
TONES = {"M_TigerII_Hull": (.27, .26, .22), "M_JagdPanther_Hull": (.34, .32, .28), "M_OpelBlitz": (.42, .40, .36), "M_Rus_CamoNet": (.34, .52, .36), "M_Rus_CamoNet_Opaque": (.34, .52, .36)}      # how much of the colour stays
ONLY = [p for p in os.environ.get("WS_ONLY", "").split("+") if p]                       # empty: everything
FAILS, WAITING = [], []


TRIAL = HOME + "Trial" if os.environ.get("WS_TRIAL") else HOME                              # WS_TRIAL=1: decal pictures, their materials and Blueprints go to a folder that no map uses

BIG = os.environ.get("WS_BIG") == "1"                                                       # the big fall of round 7 (workshop_fall.py); off: the state of round 6


def wanted(name):
    return not ONLY or any(p in name for p in ONLY)


def log(text):
    unreal.log("WSP " + str(text))


def fail(text):
    FAILS.append(str(text))
    log("FAILED " + str(text))


def need(path):
    asset = unreal.load_asset(path)
    if asset is None:
        fail("missing " + path)
    return asset


def disk(asset):
    return "D:/UE5Projects/RTS_Survival/Content/" + asset.get_path_name().split(".")[0][len("/Game/"):] + ".uasset"


def held(asset):
    return os.path.exists(disk(asset)) and any(pid != os.getpid() for pid, _app in who.holders([disk(asset).replace("/", "\\")]))


TRIAL_STEPS = {"roof", "crack", "fall", "fire", "yard_decals", "yard", "mills"}             # these write only below TRIAL; every other step writes meshes, textures or materials into the real folder


def may_write(path):
    """The real folder is on the map: only with an installation window for vel-workshop and without WS_TRIAL."""
    if path.startswith(HOME + "Trial/"):
        return True
    try:
        with open("V:/RR_Velbert/locks/install_window.txt", encoding="utf-8", errors="replace") as f:
            return TRIAL == HOME and path.startswith(HOME + "/") and "vel-workshop" in f.read()
    except OSError:
        return False


def save(asset):
    if not may_write(asset.get_path_name()):
        fail("REFUSED to save into the real folder: " + asset.get_path_name())
        return
    if not asset.get_path_name().startswith(HOME):
        return fail("not mine: " + asset.get_path_name())
    if held(asset) or not EAL.save_loaded_asset(asset, False):
        WAITING.append(asset)


def save_the_rest(minutes=15):
    """Files another editor had open."""
    end = time.time() + minutes * 60
    while WAITING and time.time() < end:
        for asset in list(WAITING):
            if not held(asset) and EAL.save_loaded_asset(asset, False):
                WAITING.remove(asset)
        if WAITING:
            time.sleep(3)
    for asset in WAITING:
        fail("save " + asset.get_path_name())


# ------------------------------------------------------------------ textures
def textures():
    tc, tg = unreal.TextureCompressionSettings, unreal.TextureGroup
    names = ["T_VEL_WS_%s_%s" % (s, k) for s in SETS for k in ("BC", "N", "ORM")] + ["T_VEL_WS_Atlas_E", "T_VEL_WS_Yard_BCO", "T_VEL_WS_Yard_NRS", "T_VEL_WS_Print_BCO", "T_VEL_WS_Print_NRS"]
    for name in names:
        if not wanted(name):
            continue
        task = unreal.AssetImportTask()
        task.filename, task.destination_path, task.destination_name = V + "tex/" + name + ".png", TEXS, name
        task.automated, task.replace_existing, task.save = True, True, False
        AT.import_asset_tasks([task])
        tex, kind = need(TEXS + "/" + name), name.rsplit("_", 1)[1]
        tex.set_editor_property("compression_settings", {"N": tc.TC_NORMALMAP, "ORM": tc.TC_MASKS, "NRS": tc.TC_MASKS, "E": tc.TC_MASKS, "BC": tc.TC_BC7, "BCO": tc.TC_BC7}[kind])
        tex.set_editor_property("srgb", kind in ("BC", "BCO"))
        tex.set_editor_property("lod_group", tg.TEXTUREGROUP_WORLD_NORMAL_MAP if kind == "N" else tg.TEXTUREGROUP_WORLD)
        if kind in ("BCO", "NRS"):
            tex.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP), tex.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        save(tex)
        log("texture %s %dx%d" % (name, tex.blueprint_get_size_x(), tex.blueprint_get_size_y()))


# ------------------------------------------------------------------ materials
WEATHER = """// Vertex colour: R soot, G moss, B dust. All three gather where the occlusion map says a joint or corner is.
float Edge = (1 - Orm.r) + 0.55;
float Dust = saturate(Col.b * DustAmount * Edge);
float Moss = saturate(Col.g * MossAmount * Edge * 1.35);
float Soot = saturate(Col.r * SootAmount);
"""
COLOUR = WEATHER + """float Tone = dot(Base, float3(0.3, 0.59, 0.11));
float3 C = lerp(Base, float3(0.185, 0.125, 0.075), Dust * 0.75);
C = lerp(C, lerp(float3(0.020, 0.026, 0.010), float3(0.085, 0.088, 0.034), saturate(Tone * 2)), Moss);
return lerp(C, C * float3(0.16, 0.145, 0.135), Soot * 0.85);"""
SURFACE = WEATHER + """float Clean = 1 - saturate(Dust + Moss + Soot * 0.5);
return float3(Orm.r, Orm.g * Clean + (1 - Clean) * 0.88, Orm.b * Clean);"""


def expression(m, cls, x, y, **props):
    node = MEL.create_material_expression(m, cls, x, y)
    for k, v in props.items():
        node.set_editor_property(k, v)
    return node


def texture(m, name, asset, sampler, x, y):
    return expression(m, unreal.MaterialExpressionTextureSampleParameter2D, x, y, parameter_name=name, texture=need(asset), sampler_type=sampler)


def custom(m, name, code, inputs, x, y):
    pins = []
    for pin in inputs:
        c = unreal.CustomInput()
        c.set_editor_property("input_name", pin)
        pins.append(c)
    return expression(m, unreal.MaterialExpressionCustom, x, y, description=name, code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT3, inputs=pins)


def master(name):
    path = MATS + "/" + name
    m = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())
    MEL.delete_all_material_expressions(m)
    return m


def check(links, name):
    if not all(links):
        fail("%s: %d links" % (name, links.count(False)))


def works_master():
    """Base colour, normal, ORM and the weather painted into the vertex colour. No master of the project reads soot, moss and dust from the vertices."""
    m, st, prop = master("M_VEL_Works"), unreal.MaterialSamplerType, unreal.MaterialProperty
    base = texture(m, "BaseTex", TEXS + "/T_VEL_WS_Stone_BC", st.SAMPLERTYPE_COLOR, -1100, -400)
    normal = texture(m, "NormalTex", TEXS + "/T_VEL_WS_Stone_N", st.SAMPLERTYPE_NORMAL, -1100, 500)
    orm = texture(m, "OrmTex", TEXS + "/T_VEL_WS_Stone_ORM", st.SAMPLERTYPE_MASKS, -1100, -100)
    col = expression(m, unreal.MaterialExpressionVertexColor, -1100, 200)
    amounts = [expression(m, unreal.MaterialExpressionScalarParameter, -800, 250 + 90 * i, parameter_name=n, default_value=1.0) for i, n in enumerate(("DustAmount", "MossAmount", "SootAmount"))]
    c, s = custom(m, "WeatheredColour", COLOUR, ("Base", "Orm", "Col", "DustAmount", "MossAmount", "SootAmount"), -450, -300), custom(m, "WeatheredSurface", SURFACE, ("Orm", "Col", "DustAmount", "MossAmount", "SootAmount"), -450, 0)
    link = MEL.connect_material_expressions
    done = [link(base, "RGB", c, "Base")]
    for node in (c, s):
        done += [link(orm, "RGB", node, "Orm"), link(col, "", node, "Col")] + [link(a, "", node, a.get_editor_property("parameter_name")) for a in amounts]
    done += [MEL.connect_material_property(c, "", prop.MP_BASE_COLOR), MEL.connect_material_property(normal, "RGB", prop.MP_NORMAL)]
    for i, (channel, target) in enumerate((("r", prop.MP_AMBIENT_OCCLUSION), ("g", prop.MP_ROUGHNESS), ("b", prop.MP_METALLIC))):
        mask = expression(m, unreal.MaterialExpressionComponentMask, -150, 80 * i, **{k: k == channel for k in "rgba"})
        done += [link(s, "", mask, ""), MEL.connect_material_property(mask, "", target)]
    check(done, "M_VEL_Works")
    MEL.recompile_material(m)
    save(m)


def glow_master():
    """Panes, lamps, the crack of light: the atlas as light; the red of the vertex colour dims it."""
    m, st = master("M_VEL_WorkGlow"), unreal.MaterialSamplerType
    m.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    m.set_editor_property("two_sided", True)
    base = texture(m, "BaseTex", TEXS + "/T_VEL_WS_Atlas_BC", st.SAMPLERTYPE_COLOR, -800, 0)
    mask = texture(m, "GlowTex", TEXS + "/T_VEL_WS_Atlas_E", st.SAMPLERTYPE_MASKS, -800, 250)
    col = expression(m, unreal.MaterialExpressionVertexColor, -800, 500)
    glow = expression(m, unreal.MaterialExpressionScalarParameter, -800, 700, parameter_name="Glow", default_value=3.0)
    out = custom(m, "Glow", "return Base * Mask.r * Glow * saturate(1 - Col.r);", ("Base", "Mask", "Col", "Glow"), -400, 0)
    link = MEL.connect_material_expressions
    check([link(base, "RGB", out, "Base"), link(mask, "RGB", out, "Mask"), link(col, "", out, "Col"), link(glow, "", out, "Glow"), MEL.connect_material_property(out, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)], "M_VEL_WorkGlow")
    MEL.recompile_material(m)
    save(m)


def crack():
    """Boards with a crack of light between them, for the covers of the dark state. The glow material is unlit: on it such a cover was a black card with two amber lines."""
    global MATS
    keep, MATS = MATS, TRIAL + "/Materials"
    m, st, prop = master("M_VEL_WorkCrack"), unreal.MaterialSamplerType, unreal.MaterialProperty
    MATS = keep
    base = texture(m, "BaseTex", TRIAL + "/Textures/T_VEL_WS_Atlas_BC", st.SAMPLERTYPE_COLOR, -800, 0)
    mask = texture(m, "GlowTex", TRIAL + "/Textures/T_VEL_WS_Atlas_E", st.SAMPLERTYPE_MASKS, -800, 250)
    normal = texture(m, "NormalTex", TRIAL + "/Textures/T_VEL_WS_Atlas_N", st.SAMPLERTYPE_NORMAL, -800, 500)
    orm = texture(m, "OrmTex", TRIAL + "/Textures/T_VEL_WS_Atlas_ORM", st.SAMPLERTYPE_MASKS, -800, 750)
    glow = expression(m, unreal.MaterialExpressionScalarParameter, -800, 1000, parameter_name="Glow", default_value=1.2)
    boards = custom(m, "Boards", "return Base * (1 - Mask.r);", ("Base", "Mask"), -400, 0)
    light = custom(m, "Crack", "return Base * Mask.r * Glow;", ("Base", "Mask", "Glow"), -400, 250)
    link = MEL.connect_material_expressions
    done = [link(base, "RGB", boards, "Base"), link(mask, "RGB", boards, "Mask"), link(base, "RGB", light, "Base"), link(mask, "RGB", light, "Mask"), link(glow, "", light, "Glow")]
    done += [MEL.connect_material_property(boards, "", prop.MP_BASE_COLOR), MEL.connect_material_property(light, "", prop.MP_EMISSIVE_COLOR), MEL.connect_material_property(normal, "RGB", prop.MP_NORMAL)]
    done += [MEL.connect_material_property(orm, c, p) for c, p in (("R", prop.MP_AMBIENT_OCCLUSION), ("G", prop.MP_ROUGHNESS), ("B", prop.MP_METALLIC))]
    check(done, "M_VEL_WorkCrack")
    MEL.recompile_material(m)
    save(m)


def instance(name, parent, folder=MATS):
    path = folder + "/" + name
    mi = unreal.load_asset(path) if EAL.does_asset_exist(path) else AT.create_asset(name, folder, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    MEL.set_material_instance_parent(mi, need(parent))
    return mi


def fill(mi, scalars, tex):
    have = {str(n) for f in (MEL.get_texture_parameter_names, MEL.get_scalar_parameter_names) for n in f(mi)}
    for k in [*scalars, *tex]:
        if k not in have:
            fail("%s has no parameter %s" % (mi.get_name(), k))
    for k, v in scalars.items():
        MEL.set_material_instance_scalar_parameter_value(mi, k, v)
    for k, v in tex.items():
        MEL.set_material_instance_texture_parameter_value(mi, k, v)
        if v is None or MEL.get_material_instance_texture_parameter_value(mi, k) != v:
            fail("%s: %s not set" % (mi.get_name(), k))
    MEL.update_material_instance(mi)
    save(mi)


def materials():
    if not ONLY:                                                              # a new master also needs the step `holes`
        works_master()
        glow_master()
    for s in [q for q in SETS if wanted(q)]:
        fill(instance("MI_VEL_WS_" + s, MATS + "/M_VEL_Works"), {}, {p: need("%s/T_VEL_WS_%s_%s" % (TEXS, s, k)) for p, k in (("BaseTex", "BC"), ("NormalTex", "N"), ("OrmTex", "ORM"))})
    fill(instance("MI_VEL_WS_Glow", MATS + "/M_VEL_WorkGlow"), {"Glow": 3.0}, {})
    decal_materials()


RUBBLE = L.B + "Environment/Berlin/RubbleDecals/M_BerlinRubbleDecal"
FILINGS = TRIAL + "/Materials/M_VEL_WorkFilings"


def filings_master():
    """The shared rubble decal has no metal output, so steel filings lay there as grey paint. A copy of it with the piece mask (NRS alpha) as metal; the shared one is only read."""
    if EAL.does_asset_exist(FILINGS):
        return
    if not may_write(FILINGS):
        return fail("REFUSED: " + FILINGS)
    m, prop = EAL.duplicate_asset(RUBBLE, FILINGS), unreal.MaterialProperty
    rough = MEL.get_material_property_input_node(m, prop.MP_ROUGHNESS)
    sheet = [e for e in MEL.get_inputs_for_material_expression(m, rough) if isinstance(e, unreal.MaterialExpressionTextureSampleParameter2D) and str(e.get_editor_property("parameter_name")) == "RubbleNRS"]
    if len(sheet) != 1:
        return fail("M_VEL_WorkFilings: the NRS picture was not found")
    check([MEL.connect_material_property(sheet[0], "A", prop.MP_METALLIC)], "M_VEL_WorkFilings")
    MEL.recompile_material(m)
    if MEL.get_material_property_input_node(m, prop.MP_METALLIC) != sheet[0]:
        fail("M_VEL_WorkFilings: metal is not connected")
    save(m)
    log("M_VEL_WorkFilings: metal from the piece mask")


def decal_materials():
    filings_master()
    for name, cell, sheet in [(n, c, "Yard") for n, c in L.DECAL_CELLS.items()] + [(n, c, "Print") for n, c in L.PRINT_CELLS.items()]:
        fill(instance("MI_VEL_WS_Decal_" + name, FILINGS if name == "Swarf" else RUBBLE, TRIAL + "/Materials"), {"Cell": float(cell)}, {p: need(TRIAL + "/Textures/T_VEL_WS_%s_%s" % (sheet, k)) for p, k in (("RubbleBCO", "BCO"), ("RubbleNRS", "NRS"))})


def yard_decals():
    """Only the ground decals: their pictures and the materials. With WS_TRIAL=1 beside the real ones."""
    global ONLY, TEXS
    keep = ONLY, TEXS
    ONLY, TEXS = ["_WS_Yard_", "_WS_Print_"], TRIAL + "/Textures"
    textures()
    ONLY, TEXS = keep
    decal_materials()


def roof():
    """The three sets that were too bright under the moon: slates of mill 1, tin and plates, blackout covers. With WS_TRIAL=1 beside the real ones."""
    global ONLY, TEXS
    keep = ONLY, TEXS
    ONLY, TEXS = ["_WS_Slate_", "_WS_Metal_", "_WS_Atlas_"], TRIAL + "/Textures"
    textures()
    for s in ("Slate", "Metal", "Atlas"):
        fill(instance("MI_VEL_WS_" + s, MATS + "/M_VEL_Works", TRIAL + "/Materials"), {}, {p: need("%s/T_VEL_WS_%s_%s" % (TEXS, s, k)) for p, k in (("BaseTex", "BC"), ("NormalTex", "N"), ("OrmTex", "ORM"))})
    ONLY, TEXS = keep


def toned():
    """Darker, dirtier paint for borrowed things: a copy of the material with one more factor `VelTone` before the colour, or a tint where the master has one. The originals are only read."""
    still = HOME + "/Vehicles/SM_VEL_Still_"
    sources = {}
    for path in (still + "TigerII", still + "JagdPanther", still + "OpelSupply", L.NET + "Base"):
        for s in need(path).static_materials:
            m = s.material_interface
            if m.get_name() in TONES:
                sources[m.get_name()] = m
    for name, tone in TONES.items():
        mine = MATS + "/M_VEL_Tone_" + name[2:]
        if not EAL.does_asset_exist(mine):
            if name not in sources:
                fail("no material " + name)
                continue
            m = EAL.duplicate_asset(sources[name].get_path_name().split(".")[0], mine)
            pin = unreal.MaterialProperty.MP_BASE_COLOR
            node, out = MEL.get_material_property_input_node(m, pin), MEL.get_material_property_input_node_output_name(m, pin)
            if node is None:
                fail(name + ": no colour node")
                continue
            by = MEL.create_material_expression(m, unreal.MaterialExpressionVectorParameter, 400, -900)
            by.set_editor_property("parameter_name", "VelTone"), by.set_editor_property("default_value", unreal.LinearColor(1, 1, 1, 1))
            mul = MEL.create_material_expression(m, unreal.MaterialExpressionMultiply, 600, -900)
            check([MEL.connect_material_expressions(node, out, mul, "A"), MEL.connect_material_expressions(by, "", mul, "B"), MEL.connect_material_property(mul, "", pin)], name)
            MEL.recompile_material(m)
            save(m)
        mi = instance("MI_VEL_Tone_" + name[2:], mine)
        MEL.set_material_instance_vector_parameter_value(mi, "VelTone", unreal.LinearColor(*tone, 1))
        MEL.update_material_instance(mi)
        save(mi)
    for name, vehicle in (("MI_VEL_Tone_Tiger", "TigerH1"), ("MI_VEL_Tone_PanzerIV", "PanzerIV")):
        mesh = need(still + vehicle)
        source = next((s.material_interface for s in mesh.static_materials if s.material_interface.get_name() in ("MI_Tiger1H_PostApo_Rail", "MI_PZIV_Hull_DesertAPO")), None)
        path = MATS + "/" + name
        if source is None and not EAL.does_asset_exist(path):
            fail(name + ": no source")
            continue
        mi = instance(name, source.get_path_name().split(".")[0]) if source else unreal.load_asset(path)
        MEL.set_material_instance_vector_parameter_value(mi, "DiffuseTint", unreal.LinearColor(.50, .49, .45, 1))
        MEL.update_material_instance(mi)
        save(mi)
    wear = {"MI_Tiger1H_PostApo_Rail": "MI_VEL_Tone_Tiger", "MI_PZIV_Hull_DesertAPO": "MI_VEL_Tone_PanzerIV", "MI_PZIV_Hull_DesertAPO_Rail": "MI_VEL_Tone_PanzerIV"}
    wear.update({n: "MI_VEL_Tone_" + n[2:] for n in TONES})                      # the Rail turret of the Panzer IV shows purple Radixite: here it is an ordinary gun
    for vehicle in ("TigerH1", "TigerII", "PanzerIV", "JagdPanther", "OpelSupply"):
        mesh, done = need(still + vehicle), 0
        for i, s in enumerate(mesh.static_materials):
            if s.material_interface.get_name() in wear:
                mesh.set_material(i, need(MATS + "/" + wear[s.material_interface.get_name()]))
                done += 1
        mesh.modify()
        save(mesh)
        log("TONE %s: %d new, %s" % (vehicle, done, [s.material_interface.get_name() for s in mesh.static_materials]))


def holes():
    """The shell-hole twin of every surface that a mill wall or roof has."""
    import make_wall_holes_material as mw
    mesh = need(MESHES + "/SM_VEL_Mill1_Body")
    for s in SETS:
        mi = mw.make_holes_instance(MATS + "/MI_VEL_WS_" + s, MATS, mesh, grid_axis=None, two_sided=True)
        own = need(MATS + "/MI_VEL_WS_" + s)
        for p in ("BaseTex", "NormalTex", "OrmTex"):
            if MEL.get_material_instance_texture_parameter_value(mi, p) != MEL.get_material_instance_texture_parameter_value(own, p):
                fail("%s: %s differs" % (mi.get_name(), p))
    m = need(MATS + "/M_VEL_Works_WallHoles")
    log("holes: masked %d, opaque %d instructions" % mw.check_mask_live(m))
    for pin in (unreal.MaterialProperty.MP_ROUGHNESS, unreal.MaterialProperty.MP_METALLIC, unreal.MaterialProperty.MP_NORMAL, unreal.MaterialProperty.MP_BASE_COLOR, unreal.MaterialProperty.MP_OPACITY_MASK):
        if MEL.get_material_property_input_node(m, pin) is None:
            fail("hole master lost " + str(pin))


# ------------------------------------------------------------------ meshes
def kit():
    out = {}
    for f in sorted(os.listdir(V + "fbx")):
        if f.endswith(".json"):
            out.update(json.load(open(V + "fbx/" + f)))
    return out


def import_mesh(name):
    ui = unreal.FbxImportUI()
    for key, value in dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
        ui.set_editor_property(key, value)
    data = ui.get_editor_property("static_mesh_import_data")
    opts = dict(auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE)
    for key, value in dict(opts, combine_meshes=True, remove_degenerates=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS).items():
        data.set_editor_property(key, value)
    if EAL.does_asset_exist(MESHES + "/" + name):
        aid = unreal.load_asset(MESHES + "/" + name).get_editor_property("asset_import_data")
        for key, value in opts.items():
            aid.set_editor_property(key, value)
    task = unreal.AssetImportTask()
    task.filename, task.destination_path, task.destination_name = V + "fbx/" + name + ".fbx", MESHES, name
    task.automated, task.save, task.replace_existing, task.options = True, False, True, ui
    AT.import_asset_tasks([task])


def slot_material(slot):
    return MATS + "/MI_VEL_WS_" + slot.replace("M_VEL_", "")


def slots_of(mesh):
    return [str(s.get_editor_property("material_slot_name")) for s in mesh.get_editor_property("static_materials")]


def meshes():
    k = {n: i for n, i in kit().items() if wanted(n) and n != "SM_VEL_MillWheel"}                     # the turning wheel is living's own
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    for name in k:
        import_mesh(name)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name, info in k.items():
        mesh = need(MESHES + "/" + name)
        if mesh is None:
            continue
        for i, slot in enumerate(slots_of(mesh)):
            mesh.set_material(i, need(slot_material(slot)))
        settings = SMS.get_lod_build_settings(mesh, 0)
        for key in ("generate_lightmap_u_vs", "recompute_normals", "remove_degenerates"):
            settings.set_editor_property(key, False)
        SMS.set_lod_build_settings(mesh, 0, settings)
        mesh.set_editor_property("light_map_coordinate_index", 1)
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_property("enabled", False)
        mesh.set_editor_property("nanite_settings", nanite)
        if info["tris"] > 2000:
            o = unreal.EditorScriptingMeshReductionOptions()
            o.set_editor_property("auto_compute_lod_screen_size", False)
            o.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(*p) for p in ((1.0, 1.0), (0.5, 0.36), (0.2, 0.14))])
            SMS.set_lods(mesh, o)
        mesh.modify()
        save(mesh)
        box, (lo, hi) = mesh.get_bounding_box(), info["bounds_m"]
        err = max(abs(a - b * 100) for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), list(lo) + list(hi)))
        body = mesh.get_editor_property("body_setup")
        hulls = len(body.get_editor_property("agg_geom").get_editor_property("convex_elems")) if body else 0
        tris = [mesh.get_num_triangles(i) for i in range(mesh.get_num_lods())]
        log("MESH %-30s tris %s hulls %d/%d err %.1f cm slots %d" % (name, tris, hulls, info["hulls"], err, len(slots_of(mesh))))
        if err > 5 or hulls != info["hulls"] or not SMS.has_vertex_colors(mesh):
            fail("mesh check " + name)


# ------------------------------------------------------------------ Blueprints
def blueprint(name, cls):
    """My own Blueprint; its added components are made again from the table each time."""
    import ruin_blueprints_build as rb
    path = TRIAL + "/" + name
    if not EAL.does_asset_exist(path):
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", cls)
        bp = AT.create_asset(name, TRIAL, unreal.Blueprint, factory)
        if "__root__" not in rb._named(bp):
            rb._add_component(bp, rb._named(bp)["__actor__"][0], unreal.SceneComponent, "Root")
    else:
        bp = unreal.load_asset(path)
        named = rb._named(bp)
        for n, (handle, _template) in named.items():
            if n.startswith("P_"):
                rb._delete_component(bp, named["__actor__"][0], handle)
    return bp


def put(bp, rows):
    """rows: (name, class, spec); the names get P_ in front, so that the next run finds and replaces them."""
    import ruin_blueprints_build as rb
    root = rb._named(bp)["__root__"][0]
    for name, cls, spec in rows:
        rb._add_component(bp, rb._named(bp)["P_" + spec["parent"]][0] if "parent" in spec else root if issubclass(cls, unreal.SceneComponent) else rb._named(bp)["__actor__"][0], cls, "P_" + name)
    named = rb._named(bp)
    for name, _cls, spec in rows:
        if "P_" + name not in named:
            fail("%s: no component %s" % (bp.get_name(), name))
        else:
            dress(named["P_" + name][1], spec)


def dress(comp, spec):
    if "at" in spec:
        comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
        comp.set_editor_property("relative_location", unreal.Vector(*(list(spec["at"]) + [0.0])[:3]))
        comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=spec.get("yaw", 0.0)))
        comp.set_editor_property("component_tags", list(spec.get("tags", [])))
    if "mesh" in spec:
        comp.set_editor_property("static_mesh", need(spec["mesh"]))
        solid = spec.get("solid", False)
        comp.set_editor_property("can_ever_affect_navigation", solid)
        comp.set_editor_property("receives_decals", spec.get("floor", False))
        for i, m in enumerate(spec.get("wear", [])):
            comp.set_material(i, need(m))
        if solid:
            comp.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS)
            comp.set_collision_object_type(unreal.CollisionChannel.ECC_WORLD_STATIC)
            for channel in (unreal.CollisionChannel.ECC_ENEMY, unreal.CollisionChannel.ECC_PLAYER):
                comp.set_collision_response_to_channel(channel, unreal.CollisionResponseType.ECR_IGNORE)
        else:
            comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)
        comp.set_editor_property("cast_shadow", spec.get("shadow", True))
    elif "candela" in spec:
        comp.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        comp.set_editor_property("intensity", spec["candela"])
        comp.set_editor_property("attenuation_radius", min(spec["reach"], 1200))
        comp.set_editor_property("light_color", unreal.Color(r=spec["colour"][0], g=spec["colour"][1], b=spec["colour"][2], a=255))
        comp.set_editor_property("cast_shadows", False)
    elif "system" in spec:
        comp.set_editor_property("asset", need(spec["system"]))
        comp.set_editor_property("auto_activate", False)
        comp.set_editor_property("relative_scale3d", unreal.Vector(*[spec["scale"]] * 3))
    elif "decal" in spec:
        comp.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=-90, yaw=spec["yaw"]))
        comp.set_editor_property("decal_material", need(spec["decal"]))
        comp.set_editor_property("decal_size", unreal.Vector(80, *(spec["half"] if isinstance(spec["half"], tuple) else (spec["half"], spec["half"]))))


def effect(system, sound, offset, scale, delay):
    e = unreal.WarsawPropEffect()
    for key, value in dict(System=need(system) if system else None, Sound=need(sound) if sound else None, Offset=unreal.Vector(*offset), Scale=scale, Delay=delay).items():
        e.set_editor_property(key, value)
    return e


def nav_block(row):
    cx, cy, z0, z1, hx, hy, yaw = row
    b = unreal.WarsawNavBlock()
    b.set_editor_property("Center", unreal.Vector(cx, cy, (z0 + z1) / 2)), b.set_editor_property("HalfSize", unreal.Vector(hx, hy, (z1 - z0) / 2)), b.set_editor_property("Yaw", yaw)
    return b


def mill_like(name, prefix, cfg, k, pieces):
    """A Blueprint of AVelbertMill: house, light, dark, ruin; holes; the fall."""
    import ruin_blueprints_build as rb
    bp = blueprint(name, unreal.load_class(None, "/Script/RTS_Survival.VelbertMill"))
    body, base = need(MESHES + "/%s_Body" % prefix), k[prefix + "_Body"]
    rows = [("Lamp_%d" % i, unreal.PointLightComponent, dict(at=(x * 100, y * 100, z * 100), colour=c, candela=s, reach=r, tags=["Lit"])) for i, (x, y, z, c, s, r) in enumerate(cfg.get("lamps", []))]
    rows += [("Smoke_%d" % i, unreal.NiagaraComponent, dict(at=(x * 100, y * 100, z * 100), system=n, scale=s, tags=["Lit", "Dark"])) for i, (x, y, z, n, s) in enumerate(cfg.get("smoke", []))]
    rows += [("Burn_%d" % i, unreal.NiagaraComponent, dict(at=(x * 100, y * 100, z * 100), system=n.replace(L.HOME, TRIAL) if n.endswith("Works_Fire") else n, scale=s, tags=["Destroyed"])) for i, (x, y, z, n, s) in enumerate(cfg.get("burning", []))]
    rows += [("Glow_%d" % i, unreal.PointLightComponent, dict(at=(x * 100, y * 100, z * 100), colour=c, candela=s, reach=r, tags=["Destroyed"])) for i, (x, y, z, c, s, r) in enumerate(cfg.get("glow", []))]
    if "fall" in cfg:
        rows += [("Burn_%d" % i, unreal.NiagaraComponent, dict(at=(x * 100, y * 100, z * 100), system=n, scale=1.0, tags=[tag])) for i, ((x, y, z), n, tag) in enumerate(cfg["fall"]["effects"])]
        rows += [("Glow_%d" % i, unreal.PointLightComponent, dict(at=(x * 100, y * 100, z * 100), colour=c, candela=s, reach=r, tags=[tag])) for i, ((x, y, z), c, s, r, tag) in enumerate(cfg["fall"]["lights"])]
    rows += [("Debris_%d" % i, unreal.DecalComponent, dict(at=(x * 100, y * 100, 0), decal=L.RUBBLE + n, yaw=yaw, half=100.0 * s, tags=["Destroyed"])) for i, (n, x, y, yaw, s) in enumerate(cfg.get("decals", []))]
    net = [MATS + "/MI_VEL_Tone_" + (m.get_name()[2:]) for m in [s.material_interface for s in need(L.NET + "Base").static_materials]]
    rows += [("Net_%d" % i, unreal.StaticMeshComponent, dict(at=(x * 100, y * 100, z * 100), yaw=yaw, mesh=L.NET + n, tags=["Lit", "Dark"], wear=net)) for i, (n, x, y, z, yaw) in enumerate(cfg.get("net", []))]
    rows += [("WallHoleDamage", unreal.WallHoleDamageComponent, {})]
    put(bp, rows)
    named = rb._named(bp)
    rb.setup_holes_template(named["P_WallHoleDamage"][1], "core", False, pieces, True, "B5_WS")
    named["P_WallHoleDamage"][1].set_editor_property("DamagedMaterials", [need(slot_material(s) + "_WallHoles") if s != "M_VEL_Glow" else None for s in slots_of(body)])
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for prop, part in (("StaticMesh", "Body"), ("LitMesh", "Lit"), ("DarkMesh", "Dark"), ("RuinMesh", "Ruin")):
        comp = cdo.get_editor_property(prop)
        comp.set_editor_property("static_mesh", need(MESHES + "/%s_%s" % (prefix, part)) if "%s_%s" % (prefix, part) in k else None)
        for i, slot in enumerate(slots_of(comp.get_editor_property("static_mesh")) if part == "Dark" and comp.get_editor_property("static_mesh") else []):
            if slot == "M_VEL_Glow":
                comp.set_material(i, need(TRIAL + "/Materials/M_VEL_WorkCrack"))
        comp.set_editor_property("receives_decals", False)
        comp.set_editor_property("cast_shadow", part in ("Body", "Ruin"))
    blocks = base["nav_boxes"] or cfg["nav"]
    cdo.set_editor_property("NavBlocks", [nav_block(b) for b in blocks])
    cdo.set_editor_property("health", float(cfg["health"]))
    cdo.set_editor_property("damage_reduction", float(cfg["reduction"]))
    top = min(2.4, base["bounds_m"][1][2] / 2) * 100
    lo, hi = base["bounds_m"]
    cdo.set_editor_property("aim_offset_points", [unreal.Vector(x * 80, y * 80, top) for x, y in ((lo[0], 0), (hi[0], 0), (0, lo[1]), (0, hi[1]))])
    cdo.set_editor_property("Blasts", [effect(L.BURST, L.FALL if i == 0 else None, (x * 100, y * 100, z * 100), cfg.get("burst", 1.0), t) for i, (x, y, z, t) in enumerate(cfg["blasts"])])
    cdo.set_editor_property("SwapDelay", cfg.get("swap", .55))
    if "fall" in cfg:
        import workshop_fall as F
        if cfg["fall"].get("effects"):                                          # chimney and shed do not burn
            cdo.set_editor_property("BurnSeconds", float(F.BURN_SECONDS))
        cdo.set_editor_property("Blasts", [effect(cfg["fall"]["stones"], L.FALL if i == 0 else None, (x * 100, y * 100, z * 100), F.BURST_SCALE, t) for i, (x, y, z, t) in enumerate(cfg["blasts"])] + [effect(cfg["fall"]["dust"], None, (0, 0, 0), 1.0, 0.0)])
    cdo.set_editor_property("SoundAttenuation", need(rb.COLLAPSE_ATT)), cdo.set_editor_property("SoundConcurrency", need(rb.COLLAPSE_CONC))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    if cdo.get_editor_property("StaticMesh").get_editor_property("static_mesh") != body or cdo.get_editor_property("RuinMesh").get_editor_property("static_mesh") is None:
        fail(name + ": the house mesh did not stay")
    save(bp)
    log("MILL %s parts %d nav %d health %d slots %d" % (name, len(rows), len(blocks), cfg["health"], len(slots_of(body))))


def smoke():
    """Own smoke of the stacks and the ruins. living's smoke was drawn, but nobody could see it: its colour is the tone of the night ground (35 to 46 of 255 on 58), its puffs are 15 to 25 pixels wide
    and a component's scale stretches the way of the puffs, not the puffs. Here the smoke is paler than the ground (moonlight), the puffs are metres wide, and the components stand at scale 1."""
    sys.path[:0] = [TOOLS + "BerlinMap/atmosphere"]
    import atmosphere_build as ab
    ab.FOLDER, ab.RECIPE_FILE = HOME + "/Fx", V + "smoke_recipe.json"
    puff, kind = need(L.PUFF), need(L.PAUSE)                                             # both read only: living's lit puff, and the pause beyond 150 m
    systems = []
    for name, d in L.SMOKE.items():
        end, drag, lean = d["life"][1], .3, d["lean"]
        far, top, wide = lean / drag * (end - (1 - math.exp(-drag * end)) / drag) + 200, d["rise"][1] / drag * (1 - math.exp(-drag * end)) + 300, d["box"] + d["size"][1] * d["grow"]
        one = ab.layer("Smoke", puff.get_path_name().split(".")[0], rate=d["rate"], lifetime=d["life"], size=d["size"], color_low=tuple(.85 * v for v in d["tint"]) + (1.0,), color_high=tuple(d["tint"]) + (1.0,),
                       velocity=ab.v3range((-10, -10, d["rise"][0]), (10, 10, d["rise"][1])), box=(d["box"], d["box"], min(d["box"], 40)), centre_z=0,
                       alpha_curve=[(0, 0.0), (.08, d["alpha"]), (.4, d["alpha"] * .65), (.7, d["alpha"] * .3), (1, 0.0)], size_curve=[(0, 1.0), (.3, 1 + (d["grow"] - 1) * .5), (1, d["grow"])],
                       bounds=((-wide, -wide, -150), (wide + far, wide + far, top)), drag=drag, acceleration=((lean * .55, lean * .4, 0), (lean * .8, lean * .6, 0)), rotation_rate=(-10, 10))
        state = one["emitter_properties"]["EmitterState"]                               # the system's pause is enough; an emitter that sleeps starts again as a ball
        if "bEnableDistanceCulling=True" not in state:
            raise RuntimeError("the recipe helper has changed")
        one["emitter_properties"]["EmitterState"] = state.replace("bEnableDistanceCulling=True", "bEnableDistanceCulling=False")
        systems.append({"target": L.FX + name, "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": [one]})
    with open(ab.RECIPE_FILE, "w") as f:
        json.dump({"systems": systems}, f, indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + ab.RECIPE_FILE)
    for s in systems:
        n = need(s["target"])
        n.set_editor_property("effect_type", kind)
        save(n)
    log("SMOKE systems %d" % len(systems))


def fire():
    """Flames as tall as a man's house in the ruins, with Warsaw's helper (read only). living's WreckFire is 1.5 to 3 m tall and a component's scale only spreads it: it stays for its sparks and its glow."""
    sys.path[:0] = [TOOLS + "BerlinMap/atmosphere", TOOLS + "WarsawMap/vault"]
    import vault_fx
    ab, layers = vault_fx.ab, []
    for name, d in L.FIRE.items():
        one = vault_fx.flames(name, (0, 0, 0), (d["box"], d["box"], 20), d["wide"], d["tall"], d["rate"])
        one["modules"]["InitializeParticle"]["ColorDistribution"] = ab.color_range((*d["low"], 1.0), (*d["high"], 1.0))
        state = one["emitter_properties"]["EmitterState"]
        state = state.replace("bEnableDistanceCulling=True", "bEnableDistanceCulling=False").replace("LoopBehavior=Infinite", "LoopBehavior=Once")
        i, j = state.index("LoopDuration=("), state.index("),bRecalculate")
        state = state[:i] + "LoopDuration=" + ab.frange(*d["burns"]) + state[j + 1:]                      # burns out by itself; what stays is WreckFire's embers and the glow
        if "LoopBehavior=Once" not in state or "bEnableDistanceCulling=False" not in state:
            raise RuntimeError("the recipe helper has changed: " + state)
        one["emitter_properties"]["EmitterState"] = state
        if L.FLAME:                                                              # another flame material: referred to, never copied
            one["renderer"]["Material"] = need(L.FLAME).get_path_name()
        layers.append(one)
    target, recipe = TRIAL + "/Fx/NS_VEL_Works_Fire", V + "fire_recipe.json"
    with open(recipe, "w") as f:
        json.dump({"systems": [{"target": target, "base": ab.FOUNTAIN.split(".")[0], "disable": ["Fountain"], "stateless": layers}]}, f, indent=1)
    unreal.SystemLibrary.execute_console_command(None, "RTS.ImpactVfx.BuildFromRecipe " + recipe)
    system = need(target)
    system.set_editor_property("effect_type", need(L.PAUSE))
    save(system)
    log("FIRE built")


def fall():
    """The big fires of the first minute and what stays of them, two effects for each mill."""
    import workshop_fall as F
    F.build(types.SimpleNamespace(**globals()), TRIAL + "/Fx/NS_VEL_Works_")


def mills():
    import ruin_blueprints_build as rb
    k, pieces = kit(), rb.debris_meshes()
    for n, cfg in [q for q in L.MILL.items() if wanted("BP_VEL_Mill_%d" % q[0])]:
        if BIG:
            import workshop_fall as F
            fires = dict(fall=F.burning(n, TRIAL + "/Fx/NS_VEL_Works_"))
        else:
            fires = dict(burning=L.BURNING[n], glow=L.GLOW[n])
        mill_like("BP_VEL_Mill_%d" % n, "SM_VEL_Mill%d" % n, dict(cfg, decals=L.RUIN_DECALS[n], **fires), k, pieces)
    if not (wanted("BP_VEL_Chimney") and wanted("BP_VEL_GoodsShed")):
        return
    dusty = dict(fall=dict(effects=[], lights=[], dust=TRIAL + "/Fx/NS_VEL_Works_Dust_Small", stones=TRIAL + "/Fx/NS_VEL_Works_Stones")) if BIG else {}
    mill_like("BP_VEL_Chimney", "SM_VEL_Chimney", dict(health=3500, reduction=15, nav=[(0, 0, -50, 400, 225, 225, 0)], blasts=[(0, 0, 3, 0), (0, 4, 1, .8)], swap=.3, **dusty), k, pieces)
    mill_like("BP_VEL_GoodsShed", "SM_VEL_GoodsShed", dict(health=3000, reduction=10, nav=[(0, 0, -50, 400, 520, 1130, 0)], blasts=[(0, -5, 3, 0), (0, 5, 3, .4)], swap=.4, **dusty), k, pieces)


def still(name, rows):
    """A Blueprint without states: AEnvironmentActor and its parts."""
    bp = blueprint(name, unreal.load_class(None, "/Script/RTS_Survival.EnvironmentActor"))
    put(bp, rows)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(bp)
    log("STILL %s parts %d" % (name, len(rows)))


def yard():
    k = kit()
    rows = [("%s_%02d" % (n, i), unreal.StaticMeshComponent, dict(at=L.local(L.YARD, x, y), yaw=yaw, mesh=MESHES + "/SM_VEL_Yard_" + n, solid=k["SM_VEL_Yard_" + n]["hulls"] > 0)) for i, (n, x, y, yaw) in enumerate(L.YARD_PROPS)]
    rows += [("Kit_%02d" % i, unreal.StaticMeshComponent, dict(at=L.local(L.YARD, x, y), yaw=yaw, mesh=p)) for i, (p, x, y, yaw) in enumerate(L.KIT_PROPS)]
    rows += [("Decal_%02d" % i, unreal.DecalComponent, dict(at=L.local(L.YARD, x, y), yaw=yaw, decal=TRIAL + "/Materials/MI_VEL_WS_Decal_" + n, half=h)) for i, (n, x, y, yaw, h) in enumerate(L.YARD_DECALS)]
    rows += [("Paving_%02d" % i, unreal.StaticMeshComponent, dict(at=L.local(L.YARD, x, y), yaw=yaw, mesh=MESHES + "/SM_VEL_Yard_" + n, floor=True, shadow=False)) for i, (n, x, y, yaw) in enumerate(L.PAVING)]
    if "SM_VEL_MillRace" in k:
        rows.append(("Race", unreal.StaticMeshComponent, dict(at=L.local(L.YARD, *L.MILLS[3][:2]), mesh=MESHES + "/SM_VEL_MillRace", solid=k["SM_VEL_MillRace"]["hulls"] > 0)))
    still("BP_VEL_WorkshopYard", rows)


def railway():
    k = kit()
    rows = []
    for name, info in k.items():
        if "origin" in info:
            rows.append((name.replace("SM_VEL_", ""), unreal.StaticMeshComponent, dict(at=(info["origin"][0] - L.YARD[0], info["origin"][1] - L.YARD[1], info["origin"][2] if len(info["origin"]) > 2 else 0), mesh=MESHES + "/" + name, floor=True)))
    if len(rows) < 15:
        fail("only %d pieces of track" % len(rows))
    for name, mesh, x, y, z, yaw, solid in rail_things(k):
        rows.append((name, unreal.StaticMeshComponent, dict(at=L.local(L.YARD, x, y, z), yaw=yaw, mesh=mesh, solid=solid)))
    still("BP_VEL_Railway", rows)


def rail_things(k):
    """Wagons, buffer, signal, points lever: (name, mesh, x, y, z, yaw, solid), seated on the siding's own heights."""
    import math
    lines = json.load(open(V + "rail_lines.json"))
    side, head = lines["siding"], lines["head_cm"]

    def on(y):
        i = min(range(1, len(side) - 1), key=lambda j: abs(side[j][1] - y))
        a, b = side[i - 1], side[i + 1]
        return side[i][0], side[i][1], side[i][2] + head, math.degrees(math.atan2(b[1] - a[1], b[0] - a[0])) - 90
    out = []
    for name, y, turn in (("Wagon_Flat", -35400, 0), ("Wagon_Coal", -34150, 180), ("Wagon_Van", -32950, 0)):
        x, yy, z, yaw = on(y)
        out.append((name, MESHES + "/SM_VEL_" + name, x, yy, z, yaw + turn, True))
    x, y, z, yaw = on(-31700)
    out.append(("Wagon_Old", "/Game/Hangar/Meshes/SM_TrainBoxCarRad", x, y, z - 68, yaw + 90, True))
    end = side[-1]
    out.append(("Buffer", MESHES + "/SM_VEL_Yard_Buffer", end[0], end[1], end[2], on(end[1])[3], True))
    first = side[0]
    out += [("SwitchStand", MESHES + "/SM_VEL_Yard_SwitchStand", first[0] - 260, first[1] + 150, first[2], 180, False), ("Signal", MESHES + "/SM_VEL_Yard_Signal", -9080, -37100, 0, 90, False),
            ("Signal_East", MESHES + "/SM_VEL_Yard_Signal", -9250, -24000, 0, -90, False)]
    return out


def evacuation():
    k = kit()
    bp = blueprint("BP_VEL_Evacuation", unreal.load_class(None, "/Script/RTS_Survival.VelbertEvacuation"))
    rows, vehicles, blocks = [], [], []
    stand = k["SM_VEL_Yard_Stand"]
    for i, (name, d) in enumerate(L.drives().items()):
        x, y, z = d["to_column"][0]
        rows.append((name, unreal.StaticMeshComponent, dict(at=L.local(L.YARD, x, y, z), yaw=d["yaw"], mesh=HOME + "/Vehicles/" + d["mesh"])))
        for tag, p in (("Truck" if name.startswith("Truck") else "Column", d["to_column"][-1]),):
            rows.append(("%s_%d" % (tag, i), unreal.SceneComponent, dict(at=L.local(L.YARD, *p), yaw=90 * (1 if L.VEHICLES[name][4] > 0 else -1), tags=[tag])))
        if name in L.LOADS:
            load, *at, turn = L.LOADS[name]
            rows.append(("Load_" + name, unreal.StaticMeshComponent, dict(at=at, yaw=turn, mesh=MESHES + "/" + load, parent=name)))
        if not name.startswith("Truck"):
            rows.append(("Stand_%d" % i, unreal.StaticMeshComponent, dict(at=L.local(L.YARD, x, y), yaw=d["yaw"], mesh=MESHES + "/SM_VEL_Yard_Stand")))
            c = L.local(L.YARD, x, y)
            blocks.append(nav_block([c[0], c[1], 0, 200, 340, 200, d["yaw"]]))
        def points(way):
            return "(%s)" % ",".join("(X=%.1f,Y=%.1f,Z=%.1f)" % L.local(L.YARD, *p) for p in way)
        v = unreal.VelbertEvacuationVehicle()
        # As text: the members are EditDefaultsOnly, which Python may not set one by one on a struct.
        v.import_text('(ComponentName="P_%s",WayToColumn=%s,WayOut=%s,ColumnDelay=%.2f,ExitDelay=%.2f,MeshYaw=0.0)' % (name, points(d["to_column"]), points(d["out"]), *d["delays"]))
        if str(v.get_editor_property("ComponentName")) != "P_" + name or len(v.get_editor_property("WayOut")) != len(d["out"]) or len(v.get_editor_property("WayToColumn")) != len(d["to_column"]):
            fail("evacuation: %s was not read" % name)
        vehicles.append(v)
    rows.append(("Exit_0", unreal.SceneComponent, dict(at=L.local(L.YARD, *L.ROAD[-1]), yaw=-90, tags=["Exit"])))
    _n, hull, (x, y, yaw), up = L.STAYS
    c = L.local(L.YARD, x, y)
    rows += [("Hull_Stays", unreal.StaticMeshComponent, dict(at=(c[0], c[1], up), yaw=yaw, mesh=hull, wear=[MATS + "/MI_VEL_Tone_Tiger"])), ("Stand_Stays", unreal.StaticMeshComponent, dict(at=c, yaw=yaw, mesh=MESHES + "/SM_VEL_Yard_Stand"))]
    blocks.append(nav_block([c[0], c[1], 0, 200, 340, 200, yaw]))
    put(bp, rows)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("Vehicles", vehicles)
    cdo.set_editor_property("NavBlocks", blocks)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    if len(cdo.get_editor_property("Vehicles")) != len(vehicles):
        fail("evacuation: vehicles did not stay")
    save(bp)
    log("EVACUATION parts %d vehicles %d stand hulls %d" % (len(rows), len(vehicles), stand["hulls"]))


STEPS = [s for s in os.environ.get("WS_STEPS", "").split(",") if s]                     # empty: another script uses the helpers
for step in STEPS:
    try:
        if not (may_write(HOME + "/x") or (TRIAL != HOME and step in TRIAL_STEPS)):
            fail("REFUSED step %s: it writes into the real folder; WS_TRIAL is %s and there is no window for vel-workshop" % (step, TRIAL != HOME))
            continue
        log("STEP " + step)
        globals()[step]()
    except Exception:  # noqa: BLE001
        FAILS.append(step)
        for line in traceback.format_exc().splitlines():
            log("ERR " + line)
if STEPS:
    save_the_rest()
    log("RESULT " + ("OK" if not FAILS else "FAIL " + str(FAILS)))
