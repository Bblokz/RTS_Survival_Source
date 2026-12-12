"""Imports the synthesized SK_Greenhouse insect loop (gh_insect_loop.py) as a looping 2D ambience wave.

Headless, touches no map:
    UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file>
        -nullrhi -unattended -NoSound -DisablePlugins=Fab
-> /Game/RTS_Survival/Sounds/Ambience/Greenhouse/S_GH_Hothouse_Insects_Loop (looping, RTS_SClass_Ambience, no
attenuation: it is a bed layer for a DA_Ambience_* playlist, not a spot sound).
"""
import unreal

SRC = "D:/UE5Projects/RTS_Survival/Saved/SkirmishMaps/Greenhouse/audio/S_GH_Hothouse_Insects_Loop.wav"
DEST_DIR = "/Game/RTS_Survival/Sounds/Ambience/Greenhouse"
NAME = "S_GH_Hothouse_Insects_Loop"
CLASS_AMBIENCE = "/Game/RTS_Survival/Sounds/Settings/SoundClasses/RTS_SClass_Ambience"


def main():
    task = unreal.AssetImportTask()
    task.filename = SRC
    task.destination_path = DEST_DIR
    task.destination_name = NAME
    task.replace_existing = True
    task.automated = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    path = DEST_DIR + "/" + NAME
    w = unreal.load_asset(path)
    if w is None:
        raise RuntimeError("GH_INSECT import failed")
    w.set_editor_property("looping", True)
    w.set_editor_property("volume", 1.0)
    w.set_editor_property("sound_class_object", unreal.load_asset(CLASS_AMBIENCE))
    w.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
    ok = unreal.EditorAssetLibrary.save_asset(path, only_if_is_dirty=False)
    unreal.log_warning("GH_INSECT saved=%s duration=%.2f channels=%d looping=%s class=%s" % (
        ok, w.get_editor_property("duration"), w.get_editor_property("num_channels"), w.get_editor_property("looping"),
        w.get_editor_property("sound_class_object").get_name()))


main()
