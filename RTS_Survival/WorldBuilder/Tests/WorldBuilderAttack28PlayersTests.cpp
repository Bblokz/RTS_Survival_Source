// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Math/RandomStream.h"
#include "Misc/DefinePrivateMemberPtr.h"
#include "RTS_Survival/Skirmish/SkirmishSetupTypes.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack28PlayersPrivate
{
	using EMap = EWorldBuilderMapType;
	using EShape = EWorldBuilderRegionShape;
	using ETool = EWorldBuilderTool;

	// Bind the parts that Begin normally gets from a level, then use the editor's usual edit and history paths.
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadsMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, CatalogMember, UWorldBuilderEditor, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR((void(FWorldBuilderEdit&&, bool)), AddEditMember, UWorldBuilderEditor, AddEdit);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainScaleMember, UWorldBuilderTerrain, M_LandscapeScale);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainOriginMember, UWorldBuilderTerrain, M_Origin);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr bool bFinal = true;
	constexpr bool bMirrorOn = true;
	constexpr double BaseDistanceCm = 14000.0;
	constexpr double RegionRadiusCm = 1800.0;
	const FVector2D South(-BaseDistanceCm, 0.0);
	const FVector2D North(BaseDistanceCm, 0.0);
	const FVector2D East(0.0, BaseDistanceCm);
	const FName TankId(TEXT("attack28_players_tank"));

	struct FBench
	{
		const TSharedRef<FWorldBuilderDocument> Document;
		UWorldBuilderEditor& Editor;
		UWorldBuilderTerrain& Terrain;
		UWorldBuilderCatalog& Catalog;
		FWorldBuilderMissionEditor& Mission;

		explicit FBench(const EMap Type)
			: Document(FWorldBuilderDocument::MakeNew(TEXT("Attack 28 Players"), TEXT("Test"), WorldBuilderLimits::SmallMapComponents))
			, Editor(*NewObject<UWorldBuilderEditor>(GetTransientPackage()))
			, Terrain(*NewObject<UWorldBuilderTerrain>(GetTransientPackage()))
			, Catalog(*NewObject<UWorldBuilderCatalog>(GetTransientPackage()))
			, Mission(Editor.GetMission())
		{
			constexpr int32 Quads = 32;
			const double Half = Document->Header.GetHalfExtentCm();
			const double QuadCm = Half / (Quads / 2);
			Document->Header.Type = Type;
			Terrain.GetMutableData().Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
			Terrain.*TerrainScaleMember = FVector(QuadCm, QuadCm, 1.0);
			Terrain.*TerrainOriginMember = FVector(-Half, -Half, 0.0);
			Editor.*TerrainMember = &Terrain;
			Editor.*StageMember = NewObject<AWorldBuilderObjectStage>(GetTransientPackage());
			Editor.*RoadsMember = NewObject<AWorldBuilderRoadMeshes>(GetTransientPackage());
			Editor.*CatalogMember = &Catalog;
			Editor.*DocumentMember = Document.ToSharedPtr();
			Mission.Begin(*Document, Catalog, [this](FWorldBuilderEdit&& Edit)
			{
				constexpr bool bMayMirror = true;
				(Editor.*AddEditMember)(MoveTemp(Edit), bMayMirror);
			});
		}

		void SelectTool(const ETool Tool) const
		{
			Editor.GetSettings().Tool = Tool;
			Editor.ApplySettings();
		}

		static FWorldBuilderPointer OnGround(const FVector2D& Place)
		{
			FWorldBuilderPointer Pointer;
			Pointer.bIsOnGround = true;
			Pointer.bAlt = true;
			Pointer.Ground = FVector(Place, 0.0);
			return Pointer;
		}

		void Drag(const FVector2D& From, const FVector2D& To) const
		{
			constexpr float FrameSeconds = 0.02f;
			Editor.PressPrimary(OnGround(From));
			Editor.HoldPrimary(OnGround(To), FrameSeconds);
			Editor.ReleasePrimary(OnGround(To));
		}

		TArray<FWorldBuilderIssue> Check() const
		{
			constexpr float FootRadiusCm = 300.f;
			return WorldBuilderValidation::Check(*Document, Terrain, Catalog, [](const FName) { return FWorldBuilderFoot(FootRadiusCm); });
		}
	};

	FWorldBuilderMirrorOptions MakeFlip(const EMap Type)
	{
		FWorldBuilderMirrorOptions Options = FWorldBuilderMirrorOptions::MakeFor(Type);
		Options.Way = EWorldBuilderMirrorWay::Flip;
		Options.Side = EWorldBuilderMirrorSide::South;
		Options.bHeights = false;
		Options.bPaint = false;
		Options.bObjects = false;
		Options.bFog = false;
		Options.bLamps = false;
		Options.bForces = Type == EMap::Mission;
		return Options;
	}

	int32 AddRegion(FWorldBuilderDocument& Document, const FVector2D& Place, const TCHAR* const Name)
	{
		FWorldBuilderPoint& Region = Document.Mission.Points.AddDefaulted_GetRef();
		Region.Key = Document.TakeKey();
		Region.Name = Name;
		Region.Position = Place;
		Region.Shape = EShape::Circle;
		Region.HalfSize = FVector2D(RegionRadiusCm);
		return Region.Key;
	}

	int32 AddGuard(FWorldBuilderDocument& Document, const FVector2D& Place)
	{
		constexpr int32 OneTank = 1;
		FWorldBuilderGroup Group;
		Group.Type = EWorldBuilderGroupType::Guard;
		Group.Position = Place;
		Group.Units.Add({TankId, OneTank});
		return Document.AddGroup(Group);
	}

	void SetRegionObjective(const FBench& Bench, const EWorldBuilderObjectiveKind Kind, const int32 RegionKey)
	{
		Bench.Mission.AddObjective();
		Bench.Mission.SetObjectiveKind(Kind);
		Bench.Mission.SetObjectiveRegion(RegionKey);
	}

	TSharedPtr<FWorldBuilderDocument> Reopen(const FBench& Bench)
	{
		FWorldBuilderDocument Saved = Bench.Editor.CopyDocument();
		const int32 Quads = Saved.Header.ComponentsPerSide * WorldBuilderLimits::ComponentQuads;
		Saved.Terrain.Initialise(FIntPoint(Quads, Quads), {FName(TEXT("Grass"))});
		FText Error;
		return FWorldBuilderDocument::FromBytes(Saved.ToBytes(), Error);
	}

	void ExpectRegionTarget(FAutomationTestBase& Test, const FWorldBuilderDocument& Document, const int32 Key,
	                        const FVector2D& Place, const TCHAR* const Phase)
	{
		const FWorldBuilderPoint* const Point = Document.Mission.FindRegion(Key);
		Test.TestTrue(FString(Phase) + TEXT(" the northern region keeps its key and follows the drag"), Point && Point->Position == Place);
		Test.TestTrue(FString(Phase) + TEXT(" the objective still names its northern region"),
		              not Document.Mission.Objectives.IsEmpty() && Document.Mission.Objectives[0].PointKey == Key);
	}

	bool HasEarlyHoldAdvice(const FBench& Bench)
	{
		constexpr int32 FirstObjectiveNumber = 1;
		const FText EarlyHold = FText::Format(NSLOCTEXT("WorldBuilderValidation", "HeldByForce",
			"Units of the player stand inside the region of objective {0}, so its time runs from the start."), FirstObjectiveNumber);
		return Bench.Check().ContainsByPredicate([&EarlyHold](const FWorldBuilderIssue& Issue)
		{
			return Issue.Text.EqualTo(EarlyHold);
		});
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28PlayersMirrorOnceGuardFacingTest,
	"RTS.WorldBuilder.Attack28.PlayersMirrorOnceGuardFacing", WorldBuilderAttack28PlayersPrivate::Flags)

bool FWorldBuilderAttack28PlayersMirrorOnceGuardFacingTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28PlayersPrivate;
	const FBench Bench(EMap::Mission);
	const int32 Source = AddGuard(*Bench.Document, South);
	Bench.Editor.ChooseMirrorOptions(MakeFlip(EMap::Mission));
	constexpr int32 TwoGuards = 2;
	if (not TestTrue(TEXT("The first mirror puts one guard on each side"),
	                 Bench.Editor.Mirror().IsEmpty() && Bench.Document->Mission.Groups.Num() == TwoGuards))
	{
		return false;
	}
	const FWorldBuilderGroup* const Twin = Bench.Document->Mission.Groups.FindByPredicate([](const FWorldBuilderGroup& Group)
	{
		return Group.Position == North;
	});
	if (not TestNotNull(TEXT("There is a northern guard to keep"), Twin))
	{
		return false;
	}
	const int32 TwinKey = Twin->Key;
	const float OriginalFacing = Twin->Yaw;
	constexpr float TurnDegrees = 45.f;
	constexpr float NorthFacing = 135.f;
	Bench.SelectTool(ETool::Enemy);
	Bench.Mission.SelectGroup(Source);
	Bench.Editor.RotateSelection(TurnDegrees);
	(void)Bench.Editor.Mirror();
	const auto ExpectFacing = [this, &Bench, TwinKey](const TCHAR* const What, const float Facing)
	{
		const FWorldBuilderGroup* const Guard = Bench.Document->Mission.FindGroup(TwinKey);
		TestTrue(What, Guard && FMath::IsNearlyZero(FMath::FindDeltaAngleDegrees(Guard->Yaw, Facing)));
	};
	ExpectFacing(TEXT("Mirroring again turns the existing northern guard to match the changed southern guard"), NorthFacing);
	Bench.Editor.Undo();
	ExpectFacing(TEXT("Undo puts the northern guard back to its previous facing"), OriginalFacing);
	Bench.Editor.Redo();
	ExpectFacing(TEXT("Redo turns the same northern guard again"), NorthFacing);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28PlayersOverlappingRegionsKeepTargetsTest,
	"RTS.WorldBuilder.Attack28.PlayersOverlappingRegionsKeepTargets", WorldBuilderAttack28PlayersPrivate::Flags)

bool FWorldBuilderAttack28PlayersOverlappingRegionsKeepTargetsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28PlayersPrivate;
	const FBench Bench(EMap::Mission);
	const FVector2D BetweenRegions(0.0, 6200.0);
	const FVector2D SouthSecond = South + BetweenRegions;
	const FVector2D NorthSecond = North + BetweenRegions;
	(void)AddRegion(*Bench.Document, South, TEXT("South yard"));
	(void)AddRegion(*Bench.Document, SouthSecond, TEXT("South depot"));
	const int32 YardTwin = AddRegion(*Bench.Document, North, TEXT("North yard"));
	(void)AddRegion(*Bench.Document, NorthSecond, TEXT("North depot"));
	SetRegionObjective(Bench, EWorldBuilderObjectiveKind::Reach, YardTwin);
	Bench.Editor.ChooseMirrorOptions(MakeFlip(EMap::Mission));
	if (not TestTrue(TEXT("Automatic mirroring is on for points and regions"), Bench.Editor.SetIsMirrorOn(bMirrorOn).IsEmpty()))
	{
		return false;
	}
	Bench.SelectTool(ETool::Points);
	Bench.Drag(South, SouthSecond);
	ExpectRegionTarget(*this, *Bench.Document, YardTwin, NorthSecond, TEXT("After dragging one region onto another,"));
	Bench.Editor.Undo();
	ExpectRegionTarget(*this, *Bench.Document, YardTwin, North, TEXT("After undo,"));
	Bench.Editor.Redo();
	ExpectRegionTarget(*this, *Bench.Document, YardTwin, NorthSecond, TEXT("After redo,"));
	const TSharedPtr<FWorldBuilderDocument> Opened = Reopen(Bench);
	if (TestTrue(TEXT("The map can be opened again"), Opened.IsValid()))
	{
		ExpectRegionTarget(*this, *Opened, YardTwin, NorthSecond, TEXT("After saving and opening,"));
	}
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28PlayersBoxButtonKeepsDimensionsTest,
	"RTS.WorldBuilder.Attack28.PlayersBoxButtonKeepsDimensions", WorldBuilderAttack28PlayersPrivate::Flags)

bool FWorldBuilderAttack28PlayersBoxButtonKeepsDimensionsTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28PlayersPrivate;
	const FBench Bench(EMap::Mission);
	const int32 Key = AddRegion(*Bench.Document, South, TEXT("Rail yard"));
	const FVector2D LongBox(5200.0, 1400.0);
	Bench.Mission.SelectPoint(Key);
	Bench.Mission.SetSelectedShape(EShape::Box);
	Bench.Mission.SetSelectedSize(LongBox, bFinal);
	Bench.Mission.SetSelectedShape(EShape::Box);
	const FWorldBuilderPoint* const Region = Bench.Document->Mission.FindRegion(Key);
	TestTrue(TEXT("Clicking the already selected Box shape leaves both of its dimensions alone"), Region && Region->HalfSize == LongBox);
	Bench.Editor.Undo();
	const FWorldBuilderPoint* const Restored = Bench.Document->Mission.FindRegion(Key);
	TestTrue(TEXT("Undo still takes back the last resize, to the box made from the circle"),
	         Restored && Restored->Shape == EShape::Box && Restored->HalfSize == FVector2D(RegionRadiusCm));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28PlayersEdgePullKeepsGrabOffsetTest,
	"RTS.WorldBuilder.Attack28.PlayersEdgePullKeepsGrabOffset", WorldBuilderAttack28PlayersPrivate::Flags)

bool FWorldBuilderAttack28PlayersEdgePullKeepsGrabOffsetTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28PlayersPrivate;
	const FBench Bench(EMap::Mission);
	const int32 Key = AddRegion(*Bench.Document, South, TEXT("Landing zone"));
	Bench.SelectTool(ETool::Points);
	constexpr double RadiusCm = 3000.0;
	constexpr double InsideEdgeCm = 200.0;
	constexpr double PullCm = 120.0;
	Bench.Mission.SelectPoint(Key);
	Bench.Mission.SetSelectedSize(FVector2D(RadiusCm), bFinal);
	const FVector2D Grab = South + FVector2D(RadiusCm - InsideEdgeCm, 0.0);
	Bench.Drag(Grab, Grab + FVector2D(PullCm, 0.0));
	const auto ExpectRadius = [this, &Bench, Key](const TCHAR* const What, const double Radius)
	{
		const FWorldBuilderPoint* const Region = Bench.Document->Mission.FindRegion(Key);
		TestTrue(What, Region && Region->Position == South && Region->HalfSize == FVector2D(Radius));
	};
	ExpectRadius(TEXT("Pulling outward from just inside the edge grows the circle by the distance pulled"), RadiusCm + PullCm);
	Bench.Editor.Undo();
	ExpectRadius(TEXT("Undo keeps the radius that was set with the slider"), RadiusCm);
	Bench.Editor.Redo();
	ExpectRadius(TEXT("Redo grows the circle by the same amount"), RadiusCm + PullCm);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28PlayersEmptyForceDoesNotHoldRegionTest,
	"RTS.WorldBuilder.Attack28.PlayersEmptyForceDoesNotHoldRegion", WorldBuilderAttack28PlayersPrivate::Flags)

bool FWorldBuilderAttack28PlayersEmptyForceDoesNotHoldRegionTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28PlayersPrivate;
	const FBench Bench(EMap::Mission);
	Bench.Document->Header.Starts = {{South}};
	FWorldBuilderUnitEntry& Unit = Bench.Catalog.Units.AddDefaulted_GetRef();
	Unit.Id = TankId;
	Unit.bIsForPlayer = true;
	const int32 RegionKey = AddRegion(*Bench.Document, North, TEXT("Hill"));
	SetRegionObjective(Bench, EWorldBuilderObjectiveKind::Hold, RegionKey);
	Bench.Mission.PlaceGroupAtPoint(EWorldBuilderGroupType::Own, RegionKey);
	if (not TestTrue(TEXT("With its tank present the force holds the hill from the start"), HasEarlyHoldAdvice(Bench)))
	{
		return false;
	}
	Bench.Mission.EditSelectedGroup(FText::FromString(TEXT("Remove the last unit")), [](FWorldBuilderGroup& Group)
	{
		Group.Units.Reset();
	});
	TestFalse(TEXT("Check no longer says the Hold timer runs from the start after the last unit is removed"), HasEarlyHoldAdvice(Bench));
	Bench.Editor.Undo();
	TestTrue(TEXT("After undo the restored tank starts the Hold timer again"), HasEarlyHoldAdvice(Bench));
	Bench.Editor.Redo();
	TestFalse(TEXT("After redo the empty force cannot start the timer"), HasEarlyHoldAdvice(Bench));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack28PlayersUnspawnedBuildingDoesNotBlockStartTest,
	"RTS.WorldBuilder.Attack28.PlayersUnspawnedBuildingDoesNotBlockStart", WorldBuilderAttack28PlayersPrivate::Flags)

bool FWorldBuilderAttack28PlayersUnspawnedBuildingDoesNotBlockStartTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack28PlayersPrivate;
	const FBench Bench(EMap::Skirmish);
	Bench.Document->Header.Starts = {{South}, {North}, {East}};
	FWorldBuilderCatalogEntry& Entry = Bench.Catalog.Entries.AddDefaulted_GetRef();
	Entry.Id = TEXT("attack28_players_outpost");
	Entry.Category = EWorldBuilderCategory::EnemyBuildings;
	FWorldBuilderObject Building;
	Building.CatalogId = Entry.Id;
	Building.Owner = EWorldBuilderOwner::Player3;
	Building.Position = South;
	(void)Bench.Document->AddObject(Building);
	TestFalse(TEXT("Check blocks play while the outpost will spawn on top of start 1"), WorldBuilderValidation::GetCanPlay(Bench.Check()));
	Bench.SelectTool(ETool::Starts);
	Bench.Drag(East, East);
	Bench.Editor.DeleteSelection();
	constexpr int32 TwoStarts = 2;
	if (not TestEqual(TEXT("Removing start 3 leaves a map for two players"), Bench.Document->Header.Starts.Num(), TwoStarts))
	{
		return false;
	}
	TArray<FSkirmishResolvedPlayer> Players;
	for (int32 Slot = 0; Slot < TwoStarts; ++Slot)
	{
		FSkirmishResolvedPlayer& Player = Players.AddDefaulted_GetRef();
		Player.StartPosition = Slot;
		Player.Player = Slot + 1;
	}
	TestEqual(TEXT("The match leaves out the outpost because its owner has no player"),
	          WorldBuilderOwnedObjects::GetPlayer(Building.Owner, EMap::Skirmish, Players), INDEX_NONE);
	TestTrue(TEXT("Check allows play once the outpost's owner has no start and the outpost will never spawn"),
	         WorldBuilderValidation::GetCanPlay(Bench.Check()));
	Bench.Editor.Undo();
	TestFalse(TEXT("Restoring start 3 makes the outpost a real obstacle again"), WorldBuilderValidation::GetCanPlay(Bench.Check()));
	return true;
}

#endif
