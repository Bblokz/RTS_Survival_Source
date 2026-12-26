// Copyright (C) Bas Blokzijl - All rights reserved.

// Attacks on placing starts and on what the map check says about the starts of each kind of map.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectModel.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

// UWorldBuilderEditor::Begin needs the landscape of a level; a test puts the parts in their places by itself.
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, GWorldBuilderAttack18Terrain, UWorldBuilderEditor, M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, GWorldBuilderAttack18Stage, UWorldBuilderEditor, M_Stage);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, GWorldBuilderAttack18Roads, UWorldBuilderEditor, M_RoadMeshes);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, GWorldBuilderAttack18Fog, UWorldBuilderEditor, M_FogSheets);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderLampLights>, GWorldBuilderAttack18Lamps, UWorldBuilderEditor, M_LampLights);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack18Catalog, UWorldBuilderEditor, M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, GWorldBuilderAttack18Document, UWorldBuilderEditor, M_Document);
UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), GWorldBuilderAttack18AddEdit, UWorldBuilderEditor, AddEdit);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack18GroundScale, UWorldBuilderTerrain, M_LandscapeScale);
UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, GWorldBuilderAttack18GroundOrigin, UWorldBuilderTerrain, M_Origin);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack18RoadTerrain, AWorldBuilderRoadMeshes,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack18FogTerrain, AWorldBuilderFogSheets,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, GWorldBuilderAttack18StageCatalog, AWorldBuilderObjectStage,
                             M_Catalog);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderTerrain>, GWorldBuilderAttack18StageTerrain, AWorldBuilderObjectStage,
                             M_Terrain);
UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderModelLibrary>, GWorldBuilderAttack18StageModels, AWorldBuilderObjectStage,
                             M_Models);

namespace WorldBuilderAttack18StartsPrivate
{
	using EType = EWorldBuilderMapType;

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	const FName Tank(TEXT("attack18_tank"));
	const FName Ore(TEXT("attack18_ore"));
	const FVector2D FirstStart(-15000.0, 0.0);
	const FVector2D SecondStart(15000.0, 0.0);
	const FVector2D ThirdStart(0.0, 18000.0);
	const FVector2D FourthStart(0.0, -18000.0);
	const TArray<FVector2D> FourStarts = {FirstStart, SecondStart, ThirdStart, FourthStart};

	/** Flat ground. With the scale of 1 cm that it has without a landscape, the check looks at millions of vertices. */
	UWorldBuilderTerrain& MakeGround(const FWorldBuilderDocument& Document)
	{
		constexpr int32 Quads = 16;
		UWorldBuilderTerrain& Terrain = *NewObject<UWorldBuilderTerrain>(GetTransientPackage());
		Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Ground"))});
		const double Half = Document.Header.GetHalfExtentCm();
		Terrain.*GWorldBuilderAttack18GroundScale = FVector(2.0 * Half / Quads, 2.0 * Half / Quads, 1.0);
		Terrain.*GWorldBuilderAttack18GroundOrigin = FVector(-Half, -Half, 0.0);
		return Terrain;
	}

	UWorldBuilderCatalog& MakeCatalog()
	{
		UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>(GetTransientPackage());
		FWorldBuilderCatalogEntry& Vehicle = Catalog.Entries.AddDefaulted_GetRef();
		Vehicle.Id = Tank;
		Vehicle.Category = EWorldBuilderCategory::Tanks;
		Vehicle.Army = EWorldBuilderArmy::Soviet;
		FWorldBuilderCatalogEntry& Resource = Catalog.Entries.AddDefaulted_GetRef();
		Resource.Id = Ore;
		Resource.Category = EWorldBuilderCategory::Resources;
		return Catalog;
	}

	/** A map with resources near every start. A mission has an objective that can be won. */
	struct FMap
	{
		FMap(const EType Type, const TArray<FVector2D>& Starts, const bool bHasBase = false)
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
		{
			const FVector2D ToOre(0.0, 4000.0);
			Document->Header.Type = Type;
			Document->Header.Starts.Reset();
			Document->Mission.EnemyAI.bHasBase = bHasBase;
			for (const FVector2D& Start : Starts)
			{
				Document->Header.Starts.AddDefaulted_GetRef().Position = Start;
				Add(Ore, Start + ToOre * (Start.Y > 0.0 ? -1.0 : 1.0));
			}
			if (Type == EType::Mission)
			{
				constexpr float Minutes = 5.f;
				FWorldBuilderObjective& Objective = Document->Mission.Objectives.AddDefaulted_GetRef();
				Objective.Kind = EWorldBuilderObjectiveKind::Survive;
				Objective.Title = TEXT("Attack 18");
				Objective.Minutes = Minutes;
			}
		}

		void Add(const FName Id, const FVector2D& Place, const EWorldBuilderOwner Owner = EWorldBuilderOwner::None) const
		{
			FWorldBuilderObject Object;
			Object.CatalogId = Id;
			Object.Position = Place;
			Object.Owner = Owner;
			(void)Document->AddObject(Object);
		}

		TArray<FWorldBuilderIssue> Check() const
		{
			const auto GetRadiusCm = [](const FName) { return 100.f; };
			return WorldBuilderValidation::Check(*Document, MakeGround(*Document), MakeCatalog(), GetRadiusCm);
		}

		TSharedRef<FWorldBuilderDocument> Document;
	};

	FString Join(const TArray<FWorldBuilderIssue>& Issues, const bool bOnlyCritical = false)
	{
		TArray<FString> Texts;
		for (const FWorldBuilderIssue& Issue : Issues)
		{
			if (Issue.bIsCritical || not bOnlyCritical)
			{
				Texts.Add(Issue.Text.ToString());
			}
		}
		return FString::Join(Texts, TEXT(" | "));
	}

	/** An editor with an empty small skirmish map, and the Starts tool in hand. */
	struct FBench
	{
		FBench()
			: Document(FWorldBuilderDocument::MakeNew(TEXT("WBAttack18"), TEXT("WBAttack18_Land"), WorldBuilderLimits::SmallMapComponents))
			, Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
		{
			UWorldBuilderTerrain& Terrain = MakeGround(*Document);
			UWorldBuilderCatalog& Catalog = MakeCatalog();
			AWorldBuilderObjectStage* const Stage = NewObject<AWorldBuilderObjectStage>(GetTransientPackage());
			Stage->*GWorldBuilderAttack18StageCatalog = &Catalog;
			Stage->*GWorldBuilderAttack18StageTerrain = &Terrain;
			Stage->*GWorldBuilderAttack18StageModels = NewObject<UWorldBuilderModelLibrary>(GetTransientPackage());
			AWorldBuilderRoadMeshes* const Roads = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
			Roads->*GWorldBuilderAttack18RoadTerrain = &Terrain;
			AWorldBuilderFogSheets* const Fog = NewObject<AWorldBuilderFogSheets>(GetTransientPackage());
			Fog->*GWorldBuilderAttack18FogTerrain = &Terrain;
			Editor.*GWorldBuilderAttack18Terrain = &Terrain;
			Editor.*GWorldBuilderAttack18Stage = Stage;
			Editor.*GWorldBuilderAttack18Roads = Roads;
			Editor.*GWorldBuilderAttack18Fog = Fog;
			Editor.*GWorldBuilderAttack18Lamps = NewObject<AWorldBuilderLampLights>(GetTransientPackage());
			Editor.*GWorldBuilderAttack18Catalog = &Catalog;
			Editor.*GWorldBuilderAttack18Document = Document.ToSharedPtr();
			BeginTools(Catalog);
			Document->Header.Starts.Reset();
			Editor.GetSettings().Tool = EWorldBuilderTool::Starts;
		}

		/** As UWorldBuilderEditor::Begin does it. */
		void BeginTools(const UWorldBuilderCatalog& Catalog) const
		{
			UWorldBuilderEditor* const Owner = &Editor;
			const auto Add = [Owner](FWorldBuilderEdit&& Edit)
			{
				constexpr bool bMayMirror = true;
				(Owner->*GWorldBuilderAttack18AddEdit)(MoveTemp(Edit), bMayMirror);
			};
			Editor.GetMission().Begin(*Document, Catalog, Add);
			Editor.GetRoads().Begin(*Document, Add, [] {});
			Editor.GetFog().Begin(*Document, Add, [] {});
			Editor.GetLamps().Begin(*Document, [](const FVector2D&) { return 0.0; }, Add, [] {});
		}

		/** The mouse on the ground, seen from straight above; nothing snaps to the grid. */
		static FWorldBuilderPointer PointAt(const FVector2D& Place)
		{
			constexpr double EyeCm = 20000.0;
			FWorldBuilderPointer Pointer;
			Pointer.bIsOnGround = true;
			Pointer.bAlt = true;
			Pointer.Ground = FVector(Place, 0.0);
			Pointer.RayStart = FVector(Place, EyeCm);
			return Pointer;
		}

		void Drag(const FVector2D& From, const FVector2D& To) const
		{
			constexpr float FrameSeconds = 0.05f;
			Editor.PressPrimary(PointAt(From));
			Editor.HoldPrimary(PointAt(To), FrameSeconds);
			Editor.ReleasePrimary(PointAt(To));
		}

		void Click(const FVector2D& Place) const { Drag(Place, Place); }

		TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderEditor& Editor;
	};
}

/**
 * The player clicks with the Starts tool in the corner of the map. A start may not be so near to the edge, so it appears further inside. A
 * second click at the same place, or a double click, does not find that start under the mouse and makes another one, exactly on top of the
 * first. The player sees one start, the panel counts two, and the map cannot be played.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18CornerTest, "RTS.WorldBuilder.Attack18.TwoClicksInTheCorner",
	WorldBuilderAttack18StartsPrivate::Flags)

bool FWorldBuilderAttack18CornerTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18StartsPrivate;
	constexpr double FromEdgeCm = 200.0;
	const FBench Bench;
	const FVector2D Corner(Bench.Document->Header.GetHalfExtentCm() - FromEdgeCm);
	Bench.Click(FVector2D(Corner.X, 0.0));
	Bench.Click(FVector2D(Corner.X, 0.0));
	Bench.Click(Corner);
	Bench.Click(Corner);
	const TArray<FWorldBuilderStart>& Starts = Bench.Document->Header.Starts;
	TestTrue(TEXT("The clicks place starts"), Starts.Num() > 0);
	for (int32 First = 0; First < Starts.Num(); ++First)
	{
		for (int32 Second = First + 1; Second < Starts.Num(); ++Second)
		{
			TestFalse(FString::Printf(TEXT("Starts %d and %d are both at (%.0f, %.0f); expected at most one start at a place"), First + 1,
			                          Second + 1, Starts[First].Position.X, Starts[First].Position.Y),
			          Starts[First].Position.Equals(Starts[Second].Position, 1.0));
		}
	}
	return true;
}

/**
 * Two starts came too near to each other, and the check says so. The player takes start 2 in the middle of its ring and pulls it away. Start 1
 * goes along instead, because its ring also reaches that place and it is the first in the list.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18NearTest, "RTS.WorldBuilder.Attack18.PullTwoNearStartsApart",
	WorldBuilderAttack18StartsPrivate::Flags)

bool FWorldBuilderAttack18NearTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18StartsPrivate;
	const FVector2D First(5000.0, 0.0);
	const FVector2D Second(6200.0, 0.0);
	const FVector2D Goal(6200.0, 15000.0);
	const FBench Bench;
	Bench.Document->Header.Starts = {{First, 0.f}, {Second, 0.f}};
	Bench.Drag(Second, Goal);
	const TArray<FWorldBuilderStart>& Starts = Bench.Document->Header.Starts;
	if (not TestEqual(TEXT("Number of starts"), Starts.Num(), 2))
	{
		return false;
	}
	TestEqual(TEXT("Start 1, which the player did not touch"), Starts[0].Position.ToString(), First.ToString());
	TestEqual(TEXT("Start 2, pulled by its middle"), Starts[1].Position.ToString(), Goal.ToString());
	return true;
}

/**
 * A skirmish map with tanks at the bases becomes a mission or co-op map. "On missions and co-op maps only the starts that the match uses
 * count" for what stops a map from being played, and a bunker on a start that stays empty is only an error. A tank there still stops the whole
 * map: "is in the place where a player arrives", although nobody ever arrives there.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18UnusedTankTest, "RTS.WorldBuilder.Attack18.TankOnAnUnusedStart",
	WorldBuilderAttack18StartsPrivate::Flags)

bool FWorldBuilderAttack18UnusedTankTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18StartsPrivate;
	const auto TestTank = [this](const TCHAR* const What, const EType Type, const FVector2D& Place, const bool bCanPlay)
	{
		const FMap Map(Type, FourStarts);
		Map.Add(Tank, Place, EWorldBuilderOwner::Enemy);
		const TArray<FWorldBuilderIssue> Issues = Map.Check();
		constexpr bool bOnlyCritical = true;
		TestEqual(FString::Printf(TEXT("%s: whether a match can begin. What stops it: \"%s\""), What, *Join(Issues, bOnlyCritical)),
		          WorldBuilderValidation::GetCanPlay(Issues), bCanPlay);
	};
	constexpr bool bCanPlay = true;
	TestTank(TEXT("A tank on the start of the player of a mission"), EType::Mission, FirstStart, not bCanPlay);
	TestTank(TEXT("A tank on start 4 of a skirmish map"), EType::Skirmish, FourthStart, not bCanPlay);
	TestTank(TEXT("A tank on the start of the second player in co-op"), EType::Coop, SecondStart, not bCanPlay);
	TestTank(TEXT("A tank on start 2 of a mission without an enemy base"), EType::Mission, SecondStart, bCanPlay);
	TestTank(TEXT("A tank on start 3 of a mission, called \"Not used\""), EType::Mission, ThirdStart, bCanPlay);
	TestTank(TEXT("A tank on start 4 of a co-op map, called \"Not used\""), EType::Coop, FourthStart, bCanPlay);
	return true;
}

/**
 * A skirmish map becomes a mission. On the map and in the Starts panel start 2 is now called "Enemy base", but "The enemy builds a base" is
 * off, so in the match there is nothing at all. On a co-op map the check says which starts stay empty; for a mission it finds everything fine.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18NoBaseTest, "RTS.WorldBuilder.Attack18.EnemyBaseThatNeverComes",
	WorldBuilderAttack18StartsPrivate::Flags)

bool FWorldBuilderAttack18NoBaseTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18StartsPrivate;
	constexpr bool bHasBase = true;
	TArray<FWorldBuilderIssue> Issues = FMap(EType::Mission, {FirstStart, SecondStart}).Check();
	const TArray<FWorldBuilderIssue> WithBase = FMap(EType::Mission, {FirstStart, SecondStart}, bHasBase).Check();
	const TArray<FWorldBuilderIssue> OneStart = FMap(EType::Mission, {FirstStart}).Check();
	const FString Everything = Join(Issues);
	// What it also says about a mission where all is well has nothing to do with this start.
	Issues.RemoveAll([&WithBase, &OneStart](const FWorldBuilderIssue& Issue)
	{
		const auto GetIsSame = [&Issue](const FWorldBuilderIssue& Other) { return Other.Text.EqualTo(Issue.Text); };
		return WithBase.ContainsByPredicate(GetIsSame) || OneStart.ContainsByPredicate(GetIsSame);
	});
	TestFalse(FString::Printf(TEXT("Start 2 is called \"%s\" and nothing comes there. Expected an advice about it, the check says: \"%s\""),
	                          *WorldBuilderOwners::GetStartName(1, EType::Mission).ToString(), *Everything), Issues.IsEmpty());
	return true;
}

/**
 * Every kind of map with 0 to 4 starts: two for a skirmish, one for a mission and a second one for the base of its enemy, three for co-op. The
 * check, the number in the overview, and the mark in the saved file that the lobbies read must all say the same.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack18KindsTest, "RTS.WorldBuilder.Attack18.StartsThatEachKindNeeds",
	WorldBuilderAttack18StartsPrivate::Flags)

bool FWorldBuilderAttack18KindsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack18StartsPrivate;
	struct FKind
	{
		const TCHAR* Name;
		EType Type;
		bool bHasBase;
		int32 Needed;
	};
	const FKind Kinds[] = {
		{TEXT("skirmish"), EType::Skirmish, false, 2},
		{TEXT("skirmish that was a mission with an enemy base"), EType::Skirmish, true, 2},
		{TEXT("mission"), EType::Mission, false, 1},
		{TEXT("mission with an enemy base"), EType::Mission, true, 2},
		{TEXT("co-op"), EType::Coop, false, 3}
	};
	for (const FKind& Kind : Kinds)
	{
		for (int32 Count = 0; Count <= FourStarts.Num(); ++Count)
		{
			const FMap Map(Kind.Type, TArray<FVector2D>(FourStarts.GetData(), Count), Kind.bHasBase);
			const FString Name = FString::Printf(TEXT(" (%s with %d starts)"), Kind.Name, Count);
			const bool bExpected = Count >= Kind.Needed;
			TestEqual(TEXT("Starts that the overview asks for") + Name, Map.Document->GetNeededStarts(), Kind.Needed);
			TestEqual(TEXT("Whether the check lets the match begin") + Name, WorldBuilderValidation::GetCanPlay(Map.Check()), bExpected);
			// Somebody else may have changed the file.
			Map.Document->Header.bIsPlayable = true;
			const TArray<uint8> Bytes = Map.Document->ToBytes();
			FWorldBuilderMapHeader Header;
			FText Error;
			TestTrue(TEXT("The header can be read") + Name, FWorldBuilderDocument::ReadHeader(Bytes, Header));
			TestEqual(TEXT("Whether the lobby offers the map") + Name, Header.bIsPlayable, bExpected);
			const TSharedPtr<FWorldBuilderDocument> Loaded = FWorldBuilderDocument::FromBytes(Bytes, Error);
			TestTrue(TEXT("The map can be read") + Name, Loaded.IsValid());
			TestEqual(TEXT("Whether the opened map can be played") + Name, Loaded.IsValid() && Loaded->Header.bIsPlayable, bExpected);
		}
	}
	return true;
}

#endif
