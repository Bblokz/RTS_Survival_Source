"""2026-12-01 Zoo tour retake (headless, -nullrhi DebugGame editor with the UECP script bridge):
1. reimport Berlin_Cinematic_Leitturm from its regenerated source (ue_announcer_reimport.py keeps the sound class);
2. Mission_Berlin_Arrival.PlayLeitturmTour: shot 1 (Zoo flak tower) 6.5 -> 7 s, shot 2 (Leitturm relay) 6 -> 11 s and
   yaw -80..-60 -> -80..-45, so the 16.9 s line ends inside the tour (StartSound does not lengthen shots).
Saves the BP only when its compile reports 0 errors. Report: Saved/BerlinZooRetake/retake_report.json."""
import json
import runpy
import sys

import unreal

VC = "D:/UE5Projects/RTS_Survival/VoiceLines/VoiceChanger/ue_announcer_reimport.py"
BP = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/Berlin/Mission_Berlin_Arrival"
WAVE = "/Game/RTS_Survival/Sounds/VoiceLines/GerFaction/Anouncer/AAAGerMissions/Berlin/Berlin_Cinematic_Leitturm"
OUT = unreal.Paths.project_saved_dir() + "BerlinZooRetake/retake_report.json"
EDITS = [("s1", "Seconds", "7.0"), ("s7", "Seconds", "11.0"), ("s7", "YawEnd", "-45.0")]
rep = {}
br = unreal.UECPScriptBridge


def act(action, **kw):
    return json.loads(br.dispatch("blueprint", action, json.dumps(kw)))


wave = unreal.load_asset(WAVE)
rep["duration_before"] = wave.get_editor_property("duration") if wave else None
sys.argv = [VC, "reimport", "berlin_cinematic_leitturm"]
try:
    runpy.run_path(VC, run_name="__main__")
except SystemExit:
    pass
except Exception as e:  # noqa
    rep["reimport_error"] = repr(e)
wave = unreal.load_asset(WAVE)
rep["duration_after"] = wave.get_editor_property("duration") if wave else None
rep["sound_class"] = str(wave.get_editor_property("sound_class_object").get_path_name()) if wave else None

rep["edits"] = [act("set_pin_default", blueprint_path=BP, graph_name="PlayLeitturmTour", node_id=n, pin_name=p, value=v)
                for n, p, v in EDITS]
comp = act("compile_blueprint", blueprint_path=BP)
rep["compile"] = comp
errors = comp.get("error_count", comp.get("errors", 1)) if isinstance(comp, dict) else 1
if isinstance(errors, list):
    errors = len(errors)
if errors == 0:
    rep["bp_saved"] = unreal.EditorAssetLibrary.save_asset(BP, only_if_is_dirty=False)
snap = act("get_blueprint_graph", blueprint_path=BP, graph_name="PlayLeitturmTour", detail="full",
           include_unconnected_pins=False)
rep["readback"] = {n["id"]: {p["name"]: p.get("default_value", p.get("default")) for p in n.get("pins", [])
                             if p["name"] in ("Seconds", "YawStart", "YawEnd", "BlendInSeconds")}
                   for n in snap.get("nodes", []) if n["id"] in ("s1", "s7")}
open(OUT, "w").write(json.dumps(rep, indent=1, default=str))
unreal.log("ZOO_RETAKE done")
