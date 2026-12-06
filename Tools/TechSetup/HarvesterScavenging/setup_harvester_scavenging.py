"""Creates and wires the assets of the campaign technology Harvester Scavenging (Tech_HarvesterScavenging).

Steps (each idempotent; run again after a failure):
  icon      import T_TechIcon_HarvesterScavenging next to the other tech icons (settings copied from Spall Liners)
  assets    BP_Beh_Tech_HarvesterScavenging (buff icon + texts) and TEBP_Ger_HarvesterScavenging
  buffs     buff icon entry in DA_BehaviourUI
  techmap   Tech_HarvesterScavenging -> TEBP entry in RTS_BP_PlayerController GetPlayerTechs (C++ console command)
Not done on purpose: research rows in Buttons_DataTableb and BXP research slots. Technologies are bought on the
campaign tech wheel (WorldCampaignTechSettings holds the wheel's name, text, icon and effect class).
Headless, while no other editor has these assets loaded:
  UnrealEditor-Win64-DebugGame-Cmd.exe RTS_Survival.uproject -run=pythonscript -unattended -nullrhi
      -script="D:/UE5Projects/RTS_Survival/Source/Tools/TechSetup/HarvesterScavenging/setup_harvester_scavenging.py all"
The icon PNG comes from compose_tech_icons.py --harvester-scavenging (Blender AbilityIcons/Technologies/tools).
"""
import sys

import unreal

ICON_NAME = "T_TechIcon_HarvesterScavenging"
ICON_SOURCE = f"D:/Blender/BlenderProjects/BlenderTanks/AbilityIcons/Technologies/NoAIGen/{ICON_NAME}.png"
ICON_FOLDER = "/Game/RTS_Survival/Textures/GameUI/TechTree/GerTech"
ICON_SETTINGS_TEMPLATE = ICON_FOLDER + "/T_TechIcon_Spall_Liners"
TECH_FOLDER = "/Game/RTS_Survival/Blueprints/TechTree/GerTechs/HarvesterScavenging"
BEHAVIOUR_NAME = "BP_Beh_Tech_HarvesterScavenging"
EFFECT_NAME = "TEBP_Ger_HarvesterScavenging"
BEHAVIOUR_UI = "/Game/RTS_Survival/Blueprints/GameUI/BehaviourUI/DA_BehaviourUI"
CONTROLLER = "/Game/RTS_Survival/Blueprints/Player/RTS_BP_PlayerController"
CONTROLLER_TECH_GRAPH = "GetPlayerTechs"
TECH_ENUM = "Tech_HarvesterScavenging"
BUFF_ICON_ENUM = "TechHarvesterScavenging"
BUFF_TITLE = "Harvester Scavenging"
BUFF_TEXT = "Can scavenge wrecks and crates with its saw"

FAILURES = []


def log(message):
    unreal.log("HARVSCAV_SETUP " + message)


def fail(message):
    FAILURES.append(message)
    unreal.log_error("HARVSCAV_SETUP_FAIL " + message)


def enum_value(enum_class, cpp_name):
    wanted = cpp_name.replace("_", "").lower()
    for attribute in dir(enum_class):
        if attribute.isupper() and attribute.replace("_", "").lower() == wanted:
            return getattr(enum_class, attribute)
    raise RuntimeError(f"{enum_class.__name__} has no {cpp_name}; is this editor running the new C++?")


def save(asset, label):
    package = asset.get_path_name().split(".")[0]
    if not unreal.EditorAssetLibrary.save_asset(package, only_if_is_dirty=False):
        fail(f"save {label} ({package}) - another editor probably has it loaded")
        return False
    log(f"saved {label}")
    return True


def step_icon():
    task = unreal.AssetImportTask()
    task.filename = ICON_SOURCE
    task.destination_path = ICON_FOLDER
    task.destination_name = ICON_NAME
    task.automated = True
    task.replace_existing = True
    task.save = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(f"{ICON_FOLDER}/{ICON_NAME}")
    if texture is None:
        fail(f"icon import {ICON_NAME}")
        return
    template = unreal.load_asset(ICON_SETTINGS_TEMPLATE)
    for prop in ("compression_settings", "lod_group", "srgb", "mip_gen_settings", "never_stream"):
        texture.set_editor_property(prop, template.get_editor_property(prop))
    save(texture, ICON_NAME)


def create_blueprint(name, parent_class):
    path = f"{TECH_FOLDER}/{name}"
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        blueprint = unreal.load_asset(path)
    else:
        factory = unreal.BlueprintFactory()
        factory.set_editor_property("parent_class", parent_class)
        blueprint = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, TECH_FOLDER, unreal.Blueprint,
                                                                            factory)
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    return blueprint


def default_object(blueprint):
    return unreal.get_default_object(unreal.BlueprintEditorLibrary.generated_class(blueprint))


def step_assets():
    behaviour = create_blueprint(BEHAVIOUR_NAME, unreal.Behaviour)
    cdo = default_object(behaviour)
    cdo.set_editor_property("BehaviourIcon", enum_value(unreal.BehaviourIcon, BUFF_ICON_ENUM))
    cdo.set_editor_property("M_TitleText", f"<Text_Title>{BUFF_TITLE}</>")
    cdo.set_editor_property("M_DisplayText", BUFF_TEXT)
    cdo.set_editor_property("M_BuffType", unreal.BuffDebuffType.BUFF)
    cdo.set_editor_property("BehaviourLifeTime", unreal.BehaviourLifeTime.PERMANENT)
    cdo.set_editor_property("BehaviourStackRule", unreal.BehaviourStackRule.NONE)
    cdo.set_editor_property("M_MaxStackCount", 1)
    unreal.BlueprintEditorLibrary.compile_blueprint(behaviour)
    save(behaviour, BEHAVIOUR_NAME)

    effect = create_blueprint(EFFECT_NAME, unreal.TE_HarvesterScavenging)
    effect_cdo = default_object(effect)
    effect_cdo.set_editor_property("BehaviourClassToApply", unreal.BlueprintEditorLibrary.generated_class(behaviour))
    unreal.BlueprintEditorLibrary.compile_blueprint(effect)
    save(effect, EFFECT_NAME)
    if default_object(effect).get_editor_property("Technology") != enum_value(unreal.Technology, TECH_ENUM):
        fail(f"{EFFECT_NAME} technology does not match {TECH_ENUM}")


def step_buffs():
    asset = unreal.load_asset(BEHAVIOUR_UI)
    styles = asset.get_editor_property("BehaviourIconStyles")
    style = unreal.BehaviourIconWidgetStyle()
    style.set_editor_property("IconTexture", unreal.load_asset(f"{ICON_FOLDER}/{ICON_NAME}"))
    styles[enum_value(unreal.BehaviourIcon, BUFF_ICON_ENUM)] = style
    asset.set_editor_property("BehaviourIconStyles", styles)
    save(asset, "DA_BehaviourUI")


def step_techmap():
    effect = f"{TECH_FOLDER}/{EFFECT_NAME}.{EFFECT_NAME}_C"
    command = f"RTS.TechSetup.AddMakeMapEntries {CONTROLLER} {CONTROLLER_TECH_GRAPH} {TECH_ENUM}={effect}"
    unreal.SystemLibrary.execute_console_command(None, command)
    log("techmap command sent; see RTS_TECH_SETUP RESULT in the log")


STEPS = {"icon": step_icon, "assets": step_assets, "buffs": step_buffs, "techmap": step_techmap}
ORDER = ["icon", "assets", "buffs", "techmap"]


def main(arguments):
    selected = ORDER if not arguments or arguments[0] == "all" else arguments
    for step in selected:
        log(f"step {step}")
        try:
            STEPS[step]()
        except Exception as error:  # noqa: BLE001 - one failing step must not hide the others
            fail(f"step {step} raised {error!r}")
    log("RESULT " + ("PASS" if not FAILURES else "FAIL " + " | ".join(FAILURES)))


if __name__ == "__main__":
    main(sys.argv[1:])
