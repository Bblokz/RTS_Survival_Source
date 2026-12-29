"""The hand-written part of the unit descriptions: what a unit does that its weapons, stats and abilities do not say.

Rules (Docs/UI/UnitDescriptions.md): one fact per line, at most six words or a number with its unit, no opinions, nothing
the panel already shows (weapon, armor, speed, ability names, energy, room for expansions, build time).
Keys are training option names (Train_...) and building expansion type names. Rerun fill_unit_descriptions.py after a change.
"""

# Icon key -> texture. Names without a slash are the panel's own (Textures/GameUI/UnitDescription).
TACTICAL = "/Game/RTS_Survival/Textures/GameUI/UnitIcons/Tactical/Placard/T_TacPlacard_"
OWN = "/Game/RTS_Survival/Textures/GameUI/UnitDescription/"
ICONS = {
    "stop_light": OWN + "T_UD_StopLight", "stop_medium": OWN + "T_UD_StopMedium", "stop_infantry": OWN + "T_UD_StopInfantry",
    "cover": OWN + "T_UD_Cover", "crush_heavy": OWN + "T_UD_CrushHeavy", "crush_vehicle": OWN + "T_UD_CrushVehicle",
    "slots": OWN + "T_UD_ExpansionSlots", "crew": OWN + "T_UD_Crew", "blast": OWN + "T_UD_Blast", "cross": OWN + "T_UD_Cross",
    "range": TACTICAL + "RangeProviderClass_ICon_V2", "energy": TACTICAL + "EnergyBuilidngClass_Icon_V2",
    "tech": TACTICAL + "ResearchBuilding_teal", "repair": TACTICAL + "RepairAuraClass_V2",
    "radixite": TACTICAL + "RadixiteStorageClass_Icon_V2", "metal": TACTICAL + "MetalStorageClass_Icon_V2",
    "engineer": TACTICAL + "EngineerClass_Icon_V2", "cooldown": TACTICAL + "RocketAbiltyClass_ICon_V3_teal",
    "cheaper": TACTICAL + "HQ_Icon_teal", "rocket": TACTICAL + "RocketWeaponClass_Icon_V2",
    "medium_tank": TACTICAL + "MediumTankClass_Icon_V2", "garrison": TACTICAL + "CargoGarrisionClass_Icon_teal",
    "drop_off": TACTICAL + "ResourceDropOff_Icon_hazardyellow_steelblue_oxidered",
    "infantry": TACTICAL + "AssaultClass_Icon_V3", "elite": TACTICAL + "CommandoClass_Icon_V3",
    "flame": TACTICAL + "FlameClass_Icon", "laser": TACTICAL + "LaserClass_Icon", "bunker": TACTICAL + "HQ_Icon",
    "aircraft": TACTICAL + "CASAircraftClass_Icon_V3_Clean", "artillery": TACTICAL + "ArtilleryClass_Icon_V3",
}

EFFECTS = {
    # Trucks. Energy and room for expansions are added by the game from the unit tables.
    "Train_Nomadic_GerHq": [("drop_off", "2 drop-off bays")],
    "Train_Nomadic_GerRefinery": [("radixite", "1 drop-off bay: Radixite")],
    "Train_Nomadic_GerMetalVault": [("metal", "1 drop-off bay: metal")],
    "Train_Nomadic_GerCommunicationCenter": [("tech", "Unlocks tier 2 buildings")],

    # Vehicles.
    "Train_Tank_PzIII_J_Commander": [("elite", "Raises morale of nearby tanks")],
    "Train_Tank_Sdkfz251": [("garrison", "Two squads fire from inside")],
    "Train_Tank_Sdkfz250": [("garrison", "One squad fires from inside")],
    "Train_Tank_Sdkfz251_Transport": [("garrison", "Carries infantry")],
    "Train_Tank_PzIV_F1": [("artillery", "Fires over cover")],
    "Train_Tank_Sdkfz_232_3": [("artillery", "Fires over cover")],
    "Train_Tank_Brumbar": [("artillery", "Fires over cover")],
    "Train_Tank_Sdkfz251_Mortar": [("artillery", "Fires over cover")],
    "Train_Tank_PanzerV_III": [("laser", "More damage to heavy armor")],
    "Train_Tank_M3_Halftrack": [("garrison", "Two squads fire from inside")],
    "Train_Aircraft_Bf109": [("aircraft", "Returns to base to reload")],
    "Train_Aircraft_Horten229": [("aircraft", "Returns to base to reload")],
    "Train_Aircraft_Ju87": [("aircraft", "Returns to base to reload")],
    "Train_Aircraft_Me410": [("aircraft", "Returns to base to reload")],
    "Train_Squad_Ger_LightBringers": [("laser", "More damage to heavy armor")],
    "Train_Squad_Ger_GrW42_80mm": [("artillery", "Fires over cover")],

    # Obstacles and trenches.
    "BTX_GerHedgehogLine": [("stop_light", "Stops light vehicles"), ("stop_medium", "Stops medium vehicles"),
                            ("cover", "Provides cover"), ("crush_heavy", "Crushed by heavy tanks")],
    "BTX_GerBarbedWireLine": [("stop_infantry", "Stops infantry"), ("crush_vehicle", "Crushed by vehicles")],
    "BTX_GerFieldTrench": [("cover", "Provides cover"), ("blast", "Walls weaken shell splash"),
                           ("cross", "Vehicles can drive over it")],
    "BTX_GerTrenchMG42": [("crew", "Needs a soldier to man it")],
    "BTX_GerTrenchPanzerschreck": [("crew", "Needs a soldier to man it")],
    "BTX_GerTrenchMortar": [("crew", "Needs a soldier to man it")],
    "BTX_GerTrenchObservation": [("range", "Sees 80 m while manned"), ("crew", "Needs a soldier to man it")],

    # HQ.
    "BTX_GerHQRadar": [("range", "+20% weapon range within 30 m")],
    "BTX_GerHQPlatform": [("range", "Double weapon range")],
    "BTX_GerHQTower": [("range", "Triple weapon range")],
    "BTX_GerHQLaser": [("range", "Double weapon range")],
    "BTX_GerHQHarvester": [("tech", "Unlocks economy research")],
    "BTX_GerHQRepairBay": [("repair", "Repairs 10 health per second within 35 m")],
    # Refinery and metal vault.
    "BTX_RefConverter": [("engineer", "Makes 45 vehicle parts per minute"), ("radixite", "Uses 135 Radixite per minute")],
    "BTX_RefKaskade": [("radixite", "Stores 750 more Radixite")],
    "BTX_RefFlakStand": [("range", "Double weapon range")],
    "BTX_GerMetalVaultSmelter": [("engineer", "Makes 30 vehicle parts per minute"), ("metal", "Uses 150 metal per minute")],
    # Barracks.
    "BTX_GerBarrackFuelCell": [("tech", "Unlocks the Sniper Team"), ("tech", "Unlocks Flak 88 ground research")],
    "BTX_GerBarracksRadixReactor": [("tech", "Unlocks Light Bringers"), ("tech", "Unlocks infantry research")],
    "BTX_GerBarracksSniperLoft": [("range", "Sees 80 m")],
    # Factories and depot.
    "BTX_GerLFactoryRadixiteReactor": [("tech", "Unlocks vehicle research")],
    "BTX_GerLFactoryFuelStorage": [("flame", "Unlocks flame weapon research")],
    "BTX_GerMedFactorySchuerzenRack": [("medium_tank", "New tanks come with skirt armor")],
    "BTX_GerMechDepotRadioVan": [("range", "Sees 90 m")],
    "BTX_GerMechDepotWurfrahmenShop": [("rocket", "Panzerwerfers reload 25% faster")],
    # Communication center.
    "BTX_GerCommCipherRoom": [("cooldown", "Commander cooldowns 20% shorter")],
    "BTX_GerCommRequisitionOffice": [("cheaper", "Field defenses cost 25% less")],
    "BTX_GerCommObservationPost": [("range", "Sees 45 m")],
    # Field buildings.
    "BTX_GerSupplyCrane": [("tech", "Needs a Gamma Facility")],
    "BTX_GerRepairPost": [("repair", "Three scavengers repair nearby units"), ("crew", "Replaces fallen crew")],
    "BTX_RusRepairPost": [("repair", "Three engineers repair nearby units"), ("crew", "Replaces fallen crew")],
    "BTX_Ger37MMCaptureBunker": [("bunker", "Fights for you once captured")],
    "BTX_GerTurretCaptureBunker": [("bunker", "Fights for you once captured")],
}

# What shows weapon stats only, or effects only: no health row.
NO_HEALTH = {
    "BTX_GerHedgehogLine", "BTX_GerBarbedWireLine", "BTX_GerFieldTrench", "BTX_GerTrenchMG42", "BTX_GerTrenchPanzerschreck",
    "BTX_GerTrenchMortar", "BTX_GerTrenchObservation",
}

PICTURES = {
    "BTX_GerFieldTrench": ("Mount one per piece", ["Train_BTX_GerTrenchMG42", "Train_BTX_GerTrenchPanzerschreck",
                                                  "Train_BTX_GerTrenchMortar", "Train_BTX_GerTrenchObservation"]),
}

# Orders most units share, and the buttons that only undo or wait for another ability.
COMMON_ABILITIES = [
    "ID_NO_ABILITY", "ID_NO_ABILITY_MOVE_CLOSER_TO_TARGET", "ID_NO_ABILITY_MOVE_TO_EVASION_LOCATION", "ID_IDLE",
    "ID_GENERAL_CONFIRM", "ID_ATTACK", "ID_ATTACK_GROUND", "ID_MOVE", "ID_PATROL", "ID_STOP", "ID_SWITCH_MELEE", "ID_PRONE",
    "ID_CROUCH", "ID_STAND", "ID_SWITCH_SINGLE_BURST", "ID_REVERSE_MOVE", "ID_ROTATE_TOWARDS", "ID_CREATE_BUILDING",
    "ID_CONVERT_TO_VEHICLE", "ID_RETURN_CARGO", "ID_PICKUP_ITEM", "ID_BREAK_COVER", "ID_CANCEL_ROCKET_FIRE",
    "ID_ROCKETS_RELOADING", "ID_CANCEL_THROW_GRENADE", "ID_GRENADES_RESUPPLYING", "ID_RETURN_TO_BASE", "ID_RETREAT",
    "ID_AIRCRAFT_OWNER_NOT_EXPANDED", "ID_ENTER_CARGO", "ID_EXIT_CARGO", "ID_DISABLE_RESOURCE_CONVERSION", "ID_REINFORCE_SQUAD",
    "ID_DISABLE_MODE", "ID_CANCEL_AIM_ABILITY", "ID_MAN_ABANDONED_TEAM_WEAPON", "ID_DETACH_TOW",
    "ID_REGISTER_UNIT_AS_BLACKBOARD_IDLE", "ID_ENTER_COVER_AND_HOLD", "ID_MARCH", "ID_CAPTURE",
    # Research at an expansion belongs to the building, not to what the expansion does.
    "ID_RESEARCH_TECHNOLOGY",
]
