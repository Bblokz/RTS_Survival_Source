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

# Owner 2026-12-25: a bailed-out crew repairs, it never builds. The squad card's repair button needs a
# RepairComponent on every soldier; the build buttons come from these squad components.
BUILD_COMPONENTS = ("FieldConstructHedgehog", "FieldConstructBarbedWire")
REPAIR_SOURCE = SCAV + "/Ger_Inf_Scavenger"
REPAIR_PROPERTIES = ("repair_acceptance_radius", "repair_effect", "repair_effect_socket_name", "repair_equipment",
                     "repair_equipment_socket_name", "repair_mlt")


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


def subobjects(bp):
    """(handle, template object) of every subobject; the first is the actor itself."""
    return [(h, BFL.get_object_for_blueprint(BFL.get_data(h), bp))
            for h in sds.k2_gather_subobject_data_for_blueprint(bp)]


def find_of_class(bp, cls):
    return next((obj for _, obj in subobjects(bp) if obj is not None and obj.get_class() == cls), None)


def add_repair_component(bp):
    source_bp = unreal.load_asset(REPAIR_SOURCE)
    source = next((obj for _, obj in subobjects(source_bp)
                   if obj is not None and obj.get_class().get_name() == "RepairComponent"), None)
    if source is None:
        raise RuntimeError("no RepairComponent on " + REPAIR_SOURCE)
    target = find_of_class(bp, source.get_class())
    if target is None:
        params = unreal.AddNewSubobjectParams(parent_handle=subobjects(bp)[0][0], new_class=source.get_class(),
                                              blueprint_context=bp)
        handle, fail_reason = sds.add_new_subobject(params)
        if not BFL.is_handle_valid(handle):
            raise RuntimeError("could not add RepairComponent to %s: %s" % (bp.get_name(), fail_reason))
        sds.rename_subobject(handle, unreal.Text("RepairComponent"))
        unreal.BlueprintEditorLibrary.compile_blueprint(bp)
        target = find_of_class(bp, source.get_class())
    for name in REPAIR_PROPERTIES:
        target.set_editor_property(name, source.get_editor_property(name))


def remove_build_components(path):
    bp = unreal.load_asset(path)
    handles = subobjects(bp)
    doomed = [h for h, obj in handles if obj is not None and obj.get_name().startswith(BUILD_COMPONENTS)]
    if not doomed:
        return
    bp.modify()
    print(LOG + "removed build components:", sds.delete_subobjects(handles[0][0], doomed, bp))
    unreal.BlueprintEditorLibrary.compile_blueprint(bp)
    save(path)


def build_rus_units():
    for target, weapon in RUS_UNITS.items():
        bp = duplicate(RUS_BASIC + "/Rus_Inf_Mosin", target)
        bp.modify()
        component(bp, "Weapon").set_editor_property("child_actor_class", class_of(weapon))
        add_repair_component(bp)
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
        bp = unreal.load_asset(target)
        weapon = component(bp, "Weapon").get_editor_property("child_actor_class")
        print(LOG + target.split("/")[-1], "weapon", weapon.get_name() if weapon else None, "repair",
              [(obj.get_editor_property("repair_mlt"), obj.get_editor_property("repair_equipment").get_name())
               for _, obj in subobjects(bp) if obj is not None and obj.get_class().get_name() == "RepairComponent"])
    print(LOG + "Ger crew build components", [obj.get_name() for _, obj in subobjects(unreal.load_asset(GER_SQUAD))
                                             if obj is not None and obj.get_name().startswith(BUILD_COMPONENTS)])
    for squad in (GER_SQUAD, RUS_SQUAD):
        cdo = unreal.get_default_object(unreal.load_asset(squad).generated_class())
        print(LOG + squad.split("/")[-1], "subtype", cdo.get_editor_property("Squad Subtype"),
              "units", [c.get_name() for c in cdo.get_editor_property("SquadUnitClasses")])


def run():
    build_rus_units()
    build_squad(SCAV + "/Squad_Ger_Scavengers", GER_SQUAD, unreal.SquadSubtype.SQUAD_GER_TANK_CREW, GER_COMPOSITION)
    remove_build_components(GER_SQUAD)
    build_squad(SQUADS + "/Rus/Rus_Squad_Mosin", RUS_SQUAD, unreal.SquadSubtype.SQUAD_RUS_TANK_CREW, RUS_COMPOSITION)
    report()
    print(LOG + ("DONE OK" if not FAILURES else "DONE WITH FAILURES " + ", ".join(FAILURES)))


run()
