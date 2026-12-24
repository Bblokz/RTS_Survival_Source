// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class FWorldBuilderRecovery;
class UWorldBuilderEditor;

/** Decides when the map that is being built goes into the recovery copy: some minutes after a change, between two strokes. */
class FWorldBuilderAutosave
{
public:
	static constexpr double IntervalSeconds = 180.0;

	/**
	 * @brief Call every frame; it does nothing while there is nothing new.
	 * @param Now In seconds, from any clock that only goes forward.
	 * @return Whether it began to write a copy.
	 */
	bool Tick(UWorldBuilderEditor& Editor, FWorldBuilderRecovery& Recovery, double Now);

private:
	// Unset while the copy or the saved map has everything.
	TOptional<double> M_DueSeconds;
	// The changes that the copy has.
	TOptional<uint32> M_WrittenCount;
};
