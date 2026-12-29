"""Builds every asset of the Warsaw living city, headless and rerunnable (Docs/Environment/WarsawLivingCity.md). Writes only below HOME.

    sh run_headless.sh D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity/build.py build "steps=textures,materials,meshes,sounds"
    DEV=1 sh run_headless.sh .../build.py blueprints "steps=blueprints,birds,crops"      (atmosphere: atmo_build.py, before the Blueprints)
Before it: textures.py, sims.py, sounds.py, and generate_living_city.py in Blender."""
import traceback
import sys
sys.path.insert(0, "D:/UE5Projects/RTS_Survival/Source/Tools/WarsawMap/livingcity")
from lct_common import *      # noqa: F401,F403
import lct_common as C

BIRDS = "/Game/RTS_Survival/Blueprints/Environment/Animated/Birds/DesertFlocks/"
NAV = "/Game/RTS_Survival/Blueprints/Nav/SpecificNavTypeBlockers/"
COLLAPSE = "/Game/RTS_Survival/Sounds/Settings/Collapse/"
DUST = "/Game/RTS_Survival/Blueprints/Environment/DestructableEnvActor/Effects/NS_DestructionSmoke_Dusty"      # the dust of the falling houses; the plain NS_DestructionSmoke is nearly white and shone out of it
WHEAT = "/Game/RTS_Survival/Blueprints/Environment/CrushableInstancedActor/FarmCrops/BP_CropField_Wheat"
STEPS = next((a[6:].split(",") for a in sys.argv if a.startswith("steps=")), ["textures", "materials", "meshes", "sounds", "blueprints", "birds", "air", "crops"])
PRE = "SM_WAR_LCT_"
INFO = json.load(open(MODELS + "build_info.json"))

# full volume to, then falling to silence over (cm from the ground ear)
ATT = {"Small": (800.0, 1500.0), "Normal": (1200.0, 2300.0), "Wide": (2000.0, 3000.0)}
VOICES = 6                          # of the whole set at once; the farthest stops first
VAT_KINDS = ("WashingLine", "WashingYard", "TrolleyArc", "TheatreCurtain", "LeafWhirl")


def crush(kind, health, sound, sink, tip=0.35, seconds=2.4): return dict(kind=kind, health=health, sound=sound, sink=sink, tip=tip, seconds=seconds)


def states(meshes=None, sounds=None, rates=(0, 0, 0), still=(0, 0, 0), char=(0, 0, 0), steam=(None, None, None), starts=(None, None, None), smoke=False):
    """What SetWarsawState shows for 0 hungry, 1 joined, 2 fallen. None in meshes or sounds = nothing. starts: sound once when the state begins."""
    return dict(meshes=meshes, sounds=sounds, rates=rates, still=still, char=char, steam=steam, starts=starts, smoke=smoke)


# A kind without a first sound but with states still needs its range and voices.
# kind: sound, range, volume, sound height, shadow, seen to (cm), voices of the kind, crush, states, steam place
KINDS = {
    "SoupKitchen": ("KitchenFull", "Normal", 0.80, 130, True, 20000, 1, crush("ANY_TANK", 320, "CrushWood", 260), None, None),
    "FoodBell": (None, "Wide", 0.80, 200, True, 18000, 2, crush("ANY_TANK", 120, "CrushMetal", 270, 0.8, 1.8), states(("FoodBell",) * 3, (None, "FoodBell", None), still=(1, 0, 1), char=(0, 0, 1)), None),
    "Flywheel": ("Flywheel", "Wide", 0.85, 150, True, 22000, 1, crush("HEAVY_TANK", 700, "CrushMetal", 300, 0.15, 3.0), states(("Flywheel",) * 3, ("Flywheel", "FlywheelFast", None), rates=(0, 1, 0), still=(0, 0, 1), char=(0, 0, 1), steam=("Steam_Thin", "Steam_Full", None), starts=(None, "TurbineUp", None)), (-300, 0, 280)),
    "SteamValve": ("SteamValve", "Normal", 0.60, 120, True, 16000, 2, crush("ANY_TANK", 260, "CrushMetal", 230), states(("SteamValve",) * 3, ("SteamValve", "SteamValveLow", None), still=(0, 0, 1), char=(0, 0, 1), steam=("Steam_Leak", "Steam_Thin", None)), (22, 0, 118)),
    "GrainHoist": ("GrainHoist", "Normal", 0.70, -60, True, 18000, 1, None, None, None),
    "Chimney": (None, "Wide", 0.0, 0, False, 0, 1, None, states(steam=(None, "Chimney_Grey", "Chimney_Black")), (0, 0, 0)),
    "ChimneyBrewery": (None, "Wide", 0.0, 0, False, 0, 1, None, states(steam=(None, "Chimney_Grey", "Chimney_Black"), starts=(None, "SteamWhistle", None)), (0, 0, 0)),
    "WashingLine": ("WashingLine", "Normal", 0.55, -60, True, 18000, 2, None, states(("WashingLine", "WashingLine", None), ("WashingLine", "WashingLine", None)), None),
    "WashingYard": ("WashingLine", "Normal", 0.55, 170, True, 18000, 2, crush("ANY_TANK", 90, "CrushWood", 270, 0.9, 1.6), states(("WashingYard",) * 3, ("WashingLine", "WashingLine", None), still=(0, 0, 0.7), char=(0, 0, 1)), None),
    "ArmbandLine": ("Armbands", "Small", 0.55, -60, True, 18000, 1, None, states(("ArmbandLine", "ArmbandLine", "ArmbandTorn"), ("Armbands", "Armbands", None), char=(0, 0, 0.7)), None),
    "SignBoot": ("GuildSign", "Small", 0.55, -20, True, 13000, 2, None, None, None),
    "SignKey": ("GuildSign", "Small", 0.55, -20, True, 13000, 2, None, None, None),
    "StreetClock": ("StreetClock", "Small", 0.70, 380, True, 18000, 1, crush("ANY_TANK", 220, "CrushMetal", 470, 0.8, 2.2), None, None),
    "TrolleyArc": ("TrolleyArc", "Wide", 0.75, 180, True, 24000, 1, crush("HEAVY_TANK", 900, "CrushMetal", 330, 0.1, 3.4), None, None),
    "TheatreCurtain": ("TheatreCurtain", "Wide", 0.75, 330, True, 24000, 1, crush("ANY_TANK", 240, "CrushMetal", 760, 0.7, 2.6), None, None),
    "LeafWhirl": ("LeafWhirl", "Small", 0.55, 40, False, 14000, 1, None, None, None),
    "Scarecrow": ("Scarecrow", "Small", 0.55, 150, True, 15000, 1, crush("ANY_TANK", 40, "CrushWood", 240, 1.1, 1.4), None, None),
    "WindPiano": ("WindPiano", "Normal", 0.65, 80, True, 18000, 1, crush("ANY_TANK", 180, "CrushPiano", 170), None, None),
    "StackWind": ("StackWind", "Wide", 0.75, 0, False, 0, 1, None, None, None),
    "Coo": ("Pigeons", "Normal", 0.65, 0, False, 0, 1, None, None, None),
    "GullCall": ("Gulls", "Wide", 0.55, 0, False, 0, 1, None, None, None),
}


# ==== textures ========================================================================================================
def build_textures():
    t = import_file(SAVED + "textures/T_WAR_LCT_Atlas.png", MATERIALS, "T_WAR_LCT_Atlas"); setp(t, srgb=True, lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD); save(MATERIALS + "/T_WAR_LCT_Atlas")
    for kind in VAT_KINDS + ("Swift", "Gull"):
        for part, ext, comp, group in (("Offset", "exr", "TC_HDR", "TEXTUREGROUP_16_BIT_DATA"), ("Normal", "png", "TC_VECTOR_DISPLACEMENTMAP", "TEXTUREGROUP_8_BIT_DATA")):
            name = "T_WAR_LCT_%s_%s" % (kind, part); t = import_file(SAVED + "vat/%s_%s.%s" % (kind, part, ext), VAT, name)
            setp(t, srgb=False, compression_settings=getattr(unreal.TextureCompressionSettings, comp), mip_gen_settings=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS, never_stream=True, filter=unreal.TextureFilter.TF_NEAREST,
                 lod_group=getattr(unreal.TextureGroup, group), power_of_two_mode=unreal.TexturePowerOfTwoSetting.NONE)
            save(VAT + "/" + name); size, want = [t.blueprint_get_size_x(), t.blueprint_get_size_y()], INFO[PRE + kind]["vat"]
            if size != want: error("vat size", name, size, "wanted", want)


# ==== materials =======================================================================================================
LOAD = """
uint W, H; Tex.GetDimensions(W, H);
int x = (int)floor(UV.x * W);
float f = fmod(T + Phase, 24.0) * 20.0;
int y0 = (int)floor(f) % (int)H; int y1 = (y0 + 1) % (int)H; float q = frac(f);
"""
OFFSET = LOAD + "if (x == 0) return float3(0, 0, 0);\nreturn lerp(Tex.Load(int3(x, y0, 0)).xyz, Tex.Load(int3(x, y1, 0)).xyz, q) * saturate(1.0 - Stillness);"
NORMAL = LOAD + "if (x == 0) return float4(0, 0, 1, 0);\nreturn float4(lerp(Tex.Load(int3(x, y0, 0)).xyz, Tex.Load(int3(x, y1, 0)).xyz, q) * 2.0 - 1.0, 1.0);"


def surface(m):
    """Atlas x tint, darkened by Char; Glow for the arc."""
    P = unreal.MaterialProperty; tex = node(m, "TextureSampleParameter2D", -1200, 0, parameter_name="Atlas", texture=unreal.load_asset(MATERIALS + "/T_WAR_LCT_Atlas"))
    tint = node(m, "VectorParameter", -1200, -250, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1)); char = primitive_data(m, "Char", motion.CHAR_SLOT, -1200, 250)
    colour = custom(m, -800, -100, "float g = dot(C, float3(0.3, 0.6, 0.1)); return lerp(C * K.rgb, g * float3(0.20, 0.185, 0.17), saturate(Burnt) * 0.9);", unreal.CustomMaterialOutputType.CMOT_FLOAT3, [("C", tex, "RGB"), ("K", tint, ""), ("Burnt", char, "")], "Burnt = grey soot")
    MEL.connect_material_property(colour, "", P.MP_BASE_COLOR); MEL.connect_material_property(tex, "A", P.MP_OPACITY_MASK)
    glow = node(m, "ScalarParameter", -1200, -400, parameter_name="Glow", default_value=0.0); e = node(m, "Multiply", -450, -300); link(colour, "", e, "A"); link(glow, "", e, "B"); MEL.connect_material_property(e, "", P.MP_EMISSIVE_COLOR)
    for k, (name, value, prop) in enumerate((("Roughness", 0.85, P.MP_ROUGHNESS), ("Specular", 0.35, P.MP_SPECULAR), ("Metallic", 0.0, P.MP_METALLIC))): MEL.connect_material_property(node(m, "ScalarParameter", -650, 100 + 110 * k, parameter_name=name, default_value=value), "", prop)


def build_materials():
    F3, F4 = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.CustomMaterialOutputType.CMOT_FLOAT4
    m = fresh_material("M_WAR_LCT_Shader"); setp(m, blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True, used_with_instanced_static_meshes=True); surface(m)
    inputs = [(n, node(m, "TextureCoordinate", -1600, 550 + 90 * k, coordinate_index=2 + k), "") for k, n in enumerate("ABCDE")]
    inputs += [("L", node(m, "LocalPosition", -1600, 1000), ""), ("T", node(m, "Time", -1600, 1080), ""), ("Rnd", node(m, "PerInstanceRandom", -1600, 1450), "")]
    inputs += [(n, primitive_data(m, n, slot, -1600, 1160 + 90 * k), "") for k, (n, slot) in enumerate((("Phase", motion.PHASE_SLOT), ("RateMinusOne", motion.RATE_SLOT), ("Stillness", motion.STILL_SLOT)))]
    wire_wpo(m, custom(m, -1100, 800, motion.HLSL, F3, inputs, "Warsaw living city motion (motion.py)")); save(MATERIALS + "/M_WAR_LCT_Shader")
    v = fresh_material("M_WAR_LCT_VAT"); setp(v, blend_mode=unreal.BlendMode.BLEND_MASKED, two_sided=True, tangent_space_normal=False); surface(v)
    raw = unreal.MaterialSamplerType.SAMPLERTYPE_LINEAR_COLOR; off = node(v, "TextureObjectParameter", -2000, 500, parameter_name="VatOffset", texture=unreal.load_asset(VAT + "/T_WAR_LCT_WashingLine_Offset"), sampler_type=raw)
    nrm = node(v, "TextureObjectParameter", -2000, 1100, parameter_name="VatNormal", texture=unreal.load_asset(VAT + "/T_WAR_LCT_WashingLine_Normal"), sampler_type=raw)
    same = [("UV", node(v, "TextureCoordinate", -2000, 700, coordinate_index=2), ""), ("T", node(v, "Time", -2000, 850), ""), ("Phase", primitive_data(v, "Phase", motion.PHASE_SLOT, -2000, 950), "")]
    wpo = custom(v, -1300, 700, OFFSET, F3, [("Tex", off, ""), ("Stillness", primitive_data(v, "Stillness", motion.STILL_SLOT, -2000, 1020), "")] + same, "Offset of this vertex now (cm, local)")
    n4 = custom(v, -1300, 1100, NORMAL, F4, [("Tex", nrm, "")] + same, "Normal of this vertex now; w = 1 for moving vertices")
    xyz, w = node(v, "ComponentMask", -1050, 1050, r=True, g=True, b=True, a=False), node(v, "ComponentMask", -1050, 1200, r=False, g=False, b=False, a=True); link(n4, "", xyz, ""); link(n4, "", w, "")
    world = node(v, "Transform", -900, 1050, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD)
    link(xyz, "", world, ""); mix = node(v, "LinearInterpolate", -700, 1100); link(node(v, "VertexNormalWS", -900, 1250), "", mix, "A"); link(world, "", mix, "B"); link(w, "", mix, "Alpha"); interp = node(v, "VertexInterpolator", -520, 1100); link(mix, "", interp, "")
    flip, norm = node(v, "Multiply", -360, 1100), node(v, "Normalize", -220, 1100); link(interp, "", flip, "A"); link(node(v, "TwoSidedSign", -520, 1250), "", flip, "B"); link(flip, "", norm, ""); MEL.connect_material_property(norm, "", unreal.MaterialProperty.MP_NORMAL)
    wire_wpo(v, wpo); save(MATERIALS + "/M_WAR_LCT_VAT")
    instance("MI_WAR_LCT_Shader_Solid", m, {"Roughness": 0.80}, opaque=True, two_sided=False); instance("MI_WAR_LCT_Shader_Cloth", m, {"Roughness": 0.95, "Specular": 0.15}); instance("MI_WAR_LCT_Crop_Cloth", m, {"Roughness": 0.92, "Specular": 0.08})
    for kind in VAT_KINDS:
        tx = {"VatOffset": unreal.load_asset(VAT + "/T_WAR_LCT_%s_Offset" % kind), "VatNormal": unreal.load_asset(VAT + "/T_WAR_LCT_%s_Normal" % kind)}
        for slot in INFO[PRE + kind]["slots"]:
            slot = slot.rsplit("_", 1)[1]; instance("MI_WAR_LCT_%s_%s" % (kind, slot), v, {"Solid": {"Roughness": 0.82}, "Cloth": {"Roughness": 0.92, "Specular": 0.2}, "Glow": {"Glow": 60.0}}[slot], tx, opaque=slot != "Cloth", two_sided=False if slot == "Solid" else None)
    bird = unreal.load_asset(BIRDS + "Dove/MI_Dove_VAT"); master = bird.get_base_material()
    instance("MI_WAR_LCT_PigeonAir", bird, vectors={"Tint": (0.40, 0.42, 0.47, 1)})
    for kind in ("Swift", "Gull"):
        instance("MI_WAR_LCT_" + kind, master, {"ClipFramesPerSecond": 30.0, "ClipStartRow": 0.0, "ClipNumFrames": float(INFO[PRE + kind]["vat"][1])}, {"VATOffsetTexture": unreal.load_asset(VAT + "/T_WAR_LCT_%s_Offset" % kind), "VATNormalTexture": unreal.load_asset(VAT + "/T_WAR_LCT_%s_Normal" % kind)}, two_sided=True)
    sys.path.insert(0, os.path.dirname(C.__file__) + "/.."); import pbr_material; pbr_material.apply_city()      # ORM + normal (run pbr_bake.py first)
    log("bird parameters", [str(x) for x in MEL.get_scalar_parameter_names(master)], [str(x) for x in MEL.get_texture_parameter_names(master)], [str(x) for x in MEL.get_vector_parameter_names(master)], "dove", {str(k): round(MEL.get_material_instance_scalar_parameter_value(bird, k), 3) for k in MEL.get_scalar_parameter_names(master)})


# ==== meshes ===========================================================================================================
def material_for(kind, slot):
    if kind in ("Swift", "Gull"): return "MI_WAR_LCT_" + kind
    if kind in VAT_KINDS: return "MI_WAR_LCT_%s_%s" % (kind, slot)
    if slot == "Cloth" and kind.replace("Crushed", "") in ("Cabbage", "Bean", "Nettle"): return "MI_WAR_LCT_Crop_Cloth"
    return "MI_WAR_LCT_Shader_" + slot


def build_meshes():
    sms, ui, report = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem), unreal.FbxImportUI(), {}
    setp(ui, import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH)
    setp(ui.get_editor_property("static_mesh_import_data"), combine_meshes=True, auto_generate_collision=False, one_convex_hull_per_ucx=True, generate_lightmap_u_vs=False, remove_degenerates=False, normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE)
    unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 0")
    try:
        for name in INFO: import_file(MODELS + "FBX/" + name + ".FBX", MESHES, name, ui)
    finally: unreal.SystemLibrary.execute_console_command(None, "Interchange.FeatureFlags.Import.FBX 1")
    for name, want in INFO.items():
        mesh, kind = unreal.load_asset(MESHES + "/" + name), name.replace(PRE, "")
        for i, slot in enumerate(mesh.get_editor_property("static_materials")):
            mi = unreal.load_asset(MATERIALS + "/" + material_for(kind, str(slot.get_editor_property("imported_material_slot_name")).rsplit("_", 1)[1])); mesh.set_material(i, mi)
            if mi is None: error("no material", name, i)
        settings = setp(sms.get_lod_build_settings(mesh, 0), use_full_precision_u_vs=True, generate_lightmap_u_vs=False, recompute_normals=False, remove_degenerates=False); sms.set_lod_build_settings(mesh, 0, settings)
        mesh.set_editor_property("nanite_settings", setp(mesh.get_editor_property("nanite_settings"), enabled=False))
        if not want["hulls"]:
            sms.remove_collisions(mesh); body = mesh.get_editor_property("body_setup")
            if body is not None: body.set_editor_property("default_instance", setp(body.get_editor_property("default_instance"), collision_profile_name="NoCollision"))
        mesh.set_editor_property("light_map_coordinate_index", 1 if want["uv"] > 2 else 0); lo, hi = want["bounds_cm"][:3], want["bounds_cm"][3:]
        if "sweep_cm" in want: a, b = want["sweep_cm"][:3], want["sweep_cm"][3:]; pos = (b[0] - hi[0], lo[1] - a[1], b[2] - hi[2]); neg = (lo[0] - a[0], b[1] - hi[1], lo[2] - a[2])      # the bounds hold every frame; Unreal mirrors Y
        else: pos, neg = ((12, 12, 12),) * 2 if want["bounds_cm"][5] < 60 or kind in ("Nettle", "Bean") else ((40, 40, 40),) * 2
        setp(mesh, positive_bounds_extension=unreal.Vector(*[max(5.0, float(v)) for v in pos]), negative_bounds_extension=unreal.Vector(*[max(5.0, float(v)) for v in neg])); mesh.modify(); save(MESHES + "/" + name)
        r = dict(tris=mesh.get_num_triangles(0), uv=sms.get_num_uv_channels(mesh, 0), hulls=sms.get_simple_collision_count(mesh) + sms.get_convex_collision_count(mesh), materials=[str(s.get_editor_property("material_interface").get_name()) for s in mesh.get_editor_property("static_materials")]); report[name] = r; log(name, r)
        if r["uv"] != want["uv"] or r["tris"] != want["tris"] or r["hulls"] != want["hulls"]: error("mesh", name, r, "wanted", want["tris"], want["uv"], want["hulls"])
    json.dump(report, open(SAVED + "mesh_report.json", "w"), indent=1)


# ==== sounds ===========================================================================================================
def attenuation(name, inner, falloff):
    a = get_or_make(name, SOUNDS, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    a.set_editor_property("attenuation", setp(a.get_editor_property("attenuation"), attenuate=True, spatialize=True, distance_algorithm=unreal.AttenuationDistanceModel.NATURAL_SOUND, attenuation_shape=unreal.AttenuationShape.SPHERE, attenuation_shape_extents=unreal.Vector(inner, 0, 0),
        falloff_distance=falloff, d_b_attenuation_at_max=-34.0, falloff_mode=unreal.NaturalSoundFalloffMode.SILENT, attenuate_with_lpf=True, lpf_radius_min=inner, lpf_radius_max=inner + falloff, lpf_frequency_at_min=20000.0, lpf_frequency_at_max=3500.0, enable_listener_focus=False, enable_occlusion=False, enable_reverb_send=False)); save(SOUNDS + "/" + name)


def build_sounds():
    for name, (inner, falloff) in {**ATT, "Event": (2600.0, 5400.0), "FireBig": (2200.0, 3300.0), "FireSmall": (1100.0, 2400.0)}.items(): attenuation("Att_WAR_LCT_" + name, inner, falloff)
    limits = {"All": VOICES, "Flock": 2, "Fire": 3, "Event": 4, "Scatter": 2}; limits.update({k: v[6] for k, v in KINDS.items() if v[0] or (v[8] and v[8]["sounds"])})
    for name, count in limits.items():
        c = get_or_make("SC_WAR_LCT_" + name, SOUNDS, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory()); c.set_editor_property("concurrency", setp(c.get_editor_property("concurrency"), max_count=count, resolution_rule=unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)); save(SOUNDS + "/SC_WAR_LCT_" + name)
    audio = json.load(open(SAVED + "audio/audio_report.json"))
    for name, r in audio.items():
        w, loop = import_file(SAVED + "audio/S_WAR_LCT_%s.wav" % name, SOUNDS, "S_WAR_LCT_" + name), "seam_ok" in r; setp(w, looping=loop, sound_class_object=unreal.load_asset(CLASS_AMBIENCE))
        if loop: w.set_editor_property("virtualization_mode", unreal.VirtualizationMode.RESTART)
        save(SOUNDS + "/S_WAR_LCT_" + name)
        if abs(w.get_editor_property("duration") - r["seconds"]) > 0.002: error("length", name, w.get_editor_property("duration"), r["seconds"])
    log("sounds", len(audio))


# ==== Blueprints =======================================================================================================
def sound(name): return unreal.load_asset(SOUNDS + "/S_WAR_LCT_" + name) if name else None


def ref(path): return path + "." + path.rsplit("/", 1)[1]


def call(func, target=None, out=None, **args): return {"op": "call", "func": func, **({"target": target} if target else {}), **({"args": args} if args else {}), **({"as": out} if out else {})}


def graph(path, function, body, **more): return d("blueprint", "synthesize_graph", blueprint=path, function=function, body=body, overwrite=True, **more)


VIRTUAL = {"op": "on_event", "component": "Sound", "dispatcher": "OnAudioVirtualizationChanged", "body": [{"op": "branch", "condition": "=!$bIsVirtualized && !$Restarting", "then": [{"op": "timer", "function": "RestartInStep", "time": "0.1", "looping": False}]}]}


def sound_logic(path):
    """The loop plays from the place in time where the mesh is. The restart takes two steps and a flag: see Paris living_build.py."""
    graph(path, "PlayInStep", [call("GameplayStatics.GetTimeSeconds", out="Now"), call("Play", "$Sound", StartTime="=fmod($Now + $PhaseSeconds / (1.0 + $Rate), 24.0)"), {"op": "set_var", "var": "Restarting", "value": "false"}])
    graph(path, "RestartInStep", [{"op": "set_var", "var": "Restarting", "value": "true"}, call("Stop", "$Sound"), {"op": "timer", "function": "PlayInStep", "time": "0.1", "looping": False}])


def variable(path, name, kind, default=None, edit=True, tip="", sub=None, array=False):
    d("blueprint", "add_variable", blueprint_path=path, variable_name=name, variable_type=kind, instance_editable=edit, category="Living city", tooltip=tip, **({"default_value": default} if default is not None else {}), **({"sub_type": sub} if sub else {}), **({"is_array": True} if array else {}))


def common_variables(path):
    variable(path, "PhaseSeconds", "float", "-1.0", tip="Offset of motion and sound in the 24 s loop. Below 0: random at BeginPlay"); variable(path, "SoundVolume", "float", "0.6", tip="Volume of the loop; 0 = silent copy")
    variable(path, "Restarting", "bool", "false", False, "True between the stop and the new start of the loop"); variable(path, "Rate", "float", "0.0", False, "Speed of the motion minus one (whole numbers)")


STATE_ARRAYS = (("StateMeshes", "object", "StaticMesh", "Mesh per state; empty = nothing"), ("StateSounds", "object", "SoundBase", "Loop per state; empty = silent"), ("StateSteam", "object", "NiagaraSystem", "Steam or smoke per state"), ("StateStarts", "object", "SoundBase", "Played once when the state begins"),
                ("StateRates", "float", None, "Speed minus one per state"), ("StateStill", "float", None, "0 moves, 0.5 only cloth, 1 still"), ("StateChar", "float", None, "0 clean .. 1 burnt"))


def hang_logic(path):
    """What hangs on a house falls with it. No Blueprint event tells of the death of a house, but the host-bound spots then give this actor a life span of 8 s: only hanging objects look for it, twice a second.
    The timer starts in SetupCrush, which BeginPlay calls anyway: so this can be added while children stand in the map (steps=hang)."""
    try: unreal.get_default_object(generated(path)).get_editor_property("HangsOnHouse")
    except Exception: variable(path, "HangsOnHouse", "bool", "false", tip="Falls when the house it is bound to (tag SpotOf_) dies"); compile_bp(path)      # noqa: BLE001
    graph(path, "CheckHouse", [call("GetLifeSpan", out="Left"), {"op": "branch", "condition": "=$HangsOnHouse && $Left > 0.0", "then": [{"op": "set_var", "var": "HangsOnHouse", "value": "false"}, {"op": "set_var", "var": "Restarting", "value": "true"}, call("Stop", "$Sound"), call("Sink")]}])
    graph(path, "SetupCrush", [{"op": "branch", "condition": "$Crushable", "then": [{"op": "make_array", "as": "Meshes", "items": ["$Mesh"]}, call("SetupComponentCollisions", MeshComponents="$Meshes", GeometryComponents="$NoGeometryComponents", bOverlapTanks=True),
        call("ConfigureVerticalCollapse", TargetPrimitive="$Mesh", CollapseSpeedScale="$CrushTipSpeedScale", CollapseSound="$CrushSound", Attenuation=ref(COLLAPSE + "Att_Collapse"), Concurrency=ref(COLLAPSE + "SC_Collapse")), call("SetupCrushDestructionOverlap", OverlapComponent="$Mesh", DestructionType="$CrushDestructionType", CrushDeathType="VerticalCollapse")]},
        {"op": "branch", "condition": "$HangsOnHouse", "then": [{"op": "timer", "function": "CheckHouse", "time": "0.5", "looping": True}]}])


def dust_logic(path):
    """Dust of what falls or is crushed (about 5 m) and of what stands there when its pocket falls (about 8 m), in the colour of the houses' dust."""
    event = dict(Location="$Here", AttenuationSettings=ref(SOUNDS + "/Att_WAR_LCT_Event"), ConcurrencySettings=ref(SOUNDS + "/SC_WAR_LCT_Event"))
    puff = call("NiagaraFunctionLibrary.SpawnSystemAtLocation", SystemTemplate=ref(DUST), Location="$Here", Scale="0.7,0.7,0.7")
    graph(path, "PlayStateStart", [call("K2_GetActorLocation", out="Here"), {"op": "array_get", "array": "$StateStarts", "index": "$WarsawState", "as": "Q"}, {"op": "is_valid", "value": "$Q", "then": [call("GameplayStatics.PlaySoundAtLocation", Sound="$Q", **event)]}, {"op": "branch", "condition": "=$SmokeAtFall && $WarsawState == 2", "then": [puff]}])
    graph(path, "Sink", [{"op": "make_struct", "struct": "RTSVerticalCollapseSettings", "fields": {"DeltaZ": "$CrushSinkDeltaZ", "CollapseTime": "$CrushSinkTime", "bDestroyPostVerticalCollapse": True}, "as": "How"}, {"op": "make_struct", "struct": "CollapseFX", "fields": {"CollapseVfx": ref(DUST), "FxLocationOffset": "0,0,40", "VfxScale": "0.45,0.45,0.45"}, "as": "Fx"}, call("VerticalDestruction", CollapseSettings="$How", CollapseFX="$Fx")])


def patch_dust():
    path = HOME + "/BP_WAR_LCT_Base"; dust_logic(path); state = compile_bp(path); log("base", json.dumps(state)[:700])
    if not state.get("ok") or state.get("error_count") or state.get("warning_count"): error("base does not compile, not saved")
    else: save(path)


def patch_hang():
    path = HOME + "/BP_WAR_LCT_Base"; hang_logic(path); log("base", json.dumps(compile_bp(path))[:900]); save(path)
    for kind in ("SignBoot", "SignKey", "WashingLine", "ArmbandLine", "GrainHoist"):
        child = HOME + "/BP_WAR_LCT_" + kind; compile_bp(child); cdo = unreal.get_default_object(generated(child)); log("child", kind, cdo.get_editor_property("HangsOnHouse"), cdo.get_editor_property("Crushable"), cdo.get_editor_property("SoundVolume")); save(child)


def build_base():
    path = HOME + "/BP_WAR_LCT_Base"
    if ASSETS.does_asset_exist(path) and "rebuild_base" not in sys.argv: log("base kept"); return path
    if ASSETS.does_asset_exist(path): raise RuntimeError("delete the Blueprints of this package first: rebuilding the base under placed children is not supported")
    make_bp("BP_WAR_LCT_Base", unreal.load_class(None, "/Script/RTS_Survival.DestructableEnvActor"))
    for cls, part in (("StaticMeshComponent", "Mesh"), ("AudioComponent", "Sound"), ("NiagaraComponent", "Steam"), ("BoxComponent", "NavBlock")): d("component", "add_component", blueprint_path=path, component_class=cls, component_name=part)
    common_variables(path); variable(path, "WarsawState", "int", "0", tip="0 hungry, 1 joined, 2 fallen; set by the mission through SetWarsawState"); variable(path, "HasStates", "bool", "false"); variable(path, "Started", "bool", "false", False); variable(path, "SmokeAtFall", "bool", "false")
    for name, kind, sub, tip in STATE_ARRAYS: variable(path, name, kind, sub=sub, array=True, tip=tip)
    variable(path, "Crushable", "bool", "false"); variable(path, "CrushDestructionType", "ECrushDestructionType"); variable(path, "CrushTipSpeedScale", "float", "0.35"); variable(path, "CrushSinkDeltaZ", "float", "200.0"); variable(path, "CrushSinkTime", "float", "2.4")
    variable(path, "CrushSound", "object", sub="SoundBase"); variable(path, "NoGeometryComponents", "object", sub="GeometryCollectionComponent", array=True, edit=False)
    compile_bp(path); sound_logic(path)
    get = lambda array, out: {"op": "array_get", "array": "$" + array, "index": "$WarsawState", "as": out}      # noqa: E731
    data = lambda slot, value: call("SetCustomPrimitiveDataFloat", "$Mesh", DataIndex=str(slot), Value=value)      # noqa: E731
    event = dict(Location="$Here", AttenuationSettings=ref(SOUNDS + "/Att_WAR_LCT_Event"), ConcurrencySettings=ref(SOUNDS + "/SC_WAR_LCT_Event")); here = call("K2_GetActorLocation", out="Here")
    graph(path, "ApplyLook", [get("StateMeshes", "M"), call("SetStaticMesh", "$Mesh", NewMesh="$M"), get("StateRates", "R"), {"op": "set_var", "var": "Rate", "value": "$R"}, data(motion.RATE_SLOT, "$R"), get("StateStill", "S"), data(motion.STILL_SLOT, "$S"), get("StateChar", "B"), data(motion.CHAR_SLOT, "$B")])
    graph(path, "ApplySteam", [get("StateSteam", "N"), {"op": "is_valid", "value": "$N", "then": [call("SetAsset", "$Steam", InAsset="$N"), call("Activate", "$Steam", bReset="true")], "else": [call("Deactivate", "$Steam")]}])
    graph(path, "ApplySound", [get("StateSounds", "W"), {"op": "set_var", "var": "Restarting", "value": "true"}, call("Stop", "$Sound"), {"op": "is_valid", "value": "$W", "then": [call("SetSound", "$Sound", NewSound="$W"), {"op": "branch", "condition": "=$SoundVolume > 0.0", "then": [call("RestartInStep")]}]}])
    graph(path, "ApplyState", [{"op": "branch", "condition": "$HasStates", "then": [call("ApplyLook"), call("ApplySteam"), call("ApplySound")]}])
    graph(path, "ChangeState", [{"op": "branch", "condition": "=$NewState != $WarsawState && $NewState >= 0 && $NewState <= 2", "then": [{"op": "set_var", "var": "WarsawState", "value": "$NewState"}, {"op": "branch", "condition": "$Started", "then": [call("ApplyState"), {"op": "branch", "condition": "=!$Instant", "then": [call("PlayStateStart")]}]}]}], inputs=[{"name": "NewState", "type": "int"}, {"name": "Instant", "type": "bool"}])
    dust_logic(path)
    hang_logic(path)
    shot = [here, call("GameplayStatics.PlaySoundAtLocation", Sound="$CrushSound", Location="$Here", AttenuationSettings=ref(COLLAPSE + "Att_Collapse"), ConcurrencySettings=ref(COLLAPSE + "SC_Collapse")), call("Sink")]
    graph(path, "HandleDeath", [{"op": "set_var", "var": "Restarting", "value": "true"}, call("Stop", "$Sound"), call("Deactivate", "$Steam"), {"op": "switch_enum", "on": "$DeathType", "cases": {"Scavenging": [call("Sink")], "Kinetic": shot, "FireOrLaser": shot, "Radiation": shot}}], inputs=[{"name": "DeathType", "type": "ERTSDeathType"}])
    start = [{"op": "branch", "condition": "=$PhaseSeconds < 0.0", "then": [call("KismetMathLibrary.RandomFloatInRange", out="R", Min="0.0", Max="24.0"), {"op": "set_var", "var": "PhaseSeconds", "value": "$R"}]}, data(motion.PHASE_SLOT, "$PhaseSeconds"), call("SetVolumeMultiplier", "$Sound", NewVolumeMultiplier="$SoundVolume"),
             call("SetupCrush"), {"op": "set_var", "var": "Started", "value": "true"}, {"op": "branch", "condition": "$HasStates", "then": [call("ApplyState")], "else": [{"op": "branch", "condition": "=$SoundVolume > 0.0", "then": [call("PlayInStep")]}]}]
    d("blueprint", "implement_blueprint_interface", blueprint_path=path, interface_path="/Script/RTS_Survival.WarsawStateful", interface="/Script/RTS_Survival.WarsawStateful", interface_name="WarsawStateful"); compile_bp(path)
    for part in ({"op": "event", "name": "BeginPlay", "body": start}, {"op": "event", "name": "BP_OnUnitDies", "as": {"DeathType": "dt"}, "body": [call("HandleDeath", DeathType="$dt")]}, VIRTUAL, {"op": "event", "name": "SetWarsawState", "as": {"State": "s", "bInstant": "i"}, "body": [call("ChangeState", NewState="$s", Instant="$i")]}):
        d("blueprint", "synthesize_graph", blueprint=path, function="EventGraph", body=[part], mode="append")
    d("blueprint", "synthesize_graph", blueprint=path, function="GetWarsawState", body=[{"op": "return", "values": {"ReturnValue": "$WarsawState"}}], overwrite=True)
    t = templates(path); setp(t["Sound"], auto_activate=False); setp(t["Steam"], auto_activate=False); setp(t["Mesh"], mobility=unreal.ComponentMobility.MOVABLE, receives_decals=False); quiet(t["Mesh"])
    box = t["NavBlock"]; box.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION); setp(box, can_ever_affect_navigation=False, generate_overlap_events=False, box_extent=unreal.Vector(10, 10, 10), hidden_in_game=True)
    log("base", json.dumps(compile_bp(path))[:900]); save(path)
    return path


def crushable_mesh(c):
    ch, r = unreal.CollisionChannel, unreal.CollisionResponseType; setp(c, can_ever_affect_navigation=False, generate_overlap_events=True)
    c.set_collision_enabled(unreal.CollisionEnabled.QUERY_AND_PHYSICS); c.set_collision_object_type(ch.ECC_DESTRUCTIBLE); c.set_collision_response_to_all_channels(r.ECR_IGNORE)
    for x in (ch.ECC_BUILDING_PLACEMENT, ch.ECC_PLAYER_OBJ, ch.ECC_ENEMY_OBJ): c.set_collision_response_to_channel(x, r.ECR_OVERLAP)
    for x in (ch.ECC_VISIBILITY, ch.ECC_PROJECTILE, ch.ECC_ENEMY, ch.ECC_PLAYER): c.set_collision_response_to_channel(x, r.ECR_BLOCK)


def nav_box(box, hulls):
    """Foot soldiers walk round it, vehicles path straight through and crush it. Unreal mirrors Y."""
    lo = [min(h[k] for h in hulls) for k in range(3)]; hi = [max(h[k + 3] for h in hulls) for k in range(3)]; z = max(hi[2], 100.0)
    setp(box, relative_location=unreal.Vector((lo[0] + hi[0]) / 2, -(lo[1] + hi[1]) / 2, z / 2), box_extent=unreal.Vector((hi[0] - lo[0]) / 2, (hi[1] - lo[1]) / 2, z / 2), can_ever_affect_navigation=True, dynamic_obstacle=True, area_class_override=unreal.load_class(None, NAV + "RTS_NavArea_BlockChar.RTS_NavArea_BlockChar_C"), use_system_default_obstacle_area_class=False)


def build_blueprints():
    parent, report = generated(build_base()), {}
    if parent is None: raise RuntimeError("no base class")
    nul3 = (None, None, None)
    for kind, (snd, att, volume, height, shadow, far, voices, hit, st, place) in KINDS.items():
        path = make_bp("BP_WAR_LCT_" + kind, parent); t = templates(path); m, a, s = t["Mesh"], t["Sound"], t["Steam"]
        if PRE + kind in INFO:
            setp(m, static_mesh=unreal.load_asset(MESHES + "/" + PRE + kind), ld_max_draw_distance=float(far), receives_decals=False, shadow_cache_invalidation_behavior=unreal.ShadowCacheInvalidationBehavior.ALWAYS if kind in VAT_KINDS else unreal.ShadowCacheInvalidationBehavior.RIGID); quiet(m, shadow)
        if hit: crushable_mesh(m); nav_box(t["NavBlock"], INFO[PRE + kind]["hull_boxes"])
        if snd or (st and st["sounds"]): setp(a, sound=sound(snd), attenuation_settings=unreal.load_asset(SOUNDS + "/Att_WAR_LCT_" + att), concurrency_set=[unreal.load_asset(SOUNDS + "/SC_WAR_LCT_All"), unreal.load_asset(SOUNDS + "/SC_WAR_LCT_" + kind)], volume_multiplier=volume, relative_location=unreal.Vector(0, 0, height), auto_activate=False)
        if place: setp(s, relative_location=unreal.Vector(place[0], -place[1], place[2]), auto_activate=False, cast_shadow=False)
        compile_bp(path); cdo = unreal.get_default_object(generated(path)); cdo.set_editor_property("SoundVolume", volume)
        if hit:
            box = INFO[PRE + kind]["hull_boxes"][0]; centre = [(box[k] + box[k + 3]) / 2 for k in range(3)]
            setp(cdo, Crushable=True, CrushDestructionType=getattr(unreal.CrushDestructionType, hit["kind"]), CrushTipSpeedScale=hit["tip"], CrushSinkDeltaZ=float(hit["sink"]), CrushSinkTime=hit["seconds"], CrushSound=sound(hit["sound"]), health=float(hit["health"]), aim_offset_points=[unreal.Vector(centre[0], -centre[1], centre[2])])
        if st:
            meshes = [unreal.load_asset(MESHES + "/" + PRE + x) if x else None for x in (st["meshes"] or nul3)]; steam = [unreal.load_asset(ATMO + ("/Threads" if x.startswith("Chimney") else "") + "/NS_WAR_ATM_" + x) if x else None for x in st["steam"]]
            if sum(x is not None for x in steam) != sum(x is not None for x in st["steam"]): error("steam missing", kind)
            setp(cdo, HasStates=True, SmokeAtFall=st["smoke"], StateMeshes=meshes, StateSounds=[sound(x) for x in (st["sounds"] or nul3)], StateSteam=steam, StateStarts=[sound(x) for x in st["starts"]], StateRates=[float(x) for x in st["rates"]], StateStill=[float(x) for x in st["still"]], StateChar=[float(x) for x in st["char"]])
        save(path); back = templates(path); bm = back["Mesh"].get_editor_property("static_mesh"); bs = back["Sound"].get_editor_property("sound")
        report[kind] = dict(mesh=bm.get_name() if bm else None, sound=bs.get_name() if bs else None, crush=bool(cdo.get_editor_property("Crushable")), health=cdo.get_editor_property("health"), states=len(cdo.get_editor_property("StateRates"))); log("BP", kind, report[kind])
    json.dump(report, open(SAVED + "blueprint_report.json", "w"), indent=1)


# ==== birds ============================================================================================================
# flock: bird, own mesh?, material, count, scale, speed cm/s, height, sound, volume
FLOCKS = {"Pigeons": ("Dove", False, "MI_WAR_LCT_PigeonAir", 22, (0.62, 0.80), 820.0, 1500.0, "Pigeons", 0.0), "Swifts": ("Swift", True, None, 20, (0.95, 1.10), 1750.0, 1900.0, "Swifts", 0.70), "Gulls": ("Gull", True, None, 16, (0.90, 1.10), 760.0, 1300.0, "Gulls", 0.70)}
ROOSTS = {"Pigeon": ("Pigeon", "PigeonDead", BIRDS + "Dove/SM_Dove_VAT", "Pigeons", ["PigeonScatter1", "PigeonScatter2", "PigeonScatter3"], 0.72), "Gull": ("GullPerched", "GullDead", None, "Gulls", ["GullScatter1", "GullScatter2"], 1.0)}


def build_birds():
    flock = unreal.load_class(None, "/Script/RTS_Survival.BirdFlock")
    for kind, (bird, own, mat, count, scale, speed, height, snd, volume) in FLOCKS.items():
        path = HOME + "/BP_WAR_LCT_Flock" + kind; fresh = not ASSETS.does_asset_exist(path); make_bp("BP_WAR_LCT_Flock" + kind, flock)
        if volume and fresh:
            d("component", "add_component", blueprint_path=path, component_class="AudioComponent", component_name="Sound"); common_variables(path); compile_bp(path); sound_logic(path)
            # The sound sits on the first bird; a timer moves it seven times a second, there is no tick of our own.
            graph(path, "FollowBird", [call("GetInstanceTransform", "$BirdInstances", "Bird", InstanceIndex="0", bWorldSpace="true"), call("KismetMathLibrary.TransformLocation", out="Place", T="$Bird.OutInstanceTransform", Location="0,0,0"), call("K2_SetWorldLocation", "$Sound", NewLocation="$Place", bSweep="false", bTeleport="true")])
            for part in ({"op": "event", "name": "BeginPlay", "body": [call("KismetMathLibrary.RandomFloatInRange", out="R", Min="0.0", Max="24.0"), {"op": "set_var", "var": "PhaseSeconds", "value": "$R"}, call("SetVolumeMultiplier", "$Sound", NewVolumeMultiplier="$SoundVolume"), call("FollowBird"), {"op": "timer", "function": "FollowBird", "time": "0.15", "looping": True}, call("PlayInStep")]}, VIRTUAL):
                d("blueprint", "synthesize_graph", blueprint=path, function="EventGraph", body=[part], mode="append")
        if volume: setp(templates(path)["Sound"], sound=sound(snd), auto_activate=False, attenuation_settings=unreal.load_asset(SOUNDS + "/Att_WAR_LCT_Wide"), concurrency_set=[unreal.load_asset(SOUNDS + "/SC_WAR_LCT_All"), unreal.load_asset(SOUNDS + "/SC_WAR_LCT_Flock")], volume_multiplier=volume)
        compile_bp(path); cdo = unreal.get_default_object(generated(path)); mesh = unreal.load_asset(MESHES + "/" + PRE + bird if own else BIRDS + "%s/SM_%s_VAT" % (bird, bird))
        cdo.set_editor_property("bird_mesh", mesh); cdo.set_editor_property("flight_settings", setp(cdo.get_editor_property("flight_settings"), bird_count=count, min_scale=scale[0], max_scale=scale[1], speed=speed, flight_height=height, height_spread=300.0, height_drift_amplitude=170.0, formation_width=950.0, formation_length=0.42, speed_variation=0.02, follow_terrain=False, max_bank_degrees=38.0 if kind == "Swifts" else 25.0))
        if volume: cdo.set_editor_property("SoundVolume", volume)
        inst = cdo.get_editor_property("bird_instances"); setp(inst, cast_shadow=True)
        if mat: setp(inst, override_materials=[unreal.load_asset(MATERIALS + "/" + mat)])
        save(path); log("flock", kind, cdo.get_editor_property("bird_mesh").get_name(), cdo.get_editor_property("flight_settings").get_editor_property("bird_count"))
    # a grey copy of the dove for the pigeons that fly up from the roost: the roost has no material override
    grey = own_copy(BIRDS + "Dove/SM_Dove_VAT", MESHES + "/SM_WAR_LCT_PigeonAir"); grey.set_material(0, unreal.load_asset(MATERIALS + "/MI_WAR_LCT_PigeonAir")); save(MESHES + "/SM_WAR_LCT_PigeonAir")
    roost = unreal.load_class(None, "/Script/RTS_Survival.CrowRoost")
    for kind, (perched, dead, _fly, loop, scatter, scale) in ROOSTS.items():
        path = make_bp("BP_WAR_LCT_Roost" + kind, roost); cdo = unreal.get_default_object(generated(path)); v = cdo.get_editor_property("visuals"); old = v.get_editor_property("feather_puff")
        setp(v, perched_mesh=unreal.load_asset(MESHES + "/" + PRE + perched), dead_crow_mesh=unreal.load_asset(MESHES + "/" + PRE + dead), flying_mesh=unreal.load_asset(MESHES + "/" + PRE + ("PigeonAir" if kind == "Pigeon" else "Gull")), perched_scale=1.15, dead_scale=1.15, flying_scale=scale, scale_variation=0.1); cdo.set_editor_property("visuals", v)
        s = cdo.get_editor_property("sounds"); setp(s, scatter_sounds=[sound(x) for x in scatter], attenuation=unreal.load_asset(SOUNDS + "/Att_WAR_LCT_Wide"), concurrency=unreal.load_asset(SOUNDS + "/SC_WAR_LCT_Scatter"), volume=0.9); cdo.set_editor_property("sounds", s)
        setp(cdo, killed_by_area_damage=False); compile_bp(path); save(path); log("roost", kind, "puff", old.get_name() if old else None)


# ==== the birds of flocks and roosts, seen from the game camera ===========================================================
# ABirdFlock keeps every bird on a lane of its own at one speed: outer lanes are longer, so a flock turns into a ring after some laps, and all birds of it look the same way.
# So the actors get formation width 0 (place.py) and this material gives each bird its lane, a slow swing to the side and along the path, and the heading that belongs to the swing.
WANDER = """float a = 6.2832 * frac(Phase * 7.31), w = 6.2832 / Period * (0.8 + 0.4 * frac(Phase * 3.17));
float side = Lane * (frac(Phase * 1.93) - 0.5) + Swing * sin(w * T + a), along = 0.6 * Swing * sin(0.61 * w * T + 2.3 * a);
float turn = atan2(Swing * w * cos(w * T + a), max(Speed, 1.0)), c = cos(turn), s = sin(turn);
return float3(Size * (L.x * c - L.y * s) - L.x + along, Size * (L.x * s + L.y * c) - L.y + side, turn);"""
# kind: old mesh, tint x its own colours, wings against back, lane, swing, seconds of a swing, speed, size x the scale stored on the map
AIR = {"FlockPigeon": (BIRDS + "Dove/SM_Dove_VAT", (0.125, 0.126, 0.130), 0.14, 900.0, 260.0, 7.0, 820.0, 0.9), "FlockSwift": (MESHES + "/" + PRE + "Swift", (0.4, 0.4, 0.4), 0.8, 1000.0, 420.0, 5.5, 1750.0, 1.6), "FlockGull": (MESHES + "/" + PRE + "Gull", (0.42, 0.42, 0.41), 0.85, 1000.0, 300.0, 9.0, 760.0, 1.1),
       "RoostPigeonAir": (BIRDS + "Dove/SM_Dove_VAT", (0.125, 0.126, 0.130), 0.28, 0.0, 0.0, 7.0, 820.0, 1.0), "RoostGullAir": (MESHES + "/" + PRE + "Gull", (0.27, 0.27, 0.265), 0.6, 0.0, 0.0, 9.0, 760.0, 1.0)}


def build_air():
    F3, P, LIB = unreal.CustomMaterialOutputType.CMOT_FLOAT3, unreal.MaterialProperty, unreal.NomadicDeployEditorLibrary; path = MATERIALS + "/M_WAR_LCT_Bird"
    if ASSETS.does_asset_exist(path): ASSETS.delete_asset(path)
    m = ASSETS.duplicate_asset(BIRDS + "M_Bird_VAT", path); beat, beat_out = LIB.get_world_position_offset_input(m); colour, colour_out = MEL.get_material_property_input_node(m, P.MP_BASE_COLOR), MEL.get_material_property_input_node_output_name(m, P.MP_BASE_COLOR)
    log("bird master", "wings", beat.get_name() if beat else None, beat_out, "colour", colour.get_name() if colour else None, colour_out, "shading", m.get_editor_property("shading_model"), "instanced", m.get_editor_property("used_with_instanced_static_meshes"))
    if not beat or not colour: error("bird master without wings or colour"); return
    par = lambda name, value, y: node(m, "ScalarParameter", -1500, y, parameter_name=name, default_value=value)      # noqa: E731
    here = node(m, "LocalPosition", -1500, 2000); phase = node(m, "PerInstanceCustomData", -1500, 2100, data_index=0); clock = node(m, "Time", -1500, 2200); lane, swing, period, speed = par("Lane", 0.0, 2300), par("Swing", 0.0, 2400), par("SwingSeconds", 7.0, 2500), par("FlightSpeed", 820.0, 2600); size = par("Size", 1.0, 2700)      # in the shader: the scale of a bird is stored with its flock on the map
    way = custom(m, -1100, 2100, WANDER, F3, [("L", here, ""), ("Phase", phase, ""), ("T", clock, ""), ("Lane", lane, ""), ("Swing", swing, ""), ("Period", period, ""), ("Speed", speed, ""), ("Size", size, "")], "Lane and swing of this bird: offset x, y (cm, bird) and turn (radians)")
    flat = custom(m, -850, 2000, "return float3(W.xy, L.z * (Size - 1.0));", F3, [("W", way, ""), ("L", here, ""), ("Size", size, "")], "Offset in the bird's own space")
    def world(source, y): t = node(m, "Transform", -650, y, transform_source_type=unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_INSTANCE, transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD); link(source, "", t, ""); return t
    ahead = world(node(m, "Constant3Vector", -850, 2250, constant=unreal.LinearColor(1, 0, 0, 0)), 2250)
    now = custom(m, -400, 2050, "float c = cos(W.z), s = sin(W.z); return Moved + Size * float3(Beat.x * c - Beat.y * s, Beat.x * s + Beat.y * c, Beat.z);", F3, [("W", way, ""), ("Size", size, ""), ("Moved", world(flat, 2000), ""), ("Beat", beat, beat_out)], "Wing beat turned with the bird")
    back = custom(m, -200, 2250, "return Now - normalize(Way) * Speed * clamp(View.GameTime - View.PrevFrameGameTime, 0.0, 0.1);", F3, [("Now", now, ""), ("Way", ahead, ""), ("Speed", speed, "")], "Where it was a frame ago: ABirdFlock does not tell, and cheap anti-aliasing would dissolve it")
    switch = MEL.create_material_expression(m, unreal.load_class(None, "/Script/Engine.MaterialExpressionPreviousFrameSwitch"), 0, 2100); link(now, "", switch, "Current Frame"); link(back, "", switch, "Previous Frame")
    if not LIB.connect_world_position_offset(switch, ""): error("motion not connected")
    out = node(m, "VertexInterpolator", -900, 2800); far = custom(m, -1100, 2800, "return smoothstep(4.0, 16.0, abs(L.y));", unreal.CustomMaterialOutputType.CMOT_FLOAT1, [("L", here, "")], "0 on the back, 1 on the wing"); link(far, "", out, "")
    matt = custom(m, -500, 2800, "return C * K.rgb * lerp(1.0, Wing, On);", F3, [("C", colour, colour_out), ("K", node(m, "VectorParameter", -900, 2950, parameter_name="Air", default_value=unreal.LinearColor(1, 1, 1, 1)), ""), ("Wing", par("WingShade", 0.7, 2950), ""), ("On", out, "")], "Wings darker than the back")
    MEL.connect_material_property(matt, "", P.MP_BASE_COLOR); MEL.connect_material_property(node(m, "Constant", -300, 2950, r=1.0), "", P.MP_ROUGHNESS); MEL.connect_material_property(node(m, "Constant", -300, 3050, r=0.0), "", P.MP_SPECULAR)
    old, old_out = MEL.get_material_property_input_node(m, P.MP_NORMAL), MEL.get_material_property_input_node_output_name(m, P.MP_NORMAL)      # by its own normals every bank turned a bird from sunlit white to sky blue
    if old and not m.get_editor_property("tangent_space_normal"): MEL.connect_material_property(custom(m, -300, 2650, "return normalize(lerp(N, float3(0.0, 0.0, 1.0), 0.8));", F3, [("N", old, old_out)], "Lit from above, whatever the bank"), "", P.MP_NORMAL)
    else: error("bird normal", old, m.get_editor_property("tangent_space_normal"))
    m.set_editor_property("has_pixel_animation", True)      # no long history in the anti-aliasing: small, fast things dissolve in it
    LIB.refresh_material(m); MEL.recompile_material(m); save(path); log("bird", LIB.describe_world_position_offset(m), LIB.describe_compiled_resource(m))
    dove = unreal.load_asset(BIRDS + "Dove/MI_Dove_VAT")
    for name, (source, tint, wing, lane, swing, period, speed, big) in AIR.items():
        old = dove if "Pigeon" in name else unreal.load_asset(MATERIALS + "/MI_WAR_LCT_" + ("Swift" if "Swift" in name else "Gull")); scalars = {str(k): MEL.get_material_instance_scalar_parameter_value(old, k) for k in MEL.get_scalar_parameter_names(old.get_base_material())}
        tex = {str(k): MEL.get_material_instance_texture_parameter_value(old, k) for k in MEL.get_texture_parameter_names(old.get_base_material())}; vec = {str(k): MEL.get_material_instance_vector_parameter_value(old, k) for k in MEL.get_vector_parameter_names(old.get_base_material())}; vec = {k: (v.r, v.g, v.b, v.a) for k, v in vec.items()}
        instance("MI_WAR_LCT_" + name, m, dict(scalars, WingShade=wing, Lane=lane, Swing=swing, SwingSeconds=period, FlightSpeed=speed, Size=big), tex, dict(vec, Air=(*tint, 1.0)), two_sided=True)
        mesh = own_copy(source, MESHES + "/" + PRE + name); mesh.set_material(0, unreal.load_asset(MATERIALS + "/MI_WAR_LCT_" + name)); own = unreal.load_asset(source).get_bounding_box().max; room = unreal.Vector(swing + own.x * (big - 1), lane / 2 + swing + own.y * (big - 1), 40.0 + own.z * (big - 1)); setp(mesh, positive_bounds_extension=room, negative_bounds_extension=room); save(MESHES + "/" + PRE + name)
        box = mesh.get_bounding_box(); log("air", name, "tint before", vec, "size", box.max.to_tuple(), {k: round(v, 2) for k, v in scalars.items()})
    for kind in FLOCKS:      # the shadow on the ground is what the eye finds first; the flocks on the map take it from here
        path = HOME + "/BP_WAR_LCT_Flock" + kind; setp(unreal.get_default_object(generated(path)).get_editor_property("bird_instances"), cast_shadow=True); save(path)


# ==== crops ============================================================================================================
# field: variants (mesh, weight), layout, half size (x, y)
FIELDS = {"Cabbage": ((("Cabbage", 1.0),), dict(row_spacing=95.0, plant_spacing=78.0, position_jitter=0.12, edge_inset=40.0, missing_plant_chance=0.22, min_scale=0.7, max_scale=1.1, random_yaw=True), (420, 300)),
          "Bean": ((("Bean", 1.0),), dict(row_spacing=170.0, plant_spacing=120.0, position_jitter=0.10, edge_inset=50.0, missing_plant_chance=0.18, min_scale=0.8, max_scale=1.05, random_yaw=True), (420, 260)),
          "Nettle": ((("Nettle", 1.0),), dict(row_spacing=120.0, plant_spacing=110.0, position_jitter=0.5, edge_inset=20.0, missing_plant_chance=0.40, min_scale=0.6, max_scale=1.25, random_yaw=True), (360, 360))}


def build_crops():
    parent = generated(WHEAT); fx = unreal.get_default_object(parent).get_editor_property("crush_fx")
    for k, (name, (variants, layout, (hx, hy))) in enumerate(FIELDS.items()):
        path = make_bp("BP_WAR_LCT_Field" + name, parent); cdo = unreal.get_default_object(generated(path))
        rows = [setp(unreal.CrushableCropVariant(), intact_mesh=unreal.load_asset(MESHES + "/" + PRE + x), crushed_mesh=unreal.load_asset(MESHES + "/" + PRE + x + "Crushed"), weight=w) for x, w in variants]
        setp(cdo, variants=rows, layout=setp(unreal.CrushableCropLayout(), random_seed=1976 + k, **layout), crush_destruction_type=unreal.CrushDestructionType.ANY_TANK, standing_plants_nav_area=None, material_override=None, standing_plants_cast_shadow=name != "Nettle", crushed_plants_cast_shadow=False, crush_fx=fx)
        line = cdo.get_editor_property("field_outline"); line.clear_spline_points(False)
        for x, y in ((-hx, -hy), (hx, -hy), (hx, hy), (-hx, hy)): line.add_spline_point(unreal.Vector(x, y, 0), unreal.SplineCoordinateSpace.LOCAL, False)
        for i in range(4): line.set_spline_point_type(i, unreal.SplinePointType.LINEAR, False)
        line.set_closed_loop(True, False); line.update_spline(); unreal.BlueprintEditorLibrary.compile_blueprint(unreal.load_asset(path)); save(path); log("field", name, len(cdo.get_editor_property("variants")))


def docs():
    b = unreal.UECPScriptBridge
    for act in ("implement_blueprint_interface", "synthesize_graph"):
        try: open(SAVED + "logs/doc_%s.txt" % act, "w", encoding="utf-8").write(str(b.action_docs("blueprint", act)))
        except Exception as e: log("no docs", act, e)      # noqa: BLE001


MAKE = {"hang": patch_hang, "dust": patch_dust, "docs": docs, "textures": build_textures, "materials": build_materials, "meshes": build_meshes, "sounds": build_sounds, "blueprints": build_blueprints, "birds": build_birds, "air": build_air, "crops": build_crops}
if set(STEPS) <= {"air", "dust"}: held([HOME + "/BP_WAR_LCT_Base"] + [MATERIALS + "/M_WAR_LCT_Bird"] + [f + x for n in AIR for f, x in ((MATERIALS + "/MI_WAR_LCT_", n), (MESHES + "/" + PRE, n))] + [HOME + "/BP_WAR_LCT_Flock" + k for k in FLOCKS])
for folder in (HOME, MESHES, MATERIALS, SOUNDS, VAT, ATMO): ASSETS.make_directory(folder)
for step in STEPS:
    try: MAKE[step]()
    except Exception:       # noqa: BLE001
        error(step, traceback.format_exc()); break
log("DONE", STEPS, "errors:", len(ERRORS))
