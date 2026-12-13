"""SK_Greenhouse object sounds (owner picks 2026-12-12: 1 steam pipes, 2 glass tanks, 4 chimney moan). Headless:
    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
        -nullrhi -unattended -NoSound -DisablePlugins=Fab,BpGeneratorUltimate
Needs the wavs of gh_object_sounds.py and URTSAmbientUnitDuckComponent in the editor DLL. Touches no map.

/Game/RTS_Survival/Sounds/Ambience/Greenhouse/
  S_GH_SteamPipe_Loop, S_GH_TankDrip_Loop, S_GH_TankDripCracked_Loop, S_GH_ChimneyMoan_Loop   looping, RTS_SClass_Ambience
/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Ambient/
  BP_GH_SteamPipe         hiss + knocks running down the pipe, Att_DOM_PewFire (full 9 m, cut 22 m)
  BP_GH_GlassTank         slow drips + bubbles in a tank, Att_DOM_RoofDrip
  BP_GH_GlassTank_Cracked a cracked tank: faster drips + a trickle, Att_DOM_RoofDrip
  BP_GH_ChimneyMoan       the stove pipe moaning in the wind, Att_DOM_WindBreach (full 12 m, cut 45 m);
                          URTSAmbientUnitDuckComponent sinks it to 20 % while a tank or soldier is within 9 m
Each BP has an instance-editable <Comp>Volume and starts its loop at a random point (copies never play in step).
The Dom attenuation assets are only referenced, never changed.
"""
import json

import unreal

ROOT = "D:/UE5Projects/RTS_Survival/"
AUDIO_DIR = ROOT + "Saved/SkirmishMaps/Greenhouse/audio/"
LOG = AUDIO_DIR + "gh_obj_build.txt"
SOUND_DIR = "/Game/RTS_Survival/Sounds/Ambience/Greenhouse"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Greenhouse/Ambient"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
ATT = "/Game/RTS_Survival/Sounds/Settings/Ambience/"
ATT_WIDE, ATT_TIGHT, ATT_DRIP = ATT + "Att_DOM_WindBreach", ATT + "Att_DOM_PewFire", ATT + "Att_DOM_RoofDrip"

out = []


def log(*a):
    out.append(" ".join(str(x) for x in a))
    unreal.log_warning("[gh_obj] " + out[-1])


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
    log("save", path, unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False))


def wave(name, volume):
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
    w.set_editor_property("virtualization_mode", unreal.VirtualizationMode.RESTART)
    save(path)
    log("wave", name, "%.1f s" % w.get_editor_property("duration"))
    return w


def new_bp(name):
    path = HOME + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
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


def audio_bp(name, comps, tip, extra_components=()):
    """comps = [(component name, sound, attenuation, volume, local location, loop length s)]"""
    bp = new_bp(name)
    for c in comps:
        d("component", "add_component", blueprint_path=bp, component_class="AudioComponent", component_name=c[0],
          attach_to="Root")
    for cls, cname in extra_components:
        d("component", "add_component", blueprint_path=bp, component_class=cls, component_name=cname)
    for c in comps:
        d("blueprint", "add_variable", blueprint_path=bp, variable_name=c[0] + "Volume", variable_type="float",
          default_value="1.0", instance_editable=True, category="Greenhouse ambience", tooltip=tip)
    cons = [{"op": "call", "func": "SetVolumeMultiplier", "target": "$" + c[0],
             "args": {"NewVolumeMultiplier": "$%sVolume" % c[0]}} for c in comps]
    d("blueprint", "synthesize_graph", blueprint=bp, function="UserConstructionScript", body=cons)
    begin = []
    for i, c in enumerate(comps):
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
    log("components", name, sorted(templates(bp).keys()))


def main():
    pipe = wave("S_GH_SteamPipe_Loop", 0.8)
    drip = wave("S_GH_TankDrip_Loop", 0.8)
    cracked = wave("S_GH_TankDripCracked_Loop", 0.8)
    moan = wave("S_GH_ChimneyMoan_Loop", 0.6)
    audio_bp("BP_GH_SteamPipe", [("HissSound", pipe, ATT_TIGHT, 1.0, (0, 0, 60), 60.0)],
             "Volume multiplier of the pipe hiss and knocks")
    audio_bp("BP_GH_GlassTank", [("DripSound", drip, ATT_DRIP, 0.8, (0, 0, 120), 48.0)],
             "Volume multiplier of the drips in the tank")
    audio_bp("BP_GH_GlassTank_Cracked", [("DripSound", cracked, ATT_DRIP, 0.8, (0, 0, 120), 48.0)],
             "Volume multiplier of the drips and trickle in the cracked tank")
    audio_bp("BP_GH_ChimneyMoan", [("MoanSound", moan, ATT_WIDE, 0.55, (0, 0, 700), 72.0)],
             "Volume multiplier of the chimney moan",
             extra_components=[("RTSAmbientUnitDuckComponent", "UnitDuck")])


try:
    main()
except Exception:
    import traceback
    log("EXCEPTION", traceback.format_exc())
open(LOG, "w", encoding="utf-8").write("\n".join(out))
