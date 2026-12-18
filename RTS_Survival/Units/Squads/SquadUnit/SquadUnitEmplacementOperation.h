// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"

class AActor;

/**
 * @brief The emplacement a soldier crews from the cover socket behind it (ASquadUnit::SetOperatedEmplacement).
 */
struct FSquadUnitEmplacementOperation
{
	TWeakObjectPtr<AActor> Emplacement;
	// The emplacement's gun has a target, so the soldier stands up to it.
	bool bWantsOperatorStanding = false;
	// The emplacement keeps its soldier at its gun: every pose he takes on his socket happens at this place
	// instead of on the cover point, so the cover logic does not pull him back from the gun.
	bool bHasOperatorPlace = false;
	FVector OperatorFeetLocation = FVector::ZeroVector;
	// His squad's attack ground order lay beyond the emplacement's gun: he let it go to fight with his own weapon and
	// is not taken back while that order lasts. Outlives SetOperatedEmplacement(nullptr) on purpose.
	bool bIsRefusedForAttackGroundOrder = false;
};
