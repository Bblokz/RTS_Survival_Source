// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class UWorld;

/**
 * @brief The squad drive of the two-process net smoke test. With -NetSmokeDriveSquads the host spawns two
 * infantry squads for player 1 beside its start camera and one for player 2 far from the joined player's view
 * while the match runs, marches them up and down a lane each and kills one soldier of the first squad
 * (-NetSmokeDriveTeamWeapon adds one team weapon squad that only stands). Both sides log what they hold:
 * - SQUAD lines, once a second: per squad the slots of its roster, on the client also the puppets built;
 * - SOLDIERS lines, once a second: how many soldiers the world holds and how the engine's replication sees them;
 * - TRACK lines with key=Q:<squad>:<slot>, five times a second: where the soldier is (host) and where its
 *   puppet is drawn (client), each with the host time it is for;
 * - SQUADS lines (host), once a second: the bytes the soldiers' movement and the rosters cost.
 * Nothing is judged here: compare_net_smoke_squads.py makes state_squads_arrive, state_soldiers_match_roster,
 * state_soldier_position_cm, state_soldiers_not_engine_replicated and state_soldier_bytes from the lines of both.
 */
namespace RTSNetSmoke
{
	/**
	 * @brief Call every frame of the running stage, on both sides. A host without the switch and a world
	 * without a state channel cost one test.
	 * @param NowSeconds FPlatformTime::Seconds(); the same clock in both processes of one PC.
	 */
	void TickSquadDrive(UWorld* World, bool bIsHost, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
