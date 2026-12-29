// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PDReach.h"

#include "Components/CapsuleComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Components/SkeletalMeshComponent.h"
#include "Engine/HitResult.h"
#include "GameFramework/Actor.h"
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

	/** @return Where the part's collision is nearest, or a guess when it has no shape that can tell. */
	FVector GuessNearestPoint(const UPrimitiveComponent& Part, const FVector& From)
	{
		FVector Point = From;
		if (const USkeletalMeshComponent* const Skeletal = Cast<USkeletalMeshComponent>(&Part))
		{
			FClosestPointOnPhysicsAsset Closest;
			constexpr bool bApproximate = false;
			if (Skeletal->GetClosestPointOnPhysicsAsset(From, Closest, bApproximate))
			{
				return Closest.Distance > 0.f ? Closest.ClosestWorldPosition : From;
			}
		}
		else if (Part.GetClosestPointOnCollision(From, Point) > 0.f)
		{
			return Point;
		}
		return Part.Bounds.GetBox().GetClosestPointTo(From);
	}

	/**
	 * @brief Only a point that a line really hits counts: a box round a part also holds empty air, and a stab that aims
	 * at air does no damage.
	 * @return Distance to the part, or a negative number when no line from here hits it.
	 */
	float FindOnComponent(UPrimitiveComponent& Part, const FVector& From, FVector& OutSurface)
	{
		const FVector Guess = GuessNearestPoint(Part, From);
		const FVector Centre = Part.Bounds.Origin;
		const FCollisionQueryParams Params(FName(TEXT("PDReach")), false);
		float Nearest = -1.f;
		// The guess can be the empty corner of a box, so lines to the middle follow: level, then to its real height.
		for (const FVector& Aim : {Guess, FVector(Centre.X, Centre.Y, From.Z), Centre})
		{
			FHitResult Hit;
			if (not Part.LineTraceComponent(Hit, From, Aim + (Aim - From).GetSafeNormal() * BehindPointCm, Params))
			{
				continue;
			}
			const FVector Surface = Hit.bStartPenetrating ? From : FVector(Hit.ImpactPoint);
			const float Distance = FVector::Dist(From, Surface);
			if (Nearest < 0.f || Distance < Nearest)
			{
				Nearest = Distance;
				OutSurface = Surface;
			}
		}
		return Nearest;
	}
}

float PDReach::FindNearestSurface(const AActor& Target, const FVector& From, const ECollisionChannel Channel,
                                  FVector& OutSurface)
{
	if (const ASquadUnit* const Soldier = Cast<ASquadUnit>(&Target))
	{
		return PDReachPrivate::FindOnSoldier(*Soldier, From, OutSurface);
	}
	float Nearest = TNumericLimits<float>::Max();
	constexpr bool bIncludeChildActors = true;
	Target.ForEachComponent<UPrimitiveComponent>(bIncludeChildActors, [&](UPrimitiveComponent* const Part)
	{
		if (not Part->IsQueryCollisionEnabled() || Part->GetCollisionResponseToChannel(Channel) != ECR_Block)
		{
			return;
		}
		FVector Surface = From;
		const float Distance = PDReachPrivate::FindOnComponent(*Part, From, Surface);
		if (Distance >= 0.f && Distance < Nearest)
		{
			Nearest = Distance;
			OutSurface = Surface;
		}
	});
	if (Nearest < TNumericLimits<float>::Max())
	{
		return Nearest;
	}
	// No line hits it from here: the middle, so that the unit comes closer instead of stabbing at air.
	OutSurface = Target.GetActorLocation();
	return FVector::Dist(From, OutSurface);
}
