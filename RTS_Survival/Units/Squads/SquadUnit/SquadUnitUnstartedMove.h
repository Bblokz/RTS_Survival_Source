// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Player/Abilities.h"

enum class ESquadUnstartedMoveStep : uint8
{
	TryAgain,
	PlaceNearMates,
	ReportDone
};

/**
 * @brief A squad's move ends when as many reports came in as it has soldiers. One who has arrived reports again when he ducks
 * back into cover to reload: counted twice, that would end the move for a mate who is still on the stairs.
 */
struct FSquadMoveReport
{
	void BeginMove() { bM_HasReported = false; }

	/** @return Whether the squad has to count this report. */
	bool NoteReport(const EAbilityID OwnCommand, const EAbilityID SquadCommand)
	{
		if (OwnCommand == EAbilityID::IdIdle && SquadCommand == EAbilityID::IdMove && bM_HasReported)
		{
			return false;
		}
		bM_HasReported |= OwnCommand == EAbilityID::IdMove;
		return true;
	}

private:
	bool bM_HasReported = false;
};

/**
 * @brief Counts what was tried for a soldier who got no path for his order. His squad waits for every soldier, so in the end
 * he either walks or reports the order as done: a few tries from where he stands, one jump to his squad, then the report.
 */
struct FSquadUnstartedMove
{
	// At least a second apart in all: a soldier who still drops to the ground after spawning has landed by then.
	static constexpr int32 TriesOnTheSpot = 3;
	static constexpr int32 MaxFloorTries = 6;

	/**
	 * @brief Each order moves a soldier at most once. One who was already tried from the same spot goes on where that ended:
	 * a gun repeats its orders to the crew faster than all tries take.
	 * @param NewGoal Where he has to go.
	 * @param StandsAt Where he is now.
	 */
	void Begin(const FVector& NewGoal, const FVector& StandsAt);

	/** @return What to do now that another try gave no path. */
	ESquadUnstartedMoveStep NoteFailedTry();

	/** @return Whether he may walk on once more after his walk ended on the wrong floor of a ruin, or on its stairs. */
	bool TryNoteFloorTry() { return ++M_FloorTries <= MaxFloorTries; }

	/**
	 * @brief A path point on another floor is normal on stairs, as long as he gets nearer to it.
	 * @param Feet Where he is now.
	 * @param NextPoint The path point he walks to, on another floor than he is.
	 * @param NowSeconds World time.
	 * @return Whether he has come no nearer for too long: he pushes against the stairs from below.
	 */
	bool NoteOtherFloorThanPath(const FVector& Feet, const FVector& NextPoint, double NowSeconds);
	void NoteOnPath() { M_NoNearerSince = -1.0; }

	/**
	 * @brief A soldier is wider than the navmesh reckons with, so an edge can hold him although his path goes on.
	 * @param Feet Where he was held up now.
	 * @return Whether the same spot held him up the last time too: walking on from there does not help.
	 */
	bool NoteHeldUpAt(const FVector& Feet);

	void NotePlaced() { bM_WasPlaced = true; }
	bool GetWasPlaced() const { return bM_WasPlaced; }

	FVector Goal = FVector::ZeroVector;

private:
	FVector M_TriedFrom = FVector(MAX_dbl);
	FVector M_HeldUpAt = FVector(MAX_dbl);
	int32 M_FailedTries = 0;
	int32 M_FloorTries = 0;
	FVector M_PointOnOtherFloor = FVector::ZeroVector;
	double M_NearestToPoint = 0.0;
	double M_NoNearerSince = -1.0;
	bool bM_WasPlaced = false;
};
