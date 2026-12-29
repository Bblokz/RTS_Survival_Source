"""Dry check of terrain's step_light(): on the copy with the old light and twice on the saved map, in memory only.   run_cmdlet.sh <this file> step_light_check"""
import sys
import unreal as U
sys.path[:0] = ["D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/terrain", "D:/UE5Projects/RTS_Survival/Source/Tools/ParisMap/light3"]
import paris_map_build as pm
import light_apply as LA
levels = U.get_editor_subsystem(U.LevelEditorSubsystem)
for name in ("TMP_ParisLight", "Coop_Paris"):
    assert levels.load_level(LA.MAPS + name)
    LA.say("CHECK", name, "before:", [f if isinstance(f, str) else f[0] for f in LA.faults()], "fires", sum(c.get_editor_property("intensity") for _a, c in LA.fires()))
    for turn in (1, 2):
        pm.step_light()
        LA.say("CHECK", name, "after step_light", turn, "faults", LA.faults(), "actors", len(LA.sub.get_all_level_actors()), "fires", round(sum(c.get_editor_property("intensity") for _a, c in LA.fires()), 1))
LA.say("CHECK done, nothing saved")
