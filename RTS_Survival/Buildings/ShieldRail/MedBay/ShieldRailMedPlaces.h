// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

/** Where soldiers stand in and beside the med bay, in its own axes: +X is the open side. */
namespace ShieldRailMedPlaces
{
	// Under the hood: clear of the canvas at every angle, of the stove, the beds and the medics.
	constexpr int32 PlaceCount = 12;

	/** @return The places under the hood for so many men, the ones in the middle first. */
	TArray<FVector> GetInside(int32 Count);
	/** @return Two files beside the bay, off the track. Side is -1 or 1. */
	TArray<FVector> GetBeside(int32 Count, int32 Side);
	/** @return The middle of the files. */
	FVector GetMiddleBeside(int32 Side);

	/**
	 * @brief Gives every man a place so that nobody walks round the others: those who come from the back stand at the back.
	 * @param Men Where they are now, in the same axes as the places.
	 * @return For every man the index of his place.
	 */
	TArray<int32> Assign(const TArray<FVector>& Men, const TArray<FVector>& Places);
}
