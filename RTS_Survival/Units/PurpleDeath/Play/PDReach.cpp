// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDReach.h"

#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"
#include "PDHullPoints.h"
#include "RTS_Survival/Units/SquadController.h"
#include "RTS_Survival/Units/Squads/SquadUnit/SquadUnit.h"

namespace PDReachPrivate
{
	float FindOnSoldier(const ASquadUnit& Soldier, const FVector& From, FVector& OutSurface)
	{
		const UCapsuleComponent* const Capsule = Soldier.GetCapsuleComponent();
		const float Radius = IsValid(Capsule) ? Capsule->GetScaledCapsuleRadius() : 0.f;
		const FVector Centre = Soldier.GetActorLocation();
		const FVector ToAttacker = (From - Centre).GetSafeNormal2D();
		OutSurface = Centre + ToAttacker * Radius;
		return FMath::Max(FVector::Dist(From, Centre) - Radius, 0.f);
	}

	// How far a line goes on behind the point it is aimed at.
	constexpr float BehindPointCm = 60.f;

	/**
	 * @param OutPoint [out] Where the part is nearest, or a guess when it has no shape that can tell.
	 * @param OutStrikeAt [out] Where a strike aims first. The nearest spot of a modelled hull is often the tip of a
	 * mudguard, and a worm that bores at a tip goes round it without touching: the side of its box leads into the hull.
	 * @return Whether the point is no guess.
	 */
	bool FindNearestPoint(const UPrimitiveComponent& Part, const FVector& From, FVector& OutPoint, FVector& OutStrikeAt)
	{
		OutPoint = From;
		OutStrikeAt = Part.Bounds.GetBox().GetClosestPointTo(From);
		if (const USkeletalMeshComponent* const Skeletal = Cast<USkeletalMeshComponent>(&Part))
		{
			FClosestPointOnPhysicsAsset Closest;
			constexpr bool bApproximate = false;
			if (Skeletal->GetClosestPointOnPhysicsAsset(From, Closest, bApproximate))
			{
				OutPoint = Closest.Distance > 0.f ? Closest.ClosestWorldPosition : From;
				OutStrikeAt = OutPoint;
				return true;
			}
		}
		else if (PDHullPoints::FindNearest(Part, From, OutPoint))
		{
			return true;
		}
		else if (Part.GetClosestPointOnCollision(From, OutPoint) > 0.f)
		{
			OutStrikeAt = OutPoint;
			return true;
		}
		OutPoint = OutStrikeAt;
		return false;
	}

	/** What is known of a target after some of its parts. */
	struct FReading
	{
		// To the nearest part, whether a line hits it or not.
		float Distance = TNumericLimits<float>::Max();
		// To the nearest place that a line from the attacker hits. A stab that aims at anything else does no damage.
		float ToHit = TNumericLimits<float>::Max();
		FVector Surface = FVector::ZeroVector;
	};

	/** @return Whether a line that way hits the part; then the reading knows the place when it is nearer. */
	bool TryLine(UPrimitiveComponent& Part, const FVector& From, const FVector& Aim, FReading& InOutReading)
	{
		const FCollisionQueryParams Params(FName(TEXT("PDReach")), false);
		FHitResult Hit;
		if (not Part.LineTraceComponent(Hit, From, Aim + (Aim - From).GetSafeNormal() * BehindPointCm, Params))
		{
			return false;
		}
		const FVector Surface = Hit.bStartPenetrating ? From : FVector(Hit.ImpactPoint);
		const float Distance = FVector::Dist(From, Surface);
		if (Distance < InOutReading.ToHit)
		{
			InOutReading.ToHit = Distance;
			InOutReading.Surface = Surface;
		}
		return true;
	}

	/** Finds where to strike the part. */
	void FindStrike(UPrimitiveComponent& Part, const FVector& From, const FVector& StrikeAt, const FVector& Point, FReading& InOutReading)
	{
		const bool bHitsFirst = TryLine(Part, From, StrikeAt, InOutReading);
		if (bHitsFirst && StrikeAt == Point)
		{
			// Nothing is nearer than the nearest point.
			return;
		}
		// The side of a box can be empty air, so lines to the middle follow: level, then to its real height.
		const FVector Centre = Part.Bounds.Origin;
		const bool bHitsLevel = TryLine(Part, From, FVector(Centre.X, Centre.Y, From.Z), InOutReading);
		const bool bHitsCentre = TryLine(Part, From, Centre, InOutReading);
		if (not bHitsFirst && not bHitsLevel && not bHitsCentre)
		{
			// Between the plates of an open vehicle these can all go through; the nearest spot is there for certain.
			(void)TryLine(Part, From, Point, InOutReading);
		}
	}

	/**
	 * @brief A line can just miss the edge of a thin plate, and goes through a plate that is modelled with its back to the
	 * attacker, such as the rear of a Luchs. So the distance does not depend on whether it hits.
	 */
	void ReadPart(UPrimitiveComponent& Part, const FVector& From, FReading& InOutReading)
	{
		FVector Point;
		FVector StrikeAt;
		if (FindNearestPoint(Part, From, Point, StrikeAt))
		{
			InOutReading.Distance = FMath::Min(InOutReading.Distance, static_cast<float>(FVector::Dist(From, Point)));
		}
		FindStrike(Part, From, StrikeAt, Point, InOutReading);
		InOutReading.Distance = FMath::Min(InOutReading.Distance, InOutReading.ToHit);
	}
}

const AActor& PDReach::FindNearestBody(const AActor& Target, const FVector& From)
{
	const ASquadController* const Squad = Cast<ASquadController>(&Target);
	const AActor* Nearest = &Target;
	if (not IsValid(Squad))
	{
		return *Nearest;
	}
	double NearestSquared = TNumericLimits<double>::Max();
	for (const ASquadUnit* const Soldier : Squad->GetSquadUnitsForNetRoster())
	{
		const double Squared = IsValid(Soldier) ? FVector::DistSquared(Soldier->GetActorLocation(), From) : NearestSquared;
		if (Squared < NearestSquared)
		{
			NearestSquared = Squared;
			Nearest = Soldier;
		}
	}
	return *Nearest;
}

float PDReach::FindNearestSurface(const AActor& Target, const FVector& From, const ECollisionChannel Channel,
                                  FVector& OutSurface)
{
	if (const ASquadUnit* const Soldier = Cast<ASquadUnit>(&FindNearestBody(Target, From)))
	{
		return PDReachPrivate::FindOnSoldier(*Soldier, From, OutSurface);
	}
	PDReachPrivate::FReading Reading;
	constexpr bool bIncludeChildActors = true;
	Target.ForEachComponent<UPrimitiveComponent>(bIncludeChildActors, [&](UPrimitiveComponent* const Part)
	{
		if (not Part->IsQueryCollisionEnabled() || Part->GetCollisionResponseToChannel(Channel) != ECR_Block)
		{
			return;
		}
		const bool bCanBeNearer = Part->Bounds.GetBox().ComputeSquaredDistanceToPoint(From)
			< FMath::Square(static_cast<double>(Reading.ToHit));
		if (bCanBeNearer)
		{
			PDReachPrivate::ReadPart(*Part, From, Reading);
		}
	});
	if (Reading.ToHit < TNumericLimits<float>::Max())
	{
		OutSurface = Reading.Surface;
		return Reading.Distance;
	}
	// No line hits it from here: the middle, so that the unit comes closer instead of stabbing at air.
	OutSurface = Target.GetActorLocation();
	return FVector::Dist(From, OutSurface);
}
