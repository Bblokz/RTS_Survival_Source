"""SK_Domruine ambient setups (owner picks 2026-12-10): A searchlights, B smouldering pews, D roof drips + puddles.

Headless build (no map is touched):
    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
        -nullrhi -unattended -NoSound -DisablePlugins=Fab
Env AMB_ONLY = comma list of searchlight,pewfire,drip (default all).

Everything lives in /Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Ambient/. Every mesh, card and decal of the
three BPs has NoCollision, no navigation effect and no shadow (this map paid for an invisible-wall bug, 2026-12-09).

BP_DOM_Searchlight   stands OFF the map (a flak tower's light). Local +X = toward the map. A cone beam (additive,
                     soft edges, drifting dust, depth-faded) and an unshadowed spot light on a pivot that sweeps the
                     sky and every DipEvery seconds dips across the ruin for DipLength seconds.
BP_DOM_PewFire       a heap of three broken Dom pews (SM_Dom_Bank_A/B, darkened), the ruin fire (NS_BerlinAtmo_Fire_Ruin,
                     safe off Ger_Berlin), an ember decal, a flickering point light (Ger_Berlin flame light function)
                     and the Berlin bus-fire crackle on its own tight attenuation (see FIRE_ATT).
BP_DOM_RoofDrip      a dark wet puddle decal under a surviving vault, two drips falling from DripHeight into it and
                     rings spreading where they land (both from the actor position, so no two puddles tick alike),
                     plus a synthesized drip loop (dom_drip_loop.py) heard only close by (DRIP_ATT).
"""
import json
import math
import os

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
LOG = ROOT + "Saved/SkirmishMaps/Domruine/ambient/build.txt"
AUDIO_DIR = ROOT + "Saved/SkirmishMaps/Domruine/audio/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Ambient"
DOM = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/"
ATM = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Atmosphere/"
SOUND_DIR = "/Game/RTS_Survival/Sounds/Ambience/Horror"
SET_DIR = "/Game/RTS_Survival/Sounds/Settings/Ambience"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
CLOUD = "/Game/Brushify/Materials/Fog/Textures/T_Cloud_01"
FIRE_WAVE = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_BusFire"
DRIP_WAVE = SOUND_DIR + "/S_DOM_RoofDrip_Loop"
ONLY = [s for s in os.environ.get("AMB_ONLY", "searchlight,pewfire,drip").split(",") if s]

# Distances from the ground ear (6-15 m above the camera's ground point). Natural Sound, linear in dB over the falloff.
# Fire: 0 dB to 9 m, cut at 22 m (Att_BerlinSpot runs full to 30 m, silent at 70 m: far too wide for this map).
FIRE_ATT = dict(name="Att_DOM_PewFire", inner=900.0, falloff=1300.0, db_at_max=-30.0, lpf_min=900.0, lpf_max=2200.0,
                lpf_hz_far=3000.0, stereo_spread=300.0)
DRIP_ATT = dict(name="Att_DOM_RoofDrip", inner=750.0, falloff=900.0, db_at_max=-30.0, lpf_min=750.0, lpf_max=1650.0,
                lpf_hz_far=4000.0, stereo_spread=150.0)

out = []


def log(*a):
    out.append(" ".join(str(x) for x in a))
    unreal.log("[amb] " + out[-1])


def d(cat, act, **args):
    r = unreal.UECPScriptBridge.dispatch(cat, act, json.dumps(args))
    try:
        j = json.loads(r)
    except Exception:
        j = {"ok": False, "raw": r}
    ok = j.get("ok", False) and not j.get("error")
    log(("OK  " if ok else "ERR ") + cat + "." + act, "" if ok else r[:1500])
    return j


def save(path):
    ok = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    rel = path.replace("/Game/", ROOT + "Content/") + ".uasset"
    log("save", path, ok, "on disk" if os.path.exists(rel) else "NOT ON DISK")


def fresh(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)


def tools():
    return unreal.AssetToolsHelpers.get_asset_tools()


# ---------------------------------------------------------------------------------------------------------- materials
def custom(mat, code, names, x, y, otype=None):
    node = unreal.MaterialEditingLibrary.create_material_expression(mat, unreal.MaterialExpressionCustom, x, y)
    node.set_editor_property("code", code)
    node.set_editor_property("output_type", otype or unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    inputs = []
    for n in names:
        ci = unreal.CustomInput()
        ci.set_editor_property("input_name", n)
        inputs.append(ci)
    node.set_editor_property("inputs", inputs)
    return node


def new_material(name, blend, build, domain=None):
    path = HOME + "/" + name
    fresh(path)
    mat = tools().create_asset(name, HOME, unreal.Material, unreal.MaterialFactoryNew())
    if domain is not None:
        mat.set_editor_property("material_domain", domain)
    mat.set_editor_property("blend_mode", blend)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    build(mat, unreal.MaterialEditingLibrary)
    unreal.MaterialEditingLibrary.recompile_material(mat)
    save(path)
    return mat


def scalar(mat, mel, name, value, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", value)
    return p


def vector(mat, mel, name, value, x, y):
    p = mel.create_material_expression(mat, unreal.MaterialExpressionVectorParameter, x, y)
    p.set_editor_property("parameter_name", name)
    p.set_editor_property("default_value", unreal.LinearColor(*value, 1.0))
    return p


def build_beam(mat, mel):
    """Searchlight cone: soft across (view angle), slow fade along the beam (0 at the lamp, 1 at the far end, from the
    object radius = half the cone length), drifting dust in world space, faded where it meets walls and ground."""
    E, C = mel.create_material_expression, mel.connect_material_expressions
    wp = E(mat, unreal.MaterialExpressionWorldPosition, -1600, 0)
    op = E(mat, unreal.MaterialExpressionObjectPositionWS, -1600, 120)
    up = E(mat, unreal.MaterialExpressionObjectOrientation, -1600, 240)
    rad = E(mat, unreal.MaterialExpressionObjectRadius, -1600, 360)
    nrm = E(mat, unreal.MaterialExpressionVertexNormalWS, -1600, 480)
    cam = E(mat, unreal.MaterialExpressionCameraVectorWS, -1600, 600)
    shape = custom(mat, "float t = saturate(0.5 - dot(WP - OP, UP) / max(2.0 * RAD, 1.0));"
                        "float edge = pow(saturate(abs(dot(normalize(N), normalize(V)))), EP);"
                        "float along = saturate(t * 30.0) * (1.0 - 0.65 * t);"
                        "return edge * along;", ("WP", "OP", "UP", "RAD", "N", "V", "EP"), -1200, 200)
    ep = scalar(mat, mel, "EdgePower", 2.2, -1500, 760)
    for pin, node in (("WP", wp), ("OP", op), ("UP", up), ("RAD", rad), ("N", nrm), ("V", cam), ("EP", ep)):
        C(node, "", shape, pin)
    xy = E(mat, unreal.MaterialExpressionComponentMask, -1400, -260)
    for k, v in (("r", True), ("g", False), ("b", True), ("a", False)):
        xy.set_editor_property(k, v)
    C(wp, "", xy, "")
    mul = E(mat, unreal.MaterialExpressionMultiply, -1250, -260)
    mul.set_editor_property("const_b", 1.0 / 2600.0)
    C(xy, "", mul, "A")
    pan = E(mat, unreal.MaterialExpressionPanner, -1100, -260)
    pan.set_editor_property("speed_x", 0.01)
    pan.set_editor_property("speed_y", 0.004)
    C(mul, "", pan, "Coordinate")
    tex = E(mat, unreal.MaterialExpressionTextureSample, -950, -260)
    tex.set_editor_property("texture", unreal.load_asset(CLOUD))
    tex.set_editor_property("sampler_source", unreal.SamplerSourceMode.SSM_WRAP_WORLD_GROUP_SETTINGS)
    C(pan, "", tex, "UVs")
    dust = custom(mat, "return 0.55 + 0.9 * N;", ("N",), -750, -260)
    C(tex, "R", dust, "N")
    fade = E(mat, unreal.MaterialExpressionDepthFade, -750, 420)
    fade.set_editor_property("fade_distance_default", 450.0)
    col = vector(mat, mel, "Color", (0.70, 0.80, 1.0), -750, -480)
    gain = scalar(mat, mel, "Strength", 0.35, -750, -380)
    prev = col
    for k, node in enumerate((gain, shape, dust, fade)):
        m = E(mat, unreal.MaterialExpressionMultiply, -450 + k * 140, -200 + k * 80)
        C(prev, "", m, "A")
        C(node, "", m, "B")
        prev = m
    mel.connect_material_property(prev, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


PHASE = "frac(sin(dot(AP.xy, float2(0.0129898, 0.0078233))) * 43758.5453)"   # per actor, same for all its parts
DRIPS = "float P[2] = {1.9, 2.7}; float2 Cn[2] = {float2(0.40, 0.44), float2(0.61, 0.58)};"


def build_drip(mat, mel):
    """One falling drop on a vertical card (UV.y 0 at the top): falls in the last FALL share of its period, so it lands
    when the ripple material's ring starts (same periods and per-actor phase)."""
    E, C = mel.create_material_expression, mel.connect_material_expressions
    uv = E(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    t = E(mat, unreal.MaterialExpressionTime, -1000, 120)
    ap = E(mat, unreal.MaterialExpressionActorPositionWS, -1000, 240)
    idx = scalar(mat, mel, "DripIndex", 0.0, -1000, 360)
    flip = scalar(mat, mel, "FlipV", 0.0, -1000, 480)
    shape = custom(mat, DRIPS + "int i = (int)round(saturate(IDX));"
                   "float ph = frac(T / P[i] + " + PHASE + " + i * 0.37);"
                   "const float FALL = 0.24; float f = (ph - (1.0 - FALL)) / FALL;"
                   "float v = lerp(UV.y, 1.0 - UV.y, FLIP); float vd = f * f;"
                   "float dy = v - vd; float s = dy < 0.0 ? exp(-pow(dy / 0.10, 2.0)) : exp(-pow(dy / 0.018, 2.0));"
                   "float across = saturate(1.0 - abs(UV.x - 0.5) * 2.0); across *= across;"
                   "return s * across * step(0.0, f) * step(f, 1.0);",
                   ("UV", "T", "AP", "IDX", "FLIP"), -700, 120)
    for pin, node in (("UV", uv), ("T", t), ("AP", ap), ("IDX", idx), ("FLIP", flip)):
        C(node, "", shape, pin)
    col = vector(mat, mel, "Color", (0.62, 0.70, 0.85), -700, -200)
    gain = scalar(mat, mel, "Strength", 1.6, -700, -100)
    m1 = E(mat, unreal.MaterialExpressionMultiply, -400, -100)
    C(col, "", m1, "A")
    C(gain, "", m1, "B")
    m2 = E(mat, unreal.MaterialExpressionMultiply, -250, 0)
    C(m1, "", m2, "A")
    C(shape, "", m2, "B")
    mel.connect_material_property(m2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def sampler_for(tex):
    """the sampler type a texture's compression and sRGB demand (a mismatch fails the material compile)"""
    tc, srgb = tex.get_editor_property("compression_settings"), tex.get_editor_property("srgb")
    T, S = unreal.TextureCompressionSettings, unreal.MaterialSamplerType
    if tc == T.TC_MASKS:
        st = S.SAMPLERTYPE_MASKS
    elif tc in (T.TC_GRAYSCALE, T.TC_ALPHA):
        st = S.SAMPLERTYPE_GRAYSCALE if srgb else S.SAMPLERTYPE_LINEAR_GRAYSCALE
    elif tc == T.TC_NORMALMAP:
        st = S.SAMPLERTYPE_NORMAL
    else:
        st = S.SAMPLERTYPE_COLOR if srgb else S.SAMPLERTYPE_LINEAR_COLOR
    log("sampler", tex.get_name(), tc, srgb, st)
    return st


def build_ripple(mat, mel):
    """Rings on a flat card over the puddle: each drop starts a ring (and a smaller second one) where it lands."""
    E, C = mel.create_material_expression, mel.connect_material_expressions
    uv = E(mat, unreal.MaterialExpressionTextureCoordinate, -1000, 0)
    t = E(mat, unreal.MaterialExpressionTime, -1000, 120)
    ap = E(mat, unreal.MaterialExpressionActorPositionWS, -1000, 240)
    shape = custom(mat, DRIPS + "float sum = 0.0;"
                   "for (int i = 0; i < 2; i++) {"
                   "  float ph = frac(T / P[i] + " + PHASE + " + i * 0.37);"
                   "  const float LIFE = 0.55; float a = ph / LIFE; if (a > 1.0) continue;"
                   "  float r = length(UV - Cn[i]); float k = pow(1.0 - a, 1.6);"
                   "  float r1 = a * 0.12; float r2 = a * 0.07;"
                   "  sum += exp(-pow((r - r1) / 0.007, 2.0)) * k + 0.6 * exp(-pow((r - r2) / 0.006, 2.0)) * k;"
                   "  sum += 2.5 * exp(-r * r / 0.00012) * pow(1.0 - a, 10.0);"
                   "}"
                   "float edge = saturate(1.0 - length(UV - 0.5) * 2.0);"
                   "return sum + SH * saturate((M - 0.35) * 3.0) * edge;", ("UV", "T", "AP", "M", "SH"), -700, 120)
    mask = E(mat, unreal.MaterialExpressionTextureSampleParameter2D, -1000, 360)
    mask.set_editor_property("parameter_name", "PuddleMask")
    tex = unreal.load_asset("/Game/NordicHarbour/Textures/Masks/T_Puddlemap3")
    mask.set_editor_property("texture", tex)
    mask.set_editor_property("sampler_type", sampler_for(tex))
    C(uv, "", mask, "UVs")
    sheen = scalar(mat, mel, "Sheen", 0.1, -1000, 520)
    for pin, node in (("UV", uv), ("T", t), ("AP", ap), ("SH", sheen)):
        C(node, "", shape, pin)
    C(mask, "R", shape, "M")
    col = vector(mat, mel, "Color", (0.55, 0.63, 0.78), -700, -200)
    gain = scalar(mat, mel, "Strength", 0.5, -700, -100)
    m1 = E(mat, unreal.MaterialExpressionMultiply, -400, -100)
    C(col, "", m1, "A")
    C(gain, "", m1, "B")
    m2 = E(mat, unreal.MaterialExpressionMultiply, -250, 0)
    C(m1, "", m2, "A")
    C(shape, "", m2, "B")
    mel.connect_material_property(m2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)


def mi(name, parent_path, scalars=None, vectors=None, textures=None):
    path = HOME + "/" + name
    fresh(path)
    inst = tools().create_asset(name, HOME, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    mel = unreal.MaterialEditingLibrary
    mel.set_material_instance_parent(inst, unreal.load_asset(parent_path))
    for k, v in (scalars or {}).items():
        mel.set_material_instance_scalar_parameter_value(inst, k, v)
    for k, v in (vectors or {}).items():
        mel.set_material_instance_vector_parameter_value(inst, k, unreal.LinearColor(*v))
    for k, v in (textures or {}).items():
        mel.set_material_instance_texture_parameter_value(inst, k, unreal.load_asset(v))
    mel.update_material_instance(inst)
    save(path)
    return inst


# -------------------------------------------------------------------------------------------------------------- sound
def attenuation(spec):
    path = SET_DIR + "/" + spec["name"]
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        tools().create_asset(spec["name"], SET_DIR, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    a = unreal.load_asset(path)
    s = a.get_editor_property("attenuation")
    for k, v in (("attenuate", True), ("spatialize", True),
                 ("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND),
                 ("attenuation_shape", unreal.AttenuationShape.SPHERE),
                 ("attenuation_shape_extents", unreal.Vector(spec["inner"], 0.0, 0.0)),
                 ("falloff_distance", spec["falloff"]), ("d_b_attenuation_at_max", spec["db_at_max"]),
                 ("attenuate_with_lpf", True), ("lpf_radius_min", spec["lpf_min"]), ("lpf_radius_max", spec["lpf_max"]),
                 ("lpf_frequency_at_min", 20000.0), ("lpf_frequency_at_max", spec["lpf_hz_far"]),
                 ("stereo_spread", spec["stereo_spread"]), ("enable_listener_focus", False),
                 ("enable_occlusion", False), ("enable_reverb_send", False)):
        try:
            s.set_editor_property(k, v)
        except Exception as e:
            log("att", k, "failed", e)
    a.set_editor_property("attenuation", s)
    save(path)
    return a


def concurrency(name, count):
    path = SET_DIR + "/" + name
    if not unreal.EditorAssetLibrary.does_asset_exist(path):
        tools().create_asset(name, SET_DIR, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
    c = unreal.load_asset(path)
    st = c.get_editor_property("concurrency")
    st.set_editor_property("max_count", count)
    st.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
    c.set_editor_property("concurrency", st)
    save(path)
    return c


def drip_wave(att, sc):
    task = unreal.AssetImportTask()
    task.filename = AUDIO_DIR + "S_DOM_RoofDrip_Loop.wav"
    task.destination_path = SOUND_DIR
    task.destination_name = "S_DOM_RoofDrip_Loop"
    task.replace_existing = True
    task.automated = True
    task.save = False
    tools().import_asset_tasks([task])
    w = unreal.load_asset(DRIP_WAVE)
    w.set_editor_property("looping", True)
    w.set_editor_property("volume", 0.55)
    w.set_editor_property("sound_class_object", unreal.load_asset(CLASS_AMBIENCE))
    w.set_editor_property("attenuation_settings", att)
    w.set_editor_property("concurrency_set", [sc])
    w.set_editor_property("virtualization_mode", unreal.VirtualizationMode.RESTART)
    save(DRIP_WAVE)
    return w


# ---------------------------------------------------------------------------------------------------------- blueprint
def new_bp(name):
    path = HOME + "/" + name
    fresh(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", unreal.Actor)
    tools().create_asset(name, HOME, unreal.Blueprint, f)
    # a plain root first: else the first added component becomes the root, and the actor transform replaces its pose
    d("component", "add_component", blueprint_path=path, component_class="SceneComponent", component_name="Root")
    return path


def templates(bp_path):
    """name -> component template of a Blueprint's construction-tree components."""
    bp = unreal.load_asset(bp_path)
    sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
    lib = unreal.SubobjectDataBlueprintFunctionLibrary
    res = {}
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        data = lib.get_data(h)
        obj = lib.get_object(data)
        if obj is not None:
            res[str(lib.get_variable_name(data))] = obj
    return res


def quiet(comp):
    """No collision (profile too: a saved BlockAll profile brings collision back), no navigation, no shadow."""
    if isinstance(comp, unreal.PrimitiveComponent):
        comp.set_collision_profile_name("NoCollision")
        for k, v in (("use_default_collision", False), ("can_ever_affect_navigation", False), ("cast_shadow", False),
                     ("generate_overlap_events", False)):
            try:
                comp.set_editor_property(k, v)
            except Exception:
                pass
        comp.set_collision_enabled(unreal.CollisionEnabled.NO_COLLISION)


def place(comp, loc=(0, 0, 0), rot=(0, 0, 0), scale=(1, 1, 1)):
    """rot = (pitch, yaw, roll) in degrees"""
    comp.set_editor_property("relative_location", unreal.Vector(*loc))
    comp.set_editor_property("relative_rotation", unreal.Rotator(rot[2], rot[0], rot[1]))
    comp.set_editor_property("relative_scale3d", unreal.Vector(*scale))


def add_vars(bp, rows, category):
    for name, typ, default, tip in rows:
        d("blueprint", "add_variable", blueprint_path=bp, variable_name=name, variable_type=typ, default_value=default,
          instance_editable=True, category=category, tooltip=tip)


def compile_save(bp):
    r = d("asset_management", "compile_blueprint", blueprint_path=bp)
    log("compile", bp.split("/")[-1], json.dumps(r)[:900])
    save(bp)


def light_common(comp, intensity, radius, colour):
    comp.set_editor_property("intensity_units", unreal.LightUnits.UNITLESS)
    comp.set_editor_property("intensity", intensity)
    comp.set_editor_property("attenuation_radius", radius)
    comp.set_editor_property("light_color", unreal.Color(r=int(colour[0] * 255), g=int(colour[1] * 255),
                                                          b=int(colour[2] * 255), a=255))
    comp.set_editor_property("cast_shadows", False)
    comp.set_editor_property("affect_translucent_lighting", False)
    comp.set_editor_property("indirect_lighting_intensity", 0.0)
    comp.set_editor_property("volumetric_scattering_intensity", 0.0)
    comp.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)


# ---- A searchlight
SEARCH_VARS = [
    ("BeamLength", "float", "130000.0", "Length of the beam cone (cm)"),
    ("BeamEndRadius", "float", "2600.0", "Radius of the cone at its far end (cm)"),
    ("LightIntensity", "float", "9.0", "Spot light brightness (unitless, no inverse-square falloff)"),
    ("LightConeAngle", "float", "1.6", "Spot light outer cone half-angle (deg); inner = 55 %"),
    ("SweepCenterYaw", "float", "0.0", "Middle of the sweep, relative to the actor's +X (deg)"),
    ("SweepYawAmp", "float", "28.0", "How far the beam swings left and right (deg)"),
    ("SweepPeriod", "float", "75.0", "Seconds for one swing there and back"),
    ("SkyPitchLow", "float", "14.0", "Lowest sky angle above the horizon (deg)"),
    ("SkyPitchHigh", "float", "42.0", "Highest sky angle above the horizon (deg)"),
    ("DipPitch", "float", "-4.0", "Angle of a dip across the ruin (deg below the horizon)"),
    ("DipEvery", "float", "55.0", "Seconds from one dip to the next"),
    ("DipLength", "float", "16.0", "Seconds a dip lasts (eases in and out)"),
    ("Phase", "float", "0.0", "Time offset of this light (random at BeginPlay unless PreviewDip)"),
    ("PreviewDip", "bool", "false", "Hold the beam in a dip at PreviewYaw (pictures, placement)"),
    ("PreviewYaw", "float", "0.0", "Yaw of the held dip (deg)"),
    ("BeamShadows", "bool", "false", "Let the spot light cast shadows (costly on a moving light this long)"),
]


def build_searchlight():
    bp = new_bp("BP_DOM_Searchlight")
    d("component", "add_component", blueprint_path=bp, component_class="SceneComponent", component_name="Pivot",
      attach_to="Root")
    d("component", "add_component", blueprint_path=bp, component_class="StaticMeshComponent", component_name="Beam",
      attach_to="Pivot")
    d("component", "add_component", blueprint_path=bp, component_class="SpotLightComponent", component_name="BeamLight",
      attach_to="Pivot")
    add_vars(bp, SEARCH_VARS, "Searchlight")
    # pose of the pivot at time T (seconds): sweep in yaw, sky pitch drifting, eased dips across the ruin
    d("blueprint", "synthesize_graph", blueprint=bp, function="ApplyPose", inputs=[{"name": "T", "type": "float"}], body=[
        {"op": "branch", "condition": "=$PreviewDip", "then": [
            {"op": "call", "func": "KismetMathLibrary.MakeRotator", "as": "R0",
             "args": {"Roll": "0.0", "Pitch": "$DipPitch", "Yaw": "$PreviewYaw"}},
            {"op": "call", "func": "K2_SetRelativeRotation", "target": "$Pivot",
             "args": {"NewRotation": "$R0", "bSweep": "false", "bTeleport": "true"}},
            {"op": "return"}]},
        {"op": "call", "func": "KismetMathLibrary.MakeRotator", "as": "R",
         "args": {"Roll": "0.0",
                  "Pitch": "=lerp(lerp($SkyPitchLow, $SkyPitchHigh, 0.5 + 0.5 * sin(6.2832 * ($T + $Phase) / ($SweepPeriod * 0.61) + 1.3)), $DipPitch, square(sin(pi() * clamp(fmod($T + $Phase, $DipEvery) / $DipLength, 0.0, 1.0))))",
                  "Yaw": "=$SweepCenterYaw + $SweepYawAmp * sin(6.2832 * ($T + $Phase) / $SweepPeriod) + 0.22 * $SweepYawAmp * sin(6.2832 * ($T + $Phase) / ($SweepPeriod * 0.37))"}},
        {"op": "call", "func": "K2_SetRelativeRotation", "target": "$Pivot",
         "args": {"NewRotation": "$R", "bSweep": "false", "bTeleport": "true"}},
    ])
    d("blueprint", "synthesize_graph", blueprint=bp, function="UpdatePose", body=[
        {"op": "call", "func": "GetGameTimeSinceCreation", "as": "Now"},
        {"op": "call", "func": "ApplyPose", "args": {"T": "$Now"}}])
    # construction: cone from the lamp (pivot) out along +X, light cone and brightness from the variables
    d("blueprint", "synthesize_graph", blueprint=bp, function="UserConstructionScript", body=[
        {"op": "call", "func": "KismetMathLibrary.MakeVector", "as": "BL", "args": {"X": "=$BeamLength * 0.5", "Y": "0.0", "Z": "0.0"}},
        {"op": "call", "func": "KismetMathLibrary.MakeRotator", "as": "BR", "args": {"Roll": "0.0", "Pitch": "90.0", "Yaw": "0.0"}},
        {"op": "call", "func": "K2_SetRelativeLocationAndRotation", "target": "$Beam",
         "args": {"NewLocation": "$BL", "NewRotation": "$BR", "bSweep": "false", "bTeleport": "true"}},
        {"op": "call", "func": "KismetMathLibrary.MakeVector", "as": "BS",
         "args": {"X": "=$BeamEndRadius / 50.0", "Y": "=$BeamEndRadius / 50.0", "Z": "=$BeamLength / 100.0"}},
        {"op": "call", "func": "SetRelativeScale3D", "target": "$Beam", "args": {"NewScale3D": "$BS"}},
        {"op": "call", "func": "SetIntensity", "target": "$BeamLight", "args": {"NewIntensity": "$LightIntensity"}},
        {"op": "call", "func": "SetOuterConeAngle", "target": "$BeamLight", "args": {"NewOuterConeAngle": "$LightConeAngle"}},
        {"op": "call", "func": "SetInnerConeAngle", "target": "$BeamLight", "args": {"NewInnerConeAngle": "=$LightConeAngle * 0.55"}},
        {"op": "call", "func": "SetAttenuationRadius", "target": "$BeamLight", "args": {"NewRadius": "=$BeamLength * 1.1"}},
        {"op": "call", "func": "SetCastShadows", "target": "$BeamLight", "args": {"bNewValue": "$BeamShadows"}},
        {"op": "call", "func": "ApplyPose", "args": {"T": "0.0"}},
    ])
    d("blueprint", "synthesize_graph", blueprint=bp, function="EventGraph", body=[
        {"op": "event", "name": "ReceiveBeginPlay", "body": [
            {"op": "branch", "condition": "=!$PreviewDip", "then": [
                {"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "600.0"}, "as": "R"},
                {"op": "set_var", "var": "Phase", "value": "$R"}]},
            {"op": "call", "func": "UpdatePose"},
            {"op": "timer", "function": "UpdatePose", "time": "0.033", "looping": True},
        ]}])
    t = templates(bp)
    beam, light = t.get("Beam"), t.get("BeamLight")
    beam.set_editor_property("static_mesh", unreal.load_asset("/Engine/BasicShapes/Cone"))
    beam.set_material(0, unreal.load_asset(HOME + "/M_DOM_SearchBeam"))
    quiet(beam)
    beam.set_editor_property("receives_decals", False)
    beam.set_editor_property("translucency_sort_priority", 2)
    beam.set_editor_property("bounds_scale", 1.0)
    light_common(light, 9.0, 140000.0, (0.80, 0.86, 1.0))
    light.set_editor_property("use_inverse_squared_falloff", False)
    light.set_editor_property("light_falloff_exponent", 0.6)
    light.set_editor_property("outer_cone_angle", 1.6)
    light.set_editor_property("inner_cone_angle", 0.9)
    light.set_editor_property("specular_scale", 0.4)
    t["Pivot"].set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    beam.set_editor_property("mobility", unreal.ComponentMobility.MOVABLE)
    compile_save(bp)


# ---- B pew fire
# (mesh, centre of the pew in the heap (cm), (pitch, yaw, roll), scale): the Dom pew pivot is at one end (x -10..510,
# y +-164, z -50..237), so each piece is placed by its centre and sunk into the floor a little
PEW_CENTRE = (250.0, 0.0, 90.0)
PEWS = (("Ritual/SM_Dom_Pew_B", (-90.0, -60.0, 20.0), (4.0, 18.0, 10.0), 0.82),
        ("Ritual/SM_Dom_Pew_A", (60.0, 110.0, 70.0), (-8.0, -38.0, -64.0), 0.80),
        ("Ritual/SM_Dom_Pew_B", (40.0, -150.0, -5.0), (-15.0, 76.0, 4.0), 0.78))
FIRE_VARS = [
    ("FlickerPhase", "int", "0", "Which of the 6 Ger_Berlin flame light functions (0-5): neighbours should differ"),
    ("FireIntensity", "float", "30.0", "Fire light brightness (unitless)"),
    ("FireRadius", "float", "1400.0", "Fire light reach (cm)"),
    ("CrackleVolume", "float", "0.7", "Volume of the crackle loop"),
]


def pew_location(mesh, centre, rot, scale):
    b = mesh.get_bounding_box()
    mid = unreal.Vector((b.min.x + b.max.x) * 0.5, (b.min.y + b.max.y) * 0.5, b.min.z + (b.max.z - b.min.z) * 0.35)
    log("pew", mesh.get_name(), b.min, b.max)
    tr = unreal.Transform(unreal.Vector(0, 0, 0), unreal.Rotator(rot[2], rot[0], rot[1]), unreal.Vector(scale, scale, scale))
    off = unreal.MathLibrary.transform_location(tr, mid)
    return (centre[0] - off.x, centre[1] - off.y, centre[2] - off.z)


def build_pewfire():
    mel = unreal.MaterialEditingLibrary
    wall = unreal.load_asset("/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Wall")
    log("ruin wall params", mel.get_scalar_parameter_names(wall), mel.get_vector_parameter_names(wall),
        mel.get_texture_parameter_names(wall))
    att = attenuation(FIRE_ATT)
    sc = concurrency("SC_DOM_PewFire", 2)
    charred = mi("MI_DOM_PewCharred", "/Game/RTS_Survival/Blueprints/Environment/Berlin/RuinKit/Materials/MI_BerlinRuin_Wall",
                 scalars={"RuinSootAmountFallback": 1.0, "RuinSootStrength": 1.0, "RuinSootBreakup": 0.3,
                          "RuinDustStrength": 0.0, "RuinPlasterLoss": 1.0})
    bp = new_bp("BP_DOM_PewFire")
    names = []
    for k, _p in enumerate(PEWS):
        names.append("Pew%d" % k)
        d("component", "add_component", blueprint_path=bp, component_class="StaticMeshComponent", component_name=names[-1],
          attach_to="Root")
    for cls, name in (("DecalComponent", "Embers"), ("NiagaraComponent", "Fire"), ("PointLightComponent", "FireLight"),
                      ("AudioComponent", "Crackle")):
        d("component", "add_component", blueprint_path=bp, component_class=cls, component_name=name, attach_to="Root")
    add_vars(bp, FIRE_VARS, "Pew fire")
    flames = [ATM + "MI_LF_BerlinAtmo_Flame_%d" % i for i in range(6)]
    d("blueprint", "add_variable", blueprint_path=bp, variable_name="FlameFunctions", variable_type="MaterialInterface",
      is_array=True, instance_editable=False, category="Pew fire", tooltip="Ger_Berlin flame light functions, by phase")
    d("blueprint", "synthesize_graph", blueprint=bp, function="UserConstructionScript", body=[
        {"op": "array_length", "array": "$FlameFunctions", "as": "N"},
        {"op": "branch", "condition": "=$N > 0", "then": [
            {"op": "array_get", "array": "$FlameFunctions", "index": "=abs($FlickerPhase) % $N", "as": "F"},
            {"op": "call", "func": "SetLightFunctionMaterial", "target": "$FireLight", "args": {"NewLightFunctionMaterial": "$F"}}]},
        {"op": "call", "func": "SetIntensity", "target": "$FireLight", "args": {"NewIntensity": "$FireIntensity"}},
        {"op": "call", "func": "SetAttenuationRadius", "target": "$FireLight", "args": {"NewRadius": "$FireRadius"}},
        {"op": "call", "func": "SetVolumeMultiplier", "target": "$Crackle", "args": {"NewVolumeMultiplier": "$CrackleVolume"}},
    ])
    d("blueprint", "synthesize_graph", blueprint=bp, function="EventGraph", body=[
        {"op": "event", "name": "ReceiveBeginPlay", "body": [
            {"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "17.0"}, "as": "S"},
            {"op": "call", "func": "Play", "target": "$Crackle", "args": {"StartTime": "$S"}}]}])
    t = templates(bp)
    for name, (mesh, centre, rot, scale) in zip(names, PEWS):
        c = t[name]
        pew = unreal.load_asset(DOM + mesh)
        c.set_editor_property("static_mesh", pew)
        place(c, pew_location(pew, centre, rot, scale), rot, (scale, scale, scale))
        quiet(c)
        c.set_editor_property("cast_shadow", True)            # a heap throws its own shadow in the fire light
    emb = t["Embers"]
    emb.set_editor_property("decal_material", unreal.load_asset(
        "/Game/Crater_Decals/Decals/Scorched_Embers/MI_Decal_Crater_Embers_Scattered_01"))
    emb.set_editor_property("decal_size", unreal.Vector(80.0, 330.0, 330.0))
    place(emb, (0, 0, 10), (-90.0, 0.0, 0.0))
    fire = t["Fire"]
    fire.set_editor_property("asset", unreal.load_asset(ATM + "NS_BerlinAtmo_Fire_Ruin"))
    place(fire, (0, 0, 40), (0, 0, 0), (0.65, 0.65, 0.65))
    quiet(fire)
    light = t["FireLight"]
    light_common(light, 30.0, 1400.0, (1.0, 0.50, 0.17))
    light.set_editor_property("source_radius", 45.0)
    light.set_editor_property("use_inverse_squared_falloff", False)
    light.set_editor_property("light_falloff_exponent", 2.4)
    light.set_editor_property("specular_scale", 0.3)
    light.set_editor_property("disabled_brightness", 0.5)
    place(light, (0, 0, 230))
    au = t["Crackle"]
    au.set_editor_property("sound", unreal.load_asset(FIRE_WAVE))
    au.set_editor_property("auto_activate", False)
    au.set_editor_property("override_attenuation", False)
    au.set_editor_property("attenuation_settings", att)
    try:
        au.set_editor_property("concurrency_set", [sc])
    except Exception as e:
        log("crackle concurrency_set", e)
    au.set_editor_property("volume_multiplier", 0.7)
    place(au, (0, 0, 120))
    compile_save(bp)
    cdo = unreal.get_default_object(unreal.load_object(None, bp + ".BP_DOM_PewFire_C"))
    cdo.set_editor_property("FlameFunctions", [unreal.load_asset(f) for f in flames])
    save(bp)


# ---- D roof drip
DRIP_VARS = [
    ("DripHeight", "float", "800.0", "Height the drops fall from (the broken wall crown above, cm)"),
    ("DripVolume", "float", "1.0", "Volume of the drip loop"),
]
# where the two drops land in the ripple card (UV, as in the materials) -> local cm on a 240 cm card
RIPPLE_SIZE = 360.0


def build_drip_bp():
    att = attenuation(DRIP_ATT)
    sc = concurrency("SC_DOM_RoofDrip", 2)
    wave = drip_wave(att, sc)
    puddle = mi("MI_DOM_Puddle", "/Game/NordicHarbour/Materials/Puddles/M_Puddle_Inst",
                vectors={"PuddleColor": (0.035, 0.040, 0.050, 1.0)},
                textures={"Puddle Map": "/Game/NordicHarbour/Textures/Masks/T_Puddlemap3"})
    drips = [mi("MI_DOM_Drip_%d" % i, HOME + "/M_DOM_Drip", scalars={"DripIndex": float(i)}) for i in range(2)]
    bp = new_bp("BP_DOM_RoofDrip")
    for cls, name in (("DecalComponent", "Puddle"), ("StaticMeshComponent", "Ripples"), ("StaticMeshComponent", "Drop0"),
                      ("StaticMeshComponent", "Drop1"), ("AudioComponent", "DripSound")):
        d("component", "add_component", blueprint_path=bp, component_class=cls, component_name=name, attach_to="Root")
    add_vars(bp, DRIP_VARS, "Roof drip")
    centres = ((0.40, 0.44), (0.61, 0.58))
    body = []
    for i, (u, v) in enumerate(centres):
        x, y = (v - 0.5) * RIPPLE_SIZE, (u - 0.5) * RIPPLE_SIZE
        body += [
            {"op": "call", "func": "KismetMathLibrary.MakeVector", "as": "L%d" % i,
             "args": {"X": "%.1f" % -x, "Y": "%.1f" % y, "Z": "=$DripHeight * 0.5"}},
            {"op": "call", "func": "K2_SetRelativeLocation", "target": "$Drop%d" % i,
             "args": {"NewLocation": "$L%d" % i, "bSweep": "false", "bTeleport": "true"}},
            {"op": "call", "func": "KismetMathLibrary.MakeVector", "as": "S%d" % i,
             "args": {"X": "0.07", "Y": "=$DripHeight / 100.0", "Z": "1.0"}},
            {"op": "call", "func": "SetRelativeScale3D", "target": "$Drop%d" % i, "args": {"NewScale3D": "$S%d" % i}}]
    body.append({"op": "call", "func": "SetVolumeMultiplier", "target": "$DripSound", "args": {"NewVolumeMultiplier": "$DripVolume"}})
    d("blueprint", "synthesize_graph", blueprint=bp, function="UserConstructionScript", body=body)
    d("blueprint", "synthesize_graph", blueprint=bp, function="EventGraph", body=[
        {"op": "event", "name": "ReceiveBeginPlay", "body": [
            {"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "23.0"}, "as": "S"},
            {"op": "call", "func": "Play", "target": "$DripSound", "args": {"StartTime": "$S"}}]}])
    t = templates(bp)
    p = t["Puddle"]
    p.set_editor_property("decal_material", puddle)
    p.set_editor_property("decal_size", unreal.Vector(40.0, RIPPLE_SIZE * 0.5, RIPPLE_SIZE * 0.5))
    place(p, (0, 0, 5), (-90.0, 0.0, 0.0))
    r = t["Ripples"]
    r.set_editor_property("static_mesh", unreal.load_asset("/Engine/BasicShapes/Plane"))
    r.set_material(0, unreal.load_asset(HOME + "/M_DOM_Ripple"))
    place(r, (0, 0, 4), (0, 0, 0), (RIPPLE_SIZE / 100.0, RIPPLE_SIZE / 100.0, 1.0))
    quiet(r)
    r.set_editor_property("receives_decals", False)
    for i in range(2):
        c = t["Drop%d" % i]
        c.set_editor_property("static_mesh", unreal.load_asset("/Engine/BasicShapes/Plane"))
        c.set_material(0, drips[i])
        # the plane lies in XY: roll 90 stands it up (local Y = up, the material's UV.y), yaw 90 turns it into the YZ
        # plane, so it faces the camera (which looks north, +X)
        place(c, (0, 0, 450), (0.0, 90.0, 90.0), (0.07, 9.0, 1.0))
        quiet(c)
        c.set_editor_property("receives_decals", False)
    a = t["DripSound"]
    a.set_editor_property("sound", wave)
    a.set_editor_property("auto_activate", False)
    place(a, (0, 0, 150))
    compile_save(bp)


try:
    unreal.EditorAssetLibrary.make_directory(HOME)
    if "searchlight" in ONLY:
        new_material("M_DOM_SearchBeam", unreal.BlendMode.BLEND_ADDITIVE, build_beam)
        build_searchlight()
    if "pewfire" in ONLY:
        build_pewfire()
    if "drip" in ONLY:
        new_material("M_DOM_Drip", unreal.BlendMode.BLEND_ADDITIVE, build_drip)
        new_material("M_DOM_Ripple", unreal.BlendMode.BLEND_ADDITIVE, build_ripple)
        build_drip_bp()
except Exception:
    import traceback
    log("EXCEPTION", traceback.format_exc())
open(LOG, "w", encoding="utf-8").write("\n".join(out))
