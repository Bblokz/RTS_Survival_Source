// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

enum class ESquadUnstartedMoveStep : uint8
{
	TryAgain,
	PlaceNearMates,
	ReportDone
};

/**
 * @brief Counts what was tried for a soldier who got no path for his order. His squad waits for every soldier, so in the end
 * he either walks or reports the order as done: a few tries from where he stands, one jump to his squad, then the report.
 */
struct FSquadUnstartedMove
{
	// At least a second apart in all: a soldier who still drops to the ground after spawning has landed by then.
	static constexpr int32 TriesOnTheSpot = 3;

	/**
	 * @brief Each order moves a soldier at most once. One who was already tried from the same spot goes on where that ended:
	 * a gun repeats its orders to the crew faster than all tries take.
	 * @param NewGoal Where he has to go.
	 * @param StandsAt Where he is now.
	 */
	void Begin(const FVector& NewGoal, const FVector& StandsAt);

	/** @return What to do now that another try gave no path. */
	ESquadUnstartedMoveStep NoteFailedTry();

	void NotePlaced() { bM_WasPlaced = true; }
	bool GetWasPlaced() const { return bM_WasPlaced; }

	FVector Goal = FVector::ZeroVector;

private:
	FVector M_TriedFrom = FVector(MAX_dbl);
	int32 M_FailedTries = 0;
	bool bM_WasPlaced = false;
};
