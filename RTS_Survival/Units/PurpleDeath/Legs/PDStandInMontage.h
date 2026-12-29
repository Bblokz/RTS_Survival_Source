// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class UAnimMontage;
class USkeleton;

/** Montages that take time but hold no pose, for code that waits for the clips of a soldier. */
struct FPDStandInMontage
{
	/**
	 * @param Owner Keeps the montage as its outer.
	 * @param Skeleton Skeleton of the mesh that will play it.
	 * @param Seconds How long it plays.
	 * @return A montage with one section and no animation in it.
	 */
	static UAnimMontage* Make(UObject& Owner, USkeleton* Skeleton, float Seconds);
};
