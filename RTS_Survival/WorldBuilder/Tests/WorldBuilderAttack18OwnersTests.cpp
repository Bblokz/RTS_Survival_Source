// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on whose units are whose after starts change and after a map became another kind of map.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMirror.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderStartOwners.h"

namespace WorldBuilderAttack18OwnersPrivate
{
	using EOwner = EWorldBuilderOwner;
	using EType = EWorldBuilderMapType;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FVector2D South(-12000.0, 0.0);
	const FVector2D North(12000.0, 0.0);
	const FVector2D East(0.0, 12000.0);
	// Where the units of a base stand, seen from its start.
	const FVector2D Beside(1000.0, 3000.0);

	struct FMap
	{
		FMap(const EType Type, const TArray<FVector2D>& Starts)
		{
			Document.Header.Type = Type;
			Document.Header.ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
			for (const FVector2D& Start : Starts)
			{
				Document.Header.Starts.AddDefaulted_GetRef().Position = Start;
			}
		}

		/** @return The key of a tank. */
		int32 AddTank(const EOwner Owner, const FVector2D& Place)
		{
			FWorldBuilderObject Tank;
			Tank.CatalogId = TEXT("attack18_tank");
			Tank.Position = Place;
			Tank.Owner = Owner;
			return Document.AddObject(Tank);
		}

		/** @return What the editor calls the owner of the tank; a match gives the tank to the same one. */
		FString GetOwnerName(const int32 Key) const { return GetShownName(Document.FindObject(Key)->Owner); }

		FString GetShownName(const EOwner Owner) const
		{
			return WorldBuilderOwners::GetName(WorldBuilderOwners::Fit(Owner, Document.Header.Type), Document.Header.Type).ToString();
		}

		/** @return What the editor calls the start that is nearest to the tank. */
		FString GetBaseName(const int32 Key) const { return GetBaseNameAt(Document.FindObject(Key)->Position); }

		FString GetBaseNameAt(const FVector2D& Place) const
		{
			const int32 Start = WorldBuilderMirror::FindStart(Document.Header.Starts, Place, Document.Header.GetHalfExtentCm());
			return WorldBuilderOwners::GetStartName(Start, Document.Header.Type).ToString();
		}

		/** Copies the part of the map around a place to the other side, as the Mirror window does it. */
		void MirrorFrom(const FVector2D& Place)
		{
			FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(Document.Header.Type);
			Options.Way = EWorldBuilderMirrorWay::Turn;
			Options.Side = WorldBuilderMirror::FindSide(Options, Place);
			FWorldBuilderEdit Edit;
			WorldBuilderMirror::MirrorContent(Options, [](const FName) { return FVector2D::ZeroVector; }, Document, Edit);
		}

		const FWorldBuilderObject* FindTankAt(const FVector2D& Place) const
		{
			constexpr double SameCm = 50.0;
			return Document.Objects.FindByPredicate([&Place](const FWorldBuilderObject& Object)
			{
				return Object.Position.Equals(Place, SameCm);
			});
		}

		FWorldBuilderDocument Document;
	};
}

/**
 * A mission becomes a skirmish map. The editor says: the units of the enemy "will belong to the player at Start 2". They stand around start 2.
 * Now the player presses Swap places, 1 / 2. "When two players swap, their units stay with the base where they stand": tanks that were placed
 * on the skirmish map do so, but the old ones stay with number 2, who now begins at the other end of the map. In the match hostile tanks stand
 * in the base of player 1.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18SwapOldMissionTest, "RTS.WorldBuilder.Attack18.SwapOnAMapThatWasAMission",
	WorldBuilderAttack18OwnersPrivate::Flags)

bool FWorldBuilderAttack18SwapOldMissionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18OwnersPrivate;
	FMap Map(EType::Mission, {South, North});
	const int32 Old = Map.AddTank(EOwner::Enemy, North + Beside);
	Map.Document.Header.Type = EType::Skirmish;
	const int32 New = Map.AddTank(EOwner::Player2, North - Beside);
	TestEqual(TEXT("Owner of the old enemy tank on the skirmish map"), Map.GetOwnerName(Old), Map.GetOwnerName(New));

	FWorldBuilderEdit Edit;
	WorldBuilderStartOwners::SwapStarts(Map.Document, 0, 1, Edit);
	TestEqual(TEXT("After the swap: owner of a tank of the skirmish map, against the base where it stands"), Map.GetOwnerName(New),
	          Map.GetBaseName(New));
	TestEqual(TEXT("After the swap: owner of a tank from the time as a mission, against the base where it stands"), Map.GetOwnerName(Old),
	          Map.GetBaseName(Old));
	return true;
}

/**
 * The same map with three starts, and the player deletes start 1. "The units of the players after it follow their start": the old start 2 is
 * start 1 now. The tanks from the time as a mission stay with number 2, and that is now the player who was number 3.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18DeleteOldMissionTest, "RTS.WorldBuilder.Attack18.DeleteAStartOfAMapThatWasAMission",
	WorldBuilderAttack18OwnersPrivate::Flags)

bool FWorldBuilderAttack18DeleteOldMissionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18OwnersPrivate;
	FMap Map(EType::Mission, {South, North, East});
	const int32 Old = Map.AddTank(EOwner::Enemy, North + Beside);
	Map.Document.Header.Type = EType::Skirmish;
	const int32 New = Map.AddTank(EOwner::Player2, North - Beside);

	FWorldBuilderEdit Edit;
	WorldBuilderStartOwners::RemoveStart(Map.Document, 0, Edit);
	TestEqual(TEXT("Start 1 is gone: owner of a tank of the skirmish map, against the base where it stands"), Map.GetOwnerName(New),
	          Map.GetBaseName(New));
	TestEqual(TEXT("Start 1 is gone: owner of a tank from the time as a mission, against the base where it stands"), Map.GetOwnerName(Old),
	          Map.GetBaseName(Old));
	return true;
}

/**
 * The same map, and the player mirrors the half of start 2 to make the match fair. "A mirrored unit belongs to the player that begins on its
 * side." The copies of the old enemy tanks belong to start 2 as well, so one player has the tanks of both sides and player 1 has none.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18MirrorOldMissionTest, "RTS.WorldBuilder.Attack18.MirrorAMapThatWasAMission",
	WorldBuilderAttack18OwnersPrivate::Flags)

bool FWorldBuilderAttack18MirrorOldMissionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18OwnersPrivate;
	const FVector2D OldPlace = North + Beside;
	const FVector2D NewPlace = North - Beside;
	FMap Map(EType::Mission, {South, North});
	(void)Map.AddTank(EOwner::Enemy, OldPlace);
	Map.Document.Header.Type = EType::Skirmish;
	(void)Map.AddTank(EOwner::Player2, NewPlace);
	Map.MirrorFrom(North);

	const FWorldBuilderObject* const NewCopy = Map.FindTankAt(-NewPlace);
	const FWorldBuilderObject* const OldCopy = Map.FindTankAt(-OldPlace);
	if (not TestTrue(TEXT("Both tanks have a copy"), NewCopy && OldCopy))
	{
		return false;
	}
	TestEqual(TEXT("Owner of the copy of a tank of the skirmish map"), Map.GetShownName(NewCopy->Owner), Map.GetBaseNameAt(-NewPlace));
	TestEqual(TEXT("Owner of the copy of a tank from the time as a mission"), Map.GetShownName(OldCopy->Owner), Map.GetBaseNameAt(-OldPlace));
	return true;
}

/**
 * The other way round: a skirmish map becomes a mission, so the tanks of players 2 to 4 are tanks of the enemy, and the player places some
 * more enemies. Every one is shown as "Enemy". After mirroring the enemy's half some copies are enemies and others belong to the player: what
 * decides is a number from before that nobody can see.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18MirrorEnemiesTest, "RTS.WorldBuilder.Attack18.MirrorEnemiesOfAnOldSkirmish",
	WorldBuilderAttack18OwnersPrivate::Flags)

bool FWorldBuilderAttack18MirrorEnemiesTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18OwnersPrivate;
	const FVector2D OldPlace = North + Beside;
	const FVector2D NewPlace = North - Beside;
	FMap Map(EType::Skirmish, {South, North});
	const int32 Old = Map.AddTank(EOwner::Player2, OldPlace);
	Map.Document.Header.Type = EType::Mission;
	const int32 New = Map.AddTank(EOwner::Enemy, NewPlace);
	TestEqual(TEXT("What the editor calls both tanks"), Map.GetOwnerName(Old), Map.GetOwnerName(New));
	Map.MirrorFrom(North);

	const FWorldBuilderObject* const OldCopy = Map.FindTankAt(-OldPlace);
	const FWorldBuilderObject* const NewCopy = Map.FindTankAt(-NewPlace);
	if (not TestTrue(TEXT("Both tanks have a copy"), OldCopy && NewCopy))
	{
		return false;
	}
	TestEqual(TEXT("Two tanks of the enemy stand side by side: owner of the copy of the older one, against that of the newer one"),
	          Map.GetShownName(OldCopy->Owner), Map.GetShownName(NewCopy->Owner));
	return true;
}

/**
 * A co-op map. At the base of the second player stand a placed tank and a force of the player with "for the second player". The maker presses
 * Swap places, First player / Second player. "When two players swap, their units stay with the base where they stand." The tank does, the
 * force does not: it now belongs to the player at the other end of the map.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18SwapCoopTest, "RTS.WorldBuilder.Attack18.SwapThePlayersOfACoopMap",
	WorldBuilderAttack18OwnersPrivate::Flags)

bool FWorldBuilderAttack18SwapCoopTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18OwnersPrivate;
	FMap Map(EType::Coop, {South, North, East});
	const auto AddForce = [&Map](const FVector2D& Place, const bool bForSecondPlayer)
	{
		FWorldBuilderGroup Force;
		Force.Type = EWorldBuilderGroupType::Own;
		Force.Position = Place;
		Force.Units = {{FName(TEXT("attack18_squad")), 1}};
		Force.bForSecondPlayer = bForSecondPlayer;
		(void)Map.Document.AddGroup(Force);
	};
	constexpr bool bForSecondPlayer = true;
	AddForce(South + Beside, not bForSecondPlayer);
	AddForce(North + Beside, bForSecondPlayer);
	const int32 Tank = Map.AddTank(EOwner::Player2, North - Beside);

	FWorldBuilderEdit Edit;
	WorldBuilderStartOwners::SwapStarts(Map.Document, 0, 1, Edit);
	TestEqual(TEXT("After the swap: owner of the placed tank, against the base where it stands"), Map.GetOwnerName(Tank), Map.GetBaseName(Tank));
	for (const FWorldBuilderGroup& Force : Map.Document.Mission.Groups)
	{
		TestEqual(TEXT("After the swap: owner of a force, against the base where it stands"),
		          Map.GetShownName(WorldBuilderOwnedObjects::GetOwner(Map.Document, Force)), Map.GetBaseNameAt(Force.Position));
	}
	return true;
}

namespace WorldBuilderAttack18OwnersPrivate
{
	/** A skirmish map beside a small model of it: where each tank has its home, whatever number the start there has. */
	struct FModel
	{
		explicit FModel(const int32 Seed)
			: Random(Seed)
			, Map(EType::Skirmish, {})
		{
			for (int32 Index = 0; Index < WorldBuilderLimits::MaxStartPositions; ++Index)
			{
				AddStart();
			}
		}

		void AddStart()
		{
			constexpr double GapCm = 100.0;
			const FVector2D Place(++StartsMade * GapCm, 0.0);
			Map.Document.Header.Starts.AddDefaulted_GetRef().Position = Place;
			const EOwner Owner = WorldBuilderOwners::GetStartOwner(Map.Document.Header.Starts.Num() - 1, EType::Skirmish);
			// Units that waited for this number come to it.
			for (const FWorldBuilderObject& Object : Map.Document.Objects)
			{
				Homes.FindChecked(Object.Key) = Object.Owner == Owner ? Place : Homes.FindChecked(Object.Key);
			}
			Homes.Add(Map.AddTank(Owner, Place), Place);
			Steps += TEXT(" add");
		}

		void Step()
		{
			const int32 Count = Map.Document.Header.Starts.Num();
			const int32 First = Random.RandHelper(Count);
			const int32 Second = Random.RandHelper(Count);
			constexpr int32 Kinds = 3;
			const int32 Kind = Random.RandHelper(Kinds);
			FWorldBuilderEdit Edit;
			if (Kind == 0 && Count < WorldBuilderLimits::MaxStartPositions)
			{
				AddStart();
			}
			else if (Kind == 1 && Count > 1)
			{
				WorldBuilderStartOwners::RemoveStart(Map.Document, First, Edit);
				Steps += FString::Printf(TEXT(" delete%d"), First + 1);
			}
			else if (First != Second)
			{
				WorldBuilderStartOwners::SwapStarts(Map.Document, First, Second, Edit);
				Steps += FString::Printf(TEXT(" swap%d/%d"), First + 1, Second + 1);
			}
		}

		/** @return The first tank that fights for the wrong player, or nothing. */
		FString FindFault() const
		{
			const TArray<FWorldBuilderStart>& Starts = Map.Document.Header.Starts;
			for (const FWorldBuilderObject& Object : Map.Document.Objects)
			{
				const FVector2D& Home = Homes.FindChecked(Object.Key);
				const int32 Expected = Starts.IndexOfByPredicate([&Home](const FWorldBuilderStart& Start) { return Start.Position == Home; });
				const int32 Real = WorldBuilderOwners::GetStart(Object.Owner);
				const bool bIsRight = Expected == INDEX_NONE ? not Starts.IsValidIndex(Real) : Real == Expected;
				if (not bIsRight)
				{
					return FString::Printf(TEXT("tank %d belongs to start %d, expected %d (0 = one that is not on the map); steps:%s"), Object.Key,
					                       Real + 1, Expected + 1, *Steps);
				}
			}
			return FString();
		}

		FRandomStream Random;
		FMap Map;
		TMap<int32, FVector2D> Homes;
		FString Steps;
		int32 StartsMade = 0;
	};
}

/**
 * Deletes, adds and swaps the starts of a skirmish map in any order. A tank always belongs to who begins at its base, and one whose base is
 * gone belongs to nobody on the map until a new start gets its number.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18NumbersTest, "RTS.WorldBuilder.Attack18.UnitsFollowTheNumbersOfStarts",
	WorldBuilderAttack18OwnersPrivate::Flags)

bool FWorldBuilderAttack18NumbersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18OwnersPrivate;
	constexpr int32 Runs = 200;
	constexpr int32 StepsPerRun = 12;
	for (int32 Seed = 1; Seed <= Runs; ++Seed)
	{
		FModel Model(Seed);
		for (int32 Step = 0; Step < StepsPerRun; ++Step)
		{
			Model.Step();
			const FString Fault = Model.FindFault();
			if (not Fault.IsEmpty())
			{
				AddError(FString::Printf(TEXT("Seed %d: %s"), Seed, *Fault));
				return false;
			}
		}
	}
	return true;
}

#endif
