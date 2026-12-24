// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ForgeMeltGround.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SplineComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "ForgeMeltActor.h"
#include "GameFramework/Pawn.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Environment/Splines/RoadSplineActor.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/BuildingGridOverlay/BuildingGridOverlay.h"
#include "RTS_Survival/Player/ConstructionPreview/PreviewToGridHelpers/PlacementTileReservation.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace ForgeMeltGroundPrivate
{
	constexpr double HeightCellSize = 100.0;
	// The cells in which ForgeMeltCrossings asks.
	constexpr double PassableCellSize = 200.0;
	const FName HeavyTankAgent(TEXT("HeavyTank"));

	FIntPoint GetCell(const FVector2D& Point, const double CellSize)
	{
		return FIntPoint(FMath::FloorToInt32(Point.X / CellSize), FMath::FloorToInt32(Point.Y / CellSize));
	}

	/** @return Whether a mesh along a road spline is something that vehicles do not follow. */
	bool GetIsNoRoadMesh(const UStaticMesh* Mesh)
	{
		static const TArray<FString> NoRoadNames = {TEXT("Wire"), TEXT("Rail"), TEXT("Track"), TEXT("Yellow")};
		const FString MeshName = GetNameSafe(Mesh);
		return NoRoadNames.ContainsByPredicate([&MeshName](const FString& Name)
		{
			return MeshName.Contains(Name);
		});
	}

	void AddRoad(const USplineComponent* Spline, TArray<FForgeMeltRoad>& OutRoads)
	{
		constexpr double PointSpacing = 400.0;
		if (not IsValid(Spline))
		{
			return;
		}
		const double Length = Spline->GetSplineLength();
		const int32 StepCount = FMath::Max(1, FMath::CeilToInt32(Length / PointSpacing));
		FForgeMeltRoad Road;
		Road.Points.Reserve(StepCount + 1);
		for (int32 StepIndex = 0; StepIndex <= StepCount; ++StepIndex)
		{
			const float Distance = static_cast<float>(Length * StepIndex / StepCount);
			Road.Points.Add(FVector2D(Spline->GetLocationAtDistanceAlongSpline(Distance, ESplineCoordinateSpace::World)));
		}
		OutRoads.Add(MoveTemp(Road));
	}
}

FForgeMeltGround::FForgeMeltGround(UWorld& World)
	: M_World(&World)
{
	M_Terrain.GroundHeight = [this](const FVector2D& Point) { return GetHeight(Point); };
}

void FForgeMeltGround::Refresh(const FVector& Around)
{
	const UWorld* World = M_World.Get();
	if (not IsValid(World))
	{
		return;
	}
	M_ReferenceHeight = Around.Z;
	M_PassableCells.Reset();
	const UNavigationSystemV1* NavigationSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	M_NavData = IsValid(NavigationSystem)
		            ? NavigationSystem->GetNavDataForAgentName(ForgeMeltGroundPrivate::HeavyTankAgent)
		            : nullptr;
	// Without a navmesh everything counts as open; a wrong "closed" would warn about every line.
	M_Terrain.GetIsPassable = nullptr;
	if (M_NavData.IsValid())
	{
		M_Terrain.GetIsPassable = [this](const FVector2D& Point) { return GetIsPassable(Point); };
	}
	CollectBlockedAreas(*World, Around);
	CollectRoads(*World);
}

double FForgeMeltGround::GetHeight(const FVector2D& Point)
{
	using namespace ForgeMeltGroundPrivate;
	const FIntPoint Corner = GetCell(Point, HeightCellSize);
	const double AlongX = Point.X / HeightCellSize - Corner.X;
	const double AlongY = Point.Y / HeightCellSize - Corner.Y;
	const double Near = FMath::Lerp(GetHeightAtCorner(Corner), GetHeightAtCorner(Corner + FIntPoint(1, 0)), AlongX);
	const double Far = FMath::Lerp(
		GetHeightAtCorner(Corner + FIntPoint(0, 1)), GetHeightAtCorner(Corner + FIntPoint(1, 1)), AlongX);
	return FMath::Lerp(Near, Far, AlongY);
}

double FForgeMeltGround::GetHeightAtCorner(const FIntPoint& Corner)
{
	if (const double* Known = M_Heights.Find(Corner))
	{
		return *Known;
	}
	const double Height = TraceHeight(FVector2D(Corner) * ForgeMeltGroundPrivate::HeightCellSize);
	M_Heights.Add(Corner, Height);
	return Height;
}

double FForgeMeltGround::TraceHeight(const FVector2D& Point) const
{
	constexpr double TraceReach = 5000.0;
	const UWorld* World = M_World.Get();
	if (not IsValid(World))
	{
		return M_ReferenceHeight;
	}
	FHitResult Hit;
	// Only the landscape and floors block this channel: units, trees and props do not.
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ForgeMeltGround), false);
	const bool bHasHit = World->LineTraceSingleByChannel(
		Hit, FVector(Point, M_ReferenceHeight + TraceReach), FVector(Point, M_ReferenceHeight - TraceReach),
		COLLISION_TRACE_LANDSCAPE, Params);
	return bHasHit ? Hit.ImpactPoint.Z : M_ReferenceHeight;
}

bool FForgeMeltGround::GetIsPassable(const FVector2D& Point)
{
	using namespace ForgeMeltGroundPrivate;
	const FIntPoint Cell = GetCell(Point, PassableCellSize);
	if (const bool* bKnown = M_PassableCells.Find(Cell))
	{
		return *bKnown;
	}
	const bool bIsPassable = FindIsPassable((FVector2D(Cell) + FVector2D(0.5, 0.5)) * PassableCellSize);
	M_PassableCells.Add(Cell, bIsPassable);
	return bIsPassable;
}

bool FForgeMeltGround::FindIsPassable(const FVector2D& Point)
{
	const FVector Reach(100.0, 100.0, 250.0);
	if (GetIsNearChannels(Point))
	{
		return GetIsLevelEnough(Point);
	}
	const ANavigationData* NavData = M_NavData.Get();
	if (not IsValid(NavData))
	{
		return true;
	}
	FNavLocation Projected;
	return NavData->ProjectPoint(FVector(Point, GetHeight(Point)), Projected, Reach);
}

bool FForgeMeltGround::GetIsNearChannels(const FVector2D& Point) const
{
	// Half a stair or a pool, the radius of the heavy tank and some cells of the navmesh.
	constexpr double Reach = ForgeMeltKit::PoolRadius + 200.0 + 100.0;
	double Distance = 0.0;
	double Gap = 0.0;
	return M_Network.FindNearestChannel(Point, Distance, Gap) != INDEX_NONE && Gap < Reach;
}

bool FForgeMeltGround::GetIsLevelEnough(const FVector2D& Point)
{
	constexpr double Reach = 100.0;
	constexpr double LargestSlope = 0.7;
	const double SlopeX = (GetHeight(Point + FVector2D(Reach, 0.0)) - GetHeight(Point - FVector2D(Reach, 0.0))) / (2.0 * Reach);
	const double SlopeY = (GetHeight(Point + FVector2D(0.0, Reach)) - GetHeight(Point - FVector2D(0.0, Reach))) / (2.0 * Reach);
	return FVector2D(SlopeX, SlopeY).Size() <= LargestSlope;
}

void FForgeMeltGround::CollectBlockedAreas(const UWorld& World, const FVector& Around)
{
	const FVector HalfExtent(25000.0, 25000.0, 5000.0);
	M_Terrain.BlockedAreas.Reset();
	TArray<FOverlapResult> Overlaps;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ForgeMeltBlockedAreas), false);
	World.OverlapMultiByChannel(
		Overlaps, Around, FQuat::Identity, COLLISION_OBJ_BUILDING_PLACEMENT, FCollisionShape::MakeBox(HalfExtent), Params);
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (GetIsBlocking(Overlap))
		{
			M_Terrain.BlockedAreas.Add(MakeArea(*Overlap.GetComponent(), Overlap.ItemIndex));
		}
	}
}

bool FForgeMeltGround::GetIsBlocking(const FOverlapResult& Overlap)
{
	// Larger things are ground, or volumes round a part of the map.
	constexpr double LargestExtent = 6000.0;
	const AActor* Actor = Overlap.GetActor();
	const UPrimitiveComponent* Component = Overlap.GetComponent();
	const bool bIsIgnored = not IsValid(Actor) || not IsValid(Component) || Actor->IsA<ABuildingGridOverlay>() ||
		Actor->IsA<AForgeMeltActor>();
	if (bIsIgnored || not FPlacementTileReservation::CountsForPlacement(Component))
	{
		return false;
	}
	// Units drive away, but a truck that has become a building is a pawn too: then its footprint is on.
	if (Actor->IsA<APawn>())
	{
		const URTSVehicleNavFootprintComponent* Footprint =
			Actor->FindComponentByClass<URTSVehicleNavFootprintComponent>();
		if (not IsValid(Footprint) || not Footprint->GetIsFootprintEnabled())
		{
			return false;
		}
	}
	const bool bIsGround = Component->GetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE) == ECR_Block &&
		not Actor->IsA<ARTSFieldTrench>();
	const bool bIsInstanced = Component->IsA<UInstancedStaticMeshComponent>();
	return not bIsGround && (bIsInstanced || Component->Bounds.BoxExtent.GetAbsMax() < LargestExtent);
}

FForgeMeltObstacle FForgeMeltGround::MakeArea(const UPrimitiveComponent& Component, const int32 ItemIndex)
{
	constexpr double SmallestUpright = 0.95;
	FBoxSphereBounds LocalBounds = Component.GetLocalBounds();
	FTransform Transform = Component.GetComponentTransform();
	const UInstancedStaticMeshComponent* Instances = Cast<UInstancedStaticMeshComponent>(&Component);
	if (Instances != nullptr && IsValid(Instances->GetStaticMesh()) &&
		Instances->GetInstanceTransform(ItemIndex, Transform, true))
	{
		LocalBounds = Instances->GetStaticMesh()->GetBounds();
	}
	if (Transform.GetUnitAxis(EAxis::Z).Z < SmallestUpright)
	{
		const FBoxSphereBounds WorldBounds = LocalBounds.TransformBy(Transform);
		return FForgeMeltObstacle::MakeBox(FVector2D(WorldBounds.Origin), 0.0, FVector2D(WorldBounds.BoxExtent));
	}
	const FVector HalfExtent = LocalBounds.BoxExtent * Transform.GetScale3D().GetAbs();
	return FForgeMeltObstacle::MakeBox(
		FVector2D(Transform.TransformPosition(LocalBounds.Origin)), Transform.Rotator().Yaw, FVector2D(HalfExtent));
}

void FForgeMeltGround::CollectRoads(const UWorld& World)
{
	using namespace ForgeMeltGroundPrivate;
	M_Terrain.Roads.Reset();
	for (TActorIterator<ARoadSplineActor> Iterator(&World); Iterator; ++Iterator)
	{
		// Railways and the wires above them are made with the same actor.
		if (not GetIsNoRoadMesh(Iterator->RoadMesh))
		{
			AddRoad(Iterator->RoadSpline, M_Terrain.Roads);
		}
	}
	// The roads of the newer maps are Blueprints; when none is on the map the class is not loaded.
	const UClass* PathClass = FindObject<UClass>(
		nullptr,
		TEXT("/Game/RTS_Survival/Blueprints/Environment/Splines/GroundPath/BP_GroundPathSpline.BP_GroundPathSpline_C"));
	if (PathClass == nullptr)
	{
		return;
	}
	for (TActorIterator<AActor> Iterator(&World); Iterator; ++Iterator)
	{
		const UClass* ActorClass = Iterator->GetClass();
		if (ActorClass->IsChildOf(PathClass) && not ActorClass->GetName().Contains(TEXT("Footpath")))
		{
			AddRoad(Iterator->FindComponentByClass<USplineComponent>(), M_Terrain.Roads);
		}
	}
}
