// Copyright (C) 2020-2025 Bas Blokzijl - All rights reserved.

#include "FConstructionFootprintClearer.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMeshActor.h"
#include "EngineUtils.h"
#include "LandscapeProxy.h"
#include "AI/NavigationSystemBase.h"
#include "GameFramework/Pawn.h"
#include "RTS_Survival/CaptureMechanic/CaptureActor/CaptureActor.h"
#include "RTS_Survival/Environment/EnvironmentActor/EnvironmentActor.h"
#include "RTS_Survival/Player/ConstructionPreview/StaticMeshPreview/StaticPreviewMesh.h"
#include "RTS_Survival/Resources/ResourceComponent/ResourceComponent.h"
#include "RTS_Survival/RTSComponents/RTSComponent.h"
#include "RTS_Survival/SupplyPoints/SupplyPoint.h"

namespace FootprintClearer
{
	// A tree trunk or crate pivot just outside the wall still pokes through it.
	constexpr float StandInsideMargin = 100.f;
	// Grass and bushes right at the edge are left; the building mesh hides what is under it.
	constexpr float InstanceMargin = 50.f;
	// Flat static meshes (ground tiles, decal planes, kerbs) are ground, not doodads.
	constexpr float MinDoodadHeight = 30.f;
}

FVector2D FConstructionFootprintClearer::FFootprint::ToLocal(const FVector& WorldPoint) const
{
	const FVector Local = Frame.InverseTransformPositionNoScale(WorldPoint);
	return FVector2D(Local.X, Local.Y) - Center;
}

bool FConstructionFootprintClearer::FFootprint::ContainsPoint(const FVector& WorldPoint, const float Margin) const
{
	const FVector2D Local = ToLocal(WorldPoint);
	return FMath::Abs(Local.X) <= HalfExtent.X + Margin && FMath::Abs(Local.Y) <= HalfExtent.Y + Margin;
}

bool FConstructionFootprintClearer::FFootprint::OverlapsBox(const FBox& WorldBox) const
{
	if (not WorldBox.IsValid)
	{
		return false;
	}
	// Separating axes in 2D: the world axes of the box and the footprint's own axes.
	const FBox Bounds = GetWorldBounds();
	if (Bounds.Max.X < WorldBox.Min.X || Bounds.Min.X > WorldBox.Max.X
		|| Bounds.Max.Y < WorldBox.Min.Y || Bounds.Min.Y > WorldBox.Max.Y)
	{
		return false;
	}
	FVector2D LocalMin(TNumericLimits<double>::Max());
	FVector2D LocalMax(TNumericLimits<double>::Lowest());
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		const FVector WorldCorner((Corner & 1) ? WorldBox.Max.X : WorldBox.Min.X,
		                          (Corner & 2) ? WorldBox.Max.Y : WorldBox.Min.Y, Frame.GetLocation().Z);
		const FVector2D Local = ToLocal(WorldCorner);
		LocalMin = FVector2D::Min(LocalMin, Local);
		LocalMax = FVector2D::Max(LocalMax, Local);
	}
	return LocalMax.X >= -HalfExtent.X && LocalMin.X <= HalfExtent.X
		&& LocalMax.Y >= -HalfExtent.Y && LocalMin.Y <= HalfExtent.Y;
}

FBox FConstructionFootprintClearer::FFootprint::GetWorldBounds() const
{
	FBox Bounds(ForceInit);
	for (int32 Corner = 0; Corner < 4; ++Corner)
	{
		const FVector Local(Center.X + ((Corner & 1) ? HalfExtent.X : -HalfExtent.X),
		                    Center.Y + ((Corner & 2) ? HalfExtent.Y : -HalfExtent.Y), 0.f);
		Bounds += Frame.TransformPositionNoScale(Local);
	}
	// Height plays no part in the 2D tests; keep the box tall so every actor on the spot passes the quick test.
	Bounds.Min.Z = -HALF_WORLD_MAX;
	Bounds.Max.Z = HALF_WORLD_MAX;
	return Bounds;
}

int32 FConstructionFootprintClearer::ClearFootprint(
	UWorld* World,
	const FTransform& FootprintTransform,
	const FVector2D& LocalHalfExtent,
	const FVector2D& LocalCenter,
	const TArray<const AActor*>& ActorsToKeep)
{
	if (not IsValid(World) || LocalHalfExtent.X <= 0.f || LocalHalfExtent.Y <= 0.f)
	{
		return 0;
	}
	FTransform Frame = FootprintTransform;
	Frame.SetScale3D(FVector::OneVector);
	const FFootprint Footprint{Frame, LocalCenter, LocalHalfExtent};
	const FBox FootprintBounds = Footprint.GetWorldBounds().ExpandBy(
		FVector(FootprintClearer::StandInsideMargin, FootprintClearer::StandInsideMargin, 0.f));
	const double LargestHalfExtent = FMath::Max(LocalHalfExtent.X, LocalHalfExtent.Y);

	TArray<AActor*> ToDestroy;
	int32 HiddenInstances = 0;
	for (TActorIterator<AActor> It(World); It; ++It)
	{
		AActor* Actor = *It;
		if (not IsValid(Actor) || Actor->IsActorBeingDestroyed() || ActorsToKeep.Contains(Actor))
		{
			continue;
		}
		if (GetIsInstanceOwnerToClear(*Actor))
		{
			TInlineComponentArray<UInstancedStaticMeshComponent*> InstanceComponents(Actor);
			for (UInstancedStaticMeshComponent* Instances : InstanceComponents)
			{
				if (IsValid(Instances) && Instances->Bounds.GetBox().Intersect(FootprintBounds))
				{
					HiddenInstances += HideInstancesInFootprint(*Instances, Footprint);
				}
			}
			// An environment actor made only of instances is cleared instance by instance, never as a whole.
			if (not InstanceComponents.IsEmpty())
			{
				continue;
			}
		}
		const EClearRule Rule = GetClearRule(*Actor);
		if (Rule == EClearRule::Keep)
		{
			continue;
		}
		constexpr bool bIncludeNonColliding = true;
		const FBox Bounds = Actor->GetComponentsBoundingBox(bIncludeNonColliding);
		if (not Bounds.IsValid || not Bounds.Intersect(FootprintBounds))
		{
			continue;
		}
		if (Rule == EClearRule::Overlap)
		{
			if (Footprint.OverlapsBox(Bounds))
			{
				ToDestroy.Add(Actor);
			}
			continue;
		}
		const FVector Extent = Bounds.GetExtent();
		const bool bNoLargerThanFootprint = Extent.X <= LargestHalfExtent && Extent.Y <= LargestHalfExtent;
		const bool bIsFlatGround = Actor->IsA<AStaticMeshActor>() && 2.f * Extent.Z < FootprintClearer::MinDoodadHeight;
		const bool bStandsInside = Footprint.ContainsPoint(Bounds.GetCenter(), FootprintClearer::StandInsideMargin)
			|| Footprint.ContainsPoint(Actor->GetActorLocation(), FootprintClearer::StandInsideMargin);
		if (bNoLargerThanFootprint && not bIsFlatGround && bStandsInside)
		{
			ToDestroy.Add(Actor);
		}
	}
	for (AActor* Actor : ToDestroy)
	{
		UE_LOG(LogTemp, Display, TEXT("CONSTRUCTION_FOOTPRINT_CLEAR removed=%s class=%s at=%s"),
			*Actor->GetName(), *Actor->GetClass()->GetName(), *Actor->GetActorLocation().ToCompactString());
		Actor->Destroy();
	}
	UE_LOG(LogTemp, Display, TEXT("CONSTRUCTION_FOOTPRINT_CLEAR at=%s half=%s actors=%d instances=%d"),
		*Frame.GetLocation().ToCompactString(), *LocalHalfExtent.ToString(), ToDestroy.Num(), HiddenInstances);
	return ToDestroy.Num() + HiddenInstances;
}

FConstructionFootprintClearer::EClearRule FConstructionFootprintClearer::GetClearRule(const AActor& Actor)
{
	// Capturable objects go entirely as soon as they reach into the building.
	if (Actor.IsA<ACaptureActor>() || Actor.IsA<ASupplyPoint>())
	{
		return EClearRule::Overlap;
	}
	if (Actor.IsA<ALandscapeProxy>() || Actor.IsA<APawn>() || Actor.IsA<AStaticPreviewMesh>()
		|| Actor.FindComponentByClass<URTSComponent>() || Actor.FindComponentByClass<UResourceComponent>())
	{
		return EClearRule::Keep;
	}
	if (Actor.IsA<AEnvironmentActor>() || Actor.IsA<AStaticMeshActor>())
	{
		return EClearRule::StandsInside;
	}
	return EClearRule::Keep;
}

bool FConstructionFootprintClearer::GetIsInstanceOwnerToClear(const AActor& Actor)
{
	// The foliage actor lives in the editor-only Foliage module; its class name is enough here.
	static const FName FoliageActorClass(TEXT("InstancedFoliageActor"));
	for (const UClass* Class = Actor.GetClass(); Class; Class = Class->GetSuperClass())
	{
		if (Class->GetFName() == FoliageActorClass)
		{
			return true;
		}
	}
	return Actor.IsA<AEnvironmentActor>() && GetClearRule(Actor) == EClearRule::StandsInside;
}

int32 FConstructionFootprintClearer::HideInstancesInFootprint(UInstancedStaticMeshComponent& Instances,
	const FFootprint& Footprint)
{
	// Instances are scaled to nothing rather than removed: destructible and crushable actors index their
	// instances (health, net break lists), and a zero-scale instance gets no collision body.
	int32 Hidden = 0;
	const int32 Count = Instances.GetInstanceCount();
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FTransform Transform;
		if (not Instances.GetInstanceTransform(Index, Transform, true) || Transform.GetScale3D().IsNearlyZero())
		{
			continue;
		}
		if (not Footprint.ContainsPoint(Transform.GetLocation(), FootprintClearer::InstanceMargin))
		{
			continue;
		}
		Transform.SetScale3D(FVector::ZeroVector);
		constexpr bool bWorldSpace = true;
		constexpr bool bMarkRenderStateDirty = false;
		constexpr bool bTeleport = true;
		Instances.UpdateInstanceTransform(Index, Transform, bWorldSpace, bMarkRenderStateDirty, bTeleport);
		++Hidden;
	}
	if (Hidden > 0)
	{
		Instances.MarkRenderStateDirty();
		FNavigationSystem::UpdateComponentData(Instances);
	}
	return Hidden;
}
