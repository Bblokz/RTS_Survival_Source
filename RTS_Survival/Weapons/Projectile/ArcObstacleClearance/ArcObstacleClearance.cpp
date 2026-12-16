// Copyright (C) Bas Blokzijl - All rights reserved.

#include "ArcObstacleClearance.h"

#include "Engine/World.h"
#include "GameFramework/Pawn.h"

namespace ArcObstacleClearancePrivate
{
	constexpr int32 ArcCheckSegments = 16;
	// The ends of the arc are left out of the check: the gunner's own vehicle and the ground at the target.
	constexpr float ArcCheckStartAlpha = 0.04f;
	constexpr float ArcCheckEndAlpha = 0.94f;
	// Soldiers and vehicles on the path are not cover the arc must clear: they are skipped, up to this many.
	constexpr int32 MaxIgnoredUnits = 8;
	// A parabola that leaves at pitch P over distance D peaks D * tan(P) / 4 above the line between its ends.
	constexpr float ParabolaApexPerTanPitch = 0.25f;

	FVector GetArcLocation(const FArcObstacleBallisticArc& Arc, const float Alpha)
	{
		const float Seconds = Arc.TimeToTarget * Alpha;
		return Arc.LaunchLocation + Arc.LaunchVelocity * Seconds
			- FVector(0.f, 0.f, 0.5f * Arc.Gravity * Seconds * Seconds);
	}

	bool GetIsSegmentBlocked(const UWorld& World, const FVector& From, const FVector& To,
	                         const ECollisionChannel TraceChannel, FCollisionQueryParams& QueryParams,
	                         int32& InOutIgnoredUnits, FString& OutBlocker)
	{
		FHitResult Hit;
		while (World.LineTraceSingleByChannel(Hit, From, To, TraceChannel, QueryParams))
		{
			AActor* HitActor = Hit.GetActor();
			if (not IsValid(HitActor) || not HitActor->IsA<APawn>() || InOutIgnoredUnits >= MaxIgnoredUnits)
			{
				OutBlocker = IsValid(HitActor) ? HitActor->GetName() : TEXT("no actor");
				return true;
			}
			QueryParams.AddIgnoredActor(HitActor);
			++InOutIgnoredUnits;
		}
		return false;
	}
}

float ArcObstacleClearance::GetMaxApexAboveHighestEnd(const float HorizontalDistance)
{
	using namespace ArcObstacleClearancePrivate;
	return HorizontalDistance * FMath::Tan(FMath::DegreesToRadians(MaxLobPitchDegrees)) * ParabolaApexPerTanPitch;
}

bool ArcObstacleClearance::GetIsArcBlocked(const UWorld& World, const FArcObstacleBallisticArc& Arc,
                                           const ECollisionChannel TraceChannel,
                                           const FCollisionQueryParams& QueryParams, FString& OutBlocker)
{
	using namespace ArcObstacleClearancePrivate;
	if (Arc.TimeToTarget <= KINDA_SMALL_NUMBER)
	{
		return false;
	}
	FCollisionQueryParams SegmentParams = QueryParams;
	int32 IgnoredUnits = 0;
	FVector Previous = GetArcLocation(Arc, ArcCheckStartAlpha);
	for (int32 Segment = 1; Segment <= ArcCheckSegments; ++Segment)
	{
		const float Alpha = FMath::Lerp(ArcCheckStartAlpha, ArcCheckEndAlpha,
		                                static_cast<float>(Segment) / ArcCheckSegments);
		const FVector Next = GetArcLocation(Arc, Alpha);
		if (GetIsSegmentBlocked(World, Previous, Next, TraceChannel, SegmentParams, IgnoredUnits, OutBlocker))
		{
			return true;
		}
		Previous = Next;
	}
	return false;
}

#if RTS_WITH_MAP_TESTS
FArcObstacleClearanceStats& ArcObstacleClearance::GetMutableStats()
{
	static FArcObstacleClearanceStats Stats;
	return Stats;
}

const FArcObstacleClearanceStats& ArcObstacleClearance::GetStats()
{
	return GetMutableStats();
}

void ArcObstacleClearance::ResetStats()
{
	GetMutableStats() = FArcObstacleClearanceStats();
}
#endif
