// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/WeakObjectPtr.h"

class AActor;
class APurpleDeathTarget;
class ICommands;
class UGameUnitManager;

/**
 * @brief Keeps weapons from choosing the growth over a real enemy. A weapon holds the target it has until that is gone, and
 * units on an attack move stop for anything on the target list, so while enemies of the player are near, the growth is
 * taken off that list and weapons that had picked it by themselves let go of it. An order to attack it always counts.
 */
class FWarsawDeathFireRule
{
public:
	/**
	 * @brief Looks at every growth target of the world once; cheap enough for twice a second.
	 * @param World The match.
	 * @param QuietRangeCm Enemies of the player within this distance of a target keep it off the list.
	 * @return False when no growth target is left, so that the caller can stop asking.
	 */
	bool Update(UWorld& World, float QuietRangeCm);

	bool GetIsLeftAlone(const APurpleDeathTarget& Target) const;

private:
	// Taken off the target list by this rule; their health bar and hit box stay.
	TSet<TWeakObjectPtr<const APurpleDeathTarget>> M_LeftAlone;

	void SetLeftAlone(UGameUnitManager& Units, APurpleDeathTarget& Target, bool bLeftAlone);
	void ReleaseWeapons(UWorld& World) const;
	bool GetHasToLetGo(AActor* Target, AActor& Holder) const;
	static ICommands* FindCommandsOf(AActor& Holder);
	static TArray<FVector> GatherEnemiesOfPlayer(const UGameUnitManager& Units);
};
