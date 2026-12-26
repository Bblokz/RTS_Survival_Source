// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderOwnedObjectCheck.h"
#include "UObject/Package.h"

namespace WorldBuilderOwnedObjectTestsPrivate
{
	const FName BarracksId(TEXT("test_barracks"));
	const FName TankId(TEXT("test_tank"));
	const FName PlaneId(TEXT("test_plane"));
	const FName TrenchId(TEXT("test_trench"));
	const FName TreeId(TEXT("test_tree"));

	TSharedRef<FWorldBuilderDocument> MakeMap(const EWorldBuilderMapType Type)
	{
		constexpr int32 ComponentsPerSide = WorldBuilderLimits::SmallMapComponents;
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Owner test"), TEXT("Test"), ComponentsPerSide);
		constexpr int32 Quads = ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Document->Terrain.Initialise(FIntPoint(Quads, Quads), {TEXT("Grass")});
		Document->Header.Type = Type;
		return Document;
	}

	UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		const auto AddEntry = [Catalog](const FName Id, const EWorldBuilderCategory Category)
		{
			FWorldBuilderCatalogEntry& Entry = Catalog->Entries.AddDefaulted_GetRef();
			Entry.Id = Id;
			Entry.Category = Category;
		};
		AddEntry(BarracksId, EWorldBuilderCategory::EnemyBuildings);
		AddEntry(TankId, EWorldBuilderCategory::Tanks);
		AddEntry(PlaneId, EWorldBuilderCategory::Aircraft);
		AddEntry(TreeId, EWorldBuilderCategory::Trees);
		AddEntry(TrenchId, EWorldBuilderCategory::Trenches);
		Catalog->Entries.Last().TrenchPiece = EFieldTrenchPiece::Cross;
		return *Catalog;
	}

	int32 AddObject(FWorldBuilderDocument& Document, const FName Id, const EWorldBuilderOwner Owner,
	                const FVector2D& Position = FVector2D::ZeroVector)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = Id;
		Object.Owner = Owner;
		Object.Position = Position;
		return Document.AddObject(Object);
	}

	FSkirmishResolvedPlayer MakePlayer(const int32 Player, const int32 Start)
	{
		FSkirmishResolvedPlayer Resolved;
		Resolved.Player = Player;
		Resolved.StartPosition = Start;
		return Resolved;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnerFileTest, "RTS.WorldBuilder.OwnerFile",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnerFileTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnedObjectTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EWorldBuilderMapType::Skirmish);
	AddObject(*Document, TankId, EWorldBuilderOwner::Player3);
	AddObject(*Document, TreeId, EWorldBuilderOwner::None);
	AddObject(*Document, PlaneId, EWorldBuilderOwner::Enemy);
	Document->Objects.Last().bIsAirborne = true;
	FText Error;
	const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	if (not TestTrue(TEXT("The file loads: ") + Error.ToString(), Loaded.IsValid() && Loaded->Objects.Num() == 3))
	{
		return false;
	}
	for (int32 Index = 0; Index < Loaded->Objects.Num(); ++Index)
	{
		TestTrue(TEXT("The owner comes back"), Loaded->Objects[Index].Owner == Document->Objects[Index].Owner);
		TestEqual(TEXT("Air or ground comes back"), Loaded->Objects[Index].bIsAirborne, Document->Objects[Index].bIsAirborne);
	}

	Document->Objects[0].Owner = static_cast<EWorldBuilderOwner>(200);
	const TSharedPtr<FWorldBuilderDocument> Odd = FWorldBuilderDocument::FromBytes(Document->ToBytes(), Error);
	TestTrue(TEXT("An owner that does not exist never comes out of a file"),
	         not Odd.IsValid() || Odd->Objects[0].Owner < EWorldBuilderOwner::Count);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnerRulesTest, "RTS.WorldBuilder.OwnerRules",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnerRulesTest::RunTest(const FString&)
{
	using EOwner = EWorldBuilderOwner;
	using EType = EWorldBuilderMapType;
	for (const EType Type : {EType::Skirmish, EType::Mission, EType::Coop})
	{
		for (uint8 Value = 1; Value < static_cast<uint8>(EOwner::Count); ++Value)
		{
			const EOwner Fitted = WorldBuilderOwners::Fit(static_cast<EOwner>(Value), Type);
			TestTrue(TEXT("Every owner fits every kind of map"), WorldBuilderOwners::Get(Type).Contains(Fitted));
			TestTrue(TEXT("Fitting twice changes nothing"), WorldBuilderOwners::Fit(Fitted, Type) == Fitted);
		}
		TestTrue(TEXT("Nobody stays nobody"), WorldBuilderOwners::Fit(EOwner::None, Type) == EOwner::None);
		TestTrue(TEXT("The first player is on every map"), WorldBuilderOwners::Fit(EOwner::Player1, Type) == EOwner::Player1);
	}
	TestTrue(TEXT("The enemy becomes the opponent of a skirmish"),
	         WorldBuilderOwners::Fit(EOwner::Enemy, EType::Skirmish) == EOwner::Player2);
	TestTrue(TEXT("An opponent becomes the enemy of a mission"),
	         WorldBuilderOwners::Fit(EOwner::Player2, EType::Mission) == EOwner::Enemy);
	TestEqual(TEXT("The third player begins at the third start"), WorldBuilderOwners::GetStart(EOwner::Player3), 2);
	TestEqual(TEXT("The enemy has no start of its own"), WorldBuilderOwners::GetStart(EOwner::Enemy), static_cast<int32>(INDEX_NONE));
	TestFalse(TEXT("The enemy is no player"), WorldBuilderOwners::GetIsPlayer(EOwner::Enemy));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnerPlayerTest, "RTS.WorldBuilder.OwnerPlayer",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnerPlayerTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnedObjectTestsPrivate;
	using EOwner = EWorldBuilderOwner;
	const auto GetPlayer = [](const EOwner Owner, const EWorldBuilderMapType Type, const TArray<FSkirmishResolvedPlayer>& Players = {})
	{
		return WorldBuilderOwnedObjects::GetPlayer(Owner, Type, Players);
	};
	constexpr int32 Nobody = INDEX_NONE;
	TestEqual(TEXT("Mission: the player"), GetPlayer(EOwner::Player1, EWorldBuilderMapType::Mission), 1);
	TestEqual(TEXT("Mission: the enemy"), GetPlayer(EOwner::Enemy, EWorldBuilderMapType::Mission), 2);
	TestEqual(TEXT("Co-op: the host"), GetPlayer(EOwner::Player1, EWorldBuilderMapType::Coop), 1);
	TestEqual(TEXT("Co-op: the guest"), GetPlayer(EOwner::Player2, EWorldBuilderMapType::Coop), 2);
	TestEqual(TEXT("Co-op: the enemy"), GetPlayer(EOwner::Enemy, EWorldBuilderMapType::Coop), 3);
	TestEqual(TEXT("Nobody gets what nobody owns"), GetPlayer(EOwner::None, EWorldBuilderMapType::Coop), Nobody);
	// The human chose the second start and an AI the fourth.
	const TArray<FSkirmishResolvedPlayer> Players = {MakePlayer(1, 1), MakePlayer(2, 3)};
	TestEqual(TEXT("Skirmish: who starts there gets it"), GetPlayer(EOwner::Player2, EWorldBuilderMapType::Skirmish, Players), 1);
	TestEqual(TEXT("Skirmish: the AI too"), GetPlayer(EOwner::Player4, EWorldBuilderMapType::Skirmish, Players), 2);
	TestEqual(TEXT("Skirmish: an empty start brings nothing"),
	          GetPlayer(EOwner::Player1, EWorldBuilderMapType::Skirmish, Players), Nobody);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnerTargetTest, "RTS.WorldBuilder.OwnerTargets",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnerTargetTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnedObjectTestsPrivate;
	using EKind = EWorldBuilderObjectiveKind;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EWorldBuilderMapType::Mission);
	const auto GetFits = [&](const int32 Key, const EKind Kind)
	{
		return WorldBuilderOwnedObjects::GetFitsObjective(*Document, Catalog, Key, Kind);
	};
	const int32 EnemyTank = AddObject(*Document, TankId, EWorldBuilderOwner::Enemy);
	const int32 OwnBarracks = AddObject(*Document, BarracksId, EWorldBuilderOwner::Player1);
	const int32 Trench = AddObject(*Document, TrenchId, EWorldBuilderOwner::Enemy);
	const int32 Tree = AddObject(*Document, TreeId, EWorldBuilderOwner::None);
	const int32 StrangerTank = AddObject(*Document, TankId, EWorldBuilderOwner::Player3);
	TestTrue(TEXT("Units of the enemy can be destroyed"), GetFits(EnemyTank, EKind::Destroy));
	TestFalse(TEXT("They cannot be protected"), GetFits(EnemyTank, EKind::Protect));
	TestTrue(TEXT("A building of the player can be protected"), GetFits(OwnBarracks, EKind::Protect));
	TestFalse(TEXT("It cannot be asked to be destroyed"), GetFits(OwnBarracks, EKind::Destroy));
	TestFalse(TEXT("A trench cannot be destroyed"), GetFits(Trench, EKind::Destroy));
	TestFalse(TEXT("Nor a tree"), GetFits(Tree, EKind::Destroy));
	TestTrue(TEXT("Who is not on a mission map counts as the enemy"), GetFits(StrangerTank, EKind::Destroy));
	TestTrue(TEXT("A trigger can wait for either side"), WorldBuilderOwnedObjects::GetCanBeTarget(*Document, Catalog, EnemyTank)
	         && WorldBuilderOwnedObjects::GetCanBeTarget(*Document, Catalog, OwnBarracks));
	constexpr int32 MissingKey = 9999;
	TestFalse(TEXT("Something that is not there fits nothing"), GetFits(MissingKey, EKind::Destroy));

	FWorldBuilderObjective Objective;
	Objective.Kind = EKind::Protect;
	Objective.Targets = {OwnBarracks};
	TestNull(TEXT("The right side is no problem"), WorldBuilderOwnedObjectCheck::FindWrongTarget(*Document, Catalog, Objective));
	Document->Objects[1].Owner = EWorldBuilderOwner::Enemy;
	TestNotNull(TEXT("Another owner afterwards is"), WorldBuilderOwnedObjectCheck::FindWrongTarget(*Document, Catalog, Objective));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderOwnerLimitTest, "RTS.WorldBuilder.OwnerLimits",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderOwnerLimitTest::RunTest(const FString&)
{
	using namespace WorldBuilderOwnedObjectTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap(EWorldBuilderMapType::Mission);
	constexpr int32 TooMany = 5;
	for (int32 Index = 0; Index < WorldBuilderOwnedObjects::MaxUnits + TooMany; ++Index)
	{
		AddObject(*Document, TankId, EWorldBuilderOwner::Enemy);
	}
	AddObject(*Document, TankId, EWorldBuilderOwner::Player1);
	AddObject(*Document, TreeId, EWorldBuilderOwner::None);
	AddObject(*Document, BarracksId, EWorldBuilderOwner::Enemy);
	TMap<EWorldBuilderOwner, int32> LeftOut;
	const TArray<int32> Coming = WorldBuilderOwnedObjects::ListForMatch(*Document, Catalog, LeftOut);
	TestEqual(TEXT("The enemy up to its limit, the player's tank and the building"), Coming.Num(), WorldBuilderOwnedObjects::MaxUnits + 2);
	TestTrue(TEXT("Buildings come first"), Coming.Num() > 0 && Document->Objects[Coming[0]].CatalogId == BarracksId);
	TestEqual(TEXT("The rest is counted"), LeftOut.FindRef(EWorldBuilderOwner::Enemy), TooMany);
	TestFalse(TEXT("The player is not over the limit"), LeftOut.Contains(EWorldBuilderOwner::Player1));

	constexpr EWorldBuilderOwner Players[] = {EWorldBuilderOwner::Player1};
	FWorldBuilderPoint Region;
	Region.Shape = EWorldBuilderRegionShape::Circle;
	Region.HalfSize = FVector2D(1000.0, 1000.0);
	TestTrue(TEXT("The player's tank stands in the region"),
	         WorldBuilderOwnedObjectCheck::GetHasUnitIn(*Document, Catalog, Region, Players));
	Region.Position = FVector2D(5000.0, 0.0);
	TestFalse(TEXT("Not in one further away"), WorldBuilderOwnedObjectCheck::GetHasUnitIn(*Document, Catalog, Region, Players));
	return true;
}

#endif
