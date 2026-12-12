"""SK_Greenhouse ambience assets (owner 2026-12-12: "implement all of these and reuse the attenuation settings that are
also used on the cathedral map"). Headless, touches no map:
    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
        -nullrhi -unattended -NoSound -DisablePlugins=Fab
Needs ERTSAmbienceType::Greenhouse in the editor DLL and the wavs of gh_insect_loop.py + gh_dome_sounds.py.

/Game/RTS_Survival/Sounds/Ambience/Greenhouse/
  S_GH_Hothouse_Bed_Loop, S_GH_DomeGlass_Loop, S_GH_RootBreath_Loop   looping, RTS_SClass_Ambience
/Game/RTS_Survival/Sounds/Ambience/DA_Ambience_Greenhouse              bed + dome bird + far steam valves
/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Ambient/
  BP_GH_DomeSettle   dome glass ticks/creaks + the Berlin girder groan, on Att_DOM_WindBreach (full 12 m, cut 45 m)
  BP_GH_RootBreath   the root's breathing swell on Att_DOM_WindBreach + a Radixite crystal shimmer on Att_DOM_PewFire
                     (full 9 m, cut 22 m)
The Dom attenuation assets are only referenced (set on the audio components), never changed.
"""
import json
import os

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
AUDIO_DIR = ROOT + "Saved/SkirmishMaps/Greenhouse/audio/"
LOG = AUDIO_DIR + "gh_amb_build.txt"
SOUND_DIR = "/Game/RTS_Survival/Sounds/Ambience/Greenhouse"
DATA_DIR = "/Game/RTS_Survival/Sounds/Ambience"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Ambient"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
ATT_WIDE = "/Game/RTS_Survival/Sounds/Settings/Ambience/Att_DOM_WindBreach"
ATT_TIGHT = "/Game/RTS_Survival/Sounds/Settings/Ambience/Att_DOM_PewFire"
GROAN = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_GirderGroan"
CHIME = "/Game/RTS_Survival/Sounds/Resources/Radixite/RadixiteCrystalLoop/S_RadixCrystalLoop_3"
BIRD = ["/Game/RTS_Survival/Sounds/Environment/Animals/Bird"]
STEAM = ["/Game/IndustrialAmbientSound/Cues/SteamValves/Valve_Hiss_%d_Cue" % i for i in range(1, 5)]

out = []


def log(*a):
    out.append(" ".join(str(x) for x in a))
    unreal.log_warning("[gh_amb] " + out[-1])


def d(cat, act, **args):
    r = unreal.UECPScriptBridge.dispatch(cat, act, json.dumps(args))
    try:
        j = json.loads(r)
    except Exception:
        j = {"ok": False, "raw": r}
    ok = j.get("ok", False) and not j.get("error")
    log(("OK  " if ok else "ERR ") + cat + "." + act, "" if ok else r[:1500])
    return j


def tools():
    return unreal.AssetToolsHelpers.get_asset_tools()


def save(path):
    ok = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    log("save", path, ok)


def fresh(path):
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)


def wave(name, volume, virt):
    task = unreal.AssetImportTask()
    task.filename = AUDIO_DIR + name + ".wav"
    task.destination_path = SOUND_DIR
    task.destination_name = name
    task.replace_existing = True
    task.automated = True
    task.save = False
    tools().import_asset_tasks([task])
    path = SOUND_DIR + "/" + name
    w = unreal.load_asset(path)
    w.set_editor_property("looping", True)
    w.set_editor_property("volume", volume)
    w.set_editor_property("sound_class_object", unreal.load_asset(CLASS_AMBIENCE))
    w.set_editor_property("virtualization_mode", virt)
    save(path)
    log("wave", name, "%.1f s" % w.get_editor_property("duration"), "ch", w.get_editor_property("num_channels"))
    return w


def one_shots(paths):
    res = []
    for p in paths:
        s = unreal.load_asset(p)
        if s is None:
            log("MISSING", p)
            continue
        dur = s.get_editor_property("duration")
        looping = dur >= 10000.0 or (isinstance(s, unreal.SoundWave) and s.get_editor_property("looping"))
        log("one-shot", p, "%.1f s" % dur, "LOOPING - skipped" if looping else "")
        if not looping:
            res.append(s)
    return res


def group(name, sounds, every, vol, pitch):
    g = unreal.RTSAmbienceOneShotGroup()
    g.set_editor_property("group_name", name)
    g.set_editor_property("sounds", sounds)
    g.set_editor_property("seconds_between_sounds", unreal.FloatInterval(*every))
    g.set_editor_property("volume", unreal.FloatInterval(*vol))
    g.set_editor_property("pitch", unreal.FloatInterval(*pitch))
    return g


def data_asset(bed):
    path = DATA_DIR + "/DA_Ambience_Greenhouse"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        da = unreal.load_asset(path)
    else:
        f = unreal.DataAssetFactory()
        f.set_editor_property("data_asset_class", unreal.RTSAmbienceDataAsset)
        da = tools().create_asset("DA_Ambience_Greenhouse", DATA_DIR, unreal.RTSAmbienceDataAsset, f)
    da.set_editor_property("bed_tracks", [bed])
    da.set_editor_property("bed_volume", 0.8)
    da.set_editor_property("bed_crossfade_seconds", 6.0)
    da.set_editor_property("bed_fade_in_seconds", 6.0)
    da.set_editor_property("one_shot_groups", [
        group("DomeBird", one_shots(BIRD), (140.0, 260.0), (0.22, 0.32), (0.97, 1.06)),
        group("FarSteam", one_shots(STEAM), (70.0, 150.0), (0.10, 0.18), (0.72, 0.88)),
    ])
    da.set_editor_property("max_simultaneous_one_shots", 2)
    save(path)


# ---------------------------------------------------------------------------------------------------------- blueprint
def new_bp(name):
    path = HOME + "/" + name
    fresh(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", unreal.Actor)
    tools().create_asset(name, HOME, unreal.Blueprint, f)
    d("component", "add_component", blueprint_path=path, component_class="SceneComponent", component_name="Root")
    return path


def templates(bp_path):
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


def audio_bp(name, comps, tip):
    """comps = [(component name, sound, attenuation, volume, local location, loop length s)]"""
    bp = new_bp(name)
    for c in comps:
        d("component", "add_component", blueprint_path=bp, component_class="AudioComponent", component_name=c[0],
          attach_to="Root")
    for c in comps:
        d("blueprint", "add_variable", blueprint_path=bp, variable_name=c[0] + "Volume", variable_type="float",
          default_value="1.0", instance_editable=True, category="Greenhouse ambience", tooltip=tip)
    cons = [{"op": "call", "func": "SetVolumeMultiplier", "target": "$" + c[0],
             "args": {"NewVolumeMultiplier": "$%sVolume" % c[0]}} for c in comps]
    d("blueprint", "synthesize_graph", blueprint=bp, function="UserConstructionScript", body=cons)
    begin = []
    for i, c in enumerate(comps):    # random start point: no two copies breathe or tick in step
        begin += [{"op": "call", "func": "KismetMathLibrary.RandomFloatInRange",
                   "args": {"Min": "0.0", "Max": "%.1f" % (c[5] * 0.95)}, "as": "S%d" % i},
                  {"op": "call", "func": "Play", "target": "$" + c[0], "args": {"StartTime": "$S%d" % i}}]
    d("blueprint", "synthesize_graph", blueprint=bp, function="EventGraph",
      body=[{"op": "event", "name": "ReceiveBeginPlay", "body": begin}])
    t = templates(bp)
    for c in comps:
        a = t[c[0]]
        a.set_editor_property("sound", c[1])
        a.set_editor_property("auto_activate", False)
        a.set_editor_property("override_attenuation", False)
        a.set_editor_property("attenuation_settings", unreal.load_asset(c[2]))
        a.set_editor_property("volume_multiplier", c[3])
        a.set_editor_property("relative_location", unreal.Vector(*c[4]))
    r = d("asset_management", "compile_blueprint", blueprint_path=bp)
    log("compile", name, json.dumps(r)[:600])
    save(bp)


def main():
    unreal.EditorAssetLibrary.make_directory(HOME)
    bed = wave("S_GH_Hothouse_Bed_Loop", 1.0, unreal.VirtualizationMode.PLAY_WHEN_SILENT)
    glass = wave("S_GH_DomeGlass_Loop", 0.7, unreal.VirtualizationMode.RESTART)
    breath = wave("S_GH_RootBreath_Loop", 0.8, unreal.VirtualizationMode.RESTART)
    data_asset(bed)
    groan = unreal.load_asset(GROAN)
    chime = unreal.load_asset(CHIME)
    log("groan", groan, "chime", chime)
    audio_bp("BP_GH_DomeSettle", [
        ("GlassSound", glass, ATT_WIDE, 1.0, (0, 0, 900), 89.0),
        ("GroanSound", groan, ATT_WIDE, 0.3, (0, 0, 600), groan.get_editor_property("duration")),
    ], "Volume multiplier of this sound (the dome settling in the warmth)")
    audio_bp("BP_GH_RootBreath", [
        ("BreathSound", breath, ATT_WIDE, 1.0, (0, 0, 200), 48.0),
        ("ChimeSound", chime, ATT_TIGHT, 0.35, (0, 0, 150), chime.get_editor_property("duration")),
    ], "Volume multiplier of this sound (the specimen root breathing)")


try:
    main()
except Exception:
    import traceback
    log("EXCEPTION", traceback.format_exc())
open(LOG, "w", encoding="utf-8").write("\n".join(out))
