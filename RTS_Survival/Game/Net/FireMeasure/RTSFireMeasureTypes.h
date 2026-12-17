// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

namespace RTSFireMeasure
{
	/**
	 * The groups of weapons the measurement reports on; every weapon belongs to exactly one. A kind never mixes
	 * weapons that trace their shot with weapons that launch a projectile actor, so each kind falls under one of the
	 * two designs (GetIsReplayedShotKind).
	 */
	enum class EWeaponKind : uint8
	{
		// Trace weapons under AutocannonMinCalibreMm with a magazine smaller than AutomaticMinMagazine: rifles,
		// pistols, anti-tank rifles, sniper rifles.
		SmallArms,
		// Trace weapons under AutocannonMinCalibreMm with a bigger magazine: machine guns, submachine guns,
		// assault rifles.
		MachineGun,
		// Trace weapons of AutocannonMinCalibreMm and up, aircraft strafe guns included.
		AutocannonTrace,
		// Direct-fire projectile weapons under ShellMinCalibreMm.
		AutocannonShell,
		// Direct-fire projectile weapons of ShellMinCalibreMm and up: tank guns, anti-tank guns, railguns.
		Shell,
		// Arched projectile weapons: artillery, mortars, splitter shells, the railway cannon.
		ArtilleryMortar,
		Rocket,
		// Bomb bays of aircraft.
		Bomb,
		// Thrown and rifle grenades.
		Grenade,
		// Flamethrowers, lasers and bullet streams.
		FlameBeam,
		// Direct-hit and shrapnel weapons, and shells no weapon of the list could be found for (barrage, attached
		// rockets).
		Other,
		Count
	};

	inline constexpr int32 NumWeaponKinds = static_cast<int32>(EWeaponKind::Count);

	inline constexpr float AutocannonMinCalibreMm = 19.5f;
	inline constexpr float ShellMinCalibreMm = 45.f;
	inline constexpr int32 AutomaticMinMagazine = 30;

	inline const TCHAR* GetWeaponKindName(const EWeaponKind Kind)
	{
		switch (Kind)
		{
		case EWeaponKind::SmallArms: return TEXT("small_arms_trace");
		case EWeaponKind::MachineGun: return TEXT("machine_gun_trace");
		case EWeaponKind::AutocannonTrace: return TEXT("autocannon_trace");
		case EWeaponKind::AutocannonShell: return TEXT("autocannon_shell");
		case EWeaponKind::Shell: return TEXT("tank_at_shell");
		case EWeaponKind::ArtilleryMortar: return TEXT("artillery_mortar");
		case EWeaponKind::Rocket: return TEXT("rocket");
		case EWeaponKind::Bomb: return TEXT("bomb");
		case EWeaponKind::Grenade: return TEXT("grenade");
		case EWeaponKind::FlameBeam: return TEXT("flame_beam");
		default: return TEXT("other");
		}
	}

	/**
	 * @return Whether the kind is a projectile whose flight the host would send shot by shot (decision D14); the
	 * other kinds would be sent as a firing state (decision D15).
	 */
	inline bool GetIsReplayedShotKind(const EWeaponKind Kind)
	{
		return Kind == EWeaponKind::AutocannonShell || Kind == EWeaponKind::Shell
			|| Kind == EWeaponKind::ArtilleryMortar || Kind == EWeaponKind::Rocket || Kind == EWeaponKind::Bomb
			|| Kind == EWeaponKind::Grenade;
	}

	// Sizes the byte estimates are made with; none of these messages exists yet. No packet or addressing overhead.
	// Naive design: one event per shot and one per impact.
	inline constexpr int32 NaiveShotBytes = 12;
	inline constexpr int32 NaiveImpactBytes = 10;
	// D14: launch event (start position, launch velocity, time) and impact event (target, relative point, result).
	inline constexpr int32 ReplayedLaunchBytes = 16;
	inline constexpr int32 ReplayedImpactBytes = 14;
	// D15: started firing at a target, stopped firing.
	inline constexpr int32 FiringStateStartBytes = 6;
	inline constexpr int32 FiringStateStopBytes = 3;
	// Sent in every design.
	inline constexpr int32 DamageEventBytes = 6;
	inline constexpr int32 DeathEventBytes = 4;
	// "Send the target id, the client turns the turret": one aim target change.
	inline constexpr int32 AimTargetBytes = 4;
	// Measured for one moving soldier with the keyframe send rule
	// (Docs/Multiplayer/PathAdherence_KeyframeReplay_Results_Multiplayer.md).
	inline constexpr int32 MovingEntityBytesPerSecond = 74;
	// One keyframe: time 32 bits, position 48 bits, yaw 16 bits.
	inline constexpr int32 SingleKeyframeBytes = 12;
	// One soldier gets a new formation offset.
	inline constexpr int32 OffsetReassignmentBytes = 4;

	// Two ways to end a firing state on a pause in the fire.
	inline constexpr int32 NumFiringStateRules = 2;
	// The state ends after this many fire intervals without a shot. Rule 0: the interval is the cooldown between
	// shots, so a magazine reload ends the state. Rule 1: the interval is the longer of the cooldown and the reload
	// time, so a state lasts through reloads.
	inline constexpr float FiringStateGapFactor = 1.5f;
	// Shots cannot be told apart closer together than a frame; no fire interval is taken shorter than this.
	inline constexpr float MinFireIntervalSeconds = 0.1f;
	// Shots of one weapon further apart than this belong to different bursts.
	inline constexpr float BurstGapSeconds = 0.3f;
	// A unit that fired or lost health within this time is in combat; the game's own combat flag lasts as long.
	inline constexpr double CombatHoldSeconds = 5.0;

	/** @brief Counts how often each whole number up to NumValues - 1 occurred; bigger numbers count as the last. */
	class FCountHistogram
	{
	public:
		void Add(const int32 Value)
		{
			const int32 Clamped = FMath::Clamp(Value, 0, NumValues - 1);
			++M_Counts[Clamped];
			++M_NumAdded;
			M_Sum += Value;
			M_Max = FMath::Max(M_Max, Value);
		}

		/** @return The smallest number that this fraction (0..1) of the added numbers does not exceed. */
		int32 GetPercentile(const float Fraction) const
		{
			if (M_NumAdded == 0)
			{
				return 0;
			}
			const int64 Wanted = FMath::CeilToInt64(static_cast<double>(M_NumAdded) * FMath::Clamp(Fraction, 0.f, 1.f));
			int64 Summed = 0;
			for (int32 Value = 0; Value < NumValues; ++Value)
			{
				Summed += M_Counts[Value];
				if (Summed >= Wanted)
				{
					return Value;
				}
			}
			return NumValues - 1;
		}

		int32 GetMax() const { return M_Max; }
		double GetMean() const { return M_NumAdded > 0 ? static_cast<double>(M_Sum) / M_NumAdded : 0.0; }
		int64 GetSum() const { return M_Sum; }

	private:
		static constexpr int32 NumValues = 1024;

		int64 M_Counts[NumValues] = {};
		int64 M_NumAdded = 0;
		int64 M_Sum = 0;
		int32 M_Max = 0;
	};
}

#endif // RTS_WITH_MAP_TESTS
