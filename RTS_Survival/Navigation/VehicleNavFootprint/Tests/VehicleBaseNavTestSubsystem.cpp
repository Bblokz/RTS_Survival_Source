// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "VehicleBaseNavTestSubsystem.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
#include "EngineUtils.h"
#include "Components/PostProcessComponent.h"
#include "RTS_Survival/FOWSystem/FowManager/FowManager.h"
#include "UnrealClient.h"
#include "ContentStreaming.h"
#include "ShaderCompiler.h"
#include "Misc/Paths.h"
#include "AssetRegistry/AssetData.h"
#include "AssetRegistry/IAssetRegistry.h"
#include "Engine/Blueprint.h"
#include "Engine/StaticMesh.h"
#include "Misc/PackageName.h"
#include "LandscapeProxy.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "NavAreas/NavArea_Default.h"
#include "NavMesh/RecastNavMesh.h"
#include "Components/SkeletalMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextRenderComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMeshSocket.h"
#include "Kismet/GameplayStatics.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "NavFilters/NavigationQueryFilter.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansion.h"
#include "RTS_Survival/Buildings/BuildingExpansion/BuildingExpansionEnums.h"
#include "RTS_Survival/Buildings/BuildingExpansion/Interface/BuildingExpansionOwner.h"
#include "RTS_Survival/GameUI/MainGameUI.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingMenuManager.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainerComponent.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainerComponent/TrainingQueueItem/QueueItem.h"
#include "RTS_Survival/GameUI/TrainingUI/TrainingOptions/TrainingOptions.h"
#include "RTS_Survival/Interfaces/Commands.h"
#include "RTS_Survival/Navigation/NavQueryFilterSettings/RTSNavQueryFilterSettings.h"
#include "RTS_Survival/Navigation/RTSNavAgents/ERTSNavAgents.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintComponent.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintSubsystem.h"
#include "RTS_Survival/Player/CPPController.h"
#include "RTS_Survival/Player/AsyncRTSAssetsSpawner/RTSAsyncSpawner.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/PauseGame/PauseGameOptions.h"
#include "RTS_Survival/Player/PlayerResourceManager/PlayerResourceManager.h"
#include "RTS_Survival/Player/StartGameControl/PlayerStartGameControl.h"
#include "RTS_Survival/RTSComponents/AbilityComponents/GrenadeComponent/Tests/GrenadeTestHelpers.h"
#include "RTS_Survival/Resources/ResourceDropOff/ResourceDropOff.h"
#include "RTS_Survival/Resources/Harvester/Harvester.h"
#include "RTS_Survival/Resources/Harvester/HarvesterStatus/HarvesterStatus.h"
#include "RTS_Survival/Resources/ResourceTypes/ResourceTypes.h"
#include "RTS_Survival/Resources/UnloadStation/ResourceUnloadStation.h"
#include "RTS_Survival/Units/Enums/Enum_UnitType.h"
#include "RTS_Survival/Units/Tanks/TankMaster.h"
#include "RTS_Survival/Units/Tanks/AITankMaster.h"
#include "RTS_Survival/Units/Tanks/TrackedTank/PathFollowingComponent/TrackPathFollowingComponent.h"
#include "RTS_Survival/Units/Tanks/VehicleAvoidance/RTSVehicleAvoidanceTypes.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicle.h"
#include "RTS_Survival/Units/Tanks/WheeledTank/BaseTruck/NomadicVehicleNavFootprint.h"
#include "RTS_Survival/Utils/RTS_Statics/RTS_Statics.h"
#include "RTS_Survival/Utils/UnitSpawning/RTSUnitOwnerSpawning.h"

DEFINE_LOG_CATEGORY_STATIC(LogRTSVehicleBaseNav, Log, All);

namespace VehicleBaseNavTestPrivate
{
	const TCHAR* const LocationSwitch = TEXT("VehicleBaseNavAt=");
	constexpr float StartDelaySeconds = 4.f;
	// Real seconds: let the camera settle on the HQ truck's preview, then shoot and let the shot write.
	constexpr float PreviewMarkerShotDelaySeconds = 3.f;
	// -VehicleBaseNavPreviewShotOnly: stop after the preview marker screenshot.
	const TCHAR* const PreviewShotOnlySwitch = TEXT("VehicleBaseNavPreviewShotOnly");
	// After the shot the preview turns by this much, so the rendered check also covers a rotated pose.
	// The shot follows the shader and texture flush by this much, the turn the shot, the checks the turn.
	constexpr float PreviewShotAfterFlushSeconds = 1.f;
	constexpr float PreviewMarkerRotateAfterShotSeconds = 1.f;
	constexpr float PreviewMarkerCheckAfterShotSeconds = 2.f;
	constexpr float PreviewShotStreamingSeconds = 5.f;
	constexpr float RotatedPreviewYawOffset = 90.f;
	constexpr float TrainingHalfLength = 300.f;
	constexpr int32 TrainingEdgeAndFillCount = 5;
	constexpr float MaxRenderedMarkerOffset = 5.f;
	constexpr float MaxRenderedMarkerYawError = 1.f;
	// Marker roots float this high above the ground under them (FNomadicPreviewBuildingMarkers' height).
	constexpr float RenderedMarkerHeightAboveGround = 45.f;
	constexpr float MaxRenderedMarkerHeightError = 10.f;
	constexpr float RenderedMarkerGroundTraceHalfHeight = 2000.f;
	// Real seconds.
	constexpr float TruckSpawnTimeoutSeconds = 40.f;
	constexpr float DeployTimeoutSeconds = 60.f;
	constexpr float FastForwardDelaySeconds = 1.f;
	constexpr float BxpLoadTimeoutSeconds = 30.f;
	constexpr float ExpansionsBuiltTimeoutSeconds = 150.f;
	// Speeds up deploys and construction; the drive itself runs at normal speed.
	constexpr float SetupTimeDilation = 10.f;
	// Game seconds.
	constexpr float NavRebuildSeconds = 4.f;
	constexpr float FleetSettleSeconds = 3.f;
	constexpr float FleetFootprintTimeoutSeconds = 15.f;
	constexpr float FactoryDeployAfterOrdersSeconds = 4.f;
	constexpr float FleetTimeoutSeconds = 170.f;
	// Trains fast: the test is about leaving the building, not about the queue.
	constexpr int32 TestTrainingSeconds = 5;
	constexpr int32 TestResourceAmount = 1000000;
	constexpr uint8 PlayerIndex = 1;
	constexpr int32 HqSocketSlotIndex = 0;

	const TCHAR* const BreakthroughHqClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/BaseAndNomadic/ChildBlueprints/BreakthroughHQ/"
		"Ger_HQ_Truck_Breakthrough.Ger_HQ_Truck_Breakthrough_C");
	const TCHAR* const Flak88PitClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerPits/"
		"Ger_BXP_GerPit_Flak88.Ger_BXP_GerPit_Flak88_C");
	const TCHAR* const Flak88BunkerClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Buildings/BuildingExpansions/GerBxps/Bunkers/Flak88Bunker/"
		"Ger_BXP_Flak88Bunker.Ger_BXP_Flak88Bunker_C");
	const TCHAR* const FleetClassPaths[] = {
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer38T/"
			"Ger_Vehicle_Panzer38T.Ger_Vehicle_Panzer38T_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Medium/PanzerIV/"
			"Ger_Vehicle_PanzerIV_H.Ger_Vehicle_PanzerIV_H_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/Tiger/"
			"Ger_Vehicle_TigerH1.Ger_Vehicle_TigerH1_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/PanzerII/"
			"Ger_Vehicle_PanzerII_F.Ger_Vehicle_PanzerII_F_C"),
		TEXT("/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Heavy/PantherG/"
			"Ger_Vehicle_PantherG.Ger_Vehicle_PantherG_C"),
	};

	// Base layout around the anchor, in centimetres: two rows of buildings with gaps a tank fits through.
	constexpr float BuildingSpacing = 4500.f;
	const FVector2D HqOffset(0.f, 0.f);
	const FVector2D BreakthroughOffset(0.f, BuildingSpacing);
	const FVector2D RefineryOffset(-BuildingSpacing, 0.f);
	const FVector2D BarracksOffset(-BuildingSpacing, BuildingSpacing);
	const FVector2D FactoryOffset(BuildingSpacing, BuildingSpacing * 0.5f);
	const FVector2D PitOffset(BuildingSpacing * 0.5f, -BuildingSpacing * 0.5f);
	const FVector2D BunkerOffset(-BuildingSpacing * 0.5f, BuildingSpacing * 0.5f);
	// South-east of the HQ, clear of the Flak 88 pit; its bucket elevator bay faces the open ground.
	const FVector2D MetalDepotOffset(BuildingSpacing, -BuildingSpacing * 0.7f);
	// The preview marker shot: open ground south-west of the HQ, opposite the Flak 88 pit.
	const FVector2D PreviewShotOffsetFromHq(-BuildingSpacing * 0.5f, -BuildingSpacing * 0.5f);

	// Fleet routes cross the whole base; every route carries two vehicles side by side.
	constexpr float RouteHalfLengthX = 8500.f;
	constexpr float RouteMinY = -6000.f;
	constexpr float RouteMaxY = 8500.f;
	constexpr float PairSideOffset = 450.f;
	constexpr float PairBackOffset = 900.f;
	struct FRoute
	{
		FVector2D Start;
		FVector2D Goal;
	};
	const FRoute Routes[] = {
		{{-RouteHalfLengthX, -1000.f}, {RouteHalfLengthX, -1000.f}},
		{{-RouteHalfLengthX, 2250.f}, {RouteHalfLengthX, 2250.f}},
		{{-RouteHalfLengthX, 5500.f}, {RouteHalfLengthX, 5500.f}},
		{{RouteHalfLengthX, 1000.f}, {-RouteHalfLengthX, 1000.f}},
		{{RouteHalfLengthX, 4000.f}, {-RouteHalfLengthX, 4000.f}},
		{{-2250.f, RouteMinY}, {-2250.f, RouteMaxY}},
		{{0.f, RouteMinY}, {0.f, RouteMaxY}},
		{{2250.f, RouteMinY}, {2250.f, RouteMaxY}},
		{{-BuildingSpacing, RouteMaxY}, {-BuildingSpacing, RouteMinY}},
	};

	// The open area must hold every route end with room to spare.
	constexpr float AreaMargin = 1000.f;
	constexpr float AreaSearchRadius = 60000.f;
	constexpr float AreaSearchStep = 3000.f;
	constexpr float AreaSampleStep = 1000.f;
	constexpr float AreaMaxHeightDifference = 400.f;
	constexpr float AreaTraceHalfHeight = 50000.f;
	constexpr float AreaClearanceHeight = 450.f;
	constexpr float AreaClearanceRadius = 400.f;
	constexpr float AreaNavTolerance = 60.f;
	const FVector AreaNavExtent(200.f, 200.f, 600.f);
	const FVector GoalNavExtent(600.f, 600.f, 3000.f);

	// Static path checks.
	constexpr float PathSampleStep = 50.f;
	// Sample spheres sit this high above the navmesh: buildings, not the ground, must be clear.
	constexpr float PathSampleHeight = 100.f;
	const FVector RouteProjectExtent(400.f, 400.f, 1000.f);
	// A footprint piece is blocked when nothing walkable lies this close to its centre.
	const FVector BlockedProbeExtent(20.f, 20.f, 400.f);
	constexpr float MinProbePieceArea = 40000.f;
	const FVector SpawnProjectExtent(150.f, 150.f, 600.f);
	const FVector DropOffProjectExtent(300.f, 300.f, 800.f);
	constexpr float MaxDropOffPathEndDistance = 300.f;
	// Unload bays: harvesters are light or medium vehicles. Samples run along the bay's centre line from the grab point
	// (under the docked hopper) to past the approach point; each must be on the navmesh at the default area cost.
	const ERTSNavAgents HarvesterAgents[] = {ERTSNavAgents::LightTank, ERTSNavAgents::MediumTank};
	constexpr float BaySampleStep = 100.f;
	constexpr float BaySampleBeyondApproach = 200.f;

	// The hull oracle: a box from just above the tracks to the top of the hull.
	constexpr float HullBoxCenterAboveBottom = 150.f;
	constexpr float HullBoxHalfHeight = 100.f;
	// Shrinks tested, largest first; a hull still overlapping when shrunk this much was that deep inside.
	constexpr float ClipDepthLevels[] = {120.f, 80.f, 40.f, 0.f};
	constexpr float MinShrunkHalfSize = 20.f;
	// Hulls brush walls by a few centimetres when they corner; this deep inside a building they drove through it.
	constexpr float ClipFailDepth = 40.f;
	constexpr float GoalTolerance = 600.f;
	constexpr float MinArrivalFraction = 0.75f;

	// A trained unit is matched to the trainer whose spawn point is this close.
	constexpr float TrainedUnitMatchDistance = 2500.f;
	constexpr float TrainedUnitMinDistanceFromSpawn = 500.f;
	// Settled at the rally point: then it is sent out of the base.
	constexpr float TrainedUnitSendOutAfterSeconds = 8.f;
	const FVector OnOwnNavMeshExtent(30.f, 30.f, 400.f);

	// Every expansion Blueprint under this folder must have a footprint.
	const TCHAR* const ExpansionBlueprintFolder = TEXT("/Game/RTS_Survival/Blueprints");
	const TCHAR* const BuildingExpansionClassPath = TEXT("/Script/RTS_Survival.BuildingExpansion");
	// A mesh this small on the ground (a sign post) needs no footprint.
	constexpr double MinMeshGroundArea = 10000.0;
	// Below this share of its bounds the footprint is listed: part of the building may be open to vehicles.
	constexpr double LowFootprintCoverage = 0.3;

	// Harvest loop: fields outside the base, each nearest to the building whose crane its harvester should use.
	const TCHAR* const HarvesterClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/GroundVehicles/TrackBasedVehicle/Ger_Light/Panzer1/"
		"Ger_Harvester_Panzer1.Ger_Harvester_Panzer1_C");
	const TCHAR* const RadixiteFieldClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Resources/ChildBps/Radixite/"
		"Resource_Radixite_Crystal_NoDecal.Resource_Radixite_Crystal_NoDecal_C");
	const TCHAR* const MetalFieldClassPath = TEXT(
		"/Game/RTS_Survival/Blueprints/Resources/ChildBps/Metal/Resource_Metal_Barrels.Resource_Metal_Barrels_C");
	// Two HQ fields south of the HQ (one harvester per HQ bay), one west of the refinery, one past the metal depot.
	const FVector2D HqFieldOffsets[] = {{-1200.f, -6000.f}, {1200.f, -6000.f}};
	const FVector2D RefineryFieldOffset(-8000.f, -1500.f);
	const FVector2D MetalDepotFieldOffset(8000.f, -4500.f);
	// The harvester starts this far from its field, towards the base.
	constexpr float HarvesterStartFromField = 900.f;
	// Harvesting and the ~37 s crane unloads run faster; driving stays smooth at this dilation.
	constexpr float HarvestLoopTimeDilation = 2.f;
	// Game seconds.
	constexpr float HarvestLoopSettleSeconds = 2.f;
	constexpr float HarvestLoopTimeoutSeconds = 600.f;
	constexpr int32 RequiredCraneUnloads = 2;
	// Leaving the bay the hull still overlaps the crane building; the oracle skips it this close to the dock.
	constexpr float BayLeaveExcuseDistance = 700.f;

	// Placement preview markers: the exit arrow is drawn from the spawn socket of the building mesh asset; after the
	// deploy the live socket must be this close (2D, cm) and the arrow must point towards the rally point.
	constexpr float MaxPreviewSpawnOffset = 50.f;
	constexpr float MinPreviewExitDirectionDot = 0.98f;
	// Spawn and rally point closer than this give no direction to compare.
	constexpr float MinPreviewExitCompareLength = 100.f;
	// A docked hull may reach this far past the purple area (the area is sized for a medium harvester).
	constexpr float MaxDockedHullOverhang = 75.f;
	// Overhang reported when no preview area holds the point at all.
	constexpr float OutsideEveryAreaOverhang = 100000.f;

	// Real seconds; the pack-up runs at the setup time dilation.
	constexpr float HqPackUpTimeoutSeconds = 60.f;
	// A probe this close to a building still standing may be blocked by that building: skipped.
	constexpr float PackUpProbeClearance = 450.f;

	bool GetIsNearPiece(const FVector2D& Point, const FRTSNavFootprintPiece& Piece, const float Clearance)
	{
		if (RTSVehicleNavFootprintGeometry::GetIsPointInsideConvexPolygon(Piece.Polygon, Point))
		{
			return true;
		}
		const int32 PointCount = Piece.Polygon.Num();
		for (int32 PointIndex = 0; PointIndex < PointCount; ++PointIndex)
		{
			const FVector2D& Start = Piece.Polygon[PointIndex];
			const FVector2D& End = Piece.Polygon[(PointIndex + 1) % PointCount];
			if (FVector2D::Distance(FMath::ClosestPointOnSegment2D(Point, Start, End), Point) < Clearance)
			{
				return true;
			}
		}
		return false;
	}

	bool GetIsNearAnyPiece(const FVector2D& Point, const TArray<FRTSNavFootprintPiece>& Pieces, const float Clearance)
	{
		return Pieces.ContainsByPredicate([&Point, Clearance](const FRTSNavFootprintPiece& Piece)
		{
			return GetIsNearPiece(Point, Piece, Clearance);
		});
	}

	FName GetAgentName(const ERTSNavAgents Agent)
	{
		switch (Agent)
		{
		case ERTSNavAgents::LightTank:
			return TEXT("LightTank");
		case ERTSNavAgents::MediumTank:
			return TEXT("MediumTank");
		case ERTSNavAgents::HeavyTank:
			return TEXT("HeavyTank");
		default:
			return TEXT("Character");
		}
	}

	const ERTSNavAgents VehicleAgents[] = {ERTSNavAgents::LightTank, ERTSNavAgents::MediumTank,
	                                       ERTSNavAgents::HeavyTank};
}

bool UVehicleBaseNavTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	const UWorld* OuterWorld = Cast<UWorld>(Outer);
	if (not IsValid(OuterWorld) || not OuterWorld->IsGameWorld())
	{
		return false;
	}
	return FParse::Param(FCommandLine::Get(), TEXT("VehicleBaseNavValidate"));
}

TStatId UVehicleBaseNavTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleBaseNavTestSubsystem, STATGROUP_Tickables);
}

void UVehicleBaseNavTestSubsystem::Tick(const float DeltaTime)
{
	const UWorld* World = GetWorld();
	if (not IsValid(World) || not World->HasBegunPlay())
	{
		return;
	}
	switch (M_Stage)
	{
	case EVehicleBaseNavTestStage::WaitingForStart:
		TickWaitingForStart();
		return;
	case EVehicleBaseNavTestStage::WaitingForTrucks:
		TickWaitingForTrucks();
		return;
	case EVehicleBaseNavTestStage::PreviewMarkerShot:
		TickPreviewMarkerShot();
		return;
	case EVehicleBaseNavTestStage::WaitingForDeploy:
		TickWaitingForDeploy();
		return;
	case EVehicleBaseNavTestStage::WaitingForSocketBxpLoaded:
		TickWaitingForSocketBxpLoaded();
		return;
	case EVehicleBaseNavTestStage::WaitingForExpansionsBuilt:
		TickWaitingForExpansionsBuilt();
		return;
	case EVehicleBaseNavTestStage::WaitingForNavRebuild:
		TickWaitingForNavRebuild();
		return;
	case EVehicleBaseNavTestStage::WaitingForFleetReady:
		TickWaitingForFleetReady();
		return;
	case EVehicleBaseNavTestStage::FleetDriving:
		TickFleetDriving(DeltaTime);
		return;
	case EVehicleBaseNavTestStage::HarvestLoop:
		TickHarvestLoop();
		return;
	case EVehicleBaseNavTestStage::WaitingForHqPackUp:
		TickWaitingForHqPackUp();
		return;
	case EVehicleBaseNavTestStage::Finished:
		return;
	}
}

// ---------------------------------------------------------------------------------------------------------------
// Base setup
// ---------------------------------------------------------------------------------------------------------------

void UVehicleBaseNavTestSubsystem::TickWaitingForStart()
{
	using namespace VehicleBaseNavTestPrivate;
	if (not StartGameAndGetIsReady())
	{
		return;
	}
	if (M_BootSeconds < 0.f)
	{
		M_BootSeconds = GetNow();
		return;
	}
	if (GetNow() - M_BootSeconds < StartDelaySeconds)
	{
		return;
	}
	if (not FindTestArea(M_Anchor))
	{
		FailAndFinish(TEXT("open_test_area_found"));
		return;
	}
	UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV START anchor=%s"), *M_Anchor.ToCompactString());
	GivePlayerResources();
	SpawnTrucks();
	EnterStage(EVehicleBaseNavTestStage::WaitingForTrucks);
}

bool UVehicleBaseNavTestSubsystem::FindTestArea(FVector& OutAnchor) const
{
	using namespace VehicleBaseNavTestPrivate;
	UWorld* World = GetWorld();
	FVector SearchOrigin;
	if (not IsValid(World) || not FGrenadeTestHelpers::FindTestSpot(*World, LocationSwitch, SearchOrigin))
	{
		return false;
	}
	TArray<FVector2D> Candidates;
	for (float OffsetX = -AreaSearchRadius; OffsetX <= AreaSearchRadius; OffsetX += AreaSearchStep)
	{
		for (float OffsetY = -AreaSearchRadius; OffsetY <= AreaSearchRadius; OffsetY += AreaSearchStep)
		{
			Candidates.Add(FVector2D(SearchOrigin) + FVector2D(OffsetX, OffsetY));
		}
	}
	const FVector2D Origin2D(SearchOrigin);
	Candidates.Sort([Origin2D](const FVector2D& Left, const FVector2D& Right)
	{
		return FVector2D::DistSquared(Left, Origin2D) < FVector2D::DistSquared(Right, Origin2D);
	});
	for (const FVector2D& Candidate : Candidates)
	{
		if (GetIsOpenTestArea(Candidate, OutAnchor))
		{
			return true;
		}
	}
	return false;
}

bool UVehicleBaseNavTestSubsystem::GetIsOpenTestArea(const FVector2D& Candidate, FVector& OutAnchor) const
{
	using namespace VehicleBaseNavTestPrivate;
	float AnchorGroundZ = 0.f;
	if (not GetOpenGroundZ(Candidate, AnchorGroundZ))
	{
		return false;
	}
	const float MinX = -RouteHalfLengthX - AreaMargin;
	const float MaxX = RouteHalfLengthX + AreaMargin;
	const float MinY = RouteMinY - AreaMargin;
	const float MaxY = RouteMaxY + AreaMargin;
	for (float OffsetX = MinX; OffsetX <= MaxX; OffsetX += AreaSampleStep)
	{
		for (float OffsetY = MinY; OffsetY <= MaxY; OffsetY += AreaSampleStep)
		{
			float GroundZ = 0.f;
			if (not GetOpenGroundZ(Candidate + FVector2D(OffsetX, OffsetY), GroundZ)
				|| FMath::Abs(GroundZ - AnchorGroundZ) > AreaMaxHeightDifference)
			{
				return false;
			}
		}
	}
	OutAnchor = FVector(Candidate, AnchorGroundZ);
	return true;
}

bool UVehicleBaseNavTestSubsystem::GetOpenGroundZ(const FVector2D& Location, float& OutGroundZ) const
{
	using namespace VehicleBaseNavTestPrivate;
	UWorld* World = GetWorld();
	FHitResult GroundHit;
	const FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(VehicleBaseNavGround), false);
	if (not World->LineTraceSingleByChannel(GroundHit, FVector(Location, AreaTraceHalfHeight),
	                                        FVector(Location, -AreaTraceHalfHeight), ECC_Visibility, TraceParams)
		|| not IsValid(Cast<ALandscapeProxy>(GroundHit.GetActor())))
	{
		return false;
	}
	OutGroundZ = GroundHit.ImpactPoint.Z;
	FVector OnNavMesh = GroundHit.ImpactPoint;
	if (not FGrenadeTestHelpers::ProjectOntoNavMesh(*World, OnNavMesh, AreaNavExtent)
		|| FVector::DistSquared2D(OnNavMesh, GroundHit.ImpactPoint) > FMath::Square(AreaNavTolerance))
	{
		return false;
	}
	// Nothing but the ground may stand there: no buildings, trees, rocks or units.
	TArray<FOverlapResult> Overlaps;
	FCollisionObjectQueryParams ObjectTypes;
	ObjectTypes.AddObjectTypesToQuery(ECC_WorldStatic);
	ObjectTypes.AddObjectTypesToQuery(ECC_WorldDynamic);
	ObjectTypes.AddObjectTypesToQuery(ECC_PhysicsBody);
	ObjectTypes.AddObjectTypesToQuery(ECC_Vehicle);
	ObjectTypes.AddObjectTypesToQuery(ECC_Destructible);
	ObjectTypes.AddObjectTypesToQuery(COLLISION_OBJ_PLAYER);
	ObjectTypes.AddObjectTypesToQuery(COLLISION_OBJ_ENEMY);
	World->OverlapMultiByObjectType(Overlaps, GroundHit.ImpactPoint + FVector(0.f, 0.f, AreaClearanceHeight),
	                                FQuat::Identity, ObjectTypes, FCollisionShape::MakeSphere(AreaClearanceRadius));
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (not IsValid(Cast<ALandscapeProxy>(Overlap.GetActor())))
		{
			return false;
		}
	}
	return true;
}

FVector UVehicleBaseNavTestSubsystem::GetGroundPoint(const FVector2D& OffsetFromAnchor) const
{
	using namespace VehicleBaseNavTestPrivate;
	const FVector2D Location = FVector2D(M_Anchor) + OffsetFromAnchor;
	float GroundZ = M_Anchor.Z;
	FHitResult GroundHit;
	const FCollisionQueryParams TraceParams(SCENE_QUERY_STAT(VehicleBaseNavGroundPoint), false);
	if (GetWorld()->LineTraceSingleByChannel(GroundHit, FVector(Location, M_Anchor.Z + AreaTraceHalfHeight),
	                                         FVector(Location, M_Anchor.Z - AreaTraceHalfHeight),
	                                         COLLISION_TRACE_LANDSCAPE, TraceParams))
	{
		GroundZ = GroundHit.ImpactPoint.Z;
	}
	return FVector(Location, GroundZ);
}

void UVehicleBaseNavTestSubsystem::SpawnTrucks()
{
	using namespace VehicleBaseNavTestPrivate;
	RequestNomadicSpawn(static_cast<uint8>(ENomadicSubtype::Nomadic_GerHq), HqOffset, 0.f, TEXT("hq"));
	RequestNomadicSpawn(static_cast<uint8>(ENomadicSubtype::Nomadic_GerRefinery), RefineryOffset, 90.f,
	                    TEXT("refinery"));
	RequestNomadicSpawn(static_cast<uint8>(ENomadicSubtype::Nomadic_GerBarracks), BarracksOffset, 0.f,
	                    TEXT("barracks"));
	RequestNomadicSpawn(static_cast<uint8>(ENomadicSubtype::Nomadic_GerMedTankFactory), FactoryOffset, 0.f,
	                    TEXT("factory"));
	RequestNomadicSpawn(static_cast<uint8>(ENomadicSubtype::Nomadic_GerMetalVault), MetalDepotOffset, 0.f,
	                    TEXT("metal_depot"));
	SpawnNomadicFromClass(BreakthroughHqClassPath, BreakthroughOffset, 45.f, TEXT("breakthrough_hq"));
}

void UVehicleBaseNavTestSubsystem::RequestNomadicSpawn(const uint8 NomadicSubtype, const FVector2D& Offset,
                                                       const float Yaw, const FString& Label)
{
	ARTSAsyncSpawner* Spawner = FRTS_Statics::GetAsyncSpawner(this);
	if (not IsValid(Spawner))
	{
		Check(false, TEXT("async_spawner_found"), Label);
		return;
	}
	const int32 SpawnIndex = M_Nomadics.Num();
	M_Nomadics.Add(nullptr);
	M_NomadicLabels.Add(Label);
	M_PreviewMarkers.AddDefaulted();
	TWeakObjectPtr<UVehicleBaseNavTestSubsystem> WeakThis(this);
	const bool bRequested = Spawner->AsyncSpawnOptionAtLocation(
		FTrainingOption(EAllUnitType::UNType_Nomadic, NomadicSubtype),
		GetGroundPoint(Offset),
		this,
		SpawnIndex,
		[WeakThis](const FTrainingOption&, AActor* SpawnedActor, const int32 SpawnId)
		{
			if (not WeakThis.IsValid() || not WeakThis->M_Nomadics.IsValidIndex(SpawnId))
			{
				return;
			}
			WeakThis->M_Nomadics[SpawnId] = Cast<ANomadicVehicle>(SpawnedActor);
		},
		FRotator(0.f, Yaw, 0.f));
	Check(bRequested, TEXT("truck_spawn_requested"), Label);
}

void UVehicleBaseNavTestSubsystem::SpawnNomadicFromClass(const TCHAR* ClassPath, const FVector2D& Offset,
                                                         const float Yaw, const FString& Label)
{
	using namespace VehicleBaseNavTestPrivate;
	ANomadicVehicle* Nomadic = Cast<ANomadicVehicle>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		*GetWorld(), ClassPath, FTransform(FRotator(0.f, Yaw, 0.f), GetGroundPoint(Offset)), PlayerIndex));
	Check(IsValid(Nomadic), TEXT("truck_spawned_from_class"), Label);
	M_Nomadics.Add(Nomadic);
	M_NomadicLabels.Add(Label);
	M_PreviewMarkers.AddDefaulted();
}

void UVehicleBaseNavTestSubsystem::TickWaitingForTrucks()
{
	using namespace VehicleBaseNavTestPrivate;
	int32 SpawnedCount = 0;
	for (const TWeakObjectPtr<ANomadicVehicle>& Nomadic : M_Nomadics)
	{
		SpawnedCount += Nomadic.IsValid() ? 1 : 0;
	}
	if (SpawnedCount < M_Nomadics.Num())
	{
		if (GetStageElapsed() > TruckSpawnTimeoutSeconds)
		{
			FailAndFinish(TEXT("trucks_spawned"), FString::Printf(TEXT("%d/%d"), SpawnedCount, M_Nomadics.Num()));
		}
		return;
	}
	Check(true, TEXT("trucks_spawned"), FString::Printf(TEXT("%d"), SpawnedCount));
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		if (M_NomadicLabels[NomadicIndex] == TEXT("hq"))
		{
			M_Hq = M_Nomadics[NomadicIndex];
		}
		if (M_NomadicLabels[NomadicIndex] == TEXT("factory"))
		{
			M_Factory = M_Nomadics[NomadicIndex];
		}
	}
	EnterStage(EVehicleBaseNavTestStage::PreviewMarkerShot);
}

void UVehicleBaseNavTestSubsystem::TickPreviewMarkerShot()
{
	using namespace VehicleBaseNavTestPrivate;
	ACPPController* Controller = GetPlayerController();
	ANomadicVehicle* Hq = M_Hq.Get();
	ACPPConstructionPreview* Preview = IsValid(Controller) ? Controller->CPPConstructionPreviewRef : nullptr;
	if (not IsValid(Hq) || not IsValid(Preview))
	{
		Check(false, TEXT("preview_marker_shot_setup"), TEXT("hq or construction preview missing"));
		UGameplayStatics::SetGlobalTimeDilation(this, SetupTimeDilation);
		EnterStage(EVehicleBaseNavTestStage::WaitingForDeploy);
		return;
	}
	// Open ground beside the HQ truck, clear of every truck and BXP spot: a truck under the preview fails its slope
	// traces, which would leave the shot showing a rejected placement.
	const FVector PreviewSpot = Hq->GetActorLocation() + FVector(PreviewShotOffsetFromHq, 0.f);
	if (not bM_StageActionDone)
	{
		bM_StageActionDone = true;
		FNomadicPreviewAttachments::AddBuildingMarkers(*Hq, M_PreviewShotAttachments);
		Preview->StartNomadicPreview(Hq->GetPreviewMesh(), {}, false, M_PreviewShotAttachments);
		Preview->MapTest_SetPreviewYaw(Hq->GetActorRotation().Yaw);
		Controller->FocusCameraOnLocation(PreviewSpot);
		// The fog post process blacks out ground the trucks have not revealed yet.
		SetFogDarkeningEnabled(false);
	}
	// Headless there is no cursor: the preview's own tick places it, its markers and its panel on the truck's spot.
	Preview->MapTest_SetFixedCursorLocation(PreviewSpot);
	const float Elapsed = GetStageElapsed();
	if (M_PreviewShotPreparedAt < 0.f && Elapsed > PreviewMarkerShotDelaySeconds)
	{
		// A frame drawn while a material compiles or a texture streams in shows grey ground and default materials.
		if (GShaderCompilingManager != nullptr)
		{
			GShaderCompilingManager->FinishAllCompilation();
		}
		IStreamingManager::Get().StreamAllResources(PreviewShotStreamingSeconds);
		M_PreviewShotPreparedAt = Elapsed;
		// The truck may still have been settling when the stage began: frame its current spot for the shot.
		Controller->FocusCameraOnLocation(PreviewSpot);
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV preview_marker_shot_framing hq=%s preview=%s"),
		       *PreviewSpot.ToString(), *Preview->GetActorLocation().ToString());
	}
	const bool bIsShotDue = M_PreviewShotPreparedAt >= 0.f
		&& Elapsed > M_PreviewShotPreparedAt + PreviewShotAfterFlushSeconds;
	if (not bM_PreviewMarkerShotRequested && bIsShotDue)
	{
		bM_PreviewMarkerShotRequested = true;
		const FString ShotPath = FPaths::ProjectSavedDir() / TEXT("VehicleBaseNavTest/preview_markers_hq.png");
		FScreenshotRequest::RequestScreenshot(ShotPath, true, false);
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV preview_marker_shot %s"), *ShotPath);
	}
	const float RotatedYaw = Hq->GetActorRotation().Yaw + RotatedPreviewYawOffset;
	const float ShotAt = M_PreviewShotPreparedAt + PreviewShotAfterFlushSeconds;
	if (bM_PreviewMarkerShotRequested && not bM_PreviewMarkersRotated
		&& Elapsed > ShotAt + PreviewMarkerRotateAfterShotSeconds)
	{
		bM_PreviewMarkersRotated = true;
		Preview->MapTest_SetPreviewYaw(RotatedYaw);
	}
	if (not bM_PreviewMarkersRotated || Elapsed < ShotAt + PreviewMarkerCheckAfterShotSeconds)
	{
		return;
	}
	CheckRenderedPreviewMarkers(*Preview, RotatedYaw);
	// The markers have no collision: on open ground the preview must stay placeable while they show.
	Check(Preview->MapTest_GetIsValidBuildingLocation(), TEXT("preview_placeable_with_markers_shown"),
	      FString::Printf(TEXT("spot=%s"), *PreviewSpot.ToString()));
	Preview->MapTest_SetFixedCursorLocation(TOptional<FVector>());
	Preview->StopBuildingPreview(false);
	SetFogDarkeningEnabled(true);
	if (FParse::Param(FCommandLine::Get(), PreviewShotOnlySwitch))
	{
		// Visual check of the markers only: skip the base, fleet and harvest suites.
		Finish();
		return;
	}
	UGameplayStatics::SetGlobalTimeDilation(this, SetupTimeDilation);
	EnterStage(EVehicleBaseNavTestStage::WaitingForDeploy);
}

void UVehicleBaseNavTestSubsystem::TickWaitingForDeploy()
{
	using namespace VehicleBaseNavTestPrivate;
	int32 DeployedCount = 0;
	int32 ToDeployCount = 0;
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		CapturePreviewMarkers(NomadicIndex);
	}
	for (const TWeakObjectPtr<ANomadicVehicle>& WeakNomadic : M_Nomadics)
	{
		ANomadicVehicle* Nomadic = WeakNomadic.Get();
		// The factory stays a truck: it deploys on the fleet's routes while they drive.
		if (not IsValid(Nomadic) || Nomadic == M_Factory.Get())
		{
			continue;
		}
		++ToDeployCount;
		DeployedCount += TryDeployNomadic(*Nomadic) ? 1 : 0;
	}
	bM_StageActionDone = true;
	if (DeployedCount == ToDeployCount)
	{
		Check(true, TEXT("base_deployed"), FString::Printf(TEXT("%d"), DeployedCount));
		ClickHqPlatformOption();
		return;
	}
	if (GetStageElapsed() > DeployTimeoutSeconds)
	{
		FailAndFinish(TEXT("base_deployed"), FString::Printf(TEXT("%d/%d"), DeployedCount, ToDeployCount));
	}
}

bool UVehicleBaseNavTestSubsystem::TryDeployNomadic(ANomadicVehicle& Nomadic) const
{
	using namespace VehicleBaseNavTestPrivate;
	if (Nomadic.GetNomadicStatus() == ENomadStatus::Building)
	{
		return true;
	}
	if (Nomadic.GetNomadicStatus() == ENomadStatus::Truck)
	{
		// The convert order of the command card, on the truck's own spot.
		Nomadic.CreateBuildingAtLocation(Nomadic.GetActorLocation(), Nomadic.GetActorRotation(), true);
		return false;
	}
	if (bM_StageActionDone && GetStageElapsed() > FastForwardDelaySeconds)
	{
		// Skips the truck rotation, the truck montage and the deploy animation, which wait on rendering headless.
		Nomadic.ShippingTest_ForceFinishConversionToBuilding();
	}
	return Nomadic.GetNomadicStatus() == ENomadStatus::Building;
}

void UVehicleBaseNavTestSubsystem::ClickHqPlatformOption()
{
	using namespace VehicleBaseNavTestPrivate;
	ANomadicVehicle* Hq = M_Hq.Get();
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Hq) || not IsValid(Controller))
	{
		FailAndFinish(TEXT("hq_and_controller_valid"));
		return;
	}
	const TArray<FBxpOptionData> Options = Hq->GetUnlockedBuildingExpansionTypes();
	const FBxpOptionData* PlatformOption = Options.FindByPredicate([](const FBxpOptionData& Option)
	{
		return Option.ExpansionType == EBuildingExpansionType::BTX_GerHQPlatform;
	});
	Check(PlatformOption != nullptr, TEXT("hq_offers_platform"), FString::Printf(TEXT("options=%d"), Options.Num()));
	if (PlatformOption == nullptr)
	{
		Finish();
		return;
	}
	TScriptInterface<IBuildingExpansionOwner> Owner;
	Owner.SetObject(Hq);
	Owner.SetInterface(static_cast<IBuildingExpansionOwner*>(Hq));
	// What the option button does when the player clicks it for this slot.
	Controller->ExpandBuildingWithBxpAndStartPreview(*PlatformOption, Owner, HqSocketSlotIndex, false);
	EnterStage(EVehicleBaseNavTestStage::WaitingForSocketBxpLoaded);
}

void UVehicleBaseNavTestSubsystem::TickWaitingForSocketBxpLoaded()
{
	using namespace VehicleBaseNavTestPrivate;
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller) || not Controller->MapTest_GetIsBxpWaitingForPlacement())
	{
		if (GetStageElapsed() > BxpLoadTimeoutSeconds)
		{
			FailAndFinish(TEXT("platform_loaded_for_placement"));
		}
		return;
	}
	ANomadicVehicle* Hq = M_Hq.Get();
	const UStaticMeshComponent* AttachMesh = IsValid(Hq) ? Hq->GetAttachToMeshComponent() : nullptr;
	const TArray<UStaticMeshSocket*> FreeSockets = IsValid(Hq)
		                                               ? Hq->GetFreeSocketList(HqSocketSlotIndex)
		                                               : TArray<UStaticMeshSocket*>();
	if (not IsValid(AttachMesh) || FreeSockets.IsEmpty() || FreeSockets[0] == nullptr
		|| not IsValid(Controller->CPPConstructionPreviewRef))
	{
		FailAndFinish(TEXT("found_free_hq_socket"), FString::Printf(TEXT("free=%d"), FreeSockets.Num()));
		return;
	}
	FVector ClickLocation = AttachMesh->GetSocketLocation(FreeSockets[0]->SocketName);
	// The preview tick snaps to the socket under the cursor; headless there is no cursor, so prime it.
	Controller->CPPConstructionPreviewRef->ShippingTest_PrimeBxpPlacementAtLocation(ClickLocation);
	const bool bPlaced = Controller->MapTest_PlaceLoadedBxpAtLocation(ClickLocation);
	Check(bPlaced, TEXT("platform_placed_on_socket"), FreeSockets[0]->SocketName.ToString());
	if (not bPlaced)
	{
		Finish();
		return;
	}
	SpawnFieldDefense(Flak88PitClassPath, PitOffset, 30.f, TEXT("flak88_pit"));
	SpawnFieldDefense(Flak88BunkerClassPath, BunkerOffset, 0.f, TEXT("flak88_bunker"));
	EnterStage(EVehicleBaseNavTestStage::WaitingForExpansionsBuilt);
}

void UVehicleBaseNavTestSubsystem::SpawnFieldDefense(const TCHAR* ClassPath, const FVector2D& Offset,
                                                     const float Yaw, const FString& Label)
{
	using namespace VehicleBaseNavTestPrivate;
	UClass* DefenseClass = LoadClass<ABuildingExpansion>(nullptr, ClassPath);
	const FVector Location = GetGroundPoint(Offset);
	const FRotator Rotation(0.f, Yaw, 0.f);
	ABuildingExpansion* Defense = IsValid(DefenseClass)
		                              ? Cast<ABuildingExpansion>(FRTSUnitOwnerSpawning::SpawnUnitForPlayer(
			                              *GetWorld(), DefenseClass, FTransform(Rotation, Location), PlayerIndex,
			                              ESpawnActorCollisionHandlingMethod::AlwaysSpawn, [](AActor& Actor)
			                              {
				                              if (ABuildingExpansion* Expansion = Cast<ABuildingExpansion>(&Actor))
				                              {
					                              Expansion->PrepareForStandaloneConstruction();
				                              }
			                              }))
		                              : nullptr;
	Check(IsValid(Defense), TEXT("field_defense_spawned"), Label);
	if (not IsValid(Defense))
	{
		return;
	}
	// As the skirmish AI builds its field defences.
	Defense->StartFieldDefenseConstruction(Location, Rotation);
	// A trainer's queue item drives field defense progress; without one the test completes it as the queue would.
	Defense->FinishFieldDefenseConstruction();
	M_Expansions.Add(Defense);
}

void UVehicleBaseNavTestSubsystem::TickWaitingForExpansionsBuilt()
{
	using namespace VehicleBaseNavTestPrivate;
	ANomadicVehicle* Hq = M_Hq.Get();
	ABuildingExpansion* Platform = IsValid(Hq) ? Hq->GetBuildingExpansionAtIndex(HqSocketSlotIndex) : nullptr;
	int32 BuiltCount = IsValid(Platform) && Platform->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built
		                   ? 1
		                   : 0;
	for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : M_Expansions)
	{
		BuiltCount += Expansion.IsValid()
		              && Expansion->GetBuildingExpansionStatus() == EBuildingExpansionStatus::BXS_Built
			              ? 1
			              : 0;
	}
	const int32 ExpectedCount = M_Expansions.Num() + 1;
	if (BuiltCount < ExpectedCount)
	{
		if (GetStageElapsed() > ExpansionsBuiltTimeoutSeconds)
		{
			FString Statuses = FString::Printf(TEXT("platform=%s:%s"), *GetNameSafe(Platform),
			                                   IsValid(Platform)
				                                   ? *UEnum::GetValueAsString(Platform->GetBuildingExpansionStatus())
				                                   : TEXT("-"));
			for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : M_Expansions)
			{
				Statuses += FString::Printf(TEXT(" %s:%s"), *GetNameSafe(Expansion.Get()),
				                            Expansion.IsValid()
					                            ? *UEnum::GetValueAsString(Expansion->GetBuildingExpansionStatus())
					                            : TEXT("-"));
			}
			FailAndFinish(TEXT("expansions_built"),
			              FString::Printf(TEXT("%d/%d %s"), BuiltCount, ExpectedCount, *Statuses));
		}
		return;
	}
	Check(true, TEXT("expansions_built"), FString::Printf(TEXT("%d"), BuiltCount));
	M_Expansions.Add(Platform);
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	CollectObstacles();
	EnterStage(EVehicleBaseNavTestStage::WaitingForNavRebuild);
}

void UVehicleBaseNavTestSubsystem::CollectObstacles()
{
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		if (not IsValid(Nomadic) || Nomadic == M_Factory.Get())
		{
			continue;
		}
		AddObstacle(Nomadic->GetAttachToMeshComponent(), M_NomadicLabels[NomadicIndex]);
	}
	for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : M_Expansions)
	{
		if (Expansion.IsValid())
		{
			AddObstacle(Expansion->GetBuildingMeshComponent(), Expansion->GetName());
		}
	}
}

void UVehicleBaseNavTestSubsystem::AddObstacle(UPrimitiveComponent* Mesh, const FString& Label)
{
	if (not IsValid(Mesh))
	{
		Check(false, TEXT("obstacle_mesh_valid"), Label);
		return;
	}
	FVehicleBaseNavTestObstacle& Obstacle = M_Obstacles.AddDefaulted_GetRef();
	Obstacle.Mesh = Mesh;
	Obstacle.Label = Label;
	UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV obstacle %s mesh=%s at %s extent=%s"), *Label,
	       *GetNameSafe(Mesh), *Mesh->Bounds.Origin.ToCompactString(), *Mesh->Bounds.BoxExtent.ToCompactString());
}

void UVehicleBaseNavTestSubsystem::TickWaitingForNavRebuild()
{
	using namespace VehicleBaseNavTestPrivate;
	if (GetStageGameElapsed() < NavRebuildSeconds)
	{
		return;
	}
	RunStaticChecks();
	SpawnFleet();
	EnterStage(EVehicleBaseNavTestStage::WaitingForFleetReady);
}

// ---------------------------------------------------------------------------------------------------------------
// Static navmesh checks
// ---------------------------------------------------------------------------------------------------------------

void UVehicleBaseNavTestSubsystem::RunStaticChecks()
{
	CheckFootprints();
	CheckRoutePaths();
	CheckTrainingExits();
	CheckDropOffs();
	CheckUnloadBays();
	CheckPreviewMarkers();
	CheckEveryExpansionClassFootprint();
}

void UVehicleBaseNavTestSubsystem::CheckFootprints()
{
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		const ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		if (IsValid(Nomadic) && Nomadic != M_Factory.Get())
		{
			CheckFootprintPiecesBlocked(*Nomadic, M_NomadicLabels[NomadicIndex]);
		}
	}
	for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : M_Expansions)
	{
		if (Expansion.IsValid())
		{
			CheckFootprintPiecesBlocked(*Expansion, Expansion->GetName());
		}
	}
	// The factory is still a truck: a truck blocks nothing.
	const URTSVehicleNavFootprintComponent* FactoryFootprint = M_Factory.IsValid()
		                                                           ? M_Factory->FindComponentByClass<
			                                                           URTSVehicleNavFootprintComponent>()
		                                                           : nullptr;
	Check(not IsValid(FactoryFootprint) || not FactoryFootprint->GetIsFootprintEnabled(),
	      TEXT("truck_has_no_footprint"), TEXT("factory"));
}

void UVehicleBaseNavTestSubsystem::CheckFootprintPiecesBlocked(const AActor& Building, const FString& Label)
{
	using namespace VehicleBaseNavTestPrivate;
	const URTSVehicleNavFootprintComponent* Footprint = Building.FindComponentByClass<
		URTSVehicleNavFootprintComponent>();
	const TArray<FRTSNavFootprintPiece> Pieces = IsValid(Footprint)
		                                             ? Footprint->GetFootprintPieces()
		                                             : TArray<FRTSNavFootprintPiece>();
	Check(Pieces.Num() > 0, TEXT("footprint_present"),
	      FString::Printf(TEXT("%s pieces=%d lanes=%d"), *Label, Pieces.Num(),
	                      IsValid(Footprint) ? Footprint->GetKeepClearLanes().Num() : 0));
	for (const ERTSNavAgents Agent : VehicleAgents)
	{
		int32 ProbedCount = 0;
		int32 WalkableCount = 0;
		for (const FRTSNavFootprintPiece& Piece : Pieces)
		{
			if (RTSVehicleNavFootprintGeometry::GetPolygonArea(Piece.Polygon) < MinProbePieceArea)
			{
				continue;
			}
			FVector2D Centroid = FVector2D::ZeroVector;
			for (const FVector2D& Point : Piece.Polygon)
			{
				Centroid += Point;
			}
			Centroid /= Piece.Polygon.Num();
			const FVector Probe(Centroid, GetGroundPoint(Centroid - FVector2D(M_Anchor)).Z);
			FVector Projected;
			++ProbedCount;
			WalkableCount += ProjectForAgent(Agent, Probe, BlockedProbeExtent, Projected) ? 1 : 0;
		}
		Check(ProbedCount > 0 && WalkableCount == 0, TEXT("footprint_blocks_vehicles"),
		      FString::Printf(TEXT("%s %s walkable=%d/%d"), *Label, *GetAgentName(Agent).ToString(), WalkableCount,
		                      ProbedCount));
	}
}

void UVehicleBaseNavTestSubsystem::CheckRoutePaths()
{
	using namespace VehicleBaseNavTestPrivate;
	for (int32 RouteIndex = 0; RouteIndex < static_cast<int32>(UE_ARRAY_COUNT(Routes)); ++RouteIndex)
	{
		const FVector Start = GetGroundPoint(Routes[RouteIndex].Start);
		const FVector Goal = GetGroundPoint(Routes[RouteIndex].Goal);
		for (const ERTSNavAgents Agent : VehicleAgents)
		{
			CheckRoutePath(Agent, Start, Goal, FString::Printf(TEXT("route%d"), RouteIndex));
		}
	}
}

void UVehicleBaseNavTestSubsystem::CheckRoutePath(const ERTSNavAgents Agent, const FVector& Start,
                                                  const FVector& Goal, const FString& Label)
{
	using namespace VehicleBaseNavTestPrivate;
	const FString AgentLabel = FString::Printf(TEXT("%s %s"), *Label, *GetAgentName(Agent).ToString());
	const ANavigationData* NavData = GetAgentNavData(Agent);
	const FNavPathSharedPtr Path = FindAgentPath(Agent, Start, Goal);
	const bool bComplete = Path.IsValid() && Path->IsValid() && not Path->IsPartial();
	Check(bComplete, TEXT("route_path_complete"), AgentLabel);
	if (not bComplete || not IsValid(NavData))
	{
		return;
	}
	// A hull of the agent's radius on this path must not touch any building.
	const float SampleRadius = NavData->GetConfig().AgentRadius;
	const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
	FString TouchedObstacle;
	FVector TouchedAt = FVector::ZeroVector;
	for (int32 PointIndex = 0; PointIndex + 1 < Points.Num() && TouchedObstacle.IsEmpty(); ++PointIndex)
	{
		const FVector SegmentStart = Points[PointIndex].Location;
		const FVector SegmentEnd = Points[PointIndex + 1].Location;
		const int32 SampleCount = FMath::Max(1, FMath::CeilToInt(FVector::Dist(SegmentStart, SegmentEnd) / PathSampleStep));
		for (int32 SampleIndex = 0; SampleIndex <= SampleCount && TouchedObstacle.IsEmpty(); ++SampleIndex)
		{
			const FVector Sample = FMath::Lerp(SegmentStart, SegmentEnd, static_cast<float>(SampleIndex) / SampleCount);
			TouchedAt = Sample;
			TouchedObstacle = FindObstacleTouchingSphere(Sample + FVector(0.f, 0.f, PathSampleHeight), SampleRadius);
		}
	}
	Check(TouchedObstacle.IsEmpty(), TEXT("route_path_clear_of_buildings"),
	      TouchedObstacle.IsEmpty()
		      ? FString::Printf(TEXT("%s points=%d"), *AgentLabel, Points.Num())
		      : FString::Printf(TEXT("%s touches %s at %s"), *AgentLabel, *TouchedObstacle,
		                        *(TouchedAt - M_Anchor).ToCompactString()));
}

void UVehicleBaseNavTestSubsystem::CheckTrainingExits()
{
	using namespace VehicleBaseNavTestPrivate;
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		UTrainerComponent* Trainer = IsValid(Nomadic) ? Nomadic->GetTrainerComponent() : nullptr;
		if (not IsValid(Trainer) || Nomadic == M_Factory.Get() || M_NomadicLabels[NomadicIndex] == TEXT("barracks"))
		{
			continue;
		}
		const FTrainerSettings Settings = Trainer->GetTrainerSettings();
		const UMeshComponent* TrainingMesh = Settings.TrainingMesh;
		if (not IsValid(TrainingMesh) || not TrainingMesh->DoesSocketExist(Settings.SpawnSocketName)
			|| not TrainingMesh->DoesSocketExist(Settings.DefaultWayPointSocketName))
		{
			Check(false, TEXT("trainer_has_spawn_and_waypoint"), M_NomadicLabels[NomadicIndex]);
			continue;
		}
		const FVector Spawn = TrainingMesh->GetSocketLocation(Settings.SpawnSocketName);
		const FVector WayPoint = TrainingMesh->GetSocketLocation(Settings.DefaultWayPointSocketName);
		for (const ERTSNavAgents Agent : VehicleAgents)
		{
			const FString AgentLabel = FString::Printf(TEXT("%s %s"), *M_NomadicLabels[NomadicIndex],
			                                           *GetAgentName(Agent).ToString());
			FVector SpawnOnNav;
			const bool bSpawnOnNav = ProjectForAgent(Agent, Spawn, SpawnProjectExtent, SpawnOnNav);
			Check(bSpawnOnNav, TEXT("training_spawn_on_navmesh"), AgentLabel);
			if (not bSpawnOnNav)
			{
				continue;
			}
			const FNavPathSharedPtr Path = FindAgentPath(Agent, SpawnOnNav, WayPoint);
			Check(Path.IsValid() && Path->IsValid() && not Path->IsPartial(), TEXT("training_exit_path_complete"),
			      AgentLabel);
			// And from the rally point out of the base: a rally point in a closed pocket traps every trained unit.
			const FNavPathSharedPtr OutPath = FindAgentPath(Agent, WayPoint, GetGroundPoint(Routes[6].Start));
			Check(OutPath.IsValid() && OutPath->IsValid() && not OutPath->IsPartial(),
			      TEXT("rally_point_connects_to_open_ground"), AgentLabel);
		}
	}
}

void UVehicleBaseNavTestSubsystem::CheckDropOffs()
{
	using namespace VehicleBaseNavTestPrivate;
	int32 DropOffCount = 0;
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		const ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		const UResourceDropOff* DropOff = IsValid(Nomadic) ? Nomadic->FindComponentByClass<UResourceDropOff>() : nullptr;
		if (not IsValid(DropOff) || Nomadic == M_Factory.Get())
		{
			continue;
		}
		++DropOffCount;
		const FVector DropOffLocation = DropOff->GetDropOffLocationNotThreadSafe();
		const FVector Outside = GetGroundPoint(Routes[0].Start);
		// Harvesters are light vehicles.
		FVector DropOffOnNav;
		const bool bOnNav = ProjectForAgent(ERTSNavAgents::LightTank, DropOffLocation, DropOffProjectExtent,
		                                    DropOffOnNav);
		const FNavPathSharedPtr Path = bOnNav
			                               ? FindAgentPath(ERTSNavAgents::LightTank, Outside, DropOffOnNav)
			                               : FNavPathSharedPtr();
		const bool bComplete = Path.IsValid() && Path->IsValid() && not Path->IsPartial();
		const float EndDistance = bComplete
			                          ? FVector::Dist2D(Path->GetPathPoints().Last().Location, DropOffLocation)
			                          : -1.f;
		Check(bComplete && EndDistance <= MaxDropOffPathEndDistance, TEXT("harvester_reaches_drop_off"),
		      FString::Printf(TEXT("%s on_nav=%d end_distance=%.0f"), *M_NomadicLabels[NomadicIndex], bOnNav ? 1 : 0,
		                      EndDistance));
	}
	Check(DropOffCount > 0, TEXT("base_has_drop_off"), FString::Printf(TEXT("%d"), DropOffCount));
}

void UVehicleBaseNavTestSubsystem::CheckUnloadBays()
{
	int32 BayCount = 0;
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		const ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		if (not IsValid(Nomadic) || Nomadic == M_Factory.Get() || not Nomadic->GetUnloadStationClass())
		{
			continue;
		}
		const UStaticMeshComponent* BuildingMesh = Nomadic->GetAttachToMeshComponent();
		const AResourceUnloadStation* Station = Nomadic->GetUnloadStationClass()->GetDefaultObject<
			AResourceUnloadStation>();
		if (not IsValid(BuildingMesh) || not IsValid(Station))
		{
			continue;
		}
		const FTransform StationTransform = FNomadicVehicleNavFootprint::GetUnloadStationTransform(*BuildingMesh);
		const TArray<FUnloadBaySettings>& Bays = Station->GetBaySettings();
		for (int32 BayIndex = 0; BayIndex < Bays.Num(); ++BayIndex)
		{
			++BayCount;
			CheckUnloadBay(StationTransform, Bays[BayIndex],
			               FString::Printf(TEXT("%s bay=%d"), *M_NomadicLabels[NomadicIndex], BayIndex));
		}
	}
	Check(BayCount > 0, TEXT("base_has_unload_bays"), FString::Printf(TEXT("%d"), BayCount));
}

void UVehicleBaseNavTestSubsystem::CheckUnloadBay(const FTransform& StationTransform, const FUnloadBaySettings& Bay,
                                                  const FString& Label)
{
	using namespace VehicleBaseNavTestPrivate;
	const FVector PickWorld = StationTransform.TransformPosition(Bay.PickPoint);
	const FVector Ahead = StationTransform.TransformVectorNoScale(FRotator(0.f, Bay.DockYaw, 0.f).Vector())
	                                      .GetSafeNormal2D();
	const float SampleEnd = Bay.ApproachDistance + BaySampleBeyondApproach;
	for (const ERTSNavAgents Agent : HarvesterAgents)
	{
		const ARecastNavMesh* NavMesh = Cast<ARecastNavMesh>(GetAgentNavData(Agent));
		if (not IsValid(NavMesh))
		{
			Check(false, TEXT("unload_bay_open_ground"), Label + TEXT(" no navmesh"));
			continue;
		}
		int32 SampleCount = 0;
		int32 BlockedCount = 0;
		int32 CostlyCount = 0;
		float FirstBadAlong = -1.f;
		for (float Along = 0.f; Along <= SampleEnd; Along += BaySampleStep)
		{
			++SampleCount;
			const FVector Sample(FVector2D(PickWorld + Ahead * Along), M_Anchor.Z);
			FNavLocation Projected;
			if (not NavMesh->ProjectPoint(Sample, Projected, OnOwnNavMeshExtent))
			{
				++BlockedCount;
				FirstBadAlong = FirstBadAlong < 0.f ? Along : FirstBadAlong;
				continue;
			}
			const UClass* AreaClass = NavMesh->GetAreaClass(NavMesh->GetPolyAreaID(Projected.NodeRef));
			if (AreaClass != UNavArea_Default::StaticClass())
			{
				++CostlyCount;
				FirstBadAlong = FirstBadAlong < 0.f ? Along : FirstBadAlong;
			}
		}
		Check(BlockedCount == 0 && CostlyCount == 0, TEXT("unload_bay_open_ground"),
		      FString::Printf(TEXT("%s %s samples=%d blocked=%d costly=%d first_bad_cm_from_pick=%.0f"), *Label,
		                      *GetAgentName(Agent).ToString(), SampleCount, BlockedCount, CostlyCount, FirstBadAlong));
	}
}

ANavigationData* UVehicleBaseNavTestSubsystem::GetAgentNavData(const ERTSNavAgents Agent) const
{
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	return IsValid(NavigationSystem)
		       ? NavigationSystem->GetNavDataForAgentName(VehicleBaseNavTestPrivate::GetAgentName(Agent))
		       : nullptr;
}

FNavPathSharedPtr UVehicleBaseNavTestSubsystem::FindAgentPath(const ERTSNavAgents Agent, const FVector& Start,
                                                              const FVector& Goal) const
{
	using namespace VehicleBaseNavTestPrivate;
	UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(GetWorld());
	const ANavigationData* NavData = GetAgentNavData(Agent);
	const URTSNavQueryFilterSettings* FilterSettings = URTSNavQueryFilterSettings::Get();
	if (not IsValid(NavigationSystem) || not IsValid(NavData))
	{
		return nullptr;
	}
	const TSubclassOf<UNavigationQueryFilter> FilterClass = IsValid(FilterSettings)
		                                                        ? FilterSettings->ResolveFilterClassForAgent(Agent)
		                                                        : nullptr;
	const FSharedConstNavQueryFilter Filter = UNavigationQueryFilter::GetQueryFilter(*NavData, this, FilterClass);
	FVector StartOnNav;
	FVector GoalOnNav;
	if (not ProjectForAgent(Agent, Start, RouteProjectExtent, StartOnNav)
		|| not ProjectForAgent(Agent, Goal, RouteProjectExtent, GoalOnNav))
	{
		return nullptr;
	}
	const FPathFindingQuery Query(this, *NavData, StartOnNav, GoalOnNav, Filter);
	const FPathFindingResult Result = NavigationSystem->FindPathSync(Query);
	return Result.IsSuccessful() ? Result.Path : nullptr;
}

bool UVehicleBaseNavTestSubsystem::ProjectForAgent(const ERTSNavAgents Agent, const FVector& Point,
                                                   const FVector& Extent, FVector& OutPoint) const
{
	const ANavigationData* NavData = GetAgentNavData(Agent);
	if (not IsValid(NavData))
	{
		return false;
	}
	const URTSNavQueryFilterSettings* FilterSettings = URTSNavQueryFilterSettings::Get();
	const TSubclassOf<UNavigationQueryFilter> FilterClass = IsValid(FilterSettings)
		                                                        ? FilterSettings->ResolveFilterClassForAgent(Agent)
		                                                        : nullptr;
	FNavLocation Projected;
	if (not NavData->ProjectPoint(Point, Projected, Extent,
	                              UNavigationQueryFilter::GetQueryFilter(*NavData, this, FilterClass)))
	{
		return false;
	}
	OutPoint = Projected.Location;
	return true;
}

FString UVehicleBaseNavTestSubsystem::FindObstacleTouchingSphere(const FVector& Center, const float Radius) const
{
	const FCollisionShape Sphere = FCollisionShape::MakeSphere(Radius);
	for (const FVehicleBaseNavTestObstacle& Obstacle : M_Obstacles)
	{
		const UPrimitiveComponent* Mesh = Obstacle.Mesh.Get();
		if (IsValid(Mesh) && Mesh->OverlapComponent(Center, FQuat::Identity, Sphere))
		{
			return Obstacle.Label;
		}
	}
	return FString();
}

// ---------------------------------------------------------------------------------------------------------------
// Fleet
// ---------------------------------------------------------------------------------------------------------------

void UVehicleBaseNavTestSubsystem::SpawnFleet()
{
	using namespace VehicleBaseNavTestPrivate;
	int32 ClassIndex = 0;
	for (int32 RouteIndex = 0; RouteIndex < static_cast<int32>(UE_ARRAY_COUNT(Routes)); ++RouteIndex)
	{
		const FRoute& Route = Routes[RouteIndex];
		const FVector2D Direction = (Route.Goal - Route.Start).GetSafeNormal();
		const FVector2D Side(-Direction.Y, Direction.X);
		for (int32 PairIndex = 0; PairIndex < 2; ++PairIndex)
		{
			const float SideSign = PairIndex == 0 ? 1.f : -1.f;
			const FVector2D StartOffset = Route.Start + Side * PairSideOffset * SideSign - Direction * PairBackOffset
				* PairIndex;
			const FVector2D GoalOffset = Route.Goal + Side * PairSideOffset * SideSign;
			const TCHAR* ClassPath = FleetClassPaths[ClassIndex % UE_ARRAY_COUNT(FleetClassPaths)];
			++ClassIndex;
			SpawnFleetVehicle(ClassPath, GetGroundPoint(StartOffset), GetGroundPoint(GoalOffset),
			                  FString::Printf(TEXT("route%d_%d"), RouteIndex, PairIndex));
		}
	}
}

void UVehicleBaseNavTestSubsystem::SpawnFleetVehicle(const TCHAR* ClassPath, const FVector& Start, const FVector& Goal,
                                                     const FString& Label)
{
	using namespace VehicleBaseNavTestPrivate;
	const FRotator Facing = (Goal - Start).GetSafeNormal2D().Rotation();
	ATankMaster* Tank = Cast<ATankMaster>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		*GetWorld(), ClassPath, FTransform(Facing, Start), PlayerIndex));
	if (not IsValid(Tank))
	{
		Check(false, TEXT("fleet_vehicle_spawned"), Label);
		return;
	}
	FVehicleBaseNavTestVehicle& TestVehicle = M_Vehicles.AddDefaulted_GetRef();
	TestVehicle.Vehicle = Tank;
	TestVehicle.Label = FString::Printf(TEXT("%s(%s)"), *Label, *Tank->GetClass()->GetName());
	TestVehicle.Goal = Goal;
	FGrenadeTestHelpers::ProjectOntoNavMesh(*GetWorld(), TestVehicle.Goal, GoalNavExtent);
}

void UVehicleBaseNavTestSubsystem::TickWaitingForFleetReady()
{
	using namespace VehicleBaseNavTestPrivate;
	if (GetStageGameElapsed() < FleetSettleSeconds)
	{
		return;
	}
	int32 MissingFootprintCount = 0;
	for (FVehicleBaseNavTestVehicle& TestVehicle : M_Vehicles)
	{
		const ATankMaster* Tank = TestVehicle.Vehicle.Get();
		if (IsValid(Tank) && not TestVehicle.Footprint.GetIsValid())
		{
			TestVehicle.Footprint = RTSVehicleFootprint::BuildFromChassisMesh(Tank->GetTankMesh());
		}
		MissingFootprintCount += TestVehicle.Footprint.GetIsValid() ? 0 : 1;
	}
	if (MissingFootprintCount > 0 && GetStageGameElapsed() < FleetFootprintTimeoutSeconds)
	{
		return;
	}
	Check(MissingFootprintCount == 0, TEXT("fleet_footprints_measured"),
	      FString::Printf(TEXT("vehicles=%d missing=%d"), M_Vehicles.Num(), MissingFootprintCount));
	OrderFleet();
	QueueTraining();
	EnterStage(EVehicleBaseNavTestStage::FleetDriving);
}

void UVehicleBaseNavTestSubsystem::OrderFleet()
{
	int32 OnNavMeshCount = 0;
	for (const FVehicleBaseNavTestVehicle& TestVehicle : M_Vehicles)
	{
		OnNavMeshCount += TestVehicle.Vehicle.IsValid() && GetIsOnOwnNavMesh(*TestVehicle.Vehicle) ? 1 : 0;
	}
	// Validates the on_nav probe of the clip lines: every vehicle starts on open ground.
	UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV fleet on own navmesh at start: %d/%d"),
	       OnNavMeshCount, M_Vehicles.Num());
	for (const FVehicleBaseNavTestVehicle& TestVehicle : M_Vehicles)
	{
		ATankMaster* Tank = TestVehicle.Vehicle.Get();
		if (not IsValid(Tank))
		{
			continue;
		}
		const FRotator Facing = (TestVehicle.Goal - Tank->GetActorLocation()).GetSafeNormal2D().Rotation();
		ICommands* Commands = Tank;
		const ECommandQueueError Error = Commands->MoveToLocation(TestVehicle.Goal, true, Facing, false);
		Check(Error == ECommandQueueError::NoError, TEXT("fleet_move_ordered"), TestVehicle.Label);
	}
}

void UVehicleBaseNavTestSubsystem::QueueTraining()
{
	for (TActorIterator<ATankMaster> TankIterator(GetWorld()); TankIterator; ++TankIterator)
	{
		M_KnownTanks.Add(TWeakObjectPtr<AActor>(*TankIterator));
	}
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		const FString& Label = M_NomadicLabels[NomadicIndex];
		if (IsValid(Nomadic) && Nomadic != M_Factory.Get() && Label != TEXT("barracks"))
		{
			QueueTrainerUnit(*Nomadic, Label);
		}
	}
}

void UVehicleBaseNavTestSubsystem::QueueTrainerUnit(ANomadicVehicle& Nomadic, const FString& Label)
{
	using namespace VehicleBaseNavTestPrivate;
	UTrainerComponent* Trainer = Nomadic.GetTrainerComponent();
	const FTrainerSettings Settings = IsValid(Trainer) ? Trainer->GetTrainerSettings() : FTrainerSettings();
	const UMeshComponent* TrainingMesh = Settings.TrainingMesh;
	if (not IsValid(Trainer) || not IsValid(TrainingMesh))
	{
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV NOTE %s has no trainer"), *Label);
		return;
	}
	const TArray<FTrainingOption> Options = Trainer->GetTrainingOptions();
	const FTrainingOption* VehicleOption = Options.FindByPredicate([](const FTrainingOption& Option)
	{
		return Option.UnitType == EAllUnitType::UNType_Tank;
	});
	if (VehicleOption == nullptr)
	{
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV NOTE %s trains no vehicle"), *Label);
		return;
	}
	// Built as the training menu builds it for a click on the option; trains in a few seconds.
	FTrainingQueueItem QueueItem;
	QueueItem.ItemID = *VehicleOption;
	QueueItem.TotalTrainingTime = TestTrainingSeconds;
	QueueItem.RemainingTrainingTime = TestTrainingSeconds;
	QueueItem.WidgetIndex = Options.IndexOfByKey(*VehicleOption);
	bool bIsValidCosts = false;
	QueueItem.TotalResourceCosts = FRTS_Statics::GetResourceCostsOfTrainingOption(*VehicleOption, bIsValidCosts,
	                                                                              GetWorld());
	QueueItem.RemainingResourceCosts = QueueItem.TotalResourceCosts;
	const bool bQueued = Trainer->AddToQueue(QueueItem);
	Check(bQueued, TEXT("vehicle_queued"), FString::Printf(TEXT("%s %s"), *Label, *VehicleOption->GetTrainingName()));
	FVehicleBaseNavTestTrainer& TestTrainer = M_Trainers.AddDefaulted_GetRef();
	TestTrainer.Trainer = Trainer;
	TestTrainer.BuildingMesh = Nomadic.GetAttachToMeshComponent();
	TestTrainer.Label = Label;
	TestTrainer.bQueued = bQueued;
	TestTrainer.SpawnLocation = TrainingMesh->DoesSocketExist(Settings.SpawnSocketName)
		                            ? TrainingMesh->GetSocketLocation(Settings.SpawnSocketName)
		                            : Nomadic.GetActorLocation();
	TestTrainer.ExitGoal = GetGroundPoint(Routes[6].Start);
	FGrenadeTestHelpers::ProjectOntoNavMesh(*GetWorld(), TestTrainer.ExitGoal, GoalNavExtent);
}

void UVehicleBaseNavTestSubsystem::TickFleetDriving(const float DeltaTime)
{
	using namespace VehicleBaseNavTestPrivate;
	if (not bM_FactoryDeployOrdered && GetStageGameElapsed() >= FactoryDeployAfterOrdersSeconds)
	{
		DeployFactoryOnRoutes();
	}
	SampleFleet();
	SampleTrainedUnits();
	// The navmesh tiles under the new factory rebuild asynchronously; probed once they had time.
	if (bM_FactoryDeployed && not bM_FactoryFootprintChecked && M_Factory.IsValid()
		&& GetStageGameElapsed() - M_FactoryDeployedSeconds >= NavRebuildSeconds)
	{
		bM_FactoryFootprintChecked = true;
		CheckFootprintPiecesBlocked(*M_Factory, TEXT("factory"));
	}
	if (not GetIsFleetDone() && GetStageGameElapsed() < FleetTimeoutSeconds)
	{
		return;
	}
	EvaluateFleet();
	EvaluateTraining();
	StartHarvestLoop();
}

void UVehicleBaseNavTestSubsystem::DeployFactoryOnRoutes()
{
	ANomadicVehicle* Factory = M_Factory.Get();
	if (not IsValid(Factory))
	{
		bM_FactoryDeployOrdered = true;
		Check(false, TEXT("factory_valid"));
		return;
	}
	bM_FactoryDeployOrdered = true;
	Factory->CreateBuildingAtLocation(Factory->GetActorLocation(), Factory->GetActorRotation(), true);
}

void UVehicleBaseNavTestSubsystem::SampleFleet()
{
	using namespace VehicleBaseNavTestPrivate;
	ANomadicVehicle* Factory = M_Factory.Get();
	const bool bFactoryWaitsForDeploy = bM_FactoryDeployOrdered && IsValid(Factory)
		&& Factory->GetNomadicStatus() != ENomadStatus::Building;
	if (bFactoryWaitsForDeploy && Factory->GetNomadicStatus() != ENomadStatus::Truck)
	{
		Factory->ShippingTest_ForceFinishConversionToBuilding();
		if (Factory->GetNomadicStatus() == ENomadStatus::Building && not bM_FactoryDeployed)
		{
			OnFactoryDeployed();
		}
	}
	for (FVehicleBaseNavTestVehicle& TestVehicle : M_Vehicles)
	{
		const ATankMaster* Tank = TestVehicle.Vehicle.Get();
		if (not IsValid(Tank) || not TestVehicle.Footprint.GetIsValid())
		{
			continue;
		}
		const float ClipDepthBefore = TestVehicle.WorstClipDepth;
		SampleVehicleClip(TestVehicle);
		RecordDrivingHistory(TestVehicle, ClipDepthBefore);
		if (TestVehicle.ArrivalSeconds < 0.f
			&& FVector::DistSquared2D(Tank->GetActorLocation(), TestVehicle.Goal) <= FMath::Square(GoalTolerance))
		{
			TestVehicle.ArrivalSeconds = GetStageGameElapsed();
			UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV arrived %s after %.1f s"),
			       *TestVehicle.Label, TestVehicle.ArrivalSeconds);
		}
	}
}

void UVehicleBaseNavTestSubsystem::OnFactoryDeployed()
{
	ANomadicVehicle* Factory = M_Factory.Get();
	UStaticMeshComponent* FactoryMesh = Factory->GetAttachToMeshComponent();
	AddObstacle(FactoryMesh, TEXT("factory"));
	Check(true, TEXT("factory_deployed_on_routes"), FString::Printf(TEXT("after %.1f s"), GetStageGameElapsed()));
	// A hull standing where the factory came up is inside it until the construction pushed it out.
	for (FVehicleBaseNavTestVehicle& TestVehicle : M_Vehicles)
	{
		const ATankMaster* Tank = TestVehicle.Vehicle.Get();
		if (IsValid(Tank) && IsValid(FactoryMesh) && TestVehicle.Footprint.GetIsValid())
		{
			TestVehicle.bExcusedFromFactory = GetHullClipDepth(*Tank, TestVehicle.Footprint, *FactoryMesh) >= 0.f;
		}
	}
	bM_FactoryDeployed = true;
	M_FactoryDeployedSeconds = GetStageGameElapsed();
	QueueTrainerUnit(*Factory, TEXT("factory"));
}

void UVehicleBaseNavTestSubsystem::SampleVehicleClip(FVehicleBaseNavTestVehicle& TestVehicle) const
{
	const ATankMaster* Tank = TestVehicle.Vehicle.Get();
	const float ReachRadius = TestVehicle.Footprint.GetCornerRadius();
	for (const FVehicleBaseNavTestObstacle& Obstacle : M_Obstacles)
	{
		const UPrimitiveComponent* Mesh = Obstacle.Mesh.Get();
		if (not IsValid(Mesh) || (TestVehicle.bExcusedFromFactory && Obstacle.Label == TEXT("factory")))
		{
			continue;
		}
		const float ReachDistance = Mesh->Bounds.SphereRadius + ReachRadius;
		if (FVector::DistSquared2D(Mesh->Bounds.Origin, Tank->GetActorLocation()) > FMath::Square(ReachDistance))
		{
			continue;
		}
		const float ClipDepth = GetHullClipDepth(*Tank, TestVehicle.Footprint, *Mesh);
		if (ClipDepth <= TestVehicle.WorstClipDepth)
		{
			continue;
		}
		TestVehicle.WorstClipDepth = ClipDepth;
		TestVehicle.bWorstClipCenterOnNavMesh = GetIsOnOwnNavMesh(*Tank);
		TestVehicle.WorstClipObstacle = FString::Printf(TEXT("%s at %s"), *Obstacle.Label,
		                                                *(Tank->GetActorLocation() - M_Anchor).ToCompactString());
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV clip %s depth>=%.0f %s on_nav=%d %s"),
		       *TestVehicle.Label, ClipDepth, *TestVehicle.WorstClipObstacle,
		       TestVehicle.bWorstClipCenterOnNavMesh ? 1 : 0, *DescribeDrivingState(*Tank));
	}
}

void UVehicleBaseNavTestSubsystem::RecordDrivingHistory(
	FVehicleBaseNavTestVehicle& TestVehicle,
	const float ClipDepthBefore) const
{
	constexpr float DrivingStateIntervalSeconds = 0.4f;
	constexpr int32 DrivingStatesKept = 8;
	const ATankMaster* Tank = TestVehicle.Vehicle.Get();
	const float Now = GetStageGameElapsed();
	if (Now >= TestVehicle.NextDrivingStateSeconds)
	{
		TestVehicle.NextDrivingStateSeconds = Now + DrivingStateIntervalSeconds;
		const AAITankMaster* Controller = Cast<AAITankMaster>(Tank->GetController());
		const UTrackPathFollowingComponent* PathFollowing = IsValid(Controller)
			                                                    ? Cast<UTrackPathFollowingComponent>(
				                                                    Controller->GetPathFollowingComponent())
			                                                    : nullptr;
		FString State = FString::Printf(TEXT("t=%.1f at=%s yaw=%.0f speed=%.0f on_nav=%d"), Now,
		                                *(Tank->GetActorLocation() - M_Anchor).ToCompactString(),
		                                Tank->GetActorRotation().Yaw, Tank->GetVelocity().Size2D(),
		                                GetIsOnOwnNavMesh(*Tank) ? 1 : 0);
		if (IsValid(PathFollowing))
		{
			const FVehicleAvoidanceState& Avoidance = PathFollowing->GetVehicleAvoidanceState();
			State += FString::Printf(
				TEXT(" target=%s mode=%s push=%.2f blocker=%s stuck=%d line_repaths=%d"),
				*(PathFollowing->GetCurrentTargetLocation() - M_Anchor).ToCompactString(),
				Avoidance.Mode == EVehicleAvoidanceMode::Flocking ? TEXT("flocking") : TEXT("driving"),
				Avoidance.LastPush, *GetNameSafe(Avoidance.LastBlocker.Get()), PathFollowing->GetIsStuck() ? 1 : 0,
				Avoidance.NavLineRepaths);
		}
		TestVehicle.RecentDrivingStates.Add(State);
		if (TestVehicle.RecentDrivingStates.Num() > DrivingStatesKept)
		{
			TestVehicle.RecentDrivingStates.RemoveAt(0);
		}
	}
	if (ClipDepthBefore >= 0.f || TestVehicle.WorstClipDepth < 0.f)
	{
		return;
	}
	for (const FString& State : TestVehicle.RecentDrivingStates)
	{
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV history %s %s"), *TestVehicle.Label, *State);
	}
}

FString UVehicleBaseNavTestSubsystem::DescribeDrivingState(const ATankMaster& Tank) const
{
	const AAITankMaster* Controller = Cast<AAITankMaster>(Tank.GetController());
	const UTrackPathFollowingComponent* PathFollowing = IsValid(Controller)
		                                                    ? Cast<UTrackPathFollowingComponent>(
			                                                    Controller->GetPathFollowingComponent())
		                                                    : nullptr;
	const FString Motion = FString::Printf(TEXT("speed=%.0f yaw=%.0f"), Tank.GetVelocity().Size2D(),
	                                       Tank.GetActorRotation().Yaw);
	if (not IsValid(PathFollowing))
	{
		return Motion + TEXT(" no_path_following");
	}
	const FVehicleAvoidanceState& Avoidance = PathFollowing->GetVehicleAvoidanceState();
	float PathDistance = -1.f;
	const FNavPathSharedPtr Path = PathFollowing->GetPath();
	if (Path.IsValid())
	{
		const TArray<FNavPathPoint>& Points = Path->GetPathPoints();
		const FVector Location(FVector2D(Tank.GetActorLocation()), 0.f);
		for (int32 PointIndex = 0; PointIndex + 1 < Points.Num(); ++PointIndex)
		{
			const FVector SegmentStart(FVector2D(Points[PointIndex].Location), 0.f);
			const FVector SegmentEnd(FVector2D(Points[PointIndex + 1].Location), 0.f);
			const float Distance = FMath::PointDistToSegment(Location, SegmentStart, SegmentEnd);
			PathDistance = PathDistance < 0.f ? Distance : FMath::Min(PathDistance, Distance);
		}
	}
	FString PathPoints;
	if (Path.IsValid())
	{
		for (const FNavPathPoint& Point : Path->GetPathPoints())
		{
			PathPoints += FString::Printf(TEXT(" (%.0f,%.0f)"), Point.Location.X - M_Anchor.X,
			                              Point.Location.Y - M_Anchor.Y);
		}
	}
	return Motion + FString::Printf(
		TEXT(" following=%d accept=%.0f off_path=%.0f next=%d/%d mode=%s push=%.2f blocker=%s gap=%.0f stuck=%d"),
		PathFollowing->GetIsFollowingPath() ? 1 : 0, PathFollowing->GetPathPointAcceptanceRadius(), PathDistance,
		static_cast<int32>(PathFollowing->GetNextPathIndex()), Path.IsValid() ? Path->GetPathPoints().Num() : 0,
		Avoidance.Mode == EVehicleAvoidanceMode::Flocking ? TEXT("flocking") : TEXT("driving"), Avoidance.LastPush,
		*GetNameSafe(Avoidance.LastBlocker.Get()), Avoidance.LastBlockerGap, PathFollowing->GetIsStuck() ? 1 : 0) + TEXT(" path=") + PathPoints
		+ FString::Printf(TEXT(" target=(%.0f,%.0f) unstuck=(%.0f,%.0f)"),
		                  PathFollowing->GetCurrentTargetLocation().X - M_Anchor.X,
		                  PathFollowing->GetCurrentTargetLocation().Y - M_Anchor.Y,
		                  PathFollowing->GetUnstuckDestination().X - M_Anchor.X,
		                  PathFollowing->GetUnstuckDestination().Y - M_Anchor.Y);
}

float UVehicleBaseNavTestSubsystem::GetHullClipDepth(const ATankMaster& Tank, const FRTSVehicleFootprint& Footprint,
                                                    const UPrimitiveComponent& Obstacle)
{
	using namespace VehicleBaseNavTestPrivate;
	const USkeletalMeshComponent* Chassis = Tank.GetTankMesh();
	if (not IsValid(Chassis))
	{
		return -1.f;
	}
	const FVector2D Forward = FVector2D(Tank.GetActorForwardVector()).GetSafeNormal();
	const FVector2D Center2D = Footprint.GetWorldCenter(FVector2D(Tank.GetActorLocation()), Forward);
	const float BottomZ = Chassis->Bounds.Origin.Z - Chassis->Bounds.BoxExtent.Z;
	const FVector Center(Center2D, BottomZ + HullBoxCenterAboveBottom);
	const FQuat Rotation = FRotator(0.f, Tank.GetActorRotation().Yaw, 0.f).Quaternion();
	for (const float Shrink : ClipDepthLevels)
	{
		const float HalfLength = Footprint.HalfLength - Shrink;
		const float HalfWidth = Footprint.HalfWidth - Shrink;
		if (HalfLength < MinShrunkHalfSize || HalfWidth < MinShrunkHalfSize)
		{
			continue;
		}
		const FCollisionShape Box = FCollisionShape::MakeBox(FVector(HalfLength, HalfWidth, HullBoxHalfHeight));
		if (Obstacle.OverlapComponent(Center, Rotation, Box))
		{
			return Shrink;
		}
	}
	return -1.f;
}

void UVehicleBaseNavTestSubsystem::SampleTrainedUnits()
{
	using namespace VehicleBaseNavTestPrivate;
	for (TActorIterator<ATankMaster> TankIterator(GetWorld()); TankIterator; ++TankIterator)
	{
		ATankMaster* Tank = *TankIterator;
		const TWeakObjectPtr<AActor> WeakTank(Tank);
		if (not M_KnownTanks.Contains(WeakTank))
		{
			M_KnownTanks.Add(WeakTank);
			AssignTrainedUnit(*Tank);
		}
	}
	for (FVehicleBaseNavTestTrainer& TestTrainer : M_Trainers)
	{
		SampleTrainedUnit(TestTrainer);
	}
}

void UVehicleBaseNavTestSubsystem::SampleTrainedUnit(FVehicleBaseNavTestTrainer& TestTrainer)
{
	using namespace VehicleBaseNavTestPrivate;
	ATankMaster* Unit = Cast<ATankMaster>(TestTrainer.TrainedUnit.Get());
	const UPrimitiveComponent* BuildingMesh = TestTrainer.BuildingMesh.Get();
	if (not IsValid(Unit) || not IsValid(BuildingMesh))
	{
		return;
	}
	const float SecondsSinceTrained = GetStageGameElapsed() - TestTrainer.TrainedSeconds;
	TestTrainer.FarthestFromSpawn = FMath::Max(
		TestTrainer.FarthestFromSpawn,
		static_cast<float>(FVector::Dist2D(Unit->GetActorLocation(), TestTrainer.SpawnLocation)));
	const FRTSVehicleFootprint Footprint = RTSVehicleFootprint::BuildFromChassisMesh(Unit->GetTankMesh());
	if (TestTrainer.ClearedBuildingSeconds < 0.f && Footprint.GetIsValid()
		&& TestTrainer.FarthestFromSpawn >= TrainedUnitMinDistanceFromSpawn
		&& GetHullClipDepth(*Unit, Footprint, *BuildingMesh) < ClipFailDepth)
	{
		TestTrainer.ClearedBuildingSeconds = SecondsSinceTrained;
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV %s unit %s left the building after %.1f s"),
		       *TestTrainer.Label, *Unit->GetName(), SecondsSinceTrained);
	}
	if (not TestTrainer.bOrderedOut && SecondsSinceTrained >= TrainedUnitSendOutAfterSeconds)
	{
		TestTrainer.bOrderedOut = true;
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV %s unit sent out from %s"),
		       *TestTrainer.Label, *(Unit->GetActorLocation() - M_Anchor).ToCompactString());
		ICommands* Commands = Unit;
		const FRotator Facing = (TestTrainer.ExitGoal - Unit->GetActorLocation()).GetSafeNormal2D().Rotation();
		Commands->MoveToLocation(TestTrainer.ExitGoal, true, Facing, false);
	}
	if (TestTrainer.bOrderedOut && TestTrainer.ReachedExitGoalSeconds < 0.f
		&& FVector::DistSquared2D(Unit->GetActorLocation(), TestTrainer.ExitGoal) <= FMath::Square(GoalTolerance))
	{
		TestTrainer.ReachedExitGoalSeconds = SecondsSinceTrained;
	}
}

bool UVehicleBaseNavTestSubsystem::GetIsOnOwnNavMesh(const ATankMaster& Tank)
{
	using namespace VehicleBaseNavTestPrivate;
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(Tank.GetWorld());
	const ANavigationData* NavData = IsValid(NavigationSystem)
		                                 ? NavigationSystem->GetNavDataForProps(Tank.GetNavAgentPropertiesRef(),
		                                                                        Tank.GetActorLocation())
		                                 : nullptr;
	FNavLocation Projected;
	return IsValid(NavData) && NavData->ProjectPoint(Tank.GetActorLocation(), Projected, OnOwnNavMeshExtent);
}

void UVehicleBaseNavTestSubsystem::AssignTrainedUnit(AActor& Unit)
{
	using namespace VehicleBaseNavTestPrivate;
	FVehicleBaseNavTestTrainer* NearestTrainer = nullptr;
	float NearestDistance = TrainedUnitMatchDistance;
	for (FVehicleBaseNavTestTrainer& TestTrainer : M_Trainers)
	{
		const float Distance = FVector::Dist2D(Unit.GetActorLocation(), TestTrainer.SpawnLocation);
		if (TestTrainer.bQueued && not TestTrainer.TrainedUnit.IsValid() && Distance < NearestDistance)
		{
			NearestTrainer = &TestTrainer;
			NearestDistance = Distance;
		}
	}
	UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV new unit %s at %s trainer=%s"), *Unit.GetName(),
	       *(Unit.GetActorLocation() - M_Anchor).ToCompactString(),
	       NearestTrainer != nullptr ? *NearestTrainer->Label : TEXT("none"));
	if (NearestTrainer == nullptr)
	{
		return;
	}
	NearestTrainer->TrainedUnit = &Unit;
	NearestTrainer->TrainedSeconds = GetStageGameElapsed();
}

bool UVehicleBaseNavTestSubsystem::GetIsFleetDone() const
{
	if (not bM_FactoryDeployOrdered || (M_Factory.IsValid() && M_Factory->GetNomadicStatus() != ENomadStatus::Building))
	{
		return false;
	}
	for (const FVehicleBaseNavTestVehicle& TestVehicle : M_Vehicles)
	{
		if (TestVehicle.Vehicle.IsValid() && TestVehicle.ArrivalSeconds < 0.f)
		{
			return false;
		}
	}
	for (const FVehicleBaseNavTestTrainer& TestTrainer : M_Trainers)
	{
		if (TestTrainer.bQueued && TestTrainer.ReachedExitGoalSeconds < 0.f)
		{
			return false;
		}
	}
	return true;
}

void UVehicleBaseNavTestSubsystem::EvaluateFleet()
{
	using namespace VehicleBaseNavTestPrivate;
	int32 ArrivedCount = 0;
	int32 AliveCount = 0;
	TArray<FString> ClippedVehicles;
	for (const FVehicleBaseNavTestVehicle& TestVehicle : M_Vehicles)
	{
		const ATankMaster* Tank = TestVehicle.Vehicle.Get();
		AliveCount += IsValid(Tank) ? 1 : 0;
		ArrivedCount += TestVehicle.ArrivalSeconds >= 0.f ? 1 : 0;
		UE_LOG(LogRTSVehicleBaseNav, Display,
		       TEXT("RTS_VEHICLE_BASE_NAV vehicle %s hull=%.0fx%.0f arrived=%.1f clip=%.0f %s center_on_nav=%d end=%s excused_factory=%d"),
		       *TestVehicle.Label, TestVehicle.Footprint.HalfLength, TestVehicle.Footprint.HalfWidth,
		       TestVehicle.ArrivalSeconds, TestVehicle.WorstClipDepth, *TestVehicle.WorstClipObstacle,
		       TestVehicle.bWorstClipCenterOnNavMesh ? 1 : 0,
		       IsValid(Tank) ? *(Tank->GetActorLocation() - M_Anchor).ToCompactString() : TEXT("dead"),
		       TestVehicle.bExcusedFromFactory ? 1 : 0);
		if (IsValid(Tank) && TestVehicle.ArrivalSeconds < 0.f)
		{
			UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV stalled %s on_nav=%d %s"),
			       *TestVehicle.Label, GetIsOnOwnNavMesh(*Tank) ? 1 : 0, *DescribeDrivingState(*Tank));
		}
		if (TestVehicle.WorstClipDepth >= ClipFailDepth)
		{
			ClippedVehicles.Add(FString::Printf(TEXT("%s depth>=%.0f in %s"), *TestVehicle.Label,
			                                    TestVehicle.WorstClipDepth, *TestVehicle.WorstClipObstacle));
		}
	}
	Check(ClippedVehicles.IsEmpty(), TEXT("no_hull_drove_into_a_building"),
	      ClippedVehicles.IsEmpty() ? FString::Printf(TEXT("vehicles=%d"), M_Vehicles.Num())
	                                : FString::Join(ClippedVehicles, TEXT("; ")));
	const float ArrivedFraction = M_Vehicles.Num() > 0 ? static_cast<float>(ArrivedCount) / M_Vehicles.Num() : 0.f;
	Check(M_Factory.IsValid() && M_Factory->GetNomadicStatus() == ENomadStatus::Building,
	      TEXT("factory_is_building_at_end"));
	Check(ArrivedFraction >= MinArrivalFraction, TEXT("fleet_crossed_base"),
	      FString::Printf(TEXT("arrived=%d/%d alive=%d"), ArrivedCount, M_Vehicles.Num(), AliveCount));
	const URTSVehicleNavFootprintSubsystem* FootprintSubsystem =
		GetWorld()->GetSubsystem<URTSVehicleNavFootprintSubsystem>();
	UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV repaths_requested=%d nav_line_repaths=%d"),
	       IsValid(FootprintSubsystem) ? FootprintSubsystem->GetRepathRequestCount() : -1, CountNavLineRepaths());
}

int32 UVehicleBaseNavTestSubsystem::CountNavLineRepaths() const
{
	int32 NavLineRepaths = 0;
	for (const FVehicleBaseNavTestVehicle& TestVehicle : M_Vehicles)
	{
		const ATankMaster* Tank = TestVehicle.Vehicle.Get();
		const AAITankMaster* Controller = IsValid(Tank) ? Cast<AAITankMaster>(Tank->GetController()) : nullptr;
		const UTrackPathFollowingComponent* PathFollowing = IsValid(Controller)
			                                                    ? Cast<UTrackPathFollowingComponent>(
				                                                    Controller->GetPathFollowingComponent())
			                                                    : nullptr;
		NavLineRepaths += IsValid(PathFollowing) ? PathFollowing->GetVehicleAvoidanceState().NavLineRepaths : 0;
	}
	return NavLineRepaths;
}

void UVehicleBaseNavTestSubsystem::EvaluateTraining()
{
	using namespace VehicleBaseNavTestPrivate;
	for (const FVehicleBaseNavTestTrainer& TestTrainer : M_Trainers)
	{
		if (not TestTrainer.bQueued)
		{
			continue;
		}
		Check(TestTrainer.TrainedUnit.IsValid(), TEXT("trained_vehicle_spawned"), TestTrainer.Label);
		const ATankMaster* TrainedTank = Cast<ATankMaster>(TestTrainer.TrainedUnit.Get());
		if (IsValid(TrainedTank) && TestTrainer.ReachedExitGoalSeconds < 0.f)
		{
			UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV stalled %s unit at %s on_nav=%d %s"),
			       *TestTrainer.Label, *(TrainedTank->GetActorLocation() - M_Anchor).ToCompactString(),
			       GetIsOnOwnNavMesh(*TrainedTank) ? 1 : 0, *DescribeDrivingState(*TrainedTank));
		}
		Check(TestTrainer.ReachedExitGoalSeconds >= 0.f, TEXT("trained_vehicle_drove_out_of_base"),
		      FString::Printf(TEXT("%s left_building_after=%.1f reached_open_ground_after=%.1f farthest=%.0f"),
		                      *TestTrainer.Label, TestTrainer.ClearedBuildingSeconds,
		                      TestTrainer.ReachedExitGoalSeconds, TestTrainer.FarthestFromSpawn));
	}
}

void UVehicleBaseNavTestSubsystem::CheckEveryExpansionClassFootprint()
{
	using namespace VehicleBaseNavTestPrivate;
	FARFilter Filter;
	Filter.PackagePaths.Add(FName(ExpansionBlueprintFolder));
	Filter.bRecursivePaths = true;
	Filter.ClassPaths.Add(UBlueprint::StaticClass()->GetClassPathName());
	TArray<FAssetData> Blueprints;
	IAssetRegistry::GetChecked().GetAssets(Filter, Blueprints);
	int32 CheckedCount = 0;
	for (const FAssetData& Blueprint : Blueprints)
	{
		FString ClassName;
		UStaticMesh* BuildingMesh = nullptr;
		FVector MeshScale = FVector::OneVector;
		if (not GetExpansionBuildingMesh(Blueprint, ClassName, BuildingMesh, MeshScale))
		{
			continue;
		}
		TArray<FRTSNavFootprintPiece> Pieces;
		const FBox MeshBounds = BuildMeshFootprintPieces(*BuildingMesh, MeshScale, Pieces);
		const double MeshGroundArea = MeshBounds.GetSize().X * MeshBounds.GetSize().Y;
		if (MeshGroundArea < MinMeshGroundArea)
		{
			continue;
		}
		// Modelled in its owner's frame on top of it (a roof office): the owner's footprint covers the ground.
		if (MeshBounds.Min.Z > FRTSNavFootprintBuildSettings().MaxBottomAboveGround)
		{
			UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV raised_on_owner %s mesh=%s bottom=%.0f"),
			       *ClassName, *BuildingMesh->GetName(), MeshBounds.Min.Z);
			continue;
		}
		++CheckedCount;
		double PieceArea = 0.0;
		for (const FRTSNavFootprintPiece& Piece : Pieces)
		{
			PieceArea += RTSVehicleNavFootprintGeometry::GetPolygonArea(Piece.Polygon);
		}
		const double Coverage = PieceArea / MeshGroundArea;
		const FString Details = FString::Printf(TEXT("%s mesh=%s pieces=%d coverage=%.2f"), *ClassName,
		                                        *BuildingMesh->GetName(), Pieces.Num(), Coverage);
		Check(Pieces.Num() > 0, TEXT("expansion_class_has_footprint"), Details);
		if (Pieces.Num() > 0 && Coverage < LowFootprintCoverage)
		{
			UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV low_coverage %s"), *Details);
		}
	}
	Check(CheckedCount > 0, TEXT("expansion_classes_found"), FString::Printf(TEXT("checked=%d"), CheckedCount));
}

bool UVehicleBaseNavTestSubsystem::GetExpansionBuildingMesh(const FAssetData& Blueprint, FString& OutClassName,
                                                            UStaticMesh*& OutMesh, FVector& OutScale) const
{
	using namespace VehicleBaseNavTestPrivate;
	FString NativeParentPath;
	FString GeneratedClassPath;
	if (not Blueprint.GetTagValue(FBlueprintTags::NativeParentClassPath, NativeParentPath)
		|| FPackageName::ExportTextPathToObjectPath(NativeParentPath) != BuildingExpansionClassPath
		|| not Blueprint.GetTagValue(FBlueprintTags::GeneratedClassPath, GeneratedClassPath))
	{
		return false;
	}
	const UClass* ExpansionClass = LoadClass<ABuildingExpansion>(
		nullptr, *FPackageName::ExportTextPathToObjectPath(GeneratedClassPath));
	if (not IsValid(ExpansionClass) || ExpansionClass->HasAnyClassFlags(CLASS_Abstract))
	{
		return false;
	}
	OutClassName = ExpansionClass->GetName();
	const ABuildingExpansion* DefaultExpansion = ExpansionClass->GetDefaultObject<ABuildingExpansion>();
	const UStaticMeshComponent* MeshComponent = IsValid(DefaultExpansion)
		                                            ? DefaultExpansion->GetBuildingMeshComponent()
		                                            : nullptr;
	OutMesh = IsValid(MeshComponent) ? MeshComponent->GetStaticMesh() : nullptr;
	if (not IsValid(OutMesh))
	{
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV no_building_mesh %s"), *OutClassName);
		return false;
	}
	OutScale = MeshComponent->GetRelativeScale3D();
	return true;
}

FBox UVehicleBaseNavTestSubsystem::BuildMeshFootprintPieces(UStaticMesh& Mesh, const FVector& Scale,
                                                              TArray<FRTSNavFootprintPiece>& OutPieces)
{
	UStaticMeshComponent* MeshProbe = NewObject<UStaticMeshComponent>(this);
	MeshProbe->SetStaticMesh(&Mesh);
	MeshProbe->SetWorldTransform(FTransform(FQuat::Identity, FVector::ZeroVector, Scale));
	// Default settings are the component's own; unpadded, so the area compares with the mesh bounds.
	const FRTSNavFootprintBuildSettings Settings;
	RTSVehicleNavFootprintGeometry::AppendComponentPieces(*MeshProbe, Settings, OutPieces);
	const FBox MeshBounds = MeshProbe->CalcBounds(MeshProbe->GetComponentTransform()).GetBox();
	MeshProbe->MarkAsGarbage();
	return MeshBounds;
}

// ---------------------------------------------------------------------------------------------------------------
// HQ pack-up
// ---------------------------------------------------------------------------------------------------------------

// ---------------------------------------------------------------------------------------------------------------
// Harvest loop
// ---------------------------------------------------------------------------------------------------------------

void UVehicleBaseNavTestSubsystem::StartHarvestLoop()
{
	using namespace VehicleBaseNavTestPrivate;
	for (int32 FieldIndex = 0; FieldIndex < static_cast<int32>(UE_ARRAY_COUNT(HqFieldOffsets)); ++FieldIndex)
	{
		SpawnHarvesterAtField(RadixiteFieldClassPath, HqFieldOffsets[FieldIndex], TEXT("hq"),
		                      FString::Printf(TEXT("harvester_hq_%d"), FieldIndex));
	}
	SpawnHarvesterAtField(RadixiteFieldClassPath, RefineryFieldOffset, TEXT("refinery"), TEXT("harvester_refinery"));
	SpawnHarvesterAtField(MetalFieldClassPath, MetalDepotFieldOffset, TEXT("metal_depot"),
	                      TEXT("harvester_metal_depot"));
	EmptyDropOffStores();
	UGameplayStatics::SetGlobalTimeDilation(this, HarvestLoopTimeDilation);
	EnterStage(EVehicleBaseNavTestStage::HarvestLoop);
}

void UVehicleBaseNavTestSubsystem::SpawnHarvesterAtField(const TCHAR* FieldClassPath, const FVector2D& FieldOffset,
                                                         const FString& ExpectedBuilding, const FString& Label)
{
	using namespace VehicleBaseNavTestPrivate;
	UWorld* World = GetWorld();
	UClass* FieldClass = LoadClass<AActor>(nullptr, FieldClassPath);
	if (not IsValid(FieldClass))
	{
		Check(false, TEXT("harvest_field_class_loaded"), FieldClassPath);
		return;
	}
	FActorSpawnParameters FieldSpawn;
	FieldSpawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	AActor* Field = World->SpawnActor<AActor>(FieldClass, FTransform(GetGroundPoint(FieldOffset)), FieldSpawn);
	const FVector2D TowardsBase = (-FieldOffset).GetSafeNormal();
	const FVector Start = GetGroundPoint(FieldOffset + TowardsBase * HarvesterStartFromField);
	ATankMaster* Tank = Cast<ATankMaster>(FGrenadeTestHelpers::SpawnUnitForPlayer(
		*World, HarvesterClassPath, FTransform(FVector(TowardsBase, 0.f).Rotation(), Start), PlayerIndex));
	UHarvester* Harvester = IsValid(Tank) ? Tank->FindComponentByClass<UHarvester>() : nullptr;
	Check(IsValid(Field) && IsValid(Harvester), TEXT("harvester_and_field_spawned"), Label);
	if (not IsValid(Field) || not IsValid(Harvester))
	{
		return;
	}
	FVehicleBaseNavTestHarvester& TestHarvester = M_Harvesters.AddDefaulted_GetRef();
	TestHarvester.Drive.Vehicle = Tank;
	TestHarvester.Drive.Label = Label;
	TestHarvester.Harvester = Harvester;
	TestHarvester.Field = Field;
	TestHarvester.ExpectedBuilding = ExpectedBuilding;
}

void UVehicleBaseNavTestSubsystem::EmptyDropOffStores() const
{
	for (const TWeakObjectPtr<ANomadicVehicle>& Nomadic : M_Nomadics)
	{
		UResourceDropOff* DropOff = Nomadic.IsValid() ? Nomadic->GetResourceDropOff() : nullptr;
		if (not IsValid(DropOff))
		{
			continue;
		}
		for (const ERTSResourceType Resource : {ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal})
		{
			const int32 Stored = DropOff->GetDropOffAmountStored(Resource);
			if (Stored > 0)
			{
				DropOff->RemoveResources(Resource, Stored);
			}
		}
	}
}

void UVehicleBaseNavTestSubsystem::TickHarvestLoop()
{
	using namespace VehicleBaseNavTestPrivate;
	if (GetStageGameElapsed() < HarvestLoopSettleSeconds)
	{
		return;
	}
	for (FVehicleBaseNavTestHarvester& TestHarvester : M_Harvesters)
	{
		SampleHarvester(TestHarvester);
	}
	if (not GetIsHarvestLoopDone() && GetStageGameElapsed() < HarvestLoopTimeoutSeconds)
	{
		return;
	}
	EvaluateHarvestLoop();
	StartHqPackUp();
}

void UVehicleBaseNavTestSubsystem::SampleHarvester(FVehicleBaseNavTestHarvester& TestHarvester)
{
	using namespace VehicleBaseNavTestPrivate;
	ATankMaster* Tank = TestHarvester.Drive.Vehicle.Get();
	const UHarvester* Harvester = TestHarvester.Harvester.Get();
	if (not IsValid(Tank) || not IsValid(Harvester))
	{
		return;
	}
	if (not TestHarvester.Drive.Footprint.GetIsValid())
	{
		TestHarvester.Drive.Footprint = RTSVehicleFootprint::BuildFromChassisMesh(Tank->GetTankMesh());
	}
	if (not TestHarvester.bOrdered)
	{
		TestHarvester.bOrdered = true;
		ICommands* Commands = Tank;
		const ECommandQueueError Error = Commands->HarvestResource(TestHarvester.Field.Get(), true);
		Check(Error == ECommandQueueError::NoError, TEXT("harvest_ordered"), TestHarvester.Drive.Label);
	}
	const EHarvesterAIAction Status = Harvester->MapTest_GetHarvestStatus();
	const EHarvesterAIAction LastStatus = static_cast<EHarvesterAIAction>(TestHarvester.LastStatus);
	if (static_cast<uint8>(Status) != TestHarvester.LastStatus)
	{
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV harvester %s t=%.1f %s at=%s"),
		       *TestHarvester.Drive.Label, GetStageGameElapsed(), *GetStringHarvesterAIStatus(Status),
		       *(Tank->GetActorLocation() - M_Anchor).ToCompactString());
		if (Status == EHarvesterAIAction::CraneUnloading)
		{
			TestHarvester.LastDockLocation = Tank->GetActorLocation();
			TestHarvester.CraneBuildings.Add(GetDropOffBuildingLabel(Harvester->MapTest_GetTargetDropOff()));
			CheckDockedHullInPreviewDropOffArea(TestHarvester);
		}
		if (LastStatus == EHarvesterAIAction::CraneUnloading)
		{
			int32 CargoLeft = 0;
			ERTSResourceType Resource = ERTSResourceType::Resource_None;
			(void)Harvester->GetMaxCapacityForTargetResource(CargoLeft, Resource);
			TestHarvester.CraneUnloads += CargoLeft == 0 ? 1 : 0;
			TestHarvester.LastUnloadEndSeconds = GetStageGameElapsed();
		}
		const bool bHarvesting = Status == EHarvesterAIAction::HarvestResource
			|| Status == EHarvesterAIAction::PlayHarvestAnimation;
		if (bHarvesting && TestHarvester.LastUnloadEndSeconds >= 0.f)
		{
			++TestHarvester.ReturnsToField;
			TestHarvester.WorstSecondsBackToField = FMath::Max(TestHarvester.WorstSecondsBackToField,
			                                                   GetStageGameElapsed() - TestHarvester.LastUnloadEndSeconds);
			TestHarvester.LastUnloadEndSeconds = -1.f;
		}
		TestHarvester.UnstuckMoves += Status == EHarvesterAIAction::UnstuckTowardsResource
		                              || Status == EHarvesterAIAction::UnstuckTowardsDropOff
			                              ? 1
			                              : 0;
		TestHarvester.OldDropOffs += Status == EHarvesterAIAction::DropOff ? 1 : 0;
		TestHarvester.LastStatus = static_cast<uint8>(Status);
	}
	// Docked, and on its way into or out of the bay, the hull stands under the crane, inside the building's bounds.
	const bool bInBay = Status == EHarvesterAIAction::ReverseIntoUnloadBay
		|| Status == EHarvesterAIAction::CraneUnloading
		|| (not TestHarvester.LastDockLocation.IsZero()
			&& FVector::DistSquared2D(Tank->GetActorLocation(), TestHarvester.LastDockLocation)
			< FMath::Square(BayLeaveExcuseDistance));
	if (bInBay || not TestHarvester.Drive.Footprint.GetIsValid())
	{
		return;
	}
	const float ClipDepthBefore = TestHarvester.Drive.WorstClipDepth;
	SampleVehicleClip(TestHarvester.Drive);
	RecordDrivingHistory(TestHarvester.Drive, ClipDepthBefore);
}

bool UVehicleBaseNavTestSubsystem::GetIsHarvestLoopDone() const
{
	using namespace VehicleBaseNavTestPrivate;
	for (const FVehicleBaseNavTestHarvester& TestHarvester : M_Harvesters)
	{
		if (TestHarvester.CraneUnloads < RequiredCraneUnloads || TestHarvester.ReturnsToField < 1)
		{
			return false;
		}
	}
	return true;
}

void UVehicleBaseNavTestSubsystem::EvaluateHarvestLoop()
{
	using namespace VehicleBaseNavTestPrivate;
	TSet<FString> CranesUsed;
	for (const FVehicleBaseNavTestHarvester& TestHarvester : M_Harvesters)
	{
		const FString& Label = TestHarvester.Drive.Label;
		CranesUsed.Append(TestHarvester.CraneBuildings);
		const FString Cranes = FString::Join(TestHarvester.CraneBuildings.Array(), TEXT(","));
		Check(TestHarvester.CraneUnloads >= RequiredCraneUnloads && TestHarvester.ReturnsToField >= 1,
		      TEXT("harvester_unloaded_and_went_back_to_harvest"),
		      FString::Printf(TEXT("%s crane_unloads=%d back_to_field=%d worst_back_s=%.1f old_drop_offs=%d cranes=%s"),
		                      *Label, TestHarvester.CraneUnloads, TestHarvester.ReturnsToField,
		                      TestHarvester.WorstSecondsBackToField, TestHarvester.OldDropOffs, *Cranes));
		Check(TestHarvester.CraneBuildings.Contains(TestHarvester.ExpectedBuilding), TEXT("harvester_used_its_crane"),
		      FString::Printf(TEXT("%s expected=%s used=%s"), *Label, *TestHarvester.ExpectedBuilding, *Cranes));
		Check(TestHarvester.UnstuckMoves == 0, TEXT("harvester_never_stuck"),
		      FString::Printf(TEXT("%s unstuck_moves=%d"), *Label, TestHarvester.UnstuckMoves));
		Check(TestHarvester.Drive.WorstClipDepth < ClipFailDepth, TEXT("harvester_hull_stayed_out_of_buildings"),
		      FString::Printf(TEXT("%s depth=%.0f %s"), *Label, TestHarvester.Drive.WorstClipDepth,
		                      *TestHarvester.Drive.WorstClipObstacle));
	}
	for (const TCHAR* Building : {TEXT("hq"), TEXT("refinery"), TEXT("metal_depot")})
	{
		Check(CranesUsed.Contains(Building), TEXT("crane_unloaded_a_harvester"), Building);
	}
	// Off the stage: the HQ packs up next and its probes must not find a harvester in the way.
	for (const FVehicleBaseNavTestHarvester& TestHarvester : M_Harvesters)
	{
		if (TestHarvester.Drive.Vehicle.IsValid())
		{
			TestHarvester.Drive.Vehicle->Destroy();
		}
	}
}

FString UVehicleBaseNavTestSubsystem::GetDropOffBuildingLabel(const UResourceDropOff* DropOff) const
{
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		const ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		if (IsValid(Nomadic) && IsValid(DropOff) && Nomadic->GetResourceDropOff() == DropOff)
		{
			return M_NomadicLabels[NomadicIndex];
		}
	}
	return TEXT("unknown");
}

void UVehicleBaseNavTestSubsystem::StartHqPackUp()
{
	using namespace VehicleBaseNavTestPrivate;
	ANomadicVehicle* Hq = M_Hq.Get();
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Hq) || not IsValid(Controller))
	{
		FailAndFinish(TEXT("hq_valid_for_pack_up"));
		return;
	}
	M_HqPackUpProbes.Reset();
	M_HqPackUpExpansions.Reset();
	AddPackUpProbes(*Hq);
	for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : M_Expansions)
	{
		if (Expansion.IsValid() && Expansion->GetBuildingExpansionOwner().GetObject() == Hq)
		{
			M_HqPackUpExpansions.Add(Expansion);
			AddPackUpProbes(*Expansion);
		}
	}
	Check(M_HqPackUpProbes.Num() > 0 && M_HqPackUpExpansions.Num() > 0, TEXT("hq_pack_up_setup"),
	      FString::Printf(TEXT("probes=%d expansions=%d"), M_HqPackUpProbes.Num(), M_HqPackUpExpansions.Num()));
	M_HqTruckSeconds = -1.f;
	UGameplayStatics::SetGlobalTimeDilation(this, SetupTimeDilation);
	Controller->ConvertBackToVehicle(Hq);
	EnterStage(EVehicleBaseNavTestStage::WaitingForHqPackUp);
}

void UVehicleBaseNavTestSubsystem::AddPackUpProbes(const AActor& Building)
{
	using namespace VehicleBaseNavTestPrivate;
	const URTSVehicleNavFootprintComponent* Footprint = Building.FindComponentByClass<
		URTSVehicleNavFootprintComponent>();
	if (not IsValid(Footprint))
	{
		return;
	}
	for (const FRTSNavFootprintPiece& Piece : Footprint->GetFootprintPieces())
	{
		if (RTSVehicleNavFootprintGeometry::GetPolygonArea(Piece.Polygon) < MinProbePieceArea)
		{
			continue;
		}
		FVector2D Centroid = FVector2D::ZeroVector;
		for (const FVector2D& Point : Piece.Polygon)
		{
			Centroid += Point;
		}
		Centroid /= Piece.Polygon.Num();
		M_HqPackUpProbes.Add(FVector(Centroid, GetGroundPoint(Centroid - FVector2D(M_Anchor)).Z));
	}
}

void UVehicleBaseNavTestSubsystem::TickWaitingForHqPackUp()
{
	using namespace VehicleBaseNavTestPrivate;
	const ANomadicVehicle* Hq = M_Hq.Get();
	if (not IsValid(Hq) || not Hq->GetIsInTruckMode())
	{
		if (GetStageElapsed() > HqPackUpTimeoutSeconds)
		{
			FailAndFinish(TEXT("hq_packed_up"), FString::Printf(
				              TEXT("status=%d"), IsValid(Hq) ? static_cast<int32>(Hq->GetNomadicStatus()) : -1));
		}
		return;
	}
	if (M_HqTruckSeconds < 0.f)
	{
		M_HqTruckSeconds = GetNow();
		UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
		return;
	}
	if (GetNow() - M_HqTruckSeconds < NavRebuildSeconds)
	{
		return;
	}
	CheckGroundOpenAfterHqPackUp();
	Finish();
}

void UVehicleBaseNavTestSubsystem::CheckGroundOpenAfterHqPackUp()
{
	using namespace VehicleBaseNavTestPrivate;
	const int32 StandingExpansions = M_HqPackUpExpansions.FilterByPredicate(
		[](const TWeakObjectPtr<ABuildingExpansion>& Expansion) { return Expansion.IsValid(); }).Num();
	Check(StandingExpansions == 0, TEXT("hq_expansions_removed_on_pack_up"),
	      FString::Printf(TEXT("standing=%d of %d"), StandingExpansions, M_HqPackUpExpansions.Num()));
	const URTSVehicleNavFootprintComponent* HqFootprint = M_Hq.IsValid()
		                                                      ? M_Hq->FindComponentByClass<
			                                                      URTSVehicleNavFootprintComponent>()
		                                                      : nullptr;
	Check(not IsValid(HqFootprint) || not HqFootprint->GetIsFootprintEnabled(), TEXT("packed_hq_footprint_off"));
	const TArray<FRTSNavFootprintPiece> StandingPieces = GetStandingFootprintPieces();
	TArray<FVector> Probes;
	for (const FVector& Probe : M_HqPackUpProbes)
	{
		if (not GetIsNearAnyPiece(FVector2D(Probe), StandingPieces, PackUpProbeClearance))
		{
			Probes.Add(Probe);
		}
	}
	for (const ERTSNavAgents Agent : VehicleAgents)
	{
		int32 WalkableCount = 0;
		for (const FVector& Probe : Probes)
		{
			FVector Projected;
			WalkableCount += ProjectForAgent(Agent, Probe, BlockedProbeExtent, Projected) ? 1 : 0;
		}
		Check(Probes.Num() > 0 && WalkableCount == Probes.Num(), TEXT("hq_ground_open_after_pack_up"),
		      FString::Printf(TEXT("%s walkable=%d/%d skipped_near_other_buildings=%d"),
		                      *GetAgentName(Agent).ToString(), WalkableCount, Probes.Num(),
		                      M_HqPackUpProbes.Num() - Probes.Num()));
	}
}

TArray<FRTSNavFootprintPiece> UVehicleBaseNavTestSubsystem::GetStandingFootprintPieces() const
{
	TArray<const AActor*> Buildings;
	for (const TWeakObjectPtr<ANomadicVehicle>& Nomadic : M_Nomadics)
	{
		Buildings.Add(Nomadic.Get());
	}
	for (const TWeakObjectPtr<ABuildingExpansion>& Expansion : M_Expansions)
	{
		Buildings.Add(Expansion.Get());
	}
	TArray<FRTSNavFootprintPiece> Pieces;
	for (const AActor* Building : Buildings)
	{
		const URTSVehicleNavFootprintComponent* Footprint = IsValid(Building)
			                                                    ? Building->FindComponentByClass<
				                                                    URTSVehicleNavFootprintComponent>()
			                                                    : nullptr;
		if (IsValid(Footprint) && Footprint->GetIsFootprintEnabled())
		{
			Pieces.Append(Footprint->GetFootprintPieces());
		}
	}
	return Pieces;
}

// ---------------------------------------------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------------------------------------------

bool UVehicleBaseNavTestSubsystem::StartGameAndGetIsReady() const
{
	ACPPController* Controller = GetPlayerController();
	if (not IsValid(Controller))
	{
		return false;
	}
	// The map boots paused behind the start-game widget; start it as the player's "Press To Start" does.
	UPlayerStartGameControl* StartGameControl = Controller->FindComponentByClass<UPlayerStartGameControl>();
	if (IsValid(StartGameControl) && StartGameControl->GetIsWaitingForPlayerToStart())
	{
		StartGameControl->PlayerStartedGame();
	}
	if (Controller->GetIsGameOnPause())
	{
		Controller->PauseGame(ERTSPauseGameOptions::ForceUnpause);
	}
	return true;
}

void UVehicleBaseNavTestSubsystem::GivePlayerResources() const
{
	using namespace VehicleBaseNavTestPrivate;
	const ACPPController* Controller = GetPlayerController();
	UPlayerResourceManager* Resources = IsValid(Controller) ? Controller->GetPlayerResourceManager() : nullptr;
	if (not IsValid(Resources))
	{
		return;
	}
	const TArray<ERTSResourceType> ResourceTypes = {
		ERTSResourceType::Resource_Radixite, ERTSResourceType::Resource_Metal, ERTSResourceType::Resource_VehicleParts,
		ERTSResourceType::Resource_Fuel, ERTSResourceType::Resource_Ammo, ERTSResourceType::Resource_Intel,
		ERTSResourceType::Blueprint_Weapon, ERTSResourceType::Blueprint_Vehicle, ERTSResourceType::Blueprint_Energy,
		ERTSResourceType::Blueprint_Construction,
	};
	for (const ERTSResourceType ResourceType : ResourceTypes)
	{
		Resources->CheatAddStorage(ResourceType, TestResourceAmount);
		Resources->AddResource(ResourceType, TestResourceAmount);
	}
}

ACPPController* UVehicleBaseNavTestSubsystem::GetPlayerController() const
{
	return FRTS_Statics::GetRTSController(GetWorld());
}

// ---------------------------------------------------------------------------------------------------------------
// Placement preview markers
// ---------------------------------------------------------------------------------------------------------------

void UVehicleBaseNavTestSubsystem::CapturePreviewMarkers(const int32 NomadicIndex)
{
	if (not M_Nomadics.IsValidIndex(NomadicIndex) || not M_PreviewMarkers.IsValidIndex(NomadicIndex))
	{
		return;
	}
	const ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
	FVehicleBaseNavTestPreviewMarkers& Captured = M_PreviewMarkers[NomadicIndex];
	if (Captured.bCaptured || not IsValid(Nomadic) || Nomadic->GetNomadicStatus() != ENomadStatus::Truck)
	{
		return;
	}
	Captured.bCaptured = true;
	// TryDeployNomadic places the building on the truck's own spot and yaw, as the preview would.
	Captured.PreviewPose = FTransform(FRotator(0.f, Nomadic->GetActorRotation().Yaw, 0.f), Nomadic->GetActorLocation());
	FNomadicPreviewAttachments::AddBuildingMarkers(*Nomadic, Captured.Markers);
	const FNomadicPreviewTrainingExit& Exit = Captured.Markers.TrainingExit;
	UE_LOG(LogRTSVehicleBaseNav, Display,
	       TEXT("RTS_VEHICLE_BASE_NAV preview_markers %s drop_off_areas=%d exit=%d spawn=%s tail=%s dir=%s"),
	       *M_NomadicLabels[NomadicIndex], Captured.Markers.DropOffAreas.Num(), Exit.bIsSet ? 1 : 0,
	       *Exit.SpawnPoint.ToString(), *Exit.ArrowTail.ToString(), *Exit.Direction.ToString());
	for (const FNomadicPreviewDropOffArea& Area : Captured.Markers.DropOffAreas)
	{
		UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV preview_drop_off_area %s center=%s yaw=%.0f size=%s"),
		       *M_NomadicLabels[NomadicIndex], *Area.Center.ToString(), Area.Yaw, *Area.Size.ToString());
	}
}

void UVehicleBaseNavTestSubsystem::CheckPreviewMarkers()
{
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		const ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		if (not IsValid(Nomadic) || Nomadic->GetNomadicStatus() != ENomadStatus::Building)
		{
			continue;
		}
		Check(M_PreviewMarkers.IsValidIndex(NomadicIndex) && M_PreviewMarkers[NomadicIndex].bCaptured,
		      TEXT("preview_markers_captured_as_truck"), M_NomadicLabels[NomadicIndex]);
		CheckPreviewTrainingExit(NomadicIndex);
		CheckPreviewDropOffAreas(NomadicIndex);
	}
}

void UVehicleBaseNavTestSubsystem::CheckPreviewTrainingExit(const int32 NomadicIndex)
{
	using namespace VehicleBaseNavTestPrivate;
	ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
	const UTrainerComponent* Trainer = Nomadic->GetTrainerComponent();
	if (not IsValid(Trainer) || not M_PreviewMarkers.IsValidIndex(NomadicIndex))
	{
		return;
	}
	const FString& Label = M_NomadicLabels[NomadicIndex];
	const FVehicleBaseNavTestPreviewMarkers& Captured = M_PreviewMarkers[NomadicIndex];
	const FTrainerSettings Settings = Trainer->GetTrainerSettings();
	const UMeshComponent* TrainingMesh = Settings.TrainingMesh;
	const bool bHasLiveSpawn = IsValid(TrainingMesh) && TrainingMesh->DoesSocketExist(Settings.SpawnSocketName);
	Check(Captured.Markers.TrainingExit.bIsSet, TEXT("preview_training_area_found"),
	      FString::Printf(TEXT("%s spawn_socket=%s training_mesh=%s"), *Label, *Settings.SpawnSocketName.ToString(),
	                      IsValid(TrainingMesh) ? *TrainingMesh->GetName() : TEXT("none")));
	if (not Captured.Markers.TrainingExit.bIsSet || not bHasLiveSpawn)
	{
		return;
	}
	const FNomadicPreviewTrainingExit& Exit = Captured.Markers.TrainingExit;
	const FVector LiveSpawn = TrainingMesh->GetSocketLocation(Settings.SpawnSocketName);
	const FVector PreviewSpawn = Captured.PreviewPose.TransformPosition(FVector(Exit.SpawnPoint, 0.f));
	const float SpawnOffset = FVector::Dist2D(LiveSpawn, PreviewSpawn);
	Check(SpawnOffset <= MaxPreviewSpawnOffset, TEXT("preview_training_area_at_live_spawn_socket"),
	      FString::Printf(TEXT("%s offset=%.0f training_mesh=%s"), *Label, SpawnOffset, *TrainingMesh->GetName()));
	if (not TrainingMesh->DoesSocketExist(Settings.DefaultWayPointSocketName))
	{
		return;
	}
	const FVector2D LiveToWayPoint(TrainingMesh->GetSocketLocation(Settings.DefaultWayPointSocketName) - LiveSpawn);
	if (LiveToWayPoint.Size() < MinPreviewExitCompareLength)
	{
		return;
	}
	const FVector2D PreviewDirection(Captured.PreviewPose.TransformVectorNoScale(FVector(Exit.Direction, 0.f)));
	const float DirectionDot = FVector2D::DotProduct(PreviewDirection.GetSafeNormal(), LiveToWayPoint.GetSafeNormal());
	Check(DirectionDot >= MinPreviewExitDirectionDot, TEXT("preview_training_area_points_to_rally_point"),
	      FString::Printf(TEXT("%s dot=%.3f"), *Label, DirectionDot));
}

void UVehicleBaseNavTestSubsystem::CheckPreviewDropOffAreas(const int32 NomadicIndex)
{
	using namespace VehicleBaseNavTestPrivate;
	const ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
	const UResourceDropOff* DropOff = Nomadic->GetResourceDropOff();
	if (not IsValid(DropOff) || not M_PreviewMarkers.IsValidIndex(NomadicIndex))
	{
		return;
	}
	const FString& Label = M_NomadicLabels[NomadicIndex];
	const TArray<FNomadicPreviewDropOffArea>& Areas = M_PreviewMarkers[NomadicIndex].Markers.DropOffAreas;
	Check(Areas.Num() > 0, TEXT("preview_drop_off_area_found"),
	      FString::Printf(TEXT("%s socket=%s station=%d"), *Label, *DropOff->GetDropOffSocketName().ToString(),
	                      Nomadic->GetUnloadStationClass() ? 1 : 0));
	const AResourceUnloadStation* Station = DropOff->GetUnloadStation();
	if (not IsValid(Station))
	{
		const float Overhang = GetOverhangPastPreviewDropOffArea(
			NomadicIndex, {DropOff->GetDropOffLocationNotThreadSafe()});
		Check(Overhang <= 0.f, TEXT("preview_drop_off_area_on_live_drop_off_point"),
		      FString::Printf(TEXT("%s overhang=%.0f"), *Label, Overhang));
		return;
	}
	const TArray<FUnloadBaySettings>& Bays = Station->GetBaySettings();
	Check(Areas.Num() == Bays.Num(), TEXT("preview_drop_off_area_per_unload_bay"),
	      FString::Printf(TEXT("%s areas=%d bays=%d"), *Label, Areas.Num(), Bays.Num()));
	const FTransform StationTransform(Station->GetActorRotation(), Station->GetActorLocation());
	for (int32 BayIndex = 0; BayIndex < Bays.Num(); ++BayIndex)
	{
		const FVector PickWorld = StationTransform.TransformPosition(Bays[BayIndex].PickPoint);
		const float Overhang = GetOverhangPastPreviewDropOffArea(NomadicIndex, {PickWorld});
		Check(Overhang <= 0.f, TEXT("preview_drop_off_area_on_live_unload_bay"),
		      FString::Printf(TEXT("%s bay=%d overhang=%.0f"), *Label, BayIndex, Overhang));
	}
}

void UVehicleBaseNavTestSubsystem::CheckDockedHullInPreviewDropOffArea(const FVehicleBaseNavTestHarvester& TestHarvester)
{
	using namespace VehicleBaseNavTestPrivate;
	const ATankMaster* Tank = TestHarvester.Drive.Vehicle.Get();
	const UHarvester* Harvester = TestHarvester.Harvester.Get();
	if (not IsValid(Tank) || not IsValid(Harvester) || not IsValid(Tank->GetTankMesh()))
	{
		return;
	}
	const int32 NomadicIndex = GetNomadicIndexOfDropOff(Harvester->MapTest_GetTargetDropOff());
	if (NomadicIndex == INDEX_NONE)
	{
		return;
	}
	const USkeletalMeshComponent* Hull = Tank->GetTankMesh();
	const FBox LocalHull = Hull->CalcLocalBounds().GetBox();
	const FTransform& HullTransform = Hull->GetComponentTransform();
	// The hull's centre first: it picks the area; then the four footprint corners.
	TArray<FVector> HullPoints = {Tank->GetActorLocation()};
	for (const double CornerX : {LocalHull.Min.X, LocalHull.Max.X})
	{
		for (const double CornerY : {LocalHull.Min.Y, LocalHull.Max.Y})
		{
			HullPoints.Add(HullTransform.TransformPosition(FVector(CornerX, CornerY, 0.f)));
		}
	}
	const float Overhang = GetOverhangPastPreviewDropOffArea(NomadicIndex, HullPoints);
	Check(Overhang <= MaxDockedHullOverhang, TEXT("docked_hull_inside_preview_drop_off_area"),
	      FString::Printf(TEXT("%s at=%s overhang=%.0f hull=%s"), *TestHarvester.Drive.Label,
	                      *M_NomadicLabels[NomadicIndex], Overhang, *LocalHull.GetSize().ToCompactString()));
}

float UVehicleBaseNavTestSubsystem::GetOverhangPastPreviewDropOffArea(const int32 NomadicIndex,
                                                                    const TArray<FVector>& Points) const
{
	using namespace VehicleBaseNavTestPrivate;
	if (not M_PreviewMarkers.IsValidIndex(NomadicIndex) || Points.IsEmpty())
	{
		return OutsideEveryAreaOverhang;
	}
	const FVehicleBaseNavTestPreviewMarkers& Captured = M_PreviewMarkers[NomadicIndex];
	for (const FNomadicPreviewDropOffArea& Area : Captured.Markers.DropOffAreas)
	{
		const FTransform AreaTransform = FTransform(FRotator(0.f, Area.Yaw, 0.f), FVector(Area.Center, 0.f))
			* Captured.PreviewPose;
		const FVector2D Half = Area.Size * 0.5f;
		const FVector FirstLocal = AreaTransform.InverseTransformPosition(Points[0]);
		if (FMath::Abs(FirstLocal.X) > Half.X || FMath::Abs(FirstLocal.Y) > Half.Y)
		{
			continue;
		}
		float WorstOverhang = -TNumericLimits<float>::Max();
		for (const FVector& Point : Points)
		{
			const FVector Local = AreaTransform.InverseTransformPosition(Point);
			WorstOverhang = FMath::Max(WorstOverhang, FMath::Max(FMath::Abs(Local.X) - Half.X,
			                                                     FMath::Abs(Local.Y) - Half.Y));
		}
		return WorstOverhang;
	}
	return OutsideEveryAreaOverhang;
}

void UVehicleBaseNavTestSubsystem::CheckRenderedPreviewMarkers(const ACPPConstructionPreview& Preview,
                                                               const float PreviewYaw)
{
	TArray<const USceneComponent*> AreaRoots;
	const USceneComponent* TrainingRoot = nullptr;
	Preview.MapTest_GetNomadicBuildingMarkers().GetShownMarkerRoots(AreaRoots, TrainingRoot);
	const TArray<FNomadicPreviewDropOffArea>& Areas = M_PreviewShotAttachments.DropOffAreas;
	Check(AreaRoots.Num() == Areas.Num(), TEXT("preview_rendered_drop_off_area_count"),
	      FString::Printf(TEXT("shown=%d markers=%d"), AreaRoots.Num(), Areas.Num()));
	// The deploy puts the truck root on the preview actor's location, turned to the preview yaw.
	const FTransform PreviewPose(FRotator(0.f, PreviewYaw, 0.f), Preview.GetActorLocation());
	for (int32 AreaIndex = 0; AreaIndex < AreaRoots.Num() && AreaIndex < Areas.Num(); ++AreaIndex)
	{
		CheckRenderedPreviewMarkerRoot(AreaRoots[AreaIndex], PreviewPose, Areas[AreaIndex].Center,
		                               Areas[AreaIndex].Yaw, FString::Printf(TEXT("drop_off_area=%d"), AreaIndex));
	}
	const FNomadicPreviewTrainingExit& Exit = M_PreviewShotAttachments.TrainingExit;
	Check((TrainingRoot != nullptr) == Exit.bIsSet, TEXT("preview_rendered_training_area_shown"),
	      FString::Printf(TEXT("shown=%d marker=%d"), TrainingRoot != nullptr, Exit.bIsSet));
	if (TrainingRoot == nullptr || not Exit.bIsSet)
	{
		return;
	}
	int32 VisibleShapes = 0;
	bool bHasTrainingLabel = false;
	for (const USceneComponent* Child : TrainingRoot->GetAttachChildren())
	{
		if (not IsValid(Child) || not Child->IsVisible())
		{
			continue;
		}
		if (const UTextRenderComponent* Label = Cast<UTextRenderComponent>(Child))
		{
			bHasTrainingLabel = Label->Text.EqualTo(NSLOCTEXT("PlacementMarkers", "Training", "TRAINING"));
		}
		VisibleShapes += Child->IsA<UStaticMeshComponent>() ? 1 : 0;
	}
	Check(bHasTrainingLabel && VisibleShapes == VehicleBaseNavTestPrivate::TrainingEdgeAndFillCount,
	      TEXT("preview_training_rectangle_label_and_edges"),
	      FString::Printf(TEXT("label=%d shapes=%d"), bHasTrainingLabel, VisibleShapes));
	const FVector2D Center = Exit.ArrowTail + Exit.Direction * VehicleBaseNavTestPrivate::TrainingHalfLength;
	CheckRenderedPreviewMarkerRoot(TrainingRoot, PreviewPose, Center,
	                               FVector(Exit.Direction, 0.f).Rotation().Yaw, TEXT("training_area"));
}

void UVehicleBaseNavTestSubsystem::CheckRenderedPreviewMarkerRoot(const USceneComponent* Root,
                                                                  const FTransform& PreviewPose,
                                                                  const FVector2D& ExpectedLocation,
                                                                  const float ExpectedYaw, const FString& Name)
{
	using namespace VehicleBaseNavTestPrivate;
	if (not IsValid(Root))
	{
		Check(false, TEXT("preview_rendered_marker_at_pose"), Name + TEXT(" root missing"));
		return;
	}
	const FVector Expected = PreviewPose.TransformPositionNoScale(FVector(ExpectedLocation, 0.f));
	const FVector Actual = Root->GetComponentLocation();
	const float Offset = FVector2D::Distance(FVector2D(Expected), FVector2D(Actual));
	const float YawError = FMath::Abs(FRotator::NormalizeAxis(
		Root->GetComponentRotation().Yaw - (PreviewPose.Rotator().Yaw + ExpectedYaw)));
	Check(Offset <= MaxRenderedMarkerOffset && YawError <= MaxRenderedMarkerYawError,
	      TEXT("preview_rendered_marker_at_pose"),
	      FString::Printf(TEXT("%s preview_yaw=%.0f offset=%.1f yaw_error=%.1f at=%s"), *Name,
	                      PreviewPose.Rotator().Yaw, Offset, YawError, *Actual.ToString()));
	FHitResult GroundHit;
	const FVector TraceStart(Actual.X, Actual.Y, Actual.Z + RenderedMarkerGroundTraceHalfHeight);
	const FVector TraceEnd(Actual.X, Actual.Y, Actual.Z - RenderedMarkerGroundTraceHalfHeight);
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VehicleBaseNavMarkerGround), false);
	QueryParams.AddIgnoredActor(Root->GetOwner());
	if (not GetWorld()->LineTraceSingleByChannel(GroundHit, TraceStart, TraceEnd, COLLISION_TRACE_LANDSCAPE,
	                                             QueryParams))
	{
		Check(false, TEXT("preview_rendered_marker_on_ground"), Name + TEXT(" no ground under marker"));
		return;
	}
	const float HeightAboveGround = Actual.Z - GroundHit.ImpactPoint.Z;
	Check(FMath::Abs(HeightAboveGround - RenderedMarkerHeightAboveGround) <= MaxRenderedMarkerHeightError,
	      TEXT("preview_rendered_marker_on_ground"),
	      FString::Printf(TEXT("%s height_above_ground=%.1f"), *Name, HeightAboveGround));
}

void UVehicleBaseNavTestSubsystem::SetFogDarkeningEnabled(const bool bEnabled) const
{
	for (TActorIterator<AFowManager> It(GetWorld()); It; ++It)
	{
		TArray<UPostProcessComponent*> PostProcesses;
		It->GetComponents<UPostProcessComponent>(PostProcesses);
		for (UPostProcessComponent* PostProcess : PostProcesses)
		{
			if (IsValid(PostProcess))
			{
				PostProcess->bEnabled = bEnabled;
			}
		}
	}
}

int32 UVehicleBaseNavTestSubsystem::GetNomadicIndexOfDropOff(const UResourceDropOff* DropOff) const
{
	for (int32 NomadicIndex = 0; NomadicIndex < M_Nomadics.Num(); ++NomadicIndex)
	{
		const ANomadicVehicle* Nomadic = M_Nomadics[NomadicIndex].Get();
		if (IsValid(Nomadic) && IsValid(DropOff) && Nomadic->GetResourceDropOff() == DropOff)
		{
			return NomadicIndex;
		}
	}
	return INDEX_NONE;
}

void UVehicleBaseNavTestSubsystem::Check(const bool bCondition, const FString& Description, const FString& Details)
{
	if (bCondition)
	{
		++M_PassedCheckCount;
	}
	else
	{
		++M_FailedCheckCount;
	}
	UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV CHECK %s %s %s"),
	       bCondition ? TEXT("PASS") : TEXT("FAIL"), *Description, *Details);
}

void UVehicleBaseNavTestSubsystem::EnterStage(const EVehicleBaseNavTestStage NewStage)
{
	M_Stage = NewStage;
	M_StageSeconds = GetNow();
	M_StageGameSeconds = GetGameNow();
	bM_StageActionDone = false;
}

float UVehicleBaseNavTestSubsystem::GetNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetRealTimeSeconds() : 0.f;
}

float UVehicleBaseNavTestSubsystem::GetGameNow() const
{
	const UWorld* World = GetWorld();
	return IsValid(World) ? World->GetTimeSeconds() : 0.f;
}

float UVehicleBaseNavTestSubsystem::GetStageElapsed() const
{
	return GetNow() - M_StageSeconds;
}

float UVehicleBaseNavTestSubsystem::GetStageGameElapsed() const
{
	return GetGameNow() - M_StageGameSeconds;
}

void UVehicleBaseNavTestSubsystem::FailAndFinish(const FString& Description, const FString& Details)
{
	Check(false, Description, Details);
	Finish();
}

void UVehicleBaseNavTestSubsystem::Finish()
{
	const bool bPassed = M_FailedCheckCount == 0 && M_PassedCheckCount > 0;
	UE_LOG(LogRTSVehicleBaseNav, Display, TEXT("RTS_VEHICLE_BASE_NAV RESULT %s passed=%d failed=%d"),
	       bPassed ? TEXT("PASS") : TEXT("FAIL"), M_PassedCheckCount, M_FailedCheckCount);
	EnterStage(EVehicleBaseNavTestStage::Finished);
	UGameplayStatics::SetGlobalTimeDilation(this, 1.f);
	FPlatformMisc::RequestExitWithStatus(false, bPassed ? 0 : 1);
}

#else

bool UVehicleBaseNavTestSubsystem::ShouldCreateSubsystem(UObject* Outer) const
{
	return false;
}

void UVehicleBaseNavTestSubsystem::Tick(const float DeltaTime)
{
}

TStatId UVehicleBaseNavTestSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UVehicleBaseNavTestSubsystem, STATGROUP_Tickables);
}

#endif
