# Creates the four quick select input actions (Boolean) and maps them to F1..F4 in IMC_RTSDefault, so the key
# bindings menu lists them. Safe to run twice: existing actions and mappings stay as they are. Stops before it changes
# anything when one of the keys already belongs to another action in a mapping context of the player.
# The actions keep "trigger when paused" off, like the control group actions.
# Run: UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -nullrhi -unattended
# Read Saved/QuickSelect_add.txt afterwards: its last line is DONE or starts with STOPPED.
import unreal

OUT = r"D:/UE5Projects/RTS_Survival/Saved/QuickSelect_add.txt"
INPUT_DIR = "/Game/RTS_Survival/Blueprints/Player/Input"
ACTION_DIR = INPUT_DIR + "/Actions/QuickSelect"
IMC_PATH = INPUT_DIR + "/IMC_RTSDefault"
CONTEXT_PATHS = [IMC_PATH, INPUT_DIR + "/ChordedActions/RTS_IMC_ChordedActions"]
# Action name, default key, description. The names are the ones in RTSHotkeyTypes.h.
ACTIONS = [
    ("IA_SelectAllScavengers", "F1", "Select all scavenger squads"),
    ("IA_SelectAllCombatUnits", "F2", "Select all combat units"),
    ("IA_SelectIdleHarvesters", "F3", "Select all idle harvesters"),
    ("IA_SelectIdleNomadicTrucks", "F4", "Select all idle nomadic trucks"),
]
log = []


def read_mappings(context):
    """The context's mappings as (action name, key name); a mapping without an action counts as "None"."""
    pairs = []
    for mapping in context.get_editor_property("mappings"):
        action = mapping.get_editor_property("action")
        key_name = str(mapping.get_editor_property("key").get_editor_property("key_name"))
        pairs.append((action.get_name() if action else "None", key_name))
    return pairs


def find_problems():
    """Everything that must stop the run before the first change."""
    problems = []
    action_by_key = {key: name for name, key, _ in ACTIONS}
    for path in CONTEXT_PATHS:
        context = unreal.load_asset(path)
        if not isinstance(context, unreal.InputMappingContext):
            problems.append("mapping context %s did not load" % path)
            continue
        for action_name, key in read_mappings(context):
            if key in action_by_key and action_name != action_by_key[key]:
                problems.append("%s is already mapped to %s in %s" % (key, action_name, path))
    for name, _, _ in ACTIONS:
        path = ACTION_DIR + "/" + name
        if unreal.EditorAssetLibrary.does_asset_exist(path) and not isinstance(
                unreal.load_asset(path), unreal.InputAction):
            problems.append("%s exists but is no input action" % path)
    return problems


def ensure_action(name, description):
    """Loads the action, or creates and saves it."""
    path = ACTION_DIR + "/" + name
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        log.append("%s exists" % name)
        return unreal.load_asset(path)
    action = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, ACTION_DIR, unreal.InputAction, unreal.InputAction_Factory())
    if action is None:
        raise RuntimeError("could not create " + path)
    action.set_editor_property("value_type", unreal.InputActionValueType.BOOLEAN)
    action.set_editor_property("action_description", unreal.Text(description))
    if not unreal.EditorAssetLibrary.save_loaded_asset(action, False):
        raise RuntimeError("could not save " + path)
    log.append("%s created" % name)
    return action


def add_missing_mappings(actions):
    """Maps each action that has no key yet, and saves the context only when something was added."""
    context = unreal.load_asset(IMC_PATH)
    mapped_names = [name for name, _ in read_mappings(context)]
    added = False
    for name, key_name, _ in ACTIONS:
        if name in mapped_names:
            log.append("%s already has a key" % name)
            continue
        key = unreal.Key()
        key.set_editor_property("key_name", key_name)
        context.map_key(actions[name], key)
        log.append("mapped %s to %s" % (name, key_name))
        added = True
    if added and not unreal.EditorAssetLibrary.save_loaded_asset(context, False):
        raise RuntimeError("could not save " + IMC_PATH)
    names = [name for name, _, _ in ACTIONS]
    for name, key_name in read_mappings(context):
        if name in names:
            log.append("mapping %s -> %s" % (name, key_name))


def main():
    problems = find_problems()
    if problems:
        log.extend(problems)
        log.append("STOPPED: nothing was changed")
        unreal.log_error("Quick select actions: nothing was changed. " + "; ".join(problems))
        return
    try:
        add_missing_mappings({name: ensure_action(name, description) for name, _, description in ACTIONS})
        log.append("DONE")
    except RuntimeError as error:
        log.append("STOPPED: %s" % error)
        unreal.log_error("Quick select actions: %s" % error)


main()
with open(OUT, "w") as out_file:
    out_file.write("\n".join(log))
