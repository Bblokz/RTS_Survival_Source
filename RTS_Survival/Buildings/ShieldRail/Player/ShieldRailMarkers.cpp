// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ShieldRailMarkers.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailBase.h"
#include "RTS_Survival/Buildings/ShieldRail/ShieldRailSettings.h"

namespace ShieldRailMarkersPrivate
{
	constexpr double HeightOverGround = 25.0;
	// How far off the edge of a plate its sign lies.
	constexpr double OffEdge = 500.0;
	// Half the depth of the ground that has to be free beside a plate.
	constexpr double FreeDepth = 700.0;
	constexpr double ShowReach = 4500.0;
}

AShieldRailMarkers::AShieldRailMarkers()
{
	PrimaryActorTick.bCanEverTick = false;
	M_Signs = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Signs"));
	SetRootComponent(M_Signs);
	M_Signs->SetMobility(EComponentMobility::Movable);
	M_Signs->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	M_Signs->SetCanEverAffectNavigation(false);
	M_Signs->SetCastShadow(false);
}

void AShieldRailMarkers::UpdatePlaces(const AShieldRailBase& Base)
{
	if (M_Revision == Base.GetState().GetRevision())
	{
		return;
	}
	M_Revision = Base.GetState().GetRevision();
	M_Places.Reset();
	if (not IsValid(M_Signs->GetStaticMesh()))
	{
		M_Signs->SetStaticMesh(GetDefault<UShieldRailSettings>()->MarkerSign.LoadSynchronous());
	}
	AddPlateSides(Base);
	AddOpenEnds(Base);
	M_ShownPlaces.Reset();
	M_Signs->ClearInstances();
}

void AShieldRailMarkers::AddPlateSides(const AShieldRailBase& Base)
{
	using namespace ShieldRailMarkersPrivate;
	const TArray<FShieldRailRegion> Regions = Base.GetState().GetRegions();
	for (const FShieldRailPlatform& Platform : Base.GetState().GetPlatforms())
	{
		for (int32 Side = 0; Side < 4; ++Side)
		{
			const FShieldRailRegion& Plate = Platform.Region;
			const int32 Axis = Side % 2;
			const double SideYaw = Plate.YawDegrees + 90.0 * Side;
			const double Edge = Plate.HalfExtent[Axis];
			FShieldRailRegion Beside;
			Beside.YawDegrees = SideYaw;
			Beside.HalfExtent = FVector2D(FreeDepth, Plate.HalfExtent[1 - Axis] * 0.5);
			Beside.Centre = Plate.Centre + FVector2D(Edge + FreeDepth + 1.0, 0.0).GetRotated(SideYaw);
			const FShieldRailObstacle Outline = Beside.GetOutline();
			const bool bIsTaken = Regions.ContainsByPredicate([&Outline](const FShieldRailRegion& Other)
			{
				return Outline.GetDoesOverlap(Other.GetOutline(), 0.0);
			});
			if (not bIsTaken && Base.GetIsGroundFree(Beside))
			{
				M_Places.Emplace(Plate.Centre + FVector2D(Edge + OffEdge, 0.0).GetRotated(SideYaw),
				                 Platform.TopHeight + HeightOverGround);
			}
		}
	}
}

void AShieldRailMarkers::AddOpenEnds(const AShieldRailBase& Base)
{
	const FShieldRailNetwork& Network = Base.GetState().GetNetwork();
	for (const FShieldRailNode& Node : Network.GetNodes())
	{
		if (Network.GetEndsAtNode(Node.Id).Num() == 1 && Base.GetState().FindRegionAt(FVector2D(Node.Location)) == INDEX_NONE)
		{
			M_Places.Add(Node.Location + FVector(0.0, 0.0, ShieldRailMarkersPrivate::HeightOverGround));
		}
	}
}

void AShieldRailMarkers::ShowNear(const FVector& Mouse)
{
	using namespace ShieldRailMarkersPrivate;
	TArray<int32> Near;
	for (int32 PlaceIndex = 0; PlaceIndex < M_Places.Num(); ++PlaceIndex)
	{
		if (FVector::DistSquared2D(M_Places[PlaceIndex], Mouse) < FMath::Square(ShowReach))
		{
			Near.Add(PlaceIndex);
		}
	}
	if (Near == M_ShownPlaces)
	{
		return;
	}
	M_ShownPlaces = Near;
	M_Signs->ClearInstances();
	for (const int32 PlaceIndex : Near)
	{
		constexpr bool bIsWorldSpace = true;
		M_Signs->AddInstance(FTransform(M_Places[PlaceIndex]), bIsWorldSpace);
	}
}

TOptional<FVector> AShieldRailMarkers::FindNear(const FVector2D& Point, const double Reach) const
{
	TOptional<FVector> Nearest;
	double NearestSquared = FMath::Square(Reach);
	for (const FVector& Place : M_Places)
	{
		const double Squared = FVector2D::DistSquared(FVector2D(Place), Point);
		if (Squared < NearestSquared)
		{
			NearestSquared = Squared;
			Nearest = Place;
		}
	}
	return Nearest;
}
