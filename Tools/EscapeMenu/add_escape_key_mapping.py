# Maps the Escape key to IA_Escape in IMC_RTSDefault next to F10, so Escape opens and closes the escape menu.
# (In PIE the editor's own Escape = Stop still wins; this matters for standalone and packaged games.)
# Run: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi -unattended
import unreal

OUT = r"D:/UE5Projects/RTS_Survival/Saved/EscapeMenu_add_escape_key.txt"
ACTION_PATH = "/Game/RTS_Survival/Blueprints/Player/Input/Actions/Escape/IA_Escape"
IMC_PATH = "/Game/RTS_Survival/Blueprints/Player/Input/IMC_RTSDefault"
log = []

action = unreal.load_asset(ACTION_PATH)
imc = unreal.load_asset(IMC_PATH)


def key_name(mapping):
    return str(mapping.get_editor_property("key").get_editor_property("key_name"))


escape_keys = [key_name(m) for m in imc.get_editor_property("mappings") if m.get_editor_property("action") == action]
log.append("IA_Escape keys before: %s" % escape_keys)
if "Escape" not in escape_keys:
    key = unreal.Key()
    key.set_editor_property("key_name", "Escape")
    imc.map_key(action, key)
    log.append("mapped Escape")
    log.append("imc saved=%s" % unreal.EditorAssetLibrary.save_loaded_asset(imc, False))

escape_keys = [key_name(m) for m in imc.get_editor_property("mappings") if m.get_editor_property("action") == action]
log.append("IA_Escape keys after: %s" % escape_keys)
log.append("mapping count %d" % len(imc.get_editor_property("mappings")))
open(OUT, "w").write("\n".join(log))
