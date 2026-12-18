// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class UWorld;

/**
 * @brief The scale drive of the two-process net smoke test: the movement stream with as many units on the move
 * as a real match has. With -NetSmokeDriveScale the host spawns, while the match runs, about
 * -NetSmokeScaleSoldiers= (300) soldiers in squads and -NetSmokeScaleVehicles= (60) vehicles:
 * - three quarters for player 1 in a block around the ground under the host's start camera, vehicles on one
 *   side and squads on the other (a vehicle that drives through a squad runs soldiers over);
 * - one quarter for player 2 in a block far from every camera.
 * For -NetSmokeScaleMarchSeconds= (45) seconds every squad and vehicle is sent to a new random place of its
 * part of its block every 5 s, each at its own moment, and once all of them in the same frame. Then all are
 * told to stand, so the end of the run shows what standing units cost.
 * The client puts its camera above the near block, so those units are on its screen and the far ones are not.
 * Run it without the other drives (their lanes lie in the near block) and for 110 s or more: the march ends
 * about 75 s after the client joined, and the units must then stand for 10 s.
 * Both sides log SCALE, SCHED, COST and STRACK lines (RTSNetSmokeScaleLines.h); the host also SCALEDRIVE lines
 * for what it did and when. Nothing is judged here: compare_net_smoke_scale.py makes state_scale_bytes,
 * state_scale_position_cm, state_scale_send_age_ms, state_host_net_cost_ms, state_scale_even_degradation and
 * state_scale_idle_cost from the lines of both.
 */
namespace RTSNetSmoke
{
	/**
	 * @brief Call every frame of the running stage, on both sides. Without the switch it costs one test.
	 * @param NowSeconds FPlatformTime::Seconds(); the same clock in both processes of one PC.
	 */
	bool StandaloneFight();
	bool TickStandaloneFight(UWorld* World);
	void TickScaleDrive(UWorld* World, bool bIsHost, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
