// Copyright (C) Bas Blokzijl - All rights reserved.

#include "FreezeStrikeRules.h"

#include "Math/RandomStream.h"

namespace FreezeStrikeRulesPrivate
{
	// Spreads the per-strike jitter seeds apart, so strike 1 of seed 7 is not strike 0 of seed 8.
	constexpr uint32 StrikeSeedStride = 7919;

	bool GetIsInHqSafeZone(const FVector& Location, const FFreezeStrikeTargetTuning& Tuning)
	{
		if (Tuning.HqSafeRadius <= 0.f)
		{
			return false;
		}
		const float RadiusSquared = FMath::Square(Tuning.HqSafeRadius);
		return (Tuning.bHasHq && FVector::DistSquared2D(Location, Tuning.HqLocation) <= RadiusSquared)
			|| (Tuning.GuestHqLocation.IsSet()
				&& FVector::DistSquared2D(Location, Tuning.GuestHqLocation.GetValue()) <= RadiusSquared);
	}

	/** Weight and weighted centre of every candidate within the strike radius of one candidate. */
	float GetClusterAround(const FVector& ClusterSeedLocation,
	                       const TArray<FFreezeStrikeTargetCandidate>& Candidates,
	                       const float StrikeRadius, FVector& OutWeightedCentre)
	{
		const float RadiusSquared = FMath::Square(StrikeRadius);
		float ClusterWeight = 0.f;
		FVector WeightedLocationSum = FVector::ZeroVector;
		for (const FFreezeStrikeTargetCandidate& Candidate : Candidates)
		{
			if (Candidate.Weight <= 0.f
				|| FVector::DistSquared2D(Candidate.Location, ClusterSeedLocation) > RadiusSquared)
			{
				continue;
			}
			ClusterWeight += Candidate.Weight;
			WeightedLocationSum += Candidate.Location * Candidate.Weight;
		}
		OutWeightedCentre = ClusterWeight > 0.f ? WeightedLocationSum / ClusterWeight : ClusterSeedLocation;
		return ClusterWeight;
	}

	bool GetIsNearAnyLocation(const FVector& Location, const TArray<FVector>& OtherLocations, const float Radius)
	{
		const float RadiusSquared = FMath::Square(Radius);
		return OtherLocations.ContainsByPredicate([&Location, RadiusSquared](const FVector& OtherLocation)
		{
			return FVector::DistSquared2D(Location, OtherLocation) <= RadiusSquared;
		});
	}
}

int32 FreezeStrikeRules::GetStrikesAllowed(const int32 MissionStrikeCount, const bool bIsCampaignOperation,
                                           const bool bIsOperationLevel, const int32 MaxStrikesPerMission)
{
	if (not bIsCampaignOperation || not bIsOperationLevel)
	{
		return 0;
	}
	return FMath::Clamp(MissionStrikeCount, 0, FMath::Max(MaxStrikesPerMission, 0));
}

float FreezeStrikeRules::GetEarliestStrikeMissionSeconds(const int32 StrikeIndex, const int32 Seed,
                                                         const FFreezeStrikeScheduleTuning& Tuning)
{
	const int32 SafeStrikeIndex = FMath::Max(StrikeIndex, 0);
	const float MaxJitterSeconds = FMath::Max(Tuning.StrikeTimeJitterSeconds, 0.f);
	// Unsigned: a large operation seed must wrap, not overflow.
	const uint32 StrikeSeed = static_cast<uint32>(Seed)
		+ static_cast<uint32>(SafeStrikeIndex) * FreezeStrikeRulesPrivate::StrikeSeedStride;
	const FRandomStream JitterStream(static_cast<int32>(StrikeSeed));
	const float JitterSeconds = MaxJitterSeconds > 0.f ? JitterStream.FRandRange(0.f, MaxJitterSeconds) : 0.f;
	return FMath::Max(Tuning.FirstStrikeDelaySeconds, 0.f)
		+ SafeStrikeIndex * FMath::Max(Tuning.MinSecondsBetweenStrikes, 0.f)
		+ JitterSeconds;
}

bool FreezeStrikeRules::GetShouldFireStrike(const FFreezeStrikeScheduleState& State,
                                            const FFreezeStrikeScheduleTuning& Tuning)
{
	if (GetIsScheduleSpent(State) || State.MissionSeconds < State.RetryNotBeforeMissionSeconds)
	{
		return false;
	}
	if (State.MissionSeconds < GetEarliestStrikeMissionSeconds(State.StrikesFired, State.Seed, Tuning))
	{
		return false;
	}
	const bool bHasFiredBefore = State.LastStrikeMissionSeconds >= 0.f;
	if (not bHasFiredBefore)
	{
		return true;
	}
	// A strike that was late (no target for a while) still keeps the next one at a distance.
	return State.MissionSeconds - State.LastStrikeMissionSeconds >= Tuning.MinSecondsBetweenStrikes;
}

bool FreezeStrikeRules::GetIsScheduleSpent(const FFreezeStrikeScheduleState& State)
{
	return State.StrikesFired >= State.StrikesAllowed;
}

bool FreezeStrikeRules::TryPickTargetCluster(const TArray<FFreezeStrikeTargetCandidate>& Candidates,
                                             const FFreezeStrikeTargetTuning& Tuning, FVector& OutTargetLocation)
{
	using namespace FreezeStrikeRulesPrivate;
	if (Tuning.StrikeRadius <= 0.f)
	{
		return false;
	}
	float BestClusterWeight = 0.f;
	FVector BestClusterCentre = FVector::ZeroVector;
	for (const FFreezeStrikeTargetCandidate& ClusterSeed : Candidates)
	{
		if (ClusterSeed.Weight <= 0.f || GetIsInHqSafeZone(ClusterSeed.Location, Tuning))
		{
			continue;
		}
		FVector ClusterCentre = FVector::ZeroVector;
		const float ClusterWeight = GetClusterAround(ClusterSeed.Location, Candidates, Tuning.StrikeRadius,
		                                             ClusterCentre);
		// The centre of a cluster at the edge of the safe zone can lie inside it; that cluster is spared too.
		if (ClusterWeight <= BestClusterWeight || GetIsInHqSafeZone(ClusterCentre, Tuning))
		{
			continue;
		}
		BestClusterWeight = ClusterWeight;
		BestClusterCentre = ClusterCentre;
	}
	if (BestClusterWeight <= 0.f || BestClusterWeight < Tuning.MinClusterWeight)
	{
		return false;
	}
	OutTargetLocation = BestClusterCentre;
	return true;
}

bool FreezeStrikeRules::TryPickStructureTarget(const TArray<FFreezeStrikeTargetCandidate>& Structures,
                                               const TArray<FVector>& RecentTargets,
                                               const FFreezeStrikeStructureTuning& Tuning,
                                               FVector& OutTargetLocation)
{
	using namespace FreezeStrikeRulesPrivate;
	if (Tuning.StrikeRadius <= 0.f)
	{
		return false;
	}
	const float RecentWeightFactor = FMath::Clamp(Tuning.RecentTargetWeightFactor, 0.f, 1.f);
	float BestGroupWeight = 0.f;
	FVector BestGroupCentre = FVector::ZeroVector;
	for (const FFreezeStrikeTargetCandidate& GroupSeed : Structures)
	{
		if (GroupSeed.Weight <= 0.f)
		{
			continue;
		}
		FVector GroupCentre = FVector::ZeroVector;
		float GroupWeight = GetClusterAround(GroupSeed.Location, Structures, Tuning.StrikeRadius, GroupCentre);
		if (GetIsNearAnyLocation(GroupCentre, RecentTargets, Tuning.StrikeRadius))
		{
			GroupWeight *= RecentWeightFactor;
		}
		if (GroupWeight <= BestGroupWeight)
		{
			continue;
		}
		BestGroupWeight = GroupWeight;
		BestGroupCentre = GroupCentre;
	}
	if (BestGroupWeight <= 0.f)
	{
		return false;
	}
	OutTargetLocation = BestGroupCentre;
	return true;
}

bool FreezeStrikeRules::GetIsInsideStrike(const FVector& UnitLocation, const FVector& GroundZero,
                                          const float StrikeRadius)
{
	if (StrikeRadius <= 0.f)
	{
		return false;
	}
	return FVector::DistSquared2D(UnitLocation, GroundZero) <= FMath::Square(StrikeRadius);
}

EFreezeStrikeUnitEffect FreezeStrikeRules::GetUnitEffect(const EFreezeStrikeUnitKind UnitKind,
                                                         const bool bIsInsideStrike)
{
	if (not bIsInsideStrike)
	{
		return EFreezeStrikeUnitEffect::None;
	}
	switch (UnitKind)
	{
	case EFreezeStrikeUnitKind::Vehicle:
		return EFreezeStrikeUnitEffect::FreezeInPlace;
	case EFreezeStrikeUnitKind::Soldier:
		return EFreezeStrikeUnitEffect::Damage;
	case EFreezeStrikeUnitKind::DeployedBuilding:
	case EFreezeStrikeUnitKind::Other:
		return EFreezeStrikeUnitEffect::None;
	}
	return EFreezeStrikeUnitEffect::None;
}

float FreezeStrikeRules::GetVehicleFreezeSeconds(const FVector& UnitLocation, const FVector& GroundZero,
                                                 const float StrikeRadius, const float FullFreezeSeconds,
                                                 const float EdgeFreezeFraction)
{
	if (not GetIsInsideStrike(UnitLocation, GroundZero, StrikeRadius) || FullFreezeSeconds <= 0.f)
	{
		return 0.f;
	}
	const float DistanceFraction = FMath::Clamp(FVector::Dist2D(UnitLocation, GroundZero) / StrikeRadius, 0.f, 1.f);
	const float SafeEdgeFraction = FMath::Clamp(EdgeFreezeFraction, 0.f, 1.f);
	return FullFreezeSeconds * FMath::Lerp(1.f, SafeEdgeFraction, DistanceFraction);
}
