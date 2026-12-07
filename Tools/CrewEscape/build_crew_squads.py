"""Builds the two tank crew squads that bail out of vehicle wrecks (Source/Docs/Units/Vehicles/VehicleCrewEscape.md).
Idempotent. Needs an editor DLL that knows ESquadSubtype::Squad_Ger_TankCrew / Squad_Rus_TankCrew.

Headless:
  UnrealEditor-Cmd.exe RTS_Survival.uproject -run=pythonscript -script=<this file> -unattended -nopause -nosplash
      -nullrhi -DisablePlugins=Fab,BpGeneratorUltimate

  Squad_Ger_TankCrew   copy of Squad_Ger_Scavengers: MP 40, Mauser pistol, MP 40, Mauser pistol (Scavenger units as is)
  Rus_Inf_TankCrew_PPSH / _Pistol   copies of Rus_Inf_Mosin with the PPSh-41 / M1895 revolver
  Squad_Rus_TankCrew   copy of Rus_Squad_Mosin: PPSh, revolver, PPSh, revolver
The escape spawns as many of the first squad units as there are survivors (ASquadController::KeepFirstSquadUnitClasses),
so the order alternates submachine gun and pistol. Health, cost and abilities come from C++ (CPPGameState squad data).
"""
import os
import time

import unreal

SQUADS = "/Game/RTS_Survival/Blueprints/Squads"
SCAV = SQUADS + "/Ger/Barracks_Infantry/Scavengers"
RUS_BASIC = SQUADS + "/SquadUnits/Rus/RusBasic"
GER_ROOT = SQUADS + "/Ger/TankCrew"
RUS_ROOT = SQUADS + "/Rus/TankCrew"
GER_SQUAD = GER_ROOT + "/Squad_Ger_TankCrew"
RUS_SQUAD = RUS_ROOT + "/Squad_Rus_TankCrew"
RUS_PPSH = RUS_ROOT + "/Rus_Inf_TankCrew_PPSH"
RUS_PISTOL = RUS_ROOT + "/Rus_Inf_TankCrew_Pistol"
RUS_UNITS = {
    RUS_PPSH: SQUADS + "/InfantryWeapons/Russian/PPSH-41/Rus_Weapon_PPSH-41",
    RUS_PISTOL: SQUADS + "/InfantryWeapons/Russian/M1895/Rus_Weapon_M1985",
}
GER_COMPOSITION = (SCAV + "/Ger_Inf_Scavenger", SCAV + "/Ger_Inf_ScavengerPistol") * 2
RUS_COMPOSITION = (RUS_PPSH, RUS_PISTOL) * 2

eal = unreal.EditorAssetLibrary
sds = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
BFL = unreal.SubobjectDataBlueprintFunctionLibrary
LOG = "[CrewSquads] "
FAILURES = []


def disk_path(asset_path):
    content = unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_content_dir())
    return os.path.join(content, asset_path[len("/Game/"):] + ".uasset")


def save(path, retries=4):
    file_path = disk_path(path)
    for attempt in range(retries):
        before = os.path.getmtime(file_path) if os.path.exists(file_path) else 0.0
        eal.save_asset(path, only_if_is_dirty=False)
        after = os.path.getmtime(file_path) if os.path.exists(file_path) else 0.0
        if after > before:
            print(LOG + "saved", path.split("/")[-1])
            return True
        print(LOG + "save did not reach disk, retry", attempt, path)
        time.sleep(5)
    FAILURES.append("save " + path)
    print(LOG + "SAVE FAILED", path)
    return False


def duplicate(source, target):
    if not eal.does_asset_exist(target):
        print(LOG + "dup", source.split("/")[-1], "->", target.split("/")[-1], eal.duplicate_asset(source, target))
    return unreal.load_asset(target)


def component(bp, name):
    for h in sds.k2_gather_subobject_data_for_blueprint(bp):
        obj = BFL.get_object_for_blueprint(BFL.get_data(h), bp)
        if obj is not None and obj.get_name().startswith(name):
            return obj
    raise RuntimeError("no component " + name + " on " + bp.get_name())


def class_of(path):
    return unreal.load_asset(path).generated_class()


def build_rus_units():
    for target, weapon in RUS_UNITS.items():
        bp = duplicate(RUS_BASIC + "/Rus_Inf_Mosin", target)
        bp.modify()
        component(bp, "Weapon").set_editor_property("child_actor_class", class_of(weapon))
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        save(target)


def set_squad_defaults(bp, key, units):
    cdo = unreal.get_default_object(bp.generated_class())
    cdo.set_editor_property("Squad Subtype", key)
    cdo.set_editor_property("SquadUnitClasses", units)


def build_squad(source, target, key, composition):
    bp = duplicate(source, target)
    bp.modify()
    units = [class_of(u) for u in composition]
    set_squad_defaults(bp, key, units)
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    # A compile after the CDO edit can re-dirty the package: set again and save after the last compile.
    set_squad_defaults(bp, key, units)
    save(target)


def report():
    for target in RUS_UNITS:
        weapon = component(unreal.load_asset(target), "Weapon").get_editor_property("child_actor_class")
        print(LOG + target.split("/")[-1], "weapon", weapon.get_name() if weapon else None)
    for squad in (GER_SQUAD, RUS_SQUAD):
        cdo = unreal.get_default_object(unreal.load_asset(squad).generated_class())
        print(LOG + squad.split("/")[-1], "subtype", cdo.get_editor_property("Squad Subtype"),
              "units", [c.get_name() for c in cdo.get_editor_property("SquadUnitClasses")])


def run():
    build_rus_units()
    build_squad(SCAV + "/Squad_Ger_Scavengers", GER_SQUAD, unreal.SquadSubtype.SQUAD_GER_TANK_CREW, GER_COMPOSITION)
    build_squad(SQUADS + "/Rus/Rus_Squad_Mosin", RUS_SQUAD, unreal.SquadSubtype.SQUAD_RUS_TANK_CREW, RUS_COMPOSITION)
    report()
    print(LOG + ("DONE OK" if not FAILURES else "DONE WITH FAILURES " + ", ".join(FAILURES)))


run()
