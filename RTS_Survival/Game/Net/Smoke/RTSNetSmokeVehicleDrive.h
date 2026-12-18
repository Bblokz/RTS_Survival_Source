// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class UWorld;

/**
 * @brief The vehicle drive of the two-process net smoke test. With -NetSmokeDriveVehicles the host spawns a few
 * vehicles for player 1 and player 2 while the match runs, some of them further from the joined player's view
 * than the engine's cull distance, and orders them up and down a lane each (-NetSmokeDriveAircraft adds one
 * aircraft that is only spawned). Ten times a second both sides log a TRACK line per vehicle: the host where
 * the vehicle is at which host time, the client where it draws the vehicle and for which host time. Nothing is
 * judged here: compare_net_smoke.py makes state_runtime_vehicles_arrive, state_vehicle_position_cm,
 * state_movement_bytes and state_no_engine_movement from the lines of both.
 */
namespace RTSNetSmoke
{
	/**
	 * @brief Call every frame of the running stage, on both sides. A host without the switch and a world
	 * without a state channel cost one test.
	 * @param NowSeconds FPlatformTime::Seconds(); the same clock in both processes of one PC.
	 */
	void TickVehicleDrive(UWorld* World, bool bIsHost, double NowSeconds);

	/**
	 * @return Host: the vehicle the drive spawned beside its lanes for the removal drive to destroy
	 * (only with -NetSmokeDriveRemovals); null without one.
	 */
	AActor* FindSpareDriveVehicle(UWorld& World, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
