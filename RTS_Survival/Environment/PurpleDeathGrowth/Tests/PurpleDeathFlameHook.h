// Copyright (C) Bas Blokzijl - All rights reserved.
#pragma once

#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

#include "CoreMinimal.h"

/** One tick of a flamethrower as the weapon itself aimed it. A burst that is cut off early has no tick at all. */
DECLARE_MULTICAST_DELEGATE_ThreeParams(FOnPurpleDeathFlameTick, const FVector& /*Muzzle*/, const FVector& /*Direction*/,
                                       float /*RangeCm*/);

/** Lets the nest time test follow the rays of a flamethrower without a change to the weapon. */
namespace FPurpleDeathFlameHook
{
	FOnPurpleDeathFlameTick& OnFlameTick();
}

#endif
