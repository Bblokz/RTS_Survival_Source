"""Creates the map ambience assets (run once, needs URTSAmbienceDataAsset in the editor DLL):
  /Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience
      Sound class of the ambience. No default submix: it goes straight to the master submix, past the SFX duck, the
      glue compressors and the bus limiter of the battle mix. Always Play: never culled for a free voice.
  /Game/RTS_Survival/Sounds/Ambience/DA_Ambience_Desert
      Starter ambience of ERTSAmbienceType::Desert (mapped in DefaultGame.ini, AmbienceByType).

Headless:
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript
      -script=D:/UE5Projects/RTS_Survival/Source/Tools/Ambience/create_ambience_assets.py -unattended -nullrhi
The sound class is reset to the values below on every run. An existing DA_Ambience_Desert is left as it is, so sounds
set by hand survive; pass nothing, delete the asset to rebuild it.
"""
import unreal

CLASS_FOLDER = "/Game/RTS_Survival/Sounds/Settings/SoundClasses"
DATA_FOLDER = "/Game/RTS_Survival/Sounds/Ambience"
DESERT_BED = ["/Game/RTS_Survival/Sounds/Ambient/DesertWind20Sec"]
# Placeholder loose sounds until real desert one-shots (wind howls, sand gusts) are imported.
DESERT_ONE_SHOTS = [
    "/Game/RTS_Survival/Sounds/Environment/Animals/Crow1_Cue",
    "/Game/RTS_Survival/Sounds/Environment/Animals/Crow2_Cue",
]
# USoundBase reports this duration for a sound that never ends by itself.
LOOPING_DURATION = 10000.0

asset_tools = unreal.AssetToolsHelpers.get_asset_tools()


def log(message):
    unreal.log("RTS_AMBIENCE_ASSETS " + message)


def save(asset):
    if not unreal.EditorAssetLibrary.save_loaded_asset(asset, False):
        raise RuntimeError("could not save " + asset.get_path_name())
    log("saved " + asset.get_path_name())


def make_sound_class():
    path = CLASS_FOLDER + "/RTS_SClass_Ambience"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        sound_class = unreal.load_asset(path)
    else:
        sound_class = asset_tools.create_asset("RTS_SClass_Ambience", CLASS_FOLDER, unreal.SoundClass,
                                               unreal.SoundClassFactory())
    if sound_class is None:
        raise RuntimeError("could not create " + path)
    properties = sound_class.get_editor_property("properties")
    properties.set_editor_property("volume", 1.0)
    properties.set_editor_property("pitch", 1.0)
    properties.set_editor_property("always_play", True)
    properties.set_editor_property("is_ui_sound", False)
    properties.set_editor_property("default_submix", None)
    sound_class.set_editor_property("properties", properties)
    save(sound_class)
    readback = sound_class.get_editor_property("properties")
    log("sound class always_play=%s submix=%s parent=%s" % (
        readback.get_editor_property("always_play"), readback.get_editor_property("default_submix"),
        sound_class.get_editor_property("parent_class")))


def load_sounds(paths, allow_looping):
    sounds = []
    for path in paths:
        sound = unreal.load_asset(path)
        if sound is None:
            unreal.log_warning("RTS_AMBIENCE_ASSETS missing sound " + path)
            continue
        duration = sound.get_editor_property("duration")
        looping = duration >= LOOPING_DURATION or (isinstance(sound, unreal.SoundWave)
                                                   and sound.get_editor_property("looping"))
        log("%s duration=%.1f looping=%s" % (path, duration, looping))
        if looping and not allow_looping:
            unreal.log_warning("RTS_AMBIENCE_ASSETS skipped looping one-shot " + path)
            continue
        sounds.append(sound)
    return sounds


def make_desert_data():
    path = DATA_FOLDER + "/DA_Ambience_Desert"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        log("kept existing " + path)
        return
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.RTSAmbienceDataAsset)
    data = asset_tools.create_asset("DA_Ambience_Desert", DATA_FOLDER, unreal.RTSAmbienceDataAsset, factory)
    if data is None:
        raise RuntimeError("could not create " + path)
    data.set_editor_property("bed_tracks", load_sounds(DESERT_BED, True))
    data.set_editor_property("bed_volume", 0.6)
    data.set_editor_property("bed_crossfade_seconds", 6.0)
    data.set_editor_property("bed_fade_in_seconds", 4.0)
    one_shots = load_sounds(DESERT_ONE_SHOTS, False)
    groups = []
    if one_shots:
        group = unreal.RTSAmbienceOneShotGroup()
        group.set_editor_property("group_name", "DistantCrows_Placeholder")
        group.set_editor_property("sounds", one_shots)
        group.set_editor_property("seconds_between_sounds", unreal.FloatInterval(70.0, 160.0))
        group.set_editor_property("volume", unreal.FloatInterval(0.3, 0.5))
        group.set_editor_property("pitch", unreal.FloatInterval(0.93, 1.05))
        groups.append(group)
    data.set_editor_property("one_shot_groups", groups)
    data.set_editor_property("max_simultaneous_one_shots", 2)
    save(data)


def explore_settings_widget():
    """Read-only: where the UI volume slider sits in the settings widget, and which UECP UMG actions exist."""
    blueprint_path = "/Game/RTS_Survival/Blueprints/GameUI/EscapeMenu/BP_W_EscapeMenuSettings"
    blueprint = unreal.load_asset(blueprint_path)
    log("settings widget %s" % blueprint)
    for name in ("M_SliderUiVolume", "M_TextUiVolumeLabel", "M_SliderAmbienceVolume"):
        widget = unreal.find_object(None, "%s.BP_W_EscapeMenuSettings:WidgetTree.%s" % (blueprint_path, name))
        if widget is None:
            log("widget %s: not found" % name)
            continue
        chain = []
        current = widget
        while current is not None and len(chain) < 8:
            parent = current.get_parent()
            index = parent.get_child_index(current) if parent is not None else -1
            chain.append("%s(%s)#%d" % (current.get_name(), current.get_class().get_name(), index))
            current = parent
        log("widget %s: %s" % (name, " < ".join(chain)))
        parent = widget.get_parent()
        if parent is not None:
            log("  siblings: " + ", ".join(
                "%s(%s)" % (parent.get_child_at(i).get_name(), parent.get_child_at(i).get_class().get_name())
                for i in range(parent.get_children_count())))
            grand = parent.get_parent()
            if grand is not None:
                log("  parent siblings: " + ", ".join(
                    "%s(%s)" % (grand.get_child_at(i).get_name(), grand.get_child_at(i).get_class().get_name())
                    for i in range(grand.get_children_count())))
    bridge = getattr(unreal, "UECPScriptBridge", None)
    if bridge is None:
        log("no UECPScriptBridge")
        return
    for query in ("widget blueprint add widget", "umg", "widget tree", "duplicate widget"):
        try:
            log("uecp search '%s': %s" % (query, bridge.search_actions(query)))
        except Exception as error:  # exploration only
            log("uecp search '%s' failed: %s" % (query, error))


make_sound_class()
make_desert_data()
try:
    explore_settings_widget()
except Exception as error:  # exploration only, the assets are saved by now
    log("explore failed: %s" % error)
log("done")
