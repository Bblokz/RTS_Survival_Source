// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Every balance number of the four worms. All are first values, chosen beside existing units and not looked at by the
 * owner yet. PDWormData.cpp copies the compared unit's data and puts these numbers in it.
 */
namespace PDWormNumbers
{
	/** Beside a Panzer III M: 22 km/h, medium tank health. It gives health for the way under the ground. */
	namespace Burrower
	{
		constexpr float HealthMlt = 0.75f;
		constexpr float TurnRate = 55.f;
		constexpr float MaxSpeedKmh = 25.f;
		constexpr float ReverseSpeedKmh = 8.f;

		constexpr float ArmorFront = 35.f;
		constexpr float ArmorSide = 30.f;
		constexpr float ArmorRear = 25.f;

		constexpr float BiteDamage = 130.f;
		constexpr float BiteSecondsBetween = 2.4f;
		constexpr float BiteArmorPen = 85.f;
		// Gap between its hull and the surface of the target; its neck reaches this far.
		constexpr float BiteReachCm = 260.f;
		// The whole strike; the mouth arrives at UPDWormAnimInstance::GetStrikeHitFraction of it.
		constexpr float StrikeSeconds = 1.3f;
		constexpr float HuntRangeCm = 2500.f;

		// It has to stand this long before it starts to come up.
		constexpr float StandSeconds = 0.3f;
		// It can be shot from the start of the rise, and bite at the end of it.
		constexpr float RiseSeconds = 1.3f;
		// It can still be shot this long after it turned back into the ground.
		constexpr float DiveSeconds = 1.6f;
		// It stays up this long after its last prey.
		constexpr float WaitUpSeconds = 2.5f;
	}

	/** Beside a Panzer I harvester: the worker. */
	namespace Reclaimer
	{
		constexpr float TurnRate = 40.f;
		constexpr float MaxSpeedKmh = 20.f;
		constexpr float ReverseSpeedKmh = 8.f;
		// While it drags a wreck.
		constexpr float DragSpeedMlt = 0.55f;

		constexpr float ArmorFront = 40.f;
		constexpr float ArmorSide = 30.f;
		constexpr float ArmorRear = 20.f;

		constexpr float BiteDamage = 30.f;
		constexpr float BiteSecondsBetween = 1.6f;
		constexpr float BiteArmorPen = 25.f;
		constexpr float BiteReachCm = 260.f;
		constexpr float StrikeSeconds = 1.1f;
		// It defends itself and does not go hunting.
		constexpr float HuntRangeCm = 800.f;

		// A nest or drop-off takes a wreck apart in this time; the resources are those of the wreck.
		constexpr float FeedSeconds = 4.f;
		constexpr float HealAtSeconds = 3.f;
		// Of the nest's own health, for one wreck.
		constexpr float NestHealShare = 0.15f;
	}

	/** Beside a Panzer III M. Its strength is that the vehicle it holds does nothing. */
	namespace Lasher
	{
		constexpr float HealthMlt = 0.85f;
		constexpr float TurnRate = 50.f;
		constexpr float MaxSpeedKmh = 25.f;
		constexpr float ReverseSpeedKmh = 8.f;

		constexpr float ArmorFront = 25.f;
		constexpr float ArmorSide = 25.f;
		constexpr float ArmorRear = 20.f;

		constexpr float StabDamage = 70.f;
		// The rhythm of the stylet in the body code, UPDWormAnimInstance::StartCoil.
		constexpr float StabSecondsBetween = 2.6f;
		constexpr float StabArmorPen = 60.f;
		// A stab in the roof asks no armour.
		constexpr float RoofStabDamage = 70.f;
		constexpr float CoilReachCm = 300.f;
		// After letting go, and after a vehicle that gave no hold.
		constexpr float SecondsBetweenCoils = 4.f;
		// A strike from the ground, for soldiers, buildings and a vehicle that already carries a creature.
		constexpr float StrikeSeconds = 1.2f;
		constexpr float HuntRangeCm = 2500.f;
	}

	/** Beside a Panzer II Luchs: 22 km/h, light tank health. */
	namespace RootRunner
	{
		constexpr float HealthMlt = 1.f;
		constexpr float TurnRate = 70.f;
		constexpr float MaxSpeedKmh = 36.f;
		constexpr float ReverseSpeedKmh = 12.f;

		constexpr float ArmorFront = 25.f;
		constexpr float ArmorSide = 15.f;
		constexpr float ArmorRear = 12.f;

		// Head on it still loses to a Luchs, which shoots at it all the way there.
		constexpr float DrillDamage = 32.f;
		constexpr float DrillSecondsBetween = 0.5f;
		// That of the Luchs' 20 mm gun: weak against the front of a medium tank.
		constexpr float DrillArmorPen = 45.f;
		constexpr float DrillReachCm = 260.f;
		constexpr float DrillYawDegrees = 40.f;
		// From the start of a round until it lands. It lands only when the mouth has bored its way to the target by then.
		constexpr float DrillStartsSeconds = 0.45f;
		constexpr float HuntRangeCm = 2500.f;
	}
}
