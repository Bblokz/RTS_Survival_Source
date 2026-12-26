// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class AActor;
class ACoopParisEnemyController;
class ANomadicVehicle;
struct FTrainingOption;

/** Questions about the units of the Soviet player that the helpers of its controller share. */
namespace CoopParisSovietUnits
{
	// Ground that the growth reaches within this time is no place to go to: the walk there takes about as long.
	inline constexpr float SafeGroundSeconds = 60.f;

	/** @return Every living squad and vehicle of the player that can drive: harvesters and packed trucks too, bases not. */
	TArray<AActor*> ListMobile(const UObject& Context, int32 Player);

	/** @return A living Soviet headquarters, deployed or on its wheels; null when none stands. */
	ANomadicVehicle* FindHeadquarters(const UObject& Context, int32 Player);

	/** The unit and its soldiers join the fog now, hidden until a player can see them. */
	void HideUntilSeen(AActor& Unit);

	/** @return Whether the unit has no order left. */
	bool GetIsIdle(AActor& Unit);

	bool GetIsEngineers(const AActor& Unit);

	/** @return Ground just outside the base on the side of the target, where units that were called in appear. */
	FVector GetGate(const FVector& Base, const FVector& Target);

	/** @return A place for one unit of a group around the given one. */
	FVector Spread(const FVector& Centre, int32 Index);

	/**
	 * @brief Brings one Soviet unit into the match, hidden until a player sees it. It belongs to no pool yet.
	 * @param Controller The Soviets.
	 * @param Option What comes.
	 * @param Place Wanted ground; the nearest place with room for the unit and a way to the goal is taken.
	 * @param Facing Direction in which it looks.
	 * @param Goal Where it goes next, or open ground that it must be able to reach.
	 * @param OnReady Called with the unit; a squad may still load its soldiers. Not called when the unit fails to appear.
	 * @return False when nothing will come.
	 */
	bool CallIn(ACoopParisEnemyController& Controller, const FTrainingOption& Option, const FVector& Place,
	            const FVector& Facing, const FVector& Goal, TFunction<void(AActor&)> OnReady);

	/**
	 * @brief Takes free fighting units of the base, never its engineers.
	 * @param Fewest Fewer free units than this takes nothing.
	 * @return False when nothing was taken for that reason. Each unit must go back with GiveToPool.
	 */
	bool TryTakeFromPool(const ACoopParisEnemyController& Controller, int32 Fewest, int32 Most, TArray<AActor*>& OutUnits);

	/** @return Living squads and vehicles that fight, also those of garrisons. */
	int32 CountFighters(const ACoopParisEnemyController& Controller);

	/** Lets the army of the base use the unit again. */
	void GiveToPool(const ACoopParisEnemyController& Controller, AActor& Unit);
}
