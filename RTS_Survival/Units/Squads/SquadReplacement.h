// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "CoreMinimal.h"

class ASquadController;

DECLARE_MULTICAST_DELEGATE_TwoParams(FOnSquadReplaced, const ASquadController& /*OldSquad*/, ASquadController& /*NewSquad*/);

/**
 * @brief Tells who keeps an eye on a squad that its soldiers go on under another controller, as when they crew an abandoned
 * gun. Without it the old controller, which is destroyed, looks like a squad that died.
 */
namespace SquadReplacement
{
	/** @return Broadcast on the host, right before the old controller is destroyed; for every world, so compare it. */
	RTS_SURVIVAL_API FOnSquadReplaced& OnReplaced();
}
