// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 19: what one edit costs on a large map: mirroring, a letter in a name, and undo of a large deletion.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/PlatformTime.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderStatementTable.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAutoMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrainData.h"
#include "WorldBuilderTriggerTestParts.h"

namespace WorldBuilderAttack19EditPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	// Shorter than this nobody minds, whatever the reason.
	constexpr double LeastSeconds = 0.25;
	const FName Crate(TEXT("attack19_crate"));

	/** @return The shortest of a few tries, because other programs disturb the clock. */
	double Measure(const TFunctionRef<double()> Try)
	{
		constexpr int32 MostTries = 3;
		constexpr double LongEnough = 1.0;
		double Shortest = Try();
		double Total = Shortest;
		for (int32 Index = 1; Index < MostTries && Total < LongEnough; ++Index)
		{
			const double Seconds = Try();
			Shortest = FMath::Min(Shortest, Seconds);
			Total += Seconds;
		}
		return Shortest;
	}

	/** @param Side 1 for the north, -1 for the south. */
	void AddCrates(FWorldBuilderDocument& Document, const int32 Count, const double Side)
	{
		constexpr int32 PerRow = 40;
		constexpr double GapCm = 300.0;
		constexpr double FirstCm = 3000.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Crate;
			Object.Position = FVector2D(Side * (FirstCm + GapCm * (Index / PerRow)), GapCm * (Index % PerRow));
			Document.AddObject(Object);
		}
	}

	TArray<FWorldBuilderTrigger> MakeTriggers(const int32 Count, const int32 ActionsEach, const FWorldBuilderStatement& Action)
	{
		TArray<FWorldBuilderStatement> Actions;
		Actions.Init(Action, ActionsEach);
		TArray<FWorldBuilderTrigger> Triggers;
		for (int32 Id = 1; Id <= Count; ++Id)
		{
			Triggers.Add(MakeTrigger(Id, {WorldBuilderStatements::Make(EKind::MatchStarts)}, Actions));
		}
		return Triggers;
	}

	void MakeSmall(FWorldBuilderDocument& Document)
	{
		Document.Header.Type = EWorldBuilderMapType::Mission;
		Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
	}

	/** @return Options that copy the south to the north. */
	FWorldBuilderMirrorOptions MakeOptions()
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Mission);
		Options.Way = EWorldBuilderMirrorWay::Flip;
		Options.Side = EWorldBuilderMirrorSide::South;
		return Options;
	}

	const auto GetNoOffset = [](const FName) { return FVector2D::ZeroVector; };

	/** @return The seconds that "Mirror once" takes to clear the north. */
	double MirrorOnce(const int32 Crates, const int32 Triggers, const int32 ActionsEach, int32& OutLeft)
	{
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		constexpr double North = 1.0;
		AddCrates(Document, Crates, North);
		Document.Mission.Triggers = MakeTriggers(Triggers, ActionsEach, MakeWait(1.f));
		FWorldBuilderEdit Edit;
		const double Before = FPlatformTime::Seconds();
		WorldBuilderMirror::MirrorContent(MakeOptions(), GetNoOffset, Document, Edit);
		const double Seconds = FPlatformTime::Seconds() - Before;
		OutLeft = Document.Objects.Num();
		return Seconds;
	}

	/** @return The seconds that the mirror takes to follow when the player deletes all crates of the south. */
	double DeleteSouth(const int32 Crates, const int32 Triggers, const int32 ActionsEach, int32& OutLeft)
	{
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		constexpr double North = 1.0;
		AddCrates(Document, Crates, -North);
		FWorldBuilderEdit Edit;
		for (const FWorldBuilderObject& Object : Document.Objects)
		{
			Edit.Objects.Add({Object, TOptional<FWorldBuilderObject>()});
		}
		Document.Objects.Reset();
		AddCrates(Document, Crates, North);
		Document.Mission.Triggers = MakeTriggers(Triggers, ActionsEach, MakeWait(1.f));
		FWorldBuilderEdit Copy;
		const double Before = FPlatformTime::Seconds();
		(void)WorldBuilderAutoMirror::CopyContent(MakeOptions(), GetNoOffset, Edit, Document, Copy);
		const double Seconds = FPlatformTime::Seconds() - Before;
		OutLeft = Document.Objects.Num();
		return Seconds;
	}

	/** @return The seconds of one letter in the name of a trigger, on a full map on which every line runs this trigger. */
	double TypeLetter(const int32 CalledId)
	{
		constexpr int32 ActionsEach = 20;
		constexpr int32 Letters = 3;
		const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderStatement Run = WorldBuilderStatements::Make(EKind::RunTrigger);
		Run.SetKey(EWorldBuilderField::Trigger, CalledId);
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		Document.Mission.Triggers = MakeTriggers(WorldBuilderTriggerLimits::MaxTriggers, ActionsEach, Run);
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
		Editor.Begin(Document, *Catalog, [&History](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
		Editor.GetTriggers().SelectTrigger(1);
		double Shortest = TNumericLimits<double>::Max();
		for (int32 Letter = 1; Letter <= Letters; ++Letter)
		{
			constexpr bool bIsFinal = false;
			const double Before = FPlatformTime::Seconds();
			Editor.GetTriggers().Rename(FString::ChrN(Letter, TEXT('a')), bIsFinal);
			Shortest = FMath::Min(Shortest, FPlatformTime::Seconds() - Before);
		}
		return Shortest;
	}

	/** @return The seconds of undo and redo together, after everything on a map was deleted at once. */
	double UndoDeletion(const int32 Crates, bool& bOutIsRight)
	{
		FWorldBuilderDocument Document;
		MakeSmall(Document);
		constexpr double North = 1.0;
		AddCrates(Document, Crates, North);
		const TArray<FWorldBuilderObject> All = Document.Objects;
		FWorldBuilderEdit Edit;
		for (const FWorldBuilderObject& Object : All)
		{
			Edit.Objects.Add({Object, TOptional<FWorldBuilderObject>()});
		}
		Document.Objects.Reset();
		FWorldBuilderHistory History;
		History.Add(MoveTemp(Edit));
		FWorldBuilderTerrainData Terrain;
		const double Before = FPlatformTime::Seconds();
		(void)History.Undo(Document, Terrain);
		const double Middle = FPlatformTime::Seconds();
		bOutIsRight = Document.Objects == All;
		const double Again = FPlatformTime::Seconds();
		(void)History.Redo(Document, Terrain);
		bOutIsRight &= Document.Objects.IsEmpty();
		return Middle - Before + FPlatformTime::Seconds() - Again;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19MirrorTest, "RTS.WorldBuilder.Attack19.MirrorOverManyObjectsWithManyTriggers",
	WorldBuilderAttack19EditPrivate::Flags)

/**
 * The player presses "Mirror" with "Clear the rest first" on a map with many objects and many triggers. Taking the objects away is
 * quick, and so is reading the triggers, so both together must not take much longer than each of them.
 */
bool FWorldBuilderAttack19MirrorTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19EditPrivate;
	constexpr int32 Crates = 1000;
	constexpr int32 Triggers = 500;
	constexpr int32 ActionsEach = 10;
	constexpr double MostTimes = 10.0;
	int32 Left = INDEX_NONE;
	const double OnlyCrates = Measure([&Left] { return MirrorOnce(Crates, 0, 0, Left); });
	const double OnlyTriggers = Measure([&Left] { return MirrorOnce(0, Triggers, ActionsEach, Left); });
	const double Both = Measure([&Left] { return MirrorOnce(Crates, Triggers, ActionsEach, Left); });
	TestEqual(TEXT("Crates that are left in the cleared half"), Left, 0);
	TestTrue(FString::Printf(TEXT("Mirroring takes %.3f s with %d objects to clear, %.3f s with %d lines in triggers, and %.3f s with both"),
	                         OnlyCrates, Crates, OnlyTriggers, Triggers * ActionsEach, Both),
	         Both < LeastSeconds || Both < (OnlyCrates + OnlyTriggers) * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19FollowTest, "RTS.WorldBuilder.Attack19.DeleteManyObjectsWhileMirroring",
	WorldBuilderAttack19EditPrivate::Flags)

/** Mirroring is on, and the player selects a forest or a base and deletes it. The twins go too; the triggers must not make that slow. */
bool FWorldBuilderAttack19FollowTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19EditPrivate;
	constexpr int32 Crates = 1000;
	constexpr int32 Triggers = 500;
	constexpr int32 ActionsEach = 10;
	constexpr double MostTimes = 10.0;
	int32 Left = INDEX_NONE;
	const double OnlyCrates = Measure([&Left] { return DeleteSouth(Crates, 0, 0, Left); });
	const double OnlyTriggers = Measure([&Left] { return DeleteSouth(0, Triggers, ActionsEach, Left); });
	const double Both = Measure([&Left] { return DeleteSouth(Crates, Triggers, ActionsEach, Left); });
	TestEqual(TEXT("Twins that are left"), Left, 0);
	TestTrue(FString::Printf(TEXT("The mirror follows in %.3f s for %d deleted objects, %.3f s for %d lines in triggers, and %.3f s for both"),
	                         OnlyCrates, Crates, OnlyTriggers, Triggers * ActionsEach, Both),
	         Both < LeastSeconds || Both < (OnlyCrates + OnlyTriggers) * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19LetterTest, "RTS.WorldBuilder.Attack19.LetterWhenLinesNameTheLastTrigger",
	WorldBuilderAttack19EditPrivate::Flags)

/** Every letter that the player types is an edit. It must not matter whether the lines of the map run its first trigger or its last. */
bool FWorldBuilderAttack19LetterTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19EditPrivate;
	constexpr double MostTimes = 2.0;
	const double First = TypeLetter(1);
	const double Last = TypeLetter(WorldBuilderTriggerLimits::MaxTriggers);
	TestTrue(FString::Printf(TEXT("One letter takes %.3f s when all lines run the first trigger, and %.3f s when they run the last one"),
	                         First, Last), Last < LeastSeconds || Last < First * MostTimes);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack19UndoTest, "RTS.WorldBuilder.Attack19.UndoOfDeletingEverything",
	WorldBuilderAttack19EditPrivate::Flags)

/** The player selects everything on a full map, deletes it, and takes that back. Four times as many objects are four times the work. */
bool FWorldBuilderAttack19UndoTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack19EditPrivate;
	constexpr int32 Times = 4;
	constexpr int32 Many = WorldBuilderLimits::MaxObjects;
	constexpr double MostTimes = 9.0;
	bool bIsRight = false;
	const double Few = Measure([&bIsRight] { return UndoDeletion(Many / Times, bIsRight); });
	TestTrue(TEXT("Undo brings the objects back as they were, and redo takes them away"), bIsRight);
	const double All = Measure([&bIsRight] { return UndoDeletion(Many, bIsRight); });
	TestTrue(TEXT("The same on a full map"), bIsRight);
	TestTrue(FString::Printf(TEXT("Undo and redo take %.3f s for %d objects and %.3f s for %d"), Few, Many / Times, All, Many),
	         All < LeastSeconds || All < Few * MostTimes);
	return true;
}

#endif
