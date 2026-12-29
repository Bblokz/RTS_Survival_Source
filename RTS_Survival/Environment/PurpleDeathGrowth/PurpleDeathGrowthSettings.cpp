// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathGrowthSettings.h"

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

namespace PurpleDeathGrowthSettings
{
	FPurpleDeathDifficulty MakeNewToRTS()
	{
		FPurpleDeathDifficulty Level;
		Level.NestHits = 7.f;
		Level.WeakSpotHits = 4.f;
		Level.HeartHits = 22.f;
		Level.BoilHits = 1.f;
		Level.HoleSeconds = 16.f;
		Level.UnitDamageMlt = 0.7f;
		Level.SpineHits = 1.f;
		Level.DangerousNestMlt = 2.f;
		Level.RootSpines = 3;
		Level.RootReturns = 2;
		// One at a time for any group.
		Level.AmbushFromUnits = 1;
		Level.MostAmbushers = 1;
		Level.MostAmbushersOfAll = 1;
		Level.AmbushSeconds = 15.f;
		Level.LeastAmbushSeconds = 15.f;
		Level.MostEmergencyRoots = 0;
		Level.RootHealth = 300.f;
		Level.SpineNumberMlt = 0.6f;
		Level.SpineDamageMlt = 0.6f;
		return Level;
	}

	FPurpleDeathDifficulty MakeHard()
	{
		FPurpleDeathDifficulty Level;
		Level.NestHits = 12.f;
		Level.WeakSpotHits = 6.f;
		Level.HeartHits = 36.f;
		Level.HoleSeconds = 10.f;
		Level.DangerousNestMlt = 4.f;
		Level.RootSpines = 5;
		Level.RootReturns = 5;
		Level.AmbushSeconds = 5.f;
		Level.SpineNumberMlt = 1.15f;
		return Level;
	}

	FPurpleDeathDifficulty MakeBrutal()
	{
		FPurpleDeathDifficulty Level;
		Level.NestHits = 14.f;
		Level.WeakSpotHits = 7.f;
		Level.HeartHits = 42.f;
		Level.BoilHits = 3.f;
		Level.HoleSeconds = 8.f;
		Level.UnitDamageMlt = 1.15f;
		Level.SpineHits = 3.f;
		Level.DangerousNestMlt = 4.f;
		Level.RootSpines = 5;
		Level.RootReturns = 6;
		Level.AmbushSeconds = 4.5f;
		Level.SpineNumberMlt = 1.3f;
		Level.SpineDamageMlt = 1.15f;
		return Level;
	}
}

FPurpleDeathDifficulty FPurpleDeathDifficulty::GetBuiltIn(const ERTSGameDifficulty Level)
{
	switch (Level)
	{
	case ERTSGameDifficulty::NewToRTS: return PurpleDeathGrowthSettings::MakeNewToRTS();
	case ERTSGameDifficulty::Hard: return PurpleDeathGrowthSettings::MakeHard();
	case ERTSGameDifficulty::Brutal:
	case ERTSGameDifficulty::Ironman: return PurpleDeathGrowthSettings::MakeBrutal();
	default: return FPurpleDeathDifficulty();
	}
}

UPurpleDeathGrowthSettings::UPurpleDeathGrowthSettings()
{
	CategoryName = TEXT("Game");
	NewToRTS = FPurpleDeathDifficulty::GetBuiltIn(ERTSGameDifficulty::NewToRTS);
	Hard = FPurpleDeathDifficulty::GetBuiltIn(ERTSGameDifficulty::Hard);
	Brutal = FPurpleDeathDifficulty::GetBuiltIn(ERTSGameDifficulty::Brutal);
}

float UPurpleDeathGrowthSettings::HitsToHealth(const float Hits)
{
	constexpr float DamagePerHit = 221.f;
	constexpr float HalfHit = 0.5f;
	return FMath::Max(Hits - HalfHit, HalfHit) * DamagePerHit;
}
