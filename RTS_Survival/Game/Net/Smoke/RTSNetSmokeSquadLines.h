// Copyright (C) Bas Blokzijl - All rights reserved.

#pragma once

#include "CoreMinimal.h"
#include "RTS_Survival/Utils/RTSMapTests/RTSMapTests.h"

#if RTS_WITH_MAP_TESTS

class AActor;
class ARTSNetStateChannel;
class ASquadController;
class UNetConnection;
class UWorld;
struct FRTSPlayerView;

/**
 * @brief The log lines of the squad drive of the net smoke test (RTSNetSmokeSquadDrive.h): what each side holds
 * of squads, soldiers and puppets, written as RTS_NET_SMOKE SQUAD, SOLDIERS, SQUADS and TRACK lines.
 * Reads only; nothing is judged here.
 */
namespace RTSNetSmoke
{
	/** @return The state channel of this side; null in a world without one. */
	const ARTSNetStateChannel* FindSquadDriveChannel(UWorld& World, bool bIsHost);
	/** @return The connection of the first joined player; null on a client and before anyone joined. */
	UNetConnection* FindJoinedConnection(const UWorld& World);

	/**
	 * @brief Host: the camera of the client as the channel holds it, and the host's own.
	 * @return Whether both are known.
	 */
	bool GetSmokeViews(UWorld& World, const ARTSNetStateChannel* Channel, FRTSPlayerView& OutClientView,
	                   FRTSPlayerView& OutHostView);
	/** @return Whether URTSOptimizer takes a place to be in this view: in its cone, or close to its camera. */
	bool GetIsSeenByView(const FRTSPlayerView& View, const FVector& Location);
	/**
	 * @brief Host: the fields of a TRACK line that tell how the optimizer treats a unit: whether it is in the
	 * client's view (cv) and the host's (hv), whether it has an optimizer in C++, the optimizer's level and its
	 * flag for a client's view (rv), and the tick intervals of the unit's slowest movement component and its actor.
	 */
	FString DescribeHostOptimizer(UWorld& World, const ARTSNetStateChannel* Channel, const AActor& Unit);
	/** @brief One VIEW line: the host's with the view it holds for the client, the client's with the view it sent. */
	void LogSmokeView(UWorld& World, const ARTSNetStateChannel* Channel, bool bIsHost, double NowSeconds);

	/** @brief Host: how the engine's replication sees every soldier of the world, and what the squad stream cost. */
	void LogHostSoldierTotals(UWorld& World, const ARTSNetStateChannel* Channel, double NowSeconds);
	/**
	 * @brief Host: the SQUAD line of one squad the client was told of.
	 * @return The id the squad has for the client; zero, and no line, while it has none.
	 */
	uint32 LogHostSquad(const ARTSNetStateChannel& Channel, const ASquadController& Squad, double NowSeconds);
	/** @brief Host: one TRACK line per soldier of the squad that has a slot. */
	void LogHostSquadTracks(UWorld& World, const ARTSNetStateChannel& Channel, const ASquadController& Squad,
	                        double NowSeconds);
	/** @brief Client: every soldier of its world by where it came from, and one SQUAD line per squad of its roster. */
	void LogClientSquads(UWorld& World, const ARTSNetStateChannel& Channel, double NowSeconds);
	/** @brief Client: one TRACK line per puppet: where it is drawn and for which host time. */
	void LogClientSquadTracks(const ARTSNetStateChannel& Channel, double NowSeconds);
}

#endif // RTS_WITH_MAP_TESTS
