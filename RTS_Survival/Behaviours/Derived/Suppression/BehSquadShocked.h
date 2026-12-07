// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "BehSquadSuppressed.h"

#include "BehSquadShocked.generated.h"

/**
 * @brief A crew that just bailed out of its burning vehicle lies on the ground in shock: like suppression (no moving,
 * no firing, orders wait). UVehicleCrewEscapeSubsystem applies it as each crew member is down and refreshes it for
 * every later one: the men lie for GetLyingSeconds after the last one got out, then take GetGetUpSeconds to stand up,
 * and the shock ends as they are up.
 */
UCLASS(Blueprintable)
class RTS_SURVIVAL_API UBehSquadShocked : public UBehSquadSuppressed
{
	GENERATED_BODY()

public:
	UBehSquadShocked();

	/** @return Seconds the crew lies flat after the last man got out. */
	static float GetLyingSeconds();

	/** @return Seconds the crew takes to stand up after lying; the shock ends with it. */
	static float GetGetUpSeconds();
};
