#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if WITH_DEV_AUTOMATION_TESTS && RTS_WITH_MAP_TESTS
namespace RTSNetVehicleScenarios
{
	/**
	 * @brief Exercise actual death callbacks after the smoke map has replicated its fixtures.
	 * @param World Network smoke world containing four tracked vehicles, a flying aircraft and an expansion.
	 * @param NowSeconds Monotonic time from TickEvDeathsStatesDrive.
	 */
	void TickHost(UWorld& World, double NowSeconds);
}
#endif
