// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/**
 * Every balance number of the Purple Death's units. All are first values, chosen beside existing units and not looked at
 * by the owner yet. PDUnitData.cpp copies the compared unit's data and puts these numbers in it.
 */
namespace PDUnitNumbers
{
	/** Width of the mark of one claw in the ground; the ruts of the tanks are 30 to 90 cm wide. */
	namespace FootMarks
	{
		// Quill Walker and Mortar Bloom.
		constexpr float WalkerCm = 55.f;
		// Latcher. The Burster crawls on soft hairs and leaves none.
		constexpr float SmallCm = 40.f;
	}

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
		// To each side of the bow; further round it turns on the spot first.
		constexpr float DrillYawDegrees = 40.f;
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

	/** Beside a Pz.Kpfw. II F: light tank health, 20 km/h, turn rate 40, a 2 cm gun. */
	namespace Latcher
	{
		// Soft: it has to live through the way to the vehicle and is then shot off the roof by others.
		constexpr float HealthMlt = 0.8f;
		constexpr float TurnRate = 60.f;
		constexpr float MaxSpeedKmh = 30.f;
		constexpr float ReverseSpeedKmh = 12.f;

		constexpr float ArmorFront = 14.f;
		constexpr float ArmorSide = 10.f;
		constexpr float ArmorRear = 8.f;

		// Gap between the two hulls from which it leaps. Vehicle steering keeps hulls about two metres apart.
		constexpr float LeapGapCm = 400.f;
		// After letting go, and after a leap that found no hold.
		constexpr float SecondsBetweenLeaps = 4.f;
		// While the sting is fully in the roof; it pumps, so about half of the time.
		constexpr float RoofDamagePerSecond = 30.f;
		// What the vehicle under it has left of its speed and of its turning.
		constexpr float PreyTravelMlt = 0.55f;
		constexpr float PreyTurnMlt = 0.7f;

		// The stab from the ground, for soldiers, buildings and a vehicle that already carries one.
		constexpr float StabDamage = 28.f;
		constexpr float StabSecondsBetween = 1.2f;
		constexpr float StabArmorPen = 15.f;
		constexpr float StabReachCm = 260.f;
		constexpr float StabYawDegrees = 45.f;
		constexpr float HuntRangeCm = 2500.f;
	}

	/** Its burst beside the Soviet heavy tank mine: 400 on what it touches, 250 around it within 5.5 m. */
	namespace Burster
	{
		// Of the health of a Pz.Kpfw. II F.
		constexpr float HealthMlt = 0.4f;
		constexpr float TurnRate = 80.f;
		constexpr float MaxSpeedKmh = 34.f;
		constexpr float ReverseSpeedKmh = 14.f;
		constexpr float Armor = 6.f;

		// The warning before it bursts; it stands still for it.
		constexpr float SwellSeconds = 1.f;
		// Gap between the two hulls at which it starts to swell.
		constexpr float BurstReachCm = 260.f;
		constexpr float HuntRangeCm = 2500.f;

		constexpr float DirectDamage = 400.f;
		constexpr float AreaDamage = 250.f;
		constexpr float AreaRadiusCm = 550.f;
		constexpr float AreaFalloffExponent = 1.33f;
		// Rear armour that still takes everything, and that takes nothing.
		constexpr float AreaFullArmorPen = 50.f;
		constexpr float AreaArmorPenFalloff = 3.f;
		constexpr float AreaMaxArmorPen = 225.f;
		// Shot on the way it is half as strong.
		constexpr float KilledDamageMlt = 0.5f;
	}

	/** Its body beside a Wespe (light tank health, 20 km/h, turn rate 40), its pod beside the Soviet 120 mm mortar. */
	namespace MortarBloom
	{
		constexpr float HealthMlt = 1.1f;
		constexpr float TurnRate = 40.f;
		constexpr float TubeTurnRate = 20.f;
		constexpr float MaxSpeedKmh = 16.f;
		constexpr float ReverseSpeedKmh = 10.f;

		constexpr float ArmorFront = 20.f;
		constexpr float ArmorSide = 14.f;
		constexpr float ArmorRear = 8.f;

		// It has to stand this long before it may throw.
		constexpr float BraceSeconds = 2.f;
		// The whole movement of a throw; the pod leaves at 0.62 of it.
		constexpr float ThrowSeconds = 2.4f;

		// Bigger and slower than the shell of the mortar.
		constexpr float PodDamageMlt = 1.1f;
		constexpr float PodAreaDamageMlt = 1.1f;
		constexpr float PodAreaRangeMlt = 1.f;
		constexpr float PodReloadSeconds = 14.f;
		constexpr float PodMinimumRangeCm = 3500.f;
	}

	/** Beside a Pz.Kpfw. II F for its health; its work is that of a half-track: it brings a pack of Crawlers and has no gun. */
	namespace Carrier
	{
		// Every gun sees it, and it has no armour to speak of.
		constexpr float HealthMlt = 1.6f;
		constexpr float Armor = 5.f;
		constexpr float TurnRate = 45.f;
		constexpr float MaxSpeedKmh = 24.f;
		constexpr float AccelerationCms = 250.f;
		constexpr float RiseCms = 220.f;

		// The feet of its lowest Crawler above what is under it, while it is on its way. Standing it comes down to the
		// ground, so that a pack can climb on and drop off.
		constexpr float HoverCm = 250.f;
		// It floats over anything lower than this and round what is higher.
		constexpr float ClearanceCm = 450.f;

		// The pack drops off alive when it is shot down, each with this share of the health it had.
		constexpr float DropHealthShare = 0.6f;
	}

	/** Beside a Pz.Kpfw. II F for its health. Bullets go through it, so what it feels of a hit counts more. */
	namespace PurpleSwarm
	{
		constexpr float HealthMlt = 1.2f;
		// Weapons have to get through something; everything does.
		constexpr float Armor = 1.f;
		// Shares of the damage that it feels.
		constexpr float FireFelt = 2.f;
		constexpr float BlastFelt = 1.f;
		constexpr float DirectFelt = 0.15f;

		constexpr float TurnRate = 90.f;
		constexpr float MaxSpeedKmh = 26.f;
		constexpr float AccelerationCms = 500.f;
		constexpr float RiseCms = 500.f;
		constexpr float ClearanceCm = 450.f;

		constexpr float HuntRangeCm = 2000.f;
		constexpr float EatRadiusCm = 380.f;
		constexpr float SecondsBetweenBites = 0.5f;
		// A Jäger has 160 health: gone after seven seconds under it.
		constexpr float SoldierDamagePerSecond = 22.f;
		constexpr float VehicleDamagePerSecond = 4.f;
		constexpr float BuildingDamagePerSecond = 5.f;
	}

	/** Beside a Pz.Kpfw. II F for its health; the sting of a Latcher in a roof does 30 a second for half of the time. */
	namespace RustSwarm
	{
		constexpr float HealthMlt = 1.3f;
		constexpr float Armor = 1.f;
		constexpr float FireFelt = 1.75f;
		constexpr float BlastFelt = 1.f;
		constexpr float DirectFelt = 0.2f;

		constexpr float TurnRate = 90.f;
		constexpr float MaxSpeedKmh = 22.f;
		constexpr float AccelerationCms = 450.f;
		constexpr float RiseCms = 450.f;
		constexpr float ClearanceCm = 450.f;

		constexpr float HuntRangeCm = 2200.f;
		constexpr float EatRadiusCm = 420.f;
		constexpr float SecondsBetweenBites = 0.5f;
		constexpr float SoldierDamagePerSecond = 4.f;
		constexpr float VehicleDamagePerSecond = 16.f;
		constexpr float BuildingDamagePerSecond = 8.f;

		// What a vehicle under it has left of its armour and of the speed of its turrets, and how long that lasts after.
		constexpr float ArmorShare = 0.65f;
		constexpr float TurretTurnShare = 0.35f;
		constexpr float RustSeconds = 5.f;
	}

	/** Beside a Pz.Kpfw. II F for its health. It has no weapon and is as slow as a man who walks. */
	namespace SporeFog
	{
		constexpr float HealthMlt = 1.6f;
		constexpr float Armor = 1.f;
		constexpr float FireFelt = 2.5f;
		constexpr float BlastFelt = 0.6f;
		constexpr float DirectFelt = 0.1f;

		constexpr float TurnRate = 60.f;
		// The look allows no more than 150 cm/s.
		constexpr float MaxSpeedKmh = 5.f;
		constexpr float AccelerationCms = 60.f;
		constexpr float RiseCms = 120.f;
		constexpr float ClearanceCm = 450.f;

		// It is drawn 1320 cm wide to each side, thin at the edge.
		constexpr float EffectRadiusCm = 1200.f;
		// What hostile units in it have left of their sight, and how long that lasts after.
		constexpr float VisionShare = 0.35f;
		constexpr float BlindSeconds = 2.5f;
		// How long it hides a unit of its own side; the fog renews it every second. Whoever fires is seen this long.
		constexpr float HideSeconds = 1.5f;
		constexpr float SeenAfterShotSeconds = 4.f;
	}

	/** Beside the Soviet Mosin squad: six men of 160 health at 500 cm/s, with the same rifles. */
	namespace HuskSquad
	{
		// A shot that would drop a man only knocks it about, and it is in no hurry.
		constexpr float HealthMlt = 1.4f;
		constexpr float WalkSpeedMlt = 0.75f;
	}
}
