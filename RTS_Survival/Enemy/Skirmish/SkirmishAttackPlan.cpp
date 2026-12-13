#include "SkirmishAttackPlan.h"

#include "SkirmishPersonality.h"
#include "SkirmishPersonalitySettings.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

namespace SkirmishAttackPlanPrivate
{
	const FSkirmishAttackSplitRule NeverSplit{1, 0.f};

	double GetYawDegrees(const FVector& From, const FVector& To)
	{
		return FMath::RadiansToDegrees(FMath::Atan2(To.Y - From.Y, To.X - From.X));
	}

	/** @return The smallest distance from the location to one of the picked structures. */
	double GetDistanceToNearestPicked(const FVector& Location, TConstArrayView<FVector> Structures,
		const TArray<int32>& Picked)
	{
		double NearestSquared = TNumericLimits<double>::Max();
		for (const int32 PickedIndex : Picked)
		{
			NearestSquared = FMath::Min(NearestSquared, FVector::DistSquared2D(Location, Structures[PickedIndex]));
		}
		return FMath::Sqrt(NearestSquared);
	}

	int32 FindNearestStructure(TConstArrayView<FVector> Structures, const FVector& From)
	{
		int32 NearestIndex = INDEX_NONE;
		double NearestSquared = TNumericLimits<double>::Max();
		for (int32 StructureIndex = 0; StructureIndex < Structures.Num(); ++StructureIndex)
		{
			const double DistanceSquared = FVector::DistSquared2D(From, Structures[StructureIndex]);
			if (DistanceSquared < NearestSquared)
			{
				NearestSquared = DistanceSquared;
				NearestIndex = StructureIndex;
			}
		}
		return NearestIndex;
	}

	/** @return The unpicked structure furthest from every picked one, or INDEX_NONE when none is far enough. */
	int32 FindFurthestUnpicked(TConstArrayView<FVector> Structures, const TArray<int32>& Picked)
	{
		int32 FurthestIndex = INDEX_NONE;
		double FurthestDistance = SkirmishAttackPlan::MinTargetSeparation;
		for (int32 StructureIndex = 0; StructureIndex < Structures.Num(); ++StructureIndex)
		{
			if (Picked.Contains(StructureIndex))
			{
				continue;
			}
			const double Distance = GetDistanceToNearestPicked(Structures[StructureIndex], Structures, Picked);
			if (Distance >= FurthestDistance)
			{
				FurthestDistance = Distance;
				FurthestIndex = StructureIndex;
			}
		}
		return FurthestIndex;
	}

	/** @return True when two neighbouring offsets lie closer than the staging separation. */
	bool GetNeedsSpreading(const TArray<double>& Offsets, const TArray<int32>& SortedOrder)
	{
		for (int32 OrderIndex = 1; OrderIndex < SortedOrder.Num(); ++OrderIndex)
		{
			const double Gap = Offsets[SortedOrder[OrderIndex]] - Offsets[SortedOrder[OrderIndex - 1]];
			if (Gap < SkirmishAttackPlan::MinStagingSeparationDegrees)
			{
				return true;
			}
		}
		return false;
	}

	/** Puts the offsets one staging separation apart around their mean, keeping their order and the flank limit. */
	void SpreadOffsets(TArray<double>& InOutOffsets)
	{
		using namespace SkirmishAttackPlan;
		TArray<int32> SortedOrder;
		double Sum = 0.0;
		for (int32 OffsetIndex = 0; OffsetIndex < InOutOffsets.Num(); ++OffsetIndex)
		{
			SortedOrder.Add(OffsetIndex);
			Sum += InOutOffsets[OffsetIndex];
		}
		SortedOrder.StableSort([&InOutOffsets](const int32 First, const int32 Second)
		{
			return InOutOffsets[First] < InOutOffsets[Second];
		});
		if (not GetNeedsSpreading(InOutOffsets, SortedOrder))
		{
			return;
		}
		const double HalfSpan = (InOutOffsets.Num() - 1) * MinStagingSeparationDegrees * 0.5;
		const double MeanLimit = FMath::Max(0.0, MaxFlankDegrees - HalfSpan);
		const double Mean = FMath::Clamp(Sum / InOutOffsets.Num(), -MeanLimit, MeanLimit);
		for (int32 OrderIndex = 0; OrderIndex < SortedOrder.Num(); ++OrderIndex)
		{
			InOutOffsets[SortedOrder[OrderIndex]] = Mean - HalfSpan + OrderIndex * MinStagingSeparationDegrees;
		}
	}
}

FSkirmishAttackSplitRule SkirmishAttackPlan::GetPersonalitySplitRule(const ESkirmishPersonality Personality)
{
	switch (Personality)
	{
	case ESkirmishPersonality::Aggressive:
		return {3, 0.6f};
	case ESkirmishPersonality::Defensive:
		return {2, 0.3f};
	case ESkirmishPersonality::Steamroller:
		return SkirmishAttackPlanPrivate::NeverSplit;
	default:
		return {2, 0.45f};
	}
}

FSkirmishAttackSplitRule SkirmishAttackPlan::ResolveSplitRule(const ESkirmishPersonality Personality,
	const bool bIsTurtle, const FSkirmishAttackStyle* StyleOverride, const ERTSGameDifficulty Difficulty)
{
	if (bIsTurtle || Difficulty == ERTSGameDifficulty::NewToRTS)
	{
		return SkirmishAttackPlanPrivate::NeverSplit;
	}
	FSkirmishAttackSplitRule Rule = GetPersonalitySplitRule(Personality);
	if (StyleOverride && StyleOverride->bOverrideSplitAttacks)
	{
		Rule.MaxProngs = StyleOverride->MaxAttackProngs;
		Rule.SplitChance = StyleOverride->SplitAttackChance;
	}
	Rule.MaxProngs = FMath::Clamp(Rule.MaxProngs, 1, MaxProngsAllowed);
	Rule.SplitChance = Rule.MaxProngs > 1 ? FMath::Clamp(Rule.SplitChance, 0.f, 1.f) : 0.f;
	return Rule;
}

int32 SkirmishAttackPlan::GetUnitsPerProng(const int32 UnmassedMinimum)
{
	return FMath::Max(MinUnitsPerProng, UnmassedMinimum);
}

TArray<int32> SkirmishAttackPlan::ChooseProngTargets(const TConstArrayView<FVector> Structures,
	const FVector& AttackerBase, const int32 MaxTargets)
{
	TArray<int32> Picked;
	const int32 MainTarget = SkirmishAttackPlanPrivate::FindNearestStructure(Structures, AttackerBase);
	if (MainTarget == INDEX_NONE || MaxTargets < 1)
	{
		return Picked;
	}
	Picked.Add(MainTarget);
	while (Picked.Num() < MaxTargets)
	{
		const int32 NextTarget = SkirmishAttackPlanPrivate::FindFurthestUnpicked(Structures, Picked);
		if (NextTarget == INDEX_NONE)
		{
			break;
		}
		Picked.Add(NextTarget);
	}
	return Picked;
}

FSkirmishSplitDecision SkirmishAttackPlan::StepSplit(FSkirmishSplitHold& InOutHold, const FSkirmishAttackSplitRule& Rule,
	const FSkirmishSplitWave& Wave, const float SplitRoll, const double Now)
{
	const int32 UnitsPerProng = FMath::Max(1, Wave.UnitsPerProng);
	const int32 ProngsAllowed = FMath::Min(Rule.MaxProngs, Wave.TargetCount);
	const bool bWasHolding = InOutHold.bActive;
	// The roll is taken once: a pending hold already won it.
	if (ProngsAllowed < 2 || (not bWasHolding && SplitRoll >= Rule.SplitChance))
	{
		InOutHold = FSkirmishSplitHold();
		return {};
	}
	const int32 UnitsUsable = FMath::Min(Wave.FreeUnits, Wave.MaximumGroup);
	const int32 ProngsAffordable = FMath::Min(ProngsAllowed, UnitsUsable / UnitsPerProng);
	if (ProngsAffordable >= 2)
	{
		InOutHold = FSkirmishSplitHold();
		return {ESkirmishSplitStep::SendSplit, ProngsAffordable};
	}
	// A wave that can never fill two groups, and a saved wave that already waited, go as they are.
	const bool bCanEverSplit = Wave.MaximumGroup >= 2 * UnitsPerProng && not Wave.bIsMassedWave;
	const bool bHeldLongEnough = bWasHolding && Now - InOutHold.HeldSince >= Wave.Cooldown * SplitHoldMaxCooldowns;
	if (not bCanEverSplit || bHeldLongEnough)
	{
		InOutHold = FSkirmishSplitHold();
		return {};
	}
	if (not bWasHolding)
	{
		InOutHold.bActive = true;
		InOutHold.HeldSince = Now;
	}
	return {ESkirmishSplitStep::Hold, 1};
}

TArray<int32> SkirmishAttackPlan::SplitGroupSizes(const int32 GroupSize, const int32 Prongs)
{
	TArray<int32> Sizes;
	if (Prongs < 1 || GroupSize < 0)
	{
		return Sizes;
	}
	Sizes.Init(GroupSize / Prongs, Prongs);
	Sizes[0] += GroupSize % Prongs;
	return Sizes;
}

FVector SkirmishAttackPlan::GetBaseCentre(const TConstArrayView<FVector> Structures, double& OutRadius)
{
	OutRadius = 0.0;
	if (Structures.IsEmpty())
	{
		return FVector::ZeroVector;
	}
	FVector Sum = FVector::ZeroVector;
	for (const FVector& Structure : Structures)
	{
		Sum += Structure;
	}
	const FVector Centre = Sum / Structures.Num();
	for (const FVector& Structure : Structures)
	{
		OutRadius = FMath::Max(OutRadius, FVector::Dist2D(Centre, Structure));
	}
	return Centre;
}

TArray<double> SkirmishAttackPlan::GetStagingBearingOffsets(const TConstArrayView<FVector> TargetLocations,
	const FVector& BaseCentre, const FVector& AttackerBase)
{
	// A target on the centre itself has no side of its own: its group comes from the attacker's side.
	constexpr double OnCentreDistance = 100.0;
	const double AttackerYaw = SkirmishAttackPlanPrivate::GetYawDegrees(BaseCentre, AttackerBase);
	TArray<double> Offsets;
	Offsets.Reserve(TargetLocations.Num());
	for (const FVector& Target : TargetLocations)
	{
		const bool bIsOnCentre = FVector::Dist2D(BaseCentre, Target) < OnCentreDistance;
		const double TargetYaw = SkirmishAttackPlanPrivate::GetYawDegrees(BaseCentre, Target);
		const double Offset = bIsOnCentre ? 0.0 : FMath::FindDeltaAngleDegrees(AttackerYaw, TargetYaw);
		Offsets.Add(FMath::Clamp(Offset, -MaxFlankDegrees, MaxFlankDegrees));
	}
	if (Offsets.Num() > 1)
	{
		SkirmishAttackPlanPrivate::SpreadOffsets(Offsets);
	}
	return Offsets;
}

FVector SkirmishAttackPlan::GetStagingLocation(const FVector& BaseCentre, const double BaseRadius,
	const FVector& AttackerBase, const double BearingOffsetDegrees, const double StandOff)
{
	const double YawRadians = FMath::DegreesToRadians(
		SkirmishAttackPlanPrivate::GetYawDegrees(BaseCentre, AttackerBase) + BearingOffsetDegrees);
	const FVector Direction(FMath::Cos(YawRadians), FMath::Sin(YawRadians), 0.0);
	return BaseCentre + Direction * (BaseRadius + StandOff);
}

bool SkirmishAttackPlan::GetIsProngStaged(const int32 UnitsAlive, const int32 UnitsArrivedOrStopped)
{
	return UnitsAlive > 0 && UnitsArrivedOrStopped >= UnitsAlive;
}

ESkirmishStagingStep SkirmishAttackPlan::StepStaging(const TConstArrayView<bool> ProngsStaged,
	const bool bAnyProngInContact, const double SecondsStaging)
{
	if (SecondsStaging < StagingFirstCheckSeconds)
	{
		return ESkirmishStagingStep::Wait;
	}
	if (bAnyProngInContact)
	{
		return ESkirmishStagingStep::LaunchContact;
	}
	if (not ProngsStaged.Contains(false))
	{
		return ESkirmishStagingStep::LaunchAllStaged;
	}
	return SecondsStaging >= StagingTimeoutSeconds ? ESkirmishStagingStep::LaunchTimeout : ESkirmishStagingStep::Wait;
}

const TCHAR* SkirmishAttackPlan::ToString(const ESkirmishStagingStep Step)
{
	switch (Step)
	{
	case ESkirmishStagingStep::LaunchAllStaged:
		return TEXT("all_staged");
	case ESkirmishStagingStep::LaunchContact:
		return TEXT("contact");
	case ESkirmishStagingStep::LaunchTimeout:
		return TEXT("timeout");
	default:
		return TEXT("wait");
	}
}
