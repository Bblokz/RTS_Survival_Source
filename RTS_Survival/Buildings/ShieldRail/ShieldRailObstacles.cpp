// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailObstacles.h"

#include "Algo/AllOf.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/Buildings/FieldTrench/RTSFieldTrench.h"
#include "RTS_Survival/Navigation/VehicleNavFootprint/RTSVehicleNavFootprintComponent.h"
#include "RTS_Survival/Player/ConstructionPreview/BuildingGridOverlay/BuildingGridOverlay.h"
#include "RTS_Survival/Player/ConstructionPreview/CPPConstructionPreview.h"
#include "RTS_Survival/Player/ConstructionPreview/PreviewToGridHelpers/PlacementTileReservation.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "ShieldRailCar.h"
#include "ShieldRailTrackActor.h"

namespace ShieldRailObstaclesPrivate
{
	// Larger things are ground, or volumes round a part of the map.
	constexpr double LargestExtent = 6000.0;
	// Gravel covers what is lower, and cranes pass under what is higher.
	constexpr double LowestTop = 30.0;
	constexpr double HighestBottom = 900.0;

	/** @brief The box round a component, or round one instance of it. */
	struct FStandingBox
	{
		FShieldRailObstacle Outline;
		double Bottom = 0.0;
		double Top = 0.0;
	};

	/** @return Whether a pawn stays where it is: a truck that became a building does, everything else drives away. */
	bool GetIsPawnInPlace(const AActor& Pawn)
	{
		const URTSVehicleNavFootprintComponent* Footprint =
			Pawn.FindComponentByClass<URTSVehicleNavFootprintComponent>();
		return IsValid(Footprint) && Footprint->GetIsFootprintEnabled();
	}

	/** @return Whether it drives or walks away, also as the turret of a tank or the gun of a soldier. */
	bool GetIsOnTheMove(const AActor& Actor)
	{
		for (const AActor* Carrier = &Actor; Carrier != nullptr; Carrier = Carrier->GetAttachParentActor())
		{
			const bool bIsPawnAway = Carrier->IsA<APawn>() && not GetIsPawnInPlace(*Carrier);
			if (bIsPawnAway || Carrier->IsA<AShieldRailCar>())
			{
				return true;
			}
		}
		return false;
	}

	bool GetIsBlocking(const FOverlapResult& Overlap, const FShieldRailObstacleQuery& Query)
	{
		const AActor* Actor = Overlap.GetActor();
		const UPrimitiveComponent* Component = Overlap.GetComponent();
		const bool bIsIgnored = not IsValid(Actor) || not IsValid(Component) || Actor->IsA<ABuildingGridOverlay>() ||
			Actor->IsA<AShieldRailTrackActor>() || Actor->IsA<ACPPConstructionPreview>() ||
			Query.IgnoredActors.Contains(Actor);
		if (bIsIgnored || not FPlacementTileReservation::CountsForPlacement(Component))
		{
			return false;
		}
		if (GetIsOnTheMove(*Actor))
		{
			return false;
		}
		const bool bIsGround = Component->GetCollisionResponseToChannel(COLLISION_TRACE_LANDSCAPE) == ECR_Block &&
			not Actor->IsA<ARTSFieldTrench>();
		const bool bIsInstanced = Component->IsA<UInstancedStaticMeshComponent>();
		return not bIsGround && (bIsInstanced || Component->Bounds.BoxExtent.GetAbsMax() < LargestExtent);
	}

	FStandingBox MakeStandingBox(const UPrimitiveComponent& Component, const int32 ItemIndex)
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
		const FBoxSphereBounds WorldBounds = LocalBounds.TransformBy(Transform);
		FStandingBox Box;
		Box.Bottom = WorldBounds.Origin.Z - WorldBounds.BoxExtent.Z;
		Box.Top = WorldBounds.Origin.Z + WorldBounds.BoxExtent.Z;
		if (Transform.GetUnitAxis(EAxis::Z).Z < SmallestUpright)
		{
			Box.Outline = FShieldRailObstacle::MakeBox(
				FVector2D(WorldBounds.Origin), 0.0, FVector2D(WorldBounds.BoxExtent));
			return Box;
		}
		const FVector HalfExtent = LocalBounds.BoxExtent * Transform.GetScale3D().GetAbs();
		Box.Outline = FShieldRailObstacle::MakeBox(
			FVector2D(Transform.TransformPosition(LocalBounds.Origin)), Transform.Rotator().Yaw, FVector2D(HalfExtent));
		return Box;
	}

	/**
	 * Large things such as the rim of a crater or a ruin are rarely full boxes. Lists the parts of the box that the
	 * collision really fills, in strips; the whole box for small things, or when nothing can be told.
	 */
	TArray<FShieldRailObstacle> GetFilledParts(const UPrimitiveComponent& Component, const FStandingBox& Box)
	{
		constexpr double SmallestRadiusToSplit = 900.0;
		constexpr double CellSize = 300.0;
		TArray<FShieldRailObstacle> Parts;
		const TArray<FVector2D>& Corners = Box.Outline.Corners;
		if (Box.Outline.BoundsRadius < SmallestRadiusToSplit || Corners.Num() != 4 ||
			Component.IsA<UInstancedStaticMeshComponent>())
		{
			return {Box.Outline};
		}
		const FVector2D Origin = Corners[0];
		const FVector2D RowSide = Corners[1] - Origin;
		const FVector2D CellSide = Corners[3] - Origin;
		const int32 RowCount = FMath::Max(1, FMath::CeilToInt32(CellSide.Size() / CellSize));
		const int32 CellCount = FMath::Max(1, FMath::CeilToInt32(RowSide.Size() / CellSize));
		const FVector2D RowDirection = RowSide.GetSafeNormal();
		const double Yaw = FMath::RadiansToDegrees(FMath::Atan2(RowDirection.Y, RowDirection.X));
		const FVector2D CellHalf(RowSide.Size() * 0.5 / CellCount, CellSide.Size() * 0.5 / RowCount);
		const double HalfHeight = FMath::Max(1.0, (Box.Top - Box.Bottom) * 0.5);
		const FCollisionShape Shape = FCollisionShape::MakeBox(FVector(CellHalf, HalfHeight));
		const FQuat Rotation(FRotator(0.0, Yaw, 0.0));
		for (int32 Row = 0; Row < RowCount; ++Row)
		{
			const FVector2D RowOrigin = Origin + CellSide * ((Row + 0.5) / RowCount);
			int32 FirstFilled = INDEX_NONE;
			for (int32 Cell = 0; Cell <= CellCount; ++Cell)
			{
				const FVector2D Centre = RowOrigin + RowSide * ((Cell + 0.5) / CellCount);
				const bool bIsFilled = Cell < CellCount &&
					Component.OverlapComponent(FVector(Centre, (Box.Top + Box.Bottom) * 0.5), Rotation, Shape);
				if (bIsFilled && FirstFilled == INDEX_NONE)
				{
					FirstFilled = Cell;
				}
				if (not bIsFilled && FirstFilled != INDEX_NONE)
				{
					const FVector2D Middle = RowOrigin + RowSide * (0.5 * (FirstFilled + Cell) / CellCount);
					Parts.Add(FShieldRailObstacle::MakeBox(
						Middle, Yaw, FVector2D(CellHalf.X * (Cell - FirstFilled), CellHalf.Y)));
					FirstFilled = INDEX_NONE;
				}
			}
		}
		return Parts.IsEmpty() ? TArray<FShieldRailObstacle>{Box.Outline} : Parts;
	}

	bool GetIsInTheWay(
		const FStandingBox& Box, const TArray<FShieldRailRegion>& Regions, const FShieldRailTerrain& Terrain)
	{
		const FVector2D& Centre = Box.Outline.BoundsCentre;
		const bool bIsOnPlatform = Regions.ContainsByPredicate([&Centre](const FShieldRailRegion& Region)
		{
			return Region.GetOutline().GetDistance(Centre) <= 0.0;
		});
		const double Ground = Terrain.GetGroundHeight(Centre);
		return not bIsOnPlatform && Box.Top > Ground + LowestTop && Box.Bottom < Ground + HighestBottom;
	}

	/** Leaves out boxes that lie wholly in a larger one: a building has many parts. */
	TArray<FShieldRailObstacle> GetOuterBoxes(TArray<FShieldRailObstacle> Boxes)
	{
		Boxes.Sort([](const FShieldRailObstacle& Left, const FShieldRailObstacle& Right)
		{
			if (Left.BoundsRadius != Right.BoundsRadius)
			{
				return Left.BoundsRadius > Right.BoundsRadius;
			}
			return Left.BoundsCentre.X != Right.BoundsCentre.X
				       ? Left.BoundsCentre.X < Right.BoundsCentre.X
				       : Left.BoundsCentre.Y < Right.BoundsCentre.Y;
		});
		TArray<FShieldRailObstacle> Outer;
		for (const FShieldRailObstacle& Box : Boxes)
		{
			const bool bIsInside = Outer.ContainsByPredicate([&Box](const FShieldRailObstacle& Larger)
			{
				return Algo::AllOf(Box.Corners, [&Larger](const FVector2D& Corner)
				{
					return Larger.GetIsWithin(Corner, 1.0);
				});
			});
			if (not bIsInside)
			{
				Outer.Add(Box);
			}
		}
		return Outer;
	}
}

FBox2D ShieldRailObstacles::GetAreaAround(const TArray<FShieldRailRegion>& Regions, const TArray<FVector2D>& Points)
{
	constexpr double Margin = 8000.0;
	FBox2D Area(ForceInit);
	for (const FShieldRailRegion& Region : Regions)
	{
		for (const FVector2D& Corner : Region.GetOutline().Corners)
		{
			Area += Corner;
		}
	}
	for (const FVector2D& Point : Points)
	{
		Area += Point;
	}
	return Area.bIsValid ? Area.ExpandBy(Margin) : Area;
}

int32 ShieldRailObstacles::AddFromWorld(
	const UWorld& World, const FShieldRailObstacleQuery& Query, FShieldRailTerrain& InOutTerrain)
{
	using namespace ShieldRailObstaclesPrivate;
	constexpr double HalfHeight = 5000.0;
	if (not Query.Area.bIsValid)
	{
		return 0;
	}
	TArray<FOverlapResult> Overlaps;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldRailObstacles), false);
	World.OverlapMultiByChannel(
		Overlaps, FVector(Query.Area.GetCenter(), Query.Height), FQuat::Identity, COLLISION_OBJ_BUILDING_PLACEMENT,
		FCollisionShape::MakeBox(FVector(Query.Area.GetExtent(), HalfHeight)), Params);
	TArray<FShieldRailObstacle> Boxes;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (not GetIsBlocking(Overlap, Query))
		{
			continue;
		}
		const FStandingBox Box = MakeStandingBox(*Overlap.GetComponent(), Overlap.ItemIndex);
		if (GetIsInTheWay(Box, Query.Regions, InOutTerrain))
		{
			Boxes.Append(GetFilledParts(*Overlap.GetComponent(), Box));
		}
	}
	const TArray<FShieldRailObstacle> Outer = GetOuterBoxes(MoveTemp(Boxes));
	InOutTerrain.BlockedAreas.Append(Outer);
	return Outer.Num();
}

FString ShieldRailObstacles::GetNameAt(const UWorld& World, const FVector2D& Point)
{
	constexpr double Reach = 100.0;
	constexpr double HalfHeight = 5000.0;
	TArray<FOverlapResult> Overlaps;
	const FCollisionQueryParams Params(SCENE_QUERY_STAT(ShieldRailObstacleName), false);
	World.OverlapMultiByChannel(
		Overlaps, FVector(Point, 0.0), FQuat::Identity, COLLISION_OBJ_BUILDING_PLACEMENT,
		FCollisionShape::MakeBox(FVector(Reach, Reach, HalfHeight)), Params);
	FString Names;
	for (const FOverlapResult& Overlap : Overlaps)
	{
		if (ShieldRailObstaclesPrivate::GetIsBlocking(Overlap, FShieldRailObstacleQuery()))
		{
			Names += FString::Printf(TEXT("%s.%s "), *GetNameSafe(Overlap.GetActor()), *GetNameSafe(Overlap.GetComponent()));
		}
	}
	return Names.IsEmpty() ? FString(TEXT("reserved")) : Names;
}
