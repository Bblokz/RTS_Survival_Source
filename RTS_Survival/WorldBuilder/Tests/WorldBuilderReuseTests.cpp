// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/Paths.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderAlike.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderBrushSet.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderOwnedObjectCheck.h"
#include "UObject/Package.h"

namespace WorldBuilderReuseTestsPrivate
{
	const FName TankId(TEXT("test_tank"));
	const FName PlaneId(TEXT("test_plane"));
	const FName TreeId(TEXT("test_tree"));
	const FName BushId(TEXT("test_bush"));
	const FName SnowTreeId(TEXT("test_snow_tree"));
	const FName DecalId(TEXT("test_decal"));
	const FName LandscapeId(TEXT("Test"));

	UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog* const Catalog = NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		const auto AddEntry = [Catalog](const FName Id, const EWorldBuilderCategory Category, const bool bCanScatter)
		{
			FWorldBuilderCatalogEntry& Entry = Catalog->Entries.AddDefaulted_GetRef();
			Entry.Id = Id;
			Entry.Category = Category;
			Entry.bCanScatter = bCanScatter;
			Entry.bCanScale = bCanScatter;
		};
		AddEntry(TankId, EWorldBuilderCategory::Tanks, false);
		AddEntry(PlaneId, EWorldBuilderCategory::Aircraft, false);
		AddEntry(TreeId, EWorldBuilderCategory::Trees, true);
		AddEntry(BushId, EWorldBuilderCategory::Plants, true);
		AddEntry(DecalId, EWorldBuilderCategory::DecalsCraters, true);
		AddEntry(SnowTreeId, EWorldBuilderCategory::Trees, true);
		Catalog->Entries.Last().Landscapes = {TEXT("Snow")};
		return *Catalog;
	}

	int32 AddObject(FWorldBuilderDocument& Document, const FName Id, const EWorldBuilderOwner Owner = EWorldBuilderOwner::None)
	{
		FWorldBuilderObject Object;
		Object.CatalogId = Id;
		Object.Owner = Owner;
		return Document.AddObject(Object);
	}

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		const TSharedRef<FWorldBuilderDocument> Document =
			FWorldBuilderDocument::MakeNew(TEXT("Reuse test"), LandscapeId, WorldBuilderLimits::SmallMapComponents);
		Document->Header.Type = EWorldBuilderMapType::Mission;
		return Document;
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderSelectAlikeTest, "RTS.WorldBuilder.SelectAlike",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderSelectAlikeTest::RunTest(const FString&)
{
	using namespace WorldBuilderReuseTestsPrivate;
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	const int32 Tree = AddObject(*Document, TreeId);
	const int32 OtherTree = AddObject(*Document, TreeId);
	AddObject(*Document, BushId);
	const int32 OwnTank = AddObject(*Document, TankId, EWorldBuilderOwner::Player1);
	const int32 EnemyTank = AddObject(*Document, TankId, EWorldBuilderOwner::Enemy);
	const auto Find = [&Document](const int32 Key)
	{
		const TSet<FWorldBuilderAlikeKind> Kinds = {WorldBuilderAlike::GetKind(*Document, *Document->FindObject(Key))};
		return WorldBuilderAlike::Find(*Document, Kinds, [](const FWorldBuilderObject&) { return true; });
	};
	TestTrue(TEXT("Every tree and nothing else"), Find(Tree) == TArray<int32>{Tree, OtherTree});
	TestTrue(TEXT("Only the tanks of the same owner"), Find(OwnTank) == TArray<int32>{OwnTank});
	TestTrue(TEXT("Also for the enemy"), Find(EnemyTank) == TArray<int32>{EnemyTank});
	const TArray<int32> Shown = WorldBuilderAlike::Find(
		*Document, {WorldBuilderAlike::GetKind(*Document, *Document->FindObject(Tree))},
		[Tree](const FWorldBuilderObject& Object) { return Object.Key != Tree; });
	TestTrue(TEXT("Hidden ones are left out"), Shown == TArray<int32>{OtherTree});
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderReplaceTest, "RTS.WorldBuilder.Replace",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderReplaceTest::RunTest(const FString&)
{
	using namespace WorldBuilderReuseTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const FVector2D BushMiddle(200.0, 0.0);
	WorldBuilderAlike::FNewUnit Unit;
	Unit.Owner = EWorldBuilderOwner::Enemy;
	Unit.bIsAirborne = true;
	const auto Replace = [&](const FWorldBuilderObject& Before, const FName Id)
	{
		return WorldBuilderAlike::MakeReplacement(Before, *Catalog.FindEntry(Before.CatalogId), *Catalog.FindEntry(Id), Unit,
		                                          [&BushMiddle](const FName Asked)
		                                          {
			                                          return Asked == BushId ? BushMiddle : FVector2D::ZeroVector;
		                                          });
	};
	FWorldBuilderObject Tree;
	Tree.Key = 7;
	Tree.CatalogId = TreeId;
	Tree.Position = FVector2D(1000.0, 2000.0);
	Tree.Yaw = 90.f;
	Tree.Scale = 1.5f;
	Tree.LiftCm = -30.f;
	Tree.Pitch = 10.f;
	Tree.Stretch = FVector(1.0, 1.2, 1.0);

	const FWorldBuilderObject Bush = Replace(Tree, BushId);
	TestEqual(TEXT("The key stays"), Bush.Key, Tree.Key);
	TestTrue(TEXT("Turn, size, height and stretch stay"), Bush.Yaw == Tree.Yaw && Bush.Scale == Tree.Scale
	         && Bush.LiftCm == Tree.LiftCm && Bush.Pitch == Tree.Pitch && Bush.Stretch == Tree.Stretch);
	constexpr double Tolerance = 0.1;
	const FVector Offset = FRotator(Tree.Pitch, Tree.Yaw, 0.f).RotateVector(FVector(BushMiddle, 0.0) * Tree.Scale);
	const FVector2D Middle = Bush.Position + FVector2D(Offset);
	TestTrue(TEXT("The middle stays in its place"), Middle.Equals(Tree.Position, Tolerance));

	const FWorldBuilderObject Tank = Replace(Tree, TankId);
	TestTrue(TEXT("A unit gets the owner of new units"), Tank.Owner == EWorldBuilderOwner::Enemy);
	TestTrue(TEXT("It stands upright on the ground in its own size"), Tank.LiftCm == 0.f && Tank.Pitch == 0.f
	         && Tank.Scale == 1.f && Tank.Stretch == FVector::OneVector);
	TestFalse(TEXT("Tanks do not fly"), Tank.bIsAirborne);
	FWorldBuilderObject Own = Tank;
	Own.Owner = EWorldBuilderOwner::Player1;
	const FWorldBuilderObject Plane = Replace(Own, PlaneId);
	TestTrue(TEXT("Another unit keeps the owner"), Plane.Owner == EWorldBuilderOwner::Player1 && Plane.bIsAirborne);
	TestTrue(TEXT("Nobody owns a tree"), Replace(Plane, TreeId).Owner == EWorldBuilderOwner::None
	         && not Replace(Plane, TreeId).bIsAirborne);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderReplaceTargetTest, "RTS.WorldBuilder.ReplaceTarget",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderReplaceTargetTest::RunTest(const FString&)
{
	using namespace WorldBuilderReuseTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TSharedRef<FWorldBuilderDocument> Document = MakeMap();
	const int32 Target = AddObject(*Document, TankId, EWorldBuilderOwner::Enemy);
	const int32 Other = AddObject(*Document, TankId, EWorldBuilderOwner::Enemy);
	FWorldBuilderObjective& Objective = Document->Mission.Objectives.AddDefaulted_GetRef();
	Objective.Kind = EWorldBuilderObjectiveKind::Destroy;
	Objective.Targets = {Target};
	const TSet<int32> Named = WorldBuilderAlike::ListNamedKeys(Document->Mission);
	TestTrue(TEXT("The target is named and the other one is not"), Named.Contains(Target) && not Named.Contains(Other));
	TestNull(TEXT("A tank of the enemy is a fine target"),
	         WorldBuilderOwnedObjectCheck::FindWrongTarget(*Document, Catalog, Objective));
	FWorldBuilderObject* const Object = Document->FindObject(Target);
	*Object = WorldBuilderAlike::MakeReplacement(*Object, *Catalog.FindEntry(TankId), *Catalog.FindEntry(TreeId), {},
	                                             [](FName) { return FVector2D::ZeroVector; });
	TestNotNull(TEXT("The map check finds the tree that it became"),
	            WorldBuilderOwnedObjectCheck::FindWrongTarget(*Document, Catalog, Objective));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderBrushSetTest, "RTS.WorldBuilder.BrushSet",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderBrushSetTest::RunTest(const FString&)
{
	using namespace WorldBuilderReuseTestsPrivate;
	const UWorldBuilderCatalog& Catalog = MakeCatalog();
	const TArray<FName> Usable = WorldBuilderBrushSets::GetUsable(
		{TEXT("gone"), TankId, TreeId, SnowTreeId, DecalId, BushId, TreeId}, Catalog, LandscapeId);
	TestTrue(TEXT("Only what a brush can scatter here, from one panel"), Usable == TArray<FName>{TreeId, BushId});

	TArray<FWorldBuilderBrushSet> Sets;
	TestTrue(TEXT("A set is kept"), WorldBuilderBrushSets::Keep({TEXT(" Fo\trest "), {TreeId, BushId}}, Sets));
	TestTrue(TEXT("The same name replaces it"), WorldBuilderBrushSets::Keep({TEXT("FO REST"), {TreeId}}, Sets) && Sets.Num() == 1);
	TestFalse(TEXT("A set needs a name"), WorldBuilderBrushSets::Keep({TEXT("  "), {TreeId}}, Sets));
	for (int32 Index = 0; Index < WorldBuilderBrushSets::MaxSets * 2; ++Index)
	{
		WorldBuilderBrushSets::Keep({FString::FromInt(Index), {TreeId, BushId}}, Sets);
	}
	TestEqual(TEXT("There is a limit"), Sets.Num(), WorldBuilderBrushSets::MaxSets);

	const FString FilePath = FPaths::ProjectSavedDir() / TEXT("WorldBuilder") / TEXT("BrushSetUnitTest.txt");
	TestTrue(TEXT("The file is written"), WorldBuilderBrushSets::Save(FilePath, Sets));
	const TArray<FWorldBuilderBrushSet> Loaded = WorldBuilderBrushSets::Load(FilePath);
	TestTrue(TEXT("And read again"), Loaded.Num() == Sets.Num() && Loaded[0].Name == TEXT("FO REST")
	         && Loaded.Last().Members == Sets.Last().Members);
	TestTrue(TEXT("Without sets there is no file"), WorldBuilderBrushSets::Save(FilePath, {}) && not FPaths::FileExists(FilePath));

	FString Bad = TEXT("\n\t\t\nNo members\nLong\t") + FString::ChrN(2000, TEXT('x')) + TEXT("\nMany");
	for (int32 Index = 0; Index < WorldBuilderBrushSets::MaxMembers * 2; ++Index)
	{
		Bad += FString::Printf(TEXT("\tid_%d"), Index);
	}
	const TArray<FWorldBuilderBrushSet> Cleaned = WorldBuilderBrushSets::Read(Bad);
	TestTrue(TEXT("A changed file only loses what makes no sense"), Cleaned.Num() == 1
	         && Cleaned[0].Members.Num() == WorldBuilderBrushSets::MaxMembers);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderScatterSpacingTest, "RTS.WorldBuilder.ScatterSpacing",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FWorldBuilderScatterSpacingTest::RunTest(const FString&)
{
	using namespace WorldBuilderReuseTestsPrivate;
	constexpr double Spacing = 500.0;
	constexpr double TreeRadius = 300.0;
	constexpr double BushRadius = 100.0;
	const FWorldBuilderScatterSpacing One(Spacing, {{TreeId, TreeRadius}});
	TestEqual(TEXT("One object keeps the distance of the density"), One.Get(TreeId, TreeId), Spacing);
	TestEqual(TEXT("Also to other things"), One.Get(TreeId, TankId), Spacing);
	const FWorldBuilderScatterSpacing Mixed(Spacing, {{TreeId, TreeRadius}, {BushId, BushRadius}});
	TestTrue(TEXT("Trees need more room than bushes"), Mixed.Get(TreeId, TreeId) > Mixed.Get(TreeId, BushId)
	         && Mixed.Get(TreeId, BushId) > Mixed.Get(BushId, BushId));
	TestEqual(TEXT("Trees stand at most side by side"), Mixed.Get(TreeId, TreeId), TreeRadius * 2.0);
	TestTrue(TEXT("Nothing is further apart than the largest distance"), Mixed.Get(TreeId, TreeId) <= Mixed.GetLargest()
	         && One.Get(TreeId, TankId) <= One.GetLargest());
	const FWorldBuilderScatterSpacing Unknown(Spacing, {{TreeId, 0.0}, {BushId, 0.0}});
	TestEqual(TEXT("Without sizes the density decides"), Unknown.Get(TreeId, BushId), Spacing);
	return true;
}

#endif
