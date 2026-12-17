// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class UWorld;

/**
 * @brief The state channel probes of the two-process net smoke test (-NetSmokeHost / -NetSmokeClient): one STATE
 * line per digest with what this side's ARTSNetStateChannel counted and which vehicle and aircraft pawns it holds
 * (soldiers do not reach a client as replicated actors and are not counted). Nothing is
 * judged here. The three checks need the lines of both processes and are made by compare_net_smoke.py:
 * state_pawns_arrive, state_clock_within_ms and state_ack_round_trip.
 */
namespace RTSNetSmoke
{
	/**
	 * @brief Logs the STATE line of this digest. The counters are cumulative, so the last line before a channel
	 * went away still says what it did.
	 * @param DigestIndex The i= of the digest this line belongs to.
	 * @param NowSeconds FPlatformTime::Seconds() of the digest; the same clock in both processes of one PC.
	 */
	void LogStateLine(UWorld& World, bool bIsHost, int32 DigestIndex, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
