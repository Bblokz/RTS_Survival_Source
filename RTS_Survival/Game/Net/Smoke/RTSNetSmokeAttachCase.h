// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class UWorld;

/**
 * @brief The attach case of the net smoke test's vehicle drive: the host hangs one parked vehicle on a driving
 * one for a few seconds and takes it off again, with the engine's own attach calls and no game code, the way a
 * carried or towed unit is attached. While it hangs there the engine's movement replication carries it; after
 * that the keyframes must have it back. compare_net_smoke.py makes state_detach_reaches_client from the DRIVE
 * attach and detach lines logged here and the TRACK lines of both sides.
 */
namespace RTSNetSmoke
{
	/**
	 * @brief Host only, every frame of the drive. Does nothing until both vehicles are there and known to the
	 * client by id, and nothing after the case ran once in this world.
	 * @param NowSeconds FPlatformTime::Seconds().
	 */
	void TickAttachCase(UWorld& World, AActor* Carrier, uint64 CarrierNetId, AActor* Carried, uint64 CarriedNetId,
	                    double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
