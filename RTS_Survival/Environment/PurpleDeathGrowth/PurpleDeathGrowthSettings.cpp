// Copyright (C) Bas Blokzijl - All rights reserved.

#include "PurpleDeathGrowthSettings.h"

#include "RTS_Survival/Game/Difficulty/GameDifficulty.h"

UPurpleDeathGrowthSettings::UPurpleDeathGrowthSettings()
{
	CategoryName = TEXT("Game");
	NewToRTS.NestHits = 7.f;
	NewToRTS.WeakSpotHits = 4.f;
	NewToRTS.HeartHits = 22.f;
	NewToRTS.BoilHits = 1.f;
	NewToRTS.HoleSeconds = 16.f;
	NewToRTS.UnitDamageMlt = 0.7f;
	Hard.NestHits = 12.f;
	Hard.WeakSpotHits = 6.f;
	Hard.HeartHits = 36.f;
	Hard.HoleSeconds = 10.f;
	Brutal.NestHits = 14.f;
	Brutal.WeakSpotHits = 7.f;
	Brutal.HeartHits = 42.f;
	Brutal.BoilHits = 3.f;
	Brutal.HoleSeconds = 8.f;
	Brutal.UnitDamageMlt = 1.15f;
}

const FPurpleDeathDifficulty& UPurpleDeathGrowthSettings::GetDifficulty(const ERTSGameDifficulty Difficulty) const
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

float UPurpleDeathGrowthSettings::HitsToHealth(const float Hits)
{
	constexpr float DamagePerHit = 221.f;
	constexpr float HalfHit = 0.5f;
	return FMath::Max(Hits - HalfHit, HalfHit) * DamagePerHit;
}
