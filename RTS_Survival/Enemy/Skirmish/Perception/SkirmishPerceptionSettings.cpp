// Copyright (C) Bas Blokzijl - All rights reserved.

#include "SkirmishPerceptionSettings.h"

namespace SkirmishPerceptionSettingsText
{
	FString JoinThresholds(const TArray<float>& Thresholds)
	{
		FString Joined;
		for (const float Threshold : Thresholds)
		{
			Joined += FString::Printf(TEXT("%s%.1f"), Joined.IsEmpty() ? TEXT("") : TEXT("/"), Threshold);
		}
		return Joined;
	}
}

FString FSkirmishPerceptionTuning::Describe() const
{
	using namespace SkirmishPerceptionSettingsText;
	return FString::Printf(
		TEXT("air_half_life=%.0fs strike=%.2f sighting=%.2f anti_air_at=%s army_half_life=%.0fs anti_tank_at=%s "
			"anti_infantry_at=%s artillery_at=%s training_per_level=%.2f"),
		AirAttackHalfLifeSeconds, AirStrikeAbilityEvidence, AircraftSightingEvidence, *JoinThresholds(AntiAirThresholds),
		ArmySeenHalfLifeSeconds, *JoinThresholds(AntiTankThresholds), *JoinThresholds(AntiInfantryThresholds),
		*JoinThresholds(ArtilleryThresholds), TrainingPressurePerLevel);
}

void USkirmishPerceptionSettings::ResetToDefaults()
{
	Tuning = FSkirmishPerceptionTuning();
}
