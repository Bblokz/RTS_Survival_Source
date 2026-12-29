// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;
class APurpleDeathTarget;
class UVelbertDeathTuning;
class UWorld;

/** @brief Turns a nest of the growth code into the short-lived body of a canister. The method is the one of Ger_Warschau. */
namespace VelbertDeathBody
{
	/** @brief Same height rule as the growth code, so knot and target stand level. */
	FVector FindGround(UWorld& World, const FVector& Location, const AActor* Ignored);

	/**
	 * @brief Takes the funnel of Paris away and gives the target its health and its place in the ground.
	 * @param World The match.
	 * @param GrowthId A nest that has just opened.
	 * @param Tuning Hits and flame factor.
	 * @param Ignored Its own knot, which is no ground.
	 */
	void ReplaceNest(UWorld& World, FName GrowthId, const UVelbertDeathTuning& Tuning, const AActor* Ignored);

	/** @brief The cover makes its materials anew when it grows, so this has to run again and again while it lives. */
	void DimCover(UWorld& World, const UVelbertDeathTuning& Tuning);
}
