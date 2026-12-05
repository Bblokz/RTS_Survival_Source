// Copyright (C) 2020-2026 Bas Blokzijl - All rights reserved.
#include "RTSVehicleNavFootprintComponent.h"

#include "AI/Navigation/NavigationRelevantData.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/World.h"
#include "NavArea_RTSVehicleBlocked.h"
#include "RTSVehicleNavFootprintSubsystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace RTSVehicleNavFootprintPrivate
{
	// Hulls reach further than their navmesh agent radius: a Tiger's corners are ~380 cm from its centre, the heavy agent
	// is 200 cm. Turning round a building corner the hull sweeps in by up to that difference; this margin covers it.
	constexpr float FootprintPadding = 130.f;
	// Collision that starts higher than this above the ground (crane arms, roofs on stilts) does not block.
	constexpr float MaxBottomAboveGround = 300.f;
	constexpr float GroundTraceUp = 2000.f;
	constexpr float GroundTraceDown = 5000.f;
	// While there is nothing to mark, a tiny valid box keeps the navigation octree happy.
	constexpr float EmptyBoundsExtent = 1.f;
}

URTSVehicleNavFootprintComponent::URTSVehicleNavFootprintComponent(const FObjectInitializer& ObjectInitializer)
	: Super(ObjectInitializer)
{
	PrimaryComponentTick.bCanEverTick = false;
	AreaClass = UNavArea_RTSVehicleBlocked::StaticClass();
	// Its own octree entry: the owner's root (a truck's chassis) is not relevant and moves while the footprint is off.
	bAttachToOwnersRoot = false;
	// Stays relevant so its octree entry exists from registration on; while off it simply marks nothing.
	bNavigationRelevant = true;
	bIncludeAgentHeight = true;
}

URTSVehicleNavFootprintComponent* URTSVehicleNavFootprintComponent::FindOrCreate(AActor& Owner)
{
	if (URTSVehicleNavFootprintComponent* Existing = Owner.FindComponentByClass<URTSVehicleNavFootprintComponent>())
	{
		return Existing;
	}
	URTSVehicleNavFootprintComponent* Created = NewObject<URTSVehicleNavFootprintComponent>(
		&Owner, TEXT("VehicleNavFootprint"));
	if (not IsValid(Created))
	{
		return nullptr;
	}
	Created->RegisterComponent();
	Owner.AddInstanceComponent(Created);
	return Created;
}

TArray<FRTSNavKeepClearLane> URTSVehicleNavFootprintComponent::GetKeepClearLanesOf(const AActor* Actor)
{
	if (not IsValid(Actor))
	{
		return {};
	}
	const URTSVehicleNavFootprintComponent* Footprint = Actor->FindComponentByClass<URTSVehicleNavFootprintComponent>();
	return IsValid(Footprint) ? Footprint->GetKeepClearLanes() : TArray<FRTSNavKeepClearLane>();
}

void URTSVehicleNavFootprintComponent::SetSourceComponents(const TArray<UPrimitiveComponent*>& SourceComponents)
{
	M_SourceComponents.Reset();
	for (UPrimitiveComponent* SourceComponent : SourceComponents)
	{
		if (IsValid(SourceComponent))
		{
			M_SourceComponents.Add(SourceComponent);
		}
	}
	RefreshFootprint();
}

void URTSVehicleNavFootprintComponent::SetKeepClearLanes(const TArray<FRTSNavKeepClearLane>& KeepClearLanes)
{
	M_KeepClearLanes = KeepClearLanes;
	RefreshFootprint();
}

void URTSVehicleNavFootprintComponent::SetFootprintEnabled(const bool bEnable)
{
	if (bM_IsFootprintEnabled == bEnable)
	{
		if (bEnable)
		{
			RefreshFootprint();
		}
		return;
	}
	bM_IsFootprintEnabled = bEnable;
	bBoundsInitialized = false;
	RefreshNavigationModifiers();
	if (bEnable)
	{
		RequestRepathOfCrossingVehicles();
	}
}

void URTSVehicleNavFootprintComponent::RefreshFootprint()
{
	if (not bM_IsFootprintEnabled)
	{
		return;
	}
	bBoundsInitialized = false;
	RefreshNavigationModifiers();
	RequestRepathOfCrossingVehicles();
}

TArray<FRTSNavFootprintPiece> URTSVehicleNavFootprintComponent::GetFootprintPieces() const
{
	if (not bM_IsFootprintEnabled)
	{
		return {};
	}
	if (not bBoundsInitialized)
	{
		CalculateBounds();
	}
	return M_Pieces;
}

void URTSVehicleNavFootprintComponent::CalcAndCacheBounds() const
{
	// Not the parent's: that one listens to every move of the owner's root, which a driving truck does all the time.
	CalculateBounds();
}

void URTSVehicleNavFootprintComponent::CalculateBounds() const
{
	ComponentBounds.Reset();
	BuildPieces();
	if (M_Pieces.Num() == 0)
	{
		SetEmptyBounds();
		return;
	}
	Bounds = FBox(ForceInit);
	for (const FRTSNavFootprintPiece& Piece : M_Pieces)
	{
		for (const FVector2D& Point : Piece.Polygon)
		{
			Bounds += FVector(Point.X, Point.Y, Piece.MinZ);
			Bounds += FVector(Point.X, Point.Y, Piece.MaxZ);
		}
	}
}

void URTSVehicleNavFootprintComponent::GetNavigationData(FNavigationRelevantData& Data) const
{
	if (not bM_IsFootprintEnabled)
	{
		return;
	}
	AddPieceModifiers(M_Pieces, AreaClass, Data);
}

void URTSVehicleNavFootprintComponent::AddPieceModifiers(
	const TArray<FRTSNavFootprintPiece>& Pieces,
	const TSubclassOf<UNavArea> PieceAreaClass,
	FNavigationRelevantData& Data) const
{
	for (const FRTSNavFootprintPiece& Piece : Pieces)
	{
		TArray<FVector> Points;
		Points.Reserve(Piece.Polygon.Num() * 2);
		for (const FVector2D& Point : Piece.Polygon)
		{
			Points.Add(FVector(Point.X, Point.Y, Piece.MinZ));
			Points.Add(FVector(Point.X, Point.Y, Piece.MaxZ));
		}
		FAreaNavModifier AreaModifier(Points, ENavigationCoordSystem::Unreal, FTransform::Identity, PieceAreaClass);
		AreaModifier.SetIncludeAgentHeight(bIncludeAgentHeight);
		Data.Modifiers.Add(AreaModifier);
	}
}

void URTSVehicleNavFootprintComponent::BuildPieces() const
{
	using namespace RTSVehicleNavFootprintPrivate;
	M_Pieces.Reset();
	if (not bM_IsFootprintEnabled)
	{
		return;
	}
	FRTSNavFootprintBuildSettings Settings;
	Settings.GroundZ = FindGroundZ();
	Settings.MaxBottomAboveGround = MaxBottomAboveGround;
	Settings.Padding = FootprintPadding;
	TArray<FRTSNavFootprintPiece> Pieces;
	for (const TWeakObjectPtr<UPrimitiveComponent>& WeakSource : M_SourceComponents)
	{
		const UPrimitiveComponent* Source = WeakSource.Get();
		if (IsValid(Source))
		{
			RTSVehicleNavFootprintGeometry::AppendComponentPieces(*Source, Settings, Pieces);
		}
	}
	// Lanes are plain open ground: trained units and harvesters drive through them at normal cost.
	for (const FRTSNavKeepClearLane& Lane : M_KeepClearLanes)
	{
		TArray<FRTSNavFootprintPiece> Remaining;
		for (const FRTSNavFootprintPiece& Piece : Pieces)
		{
			RTSVehicleNavFootprintGeometry::SubtractLane(Piece, Lane, Remaining);
		}
		Pieces = MoveTemp(Remaining);
	}
	M_Pieces = MoveTemp(Pieces);
}

float URTSVehicleNavFootprintComponent::FindGroundZ() const
{
	using namespace RTSVehicleNavFootprintPrivate;
	const AActor* OwnerActor = GetOwner();
	const UWorld* World = GetWorld();
	if (not IsValid(OwnerActor) || not IsValid(World))
	{
		return 0.f;
	}
	const FVector OwnerLocation = OwnerActor->GetActorLocation();
	FHitResult GroundHit;
	FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(VehicleNavFootprintGround), false, OwnerActor);
	const bool bHitGround = World->LineTraceSingleByChannel(
		GroundHit,
		OwnerLocation + FVector::UpVector * GroundTraceUp,
		OwnerLocation - FVector::UpVector * GroundTraceDown,
		COLLISION_TRACE_LANDSCAPE,
		QueryParams);
	return bHitGround ? GroundHit.ImpactPoint.Z : OwnerLocation.Z;
}

void URTSVehicleNavFootprintComponent::SetEmptyBounds() const
{
	using namespace RTSVehicleNavFootprintPrivate;
	const AActor* OwnerActor = GetOwner();
	const FVector Location = IsValid(OwnerActor) ? OwnerActor->GetActorLocation() : FVector::ZeroVector;
	Bounds = FBox::BuildAABB(Location, FVector(EmptyBoundsExtent));
}

void URTSVehicleNavFootprintComponent::RequestRepathOfCrossingVehicles() const
{
	UWorld* World = GetWorld();
	if (not IsValid(World) || not World->IsGameWorld())
	{
		return;
	}
	URTSVehicleNavFootprintSubsystem* Subsystem = World->GetSubsystem<URTSVehicleNavFootprintSubsystem>();
	if (not IsValid(Subsystem))
	{
		return;
	}
	Subsystem->OnFootprintChanged(GetNavigationBounds());
}
