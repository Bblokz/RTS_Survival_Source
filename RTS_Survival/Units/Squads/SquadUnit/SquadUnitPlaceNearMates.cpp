// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SquadUnitPlaceNearMates.h"

#include "Components/CapsuleComponent.h"
#include "Engine/OverlapResult.h"
#include "Engine/World.h"
#include "GameFramework/CharacterMovementComponent.h"
#include "NavigationData.h"
#include "NavigationSystem.h"
#include "RTS_Survival/RTSCollisionTraceChannels.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"
#include "RTS_Survival/Utils/UnitGroundRecovery/RTSUnitGroundRecovery.h"

namespace SquadUnitPlaceNearMatesPrivate
{
	constexpr int32 Directions = 8;
	constexpr double FullTurnDegrees = 360.0;
	// Long searches over the whole map are the dear part.
	constexpr int32 MaximumPathSearches = 8;

	FVector GetFeet(const ASquadUnit& Soldier)
	{
		const UCapsuleComponent* const Capsule = Soldier.GetCapsuleComponent();
		const double HalfHeight = IsValid(Capsule) ? Capsule->GetScaledCapsuleHalfHeight() : 0.0;
		return Soldier.GetActorLocation() - FVector::UpVector * HalfHeight;
	}
}

FSquadUnitPlaceNearMates::FSquadUnitPlaceNearMates(const ASquadUnit& Soldier, const TArray<ASquadUnit*>& Squad,
                                                   const UNavigationSystemV1& Navigation, const ANavigationData& NavData,
                                                   const FSharedConstNavQueryFilter& Filter)
	: M_Soldier(Soldier)
	  , M_Squad(Squad)
	  , M_Navigation(Navigation)
	  , M_NavData(NavData)
	  , M_Filter(Filter)
{
}

bool FSquadUnitPlaceNearMates::Find(const FCanStartFrom CanStartFrom, FVector& OutFeet, FString& OutReason)
{
	const TArray<FMate> Mates = CollectMates();
	for (const FMate& Mate : Mates)
	{
		if (FindBesideMate(Mate, CanStartFrom, OutFeet))
		{
			OutReason = FString::Printf(TEXT("beside %s%s"), *Mate.Name, Mate.bIsWalking ? TEXT(", who walks") : TEXT(""));
			return true;
		}
	}
	if (not Mates.IsEmpty())
	{
		return false;
	}
	// The whole squad is off the navmesh. The nearest piece can be a walled yard, so a place with the whole way comes first.
	for (const bool bWholeWay : {true, false})
	{
		M_PathSearches = 0;
		if (FindNearSquad(CanStartFrom, bWholeWay, OutFeet))
		{
			OutReason = TEXT("nearest to the squad, no mate stands on the navmesh");
			return true;
		}
	}
	return false;
}

TArray<FSquadUnitPlaceNearMates::FMate> FSquadUnitPlaceNearMates::CollectMates() const
{
	const FVector StandingExtent(50.0, 50.0, 100.0);
	TArray<FMate> Mates;
	for (ASquadUnit* const Other : M_Squad)
	{
		const bool bCounts = IsValid(Other) && Other != &M_Soldier && Other->IsUnitAlive() && Other->GetAttachParentActor() == nullptr
			&& IsValid(Other->GetCharacterMovement()) && Other->GetCharacterMovement()->IsMovingOnGround();
		FMate Mate;
		if (not bCounts || not Project(SquadUnitPlaceNearMatesPrivate::GetFeet(*Other), StandingExtent, Mate.Feet))
		{
			continue;
		}
		Mate.Forward = Other->GetActorForwardVector().GetSafeNormal2D();
		Mate.bIsWalking = Other->GetIsPathFollowingActive();
		Mate.DistanceCm = FVector::Dist(Other->GetActorLocation(), M_Soldier.GetActorLocation());
		Mate.Name = Other->GetName();
		Mates.Add(MoveTemp(Mate));
	}
	// One who walks got his path, so the order starts from there.
	Mates.Sort([](const FMate& Left, const FMate& Right)
	{
		return Left.bIsWalking != Right.bIsWalking ? Left.bIsWalking : Left.DistanceCm < Right.DistanceCm;
	});
	return Mates;
}

bool FSquadUnitPlaceNearMates::FindBesideMate(const FMate& Mate, const FCanStartFrom CanStartFrom, FVector& OutFeet)
{
	using namespace SquadUnitPlaceNearMatesPrivate;
	const FVector SpotExtent(30.0, 30.0, 100.0);
	constexpr bool bWholeWay = false;
	for (const double Radius : {120.0, 200.0, 300.0})
	{
		for (int32 Index = 0; Index < Directions; ++Index)
		{
			// Behind him first, out of his way.
			const FVector Offset = (-Mate.Forward * Radius).RotateAngleAxis(FullTurnDegrees / Directions * Index, FVector::UpVector);
			FVector Feet;
			FVector Edge;
			// A straight walk over the navmesh from the mate: no wall, water or roof edge lies in between.
			const bool bIsBesideHim = Project(Mate.Feet + Offset, SpotExtent, Feet)
				&& not M_NavData.Raycast(Mate.Feet, Feet, Edge, M_Filter);
			if (not bIsBesideHim || not GetIsFree(Feet))
			{
				continue;
			}
			if (++M_PathSearches > MaximumPathSearches)
			{
				return false;
			}
			if (CanStartFrom(Feet, bWholeWay))
			{
				OutFeet = Feet;
				return true;
			}
		}
	}
	return false;
}

bool FSquadUnitPlaceNearMates::FindNearSquad(const FCanStartFrom CanStartFrom, const bool bWholeWay, FVector& OutFeet)
{
	using namespace SquadUnitPlaceNearMatesPrivate;
	FVector Sum = FVector::ZeroVector;
	int32 Living = 0;
	for (ASquadUnit* const Other : M_Squad)
	{
		if (IsValid(Other) && Other->IsUnitAlive())
		{
			Sum += GetFeet(*Other);
			++Living;
		}
	}
	const FVector Middle = Living > 0 ? Sum / Living : GetFeet(M_Soldier);
	// Down to the ground from a rock or a roof, but never up onto one.
	constexpr double MaximumRiseCm = 200.0;
	const FVector SpotExtent(150.0, 150.0, 1500.0);
	for (const double Radius : {0.0, 300.0, 600.0, 1000.0, 1500.0, 2500.0})
	{
		for (int32 Index = 0; Index < (Radius > 0.0 ? Directions : 1); ++Index)
		{
			const FVector Offset = FVector(Radius, 0.0, 0.0).RotateAngleAxis(FullTurnDegrees / Directions * Index, FVector::UpVector);
			FVector Feet;
			if (not Project(Middle + Offset, SpotExtent, Feet) || Feet.Z > Middle.Z + MaximumRiseCm || not GetIsFree(Feet))
			{
				continue;
			}
			if (++M_PathSearches > MaximumPathSearches)
			{
				return false;
			}
			if (CanStartFrom(Feet, bWholeWay))
			{
				OutFeet = Feet;
				return true;
			}
		}
	}
	return false;
}

bool FSquadUnitPlaceNearMates::Project(const FVector& Place, const FVector& Extent, FVector& OutFeet) const
{
	FNavLocation Spot;
	if (not M_Navigation.ProjectPointToNavigation(Place, Spot, Extent, &M_NavData, M_Filter))
	{
		return false;
	}
	OutFeet = Spot.Location;
	return FRTSUnitGroundRecovery::GetIsInsideLandscapeBorder(*M_Soldier.GetWorld(), OutFeet);
}

bool FSquadUnitPlaceNearMates::GetIsFree(const FVector& Feet) const
{
	const UCapsuleComponent* const Capsule = M_Soldier.GetCapsuleComponent();
	if (not IsValid(Capsule))
	{
		return false;
	}
	// Above the slope he stands on, which would count as solid otherwise.
	constexpr double LiftCm = 25.0;
	const FVector Middle = Feet + FVector::UpVector * (Capsule->GetScaledCapsuleHalfHeight() + LiftCm);
	const FCollisionShape Shape = Capsule->GetCollisionShape();
	FCollisionQueryParams Query(SCENE_QUERY_STAT(SquadUnitPlaceNearMates), false, &M_Soldier);
	const UWorld& World = *M_Soldier.GetWorld();
	if (World.OverlapBlockingTestByChannel(Middle, FQuat::Identity, Capsule->GetCollisionObjectType(), Shape, Query,
	                                       FCollisionResponseParams(Capsule->GetCollisionResponseToChannels())))
	{
		return false;
	}
	FCollisionObjectQueryParams Bodies;
	for (const ECollisionChannel Channel : {COLLISION_OBJ_PLAYER, COLLISION_OBJ_ENEMY, ECC_Vehicle, COLLISION_OBJ_ENEMY_HULL})
	{
		Bodies.AddObjectTypesToQuery(Channel);
	}
	TArray<FOverlapResult> Found;
	World.OverlapMultiByObjectType(Found, Middle, FQuat::Identity, Bodies, Shape, Query);
	// Of a unit's many shapes only its body stops the mouse; circles for ranges and triggers do not.
	return not Found.ContainsByPredicate([](const FOverlapResult& Result)
	{
		const UPrimitiveComponent* const Body = Result.GetComponent();
		return IsValid(Body) && Body->GetCollisionResponseToChannel(ECC_Visibility) == ECR_Block;
	});
}
