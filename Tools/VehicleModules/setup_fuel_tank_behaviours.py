"""Creates and wires the display-only behaviours of the fuel tank vehicle module.

  apply     Beh_DamagedFuelTank + Beh_DestroyedFuelTank (panel icon + texts, no stat effect), their slots in
            DA_VehicleModules and their icons in DA_BehaviourUI; idempotent
  verify    read-only check of the saved assets; run it in a fresh process after apply
The fire chance itself lives in C++ (FuelFire in VehicleModuleBalance.h); these behaviours only tell the player.
Headless, while no other editor is saving these assets:
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -unattended -nullrhi
      -script="D:/UE5Projects/RTS_Survival/Source/Tools/VehicleModules/setup_fuel_tank_behaviours.py apply"
"""
import sys

import unreal

MODULE_FOLDER = "/Game/RTS_Survival/Blueprints/GroundVehicles/ModuleSystem"
BEHAVIOUR_FOLDER = MODULE_FOLDER + "/ModuleDmgBehs"
MODULE_DATA = MODULE_FOLDER + "/DA_VehicleModules"
BEHAVIOUR_UI = "/Game/RTS_Survival/Blueprints/GameUI/BehaviourUI/DA_BehaviourUI"
TEXTURE_FOLDER = "/Game/RTS_Survival/Blueprints/GameUI/InLevelAttachmentWidgets/Textures"

STATES = [
    dict(name="Beh_DamagedFuelTank", icon="DamagedFuelTank", slot="DamagedBehaviourClass",
         texture="T_DamagedFuelTank_NoAIGen", title="<Text_Title>Damaged Fuel Tank</>",
         text="Fuel is leaking: higher risk of fuel fires."),
    dict(name="Beh_DestroyedFuelTank", icon="DestroyedFuelTank", slot="DestroyedBehaviourClass",
         texture="T_DestroyedFuelTank_NoAIGen", title="<Text_Title>Destroyed Fuel Tank</>",
         text="The fuel tank has ruptured: very high risk of fuel fire."),
]

FAILURES = []


def log(message):
    unreal.log("FUELTANK " + message)


def check(is_ok, message):
    if is_ok:
        log("OK " + message)
        return
    FAILURES.append(message)
    unreal.log_error("FUELTANK_FAIL " + message)


def enum_value(enum_class, cpp_name):
    wanted = cpp_name.lower()
    for attribute in dir(enum_class):
        if attribute.isupper() and attribute.replace("_", "").lower() == wanted:
            return getattr(enum_class, attribute)
    raise RuntimeError(f"{enum_class.__name__} has no {cpp_name}; is this editor running the current C++?")


def save(package):
    check(unreal.EditorAssetLibrary.save_asset(package, only_if_is_dirty=False), "save " + package)


def generated_class(package):
    return unreal.BlueprintEditorLibrary.generated_class(unreal.load_asset(package))


def create_behaviour(state):
    package = f"{BEHAVIOUR_FOLDER}/{state['name']}"
    if unreal.EditorAssetLibrary.does_asset_exist(package):
        blueprint = unreal.load_asset(package)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", unreal.VehicleModuleBehaviour)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
            state["name"], BEHAVIOUR_FOLDER, unreal.Blueprint, factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    cdo = unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))
    cdo.set_editor_property("BehaviourIcon", enum_value(unreal.BehaviourIcon, state["icon"]))
    cdo.set_editor_property("M_TitleText", state["title"])
    cdo.set_editor_property("M_DisplayText", state["text"])
    cdo.set_editor_property("M_BuffType", unreal.BuffDebuffType.DEBUFF)
    # Same lifetime and stacking as the transmission and engine behaviours; the module slot removes it on repair.
    cdo.set_editor_property("BehaviourLifeTime", unreal.BehaviourLifeTime.PERMANENT)
    cdo.set_editor_property("BehaviourStackRule", unreal.BehaviourStackRule.EXCLUSIVE)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    save(package)


def describe_modules(modules):
    return {str(key): value.export_text() for key, value in modules.items()}


def describe_styles(styles):
    return {str(key): value.export_text() for key, value in styles.items()}


def apply():
    for state in STATES:
        create_behaviour(state)
    if FAILURES:
        return

    module_data = unreal.load_asset(MODULE_DATA)
    fuel_tank = enum_value(unreal.VehicleModuleTypes, "FuelTank")
    modules = module_data.get_editor_property("ModulesByType")
    before = describe_modules(modules)
    entry = modules[fuel_tank].copy()
    # The slots are EditDefaultsOnly, which Python refuses to set on a struct instance; text import is allowed.
    slots = ",".join(f"{state['slot']}=\"{generated_class(BEHAVIOUR_FOLDER + '/' + state['name']).get_path_name()}\""
                     for state in STATES)
    textures = ",".join(f"{slot}=\"{entry.get_editor_property(slot).get_path_name()}\""
                        for slot in ("DamagedTexture", "DestroyedTexture"))
    check(entry.import_text(f"({textures},{slots})"), "import fuel tank entry")
    modules[fuel_tank] = entry
    module_data.set_editor_property("ModulesByType", modules)
    after = describe_modules(module_data.get_editor_property("ModulesByType"))
    changed = [key for key in after if after[key] != before.get(key)]
    check(before.keys() == after.keys() and all("FUEL_TANK" in key for key in changed),
          f"only the fuel tank entry changed ({changed})")

    behaviour_ui = unreal.load_asset(BEHAVIOUR_UI)
    styles = behaviour_ui.get_editor_property("BehaviourIconStyles")
    before = describe_styles(styles)
    for state in STATES:
        style = unreal.BehaviourIconWidgetStyle()
        style.set_editor_property("IconTexture", unreal.load_asset(f"{TEXTURE_FOLDER}/{state['texture']}"))
        styles[enum_value(unreal.BehaviourIcon, state["icon"])] = style
    behaviour_ui.set_editor_property("BehaviourIconStyles", styles)
    after = describe_styles(behaviour_ui.get_editor_property("BehaviourIconStyles"))
    changed = [key for key in after if after[key] != before.get(key)]
    check(all(key in after for key in before) and all("FUEL_TANK" in key for key in changed),
          f"only fuel tank icons changed ({changed}); {len(before)} -> {len(after)} entries")
    if FAILURES:
        return
    save(MODULE_DATA)
    save(BEHAVIOUR_UI)


def verify():
    modules = unreal.load_asset(MODULE_DATA).get_editor_property("ModulesByType")
    styles = unreal.load_asset(BEHAVIOUR_UI).get_editor_property("BehaviourIconStyles")
    for key, value in modules.items():
        for slot in ("DamagedTexture", "DestroyedTexture", "DamagedBehaviourClass", "DestroyedBehaviourClass"):
            assigned = value.get_editor_property(slot)
            if "NONE" not in str(key):
                check(assigned is not None, f"{key} {slot} = {assigned.get_name() if assigned else None}")
    fuel_entry = modules[enum_value(unreal.VehicleModuleTypes, "FuelTank")]
    for state in STATES:
        module_class = generated_class(f"{BEHAVIOUR_FOLDER}/{state['name']}")
        check(fuel_entry.get_editor_property(state["slot"]) == module_class, f"{state['slot']} is {state['name']}")
        cdo = unreal.get_default_object(module_class)
        check(isinstance(cdo, unreal.VehicleModuleBehaviour), state["name"] + " is a module behaviour")
        icon = enum_value(unreal.BehaviourIcon, state["icon"])
        check(cdo.get_editor_property("BehaviourIcon") == icon, f"{state['name']} icon {icon}")
        check(cdo.get_editor_property("M_TitleText") == state["title"], state["name"] + " title")
        check(cdo.get_editor_property("M_DisplayText") == state["text"], state["name"] + " text")
        check(cdo.get_editor_property("M_BuffType") == unreal.BuffDebuffType.DEBUFF, state["name"] + " debuff")
        texture = styles[icon].get_editor_property("IconTexture") if icon in styles else None
        check(texture is not None and texture.get_name() == state["texture"], f"{state['name']} panel icon texture")


step = sys.argv[-1]
{"apply": apply, "verify": verify}[step]()
log(f"DONE {step} failures={len(FAILURES)}")
