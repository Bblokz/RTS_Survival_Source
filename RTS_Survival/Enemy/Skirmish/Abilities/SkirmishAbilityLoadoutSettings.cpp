// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishAbilityLoadoutSettings.h"

namespace SkirmishAbilityLoadoutDefaults
{
	using EBxp = EBuildingExpansionType;
	using EDifficulty = ERTSGameDifficulty;

	FSkirmishAbilityCandidate Candidate(const EGlobalAbility Ability, const float Weight = 1.f,
	                                    const EDifficulty MinimumDifficulty = EDifficulty::NewToRTS,
	                                    const EBxp RequiredBuilding = EBxp::BXT_Invalid)
	{
		FSkirmishAbilityCandidate Result;
		Result.Ability = Ability;
		Result.Weight = Weight;
		Result.MinimumDifficulty = MinimumDifficulty;
		Result.RequiredBuilding = RequiredBuilding;
		return Result;
	}

	FSkirmishAbilitySlot Slot(const TCHAR* Name, const EDifficulty MinimumDifficulty, const float UnlockMinutes,
	                          const EBxp RequiredBuilding, const bool bDefensive, const bool bField, const bool bBase,
	                          TArray<FSkirmishAbilityCandidate> Candidates)
	{
		FSkirmishAbilitySlot Result;
		Result.SlotName = FName(Name);
		Result.MinimumDifficulty = MinimumDifficulty;
		Result.UnlockMinutes = UnlockMinutes;
		Result.RequiredBuilding = RequiredBuilding;
		Result.bMayHitDefensive = bDefensive;
		Result.bMayHitField = bField;
		Result.bMayHitBase = bBase;
		Result.Candidates = MoveTemp(Candidates);
		return Result;
	}

	FSkirmishAbilityDifficultyTiming Timing(const float TimeMultiplier, const float CooldownMultiplier,
	                                        const float MinSecondsBetweenStrikes, const float BaseTargetsFromMinutes)
	{
		FSkirmishAbilityDifficultyTiming Result;
		Result.TimeMultiplier = TimeMultiplier;
		Result.CooldownMultiplier = CooldownMultiplier;
		Result.MinSecondsBetweenStrikes = MinSecondsBetweenStrikes;
		Result.BaseTargetsFromMinutes = BaseTargetsFromMinutes;
		return Result;
	}

	// Never fills: base targets stay off on this difficulty.
	constexpr float NoBaseTargets = -1.f;
}

FSkirmishAbilityLoadoutTuning::FSkirmishAbilityLoadoutTuning()
{
	using namespace SkirmishAbilityLoadoutDefaults;
	Slots = MakeDefaultSlots();
	// New To RTS and Normal share every timing: they differ in how many slots they get.
	NewToRTS = Timing(1.f, 1.5f, 120.f, NoBaseTargets);
	Normal = Timing(1.f, 1.5f, 120.f, NoBaseTargets);
	Hard = Timing(0.8f, 1.f, 90.f, 20.f);
	Brutal = Timing(0.65f, 0.85f, 75.f, 0.f);
	Ironman = Timing(0.55f, 0.75f, 60.f, 0.f);
}

const FSkirmishAbilityDifficultyTiming& FSkirmishAbilityLoadoutTuning::GetTiming(const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS:
		return NewToRTS;
	case ERTSGameDifficulty::Hard:
		return Hard;
	case ERTSGameDifficulty::Brutal:
		return Brutal;
	case ERTSGameDifficulty::Ironman:
		return Ironman;
	case ERTSGameDifficulty::Normal:
	default:
		return Normal;
	}
}

TArray<FSkirmishAbilitySlot> FSkirmishAbilityLoadoutTuning::MakeDefaultSlots()
{
	using namespace SkirmishAbilityLoadoutDefaults;
	// Reinforcement drops are no slot: the AI's air drop field already flies them (DA_SkirmishAirDropField).
	TArray<FSkirmishAbilitySlot> Result;
	FSkirmishAbilitySlot Recon = Slot(TEXT("Recon"), EDifficulty::NewToRTS, 4.f, EBxp::BXT_Invalid, true, true, true,
	                                  {Candidate(EGlobalAbility::GA_SovietReconFlight)});
	Recon.bIsStrike = false;
	// A look every 3 minutes keeps perception fresh without a recon warning line every cooldown.
	constexpr float ReconRepeatSeconds = 180.f;
	Recon.MinSecondsBetweenUses = ReconRepeatSeconds;
	Result.Add(Recon);
	Result.Add(Slot(TEXT("LightStrike"), EDifficulty::NewToRTS, 12.f, EBxp::BTX_RusAirDropField, true, true, false,
	                {
		                Candidate(EGlobalAbility::GA_2xPE2Strafing), Candidate(EGlobalAbility::GA_2xIl2Strafing),
		                Candidate(EGlobalAbility::GA_2xYak3Strafing)
	                }));
	Result.Add(Slot(TEXT("Barrage"), EDifficulty::Normal, 15.f, EBxp::BTX_RusResearchCenter, true, false, false,
	                {Candidate(EGlobalAbility::GA_SovietSmallBarrage)}));
	const TArray<FSkirmishAbilityCandidate> MediumStrikes = {
		Candidate(EGlobalAbility::GA_4xPE2Strafing), Candidate(EGlobalAbility::GA_2xMiG21RocketStrike),
		Candidate(EGlobalAbility::GA_2xSu2Bombing), Candidate(EGlobalAbility::GA_2xSu2TankBusters)
	};
	Result.Add(Slot(TEXT("MediumStrike"), EDifficulty::Hard, 18.f, EBxp::BTX_RusAirDropField, true, true, false,
	                MediumStrikes));
	Result.Add(Slot(TEXT("Heavy"), EDifficulty::Brutal, 25.f, EBxp::BTX_RusAirDropField, true, true, true,
	                {
		                Candidate(EGlobalAbility::GA_SovietLargeBarrage, 1.f, EDifficulty::Brutal,
		                          EBxp::BTX_RusResearchCenter),
		                Candidate(EGlobalAbility::GA_SovietLargeBarrageVariation, 1.f, EDifficulty::Brutal,
		                          EBxp::BTX_RusResearchCenter),
		                Candidate(EGlobalAbility::GA_HeavyCarpet_PE8_500Gr),
		                Candidate(EGlobalAbility::GA_HeavyCarpet_PE8_1000Gr),
		                Candidate(EGlobalAbility::GA_HeavyCarpet_PE8_3000Gr, 0.5f),
		                Candidate(EGlobalAbility::GA_SovietRadixiteNuke, 0.5f, EDifficulty::Ironman)
	                }));
	// Ironman's extra slot: a second medium strike (a different one: a loadout holds every ability once).
	Result.Add(Slot(TEXT("SecondStrike"), EDifficulty::Ironman, 18.f, EBxp::BTX_RusAirDropField, true, true, false,
	                MediumStrikes));
	return Result;
}

void USkirmishAbilityLoadoutSettings::ResetToDefaults()
{
	Tuning = FSkirmishAbilityLoadoutTuning();
}
