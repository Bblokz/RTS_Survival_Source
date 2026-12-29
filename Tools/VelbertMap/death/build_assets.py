"""Builds every asset of the fire baskets and their Purple Death on Ger_Velbert. Headless: sh run_assets.sh <this file>

    DTH_STEPS=textures,sounds,materials,meshes,blueprints,testmap     some steps (default all but testmap)
    DTH_AGAIN=name,name | all     makes existing textures, sounds, materials and meshes anew (default: only what is missing)
    DTH_TRIAL=Trial8              writes every folder there instead of live; live needs main's window (live_guard.py)
Sources: V:/RR_Velbert/death (fbx, textures, sounds, maps/*.json). Everything goes to HOME; other folders are only read.
"""
import json
import os
import sys
import time
import traceback

import unreal

sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death"]
import live_guard  # noqa: E402

SRC = "V:/RR_Velbert/death/"
LIVE = "/Game/RTS_Survival/Blueprints/Environment/Velbert/Death"
HOME = LIVE + ("/" + os.environ["DTH_TRIAL"] if os.environ.get("DTH_TRIAL") else "")       # DTH_TRIAL=Trial8 or Tests/Turn: every folder goes there
MESHES, MATS, TEX, SOUNDS, TESTS = (HOME + "/" + d for d in ("Meshes", "Materials", "Textures", "Sounds", "Tests"))
if "DTH_MESHES" in os.environ:
    raise SystemExit("DTH_MESHES moved only the meshes and wrote the rest live; use DTH_TRIAL")
if HOME != LIVE and not live_guard.is_trial(HOME):
    raise SystemExit("DTH_TRIAL must begin with Trial or Tests: " + HOME)
STEPS = os.environ.get("DTH_STEPS", "textures,sounds,materials,meshes,blueprints").split(",")
CONTENT = os.environ.get("DTH_CONTENT", "D:/UE5Projects/RTS_Survival/Content/")       # another project with the same paths, when files here are held
ONLY = [a for a in os.environ.get("DTH_ONLY", "").split(",") if a]
AGAIN = [a for a in os.environ.get("DTH_AGAIN", "").split(",") if a]
PBR = "/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/MechDepot/RadioVan/Materials/M_SD_PBR_BcNormalOrm"
STEAM = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Atmosphere/NS_WAR_ATM_Steam_Full"
ATTENUATION = "/Game/RTS_Survival/Blueprints/Environment/Warsaw/LivingCity/Sounds/Att_WAR_LCT_Event"
AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
LAYOUT = json.load(open("D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/death/site_layout.json"))
HARD = ("Canister", "CanisterTorn", "Basket", "BasketFallen", "Embers", "Sign")
GROWTH = ("Knot", "Briar_A", "Briar_B", "Briar_C")
HULLED = ("Canister", "CanisterTorn", "Basket")
LODS = {"Knot": [(1, 1), (.42, .25), (.14, .09)], "CanisterTorn": [(1, 1), (.45, .12), (.15, .04)], "Canister": [(1, 1), (.5, .10), (.2, .035)],
        "Basket": [(1, 1), (.5, .10), (.25, .035)], "BasketFallen": [(1, 1), (.5, .10), (.25, .035)], "EarthRim": [(1, 1), (.4, .10)],
        "Briar_A": [(1, 1), (.5, .09), (.2, .035)], "Briar_B": [(1, 1), (.5, .09), (.2, .035)], "Briar_C": [(1, 1), (.5, .09), (.2, .035)]}

mel, eal = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
fails = []


COMPARE_FIRE = "/Game/RTS_Survival/Blueprints/Environment/Paris/Terrain/NS_Paris_BarrelFire"          # read only, for the look map


def say(text):
    unreal.log("VELDTH " + str(text))


def check(ok, what):
    if not ok:
        fails.append(str(what))
        unreal.log_warning("VELDTH FAIL " + str(what))
    return bool(ok)


def disk(path):
    return CONTENT + path[6:] + ".uasset"


def save(path):
    live_guard.ask(path, CONTENT)
    before = os.path.getmtime(disk(path)) if os.path.exists(disk(path)) else 0
    ok = eal.save_asset(path, False)
    for _ in range(6):                                                         # another editor may hold the file for a moment
        if ok:
            break
        time.sleep(10)
        ok = eal.save_asset(path, False)
    return check(ok and os.path.exists(disk(path)) and os.path.getmtime(disk(path)) > before, "save " + path)


def wanted(path):
    if ONLY and path.rsplit("/", 1)[1] not in ONLY:
        return False
    return not eal.does_asset_exist(path) or path.rsplit("/", 1)[1] in AGAIN or "all" in AGAIN


def bring(filename, folder, name, options=None):
    live_guard.ask(folder + "/" + name, CONTENT)
    task = unreal.AssetImportTask()
    for k, v in dict(filename=filename, destination_path=folder, destination_name=name, automated=True, replace_existing=True, save=False).items():
        task.set_editor_property(k, v)
    if options:
        task.set_editor_property("options", options)
    tools.import_asset_tasks([task])
    asset = unreal.load_asset(folder + "/" + name)
    check(asset, "import " + name)
    return asset


# ---------------------------------------------------------------------------------------------- textures and sounds
def textures():
    C, G = unreal.TextureCompressionSettings, unreal.TextureGroup
    kinds = {"BC": (True, C.TC_DEFAULT, G.TEXTUREGROUP_WORLD), "N": (False, C.TC_NORMALMAP, G.TEXTUREGROUP_WORLD_NORMAL_MAP),
             "ORM": (False, C.TC_MASKS, G.TEXTUREGROUP_WORLD), "E": (False, C.TC_MASKS, G.TEXTUREGROUP_WORLD)}
    for name in [a + "_" + k for a in ("Hard", "Knot", "Bark", "Earth") for k in ("BC", "N", "ORM")] + ["Hard_E"]:
        asset = "T_VEL_DTH_" + name
        if not wanted(TEX + "/" + asset):
            continue
        t = bring(SRC + "textures/%s.png" % asset, TEX, asset)
        if t:
            srgb, compression, group = kinds[name.rsplit("_", 1)[1]]
            t.set_editor_property("srgb", srgb)
            t.set_editor_property("compression_settings", compression)
            t.set_editor_property("lod_group", group)
            save(TEX + "/" + asset)
            say("texture " + asset)


def sounds():
    att = SOUNDS + "/Att_VEL_DTH"
    if not eal.does_asset_exist(att):
        check(eal.duplicate_asset(ATTENUATION, att), "attenuation")
        a = unreal.load_asset(att)
        s = a.get_editor_property("attenuation")
        s.set_editor_property("attenuation_shape_extents", unreal.Vector(2200, 0, 0))
        s.set_editor_property("falloff_distance", 5200)
        a.set_editor_property("attenuation", s)
        save(att)
    for name, volume in (("Magnesium", .55), ("Ignite", .8), ("Warning", 1.0)):
        path = SOUNDS + "/S_VEL_DTH_" + name
        if not wanted(path):
            continue
        w = bring(SRC + "sounds/S_VEL_DTH_%s.wav" % name, SOUNDS, "S_VEL_DTH_" + name)
        if w:
            w.set_editor_property("looping", name == "Magnesium")
            w.set_editor_property("volume", volume)
            w.set_editor_property("attenuation_settings", unreal.load_asset(att))
            w.set_editor_property("sound_class_object", unreal.load_asset(AMBIENCE))
            save(path)
            say("sound %s %.1f s" % (name, w.get_editor_property("duration")))


# ---------------------------------------------------------------------------------------------- materials
class Graph:
    """Small helper around one material: nodes, links and custom code by name."""

    def __init__(self, material):
        self.m = material

    def node(self, cls, x, y, **props):
        e = mel.create_material_expression(self.m, getattr(unreal, "MaterialExpression" + cls), x, y)
        for k, v in props.items():
            e.set_editor_property(k, v)
        return e

    def link(self, a, out, b, pin):
        check(mel.connect_material_expressions(a, out, b, pin), "link %s.%s to %s.%s" % (a.get_name(), out, b.get_name(), pin))

    def scalar(self, name, value, group, y, x=-1700):
        return self.node("ScalarParameter", x, y, parameter_name=name, default_value=value, group=group)

    def vector(self, name, value, group, y, x=-1700):
        return self.node("VectorParameter", x, y, parameter_name=name, default_value=unreal.LinearColor(*value), group=group)

    def texture(self, name, asset, kind, group, x, y):
        return self.node("TextureSampleParameter2D", x, y, parameter_name=name, group=group, texture=unreal.load_asset(TEX + "/T_VEL_DTH_" + asset),
                         sampler_type=getattr(unreal.MaterialSamplerType, "SAMPLERTYPE_" + kind))

    def custom(self, code, kind, x, y, title, **sources):
        e = self.node("Custom", x, y, code=code, output_type=getattr(unreal.CustomMaterialOutputType, "CMOT_FLOAT%d" % kind), description=title)
        pins = []
        for name in sources:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        e.set_editor_property("inputs", pins)
        for name, source in sources.items():
            a, out = source if isinstance(source, tuple) else (source, "")
            self.link(a, out, e, name)
        return e

    def to_pixel(self, source, x, y):
        e = self.node("VertexInterpolator", x, y)
        self.link(source, "", e, "")
        return e

    def mask(self, source, channels, x, y):
        e = self.node("ComponentMask", x, y, **{c: c in channels for c in "rgba"})
        self.link(source, "", e, "")
        return e

    def out(self, source, pin, prop):
        check(mel.connect_material_property(source, pin, getattr(unreal.MaterialProperty, prop)), "output " + prop)


def fresh(name):
    path = MATS + "/" + name
    material = unreal.load_asset(path) if eal.does_asset_exist(path) else tools.create_asset(name, MATS, unreal.Material, unreal.MaterialFactoryNew())
    for _ in range(40):
        if mel.get_num_material_expressions(material) == 0:
            break
        mel.delete_all_material_expressions(material)
    return material


LIFE = """
// x = grown (0..1), y = withered (0..1). Times are world seconds, written once per instance by AWarsawGrainBloom.
return float2(saturate((T - Birth) / max(GrowSeconds, 0.01)), saturate((T - Death) / max(WitherSeconds, 0.01)));
"""
SHAPE = """
// A cane shoots up out of its root with a small overshoot, uncoils a little, and sinks when it dries. Local axes, cm.
float g = smoothstep(0.0, 1.0, Life.x);
float w = smoothstep(0.0, 1.0, Life.y);
float up = g * (1.0 + 0.12 * sin(g * 3.1416)) * lerp(1.0, WitherHeight, w);
float wide = saturate(g * 1.6) * lerp(1.0, WitherWidth, w);
float a = (1.0 - g) * Uncoil * P.z * 0.004;
float2 xy = float2(P.x * cos(a) - P.y * sin(a), P.x * sin(a) + P.y * cos(a));
return float3(xy * wide, P.z * up) - P;
"""
BEAT = """
// A slow swell that climbs from root to tip; neighbours are out of step.
float x = frac(T * Rate + dot(Where.xy, float2(0.00071, 0.00053)) - Height * 0.25);
float beat = smoothstep(0.0, 0.3, x) * (1.0 - smoothstep(0.3, 0.95, x));
return beat * Life.x * (1.0 - Life.y);
"""
SURFACE = """
// Dries from the raised fibres inwards: grey, dull straw-brown. rgb = colour, a = roughness.
float w = saturate(Life.y * 1.7 - (1.0 - Orm.r) * 0.7);
float light = dot(Base, float3(0.3, 0.55, 0.15));
float3 dead = (light * 1.5 + 0.012) * DryColor;
return float4(lerp(Base, dead, w) * lerp(0.35, 1.0, Shade), lerp(saturate(Orm.g * Wet), 0.93, w));
"""


def growth_master():
    path = MATS + "/M_VEL_DTH_Growth"
    if not wanted(path):
        return
    material = fresh("M_VEL_DTH_Growth")
    material.set_editor_property("used_with_instanced_static_meshes", True)
    g, look, move = Graph(material), "1 Look", "2 Movement"
    base = g.texture("BaseColorMap", "Knot_BC", "COLOR", look, -1300, -1100)
    normal = g.texture("NormalMap", "Knot_N", "NORMAL", look, -1300, -850)
    orm = g.texture("OrmMap", "Knot_ORM", "MASKS", look, -1300, -600)
    time, colour = g.node("Time", -1700, 900), g.node("VertexColor", -1700, 1700)
    data = [g.node("PerInstanceCustomData", -1700, 1000 + n * 90, data_index=n, const_default_value=v) for n, v in enumerate((-1000.0, 1.0, 1.0e7, 1.0))]
    life = g.custom(LIFE, 2, -1300, 1000, "grown, withered", T=time, Birth=data[0], GrowSeconds=data[1], Death=data[2], WitherSeconds=data[3])
    local = g.node("LocalPosition", -1700, 1450, local_origin=unreal.LocalPositionOrigin.INSTANCE, included_offsets=unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
    shape = g.custom(SHAPE, 3, -1000, 1300, "shoots up and slumps", P=local, Life=life, WitherHeight=g.scalar("WitherHeight", .55, move, 1540),
                     WitherWidth=g.scalar("WitherWidth", .92, move, 1620), Uncoil=g.scalar("Uncoil", 1.0, move, 1580))
    turn = g.node("Transform", -750, 1300, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE,
                  transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    g.link(shape, "", turn, "")
    where = g.node("WorldPosition", -1700, 1850, world_position_shader_offset=unreal.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    beat = g.custom(BEAT, 1, -1000, 1700, "beat", T=time, Rate=g.scalar("SwellRate", .4, move, 1940), Where=where, Height=(colour, "A"), Life=life)
    swell = g.custom("return N * Beat * Amount * Weight;", 3, -750, 1700, "swell", N=g.node("VertexNormalWS", -1000, 1900), Beat=beat,
                     Amount=g.scalar("SwellAmount", 3.0, move, 2020), Weight=(colour, "R"))
    offset = g.node("Add", -500, 1450)
    g.link(turn, "", offset, "A")
    g.link(swell, "", offset, "B")
    check(unreal.NomadicDeployEditorLibrary.connect_world_position_offset(offset, ""), "world position offset")
    life_px = g.to_pixel(life, -1000, 1050)
    surface = g.custom(SURFACE, 4, -800, -900, "wet to dry", Base=(base, "RGB"), Orm=(orm, "RGB"), Life=life_px, Shade=(colour, "B"),
                       DryColor=g.vector("DryColor", (.95, .82, .66, 1), look, -300), Wet=g.scalar("RoughnessScale", 1.0, look, -200))
    g.out(g.mask(surface, "rgb", -500, -900), "", "MP_BASE_COLOR")
    g.out(g.mask(surface, "a", -500, -800), "", "MP_ROUGHNESS")
    g.out(orm, "B", "MP_METALLIC")
    g.out(orm, "R", "MP_AMBIENT_OCCLUSION")
    g.out(g.scalar("Specular", .75, look, 140), "", "MP_SPECULAR")       # wet: it is read by its highlights, it has no light of its own
    g.out(normal, "RGB", "MP_NORMAL")
    mel.recompile_material(material)
    save(path)
    say("growth master, nodes %d" % mel.get_num_material_expressions(material))


FIRE = """
// Burning magnesium: a white core that flutters fast, cold at the edge of the cracks.
float slow = 0.78 + 0.22 * sin(T * 7.3 + W.x * 0.05) * sin(T * 4.1 + W.y * 0.06);
float fast = 0.85 + 0.15 * sin(T * 41.0 + W.x * 0.21 + W.z * 0.17);
float heat = saturate(E * 1.15 + 0.12);
return lerp(Edge, Core, heat * heat) * heat * Strength * slow * fast;
"""


def embers():
    path = MATS + "/M_VEL_DTH_Magnesium"
    if not wanted(path):
        return
    material = fresh("M_VEL_DTH_Magnesium")
    g, look = Graph(material), "Look"
    base, normal, orm, fire = (g.texture(n, "Hard_" + a, k, look, -1100, y) for n, a, k, y in (
        ("BaseColorMap", "BC", "COLOR", -900), ("NormalMap", "N", "NORMAL", -650), ("OrmMap", "ORM", "MASKS", -400), ("FireMap", "E", "MASKS", -150)))
    g.out(base, "RGB", "MP_BASE_COLOR")
    g.out(normal, "RGB", "MP_NORMAL")
    g.out(orm, "R", "MP_AMBIENT_OCCLUSION")
    g.out(orm, "G", "MP_ROUGHNESS")
    g.out(orm, "B", "MP_METALLIC")
    glow = g.custom(FIRE, 3, -500, 100, "burning magnesium", T=g.node("Time", -1100, 150), W=g.node("WorldPosition", -1100, 230), E=(fire, "R"),
                    Core=g.vector("CoreColor", (.86, .97, 1.0, 1), look, 320, -1100), Edge=g.vector("EdgeColor", (.42, .80, .90, 1), look, 520, -1100),
                    Strength=g.scalar("Strength", 26.0, look, 720, -1100))
    g.out(glow, "", "MP_EMISSIVE_COLOR")
    mel.recompile_material(material)
    save(path)
    say("magnesium material")


def instance(name, parent, maps, scalars=()):
    path = MATS + "/MI_VEL_DTH_" + name
    if not wanted(path):
        return
    if not eal.does_asset_exist(path):
        tools.create_asset("MI_VEL_DTH_" + name, MATS, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    m = unreal.load_asset(path)
    mel.set_material_instance_parent(m, unreal.load_asset(parent))
    for k, v in maps.items():
        mel.set_material_instance_texture_parameter_value(m, k, unreal.load_asset(TEX + "/T_VEL_DTH_" + v))
        found = mel.get_material_instance_texture_parameter_value(m, k)
        check(found and found.get_name() == "T_VEL_DTH_" + v, "%s keeps map %s" % (name, k))
    for k, v in dict(scalars).items():
        mel.set_material_instance_scalar_parameter_value(m, k, v)
        check(abs(mel.get_material_instance_scalar_parameter_value(m, k) - v) < 1e-4, "%s keeps %s" % (name, k))
    mel.update_material_instance(m)
    for k, v in maps.items():                                                  # again, after all were set
        found = mel.get_material_instance_texture_parameter_value(m, k)
        check(found and found.get_name() == "T_VEL_DTH_" + v, "%s: %s holds %s" % (name, k, found.get_name() if found else None))
    save(path)
    say("instance " + name)


def instances():
    pbr = unreal.load_asset(PBR)
    names = [str(n) for n in mel.get_texture_parameter_names(pbr)]
    say("PBR master: textures %s scalars %s vectors %s" % (names, [str(n) for n in mel.get_scalar_parameter_names(pbr)], [str(n) for n in mel.get_vector_parameter_names(pbr)]))
    slots = {"BC": "BaseColor", "N": "Normal", "ORM": "ORM"}                    # by full name: "orm" is also in "Normal"
    check(sorted(names) == sorted(slots.values()), "maps of the PBR master: %s" % names)
    for name in ("Hard", "Earth"):
        instance(name, PBR, {slots[k]: "%s_%s" % (name, k) for k in slots})
    growth = MATS + "/M_VEL_DTH_Growth"
    skin = lambda t: {"BaseColorMap": t + "_BC", "NormalMap": t + "_N", "OrmMap": t + "_ORM"}
    instance("Knot", growth, skin("Knot"), dict(SwellAmount=8.0, SwellRate=.32, WitherHeight=.55, WitherWidth=.95, Uncoil=0.0))
    instance("Briar", growth, skin("Bark"), dict(SwellAmount=1.5, SwellRate=.45, WitherHeight=.5, WitherWidth=1.12, Uncoil=1.6))


# ---------------------------------------------------------------------------------------------- meshes
def options():
    o = unreal.FbxImportUI()
    for k, v in dict(automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH, import_mesh=True,
                     import_as_skeletal=False, import_materials=False, import_textures=False).items():
        o.set_editor_property(k, v)
    for k, v in dict(combine_meshes=True, auto_generate_collision=False, generate_lightmap_u_vs=False, import_uniform_scale=100.0,
                     normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                     vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
        o.static_mesh_import_data.set_editor_property(k, v)
    return o


def meshes():
    subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    record = {}
    for f in ("hard", "growth_knot", "growth_briars", "growth_rim"):
        record.update(json.load(open(SRC + "maps/%s.json" % f)))
    for name in HARD + GROWTH + ("EarthRim",):
        asset = "SM_VEL_DTH_" + name
        path = MESHES + "/" + asset
        if not wanted(path):
            continue
        if eal.does_asset_exist(path):
            subsystem.remove_lods(unreal.load_asset(path))                  # importing over an asset with LODs leaves empty LODs
        unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
        try:
            mesh = bring(SRC + "fbx/%s.fbx" % asset, MESHES, asset, options())
        finally:
            unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
        if not mesh:
            continue
        steps = LODS.get(name)
        if steps:
            reduce = unreal.EditorScriptingMeshReductionOptions()
            reduce.set_editor_property("auto_compute_lod_screen_size", False)
            reduce.set_editor_property("reduction_settings", [unreal.EditorScriptingMeshReductionSettings(percent_triangles=p, screen_size=s) for p, s in steps])
            subsystem.set_lods(mesh, reduce)
        skin = "M_VEL_DTH_Magnesium" if name == "Embers" else "MI_VEL_DTH_" + ("Knot" if name == "Knot" else "Briar" if "Briar" in name else "Earth" if name == "EarthRim" else "Hard")
        for slot in range(len(mesh.static_materials)):
            mesh.set_material(slot, unreal.load_asset(MATS + "/" + skin))
        check(len(mesh.static_materials) == 1 and mesh.get_material(0).get_name() == skin, name + " material")
        if name in GROWTH:
            for side in ("positive_bounds_extension", "negative_bounds_extension"):
                mesh.set_editor_property(side, unreal.Vector(30, 30, 30))
            check(subsystem.has_vertex_colors(mesh), name + " vertex colours")
        subsystem.set_nanite_settings(mesh, unreal.MeshNaniteSettings(enabled=False), apply_changes=True)
        if name not in HULLED:                                               # a new import keeps the old hulls
            subsystem.remove_collisions(mesh)
            mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_SIMPLE_AS_COMPLEX)
        hulls = subsystem.get_simple_collision_count(mesh) + subsystem.get_convex_collision_count(mesh)
        check((hulls > 0) == (name in HULLED), "%s has %d hulls" % (name, hulls))
        box, lo, hi = mesh.get_bounding_box(), record[asset]["min_cm"], record[asset]["max_cm"]      # the import mirrors Y
        off = max(abs(a - b) for a, b in zip((box.min.x, box.min.y, box.min.z, box.max.x, box.max.y, box.max.z), (lo[0], -hi[1], lo[2], hi[0], -lo[1], hi[2])))
        check(off < (34 if name in GROWTH else 4), "%s: %s..%s, Blender %s..%s" % (name, box.min, box.max, lo, hi))
        save(path)
        say("mesh %s tris %s hulls %d off %.1f cm" % (name, [mesh.get_num_triangles(n) for n in range(subsystem.get_lod_count(mesh))], hulls, off))


# ---------------------------------------------------------------------------------------------- Blueprints and data
SDS, SDL = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem), unreal.SubobjectDataBlueprintFunctionLibrary


def make_bp(name, parent):
    path = HOME + "/" + name
    live_guard.ask(path, CONTENT)
    if eal.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", parent)
    bp = tools.create_asset(name, HOME, unreal.Blueprint, factory)
    check(bp, "blueprint " + name)
    return bp


def native(bp, name):
    """A native part is known by its variable (M_Canister) or by its own name (Canister, with a suffix in a template)."""
    for handle in SDS.k2_gather_subobject_data_for_blueprint(bp):
        data = SDL.get_data(handle)
        found = SDL.get_object_for_blueprint(data, bp)
        if name in (str(SDL.get_variable_name(data)), "M_" + (found.get_name().split("_")[0] if found else "")):
            return found
    check(False, "component %s of %s" % (name, bp.get_name()))


def put(c, at, height=0.0, turned=True):
    c.set_editor_property("relative_location", unreal.Vector(at[0], at[1], at[2] + height))
    c.set_editor_property("relative_rotation", unreal.Rotator(roll=0, pitch=0, yaw=at[3] if turned else 0))


def solid(c, blocks):
    c.set_editor_property("can_ever_affect_navigation", blocks)
    c.set_collision_profile_name("BlockAll" if blocks else "NoCollision")


def added(bp, name, mesh, at, blocks=False):
    handles = SDS.k2_gather_subobject_data_for_blueprint(bp)
    known = [h for h in handles if str(SDL.get_variable_name(SDL.get_data(h))) == name]
    if known:
        handle = known[0]
    else:
        handle, why = SDS.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=handles[0], new_class=unreal.StaticMeshComponent, blueprint_context=bp))
        if not check(SDL.is_handle_valid(handle), "add %s: %s" % (name, why)):
            return
        SDS.rename_subobject(handle, unreal.Text(name))
    c = SDL.get_object_for_blueprint(SDL.get_data(handle), bp)
    c.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)      # the root is movable; a static part would stay at the map origin
    c.set_editor_property("static_mesh", unreal.load_asset(MESHES + "/SM_VEL_DTH_" + mesh))
    put(c, at)
    solid(c, blocks)


def finish(bp, **defaults):
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    cdo = unreal.get_default_object(bp.generated_class())
    for k, v in defaults.items():
        cdo.set_editor_property(k, v)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    path = bp.get_path_name().split(".")[0]
    save(path)
    say("blueprint " + path.rsplit("/", 1)[1])
    return unreal.load_object(None, path + "." + path.rsplit("/", 1)[1] + "_C")


def tuning():
    path = HOME + "/DA_VEL_PurpleDeath"
    if not eal.does_asset_exist(path):
        factory = unreal.DataAssetFactory()
        factory.set_editor_property("data_asset_class", unreal.VelbertDeathTuning)
        tools.create_asset("DA_VEL_PurpleDeath", HOME, unreal.VelbertDeathTuning, factory)
    return unreal.load_asset(path)


def blueprints():
    mesh = lambda n: unreal.load_asset(MESHES + "/SM_VEL_DTH_" + n)
    data = tuning()
    bloom = make_bp("BP_VEL_DTH_Bloom", unreal.WarsawGrainBloom)
    native(bloom, "M_Mound").set_editor_property("static_mesh", mesh("Knot"))
    bloom_class = finish(bloom, ear_meshes=[mesh("Briar_" + l) for l in "ABC"], num_ears_at_twelve_metres=62, max_ears=150, mound_radius_cm=310.0)
    data.set_editor_property("bloom_class", bloom_class)
    save(HOME + "/DA_VEL_PurpleDeath")

    site = make_bp("BP_VEL_DemeterSite", unreal.VelbertDemeterSite)
    canister, basket, fire = native(site, "M_Canister"), native(site, "M_Basket"), LAYOUT["basket"]
    canister.set_editor_property("static_mesh", mesh("Canister"))
    put(canister, LAYOUT["canister"])
    solid(canister, True)
    basket.set_editor_property("static_mesh", mesh("Basket"))
    put(basket, fire)
    solid(basket, True)
    embers_part = native(site, "M_Embers")
    embers_part.set_editor_property("static_mesh", mesh("Embers"))
    put(embers_part, fire)
    flame = native(site, "M_Flame")
    flame.set_asset(unreal.load_asset(STEAM))
    put(flame, fire, 320, False)
    light = native(site, "M_FlameLight")
    put(light, fire, 430, False)
    for k, v in dict(light_color=unreal.Color(r=214, g=240, b=255, a=255), intensity_units=unreal.LightUnits.CANDELAS, intensity=190.0, attenuation_radius=1200.0,
                     source_radius=45.0, volumetric_scattering_intensity=.6).items():
        light.set_editor_property(k, v)
    sound = native(site, "M_FireSound")
    sound.set_editor_property("sound", unreal.load_asset(SOUNDS + "/S_VEL_DTH_Magnesium"))
    sound.set_editor_property("attenuation_settings", unreal.load_asset(SOUNDS + "/Att_VEL_DTH"))
    put(sound, fire, 320, False)
    added(site, "EarthRim", "EarthRim", LAYOUT["rim"])
    added(site, "Sign", "Sign", LAYOUT["sign"])
    finish(site, tuning=data, whole_canister=mesh("Canister"), torn_canister=mesh("CanisterTorn"), standing_basket=mesh("Basket"), fallen_basket=mesh("BasketFallen"),
           ignite_sound=unreal.load_asset(SOUNDS + "/S_VEL_DTH_Ignite"), hiss_sound=unreal.load_asset(SOUNDS + "/S_VEL_DTH_Warning"))

    dead = make_bp("BP_VEL_DTH_DeadCanister", unreal.Actor)              # the hint in the bomb graveyard: long empty, does nothing
    added(dead, "Canister", "CanisterTorn", LAYOUT["canister"], True)
    added(dead, "EarthRim", "EarthRim", LAYOUT["rim"])
    finish(dead)


def testmap():
    """A copy of the growth's test map (read only) with two sites on its empty north-west quarter."""
    unreal.EditorLoadingAndSavingUtils.load_map("/Game/RTS_Survival/Environment/PurpleDeathGrowth/Tests/PD_TestMap")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    kind = unreal.load_object(None, HOME + "/BP_VEL_DemeterSite.BP_VEL_DemeterSite_C")
    for number, (x, y) in enumerate(((-12000, 12000), (-3000, 12000)), 1):
        a = actors.spawn_actor_from_class(kind, unreal.Vector(x, y, 0), unreal.Rotator(0, 0, 0))
        a.set_actor_label("VEL_DEATH_Site_%d" % number)
        a.set_editor_property("site_number", number)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "RebuildNavigation")          # blocking; the project does not build navigation while playing
    a, b = unreal.Vector(-11500, 12700, 0), unreal.Vector(-11500, 16600, 0)
    path = unreal.NavigationSystemV1.find_path_to_location_synchronously(world, a, b)
    check(path is not None and path.is_valid() and not path.is_partial(), "test map has a way from the canister to the south")
    ok = unreal.EditorLoadingAndSavingUtils.save_map(world, TESTS + "/VEL_DTH_TestMap")
    check(ok, "save test map")
    say("test map")


def lookmap():
    """The test map under the night of this map (terrain's light rig and ground), an amber lamp and a red fire beside site 1 to compare the basket with."""
    import sys
    sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/VelbertMap/terrain")
    import vel_light
    unreal.EditorLoadingAndSavingUtils.load_map(TESTS + "/VEL_DTH_TestMap")
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
    vel_light.apply()
    check(not vel_light.faults(), "light rig: %s" % vel_light.faults())
    ground = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Velbert/Terrain/MI_VEL_Skirt")
    check(ground is not None, "ground of terrain")
    for a in actors.get_all_level_actors():
        if a.get_actor_label().startswith("Floor"):
            a.static_mesh_component.set_material(0, ground)
    for label, x, y, colour in (("Amber", -10800, 9400, (1.0, .56, .20)), ("Furnace", -10800, 14600, (1.0, .36, .10))):
        light = actors.spawn_actor_from_class(unreal.PointLight, unreal.Vector(x, y, 260), unreal.Rotator(0, 0, 0))
        light.set_actor_label("Compare_" + label)
        c = light.point_light_component
        c.set_editor_property("intensity_units", unreal.LightUnits.CANDELAS)
        c.set_intensity(120.0); c.set_light_color(unreal.LinearColor(*colour, 1.0)); c.set_attenuation_radius(1200.0); c.set_cast_shadows(False)
    flame = unreal.load_asset(COMPARE_FIRE)
    if flame:
        fire = actors.spawn_actor_from_class(unreal.NiagaraActor, unreal.Vector(-10800, 14600, 0), unreal.Rotator(0, 0, 0))   # not ..._from_object: no placement in a commandlet
        fire.niagara_component.set_asset(flame)
        fire.set_actor_label("Compare_Fire")
    dead = actors.spawn_actor_from_class(unreal.load_object(None, HOME + "/BP_VEL_DTH_DeadCanister.BP_VEL_DTH_DeadCanister_C"), unreal.Vector(-3000, 16500, 0), unreal.Rotator(0, 0, 0))
    dead.set_actor_label("VEL_DEATH_DeadCanister")
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    check(unreal.EditorLoadingAndSavingUtils.save_map(world, TESTS + "/VEL_DTH_LookMap"), "save look map")
    say("look map")


for step, work in (("textures", textures), ("sounds", sounds), ("materials", growth_master), ("materials", embers), ("materials", instances),
                   ("meshes", meshes), ("blueprints", blueprints), ("testmap", testmap), ("lookmap", lookmap)):
    if step in STEPS:
        try:
            work()
        except Exception:
            check(False, "%s: %s" % (work.__name__, traceback.format_exc()))
say("DONE fails=%d %s" % (len(fails), fails))
