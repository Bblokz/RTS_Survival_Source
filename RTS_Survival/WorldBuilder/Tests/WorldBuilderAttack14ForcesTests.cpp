// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on forces and factions in the editor: whose they are called, the first route of a patrol, and changing who the enemy is.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Algo/Transform.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutDataAsset.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingLayout/TrainingLayoutSettings.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderRosters.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderHistory.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderMissionEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderTriggerChoices.h"
#include "RTS_Survival/WorldBuilder/Play/WorldBuilderUnitRules.h"

namespace WorldBuilderAttack14ForcesPrivate
{
	using EFaction = EWorldBuilderEnemyFaction;
	using EGroup = EWorldBuilderGroupType;
	using EUnits = EWorldBuilderUnitKind;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;

	/** A map that can be saved, with the part of the editor that changes its forces. */
	struct FBench
	{
		explicit FBench(const EWorldBuilderMapType Type, const UWorldBuilderCatalog& Catalog)
		{
			constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
			constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
			Document = FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), ComponentsPerSide);
			Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Ground")});
			Document->Header.Type = Type;
			Editor.Begin(*Document, Catalog, [this](FWorldBuilderEdit&& Edit) { History.Add(MoveTemp(Edit)); });
		}

		TSharedPtr<FWorldBuilderDocument> Document;
		FWorldBuilderHistory History;
		FWorldBuilderMissionEditor Editor;
	};

	FString DescribeForce(const FWorldBuilderGroup& Group)
	{
		return FString::JoinBy(Group.Units, TEXT(", "), [](const FWorldBuilderUnits& Kind)
		{
			return FString::Printf(TEXT("%d x %s"), Kind.Count, *Kind.UnitId.ToString());
		});
	}

	/** Fills a force like the panel does: units of its side, at most 8 kinds and 20 units. */
	FWorldBuilderGroup MakeRandomForce(FRandomStream& Random, const UWorldBuilderCatalog& Catalog, const EFaction Faction)
	{
		constexpr int32 MostClicks = 24;
		FWorldBuilderGroup Group;
		Group.Type = static_cast<EGroup>(Random.RandRange(0, static_cast<int32>(EGroup::Count) - 1));
		TArray<FName> Offered;
		for (const FWorldBuilderUnitEntry& Unit : Catalog.Units)
		{
			if (WorldBuilderRosters::GetFits(Unit, not Group.GetIsOwn(), Faction))
			{
				Offered.Add(Unit.Id);
			}
		}
		const int32 Clicks = Offered.IsEmpty() ? 0 : Random.RandRange(1, MostClicks);
		for (int32 Click = 0; Click < Clicks && Group.GetUnitCount() < WorldBuilderMissionLimits::MaxUnitsPerGroup; ++Click)
		{
			const FName Id = Offered[Random.RandRange(0, Offered.Num() - 1)];
			FWorldBuilderUnits* const Same = Group.Units.FindByPredicate([Id](const FWorldBuilderUnits& Kind) { return Kind.UnitId == Id; });
			if (Same)
			{
				++Same->Count;
			}
			else if (Group.Units.Num() < WorldBuilderMissionLimits::MaxUnitKinds)
			{
				Group.Units.Add({Id, 1});
			}
		}
		return Group;
	}

	/** @return What is wrong with a force after another enemy was chosen; empty when it is right. */
	FString FindFault(const FWorldBuilderGroup& Before, const FWorldBuilderGroup& Now, const UWorldBuilderCatalog& Catalog, const EFaction Faction)
	{
		if (Before.GetIsOwn())
		{
			return Before == Now ? FString() : TEXT("units of the player changed");
		}
		if (Before.GetUnitCount() != Now.GetUnitCount())
		{
			return TEXT("another number of units");
		}
		TSet<FName> Seen;
		for (const FWorldBuilderUnits& Kind : Now.Units)
		{
			const FWorldBuilderUnitEntry* const Unit = Catalog.FindUnit(Kind.UnitId);
			constexpr bool bIsEnemy = true;
			if (not Unit || not WorldBuilderRosters::GetFits(*Unit, bIsEnemy, Faction) || Seen.Contains(Kind.UnitId))
			{
				return FString::Printf(TEXT("%s is unknown, of another faction or there twice"), *Kind.UnitId.ToString());
			}
			Seen.Add(Kind.UnitId);
		}
		return FString();
	}

	/** @return The tab of the palette for a kind of the player settings; the three sizes of tanks share one. */
	TOptional<EWorldBuilderCategory> GetTab(const TOptional<EUnits>& Kind)
	{
		if (not Kind.IsSet())
		{
			return {};
		}
		switch (Kind.GetValue())
		{
		case EUnits::Infantry: return EWorldBuilderCategory::Infantry;
		case EUnits::TeamWeapons: return EWorldBuilderCategory::TeamWeapons;
		case EUnits::ArmoredCars: return EWorldBuilderCategory::Vehicles;
		case EUnits::Aircraft: return EWorldBuilderCategory::Aircraft;
		default: return EWorldBuilderCategory::Tanks;
		}
	}

	bool GetIsHarvester(const FTrainingOption& Unit)
	{
		return Unit.UnitType == EAllUnitType::UNType_Tank
			&& StaticEnum<ETankSubtype>()->GetNameStringByValue(Unit.SubtypeValue).Contains(TEXT("Harvester"));
	}
}

/**
 * A co-op map with reinforcements for the second player becomes a mission. The match gives them to the only player there is, and the panel
 * calls them player units. The list of the trigger screen says that they belong to the "Enemy base".
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14OwnerNameTest, "RTS.WorldBuilder.Attack14.SecondPlayerOfAMission",
	WorldBuilderAttack14ForcesPrivate::Flags)

bool FWorldBuilderAttack14OwnerNameTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14ForcesPrivate;
	const UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderDocument Document;
	Document.Header.Type = EWorldBuilderMapType::Coop;
	FWorldBuilderGroup Relief;
	Relief.Type = EGroup::Own;
	Relief.bForSecondPlayer = true;
	(void)Document.AddGroup(Relief);
	const auto GetOwnerName = [&Document, Catalog]
	{
		const TArray<FWorldBuilderTriggerChoice> Choices = WorldBuilderTriggerChoices::List(Document, *Catalog, EWorldBuilderField::Force);
		return Choices.Num() == 1 ? Choices[0].Owner.ToString() : FString::Printf(TEXT("%d choices"), Choices.Num());
	};
	const auto GetRightName = [&Document](const EWorldBuilderOwner Owner)
	{
		return WorldBuilderOwners::GetName(Owner, Document.Header.Type).ToString();
	};
	TestEqual(TEXT("Whose units a co-op map says they are"), GetOwnerName(), GetRightName(EWorldBuilderOwner::Player2));
	Document.Header.Type = EWorldBuilderMapType::Mission;
	TestEqual(TEXT("Whose units a mission says they are"), GetOwnerName(), GetRightName(EWorldBuilderOwner::Player1));
	return true;
}

/**
 * A skirmish map with Soviet bunkers of player 3 becomes a co-op map against Germans. "The opponent gets it", so the German enemy has Soviet
 * bunkers. The advice about Soviet things of a German enemy exists for exactly such a change of the map, but it does not count these.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14StrangersTest, "RTS.WorldBuilder.Attack14.SovietThingsOfAThirdPlayer",
	WorldBuilderAttack14ForcesPrivate::Flags)

bool FWorldBuilderAttack14StrangersTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14ForcesPrivate;
	const FName BunkerId(TEXT("attack14_bunker"));
	UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	FWorldBuilderCatalogEntry& Entry = Catalog->Entries.AddDefaulted_GetRef();
	Entry.Id = BunkerId;
	Entry.Category = EWorldBuilderCategory::WeaponPits;
	Entry.Army = EWorldBuilderArmy::Soviet;
	for (const EWorldBuilderMapType Type : {EWorldBuilderMapType::Mission, EWorldBuilderMapType::Coop})
	{
		for (const EWorldBuilderOwner Owner : {EWorldBuilderOwner::Player1, EWorldBuilderOwner::Player3, EWorldBuilderOwner::Enemy})
		{
			FWorldBuilderDocument Document;
			Document.Header.Type = Type;
			Document.Mission.EnemyAI.Faction = EFaction::StrikeDivision;
			FWorldBuilderObject Bunker;
			Bunker.CatalogId = BunkerId;
			Bunker.Owner = Owner;
			(void)Document.AddObject(Bunker);
			const bool bIsOfEnemy = WorldBuilderOwnedObjects::GetOwner(Document, *Catalog, Document.Objects[0]) == EWorldBuilderOwner::Enemy;
			FVector2D First = FVector2D::ZeroVector;
			TestEqual(FString::Printf(TEXT("Soviet things of the German enemy, on map type %d with a bunker of owner %d"), static_cast<int32>(Type),
			                          static_cast<int32>(Owner)), WorldBuilderRosters::CountStrangers(Document, *Catalog, First), bIsOfEnemy ? 1 : 0);
		}
	}
	return true;
}

/**
 * "Walks between the stops of its route." The player clicks a patrol on the start, or in the middle of a map without starts; with "Snap to
 * grid" that is the same place to the centimetre. Its two stops are then on top of each other: it never walks, and the check is content.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14PatrolTest, "RTS.WorldBuilder.Attack14.PatrolPlacedOnTheStart",
	WorldBuilderAttack14ForcesPrivate::Flags)

bool FWorldBuilderAttack14PatrolTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14ForcesPrivate;
	constexpr double GridCm = 500.0;
	constexpr double ShortestCm = 1000.0;
	UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
	Catalog->Units.AddDefaulted_GetRef().Id = TEXT("attack14_enemy");
	const FVector2D Start(-10000.0, 5000.0);
	// A little beside the place, as a real click.
	const FVector2D Click(120.0, -90.0);
	struct FCase
	{
		TArray<FVector2D> Starts;
		FVector2D Place;
	};
	const TArray<FCase> Cases = {FCase{{Start}, FVector2D(8000.0, 8000.0)}, FCase{{Start}, Start}, FCase{{}, FVector2D::ZeroVector}};
	for (const FCase& Case : Cases)
	{
		FBench Bench(EWorldBuilderMapType::Mission, *Catalog);
		for (const FVector2D& Each : Case.Starts)
		{
			Bench.Document->Header.Starts.AddDefaulted_GetRef().Position = Each;
		}
		Bench.Editor.SetGridSize(GridCm);
		Bench.Editor.StartPlacing(EGroup::Patrol);
		Bench.Editor.PressEnemy(Case.Place + Click);
		Bench.Editor.ReleaseEnemy();
		const FWorldBuilderGroup* const Patrol = Bench.Editor.GetSelectedGroup();
		if (not TestTrue(TEXT("A new patrol has two stops"), Patrol && Patrol->Route.Num() == 2))
		{
			continue;
		}
		const double Way = FVector2D::Distance(Patrol->Route[0].Position, Patrol->Route[1].Position);
		TestTrue(FString::Printf(TEXT("%d starts, patrol placed at (%.0f, %.0f): expected stops at least %.0f m apart, they are %.0f m apart"),
		                         Case.Starts.Num(), Case.Place.X, Case.Place.Y, ShortestCm / 100.0, Way / 100.0), Way >= ShortestCm);
	}
	return true;
}

/**
 * The player tries every enemy one after the other on a map with random forces. No force may get another number of units, a unit that does not
 * fit or the same unit twice; the forces of the players stay; the file opens again; and undo brings back the first army.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14FactionsTest, "RTS.WorldBuilder.Attack14.EveryEnemyOneAfterTheOther",
	WorldBuilderAttack14ForcesPrivate::Flags)

bool FWorldBuilderAttack14FactionsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14ForcesPrivate;
	constexpr int32 Seed = 1425;
	constexpr int32 Changes = 12;
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("Catalog"), Catalog))
	{
		return false;
	}
	FRandomStream Random(Seed);
	FBench Bench(EWorldBuilderMapType::Mission, *Catalog);
	FWorldBuilderDocument& Document = *Bench.Document;
	for (int32 Index = 0; Index < WorldBuilderMissionLimits::MaxGroups; ++Index)
	{
		(void)Document.AddGroup(MakeRandomForce(Random, *Catalog, Document.Mission.EnemyAI.Faction));
	}
	const FWorldBuilderMission First = Document.Mission;
	for (int32 Change = 0; Change < Changes; ++Change)
	{
		const TArray<FWorldBuilderGroup> Before = Document.Mission.Groups;
		const EFaction Faction = static_cast<EFaction>(Random.RandRange(0, static_cast<int32>(EFaction::Count) - 1));
		(void)Bench.Editor.SetEnemyFaction(Faction);
		for (int32 Index = 0; Index < Before.Num(); ++Index)
		{
			const FString Fault = FindFault(Before[Index], Document.Mission.Groups[Index], *Catalog, Faction);
			TestTrue(FString::Printf(TEXT("Seed %d, change %d to faction %d, force %d: %s. Before: %s. Now: %s"), Seed, Change,
			                         static_cast<int32>(Faction), Index, *Fault, *DescribeForce(Before[Index]),
			                         *DescribeForce(Document.Mission.Groups[Index])), Fault.IsEmpty());
		}
	}
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document.ToBytes(), Error);
	TestTrue(FString::Printf(TEXT("The saved map comes back with the same forces: %s"), *Error.ToString()),
	         Loaded.IsValid() && Loaded->Mission.Groups == Document.Mission.Groups);
	while (Bench.History.Undo(Document, Document.Terrain))
	{
	}
	TestTrue(TEXT("Undo brings back the first enemy and all of its forces"), Document.Mission == First);
	return true;
}

/**
 * A mission maker forbids kinds of units: "Harvesters, trucks and buildings are never blocked", everything else belongs to one of the seven
 * kinds. The training menu of both German factions and the tabs of the palette have to agree with the lists of the player settings.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack14KindsTest, "RTS.WorldBuilder.Attack14.EveryUnitHasTheRightKind",
	WorldBuilderAttack14ForcesPrivate::Flags)

bool FWorldBuilderAttack14KindsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack14ForcesPrivate;
	const UTrainingLayoutDataAsset* const Layout = UTrainingLayoutSettings::Get()->LoadTrainingLayout();
	const UWorldBuilderCatalog* const Catalog = UWorldBuilderCatalog::Get();
	if (not TestNotNull(TEXT("Training menu"), Layout) || not TestNotNull(TEXT("Catalog"), Catalog))
	{
		return false;
	}
	TSet<FTrainingOption> Trained;
	for (const TPair<ERTSFaction, FTrainingLayoutFaction>& Faction : Layout->FactionLayouts)
	{
		TArray<FTrainingLayoutBuilding> Buildings;
		Faction.Value.Buildings.GenerateValueArray(Buildings);
		TArray<FTrainingLayoutSubSection> Parts;
		for (const FTrainingLayoutBuilding& Building : Buildings)
		{
			Parts.Append(Building.SubSections);
		}
		TArray<FTrainingLayoutSlot> Slots;
		for (const FTrainingLayoutSubSection& Part : Parts)
		{
			Slots.Append(Part.Slots);
		}
		Algo::Transform(Slots, Trained, [](const FTrainingLayoutSlot& Slot) { return Slot.ToTrainingOption(); });
	}
	for (const FTrainingOption& Unit : Trained)
	{
		const bool bFights = (Unit.UnitType == EAllUnitType::UNType_Tank || Unit.UnitType == EAllUnitType::UNType_Squad
			|| Unit.UnitType == EAllUnitType::UNType_Aircraft) && Unit.SubtypeValue != 0;
		TestEqual(FString::Printf(TEXT("Can be forbidden: unit %d of type %d in the training menu"), static_cast<int32>(Unit.SubtypeValue),
		                          static_cast<int32>(Unit.UnitType)), WorldBuilderUnitRules::GetKind(Unit).IsSet(),
		          bFights && not GetIsHarvester(Unit));
	}
	for (const FWorldBuilderUnitEntry& Unit : Catalog->Units)
	{
		const FWorldBuilderCatalogEntry* const Placed = Catalog->FindEntry(FName(*(TEXT("unit_") + Unit.Id.ToString())));
		if (Placed && not GetIsHarvester(Unit.Unit.ToTrainingOption()))
		{
			const TOptional<EWorldBuilderCategory> Tab = GetTab(WorldBuilderUnitRules::GetKind(Unit.Unit.ToTrainingOption()));
			TestTrue(FString::Printf(TEXT("%s stands in tab %d of the palette, the player settings count it with tab %d"), *Unit.Id.ToString(),
			                         static_cast<int32>(Placed->Category), Tab.IsSet() ? static_cast<int32>(Tab.GetValue()) : INDEX_NONE),
			         Tab == Placed->Category);
		}
	}
	return true;
}

#endif
