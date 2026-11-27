"""2026-11-26: BP_IntroTest_StartAtCounterattack (AMissionTestStartAtStage child) for Ger_IntroMission (re-runnable).

Placed in the intro map it starts the map at Mission_Intro_SovietCounterattack: the six earlier stages are skipped
(counted as completed), the seven "secure the line" buildings and the radixite gate are killed, all Soviet units are
removed, the HQ stands at the base-building stage's spot with its 1000 R / 400 M bonus, and the player gets the
hangar panzers + ridge reinforcements of the faction played (values copied from the mission Blueprints 2026-11-26).
The map itself is not touched: the user places the actor.

Run headless (Development DLL):
  UnrealEditor-Cmd.exe <uproject> -run=pythonscript -script=<this file> -nullrhi -unattended -nosplash
  -DisablePlugins=Fab,BpGeneratorUltimate -NoLiveCoding
"""
import os

import unreal

FOLDER = "/Game/RTS_Survival/Maps/GerMissions/Ger_IntroMission"
NAME = "BP_IntroTest_StartAtCounterattack"
MISSIONS = "/Game/RTS_Survival/Blueprints/Missions/GerCampaign/IntroMission/"
VEH = "/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/"
OUT = unreal.Paths.project_saved_dir() + "IntroMission/test_start_counterattack.txt"
LINES = []

SKIP = ["Mission_Intro_MoveTo", "Mission_Intro_SovietPatrols", "Mission_Intro_HangarT26s", "Mission_Intro_RidgeArmor",
        "Mission_Intro_ClearSovietRig", "Mission_Intro_BaseBuilding"]
START = "Mission_Intro_SovietCounterattack"
STRIKE = (["Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F_SpacedArmor"] * 4
          + ["Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J"] * 3
          + ["Ger_Medium/PanzerIII/Flak41/Ger_Vehicle_PanzerIII_AA_Flak41"] * 2
          + ["Ger_Light/Wespe/Ger_Vehicle_Wespe"]
          + ["Ger_Heavy/PantherD/Ger_Vehicle_PantherD"] * 2)
OTHER = (["Ger_Light/PanzerII_Luchs/Ger_Vehicle_PanzerII_Luchs_SpacedArmor"] * 4
         + ["Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_F1"] * 3
         + ["Ger_ArmoredCar/Sdkfz7_Flak/Ger_Vehicle_Sdkfz7Flak_Flak36"] * 2
         + ["Ger_Medium/Brumbar/Ger_Vehicle_Brummbar"]
         + ["Ger_Heavy/Tiger/Ger_Vehicle_TigerH1"] * 2)
GATE_CLASS = "/Game/RTS_Survival/Blueprints/Buildings/Walls/RusWalls/Gates/BP_RusWallGateA.BP_RusWallGateA_C"


def log(msg):
    LINES.append(str(msg))
    unreal.log("TEST_START_BP " + str(msg))


def bp_class(path, name):
    cls = unreal.load_class(None, "%s%s.%s_C" % (path, name, name.split("/")[-1]))
    if cls is None:
        raise RuntimeError("class not found: " + path + name)
    return cls


def vehicle_text(rel_paths):
    entries = []
    for rel in rel_paths:
        leaf = rel.split("/")[-1]
        full = "%s%s.%s_C" % (VEH, rel, leaf)
        if unreal.load_class(None, full) is None:
            raise RuntimeError("vehicle class not found: " + full)
        entries.append('"%s"' % full)
    return "(%s)" % ",".join(entries)


def create_or_load():
    path = FOLDER + "/" + NAME
    if unreal.EditorAssetLibrary.does_asset_exist(path):
        log("exists, updating " + path)
        return unreal.load_asset(path)
    factory = unreal.BlueprintFactory()
    factory.set_editor_property("parent_class", unreal.MissionTestStartAtStage)
    asset = unreal.AssetToolsHelpers.get_asset_tools().create_asset(NAME, FOLDER, unreal.Blueprint, factory)
    log("created " + path)
    return asset


def main():
    blueprint = create_or_load()
    cls = unreal.load_class(None, "%s/%s.%s_C" % (FOLDER, NAME, NAME))
    cdo = unreal.get_default_object(cls)
    cdo.set_editor_property("start_at_mission_class", bp_class(MISSIONS, START))
    cdo.set_editor_property("mission_classes_to_skip", [bp_class(MISSIONS, name) for name in SKIP])
    spot = unreal.MissionTestKillSpot()
    spot.set_editor_property("actor_class", unreal.load_class(None, GATE_CLASS))
    spot.set_editor_property("location", unreal.Vector(630.0, -4252.0, 0.0))
    spot.set_editor_property("radius", 1500.0)
    cdo.set_editor_property("kill_spots", [spot])
    cdo.set_editor_property("hq_location", unreal.Vector(1450.0, 300.0, 540.0))
    cdo.set_editor_property("hq_rotation", unreal.Rotator(0.0, 0.0, 0.0))
    bonus = cdo.get_editor_property("hq_resource_bonus")
    bonus.import_text("(ResourceCosts=((Resource_Radixite, 1000),(Resource_Metal, 400)))")
    cdo.set_editor_property("hq_resource_bonus", bonus)
    cdo.set_editor_property("vehicle_spawn_centre", unreal.Vector(250.0, 300.0, 540.0))
    for prop, rel_paths in (("strike_division_vehicles", STRIKE), ("other_faction_vehicles", OTHER)):
        # Python takes loaded classes for a TSoftClassPtr array (a SoftClassPath is refused).
        classes = []
        for rel in rel_paths:
            full = "%s%s.%s_C" % (VEH, rel, rel.split("/")[-1])
            loaded = unreal.load_class(None, full)
            if loaded is None:
                raise RuntimeError("vehicle class not found: " + full)
            classes.append(loaded)
        cdo.set_editor_property(prop, classes)
        readback = cdo.get_editor_property(prop)
        if len(readback) != len(rel_paths) or any(entry is None for entry in readback):
            raise RuntimeError("%s did not apply: %s" % (prop, readback))
        log("%s: %s" % (prop, [entry.get_name() for entry in readback]))
    unreal.BlueprintEditorLibrary.compile_blueprint(blueprint)
    log("skip: %s" % [c.get_name() for c in cdo.get_editor_property("mission_classes_to_skip")])
    log("start: %s" % cdo.get_editor_property("start_at_mission_class").get_name())
    log("bonus: %s" % cdo.get_editor_property("hq_resource_bonus").export_text())
    log("saved: %s" % unreal.EditorAssetLibrary.save_loaded_asset(blueprint, False))


try:
    main()
except Exception as error:  # noqa: BLE001 - headless: the log file is the only output
    log("FAILED: %s" % error)
finally:
    os.makedirs(os.path.dirname(OUT), exist_ok=True)
    with open(OUT, "w", encoding="utf-8") as handle:
        handle.write("\n".join(LINES) + "\n")
