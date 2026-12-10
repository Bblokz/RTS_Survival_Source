"""SK_Domruine wind breach (owner pick 2026-12-09, "A Wind breach"): the gale pours through a tall tower window and
blows ash dust east across the floor, with the Strong Gale sound that is only heard near the window.

Headless build (no map is touched):
    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
        -nullrhi -unattended -NoSound -DisablePlugins=Fab

Builds and saves only new assets:
    Sounds/Ambience/Horror/S_DOM_WindBreach_Loop        seamless loop (dom_wind_loop.py), looping, ambience class
    Sounds/Settings/Ambience/Att_DOM_WindBreach         tight attenuation (see ATT)
    Sounds/Settings/Ambience/SC_DOM_WindBreach          at most 2 at a time
    Blueprints/Environment/Berlin/Dom/Wind/BP_DOM_WindBreach

The BP: actor origin = floor at the inner face of the window wall, local +X = the way the wind blows (into the room).
Three spline dust streams (sand-storm pack NS_SplineDust, tinted to ash): from the upper glass, from the lower glass,
and a low floor streak. Every 0.1 s their spawn and alpha follow the loudness of the sound (gust envelope from the
loop), so the dust gusts when the gale gusts. The sound starts at a random point of the loop.
"""
import json
import os

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
AUDIO_DIR = ROOT + "Saved/SkirmishMaps/Domruine/audio/"
LOG = ROOT + "Saved/SkirmishMaps/Domruine/wind/build.txt"
SOUND_DIR = "/Game/RTS_Survival/Sounds/Ambience/Horror"
WAVE = SOUND_DIR + "/S_DOM_WindBreach_Loop"
SET_DIR = "/Game/RTS_Survival/Sounds/Settings/Ambience"
ATT_PATH = SET_DIR + "/Att_DOM_WindBreach"
SC_PATH = SET_DIR + "/SC_DOM_WindBreach"
BP_DIR = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Dom/Wind"
BP = BP_DIR + "/BP_DOM_WindBreach"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
NS = "/Game/DustAndSandStorm/SandStorm/Niagara/NS_SplineDust"

# Distance is measured from the ground ear, 6-15 m above the point the camera looks at (RTSAudioMixSubsystem).
# Natural Sound falls linearly in dB over the falloff: 0 dB to 12 m, -7 dB at 20 m, -16 dB at 30 m, -25 dB at 40 m,
# cut at 45 m (from -30 dB). Muffled with distance (LPF). The wave plays at 0.45 volume (-7 dB) on top.
ATT = dict(inner=1200.0, falloff=3300.0, db_at_max=-30.0, lpf_min=1500.0, lpf_max=4500.0, lpf_hz_far=2500.0,
           stereo_spread=500.0, non_spatial_start=900.0, non_spatial_end=300.0)
VOLUME = 0.45
ENV_STEP = 0.2                      # seconds between envelope points kept in the BP

# streams: (name, share of the rates, spline points in local cm; +Y local = world south when yaw 90, so the north
# drift of the map's wind is -Y)
STREAMS = (
    ("High", 1.0, [(-80, 0, 1550), (350, -20, 1280), (900, -60, 720), (1500, -120, 260), (2400, -260, 110),
                   (3400, -420, 90)]),
    ("Low", 0.7, [(-80, 70, 820), (400, 90, 520), (1000, 60, 200), (1900, -40, 90), (2800, -180, 70)]),
    ("Floor", 0.55, [(300, 190, 40), (1200, 130, 45), (2200, -60, 50), (3200, -300, 55), (4000, -520, 60)]),
)
BOUNDS = ((-400.0, -1400.0, -300.0), (4600.0, 1400.0, 2200.0))

VARS = [  # name, type, default, tooltip
    ("DustColorDark", "LinearColor", "(R=0.30,G=0.32,B=0.36,A=1.0)", "Darkest colour of the dust (moonlit grey)"),
    ("DustColorLight", "LinearColor", "(R=0.60,G=0.62,B=0.66,A=1.0)", "Lightest colour of the dust (moonlit grey)"),
    ("GrainRate", "float", "3500.0", "Grains per second of the main stream at a full gust"),
    ("SmokeRate", "float", "50.0", "Dust puffs per second of the main stream at a full gust"),
    ("DustAlpha", "float", "0.45", "Grain opacity at a full gust"),
    ("GrainSize", "float", "1.0", "Grain size scale"),
    ("SmokeSize", "float", "1.0", "Dust puff size scale"),
    ("DustNoise", "float", "0.5", "Pack SandNoise"),
    ("DustNoiseScale", "float", "1000.0", "Pack SandNoiseScale"),
    ("DustContrast", "float", "1.0", "Pack Contrast"),
    ("DustEmissive", "float", "0.7", "Pack Emessive: a little lifts the dust out of the night (0 = invisible at night, 3 = glowing)"),
    ("GustFloor", "float", "0.3", "Share of the dust left in the calmest moment of the sound"),
    ("GustStep", "float", str(ENV_STEP), "Seconds between two GustEnvelope points"),
    ("LoopSeconds", "float", "96.5", "Length of S_DOM_WindBreach_Loop"),
]

out = []


def log(*a):
    out.append(" ".join(str(x) for x in a))
    unreal.log("[wind] " + out[-1])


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


def build_wave():
    task = unreal.AssetImportTask()
    task.filename = AUDIO_DIR + "S_DOM_WindBreach_Loop.wav"
    task.destination_path = SOUND_DIR
    task.destination_name = "S_DOM_WindBreach_Loop"
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    w = unreal.load_asset(WAVE)
    ref = unreal.load_asset(SOUND_DIR + "/Horror_Ambient_Long")
    for p in ("loading_behavior", "compression_quality"):
        try:
            w.set_editor_property(p, ref.get_editor_property(p))
        except Exception as e:
            log("copy", p, "failed", e)
    w.set_editor_property("looping", True)
    w.set_editor_property("volume", VOLUME)
    w.set_editor_property("sound_class_object", unreal.load_asset(CLASS_AMBIENCE))
    w.set_editor_property("attenuation_settings", unreal.load_asset(ATT_PATH))
    w.set_editor_property("concurrency_set", [unreal.load_asset(SC_PATH)])
    # keeps time while out of earshot, so the dust gusts stay on the sound's gusts (2 voices at most)
    w.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
    log("wave", w.get_editor_property("duration"), "s, looping", w.get_editor_property("looping"))
    save(WAVE)


def build_attenuation():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if not unreal.EditorAssetLibrary.does_asset_exist(ATT_PATH):
        tools.create_asset("Att_DOM_WindBreach", SET_DIR, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
    a = unreal.load_asset(ATT_PATH)
    s = a.get_editor_property("attenuation")
    for k, v in (("attenuate", True), ("spatialize", True),
                 ("distance_algorithm", unreal.AttenuationDistanceModel.NATURAL_SOUND),
                 ("attenuation_shape", unreal.AttenuationShape.SPHERE),
                 ("attenuation_shape_extents", unreal.Vector(ATT["inner"], 0.0, 0.0)),
                 ("falloff_distance", ATT["falloff"]), ("d_b_attenuation_at_max", ATT["db_at_max"]),
                 ("attenuate_with_lpf", True), ("lpf_radius_min", ATT["lpf_min"]), ("lpf_radius_max", ATT["lpf_max"]),
                 ("lpf_frequency_at_min", 20000.0), ("lpf_frequency_at_max", ATT["lpf_hz_far"]),
                 ("stereo_spread", ATT["stereo_spread"]),
                 ("non_spatialized_radius_start", ATT["non_spatial_start"]),
                 ("non_spatialized_radius_end", ATT["non_spatial_end"]),
                 ("enable_listener_focus", False), ("enable_occlusion", False), ("enable_reverb_send", False)):
        try:
            s.set_editor_property(k, v)
        except Exception as e:
            log("att", k, "failed", e)
    a.set_editor_property("attenuation", s)
    s = a.get_editor_property("attenuation")
    log("att", s.get_editor_property("attenuation_shape_extents").x, s.get_editor_property("falloff_distance"),
        s.get_editor_property("d_b_attenuation_at_max"), s.get_editor_property("distance_algorithm"))
    save(ATT_PATH)


def build_concurrency():
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    if not unreal.EditorAssetLibrary.does_asset_exist(SC_PATH):
        tools.create_asset("SC_DOM_WindBreach", SET_DIR, unreal.SoundConcurrency, unreal.SoundConcurrencyFactory())
    c = unreal.load_asset(SC_PATH)
    st = c.get_editor_property("concurrency")
    st.set_editor_property("max_count", 2)
    st.set_editor_property("resolution_rule", unreal.MaxConcurrentResolutionRule.STOP_FARTHEST_THEN_OLDEST)
    c.set_editor_property("concurrency", st)
    save(SC_PATH)


def envelope():
    j = json.load(open(AUDIO_DIR + "S_DOM_WindBreach_Loop_env.json"))
    k = int(round(ENV_STEP / j["step"]))
    env = j["env"][::k]
    return env, j["duration"]


def build_bp():
    fresh(BP)
    unreal.EditorAssetLibrary.make_directory(BP_DIR)
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", unreal.Actor)
    tools.create_asset("BP_DOM_WindBreach", BP_DIR, unreal.Blueprint, f)

    d("component", "add_component", blueprint_path=BP, component_class="AudioComponent", component_name="WindAudio")
    for name, _share, pts in STREAMS:
        d("spline", "add_spline_component", blueprint_path=BP, component_name="Spline" + name)
        d("spline", "set_spline_points", blueprint_path=BP, component_name="Spline" + name,
          points=[list(map(float, p)) for p in pts])
        d("component", "add_component", blueprint_path=BP, component_class="NiagaraComponent", component_name="Dust" + name)
    env, dur = envelope()
    for name, typ, default, tip in VARS:
        d("blueprint", "add_variable", blueprint_path=BP, variable_name=name, variable_type=typ, default_value=default,
          instance_editable=True, category="Wind", tooltip=tip)
    d("blueprint", "add_variable", blueprint_path=BP, variable_name="GustEnvelope", variable_type="float", is_array=True,
      instance_editable=False, category="Wind",
      tooltip="Loudness of the loop (0..1) every GustStep seconds, from dom_wind_loop.py")
    d("blueprint", "add_variable", blueprint_path=BP, variable_name="PlayOffset", variable_type="float",
      default_value="0.0", category="Wind", tooltip="Where in the loop this actor's sound started")

    # GustAt(Seconds): envelope of the loop at that time, lifted to GustFloor..1
    d("blueprint", "synthesize_graph", blueprint=BP, function="GustAt",
      inputs=[{"name": "Seconds", "type": "float"}], outputs=[{"name": "Gust", "type": "float"}],
      body=[
          {"op": "array_length", "array": "$GustEnvelope", "as": "N"},
          {"op": "branch", "condition": "=$N < 2", "then": [{"op": "return", "values": {"Gust": "1.0"}}]},
          {"op": "set_var", "var": "Gust", "value": "=fmod($Seconds, $LoopSeconds) / $GustStep"},
          {"op": "array_get", "array": "$GustEnvelope", "index": "=trunc($Gust) % $N", "as": "A"},
          {"op": "array_get", "array": "$GustEnvelope", "index": "=(trunc($Gust) + 1) % $N", "as": "B"},
          {"op": "return", "values": {"Gust": "=lerp($GustFloor, 1.0, lerp($A, $B, frac($Gust)))"}},
      ])
    # ApplyStream(Comp, Share, Gust): look + gust-scaled rates of one pack stream
    calls = []
    for var, value in (("Color Maximum", "$DustColorDark"), ("Color Minimum", "$DustColorLight")):
        calls.append({"op": "call", "func": "SetVariableLinearColor", "target": "$Comp",
                      "args": {"InVariableName": var, "InValue": value}})
    for var, value in (("Contrast", "$DustContrast"), ("Emessive", "$DustEmissive"), ("SandNoise", "$DustNoise"),
                       ("SandNoiseScale", "$DustNoiseScale"), ("ParticleSizeScale", "$GrainSize"),
                       ("SmokeSizeScale", "$SmokeSize"), ("particleAlpha", "=$DustAlpha * (0.55 + 0.45 * $Gust)"),
                       ("Particle_SpawnRate", "=$GrainRate * $Share * $Gust"),
                       ("Smoke_SpawnRate", "=$SmokeRate * $Share * $Gust")):
        calls.append({"op": "call", "func": "SetVariableFloat", "target": "$Comp",
                      "args": {"InVariableName": var, "InValue": value}})
    d("blueprint", "synthesize_graph", blueprint=BP, function="ApplyStream",
      inputs=[{"name": "Comp", "type": "NiagaraComponent"}, {"name": "Share", "type": "float"},
              {"name": "Gust", "type": "float"}], body=calls)
    d("blueprint", "synthesize_graph", blueprint=BP, function="ApplyAll", inputs=[{"name": "Gust", "type": "float"}],
      body=[{"op": "call", "func": "ApplyStream", "args": {"Comp": "$Dust" + n, "Share": str(s), "Gust": "$Gust"}}
            for n, s, _p in STREAMS])
    d("blueprint", "synthesize_graph", blueprint=BP, function="UpdateGust",
      body=[{"op": "call", "func": "GetGameTimeSinceCreation", "as": "T"},
            {"op": "call", "func": "GustAt", "args": {"Seconds": "=$T + $PlayOffset"}, "as": "G"},
            {"op": "call", "func": "ApplyAll", "args": {"Gust": "$G"}}])
    # construction: each stream follows its own spline, bounds cover the whole stream (the pack's are +-10 m)
    body = []
    for n, _s, _p in STREAMS:
        body.append({"op": "call", "func": "SetVariableObject", "target": "$Dust" + n,
                     "args": {"InVariableName": "Spline", "Object": "$Spline" + n}})
        body.append({"op": "call", "func": "KismetMathLibrary.MakeBox", "as": "Box" + n,
                     "args": {"Min": "(X=%s,Y=%s,Z=%s)" % BOUNDS[0], "Max": "(X=%s,Y=%s,Z=%s)" % BOUNDS[1]}})
        body.append({"op": "call", "func": "SetSystemFixedBounds", "target": "$Dust" + n,
                     "args": {"LocalBounds": "$Box" + n}})
    body.append({"op": "call", "func": "ApplyAll", "args": {"Gust": "1.0"}})
    d("blueprint", "synthesize_graph", blueprint=BP, function="UserConstructionScript", body=body)
    d("blueprint", "synthesize_graph", blueprint=BP, function="EventGraph", body=[
        {"op": "event", "name": "ReceiveBeginPlay", "body": [
            {"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "$LoopSeconds"},
             "as": "R"},
            {"op": "set_var", "var": "PlayOffset", "value": "$R"},
            {"op": "call", "func": "Play", "target": "$WindAudio", "args": {"StartTime": "$PlayOffset"}},
            {"op": "call", "func": "UpdateGust"},
            {"op": "timer", "function": "UpdateGust", "time": "0.1", "looping": True},
        ]}])

    # component templates
    for k, v in (("Sound", WAVE), ("bAutoActivate", "false")):
        d("component", "edit_component_property", blueprint_path=BP, component_name="WindAudio", property_name=k, value=v)
    d("component", "set_component_transform", blueprint_path=BP, component_name="WindAudio", location=[0.0, 0.0, 1150.0])
    for n, _s, _p in STREAMS:
        d("component", "edit_component_property", blueprint_path=BP, component_name="Dust" + n, property_name="Asset",
          value=NS)
        d("component", "set_component_cast_shadows", blueprint_path=BP, component_name="Dust" + n, cast_shadow=False)
    r = d("asset_management", "compile_blueprint", blueprint_path=BP)
    log("compile", json.dumps(r)[:1500])
    # array default after compile (add_variable drops array defaults)
    cdo = unreal.get_default_object(unreal.load_object(None, BP + ".BP_DOM_WindBreach_C"))
    cdo.set_editor_property("GustEnvelope", [float(v) for v in env])
    cdo.set_editor_property("LoopSeconds", float(dur))
    log("envelope", len(env), "points, loop", dur)
    save(BP)


try:
    build_concurrency()
    build_attenuation()
    build_wave()
    build_bp()
except Exception as e:
    import traceback
    log("EXCEPTION", traceback.format_exc())
open(LOG, "w", encoding="utf-8").write("\n".join(out))
