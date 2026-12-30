"""Puts the small additions for the Purple Death units in shared source files. Idempotent; run without other builds.

  python apply_shared.py [--check | --backup | --restore]
--backup also keeps the files as they were; --restore puts those back that nobody changed since.
Every addition names its anchor text, which must be there exactly once. Nothing is written unless all anchors are found.
"""
import pathlib
import re
import sys

ROOT = pathlib.Path(__file__).resolve().parents[3] / "RTS_Survival"
PD = '#include "RTS_Survival/Units/PurpleDeath/Play/PDUnits.h"\n'

# "@" in a replacement stands for the anchor, except in the tags of a comment.
STANDS_FOR_ANCHOR = re.compile(r"@(?!return|brief|param|note)")

# (file, text that shows it is already done, anchor, replacement)
EDITS = [
    # ---- Types ----
    ("Units/Enums/Enum_UnitType.h", "Tank_PD_Ram UMETA",
     '\tTank_T34_76_Pastukh UMETA(DisplayName = "Rus Medium T-34/76 Pastukh"),\n',
     '@\t// Creatures of the Purple Death, see Units/PurpleDeath/Play.\n'
     '\tTank_PD_Ram UMETA(DisplayName = "Purple Death Ram"),\n'
     '\tTank_PD_QuillWalker UMETA(DisplayName = "Purple Death Quill Walker"),\n'),
    ("Units/Enums/Enum_UnitType.h", "Squad_PD_Crawlers UMETA",
     '\tSquad_Pol_Support UMETA(DisplayName = "Pol Support (Warsaw pockets, MG 34 and PIAT)"),\n',
     '@\t// Creatures of the Purple Death, a pack of six. Appended to preserve the numeric subtype IDs.\n'
     '\tSquad_PD_Crawlers UMETA(DisplayName = "Purple Death Crawlers"),\n'),
    ("Units/Enums/Enum_UnitType.h", 'return "Crawlers";',
     '\tcase ESquadSubtype::Squad_Pol_Support:\n\t\treturn "Polish Support";\n',
     '@\tcase ESquadSubtype::Squad_PD_Crawlers:\n\t\treturn "Crawlers";\n'),
    ("Units/Enums/Enum_UnitType.h", 'return "Quill Walker";',
     '\t// Use StaticEnum to retrieve the UEnum* for ETankSubtype\n',
     '\tif (TankSubtype == ETankSubtype::Tank_PD_Ram)\n\t{\n\t\treturn "Ram";\n\t}\n'
     '\tif (TankSubtype == ETankSubtype::Tank_PD_QuillWalker)\n\t{\n\t\treturn "Quill Walker";\n\t}\n\n@'),
    # So that the AI weighs them like the vehicles their numbers come from.
    ("Units/Enums/Enum_UnitType.h", "case ETankSubtype::Tank_PD_QuillWalker:",
     '\tcase ETankSubtype::Tank_ISU_130:\n\t\treturn true;\n\tdefault:\n\t\treturn false;\n\t}\n}\n',
     '\tcase ETankSubtype::Tank_ISU_130:\n\tcase ETankSubtype::Tank_PD_Ram:\n\tcase ETankSubtype::Tank_PD_QuillWalker:\n'
     '\t\treturn true;\n\tdefault:\n\t\treturn false;\n\t}\n}\n'),
    # ---- Weapons ----
    ("Weapons/WeaponData/WeaponSystems.h", "PD_CrawlerSting UMETA",
     '\tRail_FireBarrel UMETA(DisplayName = "Fire Barrel (Barrel Thrower)")\n',
     '\tRail_FireBarrel UMETA(DisplayName = "Fire Barrel (Barrel Thrower)"),\n'
     '\t// Weapons of the Purple Death\'s creatures, see Units/PurpleDeath/Play.\n'
     '\tPD_CrawlerSting UMETA(DisplayName = "Sting (Purple Death Crawler)"),\n'
     '\tPD_RamDrill UMETA(DisplayName = "Drill (Purple Death Ram)"),\n'
     '\tPD_Quill UMETA(DisplayName = "Quill (Purple Death Quill Walker)")\n'),
    ("Weapons/WeaponData/WeaponSystems.h", 'case EWeaponName::PD_Quill: return "Quill";',
     '\tcase EWeaponName::Rail_FireBarrel: return "Fire Barrel";\n',
     '@\tcase EWeaponName::PD_CrawlerSting: return "Sting";\n'
     '\tcase EWeaponName::PD_RamDrill: return "Drill";\n'
     '\tcase EWeaponName::PD_Quill: return "Quill";\n'),
    ("Weapons/WeaponData/WeaponSystems.h", 'return "PD_Quill";',
     '\tcase EWeaponName::Rail_FireBarrel:\n\t\treturn "Rail_FireBarrel";\n',
     '@\tcase EWeaponName::PD_CrawlerSting:\n\t\treturn "PD_CrawlerSting";\n'
     '\tcase EWeaponName::PD_RamDrill:\n\t\treturn "PD_RamDrill";\n'
     '\tcase EWeaponName::PD_Quill:\n\t\treturn "PD_Quill";\n'),
    ("Weapons/WeaponData/WeaponOwner/WeaponOwner.h", "UWeaponStateSting",
     '\tfriend class RTS_SURVIVAL_API UWeaponStateSniper;\n',
     '@\tfriend class UWeaponStateSting;\n'),
    # ---- Numbers ----
    ("Game/GameState/CPPGameState.cpp", "Play/PDUnitData.h",
     '#include "RTS_Survival/Weapons/WeaponData/ShieldRail/ShieldRailWeaponData.h"\n',
     '@#include "RTS_Survival/Units/PurpleDeath/Play/PDUnitData.h"\n'),
    ("Game/GameState/CPPGameState.cpp", "PDUnitData::AddWeapons",
     '\tShieldRailWeapons::AddWeapons(M_TPlayerWeaponDataHashMap);\n',
     '@\t// The Purple Death\'s creatures clone entries above (PDUnitData.cpp).\n'
     '\tPDUnitData::AddWeapons(M_TPlayerWeaponDataHashMap);\n'),
    ("Game/GameState/CPPGameState.cpp", "PDUnitData::AddTanks",
     '\t// VERY IMPORTANT; SET ENEMY DATA TOO.\n\tM_TEnemyTankDataHashMap = M_TPlayerTankDataHashMap;\n',
     '\t// The Purple Death\'s creatures clone entries above (PDUnitData.cpp).\n'
     '\tPDUnitData::AddTanks(M_TPlayerTankDataHashMap);\n\n@'),
    ("Game/GameState/CPPGameState.cpp", "PDUnitData::AddSquads",
     '\tM_TEnemySquadDataHashMap = M_TPlayerSquadDataHashMap;\n',
     '\t// The Purple Death\'s creatures clone entries above (PDUnitData.cpp).\n'
     '\tPDUnitData::AddSquads(M_TPlayerSquadDataHashMap);\n@'),
    # ---- Contact weapons: distance to the surface, own trace state ----
    ("Weapons/InfantryWeapon/InfantryWeaponMaster.h", "CreateTraceState",
     '\tvirtual void OnWeaponChargeUpCancelled(const int32 WeaponIndex) override;\n',
     '@\n\t/** @return A new trace state for SetupTraceWeapon; a weapon that has to touch its target makes its own. */\n'
     '\tvirtual UWeaponStateTrace* CreateTraceState(const EWeaponName WeaponName);\n\n'
     '\t/** @return Squared distance the range is compared with; a weapon that has to touch measures to the surface. */\n'
     '\tvirtual double GetSquaredDistanceToTarget(const FVector& From, const FVector& TargetLocation);\n\n'),
    ("Weapons/InfantryWeapon/InfantryWeaponMaster.cpp", "GetSquaredDistanceToTarget(M_OwningSquadUnit->GetActorLocation(), TargetLocation)",
     '\t\tconst bool bInRange = (FVector::DistSquared(TargetLocation, M_OwningSquadUnit->GetActorLocation())\n',
     '\t\tconst bool bInRange = (GetSquaredDistanceToTarget(M_OwningSquadUnit->GetActorLocation(), TargetLocation)\n'),
    ("Weapons/InfantryWeapon/InfantryWeaponMaster.cpp", "return (GetSquaredDistanceToTarget(MyLoc, TargetLoc)",
     '\treturn (FVector::DistSquared(TargetLoc, MyLoc)\n',
     '\treturn (GetSquaredDistanceToTarget(MyLoc, TargetLoc)\n'),
    ("Weapons/InfantryWeapon/InfantryWeaponMaster.cpp", "return GetSquaredDistanceToTarget(\n",
     '\treturn FVector::DistSquared(\n\t\tM_TargetingData.GetActiveTargetLocation(),\n'
     '\t\tM_OwningSquadUnit->GetActorLocation())\n',
     '\treturn GetSquaredDistanceToTarget(\n\t\tM_OwningSquadUnit->GetActorLocation(),\n'
     '\t\tM_TargetingData.GetActiveTargetLocation())\n'),
    ("Weapons/InfantryWeapon/InfantryWeaponMaster.cpp", "Trace = CreateTraceState(",
     '\tUWeaponStateTrace* Trace = bIsSniperRifle\n\t\t                           ? NewObject<UWeaponStateSniper>(this)\n'
     '\t\t                           : NewObject<UWeaponStateTrace>(this);\n',
     '\tUWeaponStateTrace* Trace = CreateTraceState(TraceWeaponParameters.GetWeaponNameEnum());\n'),
    ("Weapons/InfantryWeapon/InfantryWeaponMaster.cpp", "AInfantryWeaponMaster::CreateTraceState",
     'void AInfantryWeaponMaster::SetupTraceWeapon(FInitWeaponStatTrace TraceWeaponParameters)\n',
     'UWeaponStateTrace* AInfantryWeaponMaster::CreateTraceState(const EWeaponName WeaponName)\n{\n'
     '\tif (UWeaponStateSniper::GetIsSniperWeaponName(WeaponName))\n\t{\n'
     '\t\treturn NewObject<UWeaponStateSniper>(this);\n\t}\n'
     '\treturn NewObject<UWeaponStateTrace>(this);\n}\n\n'
     'double AInfantryWeaponMaster::GetSquaredDistanceToTarget(const FVector& From, const FVector& TargetLocation)\n{\n'
     '\treturn FVector::DistSquared(TargetLocation, From);\n}\n\n@'),
    ("Weapons/HullWeaponComponent/HullWeaponComponent.h", "CreateTraceState",
     '\tvirtual void ForceSetAllWeaponsFullyReloaded() override;\n',
     '@\n\t/** @return A new plain trace state for SetupTraceWeapon; a weapon that has to touch its target makes its own. */\n'
     '\tvirtual UWeaponStateTrace* CreateTraceState();\n'),
    ("Weapons/HullWeaponComponent/HullWeaponComponent.h", "class UWeaponStateTrace;",
     'class UWeaponState;\n', '@class UWeaponStateTrace;\n'),
    ("Weapons/HullWeaponComponent/HullWeaponComponent.h", "virtual bool GetIsTargetInRange",
     '\tbool GetIsTargetInRange(const FVector& TargetLocation, const FVector& WeaponLocation) const;\n',
     '\tvirtual bool GetIsTargetInRange(const FVector& TargetLocation, const FVector& WeaponLocation) const;\n'),
    ("Weapons/HullWeaponComponent/HullWeaponComponent.cpp", "Trace = CreateTraceState();",
     '\t\tconst FName UniqueName = MakeUniqueObjectName(this, UWeaponStateTrace::StaticClass());\n'
     '\t\tTrace = NewObject<UWeaponStateTrace>(this, UniqueName);\n\t}\n\tTrace->InitTraceWeapon(\n',
     '\t\tTrace = CreateTraceState();\n\t}\n\tTrace->InitTraceWeapon(\n'),
    ("Weapons/HullWeaponComponent/HullWeaponComponent.cpp", "UHullWeaponComponent::CreateTraceState",
     'void UHullWeaponComponent::SetupTraceWeapon(FInitWeaponStatTrace TraceWeaponParameters)\n',
     'UWeaponStateTrace* UHullWeaponComponent::CreateTraceState()\n{\n'
     '\tconst FName UniqueName = MakeUniqueObjectName(this, UWeaponStateTrace::StaticClass());\n'
     '\treturn NewObject<UWeaponStateTrace>(this, UniqueName);\n}\n\n@'),
    # ---- Not a human soldier ----
    ("Units/Squads/SquadUnit/SquadUnit.h", "GetIsHumanSoldier",
     '\tbool GetIsStressed() const { return M_Stress.Phase != ESquadUnitStressPhase::None; }\n',
     '\t/** @return False for creatures: they do not lie down, scream or bleed and leave no soldier\'s corpse. */\n'
     '\tvirtual bool GetIsHumanSoldier() const { return true; }\n@'),
    ("Units/Squads/SquadUnit/SquadUnitSuppression.cpp", "GetIsHumanSoldier",
     '\tif (not IsValid(Source) || not IsUnitAlive())\n\t{\n\t\treturn;\n\t}\n\tconst bool bIsKnownSource',
     '\tif (not IsValid(Source) || not IsUnitAlive() || not GetIsHumanSoldier())\n\t{\n\t\treturn;\n\t}\n'
     '\tconst bool bIsKnownSource'),
    ("Units/Squads/SquadUnit/SquadUnitVehicleCrush.cpp", "GetIsHumanSoldier() || not IsValid(RTSComponent)",
     '\tif (not IsValid(Settings) || not IsValid(RTSComponent))\n\t{\n\t\treturn;\n\t}\n\tUSoundBase* const Scream',
     '\tif (not IsValid(Settings) || not GetIsHumanSoldier() || not IsValid(RTSComponent))\n\t{\n\t\treturn;\n\t}\n'
     '\tUSoundBase* const Scream'),
    ("Units/Squads/SquadUnit/SquadUnitVehicleCrush.cpp", "GetIsHumanSoldier() || not IsValid(World)",
     '\tif (not IsValid(Settings) || not IsValid(World))\n\t{\n\t\treturn;\n\t}\n\tconst FVector Ground',
     '\tif (not IsValid(Settings) || not GetIsHumanSoldier() || not IsValid(World))\n\t{\n\t\treturn;\n\t}\n'
     '\tconst FVector Ground'),
    ("Units/Squads/SquadUnit/SquadUnit.cpp", "not GetIsHumanSoldier() || not IsValid(Corpses)",
     '\tif (not IsValid(Corpses) || not IsValid(MeshComponent))\n\t{\n\t\treturn false;\n\t}\n\tFRTSCorpseRequest Request;\n',
     '\tif (not GetIsHumanSoldier() || not IsValid(Corpses) || not IsValid(MeshComponent))\n\t{\n\t\treturn false;\n\t}\n'
     '\tFRTSCorpseRequest Request;\n'),
    # A vehicle that C++ sets up needs the moment at which the others run their Blueprint's BeginPlay.
    ("Units/Tanks/TankMaster.h", "BeginPlay_SetupNativeVehicle",
     '\tvirtual void BeginPlay() override;\n\t/**\n\t * @brief Called by the engine\'s KillZ check',
     '\t/** For vehicles that C++ sets up: runs where the others start themselves in their Blueprint\'s BeginPlay. */\n'
     '\tvirtual void BeginPlay_SetupNativeVehicle() {}\n@'),
    ("Units/Tanks/TankMaster.cpp", "BeginPlay_SetupNativeVehicle",
     '\t// Wait for bp begin play to set the subtype.\n\tBeginPlay_SetupData();\n',
     '\tBeginPlay_SetupNativeVehicle();\n@'),
    ("Units/Tanks/TankMaster.h", "virtual float GetVehicleHighestWeaponRange() const;",
     '\tfloat GetVehicleHighestWeaponRange() const;\n', '\tvirtual float GetVehicleHighestWeaponRange() const;\n'),
    # ---- The growth leaves its own creatures alone ----
    ("Environment/PurpleDeathGrowth/PurpleDeathUnitDamage.cpp", "GetIsOfGrowth",
     '\tusing namespace PurpleDeathUnitDamage;\n\tconst FVector Location = Unit.GetActorLocation();\n',
     '\tif (PDUnits::GetIsOfGrowth(&Unit))\n\t{\n\t\treturn 0.f;\n\t}\n@'),
    ("Environment/PurpleDeathGrowth/PurpleDeathUnitDamage.cpp", "Play/PDUnits.h",
     '#include "RTS_Survival/Units/SquadController.h"\n', PD + '@'),
    # PurpleDeathSpineHost.cpp belongs to the Spines person: they ask PDUnits::GetIsOfGrowth there themselves.
    ("Environment/PurpleDeathGrowth/PurpleDeathDevourVehicles.cpp", "GetIsOfGrowth",
     '\tif (Actor.GetAttachParentActor() != nullptr || Actor.IsHidden() || GetIsTaken(Actor))\n',
     '\tif (Actor.GetAttachParentActor() != nullptr || Actor.IsHidden() || GetIsTaken(Actor)\n'
     '\t\t|| PDUnits::GetIsOfGrowth(&Actor))\n'),
    ("Environment/PurpleDeathGrowth/PurpleDeathDevourVehicles.cpp", "Play/PDUnits.h",
     '#include "RTS_Survival/Units/Tanks/TankMaster.h"\n', PD + '@'),
    # ---- No voices ----
    ("Player/PlayerAudioController/PlayerAudioController.cpp", "GetIsOfGrowth",
     '\tconst auto* RTSComp = PrimarySelectedUnit\n\t\t->FindComponentByClass<URTSComponent>();\n',
     '\tif (PDUnits::GetIsOfGrowth(PrimarySelectedUnit))\n\t{\n\t\t// Creatures do not speak.\n'
     '\t\tOutVoiceLineUnitType = ERTSVoiceLineUnitType::None;\n\t\treturn false;\n\t}\n\n@'),
    ("Player/PlayerAudioController/PlayerAudioController.cpp", "Play/PDUnits.h",
     '#include "RTS_Survival/Units/SquadController.h"\n', PD + '@'),
    # ---- Room between the six of a pack ----
    ("Units/SquadController.h", "virtual FVector GetFinalPathPointOffset(",
     '\tFVector GetFinalPathPointOffset(const FVector& UnitOffset) const;\n',
     '\tvirtual FVector GetFinalPathPointOffset(const FVector& UnitOffset) const;\n'),
    ("Units/SquadController.h", "virtual bool TryTakePlannedMove(",
     '\tbool TryTakePlannedMove(const FVector& MoveToLocation, FSquadPlannedMove& OutPlannedMove);\n',
     '\tvirtual bool TryTakePlannedMove(const FVector& MoveToLocation, FSquadPlannedMove& OutPlannedMove);\n'),
    ("Units/SquadController.h", "virtual void StartGeneratingSpawnLocations(",
     '\tvoid StartGeneratingSpawnLocations(const FVector& GridOriginLocation);\n',
     '\tvirtual void StartGeneratingSpawnLocations(const FVector& GridOriginLocation);\n'),
    # ---- No track smoke when a creature starts to walk ----
    ("Units/Tanks/TrackedTank/TrackedTankMaster.cpp", "if (not PDUnits::",
     '\tUMoveStartSmoke::TryStart(*this, LateSeconds);\n',
     '\tif (not PDUnits::GetIsOfGrowth(this))\n\t{\n\t\tUMoveStartSmoke::TryStart(*this, LateSeconds);\n\t}\n'),
    ("Units/Tanks/TrackedTank/TrackedTankMaster.cpp", "Play/PDUnits.h",
     '#include "RTS_Survival/Units/Tanks/MoveStartSmoke/MoveStartSmoke.h"\n', '@' + PD),
    # ---- No announcer line for the loss of a creature ----
    ("Units/Tanks/TankMaster.cpp", "DeathVoiceLine == EAnnouncerVoiceLineType::None",
     '\tDeathVoiceLine = OverrideAnnouncerDeathVoiceLine(DeathVoiceLine);\n',
     '@\tif (DeathVoiceLine == EAnnouncerVoiceLineType::None)\n\t{\n\t\t// Nobody mourns a creature of the Purple Death.\n\t\treturn;\n\t}\n'),
    # ==== Second wave: ten more units ====
    ("Units/Enums/Enum_UnitType.h", "Tank_PD_Latcher UMETA",
     '\tTank_M17 UMETA(DisplayName = "Rus Halftrack M17 Quad .50"),\n',
     '@\t// More creatures of the Purple Death; the worms are in Units/PurpleDeath/Worms.\n'
     '\tTank_PD_Latcher UMETA(DisplayName = "Purple Death Latcher"),\n'
     '\tTank_PD_Burster UMETA(DisplayName = "Purple Death Burster"),\n'
     '\tTank_PD_MortarBloom UMETA(DisplayName = "Purple Death Mortar Bloom"),\n'
     '\tTank_PD_HuskTank UMETA(DisplayName = "Purple Death Husk Tank"),\n'
     '\tTank_PD_Burrower UMETA(DisplayName = "Purple Death Burrower"),\n'
     '\tTank_PD_Reclaimer UMETA(DisplayName = "Purple Death Reclaimer"),\n'
     '\tTank_PD_Lasher UMETA(DisplayName = "Purple Death Lasher"),\n'
     '\tTank_PD_RootRunner UMETA(DisplayName = "Purple Death Root Runner"),\n'),
    ("Units/Enums/Enum_UnitType.h", "Squad_PD_HuskSquad UMETA",
     '\tSquad_PD_Crawlers UMETA(DisplayName = "Purple Death Crawlers"),\n',
     '@\tSquad_PD_HuskSquad UMETA(DisplayName = "Purple Death Husk Squad"),\n'),
    ("Units/Enums/Enum_UnitType.h", "Aircraft_PD_Carrier UMETA",
     '\tAircraft_Su2Attack UMETA(DisplayName = "Aircraft Su-2 Attack"),\n',
     '@\t// Flying crane of the Purple Death.\n'
     '\tAircraft_PD_Carrier UMETA(DisplayName = "Aircraft Purple Death Carrier"),\n'),
    ("Units/Enums/Enum_UnitType.h", 'return "Husk Squad";',
     '\tcase ESquadSubtype::Squad_PD_Crawlers:\n\t\treturn "Crawlers";\n',
     '@\tcase ESquadSubtype::Squad_PD_HuskSquad:\n\t\treturn "Husk Squad";\n'),
    ("Units/Enums/Enum_UnitType.h", 'return "Latcher";',
     '\tif (TankSubtype == ETankSubtype::Tank_PD_QuillWalker)\n\t{\n\t\treturn "Quill Walker";\n\t}\n',
     '@' + "".join('\tif (TankSubtype == ETankSubtype::Tank_PD_%s)\n\t{\n\t\treturn "%s";\n\t}\n' % pair for pair in (
         ("Latcher", "Latcher"), ("Burster", "Burster"), ("MortarBloom", "Mortar Bloom"), ("HuskTank", "Husk Tank"),
         ("Burrower", "Burrower"), ("Reclaimer", "Reclaimer"), ("Lasher", "Lasher"), ("RootRunner", "Root Runner")))),
    # The AI weighs them like the vehicles their numbers come from.
    ("Units/Enums/Enum_UnitType.h", "case ETankSubtype::Tank_PD_Latcher:",
     '\tcase ETankSubtype::Tank_MS1:\n\tcase ETankSubtype::Tank_T50:\n\t\treturn true;\n',
     '\tcase ETankSubtype::Tank_MS1:\n\tcase ETankSubtype::Tank_T50:\n\tcase ETankSubtype::Tank_PD_Latcher:\n'
     '\tcase ETankSubtype::Tank_PD_Burster:\n\tcase ETankSubtype::Tank_PD_MortarBloom:\n'
     '\tcase ETankSubtype::Tank_PD_RootRunner:\n\t\treturn true;\n'),
    ("Units/Enums/Enum_UnitType.h", "case ETankSubtype::Tank_PD_HuskTank:",
     '\tcase ETankSubtype::Tank_T44_100L:\n\tcase ETankSubtype::Tank_T44_155:\n\t\treturn true;\n',
     '\tcase ETankSubtype::Tank_T44_100L:\n\tcase ETankSubtype::Tank_T44_155:\n\tcase ETankSubtype::Tank_PD_HuskTank:\n'
     '\tcase ETankSubtype::Tank_PD_Burrower:\n\tcase ETankSubtype::Tank_PD_Reclaimer:\n'
     '\tcase ETankSubtype::Tank_PD_Lasher:\n\t\treturn true;\n'),
    # Husk Tank and Husk Squad fire what they had; the Carrier has no weapon.
    ("Weapons/WeaponData/WeaponSystems.h", "PD_LatcherSting UMETA",
     '\tM2_12_7MM UMETA(DisplayName = "M2 12.7MM (M3 Halftrack)")\n',
     '\tM2_12_7MM UMETA(DisplayName = "M2 12.7MM (M3 Halftrack)"),\n'
     '\t// More weapons of the Purple Death\'s creatures.\n'
     '\tPD_LatcherSting UMETA(DisplayName = "Roof Sting (Purple Death Latcher)"),\n'
     '\tPD_BursterBurst UMETA(DisplayName = "Burst (Purple Death Burster)"),\n'
     '\tPD_SporePod UMETA(DisplayName = "Spore Pod (Purple Death Mortar Bloom)"),\n'
     '\tPD_BurrowerBite UMETA(DisplayName = "Bite (Purple Death Burrower)"),\n'
     '\tPD_ReclaimerBite UMETA(DisplayName = "Bite (Purple Death Reclaimer)"),\n'
     '\tPD_LasherStylet UMETA(DisplayName = "Stylet (Purple Death Lasher)"),\n'
     '\tPD_RootRunnerDrill UMETA(DisplayName = "Drill (Purple Death Root Runner)")\n'),
    ("Weapons/WeaponData/WeaponSystems.h", 'case EWeaponName::PD_SporePod: return "Spore Pod";',
     '\tcase EWeaponName::PD_Quill: return "Quill";\n',
     '@' + "".join('\tcase EWeaponName::PD_%s: return "%s";\n' % pair for pair in (
         ("LatcherSting", "Roof Sting"), ("BursterBurst", "Burst"), ("SporePod", "Spore Pod"),
         ("BurrowerBite", "Bite"), ("ReclaimerBite", "Bite"), ("LasherStylet", "Stylet"), ("RootRunnerDrill", "Drill")))),
    ("Weapons/WeaponData/WeaponSystems.h", 'return "PD_SporePod";',
     '\tcase EWeaponName::PD_Quill:\n\t\treturn "PD_Quill";\n',
     '@' + "".join('\tcase EWeaponName::PD_%s:\n\t\treturn "PD_%s";\n' % (name, name) for name in (
         "LatcherSting", "BursterBurst", "SporePod", "BurrowerBite", "ReclaimerBite", "LasherStylet", "RootRunnerDrill"))),
    # ---- Vehicles that ride on another one or travel below the ground (Units/Tanks/VehicleFooting.h) ----
    ("Units/Tanks/TankMaster.h", 'Units/Tanks/VehicleFooting.h"',
     '#include "RTS_Survival/Units/Tanks/CrewEscape/CrewEscapeTypes.h"\n',
     '@#include "RTS_Survival/Units/Tanks/VehicleFooting.h"\n'),
    ("Units/Tanks/TankMaster.h", "void SetFooting(",
     '\tbool GetIsSwallowed() const { return bM_IsSwallowed; }\n',
     '@\n\t/**\n'
     '\t * @brief Says what carries this vehicle. While it is not on the ground nothing steers round it and it runs over\n'
     '\t * nobody; below the ground nothing sees it or can aim at it either. The caller moves it and switches its collision.\n'
     '\t * @note Host and guest. Below the ground its engine flag CanBeDamaged is off; surfacing gives back the old value.\n'
     '\t */\n'
     '\tvoid SetFooting(EVehicleFooting NewFooting);\n'
     '\tEVehicleFooting GetFooting() const { return M_Footing; }\n'
     '\tbool GetIsOnGround() const { return M_Footing == EVehicleFooting::OnGround; }\n'
     '\tbool GetIsUnderGround() const { return M_Footing == EVehicleFooting::UnderGround; }\n'),
    ("Units/Tanks/TankMaster.h", "EVehicleFooting M_Footing",
     '\tbool bM_IsSwallowed = false;\n',
     '@\tEVehicleFooting M_Footing = EVehicleFooting::OnGround;\n'
     '\t// CanBeDamaged of the actor from before it went below the ground.\n'
     '\tbool bM_CouldBeDamagedAboveGround = true;\n'),
    ("Utils/FunctionLibary.cpp", 'VehicleFooting.h"',
     '#include "RTS_Survival/RTSCollisionTraceChannels.h"\n',
     '@#include "RTS_Survival/Units/Tanks/VehicleFooting.h"\n'),
    ("Utils/FunctionLibary.cpp", "RTSVehicleFooting::GetIsUnderGround(*ActorToCheck)",
     '\tif (not ActorToCheck->IsUnitAlive())\n\t{\n\t\treturn false;\n\t}\n'
     '\t// Off in every game with one human player: one test of a flag, then the path below as it always was.\n',
     '\tif (not ActorToCheck->IsUnitAlive() || RTSVehicleFooting::GetIsUnderGround(*ActorToCheck))\n\t{\n\t\treturn false;\n\t}\n'
     '\t// Off in every game with one human player: one test of a flag, then the path below as it always was.\n'),
    ("Utils/FunctionLibary.cpp", "AliveActor == nullptr || RTSVehicleFooting::GetIsUnderGround(*AliveActor)",
     '                                                   const int32 ViewerPlayer)\n{\n\tif (AliveActor == nullptr)\n',
     '                                                   const int32 ViewerPlayer)\n{\n'
     '\tif (AliveActor == nullptr || RTSVehicleFooting::GetIsUnderGround(*AliveActor))\n'),
    ("Utils/FunctionLibary_Visibility.inl", "RTSVehicleFooting::GetIsUnderGround(*AliveActor)",
     '\tif (AliveActor == nullptr)\n',
     '\tif (AliveActor == nullptr || RTSVehicleFooting::GetIsUnderGround(*AliveActor))\n'),
    ("Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceSubsystem.cpp", "not Tank->GetIsOnGround()",
     '\t\tconst USkeletalMeshComponent* Chassis = IsValid(Tank) ? Tank->GetTankMesh() : nullptr;\n',
     '\t\tif (IsValid(Tank) && not Tank->GetIsOnGround())\n\t\t{\n\t\t\treturn false;\n\t\t}\n@'),
    ("Units/Tanks/VehicleCrush/RTSVehicleCrushSubsystem.cpp", "not Vehicle->GetIsOnGround()",
     '\tif (not IsValid(Vehicle) || not Vehicle->IsUnitAlive())\n',
     '\tif (not IsValid(Vehicle) || not Vehicle->IsUnitAlive() || not Vehicle->GetIsOnGround())\n'),
    # A gun cannot reach what clings to its own hull; it would point at it and hit nobody else.
    ("Weapons/Turret/CPPTurretsMaster.cpp", "Clings to the hull that carries this turret",
     '\t\tif (not GetCanEngageTargetActor(Target))\n\t\t{\n\t\t\tcontinue;\n\t\t}\n\t\tif (GetIsOutsideEngagementArea(Target->GetActorLocation())\n',
     '\t\tconst AActor* const Carrier = Target->GetAttachParentActor();\n'
     '\t\tif (Carrier != nullptr && Carrier == GetAttachParentActor())\n\t\t{\n'
     '\t\t\t// Clings to the hull that carries this turret: out of its reach, for others to shoot off.\n\t\t\tcontinue;\n\t\t}\n@'),
    ("Weapons/HullWeaponComponent/HullWeaponComponent.cpp", "Clings to the hull of this weapon",
     '\t\tif (RTSFunctionLibrary::RTSIsVisibleTarget(Target, M_OwningPlayer))\n',
     '\t\t// Clings to the hull of this weapon: out of its reach, for others to shoot off.\n'
     '\t\tconst bool bIsOnOwnHull = IsValid(Target) && Target->GetAttachParentActor() == GetOwner();\n'
     '\t\tif (not bIsOnOwnHull && RTSFunctionLibrary::RTSIsVisibleTarget(Target, M_OwningPlayer))\n'),
    # ---- Minimap ----
    ("FOWSystem/FowComponent/FowComp.h", "void SetIsKeptOffMiniMap(",
     '\tvoid SetShouldDrawMiniMapIcon(const bool bShouldDrawMiniMapIcon);\n',
     '@\n\t/** @brief Leaves the icon of this unit off the minimap for everybody, whoever sees it, until it is set to false. */\n'
     '\tvoid SetIsKeptOffMiniMap(bool bIsKeptOff);\n'
     '\tbool GetIsKeptOffMiniMap() const { return bM_IsKeptOffMiniMap; }\n'),
    ("FOWSystem/FowComponent/FowComp.h", "bool bM_IsKeptOffMiniMap",
     '    bool bM_Retired = false;\n', '@    bool bM_IsKeptOffMiniMap = false;\n'),
    ("FOWSystem/FowComponent/FowComp.cpp", "void UFowComp::SetIsKeptOffMiniMap(",
     '\tM_MiniMapRuntimeState.bM_ShouldDrawMiniMapIcon = bShouldDrawMiniMapIcon;\n}\n',
     '\tM_MiniMapRuntimeState.bM_ShouldDrawMiniMapIcon = bShouldDrawMiniMapIcon && not bM_IsKeptOffMiniMap;\n}\n\n'
     'void UFowComp::SetIsKeptOffMiniMap(const bool bIsKeptOff)\n{\n\tbM_IsKeptOffMiniMap = bIsKeptOff;\n'
     '\tif (bIsKeptOff)\n\t{\n\t\t// The fog of war decides again at its next update once it may be drawn.\n'
     '\t\tM_MiniMapRuntimeState.bM_ShouldDrawMiniMapIcon = false;\n\t}\n}\n'),
    ("Game/Net/Vision/RTSVisionView.cpp", "Component->GetIsKeptOffMiniMap()",
     '\tif (not Entry.bShown || Settings.M_IconSizePixels <= 0.f\n',
     '\tif (not Entry.bShown || Component->GetIsKeptOffMiniMap() || Settings.M_IconSizePixels <= 0.f\n'),
    # ---- Mortar Bloom: every machine hears when an arced shell has left, for the mark where it lands ----
    ("Weapons/WeaponData/WeaponData.h", "FOnArchShellLaunched OnShellLaunched;",
     '\t\tconst FArchProjectileSettings& NewArchSettings = FArchProjectileSettings());\n\nprotected:\n\tvirtual void FireWeaponSystem() override;\n\nprivate:\n'
     '\tUPROPERTY()\n\tFArchProjectileSettings M_ArchSettings;\n',
     '\t\tconst FArchProjectileSettings& NewArchSettings = FArchProjectileSettings());\n\n'
     '\t/** Told right after a shell has left in its arc; also on the machine of a co-op guest, with the shell it draws. */\n'
     '\tDECLARE_DELEGATE_OneParam(FOnArchShellLaunched, const AProjectile& /*Shell*/);\n'
     '\tFOnArchShellLaunched OnShellLaunched;\n\nprotected:\n\tvirtual void FireWeaponSystem() override;\n\nprivate:\n'
     '\tUPROPERTY()\n\tFArchProjectileSettings M_ArchSettings;\n'),
    ("Weapons/WeaponData/WeaponData.cpp", "OnShellLaunched.ExecuteIfBound(*Projectile);",
     '\tif (IsValid(M_ArchSettings.ProjectileMesh))\n\t{\n\t\tProjectile->SetupAttachedRocketMesh(M_ArchSettings.ProjectileMesh);\n\t}\n',
     '@\tOnShellLaunched.ExecuteIfBound(*Projectile);\n'),
    ("Weapons/Net/ProjectileReplay.cpp", "OnShellLaunched.ExecuteIfBound(*this);",
     '\tNetCopy_Course(Launch, FMath::Min(double(Late), RTSWeaponReplay::StopTime(0, Launch.FlightMs)));\n',
     '@\tif (const auto* const Arched = Cast<UWeaponStateArchProjectile>(LocalWeapon))\n\t{\n'
     '\t\tArched->OnShellLaunched.ExecuteIfBound(*this);\n\t}\n'),
    # ---- Husk Tank: a T-34/85 with nobody in it ----
    ("Units/Tanks/TrackedTank/TrackedTankMaster.cpp", "PDUnits::GetIsCreature(this)",
     '\tif (not PDUnits::GetIsOfGrowth(this))\n', '\tif (not PDUnits::GetIsCreature(this))\n'),
    ("RTSComponents/ArmorCalculationComponent/VehicleModules/VehicleModuleMountLayouts.cpp", "Tank_PD_HuskTank",
     '\t\tcase ETankSubtype::Tank_T34_85:\n', '@\t\tcase ETankSubtype::Tank_PD_HuskTank:\n'),
    ("Units/Tanks/TankMaster.cpp", "// A vehicle that is set to have no crew",
     'bool ATankMaster::GetCanThrowCrewOnDeath() const\n{\n\treturn true;\n}\n',
     'bool ATankMaster::GetCanThrowCrewOnDeath() const\n{\n'
     '\t// A vehicle that is set to have no crew also throws no bodies.\n'
     '\treturn not (bM_OverrideCrewEscapeSizeClass && M_CrewEscapeSizeClassOverride == ECrewEscapeSizeClass::None);\n}\n'),
    # ==== Third wave: what floats ====
    ("Units/Enums/Enum_UnitType.h", "Tank_PD_Carrier UMETA",
     '\tTank_PD_RootRunner UMETA(DisplayName = "Purple Death Root Runner"),\n',
     '@\tTank_PD_Carrier UMETA(DisplayName = "Purple Death Carrier"),\n'
     '\tTank_PD_PurpleSwarm UMETA(DisplayName = "Purple Death Purple Swarm"),\n'
     '\tTank_PD_RustSwarm UMETA(DisplayName = "Purple Death Rust Swarm"),\n'
     '\tTank_PD_SporeFog UMETA(DisplayName = "Purple Death Spore Fog"),\n'),
    ("Units/Enums/Enum_UnitType.h", 'return "Spore Fog";',
     '\tif (TankSubtype == ETankSubtype::Tank_PD_RootRunner)\n\t{\n\t\treturn "Root Runner";\n\t}\n',
     '@' + "".join('\tif (TankSubtype == ETankSubtype::Tank_PD_%s)\n\t{\n\t\treturn "%s";\n\t}\n' % pair for pair in (
         ("Carrier", "Carrier"), ("PurpleSwarm", "Purple Swarm"), ("RustSwarm", "Rust Swarm"), ("SporeFog", "Spore Fog")))),
    ("Units/Enums/Enum_UnitType.h", "case ETankSubtype::Tank_PD_Carrier:",
     '\tcase ETankSubtype::Tank_PD_RootRunner:\n\t\treturn true;\n',
     '\tcase ETankSubtype::Tank_PD_RootRunner:\n\tcase ETankSubtype::Tank_PD_Carrier:\n'
     '\tcase ETankSubtype::Tank_PD_PurpleSwarm:\n\tcase ETankSubtype::Tank_PD_RustSwarm:\n'
     '\tcase ETankSubtype::Tank_PD_SporeFog:\n\t\treturn true;\n'),
    ("Weapons/WeaponData/WeaponSystems.h", "PD_PurpleSwarmBite UMETA",
     '\tPD_RootRunnerDrill UMETA(DisplayName = "Drill (Purple Death Root Runner)")\n',
     '\tPD_RootRunnerDrill UMETA(DisplayName = "Drill (Purple Death Root Runner)"),\n'
     '\tPD_PurpleSwarmBite UMETA(DisplayName = "Bite (Purple Death Purple Swarm)"),\n'
     '\tPD_RustSwarmBite UMETA(DisplayName = "Bite (Purple Death Rust Swarm)")\n'),
    ("Weapons/WeaponData/WeaponSystems.h", 'case EWeaponName::PD_PurpleSwarmBite: return "Bite";',
     '\tcase EWeaponName::PD_RootRunnerDrill: return "Drill";\n',
     '@\tcase EWeaponName::PD_PurpleSwarmBite: return "Bite";\n\tcase EWeaponName::PD_RustSwarmBite: return "Rust";\n'),
    ("Weapons/WeaponData/WeaponSystems.h", 'return "PD_PurpleSwarmBite";',
     '\tcase EWeaponName::PD_RootRunnerDrill:\n\t\treturn "PD_RootRunnerDrill";\n',
     '@' + "".join('\tcase EWeaponName::PD_%s:\n\t\treturn "PD_%s";\n' % (name, name) for name in ("PurpleSwarmBite", "RustSwarmBite"))),
    ("Units/Tanks/VehicleFooting.h", "AboveGround",
     '\tUnderGround\n};\n',
     '\tUnderGround,\n\t// Floats over soldiers, vehicles and walls. Weapons find and hit it like any vehicle.\n\tAboveGround\n};\n'),
    # ---- Hiding in the Spore Fog ----
    ('FOWSystem/FowComponent/FowComp.h', 'SetHiddenFromHostilesUntil(double WorldSeconds);',
     '    void SetTemporaryVisionMultiplier(const float Multiplier);\n',
     '    void SetTemporaryVisionMultiplier(const float Multiplier);\n'
     '\n'
     '\t/**\n'
     '\t * @brief Hides the owner from everybody who is not on its side, wherever they have vision, as in a cloud.\n'
     '\t * A moment and not a switch: two clouds over one unit cannot end each other\'s hiding, and a cloud that dies\n'
     '\t * leaves nobody hidden for good.\n'
     '\t * @param WorldSeconds Time of the world it lasts until; 0 ends it now.\n'
     '\t */\n'
     '\tvoid SetHiddenFromHostilesUntil(double WorldSeconds);\n'
     '\tbool GetIsHiddenFromHostiles() const;\n'
     '\n'
     '\t/**\n'
     '\t * @brief What a visibility grid says about the spot of a unit, without those the unit is hidden from.\n'
     '\t * @param SeenBy Bits of the players whose vision reaches the spot.\n'
     '\t * @return The same bits, unless the unit is hidden: then only those of its own side.\n'
     '\t */\n'
     '\tstatic uint8 GetMaskThroughHiding(const AActor& Unit, uint8 SeenBy);\n'),
    ('FOWSystem/FowComponent/FowComp.h', 'static bool bM_HasHiddenAnybody;',
     '    float M_TemporaryVisionMultiplier = 1.f;\n',
     '    float M_TemporaryVisionMultiplier = 1.f;\n'
     '\tdouble M_HiddenFromHostilesUntil = 0.0;\n'
     '\t// Nobody was ever hidden this way: the readers need not look for the component.\n'
     '\tstatic bool bM_HasHiddenAnybody;\n'
     '\n'
     '\t// The answer of the fog, or 0 while the owner is hidden from those that answer is about.\n'
     '\tfloat GetVisibilityThroughHiding(float FogVisibility) const;\n'),
    ('FOWSystem/FowComponent/FowComp.cpp', 'bool UFowComp::bM_HasHiddenAnybody',
     '\tM_TemporaryVisionMultiplier = Multiplier;\n'
     '}\n',
     '\tM_TemporaryVisionMultiplier = Multiplier;\n'
     '}\n'
     '\n'
     'bool UFowComp::bM_HasHiddenAnybody = false;\n'
     '\n'
     'void UFowComp::SetHiddenFromHostilesUntil(const double WorldSeconds)\n'
     '{\n'
     '\tM_HiddenFromHostilesUntil = WorldSeconds;\n'
     '\tbM_HasHiddenAnybody = true;\n'
     '}\n'
     '\n'
     'bool UFowComp::GetIsHiddenFromHostiles() const\n'
     '{\n'
     '\tif (M_HiddenFromHostilesUntil <= 0.0)\n'
     '\t{\n'
     '\t\treturn false;\n'
     '\t}\n'
     '\tconst UWorld* const World = GetWorld();\n'
     '\treturn World != nullptr && World->GetTimeSeconds() < M_HiddenFromHostilesUntil;\n'
     '}\n'
     '\n'
     'uint8 UFowComp::GetMaskThroughHiding(const AActor& Unit, const uint8 SeenBy)\n'
     '{\n'
     '\tif (not bM_HasHiddenAnybody)\n'
     '\t{\n'
     '\t\treturn SeenBy;\n'
     '\t}\n'
     '\tconst UFowComp* const Fow = Unit.FindComponentByClass<UFowComp>();\n'
     '\tif (Fow == nullptr || not Fow->GetIsHiddenFromHostiles())\n'
     '\t{\n'
     '\t\treturn SeenBy;\n'
     '\t}\n'
     '\treturn SeenBy & FRTSPlayers::GetFriendlyMask(FRTSPlayers::GetOwningPlayerOfActor(&Unit));\n'
     '}\n'
     '\n'
     'float UFowComp::GetVisibilityThroughHiding(const float FogVisibility) const\n'
     '{\n'
     '\tif (not GetIsHiddenFromHostiles())\n'
     '\t{\n'
     '\t\treturn FogVisibility;\n'
     '\t}\n'
     '\t// For player 1\'s own units the fog says whether the enemy sees them, for all others whether player 1 does.\n'
     '\tconst bool bIsAskedByOwnSide = M_FowBehaviour != EFowBehaviour::Fow_Active\n'
     '\t\t&& FRTSPlayers::AreAllied(RTSPlayers::HumanPlayer, GetVisionOwner());\n'
     '\treturn bIsAskedByOwnSide ? FogVisibility : 0.f;\n'
     '}\n'),
    ('FOWSystem/FowComponent/FowComp.cpp', 'GetVisibilityThroughHiding(FogVisibility);',
     'void UFowComp::OnFowVisibilityUpdated(const float Visibility)\n'
     '{\n',
     'void UFowComp::OnFowVisibilityUpdated(const float FogVisibility)\n'
     '{\n'
     '\tconst float Visibility = GetVisibilityThroughHiding(FogVisibility);\n'),
    ('Utils/FunctionLibary.cpp', '#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"',
     '#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"\n',
     '#include "RTS_Survival/Environment/DestructableEnvActor/ClimbableRuin/ClimbableRuinSubsystem.h"\n'
     '#include "RTS_Survival/FOWSystem/FowComponent/FowComp.h"\n'),
    ('Utils/FunctionLibary.cpp', 'UFowComp::GetMaskThroughHiding(AliveActor',
     '\t\tOutGridAnswer.HumanPlayersMask = Grid->GetHumanPlayersMask();\n'
     '\t\treturn true;\n',
     '\t\tOutGridAnswer.GridMask = UFowComp::GetMaskThroughHiding(AliveActor, OutGridAnswer.GridMask);\n'
     '\t\tOutGridAnswer.HumanPlayersMask = Grid->GetHumanPlayersMask();\n'
     '\t\treturn true;\n'),
    ('Game/Net/Vision/RTSVisionView.cpp', 'UFowComp::GetMaskThroughHiding(Actor, Bits)',
     '\tuint8 Result = 0;\n'
     '\tfor (uint8 Viewer = RTSVision::Host; Viewer <= RTSVision::Last; ++Viewer)\n'
     '\t{\n'
     '\t\tif (CanSee(true, Bits, FRTSPlayers::GetFriendlyMask(Viewer), not Entry || Known(*Entry, Viewer)))\n',
     '\tBits = UFowComp::GetMaskThroughHiding(Actor, Bits);\n'
     '\tuint8 Result = 0;\n'
     '\tfor (uint8 Viewer = RTSVision::Host; Viewer <= RTSVision::Last; ++Viewer)\n'
     '\t{\n'
     '\t\tif (CanSee(true, Bits, FRTSPlayers::GetFriendlyMask(Viewer), not Entry || Known(*Entry, Viewer)))\n'),
    # What creatures leave in the ground
    ('Units/Tanks/TrackedTank/TrackedTankMaster.h', 'GetLeavesTrackRuts()',
     '\tvoid PlayEngineGasSoundEffect(float LateSeconds = 0.f);\n',
     '\tvoid PlayEngineGasSoundEffect(float LateSeconds = 0.f);\n\t/** @return Whether its tracks press ruts into the landscape (UTankTrailSubsystem); creatures walk or float. */\n\tvirtual bool GetLeavesTrackRuts() const { return true; }\n'),
    ('Environment/TankTrails/TankTrailSubsystem.h', 'struct FTankTrailMark',
     '/** What the trail writer did so far; read by the trail benchmark. */\n',
     '/** A single mark in the ground, such as of one foot. */\nstruct FTankTrailMark\n{\n\tFVector2D Place = FVector2D::ZeroVector;\n\tfloat WidthCm = 0.f;\n};\n\n/** What the trail writer did so far; read by the trail benchmark. */\n'),
    ('Environment/TankTrails/TankTrailSubsystem.h', 'void AddMark(',
     '\tUTextureRenderTarget2D* GetTrailRenderTarget() const { return M_RenderTarget; }\n',
     '\tUTextureRenderTarget2D* GetTrailRenderTarget() const { return M_RenderTarget; }\n\n\t/** @brief Presses one separate mark into the ground, drawn with the next ruts; nothing while trails are off. */\n\tvoid AddMark(const FVector2D& Place, float WidthCm);\n'),
    ('Environment/TankTrails/TankTrailSubsystem.h', 'M_Marks;',
     '\tTArray<FTankTrailVehicle> M_Vehicles;\n',
     '\tTArray<FTankTrailVehicle> M_Vehicles;\n\t// Since the last update.\n\tTArray<FTankTrailMark> M_Marks;\n'),
    ('Environment/TankTrails/TankTrailSubsystem.h', 'AddMarkTriangles(',
     '\t/**\n\t * @brief One piece of rut with soft side edges',
     '\tvoid AddMarkTriangles(const FTankTrailMark& Mark, TArray<FCanvasUVTri>& OutTriangles) const;\n\n\t/**\n\t * @brief One piece of rut with soft side edges'),
    ('Environment/TankTrails/TankTrailSubsystem.cpp', 'Tank->GetLeavesTrackRuts()',
     '\tif (not IsValid(Tank))\n\t{\n\t\treturn;\n\t}\n\tFTankTrailVehicle& Vehicle = M_Vehicles.AddDefaulted_GetRef();\n',
     '\tif (not IsValid(Tank) || not Tank->GetLeavesTrackRuts())\n\t{\n\t\treturn;\n\t}\n\tFTankTrailVehicle& Vehicle = M_Vehicles.AddDefaulted_GetRef();\n'),
    ('Environment/TankTrails/TankTrailSubsystem.cpp', 'MarkSlopeFraction',
     '\tconstexpr int32 TrianglesPerStrip = 6;\n',
     '\t// Of a single mark: this share of its width at the front and at the back is slope.\n\tconstexpr float MarkSlopeFraction = 0.25f;\n\tconstexpr int32 TrianglesPerStrip = 6;\n'),
    ('Environment/TankTrails/TankTrailSubsystem.cpp', 'AddMarkTriangles(Mark, Triangles)',
     '\tif (Triangles.Num() > 0)\n\t{\n\t\tDrawTriangles(Triangles);\n',
     '\tfor (const FTankTrailMark& Mark : M_Marks)\n\t{\n\t\tAddMarkTriangles(Mark, Triangles);\n\t}\n\tM_Marks.Reset();\n\tif (Triangles.Num() > 0)\n\t{\n\t\tDrawTriangles(Triangles);\n'),
    ('Environment/TankTrails/TankTrailSubsystem.cpp', 'UTankTrailSubsystem::AddMark(',
     'void UTankTrailSubsystem::AddRutStrip(',
     'void UTankTrailSubsystem::AddMark(const FVector2D& Place, const float WidthCm)\n{\n\tif (GetIsTrailRenderingActive() && WidthCm > 0.f)\n\t{\n\t\tM_Marks.Add({Place, WidthCm});\n\t}\n}\n\nvoid UTankTrailSubsystem::AddMarkTriangles(const FTankTrailMark& Mark, TArray<FCanvasUVTri>& OutTriangles) const\n{\n\tusing namespace TankTrailPrivate;\n\tconst FVector2D Side(0.0, 1.0);\n\tconst FVector2D Half(Mark.WidthCm * 0.5f, 0.0);\n\tconst FVector2D Flat = Half - FVector2D(Mark.WidthCm * MarkSlopeFraction, 0.0);\n\tAddRutStrip(Mark.Place - Half, Mark.Place - Flat, Side, Mark.WidthCm, 0.f, RutAlpha, OutTriangles);\n\tAddRutStrip(Mark.Place - Flat, Mark.Place + Flat, Side, Mark.WidthCm, RutAlpha, RutAlpha, OutTriangles);\n\tAddRutStrip(Mark.Place + Flat, Mark.Place + Half, Side, Mark.WidthCm, RutAlpha, 0.f, OutTriangles);\n}\n\nvoid UTankTrailSubsystem::AddRutStrip('),
]


KEPT = pathlib.Path(__file__).resolve().parents[4] / "Saved/PurpleFaction/units/play/before/shared"


def restore():
    for new in KEPT.rglob("*.new"):
        path = ROOT / new.relative_to(KEPT).with_suffix("")
        if path.read_bytes() == new.read_bytes():
            path.write_bytes(new.with_suffix(".old").read_bytes())
        else:
            print("PDPLAY shared NOT PUT BACK, changed by somebody else:", path.relative_to(ROOT))
    return 0


def keep(path, old, new):
    base = KEPT / path.relative_to(ROOT)
    base.parent.mkdir(parents=True, exist_ok=True)
    base.with_name(base.name + ".old").write_bytes(old)
    base.with_name(base.name + ".new").write_bytes(new)


def read(path):
    raw = path.read_bytes()
    return raw.decode("utf-8"), b"\r\n" in raw


def main():
    if "--restore" in sys.argv:
        return restore()
    check = "--check" in sys.argv
    texts, crlf, problems, todo = {}, {}, [], 0
    for name, done, anchor, new in EDITS:
        path = ROOT / name
        if path not in texts:
            text, crlf[path] = read(path)
            texts[path] = text.replace("\r\n", "\n")
        if done in texts[path]:
            continue
        found = texts[path].count(anchor)
        if found != 1:
            problems.append("%s: anchor for '%s' found %d times" % (name, done, found))
            continue
        texts[path] = texts[path].replace(anchor, STANDS_FOR_ANCHOR.sub(lambda _: anchor, new))
        todo += 1
    for problem in problems:
        print("PDPLAY shared PROBLEM", problem)
    if problems or check:
        print("PDPLAY shared todo=%d problems=%d" % (todo, len(problems)))
        return 1 if problems else 0
    for path, text in texts.items():
        text = text.replace("\n", "\r\n") if crlf[path] else text
        data = text.encode("utf-8")
        if data != path.read_bytes():
            if "--backup" in sys.argv:
                keep(path, path.read_bytes(), data)
            path.write_bytes(data)
            print("PDPLAY shared wrote", path.relative_to(ROOT))
    print("PDPLAY shared done=%d" % todo)
    return 0


sys.exit(main())
