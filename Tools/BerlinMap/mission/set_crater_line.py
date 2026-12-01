"""Commandlet (2026-12-01): new Berlin_Briefing_Crater take -> reimport its SoundWave (sound class etc. kept), set
Mission_Berlin_Arrival.CraterLineSeconds so the Zoo tour starts only after the line, then load Ger_Berlin read-only
and report the Arrival instance's values (a stale per-instance override would still delay by the old number).
Run: UnrealEditor-Win64-DebugGame-Cmd.exe <uproject> -run=pythonscript -script=<this> -nullrhi -unattended -nop4
     -DisablePlugins=Fab
The map is never saved."""
import json
import math

import unreal

WAV = r"D:\Blender\BlenderProjects\BlenderTanks\VoiceLines\Announcer\AAAGerMissions\Berlin\Berlin_Briefing_Crater.wav"
SW_DIR = "/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Berlin"
SW = SW_DIR + "/Berlin_Briefing_Crater"
BP = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/Mission_Berlin_Arrival"
MAP = "/Game/RTS_Survival/Maps/GerMissions/Ger_Berlin"
PAD_S = 1.5      # radio-off tail + frame slack before the tour takes over (a takeover stops a playing portrait)
KEEP = ["sound_class_object", "attenuation_settings", "looping", "volume", "pitch", "subtitles",
        "sound_submix_object", "virtualization_mode", "concurrency_set"]
OUT = unreal.Paths.project_saved_dir() + "BerlinCraterLine/report.json"
rep = {}

# 1. SoundWave reimport over the existing asset (AssetImportTask resets the sound class -> snapshot + restore).
sw = unreal.load_asset(SW)
snap = {}
for k in KEEP:
    try:
        snap[k] = sw.get_editor_property(k)
    except Exception:  # noqa
        pass
rep["old_duration"] = round(sw.get_editor_property("duration"), 3)
task = unreal.AssetImportTask()
for k, v in (("filename", WAV), ("destination_path", SW_DIR), ("destination_name", "Berlin_Briefing_Crater"),
             ("replace_existing", True), ("automated", True), ("save", False)):
    task.set_editor_property(k, v)
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
sw = unreal.load_asset(SW)
for k, v in snap.items():
    try:
        sw.set_editor_property(k, v)
    except Exception as e:  # noqa
        rep.setdefault("restore_errors", []).append(f"{k}: {e}")
rep["sw_saved"] = bool(unreal.EditorAssetLibrary.save_loaded_asset(sw, False))
dur = sw.get_editor_property("duration")
rep["new_duration"] = round(dur, 3)
rep["sound_class"] = str(sw.get_editor_property("sound_class_object").get_path_name())
rep["source"] = list(sw.get_editor_property("asset_import_data").extract_filenames())

# 2. Arrival stage default.
secs = int(math.ceil(dur + PAD_S))
bp = unreal.load_asset(BP)
cdo = unreal.get_default_object(bp.generated_class())
rep["old_crater_secs"] = cdo.get_editor_property("CraterLineSeconds")
cdo.set_editor_property("CraterLineSeconds", secs)
unreal.BlueprintEditorLibrary.compile_blueprint(bp)
cdo = unreal.get_default_object(bp.generated_class())
rep["new_crater_secs"] = cdo.get_editor_property("CraterLineSeconds")
rep["cdo_crater_line"] = str(cdo.get_editor_property("CraterLine").get_path_name())
rep["bp_saved"] = bool(unreal.EditorAssetLibrary.save_loaded_asset(bp, False))

# 3. Map instance check (read only).
try:
    unreal.EditorLoadingAndSavingUtils.load_map(MAP)
    world = unreal.EditorLevelLibrary.get_editor_world()
    mgrs = [a for a in unreal.EditorLevelLibrary.get_all_level_actors() if a.get_class().get_name() == "BP_MissionManager_C"]
    for m in mgrs[0].get_editor_property("missions"):
        if m and m.get_class().get_name() == "Mission_Berlin_Arrival_C":
            rep["map_instance_crater_secs"] = m.get_editor_property("CraterLineSeconds")
            rep["map_instance_crater_line"] = str(m.get_editor_property("CraterLine").get_path_name())
except Exception as e:  # noqa
    rep["map_error"] = str(e)

import os
os.makedirs(os.path.dirname(OUT), exist_ok=True)
open(OUT, "w").write(json.dumps(rep, indent=1))
unreal.log("CRATER_LINE done " + json.dumps(rep))
