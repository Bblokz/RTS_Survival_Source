// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/DeveloperSettings.h"

/**
 * Every balance number of the Ram's Charge. First values, not looked at by the owner yet.
 * Beside the Ram: 28 km/h (780 cm/s), drill 40 damage every 0.6 s. An Infantry man has 160 health.
 */
namespace PDAbilityChargeNumbers
{
	constexpr int32 CooldownSeconds = 45;

	// ---- The rush

	// Also the range of the ability: further clicks are walked towards first.
	constexpr float LongestRushCm = 1400.f;
	constexpr float ShortestRushCm = 500.f;
	// It runs this far past the clicked place, so that a click on a vehicle goes through it.
	constexpr float OvershootCm = 300.f;
	// A way shorter than this is not worth a cooldown.
	constexpr float LeastUsefulRushCm = 150.f;
	constexpr float RushSpeedCms = 1600.f;
	constexpr float RushAccelerationCms = 5000.f;
	// It stands this long after it has thrown a vehicle, then goes on.
	constexpr float ImpactPauseSeconds = 0.25f;
	// Before the rush it turns its bow and crouches; this long at least.
	constexpr float ShortestWindupSeconds = 0.5f;
	constexpr float WindupTurnDegreesPerSecond = 150.f;
	// How far before its bow something counts as struck.
	constexpr float BowReachCm = 80.f;

	// ---- What it does to what it strikes

	// Through the armour. A medium tank has four of these shots, a light one two.
	constexpr float VehicleDamage = 1.25f * DeveloperSettings::GameBalance::UnitHealth::OneMediumTankShotHp;
	constexpr float InfantryDamage = 45.f;
	// Speed with which a soldier is thrown out of the way.
	constexpr float InfantrySideCms = 500.f;
	constexpr float InfantryUpCms = 220.f;

	// ---- Where a struck vehicle lands; the lighter it is the further it goes

	constexpr float PushCarCm = 1100.f;
	constexpr float PushLightCm = 850.f;
	constexpr float PushMediumCm = 600.f;
	constexpr float PushHeavyCm = 400.f;
	// Shorter than this is no push: it is only damaged.
	constexpr float ShortestPushCm = 250.f;
	// Free room kept between the landed hull and every other one.
	constexpr float LandingMarginCm = 40.f;
	// A landing higher or lower than the start by more than this is on another level.
	constexpr float LargestHeightDifferenceCm = 250.f;
	// Cosine of the steepest ground it may land on (25 degrees).
	constexpr float SteepestLandingNormalZ = 0.906f;

	// ---- The roll

	constexpr float RollBaseSeconds = 0.8f;
	constexpr float RollCmPerExtraSecond = 2200.f;
	constexpr float RollHopCm = 90.f;
}
