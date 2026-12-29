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
    ("Units/Tanks/TrackedTank/TrackedTankMaster.cpp", "GetIsOfGrowth",
     '\tUMoveStartSmoke::TryStart(*this, LateSeconds);\n',
     '\tif (not PDUnits::GetIsOfGrowth(this))\n\t{\n\t\tUMoveStartSmoke::TryStart(*this, LateSeconds);\n\t}\n'),
    ("Units/Tanks/TrackedTank/TrackedTankMaster.cpp", "Play/PDUnits.h",
     '#include "RTS_Survival/Units/Tanks/MoveStartSmoke/MoveStartSmoke.h"\n', '@' + PD),
    # ---- No announcer line for the loss of a creature ----
    ("Units/Tanks/TankMaster.cpp", "DeathVoiceLine == EAnnouncerVoiceLineType::None",
     '\tDeathVoiceLine = OverrideAnnouncerDeathVoiceLine(DeathVoiceLine);\n',
     '@\tif (DeathVoiceLine == EAnnouncerVoiceLineType::None)\n\t{\n\t\t// Nobody mourns a creature of the Purple Death.\n\t\treturn;\n\t}\n'),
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
