// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/CoopParisTypes.h"
#include "RTS_Survival/Game/Coop/Paris/Data/CoopParisData.h"

struct FCoopParisEnemyView;
struct FTrainingOption;

/** How hard the Soviets press right now. */
struct FCoopParisEnemyPace
{
	// Units that go to a crown together.
	int32 GroupSize = 1;
	// Units that stay at a crown the Soviets hold.
	int32 HomeGarrison = 0;
	int32 TowerGarrison = 0;
	int32 MetroGuards = 0;
	float CounterattackSeconds = 0.f;
	// Units that leave for each player base together.
	int32 RaidSize = 0;
	float RaidSeconds = 0.f;
	// Trained units alive at once.
	int32 ArmyLimit = 1;

	int32 GetGarrisonSize(const ECoopParisCrown Crown) const
	{
		return Crown == ECoopParisCrown::Tower ? TowerGarrison : HomeGarrison;
	}
};

/** The places the Soviets plan with, copied from the map. */
struct FCoopParisEnemyPlaces
{
	FVector Crowns[CoopParis::CrownCount];
	FVector Nests[CoopParis::CrownCount];
	FVector Base = FVector::ZeroVector;
	FVector Retreat = FVector::ZeroVector;
	float NestReachCm = 0.f;
};

/** @brief The decisions of the Soviets as plain functions of what they know. Nothing in here touches the world. */
struct FCoopParisEnemyPlan
{
	/**
	 * @brief Gentler while the players hold fewer than two crowns. Counterattacks grow with each open nest until the last
	 * one, after which the Soviets run short of men.
	 */
	static FCoopParisEnemyPace MakePace(const FCoopParisSovietNumbers& Numbers, const FCoopParisLevel& Level,
	                                    const FCoopParisEnemyView& View);

	/** @return What walks or drives in an attack: a tank first, then infantry and lighter vehicles in turn. */
	static FTrainingOption GetAttackOption(int32 Index);
	/** @return What stands at a crown at the start: infantry, field guns and tanks, in the court of the Invalides no tanks. */
	static FTrainingOption GetGarrisonOption(ECoopParisCrown Crown, int32 Index);

	/** @return The smallest group that may leave: a full one at first, half of one when the pool stays short of units. */
	static int32 GetSmallestGroup(int32 GroupSize, double SecondsOverdue);

	static bool GetIsNearNest(const FVector& Location, uint8 Nests, const FCoopParisEnemyPlaces& Places);

	/**
	 * @return The only crown of the players that counts, once the hold has begun to fall. It is not attacked: a pair that lost
	 * it as well would fight for its first crown again, and the hold would stand still for many minutes.
	 */
	static TOptional<ECoopParisCrown> GetSparedCrown(const FCoopParisEnemyView& View);

	/**
	 * @brief Picks the crown to take back: one away from living nests first, then the one with the fewest attacks so far, so
	 * that both players get their share, then the one nearest to the base.
	 * @param View What the Soviets know.
	 * @param Busy Crowns a group is already on its way to.
	 * @param Attacks Counterattacks so far, by crown.
	 * @param Places Places of the map.
	 * @return Unset when no crown can be taken. A swallowed or a spared crown is never picked.
	 */
	static TOptional<ECoopParisCrown> PickTarget(const FCoopParisEnemyView& View, uint8 Busy,
	                                             TConstArrayView<int32> Attacks,
	                                             const FCoopParisEnemyPlaces& Places);

	/** @return Places around a crown to gather at, the side of the base first; all out of reach of the living nests. */
	static TArray<FVector> ListAssemblies(ECoopParisCrown Crown, uint8 Nests, const FCoopParisEnemyPlaces& Places);

	/** @return Places to walk to from growth, nearest first and the side of the base first; the base itself is last. */
	static TArray<FVector> ListWaysOut(const FVector& From, uint8 Nests, const FCoopParisEnemyPlaces& Places);
};
