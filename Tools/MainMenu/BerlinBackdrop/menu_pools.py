"""Unit pools and editor helpers for the main menu battles (StartGame, the Berlin backdrop).

Imported by step3_menu.py. The pools list what the menu director may spawn per side; DA_UnitVariants adds the
combat variants. Keep the left-out notes: those units break the battles.
"""
import unreal

BP = "/Game/RTS_Survival/Blueprints/"
VARIANT_ASSET = "/Game/RTS_Survival/Blueprints/GameUI/TrainingUI/DA_UnitVariants"
# Variants that do not fight (or carry the Sdkfz 250/37 hull's track physics bug) stay out of the battles.
VARIANT_EXCLUDE = ("Ambulance", "AmmoCarrier", "AmmoStock", "Searchlight", "Sdkfz250_37", "RailBunker",
                   "CamouflagedNest", "MobileBattery")


def cls(path):
    name = path.split("/")[-1]
    return BP + path + "." + name + "_C"


# Left out: Ger_ArmoredCar_Sdkfz250_37 (its UTrackPhysicsMovement async tick reports an invalid M_TankMesh every
# physics step, 1,600+ error dialogs per battle; also seen in the turret toss demo logs).
GERMAN_VEHICLES = [cls(p) for p in [
    "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_G",
    "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/Ger_Vehicle_PanzerIV_H",
    "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_J",
    "GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIII/Ger_Vehicle_PanzerIII_M",
    "GroundVehicles/TrackBasedVehicle/Ger_Medium/Stug/Ger_Vehicle_StugIII",
    "GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherD/Ger_Vehicle_PantherD",
    "GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherG/Ger_Vehicle_PantherG",
    "GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/Ger_Vehicle_TigerH1",
    "GroundVehicles/TrackBasedVehicle/Ger_Heavy/TigerII/Ger_Vehicle_TigerII",
    "GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer38T/Ger_Vehicle_Panzer38T",
    "GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerII/Ger_Vehicle_PanzerII_F",
    "GroundVehicles/TrackBasedVehicle/Ger_Light/Hetzer/Ger_Vehicle_Hetzer",
    "GroundVehicles/TrackBasedVehicle/Ger_Light/Marder1/Ger_Vehicle_Marder",
    "GroundVehicles/TrackBasedVehicle/Ger_Medium/JagdPanzerIV70/Ger_Vehicle_JagdPanzerIV70",
    "GroundVehicles/TrackBasedVehicle/Ger_Heavy/JagdPanther/Ger_Vehicle_JagdPanther",
    "GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Puma/Ger_ArmoredCar_Puma",
    "GroundVehicles/TrackBasedVehicle/Ger_ArmoredCar/Sdkfz231/Ger_ArmoredCar_Sdkfz_231",
    "GroundVehicles/TrackBasedVehicle/Ger_Medium/Brumbar/Ger_Vehicle_Brummbar",
]]
GERMAN_SQUADS = [cls(p) for p in [
    "Squads/Ger/T2/PanzerGrenadiers/Squad_Ger_PanzerGrenadiers",
    "Squads/Ger/T2/SturmPioneer/Squad_Ger_SturmPioneers",
    "Squads/Ger/Barracks_Infantry/FlameSquad/Squad_Ger_FlameTroopers",
    "Squads/Ger/ArmoryUnlocked/Squad_Ger_HazmatVultures",
    "Squads/Ger/EliteInfantry/LightBringers/Squad_Ger_LightBringers",
]]
GERMAN_AIRCRAFT = [cls(p) for p in [
    "Aircraft/GerAircraft/BF109/Ger_Aircraft_BF109",
    "Aircraft/GerAircraft/JU_87VTO/Ger_Aircraft_StukaJu87",
]]
SOVIET_VEHICLES = [cls(p) for p in [
    "GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3476",
    "GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T3485",
    "GroundVehicles/TrackBasedVehicle/Rus_Medium/T34/Rus_Vehicle_T34E",
    "GroundVehicles/TrackBasedVehicle/Rus_Heavy/KV1/Rus_Vehicle_KV-1E",
    "GroundVehicles/TrackBasedVehicle/Rus_Heavy/KV1/Rus_Vehicle_KV-1_L11",
    "GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2/Rus_Vehicle_IS-2",
    "GroundVehicles/TrackBasedVehicle/Rus_Heavy/IS-1And-2/Rus_Vehicle_IS-1",
    "GroundVehicles/TrackBasedVehicle/Rus_Heavy/KV2/Rus_Vehicle_KV-2",
    "GroundVehicles/TrackBasedVehicle/Rus_Light/T70/Rus_Vehicle_T-70",
    "GroundVehicles/TrackBasedVehicle/Rus_Light/T26/Rus_Vehicle_T26",
    "GroundVehicles/TrackBasedVehicle/Rus_Light/BT-7/Rus_Vehicle_BT-7",
    "GroundVehicles/TrackBasedVehicle/Rus_Light/SU76/Rus_Vehicle_SU76",
    "GroundVehicles/TrackBasedVehicle/Rus_Medium/SU85/Rus_Vehicle_Su85",
    "GroundVehicles/TrackBasedVehicle/Rus_Medium/Su100/Rus_Vehicle_Su100",
    "GroundVehicles/TrackBasedVehicle/Rus_Medium/Su122/Rus_Vehicle_Su122",
    "GroundVehicles/TrackBasedVehicle/Rus_Heavy/T28/Rus_Vehicle_T-28",
    "GroundVehicles/TrackBasedVehicle/Rus_Heavy/ISU152/Rus_Vehicle_ISU152",
    "GroundVehicles/TrackBasedVehicle/Rus_ArmoredCar/BA-11/Rus_ArmoredCar_BA11",
]]
# Left out: Rus_Squad_LargeMixBasic (more soldiers than the squad spawn grid's 8 points: an error per spawn).
SOVIET_SQUADS = [cls(p) for p in [
    "Squads/Rus/Rus_Squad_Mosin",
    "Squads/Rus/Rus_Squad_SVT",
    "Squads/Rus/Rus_Squad_PTRS",
    "Squads/Rus/Rus_Squad_Fedrov",
    "Squads/Rus/Rus_Squad_HazmatBazooka",
]]
GERMAN_PITS = [cls(p) for p in [
    "Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Pak40",
    "Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Flak37",
    "Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Flak88",
    "Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Mortar",
    "Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Panzerschreck",
    "Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_Puppchen",
    "Buildings/BuildingExpansions/GerPits/Ger_BXP_GerPit_LeFH18",
    "Buildings/BuildingExpansions/GerPits/MGTower/Ger_BXP_GerMGTower",
]]
SOVIET_PITS = [cls(p) for p in [
    "Buildings/BuildingExpansions/Rus53KPit/Rus_BXP_53KPit",
    "Buildings/BuildingExpansions/RusAmpulometPit/Rus_BXP_AmpulometPit",
    "Buildings/BuildingExpansions/RusBS3Pit/Rus_BXP_BS3Pit",
    "Buildings/BuildingExpansions/RusDShKPit/Rus_BXP_DShKPit",
    "Buildings/BuildingExpansions/RusMortarPit/Rus_BXP_120MortarPit",
    "Squads/TeamWeapons/Soviet/ML20_152MM/Pit/Rus_BXP_ML20Pit",
]]
SOVIET_AIRCRAFT = [cls(p) for p in [
    "Aircraft/RusAircraft/Sturmovic/Rus_Aircraft_Sturmovic",
    "Aircraft/RusAircraft/PE2/Rus_PE2_Aircraft_3x250",
]]


def log(text):
    print(text)


def set_prop(obj, names, value):
    """Private UPROPERTYs reach python under a converted name; try the likely spellings."""
    for name in names:
        try:
            obj.set_editor_property(name, value)
            return name
        except Exception:
            continue
    raise RuntimeError("no property %s on %s" % (names, obj))


def get_prop(obj, names):
    for name in names:
        try:
            return obj.get_editor_property(name), name
        except Exception:
            continue
    raise RuntimeError("no property %s on %s" % (names, obj))


def load_classes(paths):
    classes = []
    for path in paths:
        loaded = unreal.load_class(None, path)
        if loaded is None:
            log("MISSING class " + path)
            continue
        classes.append(loaded)
    return classes


def harvest_variants():
    """Combat variants from DA_UnitVariants, split by faction: (vehicles, squads) per side."""
    asset = unreal.load_asset(VARIANT_ASSET)
    result = {"German": ([], []), "Soviet": ([], [])}
    for property_name, kind in (("m_tank_variants", 0), ("m_squad_variants", 1)):
        for entry in asset.get_editor_property(property_name).values():
            for variant in list(entry.get_editor_property("variants"))[1:]:
                unit_class = variant.get_editor_property("unit_class")
                path = unit_class.get_path_name() if unit_class is not None and hasattr(unit_class, "get_path_name") else None
                if not path or any(word in path for word in VARIANT_EXCLUDE):
                    continue
                side = "Soviet" if "/Rus" in path else "German"
                result[side][kind].append(path)
    for side, (vehicles, squads) in result.items():
        log("variants %s vehicles=%d squads=%d" % (side, len(vehicles), len(squads)))
    return result


def make_pool(vehicles, squads, aircraft, variants, pits):
    pool = unreal.RTSMenuBattleFactionPool()
    pool.set_editor_property("pits", load_classes(pits))
    pool.set_editor_property("vehicles", load_classes(vehicles))
    pool.set_editor_property("squads", load_classes(squads))
    pool.set_editor_property("aircraft", load_classes(aircraft))
    pool.set_editor_property("variant_vehicles", load_classes(variants[0]))
    pool.set_editor_property("variant_squads", load_classes(variants[1]))
    return pool


def spawn_director(actor_subsystem, opening_arena):
    director = actor_subsystem.spawn_actor_from_class(unreal.RTSMenuBattleDirector, unreal.Vector(0, 0, 500),
                                                      unreal.Rotator(roll=0.0, pitch=0.0, yaw=0.0))
    director.set_actor_label("MenuBattleDirector")
    set_prop(director, ["m_opening_arena", "M_OpeningArena"], opening_arena)
    variants = harvest_variants()
    set_prop(director, ["m_german_pool", "M_GermanPool"],
             make_pool(GERMAN_VEHICLES, GERMAN_SQUADS, GERMAN_AIRCRAFT, variants["German"], GERMAN_PITS))
    set_prop(director, ["m_soviet_pool", "M_SovietPool"],
             make_pool(SOVIET_VEHICLES, SOVIET_SQUADS, SOVIET_AIRCRAFT, variants["Soviet"], SOVIET_PITS))
    german, _ = get_prop(director, ["m_german_pool", "M_GermanPool"])
    log("director german vehicles=%d squads=%d aircraft=%d variants=%d" % (
        len(german.get_editor_property("vehicles")), len(german.get_editor_property("squads")),
        len(german.get_editor_property("aircraft")), len(german.get_editor_property("variant_vehicles"))))


def quiet_enemy_controller(actor_subsystem):
    """The menu's enemy controller owns the Soviet units but must not train, build or take them over."""
    for actor in actor_subsystem.get_all_level_actors():
        if not actor.get_class().get_name().startswith("RTS_BP_EnemyController"):
            continue
        settings, name = get_prop(actor, ["m_enemy_ai_mission_settings", "M_EnemyAIMissionSettings"])
        settings.set_editor_property("strategic_ai_thinking_start_condition",
                                     unreal.EnemyStrategicAIThinkingStartCondition.START_AFTER_MISSION_TRIGGER)
        settings.set_editor_property("allow_unit_training", False)
        settings.set_editor_property("allow_direct_control_stochastic_decision_tree", False)
        settings.set_editor_property("allow_building", False)
        set_prop(actor, [name], settings)
        tree, tree_name = get_prop(actor, ["m_stochastic_decision_tree", "M_StochasticDecisionTree"])
        if tree is None:
            tree = unreal.new_object(unreal.StochasticDecisionTree, outer=actor)
            set_prop(actor, [tree_name], tree)
        log("enemy controller %s quieted, tree=%s" % (actor.get_actor_label(), tree))
