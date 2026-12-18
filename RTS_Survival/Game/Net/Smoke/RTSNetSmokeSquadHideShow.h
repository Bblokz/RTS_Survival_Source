// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class ARTSNetStateChannel;
class ASquadController;

namespace RTSNetSmoke
{
	/**
	 * @brief Host of the squad drive, only with -NetSmokeDriveHideShow: once, takes one soldier of the squad that
	 * stands in the host's view out of sight (hidden and without collision, which is what the host's roster reads
	 * as "hidden from the client") and brings it back two seconds later. The soldier leaves the soldier sender
	 * and is given to it again, so its new record must carry the epoch on and the client's puppet must be drawn
	 * from the new stay's keyframes.
	 * Writes SQUADDRIVE lines: hide and show, each with the squad id and the slot.
	 * @param Channel The host's channel; null before a client joined.
	 * @param Squad The standing squad; null when the drive spawned none.
	 */
	void TickSquadHideShow(const ARTSNetStateChannel* Channel, const ASquadController* Squad, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
