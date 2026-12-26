// Copyright (C) Bas Blokzijl - All rights reserved.

// Who the enemy of a map is, and which units follow from that. With the catalog and the training menu of the game.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderFactionTestsPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EFaction = EWorldBuilderEnemyFaction;
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 FactionVersion = 9;
	constexpr bool bIsEnemy = true;
	const FName SovietTank(TEXT("is2"));

	TSharedRef<FWorldBuilderDocument> MakeMap(const EFaction Faction)
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		const TSharedRef<FWorldBuilderDocument> Map = FWorldBuilderDocument::MakeNew(TEXT("Unit test"), TEXT("Test"), ComponentsPerSide);
		Map->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		Map->Header.Type = EWorldBuilderMapType::Coop;
		Map->Mission.EnemyAI.Faction = Faction;
		return Map;
	}

	int32 ReadVersionOf(const TArray<uint8>& File)
	{
		// Behind the four letters of the kind of file.
		int32 Version = 0;
		FMemory::Memcpy(&Version, &File[sizeof(uint32)], sizeof(Version));
		return Version;
	}

	bool GetFits(const UWorldBuilderCatalog& Catalog, const TCHAR* const Id, const EFaction Faction)
	{
		const FWorldBuilderUnitEntry* const Unit = Catalog.FindUnit(Id);
		return Unit && WorldBuilderRosters::GetFits(*Unit, bIsEnemy, Faction);
	}

	FWorldBuilderGroup MakeGroup(const EWorldBuilderGroupType Type, const TArray<FWorldBuilderUnits>& Units)
	{
		FWorldBuilderGroup Group;
		Group.Type = Type;
		Group.Units = Units;
		return Group;
	}

	FWorldBuilderStatement MakeUnits(const EWorldBuilderTriggerSide Side)
	{
		FWorldBuilderStatement Units = MakeStatement(EKind::CreateUnits);
		Units.Side = Side;
		Units.UnitId = SovietTank;
		return Units;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFactionFileTest, "RTS.WorldBuilder.FactionFile", WorldBuilderFactionTestsPrivate::Flags)

bool FWorldBuilderFactionFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderFactionTestsPrivate;
	for (int32 Index = 0; Index < static_cast<int32>(EFaction::Count); ++Index)
	{
		const EFaction Faction = static_cast<EFaction>(Index);
		const TArray<uint8> File = MakeMap(Faction)->ToBytes();
		FText Error;
		const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(File, Error);
		TestTrue(TEXT("The faction comes back"), Loaded.IsValid() && Loaded->Mission.EnemyAI.Faction == Faction);
		// An older game would play a German enemy as a Soviet one.
		TestEqual(TEXT("Older games open only maps with a Soviet enemy"), ReadVersionOf(File) < FactionVersion, Faction == EFaction::Soviet);
	}
	constexpr uint8 FromTheFuture = 200;
	TestTrue(TEXT("An unknown faction is Soviet"), WorldBuilderEnemyFactions::FromFile(FromTheFuture) == EFaction::Soviet);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFactionUnitsTest, "RTS.WorldBuilder.FactionUnits", WorldBuilderFactionTestsPrivate::Flags)

bool FWorldBuilderFactionUnitsTest::RunTest(const FString&)
{
	using namespace WorldBuilderFactionTestsPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("Catalog"), Catalog))
	{
		return false;
	}
	const auto TestUnit = [&](const TCHAR* const Id, const bool bSoviet, const bool bStrike, const bool bBreakthrough)
	{
		const bool bIsRight = GetFits(*Catalog, Id, EFaction::Soviet) == bSoviet && GetFits(*Catalog, Id, EFaction::StrikeDivision) == bStrike
			&& GetFits(*Catalog, Id, EFaction::Breakthrough) == bBreakthrough;
		TestTrue(FString::Printf(TEXT("%s is with the right factions"), Id), bIsRight);
	};
	TestUnit(TEXT("is2"), true, false, false);
	TestUnit(TEXT("ger_jager"), false, true, true);
	TestUnit(TEXT("ger_e100"), false, true, false);
	TestUnit(TEXT("ger_stug"), false, true, false);
	TestUnit(TEXT("ger_tiger_h1"), false, false, true);
	TestUnit(TEXT("ger_maus"), false, false, true);
	// Neither menu has them.
	TestUnit(TEXT("ger_felskrieger"), false, true, true);
	for (const EFaction Faction : {EFaction::Soviet, EFaction::StrikeDivision, EFaction::Breakthrough})
	{
		const FWorldBuilderUnitEntry* const First = WorldBuilderRosters::FindFirst(*Catalog, bIsEnemy, Faction);
		TestTrue(TEXT("There is a unit to start with"), First && WorldBuilderRosters::GetFits(*First, bIsEnemy, Faction));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFactionCounterpartTest, "RTS.WorldBuilder.FactionCounterpart", WorldBuilderFactionTestsPrivate::Flags)

bool FWorldBuilderFactionCounterpartTest::RunTest(const FString&)
{
	using namespace WorldBuilderFactionTestsPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("Catalog"), Catalog))
	{
		return false;
	}
	for (const FWorldBuilderUnitEntry& Unit : Catalog->Units)
	{
		for (const EFaction Faction : {EFaction::Soviet, EFaction::StrikeDivision, EFaction::Breakthrough})
		{
			const FWorldBuilderUnitEntry* const Other = WorldBuilderRosters::FindCounterpart(*Catalog, Unit, bIsEnemy, Faction);
			const FString What = FString::Printf(TEXT("%s for faction %d"), *Unit.Id.ToString(), static_cast<int32>(Faction));
			if (not TestNotNull(What, Other))
			{
				continue;
			}
			TestTrue(What + TEXT(" fits"), WorldBuilderRosters::GetFits(*Other, bIsEnemy, Faction));
			TestTrue(What + TEXT(" is of the same kind"),
			         WorldBuilderUnitRules::GetKind(Other->Unit.ToTrainingOption()) == WorldBuilderUnitRules::GetKind(Unit.Unit.ToTrainingOption()));
			TestTrue(What + TEXT(" stays when it fits"), Other == &Unit || not WorldBuilderRosters::GetFits(Unit, bIsEnemy, Faction));
		}
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFactionChangeTest, "RTS.WorldBuilder.FactionChange", WorldBuilderFactionTestsPrivate::Flags)

bool FWorldBuilderFactionChangeTest::RunTest(const FString&)
{
	using namespace WorldBuilderFactionTestsPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("Catalog"), Catalog))
	{
		return false;
	}
	FWorldBuilderMission Mission;
	Mission.Groups = {
		MakeGroup(EWorldBuilderGroupType::AttackWave, {{TEXT("mosin"), 2}, {SovietTank, 1}}),
		MakeGroup(EWorldBuilderGroupType::Own, {{TEXT("ger_jager"), 3}})
	};
	const FWorldBuilderGroup OwnBefore = Mission.Groups[1];
	Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)},
	                                {MakeUnits(EWorldBuilderTriggerSide::Enemy), MakeUnits(EWorldBuilderTriggerSide::Players)})};
	Mission.EnemyAI.Faction = EFaction::StrikeDivision;
	// A calculated number also names a kind: "Tanks of the enemy".
	FWorldBuilderNumberStep Count;
	Count.Field = EWorldBuilderField::Amount;
	Count.Source = WorldBuilderStatements::Make(EKind::NumberOfUnitType);
	Count.Source.Side = EWorldBuilderTriggerSide::Enemy;
	Count.Source.UnitId = SovietTank;
	Mission.Triggers[0].Actions.Add_GetRef(WorldBuilderStatements::Make(EKind::GiveResource)).Numbers = {Count};
	constexpr int32 KindsToChange = 4;
	TestEqual(TEXT("Every Soviet kind of the enemy changes"), WorldBuilderRosters::FitEnemies(Mission, *Catalog), KindsToChange);
	int32 Units = 0;
	for (const FWorldBuilderUnits& Kind : Mission.Groups[0].Units)
	{
		TestTrue(TEXT("The wave is German"), GetFits(*Catalog, *Kind.UnitId.ToString(), EFaction::StrikeDivision));
		Units += Kind.Count;
	}
	TestEqual(TEXT("The wave is as large as before"), Units, 3);
	TestTrue(TEXT("The players keep their units"), Mission.Groups[1] == OwnBefore);
	const TArray<FWorldBuilderStatement>& Lines = Mission.Triggers[0].Actions;
	TestTrue(TEXT("The trigger makes German enemies"), GetFits(*Catalog, *Lines[0].UnitId.ToString(), EFaction::StrikeDivision));
	TestTrue(TEXT("What a player gets stays"), Lines[1].UnitId == SovietTank);
	TestTrue(TEXT("The number counts German tanks"), GetFits(*Catalog, *Lines[2].Numbers[0].Source.UnitId.ToString(), EFaction::StrikeDivision));
	TestEqual(TEXT("Nothing changes twice"), WorldBuilderRosters::FitEnemies(Mission, *Catalog), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFactionPasteTest, "RTS.WorldBuilder.FactionPaste", WorldBuilderFactionTestsPrivate::Flags)

bool FWorldBuilderFactionPasteTest::RunTest(const FString&)
{
	using namespace WorldBuilderFactionTestsPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("Catalog"), Catalog))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderTriggerClipboard> Clipboard = MakeShared<FWorldBuilderTriggerClipboard>();
	const TSharedRef<FWorldBuilderDocument> Soviet = MakeMap(EFaction::Soviet);
	Soviet->Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::MatchStarts)},
	                                        {MakeUnits(EWorldBuilderTriggerSide::Enemy), MakeUnits(EWorldBuilderTriggerSide::Players)})};
	FWorldBuilderMissionEditor From;
	From.Begin(*Soviet, *Catalog, [](FWorldBuilderEdit&&) {});
	From.GetTriggers().UseClipboard(Clipboard, Soviet);
	From.GetTriggers().SelectTrigger(1);
	TestTrue(TEXT("Copy"), From.GetTriggers().Copy());

	const TSharedRef<FWorldBuilderDocument> German = MakeMap(EFaction::Breakthrough);
	FWorldBuilderMissionEditor To;
	To.Begin(*German, *Catalog, [](FWorldBuilderEdit&&) {});
	To.GetTriggers().UseClipboard(Clipboard, German);
	if (not TestTrue(TEXT("Paste"), To.GetTriggers().Paste() && German->Mission.Triggers.Num() == 1))
	{
		return false;
	}
	const TArray<FWorldBuilderStatement>& Lines = German->Mission.Triggers[0].Actions;
	TestTrue(TEXT("The enemy gets units of this map"), GetFits(*Catalog, *Lines[0].UnitId.ToString(), EFaction::Breakthrough));
	TestTrue(TEXT("What a player gets stays"), Lines[1].UnitId == SovietTank);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderFactionStrangersTest, "RTS.WorldBuilder.FactionStrangers", WorldBuilderFactionTestsPrivate::Flags)

bool FWorldBuilderFactionStrangersTest::RunTest(const FString&)
{
	using namespace WorldBuilderFactionTestsPrivate;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("Catalog"), Catalog))
	{
		return false;
	}
	const TSharedRef<FWorldBuilderDocument> Map = MakeMap(EFaction::Soviet);
	const auto Add = [&Map](const TCHAR* const Id, const EWorldBuilderOwner Owner)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = Id;
		Object.Owner = Owner;
		Map->AddObject(Object);
	};
	Add(TEXT("enemy_barracks"), EWorldBuilderOwner::Enemy);
	Add(TEXT("enemy_barracks"), EWorldBuilderOwner::Player1);
	Add(TEXT("ger_flak88_pit"), EWorldBuilderOwner::Enemy);
	Add(TEXT("ger_mg42_pit"), EWorldBuilderOwner::Enemy);
	FVector2D First = FVector2D::ZeroVector;
	TestEqual(TEXT("German things of a Soviet enemy"), WorldBuilderRosters::CountStrangers(*Map, *Catalog, First), 2);
	Map->Mission.EnemyAI.Faction = EFaction::Breakthrough;
	TestEqual(TEXT("Soviet things of a German enemy"), WorldBuilderRosters::CountStrangers(*Map, *Catalog, First), 1);
	return true;
}

#endif
