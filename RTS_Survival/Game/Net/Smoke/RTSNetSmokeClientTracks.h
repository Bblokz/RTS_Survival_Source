// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class UWorld;

/** The client's half of the TRACK lines of the net smoke test's vehicle drive (RTSNetSmokeVehicleDrive.h). */
namespace RTSNetSmoke
{
	/** @return The net id both processes know the actor by; zero while it has none. */
	uint64 GetNetIdOfActor(const UWorld& World, const AActor& Actor);

	/**
	 * @brief Client: one TRACK line per vehicle or aircraft pawn it holds, with the host time it was drawn for.
	 * @param NowSeconds FPlatformTime::Seconds(); the same clock in both processes of one PC.
	 */
	void LogClientTracks(UWorld& World, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
