// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishPerceptionRecord.h"

#include "SkirmishPerceptionSettings.h"
#include "RTS_Survival/Game/Players/RTSPlayers.h"

const TCHAR* SkirmishPerception::GetThreatName(const ESkirmishPerceivedThreat Threat)
{
	switch (Threat)
	{
	case ESkirmishPerceivedThreat::AirAttack:
		return TEXT("air_attack");
	case ESkirmishPerceivedThreat::Armour:
		return TEXT("armour");
	case ESkirmishPerceivedThreat::HeavyArmour:
		return TEXT("heavy_armour");
	case ESkirmishPerceivedThreat::Infantry:
		return TEXT("infantry");
	case ESkirmishPerceivedThreat::Artillery:
		return TEXT("artillery");
	default:
		return TEXT("unknown");
	}
}

const TCHAR* SkirmishPerception::GetNeedName(const ESkirmishPerceivedNeed Need)
{
	switch (Need)
	{
	case ESkirmishPerceivedNeed::AntiAir:
		return TEXT("anti_air");
	case ESkirmishPerceivedNeed::AntiTank:
		return TEXT("anti_tank");
	case ESkirmishPerceivedNeed::AntiInfantry:
		return TEXT("anti_infantry");
	case ESkirmishPerceivedNeed::CounterArtillery:
		return TEXT("counter_artillery");
	default:
		return TEXT("unknown");
	}
}

float FSkirmishDecayingScore::GetAt(const double Now, const float HalfLifeSeconds) const
{
	if (M_Score <= 0.f)
	{
		return 0.f;
	}
	const double Elapsed = FMath::Max(0.0, Now - M_WrittenAt);
	if (HalfLifeSeconds <= 0.f)
	{
		return Elapsed > 0.0 ? 0.f : M_Score;
	}
	constexpr double HalvingBase = 0.5;
	return M_Score * static_cast<float>(FMath::Pow(HalvingBase, Elapsed / HalfLifeSeconds));
}

void FSkirmishDecayingScore::Add(const float Amount, const double Now, const float HalfLifeSeconds)
{
	M_Score = GetAt(Now, HalfLifeSeconds) + FMath::Max(0.f, Amount);
	M_WrittenAt = Now;
}

void FSkirmishDecayingScore::HoldPeak(const float Amount, const double Now, const float HalfLifeSeconds)
{
	M_Score = FMath::Max(GetAt(Now, HalfLifeSeconds), Amount);
	M_WrittenAt = Now;
}

void FSkirmishPerceptionRecord::AddEvidence(const int32 HostilePlayer, const ESkirmishPerceivedThreat Threat,
	const float Amount, const double Now, const FSkirmishPerceptionTuning& Tuning)
{
	if (Threat >= ESkirmishPerceivedThreat::Count || Amount <= 0.f)
	{
		return;
	}
	M_Players.FindOrAdd(HostilePlayer).Scores[static_cast<int32>(Threat)].Add(Amount, Now, GetHalfLife(Threat, Tuning));
}

void FSkirmishPerceptionRecord::ObserveStrength(const int32 HostilePlayer, const ESkirmishPerceivedThreat Threat,
	const float Amount, const double Now, const FSkirmishPerceptionTuning& Tuning)
{
	if (Threat >= ESkirmishPerceivedThreat::Count || Amount <= 0.f)
	{
		return;
	}
	M_Players.FindOrAdd(HostilePlayer).Scores[static_cast<int32>(Threat)].HoldPeak(Amount, Now,
	                                                                               GetHalfLife(Threat, Tuning));
}

float FSkirmishPerceptionRecord::GetThreatScore(const ESkirmishPerceivedThreat Threat, const double Now,
	const FSkirmishPerceptionTuning& Tuning) const
{
	if (Threat >= ESkirmishPerceivedThreat::Count)
	{
		return 0.f;
	}
	const float HalfLife = GetHalfLife(Threat, Tuning);
	float Total = 0.f;
	for (const TPair<int32, FPlayerScores>& Player : M_Players)
	{
		Total += Player.Value.Scores[static_cast<int32>(Threat)].GetAt(Now, HalfLife);
	}
	return Total;
}

float FSkirmishPerceptionRecord::GetThreatScoreOfPlayer(const int32 HostilePlayer, const ESkirmishPerceivedThreat Threat,
	const double Now, const FSkirmishPerceptionTuning& Tuning) const
{
	const FPlayerScores* const Player = M_Players.Find(HostilePlayer);
	if (Player == nullptr || Threat >= ESkirmishPerceivedThreat::Count)
	{
		return 0.f;
	}
	return Player->Scores[static_cast<int32>(Threat)].GetAt(Now, GetHalfLife(Threat, Tuning));
}

float FSkirmishPerceptionRecord::GetNeedScore(const ESkirmishPerceivedNeed Need, const double Now,
	const FSkirmishPerceptionTuning& Tuning) const
{
	switch (Need)
	{
	case ESkirmishPerceivedNeed::AntiAir:
		return GetThreatScore(ESkirmishPerceivedThreat::AirAttack, Now, Tuning);
	case ESkirmishPerceivedNeed::AntiTank:
		return GetThreatScore(ESkirmishPerceivedThreat::Armour, Now, Tuning);
	case ESkirmishPerceivedNeed::AntiInfantry:
		return GetThreatScore(ESkirmishPerceivedThreat::Infantry, Now, Tuning);
	case ESkirmishPerceivedNeed::CounterArtillery:
		return GetThreatScore(ESkirmishPerceivedThreat::Artillery, Now, Tuning);
	default:
		return 0.f;
	}
}

int32 FSkirmishPerceptionRecord::GetNeedLevel(const ESkirmishPerceivedNeed Need, const double Now,
	const FSkirmishPerceptionTuning& Tuning) const
{
	if (Need >= ESkirmishPerceivedNeed::Count)
	{
		return 0;
	}
	return CountThresholdsReached(GetThresholds(Need, Tuning), GetNeedScore(Need, Now, Tuning));
}

void FSkirmishPerceptionRecord::KeepOnlyPlayers(const uint8 HostilePlayerMask)
{
	for (auto It = M_Players.CreateIterator(); It; ++It)
	{
		if (not FRTSPlayers::IsPlayerInMask(It.Key(), HostilePlayerMask))
		{
			It.RemoveCurrent();
		}
	}
}

int32 FSkirmishPerceptionRecord::CountThresholdsReached(const TArray<float>& Thresholds, const float Score)
{
	int32 Reached = 0;
	for (const float Threshold : Thresholds)
	{
		// A threshold of zero or less would be reached with no evidence at all.
		if (Threshold > 0.f && Score >= Threshold)
		{
			++Reached;
		}
	}
	return Reached;
}

float FSkirmishPerceptionRecord::GetHalfLife(const ESkirmishPerceivedThreat Threat,
	const FSkirmishPerceptionTuning& Tuning)
{
	return Threat == ESkirmishPerceivedThreat::AirAttack ? Tuning.AirAttackHalfLifeSeconds : Tuning.ArmySeenHalfLifeSeconds;
}

const TArray<float>& FSkirmishPerceptionRecord::GetThresholds(const ESkirmishPerceivedNeed Need,
	const FSkirmishPerceptionTuning& Tuning)
{
	switch (Need)
	{
	case ESkirmishPerceivedNeed::AntiTank:
		return Tuning.AntiTankThresholds;
	case ESkirmishPerceivedNeed::AntiInfantry:
		return Tuning.AntiInfantryThresholds;
	case ESkirmishPerceivedNeed::CounterArtillery:
		return Tuning.ArtilleryThresholds;
	default:
		return Tuning.AntiAirThresholds;
	}
}
