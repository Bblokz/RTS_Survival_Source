// Copyright (C) Bas Blokzijl - All rights reserved.

#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/DefinePrivateMemberPtr.h"
#include "ProceduralMeshComponent.h"
#include "RTS_Survival/WorldBuilder/Catalog/WorldBuilderCatalog.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderDocument.h"
#include "RTS_Survival/WorldBuilder/Document/WorldBuilderOwnedObjects.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderEditor.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderPathing.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderRow.h"
#include "RTS_Survival/WorldBuilder/Editor/WorldBuilderValidation.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderFogSheets.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderLampLights.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderObjectStage.h"
#include "RTS_Survival/WorldBuilder/Objects/WorldBuilderRoadMeshes.h"
#include "RTS_Survival/WorldBuilder/Terrain/WorldBuilderTerrain.h"

namespace WorldBuilderAttack31ObjectsPrivate
{
	UE_DEFINE_PRIVATE_MEMBER_PTR(TSharedPtr<FWorldBuilderDocument>, DocumentMember, UWorldBuilderEditor, M_Document);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<UWorldBuilderTerrain>, TerrainMember, UWorldBuilderEditor, M_Terrain);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderObjectStage>, StageMember, UWorldBuilderEditor, M_Stage);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderRoadMeshes>, RoadsMember, UWorldBuilderEditor, M_RoadMeshes);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderFogSheets>, FogMember, UWorldBuilderEditor, M_FogSheets);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<AWorldBuilderLampLights>, LampsMember, UWorldBuilderEditor, M_LampLights);
	UE_DEFINE_PRIVATE_MEMBER_PTR(TObjectPtr<const UWorldBuilderCatalog>, StageCatalogMember, AWorldBuilderObjectStage, M_Catalog);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainScaleMember, UWorldBuilderTerrain, M_LandscapeScale);
	UE_DEFINE_PRIVATE_MEMBER_PTR(FVector, TerrainOriginMember, UWorldBuilderTerrain, M_Origin);
	UE_DEFINE_PRIVATE_MEMBER_PTR((TMap<int32, FWorldBuilderRoadView>), RoadViewsMember, AWorldBuilderRoadMeshes, M_Views);

	constexpr EAutomationTestFlags Flags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter;
	constexpr int32 PatchQuads = 32;
	constexpr double LandscapeQuadCm = 100.0;
	constexpr double RoadCenterY = -125.0;
	const FVector2D RoadEdge(0.0, RoadCenterY + WorldBuilderRoadLimits::MinWidthCm * 0.5);
	constexpr double StartDistanceCm = 10000.0;
	const FVector2D FirstStart(-StartDistanceCm, 0.0);
	const FName BunkerId(TEXT("Attack31_Bunker"));
	const FName TankId(TEXT("Attack31_Tank"));

	TSharedRef<FWorldBuilderDocument> MakeMap()
	{
		return FWorldBuilderDocument::MakeNew(TEXT("Attack 31 objects"), TEXT("Attack31_Land"), WorldBuilderLimits::SmallMapComponents);
	}

	void InitialiseTerrain(UWorldBuilderTerrain& Terrain, const double QuadCm)
	{
		const double HalfPatchCm = (PatchQuads / 2) * QuadCm;
		Terrain.GetMutableData().Initialise(FIntPoint(PatchQuads, PatchQuads), {});
		Terrain.*TerrainScaleMember = FVector(QuadCm, QuadCm, 1.0);
		Terrain.*TerrainOriginMember = FVector(-HalfPatchCm, -HalfPatchCm, 0.0);
	}

	UProceduralMeshComponent& BuildRoad(AWorldBuilderRoadMeshes& Meshes, const UWorldBuilderTerrain& Terrain,
	                                   const TArray<FWorldBuilderRoad>& Roads)
	{
		Meshes.Init(Terrain);
		// Supply an unregistered component so the production ribbon builder can run without a world or render scene.
		UProceduralMeshComponent* const Mesh = NewObject<UProceduralMeshComponent>(&Meshes);
		(Meshes.*RoadViewsMember).FindOrAdd(Roads[0].Key).Mesh = Mesh;
		Meshes.Sync(Roads);
		return *Mesh;
	}

	TOptional<FVector> FindEdgeNormal(UProceduralMeshComponent& Mesh)
	{
		const FProcMeshSection* const Section = Mesh.GetProcMeshSection(0);
		if (not Section)
		{
			return {};
		}
		const FProcMeshVertex* const Edge = Section->ProcVertexBuffer.FindByPredicate([](const FProcMeshVertex& Vertex)
		{
			return FVector2D(Vertex.Position).Equals(RoadEdge);
		});
		return Edge ? TOptional<FVector>(Edge->Normal) : TOptional<FVector>();
	}

	struct FRoadBench
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		UWorldBuilderEditor& Editor = *NewObject<UWorldBuilderEditor>();
		UWorldBuilderTerrain& Terrain = *NewObject<UWorldBuilderTerrain>();
		AWorldBuilderRoadMeshes& RoadMeshes = *NewObject<AWorldBuilderRoadMeshes>();

		FRoadBench()
		{
			InitialiseTerrain(Terrain, LandscapeQuadCm);
			Editor.*DocumentMember = Map.ToSharedPtr();
			Editor.*TerrainMember = &Terrain;
			AWorldBuilderObjectStage* const Stage = NewObject<AWorldBuilderObjectStage>();
			Stage->*StageCatalogMember = NewObject<UWorldBuilderCatalog>();
			Editor.*StageMember = Stage;
			Editor.*RoadsMember = &RoadMeshes;
			Editor.*FogMember = NewObject<AWorldBuilderFogSheets>();
			Editor.*LampsMember = NewObject<AWorldBuilderLampLights>();
			constexpr double RoadLengthCm = 700.0;
			FWorldBuilderRoad& Road = Map->Roads.AddDefaulted_GetRef();
			Road.Key = Map->TakeKey();
			Road.WidthCm = WorldBuilderRoadLimits::MinWidthCm;
			Road.Points = {FVector2D(0.0, RoadCenterY), FVector2D(RoadLengthCm, RoadCenterY)};
		}

		void RaiseBesideRoad(const FVector& Place) const
		{
			constexpr float SingleVertexBrushM = 1.f;
			constexpr float StrokeSeconds = 1.f;
			Editor.GetSettings().Tool = EWorldBuilderTool::Sculpt;
			Editor.GetSettings().SculptMode = EWorldBuilderSculptMode::Raise;
			Editor.GetSettings().RadiusM = SingleVertexBrushM;
			Editor.ApplySettings();
			FWorldBuilderPointer Brush;
			Brush.bIsOnGround = true;
			Brush.Ground = Place;
			Editor.PressPrimary(Brush);
			Editor.HoldPrimary(Brush, StrokeSeconds);
			Editor.ReleasePrimary(Brush);
		}
	};

	FWorldBuilderFoot GetModelFoot(const FName)
	{
		constexpr float ModelRadiusCm = 400.f;
		return FWorldBuilderFoot(ModelRadiusCm);
	}

	bool AppearsInMatch(const FWorldBuilderDocument& Map, const UWorldBuilderCatalog& Catalog, const int32 Key)
	{
		TMap<EWorldBuilderOwner, int32> LeftOut;
		const TArray<int32> StartingObjects = WorldBuilderOwnedObjects::ListForMatch(Map, Catalog, LeftOut);
		return StartingObjects.ContainsByPredicate([&Map, Key](const int32 Index)
		{
			return Map.Objects[Index].Key == Key;
		});
	}

	bool OverlayBlocksAt(const FWorldBuilderDocument& Map, const UWorldBuilderTerrain& Terrain,
	                     const UWorldBuilderCatalog& Catalog, const FVector2D& Place)
	{
		const auto ToVertex = [&Terrain](const FVector2D& Point)
		{
			return Terrain.WorldToVertex(FVector(Point, 0.0));
		};
		const FVector2D Vertex = ToVertex(Place);
		return WorldBuilderPathing::FindBlocks(Map, Catalog, GetModelFoot, ToVertex, Terrain.GetQuadSizeCm()).ContainsByPredicate(
			[&Vertex](const FWorldBuilderPathingBlock& Block)
		{
			return FVector2D::Distance(Block.Center, Vertex) <= Block.Radius;
		});
	}

	struct FStartBench
	{
		const TSharedRef<FWorldBuilderDocument> Map = MakeMap();
		UWorldBuilderCatalog& Catalog = *NewObject<UWorldBuilderCatalog>();
		UWorldBuilderTerrain& Terrain = *NewObject<UWorldBuilderTerrain>();
		const FName ModelId;

		FStartBench(const FName InModelId, const EWorldBuilderCategory Category)
			: ModelId(InModelId)
		{
			Map->Header.Type = EWorldBuilderMapType::Skirmish;
			Map->Header.Starts = {{FirstStart}, {-FirstStart}};
			FWorldBuilderCatalogEntry& Entry = Catalog.Entries.AddDefaulted_GetRef();
			Entry.Id = ModelId;
			Entry.Category = Category;
			InitialiseTerrain(Terrain, Map->Header.GetHalfExtentCm() / (PatchQuads / 2));
		}

		int32 Place(const FVector2D& Position) const
		{
			FWorldBuilderObject Object;
			Object.CatalogId = ModelId;
			Object.Owner = EWorldBuilderOwner::Player1;
			Object.Position = Position;
			return Map->AddObject(Object);
		}

		int32 FillSlotsAwayFromStarts(const int32 Limit) const
		{
			constexpr int32 ObjectsPerRow = 20;
			constexpr double ObjectSpacingCm = 1000.0;
			constexpr double FirstRowY = 5000.0;
			constexpr double FirstColumnX = -10000.0;
			const int32 FirstKey = Place(FVector2D(FirstColumnX, FirstRowY));
			for (int32 Index = 1; Index < Limit; ++Index)
			{
				Place(FVector2D(FirstColumnX + (Index % ObjectsPerRow) * ObjectSpacingCm,
				                FirstRowY + (Index / ObjectsPerRow) * ObjectSpacingCm));
			}
			return FirstKey;
		}

		bool CheckAllowsPlay() const
		{
			return WorldBuilderValidation::GetCanPlay(WorldBuilderValidation::Check(*Map, Terrain, Catalog, GetModelFoot));
		}

		bool WillAppear(const int32 Key) const
		{
			return AppearsInMatch(*Map, Catalog, Key);
		}
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31ObjectsRoadShadingAfterNearbySculptTest,
	"RTS.WorldBuilder.Attack31.ObjectsRoadShadingAfterNearbySculpt", WorldBuilderAttack31ObjectsPrivate::Flags)

bool FWorldBuilderAttack31ObjectsRoadShadingAfterNearbySculptTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31ObjectsPrivate;
	const FRoadBench Bench;
	UProceduralMeshComponent& LiveMesh = BuildRoad(Bench.RoadMeshes, Bench.Terrain, Bench.Map->Roads);
	const TOptional<FVector> Before = FindEdgeNormal(LiveMesh);
	if (not TestTrue(TEXT("The edge of the road has an upright normal on flat ground"), Before && Before->Equals(FVector::UpVector)))
	{
		return false;
	}
	const FVector BrushPlace(0.0, LandscapeQuadCm, 0.0);
	Bench.RaiseBesideRoad(BrushPlace);
	TestTrue(TEXT("The brush raised the ground beside the road"), Bench.Terrain.GetGroundZ(BrushPlace) > 0.f);
	AWorldBuilderRoadMeshes& Reopened = *NewObject<AWorldBuilderRoadMeshes>();
	const TOptional<FVector> Rebuilt = FindEdgeNormal(BuildRoad(Reopened, Bench.Terrain, Bench.Map->Roads));
	if (not TestTrue(TEXT("A fresh road ribbon has a normal at the same edge"), Rebuilt.IsSet()))
	{
		return false;
	}
	const TOptional<FVector> After = FindEdgeNormal(LiveMesh);
	TestTrue(TEXT("Sculpting beside a road updates its shading to agree with the rebuilt map"), After && After->Equals(*Rebuilt));
	Bench.Editor.Undo();
	const TOptional<FVector> Undone = FindEdgeNormal(LiveMesh);
	TestTrue(TEXT("Undo restores the flat road shading"), Undone && Undone->Equals(*Before));
	Bench.Editor.Redo();
	const TOptional<FVector> Redone = FindEdgeNormal(LiveMesh);
	TestTrue(TEXT("Redo returns the road shading to the rebuilt map's shading"), Redone && Redone->Equals(*Rebuilt));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31ObjectsOmittedBuildingLeavesStartClearTest,
	"RTS.WorldBuilder.Attack31.ObjectsOmittedBuildingLeavesStartClear", WorldBuilderAttack31ObjectsPrivate::Flags)

bool FWorldBuilderAttack31ObjectsOmittedBuildingLeavesStartClearTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31ObjectsPrivate;
	const FStartBench Bench(BunkerId, EWorldBuilderCategory::EnemyBuildings);
	const int32 FirstBunker = Bench.FillSlotsAwayFromStarts(WorldBuilderOwnedObjects::MaxBuildings);
	const int32 ExtraBunker = Bench.Place(FirstStart);
	TestFalse(TEXT("The bunker on the start is left out of the match when the player has filled every building slot"),
	          Bench.WillAppear(ExtraBunker));
	TestTrue(TEXT("Check lets the map be played when the only bunker on the start is left out of the match"),
	         Bench.CheckAllowsPlay());
	TestFalse(TEXT("The pathing overlay leaves the start clear while that bunker is absent"),
	          OverlayBlocksAt(*Bench.Map, Bench.Terrain, Bench.Catalog, FirstStart));
	Bench.Map->RemoveObject(FirstBunker);
	TestTrue(TEXT("Freeing a building slot makes the bunker on the start appear in the match"), Bench.WillAppear(ExtraBunker));
	TestFalse(TEXT("Check prevents play when the bunker will stand where the starting base goes"), Bench.CheckAllowsPlay());
	TestTrue(TEXT("The pathing overlay blocks the start when the bunker will appear there"),
	         OverlayBlocksAt(*Bench.Map, Bench.Terrain, Bench.Catalog, FirstStart));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31ObjectsOmittedTankLeavesArrivalClearTest,
	"RTS.WorldBuilder.Attack31.ObjectsOmittedTankLeavesArrivalClear", WorldBuilderAttack31ObjectsPrivate::Flags)

bool FWorldBuilderAttack31ObjectsOmittedTankLeavesArrivalClearTest::RunTest(const FString&)
{
	using namespace WorldBuilderAttack31ObjectsPrivate;
	const FStartBench Bench(TankId, EWorldBuilderCategory::Tanks);
	const int32 FirstTank = Bench.FillSlotsAwayFromStarts(WorldBuilderOwnedObjects::MaxUnits);
	const int32 ExtraTank = Bench.Place(FirstStart);
	TestFalse(TEXT("The tank at the arrival point stays out of the match while every unit slot is filled"), Bench.WillAppear(ExtraTank));
	TestTrue(TEXT("Check lets the match begin when no tank will occupy the arrival point"), Bench.CheckAllowsPlay());
	Bench.Map->RemoveObject(FirstTank);
	TestTrue(TEXT("Freeing a unit slot makes the tank at the arrival point appear in the match"), Bench.WillAppear(ExtraTank));
	TestFalse(TEXT("Check prevents play once a tank will occupy the arrival point"), Bench.CheckAllowsPlay());
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FWorldBuilderAttack31ObjectsContinueWallTiltedOnTwoAxesTest,
	"RTS.WorldBuilder.Attack31.ObjectsContinueWallTiltedOnTwoAxes", WorldBuilderAttack31ObjectsPrivate::Flags)

bool FWorldBuilderAttack31ObjectsContinueWallTiltedOnTwoAxesTest::RunTest(const FString&)
{
	constexpr double HalfLengthCm = 300.0;
	constexpr double HalfWidthCm = 35.0;
	constexpr double WallHeightCm = 200.0;
	constexpr double JoinToleranceCm = 10.0;
	constexpr float TiltDegrees = 35.f;
	FWorldBuilderCatalogEntry Entry;
	Entry.Category = EWorldBuilderCategory::Walls;
	Entry.bCanScale = true;
	const FBox Bounds(FVector(-HalfWidthCm, -HalfLengthCm, 0.0), FVector(HalfWidthCm, HalfLengthCm, WallHeightCm));
	FWorldBuilderObject Wall;
	Wall.Pitch = TiltDegrees;
	Wall.Roll = TiltDegrees;
	const FWorldBuilderRowKind Kind = WorldBuilderRows::Describe(Entry, Bounds, Wall.Scale, Wall.Yaw);
	const TArray<FVector2D> Ends = WorldBuilderRows::GetEnds(Kind, Wall.Position, Wall.Yaw, Wall.Pitch, Wall.Roll);
	const FRotator Rotation = Wall.GetRotation();
	for (const double LocalEnd : {-HalfLengthCm, HalfLengthCm})
	{
		const FVector2D ShownEnd = Wall.Position + FVector2D(Rotation.RotateVector(FVector(0.0, LocalEnd, 0.0)));
		TestTrue(TEXT("A continuation of a wall tilted on both axes can snap to its visible end on the map"),
		         Ends.ContainsByPredicate([&ShownEnd](const FVector2D& SnapEnd)
		{
			return FVector2D::Distance(SnapEnd, ShownEnd) <= JoinToleranceCm;
		}));
	}
	return true;
}

#endif
