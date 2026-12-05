# Creates IA_TacticalMap (Boolean) and maps it to M in IMC_RTSDefault, so the key bindings menu lists it.
# Run: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi -unattended
import unreal

OUT = r"D:/UE5Projects/RTS_Survival/Saved/TacticalMapHotkey_add.txt"
ACTION_DIR = "/Game/RTS_Survival/Blueprints/Player/Input/Actions"
ACTION_NAME = "IA_TacticalMap"
IMC_PATH = "/Game/RTS_Survival/Blueprints/Player/Input/IMC_RTSDefault"
log = []

action_path = ACTION_DIR + "/" + ACTION_NAME
action = unreal.load_asset(action_path) if unreal.EditorAssetLibrary.does_asset_exist(action_path) else None
if action is None:
    action = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        ACTION_NAME, ACTION_DIR, unreal.InputAction, unreal.InputAction_Factory())
    log.append("created " + action.get_path_name())
action.set_editor_property("value_type", unreal.InputActionValueType.BOOLEAN)
action.set_editor_property("action_description", unreal.Text("Open or close the tactical map"))
unreal.EditorAssetLibrary.save_loaded_asset(action, False)

imc = unreal.load_asset(IMC_PATH)
already = [m for m in imc.get_editor_property("mappings") if m.get_editor_property("action") == action]
if not already:
    key = unreal.Key()
    key.set_editor_property("key_name", "M")
    imc.map_key(action, key)
    log.append("mapped M")
ok = unreal.EditorAssetLibrary.save_loaded_asset(imc, False)
log.append("imc saved=%s" % ok)

for m in imc.get_editor_property("mappings"):
    a = m.get_editor_property("action")
    k = m.get_editor_property("key").get_editor_property("key_name")
    if a == action or str(k) == "M":
        log.append("mapping %s -> %s" % (a.get_name(), k))
log.append("mapping count %d" % len(imc.get_editor_property("mappings")))
open(OUT, "w").write("\n".join(log))
