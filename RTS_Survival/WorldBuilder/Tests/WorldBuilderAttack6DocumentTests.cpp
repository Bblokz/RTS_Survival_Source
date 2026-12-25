// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 6: a whole map: another kind of map and back again, and every list filled up to its limit with the commands of the editor.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack6DocumentPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FName UnitId(TEXT("test_unit"));
	// How often a command is pressed after the list is full.
	constexpr int32 TooMany = 3;
	// The points of a full map stand in rows.
	constexpr int32 Columns = 9;
	constexpr double StepCm = 5000.0;

	TSharedRef<FWorldBuilderDocument> MakeEmptyMap(const EWorldBuilderMapType Type)
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents);
		const int32 Quads = Document->Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		Document->Header.Type = Type;
		return Document;
	}

	/** Units of every owner, forces of the enemy and of both players, an objective, a trigger and a shot. */
	void FillMap(FWorldBuilderDocument& Document)
	{
		for (const FVector2D& Corner : {FVector2D(-1.0, -1.0), FVector2D(1.0, 1.0), FVector2D(-1.0, 1.0), FVector2D(1.0, -1.0)})
		{
			Document.Header.Starts.Add({Corner * 15000.0, 0.f});
		}
		for (int32 Owner = 0; Owner < static_cast<int32>(EWorldBuilderOwner::Count); ++Owner)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = UnitId;
			Object.Position = FVector2D(1000.0 * Owner, 0.0);
			Object.Owner = static_cast<EWorldBuilderOwner>(Owner);
			(void)Document.AddObject(Object);
		}
		int32 Target = INDEX_NONE;
		for (const EWorldBuilderGroupType Type : {EWorldBuilderGroupType::Own, EWorldBuilderGroupType::AttackWave, EWorldBuilderGroupType::Guard})
		{
			FWorldBuilderGroup Force;
			Force.Type = Type;
			Force.Units.Add({UnitId, 2});
			Force.bForSecondPlayer = Type == EWorldBuilderGroupType::Own;
			Target = Document.AddGroup(Force);
		}
		FWorldBuilderObjective& Objective = Document.Mission.Objectives.AddDefaulted_GetRef();
		Objective.Title = TEXT("Destroy the guards");
		Objective.Targets.Add(Target);
		Document.Mission.EnemyAI.bHasBase = true;
		Document.Mission.Shots.AddDefaulted_GetRef().Caption = TEXT("Dawn");
		Document.Mission.Triggers.Add(MakeTrigger(1, {MakeStatement(EKind::TargetDestroyed, Target)},
		                                          {MakeMessage(TEXT("Well done")), MakeStatement(EKind::DestroyTarget, Target)}));
	}

	TSharedPtr<FWorldBuilderDocument> SaveAndOpen(const FWorldBuilderDocument& Document)
	{
		FText Error;
		return FWorldBuilderDocument::FromBytes(Document.ToBytes(), Error);
	}

	/** @return What differs between two maps, for the message of the test. */
	FString Compare(const FWorldBuilderDocument& Before, const FWorldBuilderDocument& After)
	{
		FString Different;
		const auto Note = [&Different](const bool bIsSame, const TCHAR* const Part)
		{
			Different += bIsSame ? FString() : FString(Part) + TEXT(" ");
		};
		Note(Before.Objects == After.Objects, TEXT("objects-or-owners"));
		Note(Before.Header.Starts == After.Header.Starts, TEXT("starts"));
		Note(Before.Mission.Groups == After.Mission.Groups, TEXT("forces"));
		Note(Before.Mission.Objectives == After.Mission.Objectives, TEXT("objectives"));
		Note(Before.Mission.Triggers == After.Mission.Triggers, TEXT("triggers"));
		Note(Before.Mission.Shots == After.Mission.Shots, TEXT("shots"));
		Note(Before.Mission.EnemyAI == After.Mission.EnemyAI, TEXT("enemy"));
		Note(Before.Mission == After.Mission, TEXT("mission"));
		return Different;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6MapKindTest, "RTS.WorldBuilder.Attack6.OtherKindOfMapAndBack",
	WorldBuilderAttack6DocumentPrivate::Flags)

/** Makes a co-op map into each other kind, saves and opens it as that, and makes it a co-op map again. Nothing may be lost on the way. */
bool FWorldBuilderAttack6MapKindTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6DocumentPrivate;
	const TSharedRef<FWorldBuilderDocument> Made = MakeEmptyMap(EWorldBuilderMapType::Coop);
	FillMap(*Made);
	const TSharedPtr<FWorldBuilderDocument> First = SaveAndOpen(*Made);
	if (not TestTrue(TEXT("The co-op map opens again"), First.IsValid()))
	{
		return false;
	}
	for (const EWorldBuilderMapType Other : {EWorldBuilderMapType::Skirmish, EWorldBuilderMapType::Mission, EWorldBuilderMapType::Coop})
	{
		FWorldBuilderDocument Changed = *First;
		Changed.Header.Type = Other;
		const TSharedPtr<FWorldBuilderDocument> Between = SaveAndOpen(Changed);
		if (not TestTrue(FString::Printf(TEXT("The map opens as kind %d"), static_cast<int32>(Other)), Between.IsValid()))
		{
			continue;
		}
		Between->Header.Type = EWorldBuilderMapType::Coop;
		const TSharedPtr<FWorldBuilderDocument> Back = SaveAndOpen(*Between);
		if (not TestTrue(TEXT("The map opens as a co-op map again"), Back.IsValid()))
		{
			continue;
		}
		const FString Different = Compare(*First, *Back);
		TestTrue(FString::Printf(TEXT("After saving a co-op map as kind %d and making it co-op again, these parts are not as before: %s"),
		                         static_cast<int32>(Other), *Different), Different.IsEmpty());
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6FullListsTest, "RTS.WorldBuilder.Attack6.EveryFullListOpensAgain",
	WorldBuilderAttack6DocumentPrivate::Flags)

/** Presses every "add" command more often than a map has room for. The map that is left must be full, and open again after saving. */
bool FWorldBuilderAttack6FullListsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6DocumentPrivate;
	const TSharedRef<FWorldBuilderDocument> Map = MakeEmptyMap(EWorldBuilderMapType::Mission);
	UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderUnitEntry& Unit = Catalog->Units.AddDefaulted_GetRef();
	Unit.Id = UnitId;
	Unit.bIsForPlayer = true;
	FWorldBuilderMissionEditor Editor;
	Editor.Begin(*Map, *Catalog, [](FWorldBuilderEdit&&) {});
	const FWorldBuilderMission& Mission = Map->Mission;
	const auto Press = [](const int32 Limit, const TFunctionRef<void(int32 Time)> Command)
	{
		for (int32 Time = 0; Time < Limit + TooMany; ++Time)
		{
			Command(Time);
		}
	};
	Press(WorldBuilderMissionLimits::MaxPoints, [&Editor](const int32 Time)
	{
		const FIntPoint Cell(Time / Columns - Columns / 2, Time % Columns - Columns / 2);
		Editor.PressPoint(FVector2D(Cell) * StepCm);
		Editor.ReleasePoint();
	});
	Press(WorldBuilderMissionLimits::MaxGroups, [&Editor, &Mission](const int32 Time)
	{
		Editor.PlaceGroupAtPoint(EWorldBuilderGroupType::Own, Mission.Points[Time % Mission.Points.Num()].Key);
	});
	Press(WorldBuilderMissionLimits::MaxObjectives, [&Editor](int32) { Editor.AddObjective(); });
	Press(WorldBuilderShotLimits::MaxShots, [&Editor](int32) { Editor.AddShot(FWorldBuilderView()); });
	Press(WorldBuilderTriggerLimits::MaxFolders, [&Editor](int32) { (void)Editor.GetTriggers().AddFolder(); });
	Press(WorldBuilderVariableLimits::MaxVariables, [&Editor](int32) { (void)Editor.GetTriggers().AddVariable(); });
	TestEqual(TEXT("Points on a full map"), Mission.Points.Num(), WorldBuilderMissionLimits::MaxPoints);
	TestEqual(TEXT("Forces on a full map"), Mission.Groups.Num(), WorldBuilderMissionLimits::MaxGroups);
	TestEqual(TEXT("Objectives of a full map"), Mission.Objectives.Num(), WorldBuilderMissionLimits::MaxObjectives);
	TestEqual(TEXT("Shots of a full map"), Mission.Shots.Num(), WorldBuilderShotLimits::MaxShots);
	TestEqual(TEXT("Folders of a full map"), Mission.TriggerFolders.Num(), WorldBuilderTriggerLimits::MaxFolders);
	TestEqual(TEXT("Variables of a full map"), Mission.Variables.Num(), WorldBuilderVariableLimits::MaxVariables);
	const TSharedPtr<FWorldBuilderDocument> Opened = SaveAndOpen(*Map);
	if (not TestTrue(TEXT("The full map opens again"), Opened.IsValid()))
	{
		return false;
	}
	const FWorldBuilderMission& Read = Opened->Mission;
	TestTrue(FString::Printf(TEXT("The opened map has %d points, %d forces, %d objectives and %d shots"), Read.Points.Num(), Read.Groups.Num(),
	                         Read.Objectives.Num(), Read.Shots.Num()), Read.Points.Num() == Mission.Points.Num()
	                         && Read.Groups.Num() == Mission.Groups.Num() && Read.Objectives == Mission.Objectives && Read.Shots == Mission.Shots);
	TestTrue(TEXT("The folders and variables come back as they were"),
	         Read.TriggerFolders == Mission.TriggerFolders && Read.Variables == Mission.Variables);
	return true;
}

#endif
