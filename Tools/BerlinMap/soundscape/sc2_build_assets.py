"""Berlin soundscape round 2 assets (owner picks 2026-12-12: switch tower, Radixite trees, Brandenburg Gate, air control
tower, gardens). Headless commandlet; keep the BpGeneratorUltimate plugin enabled (the UECP bridge needs it):
    UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi -unattended -NoSound
        -DisablePlugins=Fab
Wavs come from sc_gen_sounds.py (D:/RTS_Soundscape_Berlin/wav); both takes of each are kept there, swap a pick in PICKS.

Sounds  /Game/RTS_Survival/Sounds/Ambience/Berlin/Spots/S_BerlinSpot_<Name>   looping, RTS_SClass_Ambience, Restart,
        attenuation Att_BerlinSpot / Att_BerlinSpot_Large (round 1 assets, only referenced).
BPs     /Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape/
  BP_BerlinSnd_RadTree   the tree whisper + URTSAmbientUnitDuckComponent (sinks to 20 % while a unit is within 9 m)
  BP_BerlinSnd_Garden    the garden loop
  Both start their loop at a random point (copies never play in step) and have an instance-editable SoundVolume.
The switch tower, Gate and tower chatter are plain AmbientSound actors like round 1 (sc2_place.py).
"""
import json
import os

import unreal

WAV_DIR = "D:/RTS_Soundscape_Berlin/wav"
SOUND_FOLDER = "/Game/RTS_Survival/Sounds/Ambience/Berlin/Spots"
ATT = "/Game/RTS_Survival/Sounds/Settings/Ambience/"
HOME = "/Game/RTS_Survival/Blueprints/Environment/Berlin/Soundscape"
SOUND_CLASS = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"
LOG = "D:/UE5Projects/RTS_Survival/Saved/BerlinSoundscape/sc2_build_assets.txt"

# spot name: (take, attenuation)
PICKS = {
    "SwitchTower": ("SwitchTower_t2", "Att_BerlinSpot"),
    "RadTreeWhisper": ("RadixTreeWhisper_t1", "Att_BerlinSpot"),
    "GateWind": ("GateWind_t2", "Att_BerlinSpot_Large"),
    "TowerChatter": ("TowerChatter_t2", "Att_BerlinSpot"),
    "GardenYard": ("GardenYard_t1", "Att_BerlinSpot"),
}

out = []
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()


def log(*a):
    out.append(" ".join(str(x) for x in a))
    unreal.log_warning("[sc2] " + out[-1])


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
    log("save", path, unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False))


def import_sounds():
    sound_class = unreal.load_asset(SOUND_CLASS)
    waves = {}
    for name, (take, att_name) in PICKS.items():
        task = unreal.AssetImportTask()
        task.filename = os.path.join(WAV_DIR, take + ".wav")
        task.destination_path = SOUND_FOLDER
        task.destination_name = "S_BerlinSpot_" + name
        task.replace_existing = True
        task.automated = True
        task.save = False
        TOOLS.import_asset_tasks([task])
        path = SOUND_FOLDER + "/S_BerlinSpot_" + name
        wave = unreal.load_asset(path)
        wave.set_editor_property("looping", True)
        wave.set_editor_property("sound_class_object", sound_class)
        wave.set_editor_property("attenuation_settings", unreal.load_asset(ATT + att_name))
        wave.set_editor_property("virtualization_mode", unreal.VirtualizationMode.RESTART)
        save(path)
        waves[name] = wave
        log("sound", name, "<-", take, "%.1f s" % wave.get_editor_property("duration"), att_name)
    return waves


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


def audio_bp(name, wave, z, extra=()):
    path = HOME + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        unreal.EditorAssetLibrary.delete_asset(path)
    f = unreal.BlueprintFactory()
    f.set_editor_property("parent_class", unreal.Actor)
    TOOLS.create_asset(name, HOME, unreal.Blueprint, f)
    d("component", "add_component", blueprint_path=path, component_class="SceneComponent", component_name="Root")
    d("component", "add_component", blueprint_path=path, component_class="AudioComponent", component_name="Sound",
      attach_to="Root")
    for cls, cname in extra:
        d("component", "add_component", blueprint_path=path, component_class=cls, component_name=cname)
    d("blueprint", "add_variable", blueprint_path=path, variable_name="SoundVolume", variable_type="float",
      default_value="1.0", instance_editable=True, category="Berlin soundscape", tooltip="Volume multiplier")
    d("blueprint", "synthesize_graph", blueprint=path, function="UserConstructionScript",
      body=[{"op": "call", "func": "SetVolumeMultiplier", "target": "$Sound", "args": {"NewVolumeMultiplier": "$SoundVolume"}}])
    loop = wave.get_editor_property("duration")
    d("blueprint", "synthesize_graph", blueprint=path, function="EventGraph", body=[{"op": "event", "name": "ReceiveBeginPlay", "body": [
        {"op": "call", "func": "KismetMathLibrary.RandomFloatInRange", "args": {"Min": "0.0", "Max": "%.1f" % (loop * 0.95)}, "as": "S"},
        {"op": "call", "func": "Play", "target": "$Sound", "args": {"StartTime": "$S"}}]}])
    t = templates(path)
    a = t["Sound"]
    a.set_editor_property("sound", wave)
    a.set_editor_property("auto_activate", False)
    a.set_editor_property("relative_location", unreal.Vector(0, 0, z))
    r = d("asset_management", "compile_blueprint", blueprint_path=path)
    log("compile", name, json.dumps(r)[:400])
    save(path)
    log("components", name, sorted(templates(path).keys()))


def main():
    waves = import_sounds()
    audio_bp("BP_BerlinSnd_RadTree", waves["RadTreeWhisper"], 250.0, extra=[("RTSAmbientUnitDuckComponent", "UnitDuck")])
    audio_bp("BP_BerlinSnd_Garden", waves["GardenYard"], 120.0)


try:
    main()
except Exception:
    import traceback
    log("EXCEPTION", traceback.format_exc())
open(LOG, "w", encoding="utf-8").write("\n".join(out))
