#pragma once

#include "Films/CoopFilmDirector.h"
#include "Supply/CoopSupplyCoordinator.h"
#include "RTS_Survival/Game/Net/Start/RTSStartWire.h"

namespace CoopPlayerWire
{
	FRTSStartWire Vote(uint32 Instance);
	/** @brief Keep the seat off the wire. The local host uses Director.Vote directly.
	 * @param Director Authoritative timeline.
	 * @param Header Already authenticated S1 guest header.
	 * @param Body Opened reliable message.
	 * @return False means malformed. Stale or repeated ballots are harmless.
	 */
	bool Receive(FCoopFilmDirector& Director, const FRTSControlHeader& Header, FRTSStartWire Body);
	FRTSStartWire Bay(const FCoopBayLook& Row);
	bool ReadBay(FRTSStartWire Body, FCoopBayLook& Out);
}
