// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "ECrushDestructionType.h"

class AActor;
enum class ERTSNavAgents : uint8;

/**
 * @brief The nav-agent rule that decides whether an overlapping actor may crush something.
 * Shared by the destructible spline pieces and the crushable crop fields so both crush exactly alike.
 */
struct FRTSCrushGate
{
	/**
	 * @param OtherActor The overlapping actor; only actors implementing IRTSNavAgentInterface can crush.
	 * @param CrushDestructionType Which vehicle classes are heavy enough.
	 * @return True when OtherActor's nav agent type satisfies the crush rule.
	 */
	static bool GetPassesCrushGate(const AActor* OtherActor, const ECrushDestructionType CrushDestructionType);

	/**
	 * @return The class Actor crushes props as: its own, one class heavier with a clearing blade, or heavy with a ram
	 * that breaks houses. Walls, ruins and houses do not ask this: a blade is no help there.
	 */
	static ERTSNavAgents GetCrushAgent(const AActor* Actor);

	/**
	 * @brief The rule behind GetCrushAgent, without an actor.
	 * @param OwnAgent Nav agent class of the unit.
	 * @param bHasBlade It has a clearing blade that works now.
	 * @param bRamBreaksHouses It has a ram that breaks houses.
	 */
	static ERTSNavAgents GetCrushAgentOf(ERTSNavAgents OwnAgent, bool bHasBlade, bool bRamBreaksHouses);
};
