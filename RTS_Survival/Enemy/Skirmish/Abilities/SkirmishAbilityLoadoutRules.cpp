// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishAbilityLoadoutRules.h"

namespace SkirmishAbilityLoadoutRulesPrivate
{
	constexpr double SecondsPerMinute = 60.0;

	bool IsAtLeast(const ERTSGameDifficulty Difficulty, const ERTSGameDifficulty Minimum)
	{
		return static_cast<uint8>(Difficulty) >= static_cast<uint8>(Minimum);
	}

	/** @return The candidates this slot may still draw: allowed on the difficulty, weighted, not drawn before. */
	TArray<const FSkirmishAbilityCandidate*> GetOpenCandidates(const FSkirmishAbilitySlot& Slot,
	                                                          const ERTSGameDifficulty Difficulty,
	                                                          const TSet<EGlobalAbility>& Drawn)
	{
		TArray<const FSkirmishAbilityCandidate*> Open;
		for (const FSkirmishAbilityCandidate& Candidate : Slot.Candidates)
		{
			if (Candidate.Ability != EGlobalAbility::GA_None && Candidate.Weight > 0.f
				&& IsAtLeast(Difficulty, Candidate.MinimumDifficulty) && not Drawn.Contains(Candidate.Ability))
			{
				Open.Add(&Candidate);
			}
		}
		return Open;
	}

	const FSkirmishAbilityCandidate* PickWeighted(const TArray<const FSkirmishAbilityCandidate*>& Open,
	                                              FRandomStream& Random)
	{
		float TotalWeight = 0.f;
		for (const FSkirmishAbilityCandidate* Candidate : Open)
		{
			TotalWeight += Candidate->Weight;
		}
		float Roll = Random.FRandRange(0.f, TotalWeight);
		for (const FSkirmishAbilityCandidate* Candidate : Open)
		{
			Roll -= Candidate->Weight;
			if (Roll <= 0.f)
			{
				return Candidate;
			}
		}
		return Open.IsEmpty() ? nullptr : Open.Last();
	}

	bool IsNear(const FVector& Target, const TArray<FVector>& Structures, const float Radius)
	{
		const double RadiusSquared = FMath::Square(static_cast<double>(Radius));
		return Structures.ContainsByPredicate([&Target, RadiusSquared](const FVector& Structure)
		{
			return FVector::DistSquared2D(Structure, Target) <= RadiusSquared;
		});
	}
}

TArray<FSkirmishDrawnAbility> SkirmishAbilityLoadoutRules::DrawLoadout(const FSkirmishAbilityLoadoutTuning& Tuning,
                                                                      const ERTSGameDifficulty Difficulty,
                                                                      FRandomStream& Random)
{
	using namespace SkirmishAbilityLoadoutRulesPrivate;
	TArray<FSkirmishDrawnAbility> Loadout;
	TSet<EGlobalAbility> Drawn;
	for (int32 SlotIndex = 0; SlotIndex < Tuning.Slots.Num(); ++SlotIndex)
	{
		const FSkirmishAbilitySlot& Slot = Tuning.Slots[SlotIndex];
		if (not IsAtLeast(Difficulty, Slot.MinimumDifficulty))
		{
			continue;
		}
		const FSkirmishAbilityCandidate* const Picked = PickWeighted(GetOpenCandidates(Slot, Difficulty, Drawn), Random);
		if (not Picked)
		{
			continue;
		}
		Drawn.Add(Picked->Ability);
		FSkirmishDrawnAbility Entry;
		Entry.SlotIndex = SlotIndex;
		Entry.Ability = Picked->Ability;
		Entry.RequiredBuilding = Picked->RequiredBuilding != EBuildingExpansionType::BXT_Invalid
			                         ? Picked->RequiredBuilding
			                         : Slot.RequiredBuilding;
		Loadout.Add(Entry);
	}
	return Loadout;
}

int32 SkirmishAbilityLoadoutRules::CountSlotsForDifficulty(const FSkirmishAbilityLoadoutTuning& Tuning,
                                                           const ERTSGameDifficulty Difficulty)
{
	return Tuning.Slots.FilterByPredicate([Difficulty](const FSkirmishAbilitySlot& Slot)
	{
		return SkirmishAbilityLoadoutRulesPrivate::IsAtLeast(Difficulty, Slot.MinimumDifficulty);
	}).Num();
}

double SkirmishAbilityLoadoutRules::GetUnlockSeconds(const FSkirmishAbilitySlot& Slot,
                                                     const FSkirmishAbilityDifficultyTiming& Timing)
{
	return Slot.UnlockMinutes * Timing.TimeMultiplier * SkirmishAbilityLoadoutRulesPrivate::SecondsPerMinute;
}

bool SkirmishAbilityLoadoutRules::GetMayHitTarget(const FSkirmishAbilitySlot& Slot,
                                                  const FSkirmishAbilityDifficultyTiming& Timing,
                                                  const ESkirmishAbilityTarget Target, const double MatchSeconds)
{
	switch (Target)
	{
	case ESkirmishAbilityTarget::Defensive:
		return Slot.bMayHitDefensive;
	case ESkirmishAbilityTarget::Field:
		return Slot.bMayHitField;
	case ESkirmishAbilityTarget::Base:
	default:
		break;
	}
	if (not Slot.bMayHitBase)
	{
		return false;
	}
	// Recon looks; it does not hurt, so the difficulty's base rule is for strikes only.
	if (not Slot.bIsStrike)
	{
		return true;
	}
	return Timing.BaseTargetsFromMinutes >= 0.f
		&& MatchSeconds >= Timing.BaseTargetsFromMinutes * SkirmishAbilityLoadoutRulesPrivate::SecondsPerMinute;
}

ESkirmishAbilityTarget SkirmishAbilityLoadoutRules::ClassifyTarget(const FVector& Target,
                                                                   const TArray<FVector>& HostileStructures,
                                                                   const TArray<FVector>& OwnStructures,
                                                                   const float BaseRadius,
                                                                   const float DefensiveRadius)
{
	using namespace SkirmishAbilityLoadoutRulesPrivate;
	if (IsNear(Target, HostileStructures, BaseRadius))
	{
		return ESkirmishAbilityTarget::Base;
	}
	return IsNear(Target, OwnStructures, DefensiveRadius) ? ESkirmishAbilityTarget::Defensive : ESkirmishAbilityTarget::Field;
}

const TCHAR* SkirmishAbilityLoadoutRules::GetTargetName(const ESkirmishAbilityTarget Target)
{
	switch (Target)
	{
	case ESkirmishAbilityTarget::Defensive:
		return TEXT("defensive");
	case ESkirmishAbilityTarget::Field:
		return TEXT("field");
	case ESkirmishAbilityTarget::Base:
	default:
		return TEXT("base");
	}
}
