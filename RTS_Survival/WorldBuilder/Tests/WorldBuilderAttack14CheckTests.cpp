// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on the map check: what it says about forces, placed units, the unit limit and how a match is won, against what a match does.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderUnitLimit.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"
#include "WorldBuilderTriggerTestParts.h"

// With the scale of 1 cm that a ground without a landscape has, the check looks at millions of vertices around each start.
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack14GroundScale, UWorldBuilderTerrain, M_LandscapeScale);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack14GroundOrigin, UWorldBuilderTerrain, M_Origin);

namespace WorldBuilderAttack14CheckPrivate
{
	using namespace WorldBuilderTriggerTestParts;
	using EKind = EWorldBuilderStatementKind;
	using EGroup = EWorldBuilderGroupType;
	using EObjective = EWorldBuilderObjectiveKind;
	using ESide = EWorldBuilderTriggerSide;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FName Tank(TEXT("attack14_tank"));
	const FName Bunker(TEXT("attack14_bunker"));
	const FName EnemySquad(TEXT("attack14_enemy"));
	const FName OwnSquad(TEXT("attack14_own"));
	constexpr int32 FullForce = WorldBuilderMissionLimits::MaxUnitsPerGroup;
	const FVector2D PlayerStart(-15000.0, 0.0);
	const FVector2D SecondStart(15000.0, 0.0);
	const FVector2D ThirdStart(0.0, 18000.0);
	// Far from every start.
	const FVector2D Field(0.0, -12000.0);
	const FVector2D Elsewhere(8000.0, -12000.0);

	UWorldBuilderCatalog* MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderCatalogEntry& Entry = Catalog->Entries.AddDefaulted_GetRef();
		Entry.Id = Tank;
		Entry.Category = EWorldBuilderCategory::Tanks;
		Entry.Army = EWorldBuilderArmy::Soviet;
		FWorldBuilderCatalogEntry& Pit = Catalog->Entries.AddDefaulted_GetRef();
		Pit.Id = Bunker;
		Pit.Category = EWorldBuilderCategory::WeaponPits;
		Pit.Army = EWorldBuilderArmy::Soviet;
		Catalog->Units.AddDefaulted_GetRef().Id = EnemySquad;
		FWorldBuilderUnitEntry& Own = Catalog->Units.AddDefaulted_GetRef();
		Own.Id = OwnSquad;
		Own.bIsForPlayer = true;
		return Catalog;
	}

	/** A map on flat ground. A mission has an objective that can be won; the check has no errors about such a map. */
	struct FMap
	{
		explicit FMap(const EWorldBuilderMapType Type, const TArray<FVector2D>& Starts)
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			  , Catalog(MakeCatalog())
		{
			Document->Header.Type = Type;
			Document->Header.Starts.Reset();
			for (const FVector2D& Start : Starts)
			{
				Document->Header.Starts.AddDefaulted_GetRef().Position = Start;
			}
			if (Type == EWorldBuilderMapType::Mission)
			{
				(void)AddObjective(EObjective::Survive);
			}
		}

		FWorldBuilderObjective& AddObjective(const EObjective Kind)
		{
			constexpr float Minutes = 5.f;
			FWorldBuilderObjective& Objective = Document->Mission.Objectives.AddDefaulted_GetRef();
			Objective.Kind = Kind;
			Objective.Title = TEXT("Attack 14");
			Objective.Minutes = Kind == EObjective::Survive || Kind == EObjective::Hold ? Minutes : 0.f;
			return Objective;
		}

		/** @return Its key. */
		int32 AddForce(const EGroup Type, const int32 Units, const FVector2D& Place, const bool bForSecondPlayer = false)
		{
			FWorldBuilderGroup Force;
			Force.Type = Type;
			Force.Position = Place;
			Force.Units = {{Force.GetIsOwn() ? OwnSquad : EnemySquad, Units}};
			Force.FirstMinutes = 0.f;
			Force.bForSecondPlayer = bForSecondPlayer;
			return Document->AddGroup(Force);
		}

		int32 AddTank(const EWorldBuilderOwner Owner, const FVector2D& Place, const FName Id = Tank)
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Id;
			Object.Owner = Owner;
			Object.Position = Place;
			return Document->AddObject(Object);
		}

		/** @return The key of a circle of 30 m. */
		int32 AddRegion(const FVector2D& Place)
		{
			constexpr double RadiusCm = 3000.0;
			FWorldBuilderPoint& Region = Document->Mission.Points.AddDefaulted_GetRef();
			Region.Key = Document->TakeKey();
			Region.Name = TEXT("Bridge");
			Region.Position = Place;
			Region.Shape = EWorldBuilderRegionShape::Circle;
			Region.HalfSize = FVector2D(RadiusCm);
			return Region.Key;
		}

		TArray<FWorldBuilderIssue> Check() const
		{
			constexpr int32 Quads = 16;
			UWorldBuilderTerrain* const Terrain = NewObject<UWorldBuilderTerrain>();
			Terrain->GetMutableData().Initialise(FIntPoint(Quads, Quads), {TEXT("Ground")});
			const double Half = Document->Header.GetHalfExtentCm();
			Terrain->*GWorldBuilderAttack14GroundScale = FVector(2.0 * Half / Quads, 2.0 * Half / Quads, 1.0);
			Terrain->*GWorldBuilderAttack14GroundOrigin = FVector(-Half, -Half, 0.0);
			const auto GetRadiusCm = [](const FName) { return 100.f; };
			return WorldBuilderValidation::Check(*Document, *Terrain, *Catalog, GetRadiusCm);
		}

		TArray<FString> ListTexts(const bool bOnlyErrors = false) const
		{
			TArray<FString> Texts;
			for (const FWorldBuilderIssue& Issue : Check())
			{
				if (Issue.bIsError || not bOnlyErrors)
				{
					Texts.Add(Issue.Text.ToString());
				}
			}
			return Texts;
		}

		TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderCatalog* Catalog;
	};

	constexpr bool bOnlyErrors = true;

	/** @return What the check says about the first map and not about the second, in one line. */
	FString ListMore(const FMap& Map, const FMap& Other)
	{
		TArray<FString> Texts = Map.ListTexts();
		for (const FString& Text : Other.ListTexts())
		{
			Texts.RemoveSingle(Text);
		}
		return FString::Join(Texts, TEXT(" | "));
	}

	FString JoinErrors(const FMap& Map)
	{
		return FString::Join(Map.ListTexts(bOnlyErrors), TEXT(" | "));
	}

	/** Places units in rows with 3 m between them. */
	void AddTanks(FMap& Map, const EWorldBuilderOwner Owner, const int32 Count)
	{
		constexpr int32 PerRow = 20;
		constexpr double GapCm = 300.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			(void)Map.AddTank(Owner, Field + FVector2D(Index / PerRow, Index % PerRow) * GapCm);
		}
	}

	void AddForces(FMap& Map, const EGroup Type, const int32 Units, const bool bForSecondPlayer = false)
	{
		for (int32 Left = Units; Left > 0; Left -= FullForce)
		{
			(void)Map.AddForce(Type, FMath::Min(Left, FullForce), Field, bForSecondPlayer);
		}
	}

	/** A trigger that waits for units of a side in the region, and is right in every other way. */
	void AddListener(FMap& Map, const int32 Region, const ESide Side)
	{
		FWorldBuilderStatement Enter = MakeStatement(EKind::UnitsEnter, Region);
		Enter.Side = Side;
		Map.Document->Mission.Triggers = {MakeTrigger(1, {Enter}, {MakeMessage(TEXT("They are here."))})};
	}
}

/**
 * A mission maker fills the map with 280 units in forces and 40 tanks of the Units tool, all of the enemy. A side with 300 units gets no more
 * from the map, so no attack wave ever comes. The docs say: "The map check warns when one side begins with more than the limit." It counts
 * only the forces.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14LimitPlacedTest, "RTS.WorldBuilder.Attack14.UnitLimitCountsPlacedUnits",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14LimitPlacedTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	constexpr int32 PlacedTanks = 40;
	const auto CountErrors = [](const int32 InForces, const int32 Placed, const bool bHasLimit)
	{
		FMap Map(EWorldBuilderMapType::Mission, {PlayerStart});
		Map.Document->Mission.MatchRules.bHasUnitLimit = bHasLimit;
		AddForces(Map, EGroup::Guard, InForces);
		AddTanks(Map, EWorldBuilderOwner::Enemy, Placed);
		return Map.ListTexts(bOnlyErrors).Num();
	};
	constexpr int32 Most = WorldBuilderUnitLimit::MaxUnits;
	TestEqual(TEXT("Errors with exactly 300 units in forces"), CountErrors(Most, 0, true), 0);
	TestEqual(TEXT("Errors with 301 units in forces"), CountErrors(Most + 1, 0, true), 1);
	TestEqual(TEXT("Errors with 301 units in forces, without a limit"), CountErrors(Most + 1, 0, false), 0);
	TestEqual(TEXT("Errors with 260 units in forces and 40 placed tanks: 300 together"), CountErrors(Most - PlacedTanks, PlacedTanks, true), 0);
	TestEqual(TEXT("Errors with 280 units in forces and 40 placed tanks: 320 together, so no wave ever comes"),
	          CountErrors(Most - PlacedTanks / 2, PlacedTanks, true), 1);
	return true;
}

/** "They follow the unit limit of the player they belong to." Two people with 160 units each stay far below 300, but the check adds them up. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14LimitPlayersTest, "RTS.WorldBuilder.Attack14.UnitLimitIsForEachPlayer",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14LimitPlayersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	constexpr int32 Each = 160;
	constexpr bool bForSecondPlayer = true;
	const TArray<FVector2D> Starts = {PlayerStart, SecondStart, ThirdStart};
	const FMap Empty(EWorldBuilderMapType::Coop, Starts);
	FMap Both(EWorldBuilderMapType::Coop, Starts);
	AddForces(Both, EGroup::Own, Each);
	AddForces(Both, EGroup::Own, Each, bForSecondPlayer);
	const FString Said = ListMore(Both, Empty);
	TestTrue(FString::Printf(TEXT("Each of two players has %d of the %d units that a side can have. Expected no problem, the check says: \"%s\""),
	                         Each, WorldBuilderUnitLimit::MaxUnits, *Said), Said.IsEmpty());

	FMap One(EWorldBuilderMapType::Coop, Starts);
	AddForces(One, EGroup::Own, Each * 2);
	TestFalse(TEXT("The check says nothing when one of them has 320"), ListMore(One, Empty).IsEmpty());
	return true;
}

/**
 * "Hold the bridge": the player's own squad and an enemy guard both stand on it. The clock "only counts while the player has units there and
 * the enemy has none", so it stands still until the guard is dead. The check says that the time runs from the start.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14HoldTest, "RTS.WorldBuilder.Attack14.HeldRegionWithAGuardInIt",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14HoldTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	const auto MakeMap = [](const bool bHasOwn, const bool bHasGuard, const bool bHasTank)
	{
		FMap Map(EWorldBuilderMapType::Mission, {PlayerStart});
		const int32 Region = Map.AddRegion(Field);
		Map.AddObjective(EObjective::Hold).PointKey = Region;
		(void)Map.AddForce(EGroup::Own, 1, bHasOwn ? Field : Elsewhere);
		(void)Map.AddForce(EGroup::Guard, 1, bHasGuard ? Field : Elsewhere);
		(void)Map.AddTank(EWorldBuilderOwner::Enemy, bHasTank ? Field : Elsewhere);
		return Map;
	};
	const FMap Nobody = MakeMap(false, false, false);
	const FString Alone = ListMore(MakeMap(true, false, false), Nobody);
	TestFalse(TEXT("The check says nothing about units that hold the region from the start"), Alone.IsEmpty());
	const FString WithGuard = ListMore(MakeMap(true, true, false), Nobody);
	TestTrue(FString::Printf(TEXT("An enemy guard stands in the region too, so its time does not run. The check says: \"%s\""), *WithGuard),
	         WithGuard.IsEmpty());
	const FString WithTank = ListMore(MakeMap(true, false, true), Nobody);
	TestTrue(FString::Printf(TEXT("A placed enemy tank stands in the region too, so its time does not run. The check says: \"%s\""), *WithTank),
	         WithTank.IsEmpty());
	return true;
}

/**
 * A co-op map with one bonus objective. The docs: "A map whose objectives cannot win the match (none, or only bonus ones) is won when the
 * enemy base falls"; the match even adds the line "Destroy the enemy base". The check calls it an error: "The mission cannot be won".
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14BonusTest, "RTS.WorldBuilder.Attack14.CoopWithOnlyABonus",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14BonusTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	const TArray<FVector2D> Starts = {PlayerStart, SecondStart, ThirdStart};
	const FMap Without(EWorldBuilderMapType::Coop, Starts);
	FMap With(EWorldBuilderMapType::Coop, Starts);
	With.AddObjective(EObjective::Survive).bIsBonus = true;
	const FString Said = ListMore(With, Without);
	TestTrue(FString::Printf(TEXT("Destroying the enemy base wins the match, with and without a bonus objective. The check says: \"%s\""), *Said),
	         Said.IsEmpty());
	return true;
}

/**
 * "Protect the convoy until help comes": the only objective protects something, and a trigger wins the match after some time. That works in a
 * match. The check says that the mission cannot be won and asks for another objective.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14TriggerWinsTest, "RTS.WorldBuilder.Attack14.MissionThatATriggerWins",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14TriggerWinsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	FMap Map(EWorldBuilderMapType::Mission, {PlayerStart});
	Map.Document->Mission.Objectives.Reset();
	const int32 Convoy = Map.AddForce(EGroup::Own, 1, Field);
	Map.AddObjective(EObjective::Protect).Targets = {Convoy};
	TestEqual(TEXT("Errors while nothing wins the match"), Map.ListTexts(bOnlyErrors).Num(), 1);
	Map.Document->Mission.Triggers = {MakeTrigger(1, {MakeStatement(EKind::TimePassed)}, {MakeStatement(EKind::WinMatch)})};
	const FString Errors = JoinErrors(Map);
	TestTrue(FString::Printf(TEXT("A trigger wins the match after some minutes. Expected no error, the check says: \"%s\""), *Errors),
	         Errors.IsEmpty());
	return true;
}

/**
 * A trigger waits until units of the players enter a region in which one of their units stands from the start, so it happens at once. The
 * check says so for a force; for a tank of the Units tool it says nothing, although it does know them for the objective "Reach a region".
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14PlacedInRegionTest, "RTS.WorldBuilder.Attack14.PlacedUnitSetsOffATrigger",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14PlacedInRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	const auto MakeMap = [](const FVector2D& Force, const FVector2D& Placed)
	{
		FMap Map(EWorldBuilderMapType::Mission, {PlayerStart});
		AddListener(Map, Map.AddRegion(Field), ESide::Players);
		(void)Map.AddForce(EGroup::Own, 1, Force);
		(void)Map.AddTank(EWorldBuilderOwner::Player1, Placed);
		return Map;
	};
	const FMap Nobody = MakeMap(Elsewhere, Elsewhere);
	TestFalse(TEXT("The check says nothing about a force that is in the region from the start"),
	          ListMore(MakeMap(Field, Elsewhere), Nobody).IsEmpty());
	TestFalse(TEXT("The check says nothing about a placed tank of the player that is in the region from the start"),
	          ListMore(MakeMap(Elsewhere, Field), Nobody).IsEmpty());
	return true;
}

/** A trigger waits for one of the two players. Units of the other one that stand in the region do not set it off, but the check says they do. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14OtherPlayerTest, "RTS.WorldBuilder.Attack14.UnitsOfTheOtherPlayer",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14OtherPlayerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	const auto MakeMap = [](const ESide AskedSide, const bool bForSecondPlayer, const FVector2D& Place)
	{
		FMap Map(EWorldBuilderMapType::Coop, {PlayerStart, SecondStart, ThirdStart});
		AddListener(Map, Map.AddRegion(Field), AskedSide);
		(void)Map.AddForce(EGroup::Own, 1, Place, bForSecondPlayer);
		return Map;
	};
	for (const bool bAsksSecond : {false, true})
	{
		const ESide Asked = bAsksSecond ? ESide::SecondPlayer : ESide::FirstPlayer;
		for (const bool bIsOfSecond : {false, true})
		{
			const FString Said = ListMore(MakeMap(Asked, bIsOfSecond, Field), MakeMap(Asked, bIsOfSecond, Elsewhere));
			const bool bHappensAtOnce = bAsksSecond == bIsOfSecond;
			TestTrue(FString::Printf(TEXT("The trigger waits for player %d, units of player %d stand in the region, so it %s. ")
			                         TEXT("The check says: \"%s\""),
			                         bAsksSecond ? 2 : 1, bIsOfSecond ? 2 : 1, bHappensAtOnce ? TEXT("happens at once") : TEXT("waits"), *Said),
			         Said.IsEmpty() != bHappensAtOnce);
		}
	}
	return true;
}

/**
 * A map maker turns a skirmish map into a mission, or takes the base of the enemy away. Start 2 stays, but nobody arrives there. A
 * bunker that stands on it may be named, but must not stop the whole map from being played: only the starts that the match uses count.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14UnusedStartTest, "RTS.WorldBuilder.Attack14.BunkerOnAnUnusedStart",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14UnusedStartTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	const auto TestMap = [this](const TCHAR* const What, const EWorldBuilderMapType Type, const bool bHasBase, const FVector2D& Place,
	                            const bool bCanPlay)
	{
		const FVector2D Fourth(0.0, 6000.0);
		FMap Map(Type, {PlayerStart, SecondStart, ThirdStart, Fourth});
		Map.Document->Mission.EnemyAI.bHasBase = bHasBase;
		(void)Map.AddTank(EWorldBuilderOwner::Enemy, Place, Bunker);
		TestTrue(FString::Printf(TEXT("%s: expected that a match can%s begin. The errors: \"%s\""), What, bCanPlay ? TEXT("") : TEXT("not"),
		                         *JoinErrors(Map)), WorldBuilderValidation::GetCanPlay(Map.Check()) == bCanPlay);
	};
	constexpr bool bHasBase = true;
	constexpr bool bCanPlay = true;
	const FVector2D FourthStart(0.0, 6000.0);
	TestMap(TEXT("A bunker on the start of the player"), EWorldBuilderMapType::Mission, not bHasBase, PlayerStart, not bCanPlay);
	TestMap(TEXT("A bunker where the enemy base goes"), EWorldBuilderMapType::Mission, bHasBase, SecondStart, not bCanPlay);
	TestMap(TEXT("A bunker on start 2 of a mission without an enemy base"), EWorldBuilderMapType::Mission, not bHasBase, SecondStart, bCanPlay);
	TestMap(TEXT("A bunker on start 4 of a co-op map"), EWorldBuilderMapType::Coop, not bHasBase, FourthStart, bCanPlay);
	return true;
}

/**
 * "Destroy the commander's tank", and that tank is the last of 61 placed tanks. A match leaves the last one out, so the objective can never be
 * done and the mission never ends. Forces that an objective names come first; a placed unit must too, or the check has to name the objective.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14TargetLeftOutTest, "RTS.WorldBuilder.Attack14.TargetAboveTheLimitOfPlacedUnits",
	WorldBuilderAttack14CheckPrivate::Flags)

bool FWorldBuilderAttack14TargetLeftOutTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14CheckPrivate;
	for (const int32 Others : {WorldBuilderOwnedObjects::MaxUnits - 1, WorldBuilderOwnedObjects::MaxUnits})
	{
		FMap Map(EWorldBuilderMapType::Mission, {PlayerStart});
		Map.Document->Mission.Objectives.Reset();
		AddTanks(Map, EWorldBuilderOwner::Enemy, Others);
		const int32 Target = Map.AddTank(EWorldBuilderOwner::Enemy, Elsewhere);
		Map.AddObjective(EObjective::Destroy).Targets = {Target};
		TMap<EWorldBuilderOwner, int32> LeftOut;
		const TArray<int32> Coming = WorldBuilderOwnedObjects::ListForMatch(*Map.Document, *Map.Catalog, LeftOut);
		const bool bComes = Coming.ContainsByPredicate([&Map, Target](const int32 Index) { return Map.Document->Objects[Index].Key == Target; });
		// One is about the number of units; it does not say what that does to the objective.
		const bool bIsTold = Map.ListTexts(bOnlyErrors).Num() > 1;
		TestTrue(FString::Printf(TEXT("%d enemy tanks and after them the only target of the objective: expected that it comes, or that the check ")
		                         TEXT("names the objective. It stays away; the check: \"%s\""), Others, *JoinErrors(Map)), bComes || bIsTold);
	}
	return true;
}

#endif
