// Copyright (C) Bas Blokzijl - All rights reserved.

#include "CoopParisRules.h"

namespace CoopParisRulesPrivate
{
	constexpr int32 TwoCrowns = 2;
	// The nest whose burst takes the metro station.
	constexpr int32 MetroNest = 1;
}

FCoopParisRules::FCoopParisRules(const FCoopParisTuning& Tuning)
	: M_Tuning(Tuning), M_Hold(Tuning.Hold)
{
}

int32 FCoopParisRules::CountCrowns(const uint8 Mask)
{
	return FMath::CountBits(Mask & CoopParis::AllCrowns);
}

void FCoopParisRules::Step(const FCoopParisFacts& Facts, TArray<FCoopParisOrder>& OutOrders)
{
	if (M_Result != ECoopParisResult::Running)
	{
		return;
	}
	const int64 PassedMs = bM_HasStarted ? FMath::Max<int64>(0, Facts.Now - M_Now) : 0;
	bM_HasStarted = true;
	M_Now = Facts.Now;
	if (Facts.LivingHeadquarters != CoopParis::BothPlayers)
	{
		constexpr uint8 Host = 1;
		constexpr uint8 Guest = 2;
		M_LostHeadquarters = (Facts.LivingHeadquarters & CoopParis::PlayerBit(Host)) == 0 ? Host : Guest;
		M_Result = ECoopParisResult::Defeat;
		M_Phase = ECoopParisPhase::Over;
		OutOrders.Add({ECoopParisCommand::Lose});
		return;
	}
	if (M_Phase == ECoopParisPhase::Arriving)
	{
		M_Phase = Facts.bHasArrived ? ECoopParisPhase::Crowns : M_Phase;
		return;
	}
	M_CutArteries |= Facts.CutArteries | Facts.DeadNests;
	M_Counted = Facts.PlayerFlags & ~Facts.Swallowed & CoopParis::AllCrowns;
	if (M_Phase == ECoopParisPhase::Crowns)
	{
		StepHold(Facts, PassedMs);
	}
	// Before the nests: squads that got out in the step in which the second nest bursts are out.
	bM_IsMetroFreed |= Facts.bIsMetroFreed && not bM_IsMetroLost;
	StepNests(Facts, OutOrders);
	StepBreak(Facts, OutOrders);
	StepHeart(Facts, OutOrders);
}

double FCoopParisRules::FindLoss(const FCoopParisFacts& Facts) const
{
	using namespace CoopParisRulesPrivate;
	const int32 Crowns = CountCrowns(M_Counted);
	if (Crowns >= TwoCrowns)
	{
		return Crowns > TwoCrowns ? M_Tuning.LossOfThree : M_Tuning.LossOfTwo;
	}
	const uint8 Old = M_Tuning.bDrainsBesideOldNest ? GetCrownsOfOldNests(Facts.Now) & Facts.PlayerFlags : 0;
	return CountCrowns(M_Counted | Old) >= TwoCrowns ? M_Tuning.LossBesideOldNest : 0.0;
}

uint8 FCoopParisRules::GetCrownsOfOldNests(const int64 Now) const
{
	uint8 Crowns = 0;
	for (const FCoopParisNest& Nest : M_Nests)
	{
		const bool bIsOld = Nest.Phase == ECoopParisNestPhase::Alive && Now - Nest.BurstAt >= M_Tuning.OldNestMs;
		Crowns |= bIsOld ? CoopParis::Bit(Nest.Crown) : 0;
	}
	return Crowns;
}

void FCoopParisRules::StepHold(const FCoopParisFacts& Facts, const int64 PassedMs)
{
	M_Loss = FindLoss(Facts);
	if (not Facts.bIsFilmRunning)
	{
		for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
		{
			const bool bIsHeld = (M_Counted & CoopParis::Bit(CoopParis::CrownAt(Index))) != 0;
			M_HeldMs[Index] += bIsHeld ? PassedMs : 0;
		}
		M_Hold -= M_Loss * PassedMs / CoopParis::MsPerSecond;
	}
	if (Facts.bIsSovietHeadquartersGone && not bM_HasTakenHeadquarters)
	{
		bM_HasTakenHeadquarters = true;
		M_Hold -= M_Tuning.LossOfHeadquarters;
	}
	M_Hold = FMath::Max(0.0, M_Hold - Facts.DrainedPoints);
}

void FCoopParisRules::ScheduleNests(const int64 Now)
{
	int64 Earliest = Now + M_Tuning.WarningMs;
	for (int32 Ordinal = 0; Ordinal < CoopParis::CrownCount; ++Ordinal)
	{
		FCoopParisNest& Nest = M_Nests[Ordinal];
		if (Nest.BurstAt == 0 && M_Hold <= M_Tuning.Hold * M_Tuning.Thresholds[Ordinal])
		{
			Nest.BurstAt = Earliest;
		}
		if (Nest.BurstAt == 0)
		{
			return;
		}
		Earliest = FMath::Max(Earliest, Nest.BurstAt + M_Tuning.SpacingMs);
	}
}

ECoopParisCrown FCoopParisRules::PickEntrance() const
{
	int32 Best = INDEX_NONE;
	for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
	{
		bool bIsUsed = false;
		for (const FCoopParisNest& Nest : M_Nests)
		{
			bIsUsed |= Nest.Phase != ECoopParisNestPhase::Waiting && Nest.Crown == CoopParis::CrownAt(Index);
		}
		if (not bIsUsed && (Best == INDEX_NONE || M_HeldMs[Index] > M_HeldMs[Best]))
		{
			Best = Index;
		}
	}
	return CoopParis::CrownAt(FMath::Max(Best, 0));
}

void FCoopParisRules::Warn(FCoopParisNest& Nest, TArray<FCoopParisOrder>& OutOrders)
{
	Nest.Crown = PickEntrance();
	Nest.Phase = ECoopParisNestPhase::Warned;
	OutOrders.Add({ECoopParisCommand::WarnNest, Nest.Crown});
}

void FCoopParisRules::Burst(const int32 Ordinal, TArray<FCoopParisOrder>& OutOrders)
{
	FCoopParisNest& Nest = M_Nests[Ordinal];
	Nest.Phase = ECoopParisNestPhase::Alive;
	Nest.BurstAt = FMath::Min(Nest.BurstAt == 0 ? M_Now : Nest.BurstAt, M_Now);
	OutOrders.Add({ECoopParisCommand::BurstNest, Nest.Crown});
	if (Ordinal == CoopParisRulesPrivate::MetroNest && not bM_IsMetroFreed && not bM_IsMetroLost)
	{
		bM_IsMetroLost = true;
		OutOrders.Add({ECoopParisCommand::LoseMetro});
	}
}

void FCoopParisRules::StepNests(const FCoopParisFacts& Facts, TArray<FCoopParisOrder>& OutOrders)
{
	ScheduleNests(Facts.Now);
	// Once the hold is gone nothing keeps the remaining nests asleep.
	const bool bIsHoldGone = M_Hold <= 0.0;
	for (int32 Ordinal = 0; Ordinal < CoopParis::CrownCount; ++Ordinal)
	{
		FCoopParisNest& Nest = M_Nests[Ordinal];
		const bool bIsDue = Nest.BurstAt != 0 && Facts.Now >= Nest.BurstAt - M_Tuning.WarningMs;
		if (Nest.Phase == ECoopParisNestPhase::Waiting && (bIsDue || bIsHoldGone))
		{
			Warn(Nest, OutOrders);
		}
		if (Nest.Phase == ECoopParisNestPhase::Warned && (Facts.Now >= Nest.BurstAt || bIsHoldGone))
		{
			Burst(Ordinal, OutOrders);
			// A nest that has just opened cannot be dead already.
			continue;
		}
		if (Nest.Phase == ECoopParisNestPhase::Alive && (Facts.DeadNests & CoopParis::Bit(Nest.Crown)) != 0)
		{
			Nest.Phase = ECoopParisNestPhase::Dead;
		}
	}
}

uint8 FCoopParisRules::GetLivingArteries() const
{
	uint8 Living = 0;
	for (const FCoopParisNest& Nest : M_Nests)
	{
		Living |= Nest.Phase == ECoopParisNestPhase::Alive ? CoopParis::Bit(Nest.Crown) : 0;
	}
	return Living & ~M_CutArteries;
}

void FCoopParisRules::StepBreak(const FCoopParisFacts& Facts, TArray<FCoopParisOrder>& OutOrders)
{
	if (M_Phase == ECoopParisPhase::Crowns && M_Hold <= 0.0)
	{
		M_Phase = ECoopParisPhase::Breaking;
		M_Loss = 0.0;
		OutOrders.Add({ECoopParisCommand::BreakSoviets});
		return;
	}
	if (M_Phase != ECoopParisPhase::Breaking)
	{
		return;
	}
	if (not bM_IsHeartOpen && (Facts.bMayOpenHeart || Facts.bIsBreakOver))
	{
		bM_IsHeartOpen = true;
		OutOrders.Add({ECoopParisCommand::OpenHeart});
		for (int32 Index = 0; Index < CoopParis::CrownCount; ++Index)
		{
			const ECoopParisCrown Crown = CoopParis::CrownAt(Index);
			if ((GetLivingArteries() & CoopParis::Bit(Crown)) != 0)
			{
				OutOrders.Add({ECoopParisCommand::OpenArtery, Crown});
			}
		}
	}
	if (Facts.bIsBreakOver)
	{
		M_Phase = ECoopParisPhase::MotherNest;
	}
}

void FCoopParisRules::StepHeart(const FCoopParisFacts& Facts, TArray<FCoopParisOrder>& OutOrders)
{
	if (not bM_IsHeartOpen)
	{
		return;
	}
	// Not during the film of its opening: units keep shooting while the players cannot give orders yet.
	const bool bMayBeHurt = M_Phase == ECoopParisPhase::MotherNest && GetLivingArteries() == 0;
	if (not bM_IsHeartExposed && bMayBeHurt)
	{
		bM_IsHeartExposed = true;
		OutOrders.Add({ECoopParisCommand::ExposeHeart});
	}
	if (Facts.bIsHeartDead)
	{
		M_Phase = ECoopParisPhase::Over;
		M_Result = ECoopParisResult::Victory;
		OutOrders.Add({ECoopParisCommand::Win});
	}
}

ECoopParisStageState FCoopParisRules::GetNestStage(const int32 Ordinal) const
{
	switch (M_Nests[Ordinal].Phase)
	{
	case ECoopParisNestPhase::Waiting: return ECoopParisStageState::Hidden;
	case ECoopParisNestPhase::Dead: return ECoopParisStageState::Completed;
	default: return ECoopParisStageState::Active;
	}
}

ECoopParisStageState FCoopParisRules::GetMetroStage() const
{
	if (bM_IsMetroFreed)
	{
		return ECoopParisStageState::Completed;
	}
	return bM_IsMetroLost ? ECoopParisStageState::Failed : ECoopParisStageState::Active;
}

ECoopParisStageState FCoopParisRules::GetStage(const ECoopParisStage Stage) const
{
	using enum ECoopParisStageState;
	const bool bIsWon = M_Result == ECoopParisResult::Victory;
	if (Stage == ECoopParisStage::Arrival)
	{
		return M_Phase == ECoopParisPhase::Arriving ? Active : Completed;
	}
	if (M_Phase == ECoopParisPhase::Arriving)
	{
		return Hidden;
	}
	switch (Stage)
	{
	case ECoopParisStage::KeepHQs:
		return M_LostHeadquarters ? Failed : bIsWon ? Completed : Active;
	case ECoopParisStage::ThreeCrowns:
		return M_Hold <= 0.0 ? Completed : Active;
	case ECoopParisStage::NestFirst:
	case ECoopParisStage::NestSecond:
	case ECoopParisStage::NestThird:
		return GetNestStage(static_cast<int32>(Stage) - static_cast<int32>(ECoopParisStage::NestFirst));
	case ECoopParisStage::SovietsBreak:
		return M_Hold > 0.0 ? Hidden : M_Phase == ECoopParisPhase::Breaking ? Active : Completed;
	case ECoopParisStage::MotherNest:
		return bIsWon ? Completed : M_Phase == ECoopParisPhase::MotherNest ? Active : Hidden;
	default:
		return GetMetroStage();
	}
}
