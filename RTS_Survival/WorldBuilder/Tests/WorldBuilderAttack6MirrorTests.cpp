// Copyright (C) Bas Blokzijl - All rights reserved.

// Attack round 6: the numbers that starts get when a map is mirrored, with only some kinds of things chosen in the window.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"

namespace WorldBuilderAttack6MirrorPrivate
{
	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FVector2D LastStart(-10000.0, 500.0);

	// The pivot of every thing of these maps is its middle.
	const auto GetNoOffset = [](const FName) { return FVector2D::ZeroVector; };

	/** A skirmish map for four of which only the last start lies in the south. */
	FWorldBuilderDocument MakeMap()
	{
		FWorldBuilderDocument Document;
		Document.Header.Type = EWorldBuilderMapType::Skirmish;
		Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		Document.Header.Starts.Add({FVector2D(15000.0, 15000.0), 0.f});
		Document.Header.Starts.Add({FVector2D(15000.0, -15000.0), 0.f});
		Document.Header.Starts.Add({FVector2D(10000.0, -500.0), 0.f});
		Document.Header.Starts.Add({LastStart, 0.f});
		return Document;
	}

	/** @return The key of a tank beside the last start, of the player who begins there. */
	int32 AddTank(FWorldBuilderDocument& Document)
	{
		FWorldBuilderObject Tank;
		Tank.CatalogId = FName(TEXT("tank"));
		Tank.Position = LastStart + FVector2D(0.0, 1000.0);
		Tank.Owner = EWorldBuilderOwner::Player4;
		return Document.AddObject(Tank);
	}

	FWorldBuilderMirrorOptions MakeOptions(const bool bObjects)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(EWorldBuilderMapType::Skirmish);
		Options.Way = EWorldBuilderMirrorWay::Turn;
		Options.Side = EWorldBuilderMirrorSide::South;
		Options.bObjects = bObjects;
		return Options;
	}

	/** @return The number of the player who begins at this place, starting with 1; 0 for nobody. */
	int32 GetPlayerAt(const FWorldBuilderDocument& Document, const FVector2D& Place)
	{
		return WorldBuilderMirror::FindStart(Document.Header.Starts, Place, WorldBuilderMirror::SamePlaceCm) + 1;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6StartsOnlyTest, "RTS.WorldBuilder.Attack6.MirrorOnlyTheStarts",
	WorldBuilderAttack6MirrorPrivate::Flags)

/** Mirrors the starts and leaves the objects alone. The tank beside a start still belongs to the player who begins there. */
bool FWorldBuilderAttack6StartsOnlyTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6MirrorPrivate;
	for (const bool bObjects : {true, false})
	{
		FWorldBuilderDocument Document = MakeMap();
		const int32 Key = AddTank(Document);
		FWorldBuilderEdit Edit;
		WorldBuilderMirror::MirrorContent(MakeOptions(bObjects), GetNoOffset, Document, Edit);
		const TCHAR* const What = bObjects ? TEXT("Starts and objects mirrored") : TEXT("Only the starts mirrored");
		const FWorldBuilderObject* const Tank = Document.FindObject(Key);
		const int32 Player = GetPlayerAt(Document, LastStart);
		if (not TestTrue(FString::Printf(TEXT("%s: the start and the tank in the south are still there"), What), Tank && Player > 0))
		{
			continue;
		}
		TestEqual(FString::Printf(TEXT("%s (%d starts left): the tank beside the start of player %d belongs to player"), What,
		                          Document.Header.Starts.Num(), Player), static_cast<int32>(Tank->Owner), Player);
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack6StartsUndoTest, "RTS.WorldBuilder.Attack6.UndoMirrorOfOnlyTheStarts",
	WorldBuilderAttack6MirrorPrivate::Flags)

/** Undo and redo of the same, whatever has to change with the starts. */
bool FWorldBuilderAttack6StartsUndoTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack6MirrorPrivate;
	constexpr bool bObjects = false;
	FWorldBuilderDocument Document = MakeMap();
	(void)AddTank(Document);
	const TArray<FWorldBuilderObject> ObjectsBefore = Document.Objects;
	const TArray<FWorldBuilderStart> StartsBefore = Document.Header.Starts;
	FWorldBuilderEdit Edit;
	WorldBuilderMirror::MirrorContent(MakeOptions(bObjects), GetNoOffset, Document, Edit);
	const TArray<FWorldBuilderObject> ObjectsAfter = Document.Objects;
	const TArray<FWorldBuilderStart> StartsAfter = Document.Header.Starts;
	FWorldBuilderHistory History;
	History.Add(MoveTemp(Edit));
	(void)History.Undo(Document, Document.Terrain);
	TestTrue(FString::Printf(TEXT("Undo brings back the %d starts (now %d) and the owner of the tank"), StartsBefore.Num(),
	                         Document.Header.Starts.Num()), Document.Header.Starts == StartsBefore && Document.Objects == ObjectsBefore);
	(void)History.Redo(Document, Document.Terrain);
	TestTrue(FString::Printf(TEXT("Redo gives the same %d starts (now %d) and owners as the first time"), StartsAfter.Num(),
	                         Document.Header.Starts.Num()), Document.Header.Starts == StartsAfter && Document.Objects == ObjectsAfter);
	return true;
}

#endif
