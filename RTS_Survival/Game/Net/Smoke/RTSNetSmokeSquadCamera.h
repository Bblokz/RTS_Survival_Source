// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class ARTSNetStateChannel;
class UWorld;

namespace RTSNetSmoke
{
	/**
	 * @brief Client of the squad drive: once, puts the spectator's camera above the second player's driven squad
	 * (without one: the squad furthest from the others), looking straight down. That is the squad far from the
	 * host's camera, which the
	 * host moves in its longest steps unless it knows a client looks at it; the squads beside the host's camera
	 * stay outside both players' views.
	 * After 22 s it moves the camera once, above a squad of the host's own player that lost no soldier, at the
	 * moment that squad sets off on a leg: it marched in nobody's view until then and enters this client's view
	 * with about 3 s of march ahead.
	 * Writes SQUADCAMERA lines: placed and later moved, or failed with the reason.
	 */
	void TickClientSquadCamera(UWorld& World, const ARTSNetStateChannel& Channel, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
