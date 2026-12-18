// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class UWorld;

/**
 * @brief The part of the two-process net smoke test that looks at the actors the host makes during a match and
 * the copies a client shows of them (FRTSNetHostRuntimeActors, FRTSNetClientRuntimeActors). Both sides log,
 * once a second, one RTACTORS line with their counters and one RTACTOR line per actor (id, class, place, state).
 * With -NetSmokeDriveRuntimeActors the host makes, some seconds into the run and through the game's own code,
 * an expansion that is built over twelve seconds, one that stands at once, a standalone turret, a mine, a
 * trench, a barrier line, a supply crate, a parachuted crate and a vehicle it kills 15 s later with a fatal hit
 * (what the death leaves is a wreck), and later destroys some of them; every step is an RTDRIVE line.
 * With -NetSmokeDrivePackUp it also packs the second expansion up. Nothing is judged here:
 * compare_net_smoke_runtime_actors.py makes the checks from the lines of both.
 */
namespace RTSNetSmoke
{
	/**
	 * @brief Call every frame of the running stage, on both sides.
	 * @param NowSeconds FPlatformTime::Seconds(); the same clock in both processes of one PC.
	 */
	void TickRuntimeActorsDrive(UWorld* World, bool bIsHost, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
