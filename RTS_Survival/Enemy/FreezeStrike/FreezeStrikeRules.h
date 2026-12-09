// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** The numbers that space the freeze strikes of one mission; copied from UFreezeStrikeSettings. */
struct RTS_SURVIVAL_API FFreezeStrikeScheduleTuning
{
	float FirstStrikeDelaySeconds = 0.f;
	float MinSecondsBetweenStrikes = 0.f;
	// Each strike waits a seeded random extra of 0..this, so the strikes do not land on a fixed beat.
	float StrikeTimeJitterSeconds = 0.f;
};

/** Where the strike schedule of the running mission stands. */
struct RTS_SURVIVAL_API FFreezeStrikeScheduleState
{
	int32 StrikesAllowed = 0;
	int32 StrikesFired = 0;
	// Seed of the operation: the same campaign turn replays with the same strike times.
	int32 Seed = 0;
	// Seconds the mission has been played; the pre-game hangar does not count.
	float MissionSeconds = 0.f;
	// Mission seconds at which the last strike's warning started; negative while none was fired.
	float LastStrikeMissionSeconds = -1.f;
	// Set after an attempt that found no target, so the next attempt waits instead of searching every poll.
	float RetryNotBeforeMissionSeconds = 0.f;
};

/** One player unit the strike could be aimed at. */
struct RTS_SURVIVAL_API FFreezeStrikeTargetCandidate
{
	FVector Location = FVector::ZeroVector;
	// How much this unit counts toward a cluster; vehicles weigh more than single soldiers.
	float Weight = 1.f;
};

/** How a target cluster is picked; copied from UFreezeStrikeSettings plus the HQ of the running mission. */
struct RTS_SURVIVAL_API FFreezeStrikeTargetTuning
{
	float StrikeRadius = 0.f;
	// Summed weight a cluster needs before it is worth a strike.
	float MinClusterWeight = 0.f;
	bool bHasHq = false;
	FVector HqLocation = FVector::ZeroVector;
	// Units this close to the HQ are never aimed at; 0 switches the safe zone off.
	float HqSafeRadius = 0.f;
};

/** How the Cold Mortar of a skirmish base picks between the player's structures; copied from UFreezeStrikeSettings. */
struct RTS_SURVIVAL_API FFreezeStrikeStructureTuning
{
	float StrikeRadius = 0.f;
	// Share of its weight a group of structures keeps when one of the last strikes already landed on it, 0 to 1.
	float RecentTargetWeightFactor = 1.f;
};

/** What a unit is to the strike. */
enum class EFreezeStrikeUnitKind : uint8
{
	// A vehicle that can drive: tanks, armoured cars, nomadic trucks that are packed up.
	Vehicle,
	// A nomadic vehicle that stands as a building (or is converting): idling it would cancel its work.
	DeployedBuilding,
	Soldier,
	Other
};

/** What the strike does to a unit. */
enum class EFreezeStrikeUnitEffect : uint8
{
	None,
	FreezeInPlace,
	Damage
};

/**
 * @brief Pure rules of the Soviet freeze strike ("Cold Mortar"), kept apart from the subsystem so they can be tested
 * without a level: how many strikes a mission gets, when one may fire, where it is aimed and what it does to a unit.
 */
namespace FreezeStrikeRules
{
	/**
	 * @brief Strikes the running level may fire. Only an operation the world map launched, on its own level, gets any.
	 * @param MissionStrikeCount FreezeStrikeCount of the mission context.
	 * @param bIsCampaignOperation The context was launched from the world map.
	 * @param bIsOperationLevel The running level is the level the operation is fought on.
	 * @param MaxStrikesPerMission Upper limit from the settings.
	 * @return 0 when the strike has to stay off.
	 */
	RTS_SURVIVAL_API int32 GetStrikesAllowed(int32 MissionStrikeCount, bool bIsCampaignOperation,
	                                         bool bIsOperationLevel, int32 MaxStrikesPerMission);

	/**
	 * @brief Earliest mission time of a strike: the first-strike delay, the spacing of the strikes before it and its
	 * own seeded jitter.
	 * @param StrikeIndex 0 for the first strike of the mission.
	 * @param Seed Seed of the operation.
	 * @param Tuning Spacing numbers.
	 * @return Mission seconds.
	 */
	RTS_SURVIVAL_API float GetEarliestStrikeMissionSeconds(int32 StrikeIndex, int32 Seed,
	                                                       const FFreezeStrikeScheduleTuning& Tuning);

	/** @return Whether the next strike may fire now: one is left, its time has come and the last one is long enough ago. */
	RTS_SURVIVAL_API bool GetShouldFireStrike(const FFreezeStrikeScheduleState& State,
	                                          const FFreezeStrikeScheduleTuning& Tuning);

	/** @return Whether every strike of the mission was fired, so the schedule can stop. */
	RTS_SURVIVAL_API bool GetIsScheduleSpent(const FFreezeStrikeScheduleState& State);

	/**
	 * @brief Picks the heaviest group of player units one strike can cover and aims at its weighted centre.
	 * @param Candidates Player units with their weights.
	 * @param Tuning Strike radius, minimum cluster weight and the HQ safe zone.
	 * @param OutTargetLocation Centre of the picked cluster.
	 * @return false when no cluster outside the HQ safe zone reaches the minimum weight.
	 */
	RTS_SURVIVAL_API bool TryPickTargetCluster(const TArray<FFreezeStrikeTargetCandidate>& Candidates,
	                                           const FFreezeStrikeTargetTuning& Tuning, FVector& OutTargetLocation);

	/**
	 * @brief Picks the group of player structures one strike covers best and aims at its weighted centre. A group one
	 * of the last strikes already landed on counts for less, so the mortar works through a base instead of hammering
	 * one corner.
	 * @param Structures Player structures with their weights; defenses weigh more than other buildings.
	 * @param RecentTargets Where the last strikes of this mortar landed.
	 * @param Tuning Strike radius and the share a recently hit group keeps.
	 * @param OutTargetLocation Centre of the picked group.
	 * @return false when no structure stands.
	 */
	RTS_SURVIVAL_API bool TryPickStructureTarget(const TArray<FFreezeStrikeTargetCandidate>& Structures,
	                                             const TArray<FVector>& RecentTargets,
	                                             const FFreezeStrikeStructureTuning& Tuning,
	                                             FVector& OutTargetLocation);

	/** @return Whether a unit stands in the strike area; measured on the ground, height is ignored. */
	RTS_SURVIVAL_API bool GetIsInsideStrike(const FVector& UnitLocation, const FVector& GroundZero,
	                                        float StrikeRadius);

	/** @return What the strike does to a unit of this kind: vehicles freeze, soldiers are hurt, the rest is spared. */
	RTS_SURVIVAL_API EFreezeStrikeUnitEffect GetUnitEffect(EFreezeStrikeUnitKind UnitKind, bool bIsInsideStrike);

	/**
	 * @brief Seconds a vehicle stays frozen: the full time at ground zero, falling to the edge share at the rim, so a
	 * vehicle that almost drove out is rewarded.
	 * @param UnitLocation Location of the vehicle.
	 * @param GroundZero Centre of the strike.
	 * @param StrikeRadius Radius of the strike in cm.
	 * @param FullFreezeSeconds Freeze at ground zero.
	 * @param EdgeFreezeFraction Share of the full freeze left at the rim, 0 to 1.
	 * @return Freeze seconds, 0 outside the strike.
	 */
	RTS_SURVIVAL_API float GetVehicleFreezeSeconds(const FVector& UnitLocation, const FVector& GroundZero,
	                                               float StrikeRadius, float FullFreezeSeconds,
	                                               float EdgeFreezeFraction);
}
