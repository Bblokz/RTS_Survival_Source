// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Every balance number of the Purple Death's units. All are first values, chosen beside existing units and not looked at
 * by the owner yet. PDUnitData.cpp copies the compared unit's data and puts these numbers in it.
 */
namespace PDUnitNumbers
{
	/** One of a pack of six. Beside a Jäger with a Kar 98k: 160 health, 500 cm/s. */
	namespace Crawler
	{
		constexpr float MaxHealth = 70.f;
		constexpr float WalkSpeedCms = 700.f;
		constexpr float Acceleration = 2200.f;
		constexpr float ExperienceWorthMlt = 0.6f;
		// Walk speed on the growth's cover.
		constexpr float SpeedOnGrowthMlt = 1.25f;
		// Between the middles of two of a pack, moving and standing. One is 2.1 x 2.5 m and reaches further as it runs.
		constexpr float SpacingCm = 300.f;
		// How far the pack looks for prey during an attack move; its sting alone would only see what it touches.
		constexpr float HuntRangeCm = 1500.f;

		constexpr float StingDamage = 26.f;
		constexpr float StingSecondsBetween = 1.f;
		// Under the rear armour of every tank, so only soft vehicles feel it.
		constexpr float StingArmorPen = 5.f;
		// From the middle of the Crawler to the surface of its target.
		constexpr float StingReachCm = 170.f;

		// Infantry only. A new sting starts the time again; poison of several stings does not add up.
		constexpr float PoisonDamagePerSecond = 6.f;
		constexpr float PoisonSeconds = 4.f;
	}

	/** Beside a Jagdpanzer IV/70: medium tank health, 24 km/h, 12 km/h in reverse, turn rate 40. */
	namespace Ram
	{
		constexpr float HealthMlt = 1.1f;
		constexpr float TurnRate = 42.f;
		constexpr float MaxSpeedKmh = 28.f;
		constexpr float ReverseSpeedKmh = 10.f;

		constexpr float ArmorFront = 110.f;
		constexpr float ArmorSide = 45.f;
		constexpr float ArmorRear = 18.f;

		constexpr float DrillDamage = 40.f;
		constexpr float DrillSecondsBetween = 0.6f;
		constexpr float DrillArmorPen = 120.f;
		// Gap between the two hulls. Vehicle steering keeps hulls about two metres apart.
		constexpr float DrillReachCm = 260.f;
		// How far it looks for prey during an attack move; no turret tells it.
		constexpr float HuntRangeCm = 2500.f;
	}

	/** Beside a Marder: light tank destroyer with a Pak 40 (148 mm penetration, one round per 5.9 s). */
	namespace QuillWalker
	{
		constexpr float TurnRate = 45.f;
		constexpr float TurretTurnRate = 22.f;
		constexpr float MaxSpeedKmh = 18.f;
		constexpr float ReverseSpeedKmh = 12.f;

		constexpr float ArmorFront = 35.f;
		constexpr float ArmorSide = 20.f;
		constexpr float ArmorRear = 12.f;

		// It has to stand this long before it may fire.
		constexpr float BraceSeconds = 1.5f;

		constexpr float QuillDamageMlt = 1.25f;
		constexpr float QuillArmorPen = 165.f;
		constexpr float QuillArmorPenMaxRange = 150.f;
		constexpr float QuillRangeMlt = 1.1f;
		constexpr float QuillReloadSeconds = 9.5f;
		// Nothing nearer than this can be hit: weak close by.
		constexpr float QuillMinimumRangeCm = 900.f;
	}
}
