// Copyright (C) Bas Blokzijl - All rights reserved.

#include "RTSUnitGroundRecovery.h"

#include "NavigationSystem.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "LandscapeHeightfieldCollisionComponent.h"
#include "LandscapeProxy.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"

namespace RTSUnitGroundRecoveryStatics
{
	// Reach of the landscape traces above (and below) a unit: covers every map's height range and the KillZ margin.
	constexpr float LandscapeTraceHeight = 400000.0f;
	// How far from a unit that went over the map border the nearest navmesh is looked for.
	const FVector NavSearchExtent(30000.0f, 30000.0f, LandscapeTraceHeight);
	// A unit that went over the map border is put back this far inside the landscape's edge, so it does not stand
	// with half its body over the drop again.
	constexpr float BorderInsetCm = 300.0f;
	// Around the ground found for such a unit, the navmesh it can walk on from there is looked for this far.
	const FVector NavNearGroundExtent(1500.0f, 1500.0f, 1000.0f);

	bool TryTraceLandscape(const UWorld& World, const AActor* IgnoredActor, const FVector& Start, const FVector& End,
	                       FVector& OutSurface, FString& OutHitName)
	{
		// Rocks, cliff meshes, team weapons and other meshes also block the landscape channel. Taking the first hit
		// lifted soldiers that stood on the ground under a cliff mesh 26 m up onto it (RTS_GameStartTutorial), where
		// they could not move for the whole map: skip everything that is not the landscape itself.
		constexpr int32 MaxSkippedHits = 16;
		FCollisionQueryParams QueryParams(SCENE_QUERY_STAT(RTSUnitGroundRecovery), false, IgnoredActor);
		for (int32 SkippedHits = 0; SkippedHits <= MaxSkippedHits; ++SkippedHits)
		{
			FHitResult Hit;
			if (not World.LineTraceSingleByChannel(Hit, Start, End, COLLISION_TRACE_LANDSCAPE, QueryParams))
			{
				return false;
			}
			const AActor* HitActor = Hit.GetActor();
			if (IsValid(HitActor) && HitActor->IsA<ALandscapeProxy>())
			{
				OutSurface = Hit.ImpactPoint;
				OutHitName = GetNameSafe(HitActor) + TEXT(".") + GetNameSafe(Hit.GetComponent());
				return true;
			}
			if (IsValid(HitActor))
			{
				QueryParams.AddIgnoredActor(HitActor);
			}
			QueryParams.AddIgnoredComponent(Hit.GetComponent());
		}
		return false;
	}

	bool TryTraceLandscapeAt(const UWorld& World, const AActor* IgnoredActor, const FVector& Location,
	                         FVector& OutSurface, FString& OutHitName)
	{
		return TryTraceLandscape(World, IgnoredActor, Location + FVector(0.0f, 0.0f, LandscapeTraceHeight),
		                         Location - FVector(0.0f, 0.0f, LandscapeTraceHeight), OutSurface, OutHitName);
	}

	/**
	 * @brief Finds where the landscape is nearest to a location that has no landscape under it.
	 * @param World The world to search.
	 * @param Location Where the unit is.
	 * @param OutPoint The point of the nearest landscape collision component, inset from its edge; Z is not set.
	 * @return False when the world has no landscape collision.
	 */
	bool TryFindNearestLandscapePoint(const UWorld& World, const FVector& Location, FVector& OutPoint)
	{
		double BestDistanceSquared = TNumericLimits<double>::Max();
		bool bFoundLandscape = false;
		for (TActorIterator<ALandscapeProxy> ProxyIterator(&World); ProxyIterator; ++ProxyIterator)
		{
			for (const ULandscapeHeightfieldCollisionComponent* Component : ProxyIterator->CollisionComponents)
			{
				if (not IsValid(Component))
				{
					continue;
				}
				const FBox Box = Component->Bounds.GetBox();
				const FVector Inset(FMath::Min(BorderInsetCm, Box.GetExtent().X), FMath::Min(BorderInsetCm, Box.GetExtent().Y),
				                    0.0f);
				const FVector Nearest(FMath::Clamp(Location.X, Box.Min.X + Inset.X, Box.Max.X - Inset.X),
				                      FMath::Clamp(Location.Y, Box.Min.Y + Inset.Y, Box.Max.Y - Inset.Y), Location.Z);
				const double DistanceSquared = FVector::DistSquaredXY(Nearest, Location);
				if (DistanceSquared < BestDistanceSquared)
				{
					BestDistanceSquared = DistanceSquared;
					OutPoint = Nearest;
					bFoundLandscape = true;
				}
			}
		}
		return bFoundLandscape;
	}

	/**
	 * @brief Finds ground for a unit that went over the map border: the nearest landscape, and the navmesh on it.
	 * @param World The world to search.
	 * @param Unit The fallen unit; its own body is ignored by the traces.
	 * @param OutGround Where the unit can stand.
	 * @return False when there is no landscape to put the unit on.
	 */
	bool TryFindGroundInsideBorder(UWorld& World, const AActor& Unit, FVector& OutGround)
	{
		FVector NearestLandscape;
		FString HitName;
		if (not TryFindNearestLandscapePoint(World, Unit.GetActorLocation(), NearestLandscape)
			|| not TryTraceLandscapeAt(World, &Unit, NearestLandscape, OutGround, HitName))
		{
			return false;
		}
		// Navmesh near the border can hang over the drop: only take a navmesh point that has landscape under it.
		const UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(&World);
		FNavLocation NavLocation;
		FVector SurfaceUnderNavmesh;
		if (NavSystem && NavSystem->ProjectPointToNavigation(OutGround, NavLocation, NavNearGroundExtent)
			&& TryTraceLandscapeAt(World, &Unit, NavLocation.Location, SurfaceUnderNavmesh, HitName))
		{
			OutGround = NavLocation.Location;
		}
		return true;
	}

	void PlaceAt(AActor& Unit, const FVector& Ground, const float OriginAboveGround)
	{
		// Teleport: no sweep through the landscape on the way up. TeleportPhysics, not ResetPhysics: a skeletal mesh
		// only moves its simulated bodies for TeleportPhysics (USkeletalMeshComponent::UpdateKinematicBonesToAnim), so
		// with ResetPhysics a vehicle's actor moved while its physics body stayed below the map and pulled the
		// actor back on the next physics sync. Callers zero the velocities themselves.
		Unit.SetActorLocation(Ground + FVector(0.0f, 0.0f, OriginAboveGround), false, nullptr,
		                      ETeleportType::TeleportPhysics);
	}
}

bool FRTSUnitGroundRecovery::TryLiftOutOfLandscape(AActor& Unit, const float OriginAboveGround, const float MinDepthCm)
{
	using namespace RTSUnitGroundRecoveryStatics;
	const UWorld* World = Unit.GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	// Down to the origin only: the trace hits the landscape just when its surface is above the origin, i.e. the unit
	// starts inside the ground. A landscape hole has no collision, so units in trenches are not touched.
	const FVector Origin = Unit.GetActorLocation();
	FVector Surface;
	FString HitName;
	if (not TryTraceLandscape(*World, &Unit, Origin + FVector(0.0f, 0.0f, LandscapeTraceHeight), Origin, Surface,
	                          HitName) || Surface.Z - Origin.Z < MinDepthCm)
	{
		return false;
	}
	PlaceAt(Unit, Surface, OriginAboveGround);
	UE_LOG(LogTemp, Display, TEXT("RTS_SPAWN_INSIDE_LANDSCAPE %s lifted from z%.0f onto the surface at z%.0f (%s)"),
	       *Unit.GetName(), Origin.Z, Surface.Z, *HitName);
	return true;
}

bool FRTSUnitGroundRecovery::TryFindLandscapeSurface(const UWorld& World, const FVector& Location, FVector& OutSurface)
{
	FString HitName;
	return RTSUnitGroundRecoveryStatics::TryTraceLandscapeAt(World, nullptr, Location, OutSurface, HitName);
}

bool FRTSUnitGroundRecovery::GetIsInsideLandscapeBorder(const UWorld& World, const FVector& Location)
{
	bool bHasLandscape = false;
	for (TActorIterator<ALandscapeProxy> ProxyIterator(&World); ProxyIterator; ++ProxyIterator)
	{
		for (const ULandscapeHeightfieldCollisionComponent* Component : ProxyIterator->CollisionComponents)
		{
			if (not IsValid(Component))
			{
				continue;
			}
			bHasLandscape = true;
			const FBox Box = Component->Bounds.GetBox();
			if (Location.X >= Box.Min.X && Location.X <= Box.Max.X && Location.Y >= Box.Min.Y && Location.Y <= Box.Max.Y)
			{
				return true;
			}
		}
	}
	return not bHasLandscape;
}

bool FRTSUnitGroundRecovery::TryPlaceBackOnGround(AActor& Unit, const float OriginAboveGround)
{
	using namespace RTSUnitGroundRecoveryStatics;
	UWorld* World = Unit.GetWorld();
	if (not IsValid(World))
	{
		return false;
	}
	const FVector Location = Unit.GetActorLocation();
	FVector Surface;
	FString HitName;
	if (TryTraceLandscapeAt(*World, &Unit, Location, Surface, HitName))
	{
		PlaceAt(Unit, Surface, OriginAboveGround);
		UE_LOG(LogTemp, Display, TEXT("RTS_FELL_OUT_OF_WORLD %s ground found on %s at z%.0f"), *Unit.GetName(), *HitName,
		       Surface.Z);
		return true;
	}
	// No landscape at this X/Y: the unit went over the map border. Only runs for a unit that fell, so the wide
	// searches cost nothing during normal play. The nearest navmesh alone is not enough: it can hang over the border
	// with nothing under it, and a unit put there fell again at once.
	FVector GroundInsideBorder;
	if (TryFindGroundInsideBorder(*World, Unit, GroundInsideBorder))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_FELL_OUT_OF_WORLD %s no landscape under %s; nearest ground at %s"),
		       *Unit.GetName(), *Location.ToCompactString(), *GroundInsideBorder.ToCompactString());
		PlaceAt(Unit, GroundInsideBorder, OriginAboveGround);
		return true;
	}
	// A map without a landscape: the navmesh is the only ground there is.
	const UNavigationSystemV1* NavSystem = FNavigationSystem::GetCurrent<UNavigationSystemV1>(World);
	FNavLocation NavLocation;
	if (NavSystem && NavSystem->ProjectPointToNavigation(Location, NavLocation, NavSearchExtent))
	{
		UE_LOG(LogTemp, Display, TEXT("RTS_FELL_OUT_OF_WORLD %s no landscape under %s; nearest navmesh %s"),
		       *Unit.GetName(), *Location.ToCompactString(), *NavLocation.Location.ToCompactString());
		PlaceAt(Unit, NavLocation.Location, OriginAboveGround);
		return true;
	}
	UE_LOG(LogTemp, Display, TEXT("RTS_FELL_OUT_OF_WORLD %s no landscape under %s and no navmesh near it"),
	       *Unit.GetName(), *Location.ToCompactString());
	return false;
}
