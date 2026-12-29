// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Game/Coop/Paris/Match/CoopParisSnapshot.h"

/**
 * @brief Decides on the host who has to hear that the roots of a nest come first. Units that only shoot a rooted nest
 * die in front of it, and in a fight nobody reads the panel that says so. Players are masks as in FCoopParisSnapshot.
 */
class FCoopParisRootAdvice
{
public:
	/**
	 * @brief Looks at the hits since the last step.
	 * @param Now Simulation milliseconds.
	 * @param Nests The rows of the snapshot.
	 * @param Hitters Per row the players whose units hurt that nest.
	 * @return The players who have to hear the advice now; they count as told.
	 */
	uint8 Step(int64 Now, const FCoopParisNestRow (&Nests)[CoopParis::CrownCount], const uint8 (&Hitters)[CoopParis::CrownCount]);

	/** @brief The advice was given for another reason, so a fight does not repeat it at once. */
	void NoteTold(uint8 Players, int64 Now);
	/** @return The players who have not heard the advice in this match. */
	uint8 GetUntold() const;

private:
	static constexpr int32 PlayerCount = 2;

	struct FNest
	{
		uint8 Roots = 0;
		uint8 Told = 0;
		uint8 Reminded = 0;
		// Players who were told and after whom a root fell: they know.
		uint8 Understood = 0;
	};

	struct FPlayer
	{
		int64 ToldAt = 0;
		int32 Times = 0;
	};

	static void WatchRoots(FNest& Nest, uint8 Roots);
	/** @return Whether this player has not heard the advice too often or a moment ago. */
	bool GetMayTell(const FPlayer& Player, int64 Now) const;

	FNest M_Nests[CoopParis::CrownCount];
	FPlayer M_Players[PlayerCount];
};
