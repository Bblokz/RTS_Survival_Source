// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class UWorld;

/**
 * @brief The part of the two-process net smoke test that looks at actors appearing and disappearing while the
 * match runs. Both sides log one FRAME line a second with their longest frame and one WORLD line with what
 * their state channel counted of the world messages (classes in use, map actors that are gone). With
 * -NetSmokeDriveRemovals the host destroys, some time into the run, the spare vehicle the vehicle
 * drive spawned for it during the match and one building expansion of the map whose removal a client is told, and logs a REMOVAL
 * line for each. Nothing is judged here: compare_net_smoke.py makes state_client_longest_frame_ms,
 * state_runtime_actors_arrive and state_removed_actors_gone from the lines of both.
 */
namespace RTSNetSmoke
{
	/**
	 * @brief Call every frame of the running stage, on both sides.
	 * @param NowSeconds FPlatformTime::Seconds(); the same clock in both processes of one PC.
	 */
	void TickRuntimeDrive(UWorld* World, bool bIsHost, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
