// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"

class AActor;
class UWorld;

/**
 * @brief Where the tanks of a test player stand to shoot at a nest. An attack order alone lets each tank stop behind any house
 * front; a player sees that and drives his group to open ground on one side of the target.
 */
namespace CoopParisFireLine
{
	/** @return Whether a shot from a tank here reaches the target; own units do not count, as for real shots. */
	bool GetIsClear(const UWorld& World, const FVector& From, const AActor& Target, uint8 Player);

	/**
	 * @brief Places in range of the target with a clear line to it, side by side.
	 * @param From The side the group comes from; places nearest to this direction come first.
	 * @param Count How many places are wanted.
	 * @return As many as there are, up to the wanted number.
	 */
	TArray<FVector> FindPlaces(const UWorld& World, const AActor& Target, const FVector& From, uint8 Player, int32 Count);
}

#endif
