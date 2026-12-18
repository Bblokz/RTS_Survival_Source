// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS
namespace RTSNetSmoke
{
	void TickEvDeathsStatesDrive(UWorld* World, bool bIsHost, double NowSeconds);
}
#endif
