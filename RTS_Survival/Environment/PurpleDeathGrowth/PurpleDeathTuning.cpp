// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathTuning.h"

#include "Misc/Crc.h"
#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"
#include "UObject/UnrealType.h"

namespace PurpleDeathTuning
{
	constexpr float LeastSeconds = 1.f;
	// As in the details panel: with more the short spines come faster than they can be seen coming.
	constexpr float MostSpines = 3.f;

	/** @return Hits after which the health is exactly so many times as large, see UPurpleDeathGrowthSettings::HitsToHealth. */
	float MultiplyHealth(const float Hits, const float Times)
	{
		constexpr float HalfHit = 0.5f;
		return FMath::Max(Hits - HalfHit, HalfHit) * Times + HalfHit;
	}
}

FPurpleDeathVehiclePace FPurpleDeathSwallowNumbers::GetPace() const
{
	FPurpleDeathVehiclePace Pace;
	Pace.LightSeconds = LightSeconds;
	Pace.MediumSeconds = MediumSeconds;
	Pace.HeavySeconds = HeavySeconds;
	Pace.DrivingRate = DrivingRate;
	Pace.RecoverRate = RecoverRate;
	return Pace;
}

FPurpleDeathBalance FPurpleDeathBalance::FromSettings()
{
	const UPurpleDeathGrowthSettings& Settings = UPurpleDeathGrowthSettings::Get();
	FPurpleDeathBalance Balance;
	Balance.NewToRTS = Settings.NewToRTS;
	Balance.Normal = Settings.Normal;
	Balance.Hard = Settings.Hard;
	Balance.Brutal = Settings.Brutal;
	Balance.Spines = Settings.Spines;
	Balance.Cover.SecondsToKillInfantry = Settings.SecondsToKillInfantry;
	Balance.Cover.ExposureSeconds = Settings.ExposureSeconds;
	Balance.Cover.HeartFrontCmPerSecond = Settings.HeartFrontCmPerSecond;
	Balance.Cover.MaxBoilsPerNest = Settings.MaxBoilsPerNest;
	Balance.Cover.MaxBoilsOfHeart = Settings.MaxBoilsOfHeart;
	Balance.Cover.BoilRegrowSeconds = Settings.BoilRegrowSeconds;
	Balance.Cover.BoilHoleRadiusCm = Settings.BoilHoleRadiusCm;
	return Balance;
}

const FPurpleDeathDifficulty& FPurpleDeathBalance::GetDifficulty(const ERTSGameDifficulty Difficulty) const
{
	switch (Difficulty)
	{
	case ERTSGameDifficulty::NewToRTS: return NewToRTS;
	case ERTSGameDifficulty::Hard: return Hard;
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman: return Brutal;
	default: return Normal;
	}
}

UPurpleDeathTuning::UPurpleDeathTuning()
	: NewToRTS(FPurpleDeathDifficulty::GetBuiltIn(ERTSGameDifficulty::NewToRTS))
	, Hard(FPurpleDeathDifficulty::GetBuiltIn(ERTSGameDifficulty::Hard))
	, Brutal(FPurpleDeathDifficulty::GetBuiltIn(ERTSGameDifficulty::Brutal))
{
	// As DefaultGame.ini had them for Coop_Paris on 2026-12-26: a real army shoots 30 hits off the mother nest in 11 seconds.
	NewToRTS.HeartHits = 176.f;
	Normal.HeartHits = 240.f;
	Hard.HeartHits = 288.f;
	Brutal.HeartHits = 336.f;
}

void UPurpleDeathTuning::Multiply(FPurpleDeathDifficulty& Difficulty) const
{
	using namespace PurpleDeathTuning;
	Difficulty.NestHits = MultiplyHealth(Difficulty.NestHits, NestHealth);
	Difficulty.HeartHits = MultiplyHealth(Difficulty.HeartHits, MotherNestHealth);
	Difficulty.SpineDamageMlt *= SpineDamage;
	Difficulty.SpineNumberMlt = FMath::Min(Difficulty.SpineNumberMlt * NumberOfSpines, MostSpines);
}

FPurpleDeathBalance UPurpleDeathTuning::MakeBalance() const
{
	using namespace PurpleDeathTuning;
	FPurpleDeathBalance Balance;
	Balance.NewToRTS = NewToRTS;
	Balance.Normal = Normal;
	Balance.Hard = Hard;
	Balance.Brutal = Brutal;
	for (FPurpleDeathDifficulty* const Difficulty : {&Balance.NewToRTS, &Balance.Normal, &Balance.Hard, &Balance.Brutal})
	{
		Multiply(*Difficulty);
	}
	Balance.Spines = Spines;
	Balance.Cover = Cover;
	Balance.Swallow = Swallow;
	Balance.Swallow.HealShare = FMath::Clamp(Swallow.HealShare * HealingPerSwallowedVehicle, 0.f, 1.f);
	for (float* const Seconds : {&Balance.Swallow.LightSeconds, &Balance.Swallow.MediumSeconds, &Balance.Swallow.HeavySeconds})
	{
		*Seconds = FMath::Max(*Seconds * TimeUntilSwallowed, LeastSeconds);
	}
	return Balance;
}

FString UPurpleDeathTuning::Describe() const
{
	FString Values;
	for (TFieldIterator<FProperty> Property(StaticClass(), EFieldIteratorFlags::ExcludeSuper); Property; ++Property)
	{
		Property->ExportTextItem_InContainer(Values, this, nullptr, nullptr, PPF_None);
	}
	return FString::Printf(TEXT("nest=%.2f mother=%.2f heal=%.2f swallow_time=%.2f spine_damage=%.2f spines=%.2f stamp=%08x"), NestHealth,
	                       MotherNestHealth, HealingPerSwallowedVehicle, TimeUntilSwallowed, SpineDamage, NumberOfSpines,
	                       FCrc::StrCrc32(*Values));
}
