# IA_TacticalMap fires while paused (P) like the minimap button; the controller blocks it under a locked pause.
import unreal
OUT = r"D:/UE5Projects/RTS_Survival/Saved/TacticalMapHotkey_paused.txt"
base = "/Game/RTS_Survival/Blueprints/Player/Input/Actions/"
log = []
for path in ["Pause/IA_PauseGame", "Escape/IA_Escape", "Camera/IA_PanCamera", "IA_PrimaryTab"]:
    a = unreal.load_asset(base + path)
    log.append("%s trigger_when_paused=%s" % (path, a.get_editor_property("trigger_when_paused")))
ia = unreal.load_asset(base + "IA_TacticalMap")
ia.set_editor_property("trigger_when_paused", True)
log.append("IA_TacticalMap saved=%s when_paused=%s" % (unreal.EditorAssetLibrary.save_loaded_asset(ia, False), ia.get_editor_property("trigger_when_paused")))
open(OUT, "w").write("\n".join(log))
